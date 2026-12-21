#pragma once
#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/Button.h"
#include "JTSSpaceDebugWidget.generated.h"
class UTextBlock;
class UVerticalBox;
class UBorder;
class AJTSSpaceDebugTravelManager;

UCLASS()
class UJTSDebugPlanetButton : public UButton
{
	GENERATED_BODY()
public:
	void Configure(class AJTSPlayerController* Controller, FName InPlanetId, bool bDefault);
private:
	UFUNCTION() void Activate();
	TWeakObjectPtr<class AJTSPlayerController> Player;
	FName PlanetId;
	bool bSetDefault = false;
};

UCLASS()
class UJTSDebugProgressionButton : public UButton
{
	GENERATED_BODY()
public:
	void Configure(class AJTSPlayerController* Controller, FName InId, bool bStageShortcut = false);
	void ConfigureVermicake(class AJTSPlayerController* Controller, int32 Delta);
	void ConfigureCoordinate(AJTSPlayerController* Controller, FName CoordinateId);
	void RefreshCoordinate(const class AJTSGameState* State, bool bCanEdit);
	void MakeSwitch(UWidgetTree* Tree, UTextBlock* Label);
	void UpdateSwitch(bool bOn);
private:
	UFUNCTION() void Activate();
	TWeakObjectPtr<class AJTSPlayerController> Player;
	FName Id;
	bool bCoordinate = false;
	bool bApplyStageShortcut = false;
	int32 VermicakeDelta = 0;
	UPROPERTY(Transient) TObjectPtr<UBorder> SwitchTrack;
};

/** Developer panel; destination configuration belongs to the level actor. */
UCLASS()
class SPACE_API UJTSSpaceDebugWidget : public UUserWidget
{
	GENERATED_BODY()
public:
	static constexpr float SidebarWidth = 500.f;
	static constexpr float TabWidth = 52.f;
	static constexpr float PanelWidth = SidebarWidth + TabWidth;
	void Refresh();
	bool IsPointerOverPanel(const FVector2D& ScreenPosition) const;
protected:
	virtual TSharedRef<SWidget> RebuildWidget() override;
	virtual void NativeConstruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
private:
	void BuildPanel(const AJTSSpaceDebugTravelManager& Debug);
	UFUNCTION() void ToggleDarkVisibility();
	UFUNCTION() void ToggleInvulnerability();
	UFUNCTION() void ToggleOneHitKill();
	UFUNCTION() void MaxAbilities();
	UFUNCTION() void GrantMarsBMUpgradePoint();
	UPROPERTY(Transient) TObjectPtr<UButton> MarsBMUpgradeButton;
    UPROPERTY(Transient) TObjectPtr<UTextBlock> ReclaimCount;
    UPROPERTY(Transient) TMap<FName,TObjectPtr<UJTSDebugProgressionButton>> ReclaimButtons;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> VermicakeCount;
	UPROPERTY(Transient) TArray<TObjectPtr<UJTSDebugProgressionButton>> VermicakeButtons;
	UFUNCTION() void ReturnToShip();
	UFUNCTION() void ToggleSidebar();
	UPROPERTY(Transient) TObjectPtr<UBorder> Sidebar;
	UPROPERTY(Transient) TObjectPtr<UButton> SidebarTab;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> SidebarTabLabel;
	UPROPERTY(Transient) TObjectPtr<UVerticalBox> Content;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> StatusText;
	UPROPERTY(Transient) TObjectPtr<UButton> DarkVisibilityButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> DarkVisibilityLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> InvulnerabilityButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> InvulnerabilityLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> OneHitKillButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> OneHitKillLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> MaxAbilitiesButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> MaxAbilitiesLabel;
	UPROPERTY(Transient) TObjectPtr<UButton> ReturnToShipButton;
	UPROPERTY(Transient) TObjectPtr<UTextBlock> ReturnToShipLabel;
	UPROPERTY(Transient) TArray<TObjectPtr<UJTSDebugProgressionButton>> CoordinateButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UJTSDebugProgressionButton>> PermitButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> PermitLabels;
	UPROPERTY(Transient) TArray<TObjectPtr<UJTSDebugProgressionButton>> StageButtons;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> StageLabels;
	UPROPERTY(Transient) TArray<TObjectPtr<UJTSDebugPlanetButton>> Buttons;
	UPROPERTY(Transient) TArray<TObjectPtr<UTextBlock>> PlanetLabels;
	TWeakObjectPtr<AJTSSpaceDebugTravelManager> Manager;
	float RefreshElapsed = 1.0f;
	float SidebarAlpha = 0;
	bool bSidebarOpen = false;
};
