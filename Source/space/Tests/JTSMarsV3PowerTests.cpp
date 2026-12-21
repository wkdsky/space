#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/LightComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PointLightComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/Light.h"
#include "Engine/LocalFogVolume.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UObject/UnrealType.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/World/Facility/JTSFacilityLightingGroup.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/World/Facility/JTSPhysicalElevator.h"

namespace
{
constexpr TCHAR SpaceWorldMap[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName SolarPower(TEXT("Mars_Power"));
const FName BRAuthorized(TEXT("Mars_BR_Authorized"));
const FName MainLightTag(TEXT("MarsV3MainLight"));
const FName EmergencyLightTag(TEXT("MarsBDeckEmergencyLight"));
const FName& BMPower = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;

template<class T>
T* Find(UWorld* World, const FString& Label)
{
    for (TActorIterator<T> It(World); It; ++It)
        if (It->GetActorLabel() == Label) return *It;
    return nullptr;
}

struct FMarsPowerView
{
    TArray<const ULightComponent*> MainLights, EmergencyLights;
    TSet<const ULightComponent*> DeferredLights;
    TArray<AJTSGreenhouseLightZone*> Zones;
    TArray<AJTSInsectTrap*> Traps;
    AJTSAutomaticAccessDoor* ColdDoor = nullptr;
    AJTSFacilityHazard* Fog = nullptr;
    const ULightComponent* ColdLamp = nullptr;

    bool Gather(UWorld* World)
    {
        *this = {};
        if (const auto* Circuit = Find<AJTSFacilityLightingGroup>(World, TEXT("MC_V3_BM_MainLightingCircuit")))
            for (const auto& Light : Circuit->MediumPowerFixtures.Lights)
                if (IsValid(Light)) DeferredLights.Add(Light->GetLightComponent());
        for (TActorIterator<ALight> It(World); It; ++It)
        {
            if (It->ActorHasTag(MainLightTag)) MainLights.Add(It->GetLightComponent());
            if (It->ActorHasTag(EmergencyLightTag)) EmergencyLights.Add(It->GetLightComponent());
        }
        for (TActorIterator<AJTSGreenhouseLightZone> It(World); It; ++It) Zones.Add(*It);
        for (TActorIterator<AJTSInsectTrap> It(World); It; ++It) Traps.Add(*It);
        ColdDoor = Find<AJTSAutomaticAccessDoor>(World, TEXT("MC_MVP_B2_ColdDoor"));
        Fog = Find<AJTSFacilityHazard>(World, TEXT("MC_B1_Spores"));
        if (const auto* Light = Find<ALight>(World, TEXT("MC_V3_B2_ColdStorageLight")))
            ColdLamp = Light->GetLightComponent();
        return !MainLights.IsEmpty() && !EmergencyLights.IsEmpty() && Zones.Num() == 6 && Traps.Num() == 4
            && ColdDoor && Fog && ColdLamp && !Fog->SporeFogVolumes.IsEmpty();
    }

    bool HasMains(bool bExpected) const
    {
        return !MainLights.ContainsByPredicate([=](auto* Light) { return Light->IsVisible() != bExpected; });
    }

    bool HasEmergency(bool bExpected) const
    {
        return !EmergencyLights.ContainsByPredicate([=](auto* Light) { return Light->IsVisible() != bExpected; });
    }

    bool HasLowLighting() const
    {
        return !DeferredLights.IsEmpty() && !MainLights.ContainsByPredicate([this](auto* Light)
            { return Light->IsVisible() == DeferredLights.Contains(Light); });
    }

    TArray<float> Intensities() const
    {
        TArray<float> Values;
        for (const auto* Light : MainLights) Values.Add(Light->Intensity);
        return Values;
    }

    bool Matches(bool bPower, bool bRestarted) const
    {
        const bool bAux = bPower && bRestarted;
        const bool bZoneLit = Zones.ContainsByPredicate([](auto* Zone) { return Zone->bLit && Zone->Light->IsVisible(); });
        return HasMains(bPower)
            && HasEmergency(!bPower)
            && bZoneLit == bPower
            && !Zones.ContainsByPredicate([](auto* Zone) { return Zone->bLit != Zone->Light->IsVisible(); })
            && !Traps.ContainsByPredicate([=](auto* Trap) { return Trap->bActive != bAux || Trap->Light->IsVisible() != bAux; })
            && ColdDoor->bAuthorized == (bPower && ColdDoor->GetWorld()->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(ColdDoor->UnlockedFlag)) && ColdLamp->IsVisible() == bAux
            && Fog->bFogCleared == bAux
            && !Fog->SporeFogVolumes.ContainsByPredicate([=](const auto& FogVolume)
                { return !FogVolume || FogVolume->GetComponent()->IsVisible() == bAux; });
    }
};

class FMarsPowerPIE final : public IAutomationLatentCommand
{
public:
    explicit FMarsPowerPIE(FAutomationTestBase& InTest)
        : Test(InTest), SavePrefix(TEXT("MarsV3Power_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)) {}

    ~FMarsPowerPIE() override
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        UGameplayStatics::DeleteGameInSlot(SavePrefix + TEXT("_04"), 0);
        if (Settings)
        {
            auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
            Defaults->SaveSlotPrefix = OriginalSavePrefix;
            Defaults->SaveSlotName = OriginalSaveName;
        }
    }

    bool Update() override
    {
        if (!Settings)
        {
            StartPIE();
            return false;
        }
        if (Stage == EStage::Finish) return GEditor->PlayWorld == nullptr;
        if (FPlatformTime::Seconds() >= Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Mars power PIE timed out at stage %d (terminal %d)"), int32(Stage), Wing));
            Finish();
            return false;
        }
        switch (Stage)
        {
        case EStage::Connect: Connect(); break;
        case EStage::Low: CheckLow(); break;
        case EStage::Medium: CheckMedium(); break;
        case EStage::PoweredBeforeRestart: CheckPoweredBeforeRestart(); break;
        case EStage::StepDown: CheckStepDown(); break;
        case EStage::Baseline: CheckBaseline(); break;
        case EStage::HeatB3: HeatB3(); break;
        case EStage::Read: ReadTerminal(); break;
        case EStage::Access: CheckLabAccess(); break;
        case EStage::Restarted: CheckRestarted(); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Restored: CheckRestored(); break;
        case EStage::Depleted: CheckDepleted(); break;
        case EStage::Egress: CheckColdEgress(); break;
        case EStage::Finish: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, Low, Medium, PoweredBeforeRestart, StepDown, Baseline, HeatB3, Read, Access, Restarted, Powered, Restored, Depleted, Egress, Finish };

    void StartPIE()
    {
        auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
        OriginalSavePrefix = Defaults->SaveSlotPrefix;
        OriginalSaveName = Defaults->SaveSlotName;
        Defaults->SaveSlotPrefix = Defaults->SaveSlotName = SavePrefix;
        Admission = FWorldDelegates::OnWorldTickStart.AddLambda([](UWorld* World, ELevelTick, float)
        {
            if (World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
            // Loading the destination directly skips the lobby admission normally performed before travel.
            if (auto* Mode = World->GetAuthGameMode<AJTSGameplayGameModeBase>())
                if (const auto* Property = FindFProperty<FBoolProperty>(AJTSGameplayGameModeBase::StaticClass(), TEXT("bRequireMatchingBuildVersion")))
                    Property->SetPropertyValue_InContainer(Mode, false);
            if (auto* State = World->GetGameState<AJTSGameState>())
            {
                State->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
                State->SetAcceptingNewPlayers(true);
            }
        });
        Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
        Settings->SetPlayNetMode(PIE_ListenServer);
        Settings->SetPlayNumberOfClients(2);
        Settings->SetRunUnderOneProcess(true);
        Settings->bLaunchSeparateServer = false;
        Settings->EnableGameSound = false;
        FRequestPlaySessionParams Request;
        Request.EditorPlaySettings = Settings.Get();
        Request.GlobalMapOverride = SpaceWorldMap;
        Request.bAllowOnlineSubsystem = false;
        GEditor->RequestPlaySession(Request);
        Deadline = FPlatformTime::Seconds() + 135.;
    }

    void Finish()
    {
        Stage = EStage::Finish;
        GEditor->RequestEndPlayMap();
    }

    void Place(FVector Position, FRotator Rotation)
    {
        Host->SetActorLocationAndRotation(Position, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
        Host->GetCharacterMovement()->DisableMovement();
    }

    void Near(const AActor& Actor, FVector Offset = FVector(120, 0, 100))
    {
        Place(Actor.GetActorTransform().TransformPositionNoScale(Offset), Actor.GetActorRotation());
    }

    bool ClientHas(FName Id) const { return Client->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(Id); }

    void SetCharge(EJTSBMCapacityStage Capacity, float Ratio)
    {
        auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
        Battery.CapacityStage = Capacity;
        Battery.ReserveSeconds = Battery.CapacitySeconds() * Ratio;
        Expedition->SyncProgression();
        SampleAfter = Server->GetTimeSeconds() + 1.;
    }

    bool BothPeersAt(EJTSBMLightingTier Tier) const
    {
        return Server->GetTimeSeconds() >= SampleAfter && ClientHas(BMPower)
            && Server->GetGameState<AJTSGameState>()->GetMarsBMLightingTier() == Tier
            && Client->GetGameState<AJTSGameState>()->GetMarsBMLightingTier() == Tier;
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
        if (!Server || !Client || !Client->GetFirstPlayerController()
            || !Client->GetFirstPlayerController()->GetPawn() || !Client->GetGameState<AJTSGameState>()) return;
        auto* State = Server->GetGameState<AJTSGameState>();
        if (!State || !Server->GetFirstPlayerController()) return;
        Host = Cast<AJTSCharacter>(Server->GetFirstPlayerController()->GetPawn());
        if (auto* Ship = State->GetActiveSpacecraft()) Ship->TryDisembarkPlayerForController(Server->GetFirstPlayerController());
        Host = Cast<AJTSCharacter>(Server->GetFirstPlayerController()->GetPawn());
        if (!Host || Host->IsBoarded()) return;
        if (!ServerView.Gather(Server) || !ClientView.Gather(Client)) return;

        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
        State->SetAcceptingNewPlayers(false);
        Expedition = Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        auto* PeerExpedition = Client->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        Test.TestFalse(TEXT("A remote client cannot grant BM power"), PeerExpedition->SetFacilityFlag(BMPower));
        Test.TestTrue(TEXT("Server and client start with emergency lighting"), ServerView.Matches(false, false)
            && ClientView.Matches(false, false));
        Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars v3 power automation"));
        Expedition->SetCurrentMap(SpaceWorldMap);
        Expedition->SetFacilityFlag(SolarPower);
        Test.TestTrue(TEXT("Solar alone leaves the main circuit dark"), ServerView.HasMains(false));
        SetCharge(EJTSBMCapacityStage::Starting, .28f);
        Test.TestTrue(TEXT("BM ignites on the starting capacity segment"), Expedition->TryIgniteMarsBMBattery());
        Test.TestTrue(TEXT("The main and emergency circuits are dark at the start of ignition"),
            ServerView.HasMains(false) && ServerView.HasEmergency(false));
        Stage = EStage::Low;
    }

    void CheckLow()
    {
        bSawStaggeredStartup |= !ServerView.HasLowLighting() && !ServerView.HasMains(false);
        if (!BothPeersAt(EJTSBMLightingTier::Low) || !ServerView.HasLowLighting() || !ClientView.HasLowLighting()) return;
        Test.TestTrue(TEXT("The low tier disables the same authored fixtures on both peers"),
            ServerView.DeferredLights.Num() == 12 && ClientView.DeferredLights.Num() == 12
            && ServerView.HasEmergency(false) && ClientView.HasEmergency(false));
        LowIntensities = ServerView.Intensities();
        SetCharge(EJTSBMCapacityStage::Medium, .62f);
        Stage = EStage::Medium;
    }

    void CheckMedium()
    {
        if (!BothPeersAt(EJTSBMLightingTier::Medium) || !ServerView.HasMains(true) || !ClientView.HasMains(true)) return;
        MediumIntensities = ServerView.Intensities();
        SetCharge(EJTSBMCapacityStage::Full, .99f);
        Stage = EStage::PoweredBeforeRestart;
    }

    void CheckPoweredBeforeRestart()
    {
        if (!BothPeersAt(EJTSBMLightingTier::Full) || !ServerView.Matches(true, false) || !ClientView.Matches(true, false)) return;
        Test.TestTrue(TEXT("Main banks energize in sequence before both peers reach full power"), bSawStaggeredStartup);
        Test.TestTrue(TEXT("Each stage has the intended output relative to the original authored brightness"),
            VerifyBrightness());
        if (auto* Switch = Find<AJTSLightSwitchBox>(Server, TEXT("MC_MVP_B2_Switch_0")))
        {
            Near(*Switch, FVector(0, 120, -15));
            const bool bLit = Switch->Zone && Switch->Zone->bLit;
            Switch->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Powered switch toggles its ceiling zone"),
                Switch->Zone && Switch->Zone->bLit != bLit);
        }
        auto* Door = ServerView.ColdDoor;
        Near(*Door, Door->DetectionCenter + FVector(115, 0, 0));
        Test.TestFalse(TEXT("B2 entry waits for a button press"), Door->bAuthorized);
        Door->Interact_Implementation(Host);
        Test.TestTrue(TEXT("BM power permits B2 entry without a restart"), Door->bAuthorized && Door->bOpen);
        SetCharge(EJTSBMCapacityStage::Full, .803f);
        Stage = EStage::StepDown;
    }

    bool VerifyBrightness() const
    {
        const auto* Circuit = Find<AJTSFacilityLightingGroup>(Server, TEXT("MC_V3_BM_MainLightingCircuit"));
        if (!Circuit || Circuit->FullPowerBrightness <= 0.f) return false;
        const auto Full = ServerView.Intensities();
        for (int32 Index = 0; Index < Full.Num(); ++Index)
        {
            const bool bDeferred = ServerView.DeferredLights.Contains(ServerView.MainLights[Index]);
            const float ExpectedLow = (bDeferred ? Circuit->LowPowerBrightness.Y : Circuit->LowPowerBrightness.X)
                / Circuit->FullPowerBrightness;
            const float ExpectedMedium = (bDeferred ? Circuit->MediumPowerBrightness.Y : Circuit->MediumPowerBrightness.X)
                / Circuit->FullPowerBrightness;
            if (Full[Index] <= 0.f || !FMath::IsNearlyEqual(LowIntensities[Index] / Full[Index], ExpectedLow, .02f)
                || !FMath::IsNearlyEqual(MediumIntensities[Index] / Full[Index], ExpectedMedium, .02f)) return false;
        }
        return true;
    }

    void CheckStepDown()
    {
        if (!BothPeersAt(EJTSBMLightingTier::Medium)) return;
        Test.TestTrue(TEXT("Falling below 80 percent keeps all lamps on at medium output"),
            ServerView.HasMains(true) && ClientView.HasMains(true));
        Expedition->ClearFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Main lights cut immediately and the emergency circuit waits"),
            ServerView.HasMains(false) && ServerView.HasEmergency(false));
        Stage = EStage::Baseline;
    }

    void CheckBaseline()
    {
        if (ClientHas(BMPower) || !ClientHas(SolarPower) || !ClientView.Matches(false, false)) return;
        const auto* Lift = Find<AJTSPhysicalElevatorButton>(Server, TEXT("MC_Station_Elevator"));
        auto* WorkLight = Find<AJTSWorkLight>(Server, TEXT("MC_MVP_B1_WorkLight_1"));
        auto* Switch = Find<AJTSLightSwitchBox>(Server, TEXT("MC_MVP_B2_Switch_0"));
        Turners.Reset();
        for (TActorIterator<AJTSWindrowTurner> It(Server); It; ++It)
            if (It->GetActorLabel().Contains(TEXT("_BM_"))) Turners.Add(*It);
        if (!Test.TestTrue(TEXT("Solar-only actors are present"), Lift && WorkLight && Switch && !Turners.IsEmpty()))
        {
            Finish();
            return;
        }
        Near(*Lift);
        Test.TestTrue(TEXT("Solar alone operates the central elevator"), Lift->CanExecuteInteraction_Implementation(Host));
        Near(*WorkLight, FVector(105, 0, 75));
        WorkLight->Interact_Implementation(Host);
        Test.TestTrue(TEXT("B1 work light activates during blackout"), WorkLight->bActive);
        for (auto* Turner : Turners)
        {
            const FVector WorkingHandle = Turner->bBidirectional
                ? FVector(-Turner->HandleOffset.X - 20, -Turner->HandleOffset.Y, Turner->HandleOffset.Z)
                : Turner->HandleOffset - FVector(90, 0, 0);
            Near(*Turner, WorkingHandle);
            Test.TestTrue(TEXT("Solar power leaves the opening infestation blocking the BM turner"),
                Turner->bJammed && !Turner->CanGrab(Host) && !Turner->InitialObstructions.IsEmpty());
        }
        Test.TestTrue(TEXT("Blackout control switch rejects interaction and shows a BM power prompt"),
            !Switch->CanExecuteInteraction_Implementation(Host) && Switch->GetInteractionPrompt_Implementation(Host).ToString().Contains(TEXT("BM")));

        for (const TCHAR* Name : {TEXT("B1"), TEXT("B2"), TEXT("B3")})
            Terminals.Add(Find<AJTSControlTerminal>(Server, FString::Printf(TEXT("MC_%s_ControlTerminal"), Name)));
        if (Terminals.Contains(nullptr))
        {
            Test.AddError(TEXT("A solar-only terminal is missing"));
            Finish();
            return;
        }
        const auto* Aggregation = Find<AJTSControlTerminal>(Server, TEXT("MC_BM_ControlTerminal"));
        Test.TestTrue(TEXT("Solar alone powers the undocked BM aggregation console"),
            Aggregation && Aggregation->bAggregationTerminal && Aggregation->Conditions->IsSatisfied()
            && !Aggregation->IsAggregationScreenOn());
        Bridge = Find<AJTSB3Bridge>(Server, TEXT("MC_B3MVP_Bridge"));
        if (!Bridge || Bridge->HeatingValves.Num() != 4)
        {
            Test.AddError(TEXT("B3 bridge or the four heating valves are missing"));
            Finish();
            return;
        }
        Stage = EStage::HeatB3;
    }

    void HeatB3()
    {
        if (Bridge->HeatingValves.IsValidIndex(HeatingValveIndex))
        {
            auto* Valve = Bridge->HeatingValves[HeatingValveIndex].Get();
            if (!bHeating)
            {
                Near(*Valve, FVector(0, 137, 90));
                if (!Test.TestTrue(TEXT("A dry player can turn a B3 valve without BM power"),
                    Valve->CanExecuteInteraction_Implementation(Host)))
                {
                    Finish();
                    return;
                }
                Valve->SetInteractionHeld_Implementation(Host, true);
                bHeating = true;
            }
            if (Valve->GetGear() == AJTSB3HeatingValve::FinalGear)
            {
                ++HeatingValveIndex;
                bHeating = false;
            }
            return;
        }
        if (Bridge->GetDeployRatio() < 1.) return;
        Inventory = Host->GetInventoryComponent();
        for (auto* Terminal : Terminals)
        {
            Near(*Terminal);
            Test.TestTrue(TEXT("Terminal preheat works on solar power"), Terminal->CanExecuteInteraction_Implementation(Host)
                && Terminal->GetInteractionHoldDuration_Implementation(Host) == 5.f);
            Terminal->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Preheating reduces the normal read duration by 25 percent"),
                FMath::IsNearlyEqual(Terminal->GetReadDuration(), .75f * Terminal->ReadSeconds));
            Test.TestTrue(TEXT("The placed terminal uses the BM medium-power lock"), Terminal->bRequiresMediumBMBattery);
            Terminal->ReadSeconds = 2.f;
            Terminal->bPauseOnDamage = false;
        }
        if (!Inventory->HasAvailableSlot())
            Inventory->ServerDropInventorySlot(0, Inventory->GetItemAtSlot(0).InstanceId);
        FJTSItemInstance Device;
        Device.ItemId = EJTSItemId::PortableCommunicator;
        Device.InstanceId = FGuid::NewGuid();
        Device.StackCount = 1;
        Device.CredentialIds = {BRAuthorized};
        int32 Remaining = 1;
        Test.TestTrue(TEXT("The server inventory receives the fixture communicator"),
            Inventory->TryAddItem(Device, Remaining) && Remaining == 0);
        Near(*Terminals[0]);
        SelectCommunicator();
        SetCharge(EJTSBMCapacityStage::Starting, .29f);
        Test.TestTrue(TEXT("The low tier can light the deck"), Expedition->TryIgniteMarsBMBattery());
        Test.TestFalse(TEXT("Communicator cannot insert at low power"), Terminals[0]->CanExecuteInteraction_Implementation(Host));
        Test.TestTrue(TEXT("The terminal identifies the medium-power requirement"),
            Terminals[0]->GetInteractionPrompt_Implementation(Host).ToString().Contains(TEXT("35%")));
        SetCharge(EJTSBMCapacityStage::Medium, .65f);
        Stage = EStage::Read;
    }

    void SelectCommunicator() const
    {
        const int32 Slot = Inventory->GetItemSlots().IndexOfByPredicate(
            [](const FJTSItemInstance& Item) { return Item.ItemId == EJTSItemId::PortableCommunicator; });
        if (Slot != INDEX_NONE) Inventory->SelectQuickbarSlot(Slot);
    }

    void ReadTerminal()
    {
        auto* Terminal = Terminals[Wing];
        if (!bInserted)
        {
            Near(*Terminal);
            SelectCommunicator();
            if (!Test.TestTrue(TEXT("Communicator inserts at medium power"), Terminal->CanExecuteInteraction_Implementation(Host)))
            {
                Finish();
                return;
            }
            Terminal->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Terminal locks the communicator while reading"), Terminal->IsSlotLocked());
            bInserted = true;
            return;
        }
        if (Wing == 0 && !bCheckedBadgePause)
        {
            if (PausedBadgeProgress < 0.f)
            {
                if (Terminal->ElapsedSeconds <= .15f) return;
                PausedBadgeProgress = Terminal->ElapsedSeconds;
                SetCharge(EJTSBMCapacityStage::Medium, .29f);
                return;
            }
            if (Server->GetTimeSeconds() < SampleAfter) return;
            Test.TestTrue(TEXT("Dropping below 35 percent holds badge progress and allows retrieval"),
                Terminal->ElapsedSeconds == PausedBadgeProgress && !Terminal->IsOnline()
                && Terminal->CanExecuteInteraction_Implementation(Host));
            SetCharge(EJTSBMCapacityStage::Medium, .65f);
            bCheckedBadgePause = true;
        }
        if (!Terminal->IsOnline() || !Terminal->CanExecuteInteraction_Implementation(Host)) return;
        Test.TestTrue(TEXT("Terminal reaches 100 percent and grants restart and physical credential"),
            Terminal->ElapsedSeconds >= Terminal->GetReadDuration()
            && Terminal->GetDockedItem().CredentialIds.Contains(Terminal->CredentialId)
            && Server->GetGameState<AJTSGameState>()->HasImportantItem(Terminal->CredentialId)
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(Terminal->RestartedFlag));
        Terminal->Interact_Implementation(Host);
        Test.TestTrue(TEXT("Communicator ejects to the holder"), Terminal->GetDockedItem().IsEmpty()
            && Inventory->GetItemCount(EJTSItemId::PortableCommunicator) == 1);
        bInserted = false;
        if (++Wing == Terminals.Num())
        {
            Expedition->ClearFacilityFlag(BMPower);
            SelectCommunicator();
            BRDoor = Find<AJTSAutomaticAccessDoor>(Server, TEXT("MC_BR_Door"));
            if (!BRDoor || !Bridge)
            {
                Test.AddError(TEXT("BR reader or B3 bridge is missing"));
                Finish();
                return;
            }
            for (const TCHAR* Name : {TEXT("B1"), TEXT("B2"), TEXT("B3")})
                LabDoors.Add(Find<AJTSAutomaticAccessDoor>(Server, FString::Printf(TEXT("MC_%s_LabAccess"), Name)));
            if (LabDoors.Contains(nullptr))
            {
                Test.AddError(TEXT("A solar-only lab access door is missing"));
                Finish();
                return;
            }
            Stage = EStage::Access;
        }
    }

    void CheckLabAccess()
    {
        if (LabDoors.IsValidIndex(Lab))
        {
            auto* Door = LabDoors[Lab];
            Near(*Door, Door->DetectionCenter + FVector(150, 0, 0));
            if (Door->bAuthorized && Door->bOpen) ++Lab;
            return;
        }
        Expedition->SetFacilityFlag(BRAuthorized);
        Near(*BRDoor, BRDoor->DetectionCenter + FVector(120, 0, 0));
        BRDoor->Interact_Implementation(Host);
        Stage = EStage::Restarted;
    }

    void CheckRestarted()
    {
        if (!BRDoor->bAuthorized || !ClientHas(Terminals[2]->RestartedFlag) || !ClientView.Matches(false, true)) return;
        Test.TestTrue(TEXT("B3 automatic bridge stays deployed with BM off"), Bridge->IsDeployed());
        const auto* Perception = Server->GetSubsystem<UJTSMarsPerceptionSubsystem>();
        const auto* Fog = ServerView.Fog;
        Test.TestTrue(TEXT("B1 restart in blackout leaves the spore hazard and perception active"),
            Fog->ContainsSporeFog(Fog->GetActorLocation()) && Perception->GetFogDensity(Fog->GetActorLocation()) > 0);
        SetCharge(EJTSBMCapacityStage::Full, .99f);
        Test.TestTrue(TEXT("The BM breaker can restart from a charged reserve"), Expedition->TryIgniteMarsBMBattery());
        Stage = EStage::Powered;
    }

    void CheckPowered()
    {
        if (!ClientHas(BMPower) || !ServerView.Matches(true, true) || !ClientView.Matches(true, true)) return;
        Test.TestTrue(TEXT("Host saves the powered expedition"), Expedition->SaveNow());
        Expedition->ClearFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Host loads BM power back from disk"), Expedition->LoadExpeditionSlot(4)
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(BMPower));
        Expedition->SyncProgression();
        Stage = EStage::Restored;
    }

    void CheckRestored()
    {
        if (!ClientHas(BMPower) || !ServerView.HasMains(true) || !ClientView.HasMains(true)) return;
        Test.TestFalse(TEXT("Client cannot deplete the server circuit"),
            Client->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->ClearFacilityFlag(BMPower));
        Expedition->ClearFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Depletion immediately disables the mains and cold storage lighting"),
            ServerView.HasMains(false) && !ServerView.ColdLamp->IsVisible());
        Stage = EStage::Depleted;
    }

    void CheckDepleted()
    {
        if (ClientHas(BMPower) || !ServerView.Matches(false, true) || !ClientView.Matches(false, true)) return;
        Test.TestTrue(TEXT("Depletion preserves solar power, the bridge, BR access, and earned badges"),
            ClientHas(SolarPower) && Bridge->IsDeployed() && BRDoor->bAuthorized
            && Client->GetGameState<AJTSGameState>()->HasImportantItem(Terminals[0]->CredentialId));
        Test.TestTrue(TEXT("Depleted power stays cleared on disk"), Expedition->SaveNow() && Expedition->LoadExpeditionSlot(4)
            && !Expedition->GetSnapshot().FacilityFlagIds.Contains(BMPower));
        auto* Door = ServerView.ColdDoor;
        Test.TestFalse(TEXT("Cold storage stays closed to visitors after depletion"), Door->bOpen);
        Near(*Door, Door->DetectionCenter - FVector(155, 0, 0));
        Stage = EStage::Egress;
    }

    void CheckColdEgress()
    {
        if (!ServerView.ColdDoor->bOpen || !ClientView.ColdDoor->bOpen) return;
        Test.TestFalse(TEXT("Unpowered cold storage opens from inside without authorizing entrance"), ClientView.ColdDoor->bAuthorized);
        Finish();
    }

    FAutomationTestBase& Test;
    const FString SavePrefix;
    FString OriginalSavePrefix, OriginalSaveName;
    FDelegateHandle Admission;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    double Deadline = 0.;
    EStage Stage = EStage::Connect;
    int32 Wing = 0;
    int32 Lab = 0;
    int32 HeatingValveIndex = 0;
    bool bHeating = false;
    bool bInserted = false;
    bool bCheckedBadgePause = false;
    float PausedBadgeProgress = -1.f;
    bool bSawStaggeredStartup = false;
    double SampleAfter = 0.;
    TArray<float> LowIntensities, MediumIntensities;
    UWorld* Server = nullptr;
    UWorld* Client = nullptr;
    AJTSCharacter* Host = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    UJTSInventoryComponent* Inventory = nullptr;
    AJTSAutomaticAccessDoor* BRDoor = nullptr;
    AJTSB3Bridge* Bridge = nullptr;
    TArray<AJTSControlTerminal*> Terminals;
    TArray<AJTSAutomaticAccessDoor*> LabDoors;
    TArray<AJTSWindrowTurner*> Turners;
    FMarsPowerView ServerView, ClientView;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3PowerTest, "JTS.Mars.V3Power.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3PowerTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FMarsPowerPIE(*this));
    return true;
}

#endif
