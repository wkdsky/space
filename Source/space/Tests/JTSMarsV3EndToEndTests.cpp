#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/WidgetComponent.h"
#include "Editor.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/TriggerBox.h"
#include "Engine/Light.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/SecureHash.h"
#include <bit>
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "UObject/UnrealType.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/World/Facility/JTSFacilityLightingGroup.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/UI/JTSExpeditionNoticeWidget.h"
#include "space/UI/JTSFloatingDamageActor.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "space/Planets/Mars/JTSBMIntakeHopper.h"
#include "space/Tests/JTSMarsBreachTestUtils.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsUndergroundVisuals.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSPlanetAnchor.h"

namespace MarsV3Chapter
{
constexpr TCHAR Map[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName Solar(TEXT("Mars_Power"));
const FName Powered(TEXT("Mars_BM_Powered"));
const FName Authorized(TEXT("Mars_BR_Authorized"));
const FName Open(TEXT("Mars_SeedVault_Open"));
const FName Breach(TEXT("Mars_BM_Breach_Open"));
const FName Collar(TEXT("Mars_TrackingCollar"));
const FName Noctis(TEXT("Mars_Noctis"));

template<class T>
T* Find(UWorld* World, const FString& Label)
{
    for (TActorIterator<T> It(World); It; ++It)
        if (It->GetActorLabel() == Label) return *It;
    return nullptr;
}

AJTSExpeditionKeyPickup* FindCollar(UWorld* World)
{
    for (TActorIterator<AJTSExpeditionKeyPickup> It(World); It; ++It)
        if (It->ImportantItemId == Collar) return *It;
    return nullptr;
}

int32 LivingDrones(UWorld* World, UWorld* Server)
{
    int32 Count = 0;
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(World); It; ++It)
        if (It->GetMarsRobot() && It->IsAlive() && IsMarsBreachWaveDrone(**It, *Server)) ++Count;
    return Count;
}

bool HasNotice(UWorld* World)
{
    for (TObjectIterator<UJTSExpeditionNoticeWidget> It; It; ++It)
        if (It->GetWorld() == World && It->IsInViewport()) return true;
    return false;
}

bool HasLighting(UWorld* World, bool bMainOn)
{
    const auto* Circuit = Find<AJTSFacilityLightingGroup>(World, TEXT("MC_V3_BM_MainLightingCircuit"));
    const auto Tier = World->GetGameState<AJTSGameState>()->GetMarsBMLightingTier();
    int32 Main = 0, Emergency = 0;
    for (TActorIterator<ALight> It(World); It; ++It)
    {
        if (It->ActorHasTag(TEXT("MarsV3MainLight")))
        {
            ++Main;
            const bool bVisible = bMainOn && !(Circuit && Tier == EJTSBMLightingTier::Low
                && Circuit->MediumPowerFixtures.Lights.Contains(*It));
            if (It->GetLightComponent()->IsVisible() != bVisible) return false;
        }
        if (It->ActorHasTag(TEXT("MarsBDeckEmergencyLight")))
        {
            ++Emergency;
            if (It->GetLightComponent()->IsVisible() == bMainOn) return false;
        }
    }
    return Main > 0 && Emergency > 0;
}

void Place(AJTSCharacter& Pawn, const AActor& Frame, const FVector& Offset)
{
    Pawn.SetActorLocationAndRotation(Frame.GetActorTransform().TransformPositionNoScale(Offset),
        Frame.GetActorRotation(), false, nullptr, ETeleportType::TeleportPhysics);
    Pawn.GetCharacterMovement()->DisableMovement();
}

void SelectCommunicator(UJTSInventoryComponent& Inventory)
{
    Inventory.SelectQuickbarSlot(Inventory.GetItemSlots().IndexOfByPredicate([](const FJTSItemInstance& Item)
        { return Item.ItemId == EJTSItemId::PortableCommunicator; }));
}

class FChapter final : public IAutomationLatentCommand
{
public:
    FChapter(FAutomationTestBase& InTest, int32 InPlayers, bool bInIntegrity)
        : Test(InTest), Players(InPlayers), bIntegrity(bInIntegrity) {}

    ~FChapter() override
    {
        if (!Settings) return;
        auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
        Defaults->SaveSlotPrefix = OldPrefix;
        Defaults->SaveSlotName = OldName;
        UGameplayStatics::DeleteGameInSlot(Prefix + TEXT("_04"), 0);
    }

    bool Update() override
    {
        if (!Settings) { Start(); return false; }
        if (!Step) return GEditor->PlayWorld == nullptr;
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("%d-player Mars chapter timed out at %s (badge %d)"),
                Players, StageName, BadgeIndex + 1));
            Finish();
            return false;
        }
        if (!Server || Server->GetTimeSeconds() >= After) (this->*Step)();
        return false;
    }

private:
    void Advance(void (FChapter::*Next)(), const TCHAR* Name, double Delay = 0.)
    {
        Step = Next;
        StageName = Name;
        After = Server->GetTimeSeconds() + Delay;
    }

    void Finish()
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        Step = nullptr;
        GEditor->RequestEndPlayMap();
    }

    void Start()
    {
        Loadout = UseMarsExpeditionLoadout();
        auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
        OldPrefix = Defaults->SaveSlotPrefix;
        OldName = Defaults->SaveSlotName;
        Defaults->SaveSlotPrefix = Defaults->SaveSlotName = Prefix;
        Admission = FWorldDelegates::OnWorldTickStart.AddLambda([](UWorld* World, ELevelTick, float)
        {
            if (World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
            if (auto* Mode = World->GetAuthGameMode<AJTSGameplayGameModeBase>())
                if (const auto* Property = FindFProperty<FBoolProperty>(
                    AJTSGameplayGameModeBase::StaticClass(), TEXT("bRequireMatchingBuildVersion")))
                    Property->SetPropertyValue_InContainer(Mode, false);
            if (auto* State = World->GetGameState<AJTSGameState>())
            {
                State->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
                State->SetAcceptingNewPlayers(true);
            }
        });
        Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
        Settings->SetPlayNetMode(PIE_ListenServer);
        Settings->SetPlayNumberOfClients(Players);
        Settings->SetRunUnderOneProcess(true);
        Settings->bLaunchSeparateServer = false;
        Settings->EnableGameSound = false;
        FRequestPlaySessionParams Request;
        Request.EditorPlaySettings = Settings.Get();
        Request.GlobalMapOverride = Map;
        Request.bAllowOnlineSubsystem = false;
        GEditor->RequestPlaySession(Request);
        Deadline = FPlatformTime::Seconds() + 130.;
    }

    bool ClientsReady(TFunctionRef<bool(UWorld*)> Check) const
    {
        for (UWorld* Client : Clients)
            if (!Check(Client)) return false;
        return true;
    }

    UJTSInventoryComponent& Inventory() const { return *Host->GetInventoryComponent(); }
    UInteractionComponent& Interaction() const { return *Host->FindComponentByClass<UInteractionComponent>(); }

    void AimAt(const AActor& Target, FVector Offset, FVector LocalAim)
    {
        Place(*Host, Target, Offset);
        const FTransform Frame = Target.GetActorTransform();
        const FVector Eye = Host->GetActorLocation() + Target.GetActorUpVector() * 54.;
        const FRotator Facing = FRotationMatrix::MakeFromXZ(
            Frame.TransformPositionNoScale(LocalAim) - Eye, Target.GetActorUpVector()).Rotator();
        Host->SetActorRotation(Facing);
        PC->SetControlRotation(Facing);
        if (!Camera) Camera = Server->SpawnActor<ACameraActor>();
        Camera->SetActorLocationAndRotation(Eye, Facing);
        PC->SetViewTarget(Camera);
        PC->PlayerCameraManager->UpdateCamera(0.f);
    }

    bool Press(const AActor& Target, FKey Key)
    {
        Interaction().RefreshInteractable();
        if (!Test.TestTrue(*FString::Printf(TEXT("%s is targeted for %s"), *Target.GetActorLabel(), *Key.ToString()),
            Interaction().GetCurrentInteractable() == &Target))
        {
            Finish();
            return false;
        }
        static_cast<APlayerController*>(PC)->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Pressed, 1.f));
        FTimerHandle Release;
        PC->GetWorldTimerManager().SetTimer(Release, FTimerDelegate::CreateWeakLambda(PC, [Controller = static_cast<APlayerController*>(PC), Key]
        {
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Key, IE_Released, 0.f));
        }), .10f, false);
        return true;
    }

    void Connect()
    {
        Clients.Reset();
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World || Context.WorldType != EWorldType::PIE || !World->HasBegunPlay()) continue;
            if (World->GetNetMode() == NM_Client) Clients.Add(World);
            else Server = World;
        }
        if (!Server || Clients.Num() != Players - 1 || Server->GetNumPlayerControllers() != Players ||
            !ClientsReady([](UWorld* World)
            {
                return World->GetGameState<AJTSGameState>() && World->GetFirstPlayerController()
                    && World->GetFirstPlayerController()->GetPawn();
            })) return;
        PC = Cast<AJTSPlayerController>(Server->GetFirstPlayerController());
        auto* State = Server->GetGameState<AJTSGameState>();
        if (!PC || !State) return;
        if (!Expedition)
        {
            FWorldDelegates::OnWorldTickStart.Remove(Admission);
            State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
            State->SetAcceptingNewPlayers(false);
            Expedition = Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
            Test.TestTrue(TEXT("Start an isolated expedition"), Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars v3 chapter integration")));
            PC->ServerRequestDebugPlanet(TEXT("Mars"), false);
            return;
        }
        if (State->GetCurrentPlanetId() != TEXT("Mars")) return;
        Crew.Reset();
        for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
        {
            if (auto* Ship = State->GetActiveSpacecraft()) Ship->TryDisembarkPlayerForController(It->Get());
            auto* Pawn = Cast<AJTSCharacter>(It->Get()->GetPawn());
            if (!Pawn || Pawn->IsBoarded()) return;
            Crew.Add(Pawn);
        }
        Host = CastChecked<AJTSCharacter>(PC->GetPawn());
        Island = Find<AJTSBMControlIsland>(Server, TEXT("MC_V3_BM_ControlIsland"));
        Power = Find<AJTSBMPanelButton>(Server, TEXT("MC_V3_BM_PowerButton_1"));
        Button = Find<AJTSBMPanelButton>(Server, TEXT("MC_V3_BM_UpgradeButton_2"));
        Hopper = Find<AJTSBMIntakeHopper>(Server, TEXT("MC_V3_BM_Intake_01"));
        Turner = Find<AJTSWindrowTurner>(Server, TEXT("MC_MVP_BM_Turner_03"));
        Terminal = Find<AJTSControlTerminal>(Server, TEXT("MC_BM_ControlTerminal"));
        Door = Find<AJTSAutomaticAccessDoor>(Server, TEXT("MC_BR_Door"));
        Sign = Find<AJTSDoorNeonSign>(Server, TEXT("MC_R2_Hub_BR_Neon"));
        Director = Find<AJTSBreachSwarmDirector>(Server, TEXT("MC_V3_BM_BreachSwarm"));
        Encounter = Find<AJTSNestBossEncounter>(Server, TEXT("MC_Encounter_Tuantuan"));
        Parking = Find<AJTSInteriorZone>(Server, TEXT("MC_B3_Zone"));
        if (!Test.TestTrue(TEXT("All authored chapter fixtures exist"),
            Island && Power && Button && Hopper && Turner && Terminal && Door && Sign && Director &&
            Director->BreachWall && Director->Planet && Encounter && Encounter->TriggerRoom && Encounter->ActivationVolume && Parking))
        {
            Finish();
            return;
        }
        for (auto* Pawn : Crew)
        {
            Pawn->SetGameplayPlanet(Director->Planet);
            Pawn->InitializePlanetFrame();
            Pawn->GetHealthComponent()->SetInvulnerable(true);
        }
        ParkCrew();
        // A returning crew member has room for both the mission tools and excavated cargo.
        auto* HostState = Host->GetProgressionPlayerState();
        if (!Test.TestNotNull(TEXT("Host has a progression player state"), HostState)) { Finish(); return; }
        HostState->RestoreProgression(2, 0, 0, 1, 0, 0);
        Inventory().RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator),
            UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp)}, 1);
        Inventory().RequestToggleWaistLamp();
        Expedition->SetFacilityFlag(Solar);
        Test.TestTrue(TEXT("The authored BM cart can steer and starts clear"),
            Turner->CanSteer() && !Turner->bJammed && Turner->InitialObstructions.IsEmpty());
        Advance(&FChapter::CheckSolar, TEXT("solar light and access sync"), .35);
    }

    void ParkCrew()
    {
        int32 Index = 0;
        for (auto* Pawn : Crew)
            Place(*Pawn, *Parking, FVector(-340. + (Index++) * 220., -560., 100.));
    }

    void CheckSolar()
    {
        if (!ClientsReady([](UWorld* World) { return World->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(Solar); })) return;
        if (bIntegrity) { CheckGeometry(); return; }
        for (TActorIterator<AJTSFaultyFlickerLight> It(Server); It; ++It)
            bSawFlicker |= It->GetActorLabel().Contains(TEXT("B1")) && It->FlashLight->IsVisible();
        if (!bSawFlicker) return;
        Test.TestTrue(TEXT("Solar alone leaves the main circuit dark and the emergency circuit active"),
            HasLighting(Server, false) && ClientsReady([](UWorld* World) { return HasLighting(World, false); }));
        Test.TestTrue(TEXT("Undocked console shows battery status"),
            !Terminal->HasAggregationOverlay() && !Terminal->ScreenContent->IsVisible() && Island->MainScreens[0]->IsVisible()
            && Terminal->ScreenContent->GetSlateWidget().IsValid()
            && !Terminal->LeftScreenContent->IsVisible() && !Terminal->RightScreenContent->IsVisible());
        Test.TestTrue(TEXT("BR starts red with the seal intact and no breach wave"),
            Sign->Neon->GetMaterial(0) == Sign->LockedMaterial && Door->ExteriorSeal->IsVisible() && LivingDrones(Server, Server) == 0);
        Place(*Host, *Power, FVector(100, 0, -17));
        Test.TestFalse(TEXT("Red zone refuses ignition"), Power->CanExecuteInteraction_Implementation(Host));
        Interaction().ServerTryInteract(Power);
        Test.TestFalse(TEXT("Red button request never lights the station"), Island->GetBattery().bPowered);
        int32 Hoppers = 0, Cables = 0;
        for (TActorIterator<AJTSBMIntakeHopper> It(Server); It; ++It) ++Hoppers;
        for (TActorIterator<AActor> It(Server); It; ++It)
            if (It->GetActorLabel().Contains(TEXT("B4_Cable"))) ++Cables;
        Test.TestTrue(TEXT("Two central intakes with no ground cables"), Hoppers == 2 && Cables == 0);

        Place(*Host, *Turner, FVector(-196, 0, 28));
        Host->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        if (!Test.TestTrue(TEXT("Solar-only rear handle can grab the authored dual turner"),
            Turner->bBidirectional && Turner->TryGrab(*Host))) { Finish(); return; }
        Test.TestTrue(TEXT("Forward headlight shines along the lane"), Turner->Headlight->IsVisible()
            && FVector::DotProduct(Turner->Headlight->GetForwardVector(), Turner->GetActorForwardVector()) > .9);
        TurnerLegStart = Turner->GetActorLocation();
        Advance(&FChapter::DriveTurner, TEXT("bidirectional excavation"));
    }

    void DriveTurner()
    {
        if (Turner->GetOperator())
        {
            if (FVector::DistSquared(Turner->GetActorLocation(), TurnerLegStart) < FMath::Square(125.)) return;
            Host->ServerEndWindrowPush();
        }
        if (!bReturning)
        {
            AJTSWorldPickupActor* Cargo = nullptr;
            for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
                if (It->GetOwner() == Turner && It->GetItemInstance().ItemId == EJTSItemId::Vermicake) { Cargo = *It; break; }
            if (!Test.TestNotNull(TEXT("The authored turner excavates Vermicake on solar"), Cargo)) { Finish(); return; }
            if (!Cargo->CanInteract_Implementation(Host)) return;
            Place(*Host, *Cargo, FVector(15, 0, 50));
            Cargo->Interact_Implementation(Host);
            if (!Test.TestEqual(TEXT("Carry excavated cargo to an intake"), Inventory().GetItemCount(EJTSItemId::Vermicake), 1))
            { Finish(); return; }
            Place(*Host, *Turner, FVector(196, 0, 28));
            Host->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
            Turner->TryGrab(*Host);
            Test.TestTrue(TEXT("Opposite handle reverses travel and lamp"), Turner->GetOperator() == Host
                && FVector::DotProduct(Turner->Headlight->GetForwardVector(), Turner->GetActorForwardVector()) < -.9);
            TurnerLegStart = Turner->GetActorLocation();
            bReturning = true;
            return;
        }
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(199, 0, 0));
        Interaction().ServerTryInteract(Hopper);
        Advance(&FChapter::CheckIntake, TEXT("manual intake"));
    }

    void CheckIntake()
    {
        if (Inventory().GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const float Reserve = Island->GetBattery().ReserveSeconds;
        bool bCorrectCue = false;
        for (TActorIterator<AJTSFloatingDamageActor> It(Server); It; ++It)
        {
            const auto& Cue = It->IntakeCue;
            bCorrectCue |= Cue.WeightGrams >= 750 && Cue.WeightGrams <= 1250
                && FMath::IsNearlyEqual(Cue.GrantedSeconds, Cue.WeightGrams * (Cue.bSurge ? .030f : .015f), .001f)
                && FMath::IsNearlyEqual(Cue.GrantedSeconds, Reserve);
        }
        Test.TestTrue(TEXT("Intake emits the measured weight, generates matching power, and pulses its LED"),
            bCorrectCue && Hopper->IntakeLED->IsVisible());
        // Raise fixed generation efficiency for the next real hopper deposit.
        ReserveBeforeEfficientIntake = Reserve;
        auto& Stacks = Expedition->GetMutableSnapshot().MarsBMBattery.UpgradeStacks;
        Stacks.SetNumZeroed(int32(EJTSBMUpgrade::Count));
        Stacks[int32(EJTSBMUpgrade::CritChance)] = 4;
        Inventory().TryAddItemById(EJTSItemId::Vermicake, 1);
        Interaction().ServerTryInteract(Hopper);
        Advance(&FChapter::CheckEfficientIntake, TEXT("generation efficiency intake"));
    }

    void CheckEfficientIntake()
    {
        if (Inventory().GetItemCount(EJTSItemId::Vermicake) != 0) return;
        bool bEfficientCue = false;
        const FJTSBMBatteryState Battery = Island->GetBattery();
        const float Added = Battery.ReserveSeconds - ReserveBeforeEfficientIntake;
        // Capacity limits lighting output. The hopper credits all the fuel, including surplus.
        for (TActorIterator<AJTSFloatingDamageActor> It(Server); It; ++It)
        {
            const auto Cue = It->IntakeCue;
            bEfficientCue |= Cue.WeightGrams >= 750 && Cue.WeightGrams <= 1250
                && FMath::IsNearlyEqual(Cue.GrantedSeconds, Cue.WeightGrams * (Cue.bSurge ? .045f : .030f), .001f)
                && FMath::IsNearlyEqual(Added, Cue.GrantedSeconds, .001f);
        }
        Test.TestTrue(TEXT("Four generation upgrades add 15 power units per kilogram"), bEfficientCue && Hopper->IntakeLED->IsVisible());
        Expedition->GetMutableSnapshot().MarsBMBattery.UpgradeStacks.Reset();
        if (!Test.TestTrue(TEXT("Carry more cakes for yellow reserve and a team upgrade"),
            Inventory().TryAddItemById(EJTSItemId::Vermicake, 4))) { Finish(); return; }
        Interaction().ServerTryInteract(Hopper);
        Advance(&FChapter::Charge, TEXT("charging to yellow"));
    }

    void AimAtButton(AJTSBMPanelButton& Device)
    {
        const FVector Point = Device.GetActorTransform().InverseTransformPositionNoScale(Device.Mesh->Bounds.Origin);
        for (const FVector& Offset : {FVector(100, 0, -44), FVector(85, -35, -38), FVector(85, 35, -38), FVector(65, 0, -22)})
        {
            AimAt(Device, Point + Offset, Point);
            Interaction().RefreshInteractable();
            if (Interaction().GetCurrentInteractable() == &Device) return;
        }
    }

    void Charge()
    {
        if (Inventory().GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        if (Battery.GetOfferLevel() == 0) return;
        if (!Test.TestTrue(TEXT("Intake starts the circuit"), Battery.bPowered)) { Finish(); return; }
        Advance(&FChapter::CheckPowered, TEXT("automatic ignition and client lighting"), .25);
    }

    void CheckPowered()
    {
        if (!Island->GetBattery().bPowered || !ClientsReady([](UWorld* World)
        {
            return World->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(Powered) && HasLighting(World, true);
        })) return;
        if (!HasLighting(Server, true)) return;
        const auto Battery = Island->GetBattery();
        if (!Test.TestTrue(TEXT("The offer shows exactly three choices"), !Battery.PendingOffers.IsEmpty()
            && Battery.PendingOffers[0].Choices.Num() == 3)) { Finish(); return; }
        Selected = Battery.PendingOffers[0].Choices[Button->ChoiceIndex];
        AimAtButton(*Button);
        Advance(&FChapter::SelectUpgrade, TEXT("aiming at the upgrade button"), .15);
    }

    void SelectUpgrade()
    {
        if (Press(*Button, EKeys::E)) Advance(&FChapter::CheckUpgrade, TEXT("physical upgrade and client stats"));
    }

    void CheckUpgrade()
    {
        if (Island->GetBattery().GetStacks(Selected) != 1 || !ClientsReady([this](UWorld* World)
        {
            const auto* PeerIsland = Find<AJTSBMControlIsland>(World, Island->GetActorLabel());
            return PeerIsland && PeerIsland->UpgradeScreen && PeerIsland->GetBattery().GetStacks(Selected) == 1
                && PeerIsland->GetCountdownSeconds() > 0.f
                && FMath::IsNearlyEqual(PeerIsland->GetCountdownSeconds(), Island->GetCountdownSeconds(), .75f)
                && PeerIsland->UpgradeScreen->GetUserWidgetObject();
        })) return;
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(199, 0, 0));
        Advance(&FChapter::ProgressToMediumPower, TEXT("applying BM upgrades and charging to medium power"));
    }

    void ProgressToMediumPower()
    {
        if (Inventory().GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        if (Battery.CapacityStage != EJTSBMCapacityStage::Starting && Battery.ReserveRatio() >= .60f)
        {
            if (!Battery.bPowered && !Expedition->TryIgniteMarsBMBattery()) return;
            if (!ClientsReady([](UWorld* World)
            {
                return World->GetGameState<AJTSGameState>()->GetMarsBMLightingTier() >= EJTSBMLightingTier::Medium;
            })) return;
            Test.TestTrue(TEXT("Badge run begins after the crew earns and applies the required BM upgrades"),
                Battery.GetCrewSize() == Players && Battery.Level >= Battery.MediumCapacityLevel()
                && Battery.AppliedUpgradeCount() >= Battery.MediumCapacityPicks());
            StartBadge();
            return;
        }
        if (Battery.CapacityStage == EJTSBMCapacityStage::Starting && Battery.GetOfferLevel() > 0)
        {
            if (!Test.TestTrue(TEXT("Apply each earned BM upgrade via the expedition"),
                Expedition->TrySelectMarsBMUpgrade(Battery.GetOfferLevel(), 0))) Finish();
            return;
        }
        if (!Test.TestTrue(TEXT("Carry the next feedstock batch for a medium-power charge"),
            Inventory().TryAddItemById(EJTSItemId::Vermicake, 8))) { Finish(); return; }
        Interaction().ServerTryInteract(Hopper);
    }

    void HeatB3()
    {
        if (!Bridge)
        {
            Bridge = Find<AJTSB3Bridge>(Server, TEXT("MC_B3MVP_Bridge"));
            if (!Test.TestTrue(TEXT("Four authored B3 heating valves"), Bridge && Bridge->HeatingValves.Num() == 4))
            { Finish(); return; }
        }
        if (ValveIndex && Bridge->HeatingValves[ValveIndex - 1]->GetGear() != AJTSB3HeatingValve::FinalGear) return;
        if (Bridge->HeatingValves.IsValidIndex(ValveIndex))
        {
            auto* Valve = Bridge->HeatingValves[ValveIndex++].Get();
            if (!Test.TestNotNull(TEXT("Connected B3 valve"), Valve)) { Finish(); return; }
            Place(*Host, *Valve, FVector(0, 137, 90));
            if (!Test.TestTrue(TEXT("Host can operate B3 heating valve"), Valve->CanExecuteInteraction_Implementation(Host)))
            { Finish(); return; }
            Valve->SetInteractionHeld_Implementation(Host, true);
            return;
        }
        Test.TestTrue(TEXT("Heating unlocks B3 before bridge deployment"),
            Expedition->GetSnapshot().FacilityFlagIds.Contains(AJTSB3Bridge::HeatingCompleteFlag) && !Bridge->IsDeployed());
        StartBadge();
    }

    void StartBadge()
    {
        Badge = Find<AJTSControlTerminal>(Server, FString::Printf(TEXT("MC_B%d_ControlTerminal"), BadgeIndex + 1));
        if (!Test.TestNotNull(TEXT("Authored source terminal"), Badge)) { Finish(); return; }
        SelectCommunicator(Inventory());
        // Accelerate the timer while retaining the real cradle and credential grant.
        Badge->ReadSeconds = .8f;
        Badge->SetExternalSpeedMultiplier(1.f);
        Place(*Host, *Badge, BadgeIndex == 2 ? FVector(125, 0, 98) : FVector(0, -230, 105));
        Interaction().ServerTryInteract(Badge);
        if (!Test.TestTrue(*FString::Printf(TEXT("B%d accepted the physical communicator"), BadgeIndex + 1),
            Badge->IsActivating())) { Finish(); return; }
        Advance(&FChapter::ReadBadge, TEXT("reading credential at source terminal"));
    }

    void ReadBadge()
    {
        if (!Badge->IsOnline()) return;
        Test.TestTrue(TEXT("Source reader sets its real restart flag and awards its credential"),
            Expedition->GetSnapshot().FacilityFlagIds.Contains(Badge->RestartedFlag)
            && Expedition->GetSnapshot().ImportantItemIds.Contains(Badge->CredentialId));
        Advance(&FChapter::RetrieveBadge, TEXT("retrieve from source cradle"), .75);
    }

    void RetrieveBadge()
    {
        if (!Badge->GetDockedItem().IsEmpty())
        {
            Interaction().ServerTryInteract(Badge);
            return;
        }
        SelectCommunicator(Inventory());
        if (!Test.TestTrue(TEXT("The same physical communicator carries the earned badge"),
            Inventory().GetActiveItem().CredentialIds.Contains(Badge->CredentialId))) { Finish(); return; }
        if (++BadgeIndex == 2) { Advance(&FChapter::HeatB3, TEXT("turning the four B3 heating valves")); return; }
        if (BadgeIndex < 3) { StartBadge(); return; }
        Expedition->GetMutableSnapshot().MarsBMBattery.ReserveSeconds = .6f;
        Expedition->SyncProgression();
        Advance(&FChapter::CheckDepleted, TEXT("natural battery depletion"));
    }

    void CheckDepleted()
    {
        if (Island->GetBattery().bPowered || !HasLighting(Server, false) || !ClientsReady([](UWorld* World)
            { return !World->GetGameState<AJTSGameState>()->FacilityFlagIds.Contains(Powered) && HasLighting(World, false); })) return;
        Test.TestEqual(TEXT("Island drains to exactly zero"), Island->GetCountdownSeconds(), 0.f);
        Test.TestTrue(TEXT("Solar keeps the aggregation terminal and emergency lighting working"),
            HasLighting(Server, false) && Terminal->Conditions->IsSatisfied());
        for (const TCHAR* Wing : {TEXT("B1"), TEXT("B2"), TEXT("B3")})
        {
            const auto* Access = Find<AJTSAutomaticAccessDoor>(Server, FString::Printf(TEXT("MC_%s_LabAccess"), Wing));
            Test.TestTrue(TEXT("Lab entry remains powered after battery depletion"), Access && Access->Conditions->IsSatisfied());
        }
        AimAt(*Terminal, FVector(0, -230, 105), FVector(0, 26, 143));
        if (Press(*Terminal, EKeys::E)) Advance(&FChapter::ActivateBR, TEXT("aggregation cradle and schematic"), .4);
    }

    void ActivateBR()
    {
        if (!Terminal->CanExecuteSecondaryInteraction(Host) || !ClientsReady([this](UWorld* World)
        {
            const auto* Copy = Find<AJTSControlTerminal>(World, Terminal->GetActorLabel());
            return Copy && Copy->GetAggregationSourceCount() == 3 && Copy->IsAggregationScreenOn();
        })) return;
        Test.TestTrue(TEXT("Docking lights all B1/B2/B3 branches on the main widget"),
            Terminal->IsAggregationScreenOn() && Terminal->GetAggregationSourceCount() == 3 && Terminal->ScreenContent->IsVisible());
        Inventory().SelectQuickbarSlot(Inventory().GetItemSlots().IndexOfByPredicate([](const FJTSItemInstance& Item)
            { return Item.ItemId == EJTSItemId::WaistLamp; }));
        if (!Inventory().IsWaistLampEquipped()) Inventory().RequestToggleWaistLamp();
        Test.TestTrue(TEXT("WaistLamp is on before the real F key"), Inventory().IsWaistLampEquipped());
        if (Press(*Terminal, EKeys::F)) Advance(&FChapter::RetrieveAndSwipe, TEXT("F grants BR without toggling lamp"), .25);
    }

    void RetrieveAndSwipe()
    {
        if (!Terminal->IsAggregationAuthorized() || !ClientsReady([this](UWorld* World)
        {
            const auto* Copy = Find<AJTSDoorNeonSign>(World, Sign->GetActorLabel());
            return Copy && Copy->Neon->GetMaterial(0) == Copy->ClearedMaterial;
        })) return;
        Test.TestTrue(TEXT("F leaves the waist lamp on and stamps BR. The green sign precedes the swipe."),
            Inventory().IsWaistLampEquipped() && Terminal->GetDockedItem().CredentialIds.Contains(Authorized)
            && Sign->Neon->GetMaterial(0) == Sign->ClearedMaterial && !Door->bOpen && Door->ExteriorSeal->IsVisible());
        if (Press(*Terminal, EKeys::E)) Advance(&FChapter::EnterBR, TEXT("retrieve and swipe at BR"), .25);
    }

    void EnterBR()
    {
        if (!bSwiped)
        {
            if (!Terminal->GetDockedItem().IsEmpty()) return;
            SelectCommunicator(Inventory());
            const FVector Reader = Door->GetActorTransform().InverseTransformPositionNoScale(Door->GetInteractionTargetWorldLocation());
            AimAt(*Door, Reader + FVector(112, 0, -30), Reader);
            IntactSeal = Door->ExteriorSeal->GetRelativeTransform();
            Test.TestTrue(TEXT("Stamped communicator can swipe BR while BM is depleted"),
                !Expedition->GetSnapshot().FacilityFlagIds.Contains(Powered) && Door->CanExecuteInteraction_Implementation(Host));
            bSwiped = Press(*Door, EKeys::E);
            return;
        }
        if (!Door->bOpen || Door->ExteriorSeal->IsVisible() || !ClientsReady([this](UWorld* World)
        {
            const auto* PeerDoor = Find<AJTSAutomaticAccessDoor>(World, Door->GetActorLabel());
            return PeerDoor && PeerDoor->bOpen && !PeerDoor->ExteriorSeal->IsVisible();
        })) return;
        Test.TestTrue(TEXT("BR seal moved and disappeared, opening the arena approach"),
            !Door->ExteriorSeal->GetRelativeTransform().Equals(IntactSeal, .1) &&
            Expedition->GetSnapshot().FacilityFlagIds.Contains(Open) && HasLighting(Server, false));
        Place(*Host, *Encounter->TriggerRoom, FVector(-1100, 0, -395));
        Advance(&FChapter::TriggerBoss, TEXT("BR front stays quiet"), Encounter->WakeDelay + .5);
    }

    void TriggerBoss()
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        Test.TestTrue(TEXT("The BR boss is present but asleep at the front of the arena"),
            IsValid(Boss) && Boss->Combat->IsDormant() && !Boss->Combat->IsEncounterActive()
            && !Boss->ShouldShowHealthBar(Host));
        Place(*Host, *Encounter->ActivationVolume, FVector(0, 100, -90));
        Advance(&FChapter::DefeatBoss, TEXT("Tuantuan wake and defeat"));
    }

    void DefeatBoss()
    {
        if (!IsValid(Encounter->ActiveBoss) || !Encounter->ActiveBoss->Combat->IsEncounterActive()) return;
        auto* Health = Encounter->ActiveBoss->Health.Get();
        Test.TestEqual(TEXT("BR health scales with the expedition crew"), Health->GetMaxHealth(), 1100.f + 400.f * (Players - 1));
        if (Encounter->ActiveBoss->Combat->GetAction() == EJTSBossAction::Phase2Transform) return;
        Encounter->ActiveBoss->TakeDamage(100000, FDamageEvent(), PC, Host);
        if (Encounter->ActiveBoss->Combat->GetAction() == EJTSBossAction::Phase2Transform) return;
        const auto& Snapshot = Expedition->GetSnapshot();
        auto* Wall = Director->BreachWall.Get();
        Test.TestTrue(TEXT("Tuantuan death immediately opens the breach before collar collection"),
            Health->IsDead() && !Encounter->bArenaClosed && Snapshot.FacilityFlagIds.Contains(Breach) && Wall->bActive
            && !Wall->Mesh->IsVisible() && !Wall->Mesh->IsCollisionEnabled() && !Snapshot.LoadedCoordinateIds.Contains(Noctis));
        Test.TestTrue(TEXT("The neck collar remains attached on the defeat frame"),
            !FindCollar(Server) && IsMarsCollarOnNeck(Encounter->ActiveBoss));
        Advance(&FChapter::CollectCollar, TEXT("collar descent, beacon and contact"));
    }

    void CollectCollar()
    {
        auto* Drop = FindCollar(Server);
        if (!Drop) return;
        Test.TestTrue(TEXT("Contact becomes available after the detached mesh settles"),
            IsMarsCollarLanded(Encounter->ActiveBoss, Drop));
        Test.TestTrue(TEXT("Collar has a strong crimson beacon and an empty notice"),
            Drop->PickupNotice.IsEmpty() && Drop->bCollectOnContact && Drop->BeaconIntensity > 1000
            && Drop->BeaconColor.R > 5.f * Drop->BeaconColor.G && Drop->FindComponentByClass<UPointLightComponent>());
        Place(*Host, *Drop, FVector(0, 0, 62));
        Host->GetCapsuleComponent()->UpdateOverlaps();
        Test.TestTrue(TEXT("Collar contact loads Mars_Noctis immediately and silently"),
            Expedition->GetSnapshot().ImportantItemIds.Contains(Collar) &&
            Expedition->GetSnapshot().LoadedCoordinateIds.Contains(Noctis) && !HasNotice(Server));
        ParkCrew();
        Advance(&FChapter::CheckNoctisOnClients, TEXT("silent Noctis replication"));
    }

    void CheckNoctisOnClients()
    {
        bSawNotice |= HasNotice(Server) || !ClientsReady([](UWorld* World) { return !HasNotice(World); });
        if (!ClientsReady([](UWorld* World)
        {
            const auto* State = World->GetGameState<AJTSGameState>();
            return State->LoadedCoordinateIds.Contains(Noctis) && State->HasImportantItem(Collar);
        })) return;
        Test.TestFalse(TEXT("No local or remote viewport displays a story popup during the unlock"), bSawNotice);
        Advance(&FChapter::CheckSwarm, TEXT("seven breach robots reach their route stations"));
    }

    void CheckSwarm()
    {
        const auto Drones = Director->GetWaveDrones();
        if (Drones.Num() != 7 || !ClientsReady([this](UWorld* World)
        {
            const auto* State = World->GetGameState<AJTSGameState>();
            return LivingDrones(World, Server) == 7 && State->LoadedCoordinateIds.Contains(Noctis)
                && State->HasImportantItem(Collar) && State->FacilityFlagIds.Contains(Breach);
        })) return;
        if (!MarsWaveAtStations(*Director)) return;
        Test.TestFalse(TEXT("No local or remote viewport displays a story popup"), HasNotice(Server)
            || !ClientsReady([](UWorld* World) { return !HasNotice(World); }));
        for (int32 Index = 0; Index < Drones.Num(); ++Index)
        {
            const FVector Station = Director->GetActorTransform().TransformPositionNoScale(Director->Routes[Index].Waypoints.Last());
            Test.TestTrue(TEXT("Robot reached its authored BM / Hall / Hub / Lift station"),
                FVector::Dist(Station, Drones[Index]->GetActorLocation()) < 80.);
        }
        Pursuer = Drones.Last();
        EnemyStart = Pursuer->GetActorLocation();
        Place(*Host, *Pursuer, FVector::ZeroVector);
        Host->SetActorLocation(MarsGuardApproach(*Director, *Pursuer), false, nullptr, ETeleportType::TeleportPhysics);
        // The hit must be real, but a base-health pawn would die and drop the expedition tools.
        Host->GetHealthComponent()->SetMaxHealth(100.f);
        Host->GetHealthComponent()->SetInvulnerable(false);
        HealthBefore = Host->GetHealthComponent()->GetHealth();
        Advance(&FChapter::CheckPursuit, TEXT("Medium robot pursues and attacks"));
    }

    void CheckPursuit()
    {
        if (!CheckMarsGuardHit(*Pursuer, EnemyStart, Host->GetHealthComponent()->GetHealth(), HealthBefore)) return;
        Test.TestTrue(TEXT("A station drone leaves its route, pursues and damages the player"),
            !Host->GetHealthComponent()->IsDead() && Pursuer->GetMarsRobot()->GetTier() == EJTSRobotTier::Medium
            && FVector::Dist(Pursuer->GetActorLocation(), EnemyStart) > 75.);
        Pursuer->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000, PC, Host, true);
        Host->GetHealthComponent()->SetInvulnerable(true);
        ParkCrew();

        // Stow the lamp to make room for feedstock while keeping the stamped communicator.
        Inventory().TryRemoveItem(EJTSItemId::WaistLamp, 1);
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(199, 0, 0));
        Advance(&FChapter::CheckRestore, TEXT("recharge, snapshot save and restore"));
    }

    void CheckRestore()
    {
        if (!bReloaded)
        {
            if (Inventory().GetItemCount(EJTSItemId::Vermicake) != 0) return;
            if (!Island->GetBattery().bPowered)
            {
                if (!Test.TestTrue(TEXT("Carry the next cake for the final recharge"),
                    Inventory().TryAddItemById(EJTSItemId::Vermicake, 1))) { Finish(); return; }
                Interaction().ServerTryInteract(Hopper);
                return;
            }

            if (!Test.TestTrue(TEXT("Recharged battery saves with six living drone slots"),
                Island->GetBattery().bPowered && LivingDrones(Server, Server) == 6 && Expedition->SaveNow())) { Finish(); return; }
            const auto SavedBattery = Expedition->GetSnapshot().MarsBMBattery;
            const uint32 DefeatedSlots = Expedition->GetSnapshot().BreachSwarmDefeatedSlots.FindRef(Director->WaveId);
            Test.TestTrue(TEXT("Exactly one drone slot is retired"), std::popcount(DefeatedSlots) == 1);
            auto& Live = Expedition->GetMutableSnapshot();
            Live.MarsBMBattery = {};
            for (const auto Flag : {Powered, Authorized, Open, Breach}) Live.FacilityFlagIds.Remove(Flag);
            Live.ImportantItemIds.Remove(Collar);
            Live.LoadedCoordinateIds.Remove(Noctis);
            Live.BreachSwarmDefeatedSlots.Reset();
            if (!Test.TestTrue(TEXT("Reload the serialized expedition"), Expedition->LoadExpeditionSlot(4))) { Finish(); return; }
            const auto& Restored = Expedition->GetSnapshot();
            Test.TestTrue(TEXT("Disk restores battery, upgrade stack, BR, breach, collar and Noctis together"),
                Restored.MarsBMBattery.bPowered && Restored.MarsBMBattery.UpgradeStacks == SavedBattery.UpgradeStacks
                && Restored.MarsBMBattery.CrewSize == SavedBattery.CrewSize
                && Restored.MarsBMBattery.CapacityStage == SavedBattery.CapacityStage
                && Restored.MarsBMBattery.ReserveSeconds == SavedBattery.ReserveSeconds
                && Restored.FacilityFlagIds.Contains(Powered) && Restored.FacilityFlagIds.Contains(Authorized)
                && Restored.FacilityFlagIds.Contains(Open) && Restored.FacilityFlagIds.Contains(Breach)
                && Restored.ImportantItemIds.Contains(Collar) && Restored.LoadedCoordinateIds.Contains(Noctis)
                && Restored.BreachSwarmDefeatedSlots.FindRef(Director->WaveId) == DefeatedSlots);
            Test.TestTrue(TEXT("Load keeps the route unlocked and never replays the boss reward or wave"),
                Director->BreachWall->bActive && Door->bAuthorized && !FindCollar(Server) && LivingDrones(Server, Server) == 6);
            bReloaded = true;
        }
        if (!ClientsReady([this](UWorld* World)
        {
            const auto* State = World->GetGameState<AJTSGameState>();
            return LivingDrones(World, Server) == 6 && State->FacilityFlagIds.Contains(Powered)
                && State->FacilityFlagIds.Contains(Authorized) && State->FacilityFlagIds.Contains(Open)
                && State->FacilityFlagIds.Contains(Breach) && State->HasImportantItem(Collar) && State->LoadedCoordinateIds.Contains(Noctis);
        })) return;
        Finish();
    }

    void CheckGeometry()
    {
        auto* Wall = Director->BreachWall.Get();
        Test.TestTrue(TEXT("BM barrier is solid BlockAll, non-damageable and closed on solar"), !Wall->bActive
            && Wall->Mesh->GetCollisionProfileName() == TEXT("BlockAll") && Wall->Mesh->IsCollisionEnabled() && !Wall->CanBeDamaged());
        const FTransform Frame = Wall->GetActorTransform();
        for (const double Y : {-230., 0., 230.})
            for (const double Z : {-150., 0., 150.})
                CheckTraversal(*Server, *Wall, Frame.TransformPositionNoScale(FVector(-110, Y, Z)),
                    Frame.TransformPositionNoScale(FVector(110, Y, Z)), Frame.GetRotation());
        UGameplayStatics::ApplyDamage(Wall, 100000, PC, Host, nullptr);
        Test.TestTrue(TEXT("Weapon damage cannot release the barrier"), !Wall->bActive && Wall->Mesh->IsCollisionEnabled());
        Test.TestTrue(TEXT("Clients also retain the closed, solid breach wall"), ClientsReady([Wall](UWorld* World)
        {
            const auto* Copy = Find<AJTSFacilityController>(World, Wall->GetActorLabel());
            return Copy && !Copy->bActive && Copy->Mesh->IsCollisionEnabled();
        }));

        CheckPlanetSignature();
        for (int32 Index = 1; Index <= 3; ++Index)
        {
            const FString Wing = FString::Printf(TEXT("B%d"), Index);
            for (const TCHAR* Face : {TEXT("OuterRoof"), TEXT("N_Outer_End"), TEXT("S_Outer_End"), TEXT("E_Outer_End"), TEXT("W_Outer_End")})
            {
                auto* Part = Find<AActor>(Server, FString::Printf(TEXT("MC_S22_%s_%s"), *Wing, Face));
                if (!Test.TestNotNull(*FString::Printf(TEXT("%s sealed boundary %s"), *Wing, Face), Part)) continue;
                auto* Mesh = Part->FindComponentByClass<UStaticMeshComponent>();
                if (!Test.TestNotNull(TEXT("Boundary has a solid mesh"), Mesh)) continue;
                const FVector Extents = Part->GetActorScale3D().GetAbs();
                const FVector Normal = Extents.Z < FMath::Min(Extents.X, Extents.Y) ? Part->GetActorUpVector()
                    : Extents.X < Extents.Y ? Part->GetActorForwardVector() : Part->GetActorRightVector();
                const double Span = 50. * Extents.GetMin() + 80.;
                FHitResult Hit;
                const FVector Position = Part->GetActorLocation();
                Test.TestTrue(*FString::Printf(TEXT("%s blocks traversal in both directions"), *Part->GetActorLabel()),
                    Mesh->GetCollisionResponseToChannel(ECC_Pawn) == ECR_Block
                    && Mesh->LineTraceComponent(Hit, Position - Normal * Span, Position + Normal * Span, FCollisionQueryParams())
                    && Mesh->LineTraceComponent(Hit, Position + Normal * Span, Position - Normal * Span, FCollisionQueryParams()));
            }
        }

        const FVector Reader = Door->GetActorTransform().InverseTransformPositionNoScale(Door->GetInteractionTargetWorldLocation());
        AimAt(*Door, Reader + FVector(112, 0, -30), Reader);
        SelectCommunicator(Inventory());
        Test.TestTrue(TEXT("Player is in range on the correct side of the BR reader"), Door->CanInteract_Implementation(Host));
        Test.TestFalse(TEXT("The BR reader refuses to scan before authorization"), Door->CanExecuteInteraction_Implementation(Host));
        CheckBRBlocker();
        Expedition->SetFacilityFlag(Authorized);
        Inventory().SelectQuickbarSlot(1);
        Test.TestFalse(TEXT("Shared authorization without holding a communicator cannot start a scan"),
            Door->CanExecuteInteraction_Implementation(Host));
        SelectCommunicator(Inventory());
        Test.TestTrue(TEXT("An unstamped communicator can be scanned when the station has authorized BR"),
            Door->CanExecuteInteraction_Implementation(Host));
        if (Press(*Door, EKeys::E)) Advance(&FChapter::CheckDenied, TEXT("denying the unstamped BR swipe"));
    }

    void CheckBRBlocker()
    {
        const FVector Center = Door->GetActorLocation() + Door->GetActorUpVector() * 130.;
        const FVector Arm = Door->GetActorForwardVector() * 120.;
        CheckTraversal(*Server, *Door, Center - Arm, Center + Arm, Door->GetActorQuat());
    }

    void CheckDenied()
    {
        if (Door->ReaderState != EJTSAccessReaderState::Denied) return;
        Test.TestTrue(TEXT("A failed swipe leaves the seal intact and the passage locked"),
            !Door->bOpen && Door->ExteriorSeal->IsVisible() && !Expedition->GetSnapshot().FacilityFlagIds.Contains(Open));
        CheckBRBlocker();
        Finish();
    }

    void CheckPlanetSignature()
    {
        constexpr TCHAR SurfacePackage[] = TEXT("/Game/Space/Planets/MarsSystem/Mars/SM_Mars");
        const FString MeshFile = FPackageName::LongPackageNameToFilename(SurfacePackage, FPackageName::GetAssetPackageExtension());
        Test.TestEqual(TEXT("Planet vertices and cooked collision match the two-LOD Mars V2 mesh package"),
            LexToString(FMD5Hash::HashFile(*MeshFile)).ToLower(), FString(TEXT("70f4ca525af4cc3528c2f65ff3796cc5")));
        auto* Package = LoadPackage(nullptr, Map, LOAD_None);
        auto* EditorWorld = Package ? UWorld::FindWorldInPackage(Package) : nullptr;
        const auto* Anchor = EditorWorld ? Find<AJTSPlanetAnchor>(EditorWorld, TEXT("Mars_PlanetAnchor")) : nullptr;
        const auto* Surface = Anchor ? Anchor->GetGameplaySurfaceActor() : nullptr;
        const auto* Mesh = Surface ? Surface->FindComponentByClass<UStaticMeshComponent>() : nullptr;
        if (!Test.TestNotNull(TEXT("Saved Mars surface mesh component"), Mesh)) return;
        Test.TestTrue(TEXT("Mars surface placement, collision and radius match the Mars V2 planet signature"),
            Mesh->GetStaticMesh() && Mesh->GetStaticMesh()->GetOutermost()->GetName() == SurfacePackage
            && Mesh->GetStaticMesh()->GetNumLODs() == 2 && Mesh->GetStaticMesh()->GetNumTriangles(0) == 68628
            && Mesh->GetStaticMesh()->GetNumTriangles(1) == 25999
            && Surface->GetFName() == TEXT("StaticMeshActor_4")
            && Surface->GetActorLocation().Equals(FVector(12277952.050, 12377575.337, 12202869.859), .001)
            && Surface->GetActorLocation().Equals(Anchor->GetPlanetCenter(), .001)
            && Surface->GetActorRotation().Equals(FRotator::ZeroRotator, .001)
            && Surface->GetActorScale3D().Equals(FVector::OneVector, .001)
            && Mesh->GetCollisionEnabled() == ECollisionEnabled::QueryAndPhysics && Mesh->GetCollisionProfileName() == TEXT("Custom")
            && Anchor->GetActorScale3D().Equals(FVector::OneVector) && FMath::IsNearlyEqual(Anchor->GetApproximateRadius(), 49561.03125f));
    }

    void CheckTraversal(UWorld& World, const AActor& Expected, FVector Start, FVector End, FQuat Rotation)
    {
        const FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsV3Integrity), false, Host);
        FHitResult Hit;
        Test.TestTrue(*FString::Printf(TEXT("%s blocks visibility line"), *Expected.GetActorLabel()),
            World.LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, Query) && Hit.GetActor() == &Expected);
        Test.TestTrue(*FString::Printf(TEXT("%s blocks a player-sized sweep"), *Expected.GetActorLabel()),
            World.SweepSingleByChannel(Hit, Start, End, Rotation, ECC_Pawn, FCollisionShape::MakeCapsule(30, 74), Query)
            && Hit.GetActor() == &Expected);
    }

    FAutomationTestBase& Test;
    int32 Players;
    bool bIntegrity;
    FString Prefix = TEXT("MarsV3Step6_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FString OldPrefix, OldName;
    TSharedPtr<FMarsTestLoadoutGuard> Loadout;
    FDelegateHandle Admission;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    void (FChapter::*Step)() = &FChapter::Connect;
    const TCHAR* StageName = TEXT("PIE connection");
    double Deadline = 0., After = 0.;
    UWorld* Server = nullptr;
    TArray<UWorld*> Clients;
    TArray<AJTSCharacter*> Crew;
    AJTSPlayerController* PC = nullptr;
    AJTSCharacter* Host = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    ACameraActor* Camera = nullptr;
    AJTSBMControlIsland* Island = nullptr;
    AJTSBMPanelButton *Power = nullptr, *Button = nullptr;
    AJTSBMIntakeHopper* Hopper = nullptr;
    AJTSB3Bridge* Bridge = nullptr;
    int32 ValveIndex = 0;
    AJTSWindrowTurner* Turner = nullptr;
    FVector TurnerLegStart = FVector::ZeroVector;
    AJTSControlTerminal *Terminal = nullptr, *Badge = nullptr;
    AJTSAutomaticAccessDoor* Door = nullptr;
    AJTSDoorNeonSign* Sign = nullptr;
    AJTSBreachSwarmDirector* Director = nullptr;
    AJTSNestBossEncounter* Encounter = nullptr;
    AJTSInteriorZone* Parking = nullptr;
    AJTSPlanetSurfaceCreature* Pursuer = nullptr;
    FTransform IntactSeal;
    FVector EnemyStart;
    EJTSBMUpgrade Selected = EJTSBMUpgrade::Count;
    float ReserveBeforeEfficientIntake = 0.f;
    int32 BadgeIndex = 0;
    float HealthBefore = 0;
    bool bSawFlicker = false, bReturning = false, bSwiped = false, bSawNotice = false, bReloaded = false;
};
}

IMPLEMENT_COMPLEX_AUTOMATION_TEST(FJTSMarsV3FullChapter, "JTS.Mars.V3Step6.FullChapterE2E",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

void FJTSMarsV3FullChapter::GetTests(TArray<FString>& Names, TArray<FString>& Commands) const
{
    for (const int32 Players : {1, 2, 3, 4})
    {
        Names.Add(FString::Printf(TEXT("%dPlayer"), Players));
        Commands.Add(FString::FromInt(Players));
    }
}

bool FJTSMarsV3FullChapter::RunTest(const FString& Parameters)
{
    ADD_LATENT_AUTOMATION_COMMAND(MarsV3Chapter::FChapter(*this, FCString::Atoi(*Parameters), false));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3Integrity, "JTS.Mars.V3Step6.AntiBypassAndIntegrity",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3Integrity::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(MarsV3Chapter::FChapter(*this, 2, true));
    return true;
}

#endif
