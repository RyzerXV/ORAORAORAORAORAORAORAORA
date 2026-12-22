#include "Game/FighterActor.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Game/FightAssets.h"

AFighterActor::AFighterActor()
{
	PrimaryActorTick.bCanEverTick = false; // driven by the game mode after each simulation step
	Rig = CreateDefaultSubobject<USceneComponent>(TEXT("Rig"));
	SetRootComponent(Rig);
	for (int32 i = 0; i < fc::JCount; ++i)
	{
		USceneComponent* Joint = CreateDefaultSubobject<USceneComponent>(*FString::Printf(TEXT("Joint%d"), i));
		const int32 Parent = fc::JointParent(i);
		Joint->SetupAttachment(Parent < 0 ? Rig.Get() : Joints[Parent].Get());
		const fc::V3 Offset = fc::JointOffset(i);
		Joint->SetRelativeLocation(FVector(Offset.x, Offset.y, Offset.z));
		Joints.Add(Joint);
	}
	RageLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("RageLight"));
	RageLight->SetupAttachment(Joints[fc::JSpine]);
	RageLight->SetRelativeLocation(FVector(40, 0, 20));
	RageLight->IntensityUnits = ELightUnits::Unitless;
	RageLight->SetAttenuationRadius(320.f);
	RageLight->SetIntensity(0.f);
	RageLight->SetCastShadows(false);
}

void AFighterActor::Build(const fc::FighterDef& InDef, bool bAlternateColors)
{
	Def = InDef;
	if (bAlternateColors)
	{
		// Mirror match: rotate the outfit's hue by swapping channels.
		const auto Swap = [](uint32 C) { return ((C & 0xFFu) << 16) | ((C >> 8) & 0xFFFFu); }; // RGB -> BRG
		Def.primary = Swap(Def.primary);
		Def.secondary = Swap(Def.secondary);
		Def.glow = Swap(Def.glow);
	}
	for (USceneComponent* Part : Parts)
	{
		if (Part) Part->DestroyComponent();
	}
	Parts.Reset();
	UFightAssets* Assets = GetWorld()->GetSubsystem<UFightAssets>();
	if (bBuildPrimitiveBody && Assets)
	{
		for (const fc::Part& Part : fc::BuildFighter(Def)) Parts.Add(Assets->AddPart(this, Joints[Part.joint], Part));
	}
	Rig->SetRelativeScale3D(FVector(Def.height / 180.f));
	RageLight->SetLightColor(UFightAssets::ToLinear(Def.glow));
	bFirstPose = true;
	Clock = 0.f;
	LastMoveStamp = 0;
	LastState = 255;
	OnBuilt(FName(UTF8_TO_TCHAR(Def.id.c_str())));
}

void AFighterActor::ShowPose(const fc::Pose& Target, float Sharpness, float DeltaSeconds)
{
	if (bFirstPose)
	{
		Shown = Target;
		bFirstPose = false;
	}
	else
	{
		// Spinning attacks start a full turn away: treat equivalent hip angles as equal before blending.
		float& Yaw = Shown.r[fc::JPelvis].yaw;
		while (Target.r[fc::JPelvis].yaw - Yaw > 180.f) Yaw += 360.f;
		while (Target.r[fc::JPelvis].yaw - Yaw < -180.f) Yaw -= 360.f;
		Shown = fc::Blend(Shown, Target, 1.f - FMath::Exp(-Sharpness * DeltaSeconds));
	}
	Solved = fc::SolveSkeleton(Shown, 1.f);
	for (int32 i = 0; i < fc::JCount; ++i) Joints[i]->SetRelativeRotation(UFightAssets::ToRotator(Shown.r[i]));
	Joints[fc::JPelvis]->SetRelativeLocation(FVector(Shown.fwd, 0, Solved.pelvisZ));
}

void AFighterActor::ApplyState(const fc::FighterState& Previous, const fc::FighterState& Current, float Alpha, float DeltaSeconds, bool bIntro, int32 HitStop)
{
	Clock += DeltaSeconds;
	CelebrateTime = 0.f;
	const FVector From(Previous.x, Previous.y, Previous.z), To(Current.x, Current.y, Current.z);
	// A round reset teleports; do not slide across the arena.
	FVector Location = (FVector::DistSquared(From, To) > FMath::Square(150.0 * fc::kUnit) ? To : FMath::Lerp(From, To, static_cast<double>(Alpha))) / fc::kUnit;

	const bool bReacting = Current.state == fc::St::HitStun || Current.state == fc::St::Launched;
	if (HitStop > 0 && bReacting) Location.X += (HitStop & 1 ? 1.0 : -1.0) * FMath::Min(HitStop, 5);

	const float TargetYaw = FMath::RadiansToDegrees(FMath::Atan2(static_cast<float>(Current.faceY), static_cast<float>(Current.faceX)));
	ShownYaw += FMath::FindDeltaAngleDegrees(ShownYaw, TargetYaw) * (bFirstPose ? 1.f : 1.f - FMath::Exp(-22.f * DeltaSeconds));
	SetActorLocationAndRotation(Location, FRotator(0, ShownYaw, 0));

	if (Current.moveStamp != LastMoveStamp)
	{
		LastMoveStamp = Current.moveStamp;
		if (const fc::MoveDef* Move = Def.Move(Current.move))
			OnMoveStarted(FName(UTF8_TO_TCHAR(Move->id.c_str())), FName(UTF8_TO_TCHAR(Move->anim.c_str())), static_cast<float>(Move->total) / fc::kFps);
	}
	if (static_cast<uint8>(Current.state) != LastState)
	{
		LastState = static_cast<uint8>(Current.state);
		OnStateChanged(LastState);
	}

	const bool bSharp = Current.state == fc::St::Attack || bReacting || Current.state == fc::St::BlockStun;
	ShowPose(fc::SamplePose(Def, Current, Clock, bIntro), bSharp ? 48.f : 16.f, DeltaSeconds);

	const float Rage = Current.rageFrames > 0 ? 0.7f + 0.3f * FMath::Sin(Clock * 14.f) : 0.f;
	RageLight->SetIntensity(Rage * 9000.f);
}

void AFighterActor::ApplyShowcase(const FVector& Location, float Yaw, float DeltaSeconds, bool bCelebrate)
{
	Clock += DeltaSeconds;
	CelebrateTime = bCelebrate ? CelebrateTime + DeltaSeconds : 0.f;
	fc::FighterState State;
	if (bCelebrate)
	{
		State.state = fc::St::Win;
		State.stateFrame = static_cast<int32>(CelebrateTime * fc::kFps);
	}
	SetActorLocationAndRotation(Location, FRotator(0, Yaw, 0));
	ShownYaw = Yaw;
	RageLight->SetIntensity(0.f);
	ShowPose(fc::SamplePose(Def, State, Clock, false), 12.f, DeltaSeconds);
}

FVector AFighterActor::GetStrikePoint() const
{
	fc::V3 Best = Solved.handR;
	for (const fc::V3& Point : { Solved.handL, Solved.footL, Solved.footR })
	{
		if (Point.x > Best.x) Best = Point;
	}
	return GetActorTransform().TransformPosition(FVector(Best.x, Best.y, Best.z));
}

FVector AFighterActor::GetChest() const
{
	return Joints[fc::JSpine]->GetComponentLocation();
}
