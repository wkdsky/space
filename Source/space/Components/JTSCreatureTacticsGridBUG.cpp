#include "space/Components/JTSCreatureTacticsComponent.h"

#include "Components/BoxComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/JTSPlanetAnchor.h"

void UJTSCreatureTacticsComponent::ConfigureGridBUG(AJTSPlanetSurfaceCreature& Creature)
{
    Creature.CombatBody->AttachToComponent(Creature.GetRootComponent(), FAttachmentTransformRules::KeepRelativeTransform);
    Creature.CombatBody->SetRelativeLocation(GridBUGHitCenter);
    Creature.CombatBody->SetBoxExtent(GridBUGHitHalfExtent);
    if (GetNetMode() != NM_DedicatedServer)
        GridBUGMaterial = Creature.Mesh->CreateDynamicMaterialInstance(0);
    if (Creature.HasAuthority())
        Creature.Health->OnDamaged.AddDynamic(this, &ThisClass::OnGridBUGDamaged);
}

void UJTSCreatureTacticsComponent::OnGridBUGDamaged(float, float, float, AActor*)
{
    if (GetOwner()->HasAuthority() && GridBUGStunSeconds > 0)
        SetPosture(EJTSCreaturePosture::Stunned, GridBUGStunSeconds);
}

void UJTSCreatureTacticsComponent::SetGridBUGRoute(TArray<FVector> Waypoints, const FVector& Facing, bool bAtStation)
{
    if (!GetOwner()->HasAuthority() || Waypoints.IsEmpty()) return;
    LocalPatrolPoints.Reset();
    GridBUGRoute = MoveTemp(Waypoints);
    GridBUGFacing = Facing.GetSafeNormal();
    bAtGridBUGStation = bAtStation;
    GridBUGWaypoint = bAtStation ? GridBUGRoute.Num() - 1 : FMath::Min(1, GridBUGRoute.Num() - 1);
}

void UJTSCreatureTacticsComponent::UpdateGridBUG(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet, float DeltaSeconds)
{
    const double Now = GetWorld()->GetTimeSeconds();
    if (Posture == EJTSCreaturePosture::Stunned && Now < StateUntil) return;

    const FVector Origin = Creature.GetActorLocation();
    const FVector Up = Planet.GetRadialUpVector(Origin);
    const FVector Sight = Origin + Up * GridBUGHitCenter.Z;
    AJTSCharacter* Target = nullptr;
    double BestDistance = FMath::Square(DetectRadius);
    for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
    {
        auto* Candidate = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
        if (!IsValid(Candidate) || Candidate->IsBoarded() || Candidate->GetHealthComponent()->IsDead()) continue;
        const double Distance = FVector::DistSquared(Sight, Candidate->GetActorLocation());
        if (Distance >= BestDistance) continue;

        FCollisionQueryParams Query(SCENE_QUERY_STAT(GridBUGSight), false, &Creature);
        Query.AddIgnoredActor(Candidate);
        FHitResult Obstacle;
        // Drones share a lane. A drone ahead must not mask a nearby player.
        while (GetWorld()->LineTraceSingleByChannel(Obstacle, Sight, Candidate->GetActorLocation(), ECC_Visibility, Query))
        {
            const auto* Actor = Obstacle.GetActor();
            const auto* Tactics = Actor ? Actor->FindComponentByClass<UJTSCreatureTacticsComponent>() : nullptr;
            if (!Tactics || Tactics->Tactic != EJTSCreatureTactic::GridBUG) break;
            Query.AddIgnoredActor(Actor);
            Obstacle.Reset();
        }
        if (Obstacle.bBlockingHit) continue;
        Target = Candidate;
        BestDistance = Distance;
    }

    if (Target)
    {
        bAtGridBUGStation = false;
        const bool bLunging = Posture == EJTSCreaturePosture::Attack && Now < StateUntil;
        if (!bLunging && Now >= NextHit && BestDistance <= FMath::Square(GridBUGLungeRange))
        {
            SetPosture(EJTSCreaturePosture::Attack, .34f);
            Creature.SetState(EJTSForagerState::Attack, .34f);
            NextHit = Now + Creature.AttackInterval;
        }
        else if (!bLunging && Posture != EJTSCreaturePosture::Warning)
        {
            SetPosture(EJTSCreaturePosture::Warning, 0.f);
            Creature.SetState(EJTSForagerState::Flee, 0.f);
        }

        if (Posture == EJTSCreaturePosture::Attack && !bHit && Now + .24 >= StateUntil
            && BestDistance <= FMath::Square(Creature.AttackReach))
        {
            Target->GetHealthComponent()->ApplyDamage(Damage, nullptr, &Creature);
            bHit = true;
        }
        if (BestDistance > FMath::Square(Creature.AttackReach * .65f))
            Creature.MoveTowards(Target->GetActorLocation(), AttackSpeed * (Posture == EJTSCreaturePosture::Attack ? 1.5f : 1.f), DeltaSeconds);
        return;
    }

    if (Posture != EJTSCreaturePosture::Rest) SetPosture(EJTSCreaturePosture::Rest, 0.f);
    if (GridBUGRoute.IsEmpty() && LocalPatrolPoints.Num() > 1)
    {
        for (const FVector& Local : LocalPatrolPoints)
            GridBUGRoute.Add(Creature.GetActorTransform().TransformPositionNoScale(Local));
    }
    const auto IsNear = [&](const FVector& Waypoint)
    {
        return FVector::VectorPlaneProject(Waypoint - Origin, Up).SizeSquared() <= FMath::Square(45.f);
    };
    while (GridBUGWaypoint + 1 < GridBUGRoute.Num() && IsNear(GridBUGRoute[GridBUGWaypoint]))
        ++GridBUGWaypoint;
    if (LocalPatrolPoints.Num() > 1 && GridBUGRoute.IsValidIndex(GridBUGWaypoint)
        && GridBUGWaypoint == GridBUGRoute.Num() - 1 && IsNear(GridBUGRoute.Last()))
        GridBUGWaypoint = 0;
    if (GridBUGRoute.IsValidIndex(GridBUGWaypoint) && !IsNear(GridBUGRoute[GridBUGWaypoint]))
    {
        if (Creature.State != EJTSForagerState::Walk) Creature.SetState(EJTSForagerState::Walk, 0.f);
        Creature.MoveTowards(GridBUGRoute[GridBUGWaypoint], GridBUGPatrolSpeed, DeltaSeconds);
        return;
    }

    bAtGridBUGStation = !GridBUGRoute.IsEmpty();
    if (Creature.State != EJTSForagerState::Idle) Creature.SetState(EJTSForagerState::Idle, 0.f);
    if (bAtGridBUGStation)
    {
        const double Phase = Now * .85 + FMath::Fmod(Origin.Y, 7.);
        const FVector FloorUp = Creature.GetActorUpVector();
        const FVector Heading = GridBUGFacing.RotateAngleAxis(FMath::Sin(Phase) * 22., FloorUp);
        const FQuat Facing = FRotationMatrix::MakeFromZX(FloorUp, Heading).ToQuat();
        Creature.SetActorRotation(FQuat::Slerp(Creature.GetActorQuat(), Facing, FMath::Min(DeltaSeconds * 3.f, 1.f)));
    }
}
