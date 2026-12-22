#include "Game/StageActor.h"

#include "Components/BoxComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/CollisionProfile.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/FightAssets.h"
#include "Materials/MaterialInstanceDynamic.h"

AStageActor::AStageActor()
{
	PrimaryActorTick.bCanEverTick = true;
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);

	Ground = CreateDefaultSubobject<UBoxComponent>(TEXT("Ground"));
	Ground->SetupAttachment(Root);
	Ground->SetBoxExtent(FVector(4000, 4000, 50));
	Ground->SetRelativeLocation(FVector(0, 0, -50));
	Ground->SetCollisionProfileName(UCollisionProfile::BlockAll_ProfileName);

	Sun = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("Sun"));
	Sun->SetupAttachment(Root);
	Sun->SetMobility(EComponentMobility::Movable);

	SkyLight = CreateDefaultSubobject<USkyLightComponent>(TEXT("SkyLight"));
	SkyLight->SetupAttachment(Root);
	SkyLight->SetMobility(EComponentMobility::Movable);
	SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;

	Fog = CreateDefaultSubobject<UExponentialHeightFogComponent>(TEXT("Fog"));
	Fog->SetupAttachment(Root);
}

void AStageActor::Build(int32 Index)
{
	UFightAssets* Assets = GetWorld()->GetSubsystem<UFightAssets>();
	if (!Assets) return;
	StageIndex = Index;
	Def = fc::BuildStage(Index);

	Sun->SetWorldRotation(FRotator(Def.sunPitch, Def.sunYaw, 0));
	Sun->SetLightColor(UFightAssets::ToLinear(Def.sun));
	Sun->SetIntensity(Def.sunIntensity);
	SkyLight->SetLightColor(UFightAssets::ToLinear(Def.ambient));
	SkyLight->SetIntensity(1.6f);
	Fog->SetFogDensity(Def.fogDensity);
	Fog->SetFogHeightFalloff(0.12f);
	Fog->SetFogInscatteringColor(UFightAssets::ToLinear(Def.fog));

	// Sky dome: the engine's sky sphere has inward-facing triangles.
	if (UStaticMesh* DomeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/EngineSky/SM_SkySphere.SM_SkySphere")))
	{
		fc::Part Unit;
		Unit.size = { 100.f, 100.f, 100.f };
		Unit.color = Def.sky;
		Unit.glow = true;
		UStaticMeshComponent* Dome = Assets->AddPart(this, Root, Unit, false);
		Dome->SetStaticMesh(DomeMesh);
		if (UMaterialInstanceDynamic* Sky = Dome->CreateDynamicMaterialInstance(0, Assets->GetMaterial(Def.sky, true)))
			Sky->SetVectorParameterValue(TEXT("Color"), UFightAssets::ToLinear(Def.sky)); // without the glow boost
		const double Radius = FMath::Max(1.0, DomeMesh->GetBounds().SphereRadius);
		Dome->SetRelativeScale3D(FVector(30000.0 / Radius));
		AllMeshes.Add(Dome);
	}

	for (const fc::StagePart& Part : Def.parts)
	{
		const bool bFar = FMath::Square(Part.part.pos.x) + FMath::Square(Part.part.pos.y) > FMath::Square(3000.f);
		UStaticMeshComponent* Mesh = Assets->AddPart(this, Root, Part.part, !bFar);
		AllMeshes.Add(Mesh);
		if (Part.perimeter) Perimeter.Add(Mesh);
		if (Part.anim != fc::Anim::None) Animated.Add({ Mesh, Mesh->GetRelativeTransform(), Part.anim, Part.phase });
	}
	for (const fc::StageProp& Source : Def.props)
	{
		FProp& Prop = Props.AddDefaulted_GetRef();
		Prop.Location = UFightAssets::ToVector(Source.pos);
		for (fc::Part Part : Source.parts)
		{
			Part.pos.x += Source.pos.x;
			Part.pos.y += Source.pos.y;
			Part.pos.z += Source.pos.z;
			UStaticMeshComponent* Mesh = Assets->AddPart(this, Root, Part);
			AllMeshes.Add(Mesh);
			Prop.Meshes.Add(Mesh);
			Prop.Rest.Add(Mesh->GetRelativeTransform());
		}
	}
	for (const fc::StageLight& Light : Def.lights)
	{
		UPointLightComponent* Lamp = NewObject<UPointLightComponent>(this);
		Lamp->SetMobility(EComponentMobility::Movable);
		Lamp->SetupAttachment(Root);
		Lamp->SetRelativeLocation(UFightAssets::ToVector(Light.pos));
		Lamp->SetLightColor(UFightAssets::ToLinear(Light.color));
		Lamp->SetIntensityUnits(ELightUnits::Unitless);
		Lamp->SetIntensity(Light.intensity * 5000.f);
		Lamp->SetAttenuationRadius(Light.radius);
		Lamp->SetCastShadows(false);
		Lamp->RegisterComponent();
		AddInstanceComponent(Lamp);
		Lamps.Add(Lamp);
	}
	BuildWeather(Def.weather);
}

void AStageActor::BuildWeather(fc::Weather Weather)
{
	UFightAssets* Assets = GetWorld()->GetSubsystem<UFightAssets>();
	if (Weather == fc::Weather::None) return;
	const uint32 ConfettiColors[] = { 0xE8B020, 0xB02A24, 0xF4F0E0 };
	for (int32 i = 0; i < 130; ++i)
	{
		fc::Part Part;
		FDrop Drop;
		switch (Weather)
		{
		case fc::Weather::Rain: Part.size = { 1.f, 1.f, 46.f }; Part.color = 0x8FA8E8; Drop.Velocity = FVector(60, 0, -1500); break;
		case fc::Weather::Petals: Part.size = { 7.f, 5.f, 1.f }; Part.color = 0xF7A8C4; Drop.Velocity = FVector(FMath::FRandRange(40, 110), FMath::FRandRange(-30, 30), FMath::FRandRange(-90, -50)); Drop.Spin = 140; break;
		case fc::Weather::Sparks: Part.size = { 3.f, 3.f, 3.f }; Part.color = 0xFF9030; Part.glow = true; Drop.Velocity = FVector(FMath::FRandRange(-30, 30), FMath::FRandRange(-30, 30), FMath::FRandRange(60, 190)); break;
		case fc::Weather::Snow: Part.shape = fc::Shape::Sphere; Part.size = { 5.f, 5.f, 5.f }; Part.color = 0xFFFFFF; Drop.Velocity = FVector(FMath::FRandRange(60, 170), FMath::FRandRange(-40, 40), FMath::FRandRange(-190, -110)); break;
		default: Part.size = { 7.f, 7.f, 1.f }; Part.color = ConfettiColors[i % 3]; Drop.Velocity = FVector(FMath::FRandRange(-30, 30), FMath::FRandRange(-30, 30), FMath::FRandRange(-80, -40)); Drop.Spin = 220; break;
		}
		Drop.Location = FVector(FMath::FRandRange(-1400, 1400), FMath::FRandRange(-1200, 1200), FMath::FRandRange(0, 900));
		Drop.Mesh = Assets->AddPart(this, Root, Part, false);
		AllMeshes.Add(Drop.Mesh);
		Drops.Add(Drop);
	}
}

void AStageActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Clock += DeltaSeconds;
	Excitement = FMath::Max(0.f, Excitement - DeltaSeconds * 0.5f);
	if (!bSkyCaptured && Clock > 0.2f)
	{
		SkyLight->RecaptureSky(); // after the scenery had a few frames to appear
		bSkyCaptured = true;
	}

	for (const FAnimated& Item : Animated)
	{
		const float T = Clock + Item.Phase;
		switch (Item.Anim)
		{
		case fc::Anim::Pulse: Item.Mesh->SetRelativeScale3D(Item.Rest.GetScale3D() * (1.0 + 0.04 * FMath::Sin(T * 3.f))); break;
		case fc::Anim::Sway: Item.Mesh->SetRelativeRotation(Item.Rest.Rotator() + FRotator(2.5f * FMath::Sin(T * 1.3f), 0, 3.5f * FMath::Sin(T))); break;
		case fc::Anim::Spin: Item.Mesh->SetRelativeRotation(FQuat(Item.Rest.GetRotation().GetAxisX(), FMath::DegreesToRadians(18.f * Clock * Item.Phase)) * Item.Rest.GetRotation()); break;
		case fc::Anim::Crowd: Item.Mesh->SetRelativeLocation(Item.Rest.GetLocation() + FVector(0, 0, FMath::Abs(FMath::Sin(T * (3.f + 2.f * FMath::Min(1.f, Excitement)))) * (5.f + 34.f * Excitement))); break;
		case fc::Anim::Drive:
		{
			FVector Location = Item.Rest.GetLocation();
			const double Sign = Location.Y > 0 ? 1.0 : -1.0;
			Location.X = Sign * (FMath::Fmod(T * 420.0 + Item.Rest.GetLocation().X + 9000.0, 8000.0) - 4000.0);
			Item.Mesh->SetRelativeLocation(Location);
			break;
		}
		default: break;
		}
	}
	for (int32 i = 0; i < Lamps.Num(); ++i)
	{
		const fc::StageLight& Light = Def.lights[i];
		if (Light.flicker) Lamps[i]->SetIntensity(Light.intensity * 5000.f * (0.85f + 0.15f * FMath::PerlinNoise1D(Clock * 7.f + i * 13.f)));
	}
	for (FDrop& Drop : Drops)
	{
		Drop.Location += Drop.Velocity * DeltaSeconds;
		if (Drop.Location.Z < 0 || Drop.Location.Z > 900)
			Drop.Location = FVector(FMath::FRandRange(-1400, 1400), FMath::FRandRange(-1200, 1200), Drop.Velocity.Z < 0 ? 900.0 : 0.0);
		if (Drop.Location.X > 1400) Drop.Location.X -= 2800;
		Drop.Mesh->SetRelativeLocation(Drop.Location);
		if (Drop.Spin != 0.f) Drop.Mesh->SetRelativeRotation(FRotator(Clock * Drop.Spin, Drop.Location.Y, Clock * Drop.Spin * 0.7f));
	}
}

bool AStageActor::BreakPropsNear(const FVector& Location, const FVector& Direction)
{
	bool bAny = false;
	for (FProp& Prop : Props)
	{
		if (Prop.bBroken || FVector::DistSquared2D(Prop.Location, Location) > FMath::Square(230.0)) continue;
		Prop.bBroken = bAny = true;
		for (UStaticMeshComponent* Mesh : Prop.Meshes)
		{
			Mesh->SetVisibility(true);
			Mesh->SetCollisionProfileName(UCollisionProfile::PhysicsActor_ProfileName);
			Mesh->SetSimulatePhysics(true);
			Mesh->AddImpulse(Direction.GetSafeNormal() * FMath::FRandRange(250, 480) + FVector(FMath::FRandRange(-120, 120), FMath::FRandRange(-120, 120), FMath::FRandRange(250, 480)), NAME_None, true);
			Mesh->AddAngularImpulseInDegrees(FMath::VRand() * 400.0, NAME_None, true);
		}
	}
	return bAny;
}

void AStageActor::ResetProps()
{
	for (FProp& Prop : Props)
	{
		if (!Prop.bBroken) continue;
		Prop.bBroken = false;
		for (int32 i = 0; i < Prop.Meshes.Num(); ++i)
		{
			UStaticMeshComponent* Mesh = Prop.Meshes[i];
			Mesh->SetSimulatePhysics(false);
			Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
			Mesh->AttachToComponent(Root, FAttachmentTransformRules::KeepWorldTransform); // simulating detached it
			Mesh->SetRelativeTransform(Prop.Rest[i]);
		}
	}
}

void AStageActor::UpdateOcclusion(const FVector& CameraLocation, const FVector& Focus)
{
	const FVector2D ToCamera = FVector2D(CameraLocation - Focus);
	const double Length = FMath::Max(1.0, ToCamera.Size());
	const FVector2D Axis = ToCamera / Length;
	const auto Blocks = [&](const FVector& Location)
	{
		const FVector2D Offset = FVector2D(Location - Focus);
		return FVector2D::DotProduct(Offset, Axis) > 120.0;
	};
	for (UStaticMeshComponent* Mesh : Perimeter) Mesh->SetVisibility(!Blocks(Mesh->GetComponentLocation()));
	for (const FProp& Prop : Props)
	{
		if (Prop.bBroken) continue;
		const bool bVisible = !Blocks(Prop.Location);
		for (UStaticMeshComponent* Mesh : Prop.Meshes) Mesh->SetVisibility(bVisible);
	}
}
