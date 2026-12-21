#include "space/Components/JTSCreatureTacticsComponent.h"

#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Math/RotationMatrix.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSRoomAmbushSettlement.h"

namespace
{
constexpr float WarningSeconds = .7f;
constexpr float RiseSeconds = .48f;
constexpr float DiveSeconds = .65f;
constexpr float BiteWindup = .32f;
constexpr float BiteReach = 175.f;
constexpr double AdultChaseRange = 2600.;
constexpr double AdultSoilReach = 390.;
constexpr double AdultDisengageDelay = 2.6;
constexpr double HatchlingSenseRange = 780.;
constexpr double HatchlingRoamRadius = 280.;
constexpr double HatchlingLeash = 1250.;
constexpr double HatchlingExitSeconds = .7;
}

bool UJTSCreatureTacticsComponent::ConfigureRoomWorm(AJTSInteriorZone* Room, const FVector* EggExit,
    AJTSRoomAmbushSettlement* Settlement)
{
    auto* Creature = Cast<AJTSPlanetSurfaceCreature>(GetOwner());
    if (bIsTamed || !Creature || !Creature->HasAuthority() || !IsValid(Room) || Tactic != EJTSCreatureTactic::BurrowBite) return false;
    const bool bHatchling = EggExit != nullptr;
    Creature->LifeStage = bHatchling ? EJTSCreatureLifeStage::Juvenile : EJTSCreatureLifeStage::Adult;
    RoomWormMode = bHatchling ? EJTSRoomWormMode::Hatchling : EJTSRoomWormMode::Ambush;
    WormRoom = Room;
    WormSettlement = Settlement;
    if (bHatchling)
    {
        HatchlingStart = Creature->GetActorLocation();
        EmergencePoint = HatchlingRoamGoal = *EggExit;
        BurrowAttackStarted = GetBurrowTime();
        NextHatchlingRoam = GetWorld()->GetTimeSeconds() + HatchlingExitSeconds;
    }
    Creature->SetState(bHatchling ? EJTSForagerState::Emerge : EJTSForagerState::Burrow, 0);
    SetPosture(bHatchling ? EJTSCreaturePosture::Attack : EJTSCreaturePosture::Rest, 0);
    return true;
}

bool UJTSCreatureTacticsComponent::StartRoomAmbush(AJTSCharacter* Target, const UStaticMeshComponent& Surface)
{
    auto* Creature = Cast<AJTSPlanetSurfaceCreature>(GetOwner());
    if (bIsTamed || !Creature || !Creature->HasAuthority() || !Creature->IsAlive() || RoomWormMode != EJTSRoomWormMode::Ambush
        || Posture != EJTSCreaturePosture::Rest || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Target)
        || (WormSettlement.IsValid() && !WormSettlement->CanTriggerAmbush(Target))) return false;
    BurrowTarget = Target;
    EmergencePoint = Creature->GetActorLocation();
    FVector Min, Max;
    Surface.GetLocalBounds(Min, Max);
    const FTransform& SurfaceFrame = Surface.GetComponentTransform();
    const FVector Center = SurfaceFrame.TransformPosition((Min + Max) * .5) - EmergencePoint;
    const FVector Extent = (Max - Min) * .5 * SurfaceFrame.GetScale3D().GetAbs();
    const FVector X = SurfaceFrame.GetRotation().GetAxisX();
    const FVector Y = SurfaceFrame.GetRotation().GetAxisY();
    RoomBurrowPlanes = {
        FVector4(X, FVector::DotProduct(Center, X) + Extent.X),
        FVector4(-X, FVector::DotProduct(Center, -X) + Extent.X),
        FVector4(Y, FVector::DotProduct(Center, Y) + Extent.Y),
        FVector4(-Y, FVector::DotProduct(Center, -Y) + Extent.Y)
    };
    LostRoomTargetAt = -1.;
    RoomWormBiteAt = -10.;
    Creature->SetState(EJTSForagerState::Burrow, WarningSeconds);
    SetPosture(EJTSCreaturePosture::Warning, WarningSeconds);
    return true;
}

bool UJTSCreatureTacticsComponent::PrepareRoomBurrowWarning()
{
    if (!RoomBurrowDustMaterial || RoomBurrowPlanes.Num() != 4) return false;
    if (!RoomBurrowDust)
    {
        RoomBurrowDust = BurrowWarning->CreateDynamicMaterialInstance(0, RoomBurrowDustMaterial);
        if (!RoomBurrowDust) return false;
    }
    static const FName Names[] = { TEXT("SoilPlane0"), TEXT("SoilPlane1"), TEXT("SoilPlane2"), TEXT("SoilPlane3") };
    for (int32 Index = 0; Index < RoomBurrowPlanes.Num(); ++Index)
    {
        const FVector4& Plane = RoomBurrowPlanes[Index];
        RoomBurrowDust->SetVectorParameterValue(Names[Index], FLinearColor(Plane.X, Plane.Y, Plane.Z, Plane.W));
    }
    return true;
}

void UJTSCreatureTacticsComponent::UpdateHatchlingIdle(AJTSPlanetSurfaceCreature& Creature,
    const AJTSInteriorZone& Room, double Now, float DeltaSeconds)
{
    const FVector Position = Creature.GetActorLocation();
    if (Now >= NextHatchlingRoam)
    {
        NextHatchlingRoam = Now + FMath::FRandRange(2.2f, 3.9f);
        const FVector Up = Creature.GetActorUpVector();
        const FVector Direction = Creature.GetActorForwardVector().RotateAngleAxis(FMath::FRandRange(-150.f, 150.f), Up);
        const FVector RoamCenter = FVector::DistSquared(Position, EmergencePoint) > FMath::Square(HatchlingRoamRadius)
            ? EmergencePoint : Position;
        const FVector Candidate = Room.ClampToBounds(RoamCenter + Direction * FMath::FRandRange(85.f, 230.f), 65.f);
        FJTSPlanetSurfaceFrame Ground;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(HatchlingRoam), false, &Creature);
        if (AJTSInteriorZone::GroundFrame(Room.Planet, Candidate, Direction, Ground)
            && !GetWorld()->LineTraceTestByChannel(Position + Up * 25., Ground.Location + Ground.Up * 25., ECC_Visibility, Query))
            HatchlingRoamGoal = Ground.Location;
    }
    const bool bMoving = FVector::DistSquared(Position, HatchlingRoamGoal) > FMath::Square(24.);
    const auto DesiredState = bMoving ? EJTSForagerState::Walk : EJTSForagerState::Idle;
    if (Creature.State != DesiredState) Creature.SetState(DesiredState, 0);
    if (bMoving) Creature.MoveTowards(HatchlingRoamGoal, 100.f, DeltaSeconds);
}

void UJTSCreatureTacticsComponent::UpdateRoomWorm(AJTSPlanetSurfaceCreature& Creature, float DeltaSeconds)
{
    const auto* Room = WormRoom.Get();
    if (!Room || Posture == EJTSCreaturePosture::Rest) return;
    const bool bHatchling = RoomWormMode == EJTSRoomWormMode::Hatchling;
    const double Now = GetWorld()->GetTimeSeconds();
    const double ServerNow = GetBurrowTime();
    const FVector Position = Creature.GetActorLocation();
    const FVector Up = Creature.GetActorUpVector();
    if (bHatchling && !bHatchlingSettled)
    {
        const double Fraction = FMath::Clamp((ServerNow - BurrowAttackStarted) / HatchlingExitSeconds, 0., 1.);
        const FVector Travel = EmergencePoint - HatchlingStart;
        const FVector Vertical = Up * FVector::DotProduct(Travel, Up);
        const FVector Crawl = (Travel - Vertical) * FMath::SmoothStep(0., .77, Fraction);
        const FVector Drop = Vertical * FMath::SmoothStep(.32, 1., Fraction);
        Creature.SetActorLocation(HatchlingStart + Crawl + Drop, false, nullptr, ETeleportType::TeleportPhysics);
        bHatchlingSettled = Fraction >= 1.;
        return;
    }
    const auto IsInRoom = [Room](const AJTSCharacter* Player)
    {
        return UJTSMarsPerceptionSubsystem::IsActivePlayer(Player) && Room->Contains(Player->GetActorLocation());
    };
    if (Posture == EJTSCreaturePosture::Retreat)
    {
        if (Now >= StateUntil) SetPosture(EJTSCreaturePosture::Rest, 0);
        return;
    }
    if (Posture == EJTSCreaturePosture::Warning)
    {
        if (Now < StateUntil) return;
        if (WormSettlement.IsValid() && !WormSettlement->CanTriggerAmbush(BurrowTarget.Get()))
        {
            BurrowTarget.Reset();
            Creature.SetState(EJTSForagerState::Burrow, 0);
            SetPosture(EJTSCreaturePosture::Rest, 0);
            return;
        }
        Creature.SetState(EJTSForagerState::Emerge, RiseSeconds);
        SetPosture(EJTSCreaturePosture::Attack, RiseSeconds);
    }
    if (ServerNow - BurrowAttackStarted < RiseSeconds) return;

    AJTSCharacter* Target = BurrowTarget.Get();
    if (bHatchling && Now >= NextHatchlingSense)
    {
        NextHatchlingSense = Now + .18;
        Target = nullptr;
        double Best = FMath::Square(HatchlingSenseRange);
        for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            auto* Candidate = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
            if (!IsInRoom(Candidate)) continue;
            const FVector CandidatePosition = Candidate->GetActorLocation();
            const double Distance = FVector::DistSquared(Position, CandidatePosition);
            if (Distance >= Best || FVector::DistSquared(EmergencePoint, CandidatePosition) > FMath::Square(HatchlingLeash)) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(HatchlingSense), true, &Creature);
            Query.AddIgnoredActor(Candidate);
            if (GetWorld()->LineTraceTestByChannel(Position + Up * 35., CandidatePosition, ECC_Visibility, Query)) continue;
            Best = Distance;
            Target = Candidate;
        }
        if (Target) HatchlingRoamGoal = Position;
        BurrowTarget = Target;
    }
    if (!bHatchling)
    {
        const auto* Settlement = WormSettlement.Get();
        const auto CanPursue = [&](const AJTSCharacter* Player)
        {
            if (!IsInRoom(Player) || FVector::DistSquared(Position, Player->GetActorLocation()) > FMath::Square(AdultChaseRange))
                return false;
            const FVector Feet = Player->GetActorLocation()
                - Player->GetActorUpVector() * Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
            return !Settlement || Settlement->IsNearBurrowSoil(Feet, AdultSoilReach);
        };
        if (!CanPursue(Target))
        {
            Target = nullptr;
            double Nearest = FMath::Square(AdultChaseRange);
            for (auto It = GetWorld()->GetPlayerControllerIterator(); It; ++It)
            {
                auto* Candidate = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr);
                if (!CanPursue(Candidate)) continue;
                const double Distance = FVector::DistSquared(Position, Candidate->GetActorLocation());
                if (Distance >= Nearest) continue;
                Nearest = Distance;
                Target = Candidate;
            }
            BurrowTarget = Target;
        }
        if (!Target)
        {
            if (LostRoomTargetAt < 0.) LostRoomTargetAt = Now;
            if (Now - LostRoomTargetAt < AdultDisengageDelay)
            {
                if (Creature.State != EJTSForagerState::Idle) Creature.SetState(EJTSForagerState::Idle, 0);
                return;
            }
            FVector Burrow = Position;
            if (Settlement && !Settlement->FindRetreatPoint(Position, Burrow))
            {
                if (Creature.State != EJTSForagerState::Idle) Creature.SetState(EJTSForagerState::Idle, 0);
                return;
            }
            if (!Burrow.Equals(Position, 1.))
            {
                if (Creature.State != EJTSForagerState::Walk) Creature.SetState(EJTSForagerState::Walk, 0);
                Creature.MoveTowards(Burrow, FMath::Max(220.f, AttackSpeed), DeltaSeconds);
                return;
            }
            Creature.SetState(EJTSForagerState::Burrow, DiveSeconds);
            SetPosture(EJTSCreaturePosture::Retreat, DiveSeconds);
            return;
        }
        LostRoomTargetAt = -1.;
    }
    else if (!IsInRoom(Target))
    {
        UpdateHatchlingIdle(Creature, *Room, Now, DeltaSeconds);
        return;
    }

    const FVector Feet = Target->GetActorLocation() - Target->GetActorUpVector() * Target->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    const FVector Flat = FVector::VectorPlaneProject(Feet - Position, Up);
    const FVector Facing = Flat.GetSafeNormal();
    const float Scale = bHatchling ? .57f : 1.f;
    const bool bInReach = Flat.SizeSquared() <= FMath::Square(BiteReach * Scale)
        && FMath::Abs(FVector::DotProduct(Feet - Position, Up)) < 100.;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(RoomWormBite), true, &Creature);
    Query.AddIgnoredActor(Target);
    const bool bCanBite = bInReach && !GetWorld()->LineTraceTestByChannel(Position + Up * 55.f,
        Target->GetActorLocation(), ECC_Visibility, Query);
    const double BiteAge = ServerNow - RoomWormBiteAt;
    if (BiteAge < .66)
    {
        if (!bHit && BiteAge >= BiteWindup)
        {
            bHit = true;
            if (bCanBite && (Facing.IsNearlyZero() || FVector::DotProduct(Facing, Creature.GetActorForwardVector()) > .45))
                Target->GetHealthComponent()->ApplyDamage(Damage * Scale, nullptr, &Creature);
        }
        return;
    }
    if (bCanBite)
    {
        if (Now < NextHit) return;
        if (!Facing.IsNearlyZero()) Creature.SetActorRotation(FRotationMatrix::MakeFromXZ(Facing, Up).ToQuat());
        Creature.SetState(EJTSForagerState::Attack, .66f);
        RoomWormBiteAt = ServerNow;
        NextHit = Now + (bHatchling ? 1.15 : 1.45);
        bHit = false;
        Creature.ForceNetUpdate();
        return;
    }
    if (Creature.State != EJTSForagerState::Walk) Creature.SetState(EJTSForagerState::Walk, 0);
    Creature.MoveTowards(Feet, FMath::Max(220.f, AttackSpeed) * (bHatchling ? 1.2f : 1.f), DeltaSeconds);
}

void UJTSCreatureTacticsComponent::UpdateRoomWormPose()
{
    const double Now = GetBurrowTime();
    const double Age = Now - BurrowAttackStarted;
    const bool bHatchling = RoomWormMode == EJTSRoomWormMode::Hatchling;
    const double Rise = bHatchling ? 1. : FMath::SmoothStep(0., double(RiseSeconds), Age);
    const double Dive = Posture == EJTSCreaturePosture::Retreat
        ? FMath::SmoothStep(0., double(DiveSeconds), Now - RoomWormDiveAt) : 0.;
    const double BiteAge = Now - RoomWormBiteAt;
    const double Windup = FMath::SmoothStep(0., .20, BiteAge) - FMath::SmoothStep(.20, double(BiteWindup), BiteAge);
    const double Lunge = FMath::SmoothStep(.20, double(BiteWindup), BiteAge) - FMath::SmoothStep(.36, .66, BiteAge);
    const auto* Creature = CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    const double Crawl = Creature->State == EJTSForagerState::Walk
        || (bHatchling && Creature->State == EJTSForagerState::Emerge) ? 1. : 0.;
    const double Wave = FMath::Sin(Age * 15.) * Crawl;
    const FVector Offset(52. * Lunge - 16. * Windup, 10. * Wave, -240. * (1. - Rise + Dive) + 9. * FMath::Abs(Wave));
    const bool bRestingHatchling = bHatchling && Creature->State == EJTSForagerState::Idle;
    const FRotator Rotation(20. * Windup - 41. * Lunge - 40. * Dive - (bRestingHatchling ? 52. : 52. * Crawl), 6. * Wave, 5. * Wave);
    if (AdultWormMesh && WormTransition)
        Creature->Mesh->SetRelativeLocationAndRotation(BodyOffset + Offset, Rotation);
    if (Visual)
    {
        Visual->SetRelativeLocationAndRotation(BodyOffset + Offset, Rotation);
        Visual->SetRelativeScale3D(BodySize * FVector(1. + .15 * Lunge, 1. - .12 * Lunge, 1. + .10 * Windup));
    }
    if (BurrowHitBox)
        BurrowHitBox->SetRelativeLocationAndRotation(Offset + Rotation.RotateVector(FVector(0, 0, BurrowHitHalfExtent.Z)), Rotation);
}
