#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSFacilityHazard.generated.h"
class AJTSCharacter;
class ALocalFogVolume;
class UBoxComponent;
class UStaticMeshComponent;
class UJTSFacilityConditionComponent;
UENUM(BlueprintType)
enum class EJTSFacilityHazardKind : uint8 { SporeFog, IceLoad, DustSweep, Slag, FallingIce };
// Purpose: Evaluate facility hazards such as low-lying spore fog.
// Responsibility: Apply server damage and replicate the fog clearance.
// Dependency: Facility progression, character collision and health.
UCLASS(Blueprintable)
class SPACE_API AJTSFacilityHazard : public AActor
{
    GENERATED_BODY()
public:
    AJTSFacilityHazard();
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UBoxComponent> Bounds;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UJTSFacilityConditionComponent> Conditions;
    UPROPERTY(EditAnywhere) EJTSFacilityHazardKind Kind=EJTSFacilityHazardKind::SporeFog;
    UPROPERTY(EditAnywhere) float DamagePerSecond=1.f;
    /** Height of the visible fog surface above the bottom of Bounds, in centimetres. */
    UPROPERTY(EditAnywhere, meta=(ClampMin="0")) float MaxFogTopHeightCm=195.f;
    /** Zero retains instantaneous clearing. Direction is along local X, or zero for opposing jets. */
    UPROPERTY(EditAnywhere, Category="Spore Fog", meta=(ClampMin="0")) float VentSeconds = 0.f;
    UPROPERTY(EditAnywhere, Category="Spore Fog", meta=(ClampMin="-1",ClampMax="1")) int32 VentDirection = 0;
    UPROPERTY(EditAnywhere, Category="Spore Fog") TObjectPtr<class UMaterialInterface> ImmersedView;
    UPROPERTY(ReplicatedUsing=OnRep_FogCleared, BlueprintReadOnly) bool bFogCleared=false;
    static FVector GetSporeSampleLocation(const AJTSCharacter& Character);
    bool ContainsSporeFog(const FVector& Point) const;
    UPROPERTY(EditAnywhere) int32 MaximumOccupants=2;
    UPROPERTY(EditAnywhere) float WarningSeconds=1.25f;
    /** Erupting pockets warn and recover. Continuous slag retains contact damage. */
    UPROPERTY(EditAnywhere, Category="Slag") bool bEruptingSlag=false;
    UPROPERTY(EditAnywhere) float RecoverySeconds=12;
    UPROPERTY(EditAnywhere) FName CompletedFlag;
    UPROPERTY(EditAnywhere, Category="Spore Fog") FName FogClearPowerFlag;
    UPROPERTY(EditInstanceOnly, Category="Spore Fog") TArray<TObjectPtr<ALocalFogVolume>> SporeFogVolumes;
    UPROPERTY(EditAnywhere) TArray<FName> SweepFlags;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> AffectedFloors;
    UPROPERTY(EditAnywhere) TObjectPtr<class USoundBase> WarningSound;
    UPROPERTY(EditAnywhere) TObjectPtr<class USoundBase> TriggerSound;
    UPROPERTY(ReplicatedUsing=OnRep_Triggered,BlueprintReadOnly) bool bTriggered=false;
    UPROPERTY(ReplicatedUsing=OnRep_Warning,BlueprintReadOnly) bool bWarning=false;
    /** Creature/environment events use the same warning and recovery cycle as occupancy. */
    void Arm();
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type R) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    bool ShouldClearSporeFog() const;
    void Update();
    UFUNCTION() void OnRep_FogCleared();
    UFUNCTION() void OnRep_Triggered();
    UFUNCTION() void OnRep_Warning();
    FTimerHandle UpdateTimer;
    UPROPERTY(ReplicatedUsing=OnRep_FogCleared) double VentStartedAt = -1.;
    double VentClock() const;
    TMap<TWeakObjectPtr<AJTSCharacter>, double> NextSporeNotice;
    double TriggerAt=0,ResetAt=0;
    bool bForcedTrigger=false;
    bool bSporePresentationInitialized = false;
    bool bShowSporeMesh = false;
};
