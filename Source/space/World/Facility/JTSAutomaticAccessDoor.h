#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSAutomaticAccessDoor.generated.h"

class UStaticMeshComponent;
class UJTSFacilityConditionComponent;
class UMaterialInterface;

UENUM(BlueprintType)
enum class EJTSAccessReaderState : uint8
{
    Idle,
    Reading,
    Denied
};

/** Server authenticates nearby expedition members; local-space leaves also work on spherical worlds. */
UCLASS(Blueprintable)
class SPACE_API AJTSAutomaticAccessDoor : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSAutomaticAccessDoor();
    // The room replicates the lock, the door replicates the actual leaf positions.
    void SetEncounterLocked(bool bLocked);
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<USceneComponent> SceneRoot;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Frame;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> LeftLeaf;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> RightLeaf;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Reader;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> StatusLight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> ReverseStatusLight;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> ExteriorSeal;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSFacilityConditionComponent> Conditions;

    UPROPERTY(EditAnywhere, Category="Door") FVector DetectionCenter=FVector(0,0,180);
    UPROPERTY(EditAnywhere, Category="Door") FVector ActivationHalfExtents=FVector(320,210,200);
    UPROPERTY(EditAnywhere, Category="Door") FVector SafetyHalfExtents=FVector(130,180,200);
    UPROPERTY(EditAnywhere, Category="Door") FVector LeafTravel=FVector(0,150,0);
    UPROPERTY(EditAnywhere, Category="Door", meta=(ClampMin="0.1")) float SlideSeconds=.8f;
    UPROPERTY(EditAnywhere, Category="Door", meta=(ClampMin="0")) float CloseDelay=1.5f;
    /** A positive duration peels the exterior seal on the first successful swipe. */
    UPROPERTY(EditAnywhere, Category="Door|Seal", meta=(ClampMin="0")) float SealTearSeconds=0.f;
    UPROPERTY(EditAnywhere, Category="Door|Seal") FVector SealTearOffset=FVector(46.f, 20.f, -54.f);
    UPROPERTY(EditAnywhere, Category="Door|Seal") FRotator SealTearRotation=FRotator(-62.f, 12.f, 30.f);
    UPROPERTY(EditAnywhere, Category="Door") FText LockedPrompt;
    UPROPERTY(EditAnywhere, Category="Door") FText DisplayName;
    UPROPERTY(EditAnywhere, Category="Door") FText AuthorizedPrompt;
    /** Each use reverses the leaves. Presence and access readers do not drive this door. */
    UPROPERTY(EditAnywhere, Category="Door") bool bPlayerTogglesDoor=false;
    UPROPERTY(EditAnywhere, Category="Door|Access") bool bRequireManualActivation=false;
    UPROPERTY(EditAnywhere, Category="Door|Access") EJTSItemId RequiredHeldItem=EJTSItemId::None;
    UPROPERTY(EditAnywhere, Category="Door|Access") EJTSItemId RequiredCarriedItem=EJTSItemId::None;
    UPROPERTY(EditAnywhere, Category="Door|Access") FName RequiredCredentialId;
    /** When populated, the list replaces the legacy single credential. Duplicate IDs count once. */
    UPROPERTY(EditAnywhere, Category="Door|Access") TArray<FName> RequiredCredentialIds;
    UPROPERTY(EditAnywhere, Category="Door|Access", meta=(ClampMin="1")) int32 RequiredCredentialCount=1;
    /** The reader faces local +X. Once latched, the safety and presence sensors remain bidirectional. */
    UPROPERTY(EditAnywhere, Category="Door|Access") bool bSingleSidedReader=false;
    /** The interior sensor (local -X) can open a locked door for egress. */
    UPROPERTY(EditAnywhere, Category="Door|Access") bool bAllowLockedEgress=false;
    UPROPERTY(EditAnywhere, Category="Door|Access") FName UnlockedFlag;
    UPROPERTY(EditAnywhere, Category="Door|Access") FText ActivationPrompt;
    UPROPERTY(EditAnywhere, Category="Door|Access") FText MissingDevicePrompt;
    UPROPERTY(EditAnywhere, Category="Door|Access") FText MissingCredentialPrompt;
    UPROPERTY(EditAnywhere, Category="Door|Access") float SwipeSeconds=.9f;
    UPROPERTY(EditAnywhere, Category="Door|Access") TObjectPtr<UMaterialInterface> ReadingMaterial;
    UPROPERTY(EditAnywhere, Category="Door|Access") TObjectPtr<UMaterialInterface> DeniedMaterial;
    UPROPERTY(ReplicatedUsing=OnRep_ReaderState, BlueprintReadOnly, Category="Door|Access") EJTSAccessReaderState ReaderState=EJTSAccessReaderState::Idle;
    UPROPERTY(EditAnywhere, Category="Door") TObjectPtr<UMaterialInterface> LockedMaterial;
    UPROPERTY(EditAnywhere, Category="Door") TObjectPtr<UMaterialInterface> AuthorizedMaterial;
    UPROPERTY(ReplicatedUsing=OnRep_DoorState, BlueprintReadOnly) bool bOpen=false;
    UPROPERTY(ReplicatedUsing=OnRep_DoorState, BlueprintReadOnly) bool bAuthorized=false;

    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn*) const override;
    virtual FText GetInteractionLabel_Implementation() const override { return DisplayName; }
    virtual FVector GetInteractionPromptAnchor_Implementation() const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual float GetInteractionHoldDuration_Implementation(APawn*) const override { return !bPlayerTogglesDoor && bRequireManualActivation && !UsesPhysicalItem()?SwipeSeconds:0; }
    FVector GetInteractionTargetWorldLocation() const;
protected:
    virtual void PostInitializeComponents() override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    void InitializePresentation();
    void AdvanceSlide();
    void UpdateSealPresentation();
    double GetSealClock() const;
    void Refresh();
    bool UsesPhysicalItem() const { return RequiredHeldItem!=EJTSItemId::None || !RequiredCredentialId.IsNone() || !RequiredCredentialIds.IsEmpty(); }
    bool HasHeldCredential(APawn* Pawn) const;
    bool HasRequiredDevice(APawn* Pawn) const;
    bool HasCarriedAccess(const APawn* Pawn) const;
    void CompleteReaderScan();
    void ActivateDoor();
    void ResetReader();
    UFUNCTION() void OnRep_ReaderState();
    UFUNCTION() void OnRep_DoorState();
    // Zero is intact. Negative is restored as torn. Positive is the synchronized tear start.
    UPROPERTY(ReplicatedUsing=OnRep_DoorState) double SealTearStartTime=0.;
    FVector LeftClosed, RightClosed;
    FTransform IntactSealTransform;
    float OpenFraction=0;
    UPROPERTY(EditAnywhere, Category="Door", meta=(ClampMin="0")) float OpeningDelay = 0.f;
    double RequestSince = -1.;
    double LastPresenceTime=0;
    double LastSlideTime=0;
    bool bPresentationReady=false;
    bool bEncounterLocked=false;
    FTimerHandle PresenceTimer;
    FTimerHandle SlideTimer;
    FTimerHandle ReaderTimer;
    FTimerHandle SealTimer;
    TWeakObjectPtr<APawn> ScanningPawn;
    FGuid ScanningItemId;
};
