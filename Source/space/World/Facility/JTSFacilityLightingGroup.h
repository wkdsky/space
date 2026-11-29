#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "JTSFacilityLightingGroup.generated.h"

class AGameStateBase;
class AJTSGameState;
class ALight;
class UJTSFacilityConditionComponent;

/** Applies replicated facility conditions to a set of map-authored lights. */
UCLASS()
class SPACE_API AJTSFacilityLightingGroup : public AActor
{
    GENERATED_BODY()

public:
    AJTSFacilityLightingGroup();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Lighting")
    TObjectPtr<UJTSFacilityConditionComponent> Conditions;

    UPROPERTY(EditInstanceOnly, Category="Lighting")
    TArray<TObjectPtr<ALight>> Lights;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;

private:
    void BindGameState(AGameStateBase* NewState);
    UFUNCTION() void RefreshLights();

    TWeakObjectPtr<AJTSGameState> GameState;
};
