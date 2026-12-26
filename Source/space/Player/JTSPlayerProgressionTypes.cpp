// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Player/JTSPlayerProgressionTypes.h"

namespace
{
	// Each rank costs one point. Health is flat, combat defense is a fraction.
	constexpr int32 InventorySlotsPerRank = 2;
	constexpr float RunSpeedPerRank = 20.0f;
	constexpr float StaminaPerRank = 20.0f;
	constexpr float HealthPerRank = 2.0f;
	constexpr float DefensePerRank = 0.06f;
	constexpr int32 CriticalChancePerRank = 5;

	int32 ClampRank(const int32 Rank)
	{
		return FMath::Clamp(Rank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	}
}

int32 FJTSPlayerProgressionRules::GetExperienceRequiredForNextLevel(const int32 CurrentLevel)
{
	if (CurrentLevel >= MaximumLevel) return 0;
	return 120 * (FMath::Max(1, CurrentLevel) + 1);
}

float FJTSPlayerProgressionRules::GetLevelHealthBonus(const int32 Level)
{
	return Level <= 1 ? 0.f : 4.f + 2.f * (FMath::Min(Level, 7) - 2);
}

float FJTSPlayerProgressionRules::GetAttackBonus(const int32 Level)
{
	return .04f * (FMath::Clamp(Level, 1, 7) - 1);
}

int32 FJTSPlayerProgressionRules::GetInventorySlotBonus(const int32 AbilityRank)
{
	return InventorySlotsPerRank * ClampRank(AbilityRank);
}

int32 FJTSPlayerProgressionRules::GetSupplyCarryLimit(const int32 AbilityRank)
{
	constexpr int32 Limits[] = {10, 20, 35, 50, 75, ItemStackLimit};
	static_assert(UE_ARRAY_COUNT(Limits) == MaximumAbilityRank + 1);
	return Limits[ClampRank(AbilityRank)];
}

float FJTSPlayerProgressionRules::GetRunSpeedBonus(const int32 AbilityRank)
{
	return RunSpeedPerRank * ClampRank(AbilityRank);
}

float FJTSPlayerProgressionRules::GetMaxStamina(const int32 AbilityRank)
{
	return 100.0f + StaminaPerRank * ClampRank(AbilityRank);
}

int32 FJTSPlayerProgressionRules::GetCriticalChancePercent(const int32 AbilityRank)
{
	return CriticalChancePerRank * ClampRank(AbilityRank);
}

float FJTSPlayerProgressionRules::GetHealthBonus(const int32 AbilityRank)
{
	return HealthPerRank * ClampRank(AbilityRank);
}

float FJTSPlayerProgressionRules::GetDefense(const int32 AbilityRank)
{
	return DefensePerRank * ClampRank(AbilityRank);
}
