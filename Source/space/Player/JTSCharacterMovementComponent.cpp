#include "space/Player/JTSCharacterMovementComponent.h"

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

void UJTSCharacterMovementComponent::OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
{
    Super::OnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
    if (PreviousMovementMode == MOVE_Custom && PreviousCustomMode == WindrowPushMode && !IsWindrowPushing()
        && CharacterOwner && CharacterOwner->HasAuthority())
        if (auto* Player = Cast<AJTSCharacter>(CharacterOwner))
            Player->ReleaseWindrowPush();
}
