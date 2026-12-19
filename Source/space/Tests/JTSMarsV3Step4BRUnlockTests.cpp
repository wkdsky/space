#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/UnrealType.h"
#include "Widgets/SViewport.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/Planets/Mars/JTSMarsUndergroundVisuals.h"

namespace
{
constexpr TCHAR Map[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName Solar(TEXT("Mars_Power"));
const FName BM(TEXT("Mars_BM_Powered"));
const FName Auth(TEXT("Mars_BR_Authorized"));
const FName Open(TEXT("Mars_SeedVault_Open"));
const FName Badges[] = {TEXT("Mars_Badge_B1"), TEXT("Mars_Badge_B2"), TEXT("Mars_Badge_B3")};

template<class T>
T* Find(UWorld* World, const TCHAR* Label)
{
    for (TActorIterator<T> It(World); It; ++It)
        if (It->GetActorLabel() == Label) return *It;
    return nullptr;
}

void Press(APlayerController* Controller, FKey Key)
{
    Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
    FTimerHandle Release;
    Controller->GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(Controller, [Controller, Key]
    {
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
    }), .10f, false);
}

void SeedPartialLoadout(AJTSCharacter& Character)
{
    auto Device = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
    Device.CredentialIds = {Badges[0], Badges[1]};
    Character.GetInventoryComponent()->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp), Device}, 0);
    Character.GetInventoryComponent()->RequestToggleWaistLamp();
}

FAutoConsoleCommandWithWorldAndArgs AuditKey(TEXT("JTS.Mars.Step4.Key"), TEXT("Press a real E or F key in the local PIE controller."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
        if (auto* PC = World->GetFirstPlayerController(); PC && PC->IsLocalController())
        {
            if (Args[0] == TEXT("F")) Press(PC, EKeys::F);
            if (Args[0] == TEXT("E")) Press(PC, EKeys::E);
        }
    }));

FAutoConsoleCommandWithWorldAndArgs AuditSetup(TEXT("JTS.Mars.Step4.Seed"), TEXT("Prepare the isolated Step 4 PIE screenshot fixture."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() == NM_Client) return;
        auto* PC = World->GetFirstPlayerController();
        auto* Host = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
        auto* Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        if (!Host || !Expedition || !Expedition->SaveSlotPrefix.StartsWith(TEXT("MarsV3Step4Capture_"))) return;
        SeedPartialLoadout(*Host);
        Expedition->SetFacilityFlag(Solar);
        Expedition->GetMutableSnapshot().MarsBMBattery.ReserveSeconds = 160.f;
        Expedition->TryIgniteMarsBMBattery();
    }));

FAutoConsoleCommandWithWorldAndArgs AuditScreenshotWithHUD(TEXT("JTS.Mars.Step4.AuditScreenshotWithHUD"),
    TEXT("Capture a composed PIE viewport with its real interaction HUD."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
        auto* Client = World->GetGameViewport();
        const auto Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
        if (!Viewport || !FSlateApplication::IsInitialized()) return;
        TArray<FColor> Pixels;
        FIntVector Size;
        if (!FSlateApplication::Get().TakeScreenshot(Viewport.ToSharedRef(), Pixels, Size) || Size.X <= 0 || Size.Y <= 0) return;
        for (FColor& Pixel : Pixels) Pixel.A = 255;
        FImageUtils::SaveImageByExtension(*Args[0], FImageView(Pixels.GetData(), Size.X, Size.Y));
    }));

void AllowDirectMapJoin(UWorld* World, ELevelTick, float)
{
    if (World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
    if (auto* Mode = World->GetAuthGameMode<AJTSGameplayGameModeBase>())
        if (const auto* Property = FindFProperty<FBoolProperty>(AJTSGameplayGameModeBase::StaticClass(), TEXT("bRequireMatchingBuildVersion")))
            Property->SetPropertyValue_InContainer(Mode, false);
    if (auto* State = World->GetGameState<AJTSGameState>())
    {
        State->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
        State->SetAcceptingNewPlayers(true);
    }
}

class FStep4ListenServer final : public IAutomationLatentCommand
{
public:
    explicit FStep4ListenServer(FAutomationTestBase& InTest) : Test(InTest) {}

    ~FStep4ListenServer() override
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        UGameplayStatics::DeleteGameInSlot(Prefix + TEXT("_04"), 0);
        if (Settings)
        {
            auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
            Defaults->SaveSlotPrefix = OldPrefix;
            Defaults->SaveSlotName = OldName;
        }
    }

    bool Update() override
    {
        if (!Settings) { Start(); return false; }
        if (Stage == EStage::Done) return GEditor->PlayWorld == nullptr;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Step 4 PIE timed out at stage %d"), int32(Stage)));
            Finish();
            return false;
        }
        if (Server && Server->GetTimeSeconds() < After) return false;
        switch (Stage)
        {
        case EStage::Connect: Connect(); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Partial: CheckPartial(); break;
        case EStage::Fallback: CheckFallback(); break;
        case EStage::Ready: CheckReady(); break;
        case EStage::Granted: CheckGranted(); break;
        case EStage::Retrieved: CheckRetrieved(); break;
        case EStage::Opening: CheckOpening(); break;
        case EStage::Torn: CheckTorn(); break;
        default: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, Powered, Partial, Fallback, Ready, Granted, Retrieved, Opening, Torn, Done };

    void Start()
    {
        auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
        OldPrefix = Defaults->SaveSlotPrefix;
        OldName = Defaults->SaveSlotName;
        Defaults->SaveSlotPrefix = Defaults->SaveSlotName = Prefix;
        Admission = FWorldDelegates::OnWorldTickStart.AddStatic(AllowDirectMapJoin);
        Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
        Settings->SetPlayNetMode(PIE_ListenServer);
        Settings->SetPlayNumberOfClients(2);
        Settings->SetRunUnderOneProcess(true);
        Settings->bLaunchSeparateServer = false;
        Settings->EnableGameSound = false;
        FRequestPlaySessionParams Request;
        Request.EditorPlaySettings = Settings.Get();
        Request.GlobalMapOverride = Map;
        Request.bAllowOnlineSubsystem = false;
        GEditor->RequestPlaySession(Request);
        Deadline = FPlatformTime::Seconds() + 100.;
    }

    void Finish() { Stage = EStage::Done; GEditor->RequestEndPlayMap(); }

    void Place(AActor& Device, const FVector& PawnOffset, const FVector& Aim, UWorld* World, APlayerController* PC, AJTSCharacter* Pawn)
    {
        const FTransform Frame = Device.GetActorTransform();
        const FVector Point = Frame.TransformPositionNoScale(PawnOffset);
        const FVector CameraPoint = Point + Device.GetActorUpVector() * 54.f;
        const FRotator Facing = FRotationMatrix::MakeFromXZ(Frame.TransformPositionNoScale(Aim) - CameraPoint,
            Device.GetActorUpVector()).Rotator();
        Pawn->SetActorLocationAndRotation(Point, Facing, false, nullptr, ETeleportType::TeleportPhysics);
        Pawn->GetCharacterMovement()->DisableMovement();
        PC->SetControlRotation(Facing);
        if (PC->IsLocalController())
        {
            auto*& Camera = World == Server ? HostCamera : ClientCamera;
            if (!Camera) Camera = World->SpawnActor<ACameraActor>();
            Camera->SetActorLocationAndRotation(CameraPoint, Facing);
            PC->SetViewTarget(Camera);
            PC->PlayerCameraManager->UpdateCamera(0.f);
        }
    }

    UInteractionComponent* Interaction(AJTSCharacter* Pawn) const { return Pawn->FindComponentByClass<UInteractionComponent>(); }

    bool InView(AJTSCharacter* Pawn, AActor* Actor) const
    {
        auto* Component = Interaction(Pawn);
        Component->RefreshInteractable();
        return Component->GetCurrentInteractable() == Actor;
    }

    void Connect()
    {
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World || Context.WorldType != EWorldType::PIE || !World->HasBegunPlay()) continue;
            if (World->GetNetMode() == NM_ListenServer) Server = World;
            if (World->GetNetMode() == NM_Client) Client = World;
        }
        if (!Server || !Client) return;
        HostPC = Cast<AJTSPlayerController>(Server->GetFirstPlayerController());
        ClientPC = Client->GetFirstPlayerController();
        if (!HostPC || !ClientPC || !ClientPC->GetPawn() || !Client->GetGameState<AJTSGameState>()) return;
        for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
            if (auto* PC = It->Get(); PC && PC != HostPC) RemotePC = PC;
        if (!RemotePC) return;
        auto* State = Server->GetGameState<AJTSGameState>();
        if (!State) return;
        if (!Expedition)
        {
            FWorldDelegates::OnWorldTickStart.Remove(Admission);
            State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
            State->SetAcceptingNewPlayers(false);
            Expedition = Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
            Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars Step 4 automation"));
            HostPC->ServerRequestDebugPlanet(TEXT("Mars"), false);
            After = Server->GetTimeSeconds() + .8;
            return;
        }
        if (auto* Ship = State->GetActiveSpacecraft())
        {
            Ship->TryDisembarkPlayerForController(HostPC);
            Ship->TryDisembarkPlayerForController(RemotePC);
        }
        Host = Cast<AJTSCharacter>(HostPC->GetPawn());
        Remote = Cast<AJTSCharacter>(RemotePC->GetPawn());
        Peer = Cast<AJTSCharacter>(ClientPC->GetPawn());
        if (!Host || !Remote || !Peer || Host->IsBoarded() || Remote->IsBoarded() || Peer->IsBoarded()) return;
        Panel = Find<AJTSControlTerminal>(Server, TEXT("MC_BM_ControlTerminal"));
        ClientPanel = Find<AJTSControlTerminal>(Client, TEXT("MC_BM_ControlTerminal"));
        Door = Find<AJTSAutomaticAccessDoor>(Server, TEXT("MC_BR_Door"));
        ClientDoor = Find<AJTSAutomaticAccessDoor>(Client, TEXT("MC_BR_Door"));
        Sign = Find<AJTSDoorNeonSign>(Server, TEXT("MC_R2_Hub_BR_Neon"));
        ClientSign = Find<AJTSDoorNeonSign>(Client, TEXT("MC_R2_Hub_BR_Neon"));
        if (!Panel || !ClientPanel || !Door || !ClientDoor || !Sign || !ClientSign) return;
        Test.TestFalse(TEXT("Center off without solar power"), Panel->IsAggregationScreenOn());
        Test.TestTrue(TEXT("Hub BR sign starts red"), Sign->Neon->GetMaterial(0) == Sign->LockedMaterial);
        Test.TestTrue(TEXT("Door seal starts intact on both peers"), Door->ExteriorSeal->IsVisible() && ClientDoor->ExteriorSeal->IsVisible());
        SeedPartialLoadout(*Host);
        Remote->GetInventoryComponent()->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp)}, 0);
        Remote->GetInventoryComponent()->RequestToggleWaistLamp();
        Expedition->SetFacilityFlag(Solar);
        Expedition->GetMutableSnapshot().MarsBMBattery.ReserveSeconds = 160.f;
        Test.TestTrue(TEXT("BM battery starts"), Expedition->TryIgniteMarsBMBattery());
        Stage = EStage::Powered;
    }

    static bool ShowsMap(AJTSControlTerminal* Terminal, bool bMap)
    {
        auto* Island = Cast<AJTSBMControlIsland>(Terminal->GetAttachParentActor());
        if (!Island || Island->MainScreens.IsEmpty() || !Island->MainScreens[0]) return false;
        const auto* Battery = Island->MainScreens[0].Get();
        return Battery->IsVisible() == !bMap && Terminal->ScreenContent->IsVisible() == bMap
            && Battery->GetComponentLocation().Equals(Terminal->ScreenContent->GetComponentLocation(), 3.);
    }

    void CheckPowered()
    {
        auto* State = Client->GetGameState<AJTSGameState>();
        if (!State->GetMarsBMBattery().bPowered || !Peer->GetInventoryComponent()->IsWaistLampEquipped()) return;
        for (auto* Terminal : {Panel, ClientPanel})
            Test.TestTrue(TEXT("Undocked terminal shows the battery and keeps the tactical map ready"),
                !Terminal->HasAggregationOverlay() && ShowsMap(Terminal, false)
                && Terminal->AggregationPlanOutlines.ContainsByPredicate([](const auto& Outline) { return Outline.bElevatorShaft; })
                && Terminal->AggregationPlanRoutes.Num() == 3
                && Terminal->ScreenContent->GetDrawSize() == FVector2D(1920, 1080)
                && Terminal->ScreenContent->GetSlateWidget().IsValid()
                && !Terminal->LeftScreenContent->IsVisible() && !Terminal->RightScreenContent->IsVisible());
        Place(*Panel, FVector(0,-230,105), FVector(0,26,143), Server, HostPC, Host);
        if (!Test.TestTrue(TEXT("Host selects the authored terminal with normal E targeting"), InView(Host, Panel))) { Finish(); return; }
        Press(HostPC, EKeys::E);
        Stage = EStage::Partial;
    }

    void CheckPartial()
    {
        if (ClientPanel->GetDockedItem().IsEmpty() || !Panel->CanExecuteInteraction_Implementation(Host)) return;
        for (auto* Terminal : {Panel, ClientPanel})
            Test.TestTrue(TEXT("Only B1 and B2 light in the partial diagram"),
                Terminal->HasAggregationOverlay() && ShowsMap(Terminal, true)
                && Terminal->HasAggregationSource(0) && Terminal->HasAggregationSource(1) && !Terminal->HasAggregationSource(2));
        Test.TestFalse(TEXT("Partial badges block secondary activation"), Panel->CanExecuteSecondaryInteraction(Host));
        Interaction(Host)->ServerTrySecondaryInteract(Panel);
        Press(HostPC, EKeys::F);
        Stage = EStage::Fallback;
        After = Server->GetTimeSeconds() + .3;
    }

    void CheckFallback()
    {
        Test.TestFalse(TEXT("Forged partial activation cannot grant BR"), Panel->IsAggregationAuthorized());
        Test.TestFalse(TEXT("F still toggles WaistLamp on a partial diagram"), Host->GetInventoryComponent()->IsWaistLampEquipped());
        const auto& Tracking = Client->GetGameState<AJTSGameState>()->GetCredentialTracking();
        Test.TestTrue(TEXT("Client HUD tracks docked communicator at BM"), Tracking.Location == EJTSCredentialLocation::Terminal
            && Tracking.Label == TEXT("BM 主控终端"));
        Expedition->ClearFacilityFlag(BM);
        Expedition->RecordImportantItem(Badges[2]);
        Place(*Panel, FVector(95,-240,105), FVector(0,28,145), Server, RemotePC, Remote);
        Place(*ClientPanel, FVector(95,-240,105), FVector(0,28,145), Client, ClientPC, Peer);
        // Prime the remote camera estimate with the same view the client transmits during play.
        RemotePC->PlayerCameraManager->SetCameraCachePOV(ClientPC->PlayerCameraManager->GetCameraCacheView());
        Stage = EStage::Ready;
        After = Server->GetTimeSeconds() + .25;
    }

    void CheckReady()
    {
        if (ClientPanel->GetAggregationSourceCount() != 3 || Client->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(BM)) return;
        Test.TestTrue(TEXT("The BM console remains ready on solar alone"), Panel->CanExecuteSecondaryInteraction(Host)
            && ClientPanel->CanExecuteSecondaryInteraction(Peer));
        Test.TestTrue(TEXT("Ready target advertises both F and E"), ClientPanel->GetInteractionPrompt_Implementation(Peer).ToString()
            .Contains(TEXT("[F] 激活 BR 权限 · [E] 取回通讯器")));
        if (!Test.TestTrue(TEXT("Remote controller selects the terminal"), InView(Peer, ClientPanel))) { Finish(); return; }
        RemotePC->PlayerCameraManager->SetCameraCachePOV(ClientPC->PlayerCameraManager->GetCameraCacheView());
        Press(ClientPC, EKeys::F);
        Stage = EStage::Granted;
    }

    bool SaveTestSlot()
    {
        // A direct PIE loadout suppresses disk writes. Only serialize the isolated automation slot.
        if (!Expedition->SaveNow()) return false;
        auto* Save = NewObject<UJTSExpeditionSaveGame>();
        Save->Snapshot = Expedition->GetSnapshot();
        return UGameplayStatics::SaveGameToSlot(Save, Prefix + TEXT("_04"), 0);
    }

    void CheckGranted()
    {
        if (!ClientPanel->IsAggregationAuthorized() || !ClientPanel->GetDockedItem().CredentialIds.Contains(Auth)) return;
        Test.TestTrue(TEXT("Server stamped the physical communicator and both progression facts"), Panel->GetDockedItem().CredentialIds.Contains(Auth)
            && Expedition->GetSnapshot().ImportantItemIds.Contains(Auth) && Expedition->GetSnapshot().FacilityFlagIds.Contains(Auth));
        Test.TestTrue(TEXT("F leaves the remote WaistLamp on"), Remote->GetInventoryComponent()->IsWaistLampEquipped()
            && Peer->GetInventoryComponent()->IsWaistLampEquipped());
        Test.TestTrue(TEXT("BR sign turns green for both players"), Sign->Neon->GetMaterial(0) == Sign->ClearedMaterial
            && ClientSign->Neon->GetMaterial(0) == ClientSign->ClearedMaterial);
        Test.TestTrue(TEXT("BR authorization leaves the closed door seal intact"), !Door->bOpen && !ClientDoor->bOpen
            && Door->ExteriorSeal->IsVisible() && ClientDoor->ExteriorSeal->IsVisible());
        const auto Docked = Panel->GetDockedItem();
        Test.TestTrue(TEXT("Save with communicator in the cradle"), SaveTestSlot());
        Panel->RevokeDockedItem(EJTSItemId::PortableCommunicator);
        Test.TestTrue(TEXT("Load restores the same stamped item in its cradle"), Expedition->LoadExpeditionSlot(4)
            && Panel->GetDockedItem().InstanceId == Docked.InstanceId && Panel->GetDockedItem().CredentialIds.Contains(Auth));
        Press(HostPC, EKeys::E);
        Stage = EStage::Retrieved;
        // The next step uses the same key for the reader and needs a new input edge.
        After = Server->GetTimeSeconds() + .25;
    }

    void CheckRetrieved()
    {
        auto* Inventory = Host->GetInventoryComponent();
        if (Inventory->GetItemCount(EJTSItemId::PortableCommunicator) != 1 || !ClientPanel->GetDockedItem().IsEmpty()) return;
        Test.TestTrue(TEXT("Battery display returns after retrieval on both peers"),
            Panel->IsAggregationAuthorized() && ClientPanel->IsAggregationAuthorized()
            && !Panel->HasAggregationOverlay() && !ClientPanel->HasAggregationOverlay()
            && ShowsMap(Panel, false) && ShowsMap(ClientPanel, false));
        const int32 Slot = Inventory->GetItemSlots().IndexOfByPredicate([](const FJTSItemInstance& Item)
            { return Item.ItemId == EJTSItemId::PortableCommunicator; });
        Inventory->SelectQuickbarSlot(Slot);
        Test.TestTrue(TEXT("Retrieved communicator is still stamped"), Inventory->GetActiveItem().CredentialIds.Contains(Auth));
        Test.TestTrue(TEXT("Door powered by solar alone"), Door->Conditions->IsSatisfied()
            && !Server->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(BM));
        const FVector ReaderPoint = Door->GetActorTransform().InverseTransformPositionNoScale(Door->GetInteractionTargetWorldLocation());
        Place(*Door, ReaderPoint + FVector(112,0,-30), ReaderPoint, Server, HostPC, Host);
        Intact = Door->ExteriorSeal->GetRelativeTransform();
        if (!Test.TestTrue(TEXT("Host selects the door swipe reader"), InView(Host, Door))) { Finish(); return; }
        if (!Test.TestTrue(TEXT("Door accepts a swipe with the stamped communicator"),
            Door->CanExecuteInteraction_Implementation(Host))) { Finish(); return; }
        Press(HostPC, EKeys::E);
        Stage = EStage::Opening;
    }

    void CheckOpening()
    {
        if (!Door->bOpen) return;
        bSawServerPeel |= Door->ExteriorSeal->IsVisible() && !Door->ExteriorSeal->GetRelativeTransform().Equals(Intact, .1);
        bSawClientPeel |= ClientDoor->ExteriorSeal->IsVisible() && !ClientDoor->ExteriorSeal->GetRelativeTransform().Equals(Intact, .1);
        if (!ClientDoor->bOpen || Door->ExteriorSeal->IsVisible() || ClientDoor->ExteriorSeal->IsVisible()) return;
        Test.TestTrue(TEXT("Seal moves visibly on server and client before disappearing"), bSawServerPeel && bSawClientPeel);
        Stage = EStage::Torn;
    }

    void CheckTorn()
    {
        const auto* State = Client->GetGameState<AJTSGameState>();
        if (!State->FacilityFlagIds.Contains(Open)) return;
        Test.TestTrue(TEXT("BR opens with seal torn on both peers"), Door->bOpen && ClientDoor->bOpen
            && !Door->ExteriorSeal->IsVisible() && !ClientDoor->ExteriorSeal->IsVisible());
        Test.TestTrue(TEXT("Save after unlocking the door"), SaveTestSlot());
        Expedition->ClearFacilityFlag(Auth);
        Expedition->ClearFacilityFlag(Open);
        Test.TestTrue(TEXT("Reload preserves authorization, door latch, and physical item ownership"),
            Expedition->LoadExpeditionSlot(4) && Expedition->GetSnapshot().FacilityFlagIds.Contains(Auth)
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(Open) && Expedition->GetSnapshot().AggregationDockedItems.IsEmpty());
        Finish();
    }

    FAutomationTestBase& Test;
    FString Prefix = TEXT("MarsV3Step4_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FString OldPrefix, OldName;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    FDelegateHandle Admission;
    EStage Stage = EStage::Connect;
    double Deadline = 0., After = 0.;
    UWorld* Server = nullptr;
    UWorld* Client = nullptr;
    AJTSPlayerController* HostPC = nullptr;
    APlayerController* RemotePC = nullptr;
    APlayerController* ClientPC = nullptr;
    AJTSCharacter* Host = nullptr;
    AJTSCharacter* Remote = nullptr;
    AJTSCharacter* Peer = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    AJTSControlTerminal* Panel = nullptr;
    AJTSControlTerminal* ClientPanel = nullptr;
    AJTSAutomaticAccessDoor* Door = nullptr;
    AJTSAutomaticAccessDoor* ClientDoor = nullptr;
    AJTSDoorNeonSign* Sign = nullptr;
    AJTSDoorNeonSign* ClientSign = nullptr;
    ACameraActor* HostCamera = nullptr;
    ACameraActor* ClientCamera = nullptr;
    FTransform Intact;
    bool bSawServerPeel = false;
    bool bSawClientPeel = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3Step4Defaults, "JTS.Mars.V3Step4.Defaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FJTSMarsV3Step4Defaults::RunTest(const FString&)
{
    const auto* Terminal = GetDefault<AJTSControlTerminal>();
    const auto* Door = GetDefault<AJTSAutomaticAccessDoor>();
    TestFalse(TEXT("Existing terminals opt out of aggregation"), Terminal->bAggregationTerminal);
    TestFalse(TEXT("Existing terminals cannot claim secondary interaction"), Terminal->CanExecuteSecondaryInteraction(nullptr));
    TestEqual(TEXT("Existing doors retain immediate seal presentation"), Door->SealTearSeconds, 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3Step4ListenServer, "JTS.Mars.V3Step4.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FJTSMarsV3Step4ListenServer::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FStep4ListenServer(*this));
    return true;
}

#endif
