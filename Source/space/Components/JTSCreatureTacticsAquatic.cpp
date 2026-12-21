#include "space/Components/JTSCreatureTacticsComponent.h"

#include "Camera/CameraShakeBase.h"
#include "Components/PrimitiveComponent.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

void UJTSCreatureTacticsComponent::UpdateAquaticPatrol(AJTSPlanetSurfaceCreature& Creature, AJTSIcePoolGrid& Pool,
    UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds)
{
    const auto& Frame = Pool.GetActorTransform();
    const FVector Up = Pool.GetActorUpVector();
    const FVector Position = Creature.GetActorLocation();
    const bool bJuvenile = Creature.LifeStage == EJTSCreatureLifeStage::Juvenile;
    const double Now = GetWorld()->GetTimeSeconds();
    FCollisionQueryParams Visibility(SCENE_QUERY_STAT(AquaticSight), false, &Creature);
    TArray<AJTSPlanetSurfaceCreature*, TInlineAllocator<16>> Adults;
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
    {
        Visibility.AddIgnoredActor(*It);
        if (!bJuvenile && *It != &Creature && It->CreatureTactics && It->CreatureTactics->bAquaticPatrol
            && It->LifeStage == EJTSCreatureLifeStage::Adult)
            Adults.Add(*It);
    }
    const auto WaterGoal = [&](const FVector& Point, bool bPursuit)
    {
        FVector Local = Frame.InverseTransformPosition(Point);
        Local.X = FMath::Clamp(Local.X, -1690., 1690.);
        Local.Y = FMath::Clamp(Local.Y, -1690., 1690.);
        Local.Z = bPursuit ? FMath::Clamp(Local.Z - 51., -265., -69.) : (bJuvenile ? -116. : -207.);
        return Frame.TransformPosition(Local);
    };
    const auto CanReach = [&](const AJTSCharacter& Player, const FVector& Goal)
    {
        FCollisionQueryParams Query = Visibility;
        Query.AddIgnoredActor(&Player);
        return !GetWorld()->LineTraceTestByChannel(Position, Goal, ECC_Visibility, Query);
    };
    AJTSCharacter* Target = nullptr;
    int32 Cell = INDEX_NONE;
    double Nearest = FMath::Square(DetectRadius);
    if (bJuvenile)
    {
        for (AJTSCharacter* Player : Pool.GetSubmergedPlayers())
        {
            if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) continue;
            const FVector Candidate = WaterGoal(Player->GetActorLocation(), true);
            const double Distance = FVector::DistSquared(Position, Candidate);
            if (Distance >= Nearest || !CanReach(*Player, Candidate)) continue;
            Target = Player;
            Nearest = Distance;
        }
    }
    else if (!bPassive && Now >= NextHit)
    {
        // Only footsteps on load-bearing ice carry through the surface. A beacon in water
        // must never keep the adult locked on to a swimmer.
        for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
        {
            if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) continue;
            const auto* Move = It->GetCharacterMovement();
            if (!Move->IsMovingOnGround() || Move->CurrentFloor.HitResult.GetActor() != &Pool) continue;
            const FVector Feet = It->GetActorLocation() - It->GetActorUpVector() * It->GetSimpleCollisionHalfHeight();
            const double Distance = FVector::VectorPlaneProject(Feet - Position, Up).SizeSquared();
            if (Distance >= Nearest || Pool.IsSubmergedAt(Feet)) continue;
            // The capsule can balance on a neighbouring edge after the floe under its
            // centre breaks. Follow the actual load-bearing mesh, never the hole.
            const UPrimitiveComponent* Support = Move->CurrentFloor.HitResult.GetComponent();
            if (!Support) continue;
            const int32 Candidate = Pool.CellAt(Support->GetComponentLocation());
            if (Candidate == INDEX_NONE || Pool.GetCellCollision(Candidate) != Support
                || Pool.GetCellState(Candidate) == EJTSIceCellState::Broken) continue;
            const FVector Below = Feet - Up * 125.;
            if (!CanReach(**It, Below)) continue;
            Cell = Candidate;
            Target = *It;
            Nearest = Distance;
        }
    }

    const FVector LocalHome = Frame.InverseTransformPosition(Home);
    const double Phase = Now * (bJuvenile ? .73 : .32) + Creature.GetUniqueID() * .618;
    FVector Goal = WaterGoal(Frame.TransformPosition(LocalHome +
        FVector(FMath::Cos(Phase) * 390., FMath::Sin(Phase) * 270., 0)), false);
    if (!Target && bJuvenile)
    {
        const int32 Felt = Perception.FindIceAmbushCell(Pool, Position, DetectRadius);
        if (Felt != INDEX_NONE) Goal = WaterGoal(Pool.GetCellCenter(Felt), false);
    }
    if (Target && bJuvenile)
    {
        Goal = WaterGoal(Target->GetActorLocation(), true);
        if (Nearest < FMath::Square(92.))
        {
            Pool.ReportJuvenileContact(*Target);
            if (Now >= NextHit)
            {
                Target->GetHealthComponent()->ApplyDamage(Damage, nullptr, &Creature);
                NextHit = Now + 2.2 + (Creature.GetUniqueID() % 8) * .11;
            }
            return;
        }
    }
    if (!bJuvenile)
    {
        // A chase can end across the island from home. Route the return along
        // the open sector's corners instead of swimming into the island wall.
        constexpr double CornerOffset = FJTSB3VoronoiIce::ZoneSize * .5;
        if (!Target && FVector::DistSquared(Position, Goal) > FMath::Square(CornerOffset)
            && GetWorld()->LineTraceTestByChannel(Position, Goal, ECC_Visibility, Visibility))
        {
            const FVector HomeGoal = Goal;
            double Best = TNumericLimits<double>::Max();
            for (double X : {-CornerOffset, CornerOffset})
            for (double Y : {-CornerOffset, CornerOffset})
            {
                const FVector Corner = WaterGoal(Frame.TransformPosition(FVector(X, Y, 0)), false);
                const double Leg = FVector::Distance(Position, Corner);
                const double Length = Leg + FVector::Distance(Corner, HomeGoal);
                if (Leg < 80. || Length >= Best ||
                    GetWorld()->LineTraceTestByChannel(Position, Corner, ECC_Visibility, Visibility)) continue;
                Goal = Corner;
                Best = Length;
            }
        }
        const bool bStopped = Target && FVector::VectorPlaneProject(Target->GetVelocity(), Up).SizeSquared() < FMath::Square(35.);
        const bool bSame = Target && Target == IcePursuitTarget.Get() && Cell == IceBreachCell;
        if (!bSame || !bStopped) NextIceSense = Now + .2;
        IcePursuitTarget = Target;
        IceBreachCell = Cell;

        // The closest hunter leads. The others follow on the flanks instead of stacking
        // multiple warnings and impacts on one floe.
        bool bLead = Target != nullptr;
        if (Target)
        {
            FVector Local = Frame.InverseTransformPosition(Target->GetActorLocation());
            Local.Z = -125.;
            Goal = Frame.TransformPosition(Local);
            for (const auto* Other : Adults)
            {
                const auto* Tactics = Other->CreatureTactics.Get();
                if (Tactics->IceBreachCell != Cell || Tactics->IcePool.Get() != &Pool || !Other->IsAlive()) continue;
                const double Distance = FVector::VectorPlaneProject(Other->GetActorLocation() - Goal, Up).SizeSquared();
                if (Tactics->Posture == EJTSCreaturePosture::Warning ||
                    (Posture != EJTSCreaturePosture::Warning && (Distance < Nearest ||
                     (Distance == Nearest && Other->GetUniqueID() < Creature.GetUniqueID()))))
                {
                    bLead = false;
                    Goal = WaterGoal(Goal + FVector::VectorPlaneProject(Home - Goal, Up).GetSafeNormal() * 285., false);
                    break;
                }
            }
        }

        constexpr float Windup = .45f;
        if (bLead && bStopped && bSame && Nearest <= FMath::Square(100.) && Now >= NextIceSense)
        {
            if (Posture != EJTSCreaturePosture::Warning)
            {
                SetPosture(EJTSCreaturePosture::Warning, Windup);
                Pool.MulticastAquaticCue(Pool.GetCellCenter(Cell), true);
            }
            const double Rise = FMath::Clamp(1. - (StateUntil - Now) / Windup, 0., 1.);
            Goal += Up * (76. * Rise * Rise);
            if (Now >= StateUntil && FVector::DistSquared(Position, Goal) <= FMath::Square(75.))
            {
                const float Impact = Pool.GetCellState(Cell) == EJTSIceCellState::Thick ? 72.f : Pool.GetDurability(Cell);
                if (Pool.DamageCell(Cell, Impact))
                    if (auto* PC = Cast<APlayerController>(Target->GetController()); PC && UnderwaterImpactShake)
                        PC->ClientStartCameraShake(UnderwaterImpactShake, .45f);
                IcePursuitTarget.Reset();
                IceBreachCell = INDEX_NONE;
                NextHit = Now + 2.5;
                SetPosture(EJTSCreaturePosture::Retreat, 2.5f);
                return;
            }
        }
        else if (Posture == EJTSCreaturePosture::Warning)
            SetPosture(Target ? EJTSCreaturePosture::Attack : EJTSCreaturePosture::Rest, 0.f);
    }
    if (Now >= StateUntil && Posture != EJTSCreaturePosture::Warning)
    {
        const EJTSCreaturePosture Desired = Target ? EJTSCreaturePosture::Attack : EJTSCreaturePosture::Rest;
        if (Posture != Desired) SetPosture(Desired, 0.f);
    }
    const FVector Difference = Goal - Position;
    if (Difference.SizeSquared() < FMath::Square(12.)) return;
    const FVector Heading = FVector::VectorPlaneProject(Difference, Up).GetSafeNormal();
    const FQuat Desired = Heading.IsNearlyZero() ? Creature.GetActorQuat() : FRotationMatrix::MakeFromXZ(Heading, Up).ToQuat();
    const FQuat Turn = FMath::QInterpConstantTo(Creature.GetActorQuat(), Desired, DeltaSeconds, bJuvenile ? 8.f : 4.5f);
    const float SwimSpeed = AttackSpeed * (bJuvenile || Target ? 1.f : .4f);
    const FVector Travel = !bJuvenile ? Difference.GetClampedToMaxSize(SwimSpeed * DeltaSeconds) :
        (Turn.GetAxisX() + Up*FMath::Clamp(FVector::DotProduct(Difference, Up)/100., -.6, .6))
        .GetSafeNormal() * FMath::Min(SwimSpeed*DeltaSeconds, Difference.Size());
    FCollisionQueryParams Query = Visibility;
    Query.TraceTag = FName(TEXT("AquaticMovement"));
    const FVector Destination = Position + Travel;
    if (!GetWorld()->LineTraceTestByChannel(Position, Destination, ECC_Visibility, Query)
        && Pool.ContainsTacticalLocation(Destination))
        Creature.SetActorLocationAndRotation(Destination, Turn, false, nullptr, ETeleportType::TeleportPhysics);
    else Creature.SetActorRotation(Turn);
}
