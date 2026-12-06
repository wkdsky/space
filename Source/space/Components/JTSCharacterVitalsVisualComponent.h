#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSCharacterVitalsVisualComponent.generated.h"

class UMaterialInstanceDynamic;

UCLASS(ClassGroup = (Player))
class SPACE_API UJTSCharacterVitalsVisualComponent : public UActorComponent
{
	GENERATED_BODY()

public:

	void RefreshAttachment();
	void RefreshVisibility();

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void ApplyFill(float Satiety, float Hydration);
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> RigBars;
};
