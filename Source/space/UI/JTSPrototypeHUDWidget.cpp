#include "space/UI/JTSPrototypeHUDWidget.h"
#include "space/UI/JTSExpeditionOverlay.h"
#include "Components/NativeWidgetHost.h"
#include "space/UI/SJTSHallRadar.h"
#include "space/UI/SJTSGreenhouseRadar.h"
#include "space/UI/SJTSB3TacticalMap.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SBorder.h"
#include "space/UI/JTSVitalsRowWidget.h"
#include "Components/Overlay.h"
#include "Components/OverlaySlot.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHandScannerComponent.h"
// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Ships/JTSShipDockActor.h"
#include "space/Items/JTSMaterialProcessingRecipes.h"
#include "space/UI/JTSSpaceDebugWidget.h"

#include "Blueprint/WidgetTree.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CapsuleComponent.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/HorizontalBox.h"
#include "Components/HorizontalBoxSlot.h"
#include "Components/ProgressBar.h"
#include "Components/SizeBox.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Components/VerticalBoxSlot.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/Level.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "InputCoreTypes.h"
#include "Math/RotationMatrix.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Styling/SlateTypes.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Brushes/SlateColorBrush.h"
#include "space/Components/JTSCarryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSPlanetGravityComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Planets/Mars/JTSWormInfestation.h"
#include "space/Components/JTSStaminaComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSMeleeComponent.h"
#include "space/Components/JTSMiningStrikeComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSStellarWeaponComponent.h"
#include "space/Components/JTSStellarAbilityComponent.h"
#include "space/UI/JTSStellarLoadoutPanel.h"
#include "space/UI/SJTSStellarLoadoutView.h"
#include "space/UI/JTSGameUILayout.h"
#include "space/Components/JTSStellarLoadoutComponent.h"
#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "space/Components/JTSSpacecraftInterferenceComponent.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Components/JTSSpacecraftLandingSupportComponent.h"
#include "space/Components/JTSSpacecraftSurfaceEnvelopeComponent.h"
#include "space/Core/JTSGameInstance.h"
#include "space/Interaction/IInteractable.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "space/Items/JTSResourcePickupActor.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSOnlineSessionSubsystem.h"
#include "space/Systems/JTSVoiceSubsystem.h"
#include "space/UI/JTSCircularProgressWidget.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "space/UI/JTSCelestialMarkerWidget.h"
#include "space/UI/JTSCelestialNavigationLibrary.h"
#include "space/Planets/Moon/JTSMoonResourceActor.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/World/JTSPlanetSurfaceAttachment.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/Components/JTSNestBlockadeComponent.h"
#include "space/Planets/Moon/JTSMoonSurfaceController.h"
#include "space/Planets/Moon/JTSMoonSurfaceGameplaySettings.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetLandingManager.h"
#include "space/World/JTSSurfacePlacementBounds.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
	constexpr float NavigationInset = UJTSSpaceDebugWidget::TabWidth + 10.f;
	constexpr float RevealTime = .60f;
	constexpr float RevealSwitchTime = .28f;
	const FLinearColor RevealColor(.46f, 1.f, .91f);

	struct FDiscoveryRevealStyle
	{
		explicit FDiscoveryRevealStyle(float Age)
		{
			if (Age >= RevealTime) return;
			bHideName = Age < RevealSwitchTime;
			if (bHideName)
			{
				const float Charge = FMath::SmoothStep(0.f, RevealSwitchTime, Age);
				Glow = .48f + .45f * Charge + .07f * FMath::Sin(Age * 54.f);
				Scale = 1.f + .075f * Charge;
			}
			else
			{
				const float Release = (Age - RevealSwitchTime) / (RevealTime - RevealSwitchTime);
				Glow = FMath::Square(1.f - Release);
				Scale = 1.f + .24f * (1.f - Release) * FMath::Cos(Release * 9.f);
			}
		}

		float Glow = 0.f;
		float Scale = 1.f;
		bool bHideName = false;
	};

	UCanvasPanelSlot* AddCanvasChild(
		UCanvasPanel* Parent,
		UWidget* Child,
		const FAnchors& Anchors,
		const FVector2D& Position,
		const FVector2D& Size,
		const FVector2D& Alignment = FVector2D::ZeroVector)
	{
		if (Parent == nullptr || Child == nullptr)
		{
			return nullptr;
		}

		UCanvasPanelSlot* const Slot = Parent->AddChildToCanvas(Child);
		if (Slot != nullptr)
		{
			Slot->SetAnchors(Anchors);
			Slot->SetAlignment(Alignment);
			Slot->SetPosition(Position);
			Slot->SetSize(Size);
		}

		return Slot;
	}

	UTextBlock* MakeTextBlock(
		UWidgetTree* WidgetTree,
		const FName& Name,
		const FString& Text,
		float FontSize,
		const FLinearColor& Color,
		ETextJustify::Type Justification = ETextJustify::Left)
	{
		if (WidgetTree == nullptr)
		{
			return nullptr;
		}

		UTextBlock* const TextBlock = WidgetTree->ConstructWidget<UTextBlock>(UTextBlock::StaticClass(), Name);
		if (TextBlock == nullptr)
		{
			return nullptr;
		}

		TextBlock->SetText(FText::FromString(Text));
		TextBlock->SetFont(FCoreStyle::GetDefaultFontStyle(FName(TEXT("Bold")), FontSize));
		TextBlock->SetColorAndOpacity(FSlateColor(Color));
		TextBlock->SetShadowColorAndOpacity(FLinearColor(0.0f, 0.0f, 0.0f, 0.85f));
		TextBlock->SetShadowOffset(FVector2D(2.0f, 2.0f));
		TextBlock->SetJustification(Justification);
		TextBlock->SetAutoWrapText(true);
		return TextBlock;
	}

	UBorder* MakeBorder(
		UWidgetTree* WidgetTree,
		const FName& Name,
		const FLinearColor& Color,
		float Padding = 0.0f)
	{
		if (WidgetTree == nullptr)
		{
			return nullptr;
		}

		UBorder* const Border = WidgetTree->ConstructWidget<UBorder>(UBorder::StaticClass(), Name);
		if (Border != nullptr)
		{
			Border->SetBrushColor(Color);
			Border->SetPadding(FMargin(Padding));
			Border->SetHorizontalAlignment(HAlign_Fill);
			Border->SetVerticalAlignment(VAlign_Fill);
		}
		return Border;
	}

	void AddVerticalChild(
		UVerticalBox* Parent,
		UWidget* Child,
		const FMargin& Padding,
		EHorizontalAlignment HorizontalAlignment = HAlign_Fill)
	{
		if (Parent == nullptr || Child == nullptr)
		{
			return;
		}

		if (UVerticalBoxSlot* const Slot = Parent->AddChildToVerticalBox(Child))
		{
			Slot->SetPadding(Padding);
			Slot->SetHorizontalAlignment(HorizontalAlignment);
			Slot->SetVerticalAlignment(VAlign_Center);
		}
	}

	UButton* MakeButton(UWidgetTree* WidgetTree, const FName& Name, const FString& Label)
	{
		if (WidgetTree == nullptr)
		{
			return nullptr;
		}

		UButton* const Button = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), Name);
		if (Button == nullptr)
		{
			return nullptr;
		}

		Button->SetBackgroundColor(FLinearColor(0.08f, 0.35f, 0.58f, 1.0f));
		Button->SetColorAndOpacity(FLinearColor::White);
		UTextBlock* const ButtonLabel = MakeTextBlock(
			WidgetTree,
			*FString::Printf(TEXT("%s_Label"), *Name.ToString()),
			Label,
			24.0f,
			FLinearColor::White,
			ETextJustify::Center);
		if (ButtonLabel != nullptr)
		{
			Button->SetContent(ButtonLabel);
		}
		return Button;
	}

}

bool UJTSPrototypeHUDWidget::OpenMoonShop(AJTSCharacter* Player)
{
	// This native HUD keeps the old panel code only so prior widget assets do
	// not lose bindings.  The transaction path is deliberately retired: the
	// physical SpaceWorld terminal owns the formal market.
	static_cast<void>(Player);
	return false;
}

void UJTSPrototypeHUDWidget::CloseMoonShop()
{
	// Retained as a no-op for pre-existing controller calls. Moon workshop sales
	// were replaced by the SpaceWorld shop, so there is no legacy modal to close.
	RefreshGameplayHud();
}

bool UJTSPrototypeHUDWidget::IsMoonShopOpen() const
{
	return false;
}

void UJTSPrototypeHUDWidget::OpenGameMenu()
{
	bGameMenuOpen = true;
	ApplyLayerVisibility(PauseMenuLayer, true);
	ApplyLayerVisibility(GameMenuInfoText, false);
	RefreshGameplayHud();
}

void UJTSPrototypeHUDWidget::CloseGameMenu()
{
	bGameMenuOpen = false;
	ApplyLayerVisibility(PauseMenuLayer, false);
	ApplyLayerVisibility(GameMenuInfoText, false);
	RefreshGameplayHud();
}

bool UJTSPrototypeHUDWidget::IsGameMenuOpen() const
{
	return bGameMenuOpen;
}

TSharedRef<SWidget> UJTSPrototypeHUDWidget::RebuildWidget()
{
	BuildWidgetTree();
	return Super::RebuildWidget();
}

void UJTSPrototypeHUDWidget::NativeConstruct()
{
	Super::NativeConstruct();

	SetIsFocusable(true);
	BuildWidgetTree();
	BindGameState();
	BindPlayerHealth();
	BindPlayerStamina();
	RefreshAvatarSelection();
	RefreshEarthCollectionDurationText();

	if (BoundGameState.IsValid())
	{
		RefreshPhaseView(BoundGameState->GetGameplayPhase());
	}
	else
	{
		RefreshPhaseView(EJTSGameplayPhase::WaitingToStart);
	}
}

FReply UJTSPrototypeHUDWidget::NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (auto* PC = Cast<AJTSPlayerController>(GetOwningPlayer()); PC && PC->IsInventoryArrangementMode()
		&& (InKeyEvent.GetKey() == EKeys::I || InKeyEvent.GetKey() == EKeys::Escape))
	{
		PC->SetInventoryArrangementMode(false);
		return FReply::Handled();
	}
	if (bGameMenuOpen && InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(GetOwningPlayer()))
		{
			Controller->CloseGameMenu();
			return FReply::Handled();
		}
	}

	return Super::NativeOnPreviewKeyDown(InGeometry, InKeyEvent);
}

int32 UJTSPrototypeHUDWidget::GetStellarSlotAtScreenPosition(const FVector2D& ScreenPosition) const
{
	return StellarRow ? StellarRow->GetSlotAtScreenPosition(ScreenPosition) : INDEX_NONE;
}

FReply UJTSPrototypeHUDWidget::NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if ((InKeyEvent.GetKey() == EKeys::LeftAlt || InKeyEvent.GetKey() == EKeys::RightAlt) && !InKeyEvent.IsAltDown())
	{
		if (auto* PC = Cast<AJTSPlayerController>(GetOwningPlayer())) PC->SetAltCursorHeld(false);
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnKeyUp(InGeometry, InKeyEvent);
}

void UJTSPrototypeHUDWidget::CancelInventoryDrag()
{
	UpdateInventoryDragPreview(FVector2D::ZeroVector, FString(), false);
	DraggedCarriedSlot = INDEX_NONE; DraggedCarriedInstanceId.Invalidate();
	DraggedCarriedLabel.Reset(); bCarriedDragPreviewVisible = false;
}

bool UJTSPrototypeHUDWidget::IsOverInventorySlot(const FVector2D& ScreenPosition) const
{
	return GetInventorySlotAtScreenPosition(ScreenPosition) != INDEX_NONE;
}

void UJTSPrototypeHUDWidget::UpdateInventoryDragPreview(const FVector2D& ScreenPosition, const FString& Label, bool bVisible)
{
	if (!InventoryDragPreview || !GameplayLayer) return;
	InventoryDragPreview->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bVisible) return;
	InventoryDragPreviewText->SetText(FText::FromString(Label));
	if (auto* PreviewSlot = Cast<UCanvasPanelSlot>(InventoryDragPreview->Slot))
		PreviewSlot->SetPosition(GameplayLayer->GetCachedGeometry().AbsoluteToLocal(ScreenPosition) + FVector2D(12, 12));
}

int32 UJTSPrototypeHUDWidget::GetInventorySlotAtScreenPosition(const FVector2D& ScreenPosition) const
{
	if (!IsValid(InventoryPanel) || !InventoryPanel->IsVisible()) return INDEX_NONE;
	const AJTSCharacter* const Character = GetOwningPlayer() ? Cast<AJTSCharacter>(GetOwningPlayer()->GetPawn()) : nullptr;
	const UJTSInventoryComponent* const Inventory = IsValid(Character) ? Character->GetInventoryComponent() : nullptr;
	if (!IsValid(Inventory)) return INDEX_NONE;
	for (int32 VisualIndex = 0; VisualIndex < InventorySlotBorders.Num(); ++VisualIndex)
	{
		const UBorder* const Border = InventorySlotBorders[VisualIndex];
		if (IsValid(Border) && Border->IsVisible()
			&& Border->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return Inventory->GetQuickbarPageStart() + VisualIndex;
		}
	}
	return INDEX_NONE;
}

FReply UJTSPrototypeHUDWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent)
{
	AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(GetOwningPlayer());
	AJTSCharacter* const Character = Controller ? Cast<AJTSCharacter>(Controller->GetPawn()) : nullptr;
	UJTSInventoryComponent* const Inventory = IsValid(Character) ? Character->GetInventoryComponent() : nullptr;
	if (IsValid(Controller) && (Controller->IsSpaceShopOpen() || Controller->CanArrangeInventoryWithCursor()) && IsValid(Inventory)
		&& (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton || InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton))
	{
		if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton
			&& Controller->IsAltCursorHeld() && Character->HasCommunicatorInHand()) return FReply::Unhandled();
		for (int32 VisualIndex = 0; VisualIndex < InventorySlotBorders.Num(); ++VisualIndex)
		{
			const UBorder* const Border = InventorySlotBorders[VisualIndex];
			if (!IsValid(Border) || !Border->IsVisible()
				|| !Border->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition())) continue;
			const int32 SlotIndex = Inventory->GetQuickbarPageStart() + VisualIndex;
			if (InMouseEvent.GetEffectingButton() == EKeys::RightMouseButton)
			{
				Inventory->ServerEquipInventorySlot(SlotIndex, Inventory->GetItemAtSlot(SlotIndex).InstanceId);
				return FReply::Handled();
			}
			Inventory->SelectQuickbarSlot(SlotIndex);
			if (auto* State = Controller->GetPlayerState<AJTSPlayerState>()) State->GetStellarLoadout()->SelectWeapon(INDEX_NONE);
			const FJTSItemInstance Item = Inventory->GetItemAtSlot(SlotIndex);
			if (Item.IsEmpty()) return FReply::Handled();
			DraggedCarriedSlot = SlotIndex;
			DraggedCarriedInstanceId = Item.InstanceId;
			DraggedCarriedLabel = (!UJTSDiscoveryComponent::IsKnown(this,Item) || Item.CustomDisplayName.IsEmpty())
				? UJTSDiscoveryComponent::DisplayName(this,Item).ToString()
				: Item.CustomDisplayName.ToString();
			DragStartPosition = InMouseEvent.GetScreenSpacePosition();
			bCarriedDragPreviewVisible = false;
			return FReply::Handled().CaptureMouse(TakeWidget());
		}
	}
	return Super::NativeOnMouseButtonDown(InGeometry, InMouseEvent);
}

FReply UJTSPrototypeHUDWidget::NativeOnMouseMove(const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent)
{
	if (DraggedCarriedSlot != INDEX_NONE)
	{
		bCarriedDragPreviewVisible |= FVector2D::Distance(
			DragStartPosition, InMouseEvent.GetScreenSpacePosition()) >= 6.0f;
		if (AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(GetOwningPlayer()))
		{
			Controller->UpdateShipCarriedDragPreview(InMouseEvent.GetScreenSpacePosition(),
				DraggedCarriedLabel, bCarriedDragPreviewVisible, DraggedCarriedSlot);
		}
		return FReply::Handled();
	}
	return Super::NativeOnMouseMove(InGeometry, InMouseEvent);
}

FReply UJTSPrototypeHUDWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry,
	const FPointerEvent& InMouseEvent)
{
	if (DraggedCarriedSlot != INDEX_NONE && InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		if (AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(GetOwningPlayer()))
		{
			Controller->UpdateShipCarriedDragPreview(InMouseEvent.GetScreenSpacePosition(), FString(), false);
			if (bCarriedDragPreviewVisible)
			{
				const FVector2D Position = InMouseEvent.GetScreenSpacePosition();
				auto* Character = Cast<AJTSCharacter>(Controller->GetPawn());
				auto* Inventory = Character ? Character->GetInventoryComponent() : nullptr;
				if (Inventory)
				{
					const int32 Target = GetInventorySlotAtScreenPosition(Position);
					if (Target != INDEX_NONE)
					{
						if (Target != DraggedCarriedSlot)
							Inventory->ServerMoveInventorySlot(DraggedCarriedSlot, DraggedCarriedInstanceId, Target,
								Inventory->GetItemAtSlot(Target).InstanceId);
					}
					else if (!Controller->TryRouteCarriedItemDrop(Position, DraggedCarriedSlot, DraggedCarriedInstanceId)
						&& (!SpaceDebugWidget || !SpaceDebugWidget->IsPointerOverPanel(Position)))
					{
						Inventory->ServerDropInventorySlot(DraggedCarriedSlot, DraggedCarriedInstanceId);
					}
				}
			}
		}
		DraggedCarriedSlot = INDEX_NONE;
		DraggedCarriedInstanceId.Invalidate();
		DraggedCarriedLabel.Reset();
		bCarriedDragPreviewVisible = false;
		return FReply::Handled().ReleaseMouseCapture();
	}
	return Super::NativeOnMouseButtonUp(InGeometry, InMouseEvent);
}

void UJTSPrototypeHUDWidget::NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent)
{
	Super::NativeOnMouseCaptureLost(CaptureLostEvent);
	if (AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		Controller->UpdateShipCarriedDragPreview(FVector2D::ZeroVector, FString(), false);
	}
	DraggedCarriedSlot = INDEX_NONE;
	DraggedCarriedInstanceId.Invalidate();
	DraggedCarriedLabel.Reset();
	bCarriedDragPreviewVisible = false;
}

void UJTSPrototypeHUDWidget::NativeDestruct()
{
	if (CruiseNavigationWidget) CruiseNavigationWidget->StopLocalSurfaceCapture();
	UnbindPlayerHealth();
	UnbindPlayerStamina();
	UnbindSpacecraftResources();

	if (AJTSGameState* const GameState = BoundGameState.Get())
	{
		GameState->OnGameplayPhaseChanged.RemoveDynamic(this, &UJTSPrototypeHUDWidget::HandleGameplayPhaseChanged);
	}
	BoundGameState.Reset();

	Super::NativeDestruct();
}

void UJTSPrototypeHUDWidget::RefreshRoomRadar(AJTSCharacter* Viewer, AJTSInteriorZone* Room, float DeltaSeconds)
{
	if (!RoomRadar) return;
	if (!Room && !RadarViewer.IsValid() && RoomRadar->GetVisibility() == ESlateVisibility::Collapsed) return;
	using JTSBDeckMap::EView;
	const EView View = JTSBDeckMap::Resolve(Room ? Room->ZoneId : NAME_None, BoundGameState.Get());
	if (View == EView::Outside)
	{
		Room = nullptr;
		Viewer = nullptr;
	}

	// Only entering/leaving the deck or receiving its plan replaces this widget.
	RadarSampleDelay -= DeltaSeconds;
	const bool bChanged = RadarRoom.Get() != Room || RadarViewer.Get() != Viewer || RadarView != View;
	if (!bChanged && RadarSampleDelay > 0.f) return;
	RadarSampleDelay = .2f;
	if (bChanged || RoomRadar->IsVisible() != (Room != nullptr))
	{
		HallRadar.Reset();
		RadarViewer = Viewer;
		RadarRoom = Room;
		RadarView = View;
		TSharedPtr<SWidget> Map;
		if (Room && Viewer)
		{
			const auto* PoolRoom = JTSBDeckMap::Zone(GetWorld(),TEXT("B3"));
			auto* Pool = PoolRoom ? JTSBDeckMap::FindPool(PoolRoom) : nullptr;
			Map = JTSBDeckMap::Portable(*Room, *Viewer, View == EView::Blank, HallRadar, Pool);
		}
		if (Map)
			RoomRadar->SetContent(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
				.BorderBackgroundColor(FLinearColor(.008f,.029f,.049f,.88f)).Padding(6)
				[ SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[ Map.ToSharedRef() ] ]);
		else RoomRadar->SetContent(SNullWidget::NullWidget);
		RoomRadar->SetVisibility(Map ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (HallRadar && Viewer && HallRadar->GetVisibility().IsVisible()) HallRadar->Sample(Viewer->GetActorLocation());
}

void UJTSPrototypeHUDWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	UpdateDiscoveryReveals();
	UpdateShipResourcePulses(InDeltaTime);

	if (!BoundGameState.IsValid())
	{
		BindGameState();
	}
	// The persistent SpaceWorld can become playable after HUD construction, or the
	// local pawn can change on boarding/respawn without a gameplay phase change.
	AJTSCharacter* const CurrentCharacter = FindPlayerCharacter();
	UJTSHealthComponent* const CurrentHealth = IsValid(CurrentCharacter)
		? CurrentCharacter->GetHealthComponent() : nullptr;
	if (BoundPlayerHealthComponent.Get() != CurrentHealth) BindPlayerHealth();
	UJTSStaminaComponent* const CurrentStamina = IsValid(CurrentCharacter)
		? CurrentCharacter->GetStaminaComponent() : nullptr;
	if (BoundPlayerStaminaComponent.Get() != CurrentStamina) BindPlayerStamina();
	UpdatePlayerStaminaBarPosition(CurrentCharacter);

	const bool bEarthCollectionActive = BoundGameState.IsValid() && BoundGameState->IsEarthCollectionActive();
	const bool bMoonExplorationActive = BoundGameState.IsValid() && BoundGameState->IsMoonExploration();
	const bool bSpaceFlightActive = BoundGameState.IsValid() && BoundGameState->IsSpaceFlight();
	const AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const bool bSpaceWorldSurfaceActive = IsValid(SpaceWorldManager) && SpaceWorldManager->IsSurfaceGameplayReady();
	const bool bSurface = bEarthCollectionActive || bMoonExplorationActive || bSpaceWorldSurfaceActive;
	RefreshFlightNavigation(bSurface, InDeltaTime);
	if (bSurface)
	{
		RefreshGameplayHud();
		if (bEarthCollectionActive || bSpaceWorldSurfaceActive)
		{
			RefreshBoardingProgress();
		}
		else
		{
			SetBoardingProgressVisible(false);
		}

		if (bEarthCollectionActive && TimeText != nullptr)
		{
			const float RemainingTime = BoundGameState->GetEarthCollectionRemainingTime();
			const float PulseAlpha = RemainingTime <= 5.0f
				? (0.5f + 0.5f * FMath::Sin(static_cast<float>(GetWorld() != nullptr ? GetWorld()->GetTimeSeconds() : 0.0) * 8.0f))
				: 0.0f;
			const float PulseScale = RemainingTime <= 5.0f ? FMath::Lerp(1.0f, 1.25f, PulseAlpha) : 1.0f;
			TimeText->SetRenderScale(FVector2D(PulseScale, PulseScale));
		}
	}

	const AJTSSpacecraftActor* const LocalFlightCraft = ResolveFlightSpacecraft();
	const bool bAirborneNavigation = IsValid(LocalFlightCraft) && !LocalFlightCraft->IsLanded()
		&& IsValid(SpaceWorldManager) && SpaceWorldManager->IsAirborneTravel();
	const bool bDrivingSpacecraft = IsLocalFlightDriver(LocalFlightCraft);
	if (bSpaceFlightActive || bDrivingSpacecraft || bAirborneNavigation)
	{
		// Run after character HUD refresh so the active vehicle owns its own instructions and state.
		SetBoardingProgressVisible(false);
		RefreshFlightHud();
	}
	else
	{
		if (!bEarthCollectionActive && !bSpaceWorldSurfaceActive)
		{
			SetBoardingProgressVisible(false);
		}
		if (TimeText != nullptr)
		{
			TimeText->SetRenderScale(FVector2D(1.0f, 1.0f));
		}
	}
}

void UJTSPrototypeHUDWidget::BuildWidgetTree()
{
	if (WidgetTree == nullptr || RootCanvas != nullptr)
	{
		return;
	}

	RootCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RootCanvas"));
	if (RootCanvas == nullptr)
	{
		return;
	}
	WidgetTree->RootWidget = RootCanvas;

	StartMenuLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("StartMenuLayer"));
	SettingsLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SettingsLayer"));
	GameplayLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("GameplayLayer"));
	LaunchingLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("LaunchingLayer"));
	ResultLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("ResultLayer"));
	PauseMenuLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PauseMenuLayer"));

	AddCanvasChild(RootCanvas, StartMenuLayer, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
	AddCanvasChild(RootCanvas, SettingsLayer, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
	AddCanvasChild(RootCanvas, GameplayLayer, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
	AddCanvasChild(RootCanvas, LaunchingLayer, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
	AddCanvasChild(RootCanvas, ResultLayer, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
	AddCanvasChild(RootCanvas, PauseMenuLayer, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);

	if (StartMenuLayer != nullptr)
	{
		UBorder* const Background = MakeBorder(
			WidgetTree,
			TEXT("StartMenuBackground"),
			FLinearColor(0.008f, 0.025f, 0.055f, 0.97f));
		AddCanvasChild(StartMenuLayer, Background, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);

		UBorder* const Card = MakeBorder(
			WidgetTree,
			TEXT("StartMenuCard"),
			FLinearColor(0.025f, 0.10f, 0.17f, 0.96f),
			30.0f);
		AddCanvasChild(StartMenuLayer, Card, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(760.0f, 650.0f), FVector2D(0.5f, 0.5f));

		UVerticalBox* const MenuBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("StartMenuBox"));
		if (Card != nullptr && MenuBox != nullptr)
		{
			Card->SetContent(MenuBox);
			AddVerticalChild(MenuBox, MakeTextBlock(WidgetTree, TEXT("StartTitle"), TEXT("JUMP TO SPACE"), 46.0f, FLinearColor(0.65f, 0.90f, 1.0f, 1.0f), ETextJustify::Center), FMargin(0.0f, 12.0f, 0.0f, 8.0f));
			AddVerticalChild(MenuBox, MakeTextBlock(WidgetTree, TEXT("StartLocation"), TEXT("EARTH BASE"), 30.0f, FLinearColor(0.35f, 0.70f, 1.0f, 1.0f), ETextJustify::Center), FMargin(0.0f, 4.0f));
			AddVerticalChild(MenuBox, MakeTextBlock(WidgetTree, TEXT("StartTagline"), TEXT("PACK THE SHIP BEFORE EARTH CATCHES YOU"), 19.0f, FLinearColor::White, ETextJustify::Center), FMargin(0.0f, 16.0f, 0.0f, 20.0f));
			StartRulesText = MakeTextBlock(WidgetTree, TEXT("StartRules"), TEXT("TIME LIMITED\nTWO HANDS\nONE TERRIBLE PLAN"), 25.0f, FLinearColor(1.0f, 0.78f, 0.28f, 1.0f), ETextJustify::Center);
			AddVerticalChild(MenuBox, StartRulesText, FMargin(0.0f, 6.0f, 0.0f, 28.0f));

			UButton* const StartButton = MakeButton(WidgetTree, TEXT("StartMissionButton"), TEXT("START MISSION"));
			if (StartButton != nullptr)
			{
				StartButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleStartMissionClicked);
			}
			AddVerticalChild(MenuBox, StartButton, FMargin(80.0f, 8.0f), HAlign_Fill);

			SettingsButton = MakeButton(WidgetTree, TEXT("SettingsButton"), TEXT("SETTINGS"));
			if (SettingsButton != nullptr)
			{
				SettingsButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleSettingsClicked);
			}
			AddVerticalChild(MenuBox, SettingsButton, FMargin(80.0f, 8.0f), HAlign_Fill);
		}
	}

	if (SettingsLayer != nullptr)
	{
		UBorder* const Background = MakeBorder(
			WidgetTree,
			TEXT("SettingsBackground"),
			FLinearColor(0.008f, 0.025f, 0.055f, 0.98f));
		AddCanvasChild(SettingsLayer, Background, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);

		UBorder* const Card = MakeBorder(
			WidgetTree,
			TEXT("SettingsCard"),
			FLinearColor(0.025f, 0.10f, 0.17f, 0.98f),
			28.0f);
		AddCanvasChild(SettingsLayer, Card, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(920.0f, 560.0f), FVector2D(0.5f, 0.5f));

		UTextBlock* const SettingsTitle = MakeTextBlock(WidgetTree, TEXT("SettingsTitle"), TEXT("SETTINGS"), 42.0f, FLinearColor(0.65f, 0.90f, 1.0f, 1.0f), ETextJustify::Center);
		AddCanvasChild(SettingsLayer, SettingsTitle, FAnchors(0.5f, 0.5f), FVector2D(0.0f, -220.0f), FVector2D(500.0f, 55.0f), FVector2D(0.5f, 0.5f));
		UTextBlock* const SettingsPrompt = MakeTextBlock(WidgetTree, TEXT("SettingsPrompt"), TEXT("CHOOSE YOUR AVATAR COLOR"), 20.0f, FLinearColor::White, ETextJustify::Center);
		AddCanvasChild(SettingsLayer, SettingsPrompt, FAnchors(0.5f, 0.5f), FVector2D(0.0f, -165.0f), FVector2D(500.0f, 35.0f), FVector2D(0.5f, 0.5f));

		SettingsPreviewBlock = MakeBorder(WidgetTree, TEXT("SettingsPreviewBlock"), FLinearColor(0.10f, 0.45f, 1.0f, 1.0f), 4.0f);
		AddCanvasChild(SettingsLayer, SettingsPreviewBlock, FAnchors(0.5f, 0.5f), FVector2D(0.0f, -95.0f), FVector2D(82.0f, 58.0f), FVector2D(0.5f, 0.5f));
		UTextBlock* const PreviewLabel = MakeTextBlock(WidgetTree, TEXT("SettingsPreviewLabel"), TEXT("CURRENT"), 14.0f, FLinearColor(0.70f, 0.82f, 0.92f, 1.0f), ETextJustify::Center);
		AddCanvasChild(SettingsLayer, PreviewLabel, FAnchors(0.5f, 0.5f), FVector2D(0.0f, -55.0f), FVector2D(160.0f, 25.0f), FVector2D(0.5f, 0.5f));

		const TArray<FLinearColor> AvatarColors = {
			FLinearColor(0.10f, 0.45f, 1.0f, 1.0f),
			FLinearColor(1.0f, 0.34f, 0.06f, 1.0f),
			FLinearColor(0.18f, 0.85f, 0.28f, 1.0f),
			FLinearColor(0.58f, 0.25f, 0.90f, 1.0f)};
		const TArray<FString> AvatarLabels = {TEXT("BLUE"), TEXT("ORANGE"), TEXT("GREEN"), TEXT("PURPLE")};
		const TArray<FName> AvatarNames = {TEXT("BlueAvatarButton"), TEXT("OrangeAvatarButton"), TEXT("GreenAvatarButton"), TEXT("PurpleAvatarButton")};
		TArray<UButton*> AvatarButtons;
		AvatarButtons.Reserve(4);
		for (int32 Index = 0; Index < 4; ++Index)
		{
			UButton* const AvatarButton = WidgetTree->ConstructWidget<UButton>(UButton::StaticClass(), AvatarNames[Index]);
			if (AvatarButton == nullptr)
			{
				continue;
			}
			AvatarButton->SetBackgroundColor(FLinearColor(0.08f, 0.12f, 0.18f, 1.0f));
			UBorder* const Swatch = MakeBorder(WidgetTree, *FString::Printf(TEXT("%s_Swatch"), *AvatarNames[Index].ToString()), AvatarColors[Index], 8.0f);
			UVerticalBox* const AvatarBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), *FString::Printf(TEXT("%s_Box"), *AvatarNames[Index].ToString()));
			if (AvatarBox != nullptr)
			{
				USizeBox* const SwatchSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), *FString::Printf(TEXT("%s_Size"), *AvatarNames[Index].ToString()));
				if (SwatchSize != nullptr)
				{
					SwatchSize->SetWidthOverride(110.0f);
					SwatchSize->SetHeightOverride(85.0f);
					SwatchSize->SetContent(Swatch);
				}
				AddVerticalChild(AvatarBox, SwatchSize, FMargin(10.0f, 8.0f, 10.0f, 4.0f), HAlign_Center);
				AddVerticalChild(AvatarBox, MakeTextBlock(WidgetTree, *FString::Printf(TEXT("%s_Label"), *AvatarNames[Index].ToString()), AvatarLabels[Index], 17.0f, FLinearColor::White, ETextJustify::Center), FMargin(0.0f, 3.0f, 0.0f, 8.0f), HAlign_Center);
				AvatarButton->SetContent(AvatarBox);
			}
			AddCanvasChild(SettingsLayer, AvatarButton, FAnchors(0.5f, 0.5f), FVector2D(-300.0f + 200.0f * Index, 65.0f), FVector2D(160.0f, 150.0f), FVector2D(0.5f, 0.5f));
			AvatarButtons.Add(AvatarButton);
		}
		if (AvatarButtons.Num() == 4)
		{
			BlueAvatarButton = AvatarButtons[0];
			OrangeAvatarButton = AvatarButtons[1];
			GreenAvatarButton = AvatarButtons[2];
			PurpleAvatarButton = AvatarButtons[3];
			BlueAvatarButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleBlueAvatarClicked);
			OrangeAvatarButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleOrangeAvatarClicked);
			GreenAvatarButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleGreenAvatarClicked);
			PurpleAvatarButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandlePurpleAvatarClicked);
		}

		UButton* const BackButton = MakeButton(WidgetTree, TEXT("SettingsBackButton"), TEXT("BACK"));
		if (BackButton != nullptr)
		{
			BackButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleBackSettingsClicked);
		}
		AddCanvasChild(SettingsLayer, BackButton, FAnchors(0.5f, 0.5f), FVector2D(0.0f, 210.0f), FVector2D(260.0f, 54.0f), FVector2D(0.5f, 0.5f));
	}

	if (GameplayLayer != nullptr)
	{
		TimeText = MakeTextBlock(WidgetTree, TEXT("TimeText"), TEXT("TIME: 00.00"), 34.0f, FLinearColor::White, ETextJustify::Center);
		if (TimeText != nullptr)
		{
			TimeText->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
		}
		AddCanvasChild(GameplayLayer, TimeText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 28.0f), FVector2D(280.0f, 58.0f), FVector2D(0.5f, 0.0f));

		FlightTelemetryText = MakeTextBlock(
			WidgetTree,
			TEXT("FlightTelemetryText"),
			TEXT("SPD 0 m/s\nMOON 0 m"),
			18.0f,
			FLinearColor(0.70f, 0.92f, 1.0f, 1.0f),
			ETextJustify::Right);
		AddCanvasChild(GameplayLayer, FlightTelemetryText, FAnchors(0.0f, 0.0f), FVector2D(28.0f, 332.0f), FVector2D(300.0f, 120.0f));

		CelestialMarkerWidget = WidgetTree->ConstructWidget<UJTSCelestialMarkerWidget>(UJTSCelestialMarkerWidget::StaticClass(), TEXT("CelestialMarkers"));
		AddCanvasChild(GameplayLayer, CelestialMarkerWidget, FAnchors(0, 0, 1, 1), FVector2D::ZeroVector, FVector2D::ZeroVector);
		CelestialMarkerWidget->SetVisibility(ESlateVisibility::Collapsed);
		CruiseNavigationWidget = WidgetTree->ConstructWidget<UJTSCruiseNavigationWidget>(UJTSCruiseNavigationWidget::StaticClass(), TEXT("CruiseNavigation"));
		AddCanvasChild(GameplayLayer, CruiseNavigationWidget, FAnchors(1.0f, 0.0f), FVector2D(-NavigationInset, 14.0f), FVector2D(520.0f, 560.0f), FVector2D(1.0f, 0.0f));
		CruiseNavigationWidget->SetRenderTransformPivot(FVector2D(1.0f, 0.0f));
		CruiseNavigationWidget->SetRenderScale(FVector2D(0.5f, 0.5f));
		ApplyLayerVisibility(CruiseNavigationWidget, false);
		FlightSpeedText = MakeTextBlock(
			WidgetTree,
			TEXT("FlightSpeedText"),
			TEXT(""),
			18.0f,
			FLinearColor(0.90f, 0.96f, 1.0f, 1.0f),
			ETextJustify::Center);
		AddCanvasChild(GameplayLayer, FlightSpeedText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 2.0f), FVector2D(300.0f, 32.0f), FVector2D(0.5f, 0.0f));
		ApplyLayerVisibility(FlightSpeedText, false);

		FlightNavPanel = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FlightNavPanel"));
		AddCanvasChild(GameplayLayer, FlightNavPanel, FAnchors(1.0f, 0.0f), FVector2D(-22.0f, 18.0f), FVector2D(268.0f, 268.0f), FVector2D(1.0f, 0.0f));
		if (FlightNavPanel != nullptr)
		{
			FlightNavFrame = MakeBorder(WidgetTree, TEXT("FlightNavFrame"), FLinearColor(0.012f, 0.028f, 0.055f, 0.88f), 10.0f);
			AddCanvasChild(FlightNavPanel, FlightNavFrame, FAnchors(0.0f, 0.0f), FVector2D::ZeroVector, FVector2D(268.0f, 248.0f));

			UBorder* const Dial = MakeBorder(WidgetTree, TEXT("FlightNavDial"), FLinearColor(0.03f, 0.07f, 0.11f, 0.96f), 0.0f);
			AddCanvasChild(FlightNavPanel, Dial, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 78.0f), FVector2D(148.0f, 148.0f), FVector2D(0.5f, 0.0f));

			UBorder* const TapeTrack = MakeBorder(WidgetTree, TEXT("FlightNavTapeTrack"), FLinearColor(0.05f, 0.09f, 0.13f, 0.95f), 0.0f);
			AddCanvasChild(FlightNavPanel, TapeTrack, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 132.0f), FVector2D(8.0f, 92.0f), FVector2D(0.5f, 0.0f));
			FlightNavTapeFill = MakeBorder(WidgetTree, TEXT("FlightNavTapeFill"), FLinearColor(0.18f, 0.78f, 1.0f, 1.0f), 0.0f);
			FlightNavTapeFillSlot = AddCanvasChild(FlightNavPanel, FlightNavTapeFill, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 210.0f), FVector2D(8.0f, 14.0f), FVector2D(0.5f, 1.0f));

			FlightNavModeText = MakeTextBlock(WidgetTree, TEXT("FlightNavMode"), TEXT("SURFACE"), 12.0f, FLinearColor(0.55f, 0.78f, 0.92f, 1.0f), ETextJustify::Center);
			AddCanvasChild(FlightNavPanel, FlightNavModeText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 14.0f), FVector2D(230.0f, 18.0f), FVector2D(0.5f, 0.0f));
			FlightNavPrimaryText = MakeTextBlock(WidgetTree, TEXT("FlightNavPrimary"), TEXT("0 m"), 28.0f, FLinearColor(0.82f, 0.96f, 1.0f, 1.0f), ETextJustify::Center);
			AddCanvasChild(FlightNavPanel, FlightNavPrimaryText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 34.0f), FVector2D(240.0f, 36.0f), FVector2D(0.5f, 0.0f));
			FlightNavSecondaryText = MakeTextBlock(WidgetTree, TEXT("FlightNavSecondary"), TEXT(""), 13.0f, FLinearColor(0.70f, 0.84f, 0.94f, 1.0f), ETextJustify::Center);
			AddCanvasChild(FlightNavPanel, FlightNavSecondaryText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 68.0f), FVector2D(240.0f, 20.0f), FVector2D(0.5f, 0.0f));

			FlightNavForwardText = MakeTextBlock(WidgetTree, TEXT("FlightNavForward"), TEXT("▲"), 16.0f, FLinearColor(0.95f, 0.98f, 1.0f, 1.0f), ETextJustify::Center);
			AddCanvasChild(FlightNavPanel, FlightNavForwardText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 86.0f), FVector2D(28.0f, 20.0f), FVector2D(0.5f, 0.0f));
			FlightNavNeedleText = MakeTextBlock(WidgetTree, TEXT("FlightNavNeedle"), TEXT("●"), 14.0f, FLinearColor(0.95f, 0.98f, 1.0f, 1.0f), ETextJustify::Center);
			if (FlightNavNeedleText != nullptr)
			{
				FlightNavNeedleText->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
			}
			AddCanvasChild(FlightNavPanel, FlightNavNeedleText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 152.0f), FVector2D(24.0f, 18.0f), FVector2D(0.5f, 0.5f));

			FlightNavRadarLayer = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("FlightNavRadarLayer"));
			AddCanvasChild(FlightNavPanel, FlightNavRadarLayer, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 78.0f), FVector2D(148.0f, 148.0f), FVector2D(0.5f, 0.0f));
			const FLinearColor ContactColors[4] = {
				FLinearColor(1.0f, 0.78f, 0.28f, 1.0f),
				FLinearColor(0.45f, 0.92f, 1.0f, 1.0f),
				FLinearColor(0.72f, 1.0f, 0.62f, 1.0f),
				FLinearColor(1.0f, 0.62f, 0.48f, 1.0f)
			};
			for (int32 ContactIndex = 0; ContactIndex < 4; ++ContactIndex)
			{
				UTextBlock* const Marker = MakeTextBlock(
					WidgetTree,
					*FString::Printf(TEXT("FlightNavContact%d"), ContactIndex),
					TEXT("●"),
					16.0f,
					ContactColors[ContactIndex],
					ETextJustify::Center);
				if (Marker != nullptr)
				{
					Marker->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
					Marker->SetVisibility(ESlateVisibility::Collapsed);
				}
				UCanvasPanelSlot* const MarkerSlot = AddCanvasChild(
					FlightNavRadarLayer,
					Marker,
					FAnchors(0.5f, 0.5f),
					FVector2D::ZeroVector,
					FVector2D(28.0f, 22.0f),
					FVector2D(0.5f, 0.5f));
				FlightNavContactMarkers.Add(Marker);
				FlightNavContactSlots.Add(MarkerSlot);
			}
			FlightNavBodyText = MakeTextBlock(WidgetTree, TEXT("FlightNavBody"), TEXT(""), 13.0f, FLinearColor(0.78f, 0.90f, 1.0f, 1.0f), ETextJustify::Center);
			AddCanvasChild(FlightNavPanel, FlightNavBodyText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 188.0f), FVector2D(240.0f, 22.0f), FVector2D(0.5f, 0.0f));
			FlightNavPlanetText = MakeTextBlock(WidgetTree, TEXT("FlightNavPlanet"), TEXT(""), 12.0f, FLinearColor(0.55f, 0.74f, 0.86f, 1.0f), ETextJustify::Center);
			AddCanvasChild(FlightNavPanel, FlightNavPlanetText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 210.0f), FVector2D(240.0f, 20.0f), FVector2D(0.5f, 0.0f));

			FlightControlsPanel = MakeBorder(WidgetTree, TEXT("FlightControlsPanel"),
				FLinearColor(0.025f, 0.045f, 0.075f, 0.78f), 9.0f);
			AddCanvasChild(GameplayLayer, FlightControlsPanel, FAnchors(0.0f, 0.0f),
				FVector2D(28.0f, 332.0f), FVector2D(460.0f, 180.0f));
			UVerticalBox* const ControlsContent = WidgetTree->ConstructWidget<UVerticalBox>(
				UVerticalBox::StaticClass(), TEXT("FlightControlsContent"));
			FlightControlsPanel->SetContent(ControlsContent);
			AddVerticalChild(ControlsContent,
				MakeTextBlock(WidgetTree, TEXT("FlightControlsHeading"), TEXT("飞行操控"), 15.0f,
					FLinearColor(0.83f, 0.94f, 1.0f, 1.0f)), FMargin(2.0f, 0.0f, 2.0f, 5.0f));
			UHorizontalBox* const Columns = WidgetTree->ConstructWidget<UHorizontalBox>(
				UHorizontalBox::StaticClass(), TEXT("FlightControlsColumns"));
			AddVerticalChild(ControlsContent, Columns, FMargin(0.0f));
			UVerticalBox* const PrimaryColumn = WidgetTree->ConstructWidget<UVerticalBox>(
				UVerticalBox::StaticClass(), TEXT("FlightControlsPrimary"));
			UVerticalBox* const SecondaryColumn = WidgetTree->ConstructWidget<UVerticalBox>(
				UVerticalBox::StaticClass(), TEXT("FlightControlsSecondary"));
			if (UHorizontalBoxSlot* const ColumnSlot = Columns->AddChildToHorizontalBox(PrimaryColumn))
			{
				// Let the widest key combination determine where the second column starts.
				ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Automatic));
				ColumnSlot->SetPadding(FMargin(0.f, 0.f, 16.f, 0.f));
			}
			if (UHorizontalBoxSlot* const ColumnSlot = Columns->AddChildToHorizontalBox(SecondaryColumn))
			{
				ColumnSlot->SetSize(FSlateChildSize(ESlateSizeRule::Fill));
			}
			const auto AddControlRow = [this](UVerticalBox* Column, const TCHAR* RowName,
				const TCHAR* FirstKey, const TCHAR* SecondKey, const TCHAR* Description)
			{
				UHorizontalBox* const Row = WidgetTree->ConstructWidget<UHorizontalBox>(
					UHorizontalBox::StaticClass(), FName(RowName));
				AddVerticalChild(Column, Row, FMargin(0.0f, 1.0f));
				const auto AddKeycap = [this, Row, RowName](const TCHAR* Key, int32 Index)
				{
					UBorder* const Cap = MakeBorder(WidgetTree,
						*FString::Printf(TEXT("%sKey%d"), RowName, Index),
						FLinearColor(0.12f, 0.29f, 0.40f, 1.0f), 0.0f);
					Cap->SetPadding(FMargin(5.0f, 2.0f));
					Cap->SetHorizontalAlignment(HAlign_Center);
					Cap->SetVerticalAlignment(VAlign_Center);
					UTextBlock* const Glyph = MakeTextBlock(WidgetTree,
						*FString::Printf(TEXT("%sGlyph%d"), RowName, Index), Key, 11.0f,
						FLinearColor(0.96f, 0.98f, 1.0f, 1.0f), ETextJustify::Center);
					Glyph->SetAutoWrapText(false);
					Cap->SetContent(Glyph);
					if (UHorizontalBoxSlot* const KeySlot = Row->AddChildToHorizontalBox(Cap))
					{
						KeySlot->SetPadding(FMargin(0.0f, 0.0f, 4.0f, 0.0f));
						KeySlot->SetVerticalAlignment(VAlign_Center);
					}
				};
				AddKeycap(FirstKey, 0);
				if (SecondKey != nullptr)
				{
					AddKeycap(SecondKey, 1);
				}
				UTextBlock* const Label = MakeTextBlock(WidgetTree,
					*FString::Printf(TEXT("%sDescription"), RowName), Description, 11.0f,
					FLinearColor(0.75f, 0.88f, 0.97f, 1.0f));
				Label->SetAutoWrapText(false);
				if (UHorizontalBoxSlot* const LabelSlot = Row->AddChildToHorizontalBox(Label))
				{
					LabelSlot->SetVerticalAlignment(VAlign_Center);
				}
				return Row;
			};
			AddControlRow(PrimaryColumn, TEXT("FlightForwardHint"), TEXT("W"), TEXT("S"), TEXT("前进 / 后退"));
			AddControlRow(PrimaryColumn, TEXT("FlightStrafeHint"), TEXT("A"), TEXT("D"), TEXT("左右平移"));
			AddControlRow(PrimaryColumn, TEXT("FlightLiftHint"), TEXT("SPACE"), TEXT("CTRL"), TEXT("起飞 / 上升 / 下降"));
			AddControlRow(PrimaryColumn, TEXT("FlightBoostHint"), TEXT("SHIFT"), nullptr, TEXT("加速推进"));
			AddControlRow(PrimaryColumn, TEXT("FlightRollHint"), TEXT("Q"), TEXT("E"), TEXT("机身翻滚"));
			AddControlRow(SecondaryColumn, TEXT("FlightLookHint"), TEXT("ALT"), nullptr, TEXT("自由观察"));
			AddControlRow(SecondaryColumn, TEXT("FlightTurnHint"), TEXT("T"), nullptr, TEXT("快速调头"));
			AddControlRow(SecondaryColumn, TEXT("FlightZoomHint"), TEXT("WHEEL"), nullptr, TEXT("镜头远近"));
			AddControlRow(SecondaryColumn, TEXT("FlightLightHint"), TEXT("L"), nullptr, TEXT("前灯"));
			FlightLandedExitRow = AddControlRow(SecondaryColumn, TEXT("FlightLandedExitHint"),
				TEXT("R"), nullptr, TEXT("着陆后下船"));
			FlightLandedExitRow->SetVisibility(ESlateVisibility::Collapsed);
			ApplyLayerVisibility(FlightNavPanel, false);
			ApplyLayerVisibility(FlightControlsPanel, false);
		}

		PlayerCardPanel = MakeBorder(WidgetTree, TEXT("PlayerCardPanel"), FLinearColor(0.015f, 0.035f, 0.070f, 0.93f), 5.0f);
		AddCanvasChild(GameplayLayer, PlayerCardPanel, FAnchors(0.0f, 0.0f), FVector2D(28.0f, 28.0f), FVector2D(276.0f, 106.0f));
		UCanvasPanel* const PlayerCardCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PlayerCardCanvas"));
		if (PlayerCardPanel != nullptr && PlayerCardCanvas != nullptr)
		{
			PlayerCardPanel->SetContent(PlayerCardCanvas);
		}

		AvatarBlock = MakeBorder(WidgetTree, TEXT("AvatarBlock"), FLinearColor(0.10f, 0.45f, 1.0f, 1.0f), 5.0f);
		AddCanvasChild(PlayerCardCanvas, AvatarBlock, FAnchors(0.0f, 0.0f), FVector2D(5.0f, 5.0f), FVector2D(94.0f, 94.0f));
		UTextBlock* const AvatarLabel = MakeTextBlock(WidgetTree, TEXT("AvatarLabel"), TEXT("YOU"), 19.0f, FLinearColor::White, ETextJustify::Center);
		AddCanvasChild(PlayerCardCanvas, AvatarLabel, FAnchors(0.0f, 0.0f), FVector2D(10.0f, 35.0f), FVector2D(84.0f, 26.0f));

		PlayerHealthPanel = MakeBorder(WidgetTree, TEXT("PlayerHealthPanel"), FLinearColor(0.035f, 0.075f, 0.12f, 0.96f), 5.0f);
		AddCanvasChild(PlayerCardCanvas, PlayerHealthPanel, FAnchors(0.0f, 0.0f), FVector2D(104.0f, 5.0f), FVector2D(162.0f, 94.0f));
		UCanvasPanel* const PlayerHealthCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("PlayerHealthCanvas"));
		if (PlayerHealthPanel != nullptr && PlayerHealthCanvas != nullptr)
		{
			PlayerHealthPanel->SetContent(PlayerHealthCanvas);
			AddCanvasChild(PlayerHealthCanvas, MakeTextBlock(WidgetTree, TEXT("PlayerHealthLabel"), TEXT("HP"), 15.0f, FLinearColor(0.65f, 0.90f, 1.0f, 1.0f)), FAnchors(0.0f, 0.0f), FVector2D(7.0f, 15.0f), FVector2D(28.0f, 21.0f));
			PlayerHealthProgressBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("PlayerHealthProgressBar"));
			if (PlayerHealthProgressBar != nullptr)
			{
				PlayerHealthProgressBar->SetFillColorAndOpacity(FLinearColor(0.20f, 0.90f, 0.62f, 1.0f));
			}
			AddCanvasChild(PlayerHealthCanvas, PlayerHealthProgressBar, FAnchors(0.0f, 0.0f), FVector2D(39.0f, 18.0f), FVector2D(112.0f, 15.0f));
			PlayerHealthAmountText = MakeTextBlock(WidgetTree, TEXT("PlayerHealthAmountText"), TEXT("10 / 10"), 13.0f, FLinearColor(0.88f, 0.95f, 1.0f, 1.0f), ETextJustify::Center);
			AddCanvasChild(PlayerHealthCanvas, PlayerHealthAmountText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 48.0f), FVector2D(145.0f, 20.0f), FVector2D(0.5f, 0.0f));
		}
		PlayerVitalsRow = WidgetTree->ConstructWidget<UJTSVitalsRowWidget>(UJTSVitalsRowWidget::StaticClass(), TEXT("PlayerVitalsRow"));
		AddCanvasChild(GameplayLayer, PlayerVitalsRow, FAnchors(0.f), FVector2D(132.f, 140.f), FVector2D(162.f, 178.f));
		PlayerVitalsRow->SetVisibility(ESlateVisibility::Collapsed);
		PlayerStaminaBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("PlayerStaminaBar"));
		if (PlayerStaminaBar != nullptr)
		{
			FProgressBarStyle BarStyle = PlayerStaminaBar->GetWidgetStyle();
			BarStyle.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.02f, 0.05f, 0.06f, 0.72f));
			BarStyle.FillImage.TintColor = FSlateColor(FLinearColor::White);
			PlayerStaminaBar->SetWidgetStyle(BarStyle);
			PlayerStaminaBar->SetFillColorAndOpacity(FLinearColor(0.28f, 0.98f, 0.58f, 1.0f));
			PlayerStaminaBarSlot = AddCanvasChild(GameplayLayer, PlayerStaminaBar,
				FAnchors(0.0f, 0.0f), FVector2D::ZeroVector, FVector2D(96.0f, 7.0f), FVector2D(0.5f, 1.0f));
			PlayerStaminaBar->SetVisibility(ESlateVisibility::Collapsed);
		}

		// Held-weapon status: ammo count, reload progress, or the energy bar of electric weapons.
		WeaponStatusText = MakeTextBlock(WidgetTree, TEXT("WeaponStatusText"), TEXT(""), 26.0f, FLinearColor(0.92f, 0.97f, 1.0f, 1.0f), ETextJustify::Right);
		AddCanvasChild(GameplayLayer, WeaponStatusText, FAnchors(1.0f, 1.0f), FVector2D(-44.0f, -150.0f), FVector2D(320.0f, 36.0f), FVector2D(1.0f, 1.0f));
		WeaponStatusText->SetVisibility(ESlateVisibility::Collapsed);
		WeaponStatusBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("WeaponStatusBar"));
		if (WeaponStatusBar != nullptr)
		{
			FProgressBarStyle WeaponBarStyle = WeaponStatusBar->GetWidgetStyle();
			WeaponBarStyle.BackgroundImage.TintColor = FSlateColor(FLinearColor(0.02f, 0.05f, 0.06f, 0.78f));
			WeaponBarStyle.FillImage.TintColor = FSlateColor(FLinearColor::White);
			WeaponStatusBar->SetWidgetStyle(WeaponBarStyle);
			AddCanvasChild(GameplayLayer, WeaponStatusBar, FAnchors(1.0f, 1.0f), FVector2D(-44.0f, -128.0f), FVector2D(320.0f, 14.0f), FVector2D(1.0f, 1.0f));
			WeaponStatusBar->SetVisibility(ESlateVisibility::Collapsed);
		}

		RocketIconCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("RocketIconCanvas"));
		AddCanvasChild(PlayerCardCanvas, RocketIconCanvas, FAnchors(0.0f, 0.0f), FVector2D(59.0f, 59.0f), FVector2D(38.0f, 38.0f));
		RocketBody = MakeBorder(WidgetTree, TEXT("RocketBody"), FLinearColor(0.85f, 0.94f, 1.0f, 1.0f), 2.0f);
		AddCanvasChild(RocketIconCanvas, RocketBody, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 5.0f), FVector2D(17.0f, 29.0f), FVector2D(0.5f, 0.0f));
		RocketFlame = MakeBorder(WidgetTree, TEXT("RocketFlame"), FLinearColor(1.0f, 0.42f, 0.05f, 1.0f), 1.0f);
		AddCanvasChild(RocketIconCanvas, RocketFlame, FAnchors(0.5f, 1.0f), FVector2D(0.0f, -4.0f), FVector2D(9.0f, 13.0f), FVector2D(0.5f, 1.0f));

		StellarRow = CreateWidget<UJTSStellarLoadoutPanel>(GetOwningPlayer());
		StellarRowSlot = AddCanvasChild(GameplayLayer, StellarRow, FAnchors(0, 0), FVector2D::ZeroVector, SJTSStellarLoadoutView::LayoutSize(9));
		InventoryPanel = MakeBorder(WidgetTree, TEXT("InventoryPanel"), FLinearColor::Transparent);
		InventoryPanelSlot = AddCanvasChild(GameplayLayer, InventoryPanel, FAnchors(0, 0), FVector2D::ZeroVector, FVector2D(928, 88));
		UCanvasPanel* const InventoryCanvas = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("InventoryCanvas"));
		if (InventoryPanel != nullptr && InventoryCanvas != nullptr)
		{
			InventoryPanel->SetContent(InventoryCanvas);
			for (int32 SlotIndex = 0; SlotIndex < UJTSInventoryComponent::MaximumQuickbarSlots; ++SlotIndex)
		{
			UBorder* const SlotBorder = MakeBorder(
				WidgetTree,
				*FString::Printf(TEXT("InventorySlot%d"), SlotIndex),
				FLinearColor(0.08f, 0.15f, 0.22f, 0.30f),
				3.0f);
			UTextBlock* const SlotText = MakeTextBlock(
				WidgetTree,
				*FString::Printf(TEXT("InventorySlot%dText"), SlotIndex),
				TEXT("EMPTY"),
				15.0f,
				FLinearColor(0.78f, 0.84f, 0.90f, 1.0f),
				ETextJustify::Left);
			if (SlotBorder != nullptr)
			{
				auto* Overlay=WidgetTree->ConstructWidget<UOverlay>();
				auto* NameSlot=Overlay->AddChildToOverlay(SlotText); NameSlot->SetHorizontalAlignment(HAlign_Fill);NameSlot->SetVerticalAlignment(VAlign_Fill);
				auto* Badge=MakeTextBlock(WidgetTree,*FString::Printf(TEXT("InventoryStellarStack%d"),SlotIndex),TEXT(""),17,FLinearColor(1,.94f,.70f));
				auto* BadgeSlot=Overlay->AddChildToOverlay(Badge);BadgeSlot->SetHorizontalAlignment(HAlign_Right);BadgeSlot->SetVerticalAlignment(VAlign_Top);
				Badge->SetVisibility(ESlateVisibility::HitTestInvisible);SlotBorder->SetContent(Overlay);
			}
			AddCanvasChild(InventoryCanvas, SlotBorder, FAnchors(0.0f, 0.0f), FVector2D(104.0f * SlotIndex, 0.0f), FVector2D(96.0f, 88.0f));
			InventorySlotBorders.Add(SlotBorder);
			InventorySlotTexts.Add(SlotText);
		}
		}
		InventoryDragPreview = MakeBorder(WidgetTree, TEXT("InventoryDragPreview"), FLinearColor(0.05f, 0.14f, 0.21f, 0.8f), 5);
		InventoryDragPreviewText = MakeTextBlock(WidgetTree, TEXT("InventoryDragPreviewText"), TEXT(""), 12, FLinearColor::White, ETextJustify::Center);
		InventoryDragPreview->SetContent(InventoryDragPreviewText);
		if (auto* GhostSlot = AddCanvasChild(GameplayLayer, InventoryDragPreview, FAnchors(0, 0), FVector2D::ZeroVector, FVector2D(140, 48))) GhostSlot->SetZOrder(100);
		InventoryDragPreview->SetVisibility(ESlateVisibility::Collapsed);
		SpaceDebugWidget = CreateWidget<UJTSSpaceDebugWidget>(GetOwningPlayer());
		if (auto* DebugSlot = GameplayLayer->AddChildToCanvas(SpaceDebugWidget))
		{
			DebugSlot->SetAnchors(FAnchors(1,0,1,1));
			constexpr float Width = UJTSSpaceDebugWidget::PanelWidth;
			DebugSlot->SetOffsets(FMargin(-Width, 24, Width, 24));
			DebugSlot->SetZOrder(50);
		}
		EquipmentHintText = MakeTextBlock(WidgetTree, TEXT("EquipmentHintText"), TEXT(""), 16.0f, FLinearColor(0.95f, 0.98f, 1.0f, 1.0f), ETextJustify::Center);
		AddCanvasChild(GameplayLayer, EquipmentHintText, FAnchors(0.5f, 1.0f), FVector2D(0.0f, -210.0f), FVector2D(420.0f, 24.0f), FVector2D(0.5f, 1.0f));
		InteractionPromptText = MakeTextBlock(WidgetTree, TEXT("InteractionPromptText"), TEXT(""), 17.0f, FLinearColor(0.90f, 0.96f, 1.0f, 1.0f), ETextJustify::Center);
		InteractionPromptSlot = AddCanvasChild(
			GameplayLayer,
			InteractionPromptText,
			FAnchors(0.0f, 0.0f),
			FVector2D::ZeroVector,
			FVector2D(280.0f, 54.0f),
			FVector2D(0.5f, 1.0f));
		CrosshairText = MakeTextBlock(WidgetTree, TEXT("CrosshairText"), TEXT("+"), 30.0f, FLinearColor(0.88f, 0.96f, 1.0f, 0.92f), ETextJustify::Center);
		FSlateFontInfo CrosshairFont = CrosshairText->GetFont();
		CrosshairFont.OutlineSettings.OutlineSize = 2;
		CrosshairFont.OutlineSettings.OutlineColor = FLinearColor(0.015f, 0.02f, 0.03f, 0.95f);
		CrosshairText->SetFont(CrosshairFont);
		AddCanvasChild(GameplayLayer, CrosshairText, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(36.0f, 36.0f), FVector2D(0.5f, 0.5f));

		SpacecraftWorldMarker = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SpacecraftWorldMarker"));
		SpacecraftWorldMarkerSlot = AddCanvasChild(
			GameplayLayer,
			SpacecraftWorldMarker,
			FAnchors(0.0f, 0.0f),
			FVector2D::ZeroVector,
			FVector2D(150.0f, 96.0f),
			FVector2D(0.5f, 1.0f));
		if (SpacecraftWorldMarker != nullptr)
		{
			const FLinearColor MarkerColor(0.22f, 0.91f, 0.90f, 1.0f);
			SpacecraftWorldMarkerText = MakeTextBlock(WidgetTree, TEXT("SpacecraftWorldMarkerText"), TEXT("SHIP"), 19.0f, MarkerColor, ETextJustify::Center);
			SpacecraftWorldMarkerDistanceText = MakeTextBlock(WidgetTree, TEXT("SpacecraftWorldMarkerDistanceText"), TEXT("0m"), 14.0f, MarkerColor, ETextJustify::Center);
			SpacecraftWorldMarkerArrowText = MakeTextBlock(WidgetTree, TEXT("SpacecraftWorldMarkerArrowText"), TEXT("▽"), 25.0f, MarkerColor, ETextJustify::Center);
			SpacecraftWorldMarkerDesignationText = MakeTextBlock(WidgetTree, TEXT("SpacecraftWorldMarkerDesignationText"), TEXT("[SPACECRAFT]"), 12.0f, MarkerColor, ETextJustify::Center);
			AddCanvasChild(SpacecraftWorldMarker, SpacecraftWorldMarkerText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(140.0f, 26.0f), FVector2D(0.5f, 0.0f));
			AddCanvasChild(SpacecraftWorldMarker, SpacecraftWorldMarkerDistanceText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 25.0f), FVector2D(140.0f, 21.0f), FVector2D(0.5f, 0.0f));
			AddCanvasChild(SpacecraftWorldMarker, SpacecraftWorldMarkerArrowText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 44.0f), FVector2D(42.0f, 28.0f), FVector2D(0.5f, 0.0f));
			AddCanvasChild(SpacecraftWorldMarker, SpacecraftWorldMarkerDesignationText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 70.0f), FVector2D(150.0f, 20.0f), FVector2D(0.5f, 0.0f));
		}

		SpacecraftEdgeIndicator = WidgetTree->ConstructWidget<UCanvasPanel>(UCanvasPanel::StaticClass(), TEXT("SpacecraftEdgeIndicator"));
		SpacecraftEdgeIndicatorSlot = AddCanvasChild(
			GameplayLayer,
			SpacecraftEdgeIndicator,
			FAnchors(0.0f, 0.0f),
			FVector2D::ZeroVector,
			FVector2D(116.0f, 62.0f),
			FVector2D(0.5f, 0.5f));
		if (SpacecraftEdgeIndicator != nullptr)
		{
			SpacecraftEdgeArrowText = MakeTextBlock(WidgetTree, TEXT("SpacecraftEdgeArrowText"), TEXT("^"), 26.0f, FLinearColor(0.22f, 0.91f, 0.90f, 1.0f), ETextJustify::Center);
			if (SpacecraftEdgeArrowText != nullptr)
			{
				SpacecraftEdgeArrowText->SetRenderTransformPivot(FVector2D(0.5f, 0.5f));
			}
			AddCanvasChild(SpacecraftEdgeIndicator, SpacecraftEdgeArrowText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 0.0f), FVector2D(42.0f, 30.0f), FVector2D(0.5f, 0.0f));
			SpacecraftEdgeDistanceText = MakeTextBlock(WidgetTree, TEXT("SpacecraftEdgeDistanceText"), TEXT("SHIP\n0m"), 15.0f, FLinearColor(0.22f, 0.91f, 0.90f, 1.0f), ETextJustify::Center);
			AddCanvasChild(SpacecraftEdgeIndicator, SpacecraftEdgeDistanceText, FAnchors(0.5f, 0.0f), FVector2D(0.0f, 30.0f), FVector2D(90.0f, 25.0f), FVector2D(0.5f, 0.0f));
		}

		RoomRadar = WidgetTree->ConstructWidget<UNativeWidgetHost>(UNativeWidgetHost::StaticClass(), TEXT("RoomRadar"));
		RoomRadar->SetVisibility(ESlateVisibility::Collapsed);
		AddCanvasChild(GameplayLayer, RoomRadar, FAnchors(1.f,0.f), FVector2D(-NavigationInset,14.), FVector2D(310.,305.), FVector2D(1.,0.));
		RightSidebarPanel = MakeBorder(WidgetTree, TEXT("RightSidebarPanel"), FLinearColor(0.02f, 0.03f, 0.07f, 0.88f), 6.0f);
		if (auto* SidebarSlot = AddCanvasChild(GameplayLayer, RightSidebarPanel, FAnchors(1.f, 0.f),
			FVector2D(-NavigationInset, 14.), FVector2D::ZeroVector, FVector2D(1., 0.)))
		{
			SidebarSlot->SetAutoSize(true);
		}
		UVerticalBox* const RightSidebarBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("RightSidebarBox"));
		if (RightSidebarPanel != nullptr && RightSidebarBox != nullptr)
		{
			RightSidebarPanel->SetContent(RightSidebarBox);

			FuelToMoonPanel = MakeBorder(WidgetTree, TEXT("FuelToMoonPanel"), FLinearColor(0.02f, 0.055f, 0.09f, 0.94f), 6.0f);
			UVerticalBox* const FuelToMoonBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("FuelToMoonBox"));
			if (FuelToMoonPanel != nullptr && FuelToMoonBox != nullptr)
			{
				FuelToMoonPanel->SetContent(FuelToMoonBox);
				AddVerticalChild(FuelToMoonBox, MakeTextBlock(WidgetTree, TEXT("FuelToMoonHeading"), TEXT("FUEL TO MOON"), 17.0f, FLinearColor(0.72f, 0.91f, 1.0f, 1.0f), ETextJustify::Center), FMargin(0.0f, 0.0f, 0.0f, 4.0f), HAlign_Center);

				USizeBox* const FuelProgressSize = WidgetTree->ConstructWidget<USizeBox>(USizeBox::StaticClass(), TEXT("FuelProgressSize"));
				if (FuelProgressSize != nullptr)
				{
					FuelProgressSize->SetWidthOverride(244.0f);
					FuelProgressSize->SetHeightOverride(14.0f);
					FuelProgressBar = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("FuelProgressBar"));
					if (FuelProgressBar != nullptr)
					{
						FuelProgressBar->SetBarFillType(EProgressBarFillType::LeftToRight);
						FuelProgressBar->SetPercent(0.0f);
						FuelProgressBar->SetFillColorAndOpacity(FLinearColor(1.0f, 0.48f, 0.12f, 1.0f));
						FuelProgressSize->SetContent(FuelProgressBar);
					}
				}
				AddVerticalChild(FuelToMoonBox, FuelProgressSize, FMargin(0.0f, 0.0f, 0.0f, 4.0f), HAlign_Center);

				FuelAmountText = MakeTextBlock(WidgetTree, TEXT("FuelAmountText"), TEXT("0 / 0"), 16.0f, FLinearColor::White, ETextJustify::Center);
				AddVerticalChild(FuelToMoonBox, FuelAmountText, FMargin(0.0f, 0.0f, 0.0f, 1.0f), HAlign_Center);
				FuelStatusText = MakeTextBlock(WidgetTree, TEXT("FuelStatusText"), TEXT("NEED FUEL"), 14.0f, FLinearColor(1.0f, 0.48f, 0.12f, 1.0f), ETextJustify::Center);
				AddVerticalChild(FuelToMoonBox, FuelStatusText, FMargin(0.0f, 0.0f), HAlign_Center);
			}
			AddVerticalChild(RightSidebarBox, FuelToMoonPanel, FMargin(0.0f, 0.0f, 0.0f, 8.0f));

			ShipResourcesPanel = MakeBorder(WidgetTree, TEXT("ShipResourcesPanel"), FLinearColor(0.035f, 0.055f, 0.10f, 0.94f), 6.0f);
			UVerticalBox* const ShipResourcesBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ShipResourcesBox"));
			if (ShipResourcesPanel != nullptr && ShipResourcesBox != nullptr)
			{
				ShipResourcesPanel->SetContent(ShipResourcesBox);
				AddVerticalChild(ShipResourcesBox, MakeTextBlock(WidgetTree, TEXT("ShipResourcesHeading"), TEXT("飞船资源"), 18.0f, FLinearColor(0.95f, 0.85f, 1.0f, 1.0f)), FMargin(0.0f, 0.0f, 0.0f, 5.0f));

				const EJTSResourceType DisplayedResourceTypes[] = {
					EJTSResourceType::Fuel,
					EJTSResourceType::Water,
					EJTSResourceType::Food,
					EJTSResourceType::Rock,
					EJTSResourceType::Ore,
					EJTSResourceType::Crystal,
					EJTSResourceType::Organic, EJTSResourceType::InorganicCarbon, EJTSResourceType::MoonAntCorpse, EJTSResourceType::ManufacturedPart, EJTSResourceType::HighGradeAlloy};
				for (int32 ResourceIndex = 0; ResourceIndex < UE_ARRAY_COUNT(DisplayedResourceTypes); ++ResourceIndex)
				{
					UHorizontalBox* const ResourceRow = WidgetTree->ConstructWidget<UHorizontalBox>(
						UHorizontalBox::StaticClass(),
						*FString::Printf(TEXT("ShipResourceRow%d"), ResourceIndex));
					UTextBlock* const ResourceNameText = MakeTextBlock(
						WidgetTree,
						*FString::Printf(TEXT("ShipResourceName%d"), ResourceIndex),
						ResourceTypeToString(DisplayedResourceTypes[ResourceIndex]).ToUpper(),
						15.0f,
						FLinearColor(0.80f, 0.88f, 0.98f, 1.0f));
					UTextBlock* const ResourceAmountText = MakeTextBlock(
						WidgetTree,
						*FString::Printf(TEXT("ShipResourceAmount%d"), ResourceIndex),
						TEXT("0"),
						15.0f,
						FLinearColor::White,
						ETextJustify::Right);
					USizeBox* const ResourceNameSize = WidgetTree->ConstructWidget<USizeBox>(
						USizeBox::StaticClass(),
						*FString::Printf(TEXT("ShipResourceNameSize%d"), ResourceIndex));
					USizeBox* const ResourceAmountSize = WidgetTree->ConstructWidget<USizeBox>(
						USizeBox::StaticClass(),
						*FString::Printf(TEXT("ShipResourceAmountSize%d"), ResourceIndex));
					if (ResourceNameSize != nullptr)
					{
						ResourceNameSize->SetWidthOverride(176.0f);
						ResourceNameSize->SetContent(ResourceNameText);
					}
					if (ResourceAmountSize != nullptr)
					{
						ResourceAmountSize->SetWidthOverride(72.0f);
						ResourceAmountSize->SetContent(ResourceAmountText);
					}
					if (ResourceRow != nullptr)
					{
						ResourceNameText->SetRenderTransformPivot(FVector2D(0.f, .5f));
						ResourceAmountText->SetRenderTransformPivot(FVector2D(1.f, .5f));
						ResourceRow->AddChildToHorizontalBox(ResourceNameSize);
						ResourceRow->AddChildToHorizontalBox(ResourceAmountSize);
						ResourceRow->SetVisibility(ESlateVisibility::Collapsed);
					}
					AddVerticalChild(ShipResourcesBox, ResourceRow, FMargin(0.0f, 1.0f));
					ShipResourceRows.Add(ResourceRow);
					ShipResourceNameTexts.Add(ResourceNameText);
					ShipResourceAmountTexts.Add(ResourceAmountText);
				}
			}
			AddVerticalChild(RightSidebarBox, ShipResourcesPanel, FMargin(0.0f, 0.0f));
		}

		EntranceProgressWidget = WidgetTree->ConstructWidget<UProgressBar>(UProgressBar::StaticClass(), TEXT("EntranceProgressWidget"));
		EntranceProgressWidget->SetFillColorAndOpacity(FLinearColor(1.0f, 0.80f, 0.05f));
		FProgressBarStyle EntranceStyle;
		EntranceStyle.BackgroundImage = FSlateColorBrush(FLinearColor(0.025f, 0.03f, 0.04f, 0.92f));
		EntranceStyle.FillImage = FSlateColorBrush(FLinearColor::White);
		EntranceProgressWidget->SetWidgetStyle(EntranceStyle);
		EntranceProgressWidget->SetBarFillType(EProgressBarFillType::LeftToRight);
		EntranceProgressSlot = AddCanvasChild(GameplayLayer, EntranceProgressWidget, FAnchors(0,0), FVector2D::ZeroVector,
			FVector2D(180,12), FVector2D(0.5f,0.5f));
		EntranceProgressWidget->SetVisibility(ESlateVisibility::Collapsed);
		BoardingProgressWidget = WidgetTree->ConstructWidget<UJTSCircularProgressWidget>(UJTSCircularProgressWidget::StaticClass(), TEXT("BoardingProgressWidget"));
		if (BoardingProgressWidget != nullptr)
		{
			BoardingProgressWidget->SetProgressColor(FLinearColor(0.20f, 0.80f, 1.0f, 1.0f));
			BoardingProgressWidget->SetBackgroundColor(FLinearColor(0.10f, 0.18f, 0.25f, 0.90f));
		}
		AddCanvasChild(GameplayLayer, BoardingProgressWidget, FAnchors(0.5f, 0.5f), FVector2D(0.0f, -40.0f), FVector2D(220.0f, 220.0f), FVector2D(0.5f, 0.5f));
		BoardingRemainingText = MakeTextBlock(WidgetTree, TEXT("BoardingRemainingText"), TEXT("2.0"), 34.0f, FLinearColor::White, ETextJustify::Center);
		AddCanvasChild(GameplayLayer, BoardingRemainingText, FAnchors(0.5f, 0.5f), FVector2D(0.0f, -42.0f), FVector2D(160.0f, 50.0f), FVector2D(0.5f, 0.5f));
		BoardingLabelText = MakeTextBlock(WidgetTree, TEXT("BoardingLabelText"), TEXT("BOARDING"), 18.0f, FLinearColor(0.70f, 0.90f, 1.0f, 1.0f), ETextJustify::Center);
		AddCanvasChild(GameplayLayer, BoardingLabelText, FAnchors(0.5f, 0.5f), FVector2D(0.0f, 40.0f), FVector2D(180.0f, 30.0f), FVector2D(0.5f, 0.5f));

		GameplayHelpText = MakeTextBlock(WidgetTree, TEXT("HelpText"), TEXT("WASD: MOVE    SHIFT: RUN    LMB: ATTACK    HOLD R: BOARD    F: HEADLAMP    V: CAMERA    WHEEL: ZOOM"), 16.0f, FLinearColor(0.85f, 0.95f, 1.0f, 1.0f), ETextJustify::Right);
		AddCanvasChild(GameplayLayer, GameplayHelpText, FAnchors(1.0f, 1.0f), FVector2D(-28.0f, -20.0f), FVector2D(960.0f, 56.0f), FVector2D(1.0f, 1.0f));
	}

	if (LaunchingLayer != nullptr)
	{
		UBorder* const LaunchBackground = MakeBorder(WidgetTree, TEXT("LaunchingBackground"), FLinearColor(0.015f, 0.035f, 0.12f, 0.95f));
		AddCanvasChild(LaunchingLayer, LaunchBackground, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
		UBorder* const LaunchCard = MakeBorder(WidgetTree, TEXT("LaunchingCard"), FLinearColor(0.06f, 0.10f, 0.22f, 0.96f), 28.0f);
		AddCanvasChild(LaunchingLayer, LaunchCard, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(700.0f, 250.0f), FVector2D(0.5f, 0.5f));
		UVerticalBox* const LaunchBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("LaunchingBox"));
		if (LaunchCard != nullptr && LaunchBox != nullptr)
		{
			LaunchCard->SetContent(LaunchBox);
			AddVerticalChild(LaunchBox, MakeTextBlock(WidgetTree, TEXT("LaunchingTitle"), TEXT("LAUNCHING..."), 42.0f, FLinearColor(1.0f, 0.86f, 0.24f, 1.0f), ETextJustify::Center), FMargin(0.0f, 24.0f, 0.0f, 18.0f));
			AddVerticalChild(LaunchBox, MakeTextBlock(WidgetTree, TEXT("LaunchingSubtitle"), TEXT("HOLD ON TO YOUR SPACE HELMET"), 22.0f, FLinearColor::White, ETextJustify::Center), FMargin(0.0f, 8.0f));
		}
	}

	if (ResultLayer != nullptr)
	{
		ResultBackground = MakeBorder(WidgetTree, TEXT("ResultBackground"), FLinearColor(0.28f, 0.015f, 0.02f, 0.97f));
		AddCanvasChild(ResultLayer, ResultBackground, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);
		UBorder* const ResultCard = MakeBorder(WidgetTree, TEXT("ResultCard"), FLinearColor(0.04f, 0.04f, 0.08f, 0.94f), 32.0f);
		AddCanvasChild(ResultLayer, ResultCard, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(780.0f, 570.0f), FVector2D(0.5f, 0.5f));
		UVerticalBox* const ResultBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("ResultBox"));
		if (ResultCard != nullptr && ResultBox != nullptr)
		{
			ResultCard->SetContent(ResultBox);
			ResultTitleText = MakeTextBlock(WidgetTree, TEXT("ResultTitle"), TEXT("OH NO!"), 48.0f, FLinearColor::White, ETextJustify::Center);
			ResultSubtitleText = MakeTextBlock(WidgetTree, TEXT("ResultSubtitle"), TEXT("EARTH CAUGHT THE SHIP!"), 27.0f, FLinearColor::White, ETextJustify::Center);
			ResultDetailText = MakeTextBlock(WidgetTree, TEXT("ResultDetail"), TEXT("NOT ENOUGH FUEL TO REACH THE MOON"), 20.0f, FLinearColor::White, ETextJustify::Center);
			AddVerticalChild(ResultBox, ResultTitleText, FMargin(0.0f, 12.0f, 0.0f, 8.0f));
			AddVerticalChild(ResultBox, ResultSubtitleText, FMargin(0.0f, 8.0f));
			AddVerticalChild(ResultBox, ResultDetailText, FMargin(0.0f, 8.0f, 0.0f, 18.0f));
			AddVerticalChild(ResultBox, MakeTextBlock(WidgetTree, TEXT("ResultArt"), TEXT("[  SHIP  ]\n      v\n   ( MOON )"), 28.0f, FLinearColor(0.75f, 0.85f, 1.0f, 1.0f), ETextJustify::Center), FMargin(0.0f, 4.0f, 0.0f, 18.0f));

			RestartButton = MakeButton(WidgetTree, TEXT("RestartButton"), TEXT("RESTART"));
			if (RestartButton != nullptr)
			{
				RestartButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleRestartClicked);
			}
			AddVerticalChild(ResultBox, RestartButton, FMargin(80.0f, 5.0f), HAlign_Fill);

			QuitButton = MakeButton(WidgetTree, TEXT("QuitButton"), TEXT("QUIT"));
			if (QuitButton != nullptr)
			{
				QuitButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleQuitClicked);
			}
			AddVerticalChild(ResultBox, QuitButton, FMargin(80.0f, 5.0f), HAlign_Fill);
		}
	}

	if (PauseMenuLayer != nullptr)
	{
		UBorder* const PauseBackground = MakeBorder(
			WidgetTree,
			TEXT("PauseMenuBackground"),
			FLinearColor(0.005f, 0.012f, 0.026f, 0.82f));
		AddCanvasChild(PauseMenuLayer, PauseBackground, FAnchors(0.0f, 0.0f, 1.0f, 1.0f), FVector2D::ZeroVector, FVector2D::ZeroVector);

		UBorder* const PauseCard = MakeBorder(
			WidgetTree,
			TEXT("PauseMenuCard"),
			FLinearColor(0.025f, 0.075f, 0.12f, 0.98f),
			22.0f);
		AddCanvasChild(PauseMenuLayer, PauseCard, FAnchors(0.5f, 0.5f), FVector2D::ZeroVector, FVector2D(500.0f, 470.0f), FVector2D(0.5f, 0.5f));
		UVerticalBox* const PauseMenuBox = WidgetTree->ConstructWidget<UVerticalBox>(UVerticalBox::StaticClass(), TEXT("PauseMenuBox"));
		if (PauseCard != nullptr && PauseMenuBox != nullptr)
		{
			PauseCard->SetContent(PauseMenuBox);
			AddVerticalChild(PauseMenuBox, MakeTextBlock(WidgetTree, TEXT("PauseMenuTitle"), TEXT("GAME MENU"), 30.0f, FLinearColor(0.22f, 0.91f, 0.90f, 1.0f), ETextJustify::Center), FMargin(0.0f, 18.0f, 0.0f, 18.0f));
			ResumeGameButton = MakeButton(WidgetTree, TEXT("ResumeGameButton"), TEXT("RESUME"));
			if (ResumeGameButton != nullptr)
			{
				ResumeGameButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleResumeGameClicked);
			}
			AddVerticalChild(PauseMenuBox, ResumeGameButton, FMargin(34.0f, 5.0f));

			GameMenuSessionDetailsButton = MakeButton(WidgetTree, TEXT("GameMenuSessionDetailsButton"), TEXT("SESSION DETAILS"));
			if (GameMenuSessionDetailsButton != nullptr)
			{
				GameMenuSessionDetailsButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleGameMenuSessionDetailsClicked);
			}
			AddVerticalChild(PauseMenuBox, GameMenuSessionDetailsButton, FMargin(34.0f, 5.0f));

			GameMenuSettingsButton = MakeButton(WidgetTree, TEXT("GameMenuSettingsButton"), TEXT("SETTINGS"));
			if (GameMenuSettingsButton != nullptr)
			{
				GameMenuSettingsButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleGameMenuSettingsClicked);
			}
			AddVerticalChild(PauseMenuBox, GameMenuSettingsButton, FMargin(34.0f, 5.0f));

			GameMenuInfoText = MakeTextBlock(WidgetTree, TEXT("GameMenuInfoText"), TEXT(""), 14.0f, FLinearColor(0.78f, 0.90f, 1.0f), ETextJustify::Center);
			AddVerticalChild(PauseMenuBox, GameMenuInfoText, FMargin(34.0f, 8.0f));

			ReturnToMainMenuButton = MakeButton(WidgetTree, TEXT("ReturnToMainMenuButton"), TEXT("LEAVE EXPEDITION"));
			if (ReturnToMainMenuButton != nullptr)
			{
				ReturnToMainMenuButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleReturnToMainMenuClicked);
			}
			AddVerticalChild(PauseMenuBox, ReturnToMainMenuButton, FMargin(34.0f, 5.0f));

			GameMenuQuitButton = MakeButton(WidgetTree, TEXT("GameMenuQuitButton"), TEXT("QUIT TO DESKTOP"));
			if (GameMenuQuitButton != nullptr)
			{
				GameMenuQuitButton->OnClicked.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleGameMenuQuitClicked);
			}
			AddVerticalChild(PauseMenuBox, GameMenuQuitButton, FMargin(34.0f, 5.0f, 34.0f, 18.0f));
		}
	}

	ApplyLayerVisibility(StartMenuLayer, false);
	ApplyLayerVisibility(SettingsLayer, false);
	ApplyLayerVisibility(GameplayLayer, false);
	ApplyLayerVisibility(LaunchingLayer, false);
	ApplyLayerVisibility(ResultLayer, false);
	ApplyLayerVisibility(PauseMenuLayer, false);
	ApplyLayerVisibility(RightSidebarPanel, false);
	ApplyLayerVisibility(ShipResourcesPanel, false);
	ApplyLayerVisibility(FuelToMoonPanel, false);
	ApplyLayerVisibility(InventoryPanel, false);
	ApplyLayerVisibility(StellarRow, false);
	ApplyLayerVisibility(InteractionPromptText, false);
	ApplyLayerVisibility(EquipmentHintText, false);
	ApplyLayerVisibility(CrosshairText, false);
	SetSpacecraftNavigationVisibility(false, false);
	ApplyLayerVisibility(GameplayHelpText, false);
	SetBoardingProgressVisible(false);
}

void UJTSPrototypeHUDWidget::BindGameState()
{
	AJTSGameState* const NewGameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	if (BoundGameState.Get() == NewGameState)
	{
		return;
	}

	if (AJTSGameState* const PreviousGameState = BoundGameState.Get())
	{
		PreviousGameState->OnGameplayPhaseChanged.RemoveDynamic(this, &UJTSPrototypeHUDWidget::HandleGameplayPhaseChanged);
	}

	BoundGameState = NewGameState;
	if (NewGameState != nullptr)
	{
		NewGameState->OnGameplayPhaseChanged.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleGameplayPhaseChanged);
		RefreshPhaseView(NewGameState->GetGameplayPhase());
	}
}

void UJTSPrototypeHUDWidget::BindPlayerHealth()
{
	AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
	UJTSHealthComponent* const NewHealthComponent = IsValid(PlayerCharacter)
		? PlayerCharacter->GetHealthComponent()
		: nullptr;
	if (BoundPlayerHealthComponent.Get() == NewHealthComponent)
	{
		if (IsValid(NewHealthComponent))
		{
			RefreshPlayerHealth(NewHealthComponent->GetHealth(), NewHealthComponent->GetMaxHealth());
		}
		return;
	}

	UnbindPlayerHealth();
	BoundPlayerHealthComponent = NewHealthComponent;
	if (IsValid(NewHealthComponent))
	{
		NewHealthComponent->OnHealthChanged.AddDynamic(this, &UJTSPrototypeHUDWidget::HandlePlayerHealthChanged);
		PlayerCharacter->GetVitalsComponent()->OnVitalsChanged.AddUObject(this, &UJTSPrototypeHUDWidget::HandlePlayerVitalsChanged);
		PlayerCharacter->GetInventoryComponent()->OnInventoryChanged.AddDynamic(this, &UJTSPrototypeHUDWidget::HandlePlayerInventoryChanged);
		RefreshPlayerHealth(NewHealthComponent->GetHealth(), NewHealthComponent->GetMaxHealth());
	}
	else
	{
		RefreshPlayerHealth(0.0f, 0.0f);
	}
}

void UJTSPrototypeHUDWidget::UnbindPlayerHealth()
{
	if (UJTSHealthComponent* const PreviousHealthComponent = BoundPlayerHealthComponent.Get())
	{
		PreviousHealthComponent->OnHealthChanged.RemoveDynamic(this, &UJTSPrototypeHUDWidget::HandlePlayerHealthChanged);
		if (const auto* Character = Cast<AJTSCharacter>(PreviousHealthComponent->GetOwner()))
		{
			Character->GetVitalsComponent()->OnVitalsChanged.RemoveAll(this);
			Character->GetInventoryComponent()->OnInventoryChanged.RemoveDynamic(this, &UJTSPrototypeHUDWidget::HandlePlayerInventoryChanged);
		}
	}
	BoundPlayerHealthComponent.Reset();
}

void UJTSPrototypeHUDWidget::BindPlayerStamina()
{
	AJTSCharacter* const Character = FindPlayerCharacter();
	UJTSStaminaComponent* const NewStamina = IsValid(Character) ? Character->GetStaminaComponent() : nullptr;
	if (BoundPlayerStaminaComponent.Get() != NewStamina)
	{
		UnbindPlayerStamina();
		BoundPlayerStaminaComponent = NewStamina;
		if (IsValid(NewStamina)) NewStamina->OnStaminaChanged.AddDynamic(this, &UJTSPrototypeHUDWidget::HandlePlayerStaminaChanged);
	}
	RefreshPlayerStamina(IsValid(NewStamina) ? NewStamina->GetCurrentStamina() : 0.0f,
		IsValid(NewStamina) ? NewStamina->GetMaxStamina() : 0.0f);
}

void UJTSPrototypeHUDWidget::UnbindPlayerStamina()
{
	if (UJTSStaminaComponent* Previous = BoundPlayerStaminaComponent.Get())
	{
		Previous->OnStaminaChanged.RemoveDynamic(this, &UJTSPrototypeHUDWidget::HandlePlayerStaminaChanged);
	}
	BoundPlayerStaminaComponent.Reset();
}

void UJTSPrototypeHUDWidget::BindSpacecraftResources()
{
	AJTSSpacecraftActor* const NewSpacecraft = FindSpacecraft();
	if (BoundSpacecraftResources.Get() == NewSpacecraft)
	{
		return;
	}

	UnbindSpacecraftResources();
	BoundSpacecraftResources = NewSpacecraft;
	if (IsValid(NewSpacecraft))
	{
		NewSpacecraft->OnShipResourcesChanged.AddDynamic(this, &UJTSPrototypeHUDWidget::HandleShipResourcesChanged);
	}

	RefreshShipResourcesSidebar();
}

void UJTSPrototypeHUDWidget::UnbindSpacecraftResources()
{
	if (AJTSSpacecraftActor* const PreviousSpacecraft = BoundSpacecraftResources.Get())
	{
		PreviousSpacecraft->OnShipResourcesChanged.RemoveDynamic(this, &UJTSPrototypeHUDWidget::HandleShipResourcesChanged);
	}
	BoundSpacecraftResources.Reset();
	PreviousShipResourceAmounts.Reset();
	ShipResourcePulseTimes.Init(1.f, ShipResourceRows.Num());
	ShipResourceEntryPulses.Init(false, ShipResourceRows.Num());
	UpdateShipResourcePulses(0.f);
}

void UJTSPrototypeHUDWidget::RefreshShipResourcesSidebar()
{
	const EJTSResourceType DisplayedResourceTypes[] = {
		EJTSResourceType::Fuel,
		EJTSResourceType::Water,
		EJTSResourceType::Food,
		EJTSResourceType::Rock,
		EJTSResourceType::Ore,
		EJTSResourceType::Crystal,
		EJTSResourceType::Organic, EJTSResourceType::InorganicCarbon, EJTSResourceType::MoonAntCorpse, EJTSResourceType::ManufacturedPart, EJTSResourceType::HighGradeAlloy};
	const AJTSSpacecraftActor* const Spacecraft = BoundSpacecraftResources.IsValid()
		? BoundSpacecraftResources.Get()
		: FindSpacecraft();
	const bool bHasBaseline = PreviousShipResourceAmounts.Num() == UE_ARRAY_COUNT(DisplayedResourceTypes);
	if (!bHasBaseline)
	{
		PreviousShipResourceAmounts.SetNumZeroed(UE_ARRAY_COUNT(DisplayedResourceTypes));
		ShipResourcePulseTimes.Init(-1.f, UE_ARRAY_COUNT(DisplayedResourceTypes));
		ShipResourceEntryPulses.Init(false, UE_ARRAY_COUNT(DisplayedResourceTypes));
	}

	for (int32 ResourceIndex = 0; ResourceIndex < UE_ARRAY_COUNT(DisplayedResourceTypes); ++ResourceIndex)
	{
		const int64 ResourceAmount = IsValid(Spacecraft)
			? Spacecraft->GetResourceHalfUnits(DisplayedResourceTypes[ResourceIndex])
			: 0;
		if (bHasBaseline && IsValid(Spacecraft) && ResourceAmount != PreviousShipResourceAmounts[ResourceIndex])
		{
			// First acquisition emphasizes the name and number together; later changes pulse only the number.
			ShipResourceEntryPulses[ResourceIndex] = PreviousShipResourceAmounts[ResourceIndex] <= 0 && ResourceAmount > 0;
			ShipResourcePulseTimes[ResourceIndex] = 0.f;
		}
		PreviousShipResourceAmounts[ResourceIndex] = ResourceAmount;
		if (ShipResourceRows.IsValidIndex(ResourceIndex) && ShipResourceRows[ResourceIndex] != nullptr)
		{
			ShipResourceRows[ResourceIndex]->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
		}
		if (ShipResourceNameTexts.IsValidIndex(ResourceIndex) && ShipResourceNameTexts[ResourceIndex] != nullptr)
		{
			ShipResourceNameTexts[ResourceIndex]->SetText(FText::FromString(ResourceTypeToString(DisplayedResourceTypes[ResourceIndex]).ToUpper()));
		}
		if (ShipResourceAmountTexts.IsValidIndex(ResourceIndex) && ShipResourceAmountTexts[ResourceIndex] != nullptr)
		{
			ShipResourceAmountTexts[ResourceIndex]->SetText(FText::FromString(JTSMaterialProcessing::FormatHalfUnits(ResourceAmount)));
		}
	}
	UpdateShipResourcePulses(0.f);
}

void UJTSPrototypeHUDWidget::UpdateShipResourcePulses(float DeltaSeconds)
{
	constexpr float Duration = .58f;
	for (int32 Index = 0; Index < ShipResourceRows.Num(); ++Index)
	{
		if (!ShipResourcePulseTimes.IsValidIndex(Index)) continue;
		float& Time = ShipResourcePulseTimes[Index];
		if (Time < 0.f) continue;
		const bool bActive = Time >= 0.f && Time < Duration;
		const float Remaining = bActive ? 1.f - FMath::Clamp(Time / Duration, 0.f, 1.f) : 0.f;
		// A single bounded punch, with a cubic ease-out to an exact resting transform.
		const float Weight = Remaining * Remaining * Remaining;
		const bool bEntry = ShipResourceEntryPulses.IsValidIndex(Index) && ShipResourceEntryPulses[Index];
		if (ShipResourceNameTexts.IsValidIndex(Index) && ShipResourceNameTexts[Index])
		{
			ShipResourceNameTexts[Index]->SetRenderScale(FVector2D(1.f + (bEntry ? .18f * Weight : 0.f)));
			ShipResourceNameTexts[Index]->SetRenderTranslation(FVector2D(0.f, bEntry ? -3.f * Weight : 0.f));
		}
		if (ShipResourceAmountTexts.IsValidIndex(Index) && ShipResourceAmountTexts[Index])
		{
			ShipResourceAmountTexts[Index]->SetRenderScale(FVector2D(1.f + .32f * Weight));
			ShipResourceAmountTexts[Index]->SetRenderTranslation(FVector2D(0.f, -3.f * Weight));
		}
		Time = bActive ? FMath::Min(Duration, Time + FMath::Max(0.f, DeltaSeconds)) : -1.f;
	}
}

void UJTSPrototypeHUDWidget::RefreshPlayerHealth(float CurrentHealth, float MaxHealth)
{
	const bool bHasPlayerHealth = BoundPlayerHealthComponent.IsValid();
	if (PlayerHealthPanel != nullptr)
	{
		PlayerHealthPanel->SetVisibility(bHasPlayerHealth ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}

	const float HealthPercent = MaxHealth > KINDA_SMALL_NUMBER
		? FMath::Clamp(CurrentHealth / MaxHealth, 0.0f, 1.0f)
		: 0.0f;
	if (PlayerHealthProgressBar != nullptr)
	{
		PlayerHealthProgressBar->SetPercent(HealthPercent);
		PlayerHealthProgressBar->SetFillColorAndOpacity(HealthPercent <= 0.30f
			? FLinearColor(1.0f, 0.30f, 0.18f, 1.0f)
			: FLinearColor(0.20f, 0.90f, 0.62f, 1.0f));
	}
	if (PlayerHealthAmountText != nullptr)
	{
		PlayerHealthAmountText->SetText(FText::FromString(FString::Printf(
			TEXT("%d / %d"),
			FMath::RoundToInt(FMath::Max(0.0f, CurrentHealth)),
			FMath::RoundToInt(FMath::Max(0.0f, MaxHealth)))));
	}
	RefreshPlayerVitalsRow();
}

void UJTSPrototypeHUDWidget::RefreshPlayerVitalsRow()
{
	if (!PlayerVitalsRow) return;

	const auto* Health = BoundPlayerHealthComponent.Get();
	const auto* Character = Health ? Cast<AJTSCharacter>(Health->GetOwner()) : nullptr;
	const bool bVisible = Character && PlayerCardPanel && PlayerCardPanel->IsVisible();
	PlayerVitalsRow->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!Character) return;

	const auto* Inventory = Character->GetInventoryComponent();
	const auto* Vitals = Character->GetVitalsComponent();
	const bool bAlive = !Health->IsDead();
	PlayerVitalsRow->SetVitals(Inventory->GetItemCount(EJTSItemId::Food), Inventory->GetItemCount(EJTSItemId::Water),
		bAlive && Vitals->IsHungry(), bAlive && Vitals->IsThirsty(), bAlive && Vitals->GetNauseaPenalty() > 0.f);
}

void UJTSPrototypeHUDWidget::HandlePlayerVitalsChanged(float, float)
{
	RefreshPlayerVitalsRow();
}

void UJTSPrototypeHUDWidget::HandlePlayerInventoryChanged(int32, int32)
{
	RefreshPlayerVitalsRow();
}

void UJTSPrototypeHUDWidget::HandlePlayerHealthChanged(float CurrentHealth, float MaxHealth)
{
	RefreshPlayerHealth(CurrentHealth, MaxHealth);
}

void UJTSPrototypeHUDWidget::RefreshPlayerStamina(float CurrentStamina, float MaxStamina)
{
	const float Percent = MaxStamina > KINDA_SMALL_NUMBER ? FMath::Clamp(CurrentStamina / MaxStamina, 0.0f, 1.0f) : 0.0f;
	const bool bCritical = Percent <= UJTSStaminaComponent::CriticalFraction;
	const bool bCaution = Percent <= 0.55f;
	const FLinearColor ActiveColor = bCritical
		? FLinearColor(1.0f, 0.23f, 0.18f, 1.0f)
		: bCaution ? FLinearColor(1.0f, 0.76f, 0.20f, 1.0f)
		: FLinearColor(0.28f, 0.98f, 0.58f, 1.0f);
	if (PlayerStaminaBar != nullptr)
	{
		PlayerStaminaBar->SetPercent(Percent);
		PlayerStaminaBar->SetFillColorAndOpacity(ActiveColor);
	}
}

void UJTSPrototypeHUDWidget::UpdatePlayerStaminaBarPosition(AJTSCharacter* Character)
{
	if (PlayerStaminaBar == nullptr || PlayerStaminaBarSlot == nullptr) return;
	if (!IsValid(Character) || !BoundPlayerStaminaComponent.IsValid()
		|| Character->IsBoarded() || Character->IsFirstPersonView())
	{
		PlayerStaminaBar->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	const UCapsuleComponent* const Capsule = Character->GetCapsuleComponent();
	const float HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 90.0f;
	const FVector AboveHead = Character->GetActorLocation()
		+ Character->GetActorUpVector() * (HalfHeight + 28.0f);
	FVector2D ScreenPosition;
	const FVector2D ScreenSize = GetViewportWidgetLocalSize();
	if (!ProjectWorldToViewportWidget(AboveHead, ScreenPosition)
		|| ScreenPosition.X < 48.0f || ScreenPosition.X > ScreenSize.X - 48.0f
		|| ScreenPosition.Y < 7.0f || ScreenPosition.Y > ScreenSize.Y - 7.0f)
	{
		PlayerStaminaBar->SetVisibility(ESlateVisibility::Collapsed);
		return;
	}
	PlayerStaminaBarSlot->SetPosition(ScreenPosition);
	PlayerStaminaBar->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
}

void UJTSPrototypeHUDWidget::HandlePlayerStaminaChanged(float CurrentStamina, float MaxStamina)
{
	RefreshPlayerStamina(CurrentStamina, MaxStamina);
}

void UJTSPrototypeHUDWidget::HandleShipResourcesChanged(int32 FuelCount, int32 WaterCount, int32 FoodCount)
{
	(void)FuelCount;
	(void)WaterCount;
	(void)FoodCount;
	RefreshShipResourcesSidebar();
	RefreshFuelToMoonHud();
}

void UJTSPrototypeHUDWidget::RefreshPhaseView(EJTSGameplayPhase NewGameplayPhase)
{
	CachedGameplayPhase = NewGameplayPhase;
	const bool bEarthCollection = NewGameplayPhase == EJTSGameplayPhase::EarthCollection;
	const bool bMoonExploration = NewGameplayPhase == EJTSGameplayPhase::MoonExploration;
	const bool bSpaceFlight = NewGameplayPhase == EJTSGameplayPhase::SpaceFlight;
	const AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const bool bSpaceWorldSurface = IsValid(SpaceWorldManager) && SpaceWorldManager->IsSurfaceGameplayReady();
	const bool bGameplaySurface = bEarthCollection || bMoonExploration || bSpaceWorldSurface;
	if (bGameplaySurface)
	{
		BindPlayerHealth();
		BindPlayerStamina();
	}
	if (NewGameplayPhase != EJTSGameplayPhase::WaitingToStart)
	{
		bSettingsVisible = false;
	}

	// Expedition lobby ownership moved to UJTSLobbyWidget. The old single-player start/settings
	// layers stay disabled so they cannot compete with replicated lobby state.
	ApplyLayerVisibility(StartMenuLayer, false);
	ApplyLayerVisibility(SettingsLayer, false);
	RefreshFlightNavigation(bGameplaySurface, 0.f);
	ApplyLayerVisibility(LaunchingLayer, NewGameplayPhase == EJTSGameplayPhase::Launching);
	ApplyLayerVisibility(ResultLayer, NewGameplayPhase == EJTSGameplayPhase::EarthCaptureFailure || NewGameplayPhase == EJTSGameplayPhase::MoonArrivalSuccess);
	ApplyLayerVisibility(TimeText, bEarthCollection);
	ApplyLayerVisibility(InteractionPromptText, bGameplaySurface && !bGameMenuOpen);
	ApplyLayerVisibility(EquipmentHintText, bGameplaySurface && !bGameMenuOpen);
	ApplyLayerVisibility(CrosshairText, false);
	ApplyLayerVisibility(GameplayHelpText, false);
	if (!bGameplaySurface) SetBoardingProgressVisible(false);
	if (NewGameplayPhase == EJTSGameplayPhase::WaitingToStart)
	{
		RefreshEarthCollectionDurationText();
	}

	if (NewGameplayPhase == EJTSGameplayPhase::EarthCaptureFailure || NewGameplayPhase == EJTSGameplayPhase::MoonArrivalSuccess)
	{
		RefreshResultView(NewGameplayPhase);
	}
	else if (bGameplaySurface)
	{
		RefreshGameplayHud();
	}
	else if (bSpaceFlight)
	{
		RefreshFlightHud();
	}
	else
	{
		SetBoardingProgressVisible(false);
		if (TimeText != nullptr)
		{
			TimeText->SetRenderScale(FVector2D(1.0f, 1.0f));
		}
	}
}

void UJTSPrototypeHUDWidget::SetFlightNavigationVisible(bool bVisible)
{
	if (CelestialMarkerWidget)
	{
		CelestialMarkerWidget->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	}
	ApplyLayerVisibility(FlightNavPanel, false);
	ApplyLayerVisibility(FlightTelemetryText, false);
}

AJTSSpacecraftActor* UJTSPrototypeHUDWidget::ResolveFlightSpacecraft() const
{
	if (AJTSSpacecraftActor* const PossessedCraft = Cast<AJTSSpacecraftActor>(
		GetOwningPlayer() != nullptr ? GetOwningPlayer()->GetPawn() : nullptr))
	{
		return PossessedCraft;
	}

	const AJTSCharacter* const Character = FindPlayerCharacter();
	return IsValid(Character) ? Character->GetBoardedSpacecraft() : nullptr;
}

bool UJTSPrototypeHUDWidget::IsLocalFlightDriver(const AJTSSpacecraftActor* Spacecraft) const
{
	const APlayerController* const PlayerController = GetOwningPlayer();
	const AJTSPlayerState* const PlayerState = PlayerController != nullptr
		? PlayerController->GetPlayerState<AJTSPlayerState>()
		: nullptr;
	return IsValid(Spacecraft)
		&& IsValid(PlayerState)
		&& Spacecraft->GetDriverPlayerState() == PlayerState
		&& Cast<AJTSSpacecraftActor>(PlayerController->GetPawn()) == Spacecraft;
}

void UJTSPrototypeHUDWidget::RefreshFlightNavigation(bool bSurface, float DeltaSeconds)
{
	AJTSCharacter* const Character = FindPlayerCharacter();
	AJTSSpacecraftActor* const Craft = ResolveFlightSpacecraft();
	const auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const bool bBoarded = IsValid(Craft);
	const bool bGameplay = bSurface || CachedGameplayPhase == EJTSGameplayPhase::SpaceFlight || bBoarded;
	const bool bFocused = Character && Character->IsCommunicatorFocusedInFirstPerson();
	ApplyLayerVisibility(GameplayLayer, bGameplay && !bFocused);

	// Surface readiness may replicate after the phase and possession on a joining client.
	const bool bPersonal = bSurface && IsValid(Character);
	if (PlayerCardPanel && (PlayerCardPanel->IsVisible() != bPersonal || InventoryPanel->IsVisible() != bPersonal))
	{
		ApplyLayerVisibility(PlayerCardPanel, bPersonal);
		ApplyLayerVisibility(InventoryPanel, bPersonal);
		ApplyLayerVisibility(StellarRow, bPersonal);
		RefreshPlayerVitalsRow();
	}

	// World phase and the shared ship cannot grant access to another player's HUD.
	const bool bAccess = !bGameMenuOpen && !bFocused && (bSurface || bBoarded)
		&& !(BoundGameState.IsValid() && BoundGameState->GetSolarHeat().IsTerminal())
		&& FJTSExpeditionOverlay::CanShowShipInfo(GetOwningPlayerPawn());
	const bool bHandheld = bAccess && !bBoarded && Character;
	auto* Room = bHandheld ? JTSBDeckMap::MapRoot(GetWorld(), Character->GetActorLocation()) : nullptr;
	RefreshRoomRadar(bHandheld ? Character : nullptr, Room, DeltaSeconds);

	const bool bFlight = bAccess && bBoarded && IsValid(Manager);
	const bool bGround = bHandheld && !Room && IsValid(Manager) && IsValid(Manager->GetCurrentPlanet());
	const bool bDriver = bFlight && IsLocalFlightDriver(Craft);
	SetFlightNavigationVisible(bFlight);
	ApplyLayerVisibility(FlightControlsPanel, bDriver);
	ApplyLayerVisibility(FlightLandedExitRow, bDriver && Craft->IsLanded());
	ApplyLayerVisibility(FlightSpeedText, bFlight && !Craft->IsLanded());
	ApplyLayerVisibility(CruiseNavigationWidget, bFlight || bGround);
	if (bFlight || bGround)
	{
		const float MapScale = bFlight && !Craft->IsLanded() ? .64f : .5f;
		if (CruiseNavigationWidget->GetRenderTransform().Scale.X != MapScale)
			CruiseNavigationWidget->SetRenderScale(FVector2D(MapScale));
		CruiseNavigationWidget->UpdateNavigation(Manager, bFlight ? Craft : FindSpacecraft(), Character);
	}
	else if (CruiseNavigationWidget) CruiseNavigationWidget->StopLocalSurfaceCapture();

	ApplyLayerVisibility(RightSidebarPanel, bAccess);
	ApplyLayerVisibility(ShipResourcesPanel, bAccess);
	ApplyLayerVisibility(FuelToMoonPanel, bAccess && CachedGameplayPhase == EJTSGameplayPhase::EarthCollection);
	if (CachedGameplayPhase == EJTSGameplayPhase::EarthCollection && TimeText)
	{
		if (auto* ClockSlot = Cast<UCanvasPanelSlot>(TimeText->Slot))
			ClockSlot->SetPosition(FVector2D(0., bAccess ? 108. : 28.));
	}
	if (bAccess)
	{
		BindSpacecraftResources();
		RefreshFuelToMoonHud();
		if (auto* SidebarSlot = Cast<UCanvasPanelSlot>(RightSidebarPanel->Slot))
		{
			const UWidget* Map = RoomRadar->IsVisible() ? static_cast<UWidget*>(RoomRadar.Get()) : CruiseNavigationWidget.Get();
			double Top = 14.;
			if (Map->IsVisible())
			{
				const auto* MapSlot = CastChecked<UCanvasPanelSlot>(Map->Slot);
				Top = MapSlot->GetPosition().Y + MapSlot->GetSize().Y * Map->GetRenderTransform().Scale.Y + 10.;
			}
			SidebarSlot->SetPosition(FVector2D(-NavigationInset, Top));
		}
	}
	else if (BoundSpacecraftResources.IsValid()) UnbindSpacecraftResources();
	if (bHandheld && !RoomRadar->IsVisible()) RefreshSpacecraftNavigation(FindSpacecraft());
	else SetSpacecraftNavigationVisibility(false, false);
	if (!bFlight) return;

	if (CelestialMarkerWidget)
	{
		auto Bodies = UJTSCelestialNavigationLibrary::GatherBodies(Manager, Craft);
		// Retain all geometry for occlusion, but never label a contact outside this scope.
		for (auto& Body : Bodies)
			if (Body.bShowScreenMarker)
				Body.bShowScreenMarker = CruiseNavigationWidget->IsFlightContact(
					Body.Planet ? static_cast<const AActor*>(Body.Planet.Get()) : Body.VisualActor.Get());
		CelestialMarkerWidget->UpdateMarkers(GetOwningPlayer(), Bodies,
			Manager->IsCruisePresentationActive(Craft));
	}
	if (FlightSpeedText)
		FlightSpeedText->SetText(FText::FromString(FString::Printf(TEXT("NAV  %s"),
			*UJTSCruiseNavigationWidget::FormatNavigationSpeed(Manager->GetNavigationSpeedCentimetersPerSecond(Craft)))));
}

void UJTSPrototypeHUDWidget::RefreshFlightHud()
{
	// A driver possesses the spacecraft rather than their character, so the normal gameplay HUD
	// refresh does not run for the person who needs the landed-state exit prompt.
	RefreshInteractionPrompt();

	if (FlightTelemetryText == nullptr)
	{
		return;
	}

	AJTSSpacecraftActor* const Spacecraft = ResolveFlightSpacecraft();
	if (!IsValid(Spacecraft) || bGameMenuOpen) return;
	ApplyLayerVisibility(GameplayHelpText, false);
	if (const auto* Interference = Spacecraft->GetInterferenceComponent(); Interference->IsControllingFlight())
	{
		// Navigation normally suppresses legacy telemetry; the takeover warning must remain visible.
		ApplyLayerVisibility(FlightTelemetryText, true);
		ApplyLayerVisibility(FlightControlsPanel, false);
		const TCHAR* Detail = TEXT("FLIGHT CONTROL OVERRIDDEN");
		switch (Interference->GetPhase())
		{
		case EJTSFlightInterferencePhase::Braking: Detail = TEXT("UNKNOWN FIELD DETECTED\nFLIGHT CONTROL OVERRIDDEN"); break;
		case EJTSFlightInterferencePhase::Turning: Detail = TEXT("EXTERNAL ATTITUDE COMMAND\nMANUAL INPUT OFFLINE"); break;
		case EJTSFlightInterferencePhase::Retreating: Detail = TEXT("TRAJECTORY FORCED OUTBOUND\nMAIN DRIVE IDLE"); break;
		case EJTSFlightInterferencePhase::Recovering: Detail = TEXT("SIGNAL FADING\nRESTORING MANUAL CONTROL"); break;
		default: break;
		}
		FlightTelemetryText->SetText(FText::FromString(FString::Printf(TEXT("SIGNAL LOST\n%s"), Detail)));
		FlightTelemetryText->SetColorAndOpacity(FSlateColor(FLinearColor(1.0f, 0.38f, 0.22f)));
		return;
	}
	FlightTelemetryText->SetColorAndOpacity(FSlateColor(FLinearColor(0.70f, 0.92f, 1.0f)));
	// FlightPlanet is explicitly cleared once a craft leaves a planet. In that state the HUD must
	// describe free flight instead of quietly reusing the previous world's CurrentPlanet as a Moon
	// altitude reference.
	const AJTSPlanetAnchor* const Planet = Spacecraft->GetFlightPlanet();
	if (!IsValid(Planet))
	{
		FlightTelemetryText->SetText(FText::FromString(Spacecraft->IsFlightAssistEnabled()
			? TEXT("DEEP SPACE\nFLIGHT ASSIST")
			: TEXT("DEEP SPACE\nINERTIAL FLIGHT")));
		return;
	}

	const int32 SpeedMetersPerSecond = FMath::Max(0, FMath::RoundToInt(Spacecraft->GetCurrentSpeed() / 100.0f));
	float SurfaceAltitude = 0.0f;
	const UJTSSpacecraftFlightMovementComponent* const FlightMovement = Spacecraft->GetFlightMovementComponent();
	if ((FlightMovement == nullptr || !FlightMovement->GetResolvedSurfaceAltitude(Planet, SurfaceAltitude))
		&& !Planet->GetAltitudeAboveSurface(Spacecraft->GetActorLocation(), SurfaceAltitude))
	{
		SurfaceAltitude = Planet->GetApproximateAltitude(Spacecraft->GetActorLocation());
	}
	const int32 AltitudeMeters = FMath::Max(0, FMath::RoundToInt(SurfaceAltitude / 100.0f));
	const EJTSSpacecraftFlightState FlightState = Spacecraft->GetFlightState();
	FJTSPlanetLandingValidationResult LandingPreview;
    const auto* Envelope = Spacecraft->GetSurfaceEnvelopeComponent();
    const auto Frame = Envelope->GetFrame();
    const bool bAtBoundary = Frame.bValid && FVector::DotProduct(Spacecraft->GetActorLocation()-Frame.Location,Frame.RadialUp)<100;
    const bool bLandingAvailable = !bAtBoundary || Spacecraft->GetLastLandingFailure()==EJTSLandingValidationFailure::None;
    LandingPreview.Failure=Spacecraft->GetLastLandingFailure();
	FString StateLine;
	FLinearColor StateColor(0.70f, 0.92f, 1.0f, 1.0f);
	switch (FlightState)
	{
	case EJTSSpacecraftFlightState::LandingAssist:
		switch (Spacecraft->GetLandingAssistPhase())
		{
		case EJTSSpacecraftLandingAssistPhase::Aligning:
			StateLine = TEXT("LANDING ASSIST\nDESCENDING / GEAR DEPLOY\nSPACE TO ABORT");
			break;
		case EJTSSpacecraftLandingAssistPhase::Descending:
			StateLine = TEXT("LANDING ASSIST\nCONTROLLED DESCENT\nSPACE TO ABORT");
			break;
		case EJTSSpacecraftLandingAssistPhase::Touchdown:
			StateLine = TEXT("LANDING ASSIST\nTOUCHDOWN");
			break;
		case EJTSSpacecraftLandingAssistPhase::None:
		default:
			StateLine = TEXT("LANDING ASSIST\nSTABILIZING");
			break;
		}
		StateColor = FLinearColor(1.0f, 0.84f, 0.32f, 1.0f);
		break;

	case EJTSSpacecraftFlightState::Landed:
		StateLine = TEXT("LANDED\nSURFACE LOCK ACTIVE");
		StateColor = FLinearColor(0.35f, 1.0f, 0.68f, 1.0f);
		break;

	case EJTSSpacecraftFlightState::LandingRequest:
		StateLine = TEXT("CHECKING TERRAIN / LANDING GEAR");
		StateColor = FLinearColor(1.0f, 0.84f, 0.32f, 1.0f);
		break;

	case EJTSSpacecraftFlightState::Flying:
	default:
		if (bLandingAvailable)
		{
			StateLine = Envelope->IsFollowing() ? TEXT("LOW FLIGHT\nCTRL DESCEND TO LAND") : TEXT("FLYING\nCTRL DESCEND");
		}
		else
		{
			switch (LandingPreview.Failure)
			{
			case EJTSLandingValidationFailure::TooHigh: StateLine = TEXT("DESCEND TO CHECK LANDING"); break;
			case EJTSLandingValidationFailure::TooFast: StateLine = TEXT("SLOW DOWN TO LAND"); break;
			case EJTSLandingValidationFailure::TooSteep: StateLine = TEXT("TERRAIN TOO STEEP"); break;
			case EJTSLandingValidationFailure::UnsupportedFoot: StateLine = TEXT("LANDING FOOT UNSUPPORTED"); break;
			case EJTSLandingValidationFailure::UnevenFootSurface: StateLine = TEXT("FOOTPAD TERRAIN TOO ROUGH"); break;
			case EJTSLandingValidationFailure::GearTravelExceeded: StateLine = TEXT("TERRAIN EXCEEDS GEAR TRAVEL"); break;
			case EJTSLandingValidationFailure::UnstableSupport: StateLine = TEXT("LANDING SUPPORT UNSTABLE"); break;
			case EJTSLandingValidationFailure::CollisionBlocked:
			case EJTSLandingValidationFailure::ApproachBlocked: StateLine = TEXT("LANDING PATH OBSTRUCTED"); break;
			default: StateLine = TEXT("CANNOT LAND HERE"); break;
			}
		}
		StateColor = bLandingAvailable
			? FLinearColor(0.35f, 1.0f, 0.68f, 1.0f)
			: FLinearColor(1.0f, 0.48f, 0.38f, 1.0f);
		break;
	}

	FlightTelemetryText->SetText(FText::FromString(FString::Printf(
		TEXT("SPD %d m/s\nALT %d m\n%s"),
		SpeedMetersPerSecond,
		AltitudeMeters,
		*StateLine)));
	FlightTelemetryText->SetColorAndOpacity(FSlateColor(StateColor));
}

void UJTSPrototypeHUDWidget::RefreshGameplayHud()
{
	const AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const bool bSpaceWorldSurfaceActive = IsValid(SpaceWorldManager) && SpaceWorldManager->IsSurfaceGameplayReady();
	if (!BoundGameState.IsValid() && !bSpaceWorldSurfaceActive)
	{
		return;
	}

	const bool bEarthCollection = BoundGameState.IsValid() && BoundGameState->IsEarthCollectionActive();
	const bool bMoonExploration = BoundGameState.IsValid() && BoundGameState->IsMoonExploration();
	if (bEarthCollection && TimeText != nullptr)
	{
		const float RemainingTime = BoundGameState->GetEarthCollectionRemainingTime();
		TimeText->SetText(FText::FromString(FString::Printf(TEXT("TIME: %s"), *FormatRemainingTime(RemainingTime))));
		TimeText->SetColorAndOpacity(FSlateColor(RemainingTime <= 5.0f ? FLinearColor(1.0f, 0.25f, 0.18f, 1.0f) : FLinearColor::White));
		TimeText->SetFont(FCoreStyle::GetDefaultFontStyle(FName(TEXT("Bold")), 34.0f));
	}

	AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
	RefreshInventorySlots();
	RefreshInteractionPrompt();
	RefreshEquipmentHint();
	const UJTSRangedWeaponComponent* const CrosshairRanged = PlayerCharacter != nullptr
		? PlayerCharacter->FindComponentByClass<UJTSRangedWeaponComponent>() : nullptr;
	const UJTSMeleeComponent* const CrosshairMelee = PlayerCharacter != nullptr
		? PlayerCharacter->FindComponentByClass<UJTSMeleeComponent>() : nullptr;
	const float PunchHitFeedback = IsValid(CrosshairMelee)
		? CrosshairMelee->GetConfirmedPunchHitFeedbackAlpha() : 0.0f;
	const auto* MiningStrike = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UJTSMiningStrikeComponent>() : nullptr;
	const float MiningFeedback = MiningStrike ? MiningStrike->GetImpactFeedback() : 0.f;
	const auto* CrosshairStellar = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UJTSStellarWeaponComponent>() : nullptr;
	const auto* CrosshairInventory = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
	const auto* CrosshairItem = CrosshairInventory ? UJTSItemDefinitionLibrary::GetItemDefinition(this, CrosshairInventory->GetActiveItemId()) : nullptr;
	const bool bHasDamagingHeldItem = CrosshairItem && CrosshairItem->IsHoldable()
		&& (CrosshairItem->CombatDamage > 0 || CrosshairItem->RangedDamage > 0);
	const bool bEmptyHandAiming = CrosshairInventory && CrosshairInventory->GetActiveItemId() == EJTSItemId::None
		&& CrosshairRanged && CrosshairRanged->IsAiming();
	const auto* Scanner = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UJTSHandScannerComponent>() : nullptr;
	const bool bScannerReticle = Scanner && Scanner->CanScan();
	const bool bCombatReticle = bHasDamagingHeldItem || bEmptyHandAiming || (CrosshairStellar && CrosshairStellar->HasActiveWeapon());
	const auto* Interaction = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UInteractionComponent>() : nullptr;
	const bool bCredentialAimPoint = Interaction && Interaction->ShouldShowCredentialAimPoint() && !PlayerCharacter->IsCommunicatorFocused();
	const bool bShowGameplayAiming = (bEarthCollection || bMoonExploration || bSpaceWorldSurfaceActive)
		&& !bGameMenuOpen
		&& PlayerCharacter != nullptr
		&& !PlayerCharacter->IsBoarded()
		&& (!PlayerCharacter->IsFirstPersonView() || !PlayerCharacter->IsCommunicatorFocused())
		&& (bCombatReticle || bScannerReticle || bCredentialAimPoint);
	const bool bShowPunchHit = !bGameMenuOpen && PlayerCharacter != nullptr
		&& !PlayerCharacter->IsBoarded() && !PlayerCharacter->IsCommunicatorFocused() && PunchHitFeedback > 0.0f;
	ApplyLayerVisibility(CrosshairText, bShowGameplayAiming || bShowPunchHit);
	if (CrosshairText != nullptr)
	{
		const UJTSRangedWeaponComponent* const Ranged = PlayerCharacter != nullptr
			? PlayerCharacter->FindComponentByClass<UJTSRangedWeaponComponent>() : nullptr;
		const bool bEquippedRanged = IsValid(Ranged) && Ranged->HasActiveRangedWeapon();
		const float ReticleKick = bEquippedRanged ? Ranged->GetReticleKickAlpha() : FMath::Max(PunchHitFeedback,MiningFeedback);
		const bool bCriticalHit = bEquippedRanged && Ranged->HasRecentConfirmedCriticalHit();
		const bool bToolTargetReady = MiningStrike && MiningStrike->IsDirectedToolEquipped()
			&& CrosshairMelee && IsValid(CrosshairMelee->GetCurrentMeleeTarget());
		const bool bShowAimPoint = bShowGameplayAiming && bCredentialAimPoint && !bCombatReticle && !bScannerReticle && !bShowPunchHit && MiningFeedback <= 0.f;
		CrosshairText->SetText(FText::FromString(bShowAimPoint ? TEXT("\u00B7") : (MiningFeedback > 0.f ? TEXT("\u00D7") : TEXT("+"))));
		CrosshairText->SetRenderScale(FVector2D(1.0f + 0.22f * ReticleKick + (bCriticalHit ? 0.20f : 0.0f)));
		CrosshairText->SetColorAndOpacity(FSlateColor(bScannerReticle ? FLinearColor(.42f, .92f, 1.f) : bCriticalHit
			? FLinearColor(1.0f, 0.78f, 0.20f)
			: (bShowPunchHit || MiningFeedback > 0 || (bEquippedRanged && Ranged->HasRecentConfirmedHit())
				? FLinearColor(1.0f, 0.56f, 0.24f)
				: (bToolTargetReady ? FLinearColor(.45f, 1.f, .72f) : FLinearColor::White))));
	}
	// The quickbar and contextual interaction prompt already teach surface actions. A second
	// persistent help line competes with the quickbar at narrower viewport sizes.
	if (WeaponStatusText != nullptr && WeaponStatusBar != nullptr)
	{
		const auto* Stellar = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UJTSStellarWeaponComponent>() : nullptr;
		const auto* Loadout = Stellar ? Stellar->GetLoadout() : nullptr;
		const bool bStellarHud = Stellar && Stellar->HasActiveWeapon() && Loadout;
		const bool bWeaponHud = (bEarthCollection || bMoonExploration || bSpaceWorldSurfaceActive) && !bGameMenuOpen
			&& PlayerCharacter != nullptr && !PlayerCharacter->IsBoarded() && IsValid(CrosshairRanged)
			&& (CrosshairRanged->HasActiveRangedWeapon() || bStellarHud);
		FString StatusLabel;
		float StatusPercent = 0.0f;
		FLinearColor StatusColor = FLinearColor::White;
		bool bStatusBar = false;
		if (bWeaponHud)
		{
			if (bStellarHud)
			{
				StatusPercent = Loadout->GetEnergy() / 100.0f;
				StatusLabel = FString::Printf(TEXT("星际能量 %.0f / 100   Tab 切换   1–9 普通"), Loadout->GetEnergy());
				const auto* Def = Stellar->GetEquippedWeaponDefinition();
				if (Def && Def->Mode == EJTSStellarWeaponMode::Disassembly)
					if (const auto* Ability = PlayerCharacter->FindComponentByClass<UJTSStellarAbilityComponent>())
						StatusLabel = FString::Printf(TEXT("%s · 锁定 %.0f%% · 能量 %.0f   右键切换"), Ability->IsEngineeringMode() ? TEXT("工程分解") : TEXT("战斗分解"), Ability->GetLockProgress() * 100, Loadout->GetEnergy());
				StatusColor = FLinearColor(0.65f,0.5f,1.0f);
				bStatusBar = true;
			}
			else if (CrosshairRanged->UsesEnergy())
			{
				// Red until the bar climbs back past the resume point; only then can the weapon fire again.
				const bool bLocked = CrosshairRanged->IsEnergyLocked();
				StatusPercent = CrosshairRanged->GetEnergyFraction();
				StatusLabel = bLocked ? TEXT("充能中…") : TEXT("能量");
				StatusColor = bLocked ? FLinearColor(1.0f, 0.22f, 0.18f, 1.0f) : FLinearColor(0.35f, 0.82f, 1.0f, 1.0f);
				bStatusBar = true;
			}
			else if (CrosshairRanged->UsesMagazine())
			{
				const int32 Ammo = CrosshairRanged->GetAmmo();
				StatusLabel = FString::Printf(TEXT("%d / %d"), Ammo, CrosshairRanged->GetMagazineSize());
				if (CrosshairRanged->IsReloading())
				{
					StatusPercent = CrosshairRanged->GetReloadProgress();
					StatusColor = FLinearColor(1.0f, 0.78f, 0.22f, 1.0f);
					bStatusBar = true;
				}
				else
				{
					StatusColor = Ammo <= FMath::Max(1, CrosshairRanged->GetMagazineSize() / 5)
						? FLinearColor(1.0f, 0.46f, 0.26f, 1.0f) : FLinearColor(0.92f, 0.97f, 1.0f, 1.0f);
				}
			}
		}
		bool bStatusPositionVisible = bStellarHud;
		auto* TextSlot = Cast<UCanvasPanelSlot>(WeaponStatusText->Slot);
		auto* BarSlot = Cast<UCanvasPanelSlot>(WeaponStatusBar->Slot);
		if (bStellarHud && TextSlot && BarSlot)
		{
			TextSlot->SetAnchors(FAnchors(1, 1)); TextSlot->SetAlignment(FVector2D(1, 1));
			TextSlot->SetPosition(FVector2D(-44, -150)); TextSlot->SetSize(FVector2D(320, 36));
			BarSlot->SetAnchors(FAnchors(1, 1)); BarSlot->SetAlignment(FVector2D(1, 1));
			BarSlot->SetPosition(FVector2D(-44, -128)); BarSlot->SetSize(FVector2D(320, 14));
			WeaponStatusText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 26));
			WeaponStatusText->SetJustification(ETextJustify::Right);
		}
		else if (TextSlot && BarSlot && InventoryPanelSlot && PlayerCharacter)
		{
			const auto* Inventory = PlayerCharacter->GetInventoryComponent();
			const int32 VisualIndex = Inventory ? Inventory->GetSelectedQuickbarSlot() - Inventory->GetQuickbarPageStart() : INDEX_NONE;
			if (InventorySlotBorders.IsValidIndex(VisualIndex) && InventorySlotBorders[VisualIndex]->IsVisible())
			{
				const auto* CellSlot = Cast<UCanvasPanelSlot>(InventorySlotBorders[VisualIndex]->Slot);
				if (CellSlot)
				{
					const FVector2D CellSize = CellSlot->GetSize();
					const float Scale = CellSize.X / 96.0f;
					const FVector2D BelowCell = InventoryPanelSlot->GetPosition() + CellSlot->GetPosition()
						+ FVector2D(0, CellSize.Y + 8 * Scale);
					TextSlot->SetAnchors(FAnchors(0, 0)); TextSlot->SetAlignment(FVector2D::ZeroVector);
					TextSlot->SetPosition(BelowCell); TextSlot->SetSize(FVector2D(CellSize.X, 26 * Scale));
					BarSlot->SetAnchors(FAnchors(0, 0)); BarSlot->SetAlignment(FVector2D::ZeroVector);
					BarSlot->SetPosition(BelowCell + FVector2D(0, 27 * Scale)); BarSlot->SetSize(FVector2D(CellSize.X, 4 * Scale));
					WeaponStatusText->SetFont(FCoreStyle::GetDefaultFontStyle("Bold", 18 * Scale));
					WeaponStatusText->SetJustification(ETextJustify::Center);
					bStatusPositionVisible = true;
				}
			}
		}
		WeaponStatusText->SetToolTipText(FText::FromString(bStellarHud ? TEXT("星际能量")
			: CrosshairRanged && CrosshairRanged->IsReloading() ? TEXT("换弹中") : TEXT("Z 主动换弹")));
		WeaponStatusText->SetText(FText::FromString(StatusLabel));
		WeaponStatusText->SetColorAndOpacity(FSlateColor(StatusColor));
		ApplyLayerVisibility(WeaponStatusText, bWeaponHud && bStatusPositionVisible && !StatusLabel.IsEmpty());
		WeaponStatusBar->SetPercent(StatusPercent);
		WeaponStatusBar->SetFillColorAndOpacity(StatusColor);
		ApplyLayerVisibility(WeaponStatusBar, bWeaponHud && bStatusPositionVisible && bStatusBar);
	}
	ApplyLayerVisibility(GameplayHelpText, false);

	if (AvatarBlock != nullptr)
	{
		if (const AJTSPlayerState* const PlayerState = GetOwningPlayer() != nullptr ? GetOwningPlayer()->GetPlayerState<AJTSPlayerState>() : nullptr)
		{
			AvatarBlock->SetBrushColor(PlayerState->GetAvatarLinearColor());
		}
		else if (const UJTSGameInstance* const GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance<UJTSGameInstance>() : nullptr)
		{
			AvatarBlock->SetBrushColor(GameInstance->GetSelectedAvatarLinearColor());
		}
	}
	if (RocketIconCanvas != nullptr)
	{
		RocketIconCanvas->SetVisibility(PlayerCharacter != nullptr && PlayerCharacter->IsBoarded() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
	}
}

void UJTSPrototypeHUDWidget::RefreshEarthCollectionDurationText()
{
	if (StartRulesText == nullptr)
	{
		return;
	}

	const AJTSGameState* const GameState = BoundGameState.Get();
	if (!IsValid(GameState) || !GameState->IsEarthCollectionActive())
	{
		StartRulesText->SetText(FText::FromString(TEXT("TIME LIMITED\nTWO HANDS\nONE TERRIBLE PLAN")));
		return;
	}

	const int32 DisplayedDuration = FMath::Max(0, FMath::CeilToInt(GameState->GetEarthCollectionRemainingTime()));
	StartRulesText->SetText(FText::FromString(FString::Printf(
		TEXT("%d SECONDS\nTWO HANDS\nONE TERRIBLE PLAN"),
		DisplayedDuration)));
}

void UJTSPrototypeHUDWidget::RefreshFuelToMoonHud()
{
	if (!FuelToMoonPanel || !FuelToMoonPanel->IsVisible() || !BoundGameState.IsValid()) return;
	const float RequiredFuel = BoundGameState->GetEarthLaunchFuelRequirement();
	const AJTSSpacecraftActor* const Spacecraft = FindSpacecraft();
	const int32 CurrentFuel = IsValid(Spacecraft) ? Spacecraft->GetFuelCount() : 0;
	const float Progress = RequiredFuel > 0.0f
		? FMath::Clamp(static_cast<float>(CurrentFuel) / RequiredFuel, 0.0f, 1.0f)
		: 1.0f;
	const bool bHasEnoughFuel = static_cast<float>(CurrentFuel) >= RequiredFuel;
	const FLinearColor StatusColor = bHasEnoughFuel
		? FLinearColor(0.18f, 0.90f, 0.63f, 1.0f)
		: FLinearColor(1.0f, 0.48f, 0.12f, 1.0f);
	const float RoundedRequiredFuel = FMath::RoundToFloat(RequiredFuel);
	const FString RequiredFuelText = FMath::IsNearlyEqual(RequiredFuel, RoundedRequiredFuel)
		? FString::FromInt(FMath::RoundToInt(RequiredFuel))
		: FString::SanitizeFloat(RequiredFuel);

	if (FuelProgressBar != nullptr)
	{
		FuelProgressBar->SetPercent(Progress);
		FuelProgressBar->SetFillColorAndOpacity(StatusColor);
	}
	if (FuelAmountText != nullptr)
	{
		FuelAmountText->SetText(FText::FromString(FString::Printf(TEXT("%d / %s"), CurrentFuel, *RequiredFuelText)));
	}
	if (FuelStatusText != nullptr)
	{
		FuelStatusText->SetText(FText::FromString(bHasEnoughFuel ? TEXT("READY") : TEXT("NEED FUEL")));
		FuelStatusText->SetColorAndOpacity(FSlateColor(StatusColor));
	}
}

void UJTSPrototypeHUDWidget::UpdateDiscoveryReveals()
{
	const auto* Discovery = UJTSDiscoveryComponent::Find(this);
	const int32 Count = Discovery ? Discovery->GetRecords().Num() : 0;
	if (ObservedDiscovery.Get() != Discovery || Count < ObservedDiscoveryCount)
	{
		ObservedDiscovery = Discovery;
		ObservedDiscoveryCount = Count;
		DiscoveryRevealStarts.Reset();
	}
	const double Now = GetWorld()->GetTimeSeconds();
	for (int32 Index = ObservedDiscoveryCount; Index < Count; ++Index)
	{
		const auto& Record = Discovery->GetRecords()[Index];
		DiscoveryRevealStarts.Add({Record.ItemId, Record.SpecimenId}, Now);
	}
	ObservedDiscoveryCount = Count;
	for (auto It = DiscoveryRevealStarts.CreateIterator(); It; ++It)
	{
		if (Now - It.Value() >= RevealTime) It.RemoveCurrent();
	}
}

float UJTSPrototypeHUDWidget::GetDiscoveryRevealAge(const FJTSItemInstance& Item) const
{
	if (!Item.IsEmpty() && !Item.bNeedsHandScan)
	{
		if (const double* Start = DiscoveryRevealStarts.Find({Item.ItemId, Item.SpecimenId}))
		{
			return float(GetWorld()->GetTimeSeconds() - *Start);
		}
	}
	return RevealTime;
}

void UJTSPrototypeHUDWidget::RefreshInventorySlots()
{
	if (InventorySlotTexts.IsEmpty())
	{
		return;
	}

	const AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
	const UJTSInventoryComponent* const Inventory = PlayerCharacter != nullptr
		? PlayerCharacter->GetInventoryComponent()
		: nullptr;
	const int32 InventoryCapacity = FMath::Max(1, IsValid(Inventory) ? Inventory->GetInventoryCapacity() : 1);
	const int32 PageStart = IsValid(Inventory)
		? Inventory->GetQuickbarPageStart()
		: 0;
	const int32 VisibleSlotCount = FMath::Clamp(
		InventoryCapacity - PageStart,
		0,
		UJTSInventoryComponent::MaximumQuickbarSlots);
	const int32 SelectedSlotIndex = IsValid(Inventory)
		? Inventory->GetSelectedQuickbarSlot()
		: INDEX_NONE;
	const TArray<FJTSItemInstance>* const Items = IsValid(Inventory)
		? &Inventory->GetItemSlots()
		: nullptr;

	const auto* PS = GetOwningPlayer() ? GetOwningPlayer()->GetPlayerState<AJTSPlayerState>() : nullptr;
	const auto* Loadout = PS ? PS->GetStellarLoadout() : nullptr;
	const FVector2D StellarSize = SJTSStellarLoadoutView::LayoutSize(Loadout ? Loadout->GetAvailableSlots() : 9);
	const auto Layout = FJTSGameUILayout::InventoryDock(GetViewportWidgetLocalSize(), VisibleSlotCount,
		StellarSize, SJTSStellarLoadoutView::SlotCenter(0).Y);

	if (InventoryPanelSlot != nullptr)
	{
		InventoryPanelSlot->SetPosition(Layout.InventoryPosition);
		InventoryPanelSlot->SetSize(Layout.InventorySize);
	}
	if (StellarRowSlot)
	{
		StellarRowSlot->SetPosition(Layout.StellarPosition);
		StellarRowSlot->SetSize(StellarSize);
		StellarRow->SetRenderScale(FVector2D(Layout.StellarScale));
		StellarRow->SetRenderTransformPivot(FVector2D::ZeroVector);
	}
	const auto* PC = Cast<AJTSPlayerController>(GetOwningPlayer());
	const bool bRejectStellarDrop = PC && PC->IsStellarItemDragging();

	for (int32 VisualSlotIndex = 0; VisualSlotIndex < InventorySlotTexts.Num(); ++VisualSlotIndex)
	{
		const bool bSlotVisible = VisualSlotIndex < VisibleSlotCount;
		const int32 InventorySlotIndex = PageStart + VisualSlotIndex;
		const bool bSelected = bSlotVisible && (!Loadout || Loadout->GetActiveCoreSlot() == INDEX_NONE)
			&& InventorySlotIndex == SelectedSlotIndex;
		const FJTSItemInstance Item = bSlotVisible && Items && Items->IsValidIndex(InventorySlotIndex)
			? (*Items)[InventorySlotIndex] : FJTSItemInstance();
		const FDiscoveryRevealStyle Reveal(GetDiscoveryRevealAge(Item));
		if (InventorySlotBorders.IsValidIndex(VisualSlotIndex) && InventorySlotBorders[VisualSlotIndex] != nullptr)
		{
			InventorySlotBorders[VisualSlotIndex]->SetVisibility(bSlotVisible
				? ESlateVisibility::Visible
				: ESlateVisibility::Collapsed);
			const FLinearColor Fill = bRejectStellarDrop ? FLinearColor(0.08f, 0.08f, 0.08f, 0.70f)
				: bSelected ? FLinearColor(0.07f, 0.27f, 0.34f, 0.40f) : FLinearColor(0.06f, 0.13f, 0.19f, 0.30f);
			const FLinearColor Edge = bRejectStellarDrop ? FLinearColor(0.30f, 0.30f, 0.30f, 0.85f)
				: bSelected ? FLinearColor(0.42f, 0.90f, 1.0f, 0.95f) : FLinearColor(0.38f, 0.70f, 0.82f, 0.65f);
			InventorySlotBorders[VisualSlotIndex]->SetBrush(FSlateRoundedBoxBrush(
				FMath::Lerp(Fill, FLinearColor(.055f, .28f, .23f, .88f), Reveal.Glow), 6.f,
				FMath::Lerp(Edge, RevealColor, Reveal.Glow), 1.f + 1.7f * Reveal.Glow));
			InventorySlotBorders[VisualSlotIndex]->SetRenderScale(FVector2D(1.f + (Reveal.Scale - 1.f) * .44f));
			InventorySlotBorders[VisualSlotIndex]->SetBrushColor(FLinearColor::White);
			InventorySlotBorders[VisualSlotIndex]->SetPadding(FMargin(5.0f * Layout.StellarScale, 10.0f * Layout.StellarScale));
			InventorySlotBorders[VisualSlotIndex]->SetClipping(EWidgetClipping::ClipToBounds);
			if (UCanvasPanelSlot* const LayoutSlot = Cast<UCanvasPanelSlot>(InventorySlotBorders[VisualSlotIndex]->Slot))
			{
				LayoutSlot->SetPosition(FVector2D(
					static_cast<float>(VisualSlotIndex) * (Layout.SlotWidth + Layout.SlotGap),
					0.0f));
				LayoutSlot->SetSize(FVector2D(Layout.SlotWidth, Layout.SlotHeight));
			}
		}

		if (InventorySlotTexts.IsValidIndex(VisualSlotIndex) && InventorySlotTexts[VisualSlotIndex] != nullptr)
		{
			FString SlotLabel = Item.IsEmpty()
				? TEXT("空")
				: ((!UJTSDiscoveryComponent::IsKnown(this,Item) || Item.CustomDisplayName.IsEmpty())
					? UJTSDiscoveryComponent::DisplayName(this,Item).ToString()
					: Item.CustomDisplayName.ToString());
			if (Reveal.bHideName) SlotLabel = TEXT("???");
			else if (Item.ItemId==EJTSItemId::EcoProbeSpade) SlotLabel=NSLOCTEXT("JTS","QuickSpade","探测铲").ToString();
			else if (Item.ItemId==EJTSItemId::PortableCommunicator) SlotLabel=NSLOCTEXT("JTS","QuickComms","通讯器").ToString();
			if (auto* Badge=Cast<UTextBlock>(GetWidgetFromName(*FString::Printf(TEXT("InventoryStellarStack%d"),VisualSlotIndex))))
			{
				Badge->SetText(FText::FromString(!Item.IsEmpty() && Item.IsStellar()?FJTSItemInstance::StackBadge(Item.StackCount):FString()));
				Badge->SetFont(FCoreStyle::GetDefaultFontStyle(TEXT("Bold"),FMath::RoundToInt(17*Layout.StellarScale)));
			}
			if (!Item.IsEmpty() && !Item.IsStellar() && Item.StackCount > 1)
			{
				SlotLabel += FString::Printf(TEXT(" x%d"), Item.StackCount);
			}
			InventorySlotTexts[VisualSlotIndex]->SetText(FText::FromString(
				FString::Printf(TEXT("%d\n%s"), VisualSlotIndex + 1, *SlotLabel)));
			InventorySlotTexts[VisualSlotIndex]->SetFont(FCoreStyle::GetDefaultFontStyle(
				FName(TEXT("Bold")), FMath::Max(1, FMath::RoundToInt(14.0f * Layout.StellarScale))));
			const FText SlotTooltip = Item.IsBiologicalCorpse()
				? FText::Format(NSLOCTEXT("JTS", "CorpseQuickbarTooltip", "{0}\n[G] 生吃"), FText::FromString(SlotLabel))
				: FText::FromString(SlotLabel);
			InventorySlotBorders[VisualSlotIndex]->SetToolTipText(SlotTooltip);
			InventorySlotTexts[VisualSlotIndex]->SetAutoWrapText(false);
			InventorySlotTexts[VisualSlotIndex]->SetTextOverflowPolicy(ETextOverflowPolicy::Ellipsis);
			const FLinearColor TextColor = bRejectStellarDrop
				? FLinearColor(0.40f, 0.40f, 0.40f, 1.0f) : bSelected
				? FLinearColor(0.88f, 1.0f, 1.0f, 1.0f)
				: FLinearColor(0.78f, 0.84f, 0.90f, 1.0f);
			InventorySlotTexts[VisualSlotIndex]->SetColorAndOpacity(FSlateColor(FMath::Lerp(TextColor, RevealColor, Reveal.Glow)));
			InventorySlotTexts[VisualSlotIndex]->SetRenderScale(FVector2D(Reveal.Scale));
		}
	}
}

bool UJTSPrototypeHUDWidget::ProjectWorldToViewportWidget(
	const FVector& WorldLocation,
	FVector2D& OutWidgetPosition) const
{
	OutWidgetPosition = FVector2D::ZeroVector;
	// ProjectWorldLocationToWidgetPosition returns coordinates in the owning viewport widget's
	// Slate-local space. These can be written directly to our RootCanvas slots; converting them
	// a second time with a viewport or DPI offset caused the shared prompt/marker displacement.
	APlayerController* const PlayerController = GetOwningPlayer();
	return IsValid(PlayerController)
		&& UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(
			PlayerController,
			WorldLocation,
			OutWidgetPosition,
			true);
}

int32 UJTSPrototypeHUDWidget::NativePaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& Clip,
	FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const
{
	if (const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
		State && State->GetSolarHeat().IsTerminal())
	{
		const int32 EndingLayer = FJTSExpeditionOverlay::Paint(this, Geometry, Elements, Layer);
		return bGameMenuOpen ? Super::NativePaint(Args, Geometry, Clip, Elements, EndingLayer + 1, Style, bEnabled)
			: EndingLayer;
	}

	const int32 LastLayer = FJTSExpeditionOverlay::Paint(this, Geometry, Elements,
		Super::NativePaint(Args, Geometry, Clip, Elements, Layer, Style, bEnabled));
	const auto* Controller = Cast<AJTSPlayerController>(GetOwningPlayer());
	const auto* Character = FindPlayerCharacter();
	const auto* Scanner = Character ? Character->FindComponentByClass<UJTSHandScannerComponent>() : nullptr;
	if (bGameMenuOpen || (Controller && Controller->IsSpaceShopOpen())
		|| !Scanner || !Scanner->IsScanning() || !Scanner->CanScan()) return LastLayer;

	FSlateFontInfo Font = FCoreStyle::GetDefaultFontStyle(TEXT("Bold"), 16);
	Font.OutlineSettings.OutlineSize = 1;
	Font.OutlineSettings.OutlineColor = FLinearColor(.025f, .12f, .15f);
	const auto* Interaction = Character->FindComponentByClass<UInteractionComponent>();
	for (const auto& WeakTarget : Scanner->GetVisibleScanTargets())
	{
		const AActor* Target = WeakTarget.Get();
		if (!Target || Target == PreviousPromptPickup.Get() || (Interaction && Interaction->GetCurrentInteractable() == Target)) continue;
		const auto* Pickup = Cast<AJTSWorldPickupActor>(Target);
		const auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Target);
		const auto* Clinger = Cast<AJTSWormInfestation>(Target);
		if (!Pickup && !Creature && !Clinger) continue;
		FJTSItemInstance Sample;
		const UPrimitiveComponent* Body = nullptr;
		if (Creature && !Creature->GetHandScanSample(Sample, Body)) continue;
		if (Clinger && !Clinger->GetHandScanSample(Sample, Body)) continue;
		const FVector Anchor = Pickup ? Pickup->GetInteractionAnchorWorldLocation()
			: Body->Bounds.Origin + Target->GetActorUpVector() * Body->Bounds.BoxExtent.GetMin();
		FVector2D Position;
		if (!ProjectWorldToViewportWidget(Anchor, Position)) continue;
		const bool bDead = (Creature && !Creature->IsAlive()) || (Clinger && Clinger->Health->IsDead())
			|| (Pickup && Pickup->GetItemInstance().IsBiologicalCorpse());
		const double Width = bDead ? 78. : 34.;
		FSlateDrawElement::MakeText(Elements, LastLayer + 1,
			Geometry.ToPaintGeometry(FVector2D(Width, 20.), FSlateLayoutTransform(Position - FVector2D(Width * .5, 22.))),
			bDead ? TEXT("???[死亡]") : TEXT("???"), Font, ESlateDrawEffect::None, FLinearColor(.65f, .92f, .93f));
	}
	return LastLayer + 1;
}

FVector2D UJTSPrototypeHUDWidget::GetViewportWidgetLocalSize() const
{
	// bPlayerViewportRelative=true above is paired with PlayerScreen geometry here.  Keeping
	// projection and screen bounds in this one Slate-local space avoids mixing viewport-absolute
	// pixels with canvas coordinates (and remains correct if a player viewport has an offset).
	APlayerController* const PlayerController = GetOwningPlayer();
	FGeometry PlayerScreenGeometry = IsValid(PlayerController)
		? UWidgetLayoutLibrary::GetPlayerScreenWidgetGeometry(PlayerController)
		: UWidgetLayoutLibrary::GetViewportWidgetGeometry(this);
	FVector2D LocalSize = PlayerScreenGeometry.GetLocalSize();
	if (LocalSize.X <= KINDA_SMALL_NUMBER || LocalSize.Y <= KINDA_SMALL_NUMBER)
	{
		LocalSize = GetCachedGeometry().GetLocalSize();
	}
	return FVector2D(FMath::Max(1.0f, LocalSize.X), FMath::Max(1.0f, LocalSize.Y));
}

void UJTSPrototypeHUDWidget::RefreshEquipmentHint()
{
	FText Hint;
	const AJTSPlayerController* const OwningController = Cast<AJTSPlayerController>(GetOwningPlayer());
	if (!bGameMenuOpen && (!IsValid(OwningController) || !OwningController->IsSpaceShopOpen()))
	{
		if (AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
			IsValid(PlayerCharacter) && !PlayerCharacter->IsBoarded())
		{
			const auto* Interaction = PlayerCharacter->FindComponentByClass<UInteractionComponent>();
			const auto* Scanner = PlayerCharacter->FindComponentByClass<UJTSHandScannerComponent>();
			const auto* Target = Interaction ? Cast<IInteractable>(Interaction->GetCurrentInteractable()) : nullptr;
			const bool bSecondaryInteractionReady = Target && Target->CanExecuteSecondaryInteraction(PlayerCharacter);
			if (const UJTSWallClimbComponent* const Climb = PlayerCharacter->FindComponentByClass<UJTSWallClimbComponent>();
				IsValid(Climb) && Climb->IsClimbing())
			{
				Hint = FText::FromString(TEXT("[W/A/D] 沿墙攀爬  [S] 快速下攀  [空格] 跃攀  [S]+[空格] 松手下落  [C] 松手"));
			}
			else if ((PlayerCharacter->IsCommunicatorFocused() || !bSecondaryInteractionReady) && Scanner && Scanner->CanUseScanner())
			{
				if (Scanner->CanScan())
				{
					Hint = Scanner->GetFeedback();
					if (Hint.IsEmpty()) Hint = NSLOCTEXT("JTSHandScanner", "ScanHint", "[F] 扫描");
				}
				else
				{
					Hint = NSLOCTEXT("JTSHandScanner", "RaiseHint", "[鼠标右键] 举起通讯器");
				}
			}
			else if (const UJTSInventoryComponent* const Inventory = PlayerCharacter->FindComponentByClass<UJTSInventoryComponent>();
				!bSecondaryInteractionReady && IsValid(Inventory) && Inventory->GetActiveItemId() == EJTSItemId::WaistLamp && Inventory->OwnsWaistLamp())
			{
				Hint = Inventory->IsWaistLampEquipped()
					? FText::FromString(TEXT("[F] 关掉头灯"))
					: FText::FromString(TEXT("[F] 打开头灯"));
			}
			else if (PlayerCharacter->GetInventoryComponent()->GetActiveItem().IsBiologicalCorpse()
				&& PlayerCharacter->GetVitalsComponent()->CanConsumeSupply(EJTSItemId::MoonAntCorpse))
			{
				Hint = NSLOCTEXT("JTS", "EatRawCorpseHint", "[G] 生吃");
			}
		}
	}

	if (EquipmentHintText != nullptr)
	{
		EquipmentHintText->SetText(Hint);
		EquipmentHintText->SetVisibility(Hint.IsEmpty()
			? ESlateVisibility::Collapsed
			: ESlateVisibility::SelfHitTestInvisible);
	}
}

void UJTSPrototypeHUDWidget::RefreshInteractionPrompt()
{
	FText PromptText;
	AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
	auto* InteractionComponent = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UInteractionComponent>() : nullptr;
	AActor* PromptTarget = nullptr;
	const AJTSPlanetEcologyHabitat* WorkHabitat = nullptr;
	FText TargetName;
	const AJTSWorldPickupActor* PromptPickup = nullptr;
	FVector PromptAnchor = FVector::ZeroVector;
	bool bHasPromptAnchor = false;
	bool bUseCenteredPrompt = false;
	bool bUseCompactPrompt = false;
	const AJTSPlayerController* const OwningController = Cast<AJTSPlayerController>(GetOwningPlayer());
	if (!bGameMenuOpen && (!IsValid(OwningController) || !OwningController->IsSpaceShopOpen()))
	{
		AJTSSpacecraftActor* const DrivenSpacecraft = Cast<AJTSSpacecraftActor>(
			GetOwningPlayer() != nullptr ? GetOwningPlayer()->GetPawn() : nullptr);
		if (IsValid(DrivenSpacecraft) && DrivenSpacecraft->IsLanded())
		{
			TargetName = FText::FromString(TEXT("SPACECRAFT LANDED"));
			PromptText = FText::FromString(TEXT("[R] DISEMBARK"));
			bUseCenteredPrompt = true;
		}
		else if (PlayerCharacter)
		{
			const auto* Movement = Cast<UJTSCharacterMovementComponent>(PlayerCharacter->GetCharacterMovement());
			if (AJTSSpacecraftActor* const BoardedSpacecraft = PlayerCharacter->GetBoardedSpacecraft();
				IsValid(BoardedSpacecraft) && BoardedSpacecraft->CanDisembarkPlayer(PlayerCharacter))
			{
				TargetName = FText::FromString(TEXT("SPACECRAFT LANDED"));
				PromptText = FText::FromString(TEXT("[R] DISEMBARK"));
				bUseCenteredPrompt = true;
			}
			else if (Movement && Movement->CanReleasePoolLadder())
			{
				TargetName = NSLOCTEXT("MarsB3", "PoolLadderControls", "[W/↑] 上爬 · [E] 松手");
				bUseCenteredPrompt = true;
				bUseCompactPrompt = true;
			}
			else if (!PlayerCharacter->IsBoarded() && !PlayerCharacter->IsCommunicatorFocusedInFirstPerson())
			{
				{
					if (InteractionComponent != nullptr)
					{
						if (AActor* const Target = InteractionComponent->GetCurrentInteractable())
						{
							PromptText = InteractionComponent->GetCurrentInteractionPrompt();
							if (const AJTSWorldPickupActor* const Pickup = Cast<AJTSWorldPickupActor>(Target))
							{
								TargetName = Pickup->GetItemDisplayName();
								PromptPickup = Pickup;
								const EJTSItemId ItemId = Pickup->GetItemInstance().ItemId;
								bUseCompactPrompt = ItemId == EJTSItemId::Rock || ItemId == EJTSItemId::Ore;
								PromptAnchor = Pickup->GetInteractionAnchorWorldLocation();
								bHasPromptAnchor = true;
							}
							else if (Target->Implements<UJTSMeleeTarget>())
							{
								TargetName=IJTSMeleeTarget::Execute_GetMeleeTargetDisplayName(Target);
								PromptAnchor=IJTSMeleeTarget::Execute_GetMeleeTargetAnchorWorldLocation(Target); bHasPromptAnchor=true;
							}
							else if (const AJTSExpeditionKeyPickup* const KeyPickup = Cast<AJTSExpeditionKeyPickup>(Target))
							{
								TargetName = KeyPickup->DisplayName;
								PromptAnchor = KeyPickup->GetInteractionAnchorWorldLocation();
								bHasPromptAnchor = true;
							}
							else if (const AJTSResourcePickupActor* const ResourcePickup = Cast<AJTSResourcePickupActor>(Target))
							{
								TargetName = ResourcePickup->GetInteractionDisplayName();
								PromptAnchor = ResourcePickup->GetInteractionAnchorWorldLocation();
								bHasPromptAnchor = true;
							}
							else if (const AJTSMoonResourceActor* const Resource = Cast<AJTSMoonResourceActor>(Target))
							{
								TargetName = Resource->GetInteractionDisplayName();
								bUseCompactPrompt = true;
								PromptAnchor = Resource->GetInteractionAnchorWorldLocation();
								bHasPromptAnchor = true;
							}
							else if (const AJTSPlanetSurfaceAttachment* const Attachment = Cast<AJTSPlanetSurfaceAttachment>(Target))
							{
								TargetName = Attachment->GetInteractionDisplayName();
								PromptAnchor = Attachment->GetInteractionAnchorWorldLocation();
								bUseCompactPrompt = true;
								bHasPromptAnchor = !TargetName.IsEmpty();
							}
							else if (const AJTSPlanetEcologyHabitat* const Habitat = Cast<AJTSPlanetEcologyHabitat>(Target))
							{
								TargetName = FText::FromString(TEXT("巢穴洞口"));
								PromptAnchor = Habitat->GetInteractionAnchorWorldLocation();
								bUseCompactPrompt = true;
								bHasPromptAnchor = true;
							}
							else if (const AJTSShipDockActor* const Dock = Cast<AJTSShipDockActor>(Target))
							{
								TargetName = Dock->DisplayName;
								PromptAnchor = Dock->GetScreenWorldLocation() + Dock->GetActorUpVector() * 48;
								JTSSurfacePlacementBounds::GetVisualTopCenter(Dock->Screen, Dock->GetActorUpVector(), 18.f, PromptAnchor);
								bUseCompactPrompt = true;
								bHasPromptAnchor = true;
							}
							else if (const AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(Target))
							{
								TargetName = FText::FromString(TEXT("SPACECRAFT"));
								PromptAnchor = Spacecraft->GetNavigationMarkerWorldLocation();
								bHasPromptAnchor = true;
							}
							else if (!PromptText.IsEmpty())
							{
								TargetName = IInteractable::Execute_GetInteractionLabel(Target);
								const auto* Terminal = Cast<AJTSControlTerminal>(Target);
								const auto* Door = Cast<AJTSAutomaticAccessDoor>(Target);
								if ((Door && Door->bPlayerTogglesDoor) || (Terminal && Terminal->bContactlessActivation &&
									!Terminal->CanExecuteInteraction_Implementation(PlayerCharacter)))
								{
									TargetName = PromptText;
									PromptText = FText::GetEmpty();
								}
								const auto* Turner = Cast<AJTSWindrowTurner>(Target);
								const auto* Station = Cast<AJTSMineStation>(Target);
                                if (Station && (Station->IsTable() || Station->Action==EJTSMineAction::Spread))
                                    PromptAnchor = Station->InteractionPoint(PlayerCharacter) + Station->GetActorUpVector()*30;
                                else PromptAnchor = Turner ? Turner->GetHandleAnchor(PlayerCharacter) : IInteractable::Execute_GetInteractionPromptAnchor(Target);
								if (Target->IsA<AJTSPoolLadder>() || Target->IsA<AJTSB3HeatingValve>()) PromptTarget = Target;
								bUseCompactPrompt = true;
								bHasPromptAnchor = !TargetName.IsEmpty();
							}
						}
					}

					// The ship's pawn-only boarding trigger is authoritative for nearby-ship state. It is
					// intentionally independent from generic object-overlap discovery, but must still pass
					// the shared camera-cone and Visibility policy before receiving a prompt.
					if (!bHasPromptAnchor && InteractionComponent != nullptr)
					{
						if (AJTSSpacecraftActor* const NearbySpacecraft = PlayerCharacter->GetNearbySpacecraft();
							IsValid(NearbySpacecraft) && InteractionComponent->IsInteractableInView(NearbySpacecraft))
						{
							PromptText = IInteractable::Execute_GetInteractionPrompt(NearbySpacecraft, PlayerCharacter);
							TargetName = FText::FromString(TEXT("SPACECRAFT"));
							PromptAnchor = NearbySpacecraft->GetNavigationMarkerWorldLocation();
							bHasPromptAnchor = !PromptText.IsEmpty();
						}
					}
				}
				if (!bHasPromptAnchor)
				{
					// E feedback must identify the exact selected interaction target. Show melee context only without one.
					if (const UJTSMeleeComponent* const MeleeComponent = PlayerCharacter->FindComponentByClass<UJTSMeleeComponent>())
					{
						// Directed mining also reports contacts without melee prompt data.
						if (AActor* const MeleeTarget = MeleeComponent->GetCurrentMeleeTarget();
							IsValid(MeleeTarget) && MeleeTarget->Implements<UJTSMeleeTarget>())
						{
							PromptText = IJTSMeleeTarget::Execute_GetMeleeTargetPrompt(MeleeTarget, PlayerCharacter);
							TargetName = IJTSMeleeTarget::Execute_GetMeleeTargetDisplayName(MeleeTarget);
							PromptAnchor = IJTSMeleeTarget::Execute_GetMeleeTargetAnchorWorldLocation(MeleeTarget);
							WorkHabitat = Cast<AJTSPlanetEcologyHabitat>(MeleeTarget);
							if (WorkHabitat && !WorkHabitat->bCanBlockEntrance) WorkHabitat = nullptr;
							bUseCompactPrompt = WorkHabitat || MeleeTarget->IsA<AJTSMoonResourceActor>();
							bHasPromptAnchor = !TargetName.IsEmpty() && (bUseCompactPrompt || !PromptText.IsEmpty());
						}
					}
				}
			}
		}
	}

	const double Now = GetWorld()->GetTimeSeconds();
	float RevealAge = RevealTime;
	if (PromptPickup)
	{
		const FJTSItemInstance Item = PromptPickup->GetItemInstance();
		const bool bUnknown = !UJTSDiscoveryComponent::IsKnown(this, Item);
		RevealAge = GetDiscoveryRevealAge(Item);
		if (PreviousPromptPickup.Get() != PromptPickup) PromptRevealStartedAt = -1.;
		else if (bPreviousPromptUnknown && !bUnknown && RevealAge >= RevealTime) PromptRevealStartedAt = Now;
		if (!bUnknown && PromptRevealStartedAt >= 0.)
		{
			RevealAge = FMath::Min(RevealAge, float(Now - PromptRevealStartedAt));
		}
		bPreviousPromptUnknown = bUnknown;
	}
	PreviousPromptPickup = PromptPickup;
	const FDiscoveryRevealStyle Reveal(RevealAge);
	if (Reveal.bHideName) TargetName = FText::FromString(TEXT("???"));
	const int32 PickupCount = PromptPickup ? PromptPickup->GetDisplayStackCount() : 0;
	if (PickupCount > 0)
		TargetName = FText::Format(NSLOCTEXT("JTS", "GroundPickupStack", "{0} ×{1}"), TargetName, PickupCount);
	const bool bWorkEnabled = WorkHabitat && WorkHabitat->IsSpeciesAnalyzed();
	FVector2D PromptScreenPosition = FVector2D::ZeroVector;
	const bool bProjected = !PromptTarget && bHasPromptAnchor && ProjectWorldToViewportWidget(PromptAnchor, PromptScreenPosition);
	// A focused stack keeps its quantity prompt while the world anchor cannot be projected.
	bUseCenteredPrompt |= PromptTarget != nullptr || (PickupCount > 0 && !bProjected);
	const bool bShowPrompt = !TargetName.IsEmpty() && (bUseCenteredPrompt || bProjected);
	if (InteractionComponent)
		InteractionComponent->SetDisplayedPromptTarget(bShowPrompt && InteractionPromptText && IsVisible() ? PromptTarget : nullptr);
	if (EntranceProgressWidget)
	{
		const float Durability = WorkHabitat ? WorkHabitat->Blockade->GetDurabilityFraction() : 0;
		EntranceProgressWidget->SetPercent(Durability);
		EntranceProgressWidget->SetVisibility(bShowPrompt && bWorkEnabled ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
		if (EntranceProgressSlot)
		{
			EntranceProgressSlot->SetAnchors(bUseCenteredPrompt ? FAnchors(0.5f,0.5f) : FAnchors(0,0));
			EntranceProgressSlot->SetPosition(bUseCenteredPrompt ? FVector2D(0,32) : PromptScreenPosition + FVector2D(0,-66));
		}
	}
	if (InteractionPromptText != nullptr)
	{
		const FLinearColor PromptColor = WorkHabitat
			? (bWorkEnabled ? FLinearColor(1.0f,0.78f,0.32f) : FLinearColor(0.48f,0.50f,0.54f))
			: FLinearColor(0.90f,0.96f,1.0f);
		InteractionPromptText->SetColorAndOpacity(FSlateColor(FMath::Lerp(PromptColor, RevealColor, Reveal.Glow)));
		InteractionPromptText->SetRenderScale(FVector2D(Reveal.Scale));
		InteractionPromptText->SetRenderTransformPivot(FVector2D(.5, 1.));
		InteractionPromptText->SetShadowOffset(FVector2D(2. - Reveal.Glow, 2. - Reveal.Glow));
		InteractionPromptText->SetShadowColorAndOpacity(FMath::Lerp(
			FLinearColor(0.f, 0.f, 0.f, .85f), FLinearColor(.10f, .83f, .66f, .93f), Reveal.Glow));
		InteractionPromptText->SetAutoWrapText(!bUseCompactPrompt);
		InteractionPromptText->SetText(bShowPrompt
			? (PromptText.IsEmpty() ? TargetName
				: FText::Format(FText::FromString(TEXT("{0}\n{1}")), TargetName, PromptText))
			: FText::GetEmpty());
		InteractionPromptText->SetVisibility(bShowPrompt ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed);
	}
	if (InteractionPromptSlot != nullptr)
	{
		InteractionPromptSlot->SetAutoSize(bUseCompactPrompt);
		if (bUseCenteredPrompt)
		{
			InteractionPromptSlot->SetAnchors(FAnchors(0.5f, 0.5f));
			InteractionPromptSlot->SetAlignment(FVector2D(0.5f, 0.5f));
			InteractionPromptSlot->SetPosition(FVector2D(0.0f, 76.0f));
			InteractionPromptSlot->SetSize(FVector2D(360.0f, 64.0f));
		}
		else
		{
			InteractionPromptSlot->SetAnchors(FAnchors(0.0f, 0.0f));
			InteractionPromptSlot->SetAlignment(FVector2D(0.5f, 1.0f));
			InteractionPromptSlot->SetSize(FVector2D(280.0f, 54.0f));
			if (bShowPrompt)
			{
				InteractionPromptSlot->SetPosition(PromptScreenPosition);
			}
		}
	}
}

void UJTSPrototypeHUDWidget::RefreshSpacecraftNavigation(AJTSSpacecraftActor* Spacecraft)
{
	const AJTSMoonSurfaceController* const SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(this);
	AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
	APlayerController* const PlayerController = GetOwningPlayer();
	const auto* Gravity = PlayerCharacter ? PlayerCharacter->FindComponentByClass<UJTSPlanetGravityComponent>() : nullptr;
	const auto* Planet = Gravity ? Gravity->GetPlanetAnchor() : nullptr;
	if (!Planet && IsValid(SurfaceController)) Planet = SurfaceController->GetOwningPlanet();
	if (!IsValid(PlayerController) || !IsValid(PlayerCharacter) || !PlayerCharacter->HasCommunicatorInHand()
		|| !IsValid(Spacecraft) || !IsValid(Planet) || GetWorld()->IsPaused()
		|| (Spacecraft->GetLandedPlanet() && Spacecraft->GetLandedPlanet() != Planet))
	{
		SetSpacecraftNavigationVisibility(false, false);
		return;
	}

	const FVector PlayerLocation = PlayerCharacter->GetActorLocation();
	const FVector ShipLocation = Spacecraft->GetActorLocation();
	const float SurfaceDistance = Planet->ApproximateSurfaceArcDistance(PlayerLocation, ShipLocation);
	const auto* MoonSettings = IsValid(SurfaceController) && SurfaceController->GetOwningPlanet() == Planet
		? SurfaceController->GetMoonSettings() : nullptr;
	const FVector NavigationAnchor = Spacecraft->GetNavigationMarkerWorldLocation();
	const int32 DistanceMeters = FMath::Max(0, FMath::RoundToInt(SurfaceDistance / 100.0f));

	const FVector2D ViewportSize = GetViewportWidgetLocalSize();
	if (ViewportSize.X <= 1.0f || ViewportSize.Y <= 1.0f)
	{
		SetSpacecraftNavigationVisibility(false, false);
		return;
	}

	FVector CameraLocation;
	FRotator CameraRotation;
	PlayerController->GetPlayerViewPoint(CameraLocation, CameraRotation);
	const FRotationMatrix CameraMatrix(CameraRotation);
	const FVector ToNavigationAnchor = NavigationAnchor - CameraLocation;
	const float ForwardDot = FVector::DotProduct(ToNavigationAnchor.GetSafeNormal(), CameraMatrix.GetUnitAxis(EAxis::X));
	FVector2D ProjectedLocation;
	const bool bProjected = ProjectWorldToViewportWidget(NavigationAnchor, ProjectedLocation);
	const float BaseSafeInset = MoonSettings ? MoonSettings->GetSpacecraftMarkerScreenSafeMargin() : 32.f;
	// Reserve the right column and the hull strip for both projected and off-screen labels.
	const double RightLimit = ViewportSize.X - NavigationInset - (RoomRadar->IsVisible() ? 322. : 292.);
	const float HysteresisInset = bSpacecraftWasOnScreen ? -12.0f : 12.0f;
	const float SafeInset = FMath::Max(16.0f, BaseSafeInset + HysteresisInset);
	const bool bOnScreen = bProjected
		&& ForwardDot > 0.0f
		&& ProjectedLocation.X >= SafeInset
		&& ProjectedLocation.X <= RightLimit - 75.
		&& ProjectedLocation.Y >= 100.
		&& (ProjectedLocation.Y >= 204. || FMath::Abs(ProjectedLocation.X - ViewportSize.X * .5) > 230.)
		&& (ProjectedLocation.X >= 390. || ProjectedLocation.Y >= 420.)
		&& ProjectedLocation.Y <= ViewportSize.Y - 250.;
	if (bOnScreen)
	{
		if (SpacecraftWorldMarkerSlot != nullptr)
		{
			SpacecraftWorldMarkerSlot->SetPosition(ProjectedLocation);
		}
		if (SpacecraftWorldMarkerText != nullptr)
		{
			SpacecraftWorldMarkerText->SetText(FText::FromString(TEXT("SHIP")));
		}
		if (SpacecraftWorldMarkerDistanceText != nullptr)
		{
			SpacecraftWorldMarkerDistanceText->SetText(FText::FromString(FString::Printf(TEXT("%dm"), DistanceMeters)));
		}
		bSpacecraftWasOnScreen = true;
		SetSpacecraftNavigationVisibility(true, false);
		return;
	}

	const FVector2D ViewportCenter = ViewportSize * 0.5f;
	const FVector SafeNavigationDirection = (NavigationAnchor - PlayerLocation).GetSafeNormal();
	FVector2D EdgeDirection(
		FVector::DotProduct(SafeNavigationDirection, CameraMatrix.GetUnitAxis(EAxis::Y)),
		-FVector::DotProduct(SafeNavigationDirection, CameraMatrix.GetUnitAxis(EAxis::Z)));
	const float NavigationForwardDot = FVector::DotProduct(SafeNavigationDirection, CameraMatrix.GetUnitAxis(EAxis::X));
	if (NavigationForwardDot <= 0.0f)
	{
		EdgeDirection.Y += FMath::Max(0.35f, -NavigationForwardDot);
	}
	if (EdgeDirection.IsNearlyZero())
	{
		EdgeDirection = FVector2D(0.0f, 1.0f);
	}
	EdgeDirection.Normalize();

	const float SafeMargin = BaseSafeInset;
	const FVector2D AvailableHalfExtent(
		FMath::Max(1.0f, ViewportCenter.X - SafeMargin - 58.0f),
		FMath::Max(1.0f, ViewportCenter.Y - SafeMargin - 181.0f));
	const float EdgeScale = 1.0f / FMath::Max(
		FMath::Abs(EdgeDirection.X) / AvailableHalfExtent.X,
		FMath::Abs(EdgeDirection.Y) / AvailableHalfExtent.Y);
	FVector2D EdgePosition = ViewportCenter + EdgeDirection * EdgeScale;
	EdgePosition.X = FMath::Min(EdgePosition.X, RightLimit - 58.);
	// The communicator hint sits above the quickbar at the bottom center.
	if (FMath::Abs(EdgePosition.X - ViewportCenter.X) < 280.)
		EdgePosition.Y = FMath::Min(EdgePosition.Y, ViewportSize.Y - 300.);
	if (EdgePosition.X < 370.) EdgePosition.Y = FMath::Max(EdgePosition.Y, 360.);
	if (SpacecraftEdgeIndicatorSlot != nullptr)
	{
		SpacecraftEdgeIndicatorSlot->SetPosition(EdgePosition);
	}
	if (SpacecraftEdgeArrowText != nullptr)
	{
		SpacecraftEdgeArrowText->SetRenderTransformAngle(
			FMath::RadiansToDegrees(FMath::Atan2(EdgeDirection.Y, EdgeDirection.X)) + 90.0f);
	}
	if (SpacecraftEdgeDistanceText != nullptr)
	{
		SpacecraftEdgeDistanceText->SetText(FText::FromString(FString::Printf(TEXT("SHIP\n%dm"), DistanceMeters)));
	}
	bSpacecraftWasOnScreen = false;
	SetSpacecraftNavigationVisibility(false, true);
}

void UJTSPrototypeHUDWidget::SetSpacecraftNavigationVisibility(bool bShowWorldMarker, bool bShowEdgeIndicator)
{
	if (!bShowWorldMarker && !bShowEdgeIndicator)
	{
		bSpacecraftWasOnScreen = false;
	}
	if (SpacecraftWorldMarker != nullptr)
	{
		SpacecraftWorldMarker->SetVisibility(bShowWorldMarker
			? ESlateVisibility::SelfHitTestInvisible
			: ESlateVisibility::Collapsed);
	}
	if (SpacecraftEdgeIndicator != nullptr)
	{
		SpacecraftEdgeIndicator->SetVisibility(bShowEdgeIndicator
			? ESlateVisibility::SelfHitTestInvisible
			: ESlateVisibility::Collapsed);
	}
}

void UJTSPrototypeHUDWidget::RefreshBoardingProgress()
{
	AJTSCharacter* const PlayerCharacter = FindPlayerCharacter();
	const AJTSSpaceWorldManager* const SpaceWorldManager = AJTSSpaceWorldManager::FindSpaceWorldManager(this);
	const bool bSpaceWorldSurfaceActive = IsValid(SpaceWorldManager) && SpaceWorldManager->IsSurfaceGameplayReady();
	const bool bEarthCollectionActive = BoundGameState.IsValid() && BoundGameState->IsEarthCollectionActive();
	const bool bShowProgress = (bEarthCollectionActive || bSpaceWorldSurfaceActive)
		&& PlayerCharacter != nullptr
		&& PlayerCharacter->IsBoardingHoldActive();
	if (!bShowProgress)
	{
		SetBoardingProgressVisible(false);
		return;
	}

	SetBoardingProgressVisible(true);
	const float Progress = PlayerCharacter->GetBoardingHoldProgress();
	if (BoardingProgressWidget != nullptr)
	{
		BoardingProgressWidget->SetProgress(Progress);
	}
	if (BoardingRemainingText != nullptr)
	{
		BoardingRemainingText->SetText(FText::FromString(FString::Printf(TEXT("%.1f"), PlayerCharacter->GetBoardingHoldRemainingTime())));
	}
	if (BoardingLabelText != nullptr)
	{
		BoardingLabelText->SetText(FText::FromString(TEXT("BOARDING")));
	}
}

void UJTSPrototypeHUDWidget::RefreshResultView(EJTSGameplayPhase NewGameplayPhase)
{
	const bool bSuccess = NewGameplayPhase == EJTSGameplayPhase::MoonArrivalSuccess;
	EJTSFailureReason FailureReason = EJTSFailureReason::None;
	if (const AJTSGameState* const GameState = BoundGameState.Get())
	{
		FailureReason = GameState->GetFailureReason();
	}

	FString Subtitle = TEXT("EARTH CAUGHT THE SHIP!");
	FString Detail = TEXT("NOT ENOUGH FUEL TO REACH THE MOON");
	if (FailureReason == EJTSFailureReason::NoTimelyBoarding)
	{
		Subtitle = TEXT("YOU MISSED THE LAUNCH WINDOW");
		Detail = TEXT("YOU DID NOT BOARD THE SHIP IN TIME");
	}
	else if (FailureReason == EJTSFailureReason::NoSpacecraft)
	{
		Subtitle = TEXT("NO SHIP WAS READY");
		Detail = TEXT("THE SPACECRAFT COULD NOT BE FOUND");
	}
	else if (FailureReason == EJTSFailureReason::InvalidGameInstance)
	{
		Subtitle = TEXT("MISSION STATE ERROR");
		Detail = TEXT("THE EXPEDITION SUPPLIES COULD NOT BE SAVED");
	}

	if (ResultBackground != nullptr)
	{
		ResultBackground->SetBrushColor(bSuccess
			? FLinearColor(0.01f, 0.025f, 0.10f, 0.97f)
			: FLinearColor(0.28f, 0.015f, 0.02f, 0.97f));
	}
	if (ResultTitleText != nullptr)
	{
		ResultTitleText->SetText(FText::FromString(bSuccess ? TEXT("SUCCESS!") : TEXT("OH NO!")));
		ResultTitleText->SetColorAndOpacity(FSlateColor(bSuccess ? FLinearColor(0.70f, 0.92f, 1.0f, 1.0f) : FLinearColor(1.0f, 0.92f, 0.78f, 1.0f)));
	}
	if (ResultSubtitleText != nullptr)
	{
		ResultSubtitleText->SetText(FText::FromString(bSuccess ? TEXT("COURSE SET FOR THE MOON") : *Subtitle));
	}
	if (ResultDetailText != nullptr)
	{
		ResultDetailText->SetText(FText::FromString(bSuccess ? TEXT("ARRIVING...") : *Detail));
		ResultDetailText->SetColorAndOpacity(FSlateColor(bSuccess ? FLinearColor(0.75f, 0.85f, 1.0f, 1.0f) : FLinearColor(1.0f, 0.75f, 0.70f, 1.0f)));
	}

	const ESlateVisibility ResultButtonVisibility = bSuccess ? ESlateVisibility::Collapsed : ESlateVisibility::Visible;
	if (RestartButton != nullptr)
	{
		RestartButton->SetIsEnabled(!bSuccess);
		RestartButton->SetVisibility(ResultButtonVisibility);
	}
	if (QuitButton != nullptr)
	{
		QuitButton->SetIsEnabled(!bSuccess);
		QuitButton->SetVisibility(ResultButtonVisibility);
	}
}

void UJTSPrototypeHUDWidget::RefreshAvatarSelection()
{
	EJTSAvatarColor SelectedColor = EJTSAvatarColor::Blue;
	FLinearColor PreviewColor = FLinearColor(0.10f, 0.45f, 1.0f, 1.0f);
	if (const AJTSPlayerState* const PlayerState = GetOwningPlayer() != nullptr ? GetOwningPlayer()->GetPlayerState<AJTSPlayerState>() : nullptr)
	{
		SelectedColor = PlayerState->GetAvatarColor();
		PreviewColor = PlayerState->GetAvatarLinearColor();
	}
	else if (const UJTSGameInstance* const GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance<UJTSGameInstance>() : nullptr)
	{
		SelectedColor = GameInstance->GetSelectedAvatarColor();
		PreviewColor = GameInstance->GetSelectedAvatarLinearColor();
	}
	if (SettingsPreviewBlock != nullptr)
	{
		SettingsPreviewBlock->SetBrushColor(PreviewColor);
	}

	const FLinearColor SelectedButtonColor(0.92f, 0.96f, 1.0f, 1.0f);
	const FLinearColor UnselectedButtonColor(0.08f, 0.12f, 0.18f, 1.0f);
	if (BlueAvatarButton != nullptr)
	{
		BlueAvatarButton->SetBackgroundColor(SelectedColor == EJTSAvatarColor::Blue ? SelectedButtonColor : UnselectedButtonColor);
	}
	if (OrangeAvatarButton != nullptr)
	{
		OrangeAvatarButton->SetBackgroundColor(SelectedColor == EJTSAvatarColor::Orange ? SelectedButtonColor : UnselectedButtonColor);
	}
	if (GreenAvatarButton != nullptr)
	{
		GreenAvatarButton->SetBackgroundColor(SelectedColor == EJTSAvatarColor::Green ? SelectedButtonColor : UnselectedButtonColor);
	}
	if (PurpleAvatarButton != nullptr)
	{
		PurpleAvatarButton->SetBackgroundColor(SelectedColor == EJTSAvatarColor::Purple ? SelectedButtonColor : UnselectedButtonColor);
	}
}

void UJTSPrototypeHUDWidget::ApplyLayerVisibility(UWidget* Layer, bool bVisible)
{
	if (Layer != nullptr)
	{
		Layer->SetVisibility(bVisible
			? (Layer == GameplayLayer ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Visible)
			: ESlateVisibility::Collapsed);
	}
}

void UJTSPrototypeHUDWidget::SetBoardingProgressVisible(bool bVisible)
{
	const ESlateVisibility BoardingVisibility = bVisible ? ESlateVisibility::SelfHitTestInvisible : ESlateVisibility::Collapsed;
	if (BoardingProgressWidget != nullptr)
	{
		BoardingProgressWidget->SetVisibility(BoardingVisibility);
		if (!bVisible)
		{
			BoardingProgressWidget->SetProgress(0.0f);
		}
	}
	if (BoardingRemainingText != nullptr)
	{
		BoardingRemainingText->SetVisibility(BoardingVisibility);
		if (!bVisible)
		{
			BoardingRemainingText->SetText(FText::FromString(TEXT("0.0")));
		}
	}
	if (BoardingLabelText != nullptr)
	{
		BoardingLabelText->SetVisibility(BoardingVisibility);
	}
}

void UJTSPrototypeHUDWidget::HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase)
{
	RefreshPhaseView(NewGameplayPhase);
}

void UJTSPrototypeHUDWidget::HandleStartMissionClicked()
{
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->StartGame();
	}
}

void UJTSPrototypeHUDWidget::HandleSettingsClicked()
{
	if (CachedGameplayPhase != EJTSGameplayPhase::WaitingToStart)
	{
		return;
	}

	bSettingsVisible = true;
	ApplyLayerVisibility(StartMenuLayer, false);
	ApplyLayerVisibility(SettingsLayer, true);
	RefreshAvatarSelection();
}

void UJTSPrototypeHUDWidget::HandleBackSettingsClicked()
{
	bSettingsVisible = false;
	ApplyLayerVisibility(SettingsLayer, false);
	ApplyLayerVisibility(StartMenuLayer, CachedGameplayPhase == EJTSGameplayPhase::WaitingToStart);
}

void UJTSPrototypeHUDWidget::HandleBlueAvatarClicked()
{
	if (UJTSGameInstance* const GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance<UJTSGameInstance>() : nullptr)
	{
		GameInstance->SetSelectedAvatarColor(EJTSAvatarColor::Blue);
	}
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->RequestAvatarColor(EJTSAvatarColor::Blue);
	}
	RefreshAvatarSelection();
	RefreshGameplayHud();
}

void UJTSPrototypeHUDWidget::HandleOrangeAvatarClicked()
{
	if (UJTSGameInstance* const GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance<UJTSGameInstance>() : nullptr)
	{
		GameInstance->SetSelectedAvatarColor(EJTSAvatarColor::Orange);
	}
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->RequestAvatarColor(EJTSAvatarColor::Orange);
	}
	RefreshAvatarSelection();
	RefreshGameplayHud();
}

void UJTSPrototypeHUDWidget::HandleGreenAvatarClicked()
{
	if (UJTSGameInstance* const GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance<UJTSGameInstance>() : nullptr)
	{
		GameInstance->SetSelectedAvatarColor(EJTSAvatarColor::Green);
	}
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->RequestAvatarColor(EJTSAvatarColor::Green);
	}
	RefreshAvatarSelection();
	RefreshGameplayHud();
}

void UJTSPrototypeHUDWidget::HandlePurpleAvatarClicked()
{
	if (UJTSGameInstance* const GameInstance = GetWorld() != nullptr ? GetWorld()->GetGameInstance<UJTSGameInstance>() : nullptr)
	{
		GameInstance->SetSelectedAvatarColor(EJTSAvatarColor::Purple);
	}
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->RequestAvatarColor(EJTSAvatarColor::Purple);
	}
	RefreshAvatarSelection();
	RefreshGameplayHud();
}

void UJTSPrototypeHUDWidget::HandleRestartClicked()
{
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->RestartCurrentLevel();
	}
}

void UJTSPrototypeHUDWidget::HandleQuitClicked()
{
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->QuitGame();
	}
}

void UJTSPrototypeHUDWidget::HandleResumeGameClicked()
{
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->CloseGameMenu();
	}
}

void UJTSPrototypeHUDWidget::HandleGameMenuSessionDetailsClicked()
{
	if (GameMenuInfoText == nullptr)
	{
		return;
	}

	const UJTSOnlineSessionSubsystem* const Online = GetGameInstance() != nullptr
		? GetGameInstance()->GetSubsystem<UJTSOnlineSessionSubsystem>()
		: nullptr;
	const AJTSGameState* const GameState = GetWorld() != nullptr ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
	const int32 PlayerCount = GameState != nullptr ? GameState->PlayerArray.Num() : 0;
	GameMenuInfoText->SetText(FText::FromString(FString::Printf(
		TEXT("Join Code: %s\\nPlayers: %d/%d\\n%s"),
		Online != nullptr ? *Online->GetCurrentJoinCode() : TEXT("Unavailable"),
		PlayerCount,
		Online != nullptr ? Online->GetCurrentMaximumPlayers() : 4,
		Online != nullptr && Online->IsCurrentSessionPasswordProtected() ? TEXT("Password protected") : TEXT("No password"))));
	ApplyLayerVisibility(GameMenuInfoText, true);
}

void UJTSPrototypeHUDWidget::HandleGameMenuSettingsClicked()
{
	if (GameMenuInfoText == nullptr)
	{
		return;
	}

	UJTSVoiceSubsystem* const Voice = GetGameInstance() != nullptr
		? GetGameInstance()->GetSubsystem<UJTSVoiceSubsystem>()
		: nullptr;
	if (Voice != nullptr)
	{
		Voice->InitializeVoice();
	}
	GameMenuInfoText->SetText(FText::FromString(Voice != nullptr && Voice->IsVoiceAvailable()
		? TEXT("Voice is available. Device selection and input/output levels are available from Front End Settings.")
		: TEXT("Voice is unavailable or connecting. Device selection is available from Front End Settings.")));
	ApplyLayerVisibility(GameMenuInfoText, true);
}

void UJTSPrototypeHUDWidget::HandleReturnToMainMenuClicked()
{
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->ReturnToMainMenu();
	}
}

void UJTSPrototypeHUDWidget::HandleGameMenuQuitClicked()
{
	if (AJTSPlayerController* const PlayerController = Cast<AJTSPlayerController>(GetOwningPlayer()))
	{
		PlayerController->QuitGame();
	}
}

AJTSSpacecraftActor* UJTSPrototypeHUDWidget::FindSpacecraft() const
{
	if (auto* Craft = ResolveFlightSpacecraft()) return Craft;
	if (BoundGameState.IsValid() && IsValid(BoundGameState->GetActiveSpacecraft()))
		return BoundGameState->GetActiveSpacecraft();
	if (CachedSpacecraft.IsValid())
	{
		return CachedSpacecraft.Get();
	}

	UWorld* const World = GetWorld();
	if (World == nullptr)
	{
		return nullptr;
	}
	if (AJTSMoonSurfaceController* const SurfaceController = AJTSMoonSurfaceController::FindMoonSurfaceController(this))
	{
		if (AJTSSpacecraftActor* const MoonSpacecraft = SurfaceController->GetSpacecraft())
		{
			CachedSpacecraft = MoonSpacecraft;
			return MoonSpacecraft;
		}
		return nullptr;
	}

	if (World->PersistentLevel != nullptr)
	{
		for (AActor* const Actor : World->PersistentLevel->Actors)
		{
			if (AJTSSpacecraftActor* const Spacecraft = Cast<AJTSSpacecraftActor>(Actor); IsValid(Spacecraft))
			{
				CachedSpacecraft = Spacecraft;
				return CachedSpacecraft.Get();
			}
		}
	}

	return nullptr;
}

AJTSCharacter* UJTSPrototypeHUDWidget::FindPlayerCharacter() const
{
	APlayerController* const PlayerController = GetOwningPlayer();
	return PlayerController != nullptr ? Cast<AJTSCharacter>(PlayerController->GetPawn()) : nullptr;
}

FString UJTSPrototypeHUDWidget::ResourceTypeToString(EJTSResourceType ResourceType)
{
	switch (ResourceType)
	{
	case EJTSResourceType::Fuel:
		return TEXT("燃料");

	case EJTSResourceType::Water:
		return TEXT("水");

	case EJTSResourceType::Food:
		return TEXT("食物");

	case EJTSResourceType::Rock:
		return TEXT("石头");

	case EJTSResourceType::Ore:
		return TEXT("矿物");
	case EJTSResourceType::Crystal:
		return TEXT("矿物");

	case EJTSResourceType::Organic:
		return TEXT("有机质");
	case EJTSResourceType::InorganicCarbon:
		return TEXT("无机碳");
	case EJTSResourceType::ManufacturedPart:
		return TEXT("人造构件");
	case EJTSResourceType::HighGradeAlloy:
		return TEXT("高品位合金");

	case EJTSResourceType::MoonAntCorpse:
		return TEXT("生物尸体");

	default:
		return TEXT("未知资源");
	}
}

FString UJTSPrototypeHUDWidget::FormatRemainingTime(float RemainingSeconds)
{
	const int32 RemainingCentiseconds = FMath::Max(0, FMath::CeilToInt(FMath::Max(0.0f, RemainingSeconds) * 100.0f));
	const int32 WholeSeconds = RemainingCentiseconds / 100;
	const int32 Centiseconds = RemainingCentiseconds % 100;
	return FString::Printf(TEXT("%02d.%02d"), WholeSeconds, Centiseconds);
}
