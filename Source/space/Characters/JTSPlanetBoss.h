#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Components/JTSBossCombatComponent.h"
#include "space/Systems/JTSReplicatedMotionBuffer.h"
#include "JTSPlanetBoss.generated.h"

class UJTSHealthComponent;
class UJTSPlanetSurfaceSteeringComponent;
class USkeletalMeshComponent;
class USceneComponent;
class UBoxComponent;
class UJTSBossHealthWidget;
class UJTSBossPhaseComponent;
class UJTSBossDeathPresentationComponent;
class UJTSBossEmergenceFeedbackComponent;

USTRUCT(BlueprintType)
struct FJTSBossHitZone
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) FName Bone;
	/** Mesh reference-pose coordinates in centimetres. */
	UPROPERTY(EditAnywhere) FVector Center = FVector::ZeroVector;
	UPROPERTY(EditAnywhere) FVector HalfExtent = FVector(50);
	UPROPERTY(EditAnywhere) float DamageMultiplier = 1;
	UPROPERTY(EditAnywhere) bool bBlocksMovement = false;
	/** Keep weapon traces active without pushing pawns ahead of a moving strike. */
	UPROPERTY(EditAnywhere, meta=(EditCondition="bBlocksMovement")) TArray<EJTSBossAction> NonBlockingActions;
};

/** Asset-independent surface boss presentation and damage receiver. */
UCLASS(Blueprintable)
class SPACE_API AJTSPlanetBoss : public AActor, public IJTSMeleeTarget, public IInteractable
{
	GENERATED_BODY()
public:
	AJTSPlanetBoss();
	void InitializeOnPlanet(AJTSPlanetAnchor* Planet, AJTSInteriorZone* ArenaZone = nullptr, bool bStartDormant = false);
	void RefreshPartyHealth();
	void ResetEncounter();
	bool ShouldShowHealthBar(const APawn* LocalPawn) const;
	void RefreshAction();
	virtual void Tick(float DeltaSeconds) override;
	virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* EventInstigator, AActor* Causer) override;
	virtual bool CanReceiveMeleeHit_Implementation(APawn* Pawn) const override;
	virtual void ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type) override;
	virtual FText GetMeleeTargetDisplayName_Implementation() const override;
	virtual bool CanInteract_Implementation(APawn* Pawn) const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
	virtual void Interact_Implementation(APawn* Pawn) override;
	virtual float GetInteractionHoldDuration_Implementation(APawn*) const override;
	virtual void SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual FText GetMeleeTargetPrompt_Implementation(APawn* Pawn) const override;
	virtual FVector GetMeleeTargetAnchorWorldLocation_Implementation() const override;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USkeletalMeshComponent> Mesh;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSHealthComponent> Health;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSBossCombatComponent> Combat;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSPlanetSurfaceSteeringComponent> Steering;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Boss") FText DisplayName;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Analysis") FName SpecimenId;
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Analysis") float CorpseRetentionSeconds = 1800;
	UPROPERTY(Replicated) bool bKeepIntactCorpse=false;
	UPROPERTY(EditDefaultsOnly, Category="Boss") float HudRange = 8000;
	UPROPERTY(EditDefaultsOnly, Category="Boss") float ExtraPlayerHealth = 180;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Damage") TArray<FJTSBossHitZone> HitZones;
	UPROPERTY(EditDefaultsOnly, Category="Boss|Animation") TMap<EJTSBossAction, TObjectPtr<UAnimSequence>> Animations;
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void OnRep_ReplicatedMovement() override;
private:
	// Keep native templates reachable when serializing per-boss Blueprint defaults.
	UPROPERTY(VisibleAnywhere, Category="Boss") TObjectPtr<UJTSBossDeathPresentationComponent> DeathPresentation;
	UPROPERTY(VisibleAnywhere, Category="Boss") TObjectPtr<UJTSBossEmergenceFeedbackComponent> EmergenceFeedback;
	UPROPERTY(VisibleAnywhere, Category="Boss") TObjectPtr<UJTSBossPhaseComponent> PhaseComponent;
	void SeparateCorpse();
	UFUNCTION() void OnRep_CorpseSeparated();
	UPROPERTY(ReplicatedUsing=OnRep_CorpseSeparated) bool bCorpseSeparated=false;
	FTimerHandle CorpseSeparationTimer;
	UFUNCTION() void OnDied(AController* InstigatorController, AActor* Causer);
	UFUNCTION() void OnDamaged(float Current, float Maximum, float Damage, AActor* Causer);
	UPROPERTY() TArray<TObjectPtr<UBoxComponent>> DamageBodies;
	UPROPERTY() TArray<TObjectPtr<UJTSBossHealthWidget>> HudWidgets;
	float BaseHealth = 0;
	TOptional<FVector> ScriptedImpact;
	FJTSReplicatedMotionBuffer MotionBuffer;
};
