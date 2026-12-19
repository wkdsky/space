#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSControlTerminal.generated.h"

class UJTSFacilityConditionComponent;
class UJTSReadableDocumentData;
class UJTSInventoryComponent;
class UWidgetComponent;
class ALight;
class AJTSGameState;
class AGameStateBase;

USTRUCT(BlueprintType)
struct FJTSFacilityPlanOutline
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) TArray<FVector2D> Points;
    UPROPERTY(EditAnywhere) FText Label;
    UPROPERTY(EditAnywhere) FVector2D LabelLocation = FVector2D::ZeroVector;
    UPROPERTY(EditAnywhere) int32 SourceIndex = INDEX_NONE;
    UPROPERTY(EditAnywhere) bool bDestination = false;
    UPROPERTY(EditAnywhere) bool bElevatorShaft = false;
};

USTRUCT(BlueprintType)
struct FJTSFacilityPlanRoute
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere) int32 SourceIndex = INDEX_NONE;
    UPROPERTY(EditAnywhere) TArray<FVector2D> Points;
};

UCLASS(Blueprintable)
class SPACE_API AJTSControlTerminal : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSControlTerminal();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> ScreenMesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> LeftScreen;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> RightScreen;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> CradleDeviceMesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> CradleTray;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> StatusLight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> LeftClamp;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> RightClamp;
    UPROPERTY(EditAnywhere, Category="Terminal|Cradle") bool bMechanicalCradle = false;
    UPROPERTY(EditAnywhere, Category="Terminal|Cradle") float ClampTravel = 10.f;
    UPROPERTY(EditAnywhere, Category="Terminal|Cradle") float DeviceLift = 14.f;
    UPROPERTY(EditAnywhere, Category="Terminal|Aggregation") bool bAggregationTerminal = false;
    UPROPERTY(EditAnywhere, Category="Terminal|Aggregation") TArray<FName> AggregationSourceFlags;
    UPROPERTY(EditAnywhere, Category="Terminal|Aggregation") TArray<FText> AggregationSourceLabels;
    UPROPERTY(EditAnywhere, Category="Terminal|Aggregation") FName AggregationGrantFlag;
    UPROPERTY(EditAnywhere, Category="Terminal|Aggregation") TObjectPtr<UMaterialInterface> AggregationOffMaterial;
    // Orthographic projection in centimeters, authored from the facility geometry in the level.
    UPROPERTY(EditInstanceOnly, Category="Terminal|Aggregation") TArray<FJTSFacilityPlanOutline> AggregationPlanOutlines;
    UPROPERTY(EditInstanceOnly, Category="Terminal|Aggregation") TArray<FJTSFacilityPlanRoute> AggregationPlanRoutes;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWidgetComponent> ScreenContent;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWidgetComponent> LeftScreenContent;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UWidgetComponent> RightScreenContent;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSFacilityConditionComponent> Conditions;
    UPROPERTY(EditAnywhere) FName CredentialId;
    UPROPERTY(EditAnywhere) FName RestartingFlag;
    UPROPERTY(EditAnywhere) FName RestartedFlag;
    UPROPERTY(EditAnywhere) FName PreheatedFlag;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0.1")) float ReadSeconds = 30.f;
    UPROPERTY(EditAnywhere) bool bPauseOnDamage = true;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0")) float DamagePauseSeconds = 3.f;
    // Retained so older level and Blueprint instances can clear their serialized reference.
    UPROPERTY(EditAnywhere) TObjectPtr<UJTSReadableDocumentData> SupervisorLog;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> IdleMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> ReadingMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> ReadyMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> PreheatedMaterial;
    UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> PausedMaterial;
    UPROPERTY(EditAnywhere) FText TrackingLabel;
    UPROPERTY(EditAnywhere, Category="Terminal|Access") bool bContactlessActivation = false;
    UPROPERTY(EditInstanceOnly, Category="Terminal|Power") TArray<TObjectPtr<ALight>> OnlineLights;

    UPROPERTY(EditAnywhere, Category="Terminal|Power") FText ExternalPowerRequiredPrompt;
    UPROPERTY(EditInstanceOnly, Category="Terminal|Access") FName PendingPrerequisiteFlag;
    UPROPERTY(EditInstanceOnly, Category="Terminal|Access") FText PendingPrerequisitePrompt;
    UPROPERTY(EditInstanceOnly, Category="Terminal|Power") bool bRequiresMediumBMBattery = false;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly) void SetExternalSpeedMultiplier(float Multiplier);
    void SetExternalOperatingUnits(int32 RunningUnits);
    int32 GetExternalOperatingUnits() const { return ExternalOperatingUnits; }
    float GetExternalSpeedMultiplier() const { return Speed; }
    UFUNCTION(BlueprintPure) const FJTSItemInstance& GetDockedItem() const { return DockedItem; }
    bool IsSlotLocked() const { return !bAggregationTerminal && !DockedItem.IsEmpty() && !bRestarted && !bReleasedOffline; }
    UFUNCTION(BlueprintPure) bool IsActivating() const { return !bAggregationTerminal && (bContactlessActivation ? bContactlessRead : IsSlotLocked()); }
    UFUNCTION(BlueprintPure) bool IsOnline() const { return bAggregationTerminal ? IsAggregationAuthorized() : bRestarted; }
    float GetReadDuration() const;
    bool RevokeDockedItem(EJTSItemId ItemId);
    void RecordDockedItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant = true);
    void ApplyGrantedCompletion();
    UPROPERTY(ReplicatedUsing=RefreshScreenContent, BlueprintReadOnly) float ElapsedSeconds = 0.f;

    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteSecondaryInteraction(APawn* Pawn) const override;
    virtual void ExecuteSecondaryInteraction(APawn* Pawn) override;
    UFUNCTION(BlueprintPure, Category="Terminal|Aggregation") bool IsAggregationScreenOn() const;
    bool HasAggregationOverlay() const;
    FVector GetCommunicatorDockLocation() const;
    UFUNCTION(BlueprintPure, Category="Terminal|Aggregation") bool IsAggregationAuthorized() const;
    UFUNCTION(BlueprintPure, Category="Terminal|Aggregation") bool HasAggregationSource(int32 Index) const;
    UFUNCTION(BlueprintPure, Category="Terminal|Aggregation") int32 GetAggregationSourceCount() const;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;
    virtual float GetInteractionHoldDuration_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    UPROPERTY(ReplicatedUsing=RefreshVisuals) FJTSItemInstance DockedItem;
    UPROPERTY(ReplicatedUsing=RefreshVisuals) bool bRestarted = false;
    /** A revoked terminal must still release the device that finished reading. */
    UPROPERTY(ReplicatedUsing=RefreshVisuals) bool bReleasedOffline = false;
    UPROPERTY(ReplicatedUsing=RefreshVisuals) bool bPreheated = false;
    UPROPERTY(ReplicatedUsing=RefreshVisuals) bool bReadPaused = false;
    UPROPERTY(ReplicatedUsing=RefreshVisuals) bool bContactlessRead = false;
    UFUNCTION() void RefreshVisuals();
    UFUNCTION() void RefreshScreenContent();
    UFUNCTION() void OnAggregationProgressionChanged();
    void BindGameState(AGameStateBase* NewState);
    void SaveAggregationDock();
    bool IsAggregationReady() const;
    bool IsCradleSeated() const;
    bool CanRetrieve(const UJTSInventoryComponent& Inventory) const;
    void InitializeScreen();
    void InitializeAggregationScreens();
    void UpdateCradlePresentation();
    double GetCradleAge() const;
    int32 FindInsertionSlot(const UJTSInventoryComponent& Inventory) const;
    bool HasStatusScreens() const { return bAggregationTerminal || bContactlessActivation || bMechanicalCradle; }
    TWeakObjectPtr<AJTSGameState> BoundGameState;
    FTimerHandle AggregationRefreshTimer;
    UPROPERTY(ReplicatedUsing=RefreshVisuals) double CradleTransitionTime = 0.;
    FTimerHandle CradlePresentationTimer;
    FVector LeftClampOpen, RightClampOpen, DeviceSeated, TraySeated;
    void StartRead();
    void CancelContactlessRead();
    void RefreshPause();
    bool HasRequiredReadPower() const;
    bool CanPreheat(const class UJTSInventoryComponent* Inventory) const;
    void AdvanceRead();
    void FinishRead();
    FTimerHandle ReadTimer;
    double LastUpdate = 0;
    double PausedUntil = 0;
    TWeakObjectPtr<UJTSInventoryComponent> ReadingInventory;
    FGuid ReadingItemId;
    UPROPERTY(Replicated) int32 ExternalOperatingUnits = INDEX_NONE;
    UPROPERTY(Replicated) float Speed = 1.f;
};
