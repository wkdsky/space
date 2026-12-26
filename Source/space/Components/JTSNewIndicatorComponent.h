#pragma once
#include "CoreMinimal.h"
#include "Components/WidgetComponent.h"
#include "JTSNewIndicatorComponent.generated.h"

// One key per expedition / facility / feature. No replicated read bit.
UCLASS(ClassGroup=(JTS), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSNewIndicatorComponent : public UWidgetComponent
{
    GENERATED_BODY()
public:
    UJTSNewIndicatorComponent(const FObjectInitializer& Initializer);
    void SetUpdate(const FString& Key, bool Active, bool ModeUpgrade);
    void MarkRead();
private:
    FTimerHandle ReaderRetry;
    FString UpdateKey;
    TWeakObjectPtr<class AJTSPlayerController> Reader;
    void HandleRead(const FString& Key);
};
