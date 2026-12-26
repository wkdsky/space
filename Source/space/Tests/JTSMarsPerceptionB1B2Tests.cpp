#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/BoxComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/World/JTSPlanetAnchor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsPerceptionB1B2, "JTS.Mars.PerceptionAndB1B2",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsPerceptionB1B2::RunTest(const FString&)
{
    auto* Game = NewObject<UGameInstance>(GEngine);
    Game->InitializeStandalone();
    UWorld* World = Game->GetWorld();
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
    if (!TestNotNull(TEXT("Game world creates its perception subsystem"), Perception)) return false;

    auto Advance = [&](double Seconds)
    {
        for (int32 Step = 0; Step < FMath::RoundToInt(Seconds * 20); ++Step)
        {
            ++GFrameCounter;
            World->Tick(LEVELTICK_All, .05f);
        }
    };
    const auto BoxAt = [&](const FVector& Center, const FVector& Extent, bool bBlocks)
    {
        auto* Actor = World->SpawnActor<AActor>();
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->AddInstanceComponent(Box);
        Actor->SetRootComponent(Box);
        Box->InitBoxExtent(Extent);
        Box->SetCollisionProfileName(bBlocks ? TEXT("BlockAll") : TEXT("NoCollision"));
        Box->RegisterComponent();
        Actor->SetActorLocation(Center);
        return Actor;
    };
    const FVector Site(10000, 10000, 10000);
    auto* Player = World->SpawnActor<AJTSCharacter>(Site, FRotator::ZeroRotator);
    auto* Partner = World->SpawnActor<AJTSCharacter>(Site + FVector(0, -220, 0), FRotator::ZeroRotator);
    Player->GetCharacterMovement()->DisableMovement();
    Partner->GetCharacterMovement()->DisableMovement();
    auto* Inventory = Player->GetInventoryComponent();
    const auto LampItem = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::WaistLamp);
    const auto Pickaxe = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Pickaxe);
    const auto MovePlayer = [&](const FVector& Location) { Player->SetActorLocation(Location, false, nullptr, ETeleportType::TeleportPhysics); };
    Inventory->RestoreItems({LampItem}, 0, true);

    const EJTSMarsVibration Actions[] = {EJTSMarsVibration::SlowWalk, EJTSMarsVibration::Walk,
        EJTSMarsVibration::Run, EJTSMarsVibration::Landing};
    const float Soft[] = {1, 2, 4, 6};
    const float Hard[] = {0, 0, 1, 3};
    const FVector Soil = Site + FVector(0, 4000, 0);
    auto* SoftZone = BoxAt(Soil, FVector(150), false);
    auto* HardZone = BoxAt(Soil + FVector(800, 0, 0), FVector(150), false);
    Perception->RegisterSoilZone(SoftZone, true);
    Perception->RegisterSoilZone(HardZone, false);
    FJTSMarsVibration Vibration;
    for (int32 Index = 0; Index < UE_ARRAY_COUNT(Actions); ++Index)
    {
        Perception->ReportGroundAction(Soil, Player, Actions[Index]);
        Perception->ReportGroundAction(Soil + FVector(800, 0, 0), Player, Actions[Index]);
        TestTrue(TEXT("Soft soil records each gait/landing at its specified strength"),
            Perception->FindStrongestVibration(Soil, 200, Vibration) && Vibration.Zone.Get() == SoftZone && Vibration.Strength == Soft[Index]);
        const bool bHardDetected = Perception->FindStrongestVibration(Soil + FVector(800, 0, 0), 200, Vibration);
        TestTrue(TEXT("Hard ground suppresses walks and attenuates runs/landing"),
            bHardDetected == (Hard[Index] > 0) && Vibration.Strength == Hard[Index]);
        Advance(.8);
    }
    Perception->ReportGroundAction(Soil - FVector(10, 0, 0), Player, EJTSMarsVibration::Walk);
    Perception->ReportGroundAction(Soil + FVector(10, 0, 0), Partner, EJTSMarsVibration::Run);
    TestTrue(TEXT("Two players add vibration in the same bed"), Perception->FindStrongestVibration(Soil, 200, Vibration)
        && Vibration.Strength == 6.f && Vibration.Source.Get() == Partner);
    Advance(.8);
    TestFalse(TEXT("Expired vibration no longer draws creatures"), Perception->FindStrongestVibration(Soil, 200, Vibration));

    FJTSMarsLightTarget Light;
    FJTSMarsLightTarget Work;
    const FVector Front = Player->GetActorLocation() + FVector(550, 0, 40);
    TestTrue(TEXT("Waist lamp is immediately eligible inside its cone"), Perception->FindBrightestMothTarget(Front, 1500, Light)
        && Light.Source.Get() == Player && Light.Kind == EJTSMarsLight::WaistLamp);
    TestFalse(TEXT("Waist lamp cannot light behind the player"), Perception->IsIlluminated(Site - FVector(400, 0, -40)));
    TestFalse(TEXT("Waist lamp rejects points outside 8 m"), Perception->IsIlluminated(Site + FVector(900, 0, 40)));
    auto* Fog = World->SpawnActor<AJTSSporeFogCloud>(Site, FRotator::ZeroRotator);
    TestTrue(TEXT("Dense fog shortens waist lamp to 3 m"), Perception->GetWaistLampRange(Player) == 300.f
        && !Perception->IsIlluminated(Front) && Perception->IsIlluminated(Site + FVector(240, 0, 40)));
    Fog->Destroy();

    // A rotated hazard tests local fan axes as well as server damage/perception timing.
    const FVector Lane = Site + FVector(0, 0, 5000);
    auto* Jet = World->SpawnActor<AJTSFacilityHazard>(Lane, FRotator(0, 90, 0));
    Jet->CompletedFlag = TEXT("TestCrossFlow");
    Jet->Bounds->SetBoxExtent(FVector(1000, 190, 90));
    Jet->VentSeconds = 4.f;
    auto* Bank = World->SpawnActor<AJTSFacilityHazard>(Lane + Jet->GetActorRightVector() * 490., Jet->GetActorRotation());
    Bank->Bounds->SetBoxExtent(FVector(1200, 300, 90));
    const FVector End = Jet->GetActorForwardVector() * 850.;
    Expedition->SetFacilityFlag(Jet->CompletedFlag);
    Advance(1.6);
    const auto& Wake = Bank->Visual->GetCustomPrimitiveData().Data;
    TestTrue(TEXT("An adjacent bank receives the purge on its near edge but remains toxic"),
        Wake.Num() >= 7 && Wake[3] == 300.f && Wake[5] == 4.f && FMath::IsNearlyEqual(Wake[6], 1.2f)
        && Bank->ContainsSporeFog(Bank->GetActorLocation()));
    TestTrue(TEXT("Opposed jets leave the middle toxic until both fronts meet"),
        !Jet->ContainsSporeFog(Lane + End) && !Jet->ContainsSporeFog(Lane - End)
        && Perception->GetFogDensity(Lane) > 0.f && !Jet->bFogCleared);
    Advance(3.);
    TestTrue(TEXT("Purge reaches the centre"), Jet->bFogCleared && Perception->GetFogDensity(Lane) == 0.f);
    Expedition->ClearFacilityFlag(Jet->CompletedFlag);
    Advance(.4);
    TestTrue(TEXT("Cutting power stops the wake"), Wake.Num() >= 7 && Wake[5] == 0.f);
    Bank->Destroy();
    Jet->VentDirection = -1;
    Expedition->SetFacilityFlag(Jet->CompletedFlag);
    Advance(1.6);
    TestTrue(TEXT("Single fan sweeps inward only from its own end"),
        !Jet->ContainsSporeFog(Lane + End) && Jet->ContainsSporeFog(Lane - End));
    Expedition->ClearFacilityFlag(Jet->CompletedFlag);
    Advance(.4);
    TestTrue(TEXT("Interrupted purge resets exposure"), Jet->ContainsSporeFog(Lane + End));
    Jet->Destroy();

    const FVector FarSide = Site - FVector(2400, 0, 0);
    auto* RoomWideZone = World->SpawnActor<AJTSInteriorZone>(Site - FVector(1000, 0, 0), FRotator::ZeroRotator);
    RoomWideZone->Bounds->SetBoxExtent(FVector(1550, 500, 350));
    RoomWideZone->bRoomWideLampAttraction = true;
    auto* Trellis = BoxAt(Site - FVector(1100, 0, 0), FVector(50, 150, 100), true);
    TestTrue(TEXT("B2 moths acquire a switched-on lamp 24 m away behind the wearer and behind a trellis"),
        Perception->FindBrightestMothTarget(FarSide, 1500, Light) && Light.Source.Get() == Player);
    TestFalse(TEXT("Room-wide attraction does not change the actual light beam"), Perception->IsIlluminated(FarSide));
    MovePlayer(Site + FVector(700, 0, 0));
    TestFalse(TEXT("An active lamp in another room is not a greenhouse target"), Perception->FindBrightestMothTarget(FarSide, 1500, Light));
    MovePlayer(Site);
    Inventory->RequestToggleWaistLamp();
    TestFalse(TEXT("Switching off stops the immediate B2 lamp signal"), Perception->FindBrightestMothTarget(FarSide, 1500, Light));
    Inventory->RequestToggleWaistLamp();
    Trellis->Destroy();
    RoomWideZone->Destroy();

    auto* Terminal = World->SpawnActor<AJTSControlTerminal>(Site + FVector(220, 0, 0), FRotator::ZeroRotator);
    Terminal->CredentialId = TEXT("TestB1Credential");
    Terminal->RestartingFlag = TEXT("TestB1Reading");
    Terminal->RestartedFlag = TEXT("TestB1Complete");
    Terminal->ReadSeconds = 10.5f;
    Inventory->RestoreItems({LampItem, UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)}, 1, true);
    Terminal->Interact_Implementation(Player);
    TestTrue(TEXT("Reading terminal registers a physically lit screen immediately"), Terminal->IsSlotLocked() && Perception->IsIlluminated(Front));
    Advance(7.8);
    TestTrue(TEXT("Fixed light warmer than zero but under eight seconds is ineligible"), Perception->FindBrightestMothTarget(Front, 1500, Light)
        && Light.Kind == EJTSMarsLight::WaistLamp);
    Advance(.4);
    TestTrue(TEXT("Terminal screen becomes the brighter target after eight continuous seconds"), Perception->FindBrightestMothTarget(Front, 1500, Light)
        && Light.Kind == EJTSMarsLight::TerminalScreen && Light.Source.Get() == Terminal);
    Advance(2.5);
    TestTrue(TEXT("Terminal remains continuously lit through restart completion"), Perception->FindBrightestMothTarget(Front, 1500, Light)
        && Light.Source.Get() == Terminal && Expedition->GetSnapshot().FacilityFlagIds.Contains(Terminal->RestartedFlag));
    Terminal->Destroy();

    auto* Guide = World->SpawnActor<AJTSFluorescentGuide>(Site - FVector(350, 0, -40), FRotator::ZeroRotator);
    Advance(.2);
    TestTrue(TEXT("Uncharged guide glows within 3 m"), !Guide->bCharged && Guide->Light->AttenuationRadius == 300.f);
    Guide->SetActorLocation(Site + FVector(350, 0, 40));
    Advance(.2);
    TestTrue(TEXT("A waist lamp charges the guide"), Guide->bCharged);
    Inventory->RestoreItems({}, 0);

    const FVector BarrierPosition = Site + FVector(0, 700, 0);
    auto* Barrier = World->SpawnActor<AJTSMyceliumBarrier>(BarrierPosition, FRotator::ZeroRotator);
    MovePlayer(BarrierPosition + FVector(120, 0, 0));
    Barrier->TakeDamage(1000.f, FDamageEvent(), nullptr, Player);
    TestFalse(TEXT("Unarmed or ranged damage cannot break a mycelium barrier"), Barrier->bPropBroken);
    Inventory->RestoreItems({Pickaxe}, 0);
    for (int32 Hit = 0; Hit < 12; ++Hit)
    {
        Barrier->TakeDamage(25.f, FDamageEvent(), nullptr, Player);
        Advance(.32);
    }
    TestFalse(TEXT("Barrier survives the first twelve confirmed pickaxe contacts"), Barrier->bPropBroken);
    Barrier->TakeDamage(25.f, FDamageEvent(), nullptr, Player);
    TestTrue(TEXT("Final pickaxe contact breaks barrier and emits a 4 m cloud"), Barrier->bPropBroken
        && Perception->GetFogDensity(BarrierPosition + FVector(399, 0, 0)) == 1.f
        && Perception->GetFogDensity(BarrierPosition + FVector(401, 0, 0)) == 0.f);

    const FVector Workshop = Site + FVector(0, 10000, 0);
    auto* Planet = World->SpawnActor<AJTSPlanetAnchor>(Workshop - FVector(0, 0, 1000000), FRotator::ZeroRotator);
    auto* Room = World->SpawnActor<AJTSInteriorZone>(Workshop, FRotator::ZeroRotator);
    Room->Planet = Planet;
    Room->Bounds->SetBoxExtent(FVector(1500, 1500, 500));
    auto* Floor = BoxAt(Workshop - FVector(0, 0, 25), FVector(1500, 1500, 25), true);
    Room->FloorActors.Add(Floor);
    auto* Wall = BoxAt(Workshop + FVector(490, 0, 100), FVector(15, 80, 100), true);
    auto* WorkLight = World->SpawnActor<AJTSWorkLight>(Workshop + FVector(380, 0, 60), FRotator::ZeroRotator);
    auto* Sac = World->SpawnActor<AJTSSporeSac>(Workshop + FVector(190, 53, 45), FRotator::ZeroRotator);
    auto* Roller = World->SpawnActor<AJTSPlanetSurfaceCreature>(Workshop, FRotator::ZeroRotator);
    auto* RollTactics = Roller->FindComponentByClass<UJTSCreatureTacticsComponent>();
    RollTactics->Tactic = EJTSCreatureTactic::Roll;
    TestTrue(TEXT("Roller uses the standard settlement initialization on interior floor"), Roller->InitializeForSettlement_Implementation(Planet, Workshop, Workshop));
    MovePlayer(Workshop + FVector(380, -180, 95));
    Partner->SetActorLocation(Workshop + FVector(380, 180, 95));
    WorkLight->Interact_Implementation(Player);
    WorkLight->Interact_Implementation(Partner);
    TestTrue(TEXT("Work light is immediately effective within 12 m and rejects a second activation"),
        WorkLight->bActive && !WorkLight->CanExecuteInteraction_Implementation(Partner)
        && Perception->FindWorkLight(Workshop + FVector(0, 0, 40), Work, Roller) && Work.Source.Get() == WorkLight
        && !Perception->FindWorkLight(Workshop + FVector(-850, 0, 40), Work, Roller));
    Advance(2);
    TestTrue(TEXT("Work light startles a straight roll, which bursts a sac and ends at a wall"),
        Sac->bBurst && RollTactics->Posture == EJTSCreaturePosture::Stunned
        && Roller->GetActorLocation().X > Workshop.X + 390 && Roller->GetActorLocation().X < Wall->GetActorLocation().X);
    MovePlayer(Roller->GetActorLocation() + FVector(0, -130, 94));
    TestTrue(TEXT("Impact immediately exposes a vulnerable roller without an interaction prompt"),
        RollTactics->DamageMultiplier() == 2.f && !Roller->CanInteract_Implementation(Player)
        && Roller->GetInteractionPrompt_Implementation(Player).IsEmpty());
    Roller->Interact_Implementation(Player);
    TestEqual(TEXT("Interact leaves the roller upright and stunned"), RollTactics->Posture, EJTSCreaturePosture::Stunned);
    MovePlayer(Site);
    Partner->SetActorLocation(Site + FVector(0, -220, 0));
    Advance(8.f);
    TestEqual(TEXT("Impact vulnerability ends with the stun"), RollTactics->DamageMultiplier(), 1.f);
    Roller->Destroy();
    Wall->Destroy();

    auto* Ambient = World->SpawnActorDeferred<AJTSFacilityHazard>(AJTSFacilityHazard::StaticClass(),
        FTransform(Workshop + FVector(-750, 0, 0)));
    Ambient->CompletedFlag = TEXT("Mars_B1_Restarted");
    Ambient->FogClearPowerFlag = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;
    Ambient->FinishSpawning(FTransform(Workshop + FVector(-750, 0, 0)));
    auto* Band = World->SpawnActor<AJTSFlowingFogBand>(Workshop + FVector(-750, 0, 0), FRotator::ZeroRotator);
    Band->Path->SetSplinePoints({FVector::ZeroVector, FVector(1000, 0, 0)}, ESplineCoordinateSpace::Local);
    const FVector InFog = Ambient->GetActorLocation() - FVector(0, 0, 220);
    const float NormalFog = Perception->GetFogDensity(InFog);
    TestTrue(TEXT("Ambient spores stop at their configured height"),
        Ambient->ContainsSporeFog(InFog) && !Ambient->ContainsSporeFog(InFog + FVector(0, 0, 120)));
    Expedition->SetFacilityFlag(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
    Expedition->SetFacilityFlag(TEXT("Mars_B1_Restarting"));
    Advance(.2);
    const FVector BandStart = Band->BandBounds->GetComponentLocation();
    Advance(1);
    TestTrue(TEXT("Restart sends a four-meter fog band along its spline at 2 m/s"), Band->bFlowing
        && FMath::IsNearlyEqual(FVector::Dist(BandStart, Band->BandBounds->GetComponentLocation()), 200., 15.)
        && Band->BandBounds->GetUnscaledBoxExtent().Y == 200);
    Expedition->ClearFacilityFlag(TEXT("Mars_B1_Restarting"));

    const FVector Greenhouse = Site + FVector(14000, 0, 0);
    TArray<AJTSGreenhouseLightZone*> Zones;
    for (int32 Index = 0; Index < 6; ++Index)
    {
        const FVector Position = Greenhouse + FVector((Index % 3) * 1200, (Index / 3) * 1600, 0);
        const FTransform Transform(Position);
        auto* Zone = World->SpawnActorDeferred<AJTSGreenhouseLightZone>(AJTSGreenhouseLightZone::StaticClass(), Transform);
        Zone->ZoneIndex = Index;
        Zone->FinishSpawning(Transform);
        Zones.Add(Zone);
        TestEqual(TEXT("Each normal 40-second slot selects its zone"), AJTSGreenhouseLightZone::GetCyclingZone(Index * 40. + .5, false), Index);
        TestEqual(TEXT("Each fast six-second slot selects its zone"), AJTSGreenhouseLightZone::GetCyclingZone(Index * 6. + .5, true), Index);
    }
    TestTrue(TEXT("Exactly one greenhouse zone is initially lit"), Zones.FilterByPredicate([](const auto* Zone) { return Zone->bLit; }).Num() == 1);
    TestTrue(TEXT("Each zone bounds represents 12 by 16 meters"), Zones[0]->Bounds->GetUnscaledBoxExtent().X == 600
        && Zones[0]->Bounds->GetUnscaledBoxExtent().Y == 800);
    Expedition->SetFacilityFlag(TEXT("Mars_B2_Restarting"));
    Advance(.2);
    TestTrue(TEXT("Restart begins its synchronized rotation in zone zero"), Zones[0]->bLit && !Zones[1]->bLit);
    Advance(6.05);
    TestTrue(TEXT("Next zone lights at six seconds without attracting moths yet"), !Zones[0]->bLit && Zones[1]->bLit
        && !Perception->FindBrightestMothTarget(Zones[1]->GetActorLocation(), 300, Light));
    FVector Dark;
    TestTrue(TEXT("A lit greenhouse cell resolves an adjacent unlit destination"),
        AJTSGreenhouseLightZone::IsLitAt(World, Zones[1]->GetActorLocation())
        && AJTSGreenhouseLightZone::FindDarkZone(World, Zones[1]->GetActorLocation(), Dark)
        && !AJTSGreenhouseLightZone::IsLitAt(World, Dark));
    Expedition->ClearFacilityFlag(TEXT("Mars_B2_Restarting"));

    auto* SwitchZone = Zones[3];
    auto* Switch = World->SpawnActor<AJTSLightSwitchBox>(SwitchZone->GetActorLocation(), FRotator::ZeroRotator);
    Switch->Zone = SwitchZone;
    MovePlayer(Switch->GetActorLocation() + FVector(0, -120, 95));
    Switch->Interact_Implementation(Player);
    Advance(8.2);
    TestTrue(TEXT("A switch forces a dark zone on at the highest light priority"), SwitchZone->bLit
        && Perception->FindBrightestMothTarget(SwitchZone->GetActorLocation(), 1500, Light) && Light.Kind == EJTSMarsLight::ForcedZone);
    TestFalse(TEXT("Switch cannot change the override inside its 20-second cooldown"), Switch->CanExecuteInteraction_Implementation(Player));

    const FVector TrapPosition = Site - FVector(5000, 0, 0);
    auto* Trap = World->SpawnActor<AJTSInsectTrap>(TrapPosition, FRotator::ZeroRotator);
    auto* Flock = World->SpawnActor<AJTSPlanetSurfaceCreature>(TrapPosition + FVector(260, 0, 0), FRotator::ZeroRotator);
    auto* OutsideFlock = World->SpawnActor<AJTSPlanetSurfaceCreature>(TrapPosition + FVector(450, 0, 0), FRotator::ZeroRotator);
    for (auto* Creature : {Flock, OutsideFlock})
        Creature->FindComponentByClass<UJTSCreatureTacticsComponent>()->Tactic = EJTSCreatureTactic::LightFlock;
    auto* FlockHealth = Flock->FindComponentByClass<UJTSHealthComponent>();
    auto* FlockTactics = Flock->FindComponentByClass<UJTSCreatureTacticsComponent>();
    FlockHealth->SetMaxHealth(10);
    MovePlayer(TrapPosition + FVector(0, -125, 95));
    Trap->Interact_Implementation(Player);
    Advance(1.05);
    TestTrue(TEXT("Trap burn removes about 5 health per second within 3.5 m"),
        FMath::IsNearlyEqual(FlockHealth->GetHealth(), 5.f, .6f) && OutsideFlock->IsAlive()
        && OutsideFlock->FindComponentByClass<UJTSHealthComponent>()->GetHealthNormalized() == 1.f);
    Advance(1.15);
    TestTrue(TEXT("Lethal trap burn disperses the flock without creating a corpse"),
        FlockTactics->Posture == EJTSCreaturePosture::Dispersed && !Flock->CanInteract_Implementation(Player));
    Advance(6.1);
    TestTrue(TEXT("After warmup the trap attracts within 15 m"),
        Perception->FindBrightestMothTarget(TrapPosition - FVector(1490, 0, 0), 1600, Light) && Light.Source.Get() == Trap
        && !Perception->FindBrightestMothTarget(TrapPosition - FVector(1510, 0, 0), 1600, Light));
    Advance(12.0);
    TestTrue(TEXT("After 20 seconds the trap shuts off and enters cooldown"), !Trap->bActive && !Trap->CanExecuteInteraction_Implementation(Player));
    MovePlayer(Switch->GetActorLocation() + FVector(0, -120, 95));
    Switch->Interact_Implementation(Player);
    TestFalse(TEXT("Same switch can force the zone off after cooldown"), SwitchZone->bLit);
    TestTrue(TEXT("Barrier cloud expires at 20 seconds"), Perception->GetFogDensity(BarrierPosition) == 0.f);

    Advance(59);
    TestTrue(TEXT("Guide charge expires at sixty seconds"), !Guide->bCharged);
    TestTrue(TEXT("Forced-off zone remains overridden while underlying cycle reaches it"), !SwitchZone->bLit
        && AJTSGreenhouseLightZone::GetCyclingZone(World->GetTimeSeconds(), false) == SwitchZone->ZoneIndex);
    Advance(1.4);
    TestTrue(TEXT("Expired switch override returns the zone to its lit cycle"), SwitchZone->bLit);
    MovePlayer(TrapPosition + FVector(0, -125, 95));
    TestTrue(TEXT("Trap can be used again after forty seconds of cooling"), Trap->CanExecuteInteraction_Implementation(Player));
    MovePlayer(WorkLight->GetActorLocation() + FVector(0, -120, 95));
    TestTrue(TEXT("Work light rearms after its cooldown"), !WorkLight->bActive && WorkLight->CanExecuteInteraction_Implementation(Player));

    Advance(38.7);
    TestFalse(TEXT("Flock stays scattered before 120 seconds"), Flock->IsAlive());
    Advance(3);
    TestTrue(TEXT("Flock reforms at full health after 120 seconds"), Flock->IsAlive()
        && FlockHealth->GetHealthNormalized() == 1.f && FlockTactics->Posture == EJTSCreaturePosture::Rest);
    TestTrue(TEXT("Weapon damage uses the same scatter path"), Flock->TakeDamage(100.f, FDamageEvent(), nullptr, Player) > 0
        && FlockTactics->Posture == EJTSCreaturePosture::Dispersed);
    Advance(42);
    TestFalse(TEXT("Burst sac grows back after 180 seconds before restart"), Sac->bBurst);
    Sac->TakeDamage(10.f, FDamageEvent(), nullptr, Player);
    TestTrue(TEXT("A normal hit can burst a regenerated sac"), Sac->bBurst);
    Expedition->SetFacilityFlag(TEXT("Mars_B1_Restarted"));
    Expedition->SetFacilityFlag(TEXT("Mars_B2_Restarted"));
    Advance(.2);
    TestTrue(TEXT("B1 completion clears ambient spores and flowing fog"), NormalFog > 0
        && Ambient->bFogCleared && Perception->GetFogDensity(InFog) == 0 && !Band->bFlowing);
    TestTrue(TEXT("B2 completion starts a continuously running trap"), Trap->bActive && !Trap->CanExecuteInteraction_Implementation(Player));
    Advance(181);
    TestTrue(TEXT("Completed B1 prevents regrowth"), Sac->bBurst);
    TestTrue(TEXT("Completed B2 prevents an already scheduled flock reformation"), !Flock->IsAlive()
        && FlockTactics->Posture == EJTSCreaturePosture::Dispersed && Trap->bActive);
    Expedition->ClearFacilityFlag(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
    Advance(5.2);
    TestTrue(TEXT("A depleted greenhouse lets dispersed moths reform"), Flock->IsAlive() && !Trap->bActive);
    TestTrue(TEXT("Ambient spores return after depletion"), Ambient->ContainsSporeFog(InFog)
        && Perception->GetFogDensity(InFog) == NormalFog);
    return true;
}

#endif
