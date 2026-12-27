// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "space/Items/JTSMaterialProcessingRecipes.h"
#include "space/UI/FrontEnd/JTSAvatarTypes.h"
#include "GameFramework/PlayerState.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Items/JTSShipLockerTypes.h"
#include "space/Items/JTSResourceTypes.h"
#include "space/Ships/JTSStellarExchangeTypes.h"

#include "space/Items/JTSDiscoveryTypes.h"
#include "space/Core/JTSBMBatteryState.h"
#include "space/Core/JTSBMRecyclerState.h"
#include "space/Core/JTSMineProgress.h"
#include "space/Core/JTSNoctisProgress.h"
#include "space/Planets/Mars/EcoBase/JTSMarsEcoTypes.h"
#include "JTSExpeditionTypes.generated.h"

class AJTSPlayerState;
class AJTSCharacter;
class AJTSSpacecraftActor;

/** The synchronized high-level phase of one shared expedition. */
UENUM(BlueprintType)
enum class EJTSGameplayPhase : uint8
{
	EarthCollection UMETA(DisplayName = "Earth Collection"),
	EarthCollectionFinished UMETA(DisplayName = "Earth Collection Finished"),
	Launching UMETA(DisplayName = "Launching"),
	EarthCaptureFailure UMETA(DisplayName = "Earth Capture Failure"),
	MoonArrivalSuccess UMETA(DisplayName = "Moon Arrival Success"),
	WaitingToStart UMETA(DisplayName = "Waiting To Start"),
	MoonExploration UMETA(DisplayName = "Moon Exploration"),
	SpaceFlight UMETA(DisplayName = "Space Flight"),
	SolarMelt UMETA(DisplayName = "Solar Melt")
};

UENUM(BlueprintType)
enum class EJTSFailureReason : uint8
{
	None UMETA(DisplayName = "None"),
	NoTimelyBoarding UMETA(DisplayName = "No Timely Boarding"),
	InsufficientFuel UMETA(DisplayName = "Insufficient Fuel"),
	NoSpacecraft UMETA(DisplayName = "No Spacecraft"),
	InvalidGameInstance UMETA(DisplayName = "Invalid Runtime State")
};

UENUM(BlueprintType)
enum class EJTSAvatarColor : uint8
{
	Blue UMETA(DisplayName = "Blue"),
	Orange UMETA(DisplayName = "Orange"),
	Green UMETA(DisplayName = "Green"),
	Purple UMETA(DisplayName = "Purple")
};

/** Discovery policy for a pre-launch lobby. Private expeditions remain joinable by code. */
UENUM(BlueprintType)
enum class EJTSLobbyVisibility : uint8
{
	Public UMETA(DisplayName = "Public"),
	Private UMETA(DisplayName = "Private")
};

UENUM(BlueprintType)
enum class EJTSPlayerExpeditionStatus : uint8
{
	InFrontEnd UMETA(DisplayName = "In Front End"),
	InLobby UMETA(DisplayName = "In Lobby"),
	Ready UMETA(DisplayName = "Ready"),
	Active UMETA(DisplayName = "Active"),
	Boarded UMETA(DisplayName = "Boarded"),
	Dead UMETA(DisplayName = "Dead"),
	Disconnected UMETA(DisplayName = "Disconnected")
};

UENUM(BlueprintType)
enum class EJTSSpacecraftSeatRole : uint8
{
	Passenger UMETA(DisplayName = "Passenger"),
	Driver UMETA(DisplayName = "Driver")
};

/** Replication-friendly resource inventory item. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSResourceAmount
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources")
	EJTSResourceType ResourceType = EJTSResourceType::Fuel;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources", meta = (ClampMin = "0"))
	int32 Amount = 0;

	/** Half-unit remainder used by spacecraft storage; old saves default to zero. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Resources", meta = (ClampMin = "0", ClampMax = "1"))
	int32 HalfUnitRemainder = 0;
};

/** Server-authoritative third-person flight intent submitted by the current driver. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSSpacecraftInputState
{
	GENERATED_BODY()

	/** Signed hull-forward thrust. */
	UPROPERTY()
	float MoveForward = 0.0f;

	/** Signed hull-right thrust. */
	UPROPERTY()
	float MoveRight = 0.0f;

	UPROPERTY()
	float Lift = 0.0f;

	/** Physical descend-key state survives landing input lock, so Space abort requires a real release. */
	UPROPERTY()
	bool bDescentKeyHeld = false;

	/** Hull yaw rate. Positive yaws to the ship's right. */
	UPROPERTY()
	float Yaw = 0.0f;

	/** Held turnaround command; separate from signed reverse thrust. */
	UPROPERTY()
	bool bTurnAround = false;

	/** Hull pitch rate from the steering keys. Positive pitches the nose away from the reference horizon. */
	UPROPERTY()
	float Pitch = 0.0f;

	/** Signed rotation about the ship's nose. */
	UPROPERTY()
	float Roll = 0.0f;

	/** When disabled, translation retains inertia after thrust is released. */
	UPROPERTY()
	bool bFlightAssistEnabled = true;

	/** Pilot-selected cap on commanded translation, from precision approach to full speed. */
	UPROPERTY()
	float SpeedLimit = 1.0f;

	UPROPERTY()
	bool bBoosting = false;

	UPROPERTY()
	bool bBraking = false;
};

/** A replicated seat assignment. The vehicle remains a single shared actor. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSSpacecraftOccupantState
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Ship")
	TObjectPtr<AJTSPlayerState> PlayerState = nullptr;

	/** Survives possession transfer: APawn::UnPossessed clears the character's PlayerState. */
	UPROPERTY(BlueprintReadOnly, Category = "Ship")
	TObjectPtr<AJTSCharacter> Character = nullptr;

	UPROPERTY(BlueprintReadOnly, Category = "Ship")
	EJTSSpacecraftSeatRole SeatRole = EJTSSpacecraftSeatRole::Passenger;
};

/** Durable player state used by the SaveGame snapshot. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSPlayerSnapshot
{
	GENERATED_BODY()
    UPROPERTY() FName InteriorZoneId;
    UPROPERTY() FVector InteriorLocalPosition=FVector::ZeroVector;
    UPROPERTY() FRotator InteriorLocalRotation=FRotator::ZeroRotator;

	UPROPERTY()
	FString PlayerId;

	UPROPERTY()
	FString DisplayName;

	UPROPERTY()
	EJTSAvatarColor AvatarColor = EJTSAvatarColor::Blue;
	UPROPERTY(EditAnywhere, BlueprintReadWrite, SaveGame) FJTSAvatarAppearance Appearance;

	UPROPERTY()
	float Health = 100.0f;

	UPROPERTY() float Satiety = 100.0f;
	UPROPERTY() float Hydration = 100.0f;
	UPROPERTY() uint8 NauseaSeverity = 0;

	UPROPERTY()
	TArray<FJTSResourceAmount> Inventory;

	/** v4 unified item-system snapshot. Tools, weapons, resources, and former equipment share these slots. */
	UPROPERTY()
	TArray<FJTSItemInstance> ItemInventory;

	/** Thirty terminal slots per player; separate from the character's carried inventory. */
	UPROPERTY()
	TArray<FJTSShipLockerSlot> ShipLockerSlots;

	/** Core kinds this player has ever rolled (drop-table history U). Absent in old saves, which start at zero. */
	UPROPERTY()
	TArray<FName> DiscoveredStellarCoreIds;

	/** Firmware units banked from consumed firmware items. */
	UPROPERTY()
	int32 StellarFirmwareUnits = 0;

	/** v5: nine independent stellar positions and one player-wide energy pool. */
	UPROPERTY()
	TArray<FJTSItemInstance> StellarLoadoutSlots;
	UPROPERTY()
	float StellarEnergy = 100.0f;

	/** Legacy v3 migration input only. New captures never write equipment into a separate container. */
	UPROPERTY()
	TArray<FJTSItemInstance> Wearables;

	UPROPERTY()
	int32 SelectedQuickbarSlot = 0;

	UPROPERTY()
	int32 ProgressionLevel = 1;

	UPROPERTY()
	int32 ExperienceInCurrentLevel = 0;

	UPROPERTY()
	int32 UnspentAbilityPoints = 0;

	UPROPERTY()
	int32 InventorySlotAbilityRank = 0;

	UPROPERTY()
	int32 StackLimitAbilityRank = 0;

	UPROPERTY()
	int32 RunSpeedAbilityRank = 0;

	UPROPERTY()
	int32 StaminaAbilityRank = 0;

	UPROPERTY()
	int32 CriticalChanceAbilityRank = 0;

	UPROPERTY()
	int32 HealthAbilityRank = 0;

	UPROPERTY()
	int32 DefenseAbilityRank = 0;
};

UENUM()
enum class EJTSSolarBand : uint8 { Safe, Warning, Scorch, Melt };

USTRUCT()
struct FJTSSolarHeatState
{
	GENERATED_BODY()
	UPROPERTY() EJTSSolarBand Band = EJTSSolarBand::Safe;
	UPROPERTY() double ServerTime = 0.;
	UPROPERTY() FVector HitPoint = FVector::ZeroVector;
	// Published with the hit, so a restored timestamp cannot replay on a new world clock.
	UPROPERTY() bool bRestored = false;
	static constexpr double SwallowDuration = 3.5;
	double SwallowSeconds(double Now) const
	{
		return bRestored ? SwallowDuration : FMath::Clamp(Now - ServerTime, 0., SwallowDuration);
	}
	bool IsTerminal() const { return Band == EJTSSolarBand::Melt; }
};

/** Cross-level snapshot owned by the authoritative expedition subsystem, never by a client GameInstance. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSExpeditionSnapshot
{
	GENERATED_BODY()
    UPROPERTY() bool bHasSpacecraftHull=false;
    UPROPERTY() float SpacecraftHull=0;

	UPROPERTY()
	FString ExpeditionId;

	/** Host-owned display metadata. It lives with the expedition snapshot, not client preferences. */
	UPROPERTY()
	FString DisplayName;

	/** One-based UI slot number. Four slots are currently exposed by the front end. */
	UPROPERTY()
	int32 SaveSlot = INDEX_NONE;

	UPROPERTY()
	FString CurrentMapPackage;

	UPROPERTY()
	FString CurrentPlanetId;

	UPROPERTY()
	EJTSGameplayPhase GameplayPhase = EJTSGameplayPhase::WaitingToStart;

	/** Optional human-facing checkpoint label for save selection and future chapter resumes. */
	UPROPERTY()
	FString CurrentCheckpoint;

	UPROPERTY()
	TSoftClassPtr<AJTSSpacecraftActor> SpacecraftClass;

	UPROPERTY()
	TArray<FJTSResourceAmount> SpacecraftStorage;

	UPROPERTY()
	FJTSMaterialGraph MaterialProcessingGraph;
	/** Explicit flag distinguishes a valid empty loadout from a pre-dock save. */
	UPROPERTY() TArray<FJTSItemInstance> CommunicatorSlots;
	UPROPERTY() bool bHasShipDockLoadout = false;
	UPROPERTY() TArray<FJTSAnalyzedTypeRecord> AnalyzedTypes;
	UPROPERTY() FJTSStoredAnalysisSample AnalysisSample;
	UPROPERTY() TArray<FJTSItemInstance> ScannerCargo;
	UPROPERTY() TArray<FName> InstalledShipDockIds;
	UPROPERTY() FJTSStellarExchangeSnapshot StellarExchange;

	UPROPERTY()
	TArray<FJTSPlayerSnapshot> Players;

	/** Monotonic per-expedition entrance tombstones; absent in older saves means intact. */
	UPROPERTY()
	TSet<FName> BlockedEntranceIds;

	/** Shared progression, separate from every player's ordinary inventory. */
	UPROPERTY()
	TSet<FName> ImportantItemIds;

	/** Recover unclaimed loot after loading without respawning its boss. */
	UPROPERTY()
	TSet<FName> DefeatedEncounterIds;
	/** A released wave's retired slots, keyed by the director's stable ID. */
	UPROPERTY() TMap<FName, int32> BreachSwarmDefeatedSlots;
	UPROPERTY() FJTSMineProgress Mine;
	UPROPERTY() FJTSNoctisProgress Noctis;
	UPROPERTY() TSet<FName> LoadedCoordinateIds;
	UPROPERTY() TSet<FName> FacilityFlagIds;
	UPROPERTY() FJTSEcoSave EcoBase;
	/** Restore old chip saves without granting any unclaimed NX terminals. */
	void RefreshMineAuthority()
	{
		if (ImportantItemIds.Contains(FJTSMineProgress::LogisticsChip()))
			FacilityFlagIds.Add(FJTSMineProgress::AuthFlag(0));
		Mine.AuthorityMask = 0;
		for (int32 I = 0; I < 4; ++I)
		{
			if (!FacilityFlagIds.Contains(FJTSMineProgress::AuthFlag(I))) continue;
			Mine.AuthorityMask |= uint8(1u << I);
			if (I > 0) FacilityFlagIds.Add(FJTSMineProgress::ZoneTag(I));
		}
	}
	UPROPERTY() FJTSBMBatteryState MarsBMBattery;
	UPROPERTY() TMap<FName, FJTSBMRecyclerState> BMRecyclers;
	/** Communicators left in aggregation cradles, keyed by their authored grant ID. */
	UPROPERTY() TMap<FName, FJTSItemInstance> AggregationDockedItems;
	UPROPERTY() TSet<FName> ReadLogIds;
	UPROPERTY() TSet<FName> MerchantStateIds;

	/** UTC ticks written by the authoritative host whenever this snapshot is persisted. */
	UPROPERTY()
	int64 SavedUtcTicks = 0;

	/** Mirrors SavedUtcTicks with a UI-oriented name for old and new save readers. */
	UPROPERTY()
	int64 LastPlayedUtcTicks = 0;

	/** Accumulated host-authoritative expedition time. */
	UPROPERTY()
	double PlaytimeSeconds = 0.0;

	UPROPERTY()
	int32 SaveVersion = 5;
	UPROPERTY() FJTSSolarHeatState SolarHeat;
};

/** Read-only front-end projection of a host-owned expedition save. */
USTRUCT(BlueprintType)
struct SPACE_API FJTSExpeditionSaveSummary
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	bool bOccupied = false;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	int32 SaveSlot = INDEX_NONE;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	FString ExpeditionId;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	FString DisplayName;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	FString CurrentPlanet;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	FString CurrentCheckpoint;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	EJTSGameplayPhase CurrentPhase = EJTSGameplayPhase::WaitingToStart;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	int64 LastPlayedUtcTicks = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	double PlaytimeSeconds = 0.0;

	UPROPERTY(BlueprintReadOnly, Category = "Expedition Save")
	int32 SaveVersion = 5;
};
