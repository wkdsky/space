#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Player/JTSCharacter.h"

namespace
{
using A = EJTSBossAction;

FVector PlanarOffset(const AActor& Boss, const APawn& Pawn)
{
	return FVector::VectorPlaneProject(Pawn.GetActorLocation() - Boss.GetActorLocation(), Boss.GetActorUpVector());
}

bool PillarOnRoute(const AActor& Boss, FName Tag, const FVector& Delta, float Radius)
{
	if (Tag.IsNone()) return false;
	const FVector Start = Boss.GetActorLocation() + Boss.GetActorUpVector() * (Radius + 24);
	FHitResult Hit;
	FCollisionQueryParams Query(SCENE_QUERY_STAT(StasisRoute), false, &Boss);
	Query.AddIgnoredActor(Boss.GetOwner());
	return Boss.GetWorld()->SweepSingleByObjectType(Hit, Start, Start + Delta, FQuat::Identity,
		FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(Radius), Query)
		&& Hit.GetActor() && Hit.GetActor()->ActorHasTag(Tag);
}
}

bool UJTSBossStasisCombatComponent::InMeleeShape(A Action, const FJTSBossAttack& Attack, double Along, double Across)
{
	if (Action == A::Bite) return Along >= 0 && Along <= Attack.Reach && FMath::Abs(Across) <= Attack.Radius;
	// Across is signed toward the committed claw. Sweep from the nose out to the flank.
	const double R2 = Along * Along + Across * Across;
	return Across >= 0 && R2 <= FMath::Square(Attack.Reach)
		&& Along >= FMath::Sqrt(R2) * FMath::Cos(FMath::DegreesToRadians(double(Attack.ArcDegrees)));
}

APawn* UJTSBossStasisCombatComponent::SelectTarget(const TMap<A, double>& Cooldowns, double Now, const APawn* Current) const
{
	const auto& Boss = *CastChecked<AJTSPlanetBoss>(GetOwner());
	APawn* Best = nullptr;
	float BestScore = -FLT_MAX;
	const bool bRanged = Cooldowns.FindRef(IsPhaseTwo() ? A::CrystalRain : A::Charge) <= Now;
	for (auto* Player : Participants())
	{
		const FVector Delta = PlanarOffset(Boss, *Player);
		const float Range = Delta.Size();
		if (Range > Boss.Combat->AggroRadius) continue;
		const bool bFront = (Delta.GetSafeNormal() | Boss.GetActorForwardVector()) >= FMath::Cos(FMath::DegreesToRadians(BiteHalfAngle));
		const auto* Bite = Boss.Combat->Attacks.Find(A::Bite);
		const bool bBite = bFront && Bite && Range <= Bite->Reach * BiteCommitFraction && Cooldowns.FindRef(A::Bite) <= Now;
		const bool bSwipe = CanSwipe(*Player, Cooldowns, Now);
		// A nearby threat usually wins. A sustained shooter can pull focus during recovery.
		float Score = 80.f - FMath::Min(Range * .048f, 68.f);
		if (bBite || bSwipe) Score += 28.f;
		if (Range > 1050 && bRanged) Score += 16.f;
		if (Player == Current) Score += 2.f;
		if (LastTarget == Player && Range <= 540 * BodyScale()) Score -= 13.f;
		if (const auto* Entry = Pressure.Find(Player))
			Score += FMath::Min(72.f, Entry->Damage * 1.45f) * FMath::Max(0., 1. - (Now - Entry->Time) / 5.);
		if (Score > BestScore) { BestScore = Score; Best = Player; }
	}
	return Best;
}

bool UJTSBossStasisCombatComponent::CanSwipe(const APawn& Pawn, const TMap<A, double>& Cooldowns, double Now) const
{
	if (Cooldowns.FindRef(A::ClawSwipe) > Now) return false;
	const auto& Boss = *CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Claw = Boss.Combat->Attacks.Find(A::ClawSwipe);
	if (!Claw) return false;
	const FVector Delta = PlanarOffset(Boss, Pawn);
	const double Along = Delta | Boss.GetActorForwardVector();
	const double Across = FMath::Abs(Delta | Boss.GetActorRightVector());
	const double MinAngle = Cooldowns.FindRef(A::Bite) > Now ? 18. : BiteHalfAngle;
	return Along < Delta.Size() * FMath::Cos(FMath::DegreesToRadians(MinAngle))
		&& InMeleeShape(A::ClawSwipe, *Claw, Along, Across);
}

EJTSBossAction UJTSBossStasisCombatComponent::SelectAttack(const APawn& Pawn, const TMap<A, double>& Cooldowns, double Now)
{
	const auto& Boss = *CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto& Attacks = Boss.Combat->Attacks;
	const FVector Delta = PlanarOffset(Boss, Pawn);
	const float Range = Delta.Size();
	const auto Ready = [&](A Action) { return Attacks.Contains(Action) && Cooldowns.FindRef(Action) <= Now; };
	if (CanSwipe(Pawn, Cooldowns, Now)) return A::ClawSwipe;
	if (Ready(A::Bite) && Range <= Attacks.FindChecked(A::Bite).Reach * BiteCommitFraction
		&& (Delta.GetSafeNormal() | Boss.GetActorForwardVector()) >= FMath::Cos(FMath::DegreesToRadians(BiteHalfAngle)))
		return A::Bite;

	const bool bSecond = IsPhaseTwo();
	const auto Dash = bSecond ? A::AnchorSlingshot : A::Charge;
	const auto* DashData = Attacks.Find(Dash);
	const bool bRoute = Range >= 700 && Ready(Dash) && PillarOnRoute(Boss, PillarTag, Delta, DashData->Radius);
	Mites.RemoveAll([](const auto& M) { return !M.IsValid(); });
	const auto Players = Participants();
	int32 Nearby = 0;
	for (auto* Player : Players)
		if (PlanarOffset(Boss, *Player).SizeSquared() <= FMath::Square(1000.)) ++Nearby;

	// Score only attacks which can reach. Traces and frost create short opportunities for follow-ups.
	A Best = Range <= 320 * BodyScale() ? A::Idle : A::Walk;
	float BestScore = 0;
	const auto Offer = [&](A Action, float Score)
	{
		const auto* Attack = Attacks.Find(Action);
		if (!Attack || Cooldowns.FindRef(Action) > Now || Score <= BestScore) return;
		if (Action != A::BroodSpawn && Action != A::Charge && Range > Attack->Reach) return;
		if (Action == A::ScissorSweep && Range < Attack->Radius) return;
		if (Action == A::AnchorSlingshot)
		{
			PendingAnchor = FindAnchor();
			if (PendingAnchor.IsZero()) return;
		}
		Best = Action;
		BestScore = Score;
	};
	if (MiteClass && Mites.Num() < FMath::Clamp(Players.Num() + 3, 4, 6) && (bSecond || Range <= 1050))
	{
		const bool bTrapped = !FrostUntil.IsEmpty() || (!Crystals.IsEmpty() && Range <= 1000);
		const bool bLanes = Range > 750 && !Hazards.IsEmpty();
		Offer(A::BroodSpawn, bTrapped ? 98 : bLanes ? 78 : 30);
	}
	if (bSecond)
	{
		Offer(A::ChainVortex, Range > 680 || Nearby > 1 ? 90 : 62);
		Offer(A::CrossCombo, Range <= 620 * BodyScale() ? 86 : 74);
		Offer(A::CrystalRain, Range > 1300 ? 108 : Range > 1000 ? 91 : 56);
		if (Range >= 600) Offer(A::AnchorSlingshot, bRoute ? 115 : Range > 1000 ? 99 : 42);
	}
	else
	{
		Offer(A::ScissorSweep, Range < 650 * BodyScale() ? 85 : 55);
		Offer(A::LightningWhip, Range > 610 * BodyScale() ? 82 : 68);
		Offer(A::CryoBlast, !Hazards.IsEmpty() || Range < 330 * BodyScale() ? 93 : 50);
		if (Range >= 700) Offer(A::Charge, bRoute || Range > 1000 ? 112 : 38);
	}
	return Best;
}
