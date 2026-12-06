#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "JTSVitalsRowWidget.generated.h"

class SJTSVitalsRow;
class UTexture2D;

UCLASS(Config=Game)
class UJTSVitalsRowWidget : public UWidget
{
	GENERATED_BODY()

public:
	void SetVitals(int32 Food, int32 Water, bool bHungry, bool bThirsty, bool bNauseous);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	UPROPERTY(Config) TSoftObjectPtr<UTexture2D> FoodIcon;
	UPROPERTY(Config) TSoftObjectPtr<UTexture2D> WaterIcon;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> FoodTexture;
	UPROPERTY(Transient) TObjectPtr<UTexture2D> WaterTexture;
	TSharedPtr<SJTSVitalsRow> Row;
};
