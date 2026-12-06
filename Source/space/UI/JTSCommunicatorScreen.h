#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "Components/WidgetComponent.h"
#include "Components/WidgetInteractionComponent.h"
#include "Styling/SlateTypes.h"
#include "space/Items/JTSItemTypes.h"
#include "JTSCommunicatorScreen.generated.h"

USTRUCT()
struct FJTSRegionAddendum
{
    GENERATED_BODY()
    UPROPERTY() FName EntryId;
    UPROPERTY() FString Text;
};

USTRUCT()
struct FJTSRegionFile
{
    GENERATED_BODY()
    UPROPERTY() FName PlanetId;
    UPROPERTY() FName Id;
    UPROPERTY() FString Label;
    UPROPERTY() FString Brief;
    UPROPERTY() TArray<FJTSRegionAddendum> Addenda;
};

UCLASS(Config=Game, DefaultConfig)
class SPACE_API UJTSCommunicatorArchive : public UObject
{
    GENERATED_BODY()
public:
    UPROPERTY(Config) TSoftObjectPtr<class UInputAction> FocusAction;
    UPROPERTY(Config) TSoftObjectPtr<class UInputMappingContext> FocusMapping;
    UPROPERTY(Config) TSoftObjectPtr<class UMaterialInterface> ScreenMaterial;
    UPROPERTY(Config) TSoftClassPtr<UUserWidget> DisplayLayout;
    UPROPERTY(Config) TSoftObjectPtr<class USoundBase> HoverSound;
    UPROPERTY(Config) TSoftObjectPtr<class USoundBase> ClickSound;
    UPROPERTY(Config) TSoftObjectPtr<class USoundBase> LatchSound;
    UPROPERTY(Config) TArray<FJTSRegionFile> Files;
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, meta=(WorldContext="Context"))
    static bool UnlockRegionFile(const UObject* Context, FName Id);
    UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, meta=(WorldContext="Context"))
    static bool AppendRegionIntel(const UObject* Context, FName RegionId, FName EntryId);
};

UCLASS()
class SPACE_API UJTSCommunicatorDisplay : public UWidgetComponent
{
    GENERATED_BODY()
public:
    UJTSCommunicatorDisplay();
    virtual void BeginPlay() override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Communicator")
    TObjectPtr<UMaterialInterface> GlassMaterial;
};

UCLASS()
class SPACE_API UJTSCommunicatorPointer : public UWidgetInteractionComponent
{
    GENERATED_BODY()
public:
    void UpdateHit(const FHitResult& Hit)
    {
        SetCustomHitResult(Hit);
        SimulatePointerMovement();
    }
};

UCLASS(Blueprintable)
class SPACE_API UJTSCommunicatorScreen : public UUserWidget
{
    GENERATED_BODY()
public:
    void SetDocked(bool Value);
    void SetMapViewer(class AJTSCharacter* Viewer);
    void SetInteractive(bool bCanInteract);
    void SetAnalysisFeedback(const FText& Message);
    bool HasUnreadIntel() const;

protected:
    virtual TSharedRef<SWidget> RebuildWidget() override;
    virtual void ReleaseSlateResources(bool bChildren) override;
    virtual void NativeTick(const FGeometry& Geometry, float DeltaTime) override;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Communicator|Theme")
    FLinearColor ScreenBackground = FLinearColor(.008f,.016f,.029f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Communicator|Theme")
    FLinearColor ScreenCyan = FLinearColor(.20f,.68f,.93f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Communicator|Theme")
    FLinearColor ScreenAmber = FLinearColor(.95f,.49f,.16f);
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Communicator|Theme", meta=(ClampMin="120"))
    float ScreenNavWidth = 185.f;
private:
    TSharedRef<SWidget> Key(FString Caption,TFunction<void()> Action,TAttribute<bool> Enabled=true);
    TSharedRef<SWidget> BuildNavigation();
    TSharedRef<SWidget> BuildTelemetry();
    TSharedRef<SWidget> BuildVoiceStrip();
    TSharedRef<SWidget> BuildInteractive();
    TSharedRef<SWidget> UseDisplayLayout();
    class UJTSVoiceSubsystem* GetVoice() const;
    FText GetLinkLabel() const;
    FText GetChannel() const;
    TSet<FName> SeenIntel;
    TArray<FName> GetAvailableIntel(bool bSelectedPlanetOnly = false) const;
    bool bMenuOpen = false;
    bool bInteractionEnabled = false;
    FText AnalysisFeedback;
    UPROPERTY(Transient) TObjectPtr<UUserWidget> Layout;
    FButtonStyle KeyStyle;
    void Open(int32 Index);
    void RefreshWaypoints();
    TSharedPtr<class SScrollBox> WaypointList;
    TArray<FString> WaypointNames;
    TSharedRef<SWidget> BuildGuide();
    TSharedRef<SWidget> BuildSettings();
    TSharedRef<SWidget> BuildArchive();
    TSharedPtr<class SBorder> Body;
    UPROPERTY(Transient) TObjectPtr<class UJTSCruiseNavigationWidget> Map;
    UPROPERTY(Transient) TObjectPtr<class UJTSFrontEndSettingsModel> Settings;
    UPROPERTY(Transient) TObjectPtr<class UJTSFieldGuideWidget> CargoGuide;
    EJTSItemId SelectedGuideItem = EJTSItemId::None;
    FName SelectedSpecies;
    FName SelectedAtlasPlanet;
    TWeakObjectPtr<class AJTSCharacter> MapViewer;
    int32 Page = INDEX_NONE;
    bool bDocked=false;
    bool bGroundSidebar=false;
    float NextRefresh = 0;
    float Fade = 1;
};
