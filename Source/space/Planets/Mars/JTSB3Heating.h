#pragma once

#include "CoreMinimal.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "JTSB3Heating.generated.h"

class AJTSB3Bridge;
class AJTSIcePoolGrid;
class UMaterialInstanceDynamic;
class USoundBase;

UENUM(BlueprintType)
enum class EJTSB3Module : uint8 { Biology, Terrain, Condenser };

namespace JTSB3Progression
{
    FName Flag(EJTSB3Module Module);
    bool Has(const UWorld* World, EJTSB3Module Module);
    FText Name(EJTSB3Module Module);
}

UCLASS(Blueprintable)
class SPACE_API AJTSB3HeatingValve : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    AJTSB3HeatingValve();
    static constexpr int32 FinalGear = 5;
    static constexpr float SecondsPerGear = 1.f;
    static constexpr float InteractionRange = 220.f;
    UPROPERTY(EditInstanceOnly, Category="Ratchet") TObjectPtr<AJTSB3Bridge> Bridge;
    UPROPERTY(EditAnywhere, Category="Ratchet", meta=(ClampMin="0", ClampMax="3")) int32 ValveIndex = 0;
    UPROPERTY(VisibleAnywhere, Category="Ratchet") TObjectPtr<UStaticMeshComponent> Wheel;
    UPROPERTY(EditAnywhere, Category="Ratchet") TObjectPtr<USoundBase> RatchetSound;
    UPROPERTY(EditAnywhere, Category="Ratchet") TObjectPtr<USoundBase> ReturnSound;
    UPROPERTY(EditAnywhere, Category="Ratchet") FVector DeployedBodyOffset = FVector::ZeroVector;
    UFUNCTION(BlueprintPure, Category="Ratchet") int32 GetGear() const { return Gear; }
    FVector GetMeshLocation() const;
    void RefreshBridgeClearance();
    void ApplyGrantedHeating();

    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual float GetInteractionHoldDuration_Implementation(APawn* Pawn) const override { return SecondsPerGear; }
    virtual bool UsesSharedInteractionProgress_Implementation() const override { return true; }
    virtual float GetSharedInteractionProgress_Implementation() const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;
    virtual void SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld) override;

protected:
    virtual void BeginPlay() override;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void UpdateDevice() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
    UPROPERTY(ReplicatedUsing=OnRep_Ratchet) int32 Gear = 0;
    UPROPERTY(ReplicatedUsing=OnRep_Ratchet) double GearStartedAt = -1.;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> MainLamp;
    UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> Ticks;
    UPROPERTY(Replicated) TObjectPtr<APawn> Operator;
    int32 DisplayedGear = 0;
    double DisplayedStart = -1.;
    UFUNCTION() void OnRep_Ratchet();
    void RefreshPresentation();
    void LatchElapsedGears();
    FName GearFlag(int32 N) const;
};

UCLASS(Blueprintable)
class SPACE_API AJTSB3Condenser : public AJTSMarsTimedDevice
{
    GENERATED_BODY()

public:
    AJTSB3Condenser();
    UPROPERTY(EditInstanceOnly, Category="Condenser") TObjectPtr<AJTSIcePoolGrid> Pool;
    UPROPERTY(EditInstanceOnly, Category="Condenser") int32 Zone = INDEX_NONE;
    UPROPERTY(EditInstanceOnly, Category="Condenser") TObjectPtr<AJTSB3Bridge> BridgeClearance;
    UPROPERTY(VisibleAnywhere, Category="Condenser") TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(EditAnywhere, Category="Condenser|Presentation") TObjectPtr<UStaticMesh> VaporMesh;
    UPROPERTY(EditAnywhere, Category="Condenser|Presentation") TObjectPtr<UMaterialInterface> VaporMaterial;

protected:
    virtual void BeginPlay() override;
    virtual void UpdateDevice() override;

private:
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Lamp;
    UPROPERTY(Transient) TObjectPtr<class UProceduralMeshComponent> Ripple;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RippleLamp;
    UPROPERTY(Transient) TObjectPtr<class UInstancedStaticMeshComponent> Vapor;
    void CreateRipple(UMaterialInterface& Material);
};

UCLASS(Blueprintable)
class SPACE_API AJTSB3ModuleButton : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()

public:
    int32 SeenProduct() const;
    void Press(APawn* Pawn, int32 Seen);
    UPROPERTY(EditAnywhere, Category="Exchange") EJTSB3Module Module = EJTSB3Module::Biology;
    UPROPERTY(EditAnywhere, Category="Exchange", meta=(ClampMin="1")) int32 VermicakeCost = 1;
    UPROPERTY(EditAnywhere, Category="Exchange") FName BiologySpecimen;
    UPROPERTY(EditAnywhere, Category="Exchange") FName BiologyPlanet;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
};
