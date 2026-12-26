// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Components/JTSInventoryComponent.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Net/UnrealNetwork.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Components/JTSStellarLoadoutComponent.h"

UJTSInventoryComponent::UJTSInventoryComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UJTSInventoryComponent::BeginPlay()
{
	Super::BeginPlay();
	if (GetOwner() != nullptr && GetOwner()->HasAuthority())
	{
		EnsureSlotCount();
	}
}

int32 UJTSInventoryComponent::GetBaseInventoryCapacity() const
{
	return FMath::Max(2, BaseInventoryCapacity);
}

int32 UJTSInventoryComponent::GetInventoryCapacity() const
{
	const APawn* const OwnerPawn = Cast<APawn>(GetOwner());
	const auto* Character = Cast<AJTSCharacter>(OwnerPawn);
	const AJTSPlayerState* const PlayerState = Character ? Character->GetProgressionPlayerState()
		: (IsValid(OwnerPawn) ? OwnerPawn->GetPlayerState<AJTSPlayerState>() : nullptr);
	return GetBaseInventoryCapacity() + (IsValid(PlayerState) ? PlayerState->GetInventorySlotCapacityBonus() : 0);
}

int32 UJTSInventoryComponent::GetUsedSlotCount() const
{
	int32 UsedSlotCount = 0;
	for (const FJTSItemInstance& Item : ItemSlots)
	{
		UsedSlotCount += Item.IsEmpty() ? 0 : 1;
	}
	return UsedSlotCount;
}

bool UJTSInventoryComponent::HasAvailableSlot() const
{
	const int32 Capacity = GetInventoryCapacity();
	for (int32 Index = 0; Index < Capacity; ++Index)
	{
		if (!ItemSlots.IsValidIndex(Index) || ItemSlots[Index].IsEmpty())
		{
			return true;
		}
	}
	return false;
}

FJTSItemInstance UJTSInventoryComponent::GetItemAtSlot(int32 SlotIndex) const
{
	return ItemSlots.IsValidIndex(SlotIndex) ? ItemSlots[SlotIndex] : FJTSItemInstance();
}

int32 UJTSInventoryComponent::GetSelectedQuickbarSlot() const
{
	return FMath::Clamp(SelectedQuickbarSlot, 0, FMath::Max(0, GetInventoryCapacity() - 1));
}

int32 UJTSInventoryComponent::GetQuickbarSlotCount() const
{
	return FMath::Clamp(GetInventoryCapacity() - GetQuickbarPageStart(), 0, MaximumQuickbarSlots);
}

int32 UJTSInventoryComponent::GetQuickbarPageCount() const
{
	return FMath::Max(1, (GetInventoryCapacity() + MaximumQuickbarSlots - 1) / MaximumQuickbarSlots);
}

int32 UJTSInventoryComponent::GetQuickbarPageIndex() const
{
	return FMath::Clamp(QuickbarPageIndex, 0, GetQuickbarPageCount() - 1);
}

int32 UJTSInventoryComponent::GetQuickbarPageStart() const
{
	return GetQuickbarPageIndex() * MaximumQuickbarSlots;
}

FJTSItemInstance UJTSInventoryComponent::GetActiveItem() const
{
	return GetItemAtSlot(GetSelectedQuickbarSlot());
}

EJTSItemId UJTSInventoryComponent::GetActiveItemId() const
{
	return GetActiveItem().ItemId;
}

bool UJTSInventoryComponent::IsWaistLampEquipped() const
{
	return bWaistLampEquipped && OwnsWaistLamp();
}

bool UJTSInventoryComponent::OwnsWaistLamp() const
{
	return GetItemCount(EJTSItemId::WaistLamp) > 0;
}

void UJTSInventoryComponent::RequestToggleWaistLamp()
{
	if (GetOwner() == nullptr)
	{
		return;
	}
	if (!GetOwner()->HasAuthority())
	{
		ServerToggleWaistLamp();
		return;
	}
	if (GetActiveItemId() != EJTSItemId::WaistLamp || !OwnsWaistLamp())
	{
		return;
	}
	SetWaistLampEquipped(!bWaistLampEquipped);
}

void UJTSInventoryComponent::ServerToggleWaistLamp_Implementation()
{
	RequestToggleWaistLamp();
}

void UJTSInventoryComponent::ClearWaistLampIfAbsent()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || !bWaistLampEquipped)
	{
		return;
	}
	if (!OwnsWaistLamp())
	{
		SetWaistLampEquipped(false);
	}
}

void UJTSInventoryComponent::SetWaistLampEquipped(bool bEquipped)
{
	if (bWaistLampEquipped == bEquipped)
	{
		return;
	}
	bWaistLampEquipped = bEquipped;
	NotifyInventoryChanged();
}

void UJTSInventoryComponent::OnRep_WaistLampEquipped()
{
	NotifyInventoryChanged();
}

bool UJTSInventoryComponent::SelectQuickbarSlot(int32 SlotIndex)
{
	if (SlotIndex < 0 || SlotIndex >= GetInventoryCapacity())
	{
		return false;
	}
	if (GetOwner() != nullptr && !GetOwner()->HasAuthority())
	{
		ServerSelectQuickbarSlot(SlotIndex);
		return true;
	}

	const int32 NewPageIndex = SlotIndex / MaximumQuickbarSlots;
	if (SelectedQuickbarSlot != SlotIndex || QuickbarPageIndex != NewPageIndex)
	{
		SelectedQuickbarSlot = SlotIndex;
		QuickbarPageIndex = NewPageIndex;
		NotifyInventoryChanged();
	}
	return true;
}

void UJTSInventoryComponent::ServerSelectQuickbarSlot_Implementation(int32 SlotIndex)
{
	SelectQuickbarSlot(SlotIndex);
}

void UJTSInventoryComponent::ServerEquipInventorySlot_Implementation(int32 SlotIndex, FGuid ExpectedInstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !ExpectedInstanceId.IsValid()
		|| SlotIndex < 0 || SlotIndex >= GetInventoryCapacity()
		|| GetItemAtSlot(SlotIndex).InstanceId != ExpectedInstanceId || GetItemAtSlot(SlotIndex).IsEmpty()) return;
	SelectQuickbarSlot(SlotIndex);
	if (auto* Pawn = Cast<APawn>(GetOwner()))
		if (auto* State = Pawn->GetPlayerState<AJTSPlayerState>())
			State->GetStellarLoadout()->SelectWeapon(INDEX_NONE);
	if (GetActiveItemId() == EJTSItemId::WaistLamp && !IsWaistLampEquipped()) RequestToggleWaistLamp();
}

void UJTSInventoryComponent::ServerMoveInventorySlot_Implementation(int32 FromSlot, FGuid ExpectedFromId,
	int32 ToSlot, FGuid ExpectedToId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || FromSlot == ToSlot || !ExpectedFromId.IsValid()
		|| FromSlot < 0 || ToSlot < 0 || FromSlot >= GetInventoryCapacity() || ToSlot >= GetInventoryCapacity()
		|| !ItemSlots.IsValidIndex(FromSlot) || !ItemSlots.IsValidIndex(ToSlot)
		|| ItemSlots[FromSlot].IsEmpty() || ItemSlots[FromSlot].InstanceId != ExpectedFromId
		|| ItemSlots[ToSlot].InstanceId != ExpectedToId) return;
	ItemSlots.Swap(FromSlot, ToSlot);
	if (SelectedQuickbarSlot == FromSlot) SelectedQuickbarSlot = ToSlot;
	else if (SelectedQuickbarSlot == ToSlot) SelectedQuickbarSlot = FromSlot;
	QuickbarPageIndex = SelectedQuickbarSlot / MaximumQuickbarSlots;
	NotifyInventoryChanged();
}

void UJTSInventoryComponent::ServerDropInventorySlot_Implementation(int32 SlotIndex, FGuid ExpectedInstanceId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !ExpectedInstanceId.IsValid()
		|| SlotIndex < 0 || SlotIndex >= GetInventoryCapacity()
		|| GetItemAtSlot(SlotIndex).InstanceId != ExpectedInstanceId) return;
	if (!CanDiscardItemAtSlot(SlotIndex))
	{
		const auto* Pawn = Cast<APawn>(GetOwner());
		if (auto* Controller = Pawn ? Cast<AJTSPlayerController>(Pawn->GetController()) : nullptr)
			Controller->ClientShowExpeditionNotice(NSLOCTEXT("JTS", "InventoryDiscardRestricted", "此物品不可丢弃"));
		return;
	}
	DropItemAtSlot(SlotIndex);
}

bool UJTSInventoryComponent::SelectQuickbarPage(int32 PageIndex)
{
	if (PageIndex < 0 || PageIndex >= GetQuickbarPageCount())
	{
		return false;
	}
	if (GetOwner() != nullptr && !GetOwner()->HasAuthority())
	{
		ServerSelectQuickbarPage(PageIndex);
		return true;
	}
	if (QuickbarPageIndex != PageIndex)
	{
		// Never leave selection on a hidden page: preserve the physical 1-9 position where
		// possible, then clamp the last short page to its final visible slot.
		const int32 SlotOffset = GetSelectedQuickbarSlot() % MaximumQuickbarSlots;
		const int32 NewPageStart = PageIndex * MaximumQuickbarSlots;
		SelectedQuickbarSlot = FMath::Min(
			NewPageStart + SlotOffset,
			FMath::Max(0, GetInventoryCapacity() - 1));
		QuickbarPageIndex = PageIndex;
		NotifyInventoryChanged();
	}
	return true;
}

void UJTSInventoryComponent::ServerSelectQuickbarPage_Implementation(int32 PageIndex)
{
	SelectQuickbarPage(PageIndex);
}

bool UJTSInventoryComponent::TryAddItem(const FJTSItemInstance& Item, int32& OutRemaining)
{
	OutRemaining = FMath::Max(0, Item.StackCount);
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || Item.IsEmpty()
		|| !UJTSItemDefinitionLibrary::IsGameplayItemAvailable(Item.ItemId))
	{
		return false;
	}

	EnsureSlotCount();
	const int32 InitialRemaining = OutRemaining;
	if (!InsertIntoSlots(ItemSlots, Item, GetInventoryCapacity(), OutRemaining))
	{
		return false;
	}
	if (OutRemaining != InitialRemaining)
	{
		// A collected specimen is carried visibly, including a compatible stack already in the pack.
		if (Item.ItemId == EJTSItemId::MoonAntCorpse)
		{
			for (int32 Index = 0; Index < GetInventoryCapacity(); ++Index)
				if (ItemSlots[Index].CanStackWith(Item))
				{
					SelectedQuickbarSlot = Index;
					QuickbarPageIndex = Index / MaximumQuickbarSlots;
					if (auto* Pawn = Cast<APawn>(GetOwner()))
						if (auto* State = Pawn->GetPlayerState<AJTSPlayerState>()) State->GetStellarLoadout()->SelectWeapon(INDEX_NONE);
					break;
				}
		}
		NotifyInventoryChanged();
	}
	return OutRemaining == 0;
}

bool UJTSInventoryComponent::TryAddItemById(EJTSItemId ItemId, int32 Count)
{
	const FJTSItemInstance Item = UJTSItemDefinitionLibrary::MakeInstance(ItemId, Count);
	// Callers without an overflow result retain the entire source stack if it cannot fit.
	if (Count > 1 && !CanAddItemInstance(Item)) return false;
	int32 Remaining = Count;
	return TryAddItem(Item, Remaining);
}

bool UJTSInventoryComponent::TryTakeIntoQuickbar(EJTSItemId ItemId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !UJTSItemDefinitionLibrary::IsGameplayItemAvailable(ItemId)
		|| GetRemainingSupplyCapacity(ItemId) == 0)
		return false;

	EnsureSlotCount();
	const FJTSItemInstance Item = UJTSItemDefinitionLibrary::MakeInstance(ItemId);
	if (Item.IsEmpty()) return false;
	bool bAddedToPage = false;
	const int32 PageStart = GetQuickbarPageStart();
	const int32 PageEnd = PageStart + GetQuickbarSlotCount();
	for (int32 Slot = PageStart; Slot < PageEnd; ++Slot)
	{
		auto& Current = ItemSlots[Slot];
		if (Current.IsEmpty())
			Current = Item;
		else if (Current.CanStackWith(Item) && Current.StackCount < GetEffectiveStackLimit(ItemId))
			++Current.StackCount;
		else
			continue;

		SelectedQuickbarSlot = Slot;
		bAddedToPage = true;
		break;
	}
	if (!bAddedToPage)
	{
		// Keep the current page on screen. Exchange its selected item with the pickup's pack slot.
		int32 StorageSlot = INDEX_NONE;
		for (int32 Slot = 0; Slot < GetInventoryCapacity(); ++Slot)
		{
			auto& Current = ItemSlots[Slot];
			if (Current.IsEmpty())
				Current = Item;
			else if (Current.CanStackWith(Item) && Current.StackCount < GetEffectiveStackLimit(ItemId))
				++Current.StackCount;
			else
				continue;
			StorageSlot = Slot;
			break;
		}
		if (StorageSlot == INDEX_NONE) return false;
		SelectedQuickbarSlot = FMath::Clamp(SelectedQuickbarSlot, PageStart, PageEnd - 1);
		ItemSlots.Swap(StorageSlot, SelectedQuickbarSlot);
	}
	if (auto* Pawn = Cast<APawn>(GetOwner()))
		if (auto* State = Pawn->GetPlayerState<AJTSPlayerState>())
			State->GetStellarLoadout()->SelectWeapon(INDEX_NONE);
	NotifyInventoryChanged();
	return true;
}

FGuid UJTSInventoryComponent::FindCarriedItem(EJTSItemId ItemId, FGuid InstanceId) const
{
	for (int32 Slot = 0, End = FMath::Min(ItemSlots.Num(), GetInventoryCapacity()); Slot < End; ++Slot)
	{
		const auto& Item = ItemSlots[Slot];
		if (!Item.IsEmpty() && Item.ItemId == ItemId && (!InstanceId.IsValid() || Item.InstanceId == InstanceId))
			return Item.InstanceId;
	}
	return {};
}

bool UJTSInventoryComponent::RecordCarriedItemCredential(EJTSItemId ItemId, FGuid InstanceId, FName CredentialId)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !InstanceId.IsValid() || CredentialId.IsNone() ||
		!FindCarriedItem(ItemId, InstanceId).IsValid()) return false;
	for (auto& Item : ItemSlots)
	{
		if (Item.InstanceId != InstanceId) continue;
		if (!Item.CredentialIds.Contains(CredentialId))
		{
			Item.CredentialIds.Add(CredentialId);
			NotifyInventoryChanged();
		}
		return true;
	}
	return false;
}

bool UJTSInventoryComponent::CanAddItem(EJTSItemId ItemId, int32 Count) const
{
	if (!UJTSItemDefinitionLibrary::IsGameplayItemAvailable(ItemId) || Count <= 0)
	{
		return false;
	}
	if (ItemId == EJTSItemId::StellarText || ItemId == EJTSItemId::StellarWeapon)
	{
		return Count == 1 && HasAvailableSlot();
	}
	TArray<FJTSItemInstance> SimulatedSlots = ItemSlots;
	SimulatedSlots.SetNum(FMath::Max(SimulatedSlots.Num(), GetInventoryCapacity()));
	int32 Remaining = Count;
	return InsertIntoSlots(
		SimulatedSlots,
		UJTSItemDefinitionLibrary::MakeInstance(ItemId, Count),
		GetInventoryCapacity(),
		Remaining)
		&& Remaining == 0;
}

int32 UJTSInventoryComponent::GetItemCount(EJTSItemId ItemId) const
{
	int32 Result = 0;
	for (const FJTSItemInstance& Item : ItemSlots)
	{
		if (Item.ItemId == ItemId && !Item.IsEmpty())
		{
			Result += Item.StackCount;
		}
	}
	return Result;
}

bool UJTSInventoryComponent::RecordActiveCredentials(const TArray<FName>& Credentials)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || !ItemSlots.IsValidIndex(SelectedQuickbarSlot)) return false;
	auto& Item = ItemSlots[SelectedQuickbarSlot];
	if (Item.IsEmpty()) return false;
	for (FName Id : Credentials) if (!Id.IsNone()) Item.CredentialIds.AddUnique(Id);
	NotifyInventoryChanged();
	return true;
}

bool UJTSInventoryComponent::RecordItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || ItemId==EJTSItemId::None || CredentialId.IsNone()) return false;
	bool Changed=false;
	for (auto& Item:ItemSlots)
		if (!Item.IsEmpty() && Item.ItemId==ItemId && Item.CredentialIds.Contains(CredentialId) != bGrant)
		{
			if (bGrant) Item.CredentialIds.Add(CredentialId);
			else Item.CredentialIds.Remove(CredentialId);
			Changed = true;
		}
	if (Changed) NotifyInventoryChanged();
	return Changed;
}

int32 UJTSInventoryComponent::GetRemainingSupplyCapacity(EJTSItemId ItemId, int32 ReplacedCount) const
{
	if (ItemId != EJTSItemId::Food && ItemId != EJTSItemId::Water) return MAX_int32;
	const auto* Pawn = Cast<APawn>(GetOwner());
	const auto* State = Pawn ? Pawn->GetPlayerState<AJTSPlayerState>() : nullptr;
	const int32 Limit = State ? State->GetItemStackLimit() : FJTSPlayerProgressionRules::GetSupplyCarryLimit(0);
	return FMath::Max(0, Limit - (GetItemCount(ItemId) - ReplacedCount));
}

int32 UJTSInventoryComponent::GetEffectiveStackLimit(const EJTSItemId ItemId) const
{
	if (ItemId == EJTSItemId::StellarText || ItemId == EJTSItemId::StellarWeapon) return MAX_int32;
	const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ItemId);
	if (!IsValid(Definition) || !Definition->IsStackable())
	{
		return 1;
	}

	// Existing resource definitions predate per-item stack limits and keep MaxStackSize=1.
	EJTSResourceType ResourceType;
	if (UJTSItemDefinitionLibrary::TryGetResourceType(ItemId, ResourceType))
	{
		return FJTSPlayerProgressionRules::ItemStackLimit;
	}
	return FMath::Clamp(Definition->MaxStackSize, 1, FJTSPlayerProgressionRules::ItemStackLimit);
}

bool UJTSInventoryComponent::TryConsumeActiveItem(EJTSItemId ItemId, int32 Count)
{
	if (!GetOwner() || !GetOwner()->HasAuthority() || Count <= 0 || ItemId == EJTSItemId::None
		|| !ItemSlots.IsValidIndex(SelectedQuickbarSlot)) return false;
	auto& Item = ItemSlots[SelectedQuickbarSlot];
	if (Item.IsEmpty() || Item.ItemId != ItemId || Item.StackCount < Count) return false;
	Item.RetainBlocks(Count, Item.StackCount - Count);
	Item.StackCount -= Count;
	if (Item.StackCount == 0) Item.Clear();
	ClearWaistLampIfAbsent();
	NotifyInventoryChanged();
	return true;
}

bool UJTSInventoryComponent::TryRemoveItem(EJTSItemId ItemId, int32 Count)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || ItemId == EJTSItemId::None || Count <= 0 || GetItemCount(ItemId) < Count)
	{
		return false;
	}

	int32 Remaining = Count;
	for (FJTSItemInstance& Item : ItemSlots)
	{
		if (Item.ItemId != ItemId || Item.IsEmpty() || Remaining <= 0)
		{
			continue;
		}
		const int32 Removed = FMath::Min(Item.StackCount, Remaining);
		Item.RetainBlocks(Removed, Item.StackCount - Removed);
		Item.StackCount -= Removed;
		Remaining -= Removed;
		if (Item.StackCount <= 0)
		{
			Item.Clear();
		}
	}
	NotifyInventoryChanged();
	return true;
}

bool UJTSInventoryComponent::TryTakeAllResources(TMap<EJTSResourceType, int32>& OutResources)
{
	OutResources.Reset();
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return false;
	}

	for (const FJTSItemInstance& Item : ItemSlots)
	{
		EJTSResourceType ResourceType = EJTSResourceType::Rock;
		if (!Item.IsEmpty() && UJTSItemDefinitionLibrary::TryGetResourceType(Item.ItemId, ResourceType))
		{
			OutResources.FindOrAdd(ResourceType) += Item.StackCount;
		}
	}
	if (OutResources.IsEmpty())
	{
		return false;
	}

	for (FJTSItemInstance& Item : ItemSlots)
	{
		EJTSResourceType ResourceType = EJTSResourceType::Rock;
		if (!Item.IsEmpty() && UJTSItemDefinitionLibrary::TryGetResourceType(Item.ItemId, ResourceType))
		{
			Item.Clear();
		}
	}
	NotifyInventoryChanged();
	return true;
}

bool UJTSInventoryComponent::TryAddResources(const TMap<EJTSResourceType, int32>& Resources)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || Resources.IsEmpty())
	{
		return false;
	}
	for (const TPair<EJTSResourceType, int32>& Resource : Resources)
	{
		if (!CanAddItem(UJTSItemDefinitionLibrary::GetItemIdForResource(Resource.Key), Resource.Value))
		{
			return false;
		}
	}

	for (const TPair<EJTSResourceType, int32>& Resource : Resources)
	{
		int32 Remaining = Resource.Value;
		TryAddItem(UJTSItemDefinitionLibrary::MakeInstance(UJTSItemDefinitionLibrary::GetItemIdForResource(Resource.Key), Resource.Value), Remaining);
	}
	return true;
}

int32 UJTSInventoryComponent::GetResourceAmount(EJTSResourceType ResourceType) const
{
	return GetItemCount(UJTSItemDefinitionLibrary::GetItemIdForResource(ResourceType));
}

TMap<EJTSResourceType, int32> UJTSInventoryComponent::GetResourceAmounts() const
{
	TMap<EJTSResourceType, int32> Result;
	for (const FJTSItemInstance& Item : ItemSlots)
	{
		EJTSResourceType ResourceType = EJTSResourceType::Rock;
		if (!Item.IsEmpty() && UJTSItemDefinitionLibrary::TryGetResourceType(Item.ItemId, ResourceType))
		{
			Result.FindOrAdd(ResourceType) += Item.StackCount;
		}
	}
	return Result;
}

bool UJTSInventoryComponent::TryExtractItemAtSlot(int32 SlotIndex, FGuid ExpectedInstanceId,
	FJTSItemInstance& OutItem)
{
	OutItem.Clear();
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || !ItemSlots.IsValidIndex(SlotIndex)
		|| ItemSlots[SlotIndex].IsEmpty() || !ExpectedInstanceId.IsValid()
		|| ItemSlots[SlotIndex].InstanceId != ExpectedInstanceId) return false;
	if (ItemSlots[SlotIndex].ItemId == EJTSItemId::NoctisEMP) return false;
	OutItem = ItemSlots[SlotIndex];
	ItemSlots[SlotIndex].Clear();
	ClearWaistLampIfAbsent();
	NotifyInventoryChanged();
	return true;
}

bool UJTSInventoryComponent::TryExchangeItemAtSlot(int32 SlotIndex, FGuid ExpectedInstanceId,
	const FJTSItemInstance& IncomingItem, FJTSItemInstance& OutReplacedItem)
{
	OutReplacedItem.Clear();
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority()
		|| SlotIndex < 0 || SlotIndex >= GetInventoryCapacity() || !ItemSlots.IsValidIndex(SlotIndex)
		|| IncomingItem.IsEmpty() || !IncomingItem.InstanceId.IsValid()
		|| !UJTSItemDefinitionLibrary::IsGameplayItemAvailable(IncomingItem.ItemId)
		|| IncomingItem.StackCount > GetEffectiveStackLimit(IncomingItem.ItemId)) return false;
	const FJTSItemInstance& CurrentItem = ItemSlots[SlotIndex];
	if (CurrentItem.ItemId == EJTSItemId::NoctisEMP || IncomingItem.ItemId == EJTSItemId::NoctisEMP) return false;
	if (CurrentItem.IsEmpty() ? ExpectedInstanceId.IsValid()
		: !ExpectedInstanceId.IsValid() || CurrentItem.InstanceId != ExpectedInstanceId) return false;
	const int32 ReplacedCount = CurrentItem.ItemId == IncomingItem.ItemId ? CurrentItem.StackCount : 0;
	if (IncomingItem.StackCount > ReplacedCount
		&& IncomingItem.StackCount > GetRemainingSupplyCapacity(IncomingItem.ItemId, ReplacedCount)) return false;
	OutReplacedItem = CurrentItem;
	ItemSlots[SlotIndex] = IncomingItem;
	ClearWaistLampIfAbsent();
	NotifyInventoryChanged();
	return true;
}

void UJTSInventoryComponent::DropDeathItems()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return;
	for (int32 Index = 0; Index < ItemSlots.Num(); ++Index)
	{
		if (ItemSlots[Index].IsEmpty() || ItemSlots[Index].ItemId == EJTSItemId::PortableCommunicator) continue;
		const auto* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, ItemSlots[Index].ItemId);
		if (Definition && Definition->bDropOnDeath)
			DropItemQuantityAtSlot(Index, ItemSlots[Index].StackCount);
	}
}

TArray<FJTSItemInstance> UJTSInventoryComponent::TakeRespawnItems()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return {};
	// The outgoing pawn is about to be destroyed. Its departure hook must not dock transferred devices.
	return MoveTemp(ItemSlots);
}

bool UJTSInventoryComponent::DropItemAtSlot(int32 SlotIndex)
{
	if (!CanDiscardItemAtSlot(SlotIndex)) return false;
	if (GetOwner() != nullptr && !GetOwner()->HasAuthority())
	{
		ServerDropItemAtSlot(SlotIndex);
		return true;
	}
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || !ItemSlots.IsValidIndex(SlotIndex) || ItemSlots[SlotIndex].IsEmpty())
	{
		return false;
	}
	return DropItemQuantityAtSlot(SlotIndex, ItemSlots[SlotIndex].StackCount);
}

bool UJTSInventoryComponent::CanDiscardItemAtSlot(int32 SlotIndex) const
{
	const FJTSItemInstance Item = GetItemAtSlot(SlotIndex);
	return !Item.IsEmpty() && Item.ItemId != EJTSItemId::NoctisEMP;
}

bool UJTSInventoryComponent::DropItemQuantityAtSlot(int32 SlotIndex, int32 Count)
{
	if (!CanDiscardItemAtSlot(SlotIndex)) return false;
	if (GetOwner() != nullptr && !GetOwner()->HasAuthority())
	{
		ServerDropItemQuantityAtSlot(SlotIndex, Count);
		return Count > 0;
	}
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || !ItemSlots.IsValidIndex(SlotIndex)
		|| ItemSlots[SlotIndex].IsEmpty() || Count <= 0 || Count > ItemSlots[SlotIndex].StackCount)
	{
		return false;
	}

	APawn* const OwnerPawn = Cast<APawn>(GetOwner());
	FJTSItemInstance DroppedItem = ItemSlots[SlotIndex];
	DroppedItem.RetainBlocks(0, Count);
	DroppedItem.StackCount = Count;
	if (Count != ItemSlots[SlotIndex].StackCount)
	{
		DroppedItem.InstanceId = FGuid::NewGuid();
	}
	AJTSWorldPickupActor* const Pickup = IsValid(OwnerPawn)
		? AJTSWorldPickupActor::SpawnGameplayDrop(GetWorld(), DroppedItem, OwnerPawn->GetActorLocation(), OwnerPawn, OwnerPawn, OwnerPawn->GetActorForwardVector())
		: nullptr;
	if (!IsValid(Pickup))
	{
		return false;
	}
	Pickup->MarkPlayerDiscard();
	ItemSlots[SlotIndex].RetainBlocks(Count, ItemSlots[SlotIndex].StackCount - Count);
	ItemSlots[SlotIndex].StackCount -= Count;
	if (ItemSlots[SlotIndex].StackCount <= 0)
	{
		ItemSlots[SlotIndex].Clear();
	}
	ClearWaistLampIfAbsent();
	NotifyInventoryChanged();
	return true;
}

void UJTSInventoryComponent::ServerDropItemAtSlot_Implementation(int32 SlotIndex)
{
	if (SlotIndex == GetSelectedQuickbarSlot())
	{
		DropItemAtSlot(SlotIndex);
	}
}

void UJTSInventoryComponent::ServerDropItemQuantityAtSlot_Implementation(int32 SlotIndex, int32 Count)
{
	if (SlotIndex == GetSelectedQuickbarSlot())
	{
		DropItemQuantityAtSlot(SlotIndex, Count);
	}
}

bool UJTSInventoryComponent::DestroyItemQuantityAtSlot(int32 SlotIndex, int32 Count)
{
	if (GetItemAtSlot(SlotIndex).ItemId==EJTSItemId::PortableCommunicator) return false;
	if (!CanDiscardItemAtSlot(SlotIndex)) return false;
	if (GetOwner() != nullptr && !GetOwner()->HasAuthority())
	{
		ServerDestroyItemQuantityAtSlot(SlotIndex, Count);
		return Count > 0;
	}
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || !ItemSlots.IsValidIndex(SlotIndex)
		|| ItemSlots[SlotIndex].IsEmpty() || Count <= 0 || Count > ItemSlots[SlotIndex].StackCount)
	{
		return false;
	}

	ItemSlots[SlotIndex].RetainBlocks(Count, ItemSlots[SlotIndex].StackCount - Count);
	ItemSlots[SlotIndex].StackCount -= Count;
	if (ItemSlots[SlotIndex].StackCount <= 0)
	{
		ItemSlots[SlotIndex].Clear();
	}
	ClearWaistLampIfAbsent();
	NotifyInventoryChanged();
	return true;
}

void UJTSInventoryComponent::ServerDestroyItemQuantityAtSlot_Implementation(int32 SlotIndex, int32 Count)
{
	if (SlotIndex == GetSelectedQuickbarSlot())
	{
		DestroyItemQuantityAtSlot(SlotIndex, Count);
	}
}

void UJTSInventoryComponent::RefreshCapacityFromProgression()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		NotifyInventoryChanged();
		return;
	}

	const int32 PreviousSlotCount = ItemSlots.Num();
	EnsureSlotCount();
	if (ItemSlots.Num() != PreviousSlotCount)
	{
		NotifyInventoryChanged();
	}
}

void UJTSInventoryComponent::RestoreItems(const TArray<FJTSItemInstance>& NewSlots, int32 NewSelectedQuickbarSlot, bool bRestoreWaistLamp)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}

	auto FinalizeRestore = [this, NewSelectedQuickbarSlot, bRestoreWaistLamp]()
	{
		for (FJTSItemInstance& Item : ItemSlots)
		{
			if (Item.IsEmpty())
			{
				Item.Clear();
			}
		}
		SelectedQuickbarSlot = FMath::Clamp(NewSelectedQuickbarSlot, 0, FMath::Max(0, GetInventoryCapacity() - 1));
		QuickbarPageIndex = SelectedQuickbarSlot / MaximumQuickbarSlots;
		bWaistLampEquipped = bRestoreWaistLamp && OwnsWaistLamp();
		NotifyInventoryChanged();
	};

	// Old saves can contain oversized inventories and resource stacks. Normalize them without throwing away any saved
	// payload: only active-capacity slots are exposed now, while migration overflow stays
	// serialized and becomes visible again after a progression capacity upgrade.
	const int32 Capacity = GetInventoryCapacity();
	TArray<FJTSItemInstance> RestoredSlots;
	RestoredSlots.SetNum(Capacity);
	TArray<FJTSItemInstance> OverflowItems;
	for (int32 SavedSlotIndex = 0; SavedSlotIndex < NewSlots.Num(); ++SavedSlotIndex)
	{
		const FJTSItemInstance& SavedItem = NewSlots[SavedSlotIndex];
		if (SavedItem.IsEmpty())
		{
			continue;
		}

		if (!UJTSItemDefinitionLibrary::IsGameplayItemAvailable(SavedItem.ItemId))
		{
			continue;
		}
		const int32 StackLimit = GetEffectiveStackLimit(SavedItem.ItemId);
		const bool bSplitSavedStack = SavedItem.StackCount > StackLimit;
		int32 Remaining = SavedItem.StackCount;
		bool bPlacedFirstChunk = false;
		while (Remaining > 0)
		{
			FJTSItemInstance NormalizedItem = SavedItem;
			NormalizedItem.StackCount = FMath::Min(StackLimit, Remaining);
			NormalizedItem.RetainBlocks(SavedItem.StackCount - Remaining, NormalizedItem.StackCount);
			if (bSplitSavedStack || !NormalizedItem.InstanceId.IsValid())
			{
				NormalizedItem.InstanceId = FGuid::NewGuid();
			}

			if (!bPlacedFirstChunk && SavedSlotIndex < Capacity)
			{
				// Preserve existing visible item positions before placing split remainders.
				RestoredSlots[SavedSlotIndex] = NormalizedItem;
				bPlacedFirstChunk = true;
			}
			else
			{
				OverflowItems.Add(NormalizedItem);
			}
			Remaining -= NormalizedItem.StackCount;
		}
	}

	int32 PlacedOverflow = 0;
	for (FJTSItemInstance& Slot : RestoredSlots)
	{
		if (Slot.IsEmpty() && OverflowItems.IsValidIndex(PlacedOverflow))
		{
			Slot = OverflowItems[PlacedOverflow++];
		}
	}
	OverflowItems.RemoveAt(0, PlacedOverflow);
	RestoredSlots.Append(OverflowItems);
	ItemSlots = MoveTemp(RestoredSlots);
	FinalizeRestore();
}

void UJTSInventoryComponent::RestoreLegacyResources(const TArray<EJTSResourceType>& Resources)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}
	TArray<FJTSItemInstance> LegacyItems;
	for (const EJTSResourceType Resource : Resources)
	{
		LegacyItems.Add(UJTSItemDefinitionLibrary::MakeInstance(UJTSItemDefinitionLibrary::GetItemIdForResource(Resource)));
	}
	RestoreItems(LegacyItems, 0);
}

bool UJTSInventoryComponent::InsertIntoSlots(TArray<FJTSItemInstance>& InOutSlots, const FJTSItemInstance& Item, int32 Capacity, int32& OutRemaining) const
{
	OutRemaining = FMath::Max(0, Item.StackCount);
	const UJTSItemDefinition* const Definition = UJTSItemDefinitionLibrary::GetItemDefinition(this, Item.ItemId);
	if (!IsValid(Definition) || Item.IsEmpty() || Capacity <= 0)
	{
		return false;
	}
	InOutSlots.SetNum(FMath::Max(InOutSlots.Num(), Capacity));
	// Existing supplies count toward the limit across every stack, including restored inventory.
	const int32 ExcessSupply = FMath::Max(0, OutRemaining - GetRemainingSupplyCapacity(Item.ItemId));
	OutRemaining -= ExcessSupply;
	const int32 StackLimit = GetEffectiveStackLimit(Item.ItemId);
	const int32 QuickbarCapacity = FMath::Min(MaximumQuickbarSlots, Capacity);
	const bool bStackInQuickbarFirst = Item.ItemId == EJTSItemId::Vermicake;
	const bool bPreferQuickbar = Definition->IsHoldable()
		&& (!Definition->IsStackable() || Item.ItemId == EJTSItemId::MoonAntCorpse || bStackInQuickbarFirst);

	const auto StackIntoSlotRange = [&InOutSlots, &Item, &OutRemaining, StackLimit](int32 Start, int32 End)
	{
		for (int32 SlotIndex = Start; SlotIndex < End && OutRemaining > 0; ++SlotIndex)
		{
			FJTSItemInstance& Existing = InOutSlots[SlotIndex];
			if (!Existing.CanStackWith(Item) || Existing.StackCount >= StackLimit)
			{
				continue;
			}
			const int32 Added = FMath::Min(StackLimit - Existing.StackCount, OutRemaining);
			Existing.AppendBlocks(Item, Item.StackCount - OutRemaining, Added);
			Existing.StackCount += Added;
			for(FName Source:Item.ObservedPlanetIds) Existing.ObservedPlanetIds.AddUnique(Source);
			if(Item.SampleSpanCm>Existing.SampleSpanCm)
			{
				Existing.SampleSpanCm=Item.SampleSpanCm;
				Existing.SampleVisualVariant=Item.SampleVisualVariant;
				Existing.CorpsePartIndex=Item.CorpsePartIndex;
			}
			OutRemaining -= Added;
		}
	};

	if (Definition->IsStackable())
	{
		StackIntoSlotRange(0, bStackInQuickbarFirst ? QuickbarCapacity : Capacity);
	}
	auto FillEmptySlotRange = [&InOutSlots, &Item, &OutRemaining, StackLimit](const int32 StartIndex, const int32 EndIndex)
	{
		for (int32 SlotIndex = StartIndex; SlotIndex < EndIndex && OutRemaining > 0; ++SlotIndex)
		{
			if (!InOutSlots[SlotIndex].IsEmpty())
			{
				continue;
			}
			FJTSItemInstance NewItem = Item;
			NewItem.StackCount = FMath::Min(StackLimit, OutRemaining);
			NewItem.RetainBlocks(Item.StackCount - OutRemaining, NewItem.StackCount);
			if (!NewItem.InstanceId.IsValid() || NewItem.StackCount != Item.StackCount)
			{
				NewItem.InstanceId = FGuid::NewGuid();
			}
			InOutSlots[SlotIndex] = NewItem;
			OutRemaining -= NewItem.StackCount;
		}
	};

	// Combat/tools become immediately usable through the exposed quickbar. Stackable materials stay
	// out of those slots while normal inventory space exists, so a manual pickup never silently
	// hides a new tool. An empty selected slot is explicit player intent, so fill it first: the
	// inventory notification then refreshes the held-item visual without changing the player's
	// selected slot on their behalf.
	if (bPreferQuickbar)
	{
		const int32 PreferredQuickbarSlot = FMath::Clamp(GetSelectedQuickbarSlot(), 0, QuickbarCapacity - 1);
		FillEmptySlotRange(PreferredQuickbarSlot, PreferredQuickbarSlot + 1);
		FillEmptySlotRange(0, QuickbarCapacity);
		if (bStackInQuickbarFirst)
		{
			StackIntoSlotRange(QuickbarCapacity, Capacity);
		}
		FillEmptySlotRange(QuickbarCapacity, Capacity);
	}
	else
	{
		FillEmptySlotRange(QuickbarCapacity, Capacity);
		FillEmptySlotRange(0, QuickbarCapacity);
	}
	OutRemaining += ExcessSupply;
	return true;
}

void UJTSInventoryComponent::EnsureSlotCount()
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}
	const int32 Capacity = GetInventoryCapacity();
	if (ItemSlots.Num() < Capacity)
	{
		ItemSlots.SetNum(Capacity);
	}
	else if (ItemSlots.Num() > Capacity)
	{
		for (int32 SlotIndex = Capacity; SlotIndex < ItemSlots.Num(); ++SlotIndex)
		{
			// Compatibility overflow is intentionally retained until it is either made
			// visible by an expanded capacity or removed through the explicit safe
			// migration overflow path, preserved until progression grows capacity.
			if (!ItemSlots[SlotIndex].IsEmpty())
			{
				return;
			}
		}
		ItemSlots.SetNum(Capacity, EAllowShrinking::No);
	}
}

void UJTSInventoryComponent::NotifyInventoryChanged()
{
	OnInventoryChanged.Broadcast(GetUsedSlotCount(), GetInventoryCapacity());
}

void UJTSInventoryComponent::OnRep_ItemSlots()
{
	NotifyInventoryChanged();
}

void UJTSInventoryComponent::OnRep_SelectedQuickbarSlot()
{
	NotifyInventoryChanged();
}

void UJTSInventoryComponent::OnRep_QuickbarPageIndex()
{
	NotifyInventoryChanged();
}

void UJTSInventoryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UJTSInventoryComponent, ItemSlots);
	DOREPLIFETIME(UJTSInventoryComponent, SelectedQuickbarSlot);
	DOREPLIFETIME_CONDITION(UJTSInventoryComponent, QuickbarPageIndex, COND_OwnerOnly);
	DOREPLIFETIME(UJTSInventoryComponent, bWaistLampEquipped);
}

bool UJTSInventoryComponent::CanAddItemInstance(const FJTSItemInstance& Item) const
{
	if(Item.IsEmpty() || !UJTSItemDefinitionLibrary::IsGameplayItemAvailable(Item.ItemId)) return false;
	auto Simulated=ItemSlots; int32 Remaining=Item.StackCount;
	return InsertIntoSlots(Simulated,Item,GetInventoryCapacity(),Remaining) && Remaining==0;
}
