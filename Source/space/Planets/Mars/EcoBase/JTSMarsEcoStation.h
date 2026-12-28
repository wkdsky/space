#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "JTSMarsEcoTypes.h"
#include "JTSMarsEcoStation.generated.h"

class AJTSMarsMixConsole;
class USplineComponent;
class UStaticMeshComponent;
class UCameraComponent;
class UBoxComponent;

// One small, independently targetable interaction point. Pilot lamps are display-only.
UCLASS()
class SPACE_API AJTSMarsEcoStation : public AActor, public IInteractable
{
	GENERATED_BODY()
public:
	AJTSMarsEcoStation();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UBoxComponent> InteractionZone;
	UPROPERTY(EditAnywhere) EJTSItemId Supply = EJTSItemId::None;
	UPROPERTY(EditAnywhere) FText DeviceMessage;
	virtual void BeginPlay() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	UPROPERTY(EditInstanceOnly, ReplicatedUsing=BindHub, BlueprintReadOnly) TObjectPtr<AJTSMarsMixConsole> Hub;
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly) EJTSEcoPort Kind = EJTSEcoPort::Cable;
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly) int32 Index = 0;
	UPROPERTY(EditAnywhere, Replicated, BlueprintReadOnly) int32 RockIndex = 0;
	UPROPERTY(EditAnywhere, BlueprintReadOnly) FText Prompt;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Body;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TArray<TObjectPtr<UStaticMeshComponent>> Handles;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UCameraComponent> Closeup;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USplineComponent> Cable;
	UPROPERTY(EditInstanceOnly, Category="Cable") TArray<float> BreaksCm;
	FVector InteractionPoint(APawn* Pawn) const;
	int32 Sample(APawn* Pawn, float& Period) const;
	UFUNCTION(NetMulticast,Reliable) void MulticastSpade(APawn* Pawn, FVector Target);
	UPROPERTY(EditAnywhere, Category="Eco") float RangeCm = 300;
	UPROPERTY(EditAnywhere, Category="Eco") bool bRelayRails = false;
	UFUNCTION(BlueprintImplementableEvent) void UsePoweredDevice(APawn* Pawn);
	UFUNCTION(BlueprintImplementableEvent) void ShowSelection(int32 Handle, int32 View, bool InTolerance);
	UFUNCTION(BlueprintImplementableEvent) void UpdatePresentation();
	UFUNCTION() void Refresh();
	UFUNCTION() void BindHub();
	virtual bool CanInteract_Implementation(APawn* Pawn) const override;
	virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
	virtual void Interact_Implementation(APawn* Pawn) override;
	virtual void SetInteractionHeld_Implementation(APawn* Pawn, bool Held) override;
	virtual float GetInteractionHoldDuration_Implementation(APawn* Pawn) const override;
	bool InReach(APawn* Pawn) const;
	bool AtBreak(APawn* Pawn, float& Period) const;
	int32 Revision() const;
	static float ProbePeriod(float DeltaCm);
	void Pose(FJTSMixValues Values);
private:
	FVector Home[4]{};
	FRotator Neutral[4];
	FTimerHandle ProbeTimer;
	UPROPERTY(EditAnywhere,Category="Eco") TObjectPtr<class USoundBase> ShovelSound;
	UPROPERTY(EditAnywhere,Category="Eco") TObjectPtr<UStaticMesh> ShovelMesh;
	void Scan();
	TMap<TWeakObjectPtr<APawn>, double> NextBeep;
};
