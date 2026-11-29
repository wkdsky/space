#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/LightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/WidgetComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UnrealClient.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSFloatingDamageActor.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "space/Planets/Mars/JTSBMIntakeHopper.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
void SetStacks(FJTSBMBatteryState& Battery, EJTSBMUpgrade Upgrade, int32 Count)
{
    Battery.UpgradeStacks.SetNum(int32(EJTSBMUpgrade::Count));
    Battery.UpgradeStacks[int32(Upgrade)] = Count;
}

int32 SeedForRoll(bool bCrit)
{
    for (int32 Seed = 0; Seed < 1000; ++Seed)
    {
        FRandomStream Random(Seed);
        if ((Random.FRand() < .12f) == bCrit) return Seed;
    }
    return -1;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3BMBatteryRules, "JTS.Mars.V3BM.BatteryRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3BMBatteryRules::RunTest(const FString&)
{
    FRandomStream Normal(SeedForRoll(false));
    FRandomStream Critical(SeedForRoll(true));
    FJTSBMBatteryState Battery;
    TestFalse(TEXT("Empty reserve cannot ignite"), Battery.CanIgnite());
    const auto One = Battery.Deposit(1, Normal);
    TestEqual(TEXT("Normal grant"), One.GrantedSeconds, 15.f);
    TestEqual(TEXT("Normal cue"), FJTSBMBatteryState::FormatIntake(One).ToString(), FString(TEXT("+15s")));
    const auto Two = Battery.Deposit(1, Critical);
    TestEqual(TEXT("Critical grant"), Two.GrantedSeconds, 30.f);
    TestEqual(TEXT("Critical cue"), FJTSBMBatteryState::FormatIntake(Two).ToString(), FString(TEXT("×2! +30s")));
    SetStacks(Battery, EJTSBMUpgrade::CritChance, 8);
    const auto Three = Battery.Deposit(1, Critical);
    TestEqual(TEXT("Guaranteed stacked triple"), Three.GrantedSeconds, 45.f);
    TestEqual(TEXT("Triple cue"), FJTSBMBatteryState::FormatIntake(Three).ToString(), FString(TEXT("×3! +45s")));
    SetStacks(Battery, EJTSBMUpgrade::CritChance, 4);
    FRandomStream Overflow(SeedForRoll(true));
    TestEqual(TEXT("Critical chance above 100% can roll a triple"), Battery.Deposit(1, Overflow).Multiplier, 3);
    SetStacks(Battery, EJTSBMUpgrade::CritChance, 0);
    SetStacks(Battery, EJTSBMUpgrade::BatchDepositBonus, 2);
    SetStacks(Battery, EJTSBMUpgrade::Capacity, 2);
    SetStacks(Battery, EJTSBMUpgrade::DrainRate, 2);
    Battery.ReserveSeconds = 0.f;
    Normal.Reset();
    TestEqual(TEXT("Two items do not receive the batch bonus"), Battery.Deposit(2, Normal).GrantedSeconds, 45.f);
    Normal.Reset();
    TestEqual(TEXT("Batch bonus applies at three items"), Battery.Deposit(3, Normal).GrantedSeconds, 101.25f);
    TestEqual(TEXT("Capacity scales by stack"), Battery.CapacitySeconds(), 270.f);
    TestTrue(TEXT("Drain scales multiplicatively"), FMath::IsNearlyEqual(Battery.DrainPerSecond(), .64f, UE_KINDA_SMALL_NUMBER));
    Battery.ReserveSeconds = 94.49f;
    TestFalse(TEXT("Reserve below 35% still blocks ignition"), Battery.CanIgnite());
    Battery.ReserveSeconds = 94.5f;
    TestTrue(TEXT("Exactly 35% allows ignition"), Battery.CanIgnite());
    Battery.Deposit(41, Normal);
    TestEqual(TEXT("Reserve caps at upgraded capacity"), Battery.ReserveSeconds, Battery.CapacitySeconds());
    TestTrue(TEXT("Overflow queues multiple picks while retaining XP"), Battery.PendingOffers.Num() >= 4 && Battery.XP > 0);
    for (const auto& Offer : Battery.PendingOffers)
    {
        TSet<EJTSBMUpgrade> Distinct(Offer.Choices);
        TestEqual(TEXT("Every queued level has three distinct cards"), Distinct.Num(), 3);
    }
    const int32 OfferLevel = Battery.GetOfferLevel();
    const auto Choice = Battery.PendingOffers[0].Choices[1];
    const int32 OldStacks = Battery.GetStacks(Choice);
    TestTrue(TEXT("The middle card is selectable"), Battery.SelectUpgrade(OfferLevel, 1));
    TestEqual(TEXT("Selected card stacks"), Battery.GetStacks(Choice), OldStacks + 1);
    TestFalse(TEXT("Stale concurrent press cannot consume the next offer"), Battery.SelectUpgrade(OfferLevel, 2));
    TestEqual(TEXT("Next queued offer is shown"), Battery.GetOfferLevel(), OfferLevel + 1);
    SetStacks(Battery, EJTSBMUpgrade::DrainRate, 30);
    TestEqual(TEXT("Drain has a sensible floor"), Battery.DrainPerSecond(), .2f);
    return true;
}

namespace
{
constexpr TCHAR Map[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName Solar(TEXT("Mars_Power"));
const FName MainLightTag(TEXT("MarsV3MainLight"));
const FName& Underground = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;

void AdmitDirectPIEClients(UWorld* World, ELevelTick, float)
{
    if (World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
    if (auto* Mode = World->GetAuthGameMode<AJTSGameplayGameModeBase>())
        if (const auto* Prop = FindFProperty<FBoolProperty>(AJTSGameplayGameModeBase::StaticClass(), TEXT("bRequireMatchingBuildVersion")))
            Prop->SetPropertyValue_InContainer(Mode, false);
    if (auto* State = World->GetGameState<AJTSGameState>())
    {
        State->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
        State->SetAcceptingNewPlayers(true);
    }
}

// Direct-map audit sessions use temporary play settings and bypass normal lobby admission.
FDelegateHandle AuditAdmission;
TStrongObjectPtr<ULevelEditorPlaySettings> AuditPlaySettings;
FAutoConsoleCommandWithWorldAndArgs SetAuditAdmission(TEXT("JTS.Mars.BM.AuditAdmission"),
    TEXT("1 starts a two-player BM editor audit; 0 closes direct-map admission."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        FWorldDelegates::OnWorldTickStart.Remove(AuditAdmission);
        if (Args.Num() == 1 && Args[0] == TEXT("1") && World && World->WorldType == EWorldType::Editor && !GEditor->PlayWorld)
        {
            AuditAdmission = FWorldDelegates::OnWorldTickStart.AddStatic(AdmitDirectPIEClients);
            AuditPlaySettings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            AuditPlaySettings->SetPlayNetMode(PIE_ListenServer);
            AuditPlaySettings->SetPlayNumberOfClients(2);
            AuditPlaySettings->SetRunUnderOneProcess(true);
            AuditPlaySettings->SetClientWindowSize(FIntPoint(1600, 900));
            AuditPlaySettings->NewWindowWidth = 1600;
            AuditPlaySettings->NewWindowHeight = 900;
            AuditPlaySettings->bLaunchSeparateServer = false;
            FRequestPlaySessionParams Request;
            Request.EditorPlaySettings = AuditPlaySettings.Get();
            Request.GlobalMapOverride = Map;
            Request.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Request);
        }
        else
        {
            AuditAdmission.Reset();
            if (World && World->WorldType == EWorldType::Editor) AuditPlaySettings.Reset();
            if (World && World->WorldType == EWorldType::PIE && World->GetNetMode() == NM_ListenServer)
                if (auto* State = World->GetGameState<AJTSGameState>())
                {
                    State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
                    State->SetAcceptingNewPlayers(false);
                }
        }
    }));

FAutoConsoleCommandWithWorldAndArgs ClearAuditLoadouts(TEXT("JTS.Mars.BM.AuditClearLoadouts"),
    TEXT("Clear the direct-map test players' starter inventory in authority PIE."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() == NM_Client) return;
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
            if (auto* Character = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr))
                Character->GetInventoryComponent()->RestoreItems({}, 0);
    }));

// Read the specified world's presented viewport. The global Shot command races between in-process PIE windows.
FAutoConsoleCommandWithWorldAndArgs CaptureAuditViewport(TEXT("JTS.Mars.BM.AuditScreenshot"),
    TEXT("Capture the calling server or client PIE viewport to a PNG."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
        auto* Client = World->GetGameViewport();
        if (!Client || !Client->Viewport) return;
        const FIntPoint Size = Client->Viewport->GetSizeXY();
        TArray<FColor> Pixels;
        if (Size.X <= 0 || Size.Y <= 0 || !Client->Viewport->ReadPixels(Pixels)) return;
        for (FColor& Pixel : Pixels) Pixel.A = 255;
        FImageUtils::SaveImageByExtension(*Args[0], FImageView(Pixels.GetData(), Size.X, Size.Y));
    }));

template <class T>
T* Find(UWorld* World, FStringView Label)
{
    for (TActorIterator<T> It(World); It; ++It)
        if (It->GetActorLabel() == Label) return *It;
    return nullptr;
}

bool AreAllLights(UWorld* World, bool bVisible)
{
    int32 Count = 0;
    for (TActorIterator<ALight> It(World); It; ++It)
        if (It->ActorHasTag(MainLightTag))
        {
            if (It->GetLightComponent()->IsVisible() != bVisible) return false;
            ++Count;
        }
    return Count == 48;
}

class FBMListenServer final : public IAutomationLatentCommand
{
public:
    explicit FBMListenServer(FAutomationTestBase& InTest)
        : Test(InTest), Prefix(TEXT("MarsV3BM_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)) {}

    ~FBMListenServer() override
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        UGameplayStatics::DeleteGameInSlot(Prefix + TEXT("_04"), 0);
        if (Settings)
        {
            auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
            Defaults->SaveSlotPrefix = OriginalPrefix;
            Defaults->SaveSlotName = OriginalName;
        }
    }

    bool Update() override
    {
        if (!Settings) { Start(); return false; }
        if (Stage == EStage::Done) return !GEditor->PlayWorld;
        if (FPlatformTime::Seconds() >= Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Mars BM PIE timed out at stage %d"), int32(Stage)));
            Finish();
            return false;
        }
        switch (Stage)
        {
        case EStage::Connect: Connect(); break;
        case EStage::Outside: CheckOutside(); break;
        case EStage::Intake: CheckIntake(); break;
        case EStage::Choice: CheckChoice(); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Turn: CheckTurner(); break;
        case EStage::Depleted: CheckDepleted(); break;
        default: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, Outside, Intake, Choice, Powered, Turn, Depleted, Done };

    void Start()
    {
        auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
        OriginalPrefix = Defaults->SaveSlotPrefix;
        OriginalName = Defaults->SaveSlotName;
        Defaults->SaveSlotPrefix = Defaults->SaveSlotName = Prefix;
        Admission = FWorldDelegates::OnWorldTickStart.AddStatic(AdmitDirectPIEClients);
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
        Deadline = FPlatformTime::Seconds() + 105.;
    }

    void Finish() { Stage = EStage::Done; GEditor->RequestEndPlayMap(); }

    void Place(AJTSCharacter& Pawn, const AActor& Device, FVector Offset)
    {
        Pawn.SetActorLocationAndRotation(Device.GetActorTransform().TransformPositionNoScale(Offset),
            Device.GetActorRotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Pawn.GetCharacterMovement()->DisableMovement();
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
        if (!Server || !Client || !Client->GetFirstPlayerController() || !Client->GetGameState<AJTSGameState>()) return;
        auto* State = Server->GetGameState<AJTSGameState>();
        auto* HostPC = Server->GetFirstPlayerController();
        if (!State || !HostPC) return;
        if (auto* Ship = State->GetActiveSpacecraft()) Ship->TryDisembarkPlayerForController(HostPC);
        Host = Cast<AJTSCharacter>(HostPC->GetPawn());
        Peer = Cast<AJTSCharacter>(Client->GetFirstPlayerController()->GetPawn());
        if (!Host || Host->IsBoarded() || !Peer) return;

        Island = Find<AJTSBMControlIsland>(Server, TEXT("MC_V3_BM_ControlIsland"));
        PeerIsland = Find<AJTSBMControlIsland>(Client, TEXT("MC_V3_BM_ControlIsland"));
        Hopper = Find<AJTSBMIntakeHopper>(Server, TEXT("MC_V3_BM_Intake_01"));
        Turner = Find<AJTSWindrowTurner>(Server, TEXT("MC_MVP_BM_Turner_03"));
        Power = Find<AJTSBMPanelButton>(Server, TEXT("MC_V3_BM_PowerButton_1"));
        Choice = Find<AJTSBMPanelButton>(Server, TEXT("MC_V3_BM_UpgradeButton_2"));
        PeerChoice = Find<AJTSBMPanelButton>(Client, TEXT("MC_V3_BM_UpgradeButton_2"));
        if (!Island || !PeerIsland || !Hopper || !Turner || !Power || !Choice || !PeerChoice) return;
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
        State->SetAcceptingNewPlayers(false);
        Expedition = Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars v3 BM automation"));
        Expedition->SetCurrentMap(Map);
        auto* PeerExpedition = Client->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        Test.TestFalse(TEXT("Remote client cannot ignite BM"), PeerExpedition->TryIgniteMarsBMBattery());
        Test.TestFalse(TEXT("Remote client cannot select BM upgrades"), PeerExpedition->TrySelectMarsBMUpgrade(1, 0));
        Test.TestTrue(TEXT("All 48 lights initially dark"), AreAllLights(Server, false) && AreAllLights(Client, false));
        Test.TestTrue(TEXT("Island provides four main panels and two subscreens"), Island->MainScreens.Num() == 4
            && Island->UpgradeScreen->GetUserWidgetObject() && Island->StatsScreen->GetUserWidgetObject());
        int32 Buttons = 0, Hoppers = 0;
        for (TActorIterator<AJTSBMPanelButton> It(Server); It; ++It) if (It->Island == Island && It->ChoiceIndex >= 0) ++Buttons;
        for (TActorIterator<AJTSBMIntakeHopper> It(Server); It; ++It) ++Hoppers;
        Test.TestEqual(TEXT("Three physical card buttons"), Buttons, 3);
        Test.TestEqual(TEXT("Six intake hoppers"), Hoppers, 6);
        Expedition->SetFacilityFlag(Solar);
        Place(*Host, *Power, FVector(100, 0, -17));
        Test.TestFalse(TEXT("Physical E button blocks red zone"), Power->CanExecuteInteraction_Implementation(Host));
        auto* Inventory = Host->GetInventoryComponent();
        Inventory->RestoreItems({}, 0);
        if (!Test.TestTrue(TEXT("Carry Vermicake"), Inventory->TryAddItemById(EJTSItemId::Vermicake, 1)))
        {
            Finish();
            return;
        }
        Place(*Host, *Hopper, FVector(201, 0, 88));
        After = Server->GetTimeSeconds() + .3;
        Stage = EStage::Outside;
    }

    void CheckOutside()
    {
        if (Server->GetTimeSeconds() < After) return;
        Test.TestEqual(TEXT("Outside two metres keeps inventory"), Host->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake), 1);
        Place(*Host, *Hopper, FVector(199, 0, 88));
        Stage = EStage::Intake;
    }

    void CheckIntake()
    {
        if (Host->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        Test.TestTrue(TEXT("Solar-only hopper deposits normal or critical seconds"), Battery.ReserveSeconds == 15.f || Battery.ReserveSeconds == 30.f);
        Test.TestEqual(TEXT("Auto-intake earns XP without E"), Battery.XP, 15);
        Test.TestTrue(TEXT("Automatic intake creates a local world popup"), bool(TActorIterator<AJTSFloatingDamageActor>(Server)));
        Test.TestTrue(TEXT("Fill enough to produce several offers"), Host->GetInventoryComponent()->TryAddItemById(EJTSItemId::Vermicake, 14));
        Stage = EStage::Choice;
    }

    void CheckChoice()
    {
        const auto Battery = Island->GetBattery();
        if (Battery.GetOfferLevel() == 0 || PeerIsland->GetBattery().GetOfferLevel() != Battery.GetOfferLevel()) return;
        Test.TestTrue(TEXT("Pending offers with three distinct cards replicate"), Battery.PendingOffers.Num() >= 2
            && PeerIsland->GetBattery().PendingOffers[0].Choices == Battery.PendingOffers[0].Choices);
        Chosen = Battery.PendingOffers[0].Choices[1];
        SelectedOffer = Battery.GetOfferLevel();
        Place(*Host, *Choice, FVector(115, 0, -15));
        Test.TestTrue(TEXT("Physical yellow button can be pressed"), Choice->CanExecuteInteraction_Implementation(Host));
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryBMUpgrade(Choice, SelectedOffer);
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryBMUpgrade(Choice, SelectedOffer);
        Test.TestEqual(TEXT("Server consumes one offer even if two commands race"), Island->GetBattery().GetOfferLevel(), SelectedOffer + 1);
        Test.TestEqual(TEXT("Team stats reflect the acquired stack"), Island->GetBattery().GetStacks(Chosen), 1);
        Place(*Host, *Power, FVector(120, 0, -15));
        Test.TestTrue(TEXT("Power button is available with >35% reserve"), Power->CanExecuteInteraction_Implementation(Host));
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(Power);
        Test.TestTrue(TEXT("Power button lights all 48 server lights immediately"), AreAllLights(Server, true));
        Stage = EStage::Powered;
    }

    void CheckPowered()
    {
        const auto ServerBattery = Island->GetBattery();
        const auto ClientBattery = PeerIsland->GetBattery();
        if (!ClientBattery.bPowered || ClientBattery.GetStacks(Chosen) != 1 || !AreAllLights(Client, true)) return;
        Test.TestTrue(TEXT("Client countdown tracks server"), FMath::IsNearlyEqual(Island->GetCountdownSeconds(), PeerIsland->GetCountdownSeconds(), .5f));
        Test.TestTrue(TEXT("Active snapshot saves"), Expedition->SaveNow());
        const auto Saved = Expedition->GetSnapshot().MarsBMBattery;
        Expedition->GetMutableSnapshot().MarsBMBattery = {};
        Expedition->ClearFacilityFlag(Underground);
        Test.TestTrue(TEXT("Serialized snapshot reloads"), Expedition->LoadExpeditionSlot(4));
        const auto& Restored = Expedition->GetSnapshot().MarsBMBattery;
        Test.TestEqual(TEXT("Save restores exact reserve seconds"), Restored.ReserveSeconds, Saved.ReserveSeconds);
        Test.TestEqual(TEXT("Save restores reserve ratio"), Restored.ReserveRatio(), Saved.ReserveRatio());
        Test.TestTrue(TEXT("Save restores powered state, XP, pending picks and stacks"), Restored.bPowered
            && Restored.Level == Saved.Level && Restored.XP == Saved.XP && Restored.UpgradeStacks == Saved.UpgradeStacks
            && Restored.PendingOffers.Num() == Saved.PendingOffers.Num()
            && Restored.PendingOffers[0].Choices == Saved.PendingOffers[0].Choices
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(Underground));

        auto& Live = Expedition->GetMutableSnapshot().MarsBMBattery;
        Live.ReserveSeconds = 1.5f;
        SetStacks(Live, EJTSBMUpgrade::TurnerSpeed, 2);
        SetStacks(Live, EJTSBMUpgrade::ExtraDropChance, 3);
        SetStacks(Live, EJTSBMUpgrade::TurnerShockStun, 1);
        Expedition->SyncProgression();
        Test.TestTrue(TEXT("Operating below 35% stays lit until zero"), AreAllLights(Server, true));
        Test.TestTrue(TEXT("Turner speed uses stacked team upgrade"),
            FMath::IsNearlyEqual(Turner->GetEffectiveTravelSpeed(), Turner->TravelSpeed * 1.6f));
        Stage = EStage::Turn;
    }

    void CheckTurner()
    {
        if (Island->GetBattery().bPowered) return;
        Test.TestTrue(TEXT("Server lights clear at depletion"), AreAllLights(Server, false));

        // Use a short copy of a live lane to exercise both physical endpoints at gameplay speed.
        const FTransform Track = Turner->GetActorTransform();
        auto* Copy = Server->SpawnActorDeferred<AJTSWindrowTurner>(AJTSWindrowTurner::StaticClass(), Track);
        Copy->Bed = Turner->Bed;
        Copy->bWalkBehind = Copy->bBidirectional = Copy->bUseHeadlight = true;
        Copy->ExcavatedItem = EJTSItemId::Vermicake;
        Copy->TravelLength = 100;
        Copy->TravelSpeed = 200;
        Copy->HandleOffset = FVector(138, 0, 49);
        Copy->FinishSpawning(Track);
        CheckLane = Copy;
        OriginalOrientation = Copy->GetActorQuat();
        Place(*Host, *Copy, FVector(157, 0, 35));
        Test.TestTrue(TEXT("Front handle labels the start travel limit"), Copy->CanInteract_Implementation(Host)
            && !Copy->CanExecuteInteraction_Implementation(Host));
        Place(*Host, *Copy, FVector(-157, 0, 35));
        Copy->Interact_Implementation(Host);
        Test.TestTrue(TEXT("Rear handle grabs under solar alone and aims lamp along track"), Copy->GetOperator() == Host
            && Copy->Headlight->IsVisible() && Copy->Headlight->GetForwardVector().Dot(Copy->GetActorForwardVector()) > .9);
        auto* Worm = Server->SpawnActor<AJTSPlanetSurfaceCreature>(Copy->GetActorLocation() + Copy->GetActorRightVector() * 184., Track.Rotator());
        auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
        Tactics->Tactic = EJTSCreatureTactic::BurrowBite;
        Tactics->Posture = EJTSCreaturePosture::Attack;
        Test.TestTrue(TEXT("Electrified turner stuns a jamming worm"), !Copy->TryJam(Worm)
            && Tactics->Posture == EJTSCreaturePosture::Stunned && !Copy->bJammed);
        Worm->Destroy();
        Stage = EStage::Depleted;
    }

    void CheckDepleted()
    {
        if (CheckLane->GetOperator())
        {
            Place(*Host, *CheckLane, FVector(bReturning ? 130 : -130, 0, 35));
            Host->GetCharacterMovement()->Velocity = CheckLane->GetActorForwardVector() * (bReturning ? -160. : 160.);
            return;
        }
        Test.TestTrue(TEXT("Travel limit never turns the machine around"), CheckLane->GetActorQuat().Equals(OriginalOrientation));
        if (!bReturning)
        {
            Place(*Host, *CheckLane, FVector(-157, 0, 35));
            Test.TestTrue(TEXT("Rear handle blocks at the far end"), !CheckLane->CanExecuteInteraction_Implementation(Host));
            int32 Drops = 0;
            for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
                if (It->GetOwner() == CheckLane && It->GetItemInstance().ItemId == EJTSItemId::Vermicake) ++Drops;
            Test.TestTrue(TEXT("Solar-only excavation and stacked drop bonus spawn multiple Vermicake"), Drops >= 2);
            Place(*Host, *CheckLane, FVector(157, 0, 35));
            CheckLane->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Opposite handle immediately reverses the light and travel"), CheckLane->GetOperator() == Host
                && CheckLane->Headlight->GetForwardVector().Dot(CheckLane->GetActorForwardVector()) < -.9);
            bReturning = true;
            return;
        }
        Place(*Host, *CheckLane, FVector(157, 0, 35));
        Test.TestTrue(TEXT("Front handle blocks again at the original end"), !CheckLane->CanExecuteInteraction_Implementation(Host));
        Test.TestTrue(TEXT("Client lights also extinguish"), !PeerIsland->GetBattery().bPowered && AreAllLights(Client, false));
        Finish();
    }

    FAutomationTestBase& Test;
    FString Prefix, OriginalPrefix, OriginalName;
    FDelegateHandle Admission;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    UWorld *Server = nullptr, *Client = nullptr;
    AJTSCharacter *Host = nullptr, *Peer = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    AJTSBMControlIsland *Island = nullptr, *PeerIsland = nullptr;
    AJTSBMIntakeHopper* Hopper = nullptr;
    AJTSWindrowTurner *Turner = nullptr, *CheckLane = nullptr;
    AJTSBMPanelButton *Power = nullptr, *Choice = nullptr, *PeerChoice = nullptr;
    EJTSBMUpgrade Chosen = EJTSBMUpgrade::Count;
    int32 SelectedOffer = 0;
    double Deadline = 0, After = 0;
    FQuat OriginalOrientation;
    bool bReturning = false;
    EStage Stage = EStage::Connect;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3BMListenServer, "JTS.Mars.V3BM.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3BMListenServer::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FBMListenServer(*this));
    return true;
}

#endif
