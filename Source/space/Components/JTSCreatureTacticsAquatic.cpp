#include "space/Components/JTSCreatureTacticsComponent.h"

#include "Camera/CameraShakeBase.h"
#include "EngineUtils.h"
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
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
        Visibility.AddIgnoredActor(*It);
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
    constexpr float AdultBiteRange = 170.f;
    if (Posture == EJTSCreaturePosture::Warning)
    {
        if (Now < StateUntil) return;
        if (AJTSCharacter* Victim = AquaticBiteTarget.Get(); Pool.GetSubmergedPlayers().Contains(Victim)
            && UJTSMarsPerceptionSubsystem::IsActivePlayer(Victim))
        {
            const FVector Goal = WaterGoal(Victim->GetActorLocation(), true);
            if (FVector::DistSquared(Position, Goal) <= FMath::Square(AdultBiteRange) && CanReach(*Victim, Goal))
            {
                Victim->GetHealthComponent()->ApplyDamage(Damage, nullptr, &Creature);
                if (auto* PC = Cast<APlayerController>(Victim->GetController()); PC && UnderwaterImpactShake)
                    PC->ClientStartCameraShake(UnderwaterImpactShake, .65f);
            }
        }
        AquaticBiteTarget.Reset();
        NextHit = Now + 4.;
        SetPosture(EJTSCreaturePosture::Retreat, 4.);
    }

    AJTSCharacter* Target = nullptr;
    bool bFollowingBeacon = false;
    double Nearest = TNumericLimits<double>::Max();
    for (AJTSCharacter* Player : Pool.GetSubmergedPlayers())
    {
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) continue;
        const FVector Candidate = WaterGoal(Player->GetActorLocation(), true);
        const double Distance = FVector::DistSquared(Position, Candidate);
        const bool bBeacon = !bJuvenile && Pool.HasJuvenileBeacon(*Player);
        const float Sense = bBeacon ? 5200.f : DetectRadius;
        if (Distance > FMath::Square(Sense) || Distance >= Nearest || (!bBeacon && !CanReach(*Player, Candidate))) continue;
        Target = Player;
        Nearest = Distance;
        bFollowingBeacon = bBeacon;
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
    if (Target)
    {
        Goal = WaterGoal(Target->GetActorLocation(), true);
        if (bJuvenile && Nearest < FMath::Square(92.))
        {
            Pool.ReportJuvenileContact(*Target);
            if (Now >= NextHit)
            {
                Target->GetHealthComponent()->ApplyDamage(Damage, nullptr, &Creature);
                NextHit = Now + 2.2 + (Creature.GetUniqueID() % 8) * .11;
            }
            return;
        }
        if (!bJuvenile && Now >= NextHit && Nearest <= FMath::Square(AdultBiteRange * .76) && CanReach(*Target, Goal))
        {
            AquaticBiteTarget = Target;
            SetPosture(EJTSCreaturePosture::Warning, 1.2f);
            return;
        }
        if (bFollowingBeacon && !CanReach(*Target, Goal))
        {
            const FVector Destination = Goal;
            double BestRoute = TNumericLimits<double>::Max();
            for (const double X : {-485., 485.})
            for (const double Y : {-485., 485.})
            {
                const FVector Corner = Frame.TransformPosition(FVector(X, Y, -208.));
                const double Leg = FVector::Distance(Position, Corner);
                if (Leg < 95. || !CanReach(*Target, Corner)) continue;
                const double Route = Leg + FVector::Distance(Corner, Destination);
                if (Route >= BestRoute) continue;
                Goal = Corner;
                BestRoute = Route;
            }
        }
    }
    if (Now >= StateUntil)
    {
        const EJTSCreaturePosture Desired = Target ? EJTSCreaturePosture::Attack : EJTSCreaturePosture::Rest;
        if (Posture != Desired) SetPosture(Desired, 0.f);
    }
    const FVector Difference = Goal - Position;
    if (Difference.SizeSquared() < FMath::Square(12.)) return;
    const FVector Heading = FVector::VectorPlaneProject(Difference, Up).GetSafeNormal();
    const FQuat Desired = Heading.IsNearlyZero() ? Creature.GetActorQuat() : FRotationMatrix::MakeFromXZ(Heading, Up).ToQuat();
    const FQuat Turn = FMath::QInterpConstantTo(Creature.GetActorQuat(), Desired, DeltaSeconds, bJuvenile ? 8.f : 1.3f);
    const float SwimSpeed = AttackSpeed;
    const FVector Travel = (Turn.GetAxisX() + Up*FMath::Clamp(FVector::DotProduct(Difference, Up)/100., -.6, .6))
        .GetSafeNormal() * FMath::Min(SwimSpeed*DeltaSeconds, Difference.Size());
    FCollisionQueryParams Query = Visibility;
    Query.TraceTag = FName(TEXT("AquaticMovement"));
    const FVector Destination = Position + Travel;
    if (!GetWorld()->LineTraceTestByChannel(Position, Destination, ECC_Visibility, Query)
        && Pool.ContainsTacticalLocation(Destination))
        Creature.SetActorLocationAndRotation(Destination, Turn, false, nullptr, ETeleportType::TeleportPhysics);
    else Creature.SetActorRotation(Turn);
}
