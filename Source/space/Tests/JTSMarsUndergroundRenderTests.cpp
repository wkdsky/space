#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "CoreGlobals.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "Widgets/SWindow.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "Engine/PointLight.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "HAL/FileManager.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Math/RotationMatrix.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "HardwareInfo.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#include "UnrealClient.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSCharacterVitalsVisualComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "space/UI/JTSNavigationMapModel.h"
#include "space/UI/JTSPrototypeHUD.h"
#include "space/UI/JTSPrototypeHUDWidget.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/Planets/Mars/JTSMarsUndergroundVisuals.h"
#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEnemySettlement.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
	template <typename T>
	T* FindStageActor(UWorld* World, const TCHAR* Label)
	{
		for (TActorIterator<T> It(World); It; ++It)
			if (It->GetActorLabel() == Label) return *It;
		return nullptr;
	}

	class FStageR2Capture : public IAutomationLatentCommand
	{
	public:
		FStageR2Capture(FAutomationTestBase& InTest, TSharedRef<FString> InSavePrefix)
			: Test(InTest), SavePrefix(MoveTemp(InSavePrefix)) {}

		bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (!Settings)
			{
				Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
				Settings->SetPlayNetMode(PIE_Standalone);
				Settings->SetPlayNumberOfClients(1);
				Settings->SetRunUnderOneProcess(true);
				Settings->bLaunchSeparateServer = false;
				Settings->EnableGameSound = false;
				Settings->NewWindowWidth = 1600;
				Settings->NewWindowHeight = 900;
				FRequestPlaySessionParams Request;
				Request.EditorPlaySettings = Settings.Get();
				Request.GlobalMapOverride = TEXT("/Game/Space/Maps/L_SpaceWorld");
				Request.GameModeOverride = AJTSGameplayGameModeBase::StaticClass();
				Request.bAllowOnlineSubsystem = false;
				GEditor->RequestPlaySession(Request);
				Deadline = Now + 90.;
				return false;
			}
			if (!World)
			{
				UWorld* Candidate = GEditor->PlayWorld;
				if (Candidate && Candidate->GetGameViewport() && Candidate->GetFirstPlayerController())
				{
					World = Candidate;
					Deadline = Now + 45.;
					WaitUntil = Now + 4.;
					return !Setup();
				}
				if (Now < Deadline) return false;
				Test.AddError(TEXT("Stage R2 requires a running L_SpaceWorld PIE viewport."));
				return true;
			}
			if (Index == UE_ARRAY_COUNT(Names)) return true;
			if (Index == 2 && !bRequested)
			{
				// Let temporal lighting settle after a fault pulse or camera cut.
				if (Flickers.ContainsByPredicate([](const AJTSFaultyFlickerLight* Light)
				{
					return Light->FlashLight->IsVisible();
				}))
				{
					WaitUntil = FMath::Max(WaitUntil, Now + .9);
				}
				if (Now >= Deadline)
				{
					Test.AddError(TEXT("The B1 fault lights did not settle for the dark frame."));
					return true;
				}
			}
			if (Now < WaitUntil) return false;
			const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/StageR2") / Names[Index]);
			if (bRequested)
			{
				if (IFileManager::Get().FileSize(*Path) <= 0)
				{
					if (Now < Deadline) return false;
					Test.AddError(FString::Printf(TEXT("PIE viewport did not write %s"), *Path));
					return true;
				}
				UGameplayStatics::SetGamePaused(World, false);
				Test.AddInfo(FString::Printf(TEXT("Rendered %s"), *Path));
				++Index;
				bRequested = false;
				WaitUntil = Now + 1.2;
				Deadline = Now + 30.;
				if (Index == 1)
				{
					Test.TestTrue(TEXT("Authority sets the B1 restart flag"), Expedition->SetFacilityFlag(TEXT("Mars_B1_Restarted")));
					VerifyAccess(true);
				}
				else if (Index == 2)
				{
					Expedition->ClearFacilityFlag(TEXT("Mars_B1_Restarted"));
					VerifyAccess(false);
					ViewRoom(false);
				}
				else if (Index == 3) ViewRoom(true);
				return false;
			}
			if (Index >= 2)
			{
				const bool bFlash = Index == 3;
				if (bFlash && !Flickers[0]->FlashLight->IsVisible())
				{
					if (Now < Deadline) return false;
					Test.AddError(TEXT("The B1 fault lights did not enter the requested phase."));
					return true;
				}
				// Freeze the sampled production light state for the viewport readback.
				UGameplayStatics::SetGamePaused(World, true);
			}
			IFileManager::Get().Delete(*Path, false, true, true);
			FScreenshotRequest::RequestScreenshot(Path, false, false, false);
			Deadline = Now + 15.;
			bRequested = true;
			return false;
		}

	private:
		bool Setup()
		{
			const auto* HubFloor = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_Hub_Floor"));
			const auto* B1Floor = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_B1_Floor"));
			auto* Planet = FindStageActor<AJTSPlanetAnchor>(World, TEXT("Mars_PlanetAnchor"));
			Beacon = FindStageActor<AJTSControlBeaconLight>(World, TEXT("MC_R2_B1_Beacon"));
			for (const int32 i : {1, 4})
			{
				const FString Label = FString::Printf(TEXT("MC_R2_B1_Flicker_%d"), i);
				if (auto* Light = FindStageActor<AJTSFaultyFlickerLight>(World, *Label)) Flickers.Add(Light);
			}
			if (!Test.TestTrue(TEXT("Rebuilt Mars production fixtures"), HubFloor && B1Floor && Planet && Beacon && Flickers.Num() == 2))
				return false;
			HubFrame = FTransform(HubFloor->GetActorQuat(), HubFloor->GetActorLocation() + HubFloor->GetActorUpVector() * 20);
			B1Frame = FTransform(B1Floor->GetActorQuat(), B1Floor->GetActorLocation() + B1Floor->GetActorUpVector() * 20);
			Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
			*SavePrefix = TEXT("StageR2PIE_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
			Expedition->SaveSlotPrefix = *SavePrefix;
			Expedition->SaveSlotName = *SavePrefix;
			Expedition->SetFacilityFlag(TEXT("Mars_Power"));
			Expedition->ClearFacilityFlag(TEXT("Mars_B1_Restarted"));
			VerifyAccess(false);

			auto* Controller = World->GetFirstPlayerController();
			if (APawn* DefaultPawn = Controller->GetPawn())
			{
				DefaultPawn->SetActorHiddenInGame(true);
				DefaultPawn->SetActorEnableCollision(false);
			}
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Camera = World->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
			auto* Lens = Camera->GetCameraComponent();
			Lens->SetConstraintAspectRatio(false);
			Lens->PostProcessSettings.bOverride_AutoExposureMethod = true;
			Lens->PostProcessSettings.AutoExposureMethod = AEM_Manual;
			Lens->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
			Lens->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
			Lens->PostProcessSettings.bOverride_AutoExposureBias = true;
			Lens->PostProcessSettings.AutoExposureBias = 0.f;
			Lens->PostProcessSettings.bOverride_BloomIntensity = true;
			Lens->PostProcessSettings.BloomIntensity = .3f;
			Controller->SetViewTarget(Camera);
			SetCamera(HubFrame, FVector(860, 0, 240), FVector(-850, 0, 485), 117.f);

			auto* CharacterClass = LoadClass<AJTSCharacter>(nullptr,
				TEXT("/Game/Space/Blueprints/Player/BP_JTSPlayer_Casual_2.BP_JTSPlayer_Casual_2_C"));
			if (!Test.TestNotNull(TEXT("Casual_2 character Blueprint"), CharacterClass)) return false;
			const FRotator Facing = FRotationMatrix::MakeFromXZ(B1Frame.GetUnitAxis(EAxis::Y), B1Frame.GetUnitAxis(EAxis::Z)).Rotator();
			auto* Character = World->SpawnActor<AJTSCharacter>(CharacterClass, B1Frame.TransformPosition(FVector(-18, -3080, 96)), Facing, Spawn);
			if (!Test.TestNotNull(TEXT("Player avatar in B1"), Character)) return false;
			Character->SetGameplayPlanet(Planet);
			Character->InitializePlanetFrame();
			Character->GetCharacterMovement()->DisableMovement();
			Character->GetMesh()->SetOwnerNoSee(false);
			Character->GetVitalsComponent()->RestoreVitals(100.f, 100.f);
			auto* Visual = Character->FindComponentByClass<UJTSCharacterVitalsVisualComponent>();
			Visual->RefreshVisibility();
			const int32 Slot = Character->GetMesh()->GetMaterialIndex(TEXT("M_JTS_RigBars"));
			Test.TestTrue(TEXT("Production backpack has both vitals gauges"), Slot != INDEX_NONE && Character->GetMesh()->GetMaterial(Slot));
			Avatar = Character;
			IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("Screenshots/StageR2")), true);
			return true;
		}

		void VerifyAccess(bool bB1Cleared)
		{
			for (const TCHAR* Name : {TEXT("B1"), TEXT("B2"), TEXT("B3"), TEXT("B4")})
			{
				const FString Label = FString::Printf(TEXT("MC_R2_Hub_%s_Neon"), Name);
				const auto* Sign = FindStageActor<AJTSDoorNeonSign>(World, *Label);
				const bool bGreen = bB1Cleared && FCString::Strcmp(Name, TEXT("B1")) == 0;
				Test.TestTrue(*FString::Printf(TEXT("%s is %s"), Name, bGreen ? TEXT("green") : TEXT("red")),
					Sign && Sign->Neon->GetMaterial(0) == (bGreen ? Sign->ClearedMaterial.Get() : Sign->LockedMaterial.Get()));
			}
			const auto* VaultSign = FindStageActor<AJTSDoorNeonSign>(World, TEXT("MC_R2_Hub_SeedVault_Neon"));
			if (Test.TestNotNull(TEXT("Vault sign"), VaultSign))
			{
				Test.TestEqual(TEXT("Vault sign has four lights"), VaultSign->ClearedFlags.Num(), 4);
				for (int32 SlotIndex = 0; SlotIndex < 4; ++SlotIndex)
				{
					const auto* Slot = VaultSign->GetNeonSlot(SlotIndex);
					const bool bGreen = bB1Cleared && SlotIndex == 0;
					Test.TestTrue(TEXT("Each visible vault light shows its own wing status"),
						Slot && Slot->IsVisible() && Slot->GetMaterial(0)
						== (bGreen ? VaultSign->ClearedMaterial.Get() : VaultSign->LockedMaterial.Get()));
				}
			}
			if (bB1Cleared)
				Test.TestTrue(TEXT("B1 control beacon holds green"), Beacon->Lens->GetMaterial(0) == Beacon->OnlineMaterial.Get());
		}

		void ViewRoom(bool bFlash)
		{
			const FVector Eye = bFlash ? FVector(250, -3440, 244) : FVector(120, -3450, 160);
			const FVector Target = bFlash ? FVector(-1350, -380, 375) : FVector(15, 650, 300);
			SetCamera(B1Frame, Eye, Target, bFlash ? 104.f : 74.f);
			if (!bFlash)
			{
				const auto* DebugLight = FindObject<UPointLightComponent>(Avatar.Get(), TEXT("DebugBodyLight"));
				Test.TestTrue(TEXT("No debug body lighting in the actual B1 interior"), DebugLight && !DebugLight->IsVisible());
				Test.TestTrue(TEXT("Camera is inside the authored B1 zone"), AJTSInteriorZone::FindAt(World, Camera->GetActorLocation()) != nullptr);
			}
		}

		void SetCamera(const FTransform& Frame, const FVector& Position, const FVector& Target, float Fov)
		{
			const FVector Eye = Frame.TransformPosition(Position);
			const FVector Direction = Frame.TransformPosition(Target) - Eye;
			Camera->SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(Direction, Frame.GetUnitAxis(EAxis::Z)).Rotator());
			Camera->GetCameraComponent()->SetFieldOfView(Fov);
		}

		static constexpr const TCHAR* Names[] = {TEXT("stageR2_hub_red_doors.png"), TEXT("stageR2_hub_b1_green.png"),
			TEXT("stageR2_b1_pitch_dark.png"), TEXT("stageR2_b1_flicker_flash.png")};
		FAutomationTestBase& Test;
		TSharedRef<FString> SavePrefix;
		TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
		UWorld* World = nullptr;
		UJTSExpeditionSubsystem* Expedition = nullptr;
		ACameraActor* Camera = nullptr;
		AJTSControlBeaconLight* Beacon = nullptr;
		TWeakObjectPtr<AJTSCharacter> Avatar;
		TArray<AJTSFaultyFlickerLight*> Flickers;
		FTransform HubFrame;
		FTransform B1Frame;
		double Deadline = 0.;
		double WaitUntil = 0.;
		int32 Index = 0;
		bool bRequested = false;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSStageR2Render, "JTS.Rendering.StageR2MarsUnderground",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSStageR2Render::RunTest(const FString&)
{
	if (!TestTrue(TEXT("Stage R2 requires rendering"), GEditor && FApp::CanEverRender())) return false;
	const auto SavePrefix = MakeShared<FString>();
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FStageR2Capture>(*this, SavePrefix));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([SavePrefix]
	{
		if (GEditor->PlayWorld) return false;
		if (SavePrefix->IsEmpty()) return true;
		UGameplayStatics::DeleteGameInSlot(*SavePrefix, 0);
		for (int32 Slot = 1; Slot <= 4; ++Slot)
			UGameplayStatics::DeleteGameInSlot(FString::Printf(TEXT("%s_%02d"), **SavePrefix, Slot), 0);
		return true;
	}));
	return true;
}

namespace
{
	class FStageR3Capture : public IAutomationLatentCommand
	{
	public:
		FStageR3Capture(FAutomationTestBase& InTest, TSharedRef<FString> InSavePrefix, bool bFinal = false)
			: Test(InTest), SavePrefix(MoveTemp(InSavePrefix)), bStageR4(bFinal), bScreenMessages(GAreScreenMessagesEnabled) {}

		~FStageR3Capture() override { GAreScreenMessagesEnabled = bScreenMessages; }

		bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (!Settings)
			{
				Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
				Settings->SetPlayNetMode(PIE_Standalone);
				Settings->SetPlayNumberOfClients(1);
				Settings->SetRunUnderOneProcess(true);
				Settings->bLaunchSeparateServer = false;
				Settings->EnableGameSound = false;
				Settings->NewWindowWidth = 1600;
				Settings->NewWindowHeight = 900;
				FRequestPlaySessionParams Request;
				Request.EditorPlaySettings = Settings.Get();
				Request.GlobalMapOverride = TEXT("/Game/Space/Maps/L_SpaceWorld");
				Request.GameModeOverride = AJTSGameplayGameModeBase::StaticClass();
				Request.bAllowOnlineSubsystem = false;
				GEditor->RequestPlaySession(Request);
				Deadline = Now + 90;
				return false;
			}
			if (!World)
			{
				UWorld* Candidate = GEditor->PlayWorld;
				if (!Candidate || !Candidate->GetGameViewport() || !Candidate->GetFirstPlayerController())
					return Now >= Deadline && Fail(TEXT("L_SpaceWorld PIE viewport did not start."));
				World = Candidate;
				if (!Setup()) return true;
				PrepareShot(Now);
			}
			if (Now < WaitUntil) return false;
			if (bStageR4 && Index == 0
				&& (!PoolFlash->FlashLight->IsVisible() || PoolBeacon->Lens->GetMaterial(0) != PoolBeacon->OfflineMaterial))
				return Now >= Deadline && Fail(TEXT("No simultaneous B3 fault-light pulse and red control beacon."));
			if (!bStageR4 && Index < 2 && (!WorkLight->Light->IsVisible() || (Index == 0 && Beacon->LocalLight->Intensity == 0)))
				return Now >= Deadline && Fail(TEXT("No active B1 work light and beacon frame."));
			if (!bStageR4 && Index == 1 && !Avatar->GetCharacterMovement()->IsMovingOnGround())
				return Now >= Deadline && Fail(TEXT("B1 avatar did not land after the jump."));
			if (!bStageR4 && Index == 1 && !bVerifiedLanding)
			{
				const FVector Foot = Avatar->GetActorLocation() - Frames[0].GetUnitAxis(EAxis::Z)
					* Avatar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
				Test.AddInfo(FString::Printf(TEXT("B1 jump landing relative to the table %s"),
					*Frames[0].InverseTransformVectorNoScale(Foot - TableTop).ToCompactString()));
				Test.TestTrue(TEXT("B1 avatar landed on the table and its head is above the fog"),
					FVector::Dist(Foot, TableTop) < 72
					&& !Fog->ContainsSporeFog(AJTSFacilityHazard::GetSporeSampleLocation(*Avatar)));
				bVerifiedLanding = true;
			}
			if (!bStageR4 && Index == 3 && !PoolFlash->FlashLight->IsVisible())
				return Now >= Deadline && Fail(TEXT("No B3 fault-light pulse captured."));
			if (!bStageR4 && Index == 4 && (!Turner->bRunning || !Turner->Headlight->IsVisible()))
				return Now >= Deadline && Fail(TEXT("B4 turner did not start its headlight."));
			auto* Viewport = World->GetGameViewport()->Viewport;
			const FIntPoint Size = Viewport ? Viewport->GetSizeXY() : FIntPoint::ZeroValue;
			if (Size.X < 1600 || Size.Y < 900)
				return Now >= Deadline && Fail(TEXT("The PIE viewport did not finish sizing."));
			Viewport->Draw(false);
			TArray<FColor> Pixels;
			if (!GetViewportScreenShot(Viewport, Pixels) || Pixels.Num() != Size.X * Size.Y)
				return Now >= Deadline && Fail(TEXT("Could not read the rendered PIE viewport."));
			for (auto& Pixel : Pixels) Pixel.A = 255;
			if (bStageR4 && Index >= 1)
			{
				// Each view stays on its sign's side of the lift, so the shaft never crosses the shot.
				if (Index == 1) HubPixels.SetNumUninitialized(Pixels.Num());
				if (HubPixels.Num() != Pixels.Num() || Size.X % 2 || Size.Y % 2)
					return Fail(TEXT("The Hub atlas requires four even, identically sized views."));
				const int32 TileWidth = Size.X / 2;
				const int32 TileHeight = Size.Y / 2;
				const int32 TileOrigin = ((Index - 1) / 2) * TileHeight * Size.X + ((Index - 1) % 2) * TileWidth;
				for (int32 Y = 0; Y < TileHeight; ++Y)
					for (int32 X = 0; X < TileWidth; ++X)
						HubPixels[TileOrigin + Y * Size.X + X] = Pixels[Y * 2 * Size.X + X * 2];
				if (Index < 4)
				{
					++Index;
					PrepareShot(Now);
					return false;
				}
				if (!FImageUtils::SaveImageByExtension(*Path, FImageView(HubPixels.GetData(), Size.X, Size.Y)))
					return Fail(FString::Printf(TEXT("Could not save %s"), *Path));
				Test.AddInfo(FString::Printf(TEXT("Rendered all four Hub approaches into %s"), *Path));
				return true;
			}
			if (!FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)))
				return Fail(FString::Printf(TEXT("Could not save %s"), *Path));
			Test.AddInfo(FString::Printf(TEXT("Rendered %s (%d x %d)"), *Path, Size.X, Size.Y));
			if (++Index == UE_ARRAY_COUNT(Names)) return true;
			PrepareShot(Now);
			return false;
		}

	private:
		bool Fail(const FString& Message)
		{
			Test.AddError(Message);
			return true;
		}

		bool Setup()
		{
			const TCHAR* FloorNames[] = {TEXT("MC_S22_B1_Floor"), TEXT("MC_S22_B2_Floor"),
				TEXT("MC_S22_B3_EntryPlatform"), TEXT("MC_S22_B4_Floor")};
			for (int32 I = 0; I < UE_ARRAY_COUNT(FloorNames); ++I)
			{
				auto* Floor = FindStageActor<AStaticMeshActor>(World, FloorNames[I]);
				if (!Test.TestNotNull(FloorNames[I], Floor)) return false;
				Frames[I] = FTransform(Floor->GetActorQuat(), Floor->GetActorLocation() + Floor->GetActorUpVector() * 20);
			}
			Fog = FindStageActor<AJTSFacilityHazard>(World, TEXT("MC_B1_Spores"));
			Beacon = FindStageActor<AJTSControlBeaconLight>(World, TEXT("MC_R2_B1_Beacon"));
			Table = FindStageActor<AStaticMeshActor>(World, TEXT("MC_MVP_B1_Parkour_01"));
			WorkLight = FindStageActor<AJTSWorkLight>(World, TEXT("MC_MVP_B1_WorkLight_1"));
			Zone = FindStageActor<AJTSGreenhouseLightZone>(World, TEXT("MC_MVP_B2_LightZone_0"));
			Pool = FindStageActor<AJTSIcePoolGrid>(World, TEXT("MC_MVP_B3_IcePoolGrid"));
			PoolFlash = FindStageActor<AJTSFaultyFlickerLight>(World, TEXT("MC_R2_B3_Flicker_1"));
			Turner = FindStageActor<AJTSWindrowTurner>(World, TEXT("MC_MVP_B4_Turner_01"));
			auto* Planet = FindStageActor<AJTSPlanetAnchor>(World, TEXT("Mars_PlanetAnchor"));
			auto* AvatarClass = LoadClass<AJTSCharacter>(nullptr,
				TEXT("/Game/Space/Blueprints/Player/BP_JTSPlayer_Casual_2.BP_JTSPlayer_Casual_2_C"));
			if (!Test.TestTrue(TEXT("Stage R3 production fixtures exist"),
				Fog && Beacon && Table && WorkLight && Zone && Pool && PoolFlash && Turner && Planet && AvatarClass)) return false;
			Frames[2] = Pool->GetTransform();
			Test.TestTrue(TEXT("PIE ice pool has 168 cells"), Pool->Cols == 12 && Pool->Rows == 14 && Pool->GetCellCollision(167));

			Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
			*SavePrefix = FString(bStageR4 ? TEXT("StageR4PIE_") : TEXT("StageR3PIE_")) + FGuid::NewGuid().ToString(EGuidFormats::Digits);
			Expedition->SaveSlotPrefix = *SavePrefix;
			Expedition->SaveSlotName = *SavePrefix;
			Expedition->SetFacilityFlag(TEXT("Mars_Power"));
			Expedition->ClearFacilityFlag(TEXT("Mars_B1_Restarted"));
			Expedition->ClearFacilityFlag(TEXT("Mars_B2_Restarting"));
			Expedition->ClearFacilityFlag(TEXT("Mars_B4_Restarted"));
			if (bStageR4)
			{
				const auto* Hub = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_Hub_Floor"));
				PoolBeacon = FindStageActor<AJTSControlBeaconLight>(World, TEXT("MC_R2_B3_Beacon"));
				if (!Test.TestTrue(TEXT("R4 Hub floor and B3 control beacon"), Hub && PoolBeacon)) return false;
				HubFrame = FTransform(Hub->GetActorQuat(), Hub->GetActorLocation() + Hub->GetActorUpVector() * 20);
				Expedition->ClearFacilityFlag(TEXT("Mars_B3_Restarted"));
			}

			auto* Controller = World->GetFirstPlayerController();
			if (APawn* DefaultPawn = Controller->GetPawn())
			{
				DefaultPawn->SetActorHiddenInGame(true);
				DefaultPawn->SetActorEnableCollision(false);
			}
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			const FVector WorkPosition = WorkLight->GetActorLocation() - Frames[0].GetUnitAxis(EAxis::X) * 153
				+ Frames[0].GetUnitAxis(EAxis::Z) * 96;
			const FRotator TowardNorth = FRotationMatrix::MakeFromXZ(Frames[0].GetUnitAxis(EAxis::Y),
				Frames[0].GetUnitAxis(EAxis::Z)).Rotator();
			Avatar = World->SpawnActor<AJTSCharacter>(AvatarClass, WorkPosition, TowardNorth, Spawn);
			if (!Test.TestNotNull(TEXT("Stage R3 avatar"), Avatar)) return false;
			Avatar->SetGameplayPlanet(Planet);
			Avatar->InitializePlanetFrame();
			Avatar->GetCharacterMovement()->DisableMovement();
			Avatar->GetMesh()->SetOwnerNoSee(false);
			Avatar->GetVitalsComponent()->RestoreVitals(100, 100);
			Avatar->SetActorHiddenInGame(true);
			for (const TCHAR* Label : {TEXT("MC_MVP_B1_WorkLight_2"), TEXT("MC_MVP_B1_WorkLight_3")})
			{
				auto* Additional = FindStageActor<AJTSWorkLight>(World, Label);
				if (!Additional) continue;
				Avatar->SetActorLocation(Additional->GetActorLocation() + Frames[0].GetUnitAxis(EAxis::X) * 160
					+ Frames[0].GetUnitAxis(EAxis::Z) * 96);
				Additional->Interact_Implementation(Avatar);
			}
			Avatar->SetActorLocation(WorkPosition);
			WorkLight->Interact_Implementation(Avatar);
			Test.TestTrue(TEXT("Avatar can activate the B1 work light from the aisle"), WorkLight->bActive);

			Camera = World->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
			GAreScreenMessagesEnabled = false;
			auto* Lens = Camera->GetCameraComponent();
			Lens->SetConstraintAspectRatio(false);
			auto& Post = Lens->PostProcessSettings;
			Post.bOverride_AutoExposureMethod = true;
			Post.AutoExposureMethod = AEM_Manual;
			Post.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
			Post.AutoExposureApplyPhysicalCameraExposure = false;
			Post.bOverride_AutoExposureBias = true;
			Post.AutoExposureBias = 0.f;
			Post.bOverride_BloomIntensity = true;
			Post.BloomIntensity = .25f;
			Controller->SetViewTarget(Camera);
			IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir()
				/ (bStageR4 ? TEXT("Screenshots/StageR4") : TEXT("Screenshots/StageR3"))), true);
			return true;
		}

		void PrepareShot(double Now)
		{
			WaitUntil = Now + (Index == 0 ? 3.5 : 1.15);
			Deadline = Now + 50.;
			if (bStageR4)
			{
				Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/StageR4")
					/ (Index == 0 ? TEXT("stageR4_b3_dark_pool.png") : TEXT("stageR4_hub_all_cleared.png")));
				if (Index == 0)
				{
					View(Frames[2], FVector(-950, -3160, 760), FVector(450, 240, -60), 91);
					const int32 Cell = Pool->CellAt(Frames[2].TransformPosition(FVector(200, -1800, 0)));
					Test.TestTrue(TEXT("B3 lighting sample includes cracked ice and a dark water cell"),
						Pool->DamageCell(Cell, 78.f) && Pool->GetCellState(Cell) == EJTSIceCellState::Cracked
						&& Pool->DamageCell(Cell + 1, 100.f) && Pool->GetCellState(Cell + 1) == EJTSIceCellState::Broken
						&& Pool->DamageCell(Cell + Pool->Cols + 1, 78.f));
				}
				else
				{
					if (Index == 1)
						for (int32 Wing = 1; Wing <= 4; ++Wing)
						{
							const FName Flag(*FString::Printf(TEXT("Mars_B%d_Restarted"), Wing));
							const FString Label = FString::Printf(TEXT("MC_R2_Hub_B%d_Neon"), Wing);
							const auto* Sign = FindStageActor<AJTSDoorNeonSign>(World, *Label);
							Test.TestTrue(*Label, Expedition->SetFacilityFlag(Flag) && Sign
								&& Sign->Neon->GetMaterial(0) == Sign->ClearedMaterial);
						}
					const FVector Directions[] = {FVector(-1,0,0), FVector(1,0,0), FVector(0,1,0), FVector(0,-1,0)};
					const FVector Out = Directions[Index - 1];
					const FVector Tangent = FVector::CrossProduct(FVector::UpVector, Out);
					View(HubFrame, Out * 360 + Tangent * 250 + FVector(0, 0, 425),
						Out * 907 + FVector(0, 0, 490), 85);
				}
				return;
			}
			Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/StageR3") / Names[Index]);
			switch (Index)
			{
			case 0:
				View(0, FVector(-20, -3530, 288), FVector(25, 310, 245), 79);
				break;
			case 1:
			{
				const auto Up = Frames[0].GetUnitAxis(EAxis::Z);
				Test.TestTrue(TEXT("Standing on the floor is inside the spore layer"),
					Fog->ContainsSporeFog(AJTSFacilityHazard::GetSporeSampleLocation(*Avatar)));
				const auto Right = Frames[0].GetUnitAxis(EAxis::X);
				TableTop = Table->GetActorLocation() + Up * (Table->GetActorScale3D().Z * 50.);
				FVector Start = Frames[0].InverseTransformPosition(TableTop) + FVector(185, 0, 0);
				Start.Z = Avatar->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 1;
				Avatar->SetActorLocation(Frames[0].TransformPosition(Start), false, nullptr, ETeleportType::TeleportPhysics);
				Avatar->SetActorHiddenInGame(false);
				auto* Movement = Avatar->GetCharacterMovement();
				Movement->bRunPhysicsWithNoController = true;
				Movement->SetMovementMode(MOVE_Walking);
				Avatar->LaunchCharacter(Up * Movement->JumpZVelocity - Right * 425., true, true);
				WaitUntil = Now + 1.6;
				View(0, FVector(-65, -3470, 247), Frames[0].InverseTransformPosition(TableTop) + FVector(0, 50, 59), 63);
				break;
			}
			case 2:
				Avatar->SetActorHiddenInGame(true);
				Zone->ForceLight(true);
				Test.TestTrue(TEXT("One active greenhouse zone"), Zone->bLit);
				View(1, FVector(740, -3120, 760), FVector(-1280, -2280, 90), 98);
				break;
			case 3:
				View(2, FVector(-950, -3160, 760), FVector(450, 240, -60), 91);
				break;
			case 4:
				Expedition->SetFacilityFlag(TEXT("Mars_B4_Restarting"));
				View(3, FVector(-2460, -3230, 330), FVector(1450, -2290, 150), 96);
				break;
			default:
				break;
			}
		}

		void View(int32 Room, const FVector& Position, const FVector& Target, float Fov)
		{
			View(Frames[Room], Position, Target, Fov);
		}

		void View(const FTransform& Frame, const FVector& Position, const FVector& Target, float Fov)
		{
			Camera->SetActorLocationAndRotation(Frame.TransformPosition(Position),
				FRotationMatrix::MakeFromXZ(Frame.TransformVectorNoScale(Target - Position), Frame.GetUnitAxis(EAxis::Z)).Rotator());
			Camera->GetCameraComponent()->SetFieldOfView(Fov);
		}

		static constexpr const TCHAR* Names[] = {
			TEXT("stageR3_b1_fog_parkour.png"), TEXT("stageR3_b1_on_table_safe.png"), TEXT("stageR3_b2_dark_contrast.png"),
			TEXT("stageR3_b3_enlarged_pool.png"), TEXT("stageR3_b4_turner_beams.png")};
		FAutomationTestBase& Test;
		TSharedRef<FString> SavePrefix;
		TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
		UWorld* World = nullptr;
		UJTSExpeditionSubsystem* Expedition = nullptr;
		ACameraActor* Camera = nullptr;
		AJTSCharacter* Avatar = nullptr;
		AJTSFacilityHazard* Fog = nullptr;
		AJTSControlBeaconLight* Beacon = nullptr;
		AStaticMeshActor* Table = nullptr;
		AJTSWorkLight* WorkLight = nullptr;
		AJTSGreenhouseLightZone* Zone = nullptr;
		AJTSIcePoolGrid* Pool = nullptr;
		AJTSFaultyFlickerLight* PoolFlash = nullptr;
		AJTSControlBeaconLight* PoolBeacon = nullptr;
		AJTSWindrowTurner* Turner = nullptr;
		FTransform Frames[4];
		FTransform HubFrame;
		TArray<FColor> HubPixels;
		FVector TableTop = FVector::ZeroVector;
		FString Path;
		double Deadline = 0.;
		double WaitUntil = 0.;
		int32 Index = 0;
		bool bVerifiedLanding = false;
		bool bStageR4;
		bool bScreenMessages;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSStageR3Render, "JTS.Rendering.StageR3MarsUnderground",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSStageR4Render, "JTS.Rendering.StageR4MarsUnderground",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

static bool StartUndergroundCapture(FAutomationTestBase& Test, bool bStageR4)
{
	if (!Test.TestTrue(TEXT("Mars capture requires a real D3D12 RHI"), GEditor && FApp::CanEverRender()
		&& FHardwareInfo::GetHardwareInfo(NAME_RHI) == TEXT("D3D12"))) return false;
	const auto SavePrefix = MakeShared<FString>();
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FStageR3Capture>(Test, SavePrefix, bStageR4));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([SavePrefix]
	{
		if (GEditor->PlayWorld) return false;
		if (!SavePrefix->IsEmpty())
		{
			UGameplayStatics::DeleteGameInSlot(*SavePrefix, 0);
			for (int32 Slot = 1; Slot <= 4; ++Slot)
				UGameplayStatics::DeleteGameInSlot(FString::Printf(TEXT("%s_%02d"), **SavePrefix, Slot), 0);
		}
		return true;
	}));
	return true;
}

bool FJTSStageR3Render::RunTest(const FString&) { return StartUndergroundCapture(*this, false); }
bool FJTSStageR4Render::RunTest(const FString&) { return StartUndergroundCapture(*this, true); }

namespace
{
	class FMarsAccessCapture : public IAutomationLatentCommand
	{
	public:
		FMarsAccessCapture(FAutomationTestBase& InTest, TSharedRef<FString> InSavePrefix, bool bDesignReview = false, bool bBaseRound2 = false)
			: Test(InTest), SavePrefix(MoveTemp(InSavePrefix)),
			  Output(FPaths::ProjectSavedDir() / (bDesignReview ? TEXT("Screenshots/DesignReview_MarsBase_Fixes")
				  : TEXT("Screenshots/Verify_MarsAccess_Round2"))),
			  bReview(bDesignReview || bBaseRound2), bBaseR2(bBaseRound2), bScreenMessages(GAreScreenMessagesEnabled)
		{
			if (bBaseR2) Output = FPaths::ProjectSavedDir() / TEXT("Screenshots/DesignReview_MarsBase_R2");
			FString ReviewOutput;
			if (bReview && !bBaseR2 && FParse::Value(FCommandLine::Get(), TEXT("MarsReviewCaptureDir="), ReviewOutput) && !ReviewOutput.IsEmpty())
				Output = MoveTemp(ReviewOutput);
		}
		~FMarsAccessCapture() override { GAreScreenMessagesEnabled = bScreenMessages; }

		bool Update() override
		{
			const double Now = FPlatformTime::Seconds();
			if (!Settings)
			{
				Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
				Settings->SetPlayNetMode(PIE_Standalone);
				Settings->SetPlayNumberOfClients(1);
				Settings->SetRunUnderOneProcess(true);
				Settings->bLaunchSeparateServer = false;
				Settings->EnableGameSound = false;
				Settings->NewWindowWidth = 1600;
				Settings->NewWindowHeight = 900;
				FRequestPlaySessionParams Request;
				Request.EditorPlaySettings = Settings.Get();
				Request.GlobalMapOverride = TEXT("/Game/Space/Maps/L_SpaceWorld");
				Request.GameModeOverride = AJTSGameplayGameModeBase::StaticClass();
				Request.bAllowOnlineSubsystem = false;
				GEditor->RequestPlaySession(Request);
				Began = Now;
				return false;
			}
			if (!World)
			{
				UWorld* Candidate = GEditor->PlayWorld;
				if (!Candidate || !Candidate->GetGameViewport() || !Candidate->GetFirstPlayerController()
					|| !Candidate->GetFirstPlayerController()->GetPawn())
					return Now - Began > 75 && Fail(TEXT("Mars Access PIE did not start."));
				World = Candidate;
				if (!Setup()) return true;
			}
			if (!Steps.IsValidIndex(Index)) return true;
			const FStep& Step = Steps[Index];
			if (!bPrepared)
			{
				Began = Now;
				bPrepared = true;
				if (Step.Prepare) Step.Prepare();
			}
			if (!bRequested && (Now - Began < Step.Delay || (Step.Ready && !Step.Ready())))
				return Now - Began > 45 && Fail(FString::Printf(TEXT("Timed out at %s"), *Step.Name));
			if (Step.Name.EndsWith(TEXT(".png")))
			{
				const FString Path = FPaths::ConvertRelativePathToFull(Output / Step.Name);
				if (!bRequested)
				{
					bRequested = true;
					if (Step.bHUD && !bReview)
					{
						IFileManager::Get().Delete(*Path, false, true);
						FScreenshotRequest::RequestScreenshot(Path, true, false, false);
						return false;
					}
					TArray<FColor> Pixels;
					FIntPoint Size;
					bool bRead = false;
					if (Step.bHUD)
					{
						auto& Slate = FSlateApplication::Get();
						World->GetGameViewport()->Viewport->Draw(false);
						const auto Widget = World->GetGameViewport()->GetGameViewportWidget();
						FIntVector SlateSize = FIntVector::ZeroValue;
						bRead = Widget && Slate.TakeScreenshot(Widget.ToSharedRef(), Pixels, SlateSize);
						Size = FIntPoint(SlateSize.X, SlateSize.Y);
					}
					else
					{
						auto* Viewport = World->GetGameViewport()->Viewport;
						Size = Viewport->GetSizeXY();
						Viewport->Draw(false);
						bRead = GetViewportScreenShot(Viewport, Pixels);
					}
					if (!bRead || Pixels.Num() != Size.X * Size.Y)
						return Fail(FString::Printf(TEXT("Could not read %s"), *Path));
					for (FColor& Pixel : Pixels) Pixel.A = 255;
					if (!FImageUtils::SaveImageByExtension(*Path, FImageView(Pixels.GetData(), Size.X, Size.Y)))
						return Fail(FString::Printf(TEXT("Could not save %s"), *Path));
				}
				if (IFileManager::Get().FileSize(*Path) <= 0)
					return Now - Began > 45 && Fail(FString::Printf(TEXT("Could not capture %s"), *Path));
				Test.AddInfo(Path);
			}
			++Index;
			bPrepared = bRequested = false;
			return false;
		}

	private:
		struct FStep
		{
			FString Name;
			TFunction<void()> Prepare;
			TFunction<bool()> Ready;
			double Delay = 0.;
			bool bHUD = false;
		};

		bool Fail(const FString& Message) { Test.AddError(Message); return true; }
		void Shot(FString Name, TFunction<void()> Prepare = {}, TFunction<bool()> Ready = {}, double Delay = 1., bool bHUD = false)
		{
			Steps.Add({MoveTemp(Name) + TEXT(".png"), MoveTemp(Prepare), MoveTemp(Ready), Delay, bHUD});
		}
		void Step(FString Name, TFunction<void()> Prepare, TFunction<bool()> Ready = {}, double Delay = 0.)
		{
			Steps.Add({MoveTemp(Name), MoveTemp(Prepare), MoveTemp(Ready), Delay});
		}
		void View(const FTransform& Frame, const FVector& Eye, const FVector& Subject, float Fov = 86.f)
		{
			Controller->SetViewTarget(Camera);
			Camera->SetActorLocationAndRotation(Frame.TransformPositionNoScale(Eye),
				FRotationMatrix::MakeFromXZ(Frame.TransformVectorNoScale(Subject - Eye), Frame.GetUnitAxis(EAxis::Z)).Rotator());
			Camera->GetCameraComponent()->SetFieldOfView(Fov);
			if (bBaseR2 && Controller->PlayerCameraManager) Controller->PlayerCameraManager->UpdateCamera(0.f);
		}
		void Place(const FVector& Position, const FVector& Target)
		{
			Avatar->GetCharacterMovement()->StopMovementImmediately();
			Avatar->SetActorLocation(Position, false, nullptr, ETeleportType::TeleportPhysics);
			Aim(Target);
		}
		void Aim(const FVector& Target)
		{
			const FVector Origin = Avatar->GetActorLocation();
			Avatar->SetActorRotation(FRotationMatrix::MakeFromZX(Mars->GetRadialUpVector(Origin), Target - Origin).Rotator());
			Avatar->InitializePlanetFrame();
		}
		void Key(const FKey& Input, EInputEvent Event)
		{
			Controller->InputKey(FInputKeyEventArgs::CreateSimulated(Input, Event, Event == IE_Pressed ? 1.f : 0.f));
		}
		void QueueTerminal(const FString& Wing)
		{
			auto* Terminal = FindStageActor<AJTSControlTerminal>(World, *(TEXT("MC_") + Wing + TEXT("_ControlTerminal")));
			auto* Floor = FindStageActor<AStaticMeshActor>(World, *(TEXT("MC_S22_") + Wing + TEXT("_Floor")));
			auto* Flash = FindStageActor<AJTSFaultyFlickerLight>(World, *(TEXT("MC_R2_") + Wing + TEXT("_Flicker_1")));
			if (!Terminal || !Floor || !Flash) { Test.AddError(TEXT("Missing terminal render fixture: ") + Wing); return; }
			const FTransform Frame(Floor->GetActorQuat(), Floor->GetActorLocation() + Floor->GetActorUpVector() * 20);
			const auto WideView = [this, Frame, Wing]
			{
				View(Frame, Wing == TEXT("B2") ? FVector(-730, -3190, 260) : FVector(-660, -3080, 260),
					FVector(-520, 2900, 340), 102.f);
			};
			const auto CloseView = [this, Terminal]
			{
				View(Terminal->GetActorTransform(), FVector(35, -250, 165), FVector(0, 20, 110), 60.f);
			};
			const auto ControlRoomView = [this, Terminal]
			{
				View(Terminal->GetActorTransform(), FVector(120, -475, 243), FVector(0, 20, 118), 86.f);
			};
			const auto LightsSet = [Terminal](bool bOn)
			{
				return Terminal->OnlineLights.Num() >= 4 && !Terminal->OnlineLights.ContainsByPredicate([bOn](const ALight* Light)
				{ return !Light || Light->GetLightComponent()->IsVisible() != bOn; });
			};
			Shot(Wing + TEXT("_wide_dormant"), WideView, [Flash, LightsSet] { return !Flash->FlashLight->IsVisible() && LightsSet(false); });
			Shot(Wing + TEXT("_control_room_dormant"), ControlRoomView);
			Shot(Wing + TEXT("_console_dormant"), CloseView);
			Shot(Wing + TEXT("_console_activating"), [this, Terminal, CloseView]
			{
				Terminal->ReadSeconds = 6.f;
				Place(Terminal->GetActorTransform().TransformPositionNoScale(FVector(0, -140, 98)), Terminal->GetActorLocation());
				Test.TestTrue(TEXT("The carried communicator enables activation"), Terminal->CanExecuteInteraction_Implementation(Avatar));
				Terminal->Interact_Implementation(Avatar);
				CloseView();
			}, [Terminal] { return Terminal->IsActivating() && Terminal->ElapsedSeconds > 1.f; });
			Step(Wing + TEXT(" terminal finishes and powers good lights"), {}, [Terminal, LightsSet] { return Terminal->IsOnline() && LightsSet(true); });
			Shot(Wing + TEXT("_console_online"), {}, {}, .65);
			Step(Wing + TEXT(" retrieve the released communicator"), {}, [this, Terminal]
			{
				if (Terminal->GetDockedItem().IsEmpty()) return true;
				if (!Terminal->CanExecuteInteraction_Implementation(Avatar)) return false;
				Terminal->Interact_Implementation(Avatar);
				return Terminal->GetDockedItem().IsEmpty();
			});
			Shot(Wing + TEXT("_control_room_online"), ControlRoomView);
			Shot(Wing + TEXT("_wide_online_fault_dark"), WideView, [Flash] { return !Flash->FlashLight->IsVisible(); });
			Shot(Wing + TEXT("_wide_online_fault_flash"), {}, [Flash] { return Flash->FlashLight->IsVisible(); }, .1);
		}
		void QueueElevator(AJTSPhysicalElevator& Lift, AJTSPhysicalElevatorButton& Cabin, AJTSPhysicalElevatorButton& UpperCall)
		{
			const FVector Upper = Lift.GetStopLocation(1), Lower = Lift.GetStopLocation(0);
			const FVector Forward = Lift.GetActorForwardVector(), Up = Lift.GetActorUpVector(), Side = Lift.GetActorRightVector();
			const FTransform Basis(Lift.GetActorQuat(), Lower);
			const auto At = [&Lift](int32 Stop) { return Lift.GetPhase() == EJTSElevatorPhase::Stopped && Lift.GetStop() == Stop; };
			const auto Move = [this, Forward](float Sign) { Avatar->AddMovementInput(Forward, Sign); };
			const auto CameraClear = [this, &Lift](const TCHAR* Label)
			{
				const auto* Boom = Avatar->FindComponentByClass<USpringArmComponent>();
				FVector Eye; FRotator Rot;
				Controller->GetPlayerViewPoint(Eye, Rot);
				const double Gap = FVector::Dist(Eye, Avatar->GetActorLocation());
				Test.TestTrue(Label, Controller->GetViewTarget() == Avatar && !Avatar->IsFirstPersonView()
					&& Boom && Boom->bDoCollisionTest && Boom->TargetArmLength <= Lift.CabinCameraArmLimit && Gap > 105);
			};
			Shot(TEXT("Lift_surface_exterior"), [this, Basis, &Lift]
			{
				const FVector Landing = Lift.UpperOffset;
				View(Basis, Landing + FVector(480, -550, 395), Landing + FVector(0, 0, 130), 71);
			});
			Shot(TEXT("Lift_third_person_enter_surface"), [this, Upper, Forward, Up]
			{
				Controller->SetViewTarget(Avatar);
				Avatar->SetActorHiddenInGame(false);
				Place(Upper + Forward * 410 + Up * 98, Upper + Up * 150);
			}, [this, &Lift, Move, Upper, Forward]
			{
				if (Avatar->GetMovementBaseObject() == Lift.CabinFloor
					&& FVector::DotProduct(Avatar->GetActorLocation() - Upper, Forward) < 65) return true;
				Move(-1.f);
				return false;
			}, .1, true);
			Shot(TEXT("Lift_surface_cabin_panel_and_minimap"), [this, &Cabin, Upper, Forward, Side, Up]
			{
				Avatar->GetCharacterMovement()->StopMovementImmediately();
				Place(Upper - Forward * 68 + Side * 45 + Up * 98, Cabin.GetActorLocation());
				Test.TestNull(TEXT("Surface cabin retains surface map"), AJTSInteriorZone::FindAt(World, Avatar->GetActorLocation()));
				FJTSNavigationMapModel Navigation;
				const auto Map = Navigation.Build(AJTSSpaceWorldManager::FindSpaceWorldManager(World), nullptr, Avatar);
				Test.TestTrue(TEXT("Navigation selects the Mars surface while standing inside the upper cabin"),
					Map.bGroundMap && !Map.bIndoor && Map.PlanetName == Mars->GetNavigationDisplayName().ToString());
			}, {}, .6, true);
			Shot(TEXT("Lift_cabin_panel_detail"), [this, Basis, &Lift, &Cabin, CameraClear]
			{
				CameraClear(TEXT("Normal third-person camera keeps distance inside cabin"));
				const auto* HUD = Cast<AJTSPrototypeHUD>(Controller->GetHUD());
				const auto* Widget = HUD ? HUD->GetPrototypeWidget() : nullptr;
				const auto* Navigation = Widget ? Cast<UJTSCruiseNavigationWidget>(Widget->GetWidgetFromName(TEXT("CruiseNavigation"))) : nullptr;
				Test.TestTrue(TEXT("The visible HUD is drawing the surface minimap"), Navigation && Navigation->IsVisible()
					&& Navigation->GetNavigationStage() == TEXT("Ground") && Navigation->GetSurfaceMapTexture());
				View(Basis, Lift.UpperOffset + FVector(35, 18, 175), Basis.InverseTransformPosition(Cabin.GetActorLocation()), 52);
			});
			Step(TEXT("Request lower landing from cabin"), [this, &Cabin]
			{
				Controller->SetViewTarget(Avatar);
				Aim(Cabin.GetActorLocation());
				Avatar->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(&Cabin);
			}, [&Lift] { return Lift.GetPhase() == EJTSElevatorPhase::Traveling; });
			Shot(TEXT("Lift_third_person_in_shaft"), {}, [&Lift, Upper]
			{
				return Lift.GetPhase() == EJTSElevatorPhase::Traveling && FVector::Dist(Lift.Cabin->GetComponentLocation(), Upper) > 350;
			}, .1, true);
			Step(TEXT("Ride reaches Hub"), {}, [this, &Lift, At] { return At(0) && Avatar->GetMovementBaseObject() == Lift.CabinFloor; });
			Shot(TEXT("Lift_third_person_exit_hub"), [this, Lower, Forward, Up] { Aim(Lower + Forward * 600 + Up * 145); },
				[this, Lower, Forward, Move]
			{
				if (FVector::DotProduct(Avatar->GetActorLocation() - Lower, Forward) > 385) return true;
				Move(1.f);
				return false;
			}, .1, true);
			Shot(TEXT("Lift_hub_exterior"), [this, Basis] { View(Basis, FVector(665, 385, 380), FVector(0, 0, 245), 80); });
			Shot(TEXT("Lift_surface_remote_call_prompt"), [this, &UpperCall, Forward, Up, Side]
			{
				Controller->SetViewTarget(Avatar);
				const FVector Target = UpperCall.GetActorLocation();
				Place(Target + Forward * 72 - Side * 64 - Up * 2, Target);
			}, [this, &UpperCall]
			{
				auto* Interaction = Avatar->FindComponentByClass<UInteractionComponent>();
				Interaction->RefreshInteractable();
				return Interaction->GetCurrentInteractable() == &UpperCall && UpperCall.CanExecuteInteraction_Implementation(Avatar);
			}, .8, true);
			Step(TEXT("Press E at the surface landing"), [this] { Key(EKeys::E, IE_Pressed); },
				[this, &Lift] { return Lift.GetPhase() == EJTSElevatorPhase::Closing; });
			Shot(TEXT("Lift_surface_remote_call_arrived"), [this, Basis, &Lift]
			{
				Key(EKeys::E, IE_Released);
				View(Basis, Lift.UpperOffset + FVector(675, -485, 350), Lift.UpperOffset + FVector(0, 0, 135), 70);
			}, [At] { return At(1); }, .1);
		}

		FVector2D QuickbarCenter(int32 SlotIndex) const
		{
			const auto* HUD = Cast<AJTSPrototypeHUD>(Controller->GetHUD());
			const auto* Root = HUD ? HUD->GetPrototypeWidget() : nullptr;
			const auto* Slot = Root ? Root->GetWidgetFromName(FName(*FString::Printf(TEXT("InventorySlot%d"), SlotIndex))) : nullptr;
			return Slot ? Slot->GetCachedGeometry().GetAbsolutePositionAtCoordinates(FVector2D(.5, .5)) : FVector2D::ZeroVector;
		}

		void BeginQuickbarDrag(int32 Source, const FVector2D& Position)
		{
			auto& Slate = FSlateApplication::Get();
			const auto Viewport = World->GetGameViewport()->GetGameViewportWidget();
			const auto Window = Viewport ? Slate.FindWidgetWindow(Viewport.ToSharedRef()) : nullptr;
			const FVector2D Start = QuickbarCenter(Source);
			Test.TestTrue(TEXT("Quickbar slot has a live Slate hit region"), Window.IsValid() && !Start.IsNearlyZero());
			if (!Window) return;
			Slate.SetCursorPos(Start);
			Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),
				FPointerEvent(0, Start, Start, {EKeys::LeftMouseButton}, EKeys::LeftMouseButton, 0.f, {}));
			Slate.SetCursorPos(Position);
			Slate.ProcessMouseMoveEvent(FPointerEvent(0, Position, Start, {EKeys::LeftMouseButton}, EKeys::Invalid, 0.f, {}));
		}

		void FinishQuickbarDrag(const FVector2D& Position)
		{
			FSlateApplication::Get().ProcessMouseButtonUpEvent(
				FPointerEvent(0, Position, Position, {}, EKeys::LeftMouseButton, 0.f, {}));
		}

		bool QueueDesignReview(AJTSPhysicalElevator& Lift, AJTSPhysicalElevatorButton& Cabin, UJTSExpeditionSubsystem& Expedition)
		{
			auto* B2Door = FindStageActor<AJTSAutomaticAccessDoor>(World, TEXT("MC_B2_LabAccess"));
			auto* B3Door = FindStageActor<AJTSAutomaticAccessDoor>(World, TEXT("MC_B3_LabAccess"));
			auto* Terminal = FindStageActor<AJTSControlTerminal>(World, TEXT("MC_B2_ControlTerminal"));
			auto* Pool = FindStageActor<AJTSIcePoolGrid>(World, TEXT("MC_MVP_B3_IcePoolGrid"));
			auto* Eggs = FindStageActor<AStaticMeshActor>(World, TEXT("MC_B3_IceEggs_1"));
			auto* FishSettlement = FindStageActor<AJTSPlanetEnemySettlement>(World, TEXT("MC_MVP_B3_PatrolFish"));
			auto* RollerSettlement = FindStageActor<AJTSPlanetEnemySettlement>(World, TEXT("MC_B1_Woodlice"));
			const auto* B1Floor = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_B1_Floor"));
			if (!B2Door || !B3Door || !Terminal || !Pool || !Eggs || !FishSettlement || !RollerSettlement || !B1Floor)
			{
				Fail(TEXT("Mars design review map fixtures are missing."));
				return false;
			}
			const FTransform Surface(Lift.GetActorQuat(), Lift.GetStopLocation(1));
			View(Surface, FVector(770, -460, 270), FVector(455, -55, 75), 61);
			Step(TEXT("Wait for the surface to render in the PIE viewport"), {}, {}, 4.);
			Step(TEXT("Set up live quickbar drag"), [this]
			{
				Avatar->GetPlayerState<AJTSPlayerState>()->RestoreProgression(10, 0, 0, 7, 0, 0);
				TArray<FJTSItemInstance> Items;
				Items.SetNum(9);
				Items[0] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
				Items[2] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Pickaxe);
				Inventory->RestoreItems(Items, 0);
				CastChecked<AJTSPlayerController>(Controller)->SetInventoryArrangementMode(true);
			});
			Shot(TEXT("01a_quickbar_drag"), [this]
			{
				BeginQuickbarDrag(0, QuickbarCenter(1) - FVector2D(0, 65));
			}, {}, .6, true);
			Shot(TEXT("01b_quickbar_moved_and_swapped"), [this]
			{
				FinishQuickbarDrag(QuickbarCenter(1));
				Test.TestEqual(TEXT("Drop on an empty slot moves the communicator"), Inventory->GetItemAtSlot(1).ItemId, EJTSItemId::PortableCommunicator);
				BeginQuickbarDrag(1, QuickbarCenter(2));
				FinishQuickbarDrag(QuickbarCenter(2));
				Test.TestTrue(TEXT("Drop on an occupied slot swaps the two items"),
					Inventory->GetItemAtSlot(2).ItemId == EJTSItemId::PortableCommunicator
					&& Inventory->GetItemAtSlot(1).ItemId == EJTSItemId::Pickaxe);
			}, {}, .4, true);
			Shot(TEXT("01c_quickbar_discard_rejected"), [this]
			{
				const FVector2D Outside = QuickbarCenter(2) - FVector2D(0, 140);
				BeginQuickbarDrag(2, Outside);
				FinishQuickbarDrag(Outside);
				Test.TestEqual(TEXT("Server keeps the protected communicator in its original slot"),
					Inventory->GetItemAtSlot(2).ItemId, EJTSItemId::PortableCommunicator);
			}, {}, .38, true);
			Step(TEXT("Discard the pickaxe and wait for it to settle"), [this]
			{
				const FGuid PickaxeId = Inventory->GetItemAtSlot(1).InstanceId;
				const FVector2D Outside = QuickbarCenter(1) - FVector2D(0, 140);
				BeginQuickbarDrag(1, Outside);
				FinishQuickbarDrag(Outside);
				Test.TestTrue(TEXT("Server removes the discarded pickaxe"), Inventory->GetItemAtSlot(1).IsEmpty());
				CastChecked<AJTSPlayerController>(Controller)->SetInventoryArrangementMode(false);
				for (TActorIterator<AJTSWorldPickupActor> It(World); It; ++It)
				{
					if (It->GetItemInstance().InstanceId != PickaxeId) continue;
					ReviewPickup = *It;
					break;
				}
			}, [this] { return IsValid(ReviewPickup) && ReviewPickup->IsAvailableForShipScan(); });
			Shot(TEXT("01d_quickbar_discard_accepted"), [this]
			{
				const FVector Origin = ReviewPickup->GetActorLocation();
				const FVector Up = Mars->GetRadialUpVector(Origin);
				const FVector Across = FVector::VectorPlaneProject(Avatar->GetActorLocation() - Origin, Up);
				const double Distance = Across.Size();
				Test.TestTrue(TEXT("Discarded pickaxe settles on the floor near the player"), Distance > 10. && Distance < 450.);
				const FTransform Frame(FRotationMatrix::MakeFromXZ(Across.GetSafeNormal(), Up).ToQuat(), Origin);
				const double Side = FVector::DotProduct(Camera->GetActorLocation() - Origin, Frame.GetUnitAxis(EAxis::Y)) >= 0. ? 1. : -1.;
				View(Frame, FVector(Distance * .52, Side * (Distance * .6 + 200.), 171.), FVector(Distance * .52, 0, 65.), 64.f);
			}, {}, 4.35, true);
			Step(TEXT("Restore base power"), [&Expedition]
			{
				Expedition.SetFacilityFlag(TEXT("Mars_Power"));
				Expedition.SetFacilityFlag(TEXT("Mars_EcologyGate_Opened"));
			});
			Shot(TEXT("02a_lift_octagonal_elevation"), [this, Surface]
			{
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = -1.5f;
				View(Surface, FVector(920, -915, 435), FVector(0, 0, 229), 54);
			});
			Shot(TEXT("02b_lift_octagonal_plan"), [this, Surface]
			{
				View(Surface, FVector(295, 120, 1410), FVector(0, 0, 265), 63);
			});
			Shot(TEXT("03_lift_top_clear"), [this, Surface]
			{
				View(Surface, FVector(-930, 570, 680), FVector(0, 0, 315), 58);
			});
			Shot(TEXT("04a_cabin_button_mount"), [this, &Cabin]
			{
				View(Cabin.GetActorTransform(), FVector(215, 81, 60), FVector(0, 0, -4), 67);
			});
			Shot(TEXT("04b_cabin_button_face"), [this, &Cabin]
			{
				View(Cabin.GetActorTransform(), FVector(142, -29, 16), FVector(0, 0, 0), 57);
			});
			Shot(TEXT("05a_b_corridor_character_front"), [this, B2Door]
			{
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = 0.f;
				const FTransform Frame = B2Door->GetActorTransform();
				Place(Frame.TransformPosition(FVector(-330, 0, 102)), Frame.TransformPosition(FVector(-840, 0, 100)));
				View(Frame, FVector(-673, 56, 167), FVector(-330, 0, 74), 70);
			});
			Shot(TEXT("05b_b_corridor_character_back"), [this, B2Door]
			{
				View(B2Door->GetActorTransform(), FVector(0, -70, 143), FVector(-330, 0, 72), 68);
			});
			const auto TerminalView = [this, Terminal]
			{
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = -.4f;
				View(Terminal->GetActorTransform(), FVector(14, -540, 226), FVector(0, -2, 113), 57);
			};
			const auto CradleView = [this, Terminal]
			{
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = -1.10f;
				View(Terminal->GetActorTransform(), FVector(45, -162, 179), FVector(0, -29, 140), 50);
			};
			const auto IsDeviceOnTray = [Terminal]
			{
				const auto* Tray = Terminal->CradleTray.Get();
				const auto* Device = Terminal->CradleDeviceMesh.Get();
				const FBox TrayBounds = Tray->GetStaticMesh()->GetBoundingBox().TransformBy(Tray->GetRelativeTransform());
				const FBox DeviceBounds = Device->GetStaticMesh()->GetBoundingBox().TransformBy(Device->GetRelativeTransform());
				return FMath::IsNearlyEqual(DeviceBounds.Min.Z, TrayBounds.Max.Z, .15);
			};
			if (!Test.TestNotNull(TEXT("Terminal has a lifting tray"), Terminal->CradleTray->GetStaticMesh().Get())
				|| !Test.TestNotNull(TEXT("Terminal has a communicator mesh"), Terminal->CradleDeviceMesh->GetStaticMesh().Get())) return false;
			const double TrayRestHeight = Terminal->CradleTray->GetRelativeLocation().Z;
			const double ClampOpenX = Terminal->LeftClamp->GetRelativeLocation().X;
			Shot(TEXT("06a_terminal_dormant"), TerminalView);
			Shot(TEXT("10a_communicator_inserting"), [this, Terminal, CradleView]
			{
				const FTransform Frame = Terminal->GetActorTransform();
				Place(Frame.TransformPosition(FVector(-144, -137, 98)), Terminal->GetActorLocation());
				Terminal->ReadSeconds = 9.f;
				UGameplayStatics::SetGlobalTimeDilation(World, .45f);
				Terminal->Interact_Implementation(Avatar);
				Test.TestTrue(TEXT("Communicator is held by the server's cradle"), Terminal->IsSlotLocked());
				CradleView();
			}, IsDeviceOnTray, 0.);
			Shot(TEXT("10b_communicator_clamped"), {}, [this, Terminal, IsDeviceOnTray, ClampOpenX]
			{
				if (Terminal->ElapsedSeconds <= .3f) return false;
				Test.TestTrue(TEXT("The closed clamps hold a fully seated communicator"), IsDeviceOnTray()
					&& FMath::IsNearlyEqual(Terminal->LeftClamp->GetRelativeLocation().X, ClampOpenX + Terminal->ClampTravel, .15));
				return true;
			}, .18);
			Shot(TEXT("06b_terminal_activating"), [this, TerminalView]
			{
				UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
				TerminalView();
			});
			Shot(TEXT("10c_communicator_released"), CradleView, [this, Terminal, IsDeviceOnTray, TrayRestHeight]
			{
				if (!Terminal->IsOnline() || !Terminal->CanExecuteInteraction_Implementation(Avatar)
					|| Terminal->CradleTray->GetRelativeLocation().Z < TrayRestHeight + Terminal->DeviceLift - .15) return false;
				Test.TestTrue(TEXT("The raised tray supports the released communicator"), IsDeviceOnTray());
				return true;
			}, .1);
			Shot(TEXT("06c_terminal_online"), [this, Terminal, TerminalView]
			{
				Terminal->Interact_Implementation(Avatar);
				Test.TestTrue(TEXT("The released communicator is back in inventory"),
					Inventory->FindCarriedItem(EJTSItemId::PortableCommunicator).IsValid());
				TerminalView();
			});
			Shot(TEXT("07a_b3_door_approach"), [this, B3Door]
			{
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = 0.f;
				View(B3Door->GetActorTransform(), FVector(-675, 107, 226), FVector(0, 0, 265), 70);
			});
			Shot(TEXT("07b_b3_door_frame"), [this, B3Door]
			{
				View(B3Door->GetActorTransform(), FVector(-430, -91, 227), FVector(-10, 0, 277), 75);
			});
			const FTransform EggView(Pool->GetActorQuat(), Eggs->GetActorLocation());
			Shot(TEXT("08a_b3_fish_patrol"), [this, Pool, FishSettlement, EggView]
			{
				FishSettlement->Activate(Mars, nullptr);
				Test.TestTrue(TEXT("B3 creates a school from the Mars settlement"), FishSettlement->GetSpawnedEnemyCount() >= 3);
				const FTransform Frame = Pool->GetActorTransform();
				Place(Frame.TransformPosition(FVector(0, -3070, 104)), Pool->GetActorLocation());
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = -.42f;
				View(EggView, FVector(38, -345, 88), FVector(18, 360, 91), 71);
			}, [this, EggView]
			{
				for (TActorIterator<AJTSPlanetSurfaceCreature> It(World); It; ++It)
				{
					const auto* Tactics = It->FindComponentByClass<UJTSCreatureTacticsComponent>();
					if (!Tactics || Tactics->Tactic != EJTSCreatureTactic::IcePatrol) continue;
					const FVector Position = EggView.InverseTransformPosition(It->GetActorLocation());
					if (Position.Y > 100. && Position.Y < 1150. && FMath::Abs(Position.X) < (Position.Y + 345.) * .6) return true;
				}
				return false;
			}, 2.0);
			Shot(TEXT("08b_b3_fish_chasing_player"), [this, Pool]
			{
				Camera->GetCameraComponent()->PostProcessSettings.AutoExposureBias = 0.f;
				for (TActorIterator<AJTSPlanetSurfaceCreature> It(World); It; ++It)
				{
					const auto* Tactics = It->FindComponentByClass<UJTSCreatureTacticsComponent>();
					if (Tactics && Tactics->Tactic == EJTSCreatureTactic::IcePatrol)
					{
						ReviewCreature = *It;
						break;
					}
				}
				if (!ReviewCreature) return;
				const FTransform Frame = Pool->GetActorTransform();
				const FVector Fish = Frame.InverseTransformPosition(ReviewCreature->GetActorLocation());
				int32 Cell = INDEX_NONE;
				double Best = TNumericLimits<double>::Max();
				for (int32 Index = 0; Index < Pool->GetCellCount(); ++Index)
				{
					if (Pool->IsPier(Index)) continue;
					const double Gap = FMath::Abs(FVector::Dist(Pool->GetCellCenter(Index), ReviewCreature->GetActorLocation()) - 350.);
					if (Gap < Best) { Best = Gap; Cell = Index; }
				}
				if (Cell == INDEX_NONE) return;
				Pool->DamageCell(Cell, 1000.f);
				const FVector Lure = Frame.InverseTransformPosition(Pool->GetCellCenter(Cell));
				Place(Frame.TransformPosition(FVector(Lure.X, Lure.Y, -90)), ReviewCreature->GetActorLocation());
				Pool->HypothermiaDamagePerSecond = 0;
				ReviewPlayerHealth = Avatar->GetHealthComponent()->GetHealth();
				Avatar->GetHealthComponent()->SetInvulnerable(false);
				const FVector Focus = (Lure + Fish) * .5;
				View(Frame, FVector(Focus.X + 470, Focus.Y - 350, -120), FVector(Focus.X, Focus.Y, -101), 71);
			}, [this, Pool]
			{
				return ReviewCreature && Pool->GetSubmergedPlayers().Contains(Avatar)
					&& ReviewCreature->FindComponentByClass<UJTSCreatureTacticsComponent>()->Posture == EJTSCreaturePosture::Attack;
			}, .1, true);
			Shot(TEXT("08c_b3_fish_bite"), {}, [this]
			{
				return Avatar->GetHealthComponent()->GetHealth() < ReviewPlayerHealth;
			}, .1, true);
			QueueRound2Rollers(FTransform(B1Floor->GetActorQuat(),
				B1Floor->GetActorLocation() + B1Floor->GetActorUpVector() * 20.), false);
			Shot(TEXT("09b_woodlouse_orbiting_stars"), [this] { ViewRound2Roller(); }, {}, .38);
			return true;
		}

		AJTSPlanetSurfaceCreature* SpawnReviewCreature(const TCHAR* Asset, const FTransform& Floor, const FVector& Local)
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			auto* Class = LoadClass<AJTSPlanetSurfaceCreature>(nullptr, Asset);
			const FVector Start = Floor.TransformPositionNoScale(Local);
			auto* Creature = Class ? World->SpawnActor<AJTSPlanetSurfaceCreature>(Class, Start, Floor.Rotator(), Params) : nullptr;
			if (!Creature || !Creature->InitializeForSettlement_Implementation(Mars, Start, Start))
			{
				Test.AddError(FString::Printf(TEXT("Could not start the authored creature class %s"), Asset));
				return nullptr;
			}
			return Creature;
		}

		EJTSCreaturePosture ReviewPosture(const AJTSPlanetSurfaceCreature* Creature) const
		{
			return Creature ? Creature->FindComponentByClass<UJTSCreatureTacticsComponent>()->Posture : EJTSCreaturePosture::Rest;
		}

		void ReviewFill(const FTransform& Frame, const FVector& Position, float Intensity, float Radius)
		{
			auto* Fill = World->SpawnActor<APointLight>(Frame.TransformPositionNoScale(Position), FRotator::ZeroRotator);
			auto* Light = CastChecked<UPointLightComponent>(Fill->GetLightComponent());
			Light->SetMobility(EComponentMobility::Movable);
			Light->SetUseInverseSquaredFalloff(false);
			Light->SetIntensity(Intensity / 110.f);
			Light->SetAttenuationRadius(Radius);
			Light->SetLightFalloffExponent(2.f);
			Light->SetIndirectLightingIntensity(0.f);
			Light->SetCastShadows(false);
			Light->SetLightColor(FLinearColor(.88f, .92f, 1.f));
		}

		void ViewRound2Roller()
		{
			const FTransform Pose(ReviewCreature->GetActorQuat(), ReviewCreature->GetActorLocation());
			const FVector Focus(22, 0, 79);
			FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsRollerReviewCamera), true, ReviewCreature);
			Query.AddIgnoredActor(Avatar);
			for (const auto* Creature : Round2Group) Query.AddIgnoredActor(Creature);
			for (const FVector& Eye : {FVector(-155, 246, 190), FVector(-175, -258, 198), FVector(-158, 22, 345)})
			{
				if (World->LineTraceTestByChannel(Pose.TransformPositionNoScale(Eye), Pose.TransformPositionNoScale(Focus),
					ECC_Visibility, Query)) continue;
				View(Pose, Eye, Focus, 66);
				return;
			}
			View(Pose, FVector(-130, 0, 245), Focus, 66);
		}

		void QueueRound2Rollers(const FTransform& Frame, bool bCaptureFullSequence = true)
		{
			const auto CapturePhase = [this, bCaptureFullSequence](FString Name, TFunction<void()> Prepare, TFunction<bool()> Ready)
			{
				if (bCaptureFullSequence) Shot(MoveTemp(Name), MoveTemp(Prepare), MoveTemp(Ready), 0.);
				else Step(MoveTemp(Name), MoveTemp(Prepare), MoveTemp(Ready));
			};
			CapturePhase(TEXT("05a_b1_rollers_separate_without_stun"), [this, Frame]
			{
				if (Inventory->IsWaistLampEquipped()) Inventory->RequestToggleWaistLamp();
				Avatar->GetHealthComponent()->SetInvulnerable(true);
				Place(Frame.TransformPositionNoScale(FVector(90, -1080, 98)), Frame.TransformPositionNoScale(FVector(90, -2110, 98)));
				const TCHAR* Asset = TEXT("/Game/Space/Planets/Mars/RefAssets/BP_Mars_WoodlouseB1B2.BP_Mars_WoodlouseB1B2_C");
				for (const FVector& Point : {FVector(90, -2110, 0), FVector(16, -2180, 0), FVector(168, -2188, 0)})
					Round2Group.Add(SpawnReviewCreature(Asset, Frame, Point));
				ReviewCreature = Round2Group[0];
				if (ReviewCreature) Round2InitialPosition = ReviewCreature->GetActorLocation();
				ReviewFill(Frame, FVector(-125, -1900, 260), 1900, 1260);
				View(Frame, FVector(348, -1740, 187), FVector(90, -2130, 53), 67);
			}, [this]
			{
				if (!ReviewCreature) return false;
				if (FVector::Dist(ReviewCreature->GetActorLocation(), Round2InitialPosition) < 36.) return false;
				return Test.TestTrue(TEXT("The close group neither starts stunned nor self-stuns"), !Round2Group.ContainsByPredicate([this](const auto* Creature)
				{
					return !Creature || ReviewPosture(Creature) == EJTSCreaturePosture::Stunned;
				}));
			});
			CapturePhase(TEXT("05b_b1_roller_stalks_target"), [this, Frame]
			{
				UGameplayStatics::SetGlobalTimeDilation(World, .58f);
				ReviewFill(Frame, FVector(320, -1170, 275), 1800, 1350);
			}, [this, Frame]
			{
				if (!ReviewCreature || FVector::Dist(ReviewCreature->GetActorLocation(), Round2InitialPosition) < 125.
					|| FVector::Dist(ReviewCreature->GetActorLocation(), Avatar->GetActorLocation()) >= 925.) return false;
				const FVector Local = Frame.InverseTransformPositionNoScale(ReviewCreature->GetActorLocation());
				View(Frame, Local + FVector(610, 305, 342), Local + FVector(0, 336, 59), 90);
				return true;
			});
			CapturePhase(TEXT("05c_b1_roller_charge"), {}, [this]
			{
				const auto* Body = ReviewCreature ? FindObject<UStaticMeshComponent>(ReviewCreature, TEXT("TacticVisual")) : nullptr;
				if (!Body || ReviewPosture(ReviewCreature) != EJTSCreaturePosture::Attack || Body->GetRelativeRotation().Pitch > -36.f)
					return false;
				Test.TestTrue(TEXT("Charge is committed only within the effective distance"),
					FVector::Dist(ReviewCreature->GetActorLocation(), Avatar->GetActorLocation()) <= 780.);
				ViewRound2Roller();
				return true;
			});
			Shot(bCaptureFullSequence ? TEXT("05d_b1_roller_stunned_at_hard_wall") : TEXT("09a_woodlouse_impact_stun"), [this, Frame]
			{
				const FVector Start = ReviewCreature->GetActorLocation();
				const FVector Forward = ReviewCreature->GetActorForwardVector();
				const FVector Side = ReviewCreature->GetActorRightVector();
				const FVector Up = ReviewCreature->GetActorUpVector();
				Place(Start + Forward * 228 + Side * 455 + Up * 98, Start);
				const FVector WallPosition = Start + Forward * 342 + Up * 108;
				auto* Wall = World->SpawnActor<AStaticMeshActor>(WallPosition, ReviewCreature->GetActorRotation());
				auto* Mesh = Wall->GetStaticMeshComponent();
				Mesh->SetMobility(EComponentMobility::Movable);
				Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
				Mesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,
					TEXT("/Game/Space/Planets/Mars/Environment/MarsSystem/Chapter/Access/CentralShaft/M_CSL_LinerSteel.M_CSL_LinerSteel")));
				Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
				Mesh->SetWorldScale3D(FVector(.36, 2.6, 2.16));
				auto* Barrier = NewObject<UBoxComponent>(Wall);
				Barrier->SetBoxExtent(FVector(18, 130, 108));
				Barrier->SetCollisionProfileName(TEXT("BlockAll"));
				Barrier->RegisterComponent();
				Barrier->SetWorldLocationAndRotation(WallPosition, ReviewCreature->GetActorRotation());
				ReviewFill(Frame, Frame.InverseTransformPositionNoScale(WallPosition - Forward * 152 + Side * 144 + Up * 108), 2700, 670);
				View(Frame, Frame.InverseTransformPositionNoScale(Start + Forward * 114 + Side * 270 + Up * 142),
					Frame.InverseTransformPositionNoScale(WallPosition - Forward * 104 - Up * 30), 66);
			}, [this]
			{
				if (ReviewPosture(ReviewCreature) != EJTSCreaturePosture::Stunned) return false;
				ViewRound2Roller();
				const auto* Tactics = ReviewCreature->FindComponentByClass<UJTSCreatureTacticsComponent>();
				Test.TestTrue(TEXT("Stunned woodlouse has no interaction prompt and is vulnerable"),
					ReviewCreature->GetInteractionPrompt_Implementation(Avatar).IsEmpty() && Tactics->DamageMultiplier() > 1.f);
				return true;
			}, 0., !bCaptureFullSequence);
		}

		void QueueRound2Worm(const FTransform& Frame)
		{
			const FVector Burrow(0, -1240, 0);
			Shot(TEXT("06a_b4_worm_dust_warning"), [this, Frame, Burrow]
			{
				UGameplayStatics::SetGlobalTimeDilation(World, .45f);
				const auto* Asset = TEXT("/Game/Space/Planets/Mars/RefAssets/BP_Mars_Earthworm.BP_Mars_Earthworm_C");
				ReviewCreature = SpawnReviewCreature(Asset, Frame, Burrow);
				const FVector Player = Frame.TransformPositionNoScale(Burrow + FVector(178, 42, 99));
				Place(Player, Frame.TransformPositionNoScale(Burrow));
				ReviewFill(Frame, Burrow + FVector(265, -310, 315), 3100, 1250);
				ReviewFill(Frame, Burrow + FVector(-280, 280, 280), 1950, 1050);
				auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
				Perception->EmitVibration(Frame.TransformPositionNoScale(Burrow), 6.f, Avatar);
				View(Frame, Burrow + FVector(420, -462, 315), Burrow + FVector(74, 15, 64), 64);
				Avatar->GetHealthComponent()->SetInvulnerable(false);
				Avatar->GetHealthComponent()->RestoreAuthoritativeHealth(Avatar->GetHealthComponent()->GetMaxHealth());
				ReviewPlayerHealth = Avatar->GetHealthComponent()->GetHealth();
			}, [this] { return ReviewPosture(ReviewCreature) == EJTSCreaturePosture::Warning; }, .45);
			Shot(TEXT("06b_b4_worm_rears_before_bite"), [this, Frame, Burrow]
			{
				View(Frame, Burrow + FVector(420, -469, 315), Burrow + FVector(74, 15, 126), 61);
			}, [this]
			{
				const auto* Body = ReviewCreature ? FindObject<UStaticMeshComponent>(ReviewCreature, TEXT("TacticVisual")) : nullptr;
				return Body && Body->IsVisible() && Body->GetRelativeRotation().Pitch >= 13.;
			}, 0.);
			Shot(TEXT("06c_b4_worm_lunges_forward"), {}, [this]
			{
				const auto* Body = ReviewCreature ? FindObject<UStaticMeshComponent>(ReviewCreature, TEXT("TacticVisual")) : nullptr;
				return Body && Body->GetRelativeRotation().Pitch <= -34. && Body->GetRelativeLocation().X >= 75.;
			}, 0.);
			Shot(TEXT("06d_b4_touching_worm_loses_health"), [this]
			{
				if (ReviewCreature)
				{
					const FVector Position = ReviewCreature->GetActorLocation();
					Place(Position + ReviewCreature->GetActorRightVector() * 60 + ReviewCreature->GetActorUpVector() * 98,
						Position);
				}
				Round2HealthAfterContact = Avatar->GetHealthComponent()->GetHealth();
			}, [this]
			{
				const float Remaining = Avatar->GetHealthComponent()->GetHealth();
				if (Remaining >= ReviewPlayerHealth || Remaining >= Round2HealthAfterContact) return false;
				const FTransform Pose(ReviewCreature->GetActorQuat(), ReviewCreature->GetActorLocation());
				View(Pose, FVector(-485, 65, 262), FVector(12, 38, 126), 64);
				return true;
			}, 0., true);
		}

		void QueueRound2Moths(const FTransform& Frame)
		{
			const FVector Nest(60, -1850, 0);
			const FVector Wearer(0, 925, 98);
			Shot(TEXT("07a_b2_lamp_off_flock_cruises"), [this, Frame, Nest, Wearer]
			{
				UGameplayStatics::SetGlobalTimeDilation(World, 1.f);
				Avatar->GetHealthComponent()->SetInvulnerable(true);
				if (Inventory->IsWaistLampEquipped()) Inventory->RequestToggleWaistLamp();
				Place(Frame.TransformPositionNoScale(Wearer), Frame.TransformPositionNoScale(Wearer + FVector(0, 800, 0)));
				const auto* Asset = TEXT("/Game/Space/Planets/Mars/RefAssets/BP_Mars_MothB1B2.BP_Mars_MothB1B2_C");
				ReviewCreature = SpawnReviewCreature(Asset, Frame, Nest);
				ReviewFill(Frame, Nest + FVector(300, -180, 460), 2550, 1550);
				ReviewFill(Frame, FVector(120, -530, 580), 2300, 1800);
				ReviewFill(Frame, Wearer + FVector(370, -250, 435), 2500, 1660);
			}, [this, Frame]
			{
				const auto* Flock = ReviewCreature ? FindObject<UInstancedStaticMeshComponent>(ReviewCreature, TEXT("Flock")) : nullptr;
				if (!Flock || ReviewPosture(ReviewCreature) != EJTSCreaturePosture::Rest) return false;
				const FVector Focus = Frame.InverseTransformPositionNoScale(Flock->Bounds.Origin);
				View(Frame, Focus + FVector(245, -325, 136), Focus, 65);
				return true;
			}, .5);
			Shot(TEXT("07b_b2_far_back_turned_lamp_detected"), [this, Frame, Nest, Wearer]
			{
				Round2InitialPosition = ReviewCreature->GetActorLocation();
				Round2InitialPlayerPosition = Avatar->GetActorLocation();
				const FVector ToFlock = (Round2InitialPosition - Round2InitialPlayerPosition).GetSafeNormal();
				Test.TestTrue(TEXT("B2 lamp starts farther than 15 m from the flock and faces away from it"),
					FVector::Dist(Round2InitialPosition, Round2InitialPlayerPosition) > 1500.
					&& FVector::DotProduct(ToFlock, Avatar->GetActorForwardVector()) < -.65);
				const FVector Mid = FMath::Lerp(Nest, Wearer, .5);
				View(Frame, Mid + FVector(1750, 85, 805), Mid + FVector(0, 0, 180), 100);
				Inventory->RequestToggleWaistLamp();
				Round2Time = World->GetTimeSeconds();
			}, [this]
			{
				if (ReviewPosture(ReviewCreature) != EJTSCreaturePosture::Attack) return false;
				Test.TestTrue(TEXT("Target selection reacts immediately to lamp state"), World->GetTimeSeconds() - Round2Time <= .8);
				return true;
			}, 0., true);
			Shot(TEXT("07c_b2_flock_closes_in_behind_player"), {}, [this, Frame]
			{
				const auto* Flock = FindObject<UInstancedStaticMeshComponent>(ReviewCreature, TEXT("Flock"));
				if (!Flock || FVector::Dist(ReviewCreature->GetActorLocation(), Avatar->GetActorLocation()) >= 340.) return false;
				const FVector Focus = Frame.InverseTransformPositionNoScale(
					FMath::Lerp(Flock->Bounds.Origin, Avatar->GetActorLocation(), .5));
				View(Frame, Focus + FVector(460, 150, 195), Focus, 65);
				return true;
			}, 0., true);
			Step(TEXT("Lamp off retains a short search and then returns the greenhouse flock to cruising"),
				[this]
				{
					Inventory->RequestToggleWaistLamp();
					Test.TestEqual(TEXT("The last target is briefly remembered"), ReviewPosture(ReviewCreature), EJTSCreaturePosture::Attack);
				}, [this] { return ReviewPosture(ReviewCreature) == EJTSCreaturePosture::Rest; });
		}

		bool QueueBaseRound2(AJTSPhysicalElevator& Lift, AJTSPhysicalElevatorButton& Cabin, UJTSExpeditionSubsystem& Expedition)
		{
			const auto* Glazing = FindStageActor<AStaticMeshActor>(World, TEXT("MC_CSL_T3_Glazing"));
			const auto* Liner = FindStageActor<AStaticMeshActor>(World, TEXT("MC_CSL_Shaft"));
			const auto* Cavern = FindStageActor<AStaticMeshActor>(World, TEXT("MC_CSL_T3_Cavern"));
			auto* Door = FindStageActor<AJTSAutomaticAccessDoor>(World, TEXT("MC_B2_LabAccess"));
			auto* Fog = FindStageActor<AJTSFacilityHazard>(World, TEXT("MC_B1_Spores"));
			auto* Table = FindStageActor<AStaticMeshActor>(World, TEXT("MC_MVP_B1_Parkour_01"));
			const auto* B1 = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_B1_Floor"));
			const auto* B2 = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_B2_Floor"));
			const auto* B4 = FindStageActor<AStaticMeshActor>(World, TEXT("MC_S22_B4_Floor"));
			if (!Test.TestTrue(TEXT("Round two has the lift, cavern and all authored wing fixtures"),
				Glazing && Liner && Cavern && Door && Fog && Table && B1 && B2 && B4)) return false;
			const auto FloorFrame = [](const AStaticMeshActor* Floor)
			{
				return FTransform(Floor->GetActorQuat(), Floor->GetActorLocation() + Floor->GetActorUpVector() * 20);
			};
			const FTransform LiftFrame = Lift.GetActorTransform();
			const FTransform B1Frame = FloorFrame(B1);
			const FTransform B2Frame = FloorFrame(B2);
			const FTransform B4Frame = FloorFrame(B4);
			auto& PP = Camera->GetCameraComponent()->PostProcessSettings;
			PP.BloomIntensity = 0.f;
			PP.bOverride_LensFlareIntensity = PP.bOverride_SceneFringeIntensity = true;
			PP.LensFlareIntensity = PP.SceneFringeIntensity = 0.f;
			Expedition.SetFacilityFlag(TEXT("Mars_Power"));
			Expedition.SetFacilityFlag(TEXT("Mars_EcologyGate_Opened"));
			Test.TestEqual(TEXT("Glazing uses a translucent material"),
				Glazing->GetStaticMeshComponent()->GetMaterial(0)->GetBlendMode(), BLEND_Translucent);
			Test.TestFalse(TEXT("The independent player collision liner is invisible"), Liner->GetStaticMeshComponent()->IsVisible());
			for (TActorIterator<AActor> It(World); It; ++It)
				if (It->GetActorLabel().StartsWith(TEXT("MC_R_Hub_Bench"))) Test.AddError(TEXT("A retired Hub bench is still present"));
			const auto InsideCabinView = [this, &Lift, LiftFrame](double Min, double Max, const FVector& Eye, const FVector& Target)
			{
				const FVector Local = LiftFrame.InverseTransformPositionNoScale(Lift.Cabin->GetComponentLocation());
				if (Lift.GetPhase() != EJTSElevatorPhase::Traveling || Local.Z < Min || Local.Z > Max) return false;
				View(FTransform(LiftFrame.GetRotation(), Lift.Cabin->GetComponentLocation()), Eye, Target, 88);
				return true;
			};
			Step(TEXT("Ride the real cabin from the surface into the Hub"), [this, &Lift, &Cabin]
			{
				const FVector Upper = Lift.GetStopLocation(1);
				Place(Upper - Lift.GetActorForwardVector() * 55 + Lift.GetActorUpVector() * 98, Cabin.GetActorLocation());
				Lift.Request(0, true);
			}, [&Lift] { return Lift.GetPhase() == EJTSElevatorPhase::Traveling; }, 0.1);
			Shot(TEXT("01a_glass_cavern_during_descent"), {}, [InsideCabinView]
			{
				return InsideCabinView(1710, 1950, FVector(110, 70, 169), FVector(-750, -72, 123));
			}, 0.);
			Shot(TEXT("01b_glass_shaft_approaching_hub"), {}, [InsideCabinView]
			{
				return InsideCabinView(365, 615, FVector(119, 56, 163), FVector(-817, 180, 96));
			}, 0.);
			Step(TEXT("The moving car retained its rider and the shaft keeps player and camera inside"), {},
				[this, &Lift, Liner, LiftFrame]
			{
				if (Lift.GetPhase() != EJTSElevatorPhase::Stopped || Lift.GetStop() != 0) return false;
				Test.TestTrue(TEXT("The rider stays on its replicated movement base"), Avatar->GetMovementBaseObject() == Lift.CabinFloor);
				const FVector Inside = LiftFrame.TransformPositionNoScale(FVector(0, 0, 1300));
				const FVector Outside = LiftFrame.TransformPositionNoScale(FVector(-510, 0, 1300));
				FCollisionQueryParams Query(SCENE_QUERY_STAT(ReviewGlassShaft), true, &Lift);
				FHitResult Hit;
				Test.TestTrue(TEXT("The hidden wall blocks the player's pawn channel"),
					World->LineTraceSingleByChannel(Hit, Inside, Outside, ECC_Pawn, Query) && Hit.GetActor() == Liner);
				Test.TestTrue(TEXT("The independent sleeve blocks a spring-arm camera sweep"),
					World->SweepSingleByChannel(Hit, Inside, Outside, FQuat::Identity, ECC_Camera, FCollisionShape::MakeSphere(12), Query)
					&& Hit.GetActor()->GetActorLabel() == TEXT("MC_CSL_T3_CameraGuard"));
				return true;
			});
			Shot(TEXT("02_hub_landing_no_benches"), [this, LiftFrame]
			{
				Avatar->SetActorHiddenInGame(true);
				View(LiftFrame, FVector(718, 324, 292), FVector(0, 0, 130), 86);
			});

			const FTransform Hall = Door->GetActorTransform();
			Shot(TEXT("03a_character_light_to_dark_start"), [this, Hall]
			{
				Avatar->SetActorHiddenInGame(false);
				Place(Hall.TransformPositionNoScale(FVector(-335, 0, 105)), Hall.TransformPositionNoScale(FVector(-830, 0, 100)));
				const auto* DebugLight = FindObject<UPointLightComponent>(Avatar, TEXT("DebugBodyLight"));
				const auto* CameraSettings = Avatar->FindComponentByClass<UCameraComponent>();
				if (CameraSettings) Camera->GetCameraComponent()->PostProcessSettings = CameraSettings->PostProcessSettings;
				Test.TestTrue(TEXT("Default character has no moving debug fill"), DebugLight && !DebugLight->IsVisible());
				Test.TestTrue(TEXT("Player camera uses controlled exposure and no fringe, blur, flares or bloom"), CameraSettings
					&& CameraSettings->PostProcessSettings.AutoExposureMethod == AEM_Manual
					&& CameraSettings->PostProcessSettings.BloomIntensity == 0.f && CameraSettings->PostProcessSettings.MotionBlurAmount == 0.f
					&& CameraSettings->PostProcessSettings.LensFlareIntensity == 0.f && CameraSettings->PostProcessSettings.SceneFringeIntensity == 0.f);
				const auto* AA = IConsoleManager::Get().FindConsoleVariable(TEXT("r.AntiAliasingMethod"));
				Test.AddInfo(FString::Printf(TEXT("Live corridor anti-aliasing method: %d"), AA ? AA->GetInt() : -1));
			}, [this, Hall]
			{
				const FVector Subject = Hall.InverseTransformPositionNoScale(Avatar->GetActorLocation());
				View(Hall, Subject + FVector(260, -58, 53), Subject - FVector(0, 0, 15), 64);
				return true;
			});
			Shot(TEXT("03b_character_light_to_dark_in_motion"), {}, [this, Hall]
			{
				Avatar->AddMovementInput(-Hall.GetUnitAxis(EAxis::X), 1.f);
				const FVector Subject = Hall.InverseTransformPositionNoScale(Avatar->GetActorLocation());
				View(Hall, Subject + FVector(253, -58, 53), Subject - FVector(0, 0, 16), 64);
				return Subject.X < -551;
			}, 0.);
			Shot(TEXT("03c_character_corridor_dark_edge"), [this, Hall]
			{
				Avatar->GetCharacterMovement()->StopMovementImmediately();
				const FVector Subject = Hall.InverseTransformPositionNoScale(Avatar->GetActorLocation());
				View(Hall, Subject + FVector(248, 57, 51), Subject - FVector(0, 0, 19), 65);
			}, {}, .45);

			Shot(TEXT("04a_b1_fog_lamp_on_ground_damage"), [this, B1Frame, Table]
			{
				Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp)}, 0);
				if (!Inventory->IsWaistLampEquipped()) Inventory->RequestToggleWaistLamp();
				const FVector Up = B1Frame.GetUnitAxis(EAxis::Z);
				const FVector Start = FVector::PointPlaneProject(Table->GetActorLocation() + B1Frame.GetUnitAxis(EAxis::X) * 185,
					B1Frame.GetLocation(), Up) + Up * (Avatar->GetSimpleCollisionHalfHeight() + 1);
				Place(Start, Table->GetActorLocation());
				const FVector Focus = B1Frame.InverseTransformPositionNoScale(Start);
				ReviewFill(B1Frame, Focus + FVector(195, -128, 185), 1800, 600);
				View(B1Frame, Focus + FVector(325, -258, 119), Focus + FVector(-68, 0, 10), 69);
				Avatar->GetHealthComponent()->SetInvulnerable(false);
				ReviewPlayerHealth = Avatar->GetHealthComponent()->GetHealth();
			}, [this, Fog]
			{
				return Inventory->IsWaistLampEquipped() && Fog->ContainsSporeFog(AJTSFacilityHazard::GetSporeSampleLocation(*Avatar))
					&& Avatar->GetHealthComponent()->GetHealth() <= ReviewPlayerHealth - 2.f;
			}, 0., true);
			Step(TEXT("Jump onto the real B1 table"), [this, B1Frame]
			{
				Avatar->LaunchCharacter(B1Frame.GetUnitAxis(EAxis::Z) * Avatar->GetCharacterMovement()->JumpZVelocity
					- B1Frame.GetUnitAxis(EAxis::X) * 425., true, true);
			}, [this, Table, Fog]
			{
				if (Avatar->GetMovementBaseObject() != Table->GetStaticMeshComponent()) return false;
				Test.TestFalse(TEXT("Breathing height is above the same fog volume on the table"),
					Fog->ContainsSporeFog(AJTSFacilityHazard::GetSporeSampleLocation(*Avatar)));
				ReviewPlayerHealth = Avatar->GetHealthComponent()->GetHealth();
				return true;
			});
			Shot(TEXT("04b_b1_above_fog_health_stable"), [this, B1Frame]
			{
				const FVector OnTable = B1Frame.InverseTransformPositionNoScale(Avatar->GetActorLocation());
				ReviewFill(B1Frame, OnTable + FVector(185, -170, 155), 1050, 590);
				View(B1Frame, OnTable + FVector(300, -290, 125), OnTable - FVector(0, 0, 37), 67);
			}, [this]
			{
				Test.TestEqual(TEXT("Health stays stable on the platform with the lamp on"), Avatar->GetHealthComponent()->GetHealth(), ReviewPlayerHealth);
				return true;
			}, 3.65, true);

			QueueRound2Rollers(B1Frame);
			QueueRound2Worm(B4Frame);
			QueueRound2Moths(B2Frame);
			return true;
		}

		bool Setup()
		{
			Controller = World->GetFirstPlayerController();
			auto* AvatarClass = LoadClass<AJTSCharacter>(nullptr,
				TEXT("/Game/Space/Blueprints/Player/BP_JTSPlayer_Casual_2.BP_JTSPlayer_Casual_2_C"));
			Mars = FindStageActor<AJTSPlanetAnchor>(World, TEXT("Mars_PlanetAnchor"));
			auto* Lift = FindStageActor<AJTSPhysicalElevator>(World, TEXT("MC_CentralElevator"));
			auto* Cabin = FindStageActor<AJTSPhysicalElevatorButton>(World, TEXT("MC_CentralElevator_CabinB0"));
			auto* CabinUpper = FindStageActor<AJTSPhysicalElevatorButton>(World, TEXT("MC_CentralElevator_CabinM3"));
			Test.TestTrue(TEXT("Independent B0 and M3 controls have separate aim points"),
				Cabin && CabinUpper && Cabin->bCabinButton && CabinUpper->bCabinButton
				&& Cabin->Stop == 0 && CabinUpper->Stop == 1
				&& FVector::Dist(Cabin->GetActorLocation(), CabinUpper->GetActorLocation()) >= 30.);
			auto* UpperCall = FindStageActor<AJTSPhysicalElevatorButton>(World, TEXT("MC_Station_Elevator"));
			if (!Test.TestTrue(TEXT("Round 2 placed Mars, lift and playable avatar assets are present"), AvatarClass && Mars && Lift && Cabin && UpperCall)) return false;
			*SavePrefix = TEXT("MarsAccessRound2PIE_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
			auto* Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
			Expedition->SaveSlotPrefix = *SavePrefix;
			Expedition->SaveSlotName = *SavePrefix;
			if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(World))
			{
				Manager->SetCurrentPlanet(Mars);
				Manager->SetTravelState(EJTSSpaceTravelState::Surface);
				Manager->SetSurfaceGameplayReady(true);
			}
			World->GetGameState<AJTSGameState>()->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
			APawn* OldPawn = Controller->GetPawn();
			FActorSpawnParameters Spawn;
			Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Avatar = World->SpawnActor<AJTSCharacter>(AvatarClass, Lift->GetStopLocation(1) + Lift->GetActorForwardVector() * 530
				+ Lift->GetActorUpVector() * 98, Lift->GetActorRotation(), Spawn);
			Camera = World->SpawnActor<ACameraActor>(FVector::ZeroVector, FRotator::ZeroRotator, Spawn);
			if (!Avatar || !Camera) { Fail(TEXT("Could not spawn PIE capture actors.")); return false; }
			Controller->Possess(Avatar);
			OldPawn->Destroy();
			Avatar->SetGameplayPlanet(Mars);
			Avatar->InitializePlanetFrame();
			Avatar->GetHealthComponent()->SetInvulnerable(true);
			Avatar->EnsureGameplayInputMapping();
			Controller->ClientSetHUD(AJTSPrototypeHUD::StaticClass());
			Controller->SetInputMode(FInputModeGameOnly());
			Controller->bShowMouseCursor = false;
			GAreScreenMessagesEnabled = false;
			auto* Lens = Camera->GetCameraComponent();
			Lens->SetConstraintAspectRatio(false);
			auto& PP = Lens->PostProcessSettings;
			PP.bOverride_AutoExposureMethod = PP.bOverride_AutoExposureApplyPhysicalCameraExposure = PP.bOverride_AutoExposureBias = true;
			PP.AutoExposureMethod = AEM_Manual;
			PP.AutoExposureApplyPhysicalCameraExposure = false;
			PP.AutoExposureBias = 0.f;
			PP.bOverride_MotionBlurAmount = PP.bOverride_BloomIntensity = true;
			PP.MotionBlurAmount = 0.f;
			PP.BloomIntensity = .22f;
			IFileManager::Get().MakeDirectory(*Output, true);
			Inventory = Avatar->GetInventoryComponent();
			Inventory->RestoreItems({}, 0);
			if (bBaseR2) return QueueBaseRound2(*Lift, *Cabin, *Expedition);
			if (bReview) return QueueDesignReview(*Lift, *Cabin, *Expedition);
			Test.TestEqual(TEXT("Possessed Casual 2 starts with the original two base slots"), Inventory->GetBaseInventoryCapacity(), 2);
			Test.TestEqual(TEXT("Only two quickbar slots appear before progression"), Inventory->GetQuickbarSlotCount(), 2);
			Shot(TEXT("HUD_two_starting_slots"), [this, Lift]
			{
				const FVector Upper = Lift->GetStopLocation(1);
				Place(Upper + Lift->GetActorForwardVector() * 449 + Lift->GetActorUpVector() * 98,
					Upper + Lift->GetActorUpVector() * 108);
			}, {}, 3., true);
			Shot(TEXT("HUD_slot_9_combiner_core"), [this]
			{
				Avatar->GetPlayerState<AJTSPlayerState>()->RestoreProgression(10, 0, 0, 7, 0, 0);
				TArray<FJTSItemInstance> Items;
				Items.SetNum(9);
				Items[0] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
				Items[8] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::CombinerCoreModule);
				Inventory->RestoreItems(Items, 8);
			}, [this] { return Inventory->GetItemAtSlot(8).ItemId == EJTSItemId::CombinerCoreModule; }, .7, true);
			Shot(TEXT("HUD_communicator_cannot_discard"), [this]
			{
				Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)}, 0);
				Key(EKeys::Q, IE_Pressed);
			}, {}, .65, true);
			Step(TEXT("Release the rejected discard input"), [this]
			{
				Test.TestEqual(TEXT("Q starts no discard progress for the communicator"), Avatar->GetItemDiscardHoldSlotIndex(), INDEX_NONE);
				Key(EKeys::Q, IE_Released);
			});
			Step(TEXT("Power the station after the pre-power inventory captures"), [Expedition]
			{
				Expedition->SetFacilityFlag(TEXT("Mars_Power"));
				Expedition->SetFacilityFlag(TEXT("Mars_EcologyGate_Opened"));
			});
			for (const FString Wing : {FString(TEXT("B1")), FString(TEXT("B3")), FString(TEXT("B4"))})
			{
				auto* Door = FindStageActor<AJTSAutomaticAccessDoor>(World, *(TEXT("MC_") + Wing + TEXT("_LabAccess")));
				if (!Door) { Test.AddError(TEXT("Missing security door: ") + Wing); continue; }
				Shot(Wing + TEXT("_security_door"), [this, Door]
				{
					Avatar->SetActorHiddenInGame(true);
					View(Door->GetActorTransform(), FVector(-495, -120, 214), FVector(35, 0, 175), 80);
				});
				Shot(Wing + TEXT("_walkable_corridor"), [this, Door]
				{
					const FTransform Frame = Door->GetActorTransform();
					Place(Frame.TransformPositionNoScale(FVector(-345, 0, 104)), Door->GetActorLocation());
					View(Frame, FVector(-550, 100, 199), FVector(460, 0, 175), 94);
				}, [Door] { return Door->bOpen; });
			}
			QueueTerminal(TEXT("B2"));
			QueueTerminal(TEXT("B1"));
			QueueElevator(*Lift, *Cabin, *UpperCall);
			return true;
		}

		FAutomationTestBase& Test;
		TSharedRef<FString> SavePrefix;
		FString Output;
		TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
		TArray<FStep> Steps;
		UWorld* World = nullptr;
		APlayerController* Controller = nullptr;
		AJTSCharacter* Avatar = nullptr;
		UJTSInventoryComponent* Inventory = nullptr;
		AJTSPlanetAnchor* Mars = nullptr;
		ACameraActor* Camera = nullptr;
		double Began = 0.;
		int32 Index = 0;
		bool bPrepared = false;
		bool bRequested = false;
		AJTSPlanetSurfaceCreature* ReviewCreature = nullptr;
		AJTSWorldPickupActor* ReviewPickup = nullptr;
		float ReviewPlayerHealth = 0;
		bool bReview;
		bool bBaseR2;
		TArray<AJTSPlanetSurfaceCreature*> Round2Group;
		FVector Round2InitialPosition;
		FVector Round2InitialPlayerPosition;
		float Round2HealthAfterContact = 0;
		double Round2Time = 0;
		bool bScreenMessages;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsAccessRound2Render, "JTS.Rendering.MarsAccessRound2",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsDesignReviewRender, "JTS.Rendering.MarsDesignReview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsBaseRound2Render, "JTS.Rendering.MarsBaseRound2",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

static bool StartMarsAccessCapture(FAutomationTestBase& Test, bool bReview, bool bBaseRound2 = false)
{
	if (!Test.TestTrue(TEXT("Mars access capture requires a real D3D12 RHI"), GEditor && FApp::CanEverRender()
		&& FHardwareInfo::GetHardwareInfo(NAME_RHI) == TEXT("D3D12"))) return false;
	const auto SavePrefix = MakeShared<FString>();
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FMarsAccessCapture>(Test, SavePrefix, bReview, bBaseRound2));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	ADD_LATENT_AUTOMATION_COMMAND(FFunctionLatentCommand([SavePrefix]
	{
		if (GEditor->PlayWorld) return false;
		if (!SavePrefix->IsEmpty())
		{
			UGameplayStatics::DeleteGameInSlot(*SavePrefix, 0);
			for (int32 Slot = 1; Slot <= 4; ++Slot)
				UGameplayStatics::DeleteGameInSlot(FString::Printf(TEXT("%s_%02d"), **SavePrefix, Slot), 0);
		}
		return true;
	}));
	return true;
}

bool FJTSMarsAccessRound2Render::RunTest(const FString&) { return StartMarsAccessCapture(*this, false); }
bool FJTSMarsDesignReviewRender::RunTest(const FString&) { return StartMarsAccessCapture(*this, true); }
bool FJTSMarsBaseRound2Render::RunTest(const FString&) { return StartMarsAccessCapture(*this, false, true); }

#endif

