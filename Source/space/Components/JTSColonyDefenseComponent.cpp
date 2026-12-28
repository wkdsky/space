#include "space/Components/JTSColonyDefenseComponent.h"
#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "Engine/World.h"
#include "space/Planets/Moon/JTSMoonTactics.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEnemySettlement.h"

namespace
{
	int32 ChooseCount(FIntPoint Range)
	{
		return FMath::RandRange(FMath::Max(0, Range.X), FMath::Max3(0, Range.X, Range.Y));
	}
	int32 Living(const TArray<TWeakObjectPtr<AJTSPlanetSurfaceCreature>>& Residents, bool bOutsideOnly)
	{
		return Residents.FilterByPredicate([bOutsideOnly](const auto& Resident)
		{
			return Resident.IsValid() && Resident->IsAlive() && (!bOutsideOnly || !Resident->IsShelteringInColony());
		}).Num();
	}
}

UJTSColonyDefenseComponent::UJTSColonyDefenseComponent() { PrimaryComponentTick.bCanEverTick = false; }
void UJTSColonyDefenseComponent::Initialize(AJTSPlanetAnchor* Planet, AJTSPlanetEnemySettlement* InWorkers, AJTSPlanetEnemySettlement* InSoldiers)
{
	if (!GetOwner()->HasAuthority() || !IsValid(Planet)) return;
	Deactivate();
	ActivePlanet = Planet; WorkerSettlement = InWorkers; SoldierSettlement = InSoldiers;
	RoamingTarget = ChooseCount(RoamingWorkers);
	NextPatrol = GetWorld()->GetTimeSeconds() + FMath::FRandRange(9.f,14.f);
	GetWorld()->GetTimerManager().SetTimer(ServiceTimer, this, &ThisClass::ServiceColony, 0.2f, true);
}
void UJTSColonyDefenseComponent::Deactivate()
{
	if (UWorld* World = GetWorld()) World->GetTimerManager().ClearTimer(ServiceTimer);
	ActivePlanet.Reset();
	WorkerSettlement.Reset();
	SoldierSettlement.Reset();
	Workers.Reset();
	Soldiers.Reset();
	WorkerDefenders.Reset();
	Aggressors.Reset();
	Delivered = 0;
	NextMeal = 0;
	RoamingTarget = 0;
	SoldierTarget = 0;
	EntranceSequence = 0;
	NextEmergence = 0;
	bAlarmed = false;
}
void UJTSColonyDefenseComponent::RegisterResident(AJTSPlanetSurfaceCreature* Creature, const AJTSPlanetEnemySettlement* Settlement)
{
	if (!GetOwner()->HasAuthority() || !IsValid(Creature)) return;
	if (Settlement == WorkerSettlement.Get()) Workers.AddUnique(Creature);
	else if (Settlement == SoldierSettlement.Get()) Soldiers.AddUnique(Creature);
	else return;
	Creature->ShelterInColony();
}
int32 UJTSColonyDefenseComponent::GetLivingWorkers() const { return Living(Workers, false); }
int32 UJTSColonyDefenseComponent::GetLivingSoldiers() const { return Living(Soldiers, false); }
int32 UJTSColonyDefenseComponent::GetOutsideWorkers() const { return Living(Workers, true); }
int32 UJTSColonyDefenseComponent::GetOutsideSoldiers() const { return Living(Soldiers, true); }

FVector UJTSColonyDefenseComponent::EntranceFor(const AJTSPlanetSurfaceCreature* Creature) const
{
	FVector Result = GetOwner()->GetActorLocation();
	double Best = TNumericLimits<double>::Max();
	for (const FVector& Offset : EntranceOffsets)
	{
		FJTSPlanetSurfaceHit Hit;
		if (!ActivePlanet->ProjectPointToSurface(GetOwner()->GetActorTransform().TransformPosition(Offset), Hit)) continue;
		const double Distance = Creature ? FVector::DistSquared(Creature->GetActorLocation(), Hit.ImpactPoint) : 0;
		if (Distance < Best) { Result = Hit.ImpactPoint; Best = Distance; }
	}
	return Result;
}
bool UJTSColonyDefenseComponent::Release(AJTSPlanetSurfaceCreature* Creature)
{
	if (!Creature || !Creature->IsInsideColony() || EntranceOffsets.IsEmpty()) return false;
	const FVector Offset = EntranceOffsets[EntranceSequence % EntranceOffsets.Num()];
	FJTSPlanetSurfaceHit Mouth, Exit;
	if (!ActivePlanet->ProjectPointToSurface(GetOwner()->GetActorTransform().TransformPosition(Offset), Mouth)) return false;
	const FVector Forward = ActivePlanet->ProjectDirectionToSurfaceTangent(
		GetOwner()->GetActorTransform().TransformVectorNoScale(Offset), Mouth.ImpactPoint).GetSafeNormal();
	if (!ActivePlanet->ProjectPointToSurface(Mouth.ImpactPoint + Forward * ExitDistance, Exit)) return false;
	FJTSPlanetSurfaceFrame Frame;
	if (!ActivePlanet->GetSurfaceFrameAt(Mouth.ImpactPoint, Forward, Frame)) return false;
	if (Creature->MoonTactics())
	{
		auto Occupied = [&](const auto& Roster)
		{
			for (const auto& Other : Roster)
				if (Other.IsValid() && Other->IsAlive() && !Other->IsInsideColony()
					&& FVector::DistSquared(Other->GetActorLocation(),Mouth.ImpactPoint) < 60*60) return true;
			return false;
		};
		if (Occupied(Workers) || Occupied(Soldiers)) { ++EntranceSequence; return false; }
	}
	Creature->LeaveColony(Frame.Transform, Exit.ImpactPoint);
	++EntranceSequence;
	return true;
}
bool UJTSColonyDefenseComponent::OfferFood(AJTSPlanetSurfaceCreature* Worker)
{
	if (!GetOwner()->HasAuthority() || !ActivePlanet.IsValid() || bAlarmed || !Workers.Contains(Worker)
		|| !IsValid(Worker) || !Worker->IsAlive() || Worker->Activity() != EJTSForagerState::Carry
		|| FVector::Dist(EntranceFor(Worker), Worker->GetActorLocation()) > 90) return false;
	++Delivered;
	const double Now = GetWorld()->GetTimeSeconds();
	if (Now < NextMeal || GetOutsideSoldiers() != 0) return true;
	const FVector Mouth = EntranceFor(Worker);
	for (const auto& Other : Workers)
		if (Other.IsValid() && Other->IsAlive() && !Other->IsInsideColony() &&
			FVector::DistSquared(Other->GetActorLocation(),Mouth) < 51*51) return true;
	FJTSPlanetSurfaceFrame Frame;
	if (!ActivePlanet->GetSurfaceFrameAt(Mouth, Worker->GetActorLocation() - Mouth, Frame)) return true;
	for (const auto& Guard : Soldiers)
		if (Guard.IsValid() && Guard->IsAlive() && Guard->IsInsideColony() && Guard->MoonTactics())
		{
			Guard->LeaveColony(Frame.Transform, Mouth);
			Guard->MoonTactics()->ReceiveMeal(Worker);
			NextMeal = Now + 14;
			break;
		}
	return true;
}

void UJTSColonyDefenseComponent::RaiseAlarm(APawn* Attacker)
{
	if (!GetOwner()->HasAuthority() || !ActivePlanet.IsValid() || !IsValid(Attacker) || Attacker->GetWorld() != GetWorld()
		|| FVector::DistSquared(Attacker->GetActorLocation(), GetOwner()->GetActorLocation()) > FMath::Square(DefenseLeash)) return;
	if (const auto* Health = Attacker->FindComponentByClass<UJTSHealthComponent>(); Health && Health->IsDead()) return;
	Aggressors.AddUnique(Attacker);
	if (!bAlarmed)
	{
		bAlarmed = true;
		SoldierTarget = ChooseCount(FightingSoldiers);
		WorkerDefenders.Reset();
		const int32 Count = ChooseCount(FightingWorkers);
		for (const auto& Worker : Workers)
			if (Worker.IsValid() && Worker->IsAlive() && !Worker->IsShelteringInColony() && (!Worker->MoonTactics() || !Worker->MoonTactics()->OnPatrol()) && WorkerDefenders.Num() < Count)
				WorkerDefenders.Add(Worker);
	}
	ServiceColony();
}
void UJTSColonyDefenseComponent::TryPatrol(double Now)
{
	if (Now < NextPatrol || Workers.Num() < 6 || Soldiers.Num() < 4 || !Workers[0]->MoonTactics()) return;
	NextPatrol = Now + 4;
	TArray<AJTSPlanetSurfaceCreature*> Group;
	for (const auto& W : Workers)
	{
		if (W->MoonTactics() && W->MoonTactics()->OnPatrol()) return;
		if (Group.Num()<2 && W->MoonTactics() && W->MoonTactics()->CanPatrol()) Group.Add(W.Get());
	}
	for (const auto& Guard : Soldiers) if (Guard->MoonTactics() && Guard->MoonTactics()->OnPatrol()) return;
	if (Group.Num()!=2 || GetOutsideSoldiers() >= Soldiers.Num()-2) return;
	auto* Host = GetWorld()->GetSubsystem<UJTSPlanetEnemySubsystem>();
	if (!Host) return;
	const auto& Rules = Host->LunarRelations;
	const FVector Origin = GetOwner()->GetActorLocation();
	auto* Planet = ActivePlanet.Get();
	auto* Prey = Host->LunarGrid.FindGrazer(Planet,Origin,Rules.MaxRouteArc);
	if (!Prey) return;
	// Interpolate radial directions, then test the actual triangles around the terminator.
	const FVector Start = Planet->GetRadialUpVector(Origin);
	const FVector Finish = Planet->GetRadialUpVector(Prey->GetActorLocation());
	FJTSPlanetSurfaceHit Hit;
	bool bValid = false;
	for (float Offset : {0.f,.025f,-.025f,.05f,-.05f})
	{
		const FVector Dir = FQuat::Slerp(FQuat::Identity,FQuat::FindBetweenNormals(Start,Finish),
			FMath::Clamp(Rules.RelayFraction+Offset,.1f,.95f)).RotateVector(Start);
		const FVector Point = Planet->GetPlanetCenter()+Dir*FVector::Dist(Origin,Planet->GetPlanetCenter());
		if (Planet->ProjectPointToSurface(Point,Hit) && Group[0]->FindComponentByClass<UJTSPlanetSurfaceSteeringComponent>()->IsWalkable(Planet,Hit))
		{ bValid = true; break; }
	}
	if (!bValid) return;
	for (const auto& Guard : Soldiers)
	{
		if (!Guard->MoonTactics() || !Release(Guard.Get())) continue;
		Group.Add(Guard.Get());
		const float Arc = Planet->ApproximateSurfaceArcDistance(Origin,Hit.ImpactPoint);
		const double Deadline = Now + Arc/300 + 45;
		Prey->MoonTactics()->Patrol(Hit.ImpactPoint,Deadline,0,nullptr);
		for (int32 I=0; I<3; ++I) Group[I]->MoonTactics()->Patrol(Hit.ImpactPoint,Deadline,I,Prey);
		NextPatrol = Now + FMath::Max(60.f,Rules.PatrolPeriod);
		UE_LOG(LogTemp,Log,TEXT("MoonPatrol %.2f %s -> %s arc=%.0f relay=%s %s %s %s reserve=%d"),Now,
			*GetNameSafe(GetOwner()),*Prey->GetName(),Arc,*Hit.ImpactPoint.ToString(),
			*Group[0]->GetName(),*Group[1]->GetName(),*Group[2]->GetName(),Soldiers.Num()-GetOutsideSoldiers());
		return;
	}
}

void UJTSColonyDefenseComponent::ServiceColony()
{
	if (!GetOwner()->HasAuthority() || !ActivePlanet.IsValid()) return;
	auto Prune = [](auto& Residents) { Residents.RemoveAll([](const auto& C) { return !C.IsValid() || !C->IsAlive(); }); };
	Prune(Workers); Prune(Soldiers); Prune(WorkerDefenders);
	const FVector Origin = GetOwner()->GetActorLocation();
	Aggressors.RemoveAll([this, Origin](const auto& Candidate)
	{
		const auto* Pawn = Candidate.Get();
		const auto* Health = Pawn ? Pawn->FindComponentByClass<UJTSHealthComponent>() : nullptr;
		return !Pawn || (Health && Health->IsDead()) || FVector::DistSquared(Pawn->GetActorLocation(), Origin) > FMath::Square(DefenseLeash);
	});
	// Poll only the local contact shell on opt-in towers. Use the actual collision surface.
	if (!bAlarmed && Workers.Num() && Workers[0]->MoonTactics())
	{
		const auto* Tower = GetOwner()->FindComponentByClass<UStaticMeshComponent>();
		for (auto It = GetWorld()->GetPlayerControllerIterator(); Tower && It; ++It)
		{
			APawn* Pawn = It->IsValid() ? It->Get()->GetPawn() : nullptr;
			if (!Pawn || FVector::DistSquared(Pawn->GetActorLocation(), Origin) > FMath::Square(550.f)) continue;
			const auto* HP = Pawn->FindComponentByClass<UJTSHealthComponent>();
			if (HP && HP->IsDead()) continue;
			FVector Contact;
			const float Gap = Tower->GetClosestPointOnCollision(Pawn->GetActorLocation(), Contact);
			if (Gap >= 0 && Gap <= Pawn->GetSimpleCollisionRadius() + 3) { RaiseAlarm(Pawn); return; }
		}
	}
	APawn* Target = Aggressors.IsEmpty() ? nullptr : Aggressors[0].Get();
	if (!Target && bAlarmed)
	{
		bAlarmed = false;
		for (const auto& Worker : WorkerDefenders) Worker->RecallToColony(EntranceFor(Worker.Get()));
		WorkerDefenders.Reset();
		for (const auto& Soldier : Soldiers) Soldier->RecallToColony(EntranceFor(Soldier.Get()));
	}
	if (Target)
	{
		for (const auto& Worker : Workers)
		{
			if (WorkerDefenders.Contains(Worker)) Worker->DefendEntrance(Target, Origin, DefenseLeash, WorkerDefenders.IndexOfByKey(Worker), SoldierTarget + WorkerDefenders.Num());
			else Worker->RecallToColony(EntranceFor(Worker.Get()));
		}
		for (const auto& Soldier : Soldiers)
			if (Soldier->MoonTactics() && Soldier->MoonTactics()->OnPatrol()) Soldier->RecallToColony(EntranceFor(Soldier.Get()));
			else if (!Soldier->IsShelteringInColony()) Soldier->DefendEntrance(Target, Origin, DefenseLeash, WorkerDefenders.Num() + Soldiers.IndexOfByKey(Soldier), SoldierTarget + WorkerDefenders.Num());
	}
	const double Now = GetWorld()->GetTimeSeconds();
	if (!Target) TryPatrol(Now);
	if (Now < NextEmergence) return;
	auto& Roster = Target ? Soldiers : Workers;
	int32 Outside = Target ? GetOutsideSoldiers() : GetOutsideWorkers();
	const int32 Desired = Target ? SoldierTarget : RoamingTarget;
	if (!Target && Outside > Desired)
	{
		for (const auto& Worker : Workers)
			if (Outside > Desired && !Worker->IsShelteringInColony()) { Worker->RecallToColony(EntranceFor(Worker.Get())); --Outside; }
	}
	if (Outside >= Desired) return;
	for (const auto& Resident : Roster)
	{
		if (!Release(Resident.Get())) continue;
		if (Target) Resident->DefendEntrance(Target, Origin, DefenseLeash, WorkerDefenders.Num() + Outside, SoldierTarget + WorkerDefenders.Num());
		NextEmergence = Now + FMath::Max(0.1f, EmergenceInterval);
		break;
	}
}
void UJTSColonyDefenseComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	Deactivate();
	Super::EndPlay(Reason);
}
