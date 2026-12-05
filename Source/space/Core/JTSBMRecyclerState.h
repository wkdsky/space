#pragma once

#include "CoreMinimal.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSBMRecyclerState.generated.h"

USTRUCT()
struct FJTSBMCorpseBatch
{
	GENERATED_BODY()

	UPROPERTY() FName Species;
	UPROPERTY() EJTSCreatureLifeStage LifeStage = EJTSCreatureLifeStage::Adult;
	UPROPERTY() int32 Count = 0;

	bool IsSameKind(const FJTSBMCorpseBatch& Other) const
	{
		return Species == Other.Species && LifeStage == Other.LifeStage;
	}
};

USTRUCT()
struct FJTSBMRecyclerState
{
	GENERATED_BODY()

	UPROPERTY() TArray<FJTSBMCorpseBatch> Queue;
	UPROPERTY() int32 Food = 0;
	UPROPERTY() int32 Water = 0;
};
