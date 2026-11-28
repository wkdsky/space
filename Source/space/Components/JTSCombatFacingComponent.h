#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSCombatFacingComponent.generated.h"

/** One facing policy for free movement, committed melee swings and camera-directed fire. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSCombatFacingComponent : public UActorComponent
{
	GENERATED_BODY()
public:
	UJTSCombatFacingComponent();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
	bool UsesViewFacing() const;
	bool GetDesiredFacing(FVector& Forward) const;
	/** Called before gameplay traces, and before their presentation, on authority and owner. */
	void PrepareAttack();
	void PredictMeleeSwing(float Duration);
	void BeginMeleeSwing(const FVector& Forward);
	void ConfirmMeleeSwing(const FVector& Forward, bool bContinuing);
	void ReleaseMeleeSwing();
	void HoldPresentationFacing();
	bool GetPresentationFacing(FVector& Forward) const;
	FVector GetSwingForward() const;
private:
	bool CanFaceForCombat() const;
	bool GetViewForward(FVector& Forward, bool bAlignToCrosshair) const;
	bool HasPredictedSwing() const;
	UPROPERTY(Replicated) FVector_NetQuantizeNormal SwingForward = FVector::ForwardVector;
	double PredictedSwingUntil = -1.0;
	FVector PredictedSwingForward = FVector::ZeroVector;
	double PresentationFacingUntil = -1.0;
	FVector PresentationForward = FVector::ZeroVector;
};
