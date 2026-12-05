#pragma once

#include "space/Items/JTSItemTypes.h"

struct FJTSBiologicalYield
{
	int32 Food;
	int32 Water;

	static constexpr float SatietyPerFood = 35.f;
	static constexpr float HydrationPerWater = 40.f;

	static FJTSBiologicalYield ForCorpse(EJTSCreatureLifeStage Stage)
	{
		return Stage == EJTSCreatureLifeStage::Juvenile ? FJTSBiologicalYield{1, 2} : FJTSBiologicalYield{3, 1};
	}
};
