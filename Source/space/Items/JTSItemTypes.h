// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "space/Items/JTSResourceType.h"

#include "JTSItemTypes.generated.h"

/** Stable, save-friendly identity for a Jump to Space item definition. */
UENUM(BlueprintType)
enum class EJTSItemId : uint8
{
	None UMETA(DisplayName = "Empty"),
	Fuel UMETA(DisplayName = "Fuel"),
	Water UMETA(DisplayName = "Water"),
	Food UMETA(DisplayName = "Food"),
	Rock UMETA(DisplayName = "Rock"),
	Ore UMETA(DisplayName = "Ore"),
	MoonAntCorpse UMETA(DisplayName = "Moon Ant Corpse"),
	/** Retired test weapons. Values stay reserved so old saves deserialize; they are no longer obtainable. */
	Pickaxe UMETA(DisplayName = "Pickaxe"),
	/** Retired serialized value kept only so old saves/world assets can be safely ignored. */
	Backpack UMETA(Hidden),
	Knife UMETA(Hidden),
	Pistol UMETA(Hidden),
	MachineGun UMETA(Hidden),
	Axe UMETA(Hidden),
	/** Stable append-only identity for the long-range precision weapon. */
	Sniper UMETA(Hidden),
	/** White belt lamp. Worn at the waist, toggled with F from the quickbar. */
	WaistLamp UMETA(DisplayName = "Waist Lamp"),
	/** Serialized ice-axe value repurposed as dual pistols to preserve existing saves. */
	IceAxe UMETA(Hidden),
	/** Text-only stellar loot identity; the specific entry remains data driven. */
	StellarText UMETA(DisplayName = "Stellar Item"),
	/** Assembled from one core and its matching attachment in the ship locker. */
	StellarWeapon UMETA(DisplayName = "Stellar Weapon"),

	/** Normal weapon line. Append-only; each is upgradeable per instance. */
	ShortBlade UMETA(DisplayName = "Alloy Short Blade"),
	ShockPole UMETA(DisplayName = "Shock Pole"),
	PowerHammer UMETA(DisplayName = "Power Hammer"),
	RailPistol UMETA(DisplayName = "Rail Pistol"),
	AssaultRifle UMETA(DisplayName = "Assault Rifle"),
	Shotgun UMETA(DisplayName = "Shotgun"),
	RailSniper UMETA(DisplayName = "Rail Sniper"),
	HeavyMachineGun UMETA(DisplayName = "Heavy Machine Gun"),
	GrenadeLauncher UMETA(DisplayName = "Grenade Launcher"),
	ArcGun UMETA(DisplayName = "Arc Gun"),
	/** Append-only identity for material recovered from crystal-bearing rocks. */
	Crystal UMETA(DisplayName = "Crystal"),
	InorganicCarbon UMETA(DisplayName = "Inorganic Carbon"),
	ManufacturedPart UMETA(DisplayName = "Manufactured Part"),
	HighGradeAlloy UMETA(DisplayName = "High Grade Alloy"),
	PortableCommunicator UMETA(DisplayName = "Portable Communicator"),
	CombinerCoreModule UMETA(DisplayName = "Combiner Core Module"),
	Vermicake UMETA(DisplayName = "Vermicake"),
	ClimbingRope UMETA(DisplayName = "Climbing Rope"),
	WormKingPheromone UMETA(DisplayName = "蠕王信息素"),
	Fertilizer UMETA(DisplayName = "生物肥料"),
	NoctisEMP UMETA(DisplayName = "N1 EMP 爆弹"),
	EcoProbeSpade UMETA(DisplayName = "工兵探测铲")
};

/** Item behavior is composed from these capability bits instead of mutually exclusive item classes. */
UENUM(BlueprintType, meta = (Bitflags, UseEnumValuesAsMaskValuesInEditor = "true"))
enum class EJTSItemCapability : uint8
{
	None = 0 UMETA(Hidden),
	Holdable = 1 << 0 UMETA(DisplayName = "Holdable"),
	/** Retained as a serialized bit only; wearable equipment no longer exists. */
	Wearable = 1 << 1 UMETA(Hidden),
	Mining = 1 << 2 UMETA(DisplayName = "Mining"),
	MeleeOverride = 1 << 3 UMETA(DisplayName = "Melee Override"),
	RangedWeapon = 1 << 4 UMETA(DisplayName = "Ranged Weapon"),
	StackableResource = 1 << 5 UMETA(DisplayName = "Stackable Resource"),
	ShopPurchasable = 1 << 6 UMETA(DisplayName = "Shop Purchasable")
};
ENUM_CLASS_FLAGS(EJTSItemCapability);

/** Presentation and catalogue classification. A definition may also appear in secondary shop filters. */
UENUM(BlueprintType)
enum class EJTSItemCategory : uint8
{
	Resources UMETA(DisplayName = "Resources / Materials"),
	Weapons UMETA(DisplayName = "Weapons"),
	Mining UMETA(DisplayName = "Mining"),
	Utility UMETA(DisplayName = "Utility"),
	/** Retained for old data assets; new items are regular inventory items. */
	Wearables UMETA(Hidden)
};

/** Shop navigation category. All is deliberately a UI filter, not an item type. */
UENUM(BlueprintType)
enum class EJTSShopCategory : uint8
{
	All UMETA(DisplayName = "All"),
	Weapons UMETA(DisplayName = "Weapons"),
	Mining UMETA(DisplayName = "Mining"),
	Utility UMETA(DisplayName = "Utility"),
	Resources UMETA(DisplayName = "Resources / Materials"),
	/** Retained for old data assets; this shop filter is no longer exposed. */
	Wearables UMETA(Hidden)
};

/** Authoritative outcome returned to the requesting client after a shop transaction. */
UENUM(BlueprintType)
enum class EJTSShopPurchaseResult : uint8
{
	Succeeded UMETA(DisplayName = "Succeeded"),
	SucceededDropped UMETA(DisplayName = "Succeeded - Dropped"),
	InvalidItem UMETA(DisplayName = "Invalid Item"),
	InsufficientResources UMETA(DisplayName = "Insufficient Resources"),
	DeliveryFailed UMETA(DisplayName = "Delivery Failed"),
	InventoryFull UMETA(DisplayName = "Ship Locker Full")
};

UENUM(BlueprintType)
enum class EJTSStellarRollResult : uint8
{
	Succeeded,
	InventoryFull,
	InsufficientResources,
	NotAvailable,
	CoolingDown
};

/** Server-side log of one resolved roll request; a resend with the same RequestId replays it without a second charge. */
struct FJTSStellarRollRecord
{
	FGuid RequestId;
	EJTSStellarRollResult Result = EJTSStellarRollResult::NotAvailable;
	FName ItemId = NAME_None;
	int32 SlotIndex = INDEX_NONE;
};

/** Legacy serialized values from the retired wearable system. */
UENUM(BlueprintType)
enum class EJTSWearableSlot : uint8
{
	None UMETA(DisplayName = "None"),
	Backpack UMETA(Hidden),
	Body UMETA(Hidden),
	Head UMETA(Hidden),
	Accessory UMETA(Hidden)
};

UENUM(BlueprintType)
enum class EJTSCreatureLifeStage : uint8
{
	Adult,
	Juvenile
};

/** Runtime payload: definition identity stays data driven, while count/durability remain per-instance state. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSItemInstance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	EJTSItemId ItemId = EJTSItemId::None;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item", meta = (ClampMin = "0"))
	int32 StackCount = 0;

    // Exact block weights survive stacking, splitting, storage and travel.
    UPROPERTY() TArray<int32> BlockGrams;
    UPROPERTY() bool bAmberBlock = false;
    void AppendBlocks(const FJTSItemInstance& Source, int32 First, int32 Count)
    {
        if (ItemId != EJTSItemId::Vermicake) return;
        while (BlockGrams.Num() < StackCount) BlockGrams.Add(1000);
        for (int32 I = First; I < First + Count; ++I)
            BlockGrams.Add(Source.BlockGrams.IsValidIndex(I) ? Source.BlockGrams[I] : 1000);
        bAmberBlock = BlockGrams.ContainsByPredicate([](int32 G){ return G >= 2500; });
    }
    void RetainBlocks(int32 First, int32 Count)
    {
        if (ItemId != EJTSItemId::Vermicake) return;
        if (First > 0) BlockGrams.RemoveAt(0, FMath::Min(First, BlockGrams.Num()));
        BlockGrams.SetNum(FMath::Min(Count, BlockGrams.Num()));
        bAmberBlock = BlockGrams.ContainsByPredicate([](int32 G){ return G >= 2500; });
    }
    int32 FeedstockGrams() const
    {
        int32 Sum = 0;
        for (int32 I = 0; I < StackCount; ++I) Sum += BlockGrams.IsValidIndex(I) ? BlockGrams[I] : 1000;
        return Sum;
    }

	/** Negative means this item currently has no durability system enabled. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	float Durability = -1.0f;

	/** Kept even in v1 so future per-item state does not require replacing inventory serialization. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FGuid InstanceId;

	/** Set only for StellarText items so they survive quickbar transfers and saves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FName StellarItemId;

	/** Set for an assembled StellarWeapon; StellarItemId identifies its attachment. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FName StellarCoreId;

	/** Identity of the second physical item in a legacy combined weapon. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FGuid StellarAttachmentInstanceId;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	FText CustomDisplayName;

	/** Stellar core level (1..61). Meaningful for a core or an assembled weapon; the budget is level - 1. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item", meta = (ClampMin = "1", ClampMax = "61"))
	int32 StellarCoreLevel = 1;

	/** Six recorded attachment skill points (0..10 each). Empty means all zero. Never rewritten by scaling. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	TArray<uint8> StellarPoints;

	/** Normal-weapon body level (1..10). Each level grants four skill points and +12% base damage. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item", meta = (ClampMin = "1", ClampMax = "10"))
	int32 WeaponBodyLevel = 1;

	/** Normal-weapon skill points, six entries of 0..10 (empty = all zero). Spent from the body-level budget. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Item")
	TArray<uint8> WeaponPoints;

	/** Provenance follows actual samples, including stacks picked up before identification. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName SpecimenId;
	/** Server-recorded permits travel with this physical device through drops, lockers and saves. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> CredentialIds;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FName> ObservedPlanetIds;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float SampleSpanCm = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 SampleVisualVariant = 0;
	/** A partial handheld scan can leave this sample unidentified after its type is discovered. */
	UPROPERTY() bool bNeedsHandScan = false;
	/** Original creature geometry part. It changes presentation, never species/stack identity. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 CorpsePartIndex = INDEX_NONE;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) EJTSCreatureLifeStage CreatureLifeStage = EJTSCreatureLifeStage::Adult;

	bool IsBiologicalCorpse() const { return ItemId == EJTSItemId::MoonAntCorpse && !IsEmpty(); }

	bool IsStellar() const { return ItemId == EJTSItemId::StellarText || ItemId == EJTSItemId::StellarWeapon; }
	bool CanStackWith(const FJTSItemInstance& Other) const
	{
		if (IsEmpty() || Other.IsEmpty() || ItemId != Other.ItemId || SpecimenId != Other.SpecimenId) return false;
		if (ItemId == EJTSItemId::CombinerCoreModule || ItemId == EJTSItemId::EcoProbeSpade) return false;
		if (IsBiologicalCorpse() && CreatureLifeStage != Other.CreatureLifeStage) return false;
		if (CredentialIds != Other.CredentialIds || bNeedsHandScan != Other.bNeedsHandScan) return false;
		if (!IsStellar()) return true;
		if (StellarItemId != Other.StellarItemId || StellarCoreId != Other.StellarCoreId
			|| StellarCoreLevel != Other.StellarCoreLevel || Durability != Other.Durability) return false;
		for (int32 I=0; I<FMath::Max(StellarPoints.Num(),Other.StellarPoints.Num()); ++I)
			if ((StellarPoints.IsValidIndex(I)?StellarPoints[I]:0) != (Other.StellarPoints.IsValidIndex(I)?Other.StellarPoints[I]:0)) return false;
		return true;
	}
	static FString StackBadge(int32 Count)
	{
		if (Count >= 1 && Count <= 20) return FString::Chr(TCHAR(0x2460 + Count - 1));
		if (Count >= 21 && Count <= 35) return FString::Chr(TCHAR(0x3251 + Count - 21));
		if (Count >= 36 && Count <= 50) return FString::Chr(TCHAR(0x32b1 + Count - 36));
		return FString::Printf(TEXT("(%d)"),Count);
	}
	bool IsEmpty() const
	{
		return ItemId == EJTSItemId::None || StackCount <= 0
			|| (ItemId == EJTSItemId::StellarText && StellarItemId.IsNone())
			|| (ItemId == EJTSItemId::StellarWeapon && (StellarCoreId.IsNone() || StellarItemId.IsNone()));
	}
	void Clear()
	{
		ItemId = EJTSItemId::None;
		StackCount = 0;
		BlockGrams.Reset();
		bAmberBlock = false;
		Durability = -1.0f;
		InstanceId.Invalidate();
		StellarItemId = NAME_None;
		StellarCoreId = NAME_None;
		StellarAttachmentInstanceId.Invalidate();
		CustomDisplayName = FText::GetEmpty();
		StellarCoreLevel = 1;
		StellarPoints.Reset();
		WeaponBodyLevel = 1;
		WeaponPoints.Reset();
		ObservedPlanetIds.Reset(); SpecimenId=NAME_None; SampleSpanCm=0; SampleVisualVariant=0;
		bNeedsHandScan = false;
		CorpsePartIndex=INDEX_NONE;
		CreatureLifeStage = EJTSCreatureLifeStage::Adult;
		CredentialIds.Reset();
	}
};

/** A resource cost in the shared spacecraft / expedition wallet. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSItemCost
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost")
	EJTSResourceType ResourceType = EJTSResourceType::Rock;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Cost", meta = (ClampMin = "0"))
	int32 Amount = 0;
};
