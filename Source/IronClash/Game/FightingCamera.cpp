#include "Game/FightingCamera.h"

#include "Camera/CameraComponent.h"

namespace
{
constexpr float BaseFov = 50.f;
constexpr double ArenaRadius = 1380.0; // stay inside the scenery ring of every stage
}

AFightingCamera::AFightingCamera()
{
	PrimaryActorTick.bCanEverTick = false;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	SetRootComponent(Camera);
	Camera->SetFieldOfView(BaseFov);
	Camera->bConstrainAspectRatio = false;
	FPostProcessSettings& Post = Camera->PostProcessSettings;
	Post.bOverride_BloomIntensity = true;
	Post.BloomIntensity = 0.9f;
	Post.bOverride_VignetteIntensity = true;
	Post.VignetteIntensity = 0.5f;
	Post.bOverride_MotionBlurAmount = true;
	Post.MotionBlurAmount = 0.25f;
	Post.bOverride_AutoExposureSpeedUp = true;
	Post.AutoExposureSpeedUp = 8.f;
	Post.bOverride_AutoExposureSpeedDown = true;
	Post.AutoExposureSpeedDown = 8.f;
}

void AFightingCamera::Apply(const FVector& Location, const FVector& Target, float Fov, float Speed, float DeltaSeconds)
{
	Clock += DeltaSeconds;
	const float Blend = bSnap ? 1.f : 1.f - FMath::Exp(-Speed * DeltaSeconds);
	bSnap = false;
	ShownLocation = FMath::Lerp(ShownLocation, Location, static_cast<double>(Blend));
	ShownTarget = FMath::Lerp(ShownTarget, Target, static_cast<double>(Blend));
	ShownFov = FMath::Lerp(ShownFov, Fov, Blend);

	Trauma = FMath::Max(0.f, Trauma - DeltaSeconds * 2.2f);
	const float Amount = bShakeEnabled ? Trauma * Trauma : 0.f;
	FRotator Rotation = (ShownTarget - ShownLocation).Rotation();
	Rotation.Pitch += Amount * 2.2f * FMath::PerlinNoise1D(Clock * 31.f);
	Rotation.Yaw += Amount * 2.2f * FMath::PerlinNoise1D(Clock * 29.f + 50.f);
	Rotation.Roll += Amount * 3.f * FMath::PerlinNoise1D(Clock * 23.f + 90.f);
	SetActorLocationAndRotation(ShownLocation, Rotation);
	Camera->SetFieldOfView(ShownFov);
}

void AFightingCamera::UpdateMenu(const FVector& InFocus, float Distance, float Height, float YawDegrees, float DeltaSeconds)
{
	Focus = InFocus;
	const FVector Offset = FRotator(0, YawDegrees, 0).Vector() * Distance + FVector(0, 0, Height);
	Apply(Focus + Offset, Focus, BaseFov, 5.f, DeltaSeconds);
}

void AFightingCamera::UpdateMatch(const fc::MatchState& State, const FVector& P0, const FVector& P1, float DeltaSeconds)
{
	const FVector Right = FVector(State.viewX, State.viewY, 0).GetSafeNormal();
	const FVector Into(Right.Y, -Right.X, 0); // camera forward: Unreal is left-handed, so right = up x forward
	const FVector Middle = (P0 + P1) * 0.5;
	Focus = Middle;

	const bool bFrozen = State.freeze > 0;
	if (State.phase != LastPhase && (State.phase == fc::Phase::Intro || State.phase == fc::Phase::RoundCall || State.phase == fc::Phase::WinPose)) bSnap = true;
	if (bFrozen != bWasFrozen) bSnap = true; // hard cut into and out of the ultimate close-up
	LastPhase = State.phase;
	bWasFrozen = bFrozen;

	const float Phase = static_cast<float>(State.phaseFrame) / fc::kFps;
	if (State.phase == fc::Phase::Intro)
	{
		// One sweeping close-up per fighter.
		const int32 Who = State.phaseFrame < 85 ? 0 : 1;
		if (State.phaseFrame == 85) bSnap = true;
		const float Local = Who == 0 ? Phase : Phase - 85.f / 60.f;
		const FVector Subject = Who == 0 ? P0 : P1;
		const FVector Toward = Right * (Who == 0 ? 1.0 : -1.0);
		const FVector Location = Subject + Toward * (230.0 - 40.0 * Local) - Into * (120.0 - 90.0 * Local) + FVector(0, 0, 90.0 + 40.0 * Local);
		Apply(Location, Subject + FVector(0, 0, 112), 48.f, 30.f, DeltaSeconds);
		return;
	}
	if (bFrozen)
	{
		const FVector Subject = State.freezeOwner == 0 ? P0 : P1;
		const FVector Other = State.freezeOwner == 0 ? P1 : P0;
		const FVector Toward = FVector(Other - Subject).GetSafeNormal2D();
		const float Zoom = static_cast<float>(State.freeze) / 48.f;
		Apply(Subject + Toward * (130.0 + 90.0 * Zoom) - Into * 110.0 + FVector(0, 0, 85), Subject + FVector(0, 0, 118), 46.f, 40.f, DeltaSeconds);
		return;
	}
	if ((State.phase == fc::Phase::WinPose || State.phase == fc::Phase::MatchOver) && State.roundWinner < 2)
	{
		const FVector Subject = State.roundWinner == 1 ? P1 : P0;
		const float Angle = FMath::DegreesToRadians(-35.f + 14.f * FMath::Min(Phase, 6.f));
		const FVector Offset = -Into * FMath::Cos(Angle) + Right * FMath::Sin(Angle);
		Apply(Subject + Offset * 330.0 + FVector(0, 0, 70), Subject + FVector(0, 0, 105), 48.f, 8.f, DeltaSeconds);
		return;
	}

	// Gameplay framing: keep both fighters inside the horizontal field of view.
	const double Separation = FVector::Dist2D(P0, P1);
	double HalfWidth = FMath::Max<double>(MinHalfWidth, Separation * 0.5 + Margin);
	const bool bKnockout = State.phase == fc::Phase::RoundOver && State.phaseFrame < 95;
	if (bKnockout) HalfWidth *= 0.72;
	double Distance = HalfWidth / FMath::Tan(FMath::DegreesToRadians(BaseFov * 0.5f));
	// Near the arena edge the camera cannot back away further, so widen the lens instead.
	const double B = -FVector2D::DotProduct(FVector2D(Middle), FVector2D(Into));
	const double Room = -B + FMath::Sqrt(FMath::Max(0.0, B * B + ArenaRadius * ArenaRadius - FVector2D(Middle).SizeSquared()));
	Distance = FMath::Min(Distance, FMath::Max(250.0, Room));
	const float Fov = FMath::Clamp(static_cast<float>(FMath::RadiansToDegrees(2.0 * FMath::Atan(HalfWidth / Distance))), 30.f, 95.f);
	const double Lift = FMath::Max(P0.Z, P1.Z) * 0.35;
	Apply(Middle - Into * Distance + FVector(0, 0, 118.0 + HalfWidth * 0.10 + Lift), FVector(Middle.X, Middle.Y, 100.0 + Lift), Fov, bKnockout ? 5.f : 10.f, DeltaSeconds);
}
