// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Items/JTSItemDefinition.h"

bool UJTSItemDefinition::HasCapability(EJTSItemCapability Capability) const
{
	if (Capability == EJTSItemCapability::StackableResource
		&& (ItemId == EJTSItemId::CombinerCoreModule || ItemId == EJTSItemId::EcoProbeSpade)) return false;
	return Capability != EJTSItemCapability::None
		&& (CapabilityMask & static_cast<int32>(Capability)) == static_cast<int32>(Capability);
}

bool UJTSItemDefinition::IsStackable() const
{
	if (ItemId == EJTSItemId::CombinerCoreModule || ItemId == EJTSItemId::EcoProbeSpade) return false;
	// Stellar copies stack by compatible instance state; ordinary equipment remains unique.
	return ItemId == EJTSItemId::StellarText || ItemId == EJTSItemId::StellarWeapon
		|| PrimaryCategory == EJTSItemCategory::Resources
		|| HasCapability(EJTSItemCapability::StackableResource);
}

bool UJTSItemDefinition::IsHoldable() const
{
	return HasCapability(EJTSItemCapability::Holdable);
}

bool UJTSItemDefinition::IsRangedWeapon() const
{
	return HasCapability(EJTSItemCapability::RangedWeapon);
}

bool UJTSItemDefinition::IsShopPurchasable() const
{
	return HasCapability(EJTSItemCapability::ShopPurchasable);
}

bool UJTSItemDefinition::MatchesShopCategory(EJTSShopCategory Category) const
{
	return Category == EJTSShopCategory::All || ShopCategories.Contains(Category);
}
