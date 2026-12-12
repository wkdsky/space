#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "JTSWorldScreen.generated.h"

class UMaterialInterface;
class UTextRenderComponent;
class UWidgetComponent;

UCLASS(Config=Game, DefaultConfig)
class UJTSWorldScreenSettings : public UObject
{
    GENERATED_BODY()

public:
    UPROPERTY(Config) TSoftObjectPtr<UMaterialInterface> WidgetMaterial;
    UPROPERTY(Config) TSoftObjectPtr<UMaterialInterface> TextMaterial;
};

namespace JTSWorldScreen
{
    void Apply(UWidgetComponent& Screen, UMaterialInterface* Override = nullptr);
    void Apply(UTextRenderComponent& Screen);
}
