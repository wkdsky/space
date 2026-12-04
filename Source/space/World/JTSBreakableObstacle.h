#pragma once
#include "CoreMinimal.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "JTSBreakableObstacle.generated.h"
class UJTSHealthComponent;
class AJTSInteriorZone;
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FJTSPropBrokenChanged, bool, bBroken);

/** Authored breakable wall or local prop; never edits a celestial mesh. */
UCLASS(Blueprintable)
class SPACE_API AJTSBreakableObstacle : public AJTSFacilityController, public IJTSMeleeTarget
{
    GENERATED_BODY()
public:
    AJTSBreakableObstacle();
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UJTSHealthComponent> Health;
    UPROPERTY(EditAnywhere) bool bRequiresMiningTool=true;
    UPROPERTY(EditAnywhere) TMap<EJTSResourceType,int32> Salvage;
    UPROPERTY(ReplicatedUsing=OnRep_Broken) bool bPropBroken=false;
    /** A camera resets only when the room transitions from empty to occupied. */
    UPROPERTY(EditInstanceOnly) TObjectPtr<AJTSInteriorZone> RefreshOnEntry;
    /** Optional brief CRT-style collapse before the destroyed prop disappears. */
    UPROPERTY(EditAnywhere) float ShutdownSeconds=0;
    UPROPERTY(EditAnywhere) TObjectPtr<class USoundBase> ShutdownSound;
    /** Optional moving mesh to collapse, leaving the fixed root mesh in place. */
    UPROPERTY(EditInstanceOnly, Category="Breakable") TObjectPtr<UStaticMeshComponent> BreakPresentationMesh;
    /** Allow viewers near the prop to receive updates even when its attachment parent is distant. */
    UPROPERTY(EditInstanceOnly, Category="Networking") bool bUseLocalNetworkRelevancy = false;
    UPROPERTY(BlueprintAssignable, Category="Breakable") FJTSPropBrokenChanged OnPropBrokenChanged;
    virtual bool IsNetRelevantFor(const AActor* RealViewer, const AActor* ViewTarget, const FVector& SrcLocation) const override;
    virtual float TakeDamage(float Damage,const FDamageEvent& Event,AController* Controller,AActor* Causer) override;
    virtual bool BlocksAttackInitiation_Implementation(APawn* Pawn) const override;
    virtual bool CanInteract_Implementation(APawn*) const override { return false; }
    virtual bool CanReceiveMeleeHit_Implementation(APawn* Pawn) const override;
    virtual void ReceiveMeleeHit_Implementation(APawn* Pawn,EJTSMeleeAttackType Type) override;
    virtual FText GetMeleeTargetDisplayName_Implementation() const override { return DisplayName; }
    virtual FText GetMeleeTargetPrompt_Implementation(APawn*) const override;
    virtual FVector GetMeleeTargetAnchorWorldLocation_Implementation() const override { return GetActorLocation(); }
protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type R) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
private:
    UFUNCTION() void Broken(AController* Controller,AActor* Causer);
    UFUNCTION() void OnRep_Broken();
    UStaticMeshComponent* GetBreakPresentationMesh() const;
    bool IsRefreshRoomOccupied() const;
    void CheckEntry();
    void AnimateShutdown();
    bool bOccupied=false;
    FVector IntactMeshScale=FVector::OneVector;
    double ShutdownAt=0;
    FTimerHandle EntryTimer,ShutdownTimer;
};
