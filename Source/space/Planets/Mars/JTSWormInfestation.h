#pragma once

#include "GameFramework/Actor.h"
#include "space/Components/JTSWormDeathPose.h"
#include "space/Interaction/IInteractable.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSWormInfestation.generated.h"

class AJTSInteriorZone;
class AJTSPlanetSurfaceCreature;
class UBoxComponent;
class UJTSHealthComponent;
class UStaticMeshComponent;

/** A destructible clinger or egg. An authored hatchling class enables the egg behavior. */
UCLASS(Blueprintable)
class SPACE_API AJTSWormInfestation : public AActor, public IJTSMeleeTarget, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSWormInfestation();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Infestation") TObjectPtr<UStaticMeshComponent> Shell;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Infestation") TObjectPtr<UJTSHealthComponent> Health;
    UPROPERTY(EditInstanceOnly, Category="Infestation") TObjectPtr<AJTSInteriorZone> Room;
    UPROPERTY(EditAnywhere, Category="Infestation") TSubclassOf<AJTSPlanetSurfaceCreature> HatchlingClass;
    UPROPERTY(EditAnywhere, Category="Infestation") TObjectPtr<class UStaticMesh> CrackedShellMesh;
    UPROPERTY(EditAnywhere, Category="Infestation") FVector HatchExitOffset = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, Category="Infestation", meta=(ClampMin="1", ClampMax="6")) int32 HatchlingCount = 1;
    UPROPERTY(EditAnywhere, Category="Infestation", meta=(ClampMin="0")) float HatchRadius = 245.f;
    UPROPERTY(EditAnywhere, Category="Infestation", meta=(ClampMin="1")) float ShellHealth = 22.f;
    UPROPERTY(EditAnywhere, Category="Infestation", meta=(ClampMin="1")) float HatchlingHealth = 24.f;
    UPROPERTY(EditAnywhere, Category="Infestation", meta=(ClampMin=".1")) float HatchlingScale = .37f;
    UPROPERTY(EditAnywhere, Category="Infestation", meta=(ClampMin="0")) float ClingerHitPadding = 18.f;
    UPROPERTY(EditAnywhere, Category="Infestation") FJTSWormDeathPose ClingerDeathPose;
    UPROPERTY(EditAnywhere, Category="Infestation") FName ClingerSpecimenId;

    virtual bool CanReceiveMeleeHit_Implementation(APawn* Pawn) const override;
    virtual void ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type) override;
    virtual FText GetMeleeTargetDisplayName_Implementation() const override;
    virtual FVector GetMeleeTargetAnchorWorldLocation_Implementation() const override;
    bool GetHandScanSample(FJTSItemInstance& OutSample, const UPrimitiveComponent*& OutVisual) const;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;

protected:
    virtual void BeginPlay() override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
    UPROPERTY(VisibleAnywhere, Category="Infestation") TObjectPtr<UBoxComponent> HitBox;
    UPROPERTY(ReplicatedUsing=OnRep_Hatched) bool bHatched = false;
    void CheckProximity();
    void CollapseClinger();
    void EnableClingerCorpseInteraction();
    UFUNCTION() void OnRep_Hatched();
    UFUNCTION() void OnShellBroken(AController* InstigatorController, AActor* Causer);
    FTimerHandle ProximityTimer;
    TWeakObjectPtr<USkeletalMeshComponent> ClingerCorpse;
};
