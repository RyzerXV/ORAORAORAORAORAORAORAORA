#include "Game/FightFx.h"

#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Game/FightAssets.h"

AFightFx::AFightFx()
{
	PrimaryActorTick.bCanEverTick = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	for (int32 i = 0; i < NumFlashes; ++i)
	{
		UPointLightComponent* Light = CreateDefaultSubobject<UPointLightComponent>(*FString::Printf(TEXT("Flash%d"), i));
		Light->SetupAttachment(RootComponent);
		Light->IntensityUnits = ELightUnits::Unitless;
		Light->SetIntensity(0.f);
		Light->SetAttenuationRadius(450.f);
		Light->SetCastShadows(false);
		Lights.Add(Light);
	}
}

void AFightFx::BeginPlay()
{
	Super::BeginPlay();
	UFightAssets* Assets = GetWorld()->GetSubsystem<UFightAssets>();
	if (!Assets) return;
	fc::Part Part;
	Part.size = { 1.f, 1.f, 1.f };
	Part.glow = true;
	for (int32 i = 0; i < NumParticles; ++i)
	{
		UStaticMeshComponent* Mesh = Assets->AddPart(this, RootComponent, Part, false);
		Mesh->SetVisibility(false);
		Meshes.Add(Mesh);
	}
	Part.shape = fc::Shape::Sphere;
	Part.size = { 38.f, 38.f, 38.f };
	for (int32 i = 0; i < 2; ++i)
	{
		UStaticMeshComponent* Orb = Assets->AddPart(this, RootComponent, Part, false);
		Orb->SetVisibility(false);
		Orbs.Add(Orb);
	}
}

uint32 AFightFx::ElementColor(fc::Fx Element)
{
	switch (Element)
	{
	case fc::Fx::Lightning: return 0x7FC4FF;
	case fc::Fx::Crimson: return 0xFF2E63;
	case fc::Fx::Earth: return 0xFFB02E;
	case fc::Fx::Shadow: return 0x9A4DFF;
	case fc::Fx::Fire: return 0xFF6A1A;
	case fc::Fx::Ice: return 0x9FEFFF;
	case fc::Fx::Slash: return 0xFF3A4C;
	case fc::Fx::Energy: return 0x39FF88;
	default: return 0xFFD27A;
	}
}

void AFightFx::Burst(const FVector& Location, uint32 Color, int32 Count, float Speed, float Size, float Life, float Gravity, bool bGlow, const FVector& Bias)
{
	UFightAssets* Assets = GetWorld()->GetSubsystem<UFightAssets>();
	if (!Assets || Meshes.Num() != NumParticles) return;
	for (int32 i = 0; i < Count; ++i)
	{
		FParticle& P = Particles[NextParticle];
		UStaticMeshComponent* Mesh = Meshes[NextParticle];
		NextParticle = (NextParticle + 1) % NumParticles;
		P.Location = Location;
		P.Velocity = (FMath::VRand() + Bias) * Speed * FMath::FRandRange(0.4f, 1.f);
		P.Age = 0.f;
		P.Life = Life * FMath::FRandRange(0.6f, 1.f);
		P.Size = Size * FMath::FRandRange(0.6f, 1.3f);
		P.Gravity = Gravity;
		Mesh->SetMaterial(0, Assets->GetMaterial(Color, bGlow));
		Mesh->SetVisibility(true);
	}
}

void AFightFx::Trail(const FVector& Location, uint32 Color, float Size)
{
	Burst(Location, Color, 1, 25.f, Size, 0.22f, 0.f, true);
}

void AFightFx::Flash(const FVector& Location, uint32 Color, float Intensity, float Life)
{
	UPointLightComponent* Light = Lights[NextFlash];
	Flashes[NextFlash] = { 0.f, Life, Intensity };
	NextFlash = (NextFlash + 1) % NumFlashes;
	Light->SetWorldLocation(Location);
	Light->SetLightColor(UFightAssets::ToLinear(Color));
}

void AFightFx::Impact(const FVector& Location, const FVector& Direction, fc::Fx Element, bool bHeavy, bool bBlocked)
{
	const uint32 Color = bBlocked ? 0x8FC8FF : ElementColor(Element);
	Burst(Location, Color, bBlocked ? 8 : bHeavy ? 26 : 12, bHeavy ? 620.f : 380.f, bHeavy ? 7.f : 5.f, bHeavy ? 0.45f : 0.28f, 600.f, true, Direction * 0.8);
	if (!bBlocked) Burst(Location, 0xFFFFFF, bHeavy ? 8 : 4, 140.f, bHeavy ? 16.f : 10.f, 0.12f, 0.f, true);
	Flash(Location, Color, bHeavy ? 26000.f : 11000.f, bHeavy ? 0.2f : 0.12f);
	OnImpact(Location, Direction, static_cast<uint8>(Element), bHeavy, bBlocked);
}

void AFightFx::UpdateProjectile(int32 Player, bool bAlive, const FVector& Location, uint32 Color, float DeltaSeconds)
{
	if (!Orbs.IsValidIndex(Player)) return;
	UStaticMeshComponent* Orb = Orbs[Player];
	Orb->SetVisibility(bAlive);
	if (!bAlive) return;
	UFightAssets* Assets = GetWorld()->GetSubsystem<UFightAssets>();
	Orb->SetMaterial(0, Assets->GetMaterial(Color, true));
	Orb->SetWorldLocation(Location);
	Trail(Location + FMath::VRand() * 10.0, Color, 12.f);
	Flash(Location, Color, 9000.f, DeltaSeconds * 3.f);
}

void AFightFx::Clear()
{
	for (int32 i = 0; i < Meshes.Num(); ++i)
	{
		Particles[i].Age = Particles[i].Life;
		Meshes[i]->SetVisibility(false);
	}
	for (UStaticMeshComponent* Orb : Orbs) Orb->SetVisibility(false);
}

void AFightFx::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	for (int32 i = 0; i < Meshes.Num(); ++i)
	{
		FParticle& P = Particles[i];
		if (P.Age >= P.Life) continue;
		P.Age += DeltaSeconds;
		if (P.Age >= P.Life) { Meshes[i]->SetVisibility(false); continue; }
		P.Velocity.Z -= P.Gravity * DeltaSeconds;
		P.Location += P.Velocity * DeltaSeconds;
		if (P.Location.Z < 2.0) { P.Location.Z = 2.0; P.Velocity *= 0.5; P.Velocity.Z = FMath::Abs(P.Velocity.Z); }
		// Stretch along the velocity so fast particles read as sparks.
		const double Stretch = 1.0 + P.Velocity.Size() / 260.0;
		const double Size = P.Size * (1.0 - P.Age / P.Life) / 100.0;
		Meshes[i]->SetWorldTransform(FTransform(P.Velocity.Rotation(), P.Location, FVector(Size * Stretch, Size, Size)));
	}
	for (int32 i = 0; i < NumFlashes; ++i)
	{
		FFlash& F = Flashes[i];
		if (F.Age >= F.Life) { Lights[i]->SetIntensity(0.f); continue; }
		Lights[i]->SetIntensity(F.Intensity * (1.f - F.Age / F.Life));
		F.Age += DeltaSeconds;
	}
}
