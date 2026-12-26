#include "space/Components/JTSNewIndicatorComponent.h"
#include "space/Player/JTSPlayerController.h"
#include "Engine/GameInstance.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

UJTSNewIndicatorComponent::UJTSNewIndicatorComponent(const FObjectInitializer& Initializer)
    : Super(Initializer)
{
    SetWidgetSpace(EWidgetSpace::World);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetGenerateOverlapEvents(false);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
    SetTwoSided(true);
    SetDrawSize({216,72});
    SetRelativeScale3D(FVector(.19));
    SetRedrawTime(1.f/15.f);
    SetVisibility(false);
}

void UJTSNewIndicatorComponent::SetUpdate(const FString& Key, bool Active, bool ModeUpgrade)
{
    if (!GetWorld() || GetWorld()->GetNetMode()==NM_DedicatedServer) return;
    UpdateKey=Key;
    auto* Instance=GetWorld()->GetGameInstance();
    auto* PC=Instance ? Cast<AJTSPlayerController>(Instance->GetFirstLocalPlayerController(GetWorld())) : nullptr;
    auto& Timers=GetWorld()->GetTimerManager();
    Timers.ClearTimer(ReaderRetry);
    if (Active && !PC)
    {
        // A late join can receive the facility before its owning controller.
        Timers.SetTimer(ReaderRetry, FTimerDelegate::CreateWeakLambda(this,[this,Key,ModeUpgrade]()
        {
            SetUpdate(Key,true,ModeUpgrade);
        }), .5f, false);
    }
    if (Reader.Get()!=PC)
    {
        if (Reader.IsValid()) Reader->OnFacilityRead.RemoveAll(this);
        Reader=PC;
        if (PC) PC->OnFacilityRead.AddUObject(this,&ThisClass::HandleRead);
    }
    const auto* Local=Instance?Instance->GetSubsystem<UJTSLocalProfileSubsystem>():nullptr;
    const bool Saved=Local && Local->Profile && Local->Profile->ReadWorkshopUpdates.Contains(Key);
    const bool Show=!Saved && Active && !Key.IsEmpty() && (!PC || !PC->ReadFacilityUpdates.Contains(Key));
    SetVisibility(Show);
    SetComponentTickEnabled(Show);
    if (!Show) return;
    const FLinearColor Accent=ModeUpgrade ? FLinearColor(1,.48f,.04f) : FLinearColor(.08f,.95f,1);
    const auto* Brush=FCoreStyle::Get().GetBrush("WhiteBrush");
    SetSlateWidget(SNew(SBorder).BorderImage(Brush).Padding(4)
        .BorderBackgroundColor_Lambda([Accent]()
        {
            const float Pulse=.78f+.22f*FMath::Sin(float(FMath::Fmod(FPlatformTime::Seconds(),2.)*UE_PI));
            return FSlateColor(FLinearColor(Accent.R*Pulse,Accent.G*Pulse,Accent.B*Pulse,1));
        })
        [
            SNew(SBorder).BorderImage(Brush).BorderBackgroundColor(FLinearColor(.008f,.023f,.04f))
            .HAlign(HAlign_Center).VAlign(VAlign_Center).Padding(0)
            [
                SNew(STextBlock).Text(FText::FromString(TEXT("N E W")))
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",32)).ColorAndOpacity(Accent)
            ]
        ]);
}

void UJTSNewIndicatorComponent::HandleRead(const FString& Key)
{
    if (Key!=UpdateKey) return;
    SetVisibility(false);
    SetComponentTickEnabled(false);
}

void UJTSNewIndicatorComponent::MarkRead()
{
    if (Reader.IsValid() && IsVisible()) Reader->ClientReadFacilityUpdate(UpdateKey);
}

void AJTSPlayerController::ClientReadFacilityUpdate_Implementation(const FString& UpdateKey)
{
    if (!IsLocalController() || UpdateKey.IsEmpty()) return;
    if(!GIsAutomationTesting && UpdateKey.Contains(TEXT("/H02/")) && GetGameInstance())
    {
        auto* Local=GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>();
        if(Local && Local->Profile && !Local->Profile->ReadWorkshopUpdates.Contains(UpdateKey))
        {
            Local->Profile->ReadWorkshopUpdates.Add(UpdateKey);
            Local->Save();
        }
    }
    ReadFacilityUpdates.Add(UpdateKey);
    OnFacilityRead.Broadcast(UpdateKey);
}
