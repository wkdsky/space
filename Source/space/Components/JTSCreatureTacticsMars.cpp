#include "space/Components/JTSCreatureTacticsComponent.h"

#include "Components/SphereComponent.h"
#include "Components/BoxComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
constexpr float RollSpeed = 900.f;
constexpr double RollGroundHeight = 80.;
constexpr double RollPlatformHeight = 95.;
constexpr float MothContactRange = 170.f;
constexpr float BurrowLungeTime = .86f;
constexpr float BurrowContactInterval = 1.1f;
const FName B2Restarted(TEXT("Mars_B2_Restarted"));

float AmbushWarningSeconds(const UWorld& World)
{
    const auto* State = World.GetGameState();
    int32 Players = State ? State->PlayerArray.Num() : 0;
    if (Players == 0)
        for (TActorIterator<AJTSCharacter> It(&World); It && Players < 2; ++It)
            if (UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) ++Players;
    return Players > 1 ? 1.f : 1.25f;
}
}

void UJTSCreatureTacticsComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if (UWorld* World = GetWorld())
    {
        if (Posture == EJTSCreaturePosture::Warning)
            if (auto* Pool = IcePool.Get(); Pool && !Pool->IsActorBeingDestroyed()) Pool->SetCellWarning(IceBreachCell, false);
        World->GetTimerManager().ClearTimer(ReformTimer);
        World->GetTimerManager().ClearTimer(StunEffectTimer);
        World->GetTimerManager().ClearTimer(RollVisualTimer);
        World->GetTimerManager().ClearTimer(BurrowPoseTimer);
        if (auto* System = World->GetSubsystem<UJTSMarsPerceptionSubsystem>()) System->SetMothObstruction(GetOwner(), nullptr);
    }
    Super::EndPlay(Reason);
}

void UJTSCreatureTacticsComponent::UpdateIceAmbush(AJTSPlanetSurfaceCreature& Creature,
    UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds)
{
    if (!IcePool.IsValid()) IcePool = Perception.FindIcePool(Home);
    auto* Pool = IcePool.Get();
    if (!Pool || !Creature.IsAlive() || bPassive) return;
    const FVector Up = Pool->GetActorUpVector();
    const FVector Below = Up * FMath::Min(100.f, Pool->PoolDepth * .5f);
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bRestarting = Pool->IsRestarting();

    if (Posture == EJTSCreaturePosture::Warning)
    {
        if (Now < StateUntil) return;
        Pool->SetCellWarning(IceBreachCell, false);
        Pool->DamageCell(IceBreachCell, 35);
        Creature.SetActorLocation(Pool->GetCellCenter(IceBreachCell) + Up * 12, false, nullptr, ETeleportType::TeleportPhysics);
        Creature.SetState(EJTSForagerState::Attack, 0);
        SetPosture(EJTSCreaturePosture::Attack, FMath::FRandRange(6.f, 8.f));
        return;
    }

    if (Posture == EJTSCreaturePosture::Attack)
    {
        const FVector Breach = Pool->GetCellCenter(IceBreachCell);
        if (Now >= StateUntil)
        {
            SetPosture(EJTSCreaturePosture::Retreat, bRestarting ? 1.f : 2.5f);
            Creature.SetActorLocation(Breach - Below, false, nullptr, ETeleportType::TeleportPhysics);
            return;
        }

        AJTSCharacter* Target = nullptr;
        double Best = FMath::Square(550.);
        for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
        {
            if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) continue;
            const FVector Location = It->GetActorLocation();
            const double Distance = FVector::DistSquared(Location, Creature.GetActorLocation());
            if (Distance >= Best || FVector::DistSquared(Location, Breach) > FMath::Square(600.)) continue;
            const FVector Jaw = Creature.GetActorLocation() + Up * 48;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(B3IcegillBite), false, &Creature);
            Query.AddIgnoredActor(*It);
            if (GetWorld()->LineTraceTestByChannel(Jaw, Location, ECC_Visibility, Query)) continue;
            Target = *It;
            Best = Distance;
        }
        if (Target && Best < FMath::Square(175.) && Now >= NextHit)
        {
            Target->GetHealthComponent()->ApplyDamage(Damage, nullptr, &Creature);
            NextHit = Now + 1.8;
        }
        else if (Target && Best >= FMath::Square(135.))
        {
            const FVector Relative = FVector::VectorPlaneProject(Target->GetActorLocation() - Creature.GetActorLocation(), Up);
            const FVector Forward = Relative.GetSafeNormal();
            if (!Forward.IsNearlyZero())
            {
                const FVector Destination = Creature.GetActorLocation() + Forward * FMath::Min(Relative.Size(), AttackSpeed * DeltaSeconds);
                FCollisionQueryParams Query(SCENE_QUERY_STAT(B3IcegillCrawl), false, &Creature);
                Query.AddIgnoredActor(Target);
                if (!GetWorld()->LineTraceTestByChannel(Creature.GetActorLocation() + Up * 30, Destination + Up * 30,
                    ECC_Visibility, Query))
                {
                    Creature.SetActorLocationAndRotation(Destination,
                        FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
                }
            }
        }
        return;
    }

    if (Posture == EJTSCreaturePosture::Retreat)
    {
        if (Now < StateUntil) return;
        SetPosture(EJTSCreaturePosture::Rest, bRestarting ? .55f : 1.4f);
    }

    if (Now >= StateUntil && Now >= NextIceSense)
    {
        NextIceSense = Now + (bRestarting ? .08 : .2);
        const int32 Cell = Perception.FindIceAmbushCell(*Pool, Creature.GetActorLocation(),
            DetectRadius * (bRestarting ? 1.35f : 1.f));
        if (Cell != INDEX_NONE)
        {
            IceBreachCell = Cell;
            Pool->SetCellWarning(Cell, true);
            SetPosture(EJTSCreaturePosture::Warning, AmbushWarningSeconds(*GetWorld()));
            Creature.SetActorLocation(Pool->GetCellCenter(Cell) - Below, false, nullptr, ETeleportType::TeleportPhysics);
            return;
        }
    }

    const FVector LocalHome = Pool->GetActorTransform().InverseTransformPosition(Home);
    const double Phase = Now * (bRestarting ? 1.35 : .55) + Creature.GetUniqueID() * .618;
    FVector LocalGoal(LocalHome.X + FMath::Cos(Phase) * 420, LocalHome.Y + FMath::Sin(Phase) * 420, 0);
    const double LimitX = Pool->Cols * AJTSIcePoolGrid::CellSize / 2 - 30;
    const double LimitY = Pool->Rows * AJTSIcePoolGrid::CellSize / 2 - 30;
    LocalGoal.X = FMath::Clamp(LocalGoal.X, -LimitX, LimitX);
    LocalGoal.Y = FMath::Clamp(LocalGoal.Y, -LimitY, LimitY);
    const FVector Goal = Pool->GetActorTransform().TransformPosition(LocalGoal) - Below;
    const FVector Step = (Goal - Creature.GetActorLocation()).GetClampedToMaxSize(DeltaSeconds * (bRestarting ? 340 : 160));
    Creature.SetActorLocation(Creature.GetActorLocation() + Step, false, nullptr, ETeleportType::TeleportPhysics);
}

void UJTSCreatureTacticsComponent::UpdateIcePatrol(AJTSPlanetSurfaceCreature& Creature,
    UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds)
{
    if (!IcePool.IsValid()) IcePool = Perception.FindIcePool(Home);
    auto* Pool = IcePool.Get();
    if (!Pool) return;
    if (bAquaticPatrol && Pool->bVoronoi)
    {
        UpdateAquaticPatrol(Creature, *Pool, Perception, DeltaSeconds);
        return;
    }

    const FTransform Frame = Pool->GetActorTransform();
    const FVector Position = Creature.GetActorLocation();
    const FVector Up = Pool->GetActorUpVector();
    const double Depth = FMath::Min(112., Pool->PoolDepth * .55);
    const double Now = GetWorld()->GetTimeSeconds();
    const auto SwimPoint = [&Frame, Pool, Depth](const FVector& Point)
    {
        FVector Local = Frame.InverseTransformPosition(Point);
        const double X = Pool->Cols * AJTSIcePoolGrid::CellSize * .5 - 80.;
        const double Y = Pool->Rows * AJTSIcePoolGrid::CellSize * .5 - 80.;
        Local.X = FMath::Clamp(Local.X, -X, X);
        Local.Y = FMath::Clamp(Local.Y, -Y, Y);
        Local.Z = -Depth;
        return Frame.TransformPosition(Local);
    };

    if (FMath::Abs(Frame.InverseTransformPosition(Position).Z + Depth) > 35.)
    {
        Creature.SetActorLocation(SwimPoint(Position), false, nullptr, ETeleportType::TeleportPhysics);
        return;
    }

    AJTSCharacter* Target = nullptr;
    double Nearest = FMath::Square(DetectRadius);
    for (AJTSCharacter* Player : Pool->GetSubmergedPlayers())
    {
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) continue;
        const FVector Goal = SwimPoint(Player->GetActorLocation());
        const double Distance = FVector::DistSquared(Position, Goal);
        if (Distance >= Nearest) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(B3PatrolSight), false, &Creature);
        Query.AddIgnoredActor(Player);
        if (GetWorld()->LineTraceTestByChannel(Position, Goal, ECC_Visibility, Query)) continue;
        Nearest = Distance;
        Target = Player;
    }

    const auto NextPosture = Target ? EJTSCreaturePosture::Attack : EJTSCreaturePosture::Rest;
    if (Posture != NextPosture)
    {
        SetPosture(NextPosture, 0);
        Creature.SetState(Target ? EJTSForagerState::Attack : EJTSForagerState::Idle, 0);
    }
    const FVector LocalHome = Frame.InverseTransformPosition(Home);
    const double Phase = Now * .59 + Creature.GetUniqueID() * .618;
    const FVector PatrolPoint = Frame.TransformPosition(LocalHome +
        FVector(FMath::Cos(Phase) * 520, FMath::Sin(Phase) * 360, 0));
    const FVector Goal = SwimPoint(Target ? Target->GetActorLocation() : PatrolPoint);
    const FVector Difference = Goal - Position;
    if (Target && Nearest < FMath::Square(127.) && Now >= NextHit)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(B3PatrolBite), false, &Creature);
        Query.AddIgnoredActor(Target);
        if (!GetWorld()->LineTraceTestByChannel(Position, Target->GetActorLocation(), ECC_Visibility, Query)
            && Pool->ApplyPatrolBite(*Target, Damage, Creature))
        {
            NextHit = Now + 1.8;
        }
    }
    if (Target && Nearest < FMath::Square(85.)) return;

    const FVector Step = Difference.GetClampedToMaxSize(DeltaSeconds * (Target ? AttackSpeed : 235.f));
    const FVector Heading = FVector::VectorPlaneProject(Difference, Up).GetSafeNormal();
    if (Step.IsNearlyZero()) return;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(B3PatrolMovement), false, &Creature);
    const FVector Destination = Position + Step;
    if (GetWorld()->LineTraceTestByChannel(Position, Destination, ECC_Visibility, Query)) return;
    const FQuat Rotation = Heading.IsNearlyZero() ? Creature.GetActorQuat()
        : FRotationMatrix::MakeFromXZ(Heading.RotateAngleAxis(FMath::Sin(Now * 14.) * 9., Up), Up).ToQuat();
    Creature.SetActorLocationAndRotation(Destination, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
}

void UJTSCreatureTacticsComponent::CreateBurrowWarning()
{
    if (!BurrowDustMesh || GetWorld()->GetNetMode() == NM_DedicatedServer) return;
    BurrowWarning = NewObject<UInstancedStaticMeshComponent>(GetOwner(), TEXT("BurrowWarning"));
    BurrowWarning->SetupAttachment(GetOwner()->GetRootComponent());
    BurrowWarning->SetStaticMesh(BurrowDustMesh);
    if (BurrowDustMaterial) BurrowWarning->SetMaterial(0, BurrowDustMaterial);
    BurrowWarning->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    BurrowWarning->SetCanEverAffectNavigation(false);
    BurrowWarning->SetVisibility(false);
    BurrowWarning->RegisterComponent();
    constexpr int32 DustPuffs = 24;
    for (int32 Index = 0; Index < DustPuffs; ++Index)
    {
        const float Angle = (2 * PI / DustPuffs) * Index;
        const float Radius = 151 + (Index % 3 - 1) * 12;
        const FVector Location(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 8 + (Index % 4) * 6);
        BurrowWarning->AddInstance(FTransform(FRotator(0, Angle * 180 / PI, 0), Location, FVector(.36, .58, .18)));
    }
}

double UJTSCreatureTacticsComponent::GetBurrowTime() const
{
    const auto* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

void UJTSCreatureTacticsComponent::UpdateBurrowPose()
{
    if (AdultWormMesh && WormTransition)
    {
        UpdateThermalWorm();
        if (bIsTamed || WormProgress() > 0.)
        {
            if (BurrowHitBox) BurrowHitBox->SetRelativeLocationAndRotation(
                FVector(0, 0, BurrowHitHalfExtent.Z), FRotator::ZeroRotator);
            return;
        }
        if (Posture != EJTSCreaturePosture::Attack && Posture != EJTSCreaturePosture::Retreat)
        {
            GetWorld()->GetTimerManager().ClearTimer(BurrowPoseTimer);
            GetOwner()->SetActorEnableCollision(false);
            CastChecked<AJTSPlanetSurfaceCreature>(GetOwner())->Mesh->SetVisibility(false);
            return;
        }
    }
    if (RoomWormMode != EJTSRoomWormMode::None)
    {
        UpdateRoomWormPose();
        return;
    }
    if (Posture != EJTSCreaturePosture::Attack) return;
    const double Age = FMath::Max(0., GetBurrowTime() - BurrowAttackStarted);
    const auto Ease = [](double AgeSeconds, double Start, double End)
    {
        return FMath::SmoothStep(Start, End, AgeSeconds);
    };
    const double Rise = Ease(Age, 0., .42);
    const double Windup = Ease(Age, .34, .69) - Ease(Age, .69, BurrowLungeTime);
    const double Strike = Ease(Age, .68, BurrowLungeTime) - Ease(Age, BurrowLungeTime + .12, 1.42);
    const FVector Offset((bBurrowSweep ? 50. : 105.) * Strike - 24. * Windup,
        bBurrowSweep ? (Rise * -55. + 160. * Ease(Age, .64, 1.08) - 105. * Ease(Age, 1.10, 1.55)) : 0.,
        -215. * (1. - Rise) + 30. * Windup + (bBurrowSweep ? -24. : -57.) * Strike);
    const FRotator Pitch(26. * Windup - (bBurrowSweep ? 26. : 61.) * Strike,
        bBurrowSweep ? 65. * Strike - 45. * Windup : 0., bBurrowSweep ? -34. * Strike : 0.);
    if (Visual)
    {
        Visual->SetRelativeLocationAndRotation(BodyOffset + Offset, Pitch);
        Visual->SetRelativeScale3D(BodySize * FVector(1. + .36 * Strike, 1. - .12 * Strike, 1. + .13 * Windup));
    }
    if (AdultWormMesh && WormTransition)
        CastChecked<AJTSPlanetSurfaceCreature>(GetOwner())->Mesh->SetRelativeLocationAndRotation(BodyOffset + Offset, Pitch);
    if (BurrowHitBox)
    {
        BurrowHitBox->SetRelativeLocationAndRotation(Offset + Pitch.RotateVector(FVector(0, 0, BurrowHitHalfExtent.Z)), Pitch);
        BurrowHitBox->SetBoxExtent(BurrowHitHalfExtent * FVector(1. + .3 * Strike, 1., 1.));
    }
}

void UJTSCreatureTacticsComponent::UpdateBurrowBite(AJTSPlanetSurfaceCreature& Creature,
    AJTSPlanetAnchor& Planet, UJTSMarsPerceptionSubsystem& Perception)
{
    if (!Creature.IsAlive() || bPassive) return;
    constexpr float BiteRadius = 350.f;
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Position = Creature.GetActorLocation();
    const FVector Up = Creature.GetActorUpVector();
    if (Posture == EJTSCreaturePosture::Stunned)
    {
        if (Now >= StateUntil)
        {
            Creature.SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
            SetPosture(EJTSCreaturePosture::Retreat, .75f);
        }
        return;
    }
    if (Posture == EJTSCreaturePosture::Warning)
    {
        if (Now < StateUntil) return;
        bBurrowSweep = !LockedTurner.IsValid() && bNextBurrowSweep;
        bNextBurrowSweep = !bNextBurrowSweep;
        Creature.SetState(EJTSForagerState::Attack, 2.8f);
        SetPosture(EJTSCreaturePosture::Attack, 2.8f);
    }

    if (Posture == EJTSCreaturePosture::Attack)
    {
        const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), Position + Up * 10);
        const double Age = GetBurrowTime() - BurrowAttackStarted;
        const auto HasClearBite = [&](const AActor& Target, const FVector& Start)
        {
            if (AJTSInteriorZone::FindAt(GetWorld(), Target.GetActorLocation()) != Room) return false;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsBurrowBite), true, &Creature);
            Query.AddIgnoredActor(&Target);
            if (const auto* Turner = LockedTurner.Get()) Query.AddIgnoredActor(Turner);
            for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);
            return !GetWorld()->LineTraceTestByChannel(Start, Target.GetActorLocation(), ECC_Visibility, Query);
        };
        AJTSWindrowTurner* Turner = LockedTurner.Get();
        if (!bHit && (!Turner || !Turner->bRunning || FVector::DistSquared(Position, Turner->GetActorLocation()) > FMath::Square(BiteRadius)))
            Turner = nullptr;

        if (Age < .68)
        {
            AActor* Target = Turner;
            if (!Target)
            {
                double Nearest = FMath::Square(BiteRadius);
                for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
                {
                    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) continue;
                    const double Distance = FVector::DistSquared(Position, It->GetActorLocation());
                    if (Distance >= Nearest || !HasClearBite(**It, Position + Up * 100)) continue;
                    Target = *It;
                    Nearest = Distance;
                }
            }
            BurrowTarget = Cast<AJTSCharacter>(Target);
            if (Target)
            {
                const FVector Heading = FVector::VectorPlaneProject(Target->GetActorLocation() - Position, Up).GetSafeNormal();
                if (!Heading.IsNearlyZero()) Creature.SetActorRotation(FRotationMatrix::MakeFromXZ(Heading, Up).ToQuat());
            }
        }
        UpdateBurrowPose();

        if (Age >= .22 && BurrowHitBox)
        {
            const FTransform Box = BurrowHitBox->GetComponentTransform();
            const FVector Extent = BurrowHitBox->GetUnscaledBoxExtent();
            const FVector Jaw = Box.TransformPosition(FVector(Extent.X * .5, 0., Extent.Z * .1));
            for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
            {
                if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) continue;
                const TWeakObjectPtr<AJTSCharacter> Key(*It);
                if (Now < BurrowContactCooldowns.FindRef(Key)) continue;
                const auto* Capsule = It->GetCapsuleComponent();
                const FVector Center = It->GetActorLocation();
                const double Radius = Capsule->GetScaledCapsuleRadius();
                const FVector Axis = It->GetActorUpVector() * (Capsule->GetScaledCapsuleHalfHeight() - Radius);
                double DistanceSq = TNumericLimits<double>::Max();
                for (const FVector& Sample : {Center - Axis, Center, Center + Axis})
                {
                    const FVector Local = Box.InverseTransformPosition(Sample);
                    const FVector Closest(FMath::Clamp(Local.X, -Extent.X, Extent.X),
                        FMath::Clamp(Local.Y, -Extent.Y, Extent.Y), FMath::Clamp(Local.Z, -Extent.Z, Extent.Z));
                    DistanceSq = FMath::Min(DistanceSq, FVector::DistSquared(Sample, Box.TransformPosition(Closest)));
                }
                const bool bContact = DistanceSq <= FMath::Square(Radius + 12.);
                const bool bLunge = *It == BurrowTarget.Get() && Age >= BurrowLungeTime && Age <= 1.05
                    && FVector::DistSquared(Jaw, Center) <= FMath::Square(160.);
                const FVector Toward = FVector::VectorPlaneProject(Center - Position, Up);
                const bool bStrike = Age >= BurrowLungeTime && Age <= 1.12
                    && FVector::DistSquared(Position, Center) <= FMath::Square(BiteRadius)
                    && (bBurrowSweep || FVector::DotProduct(Toward.GetSafeNormal(), Creature.GetActorForwardVector()) >= .65f);
                if ((bContact || bLunge || bStrike) && HasClearBite(**It, bStrike ? Position + Up * 105 : Jaw))
                {
                    It->GetHealthComponent()->ApplyDamage(bStrike && !Turner ? Damage * (bBurrowSweep ? 1.5f : 2.f) : Damage,
                        nullptr, &Creature);
                    if (bStrike)
                        It->GetCharacterMovement()->AddImpulse(Toward.GetSafeNormal() * (bBurrowSweep ? 460.f : 340.f) + Up * 120.f, true);
                    BurrowContactCooldowns.Add(Key, Now + BurrowContactInterval);
                }
            }
        }

        if (!bHit && Age >= BurrowLungeTime)
        {
            bHit = true;
            if (Turner && HasClearBite(*Turner, Position + Up * 115) && Turner->TryJam(&Creature))
                BittenTurner = Turner;
        }
        const auto* Jammed = BittenTurner.Get();
        if (Now >= StateUntil && (!Jammed || !Jammed->bJammed))
        {
            if (!LockedTurner.IsValid())
            {
                for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
                {
                    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)
                        || FVector::DistSquared(Position, It->GetActorLocation()) > FMath::Square(BiteRadius)
                        || !HasClearBite(**It, Position + Up * 100)) continue;
                    bBurrowSweep = !bBurrowSweep;
                    SetPosture(EJTSCreaturePosture::Attack, 2.25f);
                    return;
                }
            }
            BittenTurner.Reset();
            LockedTurner.Reset();
            BurrowTarget.Reset();
            BurrowContactCooldowns.Reset();
            Creature.SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
            Creature.SetState(EJTSForagerState::Idle, 0);
            SetPosture(EJTSCreaturePosture::Retreat, 1.f);
        }
        return;
    }

    if (Now < StateUntil || Now < NextBurrowSense) return;
    if (Posture == EJTSCreaturePosture::Retreat) SetPosture(EJTSCreaturePosture::Rest, 0);
    NextBurrowSense = Now + .15;

    FJTSMarsVibration Vibration;
    if (RallyTarget.IsValid() && Now < RallyUntil)
        Vibration.Location = RallyTarget->GetActorLocation();
    else if (!Perception.FindBurrowVibration(Home, Vibration)) return;

    const float WarningSeconds = AmbushWarningSeconds(*GetWorld());
    auto* Turner = Cast<AJTSWindrowTurner>(Vibration.Source.Get());
    const FVector Emergence = Turner ? Turner->PredictPatrolLocation(WarningSeconds + BurrowLungeTime) : Vibration.Location;
    FJTSPlanetSurfaceHit Ground;
    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), Home + Up * 10);
    if (AJTSInteriorZone::FindAt(GetWorld(), Emergence + Up * 10) != Room
        || !AJTSInteriorZone::ProjectGameplayGround(&Planet, Emergence + Up * 10, Ground)) return;
    LockedTurner = Turner;
    FVector Forward = LockedTurner.IsValid() ? LockedTurner->GetActorForwardVector() : Creature.GetActorForwardVector();
    Forward = FVector::VectorPlaneProject(Forward, Ground.ImpactNormal).GetSafeNormal();
    if (Forward.IsNearlyZero()) Ground.ImpactNormal.FindBestAxisVectors(Forward, LockedHeading);
    Creature.SetActorLocationAndRotation(Ground.ImpactPoint, FRotationMatrix::MakeFromXZ(Forward, Ground.ImpactNormal).ToQuat(),
        false, nullptr, ETeleportType::TeleportPhysics);
    SetPosture(EJTSCreaturePosture::Warning, WarningSeconds);
}

void UJTSCreatureTacticsComponent::StunRoller()
{
    const bool bSolo = GetWorld()->GetNumPlayerControllers() <= 1;
    SetPosture(EJTSCreaturePosture::Stunned, bSolo ? RollSoloStunSeconds : RollGroupStunSeconds);
}

double UJTSCreatureTacticsComponent::RollPlayerHeight(const AJTSCharacter& Target, const FVector& Position, const FVector& Up)
{
    const auto* Capsule = Target.GetCapsuleComponent();
    const FVector Feet = Target.GetActorLocation() - Capsule->GetUpVector() * Capsule->GetScaledCapsuleHalfHeight();
    return FVector::DotProduct(Feet - Position, Up);
}

void UJTSCreatureTacticsComponent::AdvanceRollMelee(AJTSPlanetSurfaceCreature& Creature, const FVector& Up, double Now)
{
    if (Now >= StateUntil)
    {
        bRollMelee = false;
        Creature.SetState(EJTSForagerState::Walk, 0);
        SetPosture(EJTSCreaturePosture::Rest, 0);
        return;
    }
    if (bHit || GetBurrowTime() - RollMeleeStartedAt < .18) return;
    bHit = true;
    auto* Player = RollTarget.Get();
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) return;
    const FVector Position = Creature.GetActorLocation();
    const FVector Toward = FVector::VectorPlaneProject(Player->GetActorLocation() - Position, Up);
    if (Toward.SizeSquared() > FMath::Square(RollMeleeRange)
        || FMath::Abs(RollPlayerHeight(*Player, Position, Up)) > RollGroundHeight
        || FVector::DotProduct(Toward.GetSafeNormal(), Creature.GetActorForwardVector()) < .55) return;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(MarsRollMelee), true, &Creature);
    Sight.AddIgnoredActor(Player);
    if (!GetWorld()->LineTraceTestByChannel(Position + Up * 48, Player->GetActorLocation(), ECC_Visibility, Sight))
        Player->GetHealthComponent()->ApplyDamage(Damage * RollMeleeDamageScale, nullptr, &Creature);
}

void UJTSCreatureTacticsComponent::AdvanceRoll(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet,
    float DeltaSeconds, float Speed, bool bCharging)
{
    const FVector Position = Creature.GetActorLocation();
    const FVector Up = AJTSInteriorZone::GetGameplayUp(Planet, Position);
    const FVector Heading = FVector::VectorPlaneProject(LockedHeading, Up).GetSafeNormal();
    const float Radius = FMath::Max(Creature.Steering->BodyRadius, Creature.Body->GetScaledSphereRadius());
    const FVector Start = Position + Up * (Radius + 8.f);
    const FVector Travel = Heading * Speed * FMath::Min(DeltaSeconds, .1f);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsRollImpact), true, &Creature);
    if (const auto* Surface = Planet.GetGameplaySurfaceActor()) Query.AddIgnoredActor(Surface);
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It) Query.AddIgnoredActor(*It);

    // Object sweeps return all matching hits; a pickup or a grazing floor hit cannot mask a wall.
    TArray<FHitResult> Hits;
    const FCollisionObjectQueryParams Obstacles(ECC_TO_BITFIELD(ECC_WorldStatic) | ECC_TO_BITFIELD(ECC_WorldDynamic));
    GetWorld()->SweepMultiByObjectType(Hits, Start, Start + Travel, FQuat::Identity,
        Obstacles, FCollisionShape::MakeSphere(Radius), Query);
    const FHitResult* Barrier = nullptr;
    static const FName HardObstacle(TEXT("CreatureHardObstacle"));
    static const FName SoftObstacle(TEXT("CreatureSoftObstacle"));
    for (const FHitResult& Hit : Hits)
    {
        const AActor* Actor = Hit.GetActor();
        const UPrimitiveComponent* Component = Hit.GetComponent();
        if (!Actor || !Component || Actor->ActorHasTag(SoftObstacle)
            || Component->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block
            || (Component->GetCollisionObjectType() != ECC_WorldStatic
                && !Actor->ActorHasTag(HardObstacle) && !Component->ComponentHasTag(HardObstacle))) continue;
        if (!Hit.bStartPenetrating && FVector::DotProduct(Hit.ImpactNormal, Heading) > -.45f) continue;
        if (!Barrier || Hit.Time < Barrier->Time) Barrier = &Hit;
    }

    FVector Ground, GroundHeading;
    const float Fraction = Barrier ? FMath::Max(0.f, Barrier->Time - .02f) : 1.f;
    const bool bTraversable = Creature.Steering->ConstrainDisplacement(&Planet, Position, Travel * Fraction, Ground, GroundHeading);
    const FVector RollEnd = bTraversable ? Ground + AJTSInteriorZone::GetGameplayUp(Planet, Ground) * (Radius + 8.f)
        : Barrier ? Barrier->Location : Start;
    if (bTraversable)
    {
        RollDistance += FVector::Dist(Position, Ground);
        Creature.SetActorLocationAndRotation(Ground,
            FRotationMatrix::MakeFromXZ(GroundHeading, AJTSInteriorZone::GetGameplayUp(Planet, Ground)).ToQuat());
    }

    if (bCharging)
    {
        AJTSSporeSac::BurstAlongRoll(&Creature, Start, RollEnd, Radius, Barrier ? Barrier->GetActor() : nullptr);
        AJTSCharacter* Contact = nullptr;
        double Earliest = TNumericLimits<double>::Max();
        for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
        {
            if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) continue;
            const FVector PlayerPosition = It->GetActorLocation();
            const FVector Closest = FMath::ClosestPointOnSegment(PlayerPosition, Start, RollEnd);
            const double Along = FVector::DistSquared(Start, Closest);
            if (Along >= Earliest || FVector::DistSquared(PlayerPosition, Closest) > FMath::Square(Radius + 52.f)) continue;
            FCollisionQueryParams Sight(SCENE_QUERY_STAT(MarsRollContact), true, &Creature);
            Sight.AddIgnoredActor(*It);
            if (GetWorld()->LineTraceTestByChannel(Closest, PlayerPosition, ECC_Visibility, Sight)) continue;
            Contact = *It;
            Earliest = Along;
        }
        if (Contact)
        {
            Contact->GetHealthComponent()->ApplyDamage(Damage, nullptr, &Creature);
            Contact->LaunchCharacter(Heading * 515.f + Up * 135.f, true, true);
            SetPosture(EJTSCreaturePosture::Retreat, .45f);
            return;
        }
        if (Barrier && !Barrier->bStartPenetrating && Speed >= 650.f && RollDistance >= 125.f)
        {
            StunRoller();
            Creature.SetState(EJTSForagerState::Idle, 0);
            return;
        }
        if (Barrier || !bTraversable || RollDistance >= 1080.f || GetWorld()->GetTimeSeconds() >= StateUntil)
            SetPosture(EJTSCreaturePosture::Retreat, .45f);
    }
}

void UJTSCreatureTacticsComponent::UpdateRoll(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet,
    UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds)
{
    if (bPassive || !Creature.IsAlive()) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Position = Creature.GetActorLocation();
    const FVector Up = AJTSInteriorZone::GetGameplayUp(Planet, Position);
    if (Posture == EJTSCreaturePosture::Stunned || Posture == EJTSCreaturePosture::Retreat)
    {
        if (Now >= StateUntil) SetPosture(EJTSCreaturePosture::Rest, 0);
        else if (Posture == EJTSCreaturePosture::Retreat)
            AdvanceRoll(Creature, Planet, DeltaSeconds, RollSpeed * FMath::Square((StateUntil - Now) / .45) * .55f, false);
        return;
    }

    const bool bGreenhouseLit = AJTSGreenhouseLightZone::IsLitAt(GetWorld(), Position);
    if (!bGreenhouseLit) GreenhouseLitSince = -1;
    else if (GreenhouseLitSince < 0) GreenhouseLitSince = Now;
    if (bGreenhouseLit && (Posture != EJTSCreaturePosture::Attack || Now - GreenhouseLitSince >= 1.8))
    {
        if (Posture != EJTSCreaturePosture::Rest) SetPosture(EJTSCreaturePosture::Rest, 0);
        RollTarget.Reset();
        bRollMelee = false;
        bRollWindingUp = false;
        FVector Dark;
        if (AJTSGreenhouseLightZone::FindDarkZone(GetWorld(), Position, Dark))
        {
            if (Creature.State != EJTSForagerState::Flee) Creature.SetState(EJTSForagerState::Flee, 0);
            Creature.MoveTowards(Dark, RollSpeed * .6f, DeltaSeconds);
        }
        return;
    }
    if (Posture == EJTSCreaturePosture::Attack)
    {
        if (bRollMelee)
        {
            AdvanceRollMelee(Creature, Up, Now);
            return;
        }
        const float Ramp = FMath::Clamp(static_cast<float>((Now - RollChargeStarted) / .19), .22f, 1.f);
        AdvanceRoll(Creature, Planet, DeltaSeconds, RollSpeed * Ramp, true);
        return;
    }

    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), Position + Up * 35);
    const FVector Eye = Position + Up * 48;
    FCollisionQueryParams Sight(SCENE_QUERY_STAT(MarsRollerSight), true, &Creature);
    FVector Separation = FVector::ZeroVector;
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
    {
        if (*It == &Creature) continue;
        Sight.AddIgnoredActor(*It);
        if (!It->IsAlive()) continue;
        const FVector Away = FVector::VectorPlaneProject(Position - It->GetActorLocation(), Up);
        const double Distance = Away.Size();
        if (FVector::DistSquared(Position, It->GetActorLocation()) > FMath::Square(180.)) continue;
        const FVector Escape = Distance > 1. ? Away / Distance : (Creature.GetUniqueID() < It->GetUniqueID()
            ? Creature.GetActorRightVector() : -Creature.GetActorRightVector());
        Separation += Escape * (180. - Distance);
    }
    const auto CanSee = [&](const AActor& Target)
    {
        FCollisionQueryParams TargetSight = Sight;
        TargetSight.AddIgnoredActor(&Target);
        return !GetWorld()->LineTraceTestByChannel(Eye, Target.GetActorLocation(), ECC_Visibility, TargetSight);
    };

    FJTSMarsLightTarget Light;
    Perception.FindWorkLight(Eye, Light, &Creature);
    if (!Light.Source.IsValid()) Perception.FindWaistLamp(Eye, Light, &Creature);
    for (auto It = RollIgnoredPlayers.CreateIterator(); It; ++It)
    {
        const auto* Ignored = It.Key().Get();
        if (!Ignored || Now >= It.Value().Until
            || (It.Value().bElevated && RollPlayerHeight(*Ignored, Position, Up) <= RollGroundHeight))
            It.RemoveCurrent();
    }
    AJTSCharacter* Player = nullptr;
    const auto IsEligible = [&](AJTSCharacter* Candidate)
    {
        return UJTSMarsPerceptionSubsystem::IsActivePlayer(Candidate)
            && !RollIgnoredPlayers.Contains(Candidate)
            && AJTSInteriorZone::FindAt(GetWorld(), Candidate->GetActorLocation()) == Room
            && !AJTSGreenhouseLightZone::IsLitAt(GetWorld(), Candidate->GetActorLocation());
    };
    const double AlertRadius = FMath::Max(DetectRadius, 1050.f);
    double Best = FMath::Square(AlertRadius);
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        if (!IsEligible(*It)) continue;
        const double Distance = FVector::DistSquared(Position, It->GetActorLocation());
        if (Distance >= Best) continue;
        Player = *It;
        Best = Distance;
    }
    if (!Player && IsEligible(RollTarget.Get())
        && FVector::DistSquared(Position, RollTarget->GetActorLocation()) < FMath::Square(AlertRadius * 1.35))
        Player = RollTarget.Get();
    AJTSCharacter* LitPlayer = Cast<AJTSCharacter>(Light.Source.Get());
    if (IsEligible(LitPlayer)) Player = LitPlayer;
    const bool bNewPlayer = Player && Player != RollTarget.Get();
    const bool bPlayerNeedsDirectApproach = Player &&
        (FVector::VectorPlaneProject(Player->GetActorLocation() - Position, Up).SizeSquared() < FMath::Square(RollChargeMinDistance)
            || Now < NextRollCharge || FMath::Abs(RollPlayerHeight(*Player, Position, Up)) > RollGroundHeight);
    AActor* Target = Player;
    if (!bPlayerNeedsDirectApproach && Light.Kind == EJTSMarsLight::WorkLight && Light.Source.IsValid()
        && (Now >= RollAvoidUntil || FVector::DistSquared(Light.Location, RollAvoidPoint) > FMath::Square(500.)))
        Target = Light.Source.Get();
    const bool bCombatTarget = Target != nullptr;
    if (!Target && Now < RallyUntil && !RollIgnoredPlayers.Contains(Cast<AJTSCharacter>(RallyTarget.Get())))
        Target = RallyTarget.Get();
    RollTarget = Player;
    if (bNewPlayer)
    {
        RollProbeStarted = -1;
        RollApproachSample = Position;
        NextRollApproachCheck = Now + .4;
        bRollApproachBlocked = false;
    }

    if (bCombatTarget)
    {
        const FVector Flat = FVector::VectorPlaneProject(Target->GetActorLocation() - Position, Up);
        const FVector Facing = Flat.GetSafeNormal();
        const double Range = Flat.Size();
        const double Height = Target == Player ? RollPlayerHeight(*Player, Position, Up)
            : FVector::DotProduct(Target->GetActorLocation() - Position, Up);
        const bool bGrounded = FMath::Abs(Height) <= RollGroundHeight;
        const bool bVisible = CanSee(*Target);
        const bool bCanCharge = bGrounded && bVisible && Now >= NextRollCharge
            && Range >= RollChargeMinDistance && Range <= RollChargeMaxDistance;
        if (Target == Player && Now >= NextRollApproachCheck)
        {
            bRollApproachBlocked = Creature.State == EJTSForagerState::Walk
                && (!bVisible || Range > RollMeleeRange) && !bCanCharge
                && FVector::DistSquared(Position, RollApproachSample) < FMath::Square(25.);
            RollApproachSample = Position;
            NextRollApproachCheck = Now + .4;
        }
        const bool bHigh = Height > RollPlatformHeight
            || (RollProbeStarted >= 0. && Height > RollGroundHeight);
        const bool bProbe = Target == Player && ((bHigh && Range <= 285.) || bRollApproachBlocked);
        if (bProbe)
        {
            if (RollProbeStarted < 0.) RollProbeStarted = Now;
            bRollWindingUp = false;
            if (!Facing.IsNearlyZero()) Creature.SetActorRotation(FRotationMatrix::MakeFromXZ(Facing, Up).ToQuat());
            if (Now - RollProbeStarted < RollPlatformProbeSeconds)
            {
                if (bHigh)
                {
                    if (Posture != EJTSCreaturePosture::Rest) SetPosture(EJTSCreaturePosture::Rest, 0);
                    if (Creature.State != EJTSForagerState::Idle) Creature.SetState(EJTSForagerState::Idle, 0);
                    return;
                }
            }
            else
            {
                RollAvoidPoint = Target->GetActorLocation();
                RollAvoidUntil = Now + RollTargetIgnoreSeconds;
                RollIgnoredPlayers.Add(Player, {RollAvoidUntil, bHigh});
                RollTarget.Reset();
                RollProbeStarted = -1;
                bHasRollPatrolGoal = false;
                Target = nullptr;
            }
        }
        else RollProbeStarted = -1.;

        if (Target && Posture == EJTSCreaturePosture::Rest
            && ((bNewPlayer && Range > RollChargeMaxDistance) || (Target != Player && Creature.State != EJTSForagerState::Walk)))
        {
            Creature.SetState(EJTSForagerState::Attack, 0);
            bRollWindingUp = false;
            SetPosture(EJTSCreaturePosture::Warning, .3f);
            return;
        }
        if (Target && (Posture == EJTSCreaturePosture::Warning || bCanCharge))
        {
            const FVector Forward = FVector::VectorPlaneProject(Creature.GetActorForwardVector(), Up).GetSafeNormal();
            const FVector Turned = FMath::VInterpTo(Forward, Facing, DeltaSeconds, 11.f).GetSafeNormal();
            if (!Turned.IsNearlyZero()) Creature.SetActorRotation(FRotationMatrix::MakeFromXZ(Turned, Up).ToQuat());
            if (Now < StateUntil && (!bRollWindingUp || bCanCharge)) return;
            if (bCanCharge && !bRollWindingUp && FVector::DotProduct(Turned, Facing) > .95f)
            {
                bRollWindingUp = true;
                Creature.SetState(EJTSForagerState::Attack, 0);
                SetPosture(EJTSCreaturePosture::Warning, .64f);
                return;
            }
            if (bCanCharge && bRollWindingUp)
            {
                LockedHeading = Facing;
                RollDistance = 0;
                RollChargeStarted = Now;
                NextRollCharge = Now + RollChargeCooldown;
                bRollWindingUp = false;
                SetPosture(EJTSCreaturePosture::Attack, 1.65f);
                return;
            }
            if (bCanCharge) return;
        }
        if (Target && Target == Player && bGrounded && bVisible && Range <= RollMeleeRange && Now >= NextRollMelee)
        {
            if (!Facing.IsNearlyZero()) Creature.SetActorRotation(FRotationMatrix::MakeFromXZ(Facing, Up).ToQuat());
            bRollMelee = true;
            RollMeleeStartedAt = GetBurrowTime();
            NextRollMelee = Now + RollMeleeCooldown;
            bRollWindingUp = false;
            Creature.SetState(EJTSForagerState::Attack, 0);
            SetPosture(EJTSCreaturePosture::Attack, .48f);
            return;
        }
    }
    bRollWindingUp = false;
    if (Posture != EJTSCreaturePosture::Rest) SetPosture(EJTSCreaturePosture::Rest, 0);

    if (!Target && (!bHasRollPatrolGoal || Now >= NextRollPatrolCheck
        || FVector::DistSquared(Position, RollPatrolGoal) < FMath::Square(145.)))
    {
        const bool bStalled = bHasRollPatrolGoal && FVector::DistSquared(Position, RollPatrolSample) < FMath::Square(90.);
        if (!bHasRollPatrolGoal || bStalled || FVector::DistSquared(Position, RollPatrolGoal) < FMath::Square(145.))
        {
            bHasRollPatrolGoal = false;
            FVector Axis, Side;
            Up.FindBestAxisVectors(Axis, Side);
            for (int32 Attempt = 0; Attempt < 25; ++Attempt)
            {
                FVector Candidate;
                if (Now < RollAvoidUntil && Attempt < 12)
                {
                    FVector Away = FVector::VectorPlaneProject(Position - RollAvoidPoint, Up).GetSafeNormal();
                    if (Away.IsNearlyZero()) Away = Axis;
                    Candidate = Position + Away.RotateAngleAxis(FMath::FRandRange(-80., 80.), Up)
                        * FMath::FRandRange(650., 950.);
                }
                else if (Room)
                {
                    const FVector Extent = Room->Bounds->GetUnscaledBoxExtent();
                    const FTransform Frame = Room->Bounds->GetComponentTransform();
                    const double Z = Frame.InverseTransformPosition(Position).Z;
                    Candidate = Frame.TransformPosition(FVector(
                        FMath::FRandRange(-.85f, .85f) * Extent.X,
                        FMath::FRandRange(-.85f, .85f) * Extent.Y, Z));
                }
                else
                {
                    const double Angle = FMath::FRandRange(0.f, 2.f * PI);
                    Candidate = Home + (Axis * FMath::Cos(Angle) + Side * FMath::Sin(Angle)) * 700.f;
                }
                const FVector Delta = Candidate - Position;
                if (Delta.SizeSquared() < FMath::Square(Room ? 650.f : 300.f)) continue;
                if (Now < RollAvoidUntil)
                {
                    const FVector Away = FVector::VectorPlaneProject(Position - RollAvoidPoint, Up);
                    if (FVector::VectorPlaneProject(Candidate - RollAvoidPoint, Up).SizeSquared() < FMath::Square(550.)
                        || FVector::DotProduct(Away.GetSafeNormal(), Delta.GetSafeNormal()) < -.1) continue;
                }
                FJTSPlanetSurfaceHit Ground;
                if (!AJTSInteriorZone::ProjectGameplayGround(&Planet, Candidate + Up * 65.f, Ground)) continue;
                if (AJTSInteriorZone::FindAt(GetWorld(), Ground.ImpactPoint + Up * 35.f) != Room
                    || FMath::Abs(FVector::DotProduct(Ground.ImpactPoint - Position, Up)) > RollGroundHeight) continue;
                const FVector Preview = Eye + FVector::VectorPlaneProject(Delta, Up).GetClampedToMaxSize(260.f);
                if (GetWorld()->SweepTestByChannel(Eye, Preview, FQuat::Identity, ECC_Visibility,
                    FCollisionShape::MakeSphere(35.f), Sight)) continue;
                RollPatrolGoal = Ground.ImpactPoint;
                bHasRollPatrolGoal = true;
                break;
            }
        }
        RollPatrolSample = Position;
        NextRollPatrolCheck = Now + (bHasRollPatrolGoal ? 2. : .4);
    }
    if (!Target && !bHasRollPatrolGoal)
    {
        if (Creature.State != EJTSForagerState::Idle) Creature.SetState(EJTSForagerState::Idle, 0);
        return;
    }
    FVector Destination = Target ? Target->GetActorLocation() : RollPatrolGoal;
    if (Target == Player && Player && CanSee(*Player)
        && FMath::Abs(RollPlayerHeight(*Player, Position, Up)) <= RollGroundHeight
        && FVector::VectorPlaneProject(Destination - Position, Up).SizeSquared()
        <= FMath::Square(FMath::Max(60.f, RollMeleeRange - 40.f))) return;
    Destination += Separation.GetClampedToMaxSize(180.f) * 1.85f;
    if (Creature.State != EJTSForagerState::Walk) Creature.SetState(EJTSForagerState::Walk, 0);
    Creature.MoveTowards(Destination, Target ? AttackSpeed : 92.f, DeltaSeconds);
}

void UJTSCreatureTacticsComponent::UpdateFlock(AJTSPlanetSurfaceCreature& Creature, AJTSPlanetAnchor& Planet,
    UJTSMarsPerceptionSubsystem& Perception, float DeltaSeconds)
{
    if (Posture == EJTSCreaturePosture::Dispersed) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const FVector Position = Creature.GetActorLocation();
    const FVector SensePoint = Position + Planet.GetRadialUpVector(Position) * 90.f;
    if (!FlockRoom.IsValid())
    {
        if (auto* Room = AJTSInteriorZone::FindAt(GetWorld(), Home + Planet.GetRadialUpVector(Home) * 90.f);
            Room && Room->bRoomWideLampAttraction) FlockRoom = Room;
    }
    FJTSMarsLightTarget Light;
    const bool bFound = Perception.FindBrightestMothTarget(SensePoint, FMath::Max(DetectRadius, 1500.f), Light, &Creature);

    if (bFound)
    {
        LastFlockTarget = Light.Location;
        LastFlockTargetTime = Now;
        if (Posture != EJTSCreaturePosture::Attack) SetPosture(EJTSCreaturePosture::Attack, 0);
        Creature.MoveTowards(LastFlockTarget, AttackSpeed, DeltaSeconds);
        auto* Player = Cast<AJTSCharacter>(Light.Source.Get());
        if (Player && FVector::DistSquared(Position, Player->GetActorLocation()) <= FMath::Square(MothContactRange))
        {
            SetObscuredPlayer(Player);
            if (Now >= NextHit)
            {
                Player->GetHealthComponent()->ApplyDamage(2.f, nullptr, &Creature, true);
                NextHit = Now + 1;
            }
            return;
        }
    }
    SetObscuredPlayer(nullptr);
    if (bFound) return;

    if (Now - LastFlockTargetTime < 3)
    {
        Creature.MoveTowards(LastFlockTarget, AttackSpeed, DeltaSeconds);
        return;
    }

    if (Posture != EJTSCreaturePosture::Rest) SetPosture(EJTSCreaturePosture::Rest, 0);
    const FVector Drift = Creature.GetActorForwardVector().RotateAngleAxis(Now * 25, Planet.GetRadialUpVector(Home)) * 180;
    Creature.MoveTowards(Home + Drift, 50.f, DeltaSeconds);
}

bool UJTSCreatureTacticsComponent::AllowsMovementAt(const FVector& Point) const
{
    if (const auto* Room = WormRoom.Get())
        return Room->Contains(Point + Room->GetActorUpVector() * 40.f, 55.f);
    const auto* Room = FlockRoom.Get();
    return !Room || Room->Contains(Point + Room->GetActorUpVector() * 90.f);
}

void UJTSCreatureTacticsComponent::SetObscuredPlayer(AJTSCharacter* Character)
{
    if (ObscuredPlayer == Character) return;
    ObscuredPlayer = Character;
    OnRep_ObscuredPlayer();
    GetOwner()->ForceNetUpdate();
}

void UJTSCreatureTacticsComponent::OnRep_ObscuredPlayer()
{
    if (auto* System = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        System->SetMothObstruction(GetOwner(), ObscuredPlayer);
}

bool UJTSCreatureTacticsComponent::DisperseFlock()
{
    auto* Creature = Cast<AJTSPlanetSurfaceCreature>(GetOwner());
    if (!Creature || !Creature->HasAuthority() || Tactic != EJTSCreatureTactic::LightFlock || bPassive) return false;
    if (!bInitialized)
    {
        Home = Creature->GetActorLocation();
        bInitialized = true;
    }
    SetObscuredPlayer(nullptr);
    Creature->SetState(EJTSForagerState::Idle, 0);
    SetPosture(EJTSCreaturePosture::Dispersed, 0);
    GetWorld()->GetTimerManager().SetTimer(ReformTimer, this, &ThisClass::ReformFlock, 120, false);
    return true;
}

void UJTSCreatureTacticsComponent::ReformFlock()
{
    const auto* System = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    if (System && System->HasUndergroundPower() && System->HasFacilityFlag(B2Restarted))
    {
        GetWorld()->GetTimerManager().SetTimer(ReformTimer, this, &ThisClass::ReformFlock, 5, false);
        return;
    }
    auto* Creature = CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    Creature->SetActorLocation(Home, false, nullptr, ETeleportType::TeleportPhysics);
    Creature->Health->RestoreAuthoritativeHealth(Creature->Health->GetMaxHealth());
    LastFlockTargetTime = -10;
    NextHit = 0;
    Creature->SetState(EJTSForagerState::Idle, 0);
    SetPosture(EJTSCreaturePosture::Rest, 0);
}
