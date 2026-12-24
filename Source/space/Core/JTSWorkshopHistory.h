#pragma once
#include "space/Core/JTSWorkshop.h"

// Operator-local layout history. Another operator's edit invalidates this stack.
struct FJTSWorkshopHistory
{
    TArray<FJTSWorkshop> Steps;
    int Revision=-1;
    FString Apply(FJTSWorkshop& Live,const FShopOrder& Order);
    TArray<int32> Loss(const FJTSWorkshop& Live) const;
    FString Undo(FJTSWorkshop& Live,int Expected,const TArray<int32>& Consent);
};
