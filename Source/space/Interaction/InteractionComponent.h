// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "TimerManager.h"

#include "InteractionComponent.generated.h"

class AActor;
class APawn;
class AJTSWorldPickupActor;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnInteractionTargetChanged, AActor*, PreviousTarget, AActor*, NewTarget);

/** Finds nearby visible IInteractable actors for its owning pawn and executes the selected target. */
UCLASS(ClassGroup = (Interaction), meta = (BlueprintSpawnableComponent))
class SPACE_API UInteractionComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UInteractionComponent();

	/** Updates the nearest valid interaction target immediately. */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void RefreshInteractable();

	/** Attempts to interact with the selected valid target and reports whether interaction was dispatched. */
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	bool TryInteract();
	bool TrySecondaryInteract();
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void TryConsumeSupply();
	UFUNCTION(BlueprintCallable, Category = "Interaction")
	void CancelInteraction();
	void InterruptAuthoritativeHold();
	UFUNCTION(Client, Reliable) void ClientInterruptHold();
	UFUNCTION(BlueprintPure, Category = "Interaction")
	float GetInteractionHoldProgress() const;

	/** Client intent only; the server independently validates range, line of sight, and target state. */
	UFUNCTION(Server, Reliable)
	void ServerTryInteract(AActor* Target);
	UFUNCTION(Server, Reliable)
	void ServerTrySecondaryInteract(AActor* Target);
	UFUNCTION(Server, Reliable) void ServerUseCredentialSocket(AActor* Target, bool ExpectedOccupied, FGuid ExpectedItem);
	UFUNCTION(Server, Reliable)
	void ServerTryBMUpgrade(AActor* Target, int32 SeenOfferLevel);
	UFUNCTION(Server, Reliable)
	void ServerTryConsumeSupply(AActor* Target);
	UFUNCTION(Server, Reliable)
	void ServerBeginInteractionHold(AActor* Target);
	UFUNCTION(Server, Reliable)
	void ServerCancelInteractionHold();

	/** Returns the target selected by the most recent detection pass. */
	UFUNCTION(BlueprintPure, Category = "Interaction")
	AActor* GetCurrentInteractable() const;
	bool ShouldShowCredentialAimPoint() const { return bLookingAtCredentialRack; }

	/** Returns the prompt supplied by the currently selected target, if it is still valid. */
	UFUNCTION(BlueprintPure, Category = "Interaction")
	FText GetCurrentInteractionPrompt() const;
	void SetDisplayedPromptTarget(AActor* Target) { DisplayedPromptTarget = Target; }

	/**
	 * Tests an explicitly supplied valid interactable against the same range, camera-cone, and
	 * line-of-sight policy used by normal target selection. This supports known proximity
	 * candidates whose collision configuration intentionally does not participate in the scan.
	 */
	UFUNCTION(BlueprintPure, Category = "Interaction")
	bool IsInteractableInView(AActor* Candidate) const;

	/** Broadcast when the selected visible target changes. Useful for interaction prompt UI. */
	UPROPERTY(BlueprintAssignable, Category = "Interaction")
	FOnInteractionTargetChanged OnInteractionTargetChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	AActor* FindBestInteractable(APawn* InteractingPawn);
	bool IsValidInteractable(AActor* Candidate, APawn* InteractingPawn) const;
	bool TryGetInteractionView(APawn* InteractingPawn, FVector& OutViewLocation, FVector& OutViewForward) const;
	bool IsInteractionTargetVisible(
		APawn* InteractingPawn,
		AActor* Candidate,
		const FVector& ViewLocation,
		const FVector& ViewForward,
		float ViewHalfAngleDegrees,
		float& OutViewAlignment,
		float& OutPawnDistanceSquared) const;
	bool HasInteractionLineOfSight(APawn* InteractingPawn, AActor* Candidate, const FVector& ViewLocation, const FVector& TargetLocation) const;
	bool CanServerInteractWith(APawn* InteractingPawn, AActor* Candidate) const;
	FVector GetInteractionTargetWorldLocation(const AActor* Candidate, const FVector& ReferenceLocation = FVector::ZeroVector) const;
	void SetCurrentInteractable(AActor* NewTarget);
	void UpdateServerInteractionHold();
	void ClearServerInteractionHold();
	TWeakObjectPtr<AActor> DisplayedPromptTarget;
	TWeakObjectPtr<AActor> HeldTarget;
	TWeakObjectPtr<AActor> ServerHeldTarget;
	double HoldStartTime = 0;
	double ServerHoldStartTime = 0;
	FTimerHandle ServerHoldTimerHandle;

	/** Radius, in centimeters, used to look for IInteractable actors. */
	UPROPERTY(EditAnywhere, Category = "Interaction", meta = (ClampMin = "0.0", UIMin = "0.0"))
	float InteractionRadius = 360.0f;

	/**
	 * Half-angle of the camera-centred interaction cone. A wide cone keeps third-person interaction
	 * forgiving while still excluding targets the player cannot see behind their view.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Interaction|Targeting", meta = (ClampMin = "1.0", ClampMax = "89.0", UIMin = "15.0", UIMax = "89.0"))
	float InteractionViewHalfAngleDegrees = 55.0f;

	/** Camera ray length used for the highest-priority, directly aimed interaction target. */
	UPROPERTY(EditDefaultsOnly, Category = "Interaction|Targeting", meta = (ClampMin = "1.0", UIMin = "100.0"))
	float InteractionAimTraceDistance = 1200.0f;

	/** Camera alignment differences within this tolerance are resolved by physical proximity. */
	UPROPERTY(EditDefaultsOnly, Category = "Interaction|Targeting", meta = (ClampMin = "0.0", UIMin = "0.0", UIMax = "0.25"))
	float InteractionAlignmentTieTolerance = 0.015f;

	/** Rejects targets hidden behind blocking Visibility geometry after the cheap range/cone tests. */
	UPROPERTY(EditDefaultsOnly, Category = "Interaction|Targeting")
	bool bRequireInteractionLineOfSight = true;

	/** Frequency used to refresh the target without adding per-frame Character logic. */
	UPROPERTY(EditAnywhere, Category = "Interaction", meta = (ClampMin = "0.05", UIMin = "0.05"))
	float DetectionInterval = 0.1f;

	/** The closest valid IInteractable actor found during the latest detection pass. */
	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Interaction", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AActor> CurrentInteractable;
	bool bLookingAtCredentialRack = false;

	FTimerHandle DetectionTimerHandle;
};
