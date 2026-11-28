#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Items/JTSResourceType.h"
#include "space/Interaction/IInteractable.h"
#include "JTSExpeditionKeyPickup.generated.h"
class USphereComponent;
class UStaticMeshComponent;
class UPointLightComponent;
class UMaterialInstanceDynamic;
class USoundBase;

/** Shared expedition progression pickup with optional contact collection and beacon. */
UCLASS(Blueprintable)
class SPACE_API AJTSExpeditionKeyPickup : public AActor, public IInteractable
{
	GENERATED_BODY()
public:
    UPROPERTY(EditDefaultsOnly,Category="Reward") TMap<EJTSResourceType,int32> ResourceReward;
public:
	AJTSExpeditionKeyPickup();
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Important Item") FName ImportantItemId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Important Item") FText DisplayName;
	UPROPERTY(EditDefaultsOnly, Category="Important Item") FText PickupNotice;
	UPROPERTY(EditDefaultsOnly, Category="Important Item") bool bCollectOnContact = false;
	UPROPERTY(EditDefaultsOnly, Category="Beacon", meta=(ClampMin="0")) float BeaconIntensity = 0.f;
	UPROPERTY(EditDefaultsOnly, Category="Beacon") FLinearColor BeaconColor = FLinearColor::Red;
	UPROPERTY(EditDefaultsOnly, Category="Beacon", meta=(ClampMin="0")) int32 BeaconMaterialSlot = 0;
	UPROPERTY(EditDefaultsOnly, Category="Beacon") TObjectPtr<USoundBase> BeaconSound;
	UPROPERTY(EditDefaultsOnly, Category="Beacon", meta=(ClampMin="0")) float BeaconAfterCollectionSeconds = 0.f;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USphereComponent> InteractionVolume;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
	virtual bool CanInteract_Implementation(APawn* Pawn) const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
	FVector GetInteractionAnchorWorldLocation() const { return GetActorLocation() + GetActorUpVector() * 30.f; }
	virtual void Interact_Implementation(APawn* Pawn) override;
protected:
	virtual void BeginPlay() override;
private:
	UFUNCTION() void OnContact(UPrimitiveComponent* Component, AActor* OtherActor, UPrimitiveComponent* OtherComponent,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& Sweep);
	void Collect();
	void PulseBeacon();
	UPROPERTY() TObjectPtr<UPointLightComponent> Beacon;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BeaconMaterial;
	FTimerHandle BeaconTimer;
	bool bCollected = false;
};
