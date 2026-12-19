#pragma once
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "JTSB2StorageRack.generated.h"

UCLASS()
class SPACE_API AJTSB2StorageRack : public AJTSMarsInteractableDevice
{
    GENERATED_BODY()
public:
    AJTSB2StorageRack();
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Rack;
    UPROPERTY(EditInstanceOnly) float Travel = 320;
    UPROPERTY(ReplicatedUsing=MoveRack) bool bExtended = false;
    FVector GetRackExtent() const;
    FVector GetHandleLocation(const FVector& Reference) const;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
protected:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    virtual FVector GetDeviceInteractionPoint() const override;
    UFUNCTION() void MoveRack();
};
