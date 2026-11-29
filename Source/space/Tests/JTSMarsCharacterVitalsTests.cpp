#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UnrealClient.h"
#include "UObject/UnrealType.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSCharacterVitalsVisualComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSExpeditionTypes.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

#if WITH_EDITOR
#include "Editor.h"
#include "GameFramework/GameModeBase.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Tests/AutomationEditorCommon.h"
#endif

namespace
{
void SetFloat(UObject* Object, const FName Property, float Value)
{
	const auto* Field = FindFProperty<FFloatProperty>(Object->GetClass(), Property);
	check(Field);
	Field->SetPropertyValue_InContainer(Object, Value);
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsCharacterVitals, "JTS.Mars.CharacterVitalsAndGravity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsCharacterVitals::RunTest(const FString&)
{
	auto* GI = NewObject<UGameInstance>(GEngine);
	GI->InitializeStandalone();
	auto* World = GI->GetWorld();
	World->InitializeActorsForPlay(FURL());
	const FVector InteriorLocation(12000, 0, 0);
	auto* Planet = World->SpawnActor<AJTSPlanetAnchor>();
	SetFloat(Planet, TEXT("GravityStrength"), 371.0f);
	auto* Zone = World->SpawnActor<AJTSInteriorZone>(InteriorLocation, FRotator::ZeroRotator);
	Zone->Planet = Planet;
	auto* Character = World->SpawnActor<AJTSCharacter>(InteriorLocation, FRotator::ZeroRotator);
	auto* Movement = Character->GetCharacterMovement();
	auto* Vitals = Character->GetVitalsComponent();
	auto* Health = Character->GetHealthComponent();
	auto* Visual = Character->FindComponentByClass<UJTSCharacterVitalsVisualComponent>();
	const uint64 PreviousFrame = GFrameCounter;
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	Movement->SetComponentTickEnabled(false);
	Character->SetGameplayPlanet(Planet);
	const auto Advance = [&](float Seconds)
	{
		for (int32 Step = 0; Step < FMath::RoundToInt(Seconds * 20.0f); ++Step)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, 0.05f);
		}
	};
	Advance(1.0f);
	TestTrue(TEXT("Default satiety decays at 0.055 per second"), FMath::IsNearlyEqual(Vitals->GetSatiety(), 99.945f, 0.015f));
	TestTrue(TEXT("Default hydration decays at 0.083 per second"), FMath::IsNearlyEqual(Vitals->GetHydration(), 99.917f, 0.022f));
	SetFloat(Vitals, TEXT("SatietyDrainPerSecond"), 0.0f);
	SetFloat(Vitals, TEXT("HydrationDrainPerSecond"), 0.0f);
	const float BaseHealth = Health->GetMaxHealth();
	Vitals->RestoreVitals(60.0f, 100.0f);
	TestEqual(TEXT("Satiety 60 keeps full capacity"), Health->GetMaxHealth(), BaseHealth);
	Vitals->RestoreVitals(59.9f, 100.0f);
	TestEqual(TEXT("Satiety below 60 gives 80%"), Health->GetMaxHealth(), BaseHealth * 0.8f);
	TestEqual(TEXT("Lost capacity clamps existing health"), Health->GetHealth(), BaseHealth * 0.8f);
	Vitals->RestoreVitals(30.0f, 100.0f);
	TestEqual(TEXT("Satiety 30 stays at 80%"), Health->GetMaxHealth(), BaseHealth * 0.8f);
	Vitals->RestoreVitals(29.9f, 100.0f);
	TestEqual(TEXT("Satiety below 30 gives 50%"), Health->GetMaxHealth(), BaseHealth * 0.5f);
	Vitals->Refill();
	TestEqual(TEXT("Refilling satiety restores capacity"), Health->GetMaxHealth(), BaseHealth);
	TestEqual(TEXT("Refilling satiety does not grant immediate HP"), Health->GetHealth(), BaseHealth * 0.5f);

	const auto CheckStrip = [&](bool bSatiety, int32 Lit)
	{
		for (int32 Index = 0; Index < UJTSCharacterVitalsVisualComponent::SegmentsPerStrip; ++Index)
		{
			const auto* Segment = Visual->GetSegment(bSatiety, Index);
			const auto* Waist = Visual->GetSegment(bSatiety, 0);
			TestTrue(TEXT("Only the contiguous waist-up segments are lit"), Segment && Segment->IsVisible() == (Index < Lit));
			TestTrue(TEXT("Segment attaches to capsule without a skeletal mesh"), Segment && Segment->GetAttachParent() == Character->GetCapsuleComponent());
			TestTrue(TEXT("The fixed waist segment is the lowest"), Segment && Waist && Segment->GetRelativeLocation().Z >= Waist->GetRelativeLocation().Z);
		}
	};
	CheckStrip(true, 20);
	CheckStrip(false, 20);
	Vitals->RestoreVitals(45.0f, 70.0f);
	CheckStrip(true, 9);
	CheckStrip(false, 14);
	FJTSPlayerSnapshot Before;
	Before.Satiety = Vitals->GetSatiety();
	Before.Hydration = Vitals->GetHydration();
	TArray<uint8> SnapshotBytes;
	FMemoryWriter Writer(SnapshotBytes);
	FObjectAndNameAsStringProxyArchive Save(Writer, false);
	FJTSPlayerSnapshot::StaticStruct()->SerializeItem(Save, &Before, nullptr);
	FMemoryReader Reader(SnapshotBytes);
	FObjectAndNameAsStringProxyArchive Load(Reader, true);
	FJTSPlayerSnapshot After;
	TestTrue(TEXT("Older snapshots default to full vitals"), After.Satiety == 100.0f && After.Hydration == 100.0f);
	FJTSPlayerSnapshot::StaticStruct()->SerializeItem(Load, &After, nullptr);
	TestTrue(TEXT("Both vitals survive snapshot serialization"), After.Satiety == 45.0f && After.Hydration == 70.0f);
	Vitals->RestoreVitals(20.0f, 15.0f);
	CheckStrip(true, 4);
	CheckStrip(false, 3);
	Vitals->RestoreVitals(0.0f, 0.0f);
	CheckStrip(true, 0);
	CheckStrip(false, 0);

	Vitals->RestoreVitals(100.0f, 100.0f);
	Health->RestoreAuthoritativeHealth(BaseHealth * 0.6f);
	Health->ApplyDamage(1.0f, nullptr, nullptr);
	const float HitHealth = Health->GetHealth();
	Advance(4.95f);
	TestEqual(TEXT("A hit blocks healing during the first five seconds"), Health->GetHealth(), HitHealth);
	Advance(0.4f);
	TestTrue(TEXT("Healing starts after the damage delay"), Health->GetHealth() > HitHealth);
	const float BeforeFullRate = Health->GetHealth();
	Advance(1.0f);
	const float FullHydrationGain = Health->GetHealth() - BeforeFullRate;
	TestTrue(TEXT("Full hydration heals one HP per second after the delay"), FMath::IsNearlyEqual(FullHydrationGain, 1.0f, 0.06f));
	Vitals->RestoreVitals(100.0f, 50.0f);
	const float AtHalf = Health->GetHealth();
	Advance(1.0f);
	TestTrue(TEXT("Half hydration heals at half rate"), FMath::IsNearlyEqual(Health->GetHealth() - AtHalf, 0.5f, 0.02f));
	Vitals->RestoreVitals(100.0f, 25.0f);
	const float AtThreshold = Health->GetHealth();
	Advance(1.0f);
	TestTrue(TEXT("25 hydration still heals at quarter rate"), FMath::IsNearlyEqual(Health->GetHealth() - AtThreshold, 0.25f, 0.02f));
	Vitals->RestoreVitals(100.0f, 24.9f);
	const float DehydratedHealth = Health->GetHealth();
	Advance(1.0f);
	TestEqual(TEXT("Below 25 hydration stops healing"), Health->GetHealth(), DehydratedHealth);

	TestEqual(TEXT("Interior gravity is 980"), Movement->GetGravityZ(), -980.0f);
	TestEqual(TEXT("Interior gravity scale in the standard world is 1"), Movement->GravityScale, 1.0f);
	TestTrue(TEXT("Interior gravity points radially toward the floor"), Movement->GetGravityDirection().Equals(-FVector::ForwardVector));
	const auto* DebugLight = Character->FindComponentByClass<UPointLightComponent>();
	TestTrue(TEXT("Debug body light is off underground"), DebugLight && !DebugLight->IsVisible());
	Character->SetActorLocation(InteriorLocation + FVector(0, 0, 2000), false, nullptr, ETeleportType::TeleportPhysics);
	Advance(0.25f);
	TestTrue(TEXT("Surface gravity returns to 371"), FMath::IsNearlyEqual(Movement->GetGravityZ(), -371.0f, 0.01f));
	TestTrue(TEXT("Surface gravity remains radial"), Movement->GetGravityDirection().Equals((Planet->GetPlanetCenter() - Character->GetActorLocation()).GetSafeNormal()));
	TestTrue(TEXT("The debug body light stays off when the default camera crosses a lighting boundary"),
		DebugLight && !DebugLight->IsVisible());

	Vitals->RestoreVitals(20.0f, 15.0f);
	auto* Inventory = Character->GetInventoryComponent();
	Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Food)}, 0);
	TestTrue(TEXT("Held Food consumes one inventory unit"), Vitals->TryConsumeHeldSupply() && Inventory->GetItemCount(EJTSItemId::Food) == 0);
	TestEqual(TEXT("Food restores 35 satiety"), Vitals->GetSatiety(), 55.0f);
	FActorSpawnParameters SupplySpawn;
	SupplySpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Pickup = World->SpawnActor<AJTSWorldPickupActor>(Character->GetActorLocation() + FVector(0, 120, 0),
		FRotator::ZeroRotator, SupplySpawn);
	Pickup->InitializeItemInstance(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Water, 2));
	TestTrue(TEXT("Direct water consumes one world unit"), Pickup->TryConsumeSupply(Character) && Pickup->GetItemInstance().StackCount == 1);
	TestEqual(TEXT("Water restores 40 hydration"), Vitals->GetHydration(), 55.0f);
	auto* Ship = World->SpawnActor<AJTSSpacecraftActor>(Character->GetActorLocation() + FVector(0, 0, 6000),
		FRotator::ZeroRotator, SupplySpawn);
	TestTrue(TEXT("Boarding refills both vitals"), Character->EnterBoardedState(Ship)
		&& Vitals->GetSatiety() == 100.0f && Vitals->GetHydration() == 100.0f);

	World->EndPlay(EEndPlayReason::Quit);
	GI->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	GFrameCounter = PreviousFrame;
	return true;
}

#if WITH_EDITOR
namespace
{
AJTSCharacter* SetupStageR1Capture(FAutomationTestBase& Test, UWorld* World);

struct FJTSStageR1Capture : IAutomationLatentCommand
{
	explicit FJTSStageR1Capture(FAutomationTestBase* InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		if (!PlaySettings)
		{
			PlaySettings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
			PlaySettings->SetPlayNetMode(PIE_Standalone);
			PlaySettings->SetPlayNumberOfClients(1);
			PlaySettings->SetRunUnderOneProcess(true);
			PlaySettings->bLaunchSeparateServer = false;
			PlaySettings->EnableGameSound = false;
			PlaySettings->NewWindowWidth = 1280;
			PlaySettings->NewWindowHeight = 720;
			FRequestPlaySessionParams Request;
			Request.EditorPlaySettings = PlaySettings.Get();
			Request.GlobalMapOverride = TEXT("/Engine/Maps/Entry");
			Request.GameModeOverride = AGameModeBase::StaticClass();
			Request.bAllowOnlineSubsystem = false;
			Request.StartLocation = FVector(400, 400, 100);
			GEditor->RequestPlaySession(Request);
			Deadline = FPlatformTime::Seconds() + 45.0;
			return false;
		}
		if (!bSceneReady)
		{
			UWorld* World = GEditor->PlayWorld;
			if (!World || !World->GetGameViewport() || !World->GetFirstPlayerController())
			{
				if (FPlatformTime::Seconds() < Deadline) return false;
				Test->AddError(TEXT("A rendered PIE viewport did not start."));
				return true;
			}
			Character = SetupStageR1Capture(*Test, World);
			bSceneReady = true;
			NextStep = FPlatformTime::Seconds() + 2.0;
			return !Character.IsValid();
		}
		if (FPlatformTime::Seconds() < NextStep) return false;
		auto* Pawn = Character.Get();
		if (!Pawn)
		{
			Test->AddError(TEXT("Stage R1 capture lost its gameplay pawn."));
			return true;
		}
		constexpr const TCHAR* Names[] = {TEXT("full"), TEXT("mid"), TEXT("low")};
		constexpr float Satiety[] = {100.0f, 45.0f, 20.0f};
		constexpr float Hydration[] = {100.0f, 70.0f, 15.0f};
		if (Index == UE_ARRAY_COUNT(Names)) return true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir() / TEXT("Screenshots/StageR1")
			/ FString::Printf(TEXT("stageR1_back_%s.png"), Names[Index]));
		if (State == 0)
		{
			Pawn->GetMesh()->bPauseAnims = true;
			Pawn->GetVitalsComponent()->RestoreVitals(Satiety[Index], Hydration[Index]);
			IFileManager::Get().Delete(*Path, false, true, true);
			NextStep = FPlatformTime::Seconds() + 0.8;
			State = 1;
		}
		else if (State == 1)
		{
			FScreenshotRequest::RequestScreenshot(Path, false, false, false);
			NextStep = FPlatformTime::Seconds() + 0.5;
			Deadline = FPlatformTime::Seconds() + 15.0;
			State = 2;
		}
		else
		{
			if (IFileManager::Get().FileSize(*Path) <= 0)
			{
				if (FPlatformTime::Seconds() < Deadline) return false;
				Test->AddError(FString::Printf(TEXT("Viewport did not write %s"), *Path));
				return true;
			}
			Test->AddInfo(FString::Printf(TEXT("Rendered %s"), *Path));
			++Index;
			State = 0;
		}
		return false;
	}

	FAutomationTestBase* Test;
	TStrongObjectPtr<ULevelEditorPlaySettings> PlaySettings;
	TWeakObjectPtr<AJTSCharacter> Character;
	bool bSceneReady = false;
	double NextStep = 0.0;
	double Deadline = 0.0;
	int32 Index = 0;
	int32 State = 0;
};

AJTSCharacter* SetupStageR1Capture(FAutomationTestBase& Test, UWorld* World)
{
	auto* Controller = World->GetFirstPlayerController();
	auto* Class = LoadClass<AJTSCharacter>(nullptr, TEXT("/Game/Space/Blueprints/Player/BP_JTSPlayer_Casual_2.BP_JTSPlayer_Casual_2_C"));
	if (!Test.TestNotNull(TEXT("Production Casual_2 player blueprint"), Class)) return nullptr;
	const FVector Position(0, 0, 96);
	FActorSpawnParameters Spawn;
	Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	auto* Zone = World->SpawnActor<AJTSInteriorZone>(Position, FRotator::ZeroRotator, Spawn);
	auto* Character = World->SpawnActor<AJTSCharacter>(Class, Position, FRotator::ZeroRotator, Spawn);
	if (!Test.TestNotNull(TEXT("Casual_2 spawned in the dark room"), Character)) return nullptr;
	const auto* Asset = Character->GetMesh()->GetSkeletalMeshAsset();
	if (!Test.TestTrue(TEXT("Casual_2 uses SK_SkeletonAstronaut"), Asset && Asset->GetFName() == TEXT("SK_SkeletonAstronaut"))) return nullptr;
	Character->GetCharacterMovement()->DisableMovement();
	Character->GetMesh()->SetLightingChannels(false, true, false);
	Character->GetMesh()->SetOwnerNoSee(false);
	auto* Visual = Character->FindComponentByClass<UJTSCharacterVitalsVisualComponent>();
	Visual->RefreshVisibility();
	const auto* Bottom = Visual->GetSegment(true, 0);
	if (!Test.TestTrue(TEXT("Production strip attaches to the skeletal back"), Bottom && Bottom->GetAttachParent() == Character->GetMesh())) return nullptr;
	const auto* StripMaterial = Bottom->GetMaterial(0);
	if (!Test.TestTrue(TEXT("Runtime strip uses the authored emissive material"), StripMaterial
		&& StripMaterial->GetMaterial()->GetFName() == TEXT("M_CharacterVitalsStrip"))) return nullptr;
	const FVector LeftWaist = Bottom->GetComponentLocation() - Position;
	Test.TestTrue(TEXT("Satiety strip rests behind the left shoulder"), FVector::DotProduct(LeftWaist, Character->GetActorForwardVector()) < 0.0
		&& FVector::DotProduct(LeftWaist, Character->GetActorRightVector()) < 0.0);
	SetFloat(Character->GetVitalsComponent(), TEXT("SatietyDrainPerSecond"), 0.0f);
	SetFloat(Character->GetVitalsComponent(), TEXT("HydrationDrainPerSecond"), 0.0f);

	auto* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
	const auto AddWall = [&](const FVector& Offset, const FVector& Scale)
	{
		auto* Wall = World->SpawnActor<AStaticMeshActor>(Position + Offset, FRotator::ZeroRotator, Spawn);
		auto* Mesh = Wall->GetStaticMeshComponent();
		Mesh->SetMobility(EComponentMobility::Movable);
		Mesh->SetStaticMesh(Cube);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Wall->SetActorScale3D(Scale);
	};
	AddWall(FVector(0, 0, -106), FVector(12, 12, 0.2));
	AddWall(FVector(0, 0, 230), FVector(12, 12, 0.2));
	AddWall(FVector(-580, 0, 60), FVector(0.2, 12, 3.5));
	AddWall(FVector(580, 0, 60), FVector(0.2, 12, 3.5));
	AddWall(FVector(0, -580, 60), FVector(12, 0.2, 3.5));
	AddWall(FVector(0, 580, 60), FVector(12, 0.2, 3.5));
	// Restrict the faint neutral rim to the suit so the black room remains unlit.
	auto* Rim = World->SpawnActor<ADirectionalLight>(Position, FRotator(-28, 23, 0), Spawn);
	Rim->GetLightComponent()->SetMobility(EComponentMobility::Movable);
	Rim->GetLightComponent()->SetIntensity(0.24f);
	Rim->GetLightComponent()->SetLightingChannels(false, true, false);

	const FVector LookAt = Position + FVector(0, 0, 7);
	const FVector CameraPosition = LookAt - Character->GetActorForwardVector() * 314.0f + FVector(0, 0, 20);
	Test.TestTrue(TEXT("The pawn and camera are inside the unlit room"), Zone->Contains(Position) && Zone->Contains(CameraPosition));
	auto* Camera = World->SpawnActor<ACameraActor>(CameraPosition, (LookAt - CameraPosition).Rotation(), Spawn);
	auto* Lens = Camera->GetCameraComponent();
	Lens->SetFieldOfView(58.0f);
	Lens->SetConstraintAspectRatio(false);
	Lens->PostProcessSettings.bOverride_AutoExposureMethod = true;
	Lens->PostProcessSettings.AutoExposureMethod = AEM_Manual;
	Lens->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	Lens->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure = false;
	Lens->PostProcessSettings.bOverride_AutoExposureBias = true;
	Lens->PostProcessSettings.AutoExposureBias = 0.0f;
	Lens->PostProcessSettings.bOverride_BloomIntensity = true;
	Lens->PostProcessSettings.BloomIntensity = 0.35f;
	Lens->PostProcessSettings.bOverride_MotionBlurAmount = true;
	Lens->PostProcessSettings.MotionBlurAmount = 0.0f;
	Controller->SetViewTarget(Camera);
	IFileManager::Get().MakeDirectory(*(FPaths::ProjectSavedDir() / TEXT("Screenshots/StageR1")), true);
	return Character;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSStageR1Render, "JTS.Rendering.StageR1BackVitals",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSStageR1Render::RunTest(const FString&)
{
	if (!TestTrue(TEXT("PIE has a real RHI"), GEditor && FApp::CanEverRender())) return false;
	FAutomationTestFramework::Get().EnqueueLatentCommand(MakeShared<FJTSStageR1Capture>(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif

#endif
