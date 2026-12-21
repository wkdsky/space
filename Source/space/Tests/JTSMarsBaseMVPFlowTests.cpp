#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Slate/SceneViewport.h"
#include "NiagaraComponent.h"
#include "GameFramework/HUD.h"
#include "NiagaraSystem.h"
#include "Algo/Count.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Tests/JTSMarsBreachTestUtils.h"
#include "space/Player/JTSCharacterMovementComponent.h"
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
#include "Engine/GameViewportClient.h"
#include "ImageUtils.h"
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
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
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
#include "space/Planets/Mars/JTSB3Heating.h"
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

enum class EMarsMVPScenario { Full, Replication, SeedVaultReveal, TuantuanRetreat, StasisP1, StasisP2, StasisDeath, StasisMelee, StasisFullLoop };

class FMarsMVPFlow : public IAutomationLatentCommand
{
public:
    explicit FMarsMVPFlow(FAutomationTestBase& InTest, EMarsMVPScenario Scenario)
        : Test(InTest), SavePrefix(TEXT("MarsMVP_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)),
          bFullLoop(Scenario == EMarsMVPScenario::StasisFullLoop)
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
        if (Scenario == EMarsMVPScenario::TuantuanRetreat || Scenario == EMarsMVPScenario::StasisP1
            || Scenario == EMarsMVPScenario::StasisP2 || Scenario == EMarsMVPScenario::StasisDeath
            || Scenario == EMarsMVPScenario::StasisMelee || bFullLoop)
        {
            bCaptureBR = FParse::Param(FCommandLine::Get(), bFullLoop ? TEXT("BRFullLoopAudit")
                : Scenario == EMarsMVPScenario::StasisMelee ? TEXT("BRMeleeAudit")
                : Scenario == EMarsMVPScenario::StasisDeath ? TEXT("BRDeathAudit")
                : Scenario == EMarsMVPScenario::StasisP2 ? TEXT("BRP2Audit")
                : Scenario == EMarsMVPScenario::StasisP1 ? TEXT("BRP1Audit") : TEXT("BRBossAudit"));
            bSkillAudit = (Scenario == EMarsMVPScenario::StasisP1 || Scenario == EMarsMVPScenario::StasisP2)
                && FParse::Param(FCommandLine::Get(), TEXT("BRSkillAudit"));
            bPresenceAudit = FParse::Param(FCommandLine::Get(), TEXT("BRPresenceAudit"))
                && (Scenario == EMarsMVPScenario::StasisP1 || Scenario == EMarsMVPScenario::StasisP2);
            bCaptureBR |= bPresenceAudit;
            bCaptureBR |= (bSkillAudit || FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit")))
                && (Scenario == EMarsMVPScenario::StasisP1 || Scenario == EMarsMVPScenario::StasisP2);
            QueueTuantuanRetreat(Scenario);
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
        FWorldDelegates::OnWorldTickEnd.Remove(CollarAudit);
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
            PlaySettings->EnableGameSound = FParse::Param(FCommandLine::Get(), TEXT("BRAudioAudit"));
            if (bCaptureBR)
            {
                const FIntPoint Size = FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit"))
                    ? FIntPoint(1920, 1080) : FParse::Param(FCommandLine::Get(), TEXT("BRV2Audit"))
                    || FParse::Param(FCommandLine::Get(), TEXT("BRMeleeAudit"))
                    ? FIntPoint(1792, 1008) : FIntPoint(1440, 810);
                PlaySettings->NewWindowWidth = Size.X;
                PlaySettings->NewWindowHeight = Size.Y;
                PlaySettings->SetClientWindowSize(Size);
            }
            FRequestPlaySessionParams Request;
            Request.EditorPlaySettings = PlaySettings.Get();
            Request.GlobalMapOverride = MarsMap;
            Request.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Request);
            return false;
        }
        if (bFinished || !Steps.IsValidIndex(StepIndex))
        {
            for (auto& SaveFrame : PendingFrames) Test.TestTrue(TEXT("Save BR skill frame"), SaveFrame());
            PendingFrames.Reset();
            FWorldDelegates::OnWorldTickEnd.Remove(CollarAudit);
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
    void QueueTuantuanRetreat(EMarsMVPScenario Scenario);
    void QueueStasisMelee();
    void QueueStasisP1();
    void QueueStasisP2();
    void QueueStasisCounter();
    void QueueStasisDeath();
    TArray<uint8> UncollectedSave;
    void QueueBRTransform();
    void BossCamera(FTransform Frame, FVector LocalEye, FVector LocalAim, float Fov);
    void CheckBRFloor();
    void CheckBRClips();
    void CaptureBoss(const TCHAR* File);
    void CaptureBossHUD(const TCHAR* File);
    void QueueTerminal(int32 Wing);
    void QueueB1Table();
    void CheckSupplies(const TCHAR* FoodLabel, const TCHAR* WaterLabel);

    void NearDock(AJTSCharacter* Player);

    FAutomationTestBase& Test;
    const FString SavePrefix;
    const bool bFullLoop;
    FDelegateHandle CollarAudit;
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
    AJTSPoolLadder* B3EntryLadder = nullptr;
    AJTSControlTerminal* Terminals[4]{};
    AJTSFacilityController* Sectors[3]{};
    AJTSWindrowTurner* Turners[6]{};
    AJTSPlanetEnemySettlement* Worms = nullptr;
    AJTSNestBossEncounter* Encounter = nullptr;
    AJTSPlanetBoss* ClientBoss = nullptr;
    FTransform BossHome;
    FTransform AttackFrame;
    FVector VaultInside = FVector::ZeroVector;
    FVector VaultOutside = FVector::ZeroVector;
    TArray<TFunction<bool()>> PendingFrames;
    bool bCaptureBR = false;
    bool bSkillAudit = false;
    bool bPresenceAudit = false;
    FVector CleansedPoint = FVector::ZeroVector;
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
        Bridge = Find<AJTSB3Bridge>(TEXT("MC_B3MVP_Bridge"));
        B3EntryLadder = Find<AJTSPoolLadder>(TEXT("MC_B3MVP_Ladder_EntryWest"));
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
            Pool, Bridge, B3EntryLadder, Worms, FuelCell, Encounter, Terminals[0], Terminals[1], Terminals[2], Terminals[3],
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
    Act(TEXT("Drop the physical communicator into the B3 recovery volume"), [this]
    {
        const FVector Water = Pool->GetActorTransform().TransformPosition(FVector(-1100, 2050, -155));
        if (!Test.TestTrue(TEXT("B3 recovery fixture in the connected entrance well"), Pool->IsSubmergedAt(Water)))
        { bFinished = true; return; }
        const int32 Slot = Inventory()->GetSelectedQuickbarSlot();
        Test.TestTrue(TEXT("The selected communicator can be dropped"), Inventory()->DropItemAtSlot(Slot));
        Test.TestEqual(TEXT("Dropping removes the device from inventory"), Inventory()->GetItemCount(EJTSItemId::PortableCommunicator), 0);
        Dropped = nullptr;
        for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
            if (It->GetItemInstance().InstanceId == Communicator) { Dropped = *It; break; }
        if (!Test.TestTrue(TEXT("Dropped pickup has the same ID"), Dropped.IsValid())) { bFinished = true; return; }
        Dropped->SetActorLocation(Water, false, nullptr, ETeleportType::TeleportPhysics);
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
    Act(TEXT("Verify another player cannot interact with an empty dock before instant owner return"), [this]
    {
        NearDock(Host);
        Use(Dock);
        Communicator = Inventory()->GetActiveItem().InstanceId;
        Near(EastDoor, FVector(180, -160, 98));
        NearDock(Guest);
        Test.TestFalse(TEXT("Another player cannot return into an empty dock without holding one"), Dock->CanExecuteInteraction_Implementation(Guest));
        Test.TestTrue(TEXT("An empty dock shows no prompt without a held communicator"), Dock->GetInteractionPrompt_Implementation(Guest).IsEmpty());
        Near(EastDoor, FVector(180, -160, 98));
        NearDock(Host);
        Test.TestEqual(TEXT("Returning requires no hold"), Dock->GetInteractionHoldDuration_Implementation(Host), 0.f);
        Use(Dock);
    });
    Wait(TEXT("Instant owner return restores the original ID and preserves permits"), [this]
    {
        if (!Dock->bAvailable) return false;
        Test.TestTrue(TEXT("Return preserves the physical ID and permit"), Dock->GetDockedItem().InstanceId == Communicator
            && Dock->GetDockedItem().CredentialIds.Contains(TEXT("MarsEcologyAccess"))
            && Inventory()->GetItemCount(EJTSItemId::PortableCommunicator) == 0);
        return true;
    }, 10);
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
        if (Wing != 2)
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
        Test.TestFalse(TEXT("B2 control room waits for the first powered button press"), Cold->bAuthorized || Cold->bOpen);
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
    Act(TEXT("Open the powered B2 control room before reading the terminal"), [this]
    {
        auto* Door = Find<AJTSAutomaticAccessDoor>(TEXT("MC_MVP_B2_ColdDoor"));
        Near(Door, Door->DetectionCenter + FVector(115, 0, 0));
        Use(Door);
        Test.TestTrue(TEXT("The button authorizes entry before restart"), Door->bAuthorized && Door->bOpen);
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
    Wait(TEXT("B2 control room remains accessible on both peers after restart"), [this]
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
    Act(TEXT("Inspect the authored Voronoi pool, fixed ladders and locked automatic bridge"), [this]
    {
        Test.TestTrue(TEXT("B3 uses eight 49-floe sectors and open water at Z5"),
            Pool->bVoronoi && Pool->GetCellCount() == 392
            && Pool->CellAt(Pool->GetActorLocation()) == INDEX_NONE);
        Test.TestTrue(TEXT("Automatic bridge begins stowed"), Bridge->bAutomatic && !Bridge->IsDeployed());
        const auto* Zone = Find<AJTSInteriorZone>(TEXT("MC_B3_Zone"));
        for (int32 Cell = 0; Cell < Pool->GetCellCount(); ++Cell)
        {
            const FVector Center = Pool->GetCellCenter(Cell);
            const auto* Collision = Pool->GetCellCollision(Cell);
            Test.TestTrue(*FString::Printf(TEXT("Voronoi floe collider %d is inside B3"), Cell),
                Zone && Zone->Contains(Center) && Pool->CellAt(Center) == Cell && Collision
                && Collision->GetComponentLocation().Equals(Center, 1.));
        }
        Test.TestTrue(TEXT("Powered central terminal advertises the heating prerequisite"),
            Terminals[2]->GetInteractionPrompt_Implementation(Host).ToString().Contains(TEXT("4")));
    });
    Act(TEXT("Break a floe and enter the connected western well as a 10 HP player"), [this]
    {
        HoleIndex = Pool->CellAt(Pool->GetTransform().TransformPosition(FVector(-1300, 1440, 0)));
        if (!Test.TestTrue(TEXT("An authored Voronoi floe can break"), Pool->DamageCell(HoleIndex, 100.f)))
        { bFinished = true; return; }
        Near(Pool, FVector(0, 2110, 185), Guest);
        auto* Health = Host->GetHealthComponent();
        Health->SetInvulnerable(false);
        Health->SetMaxHealth(10.f, true);
        const FVector Well = Pool->GetTransform().TransformPosition(FVector(-1100, 2050, -105));
        Place(Host, Well, B3EntryLadder->GetActorLocation());
        Host->GetCharacterMovement()->SetComponentTickEnabled(false);
    });
    Wait(TEXT("Server detects cold water and the client receives the broken floe's disabled collision"), [this]
    {
        const auto* Remote = Replica(Pool);
        const auto* Collision = Remote ? Remote->GetCellCollision(HoleIndex) : nullptr;
        return Pool->GetSubmergedPlayers().Contains(Host) && Collision && !Remote->HasAuthority()
            && Remote->GetCellState(HoleIndex) == EJTSIceCellState::Broken && !Collision->IsCollisionEnabled();
    }, 6);
    Act(TEXT("Start a three-second solo climb at the fixed well ladder"), [this]
    {
        Test.TestEqual(TEXT("Actual solo ladder hold"), B3EntryLadder->GetInteractionHoldDuration_Implementation(Host), 3.f);
        Hold(B3EntryLadder);
    });
    Wait(TEXT("The 10 HP player survives and leaves cold water"), [this]
    {
        auto* Health = Host->GetHealthComponent();
        if (Health->IsDead()) { Test.AddError(TEXT("B3 solo rescue player died before reaching the ladder")); bFinished = true; return true; }
        if (Pool->GetSubmergedPlayers().Contains(Host)) return false;
        Test.TestTrue(TEXT("Cold water does damage before the ladder rescue"), Health->GetHealth() > 0.f && Health->GetHealth() < 10.f);
        Health->SetMaxHealth(100.f, true);
        Health->SetInvulnerable(true);
        return true;
    }, 6);
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Act(TEXT("Hold the next physical five-gear heating valve on the server"), [this, Index]
        {
            auto* Valve = Bridge->HeatingValves[Index].Get();
            Near(Valve, FVector(0, 137, 90));
            Test.TestTrue(TEXT("Dry host can turn this valve"), Valve->CanExecuteInteraction_Implementation(Host));
            Valve->SetInteractionHeld_Implementation(Host, true);
            Test.TestFalse(TEXT("An occupied valve does not accept a second operator"), Valve->CanExecuteInteraction_Implementation(Guest));
        });
        Wait(TEXT("Five latched gears replicate before moving to the next valve"), [this, Index]
        {
            const auto* Valve = Bridge->HeatingValves[Index].Get();
            const auto* Remote = Replica(Valve);
            if (!Remote || Valve->GetGear() != AJTSB3HeatingValve::FinalGear || Remote->GetGear() != Valve->GetGear()) return false;
            Test.TestFalse(TEXT("Bridge stays stowed before central terminal activation"), Bridge->IsDeployed());
            return true;
        }, 12);
    }
    Act(TEXT("Restore normal avatar movement after the valve fixture"), [this]
    {
        Host->GetCharacterMovement()->SetComponentTickEnabled(true);
    });
    QueueTerminal(2);
    Wait(TEXT("Automatic bridge reaches its full travel on host and client"), [this]
    {
        const auto* Remote = Replica(Bridge);
        return Bridge->GetDeployRatio() >= 1. && Flag(TEXT("Mars_B3_Bridge_Down"))
            && Remote && Remote->GetDeployRatio() >= 1.;
    }, 12);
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
    Wait(TEXT("The BR boss wakes with the retreat route open and the P1 health bar visible"), [this]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        const auto* Phase = IsValid(Boss) ? Boss->FindComponentByClass<UJTSBossPhaseComponent>() : nullptr;
        return !Encounter->bLockArenaOnEnter && !Encounter->bArenaClosed && Phase && Phase->PhaseIndex == 0
            && Boss->Combat->IsEncounterActive() && Boss->ShouldShowHealthBar(Host) && Boss->Health->GetMaxHealth() == 1500.f;
    });
    QueueBRTransform();
    Act(TEXT("Defeat the awakened BR boss through the normal damage entry point"), [this]
    {
        Encounter->ActiveBoss->TakeDamage(100000.f, FDamageEvent(), Host->GetController(), Host);
        Test.TestTrue(TEXT("BR defeat opens the BM breach before pickup"), Flag(TEXT("Mars_BM_Breach_Open")));
        Test.TestTrue(TEXT("The sole collar remains attached"), IsMarsCollarOnNeck(Encounter->ActiveBoss));
    });
    Wait(TEXT("Defeating Tuantuan spawns the actual encounter-owned collar pickup"), [this]
    {
        for (TActorIterator<AJTSExpeditionKeyPickup> It(Server); It; ++It)
            if (It->IsOwnedBy(Encounter) && It->ImportantItemId == TEXT("Mars_TrackingCollar"))
            {
                Test.TestTrue(TEXT("BR collar handoff"), IsMarsCollarLanded(Encounter->ActiveBoss, *It));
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
        Near(Pool, FVector(0, 2110, 185), Guest);
        HoleIndex = Pool->CellAt(Pool->GetActorTransform().TransformPosition(FVector(-1190, 1350, 0)));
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
                Remote && Remote->GetCellCollision(HoleIndex) ? int32(Remote->GetCellCollision(HoleIndex)->GetCollisionEnabled()) : -1);
        }
        return Remote && !Remote->HasAuthority() && Remote->bVoronoi && Remote->GetCellCount() == 392
            && Remote->GetCellCollision(HoleIndex) && Remote->GetCellState(HoleIndex) == EJTSIceCellState::Broken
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
        Peer->SetCommunicatorFocusHeld(true);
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

void FMarsMVPFlow::QueueBRTransform()
{
    Act(TEXT("A lethal P1 burst starts the transformation instead of skipping it"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        Boss->TakeDamage(100000, FDamageEvent(), Host->GetController(), Host);
        Test.TestEqual(TEXT("BR burst gate"), Boss->Combat->GetAction(), EJTSBossAction::Phase2Transform);
    });
    Wait(TEXT("Finish the BR transformation before applying the killing blow"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        return Boss->FindComponentByClass<UJTSBossPhaseComponent>()->PhaseIndex == 1
            && Boss->Combat->GetAction() != EJTSBossAction::Phase2Transform;
    });
}

void FMarsMVPFlow::QueueTuantuanRetreat(EMarsMVPScenario Scenario)
{
    const auto HealthBarIs = [this](AJTSCharacter* Player, bool bVisible)
    {
        TArray<UUserWidget*> Widgets;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(Player, Widgets, UJTSBossHealthWidget::StaticClass(), true);
        return Widgets.ContainsByPredicate([&](const UUserWidget* Widget)
        {
            return Widget->GetOwningPlayer() == Player->GetController()
                && CastChecked<UJTSBossHealthWidget>(Widget)->IsForBoss(Player == Host ? Encounter->ActiveBoss.Get() : ClientBoss)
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
        int32 PillarCount = 0;
        for (TActorIterator<AStaticMeshActor> It(Server); It; ++It)
        {
            if (!It->ActorHasTag(TEXT("BR_ReinforcedPillar"))) continue;
            const auto* Mesh = It->GetStaticMeshComponent();
            if (!Encounter->TriggerRoom->Contains(It->GetActorLocation()) || !Mesh->IsQueryCollisionEnabled()
                || Mesh->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block) return false;
            ++PillarCount;
        }
        return PillarCount == 3;
    });
    Act(TEXT("Unlock the actual vault with both players outside"), [this]
    {
        Expedition()->BeginNewExpeditionInSlot(4, TEXT("Tuantuan retreat automation"));
        State()->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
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
        for (auto* P : {Host, Guest})
        {
            P->GetHealthComponent()->SetInvulnerable(!bFullLoop);
            if (bFullLoop) P->GetHealthComponent()->SetMaxHealth(100.f, true);
        }
        const auto& Frame = Vault->GetActorTransform();
        VaultInside = Frame.TransformPositionNoScale(FVector(-240, 0, 105));
        VaultOutside = Frame.TransformPositionNoScale(FVector(240, 0, 105));
        if (!Encounter->TriggerRoom->Contains(VaultInside)) Swap(VaultInside, VaultOutside);
        Test.TestTrue(TEXT("The two test positions straddle the authored room boundary"),
            Encounter->TriggerRoom->Contains(VaultInside) && !Encounter->TriggerRoom->Contains(VaultOutside));
        Place(Host, VaultOutside + Vault->GetActorRightVector() * 110, VaultInside);
        Place(Guest, VaultOutside, VaultInside);
    });
    const auto Asleep = [](AJTSPlanetBoss* Boss)
    {
        if (!IsValid(Boss) || !Boss->Combat->IsDormant() || Boss->Combat->IsEncounterActive()
            || !Boss->Mesh->IsVisible() || Boss->IsHidden() || Boss->Health->GetHealth() != 1500.f
            || Boss->Health->GetMaxHealth() != 1500.f) return false;
        const auto* Collar = Boss->FindComponentByClass<UJTSBossStasisPresentationComponent>();
        auto* Animation = Boss->Mesh->GetSingleNodeInstance();
        const auto* Phase = Boss->FindComponentByClass<UJTSBossPhaseComponent>();
        return Phase && Phase->PhaseIndex == 0 && Boss->Mesh->GetSkeletalMeshAsset()
            && Boss->Mesh->GetSkeletalMeshAsset()->GetFName() == TEXT("SK_BR_StasisIsopod")
            && Collar && Collar->IsVisible() && Collar->GetAttachParent() == Boss->Mesh
            && Collar->GetAttachSocketName() == TEXT("Socket_NeckCollar") && Collar->GetStaticMesh()
            && Collar->GetStaticMesh()->GetFName() == TEXT("SM_BR_TrackingCollar")
            && Animation && Animation->GetCurrentAsset() && Animation->GetCurrentAsset()->GetFName() == TEXT("A_BR_IdleDormant")
            && Animation->IsLooping() && Animation->IsPlaying();
    };
    Wait(TEXT("Both peers see the same sleeping boss before either player enters BR"), [this, HealthBarIs, Asleep]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        if (!Asleep(Boss) || !Vault->bOpen) return false;
        for (TActorIterator<AJTSPlanetBoss> It(Client); It; ++It)
            if (It->GetClass() == Boss->GetClass()) { ClientBoss = *It; break; }
        if (!Asleep(ClientBoss) || ClientBoss->Combat->GetArenaZone() != Replica(Encounter->TriggerRoom.Get())) return false;
        BossHome = Boss->GetActorTransform();
        return Encounter->TriggerRoom->GetActorTransform().InverseTransformPosition(BossHome.GetLocation()).Size2D() < 2
            && HealthBarIs(Host, false) && HealthBarIs(Peer, false);
    });
    if (Scenario == EMarsMVPScenario::StasisMelee)
    {
        QueueStasisMelee();
        return;
    }
    if (Scenario == EMarsMVPScenario::StasisDeath)
    {
        QueueStasisDeath();
        Wait(TEXT("Both boss widgets stay collapsed"), [this, HealthBarIs]
        {
            return HealthBarIs(Host, false) && HealthBarIs(Peer, false);
        });
        return;
    }
    if (Scenario == EMarsMVPScenario::StasisP2)
    {
        QueueStasisP2();
        return;
    }
    if (Scenario == EMarsMVPScenario::StasisP1)
    {
        if (FParse::Param(FCommandLine::Get(), TEXT("BRPoseAudit")))
            Act(TEXT("Sample every authored clip against the deck and roof"), [this] { CheckBRClips(); });
        Act(TEXT("Frame both resting chains"), [this]
        {
            if (bPresenceAudit)
            {
                Place(Guest, BossHome.TransformPosition(FVector(540, 217, 103)), BossHome.GetLocation());
                BossCamera(BossHome, FVector(1370, -845, 268), FVector(-14, -40, 183), 62);
            }
            else BossCamera(BossHome, FVector(984, -350, 384), FVector(-40, 0, 99), 52);
            Mark = Server->GetTimeSeconds();
        });
        Wait(TEXT("Both peers carry two grounded 27-link chains"), [this]
        {
            if (Server->GetTimeSeconds() - Mark < (bCaptureBR ? 2.5 : .3)) return false;
            for (auto* Boss : {Encounter->ActiveBoss.Get(), ClientBoss})
                for (const TCHAR* Side : {TEXT("L"), TEXT("R")})
                {
                    const FName Tip(*FString::Printf(TEXT("Socket_ChainTip_%s"), Side));
                    FVector Point = Boss->Mesh->GetSocketLocation(Tip);
                    const double Height = (Point - Boss->GetActorLocation()) | Boss->GetActorUpVector();
                    Test.TestTrue(TEXT("Resting tip at floor"), Height >= 0 && Height < 25.5);
                    double Length = 0;
                    for (int32 I = 27; I > 0; --I)
                    {
                        const FName Link(*FString::Printf(TEXT("Link%02d_%s"), I, Side));
                        const FVector Next = Boss->Mesh->GetSocketLocation(Link);
                        Length += FVector::Dist(Point, Next);
                        Point = Next;
                    }
                    Test.TestTrue(TEXT("Chain length 8.1 to 8.7 m"), Length >= 810 && Length <= 870);
                }
            CheckBRFloor();
            CaptureBoss(TEXT("v2_p1_chain_length_idle.png"));
            CaptureBoss(TEXT("v3_scale_1p5x_presence.png"));
            return true;
        });
        QueueStasisP1();
        return;
    }
    Act(TEXT("An attack from outside fails, then the host moves into the front of the room"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        Test.TestEqual(TEXT("No doorway sniping"), Boss->TakeDamage(50, FDamageEvent(), Guest->GetController(), Guest), 0.f);
        const FVector Aim = BossHome.TransformPosition(FVector(35, 0, 143));
        Place(Host, BossHome.TransformPosition(FVector(960, -850, 103)), Aim);
        if (bCaptureBR)
        {
            const FVector Eye = BossHome.TransformPosition(FVector(854, -733, 363));
            auto* Camera = Server->SpawnActor<ACameraActor>(Eye, FRotationMatrix::MakeFromXZ(Aim - Eye, Boss->GetActorUpVector()).Rotator());
            Camera->GetCameraComponent()->SetFieldOfView(60);
            CastChecked<APlayerController>(Host->GetController())->SetViewTarget(Camera);
        }
        Mark = Server->GetTimeSeconds();
    });
    Wait(TEXT("The dormant loop stays visible without a bar inside the room"), [this, Asleep, HealthBarIs]
    {
        if (Server->GetTimeSeconds() < Mark + (bCaptureBR ? 5. : 1.) || !Asleep(Encounter->ActiveBoss)
            || !Encounter->TriggerRoom->Contains(Host->GetActorLocation()) || !HealthBarIs(Host, false)) return false;
        if (bFullLoop && (!Asleep(ClientBoss) || !HealthBarIs(Peer, false))) return false;
        CaptureBossHUD(bFullLoop ? TEXT("final_01_dormant.png") : TEXT("step2_dormant_idle.png"));
        return true;
    }, 35);
    Act(TEXT("The remote player enters the activation volume"), [this]
    {
        Near(Encounter->ActivationVolume.Get(), FVector(-275, 300, -90), Guest);
    });
    Wait(TEXT("Both HUDs light up during the synchronized emergence"), [this, HealthBarIs]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        if (Boss->Combat->GetAction() != EJTSBossAction::Emerge || ClientBoss->Combat->GetAction() != EJTSBossAction::Emerge
            || !HealthBarIs(Host, true) || !HealthBarIs(Peer, true) || Boss->Combat->GetActionElapsed() < 1.15f) return false;
        for (auto* B : {Boss, ClientBoss})
        {
            auto* Animation = B->Mesh->GetSingleNodeInstance();
            if (!Animation || !Animation->GetCurrentAsset() || Animation->GetCurrentAsset()->GetFName() != TEXT("A_BR_Emerge")
                || Animation->IsLooping()) return false;
        }
        CaptureBossHUD(bFullLoop ? TEXT("final_02_wake.png") : TEXT("step2_encounter_wake_hud.png"));
        return !Encounter->bArenaClosed && Boss->Combat->IsInsideMovementBounds(BossHome.GetLocation());
    });
    Wait(TEXT("Emergence finishes in phase one"), [this]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        return Boss->Combat->IsEncounterActive() && Boss->Combat->GetAction() != EJTSBossAction::Emerge
            && Boss->FindComponentByClass<UJTSBossPhaseComponent>()->PhaseIndex == 0;
    });
    if (bFullLoop)
    {
        QueueStasisP1();
        QueueStasisCounter();
        QueueStasisDeath();
        Wait(TEXT("Both boss widgets stay collapsed after collection"), [this, HealthBarIs]
        {
            return HealthBarIs(Host, false) && HealthBarIs(Peer, false);
        });
        return;
    }
    Act(TEXT("Approach the exit from inside to trigger the automatic door"), [this]
    {
        Place(Host, VaultInside, VaultOutside);
        Mark = Server->GetTimeSeconds();
    });
    Wait(TEXT("The vault opens for retreat during combat"), [this]
    {
        return Vault->bOpen && Server->GetTimeSeconds() > Mark + Vault->SlideSeconds + .5;
    });
    Act(TEXT("Damage the boss and retreat through the open vault while the guest stays"), [this]
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(TuantuanRetreatPassage), false, Host);
        Query.AddIgnoredActor(Guest);
        FHitResult Hit;
        Test.TestFalse(TEXT("A player capsule can move out through the door during combat"),
            Server->SweepSingleByChannel(Hit, VaultInside, VaultOutside, Vault->GetActorQuat(), ECC_Pawn, Host->GetCapsuleComponent()->GetCollisionShape(), Query));
        Encounter->ActiveBoss->TakeDamage(40.f, FDamageEvent(), Host->GetController(), Host);
        Place(Host, VaultOutside, VaultInside);
    });
    Wait(TEXT("Only the guest retains the bar and the boss pursues them"), [this, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        return Boss->Combat->IsEncounterActive() && Boss->Health->GetHealth() < 1500
            && ClientBoss->Health->GetHealth() == Boss->Health->GetHealth()
            && FVector::DistSquared(Boss->GetActorLocation(), BossHome.GetLocation()) > 2500
            && HealthBarIs(Host, false) && HealthBarIs(Peer, true);
    });
    Act(TEXT("Retreat the last living player through the open doorway"), [this]
    {
        Place(Guest, VaultOutside - Vault->GetActorRightVector() * 110, VaultInside);
    });
    Wait(TEXT("Both peers see the original boss asleep at home with full health and no bar"), [this, Asleep, HealthBarIs]
    {
        const auto* Boss = Encounter->ActiveBoss.Get();
        return Asleep(Encounter->ActiveBoss) && Asleep(ClientBoss) && !Encounter->bArenaClosed
            && Boss->GetActorTransform().Equals(BossHome, .2)
            && ClientBoss->GetActorLocation().Equals(BossHome.GetLocation(), 1.) // Whole-centimetre network positions.
            && ClientBoss->GetActorQuat().AngularDistance(BossHome.GetRotation()) < FMath::DegreesToRadians(2.)
            && HealthBarIs(Host, false) && HealthBarIs(Peer, false);
    });
    Act(TEXT("Shoot the dormant shell, waist and brood pouches from inside BR"), [this]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        Place(Host, VaultInside, BossHome.GetLocation());
        const auto Shoot = [&](FName Bone, float Expected)
        {
            TInlineComponentArray<UBoxComponent*> Boxes(Boss);
            for (auto* Box : Boxes)
            {
                if (Box->GetAttachSocketName() != Bone) continue;
                FHitResult Hit;
                const FVector End = Box->GetComponentLocation();
                const FVector Start = End + Boss->GetActorRightVector() * 350;
                if (!Test.TestTrue(TEXT("Moving zone blocks the visibility trace"),
                    Server->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility) && Hit.GetComponent() == Box)) return;
                const float Before = Boss->Health->GetHealth();
                UGameplayStatics::ApplyPointDamage(Boss, 20.f, (End - Start).GetSafeNormal(), Hit, Host->GetController(), Host, nullptr);
                Test.TestEqual(*Bone.ToString(), Before - Boss->Health->GetHealth(), Expected);
                return;
            }
            Test.AddError(TEXT("Missing BR hit zone ") + Bone.ToString());
        };
        Shoot(TEXT("Fore"), 16.f);
        Test.TestTrue(TEXT("The opening hit wakes immediately"), Boss->Combat->GetAction() == EJTSBossAction::Emerge);
        Shoot(TEXT("Ring"), 25.f);
        Shoot(TEXT("Brood05"), 26.f);
    });
    Wait(TEXT("First strike and all three multipliers replicate, only the host sees the bar"), [this, HealthBarIs]
    {
        return ClientBoss->Combat->IsEncounterActive() && ClientBoss->Health->GetHealth() == 1433.f
            && HealthBarIs(Host, true) && HealthBarIs(Peer, false);
    });
    QueueBRTransform();
    Act(TEXT("Defeat the reawakened boss through the normal damage path"), [this]
    {
        Encounter->ActiveBoss->TakeDamage(100000, FDamageEvent(), Host->GetController(), Host);
        Test.TestTrue(TEXT("BR death immediately opens the BM breach"), Flag(TEXT("Mars_BM_Breach_Open")));
        Test.TestTrue(TEXT("Defeat leaves the tracking collar on the neck"), IsMarsCollarOnNeck(Encounter->ActiveBoss));
    });
    Wait(TEXT("Both bars disappear on death and the actual tracking collar can be picked up"), [this, HealthBarIs]
    {
        if (!HealthBarIs(Host, false) || !HealthBarIs(Peer, false)) return false;
        for (TActorIterator<AJTSExpeditionKeyPickup> It(Server); It; ++It)
            if (It->IsOwnedBy(Encounter) && It->ImportantItemId == TEXT("Mars_TrackingCollar"))
            {
                Test.TestTrue(TEXT("Restarted BR collar handoff"), IsMarsCollarLanded(Encounter->ActiveBoss, *It));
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


void FMarsMVPFlow::BossCamera(FTransform Frame, FVector LocalEye, FVector LocalAim, float Fov)
{
    if (!bCaptureBR) return;
    if (bSkillAudit)
    {
        auto* PC = CastChecked<APlayerController>(Host->GetController());
        if (PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
        PC->HiddenActors.AddUnique(Host);
        PC->HiddenActors.AddUnique(Guest);
    }
    if (bPresenceAudit || bSkillAudit || FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit")))
    {
        auto* Viewport = Server->GetGameViewport()->GetGameViewport();
        if (Viewport && Viewport->GetSizeXY() != FIntPoint(2560, 1440))
            Viewport->SetFixedViewportSize(2560, 1440);
    }
    const FVector Eye = Frame.TransformPosition(LocalEye);
    const auto Rotation = FRotationMatrix::MakeFromXZ(Frame.TransformPosition(LocalAim) - Eye, Frame.GetUnitAxis(EAxis::Z));
    auto* View = Server->SpawnActor<ACameraActor>(Eye, Rotation.Rotator());
    View->GetCameraComponent()->SetFieldOfView(Fov);
    CastChecked<APlayerController>(Host->GetController())->SetViewTarget(View);
}

void FMarsMVPFlow::CaptureBossHUD(const TCHAR* File)
{
    if (!bCaptureBR) return;
    const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BRBossAudit") / File);
    const FString Command = FString::Printf(TEXT("JTS.Mars.Step4.AuditScreenshotWithHUD %s"), *Path);
    GEngine->Exec(Server, *Command);
    Test.TestTrue(TEXT("PIE viewport with HUD was saved"), FPaths::FileExists(Path));
}

void FMarsMVPFlow::CheckBRClips()
{
    // Evaluate a separate instance so the networked pose, collision and action clock stay intact.
    auto* Boss = Encounter->ActiveBoss.Get();
    auto* View = Boss->FindComponentByClass<UJTSBossStasisPresentationComponent>();
    FJTSPlanetSurfaceHit Deck;
    if (!Test.TestTrue(TEXT("Physical deck available"), View && AJTSInteriorZone::ProjectFloor(Mars, Boss->GetActorLocation(), Deck))) return;
    // Each outward path opposite one pillar bisects the gap between the other two.
    const auto* Arena = Boss->Combat->GetArenaZone();
    const FVector Center = Boss->GetActorLocation(), Up = Boss->GetActorUpVector();
    const float Inset = Boss->Combat->GetArenaInset();
    const float Radius = Boss->Steering->BodyRadius;
    const FVector Body = Center + Up * (Radius + Boss->Steering->BodyGroundClearance);
    const auto& Charge = Boss->Combat->Attacks.FindChecked(EJTSBossAction::Charge);
    const float Size = Boss->Mesh->GetComponentScale().X;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(BRAisles), false, Boss);
    Query.AddIgnoredActor(Mars->GetGameplaySurfaceActor());
    int32 Aisles = 0;
    for (TActorIterator<AStaticMeshActor> It(Server); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("BR_ReinforcedPillar"))) continue;
        const FVector Dir = FVector::VectorPlaneProject(Center - It->GetActorLocation(), Up).GetSafeNormal();
        const FVector Travel = Arena->ClampToBounds(Center + Dir * (2 * Arena->CircularRadius), Inset + 2) - Center;
        const FVector Nose = Center + (Dir * 210 + Up * 155) * Size;
        const auto Clear = [&](FVector Start, float R)
        {
            return !Server->SweepTestByObjectType(Start, Start + Travel, FQuat::Identity,
                FCollisionObjectQueryParams(ECC_WorldStatic), FCollisionShape::MakeSphere(R), Query);
        };
        Test.TestTrue(TEXT("Body and leading cap pass between pillars"), Clear(Body, Radius) && Clear(Nose, Charge.Radius));
        Test.TestTrue(TEXT("Inset protects the head at the rim"), Inset >= 210 * Size + Charge.Radius
            && Boss->Combat->IsInsideMovementBounds(Center + Travel) && !Boss->Combat->IsInsideMovementBounds(Center + Travel + Dir * 5));
        ++Aisles;
    }
    Test.TestEqual(TEXT("All three aisles"), Aisles, 3);
    auto* Mesh = NewObject<USkeletalMeshComponent>(Boss);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetVisibility(false);
    Mesh->SetSkeletalMeshAsset(Boss->Mesh->GetSkeletalMeshAsset());
    Mesh->SetWorldTransform(Boss->Mesh->GetComponentTransform());
    Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    Mesh->RegisterComponent();
    Mesh->HideBoneByName(Mesh->GetSocketBoneName(View->CollarSocket), PBO_None);
    TArray<UAnimSequence*> Clips;
    for (const auto& Pair : Boss->Animations) Clips.AddUnique(Pair.Value.Get());
    Clips.AddUnique(View->LeftClawSwipe.Get());
    Test.TestEqual(TEXT("20 actions plus the mirrored claw"), Clips.Num(), 21);
    const double Scale = Mesh->GetComponentScale().Z;
    const double Base = (Mesh->GetComponentLocation() - Deck.ImpactPoint) | Boss->GetActorUpVector();
    const auto& LOD = Mesh->GetSkeletalMeshRenderData()->LODRenderData[0];
    const auto& Skin = *Mesh->GetSkinWeightBuffer(0);
    TArray<FMatrix44f> Matrices;
    TArray<FVector3f> Vertices;
    for (auto* Clip : Clips)
    {
        if (!Test.TestNotNull(TEXT("Bound clip"), Clip)) continue;
        Mesh->PlayAnimation(Clip, false);
        const int32 LastSample = FMath::RoundToInt(Clip->GetPlayLength() * 60);
        float Low = MAX_flt, High = -MAX_flt;
        int32 Bottom = 0, Top = 0;
        double MaxDrift = 0;
        TArray<FVector> Rest;
        for (int32 I = 0; I <= LastSample; ++I)
        {
            Mesh->SetPosition(I / 60.f, false);
            Mesh->TickAnimation(0, false);
            Mesh->RefreshBoneTransforms();
            Mesh->GetCurrentRefToLocalMatrices(Matrices, 0);
            USkinnedMeshComponent::ComputeSkinnedPositions(Mesh, Vertices, Matrices, LOD, Skin);
            for (const auto& P : Vertices)
            {
                if (P.Z < Low) { Low = P.Z; Bottom = I; }
                if (P.Z > High) { High = P.Z; Top = I; }
            }
            if (Clip == Boss->Animations.FindRef(EJTSBossAction::Stagger) && I >= 48 && I <= 234)
            {
                int32 Index = 0;
                for (FName Joint : {View->HeadBone, View->ChainTips[0], View->ChainTips[1]})
                {
                    const FVector Location = Mesh->GetSocketLocation(Joint);
                    if (I == 48) Rest.Add(Location);
                    MaxDrift = FMath::Max(MaxDrift, FVector::Dist(Rest[Index++], Location));
                }
            }
        }
        Test.AddInfo(FString::Printf(TEXT("BR skin %s %d poses %d verts Z %.3f..%.3f cm at %d,%d drift %.4f"),
            *Clip->GetName(), LastSample + 1, Vertices.Num(), Base + Low * Scale, Base + High * Scale, Bottom, Top, MaxDrift));
        Test.TestTrue(*Clip->GetName(), Vertices.Num() > 0 && Base + Low * Scale >= 0 && Base + High * Scale < 1050);
        Test.TestTrue(TEXT("Slumped head and tips remain planted"), MaxDrift < .1);
    }
    Mesh->DestroyComponent();
}

void FMarsMVPFlow::CheckBRFloor()
{
    for (auto* Boss : {Encounter->ActiveBoss.Get(), ClientBoss})
    {
        auto* Mesh = Boss->Mesh.Get();
        const auto* RenderData = Mesh->GetSkeletalMeshRenderData();
        const auto* Skin = Mesh->GetSkinWeightBuffer(0);
        FJTSPlanetSurfaceHit Floor;
        if (!Test.TestTrue(TEXT("BR floor and render data available"), RenderData && Skin && !RenderData->LODRenderData.IsEmpty()
            && AJTSInteriorZone::ProjectFloor(Boss->Combat->GetPlanet(), Boss->GetActorLocation(), Floor))) continue;
        TArray<FMatrix44f> Matrices;
        TArray<FVector3f> Vertices;
        Mesh->GetCurrentRefToLocalMatrices(Matrices, 0);
        USkinnedMeshComponent::ComputeSkinnedPositions(Mesh, Vertices, Matrices, RenderData->LODRenderData[0], *Skin);
        double Lowest = TNumericLimits<double>::Max(), Highest = -Lowest;
        for (const FVector3f& V : Vertices)
        {
            const double Height = (Mesh->GetComponentTransform().TransformPosition(FVector(V)) - Floor.ImpactPoint) | Boss->GetActorUpVector();
            Lowest = FMath::Min(Lowest, Height);
            Highest = FMath::Max(Highest, Height);
        }
        Test.TestTrue(TEXT("Whole skinned mesh clears BR roof"), Highest < 1050);
        Test.AddInfo(FString::Printf(TEXT("BR %s %d skinned vertices, minimum clearance %.3f cm"),
            Boss->HasAuthority() ? TEXT("server") : TEXT("client"), Vertices.Num(), Lowest));
        Test.TestTrue(TEXT("Whole skinned mesh clears BR floor"), !Vertices.IsEmpty() && Lowest >= 0.);
    }
}

void FMarsMVPFlow::CaptureBoss(const TCHAR* File)
{
    if (!bCaptureBR) return;
    if (FString(File).StartsWith(TEXT("v3_")) != bPresenceAudit) return;
    if (bSkillAudit && !FPaths::GetCleanFilename(File).StartsWith(TEXT("v2_p3_"))) return;
    if (FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit")) && !FString(File).StartsWith(TEXT("v2_p2_"))) return;
    auto* Viewport = Server->GetGameViewport()->Viewport;
    const FIntPoint Size = Viewport->GetSizeXY();
    Viewport->Draw(false);
    TArray<FColor> Pixels;
    if (!Test.TestTrue(TEXT("Read the rendered PIE viewport"), GetViewportScreenShot(Viewport, Pixels)
        && Pixels.Num() == Size.X * Size.Y && !Pixels.IsEmpty())) return;
    for (auto& Pixel : Pixels) Pixel.A = 255;
    const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("BRBossAudit") / File);
    // PNG encoding can stall the listen server across a short damage or jump window.
    if (bPresenceAudit || bSkillAudit)
    {
        Test.TestEqual(TEXT("Native skill capture"), Size, FIntPoint(2560, 1440));
        PendingFrames.Add([Path, Size, Buffer = MoveTemp(Pixels)]() mutable
        {
            IFileManager::Get().MakeDirectory(*FPaths::GetPath(Path), true);
            return FImageUtils::SaveImageByExtension(*Path, FImageView(Buffer.GetData(), Size.X, Size.Y));
        });
        return;
    }
    Test.TestTrue(TEXT("Save the PIE frame"), FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)));
}

// Continue directly from the P1 pillar impact. Only the players move into position,
// leaving the same boss, its action clock and its attack selection running throughout.
void FMarsMVPFlow::QueueStasisCounter()
{
    using A = EJTSBossAction;
    using R = UJTSBossStasisCombatComponent;
    const auto Both = [this](A Action)
    {
        return Encounter->ActiveBoss->Combat->GetAction() == Action && ClientBoss->Combat->GetAction() == Action;
    };
    Wait(TEXT("Both peers retain the P1 hit history and the sealed BM wall"), [this, Both]
    {
        auto* B = Encounter->ActiveBoss.Get();
        auto* Wall = Encounter->DefeatFacility.Get();
        if (!Both(A::Stagger) || !Wall || !Replica(Wall) || ClientBoss->Health->GetHealth() != B->Health->GetHealth()) return false;
        Test.TestEqual(TEXT("1500 minus shell, pouch and overload hits"), B->Health->GetHealth(), 1368.f);
        Test.TestTrue(TEXT("Breach closed before defeat"), !Flag(TEXT("Mars_BM_Breach_Open"))
            && Wall->Mesh->IsCollisionEnabled() && Replica(Wall)->Mesh->IsCollisionEnabled());
        AttackFrame = B->GetActorTransform();
        Place(Host, AttackFrame.TransformPosition(FVector(-790, -95, 103)), AttackFrame.GetLocation());
        Place(Guest, AttackFrame.TransformPosition(FVector(-815, 305, 103)), AttackFrame.GetLocation());
        BossCamera(AttackFrame, FVector(-245, -1090, 607), FVector(-15, 0, 213), 58);
        B->TakeDamage(375, FDamageEvent(), Guest->GetController(), Guest);
        Test.TestEqual(TEXT("Still in P1 above half health"), B->Health->GetHealth(), 768.f);
        Test.TestEqual(TEXT("No premature transition"), B->Combat->GetAction(), A::Stagger);
        return true;
    });
    Wait(TEXT("The hit reaching exactly 50 percent immediately starts pressure release"), [this, Both]
    {
        if (!Both(A::Stagger) || ClientBoss->Health->GetHealth() != 768.f) return false;
        auto* B = Encounter->ActiveBoss.Get();
        B->TakeDamage(11.25f, FDamageEvent(), Host->GetController(), Host);
        Test.TestEqual(TEXT("Half health"), B->Health->GetHealth(), 750.f);
        Test.TestEqual(TEXT("Same-frame phase change"), B->Combat->GetAction(), A::Phase2Transform);
        Mark = B->Combat->GetActionStart();
        return true;
    });
    Wait(TEXT("Both peers play the 3.5 s molt at 750/1500"), [this, Both]
    {
        if (!Both(A::Phase2Transform) || ClientBoss->Health->GetHealth() != 750.f
            || Encounter->ActiveBoss->Combat->GetActionElapsed() < 2.14f) return false;
        for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            auto* Mat = Cast<UMaterialInstanceDynamic>(B->Mesh->GetMaterial(0));
            auto* Anim = B->Mesh->GetSingleNodeInstance();
            if (!Mat || Mat->K2_GetScalarParameterValue(TEXT("Phase2")) != 1.f || !Anim
                || Anim->GetCurrentAsset() != B->Animations.FindRef(A::Phase2Transform).Get()) return false;
            Test.TestEqual(TEXT("Molt duration"), B->Combat->GetActionDuration(), 3.5f);
        }
        // Return after being thrown clear so the next attack tests the vortex.
        Place(Host, AttackFrame.TransformPosition(FVector(-850, -95, 103)), AttackFrame.GetLocation());
        Place(Guest, AttackFrame.TransformPosition(FVector(-895, 305, 103)), AttackFrame.GetLocation());
        CaptureBossHUD(TEXT("final_04_transform.png"));
        return true;
    });
    Wait(TEXT("Full transform finishes before P2 pursuit"), [this]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (B->Combat->GetAction() == A::Phase2Transform) return false;
        const double Duration = Server->GetTimeSeconds() - Mark;
        Test.TestTrue(TEXT("No skipped or prolonged transformation"), Duration >= 3.5 && Duration < 4.);
        Test.AddInfo(FString::Printf(TEXT("First post-transform sample at %.3f s"), Duration));
        BossCamera(AttackFrame, FVector(-680, 1170, 800), FVector(-420, 0, 85), 74);
        return true;
    });
    Wait(TEXT("Measure player health during the synchronized vortex windup"), [this, Both]
    {
        if (!Both(A::ChainVortex) || Encounter->ActiveBoss->Combat->GetActionElapsed() < .7f) return false;
        B1Health = Host->GetHealthComponent()->GetHealth();
        return true;
    });
    Wait(TEXT("Both peers see a planted double sweep damage a player"), [this, Both]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Both(A::ChainVortex) || B->Combat->GetActionElapsed() < 2.85f) return false;
        Test.TestTrue(TEXT("P2 holds position and hits"), B->FindComponentByClass<R>()->IsPhaseTwo()
            && ClientBoss->FindComponentByClass<R>()->IsPhaseTwo() && Host->GetHealthComponent()->GetHealth() < B1Health
            && FVector::Dist(AttackFrame.GetLocation(), B->GetActorLocation()) < 2);
        CaptureBoss(TEXT("final_05_vortex.png"));
        return true;
    });
    Wait(TEXT("Move beyond the jaws at the end of the vortex"), [this, Both]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Both(A::ChainVortex) || B->Combat->GetActionElapsed() < 3.85f) return false;
        const auto Frame = B->GetActorTransform();
        Place(Host, Frame.TransformPosition(FVector(800, 0, 103)), Frame.GetLocation());
        Place(Guest, Frame.TransformPosition(FVector(855, 340, 103)), Frame.GetLocation());
        return true;
    });
    Wait(TEXT("Cross combo pins the chains"), [this, Both]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Both(A::CrossCombo) || !B->Combat->IsVulnerable()) return false;
        const auto Frame = B->GetActorTransform();
        Place(Host, Frame.TransformPosition(FVector(835, -210, 103)), Frame.GetLocation());
        Place(Guest, Frame.TransformPosition(FVector(920, 390, 103)), Frame.GetLocation());
        return true;
    });
    Wait(TEXT("Five crystal trajectories replicate to the peer"), [this, Both]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Both(A::CrystalRain) || B->FindComponentByClass<R>()->GetCrystals().Num() != 5
            || ClientBoss->FindComponentByClass<R>()->GetCrystals().Num() != 5) return false;
        const auto Frame = B->GetActorTransform();
        Place(Host, Frame.TransformPosition(FVector(1160, 0, 103)), Frame.GetLocation());
        Place(Guest, Frame.TransformPosition(FVector(1310, 255, 103)), Frame.GetLocation());
        return true;
    });
    Wait(TEXT("Break the tether by hitting the waist through the two-player threshold"), [this, Both]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Both(A::AnchorSlingshot) || B->Combat->GetActionElapsed() < .4f) return false;
        Test.TestTrue(TEXT("Shared anchor"), !B->Combat->GetSecondAim().IsZero()
            && B->Combat->GetSecondAim().Equals(ClientBoss->Combat->GetSecondAim(), 1.));
        TInlineComponentArray<UBoxComponent*> Bodies(B);
        for (auto* Body : Bodies)
        {
            if (Body->GetAttachSocketName() != TEXT("Ring")) continue;
            const FVector End = Body->GetComponentLocation();
            const FVector Side = B->GetActorRightVector();
            FHitResult Hit;
            if (!Server->LineTraceSingleByChannel(Hit, End + Side * 350, End, ECC_Visibility) || Hit.GetComponent() != Body) continue;
            UGameplayStatics::ApplyPointDamage(B, 120, -Side, Hit, Host->GetController(), Host, nullptr);
            Test.TestEqual(TEXT("138 damage leaves tether intact"), B->Combat->GetAction(), A::AnchorSlingshot);
            UGameplayStatics::ApplyPointDamage(B, 4, -Side, Hit, Guest->GetController(), Guest, nullptr);
            Test.TestEqual(TEXT("142.6 damage interrupts slingshot"), B->Combat->GetAction(), A::Stagger);
            Test.TestEqual(TEXT("P2 waist hit scaling"), B->Health->GetHealth(), 607.4f, .005f);
            return true;
        }
        return false;
    }, 20);
}

void FMarsMVPFlow::QueueStasisDeath()
{
    using A = EJTSBossAction;
    using R = UJTSBossStasisCombatComponent;
    const auto Rules = [](AJTSPlanetBoss* Boss) { return Boss->FindComponentByClass<R>(); };
    const auto View = [](AJTSPlanetBoss* Boss) { return Boss->FindComponentByClass<UJTSBossStasisPresentationComponent>(); };
    const auto Drop = [this](UWorld* World)
    {
        AJTSExpeditionKeyPickup* Found = nullptr;
        for (TActorIterator<AJTSExpeditionKeyPickup> It(World); It; ++It)
            if (It->ImportantItemId == TEXT("Mars_TrackingCollar"))
            {
                Test.TestNull(TEXT("At most one collar pickup per world"), Found);
                Found = *It;
            }
        return Found;
    };
    const auto Mites = [](AJTSPlanetBoss* Boss)
    {
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(Boss->GetWorld()); It; ++It)
            if (It->GetOwner() == Boss && It->IsAlive()) return true;
        return false;
    };
    const auto Gap = [this](UStaticMeshComponent* Part)
    {
        FJTSPlanetSurfaceHit Floor;
        if (!AJTSInteriorZone::ProjectFloor(Mars, Part->GetComponentLocation(), Floor)) return -10000.;
        const auto& Points = Part->GetStaticMesh()->GetRenderData()->LODResources[0].VertexBuffers.PositionVertexBuffer;
        double Lowest = 1.e6;
        for (uint32 I = 0; I < Points.GetNumVertices(); ++I)
        {
            const FVector P = Part->GetComponentTransform().TransformPosition(FVector(Points.VertexPosition(I)));
            Lowest = FMath::Min(Lowest, (P - Floor.ImpactPoint) | Floor.ImpactNormal);
        }
        return Lowest;
    };
    if (!bFullLoop)
    {
        Act(TEXT("Wake BR at long range"), [this]
        {
            Place(Host, BossHome.TransformPosition(FVector(1350, 0, 103)), BossHome.GetLocation());
            Place(Guest, BossHome.TransformPosition(FVector(1550, 415, 103)), BossHome.GetLocation());
        });
        QueueBRTransform();
        Wait(TEXT("Enter brood range as the five shards fall"), [this, Rules]
        {
            if (Rules(ClientBoss)->GetCrystals().Num() != 5) return false;
            Place(Host, BossHome.TransformPosition(FVector(825, 0, 103)), BossHome.GetLocation());
            Place(Guest, BossHome.TransformPosition(FVector(850, 385, 103)), BossHome.GetLocation());
            return true;
        });
        Wait(TEXT("Draw the tether while the newly spawned mites are still alive"), [this, Mites]
        {
            auto* Boss = Encounter->ActiveBoss.Get();
            if (!Mites(ClientBoss) || !Mites(Boss) || Boss->Combat->GetAction() != A::BroodSpawn) return false;
            // Interrupt after the first hatch so the subsequent tether overlaps the live five-second fog.
            TInlineComponentArray<UBoxComponent*> Bodies(Boss);
            for (auto* Body : Bodies)
                if (Body->GetAttachSocketName() == TEXT("Brood05"))
                {
                    FHitResult Hit(Boss, Body, Body->GetComponentLocation(), Boss->GetActorRightVector());
                    UGameplayStatics::ApplyPointDamage(Boss, 40, -Boss->GetActorRightVector(), Hit, Host->GetController(), Host, nullptr);
                    break;
                }
            Test.TestEqual(TEXT("Stop remaining hatches"), Boss->Combat->GetAction(), A::Idle);
            Place(Host, BossHome.TransformPosition(FVector(1160, 0, 103)), BossHome.GetLocation());
            Place(Guest, BossHome.TransformPosition(FVector(1310, 415, 103)), BossHome.GetLocation());
            return true;
        });
    }
    Wait(bFullLoop ? TEXT("Defeat during the replicated five-second counter window")
        : TEXT("Kill during tether windup with active poison and mites on both peers"), [this, Rules, View, Mites, Drop]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        const A Window = bFullLoop ? A::Stagger : A::AnchorSlingshot;
        if (Boss->Combat->GetAction() != Window || ClientBoss->Combat->GetAction() != Window
            || Boss->Combat->GetActionElapsed() < .32f) return false;
        for (auto* B : {Boss, ClientBoss})
        {
            if (bFullLoop) Test.TestEqual(TEXT("Counter window"), B->Combat->GetActionDuration(), 5.f);
            else Test.TestTrue(TEXT("Live hazards before defeat"), Mites(B) && !Rules(B)->GetCrystals().IsEmpty());
            Test.TestTrue(TEXT("Clasp and impact cues configured"), View(B)->UnlatchCue && View(B)->LandingCue);
        }
        AttackFrame = Boss->GetActorTransform();
        BossCamera(AttackFrame, FVector(685, -925, 414), FVector(12, 0, 134), 50);
        Boss->TakeDamage(bFullLoop ? 380.f : 100000.f, FDamageEvent(), Host->GetController(), Host);
        Test.TestTrue(TEXT("Immediate breach, no drop or damage sources"), Boss->Health->IsDead()
            && Flag(TEXT("Mars_BM_Breach_Open")) && !Boss->ShouldShowHealthBar(Host) && !Drop(Server)
            && IsMarsCollarOnNeck(Boss) && !Mites(Boss) && Rules(Boss)->GetCrystals().IsEmpty() && Rules(Boss)->GetHazards().IsEmpty());
        Test.TestEqual(TEXT("Clip release marker"), Rules(Boss)->CollarReleaseTime(), 2.6f);
        if (bFullLoop)
        {
            auto* Wall = Encounter->DefeatFacility.Get();
            Test.TestTrue(TEXT("BM wall opens on the killing blow"), Wall->bActive && !Wall->Mesh->IsVisible()
                && !Wall->Mesh->IsCollisionEnabled());
            // Latent commands can skip rendered frames. Check every PIE world tick up to collection.
            CollarAudit = FWorldDelegates::OnWorldTickEnd.AddLambda(
                [this, View, Rules, Drop, bReleased = false](UWorld* World, ELevelTick, float Dt) mutable
            {
                if (World != Server && World != Client) return;
                auto* B = World == Server ? Encounter->ActiveBoss.Get() : ClientBoss;
                auto* Pickup = Drop(World);
                Test.TestTrue(TEXT("Skinned collar stays hidden"), B->Mesh->IsBoneHiddenByName(
                    B->Mesh->GetSocketBoneName(View(B)->CollarSocket)));
                Test.TestEqual(TEXT("Exactly one visible collar through the swap"),
                    int32(View(B)->IsVisible()) + int32(Pickup && Pickup->Mesh->IsVisible()), 1);
                if (World == Server && !bReleased && Rules(B)->IsCollarDetached())
                {
                    bReleased = true;
                    const float Age = B->Combat->GetActionElapsed();
                    Test.TestTrue(TEXT("Detached on the 2.6 s marker tick"), Age >= 2.6f && Age <= 2.6f + Dt + .001f);
                    Test.AddInfo(FString::Printf(TEXT("Collar detached at %.3f s (dt %.3f)"), Age, Dt));
                }
            });
        }
        return true;
    }, 35);
    Wait(TEXT("Death animation and partial power loss on both peers"), [this, Rules, Mites, Drop]
    {
        if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.05f || ClientBoss->Combat->GetAction() != A::Death) return false;
        for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            auto* Mat = Cast<UMaterialInstanceDynamic>(B->Mesh->GetMaterial(0));
            const float Fade = Mat ? Mat->K2_GetScalarParameterValue(TEXT("DeathFade")) : 0;
            auto* Anim = B->Mesh->GetSingleNodeInstance();
            Test.TestTrue(TEXT("A_BR_Death is playing at original length"), Anim && Anim->IsPlaying()
                && Anim->GetCurrentAsset() && Anim->GetCurrentAsset()->GetFName() == TEXT("A_BR_Death")
                && B->Combat->GetActionDuration() == 4.f && Fade > 0 && Fade < 1);
            Test.TestTrue(TEXT("Empty arena and sole collar"), !Mites(B) && Rules(B)->GetCrystals().IsEmpty()
                && Rules(B)->GetHazards().IsEmpty() && IsMarsCollarOnNeck(B) && !Drop(B->GetWorld()));
        }
        return !ClientBoss->ShouldShowHealthBar(Peer);
    });
    Wait(TEXT("Power down with the orange collar still on the neck"), [this]
    {
        if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 2.34f) return false;
        Test.TestTrue(TEXT("No premature detachment"), IsMarsCollarOnNeck(Encounter->ActiveBoss) && IsMarsCollarOnNeck(ClientBoss));
        CaptureBoss(bFullLoop ? TEXT("final_powerdown.png") : TEXT("step5_boss_death_powerdown.png"));
        return true;
    });
    Wait(TEXT("2.600 s server release followed by replicated free motion"), [this, View, Rules, Drop, Gap]
    {
        auto* B = Encounter->ActiveBoss.Get();
        const float Age = B->Combat->GetActionElapsed();
        if (!Rules(B)->IsCollarDetached() || !Rules(ClientBoss)->IsCollarDetached())
        {
            Test.TestTrue(TEXT("Release within replication latency"), Age < 2.95f);
            return false;
        }
        Test.TestTrue(TEXT("No early pickup"), Age >= 2.6f && !Drop(Server) && !Drop(Client));
        Test.TestTrue(TEXT("Moving collar above the deck"), Gap(View(B)) >= -.5);
        if (Age < 3.12f) return false;
        for (auto* Boss : {B, ClientBoss})
            Test.TestTrue(TEXT("Detached single visible mesh moves ahead"), !View(Boss)->GetAttachParent() && View(Boss)->IsVisible()
                && ((View(Boss)->GetComponentLocation() - Rules(Boss)->GetCollarOrigin().GetLocation()) | Boss->GetActorForwardVector()) > 40);
        if (bFullLoop) BossCamera(AttackFrame, FVector(730, -830, 393), FVector(125, 0, 82), 54);
        else BossCamera(AttackFrame, FVector(754, -420, 389), FVector(310, -10, 85), 51);
        return true;
    });
    Wait(TEXT("Both peers see one grounded beacon and the intact motionless corpse"), [this, Rules, View, Drop, Gap]
    {
        auto* B = Encounter->ActiveBoss.Get();
        auto* Key = Drop(Server);
        if (!Key && View(B)->IsVisible()) Test.TestTrue(TEXT("No penetration while rolling"), Gap(View(B)) >= -.5);
        auto* ClientKey = Drop(Client);
        if (Key) Test.TestTrue(TEXT("Authority switches to the pickup only after settling"),
            !View(B)->IsVisible() && Key->Mesh->IsVisible()
            && B->Combat->GetActionElapsed() >= Rules(B)->CollarReleaseTime() + R::SettleSeconds);
        if (ClientKey)
        {
            Test.TestTrue(TEXT("Replicated pickup belongs to the dying boss"), ClientKey->GetOwner() == ClientBoss);
            Test.TestFalse(TEXT("Client hides the rolling mesh in the pickup's first frame"), View(ClientBoss)->IsVisible());
            Test.TestTrue(TEXT("Client immediately sees the stationary mesh"), ClientKey->Mesh->IsVisible());
        }
        if (!Key || !ClientKey || B->Combat->GetActionElapsed() < 4.35f) return false;
        for (auto* Boss : {B, ClientBoss})
        {
            auto* Pickup = Drop(Boss->GetWorld());
            auto* Anim = Boss->Mesh->GetSingleNodeInstance();
            Test.TestTrue(TEXT("Last pose, slack chains, no duplicate collar"),
                IsMarsCollarLanded(Boss, Pickup) && Anim && !Anim->IsPlaying() && Anim->GetCurrentTime() >= 3.99f);
            for (const auto Tip : View(Boss)->ChainTips)
                Test.TestTrue(TEXT("Tip at rest"), AttackFrame.InverseTransformPosition(Boss->Mesh->GetSocketLocation(Tip)).Z < 37.5);
            for (int32 I = 0; I < Boss->Mesh->GetNumMaterials(); ++I)
            {
                auto* Mat = Cast<UMaterialInstanceDynamic>(Boss->Mesh->GetMaterial(I));
                Test.TestTrue(TEXT("All luminous materials extinguished"), Mat && Mat->K2_GetScalarParameterValue(TEXT("DeathFade")) == 1.f);
            }
            Test.TestTrue(TEXT("Silent contact pickup with strong visual beacon"), Pickup->bCollectOnContact && !Pickup->BeaconSound
                && Pickup->BeaconIntensity > 1000 && Pickup->PickupNotice.IsEmpty() && Pickup->FindComponentByClass<UPointLightComponent>());
        }
        Test.TestTrue(TEXT("Ahead of the head, mesh rests within 1 cm of real floor"),
            AttackFrame.InverseTransformPosition(Key->GetActorLocation()).X > 550 && Key->Mesh->GetComponentScale().Equals(FVector(1.5)) && FMath::Abs(Gap(Key->Mesh)) < 1.);
        if (bFullLoop)
        {
            const auto* Wall = Replica(Encounter->DefeatFacility.Get());
            Test.TestTrue(TEXT("Client sees the open BM breach before collection"), Wall && Wall->bActive
                && !Wall->Mesh->IsVisible() && !Wall->Mesh->IsCollisionEnabled()
                && ClientState()->FacilityFlagIds.Contains(TEXT("Mars_BM_Breach_Open")));
            for (auto* S : {State(), ClientState()})
                Test.TestTrue(TEXT("Contact required for both rewards"), !S->HasImportantItem(TEXT("Mars_TrackingCollar"))
                    && !S->LoadedCoordinateIds.Contains(TEXT("Mars_Noctis")));
            Test.AddInfo(FString::Printf(TEXT("Ground gap %.3f cm, forward %.1f cm"), Gap(Key->Mesh),
                AttackFrame.InverseTransformPosition(Key->GetActorLocation()).X));
        }
        CaptureBoss(bFullLoop ? TEXT("final_06_landed.png") : TEXT("step5_collar_detached_ground.png"));
        return true;
    });
    Act(TEXT("Bring the guest capsule into contact with the grounded collar"), [this, Drop]
    {
        FWorldDelegates::OnWorldTickEnd.Remove(CollarAudit);
        if (!bFullLoop) Test.TestTrue(TEXT("Store isolated uncollected snapshot"), Expedition()->SaveNow()
            && UGameplayStatics::LoadDataFromSlot(UncollectedSave, SavePrefix + TEXT("_04"), 0));
        auto* Key = Drop(Server);
        const FVector Point = Key->GetActorLocation();
        Place(Guest, Point + Key->GetActorUpVector() * 80, AttackFrame.GetLocation());
        Guest->GetCapsuleComponent()->UpdateOverlaps();
        BossCamera(AttackFrame, FVector(786, -687, 348), FVector(181, 0, 97), 54);
        Mark = Server->GetTimeSeconds();
    });
    Wait(TEXT("Shared Mars_TrackingCollar and Mars_Noctis, no remaining collar"), [this, View, Drop]
    {
        if (Server->GetTimeSeconds() - Mark < .7 || Drop(Server) || Drop(Client)) return false;
        for (auto* S : {State(), ClientState()})
            if (!S->HasImportantItem(TEXT("Mars_TrackingCollar")) || !S->LoadedCoordinateIds.Contains(TEXT("Mars_Noctis"))) return false;
        for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
            Test.TestTrue(TEXT("Only the unlit corpse remains"), !View(B)->IsVisible() && B->Mesh->IsVisible());
        CaptureBoss(bFullLoop ? TEXT("final_collected.png") : TEXT("step5_collar_pickup_complete.png"));
        return true;
    });
    if (bFullLoop) return;
    Act(TEXT("Reload pre-collection slot and recreate the defeated room encounter"), [this]
    {
        Place(Guest, VaultOutside, VaultInside);
        Test.TestTrue(TEXT("Reload disk snapshot"), UGameplayStatics::SaveDataToSlot(UncollectedSave, SavePrefix + TEXT("_04"), 0)
            && Expedition()->LoadExpeditionSlot(4) && Expedition()->GetSnapshot().DefeatedEncounterIds.Contains(Encounter->EncounterId)
            && !Expedition()->GetSnapshot().ImportantItemIds.Contains(TEXT("Mars_TrackingCollar")));
        Expedition()->SyncProgression();
        const auto Transform = Encounter->GetActorTransform();
        auto* Room = Server->SpawnActorDeferred<AJTSNestBossEncounter>(AJTSNestBossEncounter::StaticClass(), Transform);
        Room->Planet = Mars;
        Room->EncounterId = Encounter->EncounterId;
        Room->RewardClass = Encounter->RewardClass;
        Room->RewardForwardOffset = Encounter->RewardForwardOffset;
        Room->TriggerRoom = Encounter->TriggerRoom;
        Room->bRoomTrigger = true;
        Room->BossClass = Encounter->BossClass;
        Room->DefeatFacility = Encounter->DefeatFacility;
        Room->FinishSpawning(Transform);
    });
    Wait(TEXT("Restored pickup replicates once and still supports explicit interaction"), [this, Drop, Gap]
    {
        auto* Key = Drop(Server);
        if (!Key || !Drop(Client)) return false;
        Test.TestTrue(TEXT("Restored on deck without respawning a boss"), FMath::Abs(Gap(Key->Mesh)) < 1.
            && !CastChecked<AJTSNestBossEncounter>(Key->GetOwner())->ActiveBoss && Flag(TEXT("Mars_BM_Breach_Open")));
        Near(Key);
        Use(Key);
        return true;
    });
    Wait(TEXT("Restored key unlocks the coordinate again"), [this, Drop]
    {
        return !Drop(Server) && !Drop(Client) && State()->HasImportantItem(TEXT("Mars_TrackingCollar"))
            && ClientState()->LoadedCoordinateIds.Contains(TEXT("Mars_Noctis"));
    });
}

void FMarsMVPFlow::QueueStasisMelee()
{
    using A = EJTSBossAction;
    using R = UJTSBossStasisCombatComponent;
    const auto Position = [this](AJTSCharacter* Player, double X, double Y)
    {
        Place(Player, BossHome.TransformPosition(FVector(X, Y, 103)), BossHome.GetLocation());
    };
    Act(TEXT("Wake from a real hit with the remote player in front"), [this, Position]
    {
        for (auto* P : {Host, Guest})
        {
            P->GetHealthComponent()->SetInvulnerable(false);
            P->GetHealthComponent()->SetMaxHealth(100, true);
        }
        Position(Host, 820, -580);
        Position(Guest, 660, 0);
        auto* B = Encounter->ActiveBoss.Get();
        const auto& Bite = B->Combat->Attacks.FindChecked(A::Bite);
        const auto& Claw = B->Combat->Attacks.FindChecked(A::ClawSwipe);
        Test.TestTrue(TEXT("Bite 390 by 720, no backward or edge leakage"),
            R::InMeleeShape(A::Bite, Bite, 720, -195) && !R::InMeleeShape(A::Bite, Bite, 721, 0)
            && !R::InMeleeShape(A::Bite, Bite, 310, 196) && !R::InMeleeShape(A::Bite, Bite, -1, 0));
        Test.TestTrue(TEXT("Swipe covers only the locked 120 degree sector out to 810"),
            R::InMeleeShape(A::ClawSwipe, Claw, 0, 810) && R::InMeleeShape(A::ClawSwipe, Claw, -245, 435)
            && !R::InMeleeShape(A::ClawSwipe, Claw, -260, 430) && !R::InMeleeShape(A::ClawSwipe, Claw, 0, 811)
            && !R::InMeleeShape(A::ClawSwipe, Claw, 300, -10));
        BossCamera(BossHome, FVector(1000, -810, 345), FVector(238, 0, 145), 52);
        B->TakeDamage(10, FDamageEvent(), Guest->GetController(), Guest);
    });
    for (int32 Round = 0; Round < 4; ++Round)
    {
        const bool bSecond = Round >= 2;
        const bool bBite = Round == 0 || Round == 3;
        const float Rate = bSecond ? 1.2f : 1.f;
        const float Sign = bSecond ? -1.f : 1.f;
        const float Windup = (bBite ? .65f : .55f) / Rate;
        const A Expected = bBite ? A::Bite : A::ClawSwipe;
        const FName Clip = bBite ? TEXT("A_BR_Bite") : bSecond ? TEXT("A_BR_ClawSwipe_L") : TEXT("A_BR_ClawSwipe");
        if (Round > 0)
        {
            Act(TEXT("Reposition only the players during recovery"), [this, Position, Round, Sign, bBite]
            {
                Position(Host, 814, -Sign * 590);
                Position(Guest, bBite ? 660 : 108, bBite ? 0 : Sign * 543);
                if (Round == 1) BossCamera(BossHome, FVector(1005, 620, 525), FVector(100, 95, 116), 54);
                if (Round == 2) Encounter->ActiveBoss->TakeDamage(1500, FDamageEvent(), Guest->GetController(), Guest);
            });
            if (Round == 2) Wait(TEXT("Return to the flank after the shockwave"), [this, Position, Sign]
            {
                if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 3.2f) return false;
                Position(Host, 814, -Sign * 590);
                Position(Guest, 108, Sign * 543);
                Host->GetHealthComponent()->Heal(100);
                return true;
            });
        }
        Wait(TEXT("AI commits to the correct side, clip, speed and attack window on both peers"),
            [this, Expected, Windup, Clip, Rate, Sign, bBite, Position]
        {
            auto* B = Encounter->ActiveBoss.Get();
            if (B->Combat->GetAction() != Expected || ClientBoss->Combat->GetAction() != Expected) return false;
            for (auto* Actor : {B, ClientBoss})
            {
                auto* Node = Actor->Mesh->GetSingleNodeInstance();
                if (!Node || !Node->GetCurrentAsset() || Node->GetCurrentAsset()->GetFName() != Clip) return false;
                const auto& Move = Actor->Combat->Attacks.FindChecked(Expected);
                Test.TestEqual(TEXT("Windup"), Move.Windup, Windup, .001f);
                Test.TestEqual(TEXT("Cooldown"), Move.Cooldown, (bBite ? 4.f : 3.5f) / Rate, .001f);
                Test.TestEqual(TEXT("Skeletal play rate"), Actor->Mesh->GetPlayRate(), Rate, .001f);
                if (!bBite) Test.TestTrue(TEXT("Committed flank"), (Actor->Combat->GetSecondAim() | Actor->GetActorRightVector()) * Sign > .99);
            }
            Test.TestTrue(TEXT("Network start time"), B->Combat->GetActionStart() == ClientBoss->Combat->GetActionStart());
            Test.TestTrue(TEXT("Still winding up"), B->Combat->GetActionElapsed() < Windup);
            B1Health = Guest->GetHealthComponent()->GetHealth();
            Test.AddInfo(FString::Printf(TEXT("AI selected %s at %.2fx, HP %.2f"), *Clip.ToString(), Rate, B1Health));
            Position(Host, bBite ? 172 : 120, bBite ? 367 : -Sign * 513);
            return true;
        }, 15);
        Wait(TEXT("No damage during anticipation"), [this, Windup, bBite]
        {
            if (Encounter->ActiveBoss->Combat->GetActionElapsed() < Windup - .09f) return false;
            if (bBite) Test.TestEqual(TEXT("The windup does not displace its target"),
                BossHome.InverseTransformPosition(Guest->GetActorLocation()).X, 660., 4.);
            Test.TestEqual(TEXT("No early contact"), Guest->GetHealthComponent()->GetHealth(), B1Health);
            return true;
        });
        Wait(TEXT("Single authority hit and directional impulse"), [this, Expected, Round, Windup, bBite, Sign]
        {
            auto* C = Encounter->ActiveBoss->Combat.Get();
            if (C->GetAction() != Expected || C->GetActionElapsed() < Windup + .046f) return false;
            const FVector V = BossHome.InverseTransformVectorNoScale(Guest->GetVelocity());
            // CharacterMovement consumes AddImpulse on its next movement update, after damage.
            if (V.IsNearlyZero() && C->GetActionElapsed() < Windup + .20f) return false;
            if (Round == 1) CaptureBoss(TEXT("step7_claw_swipe.png"));
            Test.AddInfo(FString::Printf(TEXT("At %.3fs server velocity %s, local position %s, HP %.2f"),
                C->GetActionElapsed(), *V.ToString(), *BossHome.InverseTransformPosition(Guest->GetActorLocation()).ToString(),
                Guest->GetHealthComponent()->GetHealth()));
            Test.TestEqual(TEXT("One hit"), Guest->GetHealthComponent()->GetHealth(), B1Health - C->Attacks.FindChecked(Expected).Damage, .01f);
            Test.TestTrue(TEXT("Forward bite or tangential swat"), bBite ? V.X > 300 : V.X < -180 && Sign * V.Y > 100);
            Test.TestEqual(TEXT("Other side spared"), Host->GetHealthComponent()->GetHealth(), 100.f);
            return true;
        });
        if (Round == 0) Wait(TEXT("Jaw rebound and the start of the knockback"), [this, Windup]
        {
            if (Encounter->ActiveBoss->Combat->GetActionElapsed() < Windup + .134f) return false;
            CaptureBoss(TEXT("step7_bite_attack.png"));
            return true;
        });
        Wait(TEXT("Remote pawn and server agree on displacement and damage before recovery ends"),
            [this, Expected, Windup, Sign, bBite]
        {
            auto* C = Encounter->ActiveBoss->Combat.Get();
            if (C->GetAction() != Expected || C->GetActionElapsed() < Windup + .32f) return false;
            const FVector Remote = BossHome.InverseTransformPosition(Peer->GetActorLocation());
            const double Error = FVector::Dist(Guest->GetActorLocation(), Peer->GetActorLocation());
            if (Error > 45 || Peer->GetHealthComponent()->GetHealth() != Guest->GetHealthComponent()->GetHealth()) return false;
            Test.TestTrue(TEXT("Client moved with knockback"), bBite ? Remote.X > 760 : Remote.X < -25 && Sign * Remote.Y > 591);
            Test.TestEqual(TEXT("Never double-hit"), Peer->GetHealthComponent()->GetHealth(), B1Health - C->Attacks.FindChecked(Expected).Damage, .01f);
            Test.AddInfo(FString::Printf(TEXT("Client %s, separation %.1f cm, HP %.2f"), *Remote.ToString(), Error, Peer->GetHealthComponent()->GetHealth()));
            return true;
        });
    }
    Act(TEXT("A distant shooter draws attention while the other player stays close"), [this, Position]
    {
        Position(Guest, 435, 0);
        Position(Host, 1410, -420);
        Encounter->ActiveBoss->TakeDamage(90, FDamageEvent(), Host->GetController(), Host);
    });
    Wait(TEXT("Both peers lock the ranged attacker for rain"), [this]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (B->Combat->GetAction() != A::CrystalRain || ClientBoss->Combat->GetAction() != A::CrystalRain) return false;
        Test.TestTrue(TEXT("The distant attacker became the primary target"),
            FVector::Dist(Host->GetActorLocation(), B->Combat->GetAttackAim()) < 30
            && B->Combat->GetAttackAim().Equals(ClientBoss->Combat->GetAttackAim(), 1.));
        return true;
    });
}

void FMarsMVPFlow::QueueStasisP1()
{
    using A = EJTSBossAction;
    const auto Rules = [](AJTSPlanetBoss* B) { return B->FindComponentByClass<UJTSBossStasisCombatComponent>(); };
    const auto Scale = [](AJTSCharacter* P)
    {
        return CastChecked<UJTSCharacterMovementComponent>(P->GetCharacterMovement())->GetEncounterSpeedScale();
    };
    const auto Mites = [](UWorld* World)
    {
        TArray<AJTSPlanetSurfaceCreature*> Result;
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(World); It; ++It)
            if (It->IsAlive() && It->FindComponentByClass<UJTSCreatureTacticsComponent>()->Tactic == EJTSCreatureTactic::GlowMite)
                Result.Add(*It);
        return Result;
    };
    const auto Synced = [this](A Action)
    {
        for (auto* Boss : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            auto* Anim = Boss->Mesh->GetSingleNodeInstance();
            if (Boss->Combat->GetAction() != Action || !Anim || !Anim->GetCurrentAsset()
                || Anim->GetCurrentAsset() != Boss->Animations.FindRef(Action).Get()) return false;
        }
        return true;
    };
    const auto Position = [this](AJTSCharacter* P, double X, double Y)
    {
        Place(P, BossHome.TransformPosition(FVector(X, Y, 103)), BossHome.GetLocation());
    };
    const auto Shoot = [this](FName Bone, float Expected)
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        TInlineComponentArray<UBoxComponent*> Bodies(Boss);
        for (auto* Body : Bodies)
        {
            if (Body->GetAttachSocketName() != Bone) continue;
            const FVector End = Body->GetComponentLocation();
            const FVector Start = End + Boss->GetActorRightVector() * 350;
            FHitResult Hit;
            if (!Test.TestTrue(*Bone.ToString(), Server->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility)
                && Hit.GetComponent() == Body)) return;
            const float HP = Boss->Health->GetHealth();
            UGameplayStatics::ApplyPointDamage(Boss, 20.f, (End - Start).GetSafeNormal(), Hit, Host->GetController(), Host, nullptr);
            Test.TestEqual(*Bone.ToString(), HP - Boss->Health->GetHealth(), Expected);
            return;
        }
        Test.AddError(TEXT("Missing moving hit zone ") + Bone.ToString());
    };
    Wait(TEXT("Seven configured P1 attacks and replicated BR components"), [this, Rules]
    {
        for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            if (!B) return false;
            const auto* V = B->FindComponentByClass<UJTSBossStasisPresentationComponent>();
            if (!V || !V->ChainWhipRibbon || !V->ChainScrapeSparks || !V->PillarDeflectSparks || !V->WhipCharge
                || !V->WhipImpact || !V->ElectricCrack || !V->CryoBlastBurst || !V->CryoGroundSurge || !V->CrossLightningWave
                || !V->CrystalTrail || !V->CrystalImpact || !V->ToxicSporeFog || !V->MiteCleansePulse || !V->BroodHatchPop
                || !V->AnchorBeam || !V->FrostFront || !V->PlasmaRift
                || !V->ImpactBasin || !V->WaveScorch || !V->CleanseFront || !V->CrystalMesh) return false;
            Test.TestTrue(TEXT("No artificial floor projections bound"), !V->SweepScan && !V->IonPath && !V->LandingReticle);
            Test.TestTrue(TEXT("Mesh and replacement collar at 150 percent"), B->Mesh->GetComponentScale().Equals(FVector(1.5))
                && V->GetComponentScale().Equals(FVector(1.5)));
            TInlineComponentArray<UBoxComponent*> Boxes(B);
            Test.TestEqual(TEXT("All hit zones present"), Boxes.Num(), B->HitZones.Num());
            for (const auto* Box : Boxes)
            {
                const auto* Zone = B->HitZones.FindByPredicate([Box](const auto& Z) { return Z.Bone == Box->GetAttachSocketName(); });
                // The ten pouches pulsate independently. Include the live bone scale in their world extent.
                const FVector BoneScale = B->Mesh->GetSocketTransform(Box->GetAttachSocketName(), RTS_Component).GetScale3D();
                Test.TestTrue(*FString::Printf(TEXT("Scaled collider %s"), *Box->GetAttachSocketName().ToString()),
                    Zone && Box->GetScaledBoxExtent().Equals(Zone->HalfExtent * BoneScale * 1.5, .1));
            }
            Test.TestTrue(TEXT("BR contact sounds on both peers"), V->Cues.Num() == 14 && V->ChainLiftCue && V->ChainDropCue
                && V->RightSweepCue && V->DeflectCue && V->CrossLeftCue && V->CrossRightCue && V->SlingLandCue
                && V->SlingBreakCue && V->StrainCue && V->AlternateStepCue && V->CleanseCue && V->ExplosionCue);
        }
        return Rules(Encounter->ActiveBoss) && Rules(ClientBoss) && Rules(ClientBoss)->GetIsReplicated()
            && Encounter->ActiveBoss->Combat->Attacks.Num() == 7 && ClientBoss->Combat->ChargeSpeed == 1250;
    });
    Act(bFullLoop ? TEXT("Engage the awakened boss in melee") : TEXT("Wake from a shell hit with two participants"), [this, Position]
    {
        if (!bFullLoop)
            for (auto* P : {Host, Guest})
            {
                P->GetHealthComponent()->SetInvulnerable(false);
                P->GetHealthComponent()->SetMaxHealth(100.f, true);
            }
        Position(Host, 735, 0);
        Position(Guest, 885, 540);
        if (bSkillAudit) BossCamera(BossHome, FVector(1320,-786,745), FVector(205,12,55), 65);
        else BossCamera(BossHome, FVector(1080, -960, 775), FVector(190, 20, 76), 60);
        if (!bFullLoop) Encounter->ActiveBoss->TakeDamage(10, FDamageEvent(), Host->GetController(), Host);
    });
    Wait(TEXT("Both peers play ScissorSweep before damage"), [this, Synced, Position]
    {
        if (!Synced(A::ScissorSweep)) return false;
        Test.TestTrue(TEXT("No early sweep damage"), Host->GetHealthComponent()->GetHealth() == 100.f);
        Position(Guest, 112, 292);
        return true;
    }, 35);
    if (bSkillAudit)
        Wait(TEXT("Record scissor pull"), [this]
        {
            if (Encounter->ActiveBoss->Combat->GetActionElapsed() < .86f) return false;
            CaptureBoss(TEXT("v2_p3_scissor_whip_vfx.png"));
            BossCamera(BossHome, FVector(895,-1060,574), FVector(248,35,112), 61);
            return true;
        });
    Wait(TEXT("Sweep hits in front and spares the chain root"), [this, Position]
    {
        auto* C = Encounter->ActiveBoss->Combat.Get();
        if (C->GetAction() != A::ScissorSweep || C->GetActionElapsed() < 1.42f) return false;
        Test.TestEqual(TEXT("Sweep damage"), Host->GetHealthComponent()->GetHealth(), 98.f);
        Test.TestEqual(TEXT("Root blind spot"), Guest->GetHealthComponent()->GetHealth(), 100.f);
        Position(Host, 825, 0);
        Position(Guest, 695, 510);
        return true;
    });
    Wait(TEXT("First whip lands before the second, crack slows and damages host"), [this, Synced, Scale, Rules]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        if (!Synced(A::LightningWhip) || Rules(Boss)->GetHazards().Num() != 1 || Scale(Host) != .75f) return false;
        Test.TestTrue(TEXT("Separate locks"), FVector::Dist(Boss->Combat->GetAttackAim(), Boss->Combat->GetSecondAim()) > 300);
        Test.TestEqual(TEXT("Second player has not been struck yet"), Guest->GetHealthComponent()->GetHealth(), 100.f);
        Mark = Server->GetTimeSeconds();
        return true;
    });
    Wait(TEXT("Second whip and both electric footprints reach the client"), [this, Scale, Rules]
    {
        if (Rules(ClientBoss)->GetHazards().Num() != 2 || Scale(Peer) != .75f || Scale(Guest) != .75f) return false;
        const auto& H = Rules(Encounter->ActiveBoss)->GetHazards();
        Test.TestTrue(TEXT("Two impacts 0.8s apart"), H.Num() == 2 && FMath::IsNearlyEqual(H[1].Expires - H[0].Expires, .8, .16));
        Test.TestTrue(TEXT("Continuing damage and second strike"), Host->GetHealthComponent()->GetHealth() < 95.8f
            && Guest->GetHealthComponent()->GetHealth() <= 98.f && Server->GetTimeSeconds() > Mark + .45);
        return true;
    });
    if (bSkillAudit)
        Wait(TEXT("Record second whip impact"), [this]
        {
            if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.99f) return false;
            CaptureBoss(TEXT("v2p3/v2_p3_whip.png"));
            BossCamera(BossHome, FVector(1000,-1110,710), FVector(-17,0,78), 61);
            return true;
        });
    Wait(TEXT("Cryo ring overlaps active lightning, applies frost to both"), [this, Scale, Rules, Synced]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        if (!Synced(A::CryoBlast) || Boss->Combat->GetActionElapsed() < 1.38f || !FMath::IsNearlyEqual(Scale(Peer), .6f)) return false;
        Test.TestTrue(TEXT("Frost dominates shock"), FMath::IsNearlyEqual(Scale(Host), .6f) && !Rules(Boss)->GetHazards().IsEmpty());
        if (bSkillAudit)
        {
            if (Boss->Combat->GetActionElapsed() < 1.56f) return false;
            CaptureBoss(TEXT("v2_p3_cryo_frost_vfx.png"));
        }
        if (!bFullLoop) CaptureBoss(TEXT("step3_p1_whip_cryo.png"));
        Mark = Server->GetTimeSeconds();
        return true;
    });
    Wait(TEXT("Frost expires and the whip traces disappear on both machines"), [this, Rules, Scale]
    {
        return Server->GetTimeSeconds() >= Mark + 1.4 && Scale(Peer) == 1 && Scale(Host) == 1
            && Rules(ClientBoss)->GetHazards().IsEmpty() && Rules(Encounter->ActiveBoss)->GetHazards().IsEmpty();
    });
    Wait(TEXT("Only pouch hits accumulate during BroodSpawn windup"), [this, Synced, Shoot]
    {
        if (!Synced(A::BroodSpawn) || Encounter->ActiveBoss->Combat->GetActionElapsed() < .34f) return false;
        Shoot(TEXT("Fore"), 16.f);
        Shoot(TEXT("Brood05"), 26.f);
        Test.TestTrue(TEXT("One pouch hit cannot interrupt"), Encounter->ActiveBoss->Combat->GetAction() == A::BroodSpawn);
        Shoot(TEXT("Brood05"), 26.f);
        Test.TestEqual(TEXT("Second pouch hit cancels"), Encounter->ActiveBoss->Combat->GetAction(), A::Idle);
        Mark = Server->GetTimeSeconds();
        return true;
    });
    Act(TEXT("Line up the players behind a real tagged pillar"), [this]
    {
        for (TActorIterator<AStaticMeshActor> It(Server); It; ++It)
        {
            if (!It->ActorHasTag(TEXT("BR_ReinforcedPillar"))) continue;
            const FVector Up = BossHome.GetUnitAxis(EAxis::Z);
            const FVector Axis = FVector::VectorPlaneProject(It->GetActorLocation() - BossHome.GetLocation(), Up).GetSafeNormal();
            Place(Host, BossHome.GetLocation() + Axis * 1670 + Up * 103, BossHome.GetLocation());
            Place(Guest, BossHome.GetLocation() + Axis * 1780 + Up * 103 + (Up ^ Axis) * 185, BossHome.GetLocation());
            return;
        }
    });
    Wait(TEXT("Both peers see charge, interrupted wave never spawns"), [this, Synced, Mites]
    {
        if (!Synced(A::Charge)) return false;
        Test.TestTrue(TEXT("Interrupted wave"), Server->GetTimeSeconds() > Mark + 1.2 && Mites(Server).IsEmpty() && Mites(Client).IsEmpty());
        const auto Frame = Encounter->ActiveBoss->GetActorTransform();
        Place(Guest, Frame.TransformPosition(FVector(650, 0, 102)), Frame.GetLocation());
        B1Health = Guest->GetHealthComponent()->GetHealth();
        return true;
    }, 24);
    Wait(TEXT("Charge lifts the guest along room up"), [this]
    {
        return (Guest->GetVelocity() | BossHome.GetUnitAxis(EAxis::Z)) > 80
            && Guest->GetHealthComponent()->GetHealth() < B1Health;
    });
    Wait(TEXT("Charge launches the guest and a tagged pillar starts overload"), [this, Synced]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Synced(A::Stagger)) return false;
        Test.TestTrue(TEXT("Charge impact"), Guest->GetHealthComponent()->GetHealth() < B1Health);
        Test.TestEqual(TEXT("Stagger duration"), ClientBoss->Combat->GetActionDuration(), 4.5f);
        if (bPresenceAudit) BossCamera(B->GetActorTransform(), FVector(476, 1250, 438), FVector(114, 0, 199), 54);
        else BossCamera(B->GetActorTransform(), FVector(306, -1245, 451), FVector(5, -54, 163), 51);
        return true;
    });
    Wait(TEXT("Measure the settled head and both chains before firing"), [this]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (B->Combat->GetActionElapsed() < .94f) return false;
        AttackFrame = B->Mesh->GetSocketTransform(TEXT("Head"));
        return true;
    });
    Wait(TEXT("A_BR_Stagger and whole-body 1.6x on shell and ring"), [this, Shoot, Synced]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Synced(A::Stagger) || B->Combat->GetActionElapsed() < 1.32f) return false;
        for (auto* Peer : { B, ClientBoss })
        {
            auto* Mat = CastChecked<UMaterialInstanceDynamic>(Peer->Mesh->GetMaterial(0));
            Test.TestFalse(TEXT("Pillar contact replicated"), Peer->Combat->GetSecondAim().IsZero());
            Test.TestEqual(TEXT("Dorsal and chain blackout"), Mat->K2_GetScalarParameterValue(TEXT("StasisPower")), .075f, .003f);
            Test.TestEqual(TEXT("Eye blackout"), Mat->K2_GetScalarParameterValue(TEXT("EyePower")), .06f, .003f);
            const auto* FX = Peer->FindComponentByClass<UJTSBossStasisPresentationComponent>();
            Test.TestTrue(TEXT("Pillar and head systems assigned"), FX->PillarImpact && FX->HeadDizzyStars);
        }
        if (!bFullLoop && FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit")))
            CaptureBoss(TEXT("v2_p2_pillar_stun_dim_stars.png"));
        CaptureBoss(bFullLoop ? TEXT("final_03_overload.png") : TEXT("step3_p1_pillar_stagger.png"));
        Test.TestTrue(TEXT("Slumped head stays put"), B->Mesh->GetSocketTransform(TEXT("Head")).Equals(AttackFrame, .1));
        Shoot(TEXT("Fore"), 32.f);
        Shoot(TEXT("Ring"), 32.f);
        Mark = B->Combat->GetActionStart();
        return true;
    });
    if (bFullLoop) return;
    Wait(TEXT("A single local response survives rapid fire on both peers"), [this]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (B->Combat->GetActionElapsed() < 1.38f) return false;
        for (auto* Owner : {B, ClientBoss})
        {
            auto* Mat = CastChecked<UMaterialInstanceDynamic>(Owner->Mesh->GetMaterial(0));
            const FLinearColor Push = Mat->K2_GetVectorParameterValue(TEXT("ShellPush"));
            const FLinearColor Contact = Mat->K2_GetVectorParameterValue(TEXT("ShellHit"));
            const FVector Delta(Push.R, Push.G, Push.B);
            const FVector Offset(Contact.R, Contact.G, Contact.B);
            if (Delta.IsNearlyZero()) return false;
            Test.TestTrue(TEXT("At most 3 cm along incoming fire"), Delta.Size() <= 3.01 && (Delta | Owner->GetActorRightVector()) < 0);
            Test.TestTrue(TEXT("Second simultaneous shot did not move contact to ring"), (Offset | Owner->GetActorForwardVector()) > 70);
            Test.AddInfo(FString::Printf(TEXT("BR shell %s %0.2f cm"), Owner->HasAuthority() ? TEXT("server") : TEXT("client"), Delta.Size()));
        }
        CaptureBoss(TEXT("v3_stun_still_and_hit_flinch.png"));
        return true;
    }, 1.);
    Wait(TEXT("Shell settles without driving the root or head"), [this]
    {
        if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.64f) return false;
        for (auto* Owner : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            const FLinearColor Push = CastChecked<UMaterialInstanceDynamic>(Owner->Mesh->GetMaterial(0))->K2_GetVectorParameterValue(TEXT("ShellPush"));
            Test.TestTrue(TEXT("Local compression fully cleared"), FVector(Push.R, Push.G, Push.B).IsNearlyZero());
        }
        Test.TestTrue(TEXT("Head still planted after recoil"), Encounter->ActiveBoss->Mesh->GetSocketTransform(TEXT("Head")).Equals(AttackFrame, .1));
        return true;
    });
    Wait(TEXT("Eyes lead the 0.6 s restart on both peers"), [this, Synced]
    {
        if (!Synced(A::Stagger) || Encounter->ActiveBoss->Combat->GetActionElapsed() < 4.12f) return false;
        for (auto* Peer : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            auto* Mat = CastChecked<UMaterialInstanceDynamic>(Peer->Mesh->GetMaterial(0));
            Test.TestTrue(TEXT("Eyes recover first"), Mat->K2_GetScalarParameterValue(TEXT("EyePower"))
                > Mat->K2_GetScalarParameterValue(TEXT("StasisPower")));
        }
        return true;
    });
    Wait(TEXT("No extension from damage, both peers recover after 4.5 seconds"), [this, Synced]
    {
        return Server->GetTimeSeconds() >= Mark + 4.5 && !Synced(A::Stagger)
            && ClientBoss->Combat->GetAction() != A::Stagger && Encounter->ActiveBoss->Combat->GetAction() != A::Stagger
            && ClientBoss->Health->GetHealth() == Encounter->ActiveBoss->Health->GetHealth();
    });
    const auto Leave = [this]
    {
        Place(Host, VaultOutside, VaultInside);
        Place(Guest, VaultOutside - Vault->GetActorRightVector() * 155, VaultInside);
    };
    Act(TEXT("Withdraw and reset encounter"), Leave);
    Wait(TEXT("Both peers dormant again"), [Synced] { return Synced(A::IdleDormant); });
    Act(TEXT("Reenter beyond sweep range, rear player baits a whip under the pouches"), [this, Position]
    {
        Position(Host, 990, 0);
        Position(Guest, -998, 0);
        BossCamera(BossHome, FVector(889, 627, 185), FVector(-65, 0, 255), 61);
        Encounter->ActiveBoss->TakeDamage(10, FDamageEvent(), Host->GetController(), Host);
    });
    Wait(TEXT("Second wave starts with a live rear crack"), [this, Rules, Synced]
    {
        return Synced(A::BroodSpawn) && Rules(ClientBoss)->GetHazards().Num() == 2;
    }, 35);
    for (int32 I = 0; I < 3; ++I)
    {
        Wait(TEXT("Each pouch opens on its own beat on both peers"), [this, I, Mites]
        {
            const auto Wave = Mites(Server);
            if (Wave.Num() < I + 1 || Mites(Client).Num() < I + 1) return false;
            Test.TestEqual(TEXT("No batch spawn"), Wave.Num(), I + 1);
            Test.AddInfo(FString::Printf(TEXT("Hatch %d replicated at %.3fs"), I + 1, Encounter->ActiveBoss->Combat->GetActionElapsed()));
            auto* Combat = Encounter->ActiveBoss->Combat.Get();
            Test.TestEqual(TEXT("Brood duration"), Combat->GetActionDuration(), 3.8f, .001f);
            Test.TestEqual(TEXT("Socket release time including replication"), Combat->GetActionElapsed(), 1.f + I * .38f, .23f);
            Test.TestTrue(TEXT("Visible airborne hatch"), Wave.ContainsByPredicate([this](AJTSPlanetSurfaceCreature* M)
            {
                return BossHome.InverseTransformPosition(M->GetActorLocation()).Z > 25
                    && M->FindComponentByClass<UJTSCreatureTacticsComponent>()->Posture == EJTSCreaturePosture::Hatching;
            }));
            return true;
        });
    }
    Wait(TEXT("Three 35 HP mites drop and replicate from the brood sockets"), [this, Mites]
    {
        const auto Wave = Mites(Server);
        if (Wave.Num() != 3 || Mites(Client).Num() != 3 || Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.64f) return false;
        for (auto* Mite : Wave) Test.TestEqual(TEXT("Mite health"), Mite->FindComponentByClass<UJTSHealthComponent>()->GetHealth(), 35.f);
        Test.TestTrue(TEXT("First mite rebounds before running"), Wave.ContainsByPredicate([](AJTSPlanetSurfaceCreature* M)
        {
            auto* T = M->FindComponentByClass<UJTSCreatureTacticsComponent>();
            return T->Posture == EJTSCreaturePosture::Landed && FMath::IsNearlyEqual(T->LandingDelay, .55f);
        }));
        CheckBRFloor();
        CaptureBoss(TEXT("v2_p1_brood_hatch_rhythm.png"));
        return true;
    });
    Wait(TEXT("Kill a landed mite inside an electrified lane"), [this, Rules, Mites]
    {
        auto* R = Rules(Encounter->ActiveBoss);
        for (auto* Mite : Mites(Server))
        {
            const FVector Local = BossHome.InverseTransformPosition(Mite->GetActorLocation());
            if (Local.Z > 4 || FMath::Abs(Local.Y) > 220) continue;
            // Probe the lane nearest the actual landing rather than an old pouch coordinate.
            const FVector Ground = BossHome.TransformPosition(FVector(Local.X, Local.Y, 0));
            const auto* Lane = R->GetHazards().FindByPredicate([&](const auto& H)
            {
                CleansedPoint = FMath::ClosestPointOnSegment(Ground, H.Start, H.End);
                return H.Covers(CleansedPoint) && FVector::Dist(Ground, CleansedPoint) < 330;
            });
            if (!Lane) continue;
            const auto Covered = [&](const auto& H) { return H.Covers(CleansedPoint); };
            const float HP = Guest->GetHealthComponent()->GetHealth();
            UGameplayStatics::ApplyDamage(Mite, 35, Host->GetController(), Host, nullptr);
            Test.TestTrue(TEXT("Harmless local pulse cuts a live fissure"), !R->GetHazards().ContainsByPredicate(Covered)
                && !R->GetHazards().IsEmpty() && Guest->GetHealthComponent()->GetHealth() == HP);
            return true;
        }
        return false;
    });
    Wait(TEXT("Remote sees the cleared gap and two survivors"), [this, Mites, Rules]
    {
        if (Mites(Client).Num() != 2) return false;
        const auto& H = Rules(ClientBoss)->GetHazards();
        return !H.IsEmpty() && !H.ContainsByPredicate([this](const auto& C) { return C.Covers(CleansedPoint); });
    });
    Wait(TEXT("Survivors pursue and arm in proximity"), [this, Mites]
    {
        for (auto* M : Mites(Server))
            if (M->FindComponentByClass<UJTSCreatureTacticsComponent>()->Posture == EJTSCreaturePosture::Warning)
            {
                B1Health = Guest->GetHealthComponent()->GetHealth();
                Mark = Server->GetTimeSeconds();
                return true;
            }
        return false;
    });
    Wait(TEXT("Fuse expires and explosion damages the nearby player"), [this, Mites]
    {
        return Mites(Server).Num() < 2 && Guest->GetHealthComponent()->GetHealth() < B1Health
            && Server->GetTimeSeconds() >= Mark + .4;
    });
    Act(TEXT("Exit the room together"), Leave);
    Wait(TEXT("No remaining summons, fields or movement penalties on either side"), [this, Synced, Mites, Rules, Scale]
    {
        return Synced(A::IdleDormant) && Mites(Server).IsEmpty() && Mites(Client).IsEmpty()
            && Rules(ClientBoss)->GetHazards().IsEmpty() && Rules(Encounter->ActiveBoss)->GetHazards().IsEmpty()
            && Scale(Peer) == 1 && Scale(Host) == 1;
    });
    Act(TEXT("Reenter alone while the other connected player stays outside BR"), [this, Position]
    {
        Position(Host, 990, 0);
        Encounter->ActiveBoss->TakeDamage(10, FDamageEvent(), Host->GetController(), Host);
    });
    Wait(TEXT("One participant gets exactly one whip even with two connected clients"), [this, Synced, Rules]
    {
        if (!Synced(A::LightningWhip) || Rules(ClientBoss)->GetHazards().Num() != 1) return false;
        Test.TestTrue(TEXT("No second lock"), ClientBoss->Combat->GetSecondAim().IsZero());
        return true;
    }, 24);
    Wait(TEXT("Single-player brood count with a live electric trace"), [this, Mites, Rules]
    {
        return Mites(Server).Num() == 2 && Mites(Client).Num() == 2 && Rules(ClientBoss)->GetHazards().Num() == 1
            && Rules(Encounter->ActiveBoss)->GetHazards().Num() == 1;
    });
    Act(TEXT("Withdraw before the electric trace or summons expire"), Leave);
    Wait(TEXT("Reset actively removes the trace and living mites on both peers"), [this, Mites, Synced, Rules, Scale]
    {
        return Synced(A::IdleDormant) && Mites(Server).IsEmpty() && Mites(Client).IsEmpty()
            && Rules(Encounter->ActiveBoss)->GetHazards().IsEmpty() && Rules(ClientBoss)->GetHazards().IsEmpty()
            && Scale(Host) == 1 && Scale(Peer) == 1;
    });
}

void FMarsMVPFlow::QueueStasisP2()
{
    using A = EJTSBossAction;
    using R = UJTSBossStasisCombatComponent;
    const auto Rules = [](AJTSPlanetBoss* B) { return B->FindComponentByClass<R>(); };
    const auto Lit = [](AJTSPlanetBoss* B, float Value)
    {
        auto* Mat = Cast<UMaterialInstanceDynamic>(B->Mesh->GetMaterial(0));
        return Mat && Mat->K2_GetScalarParameterValue(TEXT("Phase2")) == Value;
    };
    const auto Synced = [this](A Action)
    {
        for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            auto* Anim = B->Mesh->GetSingleNodeInstance();
            if (B->Combat->GetAction() != Action || !Anim || !Anim->GetCurrentAsset()
                || Anim->GetCurrentAsset() != B->Animations.FindRef(Action).Get()) return false;
        }
        return true;
    };
    const auto Mites = [](UWorld* World)
    {
        TArray<AJTSPlanetSurfaceCreature*> Result;
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(World); It; ++It)
            if (It->IsAlive() && It->FindComponentByClass<UJTSCreatureTacticsComponent>()->Tactic == EJTSCreatureTactic::GlowMite)
                Result.Add(*It);
        return Result;
    };
    const auto Shoot = [this](FName Part, float Amount, float Expected)
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        TInlineComponentArray<UBoxComponent*> Bodies(Boss);
        for (auto* Body : Bodies)
        {
            if (Body->GetAttachSocketName() != Part) continue;
            FHitResult Hit(Boss, Body, Body->GetComponentLocation(), Boss->GetActorRightVector());
            const float Before = Boss->Health->GetHealth();
            UGameplayStatics::ApplyPointDamage(Boss, Amount, -Boss->GetActorRightVector(), Hit, Host->GetController(), Host, nullptr);
            Test.TestEqual(*Part.ToString(), Before - Boss->Health->GetHealth(), Expected, .005f);
            return;
        }
        Test.AddError(TEXT("Missing moving zone ") + Part.ToString());
    };
    const auto Position = [this](AJTSCharacter* P, double X, double Y)
    {
        Place(P, AttackFrame.TransformPosition(FVector(X, Y, 103)), AttackFrame.GetLocation());
    };
    const auto Leave = [this]
    {
        Place(Host, VaultOutside, VaultInside);
        Place(Guest, VaultOutside - Vault->GetActorRightVector() * 150, VaultInside);
    };
    const auto Reset = [this, Rules, Mites, Synced, Lit]
    {
        if (!Synced(A::IdleDormant) || !Mites(Server).IsEmpty() || !Mites(Client).IsEmpty()
            || ClientBoss->Health->GetHealth() != 1500.f || Rules(ClientBoss)->IsPhaseTwo()) return false;
        for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            Test.TestTrue(TEXT("P1 appearance and phase"), Lit(B, 0) && !Rules(B)->IsPhaseTwo());
            Test.TestTrue(TEXT("All fields removed"), Rules(B)->GetCrystals().IsEmpty() && Rules(B)->GetHazards().IsEmpty());
            Test.TestEqual(TEXT("Health restored"), B->Health->GetHealth(), 1500.f);
            Test.TestEqual(TEXT("P1 speed"), B->Combat->WalkSpeed, 190.f);
            Test.TestTrue(TEXT("P1 attacks restored"), !B->Combat->Attacks.Contains(A::ChainVortex) && B->Combat->Attacks.Contains(A::ScissorSweep));
            Test.TestTrue(TEXT("Return to spawn"), B->GetActorLocation().Equals(BossHome.GetLocation(), 1.));
            Test.TestTrue(TEXT("Collar attached"), B->FindComponentByClass<UJTSBossStasisPresentationComponent>()->GetAttachParent() == B->Mesh);
        }
        return true;
    };
    Act(TEXT("Threshold hit during wake, followed by two same-frame hits at 0.2x"), [this, Position, Shoot]
    {
        AttackFrame = BossHome;
        for (auto* Player : {Host, Guest})
        {
            Player->GetHealthComponent()->SetInvulnerable(false);
            Player->GetHealthComponent()->SetMaxHealth(100, true);
        }
        for (TActorIterator<AStaticMeshActor> It(Server); It; ++It)
        {
            if (!It->ActorHasTag(TEXT("BR_ReinforcedPillar"))) continue;
            const FVector Up = BossHome.GetUnitAxis(EAxis::Z);
            const FVector Axis = FVector::VectorPlaneProject(It->GetActorLocation() - BossHome.GetLocation(), Up).GetSafeNormal();
            Place(Host, BossHome.GetLocation() + Axis * 1510 + Up * 103, BossHome.GetLocation());
            break;
        }
        Position(Guest, 715, -285);
        if (bPresenceAudit) BossCamera(BossHome, FVector(1375, -1140, 570), FVector(145, -45, 244), 63);
        else BossCamera(BossHome, FVector(655, -1100, 467), FVector(-4, 0, 150), 53);
        auto* B = Encounter->ActiveBoss.Get();
        Shoot(TEXT("Fore"), 937.5f, 750);
        Test.TestEqual(TEXT("Immediately interrupted wake"), B->Combat->GetAction(), A::Phase2Transform);
        Mark = B->Combat->GetActionStart();
        Shoot(TEXT("Ring"), 20, 4);
        Shoot(TEXT("Fore"), 100, 20);
        Test.TestEqual(TEXT("No second phase restart"), B->Combat->GetActionStart(), Mark);
        for (int32 I = 1; I <= 4; ++I)
            Test.TestEqual(TEXT("Ring threshold by participants"), R::AnchorThreshold(I), 30.f + I * 55);
    });
    Wait(TEXT("Pressure builds at the waist before rupture"), [this, Synced]
    {
        if (!Synced(A::Phase2Transform) || Encounter->ActiveBoss->Combat->GetActionElapsed() < .81f) return false;
        for (auto* Peer : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            auto* Mat = CastChecked<UMaterialInstanceDynamic>(Peer->Mesh->GetMaterial(0));
            const auto* FX = Peer->FindComponentByClass<UJTSBossStasisPresentationComponent>();
            Test.TestTrue(TEXT("Molt systems assigned"), FX->PressureLeaks && FX->Inflow && FX->ShatterBurst
                && FX->RimeFront && FX->RimeAfterglow && FX->ChainEnergizedArc);
            Test.TestTrue(TEXT("Seam pressure rising"), Mat->K2_GetScalarParameterValue(TEXT("SeamPressure")) > .2f);
        }
        return true;
    }, 25);
    Wait(TEXT("Rupture hits the exposed guest once at 1.1 s and spares the covered host"), [this, Rules]
    {
        auto* B = Encounter->ActiveBoss.Get();
        const float T = B->Combat->GetActionElapsed();
        const float HP = Guest->GetHealthComponent()->GetHealth();
        if (T < R::RuptureSeconds) Test.TestEqual(TEXT("No premature burst"), HP, 100.f);
        if (HP == 100) return false;
        Test.TestTrue(TEXT("First combat update at rupture"), T >= R::RuptureSeconds && T < 1.23f);
        Test.TestEqual(TEXT("Burst damage"), HP, 97.25f, .01f);
        Test.TestTrue(TEXT("Pillar inside wave blocked damage"), Host->GetHealthComponent()->GetHealth() == 100
            && FVector::Dist(Host->GetActorLocation(), B->GetActorLocation()) < Rules(B)->RuptureRadius());
        Test.AddInfo(FString::Printf(TEXT("BR rupture %.3fs HP %.2f covered %.2f"), T, HP, Host->GetHealthComponent()->GetHealth()));
        return true;
    });
    Wait(TEXT("Replicated radial launch and 40 percent frost"), [this]
    {
        const auto Speed = [](AJTSCharacter* P) { return CastChecked<UJTSCharacterMovementComponent>(P->GetCharacterMovement())->GetEncounterSpeedScale(); };
        if (Peer->GetHealthComponent()->GetHealth() > 97.26f || !FMath::IsNearlyEqual(Speed(Peer), .6f)) return false;
        const FVector V = BossHome.InverseTransformVectorNoScale(Guest->GetVelocity());
        if (V.X <= 100) return false;
        Test.TestTrue(TEXT("Server pushes outward, cover blocks slow"), V.Y < 0 && Speed(Host) == 1 && FMath::IsNearlyEqual(Speed(Guest), .6f));
        Test.AddInfo(FString::Printf(TEXT("BR launch %s, remote speed %.2f"), *V.ToString(), Speed(Peer)));
        return true;
    });
    Wait(TEXT("Both peers propagate the pulse from waist to shell"), [this, Synced]
    {
        if (!Synced(A::Phase2Transform) || Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.435f) return false;
        for (auto* Peer : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            const float Phase = CastChecked<UMaterialInstanceDynamic>(Peer->Mesh->GetMaterial(0))->K2_GetScalarParameterValue(TEXT("Phase2"));
            Test.TestTrue(TEXT("Pulse in flight"), Phase > .01f && Phase < 1);
        }
        CaptureBoss(TEXT("v3_p2_burst_damage.png"));
        if (FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit")))
        {
            CaptureBoss(TEXT("v2_p2_transform_burst.png"));
            BossCamera(BossHome, FVector(1030, -682, 358), FVector(-18, -78, 148), 55.5f);
        }
        return true;
    });
    Wait(TEXT("Synchronized 3.5 s transform with cracked shell and energized chains"), [this, Synced, Lit]
    {
        if (!Synced(A::Phase2Transform) || !Lit(ClientBoss, 1) || !Lit(Encounter->ActiveBoss, 1)
            || Encounter->ActiveBoss->Combat->GetActionElapsed() < 2.14f || ClientBoss->Health->GetHealth() != 726) return false;
        Test.TestEqual(TEXT("Transform duration"), ClientBoss->Combat->GetActionDuration(), 3.5f);
        if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 2.78f) return false;
        for (auto* Peer : {Encounter->ActiveBoss.Get(), ClientBoss})
        {
            const auto* FX = Peer->FindComponentByClass<UJTSBossStasisPresentationComponent>();
            Test.TestEqual(TEXT("Full chain power"), CastChecked<UMaterialInstanceDynamic>(Peer->Mesh->GetMaterial(0))
                ->K2_GetScalarParameterValue(TEXT("ChainCharge")), 1.f);
            if (FApp::CanEverRender() && !FParse::Param(FCommandLine::Get(), TEXT("nullrhi")))
            {
                TInlineComponentArray<UNiagaraComponent*> Active(Peer);
                for (auto Bone : FX->ArcBones)
                    Test.TestTrue(TEXT("Energized fork follows live chain bone"), Active.ContainsByPredicate([Bone, FX](const auto* C)
                    { return C->GetAsset() == FX->ChainEnergizedArc && C->GetAttachSocketName() == Bone && C->IsActive(); }));
            }
        }
        if (FParse::Param(FCommandLine::Get(), TEXT("BRMoltAudit"))) CaptureBoss(TEXT("v2_p2_metamorphosis_settled.png"));
        CaptureBoss(TEXT("step4_p2_transition.png"));
        return true;
    }, 25);
    Wait(TEXT("Two seconds of frost then full speed without a second hit"), [this]
    {
        const float T = Encounter->ActiveBoss->Combat->GetActionElapsed();
        const auto Speed = [](AJTSCharacter* P) { return CastChecked<UJTSCharacterMovementComponent>(P->GetCharacterMovement())->GetEncounterSpeedScale(); };
        if (T < 3.09f) Test.TestEqual(TEXT("Still frosted"), Speed(Guest), .6f, .001f);
        if (Speed(Peer) < 1 || Speed(Guest) < 1) return false;
        Test.TestTrue(TEXT("Two-second frost"), T > 3.09f && T < 3.38f);
        Test.TestEqual(TEXT("Exactly one burst"), Guest->GetHealthComponent()->GetHealth(), 97.25f, .01f);
        Guest->GetHealthComponent()->Heal(100);
        return true;
    });
    Act(TEXT("Approach the pillar from the open side before taking cover"), [this, Position]
    {
        for (TActorIterator<AStaticMeshActor> It(Server); It; ++It)
        {
            if (!It->ActorHasTag(TEXT("BR_ReinforcedPillar"))) continue;
            const FVector Up = BossHome.GetUnitAxis(EAxis::Z);
            const FVector Forward = FVector::VectorPlaneProject(It->GetActorLocation() - BossHome.GetLocation(), Up).GetSafeNormal();
            AttackFrame = FTransform(FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(), BossHome.GetLocation() + Forward * 665);
            Encounter->ActiveBoss->SetActorTransform(AttackFrame);
            // Keep the enlarged sling sweep clear of the pillar until vortex commits.
            Position(Host, 565, -585);
            Position(Guest, 300, 865);
            BossCamera(AttackFrame, FVector(718, -981, 628), FVector(90, -95, 93), 64);
            return;
        }
        Test.AddError(TEXT("Missing physical pillar"));
    });
    Wait(TEXT("Vortex starts after the full transition on both peers"), [this, Synced, Rules, Shoot, Position]
    {
        if (!Synced(A::ChainVortex)) return false;
        auto* B = Encounter->ActiveBoss.Get();
        Test.TestTrue(TEXT("No early P2"), B->Combat->GetActionStart() >= Mark + 3.5);
        for (auto* PeerBoss : {B, ClientBoss})
        {
            Test.TestTrue(TEXT("Phase switch"), Rules(PeerBoss)->IsPhaseTwo());
            Test.TestEqual(TEXT("Walk speed +20%"), PeerBoss->Combat->WalkSpeed, 228.f);
            Test.TestEqual(TEXT("Seven phase attacks"), PeerBoss->Combat->Attacks.Num(), 7);
        }
        Test.TestTrue(TEXT("Vortex starts before a sling"), FVector::Dist(B->GetActorLocation(), AttackFrame.GetLocation()) < 2);
        Position(Host, 875, 0);
        const FVector Exposed = B->GetActorTransform().TransformPosition(FVector(640, -178, 103));
        Place(Guest, Exposed, B->GetActorLocation());
        if (bSkillAudit) BossCamera(AttackFrame, FVector(265,-1220,506), FVector(163,0,126), 55);
        else BossCamera(B->GetActorTransform(), FVector(1250, -85, 512), FVector(15, -81, 96), 58);
        Test.TestEqual(TEXT("Followup rate +20%"), Rules(B)->GetPause(), 1.4f / 1.2f);
        Shoot(TEXT("Fore"), 20, 23);
        Shoot(TEXT("Ring"), 20, 23);
        return true;
    });
    for (int32 Side = 0; Side < 2; ++Side)
    {
        Wait(TEXT("Low alternating sweep, opposite chain dragging"), [this, Synced, Side]
        {
            auto* B = Encounter->ActiveBoss.Get();
            if (!Synced(A::ChainVortex) || B->Combat->GetActionElapsed() < 1.64f + Side * R::RightSweepDelay) return false;
            for (auto* PeerBoss : {B, ClientBoss})
            {
                if (FApp::CanEverRender())
                {
                    const auto* View = PeerBoss->FindComponentByClass<UJTSBossStasisPresentationComponent>();
                    TInlineComponentArray<UNiagaraComponent*> FX(PeerBoss);
                    Test.TestTrue(TEXT("Ribbon follows the driven chain tip"), View && View->ChainTips.IsValidIndex(Side)
                        && FX.ContainsByPredicate([View, Side](const UNiagaraComponent* Part)
                        {
                            return Part->GetAsset() == View->ChainWhipRibbon && Part->IsActive()
                                && Part->GetAttachSocketName() == View->ChainTips[Side];
                        }));
                }
                const auto Height = [PeerBoss](FName Tip)
                {
                    return (PeerBoss->Mesh->GetSocketLocation(Tip) - PeerBoss->GetActorLocation()) | PeerBoss->GetActorUpVector();
                };
                Test.TestTrue(TEXT("Idle chain at floor"), Height(Side ? TEXT("Socket_ChainTip_L") : TEXT("Socket_ChainTip_R")) < 36);
                Test.TestTrue(TEXT("Driven chain lifts"), Height(Side ? TEXT("Socket_ChainTip_R") : TEXT("Socket_ChainTip_L")) > 42);
            }
            CheckBRFloor();
            if (!Side) CaptureBoss(TEXT("v2_p1_whip_sweep_physics.png"));
            if (bSkillAudit && !Side) CaptureBoss(TEXT("v2p3/v2_p3_sweep.png"));
            return true;
        });
        if (bSkillAudit && !Side)
            Wait(TEXT("Capture pillar contact during the first sweep"), [this]
            {
                if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.99f) return false;
                CaptureBoss(TEXT("v2_p3_chain_sweep_pillar_spark.png"));
                return true;
            });
        Wait(TEXT("Each sweep hits once in the open and stops at a reinforced pillar"), [this, Side, Synced]
        {
            auto* B = Encounter->ActiveBoss.Get();
            if (!Synced(A::ChainVortex) || B->Combat->GetActionElapsed() < 2.12f + Side * R::RightSweepDelay) return false;
            const auto& Attack = B->Combat->Attacks.FindChecked(A::ChainVortex);
            Test.TestEqual(TEXT("Covered host"), Host->GetHealthComponent()->GetHealth(), 100.f);
            Test.TestEqual(TEXT("One contact per chain"), Guest->GetHealthComponent()->GetHealth(), 100.f - (Side + 1) * Attack.Damage, .01f);
            Test.TestTrue(TEXT("Planted feet"), FVector::Dist(B->GetActorLocation(), AttackFrame.GetLocation()) < 2);
            return true;
        });
    }
    Wait(TEXT("Line up two diagonal cuts between the physical pillars"), [this, Position]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (B->Combat->GetAction() != A::ChainVortex || B->Combat->GetActionElapsed() < 3.85f) return false;
        CheckBRFloor();
        Test.TestEqual(TEXT("Still protected"), Host->GetHealthComponent()->GetHealth(), 100.f);
        const FVector Up = BossHome.GetUnitAxis(EAxis::Z);
        const FVector Axis = AttackFrame.GetUnitAxis(EAxis::X).RotateAngleAxis(60., Up);
        AttackFrame = FTransform(FRotationMatrix::MakeFromXZ(Axis, Up).ToQuat(), BossHome.GetLocation());
        B->SetActorTransform(AttackFrame);
        Position(Host, 738, 0);
        Position(Guest, 1005, 930);
        if (bPresenceAudit) BossCamera(AttackFrame, FVector(1510,-930,805), FVector(405,0,106), 67);
        else if (bSkillAudit) BossCamera(AttackFrame, FVector(1410,-835,660), FVector(365,0,82), 55);
        return true;
    });
    Wait(TEXT("Left and right cuts land separately before cross impact"), [this, Synced]
    {
        if (!Synced(A::CrossCombo) || Encounter->ActiveBoss->Combat->GetActionElapsed() < 1.74f) return false;
        Test.TestEqual(TEXT("Two slashes"), Host->GetHealthComponent()->GetHealth(), 97.1f, .01f);
        return true;
    });
    Wait(TEXT("Third hit pins both chains and sends three waves on both peers"), [this, Position, Synced]
    {
        auto* Boss = Encounter->ActiveBoss.Get();
        if (!Synced(A::CrossCombo) || Boss->Combat->GetActionElapsed() < 2.43f) return false;
        for (auto* B : {Boss, ClientBoss})
        {
            const auto* View = B->FindComponentByClass<UJTSBossStasisPresentationComponent>();
            if (!View || !View->CrossLightningWave) return false;
            TInlineComponentArray<UNiagaraComponent*> Parts(B);
            const int32 Waves = Algo::CountIf(Parts, [View](const UNiagaraComponent* FX)
            {
                return FX->GetAsset() == View->CrossLightningWave && FX->IsActive();
            });
            if (FApp::CanEverRender() && Waves != 3) return false;
        }
        Test.TestEqual(TEXT("Third hit"), Host->GetHealthComponent()->GetHealth(), 94.925f, .01f);
        Test.TestTrue(TEXT("Vulnerable during 2.2 s pin"), Boss->Combat->IsVulnerable()
            && FMath::IsNearlyEqual(Boss->Combat->GetActionDuration(), 4.42f));
        Position(Host, 990, 0);
        Position(Guest, 866, 480);
        // Remove passive regeneration from the jump comparison.
        Guest->GetHealthComponent()->Heal(100);
        B1Health = Guest->GetHealthComponent()->GetHealth();
        return true;
    });
    Wait(TEXT("Jump the right wave while the host stays on the ground"), [this]
    {
        if (Encounter->ActiveBoss->Combat->GetActionElapsed() < 3.05f) return false;
        CaptureBoss(TEXT("v3_clean_floor_skills.png"));
        if (bSkillAudit) CaptureBoss(TEXT("v2_p3_cross_waves_rain_vfx.png"));
        Test.TestEqual(TEXT("No early shock"), Host->GetHealthComponent()->GetHealth(), 94.925f, .01f);
        Guest->GetCharacterMovement()->AddImpulse(AttackFrame.GetUnitAxis(EAxis::Z) * 505, true);
        return true;
    });
    Wait(TEXT("A grounded hit, a clean jump, and the stable recovery window"), [this, Synced, Position]
    {
        if (!Synced(A::CrossCombo) || Encounter->ActiveBoss->Combat->GetActionElapsed() < 4.19f) return false;
        Test.TestEqual(TEXT("Central wave hit once"), Host->GetHealthComponent()->GetHealth(), 93.475f, .01f);
        Test.TestEqual(TEXT("Jump avoids adjacent wave"), Guest->GetHealthComponent()->GetHealth(), B1Health);
        Position(Host, 755, 0);
        Position(Guest, 820, -340);
        return true;
    });
    Wait(TEXT("Both peers play rain windup before targets are marked"), [this, Synced, Position]
    {
        if (!Synced(A::CrystalRain)) return false;
        if (bSkillAudit) BossCamera(AttackFrame, FVector(1310,-826,944), FVector(274,-85,186), 68);
        Position(Host, -165, 267);
        B1Health = Host->GetHealthComponent()->GetHealth();
        return true;
    });
    Wait(TEXT("Five projectile paths and the one-second landing warning replicate"), [this, Rules]
    {
        const auto& C = Rules(Encounter->ActiveBoss)->GetCrystals();
        const auto& Remote = Rules(ClientBoss)->GetCrystals();
        if (C.Num() != 5 || Remote.Num() != 5) return false;
        Test.TestTrue(TEXT("Landing time shared"), C[0].ImpactTime > Server->GetTimeSeconds() + .55
            && C[0].ImpactTime == Remote[0].ImpactTime && C[0].Ground.Equals(Remote[0].Ground, 1));
        Test.TestEqual(TEXT("No early poison"), Host->GetHealthComponent()->GetHealth(), B1Health);
        Test.TestEqual(TEXT("Fog radius"), Remote[0].Radius, 220.f);
        Mark = C[0].ImpactTime;
        return true;
    });
    if (bSkillAudit)
        Wait(TEXT("Record live salvo"), [this]
        {
            if (Server->GetTimeSeconds() < Mark - .29) return false;
            CaptureBoss(TEXT("v2p3/v2_p3_rain.png"));
            return true;
        });
    Wait(TEXT("Persistent poison damages after impact"), [this, Position]
    {
        if (Server->GetTimeSeconds() <= Mark || Host->GetHealthComponent()->GetHealth() >= B1Health) return false;
        Position(Host, 735, 0);
        Position(Guest, 810, -425);
        return true;
    });
    Wait(TEXT("P2 brood keeps the two-player wave and the one-second cue"), [this, Synced, Mites]
    {
        if (!Synced(A::BroodSpawn) || Mites(Server).Num() != 3 || Mites(Client).Num() != 3) return false;
        Test.TestEqual(TEXT("P2 brood windup"), ClientBoss->Combat->Attacks.FindChecked(A::BroodSpawn).Windup, 1.f);
        return true;
    });
    Wait(TEXT("Killing a landed mite clears only nearby live fog"), [this, Rules, Mites, Position]
    {
        const auto& C = Rules(Encounter->ActiveBoss)->GetCrystals();
        if (C.Num() != 5) return false;
        for (auto* M : Mites(Server))
        {
            const FVector Point = M->GetActorLocation();
            if (AttackFrame.InverseTransformPosition(Point).Z > 6 || !C.ContainsByPredicate([&](const auto& H)
                { return FVector::Dist(Point, H.Ground) < 345; })) continue;
            UGameplayStatics::ApplyDamage(M, 35, Host->GetController(), Host, nullptr);
            Test.TestTrue(TEXT("Pulse radius 350 cm"), !C.IsEmpty() && C.Num() < 5
                && !C.ContainsByPredicate([&](const auto& H) { return FVector::Dist(Point, H.Ground) < 345; }));
            Position(Host, 1060, 0);
            Position(Guest, 1280, -420);
            BossCamera(AttackFrame, FVector(370, -1350, 710), FVector(110, 0, 100), 73);
            return true;
        }
        return false;
    });
    Wait(TEXT("The cleared patch replicates while other clouds persist"), [this, Rules]
    {
        const auto& Fog = Rules(ClientBoss)->GetCrystals();
        if (FApp::CanEverRender())
            for (auto* B : {Encounter->ActiveBoss.Get(), ClientBoss})
            {
                const auto* V = B->FindComponentByClass<UJTSBossStasisPresentationComponent>();
                TInlineComponentArray<UNiagaraComponent*> Parts(B);
                if (!V || Algo::CountIf(Parts, [V](const UNiagaraComponent* FX)
                    { return FX->GetAsset() == V->ToxicSporeFog && FX->IsActive(); }) != Rules(B)->GetCrystals().Num()) return false;
            }
        return Fog.Num() > 0 && Fog.Num() < 5 && Fog.Num() == Rules(Encounter->ActiveBoss)->GetCrystals().Num();
    });
    Wait(TEXT("Fog expires independently of the new brood recovery"), [this, Rules]
    {
        if (!Rules(ClientBoss)->GetCrystals().IsEmpty()) return false;
        Test.TestEqual(TEXT("Fog lifetime"), Server->GetTimeSeconds() - Mark, 5., .35);
        return true;
    });
    Wait(TEXT("Observation holds both peers in idle after the body slam"), [this, Synced]
    {
        auto* C = Encounter->ActiveBoss->Combat.Get();
        if (!Synced(A::Idle) || C->GetActionElapsed() < 1.24f) return false;
        Test.TestTrue(TEXT("No movement during brood observation"), Encounter->ActiveBoss->GetActorLocation().Equals(AttackFrame.GetLocation(), 2));
        return true;
    });
    Wait(TEXT("Client sees a taut tether to an actual pillar"), [this, Rules, Synced, Shoot]
    {
        auto* B = Encounter->ActiveBoss.Get();
        auto* C = B->Combat.Get();
        if (!Synced(A::AnchorSlingshot) || C->GetActionElapsed() < .61f) return false;
        const auto& Fog = Rules(ClientBoss)->GetCrystals();
        Test.TestTrue(TEXT("No lingering poison"), Fog.IsEmpty() && Rules(B)->GetCrystals().IsEmpty());
        FHitResult Hit;
        const FVector Start = B->Mesh->GetSocketLocation(Rules(B)->WaistSocket);
        const FVector End = C->GetSecondAim();
        Test.TestTrue(TEXT("Same pillar on both peers"), !End.IsZero() && End.Equals(ClientBoss->Combat->GetSecondAim(), 1.)
            && Server->LineTraceSingleByObjectType(Hit, Start, End + (End - Start).GetSafeNormal() * 25,
                FCollisionObjectQueryParams(ECC_WorldStatic)) && Hit.GetActor() && Hit.GetActor()->ActorHasTag(Rules(B)->PillarTag));
        if (FApp::CanEverRender())
            for (auto* Owner : {B, ClientBoss})
            {
                const auto* V = Owner->FindComponentByClass<UJTSBossStasisPresentationComponent>();
                TInlineComponentArray<UNiagaraComponent*> Parts(Owner);
                Test.TestTrue(TEXT("Live anchor beam on both peers"), V && Parts.ContainsByPredicate([V](const UNiagaraComponent* FX)
                    { return FX->GetAsset() == V->AnchorBeam && FX->IsActive(); }));
            }
        CaptureBoss(TEXT("step4_p2_rain_slingshot.png"));
        Shoot(TEXT("Fore"), 70, 80.5f);
        Shoot(TEXT("Ring"), 120, 138);
        Test.TestEqual(TEXT("Only waist damage counts, 138 < 140"), C->GetAction(), A::AnchorSlingshot);
        Shoot(TEXT("Ring"), 4, 4.6f);
        Test.TestEqual(TEXT("142.6 interrupts"), C->GetAction(), A::Stagger);
        return true;
    });
    Wait(TEXT("Both peers enter synchronized 5 s overload"), [this, Synced, Shoot, Rules]
    {
        if (!Synced(A::Stagger) || !Rules(ClientBoss)->GetCrystals().IsEmpty()) return false;
        Test.TestEqual(TEXT("Overload duration"), ClientBoss->Combat->GetActionDuration(), 5.f);
        Shoot(TEXT("Fore"), 20, 32);
        Shoot(TEXT("Ring"), 20, 32);
        Mark = Encounter->ActiveBoss->Combat->GetActionStart();
        return true;
    });
    Wait(TEXT("Both peers recover after five seconds, neither lunges"), [this, Synced]
    {
        if (!Synced(A::Idle)) return false;
        Test.TestEqual(TEXT("Stagger elapsed"), Server->GetTimeSeconds() - Mark, 5., .35);
        Test.TestTrue(TEXT("Interrupt cancels movement"), Encounter->ActiveBoss->GetActorLocation().Equals(AttackFrame.GetLocation(), 2));
        return true;
    });
    Act(TEXT("All players withdraw from P2"), Leave);
    Wait(TEXT("Full P1 appearance, health, collar, movement, cooldown and field reset on both peers"), Reset);
    Act(TEXT("Restart at long range and try to burst through transition"), [this, Position, Shoot]
    {
        Encounter->ActiveBoss->SetActorTransform(AttackFrame);
        Position(Host, 1350, 0);
        Position(Guest, 1550, 415);
        Shoot(TEXT("Fore"), 2000, 750);
    });
    Wait(TEXT("Close to mid range after the long-range rain is committed"), [this, Synced, Position, Rules]
    {
        if (!Synced(A::CrystalRain) || Rules(ClientBoss)->GetCrystals().Num() != 5) return false;
        Position(Host, 740, 0);
        Position(Guest, 815, -415);
        return true;
    });
    Wait(TEXT("The exposed P2 pouches remain interruptible"), [this, Shoot, Synced, Position]
    {
        if (!Synced(A::BroodSpawn) || Encounter->ActiveBoss->Combat->GetActionElapsed() < .15f) return false;
        Shoot(TEXT("Brood05"), 40, 52);
        Test.TestEqual(TEXT("Pouch interrupt"), Encounter->ActiveBoss->Combat->GetAction(), A::Idle);
        Position(Host, 1350, 0);
        Position(Guest, 1550, 415);
        return true;
    }, 24);
    Wait(TEXT("Record the locked origin after pursuit and before launch"), [this, Synced]
    {
        auto* B = Encounter->ActiveBoss.Get();
        if (!Synced(A::AnchorSlingshot)) return false;
        Test.TestTrue(TEXT("Pursuit closes the gap before locking"),
            AttackFrame.InverseTransformPosition(B->GetActorLocation()).X > 100 && B->Combat->GetActionElapsed() < 1.2f);
        AttackFrame = B->GetActorTransform();
        return true;
    });
    Wait(TEXT("Uninterrupted sling accelerates to 15.5 m/s on the locked path"), [this, Mites, Synced]
    {
        auto* B = Encounter->ActiveBoss.Get();
        const float T = B->Combat->GetActionElapsed() - 1.2f;
        if (!Synced(A::AnchorSlingshot) || T < .29f) return false;
        Test.TestTrue(TEXT("No interrupted brood"), Mites(Server).IsEmpty() && Mites(Client).IsEmpty());
        Test.TestEqual(TEXT("Travel during sling"), AttackFrame.InverseTransformPosition(B->GetActorLocation()).X, double(T * 1550), 115.);
        B1Health = Guest->GetHealthComponent()->GetHealth();
        return true;
    });
    Wait(TEXT("The other whip hits a guest outside the dash lane, with live fog remaining"), [this, Rules, Synced]
    {
        if (!Synced(A::AnchorSlingshot) || Encounter->ActiveBoss->Combat->GetActionElapsed() < 2.18f) return false;
        Test.TestTrue(TEXT("Finishing sweep"), Guest->GetHealthComponent()->GetHealth() < B1Health - 1.5f);
        Test.TestTrue(TEXT("Live fog before retreat"), !Rules(ClientBoss)->GetCrystals().IsEmpty());
        return true;
    });
    Act(TEXT("Both players leave during live poison"), Leave);
    Wait(TEXT("Retreat clears active P2 fields and restores dormant P1"), Reset);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsStasisMeleeTest, "JTS.Mars.BossEncounter.StasisMelee",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)
bool FJTSMarsStasisMeleeTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::StasisMelee);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsStasisFullLoopTest, "JTS.Mars.BossEncounter.StasisFullLoop",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FJTSMarsStasisFullLoopTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::StasisFullLoop);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsStasisP1Test, "JTS.Mars.BossEncounter.StasisP1",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FJTSMarsStasisP1Test::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::StasisP1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsStasisDeathTest, "JTS.Mars.BossEncounter.StasisDeath",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FJTSMarsStasisDeathTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::StasisDeath);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsStasisP2Test, "JTS.Mars.BossEncounter.StasisP2",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter | EAutomationTestFlags::NonNullRHI)

bool FJTSMarsStasisP2Test::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::StasisP2);
}

bool FJTSMarsTuantuanRetreatTest::RunTest(const FString&)
{
    return StartMarsMVPFlow(*this, EMarsMVPScenario::TuantuanRetreat);
}
#endif
