// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "TimerManager.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Items/JTSMaterialProcessingRecipes.h"
#include "space/Player/JTSPlayerProgressionTypes.h"

#include "JTSPlayerController.generated.h"

class AJTSCharacter;
class AJTSPlayerState;
class AJTSSpacecraftActor;
class AJTSShipDockActor;
class UJTSPreLaunchLobbyWidget;
class UJTSInventoryQuantityDialogWidget;
class UJTSShopWidget;
class UJTSShipScannerComponent;
class UUserWidget;
struct FInputKeyEventArgs;

/**
 * Native player controller for third-person Jump to Space gameplay.
 */
UCLASS(Config = Game)
class SPACE_API AJTSPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AJTSPlayerController();
	AJTSCharacter* ResolveExpeditionCharacter() const;
	UFUNCTION(Server, Reliable)
	void ServerRequestMaterialProcessing(AJTSSpacecraftActor* Spacecraft, const FJTSMaterialGraph& Graph, bool bExecute);
	UFUNCTION(Client, Reliable)
	void ClientReceiveMaterialProcessingResult(bool bSucceeded, const FString& Message);
	UFUNCTION(Client, Reliable) void ClientShowExpeditionNotice(const FText& Message);
	UFUNCTION(Client, Reliable) void ClientShowBMShopUnlocks();
	UFUNCTION(Client, Reliable) void ClientReadFacilityUpdate(const FString& UpdateKey);
	// Local to this player and expedition. Never included in the host snapshot.
	TSet<FString> ReadFacilityUpdates;
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnFacilityRead, const FString&);
	FOnFacilityRead OnFacilityRead;
	UFUNCTION(Client, Reliable) void ClientPlayExpeditionSound(class USoundBase* Sound);
	void ShowExpeditionNotice(const FText& Message, float VerticalAnchor = 1.f / 3.f);

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void StartGame();

	/** Toggles this local player's ready state through a validated server RPC. */
	UFUNCTION(BlueprintCallable, Category = "Multiplayer|Lobby")
	void RequestSetReady();

	UFUNCTION(BlueprintCallable, Category = "Multiplayer|Lobby")
	void RequestAvatarColor(EJTSAvatarColor NewColor);
	UFUNCTION(Server, Reliable) void ServerSetAppearance(FJTSAvatarAppearance Appearance);
	UFUNCTION(Server, Reliable) void ServerSetDisplayName(const FString& DisplayName);

	UFUNCTION(BlueprintCallable, Category = "Multiplayer|Lobby")
	void RequestCloseJoining();

	UFUNCTION(BlueprintCallable, Category = "Multiplayer|Lobby")
	void RequestSetJoiningOpen(bool bOpen);

	UFUNCTION(BlueprintCallable, Category = "Multiplayer|Lobby")
	void RequestKickPlayer(AJTSPlayerState* TargetPlayerState);

	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void ServerSetAvatarColor(EJTSAvatarColor NewColor);

	UFUNCTION(Server, Reliable)
	void ServerRequestStartExpedition();

	UFUNCTION(Server, Reliable)
	void ServerRequestCloseJoining();

	UFUNCTION(Server, Reliable)
	void ServerRequestSetJoiningOpen(bool bOpen);

	UFUNCTION(Server, Reliable)
	void ServerRequestKickPlayer(AJTSPlayerState* TargetPlayerState);

	/** Server notification used when a listen host terminates the expedition; no host migration is attempted. */
	UFUNCTION(Client, Reliable)
	void ClientHostLeftExpedition();

	UFUNCTION(Server, Reliable)
	void ServerRequestBoardSpacecraft(AJTSSpacecraftActor* Spacecraft);

	UFUNCTION(Server, Reliable)
	void ServerRequestDisembarkSpacecraft(AJTSSpacecraftActor* Spacecraft);

	/** Boarded passenger claims an empty driver seat. The server accepts the first valid request. */
	UFUNCTION(Server, Reliable)
	void ServerRequestClaimDriverSeat(AJTSSpacecraftActor* Spacecraft);

	/** Ship-owned shop RPC. The server validates ship range, shared materials, and delivery. */
	UFUNCTION(Server, Reliable)
	void ServerRequestShopPurchase(AJTSSpacecraftActor* Spacecraft, EJTSItemId ItemId);

	UFUNCTION(Server, Reliable)
	void ServerRequestStellarRoll(AJTSSpacecraftActor* Spacecraft, FGuid RequestId);
	UFUNCTION(Server, Reliable) void ServerClaimSharedStellarPrize(AJTSSpacecraftActor* Spacecraft, FGuid Token);

	UFUNCTION(Client, Reliable)
	void ClientReceiveStellarRollResult(EJTSStellarRollResult Result, FName ItemId, int32 SlotIndex);

	UFUNCTION(Server, Reliable)
	void ServerDeleteShipLockerSlot(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken);

	UFUNCTION(Server, Reliable)
	void ServerTakeShipLockerSlot(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken);

	UFUNCTION(Server, Reliable)
	void ServerMoveShipLockerSlot(AJTSSpacecraftActor* Spacecraft, int32 FromSlotIndex,
		FGuid ExpectedFromToken, int32 ToSlotIndex, FGuid ExpectedToToken);

	UFUNCTION(Client, Reliable)
	void ClientReceiveShipLockerMoveResult(bool bSucceeded);

	UFUNCTION(Server, Reliable)
	void ServerCombineStellarSlots(AJTSSpacecraftActor* Spacecraft, int32 CoreSlotIndex,
		FGuid ExpectedCoreToken, FGuid ExpectedAttachmentToken);

	UFUNCTION(Client, Reliable)
	void ClientReceiveStellarCombineResult(bool bSucceeded);

	/** Records the six attachment skill points on a locker slot. The server enforces ownership and core budget. */
	UFUNCTION(Server, Reliable)
	void ServerApplyStellarPoints(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken, const TArray<uint8>& Points);

	UFUNCTION(Server, Reliable)
	void ServerUpgradeStellarCore(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken);

	UFUNCTION(Client, Reliable)
	void ClientReceiveStellarProgressionResult(bool bUpgrade, bool bSucceeded);

	/** Normal-weapon skill points (free to respin) and body-level upgrade (paid from ship storage). */
	UFUNCTION(Server, Reliable)
	void ServerApplyWeaponPoints(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken, const TArray<uint8>& Points);

	UFUNCTION(Server, Reliable)
	void ServerUpgradeWeaponBody(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken);

	UFUNCTION(Client, Reliable)
	void ClientReceiveWeaponUpgradeResult(bool bUpgrade, bool bSucceeded);

	UFUNCTION(Server, Reliable)
	void ServerExchangeShipLockerWithCarriedSlot(AJTSSpacecraftActor* Spacecraft, int32 LockerSlotIndex,
		FGuid ExpectedLockerToken, int32 CarriedSlotIndex, FGuid ExpectedCarriedInstanceId);

	UFUNCTION(Client, Reliable)
	void ClientReceiveShipLockerExchangeResult(bool bSucceeded);

	UFUNCTION(Server, Reliable)
	void ServerStoreCarriedItemInShipLocker(AJTSSpacecraftActor* Spacecraft, int32 CarriedSlotIndex, FGuid ExpectedInstanceId, int32 LockerSlotIndex);

	UFUNCTION(Server, Reliable)
	void ServerDestroyCarriedItemAtShip(AJTSSpacecraftActor* Spacecraft, int32 CarriedSlotIndex, FGuid ExpectedInstanceId);

	UFUNCTION(Client, Reliable)
	void ClientReceiveCarriedShipActionResult(bool bSucceeded, bool bStored);

	UFUNCTION(Client, Reliable)
	void ClientReceiveShipLockerActionResult(bool bSucceeded, bool bTakeAction);

	UFUNCTION(Server, Reliable)
	void ServerRequestShopDebugResources(AJTSSpacecraftActor* Spacecraft);

	UFUNCTION(Server, Reliable)
	void ServerRequestDebugStellarItems(AJTSSpacecraftActor* Spacecraft);

	UFUNCTION(Client, Reliable)
	void ClientReceiveDebugStellarItemsResult(bool bAvailable, int32 AddedCount, int32 RequestedCount);

	UFUNCTION(Server, Reliable)
	void ServerRequestDebugAbilityLevels(AJTSSpacecraftActor* Spacecraft);

	UFUNCTION(Client, Reliable)
	void ClientReceiveShopPurchaseResult(EJTSShopPurchaseResult Result);

	UFUNCTION(Client, Reliable)
	void ClientOpenSpaceShop(AJTSSpacecraftActor* Spacecraft);
	UFUNCTION(Client, Reliable)
	void ClientOpenShipDock(AJTSShipDockActor* Dock);

	/** Server-authoritative execution for a quantity selected in the local drop/destroy dialog. */
	UFUNCTION(Server, Reliable)
	void ServerRequestInventoryQuantityAction(int32 SlotIndex, int32 Quantity, bool bDestroy);

	/** Commits all pending ability ranks in one irreversible, server-validated transaction. */
	UFUNCTION(Server, Reliable)
	void ServerCommitAbilityAllocation(FJTSAbilityAllocation Allocation);

	UFUNCTION(Client, Reliable)
	void ClientReceiveAbilityAllocationResult(bool bSucceeded);

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void RestartCurrentLevel();

	UFUNCTION(BlueprintCallable, Category = "Menu")
	void QuitGame();

	/** Returns to the configured project GameDefaultMap, which contains the existing start flow. */
	UFUNCTION(BlueprintCallable, Category = "Menu")
	void ReturnToMainMenu();

	/** Applies the unpaused game-only input mode used by Earth collection. */
	void ApplyEarthCollectionInputMode();

	/** Applies the equivalent unpaused game-only mode for the persistent space-world prototype. */
	void ApplySpaceWorldInputMode();

	/** Explicitly uses the possessed spacecraft's FlightCamera rather than retaining the character view target. */
	UFUNCTION(BlueprintCallable, Category = "Spacecraft|Camera")
	void SetSpacecraftCameraViewTarget(AJTSSpacecraftActor* Spacecraft);

	/** Restores the character's own camera after a grounded spacecraft disembark. */
	UFUNCTION(BlueprintCallable, Category = "Spacecraft|Camera")
	void RestoreCharacterCameraViewTarget(AJTSCharacter* CharacterPawn);

	/** Shared look preference used by character and spacecraft mouse-pitch input. */
	UFUNCTION(BlueprintPure, Category = "Player|Input")
	bool IsLookYAxisInverted() const;

	/** Opens the local Moon workshop and switches input to a click-capable modal mode. */
	void OpenMoonShop(AJTSCharacter* InPlayer);
	void CloseMoonShop();
	bool IsMoonShopOpen() const;

	void OpenSpaceShop(AJTSSpacecraftActor* Spacecraft, AJTSShipDockActor* Dock = nullptr);
	void CloseSpaceShop();
	UFUNCTION(Client,Reliable) void ClientReadDocument(class UJTSReadableDocumentData* Document);
    void CloseReadableDocument();
	bool IsSpaceShopOpen() const;
	void DropStellarItemInSpaceShop(const FVector2D& ScreenPosition, int32 StellarIndex, FGuid ExpectedId);
	int32 GetStellarSlotAtScreenPosition(const FVector2D& ScreenPosition) const;
	void OpenStellarItemDialog(class UJTSStellarAttachmentDialog* Dialog);
	void HandleStellarItemDialogClosed();
	bool IsStellarItemDialogOpen() const;
	void SetInventoryArrangementMode(bool bEnabled);
	bool IsInventoryArrangementMode() const { return bInventoryArrangementMode; }
	bool CanArrangeInventoryWithCursor() const;
	void SetStellarItemDragging(bool bDragging) { bStellarItemDragging = bDragging; }
	bool IsStellarItemDragging() const { return bStellarItemDragging; }

	void UpdateShipCarriedDragPreview(const FVector2D& ScreenPosition, const FString& ItemLabel, bool bVisible);
	void UpdateShipCarriedDragPreview(const FVector2D& ScreenPosition, const FString& ItemLabel, bool bVisible, int32 DraggedSlot);
	bool TryPlaceInShipScanZone(const FVector2D& ScreenPosition, int32 Slot, FGuid ExpectedId);

	UFUNCTION(Server,Reliable) void ServerPlaceShipScanSample(AJTSSpacecraftActor* Ship,int32 Slot,FGuid ExpectedId);
	UFUNCTION(Server,Reliable) void ServerRetrieveScannerCargo(AJTSSpacecraftActor* Ship,int32 Slot,FGuid ExpectedId);
	UFUNCTION(Client,Reliable) void ClientAnalysisFeedback(const FText& Message);
	bool TryRouteCarriedItemDrop(const FVector2D& ScreenPosition, int32 CarriedSlotIndex, FGuid ExpectedInstanceId);
	bool IsOverCarriedQuickbar(const FVector2D& ScreenPosition) const;
	int32 GetCarriedQuickbarSlotAtPosition(const FVector2D& ScreenPosition) const;

	/** Opens a keyboard-and-wheel quantity selector for the currently owned item stack. */
	void OpenInventoryQuantityDialog(int32 SlotIndex, bool bDestroy);
	void CloseInventoryQuantityDialog();
	bool IsInventoryQuantityDialogOpen() const;

	/** Opens the gameplay pause menu and applies paused UI-only input. */
	void OpenGameMenu();
	void CloseGameMenu();
	bool IsGameMenuOpen() const;
	void RestoreGameplayInputAfterModal();

	UFUNCTION(Server, Reliable)
	void ServerRequestDebugPlanet(FName PlanetId, bool bSetDefault);
	UFUNCTION(Server, Reliable)
	void ServerRequestDebugAccessPermit(FName PermitId);
	UFUNCTION(Server, Reliable)
	void ServerSetDebugNavigationCoordinate(FName CoordinateId, bool bShow);
	UFUNCTION(Server, Reliable)
	void ServerRequestDebugStageShortcut(FName ShortcutId);
	UFUNCTION(Server, Reliable)
	void ServerRequestDebugMaxAbilities();
	UFUNCTION(Server, Reliable)
	void ServerRequestDebugMarsBMUpgradePoint();
	static constexpr int32 DebugVermicakeDeltas[] = {10, 100, -10, -100};
	UFUNCTION(Server, Reliable)
	void ServerRequestDebugVermicake(int32 Delta);
	UFUNCTION(Server, Reliable)
	void ServerRequestDebugReturnToShip();

	/** Own-player debug intent; the server requires enabled development controls. */
	UFUNCTION(Server, Reliable)
	void ServerSetDebugInvulnerable(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Debug")
	bool IsDebugInvulnerable() const { return bDebugInvulnerable; }

	/** Own-player outgoing damage only; never changes damage received by players. */
	UFUNCTION(Server, Reliable)
	void ServerSetDebugOneHitKill(bool bEnabled);

	UFUNCTION(BlueprintPure, Category = "Debug")
	bool IsDebugOneHitKillEnabled() const;

	/** Called by the HUD's focused keyboard path as well as the gameplay viewport. */
	void SetAltCursorHeld(bool bHeld);
	void AddFlightOrbitInput(AJTSSpacecraftActor* Ship, float Yaw, float Pitch);
	bool IsAltCursorHeld() const { return bAltCursorHeld; }

protected:
	virtual void BeginPlay() override;
	virtual void BeginPlayingState() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void OnRep_Pawn() override;
	virtual void OnPossess(APawn* InPawn) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void ClientRestart_Implementation(APawn* NewPawn) override;
	virtual void Destroyed() override;
	virtual bool InputKey(const FInputKeyEventArgs& Params) override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void UpdateCameraManager(float DeltaSeconds) override;
	virtual void UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& Hidden) override;

private:
	void ApplyDebugInvulnerability();
	UPROPERTY(Transient, Replicated)
	bool bDebugInvulnerable = false;
	UPROPERTY(Transient, Replicated)
	bool bDebugOneHitKill = false;

	bool bInventoryArrangementMode = false;
	bool bAltCursorHeld = false;
	bool bStellarItemDragging = false;
	TWeakObjectPtr<class UJTSStellarAttachmentDialog> StellarItemDialog;
	void BindGameState();
	void RetryBindGameState();
	void ScheduleGameStateBind();
	void RefreshGameplayInputAfterPossess();
	void ApplyInputModeForPhase(EJTSGameplayPhase GameplayPhase);
	/** Gives a modal widget mouse/keyboard ownership and prevents camera input leaking through it. */
	void ApplyModalUIInputMode(UUserWidget* FocusWidget);
	void ApplyPreLaunchLobbyInputMode();

	bool IsNormalGameplayPhase() const;
	bool IsPreLaunchLobbyWorld() const;
	void ShowLobby();
	void HideLobby();

	UFUNCTION()
	void HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase);

	TWeakObjectPtr<AJTSGameState> BoundGameState;

	UPROPERTY(Transient)
	TObjectPtr<UUserWidget> LobbyWidget;

	UPROPERTY(Transient)
	TObjectPtr<UJTSShopWidget> SpaceShopWidget;
    UPROPERTY(Transient) TObjectPtr<class UJTSReadableDocumentWidget> ReadableDocumentWidget;

	UPROPERTY(Transient)
	TObjectPtr<UJTSInventoryQuantityDialogWidget> InventoryQuantityDialog;

	/** Blueprint-owned lobby composition. Native widget remains a recoverable fallback. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "UI", meta = (AllowPrivateAccess = "true"))
	TSoftClassPtr<UUserWidget> PreLaunchLobbyWidgetClass;

	/** Blueprint wrapper for the native large shop composition. Falls back safely if the asset is unavailable. */
	UPROPERTY(Config, EditDefaultsOnly, Category = "UI", meta = (AllowPrivateAccess = "true"))
	TSoftClassPtr<UJTSShopWidget> SpaceShopWidgetClass;

	FTimerHandle GameStateBindingRetryTimer;
	int32 GameStateBindingRetryCount = 0;

	/** Prevents repeated GameState binding retries from flushing held gameplay keys. */
	bool bGameplayInputModeActive = false;

	UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> SporeView;
	float SporeViewBlend = 0.f;
	TWeakObjectPtr<AJTSSpacecraftActor> PassengerCameraShip;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Spacecraft|Camera", meta = (AllowPrivateAccess = "true", ClampMin = "0.0", UIMin = "0.0"))
	float SpacecraftCameraBlendTime = 0.35f;

	/** Off by default: moving the mouse up looks/steers up, matching the usual first/third-person convention. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Player|Input", meta = (AllowPrivateAccess = "true"))
	bool bInvertLookYAxis = false;

	// Each local player rotates their own view around the occupied assembly.
	friend class FJTSFreeFlightResponse;
	void UpdateFlightOrbit(float DeltaSeconds);
	TWeakObjectPtr<AJTSSpacecraftActor> OrbitShip;
	FQuat OrbitFrame = FQuat::Identity;
	FQuat OrbitView = FQuat::Identity;
	FRotator OrbitAngles = FRotator::ZeroRotator;
	bool bPilotOrbit = false;
};
