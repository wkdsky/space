#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/TriggerBox.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/IConsoleManager.h"
#include "Misc/AutomationTest.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Text/STextBlock.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSExpeditionKeyPickup.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/UI/JTSExpeditionNoticeWidget.h"
#include "space/Tests/JTSMarsBreachTestUtils.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
const FName Breach(TEXT("Mars_BM_Breach_Open"));
const FName Collar(TEXT("Mars_TrackingCollar"));
const FName Noctis(TEXT("Mars_Noctis"));

template <typename T>
T* FindActor(UWorld* World, const TCHAR* Label)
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

int32 CountDrones(UWorld* World, UWorld* Server, bool bAliveOnly = false)
{
    int32 Count = 0;
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(World); It; ++It)
    {
        if ((bAliveOnly && !It->IsAlive())) continue;
        if (!IsMarsBreachWaveDrone(**It, *Server)) continue;
        ++Count;
    }
    return Count;
}

bool HasNotice(UWorld* World)
{
    for (TObjectIterator<UJTSExpeditionNoticeWidget> It; It; ++It)
        if (It->GetWorld() == World && It->IsInViewport()) return true;
    return false;
}

FAutoConsoleCommandWithWorldAndArgs AuditPower(TEXT("JTS.Mars.Step5.AuditPower"),
    TEXT("Power the isolated Step 5 PIE screenshot fixture."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
        auto* Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        if (!Expedition || !Expedition->SaveSlotPrefix.StartsWith(TEXT("MarsV3Step5Capture_"))) return;
        Expedition->SetFacilityFlag(TEXT("Mars_Power"));
        Expedition->GetMutableSnapshot().MarsBMBattery.ReserveSeconds = 160.f;
        Expedition->TryIgniteMarsBMBattery();
    }));

TSharedPtr<SWidget> AuditCoordinate;
FAutoConsoleCommandWithWorldAndArgs ShowAuditCoordinate(TEXT("JTS.Mars.Step5.AuditCoordinate"),
    TEXT("Show the current navigation coordinate in the test viewport only."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
        auto* Viewport = World->GetGameViewport();
        const auto* State = World->GetGameState<AJTSGameState>();
        if (!Viewport || !State) return;
        if (AuditCoordinate)
        {
            Viewport->RemoveViewportWidgetContent(AuditCoordinate.ToSharedRef());
            AuditCoordinate.Reset();
        }
        if (Args[0] != TEXT("1") || !State->LoadedCoordinateIds.Contains(Noctis)) return;
        AuditCoordinate = SNew(SOverlay)
            + SOverlay::Slot().HAlign(HAlign_Right).VAlign(VAlign_Bottom).Padding(FMargin(0, 0, 38, 42))
            [
                SNew(SBorder).Padding(FMargin(15, 8)).BorderBackgroundColor(FLinearColor(.015f, .025f, .027f, .8f))
                [
                    SNew(STextBlock)
                    .Text(FText::FromString(TEXT("NAV   /   Mars_Noctis   /   LOADED")))
                    .ColorAndOpacity(FSlateColor(FLinearColor(.61f, 1.f, .85f)))
                ]
            ];
        Viewport->AddViewportWidgetContent(AuditCoordinate.ToSharedRef(), 12);
    }));

class FGridBUGListenServer final : public IAutomationLatentCommand
{
public:
    explicit FGridBUGListenServer(FAutomationTestBase& InTest) : Test(InTest) {}

    ~FGridBUGListenServer() override
    {
        if (bStarted)
        {
            auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
            Defaults->SaveSlotPrefix = OldPrefix;
            Defaults->SaveSlotName = OldName;
            UGameplayStatics::DeleteGameInSlot(Prefix + TEXT("_04"), 0);
        }
    }

    bool Update() override
    {
        if (Stage == EStage::Done) return GEditor->PlayWorld == nullptr;
        if (!bStarted)
        {
            Loadout = UseMarsExpeditionLoadout();
            auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
            OldPrefix = Defaults->SaveSlotPrefix;
            OldName = Defaults->SaveSlotName;
            Defaults->SaveSlotPrefix = Defaults->SaveSlotName = Prefix;
            Deadline = FPlatformTime::Seconds() + 150.;
            bStarted = true;
            GEngine->Exec(GEditor->GetEditorWorldContext().World(), TEXT("JTS.Mars.BM.AuditAdmission 1"));
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Step 5 timed out in stage %d"), int32(Stage)));
            return Finish();
        }
        switch (Stage)
        {
        case EStage::Connect: Connect(); break;
        case EStage::Boss: DefeatBoss(); break;
        case EStage::Collar: CollectCollar(); break;
        case EStage::Stations: TestStations(); break;
        case EStage::Attack: TestAttack(); break;
        case EStage::Restore: TestRestore(); break;
        case EStage::Done: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, Boss, Collar, Stations, Attack, Restore, Done };

    bool Finish()
    {
        GEngine->Exec(GEditor->GetEditorWorldContext().World(), TEXT("JTS.Mars.BM.AuditAdmission 0"));
        GEditor->RequestEndPlayMap();
        Stage = EStage::Done;
        return false;
    }

    void Place(AJTSCharacter& Pawn, const FVector& Point)
    {
        Pawn.SetActorLocation(Point, false, nullptr, ETeleportType::TeleportPhysics);
        Pawn.GetCharacterMovement()->DisableMovement();
    }

    void Connect()
    {
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (Context.WorldType != EWorldType::PIE || !World || !World->HasBegunPlay()) continue;
            if (World->GetNetMode() == NM_ListenServer) Server = World;
            if (World->GetNetMode() == NM_Client) Client = World;
        }
        if (!Server || !Client || !Client->GetFirstPlayerController() || !Client->GetFirstPlayerController()->GetPawn()) return;
        auto* HostPC = Cast<AJTSPlayerController>(Server->GetFirstPlayerController());
        auto* State = Server->GetGameState<AJTSGameState>();
        if (!State || !HostPC || Server->GetNumPlayerControllers() != 2) return;
        if (!Expedition)
        {
            GEngine->Exec(Server, TEXT("JTS.Mars.BM.AuditAdmission 0"));
            Expedition = Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
            Test.TestTrue(TEXT("Start an isolated expedition"), Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars v3 Step 5 test")));
            HostPC->ServerRequestDebugPlanet(TEXT("Mars"), false);
            return;
        }
        if (State->GetCurrentPlanetId() != TEXT("Mars")) return;
        for (auto It = Server->GetPlayerControllerIterator(); It; ++It)
            if (auto* PC = It->Get())
            {
                if (auto* Ship = State->GetActiveSpacecraft()) Ship->TryDisembarkPlayerForController(PC);
                if (PC != HostPC) Remote = Cast<AJTSCharacter>(PC->GetPawn());
            }
        Host = Cast<AJTSCharacter>(HostPC->GetPawn());
        Director = FindActor<AJTSBreachSwarmDirector>(Server, TEXT("MC_V3_BM_BreachSwarm"));
        Encounter = FindActor<AJTSNestBossEncounter>(Server, TEXT("MC_Encounter_Tuantuan"));
        ClientWall = FindActor<AJTSFacilityController>(Client, TEXT("MC_V3_BM_SealedBreachWall"));
        if (!Host || !Remote || Host->IsBoarded() || Remote->IsBoarded() || !Director || !Encounter || !ClientWall) return;
        Wall = Director->BreachWall;
        if (!Wall || !Encounter->TriggerRoom || !Encounter->ActivationVolume || Director->Routes.Num() != 7)
        {
            Test.AddError(TEXT("Saved breach authoring is missing"));
            Finish();
            return;
        }
        Test.TestTrue(TEXT("Breach flag absent before defeat"), !Expedition->GetSnapshot().FacilityFlagIds.Contains(Breach));
        Test.TestTrue(TEXT("Wall is solid and damage-proof before defeat"),
            Wall->Mesh->GetCollisionProfileName() == TEXT("BlockAll") && Wall->Mesh->IsCollisionEnabled()
            && ClientWall->Mesh->IsCollisionEnabled() && !Wall->CanBeDamaged());
        const FVector Point = Wall->GetActorLocation();
        const FVector Arm = Wall->GetActorForwardVector() * 98.f;
        FHitResult Hit;
        const bool bBlocked = Server->SweepSingleByChannel(Hit, Point - Arm, Point + Arm, FQuat::Identity,
            ECC_Pawn, FCollisionShape::MakeSphere(24.f));
        Test.TestTrue(TEXT("Player collision sweep cannot enter sealed transfer"), bBlocked && Hit.GetActor() == Wall);
        UGameplayStatics::ApplyDamage(Wall, 10000, nullptr, Host, nullptr);
        Test.TestTrue(TEXT("Damage leaves the seal intact"), Wall->Mesh->IsCollisionEnabled() && !Wall->bActive);
        Test.TestEqual(TEXT("No breach drones before defeat"), CountDrones(Server, Server), 0);
        Test.TestEqual(TEXT("No breach drones on client before defeat"), CountDrones(Client, Server), 0);

        for (auto* Player : {Host, Remote})
        {
            Player->SetGameplayPlanet(Director->Planet);
            Player->InitializePlanetFrame();
        }
        const FVector Entry = Encounter->ActivationVolume->GetActorLocation();
        FJTSPlanetSurfaceHit Floor;
        if (!AJTSInteriorZone::ProjectFloor(Director->Planet, Entry, Floor))
        {
            Test.AddError(TEXT("BR has no test entry floor"));
            Finish();
            return;
        }
        Place(*Host, Floor.ImpactPoint + Floor.ImpactNormal * 96);
        Place(*Remote, Floor.ImpactPoint + Floor.ImpactNormal * 96 + Encounter->TriggerRoom->GetActorRightVector() * 260);
        Expedition->SetFacilityFlag(TEXT("Mars_Power"));
        Expedition->SetFacilityFlag(TEXT("Mars_BR_Authorized"));
        Expedition->SetFacilityFlag(TEXT("Mars_SeedVault_Open"));
        Stage = EStage::Boss;
    }

    void DefeatBoss()
    {
        if (!IsValid(Encounter->ActiveBoss) || !Encounter->ActiveBoss->Combat->IsEncounterActive()) return;
        auto* Health = Encounter->ActiveBoss->Health.Get();
        if (Encounter->ActiveBoss->Combat->GetAction() == EJTSBossAction::Phase2Transform) return;
        UGameplayStatics::ApplyDamage(Encounter->ActiveBoss, 100000, Host->GetController(), Host, nullptr);
        if (Encounter->ActiveBoss->Combat->GetAction() == EJTSBossAction::Phase2Transform) return;
        Test.TestTrue(TEXT("Actual boss death opens the wall in the same update"), Health->IsDead()
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(Breach) && Wall->bActive
            && !Wall->Mesh->IsVisible() && !Wall->Mesh->IsCollisionEnabled());
        Test.TestFalse(TEXT("Breach does not require collecting the collar"), Expedition->GetSnapshot().ImportantItemIds.Contains(Collar));
        Test.TestTrue(TEXT("The latch is closed when the breach opens"),
            !FindCollar(Server) && IsMarsCollarOnNeck(Encounter->ActiveBoss));
        for (const float X : {-152.f, -80.f, 0.f, 80.f})
            for (const float Y : {-230.f, 0.f, 230.f})
            {
                const FVector Query = Wall->GetActorTransform().TransformPositionNoScale(FVector(X, Y, -249));
                FJTSPlanetSurfaceHit Floor;
                Test.TestTrue(*FString::Printf(TEXT("Walkable floor spans the opening at %.0f, %.0f"), X, Y),
                    AJTSInteriorZone::ProjectFloor(Director->Planet, Query, Floor)
                    && FVector::Dist(Floor.ImpactPoint, Query) < 65.f);
            }
        // Beyond the threshold the conveyor turns. Probe the authored approach along that bend.
        for (const FJTSBreachDroneRoute& Route : Director->Routes)
        {
            for (const FVector& Point : Route.Waypoints)
            {
                const FVector Query = Director->GetActorTransform().TransformPositionNoScale(Point);
                FJTSPlanetSurfaceHit Floor;
                Test.TestTrue(TEXT("The entire authored breach route has a supporting floor"),
                    AJTSInteriorZone::ProjectFloor(Director->Planet, Query, Floor)
                    && FVector::Dist(Floor.ImpactPoint, Query) < 65.f);
            }
        }
        Stage = EStage::Collar;
    }

    void CollectCollar()
    {
        if (!ClientWall->bActive || !FindCollar(Client)) return;
        Test.TestFalse(TEXT("Client sees an open and nonblocking wall"), ClientWall->Mesh->IsCollisionEnabled());
        if (auto* Drop = FindCollar(Server))
        {
            Test.TestTrue(TEXT("Only the landed tracking collar is visible"), IsMarsCollarLanded(Encounter->ActiveBoss, Drop));
            Test.TestTrue(TEXT("Collar has a bright red light with silent contact pickup and no story notice"),
                Drop->PickupNotice.IsEmpty() && Drop->bCollectOnContact && Drop->BeaconIntensity > 1000
                && !Drop->BeaconSound && Drop->BeaconColor.R > 5.f * Drop->BeaconColor.G
                && Drop->FindComponentByClass<UPointLightComponent>());
            // Teleport an actual pawn capsule into the contact volume, exercising the overlap delegate.
            Place(*Host, Drop->GetActorLocation() + Drop->GetActorUpVector() * 62);
            Host->GetCapsuleComponent()->UpdateOverlaps();
        }
        if (!Expedition->GetSnapshot().ImportantItemIds.Contains(Collar)) return;
        Test.TestTrue(TEXT("Contact records the shared item and coordinate"),
            Expedition->GetSnapshot().LoadedCoordinateIds.Contains(Noctis));
        Test.TestFalse(TEXT("Contact does not display a story notice"), HasNotice(Server));
        auto* Quarters = FindActor<AJTSInteriorZone>(Server, TEXT("MC_B3_Zone"));
        if (!Test.TestNotNull(TEXT("A separate Mars room for the undisturbed wave"), Quarters))
        {
            Finish();
            return;
        }
        const FVector Parking = Quarters->GetActorLocation() + Quarters->GetActorUpVector() * 96;
        Place(*Host, Parking - Quarters->GetActorRightVector() * 240);
        Place(*Remote, Parking + Quarters->GetActorRightVector() * 240);
        Stage = EStage::Stations;
    }

    void TestStations()
    {
        auto* State = Client->GetGameState<AJTSGameState>();
        if (Server->GetTimeSeconds() >= NextReport)
        {
            NextReport = Server->GetTimeSeconds()+12.;
            const auto Wave = Director->GetWaveDrones();
            FString Points;
            for (const auto* Drone : Wave)
            {
                const auto* Robot = Drone->GetMarsRobot();
                const auto Local = Director->GetActorTransform().InverseTransformPositionNoScale(Drone->GetActorLocation());
                Points += FString::Printf(TEXT(" (%.0f,%.0f,%.0f%s)"), Local.X, Local.Y, Local.Z,
                    Robot && Robot->Combat && Robot->Combat->IsEngaged() ? TEXT("*") : TEXT(""));
            }
            UE_LOG(LogTemp, Display, TEXT("Breach stations server=%d client=%d collar=%d coordinate=%d%s"),
                Wave.Num(), CountDrones(Client, Server), State && State->HasImportantItem(Collar),
                State && State->LoadedCoordinateIds.Contains(Noctis), *Points);
        }
        if (!State || !State->HasImportantItem(Collar) || !State->LoadedCoordinateIds.Contains(Noctis)) return;
        const auto Drones = Director->GetWaveDrones();
        if (Drones.Num() != 7 || CountDrones(Client, Server) != 7) return;
        if (!MarsWaveAtStations(*Director)) return;
        Test.TestFalse(TEXT("No story notice appeared on server or client"), HasNotice(Server) || HasNotice(Client));
        for (int32 Index = 0; Index < Drones.Num(); ++Index)
        {
            const FVector Point = Director->GetActorTransform().TransformPositionNoScale(Director->Routes[Index].Waypoints.Last());
            Test.TestEqual(TEXT("Six light drones and one medium escort"), Drones[Index]->GetMarsRobot()->GetTier(),
                Index == Drones.Num()-1 ? EJTSRobotTier::Medium : EJTSRobotTier::Light);
            Test.TestTrue(TEXT("Each drone holds its authored route station"),
                FVector::Dist(Drones[Index]->GetActorLocation(), Point) < 80.f);
        }
        int32 Medium = 0;
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(Client); It; ++It)
            if (IsMarsBreachWaveDrone(**It, *Server))
            {
                const auto* Motion = It->GetMarsRobot();
                if (!Motion) return;
                if (Motion->GetTier() == EJTSRobotTier::Medium) ++Medium;
                const auto* Mesh = It->FindComponentByClass<USkeletalMeshComponent>();
                Test.TestTrue(TEXT("Client displays the replicated articulated rig"),
                    Mesh && Mesh->IsVisible() && Mesh->GetSkeletalMeshAsset()
                    && Mesh->GetBoneIndex(TEXT("J_Leg_FL_Tip")) != INDEX_NONE
                    && Mesh->GetBoneIndex(TEXT("J_Chassis")) != INDEX_NONE);
            }
        Test.TestEqual(TEXT("One medium escort on the client"), Medium, 1);
        int32 LightGuards = 0, MediumGuards = 0;
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(Server); It; ++It)
        {
            const auto* Robot = It->GetMarsRobot();
            if (!Robot || !Robot->Combat || !Robot->Combat->HasRoute() || It->GetOwner()) continue;
            if (Robot->GetTier() == EJTSRobotTier::Light) ++LightGuards;
            if (Robot->GetTier() == EJTSRobotTier::Medium) ++MediumGuards;
        }
        Test.TestEqual(TEXT("Tunnel light blockers"), LightGuards, 3);
        Test.TestEqual(TEXT("Tunnel medium blockers"), MediumGuards, 2);
        Target = Drones.Last();
        const FVector Pos = MarsGuardApproach(*Director, *Target);
        Host->GetHealthComponent()->SetMaxHealth(100.f);
        Host->GetHealthComponent()->SetInvulnerable(false);
        HealthBefore = Host->GetHealthComponent()->GetHealth();
        EnemyPosition = Target->GetActorLocation();
        Place(*Host, Pos);
        NextReport = Server->GetTimeSeconds()+2.;
        Stage = EStage::Attack;
    }

    void TestAttack()
    {
        const float Health = Host->GetHealthComponent()->GetHealth();
        if (Server->GetTimeSeconds() >= NextReport)
        {
            NextReport += 5.;
            UE_LOG(LogTemp, Display, TEXT("Medium guard engaged=%d travel=%.1f range=%.1f health=%.1f"),
                Target->GetMarsRobot()->Combat->IsEngaged(), FVector::Dist(Target->GetActorLocation(), EnemyPosition),
                Target->GetDistanceTo(Host), Health);
        }
        if (!CheckMarsGuardHit(*Target, EnemyPosition, Health, HealthBefore)) return;
        Test.TestTrue(TEXT("Medium robot left its station, pursued, and damaged the player"),
            Health > 0 && Target->GetMarsRobot()->GetTier() == EJTSRobotTier::Medium && FVector::Dist(Target->GetActorLocation(), EnemyPosition) > 75.f);
        Target->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000, Host->GetController(), Host, true);
        Place(*Host, Remote->GetActorLocation());
        if (!Test.TestTrue(TEXT("Write and reload the expedition slot"), Expedition->SaveNow() && Expedition->LoadExpeditionSlot(4)))
        {
            Finish();
            return;
        }
        Test.TestTrue(TEXT("Round-trip saves the flag, key, coordinate and one retired drone slot"),
            Expedition->GetSnapshot().FacilityFlagIds.Contains(Breach)
            && Expedition->GetSnapshot().ImportantItemIds.Contains(Collar)
            && Expedition->GetSnapshot().LoadedCoordinateIds.Contains(Noctis)
            && Expedition->GetSnapshot().BreachSwarmDefeatedSlots.FindRef(Director->WaveId) != 0);
        Test.TestEqual(TEXT("An in-place snapshot reload does not duplicate living drones"), CountDrones(Server, Server, true), 6);

        const FTransform Transform = Director->GetActorTransform();
        auto* Recreated = Server->SpawnActorDeferred<AJTSBreachSwarmDirector>(
            AJTSBreachSwarmDirector::StaticClass(), Transform, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Recreated->BreachWall = Wall;
        Recreated->Planet = Director->Planet;
        Recreated->WaveId = Director->WaveId;
        Recreated->DroneClass = Director->DroneClass;
        Recreated->MediumDroneClass = Director->MediumDroneClass;
        Recreated->Routes = Director->Routes;
        for (auto* Drone : Director->GetWaveDrones()) Drone->Destroy();
        Director->Destroy();
        Recreated->FinishSpawning(Transform);
        Director = Recreated;
        Stage = EStage::Restore;
    }

    void TestRestore()
    {
        if (CountDrones(Client, Server) != 6) return;
        Test.TestEqual(TEXT("Recreated director restores six surviving stations exactly once"), Director->GetWaveDrones().Num(), 6);
        Test.TestEqual(TEXT("Authority holds six surviving drones"), CountDrones(Server, Server), 6);
        for (auto* Drone : Director->GetWaveDrones())
            Test.TestEqual(TEXT("The retired medium slot stays empty"), Drone->GetMarsRobot()->GetTier(), EJTSRobotTier::Light);
        Test.TestTrue(TEXT("Breach stays open and the collected collar stays gone after reload"),
            Wall->bActive && ClientWall->bActive && !FindCollar(Server) && !FindCollar(Client));
        Finish();
    }

    FAutomationTestBase& Test;
    FString Prefix = TEXT("MarsV3Step5_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FString OldPrefix, OldName;
    TSharedPtr<FMarsTestLoadoutGuard> Loadout;
    bool bStarted = false;
    double Deadline = 0;
    EStage Stage = EStage::Connect;
    UWorld *Server = nullptr, *Client = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    AJTSNestBossEncounter* Encounter = nullptr;
    AJTSBreachSwarmDirector* Director = nullptr;
    AJTSFacilityController *Wall = nullptr, *ClientWall = nullptr;
    AJTSCharacter *Host = nullptr, *Remote = nullptr;
    AJTSPlanetSurfaceCreature* Target = nullptr;
    FVector EnemyPosition = FVector::ZeroVector;
    double NextReport = 0.;
    float HealthBefore = 0.f;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3Step5GridBUGListenServer, "JTS.Mars.V3Step5GridBUG.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FJTSMarsV3Step5GridBUGListenServer::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FGridBUGListenServer(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3Step5GridBUGAssets, "JTS.Mars.V3Step5GridBUG.Assets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FJTSMarsV3Step5GridBUGAssets::RunTest(const FString&)
{
    auto* World = GEditor->GetEditorWorldContext().World();
    auto* Mine = FindActor<AJTSMineSettlement>(World, TEXT("NM_Settlement"));
    auto* Director = FindActor<AJTSBreachSwarmDirector>(World, TEXT("MC_V3_BM_BreachSwarm"));
    if (!TestNotNull(TEXT("Mine in SpaceWorld"), Mine) || !TestNotNull(TEXT("Breach director"), Director)
        || !TestNotNull(TEXT("Robot profile"), Mine->RobotProfile.Get()) || !TestEqual(TEXT("Three models"), Mine->Models.Num(), 3)) return false;
    int32 Counts[3] = {};
    for (const auto& Guard : Mine->Guards)
    {
        if (!TestTrue(TEXT("Authored guard tier"), Mine->Models.IsValidIndex(Guard.Model))) return false;
        ++Counts[Guard.Model];
    }
    TestTrue(TEXT("Documented garrison"), Counts[0] == 101 && Counts[1] == 45 && Counts[2] == 1);
    TestTrue(TEXT("Wave uses the matching light and medium classes"),
        Mine->Models[0].GuardClass == Director->DroneClass && Mine->Models[1].GuardClass == Director->MediumDroneClass);
    for (int32 I = 0; I < 3; ++I)
    {
        const auto Tier = static_cast<EJTSRobotTier>(I);
        const auto& Gait = Mine->RobotProfile->Gait(Tier);
        const auto* Bot = Mine->Models[I].GuardClass.GetDefaultObject();
        if (!TestNotNull(TEXT("Robot class"), Bot) || !TestNotNull(TEXT("Rig"), Gait.Rig.Get())) return false;
        const auto* Tactics = Bot->FindComponentByClass<UJTSCreatureTacticsComponent>();
        TestTrue(TEXT("Tier and profile match"), Tactics && Tactics->RobotProfile == Mine->RobotProfile && Tactics->RobotTier == Tier);
        const auto& Bones = Gait.Rig->GetRefSkeleton();
        for (int32 Leg = 0; Leg < 4; ++Leg)
            for (const TCHAR* Joint : {TEXT("Hip"), TEXT("Upper"), TEXT("Knee"), TEXT("Lower"), TEXT("Tip")})
                TestTrue(TEXT("Complete leg chain"), Bones.FindBoneIndex(JTSRobot::LegBone(Leg, Joint)) != INDEX_NONE);
        const auto Bounds = Gait.Rig->GetBounds();
        TestTrue(TEXT("Foot-plane origin and two material slots"),
            FMath::Abs(Bounds.Origin.Z - Bounds.BoxExtent.Z) < 1. && Gait.Rig->GetMaterials().Num() == 2);
    }
    const auto CollarClass = LoadClass<AJTSExpeditionKeyPickup>(nullptr,
        TEXT("/Game/Space/Planets/MarsSystem/Mars/Blueprints/Chapter/BP_Key_Mars_TrackingCollar.BP_Key_Mars_TrackingCollar_C"));
    if (!TestNotNull(TEXT("Tracking collar Blueprint"), CollarClass)) return false;
    const auto* Drop = GetDefault<AJTSExpeditionKeyPickup>(CollarClass);
    TestTrue(TEXT("The collar is shared, silent and touch-enabled"),
        Drop->ImportantItemId == Collar && Drop->PickupNotice.IsEmpty() && Drop->bCollectOnContact);
    return true;
}

#endif
