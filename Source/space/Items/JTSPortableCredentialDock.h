#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSPortableCredentialDock.generated.h"

class UStaticMeshComponent;
class UBoxComponent;
class UMaterialInterface;
class AJTSWorldPickupActor;

/** Physical ship-mounted issuer. Only the server can copy earned expedition permits into an item. */
UCLASS(Blueprintable)
class SPACE_API AJTSPortableCredentialDock : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSPortableCredentialDock();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mount;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Device;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Status;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> InteractionBounds;
    UPROPERTY(VisibleAnywhere) TObjectPtr<class UJTSCommunicatorDisplay> Display;
    UFUNCTION(BlueprintPure) FVector GetInteractionTargetWorldLocation() const;
    bool IntersectsAim(const FVector& Start, const FVector& End, double EdgeTolerance) const;
    const FJTSItemInstance& GetDockedItem() const { return DockedItem; }
    void RecordDockedItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant = true);
    void InitializeRackSlot(int32 Index);
    int32 GetRackSlot() const { return RackSlot; }
    bool RecoverInventoryDevice(class UJTSInventoryComponent* Inventory,int32 Slot);
    void SetSocketFocus(bool Focus);
    bool RecoverDroppedDevice(AJTSWorldPickupActor* Pickup);
    UPROPERTY(EditDefaultsOnly) EJTSItemId DeviceItemId = EJTSItemId::PortableCommunicator;
    UPROPERTY(EditDefaultsOnly) TArray<FName> ScannablePermitIds;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UMaterialInterface> EmptyMaterial;
    UPROPERTY(EditDefaultsOnly) TObjectPtr<UMaterialInterface> ReadyMaterial;
    UPROPERTY(ReplicatedUsing=OnRep_Available, BlueprintReadOnly) bool bAvailable = true;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;
    virtual float GetInteractionHoldDuration_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
private:
    friend class FJTSMarsV2CoreMechanics;
    friend class AJTSShipDockActor;
    UPROPERTY(Transient) FJTSItemInstance DockedItem;
    const UStaticMeshComponent* GetTargetMesh() const;
    FTransform GetTargetMeshTransform() const;
    bool MoveDeviceToInventory(class UJTSInventoryComponent* Inventory);
    TArray<FName> EarnedPermits() const;
    void Refresh();

    UFUNCTION() void OnRep_Available();
    int32 RackSlot=INDEX_NONE;
    bool bLocalFocus=false;
    bool bLastOccupied=false;
    bool bInitialized=false;
    float Slide=1.f;
    FVector SeatedPosition=FVector::ZeroVector;
    FVector SeatedScale=FVector::OneVector;
    FVector LampScale=FVector::OneVector;
    virtual void Tick(float Delta) override;
    void UpdateLamp();
    FTimerHandle TrackingTimer;
    void TrackExpeditionDevice();
};
