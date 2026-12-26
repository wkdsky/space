#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "JTSNoctisInteraction.generated.h"

class UJTSNoctisComponent;
class AJTSGameState;

/** The level retains its authored meshes. Only the server creates the matching interaction targets. */
UCLASS()
class AJTSNoctisInteraction : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSNoctisInteraction();
    static void Install(UJTSNoctisComponent* Arena);
    static void RefreshPickups(AJTSGameState* State);
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

protected:
    UPROPERTY() TObjectPtr<class UBoxComponent> TargetBox;

private:
    UFUNCTION() void SizeTarget();
    UPROPERTY(ReplicatedUsing=SizeTarget) FVector Extent = FVector(20);
    UPROPERTY(Replicated) int32 PickupIndex = INDEX_NONE;
    UPROPERTY(Replicated) FName Encounter;
    UPROPERTY(Replicated) bool bValve = false;
};

UCLASS()
class AJTSNoctisChainTarget : public AActor
{
    GENERATED_BODY()
public:
    AJTSNoctisChainTarget();
    virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;
    bool bLeft = false;
};
