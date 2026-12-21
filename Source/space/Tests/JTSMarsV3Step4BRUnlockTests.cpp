#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSRoomAmbushSettlement.h"
#include "space/UI/JTSBDeckMap.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/NetConnection.h"
#include "Engine/TextureRenderTarget2D.h"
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
#include "space/Components/JTSHealthComponent.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/UI/JTSExpeditionNoticeWidget.h"
#include "Components/VerticalBox.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Ships/JTSShipDockActor.h"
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
    auto* Inventory = Character.GetInventoryComponent();
    if (!Inventory->GetItemCount(EJTSItemId::PortableCommunicator))
    {
        Inventory->RestoreItems({}, 0);
        for (TActorIterator<AJTSShipDockActor> Dock(Character.GetWorld()); Dock; ++Dock)
            if (Dock->IssueStartingCommunicator(Inventory)) break;
    }
    FJTSItemInstance Device;
    for (const auto& Item : Inventory->GetItemSlots())
        if (Item.ItemId == EJTSItemId::PortableCommunicator) Device = Item;
    if (Device.IsEmpty()) Device = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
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
    explicit FStep4ListenServer(FAutomationTestBase& InTest, bool bDriver = false) : Test(InTest), bDriverDeparture(bDriver) {}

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
        case EStage::Walkway: CheckFooting(false); break;
        case EStage::Soil: CheckFooting(true); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Partial: CheckPartial(); break;
        case EStage::Fallback: CheckFallback(); break;
        case EStage::Ready: CheckReady(); break;
        case EStage::Granted: CheckGranted(); break;
        case EStage::Retrieved: CheckRetrieved(); break;
        case EStage::Opening: CheckOpening(); break;
        case EStage::Torn: CheckTorn(); break;
        case EStage::GuestRespawn:
        {
            auto* NewPeer = Cast<AJTSCharacter>(ClientPC->GetPawn());
            if (!NewPeer || NewPeer == Peer || NewPeer->GetInventoryComponent()->GetActiveItem().InstanceId != GuestDevice) break;
            Test.TestTrue(TEXT("Guest sees the stamped device after B1 respawn"),
                NewPeer->GetInventoryComponent()->GetActiveItem().CredentialIds.Contains(TEXT("Test.Departure")));
            CheckCrewDeparture();
            Finish();
            break;
        }
        default: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, Walkway, Soil, Powered, Partial, Fallback, Ready, Granted, Retrieved, Opening, Torn, GuestRespawn, Done };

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
        if (bDriverDeparture)
        {
            CheckCrewDeparture();
            if (Stage != EStage::GuestRespawn) Finish();
            return;
        }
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
        CheckDeck(Server, Panel);
        CheckDeck(Client, ClientPanel);
        Host->GetInventoryComponent()->SelectQuickbarSlot(1);
        PlaceOnFloor(false);
    }

    void CheckDeck(UWorld* World, AJTSControlTerminal* Screen)
    {
        auto* Hub = Find<AJTSInteriorZone>(World, TEXT("MC_Hub_Zone"));
        if (!Test.TestNotNull(TEXT("Hub reference frame"), Hub)) return;
        for (int32 I = 1; I <= 3; ++I)
        {
            const FString Id = FString::Printf(TEXT("B%d"), I);
            const FString Stem = TEXT("MC_") + Id;
            auto* Room = Find<AJTSInteriorZone>(World, *(Stem + TEXT("_Zone")));
            auto* Office = Find<AJTSInteriorZone>(World, *(Stem + TEXT("_Control_Zone")));
            auto* Gate = Find<AJTSAutomaticAccessDoor>(World, *(Stem + TEXT("_LabAccess")));
            if (!Test.TestTrue(TEXT("Placed room, office and access reader"), Room && Office && Gate)) continue;
            const auto* Shape = Screen->AggregationPlanOutlines.FindByPredicate(
                [&](const auto& S) { return S.Label.ToString() == Id; });
            if (!Test.TestTrue(TEXT("Room with entrance on shared plan"), Shape && Shape->Points.Num() == 8)) continue;
            const auto Extent = Room->Bounds->GetScaledBoxExtent();
            Test.TestTrue(TEXT("Unfolding preserves actual deck dimensions"),
                FMath::IsNearlyEqual((Shape->Points[0]-Shape->Points[1]).Size(), 2.*Extent.X, .01)
                && FMath::IsNearlyEqual((Shape->Points[1]-Shape->Points[2]).Size(), 2.*Extent.Y, .01));
            const FVector Center = Gate->GetActorLocation() + Gate->GetActorUpVector() * 100.;
            const FVector Travel = Gate->GetActorForwardVector() *
                FMath::Sign((Room->GetActorLocation()-Center) | Gate->GetActorForwardVector());
            Test.TestTrue(TEXT("Approach stays on overview"), JTSBDeckMap::FindRoom(World, Center - Travel*15.) == Hub);
            Test.TestTrue(TEXT("Step across the reader enters room"), JTSBDeckMap::FindRoom(World, Center + Travel*15.) == Room);
            Test.TestTrue(TEXT("Office retains parent lab map"), JTSBDeckMap::FindRoom(World, Office->GetActorLocation()) == Room);
            Test.TestTrue(TEXT("Same chart on both sides of the reader"),
                JTSBDeckMap::MapRoot(World, Center - Travel*15.) == Hub
                && JTSBDeckMap::MapRoot(World, Center + Travel*15.) == Hub);
            Test.TestTrue(TEXT("Local features align with the global chart"),
                JTSBDeckMap::Project(*Room,Room->GetActorLocation()).Equals(Shape->LabelLocation,.01));
            for (int Step = 0; Step <= 40; ++Step)
                Test.TestTrue(TEXT("No gaps between reader and lab"), JTSBDeckMap::FindRoom(World,
                    FMath::Lerp(Center+Travel*15., Room->GetActorLocation(), Step/40.)) == Room);
        }
    }

    void PlaceOnFloor(bool bSoil)
    {
        auto* Nest = Find<AJTSRoomAmbushSettlement>(Server, TEXT("MC_BM_Worms"));
        if (!Test.TestTrue(TEXT("BM ambush settlement"), Nest && Nest->Room)) { Finish(); return; }
        auto* Room = Nest->Room.Get();
        FJTSPlanetSurfaceHit Hit;
        const auto Spot = Room->GetActorTransform().TransformPositionNoScale(FVector(bSoil ? 310. : 96., -1800., -630.));
        if (!Test.TestTrue(TEXT("BM real floor projection"), AJTSInteriorZone::ProjectFloor(Room->Planet, Spot, Hit))) { Finish(); return; }
        const FVector Feet = Hit.ImpactPoint + Room->GetActorUpVector() * (Host->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+5.);
        Host->SetActorLocationAndRotation(Feet, Room->GetActorQuat(), false, nullptr, ETeleportType::TeleportPhysics);
        Host->SetGameplayPlanet(Room->Planet);
        Host->InitializePlanetFrame();
        Host->GetCharacterMovement()->StopMovementImmediately();
        Host->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
        Stage = bSoil ? EStage::Soil : EStage::Walkway;
        After = Server->GetTimeSeconds() + .45;
    }

    void CheckFooting(bool bSoil)
    {
        auto* Nest = Find<AJTSRoomAmbushSettlement>(Server, TEXT("MC_BM_Worms"));
        const auto& Floor = Host->GetCharacterMovement()->CurrentFloor;
        Test.TestTrue(TEXT("Pawn settled on the expected BM surface"), Floor.IsWalkableFloor()
            && Nest->BurrowSurfaces.Contains(Floor.HitResult.GetActor()) == bSoil);
        Test.TestEqual(TEXT("Only the player standing on the bed can wake a worm"), Nest->CanTriggerAmbush(Host), bSoil);
        if (!bSoil)
        {
            Press(HostPC, EKeys::M);
            Test.TestFalse(TEXT("M cannot bypass synchronization"), JTSBDeckMap::IsFollowing(*Host));
            CaptureDeck(TEXT("NoData"));
            PlaceOnFloor(true);
            return;
        }
        Host->GetInventoryComponent()->SelectQuickbarSlot(0);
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
        Test.TestFalse(TEXT("Power alone does not download the deck plan"), State->FacilityFlagIds.Contains(FJTSBMBatteryState::BasePlanFlag()));
        Place(*Panel, FVector(0,-230,105), FVector(0,26,143), Server, HostPC, Host);
        if (!Test.TestTrue(TEXT("Host selects the authored terminal with normal E targeting"), InView(Host, Panel))) { Finish(); return; }
        Press(HostPC, EKeys::E);
        Stage = EStage::Partial;
    }

    void CheckPartial()
    {
        // Cradle animations start on receipt of the device on each peer.
        if (!ClientPanel->HasAggregationOverlay() || !Panel->CanExecuteInteraction_Implementation(Host)) return;
        for (auto* Terminal : {Panel, ClientPanel})
            Test.TestTrue(TEXT("Only B1 and B2 light in the partial diagram"),
                Terminal->HasAggregationOverlay() && ShowsMap(Terminal, true)
                && Terminal->HasAggregationSource(0) && Terminal->HasAggregationSource(1) && !Terminal->HasAggregationSource(2));
        for (auto* World : {Server, Client})
        {
            const auto* State = World->GetGameState<AJTSGameState>();
            Test.TestTrue(TEXT("Dock syncs base plan without granting terrain or requiring all badges"),
                State->FacilityFlagIds.Contains(FJTSBMBatteryState::BasePlanFlag())
                && State->GetMarsBMBattery().PurchasedShopFlags == 0);
        }
        for (auto* World : {Server, Client})
        {
            int32 Notices = 0;
            for (TObjectIterator<UJTSExpeditionNoticeWidget> It; It; ++It)
                if (It->GetWorld() == World && It->IsInViewport())
                    if (const auto* Rows = Cast<UVerticalBox>(It->GetWidgetFromName(TEXT("BMShopUnlocks"))))
                    {
                        ++Notices;
                        Test.TestEqual(TEXT("One row per new product"), Rows->GetChildrenCount(), 6);
                    }
            Test.TestEqual(TEXT("Both screens receive one shop notification"), Notices, 1);
        }
        Test.TestFalse(TEXT("Partial badges block secondary activation"), Panel->CanExecuteSecondaryInteraction(Host));
        Interaction(Host)->ServerTrySecondaryInteract(Panel);
        Press(HostPC, EKeys::F);
        Stage = EStage::Fallback;
        After = Server->GetTimeSeconds() + .3;
    }

    void CheckFallback()
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("JTSBDeckPreview")))
        {
            if (auto* Target = Panel->ScreenContent->GetRenderTarget())
            {
                TArray<FColor> Pixels;
                if (Target->GameThread_GetRenderTargetResource()->ReadPixels(Pixels))
                {
                    for (auto& Pixel : Pixels) Pixel.A = 255;
                    FImageUtils::SaveImageByExtension(*(FPaths::ProjectSavedDir() / TEXT("BDeck/Terminal.png")),
                        FImageView(Pixels.GetData(), Target->SizeX, Target->SizeY));
                }
            }
        }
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
        Test.TestFalse(TEXT("Initial deck view is global"), JTSBDeckMap::IsFollowing(*Host));
        Press(HostPC,EKeys::M);
        Test.TestTrue(TEXT("M follows only the local player"), JTSBDeckMap::IsFollowing(*Host)
            && !JTSBDeckMap::IsFollowing(*Peer));
        Press(HostPC,EKeys::M);
        Test.TestFalse(TEXT("M returns to global"), JTSBDeckMap::IsFollowing(*Host));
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
        if (Preview == 0)
            Test.TestTrue(TEXT("BR opens with seal torn on both peers"), Door->bOpen && ClientDoor->bOpen
                && !Door->ExteriorSeal->IsVisible() && !ClientDoor->ExteriorSeal->IsVisible());
        if (FParse::Param(FCommandLine::Get(), TEXT("JTSBDeckPreview")) && PreviewDeck()) return;
        CheckCommunicatorRespawn();
        CheckCrewDeparture();
        Test.TestTrue(TEXT("Save after unlocking the door"), SaveTestSlot());
        Expedition->ClearFacilityFlag(Auth);
        Expedition->ClearFacilityFlag(Open);
        Expedition->ClearFacilityFlag(FJTSBMBatteryState::BasePlanFlag());
        Test.TestTrue(TEXT("Reload preserves authorization, door latch, and physical item ownership"),
            Expedition->LoadExpeditionSlot(4) && Expedition->GetSnapshot().FacilityFlagIds.Contains(Auth)
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(FJTSBMBatteryState::BasePlanFlag())
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(Open) && Expedition->GetSnapshot().AggregationDockedItems.IsEmpty());
        Finish();
    }

    void CaptureDeck(const FString& Name)
    {
        if (!FParse::Param(FCommandLine::Get(), TEXT("JTSBDeckPreview"))) return;
        const FString Folder = FPaths::ProjectSavedDir() / TEXT("BDeck");
        IFileManager::Get().MakeDirectory(*Folder, true);
        HostPC->ConsoleCommand(TEXT("JTS.Mars.Step4.AuditScreenshotWithHUD ") + Folder / (Name + TEXT(".png")));
    }

    int32 Preview = 0;
    bool PreviewDeck()
    {
        const FName Stops[] = {TEXT("Hub"), TEXT("B1"), TEXT("B2"), TEXT("B3"), TEXT("B1"), TEXT("B2"), TEXT("B3"), TEXT("Hub"), TEXT("BM"), TEXT("B2")};
        if (Preview > 0) CaptureDeck(FString::Printf(TEXT("Map%d"), Preview-1));
        if (Preview >= 4 && Preview < 7)
        {
            auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
            Battery.ReserveSeconds = 1800.f;
            const int32 First = (Preview-4)*3;
            for (int32 I = First; I < First+3; ++I)
            {
                Battery.ShopCursorIndex = I;
                Test.TestTrue(TEXT("Buy current lab module through the server shop"), Expedition->UseBMShop(Host,0,I));
            }
        }
        if (Preview >= 2 && Preview <= 9)
        {
            const JTSBDeckMap::FViewport View(*Host,FVector2D(420,410));
            Test.TestTrue(TEXT("Follow stays centered in labs and hub"), JTSBDeckMap::IsFollowing(*Host)
                && View.Point(View.Player).Equals(FVector2D(210,205),.1));
        }
        if (Preview >= UE_ARRAY_COUNT(Stops))
        {
            Test.TestFalse(TEXT("Global stays selected inside a lab"),JTSBDeckMap::IsFollowing(*Host));
            return false;
        }
        if (Preview == 1 || Preview == 9) Press(HostPC,EKeys::M);
        auto* Room = JTSBDeckMap::Zone(Server, Stops[Preview]);
        if (!Test.TestNotNull(TEXT("Chart preview stop"),Room)) return false;
        const FVector Point = Preview == 8
            ? Room->GetActorTransform().TransformPositionNoScale(FVector(96,-1800,-530))
            : Room->GetActorLocation() + Room->GetActorForwardVector()*620.;
        Host->SetActorLocationAndRotation(Point,Room->GetActorQuat(),false,nullptr,ETeleportType::TeleportPhysics);
        Host->InitializePlanetFrame();
        HostCamera->SetActorLocationAndRotation(Point + Room->GetActorUpVector()*55. + Room->GetActorForwardVector()*85.,Room->GetActorQuat());
        ++Preview;
        After = Server->GetTimeSeconds()+.42;
        return true;
    }

    void CheckCommunicatorRespawn()
    {
        auto* Hall = Find<AJTSInteriorZone>(Server, TEXT("MC_B1_Zone"));
        if (!Test.TestNotNull(TEXT("B1 death location"), Hall)) return;
        const auto Device = Host->GetInventoryComponent()->GetActiveItem();
        if (!Test.TestTrue(TEXT("Carrying stamped communicator"), Device.ItemId == EJTSItemId::PortableCommunicator
            && Device.InstanceId.IsValid() && Device.CredentialIds.Contains(Auth))) return;
        auto Respawn = [&]()
        {
            auto* Old = Host;
            Host->SetActorLocation(Hall->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
            Host->GetHealthComponent()->ApplyDamage(100000.f, nullptr, Hall, true);
            Host = Cast<AJTSCharacter>(HostPC->GetPawn());
            return Test.TestTrue(TEXT("Lethal B1 damage creates a new pawn at the ship"),
                Host && Host != Old && !Host->GetHealthComponent()->IsDead() && !Hall->Contains(Host->GetActorLocation()));
        };
        if (!Respawn()) return;
        auto* Inventory = Host->GetInventoryComponent();
        const auto Held = Inventory->GetActiveItem();
        Test.TestTrue(TEXT("Same device, slot and permits survive death"), Held.InstanceId == Device.InstanceId
            && Held.CredentialIds == Device.CredentialIds && Inventory->GetItemCount(EJTSItemId::PortableCommunicator) == 1);
        AJTSPortableCredentialDock* Empty = nullptr;
        for (TActorIterator<AJTSPortableCredentialDock> It(Server); It; ++It)
        {
            Test.TestNotEqual(TEXT("Death never duplicates the device in the ship rack"), It->GetDockedItem().InstanceId, Device.InstanceId);
            if (It->GetDockedItem().IsEmpty()) Empty = *It;
        }
        if (!Test.TestNotNull(TEXT("A real ship socket remains free"), Empty)) return;
        if (!Test.TestTrue(TEXT("Return the device to a free socket"),
            Empty && Empty->RecoverInventoryDevice(Inventory, Inventory->GetSelectedQuickbarSlot()))) return;
        if (!Respawn()) return;
        Test.TestTrue(TEXT("Death without a device leaves the original in the socket"),
            Host->GetInventoryComponent()->GetItemCount(EJTSItemId::PortableCommunicator) == 0
            && Empty->GetDockedItem().InstanceId == Device.InstanceId);
    }

    void CheckCrewDeparture()
    {
        auto* Ship = Server->GetGameState<AJTSGameState>()->GetActiveSpacecraft();
        auto* Connection = RemotePC->GetNetConnection();
        if (!Test.TestNotNull(TEXT("Shared ship"), Ship) || !Test.TestNotNull(TEXT("Remote connection"), Connection)) return;
        auto* Inventory = Remote->GetInventoryComponent();
        if (!Inventory->GetItemCount(EJTSItemId::PortableCommunicator))
        {
            for (TActorIterator<AJTSShipDockActor> It(Server); It; ++It)
                if (It->GetOwner() == Ship && It->IssueStartingCommunicator(Inventory)) break;
        }
        const int32 Slot = Inventory->GetItemSlots().IndexOfByPredicate([](const FJTSItemInstance& Item)
            { return Item.ItemId == EJTSItemId::PortableCommunicator; });
        if (!Test.TestTrue(TEXT("Guest carries a device from the rack"), Slot != INDEX_NONE)) return;
        Inventory->SelectQuickbarSlot(Slot);
        const FName Stamp(TEXT("Test.Departure"));
        Inventory->RecordActiveCredentials({Stamp});
        const auto Id = Inventory->GetItemAtSlot(Slot).InstanceId;
        if (bDriverDeparture)
        {
            if (!GuestDevice.IsValid())
            {
                GuestDevice = Id;
                auto* Hall = Find<AJTSInteriorZone>(Server, TEXT("MC_B1_Zone"));
                if (!Test.TestNotNull(TEXT("Guest B1 death location"), Hall)) return;
                auto* Old = Remote;
                Remote->SetActorLocation(Hall->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
                Remote->GetHealthComponent()->ApplyDamage(100000.f, nullptr, Hall, true);
                Remote = Cast<AJTSCharacter>(RemotePC->GetPawn());
                if (Test.TestTrue(TEXT("Guest keeps device on a new pawn"), Remote && Remote != Old
                    && Remote->GetInventoryComponent()->GetActiveItem().InstanceId == GuestDevice))
                    Stage = EStage::GuestRespawn;
                return;
            }
            Remote->SetActorLocation(Ship->GetBoardingInteractionCenter(), false, nullptr, ETeleportType::TeleportPhysics);
            if (!Test.TestTrue(TEXT("Guest pilots the shared ship"), Ship->TryBoardPlayer(Remote) && RemotePC->GetPawn() == Ship)) return;
        }
        // The remote PIE world reports this once when we deliberately drop its connection.
        Test.AddExpectedError(TEXT("UEngine::BroadcastNetworkFailure: FailureType = ConnectionLost"), EAutomationExpectedErrorFlags::Contains, 1);
        Connection->CleanUp();
        Test.TestFalse(TEXT("Remote controller logged out"), IsValid(RemotePC));
        if (!Test.TestTrue(TEXT("Ship remains without a driver or stale seat"), IsValid(Ship)
            && Ship->GetDriverPlayerState() == nullptr && Ship->GetOccupants().IsEmpty())) return;
        int32 Copies = 0;
        for (TActorIterator<AJTSPortableCredentialDock> It(Server); It; ++It)
        {
            if (It->GetDockedItem().InstanceId != Id) continue;
            ++Copies;
            Test.TestTrue(TEXT("Recovered unit visible on this ship with its stamp"), It->GetRackSlot() >= 0
                && It->GetOwner() && It->GetOwner()->GetOwner() == Ship && It->bAvailable
                && It->Device->IsVisible() && It->GetDockedItem().CredentialIds.Contains(Stamp));
        }
        Test.TestEqual(TEXT("One physical copy returned"), Copies, 1);
        if (!Test.TestTrue(TEXT("Save and reload after departure"), SaveTestSlot() && Expedition->LoadExpeditionSlot(4))) return;
        const auto& Save = Expedition->GetSnapshot();
        Test.TestEqual(TEXT("One saved copy in the ship rack"), Save.CommunicatorSlots.FilterByPredicate(
            [Id, Stamp](const auto& Item) { return Item.InstanceId == Id && Item.CredentialIds.Contains(Stamp); }).Num(), 1);
        for (const auto& Member : Save.Players)
            for (const auto& Entry : Member.ItemInventory)
                Test.TestNotEqual(TEXT("Returned device removed from saved inventory"), Entry.InstanceId, Id);
    }

    FAutomationTestBase& Test;
    bool bDriverDeparture;
    FGuid GuestDevice;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDriverDeparture, "JTS.Mars.V3Step4.DriverDeparture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FJTSDriverDeparture::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FStep4ListenServer(*this, true));
    return true;
}

#endif
