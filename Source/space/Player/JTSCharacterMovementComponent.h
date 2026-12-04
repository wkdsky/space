#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "JTSCharacterMovementComponent.generated.h"

UCLASS()
class SPACE_API UJTSCharacterMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()

public:
    static constexpr uint8 WindrowPushMode = 1;

    bool IsWindrowPushing() const { return MovementMode == MOVE_Custom && CustomMovementMode == WindrowPushMode; }
    virtual float GetMaxSpeed() const override;
    virtual void AddImpulse(FVector Impulse, bool bVelocityChange = false) override;

protected:
    virtual void PhysicsRotation(float DeltaSeconds) override;
    virtual void PhysCustom(float DeltaSeconds, int32 Iterations) override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;
};
