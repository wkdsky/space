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
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/World/Facility/JTSPhysicalElevator.h"

namespace
{
constexpr TCHAR Map[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName SolarPower(TEXT("Mars_Power"));
const FName BRAuthorized(TEXT("Mars_BR_Authorized"));
const FName MainLightTag(TEXT("MarsV3MainLight"));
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
    TArray<AJTSGreenhouseLightZone*> Zones;
    TArray<AJTSInsectTrap*> Traps;
    AJTSAutomaticAccessDoor* ColdDoor = nullptr;
    AJTSFacilityHazard* Fog = nullptr;
    AJTSFeederDevice* Feeder = nullptr;
    const ULightComponent* ColdLamp = nullptr;

    bool Gather(UWorld* World)
    {
        *this = {};
        for (TActorIterator<ALight> It(World); It; ++It)
        {
            if (It->ActorHasTag(MainLightTag)) MainLights.Add(It->GetLightComponent());
            if (It->GetActorLabel().StartsWith(TEXT("MC_V3_Warning_")) ||
                It->GetActorLabel().StartsWith(TEXT("MC_V3_BR_Combat_"))) EmergencyLights.Add(It->GetLightComponent());
        }
        for (TActorIterator<AJTSGreenhouseLightZone> It(World); It; ++It) Zones.Add(*It);
        for (TActorIterator<AJTSInsectTrap> It(World); It; ++It) Traps.Add(*It);
        ColdDoor = Find<AJTSAutomaticAccessDoor>(World, TEXT("MC_MVP_B2_ColdDoor"));
        Fog = Find<AJTSFacilityHazard>(World, TEXT("MC_B1_Spores"));
        Feeder = Find<AJTSFeederDevice>(World, TEXT("MC_MVP_B3_Feeder_EntryWest"));
        if (const auto* Light = Find<ALight>(World, TEXT("MC_V3_B2_ColdStorageLight")))
            ColdLamp = Light->GetLightComponent();
        return MainLights.Num() == 48 && EmergencyLights.Num() == 46 && Zones.Num() == 6 && Traps.Num() == 4
            && ColdDoor && Fog && Feeder && ColdLamp && !Fog->SporeFogVolumes.IsEmpty();
    }

    bool HasMains(bool bExpected) const
    {
        return !MainLights.ContainsByPredicate([=](auto* Light) { return Light->IsVisible() != bExpected; });
    }

    bool Matches(bool bPower, bool bRestarted, bool bFeeding) const
    {
        const bool bAux = bPower && bRestarted;
        const bool bZoneLit = Zones.ContainsByPredicate([](auto* Zone) { return Zone->bLit && Zone->Light->IsVisible(); });
        return HasMains(bPower)
            && !EmergencyLights.ContainsByPredicate([](auto* Light) { return !Light->IsVisible(); })
            && bZoneLit == bPower
            && !Zones.ContainsByPredicate([](auto* Zone) { return Zone->bLit != Zone->Light->IsVisible(); })
            && !Traps.ContainsByPredicate([=](auto* Trap) { return Trap->bActive != bAux || Trap->Light->IsVisible() != bAux; })
            && ColdDoor->bAuthorized == bAux && ColdLamp->IsVisible() == bAux
            && Fog->bFogCleared == bAux
            && !Fog->SporeFogVolumes.ContainsByPredicate([=](const auto& FogVolume)
                { return !FogVolume || FogVolume->GetComponent()->IsVisible() == bAux; })
            && Feeder->IsActive() == bFeeding && Feeder->Light->IsVisible() == bFeeding;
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
        case EStage::PoweredBeforeRestart: CheckPoweredBeforeRestart(); break;
        case EStage::Baseline: CheckBaseline(); break;
        case EStage::Read: ReadTerminal(); break;
        case EStage::Access: CheckLabAccess(); break;
        case EStage::Restarted: CheckRestarted(); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Depleted: CheckDepleted(); break;
        case EStage::Egress: CheckColdEgress(); break;
        case EStage::Finish: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, PoweredBeforeRestart, Baseline, Read, Access, Restarted, Powered, Depleted, Egress, Finish };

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
        Request.GlobalMapOverride = Map;
        Request.bAllowOnlineSubsystem = false;
        GEditor->RequestPlaySession(Request);
        Deadline = FPlatformTime::Seconds() + 90.;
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
        Test.TestTrue(TEXT("Initial server and client lights are in blackout"), ServerView.Matches(false, false, false)
            && ClientView.Matches(false, false, false));
        Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars v3 power automation"));
        Expedition->SetCurrentMap(Map);
        Expedition->SetFacilityFlag(SolarPower);
        Test.TestTrue(TEXT("Solar alone leaves all 48 main lights off immediately"), ServerView.HasMains(false));
        Expedition->SetFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Server lights turn on in the same call as the BM grant"), ServerView.HasMains(true));
        Stage = EStage::PoweredBeforeRestart;
    }

    void CheckPoweredBeforeRestart()
    {
        if (!ClientHas(BMPower) || !ServerView.Matches(true, false, false) || !ClientView.Matches(true, false, false)) return;
        if (auto* Switch = Find<AJTSLightSwitchBox>(Server, TEXT("MC_MVP_B2_Switch_0")))
        {
            Near(*Switch, FVector(0, 120, -15));
            const bool bLit = Switch->Zone && Switch->Zone->bLit;
            Switch->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Powered switch toggles its ceiling zone"),
                Switch->Zone && Switch->Zone->bLit != bLit);
        }
        Expedition->ClearFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Server lights switch off immediately on flag clearance"), ServerView.HasMains(false));
        Stage = EStage::Baseline;
    }

    void CheckBaseline()
    {
        if (ClientHas(BMPower) || !ClientHas(SolarPower) || !ClientView.Matches(false, false, false)) return;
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
            Test.TestTrue(TEXT("BM turner remains usable on solar power"), Turner->CanExecuteInteraction_Implementation(Host));
        }
        Test.TestTrue(TEXT("Blackout devices reject interaction and show BM power prompts"),
            !Switch->CanExecuteInteraction_Implementation(Host) && Switch->GetInteractionPrompt_Implementation(Host).ToString().Contains(TEXT("BM"))
            && !ServerView.Feeder->CanExecuteInteraction_Implementation(Host)
            && ServerView.Feeder->GetInteractionPrompt_Implementation(Host).ToString().Contains(TEXT("BM")));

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
        Inventory = Host->GetInventoryComponent();
        for (auto* Terminal : Terminals)
        {
            Near(*Terminal);
            Test.TestTrue(TEXT("Terminal preheat works on solar power"), Terminal->CanExecuteInteraction_Implementation(Host)
                && Terminal->GetInteractionHoldDuration_Implementation(Host) == 5.f);
            Terminal->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Preheating reduces the normal read duration by 25 percent"),
                FMath::IsNearlyEqual(Terminal->GetReadDuration(), .75f * Terminal->ReadSeconds));
            Test.TestTrue(TEXT("The placed terminal has no external power lock"),
                Terminal->ExternalPowerRequiredPrompt.IsEmpty() && Terminal->GetExternalSpeedMultiplier() > 0.f);
            Terminal->ReadSeconds = 1.f; // Exercise the full progression with a short test duration.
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
            if (!Test.TestTrue(TEXT("Communicator inserts with BM power off"), Terminal->CanExecuteInteraction_Implementation(Host)))
            {
                Finish();
                return;
            }
            Terminal->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Terminal locks the communicator while reading"), Terminal->IsSlotLocked());
            bInserted = true;
            return;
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
            SelectCommunicator();
            BRDoor = Find<AJTSAutomaticAccessDoor>(Server, TEXT("MC_BR_Door"));
            Bridge = Find<AJTSB3Bridge>(Server, TEXT("MC_MVP_B3_Bridge"));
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
        if (!BRDoor->bAuthorized || !ClientHas(Terminals[2]->RestartedFlag) || !ClientView.Matches(false, true, false)) return;
        Near(*Bridge);
        Bridge->Interact_Implementation(Host);
        Test.TestTrue(TEXT("B3 bridge deploys on restart with BM off"), Bridge->IsDeployed());
        const auto* Perception = Server->GetSubsystem<UJTSMarsPerceptionSubsystem>();
        const auto* Fog = ServerView.Fog;
        Test.TestTrue(TEXT("B1 restart in blackout leaves the spore hazard and perception active"),
            Fog->ContainsSporeFog(Fog->GetActorLocation()) && Perception->GetFogDensity(Fog->GetActorLocation()) > 0);
        Expedition->SetFacilityFlag(BMPower);
        Near(*ServerView.Feeder);
        ServerView.Feeder->Interact_Implementation(Host);
        Test.TestTrue(TEXT("Powered feeder runs and lights up"), ServerView.Feeder->IsActive() && ServerView.Feeder->Light->IsVisible());
        Stage = EStage::Powered;
    }

    void CheckPowered()
    {
        if (!ClientHas(BMPower) || !ServerView.Matches(true, true, true) || !ClientView.Matches(true, true, true)) return;
        Test.TestTrue(TEXT("Host saves the powered expedition"), Expedition->SaveNow());
        Expedition->ClearFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Host loads BM power back from disk"), Expedition->LoadExpeditionSlot(4)
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(BMPower));
        Expedition->SyncProgression();
        Test.TestTrue(TEXT("Loaded power immediately lights the station"), ServerView.HasMains(true));
        Test.TestFalse(TEXT("Client cannot deplete the server circuit"),
            Client->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()->ClearFacilityFlag(BMPower));
        Expedition->ClearFacilityFlag(BMPower);
        Test.TestTrue(TEXT("Depletion immediately disables the mains, active feeder, and cold storage lighting"),
            ServerView.HasMains(false) && !ServerView.Feeder->Light->IsVisible() && !ServerView.ColdLamp->IsVisible());
        Stage = EStage::Depleted;
    }

    void CheckDepleted()
    {
        if (ClientHas(BMPower) || !ServerView.Matches(false, true, false) || !ClientView.Matches(false, true, false)) return;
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
    bool bInserted = false;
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
