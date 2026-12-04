#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Algo/Count.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "EnhancedInputComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/Light.h"
#include "Engine/NetConnection.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/TextRenderActor.h"
#include "Engine/TriggerBox.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "InputMappingContext.h"
#include "Kismet/GameplayStatics.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSBossCombatComponent.h"
#include "space/Components/JTSBossPhaseComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHandScannerComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Components/JTSShipDockComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Interaction/JTSMeleeTarget.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Items/JTSReadableDocument.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSBossHealthWidget.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/Planets/Mars/JTSDustDevil.h"
#include "space/Planets/Mars/JTSDustDevilSpawner.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/World/Facility/JTSFacilityPowerReveal.h"
#include "space/Planets/Mars/JTSHubStatusPillar.h"
#include "space/World/Facility/JTSInteriorTransit.h"
#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSItemSupplyRack.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/Planets/Mars/JTSMarsUndergroundVisuals.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEnemySettlement.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
constexpr TCHAR MarsMap[] = TEXT("/Game/Space/Maps/L_SpaceWorld");

bool IsMarsActor(const AActor* Actor)
{
    for (; Actor; Actor = Actor->GetAttachParentActor())
    {
        const FString& Label = Actor->GetActorLabel();
        if (Label.StartsWith(TEXT("MC_")) || Label.StartsWith(TEXT("Mars_"))
            || Label.StartsWith(TEXT("MarI_")) || Label.StartsWith(TEXT("MarII_"))
            || Actor->GetFolderPath().ToString().StartsWith(TEXT("MarsChapter")) || Actor->ActorHasTag(TEXT("Mars")))
            return true;
    }
    return false;
}

bool HasReadableDocument(const AJTSCharacter* Player)
{
    const auto* Property = FindFProperty<FObjectProperty>(AJTSPlayerController::StaticClass(), TEXT("ReadableDocumentWidget"));
    return Property && Property->GetObjectPropertyValue_InContainer(Player->GetController());
}

struct FMarsSettlementView : AJTSPlanetEnemySettlement
{
    static const auto& Enemies(const AJTSPlanetEnemySettlement& Settlement)
    {
        return Settlement.*(&FMarsSettlementView::SpawnedEnemies);
    }

    static int32 VisibleMouths(const AJTSPlanetEnemySettlement& Settlement)
    {
        int32 Count = 0;
        for (const AActor* Anchor : Settlement.*(&FMarsSettlementView::SpawnAnchors))
            if (Anchor && !Anchor->IsHidden()) ++Count;
        return Count;
    }
};

enum class EMarsMVPScenario { Full, Replication, SeedVaultReveal, TuantuanRetreat };

class FMarsMVPFlow : public IAutomationLatentCommand
{
public:
    explicit FMarsMVPFlow(FAutomationTestBase& InTest, EMarsMVPScenario Scenario)
        : Test(InTest), SavePrefix(TEXT("MarsMVP_") + FGuid::NewGuid().ToString(EGuidFormats::Digits))
    {
        // SpaceWorld normally receives an already-admitted party through seamless travel.
        // Temporarily admit the local PIE peer when starting directly on the destination map.
        Admission = FWorldDelegates::OnWorldTickStart.AddLambda([this](UWorld* World, ELevelTick, float)
        {
            if (World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
            if (auto* State = World->GetGameState<AJTSGameState>())
            {
                auto* Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
                Expedition->SaveSlotPrefix = SavePrefix;
                Expedition->SaveSlotName = SavePrefix;
                if (auto* Mode = World->GetAuthGameMode<AJTSGameplayGameModeBase>())
                    if (const auto* Property = FindFProperty<FBoolProperty>(AJTSGameplayGameModeBase::StaticClass(), TEXT("bRequireMatchingBuildVersion")))
                        Property->SetPropertyValue_InContainer(Mode, false);
                State->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
                State->SetAcceptingNewPlayers(true);
            }
        });
        Wait(TEXT("Real L_SpaceWorld ListenServer, remote client and two possessed avatars"), [this]
        {
            for (const FWorldContext& Context : GEngine->GetWorldContexts())
            {
                UWorld* World = Context.World();
                if (Context.WorldType != EWorldType::PIE || !World || !World->GetMapName().Contains(TEXT("L_SpaceWorld"))) continue;
                if (World->GetNetMode() == NM_ListenServer) Server = World;
                if (World->GetNetMode() == NM_Client) Client = World;
            }
            if (!Server || !Client || !Client->GetNetDriver() || !Server->GetNetDriver()) return false;
            auto* State = Server->GetGameState<AJTSGameState>();
            if (!State || !Client->GetGameState<AJTSGameState>()) return false;
            auto* HostController = Server->GetFirstPlayerController();
            auto* ClientController = Client->GetFirstPlayerController();
            if (auto* Ship = State->GetActiveSpacecraft())
            {
                for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
                    if (auto* PC = It->Get()) Ship->TryDisembarkPlayerForController(PC);
            }
            Host = HostController ? Cast<AJTSCharacter>(HostController->GetPawn()) : nullptr;
            Peer = ClientController ? Cast<AJTSCharacter>(ClientController->GetPawn()) : nullptr;
            if (!Host || !Peer || Peer->HasAuthority()) return false;
            Guest = nullptr;
            for (FConstPlayerControllerIterator It = Server->GetPlayerControllerIterator(); It; ++It)
                if (auto* PC = It->Get(); PC && !PC->IsLocalController())
                    Guest = Cast<AJTSCharacter>(PC->GetPawn());
            if (!Guest || Guest == Host || Host->IsBoarded() || Guest->IsBoarded()) return false;
            FWorldDelegates::OnWorldTickStart.Remove(Admission);
            State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
            State->SetAcceptingNewPlayers(false);
            return true;
        }, 75);
        if (Scenario == EMarsMVPScenario::SeedVaultReveal)
        {
            QueueSeedVaultRevealReplication();
            return;
        }
        if (Scenario == EMarsMVPScenario::TuantuanRetreat)
        {
            QueueTuantuanRetreat();
            return;
        }
        QueueMapAndBypasses();
        if (Scenario == EMarsMVPScenario::Replication)
        {
            QueueReplication();
            return;
        }
        QueueSurface();
        QueueHubAndWings();
        QueueB3();
        QueueB4();
        QueueVault();
        QueueFinale();
    }

    ~FMarsMVPFlow() override
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        UGameplayStatics::DeleteGameInSlot(SavePrefix + TEXT("_04"), 0);
    }

    bool Update() override
    {
        if (!PlaySettings)
        {
            PlaySettings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            PlaySettings->SetPlayNetMode(PIE_ListenServer);
            PlaySettings->SetPlayNumberOfClients(2);
            PlaySettings->SetRunUnderOneProcess(true);
            PlaySettings->bLaunchSeparateServer = false;
            PlaySettings->EnableGameSound = false;
            FRequestPlaySessionParams Request;
            Request.EditorPlaySettings = PlaySettings.Get();
            Request.GlobalMapOverride = MarsMap;
            Request.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Request);
            return false;
        }
        if (bFinished || !Steps.IsValidIndex(StepIndex))
        {
            if (GEditor->PlayWorld)
            {
                GEditor->RequestEndPlayMap();
                return false;
            }
            return true;
        }
        const FStep& Step = Steps[StepIndex];
        const double Now = FPlatformTime::Seconds();
        if (StepStarted == 0) StepStarted = Now;
        if (Step.Ready())
        {
            Test.AddInfo(Step.Name);
            UE_LOG(LogTemp, Display, TEXT("Mars MVP completed step: %s"), *Step.Name);
            ++StepIndex;
            StepStarted = 0;
        }
        else if (Now - StepStarted > Step.Timeout)
        {
            Test.AddError(FString::Printf(TEXT("Timed out: %s"), *Step.Name));
            if (Step.bStopOnTimeout) bFinished = true;
            ++StepIndex;
            StepStarted = 0;
        }
        return false;
    }

private:
    struct FStep
    {
        FString Name;
        TFunction<bool()> Ready;
        double Timeout;
        bool bStopOnTimeout;
    };

    void Wait(const TCHAR* Name, TFunction<bool()> Ready, double Timeout = 12, bool bStopOnTimeout = true)
    {
        Steps.Add({Name, MoveTemp(Ready), Timeout, bStopOnTimeout});
    }

    void Act(const TCHAR* Name, TFunction<void()> Action)
    {
        Wait(Name, [Action = MoveTemp(Action)] { Action(); return true; });
    }

    template <typename T>
    T* Find(const TCHAR* Label, UWorld* World = nullptr) const
    {
        for (TActorIterator<T> It(World ? World : Server); It; ++It)
            if (It->GetActorLabel() == Label) return *It;
        return nullptr;
    }

    template <typename T>
    T* Replica(const T* Actor) const
    {
        return Find<T>(*Actor->GetActorLabel(), Client);
    }

    AJTSGameState* State() const { return Server->GetGameState<AJTSGameState>(); }
    AJTSGameState* ClientState() const { return Client->GetGameState<AJTSGameState>(); }
    UJTSExpeditionSubsystem* Expedition() const { return Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>(); }
    UJTSMarsPerceptionSubsystem* Perception() const { return Server->GetSubsystem<UJTSMarsPerceptionSubsystem>(); }
    bool Flag(FName Id) const { return State()->FacilityFlagIds.Contains(Id); }
    UInteractionComponent* Input(AJTSCharacter* Player) const { return Player->FindComponentByClass<UInteractionComponent>(); }
    UJTSInventoryComponent* Inventory() const { return Host->GetInventoryComponent(); }

    void Place(AJTSCharacter* Player, const FVector& Position, const FVector& Facing)
    {
        const FVector Up = Mars->GetRadialUpVector(Position);
        const FRotator Rotation = FRotationMatrix::MakeFromZX(Up, Facing - Position).Rotator();
        Player->SetGameplayPlanet(Mars);
        Player->GetCharacterMovement()->StopMovementImmediately();
        Player->SetActorLocationAndRotation(Position, Rotation, false, nullptr, ETeleportType::TeleportPhysics);
        Player->InitializePlanetFrame();
        if (auto* PC = Player->GetController()) PC->SetControlRotation((Facing - Player->GetPawnViewLocation()).Rotation());
    }

    void Near(AActor* Target, FVector Offset = FVector(125, 0, 98), AJTSCharacter* Player = nullptr)
    {
        Place(Player ? Player : Host, Target->GetActorTransform().TransformPositionNoScale(Offset), Target->GetActorLocation());
    }

    void Use(AActor* Target, AJTSCharacter* Player = nullptr)
    {
        Player = Player ? Player : Host;
        Test.TestTrue(*FString::Printf(TEXT("%s accepts interaction"), *Target->GetActorLabel()),
            IInteractable::Execute_CanExecuteInteraction(Target, Player));
        IInteractable::Execute_Interact(Target, Player);
    }

    void Hold(AActor* Target, AJTSCharacter* Player = nullptr)
    {
        Input(Player ? Player : Host)->ServerBeginInteractionHold(Target);
    }

    bool OnClient(const AJTSAutomaticAccessDoor* Door, bool bOpen) const
    {
        const auto* Remote = Replica(Door);
        return Remote && !Remote->HasAuthority() && Remote->bOpen == bOpen && Remote->bAuthorized == Door->bAuthorized;
    }

    void SwipeVaultReader()
    {
        const FVector Approach = Vault->GetActorTransform().TransformPositionNoScale(FVector(275, 90, 100));
        const FVector Target = Vault->GetInteractionTargetWorldLocation();
        Place(Host, Approach, Target);
        FMinimalViewInfo Aim;
        Aim.Location = Host->GetPawnViewLocation();
        Aim.Rotation = (Target - Aim.Location).Rotation();
        CastChecked<APlayerController>(Host->GetController())->PlayerCameraManager->SetCameraCachePOV(Aim);
        Test.TestTrue(TEXT("The seed vault reader accepts the normal player interaction"), Input(Host)->TryInteract());
        Test.TestTrue(TEXT("The visible reader starts the server scan"), Vault->ReaderState == EJTSAccessReaderState::Reading);
    }

    bool VaultNeonMatches(const AJTSDoorNeonSign* Sign) const
    {
        if (!Sign || Sign->ClearedFlags.Num() != 4) return false;
        for (int32 Index = 0; Index < Sign->ClearedFlags.Num(); ++Index)
        {
            const auto* Mesh = Sign->GetNeonSlot(Index);
            const auto* Wash = Sign->GetWallWashSlot(Index);
            const bool bCleared = Flag(Sign->ClearedFlags[Index]);
            if (!Mesh || !Mesh->IsVisible() || Mesh->GetMaterial(0) != (bCleared ? Sign->ClearedMaterial : Sign->LockedMaterial)
                || !Wash || !Wash->IsVisible() || (Wash->GetLightColor().G > Wash->GetLightColor().R) != bCleared) return false;
        }
        return true;
    }

    bool BlocksPawn(const AJTSAutomaticAccessDoor* Door) const
    {
        for (auto* Leaf : {Door->LeftLeaf.Get(), Door->RightLeaf.Get()})
        {
            FHitResult Hit;
            const FVector Center = Leaf->Bounds.Origin;
            const FVector Span = Door->GetActorForwardVector() * 85;
            if (Leaf->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block
                || !Leaf->LineTraceComponent(Hit, Center - Span, Center + Span, FCollisionQueryParams::DefaultQueryParam)) return false;
        }
        return true;
    }

    void ReportNetState(AActor* ServerActor) const
    {
        auto* Controller = CastChecked<APlayerController>(Guest->GetController());
        auto* Connection = Controller->GetNetConnection();
        FVector View;
        FRotator Rotation;
        Controller->GetPlayerViewPoint(View, Rotation);
        UE_LOG(LogTemp, Display, TEXT("Mars MVP net %s: guest distance %.1f, peer distance %.1f, view %s distance %.1f, relevant %d, channel %d, dormancy %d, replicated %d"),
            *ServerActor->GetActorLabel(), Guest->GetDistanceTo(ServerActor), FVector::Dist(Peer->GetActorLocation(), ServerActor->GetActorLocation()),
            *View.ToCompactString(), FVector::Dist(View, ServerActor->GetActorLocation()),
            ServerActor->IsNetRelevantFor(Controller, Guest, View), Connection && Connection->FindActorChannelRef(ServerActor),
            int32(ServerActor->NetDormancy), ServerActor->GetIsReplicated());
    }

    void QueueMapAndBypasses();
    void QueueSurface();
    void QueueHubAndWings();
    void QueueB3();
    void QueueB4();
    void QueueVault();
    void QueueFinale();
    void QueueReplication();
    void QueueSeedVaultRevealReplication();
    void QueueTuantuanRetreat();
    void QueueTerminal(int32 Wing);
    void QueueB1Table();
    void CheckSupplies(const TCHAR* FoodLabel, const TCHAR* WaterLabel);

    void NearDock(AJTSCharacter* Player);

    FAutomationTestBase& Test;
    const FString SavePrefix;
    FDelegateHandle Admission;
    TStrongObjectPtr<ULevelEditorPlaySettings> PlaySettings;
    TArray<FStep> Steps;
    int32 StepIndex = 0;
    double StepStarted = 0;
    bool bFinished = false;
    bool bReportedTerminalState = false;
    UWorld* Server = nullptr;
    UWorld* Client = nullptr;
    AJTSCharacter* Host = nullptr;
    AJTSCharacter* Guest = nullptr;
    AJTSCharacter* Peer = nullptr;
    AJTSPlanetAnchor* Mars = nullptr;
    AJTSPortableCredentialDock* Dock = nullptr;
    AJTSAutomaticAccessDoor* EastDoor = nullptr;
    AJTSAutomaticAccessDoor* Vault = nullptr;
    AJTSDoorNeonSign* VaultSign = nullptr;
    AJTSAutomaticAccessDoor* TunnelGate = nullptr;
    AJTSPhysicalElevatorButton* Lift = nullptr;
    AJTSInteriorTransit* Shortcut = nullptr;
    AJTSInteriorTransit* ShortcutOutside = nullptr;
    AJTSDoorNeonSign* Signs[4]{};
    AJTSControlBeaconLight* Beacons[4]{};
    AJTSIcePoolGrid* Pool = nullptr;
    AJTSB3Bridge* Bridge = nullptr;
    AJTSFeederDevice* Feeder = nullptr;
    AJTSControlTerminal* Terminals[4]{};
    AJTSFacilityController* Sectors[3]{};
    AJTSWindrowTurner* Turners[6]{};
    AJTSPlanetEnemySettlement* Worms = nullptr;
    AJTSNestBossEncounter* Encounter = nullptr;
    AJTSPlanetBoss* ClientBoss = nullptr;
    FTransform BossHome;
    FVector VaultInside = FVector::ZeroVector;
    FVector VaultOutside = FVector::ZeroVector;
    TArray<TWeakObjectPtr<AActor>> BossSummons;
    TWeakObjectPtr<AJTSWorldPickupActor> Dropped;
    AJTSBioFuelCell* FuelCell = nullptr;
    TWeakObjectPtr<AJTSPlanetSurfaceCreature> B2Moth;
    AJTSInsectTrap* B2Trap = nullptr;
    TMap<TWeakObjectPtr<AActor>, double> RallyDistances[3];
    FGuid Communicator;
    double Mark = 0;
    float B1Health = 0.f;
    FVector ReplicationTurnerStart = FVector::ZeroVector;
    int32 HoleIndex = INDEX_NONE;
};

void FMarsMVPFlow::NearDock(AJTSCharacter* Player)
{
    const auto* Mount = CastChecked<AJTSShipDockActor>(Dock->GetOwner());
    const FVector Target = Dock->GetInteractionTargetWorldLocation();
    const FVector Front = Mount->ScreenAnchor->GetRightVector();
    const FVector Up = Mount->GetActorUpVector();
    for (double Lateral : {91., 0., -91., 150., -150.})
    {
        const FVector Position = Mount->GetScreenWorldLocation() + Mount->GetActorForwardVector() * Lateral
            + Front * 120 - Up * 95;
        Place(Player, Position, Target);
        if (Dock->CanInteract_Implementation(Player)) return;
    }
    for (double Lateral : {0., 80., -80.})
    {
        Place(Player, Target + Front * 145 + Mount->GetActorForwardVector() * Lateral, Target);
        if (Dock->CanInteract_Implementation(Player)) return;
    }
}

void FMarsMVPFlow::QueueMapAndBypasses()
{
    Wait(TEXT("Locate placed progression actors and the ship's communicator dock"), [this]
    {
        for (TActorIterator<AJTSPlanetAnchor> It(Server); It; ++It)
            if (It->GetPlanetId() == TEXT("Mars")) Mars = *It;
        for (TActorIterator<AJTSPortableCredentialDock> It(Server); It; ++It)
            if (Cast<AJTSShipDockActor>(It->GetOwner())) Dock = *It;
        if (!Mars || !Dock) return false;

        EastDoor = Find<AJTSAutomaticAccessDoor>(TEXT("MC_R_EcologyEntranceDoor"));
        Vault = Find<AJTSAutomaticAccessDoor>(TEXT("MC_SeedVault_Door"));
        VaultSign = Find<AJTSDoorNeonSign>(TEXT("MC_R2_Hub_SeedVault_Neon"));
        TunnelGate = Find<AJTSAutomaticAccessDoor>(TEXT("MC_B4_TunnelGate"));
        Lift = Find<AJTSPhysicalElevatorButton>(TEXT("MC_Station_Elevator"));
        Shortcut = Find<AJTSInteriorTransit>(TEXT("MC_B4_Shortcut"));
        ShortcutOutside = Find<AJTSInteriorTransit>(TEXT("MC_B4_SurfaceShortcut"));
        Pool = Find<AJTSIcePoolGrid>(TEXT("MC_MVP_B3_IcePoolGrid"));
        Bridge = Find<AJTSB3Bridge>(TEXT("MC_MVP_B3_Bridge"));
        Feeder = Find<AJTSFeederDevice>(TEXT("MC_MVP_B3_Feeder_EntryWest"));
        Worms = Find<AJTSPlanetEnemySettlement>(TEXT("MC_B4_Worms"));
        FuelCell = Find<AJTSBioFuelCell>(TEXT("MC_MVP_B4_BioFuelCell"));
        Encounter = Find<AJTSNestBossEncounter>(TEXT("MC_Encounter_Tuantuan"));
        for (int32 Index = 0; Index < 4; ++Index)
        {
            Terminals[Index] = Find<AJTSControlTerminal>(*FString::Printf(TEXT("MC_B%d_ControlTerminal"), Index + 1));
            Signs[Index] = Find<AJTSDoorNeonSign>(*FString::Printf(TEXT("MC_R2_Hub_B%d_Neon"), Index + 1));
            Beacons[Index] = Find<AJTSControlBeaconLight>(*FString::Printf(TEXT("MC_R2_B%d_Beacon"), Index + 1));
        }
        for (int32 Index = 0; Index < 3; ++Index)
            Sectors[Index] = Find<AJTSFacilityController>(*FString::Printf(TEXT("MC_Sector_%c"), TCHAR('A' + Index)));
        for (int32 Index = 0; Index < 6; ++Index)
            Turners[Index] = Find<AJTSWindrowTurner>(*FString::Printf(TEXT("MC_MVP_B4_Turner_%02d"), Index + 1));

        const AActor* Required[] = {EastDoor, Vault, VaultSign, TunnelGate, Lift, Shortcut, ShortcutOutside,
            Signs[0], Signs[1], Signs[2], Signs[3], Beacons[0], Beacons[1], Beacons[2], Beacons[3],
            Pool, Bridge, Feeder, Worms, FuelCell, Encounter, Terminals[0], Terminals[1], Terminals[2], Terminals[3],
            Sectors[0], Sectors[1], Sectors[2], Turners[0], Turners[1], Turners[2], Turners[3], Turners[4], Turners[5]};
        for (int32 Index = 0; Index < UE_ARRAY_COUNT(Required); ++Index)
            if (!Test.TestNotNull(*FString::Printf(TEXT("Placed progression actor at fixture index %d"), Index), Required[Index]))
                bFinished = true;
        if (!bFinished)
        {
            Test.TestTrue(TEXT("The vault requires four distinct badges and has four authored lights"),
                Vault->RequiredCredentialCount == 4 && Vault->RequiredCredentialIds.Num() == 4
                && VaultSign->ClearedFlags.Num() == 4 && VaultSign->Neon->GetInstanceCount() == 4);
            double PreviousY = TNumericLimits<double>::Max();
            for (int32 Wing = 0; Wing < 4; ++Wing)
            {
                Test.TestEqual(TEXT("Placed terminal issues its designated badge"), Terminals[Wing]->CredentialId,
                    FName(*FString::Printf(TEXT("Mars_Badge_B%d"), Wing + 1)));
                const FName Restarted(*FString::Printf(TEXT("Mars_B%d_Restarted"), Wing + 1));
                Test.TestTrue(TEXT("All three wing actors use the same exact restart flag"),
                    Signs[Wing]->ClearedFlag == Restarted && Beacons[Wing]->RestartedFlag == Restarted
                    && Terminals[Wing]->RestartedFlag == Restarted);
                FTransform Slot;
                Test.TestTrue(TEXT("Vault light and credential are mapped to the same wing, from left to right"),
                    Vault->RequiredCredentialIds.Contains(Terminals[Wing]->CredentialId)
                    && VaultSign->ClearedFlags.IsValidIndex(Wing) && VaultSign->ClearedFlags[Wing] == Restarted
                    && VaultSign->Neon->GetInstanceTransform(Wing, Slot) && Slot.GetLocation().Y < PreviousY);
                PreviousY = Slot.GetLocation().Y;
            }
            for (int32 Index = 0; Index < 3; ++Index)
                Test.TestEqual(TEXT("Placed combiner sets its designated sector flag"), Sectors[Index]->CompletedFlag,
                    FName(*FString::Printf(TEXT("Mars_Sector_%c_Repaired"), TCHAR('A' + Index))));
        }
        return true;
    }, 30);

    Act(TEXT("Audit the serialized SpaceWorld signage and readable documents"), [this]
    {
        Test.TestFalse(TEXT("L_SpaceWorld has no Hub status pillars"), bool(TActorIterator<AJTSHubStatusPillar>(Server)));
        int32 MarsTextCount = 0;
        for (TActorIterator<ATextRenderActor> It(Server); It; ++It)
            MarsTextCount += IsMarsActor(*It);
        Test.TestEqual(TEXT("Mars has zero placed TextRender actors"), MarsTextCount, 0);
        TArray<FString> Documents;
        for (TActorIterator<AJTSReadableDocument> It(Server); It; ++It)
            if (IsMarsActor(*It)) Documents.Add(It->GetActorLabel());
        Test.TestTrue(TEXT("Only MC_R_Guide_DomeOperations remains readable on Mars"),
            Documents.Num() == 1 && Documents[0] == TEXT("MC_R_Guide_DomeOperations"));
    });

    Act(TEXT("Bypass checks: missing communicator, unpowered lift and terminals, unapproved B4 passage"), [this]
    {
        Test.TestTrue(TEXT("Create isolated expedition slot"), Expedition()->BeginNewExpeditionInSlot(4, TEXT("Mars MVP automation")));
        // Mars arrival requires the campaign permit from outside this base chapter.
        Expedition()->RecordImportantItem(TEXT("MarsEcologyAccess"));
        Inventory()->RestoreItems({}, 0);
        Guest->GetInventoryComponent()->RestoreItems({}, 0);
        Host->GetHealthComponent()->SetInvulnerable(true);
        Guest->GetHealthComponent()->SetInvulnerable(true);
        Near(EastDoor, FVector(180, -160, 98));
        Test.TestTrue(TEXT("East reader is reachable without the communicator"), EastDoor->CanInteract_Implementation(Host));
        Input(Host)->ServerTryInteract(EastDoor);
        Test.TestFalse(TEXT("East reader denies a player without the physical communicator"), EastDoor->CanExecuteInteraction_Implementation(Host));
        Test.TestTrue(TEXT("East gate, seed vault and B4 tunnel leaves physically block a pawn before credentials"),
            !EastDoor->bOpen && BlocksPawn(EastDoor) && !Vault->bOpen && BlocksPawn(Vault)
            && !TunnelGate->bOpen && BlocksPawn(TunnelGate));
        Near(Lift, FVector(0, 120, 98));
        Test.TestFalse(TEXT("Unpowered elevator cannot be used"), Lift->CanExecuteInteraction_Implementation(Host));
        Near(Shortcut);
        Test.TestFalse(TEXT("Inside shortcut blocks evacuation before B4 restart"), Shortcut->CanExecuteInteraction_Implementation(Host));
        Near(ShortcutOutside);
        Input(Host)->ServerTryInteract(ShortcutOutside);
        Test.TestFalse(TEXT("Surface shortcut blocks entry before inside unlock"), ShortcutOutside->CanExecuteInteraction_Implementation(Host));
    });
    Wait(TEXT("Client initially observes the closed east door and both worlds show locked vault lights"), [this]
    {
        return OnClient(EastDoor, false) && VaultNeonMatches(VaultSign) && VaultNeonMatches(Replica(VaultSign));
    });
}

void FMarsMVPFlow::QueueSurface()
{
    Wait(TEXT("Take the original communicator at the deployed ship dock through live collision"), [this]
    {
        const auto* Mount = CastChecked<AJTSShipDockActor>(Dock->GetOwner());
        const auto* Ship = Mount->GetSpacecraft();
        if (!Mount->IsDeployed() || !Ship || !Ship->GetDockComponent()->IsParked()) return false;
        NearDock(Host);
        if (!Dock->CanExecuteInteraction_Implementation(Host)) return false;
        Dock->Interact_Implementation(Host);
        return Inventory()->GetActiveItemId() == EJTSItemId::PortableCommunicator;
    }, 20);
    Act(TEXT("Attempt the four real terminals and badge readers out of order"), [this]
    {
        Communicator = Inventory()->GetActiveItem().InstanceId;
        Test.TestTrue(TEXT("Dock issues a physical communicator carrying the pre-existing permit"), Communicator.IsValid()
            && Inventory()->GetActiveItemId() == EJTSItemId::PortableCommunicator
            && Inventory()->GetActiveItem().CredentialIds.Contains(TEXT("MarsEcologyAccess")));
        for (auto* Terminal : Terminals)
        {
            Near(Terminal);
            Input(Host)->ServerTryInteract(Terminal);
            Test.TestFalse(*FString::Printf(TEXT("%s stays locked without Mars_Power"), *Terminal->GetActorLabel()),
                Terminal->CanExecuteInteraction_Implementation(Host) || Terminal->IsSlotLocked());
        }
        Near(TunnelGate, FVector(140, 0, 95));
        Use(TunnelGate);
    });
    Wait(TEXT("B4 tunnel reader denies the actual uncredentialed swipe and the carried position replicates"), [this]
    {
        const auto Tracking = ClientState()->GetCredentialTracking();
        return !Vault->bAuthorized && !TunnelGate->bAuthorized && TunnelGate->ReaderState == EJTSAccessReaderState::Denied
            && Tracking.Location == EJTSCredentialLocation::Carried
            && Tracking.Position.Equals(Host->GetActorLocation(), 150);
    });
    Act(TEXT("Reject discarding the communicator and load a previously dropped device into the B3 recovery volume"), [this]
    {
        auto* Recovery = Find<AActor>(TEXT("MC_V2_B3_CommunicatorRecovery"));
        if (!Test.TestNotNull(TEXT("B3 inaccessible-drop recovery volume"), Recovery)) { bFinished = true; return; }
        const int32 Slot = Inventory()->GetSelectedQuickbarSlot();
        Test.TestFalse(TEXT("The selected communicator cannot be dropped"), Inventory()->DropItemAtSlot(Slot));
        Inventory()->ServerDropInventorySlot(Slot, Communicator);
        Test.TestEqual(TEXT("The drag-to-world request preserves the same device"), Inventory()->GetActiveItem().InstanceId, Communicator);
        Test.TestFalse(TEXT("The selected communicator cannot be discarded"), Inventory()->DestroyItemQuantityAtSlot(Slot, 1));
        FJTSItemInstance LegacyDrop;
        Test.TestTrue(TEXT("Seed the legacy dropped item with its original payload"),
            Inventory()->TryExtractItemAtSlot(Slot, Communicator, LegacyDrop));
        Dropped = AJTSWorldPickupActor::SpawnGameplayDrop(Server, LegacyDrop, Recovery->GetActorLocation(), Host, Host);
        if (!Test.TestTrue(TEXT("Dropped pickup has the same ID"), Dropped.IsValid())) { bFinished = true; return; }
        Dropped->SetActorLocation(Recovery->GetActorLocation(), false, nullptr, ETeleportType::TeleportPhysics);
        Mark = Server->GetTimeSeconds();
    });
    Wait(TEXT("Unreachable communicator returns to ship after the three-second recovery timer"), [this]
    {
        if (!Dock->bAvailable || Dropped.IsValid()) return false;
        const double Elapsed = Server->GetTimeSeconds() - Mark;
        Test.TestTrue(*FString::Printf(TEXT("Three seconds with up to one recovery poll (observed %.3fs)"), Elapsed),
            Elapsed >= 2.9 && Elapsed <= 3.55);
        return true;
    });
    Wait(TEXT("Client locator returns to the ship"), [this]
    {
        return ClientState()->GetCredentialTracking().Location == EJTSCredentialLocation::OnShip;
    });
    Act(TEXT("Start real ten-second force recall with another player holding the item"), [this]
    {
        NearDock(Host);
        Use(Dock);
        Communicator = Inventory()->GetActiveItem().InstanceId;
        Near(EastDoor, FVector(180, -160, 98));
        NearDock(Guest);
        Test.TestEqual(TEXT("The dock requires a ten-second hold"), Dock->GetInteractionHoldDuration_Implementation(Guest), 10.f);
        Hold(Dock, Guest);
        Mark = Server->GetTimeSeconds();
    });
    Wait(TEXT("Force recall removes the original only after the hold and preserves permits"), [this]
    {
        if (!Dock->bAvailable) return false;
        Test.TestTrue(TEXT("No early force recall"), Server->GetTimeSeconds() - Mark >= 9.9);
        Test.TestTrue(TEXT("Recall replaces the physical ID once"), Dock->GetDockedItem().InstanceId != Communicator
            && Dock->GetDockedItem().CredentialIds.Contains(TEXT("MarsEcologyAccess"))
            && Inventory()->GetItemCount(EJTSItemId::PortableCommunicator) == 0);
        return true;
    }, 25);
    Act(TEXT("Take the recalled device and move onto the authored Mars weather surface"), [this]
    {
        NearDock(Host);
        Use(Dock);
        Communicator = Inventory()->GetActiveItem().InstanceId;
        auto* Spawner = Find<AJTSDustDevilSpawner>(TEXT("MC_Surface_DustDevilSpawner"));
        if (!Test.TestNotNull(TEXT("Authored dust storm spawner"), Spawner)) { bFinished = true; return; }
        // Start the weather check with a fresh population. Earlier surface visits can leave a
        // 30–60 second respawn cooldown that outlasts this test's capture window.
        Spawner->Deactivate();
        Spawner->Activate(Mars);
        FVector Ground;
        for (double Offset : {12000., -12000., 18000., -18000., 24000.})
        {
            if (Spawner->SafeGround(EastDoor->GetActorLocation() + EastDoor->GetActorRightVector() * Offset, 100, Ground))
            {
                Place(Host, Ground + Mars->GetRadialUpVector(Ground) * 105, Ground + EastDoor->GetActorForwardVector() * 100);
                break;
            }
        }
        Test.TestTrue(TEXT("The weather source recognizes a Mars surface player"), Spawner->IsSurfacePlayer(Host));
    });
    Wait(TEXT("An authored dust devil captures the communicator holder"), [this]
    {
        if (Host->IsWindCarried()) return true;
        for (TActorIterator<AJTSDustDevil> It(Server); It; ++It)
        {
            if (!It->GetOwner() || It->GetOwner()->GetActorLabel() != TEXT("MC_Surface_DustDevilSpawner")) continue;
            const FVector Up = It->GetActorUpVector();
            Place(Host, It->GetActorLocation() + Up * 105, It->GetActorLocation() + It->GetActorForwardVector() * 100);
            break;
        }
        return false;
    }, 25);
    Wait(TEXT("Dust release preserves the same communicator in inventory"), [this]
    {
        if (Host->IsWindCarried()) return false;
        Test.TestEqual(TEXT("Wind preserves communicator identity"), Inventory()->GetActiveItem().InstanceId, Communicator);
        return true;
    }, 20);
    Act(TEXT("Swipe the ecology east reader using the recovered communicator"), [this]
    {
        Near(EastDoor, FVector(180, -160, 98));
        Input(Host)->ServerTryInteract(EastDoor);
    });
    Wait(TEXT("East door opens and replicates to a non-authoritative client"), [this]
    {
        return EastDoor->bOpen && Flag(TEXT("Mars_EcologyGate_Opened")) && OnClient(EastDoor, true);
    });
    Act(TEXT("Read the actual diagnosis guide on the station desk"), [this]
    {
        auto* Guide = Find<AJTSReadableDocument>(TEXT("MC_R_Guide_DomeOperations"));
        if (!Test.TestNotNull(TEXT("Station diagnosis document"), Guide)) { bFinished = true; return; }
        Near(Guide, FVector(0, 125, 42));
        Use(Guide);
        Test.TestTrue(TEXT("Reading issues Mars_PowerDiagnosis_Read"), Flag(TEXT("Mars_PowerDiagnosis_Read")));
        Test.TestTrue(TEXT("Reading the actual guide opens the document popup"), HasReadableDocument(Host));
        CastChecked<AJTSPlayerController>(Host->GetController())->CloseReadableDocument();
    });
    for (int32 Index = 0; Index < 3; ++Index)
    {
        Act(*FString::Printf(TEXT("Collect and install core %c at its placed combiner"), TCHAR('A' + Index)), [this, Index]
        {
            auto* Rack = Find<AJTSItemSupplyRack>(TEXT("MC_CoreSupplyRack"));
            if (!Test.TestNotNull(TEXT("Actual core supply rack"), Rack)) { bFinished = true; return; }
            const int32 Slot = Rack->Slots.IndexOfByPredicate([](uint8 Stock) { return Stock != 0; });
            if (!Test.TestTrue(TEXT("A physical core is available in the rack"), Rack->SlotLocations.IsValidIndex(Slot)))
            { bFinished = true; return; }
            const FTransform& Pose = Rack->GetActorTransform();
            const FVector Target = Pose.TransformPosition(Rack->SlotLocations[Slot]);
            Place(Host, Pose.TransformPositionNoScale(FVector(170, Rack->SlotLocations[Slot].Y, 100)), Target);
            FMinimalViewInfo Aim;
            Aim.Location = Host->GetPawnViewLocation();
            Aim.Rotation = (Target - Aim.Location).Rotation();
            CastChecked<APlayerController>(Host->GetController())->PlayerCameraManager->SetCameraCachePOV(Aim);
            const auto OriginalSlots = Inventory()->GetItemSlots();
            const int32 OriginalSlot = Inventory()->GetSelectedQuickbarSlot();
            auto* Progress = Host->GetPlayerState<AJTSPlayerState>();
            const int32 PriorRank = Progress->GetAbilityRank(EJTSPlayerAbility::InventorySlots);
            if (Index == 0)
            {
                Progress->RestoreProgression(Progress->GetProgressionLevel(), Progress->GetExperienceInCurrentLevel(),
                    Progress->GetUnspentAbilityPoints(), FJTSPlayerProgressionRules::MaximumAbilityRank, 0,
                    Progress->GetAbilityRank(EJTSPlayerAbility::RunSpeed),
                    Progress->GetAbilityRank(EJTSPlayerAbility::Stamina), Progress->GetAbilityRank(EJTSPlayerAbility::CriticalChance),
                    Progress->GetAbilityRank(EJTSPlayerAbility::Health), Progress->GetAbilityRank(EJTSPlayerAbility::Defense));
                TArray<FJTSItemInstance> FullPage = OriginalSlots;
                FullPage.SetNum(UJTSInventoryComponent::MaximumQuickbarSlots);
                for (auto& Item : FullPage)
                    if (Item.IsEmpty()) Item = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Pickaxe);
                Inventory()->RestoreItems(FullPage, 1);
                Test.TestEqual(TEXT("Twelve physical slots reproduce the former three-slot second page"), Inventory()->GetInventoryCapacity(), 12);
                Use(Rack);
                Test.TestEqual(TEXT("Taking a core retains the current quickbar page"), Inventory()->GetQuickbarPageIndex(), 0);
                Test.TestEqual(TEXT("The whole nine-slot HUD page remains available"), Inventory()->GetQuickbarSlotCount(), 9);
                for (const auto& Item : FullPage)
                    Test.TestEqual(TEXT("Core pickup preserves each original item instance"),
                        Inventory()->FindCarriedItem(Item.ItemId, Item.InstanceId), Item.InstanceId);
            }
            else Use(Rack);
            auto* Sector = Sectors[Index];
            Near(Sector, FVector(150, 0, 98));
            Test.TestEqual(TEXT("The newly taken core is held"), Inventory()->GetActiveItemId(), EJTSItemId::CombinerCoreModule);
            if (!Sector->CanExecuteInteraction_Implementation(Host))
                Test.AddError(FString::Printf(TEXT("Combiner cannot execute: range %.1f, conditions %d, held %d (needs %d), prompt %s"),
                    Sector->GetDistanceTo(Host), Sector->Conditions->IsSatisfied(), int32(Inventory()->GetActiveItemId()),
                    int32(Sector->RequiredHeldItem), *Sector->GetInteractionPrompt_Implementation(Host).ToString()));
            Use(Sector);
            Test.TestTrue(TEXT("Install consumes the module and starts replacing the core"), Sector->IsReplacingCore()
                && Inventory()->GetItemCount(EJTSItemId::CombinerCoreModule) == 0);
            Test.TestTrue(TEXT("Combiner links its real Woodlice settlement and a ten-second pulse"),
                IsValid(Sector->SyncingColony) && FMath::IsNearlyEqual(Sector->SyncingSeconds, 10.f));
            if (Index == 0)
            {
                Progress->RestoreProgression(Progress->GetProgressionLevel(), Progress->GetExperienceInCurrentLevel(),
                    Progress->GetUnspentAbilityPoints(), PriorRank, 0, Progress->GetAbilityRank(EJTSPlayerAbility::RunSpeed),
                    Progress->GetAbilityRank(EJTSPlayerAbility::Stamina), Progress->GetAbilityRank(EJTSPlayerAbility::CriticalChance),
                    Progress->GetAbilityRank(EJTSPlayerAbility::Health), Progress->GetAbilityRank(EJTSPlayerAbility::Defense));
                Inventory()->RestoreItems(OriginalSlots, OriginalSlot);
            }
        });
        Wait(*FString::Printf(TEXT("Sector %c enters the high-voltage pulse"), TCHAR('A' + Index)), [this, Index]
        {
            auto* Sector = Sectors[Index];
            if (!Flag(Sector->SyncingFlag) || Sector->bActive || Sector->GetSyncingRemaining() <= 0) return false;
            if (auto* Colony = Sector->SyncingColony.Get())
            {
                for (const auto& Enemy : FMarsSettlementView::Enemies(*Colony))
                    if (auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Enemy.Get()); Creature && Creature->IsAlive())
                        RallyDistances[Index].Add(Enemy, Creature->GetDistanceTo(Sector));
            }
            if (Test.TestTrue(TEXT("Real Woodlice receive the high-voltage pulse"), !RallyDistances[Index].IsEmpty()))
            {
                // Wild spawn points can be behind rocks. Give one colony member a clear approach over the real surface.
                auto Rally = RallyDistances[Index].CreateIterator();
                auto* Creature = Rally.Key().Get();
                FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsTestRally), false, Creature);
                Query.AddIgnoredActor(Sector);
                Query.AddIgnoredActor(Host);
                Query.AddIgnoredActor(Guest);
                Query.AddIgnoredActor(Mars->GetGameplaySurfaceActor());
                const FVector Center = Sector->GetActorLocation();
                const FVector End = Center + Mars->GetRadialUpVector(Center) * 60;
                for (const FVector& Offset : {FVector(410, 0, 100), FVector(-410, 0, 100), FVector(0, 410, 100), FVector(0, -410, 100)})
                {
                    FJTSPlanetSurfaceFrame Approach;
                    const FVector Point = Sector->GetTransform().TransformPositionNoScale(Offset);
                    if (!AJTSInteriorZone::GroundFrame(Mars, Point, Center - Point, Approach)) continue;
                    if (Server->LineTraceTestByChannel(Approach.Location + Approach.Up * 60, End, ECC_Visibility, Query)) continue;
                    Creature->SetActorLocationAndRotation(Approach.Location,
                        FRotationMatrix::MakeFromZX(Approach.Up, Center - Approach.Location).ToQuat(), false, nullptr, ETeleportType::TeleportPhysics);
                    Rally.Value() = Creature->GetDistanceTo(Sector);
                    break;
                }
            }
            return true;
        });
        Wait(*FString::Printf(TEXT("Sector %c pulse draws its live Woodlice toward the combiner"), TCHAR('A' + Index)), [this, Index]
        {
            auto* Sector = Sectors[Index];
            if (!Flag(Sector->SyncingFlag)) return false;
            for (const auto& Entry : RallyDistances[Index])
                if (Entry.Key.IsValid() && Entry.Key->GetDistanceTo(Sector) < Entry.Value - 35) return true;
            return false;
        }, 7, false);
    }
    Wait(TEXT("All three sector flags persist and the linked main supply powers the base"), [this]
    {
        for (const auto* Sector : Sectors)
            if (!Sector->bActive || !Flag(Sector->CompletedFlag) || Flag(Sector->SyncingFlag)) return false;
        return Flag(TEXT("Mars_Power"));
    }, 25);
}


void FMarsMVPFlow::QueueTerminal(int32 Wing)
{
    auto Name = [Wing](const TCHAR* Suffix) { return FString::Printf(TEXT("B%d %s"), Wing + 1, Suffix); };
    Act(*Name(TEXT("deny activation to a player without a communicator")), [this, Wing]
    {
        auto* Terminal = Terminals[Wing];
        Near(Terminal, FVector(125, 0, 98), Guest);
        Test.TestTrue(TEXT("The placed terminal uses the mechanical cradle"), Terminal->bMechanicalCradle && !Terminal->bContactlessActivation);
        Test.TestTrue(TEXT("Without the device, the terminal permits only its optional preheat"),
            !Terminal->CanExecuteInteraction_Implementation(Guest)
            || Terminal->GetInteractionHoldDuration_Implementation(Guest) >= 5.f);
        Test.TestTrue(TEXT("The working lights are configured and off before activation"), Terminal->OnlineLights.Num() >= 4
            && !Terminal->OnlineLights.ContainsByPredicate([](const ALight* Light) { return !Light || Light->GetLightComponent()->IsVisible(); }));
    });
    Act(*Name(TEXT("activate with a communicator in an unselected slot")), [this, Wing]
    {
        auto* Terminal = Terminals[Wing];
        for (int32 Slot = 0; Slot < Inventory()->GetInventoryCapacity(); ++Slot)
            if (Inventory()->GetItemAtSlot(Slot).InstanceId != Communicator) { Inventory()->SelectQuickbarSlot(Slot); break; }
        Near(Terminal);
        Use(Terminal);
        Test.TestTrue(TEXT("The exact communicator leaves inventory and locks in the cradle"),
            Terminal->IsActivating() && Terminal->IsSlotLocked() && Terminal->GetDockedItem().InstanceId == Communicator
            && !Inventory()->FindCarriedItem(EJTSItemId::PortableCommunicator, Communicator).IsValid());
        Test.TestFalse(TEXT("The communicator cannot be withdrawn while activating"),
            Terminal->CanExecuteInteraction_Implementation(Host));
    });
    Wait(*Name(TEXT("replicate progress, the locked cradle and terminal tracking")), [this, Wing]
    {
        const auto* Local = Terminals[Wing];
        const auto* Remote = Replica(Local);
        const auto* RemoteSign = Replica(Signs[Wing]);
        const auto Tracking = ClientState()->GetCredentialTracking();
        return Local->IsActivating() && Remote && !Remote->HasAuthority() && Remote->IsSlotLocked()
            && Remote->ElapsedSeconds > 0.f && Remote->ElapsedSeconds < Remote->GetReadDuration()
            && Remote->GetDockedItem().InstanceId == Communicator && RemoteSign
            && RemoteSign->Neon->GetMaterial(0) == RemoteSign->LockedMaterial
            && Tracking.Location == EJTSCredentialLocation::Terminal && Tracking.Position.Equals(Local->GetActorLocation(), 150);
    }, 12);
    Act(*Name(TEXT("advance the authoritative activation timer")), [this] { UGameplayStatics::SetGlobalTimeDilation(Server, 2.f); });
    Wait(*Name(TEXT("bring the terminal, lights and indicators online and write the permit to the same item")), [this, Wing]
    {
        const auto* Local = Terminals[Wing];
        const auto* Remote = Replica(Local);
        const auto* Sign = Signs[Wing];
        const auto* RemoteSign = Replica(Sign);
        const auto* Beacon = Beacons[Wing];
        const auto* RemoteBeacon = Replica(Beacon);
        const auto& Device = Local->GetDockedItem();
        const auto IsDark = [](const ALight* Light) { return !Light || !Light->GetLightComponent()->IsVisible(); };
        const bool bRestarted = Flag(Local->RestartedFlag) && Local->IsOnline() && !Local->IsActivating()
            && State()->HasImportantItem(Local->CredentialId) && Device.InstanceId == Communicator && Device.CredentialIds.Contains(Local->CredentialId)
            && Remote && Remote->IsOnline() && Remote->GetDockedItem().InstanceId == Communicator
            && !Local->OnlineLights.ContainsByPredicate(IsDark) && !Remote->OnlineLights.ContainsByPredicate(IsDark)
            && Sign->Neon->GetMaterial(0) == Sign->ClearedMaterial
            && RemoteSign && RemoteSign->Neon->GetMaterial(0) == RemoteSign->ClearedMaterial
            && VaultNeonMatches(VaultSign) && VaultNeonMatches(Replica(VaultSign))
            && Beacon->Lens->GetMaterial(0) == Beacon->OnlineMaterial
            && Beacon->LocalLight->GetLightColor().G > Beacon->LocalLight->GetLightColor().R
            && RemoteBeacon && RemoteBeacon->Lens->GetMaterial(0) == RemoteBeacon->OnlineMaterial;
        if (bRestarted) UGameplayStatics::SetGlobalTimeDilation(Server, 1.f);
        return bRestarted;
    }, 75);
    Wait(*Name(TEXT("release the communicator through the mechanical cradle")), [this, Wing]
    {
        auto* Terminal = Terminals[Wing];
        Near(Terminal);
        if (!Terminal->CanExecuteInteraction_Implementation(Host)) return false;
        Use(Terminal);
        return Terminal->GetDockedItem().IsEmpty()
            && Inventory()->FindCarriedItem(EJTSItemId::PortableCommunicator, Communicator).IsValid();
    }, 8);
    Act(*Name(TEXT("confirm the retrieved device can be used without a document popup")), [this]
    {
        Test.TestFalse(TEXT("Terminal completion leaves the host document popup closed"), HasReadableDocument(Host));
        Test.TestFalse(TEXT("Terminal completion leaves the client document popup closed"), HasReadableDocument(Peer));
        for (int32 Slot = 0; Slot < Inventory()->GetInventoryCapacity(); ++Slot)
            if (Inventory()->GetItemAtSlot(Slot).InstanceId == Communicator) { Inventory()->SelectQuickbarSlot(Slot); break; }
    });
}

void FMarsMVPFlow::QueueHubAndWings()
{
    Act(TEXT("Confirm the lift runs on restored power and inspect the red Hub signs"), [this]
    {
        Test.TestTrue(TEXT("Restoring Mars power enables the lift directly"), Lift->Elevator && Lift->Elevator->HasPower());
        Test.TestFalse(TEXT("Current progression never grants the retired door flag"), Flag(TEXT("Mars_LiftDoor_Opened")));
        for (const auto* Sign : Signs)
            Test.TestTrue(TEXT("Uncleared wing has red door neon"), Sign->Neon->GetMaterial(0) == Sign->LockedMaterial);
    });
    Act(TEXT("Board the original stop of the physical elevator"), [this]
    {
        const auto* Elevator = Lift->Elevator.Get();
        auto* Button = Find<AJTSPhysicalElevatorButton>(TEXT("MC_CentralElevator_CabinB0"));
        if (!Test.TestNotNull(TEXT("Elevator body exists"), Elevator) || !Test.TestNotNull(TEXT("Cabin control exists"), Button))
        { bFinished = true; return; }
        const FVector CabinApproach = Elevator->GetActorTransform().TransformVectorNoScale(FVector(-68, 45, 98));
        Place(Host, Elevator->GetStopLocation(1) + CabinApproach, Button->GetActorLocation());
    });
    Wait(TEXT("Pawn stands on the actual cabin's moving collision"), [this] { return Host->GetMovementBaseObject() == Lift->Elevator->CabinFloor; });
    Act(TEXT("Close doors from the cabin button before moving"), [this]
    {
        Use(Find<AJTSPhysicalElevatorButton>(TEXT("MC_CentralElevator_CabinB0")));
        Test.TestTrue(TEXT("Closing phase precedes travel"), Lift->Elevator->GetPhase() == EJTSElevatorPhase::Closing);
    });
    Wait(TEXT("The server and the client see the cabin at intermediate shaft positions"), [this]
    {
        const auto* E = Lift->Elevator.Get();
        const auto* ClientLift = Replica(E);
        const FVector Center = E->Cabin->GetComponentLocation();
        return E->GetPhase() == EJTSElevatorPhase::Traveling && ClientLift && ClientLift->GetPhase() == EJTSElevatorPhase::Traveling
            && FVector::Dist(Center, E->GetStopLocation(1)) > 200 && FVector::Dist(Center, E->GetStopLocation(0)) > 200
            && FVector::Dist(Center, ClientLift->Cabin->GetComponentLocation()) < 200;
    });
    Wait(TEXT("The physical elevator carries the pawn to the open Hub landing"), [this]
    {
        const auto* E = Lift->Elevator.Get();
        const auto* Movement = Host->GetCharacterMovement();
        return E->GetStop() == 0 && E->GetPhase() == EJTSElevatorPhase::Stopped && Host->GetMovementBaseObject() == E->CabinFloor
            && FVector::Dist(Host->GetActorLocation(), E->GetStopLocation(0)) < 175
            && FMath::IsNearlyEqual(Movement->GetGravityZ(), -980.f, .05f)
            && Movement->GetGravityDirection().Equals(-Mars->GetRadialUpVector(Host->GetActorLocation()), .01);
    }, 18);
    Wait(TEXT("Walk out of the lower landing"), [this]
    {
        const auto* E = Lift->Elevator.Get();
        const FVector Front = E->GetActorForwardVector();
        if ((Host->GetActorLocation() - E->GetStopLocation(0)).Dot(Front) > 350.f) return true;
        Host->AddMovementInput(Front, 1.f);
        return false;
    });
    Wait(TEXT("Walk back onto the same elevator floor"), [this]
    {
        const auto* E = Lift->Elevator.Get();
        const FVector Front = E->GetActorForwardVector();
        if ((Host->GetActorLocation() - E->GetStopLocation(0)).Dot(Front) < -45.f && Host->GetMovementBaseObject() == E->CabinFloor) return true;
        Host->AddMovementInput(-Front, 1.f);
        return false;
    });
    Act(TEXT("Request the return ride from the cabin"), [this]
    {
        Host->GetCharacterMovement()->StopMovementImmediately();
        Use(Find<AJTSPhysicalElevatorButton>(TEXT("MC_CentralElevator_CabinM3")));
    });
    Wait(TEXT("The cabin returns to the surface and opens"), [this]
    {
        const auto* E = Lift->Elevator.Get();
        return E->GetStop() == 1 && E->GetPhase() == EJTSElevatorPhase::Stopped && Host->GetMovementBaseObject() == E->CabinFloor
            && FVector::Dist(Host->GetActorLocation(), E->GetStopLocation(1)) < 190;
    }, 18);
    Act(TEXT("Approach B2 without a device and read the denial"), [this]
    {
        auto* Door = Find<AJTSAutomaticAccessDoor>(TEXT("MC_B2_LabAccess"));
        if (!Test.TestNotNull(TEXT("B2 laboratory door"), Door)) { bFinished = true; return; }
        Near(Door, FVector(-380, 110, 98), Guest);
        Test.TestTrue(TEXT("The B2 door stays closed without the device"),
            !Door->bOpen && Door->GetInteractionPrompt_Implementation(Guest).EqualTo(Door->MissingDevicePrompt));
        Test.TestTrue(TEXT("The B2 denial appears at the aimed doorway instead of the overhead frame"),
            Door->GetInteractionPromptAnchor_Implementation().Equals(Door->GetInteractionTargetWorldLocation()));
    });
    Act(TEXT("Approach B2 with a device in the backpack"), [this]
    {
        auto* Door = Find<AJTSAutomaticAccessDoor>(TEXT("MC_B2_LabAccess"));
        Near(Door, FVector(-365,0,98));
        for (int32 Slot = 0; Slot < Inventory()->GetInventoryCapacity(); ++Slot)
            if (Inventory()->GetItemAtSlot(Slot).InstanceId != Communicator) { Inventory()->SelectQuickbarSlot(Slot); break; }
    });
    Wait(TEXT("B2 recognizes the carried device and opens on both peers"), [this]
    {
        const auto* Door = Find<AJTSAutomaticAccessDoor>(TEXT("MC_B2_LabAccess"));
        return Door->bOpen && OnClient(Door, true);
    });
    for (const bool bEntering : {true, false})
        Wait(bEntering ? TEXT("Walk freely into B2 through the airlock") : TEXT("Walk freely out of B2 through the airlock"), [this, bEntering]
        {
            const auto* Door = Find<AJTSAutomaticAccessDoor>(TEXT("MC_B2_LabAccess"));
            const double X = Door->GetActorTransform().InverseTransformPosition(Host->GetActorLocation()).X;
            if (bEntering ? X > 1130 : X < -590) return true;
            Host->AddMovementInput(Door->GetActorForwardVector() * (bEntering ? 1 : -1), 1.f);
            return false;
        });
    Act(TEXT("B1 attached sacs, fog, mineable barrier, work light and fluorescent guide"), [this]
    {
        auto* Barrier = Find<AJTSMyceliumBarrier>(TEXT("MC_MVP_B1_Barrier_01"));
        auto* Sac = Find<AJTSSporeSac>(TEXT("MC_MVP_B1_Sac_01"));
        auto* Fog = Find<AJTSFacilityHazard>(TEXT("MC_B1_Spores"));
        auto* Lamp = Find<AJTSWorkLight>(TEXT("MC_MVP_B1_WorkLight_1"));
        auto* Guide = Find<AJTSFluorescentGuide>(TEXT("MC_MVP_B1_GuideAir_1"));
        if (!Test.TestTrue(TEXT("All five B1 actors are placed"), Barrier && Sac && Fog && Lamp && Guide)) { bFinished = true; return; }
        AActor* Rack = Sac->GetAttachParentActor();
        Test.TestTrue(TEXT("Sac is attached to an independent rack actor"), Rack && Rack->GetActorLabel().StartsWith(TEXT("MC_MVP_B1_Rack_")));
        Test.TestTrue(TEXT("The unvented room registers spore density"), Perception()->GetFogDensity(Fog->GetActorLocation()) > 0);
        auto* Colony = Find<AJTSPlanetEnemySettlement>(TEXT("MC_B1_Woodlice"));
        bool bTriggered = false;
        if (Colony && Rack)
            for (const auto& Enemy : FMarsSettlementView::Enemies(*Colony))
                if (const auto* Roller = Cast<AJTSPlanetSurfaceCreature>(Enemy.Get()); Roller && Roller->IsAlive())
                {
                    const FVector Center = Sac->GetActorLocation();
                    AJTSSporeSac::BurstAlongRoll(Roller, Center - Rack->GetActorForwardVector() * 100, Center, 45, Rack);
                    bTriggered = true;
                    break;
                }
        Test.TestTrue(TEXT("The actual Woodlouse rack impact bursts the attached sac"), bTriggered && Sac->bBurst);
        Near(Barrier);
        Inventory()->TryAddItemById(EJTSItemId::Pickaxe);
        for (int32 Slot = 0; Slot < Inventory()->GetQuickbarSlotCount(); ++Slot)
            if (Inventory()->GetItemAtSlot(Slot).ItemId == EJTSItemId::Pickaxe) { Inventory()->SelectQuickbarSlot(Slot); break; }
        for (int32 Hit = 0; Hit < 12; ++Hit)
            IJTSMeleeTarget::Execute_ReceiveMeleeHit(Barrier, Host, EJTSMeleeAttackType::Tool);
        Test.TestFalse(TEXT("Twelve strikes leave the mycelium barrier standing"), Barrier->bPropBroken);
        IJTSMeleeTarget::Execute_ReceiveMeleeHit(Barrier, Host, EJTSMeleeAttackType::Tool);
        Test.TestTrue(TEXT("Breaking the wall clears its collision and leaves a fog cloud"), Barrier->bPropBroken
            && Barrier->Mesh->GetCollisionEnabled() == ECollisionEnabled::NoCollision
            && Perception()->GetFogDensity(Barrier->GetActorLocation()) > 0);
        Inventory()->TryRemoveItem(EJTSItemId::Pickaxe, 1);
        Near(Lamp);
        Use(Lamp);
        FJTSMarsLightTarget Light;
        Test.TestTrue(TEXT("Work light is active and registered for creature perception"), Lamp->bActive
            && Perception()->FindWorkLight(Lamp->GetActorLocation(), Light) && Light.Source.Get() == Lamp);
        if (!Inventory()->OwnsWaistLamp()) Inventory()->TryAddItemById(EJTSItemId::WaistLamp);
        for (int32 Slot = 0; Slot < Inventory()->GetQuickbarSlotCount(); ++Slot)
            if (Inventory()->GetItemAtSlot(Slot).ItemId == EJTSItemId::WaistLamp) { Inventory()->SelectQuickbarSlot(Slot); break; }
        if (!Inventory()->IsWaistLampEquipped()) Inventory()->RequestToggleWaistLamp();
        Test.TestTrue(TEXT("Waist lamp equipped through inventory action"), Inventory()->IsWaistLampEquipped());
        const FVector GuideLamp = Guide->Light->GetComponentLocation();
        for (const FVector& Offset : {FVector(210, 0, 96), FVector(-210, 0, 96), FVector(0, 210, 96), FVector(0, -210, 96)})
        {
            Place(Host, Guide->GetActorTransform().TransformPositionNoScale(Offset), GuideLamp);
            if (Perception()->FindWaistLamp(GuideLamp, Light, Guide))
            {
                if (!Perception()->FindWaistLamp(Guide->GetActorLocation(), Light, Guide))
                    Test.AddInfo(TEXT("The fluorescent light is reachable from the player while the authored floor pivot is occluded"));
                return;
            }
        }
        Test.AddError(TEXT("No clear player's waist-lamp approach to the authored fluorescent lamp"));
    });
    Wait(TEXT("Player's waist lamp charges the authored B1 fluorescent marker"), [this]
    {
        return Find<AJTSFluorescentGuide>(TEXT("MC_MVP_B1_GuideAir_1"))->bCharged;
    }, 6, false);
    QueueB1Table();
    QueueTerminal(0);
    Wait(TEXT("Mars_B1_Restarted clears the active spore fog"), [this]
    {
        const auto* Fog = Find<AJTSFacilityHazard>(TEXT("MC_B1_Spores"));
        return Flag(TEXT("Mars_B1_Restarted")) && Fog->bFogCleared && !Fog->Visual->IsVisible()
            && !Fog->ContainsSporeFog(Fog->GetActorLocation()) && Perception()->GetFogDensity(Fog->GetActorLocation()) == 0;
    });
    Act(TEXT("B2 start a placed moth trap outside the current lit zone"), [this]
    {
        const auto ReachTrap = [this](AJTSInsectTrap* Trap)
        {
            for (const FVector& Offset : {FVector(125, 0, 98), FVector(-125, 0, 98), FVector(0, 125, 98), FVector(0, -125, 98)})
            {
                Near(Trap, Offset);
                if (Trap->CanExecuteInteraction_Implementation(Host)) return true;
            }
            return false;
        };
        double Clearest = -1;
        for (int32 Index = 1; Index <= 4; ++Index)
        {
            auto* Trap = Find<AJTSInsectTrap>(*FString::Printf(TEXT("MC_MVP_B2_InsectTrap_%d"), Index));
            if (!Trap || !ReachTrap(Trap)) continue;
            double Clearance = TNumericLimits<double>::Max();
            for (TActorIterator<AJTSGreenhouseLightZone> Zone(Server); Zone; ++Zone)
                if (Zone->bLit)
                    Clearance = FMath::Min(Clearance, FVector::DistSquared(Zone->GetActorLocation(), Trap->GetActorLocation()));
            if (Clearance <= Clearest) continue;
            Clearest = Clearance;
            B2Trap = Trap;
        }
        auto* Cold = Find<AJTSAutomaticAccessDoor>(TEXT("MC_MVP_B2_ColdDoor"));
        if (!Test.TestTrue(TEXT("At least one actual trap is reachable and the cold-room door is placed"), B2Trap && Cold))
        { bFinished = true; return; }
        ReachTrap(B2Trap);
        Use(B2Trap);
        Test.TestTrue(TEXT("Authored insect trap starts working"), B2Trap->bActive);
        Test.TestFalse(TEXT("B2 cold room remains locked before restart"), Cold->bAuthorized || Cold->bOpen);
    });
    Wait(TEXT("A warmed trap is a detectable moth target in its dark section of the greenhouse"), [this]
    {
        FJTSMarsLightTarget Light;
        return B2Trap->bActive && Perception()->FindBrightestMothTarget(B2Trap->Light->GetComponentLocation(), 1500, Light)
            && Light.Source.Get() == B2Trap;
    }, 10, false);
    Act(TEXT("Bring a live B2 moth flock within the active trap's contact radius"), [this]
    {
        bReportedTerminalState = false;
        auto* Trap = B2Trap;
        if (auto* Colony = Find<AJTSPlanetEnemySettlement>(TEXT("MC_B2_Moths")))
            for (const auto& Enemy : FMarsSettlementView::Enemies(*Colony))
                if (auto* Moth = Cast<AJTSPlanetSurfaceCreature>(Enemy.Get()); Moth)
                {
                    const auto* Tactics = Moth->FindComponentByClass<UJTSCreatureTacticsComponent>();
                    if (!Tactics || Tactics->Tactic != EJTSCreatureTactic::LightFlock || Tactics->bPassive
                        || (!Moth->IsAlive() && Tactics->Posture != EJTSCreaturePosture::Dispersed)) continue;
                    B2Moth = Moth;
                    if (Moth->IsAlive())
                    {
                        bool bPlaced = false;
                        FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsTestTrap), true, Trap);
                        Query.AddIgnoredActor(Moth);
                        for (const FVector& Offset : {FVector(120, 0, 25), FVector(0, 120, 25), FVector(-120, 0, 25), FVector(0, -120, 25)})
                        {
                            FJTSPlanetSurfaceHit Ground;
                            const FVector Point = Trap->GetTransform().TransformPositionNoScale(Offset);
                            if (!AJTSInteriorZone::ProjectGameplayGround(Mars, Point, Ground)) continue;
                            if (Server->LineTraceTestByChannel(Trap->Light->GetComponentLocation(), Ground.ImpactPoint + Trap->GetActorUpVector() * 90,
                                ECC_Visibility, Query)) continue;
                            Moth->SetActorLocation(Ground.ImpactPoint, false, nullptr, ETeleportType::TeleportPhysics);
                            bPlaced = true;
                            if (Server->LineTraceTestByChannel(Trap->GetActorLocation(), Ground.ImpactPoint, ECC_Visibility, Query))
                                Test.AddInfo(TEXT("The trap's ground-level check is occluded while the lamp reaches the airborne moth flock"));
                            break;
                        }
                        Test.TestTrue(TEXT("A clear moth approach lies on the authored B2 floor"), bPlaced);
                    }
                    break;
                }
        Test.TestTrue(TEXT("The authored B2 settlement supplies an active moth flock"), B2Moth.IsValid());
    });
    Wait(TEXT("The running greenhouse trap disperses its actual moth flock"), [this]
    {
        if (!B2Moth.IsValid()) return false;
        const auto* Tactics = B2Moth->FindComponentByClass<UJTSCreatureTacticsComponent>();
        if (!bReportedTerminalState && FPlatformTime::Seconds() - StepStarted > 3)
        {
            bReportedTerminalState = true;
            const auto* Trap = B2Trap;
            const FVector Flock = B2Moth->GetActorLocation() + B2Moth->GetActorUpVector() * 90;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsTestTrap), true, Trap);
            Query.AddIgnoredActor(B2Moth.Get());
            FHitResult Hit;
            Server->LineTraceSingleByChannel(Hit, Trap->Light->GetComponentLocation(), Flock, ECC_Visibility, Query);
            const auto* Health = B2Moth->FindComponentByClass<UJTSHealthComponent>();
            UE_LOG(LogTemp, Display, TEXT("Mars MVP trap: active %d, moth HP %.1f/%.1f, lamp distance %.1f, obstructed by %s"),
                Trap->bActive, Health->GetHealth(), Health->GetMaxHealth(), FVector::Dist(Flock, Trap->Light->GetComponentLocation()),
                *GetNameSafe(Hit.GetActor()));
        }
        return Tactics && Tactics->Posture == EJTSCreaturePosture::Dispersed;
    }, 13, false);
    Act(TEXT("B2 verify one-to-one bindings and actuate all six zone switches"), [this]
    {
        TSet<const AJTSGreenhouseLightZone*> Zones;
        for (int32 Index = 0; Index < 6; ++Index)
        {
            auto* Switch = Find<AJTSLightSwitchBox>(*FString::Printf(TEXT("MC_MVP_B2_Switch_%d"), Index));
            auto* Zone = Find<AJTSGreenhouseLightZone>(*FString::Printf(TEXT("MC_MVP_B2_LightZone_%d"), Index));
            if (!Test.TestTrue(TEXT("Switch links only to its matching zone and index"), Switch && Zone && Switch->Zone == Zone
                && Zone->ZoneIndex == Index && !Zones.Contains(Zone))) continue;
            Zones.Add(Zone);
            const bool bWasLit = Zone->bLit;
            for (const FVector& Offset : {FVector(125, 0, 0), FVector(-125, 0, 0), FVector(0, 125, 0), FVector(0, -125, 0)})
            {
                Near(Switch, Offset);
                if (Switch->CanExecuteInteraction_Implementation(Host)) break;
            }
            Use(Switch);
            Test.TestTrue(TEXT("Each switch toggles its own zone immediately"), Zone->bLit != bWasLit);
        }
    });
    QueueTerminal(1);
    Act(TEXT("Approach the cold room and attempt vault access with exactly two real badges"), [this]
    {
        auto* Cold = Find<AJTSAutomaticAccessDoor>(TEXT("MC_MVP_B2_ColdDoor"));
        Near(Cold, FVector(115, 0, 98));
        Near(Cold, FVector(115, 160, 98), Guest);
        bReportedTerminalState = false;
        Test.TestEqual(TEXT("Held communicator has exactly two valid wing badges"), Inventory()->GetActiveItem().CredentialIds.FilterByPredicate(
            [](FName Id) { return Id.ToString().StartsWith(TEXT("Mars_Badge_")); }).Num(), 2);
    });
    Wait(TEXT("B2 restart opens the real cold-room door"), [this]
    {
        auto* Cold = Find<AJTSAutomaticAccessDoor>(TEXT("MC_MVP_B2_ColdDoor"));
        if (!bReportedTerminalState && FPlatformTime::Seconds() - StepStarted > 2)
        {
            bReportedTerminalState = true;
            ReportNetState(Cold);
            UE_LOG(LogTemp, Display, TEXT("Mars MVP cold-room door: server authorized %d, open %d; client open %d"),
                Cold->bAuthorized, Cold->bOpen, OnClient(Cold, true));
        }
        return Cold->bAuthorized && Cold->bOpen && OnClient(Cold, true);
    }, 12, false);
    Act(TEXT("The real B2 cold room supplies restore food and water through G"), [this]
    {
        CheckSupplies(TEXT("MC_MVP_B2_Supply_Food_1"), TEXT("MC_MVP_B2_Supply_Water_1"));
    });
    Act(TEXT("Attempt the vault's physical reader with two badges"), [this]
    {
        SwipeVaultReader();
    });
    Wait(TEXT("The two-badge swipe actually finishes and is denied"), [this]
    {
        return Vault->ReaderState == EJTSAccessReaderState::Denied && !Vault->bAuthorized && !Vault->bOpen
            && !Flag(Vault->UnlockedFlag);
    });
}

void FMarsMVPFlow::QueueB1Table()
{
    const TCHAR* TableLabel = TEXT("MC_MVP_B1_Parkour_01");
    const auto GuideJump = [this, TableLabel]
    {
        const auto* Table = Find<AStaticMeshActor>(TableLabel);
        const FVector Flat = FVector::VectorPlaneProject(Table->GetActorLocation() - Host->GetActorLocation(),
            Table->GetActorUpVector());
        if (Flat.SizeSquared() > FMath::Square(120.)) Host->AddMovementInput(Flat.GetSafeNormal(), .65f);
    };
    Act(TEXT("Stand beside the real B1 table in spores with the waist lamp on"), [this, TableLabel]
    {
        const auto* Floor = Find<AStaticMeshActor>(TEXT("MC_S22_B1_Floor"));
        const auto* Table = Find<AStaticMeshActor>(TableLabel);
        const auto* Fog = Find<AJTSFacilityHazard>(TEXT("MC_B1_Spores"));
        if (!Test.TestTrue(TEXT("Authored B1 jump fixtures"), Floor && Table && Fog)) { bFinished = true; return; }
        const FVector Up = Floor->GetActorUpVector();
        const FVector Right = Floor->GetActorForwardVector();
        const FVector FloorTop = Floor->GetActorLocation() + Up * 20;
        const FVector Start = FVector::PointPlaneProject(Table->GetActorLocation() + Right * 340, FloorTop, Up)
            + Up * (Host->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1);
        if (!Inventory()->IsWaistLampEquipped()) Inventory()->RequestToggleWaistLamp();
        Place(Host, Start, Table->GetActorLocation());
        Host->GetHealthComponent()->SetInvulnerable(false);
        B1Health = Host->GetHealthComponent()->GetHealth();
        Test.TestTrue(TEXT("The lamp is on and the floor-level breathing sample is submerged"), Inventory()->IsWaistLampEquipped()
            && Fog->ContainsSporeFog(AJTSFacilityHazard::GetSporeSampleLocation(*Host)));
    });
    Wait(TEXT("The actual B1 floor applies poison damage through multiple ticks with the lamp on"), [this]
    {
        return Host->GetHealthComponent()->GetHealth() <= B1Health - 2.f && Inventory()->IsWaistLampEquipped();
    }, 2);
    Act(TEXT("Jump from the floor onto the B1 table"), [this]
    {
        const auto* Floor = Find<AStaticMeshActor>(TEXT("MC_S22_B1_Floor"));
        Host->LaunchCharacter(Floor->GetActorUpVector() * Host->GetCharacterMovement()->JumpZVelocity
            - Floor->GetActorForwardVector() * 310., true, true);
    });
    Wait(TEXT("The head exits poison on the first frame above MaxFogTopHeightCm"), [this, GuideJump]
    {
        GuideJump();
        const auto* Fog = Find<AJTSFacilityHazard>(TEXT("MC_B1_Spores"));
        const FTransform& Volume = Fog->Bounds->GetComponentTransform();
        const FVector Sample = AJTSFacilityHazard::GetSporeSampleLocation(*Host);
        const FVector Local = Volume.InverseTransformPosition(Sample);
        const FVector Extent = Fog->Bounds->GetUnscaledBoxExtent();
        if ((Local.Z + Extent.Z) * FMath::Abs(Volume.GetScale3D().Z) <= Fog->MaxFogTopHeightCm) return false;
        Test.TestTrue(TEXT("The airborne head is already safe within the fog footprint"),
            FMath::Abs(Local.X) <= Extent.X && FMath::Abs(Local.Y) <= Extent.Y && !Fog->ContainsSporeFog(Sample));
        B1Health = Host->GetHealthComponent()->GetHealth();
        return true;
    }, 2);
    Wait(TEXT("Land on the actual B1 table collision"), [this, TableLabel, GuideJump]
    {
        if (Host->GetMovementBaseObject() == Find<AStaticMeshActor>(TableLabel)->GetStaticMeshComponent()) return true;
        GuideJump();
        return false;
    }, 3);
    Act(TEXT("Observe the unprotected player on the table across multiple poison ticks"), [this]
    {
        Mark = Server->GetTimeSeconds();
    });
    Wait(TEXT("B1 table stays above the fog and blocks all subsequent poison damage"), [this, TableLabel]
    {
        if (Server->GetTimeSeconds() < Mark + .55) return false;
        const auto* Fog = Find<AJTSFacilityHazard>(TEXT("MC_B1_Spores"));
        Test.TestTrue(TEXT("Player remains on the table above active poison"), !Fog->bFogCleared
            && Host->GetMovementBaseObject() == Find<AStaticMeshActor>(TableLabel)->GetStaticMeshComponent()
            && !Fog->ContainsSporeFog(AJTSFacilityHazard::GetSporeSampleLocation(*Host)));
        Test.TestEqual(TEXT("B1 poison damage stops above the fog top"), Host->GetHealthComponent()->GetHealth(), B1Health);
        Host->GetHealthComponent()->SetInvulnerable(true);
        return true;
    });
}

void FMarsMVPFlow::CheckSupplies(const TCHAR* FoodLabel, const TCHAR* WaterLabel)
{
    const auto* MappingProperty = FindFProperty<FObjectProperty>(AJTSCharacter::StaticClass(), TEXT("InputMappingContext"));
    const auto* Context = MappingProperty
        ? Cast<UInputMappingContext>(MappingProperty->GetObjectPropertyValue_InContainer(Host)) : nullptr;
    const auto* InputComponent = Cast<UEnhancedInputComponent>(Host->InputComponent);
    if (!Test.TestTrue(TEXT("The possessed avatar uses the gameplay input mapping"), Context && InputComponent)) return;

    auto* Vitals = Host->GetVitalsComponent();
    Vitals->RestoreVitals(25.f, 30.f);
    for (const TCHAR* Label : {FoodLabel, WaterLabel})
    {
        auto* Pickup = Find<AJTSWorldPickupActor>(Label);
        if (!Test.TestNotNull(Label, Pickup)) return;
        Near(Pickup, FVector(115, 0, 75));
        FMinimalViewInfo Aim;
        Aim.Location = Host->GetPawnViewLocation();
        Aim.Rotation = (Pickup->GetActorLocation() - Aim.Location).Rotation();
        CastChecked<APlayerController>(Host->GetController())->PlayerCameraManager->SetCameraCachePOV(Aim);
        const int32 Stock = Pickup->GetItemInstance().StackCount;
        bool bPressed = false;
        for (const auto& Mapping : Context->GetMappings())
            if (Mapping.Key == EKeys::G)
                for (const auto& Binding : InputComponent->GetActionEventBindings())
                    if (Binding->GetAction() == Mapping.Action && Binding->GetTriggerEvent() == ETriggerEvent::Started)
                    {
                        Binding->Execute(FInputActionInstance(Mapping.Action));
                        bPressed = true;
                        break;
                    }
        Test.TestTrue(TEXT("G has a bound consume-supply action"), bPressed);
        Test.TestTrue(Label, !IsValid(Pickup) || Pickup->GetItemInstance().StackCount == Stock - 1);
    }
    Test.TestEqual(TEXT("G restores 35 satiety from the placed food"), Vitals->GetSatiety(), 60.f);
    Test.TestEqual(TEXT("G restores 40 hydration from the placed water"), Vitals->GetHydration(), 70.f);
    Vitals->RestoreVitals(100.f, 100.f);
}


void FMarsMVPFlow::QueueB3()
{
    Act(TEXT("The real B3 entry supplies restore food and water through G"), [this]
    {
        CheckSupplies(TEXT("MC_MVP_B3_Supply_Entry_Food"), TEXT("MC_MVP_B3_Supply_Entry_Water"));
    });
    Act(TEXT("B3 validates 168 collision cells, four catwalks, four outlets and the 2.5 m bridge"), [this]
    {
        Test.TestEqual(TEXT("Authored B3 columns"), Pool->Cols, 12);
        Test.TestEqual(TEXT("Authored B3 rows"), Pool->Rows, 14);
        Test.TestEqual(TEXT("Authored B3 pier cells"), Pool->PierCells.Num(), 32);
        Test.TestEqual(TEXT("Authored B3 outlet count"), Pool->OutletCells.Num(), 4);
        Test.TestEqual(TEXT("Bridge width in centimeters"), AJTSB3Bridge::Width, 250.f);
        Test.TestFalse(TEXT("Bridge remains stowed before the local restart"), Bridge->IsDeployed());
        const auto* Zone = Find<AJTSInteriorZone>(TEXT("MC_B3_Zone"));
        for (int32 Cell = 0; Cell < Pool->GetCellCount(); ++Cell)
        {
            const FVector Center = Pool->GetCellCenter(Cell);
            const auto* Collision = Pool->GetCellCollision(Cell);
            Test.TestTrue(*FString::Printf(TEXT("Real ice grid cell %d lines up inside B3"), Cell),
                Zone && Zone->Contains(Center) && Pool->CellAt(Center) == Cell && Collision
                && FVector::DistSquared2D(Pool->GetTransform().InverseTransformPosition(Collision->GetComponentLocation()),
                    Pool->GetTransform().InverseTransformPosition(Center)) < 1.0);
        }
        Near(Feeder);
        Perception()->ReportGroundAction(Pool->GetCellCenter(4), Host, EJTSMarsVibration::Mining);
        Test.TestEqual(TEXT("The placed pool responds to an actual vibration before feeding"),
            Perception()->FindIceAmbushCell(*Pool, Feeder->GetActorLocation(), 1000), 4);
        Use(Feeder);
        Test.TestTrue(TEXT("The feeder overrides ice vibration with its configured bait cell"), Feeder->IsActive()
            && Perception()->FindIceAmbushCell(*Pool, Feeder->GetActorLocation(), 1000) == Feeder->GetBaitCell(Pool));
        Mark = Server->GetTimeSeconds();
    });
    Act(TEXT("Break one actual ice cell and put the lone 10 HP player into the opening"), [this]
    {
        for (int32 Index = 30; Index < 50; ++Index)
            if (!Pool->IsPier(Index) && !Pool->OutletCells.Contains(Index)) { HoleIndex = Index; break; }
        if (!Test.TestTrue(TEXT("A walkable non-pier rescue cell can break"), HoleIndex != INDEX_NONE && Pool->DamageCell(HoleIndex, 100)))
        { bFinished = true; return; }
        Near(Pool, FVector(0, -2100, 105), Guest);
        auto* Health = Host->GetHealthComponent();
        Health->SetInvulnerable(false);
        Health->SetMaxHealth(10.f, true);
        const FVector Center = Pool->GetCellCenter(HoleIndex);
        Place(Host, Center - Pool->GetActorUpVector() * 70, Center);
        Host->GetCharacterMovement()->SetComponentTickEnabled(false);
    });
    Wait(TEXT("B3 server detects hypothermia and client receives broken ice collision"), [this]
    {
        const auto* Remote = Replica(Pool);
        return Pool->GetSubmergedPlayers().Contains(Host) && Remote && !Remote->HasAuthority()
            && Remote->Cols == 12 && Remote->Rows == 14 && Remote->GetCellCollision(167)
            && Remote->GetCellState(HoleIndex) == EJTSIceCellState::Broken
            && Remote->GetCellCollision(HoleIndex)->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
    }, 3);
    Act(TEXT("Start three-second solo climb using the ladder spawned by the broken cell"), [this]
    {
        for (TActorIterator<AJTSPoolLadder> It(Server); It; ++It)
            if (It->GetOwner() == Pool && It->GetActorLocation().Equals(Pool->GetCellCenter(HoleIndex), 1))
            {
                Test.TestEqual(TEXT("Actual solo ladder hold"), It->GetInteractionHoldDuration_Implementation(Host), 3.f);
                Test.TestEqual(TEXT("Authored B3 cold water damage per second"), Pool->HypothermiaDamagePerSecond, 1.8f);
                Hold(*It);
                return;
            }
        Test.AddError(TEXT("No rescue ladder spawned for the broken cell"));
        bFinished = true;
    });
    Wait(TEXT("The 10 HP player survives and returns to a dry position"), [this]
    {
        auto* Health = Host->GetHealthComponent();
        if (Health->IsDead()) { Test.AddError(TEXT("B3 solo rescue player died before reaching the ladder")); bFinished = true; return true; }
        if (Pool->GetSubmergedPlayers().Contains(Host)) return false;
        Test.TestTrue(TEXT("The three-second rescue succeeds under cold-water damage and nearby patrols"),
            Health->GetHealth() > 0.f && Health->GetHealth() <= 5.6f);
        Health->SetMaxHealth(100.f, true);
        Health->SetInvulnerable(true);
        Host->GetCharacterMovement()->SetComponentTickEnabled(true);
        return true;
    }, 6);
    Wait(TEXT("B3 feeder covers vibration for 20 seconds then expires"), [this]
    {
        const double Age = Server->GetTimeSeconds() - Mark;
        if (Feeder->IsActive()) return false;
        Test.TestTrue(TEXT("Feeder expires at twenty simulated seconds"), FMath::IsNearlyEqual(Age, 20., .5));
        return true;
    }, 32);
    QueueTerminal(2);
    Act(TEXT("B3 restart opens four outlets and enables bridge deployment"), [this]
    {
        for (int32 Outlet : Pool->OutletCells)
            Test.TestEqual(TEXT("Restarted outlet stays broken"), Pool->GetCellState(Outlet), EJTSIceCellState::Broken);
        const FVector Handle = Bridge->GetInteractionWorldLocation(Feeder->GetActorLocation());
        Place(Host, Handle + Bridge->GetActorUpVector() * 50 - Bridge->GetActorRightVector() * 100, Handle);
        Use(Bridge);
    });
    Wait(TEXT("Bridge deploys and replicates with Mars_B3_Bridge_Down"), [this]
    {
        const auto* Remote = Replica(Bridge);
        return Bridge->IsDeployed() && Flag(TEXT("Mars_B3_Bridge_Down")) && Remote && Remote->IsDeployed();
    });
}

void FMarsMVPFlow::QueueB4()
{
    Act(TEXT("Attempt the vault's physical reader with B1 through B3"), [this]
    {
        const auto Device = Inventory()->GetActiveItem();
        const int32 BadgeCount = Algo::CountIf(Device.CredentialIds,
            [](FName Id) { return Id.ToString().StartsWith(TEXT("Mars_Badge_")); });
        Test.TestEqual(TEXT("The same communicator has exactly three badges before B4"), BadgeCount, 3);
        SwipeVaultReader();
    });
    Wait(TEXT("The three-badge swipe is denied with B4 still red"), [this]
    {
        return Vault->ReaderState == EJTSAccessReaderState::Denied && !Vault->bAuthorized && !Vault->bOpen
            && !Flag(Vault->UnlockedFlag) && VaultNeonMatches(VaultSign) && VaultNeonMatches(Replica(VaultSign));
    });
    Act(TEXT("B4 has six independent hand-operated turners and requires bioelectric power"), [this]
    {
        TSet<const AJTSSoilBed*> Beds;
        for (auto* Turner : Turners)
        {
            Test.TestTrue(TEXT("Each placed turner has its own bed and a rear handle"),
                Turner->Bed && !Beds.Contains(Turner->Bed) && Turner->bWalkBehind && !Turner->bRunning);
            Beds.Add(Turner->Bed);
        }
        Test.TestEqual(TEXT("Six distinct beds"), Beds.Num(), 6);
        Test.TestEqual(TEXT("An empty fuel cell keeps the terminal unpowered"), Terminals[3]->GetExternalSpeedMultiplier(), 0.f);
        Near(Shortcut);
        Test.TestFalse(TEXT("Inside shortcut does not bypass the B4 restart"), Shortcut->CanExecuteInteraction_Implementation(Host));
        if (Worms->GetSpawnedEnemyCount() == 0) Worms->Activate(Mars, nullptr);
        Test.TestEqual(TEXT("Twelve actual burrow mouths are visible"), FMarsSettlementView::VisibleMouths(*Worms), 12);
        Test.TestEqual(TEXT("Twelve authored burrow mouths are populated"), Worms->GetSpawnedEnemyCount(), 12);

        Near(FuelCell, FVector(175, 0, 95));
        Test.TestFalse(TEXT("A player with no cakes cannot feed the cell"), FuelCell->CanExecuteInteraction_Implementation(Host));
        auto* InventoryComponent = Inventory();
        FJTSItemInstance Stowed;
        int32 FuelSlot = INDEX_NONE;
        for (int32 Slot = 0; Slot < InventoryComponent->GetInventoryCapacity(); ++Slot)
        {
            const FJTSItemInstance Item = InventoryComponent->GetItemAtSlot(Slot);
            if (Item.InstanceId != Communicator && InventoryComponent->TryExchangeItemAtSlot(Slot, Item.InstanceId,
                UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake, 7), Stowed))
            {
                FuelSlot = Slot;
                break;
            }
        }
        if (!Test.TestTrue(TEXT("Stage enough feedstock without replacing the communicator"), FuelSlot != INDEX_NONE))
        {
            bFinished = true;
            return;
        }
        for (int32 Count = 0; Count < 7; ++Count) Use(FuelCell);
        Test.TestEqual(TEXT("Each feeding consumes one cake"), Inventory()->GetItemCount(EJTSItemId::Vermicake), 0);
        Test.TestTrue(TEXT("Feeding powers the terminal"), Terminals[3]->GetExternalSpeedMultiplier() > 0);
        if (!Stowed.IsEmpty())
        {
            FJTSItemInstance Empty;
            Test.TestTrue(TEXT("Return the equipment to its original slot"),
                InventoryComponent->TryExchangeItemAtSlot(FuelSlot, FGuid(), Stowed, Empty));
        }
    });
    QueueTerminal(3);
    Wait(TEXT("B4 restart halves the population to six and keeps the bioelectric supply online"), [this]
    {
        return FMarsSettlementView::VisibleMouths(*Worms) == 6 && Worms->GetSpawnedEnemyCount() <= 6
            && FuelCell->OutputLevel == 3;
    });
    Act(TEXT("Use the restarted B4 inside shortcut and verify its linked exterior arrival"), [this]
    {
        Near(Shortcut);
        Use(Shortcut);
    });
    Wait(TEXT("Inside shortcut reaches the Mars surface and records Mars_B4_WormHole_Open"), [this]
    {
        return Flag(TEXT("Mars_B4_WormHole_Open"))
            && Host->GetActorLocation().Equals(Shortcut->Destination->GetActorLocation(), 200);
    });
    Act(TEXT("Traverse the now-unlocked surface shortcut back into B4"), [this]
    {
        Near(ShortcutOutside);
        Use(ShortcutOutside);
    });
    Wait(TEXT("Surface endpoint reaches the true underground arrival"), [this]
    {
        return Host->GetActorLocation().Equals(ShortcutOutside->Destination->GetActorLocation(), 200);
    });
    Act(TEXT("Present the earned B4 badge to its physical tunnel reader"), [this]
    {
        Near(TunnelGate, FVector(140, 0, 95));
        Use(TunnelGate);
    });
    Wait(TEXT("B4 tunnel gate opens and replicates after physical badge scan"), [this]
    {
        return TunnelGate->bOpen && Flag(TEXT("Mars_B4_TunnelGate_Open")) && OnClient(TunnelGate, true);
    });
}

void FMarsMVPFlow::QueueVault()
{
    Act(TEXT("Authorize the seed vault with all four earned badges"), [this]
    {
        const auto Device = Inventory()->GetActiveItem();
        Test.TestTrue(TEXT("All four lights are green before any successful swipe"),
            VaultNeonMatches(VaultSign) && VaultNeonMatches(Replica(VaultSign)) && !Flag(Vault->UnlockedFlag));
        Test.TestTrue(TEXT("The selected communicator has every required badge"), Device.InstanceId == Communicator
            && Vault->RequiredCredentialIds.Num() == 4
            && !Vault->RequiredCredentialIds.ContainsByPredicate([&Device](FName Id) { return !Device.CredentialIds.Contains(Id); }));
        SwipeVaultReader();
    });
    Wait(TEXT("The badge reader opens the real vault and the client sees it"), [this]
    {
        return Vault->bOpen && Flag(TEXT("Mars_SeedVault_Open")) && OnClient(Vault, true);
    }, 12, false);
    Wait(TEXT("An actual player capsule fits through the open vault into the arena"), [this]
    {
        const FTransform& DoorFrame = Vault->GetActorTransform();
        const FVector Start = DoorFrame.TransformPositionNoScale(FVector(215, 0, 105));
        const FVector End = DoorFrame.TransformPositionNoScale(FVector(-215, 0, 105));
        FCollisionQueryParams Params(SCENE_QUERY_STAT(MarsVaultPassage), false, Host);
        Params.AddIgnoredActor(Guest);
        FHitResult Hit;
        return !Encounter->bArenaClosed && !Server->SweepSingleByChannel(Hit, Start, End, Vault->GetActorQuat(),
            ECC_Pawn, Host->GetCapsuleComponent()->GetCollisionShape(), Params);
    }, 6, false);
}

void FMarsMVPFlow::QueueFinale()
{
    Act(TEXT("Place both players inside the actual Tuantuan encounter room"), [this]
    {
        if (!Test.TestNotNull(TEXT("Tuantuan encounter has a rear activation volume"), Encounter->ActivationVolume.Get()))
        {
            bFinished = true;
            return;
        }
        Near(Encounter->ActivationVolume.Get(), FVector(0, -130, -90));
        Near(Encounter->ActivationVolume.Get(), FVector(0, 130, -90), Guest);
    });
    Wait(TEXT("Tuantuan spawns with the retreat route open"), [this]
    {
        return !Encounter->bLockArenaOnEnter && !Encounter->bArenaClosed && IsValid(Encounter->ActiveBoss);
    });
    Act(TEXT("Check the authored Tuantuan phases, charge stagger and cooperative flip"), [this]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = IsValid(Boss) ? Boss->FindComponentByClass<UJTSBossPhaseComponent>() : nullptr;
        if (!Test.TestTrue(TEXT("Tuantuan Blueprint preserves its phases and flip configuration"),
            Phase && Phase->Phases.Num() == 4 && Phase->bCooperativeFlip && Boss->Combat->bStaggerOnChargeObstacle))
            bFinished = true;
    });
    Wait(TEXT("The configured boss enters the opening phase"), [this]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = IsValid(Boss) ? Boss->FindComponentByClass<UJTSBossPhaseComponent>() : nullptr;
        return Phase && Phase->PhaseIndex == 0 && Boss->ShouldShowHealthBar(Host);
    });
    Act(TEXT("Find clear interaction approaches for both players during the real Tuantuan stagger"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        Boss->Combat->HoldStagger(6.f);
        const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        const FBox Bounds = Boss->GetComponentsBoundingBox(true);
        const FVector Target = Bounds.IsValid ? Bounds.GetCenter() : Boss->GetActorLocation();
        for (auto* Player : {Host, Guest})
        {
            const auto* Other = Player == Host ? Guest : Host;
            bool bClear = false;
            for (const FVector& Offset : {FVector(-255, 0, 20), FVector(255, 0, 20), FVector(0, 255, 20), FVector(0, -255, 20),
                FVector(175, 175, 20), FVector(-175, 175, 20), FVector(175, -175, 20), FVector(-175, -175, 20)})
            {
                FJTSPlanetSurfaceHit Ground;
                const FVector Point = Boss->GetTransform().TransformPositionNoScale(Offset);
                if (!AJTSInteriorZone::ProjectFloor(Mars, Point, Ground)) continue;
                const FVector Up = Mars->GetRadialUpVector(Ground.ImpactPoint);
                const FVector Stand = Ground.ImpactPoint + Up * (Player->GetSimpleCollisionHalfHeight() + 4);
                if (!Encounter->TriggerRoom->Contains(Stand) || Other->GetActorLocation().Equals(Stand, 115)
                    || FVector::DistSquared(Stand, Target) > FMath::Square(400.)) continue;
                Place(Player, Stand, Target);
                FHitResult Hit;
                FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsTestFlip), false, Player);
                if (!Phase->CanFlip(Player) || (Server->LineTraceSingleByChannel(Hit, Player->GetPawnViewLocation(), Target, ECC_Visibility, Query)
                    && Hit.GetActor() != Boss && !Hit.ImpactPoint.Equals(Target, 18))) continue;
                bClear = true;
                break;
            }
            if (!Test.TestTrue(TEXT("Each player can reach Tuantuan through real arena collision"), bClear))
            { bFinished = true; return; }
        }
    });
    Wait(TEXT("The connected player sees the actual Tuantuan stagger and a reachable flip interaction"), [this]
    {
        for (TActorIterator<AJTSPlanetBoss> It(Client); It; ++It)
            if (It->GetClass() == Encounter->ActiveBoss->GetClass() && !It->HasAuthority() && It->CanInteract_Implementation(Peer))
            {
                ClientBoss = *It;
                return true;
            }
        return false;
    }, 5);
    Act(TEXT("Hold to flip Tuantuan on the host and send the guest hold over its owner RPC"), [this]
    {
        Mark = Server->GetTimeSeconds();
        Hold(Encounter->ActiveBoss.Get());
        Hold(ClientBoss, Peer);
    });
    Wait(TEXT("Both holds produce the eight-second cooperative flip on the server and client"), [this]
    {
        const auto* Phase = Encounter->ActiveBoss->FindComponentByClass<UJTSBossPhaseComponent>();
        const auto* RemotePhase = ClientBoss->FindComponentByClass<UJTSBossPhaseComponent>();
        return Phase->FlippedUntil > Server->GetTimeSeconds()
            && FMath::IsNearlyEqual(Phase->FlippedUntil - Mark, 8., .95)
            && FMath::IsNearlyEqual(Phase->FlippedUntil, RemotePhase->FlippedUntil);
    }, 4);
    Act(TEXT("Defeat the flipped Tuantuan through its normal damage entry point"), [this]
    {
        Encounter->ActiveBoss->TakeDamage(100000.f, FDamageEvent(), Host->GetController(), Host);
    });
    Wait(TEXT("Defeating Tuantuan spawns the actual encounter-owned collar pickup"), [this]
    {
        for (TActorIterator<AJTSExpeditionKeyPickup> It(Server); It; ++It)
            if (It->GetOwner() == Encounter && It->ImportantItemId == TEXT("Mars_TrackingCollar"))
            {
                Near(*It);
                Use(*It);
                return true;
            }
        return false;
    });
    Wait(TEXT("Collar and Noctis coordinate propagate to client"), [this]
    {
        return State()->HasImportantItem(TEXT("Mars_TrackingCollar")) && State()->LoadedCoordinateIds.Contains(TEXT("Mars_Noctis"))
            && ClientState()->HasImportantItem(TEXT("Mars_TrackingCollar")) && ClientState()->LoadedCoordinateIds.Contains(TEXT("Mars_Noctis"));
    });
    Act(TEXT("Disk save and reload retain all earned progression and both player snapshots"), [this]
    {
        auto* Exp = Expedition();
        if (!Test.TestTrue(TEXT("Save isolated snapshot to disk"), Exp->SaveNow())) return;
        const FJTSExpeditionSnapshot Before = Exp->GetSnapshot();
        Exp->GetMutableSnapshot() = FJTSExpeditionSnapshot();
        if (!Test.TestTrue(TEXT("Reload isolated snapshot from disk"), Exp->LoadExpeditionSlot(4))) return;
        const FJTSExpeditionSnapshot& After = Exp->GetSnapshot();
        const auto Same = [](const TSet<FName>& A, const TSet<FName>& B) { return A.Num() == B.Num() && A.Difference(B).IsEmpty(); };
        Test.TestTrue(TEXT("Every acquired facility flag, badge, encounter, log and coordinate survives"),
            Same(Before.FacilityFlagIds, After.FacilityFlagIds) && Same(Before.ImportantItemIds, After.ImportantItemIds)
            && Same(Before.LoadedCoordinateIds, After.LoadedCoordinateIds) && Same(Before.DefeatedEncounterIds, After.DefeatedEncounterIds)
            && Same(Before.ReadLogIds, After.ReadLogIds) && After.CurrentMapPackage == MarsMap);
        Test.TestEqual(TEXT("Both authoritative players survive saving"), After.Players.Num(), 2);
        const FJTSItemInstance* ReloadedCommunicator = nullptr;
        for (const auto& Saved : Before.Players)
        {
            const auto* Reloaded = After.Players.FindByPredicate([&](const FJTSPlayerSnapshot& Entry) { return Entry.PlayerId == Saved.PlayerId; });
            Test.TestTrue(TEXT("Each player's interior position survives snapshot reload"), Reloaded
                && Reloaded->InteriorZoneId == Saved.InteriorZoneId && Reloaded->InteriorLocalPosition.Equals(Saved.InteriorLocalPosition, 1));
            if (Reloaded)
                if (const auto* Item = Reloaded->ItemInventory.FindByPredicate([this](const FJTSItemInstance& Item) { return Item.InstanceId == Communicator; }))
                    ReloadedCommunicator = Item;
        }
        if (Test.TestNotNull(TEXT("The original physical communicator survives disk reload"), ReloadedCommunicator))
            for (const auto* Terminal : Terminals)
                Test.TestTrue(TEXT("An earned badge is still encoded in the restored communicator"),
                    ReloadedCommunicator->CredentialIds.Contains(Terminal->CredentialId));
        Exp->SyncProgression();
    });
}

void FMarsMVPFlow::QueueReplication()
{
    Act(TEXT("Set up the powered chapter and credential for isolated network checks"), [this]
    {
        Expedition()->SetFacilityFlag(TEXT("Mars_Power"));
        FJTSItemInstance Item = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
        Item.CredentialIds.Add(TEXT("MarsEcologyAccess"));
        Communicator = Item.InstanceId;
        int32 Remaining = 0;
        Test.TestTrue(TEXT("Authoritative inventory accepts the network fixture credential"), Inventory()->TryAddItem(Item, Remaining) && Remaining == 0);
        Expedition()->SyncProgression();
        Near(EastDoor, FVector(180, -160, 98));
        Input(Host)->ServerTryInteract(EastDoor);
    });
    Wait(TEXT("Client receives the authorized east door and carried communicator position"), [this]
    {
        const auto* RemoteState = ClientState();
        if (!RemoteState) return false;
        const auto Tracking = RemoteState->GetCredentialTracking();
        return EastDoor->bOpen && OnClient(EastDoor, true) && Tracking.Location == EJTSCredentialLocation::Carried
            && Tracking.Position.Equals(Host->GetActorLocation(), 150);
    });
    Act(TEXT("Prepare two carried items for the remote quickbar"), [this]
    {
        Guest->GetPlayerState<AJTSPlayerState>()->RestoreProgression(10, 0, 0, 1, 0, 0);
        TArray<FJTSItemInstance> Items;
        Items.SetNum(3);
        Items[0] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp);
        Items[2] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Pickaxe);
        Guest->GetInventoryComponent()->RestoreItems(Items, 0);
    });
    Wait(TEXT("The owning client receives both quickbar item identities"), [this]
    {
        const auto* Local = Peer->GetInventoryComponent();
        return Local->GetItemAtSlot(0).ItemId == EJTSItemId::WaistLamp
            && Local->GetItemAtSlot(2).ItemId == EJTSItemId::Pickaxe;
    });
    Act(TEXT("The remote owner moves the lamp into an empty slot"), [this]
    {
        auto* Local = Peer->GetInventoryComponent();
        Local->ServerMoveInventorySlot(0, Local->GetItemAtSlot(0).InstanceId, 1, FGuid());
    });
    Wait(TEXT("The server and owning client agree on the moved lamp"), [this]
    {
        const auto* Local = Peer->GetInventoryComponent();
        return Local->GetItemAtSlot(0).IsEmpty() && Local->GetItemAtSlot(1).ItemId == EJTSItemId::WaistLamp
            && Guest->GetInventoryComponent()->GetItemAtSlot(1).InstanceId == Local->GetItemAtSlot(1).InstanceId;
    });
    Act(TEXT("The remote owner swaps the lamp and pickaxe"), [this]
    {
        auto* Local = Peer->GetInventoryComponent();
        Local->ServerMoveInventorySlot(1, Local->GetItemAtSlot(1).InstanceId, 2, Local->GetItemAtSlot(2).InstanceId);
    });
    Wait(TEXT("The server and owning client agree on the swapped slots"), [this]
    {
        const auto* Local = Peer->GetInventoryComponent();
        const auto* Authoritative = Guest->GetInventoryComponent();
        return Local->GetItemAtSlot(1).ItemId == EJTSItemId::Pickaxe && Local->GetItemAtSlot(2).ItemId == EJTSItemId::WaistLamp
            && Authoritative->GetItemAtSlot(1).InstanceId == Local->GetItemAtSlot(1).InstanceId
            && Authoritative->GetItemAtSlot(2).InstanceId == Local->GetItemAtSlot(2).InstanceId;
    });
    Act(TEXT("Damage an authored pool cell and move the client to the pool"), [this]
    {
        bReportedTerminalState = false;
        Near(Pool, FVector(0, -2100, 105), Guest);
        for (int32 Index = 30; Index < 50; ++Index)
            if (!Pool->IsPier(Index) && !Pool->OutletCells.Contains(Index)) { HoleIndex = Index; break; }
        if (!Test.TestTrue(TEXT("Actual B3 cell breaks on the server"), HoleIndex != INDEX_NONE && Pool->DamageCell(HoleIndex, 100)))
            bFinished = true;
    });
    Wait(TEXT("Client receives B3 broken cell state and disabled collision"), [this]
    {
        const auto* Remote = Replica(Pool);
        if (!bReportedTerminalState && FPlatformTime::Seconds() - StepStarted > 3)
        {
            bReportedTerminalState = true;
            ReportNetState(Pool);
            UE_LOG(LogTemp, Display, TEXT("Mars MVP pool cell %d: server %d, client %d, collision %d"), HoleIndex,
                int32(Pool->GetCellState(HoleIndex)), Remote ? int32(Remote->GetCellState(HoleIndex)) : -1,
                Remote ? int32(Remote->GetCellCollision(HoleIndex)->GetCollisionEnabled()) : -1);
        }
        return Remote && !Remote->HasAuthority() && Remote->Cols == 12 && Remote->Rows == 14
            && Remote->GetCellCollision(167) && Remote->GetCellState(HoleIndex) == EJTSIceCellState::Broken
            && Remote->GetCellCollision(HoleIndex)->GetCollisionEnabled() == ECollisionEnabled::NoCollision;
    }, 8, false);
    Act(TEXT("Place the remote player by the authored B4 turner"), [this]
    {
        ReplicationTurnerStart = Turners[0]->GetActorLocation();
        Near(Turners[0], FVector(-220, 0, 65), Guest);
        Guest->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    });
    Wait(TEXT("Client player has a locally reachable windrow turner"), [this]
    {
        const auto* Remote = Replica(Turners[0]);
        return Remote && !Remote->HasAuthority() && Remote->CanInteract_Implementation(Peer)
            && Turners[0]->CanGrab(Guest);
    });
    Act(TEXT("Client sends its owner RPC to start the actual B4 turner"), [this]
    {
        Peer->ServerBeginWindrowPush(Replica(Turners[0]));
    });
    Wait(TEXT("The remote player grips the turner without causing movement or providing terminal power"), [this]
    {
        const auto* Remote = Replica(Turners[0]);
        const auto* Terminal = Replica(Terminals[3]);
        return Turners[0]->GetOperator() == Guest && Remote && Remote->GetOperator() == Peer
            && Remote->GetActorLocation().Equals(ReplicationTurnerStart, 2.)
            && Terminal && Terminal->GetExternalSpeedMultiplier() == 0.f;
    });
    QueueTerminal(0);
    Wait(TEXT("B1 venting hides spore fog on both server and client"), [this]
    {
        auto* Fog = Find<AJTSFacilityHazard>(TEXT("MC_B1_Spores"));
        const auto* Remote = Fog ? Replica(Fog) : nullptr;
        if (!bReportedTerminalState && FPlatformTime::Seconds() - StepStarted > 2.)
        {
            bReportedTerminalState = true;
            Test.AddInfo(FString::Printf(TEXT("B1 fog authority %d replicates %d clearance %d, client role %d clearance %d visibility %d"),
                Fog && Fog->HasAuthority(), Fog && Fog->GetIsReplicated(), Fog && Fog->bFogCleared,
                Remote ? int32(Remote->GetLocalRole()) : -1, Remote && Remote->bFogCleared,
                Remote && Remote->Visual->IsVisible()));
        }
        return Fog && Remote && Fog->bFogCleared && Remote->bFogCleared
            && !Fog->Visual->IsVisible() && !Remote->Visual->IsVisible();
    });
    Act(TEXT("Give the remote player a scanner and place them by the B4 sample"), [this]
    {
        auto* Sample = Find<AJTSWorldPickupActor>(TEXT("MC_MVP_B4_DemoVermicake"));
        if (!Test.TestNotNull(TEXT("Authored B4 demonstration sample"), Sample)) return;
        auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(Guest);
        if (!Test.TestNotNull(TEXT("Mars surface gameplay manager"), Manager)) return;
        Manager->SetCurrentPlanet(Mars);
        Manager->SetTravelState(EJTSSpaceTravelState::Surface);
        Manager->SetSurfaceGameplayReady(true);
        Guest->GetInventoryComponent()->RestoreItems(
            {UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)}, 0);
        Near(Sample, FVector(145, 0, 102), Guest);
    });
    const auto ScannerView = MakeShared<TWeakObjectPtr<ACameraActor>>();
    const auto AimPeerAtSample = [this, ScannerView]
    {
        const auto* Sample = Find<AJTSWorldPickupActor>(TEXT("MC_MVP_B4_DemoVermicake"));
        if (!Sample) return false;
        auto* Controller = CastChecked<APlayerController>(Peer->GetController());
        if (!ScannerView->IsValid())
        {
            *ScannerView = Client->SpawnActor<ACameraActor>();
            if (!ScannerView->IsValid()) return false;
            Controller->SetViewTarget(ScannerView->Get());
        }
        FMinimalViewInfo Camera;
        Camera.Location = Peer->GetPawnViewLocation();
        Camera.Rotation = (Sample->GetInteractionTargetWorldLocation() - Camera.Location).Rotation();
        ScannerView->Get()->SetActorLocationAndRotation(Camera.Location, Camera.Rotation);
        Controller->PlayerCameraManager->SetCameraCachePOV(Camera);
        return true;
    };
    Wait(TEXT("The owning client is ready and the sample is initially unknown to the expedition"), [this, AimPeerAtSample]
    {
        return FVector::DistSquared(Guest->GetActorLocation(), Peer->GetActorLocation()) < FMath::Square(80.)
            && Peer->FindComponentByClass<UJTSHandScannerComponent>()->CanUseScanner()
            && !ClientState()->GetDiscoveryComponent()->Knows(EJTSItemId::Vermicake) && AimPeerAtSample();
    });
    Act(TEXT("The remote owner raises the communicator and requests a handheld scan"), [this, AimPeerAtSample]
    {
        AimPeerAtSample();
        Peer->FindComponentByClass<UJTSRangedWeaponComponent>()->StartAim();
        Peer->FindComponentByClass<UJTSHandScannerComponent>()->RequestScan();
    });
    Wait(TEXT("The server accepts the scan and replicates active progress to its owner"), [this, AimPeerAtSample]
    {
        AimPeerAtSample();
        return Guest->FindComponentByClass<UJTSHandScannerComponent>()->IsScanning()
            && Peer->FindComponentByClass<UJTSHandScannerComponent>()->IsScanning();
    });
    Wait(TEXT("Discovery replicates to the whole expedition without consuming the sample"), [this, AimPeerAtSample]
    {
        AimPeerAtSample();
        const auto* Sample = Find<AJTSWorldPickupActor>(TEXT("MC_MVP_B4_DemoVermicake"));
        return Sample && Sample->IsAvailableForAnalysis()
            && State()->GetDiscoveryComponent()->Knows(EJTSItemId::Vermicake)
            && ClientState()->GetDiscoveryComponent()->Knows(EJTSItemId::Vermicake);
    });
}

void FMarsMVPFlow::QueueTuantuanRetreat()
{
    const auto HealthBarIs = [](AJTSCharacter* Player, bool bVisible)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Player, Widgets, UJTSBossHealthWidget::StaticClass(), true);
        return Widgets.ContainsByPredicate([&](const UUserWidget* Widget)
        {
            return Widget->GetOwningPlayer() == Player->GetController()
                && CastChecked<UJTSBossHealthWidget>(Widget)->IsHealthBarVisible() == bVisible;
        });
    };
    Wait(TEXT("Locate the authored Tuantuan arena, vault door and charge pillars"), [this]
    {
        Encounter = Find<AJTSNestBossEncounter>(TEXT("MC_Encounter_Tuantuan"));
        Vault = Find<AJTSAutomaticAccessDoor>(TEXT("MC_BR_Door"));
        Mars = Encounter ? Encounter->Planet.Get() : nullptr;
        if (!Mars || !Vault || !Encounter->TriggerRoom || !Encounter->ActivationVolume
            || Encounter->TriggerRoom->CircularRadius <= 0.f || Encounter->bLockArenaOnEnter) return false;
        for (int32 Index = 1; Index <= 5; ++Index)
            if (!Find<AStaticMeshActor>(*FString::Printf(TEXT("MC_Tuantuan_ChargePillar_%02d"), Index))) return false;
        return true;
    });
    Act(TEXT("Unlock the actual vault and place one player on each side of the threshold"), [this]
    {
        Expedition()->BeginNewExpeditionInSlot(4, TEXT("Tuantuan retreat automation"));
        Expedition()->RecordImportantItem(TEXT("MarsEcologyAccess"));
        Expedition()->SetFacilityFlag(TEXT("Mars_Power"));
        Expedition()->SetFacilityFlag(TEXT("Mars_BR_Authorized"));
        Expedition()->SetFacilityFlag(TEXT("Mars_SeedVault_Open"));
        if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(Server))
        {
            Manager->SetCurrentPlanet(Mars);
            Manager->SetTravelState(EJTSSpaceTravelState::Surface);
            Manager->SetSurfaceGameplayReady(true);
        }
        Host->GetHealthComponent()->SetInvulnerable(true);
        Guest->GetHealthComponent()->SetInvulnerable(true);
        const auto& Frame = Vault->GetActorTransform();
        VaultInside = Frame.TransformPositionNoScale(FVector(-240, 0, 105));
        VaultOutside = Frame.TransformPositionNoScale(FVector(240, 0, 105));
        if (!Encounter->TriggerRoom->Contains(VaultInside)) Swap(VaultInside, VaultOutside);
        Test.TestTrue(TEXT("The two test positions straddle the authored room boundary"),
            Encounter->TriggerRoom->Contains(VaultInside) && !Encounter->TriggerRoom->Contains(VaultOutside));
        Place(Host, VaultInside, VaultOutside);
        Place(Guest, VaultOutside, VaultInside);
    });
    Act(TEXT("Walk into the rear activation area while the guest stays outside"), [this]
    {
        Near(Encounter->ActivationVolume.Get(), FVector(0, 100, -90));
    });
    Wait(TEXT("The boss emerges inside the vault and the server leaves the arena open"), [this, HealthBarIs]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        if (!Boss || Boss->Combat->GetAction() != EJTSBossAction::Emerge || !Vault->bOpen || !HealthBarIs(Host, false)) return false;
        BossHome = Boss->GetActorTransform();
        return !Encounter->bArenaClosed && Boss->Combat->IsInsideMovementBounds(BossHome.GetLocation());
    });
    Wait(TEXT("Only the player in the room sees the on-screen health bar after emergence"), [this, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        for (TActorIterator<AJTSPlanetBoss> It(Client); It; ++It)
            if (It->GetClass() == Boss->GetClass()) { ClientBoss = *It; break; }
        return ClientBoss && ClientBoss->Combat->GetArenaZone() == Replica(Encounter->TriggerRoom.Get())
            && !ClientBoss->ShouldShowHealthBar(Peer) && HealthBarIs(Host, true) && HealthBarIs(Peer, false);
    });
    Act(TEXT("Verify the retreat doorway is traversable during combat and drive the boss into P2"), [this]
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(TuantuanRetreatPassage), false, Host);
        Query.AddIgnoredActor(Guest);
        FHitResult Hit;
        Test.TestFalse(TEXT("A player capsule can move out through the door during combat"),
            Server->SweepSingleByChannel(Hit, VaultInside, VaultOutside, Vault->GetActorQuat(), ECC_Pawn, Host->GetCapsuleComponent()->GetCollisionShape(), Query));
        auto* Boss = Encounter->ActiveBoss.Get();
        const float FullHealth = Boss->Health->GetMaxHealth();
        Test.TestEqual(TEXT("The additional player scales the encounter health pool"), FullHealth, 1310.f);
        Test.TestEqual(TEXT("Players outside the room cannot damage the boss"),
            Boss->TakeDamage(50.f, FDamageEvent(), Guest->GetController(), Guest), 0.f);
        Boss->Combat->HoldStagger(60.f);
        Boss->Health->ApplyDamage(FullHealth * .4f, Host->GetController(), Host, true);
    });
    Wait(TEXT("The P2 brood wave is owned by the boss in the room"), [this]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        if (Phase->PhaseIndex != 1) return false;
        BossSummons.Reset();
        for (TActorIterator<AActor> It(Server); It; ++It)
            if (It->GetOwner() == Boss && It->IsA(Phase->Phases[1].SummonClass)) BossSummons.Add(*It);
        return BossSummons.Num() == 3;
    });
    Act(TEXT("Push the boss through both molts and bring the remote player into the room"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        Boss->Health->ApplyDamage(Boss->Health->GetMaxHealth() * .33f, Host->GetController(), Host, true);
        Place(Guest, VaultInside - Vault->GetActorRightVector() * 110, BossHome.GetLocation());
    });
    Wait(TEXT("The first molt and the remote player's local health bar are visible"), [this, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        return Phase->PhaseIndex == 2 && Boss->Mesh->GetSkeletalMeshAsset() == Phase->Phases[2].Form
            && HealthBarIs(Peer, true);
    });
    Act(TEXT("Reach the last soft-shell form and have the host retreat first"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        Boss->Health->ApplyDamage(Boss->Health->GetMaxHealth() * .16f, Host->GetController(), Host, true);
        Place(Host, VaultOutside, VaultInside);
    });
    Wait(TEXT("The retreating host loses the bar while the remote player continues fighting P3"), [this, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        return Phase->PhaseIndex == 3 && Boss->Mesh->GetSkeletalMeshAsset() == Phase->Phases[3].Form
            && Boss->Combat->IsEncounterActive() && HealthBarIs(Host, false) && HealthBarIs(Peer, true);
    });
    Act(TEXT("Retreat the last living player through the open doorway"), [this]
    {
        Place(Guest, VaultOutside - Vault->GetActorRightVector() * 110, VaultInside);
    });
    Wait(TEXT("Both screens hide the bar and the boss returns home with full health and the P1 shell"), [this, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        const auto* RemotePhase = ClientBoss->FindComponentByClass<UJTSBossPhaseComponent>();
        return !Boss->Combat->IsEncounterActive() && !ClientBoss->Combat->IsEncounterActive()
            && !Encounter->bArenaClosed && Boss->GetActorTransform().Equals(BossHome, .2)
            && Boss->Health->GetHealthNormalized() == 1.f && ClientBoss->Health->GetHealthNormalized() == 1.f
            && Phase->PhaseIndex == 0 && RemotePhase->PhaseIndex == 0 && Phase->FlippedUntil == 0
            && Boss->Mesh->GetSkeletalMeshAsset() == Phase->Phases[0].Form
            && ClientBoss->Mesh->GetSkeletalMeshAsset() == RemotePhase->Phases[0].Form
            && FMath::IsNearlyEqual(Phase->GetDamageMultiplier(), .62f)
            && Boss->Combat->WalkSpeed == Phase->Phases[0].WalkSpeed && Boss->Combat->ChargeSpeed == Phase->Phases[0].ChargeSpeed
            && Boss->Combat->Attacks.Num() == 3 && Boss->Combat->Attacks.Contains(EJTSBossAction::Charge)
            && !BossSummons.ContainsByPredicate([](const auto& Summon) { return Summon.IsValid(); })
            && HealthBarIs(Host, false) && HealthBarIs(Peer, false);
    });
    Act(TEXT("Return to the rear of the room to wake the reset boss"), [this]
    {
        Near(Encounter->ActivationVolume.Get(), FVector(0, 100, -90));
    });
    Wait(TEXT("The reset encounter emerges again at full health"), [this, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        return Boss->Combat->GetAction() == EJTSBossAction::Emerge && Boss->Health->GetHealthNormalized() == 1.f
            && HealthBarIs(Host, false);
    });
    Wait(TEXT("The boss is fightable again after re-entry"), [this, HealthBarIs]
    {
        return Encounter->ActiveBoss->Combat->IsDamageable() && HealthBarIs(Host, true);
    });
    Act(TEXT("Defeat the reawakened boss through the normal damage path"), [this]
    {
        Encounter->ActiveBoss->TakeDamage(100000, FDamageEvent(), Host->GetController(), Host);
    });
    Wait(TEXT("Both bars disappear on death and the actual tracking collar can be picked up"), [this, HealthBarIs]
    {
        if (!HealthBarIs(Host, false) || !HealthBarIs(Peer, false)) return false;
        for (TActorIterator<AJTSExpeditionKeyPickup> It(Server); It; ++It)
            if (It->GetOwner() == Encounter && It->ImportantItemId == TEXT("Mars_TrackingCollar"))
            {
                Near(*It);
                Use(*It);
                return true;
            }
        return false;
    });
    Wait(TEXT("The tracking collar from the restarted encounter replicates to both players"), [this]
    {
        return State()->HasImportantItem(TEXT("Mars_TrackingCollar")) && ClientState()->HasImportantItem(TEXT("Mars_TrackingCollar"));
    });
}

void FMarsMVPFlow::QueueSeedVaultRevealReplication()
{
    constexpr TCHAR RevealLabel[] = TEXT("MC_R2_Hub_SeedVault_Reveal");
    const auto CamerasMatch = [this, Label = FString(RevealLabel)](bool bRevealing)
    {
        for (auto* Player : {Host, Peer})
        {
            auto* Controller = Cast<APlayerController>(Player->GetController());
            auto* Reveal = Find<AJTSFacilityPowerReveal>(*Label, Player->GetWorld());
            if (!Controller || !Reveal || Controller->GetViewTarget() != (bRevealing ? static_cast<AActor*>(Reveal) : Player)
                || Controller->IsMoveInputIgnored() != bRevealing || Controller->IsLookInputIgnored() != bRevealing) return false;
        }
        return true;
    };
    Act(TEXT("Bring both players underground for the Seed Vault completion"), [this]
    {
        Mars = Find<AJTSPlanetAnchor>(TEXT("Mars_PlanetAnchor"));
        VaultSign = Find<AJTSDoorNeonSign>(TEXT("MC_R2_Hub_SeedVault_Neon"));
        if (!Test.TestTrue(TEXT("Production Mars fixtures exist"), Mars && VaultSign && VaultSign->ClearedFlags.Num() == 4))
        {
            bFinished = true;
            return;
        }
        Expedition()->BeginNewExpeditionInSlot(4, TEXT("Seed Vault network automation"));
        Expedition()->SetFacilityFlag(TEXT("Mars_Power"));
        if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(Server))
        {
            Manager->SetCurrentPlanet(Mars);
            Manager->SetTravelState(EJTSSpaceTravelState::Surface);
            Manager->SetSurfaceGameplayReady(true);
        }
        Near(VaultSign, FVector(270, -215, -590), Host);
        Near(VaultSign, FVector(270, 215, -590), Guest);
        for (auto* Player : {Host, Guest})
        {
            Player->GetHealthComponent()->SetInvulnerable(true);
            Player->GetCharacterMovement()->DisableMovement();
        }
        for (auto* Player : {Host, Peer})
            CastChecked<APlayerController>(Player->GetController())->SetViewTarget(Player);
        for (int32 Index = 0; Index < 3; ++Index) Expedition()->SetFacilityFlag(VaultSign->ClearedFlags[Index]);
    });
    Wait(TEXT("The peer receives the first three flags while both cameras stay on their pawns"), [this, CamerasMatch]
    {
        return AJTSInteriorZone::FindAt(Client, Peer->GetActorLocation())
            && VaultNeonMatches(Replica(VaultSign)) && CamerasMatch(false);
    });
    Act(TEXT("Set the fourth regional restart flag on the server"), [this]
    {
        Expedition()->SetFacilityFlag(VaultSign->ClearedFlags[3]);
    });
    Wait(TEXT("Both local players receive the reveal with all four lamps green"), [this, CamerasMatch]
    {
        return ClientState()->FacilityFlagIds.Contains(TEXT("Mars_SeedVault_SignRevealPlayed"))
            && VaultNeonMatches(VaultSign) && VaultNeonMatches(Replica(VaultSign)) && CamerasMatch(true);
    });
    Wait(TEXT("Both controllers restore their pawn view and movement and look input"), [CamerasMatch]
    {
        return CamerasMatch(false);
    });
}

bool StartMarsMVPFlow(FAutomationTestBase& Test, EMarsMVPScenario Scenario)
{
    if (!GEditor || GEditor->PlayWorld)
    {
        Test.AddError(TEXT("Mars MVP requires an editor without an active PIE session"));
        return false;
    }

    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMarsMVPFlow>(Test, Scenario));
    return true;
}

}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsBaseMVPFlowTest, "JTS.Mars.BaseMVPFlow.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsBaseMVPReplicationTest, "JTS.Mars.BaseMVPFlow.Replication",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsSeedVaultRevealReplicationTest, "JTS.Mars.SeedVaultReveal.Multiplayer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsTuantuanRetreatTest, "JTS.Mars.BossEncounter.TuantuanRetreat",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FJTSMarsBaseMVPFlowTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::Full);
}

bool FJTSMarsBaseMVPReplicationTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::Replication);
}

bool FJTSMarsSeedVaultRevealReplicationTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::SeedVaultReveal);
}

bool FJTSMarsTuantuanRetreatTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::TuantuanRetreat);
}
#endif
