#pragma once

#include "CoreMinimal.h"
#include "JTSNoctisProgress.generated.h"

// Expedition-wide sabotage, separate from licenses and from each attempt's locked modifiers.
USTRUCT(BlueprintType)
struct FJTSNoctisProgress
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly) int32 PickedMask = 0;
    UPROPERTY(BlueprintReadOnly) bool bNoctisDrainValveTurned = false;
    UPROPERTY(BlueprintReadOnly) bool bNoctisChainLeftBroken = false;
    UPROPERTY(BlueprintReadOnly) bool bNoctisChainRightBroken = false;
    UPROPERTY(BlueprintReadOnly) bool bNorthSealed = false;
};
