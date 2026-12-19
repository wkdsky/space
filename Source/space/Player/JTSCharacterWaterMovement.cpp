#include "space/Player/JTSCharacterMovementComponent.h"

#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/Controller.h"
#include "Net/UnrealNetwork.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

namespace
{
constexpr double FloatHeight = -38.;
constexpr double DiveHeight = -68.;
constexpr double ExitTolerance = 1.5;
constexpr double LadderRegrabDelay = .65;
constexpr double LadderPushOffTime = .30;

const AJTSIcePoolGrid* FindSwimmablePool(UWorld* World, const FVector& Feet)
{
    const auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const auto* Pool = Perception ? Perception->FindIcePool(Feet) : nullptr;
    return Pool && Pool->bVoronoi && Pool->IsSubmergedAt(Feet) ? Pool : nullptr;
}

bool IsSwimmingTowardLadder(const AJTSCharacter& Player, const AJTSPoolLadder& Ladder)
{
    const FVector Up = -Player.GetCharacterMovement()->GetGravityDirection();
    const FVector TowardLadder = FVector::VectorPlaneProject(Ladder.GetActorLocation() - Player.GetActorLocation(), Up);
    const FVector SwimForward = FVector::VectorPlaneProject(Player.GetViewRotation().Vector(), Up);
    return FVector::DotProduct(TowardLadder.GetSafeNormal(), SwimForward.GetSafeNormal()) > .35;
}
}

UJTSCharacterMovementComponent::UJTSCharacterMovementComponent()
{
    SetIsReplicatedByDefault(true);
}

void UJTSCharacterMovementComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UJTSCharacterMovementComponent, PoolExitPath);
    DOREPLIFETIME(UJTSCharacterMovementComponent, EncounterSpeedScale);
}

bool UJTSCharacterMovementComponent::IsPoolDiving() const
{
    if (!IsPoolSwimming() || !HasValidData()) return false;
    const FVector Position = UpdatedComponent->GetComponentLocation();
    const FVector Feet = Position + GetGravityDirection() * CharacterOwner->GetSimpleCollisionHalfHeight();
    const auto* Pool = FindSwimmablePool(GetWorld(), Feet);
    return Pool && Pool->GetActorTransform().InverseTransformPosition(Position).Z < DiveHeight;
}

bool UJTSCharacterMovementComponent::TryPoolLadderInput(float Axis)
{
    if (!HasValidData()) return false;
    if (IsPoolClimbing())
    {
        if (PoolExitPath.bInputDriven) CharacterOwner->AddMovementInput(-GetGravityDirection(), Axis);
        return true;
    }

    auto* Player = Cast<AJTSCharacter>(CharacterOwner);
    const double Now = GetWorld()->GetTimeSeconds();
    if (IsFalling() && Now < PoolLadderRegrabTime - (LadderRegrabDelay - LadderPushOffTime)) return true;
    if (Axis <= .3f || !IsPoolSwimming() || IsPoolDiving() || Now < PoolLadderRegrabTime
        || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) return false;

    const FVector Position = UpdatedComponent->GetComponentLocation();
    TArray<FOverlapResult> Nearby;
    GetWorld()->OverlapMultiByObjectType(Nearby, Position, FQuat::Identity,
        FCollisionObjectQueryParams(ECC_WorldDynamic), FCollisionShape::MakeSphere(115.f));
    AJTSPoolLadder* Best = nullptr;
    double BestDistance = MAX_dbl;
    for (const auto& Overlap : Nearby)
    {
        auto* Ladder = Cast<AJTSPoolLadder>(Overlap.GetActor());
        if (!Ladder || !IsSwimmingTowardLadder(*Player, *Ladder)) continue;
        const double Distance = Ladder->GetMountDistanceSquared(*Player, false);
        if (Distance >= BestDistance) continue;
        Best = Ladder;
        BestDistance = Distance;
    }
    if (!Best) return false;
    if (Player->HasAuthority()) return Best->TryMount(*Player, false);
    if (Now >= NextPoolMountRequestTime)
    {
        NextPoolMountRequestTime = Now + .2;
        ServerMountPoolLadder(Best);
    }
    return true;
}

void UJTSCharacterMovementComponent::ServerMountPoolLadder_Implementation(AJTSPoolLadder* Ladder)
{
    auto* Player = Cast<AJTSCharacter>(CharacterOwner);
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now < NextPoolMountRequestTime || Now < PoolLadderRegrabTime || !IsPoolSwimming() || IsPoolDiving()
        || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)
        || !Player->GetController() || Player->GetController()->IsMoveInputIgnored()
        || !IsValid(Ladder) || Ladder->GetWorld() != GetWorld()) return;
    NextPoolMountRequestTime = Now + .15;
    Ladder->TryMount(*Player, false);
}

bool UJTSCharacterMovementComponent::CanReleasePoolLadder() const
{
    return IsPoolClimbing() && PoolExitPath.bActive && PoolExitPath.bInputDriven && !bCompletingPoolExit;
}

void UJTSCharacterMovementComponent::RequestPoolLadderRelease()
{
    if (!CanReleasePoolLadder()) return;
    if (!CharacterOwner->HasAuthority()) PoolLadderRegrabTime = GetWorld()->GetTimeSeconds() + LadderRegrabDelay;
    ServerReleasePoolLadder();
}

void UJTSCharacterMovementComponent::ServerReleasePoolLadder_Implementation()
{
    const auto* Player = Cast<AJTSCharacter>(CharacterOwner);
    if (CanReleasePoolLadder() && UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)
        && Player->GetController() && !Player->GetController()->IsMoveInputIgnored())
    {
        ReleasePoolLadder();
    }
}

void UJTSCharacterMovementComponent::ReleasePoolLadder()
{
    const FVector Up = -GetGravityDirection();
    const FVector TowardWater = FVector::VectorPlaneProject(PoolExitPath.Mount - PoolExitPath.Landing, Up).GetSafeNormal();
    PoolLadderRegrabTime = GetWorld()->GetTimeSeconds() + LadderRegrabDelay;
    SetMovementMode(MOVE_Falling);
    Velocity = TowardWater * 125. - Up * 85.;
    CharacterOwner->ForceNetUpdate();
}

void UJTSCharacterMovementComponent::CheckPoolEntry()
{
    if (!HasValidData() || (!IsFalling() && !IsMovingOnGround())) return;
    const FVector Up = -GetGravityDirection();
    const FVector Feet = UpdatedComponent->GetComponentLocation() - Up * CharacterOwner->GetSimpleCollisionHalfHeight();
    if (!FindSwimmablePool(GetWorld(), Feet)) return;

    const double VerticalSpeed = FVector::DotProduct(Velocity, Up);
    Velocity = FVector::VectorPlaneProject(Velocity, Up).GetClampedToMaxSize(220.)
        + Up * FMath::Clamp(VerticalSpeed, -150., 0.);
    SetMovementMode(MOVE_Custom, ColdWaterMode);
}

void UJTSCharacterMovementComponent::PhysColdWater(float DeltaSeconds)
{
    if (!HasValidData() || DeltaSeconds < MIN_TICK_TIME) return;
    const FVector Position = UpdatedComponent->GetComponentLocation();
    const FVector Up = -GetGravityDirection();
    const FVector Feet = Position - Up * CharacterOwner->GetSimpleCollisionHalfHeight();
    const auto* Pool = FindSwimmablePool(GetWorld(), Feet);
    if (!Pool)
    {
        SetMovementMode(MOVE_Falling);
        return;
    }

    const double Height = Pool->GetActorTransform().InverseTransformPosition(Position).Z;
    const FVector Input = Acceleration / FMath::Max(1.f, GetMaxAcceleration());
    const FVector PlanarInput = FVector::VectorPlaneProject(Input, Up);
    const double VerticalInput = FVector::DotProduct(Input, Up);
    const double Speed = GetMaxSpeed();
    const double MaxVerticalSpeed = Speed * .85;
    const double SurfaceOffset = FloatHeight - Height;
    const double SurfaceSpeedLimit = SurfaceOffset / DeltaSeconds;
    const double FloatSpeed = FMath::Clamp(SurfaceOffset * FMath::Min(6., 1. / DeltaSeconds), -142., MaxVerticalSpeed);
    const bool bPushingOffLadder = GetWorld()->GetTimeSeconds() < PoolLadderRegrabTime - (LadderRegrabDelay - LadderPushOffTime);
    const FVector PlanarTarget = bPushingOffLadder ? FVector::VectorPlaneProject(Velocity, Up) : PlanarInput * Speed;
    double VerticalTarget = VerticalInput * MaxVerticalSpeed;
    if (VerticalInput > .06)
    {
        VerticalTarget = FMath::Min(VerticalTarget, FloatSpeed);
    }
    else if (Height >= DiveHeight && VerticalInput >= -.06)
    {
        VerticalTarget = FloatSpeed;
    }
    const FVector Target = PlanarTarget + Up * VerticalTarget;
    Velocity = FMath::VInterpConstantTo(Velocity, Target, DeltaSeconds, Target.IsNearlyZero() ? 560. : 670.);
    if (VerticalInput >= -.06)
    {
        // Bound upward travel after acceleration so long frames also settle at the waterline.
        const double UpSpeed = FVector::DotProduct(Velocity, Up);
        Velocity -= Up * FMath::Max(0., UpSpeed - FMath::Max(0., SurfaceSpeedLimit));
    }

    FQuat Rotation = UpdatedComponent->GetComponentQuat();
    if (!bPushingOffLadder && PlanarInput.SizeSquared() > .015)
    {
        const FQuat Facing = FRotationMatrix::MakeFromXZ(PlanarInput, Up).ToQuat();
        Rotation = FMath::QInterpTo(Rotation, Facing, DeltaSeconds, 9.f);
    }
    const FVector Delta = Velocity * DeltaSeconds;
    FHitResult Hit;
    SafeMoveUpdatedComponent(Delta, Rotation, true, Hit);
    if (Hit.IsValidBlockingHit()) SlideAlongSurface(Delta, 1.f - Hit.Time, Hit.Normal, Hit, true);
    if (!bJustTeleported) Velocity = (UpdatedComponent->GetComponentLocation() - Position) / DeltaSeconds;
}

bool UJTSCharacterMovementComponent::StartPoolExit(const FVector& Surface, const FVector& MountPoint,
    const FVector& FirstRung, float RungSpacing, int32 RungCount, const FVector* WaterLevel, bool bDescending)
{
    if (!HasValidData() || !CharacterOwner->HasAuthority() || (bDescending ? !IsMovingOnGround() : !IsPoolSwimming()))
        return false;
    const auto* Capsule = CharacterOwner->GetCapsuleComponent();
    const FVector Up = -GetGravityDirection();
    const FVector Start = UpdatedComponent->GetComponentLocation();
    const FVector Landing = Surface + Up * (Capsule->GetScaledCapsuleHalfHeight() + 8.);
    FVector Mount = MountPoint + Up * FVector::DotProduct(Start - MountPoint, Up);
    if (WaterLevel && RungSpacing > 0.f && RungCount > 0)
    {
        const double WaterHeight = FVector::DotProduct(*WaterLevel - FirstRung, Up);
        const double SurfaceGrip = FMath::Clamp(FMath::RoundToDouble((WaterHeight + 42.) / RungSpacing),
            0., double(RungCount - 1));
        const double ReachHeight = FVector::DotProduct(Start - FirstRung, Up) + PoolLadderGripAboveMount;
        const double GripRung = !bDescending && IsPoolDiving()
            ? FMath::Clamp(FMath::CeilToDouble(ReachHeight / RungSpacing), 0., SurfaceGrip)
            : SurfaceGrip;
        const double StanceHeight = GripRung * RungSpacing - PoolLadderGripAboveMount;
        Mount = MountPoint + Up * (FVector::DotProduct(FirstRung - MountPoint, Up) + StanceHeight);
    }
    const FVector Crest = Mount + Up * FVector::DotProduct(Landing - Mount, Up);
    const FVector Forward = FVector::VectorPlaneProject(Landing - Mount, Up).GetSafeNormal();
    const FVector Entry = bDescending ? Crest : Mount;
    const double MaxMountDistance = bDescending ? 240. : 200.;
    if (Forward.IsNearlyZero() || FVector::DistSquared(Start, Entry) > FMath::Square(MaxMountDistance)) return false;
    const FQuat Rotation = FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat();

    FCollisionQueryParams Query(SCENE_QUERY_STAT(PoolExitClearance), false, CharacterOwner);
    FCollisionResponseParams Response;
    InitCollisionParams(Query, Response);
    const FCollisionShape Shape = Capsule->GetCollisionShape();
    const auto Blocked = [&](const FVector& From, const FVector& To)
    {
        return !From.Equals(To, ExitTolerance) && GetWorld()->SweepTestByChannel(From, To, Rotation,
            Capsule->GetCollisionObjectType(), Shape, Query, Response);
    };
    if (bDescending)
    {
        if (Blocked(Start, Crest) || Blocked(Crest, Mount)) return false;
    }
    else if (Blocked(Start, Mount) || Blocked(Mount, Crest) || Blocked(Crest, Landing)) return false;

    PoolExitPath.bActive = true;
    PoolExitPath.bInputDriven = WaterLevel != nullptr;
    PoolExitPath.bMountFromDeck = bDescending;
    PoolExitPath.Mount = Mount;
    PoolExitPath.MountStart = Start;
    PoolExitPath.Crest = Crest;
    PoolExitPath.Landing = Landing;
    PoolExitPath.FirstRung = FirstRung;
    PoolExitPath.RungSpacing = RungSpacing;
    PoolExitPath.RungCount = RungCount;
    StopMovementImmediately();
    SetMovementMode(MOVE_Custom, PoolExitMode);
    CharacterOwner->ForceNetUpdate();
    return true;
}

void UJTSCharacterMovementComponent::PhysPoolExit(float DeltaSeconds)
{
    if (!HasValidData() || DeltaSeconds < MIN_TICK_TIME || !PoolExitPath.bActive) return;
    const FVector Up = -GetGravityDirection();
    const FVector Start = UpdatedComponent->GetComponentLocation();
    const FVector FromCrest = PoolExitPath.Crest - Start;
    const double HeightToCrest = FVector::DotProduct(FromCrest, Up);
    const bool bAtTop = HeightToCrest <= ExitTolerance;
    const bool bAlongRails = FVector::VectorPlaneProject(FromCrest, Up).SizeSquared() <= FMath::Square(ExitTolerance);
    const bool bOnLadder = bAlongRails && FVector::DotProduct(Start - PoolExitPath.Mount, Up) >= -ExitTolerance;
    FVector Goal = bAtTop ? PoolExitPath.Landing : bOnLadder ? PoolExitPath.Crest : PoolExitPath.Mount;
    double Speed = bAtTop ? 125. : bOnLadder ? 105. : PoolExitPath.bInputDriven ? 135. : 175.;
    bool bLeavingIntoWater = false;
    bool bLeavingOntoDeck = bAtTop;
    if (PoolExitPath.bInputDriven)
    {
        const double Axis = FVector::DotProduct(Acceleration, Up) / FMath::Max(1.f, GetMaxAcceleration());
        const bool bUp = Axis > .1;
        const bool bDown = Axis < -.1;
        bCompletingPoolExit |= bUp && (bAtTop || (!bOnLadder && HeightToCrest < 18. && PoolExitPath.bMountFromDeck));
        bLeavingOntoDeck = bCompletingPoolExit;
        if (bLeavingOntoDeck)
        {
            Goal = PoolExitPath.Landing;
            Speed = 125.;
        }
        else if (bOnLadder)
        {
            Goal = bUp ? PoolExitPath.Crest : bDown ? PoolExitPath.Mount : Start;
            Speed = 105. * FMath::Abs(Axis);
            bLeavingIntoWater = bDown;
        }
        else if (HeightToCrest < 18.)
        {
            // The deck is a few centimeters below the clearance point used to cross its lip.
            Goal = PoolExitPath.bMountFromDeck ? PoolExitPath.Crest : Start;
            Speed = 125.;
        }
    }
    const FVector Forward = FVector::VectorPlaneProject(PoolExitPath.Landing - PoolExitPath.Mount, Up).GetSafeNormal();
    const FQuat Rotation = FMath::QInterpTo(UpdatedComponent->GetComponentQuat(),
        FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(), DeltaSeconds, 12.f);
    FHitResult Hit;
    SafeMoveUpdatedComponent((Goal - Start).GetClampedToMaxSize(Speed * DeltaSeconds), Rotation, true, Hit);
    Velocity = (UpdatedComponent->GetComponentLocation() - Start) / DeltaSeconds;
    const FVector Position = UpdatedComponent->GetComponentLocation();
    if (bLeavingIntoWater && Position.Equals(PoolExitPath.Mount, ExitTolerance))
    {
        ReleasePoolLadder();
    }
    else if (Hit.bBlockingHit || (bLeavingOntoDeck && Position.Equals(PoolExitPath.Landing, ExitTolerance)))
    {
        StopMovementImmediately();
        FFindFloorResult Floor;
        if (!Hit.bBlockingHit) FindFloor(Position, Floor, false);
        SetMovementMode(Floor.IsWalkableFloor() ? MOVE_Walking : MOVE_Falling);
    }
}
