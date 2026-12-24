#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/JTSBreachSwarmDirector.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Widgets/SWidget.h"
#include "UObject/UnrealType.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSStaminaComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Player/JTSPlayerState.h"
#include "space/World/JTSSpaceDebugTravelManager.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSPrototypeHUDWidget.h"
#include "space/UI/JTSSpaceDebugWidget.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityController.h"

namespace
{
	struct FDebugTestWorld
	{
		UWorld* World;
		FDebugTestWorld()
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
				.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
		}
		~FDebugTestWorld() { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSInventoryMouseTransactionTest, "JTS.Debug.InventoryMouseTransactions",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSInventoryMouseTransactionTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	auto* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	auto* Inventory = Character->GetInventoryComponent();
	Inventory->TryAddItemById(EJTSItemId::WaistLamp);
	const auto Lamp = Inventory->GetItemAtSlot(0);
	TestFalse(TEXT("Fixture contains a real instance"), Lamp.IsEmpty());
	Inventory->ServerMoveInventorySlot(0, FGuid::NewGuid(), 1, FGuid());
	TestEqual(TEXT("A stale drag cannot move a different item"), Inventory->GetItemAtSlot(0).InstanceId, Lamp.InstanceId);
	Inventory->ServerMoveInventorySlot(0, Lamp.InstanceId, 1, FGuid());
	TestTrue(TEXT("Source becomes empty"), Inventory->GetItemAtSlot(0).IsEmpty());
	TestEqual(TEXT("Payload identity survives move"), Inventory->GetItemAtSlot(1).InstanceId, Lamp.InstanceId);
	Inventory->ServerEquipInventorySlot(0, Lamp.InstanceId);
	TestEqual(TEXT("Stale equip cannot select emptied source"), Inventory->GetSelectedQuickbarSlot(), 1);
	Inventory->ServerEquipInventorySlot(1, Lamp.InstanceId);
	TestTrue(TEXT("Right-click equip lights the belt lamp"), Inventory->IsWaistLampEquipped());
	Inventory->ServerDropInventorySlot(1, FGuid::NewGuid());
	TestEqual(TEXT("Stale drop preserves inventory"), Inventory->GetItemAtSlot(1).InstanceId, Lamp.InstanceId);
	Inventory->ServerMoveInventorySlot(1, Lamp.InstanceId, 99, FGuid());
	TestEqual(TEXT("Out of range destination rejected"), Inventory->GetUsedSlotCount(), 1);
	Inventory->ServerDropInventorySlot(1, Lamp.InstanceId);
	TestEqual(TEXT("A failed world drop preserves the carried payload"), Inventory->GetItemAtSlot(1).InstanceId, Lamp.InstanceId);
	auto* Ground = Fixture.World->SpawnActor<AStaticMeshActor>();
	Ground->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
	Ground->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
	Ground->SetActorLocation(FVector(0, 0, -100));
	Ground->SetActorScale3D(FVector(100, 100, 1));
	Inventory->ServerDropInventorySlot(1, Lamp.InstanceId);
	TestTrue(TEXT("Valid drop removes the complete carried payload"), Inventory->GetItemAtSlot(1).IsEmpty());
	TestFalse(TEXT("Dropped lamp no longer remains equipped"), Inventory->IsWaistLampEquipped());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDebugTravelAuthorityTest, "JTS.Debug.TravelAuthority",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDebugTravelAuthorityTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	auto* Debug = Fixture.World->SpawnActor<AJTSSpaceDebugTravelManager>();
	auto* Controller = Fixture.World->SpawnActor<AJTSPlayerController>();
	auto* State = Fixture.World->SpawnActor<AJTSPlayerState>();
	FindFProperty<FObjectProperty>(Controller->GetClass(), TEXT("PlayerState"))->SetObjectPropertyValue_InContainer(Controller, State);
	TestFalse(TEXT("Non-host cannot mutate shared travel"), Debug->CanUse(Controller));
	State->SetExpeditionHost(true);
	TestTrue(TEXT("Host can use enabled development controls"), Debug->CanUse(Controller));
	TestFalse(TEXT("An arbitrary planet is never implicitly a debug destination"), Debug->ContainsDestination(TEXT("UnconfiguredPlanet")));
	TestFalse(TEXT("None is never a valid destination"), Debug->ContainsDestination(NAME_None));
	auto* Permits = FindFProperty<FArrayProperty>(Debug->GetClass(), TEXT("AccessPermits"))->ContainerPtrToValuePtr<TArray<FJTSDebugAccessPermit>>(Debug);
	FJTSDebugAccessPermit Permit; Permit.ItemId = TEXT("TestPlanetAccess"); Permit.DeviceItemId = EJTSItemId::PortableCommunicator;
	Permits->Add(Permit);
	TestNotNull(TEXT("Configured planet permit is available"), Debug->FindAccessPermit(Permit.ItemId));
	TestNull(TEXT("Arbitrary permit cannot be granted"), Debug->FindAccessPermit(TEXT("UnconfiguredPermit")));
	TestNull(TEXT("None is never a permit"), Debug->FindAccessPermit(NAME_None));
	FindFProperty<FBoolProperty>(Debug->GetClass(), TEXT("bEnabled"))->SetPropertyValue_InContainer(Debug, false);
	TestFalse(TEXT("Disabled controls reject the host as well"), Debug->CanUse(Controller));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDebugDeviceCredentialTest, "JTS.Debug.PhysicalDeviceCredentials",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDebugDeviceCredentialTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	auto* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	auto* Inventory = Character->GetInventoryComponent();
	Inventory->TryAddItemById(EJTSItemId::PortableCommunicator);
	Inventory->TryAddItemById(EJTSItemId::WaistLamp);
	const auto Device = Inventory->GetItemAtSlot(0);
	const auto Selected = Inventory->GetSelectedQuickbarSlot();
	const FName Permit(TEXT("TestPlanetAccess"));
	TestTrue(TEXT("Already carried device receives the permit"), Inventory->RecordItemCredential(EJTSItemId::PortableCommunicator, Permit));
	TestEqual(TEXT("Programming preserves physical identity"), Inventory->GetItemAtSlot(0).InstanceId, Device.InstanceId);
	TestEqual(TEXT("Programming preserves selection"), Inventory->GetSelectedQuickbarSlot(), Selected);
	TestTrue(TEXT("Other item types remain unchanged"), Inventory->GetItemAtSlot(1).CredentialIds.IsEmpty());
	TestFalse(TEXT("Repeated grant cannot duplicate payload"), Inventory->RecordItemCredential(EJTSItemId::PortableCommunicator, Permit));
	TestEqual(TEXT("One credential recorded"), Inventory->GetItemAtSlot(0).CredentialIds.Num(), 1);
	TestFalse(TEXT("Empty credential rejected"), Inventory->RecordItemCredential(EJTSItemId::PortableCommunicator, NAME_None));
	Character->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("Client cannot program a carried device"), Inventory->RecordItemCredential(EJTSItemId::PortableCommunicator, TEXT("ClientPermit")));
	Character->SetRole(ROLE_Authority);
	auto* Pickup = Fixture.World->SpawnActor<AJTSWorldPickupActor>(); Pickup->InitializeItemInstance(Device);
	TestTrue(TEXT("Dropped device receives the permit"), Pickup->RecordItemCredential(EJTSItemId::PortableCommunicator, Permit));
	TestFalse(TEXT("Dropped payload deduplicates grants"), Pickup->RecordItemCredential(EJTSItemId::PortableCommunicator, Permit));
	Pickup->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("Client cannot program a dropped device"), Pickup->RecordItemCredential(EJTSItemId::PortableCommunicator, TEXT("ClientPermit")));
	Pickup->SetRole(ROLE_Authority);
	auto* State = Fixture.World->SpawnActor<AJTSPlayerState>(); State->TryStorePurchasedItem(Device);
	const auto LockerBefore = State->GetShipLockerSlot(0);
	TestTrue(TEXT("Stored device receives the permit"), State->RecordLockerItemCredential(EJTSItemId::PortableCommunicator, Permit));
	TestEqual(TEXT("Locker retains item identity"), State->GetShipLockerSlot(0).StandardItem.InstanceId, Device.InstanceId);
	TestEqual(TEXT("Locker retains its transfer token"), State->GetShipLockerSlot(0).SlotToken, LockerBefore.SlotToken);
	TestFalse(TEXT("Stored payload deduplicates grants"), State->RecordLockerItemCredential(EJTSItemId::PortableCommunicator, Permit));
	State->SetRole(ROLE_SimulatedProxy);
	TestFalse(TEXT("Client cannot program a stored device"), State->RecordLockerItemCredential(EJTSItemId::PortableCommunicator, TEXT("ClientPermit")));
	State->SetRole(ROLE_Authority);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDebugMaxAbilitiesTest, "JTS.Debug.MaxAbilities",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDebugMaxAbilitiesTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	Fixture.World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	Fixture.World->SetGameMode(FURL(nullptr, TEXT("/Temp/DebugAbilities?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute));
	auto* Controller = Fixture.World->SpawnActor<AJTSPlayerController>();
	auto* State = Fixture.World->SpawnActor<AJTSPlayerState>();
	FindFProperty<FObjectProperty>(Controller->GetClass(), TEXT("PlayerState"))->SetObjectPropertyValue_InContainer(Controller, State);
	auto* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	auto* Health = Character->GetHealthComponent();
	auto* Stamina = Character->GetStaminaComponent();
	const int32 SlotsBefore = Character->GetInventoryComponent()->GetInventoryCapacity();
	const float SpeedBefore = Character->GetCharacterMovement()->MaxWalkSpeed;
	const float HealthBefore = Health->GetMaxHealth();
	Health->ApplyDamage(HealthBefore * 0.4f, nullptr, nullptr);
	Stamina->Spend(20.f);
	Controller->ServerRequestDebugMaxAbilities();
	TestFalse(TEXT("Missing debug manager rejects the RPC"), State->AreAbilityRanksMaxed());
	auto* Debug = Fixture.World->SpawnActor<AJTSSpaceDebugTravelManager>();
	Controller->ServerRequestDebugMaxAbilities();
	TestTrue(TEXT("All six ranks maxed through the owning controller"), State->AreAbilityRanksMaxed());
	TestEqual(TEXT("Inventory capacity updated"), Character->GetInventoryComponent()->GetInventoryCapacity(),
		SlotsBefore + FJTSPlayerProgressionRules::GetInventorySlotBonus(FJTSPlayerProgressionRules::MaximumAbilityRank));
	TestTrue(TEXT("Movement speed and health capacity updated"), Character->GetCharacterMovement()->MaxWalkSpeed > SpeedBefore
		&& Health->GetMaxHealth() > HealthBefore);
	TestEqual(TEXT("Health refilled"), Health->GetHealth(), Health->GetMaxHealth());
	TestEqual(TEXT("Maximum stamina updated"), Stamina->GetMaxStamina(), FJTSPlayerProgressionRules::GetMaxStamina(FJTSPlayerProgressionRules::MaximumAbilityRank));
	TestEqual(TEXT("Stamina refilled"), Stamina->GetCurrentStamina(), Stamina->GetMaxStamina());
	FindFProperty<FBoolProperty>(Debug->GetClass(), TEXT("bEnabled"))->SetPropertyValue_InContainer(Debug, false);
	Health->ApplyDamage(HealthBefore * 0.4f, nullptr, nullptr, true);
	Controller->ServerRequestDebugMaxAbilities();
	TestTrue(TEXT("Disabled debug cannot refill health"), Health->GetHealth() < Health->GetMaxHealth());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDebugVermicakeTest, "JTS.Debug.Vermicake",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDebugVermicakeTest::RunTest(const FString& Parameters)
{
	auto* Game = NewObject<UGameInstance>(GEngine);
	Game->InitializeStandalone();
	auto* World = Game->GetWorld();
	ON_SCOPE_EXIT
	{
		Game->Shutdown();
		World->DestroyWorld(false);
		GEngine->DestroyWorldContext(World);
	};
	const FURL URL(nullptr, TEXT("/Temp/DebugVermicake?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	auto* Shared = World->SpawnActor<AJTSGameState>();
	World->SetGameState(Shared);
	auto* Expedition = Game->GetSubsystem<UJTSExpeditionSubsystem>();
	auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
	auto* Controller = World->SpawnActor<AJTSPlayerController>();
	Controller->SetPlayer(NewObject<ULocalPlayer>(GEngine));
	auto* State = World->SpawnActor<AJTSPlayerState>();
	FindFProperty<FObjectProperty>(Controller->GetClass(), TEXT("PlayerState"))->SetObjectPropertyValue_InContainer(Controller, State);
	auto* Character = World->SpawnActor<AJTSCharacter>();
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	auto* Inventory = Character->GetInventoryComponent();
	constexpr auto Id = EJTSItemId::Vermicake;
	TestEqual(TEXT("Item definition"), UJTSItemDefinitionLibrary::GetItemDisplayName(Id).ToString(), FString(TEXT("蠕窝")));
	auto* Debug = World->SpawnActor<AJTSSpaceDebugTravelManager>();
	FJTSDebugStageShortcut Solar;
	Solar.Id = TEXT("TestSolar");
	Solar.FacilityFlags = {AJTSWindrowTurner::PowerFlag};
	Solar.bBMUpgradePrerequisite = true;
	FindFProperty<FArrayProperty>(Debug->GetClass(), TEXT("StageShortcuts"))->ContainerPtrToValuePtr<TArray<FJTSDebugStageShortcut>>(Debug)->Add(Solar);
    auto* Mine=World->SpawnActor<AJTSMineSettlement>();
    Mine->RailFlag=TEXT("TestRail");
    Mine->LeverFlag=TEXT("TestLever");
    auto& Bed=Expedition->GetMutableSnapshot().Mine;
    Controller->ServerRequestDebugStageShortcut(JTSReclaimDebug::Five);
    Controller->ServerRequestDebugStageShortcut(JTSReclaimDebug::Rail);
    TestTrue(TEXT("Non-host cannot change reclamation"),Bed.Worms==0 && !Debug->GetReclaimState().bRail);
	Controller->ServerRequestDebugVermicake(10);
	TestFalse(TEXT("Non-host cannot enable power or deposit"), Solar.IsActive(*Shared) || Battery.HasFuel());
	State->SetExpeditionHost(true);
	Controller->ServerRequestDebugVermicake(1);
	TestFalse(TEXT("Unsupported delta rejected"), Solar.IsActive(*Shared) || Battery.HasFuel());

	auto* Widget = CreateWidget<UJTSSpaceDebugWidget>(Controller);
	if (!TestNotNull(TEXT("Debug panel"), Widget)) return false;
	const auto SlateWidget = Widget->TakeWidget();
	auto* AddTen = Cast<UButton>(Widget->GetWidgetFromName(TEXT("DebugVermicake+10")));
	auto* AddHundred = Cast<UButton>(Widget->GetWidgetFromName(TEXT("DebugVermicake+100")));
	auto* RemoveTen = Cast<UButton>(Widget->GetWidgetFromName(TEXT("DebugVermicake-10")));
	auto* RemoveHundred = Cast<UButton>(Widget->GetWidgetFromName(TEXT("DebugVermicake-100")));
	if (!TestTrue(TEXT("All four controls"), AddTen && AddHundred && RemoveTen && RemoveHundred)) return false;
    {
        using namespace JTSReclaimDebug;
        auto Click=[&](FName Id)
        {
            auto* Button=Cast<UButton>(Widget->GetWidgetFromName(Id));
            if (TestNotNull(*Id.ToString(),Button)) Button->OnClicked.Broadcast();
        };
        Click(Scent);
        TestEqual(TEXT("Real pheromone in backpack"),Inventory->GetItemCount(EJTSItemId::WormKingPheromone),1);
        Click(Scent);
        TestEqual(TEXT("Remove pheromone"),Inventory->GetItemCount(EJTSItemId::WormKingPheromone),0);
        Click(Rail);
        TestTrue(TEXT("Rail installs lever and runs"),Shared->FacilityFlagIds.Contains(Mine->LeverFlag) &&
            Shared->FacilityFlagIds.Contains(Mine->RailFlag) && Debug->GetReclaimState().bRail);
        Click(Rail);
        TestTrue(TEXT("Pause preserves lever"),!Shared->FacilityFlagIds.Contains(Mine->RailFlag) &&
            Shared->FacilityFlagIds.Contains(Mine->LeverFlag));
        for (FName ControlId : {CakeUp, CakeDown, CakeTen, CakeMinusTen, HubJump, BedJump})
            TestNotNull(*ControlId.ToString(), Cast<UButton>(Widget->GetWidgetFromName(ControlId)));
        Click(Five); Click(More); Click(Less);
        TestEqual(TEXT("Adjust actual soil population"),Bed.Worms,5);
        Click(MinusFive);
        Controller->ServerRequestDebugStageShortcut(Less);
        TestEqual(TEXT("No negative population"),Bed.Worms,0);
        for(int32 I=0;I<6;++I) { Click(PlowUp); Click(ChainUp); }
        TestTrue(TEXT("Both rank caps and replicated blower"),Bed.Plow==4 && Shared->GetMarsBMBattery().ChainTier()==5);
        for(int32 I=0;I<6;++I) { Click(PlowDown); Click(ChainDown); }
        TestTrue(TEXT("No BM XP, parts or boss changes"),Bed.Plow==1 && Battery.ChainTier()==0 &&
            Battery.Level==0 && Bed.Wallet.X==32 && !Battery.bWormKingDefeated);
    }
	TestFalse(TEXT("Empty inventory disables both removals"), RemoveTen->GetIsEnabled() || RemoveHundred->GetIsEnabled());
	AddTen->OnClicked.Broadcast();
	TestTrue(TEXT("Cold start brings the terminal online"), Solar.IsActive(*Shared) && Battery.bPowered);
	TestTrue(TEXT("Ten base blocks earn normal upgrade choices"), Battery.Level >= 1 && Battery.Level <= 2
		&& Battery.PendingOffers.Num() == Battery.Level);
	TestEqual(TEXT("No item granted"), Inventory->GetItemCount(Id), 0);
	TestEqual(TEXT("Shared terminal updated"), Shared->GetMarsBMBattery().ReserveSeconds, Battery.ReserveSeconds);

	const int32 Capacity = Inventory->GetInventoryCapacity() * Inventory->GetEffectiveStackLimit(Id);
	TestTrue(TEXT("Fill the backpack"), Inventory->TryAddItemById(Id, Capacity));
	Widget->Refresh();
	TestTrue(TEXT("Full backpack allows both deposits"), AddTen->GetIsEnabled() && AddHundred->GetIsEnabled());
	Battery.Level = 19;
	Battery.XP = Battery.XPFraction = 0;
	Battery.PendingOffers.Reset();
	Battery.UpgradeStacks.SetNumZeroed(int32(EJTSBMUpgrade::Count));
	Battery.UpgradeStacks[int32(EJTSBMUpgrade::AverageBlockWeight)] = 4;
	Battery.UpgradeStacks[int32(EJTSBMUpgrade::BatchDepositBonus)] = 1;
	const int32 Before = Battery.WeightToNextUpgrade();
	const float Reserve = Battery.ReserveSeconds;
	AddHundred->OnClicked.Broadcast();
	const int32 Grams = Before - Battery.WeightToNextUpgrade();
	TestTrue(TEXT("100 upgraded blocks use 1.75-2.25kg each including possible 3x amber"), Grams >= 175000 && Grams <= 675000);
	TestTrue(TEXT("Batch charge applies"), Battery.ReserveSeconds - Reserve >=
		Grams / 1000.f * (Battery.ChargePerKilogram() + Battery.BatchChargeBonusPerKilogram()) - .01f);
	TestEqual(TEXT("Existing stock untouched"), Inventory->GetItemCount(Id), Capacity);
	TestEqual(TEXT("Upgraded deposit published"), Shared->GetMarsBMBattery().WeightToNextUpgrade(), Battery.WeightToNextUpgrade());
	const float After = Battery.ReserveSeconds;
	Controller->ServerRequestDebugVermicake(MIN_int32);
	TestEqual(TEXT("Invalid negative request leaves contents intact"), Inventory->GetItemCount(Id), Capacity);
	RemoveTen->OnClicked.Broadcast();
	TestEqual(TEXT("Remove ten across stacks"), Inventory->GetItemCount(Id), Capacity - 10);
	RemoveHundred->OnClicked.Broadcast();
	TestEqual(TEXT("Removal stops at zero"), Inventory->GetItemCount(Id), 0);
	FindFProperty<FBoolProperty>(Debug->GetClass(), TEXT("bEnabled"))->SetPropertyValue_InContainer(Debug, false);
	Controller->ServerRequestDebugVermicake(10);
	TestEqual(TEXT("Bag removals and disabled debug leave the terminal intact"), Battery.ReserveSeconds, After);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDebugStageShortcutTest, "JTS.Debug.StageShortcut",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDebugStageShortcutTest::RunTest(const FString& Parameters)
{
	auto* Game = NewObject<UGameInstance>(GEngine);
	Game->InitializeStandalone();
	auto* World = Game->GetWorld();
	World->InitializeActorsForPlay(FURL());
	auto* State = World->SpawnActor<AJTSGameState>();
	World->SetGameState(State);
	auto* Debug = World->SpawnActor<AJTSSpaceDebugTravelManager>();
	auto* Controller = World->SpawnActor<AJTSPlayerController>();
	auto* Player = World->SpawnActor<AJTSPlayerState>();
	FindFProperty<FObjectProperty>(Controller->GetClass(), TEXT("PlayerState"))->SetObjectPropertyValue_InContainer(Controller, Player);
	auto* Facility = World->SpawnActor<AJTSFacilityController>();
	auto* Terminal = World->SpawnActor<AJTSControlTerminal>();
	Facility->CompletedFlag = TEXT("TestFacilityOnline");
	Terminal->RestartedFlag = TEXT("TestTerminalOnline");
	FJTSDebugStageShortcut Entry;
	Entry.Id = TEXT("TestStage");
	Entry.FacilityFlags = {Facility->CompletedFlag, Terminal->RestartedFlag};
	Entry.ImportantItems = {TEXT("TestBadgeOne"), TEXT("TestBadgeTwo")};
	Entry.DeviceItemId = EJTSItemId::PortableCommunicator;
	auto* Entries = FindFProperty<FArrayProperty>(Debug->GetClass(), TEXT("StageShortcuts"))->ContainerPtrToValuePtr<TArray<FJTSDebugStageShortcut>>(Debug);
	Entries->Add(Entry);
	auto* Character = World->SpawnActor<AJTSCharacter>();
	auto* Inventory = Character->GetInventoryComponent();
	Inventory->TryAddItemById(Entry.DeviceItemId);
	const auto Device = Inventory->GetItemAtSlot(0);
	auto* Pickup = World->SpawnActor<AJTSWorldPickupActor>();
	Pickup->InitializeItemInstance(Device);
	Player->TryStorePurchasedItem(Device);
	*FindFProperty<FStructProperty>(Terminal->GetClass(), TEXT("DockedItem"))->ContainerPtrToValuePtr<FJTSItemInstance>(Terminal) = Device;
	Controller->ServerRequestDebugStageShortcut(Entry.Id);
	TestFalse(TEXT("Non-host cannot grant configured progression"), Entry.IsActive(*State));
	Player->SetExpeditionHost(true);
	Controller->ServerRequestDebugStageShortcut(TEXT("UnconfiguredShortcut"));
	TestFalse(TEXT("Unknown shortcut cannot grant configured progression"), Entry.IsActive(*State));
	Controller->ServerRequestDebugStageShortcut(Entry.Id);
	Controller->ServerRequestDebugStageShortcut(Entry.Id);
	TestTrue(TEXT("Both shared items activate the shortcut"), Entry.IsActive(*State));
	TestTrue(TEXT("Facility and terminal reflect completion synchronously"), Facility->bActive && Terminal->IsOnline() && !Terminal->IsSlotLocked());
	TestTrue(TEXT("All four physical devices receive both unique badges"), Inventory->GetItemAtSlot(0).CredentialIds == Entry.ImportantItems
		&& Pickup->GetItemInstance().CredentialIds == Entry.ImportantItems
		&& Player->GetShipLockerSlot(0).StandardItem.CredentialIds == Entry.ImportantItems
		&& Terminal->GetDockedItem().CredentialIds == Entry.ImportantItems);

	FJTSDebugStageShortcut Switch = Entry;
	Switch.Id = TEXT("TestToggle");
	Switch.ActiveFlag = Terminal->RestartedFlag;
	Switch.ToggleCredential = Entry.ImportantItems.Last();
	Switch.LockFlag = TEXT("TestAuthorized");
	Switch.FacilityFlags.Add(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
	Entries->Add(Switch);
	Controller->ServerRequestDebugStageShortcut(Switch.Id);
	const TArray<FName> Remaining{Entry.ImportantItems[0]};
	TestTrue(TEXT("Revocation preserves prerequisites and removes only the badge everywhere"),
		!Switch.IsActive(*State) && !State->HasImportantItem(Switch.ToggleCredential) && !Terminal->IsOnline() && !Terminal->IsSlotLocked()
		&& State->FacilityFlagIds.Contains(Facility->CompletedFlag) && State->HasImportantItem(Remaining[0])
		&& Inventory->GetItemAtSlot(0).CredentialIds == Remaining && Pickup->GetItemInstance().CredentialIds == Remaining
		&& Player->GetShipLockerSlot(0).StandardItem.CredentialIds == Remaining && Terminal->GetDockedItem().CredentialIds == Remaining);
	Controller->ServerRequestDebugStageShortcut(Switch.Id);
	TestTrue(TEXT("Reactivation restores terminal, credential and real battery power"),
		Switch.IsActive(*State) && Terminal->IsOnline() && State->GetMarsBMLightingTier() >= EJTSBMLightingTier::Medium);
	auto* Encounter = World->SpawnActor<AJTSNestBossEncounter>();
	Encounter->EncounterId = TEXT("TestEncounter");
	FJTSDebugStageShortcut Boss = Entry;
	Boss.Id = TEXT("TestBoss");
	Boss.EncounterId = Encounter->EncounterId;
	Boss.FacilityFlags.Add(Switch.LockFlag);
	Entries->Add(Boss);
	Controller->ServerRequestDebugStageShortcut(Boss.Id);
	Controller->ServerRequestDebugStageShortcut(Boss.Id);
	Controller->ServerRequestDebugStageShortcut(Switch.Id);
	TestTrue(TEXT("The defeat is final and its credential cannot be revoked"),
		Boss.IsActive(*State) && Boss.IsLocked(*State) && Switch.IsLocked(*State) && Switch.IsActive(*State));
    auto* Mine=World->SpawnActor<AJTSMineSettlement>();
    Mine->RailFlag=TEXT("TestRail");
    Mine->LeverFlag=TEXT("TestLever");
    Mine->King=TEXT("TestKing");
    Mine->Breach=Facility->CompletedFlag;
    auto* Wave=World->SpawnActor<AJTSBreachSwarmDirector>();
    Wave->WaveId=TEXT("TestWave");
    Wave->BreachWall=Facility;
    Wave->Routes.SetNum(7);
    auto Reclaim=Boss;
    Reclaim.Id=JTSReclaimDebug::Stage;
    Entries->Add(Reclaim);
    TestFalse(TEXT("BR alone does not unlock reclamation"),Reclaim.IsActive(*State));
    Controller->ServerRequestDebugStageShortcut(Reclaim.Id);
    const auto& Save=Game->GetSubsystem<UJTSExpeditionSubsystem>()->GetSnapshot();
    TestTrue(TEXT("King and both patrol groups cleared, shared key granted"),
        Reclaim.IsActive(*State) && Save.DefeatedEncounterIds.Contains(Mine->King)
        && Save.BreachSwarmDefeatedSlots.FindRef(Wave->WaveId)==127
        && Save.MarsBMBattery.bWormKingDefeated && Save.FacilityFlagIds.Contains(FJTSBMBatteryState::ModuleFlag(9)));
	const int32 Level = State->GetMarsBMBattery().Level;
	Controller->ServerRequestDebugMarsBMUpgradePoint();
	TestEqual(TEXT("BM adds exactly one level"), State->GetMarsBMBattery().Level, Level + 1);
	Game->Shutdown();
	World->DestroyWorld(false);
	GEngine->DestroyWorldContext(World);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSPlayerInvulnerabilityTest, "JTS.Debug.PlayerInvulnerability",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSPlayerInvulnerabilityTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	Fixture.World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	if (!TestTrue(TEXT("Damage fixture has an authoritative GameMode"),
		Fixture.World->SetGameMode(FURL(nullptr, TEXT("/Temp/DebugImmunity?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute)))) return false;
	auto* Controller = Fixture.World->SpawnActor<AJTSPlayerController>();
	auto* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	auto* Health = Character->GetHealthComponent();
	Controller->ServerSetDebugInvulnerable(true);
	TestFalse(TEXT("Missing development controls reject immunity"), Controller->IsDebugInvulnerable());
	auto* Debug = Fixture.World->SpawnActor<AJTSSpaceDebugTravelManager>();
	Controller->ServerSetDebugInvulnerable(true);
	TestTrue(TEXT("Enabled own-player request grants server damage immunity"), Health->IsInvulnerable());
	const float Before = Health->GetHealth();
	TestEqual(TEXT("Lethal direct damage is blocked"), Health->ApplyDamage(10000, nullptr, nullptr), 0.0f);
	TestEqual(TEXT("Armor bypass cannot bypass immunity"), Health->ApplyDamage(10000, nullptr, nullptr, true), 0.0f);
	UGameplayStatics::ApplyDamage(Character, 10000, nullptr, nullptr, nullptr);
	TestEqual(TEXT("Standard UE damage leaves health unchanged"), Health->GetHealth(), Before);
	TestFalse(TEXT("Immune character never enters death"), Health->IsDead());
	auto* OtherCharacter = Fixture.World->SpawnActor<AJTSCharacter>();
	TestTrue(TEXT("Other players still take damage"), OtherCharacter->GetHealthComponent()->ApplyDamage(1, nullptr, nullptr) > 0);
	Controller->UnPossess();
	Character->Destroy();
	auto* Replacement = Fixture.World->SpawnActor<AJTSCharacter>();
	Replacement->DispatchBeginPlay();
	Controller->Possess(Replacement);
	Health = Replacement->GetHealthComponent();
	TestTrue(TEXT("The replacement pawn inherits the controller toggle"), Health->IsInvulnerable());
	FindFProperty<FBoolProperty>(Debug->GetClass(), TEXT("bEnabled"))->SetPropertyValue_InContainer(Debug, false);
	Controller->ServerSetDebugInvulnerable(false);
	TestFalse(TEXT("Disabling remains possible after debug controls turn off"), Health->IsInvulnerable());
	Controller->ServerSetDebugInvulnerable(true);
	TestFalse(TEXT("Disabled development controls cannot re-enable immunity"), Controller->IsDebugInvulnerable());
	Replacement->SetRole(ROLE_SimulatedProxy);
	Health->SetInvulnerable(true);
	TestFalse(TEXT("A client cannot change authoritative immunity"), Health->IsInvulnerable());
	Replacement->SetRole(ROLE_Authority);
	const float BeforeNormalDamage = Health->GetHealth();
	UGameplayStatics::ApplyDamage(Replacement, 1, nullptr, nullptr, nullptr);
	TestTrue(TEXT("Standard UE damage resumes after disabling"), Health->GetHealth() < BeforeNormalDamage);
	TestTrue(TEXT("Disabling resumes lethal damage and death"), Health->ApplyDamage(10000, nullptr, nullptr) > 0 && Health->IsDead());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDebugOneHitKillTest, "JTS.Debug.OneHitKillOutgoingOnly",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSDebugOneHitKillTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	Fixture.World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	Fixture.World->SetGameMode(FURL(nullptr, TEXT("/Temp/DebugOneHit?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute));
	auto* Controller = Fixture.World->SpawnActor<AJTSPlayerController>();
	auto* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	Controller->SetPlayer(LocalPlayer);
	auto* Player = Fixture.World->SpawnActor<AJTSCharacter>();
	Player->DispatchBeginPlay(); Controller->Possess(Player);
	Controller->ServerSetDebugOneHitKill(true);
	TestFalse(TEXT("Missing debug controls reject the toggle"), Controller->IsDebugOneHitKillEnabled());
	auto* Debug = Fixture.World->SpawnActor<AJTSSpaceDebugTravelManager>();
	auto* Widget = CreateWidget<UJTSSpaceDebugWidget>(Controller);
	if (!TestNotNull(TEXT("Debug panel"), Widget)) return false;
	const auto SlateWidget = Widget->TakeWidget();
	auto* Toggle = Cast<UButton>(Widget->GetWidgetFromName(TEXT("OneHitKillToggle")));
	if (!TestNotNull(TEXT("Debug panel contains the one-hit toggle"), Toggle)) return false;
	Toggle->OnClicked.Broadcast();
	TestTrue(TEXT("Clicking the panel enables the owner's server toggle"), Controller->IsDebugOneHitKillEnabled());
	const auto SpawnCreature = [&]()
	{
		auto* Creature = Fixture.World->SpawnActor<AJTSPlanetSurfaceCreature>();
		Creature->DispatchBeginPlay();
		return Creature;
	};
	auto* Creature = SpawnCreature();
	auto* Health = Creature->FindComponentByClass<UJTSHealthComponent>();
	FindFProperty<FFloatProperty>(Health->GetClass(), TEXT("ArmorDamageReduction"))->SetPropertyValue_InContainer(Health, .8f);
	Health->SetAbilityDefense(10000);
	Health->ApplyDamage(1, Controller, Player);
	TestTrue(TEXT("One point of player damage kills an armored creature"), Health->IsDead());
	auto* Boss = Fixture.World->SpawnActor<AJTSPlanetBoss>(); Boss->DispatchBeginPlay();
	Boss->Health->SetMaxHealth(10000, true);
	Boss->Health->ApplyDamage(1, Controller, Player);
	TestTrue(TEXT("Boss health cannot resist a valid one-hit attack"), Boss->Health->IsDead());
	auto* RangedTarget = SpawnCreature();
	UGameplayStatics::ApplyDamage(RangedTarget, 1, Controller, Player, nullptr);
	TestTrue(TEXT("Standard UE weapon damage uses the same rule"), RangedTarget->FindComponentByClass<UJTSHealthComponent>()->IsDead());
	auto* FallbackTarget = SpawnCreature();
	FallbackTarget->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(1, nullptr, Player);
	TestTrue(TEXT("Direct melee can resolve its player damage causer"), FallbackTarget->FindComponentByClass<UJTSHealthComponent>()->IsDead());
	auto* OtherController = Fixture.World->SpawnActor<AJTSPlayerController>();
	auto* NormalTarget = SpawnCreature();
	auto* NormalHealth = NormalTarget->FindComponentByClass<UJTSHealthComponent>();
	NormalHealth->ApplyDamage(1, OtherController, nullptr);
	TestFalse(TEXT("Another player's attacks keep normal damage"), NormalHealth->IsDead());
	NormalHealth->ApplyDamage(0, Controller, Player);
	TestFalse(TEXT("Zero damage cannot execute a target"), NormalHealth->IsDead());
	const float PlayerBefore = Player->GetHealthComponent()->GetHealth();
	UGameplayStatics::ApplyDamage(Player, 1, nullptr, NormalTarget, nullptr);
	TestEqual(TEXT("Enemy attacks still remove only their normal damage"), Player->GetHealthComponent()->GetHealth(), PlayerBefore - 1);
	auto* Teammate = Fixture.World->SpawnActor<AJTSCharacter>(); Teammate->DispatchBeginPlay();
	const float TeammateBefore = Teammate->GetHealthComponent()->GetHealth();
	Teammate->GetHealthComponent()->ApplyDamage(1, Controller, Player);
	TestEqual(TEXT("Player targets remain excluded even while unpossessed"), Teammate->GetHealthComponent()->GetHealth(), TeammateBefore - 1);
	NormalTarget->SetRole(ROLE_SimulatedProxy);
	NormalHealth->ApplyDamage(1, Controller, Player);
	TestFalse(TEXT("Clients cannot execute a target locally"), NormalHealth->IsDead());
	NormalTarget->SetRole(ROLE_Authority);
	Toggle->OnClicked.Broadcast();
	TestFalse(TEXT("The same panel button disables the toggle"), Controller->IsDebugOneHitKillEnabled());
	NormalHealth->ApplyDamage(1, Controller, Player);
	TestFalse(TEXT("Disabling restores ordinary outgoing damage"), NormalHealth->IsDead());
	Controller->ServerSetDebugOneHitKill(true);
	FindFProperty<FBoolProperty>(Debug->GetClass(), TEXT("bEnabled"))->SetPropertyValue_InContainer(Debug, false);
	NormalHealth->ApplyDamage(1, Controller, Player);
	TestFalse(TEXT("Disabling development controls also disables executions"), NormalHealth->IsDead());
	Controller->ServerSetDebugOneHitKill(false);
	Controller->ServerSetDebugOneHitKill(true);
	TestFalse(TEXT("Disabled development controls reject re-enabling"), Controller->IsDebugOneHitKillEnabled());
	Widget->ConditionalBeginDestroy();
	Controller->Player = nullptr; LocalPlayer->PlayerController = nullptr;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSRespawnHealthHudTest, "JTS.UI.RespawnHealthRebind",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSRespawnHealthHudTest::RunTest(const FString& Parameters)
{
	FDebugTestWorld Fixture;
	Fixture.World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	auto* Controller = Fixture.World->SpawnActor<AJTSPlayerController>();
	auto* LocalPlayer = NewObject<ULocalPlayer>(GEngine);
	Controller->Player = LocalPlayer; LocalPlayer->PlayerController = Controller;
	auto* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	auto* Widget = CreateWidget<UJTSPrototypeHUDWidget>(Controller);
	if (!TestNotNull(TEXT("Player HUD constructs"), Widget)) return false;
	const auto SlateWidget = Widget->TakeWidget();
	auto* Bar = Cast<UProgressBar>(Widget->GetWidgetFromName(TEXT("PlayerHealthProgressBar")));
	if (!TestNotNull(TEXT("HUD has its real health progress bar"), Bar)) return false;
	auto* OldHealth = Character->GetHealthComponent();
	OldHealth->ApplyDamage(10000, nullptr, nullptr);
	TestEqual(TEXT("Death empties the bound HUD bar"), Bar->GetPercent(), 0.0f);
	Controller->UnPossess();
	auto* Replacement = Fixture.World->SpawnActor<AJTSCharacter>();
	Replacement->DispatchBeginPlay();
	Controller->Possess(Replacement);
	SlateWidget->Tick(FGeometry(), 0.0, 0.016f);
	TestEqual(TEXT("Respawn rebinds the persistent HUD to the full-health new pawn"), Bar->GetPercent(), 1.0f);
	OldHealth->OnHealthChanged.Broadcast(0, OldHealth->GetMaxHealth());
	TestEqual(TEXT("Old pawn notifications cannot overwrite new health"), Bar->GetPercent(), 1.0f);
	Replacement->GetHealthComponent()->ApplyDamage(1, nullptr, nullptr);
	TestEqual(TEXT("New pawn damage immediately reaches the HUD"), Bar->GetPercent(), Replacement->GetHealthComponent()->GetHealthNormalized());
	Widget->ConditionalBeginDestroy();
	Controller->Player = nullptr; LocalPlayer->PlayerController = nullptr;
	return true;
}
#endif
