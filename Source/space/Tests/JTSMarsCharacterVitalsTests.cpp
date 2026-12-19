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
#include "Engine/TargetPoint.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "HAL/FileManager.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/App.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/ObjectAndNameAsStringProxyArchive.h"
#include "UnrealClient.h"
#include "UObject/UnrealType.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSCharacterVitalsVisualComponent.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSExpeditionTypes.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Planets/Mars/JTSBMRecycler.h"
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

    TestTrue(TEXT("A character without a suit has no backpack material slot"),
        Character->GetMesh()->GetMaterialIndex(TEXT("M_JTS_RigBars")) == INDEX_NONE);
    Vitals->RestoreVitals(45.0f, 70.0f);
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
	Vitals->RestoreVitals(0.0f, 0.0f);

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
	Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator),
		UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Food, 3),
		UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Water, 3)}, 0);
	Advance(.5f);
	TestTrue(TEXT("Backpack auto-refills both deficits without changing held item"),
		Vitals->GetSatiety() == 100.f && Vitals->GetHydration() == 100.f
		&& Inventory->GetActiveItemId() == EJTSItemId::PortableCommunicator
		&& Inventory->GetItemCount(EJTSItemId::Food) == 1 && Inventory->GetItemCount(EJTSItemId::Water) == 1);
	Vitals->RestoreVitals(99.f, 59.99f);
	Advance(.5f);
	TestTrue(TEXT("Only consume a needed serving"), Inventory->GetItemCount(EJTSItemId::Food) == 1
		&& Inventory->GetItemCount(EJTSItemId::Water) == 0 && Vitals->GetHydration() == 100.f);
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsBioRecycler, "JTS.Mars.BioRecycler",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsBioRecycler::RunTest(const FString&)
{
	const uint64 PreviousFrame = GFrameCounter;
	auto* GI = NewObject<UGameInstance>(GEngine);
	GI->InitializeStandalone();
	auto* World = GI->GetWorld();
	World->InitializeActorsForPlay(FURL());
	auto* Recycler = World->SpawnActor<AJTSBMRecycler>();
	Recycler->JuvenileSeconds = .4f;
	Recycler->AdultSeconds = .6f;
	auto* Tray = World->SpawnActor<AStaticMeshActor>(FVector(-155, 0, -15), FRotator::ZeroRotator);
	auto* TrayMesh = Tray->GetStaticMeshComponent();
	TrayMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	TrayMesh->SetRelativeScale3D(FVector(1, 2, .2));
	TrayMesh->SetCollisionProfileName(TEXT("BlockAll"));
	auto* FoodOutlet = World->SpawnActor<ATargetPoint>(FVector(-155, -40, 64), FRotator::ZeroRotator);
	FoodOutlet->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	FoodOutlet->Tags.Add(TEXT("RecyclerFoodOutlet"));
	FoodOutlet->AttachToActor(Recycler, FAttachmentTransformRules::KeepWorldTransform);
	auto* WaterOutlet = World->SpawnActor<ATargetPoint>(FVector(-155, 40, 64), FRotator::ZeroRotator);
	WaterOutlet->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	WaterOutlet->Tags.Add(TEXT("RecyclerWaterOutlet"));
	WaterOutlet->AttachToActor(Recycler, FAttachmentTransformRules::KeepWorldTransform);
	auto* Character = World->SpawnActor<AJTSCharacter>(FVector(140, 0, 0), FRotator(0, 180, 0));
	auto* Inventory = Character->GetInventoryComponent();
	auto* Vitals = Character->GetVitalsComponent();
	auto* Interaction = Character->FindComponentByClass<UInteractionComponent>();
	World->BeginPlay();
	World->GetWorldSettings()->NotifyBeginPlay();
	Character->GetCharacterMovement()->DisableMovement();
	SetFloat(Vitals, TEXT("SatietyDrainPerSecond"), 0.f);
	SetFloat(Vitals, TEXT("HydrationDrainPerSecond"), 0.f);
	const auto Advance = [&](float Time)
	{
		for (float Step = 0.f; Step < Time; Step += .05f)
		{
			++GFrameCounter;
			World->Tick(LEVELTICK_All, .05f);
		}
	};
	const FName Worm(TEXT("TestWorm"));
	auto Adult = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse, 2);
	Adult.SpecimenId = Worm;
	auto Juvenile = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse, 2);
	Juvenile.SpecimenId = Worm;
	Juvenile.CreatureLifeStage = EJTSCreatureLifeStage::Juvenile;
	TestFalse(TEXT("Same species and different maturity each use a separate slot"), Adult.CanStackWith(Juvenile));
	TestEqual(TEXT("Unidentified samples retain the death suffix"), UJTSDiscoveryComponent::DisplayName(World, Juvenile).ToString(),
		FString(TEXT("???[死亡]")));
	Inventory->RestoreItems({Adult, Juvenile}, 0);
	Advance(.15f);
	TestEqual(TEXT("Standing within reach leaves the selected stack intact"), Inventory->GetItemAtSlot(0).StackCount, 2);
	TestTrue(TEXT("Standing within reach leaves the queue empty"), Recycler->GetState().Queue.IsEmpty());
	Inventory->SelectQuickbarSlot(1);
	Interaction->ServerTryInteract(Recycler);
	TestTrue(TEXT("E consumes the entire selected juvenile stack"), Inventory->GetItemAtSlot(1).IsEmpty());
	TestEqual(TEXT("E leaves the other corpse slot intact"), Inventory->GetItemAtSlot(0).StackCount, 2);
	Inventory->SelectQuickbarSlot(0);
	Interaction->ServerTryInteract(Recycler);
	TestEqual(TEXT("The recycler separates juvenile and adult batches"), Recycler->GetState().Queue.Num(), 2);
	Advance(.2f);
	TestTrue(TEXT("Processing progress advances before output delivery"), Recycler->GetProgress() > 0.f && Recycler->GetState().Food == 0);
	Advance(.85f);
	TestEqual(TEXT("Two juveniles produce two food"), Recycler->GetState().Food, 2);
	TestEqual(TEXT("Two juveniles produce four water"), Recycler->GetState().Water, 4);
	Advance(1.40f);
	TestTrue(TEXT("Both adult corpses are processed"), Recycler->GetState().Queue.IsEmpty());
	TestEqual(TEXT("Two adults add six food"), Recycler->GetState().Food, 8);
	TestEqual(TEXT("Two adults add two water"), Recycler->GetState().Water, 6);
	Interaction->ServerTryInteract(Recycler);
	TestEqual(TEXT("E at intake cannot collect food"), Inventory->GetItemCount(EJTSItemId::Food), 0);
	TestEqual(TEXT("E at intake cannot collect water"), Inventory->GetItemCount(EJTSItemId::Water), 0);
	const auto FindSupply = [&](EJTSItemId Id) -> AJTSWorldPickupActor*
	{
		for (TActorIterator<AJTSWorldPickupActor> It(World); It; ++It)
			if (It->GetOwner() == Recycler && It->GetItemInstance().ItemId == Id) return *It;
		return nullptr;
	};
	auto* Food = FindSupply(EJTSItemId::Food);
	auto* Water = FindSupply(EJTSItemId::Water);
	if (TestNotNull(TEXT("Food exits as a pickup"), Food) && TestNotNull(TEXT("Water exits as a pickup"), Water))
	{
		TestEqual(TEXT("Each pickup contains one unit of food"), Food->GetItemInstance().StackCount, 1);
		TestEqual(TEXT("Each pickup contains one unit of water"), Water->GetItemInstance().StackCount, 1);
		TestFalse(TEXT("A ship scanner cannot collect from the tray"), Food->ReserveForShipScan());
		Food->Interact_Implementation(Character);
		Water->Interact_Implementation(Character);
		TestEqual(TEXT("One food reaches the personal inventory"), Inventory->GetItemCount(EJTSItemId::Food), 1);
		TestEqual(TEXT("One water reaches the personal inventory"), Inventory->GetItemCount(EJTSItemId::Water), 1);
		TestEqual(TEXT("Picking up food deducts exactly one pending unit"), Recycler->GetState().Food, 7);
		TestEqual(TEXT("Picking up water deducts exactly one pending unit"), Recycler->GetState().Water, 5);
		Advance(.6f);
		TestNotNull(TEXT("The outlet dispenses the next unit after pickup"), FindSupply(EJTSItemId::Food));
	}

	Juvenile.StackCount = 3;
	Inventory->RestoreItems({Juvenile}, 0);
	Vitals->RestoreVitals(20.f, 0.f);
	TestTrue(TEXT("G consumes one raw corpse"), Vitals->TryConsumeHeldSupply());
	TestEqual(TEXT("One raw juvenile restores half of one food"), Vitals->GetSatiety(), 37.5f);
	TestEqual(TEXT("One raw juvenile restores half of two water"), Vitals->GetHydration(), 40.f);
	TestEqual(TEXT("First raw meal costs 15% capacity"), Vitals->GetNauseaPenalty(), .15f);
	TestTrue(TEXT("A second meal can be eaten while already nauseated"), Vitals->TryConsumeHeldSupply());
	TestEqual(TEXT("Second raw meal totals 20% capacity"), Vitals->GetNauseaPenalty(), .2f);
	TestTrue(TEXT("A third meal can be eaten"), Vitals->TryConsumeHeldSupply());
	TestEqual(TEXT("Third meal retains the same penalty ceiling"), Vitals->GetNauseaPenalty(), .2f);
	Vitals->RestoreVitals(59.f, 24.f);
	TestTrue(TEXT("Re-entering hunger clears nausea"), Vitals->IsHungry() && Vitals->GetNauseaPenalty() == 0.f);
	TestTrue(TEXT("Low hydration has its own thirst status"), Vitals->IsThirsty());
	Inventory->RestoreItems({Adult}, 0);
	TestTrue(TEXT("Raw adult can be consumed"), Vitals->TryConsumeHeldSupply());
	TestEqual(TEXT("One raw adult restores half of one water"), Vitals->GetHydration(), 44.f);
	TestTrue(TEXT("Processed food clears nausea even with a full stomach"),
		Vitals->TryConsumeSupply(EJTSItemId::Food) && Vitals->GetNauseaPenalty() == 0.f);
	TestTrue(TEXT("A later raw meal starts a new nausea cycle"), Vitals->TryConsumeHeldSupply() && Vitals->GetNauseaPenalty() == .15f);
	TestTrue(TEXT("Processed water also clears nausea"),
		Vitals->TryConsumeSupply(EJTSItemId::Water) && Vitals->GetNauseaPenalty() == 0.f);
	Vitals->SetNauseaSeverity(2);
	auto* Health = Character->GetHealthComponent();
	Health->ApplyDamage(Health->GetMaxHealth(), nullptr, nullptr, true);
	TestEqual(TEXT("Death clears nausea"), Vitals->GetNauseaPenalty(), 0.f);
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
	if (!Test.TestTrue(TEXT("Production player uses ExoSurveyor"), Asset && Asset->GetFName() == TEXT("SK_JTS_ExoSurveyor_UAL1"))) return nullptr;
	Character->GetCharacterMovement()->DisableMovement();
	Character->GetMesh()->SetLightingChannels(false, true, false);
	Character->GetMesh()->SetOwnerNoSee(false);
	auto* Visual = Character->FindComponentByClass<UJTSCharacterVitalsVisualComponent>();
	Visual->RefreshVisibility();
    const int32 Slot = Character->GetMesh()->GetMaterialIndex(TEXT("M_JTS_RigBars"));
    auto* Bars = Slot == INDEX_NONE ? nullptr : Cast<UMaterialInstanceDynamic>(Character->GetMesh()->GetMaterial(Slot));
    if (!Test.TestNotNull(TEXT("Suit owns the two backpack gauges"), Bars)) return nullptr;
    Character->GetVitalsComponent()->RestoreVitals(45.f, 70.f);
    Test.TestTrue(TEXT("Amber gauge reads satiety"), FMath::IsNearlyEqual(Bars->K2_GetScalarParameterValue(TEXT("HungerRatio")), .45f));
    Test.TestTrue(TEXT("Cyan gauge reads hydration"), FMath::IsNearlyEqual(Bars->K2_GetScalarParameterValue(TEXT("HydrationRatio")), .7f));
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
