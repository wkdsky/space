#include "space/Components/JTSBossStasisCombatComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/OverlapResult.h"
#include "Kismet/GameplayStatics.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
bool StasisObstruction(const AActor& Boss, const FVector& Start, const FVector& End, FHitResult& Hit)
{
	FCollisionQueryParams Query(SCENE_QUERY_STAT(StasisCover), false, &Boss);
	Query.AddIgnoredActor(Boss.GetOwner());
	return Boss.GetWorld()->LineTraceSingleByObjectType(Hit, Start, End, FCollisionObjectQueryParams(ECC_WorldStatic), Query);
}
}

bool UJTSBossStasisCombatComponent::IsPhaseTwo() const
{
	const auto* Phase = GetOwner()->FindComponentByClass<UJTSBossPhaseComponent>();
	return Phase && Phase->PhaseIndex == 1;
}

float UJTSBossStasisCombatComponent::ResolveDamage(float Damage, float ZoneMultiplier, FName Bone) const
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
	const auto Action = Boss->Combat->GetAction();
	const float HP = Boss->Health->GetHealth();
	if (Action == EJTSBossAction::Phase2Transform)
		return FMath::Min(Damage * .2f, FMath::Max(0.f, HP - 1.f));
	const bool bOverload = Action == EJTSBossAction::Stagger;
	if (Phase && Phase->PhaseIndex == 1)
	{
		const bool bPouch = Action == EJTSBossAction::BroodSpawn && Bone.ToString().StartsWith(TEXT("Brood"))
			&& Boss->Combat->GetActionElapsed() < Boss->Combat->GetActionDuration() - Boss->Combat->Attacks.FindChecked(Action).Recovery;
		return Damage * (bOverload ? OverloadMultiplier : bPouch ? ZoneMultiplier : Phase->GetDamageMultiplier());
	}
	const float Hit = Damage * (bOverload ? OverloadMultiplier : ZoneMultiplier * (Phase ? Phase->GetDamageMultiplier() : 1.f));
	if (!Phase || !Phase->Phases.IsValidIndex(1)) return Hit;
	// A single overkill hit must still open the pressure-release window.
	const float Threshold = Boss->Health->GetMaxHealth() * Phase->Phases[1].EnterBelowHealth;
	return HP > Threshold ? FMath::Min(Hit, HP - Threshold) : Hit;
}

FVector UJTSBossStasisCombatComponent::FindAnchor() const
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Arena = Boss->Combat->GetArenaZone();
	if (!Arena || PillarTag.IsNone()) return FVector::ZeroVector;
	const FVector Origin = Boss->GetActorLocation();
	const FVector Up = Boss->GetActorUpVector();
	const FVector Waist = Boss->Mesh->GetSocketLocation(WaistSocket);
	TArray<FOverlapResult> Nearby;
	GetWorld()->OverlapMultiByObjectType(Nearby, Origin, FQuat::Identity, FCollisionObjectQueryParams(ECC_WorldStatic),
		FCollisionShape::MakeSphere(Arena->CircularRadius * 2), FCollisionQueryParams(SCENE_QUERY_STAT(StasisAnchor), false, Boss));
	FVector Anchor = FVector::ZeroVector;
	double Best = -2;
	for (const auto& Result : Nearby)
	{
		auto* Pillar = Result.GetActor();
		if (!Pillar || !Pillar->ActorHasTag(PillarTag) || !Arena->Contains(Pillar->GetActorLocation())) continue;
		const FVector Delta = FVector::VectorPlaneProject(Pillar->GetActorLocation() - Origin, Up);
		const double Score = Delta.GetSafeNormal() | Boss->GetActorForwardVector();
		FHitResult Contact;
		if (Score > Best && StasisObstruction(*Boss, Waist, Origin + Delta + Up * 235 * BodyScale(), Contact)
			&& Contact.GetActor() == Pillar)
		{
			Anchor = Contact.ImpactPoint;
			Best = Score;
		}
	}
	return Anchor;
}

void UJTSBossStasisCombatComponent::Vortex(const FJTSBossAttack& Attack, float Time)
{
	const auto* Boss = GetOwner();
	const FVector Center = Boss->GetActorLocation(), Up = Boss->GetActorUpVector();
	const auto Players = Participants();
	for (int32 Side = 0; Side < 2; ++Side)
	{
		const float Start = Side ? RightSweepDelay : 0.f;
		if (Time < Start || LastActiveTime >= Start + SweepDuration) continue;
		// Fit the angular travel of the tip through the pull, fast middle and braking tail.
		// Test the whole elapsed interval, including both sides if the server skipped a frame.
		const auto Heading = [&](float T)
		{
			const float Frame = FMath::Clamp((T - Start) * 30.f, 0.f, SweepDuration * 30.f);
			const float Degrees = Frame < 4 ? 4.75f * Frame : Frame < 19 ? 19.f + (Frame - 4) * 11.73f
				: 195.f + (Frame - 19) * 5.f;
			return (Degrees - 195.f) * Attack.ArcDegrees / 230.f;
		};
		const float From = Heading(LastActiveTime), To = Heading(Time);
		const FVector Axis = Boss->GetActorForwardVector().RotateAngleAxis((Side ? -1 : 1) * (From + To) * .5f, Up);
		const uint8 Mask = 1 << Side;
		for (auto* Player : Players)
		{
			if (SweepContacts.FindRef(Player) & Mask) continue;
			const FVector Point = Player->GetActorLocation();
			const FVector Delta = FVector::VectorPlaneProject(Point - Center, Up);
			const double Radius = Delta.Size();
			if (Radius > Attack.Reach || Radius < Attack.Radius || FMath::Abs((Point - Center) | Up) > 260 * BodyScale()) continue;
			const double Width = FMath::RadiansToDegrees(FMath::Atan2(Player->GetSimpleCollisionRadius() + 14., Radius));
			if ((Delta.GetSafeNormal() | Axis) < FMath::Cos(FMath::DegreesToRadians((To - From) * .5 + Width))) continue;
			SweepContacts.FindOrAdd(Player) |= Mask;
			FHitResult Hit;
			if (StasisObstruction(*Boss, Center + Up * 95 * BodyScale(), Point, Hit))
			{
				if (Hit.GetActor() && Hit.GetActor()->ActorHasTag(PillarTag))
					MulticastDeflect(Hit.ImpactPoint, Hit.ImpactNormal);
				continue;
			}
			UGameplayStatics::ApplyDamage(Player, Attack.Damage, nullptr, GetOwner(), nullptr);
		}
	}
	LastActiveTime = Time;
}

void UJTSBossStasisCombatComponent::Combo(const FJTSBossAttack& Attack, float Time)
{
	auto* Boss = GetOwner();
	const FVector Up = Boss->GetActorUpVector(), Origin = Boss->GetActorLocation(), Forward = Boss->GetActorForwardVector();
	const float Strikes[] = {0, SecondCutDelay, Attack.Active};
	while (ImpactCount < 3 && Time >= Strikes[ImpactCount])
	{
		const int32 Cut = ImpactCount++;
		const FVector Axis = Forward.RotateAngleAxis(Cut == 0 ? -16. : 16., Up);
		for (auto* Player : Participants())
		{
			const FVector Point = Player->GetActorLocation();
			const FVector Delta = FVector::VectorPlaneProject(Point - Origin, Up);
			const bool bHit = Cut == 2
				? Delta.Size() <= Attack.Reach * .68 && (Delta.GetSafeNormal() | Forward) >= FMath::Cos(FMath::DegreesToRadians(Attack.ArcDegrees * .5f))
				: FMath::PointDistToSegment(Delta, FVector::ZeroVector, Axis * Attack.Reach) <= Attack.Radius;
			FHitResult Hit;
			if (bHit && FMath::Abs((Point - Origin) | Up) <= 240 * BodyScale() && !StasisObstruction(*Boss, Origin + Up * 130 * BodyScale(), Point, Hit))
				UGameplayStatics::ApplyDamage(Player, Attack.Damage * (Cut == 2 ? 1.5f : 1.f), nullptr, Boss, nullptr);
		}
	}
	if (ImpactCount != 3) return;
	// Sweep the interval since the last server update so a hitch cannot let a wave tunnel through a player.
	const float Distance = FMath::Min((Time - Attack.Active) * WaveSpeed, WaveRange);
	if (Distance <= Travel) return;
	for (auto* Player : Participants())
	{
		if (Charged.Contains(Player)) continue;
		const FVector Feet = Player->GetActorLocation() - Up * Player->GetSimpleCollisionHalfHeight();
		if (FMath::Abs((Feet - Origin) | Up) > 38) continue;
		const FVector Delta = FVector::VectorPlaneProject(Feet - Origin, Up);
		for (int32 I = -1; I <= 1; ++I)
		{
			const FVector Axis = Forward.RotateAngleAxis(WaveAngle * I, Up);
			FHitResult Hit;
			if (FMath::PointDistToSegment(Delta, Axis * Travel, Axis * Distance) > WaveHalfWidth
				|| StasisObstruction(*Boss, Origin + Up * 24, Origin + Delta + Up * 24, Hit)) continue;
			Charged.Add(Player);
			UGameplayStatics::ApplyDamage(Player, Attack.Damage, nullptr, Boss, nullptr);
			break;
		}
	}
	Travel = Distance;
}

void UJTSBossStasisCombatComponent::LaunchCrystals(const FJTSBossAttack& Attack)
{
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Arena = Boss->Combat->GetArenaZone();
	const auto Players = Participants();
	if (!Arena || Players.IsEmpty()) return;
	const int32 Count = FMath::Clamp(Players.Num() + 3, 4, 6);
	const FVector Up = Boss->GetActorUpVector(), Forward = Boss->GetActorForwardVector();
	const double ImpactTime = GetWorld()->GetTimeSeconds() + CrystalFlight;
	const float Offset = FMath::FRandRange(0.f, 360.f);
	for (int32 I = 0; I < Count; ++I)
	{
		const FVector Target = Players[I % Players.Num()]->GetActorLocation();
		FJTSPlanetSurfaceHit Floor;
		for (int32 Try = 0; Try < 10; ++Try)
		{
			const FVector Axis = Forward.RotateAngleAxis(Offset + I * 137.5f + Try * 73.f, Up);
			const double Scatter = I < Players.Num() && Try == 0 ? 0. : 365. + 60. * (Try % 4);
			const FVector Sample = Arena->ClampToBounds(Target + Axis * Scatter, Attack.Radius * .55f);
			if (!AJTSInteriorZone::ProjectFloor(Boss->Combat->GetPlanet(), Sample, Floor)
				|| FMath::Abs((Floor.ImpactPoint - Boss->GetActorLocation()) | Up) > 40
				|| Crystals.ContainsByPredicate([&](const auto& C) { return FVector::Dist(C.Ground, Floor.ImpactPoint) < 285; })) continue;
			auto& Shard = Crystals.AddDefaulted_GetRef();
			Shard.Launch = Boss->Mesh->GetSocketLocation(WaistSocket) + (Up * 105 - Forward * (32 * I)
				+ Boss->GetActorRightVector() * (I % 2 ? 40 : -40)) * BodyScale();
			Shard.Ground = Floor.ImpactPoint;
			Shard.ImpactTime = ImpactTime;
			Shard.Radius = Attack.Radius;
			break;
		}
	}
	OnRep_Crystals();
	Boss->ForceNetUpdate();
}

void UJTSBossStasisCombatComponent::FinishSling(const FJTSBossAttack& Attack)
{
	bStopped = true;
	const auto* Boss = GetOwner();
	const FVector Center = Boss->GetActorLocation(), Up = Boss->GetActorUpVector();
	MulticastFinishSling(Center);
	for (auto* Player : Participants())
	{
		const FVector Point = Player->GetActorLocation();
		const FVector Delta = FVector::VectorPlaneProject(Point - Center, Up);
		FHitResult Hit;
		if (FMath::Abs((Point - Center) | Up) > 240 * BodyScale() || Delta.Size() > SlingSweepRadius()
			|| (Delta.GetSafeNormal() | Boss->GetActorForwardVector()) < FMath::Cos(FMath::DegreesToRadians(Attack.ArcDegrees * .5f))
			|| StasisObstruction(*Boss, Center + Up * 120 * BodyScale(), Point, Hit)) continue;
		UGameplayStatics::ApplyDamage(Player, Attack.Damage * .75f, nullptr, GetOwner(), nullptr);
	}
}

void UJTSBossStasisCombatComponent::OnRep_Crystals()
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowCrystals(Crystals);
}

void UJTSBossStasisCombatComponent::MulticastDeflect_Implementation(FVector Contact, FVector Normal)
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowDeflection(Contact, Normal);
}

void UJTSBossStasisCombatComponent::MulticastFinishSling_Implementation(FVector Landing)
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->ShowSlingSweep(Landing);
}
