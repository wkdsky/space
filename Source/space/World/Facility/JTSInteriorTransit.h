#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "JTSInteriorTransit.generated.h"
class UStaticMeshComponent;
class UJTSFacilityConditionComponent;
UCLASS(Blueprintable)
class SPACE_API AJTSInteriorTransit : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSInteriorTransit();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<UJTSFacilityConditionComponent> Conditions;
    UPROPERTY(EditInstanceOnly, BlueprintReadWrite) TObjectPtr<AActor> Destination;
    /** Paired endpoints share this expedition flag. Only the inside endpoint can first open the route. */
    UPROPERTY(EditAnywhere, Category="Transit|Access") FName InsideUnlockFlag;
    UPROPERTY(EditAnywhere, Category="Transit|Access") bool bInsideEndpoint=false;
    UPROPERTY(EditAnywhere, Category="Transit|Access") FName UnlockCoordinate;
    UPROPERTY(EditAnywhere, Category="Presentation") bool bShowRideNotice = true;
    UPROPERTY(EditAnywhere) FText DisplayName;
    UPROPERTY(EditAnywhere, Category="Presentation") FText PromptLabel;
    UPROPERTY(EditAnywhere) FText LockedPrompt;
    UPROPERTY(EditAnywhere, meta=(ClampMin="0")) float TransitSeconds=.3f;
    UPROPERTY(EditAnywhere,meta=(ClampMin="0")) float RideSeconds=0;
    /** Optional level-authored camera path shared by riders without moving their server pawns. */
    UPROPERTY(EditInstanceOnly, Category="Transit|Ride") TObjectPtr<class ACameraActor> RideViewStart;
    UPROPERTY(EditInstanceOnly, Category="Transit|Ride") TObjectPtr<ACameraActor> RideViewEnd;
    UPROPERTY(EditAnywhere, Category="Transit|Ride", meta=(ClampMin="1")) float RideWallRepeatDistance = 1000.f;
    /** Optional fightable cabin, with its own level-authored collision and spawn anchors. */
    UPROPERTY(EditInstanceOnly, Category="Transit|Ride") TObjectPtr<class AJTSInteriorZone> RideRoom;
    UPROPERTY(EditInstanceOnly, Category="Transit|Ride") TObjectPtr<AActor> RideBoardingPoint;
    UPROPERTY(EditAnywhere, Category="Transit|Ride") TArray<TObjectPtr<class UStaticMesh>> RideStrata;
    /** Include the black-out transition in this ride's authored duration. */
    UPROPERTY(EditAnywhere, Category="Transit|Ride") bool bIncludeFadeInRideTime = false;
    /** Lateral berth separation at a shared destination, in centimetres. */
    UPROPERTY(EditAnywhere, Category="Transit|Ride", meta=(ClampMin="0")) float ArrivalSpacing = 0.f;
    UPROPERTY(Replicated) double RideStartedAt = 0;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> RideWalls;
    UPROPERTY(EditInstanceOnly) TObjectPtr<class AJTSPlanetEnemySettlement> RideGuards;
    UPROPERTY(EditAnywhere) TObjectPtr<class USoundBase> RideSound;
    UPROPERTY(ReplicatedUsing=OnRep_Riding, VisibleInstanceOnly, BlueprintReadOnly) bool bRiding=false;
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn*) const override;
    virtual FText GetInteractionLabel_Implementation() const override { return PromptLabel.IsEmpty() ? DisplayName : PromptLabel; }
    virtual void Interact_Implementation(APawn* Pawn) override;
private:
    virtual void EndPlay(const EEndPlayReason::Type R) override;
    UFUNCTION() void OnRep_Riding();
    TMap<TWeakObjectPtr<AActor>,FVector> WallOrigins;
    void CompleteTransit(TWeakObjectPtr<APawn> Pawn);
    TSet<TWeakObjectPtr<APawn>> Pending;
};
