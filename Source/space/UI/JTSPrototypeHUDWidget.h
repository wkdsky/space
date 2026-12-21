// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Items/JTSResourceTypes.h"
#include "space/UI/JTSBDeckMap.h"
#include "JTSPrototypeHUDWidget.generated.h"

class AJTSCharacter;
class AJTSSpacecraftActor;
class AJTSWorldPickupActor;
class UJTSDiscoveryComponent;
class UJTSHealthComponent;
class UJTSStaminaComponent;
class UBorder;
class UNativeWidgetHost;
class AJTSInteriorZone;
class SJTSHallRadar;
class UButton;
class UCanvasPanel;
class UCanvasPanelSlot;
class UHorizontalBox;
class UJTSCircularProgressWidget;
class UJTSCruiseNavigationWidget;
class UProgressBar;
class UTextBlock;
class UWidget;
class SWidget;
struct FGeometry;

/** Native C++ presentation for the Earth Base prototype and its menus. */
UCLASS()
class SPACE_API UJTSPrototypeHUDWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Opens the Moon-only workshop for the supplied local player when they are inside the ship range. */
	bool OpenMoonShop(AJTSCharacter* Player);
	void CloseMoonShop();
	bool IsMoonShopOpen() const;

	/** Controller-owned pause menu state. The widget only presents the menu and its actions. */
	void OpenGameMenu();
	void CloseGameMenu();
	bool IsGameMenuOpen() const;
	bool IsOverInventorySlot(const FVector2D& ScreenPosition) const;
	int32 GetStellarSlotAtScreenPosition(const FVector2D& ScreenPosition) const;
	int32 GetInventorySlotAtScreenPosition(const FVector2D& ScreenPosition) const;
	void UpdateInventoryDragPreview(const FVector2D& ScreenPosition, const FString& Label, bool bVisible);
	void CancelInventoryDrag();

protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual FReply NativeOnPreviewKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnKeyUp(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual void NativeOnMouseCaptureLost(const FCaptureLostEvent& CaptureLostEvent) override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
    virtual int32 NativePaint(const FPaintArgs& Args,const FGeometry& G,const FSlateRect& C,FSlateWindowElementList& E,int32 Layer,const FWidgetStyle& S,bool bEnabled) const override;

private:
	UPROPERTY(Transient) TObjectPtr<class UJTSSpaceDebugWidget> SpaceDebugWidget;
	void BuildWidgetTree();
	void BindGameState();
	void BindPlayerHealth();
	void UnbindPlayerHealth();
	void BindPlayerStamina();
	void UnbindPlayerStamina();
	void BindSpacecraftResources();
	void UnbindSpacecraftResources();
	void RefreshPhaseView(EJTSGameplayPhase NewGameplayPhase);
	void RefreshGameplayHud();
	void RefreshFlightHud();
	void RefreshFlightNavigation(bool bSurface, float DeltaSeconds);
	AJTSSpacecraftActor* ResolveFlightSpacecraft() const;
	bool IsLocalFlightDriver(const AJTSSpacecraftActor* Spacecraft) const;
	void SetFlightNavigationVisible(bool bVisible);
	void RefreshPlayerHealth(float CurrentHealth, float MaxHealth);
	UFUNCTION() void HandlePlayerInventoryChanged(int32 UsedSlots, int32 Capacity);
	void RefreshPlayerVitalsRow();
	void HandlePlayerVitalsChanged(float Satiety, float Hydration);
	void RefreshPlayerStamina(float CurrentStamina, float MaxStamina);
	void UpdatePlayerStaminaBarPosition(AJTSCharacter* Character);
	void RefreshShipResourcesSidebar();
	void UpdateShipResourcePulses(float DeltaSeconds);
	void RefreshResultView(EJTSGameplayPhase NewGameplayPhase);
	void RefreshAvatarSelection();
	void RefreshBoardingProgress();
	void RefreshEarthCollectionDurationText();
	void RefreshFuelToMoonHud();
	void RefreshInventorySlots();
	void RefreshInteractionPrompt();
	void RefreshEquipmentHint();
	void UpdateDiscoveryReveals();
	float GetDiscoveryRevealAge(const FJTSItemInstance& Item) const;
	void RefreshSpacecraftNavigation(AJTSSpacecraftActor* Spacecraft);
	bool ProjectWorldToViewportWidget(const FVector& WorldLocation, FVector2D& OutWidgetPosition) const;
	FVector2D GetViewportWidgetLocalSize() const;
	void SetSpacecraftNavigationVisibility(bool bShowWorldMarker, bool bShowEdgeIndicator);
	void ApplyLayerVisibility(UWidget* Layer, bool bVisible);
	void SetBoardingProgressVisible(bool bVisible);

	UFUNCTION()
	void HandleGameplayPhaseChanged(EJTSGameplayPhase NewGameplayPhase);

	UFUNCTION()
	void HandlePlayerHealthChanged(float CurrentHealth, float MaxHealth);
	UFUNCTION()
	void HandlePlayerStaminaChanged(float CurrentStamina, float MaxStamina);

	UFUNCTION()
	void HandleShipResourcesChanged(int32 FuelCount, int32 WaterCount, int32 FoodCount);

	UFUNCTION()
	void HandleStartMissionClicked();

	UFUNCTION()
	void HandleSettingsClicked();

	UFUNCTION()
	void HandleBackSettingsClicked();

	UFUNCTION()
	void HandleBlueAvatarClicked();

	UFUNCTION()
	void HandleOrangeAvatarClicked();

	UFUNCTION()
	void HandleGreenAvatarClicked();

	UFUNCTION()
	void HandlePurpleAvatarClicked();

	UFUNCTION()
	void HandleRestartClicked();

	UFUNCTION()
	void HandleQuitClicked();

	UFUNCTION()
	void HandleResumeGameClicked();

	UFUNCTION()
	void HandleGameMenuSessionDetailsClicked();

	UFUNCTION()
	void HandleGameMenuSettingsClicked();

	UFUNCTION()
	void HandleReturnToMainMenuClicked();

	UFUNCTION()
	void HandleGameMenuQuitClicked();

	AJTSSpacecraftActor* FindSpacecraft() const;
	AJTSCharacter* FindPlayerCharacter() const;
	static FString ResourceTypeToString(EJTSResourceType ResourceType);
	static FString FormatRemainingTime(float RemainingSeconds);

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RootCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> StartMenuLayer;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> SettingsLayer;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> GameplayLayer;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> LaunchingLayer;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> ResultLayer;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> PauseMenuLayer;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> ResultBackground;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> TimeText;

	/** Compact SpaceWorld telemetry shown only while the spacecraft Pawn is possessed. */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightTelemetryText;

	/** Ship speed, centered on the top edge for the whole flight. */
	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightSpeedText;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Navigation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UJTSCruiseNavigationWidget> CruiseNavigationWidget;

	UPROPERTY(Transient, BlueprintReadOnly, Category = "Navigation", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<class UJTSCelestialMarkerWidget> CelestialMarkerWidget;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> FlightNavPanel;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> FlightNavFrame;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavModeText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavPrimaryText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavSecondaryText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavNeedleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavForwardText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavBodyText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FlightNavPlanetText;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> FlightNavRadarLayer;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> FlightNavContactMarkers;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UCanvasPanelSlot>> FlightNavContactSlots;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> FlightNavTapeFill;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> FlightNavTapeFillSlot;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> FlightControlsPanel;

	UPROPERTY(Transient)
	TObjectPtr<UHorizontalBox> FlightLandedExitRow;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> StartRulesText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> FuelToMoonPanel;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RightSidebarPanel;

	UPROPERTY(Transient)
	TObjectPtr<UNativeWidgetHost> RoomRadar;
	TWeakObjectPtr<AJTSInteriorZone> RadarRoom;
	TWeakObjectPtr<AJTSCharacter> RadarViewer;
	TSharedPtr<SJTSHallRadar> HallRadar;
	float RadarSampleDelay = 0.f;
	JTSBDeckMap::EView RadarView = JTSBDeckMap::EView::Outside;
	void RefreshRoomRadar(AJTSCharacter* Viewer, AJTSInteriorZone* Room, float DeltaSeconds);

	UPROPERTY(Transient)
	TObjectPtr<UBorder> ShipResourcesPanel;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> FuelProgressBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FuelAmountText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> FuelStatusText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UHorizontalBox>> ShipResourceRows;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> ShipResourceNameTexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> ShipResourceAmountTexts;

	// Local presentation only: compare replicated totals, never predict storage mutations.
	TArray<int64> PreviousShipResourceAmounts;
	TArray<float> ShipResourcePulseTimes;
	TArray<bool> ShipResourceEntryPulses;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> PlayerCardPanel;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> AvatarBlock;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> PlayerHealthPanel;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> PlayerHealthProgressBar;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> PlayerHealthAmountText;

	UPROPERTY(Transient) TObjectPtr<class UJTSVitalsRowWidget> PlayerVitalsRow;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> PlayerStaminaBar;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> PlayerStaminaBarSlot;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> WeaponStatusText;

	UPROPERTY(Transient)
	TObjectPtr<UProgressBar> WeaponStatusBar;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> RocketIconCanvas;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RocketBody;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> RocketFlame;

	UPROPERTY(Transient)
	TObjectPtr<UJTSCircularProgressWidget> BoardingProgressWidget;
	UPROPERTY(Transient) TObjectPtr<UProgressBar> EntranceProgressWidget;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanelSlot> EntranceProgressSlot;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BoardingRemainingText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> BoardingLabelText;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> InventoryPanel;
	UPROPERTY(Transient) TObjectPtr<class UJTSStellarLoadoutPanel> StellarRow;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanelSlot> StellarRowSlot;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> InventoryPanelSlot;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> InventoryDragPreview;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> InventoryDragPreviewText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> EquipmentHintText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> InteractionPromptText;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> InteractionPromptSlot;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> CrosshairText;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> SpacecraftWorldMarker;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpacecraftWorldMarkerText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpacecraftWorldMarkerDistanceText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpacecraftWorldMarkerArrowText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpacecraftWorldMarkerDesignationText;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> SpacecraftWorldMarkerSlot;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanel> SpacecraftEdgeIndicator;

	UPROPERTY(Transient)
	TObjectPtr<UCanvasPanelSlot> SpacecraftEdgeIndicatorSlot;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpacecraftEdgeArrowText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> SpacecraftEdgeDistanceText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GameplayHelpText;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UTextBlock>> InventorySlotTexts;

	UPROPERTY(Transient)
	TArray<TObjectPtr<UBorder>> InventorySlotBorders;
	int32 DraggedCarriedSlot = INDEX_NONE;
	FGuid DraggedCarriedInstanceId;
	FString DraggedCarriedLabel;
	FVector2D DragStartPosition = FVector2D::ZeroVector;
	bool bCarriedDragPreviewVisible = false;

	UPROPERTY(Transient)
	TObjectPtr<UButton> SettingsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> BlueAvatarButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> OrangeAvatarButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GreenAvatarButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> PurpleAvatarButton;

	UPROPERTY(Transient)
	TObjectPtr<UBorder> SettingsPreviewBlock;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ResultTitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ResultSubtitleText;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> ResultDetailText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> RestartButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> QuitButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ResumeGameButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GameMenuSessionDetailsButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GameMenuSettingsButton;

	UPROPERTY(Transient)
	TObjectPtr<UTextBlock> GameMenuInfoText;

	UPROPERTY(Transient)
	TObjectPtr<UButton> ReturnToMainMenuButton;

	UPROPERTY(Transient)
	TObjectPtr<UButton> GameMenuQuitButton;

	TWeakObjectPtr<AJTSGameState> BoundGameState;
	TWeakObjectPtr<const UJTSDiscoveryComponent> ObservedDiscovery;
	int32 ObservedDiscoveryCount = 0;
	TMap<TPair<EJTSItemId, FName>, double> DiscoveryRevealStarts;
	TWeakObjectPtr<const AJTSWorldPickupActor> PreviousPromptPickup;
	double PromptRevealStartedAt = -1.;
	bool bPreviousPromptUnknown = false;
	TWeakObjectPtr<UJTSHealthComponent> BoundPlayerHealthComponent;
	TWeakObjectPtr<UJTSStaminaComponent> BoundPlayerStaminaComponent;
	TWeakObjectPtr<AJTSSpacecraftActor> BoundSpacecraftResources;
	mutable TWeakObjectPtr<AJTSSpacecraftActor> CachedSpacecraft;
	EJTSGameplayPhase CachedGameplayPhase = EJTSGameplayPhase::WaitingToStart;
	bool bSettingsVisible = false;
	bool bGameMenuOpen = false;
	bool bSpacecraftWasOnScreen = false;
};
