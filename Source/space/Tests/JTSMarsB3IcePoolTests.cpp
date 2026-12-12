#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSMeleeComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSPortableCredentialDock.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/World/JTSPlanetAnchor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB3IcePool, "JTS.Mars.B3IcePool",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB3IcePool::RunTest(const FString&)
{
    auto* Game = NewObject<UGameInstance>(GEngine);
    Game->InitializeStandalone();
    auto* World = Game->GetWorld();
    World->InitializeActorsForPlay(FURL());
    World->SetGameState(World->SpawnActor<AJTSGameState>());
    auto* Expedition = Game->GetSubsystem<UJTSExpeditionSubsystem>();
    auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const uint64 PreviousFrame = GFrameCounter;
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    ON_SCOPE_EXIT
    {
        World->EndPlay(EEndPlayReason::Quit);
        Game->Shutdown();
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
        GFrameCounter = PreviousFrame;
    };

    const auto Step = [&]
    {
        ++GFrameCounter;
        World->Tick(LEVELTICK_All, .025f);
    };
    const auto Advance = [&](float Seconds)
    {
        for (int32 Index = 0; Index < FMath::RoundToInt(Seconds / .025f); ++Index) Step();
    };
    const FTransform Pose(FRotator(0, 38, 0), FVector(13000, 15000, 11000));
    const auto At = [&](const FVector& Local) { return Pose.TransformPosition(Local); };
    auto* Pool = World->SpawnActorDeferred<AJTSIcePoolGrid>(AJTSIcePoolGrid::StaticClass(), Pose);
    for (int32 Y = 1; Y < 9; Y += 2)
        for (int32 X = 1; X < 9; X += 2) Pool->PierCells.Add(Y * 9 + X);
    Pool->OutletCells = {2, 6, 74, 78};
    Pool->FinishSpawning(Pose);
    const auto Put = [&](AJTSCharacter* Player, int32 Cell, float FeetHeight, FVector Offset = FVector::ZeroVector)
    {
        Player->GetCharacterMovement()->StopMovementImmediately();
        Player->SetActorLocation(Pool->GetCellCenter(Cell) + Offset
            + FVector::UpVector * (Player->GetSimpleCollisionHalfHeight() + FeetHeight), false, nullptr, ETeleportType::TeleportPhysics);
    };
    const FVector Dry = At(FVector(3000, 0, 200));
    const auto SpawnPlayer = [&]
    {
        FActorSpawnParameters Spawn;
        Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Player = World->SpawnActor<AJTSCharacter>(Dry, FRotator::ZeroRotator, Spawn);
        Player->GetHealthComponent()->SetMaxHealth(100.f, true);
        Player->GetCharacterMovement()->DisableMovement();
        return Player;
    };
    auto* A = SpawnPlayer();
    auto* B = SpawnPlayer();
    auto* C = SpawnPlayer();
    const auto Park = [&](AJTSCharacter* Player)
    {
        Player->GetCharacterMovement()->DisableMovement();
        Player->SetActorLocation(Dry, false, nullptr, ETeleportType::TeleportPhysics);
    };
    int32 Blocks = 0;
    int32 Piers = 0;
    for (int32 Cell = 0; Cell < AJTSIcePoolGrid::CellCount; ++Cell)
    {
        TestEqual(TEXT("All cell centers round-trip in the pool's rotated frame"), Pool->CellAt(Pool->GetCellCenter(Cell)), Cell);
        TestEqual(TEXT("All cells start at full durability"), Pool->GetDurability(Cell), 100.f);
        ++Blocks;
        if (!Pool->GetCellCollision(Cell)->IsCollisionEnabled())
        {
            ++Piers;
            TestFalse(TEXT("Concrete pier rejects damage"), Pool->DamageCell(Cell, 1000));
        }
    }
    TestEqual(TEXT("81 grid cells"), Blocks, 81);
    TestEqual(TEXT("16 pier cells delegate collision to the authored structure"), Piers, 16);

    const int32 LoadCells[] = {0, 4, 8};
    const float Rates[] = {12, 30, 48};
    AJTSCharacter* Players[] = {A, B, C};
    const FVector Across = Pose.GetRotation().GetAxisX();
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(LoadCells); ++Index)
    {
        for (int32 PawnIndex = 0; PawnIndex <= Index; ++PawnIndex)
        {
            Put(Players[PawnIndex], LoadCells[Index], 2, Across * (PawnIndex - 1) * 100);
            Players[PawnIndex]->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
        }
        Advance(1);
        TestTrue(FString::Printf(TEXT("%d players load the same tile at %.0f/s (remaining %.2f)"),
            Index + 1, Rates[Index], Pool->GetDurability(LoadCells[Index])),
            FMath::IsNearlyEqual(Pool->GetDurability(LoadCells[Index]), 100 - Rates[Index], .65f));
        for (auto* Player : Players) Park(Player);
    }

    constexpr int32 RecoveryCell = 40;
    Pool->DamageCell(RecoveryCell, 55);
    TestEqual(TEXT("Damage crossing 50 creates a cracked tile"), Pool->GetCellState(RecoveryCell), EJTSIceCellState::Cracked);
    Advance(1);
    TestTrue(TEXT("An empty cracked tile heals by five points per second"),
        FMath::IsNearlyEqual(Pool->GetDurability(RecoveryCell), 50, .1f));
    Advance(10.2f);
    TestEqual(TEXT("Cracked tile heals back to thick"), Pool->GetCellState(RecoveryCell), EJTSIceCellState::Thick);
    Pool->DamageCell(RecoveryCell, 100);
    TestFalse(TEXT("Broken ice disables the physical collider"), Pool->GetCellCollision(RecoveryCell)->IsCollisionEnabled());
    Advance(24.85f);
    TestEqual(TEXT("Ice is still broken before 25 seconds"), Pool->GetCellState(RecoveryCell), EJTSIceCellState::Broken);
    Advance(.25f);
    TestEqual(TEXT("Hole refreezes as thin at 25 seconds"), Pool->GetCellState(RecoveryCell), EJTSIceCellState::Thin);
    TestTrue(TEXT("Thin ice starts at 35 and supports a pawn"), Pool->GetCellCollision(RecoveryCell)->IsCollisionEnabled()
        && FMath::IsNearlyEqual(Pool->GetDurability(RecoveryCell), 35, .16f));
    Advance(59.7f);
    TestEqual(TEXT("Ice is still thin before 60 seconds"), Pool->GetCellState(RecoveryCell), EJTSIceCellState::Thin);
    Advance(.45f);
    TestEqual(TEXT("60 seconds of thickening restores thick ice"), Pool->GetCellState(RecoveryCell), EJTSIceCellState::Thick);

    Expedition->SetFacilityFlag(AJTSIcePoolGrid::RestartingFlag);
    Advance(1);
    for (const int32 Cell : Pool->OutletCells)
        TestEqual(TEXT("Each pump outlet breaks immediately and stays open"), Pool->GetCellState(Cell), EJTSIceCellState::Broken);
    TestTrue(TEXT("Cardinal neighbor melts at 3/s"), FMath::IsNearlyEqual(Pool->GetDurability(1), 97, .12f));
    TestEqual(TEXT("Diagonal neighbor does not melt"), Pool->GetDurability(12), 100.f);
    Advance(26);
    for (const int32 Cell : Pool->OutletCells)
        TestEqual(TEXT("Open outlets do not refreeze after 25 seconds"), Pool->GetCellState(Cell), EJTSIceCellState::Broken);
    Expedition->SetFacilityFlag(AJTSIcePoolGrid::RestartedFlag);
    Expedition->ClearFacilityFlag(AJTSIcePoolGrid::RestartingFlag);
    Advance(26);
    for (const int32 Cell : Pool->OutletCells)
        TestEqual(TEXT("Restarted pumps keep all outlets open"), Pool->GetCellState(Cell), EJTSIceCellState::Broken);
    TestEqual(TEXT("Neighbor refreezes when pumps finish restarting"), Pool->GetCellState(1), EJTSIceCellState::Thick);

    constexpr int32 RescueCell = 40;
    const FVector Hole = Pool->GetCellCenter(RescueCell);
    Pool->DamageCell(RescueCell, 100);
    AJTSPoolLadder* Edge = nullptr;
    for (TActorIterator<AJTSPoolLadder> It(World); It; ++It)
        if (It->GetActorLocation().Equals(Hole, .1)) Edge = *It;
    if (!TestNotNull(TEXT("Broken cell creates its own rescue interaction"), Edge)) return false;
    const float DrySpeed = A->GetCharacterMovement()->MaxWalkSpeed;
    const float InitialHealth = A->GetHealthComponent()->GetHealth();
    Put(A, RescueCell, -170);
    Advance(1);
    TestTrue(TEXT("Pool records the submerged player"), Pool->GetSubmergedPlayers().Contains(A));
    TestTrue(TEXT("Submersion applies 0.3x movement speed"),
        FMath::IsNearlyEqual(A->GetCharacterMovement()->MaxWalkSpeed, DrySpeed * .3f, .1f));
    TestTrue(TEXT("Hypothermia applies 1.8 damage per second"),
        FMath::IsNearlyEqual(InitialHealth - A->GetHealthComponent()->GetHealth(), 1.8f, .12f));
    auto* Ranged = A->FindComponentByClass<UJTSRangedWeaponComponent>();
    auto* Melee = A->FindComponentByClass<UJTSMeleeComponent>();
    A->GetInventoryComponent()->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::AssaultRifle)}, 0, true);
    Ranged->ServerStartFire(FVector::ZeroVector, FVector::ForwardVector);
    TestTrue(TEXT("Ranged RPC rejects underwater firing even with a rifle equipped"),
        Ranged->HasActiveRangedWeapon() && !Ranged->IsFireHeld());
    A->GetInventoryComponent()->RestoreItems({}, INDEX_NONE, true);
    Melee->AttackPressed();
    TestFalse(TEXT("Melee cannot start underwater"), Melee->IsAttacking() || Melee->IsAttackInputHeld());

    auto* Interaction = A->FindComponentByClass<UInteractionComponent>();
    Interaction->ServerTryInteract(Edge);
    TestTrue(TEXT("One-press RPC cannot bypass the hold"), Pool->GetSubmergedPlayers().Contains(A));
    Park(A);
    Advance(.15f);
    A->GetHealthComponent()->SetMaxHealth(10.f, true);
    Put(A, RescueCell, -170);
    Advance(.1f);
    Interaction->ServerBeginInteractionHold(Edge);
    Advance(2.9f);
    TestTrue(TEXT("Self rescue has not completed before 3 seconds"), Pool->GetSubmergedPlayers().Contains(A));
    Advance(.2f);
    TestFalse(TEXT("Three-second hold climbs onto safe ice"), Pool->GetSubmergedPlayers().Contains(A));
    TestTrue(TEXT("A solo 10 HP player survives immediate self-rescue with about 4.6 HP"),
        !A->GetHealthComponent()->IsDead() && FMath::IsNearlyEqual(A->GetHealthComponent()->GetHealth(), 4.6f, .35f));

    A->GetCharacterMovement()->DisableMovement();
    Put(A, RescueCell, -100, Across * 105);
    Put(B, 41, 2, -Across * 125);
    B->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    Advance(.15f);
    auto* BuddyInteraction = B->FindComponentByClass<UInteractionComponent>();
    BuddyInteraction->ServerBeginInteractionHold(Edge);
    Advance(.9f);
    TestTrue(TEXT("Teammate hold has not completed before 1 second"), Pool->GetSubmergedPlayers().Contains(A));
    Advance(.2f);
    TestFalse(TEXT("One-second teammate hold pulls the victim onto safe ice"), Pool->GetSubmergedPlayers().Contains(A));
    Park(A);
    Park(B);
    C->GetHealthComponent()->SetMaxHealth(10.f, true);
    Put(C, RescueCell, -170);
    Advance(5.8f);
    TestTrue(TEXT("A 10 HP player who stays submerged freezes to death after 5.5 seconds"), C->GetHealthComponent()->IsDead());

    auto* Pickup = World->SpawnActor<AJTSWorldPickupActor>(Hole - FVector::UpVector * 150, FRotator::ZeroRotator);
    Pickup->InitializeItemInstance(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Pickaxe));
    Advance(.15f);
    TestTrue(TEXT("Ordinary pickup is moved to a dry pier"), Pool->IsPier(Pool->CellAt(Pickup->GetActorLocation()))
        && !Pool->IsSubmergedAt(Pickup->GetActorLocation()));
    auto* Dock = World->SpawnActor<AJTSPortableCredentialDock>(Dry + Across * 600, FRotator::ZeroRotator);
    const FJTSItemInstance DroppedDevice = Dock->GetDockedItem();
    Expedition->GetMutableSnapshot().CommunicatorSlots = {FJTSItemInstance()};
    Dock->InitializeRackSlot(0);
    auto* Communicator = World->SpawnActor<AJTSWorldPickupActor>(Hole - FVector::UpVector * 150, FRotator::ZeroRotator);
    Communicator->InitializeItemInstance(DroppedDevice);
    Advance(2.9f);
    TestTrue(TEXT("Communicator stays in the hole for three seconds"), IsValid(Communicator) && !Dock->bAvailable);
    Advance(.25f);
    TestTrue(TEXT("Communicator returns to the existing dock and becomes available"), !IsValid(Communicator)
        && Dock->bAvailable && Dock->GetDockedItem().InstanceId == DroppedDevice.InstanceId);

    constexpr int32 FeederCell = 31;
    constexpr int32 NoiseCell = 39;
    const FVector SensePoint = Pool->GetCellCenter(40);
    auto* Feeder = World->SpawnActor<AJTSFeederDevice>(Pool->GetCellCenter(FeederCell), FRotator::ZeroRotator);
    Feeder->Pool = Pool;
    Feeder->BaitCell = FeederCell;
    Perception->ReportGroundAction(Pool->GetCellCenter(NoiseCell), A, EJTSMarsVibration::SlowWalk);
    TestEqual(TEXT("Slow walk is ignored outside the eel's current cell"), Perception->FindIceAmbushCell(*Pool, SensePoint, 1000), INDEX_NONE);
    TestEqual(TEXT("Slow walk directly above the eel is heard"),
        Perception->FindIceAmbushCell(*Pool, Pool->GetCellCenter(NoiseCell), 1000), NoiseCell);
    Perception->ReportGroundAction(Pool->GetCellCenter(NoiseCell), A, EJTSMarsVibration::Gunshot);
    TestEqual(TEXT("An unfed eel responds to ice vibration"), Perception->FindIceAmbushCell(*Pool, SensePoint, 1000), NoiseCell);
    TestFalse(TEXT("Feeder requires BM power"), Feeder->CanExecuteInteraction_Implementation(A));
    Expedition->SetFacilityFlag(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
    Feeder->Interact_Implementation(A);
    TestEqual(TEXT("The feeder overrides the strongest ice vibration"), Perception->FindIceAmbushCell(*Pool, SensePoint, 1000), FeederCell);
    TestEqual(TEXT("The feeder does not lure beyond 10 metres"),
        Perception->FindIceAmbushCell(*Pool, Feeder->GetActorLocation() + Across * 1001, 1000), INDEX_NONE);
    Advance(19.9f);
    TestTrue(TEXT("Feeder remains active just before 20 seconds"), Feeder->IsActive());
    Advance(.2f);
    TestFalse(TEXT("Feeder turns off at 20 seconds"), Feeder->IsActive());
    Advance(29.8f);
    TestFalse(TEXT("Feeder is blocked immediately before the 30-second cooldown ends"), Feeder->CanExecuteInteraction_Implementation(A));
    Advance(.2f);
    TestTrue(TEXT("Feeder can be reactivated after the cooldown"), Feeder->CanExecuteInteraction_Implementation(A));

    auto* Bridge = World->SpawnActor<AJTSB3Bridge>(At(FVector(0, 4500, 0)), FRotator::ZeroRotator);
    TestFalse(TEXT("Bridge starts folded with collision off"), Bridge->IsDeployed() || Bridge->DeckCollision->IsCollisionEnabled());
    Bridge->Interact_Implementation(A);
    TestTrue(TEXT("Bridge deploys a 2.5 m wide walkable deck"), Bridge->IsDeployed()
        && Bridge->DeckCollision->IsCollisionEnabled() && Bridge->DeckCollision->GetScaledBoxExtent().X * 2 == 250);
    TestTrue(TEXT("Bridge deployment writes expedition flag"), Expedition->GetSnapshot().FacilityFlagIds.Contains(AJTSB3Bridge::BridgeFlag));
    Bridge->Destroy();
    Bridge = World->SpawnActor<AJTSB3Bridge>(At(FVector(0, 4500, 0)), FRotator::ZeroRotator);
    TestTrue(TEXT("A newly loaded bridge reads its persistent expedition flag"), Bridge->IsDeployed() && Bridge->DeckCollision->IsCollisionEnabled());

    TestTrue(TEXT("A validated heavy strike removes 10 points"), Pool->StrikeIce(Pool->GetCellCenter(49), A)
        && FMath::IsNearlyEqual(Pool->GetDurability(49), 90, .1f));
    Perception->ReportIceBlast(Pool->GetCellCenter(49), 50);
    TestEqual(TEXT("An explosion removes 40 from the impacted cell"), Pool->GetDurability(49), 50.f);
    Advance(.8f);

    auto* Planet = World->SpawnActor<AJTSPlanetAnchor>(At(FVector(0, 0, -2000)), FRotator::ZeroRotator);
    B->Destroy();
    C->Destroy();
    const auto CheckEel = [&](int32 Cell, double WarningSeconds)
    {
        Pool->DamageCell(Cell, 80);
        auto* Eel = World->SpawnActor<AJTSPlanetSurfaceCreature>(Pool->GetCellCenter(Cell) - FVector::UpVector * 60,
            FRotator::ZeroRotator);
        auto* Tactics = Eel->FindComponentByClass<UJTSCreatureTacticsComponent>();
        Tactics->Tactic = EJTSCreatureTactic::IceAmbush;
        Perception->ReportGroundAction(Pool->GetCellCenter(Cell), A, EJTSMarsVibration::Run);
        Tactics->Update(Planet, .025f);
        TestTrue(TEXT("Icegill locks the vibration cell and shows a warning without exposing itself"),
            Tactics->Posture == EJTSCreaturePosture::Warning && Pool->IsCellWarning(Cell) && !Eel->GetActorEnableCollision());
        const double Started = World->GetTimeSeconds();
        double Appeared = Started;
        const float Before = Pool->GetDurability(Cell);
        do
        {
            Step();
            Tactics->Update(Planet, .025f);
            Appeared = World->GetTimeSeconds();
        }
        while (Tactics->Posture == EJTSCreaturePosture::Warning && Appeared - Started < 1.5);
        TestTrue(FString::Printf(TEXT("Warning lasts %.2f seconds"), WarningSeconds),
            FMath::IsNearlyEqual(Appeared - Started, WarningSeconds, .026));
        TestTrue(TEXT("Eel strikes the ice and becomes targetable"), Tactics->Posture == EJTSCreaturePosture::Attack
            && Eel->GetActorEnableCollision() && !Pool->IsCellWarning(Cell) && Before < 35
            && Pool->GetCellState(Cell) == EJTSIceCellState::Broken);
        double Retreated = Appeared;
        do
        {
            Step();
            Tactics->Update(Planet, .025f);
            Retreated = World->GetTimeSeconds();
        }
        while (Tactics->Posture == EJTSCreaturePosture::Attack && Retreated - Appeared < 8.1);
        TestTrue(TEXT("Exposure lasts 6 to 8 seconds then the eel submerges"),
            Retreated - Appeared >= 6 && Retreated - Appeared <= 8.026
            && Tactics->Posture == EJTSCreaturePosture::Retreat && !Eel->GetActorEnableCollision());
        Eel->Destroy();
    };
    CheckEel(42, 1.25);
    SpawnPlayer();
    CheckEel(38, 1.0);
    return true;
}

#endif
