#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/GameStateBase.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/World/JTSSpaceEncounterUnit.h"
#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "UObject/UnrealType.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSStaminaComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerState.h"

namespace
{
	struct FAbilityTestWorld
	{
		UWorld* World;
		FAbilityTestWorld()
		{
			const UWorld::InitializationValues Values = UWorld::InitializationValues().AllowAudioPlayback(false)
				.CreatePhysicsScene(true).CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			World->InitializeActorsForPlay(FURL());
		}
		~FAbilityTestWorld()
		{
			World->DestroyWorld(false);
			GEngine->DestroyWorldContext(World);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFixedStackLimitTest, "JTS.Inventory.Fixed99StackLimit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFixedStackLimitTest::RunTest(const FString& Parameters)
{
	FAbilityTestWorld Fixture;
	AActor* Owner = Fixture.World->SpawnActor<AActor>();
	UJTSInventoryComponent* Inventory = NewObject<UJTSInventoryComponent>(Owner);
	Owner->AddInstanceComponent(Inventory);
	Inventory->RegisterComponent();
	Inventory->RestoreItems({}, 0);
	TestEqual(TEXT("Resources stack to 99 without a PlayerState or ability"), Inventory->GetEffectiveStackLimit(EJTSItemId::Rock), 99);
	TestEqual(TEXT("Weapon instances stay separate"), Inventory->GetEffectiveStackLimit(EJTSItemId::RailPistol), 1);
	TestTrue(TEXT("First 99 resources fit in one slot"), Inventory->TryAddItemById(EJTSItemId::Rock, 99));
	TestEqual(TEXT("First slot reaches 99"), Inventory->GetItemAtSlot(0).StackCount, 99);
	TestTrue(TEXT("The hundredth resource fits in the next slot"), Inventory->TryAddItemById(EJTSItemId::Rock, 1));
	TestEqual(TEXT("Second slot receives the hundredth resource"), Inventory->GetItemAtSlot(1).StackCount, 1);
	TestTrue(TEXT("Second stack can also reach 99"), Inventory->TryAddItemById(EJTSItemId::Rock, 98));
	TestFalse(TEXT("Full inventory rejects more resources"), Inventory->TryAddItemById(EJTSItemId::Rock, 1));
	TestEqual(TEXT("Rejected pickup loses no inventory items"), Inventory->GetItemCount(EJTSItemId::Rock), 198);
	Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Rock, 100)}, 0);
	TestEqual(TEXT("Restoring a large stack caps the first slot"), Inventory->GetItemAtSlot(0).StackCount, 99);
	TestEqual(TEXT("Restoring a large stack uses the second visible slot"), Inventory->GetItemAtSlot(1).StackCount, 1);
	TestNotEqual(TEXT("Split stacks have distinct instance identities"), Inventory->GetItemAtSlot(0).InstanceId, Inventory->GetItemAtSlot(1).InstanceId);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSHealthDefenseAbilityTest, "JTS.Progression.HealthDefenseAndSupplyCarry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSHealthDefenseAbilityTest::RunTest(const FString& Parameters)
{
	FAbilityTestWorld Fixture;
	APlayerController* Controller = Fixture.World->SpawnActor<APlayerController>();
	AJTSPlayerState* State = Fixture.World->SpawnActor<AJTSPlayerState>();
	Controller->SetPlayerState(State);
	State->SetOwner(Controller);
	AJTSCharacter* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	UJTSHealthComponent* Health = Character->GetHealthComponent();
	const float BaseHealth = Health->GetMaxHealth();
	Health->ApplyDamage(2.0f, nullptr, nullptr);
	State->GrantDebugLevels();
	FJTSAbilityAllocation Allocation;
	Allocation.HealthRanks = 2;
	Allocation.DefenseRanks = 3;
	TestTrue(TEXT("Server accepts health and defense together"), State->CommitAbilityAllocation(Allocation));
	TestEqual(TEXT("Both abilities consume their points"), State->GetUnspentAbilityPoints(), 5);
	TestTrue(TEXT("Capped level gain and two health ranks stack"), FMath::IsNearlyEqual(Health->GetMaxHealth(), BaseHealth + 18.0f));
	TestTrue(TEXT("Health upgrade preserves existing missing health"), FMath::IsNearlyEqual(Health->GetHealth(), Health->GetMaxHealth() - 2.0f));
	TestTrue(TEXT("Three defense ranks reduce incoming damage by 18 percent"), FMath::IsNearlyEqual(Health->ApplyDamage(6.0f, nullptr, nullptr), 4.92f, KINDA_SMALL_NUMBER));
	TestTrue(TEXT("Defense reduces small normal hits"), FMath::IsNearlyEqual(Health->ApplyDamage(2.0f, nullptr, nullptr), 1.64f, KINDA_SMALL_NUMBER));
	TestTrue(TEXT("Sub-one damage uses the same fraction"), FMath::IsNearlyEqual(Health->ApplyDamage(0.25f, nullptr, nullptr), 0.205f, KINDA_SMALL_NUMBER));
	TestTrue(TEXT("Armor bypass still bypasses ability defense"), FMath::IsNearlyEqual(Health->ApplyDamage(2.0f, nullptr, nullptr, true), 2.0f));
	const float InjuredHealth = Health->GetHealth();
	State->GrantExperience(1);
	TestEqual(TEXT("Unrelated progression updates do not heal"), Health->GetHealth(), InjuredHealth);
	Allocation = FJTSAbilityAllocation();
	Allocation.HealthRanks = MAX_int32;
	TestFalse(TEXT("Untrusted oversized rank is rejected without overflow"), State->CommitAbilityAllocation(Allocation));
	Allocation.HealthRanks = -1;
	TestFalse(TEXT("Negative rank is rejected"), State->CommitAbilityAllocation(Allocation));
	Allocation.HealthRanks = 0;
	Allocation.StackLimitRanks = 1;
	TestTrue(TEXT("The ship terminal accepts a supply carry rank"), State->CommitAbilityAllocation(Allocation));
	auto* Inventory = Character->GetInventoryComponent();
	Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Food, 17),
		UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Food, 2)}, 0);
	TestFalse(TEXT("All-or-nothing sources retain a stack that would exceed the carry limit"),
		Inventory->TryAddItemById(EJTSItemId::Food, 4));
	TestEqual(TEXT("Rejected full-stack pickup does not grant a partial stack"), Inventory->GetItemCount(EJTSItemId::Food), 19);
	int32 Remaining = 0;
	Inventory->TryAddItem(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Food, 4), Remaining);
	TestEqual(TEXT("One rank caps food at 20 across both stacks"), Inventory->GetItemCount(EJTSItemId::Food), 20);
	TestEqual(TEXT("Excess supplies remain at their source"), Remaining, 3);
	Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Food, 20)}, 0);
	TestTrue(TEXT("Water has a separate allowance"), Inventory->CanAddItem(EJTSItemId::Water, 20));
	Allocation.StackLimitRanks = 0;
	Allocation.DefenseRanks = 3;
	TestFalse(TEXT("Ability rank cannot exceed five"), State->CommitAbilityAllocation(Allocation));
	AJTSPlayerState* TravelState = Fixture.World->SpawnActor<AJTSPlayerState>();
	State->CopyProperties(TravelState);
	TestEqual(TEXT("Supply carry rank survives seamless travel"), TravelState->GetAbilityRank(EJTSPlayerAbility::StackLimit), 1);
	TestEqual(TEXT("Health rank survives seamless travel"), TravelState->GetAbilityRank(EJTSPlayerAbility::Health), 2);
	TestEqual(TEXT("Defense rank survives seamless travel"), TravelState->GetAbilityRank(EJTSPlayerAbility::Defense), 3);
	AJTSPlayerState* RestoredState = Fixture.World->SpawnActor<AJTSPlayerState>();
	RestoredState->OverrideWith(TravelState);
	TestEqual(TEXT("Inactive player restore retains defense"), RestoredState->GetAbilityRank(EJTSPlayerAbility::Defense), 3);
	State->RestoreProgression(11, 0, 2, 0, 4, 0, 0, 0, 2, 3);
	TestEqual(TEXT("Loading a rank keeps the saved unspent points"), State->GetUnspentAbilityPoints(), 2);
	TestEqual(TEXT("Saved supply carry rank restores"), State->GetAbilityRank(EJTSPlayerAbility::StackLimit), 4);
	TestEqual(TEXT("Health snapshot rank restores"), State->GetAbilityRank(EJTSPlayerAbility::Health), 2);
	TestEqual(TEXT("Rank four allows 75 units per supply"), State->GetItemStackLimit(), 75);
	Allocation = FJTSAbilityAllocation();
	Allocation.StackLimitRanks = 1;
	TestTrue(TEXT("Last supply rank can be purchased"), State->CommitAbilityAllocation(Allocation));
	TestEqual(TEXT("Each supply maxes at 99"), State->GetItemStackLimit(), 99);
	TestFalse(TEXT("A sixth supply rank is rejected"), State->CommitAbilityAllocation(Allocation));
	Health->ApplyDamage(1000.0f, nullptr, nullptr, true);
	Allocation = FJTSAbilityAllocation();
	Allocation.HealthRanks = 1;
	TestTrue(TEXT("Server can record another health rank"), State->CommitAbilityAllocation(Allocation));
	TestTrue(TEXT("Health upgrade cannot revive a dead player"), Health->IsDead());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSFixedAbilityGrowthTest, "JTS.Progression.FixedGrowthAndCombatBudget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSFixedAbilityGrowthTest::RunTest(const FString& Parameters)
{
	FAbilityTestWorld Fixture;
	APlayerController* Controller = Fixture.World->SpawnActor<APlayerController>();
	AJTSPlayerState* State = Fixture.World->SpawnActor<AJTSPlayerState>();
	Controller->SetPlayerState(State);
	State->SetOwner(Controller);
	AJTSCharacter* Character = Fixture.World->SpawnActor<AJTSCharacter>();
	// Exercise a different Blueprint-authored base: additive health must not scale with that base.
	FFloatProperty* BaseHealthProperty = FindFProperty<FFloatProperty>(AJTSCharacter::StaticClass(), TEXT("PlayerMaxHealth"));
	if (!TestNotNull(TEXT("Character exposes authored base health"), BaseHealthProperty)) return false;
	BaseHealthProperty->SetPropertyValue_InContainer(Character, 50.0f);
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	State->GrantDebugLevels();
	FJTSAbilityAllocation Allocation;
	Allocation.HealthRanks = 2;
	Allocation.RunSpeedRanks = 2;
	Allocation.StaminaRanks = 2;
	Allocation.InventorySlotRanks = 2;
	Allocation.CriticalChanceRanks = 2;
	TestTrue(TEXT("Server applies mixed fixed-growth abilities"), State->CommitAbilityAllocation(Allocation));
	TestEqual(TEXT("Alternate base also receives flat additive health"), Character->GetHealthComponent()->GetMaxHealth(), 68.0f);
	TestEqual(TEXT("Normal movement receives a flat 40 cm/s bonus"), Character->GetCharacterMovement()->MaxWalkSpeed, 540.0f);
	bool bSprintRequested = true;
	Character->ProcessEvent(Character->FindFunctionChecked(TEXT("ServerSetSprintIntent")), &bSprintRequested);
	TestEqual(TEXT("Sprint receives the same flat 40 cm/s bonus"), Character->GetCharacterMovement()->MaxWalkSpeed, 840.0f);
	TestEqual(TEXT("Two stamina ranks add forty capacity"), Character->GetStaminaComponent()->GetMaxStamina(), 140.0f);
	TestEqual(TEXT("Two cargo ranks add four slots"), State->GetInventorySlotCapacityBonus(), 4);
	TestEqual(TEXT("Critical chance still grows in percentage points"), State->GetCriticalChancePercent(), 10);

	// Validate the current lunar damage budget through the actual damage/death path.
	BaseHealthProperty->SetPropertyValue_InContainer(Character, 26.0f);
	State->RestoreProgression(1, 0, 0, 0, 0, 0, 0, 0, 0, 0);
	UJTSHealthComponent* Health = Character->GetHealthComponent();
	TestEqual(TEXT("Untrained lunar health"), Health->GetMaxHealth(), 26.0f);
	Health->RestoreAuthoritativeHealth(26.0f);
	for (int32 Hit = 1; Hit <= 3; ++Hit)
	{
		Health->ApplyDamage(12.0f, nullptr, nullptr);
		TestEqual(FString::Printf(TEXT("Third soldier strike is lethal (%d)"), Hit), Health->IsDead(), Hit == 3);
	}
	Health->RestoreAuthoritativeHealth(26.0f);
	State->RestoreProgression(2, 0, 0, 0, 0, 0, 0, 0, 1, 0);
	TestEqual(TEXT("One health rank after the first boss"), Health->GetMaxHealth(), 32.0f);
	State->RestoreProgression(2, 0, 0, 0, 0, 0, 0, 0, 0, 1);
	TestEqual(TEXT("Defense build after the first boss"), Health->GetMaxHealth(), 30.0f);
	Health->RestoreAuthoritativeHealth(30.0f);
	TestTrue(TEXT("Defense reduces a combat hit"), FMath::IsNearlyEqual(Health->ApplyDamage(5.f, nullptr, nullptr), 4.7f, KINDA_SMALL_NUMBER));
	TestEqual(TEXT("Poison bypasses defense"), Health->ApplyDamage(6.f, nullptr, nullptr, true), 6.0f);
	TestEqual(TEXT("All ranks can be purchased exactly once"), FJTSPlayerProgressionRules::MaximumLevel, 36);
	State->RestoreProgression(53, 50, 1, 0, 0, 0, 0, 0, 0, 1);
	State->GrantExperience(100);
	TestEqual(TEXT("Old expeditions retain their higher level"), State->GetProgressionLevel(), 53);
	TestEqual(TEXT("Automatic health stops growing at level seven"), Health->GetMaxHealth(), 40.0f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSKillRewardsTest, "JTS.Progression.ExpeditionKillRewards",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSKillRewardsTest::RunTest(const FString& Parameters)
{
	FAbilityTestWorld Fixture;
	UWorld* World = Fixture.World;
	auto* Crew = World->SpawnActor<AGameStateBase>();
	World->SetGameState(Crew);
	const auto AddMember = [World, Crew](EJTSPlayerExpeditionStatus Status)
	{
		auto* Member = World->SpawnActor<AJTSPlayerState>();
		Member->SetExpeditionStatus(Status);
		Crew->AddPlayerState(Member);
		return Member;
	};
	auto* Killer = AddMember(EJTSPlayerExpeditionStatus::Active);
	auto* Pilot = AddMember(EJTSPlayerExpeditionStatus::Boarded);
	auto* Waiting = AddMember(EJTSPlayerExpeditionStatus::Dead);
	auto* Lobby = AddMember(EJTSPlayerExpeditionStatus::InLobby);
	auto* Controller = World->SpawnActor<APlayerController>();
	Controller->SetPlayerState(Killer);
	Killer->SetOwner(Controller);
	auto* Character = World->SpawnActor<AJTSCharacter>();
	Character->DispatchBeginPlay();
	Controller->Possess(Character);
	const float BaseHealth = Character->GetHealthComponent()->GetMaxHealth();
	const auto MakeEnemy = [World](int32 Index, bool bRobot = false)
	{
		auto* Enemy = World->SpawnActor<AJTSPlanetSurfaceCreature>(FVector(1000 * Index, 0, 0), FRotator::ZeroRotator);
		if (bRobot)
		{
			auto* Motion = NewObject<UJTSMarsRobotMotionComponent>(Enemy);
			Enemy->AddInstanceComponent(Motion);
			Motion->RegisterComponent();
		}
		Enemy->DispatchBeginPlay();
		auto* Health = Enemy->FindComponentByClass<UJTSHealthComponent>();
		Health->SetMaxHealth(40.f, true);
		return Health;
	};
	MakeEnemy(1)->ApplyDamage(100.f, nullptr, nullptr);
	TestEqual(TEXT("Environment earns no experience"), Killer->GetExperienceInCurrentLevel(), 0);
	auto* Victim = MakeEnemy(2);
	Victim->ApplyDamage(100.f, nullptr, Character);
	Victim->ApplyDamage(100.f, Controller, Character);
	TestEqual(TEXT("A pawn kill pays once"), Killer->GetExperienceInCurrentLevel(), 5);
	TestEqual(TEXT("Crew aboard share full credit"), Pilot->GetExperienceInCurrentLevel(), 5);
	TestEqual(TEXT("Crew awaiting respawn stay together"), Waiting->GetExperienceInCurrentLevel(), 5);
	TestEqual(TEXT("Lobby is excluded"), Lobby->GetExperienceInCurrentLevel(), 0);
	MakeEnemy(3, true)->ApplyDamage(100.f, Controller, Character);
	TestEqual(TEXT("A light combat robot has a tier reward"), Pilot->GetExperienceInCurrentLevel(), 15);
	auto* Asteroid = World->SpawnActor<AJTSSpaceEncounterUnit>();
	Asteroid->DispatchBeginPlay();
	TestNull(TEXT("Breaking space rocks does not award combat XP"), Asteroid->FindComponentByClass<UJTSExperienceRewardComponent>());
	auto* Ray = World->SpawnActor<AJTSSpaceEncounterUnit>();
	Ray->bLightSailRay = true;
	Ray->DispatchBeginPlay();
	TestNotNull(TEXT("Space wildlife awards combat XP"), Ray->FindComponentByClass<UJTSExperienceRewardComponent>());
	auto* Boss = World->SpawnActor<AJTSPlanetBoss>(FVector(4500, 0, 0), FRotator::ZeroRotator);
	Boss->DispatchBeginPlay();
	auto* BossHealth = Boss->FindComponentByClass<UJTSHealthComponent>();
	BossHealth->SetInvulnerable(false);
	BossHealth->ApplyDamage(BossHealth->GetMaxHealth() * 2.f, Controller, Character, true);
	TestEqual(TEXT("Boss advances the expedition"), Killer->GetProgressionLevel(), 2);
	TestEqual(TEXT("Shared boss reward"), Pilot->GetProgressionLevel(), 2);
	TestEqual(TEXT("Excess XP carries forward"), Killer->GetExperienceInCurrentLevel(), 15);
	TestEqual(TEXT("One point per level"), Killer->GetUnspentAbilityPoints(), 1);
	TestEqual(TEXT("Next step grows"), Killer->GetExperienceRequiredForNextLevel(), 360);
	TestEqual(TEXT("Health applies without opening the terminal"), Character->GetHealthComponent()->GetMaxHealth(), BaseHealth + 4.f);
	TestTrue(TEXT("Level bonus is applied once per player attack"),
		FMath::IsNearlyEqual(MakeEnemy(5)->ApplyDamage(10.f, Controller, Character), 10.4f, KINDA_SMALL_NUMBER));
	auto* Restored = World->SpawnActor<AJTSPlayerState>();
	Killer->CopyProperties(Restored);
	TestEqual(TEXT("Level survives travel"), Restored->GetProgressionLevel(), 2);
	TestEqual(TEXT("XP survives travel"), Restored->GetExperienceInCurrentLevel(), 15);
	Restored->GrantExperience(MAX_int32);
	TestEqual(TEXT("An oversized reward stops at cap"), Restored->GetProgressionLevel(), 36);
	TestEqual(TEXT("No orphan points at level cap"), Restored->GetUnspentAbilityPoints(), 35);
	return true;
}
#endif
