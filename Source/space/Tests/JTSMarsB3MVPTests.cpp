#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSWallClimbComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSCharacterMovementComponent.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB3VoronoiTest, "JTS.Mars.B3MVP.Voronoi",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB3VoronoiTest::RunTest(const FString&)
{
    using FIce = FJTSB3VoronoiIce;
    using ECondition = FIce::ECondition;
    FIce Ice;
    Ice.Build(20481);
    TestEqual(TEXT("Eight sectors have 49 floes each"), Ice.Floes.Num(), 392);
    TestEqual(TEXT("Center has no ice"), Ice.FindCell(FVector2D::ZeroVector), INDEX_NONE);
    for (int32 Start = FIce::CellsPerZone; Start < Ice.Floes.Num(); Start += FIce::CellsPerZone)
        TestFalse(TEXT("Sector uses a distinct deterministic seed"),
            (Ice.Floes[Start].Seed - FIce::ZoneCenter(Ice.Floes[Start].Zone))
                .Equals(Ice.Floes[0].Seed - FIce::ZoneCenter(0), .001));
    for (int32 I = 0; I < Ice.Floes.Num(); ++I)
    {
        const auto& Floe = Ice.Floes[I];
        if (Ice.FindCell(Floe.Seed) != I || Floe.Polygon.Num() < 3 || Floe.Edges.IsEmpty())
            AddError(FString::Printf(TEXT("Malformed floe %d"), I));
    }

    const int32 Main = Ice.Floes.IndexOfByPredicate([](const FIce::FFloe& Floe)
    {
        return !Floe.bAnchored && Floe.Edges.Num() >= 4;
    });
    if (!TestTrue(TEXT("Unanchored floe available"), Main != INDEX_NONE)) return false;
    const auto& Floe = Ice.Floes[Main];
    TArray<int32> Changed;
    Ice.Load(Main, 70.f, Changed);
    TestTrue(TEXT("Landing yields a deep crack"), Ice.Condition(Main) == ECondition::DeepCrack);
    float SharedLength = 0.f;
    for (const auto& Edge : Floe.Edges) SharedLength += Edge.Length;
    for (const auto& Edge : Floe.Edges)
        TestTrue(TEXT("35% load follows shared-edge length"), FMath::IsNearlyEqual(
            100.f - Ice.Integrity[Edge.Neighbor], 24.5f * Edge.Length / SharedLength, .001f));

    Ice.Reset();
    Ice.Load(Main, 66.f, Changed);
    Ice.AdvanceFractures(.5f, Changed);
    TestTrue(TEXT("Deep crack gives a brief escape window"), Ice.Condition(Main) == ECondition::DeepCrack);
    Ice.ResetUnoccupiedFloes({});
    Ice.AdvanceFractures(.1f, Changed);
    TestTrue(TEXT("Stepping off does not cancel a committed break"), Ice.Condition(Main) == ECondition::Broken);
    Ice.Reset();
    Ice.Load(Main, 66.f, Changed);
    Ice.StartFreeze(Floe.Zone, 10.);
    Ice.AdvanceFreeze(13.1, Changed);
    Ice.AdvanceFractures(1.f, Changed);
    TestTrue(TEXT("Refreezing cancels a pending fracture"), Ice.Condition(Main) == ECondition::Intact);
    Ice.Reset();
    const int32 Adjacent = Floe.Edges[0].Neighbor;
    Ice.Integrity[Main] = 1.f;
    Ice.Integrity[Adjacent] = 24.9f;
    Ice.Load(Main, 1.f, Changed);
    TestTrue(TEXT("Broken floe cascades into undermined neighbor"), Ice.Condition(Adjacent) == ECondition::Broken);
    for (const auto& Edge : Floe.Edges) Ice.Integrity[Edge.Neighbor] = 0.f;
    Ice.Integrity[Main] = 100.f;
    Ice.Stand(Main, .39f, Changed);
    TestTrue(TEXT("Isolated floe holds briefly"), Ice.Condition(Main) == ECondition::Intact);
    Ice.ResetUnoccupiedFloes({});
    Ice.Stand(Main, .39f, Changed);
    TestTrue(TEXT("Stepping off resets the instability timer"), Ice.Condition(Main) == ECondition::Intact);
    Ice.Stand(Main, .01f, Changed);
    TestTrue(TEXT("Isolated floe capsizes at .4s"), Ice.Condition(Main) == ECondition::Broken);
    Ice.AdvanceFreeze(120., Changed);
    TestTrue(TEXT("Broken ice never restores passively"), Ice.Condition(Main) == ECondition::Broken);

    const int32 Zone = Floe.Zone;
    TestFalse(TEXT("Center has no condenser"), Ice.StartFreeze(FIce::OpenWaterZone, 120.));
    TestTrue(TEXT("Powered condenser starts"), Ice.StartFreeze(Zone, 120.));
    TestFalse(TEXT("Condenser cannot run twice within cooldown"), Ice.StartFreeze(Zone, 120.5));
    const int32 Outside = Ice.Floes.IndexOfByPredicate([Zone](const FIce::FFloe& It) { return It.Zone != Zone; });
    Ice.Integrity[Outside] = 0.f;
    const FVector2D Tower = FIce::ZoneCenter(Zone);
    int32 Far = Main;
    for (int32 I = 0; I < Ice.Floes.Num(); ++I)
        if (Ice.Floes[I].Zone == Zone && FVector2D::DistSquared(Ice.Floes[I].Center, Tower)
            > FVector2D::DistSquared(Ice.Floes[Far].Center, Tower)) Far = I;
    const int32 Near = Ice.FindCell(Tower);
    Ice.Integrity[Far] = Ice.Integrity[Near] = 0.f;
    Ice.AdvanceFreeze(121.1, Changed);
    TestTrue(TEXT("Near ice freezes ahead of far ice"), Ice.Condition(Near) == ECondition::Intact
        && Ice.Condition(Far) == ECondition::Broken);
    Ice.Integrity[Near] = 0.f;
    Ice.AdvanceFreeze(123., Changed);
    TestTrue(TEXT("Three-second wave restores the edge once, within its sector"), Ice.Condition(Far) == ECondition::Intact
        && Ice.Condition(Near) == ECondition::Broken && Ice.Condition(Outside) == ECondition::Broken);
    TestTrue(TEXT("Cooldown expires after 25 seconds"), Ice.StartFreeze(Zone, 145.));

    TArray<uint8> Packed;
    Packed.Init(0, 98);
    for (int32 I = 0; I < Ice.Floes.Num(); ++I) FIce::WriteCondition(Packed, I, static_cast<ECondition>(I % 4));
    for (int32 I = 0; I < Ice.Floes.Num(); ++I)
        if (FIce::ReadCondition(Packed, I) != static_cast<ECondition>(I % 4)) AddError(TEXT("Two-bit packing mismatch"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB3AuthorityTest, "JTS.Mars.B3MVP.Authority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB3AuthorityTest::RunTest(const FString&)
{
    auto* Game = NewObject<UGameInstance>(GEngine);
    Game->InitializeStandalone();
    UWorld* World = Game->GetWorld();
    World->InitializeActorsForPlay(FURL());
    World->SetGameState(World->SpawnActor<AJTSGameState>());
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
    const auto Advance = [World](float Seconds)
    {
        for (int32 N = 0; N < FMath::RoundToInt(Seconds / .025f); ++N)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, .025f);
        }
    };
    FActorSpawnParameters Spawn;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Player = World->SpawnActor<AJTSCharacter>(FVector(0, 1900, 160), FRotator::ZeroRotator, Spawn);
    Player->GetHealthComponent()->SetMaxHealth(100.f, true);
    Player->GetCharacterMovement()->DisableMovement();
    const auto Put = [Player](const FVector& Location)
    {
        Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics);
        Player->GetCharacterMovement()->DisableMovement();
    };
    const auto Origin = FTransform::Identity;
    auto* Pool = World->SpawnActorDeferred<AJTSIcePoolGrid>(AJTSIcePoolGrid::StaticClass(), Origin);
    Pool->bVoronoi = true;
    Pool->PoolDepth = 340.f;
    Pool->EscapeWells = { FVector2D(-1100, 2050), FVector2D(1100, 2050) };
    Pool->FinishSpawning(Origin);
    auto* Move = Player->GetCharacterMovement();
    const int32 WalkCell = Pool->CellAt(FVector(-1030,-1020,0));
    if (!TestTrue(TEXT("Walking fixture has a Voronoi floe"), WalkCell != INDEX_NONE)) return false;
    auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const FVector BreakLocation = Pool->GetCellCenter(WalkCell);
    Perception->ReportGroundAction(BreakLocation, Pool, EJTSMarsVibration::IceBreak);
    TestEqual(TEXT("Ice break attracts an underwater juvenile to the vibrating floe"),
        Perception->FindIceAmbushCell(*Pool, BreakLocation - FVector(0, 0, 130), 300.f), WalkCell);
    Put(Pool->GetCellCenter(WalkCell) + FVector(0,0,Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.));
    Move->SetMovementMode(MOVE_Walking);
    Move->FindFloor(Player->GetActorLocation(), Move->CurrentFloor, false);
    Move->Velocity = FVector(500.,0.,0.);
    TestTrue(TEXT("500 cm/s fixture is supported by the ice"), Move->CurrentFloor.HitResult.GetActor() == Pool);
    TestFalse(TEXT("Normal walking speed does not express sprint intent"), Player->IsActivelySprinting());
    for (int32 Step = 1; Step <= 21; ++Step)
    {
        Pool->UpdateVoronoiPool(World->GetTimeSeconds() + Step * .1, .1f);
        if (Step == 2) TestTrue(TEXT("A passing foot cracks fresh ice within 0.2 s"),
            Pool->GetCellState(WalkCell) == EJTSIceCellState::Cracked);
        if (Step == 15 || Step == 20) TestTrue(TEXT("Deep warning precedes collapse"),
            Pool->GetCellState(WalkCell) == EJTSIceCellState::Thin);
    }
    TestTrue(TEXT("One player breaks a fresh floe at 2.1 s"), Pool->GetCellState(WalkCell) == EJTSIceCellState::Broken);
    Pool->InitializeCellState();
    Pool->OnRep_Cells();
    Move->FindFloor(Player->GetActorLocation(), Move->CurrentFloor, false);

    UFunction* SprintIntent = Player->FindFunction(TEXT("ServerSetSprintIntent"));
    if (!TestNotNull(TEXT("Sprint intent RPC is available"), SprintIntent)) return false;
    bool bSprintRequested = true;
    Player->ProcessEvent(SprintIntent, &bSprintRequested);
    Move->Velocity = FVector(800., 0., 0.);
    TestTrue(TEXT("800 cm/s sprint fixture has active server sprint intent"), Player->IsActivelySprinting());
    Pool->UpdateVoronoiPool(World->GetTimeSeconds() + 1., .1f);
    TestTrue(TEXT("First sprint step removes 18 plus 80 per second"),
        FMath::IsNearlyEqual(Pool->Voronoi.Integrity[WalkCell], 74.f, .02f));
    Pool->UpdateVoronoiPool(World->GetTimeSeconds() + 1.1, .1f);
    TestTrue(TEXT("Sprint between steps removes 80 per second"),
        FMath::IsNearlyEqual(Pool->Voronoi.Integrity[WalkCell], 66.f, .02f));
    bSprintRequested = false;
    Player->ProcessEvent(SprintIntent, &bSprintRequested);

    auto* Planet = World->SpawnActor<AJTSPlanetAnchor>(FVector(0,0,-2000), FRotator::ZeroRotator);
    auto* Fish = World->SpawnActor<AJTSPlanetSurfaceCreature>(BreakLocation - FVector(0,0,125), FRotator::ZeroRotator, Spawn);
    auto* Hunter = Fish->FindComponentByClass<UJTSCreatureTacticsComponent>();
    Hunter->Tactic = EJTSCreatureTactic::IcePatrol;
    Hunter->bAquaticPatrol = true;
    const auto Hunt = [&](int32 Steps)
    {
        for (int32 I = 0; I < Steps; ++I)
        {
            Advance(.05f);
            Hunter->Update(Planet, .05f);
        }
    };
    Hunter->Update(Planet, .05f);
    TestTrue(TEXT("A moving player attracts pursuit without a ram"), Hunter->Posture == EJTSCreaturePosture::Attack);
    Move->Velocity = FVector::ZeroVector;
    Hunt(6);
    TestTrue(TEXT("Stopping on ice triggers a warning"), Hunter->Posture == EJTSCreaturePosture::Warning);
    Put(BreakLocation - FVector(0,0,110));
    Hunt(11);
    TestTrue(TEXT("Submerging cancels the ram and pursuit"), Hunter->Posture == EJTSCreaturePosture::Rest
        && Pool->GetCellState(WalkCell) != EJTSIceCellState::Broken);

    Pool->InitializeCellState();
    Pool->OnRep_Cells();
    Put(BreakLocation + FVector(0,0,Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.));
    Move->SetMovementMode(MOVE_Walking);
    Move->FindFloor(Player->GetActorLocation(), Move->CurrentFloor, false);
    // Keep the crack light so that foot pressure alone cannot account for the break.
    const float NormalLoad = Pool->FootLoadPerSecond;
    Pool->FootLoadPerSecond = 0.f;
    Pool->DamageCell(WalkCell, 9.f);
    TestTrue(TEXT("Light crack before impact"), Pool->GetCellState(WalkCell) == EJTSIceCellState::Cracked);
    Hunt(21);
    TestTrue(TEXT("One ram shatters lightly cracked ice and sends the adult away"),
        Pool->GetCellState(WalkCell) == EJTSIceCellState::Broken && Hunter->Posture == EJTSCreaturePosture::Retreat);
    Fish->Destroy();
    Planet->Destroy();
    Pool->FootLoadPerSecond = NormalLoad;
    Pool->InitializeCellState();
    Pool->OnRep_Cells();

    auto* WetValve = World->SpawnActor<AJTSB3HeatingValve>(FVector(-1100,1975,80), FRotator::ZeroRotator, Spawn);
    Put(FVector(-1100,1905,150));
    WetValve->SetInteractionHeld_Implementation(Player, true);
    Advance(.55f);
    TestTrue(TEXT("Dry valve hold has partial progress"), WetValve->GetSharedInteractionProgress_Implementation() > 0.f);
    Put(FVector(-1100,2050,-85));
    TestFalse(TEXT("Valve cannot be used while submerged within reach"), WetValve->CanExecuteInteraction_Implementation(Player));
    auto* Climb = Player->FindComponentByClass<UJTSWallClimbComponent>();
    Climb->ToggleAttach();
    TestFalse(TEXT("A submerged player cannot invoke automatic wall-climb"), Climb->TryAutoAttach());
    TestFalse(TEXT("A submerged player cannot invoke manual wall-climb"), Climb->IsClimbing());
    Advance(1.1f);
    TestEqual(TEXT("Falling in interrupts the ratchet before a gear latches"), WetValve->GetGear(), 0);
    TestEqual(TEXT("Interrupted hold resets shared partial progress"), WetValve->GetSharedInteractionProgress_Implementation(), 0.f);
    WetValve->Destroy();

    auto* Wall = World->SpawnActor<AStaticMeshActor>(FVector(120, 0, 140), FRotator::ZeroRotator, Spawn);
    auto* WallMesh = Wall->GetStaticMeshComponent();
    WallMesh->SetMobility(EComponentMobility::Movable);
    WallMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    WallMesh->SetCollisionProfileName(TEXT("BlockAll"));
    Wall->SetActorScale3D(FVector(.5, 4., 4.));
    Put(FVector(0, 0, 155));
    Player->SetActorRotation(FRotator::ZeroRotator);
    Climb->ToggleAttach();
    TestTrue(TEXT("Dry wall accepts the climb before the swimmer enters water"), Climb->IsClimbing());
    Player->SetActorLocation(FVector(35, 0, -65), false, nullptr, ETeleportType::TeleportPhysics);
    static_cast<UActorComponent*>(Climb)->TickComponent(.025f, LEVELTICK_All, nullptr);
    TestFalse(TEXT("An existing grip releases when it enters B3 water"), Climb->IsClimbing());
    TestTrue(TEXT("Water release restores falling movement"), Move->IsFalling());
    Wall->Destroy();
    auto* Bridge = World->SpawnActorDeferred<AJTSB3Bridge>(AJTSB3Bridge::StaticClass(), FTransform(FVector(0, 360, 90)));
    Bridge->bAutomatic = true;
    Bridge->Span = 1440.f;
    for (int32 I = 0; I < 4; ++I)
    {
        const FVector Position(-900 + I*600, 2210, 160);
        const FTransform Transform(Position);
        auto* Valve = World->SpawnActorDeferred<AJTSB3HeatingValve>(AJTSB3HeatingValve::StaticClass(), Transform);
        Valve->ValveIndex = I;
        Valve->Bridge = Bridge;
        Valve->FinishSpawning(Transform);
        Bridge->HeatingValves.Add(Valve);
    }
    Bridge->FinishSpawning(FTransform(FVector(0, 360, 90)));
    for (int32 I = 0; I < Bridge->HeatingValves.Num(); ++I)
    {
        auto* Valve = Bridge->HeatingValves[I].Get();
        Put(Valve->GetActorLocation() + FVector(0, -100, 0));
        Valve->SetInteractionHeld_Implementation(Player, true);
        Advance(1.45f);
        Valve->SetInteractionHeld_Implementation(Player, false);
        TestEqual(TEXT("Partial turn rolls back to the latched gear"), Valve->GetGear(), 1);
        TestTrue(TEXT("Wheel progress returns to 20 percent"), FMath::IsNearlyEqual(
            Valve->GetSharedInteractionProgress_Implementation(), .2f, .001f));
        Valve->SetInteractionHeld_Implementation(Player, true);
        Advance(4.1f);
        TestEqual(TEXT("Five gears latch"), Valve->GetGear(), 5);
        TestFalse(TEXT("Bridge remains stowed before the central terminal restarts"), Bridge->IsDeployed());
    }
    auto* Expedition = Game->GetSubsystem<UJTSExpeditionSubsystem>();
    TestTrue(TEXT("All four valves unlock the terminal"), Expedition->GetSnapshot().FacilityFlagIds.Contains(AJTSB3Bridge::HeatingCompleteFlag));
    TestFalse(TEXT("Valves alone do not publish bridge deployment"), Expedition->GetSnapshot().FacilityFlagIds.Contains(AJTSB3Bridge::BridgeFlag));
    Expedition->SetFacilityFlag(AJTSIcePoolGrid::RestartedFlag);
    TestTrue(TEXT("Central terminal restart starts bridge deployment"), Bridge->IsDeployed());
    Advance(4.1f);
    TestTrue(TEXT("Bridge reaches 14.4 m with a 2.6 m collision deck"), Bridge->GetDeployRatio() == 1.
        && Bridge->DeckCollision->GetUnscaledBoxExtent().Equals(FVector(130, 720, 22.5)));

    auto* Inventory = Player->GetInventoryComponent();
    FJTSItemInstance Amber;
    Amber.ItemId = EJTSItemId::Vermicake;
    Amber.StackCount = 3;
    int32 Remaining = 0;
    Inventory->TryAddItem(Amber, Remaining);
    auto* Button = World->SpawnActor<AJTSB3ModuleButton>(FVector(0, -2440, 160), FRotator::ZeroRotator, Spawn);
    Put(FVector(0, -2490, 160));
    Expedition->SetFacilityFlag(TEXT("Mars_Power"));
    auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
    Battery.ReserveSeconds = 38*15;
    Battery.ShopCursorIndex = 7;
    Button->Module = EJTSB3Module::Terrain;
    Button->Press(Player,7);
    TestTrue(TEXT("Server denies a forged terrain page before terminal sync"), !Battery.Owns(7) && Battery.PoolKg()==38.f);
    Expedition->SetFacilityFlag(Battery.BasePlanFlag());
    Battery.ShopCursorIndex = 8;
    Button->Press(Player,8);
    TestEqual(TEXT("Cryo purchase rejects missing map without debit"), Battery.PoolKg(), 38.f);
    for (const EJTSB3Module Module : {EJTSB3Module::Biology, EJTSB3Module::Terrain, EJTSB3Module::Condenser})
    {
        Battery.ShopCursorIndex = 6 + int32(Module);
        Button->Press(Player,Battery.ShopCursorIndex);
        TestTrue(TEXT("Exchange publishes team module"), JTSB3Progression::Has(World, Module));
    }
    TestEqual(TEXT("All three modules cost 38 kg from common pool"), Battery.PoolKg(), 0.f);
    TestEqual(TEXT("Shop leaves inventory cakes untouched"), Inventory->GetItemCount(Amber.ItemId), 3);
    Put(FVector(0, 1900, 185));
    Player->RequestB3Condenser(Pool, 0);
    TestTrue(TEXT("Tablet entry rejects requests without focused first-person communicator"),
        Pool->GetCondenserAge(0) >= FJTSB3VoronoiIce::CooldownSeconds);
    TestTrue(TEXT("Server accepts an eligible condenser activation"), Pool->ActivateCondenser(0, *Player));
    TestFalse(TEXT("Server enforces cooldown"), Pool->ActivateCondenser(0, *Player));

    // The freezing wave seals a hole above a swimmer, including while the
    // broken mesh is still sinking. It cannot serve as a self or team rescue.
    const int32 SealCell = Pool->CellAt(FVector(-1200,-1200,0));
    const FVector SealCenter = Pool->GetCellCenter(SealCell);
    TestTrue(TEXT("Open a hole for the condenser"), Pool->DamageCell(SealCell, 100.f));
    Put(SealCenter - FVector(0,0,38.));
    Move->SetMovementMode(MOVE_Custom, UJTSCharacterMovementComponent::ColdWaterMode);
    Pool->UpdateVoronoiPool(World->GetTimeSeconds(), 0.f);
    TestTrue(TEXT("The swimmer is in the hole"), Pool->GetSubmergedPlayers().Contains(Player));
    TestFalse(TEXT("The ice edge cannot rescue a swimmer"), Pool->CanRescue(Player, Player, SealCenter, SealCell));
    TestFalse(TEXT("A safe-surface search cannot lift the swimmer"), Pool->Rescue(*Player, SealCenter));
    TestFalse(TEXT("The legacy pull cannot place a swimmer on the ice"), Pool->MoveToSurface(*Player, SealCenter));
    Pool->UpdateVoronoiPool(World->GetTimeSeconds() + FJTSB3VoronoiIce::FreezeSeconds + .1, 0.f);
    const double Ceiling = -FJTSB3VoronoiIce::Thickness - Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    TestTrue(TEXT("The restored floe blocks the swimmer from above"),
        Pool->GetCellState(SealCell) == EJTSIceCellState::Thick && Pool->GetCellCollision(SealCell)->IsCollisionEnabled()
        && Pool->GetSubmergedPlayers().Contains(Player) && Player->GetActorLocation().Z <= Ceiling
        && FVector::DistSquared2D(Player->GetActorLocation(), SealCenter) < 1.);
    Move->bRunPhysicsWithNoController = true;
    for (int32 N = 0; N < 24; ++N)
    {
        Player->AddMovementInput(FVector::UpVector, 1.f, true);
        Advance(.025f);
    }
    TestTrue(TEXT("Holding up cannot swim through solid ice"),
        Move->CustomMovementMode == UJTSCharacterMovementComponent::ColdWaterMode
        && Player->GetActorLocation().Z <= Ceiling + 1. && Pool->GetSubmergedPlayers().Contains(Player));
    Move->bRunPhysicsWithNoController = false;

    TestTrue(TEXT("Swimming between the two ladder shafts stays in cold water"), Pool->IsSubmergedAt(FVector(0,1985,-310)));
    TestTrue(TEXT("Diving behind a ladder keeps vertical swim controls"), Pool->IsSubmergedAt(FVector(-1100,2200,-330)));
    TestFalse(TEXT("The entry platform stays dry"), Pool->IsSubmergedAt(FVector(-1100,2260,90)));
    TestFalse(TEXT("Water does not extend beyond the pool sides"), Pool->IsSubmergedAt(FVector(-2200,1985,-310)));
    const FVector Well(-1100,2050,-139);
    Put(Well);
    Advance(.25f);
    TestTrue(TEXT("Left well is connected cold water"), Pool->GetSubmergedPlayers().Contains(Player));
    for (int32 I = 0; I < 18; ++I)
    {
        Pool->ReportJuvenileContact(*Player);
        Advance(.25f);
    }
    TestTrue(TEXT("Sustained juvenile contacts signal a school in water"), Pool->HasJuvenileBeacon(*Player));
    auto* WellDeck = World->SpawnActor<AStaticMeshActor>(FVector(-1100,2330,67.5), FRotator::ZeroRotator, Spawn);
    auto* DeckMesh = WellDeck->GetStaticMeshComponent();
    DeckMesh->SetMobility(EComponentMobility::Movable);
    DeckMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
    DeckMesh->SetCollisionProfileName(TEXT("BlockAll"));
    WellDeck->SetActorScale3D(FVector(2.4,3.2,.45));

    auto* Ladder = World->SpawnActor<AJTSPoolLadder>(FVector(-1100,2140,0), FRotator(0,180,0), Spawn);
    Ladder->Pool = Pool;
    Ladder->bUseFixedLanding = true;
    Ladder->FixedLanding = FVector(0,-124,90);
    Move->bRunPhysicsWithNoController = true;
    Move->SetMovementMode(MOVE_Custom, UJTSCharacterMovementComponent::ColdWaterMode);
    Ladder->SetInteractionHeld_Implementation(Player, true);
    Advance(.4f);
    Ladder->Interact_Implementation(Player);
    Ladder->SetInteractionHeld_Implementation(Player, false);
    TestEqual(TEXT("Grabbing the well ladder starts the climbing mode"), Move->CustomMovementMode,
        UJTSCharacterMovementComponent::PoolExitMode);
    Advance(.6f);
    TestTrue(TEXT("Well climber advances up the ladder before reaching the deck"),
        Move->CustomMovementMode == UJTSCharacterMovementComponent::PoolExitMode
        && Player->GetActorLocation().Z > Well.Z + 10.f && Player->GetActorLocation().Z < 90.f);
    // From the underwater hang the player must keep climbing toward the deck.
    for (int I = 0; I < 200 && Move->CustomMovementMode == UJTSCharacterMovementComponent::PoolExitMode; ++I)
    {
        Player->AddMovementInput(-Move->GetGravityDirection(), 1.f, true);
        Advance(.025f);
    }
    Advance(.25f);
    TestTrue(TEXT("Well climber finishes standing on the deck"), Move->IsMovingOnGround()
        && Player->GetActorLocation().Y > 2170.f && Player->GetActorLocation().Z > 90.f);
    return true;
}

#endif
