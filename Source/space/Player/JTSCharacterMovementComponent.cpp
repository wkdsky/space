#include "space/Player/JTSCharacterMovementComponent.h"

#include "Engine/ScopedMovementUpdate.h"
#include "Engine/World.h"
#include "Components/CapsuleComponent.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Player/JTSCharacter.h"

float UJTSCharacterMovementComponent::GetGravityZ() const
{
    if (IsFalling() && CharacterOwner && CharacterOwner->JumpCurrentCount > 0)
        return -JumpTakeoffSpeed / JumpRiseSeconds;
    return Super::GetGravityZ();
}

void UJTSCharacterMovementComponent::PhysFalling(float DeltaSeconds, int32 Iterations)
{
    Super::PhysFalling(DeltaSeconds, Iterations);
    if (!HasValidData() || !IsFalling() || CharacterOwner->JumpCurrentCount == 0) return;
    const FVector Up = -GetGravityDirection();
    const double UpSpeed = FVector::DotProduct(Velocity, Up);
    const FVector Forward = FVector::VectorPlaneProject(Acceleration, Up).GetSafeNormal();
    if (Forward.IsNearlyZero() || UpSpeed > 120. || UpSpeed < -320.) return;

    // A toe caught on a lip may settle on it only if the whole capsule fits there.
    // Use the movement collision channel, profile and gravity frame of this pawn.
    const UCapsuleComponent* Capsule = CharacterOwner->GetCapsuleComponent();
    const FVector Start = UpdatedComponent->GetComponentLocation();
    const FVector Feet = Start - Up * Capsule->GetScaledCapsuleHalfHeight();
    const FVector Rim = Feet + Forward * (Capsule->GetScaledCapsuleRadius() + 4.);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(JumpLip), false, CharacterOwner);
    FCollisionResponseParams Response;
    InitCollisionParams(Query, Response);
    FHitResult Top;
    if (!GetWorld()->LineTraceSingleByChannel(Top, Rim + Up * 14., Rim - Up * 2.,
        Capsule->GetCollisionObjectType(), Query, Response) || !IsWalkable(Top)) return;

    const FQuat Rotation = UpdatedComponent->GetComponentQuat();
    FScopedMovementUpdate Step(UpdatedComponent, EScopedUpdate::DeferredUpdates);
    FHitResult Hit;
    MoveUpdatedComponent(Up * 16., Rotation, true, &Hit);
    if (!Hit.bBlockingHit)
    {
        MoveUpdatedComponent(Forward * FMath::Clamp(GetMaxSpeed() * DeltaSeconds, 4.f, 14.f), Rotation, true, &Hit);
        if (!Hit.bBlockingHit)
        {
            MoveUpdatedComponent(-Up * 20., Rotation, true, &Hit);
            if (Hit.IsValidBlockingHit() && Hit.GetComponent() == Top.GetComponent()
                && IsValidLandingSpot(UpdatedComponent->GetComponentLocation(), Hit))
            {
                ProcessLanded(Hit, 0.f, Iterations);
                return;
            }
        }
    }
    Step.RevertMove();
}

float UJTSCharacterMovementComponent::GetMaxSpeed() const
{
    const auto* Player = Cast<AJTSCharacter>(CharacterOwner);
    if (IsPoolSwimming()) return Player && Player->CanSprintNow() ? 345.f : 220.f;
    if (IsWindrowPushing() && Player)
        if (const auto* Turner = Player->GetActiveWindrowTurner())
            return Turner->GetEffectiveTravelSpeed();
    return Super::GetMaxSpeed() * EncounterSpeedScale;
}

void UJTSCharacterMovementComponent::SetEncounterSpeedScale(float Scale)
{
    if (!GetOwner()->HasAuthority() || Scale == EncounterSpeedScale) return;
    EncounterSpeedScale = FMath::Clamp(Scale, 0.f, 1.f);
    GetOwner()->ForceNetUpdate();
}

void UJTSCharacterMovementComponent::AddImpulse(FVector Impulse, bool bVelocityChange)
{
    if (IsWindrowPushing() && !Impulse.IsNearlyZero())
        if (auto* Player = Cast<AJTSCharacter>(CharacterOwner))
            Player->ReleaseWindrowPush();
    Super::AddImpulse(Impulse, bVelocityChange);
}

void UJTSCharacterMovementComponent::PhysicsRotation(float DeltaSeconds)
{
    if (!IsWindrowPushing() && !IsPoolSwimming() && !IsPoolClimbing()) Super::PhysicsRotation(DeltaSeconds);
}

void UJTSCharacterMovementComponent::PhysCustom(float DeltaSeconds, int32 Iterations)
{
    if (IsPoolSwimming())
    {
        PhysColdWater(DeltaSeconds);
        return;
    }
    if (IsPoolClimbing())
    {
        PhysPoolExit(DeltaSeconds);
        return;
    }
    if (!IsWindrowPushing())
    {
        Super::PhysCustom(DeltaSeconds, Iterations);
        return;
    }
    if (DeltaSeconds < MIN_TICK_TIME || !HasValidData()) return;

    auto* Player = Cast<AJTSCharacter>(CharacterOwner);
    auto* Turner = Player ? Player->GetActiveWindrowTurner() : nullptr;
    if (!Turner)
    {
        Velocity = FVector::ZeroVector;
        return;
    }
    if (Turner->CanSteer())
    {
        PhysSteeredWindrow(DeltaSeconds, *Player, *Turner);
        return;
    }

    const FVector Forward = Player->GetWindrowPushDirection();
    if (Forward.IsNearlyZero())
    {
        Velocity = FVector::ZeroVector;
        return;
    }
    const double SpeedLimit = GetMaxSpeed();
    // For a dual-handle turner the server-approved grip is the forward intent.
    const double Intent = Turner->bBidirectional ? 1.
        : FMath::Clamp(FVector::DotProduct(Acceleration, Forward) / FMath::Max(1.f, GetMaxAcceleration()), 0., 1.);
    const double Speed = FMath::FInterpConstantTo(FMath::Max(0., FVector::DotProduct(Velocity, Forward)),
        Intent * SpeedLimit, DeltaSeconds, 620.);
    const double Distance = FMath::Min(Speed * DeltaSeconds, Turner->GetPushTravelRemaining(*Player));
    const FVector Start = UpdatedComponent->GetComponentLocation();
    FHitResult Hit;
    if (Distance > UE_SMALL_NUMBER)
        MoveUpdatedComponent(Forward * Distance, UpdatedComponent->GetComponentQuat(), true, &Hit);
    const double Actual = FMath::Clamp(FVector::DotProduct(UpdatedComponent->GetComponentLocation() - Start, Forward), 0., Distance);
    Velocity = Forward * (Actual / DeltaSeconds);
    if (Player->HasAuthority()) Turner->RecordPushStep(*Player, Actual);
}

void UJTSCharacterMovementComponent::UpdateCharacterStateBeforeMovement(float DeltaSeconds)
{
    Super::UpdateCharacterStateBeforeMovement(DeltaSeconds);
    CheckPoolEntry();
}

void UJTSCharacterMovementComponent::PhysSteeredWindrow(float DeltaSeconds, AJTSCharacter& Player, AJTSWindrowTurner& Turner)
{
    const USceneComponent* Chassis = Turner.GetRootComponent();
    if (Chassis->GetAttachParent() != UpdatedComponent)
    {
        Velocity = FVector::ZeroVector;
        return;
    }
    const FVector Up = Turner.GetTrackUp();
    const FVector StartForward = Player.GetActorForwardVector();
    const FVector Input = Acceleration / FMath::Max(1.f, GetMaxAcceleration());
    const double SteerInput = Input.Dot(Player.GetActorRightVector());
    const double DriveInput = Input.Dot(StartForward);
    // Recover the two key axes after character movement normalizes diagonal input.
    const double Steering = Turner.bRideable ? FMath::Sign(SteerInput) * (FMath::Abs(SteerInput) > .1) : SteerInput;
    const double Throttle = !Turner.bRideable ? 1. : FMath::Abs(DriveInput) < .1 ? 0. : FMath::Sign(DriveInput);
    const auto Drive = Turner.GetReclaimDrive();
    const bool ZeroTurn = Drive.IsSet() && Drive->bZeroTurn;
    const double TopSpeed = Drive.IsSet() ? Drive->Speed : GetMaxSpeed();
    const double SteerRate = FMath::DegreesToRadians(Drive.IsSet() ? Drive->TurnDegrees : 95. + .4 * (TopSpeed - Turner.TravelSpeed));
    const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / .025f), 1, 20);
    const double StepTime = DeltaSeconds / Steps;
    double Speed = FMath::Clamp(Velocity.Dot(StartForward), Turner.bRideable ? -TopSpeed : 0., TopSpeed);
    for (int32 Step = 0; Step < Steps; ++Step)
    {
        Speed = FMath::FInterpConstantTo(Speed, Throttle * TopSpeed, StepTime, Throttle * Speed <= 0. ? 620. : 380.);
        if (Turner.bRideable && FMath::IsNearlyZero(Speed) && (!ZeroTurn || Steering == 0.))
        {
            Velocity = FVector::ZeroVector;
            continue;
        }
        // Wheeled steering follows signed travel. Differential tracks can yaw without throttle.
        double YawRate = SteerRate;
        if (Turner.bRideable && !ZeroTurn)
            YawRate = Drive.IsSet() ? SteerRate * Speed / TopSpeed : FMath::Clamp(Speed / 225., -SteerRate, SteerRate);
        const FQuat Turn(Up, Steering * YawRate * StepTime);
        const FVector Forward = Player.GetActorForwardVector();
        const FVector Direction = (Forward + Turn.RotateVector(Forward)).GetSafeNormal();
        // Character movement can defer propagation to attached actors until the outer move ends.
        const FTransform CartStart = Chassis->GetRelativeTransform() * UpdatedComponent->GetComponentTransform();
        const FVector CartOffset = CartStart.GetLocation() - UpdatedComponent->GetComponentLocation();

        const auto TryStep = [&](const FVector& Travel, const FVector& PivotOffset, FTransform& OutCartEnd)
        {
            const FVector CartFromPivot = CartOffset - PivotOffset;
            const FVector CartSwing = Turn.RotateVector(CartFromPivot) - CartFromPivot;
            OutCartEnd = FTransform(Turn * CartStart.GetRotation(), CartStart.GetLocation() + Travel + CartSwing, CartStart.GetScale3D());
            if (!Turner.CanMoveChassis(Player, CartStart, OutCartEnd)) return false;

            const FVector CapsuleTravel = Travel + PivotOffset - Turn.RotateVector(PivotOffset);
            FHitResult Hit;
            {
                FScopedMovementUpdate Move(UpdatedComponent, EScopedUpdate::DeferredUpdates);
                MoveUpdatedComponent(CapsuleTravel, Turn * UpdatedComponent->GetComponentQuat(), true, &Hit);
                if (Hit.bBlockingHit) Move.RevertMove();
            }
            return !Hit.bBlockingHit;
        };

        FTransform CartEnd;
        const FVector BalancedPivot = ZeroTurn ? CartOffset : Turner.bRideable ? CartOffset - Forward * 100. : CartOffset * 0.55;
        const FVector Travel = Direction * Speed * StepTime;
        if (TryStep(Travel, BalancedPivot, CartEnd))
        {
            Velocity = Turn.RotateVector(Forward) * Speed;
            if (Player.HasAuthority())
            {
                const double ForwardStep = Speed * StepTime;
                Turner.RecordSteeredStep(Player, ForwardStep, CartEnd);
            }
            continue;
        }

        // Allow turning in place away from an obstacle rather than wedging against walls or curbs.
        if (ZeroTurn && Steering != 0. && Speed != 0. && TryStep(FVector::ZeroVector, CartOffset, CartEnd))
        {
            Speed = 0.;
            Velocity = FVector::ZeroVector;
            continue;
        }
        if (!Turner.bRideable && FMath::Abs(Steering) > UE_KINDA_SMALL_NUMBER
            && (TryStep(FVector::ZeroVector, BalancedPivot, CartEnd)
                || TryStep(FVector::ZeroVector, CartOffset, CartEnd)
                || TryStep(FVector::ZeroVector, FVector::ZeroVector, CartEnd)))
        {
            Speed = 0.;
            Velocity = FVector::ZeroVector;
            continue;
        }

        Velocity = FVector::ZeroVector;
        return;
    }
}

void UJTSCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
    if (IsPoolClimbing()) bCompletingPoolExit = false;
    if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == PoolExitMode
        && !IsPoolClimbing() && CharacterOwner && CharacterOwner->HasAuthority())
    {
        PoolExitPath.bActive = false;
        CharacterOwner->ForceNetUpdate();
    }
    if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == WindrowPushMode && !IsWindrowPushing()
        && CharacterOwner && CharacterOwner->HasAuthority())
        if (auto* Player = Cast<AJTSCharacter>(CharacterOwner))
            Player->ReleaseWindrowPush();
}
