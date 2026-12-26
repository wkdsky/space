// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Player/JTSPlayerState.h"

#include "GameFramework/OnlineReplStructs.h"
#include "Net/UnrealNetwork.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSStellarLoadoutComponent.h"
#include "space/Items/JTSStellarLootTable.h"
#include "space/Items/JTSStellarProgression.h"
#include "space/Items/JTSWeaponProgression.h"

bool AJTSPlayerState::NormalizeDisplayName(const FString& Value,FString& Normalized)
{
	Normalized=Value.TrimStartAndEnd();
	if (Normalized.IsEmpty() || Normalized.Len()>20) return false;
	for (const TCHAR C:Value) if (FChar::IsControl(C)) return false;
	return true;
}

namespace
{
	FJTSItemInstance MakeLockerCarriedItem(const FJTSShipLockerSlot& Slot,
		const UJTSStellarLootTable* LootTable)
	{
		if (!Slot.StandardItem.IsEmpty()) return Slot.StandardItem;
		if (Slot.StellarItemId.IsNone() || !IsValid(LootTable)) return FJTSItemInstance();
		FJTSItemInstance Carried = Slot.StellarCoreId.IsNone()
			? LootTable->MakeTextItem(Slot.StellarItemId)
			: LootTable->MakeWeaponItem(Slot.StellarCoreId, Slot.StellarItemId);
		Carried.StackCount = Slot.StellarStackCount;
		Carried.StellarCoreLevel = Slot.StellarCoreLevel;
		Carried.InstanceId = Slot.StellarInstanceId.IsValid() ? Slot.StellarInstanceId : Slot.SlotToken;
		Carried.StellarAttachmentInstanceId = Slot.StellarAttachmentInstanceId;
		Carried.StellarPoints = Slot.StellarPoints;
		return Carried;
	}

	void AssignItemToLockerSlot(FJTSShipLockerSlot& Slot, const FJTSItemInstance& Item)
	{
		const bool bStellar = Item.ItemId == EJTSItemId::StellarText
			|| Item.ItemId == EJTSItemId::StellarWeapon;
		Slot.StandardItem = bStellar ? FJTSItemInstance() : Item;
		Slot.StellarItemId = bStellar ? Item.StellarItemId : NAME_None;
		Slot.StellarStackCount = bStellar ? Item.StackCount : 1;
		Slot.StellarCoreId = Item.ItemId == EJTSItemId::StellarWeapon
			? Item.StellarCoreId : NAME_None;
		Slot.StellarCoreLevel = bStellar ? FMath::Max(1, Item.StellarCoreLevel) : 1;
		Slot.StellarPoints = bStellar ? Item.StellarPoints : TArray<uint8>();
		Slot.bPendingStellarReveal = false;
		Slot.SlotToken = FGuid::NewGuid();
		Slot.StellarInstanceId = bStellar ? Item.InstanceId : FGuid();
		Slot.StellarAttachmentInstanceId = Item.StellarAttachmentInstanceId;
	}
}

AJTSPlayerState::AJTSPlayerState()
{
	bReplicates = true;
	ShipLockerSlots.SetNum(ShipLockerCapacity);
	StellarLoadout = CreateDefaultSubobject<UJTSStellarLoadoutComponent>(TEXT("StellarLoadout"));
}

bool AJTSPlayerState::SplitStellarLockerForMutation(int32 Index)
{
	if (ShipLockerSlots[Index].StellarStackCount<=1) return true;
	for (int32 I=0;I<ShipLockerSlots.Num();++I) if (ShipLockerSlots[I].IsEmpty())
	{
		ShipLockerSlots[I]=ShipLockerSlots[Index]; --ShipLockerSlots[I].StellarStackCount;
		ShipLockerSlots[I].SlotToken=FGuid::NewGuid(); ShipLockerSlots[I].StellarInstanceId=FGuid::NewGuid();
		ShipLockerSlots[Index].StellarStackCount=1; return true;
	}
	return false;
}

bool AJTSPlayerState::TryReplaceStellarLockerSlot(int32 Index, FGuid ExpectedToken, const FJTSItemInstance& Replacement)
{
	if (!HasAuthority() || !ShipLockerSlots.IsValidIndex(Index)
		|| ShipLockerSlots[Index].SlotToken != ExpectedToken || ShipLockerSlots[Index].bPendingStellarReveal
		|| !ShipLockerSlots[Index].StandardItem.IsEmpty()
		|| (!Replacement.IsEmpty() && Replacement.ItemId != EJTSItemId::StellarText)) return false;
	if (Replacement.IsEmpty()) ShipLockerSlots[Index].Clear();
	else AssignItemToLockerSlot(ShipLockerSlots[Index], Replacement);
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

FJTSShipLockerSlot AJTSPlayerState::GetShipLockerSlot(int32 SlotIndex) const
{
	return ShipLockerSlots.IsValidIndex(SlotIndex) ? ShipLockerSlots[SlotIndex] : FJTSShipLockerSlot();
}

bool AJTSPlayerState::HasFreeShipLockerSlot() const
{
	for (int32 Index = 0; Index < ShipLockerCapacity; ++Index)
	{
		if (!ShipLockerSlots.IsValidIndex(Index) || ShipLockerSlots[Index].IsEmpty()) return true;
	}
	return false;
}

bool AJTSPlayerState::HasPendingStellarReveal() const
{
	return ShipLockerSlots.ContainsByPredicate([](const FJTSShipLockerSlot& Slot)
	{
		return Slot.bPendingStellarReveal;
	});
}

bool AJTSPlayerState::TryStorePurchasedItem(const FJTSItemInstance& Item)
{
	if (!HasAuthority() || Item.IsEmpty()) return false;
	ShipLockerSlots.SetNum(ShipLockerCapacity);
	if (Item.IsStellar()) for (auto& Existing:ShipLockerSlots)
		if (!Existing.bPendingStellarReveal && Existing.StackItem().CanStackWith(Item)
			&& Existing.StackItem().StackCount<=MAX_int32-Item.StackCount)
		{
			if (!Existing.StandardItem.IsEmpty()) Existing.StandardItem.StackCount+=Item.StackCount;
			else Existing.StellarStackCount+=Item.StackCount;
			Existing.SlotToken=FGuid::NewGuid(); OnRep_ShipLockerSlots(); ForceNetUpdate(); return true;
		}
	for (FJTSShipLockerSlot& Slot : ShipLockerSlots)
	{
		if (!Slot.IsEmpty()) continue;
		if (Item.IsStellar()) { AssignItemToLockerSlot(Slot,Item); OnRep_ShipLockerSlots(); ForceNetUpdate(); return true; }
		Slot.StandardItem = Item;
		Slot.StellarItemId = NAME_None;
		Slot.StellarCoreLevel = 1;
		Slot.StellarPoints.Reset();
		Slot.StellarCoreId = NAME_None;
		Slot.bPendingStellarReveal = false;
		Slot.SlotToken = FGuid::NewGuid();
		OnRep_ShipLockerSlots();
		ForceNetUpdate();
		return true;
	}
	return false;
}

bool AJTSPlayerState::TryStoreStellarItem(FName ItemId)
{
	if (!HasAuthority() || ItemId.IsNone()) return false;
	ShipLockerSlots.SetNum(ShipLockerCapacity);
	for (auto& Existing : ShipLockerSlots)
		if (!Existing.bPendingStellarReveal && Existing.StellarItemId==ItemId && Existing.StellarCoreId.IsNone()
			&& Existing.StellarCoreLevel==1 && FJTSStellarProgression::SumPoints(Existing.StellarPoints)==0 && Existing.StellarStackCount<MAX_int32)
		{ ++Existing.StellarStackCount; Existing.SlotToken=FGuid::NewGuid(); OnRep_ShipLockerSlots(); ForceNetUpdate(); return true; }
	for (FJTSShipLockerSlot& Slot : ShipLockerSlots)
	{
		if (!Slot.IsEmpty()) continue;
		Slot.StandardItem.Clear();
		Slot.StellarItemId = ItemId;
		Slot.StellarCoreLevel = 1;
		Slot.StellarPoints.Reset();
		Slot.StellarCoreId = NAME_None;
		Slot.bPendingStellarReveal = false;
		Slot.SlotToken = FGuid::NewGuid();
		Slot.StellarInstanceId = FGuid::NewGuid();
		OnRep_ShipLockerSlots();
		ForceNetUpdate();
		return true;
	}
	return false;
}

bool AJTSPlayerState::TryStorePendingStellarItem(FName ItemId, int32& OutSlotIndex, FGuid& OutSlotToken)
{
	OutSlotIndex = INDEX_NONE;
	OutSlotToken.Invalidate();
	if (!HasAuthority() || ItemId.IsNone()) return false;
	ShipLockerSlots.SetNum(ShipLockerCapacity);
	for (int32 Index = 0; Index < ShipLockerCapacity; ++Index)
	{
		FJTSShipLockerSlot& Slot = ShipLockerSlots[Index];
		if (!Slot.IsEmpty()) continue;
		Slot.StandardItem.Clear();
		Slot.StellarItemId = ItemId;
		Slot.StellarCoreLevel = 1;
		Slot.StellarPoints.Reset();
		Slot.StellarCoreId = NAME_None;
		Slot.bPendingStellarReveal = true;
		Slot.SlotToken = FGuid::NewGuid();
		Slot.StellarInstanceId = FGuid::NewGuid();
		OutSlotIndex = Index;
		OutSlotToken = Slot.SlotToken;
		OnRep_ShipLockerSlots();
		ForceNetUpdate();
		return true;
	}
	return false;
}

bool AJTSPlayerState::TryRevealStellarItem(int32 SlotIndex, FGuid ExpectedToken)
{
	if (!HasAuthority() || !ShipLockerSlots.IsValidIndex(SlotIndex)) return false;
	FJTSShipLockerSlot& Slot = ShipLockerSlots[SlotIndex];
	if (!Slot.bPendingStellarReveal || Slot.StellarItemId.IsNone() || !ExpectedToken.IsValid()
		|| Slot.SlotToken != ExpectedToken) return false;
	Slot.bPendingStellarReveal = false;
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryMoveShipLockerSlot(int32 FromSlotIndex, FGuid ExpectedFromToken,
	int32 ToSlotIndex, FGuid ExpectedToToken)
{
	if (!HasAuthority() || FromSlotIndex == ToSlotIndex
		|| !ShipLockerSlots.IsValidIndex(FromSlotIndex) || !ShipLockerSlots.IsValidIndex(ToSlotIndex))
	{
		return false;
	}
	FJTSShipLockerSlot& From = ShipLockerSlots[FromSlotIndex];
	FJTSShipLockerSlot& To = ShipLockerSlots[ToSlotIndex];
	if (From.IsEmpty() || From.bPendingStellarReveal || To.bPendingStellarReveal
		|| !ExpectedFromToken.IsValid() || From.SlotToken != ExpectedFromToken
		|| To.SlotToken != ExpectedToToken)
	{
		return false;
	}
	if (!From.StellarItemId.IsNone() && To.StackItem().CanStackWith(From.StackItem())
		&& To.StellarStackCount<=MAX_int32-From.StellarStackCount)
	{ To.StellarStackCount+=From.StellarStackCount; From.Clear(); }
	else Swap(From, To);
	From.SlotToken = From.IsEmpty() ? FGuid() : FGuid::NewGuid();
	To.SlotToken = To.IsEmpty() ? FGuid() : FGuid::NewGuid();
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryCombineStellarSlots(int32 CoreSlotIndex, FGuid ExpectedCoreToken,
	FGuid ExpectedAttachmentToken, const UJTSStellarLootTable* LootTable)
{
	if (!HasAuthority() || !IsValid(LootTable)
		|| !ShipLockerSlots.IsValidIndex(CoreSlotIndex)
		|| !ShipLockerSlots.IsValidIndex(CoreSlotIndex + 1))
	{
		return false;
	}
	FJTSShipLockerSlot& Core = ShipLockerSlots[CoreSlotIndex];
	FJTSShipLockerSlot& Attachment = ShipLockerSlots[CoreSlotIndex + 1];
	if (Core.IsEmpty() || Attachment.IsEmpty()
		|| Core.bPendingStellarReveal || Attachment.bPendingStellarReveal
		|| !Core.StandardItem.IsEmpty() || !Attachment.StandardItem.IsEmpty()
		|| !Core.StellarCoreId.IsNone() || !Attachment.StellarCoreId.IsNone()
		|| !ExpectedCoreToken.IsValid() || !ExpectedAttachmentToken.IsValid()
		|| Core.SlotToken != ExpectedCoreToken
		|| Attachment.SlotToken != ExpectedAttachmentToken
		|| !LootTable->CanCombine(Core.StellarItemId, Attachment.StellarItemId))
	{
		return false;
	}
	FJTSShipLockerSlot Combined=Core;
	Combined.StellarStackCount=1; Combined.StellarPoints=Attachment.StellarPoints;
	Combined.StellarCoreId=Core.StellarItemId; Combined.StellarItemId=Attachment.StellarItemId;
	Combined.StellarAttachmentInstanceId=Attachment.StellarInstanceId;
	int32 RemainderSlot=INDEX_NONE;
	if (Core.StellarStackCount>1)
	{
		for (int32 I=0;I<ShipLockerSlots.Num();++I) if (ShipLockerSlots[I].IsEmpty()) { RemainderSlot=I; break; }
		if (RemainderSlot==INDEX_NONE && Attachment.StellarStackCount==1) RemainderSlot=CoreSlotIndex+1;
		if (RemainderSlot==INDEX_NONE) return false;
	}
	FJTSShipLockerSlot Remainder=Core; --Remainder.StellarStackCount;
	Remainder.StellarInstanceId=FGuid::NewGuid(); Remainder.SlotToken=FGuid::NewGuid();
	if (--Attachment.StellarStackCount<=0) Attachment.Clear(); else Attachment.SlotToken=FGuid::NewGuid();
	if (RemainderSlot!=INDEX_NONE) ShipLockerSlots[RemainderSlot]=Remainder;
	Core=Combined; Core.SlotToken=FGuid::NewGuid();

	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryStoreCarriedItemAtSlot(int32 LockerSlotIndex, UJTSInventoryComponent* Inventory,
	int32 CarriedSlotIndex, FGuid ExpectedItemId)
{
	if (!HasAuthority() || !IsValid(Inventory) || !ShipLockerSlots.IsValidIndex(LockerSlotIndex)
		|| !ShipLockerSlots[LockerSlotIndex].IsEmpty()) return false;
	FJTSItemInstance MovedItem;
	if (!Inventory->TryExtractItemAtSlot(CarriedSlotIndex, ExpectedItemId, MovedItem)) return false;
	FJTSShipLockerSlot& Slot = ShipLockerSlots[LockerSlotIndex];
	AssignItemToLockerSlot(Slot, MovedItem);
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryExchangeShipLockerItemWithCarriedSlot(int32 LockerSlotIndex,
	FGuid ExpectedLockerToken, UJTSInventoryComponent* Inventory, int32 CarriedSlotIndex,
	FGuid ExpectedCarriedItemId, const UJTSStellarLootTable* LootTable)
{
	if (!HasAuthority() || !IsValid(Inventory) || !ShipLockerSlots.IsValidIndex(LockerSlotIndex)
		|| !ExpectedLockerToken.IsValid()) return false;
	FJTSShipLockerSlot& LockerEntry = ShipLockerSlots[LockerSlotIndex];
	if (LockerEntry.bPendingStellarReveal || LockerEntry.SlotToken != ExpectedLockerToken
		|| LockerEntry.IsEmpty()) return false;
	const FJTSItemInstance IncomingItem = MakeLockerCarriedItem(LockerEntry, LootTable);
	if (IncomingItem.IsEmpty() || IncomingItem.ItemId == EJTSItemId::StellarText
		|| IncomingItem.ItemId == EJTSItemId::StellarWeapon) return false;
	FJTSItemInstance ReplacedItem;
	if (!Inventory->TryExchangeItemAtSlot(CarriedSlotIndex, ExpectedCarriedItemId,
		IncomingItem, ReplacedItem)) return false;
	if (ReplacedItem.IsEmpty())
	{
		LockerEntry.Clear();
	}
	else
	{
		AssignItemToLockerSlot(LockerEntry, ReplacedItem);
	}
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryDeleteShipLockerSlot(int32 SlotIndex, FGuid ExpectedToken)
{
	if (!HasAuthority() || !ShipLockerSlots.IsValidIndex(SlotIndex) || ShipLockerSlots[SlotIndex].IsEmpty()
		|| ShipLockerSlots[SlotIndex].bPendingStellarReveal
		|| ShipLockerSlots[SlotIndex].StandardItem.ItemId == EJTSItemId::PortableCommunicator
		|| !ExpectedToken.IsValid() || ShipLockerSlots[SlotIndex].SlotToken != ExpectedToken)
	{
		return false;
	}
	ShipLockerSlots[SlotIndex].Clear();
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryTakeShipLockerItem(int32 SlotIndex, FGuid ExpectedToken,
	UJTSInventoryComponent* Inventory, const UJTSStellarLootTable* LootTable)
{
	if (!HasAuthority() || !IsValid(Inventory) || !ShipLockerSlots.IsValidIndex(SlotIndex)) return false;
	const FJTSShipLockerSlot& Slot = ShipLockerSlots[SlotIndex];
	if (!ExpectedToken.IsValid() || Slot.SlotToken != ExpectedToken || Slot.bPendingStellarReveal) return false;
	const FJTSItemInstance Item = MakeLockerCarriedItem(Slot, LootTable);
	if (Item.IsEmpty() || Item.ItemId == EJTSItemId::StellarText || Item.ItemId == EJTSItemId::StellarWeapon
		|| !Inventory->CanAddItem(Item.ItemId, Item.StackCount)) return false;
	int32 Remaining = Item.StackCount;
	if (!Inventory->TryAddItem(Item, Remaining) || Remaining != 0) return false;
	ShipLockerSlots[SlotIndex].Clear();
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

void AJTSPlayerState::RestoreShipLockerSlots(const TArray<FJTSShipLockerSlot>& SavedSlots)
{
	if (!HasAuthority()) return;
	ShipLockerSlots.SetNum(ShipLockerCapacity);
	for (int32 Index = 0; Index < ShipLockerCapacity; ++Index)
	{
		ShipLockerSlots[Index] = SavedSlots.IsValidIndex(Index) ? SavedSlots[Index] : FJTSShipLockerSlot();
		// A level transition can interrupt the local reel; the earned item is still delivered.
		ShipLockerSlots[Index].bPendingStellarReveal = false;
		if (!ShipLockerSlots[Index].StellarItemId.IsNone() && !ShipLockerSlots[Index].StellarInstanceId.IsValid())
			ShipLockerSlots[Index].StellarInstanceId = ShipLockerSlots[Index].SlotToken.IsValid()
				? ShipLockerSlots[Index].SlotToken : FGuid::NewGuid();
		if (!ShipLockerSlots[Index].IsEmpty() && !ShipLockerSlots[Index].SlotToken.IsValid())
		{
			ShipLockerSlots[Index].SlotToken = FGuid::NewGuid();
		}
	}
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
}

bool AJTSPlayerState::RecordLockerItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant)
{
	if (!HasAuthority() || ItemId==EJTSItemId::None || CredentialId.IsNone()) return false;
	bool Changed=false;
	for (auto& Slot:ShipLockerSlots)
		if (!Slot.StandardItem.IsEmpty() && Slot.StandardItem.ItemId==ItemId && Slot.StandardItem.CredentialIds.Contains(CredentialId) != bGrant)
		{
			if (bGrant) Slot.StandardItem.CredentialIds.Add(CredentialId);
			else Slot.StandardItem.CredentialIds.Remove(CredentialId);
			Changed = true;
		}
	if (Changed) { OnRep_ShipLockerSlots();ForceNetUpdate(); }
	return Changed;
}

void AJTSPlayerState::RestoreStellarFirmwareUnits(int32 SavedUnits)
{
	if (!HasAuthority()) return;
	StellarFirmwareUnits = FMath::Max(0, SavedUnits);
	ForceNetUpdate();
}

bool AJTSPlayerState::TryApplyStellarPoints(int32 SlotIndex, FGuid ExpectedToken,
	const TArray<uint8>& NewPoints, const UJTSStellarLootTable* LootTable)
{
	if (!HasAuthority() || !IsValid(LootTable) || !ShipLockerSlots.IsValidIndex(SlotIndex)
		|| NewPoints.Num() > FJTSStellarProgression::SkillCount) return false;
	FJTSShipLockerSlot& Slot = ShipLockerSlots[SlotIndex];
	if (Slot.IsEmpty() || Slot.bPendingStellarReveal || !Slot.StandardItem.IsEmpty()
		|| !ExpectedToken.IsValid() || Slot.SlotToken != ExpectedToken) return false;
	const FJTSStellarLootEntry* const Attachment = LootTable->FindEntry(Slot.StellarItemId);
	if (!Attachment || Attachment->bCore || Attachment->CompatibleCoreId.IsNone()) return false;
	if (Slot.StellarCoreId.IsNone() || !LootTable->CanCombine(Slot.StellarCoreId, Slot.StellarItemId)) return false;
	for (const uint8 Point : NewPoints)
	{
		if (Point > FJTSStellarProgression::MaxPointsPerSkill) return false;
	}
	TArray<uint8> Requested = NewPoints;
	FJTSStellarProgression::NormalizePoints(Requested);
	TArray<uint8> Recorded = Slot.StellarPoints;
	FJTSStellarProgression::NormalizePoints(Recorded);
	// Existing over-budget allocations can be reduced, but only while the weapon remains assembled.
	bool bOnlyLowering = true;
	for (int32 Index = 0; Index < FJTSStellarProgression::SkillCount; ++Index)
	{
		bOnlyLowering &= Requested[Index] <= Recorded[Index];
	}
	if (!bOnlyLowering
		&& FJTSStellarProgression::SumPoints(Requested) > FJTSStellarProgression::GetCoreBudget(Slot.StellarCoreLevel))
	{
		return false;
	}
	if (!SplitStellarLockerForMutation(SlotIndex)) return false;
	Slot.StellarPoints = FJTSStellarProgression::SumPoints(Requested) > 0 ? Requested : TArray<uint8>();
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryUpgradeStellarCore(int32 SlotIndex, FGuid ExpectedToken, const UJTSStellarLootTable* LootTable,
	int32 FirmwareSlotIndex, FGuid ExpectedFirmwareToken)
{
	if (!HasAuthority() || !IsValid(LootTable) || !ShipLockerSlots.IsValidIndex(SlotIndex)) return false;
	FJTSShipLockerSlot& Slot = ShipLockerSlots[SlotIndex];
	if (Slot.IsEmpty() || Slot.bPendingStellarReveal || !Slot.StandardItem.IsEmpty()
		|| !ExpectedToken.IsValid() || Slot.SlotToken != ExpectedToken
		|| Slot.StellarCoreLevel >= FJTSStellarProgression::MaxCoreLevel) return false;
	const FName CoreId = Slot.StellarCoreId.IsNone() ? Slot.StellarItemId : Slot.StellarCoreId;
	const FJTSStellarLootEntry* const Core = LootTable->FindEntry(CoreId);
	if (!Core || !Core->bCore) return false;

	const int32 Cost = FJTSStellarProgression::GetUpgradeUnitCost(Slot.StellarCoreLevel);
	auto FirmwareUnitsOf = [LootTable](const FJTSShipLockerSlot& Candidate)
	{
		if (Candidate.bPendingStellarReveal || !Candidate.StandardItem.IsEmpty()
			|| !Candidate.StellarCoreId.IsNone()) return 0;
		const FJTSStellarLootEntry* const Entry = LootTable->FindEntry(Candidate.StellarItemId);
		return Entry ? Entry->FirmwareUnits * Candidate.StellarStackCount : 0;
	};
	if (FirmwareSlotIndex != INDEX_NONE
		&& (!ShipLockerSlots.IsValidIndex(FirmwareSlotIndex) || FirmwareSlotIndex == SlotIndex
			|| !ExpectedFirmwareToken.IsValid() || ShipLockerSlots[FirmwareSlotIndex].SlotToken != ExpectedFirmwareToken
			|| FirmwareUnitsOf(ShipLockerSlots[FirmwareSlotIndex]) <= 0)) return false;
	int32 Available = StellarFirmwareUnits;
	for (int32 Index = 0; Index < ShipLockerSlots.Num(); ++Index)
	{
		if (Index != SlotIndex) Available += FirmwareUnitsOf(ShipLockerSlots[Index]);
	}
	if (Available < Cost || !SplitStellarLockerForMutation(SlotIndex)) return false;
	if (FirmwareSlotIndex != INDEX_NONE)
	{
		StellarFirmwareUnits += FirmwareUnitsOf(ShipLockerSlots[FirmwareSlotIndex]);
		ShipLockerSlots[FirmwareSlotIndex].Clear();
	}
	for (int32 Index = 0; Index < ShipLockerSlots.Num() && StellarFirmwareUnits < Cost; ++Index)
	{
		if (Index == SlotIndex) continue;
		if (const int32 Units = FirmwareUnitsOf(ShipLockerSlots[Index]); Units > 0)
		{
			StellarFirmwareUnits += Units;
			ShipLockerSlots[Index].Clear();
		}
	}
	StellarFirmwareUnits -= Cost;
	++Slot.StellarCoreLevel;
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

void AJTSPlayerState::RestoreDiscoveredStellarCoreIds(const TArray<FName>& SavedCoreIds)
{
	if (!HasAuthority()) return;
	DiscoveredStellarCoreIds.Reset();
	for (const FName CoreId : SavedCoreIds)
	{
		if (!CoreId.IsNone()) DiscoveredStellarCoreIds.AddUnique(CoreId);
	}
	ForceNetUpdate();
}

bool AJTSPlayerState::RecordDiscoveredStellarCore(FName CoreId)
{
	if (!HasAuthority() || CoreId.IsNone() || DiscoveredStellarCoreIds.Contains(CoreId)) return false;
	DiscoveredStellarCoreIds.Add(CoreId);
	ForceNetUpdate();
	return true;
}

const FJTSStellarRollRecord* AJTSPlayerState::FindStellarRollRecord(const FGuid& RequestId) const
{
	return RequestId.IsValid()
		? RecentStellarRollRecords.FindByPredicate([&RequestId](const FJTSStellarRollRecord& Record)
		{
			return Record.RequestId == RequestId;
		})
		: nullptr;
}

void AJTSPlayerState::AddStellarRollRecord(const FJTSStellarRollRecord& Record)
{
	constexpr int32 MaxRecords = 32;
	if (!HasAuthority() || !Record.RequestId.IsValid()) return;
	RecentStellarRollRecords.Add(Record);
	if (RecentStellarRollRecords.Num() > MaxRecords)
	{
		RecentStellarRollRecords.RemoveAt(0, RecentStellarRollRecords.Num() - MaxRecords);
	}
}

void AJTSPlayerState::OnRep_ShipLockerSlots()
{
	OnNetworkStateChanged.Broadcast();
}

int32 AJTSPlayerState::GetExperienceRequiredForNextLevel() const
{
	return ProgressionLevel >= FJTSPlayerProgressionRules::MaximumLevel
		? 0
		: FJTSPlayerProgressionRules::GetExperienceRequiredForNextLevel(ProgressionLevel);
}

int32 AJTSPlayerState::GetAbilityRank(const EJTSPlayerAbility Ability) const
{
	switch (Ability)
	{
	case EJTSPlayerAbility::InventorySlots: return InventorySlotAbilityRank;
	case EJTSPlayerAbility::StackLimit: return StackLimitAbilityRank;
	case EJTSPlayerAbility::RunSpeed: return RunSpeedAbilityRank;
	case EJTSPlayerAbility::Stamina: return StaminaAbilityRank;
	case EJTSPlayerAbility::CriticalChance: return CriticalChanceAbilityRank;
	case EJTSPlayerAbility::Health: return HealthAbilityRank;
	case EJTSPlayerAbility::Defense: return DefenseAbilityRank;
	default: return 0;
	}
}

int32 AJTSPlayerState::GetInventorySlotCapacityBonus() const
{
	return FJTSPlayerProgressionRules::GetInventorySlotBonus(InventorySlotAbilityRank);
}

int32 AJTSPlayerState::GetItemStackLimit() const
{
	return FJTSPlayerProgressionRules::GetSupplyCarryLimit(StackLimitAbilityRank);
}

float AJTSPlayerState::GetRunSpeedBonus() const
{
	return FJTSPlayerProgressionRules::GetRunSpeedBonus(RunSpeedAbilityRank);
}

int32 AJTSPlayerState::GetCriticalChancePercent() const
{
	return FJTSPlayerProgressionRules::GetCriticalChancePercent(CriticalChanceAbilityRank);
}

FLinearColor AJTSPlayerState::GetAvatarLinearColor() const
{
	switch (AvatarColor)
	{
	case EJTSAvatarColor::Orange:
		return FLinearColor(1.0f, 0.34f, 0.06f, 1.0f);
	case EJTSAvatarColor::Green:
		return FLinearColor(0.18f, 0.85f, 0.28f, 1.0f);
	case EJTSAvatarColor::Purple:
		return FLinearColor(0.58f, 0.25f, 0.90f, 1.0f);
	case EJTSAvatarColor::Blue:
	default:
		return FLinearColor(0.10f, 0.45f, 1.0f, 1.0f);
	}
}

void AJTSPlayerState::SetReady(bool bNewReady)
{
	if (HasAuthority())
	{
		bReady = bNewReady;
		if (ExpeditionStatus == EJTSPlayerExpeditionStatus::InLobby || ExpeditionStatus == EJTSPlayerExpeditionStatus::Ready)
		{
			ExpeditionStatus = bReady ? EJTSPlayerExpeditionStatus::Ready : EJTSPlayerExpeditionStatus::InLobby;
		}
		OnRep_NetworkState();
	}
}

void AJTSPlayerState::SetExpeditionHost(bool bNewHost)
{
	if (HasAuthority())
	{
		bIsExpeditionHost = bNewHost;
		OnRep_NetworkState();
	}
}

void AJTSPlayerState::SetAvatarColor(EJTSAvatarColor NewAvatarColor)
{
	if (HasAuthority())
	{
		AvatarColor = NewAvatarColor;
		OnRep_NetworkState();
	}
}

void AJTSPlayerState::SetAppearance(const FJTSAvatarAppearance& NewAppearance)
{
	if (!HasAuthority() || !NewAppearance.IsValid()) return;
	Appearance=NewAppearance;
	OnRep_NetworkState();
	ForceNetUpdate();
}

void AJTSPlayerState::SetExpeditionStatus(EJTSPlayerExpeditionStatus NewStatus)
{
	if (HasAuthority())
	{
		ExpeditionStatus = NewStatus;
		OnRep_NetworkState();
	}
}

void AJTSPlayerState::SetBoarded(bool bNewBoarded)
{
	if (HasAuthority())
	{
		bIsBoarded = bNewBoarded;
		if (bNewBoarded && ExpeditionStatus == EJTSPlayerExpeditionStatus::Active)
		{
			ExpeditionStatus = EJTSPlayerExpeditionStatus::Boarded;
		}
		else if (!bNewBoarded && ExpeditionStatus == EJTSPlayerExpeditionStatus::Boarded)
		{
			ExpeditionStatus = EJTSPlayerExpeditionStatus::Active;
		}
		OnRep_NetworkState();
	}
}

void AJTSPlayerState::GrantExperience(const int32 Amount)
{
	if (!HasAuthority() || Amount <= 0 || ProgressionLevel >= FJTSPlayerProgressionRules::MaximumLevel)
	{
		return;
	}

	ExperienceInCurrentLevel = FMath::Min(MAX_int32 - Amount, ExperienceInCurrentLevel) + Amount;
	while (ProgressionLevel < FJTSPlayerProgressionRules::MaximumLevel)
	{
		const int32 RequiredExperience = GetExperienceRequiredForNextLevel();
		if (RequiredExperience <= 0 || ExperienceInCurrentLevel < RequiredExperience)
		{
			break;
		}

		ExperienceInCurrentLevel -= RequiredExperience;
		++ProgressionLevel;
		if (!AreAbilityRanksMaxed()) ++UnspentAbilityPoints;
	}

	if (ProgressionLevel >= FJTSPlayerProgressionRules::MaximumLevel)
	{
		ExperienceInCurrentLevel = 0;
	}

	++ProgressionRevision;
	NotifyProgressionChanged();
}

bool AJTSPlayerState::GrantDebugLevels()
{
	if (!HasAuthority() || ProgressionLevel + 10 > FJTSPlayerProgressionRules::MaximumLevel)
	{
		return false;
	}

	ProgressionLevel += 10;
	UnspentAbilityPoints += 10;
	++ProgressionRevision;
	NotifyProgressionChanged();
	return true;
}

bool AJTSPlayerState::AreAbilityRanksMaxed() const
{
	constexpr int32 MaxRank = FJTSPlayerProgressionRules::MaximumAbilityRank;
	return InventorySlotAbilityRank == MaxRank && StackLimitAbilityRank == MaxRank && RunSpeedAbilityRank == MaxRank
		&& StaminaAbilityRank == MaxRank && CriticalChanceAbilityRank == MaxRank
		&& HealthAbilityRank == MaxRank && DefenseAbilityRank == MaxRank;
}

void AJTSPlayerState::MaxAbilityRanks()
{
	if (!HasAuthority() || AreAbilityRanksMaxed()) return;

	constexpr int32 MaxRank = FJTSPlayerProgressionRules::MaximumAbilityRank;
	InventorySlotAbilityRank = MaxRank;
	StackLimitAbilityRank = MaxRank;
	RunSpeedAbilityRank = MaxRank;
	StaminaAbilityRank = MaxRank;
	CriticalChanceAbilityRank = MaxRank;
	HealthAbilityRank = MaxRank;
	DefenseAbilityRank = MaxRank;
	++ProgressionRevision;
	NotifyProgressionChanged();
	ForceNetUpdate();
}

bool AJTSPlayerState::CommitAbilityAllocation(const FJTSAbilityAllocation& Allocation)
{
	// Bound each client-supplied value before adding costs/ranks, including malicious int32 values.
	auto IsValidIncrease = [](const int32 CurrentRank, const int32 Increase)
	{
		return Increase >= 0 && Increase <= FJTSPlayerProgressionRules::MaximumAbilityRank - CurrentRank;
	};
	if (!HasAuthority() || !IsValidIncrease(StackLimitAbilityRank, Allocation.StackLimitRanks)
		|| !IsValidIncrease(InventorySlotAbilityRank, Allocation.InventorySlotRanks)
		|| !IsValidIncrease(RunSpeedAbilityRank, Allocation.RunSpeedRanks)
		|| !IsValidIncrease(StaminaAbilityRank, Allocation.StaminaRanks)
		|| !IsValidIncrease(CriticalChanceAbilityRank, Allocation.CriticalChanceRanks)
		|| !IsValidIncrease(HealthAbilityRank, Allocation.HealthRanks)
		|| !IsValidIncrease(DefenseAbilityRank, Allocation.DefenseRanks))
	{
		return false;
	}

	const int32 TotalCost = Allocation.GetTotalPointCost();
	if (TotalCost <= 0 || TotalCost > UnspentAbilityPoints)
	{
		return false;
	}

	InventorySlotAbilityRank += Allocation.InventorySlotRanks;
	StackLimitAbilityRank += Allocation.StackLimitRanks;
	RunSpeedAbilityRank += Allocation.RunSpeedRanks;
	StaminaAbilityRank += Allocation.StaminaRanks;
	CriticalChanceAbilityRank += Allocation.CriticalChanceRanks;
	HealthAbilityRank += Allocation.HealthRanks;
	DefenseAbilityRank += Allocation.DefenseRanks;
	UnspentAbilityPoints -= TotalCost;
	++ProgressionRevision;
	NotifyProgressionChanged();
	return true;
}

void AJTSPlayerState::RestoreProgression(
	const int32 NewLevel,
	const int32 NewExperienceInCurrentLevel,
	const int32 NewUnspentAbilityPoints,
	const int32 NewInventorySlotRank,
	const int32 NewStackLimitRank,
	const int32 NewRunSpeedRank,
	const int32 NewStaminaRank,
	const int32 NewCriticalChanceRank,
	const int32 NewHealthRank,
	const int32 NewDefenseRank)
{
	if (!HasAuthority())
	{
		return;
	}

	// Existing expeditions above the new skill budget retain their level and ranks.
	ProgressionLevel = FMath::Clamp(NewLevel, 1, FJTSPlayerProgressionRules::PreviousLevelCap);
	ExperienceInCurrentLevel = ProgressionLevel >= FJTSPlayerProgressionRules::MaximumLevel
		? 0
		: FMath::Clamp(NewExperienceInCurrentLevel, 0, FMath::Max(0, GetExperienceRequiredForNextLevel() - 1));
	UnspentAbilityPoints = FMath::Max(0, NewUnspentAbilityPoints);
	StackLimitAbilityRank = FMath::Clamp(NewStackLimitRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	InventorySlotAbilityRank = FMath::Clamp(NewInventorySlotRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	RunSpeedAbilityRank = FMath::Clamp(NewRunSpeedRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	StaminaAbilityRank = FMath::Clamp(NewStaminaRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	CriticalChanceAbilityRank = FMath::Clamp(NewCriticalChanceRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	HealthAbilityRank = FMath::Clamp(NewHealthRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	DefenseAbilityRank = FMath::Clamp(NewDefenseRank, 0, FJTSPlayerProgressionRules::MaximumAbilityRank);
	++ProgressionRevision;
	NotifyProgressionChanged();
}

FString AJTSPlayerState::GetOnlineIdentityString() const
{
	const FUniqueNetIdRepl& NetId = GetUniqueId();
	if (NetId.IsValid())
	{
		return NetId->ToString();
	}
	return FString::Printf(TEXT("LocalPlayer-%d"), GetPlayerId());
}

void AJTSPlayerState::OnRep_NetworkState()
{
	OnNetworkStateChanged.Broadcast();
}

void AJTSPlayerState::OnRep_Progression()
{
	NotifyProgressionChanged();
}

void AJTSPlayerState::NotifyProgressionChanged()
{
	OnProgressionChanged.Broadcast();
	// Existing character/view bindings already listen to the network-state delegate.  Reuse that
	// notification path rather than requiring every presentation consumer to duplicate bindings.
	OnNetworkStateChanged.Broadcast();
}

void AJTSPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSPlayerState, bReady);
	DOREPLIFETIME(AJTSPlayerState, bIsExpeditionHost);
	DOREPLIFETIME(AJTSPlayerState, AvatarColor);
	DOREPLIFETIME(AJTSPlayerState, Appearance);
	DOREPLIFETIME(AJTSPlayerState, ExpeditionStatus);
	DOREPLIFETIME(AJTSPlayerState, bIsBoarded);
	DOREPLIFETIME(AJTSPlayerState, ProgressionLevel);
	DOREPLIFETIME(AJTSPlayerState, ExperienceInCurrentLevel);
	DOREPLIFETIME(AJTSPlayerState, UnspentAbilityPoints);
	DOREPLIFETIME(AJTSPlayerState, InventorySlotAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, StackLimitAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, RunSpeedAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, StaminaAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, CriticalChanceAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, HealthAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, DefenseAbilityRank);
	DOREPLIFETIME(AJTSPlayerState, ProgressionRevision);
	DOREPLIFETIME_CONDITION(AJTSPlayerState, ShipLockerSlots, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AJTSPlayerState, DiscoveredStellarCoreIds, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AJTSPlayerState, StellarFirmwareUnits, COND_OwnerOnly);
}

void AJTSPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	if (AJTSPlayerState* const Target = Cast<AJTSPlayerState>(PlayerState))
	{
		Target->bReady = bReady;
		Target->bIsExpeditionHost = bIsExpeditionHost;
		Target->AvatarColor = AvatarColor;
		Target->Appearance = Appearance;
		Target->ExpeditionStatus = ExpeditionStatus;
		Target->bIsBoarded = bIsBoarded;
		Target->ProgressionLevel = ProgressionLevel;
		Target->ExperienceInCurrentLevel = ExperienceInCurrentLevel;
		Target->UnspentAbilityPoints = UnspentAbilityPoints;
		Target->InventorySlotAbilityRank = InventorySlotAbilityRank;
		Target->StackLimitAbilityRank = StackLimitAbilityRank;
		Target->RunSpeedAbilityRank = RunSpeedAbilityRank;
		Target->StaminaAbilityRank = StaminaAbilityRank;
		Target->CriticalChanceAbilityRank = CriticalChanceAbilityRank;
		Target->HealthAbilityRank = HealthAbilityRank;
		Target->DefenseAbilityRank = DefenseAbilityRank;
		Target->ProgressionRevision = ProgressionRevision;
		Target->ShipLockerSlots = ShipLockerSlots;
		Target->DiscoveredStellarCoreIds = DiscoveredStellarCoreIds;
		Target->StellarFirmwareUnits = StellarFirmwareUnits;
		Target->RecentStellarRollRecords = RecentStellarRollRecords;
		Target->StellarLoadout->RestoreState(StellarLoadout->GetSlots(), StellarLoadout->GetEnergy());
		for (FJTSShipLockerSlot& Slot : Target->ShipLockerSlots) Slot.bPendingStellarReveal = false;
	}
}

void AJTSPlayerState::OverrideWith(APlayerState* PlayerState)
{
	Super::OverrideWith(PlayerState);
	if (const AJTSPlayerState* const Source = Cast<AJTSPlayerState>(PlayerState))
	{
		bReady = Source->bReady;
		bIsExpeditionHost = Source->bIsExpeditionHost;
		AvatarColor = Source->AvatarColor;
		Appearance = Source->Appearance;
		ExpeditionStatus = Source->ExpeditionStatus;
		bIsBoarded = Source->bIsBoarded;
		ProgressionLevel = Source->ProgressionLevel;
		ExperienceInCurrentLevel = Source->ExperienceInCurrentLevel;
		UnspentAbilityPoints = Source->UnspentAbilityPoints;
		InventorySlotAbilityRank = Source->InventorySlotAbilityRank;
		StackLimitAbilityRank = Source->StackLimitAbilityRank;
		RunSpeedAbilityRank = Source->RunSpeedAbilityRank;
		StaminaAbilityRank = Source->StaminaAbilityRank;
		CriticalChanceAbilityRank = Source->CriticalChanceAbilityRank;
		HealthAbilityRank = Source->HealthAbilityRank;
		DefenseAbilityRank = Source->DefenseAbilityRank;
		ProgressionRevision = Source->ProgressionRevision;
		ShipLockerSlots = Source->ShipLockerSlots;
		StellarLoadout->RestoreState(Source->StellarLoadout->GetSlots(), Source->StellarLoadout->GetEnergy());
		DiscoveredStellarCoreIds = Source->DiscoveredStellarCoreIds;
		StellarFirmwareUnits = Source->StellarFirmwareUnits;
		RecentStellarRollRecords = Source->RecentStellarRollRecords;
		for (FJTSShipLockerSlot& Slot : ShipLockerSlots) Slot.bPendingStellarReveal = false;
	}
}

namespace
{
	/** The locker slot must still hold the exact upgradeable normal weapon the client opened. */
	bool IsUpgradeableWeaponSlot(const FJTSShipLockerSlot& Slot, const FGuid& ExpectedToken)
	{
		return !Slot.bPendingStellarReveal && !Slot.StandardItem.IsEmpty()
			&& FJTSWeaponProgression::IsUpgradeable(Slot.StandardItem.ItemId)
			&& ExpectedToken.IsValid() && Slot.SlotToken == ExpectedToken;
	}
}

bool AJTSPlayerState::TryApplyWeaponPoints(int32 SlotIndex, FGuid ExpectedToken, const TArray<uint8>& NewPoints)
{
	if (!HasAuthority() || !ShipLockerSlots.IsValidIndex(SlotIndex)
		|| !IsUpgradeableWeaponSlot(ShipLockerSlots[SlotIndex], ExpectedToken)) return false;
	FJTSItemInstance& Weapon = ShipLockerSlots[SlotIndex].StandardItem;
	if (!FJTSWeaponProgression::IsValidAllocation(NewPoints, Weapon.WeaponBodyLevel)) return false;
	TArray<uint8> Points = NewPoints;
	FJTSWeaponProgression::NormalizePoints(Points);
	Weapon.WeaponPoints = FJTSWeaponProgression::SumPoints(Points) > 0 ? Points : TArray<uint8>();
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}

bool AJTSPlayerState::TryRaiseWeaponBodyLevel(int32 SlotIndex, FGuid ExpectedToken)
{
	if (!HasAuthority() || !ShipLockerSlots.IsValidIndex(SlotIndex)
		|| !IsUpgradeableWeaponSlot(ShipLockerSlots[SlotIndex], ExpectedToken)) return false;
	FJTSItemInstance& Weapon = ShipLockerSlots[SlotIndex].StandardItem;
	if (Weapon.WeaponBodyLevel >= FJTSWeaponProgression::MaxBodyLevel) return false;
	++Weapon.WeaponBodyLevel;
	OnRep_ShipLockerSlots();
	ForceNetUpdate();
	return true;
}
