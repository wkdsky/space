#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "JTSCharacterMovementComponent.generated.h"

class AJTSCharacter;
class AJTSPoolLadder;
class AJTSWindrowTurner;

USTRUCT()
struct FJTSPoolExitPath
{
    GENERATED_BODY()

    UPROPERTY() bool bActive = false;
    // Planet room coordinates can exceed the range of a packed network vector.
    UPROPERTY() FVector Mount = FVector::ZeroVector;
    UPROPERTY() FVector MountStart = FVector::ZeroVector;
    UPROPERTY() FVector Crest = FVector::ZeroVector;
    UPROPERTY() FVector Landing = FVector::ZeroVector;
    UPROPERTY() FVector FirstRung = FVector::ZeroVector;
    UPROPERTY() float RungSpacing = 0.f;
    UPROPERTY() int32 RungCount = 0;
    UPROPERTY() bool bInputDriven = false;
    UPROPERTY() bool bMountFromDeck = false;
};

UCLASS()
class SPACE_API UJTSCharacterMovementComponent : public UCharacterMovementComponent
{
    GENERATED_BODY()

public:
    UJTSCharacterMovementComponent();

    static constexpr uint8 WindrowPushMode = 1;
    static constexpr uint8 ColdWaterMode = 2;
    static constexpr uint8 PoolExitMode = 3;
    static constexpr double PoolLadderGripAboveMount = 48.;

    bool IsWindrowPushing() const { return MovementMode == MOVE_Custom && CustomMovementMode == WindrowPushMode; }
    bool IsPoolSwimming() const { return MovementMode == MOVE_Custom && CustomMovementMode == ColdWaterMode; }
    bool IsPoolClimbing() const { return MovementMode == MOVE_Custom && CustomMovementMode == PoolExitMode; }
    bool IsPoolDiving() const;
    bool TryPoolLadderInput(float Axis);
    bool CanReleasePoolLadder() const;
    void RequestPoolLadderRelease();
    bool StartPoolExit(const FVector& Surface, const FVector& MountPoint,
        const FVector& FirstRung = FVector::ZeroVector, float RungSpacing = 0.f,
        int32 RungCount = 0, const FVector* WaterLevel = nullptr, bool bDescending = false);
    const FJTSPoolExitPath& GetPoolExitPath() const { return PoolExitPath; }
    virtual float GetMaxSpeed() const override;
    void SetEncounterSpeedScale(float Scale);
    float GetEncounterSpeedScale() const { return EncounterSpeedScale; }
    // The same standing jump for every loadout. All distances are along local gravity.
    static constexpr float JumpHeightCm = 115.f;
    static constexpr float JumpRiseSeconds = .30f;
    static constexpr float JumpTakeoffSpeed = 2.f * JumpHeightCm / JumpRiseSeconds;
    virtual float GetMaxJumpHeight() const override { return JumpHeightCm; }
    virtual float GetGravityZ() const override;
    virtual void AddImpulse(FVector Impulse, bool bVelocityChange = false) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    virtual void PhysFalling(float DeltaSeconds, int32 Iterations) override;
    virtual void PhysicsRotation(float DeltaSeconds) override;
    virtual void PhysCustom(float DeltaSeconds, int32 Iterations) override;
    virtual void UpdateCharacterStateBeforeMovement(float DeltaSeconds) override;
    virtual void OnMovementModeChanged(EMovementMode PreviousMovementMode, uint8 PreviousCustomMode) override;

private:
    void PhysSteeredWindrow(float DeltaSeconds, AJTSCharacter& Player, AJTSWindrowTurner& Turner);
    void PhysColdWater(float DeltaSeconds);
    void PhysPoolExit(float DeltaSeconds);
    void CheckPoolEntry();
    void ReleasePoolLadder();

    UFUNCTION(Server, Reliable) void ServerMountPoolLadder(AJTSPoolLadder* Ladder);
    UFUNCTION(Server, Reliable) void ServerReleasePoolLadder();

    UPROPERTY(Replicated) float EncounterSpeedScale = 1.f;
    UPROPERTY(Replicated) FJTSPoolExitPath PoolExitPath;
    bool bCompletingPoolExit = false;
    double NextPoolMountRequestTime = 0.;
    double PoolLadderRegrabTime = 0.;
};
