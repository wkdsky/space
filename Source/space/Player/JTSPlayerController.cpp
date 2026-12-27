#include "JTSPlayerController.h"
#include "Algo/Find.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Planets/Mars/EcoBase/JTSMarsEcoStation.h"
#include "Kismet/GameplayStatics.h"
#include "space/UI/JTSReadableDocumentWidget.h"
#include "space/Items/JTSReadableDocument.h"
#include "space/Components/JTSShipScannerComponent.h"
#include "space/UI/JTSCommunicatorScreen.h"
#include "Blueprint/SlateBlueprintLibrary.h"
// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Components/JTSMaterialProcessorComponent.h"
#include "space/Components/JTSShipDockComponent.h"
#include "space/Components/JTSStellarExchangeComponent.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/UI/JTSExpeditionNoticeWidget.h"
#include "space/UI/JTSBDeckMap.h"

void AJTSPlayerController::ClientPlayExpeditionSound_Implementation(USoundBase* Sound)
{ if (Sound) UGameplayStatics::PlaySound2D(this,Sound); }

void AJTSPlayerController::ClientShowExpeditionNotice_Implementation(const FText& Message)
{
	ShowExpeditionNotice(Message);
}

void AJTSPlayerController::ClientShowBMShopUnlocks_Implementation()
{
	if (!IsLocalController()) return;
	if (auto* Notice = CreateWidget<UJTSExpeditionNoticeWidget>(this))
	{
		Notice->SetBMShopUnlocks();
		Notice->AddToPlayerScreen(120);
	}
}

void AJTSPlayerController::ShowExpeditionNotice(const FText& Message, float VerticalAnchor)
{
	if (!IsLocalController() || Message.IsEmpty()) return;
	auto* Notice = CreateWidget<UJTSExpeditionNoticeWidget>(this);
	Notice->SetMessage(Message, VerticalAnchor);
	Notice->AddToPlayerScreen(120);
}

#include "Blueprint/UserWidget.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"
#include "InputKeyEventArgs.h"
#include "Widgets/SViewport.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Components/JTSHandScannerComponent.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Items/JTSStellarLootTable.h"
#include "space/UI/JTSStellarAttachmentDialog.h"
#include "space/Components/JTSStellarLoadoutComponent.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Ships/JTSCruiseAssist.h"
#include "space/Systems/JTSOnlineSessionSubsystem.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Core/JTSMapPaths.h"
#include "space/UI/JTSPreLaunchLobbyWidget.h"
#include "space/UI/JTSInventoryQuantityDialogWidget.h"
#include "space/Planets/Moon/JTSMoonSurfaceController.h"
#include "space/UI/JTSPrototypeHUD.h"
#include "space/UI/JTSPrototypeHUDWidget.h"
#include "space/UI/JTSShopWidget.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "Camera/CameraComponent.h"
#include "space/World/JTSSpaceDebugTravelManager.h"
#include "space/World/JTSPlanetLandingManager.h"
#include "space/Components/JTSStaminaComponent.h"
#include "TimerManager.h"

AJTSPlayerController::AJTSPlayerController()
{
	bShouldPerformFullTickWhenPaused = true;
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
}

bool AJTSPlayerController::IsLookYAxisInverted() const
{
	if (GetGameInstance()) if (const auto* Local=GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>()) return Local->Profile->bInvertY;
	return bInvertLookYAxis;
}

void AJTSPlayerController::BeginPlayingState()
{
	Super::BeginPlayingState();
	BindGameState();
	ScheduleGameStateBind();
	if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		IsValid(Manager) && Manager->IsSurfaceGameplayReady())
	{
		ApplySpaceWorldInputMode();
	}

	if (IsLocalController())
	{
		UE_LOG(LogTemp, Log, TEXT("Jump to Space PlayerController initialized."));
	}
}

void AJTSPlayerController::BeginPlay()
{
	Super::BeginPlay();
    if(IsLocalController() && GetGameInstance())
        GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>()->ApplyAudio(GetWorld());
	BindGameState();
	ScheduleGameStateBind();
	if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		IsValid(Manager) && Manager->IsSurfaceGameplayReady())
	{
		ApplySpaceWorldInputMode();
	}
}

void AJTSPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	bGameplayInputModeActive = false;
	SetAltCursorHeld(false);
	CloseInventoryQuantityDialog();
	CloseSpaceShop();
	CloseMoonShop();
	HideLobby();
	if (UWorld* const World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(GameStateBindingRetryTimer);
	}

	if (AJTSGameState* const GameState = BoundGameState.Get())
	{
		GameState->OnGameplayPhaseChanged.RemoveDynamic(this, &AJTSPlayerController::HandleGameplayPhaseChanged);
	}
	BoundGameState.Reset();

	Super::EndPlay(EndPlayReason);
}

void AJTSPlayerController::OnRep_Pawn()
{
	Super::OnRep_Pawn();
	RefreshGameplayInputAfterPossess();
}

void AJTSPlayerController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);
	ApplyDebugInvulnerability();
}

void AJTSPlayerController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME_CONDITION(AJTSPlayerController, bDebugInvulnerable, COND_OwnerOnly);
	DOREPLIFETIME_CONDITION(AJTSPlayerController, bDebugOneHitKill, COND_OwnerOnly);
}

void AJTSPlayerController::ClientRestart_Implementation(APawn* NewPawn)
{
	Super::ClientRestart_Implementation(NewPawn);
	RefreshGameplayInputAfterPossess();
}

void AJTSPlayerController::StartGame()
{
	if (!IsLocalController())
	{
		return;
	}

	ServerRequestStartExpedition();
}

void AJTSPlayerController::RequestSetReady()
{
	if (IsLocalController())
	{
		if (const AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>())
		{
			ServerSetReady(!State->IsReady());
		}
	}
}

void AJTSPlayerController::RequestAvatarColor(EJTSAvatarColor NewColor)
{
	if (IsLocalController())
	{
		ServerSetAvatarColor(NewColor);
	}
}

void AJTSPlayerController::RequestCloseJoining()
{
	RequestSetJoiningOpen(false);
}

void AJTSPlayerController::RequestSetJoiningOpen(bool bOpen)
{
	if (IsLocalController())
	{
		ServerRequestSetJoiningOpen(bOpen);
	}
}

void AJTSPlayerController::RequestKickPlayer(AJTSPlayerState* TargetPlayerState)
{
	if (IsLocalController() && TargetPlayerState != nullptr)
	{
		ServerRequestKickPlayer(TargetPlayerState);
	}
}

void AJTSPlayerController::ServerSetReady_Implementation(bool bReady)
{
	if (AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>())
	{
		const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
		if (GameState != nullptr && GameState->IsWaitingToStart() && GameState->GetLaunchDeadline()==0)
		{
			State->SetReady(bReady);
		}
	}
}

void AJTSPlayerController::ServerSetAvatarColor_Implementation(EJTSAvatarColor NewColor)
{
	const uint8 ColorIndex = static_cast<uint8>(NewColor);
	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	if (ColorIndex <= static_cast<uint8>(EJTSAvatarColor::Purple)
		&& GameState != nullptr
		&& GameState->IsWaitingToStart())
	{
		if (AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>())
		{
			State->SetAvatarColor(NewColor);
		}
	}
}

void AJTSPlayerController::ServerSetAppearance_Implementation(FJTSAvatarAppearance Appearance)
{
	const AJTSGameState* State=GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	if (!Appearance.IsValid() || !State || !State->IsWaitingToStart() || State->GetLaunchDeadline()>0) return;
	if (auto* AvatarState=GetPlayerState<AJTSPlayerState>())
	{
		AvatarState->SetReady(false);
		AvatarState->SetAppearance(Appearance);
	}
}

void AJTSPlayerController::ServerSetDisplayName_Implementation(const FString& DisplayName)
{
	const AJTSGameState* State=GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	FString Name;
	if (!State || !State->IsWaitingToStart() || State->GetLaunchDeadline()>0
		|| !AJTSPlayerState::NormalizeDisplayName(DisplayName,Name)) return;
	if (auto* Mode=GetWorld()->GetAuthGameMode<AJTSGameplayGameModeBase>()) Mode->ChangeName(this,Name,false);
}

void AJTSPlayerController::ServerRequestStartExpedition_Implementation()
{
	if (AJTSGameplayGameModeBase* const GameMode = GetWorld() != nullptr ? GetWorld()->GetAuthGameMode<AJTSGameplayGameModeBase>() : nullptr)
	{
		GameMode->RequestStartExpedition(this);
	}
}

void AJTSPlayerController::ServerRequestCloseJoining_Implementation()
{
	ServerRequestSetJoiningOpen_Implementation(false);
}

void AJTSPlayerController::ServerRequestSetJoiningOpen_Implementation(bool bOpen)
{
	if (AJTSGameplayGameModeBase* const GameMode = GetWorld() != nullptr ? GetWorld()->GetAuthGameMode<AJTSGameplayGameModeBase>() : nullptr)
	{
		GameMode->RequestSetJoiningOpen(this, bOpen);
	}
}

void AJTSPlayerController::ServerRequestKickPlayer_Implementation(AJTSPlayerState* TargetPlayerState)
{
	if (AJTSGameplayGameModeBase* const GameMode = GetWorld() != nullptr ? GetWorld()->GetAuthGameMode<AJTSGameplayGameModeBase>() : nullptr)
	{
		GameMode->RequestKickPlayer(this, TargetPlayerState);
	}
}

void AJTSPlayerController::ClientHostLeftExpedition_Implementation()
{
	if (!IsLocalController())
	{
		return;
	}

	CloseGameMenu();
	if (UJTSOnlineSessionSubsystem* const Online = GetGameInstance()->GetSubsystem<UJTSOnlineSessionSubsystem>())
	{
		Online->HandleHostLeftExpedition();
	}
}

void AJTSPlayerController::ServerRequestBoardSpacecraft_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	APawn* const ControlledPawn = GetPawn();
	if (IsValid(Spacecraft) && IsValid(ControlledPawn) && Spacecraft->IsPawnInBoardingRange(ControlledPawn))
	{
		Spacecraft->TryBoardPlayer(ControlledPawn);
	}
}

void AJTSPlayerController::ServerRequestDisembarkSpacecraft_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	if (IsValid(Spacecraft))
	{
		// This RPC also serves hidden passengers, whose current pawn is their character rather than
		// the spacecraft. Resolve from this controller's PlayerState on the server instead of relying
		// on whichever pawn possession is currently replicating.
		Spacecraft->TryDisembarkPlayerForController(this);
	}
}

void AJTSPlayerController::ServerRequestClaimDriverSeat_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	if (IsValid(Spacecraft))
	{
		Spacecraft->TryClaimDriverSeat(this);
	}
}

void AJTSPlayerController::ServerRequestShopPurchase_Implementation(AJTSSpacecraftActor* Spacecraft, EJTSItemId ItemId)
{
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	const EJTSShopPurchaseResult Result = IsValid(ControlledCharacter) && IsValid(Spacecraft)
		? Spacecraft->TryPurchase(ControlledCharacter, ItemId)
		: EJTSShopPurchaseResult::DeliveryFailed;
	ClientReceiveShopPurchaseResult(Result);
}

void AJTSPlayerController::ServerRequestMaterialProcessing_Implementation(AJTSSpacecraftActor* Spacecraft, const FJTSMaterialGraph& Graph, bool bExecute)
{
	FString Message = TEXT("物料处理器不可用。");
	UJTSMaterialProcessorComponent* Processor = IsValid(Spacecraft) ? Spacecraft->GetMaterialProcessor() : nullptr;
	const bool bSucceeded = Processor && Processor->Submit(GetPawn(), Graph, bExecute, Message);
	ClientReceiveMaterialProcessingResult(bSucceeded, Message);
}

void AJTSPlayerController::ClientReceiveMaterialProcessingResult_Implementation(bool bSucceeded, const FString& Message)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyMaterialProcessingResult(bSucceeded, Message);
}

void AJTSPlayerController::ServerRequestStellarRoll_Implementation(AJTSSpacecraftActor* Spacecraft, FGuid RequestId)
{
	FName ItemId;
	int32 SlotIndex = INDEX_NONE;
	// Rolls can only be started through the physical lever's authoritative interaction.
	const EJTSStellarRollResult Result = EJTSStellarRollResult::NotAvailable;
	ClientReceiveStellarRollResult(Result, ItemId, SlotIndex);
}

void AJTSPlayerController::ServerClaimSharedStellarPrize_Implementation(AJTSSpacecraftActor* Spacecraft, FGuid Token)
{
	const bool Success = IsValid(Spacecraft) && Spacecraft->GetStellarExchange()->TryClaim(GetPawn(), Token);
	ClientReceiveShipLockerMoveResult(Success);
}

void AJTSPlayerController::ClientReceiveStellarRollResult_Implementation(EJTSStellarRollResult Result, FName ItemId, int32 SlotIndex)
{
	if (ItemId.IsNone() && Result != EJTSStellarRollResult::Succeeded)
	{
		const TCHAR* Message = Result == EJTSStellarRollResult::InsufficientResources ? TEXT("飞船资源不足，无法启动拉杆")
			: Result == EJTSStellarRollResult::InventoryFull ? TEXT("公共库存已满，请先在屏幕领取物品")
			: Result == EJTSStellarRollResult::CoolingDown ? TEXT("设备正在滚动或冷却中") : TEXT("星际拓展坞暂不可用");
		ClientShowExpeditionNotice_Implementation(FText::FromString(Message));
	}
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyStellarRollResult(Result, ItemId, SlotIndex);
}

void AJTSPlayerController::ServerDeleteShipLockerSlot_Implementation(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && (Spacecraft->CanUseShipTerminal(GetPawn()) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, GetPawn()) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::StellarExchange, GetPawn()))
		&& IsValid(State) && State->TryDeleteShipLockerSlot(SlotIndex, ExpectedToken);
	ClientReceiveShipLockerActionResult(bSucceeded, false);
}

void AJTSPlayerController::ServerTakeShipLockerSlot_Implementation(AJTSSpacecraftActor* Spacecraft, int32 SlotIndex, FGuid ExpectedToken)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	UJTSInventoryComponent* const Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	const bool bSucceeded = IsValid(Spacecraft) && (Spacecraft->CanUseShipTerminal(ControlledCharacter) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, ControlledCharacter) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::StellarExchange, ControlledCharacter))
		&& IsValid(State) && State->TryTakeShipLockerItem(SlotIndex, ExpectedToken, Inventory,
			Spacecraft->GetStellarLootTable());
	ClientReceiveShipLockerActionResult(bSucceeded, true);
}

void AJTSPlayerController::ServerMoveShipLockerSlot_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 FromSlotIndex, FGuid ExpectedFromToken, int32 ToSlotIndex, FGuid ExpectedToToken)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const UJTSStellarLootTable* const Table = IsValid(Spacecraft) ? Spacecraft->GetStellarLootTable() : nullptr;
	if (IsValid(State) && IsValid(Table))
	{
		const FJTSShipLockerSlot From = State->GetShipLockerSlot(FromSlotIndex);
		const FJTSShipLockerSlot To = State->GetShipLockerSlot(ToSlotIndex);
		const FJTSStellarLootEntry* const Firmware = Table->FindEntry(From.StellarItemId);
		const FName CoreId = To.StellarCoreId.IsNone() ? To.StellarItemId : To.StellarCoreId;
		const FJTSStellarLootEntry* const Core = Table->FindEntry(CoreId);
		if (From.StandardItem.IsEmpty() && From.StellarCoreId.IsNone() && Firmware && Firmware->FirmwareUnits > 0
			&& To.StandardItem.IsEmpty() && Core && Core->bCore)
		{
			const bool bUpgraded = (Spacecraft->CanUseShipTerminal(GetPawn()) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, GetPawn()) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::StellarExchange, GetPawn()))
				&& State->TryUpgradeStellarCore(ToSlotIndex, ExpectedToToken, Table, FromSlotIndex, ExpectedFromToken);
			ClientReceiveStellarProgressionResult(true, bUpgraded);
			return;
		}
	}
	const bool bSucceeded = IsValid(Spacecraft) && (Spacecraft->CanUseShipTerminal(GetPawn()) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, GetPawn()) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::StellarExchange, GetPawn()))
		&& IsValid(State) && State->TryMoveShipLockerSlot(FromSlotIndex, ExpectedFromToken,
			ToSlotIndex, ExpectedToToken);
	ClientReceiveShipLockerMoveResult(bSucceeded);
}

void AJTSPlayerController::ClientReceiveShipLockerMoveResult_Implementation(bool bSucceeded)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyShipLockerMoveResult(bSucceeded);
}

void AJTSPlayerController::ServerCombineStellarSlots_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 CoreSlotIndex, FGuid ExpectedCoreToken, FGuid ExpectedAttachmentToken)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && Spacecraft->CanUseShipTerminal(GetPawn())
		&& IsValid(State) && State->TryCombineStellarSlots(CoreSlotIndex, ExpectedCoreToken,
			ExpectedAttachmentToken, Spacecraft->GetStellarLootTable());
	ClientReceiveStellarCombineResult(bSucceeded);
}

void AJTSPlayerController::ClientReceiveStellarCombineResult_Implementation(bool bSucceeded)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyStellarCombineResult(bSucceeded);
}

void AJTSPlayerController::ServerApplyStellarPoints_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 SlotIndex, FGuid ExpectedToken, const TArray<uint8>& Points)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && Spacecraft->CanUseShipTerminal(GetPawn())
		&& IsValid(State) && State->TryApplyStellarPoints(SlotIndex, ExpectedToken, Points,
			Spacecraft->GetStellarLootTable());
	ClientReceiveStellarProgressionResult(false, bSucceeded);
}

void AJTSPlayerController::ServerUpgradeStellarCore_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 SlotIndex, FGuid ExpectedToken)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && Spacecraft->CanUseShipTerminal(GetPawn())
		&& IsValid(State) && State->TryUpgradeStellarCore(SlotIndex, ExpectedToken,
			Spacecraft->GetStellarLootTable());
	ClientReceiveStellarProgressionResult(true, bSucceeded);
}

void AJTSPlayerController::ClientReceiveStellarProgressionResult_Implementation(bool bUpgrade, bool bSucceeded)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyStellarProgressionResult(bUpgrade, bSucceeded);
}

void AJTSPlayerController::ServerApplyWeaponPoints_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 SlotIndex, FGuid ExpectedToken, const TArray<uint8>& Points)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, GetPawn())
		&& IsValid(State) && State->TryApplyWeaponPoints(SlotIndex, ExpectedToken, Points);
	ClientReceiveWeaponUpgradeResult(false, bSucceeded);
}

void AJTSPlayerController::ServerUpgradeWeaponBody_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 SlotIndex, FGuid ExpectedToken)
{
	const bool bSucceeded = IsValid(Spacecraft)
		&& Spacecraft->TryUpgradeLockerWeapon(Cast<AJTSCharacter>(GetPawn()), SlotIndex, ExpectedToken);
	ClientReceiveWeaponUpgradeResult(true, bSucceeded);
}

void AJTSPlayerController::ClientReceiveWeaponUpgradeResult_Implementation(bool bUpgrade, bool bSucceeded)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyWeaponUpgradeResult(bUpgrade, bSucceeded);
}

void AJTSPlayerController::ServerExchangeShipLockerWithCarriedSlot_Implementation(
	AJTSSpacecraftActor* Spacecraft, int32 LockerSlotIndex, FGuid ExpectedLockerToken,
	int32 CarriedSlotIndex, FGuid ExpectedCarriedInstanceId)
{
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	UJTSInventoryComponent* const Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && (Spacecraft->CanUseShipTerminal(ControlledCharacter) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, ControlledCharacter))
		&& IsValid(State) && IsValid(Inventory)
		&& State->TryExchangeShipLockerItemWithCarriedSlot(LockerSlotIndex, ExpectedLockerToken,
			Inventory, CarriedSlotIndex, ExpectedCarriedInstanceId, Spacecraft->GetStellarLootTable());
	ClientReceiveShipLockerExchangeResult(bSucceeded);
}

void AJTSPlayerController::ClientReceiveShipLockerExchangeResult_Implementation(bool bSucceeded)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyShipLockerExchangeResult(bSucceeded);
}

void AJTSPlayerController::ServerStoreCarriedItemInShipLocker_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 CarriedSlotIndex, FGuid ExpectedInstanceId, int32 LockerSlotIndex)
{
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	UJTSInventoryComponent* const Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const bool bSucceeded = IsValid(Spacecraft) && (Spacecraft->CanUseShipTerminal(ControlledCharacter) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, ControlledCharacter))
		&& IsValid(State) && IsValid(Inventory)
		&& State->TryStoreCarriedItemAtSlot(LockerSlotIndex, Inventory, CarriedSlotIndex, ExpectedInstanceId);
	ClientReceiveCarriedShipActionResult(bSucceeded, true);
}

void AJTSPlayerController::ServerDestroyCarriedItemAtShip_Implementation(AJTSSpacecraftActor* Spacecraft,
	int32 CarriedSlotIndex, FGuid ExpectedInstanceId)
{
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	UJTSInventoryComponent* const Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	const FJTSItemInstance Item = IsValid(Inventory) ? Inventory->GetItemAtSlot(CarriedSlotIndex) : FJTSItemInstance();
	const bool bSucceeded = IsValid(Spacecraft) && (Spacecraft->CanUseShipTerminal(ControlledCharacter) || Spacecraft->GetDockComponent()->CanUseService(EJTSShipDockService::WeaponModification, ControlledCharacter))
		&& !Item.IsEmpty() && ExpectedInstanceId.IsValid() && Item.InstanceId == ExpectedInstanceId
		&& Inventory->DestroyItemQuantityAtSlot(CarriedSlotIndex, Item.StackCount);
	ClientReceiveCarriedShipActionResult(bSucceeded, false);
}

void AJTSPlayerController::ClientReceiveCarriedShipActionResult_Implementation(bool bSucceeded, bool bStored)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyCarriedItemActionResult(bSucceeded, bStored);
}

void AJTSPlayerController::ClientReceiveShipLockerActionResult_Implementation(bool bSucceeded, bool bTakeAction)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyShipLockerActionResult(bSucceeded, bTakeAction);
}

void AJTSPlayerController::ServerRequestShopDebugResources_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	if (IsValid(GameState) && GameState->GetActiveSpacecraft() == Spacecraft
		&& IsValid(Spacecraft) && IsValid(ControlledCharacter))
	{
		Spacecraft->TryGrantDebugResources(ControlledCharacter);
	}
}

void AJTSPlayerController::ServerRequestDebugStellarItems_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	int32 AddedCount = 0;
	int32 RequestedCount = 0;
	const bool bAvailable = IsValid(GameState) && GameState->GetActiveSpacecraft() == Spacecraft
		&& IsValid(Spacecraft) && IsValid(ControlledCharacter)
		&& Spacecraft->TryGrantDebugStellarItems(ControlledCharacter, AddedCount, RequestedCount);
	ClientReceiveDebugStellarItemsResult(bAvailable, AddedCount, RequestedCount);
}

void AJTSPlayerController::ClientReceiveDebugStellarItemsResult_Implementation(bool bAvailable, int32 AddedCount, int32 RequestedCount)
{
	if (IsValid(SpaceShopWidget)) SpaceShopWidget->NotifyDebugStellarItemsResult(bAvailable, AddedCount, RequestedCount);
}

void AJTSPlayerController::ServerRequestDebugAbilityLevels_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	if (IsValid(GameState) && GameState->GetActiveSpacecraft() == Spacecraft
		&& IsValid(Spacecraft) && Spacecraft->CanUseShipTerminal(GetPawn()) && IsValid(State))
	{
		State->GrantDebugLevels();
	}
}

void AJTSPlayerController::ClientReceiveShopPurchaseResult_Implementation(EJTSShopPurchaseResult Result)
{
	if (IsValid(SpaceShopWidget))
	{
		SpaceShopWidget->NotifyPurchaseResult(Result);
	}
}

void AJTSPlayerController::ClientOpenSpaceShop_Implementation(AJTSSpacecraftActor* Spacecraft)
{
	OpenSpaceShop(Spacecraft);
}

void AJTSPlayerController::ClientOpenShipDock_Implementation(AJTSShipDockActor* Dock)
{
	if (!IsValid(Dock) || !Dock->CanUseDock(GetPawn())) return;
	OpenSpaceShop(Dock->GetSpacecraft(), Dock);
}

void AJTSPlayerController::ServerRequestInventoryQuantityAction_Implementation(int32 SlotIndex, int32 Quantity, bool bDestroy)
{
	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	UJTSInventoryComponent* const Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	if (!IsValid(Inventory) || SlotIndex < 0 || Quantity <= 0
		|| SlotIndex != Inventory->GetSelectedQuickbarSlot())
	{
		return;
	}

	if (bDestroy)
	{
		Inventory->DestroyItemQuantityAtSlot(SlotIndex, Quantity);
	}
	else
	{
		Inventory->DropItemQuantityAtSlot(SlotIndex, Quantity);
	}
}

void AJTSPlayerController::ServerCommitAbilityAllocation_Implementation(FJTSAbilityAllocation Allocation)
{
	AJTSPlayerState* const State = GetPlayerState<AJTSPlayerState>();
	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	const AJTSSpacecraftActor* const Spacecraft = IsValid(GameState) ? GameState->GetActiveSpacecraft() : nullptr;
	const bool bSucceeded = IsValid(State)
		&& IsValid(Spacecraft)
		&& Spacecraft->CanUseShipTerminal(GetPawn())
		&& State->CommitAbilityAllocation(Allocation);
	ClientReceiveAbilityAllocationResult(bSucceeded);
}

void AJTSPlayerController::ClientReceiveAbilityAllocationResult_Implementation(bool bSucceeded)
{
	if (IsValid(SpaceShopWidget))
	{
		SpaceShopWidget->NotifyAbilityAllocationResult(bSucceeded);
	}
}

void AJTSPlayerController::RestartCurrentLevel()
{
	if (!IsLocalController())
	{
		return;
	}

	// A connected expedition must never use OpenLevel on one peer. Leaving is the explicit restart path.
	ReturnToMainMenu();
}

void AJTSPlayerController::QuitGame()
{
	if (!IsLocalController())
	{
		return;
	}

	if (UGameInstance* const GameInstance = GetGameInstance())
	{
		if (UJTSOnlineSessionSubsystem* const Online = GameInstance->GetSubsystem<UJTSOnlineSessionSubsystem>())
		{
			Online->RequestApplicationQuit();
			return;
		}
	}

	UKismetSystemLibrary::QuitGame(this, this, EQuitPreference::Quit, false);
}

void AJTSPlayerController::ReturnToMainMenu()
{
	if (!IsLocalController())
	{
		return;
	}

	CloseGameMenu();
	if (UJTSOnlineSessionSubsystem* const Online = GetGameInstance()->GetSubsystem<UJTSOnlineSessionSubsystem>())
	{
		Online->LeaveExpedition();
	}
}

void AJTSPlayerController::ApplyEarthCollectionInputMode()
{
	if (!IsLocalController())
	{
		return;
	}
	if (IsStellarItemDialogOpen()) { ApplyModalUIInputMode(StellarItemDialog.Get()); return; }
    if (ReadableDocumentWidget) { ApplyModalUIInputMode(ReadableDocumentWidget); return; }
	if (bInventoryArrangementMode)
	{
		if (auto* Hud = Cast<AJTSPrototypeHUD>(GetHUD())) ApplyModalUIInputMode(Hud->GetPrototypeWidget());
		return;
	}
	if (IsInventoryQuantityDialogOpen())
	{
		ApplyModalUIInputMode(InventoryQuantityDialog);
		return;
	}
	if (bGameplayInputModeActive)
	{
		if (AJTSCharacter* const CharacterPawn = Cast<AJTSCharacter>(GetPawn()))
		{
			CharacterPawn->EnsureGameplayInputMapping();
		}
		else if (AJTSSpacecraftActor* const SpacecraftPawn = Cast<AJTSSpacecraftActor>(GetPawn()))
		{
			SpacecraftPawn->EnsureFlightInputMapping();
		}
		return;
	}

	// The lobby uses UI-only focus and pushes both Ignore flags. Merely collapsing its widget leaves
	// Slate focus and input-stack state alive across seamless travel, which is why attack could still
	// fire while movement/look were ignored. Tear the widget down and restore every input owner here.
	HideLobby();
	FInputModeGameOnly InputMode;
	InputMode.SetConsumeCaptureMouseDown(true);
	SetInputMode(InputMode);
	bShowMouseCursor = false;
	bEnableClickEvents = false;
	bEnableMouseOverEvents = false;
	ResetIgnoreInputFlags();
	if (PlayerInput != nullptr)
	{
		PlayerInput->FlushPressedKeys();
	}
	if (FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().ClearKeyboardFocus(EFocusCause::SetDirectly);
		FSlateApplication::Get().SetAllUserFocusToGameViewport(EFocusCause::SetDirectly);
	}
	if (AJTSCharacter* const CharacterPawn = Cast<AJTSCharacter>(GetPawn()))
	{
		CharacterPawn->EnsureGameplayInputMapping();
	}
	else if (AJTSSpacecraftActor* const SpacecraftPawn = Cast<AJTSSpacecraftActor>(GetPawn()))
	{
		SpacecraftPawn->EnsureFlightInputMapping();
		SetSpacecraftCameraViewTarget(SpacecraftPawn);
	}
	bGameplayInputModeActive = true;
}

void AJTSPlayerController::ApplySpaceWorldInputMode()
{
	ApplyEarthCollectionInputMode();
}

void AJTSPlayerController::ApplyModalUIInputMode(UUserWidget* FocusWidget)
{
	if (!IsLocalController() || !GetWorld() || GetWorld()->bIsTearingDown || IsActorBeingDestroyed())
	{
		return;
	}
	bGameplayInputModeActive = false;
	SetAltCursorHeld(false);
	if (auto* CrewPawn = Cast<AJTSCharacter>(GetPawn()); CrewPawn && CrewPawn->IsCommunicatorFocused())
	{
		CrewPawn->SetCommunicatorFocusHeld(false);
	}
	FInputModeUIOnly InputMode;
	if (IsValid(FocusWidget))
	{
		InputMode.SetWidgetToFocus(FocusWidget->TakeWidget());
	}
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	SetInputMode(InputMode);
	bShowMouseCursor = true;
	bEnableClickEvents = true;
	bEnableMouseOverEvents = true;
	// Input-mode changes can be replayed after possession or replication. Reset first so repeated
	// modal applications do not accumulate IgnoreInput stack entries.
	ResetIgnoreInputFlags();
	SetIgnoreMoveInput(true);
	SetIgnoreLookInput(true);
}

void AJTSPlayerController::ApplyPreLaunchLobbyInputMode()
{
	if (!IsLocalController() || LobbyWidget == nullptr)
	{
		return;
	}

	ApplyModalUIInputMode(LobbyWidget);
}

bool AJTSPlayerController::IsPreLaunchLobbyWorld() const
{
	const UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return false;
	}

	const FString PackageName = World->GetPackage() != nullptr ? World->GetPackage()->GetName() : FString();
	return PackageName == JTSMapPaths::PreLaunchLobby
		|| PackageName.EndsWith(TEXT("L_PreLaunchLobby"))
		|| World->GetMapName().Contains(TEXT("L_PreLaunchLobby"));
}

void AJTSPlayerController::SetSpacecraftCameraViewTarget(AJTSSpacecraftActor* Spacecraft)
{
	if (!IsLocalController() || !IsValid(Spacecraft))
	{
		return;
	}

	Spacecraft->ActivateFlightCameraThirdPerson();
	SetViewTargetWithBlend(
		Spacecraft,
		FMath::Max(0.0f, SpacecraftCameraBlendTime),
		VTBlend_Cubic,
		1.0f,
		false);
}

void AJTSPlayerController::RestoreCharacterCameraViewTarget(AJTSCharacter* CharacterPawn)
{
	if (!IsLocalController() || !IsValid(CharacterPawn))
	{
		return;
	}

	SetViewTargetWithBlend(
		CharacterPawn,
		FMath::Max(0.0f, SpacecraftCameraBlendTime),
		VTBlend_Cubic,
		1.0f,
		false);
}

void AJTSPlayerController::OpenMoonShop(AJTSCharacter* InPlayer)
{
	// Compatibility entry point only.  It intentionally cannot reopen the
	// retired Moon prototype store and does not change input state.
	static_cast<void>(InPlayer);
	UE_LOG(LogTemp, Verbose, TEXT("JumpToSpace: Moon workshop is retired; use the nearby spacecraft supply screen."));
}

void AJTSPlayerController::CloseMoonShop()
{
	AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
	if (IsValid(PrototypeHud))
	{
		if (UJTSPrototypeHUDWidget* const PrototypeWidget = PrototypeHud->GetPrototypeWidget())
		{
			PrototypeWidget->CloseMoonShop();
		}
	}

	if (IsLocalController())
	{
		if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
			IsValid(Manager) && Manager->IsSurfaceGameplayReady())
		{
			ApplySpaceWorldInputMode();
		}
		else if (const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr)
		{
			ApplyInputModeForPhase(GameState->GetGameplayPhase());
		}
	}
}

bool AJTSPlayerController::IsMoonShopOpen() const
{
	const AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
	const UJTSPrototypeHUDWidget* const PrototypeWidget = IsValid(PrototypeHud) ? PrototypeHud->GetPrototypeWidget() : nullptr;
	return IsValid(PrototypeWidget) && PrototypeWidget->IsMoonShopOpen();
}

void AJTSPlayerController::OpenSpaceShop(AJTSSpacecraftActor* Spacecraft, AJTSShipDockActor* Dock)
{
	if (!IsLocalController() || !IsValid(Spacecraft) || IsGameMenuOpen())
	{
		return;
	}
	if (!Dock) Dock = Spacecraft->GetDockComponent()->GetTerminal();
	if (!IsValid(Dock) || !Dock->CanUseDock(GetPawn())) return;
	CloseMoonShop();
	if (!IsValid(SpaceShopWidget))
	{
		TSubclassOf<UJTSShopWidget> ShopWidgetClass = SpaceShopWidgetClass.IsNull()
			? nullptr
			: SpaceShopWidgetClass.LoadSynchronous();
		SpaceShopWidget = CreateWidget<UJTSShopWidget>(
			this,
			ShopWidgetClass != nullptr ? ShopWidgetClass : TSubclassOf<UJTSShopWidget>(UJTSShopWidget::StaticClass()));
	}
	// Select the physical dock's page before Slate construction, ticks and modal focus begin.
	if (!IsValid(SpaceShopWidget) || !(Dock ? SpaceShopWidget->OpenForDock(Dock) : SpaceShopWidget->OpenForSpacecraft(Spacecraft)))
	{
		return;
	}
	if (!SpaceShopWidget->IsInViewport()) SpaceShopWidget->AddToViewport(300);

	ApplyModalUIInputMode(SpaceShopWidget);
}

void AJTSPlayerController::CloseSpaceShop()
{
    if (ReadableDocumentWidget) { ReadableDocumentWidget->RemoveFromParent(); ReadableDocumentWidget=nullptr; }
	if (StellarItemDialog.IsValid()) StellarItemDialog->CloseDialog();
	if (IsValid(SpaceShopWidget))
	{
		SpaceShopWidget->CloseShop();
		SpaceShopWidget->RemoveFromParent();
		SpaceShopWidget = nullptr;
	}
	if (IsLocalController())
	{
		if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
			IsValid(Manager) && Manager->IsSurfaceGameplayReady())
		{
			ApplySpaceWorldInputMode();
		}
		else if (const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr)
		{
			ApplyInputModeForPhase(GameState->GetGameplayPhase());
		}
	}
}

void AJTSPlayerController::OpenStellarItemDialog(UJTSStellarAttachmentDialog* Dialog)
{
	if (!IsLocalController() || !Dialog) return;
	StellarItemDialog = Dialog;
	Dialog->OnDialogClosed.BindUObject(this, &ThisClass::HandleStellarItemDialogClosed);
	ApplyModalUIInputMode(Dialog);
}
void AJTSPlayerController::HandleStellarItemDialogClosed()
{
	StellarItemDialog.Reset();
	if (IsSpaceShopOpen()) ApplyModalUIInputMode(SpaceShopWidget);
	else RestoreGameplayInputAfterModal();
}
bool AJTSPlayerController::IsStellarItemDialogOpen() const
{
	return StellarItemDialog.IsValid() && StellarItemDialog->IsDialogOpen();
}

void AJTSPlayerController::SetInventoryArrangementMode(bool bEnabled)
{
	if (!IsLocalController() || (bEnabled && (!IsNormalGameplayPhase() || IsGameMenuOpen()
		|| IsSpaceShopOpen() || IsMoonShopOpen() || IsStellarItemDialogOpen() || IsInventoryQuantityDialogOpen()
		|| (!Cast<AJTSCharacter>(GetPawn()) && !Cast<AJTSSpacecraftActor>(GetPawn()))))) return;
	const auto* Hud = Cast<AJTSPrototypeHUD>(GetHUD());
	auto* Widget = Hud ? Hud->GetPrototypeWidget() : nullptr;
	if (bEnabled && !Widget) return;
	bInventoryArrangementMode = bEnabled;
	if (bEnabled) ApplyModalUIInputMode(Widget);
	else
	{
		if (Widget) Widget->CancelInventoryDrag();
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().ReleaseAllPointerCapture();
		if (!IsGameMenuOpen() && !IsSpaceShopOpen() && !IsMoonShopOpen() && !IsStellarItemDialogOpen() && !IsInventoryQuantityDialogOpen())
			RestoreGameplayInputAfterModal();
	}
}

bool AJTSPlayerController::CanArrangeInventoryWithCursor() const
{
	const auto* CrewPawn = Cast<AJTSCharacter>(GetPawn());
	return bInventoryArrangementMode || (bAltCursorHeld
		&& !(CrewPawn && CrewPawn->IsFirstPersonView() && CrewPawn->HasCommunicatorInHand()));
}
void AJTSPlayerController::DropStellarItemInSpaceShop(const FVector2D& ScreenPosition, int32 StellarIndex, FGuid ExpectedId)
{
	if (IsValid(SpaceShopWidget) && SpaceShopWidget->IsShopOpen()) SpaceShopWidget->HandleStellarItemDrop(ScreenPosition, StellarIndex, ExpectedId);
}
int32 AJTSPlayerController::GetStellarSlotAtScreenPosition(const FVector2D& ScreenPosition) const
{
	const auto* Hud = Cast<AJTSPrototypeHUD>(GetHUD());
	return Hud && Hud->GetPrototypeWidget() ? Hud->GetPrototypeWidget()->GetStellarSlotAtScreenPosition(ScreenPosition) : INDEX_NONE;
}

bool AJTSPlayerController::IsSpaceShopOpen() const
{
	return IsValid(ReadableDocumentWidget) || (IsValid(SpaceShopWidget) && SpaceShopWidget->IsShopOpen());
}

void AJTSPlayerController::UpdateShipCarriedDragPreview(const FVector2D& ScreenPosition,const FString& ItemLabel,bool bVisible)
{ UpdateShipCarriedDragPreview(ScreenPosition,ItemLabel,bVisible,INDEX_NONE); }

void AJTSPlayerController::UpdateShipCarriedDragPreview(const FVector2D& ScreenPosition,
	const FString& ItemLabel, bool bVisible, int32 DraggedSlot)
{
	if (IsValid(SpaceShopWidget) && SpaceShopWidget->IsShopOpen()) SpaceShopWidget->UpdateCarriedDragPreview(ScreenPosition, ItemLabel, bVisible);
	else if (const auto* Hud = Cast<AJTSPrototypeHUD>(GetHUD()))
		if (auto* Widget = Hud->GetPrototypeWidget()) Widget->UpdateInventoryDragPreview(ScreenPosition, ItemLabel, bVisible);

}

bool AJTSPlayerController::TryRouteCarriedItemDrop(const FVector2D& ScreenPosition,
	int32 CarriedSlotIndex, FGuid ExpectedInstanceId)
{
	if(TryPlaceInShipScanZone(ScreenPosition,CarriedSlotIndex,ExpectedInstanceId)) return true;
	const int32 Index = GetStellarSlotAtScreenPosition(ScreenPosition);
	if (Index != INDEX_NONE)
	{
		if (auto* PS = GetPlayerState<AJTSPlayerState>())
			PS->GetStellarLoadout()->ServerExchangeInventory(CarriedSlotIndex, ExpectedInstanceId, Index, PS->GetStellarLoadout()->GetSlot(Index).InstanceId);
		return true;
	}
	return IsValid(SpaceShopWidget) && SpaceShopWidget->HandleCarriedItemDrop(ScreenPosition, CarriedSlotIndex, ExpectedInstanceId);
}

bool AJTSPlayerController::IsOverCarriedQuickbar(const FVector2D& ScreenPosition) const
{
	return GetCarriedQuickbarSlotAtPosition(ScreenPosition) != INDEX_NONE;
}

int32 AJTSPlayerController::GetCarriedQuickbarSlotAtPosition(const FVector2D& ScreenPosition) const
{
	const AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
	const UJTSPrototypeHUDWidget* const PrototypeWidget = IsValid(PrototypeHud) ? PrototypeHud->GetPrototypeWidget() : nullptr;
	return IsValid(PrototypeWidget)
		? PrototypeWidget->GetInventorySlotAtScreenPosition(ScreenPosition) : INDEX_NONE;
}

void AJTSPlayerController::OpenInventoryQuantityDialog(int32 SlotIndex, bool bDestroy)
{
	if (!IsLocalController() || !IsNormalGameplayPhase() || IsGameMenuOpen() || IsSpaceShopOpen())
	{
		return;
	}

	AJTSCharacter* const ControlledCharacter = Cast<AJTSCharacter>(GetPawn());
	UJTSInventoryComponent* const Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	if (!IsValid(Inventory))
	{
		return;
	}

	const FJTSItemInstance Item = Inventory->GetItemAtSlot(SlotIndex);
	if (Item.IsEmpty() || Item.StackCount <= 1)
	{
		return;
	}

	if (!IsValid(InventoryQuantityDialog))
	{
		InventoryQuantityDialog = CreateWidget<UJTSInventoryQuantityDialogWidget>(this, UJTSInventoryQuantityDialogWidget::StaticClass());
		if (IsValid(InventoryQuantityDialog))
		{
			InventoryQuantityDialog->AddToViewport(400);
		}
	}

	if (!IsValid(InventoryQuantityDialog) || !InventoryQuantityDialog->OpenForItem(SlotIndex, Item, bDestroy))
	{
		CloseInventoryQuantityDialog();
		return;
	}

	ApplyModalUIInputMode(InventoryQuantityDialog);
}

void AJTSPlayerController::CloseInventoryQuantityDialog()
{
	if (IsValid(InventoryQuantityDialog))
	{
		InventoryQuantityDialog->CloseDialog();
		InventoryQuantityDialog->RemoveFromParent();
		InventoryQuantityDialog = nullptr;
	}

	if (IsLocalController())
	{
		RestoreGameplayInputAfterModal();
	}
}

bool AJTSPlayerController::IsInventoryQuantityDialogOpen() const
{
	return IsValid(InventoryQuantityDialog) && InventoryQuantityDialog->IsDialogOpen();
}

void AJTSPlayerController::OpenGameMenu()
{
	const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	if (!IsLocalController() || (!IsNormalGameplayPhase() && !(State && State->GetSolarHeat().IsTerminal())))
	{
		return;
	}

	if (IsMoonShopOpen())
	{
		CloseMoonShop();
		return;
	}
	if (IsSpaceShopOpen())
	{
		CloseSpaceShop();
		return;
	}
	if (IsStellarItemDialogOpen()) { ApplyModalUIInputMode(StellarItemDialog.Get()); return; }
	if (IsInventoryQuantityDialogOpen())
	{
		CloseInventoryQuantityDialog();
		return;
	}

	AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
	UJTSPrototypeHUDWidget* const PrototypeWidget = IsValid(PrototypeHud) ? PrototypeHud->GetPrototypeWidget() : nullptr;
	if (!IsValid(PrototypeWidget) || PrototypeWidget->IsGameMenuOpen())
	{
		return;
	}

	PrototypeWidget->OpenGameMenu();
	ApplyModalUIInputMode(PrototypeWidget);
}

void AJTSPlayerController::CloseGameMenu()
{
	AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
	if (IsValid(PrototypeHud))
	{
		if (UJTSPrototypeHUDWidget* const PrototypeWidget = PrototypeHud->GetPrototypeWidget())
		{
			PrototypeWidget->CloseGameMenu();
		}
	}

	if (!IsLocalController())
	{
		return;
	}

	if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		IsValid(Manager) && Manager->IsSurfaceGameplayReady())
	{
		ApplySpaceWorldInputMode();
	}
	else if (const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr)
	{
		ApplyInputModeForPhase(GameState->GetGameplayPhase());
	}
}

bool AJTSPlayerController::IsGameMenuOpen() const
{
	const AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
	const UJTSPrototypeHUDWidget* const PrototypeWidget = IsValid(PrototypeHud) ? PrototypeHud->GetPrototypeWidget() : nullptr;
	return IsValid(PrototypeWidget) && PrototypeWidget->IsGameMenuOpen();
}

void AJTSPlayerController::RestoreGameplayInputAfterModal()
{
    bGameplayInputModeActive=false;
	SetAltCursorHeld(false);
	if (!GetWorld() || GetWorld()->bIsTearingDown || IsActorBeingDestroyed()) return;
	if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		IsValid(Manager) && Manager->IsSurfaceGameplayReady())
	{
		ApplySpaceWorldInputMode();
	}
	else if (const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr)
	{
		ApplyInputModeForPhase(GameState->GetGameplayPhase());
	}
}

void AJTSPlayerController::Destroyed()
{
	// Resolve the player before the engine unpossesses it. PawnLeavingGame only runs
	// for one of the disconnect paths and would destroy a possessed shared ship.
	auto* State = GetPlayerState<AJTSPlayerState>();
	if (HasAuthority() && State && !State->IsExpeditionHost() && GetWorld() && !GetWorld()->bIsTearingDown)
	{
		auto* Crew = ResolveExpeditionCharacter();
		auto* Piloted = Cast<AJTSSpacecraftActor>(GetPawn());
		auto* Ship = Piloted ? Piloted : IsValid(Crew) ? Crew->GetBoardedSpacecraft() : nullptr;
		if (IsValid(Crew)) Crew->StowCommunicatorsOnDeparture();
		if (IsValid(Ship)) Ship->ReleaseDepartingOccupant(State);
		if (Piloted)
		{
			UnPossess();
			if (IsValid(Crew)) Crew->Destroy();
		}
	}
	Super::Destroyed();
}

bool AJTSPlayerController::InputKey(const FInputKeyEventArgs& Params)
{
	if (Params.Event==IE_Pressed && (Params.Key==EKeys::Escape || Params.Key==EKeys::RightMouseButton) && GetPawn())
		if (auto* Interaction=GetPawn()->FindComponentByClass<UInteractionComponent>())
			if (const auto* Port=Cast<AJTSMarsEcoStation>(Interaction->GetCurrentInteractable());
				Port && Port->Kind==EJTSEcoPort::Breaker && Interaction->GetInteractionHoldProgress()>0)
			{
				Interaction->CancelInteraction();
				return true;
			}
	if (Params.Event == IE_Pressed)
	{
		if (const auto* Ship = Cast<AJTSSpacecraftActor>(GetPawn()))
		{
			if (Params.Key == EKeys::G && !IsMoveInputIgnored())
			{
				JTSCruiseAssist::Toggle(Ship);
				return true;
			}
			if (JTSCruiseAssist::ManualKey(Params.Key)) JTSCruiseAssist::Cancel(Ship);
		}
	}
	if (Params.Key == EKeys::LeftAlt || Params.Key == EKeys::RightAlt)
	{
		const auto* Crew = Cast<AJTSCharacter>(GetPawn());
		auto* Ship = Cast<AJTSSpacecraftActor>(GetPawn());
		if (!bAltCursorHeld && (Ship || (Crew && Crew->IsBoarded())))
		{
			if (Ship && Params.Event == IE_Pressed && !IsLookInputIgnored() && !IsMoveInputIgnored()
				&& !Ship->IsFlightFreeLooking())
			{
				Ship->SetPilotFreeLook(true);
				// Re-grabbing during the return starts at the visible angle, never at the rear-view heading for steering.
				OrbitFrame = OrbitView = PlayerCameraManager && GetViewTarget() == Ship
					? PlayerCameraManager->GetCameraRotation().Quaternion() : Ship->GetFlightCamera()->GetComponentQuat();
				OrbitAngles = FRotator::ZeroRotator;
				OrbitShip = Ship;
				bPilotOrbit = true;
			}
			if (Ship && Params.Event == IE_Released && (!FSlateApplication::IsInitialized()
				|| !FSlateApplication::Get().GetModifierKeys().IsAltDown()))
				Ship->SetPilotFreeLook(false);
			return true;
		}
		if (Params.Event == IE_Pressed) SetAltCursorHeld(true);
		else if (Params.Event == IE_Released && (!FSlateApplication::IsInitialized()
			|| !FSlateApplication::Get().GetModifierKeys().IsAltDown()))
		{
			SetAltCursorHeld(false);
		}
		return true;
	}

	auto* CrewPawn = Cast<AJTSCharacter>(GetPawn());
	if (CrewPawn && CrewPawn->HasCommunicatorInHand())
	{
		if (Params.Key == EKeys::RightMouseButton)
		{
			if (Params.Event == IE_Released) return Super::InputKey(Params);
			if (Params.Event == IE_Pressed || Params.Event == IE_DoubleClick)
			{
				CrewPawn->BeginKeyCapture(NAME_None);
				CrewPawn->SetCommunicatorFocusHeld(!CrewPawn->IsCommunicatorFocused());
			}
			return true;
		}
		if (Params.Key == EKeys::V) return Super::InputKey(Params);

		if (bAltCursorHeld && CrewPawn->IsFirstPersonView())
		{
			if (Params.Event == IE_Pressed && CrewPawn->CaptureTerminalKey(Params.Key)) return true;
			if (Params.Key == EKeys::LeftMouseButton || Params.Key == EKeys::MouseScrollUp || Params.Key == EKeys::MouseScrollDown)
			{
				CrewPawn->RouteCommunicatorPointer(Params.Key, Params.Event);
				return true;
			}
		}
		if (Params.Key == EKeys::M && Params.Event == IE_Pressed && !IsGameMenuOpen()
			&& !IsInventoryArrangementMode() && !IsSpaceShopOpen() && !IsMoonShopOpen()
			&& !IsStellarItemDialogOpen() && CrewPawn->GetPendingKeyAction().IsNone()
			&& JTSBDeckMap::ToggleFollow(*CrewPawn)) return true;

		if (CrewPawn->IsCommunicatorFocused())
		{
			if (Params.Key == EKeys::Escape)
			{
				if (Params.Event == IE_Pressed) CrewPawn->SetCommunicatorFocusHeld(false);
				return true;
			}
			if (Params.Key == EKeys::F)
			{
				if (Params.Event == IE_Pressed)
				{
					if (auto* Scanner = CrewPawn->FindComponentByClass<UJTSHandScannerComponent>())
						Scanner->RequestScan();
				}
				return true;
			}
		}
	}
	if (Params.Event == IE_Pressed && Params.Key == EKeys::I && IsNormalGameplayPhase()
		&& !IsGameMenuOpen() && !IsSpaceShopOpen() && !IsMoonShopOpen() && !IsStellarItemDialogOpen())
	{
		SetInventoryArrangementMode(!bInventoryArrangementMode);
		return true;
	}
	if (Params.Event == IE_Pressed && Params.Key == EKeys::Escape)
	{
		if (IsInventoryQuantityDialogOpen())
		{
			CloseInventoryQuantityDialog();
			return true;
		}
		if (IsSpaceShopOpen())
		{
			CloseSpaceShop();
			return true;
		}
		if (IsMoonShopOpen())
		{
			CloseMoonShop();
			return true;
		}
		if (IsGameMenuOpen())
		{
			CloseGameMenu();
			return true;
		}
		const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
		if (IsNormalGameplayPhase() || (State && State->GetSolarHeat().IsTerminal()))
		{
			OpenGameMenu();
			return true;
		}
	}

	if (Params.Event == IE_Pressed && Params.Key == EKeys::E && (IsMoonShopOpen() || IsSpaceShopOpen()))
	{
		if (IsSpaceShopOpen()) { CloseSpaceShop(); } else { CloseMoonShop(); }
		return true;
	}

	if (bAltCursorHeld && Params.Event != IE_Released) return true;
	return Super::InputKey(Params);
}

void AJTSPlayerController::SetAltCursorHeld(bool bHeld)
{
	if (!IsLocalController() || bAltCursorHeld == bHeld) return;
	if (bHeld && (!bGameplayInputModeActive || !IsNormalGameplayPhase())) return;

	bAltCursorHeld = bHeld;
	if (!bHeld)
	{
		if (auto* CrewPawn = Cast<AJTSCharacter>(GetPawn())) CrewPawn->ReleaseCommunicatorCursor();
		if (auto* Hud = Cast<AJTSPrototypeHUD>(GetHUD()))
		{
			if (auto* Widget = Hud->GetPrototypeWidget()) Widget->CancelInventoryDrag();
		}
		if (FSlateApplication::IsInitialized()) FSlateApplication::Get().ReleaseAllPointerCapture();
		SetIgnoreLookInput(false);
		SetIgnoreMoveInput(false);
		if (bGameplayInputModeActive) RestoreGameplayInputAfterModal();
		return;
	}

	FInputModeGameAndUI Mode;
	Mode.SetHideCursorDuringCapture(false);
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::LockAlways);
	if (const auto* LocalPlayer = GetLocalPlayer(); LocalPlayer && LocalPlayer->ViewportClient)
		Mode.SetWidgetToFocus(LocalPlayer->ViewportClient->GetGameViewportWidget());
	SetInputMode(Mode);
	bShowMouseCursor = true;
	SetIgnoreLookInput(true);
	SetIgnoreMoveInput(true);
	if (PlayerInput) PlayerInput->FlushPressedKeys();
}

void AJTSPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	// A widget or focus change can swallow Alt-up.
	auto* Ship = Cast<AJTSSpacecraftActor>(GetPawn());
	if (IsLocalController() && (bAltCursorHeld || (Ship && Ship->IsFlightFreeLooking()))
		&& FSlateApplication::IsInitialized()
		&& (!FSlateApplication::Get().GetModifierKeys().IsAltDown() || !FSlateApplication::Get().IsActive()))
	{
		if (bAltCursorHeld) SetAltCursorHeld(false);
		if (Ship) Ship->SetPilotFreeLook(false);
	}
}

void AJTSPlayerController::AddFlightOrbitInput(AJTSSpacecraftActor* Ship, float Yaw, float Pitch)
{
	if (!IsLocalController() || !IsValid(Ship) || IsLookInputIgnored() || GetViewTarget() != Ship) return;
	const auto* Crew = Cast<AJTSCharacter>(GetPawn());
	const bool bPilot = GetPawn() == Ship;
	if (bPilot ? !Ship->IsFlightFreeLooking() : (!Crew || Crew->GetBoardedSpacecraft() != Ship)) return;
	if (OrbitShip.Get() != Ship || bPilotOrbit != bPilot)
	{
		OrbitShip = Ship;
		bPilotOrbit = bPilot;
		OrbitFrame = OrbitView = Ship->GetFlightCamera()->GetComponentQuat();
		OrbitAngles = FRotator::ZeroRotator;
	}
	OrbitAngles.Yaw = FRotator::NormalizeAxis(OrbitAngles.Yaw + Yaw);
	OrbitAngles.Pitch = FMath::Clamp(OrbitAngles.Pitch + Pitch, -89., 89.);
}

void AJTSPlayerController::UpdateFlightOrbit(float DeltaSeconds)
{
	auto* Ship = Cast<AJTSSpacecraftActor>(GetViewTarget());
	const auto* Crew = Cast<AJTSCharacter>(GetPawn());
	const bool bPilot = Ship && GetPawn() == Ship;
	const auto* State = GetWorld()->GetGameState<AJTSGameState>();
	if (!Ship || (!bPilot && (!Crew || Crew->GetBoardedSpacecraft() != Ship))
		|| (State && State->GetSolarHeat().IsTerminal()))
	{
		OrbitShip.Reset();
		return;
	}
	if (OrbitShip.Get() != Ship || bPilotOrbit != bPilot) OrbitShip.Reset();

	// Rotate the entire boom offset so zoom, acceleration pullback, impact and FOV survive.
	// Only modify this controller's POV, even when another local player drives the same ship.
	const FVector Pivot = Ship->GetFlightViewPivot(Crew);
	const bool bChase = bPilot && !Ship->IsFlightFreeLooking()
		&& Ship->GetFlightState() == EJTSSpacecraftFlightState::Flying;
	if (!bChase && !OrbitShip.IsValid() && Pivot == Ship->GetActorLocation()) return;
	FMinimalViewInfo View = PlayerCameraManager->GetCameraCacheView();
	const FQuat Base = View.Rotation.Quaternion();
	FQuat Chase = Base;
	if (bChase)
	{
		// Align the projected wing line after spring-arm lag, keeping the mouse sight line.
		// A side-on view during boarding has no stable projected right axis.
		const FVector Sight = Base.GetForwardVector();
		const double Facing = FVector::DotProduct(Sight, Ship->GetActorForwardVector());
		const auto* Hull = Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
		if (Facing > 0. && (!Hull || !Hull->bDisabled))
		{
			const FQuat Level = FRotationMatrix::MakeFromXY(Sight, Ship->GetActorRightVector()).ToQuat();
			Chase = FQuat::Slerp(Base, Level, FMath::SmoothStep(0., .15, Facing));
			View.Rotation = Chase.Rotator();
		}
	}
	if (OrbitShip.IsValid())
	{
		const bool bReturn = bPilot && !Ship->IsFlightFreeLooking();
		const FQuat Target = bReturn ? Chase : OrbitFrame * OrbitAngles.Quaternion();
		const double Dt = FMath::Max(0.f, DeltaSeconds);
		const double Error = OrbitView.AngularDistance(Target);
		double Alpha = 1. - FMath::Exp(-(bReturn ? 12. : 32.) * Dt);
		if (bReturn) Alpha = FMath::Min(Alpha, FMath::DegreesToRadians(420.) * Dt / FMath::Max(Error, UE_DOUBLE_SMALL_NUMBER));
		OrbitView = FQuat::Slerp(OrbitView, Target, Alpha).GetNormalized();
		if (OrbitView.AngularDistance(Target) < FMath::DegreesToRadians(.05))
		{
			OrbitView = Target;
			if (bReturn) OrbitShip.Reset();
		}
		View.Rotation = OrbitView.Rotator();
	}
	const FVector LocalOffset = Base.UnrotateVector(View.Location - Ship->GetActorLocation());
	View.Location = Pivot + View.Rotation.RotateVector(LocalOffset);
	PlayerCameraManager->SetCameraCachePOV(View);
}

void AJTSPlayerController::UpdateCameraManager(float DeltaSeconds)
{
	// Passengers keep their character pawn. Boarding, seats and possession can replicate
	// in any order, so reconcile the local view before sampling the camera.
	if (IsLocalController() && PlayerCameraManager)
	{
		AJTSCharacter* const Crew = Cast<AJTSCharacter>(GetPawn());
		AJTSSpacecraftActor* const Ship = Crew ? Crew->GetBoardedSpacecraft() : nullptr;
		if (IsValid(Ship))
		{
			AActor* const View = GetViewTarget();
			if (View == Ship)
			{
				PassengerCameraShip = Ship;
			}
			else if (View == Crew && Ship->IsPlayerBoarded(Crew)
				&& AJTSSpaceWorldManager::FindSpaceWorldManager(this))
			{
				SetSpacecraftCameraViewTarget(Ship);
				PassengerCameraShip = Ship;
			}
		}
		else if (PassengerCameraShip.IsValid())
		{
			if (Crew && GetViewTarget() == PassengerCameraShip.Get())
			{
				RestoreCharacterCameraViewTarget(Crew);
			}
			PassengerCameraShip.Reset();
		}
	}
	Super::UpdateCameraManager(DeltaSeconds);
	const float PreviousSporeBlend = SporeViewBlend;
	SporeViewBlend = 0.f;
	if (IsLocalController() && PlayerCameraManager) UpdateFlightOrbit(DeltaSeconds);
	if (IsLocalController() && PlayerCameraManager && GetWorld()->GetFirstPlayerController() == this)
	{
		const auto* State = GetWorld()->GetGameState<AJTSGameState>();
		if (State && State->GetActiveSpacecraft())
			if (const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this))
			{
				int32 Width, Height;
				GetViewportSize(Width, Height);
				Manager->CompressedSpace->UpdateStellarView(PlayerCameraManager->GetCameraLocation(),
					State->GetActiveSpacecraft(), PlayerCameraManager->GetFOVAngle(), Width);
			}
	}
	if (IsLocalController() && GetViewTarget() == GetPawn())
	{
		if (auto* CrewPawn = Cast<AJTSCharacter>(GetPawn()))
		{
			CrewPawn->UpdateCommunicatorView(*this);
			// The view may be several metres behind or above a player still breathing spores.
			const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
			const FVector Head = AJTSFacilityHazard::GetSporeSampleLocation(*CrewPawn);
			const auto* Fog = Perception ? Perception->ImmersedFog(Head) : nullptr;
			if (PlayerCameraManager && (Fog || PreviousSporeBlend > 0.f))
			{
				// Fade on crossing the surface. This is purely optical, damage uses the current sample.
				const float Blend = FMath::FInterpConstantTo(PreviousSporeBlend, Fog ? 1.f : 0.f,
					DeltaSeconds, Fog ? 7.5f : 2.1f);
				if (Fog && (!SporeView || SporeView->Parent != Fog->ImmersedView))
					SporeView = UMaterialInstanceDynamic::Create(Fog->ImmersedView, this);
				if (SporeView && Blend > 0.f)
				{
					const FVector Offset = Head - PlayerCameraManager->GetCameraLocation();
					SporeView->SetVectorParameterValue(TEXT("HeadOffset"), FLinearColor(Offset.X, Offset.Y, Offset.Z, Blend));
					FPostProcessSettings Settings;
					Settings.AddBlendable(SporeView, 1.f);
					PlayerCameraManager->AddCachedPPBlend(Settings, 1.f);
					SporeViewBlend = Blend;
				}
			}
		}
	}
}

void AJTSPlayerController::UpdateHiddenComponents(const FVector& ViewLocation, TSet<FPrimitiveComponentId>& Hidden)
{
	Super::UpdateHiddenComponents(ViewLocation, Hidden);
	// Avoid integrating through the third-person spring arm a second time. View-local only.
	if (SporeViewBlend >= 1.f)
		if (const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
			Perception->HideSporeMeshes(Hidden);
}

void AJTSPlayerController::ServerRequestDebugPlanet_Implementation(FName PlanetId, bool bSetDefault)
{
	if (auto* Debug = AJTSSpaceDebugTravelManager::Find(this)) Debug->Request(this, PlanetId, bSetDefault);
}

void AJTSPlayerController::ServerSetDebugNavigationCoordinate_Implementation(FName CoordinateId, bool bShow)
{
	const auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (!Debug || !Debug->CanUse(this)) return;
	if (auto* State = GetWorld()->GetGameState<AJTSGameState>())
		State->SetDebugNavigationCoordinate(CoordinateId, bShow);
}

void AJTSPlayerController::ServerRequestDebugAccessPermit_Implementation(FName PermitId)
{
	if (auto* Debug = AJTSSpaceDebugTravelManager::Find(this)) Debug->GrantAccessPermit(this,PermitId);
}

void AJTSPlayerController::ServerRequestDebugStageShortcut_Implementation(FName ShortcutId)
{
	if (auto* Debug = AJTSSpaceDebugTravelManager::Find(this)) Debug->ApplyStageShortcut(this, ShortcutId);
}

static UJTSExpeditionSubsystem* PrepareDebugBM(AJTSPlayerController* Controller, AJTSSpaceDebugTravelManager* Debug)
{
	auto* Game = Controller->GetGameInstance();
	auto* Expedition = Game ? Game->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
	if (!Expedition) return nullptr;
	const auto* State = Controller->GetWorld()->GetGameState<AJTSGameState>();
	for (const auto& Entry : Debug->GetStageShortcuts())
		if (Entry.bBMUpgradePrerequisite && Entry.ToggleCredential.IsNone() && State && !Entry.IsActive(*State))
			Debug->ApplyStageShortcut(Controller, Entry.Id);
	return Expedition;
}

void AJTSPlayerController::ServerRequestDebugMarsBMUpgradePoint_Implementation()
{
	auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (!HasAuthority() || !Debug || !Debug->CanUse(this)) return;
	if (auto* Expedition = PrepareDebugBM(this, Debug)) Expedition->GrantDebugMarsBMUpgradePoint();
}

void AJTSPlayerController::ServerRequestDebugVermicake_Implementation(int32 Delta)
{
	if (!HasAuthority() || !Algo::Find(DebugVermicakeDeltas, Delta)) return;
	auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (!Debug || !Debug->CanUse(this)) return;

	if (Delta > 0)
	{
		auto* Expedition = PrepareDebugBM(this, Debug);
		if (!Expedition) return;
		// Delta counts finished drops, so only roll each block's weight and amber quality.
		const auto& Battery = Expedition->GetSnapshot().MarsBMBattery;
		FRandomStream Random(FMath::Rand());
		int32 Grams = 0;
		for (int32 Index = 0; Index < Delta; ++Index)
		{
			bool bAmber;
			Grams += Battery.RollGrams(Random, bAmber);
		}
		Expedition->DepositBM(Delta, Grams);
		return;
	}

	auto* ControlledCharacter = ResolveExpeditionCharacter();
	auto* Inventory = IsValid(ControlledCharacter) ? ControlledCharacter->GetInventoryComponent() : nullptr;
	if (!Inventory) return;
	constexpr auto ItemId = EJTSItemId::Vermicake;
	const int32 Count = FMath::Min(-Delta, Inventory->GetItemCount(ItemId));
	if (Count > 0) Inventory->TryRemoveItem(ItemId, Count);
}

void AJTSPlayerController::ServerRequestDebugMaxAbilities_Implementation()
{
	const auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	auto* State = GetPlayerState<AJTSPlayerState>();
	if (!HasAuthority() || !Debug || !Debug->IsAvailable() || !State) return;

	State->MaxAbilityRanks();
	if (auto* ControlledCharacter = ResolveExpeditionCharacter(); IsValid(ControlledCharacter))
	{
		auto* Health = ControlledCharacter->GetHealthComponent();
		auto* Stamina = ControlledCharacter->GetStaminaComponent();
		if (Health) Health->Heal(Health->GetMaxHealth());
		if (Stamina) Stamina->Restore(Stamina->GetMaxStamina());
		ControlledCharacter->ForceNetUpdate();
	}
	if (auto* Game = GetGameInstance())
		if (auto* Expedition = Game->GetSubsystem<UJTSExpeditionSubsystem>()) Expedition->RequestSave();
}

void AJTSPlayerController::ServerRequestDebugReturnToShip_Implementation()
{
	const auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (!HasAuthority() || !Debug || !Debug->IsAvailable()) return;

	if (auto* Landing = AJTSPlanetLandingManager::FindPlanetLandingManager(this))
		Landing->ReturnPlayerToLandedSpacecraft(this);
}

void AJTSPlayerController::ServerSetDebugInvulnerable_Implementation(bool bEnabled)
{
	if (!HasAuthority()) return;
	const auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (bEnabled && (!Debug || !Debug->IsAvailable())) return;
	bDebugInvulnerable = bEnabled;
	ApplyDebugInvulnerability();
	ForceNetUpdate();
}

void AJTSPlayerController::ServerSetDebugOneHitKill_Implementation(bool bEnabled)
{
	if (!HasAuthority()) return;
	const auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (bEnabled && (!Debug || !Debug->IsAvailable())) return;
	bDebugOneHitKill = bEnabled;
	ForceNetUpdate();
}

bool AJTSPlayerController::IsDebugOneHitKillEnabled() const
{
	const auto* Debug = bDebugOneHitKill ? AJTSSpaceDebugTravelManager::Find(this) : nullptr;
	return Debug && Debug->IsAvailable();
}

AJTSCharacter* AJTSPlayerController::ResolveExpeditionCharacter() const
{
	if (const auto* Ship = Cast<AJTSSpacecraftActor>(GetPawn()))
	{
		for (const auto& Occupant : Ship->GetOccupants())
		{
			if (Occupant.PlayerState == GetPlayerState<AJTSPlayerState>()) return Occupant.Character;
		}
	}
	return Cast<AJTSCharacter>(GetPawn());
}

void AJTSPlayerController::ApplyDebugInvulnerability()
{
	if (!HasAuthority()) return;
	const auto* Debug = AJTSSpaceDebugTravelManager::Find(this);
	if (!Debug || !Debug->IsAvailable()) bDebugInvulnerable = false;
	if (auto* ControlledCharacter = ResolveExpeditionCharacter(); IsValid(ControlledCharacter))
	{
		if (auto* Health = ControlledCharacter->GetHealthComponent()) Health->SetInvulnerable(bDebugInvulnerable);
	}
}

bool AJTSPlayerController::IsNormalGameplayPhase() const
{
	if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		IsValid(Manager) && Manager->IsSurfaceGameplayReady())
	{
		return true;
	}

	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	return IsValid(GameState) && (GameState->IsEarthCollectionActive() || GameState->IsMoonExploration() || GameState->IsSpaceFlight());
}

void AJTSPlayerController::BindGameState()
{
	if (!IsLocalController())
	{
		return;
	}

	AJTSGameState* const NewGameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	if (BoundGameState.Get() != NewGameState)
	{
		if (AJTSGameState* const PreviousGameState = BoundGameState.Get())
		{
			PreviousGameState->OnGameplayPhaseChanged.RemoveDynamic(this, &AJTSPlayerController::HandleGameplayPhaseChanged);
		}

		BoundGameState = NewGameState;
		if (NewGameState != nullptr)
		{
			NewGameState->OnGameplayPhaseChanged.AddUniqueDynamic(this, &AJTSPlayerController::HandleGameplayPhaseChanged);
		}
	}

	if (NewGameState != nullptr)
	{
		if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
			IsValid(Manager) && Manager->IsSurfaceGameplayReady())
		{
			ApplySpaceWorldInputMode();
		}
		else
		{
			ApplyInputModeForPhase(NewGameState->GetGameplayPhase());
		}
	}
}

void AJTSPlayerController::ScheduleGameStateBind()
{
	if (!IsLocalController() || GetWorld() == nullptr)
	{
		return;
	}
	GameStateBindingRetryCount = 0;
	GetWorld()->GetTimerManager().SetTimer(
		GameStateBindingRetryTimer,
		this,
		&AJTSPlayerController::RetryBindGameState,
		0.05f,
		false);
}

void AJTSPlayerController::RetryBindGameState()
{
	if (!IsLocalController() || GetWorld() == nullptr)
	{
		return;
	}

	BindGameState();
	++GameStateBindingRetryCount;
	const AJTSGameState* const CurrentState = GetWorld()->GetGameState<AJTSGameState>();
	if ((CurrentState == nullptr || BoundGameState.Get() != CurrentState || GameStateBindingRetryCount < 8)
		&& GameStateBindingRetryCount < 40)
	{
		GetWorld()->GetTimerManager().SetTimer(
			GameStateBindingRetryTimer,
			this,
			&AJTSPlayerController::RetryBindGameState,
			0.10f,
			false);
	}
}

void AJTSPlayerController::RefreshGameplayInputAfterPossess()
{
	if (!IsLocalController())
	{
		return;
	}

	if (AJTSCharacter* const CharacterPawn = Cast<AJTSCharacter>(GetPawn()))
	{
		CharacterPawn->EnsureGameplayInputMapping();
	}
	else if (AJTSSpacecraftActor* const SpacecraftPawn = Cast<AJTSSpacecraftActor>(GetPawn()))
	{
		SpacecraftPawn->EnsureFlightInputMapping();
		SetSpacecraftCameraViewTarget(SpacecraftPawn);
	}
	BindGameState();
	ScheduleGameStateBind();
	if (const AJTSGameState* const State = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr)
	{
		ApplyInputModeForPhase(State->GetGameplayPhase());
	}
}

void AJTSPlayerController::ApplyInputModeForPhase(EJTSGameplayPhase GameplayPhase)
{
	if (!IsLocalController())
	{
		return;
	}
	if (IsStellarItemDialogOpen()) { ApplyModalUIInputMode(StellarItemDialog.Get()); return; }
	if (IsInventoryQuantityDialogOpen())
	{
		ApplyModalUIInputMode(InventoryQuantityDialog);
		return;
	}

	if (IsGameMenuOpen())
	{
		return;
	}

	switch (GameplayPhase)
	{
	case EJTSGameplayPhase::WaitingToStart:
	{
		if (IsPreLaunchLobbyWorld())
		{
			ShowLobby();
			ApplyPreLaunchLobbyInputMode();
		}
		else
		{
			// Earth may briefly expose its default replicated phase while the GameState arrives.
			// It is not a lobby; preserve game ownership of the viewport until its real phase lands.
			HideLobby();
			ApplyEarthCollectionInputMode();
		}
		break;
	}

	case EJTSGameplayPhase::EarthCaptureFailure:
	case EJTSGameplayPhase::MoonArrivalSuccess:
	{
		// The result card has active Restart/Quit controls. It must own the cursor and keyboard just
		// like the pause menu and store, while the world is still allowed to run behind it.
		HideLobby();
		AJTSPrototypeHUD* const PrototypeHud = Cast<AJTSPrototypeHUD>(GetHUD());
		UJTSPrototypeHUDWidget* const PrototypeWidget = IsValid(PrototypeHud) ? PrototypeHud->GetPrototypeWidget() : nullptr;
		ApplyModalUIInputMode(PrototypeWidget);
		break;
	}

	case EJTSGameplayPhase::Launching:
	{
		bGameplayInputModeActive = false;
		SetAltCursorHeld(false);
		HideLobby();
		FInputModeGameOnly InputMode;
		InputMode.SetConsumeCaptureMouseDown(true);
		SetInputMode(InputMode);
		bShowMouseCursor = false;
		bEnableClickEvents = false;
		bEnableMouseOverEvents = false;
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		break;
	}

	case EJTSGameplayPhase::EarthCollection:
		HideLobby();
		ApplyEarthCollectionInputMode();
		break;

	case EJTSGameplayPhase::MoonExploration:
		HideLobby();
		ApplyEarthCollectionInputMode();
		break;

	case EJTSGameplayPhase::SpaceFlight:
		HideLobby();
		ApplySpaceWorldInputMode();
		break;

	case EJTSGameplayPhase::EarthCollectionFinished:
	{
		bGameplayInputModeActive = false;
		SetAltCursorHeld(false);
		HideLobby();
		FInputModeGameOnly InputMode;
		InputMode.SetConsumeCaptureMouseDown(true);
		SetInputMode(InputMode);
		bShowMouseCursor = false;
		bEnableClickEvents = false;
		bEnableMouseOverEvents = false;
		SetIgnoreMoveInput(true);
		SetIgnoreLookInput(true);
		break;
	}

	default:
		break;
	}
}

void AJTSPlayerController::HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase)
{
	if (IsGameMenuOpen())
	{
		CloseGameMenu();
	}
	if (NewGameplayPhase != EJTSGameplayPhase::MoonExploration)
	{
		CloseMoonShop();
	}
	if (const AJTSSpaceWorldManager* const Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
		IsValid(Manager) && Manager->IsSurfaceGameplayReady())
	{
		ApplySpaceWorldInputMode();
		return;
	}

	ApplyInputModeForPhase(NewGameplayPhase);
}

void AJTSPlayerController::ShowLobby()
{
	if (!IsLocalController() || !IsPreLaunchLobbyWorld()) return;
	if (LobbyWidget == nullptr)
	{
		const TSubclassOf<UUserWidget> WidgetClass = PreLaunchLobbyWidgetClass.IsNull()
			? UJTSPreLaunchLobbyWidget::StaticClass()
			: PreLaunchLobbyWidgetClass.LoadSynchronous();
		LobbyWidget = CreateWidget<UUserWidget>(this, WidgetClass != nullptr ? WidgetClass : TSubclassOf<UUserWidget>(UJTSPreLaunchLobbyWidget::StaticClass()));
		if (LobbyWidget != nullptr)
		{
			LobbyWidget->AddToViewport(90);
			UE_LOG(LogTemp, Log, TEXT("Jump to Space pre-launch lobby widget %s is visible for local controller %s."), *GetNameSafe(LobbyWidget->GetClass()), *GetName());
		}
	}
	if (LobbyWidget != nullptr) LobbyWidget->SetVisibility(ESlateVisibility::Visible);
}

void AJTSPlayerController::HideLobby()
{
	if (LobbyWidget != nullptr)
	{
		LobbyWidget->RemoveFromParent();
		LobbyWidget = nullptr;
	}
}

bool AJTSPlayerController::TryPlaceInShipScanZone(const FVector2D& Position,int32 Slot,FGuid ExpectedId)
{
	if(IsOverCarriedQuickbar(Position)) return false;
	const auto* State=GetWorld()->GetGameState<AJTSGameState>(); auto* Ship=State?State->GetActiveSpacecraft():nullptr;
	if(!Ship || !Ship->Scanner->IsZoneActive() || !GetPawn()) return false;
	FVector2D Pixel,Viewport; USlateBlueprintLibrary::AbsoluteToViewport(this,Position,Pixel,Viewport);
	FVector Origin,Direction; if(!DeprojectScreenPositionToWorld(Pixel.X,Pixel.Y,Origin,Direction)) return false;
	const FTransform Ground=Ship->Scanner->GetGroundFrame(); const FVector Normal=Ground.GetUnitAxis(EAxis::Z);
	const double Dot=FVector::DotProduct(Direction,Normal); if(FMath::Abs(Dot)<.001) return false;
	const double Distance=FVector::DotProduct(Ground.GetLocation()-Origin,Normal)/Dot;
	if(Distance<=0 || !Ship->Scanner->ContainsPoint(Origin+Direction*Distance+Normal*2)) return false;
	if(FVector::DistSquared(GetPawn()->GetActorLocation(),Ground.GetLocation())>FMath::Square(400.f)) return false;
	ServerPlaceShipScanSample(Ship,Slot,ExpectedId); return true;
}
void AJTSPlayerController::ServerPlaceShipScanSample_Implementation(AJTSSpacecraftActor* Ship,int32 Slot,FGuid ExpectedId)
{ if(IsValid(Ship) && !Ship->Scanner->PlaceCarriedSample(GetPawn(),Slot,ExpectedId)) ClientAnalysisFeedback(FText::FromString(TEXT("请靠近扫描区并确认物品仍在背包中。"))); }
void AJTSPlayerController::ServerRetrieveScannerCargo_Implementation(AJTSSpacecraftActor* Ship,int32 Slot,FGuid ExpectedId)
{
	const bool OK=IsValid(Ship) && Ship->Scanner->RetrieveCargo(GetPawn(),Slot,ExpectedId);
	ClientAnalysisFeedback(FText::FromString(OK?TEXT("已领取。 "):TEXT("请靠近中央舱屏幕，并为背包腾出空间。")));
}
void AJTSPlayerController::ClientAnalysisFeedback_Implementation(const FText& Message)
{
    if (auto* CrewPawn = Cast<AJTSCharacter>(GetPawn()); CrewPawn && CrewPawn->IsCommunicatorFocused())
    {
        if (auto* Display = CrewPawn->FindComponentByClass<UJTSCommunicatorDisplay>())
        {
            if (auto* Screen = Cast<UJTSCommunicatorScreen>(Display->GetUserWidgetObject()))
            {
                Screen->SetAnalysisFeedback(Message);
                return;
            }
        }
    }
    if (!Message.IsEmpty()) ClientShowExpeditionNotice(Message);
}

void AJTSPlayerController::ClientReadDocument_Implementation(UJTSReadableDocumentData* Document)
{
    if (!Document || !IsLocalController()) return;
    CloseSpaceShop();
    CloseReadableDocument();
    ReadableDocumentWidget=CreateWidget<UJTSReadableDocumentWidget>(this);
    if (ReadableDocumentWidget) { ReadableDocumentWidget->ShowDocument(Document); ReadableDocumentWidget->AddToViewport(360); ApplyModalUIInputMode(ReadableDocumentWidget); }
}
void AJTSPlayerController::CloseReadableDocument()
{
    if (ReadableDocumentWidget) { ReadableDocumentWidget->RemoveFromParent(); ReadableDocumentWidget=nullptr; RestoreGameplayInputAfterModal(); }
}
