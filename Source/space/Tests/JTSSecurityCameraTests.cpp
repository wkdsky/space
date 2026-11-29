#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "FileHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "Misc/ScopeExit.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSSecurityCameraTrackerComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/World/JTSBreakableObstacle.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
constexpr TCHAR SpaceWorldMap[] = TEXT("/Game/Space/Maps/L_SpaceWorld");

AActor* FindCameraTestActor(UWorld* World, const TCHAR* Label)
{
    for (TActorIterator<AActor> It(World); It; ++It)
    {
        if (It->GetActorLabel() == Label)
        {
            return *It;
        }
    }
    return nullptr;
}

class FHubCameraReplicationPIE final : public IAutomationLatentCommand
{
public:
    explicit FHubCameraReplicationPIE(FAutomationTestBase& InTest) : Test(InTest) {}

    bool Update() override
    {
        if (!Settings)
        {
            Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            Settings->SetPlayNetMode(PIE_ListenServer);
            Settings->SetPlayNumberOfClients(2);
            Settings->SetRunUnderOneProcess(true);
            Settings->bLaunchSeparateServer = false;
            Settings->EnableGameSound = false;
            FRequestPlaySessionParams Request;
            Request.EditorPlaySettings = Settings.Get();
            Request.GlobalMapOverride = SpaceWorldMap;
            Request.GameModeOverride = AGameModeBase::StaticClass();
            Request.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Request);
            Deadline = FPlatformTime::Seconds() + 60.;
            return false;
        }
        if (Stage == EStage::Finish)
        {
            return GEditor->PlayWorld == nullptr;
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Listen-server camera test timed out at stage %d"), int32(Stage)));
            Finish();
            return false;
        }

        if (Stage == EStage::Connect)
        {
            StartTracking();
            return false;
        }

        if (Stage == EStage::Turn)
        {
            const double ClientTurn = ClientPivot->GetRelativeRotation().Quaternion().AngularDistance(Standby.Quaternion());
            const double TurnRequired = FMath::Acos(FVector::DotProduct(AimDirection, StandbyForward));
            bSawIntermediate |= ClientTurn > FMath::DegreesToRadians(1.) && ClientTurn < TurnRequired - FMath::DegreesToRadians(1.);
            if (ServerPivot->GetTrackedTarget() == Player
                && FVector::DotProduct(ServerPivot->GetForwardVector(), AimDirection) > .9999
                && FVector::DotProduct(ClientPivot->GetForwardVector(), ServerPivot->GetForwardVector()) > .9999)
            {
                Test.TestTrue(TEXT("The remote gimbal passed through intermediate angles"), bSawIntermediate);
                ServerCamera->Health->ApplyDamage(ServerCamera->Health->GetMaxHealth(), nullptr, nullptr);
                Stage = EStage::Shutdown;
            }
        }
        else if (ClientCamera->bPropBroken && !ClientCamera->BreakPresentationMesh->IsVisible())
        {
            Test.TestTrue(TEXT("The remote gimbal droops and shuts down with its bracket intact"),
                ClientPivot->GetRelativeRotation().Pitch < -65 && ClientCamera->Mesh->IsVisible());
            Finish();
        }
        return false;
    }

private:
    void StartTracking()
    {
        UWorld* Server = nullptr;
        UWorld* Client = nullptr;
        for (const FWorldContext& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World || Context.WorldType != EWorldType::PIE || !World->HasBegunPlay()) continue;
            if (World->GetNetMode() == NM_ListenServer) Server = World;
            if (World->GetNetMode() == NM_Client) Client = World;
        }
        if (!Server || !Client || !Client->GetFirstPlayerController()) return;
        auto* Controller = Server->GetFirstPlayerController();
        APawn* RemotePawn = nullptr;
        for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
        {
            if (auto* Remote = It->Get(); Remote && !Remote->IsLocalController()) RemotePawn = Remote->GetPawn();
        }
        ServerCamera = Cast<AJTSBreakableObstacle>(FindCameraTestActor(Server, TEXT("MC_Camera_Hub")));
        ClientCamera = Cast<AJTSBreakableObstacle>(FindCameraTestActor(Client, TEXT("MC_Camera_Hub")));
        const auto* Floor = FindCameraTestActor(Server, TEXT("MC_S22_Hub_Floor"));
        if (!Controller || !RemotePawn || !ServerCamera || !ClientCamera || !Floor) return;
        ServerPivot = ServerCamera->FindComponentByClass<UJTSSecurityCameraTrackerComponent>();
        ClientPivot = ClientCamera->FindComponentByClass<UJTSSecurityCameraTrackerComponent>();
        if (!ServerPivot || !ClientPivot || !ClientCamera->BreakPresentationMesh) return;

        const FTransform FloorFrame(Floor->GetActorQuat(), Floor->GetActorLocation() + Floor->GetActorUpVector() * 20);
        RemotePawn->SetActorLocation(FloorFrame.TransformPosition(FVector(-600, -350, 200)),
            false, nullptr, ETeleportType::TeleportPhysics);
        const FVector Target = FloorFrame.TransformPosition(FVector(0, 600, 150));
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Player = Server->SpawnActor<AJTSCharacter>(Target, Floor->GetActorRotation(), Spawn);
        if (!Test.TestNotNull(TEXT("Listen-server camera target"), Player)) { Finish(); return; }
        Controller->Possess(Player);
        Player->SetGameplayPlanet(Cast<AJTSPlanetAnchor>(ServerCamera->GetAttachParentActor()));
        Player->InitializePlanetFrame();
        Player->SetActorLocation(Player->GetActorLocation() + Target - Player->GetPawnViewLocation(),
            false, nullptr, ETeleportType::TeleportPhysics);
        Player->GetCharacterMovement()->DisableMovement();
        Player->GetCharacterMovement()->SetComponentTickEnabled(false);

        Standby = ClientPivot->GetRelativeRotation();
        StandbyForward = ClientPivot->GetForwardVector();
        AimDirection = (Target - ServerPivot->GetComponentLocation()).GetSafeNormal();
        Stage = EStage::Turn;
    }

    void Finish()
    {
        Stage = EStage::Finish;
        GEditor->RequestEndPlayMap();
    }

    enum class EStage { Connect, Turn, Shutdown, Finish };
    FAutomationTestBase& Test;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    EStage Stage = EStage::Connect;
    double Deadline = 0.;
    AJTSBreakableObstacle* ServerCamera = nullptr;
    AJTSBreakableObstacle* ClientCamera = nullptr;
    UJTSSecurityCameraTrackerComponent* ServerPivot = nullptr;
    UJTSSecurityCameraTrackerComponent* ClientPivot = nullptr;
    AJTSCharacter* Player = nullptr;
    FRotator Standby;
    FVector StandbyForward;
    FVector AimDirection;
    bool bSawIntermediate = false;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSHubCameraReplicationTest, "JTS.Mars.SecurityCamera.HubReplication",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSHubCameraReplicationTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FHubCameraReplicationPIE(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSSecurityCameraTrackingTest, "JTS.Mars.SecurityCamera.Tracking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSSecurityCameraTrackingTest::RunTest(const FString&)
{
    auto* GameInstance = NewObject<UGameInstance>(GEngine);
    GameInstance->InitializeStandalone();
    UWorld* World = GameInstance->GetWorld();
    const uint64 PreviousFrame = GFrameCounter;
    ON_SCOPE_EXIT
    {
        World->EndPlay(EEndPlayReason::Quit);
        GameInstance->Shutdown();
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
        GFrameCounter = PreviousFrame;
    };

    World->InitializeActorsForPlay(FURL());
    const FTransform MountFrame(FRotator(8, 20, 94), FVector(5000, 6000, 7000));
    const FRotator Standby(-10, 0, 0);
    auto* Prop = World->SpawnActor<AJTSBreakableObstacle>(MountFrame.GetLocation(), MountFrame.Rotator());
    Prop->bRequiresMiningTool = false;
    Prop->ShutdownSeconds = .3f;
    Prop->RefreshOnEntry = World->SpawnActor<AJTSInteriorZone>(MountFrame.TransformPosition(FVector(750, 0, 0)), MountFrame.Rotator());
    Prop->RefreshOnEntry->Bounds->SetBoxExtent(FVector(1000, 800, 700));

    auto* Pivot = NewObject<UJTSSecurityCameraTrackerComponent>(Prop);
    Prop->AddInstanceComponent(Pivot);
    Pivot->SetupAttachment(Prop->Mesh);
    Pivot->SetRelativeRotation(Standby);
    Pivot->RegisterComponent();

    auto* Head = NewObject<UStaticMeshComponent>(Prop);
    Prop->AddInstanceComponent(Head);
    Head->SetupAttachment(Pivot);
    Head->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    Head->RegisterComponent();
    Prop->BreakPresentationMesh = Head;

    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();

    const auto MoveEyes = [&MountFrame](AJTSCharacter* Player, const FVector& Position)
    {
        const FVector EyesOffset = Player->GetPawnViewLocation() - Player->GetActorLocation();
        Player->SetActorLocation(MountFrame.TransformPosition(Position) - EyesOffset, false, nullptr, ETeleportType::TeleportPhysics);
    };
    const auto AddPlayer = [&]()
    {
        FActorSpawnParameters Parameters;
        Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Player = World->SpawnActor<AJTSCharacter>(MountFrame.GetLocation(), FRotator::ZeroRotator, Parameters);
        World->SpawnActor<APlayerController>()->Possess(Player);
        Player->GetCharacterMovement()->DisableMovement();
        Player->GetCharacterMovement()->SetComponentTickEnabled(false);
        return Player;
    };
    const auto Advance = [World](float Seconds)
    {
        for (int32 Frame = 0; Frame < FMath::RoundToInt(Seconds * 60.f); ++Frame)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, 1.f / 60.f);
        }
    };

    // Spawn B first so controller ordering alone cannot pass the acquisition test.
    auto* B = AddPlayer();
    auto* A = AddPlayer();
    const FVector Outside(-800, 0, 0);
    const FVector PointA(850, -255, -160);
    const FVector PointB(760, 300, -270);
    MoveEyes(A, Outside);
    MoveEyes(B, Outside + FVector(0, 200, 0));
    Advance(.6f);
    TestTrue(TEXT("Players behind a tilted mount leave the pivot at standby"),
        !Pivot->GetTrackedTarget() && Pivot->GetRelativeRotation().Equals(Standby, .01));

    MoveEyes(A, PointA);
    Advance(.5f);
    TestTrue(TEXT("The first visible player is acquired in the mount's local frame"),
        Pivot->GetTrackedTarget() == A && Pivot->GetRelativeRotation().Yaw < -10);
    MoveEyes(B, PointB);
    Advance(.3f);
    TestTrue(TEXT("A retains the lock after B enters the moving cone"), Pivot->GetTrackedTarget() == A);

    MoveEyes(A, Outside);
    const double FirstYaw = Pivot->GetRelativeRotation().Yaw;
    Advance(.15f);
    const double TurningYaw = Pivot->GetRelativeRotation().Yaw;
    TestTrue(TEXT("B takes the lock while the gimbal turns at its bounded rate"), Pivot->GetTrackedTarget() == B
        && TurningYaw > FirstYaw && TurningYaw - FirstYaw <= 55.0 * .15 + .1);
    Advance(.75f);
    TestTrue(TEXT("The lens settles on B while the mount stays fixed"), Pivot->GetRelativeRotation().Yaw > 15
        && Prop->GetActorTransform().EqualsNoScale(MountFrame, .01));

    auto* Occluder = World->SpawnActor<AActor>();
    auto* Box = NewObject<UBoxComponent>(Occluder);
    Occluder->SetRootComponent(Box);
    Box->SetBoxExtent(FVector(50, 85, 145));
    Box->SetCollisionProfileName(TEXT("BlockAll"));
    Box->RegisterComponent();
    Occluder->SetActorLocationAndRotation(MountFrame.TransformPosition(PointB * .5), MountFrame.Rotator());
    Advance(.15f);
    TestTrue(TEXT("A solid occluder removes B and the lens starts returning"),
        !Pivot->GetTrackedTarget() && Pivot->GetRelativeRotation().Yaw > 0);
    Advance(.7f);
    TestTrue(TEXT("The unattended lens returns exactly to standby"), Pivot->GetRelativeRotation().Equals(Standby, .01));
    Occluder->SetActorEnableCollision(false);
    Advance(.7f);
    TestTrue(TEXT("B is acquired again once the sight line clears"), Pivot->GetTrackedTarget() == B);

    Prop->Health->ApplyDamage(Prop->Health->GetMaxHealth(), nullptr, nullptr);
    const FRotator Drooped = Pivot->GetRelativeRotation();
    TestTrue(TEXT("Lethal damage clears the lock and drops the lens immediately"), Prop->bPropBroken
        && !Pivot->GetTrackedTarget() && Drooped.Pitch < -65 && Head->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
    Advance(.6f);
    TestTrue(TEXT("CRT shutdown hides the head, preserving the fixed bracket"), !Head->IsVisible() && Prop->Mesh->IsVisible()
        && Pivot->GetRelativeRotation().Equals(Drooped, .01) && !Pivot->GetTrackedTarget());

    MoveEyes(B, Outside);
    Advance(.6f);
    MoveEyes(B, FVector(-150, 0, 0));
    Advance(.6f);
    TestTrue(TEXT("Re-entering an empty room restores the head to standby"), !Prop->bPropBroken && Head->IsVisible()
        && !Pivot->GetTrackedTarget() && Pivot->GetRelativeRotation().Equals(Standby, .01));

    MoveEyes(B, PointB);
    Advance(.5f);
    TestTrue(TEXT("The restored camera can track again"), Pivot->GetTrackedTarget() == B);
    B->GetHealthComponent()->ApplyDamage(B->GetHealthComponent()->GetMaxHealth(), nullptr, nullptr);
    Advance(.15f);
    TestNull(TEXT("Dead players lose their lock"), Pivot->GetTrackedTarget());

    MoveEyes(A, PointA);
    Advance(.7f);
    FActorSpawnParameters ShipParameters;
    ShipParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Ship = World->SpawnActor<AJTSSpacecraftActor>(MountFrame.TransformPosition(PointA), MountFrame.Rotator(), ShipParameters);
    if (!TestNotNull(TEXT("Boarding fixture"), Ship))
    {
        return false;
    }
    Ship->SetActorEnableCollision(false);
    TestTrue(TEXT("Boarding the test ship starts from an active lock"), Pivot->GetTrackedTarget() == A && A->EnterBoardedState(Ship));
    MoveEyes(A, PointA);
    Advance(.15f);
    TestNull(TEXT("Boarded players are excluded even inside the cone"), Pivot->GetTrackedTarget());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsHubCameraPlacementTest, "JTS.Mars.SecurityCamera.HubPlacement",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsHubCameraPlacementTest::RunTest(const FString&)
{
    UWorld* World = GEditor->GetEditorWorldContext().World();
    if (!World || World->GetOutermost()->GetName() != SpaceWorldMap)
    {
        if (!FEditorFileUtils::LoadMap(FPackageName::LongPackageNameToFilename(SpaceWorldMap, FPackageName::GetMapPackageExtension())))
        {
            AddError(TEXT("Could not load L_SpaceWorld"));
            return false;
        }
        World = GEditor->GetEditorWorldContext().World();
    }

    auto* Camera = Cast<AJTSBreakableObstacle>(FindCameraTestActor(World, TEXT("MC_Camera_Hub")));
    auto* Floor = FindCameraTestActor(World, TEXT("MC_S22_Hub_Floor"));
    auto* Wall = FindCameraTestActor(World, TEXT("MC_V3_Hub_WallShell"));
    if (!TestNotNull(TEXT("Hub camera"), Camera) || !TestNotNull(TEXT("Hub floor"), Floor)
        || !TestNotNull(TEXT("Curved Hub wall shell"), Wall))
    {
        return false;
    }
    const auto* Pivot = Camera->FindComponentByClass<UJTSSecurityCameraTrackerComponent>();
    auto* WallMesh = Wall->FindComponentByClass<UStaticMeshComponent>();
    const auto* Head = Camera->BreakPresentationMesh.Get();
    if (!TestNotNull(TEXT("Saved instance has a tracker"), Pivot) || !TestNotNull(TEXT("Saved instance has a shutdown mesh"), Head)
        || !TestNotNull(TEXT("Curved Hub wall mesh"), WallMesh))
    {
        return false;
    }

    const FVector FloorTop = Floor->GetActorLocation() + Floor->GetActorUpVector() * 20;
    const FTransform FloorFrame(Floor->GetActorQuat(), FloorTop);
    const FVector LocalMount = FloorFrame.InverseTransformPosition(Camera->GetActorLocation());
    const FVector Mount = Camera->GetActorLocation();
    const FVector Inward = Camera->GetActorForwardVector();
    FHitResult Contact;
    const FCollisionQueryParams MountTrace(SCENE_QUERY_STAT(HubSecurityCameraMount), true);
    TestTrue(TEXT("Plate sits flush on the high southwest wall"), LocalMount.X < -900 && LocalMount.Y < -150
        && FMath::IsNearlyEqual(LocalMount.Z, 720., .5)
        && WallMesh->LineTraceComponent(Contact, Mount + Inward * 40., Mount - Inward * 80., MountTrace)
        && FVector::Dist(Contact.ImpactPoint, Mount) < 5.);
    TestTrue(TEXT("The replicated pivot moves only the separate head"), Camera->bUseLocalNetworkRelevancy && Pivot->GetIsReplicated()
        && Pivot->GetAttachParent() == Camera->Mesh && Head->GetAttachParent() == Pivot
        && Camera->Mesh->GetStaticMesh()->GetFName() == TEXT("SM_MP_Security_Camera_Mount")
        && Head->GetStaticMesh()->GetFName() == TEXT("SM_MP_Security_Camera_Gimbal"));
    TestTrue(TEXT("The original center-well reset and CRT shutdown remain configured"), Camera->RefreshOnEntry
        && Camera->RefreshOnEntry->GetActorLabel() == TEXT("MC_Hub_Zone") && Camera->ShutdownSeconds > 0 && Camera->ShutdownSound);

    const FVector Lens = Pivot->GetComponentTransform().TransformPosition(FVector(62, 0, 0));
    // The original heading now ends at the curved wall. Check its clear approach within the Hub.
    const FVector StandbyApproach = FloorFrame.TransformPosition(FVector(548, 851, 175));
    const FVector Approach = FMath::Lerp(Lens, StandbyApproach, .9);
    const FVector Hub = FloorFrame.TransformPosition(FVector(0, 600, 150));
    TestTrue(TEXT("The standby lens retains its authored northeast heading"),
        FVector::DotProduct(Pivot->GetForwardVector(), (Approach - Lens).GetSafeNormal()) > .999);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(HubSecurityCameraPlacement), false, Camera);
    for (const FVector& Target : {Approach, Hub})
    {
        TestTrue(TEXT("The passage and hub approach both fit the standby view"),
            FVector::DotProduct(Pivot->GetForwardVector(), (Target - Lens).GetSafeNormal()) > FMath::Cos(FMath::DegreesToRadians(52.)));
        FHitResult Hit;
        if (World->LineTraceSingleByChannel(Hit, Lens, Target, ECC_Visibility, Query))
        {
            AddError(FString::Printf(TEXT("Hub camera sight line to %s is blocked by %s at %s"),
                *FloorFrame.InverseTransformPosition(Target).ToCompactString(), *GetNameSafe(Hit.GetActor()),
                *FloorFrame.InverseTransformPosition(Hit.ImpactPoint).ToCompactString()));
        }
    }
    return true;
}

#endif
