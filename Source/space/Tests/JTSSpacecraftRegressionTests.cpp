#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "space/Components/JTSShipCabinCouplingComponent.h"
#include "InputKeyEventArgs.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "EnhancedInputComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "InputActionValue.h"
#include "InputCoreTypes.h"
#include "InputMappingContext.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PhysicsEngine/BodySetup.h"
#include "space/Components/JTSPlanetFragmentEnvelopeComponent.h"
#include "space/Components/JTSSolarHeat.h"
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "Kismet/GameplayStatics.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Components/JTSStellarLoadoutComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Modes/JTSSpaceWorldGameMode.h"
#include "UObject/UnrealType.h"
#include "UObject/UObjectGlobals.h"
#include "space/Components/JTSSpacecraftFlightMovementComponent.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Components/JTSSpacecraftInterferenceComponent.h"
#include "space/Components/JTSSpacecraftPresentationComponent.h"
#include "space/Components/JTSShipDockComponent.h"
#include "space/Components/JTSSpacecraftLandingSupportComponent.h"
#include "space/Components/JTSSpacecraftSurfaceEnvelopeComponent.h"
#include "space/World/JTSPlanetArrivalAnchor.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSStellarLootTable.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Ships/JTSShipDockActor.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "space/UI/JTSCelestialNavigationLibrary.h"
#include "space/UI/JTSCelestialMarkerWidget.h"
#include "space/Items/JTSStellarProgression.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Components/JTSPlanetSurfaceScatterComponent.h"
#include "space/World/JTSPlanetDistributionData.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/World/JTSPlanetColonyNest.h"
#include "space/World/JTSPlanetLandingManager.h"
#include "space/World/JTSPlanetLandingSite.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{

	float PhysicalAltitudeAtNavigationKilometers(float Kilometers)
	{
		return 8000.0f * (FMath::Exp(Kilometers / 12.0f) - 1.0f);
	}

	struct FShipTestWorld
	{
		UWorld* World;
		AJTSPlanetAnchor* Planet;
		AJTSSpaceWorldManager* Manager;
		AJTSSpacecraftActor* Ship;

		FShipTestWorld(UClass* ModeClass = nullptr)
		{
			const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false)
				.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			FURL URL;
			if (ModeClass)
			{
				URL.AddOption(*FString::Printf(TEXT("game=%s"), *ModeClass->GetPathName()));
				World->SetGameMode(URL);
			}
			World->InitializeActorsForPlay(URL);
			Planet = World->SpawnActor<AJTSPlanetAnchor>();
			AStaticMeshActor* Ground = World->SpawnActor<AStaticMeshActor>();
			Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
			Ground->SetActorScale3D(FVector(200.0));
			Ground->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			FindFProperty<FObjectProperty>(Planet->GetClass(), TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Planet, Ground);
			FindFProperty<FFloatProperty>(Planet->GetClass(), TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Planet, 10000.0f);
			Manager = World->SpawnActor<AJTSSpaceWorldManager>();
			Manager->SetCurrentPlanet(Planet);
			Manager->SetSurfaceGameplayReady(true);
			UClass* ShipClass = LoadClass<AJTSSpacecraftActor>(nullptr, TEXT("/Game/Space/Blueprints/Ships/BP_Spacecraft.BP_Spacecraft_C"));
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Ship = World->SpawnActor<AJTSSpacecraftActor>(ShipClass, FVector(0, 0, 12000), FRotator::ZeroRotator, Params);
			// This small sphere fixture authors its own compact support rig below. The
			// compatibility Blueprint now inherits production feet, tested on the real map.
			Ship->GetLandingSupportComponent()->Feet.Reset();
			Ship->DispatchBeginPlay();
		}

		~FShipTestWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}

		bool Park(const FVector& Up)
		{
			FJTSPlanetSurfaceFrame Frame;
			return Planet->GetSurfaceFrameAt(Up * 12000.0, FVector::ForwardVector, Frame)
				&& Ship->SnapSpacecraftToSurfaceTransform(Planet, Frame.Transform);
		}

		void ConfigureLandingRig()
		{
			auto* Support = Ship->GetLandingSupportComponent();
			Support->Feet.Reset();
			const float Height = Ship->GetLandingCollisionClearance(FVector::UpVector);
			for (int32 I = 0; I < 4; ++I)
			{
				FJTSLandingFootDefinition Foot;
				Foot.FootComponentName = FName(*FString::Printf(TEXT("TestFoot%d"), I));
				Foot.StrutComponentName = FName(*FString::Printf(TEXT("TestStrut%d"), I));
				Foot.DeployedContactFrame.SetLocation(FVector(I < 2 ? 100 : -100, I % 2 ? 100 : -100, -Height));
				for (const FName Name : {Foot.FootComponentName, Foot.StrutComponentName})
				{
					auto* Marker = NewObject<USceneComponent>(Ship, Name);
					Ship->AddInstanceComponent(Marker);
					Marker->SetupAttachment(Ship->GetRootComponent());
					Marker->RegisterComponent();
				}
				Support->Feet.Add(Foot);
			}
		}

		AJTSPlanetAnchor* AddFlightPlanet(const FName PlanetId, const FVector& PlanetCenter)
		{
			FActorSpawnParameters SpawnParameters;
			SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			AJTSPlanetAnchor* const AdditionalPlanet = World->SpawnActor<AJTSPlanetAnchor>(
				AJTSPlanetAnchor::StaticClass(),
				PlanetCenter,
				FRotator::ZeroRotator,
				SpawnParameters);
			FindFProperty<FNameProperty>(AdditionalPlanet->GetClass(), TEXT("PlanetId"))
				->SetPropertyValue_InContainer(AdditionalPlanet, PlanetId);
			FindFProperty<FFloatProperty>(AdditionalPlanet->GetClass(), TEXT("ApproximateRadius"))
				->SetPropertyValue_InContainer(AdditionalPlanet, 10000.0f);
			FindFProperty<FFloatProperty>(AdditionalPlanet->GetClass(), TEXT("GravityInfluenceRange"))
				->SetPropertyValue_InContainer(AdditionalPlanet, 12000.0f);
			AStaticMeshActor* const AdditionalGround = World->SpawnActor<AStaticMeshActor>(
				AStaticMeshActor::StaticClass(),
				PlanetCenter,
				FRotator::ZeroRotator,
				SpawnParameters);
			AdditionalGround->GetStaticMeshComponent()->SetStaticMesh(
				LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
			AdditionalGround->SetActorScale3D(FVector(200.0));
			AdditionalGround->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			FindFProperty<FObjectProperty>(AdditionalPlanet->GetClass(), TEXT("GameplaySurfaceActor"))
				->SetObjectPropertyValue_InContainer(AdditionalPlanet, AdditionalGround);
			Manager->RegisterPlanet(AdditionalPlanet);
			return AdditionalPlanet;
		}

		APlayerController* AddPlayer(AJTSCharacter*& Character, bool bLocalController = false)
		{
			APlayerController* Controller = bLocalController
				? World->SpawnActor<AJTSPlayerController>()
				: World->SpawnActor<APlayerController>();
			if (bLocalController)
			{
				Controller->SetAsLocalPlayerController();
			}
			AJTSPlayerState* State = World->SpawnActor<AJTSPlayerState>();
			State->SetOwner(Controller);
			Controller->SetPlayerState(State);
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Character = World->SpawnActor<AJTSCharacter>(AJTSCharacter::StaticClass(),
				Ship->GetActorLocation() + Ship->GetActorRightVector() * 600.0, Ship->GetActorRotation(), Params);
			Character->SetGameplayPlanet(Planet);
			Character->DispatchBeginPlay();
			Controller->Possess(Character);
			return Controller;
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSInventorySelectedQuickbarRegression, "JTS.Inventory.SelectedQuickbarReceivesHoldable",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSInventorySelectedQuickbarRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	Fixture.AddPlayer(Character);
	UJTSInventoryComponent* const Inventory = IsValid(Character) ? Character->GetInventoryComponent() : nullptr;
	if (!TestNotNull(TEXT("Character owns an inventory"), Inventory))
	{
		return false;
	}

	Inventory->RestoreItems({}, 1);
	TestEqual(TEXT("Selected quickbar slot remains the player's choice"), Inventory->GetSelectedQuickbarSlot(), 1);
	TestTrue(TEXT("Selected quickbar slot starts empty"), Inventory->GetItemAtSlot(1).IsEmpty());
	TestTrue(TEXT("Holdable can enter the inventory"), Inventory->TryAddItemById(EJTSItemId::RailPistol));
	TestTrue(TEXT("Holdable is placed in the selected empty quickbar slot"), Inventory->GetItemAtSlot(1).ItemId == EJTSItemId::RailPistol);
	TestTrue(TEXT("Placed holdable becomes the active item"), Inventory->GetActiveItemId() == EJTSItemId::RailPistol);
	TestTrue(TEXT("Unselected empty quickbar slot remains untouched"), Inventory->GetItemAtSlot(0).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSItemDefinitionCacheGcRegression, "JTS.Inventory.ItemDefinitionSurvivesGarbageCollection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSItemDefinitionCacheGcRegression::RunTest(const FString& Parameters)
{
	const FString Before = UJTSItemDefinitionLibrary::GetItemDisplayName(EJTSItemId::RailPistol).ToString();
	CollectGarbage(RF_NoFlags);
	const FString After = UJTSItemDefinitionLibrary::GetItemDisplayName(EJTSItemId::RailPistol).ToString();
	TestEqual(TEXT("Cached definition survives garbage collection"), After, Before);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDockFlightIndependenceRegression, "JTS.Spacecraft.DocksDoNotGateFlightGearOrDisembark",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDockFlightIndependenceRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Independent-mechanism test parks the ship"), Fixture.Park(FVector::UpVector))) return false;
	AJTSCharacter* Driver = nullptr; Fixture.AddPlayer(Driver,true);
	if (!TestTrue(TEXT("Driver boards"),Fixture.Ship->TryBoardPlayer(Driver))) return false;
	auto* Modules = Fixture.Ship->GetDockComponent(); Modules->SetComponentTickEnabled(false);
	for (TActorIterator<AJTSShipDockActor> It(Fixture.World); It; ++It)
	{
		if (It->GetOwner()!=Fixture.Ship || !It->bDeployable) continue;
		It->DeploymentDuration=0.05f; It->RetractionDuration=60.f; It->SetDeployed(true);
	}
	Fixture.World->Tick(LEVELTICK_All,0.1f);
	for (TActorIterator<AJTSShipDockActor> It(Fixture.World); It; ++It) if (It->GetOwner()==Fixture.Ship) It->Tick(0.1f);
	auto* Presentation=Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>();
	Presentation->TickComponent(5.f,LEVELTICK_All,nullptr);
	Modules->NotifyTakeoff();
	TestTrue(TEXT("A retracting dock does not lock landed disembark"),Fixture.Ship->CanDisembarkPlayer(Driver));
	TestFalse(TEXT("Intentionally slow modules are still outside the bay"),Modules->AreAllStowed());
	TestTrue(TEXT("Takeoff starts immediately with slow modules still retracting"),Fixture.Ship->BeginSurfaceTakeoff());
	TestFalse(TEXT("Takeoff immediately leaves the landed state"),Fixture.Ship->IsLanded());
	TestTrue(TEXT("Authoritative flight movement is immediately active"),Fixture.Ship->GetFlightMovementComponent()->IsActive());
	const float GearBefore=Presentation->GetGearDeployAlpha();
	Presentation->TickComponent(0.1f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("The gear retracts while docks remain unfolded"),Presentation->GetGearDeployAlpha()<GearBefore && !Modules->AreAllStowed());
	const FVector Start=Fixture.Ship->GetActorLocation();
	Fixture.Ship->GetFlightMovementComponent()->TickComponent(0.1f,LEVELTICK_All,nullptr);
	TestTrue(TEXT("Hull motion ignores its own fixed terminal and retracting plugins"),
		FVector::Dist(Fixture.Ship->GetActorLocation(),Start)>0.01f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSLandedHeadlightsRegression, "JTS.Spacecraft.LandedHeadlights",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSLandedHeadlightsRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	Fixture.AddPlayer(Character, true);
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Fixture.Ship->ServerToggleHeadlights_Implementation();
	TestFalse(TEXT("On-foot players cannot change ship lights"), Fixture.Ship->AreHeadlightsOn());
	TestTrue(TEXT("Player boards the landed ship"), Fixture.Ship->TryBoardPlayer(Character));
	Fixture.Ship->FlightHeadlightStarted(FInputActionValue(true));
	TestTrue(TEXT("A boarded driver can enable landed headlights with L"), Fixture.Ship->AreHeadlightsOn());
	Fixture.Ship->FlightState = EJTSSpacecraftFlightState::Flying;
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	TestTrue(TEXT("Touchdown preserves the requested light state"), Fixture.Ship->AreHeadlightsOn());
	Fixture.Ship->ServerToggleHeadlights_Implementation();
	TestFalse(TEXT("A landed driver can switch headlights off"), Fixture.Ship->AreHeadlightsOn());
	Fixture.Ship->ServerToggleHeadlights_Implementation();
	TestTrue(TEXT("Driver can switch lights on again"), Fixture.Ship->AreHeadlightsOn());
	TestTrue(TEXT("Driver disembarks the landed ship"), Fixture.Ship->TryDisembarkPlayer(Character));
	Fixture.Ship->ServerToggleHeadlights_Implementation();
	TestTrue(TEXT("Disembarking preserves illumination and denies further control"), Fixture.Ship->AreHeadlightsOn());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSPreflightGearRegression, "JTS.Spacecraft.PreflightGear",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSPreflightGearRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	auto* Presentation = Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>();
	if (!TestNotNull(TEXT("Production craft has presentation"), Presentation)) return false;
	Fixture.Manager->Destroy();
	Presentation->TickComponent(5.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Preflight craft keeps its landing gear deployed"), Presentation->GetGearDeployAlpha(), 1.0f);
	Fixture.Manager = Fixture.World->SpawnActor<AJTSSpaceWorldManager>();
	Presentation->TickComponent(5.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Flying in space retracts the same gear"), Presentation->GetGearDeployAlpha(), 0.0f);
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Presentation->TickComponent(5.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Touchdown deploys the gear again"), Presentation->GetGearDeployAlpha(), 1.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSUnarmedAimRegression, "JTS.Character.UnarmedAim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSUnarmedAimRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	Fixture.AddPlayer(Character);
	UJTSInventoryComponent* const Inventory = IsValid(Character) ? Character->GetInventoryComponent() : nullptr;
	UJTSRangedWeaponComponent* const Aim = IsValid(Character)
		? Character->FindComponentByClass<UJTSRangedWeaponComponent>() : nullptr;
	if (!TestNotNull(TEXT("Unarmed character has an inventory"), Inventory)
		|| !TestNotNull(TEXT("Unarmed character has an aim component"), Aim))
	{
		return false;
	}

	Inventory->RestoreItems({}, 0);
	Aim->StartAim();
	TestTrue(TEXT("Empty hands can enter view aim"), Aim->IsAiming());
	Aim->StopAim();
	TestFalse(TEXT("Releasing aim returns empty hands to normal view"), Aim->IsAiming());
	FJTSItemInstance HeadLamp;
	HeadLamp.ItemId = EJTSItemId::WaistLamp;
	HeadLamp.StackCount = 1;
	Inventory->RestoreItems({ HeadLamp }, 0);
	TestTrue(TEXT("Headlamp occupies the selected inventory slot"), Inventory->GetActiveItemId() == EJTSItemId::WaistLamp);
	Aim->StartAim();
	TestTrue(TEXT("Selecting an unlit headlamp leaves hands free to aim"), Aim->IsAiming());
	Aim->StopAim();
	Inventory->RequestToggleWaistLamp();
	TestTrue(TEXT("Headlamp can be worn while selected"), Inventory->IsWaistLampEquipped());
	Aim->StartAim();
	TestTrue(TEXT("Wearing a lit headlamp leaves hands free to aim"), Aim->IsAiming());
	Aim->StopAim();
	TestTrue(TEXT("A melee tool can enter the inventory beside the headlamp"), Inventory->TryAddItemById(EJTSItemId::PowerHammer));
	TestTrue(TEXT("A melee tool can be selected while wearing the headlamp"), Inventory->SelectQuickbarSlot(1));
	Aim->StartAim();
	TestFalse(TEXT("A held melee tool does not enter ranged aim even with the headlamp on"), Aim->IsAiming());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSClimbingRopeShopTest, "JTS.Mars.Surface.ClimbingRopeShop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSClimbingRopeShopTest::RunTest(const FString&)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	auto* PlayerState = Fixture.AddPlayer(Character)->GetPlayerState<AJTSPlayerState>();
	const auto Id = EJTSItemId::ClimbingRope;
	const auto* Definition = UJTSItemDefinitionLibrary::GetItemDefinition(Character, Id);
	if (!TestNotNull(TEXT("Rope definition"), Definition) || !TestNotNull(TEXT("Buyer"), PlayerState)) return false;
	TestTrue(TEXT("Default shop includes rope"), UJTSItemDefinitionLibrary::GetDefaultShopCatalog().Contains(Id));
	TestTrue(TEXT("Purchasable and holdable"), Definition->IsHoldable() && Definition->HasCapability(EJTSItemCapability::ShopPurchasable));
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	auto* Terminal = Fixture.Ship->GetDockComponent()->GetTerminal();
	Character->SetActorLocation(Terminal->GetScreenWorldLocation() + Terminal->ScreenAnchor->GetRightVector() * 120);
	Fixture.Ship->DepositResourceAmounts({{EJTSResourceType::Rock, 2}, {EJTSResourceType::Ore, 2}});
	const int32 Rock = Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock);
	const int32 Ore = Fixture.Ship->GetResourceAmount(EJTSResourceType::Ore);
	TestEqual(TEXT("New expedition can buy rope"), Fixture.Ship->TryPurchase(Character, Id), EJTSShopPurchaseResult::Succeeded);
	TestEqual(TEXT("Rock spent"), Rock - Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock), 2);
	TestEqual(TEXT("Ore spent"), Ore - Fixture.Ship->GetResourceAmount(EJTSResourceType::Ore), 2);
	TestEqual(TEXT("Locker delivery"), PlayerState->GetShipLockerSlot(0).StandardItem.ItemId, Id);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSShipLockerRegression, "JTS.Spacecraft.ShipLockerAndStellarLoot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSShipLockerRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	APlayerController* const Controller = Fixture.AddPlayer(Character);
	AJTSPlayerState* const LockerState = Controller->GetPlayerState<AJTSPlayerState>();
	UJTSInventoryComponent* const CarriedInventory = Character->GetInventoryComponent();
	if (!TestNotNull(TEXT("Player has locker state"), LockerState)
		|| !TestNotNull(TEXT("Player has carried inventory"), CarriedInventory)) return false;
	const UJTSStellarLootTable* const Table = Fixture.Ship->GetStellarLootTable();
	if (!TestNotNull(TEXT("Blueprint supplies the stellar loot data asset"), Table)) return false;

	for (int32 Index = 0; Index < AJTSPlayerState::ShipLockerCapacity; ++Index)
	{
		TestTrue(TEXT("Purchase fills a distinct terminal slot"),
			LockerState->TryStorePurchasedItem(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::RailPistol)));
	}
	TestFalse(TEXT("Thirty-slot locker rejects overflow"), LockerState->HasFreeShipLockerSlot());
	TestFalse(TEXT("Overflow purchase stays rejected"),
		LockerState->TryStorePurchasedItem(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::RailPistol)));
	TestEqual(TEXT("Purchases do not enter carried inventory"), CarriedInventory->GetItemCount(EJTSItemId::RailPistol), 0);

	const FJTSShipLockerSlot First = LockerState->GetShipLockerSlot(0);
	TestFalse(TEXT("Stale drag token cannot delete"), LockerState->TryDeleteShipLockerSlot(0, FGuid::NewGuid()));
	TestTrue(TEXT("Matching drag token deletes one slot"), LockerState->TryDeleteShipLockerSlot(0, First.SlotToken));
	TestTrue(TEXT("Deletion frees a slot"), LockerState->HasFreeShipLockerSlot());
	const FJTSShipLockerSlot Second = LockerState->GetShipLockerSlot(1);
	TestTrue(TEXT("A standard item can be taken deliberately"),
		LockerState->TryTakeShipLockerItem(1, Second.SlotToken, CarriedInventory, Table));
	TestEqual(TEXT("Taking adds to carried inventory"), CarriedInventory->GetItemCount(EJTSItemId::RailPistol), 1);
	int32 CarriedPistolSlot = INDEX_NONE;
	for (int32 Index = 0; Index < CarriedInventory->GetItemSlots().Num(); ++Index)
	{
		if (CarriedInventory->GetItemAtSlot(Index).ItemId == EJTSItemId::RailPistol)
		{
			CarriedPistolSlot = Index;
			break;
		}
	}
	TestTrue(TEXT("Purchase fills an empty locker slot for exchange"),
		LockerState->TryStorePurchasedItem(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PowerHammer)));
	const FJTSShipLockerSlot BeforeSwap = LockerState->GetShipLockerSlot(0);
	const FGuid OriginalCarriedId = CarriedInventory->GetItemAtSlot(CarriedPistolSlot).InstanceId;
	TestFalse(TEXT("Exchange rejects stale carried instance"),
		LockerState->TryExchangeShipLockerItemWithCarriedSlot(0, BeforeSwap.SlotToken,
			CarriedInventory, CarriedPistolSlot, FGuid::NewGuid(), Table));
	TestTrue(TEXT("Occupied carried slot exchanges exact item payloads"),
		LockerState->TryExchangeShipLockerItemWithCarriedSlot(0, BeforeSwap.SlotToken,
			CarriedInventory, CarriedPistolSlot, OriginalCarriedId, Table));
	TestEqual(TEXT("Locker receives replaced carried item"),
		LockerState->GetShipLockerSlot(0).StandardItem.ItemId, EJTSItemId::RailPistol);
	TestEqual(TEXT("Carried target receives locker item"),
		CarriedInventory->GetItemAtSlot(CarriedPistolSlot).ItemId, EJTSItemId::PowerHammer);
	TestFalse(TEXT("Exchange invalidates the old locker token"),
		LockerState->TryExchangeShipLockerItemWithCarriedSlot(0, BeforeSwap.SlotToken,
			CarriedInventory, CarriedPistolSlot,
			CarriedInventory->GetItemAtSlot(CarriedPistolSlot).InstanceId, Table));
	TestTrue(TEXT("Replaced locker item can be discarded"), LockerState->TryDeleteShipLockerSlot(0,
		LockerState->GetShipLockerSlot(0).SlotToken));
	TestFalse(TEXT("Stale carried item cannot be stored"),
		LockerState->TryStoreCarriedItemAtSlot(0, CarriedInventory, CarriedPistolSlot, FGuid::NewGuid()));
	TestTrue(TEXT("Carried item moves into the chosen locker slot"),
		LockerState->TryStoreCarriedItemAtSlot(0, CarriedInventory, CarriedPistolSlot,
			CarriedInventory->GetItemAtSlot(CarriedPistolSlot).InstanceId));
	TestEqual(TEXT("Transfer removes the carried copy"), CarriedInventory->GetItemCount(EJTSItemId::PowerHammer), 0);
	TestTrue(TEXT("Transfer preserves the item in the locker"),
		LockerState->GetShipLockerSlot(0).StandardItem.ItemId == EJTSItemId::PowerHammer);
	TestTrue(TEXT("Dropping locker item on an empty carried slot fills that exact slot"),
		LockerState->TryExchangeShipLockerItemWithCarriedSlot(0,
			LockerState->GetShipLockerSlot(0).SlotToken, CarriedInventory, CarriedPistolSlot, FGuid(), Table));
	TestTrue(TEXT("Locker slot becomes empty after direct placement"), LockerState->GetShipLockerSlot(0).IsEmpty());
	TestEqual(TEXT("Direct placement keeps the chosen carried slot"),
		CarriedInventory->GetItemAtSlot(CarriedPistolSlot).ItemId, EJTSItemId::PowerHammer);
	TestTrue(TEXT("Carried item can return to the locker"),
		LockerState->TryStoreCarriedItemAtSlot(0, CarriedInventory, CarriedPistolSlot,
			CarriedInventory->GetItemAtSlot(CarriedPistolSlot).InstanceId));
	TestTrue(TEXT("Transferred item can be discarded"), LockerState->TryDeleteShipLockerSlot(0,
		LockerState->GetShipLockerSlot(0).SlotToken));
	TestTrue(TEXT("Stellar text item uses the terminal slot"), LockerState->TryStoreStellarItem(TEXT("FireCore")));
	TestTrue(TEXT("A standard item occupies the carried target before a stellar swap"),
		CarriedInventory->TryAddItemById(EJTSItemId::RailPistol, 1));
	const FGuid CarriedBeforeStellarSwap = CarriedInventory->GetItemAtSlot(CarriedPistolSlot).InstanceId;
	const FGuid StellarLockerToken = LockerState->GetShipLockerSlot(0).SlotToken;
	TestFalse(TEXT("Stellar text cannot exchange with an occupied ordinary slot"),
		LockerState->TryExchangeShipLockerItemWithCarriedSlot(0,
			LockerState->GetShipLockerSlot(0).SlotToken, CarriedInventory,
			CarriedPistolSlot, CarriedBeforeStellarSwap, Table));
	TestEqual(TEXT("Rejected swap preserves the ordinary item"),
		CarriedInventory->GetItemAtSlot(CarriedPistolSlot).InstanceId, CarriedBeforeStellarSwap);
	TestEqual(TEXT("Rejected swap preserves the stellar item"), LockerState->GetShipLockerSlot(0).SlotToken, StellarLockerToken);
	TestFalse(TEXT("Take button cannot send stellar text into ordinary inventory"),
		LockerState->TryTakeShipLockerItem(0, LockerState->GetShipLockerSlot(0).SlotToken,
			CarriedInventory, Table));
	FJTSItemInstance RemovedCarriedItem;
	CarriedInventory->TryExtractItemAtSlot(CarriedPistolSlot, CarriedBeforeStellarSwap, RemovedCarriedItem);
	TestFalse(TEXT("Stellar text cannot enter an empty ordinary slot either"),
		LockerState->TryExchangeShipLockerItemWithCarriedSlot(0, StellarLockerToken,
			CarriedInventory, CarriedPistolSlot, FGuid(), Table));
	TestTrue(TEXT("Rejected placement keeps ordinary target empty"), CarriedInventory->GetItemAtSlot(CarriedPistolSlot).IsEmpty());
	TestTrue(TEXT("Stellar goods can move within the thirty-slot shop inventory"),
		LockerState->TryMoveShipLockerSlot(0, StellarLockerToken, 1, FGuid()));
	TestEqual(TEXT("Shop relocation preserves stellar identity"), LockerState->GetShipLockerSlot(1).StellarItemId, FName(TEXT("FireCore")));

	TestEqual(TEXT("Document pool has eighteen unique entries"), Table->Entries.Num(), 18);
	TestTrue(TEXT("Fire jet pairs with fire core"), Table->CanCombine(TEXT("FireCore"), TEXT("JetTube")));
	TestTrue(TEXT("Light focus pairs with light core"), Table->CanCombine(TEXT("LightCore"), TEXT("FocusTube")));
	TestTrue(TEXT("Dark black hole pairs with dark core"), Table->CanCombine(TEXT("DarkCore"), TEXT("BlackHoleTube")));
	TestFalse(TEXT("Mismatched core and attachment cannot combine"), Table->CanCombine(TEXT("WaterCore"), TEXT("JetTube")));
	TestFalse(TEXT("Firmware cannot act as an attachment"), Table->CanCombine(TEXT("FireCore"), TEXT("UpgradeFirmware")));
	TArray<double> BaseProbabilities;
	TestTrue(TEXT("Empty history has a valid roll distribution"),
		Table->GetRollProbabilities({}, BaseProbabilities));
	double ProbabilityTotal = 0.0;
	for (const double Probability : BaseProbabilities) ProbabilityTotal += Probability;
	TestTrue(TEXT("Displayed roll probabilities add up to one"),
		FMath::IsNearlyEqual(ProbabilityTotal, 1.0, 0.000001));
	const int32 FireCoreIndex = Table->Entries.IndexOfByPredicate([](const FJTSStellarLootEntry& Entry)
	{
		return Entry.ItemId == FName(TEXT("FireCore"));
	});
	if (!TestTrue(TEXT("Fire core is in the configured pool"), FireCoreIndex != INDEX_NONE)) return false;
	// Personal history U: each newly discovered core kind lowers every core and never shrinks the core total's order.
	TArray<FName> History;
	TArray<double> PreviousProbabilities = BaseProbabilities;
	for (const FJTSStellarLootEntry& Entry : Table->Entries)
	{
		if (!Entry.bCore) continue;
		History.Add(Entry.ItemId);
		TArray<double> Next;
		TestTrue(TEXT("History step has a valid distribution"), Table->GetRollProbabilities(History, Next));
		double NextTotal = 0.0;
		for (const double Probability : Next) NextTotal += Probability;
		TestTrue(TEXT("History step probabilities add up to one"), FMath::IsNearlyEqual(NextTotal, 1.0, 0.000001));
		for (int32 Index = 0; Index < Table->Entries.Num(); ++Index)
		{
			if (Table->Entries[Index].bCore)
			{
				TestTrue(TEXT("Every core gets rarer as more kinds are discovered"),
					Next[Index] < PreviousProbabilities[Index]);
			}
		}
		PreviousProbabilities = Next;
	}
	TArray<FName> RepeatedHistory = { TEXT("FireCore"), TEXT("FireCore"), TEXT("JetTube") };
	TestEqual(TEXT("Repeated cores and non-cores do not grow U"),
		Table->CountDiscoveredCoreKinds(RepeatedHistory), 1);
	FName Result;
	TestTrue(TEXT("Configured pool rolls a known item"), Table->Roll(LockerState->GetDiscoveredStellarCoreIds(), Result));
	TestTrue(TEXT("Rolled item exists in the configured pool"), Table->FindEntry(Result) != nullptr);

	LockerState->RestoreShipLockerSlots({});
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	if (!TestTrue(TEXT("Fixture player can use the parked ship terminal"), Fixture.Ship->CanUseShipTerminal(Character))) return false;
	TestTrue(TEXT("Ship accepts shop materials"), Fixture.Ship->DepositResourceAmounts({ { EJTSResourceType::Rock, 20 }, { EJTSResourceType::Ore, 20 } }));
	TestEqual(TEXT("Purchase succeeds into locker"), Fixture.Ship->TryPurchase(Character, EJTSItemId::PowerHammer), EJTSShopPurchaseResult::Succeeded);
	TestEqual(TEXT("Purchase remains out of carried inventory"), CarriedInventory->GetItemCount(EJTSItemId::PowerHammer), 0);
	{
		// Normal-weapon upgrade: server charges Rock/Ore, raises the level, and validates the skill budget.
		Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
		AJTSShipDockActor* WeaponDock = nullptr;
		for (TActorIterator<AJTSShipDockActor> It(Fixture.World); It; ++It)
			if (It->GetOwner() == Fixture.Ship && It->GetService() == EJTSShipDockService::WeaponModification) WeaponDock = *It;
		if (!TestNotNull(TEXT("Production loadout supplies the independent weapon dock"), WeaponDock)) return false;
		TestFalse(TEXT("The ship terminal cannot remotely authorize weapon upgrades"),
			Fixture.Ship->TryUpgradeLockerWeapon(Character, 0, LockerState->GetShipLockerSlot(0).SlotToken));
		WeaponDock->DeploymentDuration = 0.05f;
		Fixture.Ship->GetDockComponent()->SetComponentTickEnabled(false);
		WeaponDock->SetDeployed(true);
		Fixture.World->Tick(LEVELTICK_All, 0.1f);
		WeaponDock->Tick(0.1f);
		Character->SetActorLocation(WeaponDock->GetScreenWorldLocation() + WeaponDock->ScreenAnchor->GetRightVector() * 100);

		if (!TestTrue(TEXT("Weapon operations require the deployed physical display"), WeaponDock->CanUseDock(Character))) return false;
		const FGuid WeaponToken = LockerState->GetShipLockerSlot(0).SlotToken;
		const int32 RockBefore = Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock);
		const int32 OreBefore = Fixture.Ship->GetResourceAmount(EJTSResourceType::Ore);
		TestFalse(TEXT("A stale token cannot upgrade a weapon"), Fixture.Ship->TryUpgradeLockerWeapon(Character, 0, FGuid::NewGuid()));
		TestEqual(TEXT("A rejected upgrade charges nothing"), Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock), RockBefore);
		TestFalse(TEXT("Five points exceed the level one budget"), LockerState->TryApplyWeaponPoints(0, WeaponToken, { 5, 0, 0, 0, 0, 0 }));
		TestTrue(TEXT("Four points fit the level one budget"), LockerState->TryApplyWeaponPoints(0, WeaponToken, { 4, 0, 0, 0, 0, 0 }));
		TestTrue(TEXT("Weapon upgrade succeeds with materials"), Fixture.Ship->TryUpgradeLockerWeapon(Character, 0, WeaponToken));
		const FJTSItemInstance Upgraded = LockerState->GetShipLockerSlot(0).StandardItem;
		TestEqual(TEXT("Body level rises by one"), Upgraded.WeaponBodyLevel, 2);
		TestEqual(TEXT("Recorded skill points survive the upgrade"), static_cast<int32>(Upgraded.WeaponPoints.IsValidIndex(0) ? Upgraded.WeaponPoints[0] : 0), 4);
		TestTrue(TEXT("Upgrade spent Rock and Ore"), Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock) < RockBefore
			&& Fixture.Ship->GetResourceAmount(EJTSResourceType::Ore) < OreBefore);
		TestTrue(TEXT("Level two budget accepts eight points"), LockerState->TryApplyWeaponPoints(0, WeaponToken, { 4, 4, 0, 0, 0, 0 }));
		TestTrue(TEXT("Free reset clears the points"), LockerState->TryApplyWeaponPoints(0, WeaponToken, {})
			&& LockerState->GetShipLockerSlot(0).StandardItem.WeaponPoints.IsEmpty());
		Fixture.Ship->DepositResourceAmounts({ { EJTSResourceType::Rock, RockBefore - Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock) },
			{ EJTSResourceType::Ore, OreBefore - Fixture.Ship->GetResourceAmount(EJTSResourceType::Ore) } });
	}
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	const FGuid RollRequestId = FGuid::NewGuid();
	FName AwardedItem;
	int32 AwardedSlot = INDEX_NONE;
	TestEqual(TEXT("Server roll succeeds"), Fixture.Ship->TryRollStellarItem(Character, AwardedItem, AwardedSlot, RollRequestId), EJTSStellarRollResult::Succeeded);
	const FJTSShipLockerSlot Reserved = LockerState->GetShipLockerSlot(AwardedSlot);
	TestTrue(TEXT("Roll reserves one locked slot before reveal"), AwardedSlot == 1 && Reserved.bPendingStellarReveal);
	TestFalse(TEXT("Pending award cannot be deleted"), LockerState->TryDeleteShipLockerSlot(AwardedSlot, Reserved.SlotToken));
	TestTrue(TEXT("Award can be revealed"), LockerState->TryRevealStellarItem(AwardedSlot, Reserved.SlotToken));
	TestTrue(TEXT("Revealed award is stored"), !AwardedItem.IsNone()
		&& LockerState->GetShipLockerSlot(AwardedSlot).StellarItemId == AwardedItem
		&& !LockerState->GetShipLockerSlot(AwardedSlot).bPendingStellarReveal);
	FName ReplayedItem;
	int32 ReplayedSlot = INDEX_NONE;
	TestEqual(TEXT("A resent request replays the stored roll"),
		Fixture.Ship->TryRollStellarItem(Character, ReplayedItem, ReplayedSlot, RollRequestId), EJTSStellarRollResult::Succeeded);
	TestTrue(TEXT("Replay returns the same prize and slot without a second charge"),
		ReplayedItem == AwardedItem && ReplayedSlot == AwardedSlot);
	for (int32 Index = 2; Index < AJTSPlayerState::ShipLockerCapacity; ++Index)
	{
		TestTrue(TEXT("A standard item fills each remaining locker slot"),
			LockerState->TryStorePurchasedItem(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::RailPistol)));
	}
	TestFalse(TEXT("All locker slots are occupied before testing overflow"), LockerState->HasFreeShipLockerSlot());
	TestEqual(TEXT("Full locker blocks purchase before spending"), Fixture.Ship->TryPurchase(Character, EJTSItemId::PowerHammer), EJTSShopPurchaseResult::InventoryFull);
	TestEqual(TEXT("Full locker blocks a roll"), Fixture.Ship->TryRollStellarItem(Character, AwardedItem, AwardedSlot), EJTSStellarRollResult::InventoryFull);

	// Stellar progression rules: 30 recorded points under an 18-point core scale to 60 percent and never rewrite the record.
	{
		const TArray<uint8> Recorded = { 10, 8, 6, 4, 2, 0 };
		TArray<double> Effective;
		FJTSStellarProgression::ComputeEffectiveLevels(Recorded, 18, Effective);
		TestTrue(TEXT("18 point core scales 30 recorded points"), FMath::IsNearlyEqual(Effective[0], 6.0) && FMath::IsNearlyEqual(Effective[1], 4.8));
		FJTSStellarProgression::ComputeEffectiveLevels(Recorded, 40, Effective);
		TestTrue(TEXT("A larger budget never exceeds the recorded points"), FMath::IsNearlyEqual(Effective[0], 10.0));
		TestEqual(TEXT("Core level 1 has no budget"), FJTSStellarProgression::GetCoreBudget(1), 0);
		TestEqual(TEXT("Core level 61 has the full budget"), FJTSStellarProgression::GetCoreBudget(61), 60);
		int32 TotalUnits = 0;
		for (int32 Level = 1; Level < 61; ++Level) TotalUnits += FJTSStellarProgression::GetUpgradeUnitCost(Level);
		TestEqual(TEXT("Maxing a core costs 210 firmware units"), TotalUnits, 210);
		const FJTSStellarSkillDef* const Jet = FJTSStellarProgression::FindSkillDefs(TEXT("JetTube"));
		TestTrue(TEXT("Fire spread is floor(x/2)"), Jet && FMath::IsNearlyEqual(FJTSStellarProgression::EvaluateSkill(Jet[4], 5.9), 2.0));

		// Server-authoritative allocation on a combined weapon.
		LockerState->RestoreShipLockerSlots({});
		LockerState->TryStoreStellarItem(TEXT("FireCore"));
		LockerState->TryStoreStellarItem(TEXT("JetTube"));
		TestFalse(TEXT("An uncombined locker attachment cannot reset its allocation"), LockerState->TryApplyStellarPoints(1,
			LockerState->GetShipLockerSlot(1).SlotToken, {}, Table));
		TestTrue(TEXT("Combine for allocation test"), LockerState->TryCombineStellarSlots(0,
			LockerState->GetShipLockerSlot(0).SlotToken, LockerState->GetShipLockerSlot(1).SlotToken, Table));
		const FGuid WeaponToken = LockerState->GetShipLockerSlot(0).SlotToken;
		TestFalse(TEXT("A level 1 core has no points to spend"), LockerState->TryApplyStellarPoints(0, WeaponToken, { 1, 0, 0, 0, 0, 0 }, Table));
		LockerState->RestoreStellarFirmwareUnits(1);
		TestTrue(TEXT("Banked firmware upgrades the core"), LockerState->TryUpgradeStellarCore(0, WeaponToken, Table));
		TestEqual(TEXT("Core reached level 2"), LockerState->GetShipLockerSlot(0).StellarCoreLevel, 2);
		TestFalse(TEXT("A skill cannot exceed ten"), LockerState->TryApplyStellarPoints(0, WeaponToken, { 11, 0, 0, 0, 0, 0 }, Table));
		TestFalse(TEXT("Total cannot exceed the budget"), LockerState->TryApplyStellarPoints(0, WeaponToken, { 1, 1, 0, 0, 0, 0 }, Table));
		TestFalse(TEXT("A stale token is rejected"), LockerState->TryApplyStellarPoints(0, FGuid::NewGuid(), { 1, 0, 0, 0, 0, 0 }, Table));
		TestTrue(TEXT("One point fits the level 2 budget"), LockerState->TryApplyStellarPoints(0, WeaponToken, { 1, 0, 0, 0, 0, 0 }, Table));
		TestTrue(TEXT("Points can be reset for free"), LockerState->TryApplyStellarPoints(0, WeaponToken, {}, Table));
	}

	LockerState->RestoreShipLockerSlots({});
	CarriedInventory->RestoreItems({}, 0);
	TestTrue(TEXT("Core occupies the first slot"), LockerState->TryStoreStellarItem(TEXT("FireCore")));
	TestTrue(TEXT("Wrong attachment occupies the next slot"), LockerState->TryStoreStellarItem(TEXT("HealingTube")));
	TestTrue(TEXT("Matching attachment occupies a later slot"), LockerState->TryStoreStellarItem(TEXT("JetTube")));
	const FJTSShipLockerSlot CoreBeforeMove = LockerState->GetShipLockerSlot(0);
	const FJTSShipLockerSlot WrongAttachment = LockerState->GetShipLockerSlot(1);
	const FJTSShipLockerSlot MatchingAttachment = LockerState->GetShipLockerSlot(2);
	TestFalse(TEXT("A nonadjacent matching attachment cannot combine"),
		LockerState->TryCombineStellarSlots(0, CoreBeforeMove.SlotToken, MatchingAttachment.SlotToken, Table));
	TestFalse(TEXT("An adjacent but wrong attachment cannot combine"),
		LockerState->TryCombineStellarSlots(0, CoreBeforeMove.SlotToken, WrongAttachment.SlotToken, Table));
	TestFalse(TEXT("A stale destination token cannot move an item"),
		LockerState->TryMoveShipLockerSlot(2, MatchingAttachment.SlotToken, 1, FGuid::NewGuid()));
	TestTrue(TEXT("Locker drag can swap accessories into order"),
		LockerState->TryMoveShipLockerSlot(2, MatchingAttachment.SlotToken, 1, WrongAttachment.SlotToken));
	const FJTSShipLockerSlot CoreForAssembly = LockerState->GetShipLockerSlot(0);
	const FJTSShipLockerSlot JetForAssembly = LockerState->GetShipLockerSlot(1);
	TestFalse(TEXT("Moved attachment invalidates its old drag token"),
		LockerState->TryCombineStellarSlots(0, CoreForAssembly.SlotToken, MatchingAttachment.SlotToken, Table));
	TestTrue(TEXT("Adjacent core followed by matching attachment assembles"),
		LockerState->TryCombineStellarSlots(0, CoreForAssembly.SlotToken, JetForAssembly.SlotToken, Table));
	TestEqual(TEXT("Assembled slot records its core"), LockerState->GetShipLockerSlot(0).StellarCoreId, FName(TEXT("FireCore")));
	TestEqual(TEXT("Assembled slot records its attachment"), LockerState->GetShipLockerSlot(0).StellarItemId, FName(TEXT("JetTube")));
	TestTrue(TEXT("Assembly consumes the second slot"), LockerState->GetShipLockerSlot(1).IsEmpty());
	TestFalse(TEXT("An assembled weapon cannot be assembled a second time"),
		LockerState->TryCombineStellarSlots(0, LockerState->GetShipLockerSlot(0).SlotToken,
			LockerState->GetShipLockerSlot(1).SlotToken, Table));
	TestFalse(TEXT("Assembled weapon cannot move to ordinary inventory"),
		LockerState->TryTakeShipLockerItem(0, LockerState->GetShipLockerSlot(0).SlotToken, CarriedInventory, Table));
	TestTrue(TEXT("Rejected assembled transfer keeps the ordinary inventory empty"), CarriedInventory->GetActiveItem().IsEmpty());
	TestEqual(TEXT("Rejected transfer keeps the assembled core"), LockerState->GetShipLockerSlot(0).StellarCoreId, FName(TEXT("FireCore")));
	TestEqual(TEXT("Rejected transfer keeps the assembled attachment"), LockerState->GetShipLockerSlot(0).StellarItemId, FName(TEXT("JetTube")));
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	FindFProperty<FObjectProperty>(LockerState->GetClass(), TEXT("PawnPrivate"))->SetObjectPropertyValue_InContainer(LockerState, Character);
	auto* Loadout = LockerState->GetStellarLoadout();
	Loadout->RestoreState({}, 100);
	const FJTSShipLockerSlot Assembled = LockerState->GetShipLockerSlot(0);
	Loadout->ServerExchangeLocker(Fixture.Ship, 0, Assembled.SlotToken, 0, FGuid());
	TestTrue(TEXT("A legacy combined weapon cannot be squeezed into the spare diamond"),
		Loadout->GetSlot(0).IsEmpty() && LockerState->GetShipLockerSlot(0).SlotToken == Assembled.SlotToken);
	Loadout->ServerExchangeLocker(Fixture.Ship, 0, Assembled.SlotToken, 1, FGuid());
	TestTrue(TEXT("Shop weapon moves into the character's vertical equipment pair"),
		LockerState->GetShipLockerSlot(0).IsEmpty() && Loadout->GetWeapons().Num() == 1);
	TestEqual(TEXT("Circle receives the exact original core"), Loadout->GetSlot(1).InstanceId, Assembled.StellarInstanceId);
	TestEqual(TEXT("Diamond receives the exact original attachment"), Loadout->GetSlot(2).InstanceId, Assembled.StellarAttachmentInstanceId);
	Loadout->ServerExchangeLocker(Fixture.Ship, 0, Assembled.SlotToken, 3, FGuid());
	TestTrue(TEXT("Repeated stale shop drag cannot duplicate either item"), Loadout->GetSlot(3).IsEmpty());
	Loadout->ServerExchangeLocker(Fixture.Ship, 0, FGuid(), 1, Loadout->GetSlot(1).InstanceId);
	TestTrue(TEXT("Stellar equipment can return to shop storage"),
		Loadout->GetSlot(1).IsEmpty() && LockerState->GetShipLockerSlot(0).StellarItemId == FName(TEXT("FireCore")));
	TestTrue(TEXT("Returning only the core deactivates its former pair"), Loadout->GetWeapons().IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSStellarDebugGrantRegression, "JTS.Spacecraft.StellarDebugGrant",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSStellarDebugGrantRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(Fixture.AddPlayer(Character, true));
	AJTSPlayerState* const State = Controller ? Controller->GetPlayerState<AJTSPlayerState>() : nullptr;
	const UJTSStellarLootTable* const Table = Fixture.Ship->GetStellarLootTable();
	if (!TestNotNull(TEXT("Debug grant has a player state"), State)
		|| !TestNotNull(TEXT("Debug grant reads the Blueprint-configured pool"), Table)) return false;
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	AJTSGameState* const GameState = Fixture.World->SpawnActor<AJTSGameState>();
	Fixture.World->SetGameState(GameState);
	GameState->SetActiveSpacecraft(Fixture.Ship);

	// Duplicate entries and non-weapon materials must not create extra debug grants.
	UJTSStellarLootTable* const DebugTable = DuplicateObject<UJTSStellarLootTable>(Table, Fixture.Ship);
	TSet<FName> ExpectedIds;
	for (const FJTSStellarLootEntry& Entry : Table->Entries)
	{
		if (!Entry.ItemId.IsNone() && Entry.FirmwareUnits == 0 && (Entry.bCore || !Entry.CompatibleCoreId.IsNone()))
			ExpectedIds.Add(Entry.ItemId);
	}
	if (!TestTrue(TEXT("Configured core and attachment set fits in an empty locker"),
		ExpectedIds.Num() > 0 && ExpectedIds.Num() < AJTSPlayerState::ShipLockerCapacity)) return false;
	DebugTable->Entries.Append(Table->Entries);
	FJTSStellarLootEntry Material;
	Material.ItemId = TEXT("DebugNonWeaponMaterial");
	DebugTable->Entries.Add(Material);
	FJTSStellarLootEntry InvalidFirmware;
	InvalidFirmware.ItemId = TEXT("DebugFirmwareWithCoreFlag");
	InvalidFirmware.bCore = true;
	InvalidFirmware.FirmwareUnits = 1;
	DebugTable->Entries.Add(InvalidFirmware);
	FindFProperty<FSoftObjectProperty>(Fixture.Ship->GetClass(), TEXT("StellarLootTable"))
		->SetObjectPropertyValue_InContainer(Fixture.Ship, DebugTable);

	Controller->ServerRequestDebugStellarItems(nullptr);
	TestFalse(TEXT("Invalid ship requests preserve the empty locker"),
		State->GetShipLockerSlots().ContainsByPredicate([](const FJTSShipLockerSlot& Slot) { return !Slot.IsEmpty(); }));
	GameState->SetActiveSpacecraft(nullptr);
	Controller->ServerRequestDebugStellarItems(Fixture.Ship);
	TestFalse(TEXT("RPC rejects a ship outside the active expedition"),
		State->GetShipLockerSlots().ContainsByPredicate([](const FJTSShipLockerSlot& Slot) { return !Slot.IsEmpty(); }));
	GameState->SetActiveSpacecraft(Fixture.Ship);

	// Preserve an existing ordinary item, its identity, and the shared resource wallet.
	TestTrue(TEXT("Existing ordinary item enters the shop locker"),
		State->TryStorePurchasedItem(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::ShortBlade)));
	const FJTSShipLockerSlot Existing = State->GetShipLockerSlot(0);
	const int32 RockBefore = Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock);
	Controller->ServerRequestDebugStellarItems(Fixture.Ship);
	TestTrue(TEXT("Debug request preserves the existing item token"), State->GetShipLockerSlot(0).SlotToken == Existing.SlotToken);
	TSet<FName> GrantedIds;
	TSet<FGuid> InstanceIds;
	int32 GrantedCount = 0;
	for (const FJTSShipLockerSlot& Slot : State->GetShipLockerSlots())
	{
		if (Slot.StellarItemId.IsNone()) continue;
		++GrantedCount;
		TestTrue(TEXT("Only configured cores and attachments are granted"), ExpectedIds.Contains(Slot.StellarItemId));
		TestFalse(TEXT("Debug items are available immediately without a reveal timer"), Slot.bPendingStellarReveal);
		TestTrue(TEXT("Each debug item has a valid identity and drag token"), Slot.StellarInstanceId.IsValid() && Slot.SlotToken.IsValid());
		GrantedIds.Add(Slot.StellarItemId);
		InstanceIds.Add(Slot.StellarInstanceId);
	}
	TestEqual(TEXT("One item of every eligible kind is granted"), GrantedCount, ExpectedIds.Num());
	TestEqual(TEXT("Duplicate pool rows grant each kind only once"), GrantedIds.Num(), ExpectedIds.Num());
	TestEqual(TEXT("Granted item instances have unique identities"), InstanceIds.Num(), GrantedCount);
	TestEqual(TEXT("Debug grants do not spend ship resources"), Fixture.Ship->GetResourceAmount(EJTSResourceType::Rock), RockBefore);
	TestTrue(TEXT("Debug grants do not equip items on the character"), State->GetStellarLoadout()->GetWeapons().IsEmpty());

	while (State->HasFreeShipLockerSlot()) State->TryStoreStellarItem(*ExpectedIds.CreateConstIterator());
	const int32 FreeIndex = 3;
	State->TryDeleteShipLockerSlot(FreeIndex, State->GetShipLockerSlot(FreeIndex).SlotToken);
	const FGuid PreservedNeighbor = State->GetShipLockerSlot(FreeIndex + 1).SlotToken;
	int32 AddedCount = -1;
	int32 RequestedCount = -1;
	TestTrue(TEXT("Limited capacity accepts the available part of a set"),
		Fixture.Ship->TryGrantDebugStellarItems(Character, AddedCount, RequestedCount));
	TestEqual(TEXT("Exactly one free slot is filled"), AddedCount, 1);
	TestEqual(TEXT("Partial grant reports the full eligible count"), RequestedCount, ExpectedIds.Num());
	TestFalse(TEXT("The hole is filled without overwriting occupied slots"), State->GetShipLockerSlot(FreeIndex).IsEmpty());
	TestTrue(TEXT("Neighbor token is preserved"), State->GetShipLockerSlot(FreeIndex + 1).SlotToken == PreservedNeighbor);
	TestTrue(TEXT("A full locker returns a valid result"), Fixture.Ship->TryGrantDebugStellarItems(Character, AddedCount, RequestedCount));
	TestEqual(TEXT("Full locker grants zero items"), AddedCount, 0);

	State->TryDeleteShipLockerSlot(FreeIndex, State->GetShipLockerSlot(FreeIndex).SlotToken);
	Character->SetActorLocation(Fixture.Ship->GetActorLocation() + FVector(100000.0, 0.0, 0.0));
	Controller->ServerRequestDebugStellarItems(Fixture.Ship);
	TestTrue(TEXT("Out-of-range requests cannot fill locker slots"), State->GetShipLockerSlot(FreeIndex).IsEmpty());
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	Fixture.Ship->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("Client-role ship cannot mutate the locker"), Fixture.Ship->TryGrantDebugStellarItems(Character, AddedCount, RequestedCount));
	Fixture.Ship->SetRole(ROLE_Authority);
	TestTrue(TEXT("Rejected mutations leave the available slot empty"), State->GetShipLockerSlot(FreeIndex).IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSStellarFirmwareDragRegression, "JTS.Spacecraft.StellarFirmwareDrag",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSStellarFirmwareDragRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSCharacter* Character = nullptr;
	AJTSPlayerController* const Controller = Cast<AJTSPlayerController>(Fixture.AddPlayer(Character, true));
	AJTSPlayerState* const State = Controller ? Controller->GetPlayerState<AJTSPlayerState>() : nullptr;
	const UJTSStellarLootTable* const Table = Fixture.Ship->GetStellarLootTable();
	if (!TestNotNull(TEXT("Drag has a player state"), State) || !TestNotNull(TEXT("Drag has a loot table"), Table)) return false;
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	if (!TestTrue(TEXT("Drag can use the ship terminal"), Fixture.Ship->CanUseShipTerminal(Character))) return false;
	const FJTSStellarLootEntry* const Firmware = Table->FindEntry(TEXT("UpgradeFirmware"));
	if (!TestTrue(TEXT("Firmware supplies upgrade units"), Firmware && Firmware->FirmwareUnits > 0)) return false;
	State->TryStoreStellarItem(TEXT("FireCore"));
	State->TryStoreStellarItem(TEXT("UpgradeFirmware"));
	State->TryStoreStellarItem(TEXT("UpgradeFirmware"));
	const FGuid CoreToken = State->GetShipLockerSlot(0).SlotToken;
	const FGuid EarlierFirmwareToken = State->GetShipLockerSlot(1).SlotToken;
	const FGuid DraggedFirmwareToken = State->GetShipLockerSlot(2).SlotToken;

	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 2, FGuid::NewGuid(), 0, CoreToken);
	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 2, DraggedFirmwareToken, 0, FGuid::NewGuid());
	TestEqual(TEXT("Stale drag tokens cannot upgrade"), State->GetShipLockerSlot(0).StellarCoreLevel, 1);
	TestTrue(TEXT("Failed drags preserve the firmware"), State->GetShipLockerSlot(2).SlotToken == DraggedFirmwareToken);

	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 2, DraggedFirmwareToken, 0, CoreToken);
	TestEqual(TEXT("Dropping firmware raises the core one level"), State->GetShipLockerSlot(0).StellarCoreLevel, 2);
	TestTrue(TEXT("Drop consumes the dragged firmware"), State->GetShipLockerSlot(2).IsEmpty());
	TestTrue(TEXT("Drop preserves earlier firmware slots"), State->GetShipLockerSlot(1).SlotToken == EarlierFirmwareToken);
	TestEqual(TEXT("Unused firmware units are banked"), State->GetStellarFirmwareUnits(),
		Firmware->FirmwareUnits - FJTSStellarProgression::GetUpgradeUnitCost(1));
	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 2, DraggedFirmwareToken, 0, CoreToken);
	TestEqual(TEXT("A repeated drop cannot upgrade twice"), State->GetShipLockerSlot(0).StellarCoreLevel, 2);

	FJTSShipLockerSlot Core = State->GetShipLockerSlot(0);
	const FJTSShipLockerSlot RemainingFirmware = State->GetShipLockerSlot(1);
	Core.StellarCoreLevel = FJTSStellarProgression::MaxCoreLevel;
	State->RestoreShipLockerSlots({ Core, RemainingFirmware });
	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 1, EarlierFirmwareToken, 0, CoreToken);
	TestTrue(TEXT("A max-level core does not consume firmware"), State->GetShipLockerSlot(1).SlotToken == EarlierFirmwareToken);
	Core.StellarCoreLevel = 51;
	State->RestoreShipLockerSlots({ Core, RemainingFirmware });
	State->RestoreStellarFirmwareUnits(0);
	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 1, EarlierFirmwareToken, 0, CoreToken);
	TestEqual(TEXT("Insufficient firmware leaves the core unchanged"), State->GetShipLockerSlot(0).StellarCoreLevel, 51);
	TestTrue(TEXT("Insufficient firmware leaves the item unchanged"), State->GetShipLockerSlot(1).SlotToken == EarlierFirmwareToken);

	Core.StellarCoreLevel = 1;
	Core.StellarItemId = TEXT("JetTube");
	Core.StellarCoreId = TEXT("FireCore");
	State->RestoreShipLockerSlots({ Core, RemainingFirmware });
	Character->SetActorLocation(Fixture.Ship->GetActorLocation() + FVector(1000000.0, 0.0, 0.0));
	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 1, EarlierFirmwareToken, 0, CoreToken);
	TestEqual(TEXT("An out-of-range player cannot upgrade"), State->GetShipLockerSlot(0).StellarCoreLevel, 1);
	Fixture.Ship->SetGroundedPlanet(Fixture.Planet);
	Character->SetActorLocation(Fixture.Ship->GetDockComponent()->GetTerminal()->GetScreenWorldLocation()
		+ Fixture.Ship->GetDockComponent()->GetTerminal()->ScreenAnchor->GetRightVector() * 120);
	Controller->ServerMoveShipLockerSlot(Fixture.Ship, 1, EarlierFirmwareToken, 0, CoreToken);
	TestEqual(TEXT("A combined weapon's core can receive a firmware drop"), State->GetShipLockerSlot(0).StellarCoreLevel, 2);
	TestEqual(TEXT("The combined attachment stays equipped"), State->GetShipLockerSlot(0).StellarItemId, FName(TEXT("JetTube")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSBoardingRegression, "JTS.Spacecraft.PossessionAndDisembark",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSBoardingRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	// Match the real planet contract: placement traces and movement floor sweeps use the
	// same mesh surface, rather than the engine sphere's different simple collision shell.
	UStaticMeshComponent* const Ground = Fixture.Planet->GetGameplaySurfaceActor()->FindComponentByClass<UStaticMeshComponent>();
	UStaticMesh* const GroundMesh = DuplicateObject<UStaticMesh>(Ground->GetStaticMesh(), Fixture.World);
	GroundMesh->GetBodySetup()->CollisionTraceFlag = CTF_UseComplexAsSimple;
	Ground->SetStaticMesh(GroundMesh);
	Ground->RecreatePhysicsState();
	if (!TestTrue(TEXT("Actual Blueprint parks on spherical terrain"), Fixture.Park(FVector(0.3, 0.4, 0.8660254)))) return false;
	TArray<APlayerController*> Controllers;
	TArray<AJTSCharacter*> Characters;
	for (int32 Index = 0; Index < 4; ++Index)
	{
		AJTSCharacter* Character = nullptr;
		Controllers.Add(Fixture.AddPlayer(Character, Index == 0));
		Characters.Add(Character);
		TestTrue(TEXT("Character movement accepts the configured 50 degree walkable slope"),
			Character->GetCharacterMovement()->GetWalkableFloorAngle() >= 49.99f
			&& Character->GetCharacterMovement()->GetWalkableFloorAngle() <= 50.01f);
		if (Index == 0)
		{
			const UEnhancedInputComponent* const CharacterInput = Cast<UEnhancedInputComponent>(Character->InputComponent);
			TestNotNull(TEXT("Local character starts with an enhanced input component"), CharacterInput);
			if (CharacterInput != nullptr)
			{
				TestTrue(TEXT("Local character input actions are bound"), CharacterInput->GetActionEventBindings().Num() > 0);
			}
		}
		TestTrue(TEXT("Four occupants board"), Fixture.Ship->TryBoardPlayer(Character));
	}
	const UInputComponent* const BoardedCharacterInput = Characters[0]->InputComponent;
	TestNull(TEXT("Boarding destroys the no-longer-possessed character input component"), BoardedCharacterInput);
	TestNotNull(TEXT("Possessed spacecraft owns the active input component"), Fixture.Ship->InputComponent.Get());
	TestTrue(TEXT("Engine clears driver character PlayerState after possession transfer"), Characters[0]->GetPlayerState() == nullptr);
	TestTrue(TEXT("Driver remains associated with a seat"), Fixture.Ship->CanDisembarkPlayer(Characters[0]));
	AJTSCharacter* Stranger = nullptr;
	APlayerController* StrangerController = Fixture.AddPlayer(Stranger);
	TestFalse(TEXT("Fifth player cannot board"), Fixture.Ship->TryBoardPlayer(Stranger));
	TestFalse(TEXT("Non-occupant cannot eject another player"), Fixture.Ship->TryDisembarkPlayerForController(StrangerController));
	AActor* Blocker = Fixture.World->SpawnActor<AActor>();
	UBoxComponent* BlockerBox = NewObject<UBoxComponent>(Blocker);
	Blocker->SetRootComponent(BlockerBox);
	BlockerBox->SetBoxExtent(FVector(4000));
	BlockerBox->SetCollisionProfileName(TEXT("BlockAll"));
	BlockerBox->RegisterComponent();
	Blocker->SetActorLocation(Fixture.Ship->GetActorLocation());
	AddExpectedError(TEXT("Disembark blocked"), EAutomationExpectedErrorFlags::Contains, 1);
	TestFalse(TEXT("Blocked exit fails without ejecting into geometry"), Fixture.Ship->TryDisembarkPlayerForController(Controllers[0]));
	TestTrue(TEXT("Blocked exit preserves driver possession and seat"), Controllers[0]->GetPawn() == Fixture.Ship && Characters[0]->IsBoarded());
	Blocker->Destroy();
	Fixture.Ship->FlightDisembarkStarted(FInputActionValue(true));
	TestTrue(TEXT("Held boarding key cannot immediately disembark"), Controllers[0]->GetPawn() == Fixture.Ship && Characters[0]->IsBoarded());
	Fixture.Ship->FlightDisembarkReleased(FInputActionValue(false));
	Fixture.Ship->FlightDisembarkStarted(FInputActionValue(true));
	TestTrue(TEXT("Disembark waits until the flight input callback has completed"), Controllers[0]->GetPawn() == Fixture.Ship);
	Fixture.World->Tick(LEVELTICK_All, 1.0f / 60.0f);
	TestTrue(TEXT("Landed driver R input restores original character possession"), Controllers[0]->GetPawn() == Characters[0]);
	const UEnhancedInputComponent* const RestoredCharacterInput = Cast<UEnhancedInputComponent>(Characters[0]->InputComponent);
	TestNotNull(TEXT("Disembark rebuilds the character enhanced input component"), RestoredCharacterInput);
	if (RestoredCharacterInput != nullptr)
	{
		TestTrue(TEXT("Disembarked character input actions are rebound"), RestoredCharacterInput->GetActionEventBindings().Num() > 0);
	}
	TestFalse(TEXT("Disembarked controller accepts movement input"), Controllers[0]->IsMoveInputIgnored());
	TestFalse(TEXT("Disembarked controller accepts look input"), Controllers[0]->IsLookInputIgnored());
	TestTrue(TEXT("Disembarked character is the camera view target"), Controllers[0]->GetViewTarget() == Characters[0]);
	TestFalse(TEXT("Driver is no longer attached/boarded"), Characters[0]->IsBoarded());
	TestTrue(TEXT("Driver capsule collision restored"), Characters[0]->GetCapsuleComponent()->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	TestTrue(TEXT("Driver snaps to the real surface in walking mode"), Characters[0]->GetCharacterMovement()->MovementMode == MOVE_Walking);
	TestTrue(TEXT("Exit capsule follows local radial up"), FVector::DotProduct(Characters[0]->GetActorUpVector(),
		Fixture.Planet->GetRadialUpVector(Characters[0]->GetActorLocation())) > 0.999);
	FJTSPlanetSurfaceFrame DriverExitSurfaceFrame;
	if (TestTrue(TEXT("Driver exit resolves a real terrain surface"), Fixture.Planet->GetSurfaceFrameAt(
		Characters[0]->GetActorLocation(), Characters[0]->GetActorForwardVector(), DriverExitSurfaceFrame)))
	{
		const UCapsuleComponent* const DriverCapsule = Characters[0]->GetCapsuleComponent();
		const float CapsuleRadius = DriverCapsule->GetScaledCapsuleRadius();
		const float CapsuleCylinderHalfHeight = FMath::Max(0.0f, DriverCapsule->GetScaledCapsuleHalfHeight() - CapsuleRadius);
		const float CapsuleSupport = CapsuleRadius + CapsuleCylinderHalfHeight * FMath::Abs(FVector::DotProduct(
			Characters[0]->GetActorUpVector(), DriverExitSurfaceFrame.Up));
		const float SurfaceClearance = FVector::DotProduct(
			Characters[0]->GetActorLocation() - DriverExitSurfaceFrame.Location,
			DriverExitSurfaceFrame.Up);
		TestTrue(TEXT("Driver exit capsule is above, rather than embedded in, the terrain"),
			SurfaceClearance >= CapsuleSupport + 1.0f);
	}
	TestTrue(TEXT("Driver can board again"), Fixture.Ship->TryBoardPlayer(Characters[0]));
	const UEnhancedInputComponent* const ReboardedShipInput = Cast<UEnhancedInputComponent>(Fixture.Ship->InputComponent);
	TestNotNull(TEXT("Reboarded spacecraft rebuilds enhanced input"), ReboardedShipInput);
	if (ReboardedShipInput != nullptr)
	{
		TestTrue(TEXT("Reboarded spacecraft flight actions are rebound"), ReboardedShipInput->GetActionEventBindings().Num() > 0);
	}
	auto* Durability = Fixture.Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
	if (!TestNotNull(TEXT("Ship has authoritative hull state"), Durability)) return false;
	Durability->ReconstructionCosts = {{EJTSResourceType::Rock, 1000000}};
	Durability->RestoreHull(0);
	Fixture.Ship->FlightDisembarkReleased(FInputActionValue(false));
	Fixture.Ship->FlightDisembarkStarted(FInputActionValue(true));
	{
		// This is the second deferred R request in one automation frame.
		TGuardValue<uint64> NextFrame(GFrameCounter, GFrameCounter + 1);
		Fixture.World->Tick(LEVELTICK_All, 1.0f / 60.0f);
	}
	TestTrue(TEXT("Landed R exits a disabled ship even without reconstruction materials"), Controllers[0]->GetPawn() == Characters[0] && !Characters[0]->IsBoarded());
	TestTrue(TEXT("Disembarking does not reconstruct or consume materials"), Durability->bDisabled && Durability->Hull == 0);
	const UEnhancedInputComponent* const RepeatedCharacterInput = Cast<UEnhancedInputComponent>(Characters[0]->InputComponent);
	TestNotNull(TEXT("Repeated disembark rebuilds character input"), RepeatedCharacterInput);
	if (RepeatedCharacterInput != nullptr)
	{
		TestTrue(TEXT("Repeated disembark rebinds character actions"), RepeatedCharacterInput->GetActionEventBindings().Num() > 0);
	}
	for (int32 Index = 1; Index < 4; ++Index)
	{
		TestTrue(TEXT("Passenger exits through owner controller"), Fixture.Ship->TryDisembarkPlayerForController(Controllers[Index]));
		TestTrue(TEXT("Passenger retains character possession"), Controllers[Index]->GetPawn() == Characters[Index]);
	}
	TestFalse(TEXT("All seats empty"), Fixture.Ship->HasBoardedPlayer());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSHullCameraRegression, "JTS.Spacecraft.HullClearanceAndCamera",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSHullCameraRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	UBoxComponent* Hull = Fixture.Ship->FindComponentByClass<UBoxComponent>();
	TestTrue(TEXT("Blueprint flight hull includes the 200cm visual half-height"), Hull->GetScaledBoxExtent().Z >= 199.9);
	const FVector TestUps[] = {FVector::UpVector, FVector::RightVector, -FVector::UpVector, FVector(0.3, 0.4, 0.8660254)};
	for (const FVector& Up : TestUps)
	{
		TestTrue(TEXT("Parks at pole/equator/underside/oblique surface"), Fixture.Park(Up));
		TestTrue(TEXT("Landed state agrees with ground state"), Fixture.Ship->IsLanded());
		TestTrue(TEXT("Hull is clear of spherical terrain"), Fixture.Ship->CanOccupyLandingTransform(Fixture.Ship->GetActorTransform()));
		TestTrue(TEXT("Landing support includes mesh bottom"), Fixture.Ship->GetLandingCollisionClearance() >= 201.9f);
	}

	TInlineComponentArray<UPrimitiveComponent*> PrimitiveComponents(Fixture.Ship);
	for (const UPrimitiveComponent* const PrimitiveComponent : PrimitiveComponents)
	{
		TestEqual(
			*FString::Printf(TEXT("Spacecraft primitive %s ignores character camera probes"), *GetNameSafe(PrimitiveComponent)),
			PrimitiveComponent->GetCollisionResponseToChannel(ECC_Camera),
			ECR_Ignore);
	}

	AJTSCharacter* CameraCharacter = nullptr;
	APlayerController* CameraController = Fixture.AddPlayer(CameraCharacter);
	const FVector ReferenceUp = Fixture.Planet->GetRadialUpVector(Fixture.Ship->GetActorLocation()).GetSafeNormal();
	const FVector EntryTangent = FVector::VectorPlaneProject(Fixture.Ship->GetActorForwardVector(), ReferenceUp).GetSafeNormal();
	const FVector EntryRight = FVector::CrossProduct(ReferenceUp, EntryTangent).GetSafeNormal();
	const FVector EntryForward = FQuat(EntryRight, FMath::DegreesToRadians(18.0f)).RotateVector(EntryTangent).GetSafeNormal();
	CameraController->SetControlRotation(EntryForward.Rotation());
	TestTrue(TEXT("Camera test driver boards"), Fixture.Ship->TryBoardPlayer(CameraCharacter));
	Fixture.Ship->ActivateFlightCameraThirdPerson();
	USpringArmComponent* Boom = Fixture.Ship->GetFlightCameraBoom();
	TestFalse(TEXT("Flight camera is independent from pawn control rotation"), Boom->bUsePawnControlRotation);
	TestTrue(TEXT("Flight camera keeps a world-space planet-relative orbit"), Boom->IsUsingAbsoluteRotation());
	TestFalse(TEXT("Flight camera never retracts into the spacecraft hull"), Boom->bDoCollisionTest);
	TestTrue(TEXT("Flight camera smooths orbit rotation"), Boom->bEnableCameraRotationLag);
	TestTrue(TEXT("Flight camera lag uses frame-rate-independent substepping"), Boom->bUseCameraLagSubstepping);
	TestTrue(TEXT("Flight camera retains a proper exterior arm length"), Boom->TargetArmLength >= Fixture.Ship->FlightCameraMinArmLength);
	const FVector FirstForward = Fixture.Ship->GetFlightCamera()->GetForwardVector();
	TestTrue(TEXT("Boarding inherits the player's existing sight line"), FVector::DotProduct(FirstForward, EntryForward) > 0.999f);

	const FQuat ShipRotationBeforeLook = Fixture.Ship->GetActorQuat();
	Fixture.Ship->FlightLookYaw(FInputActionValue(120.0f));
	Fixture.Ship->FlightLookPitch(FInputActionValue(-35.0f));
	for (int32 CameraStep = 0; CameraStep < 12; ++CameraStep)
	{
		Boom->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	const FVector SecondForward = Fixture.Ship->GetFlightCamera()->GetForwardVector();
	TestTrue(TEXT("Mouse input rotates the independent orbit camera"), !FirstForward.Equals(SecondForward, 0.001));
	TestTrue(TEXT("Mouse look never directly rotates the spacecraft"), Fixture.Ship->GetActorQuat().Equals(ShipRotationBeforeLook, 0.0001f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSThirdPersonFlightRegression, "JTS.Spacecraft.ThirdPersonFlightControls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSThirdPersonFlightRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Flight-control test parks on an oblique spherical surface"),
		Fixture.Park(FVector(0.3f, 0.4f, 0.8660254f))))
	{
		return false;
	}

	AJTSCharacter* DriverCharacter = nullptr;
	APlayerController* DriverController = Fixture.AddPlayer(DriverCharacter, true);
	const FVector InitialUp = Fixture.Planet->GetRadialUpVector(Fixture.Ship->GetActorLocation()).GetSafeNormal();
	const FVector InitialViewForward = FVector::VectorPlaneProject(FVector::ForwardVector, InitialUp).GetSafeNormal();
	DriverController->SetControlRotation(InitialViewForward.Rotation());
	TestTrue(TEXT("Flight-control test driver boards"), Fixture.Ship->TryBoardPlayer(DriverCharacter));
	TestTrue(TEXT("Surface takeoff enables authoritative flight movement"), Fixture.Ship->BeginSurfaceTakeoff());
	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	Fixture.Ship->AddActorWorldOffset(InitialUp * 2000.0f);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);

	const FJTSSpacecraftFlightStats BlueprintStats = Movement->GetBaseStats();
	TestTrue(TEXT("BP_Spacecraft keeps usable third-person flight defaults"),
		BlueprintStats.MaxMoveSpeed > 0.0f
		&& BlueprintStats.LiftSpeed >= 2400.0f
		&& BlueprintStats.Acceleration > 0.0f
		&& BlueprintStats.Deceleration > 0.0f
		&& BlueprintStats.FacingTurnRate > 0.0f
		&& BlueprintStats.FacingTurnAcceleration > 0.0f);
	FJTSSpacecraftFlightStats TestStats = Movement->GetEffectiveStats();
	TestStats.MaxMoveSpeed = 1000.0f;
	TestStats.LiftSpeed = 900.0f;
	TestStats.Acceleration = 100000.0f;
	TestStats.Deceleration = 100000.0f;
	// Keep the integrated turn below a half revolution over each input sample.
	TestStats.FacingTurnRate = 110.0f;
	TestStats.FacingTurnAcceleration = 1100.0f;
	Movement->SetEffectiveStats(TestStats);
	TestEqual(TEXT("Test flight stats apply the requested facing rate"),
		Movement->GetEffectiveStats().FacingTurnRate,
		TestStats.FacingTurnRate);
	TestTrue(TEXT("Planetary low flight uses the radial surface frame"),
		Movement->IsUsingPlanetSurfaceFlightFrame());
	Fixture.Ship->EnsureFlightInputMapping();
	const bool bHeadlightKeyMapped = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[&Fixture](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == Fixture.Ship->FlightHeadlightAction && Mapping.Key == EKeys::L;
		});
	TestTrue(TEXT("L remains mapped to headlights"), bHeadlightKeyMapped);
	const bool bDedicatedSpaceActionMapped = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[&Fixture](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == Fixture.Ship->FlightAscendAction && Mapping.Key == EKeys::SpaceBar;
		});
	TestTrue(TEXT("Space has a dedicated takeoff and landing-abort action"), bDedicatedSpaceActionMapped);
	const bool bBothControlKeysMapToDescent = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[&Fixture](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == Fixture.Ship->FlightVerticalAction
				&& Mapping.Key == EKeys::LeftControl;
		})
		&& Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
			[&Fixture](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action == Fixture.Ship->FlightVerticalAction
					&& Mapping.Key == EKeys::RightControl;
			});
	TestTrue(TEXT("Both Ctrl keys submit the shared radial descent / auto-land input"), bBothControlKeysMapToDescent);
	const bool bArrowKeysSteerTheHull = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[&Fixture](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == Fixture.Ship->FlightSteerYawAction && Mapping.Key == EKeys::Right;
		})
		&& Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
			[&Fixture](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action == Fixture.Ship->FlightSteerPitchAction && Mapping.Key == EKeys::Up;
			});
	TestTrue(TEXT("Arrow keys provide direct hull steering"), bArrowKeysSteerTheHull);

	const FQuat RotationBeforeMouseLook = Fixture.Ship->GetActorQuat();
	const float QuarterTurnMouseInput = 90.0f / FMath::Max(Fixture.Ship->FlightCameraLookSensitivity, KINDA_SMALL_NUMBER);
	Fixture.Ship->FlightLookYaw(FInputActionValue(QuarterTurnMouseInput));
	TestTrue(TEXT("Orbiting the camera does not steer the spacecraft"),
		Fixture.Ship->GetActorQuat().Equals(RotationBeforeMouseLook, 0.0001f));

	const bool bSixAxisKeysMapped = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[&Fixture](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == Fixture.Ship->FlightRightAction && Mapping.Key == EKeys::D;
		})
		&& Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
			[&Fixture](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action == Fixture.Ship->FlightRightAction && Mapping.Key == EKeys::A;
			})
		&& Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
			[&Fixture](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action == Fixture.Ship->FlightTurnAroundAction && Mapping.Key == EKeys::T;
			})
		&& Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
			[&Fixture](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Action == Fixture.Ship->FlightRollAction && Mapping.Key == EKeys::Q;
			})
		&& !Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
			[](const FEnhancedActionKeyMapping& Mapping)
			{
				return Mapping.Key == EKeys::LeftAlt || Mapping.Key == EKeys::RightAlt;
			});
	TestTrue(TEXT("Strafe, roll and turnaround stay mapped and the controller routes both Alt keys"), bSixAxisKeysMapped);
	const bool bLandedDisembarkKeyMapped = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[&Fixture](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Action == Fixture.Ship->FlightDisembarkAction && Mapping.Key == EKeys::R;
		});
	TestTrue(TEXT("R remains mapped to landed disembark"), bLandedDisembarkKeyMapped);
	const bool bRetiredFlightKeyMapped = Fixture.Ship->FlightInputMappingContext->GetMappings().ContainsByPredicate(
		[](const FEnhancedActionKeyMapping& Mapping)
		{
			return Mapping.Key == EKeys::V || Mapping.Key == EKeys::C
				|| Mapping.Key == EKeys::H;
		});
	TestFalse(TEXT("V, C and H no longer trigger spacecraft flight actions"), bRetiredFlightKeyMapped);
	Fixture.Ship->FlightDisembarkReleased(FInputActionValue(false));
	Fixture.Ship->FlightDisembarkStarted(FInputActionValue(true));
	TestFalse(TEXT("R cannot request disembark while flying"), Fixture.Ship->bDisembarkRequestPending);
	TestTrue(TEXT("R while flying leaves the driver aboard"), DriverController->GetPawn() == Fixture.Ship);
	FJTSSpacecraftInputState RetiredOptions = Fixture.Ship->LocalFlightInput;
	RetiredOptions.bFlightAssistEnabled = false;
	RetiredOptions.SpeedLimit = 0.25f;
	RetiredOptions.bBraking = true;
	Fixture.Ship->ApplyFlightInputOnServer(RetiredOptions);
	TestTrue(TEXT("Server keeps full speed and flight assist even for retired RPC options"),
		Movement->IsFlightAssistEnabled() && FMath::IsNearlyEqual(Movement->GetSpeedLimit(), 1.0f));
	const float OriginalCameraArmLength = Fixture.Ship->GetFlightCameraBoom()->TargetArmLength;
	Fixture.Ship->FlightCameraZoom(FInputActionValue(-1.0f));
	TestTrue(TEXT("Wheel alone still zooms the flight camera"),
		Fixture.Ship->GetFlightCameraBoom()->TargetArmLength > OriginalCameraArmLength);
	Fixture.Ship->FlightCameraZoom(FInputActionValue(1.0f));
	Fixture.Ship->FlightMoveRight(FInputActionValue(1.0f));
	TestEqual(TEXT("Lateral input reaches driver intent"), Fixture.Ship->LocalFlightInput.MoveRight, 1.0f);
	Fixture.Ship->FlightMoveRight(FInputActionValue(0.0f));
	Fixture.Ship->FlightMoveForward(FInputActionValue(-1.0f));
	TestEqual(TEXT("Reverse input remains signed"), Fixture.Ship->LocalFlightInput.MoveForward, -1.0f);
	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightRecenterCamera(FInputActionValue(true));
	Fixture.Ship->Tick(1.0f);
	Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
	Fixture.Ship->FlightLookYaw(FInputActionValue(25.0f / Fixture.Ship->FlightCameraLookSensitivity));
	Fixture.Ship->Tick(0.06f);
	TestTrue(TEXT("Mouse camera lead commands a bounded hull yaw"),
		Fixture.Ship->LocalFlightInput.Yaw > 0.1f && Fixture.Ship->LocalFlightInput.Yaw <= 1.0f);
	Fixture.Ship->FlightMoveRight(FInputActionValue(1.0f));
	DriverController->SetIgnoreLookInput(true);
	Fixture.Ship->Tick(0.06f);
	TestTrue(TEXT("Ignored look input preserves WASD thrust"),
		Fixture.Ship->LocalFlightInput.MoveForward > 0.99f
		&& Fixture.Ship->LocalFlightInput.MoveRight > 0.99f
		&& !Fixture.Ship->IsFlightFreeLooking());
	const FVector ThrustForward = Fixture.Ship->GetActorForwardVector();
	const FVector ThrustRight = Fixture.Ship->GetActorRightVector();
	const FVector ThrustStart = Fixture.Ship->GetActorLocation();
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const FVector ThrustDelta = Fixture.Ship->GetActorLocation() - ThrustStart;
	TestTrue(TEXT("WASD translates on the hull's own forward/right axes"),
		FVector::DotProduct(ThrustDelta, ThrustForward) > 5.0f
		&& FVector::DotProduct(ThrustDelta, ThrustRight) > 5.0f);
	DriverController->SetIgnoreLookInput(false);
	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightMoveRight(FInputActionValue(0.0f));
	Movement->StopMovementImmediately();
	Fixture.Ship->FlightRecenterCamera(FInputActionValue(true));
	Fixture.Ship->Tick(1.f);
	const FQuat ParkedHull = Fixture.Ship->GetActorQuat();
	Fixture.Ship->FlightLookYaw(FInputActionValue(18.f / Fixture.Ship->FlightCameraLookSensitivity));
	Fixture.Ship->FlightLookPitch(FInputActionValue(10.f / Fixture.Ship->FlightCameraLookSensitivity));
	Fixture.Ship->Tick(.06f);
	TestTrue(TEXT("At rest the pilot commands both axes without thrust"),
		!Fixture.Ship->IsFlightFreeLooking() && Fixture.Ship->LocalFlightInput.Yaw > .8f
		&& Fixture.Ship->LocalFlightInput.Pitch > .4f && Fixture.Ship->LocalFlightInput.MoveForward == 0.f);
	TestTrue(TEXT("Steering still waits for authority movement"), ParkedHull.Equals(Fixture.Ship->GetActorQuat(), .0001));
	Fixture.Ship->FlightRecenterCamera(FInputActionValue(true));
	Fixture.Ship->Tick(2.f);

	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightSteerYaw(FInputActionValue(0.0f));
	Fixture.Ship->FlightSteerPitch(FInputActionValue(0.0f));
	Fixture.Ship->FlightTurnAround(FInputActionValue(false));
	Movement->StopMovementImmediately();
	Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
	{
		const FVector ReferenceUp = Fixture.Ship->GetFlightReferenceUp();
		const FVector HullForward = FVector::VectorPlaneProject(
			Fixture.Ship->GetActorForwardVector(),
			ReferenceUp).GetSafeNormal();
		const FVector StartLocation = Fixture.Ship->GetActorLocation();
		Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
		const FVector Displacement = Fixture.Ship->GetActorLocation() - StartLocation;
		const FVector PlanarDisplacement = FVector::VectorPlaneProject(Displacement, ReferenceUp).GetSafeNormal();
		TestTrue(TEXT("W moves along the hull-forward tangent"),
			FVector::DotProduct(PlanarDisplacement, HullForward) > 0.995f);
		TestTrue(TEXT("Planar flight stays tangent to the current planet"),
			FMath::Abs(FVector::DotProduct(Displacement.GetSafeNormal(), ReferenceUp)) < 0.02f);
	}
	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));

	FJTSSpacecraftFlightStats FacingStats = Movement->GetEffectiveStats();
	FacingStats.MaxMoveSpeed = 0.0f;
	Movement->SetEffectiveStats(FacingStats);
	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightTurnAround(FInputActionValue(false));
	Fixture.Ship->FlightSteerYaw(FInputActionValue(1.0f));
	Movement->StopMovementImmediately();
	const FQuat YawStartRotation = Fixture.Ship->GetActorQuat();
	const FVector FacingUp = Fixture.Ship->GetFlightReferenceUp();
	const FVector YawStartLocation = Fixture.Ship->GetActorLocation();
	for (int32 TurnStep = 0; TurnStep < 8; ++TurnStep)
	{
		Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	}
	const FVector YawedForward = Fixture.Ship->GetActorForwardVector();
	const FVector StartForward = YawStartRotation.GetForwardVector();
	const float YawedRight = FVector::DotProduct(
		FVector::CrossProduct(FacingUp, StartForward).GetSafeNormal(),
		YawedForward);
	TestTrue(TEXT("Positive direct yaw turns the hull right"), YawedRight > 0.2f);
	TestTrue(TEXT("Key yaw keeps the spacecraft aligned to radial up"),
		FVector::DotProduct(Fixture.Ship->GetActorUpVector(), FacingUp) > 0.95f);
	TestTrue(TEXT("Yaw does not translate the hull"),
		FVector::DistSquared(Fixture.Ship->GetActorLocation(), YawStartLocation) < FMath::Square(5.0f));

	Fixture.Ship->FlightSteerYaw(FInputActionValue(-1.0f));
	const FQuat LeftStartRotation = Fixture.Ship->GetActorQuat();
	for (int32 TurnStep = 0; TurnStep < 8; ++TurnStep)
	{
		Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	}
	const float YawedLeft = FVector::DotProduct(
		FVector::CrossProduct(FacingUp, LeftStartRotation.GetForwardVector()).GetSafeNormal(),
		Fixture.Ship->GetActorForwardVector());
	TestTrue(TEXT("Negative direct yaw turns the hull left"), YawedLeft < -0.2f);
	Fixture.Ship->FlightSteerYaw(FInputActionValue(0.0f));

	FJTSSpacecraftFlightStats ReverseStats = Movement->GetEffectiveStats();
	ReverseStats.MaxMoveSpeed = 1000.0f;
	Movement->SetEffectiveStats(ReverseStats);
	Movement->StopMovementImmediately();
	const FVector TurnAroundDeckUp = Fixture.Ship->GetActorUpVector().GetSafeNormal();
	const FVector TurnAroundFacing = FVector::VectorPlaneProject(
		Fixture.Ship->GetActorForwardVector(),
		TurnAroundDeckUp).GetSafeNormal();
	const FVector TurnAroundStart = Fixture.Ship->GetActorLocation();
	Fixture.Ship->FlightTurnAround(FInputActionValue(true));
	for (int32 TurnStep = 0; TurnStep < 40; ++TurnStep)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Turnaround keeps the deck plane fixed while the nose swings"),
			FVector::DotProduct(Fixture.Ship->GetActorUpVector(), TurnAroundDeckUp) > 0.999f);
	}
	const FVector TurnedInDeck = FVector::VectorPlaneProject(
		Fixture.Ship->GetActorForwardVector(),
		TurnAroundDeckUp).GetSafeNormal();
	TestTrue(TEXT("Turnaround points the nose toward the old tail"),
		FVector::DotProduct(TurnedInDeck, -TurnAroundFacing) > 0.95f);
	TestTrue(TEXT("The turnaround leaves the ship's deck plane unchanged"),
		FVector::DotProduct(Fixture.Ship->GetActorUpVector(), TurnAroundDeckUp) > 0.999f);
	TestTrue(TEXT("The turnaround does not translate the hull"),
		FVector::DistSquared(Fixture.Ship->GetActorLocation(), TurnAroundStart) < FMath::Square(8.0f));
	const FQuat HeldTurnRotation = Fixture.Ship->GetActorQuat();
	for (int32 HoldStep = 0; HoldStep < 10; ++HoldStep)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("Holding turnaround after the swap does not keep spinning"),
		Fixture.Ship->GetActorQuat().AngularDistance(HeldTurnRotation) < 0.05f);
	Fixture.Ship->FlightTurnAround(FInputActionValue(false));

	// A level start hides a turnaround that flattens onto radial up. Pitch the hull first, then T
	// must yaw inside that tilted deck instead of rolling the belly over.
	Fixture.Ship->FlightSteerPitch(FInputActionValue(1.0f));
	for (int32 PitchStep = 0; PitchStep < 5; ++PitchStep)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	Fixture.Ship->FlightSteerPitch(FInputActionValue(0.0f));
	Movement->StopMovementImmediately();
	const FVector PitchedDeckUp = Fixture.Ship->GetActorUpVector().GetSafeNormal();
	const FVector PitchedForward = FVector::VectorPlaneProject(
		Fixture.Ship->GetActorForwardVector(),
		PitchedDeckUp).GetSafeNormal();
	TestTrue(TEXT("Pitch leaves the hull off the radial horizon before the turnaround"),
		FMath::Abs(FVector::DotProduct(Fixture.Ship->GetActorForwardVector(), FacingUp)) > 0.25f);
	Fixture.Ship->FlightTurnAround(FInputActionValue(true));
	for (int32 TurnStep = 0; TurnStep < 40; ++TurnStep)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("A pitched hull turns around inside its own deck plane"),
		FVector::DotProduct(
			FVector::VectorPlaneProject(Fixture.Ship->GetActorForwardVector(), PitchedDeckUp).GetSafeNormal(),
			-PitchedForward) > 0.95f
		&& FVector::DotProduct(Fixture.Ship->GetActorUpVector(), PitchedDeckUp) > 0.999f);
	Fixture.Ship->FlightTurnAround(FInputActionValue(false));

	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightSteerPitch(FInputActionValue(0.0f));
	Movement->StopMovementImmediately();
	const FVector CameraTestUp = Fixture.Ship->GetFlightReferenceUp();
	const FVector CameraTestForward = FVector::VectorPlaneProject(
		Fixture.Ship->GetActorForwardVector(), CameraTestUp).GetSafeNormal();
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromXZ(CameraTestForward, CameraTestUp).ToQuat());
	Fixture.Ship->FlightRecenterCamera(FInputActionValue(true));
	Fixture.Ship->Tick(1.0f);
	const float PitchUpMouseInput = 30.0f / FMath::Max(Fixture.Ship->FlightCameraLookSensitivity, KINDA_SMALL_NUMBER);
	const FQuat AttitudeBeforeCameraPitch = Fixture.Ship->GetActorQuat();
	Fixture.Ship->FlightLookPitch(FInputActionValue(PitchUpMouseInput));
	Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
	const FVector ClimbUp = Fixture.Ship->GetFlightReferenceUp();
	const FVector ClimbCameraForward = Fixture.Ship->GetFlightCameraForward(ClimbUp).GetSafeNormal();
	TestTrue(TEXT("Pitching the camera up can look back at the ship and sky"),
		FVector::DotProduct(ClimbCameraForward, ClimbUp) > 0.45f);
	const FVector ClimbStart = Fixture.Ship->GetActorLocation();
	const FVector HullBeforeClimb = Fixture.Ship->GetActorForwardVector();
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const FVector ClimbDirection = (Fixture.Ship->GetActorLocation() - ClimbStart).GetSafeNormal();
	TestTrue(TEXT("W follows the hull after the camera has looked up"),
		FVector::DotProduct(ClimbDirection, HullBeforeClimb) > 0.95f);
	TestTrue(TEXT("Looking up does not pitch the hull"),
		FVector::DotProduct(Fixture.Ship->GetActorForwardVector(), AttitudeBeforeCameraPitch.GetForwardVector()) > 0.995f);

	Movement->StopMovementImmediately();
	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightSteerPitch(FInputActionValue(-1.0f));
	const FVector DiveUp = Fixture.Ship->GetFlightReferenceUp();
	const FVector DiveStartForward = Fixture.Ship->GetActorForwardVector();
	for (int32 DiveStep = 0; DiveStep < 12; ++DiveStep)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
	}
	Fixture.Ship->FlightSteerPitch(FInputActionValue(0.0f));
	const float HullDiveComponent = FVector::DotProduct(Fixture.Ship->GetActorForwardVector(), DiveUp);
	AddInfo(FString::Printf(
		TEXT("Surface pitch authority: assist=%.4f hullVertical=%.4f"),
		Movement->GetSurfaceFlightAssistAlpha(),
		HullDiveComponent));
	TestTrue(TEXT("Near-terrain pitch follows the pilot instead of leveling the hull"),
		HullDiveComponent < -0.35f
		&& FVector::DotProduct(Fixture.Ship->GetActorForwardVector(), DiveStartForward) < 0.85f);
	const float PitchDownMouseInput = -60.0f / FMath::Max(Fixture.Ship->FlightCameraLookSensitivity, KINDA_SMALL_NUMBER);
	const FQuat AttitudeBeforeDiveCameraLook = Fixture.Ship->GetActorQuat();
	const FVector CameraBeforeDiveLook = Fixture.Ship->GetFlightCameraForward(DiveUp);
	Fixture.Ship->FlightLookPitch(FInputActionValue(PitchDownMouseInput));
	const FVector DiveCameraForward = Fixture.Ship->GetFlightCameraForward(DiveUp);
	TestTrue(TEXT("Camera pitch remains independent of the unrestricted hull attitude"),
		!DiveCameraForward.Equals(CameraBeforeDiveLook, 0.01f)
		&& Fixture.Ship->GetActorQuat().Equals(AttitudeBeforeDiveCameraLook, 0.0001f));

	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightSteerYaw(FInputActionValue(0.0f));
	Movement->StopMovementImmediately();
	Fixture.Ship->FlightMoveVertical(FInputActionValue(1.0f));
	const FVector LiftUp = Fixture.Ship->GetFlightReferenceUp();
	const FVector LiftStart = Fixture.Ship->GetActorLocation();
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const FVector LiftDisplacement = Fixture.Ship->GetActorLocation() - LiftStart;
	const FVector LiftDirection = LiftDisplacement.GetSafeNormal();
	TestTrue(TEXT("Space raises the spacecraft along radial up"), FVector::DotProduct(LiftDirection, LiftUp) > 0.995f);
	TestTrue(TEXT("Radial lift has useful immediate authority"), LiftDisplacement.Size() >= 85.0f);
	Fixture.Ship->FlightMoveVertical(FInputActionValue(-1.0f));
	TestEqual(TEXT("Ctrl submits radial descent input"), Fixture.Ship->LocalFlightInput.Lift, -1.0f);

	const float DescentStartClearance = Fixture.Ship->GetLandingCollisionClearance(InitialUp) + 500.0f;
	Fixture.Ship->SetActorLocation(
		Fixture.Planet->GetPlanetCenter() + InitialUp * (Fixture.Planet->GetApproximateRadius() + DescentStartClearance));
	Movement->StopMovementImmediately();
	Movement->SetVerticalInput(-1.0f);
	for (int32 DescentStep = 0; DescentStep < 240; ++DescentStep)
	{
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
    float ProtectedSurfaceAltitude=0;
    const FVector ProtectedUp=Fixture.Planet->GetRadialUpVector(Fixture.Ship->GetActorLocation());
    Fixture.Planet->GetAltitudeAboveSurface(Fixture.Ship->GetActorLocation(),ProtectedSurfaceAltitude);
    const float ProtectedHullClearance=Fixture.Ship->GetLandingCollisionClearance(ProtectedUp);
    AddInfo(FString::Printf(TEXT("Protected height %.2f hull %.2f"),ProtectedSurfaceAltitude,ProtectedHullClearance));
    TestTrue(TEXT("Invalid landing retains safe hull clearance at the envelope"),ProtectedSurfaceAltitude>=ProtectedHullClearance+40);

	Movement->SetVerticalInput(0.0f);
	Movement->StopMovementImmediately();
	const FVector DepartureUp = Movement->GetReferenceUp();
	FVector DepartureTangent = FVector::VectorPlaneProject(Fixture.Ship->GetActorForwardVector(), DepartureUp).GetSafeNormal();
	if (DepartureTangent.IsNearlyZero())
	{
		FVector DepartureRight;
		DepartureUp.FindBestAxisVectors(DepartureTangent, DepartureRight);
	}
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromXZ(
		(DepartureTangent + DepartureUp).GetSafeNormal(),
		DepartureUp).ToQuat());
	Movement->SetSteeringInput(FVector2D::ZeroVector);
	Movement->SetMoveInput(FVector2D(0.0f, 1.0f));
	const FVector DepartureStart = Fixture.Ship->GetActorLocation();
	// This deliberately forced pitch embeds the long hull. Allow bounded recovery to clear it
	// before measuring ordinary forward flight; the ship must never rotate farther into terrain.
	for (int32 DepartureStep = 0; DepartureStep < 180; ++DepartureStep)
	{
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	AddInfo(FString::Printf(TEXT("Surface climb: assist=%.3f vertical=%.3f displacement=%.1f speed=%.1f"),
		Movement->GetSurfaceFlightAssistAlpha(),
		FVector::DotProduct(Fixture.Ship->GetActorForwardVector(), DepartureUp),
		FVector::DotProduct(Fixture.Ship->GetActorLocation() - DepartureStart, DepartureUp),
		Movement->GetCurrentSpeed()));
    TestTrue(TEXT("Forward thrust follows the shell rather than forcing a nose-up climb"),
        Fixture.Ship->GetSurfaceEnvelopeComponent()->IsFollowing() && Movement->GetCurrentSpeed()>500);
    Movement->SetVerticalInput(1);
    const FVector LiftAwayStart=Fixture.Ship->GetActorLocation();
    const FVector LiftAwayUp=Fixture.Planet->GetRadialUpVector(LiftAwayStart);
    for(int32 I=0;I<30;++I) Movement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Space climbs out of the shell while forward thrust remains available"),
        FVector::DotProduct(Fixture.Ship->GetActorLocation()-LiftAwayStart,LiftAwayUp)>150);

	Fixture.Ship->FlightMoveVertical(FInputActionValue(0.0f));
	Movement->StopMovementImmediately();
	Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
	const FVector RecoveryStart = Fixture.Ship->GetActorLocation();
	Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Terrain protection leaves hull-forward flight available instead of wedging the craft"),
		FVector::DistSquared(Fixture.Ship->GetActorLocation(), RecoveryStart) > FMath::Square(10.0f));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSSixAxisFlightRegression, "JTS.Spacecraft.SixAxisInertialFlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSSixAxisFlightRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Six-axis flight begins from a parked real surface"), Fixture.Park(FVector::UpVector))
		|| !TestTrue(TEXT("Six-axis flight takes off"), Fixture.Ship->BeginSurfaceTakeoff())) return false;
	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	Fixture.Ship->SetFlightTargetPlanet(nullptr);
	Fixture.Ship->SetActorLocation(FVector(500000.0f, 500000.0f, 500000.0f));
	Fixture.Ship->SetActorRotation(FQuat::Identity);
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Deep space has no surface attitude assist"), Movement->IsUsingPlanetSurfaceFlightFrame());

	const FVector StrafeStart = Fixture.Ship->GetActorLocation();
	Movement->SetMoveInput(FVector2D(1.0f, 0.0f));
	Movement->TickComponent(0.2f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Positive lateral thrust moves toward ship right"),
		FVector::DotProduct(Fixture.Ship->GetActorLocation() - StrafeStart, FVector::RightVector) > 20.0f);
	Movement->StopMovementImmediately();
	const FVector ReverseStart = Fixture.Ship->GetActorLocation();
	Movement->SetMoveInput(FVector2D(0.0f, -1.0f));
	Movement->TickComponent(0.2f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Signed reverse thrust moves toward the tail"),
		FVector::DotProduct(Fixture.Ship->GetActorLocation() - ReverseStart, -FVector::ForwardVector) > 20.0f);
	Movement->SetMoveInput(FVector2D::ZeroVector);
	Movement->StopMovementImmediately();
	Movement->SetRollInput(1.0f);
	for (int32 Step = 0; Step < 12; ++Step) Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Deep-space roll banks the actual hull"),
		FVector::DotProduct(Fixture.Ship->GetActorUpVector(), FVector::UpVector) < 0.9f);
	Movement->SetRollInput(0.0f);
	Movement->SetSpeedLimit(0.25f);
	Movement->StopMovementImmediately();
	Movement->SetMoveInput(FVector2D(0.0f, 1.0f));
	Movement->TickComponent(1.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Precision speed limit caps the commanded forward velocity"),
		Movement->GetCurrentSpeed() <= Movement->GetEffectiveStats().MaxMoveSpeed * 0.25f + 1.0f);
	Movement->SetSpeedLimit(1.0f);
	Movement->SetFlightAssistEnabled(false);
	Movement->StopMovementImmediately();
	Movement->SetMoveInput(FVector2D(0.0f, 1.0f));
	for (int32 Step = 0; Step < 6; ++Step) Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	const FVector CoastingVelocity = Movement->Velocity;
	Movement->SetMoveInput(FVector2D::ZeroVector);
	Movement->SetSteeringInput(FVector2D(1.0f, 0.0f));
	for (int32 Step = 0; Step < 5; ++Step) Movement->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Inertial flight preserves velocity while changing attitude"),
		Movement->Velocity.Equals(CoastingVelocity, 1.0f)
		&& Fixture.Ship->GetActorForwardVector().Dot(CoastingVelocity.GetSafeNormal()) < 0.98f);
	Movement->SetBraking(true);
	Movement->TickComponent(0.2f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Brake arrests momentum even with flight assist disabled"),
		Movement->GetCurrentSpeed() < CoastingVelocity.Size());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSSurfaceAttitudeRegression, "JTS.Spacecraft.TerrainIndependentAttitude",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSSurfaceAttitudeRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Terrain-attitude test parks the ship"), Fixture.Park(FVector::UpVector))) return false;
	AJTSCharacter* Driver = nullptr;
	APlayerController* const DriverController = Fixture.AddPlayer(Driver, true);
	if (!TestTrue(TEXT("Terrain-attitude test boards a local pilot"), Fixture.Ship->TryBoardPlayer(Driver))
		|| !TestTrue(TEXT("Terrain-attitude test takes off"), Fixture.Ship->BeginSurfaceTakeoff())) return false;
	AStaticMeshActor* const Surface = Cast<AStaticMeshActor>(Fixture.Planet->GetGameplaySurfaceActor());
	if (!TestNotNull(TEXT("Terrain-attitude test has a real collision mesh"), Surface)) return false;
	Surface->GetStaticMeshComponent()->SetStaticMesh(
		LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Surface->SetActorScale3D(FVector(200.0f));
	const FVector RadialUp = FVector(0.4f, 0.3f, 0.866f).GetSafeNormal();
	FJTSPlanetSurfaceFrame TerrainFrame;
	if (!TestTrue(TEXT("Uneven mesh resolves a surface frame"),
		Fixture.Planet->GetSurfaceFrameAt(RadialUp * 20000.0f, FVector::ForwardVector, TerrainFrame))) return false;
	TestTrue(TEXT("Terrain normal differs from radial up"),
		FVector::DotProduct(TerrainFrame.Up, RadialUp) < 0.98f);
	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	const FQuat PilotAttitude = FRotator(25.0f, 15.0f, 30.0f).Quaternion();
	Fixture.Ship->SetActorRotation(PilotAttitude);
	Movement->ClearInput();
	Fixture.Ship->ActivateFlightCameraThirdPerson();
	Fixture.Ship->Tick(2.0f);
	const FVector PilotViewForward = DriverController->GetControlRotation().Vector();
	for (const float Height : {2200.0f, 2600.0f, 2900.0f, 3200.0f})
	{
		Fixture.Ship->SetActorLocation(TerrainFrame.Location + RadialUp * Height);
        auto* E=Fixture.Ship->GetSurfaceEnvelopeComponent();
        E->Reset(); E->Refresh(Fixture.Planet,Fixture.Ship->GetActorLocation(),FVector::ZeroVector,Height,1);
        if(E->GetFrame().bValid) Fixture.Ship->SetActorLocation(E->GetFrame().Location+RadialUp*(E->Settings.FollowingExitHeight+Height));
        E->Refresh(Fixture.Planet,Fixture.Ship->GetActorLocation(),FVector::ZeroVector,Height,1);
		Movement->StopMovementImmediately();
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		Fixture.Ship->Tick(1.0f / 60.0f);
		TestTrue(TEXT("Crossing the surface-flight band keeps pilot attitude unchanged"),
			Fixture.Ship->GetActorQuat().AngularDistance(PilotAttitude) < 0.001f);
		TestTrue(TEXT("Crossing the surface-flight band keeps the pilot view steady"),
			FVector::DotProduct(DriverController->GetControlRotation().Vector(), PilotViewForward) > 0.9999f);
	}
	const FVector OtherRadial = FVector(0.866f, 0.3f, 0.4f).GetSafeNormal();
	FJTSPlanetSurfaceFrame OtherFrame;
	if (!TestTrue(TEXT("Second terrain face resolves a surface frame"),
		Fixture.Planet->GetSurfaceFrameAt(OtherRadial * 20000.0f, FVector::ForwardVector, OtherFrame))) return false;
	TestTrue(TEXT("Test terrain faces have different normals"),
		FVector::DotProduct(TerrainFrame.Up, OtherFrame.Up) < 0.5f);
	Fixture.Ship->SetActorLocation(OtherFrame.Location + OtherRadial * 2200.0f);
    auto* E=Fixture.Ship->GetSurfaceEnvelopeComponent();
    E->Reset(); E->Refresh(Fixture.Planet,Fixture.Ship->GetActorLocation(),FVector::ZeroVector,2200,1);
    const auto OtherEnvelope=E->GetFrame();
    Fixture.Ship->SetActorLocation(OtherEnvelope.Location+OtherRadial*(E->Settings.FollowingExitHeight+2200));
    E->Refresh(Fixture.Planet,Fixture.Ship->GetActorLocation(),FVector::ZeroVector,2200,1);
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(1.0f / 60.0f);
	TestTrue(TEXT("A different terrain normal does not reorient the ship or camera"),
		Fixture.Ship->GetActorQuat().AngularDistance(PilotAttitude) < 0.001f
		&& FVector::DotProduct(DriverController->GetControlRotation().Vector(), PilotViewForward) > 0.9999f);
	const FVector DescentForward = FVector::VectorPlaneProject(FVector::UpVector, OtherRadial).GetSafeNormal();
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromXZ(DescentForward, OtherRadial).ToQuat());
	FBoolProperty* const SurfaceFrameSetting = FindFProperty<FBoolProperty>(
		Movement->GetClass(), TEXT("bUsePlanetSurfaceFlightFrame"));
	if (!TestNotNull(TEXT("Surface-frame option is configurable"), SurfaceFrameSetting)) return false;
	SurfaceFrameSetting->SetPropertyValue_InContainer(Movement, false);
	TestFalse(TEXT("Pilot can disable radial lift without disabling clearance"),
		Movement->IsUsingPlanetSurfaceFlightFrame());
    Fixture.Ship->SetActorLocation(OtherEnvelope.Location+OtherRadial*100);
    E->Refresh(Fixture.Planet,Fixture.Ship->GetActorLocation(),FVector::ZeroVector,2200,1);
	Movement->SetVerticalInput(-1.0f);
	for (int32 DescentStep = 0; DescentStep < 240; ++DescentStep)
	{
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	Movement->SetVerticalInput(0.0f);
	float ProtectedAltitude = 0.0f;
	const float HullClearance = Fixture.Ship->GetLandingCollisionClearance(OtherRadial);
	const bool bResolvedProtectedAltitude = Movement->GetResolvedSurfaceAltitude(Fixture.Planet, ProtectedAltitude);
	AddInfo(FString::Printf(TEXT("Uneven terrain descent: altitude=%.1f clearance=%.1f"),
		ProtectedAltitude, HullClearance));
	TestTrue(TEXT("Uneven terrain stops descent before the physical hull reaches the mesh"),
		bResolvedProtectedAltitude
		&& ProtectedAltitude >= HullClearance + 60.0f
		&& E->GetFrame().bValid
        && FVector::DotProduct(Fixture.Ship->GetActorLocation()-E->GetFrame().Location,E->GetFrame().RadialUp)>=-2);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNosePitchGuardRegression, "JTS.Spacecraft.SurfaceEnvelope.StableAttitude",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSNosePitchGuardRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld Fixture;
    if (!Fixture.Park(FVector::UpVector)) return false;
    AJTSCharacter* Driver = nullptr;
    Fixture.AddPlayer(Driver, true);
    if (!Fixture.Ship->TryBoardPlayer(Driver) || !Fixture.Ship->BeginSurfaceTakeoff()) return false;
    auto* Ship = Fixture.Ship;
    auto* Movement = Ship->GetFlightMovementComponent();
    auto* Envelope = Ship->GetSurfaceEnvelopeComponent();
    FJTSPlanetSurfaceFrame Ground;
    Fixture.Planet->GetSurfaceFrameAt(FVector(0,0,12000), FVector::ForwardVector, Ground);
    Ship->SetActorRotation(Ground.Transform.GetRotation());
    Ship->SetActorLocation(Ground.Location + Ground.Up * (Ship->GetLandingCollisionClearance(Ground.Up) + 220));
    Movement->TickComponent(1.0f/60, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Close flight engages the terrain envelope"), Envelope->IsFollowing());
    Ship->ActivateFlightCameraThirdPerson(); Ship->Tick(1);
    Ship->FlightLookPitch(FInputActionValue(-50.0f / Ship->FlightCameraLookSensitivity)); Ship->Tick(0.06f);
    TestEqual(TEXT("Camera pitch cannot compete with terrain pitch"), Ship->LocalFlightInput.Pitch, 0.0f);
    Movement->SetSteeringInput(FVector2D(0,-1));
    float Low = BIG_NUMBER, High = -BIG_NUMBER;
    for (int32 I=0; I<180; ++I)
    {
        Movement->TickComponent(1.0f/60, LEVELTICK_All, nullptr);
        if (I>90)
        {
            const float Pitch = FMath::RadiansToDegrees(FMath::Asin(FVector::DotProduct(Ship->GetActorForwardVector(), Ground.Up)));
            Low=FMath::Min(Low,Pitch); High=FMath::Max(High,Pitch);
        }
    }
    TestTrue(TEXT("Held pitch settles with no camera/terrain oscillation"), High-Low<0.5f && FMath::Abs(High)<3);
    AddInfo(FString::Printf(TEXT("Envelope pitch range %.3f..%.3f"),Low,High));
    // Dither around the entry threshold, well below the distinct release threshold.
    for (int32 I=0; I<20; ++I)
    {
        const auto Frame=Envelope->GetFrame();
        Ship->SetActorLocation(Frame.Location + Frame.RadialUp * (Envelope->Settings.FollowingEnterHeight + (I%2 ? 20 : -20)));
        Movement->TickComponent(0.02f, LEVELTICK_All, nullptr);
        TestTrue(TEXT("Entry-edge dither never toggles the active attitude source"),Envelope->IsFollowing());
    }
    const auto Crest=Envelope->GetFrame();
    Ship->SetActorLocation(Crest.Location+Crest.RadialUp*1000);
    Movement->TickComponent(0.05f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("A crest dropping away never restores held camera pitch"),Envelope->IsFollowing());
    Ship->SetActorLocation(Ground.Location + Ground.Up * 3000);
    Ship->SetActorRotation(Ground.Transform.GetRotation()); Movement->StopMovementImmediately();
    Movement->SetVerticalInput(1);
    Movement->SetSteeringInput(FVector2D(0,-1));
    for(int32 I=0;I<8;++I) Movement->TickComponent(0.05f,LEVELTICK_All,nullptr);
    TestFalse(TEXT("Climbing out of the shell restores free attitude"),Envelope->IsFollowing());
    TestTrue(TEXT("Free flight retains full downward pitch"),FVector::DotProduct(Ship->GetActorForwardVector(),Ground.Up)<-0.3);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSCraterTakeoffRegression,
	"JTS.Spacecraft.SurfaceEnvelope.CraterTakeoffClearance",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSCraterTakeoffRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	Cast<AStaticMeshActor>(Fixture.Planet->GetGameplaySurfaceActor())->GetStaticMeshComponent()
		->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	AActor* Terrain = Fixture.World->SpawnActor<AActor>();
	auto* Root = NewObject<USceneComponent>(Terrain);
	Terrain->AddInstanceComponent(Root); Terrain->SetRootComponent(Root); Root->RegisterComponent();
	const FVector Up = FVector(1, 2, 3).GetSafeNormal();
	const FQuat Rotation = FQuat::FindBetweenNormals(FVector::UpVector, Up);
	Terrain->SetActorRotation(Rotation);
	const auto AddBox = [&](FVector Location, FVector Extent)
	{
		auto* Box = NewObject<UBoxComponent>(Terrain);
		Terrain->AddInstanceComponent(Box); Box->SetupAttachment(Root);
		Box->SetBoxExtent(Extent); Box->SetRelativeLocation(Location);
		Box->SetCollisionProfileName(TEXT("BlockAll")); Box->RegisterComponent();
	};
	AddBox(FVector(0, 0, 9900), FVector(5000, 5000, 100));
	AddBox(FVector(2200, 0, 11250), FVector(200, 2400, 1250));
	AddBox(FVector(-2200, 0, 11250), FVector(200, 2400, 1250));
	AddBox(FVector(0, 2200, 11250), FVector(2400, 200, 1250));
	AddBox(FVector(0, -2200, 11250), FVector(2400, 200, 1250));
	FindFProperty<FObjectProperty>(Fixture.Planet->GetClass(), TEXT("GameplaySurfaceActor"))
		->SetObjectPropertyValue_InContainer(Fixture.Planet, Terrain);
	auto* Ship = Fixture.Ship;
	auto* Movement = Ship->GetFlightMovementComponent();
	Ship->SetActorRotation(Rotation);
	Ship->SetActorLocation(Up * (10000 + Ship->GetLandingCollisionClearance(Up) + 20));
	Ship->SetGroundedPlanet(Fixture.Planet);
	if (!TestTrue(TEXT("The crater floor fits the whole ship"), Ship->CanOccupyLandingTransform(Ship->GetActorTransform()))
		|| !TestTrue(TEXT("Crater takeoff starts"), Ship->BeginSurfaceTakeoff())) return false;
	const FVector Start = Ship->GetActorLocation();
	// An input lock here used to last until the entire surrounding crater rim was cleared.
	// Check all four directions from the same low departure pose in both drive modes.
	const FJTSSpacecraftFlightStats OriginalStats = Movement->GetEffectiveStats();
	for (const bool bInstant : {false, true})
	{
		for (const FVector2D Input : {FVector2D(0, 1), FVector2D(0, -1), FVector2D(-1, 0), FVector2D(1, 0)})
		{
			Ship->SetActorLocationAndRotation(Start, Rotation);
			Ship->SetGroundedPlanet(Fixture.Planet);
			Fixture.Manager->SetTravelState(EJTSSpaceTravelState::Surface);
			Fixture.Manager->SetSurfaceGameplayReady(true);
			if (!TestTrue(TEXT("Repeated low-altitude departure starts"), Ship->BeginSurfaceTakeoff())) return false;
			auto Stats = OriginalStats;
			Stats.bInstantVelocityResponse = bInstant;
			Movement->SetEffectiveStats(Stats);
			const FVector Direction = (Ship->GetActorForwardVector() * Input.Y + Ship->GetActorRightVector() * Input.X).GetSafeNormal();
			Movement->SetMoveInput(Input);
			Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
			TestTrue(TEXT("W/S/A/D moves in the requested direction on the first takeoff frame"),
				FVector::DotProduct(Ship->GetActorLocation() - Start, Direction) > 0.05);
			TestTrue(TEXT("Directional control starts below the crater rim"),
				FVector::DotProduct(Ship->GetActorLocation(), Up) < 12500);
			TestTrue(TEXT("Immediate takeoff control keeps the whole hull clear"),
				Ship->CanOccupyLandingTransform(Ship->GetActorTransform()));
			if (bInstant)
			{
				TestTrue(TEXT("Automatic lift respects instant anti-gravity response"),
					FVector::DotProduct(Movement->Velocity, Up) >= Stats.LiftSpeed * 0.95);
				Movement->SetMoveInput(FVector2D::ZeroVector);
				Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
				TestTrue(TEXT("Releasing W/S/A/D stops tangent thrust during automatic lift"),
					FVector::VectorPlaneProject(Movement->Velocity,
						Fixture.Planet->GetRadialUpVector(Ship->GetActorLocation())).Size() < 10);
			}
		}
	}
	Ship->SetActorLocationAndRotation(Start, Rotation);
	Ship->SetGroundedPlanet(Fixture.Planet);
	Fixture.Manager->SetTravelState(EJTSSpaceTravelState::Surface);
	Fixture.Manager->SetSurfaceGameplayReady(true);
	Ship->BeginSurfaceTakeoff();
	Movement->SetEffectiveStats(OriginalStats);
	Movement->SetVerticalInput(1);
	Movement->SetMoveInput(FVector2D(1, 1)); Movement->SetBoosting(true);
	Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
	// Releasing Space immediately must still finish the automatic departure lift.
	Movement->SetVerticalInput(0);
	bool bDeparted = false;
	float DepartureHeight = 0;
	for (int32 I = 0; I < 480; ++I)
	{
		const FTransform Before = Ship->GetActorTransform();
		Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
		const FVector Offset = Ship->GetActorLocation() - Start;
		if (!bDeparted && FVector::VectorPlaneProject(Offset, Up).Size() > 1)
		{
			bDeparted = true;
			DepartureHeight = FVector::DotProduct(Ship->GetActorLocation(), Up);
			TestTrue(TEXT("Horizontal thrust starts while the departure lift is still below the rim"),
				DepartureHeight < 12500);
		}
		if (!Ship->CanOccupyLandingTransform(Ship->GetActorTransform()))
		{
			AddError(FString::Printf(TEXT("The takeoff/crossing penetrated the crater collision at step %d; before=%s after=%s velocity=%s"),
				I, *Before.ToString(), *Ship->GetActorTransform().ToString(), *Movement->Velocity.ToCompactString())); return false;
		}
		if (bDeparted && FVector::VectorPlaneProject(Offset, Up).Size() > 3500) break;
	}
	AddInfo(FString::Printf(TEXT("Crater departure height %.1f; travel %.1f; final=%s velocity=%s"), DepartureHeight,
		FVector::VectorPlaneProject(Ship->GetActorLocation() - Start, Up).Size(),
		*Ship->GetActorLocation().ToCompactString(), *Movement->Velocity.ToCompactString()));
	TestTrue(TEXT("A short Space press followed by forward/strafe/boost crosses the crater rim"),
		bDeparted && FVector::VectorPlaneProject(Ship->GetActorLocation() - Start, Up).Size() > 3500);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMoonCraterTakeoffRegression,
	"JTS.Spacecraft.SurfaceEnvelope.MoonCraterTakeoffMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMoonCraterTakeoffRegression::RunTest(const FString& Parameters)
{
	UWorld* SourceMap = LoadObject<UWorld>(nullptr, TEXT("/Game/Space/Maps/L_SpaceWorld.L_SpaceWorld"));
	if (!TestNotNull(TEXT("The actual SpaceWorld map loads"), SourceMap)) return false;
	AJTSPlanetAnchor* SourceMoon = nullptr;
	FVector Basin = FVector::ZeroVector;
	for (AActor* Actor : SourceMap->PersistentLevel->Actors)
	{
		if (auto* Anchor = Cast<AJTSPlanetAnchor>(Actor); Anchor && Anchor->GetPlanetId() == TEXT("Moon")) SourceMoon = Anchor;
	}
	if (!TestNotNull(TEXT("Moon exists in the map"), SourceMoon)) return false;
	TSet<AJTSPlanetEcologyHabitat*> Entrances;
	for (AActor* Actor : SourceMap->PersistentLevel->Actors)
	{
		const auto* Encounter = Cast<AJTSNestBossEncounter>(Actor);
		if (!Encounter || Encounter->Planet != SourceMoon) continue;
		for (AJTSPlanetEcologyHabitat* Nest : Encounter->Nests)
		{
			if (IsValid(Nest) && Nest->bDestructibleEntrance) Entrances.Add(Nest);
		}
	}
	const int32 NestCount = Entrances.Num();
	if (!TestEqual(TEXT("Seven fixed crater entrances locate the basin"), NestCount, 7)) return false;
	for (const AJTSPlanetEcologyHabitat* Nest : Entrances)
	{
		const auto* Scatter = Nest->SurfaceScatter.Get();
		if (!TestNotNull(TEXT("Crater entrance has a surface layout"), Scatter)
			|| !TestNotNull(TEXT("Entrance uses a baked distribution"), Scatter->DistributionData.Get())) return false;
		const FName Key = Scatter->LayoutKey.IsNone() ? Nest->GetFName() : Scatter->LayoutKey;
		const auto* Layout = Scatter->DistributionData->FindScatter(Key);
		if (!TestNotNull(TEXT("Crater entrance has a baked pose"), Layout)) return false;
		Basin += Layout->OwnerPose.GetLocation();
	}
	Basin /= NestCount;
	AActor* SourceSurface = SourceMoon->GetGameplaySurfaceActor();
	auto* SourceMesh = SourceSurface ? SourceSurface->FindComponentByClass<UStaticMeshComponent>() : nullptr;
	if (!TestNotNull(TEXT("Moon has its real terrain mesh"), SourceMesh)) return false;
	FShipTestWorld Fixture;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	Fixture.Manager->UnregisterPlanet(Fixture.Planet);
	Fixture.Planet->Destroy();
	auto* Moon = Fixture.World->SpawnActor<AJTSPlanetAnchor>(AJTSPlanetAnchor::StaticClass(), SourceMoon->GetActorTransform(), Params);
	Moon->SetActorLocation(SourceMoon->GetPlanetCenter());
	auto* Terrain = Fixture.World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(), SourceMesh->GetComponentTransform(), Params);
	auto* Mesh = Terrain->GetStaticMeshComponent();
	Mesh->SetMobility(EComponentMobility::Movable); Mesh->SetStaticMesh(SourceMesh->GetStaticMesh());
	Mesh->SetCollisionProfileName(SourceMesh->GetCollisionProfileName());
	// A loaded editor-map actor may be hidden by world presentation. Copy its authored body
	// collision, not the transient owner-level collision override from another regression.
	Mesh->SetCollisionEnabled(SourceMesh->BodyInstance.GetCollisionEnabled(false));
	Mesh->SetCollisionObjectType(SourceMesh->GetCollisionObjectType());
	Mesh->SetCollisionResponseToChannel(ECC_Visibility, SourceMesh->GetCollisionResponseToChannel(ECC_Visibility));
	Mesh->UpdateBounds(); Mesh->RecreatePhysicsState();
	FindFProperty<FObjectProperty>(Moon->GetClass(), TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Moon, Terrain);
	FindFProperty<FFloatProperty>(Moon->GetClass(), TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Moon, SourceMoon->GetApproximateRadius());
	Fixture.Manager->RegisterPlanet(Moon); Fixture.Manager->SetCurrentPlanet(Moon);
	Fixture.Manager->SetSurfaceGameplayReady(true);
	Fixture.Ship->Destroy();
	UClass* ShipClass = LoadClass<AJTSSpacecraftActor>(nullptr, TEXT("/Game/Space/Ships/TwinforkR1/BP_Twinfork_R1.BP_Twinfork_R1_C"));
	Fixture.Ship = Fixture.World->SpawnActor<AJTSSpacecraftActor>(ShipClass, Basin, FRotator::ZeroRotator, Params);
	auto* Ship = Fixture.Ship; Ship->DispatchBeginPlay();
	FJTSPlanetSurfaceFrame Ground;
	AddInfo(FString::Printf(TEXT("Moon crater setup: nests=%d basin=%s centre=%s mesh=%s transform=%s"),
		NestCount, *Basin.ToCompactString(), *Moon->GetPlanetCenter().ToCompactString(),
		*GetNameSafe(Mesh->GetStaticMesh()), *Terrain->GetActorTransform().ToString()));
	AddInfo(FString::Printf(TEXT("Moon collision: source=%d clone=%d visibility=%d triangles=%d complex=%d bounds=%s"),
		int32(SourceMesh->GetCollisionEnabled()), int32(Mesh->GetCollisionEnabled()),
		int32(Mesh->GetCollisionResponseToChannel(ECC_Visibility)), Mesh->GetStaticMesh()->GetNumTriangles(0),
		Mesh->GetStaticMesh()->ContainsPhysicsTriMeshData(true), *Mesh->Bounds.GetBox().ToString()));
	if (!TestTrue(TEXT("The actual crater basin resolves"), Moon->GetSurfaceFrameAt(Basin, FVector::ForwardVector, Ground))) return false;
	Ship->SetActorRotation(Ground.Transform.GetRotation());
	Ship->SetActorLocation(Ground.Location + Ground.Up * (Ship->GetLandingCollisionClearance(Ground.Up) + 30));
	Ship->SetGroundedPlanet(Moon);
	if (!TestTrue(TEXT("Twinfork fits inside the actual crater"), Ship->CanOccupyLandingTransform(Ship->GetActorTransform()))
		|| !TestTrue(TEXT("Twinfork starts its crater departure"), Ship->BeginSurfaceTakeoff())) return false;
	auto* Movement = Ship->GetFlightMovementComponent();
	Movement->SetMoveInput(FVector2D(0, 1)); Movement->SetBoosting(true);
	const FVector Start = Ship->GetActorLocation();
	const FVector Up = Moon->GetRadialUpVector(Start);
	bool bMoved = false;
	for (int32 I = 0; I < 900; ++I)
	{
		Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
		if (!Ship->CanOccupyLandingTransform(Ship->GetActorTransform()))
		{
			AddError(TEXT("Twinfork penetrated the actual Moon terrain during departure")); return false;
		}
		bMoved |= FVector::VectorPlaneProject(Ship->GetActorLocation() - Start, Up).Size() > 100;
		if (FVector::VectorPlaneProject(Ship->GetActorLocation() - Start, Up).Size() > 6000) break;
	}
	AddInfo(FString::Printf(TEXT("Actual Moon crater: nests=%d departure=%s final=%s speed=%.1f"),
		NestCount, *Start.ToCompactString(), *Ship->GetActorLocation().ToCompactString(), Movement->GetCurrentSpeed()));
	TestTrue(TEXT("Immediate boosted forward intent leaves the real Moon crater without sticking"),
		bMoved && FVector::VectorPlaneProject(Ship->GetActorLocation() - Start, Up).Size() > 6000);
	// Reproduce an already embedded nose against this same complex Moon mesh, as in the report.
	Ship->SetActorLocationAndRotation(Start, Ground.Transform.GetRotation());
	Ship->GetSurfaceEnvelopeComponent()->Reset(); Movement->ClearInput(); Movement->StopMovementImmediately();
	const FVector Forward = Ship->GetActorForwardVector();
	int32 ContactStep = 0;
	for (; ContactStep < 800 && Ship->CanOccupyLandingTransform(Ship->GetActorTransform()); ++ContactStep)
		Ship->AddActorWorldOffset(Forward * 10);
	if (!TestTrue(TEXT("The basin path encounters a real Moon crater wall"), ContactStep < 800)) return false;
	Ship->AddActorWorldOffset(Forward * 35);
	const FVector Embedded = Ship->GetActorLocation();
	Movement->SetMoveInput(FVector2D(0, -1));
	for (int32 I = 0; I < 240; ++I) Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
	const float ReverseDistance = FVector::DotProduct(Embedded - Ship->GetActorLocation(), Forward);
	AddInfo(FString::Printf(TEXT("Actual Moon wall recovery: reverse=%.1f cm clear=%d"), ReverseDistance,
		Ship->CanOccupyLandingTransform(Ship->GetActorTransform())));
	TestTrue(TEXT("Reverse intent escapes a forced penetration of the real complex Moon terrain"),
		ReverseDistance > 100 && Ship->CanOccupyLandingTransform(Ship->GetActorTransform()));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSReversePenetrationRegression,
	"JTS.Spacecraft.SurfaceEnvelope.ReverseOutOfPenetration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSReversePenetrationRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	auto* Ship = Fixture.Ship;
	auto* Movement = Ship->GetFlightMovementComponent();
	Ship->SetActorLocation(FVector(0, 0, 22000)); Ship->SetActorRotation(FRotator::ZeroRotator);
	Movement->SetTargetPlanet(nullptr); Movement->StopMovementImmediately();
	auto* Wall = Fixture.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->AddInstanceComponent(Box); Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(100, 2000, 2000)); Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(Ship->GetActorLocation() + FVector(1500, 0, 0));
	// Find first actual complete-hull overlap, then force a 35 cm nose penetration.
	int32 Contact = 0;
	for (; Contact < 2000 && Ship->CanOccupyLandingTransform(Ship->GetActorTransform()); Contact += 10)
		Ship->AddActorWorldOffset(FVector(10, 0, 0));
	Ship->AddActorWorldOffset(FVector(35, 0, 0));
	const FVector Embedded = Ship->GetActorLocation();
	TestFalse(TEXT("The test starts with a genuinely embedded full hull"), Ship->CanOccupyLandingTransform(Ship->GetActorTransform()));
	TestFalse(TEXT("Recovery cannot go deeper into the wall"), Ship->CanRecoverFlightPenetration(FVector(5, 0, 0)));
	TestTrue(TEXT("Recovery accepts a bounded reverse step"), Ship->CanRecoverFlightPenetration(FVector(-5, 0, 0)));
	Movement->SetMoveInput(FVector2D(0, -1));
	for (int32 I = 0; I < 120; ++I) Movement->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Holding reverse backs the ship out and resumes ordinary swept flight"),
		Ship->GetActorLocation().X < Embedded.X - 100
		&& Ship->CanOccupyLandingTransform(Ship->GetActorTransform()));
	// Repeat with a second obstacle just behind the ship: reverse recovery must not ignore it.
	Ship->SetActorLocation(Embedded); Movement->StopMovementImmediately();
	auto* Behind = NewObject<UBoxComponent>(Wall);
	Wall->AddInstanceComponent(Behind); Behind->SetupAttachment(Box);
	Behind->SetBoxExtent(FVector(100, 2000, 2000)); Behind->SetCollisionProfileName(TEXT("BlockAll"));
	Behind->RegisterComponent(); Behind->SetWorldLocation(Embedded - FVector(1500, 0, 0));
	// Place the second collider at the full-hull boundary using the same occupancy check.
	while (Ship->CanRecoverFlightPenetration(FVector(-5, 0, 0))
		&& Behind->GetComponentLocation().X < Embedded.X)
		Behind->AddWorldOffset(FVector(10, 0, 0));
	TestFalse(TEXT("A second blocker stops reverse recovery"), Ship->CanRecoverFlightPenetration(FVector(-5, 0, 0)));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSPredictiveTerrainAvoidanceRegression,
	"JTS.Spacecraft.SurfaceEnvelope.PredictiveMountain",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSPredictiveTerrainAvoidanceRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Terrain-avoidance test parks on a real surface"), Fixture.Park(FVector::UpVector))) return false;
	AJTSCharacter* Driver = nullptr;
	APlayerController* const DriverController = Fixture.AddPlayer(Driver, true);
	if (!TestTrue(TEXT("Terrain-avoidance test boards the pilot"), Fixture.Ship->TryBoardPlayer(Driver))
		|| !TestTrue(TEXT("Terrain-avoidance test takes off"), Fixture.Ship->BeginSurfaceTakeoff())) return false;
	// This regression measures cruising over a ramp; crater departure is tested separately.
	for (int32 I = 0; I < 120; ++I)
		Fixture.Ship->GetFlightMovementComponent()->TickComponent(1.0f / 60, LEVELTICK_All, nullptr);
	AStaticMeshActor* const OldSurface = Cast<AStaticMeshActor>(Fixture.Planet->GetGameplaySurfaceActor());
	if (!TestNotNull(TEXT("Test has an original surface"), OldSurface)) return false;
	OldSurface->GetStaticMeshComponent()->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// A shallow valley floor transitions into a rising ramp. Both boxes are real collision surfaces
	// owned by the planet, so the probe and hull sweep see the same geometry.
	AActor* const Terrain = Fixture.World->SpawnActor<AActor>();
	USceneComponent* const TerrainRoot = NewObject<USceneComponent>(Terrain, TEXT("TerrainRoot"));
	Terrain->AddInstanceComponent(TerrainRoot);
	Terrain->SetRootComponent(TerrainRoot);
	TerrainRoot->RegisterComponent();
	const auto AddTerrainBox = [Terrain, TerrainRoot](const TCHAR* Name, const FVector& Extent,
		const FVector& Location, const FRotator& Rotation)
	{
		UBoxComponent* const Box = NewObject<UBoxComponent>(Terrain, FName(Name));
		Terrain->AddInstanceComponent(Box);
		Box->SetupAttachment(TerrainRoot);
		Box->SetBoxExtent(Extent);
		Box->SetRelativeLocation(Location);
		Box->SetRelativeRotation(Rotation);
		Box->SetCollisionProfileName(TEXT("BlockAll"));
		Box->RegisterComponent();
		return Box;
	};
	AddTerrainBox(TEXT("ValleyFloor"), FVector(1000.0f, 5000.0f, 100.0f),
		FVector(0.0f, 0.0f, 9900.0f), FRotator::ZeroRotator);
	AddTerrainBox(TEXT("RisingRamp"), FVector(1677.0f, 5000.0f, 50.0f),
		FVector(2500.0f, 0.0f, 10750.0f), FRotator(26.565f, 0.0f, 0.0f));
	FindFProperty<FObjectProperty>(Fixture.Planet->GetClass(), TEXT("GameplaySurfaceActor"))
		->SetObjectPropertyValue_InContainer(Fixture.Planet, Terrain);
	FJTSPlanetSurfaceHit ValleyHit;
	FJTSPlanetSurfaceHit RampHit;
	if (!TestTrue(TEXT("Valley floor resolves"),
		Fixture.Planet->TraceToSurface(FVector(-400.0f, 0.0f, 11800.0f), ValleyHit))
		|| !TestTrue(TEXT("Uphill surface resolves ahead"),
		Fixture.Planet->TraceToSurface(FVector(1600.0f, 0.0f, 11800.0f), RampHit))) return false;
	TestTrue(TEXT("The valley rises toward the ship's flight path"),
		RampHit.ImpactPoint.Z > ValleyHit.ImpactPoint.Z + 150.0f);

    auto* Ship=Fixture.Ship;
    auto* Movement=Ship->GetFlightMovementComponent();
    auto* Envelope=Ship->GetSurfaceEnvelopeComponent();
    Ship->SetActorLocation(FVector(-400,0,11000)); Ship->SetActorRotation(FRotator::ZeroRotator);
    Envelope->Refresh(Fixture.Planet,Ship->GetActorLocation(),FVector(1900,0,0),1000,0.1f);
    const auto StartFrame=Envelope->GetFrame();
    TestTrue(TEXT("Mountain shoulder lifts the shell before the ramp"),StartFrame.bValid && StartFrame.Location.Z > ValleyHit.ImpactPoint.Z+StartFrame.HullClearance+200);
    TestTrue(TEXT("Rounded shoulder does not demand a steep nose-up"),FMath::RadiansToDegrees(FMath::Acos(FVector::DotProduct(StartFrame.Normal,StartFrame.RadialUp)))<=15);
    Ship->SetActorLocation(StartFrame.Location + StartFrame.RadialUp*30);
    FJTSSpacecraftFlightStats Stats=Movement->GetEffectiveStats(); Stats.MaxMoveSpeed=1900; Movement->SetEffectiveStats(Stats);
    Movement->ClearInput(); Movement->Velocity=FVector(1900,0,0); Movement->SetMoveInput(FVector2D(0,1));
    Movement->SetSteeringInput(FVector2D(0,-1));
    float MinimumClearance=BIG_NUMBER, MaximumTurn=0;
    for(int32 I=0;I<120;++I)
    {
        const FQuat Before=Ship->GetActorQuat();
        Movement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
        MaximumTurn=FMath::Max(MaximumTurn,float(FMath::RadiansToDegrees(Before.AngularDistance(Ship->GetActorQuat()))));
        float Altitude;
        if(Fixture.Planet->GetAltitudeAboveSurface(Ship->GetActorLocation(),Altitude))
            MinimumClearance=FMath::Min(MinimumClearance,Altitude-Ship->GetLandingCollisionClearance(Fixture.Planet->GetRadialUpVector(Ship->GetActorLocation())));
    }
    AddInfo(FString::Printf(TEXT("Envelope ramp x=%.1f speed=%.1f minClearance=%.1f maxTurn=%.2f"),Ship->GetActorLocation().X,Movement->GetCurrentSpeed(),MinimumClearance,MaximumTurn));
    TestTrue(TEXT("Fast flight crosses the ramp without getting stuck"),Ship->GetActorLocation().X>2200 && Movement->GetCurrentSpeed()>1400);
    TestTrue(TEXT("Whole hull remains above the actual terrain"),MinimumClearance>=60);
    TestTrue(TEXT("No single-frame terrain pitch jerk"),MaximumTurn<2);
    TestFalse(TEXT("Mountain lift never counts as a landing attempt"),Movement->IsAssistedLanding());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSSpaceFlightFrameRegression, "JTS.Spacecraft.PlanetFrameHandoff",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSSpaceFlightFrameRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Planet-frame handoff test parks on the source planet"), Fixture.Park(FVector::RightVector)))
	{
		return false;
	}

	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	if (!TestTrue(TEXT("Planet-frame handoff has movement"), IsValid(Movement))
		|| !TestTrue(TEXT("Planet-frame handoff begins takeoff"), Fixture.Ship->BeginSurfaceTakeoff()))
	{
		return false;
	}

	const FVector SourceUp = Fixture.Planet->GetRadialUpVector(Fixture.Ship->GetActorLocation()).GetSafeNormal();
	const float SourceRadius = Fixture.Planet->GetApproximateRadius();
	const float SurfaceFrameAltitude = Fixture.Planet->GetTakeoffTransitionAltitude();
	const float SpaceFlightAltitude = PhysicalAltitudeAtNavigationKilometers(
		AJTSSpaceWorldManager::CruiseTransitionKilometers);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	const FVector RecoveryUp = FVector::UpVector;
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ RecoveryUp * (SourceRadius + SurfaceFrameAltitude * 0.5f));
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Surface recovery uses the temporary local radial frame"),
		FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), RecoveryUp) > 0.999f);
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (SourceRadius + SurfaceFrameAltitude + 100.0f));
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, FVector::UpVector).ToQuat());
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Leaving the shallow surface band releases the radial movement frame"),
		Movement->IsUsingPlanetSurfaceFlightFrame());
	TestEqual(TEXT("The 14 km handoff retains the takeoff state through the shallow flight band"),
		Fixture.Manager->GetCurrentTravelState(), EJTSSpaceTravelState::Takeoff);
	TestTrue(TEXT("Free-flight camera preserves the departure horizon without snapping to World-Z"),
		FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), SourceUp) > 0.999f);
	TestTrue(TEXT("Surface recovery does not overwrite the departure inertial horizon"),
		FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), SourceUp) > 0.999f);
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (SourceRadius + Fixture.Planet->GetSpaceFlightAltitude() + 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Passing the former 6 km dial handoff leaves the travel state steady"),
		Fixture.Manager->GetCurrentTravelState(), EJTSSpaceTravelState::Takeoff);
	TestEqual(TEXT("Passing the former handoff retains the planet flight target"),
		Fixture.Ship->GetFlightPlanet(), Fixture.Planet);

	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (SourceRadius + SpaceFlightAltitude + 100.0f));
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Takeoff transitions to the shared free-space travel state"),
		Fixture.Manager->GetCurrentTravelState(), EJTSSpaceTravelState::SpaceFlight);
	TestNull(TEXT("Free space clears the departed planet flight target"), Fixture.Ship->GetFlightPlanet());

	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (SourceRadius + SpaceFlightAltitude + 1000.0f));
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestNull(TEXT("Deep space clears the stale source planet world reference"), Fixture.Manager->GetCurrentPlanet());

	// A held pitch key turns the hull and then holds that attitude. The camera is not part of the
	// command, so looking around while thrusting cannot start a vertical rotation loop.
	FJTSSpacecraftFlightStats DeepSpaceStats = Movement->GetEffectiveStats();
	DeepSpaceStats.MaxMoveSpeed = 1000.0f;
	DeepSpaceStats.Acceleration = 100000.0f;
	DeepSpaceStats.Deceleration = 100000.0f;
	DeepSpaceStats.FacingTurnRate = 3600.0f;
	DeepSpaceStats.FacingTurnAcceleration = 36000.0f;
	Movement->SetEffectiveStats(DeepSpaceStats);
	Fixture.Ship->SetActorRotation(FQuat::Identity);
	Movement->StopMovementImmediately();
	Fixture.Ship->bFlightCameraFrameInitialized = false;
	const float PitchInput = 30.0f / FMath::Max(Fixture.Ship->FlightCameraLookSensitivity, KINDA_SMALL_NUMBER);
	Fixture.Ship->FlightLookPitch(FInputActionValue(PitchInput));
	Fixture.Ship->FlightSteerPitch(FInputActionValue(1.0f));
	Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
	for (int32 Step = 0; Step < 8; ++Step)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
		Fixture.Ship->Tick(0.05f);
	}
	TestTrue(TEXT("Deep-space pitch keys raise the nose while the camera stays independent"),
		FVector::DotProduct(Fixture.Ship->GetActorForwardVector(), FVector::UpVector) > 0.35f);
	Fixture.Ship->FlightSteerPitch(FInputActionValue(0.0f));
	const FQuat SettledForwardFlightRotation = Fixture.Ship->GetActorQuat();
	for (int32 Step = 0; Step < 30; ++Step)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
		Fixture.Ship->Tick(0.05f);
	}
	TestTrue(TEXT("Releasing the pitch key holds the hull and does not loop"),
		Fixture.Ship->GetActorQuat().AngularDistance(SettledForwardFlightRotation) < 0.001f);

	Movement->StopMovementImmediately();
	const FQuat ReverseStartRotation = Fixture.Ship->GetActorQuat();
	const FVector ReverseStartLocation = Fixture.Ship->GetActorLocation();
	const FVector DeckUp = ReverseStartRotation.GetUpVector().GetSafeNormal();
	const FVector DeckForward = FVector::VectorPlaneProject(
		ReverseStartRotation.GetForwardVector(),
		DeckUp).GetSafeNormal();
	Fixture.Ship->FlightLookPitch(FInputActionValue(-60.0f / FMath::Max(Fixture.Ship->FlightCameraLookSensitivity, KINDA_SMALL_NUMBER)));
	Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
	Fixture.Ship->FlightTurnAround(FInputActionValue(true));
	for (int32 TurnStep = 0; TurnStep < 20; ++TurnStep)
	{
		Movement->TickComponent(0.05f, LEVELTICK_All, nullptr);
		Fixture.Ship->Tick(0.05f);
		TestTrue(TEXT("Deep-space turnaround keeps the captured deck plane"),
			FVector::DotProduct(Fixture.Ship->GetActorUpVector(), DeckUp) > 0.999f);
	}
	const FVector TurnedDeckForward = FVector::VectorPlaneProject(
		Fixture.Ship->GetActorForwardVector(),
		DeckUp).GetSafeNormal();
	TestTrue(TEXT("Deep-space turnaround points the nose to the old tail inside the ship's plane"),
		FVector::DotProduct(TurnedDeckForward, -DeckForward) > 0.95f);
	TestTrue(TEXT("Deep-space turnaround does not roll the deck onto another up axis"),
		FVector::DotProduct(Fixture.Ship->GetActorUpVector(), DeckUp) > 0.999f);
	TestTrue(TEXT("Deep-space turnaround does not translate"),
		FVector::DistSquared(Fixture.Ship->GetActorLocation(), ReverseStartLocation) < FMath::Square(8.0f));
	Fixture.Ship->FlightTurnAround(FInputActionValue(false));
	Movement->StopMovementImmediately();

	AJTSPlanetAnchor* const DestinationPlanet = Fixture.AddFlightPlanet(TEXT("Destination"), FVector(100000.0f, 0.0f, 0.0f));
	const FVector DestinationUp = FVector::ForwardVector;
	constexpr float DestinationSurfaceRadius = 10000.0f;
	FindFProperty<FFloatProperty>(DestinationPlanet->GetClass(), TEXT("ApproximateRadius"))
		->SetPropertyValue_InContainer(DestinationPlanet, 13000.0f);
	Fixture.Ship->SetActorLocation(DestinationPlanet->GetPlanetCenter()
		+ DestinationUp * (DestinationSurfaceRadius + 7000.0f));
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromXZ(FVector::ForwardVector, FVector::UpVector).ToQuat());
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Entering another influence range changes the current planet"),
		Fixture.Manager->GetCurrentPlanet(), DestinationPlanet);
	TestEqual(TEXT("Entering another influence range binds that planet as the arrival target"),
		Fixture.Ship->GetFlightPlanet(), DestinationPlanet);
	TestFalse(TEXT("Arrival target remains free flight above its shallow surface band"),
		Movement->IsUsingPlanetSurfaceFlightFrame());
	TestTrue(TEXT("Arrival camera keeps the departure inertial frame at high altitude"),
		FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), SourceUp) > 0.999f
		&& FMath::Abs(FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), DestinationUp)) < 0.01f);
	float ResolvedDestinationAltitude = 0.0f;
	TestTrue(TEXT("Arrival altitude resolves from the real mesh despite a mismatched authored radius"),
		DestinationPlanet->GetAltitudeAboveSurface(Fixture.Ship->GetActorLocation(), ResolvedDestinationAltitude)
		&& FMath::IsNearlyEqual(ResolvedDestinationAltitude, 7000.0f, 5.0f));

	Fixture.Ship->SetActorLocation(DestinationPlanet->GetPlanetCenter()
		+ DestinationUp * (DestinationSurfaceRadius + SurfaceFrameAltitude - 300.0f));
	Movement->SetVerticalInput(-1.0f);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	Movement->SetVerticalInput(0.0f);
	TestEqual(TEXT("Descending into the destination begins approach"),
		Fixture.Manager->GetCurrentTravelState(), EJTSSpaceTravelState::Approach);
	TestTrue(TEXT("Destination surface assist enters continuously inside its transition band"),
		Movement->GetSurfaceFlightAssistAlpha() > 0.0f
		&& Movement->GetSurfaceFlightAssistAlpha() < 1.0f);
	TestTrue(TEXT("Arrival reference starts blending toward destination radial Up"),
		FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), DestinationUp) > 0.0f
		&& FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), DestinationUp) < 0.999f);

	Fixture.Ship->SetActorLocation(DestinationPlanet->GetPlanetCenter()
		+ DestinationUp * (DestinationSurfaceRadius + SurfaceFrameAltitude * 0.5f));
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Low destination flight reaches the full destination surface frame"),
		Movement->GetSurfaceFlightAssistAlpha() > 0.999f
		&& FVector::DotProduct(Fixture.Ship->GetFlightReferenceUp(), DestinationUp) > 0.999f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSInterplanetaryCruiseRegression, "JTS.Spacecraft.InterplanetaryCruise",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSInterplanetaryCruiseRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Free-flight test parks on the source planet"), Fixture.Park(FVector::RightVector)))
	{
		return false;
	}

	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	if (!TestTrue(TEXT("Free-flight test has movement"), IsValid(Movement))
		|| !TestTrue(TEXT("Free-flight test begins takeoff"), Fixture.Ship->BeginSurfaceTakeoff()))
	{
		return false;
	}
	// The map's gravity range remains 200 m; all presentation handoffs use the
	// shared heights printed by the near-surface navigation dial.
	FindFProperty<FFloatProperty>(Fixture.Planet->GetClass(), TEXT("GravityInfluenceRange"))
		->SetPropertyValue_InContainer(Fixture.Planet, 20000.0f);
	const float ContentAltitude = PhysicalAltitudeAtNavigationKilometers(
		AJTSSpaceWorldManager::SurfaceContentTransitionKilometers);
	const float ReleaseAltitude = PhysicalAltitudeAtNavigationKilometers(
		AJTSSpaceWorldManager::CruiseTransitionKilometers);

	AJTSPlanetAnchor* const Mars = Fixture.AddFlightPlanet(TEXT("Mars"), FVector(180000.0f, 0.0f, 0.0f));
	AJTSPlanetAnchor* const Deimos = Fixture.AddFlightPlanet(TEXT("Deimos"), FVector(210000.0f, 0.0f, 0.0f));
	AStaticMeshActor* const MarsSurface = Cast<AStaticMeshActor>(Mars->GetGameplaySurfaceActor());
	if (!TestTrue(TEXT("Free-flight test places a Mars surface"), IsValid(MarsSurface)))
	{
		return false;
	}

	FindFProperty<FFloatProperty>(Fixture.Planet->GetClass(), TEXT("HeliocentricDistanceKilometers"))
		->SetPropertyValue_InContainer(Fixture.Planet, 149600000.0f);
	FindFProperty<FFloatProperty>(Mars->GetClass(), TEXT("HeliocentricDistanceKilometers"))
		->SetPropertyValue_InContainer(Mars, 227940000.0f);
	FindFProperty<FFloatProperty>(Deimos->GetClass(), TEXT("HeliocentricDistanceKilometers"))
		->SetPropertyValue_InContainer(Deimos, 227963400.0f);
	FindFProperty<FNameProperty>(Deimos->GetClass(), TEXT("ParentPlanetId"))
		->SetPropertyValue_InContainer(Deimos, FName(TEXT("Mars")));
	UJTSSpacecraftPresentationComponent* const Presentation =
		Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>();
	if (!TestNotNull(TEXT("The ship has a cruise presentation component"), Presentation))
	{
		return false;
	}
	UStaticMeshComponent* Field = nullptr;
	TInlineComponentArray<UStaticMeshComponent*> ShipMeshes(Fixture.Ship);
	for (UStaticMeshComponent* const Mesh : ShipMeshes)
	{
		if (IsValid(Mesh) && Mesh->GetName() == TEXT("AntigravityField"))
		{
			Field = Mesh;
			break;
		}
	}
	if (!TestNotNull(TEXT("The ship Blueprint provides the antigravity field mesh and material"), Field))
	{
		return false;
	}
	UMaterialInstanceDynamic* const FieldMaterial = Cast<UMaterialInstanceDynamic>(Field->GetMaterial(0));
	if (!TestNotNull(TEXT("The field has a dynamic formation material"), FieldMaterial))
	{
		return false;
	}
	const FVector SourceUp = Fixture.Planet->GetRadialUpVector(Fixture.Ship->GetActorLocation()).GetSafeNormal();
	FActorSpawnParameters MarkerSpawnParameters;
	MarkerSpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AJTSPlanetLandingSite* const DepartureMarker = Fixture.World->SpawnActor<AJTSPlanetLandingSite>(
		AJTSPlanetLandingSite::StaticClass(),
		Fixture.Planet->GetPlanetCenter() + SourceUp * Fixture.Planet->GetApproximateRadius(),
		FRotator::ZeroRotator,
		MarkerSpawnParameters);
	FindFProperty<FObjectProperty>(DepartureMarker->GetClass(), TEXT("PlanetAnchor"))
		->SetObjectPropertyValue_InContainer(DepartureMarker, Fixture.Planet);
	DepartureMarker->DispatchBeginPlay();
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + 19900.0f));
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestNull(TEXT("199 m is above the restored 14 km navigation handoff"), Fixture.Manager->GetCurrentPlanet());
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + 20100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestNull(TEXT("Beyond the old gravity edge the ship is already in free flight"), Fixture.Manager->GetCurrentPlanet());
	TestTrue(TEXT("The near-surface navigation retains the departed Moon"),
		Fixture.Manager->GetNavigationReferencePlanet(Fixture.Ship) == Fixture.Planet);
	TestTrue(TEXT("The 14 km handoff starts the star chart before the old gravity edge"),
		Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	TestTrue(TEXT("Above 14 km the Moon shrinks but remains visible"),
		Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().X < 200.0f
		&& !Fixture.Planet->IsHidden());
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ContentAltitude - 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Surface interaction remains visible below 13 km"), DepartureMarker->IsHidden());
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ContentAltitude + 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("13 km hides surface interaction before the planet shrinks"),
		DepartureMarker->IsHidden() && !DepartureMarker->GetActorEnableCollision()
		&& Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().Equals(FVector(200.0), 0.1f));
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ContentAltitude - 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Returning through 13 km restores interaction"),
		!DepartureMarker->IsHidden() && DepartureMarker->GetActorEnableCollision());
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ReleaseAltitude - 100.0f));
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Just below 14 km still uses exhaust and the surface dial"),
		Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	const float ExpectedSurfaceDialCentimeters = 1200000.0f
		* FMath::Loge(1.0f + (ReleaseAltitude - 100.0f) / 8000.0f);
	TestTrue(TEXT("The near-surface dial preserves its kilometre-scale logarithmic climb"),
		FMath::IsNearlyEqual(Fixture.Manager->GetNavigationSurfaceRangeCentimeters(
			Fixture.Ship, Fixture.Planet), ExpectedSurfaceDialCentimeters, 1000.0f));
	Movement->Velocity = SourceUp * 1000.0f;
	TestTrue(TEXT("The top navigation speed follows the scaled near-surface climb"),
		Fixture.Manager->GetNavigationSpeedCentimetersPerSecond(Fixture.Ship) > 10000.0f);
	Movement->StopMovementImmediately();
	Presentation->TickComponent(0.3f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(1.0f);
	const float NearFlightFOV = Fixture.Ship->GetFlightCamera()->FieldOfView;
	const FVector FieldScaleBeforeHandoff = Field->GetRelativeScale3D();
	const FVector CameraSocketBeforeHandoff = Fixture.Ship->GetFlightCameraBoom()->SocketOffset;
	UMaterialInstanceDynamic* const Medium = Fixture.Ship->CruiseMediumDistortionInstance;
	if (!TestNotNull(TEXT("The ship Blueprint equips the camera medium-refraction material"), Medium))
	{
		return false;
	}
	// A pilot may be rolled relative to the planet when crossing the shell. The handoff itself
	// must keep that exact view frame instead of rebuilding it from the new flight reference Up.
	Fixture.Ship->FlightCameraAimRotation = (FQuat(Fixture.Ship->GetActorForwardVector(), HALF_PI)
		* Fixture.Ship->GetActorQuat()).GetNormalized();
	Fixture.Ship->LastFlightCameraHullRotation = Fixture.Ship->GetActorQuat();
	Fixture.Ship->bFlightCameraFrameInitialized = true;
	Fixture.Ship->bFlightCameraRecentering = false;
	Fixture.Ship->UpdateFlightCameraFrame(0.0f);
	const FQuat HullBeforeRelease = Fixture.Ship->GetActorQuat();
	const FQuat CameraBeforeRelease = Fixture.Ship->FlightCameraAimRotation;
	TestFalse(TEXT("The antigravity envelope stays hidden in near-surface flight"), Field->IsVisible());
	constexpr double AstronomicalUnitCentimeters = 1.495978707e13;
	const FVector ReleaseLocation = Fixture.Planet->GetPlanetCenter()
		+ FVector::ForwardVector * (Fixture.Planet->GetApproximateRadius() + ReleaseAltitude + 100.0f);
	Fixture.Ship->SetActorLocation(ReleaseLocation);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("14 km starts mesh shrink, free travel, star chart and antigravity together"),
		Fixture.Manager->IsCruisePresentationActive(Fixture.Ship)
		&& Fixture.Manager->GetCurrentTravelState() == EJTSSpaceTravelState::SpaceFlight
		&& Fixture.Manager->GetCurrentPlanet() == nullptr
		&& Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().GetAbsMax() < 200.0f);
	Presentation->TickComponent(0.16f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(0.16f);
	const FQuat ExpectedReleaseCamera = (Fixture.Ship->GetActorQuat()
		* HullBeforeRelease.Inverse() * CameraBeforeRelease).GetNormalized();
	TestTrue(TEXT("14 km drive engagement preserves camera attitude through the planet handoff"),
		Fixture.Ship->bFlightCameraFrameInitialized
		&& Fixture.Ship->FlightCameraAimRotation.AngularDistance(ExpectedReleaseCamera)
			< FMath::DegreesToRadians(0.5f)
		&& Fixture.Ship->GetFlightCameraBoom()->GetComponentQuat().AngularDistance(ExpectedReleaseCamera)
			< FMath::DegreesToRadians(0.5f));
	TestTrue(TEXT("The antigravity envelope wraps the ship at the release shell"), Field->IsVisible());
	TestTrue(TEXT("Drive engagement keeps only a small axial push while the medium refracts"),
		Fixture.Ship->GetFlightCamera()->FieldOfView > NearFlightFOV + 0.75f
		&& Fixture.Ship->GetFlightCamera()->FieldOfView < NearFlightFOV + 2.25f
		&& FMath::IsNearlyEqual(Fixture.Ship->GetFlightCameraBoom()->SocketOffset.X,
			CameraSocketBeforeHandoff.X - Fixture.Ship->CruiseEngageCameraPushback, 1.0f)
		&& FMath::IsNearlyEqual(Fixture.Ship->GetFlightCameraBoom()->SocketOffset.Y, CameraSocketBeforeHandoff.Y)
		&& FMath::IsNearlyEqual(Fixture.Ship->GetFlightCameraBoom()->SocketOffset.Z, CameraSocketBeforeHandoff.Z)
		&& Field->GetRelativeScale3D().Equals(FieldScaleBeforeHandoff, 0.001f));
	AddInfo(FString::Printf(TEXT("Departure medium: configured=%.4f runtime=%.4f material=%.4f radius=%.4f fringe=%.3f"),
		Fixture.Ship->CruiseMediumWarpStrength, Fixture.Ship->CurrentMediumWarpStrength,
		Medium->K2_GetScalarParameterValue(TEXT("WarpStrength")),
		Medium->K2_GetScalarParameterValue(TEXT("WaveRadius")),
		Fixture.Ship->GetFlightCamera()->PostProcessSettings.SceneFringeIntensity));
	TestTrue(TEXT("Leaving the planet sends a refractive wave from the view centre outward"),
		Medium->K2_GetScalarParameterValue(TEXT("WarpStrength")) > 0.005f
		&& Medium->K2_GetScalarParameterValue(TEXT("WaveRadius")) < 0.4f
		&& Fixture.Ship->GetFlightCamera()->PostProcessSettings.SceneFringeIntensity
			> Fixture.Ship->BaseFlightCameraFringeIntensity + 0.2f);
	const FQuat CameraBeforeReplication = Fixture.Ship->FlightCameraAimRotation;
	Fixture.Ship->OnRep_FlightState();
	TestTrue(TEXT("A replicated flight-target update cannot reinitialize the driver's camera"),
		Fixture.Ship->bFlightCameraFrameInitialized
		&& Fixture.Ship->FlightCameraAimRotation.AngularDistance(CameraBeforeReplication)
			< FMath::DegreesToRadians(0.1f));
	TestTrue(TEXT("The bubble forms through its material instead of geometry growth"),
		FieldMaterial->K2_GetScalarParameterValue(TEXT("FieldFormation")) > 0.0f
		&& FieldMaterial->K2_GetScalarParameterValue(TEXT("FieldFormation")) < 1.0f);
	Presentation->TickComponent(0.3f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(0.55f);
	TestTrue(TEXT("The acceleration cue settles to a fully formed steady field"),
		FMath::IsNearlyEqual(FieldMaterial->K2_GetScalarParameterValue(TEXT("FieldFormation")), 1.0f, 0.001f)
		&& FMath::IsNearlyEqual(Fixture.Ship->GetFlightCamera()->FieldOfView, NearFlightFOV, 0.1f)
		&& Fixture.Ship->GetFlightCameraBoom()->SocketOffset.Equals(CameraSocketBeforeHandoff, 0.1f)
		&& FMath::IsNearlyZero(Medium->K2_GetScalarParameterValue(TEXT("WarpStrength")), 0.0001f)
		&& Fixture.Ship->GetFlightCamera()->PostProcessSettings.bOverride_SceneFringeIntensity
			== Fixture.Ship->bBaseFlightCameraFringeOverride);
	const FQuat HullBeforeApproach = Fixture.Ship->GetActorQuat();
	const FQuat CameraBeforeApproach = Fixture.Ship->FlightCameraAimRotation;
	Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ReleaseAltitude - 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	Presentation->TickComponent(0.16f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(0.16f);
	const FQuat ExpectedApproachCamera = (Fixture.Ship->GetActorQuat()
		* HullBeforeApproach.Inverse() * CameraBeforeApproach).GetNormalized();
	TestTrue(TEXT("14 km planet approach preserves camera attitude without a roll"),
		Fixture.Ship->bFlightCameraFrameInitialized
		&& Fixture.Ship->FlightCameraAimRotation.AngularDistance(ExpectedApproachCamera)
			< FMath::DegreesToRadians(0.5f)
		&& Fixture.Ship->GetFlightCameraBoom()->GetComponentQuat().AngularDistance(ExpectedApproachCamera)
			< FMath::DegreesToRadians(0.5f));
	TestTrue(TEXT("Planet approach keeps only a small axial brake while the field withdraws"),
		Fixture.Ship->GetFlightCamera()->FieldOfView < NearFlightFOV - 0.75f
		&& Fixture.Ship->GetFlightCamera()->FieldOfView > NearFlightFOV - 2.25f
		&& FMath::IsNearlyEqual(Fixture.Ship->GetFlightCameraBoom()->SocketOffset.X,
			CameraSocketBeforeHandoff.X + Fixture.Ship->CruiseBrakeCameraLurch, 1.0f)
		&& FieldMaterial->K2_GetScalarParameterValue(TEXT("FieldFormation")) < 1.0f
		&& Field->GetRelativeScale3D().Equals(FieldScaleBeforeHandoff, 0.001f));
	AddInfo(FString::Printf(TEXT("Approach medium: runtime=%.4f material=%.4f radius=%.4f"),
		Fixture.Ship->CurrentMediumWarpStrength,
		Medium->K2_GetScalarParameterValue(TEXT("WarpStrength")),
		Medium->K2_GetScalarParameterValue(TEXT("WaveRadius"))));
	TestTrue(TEXT("Entering the planet pulls the refractive boundary inward"),
		Medium->K2_GetScalarParameterValue(TEXT("WarpStrength")) < -0.005f
		&& Medium->K2_GetScalarParameterValue(TEXT("WaveRadius")) > 0.4f);
	const float BrakeFOV = Fixture.Ship->GetFlightCamera()->FieldOfView;
	const float BrakeCameraOffset = Fixture.Ship->GetFlightCameraBoom()->SocketOffset.X;
	const float BrakeWarpStrength = Medium->K2_GetScalarParameterValue(TEXT("WarpStrength"));
	Fixture.Ship->SetActorLocation(ReleaseLocation);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	Presentation->TickComponent(0.016f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(0.016f);
	TestTrue(TEXT("Rapid 14 km reversal withdraws the lens cue without a snap"),
		FMath::Abs(Fixture.Ship->GetFlightCamera()->FieldOfView - BrakeFOV) < 1.5f
		&& FMath::Abs(Fixture.Ship->GetFlightCameraBoom()->SocketOffset.X - BrakeCameraOffset) < 25.0f
		&& FMath::Abs(Medium->K2_GetScalarParameterValue(TEXT("WarpStrength")) - BrakeWarpStrength) < 0.002f);
	Presentation->TickComponent(0.3f, LEVELTICK_All, nullptr);
	Fixture.Ship->Tick(0.55f);
	for (const FVector Heading : { FVector::ForwardVector, -FVector::ForwardVector, FVector::RightVector })
	{
		Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromX(Heading).ToQuat());
		Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
			+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ReleaseAltitude - 100.0f));
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		TestFalse(TEXT("All headings return to near flight below 14 km"),
			Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
		Fixture.Ship->SetActorLocation(Fixture.Planet->GetPlanetCenter()
			+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ReleaseAltitude + 100.0f));
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("All headings enter cruise above 14 km"),
			Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	}
	Fixture.Ship->SetActorLocation(ReleaseLocation);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	Fixture.Planet->GetGameplaySurfaceActor()->SetActorScale3D(FVector(200.0f));
	Fixture.Ship->SetRole(ROLE_SimulatedProxy);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("A client updates the visible planet shrink before switching navigation"),
		Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().GetAbsMax() < 200.0f
		&& Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	Fixture.Ship->SetRole(ROLE_Authority);
	Movement->Velocity = FVector::ForwardVector * 5000.0f;
	TestTrue(TEXT("Antigravity flight reports cruise speed immediately after mesh shrink"),
		Fixture.Manager->GetNavigationSpeedCentimetersPerSecond(Fixture.Ship) > 100000000.0f);
	Movement->Velocity = FVector::RightVector * 5000.0f;
	TestTrue(TEXT("Turning across the route does not reduce cruise speed to m/s"),
		Fixture.Manager->GetNavigationSpeedCentimetersPerSecond(Fixture.Ship) > 100000000.0f);
	Movement->StopMovementImmediately();
	TestTrue(TEXT("Cruise range at the shrink boundary is below one hundredth AU"),
		Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet)
			< 0.01 * AstronomicalUnitCentimeters);
	TestEqual(TEXT("Local astronomical journeys display useful kilometres"),
		UJTSCruiseNavigationWidget::FormatAstronomicalRange(120000.0f * 100000.0f),
		FString(TEXT("120000 km")));
	TestEqual(TEXT("The top speed changes units at one kilometre per second"),
		UJTSCruiseNavigationWidget::FormatNavigationSpeed(100000.0f), FString(TEXT("1.0 km/s")));
	const float InnerBeforeCrossover = UJTSCruiseNavigationWidget::CruiseRangeRadialFraction(
		static_cast<float>(0.42 * AstronomicalUnitCentimeters));
	const float OuterBeforeCrossover = UJTSCruiseNavigationWidget::CruiseRangeRadialFraction(
		static_cast<float>(0.43 * AstronomicalUnitCentimeters));
	TestTrue(TEXT("Nearly equal AU ranges stay nearly adjacent when their order changes"),
		InnerBeforeCrossover < OuterBeforeCrossover
		&& OuterBeforeCrossover - InnerBeforeCrossover < 0.01f);
	TestTrue(TEXT("The foreign planet retains its configured half-AU route"),
		Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Mars)
			> 0.5 * AstronomicalUnitCentimeters);
	const float ReleaseRange = Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet);
	Fixture.Ship->SetActorLocation(ReleaseLocation + FVector::RightVector * 10000.0f);
	TestTrue(TEXT("Leaving the Moon in any direction increases its cruise range"),
		Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet) > ReleaseRange);
	const FVector CorridorLocation = FMath::Lerp(ReleaseLocation, Mars->GetPlanetCenter(), 0.25f);
	Fixture.Ship->SetActorLocation(CorridorLocation);
	const float MoonRangeBeforeReferenceChange = Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet);
	const float MarsRangeBeforeReferenceChange = Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Mars);
	const float DeimosRangeBeforeReferenceChange = Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Deimos);
	Fixture.Ship->SetFlightTargetPlanet(Mars);
	TestTrue(TEXT("Every cruise contact keeps its AU range when the flight reference changes"),
		FMath::IsNearlyEqual(Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet),
			MoonRangeBeforeReferenceChange, MoonRangeBeforeReferenceChange * 0.0001f)
		&& FMath::IsNearlyEqual(Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Mars),
			MarsRangeBeforeReferenceChange, MarsRangeBeforeReferenceChange * 0.0001f)
		&& FMath::IsNearlyEqual(Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Deimos),
			DeimosRangeBeforeReferenceChange, DeimosRangeBeforeReferenceChange * 0.0001f));
	Fixture.Ship->SetFlightTargetPlanet(nullptr);
	TestTrue(TEXT("Travel into the compressed cruise corridor grows the AU reading"),
		Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet) > ReleaseRange);
	Movement->Velocity = (Mars->GetPlanetCenter() - Fixture.Planet->GetPlanetCenter()).GetSafeNormal() * 4200.0f;
	const float CruiseNavigationSpeed = Fixture.Manager->GetNavigationSpeedCentimetersPerSecond(Fixture.Ship);
	TestTrue(TEXT("The top navigation speed reflects the compressed AU route in cruise"),
		CruiseNavigationSpeed > 4200000.0f);
	const FVector CruiseVelocity = Movement->Velocity;
	Fixture.Ship->SetActorLocation(CorridorLocation + CruiseVelocity * 0.05f);
	const float RangeAhead = Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet);
	Fixture.Ship->SetActorLocation(CorridorLocation - CruiseVelocity * 0.05f);
	const float RangeBehind = Fixture.Manager->GetCruiseRangeCentimeters(Fixture.Ship, Fixture.Planet);
	Fixture.Ship->SetActorLocation(CorridorLocation);
	TestTrue(TEXT("The top speed agrees with the route distance change per second"),
		FMath::IsNearlyEqual(CruiseNavigationSpeed, (RangeAhead - RangeBehind) / 0.1f,
			CruiseNavigationSpeed * 0.1f));
	Movement->StopMovementImmediately();
	FRepMovement ReplicatedShipMovement = Fixture.Ship->GetReplicatedMovement();
	ReplicatedShipMovement.LinearVelocity = FVector(3000.0f, 4000.0f, 0.0f);
	Fixture.Ship->SetReplicatedMovement(ReplicatedShipMovement);
	Fixture.Ship->SetRole(ROLE_SimulatedProxy);
	TestTrue(TEXT("A client reads ship speed from replicated movement"),
		FMath::IsNearlyEqual(Fixture.Ship->GetCurrentSpeed(), 5000.0f, 1.0f));
	Fixture.Ship->SetRole(ROLE_Authority);

	const FVector OutsideLocation = Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetVisualRadius() + Fixture.Planet->GetGravityInfluenceRange() + 20000.0f);
	Fixture.Ship->SetActorLocation(OutsideLocation);
	const FVector TowardMars = (Mars->GetPlanetCenter() - Fixture.Ship->GetActorLocation()).GetSafeNormal();
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromX(TowardMars).ToQuat());
	Movement->StopMovementImmediately();
	Movement->SetMoveInput(FVector2D(0.0f, 1.0f));
	Movement->SetSteeringInput(FVector2D::ZeroVector);
	Movement->TickComponent(1.0f, LEVELTICK_All, nullptr);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);

	TestNull(TEXT("Leaving every influence range keeps deep space unbound"), Fixture.Manager->GetCurrentPlanet());
	const FVector Traveled = Fixture.Ship->GetActorLocation() - OutsideLocation;
	TestTrue(TEXT("Forward flight translates toward the aimed planet"),
		FVector::DotProduct(Traveled.GetSafeNormal(), TowardMars) > 0.95f
		&& Traveled.SizeSquared() > FMath::Square(500.0f));
	TestTrue(TEXT("A real interplanetary route is millions of kilometres"),
		Fixture.Manager->GetRouteKilometers(Fixture.Planet, Mars) > 1000000.0f);
	TestTrue(TEXT("A parent and child stay a local transfer"),
		Fixture.Manager->SharesLocalSky(Mars, Deimos));
	const float ApparentAtDeparture = Fixture.Manager->GetApparentRangeCentimeters(Fixture.Ship, Mars);
	TestTrue(TEXT("Just after departure the destination still reads as interplanetary"),
		ApparentAtDeparture > 1000000.0f * 100000.0f);
	TestFalse(TEXT("The departure body stays visible beside the ship"), Fixture.Planet->IsHidden());
	float ShrinkProbeAltitude = 0.0f;
	TestTrue(TEXT("Shrink probe measures altitude from the real surface"),
		Fixture.Planet->GetAltitudeAboveSurface(OutsideLocation, ShrinkProbeAltitude));
	const FVector ShrinkProbeLocation = Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ReleaseAltitude + 30000.0f);
	Fixture.Ship->SetActorLocation(ShrinkProbeLocation);
	Movement->SetMoveInput(FVector2D::ZeroVector);
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	const float ScaleJustPastRelease = Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().GetAbsMax();
	TestTrue(TEXT("Past 14 km the departure body shrinks continuously and remains visible"),
		ScaleJustPastRelease < 200.0f * 0.9f && ScaleJustPastRelease > 200.0f * 0.05f);
	TestFalse(TEXT("The shrinking departure body remains on screen"), Fixture.Planet->IsHidden());
	Fixture.Ship->SetActorLocation(OutsideLocation);
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("The distant destination is hidden while its disk is smaller than a pixel"), Mars->IsHidden());
	const FVector MarsSurfaceLocation = MarsSurface->GetActorLocation();
	Fixture.Ship->SetActorRotation(FRotationMatrix::MakeFromX(FVector::UpVector).ToQuat());
	Fixture.Ship->SetActorLocation(Mars->GetPlanetCenter()
		+ FVector::UpVector * (Mars->GetApproximateRadius() + ReleaseAltitude - 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("14 km reacquires the arriving planet even while facing away"),
		Fixture.Manager->GetCurrentPlanet() == Mars
		&& Fixture.Manager->GetCurrentTravelState() == EJTSSpaceTravelState::Approach
		&& !Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	Fixture.Ship->SetActorLocation(Mars->GetPlanetCenter()
		+ FVector::UpVector * (Mars->GetApproximateRadius() + ReleaseAltitude + 100.0f));
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Departing a destination also releases it at 14 km"),
		Fixture.Manager->GetCurrentPlanet() == nullptr
		&& Fixture.Manager->GetCurrentTravelState() == EJTSSpaceTravelState::SpaceFlight
		&& Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));

	const FVector ApproachLocation = Mars->GetPlanetCenter()
		+ FVector::UpVector * (Mars->GetApproximateRadius() + Mars->GetGravityInfluenceRange() - 500.0f);
	Fixture.Ship->SetActorLocation(ApproachLocation);
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	const float ApparentOnApproach = Fixture.Manager->GetApparentRangeCentimeters(Fixture.Ship, Fixture.Planet);
	TestTrue(TEXT("Arriving leaves the departure body at an interplanetary range"),
		ApparentOnApproach > 1000000.0f * 100000.0f);
	TestFalse(TEXT("The destination is visible again inside its own neighbourhood"), Mars->IsHidden());
	TestTrue(TEXT("Scaling a distant body leaves its surface where it was authored"),
		MarsSurface->GetActorLocation().Equals(MarsSurfaceLocation, 1.0f));
	const FVector DepartureScaleAfterCruise = Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D();
	TestTrue(TEXT("Leaving the 14 km band lets the departure body shrink"),
		DepartureScaleAfterCruise.GetAbsMax() < 200.0f * 0.5f);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("A landing marker left behind a shrunken body is hidden"), DepartureMarker->IsHidden());
	TestFalse(TEXT("A landing marker left behind a shrunken body has no collision"), DepartureMarker->GetActorEnableCollision());
	TestEqual(TEXT("Flying into the destination influence reacquires that planet"),
		Fixture.Manager->GetCurrentPlanet(), Mars);

	const FVector AuthoredBandLocation = Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + ContentAltitude - 1000.0f);
	Fixture.Ship->SetActorLocation(AuthoredBandLocation);
	Movement->StopMovementImmediately();
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("Within 13 km of the surface the body keeps its authored scale"),
		Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().Equals(FVector(200.0), 0.1));
	TestFalse(TEXT("Within 13 km of the surface the landing marker is shown"), DepartureMarker->IsHidden());

	const FVector ReturnLocation = Fixture.Planet->GetPlanetCenter()
		+ SourceUp * (Fixture.Planet->GetApproximateRadius() + Fixture.Planet->GetGravityInfluenceRange() * 0.5f);
	Fixture.Ship->SetActorLocation(ReturnLocation);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestFalse(TEXT("Turning back makes the departure body visible again"), Fixture.Planet->IsHidden());
	TestTrue(TEXT("Returning inside 14 km restores the authored surface scale"),
		Fixture.Planet->GetGameplaySurfaceActor()->GetActorScale3D().Equals(FVector(200.0), 0.1));
	TestFalse(TEXT("Returning inside 13 km shows the landing marker again"), DepartureMarker->IsHidden());
	TestEqual(TEXT("Flying back into the departure influence reacquires that planet"),
		Fixture.Manager->GetCurrentPlanet(), Fixture.Planet);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSAutomaticLandingRegression, "JTS.Spacecraft.AutomaticLandingControls",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSAutomaticLandingRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Automatic-landing test parks on the spherical surface"), Fixture.Park(FVector::UpVector)))
	{
		return false;
	}

	Fixture.ConfigureLandingRig();
	Fixture.World->SpawnActor<AJTSPlanetLandingManager>();

	AJTSCharacter* DriverCharacter = nullptr;
	Fixture.AddPlayer(DriverCharacter);
	TestTrue(TEXT("Automatic-landing driver boards"), Fixture.Ship->TryBoardPlayer(DriverCharacter));
	TestTrue(TEXT("Automatic-landing test takes off"), Fixture.Ship->BeginSurfaceTakeoff());
	Fixture.Ship->AddActorWorldOffset(FVector::UpVector * 1800.0f);

	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	// Large planets adapt lift speed above the fixed safe capture speed. A held
	// descent must brake at the envelope rather than reject itself indefinitely.
	auto DescentStats = Movement->GetEffectiveStats();
	DescentStats.LiftSpeed = Fixture.Ship->GetLandingSupportComponent()->GetSettings().MaxCaptureDescentSpeed * 3.0f;
	DescentStats.bInstantVelocityResponse = true;
	Movement->SetEffectiveStats(DescentStats);
	Fixture.Ship->FlightMoveVertical(FInputActionValue(-1.0f));
	for (int32 Step = 0; Step < 240
		&& Fixture.Ship->GetFlightState() != EJTSSpacecraftFlightState::LandingAssist;
		++Step)
	{
		Fixture.Ship->Tick(1.0f / 60.0f);
		Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>()->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	TestEqual(TEXT("Holding Ctrl over unmarked terrain triggers automatic takeover"),
		Fixture.Ship->GetFlightState(),
		EJTSSpacecraftFlightState::LandingAssist);
	TestTrue(TEXT("Automatic takeover uses the existing landing movement"), Movement->IsAssistedLanding());
    Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
    Fixture.Ship->FlightMoveRight(FInputActionValue(-1.0f));
    Fixture.Ship->FlightSteerYaw(FInputActionValue(1.0f));
    TestEqual(TEXT("Local forward input is locked during landing"),Fixture.Ship->LocalFlightInput.MoveForward,0.0f);
    TestEqual(TEXT("Local lateral input is locked during landing"),Fixture.Ship->LocalFlightInput.MoveRight,0.0f);
    FJTSSpacecraftInputState Forged; Forged.MoveForward=1; Forged.MoveRight=1; Forged.Lift=-1; Forged.Yaw=1; Forged.Pitch=1; Forged.Roll=1; Forged.bBoosting=true;
    Fixture.Ship->ApplyFlightInputOnServer(Forged);
    TestEqual(TEXT("Server ignores flight intent during landing"),Movement->GetVerticalInput(),0.0f);
    TestFalse(TEXT("Server ignores boost during landing"),Movement->IsBoosting());


	Fixture.Ship->FlightMoveVertical(FInputActionValue(0.0f));
	Fixture.Ship->FlightMoveForward(FInputActionValue(1.0f));
	Fixture.Ship->Tick(1.0f / 60.0f);
	Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("Releasing Ctrl and pressing movement keys does not cancel automatic landing"),
		Fixture.Ship->GetFlightState(),
		EJTSSpacecraftFlightState::LandingAssist);

	Fixture.Ship->FlightMoveVertical(FInputActionValue(-1.0f));
	Fixture.Ship->FlightAscendStarted(FInputActionValue(true));
	TestEqual(TEXT("Space aborts automatic landing"),
		Fixture.Ship->GetFlightState(),
		EJTSSpacecraftFlightState::Flying);
	TestFalse(TEXT("Space stops the assisted-landing movement state"), Movement->IsAssistedLanding());
	Fixture.Ship->Tick(0.2f);
	TestEqual(TEXT("Holding Ctrl cannot immediately re-engage after a Space abort"),
		Fixture.Ship->GetFlightState(),
		EJTSSpacecraftFlightState::Flying);

    Fixture.Ship->FlightMoveForward(FInputActionValue(0.0f));
    Fixture.Ship->FlightMoveVertical(FInputActionValue(1.0f));
    for(int32 I=0;I<30;++I) Movement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
    Fixture.Ship->FlightMoveVertical(FInputActionValue(0.0f));
    Fixture.Ship->FlightMoveVertical(FInputActionValue(-1.0f));
	for (int32 Step = 0; Step < 120
		&& Fixture.Ship->GetFlightState() != EJTSSpacecraftFlightState::LandingAssist;
		++Step)
	{
		Fixture.Ship->Tick(1.0f / 60.0f);
		Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>()->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	TestEqual(TEXT("Ctrl can engage automatic landing again after an abort"),
		Fixture.Ship->GetFlightState(),
		EJTSSpacecraftFlightState::LandingAssist);
	Fixture.Ship->FlightMoveVertical(FInputActionValue(0.0f));
	for (int32 Step = 0; Step < 1200 && !Fixture.Ship->IsLanded(); ++Step)
	{
		Fixture.Ship->Tick(1.0f / 60.0f);
		Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>()->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	TestTrue(TEXT("Automatic landing completes after Ctrl is released"), Fixture.Ship->IsLanded());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSLandingCycleRegression, "JTS.Spacecraft.TakeoffLandingCycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSLandingCycleRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestTrue(TEXT("Initial parking succeeds"), Fixture.Park(FVector::UpVector))) return false;
	Fixture.ConfigureLandingRig();
	Fixture.World->SpawnActor<AJTSPlanetLandingManager>();
	AJTSCharacter* Character = nullptr;
	APlayerController* Controller = Fixture.AddPlayer(Character);
	TestTrue(TEXT("Driver boards"), Fixture.Ship->TryBoardPlayer(Character));
	TestTrue(TEXT("Takeoff clears landed state"), Fixture.Ship->BeginSurfaceTakeoff());
	TestFalse(TEXT("Cannot disembark in flight"), Fixture.Ship->TryDisembarkPlayerForController(Controller));
	UJTSSpacecraftFlightMovementComponent* Movement = Fixture.Ship->GetFlightMovementComponent();
	Fixture.Ship->AddActorWorldOffset(FVector(0, 0, 900));
	Fixture.Ship->RefreshGroundInfo(Fixture.Planet);
	const FTransform LandingFrame = Fixture.Ship->GetGroundInfo().SurfaceTransform;
	TestFalse(TEXT("Landing cannot capture from above the envelope"), Fixture.Ship->BeginAssistedLanding(LandingFrame, 2.0f));
    Movement->SetVerticalInput(-1);
    for(int32 I=0;I<240 && !Movement->IsAssistedLanding();++I) Movement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Attempted envelope crossing begins landing"),Movement->IsAssistedLanding());
	for (int32 Step = 0; Step < 1200 && !Fixture.Ship->IsLanded(); ++Step)
	{
		Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>()->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	AddInfo(FString::Printf(TEXT("Landing end: state=%d phase=%d height=%.2f speed=%.2f location=%s assisted=%d bound=%d begun=%d alignment=%.4f"),
		static_cast<int32>(Fixture.Ship->GetFlightState()), static_cast<int32>(Fixture.Ship->GetLandingAssistPhase()),
		Fixture.Ship->GetGroundInfo().DockingHeight, Fixture.Ship->GetCurrentSpeed(), *Fixture.Ship->GetActorLocation().ToCompactString(),
		Movement->IsAssistedLanding(), Movement->OnAssistedLandingCompleted.IsBound(), Fixture.Ship->HasActorBegunPlay(),
		FVector::DotProduct(Fixture.Ship->GetActorUpVector(), Fixture.Ship->GetGroundInfo().SurfaceNormal)));
	TestTrue(TEXT("Assisted landing completes"), Fixture.Ship->IsLanded());
	TestTrue(TEXT("Surface gameplay restored after landing"), Fixture.Manager->IsSurfaceGameplayReady());
	TestTrue(TEXT("Driver exits after landing"), Fixture.Ship->TryDisembarkPlayerForController(Controller));
	TestTrue(TEXT("Driver can reboard after landing"), Fixture.Ship->TryBoardPlayer(Character));
	TestTrue(TEXT("Second takeoff works"), Fixture.Ship->BeginSurfaceTakeoff());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsLandingMapRegression, "JTS.Spacecraft.MarsLandingMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsLandingMapRegression::RunTest(const FString& Parameters)
{
	// This is deliberately a map-data regression rather than a synthetic sphere test. The actor
	// transforms, static mesh, collision profile, and arrival anchor all come from the
	// shipped SpaceWorld map, but are exercised inside an isolated game world.
	UWorld* const SourceMap = LoadObject<UWorld>(nullptr, TEXT("/Game/Space/Maps/L_SpaceWorld.L_SpaceWorld"));
	if (!TestNotNull(TEXT("SpaceWorld map asset loads"), SourceMap)
		|| !TestNotNull(TEXT("SpaceWorld persistent level exists"), SourceMap->PersistentLevel.Get()))
	{
		return false;
	}

	AJTSPlanetAnchor* SourceMars = nullptr;
	AJTSPlanetArrivalAnchor* SourceArrival = nullptr;
	for (AActor* const Actor : SourceMap->PersistentLevel->Actors)
	{
		if (AJTSPlanetAnchor* const CandidateAnchor = Cast<AJTSPlanetAnchor>(Actor);
			IsValid(CandidateAnchor) && CandidateAnchor->GetPlanetId() == TEXT("Mars"))
		{
			SourceMars = CandidateAnchor;
		}
	}
	for (AActor* const Actor : SourceMap->PersistentLevel->Actors)
	{
		if (AJTSPlanetArrivalAnchor* const CandidateSite = Cast<AJTSPlanetArrivalAnchor>(Actor);
			IsValid(CandidateSite) && CandidateSite->GetPlanetAnchor() == SourceMars)
		{
			SourceArrival = CandidateSite;
			break;
		}
	}
	if (!TestNotNull(TEXT("Mars PlanetAnchor exists in SpaceWorld"), SourceMars)
		|| !TestNotNull(TEXT("Mars draggable arrival anchor exists and is directly bound"), SourceArrival))
	{
		return false;
	}

	AActor* const SourceSurfaceActor = SourceMars->GetGameplaySurfaceActor();
	UStaticMeshComponent* const SourceSurfaceMesh = IsValid(SourceSurfaceActor)
		? SourceSurfaceActor->FindComponentByClass<UStaticMeshComponent>()
		: nullptr;
	if (!TestNotNull(TEXT("Mars has a configured gameplay surface mesh"), SourceSurfaceMesh)
		|| !TestNotNull(TEXT("Mars gameplay surface has a static mesh"), SourceSurfaceMesh->GetStaticMesh().Get()))
	{
		return false;
	}
	UStaticMesh* const SourceStaticMesh = SourceSurfaceMesh->GetStaticMesh().Get();
	AddInfo(FString::Printf(TEXT("Mars source geometry: Triangles=%d HasComplexData=%d"),
		SourceStaticMesh->GetNumTriangles(0),
		static_cast<int32>(SourceStaticMesh->ContainsPhysicsTriMeshData(true))));

	FShipTestWorld Fixture;
	FActorSpawnParameters SpawnParameters;
	SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AJTSPlanetAnchor* const Mars = Fixture.World->SpawnActor<AJTSPlanetAnchor>(
		AJTSPlanetAnchor::StaticClass(), SourceMars->GetActorTransform(), SpawnParameters);
	AStaticMeshActor* const MarsSurface = Fixture.World->SpawnActor<AStaticMeshActor>(
		AStaticMeshActor::StaticClass(), SourceSurfaceActor->GetActorTransform(), SpawnParameters);
	if (!TestNotNull(TEXT("Isolated Mars anchor spawns"), Mars)
		|| !TestNotNull(TEXT("Isolated Mars surface spawns"), MarsSurface))
	{
		return false;
	}

	UStaticMeshComponent* const MarsSurfaceMesh = MarsSurface->GetStaticMeshComponent();
	MarsSurfaceMesh->SetMobility(EComponentMobility::Movable);
	MarsSurfaceMesh->SetStaticMesh(SourceStaticMesh);
	MarsSurfaceMesh->SetCollisionEnabled(SourceSurfaceMesh->GetCollisionEnabled());
	MarsSurfaceMesh->SetCollisionProfileName(SourceSurfaceMesh->GetCollisionProfileName());
	// The test world is created before this component receives its mesh. Refresh the registered
	// collision state explicitly so a map asset using complex-as-simple collision is queryable too.
	MarsSurfaceMesh->SetCollisionObjectType(SourceSurfaceMesh->GetCollisionObjectType());
	MarsSurfaceMesh->SetCollisionResponseToChannel(ECC_Pawn, SourceSurfaceMesh->GetCollisionResponseToChannel(ECC_Pawn));
	MarsSurfaceMesh->SetCollisionResponseToChannel(ECC_Visibility, SourceSurfaceMesh->GetCollisionResponseToChannel(ECC_Visibility));
	MarsSurfaceMesh->UpdateBounds();
	MarsSurfaceMesh->RecreatePhysicsState();
	MarsSurface->SetActorTransform(SourceSurfaceActor->GetActorTransform(), false, nullptr, ETeleportType::TeleportPhysics);
	FindFProperty<FNameProperty>(Mars->GetClass(), TEXT("PlanetId"))
		->SetPropertyValue_InContainer(Mars, SourceMars->GetPlanetId());
	FindFProperty<FFloatProperty>(Mars->GetClass(), TEXT("ApproximateRadius"))
		->SetPropertyValue_InContainer(Mars, SourceMars->GetApproximateRadius());
	FindFProperty<FObjectProperty>(Mars->GetClass(), TEXT("GameplaySurfaceActor"))
		->SetObjectPropertyValue_InContainer(Mars, MarsSurface);
	Fixture.Manager->RegisterPlanet(Mars);
	Fixture.Manager->SetCurrentPlanet(Mars);

	Fixture.ConfigureLandingRig();
	Fixture.World->SpawnActor<AJTSPlanetLandingManager>();

	FJTSPlanetSurfaceFrame LandingFrame;
	AddInfo(FString::Printf(TEXT("Mars surface setup: SourceMesh=%s Collision=%d Visibility=%d Bounds=%s"),
		*GetNameSafe(SourceSurfaceMesh->GetStaticMesh().Get()),
		static_cast<int32>(MarsSurfaceMesh->GetCollisionEnabled()),
		static_cast<int32>(MarsSurfaceMesh->GetCollisionResponseToChannel(ECC_Visibility)),
		*MarsSurfaceMesh->Bounds.GetBox().ToString()));
	if (!TestTrue(TEXT("Mars authored landing frame resolves against its actual mesh collision"),
		Mars->GetSurfaceFrameAt(SourceArrival->GetSpacecraftArrivalTransform().GetLocation(), FVector::ForwardVector, LandingFrame)))
	{
		return false;
	}

	const FQuat SurfaceRotation = FRotationMatrix::MakeFromXZ(LandingFrame.Forward, LandingFrame.Up).ToQuat();
	Fixture.Ship->SetActorLocationAndRotation(
		LandingFrame.Location + LandingFrame.Up * 900.0f,
		SurfaceRotation,
		false,
		nullptr,
		ETeleportType::TeleportPhysics);
	Fixture.Ship->SetFlightTargetPlanet(Mars);
	Fixture.Ship->GetFlightMovementComponent()->StopMovementImmediately();
	FJTSPlanetLandingValidationResult AuthoredFit;
	Fixture.Ship->GetLandingSupportComponent()->FitAtSurface(Mars, LandingFrame.Location, LandingFrame.Forward, AuthoredFit);
	AddInfo(FString::Printf(TEXT("Mars exact fit: Failure=%d Pose=%s Clearance=%.2f Slope=%.2f FootLocal=%s"),
		int32(AuthoredFit.Failure), *AuthoredFit.LandingTransform.ToString(), AuthoredFit.LandingClearance, AuthoredFit.GroundSlopeDegrees,
		*Fixture.Ship->GetLandingSupportComponent()->Feet[0].DeployedContactFrame.GetLocation().ToString()));
	FJTSPlanetLandingValidationResult PreCapture;
	Fixture.Ship->GetLandingSupportComponent()->FindLanding(Mars,true,PreCapture);
	AddInfo(FString::Printf(TEXT("Mars before crossing: valid=%d failure=%d position=%s ground=%s"),PreCapture.bIsValid,int32(PreCapture.Failure),*Fixture.Ship->GetActorLocation().ToCompactString(),*Fixture.Ship->GetGroundInfo().GroundLocation.ToCompactString()));
	auto* CaptureMovement=Fixture.Ship->GetFlightMovementComponent();
    CaptureMovement->SetVerticalInput(-1);
    for(int32 I=0;I<240 && !CaptureMovement->IsAssistedLanding();++I) CaptureMovement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
    const bool bAccepted = CaptureMovement->IsAssistedLanding();
	AddInfo(FString::Printf(TEXT("Mars landing request: Accepted=%d Failure=%d Ground=%s"),
		bAccepted,
		static_cast<int32>(Fixture.Ship->GetLastLandingFailure()),
		*Fixture.Ship->GetGroundInfo().GroundLocation.ToCompactString()));
	if (!TestTrue(TEXT("Mars accepts a stationary spacecraft over unmarked real terrain"), bAccepted))
	{
		return false;
	}

	UJTSSpacecraftFlightMovementComponent* const Movement = Fixture.Ship->GetFlightMovementComponent();
	for (int32 Step = 0; Step < 1800 && !Fixture.Ship->IsLanded(); ++Step)
	{
		Fixture.Ship->Tick(1.0f / 60.0f);
		Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>()->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
		Movement->TickComponent(1.0f / 60.0f, LEVELTICK_All, nullptr);
	}
	AddInfo(FString::Printf(TEXT("Mars landing result: State=%d Phase=%d Failure=%d Height=%.2f"),
		static_cast<int32>(Fixture.Ship->GetFlightState()),
		static_cast<int32>(Fixture.Ship->GetLandingAssistPhase()),
		static_cast<int32>(Fixture.Ship->GetLastLandingFailure()),
		Fixture.Ship->GetGroundInfo().DockingHeight));
	if (!TestTrue(TEXT("Mars controlled landing reaches the landed state"), Fixture.Ship->IsLanded()))
	{
		return false;
	}

	AJTSCharacter* DisembarkedCharacter = nullptr;
	APlayerController* const DisembarkController = Fixture.AddPlayer(DisembarkedCharacter);
	if (!TestTrue(TEXT("Mars driver boards the landed spacecraft"), Fixture.Ship->TryBoardPlayer(DisembarkedCharacter))
		|| !TestTrue(TEXT("Mars driver exits to the real mesh surface"), Fixture.Ship->TryDisembarkPlayerForController(DisembarkController)))
	{
		return false;
	}
	TestEqual(TEXT("Mars disembark assigns the landed planet"), DisembarkedCharacter->GetGameplayPlanet(), Mars);
	TestTrue(TEXT("Mars disembark enters walking mode instead of settling from inside terrain"),
		DisembarkedCharacter->GetCharacterMovement()->MovementMode == MOVE_Walking);
	FJTSPlanetSurfaceFrame DisembarkSurfaceFrame;
	if (TestTrue(TEXT("Mars disembark resolves the actual mesh beneath the capsule"), Mars->GetSurfaceFrameAt(
		DisembarkedCharacter->GetActorLocation(), DisembarkedCharacter->GetActorForwardVector(), DisembarkSurfaceFrame)))
	{
		const UCapsuleComponent* const DisembarkCapsule = DisembarkedCharacter->GetCapsuleComponent();
		const float CapsuleRadius = DisembarkCapsule->GetScaledCapsuleRadius();
		const float CapsuleCylinderHalfHeight = FMath::Max(0.0f, DisembarkCapsule->GetScaledCapsuleHalfHeight() - CapsuleRadius);
		const float CapsuleSupport = CapsuleRadius + CapsuleCylinderHalfHeight * FMath::Abs(FVector::DotProduct(
			DisembarkedCharacter->GetActorUpVector(), DisembarkSurfaceFrame.Up));
		const float SurfaceClearance = FVector::DotProduct(
			DisembarkedCharacter->GetActorLocation() - DisembarkSurfaceFrame.Location,
			DisembarkSurfaceFrame.Up);
		TestTrue(TEXT("Mars disembark capsule clears the terrain instead of embedding to knee height"),
			SurfaceClearance >= CapsuleSupport + 1.0f);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSPairedCelestialPresentationRegression, "JTS.Spacecraft.PairedCelestialPresentation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSPairedCelestialPresentationRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	const float Separation = 320000.0f;
	const float ApparentSeparation = 2212501.5f;
	AJTSPlanetAnchor* Other = Fixture.AddFlightPlanet(TEXT("Companion"), FVector(Separation, 0, 0));
	AActor* SourceVisual = Fixture.Planet->GetGameplaySurfaceActor();
	AActor* TargetVisual = Other->GetGameplaySurfaceActor();
	TargetVisual->SetActorScale3D(FVector(200.0f * 7.333948f));
	TargetVisual->GetRootComponent()->SetMobility(EComponentMobility::Movable);
	const FVector TargetPivotOffset(0, 0, -12000);
	TargetVisual->SetActorLocation(Other->GetPlanetCenter() + TargetPivotOffset);
	FindFProperty<FFloatProperty>(Other->GetClass(), TEXT("ApproximateRadius"))
		->SetPropertyValue_InContainer(Other, 73339.48f);
	FindFProperty<FBoolProperty>(Other->GetClass(), TEXT("bFragmentedGameplaySurface"))
		->SetPropertyValue_InContainer(Other, true);
	FindFProperty<FFloatProperty>(Fixture.Planet->GetClass(), TEXT("CompanionDistantSizeMultiplier"))
		->SetPropertyValue_InContainer(Fixture.Planet, 2.0f);
	for (AJTSPlanetAnchor* Body : {Fixture.Planet, Other})
	{
		FindFProperty<FObjectProperty>(Body->GetClass(), TEXT("CelestialCompanion"))
			->SetObjectPropertyValue_InContainer(Body, Body == Other ? Fixture.Planet : Other);
		FindFProperty<FFloatProperty>(Body->GetClass(), TEXT("CompanionApparentSeparationCentimeters"))
			->SetPropertyValue_InContainer(Body, ApparentSeparation);
	}
	const FVector SourceScale = SourceVisual->GetActorScale3D();
	const FVector TargetScale = TargetVisual->GetActorScale3D();
	const float Start = Fixture.Planet->GetApproximateRadius();
	const float End = Separation - Other->GetApproximateRadius();
	Fixture.Ship->GetFlightMovementComponent()->Deactivate();
	Fixture.Ship->SetActorLocation(FVector(Start, 0, 0));
	static_cast<AActor*>(Fixture.Ship)->Tick(1.0f / 60.0f);
	TestTrue(TEXT("The companion has its distant size even while the ship is parked"),
		TargetVisual->GetActorScale3D().X < TargetScale.X * 0.2f);
	TArray<FVector2D> Outbound;
	float PreviousSource = 1.0f, PreviousTarget = 0.0f;
	for (int32 I = 0; I <= 100; ++I)
	{
		Fixture.Ship->SetActorLocation(FVector(FMath::Lerp(Start, End, I / 100.0f), 0, 0));
		Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
		const float A = SourceVisual->GetActorScale3D().X / SourceScale.X;
		const float B = TargetVisual->GetActorScale3D().X / TargetScale.X;
		TestTrue(TEXT("Departure shrinks continuously while destination grows"), A <= PreviousSource + 0.0001f && B >= PreviousTarget - 0.0001f);
		TestTrue(TEXT("Both bodies remain visible throughout the local transfer"), !SourceVisual->IsHidden() && !TargetVisual->IsHidden());
		TestTrue(TEXT("An offset pivot scales about its planet centre"), TargetVisual->GetActorLocation().Equals(
			Other->GetPlanetCenter() + TargetPivotOffset * B, 0.1));
		Outbound.Add(FVector2D(A, B));
		PreviousSource = A; PreviousTarget = B;
	}
	const float SourceAngularSize = FMath::RadiansToDegrees(2 * FMath::Atan(
		Fixture.Planet->GetApproximateRadius() * Outbound.Last().X / End));
	TestTrue(TEXT("Moon-like body has twice its previous distant apparent size"), FMath::IsNearlyEqual(SourceAngularSize, 1.07f, 0.03f));
	TestTrue(TEXT("Arrival restores destination's complete local size"), TargetVisual->GetActorScale3D().Equals(TargetScale, 0.01f));
	for (int32 I = 100; I >= 0; --I)
	{
		Fixture.Ship->SetActorLocation(FVector(FMath::Lerp(Start, End, I / 100.0f), 0, 0));
		Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
		TestTrue(TEXT("Returning follows exactly the same paired transition"),
			FVector2D(SourceVisual->GetActorScale3D().X / SourceScale.X, TargetVisual->GetActorScale3D().X / TargetScale.X).Equals(Outbound[I], 0.0001f));
	}
	const float TargetAngularSize = FMath::RadiansToDegrees(2 * FMath::Atan(
		Other->GetApproximateRadius() * Outbound[0].Y / (Separation - Start)));
	TestTrue(TEXT("Enlarged Earth-like body is approximately 3.8 degrees from the source surface"), FMath::IsNearlyEqual(TargetAngularSize, 3.81f, 0.05f));
	TestTrue(TEXT("Returning restores the original source size and centre"), SourceVisual->GetActorScale3D().Equals(SourceScale, 0.01f)
		&& SourceVisual->GetActorLocation().Equals(Fixture.Planet->GetPlanetCenter(), 0.01f));
	// Deliberately mismatch the approximate radius, as on the authored Moon.
	FindFProperty<FFloatProperty>(Fixture.Planet->GetClass(), TEXT("ApproximateRadius"))
		->SetPropertyValue_InContainer(Fixture.Planet, 8000.0f);
	const float Release = PhysicalAltitudeAtNavigationKilometers(14.0f);
	const FVector Oblique = FVector(0.3, 0.95, 0).GetSafeNormal();
	Fixture.Ship->SetActorLocation(Oblique * (10000.0f + Release - 100.0f));
	Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
	TestTrue(TEXT("Paired Moon preserves its authored scale below the original release height"),
		SourceVisual->GetActorScale3D().Equals(SourceScale, 0.01f));
	TestFalse(TEXT("Moon remains in near flight below the original release height"),
		Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	Fixture.Ship->SetActorLocation(Oblique * (10000.0f + Release + 100.0f));
	Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
	TestTrue(TEXT("Oblique departure shrinks immediately at the original Moon release height"),
		SourceVisual->GetActorScale3D().X < SourceScale.X);
	TestTrue(TEXT("Moon enters cruise at the original release height"), Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	Fixture.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
	Fixture.Manager->SetCurrentPlanet(nullptr);
	Fixture.Ship->SetFlightTargetPlanet(nullptr);
	Fixture.Ship->SetActorLocation(FVector(End, 0, 0));
	Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
	Fixture.Manager->UpdateSpacecraftFlightState(Fixture.Ship);
	TestTrue(TEXT("Arrival binds the companion as a full gameplay planet"),
		Fixture.Manager->GetCurrentPlanet() == Other && Fixture.Ship->GetFlightPlanet() == Other
		&& Fixture.Manager->GetCurrentTravelState() == EJTSSpaceTravelState::Approach);
	auto* Presentation = Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>();
	Presentation->TickComponent(1.0f, LEVELTICK_All, nullptr);
	auto* Field = FindObject<UStaticMeshComponent>(Fixture.Ship, TEXT("AntigravityField"));
	TestTrue(TEXT("The free-flight field disappears at the companion"), IsValid(Field) && !Field->IsVisible()
		&& !Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
	// A gap exposes a far-side surface much farther away than the flight handoff.
	// The entire debris region must stay near flight, regardless of that ray hit.
	auto* FarFragment = Fixture.World->SpawnActor<AStaticMeshActor>();
	FarFragment->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	FarFragment->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	FarFragment->SetActorScale3D(TargetScale);
	FarFragment->SetActorLocation(Other->GetPlanetCenter() + FVector(200000, 0, 0));
	FarFragment->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
	FindFProperty<FObjectProperty>(Other->GetClass(), TEXT("GameplaySurfaceActor"))
		->SetObjectPropertyValue_InContainer(Other, FarFragment);
	Fixture.Ship->SetActorLocation(FVector(End, 0, 0));
	float GapAltitude = 0;
	TestTrue(TEXT("The gap actually exposes a distant real surface"),
		Other->GetAltitudeAboveSurface(Fixture.Ship->GetActorLocation(), GapAltitude) && GapAltitude > Release);
	for (int32 I = 0; I < 3; ++I)
	{
		Fixture.Manager->UpdateSpacecraftFlightState(Fixture.Ship);
		Presentation->TickComponent(1.0f, LEVELTICK_All, nullptr);
		TestTrue(TEXT("Empty space inside the fragment region remains near flight with its field hidden"),
			Fixture.Manager->GetCurrentTravelState() == EJTSSpaceTravelState::Approach
			&& Fixture.Ship->GetFlightPlanet() == Other && !Field->IsVisible());
	}
	Fixture.Ship->GetSurfaceEnvelopeComponent()->Refresh(Other, Fixture.Ship->GetActorLocation(), FVector::ZeroVector, 0, 1);
	TestFalse(TEXT("Fragment gaps are not filled by a continuous spherical terrain canopy"),
		Fixture.Ship->GetSurfaceEnvelopeComponent()->GetFrame().bValid);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSLocalSkyIsolationRegression, "JTS.Spacecraft.LocalSkyIsolation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSLocalSkyIsolationRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	AJTSPlanetAnchor* Earth = Fixture.AddFlightPlanet(TEXT("Earth"), FVector(350000, 0, 0));
	AJTSPlanetAnchor* Deimos = Fixture.AddFlightPlanet(TEXT("Deimos"), FVector(-200000, 0, 0));
	Earth->GetGameplaySurfaceActor()->SetActorScale3D(FVector(1600));
	FindFProperty<FFloatProperty>(Earth->GetClass(), TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Earth, 80000.0f);
	FindFProperty<FNameProperty>(Fixture.Planet->GetClass(), TEXT("ParentPlanetId"))->SetPropertyValue_InContainer(Fixture.Planet, Earth->GetPlanetId());
	for (AJTSPlanetAnchor* Body : {Fixture.Planet, Earth})
	{
		FindFProperty<FObjectProperty>(Body->GetClass(), TEXT("CelestialCompanion"))
			->SetObjectPropertyValue_InContainer(Body, Body == Earth ? Fixture.Planet : Earth);
		FindFProperty<FFloatProperty>(Body->GetClass(), TEXT("CompanionApparentSeparationCentimeters"))
			->SetPropertyValue_InContainer(Body, 3300000.0f);
		FindFProperty<FFloatProperty>(Body->GetClass(), TEXT("HeliocentricDistanceKilometers"))
			->SetPropertyValue_InContainer(Body, 149600000.0f);
	}
	FindFProperty<FFloatProperty>(Deimos->GetClass(), TEXT("HeliocentricDistanceKilometers"))
		->SetPropertyValue_InContainer(Deimos, 227940000.0f);
	auto* Background = Fixture.World->SpawnActor<AStaticMeshActor>();
	Background->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Background->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Background->SetActorLocation(FVector(-610000, 0, 0));
	Background->SetActorScale3D(FVector(1200));
	Background->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("NoCollision"));
	Background->SetActorEnableCollision(false);
	const FVector BackgroundLocation = Background->GetActorLocation();
	const FVector BackgroundScale = Background->GetActorScale3D();
	auto* Backgrounds = FindFProperty<FArrayProperty>(Deimos->GetClass(), TEXT("CelestialBackgroundActors"));
	FScriptArrayHelper Array(Backgrounds, Backgrounds->ContainerPtrToValuePtr<void>(Deimos));
	Array.AddValues(1);
	CastFieldChecked<FObjectPropertyBase>(Backgrounds->Inner)->SetObjectPropertyValue(Array.GetRawPtr(0), Background);
	auto* Phobos = Fixture.World->SpawnActor<AStaticMeshActor>();
	Phobos->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Phobos->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Phobos->SetActorLocation(FVector(-480000, 110000, 0));
	Phobos->SetActorScale3D(FVector(4));
	Phobos->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("NoCollision"));
	Phobos->SetActorEnableCollision(false);
	Array.AddValues(1);
	CastFieldChecked<FObjectPropertyBase>(Backgrounds->Inner)->SetObjectPropertyValue(Array.GetRawPtr(1), Phobos);
	FindFProperty<FObjectProperty>(Deimos->GetClass(), TEXT("CelestialBackgroundCompanion"))
		->SetObjectPropertyValue_InContainer(Deimos, Background);
	FindFProperty<FFloatProperty>(Deimos->GetClass(), TEXT("CompanionApparentSeparationCentimeters"))
		->SetPropertyValue_InContainer(Deimos, 56000000.0f);
	Fixture.Ship->GetFlightMovementComponent()->Deactivate();
	const auto Visit = [&](AJTSPlanetAnchor* Body, float Height)
	{
		Fixture.Ship->SetActorLocation(Body->GetPlanetCenter() + FVector(0, 0, Height));
		Fixture.Ship->SetFlightTargetPlanet(Body);
		Fixture.Manager->SetCurrentPlanet(Body);
		Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
	};
	Visit(Deimos, 12000);
	TestTrue(TEXT("Earth and Moon are hidden inside the Mars local sky"), Earth->IsHidden() && Fixture.Planet->IsHidden());
	TestTrue(TEXT("A foreign viewpoint cannot use the Earth-Moon paired scale"),
		Earth->GetGameplaySurfaceActor()->GetActorScale3D().X < 1600.0f * 0.01f);
	TestFalse(TEXT("The local gameplay moon stays visible"), Deimos->IsHidden());
	TestFalse(TEXT("The local visual-only primary stays visible"), Background->IsHidden());
	for (AJTSPlanetAnchor* Body : {Fixture.Planet, Earth})
	{
		Visit(Body, Body == Earth ? 82000.0f : 12000.0f);
		TestTrue(TEXT("The Mars local sky is hidden from both Earth and Moon"), Deimos->IsHidden() && Background->IsHidden());
		TestTrue(TEXT("Both members of the Earth-Moon local sky remain visible"), !Earth->IsHidden() && !Fixture.Planet->IsHidden());
	}
	Fixture.Manager->PrepareForPlanetArrival();
	TestFalse(TEXT("Restoring visual-only background geometry never enables collision"), Background->GetActorEnableCollision());
	Visit(Deimos, 12000);
	TestTrue(TEXT("Returning restores the background's full authored size and centre"),
		Background->GetActorScale3D().Equals(BackgroundScale, 0.01f) && Background->GetActorLocation().Equals(BackgroundLocation, 0.01f));
	TestFalse(TEXT("Presentation never grants a background actor collision"), Background->GetActorEnableCollision());
	// Reproduce departure through the 14 km handoff toward the visual primary.
	const FVector From = Deimos->GetPlanetCenter() + FVector(-12000, 0, 0);
	const FVector To = BackgroundLocation + FVector(62000, 0, 0);
	TArray<FVector2D> Outbound;
	float PreviousAngle = 0.0f, PreviousDepartureScale = 1.0f;
	bool bCrossedCruise = false;
	for (int32 I = 0; I <= 200; ++I)
	{
		Fixture.Ship->SetActorLocation(FMath::Lerp(From, To, I / 200.0f));
		Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
		bCrossedCruise |= Fixture.Manager->IsCruisePresentationActive(Fixture.Ship);
		const float DepartureScale = Deimos->GetGameplaySurfaceActor()->GetActorScale3D().X / 200.0f;
		const float Angle = FMath::RadiansToDegrees(2 * FMath::Atan(60000.0f
			* Background->GetActorScale3D().X / BackgroundScale.X
			/ FVector::Distance(Fixture.Ship->GetActorLocation(), BackgroundLocation)));
		TestTrue(TEXT("Mars grows on every sample, including the free-flight handoff"), Angle >= PreviousAngle - 0.0001f);
		TestTrue(TEXT("Departure moon shrinks on its own paired curve"), DepartureScale <= PreviousDepartureScale + 0.0001f);
		TestTrue(TEXT("Earth and Moon remain hidden throughout the Mars local corridor"), Earth->IsHidden() && Fixture.Planet->IsHidden());
		TestTrue(TEXT("Mars keeps its calibrated physical size on the local route"), Background->GetActorScale3D().Equals(BackgroundScale, 0.01f));
		Outbound.Add(FVector2D(DepartureScale, Angle));
		PreviousAngle = Angle; PreviousDepartureScale = DepartureScale;
	}
	TestTrue(TEXT("Route actually crosses into free flight"), bCrossedCruise);
	TestTrue(TEXT("Far-away Deimos has its distant size"), Outbound.Last().X < 0.01f);
	for (int32 I = 200; I >= 0; --I)
	{
		Fixture.Ship->SetActorLocation(FMath::Lerp(From, To, I / 200.0f));
		Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
		TestTrue(TEXT("Return restores the departure moon along exactly the same curve"), FMath::IsNearlyEqual(
			Deimos->GetGameplaySurfaceActor()->GetActorScale3D().X / 200.0f, Outbound[I].X, 0.0001f));
	}
	// The third visual body must belong to the same local space as both neighbours.
	for (const FVector Start : {From, To})
		for (int32 I = 0; I <= 50; ++I)
		{
			Fixture.Ship->SetActorLocation(FMath::Lerp(Start, Phobos->GetActorLocation() + FVector(0, 0, 1000), I / 50.0f));
			Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
			TestTrue(TEXT("Routes to the third member preserve both backgrounds"),
				Background->GetActorScale3D().Equals(BackgroundScale, 0.01f) && Phobos->GetActorScale3D().Equals(FVector(4), 0.01f));
		}
	Fixture.Ship->SetActorLocation(Deimos->GetPlanetCenter() + FVector(0, -2000000, 0));
	Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
	TestTrue(TEXT("Leaving the entire local system still shrinks the Mars backgrounds"), Background->GetActorScale3D().X < BackgroundScale.X * 0.01f);
	TestFalse(TEXT("No local route enables background collision"), Background->GetActorEnableCollision() || Phobos->GetActorEnableCollision());
	TArray<AJTSPlanetAnchor*> Registered;
	Fixture.Manager->GetRegisteredPlanets(Registered);
	TestEqual(TEXT("Visual-only backgrounds are not extra gameplay planets"), Registered.Num(), 3);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFragmentClearanceRegression, "JTS.Spacecraft.FragmentClearance",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFragmentClearanceRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld Fixture;
    auto* Fragment = Fixture.World->SpawnActor<AStaticMeshActor>();
    Fragment->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Fragment->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    Fragment->SetActorScale3D(FVector(10));
    const FVector Centre(0, 0, 50000);
    Fragment->SetActorLocation(Centre);
    Fragment->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
    Fixture.Planet->SetActorLocation(Centre);
    FindFProperty<FObjectProperty>(Fixture.Planet->GetClass(), TEXT("GameplaySurfaceActor"))
        ->SetObjectPropertyValue_InContainer(Fixture.Planet, Fragment);
    FindFProperty<FBoolProperty>(Fixture.Planet->GetClass(), TEXT("bFragmentedGameplaySurface"))
        ->SetPropertyValue_InContainer(Fixture.Planet, true);
    auto* Geometry = Fixture.Planet->GetFragmentEnvelope();
    auto* Data = NewObject<UJTSFragmentEnvelopeData>(Fixture.Planet);
    Data->RegionRadii = FVector(8000, 3000, 2000);
    FJTSFragmentHull Hull;
    for (int32 I = 0; I < 8; ++I)
        Hull.Vertices.Add(FVector((I & 1) ? 500 : -500, (I & 2) ? 500 : -500, (I & 4) ? 500 : -500));
    Hull.BoundsMin = FVector(-500); Hull.BoundsMax = FVector(500);
    const int32 Faces[][4] = {{0,2,6,4},{1,5,7,3},{0,4,5,1},{2,3,7,6},{0,1,3,2},{4,6,7,5}};
    for (const auto& Face : Faces)
        for (int32 J = 1; J < 3; ++J)
        {
            int32 A = Face[0], B = Face[J], C = Face[J+1];
            if (FVector::DotProduct(FVector::CrossProduct(Hull.Vertices[B]-Hull.Vertices[A], Hull.Vertices[C]-Hull.Vertices[A]), Hull.Vertices[A]) < 0) Swap(B,C);
            Hull.Triangles.Append({A,B,C});
        }
    Data->Fragments.Add(Hull); Geometry->Data = Data;
    double Height; FVector Normal, Ground;
    FVector PreviousNormal = FVector::ForwardVector;
    for (int32 I = 0; I <= 90; ++I)
    {
        const float Angle = FMath::DegreesToRadians(float(I));
        const FVector Expected(FMath::Cos(Angle), FMath::Sin(Angle), 0);
        const FVector Position = Centre + FVector(500,500,0) + Expected * 200;
        TestTrue(TEXT("Rounded corner query is valid"), Geometry->QuerySurface(Position,100,2000,5,Height,Normal,Ground));
        TestTrue(TEXT("Rounded corner preserves clearance"), FMath::IsNearlyEqual(Height,100.0,0.01));
        TestTrue(TEXT("Contact normal follows the rounded corner continuously"), Normal.Equals(Expected,0.001) && FVector::DotProduct(Normal, PreviousNormal)>0.999);
        PreviousNormal=Normal;
    }
    const float Release = PhysicalAltitudeAtNavigationKilometers(14);
    TestEqual(TEXT("Every empty interior point belongs to one near region"), Geometry->GetRegionAltitude(Centre), 0.0);
    for (int32 Axis = 0; Axis < 3; ++Axis)
    {
        FVector P = Centre; P[Axis] += Data->RegionRadii[Axis] + Release;
        TestTrue(TEXT("14 km offset is measured from each ellipsoid axis, not its largest radius"), FMath::IsNearlyEqual(Geometry->GetRegionAltitude(P), double(Release), 0.01));
        Fixture.Ship->SetActorLocation(P); Fixture.Ship->SetFlightTargetPlanet(Fixture.Planet);
        Fixture.Manager->UpdateCelestialPresentation(Fixture.Ship);
        P[Axis] -= 100; Fixture.Ship->SetActorLocation(P);
        TestFalse(TEXT("Below 14 km remains near flight on all axes"), Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
        P[Axis] += 200; Fixture.Ship->SetActorLocation(P);
        TestTrue(TEXT("Above 14 km enters free flight on all axes"), Fixture.Manager->IsCruisePresentationActive(Fixture.Ship));
    }
    Fragment->SetActorScale3D(FVector(10));
    auto* Movement = Fixture.Ship->GetFlightMovementComponent();
    auto* Envelope = Fixture.Ship->GetSurfaceEnvelopeComponent();
    Fixture.Ship->SetActorLocationAndRotation(Centre+FVector(0,0,3000), FRotator(0,90,0));
    FJTSSurfaceEnvelopeFrame Frame;
    TestTrue(TEXT("Fragment uses the existing ship canopy frame"), Envelope->Evaluate(Fixture.Planet, Fixture.Ship->GetActorLocation(),Frame));
    const FVector Start=Frame.Location+Frame.RadialUp*Envelope->Settings.HoverOffset;
    Fixture.Ship->SetActorLocation(Start);
    Fixture.Manager->SetCurrentPlanet(Fixture.Planet);
    Fixture.Manager->SetTravelState(EJTSSpaceTravelState::Approach);
    Movement->SetMoveInput(FVector2D(0,1));
    Movement->SetVerticalInput(0);
    double MinimumHeight = DBL_MAX, PathLength = 0, MaximumDistance = 0;
    FVector Previous = Start;
    bool bCrossedEdge = false;
    for (int32 I=0; I<240; ++I)
    {
        Movement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
        const FVector Position = Fixture.Ship->GetActorLocation();
        PathLength += FVector::Distance(Previous, Position); Previous = Position;
        MaximumDistance = FMath::Max(MaximumDistance, FVector::Distance(Start, Position));
        if (Envelope->Evaluate(Fixture.Planet,Fixture.Ship->GetActorLocation(),Frame))
        {
            MinimumHeight=FMath::Min(MinimumHeight,FVector::DotProduct(Fixture.Ship->GetActorLocation()-Frame.Location,Frame.RadialUp));
            bCrossedEdge |= FVector::DotProduct(Frame.Normal, FVector::UpVector) < 0.9;
        }
    }
    AddInfo(FString::Printf(TEXT("Native rounded-wrap flight: path=%.2f maxDistance=%.2f minHeight=%.2f"),PathLength,MaximumDistance,MinimumHeight));
    TestTrue(TEXT("Native flight passes the fragment edge without becoming stuck"), PathLength > 5000 && MaximumDistance > 1500 && bCrossedEdge);
    TestTrue(TEXT("Native flight never penetrates the protective wrap"), MinimumHeight>=-2);
    TestTrue(TEXT("The real hull stays clear throughout the rounded wrap"), Fixture.Ship->CanOccupyLandingTransform(Fixture.Ship->GetActorTransform()));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFragmentAssetFlightRegression, "JTS.Spacecraft.FragmentAssetFlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFragmentAssetFlightRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld Fixture;
    auto* Data = LoadObject<UJTSFragmentEnvelopeData>(nullptr, TEXT("/Game/Space/Planets/EarthSystem/Earth/Environment/EarthFragments/DA_EarthFragmentsEnvelope.DA_EarthFragmentsEnvelope"));
    auto* Mesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Game/Space/Planets/EarthSystem/Earth/Environment/EarthFragments/SM_EarthFragments.SM_EarthFragments"));
    if (!TestNotNull(TEXT("Authored fragment wraps exist"), Data) || !TestNotNull(TEXT("Original fragment mesh exists"), Mesh)) return false;
    TestEqual(TEXT("Every fragment has its own wrap"), Data->Fragments.Num(), 67);
    Fixture.Ship->Destroy();
    FActorSpawnParameters Spawn; Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    UClass* ShipClass = LoadClass<AJTSSpacecraftActor>(nullptr, TEXT("/Game/Space/Ships/TwinforkR1/BP_Twinfork_R1.BP_Twinfork_R1_C"));
    Fixture.Ship = Fixture.World->SpawnActor<AJTSSpacecraftActor>(ShipClass,FVector(0,0,600000),FRotator::ZeroRotator,Spawn);
    if (!TestNotNull(TEXT("Actual gameplay spacecraft exists"),Fixture.Ship)) return false;
    Fixture.Ship->DispatchBeginPlay();
    const FVector Centre(0,0,500000);
    const FRotator Rotation(-14.390991,-30.704788,-16.713849);
    auto* Surface=Fixture.World->SpawnActor<AStaticMeshActor>();
    Surface->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Surface->GetStaticMeshComponent()->SetStaticMesh(Mesh);
    const double Scale=220126.216724;
    const FVector Pivot=Mesh->GetBoundingBox().GetCenter()*Scale;
    Surface->SetActorLocationAndRotation(Centre-Rotation.RotateVector(Pivot),Rotation);
    Surface->SetActorScale3D(FVector(Scale));
    Surface->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
    Fixture.Planet->SetActorLocation(Centre);
    FindFProperty<FObjectProperty>(Fixture.Planet->GetClass(), TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Fixture.Planet,Surface);
    FindFProperty<FBoolProperty>(Fixture.Planet->GetClass(), TEXT("bFragmentedGameplaySurface"))->SetPropertyValue_InContainer(Fixture.Planet,true);
    auto* Geometry=Fixture.Planet->GetFragmentEnvelope(); Geometry->Data=Data; Geometry->GeometryRotation=Rotation;
    auto* Movement=Fixture.Ship->GetFlightMovementComponent(); auto* Envelope=Fixture.Ship->GetSurfaceEnvelopeComponent();
    int32 Passed=0;
    double MinimumHeight=DBL_MAX, MinimumTravel=DBL_MAX;
    for (int32 Part=0; Part<Data->Fragments.Num(); ++Part)
    {
        const auto& Hull=Data->Fragments[Part];
        double Largest=-1; FVector Point, Normal;
        for (int32 I=0; I+2<Hull.Triangles.Num(); I+=3)
        {
            const FVector A=Hull.Vertices[Hull.Triangles[I]],B=Hull.Vertices[Hull.Triangles[I+1]],C=Hull.Vertices[Hull.Triangles[I+2]];
            const FVector Cross=FVector::CrossProduct(B-A,C-A);
            if (Cross.SizeSquared()>Largest) { Largest=Cross.SizeSquared(); Point=(A+B+C)/3; Normal=Cross.GetSafeNormal(); }
        }
        Point=Centre+Rotation.RotateVector(Point); Normal=Rotation.RotateVector(Normal);
        FVector Forward, Right; Normal.FindBestAxisVectors(Forward,Right);
        Envelope->Reset(); Movement->StopMovementImmediately();
        Fixture.Ship->SetActorLocationAndRotation(Point+Normal*2200,FRotationMatrix::MakeFromXZ(Forward,Normal).ToQuat());
        FJTSSurfaceEnvelopeFrame Frame;
        bool bValid=Envelope->Evaluate(Fixture.Planet,Fixture.Ship->GetActorLocation(),Frame);
        // Some fragments touch. Project onto the union, not inside a neighbouring wrap.
        for (int32 I=0; bValid && I<12; ++I)
        {
            const double Height=FVector::DotProduct(Fixture.Ship->GetActorLocation()-Frame.Location,Frame.RadialUp);
            if (Height >= Envelope->Settings.HoverOffset-0.1) break;
            Fixture.Ship->SetActorLocation(Frame.Location+Frame.RadialUp*(Envelope->Settings.HoverOffset+1));
            bValid=Envelope->Evaluate(Fixture.Planet,Fixture.Ship->GetActorLocation(),Frame);
        }
        Fixture.Ship->SetFlightTargetPlanet(Fixture.Planet);
        Fixture.Manager->SetCurrentPlanet(Fixture.Planet); Fixture.Manager->SetTravelState(EJTSSpaceTravelState::Approach);
        Movement->SetMoveInput(Part%3==0 ? FVector2D(1,0) : FVector2D(0,Part%3==1 ? 1 : -1));
        Movement->SetVerticalInput(0); Movement->SetSteeringInput(FVector2D::ZeroVector);
        double Travel=0; FVector Previous=Fixture.Ship->GetActorLocation();
        for (int32 I=0; bValid && I<180; ++I)
        {
            Movement->TickComponent(1.0f/60,LEVELTICK_All,nullptr);
            const FVector Position=Fixture.Ship->GetActorLocation(); Travel+=FVector::Distance(Previous,Position); Previous=Position;
            if (Envelope->Evaluate(Fixture.Planet,Position,Frame))
            {
                const double Height=FVector::DotProduct(Position-Frame.Location,Frame.RadialUp);
                MinimumHeight=FMath::Min(MinimumHeight,Height);
                bValid &= Height >= -2;
            }
            bValid &= Fixture.Ship->CanOccupyLandingTransform(Fixture.Ship->GetActorTransform());
        }
        MinimumTravel=FMath::Min(MinimumTravel,Travel);
        const bool bPassed=bValid && Travel>1500;
        if (bPassed) ++Passed;
        else AddError(FString::Printf(TEXT("Fragment %d native flight failed: valid=%d path=%.2f"),Part,bValid,Travel));
    }
    AddInfo(FString::Printf(TEXT("Actual spacecraft on 67 fragments: passed=%d minHeight=%.2f minPath=%.2f"),Passed,MinimumHeight,MinimumTravel));
    TestEqual(TEXT("Forward/reverse/strafe stay outside all real fragments without sticking"),Passed,67);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSCelestialNavigationRegression,
	"JTS.Spacecraft.CelestialNavigation", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSCelestialNavigationRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	auto* State = Fixture.World->SpawnActor<AJTSGameState>();
	Fixture.World->SetGameState(State);
	State->LoadedCoordinateIds = {TEXT("Moon"), TEXT("Jupiter")};
	FindFProperty<FNameProperty>(Fixture.Planet->GetClass(), TEXT("PlanetId"))->SetPropertyValue_InContainer(Fixture.Planet, FName(TEXT("Moon")));
	auto* Background = Fixture.World->SpawnActor<AStaticMeshActor>();
	Background->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Background->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Background->SetActorLocation(FVector(50000, 0, 0));
	Background->SetActorScale3D(FVector(100));
	Background->SetActorEnableCollision(false);
	FArrayProperty* MembersProperty = FindFProperty<FArrayProperty>(Fixture.Planet->GetClass(), TEXT("CelestialBackgroundActors"));
	FScriptArrayHelper Members(MembersProperty, MembersProperty->ContainerPtrToValuePtr<void>(Fixture.Planet));
	CastFieldChecked<FObjectPropertyBase>(MembersProperty->Inner)->SetObjectPropertyValue(Members.GetRawPtr(Members.AddValue()), Background);
	FArrayProperty* MetadataProperty = FindFProperty<FArrayProperty>(Fixture.Planet->GetClass(), TEXT("BackgroundNavigation"));
	FScriptArrayHelper Metadata(MetadataProperty, MetadataProperty->ContainerPtrToValuePtr<void>(Fixture.Planet));
	auto* Entry = reinterpret_cast<FJTSCelestialBackgroundNavigation*>(Metadata.GetRawPtr(Metadata.AddValue()));
	Entry->Actor = Background;
	Entry->DisplayName = FText::FromString(TEXT("Visual primary"));
	Entry->CoordinateId = TEXT("Jupiter");
	Entry->LocalVisualRadius = 50;
	Entry->MarkerDistanceCentimeters = 120000;
	FindFProperty<FFloatProperty>(Fixture.Planet->GetClass(), TEXT("NavigationMarkerDistance"))
		->SetPropertyValue_InContainer(Fixture.Planet, 90000.0f);
	const auto Before = UJTSCelestialNavigationLibrary::GatherBodies(Fixture.Manager, Fixture.Ship);
	const auto* Contact = Before.FindByPredicate([&](const auto& Body) { return Body.VisualActor == Background; });
	TestNotNull(TEXT("Visual-only background remains available for occlusion"), Contact);
	if (!Contact) return false;
	TestNull(TEXT("Background has no gameplay anchor"), Contact->Planet.Get());
	TestFalse(TEXT("Scenery is excluded from the star chart by default"), Contact->bShowOnStarChart);
	TestFalse(TEXT("Scenery cannot acquire a screen marker by default"), Contact->bShowScreenMarker);
	const auto* Playable = Before.FindByPredicate([&](const auto& Body) { return Body.Planet == Fixture.Planet; });
	TestNotNull(TEXT("Gameplay planet retains navigation"), Playable);
	if (Playable)
	{
		TestTrue(TEXT("Gameplay planet stays on star chart"), Playable->bShowOnStarChart);
		TestTrue(TEXT("Gameplay planet retains screen markers"), Playable->bShowScreenMarker);
		TestEqual(TEXT("Level supplies a fixed trigger distance"), Playable->MarkerDistanceCentimeters, 90000.0f);
		TestEqual(TEXT("Trigger range measures from the shared ship"), Playable->ShipDistanceCentimeters,
			float(FVector::Distance(Fixture.Ship->GetActorLocation(), Playable->Center)));
	}
	TestTrue(TEXT("Metadata carries authored name"), Contact->DisplayName.EqualTo(Entry->DisplayName));
	TestTrue(TEXT("Contact follows mesh scale"), FMath::IsNearlyEqual(Contact->VisualRadius, 5000.0f));
	const FVector ActorLocationBefore = Background->GetActorLocation();
	Background->SetActorScale3D(FVector(25));
	Background->SetActorHiddenInGame(true);
	Entry->bShowOnStarChart = true;
	Entry->bShowScreenMarker = true;
	const auto After = UJTSCelestialNavigationLibrary::GatherBodies(Fixture.Manager, Fixture.Ship);
	const auto* Changed = After.FindByPredicate([&](const auto& Body) { return Body.VisualActor == Background; });
	TestNotNull(TEXT("Hidden body remains in the read-only snapshot"), Changed);
	if (!Changed) return false;
	TestTrue(TEXT("Level may explicitly opt a background into star chart"), Changed->bShowOnStarChart);
	TestTrue(TEXT("Level may explicitly opt a background into markers"), Changed->bShowScreenMarker);
	TestEqual(TEXT("Opted-in background carries its authored trigger distance"), Changed->MarkerDistanceCentimeters, 120000.0f);
	TestFalse(TEXT("Foreign hidden sky cannot acquire screen marker"), Changed->bVisible);
	TestTrue(TEXT("Marker radius uses current presentation scale"), FMath::IsNearlyEqual(Changed->VisualRadius, 1250.0f));
	TestTrue(TEXT("Navigation query leaves actor transform unchanged"), Background->GetActorLocation().Equals(ActorLocationBefore));
	TestFalse(TEXT("Navigation never enables background collision"), Background->GetActorEnableCollision());
	TArray<AJTSPlanetAnchor*> Registered;
	Fixture.Manager->GetRegisteredPlanets(Registered);
	TestEqual(TEXT("Navigation does not register a background planet"), Registered.Num(), 1);
	FindFProperty<FBoolProperty>(Fixture.Planet->GetClass(), TEXT("bShowOnStarChart"))
		->SetPropertyValue_InContainer(Fixture.Planet, false);
	FindFProperty<FBoolProperty>(Fixture.Planet->GetClass(), TEXT("bShowScreenMarker"))
		->SetPropertyValue_InContainer(Fixture.Planet, false);
	const auto Uncharted = UJTSCelestialNavigationLibrary::GatherBodies(Fixture.Manager, Fixture.Ship);
	const auto* UnchartedPlanet = Uncharted.FindByPredicate([&](const auto& Body) { return Body.Planet == Fixture.Planet; });
	TestNotNull(TEXT("An uncharted gameplay body remains available for physical occlusion"), UnchartedPlanet);
	if (!UnchartedPlanet) return false;
	TestFalse(TEXT("A level can exclude a landable planet from the star chart"), UnchartedPlanet->bShowOnStarChart);
	TestFalse(TEXT("A landable planet can suppress its screen marker"), UnchartedPlanet->bShowScreenMarker);
	TestFalse(TEXT("Close range cannot reveal an uncharted planet marker"), UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(*UnchartedPlanet));
	Fixture.Manager->GetRegisteredPlanets(Registered);
	TestTrue(TEXT("Navigation discovery does not unregister the physical planet"), Registered.Contains(Fixture.Planet));

	FJTSCelestialNavigationBody Disk;
	Disk.VisualActor = Background;
	Disk.Center = FVector(0, 0, 10000);
	Disk.VisualRadius = 500;
	Disk.bVisible = true;
	Disk.MarkerDistanceCentimeters = 12000;
	Disk.ShipDistanceCentimeters = 11000;
	TestTrue(TEXT("Shared ship inside fixed range enables all occupant views"), UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(Disk));
	const FMatrix Projection = FReversedZPerspectiveMatrix(PI / 4.0, 1920.0, 1080.0, 10.0);
	const FIntRect Rect(0, 0, 1920, 1080);
	FBox2D Bounds;
	TestTrue(TEXT("Visible sphere projects"), UJTSCelestialNavigationLibrary::ProjectBody(Disk, FVector::ZeroVector, Projection, Rect, Bounds));
	TestTrue(TEXT("Small projected disk remains measurable"), Bounds.GetSize().Y / 1080.0 < 0.1);
	const FMatrix WideProjection = FReversedZPerspectiveMatrix(PI / 2.5, 1920.0, 1080.0, 10.0);
	TestTrue(TEXT("Wide FOV also projects"), UJTSCelestialNavigationLibrary::ProjectBody(Disk, FVector::ZeroVector, WideProjection, Rect, Bounds));
	TestTrue(TEXT("Wide-FOV disk can be smaller than five percent"), Bounds.GetSize().Y / 1080.0 < 0.05);
	TestTrue(TEXT("Small camera projection does not cancel distance eligibility"), UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(Disk));
	Disk.VisualRadius = 600;
	TestTrue(TEXT("Larger sphere projects"), UJTSCelestialNavigationLibrary::ProjectBody(Disk, FVector::ZeroVector, Projection, Rect, Bounds));
	TestTrue(TEXT("Projection still follows current visual radius"), Bounds.GetSize().Y / 1080.0 > 0.1);
	Disk.ShipDistanceCentimeters = 12000;
	TestTrue(TEXT("Fixed trigger boundary is inclusive"), UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(Disk));
	Disk.ShipDistanceCentimeters = 12001;
	TestFalse(TEXT("Outside range never triggers despite a large projection"), UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(Disk));
	Disk.ShipDistanceCentimeters = 11000;
	Disk.bShowScreenMarker = false;
	TestFalse(TEXT("Background exclusion wins even within trigger distance"), UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(Disk));
	Disk.bShowScreenMarker = true;
	TestFalse(TEXT("Another player's backwards view has no marker"), UJTSCelestialNavigationLibrary::ProjectBody(
		Disk, FVector::ZeroVector, FRotationMatrix(FRotator(0, 180, 180)) * Projection, Rect, Bounds));
	Disk.Center = FVector(0, 0, -10000);
	TestFalse(TEXT("Behind-camera body is rejected"), UJTSCelestialNavigationLibrary::ProjectBody(Disk, FVector::ZeroVector, Projection, Rect, Bounds));
	Disk.Center = FVector(0, 0, 10000);
	FJTSCelestialNavigationBody Occluder;
	Occluder.VisualActor = Fixture.Planet;
	Occluder.Center = FVector(0, 0, 5000);
	Occluder.VisualRadius = 1000;
	Occluder.bVisible = true;
	TestTrue(TEXT("Nearer planet occludes remote marker"), UJTSCelestialNavigationLibrary::IsOccluded(Disk, FVector::ZeroVector, {Disk, Occluder}));
	Occluder.Center.X = 5000;
	TestFalse(TEXT("Clear sightline retains marker"), UJTSCelestialNavigationLibrary::IsOccluded(Disk, FVector::ZeroVector, {Disk, Occluder}));
	auto* MarkerWidget = NewObject<UJTSCelestialMarkerWidget>();
	MarkerWidget->Markers.AddDefaulted();
	MarkerWidget->UpdateMarkers(nullptr, Before, false);
	TestTrue(TEXT("Surface handoff clears existing screen markers"), MarkerWidget->Markers.IsEmpty());
	return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSIndependentCompressedSpaceRegression,
    "JTS.Spacecraft.IndependentCompressedSpace", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSIndependentCompressedSpaceRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* Moon = F.AddFlightPlanet(TEXT("LocalMoon"), FVector(500000,0,0));
    auto* Destination = F.AddFlightPlanet(TEXT("Destination"), FVector(2300000,200000,0));
    auto* Primary = F.World->SpawnActor<AStaticMeshActor>();
    Primary->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Primary->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Primary->SetActorLocation(FVector(1800000,0,0));
    Primary->SetActorScale3D(FVector(100));
    Primary->SetActorEnableCollision(false);
    auto* C = F.Manager->CompressedSpace.Get();
    C->NearAltitudeCentimeters = PhysicalAltitudeAtNavigationKilometers(14);
    auto Add = [&](AActor* Actor, FVector Nav, double Radius)
    {
        FJTSCompressedCelestialBody B; B.Actor=Actor; B.NavigationPositionKilometers=Nav; B.RadiusKilometers=Radius;
        C->Bodies.Add(B);
        if (auto* P = Cast<AJTSPlanetAnchor>(Actor))
            P->GetGameplaySurfaceActor()->FindComponentByClass<UStaticMeshComponent>()->SetMobility(EComponentMobility::Movable);
    };
    Add(F.Planet,FVector::ZeroVector,6371);
    Add(Moon,FVector(384400,0,0),1737.4);
    Add(Primary,FVector(78340000,0,0),3390);
    Add(Destination,FVector(78351729.5,20316.1,0),6.2);
    C->CaptureAuthoredBodies();
    TestTrue(TEXT("Local route retains astronomical separation"),FMath::IsNearlyEqual(C->RouteKilometers(F.Planet,Moon),384400.0,0.01));
    TestTrue(TEXT("No companion shares a near-flight bubble"),!F.Manager->SharesLocalSky(F.Planet,Moon));
    TestNull(TEXT("Open corridor belongs to no planet"),C->ContainingPlanet(FVector(250000,0,0)));
    bool Monotonic=true, Stable=true, FullNear=true, Handoff=true;
    double MaxIntegrationError=0;
    for (AJTSPlanetAnchor* Target : {F.Planet,Moon,Destination})
    {
        const FVector Direction=(Primary->GetActorLocation()-Target->GetPlanetCenter()).GetSafeNormal();
        double LastRange=-1, LastAngle=UE_DOUBLE_BIG_NUMBER;
        for (int32 I=0;I<=1000;++I)
        {
            const double D=C->BubbleRadius(Target)+I*750.0;
            const FVector P=Target->GetPlanetCenter()+Direction*D;
            const double Range=C->RangeCentimeters(P,Target);
            const double Angle=C->AuthoredRadius(Target)*C->VisualScale(P,Target)/D;
            Monotonic &= Range+1.0>=LastRange && Angle<=LastAngle+1.e-9;
            LastRange=Range; LastAngle=Angle;
            F.Ship->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
            F.Manager->UpdateCelestialPresentation(F.Ship);
            Stable &= !Target->IsHidden() && Target->GetPlanetCenter().Equals(Target->GetActorLocation(),0.001);
            Stable &= FMath::IsNearlyEqual(double(Target->GetVisualRadius()),
                C->AuthoredRadius(Target)*C->VisualScale(P,Target), 0.001);
        }
        const FVector Inside=Target->GetPlanetCenter()+Direction*(C->BubbleRadius(Target)-1);
        FullNear &= FMath::IsNearlyEqual(C->VisualScale(Inside,Target),1.0);
        Handoff &= C->ContainingPlanet(Inside)==Target && C->ContainingPlanet(Target->GetPlanetCenter()+Direction*(C->BubbleRadius(Target)+1))!=Target;
        // Integrate the displayed vector velocity over real elapsed time, independently of route range.
        const FVector Start=Target->GetPlanetCenter()+Direction*(C->BubbleRadius(Target)+100);
        const FVector V=Direction*4200;
        const double Dt=0.02;
        FVector Integrated=FVector::ZeroVector;
        constexpr int32 Steps=10000;
        for(int32 I=0;I<Steps;++I) Integrated+=C->NavigationVelocity(Start+V*((I+0.5)*Dt),V)*Dt/100000.0;
        const FVector Expected=C->NavigationPosition(Start+V*(Steps*Dt))-C->NavigationPosition(Start);
        MaxIntegrationError=FMath::Max(MaxIntegrationError,(Integrated-Expected).Size()/FMath::Max(1.0,Expected.Size()));
    }
    TestTrue(TEXT("Whole approach: range decreases and disk grows continuously"),Monotonic);
    TestTrue(TEXT("No reference swap hides or moves the target"),Stable);
    TestTrue(TEXT("Full geometry before entering each own bubble"),FullNear);
    TestTrue(TEXT("Every planet acquires and releases only its own shell"),Handoff);
    bool ObliqueApproach=true;
    for (AJTSPlanetAnchor* Origin : {F.Planet,Moon,Destination})
        for (AJTSPlanetAnchor* Target : {F.Planet,Moon,Destination})
        {
            if (Origin==Target) continue;
            const FVector Start=Origin->GetPlanetCenter()+FVector(2,3,4).GetSafeNormal()*(C->BubbleRadius(Origin)+5000);
            const FVector End=Target->GetPlanetCenter()+(Start-Target->GetPlanetCenter()).GetSafeNormal()*(C->BubbleRadius(Target)-100);
            double LastRange=UE_DOUBLE_BIG_NUMBER, LastAngle=0;
            for(int32 I=0;I<=2000;++I)
            {
                const FVector P=FMath::Lerp(Start,End,I/2000.0);
                const double R=C->RangeCentimeters(P,Target);
                const double A=C->AuthoredRadius(Target)*C->VisualScale(P,Target)/FVector::Distance(P,Target->GetPlanetCenter());
                ObliqueApproach &= R<=LastRange+1.0 && A+1.e-12>=LastAngle;
                LastRange=R; LastAngle=A;
            }
        }
    TestTrue(TEXT("Oblique departures and return flights never increase target range or shrink its disk"),ObliqueApproach);
    TestTrue(TEXT("Displayed velocity integrates to navigation journey within 0.1 percent"),MaxIntegrationError<0.001);
    TestFalse(TEXT("Presentation never gives scenery collision"),Primary->GetActorEnableCollision());
    FindFProperty<FFloatProperty>(Destination->GetClass(), TEXT("NavigationMarkerRangeKilometers"))
        ->SetPropertyValue_InContainer(Destination, float(C->DisplayRadiusKilometers(Destination)*16.0/9.0/0.05));
    for (const FVector Direction : {FVector(1,0,0),FVector(2,3,4).GetSafeNormal(),FVector(-2,-1,-3).GetSafeNormal()})
    {
        const double Gate=Destination->GetNavigationMarkerRangeKilometers();
        double Low=C->BubbleRadius(Destination), High=1000000;
        for(int32 I=0;I<70;++I)
        {
            const double D=(Low+High)*0.5;
            const FVector P=Destination->GetPlanetCenter()+Direction*D;
            const double Range=FVector::Distance(C->NavigationPosition(P),C->NavigationPosition(Destination->GetPlanetCenter()));
            if(Range<Gate*0.9) Low=D; else High=D;
        }
        F.Ship->SetActorLocation(Destination->GetPlanetCenter()+Direction*((Low+High)*0.5),false,nullptr,ETeleportType::TeleportPhysics);
        F.Manager->UpdateCelestialPresentation(F.Ship);
        const auto Bodies=UJTSCelestialNavigationLibrary::GatherBodies(F.Manager,F.Ship);
        const auto* Body=Bodies.FindByPredicate([&](const auto& B){return B.Planet==Destination;});
        TestTrue(TEXT("Fixed simulated-distance gate applies from every approach direction"),Body && UJTSCelestialNavigationLibrary::IsWithinMarkerDistance(*Body));
        if(Body) TestTrue(TEXT("Close marker entries keep a bounded continuous presentation"),
            Body->VisualRadius>0 && Body->VisualRadius<=C->AuthoredRadius(Destination)+.001);
        const FVector Far=Destination->GetPlanetCenter()+Direction*10000000;
        const double FarRange=FVector::Distance(C->NavigationPosition(Far),C->NavigationPosition(Destination->GetPlanetCenter()));
        TestTrue(TEXT("Distant astronomical calibration is exact in every world direction"),FMath::IsNearlyEqual(
            C->AuthoredRadius(Destination)*C->VisualScale(Far,Destination)/10000000,
            C->DisplayRadiusKilometers(Destination)/FarRange,1e-9));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSCoherentCelestialSystemRegression,
    "JTS.Spacecraft.CoherentCelestialSystem", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSCoherentCelestialSystemRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* C = F.Manager->CompressedSpace.Get();
    const FVector Center(5000000,5000000,5000000);
    auto* Primary = F.World->SpawnActor<AStaticMeshActor>();
    Primary->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Primary->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Primary->SetActorLocation(Center);
    Primary->SetActorScale3D(FVector(3400));
    Primary->SetActorEnableCollision(false);
    auto* First = F.AddFlightPlanet(TEXT("FirstSatellite"),Center+FVector(340000,225000,231600));
    auto* Second = F.AddFlightPlanet(TEXT("SecondSatellite"),Center+FVector(425000,1050000,304440));
    for (auto* P : {F.Planet,First,Second})
        P->GetGameplaySurfaceActor()->FindComponentByClass<UStaticMeshComponent>()->SetMobility(EComponentMobility::Movable);
    auto Add = [&](AActor* Actor, FVector Navigation, double Radius, FName Group)
    {
        FJTSCompressedCelestialBody Body;
        Body.Actor=Actor; Body.NavigationPositionKilometers=Navigation;
        Body.RadiusKilometers=Radius; Body.PresentationGroup=Group;
        C->Bodies.Add(Body);
    };
    const FVector Nav(10000000,10000000,10000000);
    Add(F.Planet,FVector::ZeroVector,6000,NAME_None);
    Add(Primary,Nav,3390,TEXT("LocalSystem"));
    Add(First,Nav+FVector(6800,4500,4632),11,TEXT("LocalSystem"));
    Add(Second,Nav+FVector(8500,21000,6088.8),6,TEXT("LocalSystem"));
    C->CaptureAuthoredBodies();
    const FVector GroupCenter=C->AuthoredCenter(Primary);
    const FVector FirstCenter=First->GetPlanetCenter(), SecondCenter=Second->GetPlanetCenter();
    const FVector Start=FirstCenter+FVector(0,0,C->BubbleRadius(First)+5000);
    const FVector End=SecondCenter+FVector(0,0,C->BubbleRadius(Second)+5000);
    bool NaturalPerspective=true, LocalGeometry=true, Visible=true;
    for (int32 I=0; I<=300; ++I)
    {
        const FVector P=FMath::Lerp(Start,End,I/300.0);
        F.Ship->SetActorLocation(P,false,nullptr,ETeleportType::TeleportPhysics);
        F.Manager->SetCurrentPlanet(I<150 ? First : Second);
        F.Manager->UpdateCelestialPresentation(F.Ship);
        for (AActor* Actor : {static_cast<AActor*>(Primary),static_cast<AActor*>(First),static_cast<AActor*>(Second)})
        {
            const double Radius=C->AuthoredRadius(Actor);
            const double Distance=FVector::Distance(P,C->AuthoredCenter(Actor));
            const double Expected=2*FMath::Asin(Radius/Distance);
            NaturalPerspective &= FMath::IsNearlyEqual(C->ApparentDiameterRadians(P,Actor),Expected,1.e-10);
            LocalGeometry &= C->VisualScale(P,Actor)==1 && C->PresentationCenter(P,Actor).Equals(C->AuthoredCenter(Actor),1.e-7);
            Visible &= !Actor->IsHidden();
        }
    }
    TestTrue(TEXT("All three visible disks change only through geometric distance during local transfers"),NaturalPerspective);
    TestTrue(TEXT("A new near/reference planet never deflates its visible neighbours"),LocalGeometry);
    TestTrue(TEXT("Neighbouring primary and satellites remain rendered"),Visible);
    TestTrue(TEXT("First satellite retains its independent landing shell"),C->ContainingPlanet(FirstCenter)==First);
    TestTrue(TEXT("Second satellite retains its independent landing shell"),C->ContainingPlanet(SecondCenter)==Second);
    TestFalse(TEXT("The corridor does not become a shared landing bubble"),C->ContainingPlanet((FirstCenter+SecondCenter)*.5)!=nullptr);

    bool Congruent=true, Continuous=true, NoOpticalJump=true;
    for (const FVector Direction : {FVector(1,0,0),FVector(-1,-2,-3).GetSafeNormal(),FVector(2,3,4).GetSafeNormal()})
    {
        double LastScale=1;
        for (int32 I=0; I<=600; ++I)
        {
            const FVector P=GroupCenter+Direction*(200000+I*25000.0);
            const double Scale=C->VisualScale(P,Primary);
            C->ApplyPresentation(P);
            for (auto* Satellite : {First,Second})
            {
                const FVector Authored=C->AuthoredCenter(Satellite)-GroupCenter;
                const FVector Rendered=C->PresentationCenter(P,Satellite)-GroupCenter;
                Congruent &= FMath::IsNearlyEqual(C->VisualScale(P,Satellite),Scale,1.e-12)
                    && Rendered.Equals(Authored*Scale,1.e-7);
                const FVector Actual=Satellite->GetGameplaySurfaceActor()->GetActorLocation();
                if (Congruent && !Actual.Equals(C->PresentationCenter(P,Satellite),.001))
                    AddError(FString::Printf(TEXT("Rendered satellite diverged at sample %d, scale %.12g: actual %s, expected %s"),
                        I,Scale,*Actual.ToString(),*C->PresentationCenter(P,Satellite).ToString()));
                Congruent &= Actual.Equals(C->PresentationCenter(P,Satellite),.001);
            }
            Continuous &= Scale>0 && Scale<=1 && FMath::Abs(Scale-LastScale)<.02;
            LastScale=Scale;
            for (AActor* Actor : {static_cast<AActor*>(Primary),static_cast<AActor*>(First),static_cast<AActor*>(Second)})
                NoOpticalJump &= FMath::Abs(C->ApparentDiameterRadians(P+Direction,Actor)-C->ApparentDiameterRadians(P,Actor))<.00002;
        }
    }
    TestTrue(TEXT("Far presentation scales orbital offsets and all body radii as one congruent model"),Congruent);
    TestTrue(TEXT("Leaving the entire system blends continuously from full geometry to far space"),Continuous && NoOpticalJump);
    const FVector Far=GroupCenter+FVector(2,3,4).GetSafeNormal()*4000000;
    F.Ship->SetActorLocation(Far,false,nullptr,ETeleportType::TeleportPhysics);
    F.Manager->UpdateCelestialPresentation(F.Ship);
    const auto Bodies=UJTSCelestialNavigationLibrary::GatherBodies(F.Manager,F.Ship);
    const auto* Contact=Bodies.FindByPredicate([&](const auto& Body){return Body.Planet==First;});
    TestTrue(TEXT("Radar/marker geometry follows the rendered satellite"),Contact && Contact->Center.Equals(C->PresentationCenter(Far,First),.001));
    TestTrue(TEXT("Marker trigger distances retain the physical authored reference"),Contact && FMath::IsNearlyEqual(
        double(Contact->ShipDistanceCentimeters),FVector::Distance(Far,FirstCenter),1.0));
    TestTrue(TEXT("Gravity anchors remain fixed while far visuals move"),First->GetPlanetCenter().Equals(FirstCenter) && Second->GetPlanetCenter().Equals(SecondCenter));
    TestFalse(TEXT("A scaled distant surface cannot collide"),First->GetGameplaySurfaceActor()->GetActorEnableCollision());
    C->RestorePresentation();
    TestTrue(TEXT("Stopping presentation restores the real collision surface position"),First->GetGameplaySurfaceActor()->GetActorLocation().Equals(FirstCenter,.001));
    TestTrue(TEXT("Stopping presentation restores authored gameplay collision"),First->GetGameplaySurfaceActor()->GetActorEnableCollision());
    TestFalse(TEXT("A background primary never acquires collision"),Primary->GetActorEnableCollision());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSAntiGravityCruiseRegression,
    "JTS.Spacecraft.AntiGravityCruise", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSAntiGravityCruiseRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* Destination=F.AddFlightPlanet(TEXT("Destination"),FVector(500000,0,0));
    auto* C=F.Manager->CompressedSpace.Get();
    for (auto* P : {F.Planet,Destination})
    {
        P->GetGameplaySurfaceActor()->FindComponentByClass<UStaticMeshComponent>()->SetMobility(EComponentMobility::Movable);
        FJTSCompressedCelestialBody B; B.Actor=P;
        B.NavigationPositionKilometers=P==F.Planet ? FVector::ZeroVector : FVector(384400,0,0);
        B.RadiusKilometers=100;
        C->Bodies.Add(B);
    }
    C->CaptureAuthoredBodies();
    auto* M=F.Ship->GetFlightMovementComponent();
    auto Stats=M->GetEffectiveStats();
    Stats.MaxMoveSpeed=1000; Stats.LiftSpeed=800;
    Stats.CruiseSpeedMultiplier=100; Stats.bInstantVelocityResponse=true;
    // Isolate the drive's unattenuated step response; the approach envelope has its own regression.
    Stats.CruiseApproachExponent=0;
    M->SetEffectiveStats(Stats);
    F.Ship->ActivateFlightCameraThirdPerson();
    auto CheckCameraPivot = [this, &F](const TCHAR* Phase)
    {
        auto* Boom=F.Ship->GetFlightCameraBoom();
        Boom->TickComponent(1.f/60,LEVELTICK_All,nullptr);
        const auto* Camera=F.Ship->GetFlightCamera();
        const FVector Pivot=Camera->GetComponentLocation()+Camera->GetForwardVector()*Boom->TargetArmLength
            -Camera->GetComponentQuat().RotateVector(Boom->SocketOffset);
        TestTrue(*FString::Printf(TEXT("Camera pivot stays on the hull during %s"),Phase),
            Pivot.Equals(Boom->GetComponentLocation()+Boom->TargetOffset,0.01));
    };
    F.Ship->InitializeForPlanetArrival(F.Planet);
    F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
    F.Ship->SetActorRotation(FQuat::Identity);
    const double R=C->BubbleRadius(F.Planet);
    F.Ship->SetActorLocation(FVector(R-50,0,0));
    M->SetMoveInput(FVector2D(0,1));
    M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Near drive reaches commanded velocity in one frame"),FMath::IsNearlyEqual(M->Velocity.Size(),1000.0,0.1));
    CheckCameraPivot(TEXT("near flight"));
    F.Ship->SetActorLocation(FVector(R+5,0,0));
    M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Cruise is a hundredfold step, with no acceleration ramp"),FMath::IsNearlyEqual(M->Velocity.Size(),100000.0,0.1));
    CheckCameraPivot(TEXT("instant cruise engagement"));
    M->SetBoosting(true);
    M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Boost applies on top of cruise"),FMath::IsNearlyEqual(M->Velocity.Size(),100000.0*Stats.BoostMultiplier,0.1));
    CheckCameraPivot(TEXT("boost"));
    M->SetMoveInput(FVector2D::ZeroVector);
    const FVector Stop=F.Ship->GetActorLocation();
    M->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Releasing thrust stops in one authoritative frame"),M->Velocity.IsNearlyZero() && F.Ship->GetActorLocation().Equals(Stop,.01));
    CheckCameraPivot(TEXT("immediate stop"));
    M->SetBoosting(false);
    M->SetMoveInput(FVector2D(0,-1));
    M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Reverse also uses cruise scale"),M->Velocity.X < -Stats.ReverseSpeed*99);
    CheckCameraPivot(TEXT("reverse"));
    M->SetMoveInput(FVector2D(0,1));
    F.Ship->SetFlightTargetPlanet(nullptr);
    F.Ship->SetActorLocation(Destination->GetPlanetCenter()-FVector(C->BubbleRadius(Destination)+50,0,0));
    // A single long frame would cross the entire bubble. Entry must consume only
    // the cruise portion, then immediately restore near velocity and target state.
    M->TickComponent(.7f,LEVELTICK_All,nullptr);
    TestEqual(TEXT("Fast arrival acquires the correct independent bubble"),C->ContainingPlanet(F.Ship->GetActorLocation()),Destination);
    TestEqual(TEXT("Arrival updates the shared planet state"),F.Manager->GetCurrentPlanet(),Destination);
    TestTrue(TEXT("Arrival cannot tunnel beyond the near-shell boundary"),FMath::IsNearlyEqual(
        FVector::Distance(F.Ship->GetActorLocation(),Destination->GetPlanetCenter()),C->BubbleRadius(Destination)-2,0.1));
    TestTrue(TEXT("Entry drops to near velocity in the same frame"),FMath::IsNearlyEqual(M->Velocity.Size(),1000.0,0.1));
    CheckCameraPivot(TEXT("long-frame near bubble entry"));
    FVector Entry;
    TestTrue(TEXT("Segment query detects a bubble even when both endpoints are outside"),C->ClipAtFirstBubbleEntry(FVector(-1000000,0,0),FVector(1000000,0,0),Entry));
    TestEqual(TEXT("Crossing several planets chooses the first entry"),C->ContainingPlanet(Entry),F.Planet);
    TestFalse(TEXT("A tangent-free pass does not invent a near bubble"),C->ClipAtFirstBubbleEntry(FVector(-1000000,100000,0),FVector(1000000,100000,0),Entry));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSPlanetAdaptiveFlightRegression,
    "JTS.Spacecraft.PlanetAdaptiveFlight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSPlanetAdaptiveFlightRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* Large = F.AddFlightPlanet(TEXT("Large"), FVector(1000000,0,0));
    auto* C = F.Manager->CompressedSpace.Get();
    for (auto* Planet : {F.Planet, Large})
    {
        auto* Visual = Planet->GetGameplaySurfaceActor();
        Visual->FindComponentByClass<UStaticMeshComponent>()->SetMobility(EComponentMobility::Movable);
        if (Planet == Large) Visual->SetActorScale3D(FVector(1800));
        FindFProperty<FFloatProperty>(Planet->GetClass(), TEXT("NearFlightReferenceRadius"))->SetPropertyValue_InContainer(Planet,10000);
        FindFProperty<FFloatProperty>(Planet->GetClass(), TEXT("NavigationMarkerRangeKilometers"))->SetPropertyValue_InContainer(Planet,50000);
        FJTSCompressedCelestialBody Body; Body.Actor=Planet;
        Body.NavigationPositionKilometers=Planet==Large ? FVector(384400,0,0) : FVector::ZeroVector;
        C->Bodies.Add(Body);
    }
    C->CaptureAuthoredBodies();
    TestEqual(TEXT("Small reference body keeps its existing handling"),F.Planet->GetNearFlightSpeedMultiplier(C->AuthoredRadius(F.Planet)),1.0);
    TestTrue(TEXT("Ninefold size produces threefold rather than ninefold speed"),FMath::IsNearlyEqual(Large->GetNearFlightSpeedMultiplier(C->AuthoredRadius(Large)),3.0));
    TestEqual(TEXT("Very large bodies respect the authored cap"),Large->GetNearFlightSpeedMultiplier(1.e12),3.0);

    auto* M=F.Ship->GetFlightMovementComponent(); auto Stats=M->GetEffectiveStats();
    Stats.MaxMoveSpeed=1000; Stats.LiftSpeed=800; Stats.CruiseSpeedMultiplier=100;
    Stats.bInstantVelocityResponse=true; M->SetEffectiveStats(Stats);
    F.Ship->InitializeForPlanetArrival(Large); F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
    F.Ship->SetActorRotation(FQuat::Identity);
    const FVector Near=Large->GetPlanetCenter()+FVector::UpVector*(C->BubbleRadius(Large)-1000);
    F.Ship->SetActorLocation(Near); M->SetMoveInput(FVector2D(0,1));
    M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Server displacement uses adapted normal speed"),FMath::IsNearlyEqual(FVector::Distance(F.Ship->GetActorLocation(),Near),50.0,0.1));
    M->SetBoosting(true); M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Shift retains the ship boost on top of planet adaptation"),FMath::IsNearlyEqual(M->Velocity.Size(),3000.0*Stats.BoostMultiplier,0.1));
    M->SetBoosting(false); M->SetMoveInput(FVector2D(1,0)); M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Strafe uses the same local scale"),FMath::IsNearlyEqual(M->Velocity.Size(),3.0*Stats.StrafeSpeed,0.1));
    M->SetMoveInput(FVector2D(0,-1)); M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Reverse uses the same local scale"),FMath::IsNearlyEqual(M->Velocity.Size(),3.0*Stats.ReverseSpeed,0.1));
    M->SetMoveInput(FVector2D::ZeroVector); M->SetVerticalInput(1); M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Vertical thrust uses the same local scale"),FMath::IsNearlyEqual(M->Velocity.Size(),2400.0,0.1));
    M->SetVerticalInput(0); const FVector Stop=F.Ship->GetActorLocation(); M->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Adaptation does not weaken immediate release-to-stop"),M->Velocity.IsNearlyZero() && F.Ship->GetActorLocation().Equals(Stop,0.01));

    const FVector Outside=Large->GetPlanetCenter()+FVector::UpVector*(C->BubbleRadius(Large)+1);
    const FVector Command=-FVector::UpVector*1000;
    const double Multiplier=C->CruiseApproachMultiplier(Outside,Command,100,3,4);
    TestTrue(TEXT("Approach joins adapted physical near speed without a NAV crawl or boundary jump"),
        FMath::IsNearlyEqual(Multiplier,3.0,0.001));
    const FVector CompressedTail=Outside+FVector::UpVector*(C->AuthoredRadius(Large)*.02);
    TestTrue(TEXT("A steep coordinate band cannot lower actual speed below adapted handling"),
        C->CruiseApproachMultiplier(CompressedTail,Command,100,3,4)>=3.0);
    F.Ship->SetActorLocation(Outside); F.Ship->SetActorRotation(FRotationMatrix::MakeFromX(-FVector::UpVector).ToQuat());
    M->SetMoveInput(FVector2D(0,1)); M->TickComponent(.2f,LEVELTICK_All,nullptr);
    TestEqual(TEXT("Long arrival frame captures the destination"),C->ContainingPlanet(F.Ship->GetActorLocation()),Large);
    TestTrue(TEXT("Crossing frame already uses destination near speed"),FMath::IsNearlyEqual(M->Velocity.Size(),3000.0,0.1));
    const FVector Far=Large->GetPlanetCenter()+FVector::UpVector*1000000;
    C->ApplyPresentation(Far);
    TestTrue(TEXT("Distant visual shrink cannot change authored handling scale"),FMath::IsNearlyEqual(Large->GetNearFlightSpeedMultiplier(C->AuthoredRadius(Large)),3.0));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFragmentNavigationBoundsRegression,
    "JTS.Spacecraft.FragmentNavigationBounds", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFragmentNavigationBoundsRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    FindFProperty<FBoolProperty>(F.Planet->GetClass(),TEXT("bFragmentedGameplaySurface"))->SetPropertyValue_InContainer(F.Planet,true);
    auto* Envelope=F.Planet->GetFragmentEnvelope();
    Envelope->Data=NewObject<UJTSFragmentEnvelopeData>(Envelope);
    auto& Hull=Envelope->Data->Fragments.AddDefaulted_GetRef();
    for (double X : {-400.0,400.0}) for (double Y : {-100.0,100.0}) for (double Z : {-100.0,100.0}) Hull.Vertices.Add(FVector(X,Y,Z));
    FJTSCelestialNavigationBody Body; Body.Planet=F.Planet; Body.Center=FVector(0,0,10000); Body.VisualRadius=1000; Body.bVisible=true;
    const FMatrix Projection=FReversedZPerspectiveMatrix(PI/4.0,1920.0,1080.0,10.0);
    const FIntRect Rect(0,0,1920,1080); FBox2D Bounds, Scaled, Rotated;
    TestTrue(TEXT("Fragment hull projects without an enclosing sphere"),UJTSCelestialNavigationLibrary::ProjectBody(Body,FVector::ZeroVector,Projection,Rect,Bounds));
    TestTrue(TEXT("Frame follows the elongated debris silhouette"),FMath::IsNearlyEqual(Bounds.GetSize().X/Bounds.GetSize().Y,4.0,0.001));
    TestTrue(TEXT("Actor bounds padding cannot inflate the fragment frame"),Bounds.GetSize().Y<30);
    Body.FragmentPresentationScale=.25;
    TestTrue(TEXT("Compressed fragments still project"),UJTSCelestialNavigationLibrary::ProjectBody(Body,FVector::ZeroVector,Projection,Rect,Scaled));
    TestTrue(TEXT("Frame shrinks with the rendered fragments"),FMath::IsNearlyEqual(Scaled.GetSize().Y/Bounds.GetSize().Y,.25,.003));
    Envelope->GeometryRotation=FRotator(0,90,0); Body.FragmentPresentationScale=1;
    TestTrue(TEXT("Rotated fragment hull projects"),UJTSCelestialNavigationLibrary::ProjectBody(Body,FVector::ZeroVector,Projection,Rect,Rotated));
    TestTrue(TEXT("Authored geometry rotation rotates the marker extent"),FMath::IsNearlyEqual(Rotated.GetSize().Y/Rotated.GetSize().X,4.0,.001));
    Body.Center.Z=-10000;
    TestFalse(TEXT("Fragments behind the viewer never leave a phantom frame"),UJTSCelestialNavigationLibrary::ProjectBody(Body,FVector::ZeroVector,Projection,Rect,Bounds));
    auto* C=F.Manager->CompressedSpace.Get(); FJTSCompressedCelestialBody Captured; Captured.Actor=F.Planet;
    C->Bodies.Add(Captured); C->CaptureAuthoredBodies();
    TestTrue(TEXT("Debris near region encloses actual vertices without inheriting the padded Actor AABB"),
        FMath::IsNearlyEqual(C->AuthoredRadius(F.Planet),FVector(400,100,100).Size(),.001));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSCruiseApproachRegression,
    "JTS.Spacecraft.CruiseApproachSlowdown", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSCruiseApproachRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* Destination=F.AddFlightPlanet(TEXT("Destination"),FVector(1000000,0,0));
    auto* C=F.Manager->CompressedSpace.Get();
    for(auto* P : {F.Planet,Destination})
    {
        P->GetGameplaySurfaceActor()->FindComponentByClass<UStaticMeshComponent>()->SetMobility(EComponentMobility::Movable);
        FJTSCompressedCelestialBody B; B.Actor=P;
        B.NavigationPositionKilometers=P==F.Planet ? FVector::ZeroVector : FVector(384400,0,0);
        B.FlightTransitionDistanceRadii=2;
        B.FlightAngularChangeDegreesPerSecond=0; B.FlightRelativeAngularChangePerSecond=0;
        C->Bodies.Add(B);
    }
    C->CaptureAuthoredBodies();
    const FVector Center=Destination->GetPlanetCenter(), Radial=-FVector::ForwardVector, Command=FVector::ForwardVector*1000;
    const double Inner=C->BubbleRadius(Destination);
    const double Width=C->FlightTransitionWidth(Destination);
    double Previous=1;
    for(int32 I=0;I<=200;++I)
    {
        const FVector P=Center+Radial*(Inner+Width*I/200.0);
        const double Speed=C->CruiseApproachMultiplier(P,Command,100,3,1);
        TestTrue(TEXT("Physical speed increases continuously on departure, bounded by near and cruise"),Speed>=Previous-1e-8 && Speed>=1-1e-8 && Speed<=100+1e-8);
        TestEqual(TEXT("Reversing flight uses the same joint positional field"),C->CruiseApproachMultiplier(P,-Command,100,3,1),Speed);
        TestEqual(TEXT("Tangential thrust does not switch the reference body"),C->CruiseApproachMultiplier(P,FVector::UpVector*1000,100,3,1),Speed);
        Previous=Speed;
    }
    TestTrue(TEXT("Near-shell boundary is continuous from both sides"),FMath::Abs(
        C->CruiseApproachMultiplier(Center+Radial*(Inner+1),Command,100,3,1)
        -C->CruiseApproachMultiplier(Center+Radial*(Inner-1),Command,100,3,1))<.001);
    const FVector Mid=Center+Radial*(Inner+Width*.5);
    const double Before=C->CruiseApproachMultiplier(Mid,Command,100,3,1);
    FindFProperty<FFloatProperty>(Destination->GetClass(),TEXT("NavigationMarkerRangeKilometers"))->SetPropertyValue_InContainer(Destination,1.e9f);
    TestEqual(TEXT("HUD marker tuning cannot stretch the flight slowdown"),C->CruiseApproachMultiplier(Mid,Command,100,3,1),Before);
    TestEqual(TEXT("A disabled envelope retains unattenuated outer cruise"),C->CruiseApproachMultiplier(Mid,Command,100,3,0),100.0);
    TestTrue(TEXT("Outer field boundary meets cruise without a jump"),FMath::Abs(C->CruiseApproachMultiplier(Center+Radial*(Inner+Width-1),Command,100,3,1)-100)<.001);

    auto* M=F.Ship->GetFlightMovementComponent(); auto Stats=M->GetEffectiveStats();
    Stats.MaxMoveSpeed=1000; Stats.CruiseSpeedMultiplier=100; Stats.CruiseApproachExponent=1; Stats.bInstantVelocityResponse=true;
    M->SetEffectiveStats(Stats); F.Ship->InitializeForPlanetArrival(F.Planet);
    F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight); F.Ship->SetActorRotation(FQuat::Identity);
    F.Ship->SetActorLocation(Mid); M->SetMoveInput(FVector2D(0,1));
    // Keep this displacement assertion within one integration step; longer frames
    // intentionally re-evaluate the changing field along the travelled segment.
    M->TickComponent(.0001f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("The field changes actual authoritative displacement"),FMath::IsNearlyEqual(FVector::Distance(F.Ship->GetActorLocation(),Mid),Before*.1,0.02));
    M->SetMoveInput(FVector2D::ZeroVector); M->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Blending retains immediate release-to-stop"),M->Velocity.IsNearlyZero());
    F.Ship->SetActorLocation(Center+Radial*(Inner+2)); M->SetMoveInput(FVector2D(0,1));
    M->TickComponent(.7f,LEVELTICK_All,nullptr);
    TestEqual(TEXT("A long frame still acquires the correct near shell"),C->ContainingPlanet(F.Ship->GetActorLocation()),Destination);
    TestTrue(TEXT("Crossing frame uses continuous local handling"),FMath::IsNearlyEqual(M->Velocity.Size(),1000.,.1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNearPlanetFlight, "JTS.Spacecraft.NearPlanetFlight",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSNearPlanetFlight::RunTest(const FString& Parameters)
{
	FShipTestWorld F;
	auto* Ship = F.Ship;
	if (!F.Park(FVector::UpVector)) return false;
	AJTSCharacter* Pilot = nullptr;
	F.AddPlayer(Pilot, true);
	if (!Ship->TryBoardPlayer(Pilot) || !Ship->BeginSurfaceTakeoff()) return false;
	Ship->SetFlightTargetPlanet(nullptr);
	Ship->SetFlightTargetPlanet(F.Planet);
	auto* M = Ship->GetFlightMovementComponent();
	auto* E = Ship->GetSurfaceEnvelopeComponent();
	auto Stats = M->GetEffectiveStats();
	Stats.bInstantVelocityResponse = true;
	Stats.CruiseSpeedMultiplier = 1.f;
	M->SetEffectiveStats(Stats);
	constexpr float Dt = 1.f / 60.f;
	auto Step = [&] { M->TickComponent(Dt, LEVELTICK_All, nullptr); };
	auto Reset = [&](double Height, double Pitch)
	{
		M->ClearInput();
		M->StopMovementImmediately();
		E->Reset();
		Ship->SetActorLocationAndRotation(FVector(0., 0., 10000. + Height), FRotator(Pitch, 0., 0.));
		M->SetMoveInput(FVector2D(0., 1.));
	};
	Reset(6400., -65.);
	M->SetBoosting(true);
	double Minimum = DBL_MAX, EarlyPitch = -90., MaxStep = 0.;
	bool bClear = true, bCaptured = false;
	for (int32 I = 0; I < 240; ++I)
	{
		const FQuat Before = Ship->GetActorQuat();
		Step();
		MaxStep = FMath::Max(MaxStep, FMath::RadiansToDegrees(Before.AngularDistance(Ship->GetActorQuat())));
		const FVector P = Ship->GetActorLocation();
		const FVector Up = F.Planet->GetRadialUpVector(P);
		float Altitude;
		if (F.Planet->GetAltitudeAboveSurface(P, Altitude))
			Minimum = FMath::Min(Minimum, double(Altitude - Ship->GetLandingCollisionClearance(Up)));
		bClear &= Ship->CanOccupyLandingTransform(Ship->GetActorTransform());
		if (E->IsFollowing()) { bCaptured = true; break; }
		EarlyPitch = FMath::RadiansToDegrees(FMath::Asin(Up.Dot(Ship->GetActorForwardVector())));
	}
	AddInfo(FString::Printf(TEXT("Dive pitchBeforeFollow=%.2f minClearance=%.1f maxStep=%.2f"), EarlyPitch, Minimum, MaxStep));
	TestTrue(TEXT("Boost dive levels early and captures without impact"), bClear && bCaptured && Minimum > 60. && Minimum < DBL_MAX
		&& EarlyPitch > -15. && MaxStep < 2.1 && !M->IsAssistedLanding());

	Reset(Ship->GetLandingCollisionClearanceForRotation(FQuat::Identity, FVector::UpVector) + 150., 0.);
	Step();
	const FVector Origin = Ship->GetActorLocation();
	auto* Wall = F.World->SpawnActor<AActor>();
	auto* Box = NewObject<UBoxComponent>(Wall);
	Wall->AddInstanceComponent(Box);
	Wall->SetRootComponent(Box);
	Box->SetBoxExtent(FVector(100., 5000., 1800.));
	Box->SetCollisionProfileName(TEXT("BlockAll"));
	Box->RegisterComponent();
	Wall->SetActorLocation(Origin + FVector(3200., 0., -400.));
	double Lift = 0., Slide = 0., Slowest = DBL_MAX;
	for (int32 I = 0; I < 150; ++I)
	{
		Step();
		const FVector D = Ship->GetActorLocation() - Origin;
		Lift = FMath::Max(Lift, D.Z);
		Slide = FMath::Max(Slide, FMath::Abs(D.Y));
		Slowest = FMath::Min(Slowest, double(M->GetCurrentSpeed()));
		bClear &= Ship->CanOccupyLandingTransform(Ship->GetActorTransform());
	}
	AddInfo(FString::Printf(TEXT("W wall lift=%.1f slide=%.1f progress=%.1f minSpeed=%.1f"), Lift, Slide, Ship->GetActorLocation().X - Origin.X, Slowest));
	TestTrue(TEXT("W clears a vertical wall with lateral escape and no stall"), bClear && Lift > 1400. && Slide > 50.
		&& Slowest > 100. && Ship->GetActorLocation().X - Origin.X > 4400.);

	// Force a real nose overlap. Keep pressing into it rather than reversing.
	Reset(Origin.Z - 10000., 0.);
	for (int32 I = 0; I < 330 && Ship->CanOccupyLandingTransform(Ship->GetActorTransform()); ++I)
		Ship->AddActorWorldOffset(FVector(10., 0., 0.));
	Ship->AddActorWorldOffset(FVector(45., 0., 0.));
	const FVector Embedded = Ship->GetActorLocation();
	TestFalse(TEXT("Hull starts embedded"), Ship->CanOccupyLandingTransform(Ship->GetActorTransform()));
	int32 Steps = 0;
	while (Steps < 60 && !Ship->CanOccupyLandingTransform(Ship->GetActorTransform())) { Step(); ++Steps; }
	AddInfo(FString::Printf(TEXT("Recovery steps=%d lift=%.1f speed=%.1f"), Steps, Ship->GetActorLocation().Z - Embedded.Z, M->GetCurrentSpeed()));
	TestTrue(TEXT("Separating lift with controllable momentum"), Steps < 60 && Ship->GetActorLocation().Z > Embedded.Z && M->GetCurrentSpeed() > 100.);
	Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	Reset(Origin.Z - 10000., 0.);
	Ship->ActivateFlightCameraThirdPerson();
	Ship->TickActor(2.f, LEVELTICK_All, Ship->PrimaryActorTick);
	double PeakCamera = 0., PeakHull = 0., PeakBank = 0., PeakRollError = 0.;
	bool bFollowed = false;
	for (int32 I = 0; I < 110; ++I)
	{
		const FQuat Before = Ship->GetActorQuat();
		const FQuat View = Ship->GetFlightCameraBoom()->GetComponentQuat();
		M->SetMoveInput(FVector2D(0., 1.));
		M->SetSteeringInput(I < 45 ? FVector2D(1., 0.) : FVector2D(0., .55));
		Step();
		Ship->TickActor(Dt, LEVELTICK_All, Ship->PrimaryActorTick);
		const FQuat After = Ship->GetActorQuat();
		const FQuat Camera = Ship->GetFlightCameraBoom()->GetComponentQuat();
		PeakCamera = FMath::Max(PeakCamera, FMath::RadiansToDegrees(View.AngularDistance(Camera)));
		PeakHull = FMath::Max(PeakHull, FMath::RadiansToDegrees(Before.AngularDistance(After)));
		PeakBank = FMath::Max(PeakBank, FMath::RadiansToDegrees(FMath::Abs(double(M->GetAutoBankRadians()))));
		PeakRollError = FMath::Max(PeakRollError, FMath::Abs((Camera.Inverse() * After).Rotator().Roll));
		bFollowed |= E->IsFollowing();
	}
	AddInfo(FString::Printf(TEXT("Departure peakCamera=%.2f peakHull=%.2f bank=%.2f rollError=%.4f"),
		PeakCamera, PeakHull, PeakBank, PeakRollError));
	TestTrue(TEXT("Pitch climb releases following continuously"), bFollowed && !E->IsFollowing() && PeakCamera < 3. && PeakHull < 3.);
	TestTrue(TEXT("Hull still banks into the turn"), PeakBank >= 4. && PeakBank <= 11.01);
	TestTrue(TEXT("Pilot camera rolls with the deck throughout the departure"), PeakRollError < .05);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFreeFlightResponse, "JTS.Spacecraft.FreeFlightResponse",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFreeFlightResponse::RunTest(const FString& Parameters)
{
	FShipTestWorld F;
	auto* Ship = F.Ship;
	if (!TestTrue(TEXT("Park"), F.Park(FVector::UpVector))) return false;
	AJTSCharacter* Driver = nullptr;
	auto* Pilot = CastChecked<AJTSPlayerController>(F.AddPlayer(Driver, true));
	AJTSCharacter* Crew = nullptr;
	auto* Passenger = CastChecked<AJTSPlayerController>(F.AddPlayer(Crew, true));
	if (!TestTrue(TEXT("Board"), Ship->TryBoardPlayer(Driver))
		|| !TestTrue(TEXT("Passenger boards"), Ship->TryBoardPlayer(Crew))
		|| !TestTrue(TEXT("Take off"), Ship->BeginSurfaceTakeoff())) return false;
	// This isolated world has no ULocalPlayer. Run the real POV update instead of waiting
	// for a client camera packet and reusing last frame's orbit as the chase camera.
	Pilot->PlayerCameraManager->bUseClientSideCameraUpdates = false;
	Passenger->PlayerCameraManager->bUseClientSideCameraUpdates = false;
	Pilot->SetViewTarget(Ship);
	Passenger->SetViewTarget(Ship);
	Ship->SetFlightTargetPlanet(nullptr);
	Ship->SetActorLocationAndRotation(FVector(500000.), FQuat::Identity);
	auto* M = Ship->GetFlightMovementComponent();
	auto Stats = M->GetEffectiveStats();
	Stats.CruiseSpeedMultiplier = 1.f;
	Stats.bInstantVelocityResponse = false;
	M->SetEffectiveStats(Stats);
	M->StopMovementImmediately();
	constexpr float Dt = 1.f / 60.f;
	auto Step = [&] { M->TickComponent(Dt, LEVELTICK_All, nullptr); };
	auto YawRate = [&]
	{
		const double Before = Ship->GetActorRotation().Yaw;
		Step();
		return FRotator::NormalizeAxis(Ship->GetActorRotation().Yaw - Before) / Dt;
	};
	M->SetMoveInput(FVector2D(0, 1));
	M->SetSteeringInput(FVector2D(1, 0));
	double Rate = 0., T99 = 0., Stop = 0.;
	bool bMonotone = true;
	for (int32 I = 1; I <= 60; ++I)
	{
		const double Next = YawRate();
		bMonotone &= Next >= Rate - .01 && Next <= Stats.FacingTurnRate + .01;
		Rate = Next;
		if (!T99 && Rate >= .99 * Stats.FacingTurnRate) T99 = I * Dt;
	}
	const double Bank = Ship->GetActorRotation().Roll;
	const double Legacy = FMath::Sqrt(2. * Stats.FacingTurnAcceleration * 12.);
	TestTrue(TEXT("Sustained yaw reaches rated speed without the old look-ahead cap"),
		T99 > 0. && T99 < .36 && Rate > Legacy && Rate >= .999 * Stats.FacingTurnRate);
	TestTrue(TEXT("Right wing dips gently"), Bank > 4. && Bank < 11.1);
	const double FullRate = Rate;
	M->SetSteeringInput(FVector2D::ZeroVector);
	for (int32 I = 1; I <= 60; ++I)
	{
		const double Next = YawRate();
		bMonotone &= Next >= -.01 && Next <= Rate + .01;
		Rate = Next;
		if (!Stop && Rate < .1) Stop = I * Dt;
	}
	const double Residual = Ship->GetActorRotation().Roll;
	TestTrue(TEXT("No overshoot, reversal or residual bank"), bMonotone && Stop > 0. && Stop < .23 && FMath::Abs(Residual) < .02);
	M->SetSpeedLimit(.5f);
	for (int32 I = 0; I < 40; ++I) Step();
	M->SetBoosting(true);
	for (int32 I = 0; I < 45; ++I) Step();
	const float Boost = M->GetCurrentSpeed();
	TestTrue(TEXT("Boost obeys limited throttle"), Boost > Stats.MaxMoveSpeed * .85f && Boost <= Stats.MaxMoveSpeed * .5f * Stats.BoostMultiplier + 1.f);
	M->SetBoosting(false);
	for (int32 I = 0; I < 30; ++I) Step();
	const float Limited = M->GetCurrentSpeed();
	TestTrue(TEXT("Boost releases toward capped thrust"), FMath::IsNearlyEqual(Limited, Stats.MaxMoveSpeed * .5f, 75.f));
	M->SetFlightAssistEnabled(false);
	M->SetMoveInput(FVector2D::ZeroVector);
	const FVector Coast = M->Velocity;
	for (int32 I = 0; I < 20; ++I) Step();
	TestTrue(TEXT("Assist off coasts"), M->Velocity.Equals(Coast, .1));
	M->SetBraking(true);
	for (int32 I = 0; I < 15; ++I) Step();
	const float Brake = M->GetCurrentSpeed();
	TestTrue(TEXT("Brake arrests drift"), Brake < Limited * .02f);

	M->SetBraking(false);
	M->SetFlightAssistEnabled(true);
	M->Velocity = Coast;
	M->SetMoveInput(FVector2D(0, -1));
	for (int32 I = 0; I < 10; ++I) Step();
	TestTrue(TEXT("Reverse thrust crosses zero"), FVector::DotProduct(M->Velocity, Coast) < 0.);
	M->ClearInput();
	M->StopMovementImmediately();
	Ship->FlightRecenterCamera(FInputActionValue(true));
	Ship->UpdateFlightCameraFrame(2.f);
	Ship->FlightMoveForward(FInputActionValue(1.f));
	Ship->ApplyFlightCameraLook(25.f, 0.f);
	Ship->UpdateFlightCameraFrame(Dt);
	Ship->UpdateMouseFlightSteering(Dt);
	TestTrue(TEXT("Mouse lead steers"), Ship->LocalFlightInput.Yaw > .8f);
	double Peak = 0.;
	auto Follow = [&]
	{
		const FQuat View = Ship->FlightCameraAimRotation;
		Step();
		Ship->UpdateFlightCameraFrame(Dt);
		Ship->UpdateMouseFlightSteering(Dt);
		Peak = FMath::Max(Peak, FMath::RadiansToDegrees(View.AngularDistance(Ship->FlightCameraAimRotation)));
	};
	Ship->FlightSteerYaw(FInputActionValue(1.f));
	for (int32 I = 0; I < 15; ++I) Follow();
	Ship->FlightSteerYaw(FInputActionValue(0.f));
	for (int32 I = 0; I < 20; ++I) Follow();
	Ship->FlightMoveForward(FInputActionValue(0.f));
	M->StopMovementImmediately();
	// Linear braking does not cancel the automatic roll recovery from the yaw above.
	for (int32 I = 0; I < 30; ++I) Follow();
	const FQuat Stationary = Ship->GetActorQuat();
	Ship->ApplyFlightCameraLook(22.f, 0.f);
	float CatchTime = 0.f;
	for (int32 I = 1; I <= 40; ++I)
	{
		Follow();
		if (CatchTime == 0.f && (Stationary.Inverse() * Ship->GetActorQuat()).Rotator().Yaw >= 20.)
			CatchTime = I * Dt;
	}
	AddInfo(FString::Printf(TEXT("22 degree turn reached 20 degrees in %.3f s"), CatchTime));
	TestTrue(TEXT("A stationary hull follows the mouse without translating"),
		(Stationary.Inverse() * Ship->GetActorQuat()).Rotator().Yaw > 20. && M->GetCurrentSpeed() < 1.f);

	auto Alt = [](AJTSPlayerController* PC, FKey Key, EInputEvent Event)
	{
		FInputKeyEventArgs Args;
		Args.Key = Key;
		Args.Event = Event;
		PC->InputKey(Args);
	};
	auto Frame = [&]
	{
		Follow();
		Ship->GetFlightCameraBoom()->TickComponent(Dt, LEVELTICK_All, nullptr);
		Pilot->UpdateCameraManager(Dt);
		Passenger->UpdateCameraManager(Dt);
	};
	for (int32 I = 0; I < 50; ++I) Frame();
	const FQuat Saved = Ship->GetFlightCamera()->GetComponentQuat();
	Alt(Pilot, EKeys::LeftAlt, IE_Pressed);
	const double CameraRadius = FVector::Distance(Pilot->PlayerCameraManager->GetCameraLocation(), Ship->GetActorLocation());
	Ship->ApplyFlightCameraLook(145.f, 20.f);
	Passenger->AddFlightOrbitInput(Ship, -80.f, 10.f);
	for (int32 I = 0; I < 20; ++I) Frame();
	auto CameraPose = [](AJTSPlayerController* PC) { return PC->PlayerCameraManager->GetCameraRotation().Quaternion(); };
	TestTrue(TEXT("Orbit moves the camera around the ship at the same radius"),
		FMath::Abs(FVector::Distance(Pilot->PlayerCameraManager->GetCameraLocation(), Ship->GetActorLocation()) - CameraRadius) < 1.
		&& FVector::DotProduct(Pilot->PlayerCameraManager->GetCameraLocation() - Ship->GetActorLocation(), Saved.GetForwardVector()) > 0.);
	TestTrue(TEXT("Pilot and passenger orbit independently without turning the parked nose"),
		Ship->IsFlightFreeLooking() && !Pilot->IsAltCursorHeld() && !Pilot->IsMoveInputIgnored()
		&& (Saved.Inverse() * CameraPose(Pilot)).Rotator().Yaw > 140.
		&& (Saved.Inverse() * CameraPose(Passenger)).Rotator().Yaw < -75.
		&& Saved.AngularDistance(Ship->GetActorQuat()) < .02);
	Ship->FlightMoveForward(FInputActionValue(1.f));
	for (int32 I = 0; I < 25; ++I) Frame();
	TestTrue(TEXT("W accelerates along the saved heading"), FVector::DotProduct(M->Velocity, Saved.GetForwardVector()) > 10.);
	const float ForwardSpeed = M->GetCurrentSpeed();
	Ship->FlightMoveForward(FInputActionValue(0.f));
	for (int32 I = 0; I < 60; ++I) Frame();
	TestTrue(TEXT("Releasing W brakes in orbit"), M->GetCurrentSpeed() < ForwardSpeed * .01f);
	for (int32 I = 0; I < 30; ++I) Frame();
	TestEqual(TEXT("Assist brings the ship to a complete stop"), M->GetCurrentSpeed(), 0.f);
	Ship->FlightMoveForward(FInputActionValue(-1.f));
	Ship->FlightMoveRight(FInputActionValue(-1.f));
	Alt(Passenger, EKeys::RightAlt, IE_Pressed);
	Passenger->AddFlightOrbitInput(Ship, 35.f, 0.f);
	Alt(Passenger, EKeys::RightAlt, IE_Released);
	for (int32 I = 0; I < 30; ++I) Frame();
	TestTrue(TEXT("S+A reverse and strafe without steering or losing the inertial aim"),
		FVector::DotProduct(M->Velocity, Saved.GetForwardVector()) < -10.
		&& FVector::DotProduct(M->Velocity, Saved.GetRightVector()) < -10.
		&& Saved.AngularDistance(Ship->FlightCameraAimRotation) < .001 && Ship->IsFlightFreeLooking());
	Ship->FlightMoveRight(FInputActionValue(1.f));
	for (int32 I = 0; I < 30; ++I) Frame();
	TestTrue(TEXT("D strafes right"), FVector::DotProduct(M->Velocity, Saved.GetRightVector()) > 10.);
	Ship->FlightMoveRight(FInputActionValue(0.f));
	Ship->FlightMoveForward(FInputActionValue(0.f));
	Alt(Pilot, EKeys::LeftAlt, IE_Released);
	Frame();
	TestTrue(TEXT("Pilot return starts smoothly"), CameraPose(Pilot).AngularDistance(Saved) > 2.);
	for (int32 I = 0; I < 75; ++I) Frame();
	AddInfo(FString::Printf(TEXT("Orbit return held=%d pilot=%s passenger=%s hull=%s base=%s"),
		Ship->IsFlightFreeLooking(), *(Saved.Inverse()*CameraPose(Pilot)).Rotator().ToString(),
		*(Saved.Inverse()*CameraPose(Passenger)).Rotator().ToString(), *(Saved.Inverse()*Ship->GetActorQuat()).Rotator().ToString(),
		*(Saved.Inverse()*Ship->GetFlightCamera()->GetComponentQuat()).Rotator().ToString()));
	TestTrue(TEXT("Only the pilot returns to the saved pose"),
		!Ship->IsFlightFreeLooking() && CameraPose(Pilot).AngularDistance(Saved) < .02
		&& FMath::Abs((Saved.Inverse() * CameraPose(Passenger)).Rotator().Yaw + 45.) < 1.);
	Ship->FlightMoveForward(FInputActionValue(1.f));
	Ship->ApplyFlightCameraLook(28.f, 0.f);
	for (int32 I = 0; I < 4; ++I) Frame();
	const FQuat MovingView = CameraPose(Pilot);
	Alt(Pilot, EKeys::RightAlt, IE_Pressed);
	Ship->ApplyFlightCameraLook(-125.f, -15.f);
	for (int32 I = 0; I < 50; ++I) Frame();
	AddInfo(FString::Printf(TEXT("Orbit moving held=%d aim=%s hull=%s pre=%s base=%s"),
		Ship->IsFlightFreeLooking(), *(MovingView.Inverse()*Ship->FlightCameraAimRotation).Rotator().ToString(),
		*(MovingView.Inverse()*Ship->GetActorQuat()).Rotator().ToString(), *MovingView.Rotator().ToString(),
		*Ship->GetFlightCamera()->GetComponentRotation().ToString()));
	TestTrue(TEXT("Right Alt during a moving turn holds the visible pre-Alt direction"),
		Ship->IsFlightFreeLooking() && MovingView.AngularDistance(Ship->FlightCameraAimRotation) < .001
		&& FVector::DotProduct(MovingView.GetForwardVector(), Ship->GetActorForwardVector()) > .999);
	Alt(Pilot, EKeys::RightAlt, IE_Released);
	for (int32 I = 0; I < 60; ++I) Frame();

	Ship->FlightMoveForward(FInputActionValue(0.f));
	for (int32 I = 0; I < 100; ++I) Frame();
	const FVector FixedPosition = Ship->GetActorLocation();
	const FQuat PassengerBeforeRoll = CameraPose(Passenger);
	double PeakWingTilt = 0., PeakAimChange = 0.;
	auto CheckDeck = [&]
	{
		Frame();
		const FQuat Camera = CameraPose(Pilot);
		const FVector Wing = Camera.UnrotateVector(Ship->GetActorRightVector());
		PeakWingTilt = FMath::Max(PeakWingTilt, FMath::Abs(FMath::RadiansToDegrees(FMath::Atan2(Wing.Z, Wing.Y))));
		PeakAimChange = FMath::Max(PeakAimChange, FVector::Distance(Camera.GetForwardVector(),
			Ship->GetFlightCamera()->GetForwardVector()));
	};
	for (int32 I = 0; I < 240; ++I)
	{
		Ship->ApplyFlightCameraLook(1.6f, I % 80 < 40 ? .95f : -.95f);
		CheckDeck();
	}
	for (int32 I = 0; I < 70; ++I) CheckDeck();
	TestTrue(TEXT("Combined look turns do not displace the parked ship"),
		FixedPosition.Equals(Ship->GetActorLocation(), .1));
	const FQuat BeforeRoll = Ship->GetActorQuat();
	Ship->FlightRoll(FInputActionValue(1.f));
	for (int32 I = 0; I < 120; ++I) CheckDeck();
	TestTrue(TEXT("Pilot rolls past inverted while passenger keeps an independent horizon"),
		BeforeRoll.AngularDistance(Ship->GetActorQuat()) > 2. && CameraPose(Passenger).AngularDistance(PassengerBeforeRoll) < .001);
	Ship->FlightRoll(FInputActionValue(0.f));
	for (int32 I = 0; I < 30; ++I) CheckDeck();
	Ship->FlightMoveForward(FInputActionValue(1.f));
	Ship->FlightMoveRight(FInputActionValue(1.f));
	for (int32 I = 0; I < 60; ++I) CheckDeck();
	Ship->FlightMoveRight(FInputActionValue(0.f));
	for (int32 I = 0; I < 60; ++I) CheckDeck();
	AddInfo(FString::Printf(TEXT("Pilot max wing tilt %.6f degrees, sight vector error %.8f"), PeakWingTilt, PeakAimChange));
	TestTrue(TEXT("Pilot frame stays parallel through direction changes, manual roll and strafe banking"),
		PeakWingTilt < .05 && PeakAimChange < .0001);
	for (float Sign : {1.f, -1.f})
	{
		Ship->FlightRecenterCamera(FInputActionValue(true));
		Ship->UpdateFlightCameraFrame(2.f);
		const FQuat Start = Ship->GetActorQuat();
		Ship->FlightLookPitch(FInputActionValue(Sign * 20.f / Ship->FlightCameraLookSensitivity));
		Ship->UpdateMouseFlightSteering(.06f);
		const double Pitch = (Start.Inverse() * Ship->FlightCameraAimRotation).Rotator().Pitch;
		Step();
		TestTrue(TEXT("Vertical mouse motion and hull pitch agree in both directions"),
			Pitch * Sign > 15. && Ship->LocalFlightInput.Pitch * Sign > .1f
			&& (Start.Inverse() * Ship->GetActorQuat()).Rotator().Pitch * Sign > 0.);
	}
	if (auto* Hull = Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>())
	{
		Hull->bDisabled = true;
		const FQuat View = Ship->FlightCameraAimRotation;
		Ship->AddActorLocalRotation(FRotator(5., 10., 30.));
		Ship->UpdateFlightCameraFrame(Dt);
		TestTrue(TEXT("Disabled tumble leaves view inertial"), Ship->FlightCameraAimRotation.Equals(View, 1.e-6));
	}
	if (TestTrue(TEXT("Release the cabin for split-seat camera checks"), Ship->CabinCoupling->ReleaseCabin()))
	{
		// Simulate a seat on each assembly while the coupling is in motion.
		Ship->CabinAssemblyRoot->SetRelativeLocation(FVector(1000., 0., 0.));
		Crew->AttachToComponent(Ship->CabinAssemblyRoot, FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		Driver->AttachToComponent(Ship->GetRootComponent(), FAttachmentTransformRules::SnapToTargetNotIncludingScale);
		TestTrue(TEXT("Driver and passenger pivots use their own assemblies"),
			Ship->GetFlightViewPivot(nullptr).Equals(Ship->GetActorLocation())
			&& Ship->GetFlightViewPivot(Crew).Equals(Ship->CabinAssemblyRoot->GetComponentLocation())
			&& !Ship->GetFlightViewPivot(Crew).Equals(Ship->GetActorLocation()));
	}
	AddInfo(FString::Printf(TEXT("FreeFlightMetrics rated=%.3f legacy=%.3f sustained=%.3f t99=%.4f stop=%.4f bank=%.4f residual=%.4f peakFrame=%.4f boost=%.2f limited=%.2f brake=%.2f"),
		Stats.FacingTurnRate, Legacy, FullRate, T99, Stop, Bank, Residual, Peak, Boost, Limited, Brake));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSGiantFlybyRegression,
    "JTS.Spacecraft.GiantFlyby", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSGiantFlybyRegression::RunTest(const FString&)
{
    FShipTestWorld F;
    auto* Space = F.Manager->CompressedSpace.Get();
    auto* Giant = F.World->SpawnActor<AStaticMeshActor>();
    Giant->SetActorEnableCollision(false);
    FJTSCompressedCelestialBody Body;
    Body.Actor = Giant;
    Body.bOverrideCenter = true;
    Body.CenterCm = FVector(10000000., 0., 0.);
    Body.PresentationGroup = TEXT("Giant");
    Body.FlightApproachExponent = .1;
    Space->DeepSpaceCruiseMultiplier = 10.;
    Space->DeepSpaceBlendWidth = 1250000.;
    const FVector Command(4200.,0.,0.);
    auto Speed = [&](double X, double Y, const FVector& Input)
    {
        return Space->CruiseApproachMultiplier(Body.CenterCm + FVector(X,Y,0.), Input, 100,3,4);
    };
    double Prior = 0.;
    for (double R : {18000., 218600., 250400., 312300.})
    {
        Body.CoreRadiusCm = R;
        Space->Bodies = {Body};
        Space->CaptureAuthoredBodies();
        const double Inner = Space->BubbleRadius(Giant);
        const double Radial = Speed(Inner,0.,Command);
        const double Tangent = Speed(0.,Inner,Command);
        TestTrue(TEXT("Larger bodies carry more speed"), Radial > Prior);
        Prior = Radial;
        if (R < 20000.)
        {
            TestTrue(TEXT("Small moons retain precise handling"), Radial == 1. && Tangent == 1.);
            continue;
        }
        TestTrue(TEXT("Grazing preserves more speed than a direct approach"),
            Tangent > Radial && Radial > 6. && Tangent < 17.);
        TestTrue(TEXT("Near shell joins smoothly"),
            FMath::Abs(Speed(Inner + 1.,0.,Command) - Speed(Inner - 1.,0.,Command)) < .001);
        double Peak = 0., Last = Radial;
        for (int32 I = 1; I <= 3000; ++I)
        {
            const double V = Speed(Inner + I * 1000.,0.,Command);
            Peak = FMath::Max(Peak, FMath::Abs(V - Last) * Command.X / 1000.);
            if (V + 1.e-6 < Last || !FMath::IsNearlyEqual(V, Speed(Inner + I * 1000.,0.,-Command), 1.e-8))
            {
                AddError(TEXT("Radial departure must recover monotonically and reversibly"));
                break;
            }
            Last = V;
        }
        TestTrue(TEXT("No mid-ramp acceleration spike"), Peak < 2.6 && Last == 1000.);
        double Time30 = 0.;
        for (int32 Hz : {30,120})
        {
            double X = -2. * R;
            int32 Frames = 0;
            while (X < 2. * R && Frames < Hz * 60)
            {
                double Remaining = 1. / Hz;
                for (int32 I = 0; I < 128 && Remaining > UE_SMALL_NUMBER; ++I)
                {
                    const FVector Velocity = Command * Speed(X,Inner,Command);
                    const double Step = Space->CruiseSimulationStep(Body.CenterCm + FVector(X,Inner,0.),Velocity,Remaining);
                    X += Step * Velocity.X;
                    Remaining -= Step;
                }
                ++Frames;
            }
            const double Seconds = double(Frames) / Hz;
            AddInfo(FString::Printf(TEXT("R %.0f cm: radial %.2fx, tangent %.2fx, peak %.2f/s, %d Hz pass %.3f s"),
                R, Radial, Tangent, Peak, Hz, Seconds));
            TestTrue(TEXT("Pass time scales with radius without a crawl"), Seconds > 5. && Seconds < 18.);
            if (Hz == 30) Time30 = Seconds;
            else TestTrue(TEXT("Frame independent traversal"), FMath::Abs(Time30 - Seconds) < .06);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMultiBodyFlightRegression,
    "JTS.Spacecraft.MultiBodyFlightBlend", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMultiBodyFlightRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* C=F.Manager->CompressedSpace.Get();
    TArray<FJTSCompressedCelestialBody> Bodies;
    const FVector Locations[]={FVector(-100000,0,0),FVector(100000,0,0),FVector(0,100000,0)};
    for(int32 I=0;I<3;++I)
    {
        auto* Visual=F.World->SpawnActor<AStaticMeshActor>();
        Visual->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
        Visual->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
        Visual->SetActorScale3D(FVector(200)); Visual->SetActorLocation(Locations[I]); Visual->SetActorEnableCollision(false);
        FJTSCompressedCelestialBody B; B.Actor=Visual; B.NavigationPositionKilometers=Locations[I]; B.RadiusKilometers=100;
        B.bEnableNearFlight=true; B.NearFlightSpeedMultiplier=I==0?1:I==1?4:12; B.FlightTransitionDistanceRadii=20;
        B.NearFlightReferenceRadius=0;
        B.FlightAngularChangeDegreesPerSecond=0; B.FlightRelativeAngularChangePerSecond=0;
        Bodies.Add(B);
    }
    const FVector P(0,1000,5000), Command=FVector::ForwardVector*1000;
    auto Query=[&](const TArray<FJTSCompressedCelestialBody>& Set)
    {
        C->Bodies=Set; C->CaptureAuthoredBodies();
        return C->CruiseApproachMultiplier(P,Command,100,3,1);
    };
    const double A=Query({Bodies[0]}), B=Query({Bodies[1]}), D=Query({Bodies[2]});
    const double Pair=Query({Bodies[0],Bodies[1]});
    TestTrue(TEXT("Both planets contribute instead of selecting the slower or faster body"),Pair>FMath::Min(A,B)+.01 && Pair<FMath::Max(A,B)-.01);
    const double Triple=Query(Bodies);
    TestTrue(TEXT("A third overlapping body changes the result"),Triple>Pair+.01 && Triple<D);
    TestTrue(TEXT("Registration order cannot select a different reference"),FMath::IsNearlyEqual(Query({Bodies[2],Bodies[1],Bodies[0]}),Triple,1e-9));
    auto Identical=Bodies[0]; Identical.Actor=Bodies[1].Actor; Identical.NavigationPositionKilometers=Bodies[1].NavigationPositionKilometers;
    TestTrue(TEXT("Equal overlapping influences do not multiply braking into a crawl"),FMath::IsNearlyEqual(Query({Bodies[0],Identical}),A,.02));

    Bodies[0].LocalFlightPadding = 100000.;
    C->DeepSpaceCruiseMultiplier = 10.;
    TestEqual(TEXT("Companion corridor keeps the local blend"),Query(Bodies),Triple);
    TestEqual(TEXT("Clear of every ramp, cruise reaches the deep-space plateau"),
        C->CruiseApproachMultiplier(FVector(0,0,3000000),Command,100,3,1),1000.);
    C->DeepSpaceCruiseMultiplier = 1.;

    C->Bodies={Bodies[0]}; C->CaptureAuthoredBodies();
    const FVector Near=Locations[0]+FVector::UpVector*(C->BubbleRadius(Bodies[0].Actor)-100);
    TestEqual(TEXT("Visual-only body has a real near-flight region"),C->ContainingNearFlightBody(Near),Bodies[0].Actor.Get());
    TestNull(TEXT("Near flight does not turn scenery into a gameplay planet"),C->ContainingPlanet(Near));
    F.Ship->InitializeForPlanetArrival(F.Planet); F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
    F.Ship->SetFlightTargetPlanet(nullptr); F.Ship->SetActorLocation(Near);
    TestFalse(TEXT("Manager recognizes non-collidable near flight"),F.Manager->IsCruisePresentationActive(F.Ship));
    C->ApplyPresentation(Near); TestFalse(TEXT("Full-size near presentation keeps scenery non-collidable"),Bodies[0].Actor->GetActorEnableCollision());
    FVector Entry;
    TestTrue(TEXT("Fast frames detect visual-only near-shell entry"),C->ClipAtFirstBubbleEntry(Locations[0]+FVector(0,0,200000),Locations[0],Entry));
    TestEqual(TEXT("Visual-only crossing captures the correct region"),C->ContainingNearFlightBody(Entry),Bodies[0].Actor.Get());
    auto* M=F.Ship->GetFlightMovementComponent(); auto Stats=M->GetEffectiveStats();
    Stats.MaxMoveSpeed=1000; Stats.CruiseSpeedMultiplier=100; Stats.CruiseApproachExponent=1; Stats.bInstantVelocityResponse=true; M->SetEffectiveStats(Stats);
    F.Ship->SetActorLocation(Locations[0]+FVector(0,0,10)); F.Ship->SetActorRotation(FQuat::Identity);
    M->SetMoveInput(FVector2D(0,1)); M->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Native flight can pass through the visual-only body without collision or a landing state"),M->Velocity.Size()>999 && !F.Ship->IsLanded() && !F.Ship->GetFlightPlanet());
    C->RestorePresentation(); TestFalse(TEXT("Restoring presentation never enables background collision"),Bodies[0].Actor->GetActorEnableCollision());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSLandedHullDamageRegression, "JTS.Spacecraft.LandedHullDamage",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSLandedHullDamageRegression::RunTest(const FString& Parameters)
{
	// APawn::ShouldTakeDamage requires an authoritative game mode, even for a parked ship.
	FShipTestWorld Fixture(AJTSSpaceWorldGameMode::StaticClass());
	if (!TestTrue(TEXT("Park on spherical terrain"), Fixture.Park(FVector(.36, .48, .8)))) return false;
	auto* Hull = Fixture.Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
	auto* Presentation = Fixture.Ship->FindComponentByClass<UJTSSpacecraftPresentationComponent>();
	auto* Mesh = Fixture.Ship->FindComponentByClass<UStaticMeshComponent>();
	if (!TestNotNull(TEXT("Hull"), Hull) || !TestNotNull(TEXT("Presentation"), Presentation)
		|| !TestNotNull(TEXT("Ship mesh"), Mesh)) return false;
	const auto HasCoating = [&]()
	{
		Presentation->UpdateSolarThermal(nullptr, Mesh, Fixture.Ship->GetFlightCamera());
		for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(Fixture.Ship))
			if (Part->ComponentHasTag(TEXT("SolarThermal")) && Part->GetOverlayMaterial()) return true;
		return false;
	};
	Hull->RestoreHull(.81f * Hull->MaximumHull);
	TestFalse(TEXT("Intact paint above 80%"), HasCoating());
	Hull->RestoreHull(.80f * Hull->MaximumHull);
	TestTrue(TEXT("First wear at 80% without solar exposure"), HasCoating());
	Hull->RestoreHull(0.f);
	TestTrue(TEXT("Disabled hull stays coated while parked"), Hull->bDisabled && HasCoating());
	Hull->RestoreHull(Hull->MaximumHull);
	TestFalse(TEXT("Full repair clears the coating"), Hull->bDisabled || HasCoating());

	UGameplayStatics::ApplyDamage(Fixture.Ship, 6.f, nullptr, Fixture.Planet, nullptr);
	TestEqual(TEXT("Ordinary hit increments serial once"), Hull->GetImpact().Serial, uint16(1));
	const FVector FromPlanet = Fixture.Ship->GetActorQuat().UnrotateVector(
		(Fixture.Planet->GetActorLocation() - Fixture.Ship->GetActorLocation()).GetSafeNormal());
	TestTrue(TEXT("Causer direction in rotated ship frame"), Hull->GetImpact().ShipLocalHitDir.Equals(FromPlanet, .001)
		&& FMath::IsNearlyEqual(Hull->GetImpact().DamageFraction, 6.f / Hull->MaximumHull));
	FHitResult Contact;
	Contact.bBlockingHit = true;
	Contact.ImpactPoint = Fixture.Ship->GetActorLocation() + Fixture.Ship->GetActorRightVector() * 350.;
	UGameplayStatics::ApplyPointDamage(Fixture.Ship, 5.f, -Fixture.Ship->GetActorRightVector(), Contact, nullptr, Fixture.Planet, nullptr);
	TestTrue(TEXT("Point hit counts once and takes precedence over causer"), Hull->GetImpact().Serial == 2
		&& Hull->GetImpact().ShipLocalHitDir.Equals(FVector::RightVector, .001));
	TestTrue(TEXT("Light hit briefly activates coating and shake"), HasCoating() && Presentation->IsImpactShaking());
	Hull->RestoreHull(Hull->MaximumHull);
	TestTrue(TEXT("RestoreHull cancels impact and clears transient overlay"), Hull->GetImpact().Serial == 0
		&& Hull->GetImpact().DamageFraction == 0.f && !HasCoating() && !Presentation->IsImpactShaking());
	Hull->RecordCollision(Contact);
	TestTrue(TEXT("Collision pulses without adding damage"), Hull->GetImpact().Serial == 3
		&& Hull->GetImpact().ShipLocalHitDir.Equals(FVector::RightVector, .001) && Hull->Hull == Hull->MaximumHull);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSSolarFlightRegression,
    "JTS.Spacecraft.SolarFlight", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSSolarFlightRegression::RunTest(const FString& Parameters)
{
    using Band = EJTSSolarBand;
    auto Sample = [](double X, Band Previous = Band::Safe)
    {
        const FVector P(X, 0., 0.);
        return JTSSolarHeat::Evaluate(P, P, 600000., 1., Previous);
    };
    TestTrue(TEXT("Safe stop precedes early warning"), Sample(1530000.).Band == Band::Safe
        && Sample(1410001.).Band == Band::Safe && Sample(1410000.).Band == Band::Warning
        && Sample(1200001.).HullFraction == 0.);
    TestTrue(TEXT("Only the warning persists after leaving its band"),
        Sample(1422000., Band::Warning).Band == Band::Warning && Sample(1422001., Band::Warning).Band == Band::Safe
        && Sample(1200001., Band::Scorch).Band == Band::Warning && Sample(1200001., Band::Scorch).EndRate == 0.);
    TestTrue(TEXT("Overheating starts damaging the hull immediately at 2R"),
        Sample(1200000.).Band == Band::Scorch && FMath::IsNearlyEqual(Sample(1200000.).HullFraction, .015, 1.e-9));
    double PriorRate = 0.;
    for (int32 I = 0; I < 100; ++I)
    {
        const auto Heat = Sample(1200000. - 6000. * I);
        TestTrue(TEXT("Irradiance strictly increases all the way in"),
            Heat.Band == Band::Scorch && Heat.EndRate > PriorRate && Heat.EndRate <= .12);
        PriorRate = Heat.EndRate;
    }
    TestTrue(TEXT("Core and internal start"), Sample(600000.).Band == Band::Melt && Sample(100.).HitAlpha == 0.);
    const FVector A(1200000., 0., 0.);
    const auto Pass = JTSSolarHeat::Evaluate(A, -A, 600000., .2, Band::Safe);
    TestTrue(TEXT("Earliest hit for a full crossing"),
        Pass.Band == Band::Melt && FMath::IsNearlyEqual(Pass.HitAlpha, .25, 1.e-9));
    const FVector Offset(0., 654000., 0.);
    const FVector Leg = A * 1.5;
    const auto Graze = JTSSolarHeat::Evaluate(Leg + Offset, Offset - Leg, 600000., 1., Band::Safe);
    double Sliced = 0.;
    for (int32 I = 0; I < 120; ++I)
        Sliced += JTSSolarHeat::Evaluate(Offset + Leg * (1. - I / 60.), Offset + Leg * (1. - (I+1) / 60.),
            600000., 1./120., Band::Safe).HullFraction;
    TestTrue(TEXT("Low frame rate clips both ends of a grazing chord"),
        Graze.Band == Band::Safe && Graze.HullFraction > 0. && Graze.HullFraction < .12
        && FMath::IsNearlyEqual(Graze.HullFraction, Sliced, .00001));
    TestTrue(TEXT("Cruise stops short of heat even for a destination behind the Sun"),
        JTSSolarHeat::CruiseThrottle(A, A, 600000.) == 0.
        && JTSSolarHeat::CruiseThrottle(A, A * 8., 600000.) == 0.
        && JTSSolarHeat::CruiseThrottle(A, -A, 600000.) == 1.
        && JTSSolarHeat::CruiseThrottle(A, FVector::UpVector * 1.e8, 600000.) == 1.);

    FShipTestWorld F(AJTSSpaceWorldGameMode::StaticClass());
    auto* Space = F.Manager->CompressedSpace.Get();
    TestTrue(TEXT("No groups preserve legacy cruise"), Space->OutsideLocalSystems(A, false));
    auto* Core = F.World->SpawnActor<AStaticMeshActor>();
    FJTSCompressedCelestialBody Body;
    Body.Actor = Core;
    Body.PresentationGroup = TEXT("TestStar");
    Body.bOverrideCenter = true;
    Body.CenterCm = FVector(2000000., 0., 0.);
    Body.CoreRadiusCm = 600000.;
    Space->Star.Core = Core;
    Space->Bodies = {Body};
    Space->CaptureAuthoredBodies();
    if (!TestEqual(TEXT("Single captured group"), Space->NumWarpEnvelopes(), 1)) return false;
    const auto Group = Space->GetWarpEnvelope(0);
    auto Outside = [&](double X, bool Prior)
    {
        return Space->OutsideLocalSystems(Body.CenterCm + FVector(X, 0., 0.), Prior);
    };
    TestTrue(TEXT("No warp between shell and safe cruise stop"), !Space->ContainingNearFlightBody(Body.CenterCm + A)
        && FMath::IsNearlyEqual(Group.Inner, 1530000., .01) && !Outside(Group.Inner, true));
    TestTrue(TEXT("Breakout is strict and reversal retains the previous state"),
        !Outside(Group.Inner + 1., false) && Outside(Group.Inner + 1., true)
        && Outside(Group.LeaveRadius() + 1., false) && !Outside(Group.LeaveRadius() - 1., false));

    Space->DeepSpaceCruiseMultiplier = 10.;
    auto CruiseAt = [&](double Radii)
    {
        return Space->CruiseApproachMultiplier(Body.CenterCm + FVector(Radii * Body.CoreRadiusCm,0,0),
            FVector(-4200,0,0),100,3,4);
    };
    TestTrue(TEXT("Deep cruise decelerates before the safe solar stop"),
        CruiseAt(20.) == 1000. && CruiseAt(6.) > CruiseAt(3.) && CruiseAt(3.) > CruiseAt(2.55));
    TestTrue(TEXT("Near-solar flight retains usable escape authority"),
        CruiseAt(2.55) >= CruiseAt(2.) && CruiseAt(2.) >= CruiseAt(1.6) && CruiseAt(1.02) > 15.);
    auto* Mode = F.World->GetAuthGameMode<AJTSSpaceWorldGameMode>();
    auto* State = F.World->GetGameState<AJTSGameState>();
    auto* Hull = F.Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>();
    if (!TestNotNull(TEXT("Authority mode"), Mode) || !TestNotNull(TEXT("Shared state"), State)
        || !TestNotNull(TEXT("Ship durability"), Hull)) return false;
    State->SetExpeditionId(TEXT("SolarFlightTest"));
    State->SetActiveSpacecraft(F.Ship);
    State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
    F.Ship->InitializeForPlanetArrival(F.Planet);
    F.Ship->SetFlightTargetPlanet(nullptr);
    F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
    auto* Movement = F.Ship->GetFlightMovementComponent();
    auto Stats = Movement->GetEffectiveStats();
    Stats.MaxMoveSpeed = 4200; Stats.CruiseSpeedMultiplier = 100;
    Stats.CruiseApproachExponent = 4; Stats.bInstantVelocityResponse = true;
    Movement->SetEffectiveStats(Stats);
    Space->DeepSpaceBlendWidth = 1250000.;
    const float InitialHull = Hull->Hull;
    for (int32 Hz : {30, 60, 120})
    {
        F.Ship->SetActorLocation(Body.CenterCm + FVector(9. * Body.CoreRadiusCm,0.,0.));
        F.Ship->SetActorRotation(FRotator(0.,180.,0.));
        double SendElapsed = .05;
        for (int32 I = 0; I < 14 * Hz; ++I)
        {
            // Hold each pilot command for the production heartbeat. The authoritative
            // movement component resolves the real throttle, substeps and swept heat.
            if (SendElapsed >= .05)
            {
                const FVector ToSun = Body.CenterCm - F.Ship->GetActorLocation();
                Movement->SetMoveInput(FVector2D(0., JTSSolarHeat::CruiseThrottle(ToSun, ToSun, Body.CoreRadiusCm)));
                SendElapsed = 0.;
            }
            Movement->TickComponent(1.f / Hz, LEVELTICK_All, nullptr);
            SendElapsed += 1. / Hz;
            if (Movement->Velocity.IsNearlyZero()) break;
        }
        const double X = FVector::Distance(F.Ship->GetActorLocation(), Body.CenterCm);
        AddInfo(FString::Printf(TEXT("Solar approach %d Hz stops at %.5f R"), Hz, X / Body.CoreRadiusCm));
        TestTrue(TEXT("Ship comes to rest outside the warning zone without losing hull"),
            Movement->Velocity.IsNearlyZero() && X > 2.53 * Body.CoreRadiusCm && X <= 2.55 * Body.CoreRadiusCm
            && State->GetSolarHeat().Band == Band::Safe && Hull->Hull == InitialHull);
    }
    F.Ship->SetActorRotation(FQuat::Identity);
    F.Ship->SetActorLocation(Body.CenterCm + Offset);
    Hull->ProcessSolarSegment(F.Ship->GetActorLocation(), .1);
    TestTrue(TEXT("First stationary overheat slice immediately damages the real hull"),
        FMath::IsNearlyEqual(Hull->Hull, InitialHull - .1 * Sample(Offset.Y).EndRate * Hull->MaximumHull, .001));
    Hull->ProcessSolarSegment(F.Ship->GetActorLocation(), .1);
    Hull->ProcessSolarSegment(F.Ship->GetActorLocation(), .1);
    TestTrue(TEXT("Follow-up stationary batches charge actual exposure once"),
        FMath::IsNearlyEqual(Hull->Hull, InitialHull - .3 * Sample(Offset.Y).EndRate * Hull->MaximumHull, .001));

    TestEqual(TEXT("Solar batch never pulses"), Hull->GetImpact().Serial, uint16(0));
    UGameplayStatics::ApplyDamage(F.Ship, 2.f, nullptr, nullptr, nullptr);
    TestTrue(TEXT("Attack during scorch still pulses"), Hull->GetImpact().Serial == 1
        && Hull->GetImpact().ShipLocalHitDir.Equals(FVector::ForwardVector));
    const float BeforeBatch = Hull->Hull;
    Hull->ProcessSolarSegment(F.Ship->GetActorLocation(), .2);
    TestTrue(TEXT("Next solar tick damages hull without retriggering"), Hull->Hull < BeforeBatch && Hull->GetImpact().Serial == 1);

    const float BeforeEscape = Hull->Hull;
    F.Ship->SetActorRotation(FRotator(0.,90.,0.));
    Movement->SetMoveInput(FVector2D(0.,1.));
    int32 EscapeFrames = 0;
    while (EscapeFrames < 10 * 60 && State->GetSolarHeat().Band == Band::Scorch)
    {
        Movement->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
        ++EscapeFrames;
    }
    const float AfterEscape = Hull->Hull;
    AddInfo(FString::Printf(TEXT("Solar escape 1.09R to 2R: %.2f seconds, %.2f percent hull lost"),
        EscapeFrames / 60., 100. * (BeforeEscape - AfterEscape) / Hull->MaximumHull));
    Movement->SetMoveInput(FVector2D::ZeroVector);
    Movement->TickComponent(.25f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Manual escape clears heat and stops damage without delayed ticks"),
        State->GetSolarHeat().Band == Band::Warning && EscapeFrames < 8 * 60
        && AfterEscape > 0.f && AfterEscape < BeforeEscape && Hull->Hull == AfterEscape
        && Hull->EstimatedSurvivalSeconds == 0.f && Hull->GetImpact().Serial == 1);

    auto* Crew = F.World->SpawnActor<AJTSPlayerState>();
    State->AddPlayerState(Crew);
    int32 Calls = 0;
    const auto Handle = Mode->OnSolarMelt.AddLambda([&](AJTSSpacecraftActor* Ship, const FString& Id, double Time, const FVector& Hit)
    {
        ++Calls;
        TestTrue(TEXT("Melt hook sees the first contact and latched outcome"),
            Ship == F.Ship && Id == State->GetExpeditionId() && Time == State->GetSolarHeat().ServerTime
            && Hit.Equals(Body.CenterCm + A * .5, .01) && State->GetSolarHeat().IsTerminal()
            && Crew->GetExpeditionStatus() == EJTSPlayerExpeditionStatus::Dead);
    });
    Hull->RestoreHull(0.f);
    F.Ship->SetActorLocation(Body.CenterCm + A);
    const FVector DriftStart = Body.CenterCm + A * 1.005;
    const FVector DriftVelocity(-800., 1800., 350.);
    const FQuat DriftAttitude = F.Ship->GetActorQuat();
    F.Ship->SetActorLocation(DriftStart);
    Movement->Velocity = DriftVelocity;
    Movement->TickComponent(.25f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Warning alone preserves disabled linear drift outside 2R"),
        F.Ship->GetActorLocation().Equals(DriftStart + DriftVelocity * .25, .001)
        && Movement->Velocity == DriftVelocity && F.Ship->GetActorQuat().Equals(DriftAttitude, 1.e-8));
    F.Ship->SetActorLocation(Body.CenterCm + A);
    Movement->Velocity = -A * 10.;
    Movement->TickComponent(.2f, LEVELTICK_All, nullptr);
    TestEqual(TEXT("Disabled drift through the entire core fires once"), Calls, 1);
    Mode->HandleSolarMelt(F.Ship, State->GetExpeditionId(), 10., FVector::ZeroVector);
    Mode->OnSolarMelt.Remove(Handle);
    TestTrue(TEXT("Repeated contact cannot replace the outcome"), Calls == 1
        && State->GetGameplayPhase() == EJTSGameplayPhase::SolarMelt
        && State->GetSolarHeat().HitPoint.Equals(Body.CenterCm + A * .5, .01));

    FShipTestWorld Fall(AJTSSpaceWorldGameMode::StaticClass());
    auto* StarSpace = Fall.Manager->CompressedSpace.Get();
    auto FallBody = Body;
    FallBody.Actor = Fall.World->SpawnActor<AStaticMeshActor>();
    StarSpace->Star.Core = FallBody.Actor;
    StarSpace->Bodies = {FallBody};
    StarSpace->CaptureAuthoredBodies();
    auto* FallState = Fall.World->GetGameState<AJTSGameState>();
    FallState->SetActiveSpacecraft(Fall.Ship);
    FallState->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
    Fall.Ship->InitializeForPlanetArrival(Fall.Planet);
    Fall.Ship->SetFlightTargetPlanet(nullptr);
    Fall.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
    Fall.Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>()->RestoreHull(0.f);
    Fall.Ship->SetActorLocation(Body.CenterCm + A * .575);
    const FQuat InitialPose = Fall.Ship->GetActorQuat();
    auto* Infall = Fall.Ship->GetFlightMovementComponent();
    Infall->Velocity = FVector::ZeroVector;
    double Speed = 0.;
    bool bAccelerating = true;
    int32 Frames = 0;
    while (!FallState->GetSolarHeat().IsTerminal() && Frames < 18 * 60)
    {
        Infall->TickComponent(1.f / 60.f, LEVELTICK_All, nullptr);
        ++Frames;
        if (!FallState->GetSolarHeat().IsTerminal())
        {
            bAccelerating &= -Infall->Velocity.X > Speed;
            Speed = -Infall->Velocity.X;
        }
    }
    TestTrue(TEXT("Disabled at rest at 1.15R accelerates, tumbles and melts in 8-18 seconds"),
        Frames >= 8 * 60 && bAccelerating && FallState->GetSolarHeat().IsTerminal()
        && FallState->GetSolarHeat().HitPoint.Equals(Body.CenterCm + A * .5, .01)
        && InitialPose.AngularDistance(Fall.Ship->GetActorQuat()) > .1);
    const FVector Pull = JTSSolarHeat::WreckAcceleration(-A * .575, Body.CoreRadiusCm, FVector(0., 2000., 0.));
    TestTrue(TEXT("Coronal drag damps transverse velocity while gravity acts radially"),
        Pull.X < 0. && Pull.Y < 0. && Pull.Y > -200. && Pull.Z == 0.);

    // PIE's editor loadout deliberately suppresses disk saves. Exercise the real save envelope separately.
    const FString Slot = TEXT("SolarFlight_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
    auto* Save = NewObject<UJTSExpeditionSaveGame>();
    Save->Snapshot.ExpeditionId = Slot;
    Save->Snapshot.SolarHeat = FallState->GetSolarHeat();
    if (!TestTrue(TEXT("Write isolated terminal snapshot"), UGameplayStatics::SaveGameToSlot(Save, Slot, 0))) return false;
    auto* Loaded = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromSlot(Slot, 0));
    TestTrue(TEXT("Remove isolated test slot"), UGameplayStatics::DeleteGameInSlot(Slot, 0));
    if (!TestNotNull(TEXT("Read terminal snapshot"), Loaded)) return false;
    auto Restored = Loaded->Snapshot.SolarHeat;
    TestTrue(TEXT("Saved contact survives disk round trip"), Restored.IsTerminal()
        && Restored.HitPoint == Save->Snapshot.SolarHeat.HitPoint && Restored.ServerTime == Save->Snapshot.SolarHeat.ServerTime);
    Restored.bRestored = true;
    TestEqual(TEXT("Restored contact skips the entire swallow even on matching clocks"),
        Restored.SwallowSeconds(Restored.ServerTime), Restored.SwallowDuration);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSAdaptiveFlightEnvelopeRegression,
    "JTS.Spacecraft.AdaptiveFlightEnvelope", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSAdaptiveFlightEnvelopeRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    auto* C=F.Manager->CompressedSpace.Get();
    auto* Visual=F.World->SpawnActor<AStaticMeshActor>();
    Visual->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Visual->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Visual->SetActorScale3D(FVector(200)); Visual->SetActorLocation(FVector(3000000,0,0)); Visual->SetActorEnableCollision(false);
    FJTSCompressedCelestialBody B; B.Actor=Visual; B.NavigationPositionKilometers=FVector::ZeroVector; B.RadiusKilometers=1000;
    B.NearFlightReferenceRadius=10000; B.FlightApproachExponent=.1;
    C->Bodies={B}; C->CaptureAuthoredBodies();
    const double InitialWidth=C->FlightTransitionWidth(Visual);
    TestTrue(TEXT("An unmarked body participates by default with a broad radius-proportional field"),
        FMath::IsNearlyEqual(InitialWidth,C->AuthoredRadius(Visual)*80));
    C->Bodies[0].FlightTransitionMinimumWidth=InitialWidth;
    Visual->SetActorScale3D(FVector(400)); C->CaptureAuthoredBodies(false);
    TestTrue(TEXT("Doubling full planet radius doubles its slowdown width"),FMath::IsNearlyEqual(C->FlightTransitionWidth(Visual),InitialWidth*2));
    const FVector Center=Visual->GetActorLocation(), Command=-FVector::UpVector*4200;
    TestTrue(TEXT("An unmarked larger body also adapts local handling"),FMath::IsNearlyEqual(
        C->CruiseApproachMultiplier(Center+FVector::UpVector*C->BubbleRadius(Visual),Command,100,3,1),FMath::Sqrt(2.0),.001));
    Visual->SetActorScale3D(FVector(100)); C->CaptureAuthoredBodies(false);
    TestEqual(TEXT("Shrinking a mesh cannot remove the retained transition region"),C->FlightTransitionWidth(Visual),InitialWidth);
    TestEqual(TEXT("Near handling remains usable for a smaller body"),C->CruiseApproachMultiplier(Center,Command,100,3,1),1.0);
    Visual->SetActorScale3D(FVector(200)); C->CaptureAuthoredBodies(false);
    const double Inner=C->BubbleRadius(Visual);
    const FVector Half=Center+FVector::UpVector*(Inner+InitialWidth*.5);
    const double Gentle=C->CruiseApproachMultiplier(Half,Command,100,3,1);
    C->Bodies[0].FlightApproachExponent=1; C->CaptureAuthoredBodies(false);
    TestTrue(TEXT("Gentler attenuation retains more travel speed without shortening the region"),
        Gentle>C->CruiseApproachMultiplier(Half,Command,100,3,1)+1 && C->FlightTransitionWidth(Visual)==InitialWidth);
    C->Bodies[0].FlightApproachExponent=.1;
    C->Bodies[0].FlightAngularChangeDegreesPerSecond=0; C->Bodies[0].FlightRelativeAngularChangePerSecond=0;
    C->CaptureAuthoredBodies(false);
    TArray<double> Unadapted;
    for(int32 I=0;I<256;++I)
    {
        const double T=FMath::Pow((I+1)/256.0,3.0)*.99;
        Unadapted.Add(C->CruiseApproachMultiplier(Center+FVector::UpVector*(Inner+InitialWidth*T),Command,100,3,1));
    }
    C->Bodies[0].FlightAngularChangeDegreesPerSecond=8; C->Bodies[0].FlightRelativeAngularChangePerSecond=.65;
    C->CaptureAuthoredBodies(false);
    double BestRatio=1; FVector Probe=Half;
    for(int32 I=0;I<256;++I)
    {
        const double T=FMath::Pow((I+1)/256.0,3.0)*.99;
        const FVector P=Center+FVector::UpVector*(Inner+InitialWidth*T);
        const double Adapted=C->CruiseApproachMultiplier(P,Command,100,3,1);
        TestTrue(TEXT("Geometric adaptation preserves local control and only softens excess cruise speed"),Adapted>=1 && Adapted<=Unadapted[I]+1e-8);
        TestEqual(TEXT("Growth and shrinkage receive equal adaptation"),C->CruiseApproachMultiplier(P,-Command,100,3,1),Adapted);
        if(Adapted/Unadapted[I]<BestRatio) { BestRatio=Adapted/Unadapted[I]; Probe=P; }
    }
    TestTrue(TEXT("Actual compressed visual growth affects propulsion, not only integration or HUD"),BestRatio<.95);
    auto* M=F.Ship->GetFlightMovementComponent(); auto Stats=M->GetEffectiveStats();
    Stats.MaxMoveSpeed=4200; Stats.CruiseSpeedMultiplier=100; Stats.CruiseApproachExponent=.1f; Stats.bInstantVelocityResponse=true;
    M->SetEffectiveStats(Stats); F.Ship->InitializeForPlanetArrival(F.Planet);
    F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight); F.Ship->SetFlightTargetPlanet(nullptr);
    F.Ship->SetActorRotation(FRotationMatrix::MakeFromX(-FVector::UpVector).ToQuat());
    F.Ship->SetActorLocation(Probe); M->SetMoveInput(FVector2D(0,1)); M->TickComponent(.00001f,LEVELTICK_All,nullptr);
    const double Ordinary=M->Velocity.Size();
    F.Ship->SetActorLocation(Probe); M->SetBoosting(true); M->TickComponent(.00001f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Shift retains its authored ratio through geometric adaptation"),FMath::IsNearlyEqual(M->Velocity.Size()/Ordinary,double(Stats.BoostMultiplier),.001));
    M->SetMoveInput(FVector2D(1,0)); M->SetBoosting(false); F.Ship->SetActorLocation(Probe); M->TickComponent(.00001f,LEVELTICK_All,nullptr);
    const double Strafe=M->Velocity.Size();
    M->SetBoosting(true); F.Ship->SetActorLocation(Probe); M->TickComponent(.00001f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Shift does not alter unboosted strafe handling"),FMath::IsNearlyEqual(M->Velocity.Size(),Strafe,.01));
    TestFalse(TEXT("Adaptive unmarked flight never enables collision"),Visual->GetActorEnableCollision());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFlightInterferenceRegression,
    "JTS.Spacecraft.ExternalFlightInterference", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFlightInterferenceRegression::RunTest(const FString& Parameters)
{
    FShipTestWorld F;
    F.Planet->GetGameplaySurfaceActor()->FindComponentByClass<UStaticMeshComponent>()->SetMobility(EComponentMobility::Movable);
    auto* Field = F.World->SpawnActor<AStaticMeshActor>(FVector(500000,0,0),FRotator::ZeroRotator);
    Field->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
    Field->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Field->SetActorScale3D(FVector(20));
    Field->SetActorEnableCollision(false);
    auto* C = F.Manager->CompressedSpace.Get();
    FJTSCompressedCelestialBody Source; Source.Actor = F.Planet;
    FJTSCompressedCelestialBody Destination; Destination.Actor = Field;
    Destination.NavigationPositionKilometers = FVector(400000,0,0);
    Destination.Interference.bEnabled = true;
    C->Bodies = {Source,Destination};
    C->CaptureAuthoredBodies();
    auto* M = F.Ship->GetFlightMovementComponent();
    auto* I = F.Ship->GetInterferenceComponent();
    auto Stats = M->GetEffectiveStats();
    Stats.MaxMoveSpeed = 1000; Stats.CruiseSpeedMultiplier = 100;
    Stats.CruiseApproachExponent = 0; Stats.bInstantVelocityResponse = true;
    M->SetEffectiveStats(Stats);
    F.Ship->InitializeForPlanetArrival(F.Planet);
    F.Ship->SetFlightTargetPlanet(nullptr);
    F.Manager->SetTravelState(EJTSSpaceTravelState::SpaceFlight);
    const FVector Center = Field->GetActorLocation();
    const double Near = C->BubbleRadius(Field);
    const FVector Start = Center + FVector(0,0,Near + 18500);
    F.Ship->SetActorLocation(Start);
    F.Ship->SetActorRotation(FRotationMatrix::MakeFromXZ(-FVector::UpVector,FVector::ForwardVector).ToQuat());
    M->SetMoveInput(FVector2D(0,1));
    M->TickComponent(.7f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("A long crossing frame is intercepted before near-state switching"),I->IsControllingFlight());
    TestTrue(TEXT("The entry is exactly on the authored trigger shell"),FMath::IsNearlyEqual(
        FVector::Distance(F.Ship->GetActorLocation(),Center),Near + 18000,0.1));
    TestNull(TEXT("The excluded body is never acquired as a landing planet"),C->ContainingPlanet(F.Ship->GetActorLocation()));
    bool SawTurn = false, SawRetreat = false, SawRecovery = false;
    FVector TurnOrigin;
    double MinimumMargin = UE_DOUBLE_BIG_NUMBER;
    for (int32 Frame = 0; Frame < 600 && I->IsControllingFlight(); ++Frame)
    {
        if (I->GetPhase() == EJTSFlightInterferencePhase::Turning)
        {
            if (!SawTurn) TurnOrigin = F.Ship->GetActorLocation();
            SawTurn = true;
            TestTrue(TEXT("Turn remains in place without orbiting the planet"),F.Ship->GetActorLocation().Equals(TurnOrigin,.01));
        }
        SawRetreat |= I->GetPhase() == EJTSFlightInterferencePhase::Retreating;
        SawRecovery |= I->GetPhase() == EJTSFlightInterferencePhase::Recovering;
        // A held or forged pilot command cannot overwrite scripted attitude or velocity.
        M->SetMoveInput(FVector2D(1,1)); M->SetVerticalInput(-1); M->SetRollInput(1); M->SetBoosting(true);
        M->TickComponent(1.f/60,LEVELTICK_All,nullptr);
        MinimumMargin = FMath::Min(MinimumMargin,FVector::Distance(F.Ship->GetActorLocation(),Center)-Near);
    }
    TestTrue(TEXT("Braking, stationary turn, retreat and recovery all execute"),SawTurn && SawRetreat && SawRecovery);
    TestTrue(TEXT("Braking cannot drift through the reserved safety margin"),MinimumMargin >= 2999.9);
    TestFalse(TEXT("Manual control returns within the authored sequence duration"),I->IsControllingFlight());
    TestTrue(TEXT("The nose faces radially outward regardless of world Z"),FVector::DotProduct(
        F.Ship->GetActorForwardVector(),(F.Ship->GetActorLocation()-Center).GetSafeNormal()) > .999);
    TestTrue(TEXT("The glide ends beyond the trigger, with no residual pilot or narrative velocity"),
        FVector::Distance(F.Ship->GetActorLocation(),Center)>Near+18000 && M->Velocity.IsNearlyZero());
    const FVector Released = F.Ship->GetActorLocation();
    M->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Pre-takeover inputs cannot resume themselves"),F.Ship->GetActorLocation().Equals(Released,.01));
    M->SetMoveInput(FVector2D(0,1)); M->TickComponent(.1f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("Fresh pilot input moves normally after release"),FVector::Distance(F.Ship->GetActorLocation(),Center)>FVector::Distance(Released,Center));
    FVector Entry;
    TestFalse(TEXT("An outward departure never triggers the field"),I->InterceptSegment(Released,Released+FVector(0,0,10000),Entry));
    TestFalse(TEXT("A tangent flyby outside the shell stays under pilot control"),I->InterceptSegment(
        Center+FVector(-100000,Near+20000,0),Center+FVector(100000,Near+20000,0),Entry));
    TestTrue(TEXT("Another attempt cannot bypass the exclusion during cooldown"),I->InterceptSegment(Released,Center,Entry));
    F.Ship->SetActorLocation(Entry);
    M->TickComponent(10,LEVELTICK_All,nullptr);
    TestFalse(TEXT("A long simulation frame completes without a stuck control lock"),I->IsControllingFlight());
    TestTrue(TEXT("Long-frame recovery remains outside near space"),FVector::Distance(F.Ship->GetActorLocation(),Center)>Near);
    TestTrue(TEXT("The sequence is independent of physical collision on the background"),!Field->GetActorEnableCollision());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMoonLandingMapRegression, "JTS.Spacecraft.MoonLandingMap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMoonLandingMapRegression::RunTest(const FString& Parameters)
{
	UWorld* const SourceMap = LoadObject<UWorld>(nullptr, TEXT("/Game/Space/Maps/L_SpaceWorld.L_SpaceWorld"));
	if (!TestNotNull(TEXT("SpaceWorld map asset loads"), SourceMap)
		|| !TestNotNull(TEXT("SpaceWorld persistent level exists"), SourceMap->PersistentLevel.Get()))
	{
		return false;
	}

	AJTSPlanetAnchor* SourceMoon = nullptr;
	for (AActor* const Actor : SourceMap->PersistentLevel->Actors)
	{
		if (AJTSPlanetAnchor* const CandidateAnchor = Cast<AJTSPlanetAnchor>(Actor);
			IsValid(CandidateAnchor) && CandidateAnchor->GetPlanetId() == TEXT("Moon"))
		{
			SourceMoon = CandidateAnchor;
			break;
		}
	}
	if (!TestNotNull(TEXT("Moon anchor exists in L_SpaceWorld"), SourceMoon))
	{
		return false;
	}

	UPrimitiveComponent* const SourceSurfaceComp = SourceMoon->GetGameplaySurfaceComponent();
	UStaticMeshComponent* const SourceSurfaceMeshComp = Cast<UStaticMeshComponent>(SourceSurfaceComp);
	if (!TestNotNull(TEXT("Moon resolves a valid StaticMesh surface component"), SourceSurfaceMeshComp)
		|| !TestNotNull(TEXT("Moon resolved gameplay surface has non-null StaticMesh"), SourceSurfaceMeshComp->GetStaticMesh().Get()))
	{
		return false;
	}

	AJTSPlanetArrivalAnchor* SourceArrival = nullptr;
	TArray<FVector> ObstacleLocations;
	for (AActor* const Actor : SourceMap->PersistentLevel->Actors)
	{
		if (!IsValid(Actor) || Actor == SourceMoon || Actor == SourceMoon->GetGameplaySurfaceActor())
		{
			continue;
		}
		if (AJTSPlanetArrivalAnchor* const CandidateSite = Cast<AJTSPlanetArrivalAnchor>(Actor))
		{
			bool bMatchesMoon = CandidateSite->GetPlanetAnchor() == SourceMoon;
			if (!bMatchesMoon)
			{
				if (const FNameProperty* const PlanetIdProp = FindFProperty<FNameProperty>(CandidateSite->GetClass(), TEXT("PlanetId")))
				{
					bMatchesMoon = PlanetIdProp->GetPropertyValue_InContainer(CandidateSite) == TEXT("Moon");
				}
			}
			if (bMatchesMoon && (!SourceArrival || CandidateSite->GetPriority() > SourceArrival->GetPriority()))
			{
				SourceArrival = CandidateSite;
			}
		}
		if (FVector::Distance(Actor->GetActorLocation(), SourceMoon->GetActorLocation()) < 50000.0)
		{
			if (!Actor->IsA<AJTSPlanetArrivalAnchor>() && !Actor->IsA<AJTSPlanetAnchor>())
			{
				ObstacleLocations.Add(Actor->GetActorLocation());
			}
		}
	}
	if (!TestNotNull(TEXT("Moon has a configured PlanetArrivalAnchor"), SourceArrival))
	{
		return false;
	}

	const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false)
		.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
	UWorld* const World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
	GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
	World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	World->InitializeActorsForPlay(FURL());
	auto Cleanup = [&]()
	{
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AStaticMeshActor* const Ground = World->SpawnActor<AStaticMeshActor>(
		AStaticMeshActor::StaticClass(), SourceSurfaceMeshComp->GetOwner()->GetActorTransform(), SpawnParams);
	Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Ground->GetStaticMeshComponent()->SetStaticMesh(SourceSurfaceMeshComp->GetStaticMesh());
	Ground->GetStaticMeshComponent()->SetCollisionProfileName(SourceSurfaceMeshComp->GetCollisionProfileName());
	Ground->GetStaticMeshComponent()->SetCollisionEnabled(SourceSurfaceMeshComp->GetCollisionEnabled());
	Ground->GetStaticMeshComponent()->SetWorldTransform(SourceSurfaceMeshComp->GetComponentTransform());
	Ground->GetStaticMeshComponent()->UpdateBounds();
	Ground->GetStaticMeshComponent()->RecreatePhysicsState();

	AJTSPlanetAnchor* const Moon = World->SpawnActor<AJTSPlanetAnchor>(
		AJTSPlanetAnchor::StaticClass(), SourceMoon->GetActorTransform(), SpawnParams);
	FindFProperty<FNameProperty>(Moon->GetClass(), TEXT("PlanetId"))->SetPropertyValue_InContainer(Moon, TEXT("Moon"));
	FindFProperty<FFloatProperty>(Moon->GetClass(), TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Moon, SourceMoon->GetApproximateRadius());
	FindFProperty<FObjectProperty>(Moon->GetClass(), TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Moon, Ground);
	FindFProperty<FObjectProperty>(Moon->GetClass(), TEXT("GameplaySurfaceComponent"))->SetObjectPropertyValue_InContainer(Moon, Ground->GetStaticMeshComponent());

	UClass* const ShipClass = LoadClass<AJTSSpacecraftActor>(nullptr, TEXT("/Game/Space/Ships/TwinforkR1/BP_Twinfork_R1.BP_Twinfork_R1_C"));
	if (!TestNotNull(TEXT("BP_Twinfork_R1 class loads"), ShipClass))
	{
		Cleanup();
		return false;
	}

	const FTransform ArrivalTransform = SourceArrival->GetSpacecraftArrivalTransform();
	AJTSSpacecraftActor* const Ship = World->SpawnActor<AJTSSpacecraftActor>(ShipClass, ArrivalTransform.GetLocation(), ArrivalTransform.GetRotation().Rotator(), SpawnParams);
	if (!TestNotNull(TEXT("Twinfork spawns for Moon map check"), Ship))
	{
		Cleanup();
		return false;
	}
	Ship->DispatchBeginPlay();
	Ship->InitializeForPlanetArrival(Moon);

	UJTSSpacecraftLandingSupportComponent* const Support = Ship->GetLandingSupportComponent();
	FJTSPlanetLandingValidationResult FitResult;
	// TransferExpedition projects the airborne arrival marker along local gravity before fitting the feet.
	FJTSPlanetSurfaceFrame ArrivalGround;
	const auto* ProbeProperty = FindFProperty<FFloatProperty>(AJTSPlanetLandingManager::StaticClass(), TEXT("InitialGroundProbeDistance"));
	if (!TestNotNull(TEXT("Landing manager defines the arrival probe distance"), ProbeProperty))
	{
		Cleanup();
		return false;
	}
	const float ProbeDistance = ProbeProperty->GetPropertyValue_InContainer(GetDefault<AJTSPlanetLandingManager>());
	if (!TestTrue(TEXT("Moon arrival marker resolves onto the gameplay surface"),
		Moon->GetSurfaceFrameAlongGravity(ArrivalTransform.GetLocation(), ProbeDistance,
			ArrivalTransform.GetUnitAxis(EAxis::X), ArrivalGround)))
	{
		Cleanup();
		return false;
	}
	const bool bFitOk = Support->FitAtSurface(Moon, ArrivalGround.Location, ArrivalGround.Forward, FitResult);
	if (!bFitOk || !FitResult.bIsValid)
	{
		UE_LOG(LogTemp, Warning, TEXT("MoonLandingMap initial arrival failed: Failure=%d ArrivalLoc=%s"),
			static_cast<int32>(FitResult.Failure), *ArrivalTransform.GetLocation().ToCompactString());

		const FVector UpDir = (ArrivalTransform.GetLocation() - Moon->GetActorLocation()).GetSafeNormal();
		FVector TangentA, TangentB;
		UpDir.FindBestAxisVectors(TangentA, TangentB);
		int32 LoggedCandidates = 0;
		for (float Radius = 250.0f; Radius <= 10000.0f && LoggedCandidates < 10; Radius += 250.0f)
		{
			for (int32 AngleIdx = 0; AngleIdx < 32 && LoggedCandidates < 10; ++AngleIdx)
			{
				const float AngleRad = FMath::DegreesToRadians(AngleIdx * (360.0f / 32.0f));
				const FVector Offset = (TangentA * FMath::Cos(AngleRad) + TangentB * FMath::Sin(AngleRad)) * Radius;
				const FVector QueryDir = ((ArrivalTransform.GetLocation() + Offset) - Moon->GetActorLocation()).GetSafeNormal();
				const FVector HighPoint = Moon->GetActorLocation() + QueryDir * (SourceMoon->GetApproximateRadius() + 12000.0f);
				FJTSPlanetSurfaceHit Hit;
				if (!Moon->ProbeSurfaceAlongGravity(HighPoint, 20000.0f, Hit))
				{
					continue;
				}
				const bool bNearObstacle = ObstacleLocations.ContainsByPredicate([&Hit](const FVector& Loc)
				{
					return FVector::DistSquared(Loc, Hit.ImpactPoint) < FMath::Square(900.0f);
				});
				if (bNearObstacle)
				{
					continue;
				}
				const FVector BaseTangent = FVector::VectorPlaneProject(TangentA, Hit.ImpactNormal).GetSafeNormal();
				for (int32 YawIdx = 0; YawIdx < 8; ++YawIdx)
				{
					const FVector CandidateForward = BaseTangent.RotateAngleAxis(YawIdx * 45.0f, Hit.ImpactNormal);
					FJTSPlanetLandingValidationResult CandResult;
					if (Support->FitAtSurface(Moon, Hit.ImpactPoint, CandidateForward, CandResult)
						&& CandResult.bIsValid
						&& Ship->CanOccupyLandingTransform(CandResult.LandingTransform))
					{
						const FTransform HoverXform(CandResult.LandingTransform.GetRotation(),
							CandResult.LandingTransform.GetLocation() + Hit.ImpactNormal * 350.0);
						Ship->SnapSpacecraftToSurfaceTransform(Moon, HoverXform);
						FJTSPlanetLandingValidationResult FindResult;
						const bool bFound = Support->FindLanding(Moon, true, FindResult) && FindResult.bIsValid;
						if (bFound)
						{
							UE_LOG(LogTemp, Warning, TEXT("MOON_FLAT_CANDIDATE #%d Dist=%.0f GroundLoc=(%.2f, %.2f, %.2f) AnchorRot=(P=%.4f, Y=%.4f, R=%.4f) Margin=%.1f"),
								LoggedCandidates,
								Radius,
								Hit.ImpactPoint.X, Hit.ImpactPoint.Y, Hit.ImpactPoint.Z,
								CandResult.LandingTransform.Rotator().Pitch,
								CandResult.LandingTransform.Rotator().Yaw,
								CandResult.LandingTransform.Rotator().Roll,
								FindResult.StabilityMargin);
							++LoggedCandidates;
							break;
						}
					}
				}
			}
		}
	}

	TestTrue(TEXT("BP_Twinfork_R1 passes FitAtSurface at Moon arrival anchor"), bFitOk && FitResult.bIsValid);
	if (bFitOk && FitResult.bIsValid)
	{
		TestTrue(TEXT("BP_Twinfork_R1 hull clears Moon terrain at arrival fit pose"),
			Ship->CanOccupyLandingTransform(FitResult.LandingTransform));
		TestTrue(TEXT("Twinfork parks on the authored Moon surface frame"),
			Ship->SnapSpacecraftToSurfaceTransform(Moon, ArrivalGround.Transform));
		TestEqual(TEXT("All four feet contact the Moon"), Support->GetFootContacts().Num(), 4);
		Ship->SetActorTransform(ArrivalTransform, false, nullptr, ETeleportType::TeleportPhysics);
		FJTSPlanetLandingValidationResult FindResult;
		TestTrue(TEXT("BP_Twinfork_R1 FindLanding succeeds above Moon arrival anchor"),
			Support->FindLanding(Moon, true, FindResult) && FindResult.bIsValid);
	}

	Cleanup();
	return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMoonColonyDeferralAndManualLandingRegression, "JTS.Moon.ColonyDeferralAndManualLandingActivation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMoonColonyDeferralAndManualLandingRegression::RunTest(const FString& Parameters)
{
	FShipTestWorld Fixture;
	if (!TestNotNull(TEXT("Test world created"), Fixture.World))
	{
		return false;
	}

	// 1. Empty StaticMeshComponent on PlanetAnchor falls through cleanly to GameplaySurfaceActor.
	UStaticMeshComponent* const EmptyComp = NewObject<UStaticMeshComponent>(Fixture.Planet, TEXT("EmptySurfacePlaceholder"));
	EmptyComp->RegisterComponent();
	EmptyComp->SetCollisionProfileName(TEXT("BlockAll"));
	FindFProperty<FObjectProperty>(Fixture.Planet->GetClass(), TEXT("GameplaySurfaceComponent"))
		->SetObjectPropertyValue_InContainer(Fixture.Planet, EmptyComp);
	UPrimitiveComponent* const ResolvedSurface = Fixture.Planet->GetGameplaySurfaceComponent();
	AStaticMeshActor* const GroundActor = Cast<AStaticMeshActor>(Fixture.Planet->GetGameplaySurfaceActor());
	TestEqual(TEXT("PlanetAnchor skips empty StaticMeshComponent placeholder and returns valid GameplaySurfaceActor geometry"),
		ResolvedSurface, Cast<UPrimitiveComponent>(GroundActor ? GroundActor->GetStaticMeshComponent() : nullptr));

	// 2. ColonyNest assigned a SurfaceController defers activation until SurfaceController activates it.
	AActor* const MockController = Fixture.World->SpawnActor<AActor>();
	AJTSPlanetColonyNest* const DeferredColony = Fixture.World->SpawnActor<AJTSPlanetColonyNest>();
	FindFProperty<FObjectProperty>(DeferredColony->GetClass(), TEXT("Planet"))
		->SetObjectPropertyValue_InContainer(DeferredColony, Fixture.Planet);
	FindFProperty<FObjectProperty>(DeferredColony->GetClass(), TEXT("SurfaceController"))
		->SetObjectPropertyValue_InContainer(DeferredColony, MockController);
	DeferredColony->DispatchBeginPlay();
	TestFalse(TEXT("Colony with SurfaceController waits before Moon activates"), DeferredColony->IsColonyActivated());
	DeferredColony->ActivateColony(Fixture.Planet, MockController);
	TestTrue(TEXT("Colony activates once SurfaceController activates it"), DeferredColony->IsColonyActivated());
	DeferredColony->DeactivateColony();
	TestFalse(TEXT("Colony deactivates cleanly on shutdown"), DeferredColony->IsColonyActivated());

	// 3. LandingManager broadcasts OnSpacecraftLanded on manual landing completion.
	AJTSPlanetLandingManager* const LandingManager = Fixture.World->SpawnActor<AJTSPlanetLandingManager>();
	LandingManager->DispatchBeginPlay();
	AJTSSpacecraftActor* ObservedShip = nullptr;
	AJTSPlanetAnchor* ObservedPlanet = nullptr;
	int32 CallbackCount = 0;
	LandingManager->OnSpacecraftLanded().AddLambda([&](AJTSSpacecraftActor* LandedShip, AJTSPlanetAnchor* LandedPlanet)
	{
		ObservedShip = LandedShip;
		ObservedPlanet = LandedPlanet;
		++CallbackCount;
	});
	LandingManager->NotifySpacecraftLanded(Fixture.Ship, Fixture.Planet);
	TestEqual(TEXT("LandingManager fires OnSpacecraftLanded exactly once"), CallbackCount, 1);
	TestEqual(TEXT("OnSpacecraftLanded reports landed spacecraft"), ObservedShip, Fixture.Ship);
	TestEqual(TEXT("OnSpacecraftLanded reports landed planet"), ObservedPlanet, Fixture.Planet);

	return !HasAnyErrors();
}

#endif
