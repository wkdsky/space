// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "TimerManager.h"
#include "space/Components/JTSSpacecraftGroundProbeComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Core/JTSExpeditionTypes.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Items/JTSResourceTypes.h"
#include "space/World/JTSPlanetLandingTypes.h"

#include "JTSSpacecraftActor.generated.h"

class AJTSCharacter;
class AJTSPlayerState;
class UJTSStellarLootTable;
class UJTSMaterialProcessorComponent;
class UJTSShipDockComponent;
class UJTSStellarExchangeComponent;
class UJTSShipArmamentComponent;
class UJTSShipCabinCouplingComponent;
class UJTSShipScannerComponent;
class AJTSPlanetAnchor;
class AJTSPlanetLandingSite;
class AJTSPlanetSurfaceAnchor;
class AController;
class APlayerController;
class UBoxComponent;
class UCameraComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputComponent;
class UInputMappingContext;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class UPrimitiveComponent;
class USceneComponent;
class USphereComponent;
class USpringArmComponent;
class UStaticMeshComponent;
class UJTSSpacecraftFlightMovementComponent;
class UJTSSpacecraftInterferenceComponent;
class UJTSSpacecraftPresentationComponent;
class UJTSSpacecraftLandingSupportComponent;
class UJTSSpacecraftSurfaceEnvelopeComponent;
struct FHitResult;
struct FInputActionValue;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FOnShipResourcesChanged, int32, FuelCount, int32, WaterCount, int32, FoodCount);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnShipBoostStateChanged, bool, bIsBoosting);

/**
 * Receives player-carried resources and tracks the spacecraft's small Earth-stage inventory.
 */
UCLASS()
class SPACE_API AJTSSpacecraftActor : public APawn, public IInteractable
{
	GENERATED_BODY()

public:
	AJTSSpacecraftActor();
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ship|Cabin")
	TObjectPtr<USceneComponent> CabinAssemblyRoot;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ship|Cabin")
	TObjectPtr<UJTSShipCabinCouplingComponent> CabinCoupling;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ship|Scanner")
	TObjectPtr<UJTSShipScannerComponent> Scanner;

	/** Transfers all resources carried by a pawn into this spacecraft. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Resources")
	bool TryDepositResourcesFromPawn(APawn* InteractingPawn);

	/** Server-authoritative purchase backed by this ship's shared material storage. */
	EJTSShopPurchaseResult TryPurchase(AJTSCharacter* Player, EJTSItemId ItemId);
	/** Charges Rock/Ore/Organic from the shared storage and raises a locker weapon one body level, all or nothing. */
	bool TryUpgradeLockerWeapon(AJTSCharacter* Player, int32 SlotIndex, FGuid ExpectedToken);
	/** A repeated valid RequestId replays the stored result without charging or rolling again. */
	EJTSStellarRollResult TryRollStellarItem(AJTSCharacter* Player, FName& OutItemId, int32& OutSlotIndex,
		const FGuid& RequestId = FGuid());
	const UJTSStellarLootTable* GetStellarLootTable() const;
	/** Prototype terminal control: grant 100 of each ship resource after the normal server interaction check. */
	bool TryGrantDebugResources(AJTSCharacter* Player);
	/** Adds one of each configured core/attachment to free personal locker slots, excluding firmware. */
	bool TryGrantDebugStellarItems(AJTSCharacter* Player, int32& OutAddedCount, int32& OutRequestedCount);

	/** Boards a character that is currently inside the spacecraft trigger. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Boarding")
	bool TryBoardPlayer(APawn* InteractingPawn);

	/** Server-authoritative disembark; succeeds only while the boarded craft is parked. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Boarding")
	bool TryDisembarkPlayer(APawn* InteractingPawn);
	bool TryDisembarkPlayerForController(APlayerController* PlayerController);
	void ReleaseDepartingOccupant(AJTSPlayerState* Departing);

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	bool IsPlayerBoarded(const APawn* InteractingPawn) const;

	/**
	 * A boarded player may exit only while the craft is parked: Earth collection treats its static
	 * launch craft as parked, while SpaceWorld requires a completed real-planet landing.
	 */
	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	bool CanDisembarkPlayer(const APawn* InteractingPawn) const;

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	bool HasBoardedPlayer() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	AJTSCharacter* GetBoardedPlayer() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	const TArray<FJTSSpacecraftOccupantState>& GetOccupants() const { return Occupants; }

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	AJTSPlayerState* GetDriverPlayerState() const { return DriverPlayerState; }

	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	bool IsPawnInBoardingRange(const APawn* InteractingPawn) const;

	/** Center of the shared boarding/deposit/workshop interaction volume. */
	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	FVector GetBoardingInteractionCenter() const;

	/** Radius of the shared boarding/deposit/workshop interaction volume. */
	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	float GetBoardingInteractionRadius() const;

	/** Closest physical spacecraft-mesh bounds point used by camera-cone and LOS interaction targeting. */
	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	FVector GetBoardingInteractionTargetWorldLocation(const FVector& ReferenceLocation) const;

	/**
	 * Furthest physical hull projection from this actor's root in a world-space direction.
	 * Used to keep a disembarking character outside Blueprint-authored visual hulls, rather than
	 * relying on the smaller flight collision proxy.
	 */
	float GetExteriorHullSupportDistance(const FVector& WorldDirection) const;
	float GetSurfaceFlightFootprintRadius() const;
	UFUNCTION(BlueprintPure, Category = "Flight|Surface Envelope")
	UJTSSpacecraftSurfaceEnvelopeComponent* GetSurfaceEnvelopeComponent() const { return SurfaceEnvelopeComponent; }
	/** Called only by authoritative movement when a descent would cross the terrain envelope. */
	bool TryLandingAtEnvelopeBoundary();

	USceneComponent* GetBoardingPoint() const;
	USceneComponent* GetExitPoint() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	UJTSSpacecraftFlightMovementComponent* GetFlightMovementComponent() const;
	UFUNCTION(BlueprintPure, Category = "Ship|Interference")
	UJTSSpacecraftInterferenceComponent* GetInterferenceComponent() const { return InterferenceComponent; }

	UFUNCTION(BlueprintPure, Category = "Ship|Ground Probe")
	UJTSSpacecraftGroundProbeComponent* GetGroundProbeComponent() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Ground Probe")
	FJTSSpacecraftGroundInfo GetGroundInfo() const;

	/** Refreshes the independent ground probe. LandingManager supplies rule-specific probe lengths. */
	bool RefreshGroundInfo(AJTSPlanetAnchor* Planet, float MaxProbeDistance = 0.0f);

	UFUNCTION(BlueprintPure, Category = "Ship|Camera")
	USpringArmComponent* GetFlightCameraBoom() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Camera")
	UCameraComponent* GetFlightCamera() const;

	/** Ensures the ship uses its exterior driving camera rather than a cockpit/legacy camera component. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Camera")
	void ActivateFlightCameraThirdPerson();

	void EnsureFlightInputMapping();

	/** Adjusts the driving camera boom length. Positive wheel input zooms in. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Camera")
	void AdjustFlightCameraDistance(float ScrollAmount);

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	bool IsBoosting() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	float GetCurrentSpeed() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	FVector GetFlightVelocity() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	float GetSpeedNormalized() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	float GetThrottleNormalized() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	bool IsFlightAssistEnabled() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	float GetFlightSpeedLimit() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Camera")
	bool IsFlightFreeLooking() const { return bPilotFreeLook; }

	void SetPilotFreeLook(bool bHeld);
	float GetFlightLookSensitivity() const { return FlightCameraLookSensitivity; }
	FVector GetFlightViewPivot(const AJTSCharacter* Occupant) const;

	UJTSSpacecraftFlightMovementComponent* GetFlightMovement() const;

	/** Rear-nozzle strength for presentation. Local pilots read their own keys; everyone else reads the driver's replicated intent. */
	float GetPresentationMainThrottle() const;

	/** Belly-nozzle strength for presentation. Positive only while lift is commanded. */
	float GetPresentationLiftThrottle() const;

	/** Called by SpaceWorld after a target planet is selected. */
	void SetFlightTargetPlanet(class AJTSPlanetAnchor* Planet);

	/** Configures an independently spawned arrival craft to fly under a specific planet's gravity. */
	void InitializeForPlanetArrival(AJTSPlanetAnchor* Planet);

	/** Starts an explicit developer-authorized landing request. Flying itself never depends on LandingSite. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Landing")
	bool RequestLanding();

	/** Called only by AJTSPlanetLandingManager after Site-union and surface validation succeed. */
	bool BeginLandingAssist(const FJTSPlanetLandingValidationResult& ValidationResult, float DurationSeconds);

	/** Cancels a pending request/assist and returns the craft to normal Flying state. */
	void CancelLandingRequest(EJTSLandingValidationFailure Failure);

	UFUNCTION(BlueprintPure, Category = "Ship|Landing")
	EJTSSpacecraftFlightState GetFlightState() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Landing")
	bool IsLanded() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Landing")
	EJTSLandingValidationFailure GetLastLandingFailure() const;

	/** Concise status for the visible controlled-landing flow. */
	UFUNCTION(BlueprintPure, Category = "Ship|Landing")
	EJTSSpacecraftLandingAssistPhase GetLandingAssistPhase() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Landing")
	AJTSPlanetAnchor* GetLandedPlanet() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Flight")
	AJTSPlanetAnchor* GetFlightPlanet() const;

	/** Compatibility wrapper; authored transforms grant no permission. Queries terrain below this ship. */
	bool BeginAssistedLanding(const FTransform& LandingTransform, float DurationSeconds);

	/** Marks this persistent spacecraft as parked on one real gameplay planet and disables flight movement. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Surface")
	void SetGroundedPlanet(AJTSPlanetAnchor* InPlanetAnchor);

	/** Restores normal flight-component activation after leaving a parked real-planet surface. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Surface")
	void ClearGroundedPlanet();

	/** Starts the minimal SpaceWorld surface takeoff and hands travel-state progression to SpaceWorldManager. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Surface")
	bool BeginSurfaceTakeoff();
	UFUNCTION(BlueprintPure, Category="Ship|Docks")
	UJTSShipDockComponent* GetDockComponent() const { return DockComponent; }
	UFUNCTION(BlueprintPure, Category="Ship|Modules") UJTSStellarExchangeComponent* GetStellarExchange() const { return StellarExchange; }
	UFUNCTION(BlueprintPure, Category="Ship|Modules") UJTSShipArmamentComponent* GetArmament() const { return Armament; }

	UFUNCTION(BlueprintPure, Category = "Ship|Surface")
	AJTSPlanetAnchor* GetGroundedPlanet() const;

	UFUNCTION(BlueprintPure, Category = "Ship|Surface")
	bool IsGroundedOnPlanet() const;

	/** Places the ship above a resolved real-mesh surface frame. The transform's local Z is the impact normal. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Surface")
	bool SnapSpacecraftToSurfaceTransform(AJTSPlanetAnchor* InPlanetAnchor, const FTransform& SurfaceTransform);

	/** Resolves an authored anchor, then parks this ship on that real gameplay surface. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Surface")
	bool SnapSpacecraftToSurfaceAnchor(AJTSPlanetSurfaceAnchor* SurfaceAnchor);

	/** Tests the flight collision hull at a candidate landing transform without moving the ship. */
	bool CanOccupyLandingTransform(const FTransform& LandingTransform) const;
	bool CanTraverseLandingSegment(const FVector& Start, const FVector& End, const FQuat& Rotation, FHitResult* Contact = nullptr) const;
	/** Fixed-attitude, bounded recovery must reduce existing overlaps and hit no new obstacles. */
	bool CanRecoverFlightPenetration(const FVector& Delta, FVector* BlockingNormal = nullptr) const;

	UFUNCTION(BlueprintPure, Category = "Ship|Landing")
	UJTSSpacecraftLandingSupportComponent* GetLandingSupportComponent() const { return LandingSupportComponent; }

	bool IsLandingGearDeployed() const;
	/** Raises a surface-aligned candidate only as far as needed for the complete hull to clear terrain. */
	bool FindClearLandingTransform(
		const FTransform& DesiredLandingTransform,
		const FVector& SurfaceUp,
		float MaxClearanceAdjustment,
		FTransform& OutLandingTransform,
		float& OutClearanceAdjustment) const;

	/** Hull support distance plus configured ground clearance along the supplied surface-up direction. */
	float GetLandingCollisionClearance(const FVector& SurfaceUp) const;
	float GetLandingCollisionClearance() const;
	/** Computes hull support using the requested future ship orientation instead of the current flight attitude. */
	float GetLandingCollisionClearanceForRotation(const FQuat& ShipRotation, const FVector& SurfaceUp) const;

	/** Resolves the documented landed-ship respawn result through the PlanetLandingManager. */
	bool GetPlayerRespawnTransform(FJTSPlayerRespawnTransformResult& OutResult) const;
	bool GetTopRespawnTransform(FTransform& OutTransform) const;
	bool GetExitRespawnTransform(FTransform& OutTransform) const;

	float GetPlayerRespawnSearchRadius() const;
	float GetPlayerRespawnCapsuleRadius() const;
	float GetPlayerRespawnCapsuleHalfHeight() const;
	float GetPlayerRespawnClearance() const;

	/** Physical spacecraft mesh bounds, excluding render-only bounds expansion. */
	FBox GetResourceExclusionBounds() const;

	/** Physical bounds-top anchor shared by the world interaction prompt and Moon navigation marker. */
	UFUNCTION(BlueprintPure, Category = "Ship|Navigation")
	FVector GetNavigationMarkerWorldLocation() const;

	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual void Interact_Implementation(APawn* InteractingPawn) override;
	/** Shared server-side gate for actions exposed by the SpaceWorld ship terminal. */
	bool CanUseShipTerminal(APawn* InteractingPawn) const;
	UPrimitiveComponent* GetFlightCollisionComponent() const;
	/** Hull remains a hold-R boarding target; E belongs to the separate physical console. */
	virtual bool CanExecuteInteraction_Implementation(APawn* InteractingPawn) const override;

	/** Returns the amount of one resource type currently stored in the spacecraft. */
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	int32 GetResourceAmount(EJTSResourceType ResourceType) const;

	/** Exact fixed-point storage for processing. Integer gameplay costs preserve the remainder. */
	int64 GetResourceHalfUnits(EJTSResourceType ResourceType) const;
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	double GetResourceUnits(EJTSResourceType ResourceType) const { return GetResourceHalfUnits(ResourceType) * 0.5; }
	bool ApplyMaterialDeltas(const TMap<EJTSResourceType, int64>& Deltas);
	TArray<FJTSResourceAmount> ExportStorageSnapshot() const;
	void RestoreStorageSnapshot(const TArray<FJTSResourceAmount>& Snapshot);
	void PersistMaterialConfiguration() const { SavePersistentStorage(); }
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	UJTSMaterialProcessorComponent* GetMaterialProcessor() const { return MaterialProcessor; }

	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	bool HasResource(EJTSResourceType ResourceType, int32 ResourceAmount) const;

	/** Removes ResourceAmount units when the spacecraft has enough of the supplied resource. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Resources")
	bool TryConsumeResource(EJTSResourceType ResourceType, int32 ResourceAmount);

	/** Atomically removes a set of resource costs only when every amount is available. */
	bool TryConsumeResourceAmounts(const TMap<EJTSResourceType, int32>& ResourceAmounts);

	/** Returns the number of fuel resources currently stored in the spacecraft. */
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	int32 GetFuelCount() const;

	/** Returns the number of water resources currently stored in the spacecraft. */
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	int32 GetWaterCount() const;

	/** Returns the number of food resources currently stored in the spacecraft. */
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	int32 GetFoodCount() const;

	/** Returns the total number of resources currently stored in the spacecraft. */
	UFUNCTION(BlueprintPure, Category = "Ship|Resources")
	int32 GetTotalResourceCount() const;

	/** Adds each supplied resource to the matching spacecraft inventory count. */
	UFUNCTION(BlueprintCallable, Category = "Ship|Resources")
	bool DepositResources(const TArray<EJTSResourceType>& Resources);

	/** Adds the supplied resource amounts to unbounded spacecraft storage. */
	bool DepositResourceAmounts(const TMap<EJTSResourceType, int32>& ResourceAmounts);

	/** Returns the active spacecraft storage, keyed by resource type. */
	const TMap<EJTSResourceType, int32>& GetStorage() const;

	/** Server-only restore path used by UJTSExpeditionSubsystem after seamless travel. */
	void RestoreStorageFromExpedition(const TMap<EJTSResourceType, int32>& NewStorage);

	/** Restores the server-owned expedition snapshot once this ship becomes the active persistent runtime spacecraft. */
	void RestorePersistentStorage();

	/** Compatibility entry point for existing Moon surface code. */
	void RestoreStorageForMoonTravel();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Driver intent only. Server clamps and applies input to the authoritative movement component. */
	UFUNCTION(Server, Unreliable)
	void ServerSetFlightInput(const FJTSSpacecraftInputState& InputState);

	UFUNCTION(Server, Reliable)
	void ServerRequestSurfaceTakeoff();

	/** Driver-only request sent through the possessed spacecraft's owning connection. */
	UFUNCTION(Server, Reliable)
	void ServerRequestDisembark();

	/** The current driver gives up the seat without leaving the ship. The first later claim wins. */
	UFUNCTION(Server, Reliable)
	void ServerRelinquishDriverSeat();

	/** Driver toggles the nose beams. They only emit while the ship is flying. */
	UFUNCTION(Server, Reliable)
	void ServerToggleHeadlights();

	/** True when the driver has asked for the nose beams and the ship is in flight. */
	UFUNCTION(BlueprintPure, Category = "Ship|Presentation")
	bool AreHeadlightsOn() const;

	/** Server-side seat claim. Passengers call this through their own player controller. */
	bool TryClaimDriverSeat(APlayerController* RequestingController);

	/** Local driver hold progress for the HUD. Zero unless this machine is holding Q as the driver. */
	UFUNCTION(BlueprintPure, Category = "Ship|Boarding")
	float GetDriverRelinquishHoldProgress() const;

	/** Broadcast after a successful resource deposit. */
	UPROPERTY(BlueprintAssignable, Category = "Ship|Resources")
	FOnShipResourcesChanged OnShipResourcesChanged;

	/** Presentation hook for future thruster sound, VFX, and upgrade feedback. */
	UPROPERTY(BlueprintAssignable, Category = "Ship|Flight")
	FOnShipBoostStateChanged OnBoostStateChanged;

	bool ResolveWarpVisual(const class UJTSCompressedSpaceComponent* Space, bool bCruiseMode);
	uint8 GetFlightTeleportSerial() const { return FlightTeleportSerial; }

protected:
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void OnRep_Controller() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

	UFUNCTION()
	void HandleBoardingTriggerBeginOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex,
		bool bFromSweep,
		const FHitResult& SweepResult);

	UFUNCTION()
	void HandleBoardingTriggerEndOverlap(
		UPrimitiveComponent* OverlappedComponent,
		AActor* OtherActor,
		UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex);

	UFUNCTION()
	void HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase);

private:
#if WITH_DEV_AUTOMATION_TESTS
	friend class FJTSBoardingRegression;
	friend class FJTSLandedHeadlightsRegression;
	friend class FJTSHullCameraRegression;
	friend class FJTSFreeFlightResponse;
	friend class FJTSThirdPersonFlightRegression;
	friend class FJTSSurfaceAttitudeRegression;
	friend class FJTSNosePitchGuardRegression;
	friend class FJTSPredictiveTerrainAvoidanceRegression;
	friend class FJTSSpaceFlightFrameRegression;
	friend class FJTSInterplanetaryCruiseRegression;
	friend class FJTSAutomaticLandingRegression;
	friend class FJTSMarsLandingMapRegression;
#endif

	void InitializeFlightInput();
	void RegisterFlightInputMappingContext();
	void UnregisterFlightInputMappingContext();
	void FlightMoveForward(const FInputActionValue& Value);
	void FlightMoveRight(const FInputActionValue& Value);
	void FlightTurnAround(const FInputActionValue& Value);
	void FlightAscendStarted(const FInputActionValue& Value);
	void FlightMoveVertical(const FInputActionValue& Value);
	void FlightSteerYaw(const FInputActionValue& Value);
	void FlightSteerPitch(const FInputActionValue& Value);
	void FlightRoll(const FInputActionValue& Value);
	void FlightRecenterCamera(const FInputActionValue& Value);
	void FlightLookYaw(const FInputActionValue& Value);
	void FlightLookPitch(const FInputActionValue& Value);
	void FlightCameraZoom(const FInputActionValue& Value);
	void FlightBoostStarted(const FInputActionValue& Value);
	void FlightBoostStopped(const FInputActionValue& Value);
	void FlightHeadlightStarted(const FInputActionValue& Value);
	void FlightDisembarkStarted(const FInputActionValue& Value);
	void FlightDisembarkReleased(const FInputActionValue& Value);
	void FlightRelinquishDriverStarted(const FInputActionValue& Value);
	void FlightRelinquishDriverReleased(const FInputActionValue& Value);
	void CompleteDriverRelinquishHold();
	void CancelDriverRelinquishHold();
	void ProcessDeferredDisembarkRequest();
	void UpdateDisembarkInputGate();
	void InitializeFlightCameraDistance();
	void InitializeFlightCameraFrame();
	void UpdateFlightCamera(float DeltaSeconds);
	void UpdateFlightCameraFrame(float DeltaSeconds);
	void UpdateMouseFlightSteering(float DeltaSeconds);
	void ApplyFlightCameraLook(float YawDegrees, float PitchDegrees);
	FVector GetFlightReferenceUp() const;
	FVector GetFlightCameraForward(const FVector& ReferenceUp) const;
	bool RequestLandingInternal(bool bAllowControlledDescentCapture);

	void AbortLandingAssist();
	FTransform GetFlightCollisionTransformForSpacecraftTransform(const FTransform& SpacecraftTransform) const;
	void HandleAssistedLandingCompleted();
	void HandleAssistedLandingFailed(EJTSLandingValidationFailure Failure);
	void HandleAssistedLandingPhaseChanged(EJTSSpacecraftLandingAssistPhase NewPhase);
	void SubmitFlightInput(bool bHeartbeat = false);
	void ApplyFlightInputOnServer(const FJTSSpacecraftInputState& InputState);
	void SyncReplicatedStorage();
	void RebuildStorageFromReplicatedArray();
	AJTSCharacter* FindBoardedCharacterForPlayerState(const AJTSPlayerState* InPlayerState) const;
	bool IsPlayerStateOccupying(const AJTSPlayerState* InPlayerState) const;
	void RemoveOccupant(const AJTSPlayerState* InPlayerState);

	UFUNCTION()
	void OnRep_Storage();

	UFUNCTION()
	void OnRep_Occupants();

	UFUNCTION()
	void OnRep_FlightState();

	UFUNCTION()
	void HandleFlightBoostStateChanged(bool bIsBoosting);
	bool IsEarthCollectionActive() const;
	bool IsMoonExplorationActive() const;
	bool IsSpaceWorldSurfaceActive() const;
	bool IsSpaceWorldRuntimeActive() const;
	bool IsMoonSurfaceRuntimeActive() const;
	bool DepositPlayerResources(AJTSCharacter* Player);
	bool TryDepositPlayerMaterials(AJTSCharacter* Player);
	bool BuildShopCosts(EJTSItemId ItemId, TMap<EJTSResourceType, int32>& OutCosts) const;
	bool DeliverShopPurchase(AJTSCharacter* Player, const FJTSItemInstance& Item);
	void DepositResourcesFromOverlappingPlayers();
	/** Reconciles occupants once after all startup BeginPlay calls have completed. */
	void ReconcileInitialBoardingOverlaps();
	void SavePersistentStorage() const;
	void UpdateBoardingTriggerFromSpacecraftMeshBounds();
	void UpdateFlightCollisionFromSpacecraftMeshBounds();
	void ConfigureCollisionResponses();
	bool GetPhysicalSpacecraftMeshLocalBounds(FBox& OutLocalBounds) const;

	/** Collision root moved by the flight component with Sweep enabled. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Flight", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBoxComponent> FlightCollision;

	/** Non-visual transform root for existing spacecraft content. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> SceneRoot;

	/** Temporary visible primitive used until a spacecraft model is available. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> SpacecraftMesh;

	/** Dedicated arcade flight movement. It owns all velocity, damping, boost, and collision movement. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Flight", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSSpacecraftFlightMovementComponent> FlightMovementComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Interference", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSSpacecraftInterferenceComponent> InterferenceComponent;

	/** Surface-query component used by LandingAssist and Landed checks; it never moves the spacecraft. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Ground Probe", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSSpacecraftGroundProbeComponent> GroundProbeComponent;

	/** Blueprint-configured feet and terrain fit; no ownership of movement or arrival markers. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Landing", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSSpacecraftLandingSupportComponent> LandingSupportComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSSpacecraftSurfaceEnvelopeComponent> SurfaceEnvelopeComponent;

	/** Cosmetic gear fold and exhaust. It reads flight state and does not move the ship. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Presentation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSSpacecraftPresentationComponent> PresentationComponent;

	/** Dedicated driving boom whose rotation is maintained in the active planet-relative camera frame. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> FlightCameraBoom;

	/** Serialized compatibility alias for existing spacecraft Blueprints. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true", DeprecatedProperty, DeprecationMessage = "Use FlightCameraBoom."))
	TObjectPtr<USpringArmComponent> CameraBoom;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> FlightCamera;

	/** Pawn-only overlap volume used for automatic deposits and boarding. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USphereComponent> BoardingTrigger;

	/** Sizes the boarding/workshop trigger from the current physical spacecraft mesh instead of its legacy cube-era radius. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true"))
	bool bAutoSizeBoardingTriggerFromSpacecraftMesh = true;

	/** Extra distance beyond the physical mesh bounds accepted for boarding and Moon workshop use. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float BoardingProximityMargin = 80.0f;

	/** Retains the legacy minimum range for compact spacecraft while large meshes grow automatically. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0"))
	float BoardingTriggerMinimumRadius = 300.0f;

	/** Location where a boarded character is attached. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> BoardingPoint;

	/** Location where a character appears after disembarking. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USceneComponent> ExitPoint;

	/** Small visual clearance above the spacecraft mesh top for the navigation marker. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Navigation", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float NavigationMarkerHeightOffset = 20.0f;

	/** Small anti-z-fighting clearance above a real collision surface while this spacecraft is grounded. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Surface", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float ShipGroundClearance = 2.0f;

	/** Fits the flight proxy to the Blueprint-selected hull, including its offset and scale. */
	UPROPERTY(EditDefaultsOnly, Category = "Ship|Collision", meta = (AllowPrivateAccess = "true"))
	bool bAutoSizeFlightCollisionFromSpacecraftMesh = true;

	/** Search extent for a collision-safe respawn beside the landed spacecraft. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Respawn", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0"))
	float PlayerRespawnSearchRadius = 1200.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Respawn", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0"))
	float PlayerRespawnCapsuleRadius = 42.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Respawn", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0"))
	float PlayerRespawnCapsuleHalfHeight = 96.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Respawn", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float PlayerRespawnClearance = 20.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true", ClampMin = "30.0", ClampMax = "170.0"))
	float NormalFlightFOV = 90.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true", ClampMin = "30.0", ClampMax = "170.0"))
	float BoostFlightFOV = 100.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true", ClampMin = "0.1", UIMin = "0.1"))
	float FlightFOVInterpolationSpeed = 5.0f;

	/** Brief lens widening when the antigravity drive takes over. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "15.0"))
	float CruiseEngageFOVKick = 1.5f;

	/** Brief lens compression when conventional flight resumes near a planet. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "15.0"))
	float CruiseBrakeFOVKick = 1.5f;

	/** Camera trails the ship along its view axis when free travel engages; never adds tilt. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "150.0"))
	float CruiseEngageCameraPushback = 20.0f;

	/** Camera carries forward along its view axis when the ship brakes near a planet. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "150.0"))
	float CruiseBrakeCameraLurch = 20.0f;

	/** Blueprint-selected post-process material. Its WaveRadius and WarpStrength parameters refract the rendered scene. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> CruiseMediumDistortionMaterial;

	/** Maximum view-space refraction while crossing the 18 km medium boundary. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "0.04"))
	float CruiseMediumWarpStrength = 0.022f;

	/** Brief optical fringe on the refracted wave; zero restores the camera's configured value. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "3.0"))
	float CruiseMediumFringeIntensity = 1.2f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.01", UIMin = "0.01", UIMax = "0.2"))
	float CruiseTransitionFOVAttack = 0.16f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Transition", meta = (AllowPrivateAccess = "true", ClampMin = "0.05", UIMin = "0.1", UIMax = "1.0"))
	float CruiseTransitionFOVRelease = 0.55f;

	/** Exterior driving camera default. This is deliberately independent of the character's camera range. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Zoom", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "5000.0", UIMin = "800.0", UIMax = "3200.0"))
	float FlightCameraDefaultArmLength = 1800.0f;

	/** Keeps the craft below the sight line instead of locking it in the centre of the screen. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true"))
	FVector FlightCameraSocketOffset = FVector(0.0f, 0.0f, 300.0f);

	/** Dedicated exterior-camera pitch limits; player-character limits are never reused while driving. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true", ClampMin = "-89.0", ClampMax = "0.0", UIMin = "-89.0", UIMax = "0.0"))
	float FlightCameraPitchMin = -89.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "89.0", UIMin = "0.0", UIMax = "89.0"))
	float FlightCameraPitchMax = 89.0f;

	/** Multiplies raw mouse look for the exterior camera only. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Input", meta = (AllowPrivateAccess = "true", ClampMin = "0.001", ClampMax = "10.0", UIMin = "0.001", UIMax = "1.0"))
	float FlightCameraLookSensitivity = 0.18f;

	/** Camera lead before mouse steering reaches full turn input. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Input", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "10.0", UIMax = "60.0"))
	float FlightMouseSteerFullAngle = 19.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Input", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0", UIMax = "10.0"))
	float FlightMouseSteerDeadAngle = 0.65f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Input", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "30.0", UIMax = "85.0"))
	float FlightCoupledLookLimit = 65.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Input", meta = (AllowPrivateAccess = "true", ClampMin = "0.1", UIMin = "1.0", UIMax = "15.0"))
	float FlightCameraRecenterSpeed = 6.0f;

	/** High-response spring-arm damping removes visible mouse and replicated-movement stepping. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Input", meta = (AllowPrivateAccess = "true", ClampMin = "0.1", ClampMax = "60.0", UIMin = "1.0", UIMax = "40.0"))
	float FlightCameraRotationLagSpeed = 24.0f;

	/** Closest driving camera distance selectable with the mouse wheel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Zoom", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "3000.0", UIMin = "0.0", UIMax = "1600.0"))
	float FlightCameraMinArmLength = 1000.0f;

	/** Furthest driving camera distance selectable with the mouse wheel. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Zoom", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", ClampMax = "5000.0", UIMin = "900.0", UIMax = "3200.0"))
	float FlightCameraMaxArmLength = 3600.0f;

	/** Camera-boom change, in centimeters, for one mouse-wheel step. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Camera|Zoom", meta = (AllowPrivateAccess = "true", ClampMin = "1.0", UIMin = "1.0", UIMax = "500.0"))
	float FlightCameraZoomStep = 180.0f;

	/** Unbounded resource storage used by both Earth and Moon collection. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Resources", meta = (AllowPrivateAccess = "true"))
	TMap<EJTSResourceType, int32> Storage;

	UPROPERTY(VisibleAnywhere, Category = "Ship|Resources")
	TMap<EJTSResourceType, int32> StorageHalfUnitRemainders;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Resources", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSMaterialProcessorComponent> MaterialProcessor;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ship|Docks", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UJTSShipDockComponent> DockComponent;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ship|Modules", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UJTSStellarExchangeComponent> StellarExchange;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Ship|Modules", meta=(AllowPrivateAccess="true"))
	TObjectPtr<UJTSShipArmamentComponent> Armament;

	/** Assign the project-specific stellar catalog in BP_Spacecraft. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Shop", meta = (AllowPrivateAccess = "true"))
	TSoftObjectPtr<UJTSStellarLootTable> StellarLootTable;

	TMap<TWeakObjectPtr<AJTSPlayerState>, double> LastStellarRollTime;
	struct FPendingStellarReveal
	{
		TWeakObjectPtr<AJTSPlayerState> PlayerState;
		int32 SlotIndex = INDEX_NONE;
		FGuid SlotToken;
		FTimerHandle TimerHandle;
	};
	TArray<FPendingStellarReveal> PendingStellarReveals;
	void CompletePendingStellarReveal(FGuid SlotToken);

	UPROPERTY(ReplicatedUsing = OnRep_Storage, VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Resources", meta = (AllowPrivateAccess = "true"))
	TArray<FJTSResourceAmount> ReplicatedStorage;

	UPROPERTY(ReplicatedUsing = OnRep_Occupants, VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true"))
	TArray<FJTSSpacecraftOccupantState> Occupants;

	UPROPERTY(ReplicatedUsing = OnRep_Occupants, VisibleAnywhere, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSPlayerState> DriverPlayerState;

	/** Character currently attached to this spacecraft, if any. */
	UPROPERTY(Transient)
	TObjectPtr<AJTSCharacter> BoardedPlayer;

	/** Character currently inside the boarding trigger, if any. */
	UPROPERTY(Transient)
	TObjectPtr<AJTSCharacter> NearbyPlayer;

	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> FlightInputMappingContext;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightForwardAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightRightAction;

	/** T. Turn the nose toward the old tail within the current deck plane. */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightTurnAroundAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightVerticalAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightAscendAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightLookYawAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightLookPitchAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightSteerYawAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightSteerPitchAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightRollAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightRecenterCameraAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightCameraZoomAction;

	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightBoostAction;

	/** R exits a landed ship; the server also validates the exit location. */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightDisembarkAction;

	/** L, while flying. Turns the nose beams on or off. Landing forces them off. */
	UPROPERTY(Transient)
	TObjectPtr<UInputAction> FlightHeadlightAction;

	/** Driver's request. Presentation still keeps the beams dark while landed or landing. */
	UPROPERTY(ReplicatedUsing = OnRep_Headlights, VisibleInstanceOnly, Transient, Category = "Ship|Presentation")
	bool bHeadlightsRequested = false;

	UFUNCTION()
	void OnRep_Headlights();

	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> RegisteredFlightInputSubsystem;
	TWeakObjectPtr<UInputComponent> BoundFlightInputComponent;

	/** Transient real-planet parking state. Earth spacecraft leave this unset. */
	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Surface", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSPlanetAnchor> GroundedPlanet;

	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Surface", meta = (AllowPrivateAccess = "true"))
	bool bIsGroundedOnPlanet = false;

	/** Current departure/arrival planet. It supplies a radial frame only inside the shallow surface-flight band. */
	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Flight", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSPlanetAnchor> FlightPlanet;

	/** Fixed free-flight horizon captured at takeoff, replicated so every occupant uses the same control frame. */
	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Flight", meta = (AllowPrivateAccess = "true"))
	FVector FlightInertialReferenceUp = FVector::UpVector;

	/** Site whose accepted rule set produced the current landed state. Null for legacy surface snaps. */
	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Landing", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSPlanetLandingSite> ActiveLandingSite;

	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Landing", meta = (AllowPrivateAccess = "true"))
	EJTSSpacecraftFlightState FlightState = EJTSSpacecraftFlightState::Flying;

	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Landing", meta = (AllowPrivateAccess = "true"))
	EJTSLandingValidationFailure LastLandingFailure = EJTSLandingValidationFailure::None;

	UPROPERTY(ReplicatedUsing = OnRep_FlightState, VisibleInstanceOnly, BlueprintReadOnly, Transient, Category = "Ship|Landing", meta = (AllowPrivateAccess = "true"))
	EJTSSpacecraftLandingAssistPhase LandingAssistPhase = EJTSSpacecraftLandingAssistPhase::None;

	/** Driver forward throttle copied for remote exhaust. The owning pilot uses LocalFlightInput instead. */
	UPROPERTY(Replicated, Transient)
	float ReplicatedPresentationForward = 0.0f;

	/** Driver lift command copied for remote belly exhaust. */
	UPROPERTY(Replicated, Transient)
	float ReplicatedPresentationLift = 0.0f;

	UPROPERTY(Replicated)
	float ReplicatedAutoBank = 0.f;

	UPROPERTY(Replicated, Transient)
	bool bReplicatedPresentationBoost = false;

	UPROPERTY(Replicated, Transient)
	bool bReplicatedFlightAssistEnabled = true;

	UPROPERTY(Replicated, Transient)
	float ReplicatedFlightSpeedLimit = 1.0f;

	/** Serialized legacy setting; capture now occurs at the envelope crossing. */
	UPROPERTY(meta = (DeprecatedProperty, DeprecationMessage = "Landing capture is driven by the surface envelope."))
	float AutomaticLandingCheckInterval = 0.25f;

	/** Analog threshold below which downward lift is treated as a deliberate automatic-landing request. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Landing|Automatic", meta = (AllowPrivateAccess = "true", ClampMin = "0.05", ClampMax = "1.0", UIMin = "0.05", UIMax = "1.0"))
	float AutomaticLandingDescentInputThreshold = 0.5f;

	TWeakObjectPtr<AJTSPlanetLandingSite> PendingLandingSite;
	FTransform PendingLandingTransform = FTransform::Identity;
	float PendingLandingClearance = 0.0f;
	float CurrentFlightCameraArmLength = 0.0f;
	float SmoothedFlightBaseFOV = 0.0f;
	float FlightModeTransitionElapsed = 0.0f;
	float FlightModeTransitionStartKick = 0.0f;
	float FlightModeTransitionTargetKick = 0.0f;
	float CurrentFlightModeFOVKick = 0.0f;
	float FlightModeTransitionStartAxialOffset = 0.0f;
	float FlightModeTransitionTargetAxialOffset = 0.0f;
	float CurrentFlightModeAxialOffset = 0.0f;
	float MediumWaveStartRadius = 0.0f;
	float MediumWaveEndRadius = 0.0f;
	float CurrentMediumWaveRadius = 0.0f;
	float MediumWarpStartStrength = 0.0f;
	float MediumWarpPeakStrength = 0.0f;
	float CurrentMediumWarpStrength = 0.0f;
	float BaseFlightCameraFringeIntensity = 0.0f;
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> CruiseMediumDistortionInstance;
	TOptional<FQuat> SolarImpactView;
	FQuat FlightCameraAimRotation = FQuat::Identity;
	FQuat LastFlightCameraHullRotation = FQuat::Identity;
	float CameraAutoBank = 0.f;
	float CameraHullFollow = 1.f;
	float FlightCameraPullback = 0.f;
	float MouseLookIdleSeconds = 0.f;
	bool bMouseSteeringActive = false;
	float FlightKeyYaw = 0.0f;
	float FlightKeyPitch = 0.0f;
	float FlightInputSendElapsed = 0.0f;
	double LastFlightInputTimeSeconds = 0.0;
	bool bPilotFreeLook = false;
	bool bFlightCameraRecentering = false;
	bool bFlightModeTransitionInitialized = false;
	UPROPERTY(Replicated) uint8 FlightTeleportSerial = 0;
	uint8 LastWarpTeleport = 0;
	bool bWarpVisual = false;
	bool bWarpSampleValid = false;
	uint64 LastWarpFrame = MAX_uint64;
	bool bFlightCameraCruiseMode = false;
	bool bMediumWaveWithdrawing = false;
	bool bBaseFlightCameraFringeOverride = false;
	bool bDisembarkInputArmed = false;
	bool bDisembarkRequestPending = false;
	bool bDriverRelinquishHoldActive = false;
	double DriverRelinquishHoldStartTime = 0.0;
	FTimerHandle DriverRelinquishHoldTimerHandle;

	/** Seconds Q must be held before the current driver gives up the seat. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true", ClampMin = "0.2", UIMin = "0.2"))
	float DriverRelinquishHoldDuration = 0.65f;
	bool bAutomaticLandingDescentHeld = false;
	bool bAutomaticLandingBlockedUntilDescentReleased = false;

	bool bPersistedStorageRestoreAttempted = false;
	bool bFlightCameraDistanceInitialized = false;
	bool bFlightCameraFrameInitialized = false;
	FJTSSpacecraftInputState LocalFlightInput;
	FJTSSpacecraftInputState LastSubmittedFlightInput;
	bool bHasSubmittedFlightInput = false;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ship|Boarding", meta = (AllowPrivateAccess = "true", ClampMin = "1", ClampMax = "4"))
	int32 MaximumOccupants = 4;
};
