#include "space/Player/JTSCharacterMovementComponent.h"

#include "Engine/ScopedMovementUpdate.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Player/JTSCharacter.h"

float UJTSCharacterMovementComponent::GetMaxSpeed() const
{
    const auto* Player = Cast<AJTSCharacter>(CharacterOwner);
    if (IsWindrowPushing() && Player)
        if (const auto* Turner = Player->GetActiveWindrowTurner())
            return Turner->GetEffectiveTravelSpeed();
    return Super::GetMaxSpeed();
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
    if (!IsWindrowPushing()) Super::PhysicsRotation(DeltaSeconds);
}

void UJTSCharacterMovementComponent::PhysCustom(float DeltaSeconds, int32 Iterations)
{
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
    const double Steering = FMath::Clamp(FVector::DotProduct(Acceleration, Player.GetActorRightVector())
        / FMath::Max(1.f, GetMaxAcceleration()), -1., 1.);
    const double SteerRate = FMath::DegreesToRadians(95.);
    const int32 Steps = FMath::Clamp(FMath::CeilToInt(DeltaSeconds / .025f), 1, 20);
    const double StepTime = DeltaSeconds / Steps;
    double Speed = FMath::Max(0., FVector::DotProduct(Velocity, StartForward));
    for (int32 Step = 0; Step < Steps; ++Step)
    {
        Speed = FMath::FInterpConstantTo(Speed, double(GetMaxSpeed()), StepTime, 620.);
        const FQuat Turn(Up, Steering * SteerRate * StepTime);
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
        const FVector BalancedPivot = CartOffset * 0.55;
        const FVector Travel = Direction * Speed * StepTime;
        if (TryStep(Travel, BalancedPivot, CartEnd))
        {
            Velocity = Turn.RotateVector(Forward) * Speed;
            if (Player.HasAuthority())
            {
                const double ForwardStep = FMath::Max(0., FVector::DotProduct(CartEnd.GetLocation() - CartStart.GetLocation(), Direction));
                Turner.RecordSteeredStep(Player, ForwardStep, CartEnd);
            }
            continue;
        }

        // Allow turning in place away from an obstacle rather than wedging against walls or curbs.
        if (FMath::Abs(Steering) > UE_KINDA_SMALL_NUMBER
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
    if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == WindrowPushMode && !IsWindrowPushing()
        && CharacterOwner && CharacterOwner->HasAuthority())
        if (auto* Player = Cast<AJTSCharacter>(CharacterOwner))
            Player->ReleaseWindrowPush();
}
