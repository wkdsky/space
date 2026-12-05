#pragma once

#include "CoreMinimal.h"
#include "Components/Widget.h"
#include "JTSVitalsRowWidget.generated.h"

class SJTSVitalsRow;

UCLASS()
class UJTSVitalsRowWidget : public UWidget
{
	GENERATED_BODY()

public:
	void SetVitals(int32 Food, int32 Water, bool bHungry, bool bThirsty, bool bNauseous);

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void ReleaseSlateResources(bool bReleaseChildren) override;

private:
	TSharedPtr<SJTSVitalsRow> Row;
};
