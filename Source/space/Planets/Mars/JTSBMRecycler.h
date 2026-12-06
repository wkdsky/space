#pragma once

#include "CoreMinimal.h"
#include "space/Core/JTSBMRecyclerState.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "JTSBMRecycler.generated.h"

class UWidgetComponent;
class AJTSWorldPickupActor;

/** Server-owned corpse intake, decomposition queue and physical supply outlets. */
UCLASS(Blueprintable)
class SPACE_API AJTSBMRecycler : public AJTSMarsInteractableDevice
{
	GENERATED_BODY()

public:
	AJTSBMRecycler();
	virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
	virtual void Interact_Implementation(APawn* Pawn) override;
	virtual FText GetInteractionLabel_Implementation() const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
	virtual FVector GetInteractionPromptAnchor_Implementation() const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Recycler") TObjectPtr<UWidgetComponent> Screen;
	UPROPERTY(EditInstanceOnly, Category="Recycler") FName SaveId;
	UPROPERTY(EditAnywhere, Category="Recycler", meta=(ClampMin="0.1")) float JuvenileSeconds = 6.f;
	UPROPERTY(EditAnywhere, Category="Recycler", meta=(ClampMin="0.1")) float AdultSeconds = 10.f;

	const FJTSBMRecyclerState& GetState() const { return State; }
	float GetProgress() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(EEndPlayReason::Type Reason) override;
	virtual void UpdateDevice() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
	float GetProcessSeconds() const;
	void ProcessIntake();
	void RefillOutlet(const AActor* Outlet, EJTSItemId Id, int32 Count, TWeakObjectPtr<AJTSWorldPickupActor>& Pickup);
	void HandleSupplyCollected(AJTSWorldPickupActor* Pickup);
	void RefreshScreen();
	void PersistState();

	UPROPERTY(Replicated) FJTSBMRecyclerState State;
	UPROPERTY(Replicated) double ProcessEndsAt = 0.;
	TWeakObjectPtr<AActor> FoodOutlet;
	TWeakObjectPtr<AActor> WaterOutlet;
	TWeakObjectPtr<AJTSWorldPickupActor> FoodPickup;
	TWeakObjectPtr<AJTSWorldPickupActor> WaterPickup;
	FTimerHandle ScreenTimer;
};
