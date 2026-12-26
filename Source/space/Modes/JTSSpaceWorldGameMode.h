// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/World/JTSPlanetSurfaceGameplay.h"
#include "space/Items/JTSItemTypes.h"

#include "JTSSpaceWorldGameMode.generated.h"

class AJTSCharacter;
class AJTSPlanetLandingManager;
class AJTSPlanetAnchor;
class AJTSSpaceWorldManager;
class AJTSSpacecraftActor;
class APlayerController;
class AActor;

DECLARE_MULTICAST_DELEGATE_FourParams(FJTSOnSolarMelt, AJTSSpacecraftActor*, const FString&, double, const FVector&);

/**
 * Flow-layer entry point for persistent SpaceWorld gameplay.
 *
 * This class selects Blueprint-configured manager/vehicle classes and starts an arrival sequence.
 * It deliberately owns neither surface placement nor LandingSite validation: those responsibilities
 * live in AJTSPlanetLandingManager and AJTSPlanetLandingSite.
 */
UCLASS()
class SPACE_API AJTSSpaceWorldGameMode : public AJTSGameplayGameModeBase
{
	GENERATED_BODY()

public:
	AJTSSpaceWorldGameMode();
	FJTSOnSolarMelt OnSolarMelt;
	void HandleSolarMelt(AJTSSpacecraftActor* Ship, const FString& ExpeditionId, double ServerTime, const FVector& HitPoint);


	/** Called by AJTSCharacter when health reaches zero. Only a landed associated spacecraft permits respawn. */
	void HandlePlayerCharacterDeath(AJTSCharacter* Character);
	bool DebugTravelExpedition(AJTSPlayerController* Requester, AJTSPlanetAnchor* Planet);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void HandleStartingNewPlayer_Implementation(APlayerController* NewPlayer) override;

private:
	void FinishSolarExpedition(AJTSSpacecraftActor* Ship);
	AJTSSpaceWorldManager* FindOrCreateSpaceWorldManager();
	AJTSPlanetLandingManager* FindOrCreatePlanetLandingManager();
	void StartInitialLandingSequence(APlayerController* PlayerController);
	void HandleInitialLandingSequenceCompleted(
		APlayerController* PlayerController,
		AJTSPlanetAnchor* Planet,
		AJTSCharacter* Character,
		AJTSSpacecraftActor* Spacecraft);
	void HandleSpacecraftLanded(AJTSSpacecraftActor* Spacecraft, AJTSPlanetAnchor* Planet);
	void InitializeSurfaceExpeditionCrew(
		AJTSPlanetAnchor* Planet,
		AJTSSpacecraftActor* Spacecraft,
		APlayerController* FallbackController = nullptr);
	void ApplyConfiguredStartingItems(AJTSCharacter* Character, AJTSSpacecraftActor* Spacecraft);
	void InitializeSurfacePlayer(APlayerController* PlayerController, AJTSPlanetAnchor* Planet,
		AJTSCharacter* Character, AJTSSpacecraftActor* Spacecraft, bool bRestoreLoadout);
	const FJTSSurfaceGameplayControllerDefinition* FindSurfaceGameplayDefinition(const AJTSPlanetAnchor* Planet) const;
	AActor* FindOrSpawnSurfaceGameplayController(
		const FJTSSurfaceGameplayControllerDefinition& Definition,
		AJTSPlanetAnchor* Planet);

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Space World", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<AJTSSpaceWorldManager> SpaceWorldManagerClass;

	/** Blueprint-configurable runtime coordinator for arrival, LandingSite registry, and respawn queries. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Space World", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<AJTSPlanetLandingManager> PlanetLandingManagerClass;

	/** Default vehicle only; the server-owned expedition snapshot can restore the chosen class at runtime. */
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Space World|Arrival", meta = (AllowPrivateAccess = "true"))
	TSubclassOf<AJTSSpacecraftActor> SpacecraftClass;

	/** Optional server-side starter loadout. Project-specific item selection belongs in this Blueprint. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Space World|Loadout", meta = (AllowPrivateAccess = "true"))
	TArray<EJTSItemId> StartingItemIds;

	/** Optional PIE loadout. Gear beyond normal carrying capacity goes into the player's ship locker. */
	UPROPERTY(Config)
	TArray<EJTSItemId> EditorTestStartingItemIds;

	/** Per-planet gameplay classes and Data Assets. Blueprint owns all project-specific selection. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Space World|Surface Gameplay", meta = (AllowPrivateAccess = "true"))
	TArray<FJTSSurfaceGameplayControllerDefinition> SurfaceGameplayControllers;

	TWeakObjectPtr<AJTSSpaceWorldManager> SpaceWorldManager;
	TWeakObjectPtr<AJTSPlanetLandingManager> PlanetLandingManager;
	TSet<TWeakObjectPtr<APlayerController>> StartedLandingSequences;
	TMap<FName, TWeakObjectPtr<AActor>> ActiveSurfaceGameplayControllers;
	TSet<FName> InitializedSurfacePlanets;
};
