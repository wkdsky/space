#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "JTSVibrationLure.generated.h"

UCLASS(Blueprintable)
class SPACE_API AJTSVibrationLure : public AActor, public IInteractable
{
    GENERATED_BODY()
public:
    AJTSVibrationLure();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) TObjectPtr<class UStaticMeshComponent> Mesh;
    UPROPERTY(EditInstanceOnly) TObjectPtr<class AJTSNestBossEncounter> Encounter;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn*) const override { return FText::GetEmpty(); }
    virtual void Interact_Implementation(APawn* Pawn) override;
private:
    double NextPulse = 0;
};
