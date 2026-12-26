#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "JTSPhysicalElevator.generated.h"

class UJTSFacilityConditionComponent;
class UStaticMeshComponent;
class UTextRenderComponent;

DECLARE_MULTICAST_DELEGATE(FJTSElevatorStateChanged);

UENUM(BlueprintType)
enum class EJTSElevatorPhase : uint8
{
    Stopped, Closing, Traveling, Opening
};

USTRUCT()
struct FJTSElevatorMotion
{
    GENERATED_BODY()

    UPROPERTY() EJTSElevatorPhase Phase = EJTSElevatorPhase::Stopped;
    UPROPERTY() uint8 FromStop = 1;
    UPROPERTY() uint8 ToStop = 1;
    // Next physical landing, which may be an unrequested intermediate stop.
    UPROPERTY() uint8 NextStop = 1;
    UPROPERTY() bool bThirdUnlocked = false;
    UPROPERTY() double StartedAt = 0.;
    UPROPERTY() float InitialOpenness = 1.f;
    UPROPERTY() uint8 HallCalls = 0;
    UPROPERTY() uint8 CarCalls = 0;
    UPROPERTY() int8 Direction = 0;
};

/** Two stops by default, with an optional third pair of landing doors. Its mobile collision floor is the character movement base. */
UCLASS(Blueprintable)
class SPACE_API AJTSPhysicalElevator : public AActor
{
    GENERATED_BODY()

public:
    AJTSPhysicalElevator();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> Cabin;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> CabinFloor;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> CabinLeft;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> CabinRight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> LowerLeft;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> LowerRight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> UpperLeft;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> UpperRight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSFacilityConditionComponent> Conditions;

    UPROPERTY(EditAnywhere, Category="Elevator") FVector UpperOffset = FVector(0, 0, 2400);
    UPROPERTY(EditAnywhere, Category="Elevator") FVector DoorTravel = FVector(0, 84, 0);
    UPROPERTY(EditAnywhere, Category="Elevator") FVector ThresholdCenter = FVector(120, 0, 110);
    UPROPERTY(EditAnywhere, Category="Elevator") FVector ThresholdHalfExtent = FVector(50, 115, 110);
    UPROPERTY(EditAnywhere, Category="Elevator", meta=(ClampMin="0.1")) float DoorSeconds = 1.2f;
    UPROPERTY(EditAnywhere, Category="Elevator", meta=(ClampMin="0.1")) float TravelSeconds = 8.f;
    UPROPERTY(EditAnywhere, Category="Elevator", meta=(ClampMin="0")) float BoardingSeconds = 3.f;
    UPROPERTY(EditAnywhere, Category="Elevator") FVector CabinHalfExtent = FVector(210, 175, 200);
    UPROPERTY(EditAnywhere, Category="Elevator") FText LowerStopLabel;
    UPROPERTY(EditAnywhere, Category="Elevator") FText UpperStopLabel;
    UPROPERTY(EditAnywhere, Category="Elevator") FText ThirdStopLabel;
    UPROPERTY(EditAnywhere, Category="Elevator|Camera", meta=(ClampMin="0")) float CabinCameraArmLimit = 0.f;

    UFUNCTION(BlueprintPure) EJTSElevatorPhase GetPhase() const { return Motion.Phase; }
    UFUNCTION(BlueprintPure) int32 GetStop() const { return Motion.FromStop; }
    UFUNCTION(BlueprintPure) int32 GetDestinationStop() const { return Motion.ToStop; }
    UFUNCTION(BlueprintPure) int32 GetDirection() const { return Motion.Direction; }
    UFUNCTION(BlueprintPure) bool IsCallPending(int32 Stop, bool bCabinButton) const;
    UFUNCTION(BlueprintPure) FVector GetStopLocation(int32 Stop) const;
    bool CanRequest(int32 Stop) const;
    bool IsStopLocked(int32 Stop) const;
    const FText& GetStopLabel(int32 Stop) const;
    bool IsInsideCabin(const APawn& Pawn) const;
    bool HasPower() const;
    void Request(int32 Stop, bool bCabinButton);
    FJTSElevatorStateChanged OnStateChanged;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    UPROPERTY(ReplicatedUsing=OnRep_Motion) FJTSElevatorMotion Motion;
    TArray<FVector> StopOffsets;
    TArray<int32> ElevationOrder;
    TArray<TWeakObjectPtr<USceneComponent>> Doors;
    TArray<FVector> ClosedDoorPositions;
    TWeakObjectPtr<class AJTSGameState> BoundState;
    void BindState(class AGameStateBase* NewState);
    UFUNCTION() void RefreshAccess();
    float LegSeconds() const;
    float BoardingRemaining = 0.f;
    void SlideDoor(int32 Index, float Amount);
    UFUNCTION() void OnRep_Motion();
    void UpdatePose();
    double Now() const;
    float DoorOpenness(float Elapsed) const;
    bool IsThresholdOccupied() const;
    void BeginPhase(EJTSElevatorPhase Phase, float InitialOpenness = 0.f);
    void ClearCallsAtCurrentStop();
    void Dispatch();
    void PublishState();
};

/** A world-space landing call or cabin destination button using the ordinary E interaction. */
UCLASS(Blueprintable)
class SPACE_API AJTSPhysicalElevatorButton : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    AJTSPhysicalElevatorButton();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UTextRenderComponent> PanelText;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UTextRenderComponent> CallLight;
    UPROPERTY(EditInstanceOnly, BlueprintReadOnly) TObjectPtr<AJTSPhysicalElevator> Elevator;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0", ClampMax="2")) int32 Stop = 1;
    UPROPERTY(EditAnywhere) bool bCabinButton = false;
    UPROPERTY(EditAnywhere) FText DisplayName;
    UPROPERTY(EditAnywhere) FText ButtonLegend;
    UPROPERTY(EditAnywhere) FText NoPowerPrompt;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override { return DisplayName; }
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void BeginPlay() override;

private:
    void RefreshPanel();
};
