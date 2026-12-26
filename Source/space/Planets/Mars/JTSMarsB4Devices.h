#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSMarsB4Devices.generated.h"

class AJTSCharacter;
class AJTSControlTerminal;
class AJTSInteriorZone;
class AJTSPlanetSurfaceCreature;
class AJTSWorldPickupActor;
class UBoxComponent;
class UStaticMeshComponent;
class USpotLightComponent;
struct FJTSBMBatteryState;

UCLASS(Blueprintable)
class SPACE_API AJTSSoilBed : public AActor
{
    GENERATED_BODY()

public:
    AJTSSoilBed();
    bool bReclaim=false;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Soil") TObjectPtr<UBoxComponent> Bounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Soil") TObjectPtr<UStaticMeshComponent> SoilMesh;
    bool ConsumeExcavationCell(const FVector& Location, double Now, double RecoverySeconds,
        FVector Travel = FVector::ZeroVector, double Spacing = 0., double WidthScale = 1.);

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    struct FSoilCell
    {
        double LastPass = 0.;
        double Fatigue = 0.;
        double Progress = 0.;
    };
    TMap<FIntPoint, FSoilCell> ExcavatedCells;
};

// Shared between server movement and client prediction. TravelSpeed comes from the authored push chassis.
struct FJTSReclaimDrive
{
    float Speed;
    float TurnDegrees;
    bool bZeroTurn;

    static FJTSReclaimDrive Evaluate(float BaseSpeed, bool Seated, bool Tracked, int32 SpeedLevel, int32 WorkLevel)
    {
        const bool ZeroTurn = Seated && Tracked;
        const float Base = FMath::Max(1.f, BaseSpeed) + (ZeroTurn ? 135.f : Seated ? 65.f : 0.f);
        const float Rate = ZeroTurn ? 180.f : Seated ? 65.f : 95.f;
        const float Flat = 31.5f * FMath::Max(0, SpeedLevel);
        // Bound travel and rotation per collision substep even with unlimited ranks.
        return { FMath::Min(900.f, (Base + Flat) * (1.f + .15f * FMath::Max(0, WorkLevel))),
            FMath::Min(300.f, Rate + .4f * Flat), ZeroTurn };
    }
};

// Purpose: Run the soil-bed turner and light its path.
// Responsibility: Replicate operating state and the beam direction from server travel.
// Dependency: Soil bed, facility power and an authored spotlight.
UCLASS(Blueprintable)
class SPACE_API AJTSWindrowTurner : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    AJTSWindrowTurner();
    void ApplyReclaimAppearance(class AJTSMineSettlement& Mine);
    static const FName PowerFlag;
    static const FName RestartingFlag;
    static const FName RestartedFlag;

    UPROPERTY(EditInstanceOnly, Replicated, BlueprintReadOnly, Category="Turner") TObjectPtr<AJTSSoilBed> Bed;
    UPROPERTY(EditInstanceOnly, Category="Turner") TObjectPtr<AJTSControlTerminal> Terminal;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Turner") TObjectPtr<UBoxComponent> InteractionBounds;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Turner") TObjectPtr<USpotLightComponent> Headlight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Turner") TObjectPtr<UStaticMeshComponent> HeadlightBeam;
    UPROPERTY(EditAnywhere, ReplicatedUsing=RefreshHeadlight, Category="Turner") bool bUseHeadlight = false;
    UPROPERTY(EditAnywhere, Category="Turner") bool bWalkBehind = false;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Turner") bool bBidirectional = false;
    UPROPERTY(EditInstanceOnly) bool bRideable = false;
    UPROPERTY(EditInstanceOnly) FVector DriverOffset = FVector(-67,0,155);
    UPROPERTY(EditAnywhere, Category="Turner") FVector HandleOffset = FVector(-120, 0, 34);
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Turner|Grip") TObjectPtr<USceneComponent> LeftHandleAnchor;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Turner|Grip") TObjectPtr<USceneComponent> RightHandleAnchor;
    UPROPERTY(EditDefaultsOnly, Category="Turner|Grip") float GripStandOff = 53.f;
    UPROPERTY(EditDefaultsOnly, Category="Turner|Grip") FVector LeftGripOffset = FVector(0, -36, 1);
    UPROPERTY(EditDefaultsOnly, Category="Turner|Grip") FVector RightGripOffset = FVector(0, 36, 1);
    UPROPERTY(EditAnywhere, Category="Turner") EJTSItemId ExcavatedItem = EJTSItemId::None;
    UPROPERTY(EditAnywhere, Category="Turner", meta=(ClampMin="50")) float ExcavationSpacing = 480.f;
    UPROPERTY(EditAnywhere, Category="Turner", meta=(ClampMin="1")) float SoilRecoverySeconds = 90.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Turner", meta=(ClampMin="1")) float TravelLength = 3000.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Turner", meta=(ClampMin="1")) float TravelSpeed = 150.f;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Turner", meta=(ClampMin="0")) float ImpactDamage = 3.f;
    UPROPERTY(EditInstanceOnly, Category="Turner", meta=(ClampMin="0", ClampMax="1")) float InitialProgress = 0.f;
    UPROPERTY(EditInstanceOnly, Category="Turner") bool bInitiallyReverse = false;
    UPROPERTY(ReplicatedUsing=OnRep_OperatingState, BlueprintReadOnly, Category="Turner") bool bRunning = false;
    UPROPERTY(ReplicatedUsing=OnRep_OperatingState, BlueprintReadOnly, Category="Turner") bool bJammed = false;
    UPROPERTY(ReplicatedUsing=OnRep_OperatingState, BlueprintReadOnly, Category="Turner") bool bAutomatic = false;

    UPROPERTY(EditInstanceOnly, Category="Turner") TArray<TObjectPtr<AActor>> InitialObstructions;
    UPROPERTY(EditAnywhere, Category="Turner") bool bAllowWormJams = true;

    bool TryJam(AJTSPlanetSurfaceCreature* Worm);
    FVector PredictPatrolLocation(double SecondsAhead) const;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;
    UFUNCTION(BlueprintPure, Category="Turner") FVector GetHandleAnchor(const APawn* Pawn) const;
    UFUNCTION(BlueprintPure, Category="Turner") float GetEffectiveTravelSpeed() const;
    TOptional<FJTSReclaimDrive> GetReclaimDrive() const;
    double TakeReclaimTravel();
    AJTSCharacter* GetOperator() const { return Operator.Get(); }
    static AJTSWindrowTurner* FindReachablePushHandle(AJTSCharacter& Player);
    bool CanGrab(AJTSCharacter* Player) const;
    bool TryGrab(AJTSCharacter& Player);
    void Release(AJTSCharacter& Player);
    void SetOperatorCollision(AJTSCharacter& Player, bool bIgnore);
    void UpdateWheelPresentation();
    void ResetWheelPresentation();
    FVector GetPushDirection() const;
    bool CanSteer() const;
    bool CanMoveChassis(const AJTSCharacter& Player, const FTransform& Start, const FTransform& Destination) const
    { return CanMoveChassis(&Player, Start, Destination); }
    bool CanMoveChassis(const AJTSCharacter* Player, const FTransform& Start, const FTransform& Destination) const;
    void RecordSteeredStep(AJTSCharacter& Player, double Step, const FTransform& Pose);
    FVector GetTrackUp() const { return TrackUp.IsNearlyZero() ? GetActorUpVector() : TrackUp; }
    double GetPushTravelRemaining(const AJTSCharacter& Player) const;
    void RecordPushStep(AJTSCharacter& Player, double Step);
    void GetGripTransforms(FTransform& Left, FTransform& Right) const;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void OnConstruction(const FTransform& Transform) override;
    UFUNCTION(BlueprintImplementableEvent, Category="Turner") void OperatingStateChanged();

private:
    TWeakObjectPtr<class AJTSMineSettlement> ReclaimMine;
    double ReclaimTravel = 0.;
    void UpdateTurner();
    // Keep the authored seat capability separate from the operator's current driving mode.
    bool bSeatConfigured = false;
    UPROPERTY(ReplicatedUsing=ApplyTurnerUpgrades) bool bSeatEnabled = false;
    UPROPERTY(ReplicatedUsing=ApplyTurnerUpgrades) float RollerWidthScale = 1.f;
    float AppliedRollerScale = 1.f;
    UFUNCTION() void ApplyTurnerUpgrades();
    void RefreshOperatingState();
    void UpdateTerminal() const;
    void MoveAlongBed(double DeltaSeconds);
    void RefreshGripAnchors();
    void ExcavateAlongTrack(double PreviousDistance);
    void Excavate(double Now, double Distance, const FJTSBMBatteryState* Battery);
    void ExcavateWhileSteering(double Step, const FTransform& Pose);
    bool HasChassisBounds() const;
    AJTSInteriorZone* ResolveSteeringRoom(const FVector& Point) const;
    bool FindGripClearance(AJTSCharacter& Player, const FVector& Forward, FVector& Target, FVector& CartOffset,
        TOptional<FVector>& Approach) const;
    AJTSWorldPickupActor* SpawnExcavatedPickup(const FTransform& Pose);
    bool IsNearHandle(const APawn* Pawn) const;
    FVector GetLocalHandle(bool bReverse) const;
    bool IsFrontHandleClosest(const APawn* Pawn) const;
    bool IsAtTravelLimit(bool bReverse) const;
    UPROPERTY(Replicated) TObjectPtr<AJTSCharacter> Operator;
    UPROPERTY(Replicated) FVector TrackForward = FVector::ZeroVector;
    UPROPERTY(Replicated) FVector TrackUp = FVector::ZeroVector;
    UPROPERTY(Replicated) double PushDistance = 0;
    double NextExcavationDistance = 0;
    TOptional<double> ExcavationGridOrigin;
    FVector GetPatrolLocation(double PatrolPhase, double Length) const;
    bool HasPower() const;
    bool CanClearJam() const;
    UFUNCTION() void OnRep_OperatingState();
    UFUNCTION() void RefreshHeadlight();
    UPROPERTY(ReplicatedUsing=RefreshHeadlight) bool bTravelReverse = false;

    FTimerHandle UpdateTimer;
    TWeakObjectPtr<AJTSPlanetSurfaceCreature> Jammer;
    TSet<TWeakObjectPtr<AJTSCharacter>> ImpactedPlayers;
    UPROPERTY(Replicated) FVector TrackCenter = FVector::ZeroVector;
    TWeakObjectPtr<USceneComponent> TrackParent;
    mutable TWeakObjectPtr<AJTSInteriorZone> SteeringRoom;
    struct FWheelVisual
    {
        TWeakObjectPtr<UStaticMeshComponent> Mesh;
        float SideSign = 0.f;
    };
    TArray<FWheelVisual> WheelVisuals;
    TWeakObjectPtr<UStaticMeshComponent> SteeringWheel;
    double SteeringAngle = 0.;
    FVector LastWheelLocation = FVector::ZeroVector;
    FVector LastWheelForward = FVector::ZeroVector;
    bool bHasWheelSample = false;
    bool bWheelVisualsCached = false;
    FName TrackSocket;
    double Phase = 0;
    double LastUpdate = 0;
    double NextVibration = 0;
    UPROPERTY(Replicated) double JammedUntil = 0;
    UPROPERTY(Replicated) bool bJammerBlocking = false;
    bool bManualRun = false;
};


/** Converts an inventory feedstock into a replicated, declining power supply for one terminal. */
UCLASS(Blueprintable)
class SPACE_API AJTSBioFuelCell : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    UPROPERTY(EditInstanceOnly, Category="Fuel Cell") TObjectPtr<AJTSControlTerminal> Terminal;
    UPROPERTY(EditAnywhere, Category="Fuel Cell") EJTSItemId Feedstock = EJTSItemId::None;
    UPROPERTY(EditAnywhere, Category="Fuel Cell") FName StablePowerFlag;
    UPROPERTY(EditAnywhere, Category="Fuel Cell") float SecondsPerItem = 14.f;
    UPROPERTY(EditAnywhere, Category="Fuel Cell") float MaximumReserve = 90.f;
    UPROPERTY(EditAnywhere, Category="Fuel Cell") FVector HopperOffset = FVector(0, 0, 115);
    UPROPERTY(EditInstanceOnly, Category="Fuel Cell") TArray<TObjectPtr<AActor>> PoweredIndicators;
    UPROPERTY(ReplicatedUsing=OnRep_Power, BlueprintReadOnly, Category="Fuel Cell") uint8 OutputLevel = 0;

    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

protected:
    virtual void BeginPlay() override;
    virtual void UpdateDevice() override;
    virtual FVector GetDeviceInteractionPoint() const override;

private:
    UFUNCTION() void OnRep_Power();
    double PoweredUntil = 0.;
};
