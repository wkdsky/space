#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/FileManager.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSFacilityPowerReveal.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsUndergroundVisuals.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
constexpr TCHAR SpaceMap[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName WingFlags[] = {TEXT("Mars_B1_Restarted"), TEXT("Mars_B2_Restarted"), TEXT("Mars_B3_Restarted"), TEXT("Mars_B4_Restarted")};
const FName PlayedFlag(TEXT("Mars_SeedVault_SignRevealPlayed"));

template <typename T>
T* FindActor(UWorld* World, const TCHAR* Label)
{
    for (TActorIterator<T> It(World); It; ++It)
        if (It->GetActorLabel() == Label) return *It;
    return nullptr;
}

class FSeedVaultRevealPIE : public IAutomationLatentCommand
{
public:
    FSeedVaultRevealPIE(FAutomationTestBase& InTest, const FString& InSavePrefix) : Test(InTest),
        SavePrefix(InSavePrefix),
        bCapture(FParse::Param(FCommandLine::Get(), TEXT("SeedVaultRevealCapture")))
    {
        InitializeSave = FWorldDelegates::OnWorldInitializedActors.AddLambda([this](const FActorsInitializedParams& Params)
        {
            if (Params.World->WorldType != EWorldType::PIE || !Params.World->GetMapName().Contains(TEXT("L_SpaceWorld"))) return;
            auto* Expedition = Params.World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
            Expedition->SaveSlotPrefix = SavePrefix;
            Expedition->SaveSlotName = SavePrefix;
            if (bReload)
                Test.TestTrue(TEXT("Load the saved expedition before the reopened map begins play"), Expedition->LoadExpeditionSlot(4));
            else
                Expedition->BeginNewExpeditionInSlot(4, TEXT("Seed Vault reveal test"));
        });
    }

    ~FSeedVaultRevealPIE() override
    {
        FWorldDelegates::OnWorldInitializedActors.Remove(InitializeSave);
    }

    bool Update() override
    {
        if (Stage == EStage::Launch)
        {
            PlaySettings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            PlaySettings->SetPlayNetMode(PIE_Standalone);
            PlaySettings->SetPlayNumberOfClients(1);
            PlaySettings->SetRunUnderOneProcess(true);
            PlaySettings->NewWindowWidth = 1600;
            PlaySettings->NewWindowHeight = 900;
            FRequestPlaySessionParams Request;
            Request.EditorPlaySettings = PlaySettings.Get();
            Request.GlobalMapOverride = SpaceMap;
            Request.GameModeOverride = AJTSGameplayGameModeBase::StaticClass();
            Request.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Request);
            Enter(EStage::Prepare, 75.);
            return false;
        }
        if (FPlatformTime::Seconds() > Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Seed Vault reveal timed out at stage %d"), static_cast<int32>(Stage)));
            return true;
        }
        if (Stage == EStage::Restart)
        {
            if (!GEditor->PlayWorld) Stage = EStage::Launch;
            return false;
        }
        if (Stage == EStage::Prepare)
        {
            World = GEditor->PlayWorld;
            PC = World ? World->GetFirstPlayerController() : nullptr;
            Pawn = PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
            if (!Pawn || !World->HasBegunPlay()) return false;
            return !Prepare();
        }

        const double Elapsed = World->GetTimeSeconds() - Mark;
        switch (Stage)
        {
        case EStage::FirstThree:
            if (Elapsed < .35) return false;
            CheckRestored(TEXT("Three prerequisites leave the local camera and inputs alone"));
            Test.TestFalse(TEXT("Three prerequisites leave the played flag unset"), HasPlayed());
            Expedition->SetFacilityFlag(WingFlags[3]);
            Test.TestTrue(TEXT("Fourth prerequisite immediately selects the placed reveal camera and locks inputs"),
                PC->GetViewTarget() == Reveal && PC->IsMoveInputIgnored() && PC->IsLookInputIgnored());
            Test.TestTrue(TEXT("The event is consumed in the expedition before the shot"), HasPlayed());
            Mark = World->GetTimeSeconds();
            Enter(EStage::Revealing);
            break;
        case EStage::Revealing:
            if (Elapsed < 1.2) return false;
            Test.TestTrue(TEXT("The camera has blended in and is physically pushing toward the sign"),
                PC->GetViewTarget() == Reveal && PC->PlayerCameraManager->GetCameraLocation().Equals(
                    Reveal->Camera->GetComponentLocation(), 12.)
                && FVector::Dist(Reveal->Camera->GetRelativeLocation(), Reveal->CameraStart) > 3.);
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(WingFlags); ++Index)
            {
                const auto* Lamp = Sign->GetNeonSlot(Index);
                Test.TestTrue(TEXT("Every lamp is visible and green during the actual reveal"),
                    Lamp && Lamp->IsVisible() && Lamp->GetMaterial(0) == Sign->ClearedMaterial.Get());
            }
            if (bCapture)
            {
                CapturePath = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/SeedVaultReveal/FourGreen.png"));
                IFileManager::Get().MakeDirectory(*FPaths::GetPath(CapturePath), true);
                IFileManager::Get().Delete(*CapturePath);
                FScreenshotRequest::RequestScreenshot(CapturePath, true, false, false);
            }
            Enter(EStage::Returning);
            break;
        case EStage::Returning:
            if (Elapsed < Reveal->Duration + .8) return false;
            CheckRestored(TEXT("The timed shot returns the possessed pawn view and both input locks"));
            if (bCapture) Test.TestTrue(TEXT("The actual gameplay frame was rendered"), IFileManager::Get().FileSize(*CapturePath) > 0);
            Test.TestTrue(TEXT("Persist the played flag to the isolated save slot"), Expedition->SaveNow());
            bReload = true;
            GEditor->RequestEndPlayMap();
            Enter(EStage::Restart);
            break;
        case EStage::Restored:
            if (!Test.TestTrue(TEXT("The reopened world keeps the possessed camera and inputs available"),
                PC->GetViewTarget() != Reveal && !PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored())) return true;
            if (Elapsed < 1.) return false;
            CheckRestored(TEXT("Reentering the map with a disk-loaded save never selects the reveal camera"));
            Test.TestTrue(TEXT("The reopened expedition retains all four prerequisites and its played flag"),
                HasPlayed() && Reveal->Conditions->IsSatisfied());
            Expedition->SyncProgression();
            CheckRestored(TEXT("Reapplying the saved progression never cuts away"));
            SpawnInterruptionFixture();
            Enter(EStage::Interrupt);
            break;
        case EStage::Interrupt:
            if (Elapsed < .2) return false;
            BeginInterruption();
            Enter(EStage::Interrupted);
            break;
        case EStage::Interrupted:
            if (Elapsed < .15) return false;
            CheckRestored(TEXT("Interruption releases both input locks and returns the local camera"));
            if (Interruption == 2) return true;
            if (Interruption == 1) Pawn->GetHealthComponent()->RestoreAuthoritativeHealth(Pawn->GetHealthComponent()->GetMaxHealth());
            ++Interruption;
            SpawnInterruptionFixture();
            Enter(EStage::Interrupt);
            break;
        default:
            break;
        }
        return false;
    }

private:
    enum class EStage { Launch, Prepare, FirstThree, Revealing, Returning, Restart, Restored, Interrupt, Interrupted };

    void Enter(EStage NewStage, double Timeout = 15.)
    {
        Stage = NewStage;
        Deadline = FPlatformTime::Seconds() + Timeout;
    }

    bool Prepare()
    {
        Reveal = FindActor<AJTSFacilityPowerReveal>(World, TEXT("MC_R2_Hub_SeedVault_Reveal"));
        Sign = FindActor<AJTSDoorNeonSign>(World, TEXT("MC_R2_Hub_SeedVault_Neon"));
        auto* Mars = FindActor<AJTSPlanetAnchor>(World, TEXT("Mars_PlanetAnchor"));
        if (!Test.TestTrue(TEXT("The saved world has the Mars anchor, camera and its sign"), Mars && Reveal && Sign)) return false;
        if (bReload)
            Test.TestTrue(TEXT("The reopened map never starts on the reveal target"), PC->GetViewTarget() != Reveal);

        if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(World))
        {
            Manager->SetCurrentPlanet(Mars);
            Manager->SetTravelState(EJTSSpaceTravelState::Surface);
            Manager->SetSurfaceGameplayReady(true);
        }
        World->GetGameState<AJTSGameState>()->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
        Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        Expedition->SetFacilityFlag(TEXT("Mars_Power"));
        const FVector Spot = Sign->GetTransform().TransformPosition(FVector(270, -425, -590));
        Pawn->SetGameplayPlanet(Mars);
        Pawn->SetActorLocation(Spot, false, nullptr, ETeleportType::TeleportPhysics);
        Pawn->InitializePlanetFrame();
        Pawn->GetCharacterMovement()->DisableMovement();
        Pawn->GetHealthComponent()->SetInvulnerable(true);
        PC->SetViewTarget(Pawn);
        PC->ResetIgnoreInputFlags();
        Test.TestNotNull(TEXT("The player is inside the configured underground audience"), AJTSInteriorZone::FindAt(World, Spot));
        Mark = World->GetTimeSeconds();
        if (bReload)
        {
            Enter(EStage::Restored);
            return true;
        }

        Test.TestTrue(TEXT("The instance has an All condition, four signed slots and a cue"),
            Reveal->CompletedFlag == PlayedFlag && Reveal->Conditions->Mode == EJTSConditionMode::All
            && Reveal->Conditions->Requirements.Num() == UE_ARRAY_COUNT(WingFlags) && Reveal->bRequireInterior
            && Reveal->PowerOnSound && !Reveal->Notice.IsEmpty() && Reveal->NoticeVerticalAnchor > .5f
            && Sign->ClearedFlags.Num() == UE_ARRAY_COUNT(WingFlags));
        CheckFraming();
        for (int32 Index = 0; Index < 3; ++Index) Expedition->SetFacilityFlag(WingFlags[Index]);
        Enter(EStage::FirstThree);
        return true;
    }

    bool HasPlayed() const { return Expedition->GetSnapshot().FacilityFlagIds.Contains(PlayedFlag); }

    void CheckRestored(const TCHAR* Message)
    {
        Test.TestTrue(Message, PC->GetViewTarget() == Pawn && !PC->IsMoveInputIgnored() && !PC->IsLookInputIgnored());
    }

    void CheckFraming()
    {
        const FTransform& Frame = Reveal->GetActorTransform();
        const FVector Focus = Frame.TransformPosition(Reveal->Focus);
        FCollisionQueryParams Query(SCENE_QUERY_STAT(SeedVaultReveal), true, Pawn);
        Query.AddIgnoredActor(Sign);
        for (double Alpha : {0., .5, 1.})
        {
            const FVector Eye = Frame.TransformPosition(FMath::Lerp(Reveal->CameraStart, Reveal->CameraEnd, Alpha));
            const FMatrix Rotation = FRotationMatrix::MakeFromXZ(Focus - Eye, Frame.GetUnitAxis(EAxis::Z));
            const double HalfWidth = FMath::Tan(FMath::DegreesToRadians(FMath::Lerp(Reveal->StartFieldOfView, Reveal->EndFieldOfView, Alpha) / 2.));
            Test.TestNotNull(TEXT("The camera path remains inside the underground hall"), AJTSInteriorZone::FindAt(World, Eye));
            for (int32 Index = 0; Index < UE_ARRAY_COUNT(WingFlags); ++Index)
            {
                const auto* Lamp = Sign->GetNeonSlot(Index);
                if (!Test.TestNotNull(TEXT("The vault slot is instantiated"), Lamp)) continue;
                const FTransform& LampFrame = Lamp->GetComponentTransform();
                for (const FVector& Corner : {FVector(50, -40, -45), FVector(50, 40, 45)})
                {
                    const FVector Point = LampFrame.TransformPosition(Corner);
                    const FVector Local = Rotation.InverseTransformVector(Point - Eye);
                    Test.TestTrue(TEXT("Each lamp fits comfortably in the reveal frame"), Local.X > 0.
                        && FMath::Abs(Local.Y) < Local.X * HalfWidth * .98 && FMath::Abs(Local.Z) < Local.X * HalfWidth * 9. / 16. * .98);
                    FHitResult Hit;
                    if (World->LineTraceSingleByChannel(Hit, Eye, Point, ECC_Visibility, Query))
                        Test.AddError(FString::Printf(TEXT("%s occludes a vault lamp at %.2f"),
                            Hit.GetActor() ? *Hit.GetActor()->GetActorLabel() : TEXT("Unknown geometry"), Alpha));
                }
            }
        }
    }

    void SpawnInterruptionFixture()
    {
        Fixture = World->SpawnActorDeferred<AJTSFacilityPowerReveal>(AJTSFacilityPowerReveal::StaticClass(), Reveal->GetActorTransform());
        InterruptFlag = FName(*FString::Printf(TEXT("TestRevealInterrupt%d"), Interruption));
        Fixture->Conditions->Requirements.AddDefaulted_GetRef().Id = InterruptFlag;
        Fixture->CompletedFlag = FName(*FString::Printf(TEXT("TestRevealInterruptPlayed%d"), Interruption));
        Fixture->FinishSpawning(Reveal->GetActorTransform());
        Mark = World->GetTimeSeconds();
    }

    void BeginInterruption()
    {
        Expedition->SetFacilityFlag(InterruptFlag);
        Test.TestTrue(TEXT("The interruption starts during the incoming blend with both locks held"),
            PC->GetViewTarget() == Fixture && PC->IsMoveInputIgnored() && PC->IsLookInputIgnored());
        if (Interruption == 0)
            Fixture->Destroy();
        else if (Interruption == 1)
            Pawn->GetHealthComponent()->RestoreAuthoritativeHealth(0.f);
        else
        {
            FActorSpawnParameters Spawn;
            Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            auto* Ship = World->SpawnActor<AJTSSpacecraftActor>(Pawn->GetActorLocation(), Pawn->GetActorRotation(), Spawn);
            Test.TestTrue(TEXT("Passenger boarding interrupts the reveal"), Ship && Pawn->EnterBoardedState(Ship));
        }
        Mark = World->GetTimeSeconds();
    }

    FAutomationTestBase& Test;
    const FString SavePrefix;
    const bool bCapture;
    FDelegateHandle InitializeSave;
    TStrongObjectPtr<ULevelEditorPlaySettings> PlaySettings;
    UWorld* World = nullptr;
    APlayerController* PC = nullptr;
    AJTSCharacter* Pawn = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    AJTSFacilityPowerReveal* Reveal = nullptr;
    AJTSFacilityPowerReveal* Fixture = nullptr;
    AJTSDoorNeonSign* Sign = nullptr;
    EStage Stage = EStage::Launch;
    double Deadline = 0.;
    double Mark = 0.;
    bool bReload = false;
    int32 Interruption = 0;
    FName InterruptFlag;
    FString CapturePath;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsSeedVaultRevealTest, "JTS.Mars.SeedVaultReveal.SavedMap",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsSeedVaultRevealTest::RunTest(const FString&)
{
    const FString SavePrefix = TEXT("SeedVaultRevealPIE_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FSeedVaultRevealPIE>(*this, SavePrefix));
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([SavePrefix]
    {
        if (GEditor->PlayWorld) return false;
        UGameplayStatics::DeleteGameInSlot(SavePrefix + TEXT("_04"), 0);
        return true;
    }));
    return true;
}

#endif
