#include "space/Components/JTSCreatureTacticsComponent.h"
#include "GameFramework/PlayerController.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

void UJTSCreatureTacticsComponent::ReleaseMite(const FVector& InitialVelocity)
{
	if (!GetOwner()->HasAuthority() || Tactic != EJTSCreatureTactic::GlowMite) return;
	SetPosture(EJTSCreaturePosture::Hatching, 0);
	FallVelocity = InitialVelocity;
}

void UJTSCreatureTacticsComponent::BurstMite(bool bKilled)
{
	auto* Mite = CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
	if (!Mite->HasAuthority() || Tactic != EJTSCreatureTactic::GlowMite || Mite->IsActorBeingDestroyed()) return;
	if (auto* Boss = Cast<AJTSPlanetBoss>(Mite->GetOwner()))
		if (auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>())
			Rules->MiteBurst(Mite, bKilled, bKilled ? CleanseRadius : BlastRadius, Damage);
	Mite->Destroy();
}

void UJTSCreatureTacticsComponent::UpdateMite(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, float Dt)
{
	auto* Boss = Cast<AJTSPlanetBoss>(Creature.GetOwner());
	const FVector Start = Creature.GetActorLocation();
	if (!IsValid(Boss) || !Boss->Combat->IsEncounterActive() || !Boss->Combat->IsInEncounterArea(Start, 0))
	{
		Creature.Destroy();
		return;
	}
	const double Now = GetWorld()->GetTimeSeconds();
	const FVector Up = AJTSInteriorZone::GetGameplayUp(Planet, Start);
	if (Posture == EJTSCreaturePosture::Hatching)
	{
		// Match the interior gravity used for the players, with the room's local up.
		const FVector Gravity = -Up * 980.f;
		const FVector Next = Start + (FallVelocity + Gravity * (.5f * Dt)) * Dt;
		FallVelocity += Gravity * Dt;
		FJTSPlanetSurfaceHit Hit;
		if (!AJTSInteriorZone::ProjectFloor(&Planet, FVector::PointPlaneProject(Next, Start, Up), Hit))
		{
			Creature.Destroy();
			return;
		}
		if (((Next - Hit.ImpactPoint) | Up) > 0) Creature.SetActorLocation(Next);
		else
		{
			MiteContact = Hit.ImpactPoint;
			Creature.SetActorLocation(MiteContact);
			SetPosture(EJTSCreaturePosture::Landed, LandingDelay);
		}
		return;
	}
	if (Posture == EJTSCreaturePosture::Landed)
	{
		// One small rebound during the first part of the pause, in the floor's gravity frame.
		const float Time = FMath::Clamp(float(Now - StateUntil) + LandingDelay, 0.f, .26f);
		Creature.SetActorLocation(MiteContact + Up * (490.f * Time * (.26f - Time)));
		if (Now < StateUntil) return;
		SetPosture(EJTSCreaturePosture::Attack, 0);
	}
	if (Now < StateUntil) return;
	if (Posture == EJTSCreaturePosture::Warning)
	{
		BurstMite(false);
		return;
	}
	AJTSCharacter* Target = nullptr;
	double Nearest = TNumericLimits<double>::Max();
	for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
	{
		auto* Player = It->Get() ? Cast<AJTSCharacter>(It->Get()->GetPawn()) : nullptr;
		if (!UJTSBossCombatComponent::IsLivingParticipant(Player) || !Boss->Combat->IsInEncounterArea(Player->GetActorLocation(), 0)) continue;
		const double Distance = FVector::Dist(Start, Player->GetActorLocation() - Up * Player->GetSimpleCollisionHalfHeight());
		if (Distance < Nearest) { Nearest = Distance; Target = Player; }
	}
	if (!Target) return;
	if (Nearest <= Creature.AttackReach) SetPosture(EJTSCreaturePosture::Warning, FuseSeconds);
	else Creature.MoveTowards(Target->GetActorLocation(), AttackSpeed, Dt);
}
