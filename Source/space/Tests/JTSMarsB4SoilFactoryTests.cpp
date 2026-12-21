#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Camera/CameraActor.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EnhancedInputComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSThermalWormAnimInstance.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Animation/AnimSequence.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSHandScannerComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSRangedWeaponComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEnemySettlement.h"

namespace
{
const FTransform RoomPose(FRotator(0, 37, 0), FVector(0, 0, 100000));
constexpr float StepSeconds = .025f;

struct FSoilWorld
{
    FSoilWorld()
    {
        Game = NewObject<UGameInstance>(GEngine);
        Game->InitializeStandalone();
        World = Game->GetWorld();
        World->InitializeActorsForPlay(FURL());
        World->SetGameState(World->SpawnActor<AJTSGameState>());
        Expedition = Game->GetSubsystem<UJTSExpeditionSubsystem>();
        Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
        World->BeginPlay();
        World->GetWorldSettings()->NotifyBeginPlay();
        Planet = World->SpawnActor<AJTSPlanetAnchor>();
        auto* Room = Spawn<AJTSInteriorZone>(FVector(0, 0, 350));
        Room->Planet = Planet;
        Room->Bounds->SetBoxExtent(FVector(3500, 3500, 550));
        auto* Floor = Spawn<AActor>(FVector(0, 0, -25));
        auto* Box = NewObject<UBoxComponent>(Floor);
        Floor->SetRootComponent(Box);
        Box->SetBoxExtent(FVector(3500, 3500, 25));
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->RegisterComponent();
        Floor->SetActorTransform(At(FVector(0, 0, -25)));
        Room->FloorActors.Add(Floor);
    }

    ~FSoilWorld()
    {
        World->EndPlay(EEndPlayReason::Quit);
        Game->Shutdown();
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
        GFrameCounter = PreviousFrame;
    }

    static FTransform At(const FVector& Local) { return FTransform(RoomPose.GetRotation(), RoomPose.TransformPosition(Local)); }
    static FVector Point(double X, double Y = 0, double Z = 0) { return RoomPose.TransformPosition(FVector(X, Y, Z)); }
    static FVector Local(const AActor& Actor) { return RoomPose.InverseTransformPosition(Actor.GetActorLocation()); }

    template<typename T>
    T* Spawn(const FVector& Offset = FVector::ZeroVector)
    {
        FActorSpawnParameters Params;
        Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        return World->SpawnActor<T>(T::StaticClass(), At(Offset), Params);
    }

    AJTSCharacter* SpawnPlayer(const FVector& Offset)
    {
        auto* Player = Spawn<AJTSCharacter>(Offset);
        Player->GetHealthComponent()->SetMaxHealth(100, true);
        Player->GetCharacterMovement()->DisableMovement();
        return Player;
    }

    AJTSWindrowTurner* SpawnTurner(AJTSSoilBed* Bed, AJTSControlTerminal* Terminal, double Y, float Progress = 0)
    {
        const auto Pose = At(FVector(0, Y, 75));
        auto* Turner = World->SpawnActorDeferred<AJTSWindrowTurner>(AJTSWindrowTurner::StaticClass(), Pose);
        Turner->Bed = Bed;
        Turner->Terminal = Terminal;
        Turner->InitialProgress = Progress;
        Turner->FinishSpawning(Pose);
        return Turner;
    }

    AJTSPlanetSurfaceCreature* SpawnWorm(double X, double Y)
    {
        const auto Pose = At(FVector(X, Y, 0));
        auto* Worm = World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(AJTSPlanetSurfaceCreature::StaticClass(), Pose);
        Worm->FindComponentByClass<UJTSCreatureTacticsComponent>()->Tactic = EJTSCreatureTactic::BurrowBite;
        Worm->FinishSpawning(Pose);
        return Worm;
    }

    void Step()
    {
        ++GFrameCounter;
        World->Tick(LEVELTICK_All, StepSeconds);
    }

    void Advance(float Seconds)
    {
        for (int32 Index = 0; Index < FMath::RoundToInt(Seconds / StepSeconds); ++Index) Step();
    }

    uint64 PreviousFrame = GFrameCounter;
    UGameInstance* Game = nullptr;
    UWorld* World = nullptr;
    AJTSPlanetAnchor* Planet = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    UJTSMarsPerceptionSubsystem* Perception = nullptr;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB4Perception, "JTS.Mars.B4SoilFactory.Vibration",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB4Perception::RunTest(const FString&)
{
    FSoilWorld Test;
    auto* Bed = Test.Spawn<AJTSSoilBed>();
    FJTSMarsVibration Signal;
    Test.Perception->ReportGroundAction(Test.Point(0, 350), nullptr, EJTSMarsVibration::SlowWalk);
    TestFalse(TEXT("Concrete SlowWalk produces no vibration"), Test.Perception->FindStrongestVibration(Test.Point(0, 350), 100, Signal));
    Test.Perception->ReportGroundAction(Test.Point(0), nullptr, EJTSMarsVibration::SlowWalk);
    TestTrue(TEXT("Soil SlowWalk produces strength 1 and identifies its bed"),
        Test.Perception->FindStrongestVibration(Test.Point(0), 100, Signal) && Signal.Strength == 1 && Signal.Zone.Get() == Bed);
    TestFalse(TEXT("A single slow step cannot start a worm ambush"), Test.Perception->FindBurrowVibration(Test.Point(0), Signal));
    Test.Perception->ReportGroundAction(Test.Point(0), nullptr, EJTSMarsVibration::SlowWalk);
    TestTrue(TEXT("Two soft-soil steps combine and are heard at 400 cm"), Test.Perception->FindBurrowVibration(Test.Point(400), Signal));
    TestFalse(TEXT("Strength 2 is inaudible beyond 400 cm"), Test.Perception->FindBurrowVibration(Test.Point(401), Signal));
    Test.Advance(.8f);
    Test.Perception->ReportGroundAction(Test.Point(0), nullptr, EJTSMarsVibration::Run);
    TestTrue(TEXT("Strength 4 is heard at 800 cm"), Test.Perception->FindBurrowVibration(Test.Point(800), Signal));
    TestFalse(TEXT("Strength 4 is inaudible beyond 800 cm"), Test.Perception->FindBurrowVibration(Test.Point(801), Signal));
    Test.Advance(.8f);
    Bed->Destroy();
    Test.Perception->ReportGroundAction(Test.Point(0), nullptr, EJTSMarsVibration::SlowWalk);
    TestFalse(TEXT("Destroyed beds unregister their soil bounds"), Test.Perception->FindStrongestVibration(Test.Point(0), 100, Signal));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB4Turners, "JTS.Mars.B4SoilFactory.TurnersAndTerminal",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB4Turners::RunTest(const FString&)
{
    FSoilWorld Test;
    auto* Terminal = Test.Spawn<AJTSControlTerminal>(FVector(-1500, -600, 75));
    auto* Operator = Test.SpawnPlayer(FVector(-1500, -240, 95));
    AJTSWindrowTurner* Turners[4];
    for (int32 Index = 0; Index < 4; ++Index)
    {
        const double Y = Index * 700;
        Turners[Index] = Test.SpawnTurner(Test.Spawn<AJTSSoilBed>(FVector(0, Y, 0)), Terminal, Y);
    }
    auto* Turner = Turners[0];
    Turner->Interact_Implementation(Operator);
    TestFalse(TEXT("No power means E cannot start a turner"), Turner->bRunning);
    TestEqual(TEXT("Zero running turners pauses the terminal"), Terminal->GetExternalSpeedMultiplier(), 0.f);
    Test.Expedition->SetFacilityFlag(AJTSWindrowTurner::PowerFlag);
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Operator->SetActorLocation(Test.Point(-1500, Index * 700 - 240, 95));
        Turners[Index]->Interact_Implementation(Operator);
        constexpr float Expected[] = {1.f, 1.6f, 2.f, 2.f};
        TestEqual(TEXT("Room terminal counts all effective turners"), Terminal->GetExternalOperatingUnits(), Index + 1);
        TestEqual(TEXT("Room terminal applies the correct multiplier"), Terminal->GetExternalSpeedMultiplier(), Expected[Index]);
    }
    Operator->SetActorLocation(Test.Point(-1290, 0, 95));
    auto* OnConcrete = Test.SpawnPlayer(FVector(-1290, 245, 95));
    Operator->GetHealthComponent()->SetMaxHealth(10.f, true);
    OnConcrete->GetHealthComponent()->SetMaxHealth(10.f, true);
    Test.Advance(2);
    TestTrue(TEXT("A turner advances 300 cm in two seconds"), FMath::IsNearlyEqual(Test.Local(*Turner).X, -1200., 9.));
    TestEqual(TEXT("One 3 HP impact leaves the player blocking the bed at 7 HP"), Operator->GetHealthComponent()->GetHealth(), 7.f);
    TestEqual(TEXT("The nearby concrete aisle is safe"), OnConcrete->GetHealthComponent()->GetHealth(), 10.f);
    Test.Perception->EmitVibration(Test.Point(900), 40, Operator, Turner->Bed);
    FJTSMarsVibration Signal;
    TestTrue(TEXT("A live turner emits strength 10 with its bed and outranks player vibration across the bed"),
        Test.Perception->FindBurrowVibration(Test.Point(900), Signal) && Signal.Source.Get() == Turner
        && Signal.Zone.Get() == Turner->Bed && Signal.Strength == 10);
    Operator->SetActorLocation(Test.Point(0, -900, 95));
    Test.Advance(18);
    TestTrue(TEXT("The turner reaches the opposite edge at 20 seconds"), FMath::IsNearlyEqual(Test.Local(*Turner).X, 1500., 9.));
    Test.Advance(20);
    TestTrue(TEXT("The turner returns to its starting edge at 40 seconds"), FMath::IsNearlyEqual(Test.Local(*Turner).X, -1500., 9.));
    Test.Expedition->ClearFacilityFlag(AJTSWindrowTurner::PowerFlag);
    Test.Advance(.1f);
    TestFalse(TEXT("Removing power stops all travel"), Turner->bRunning);
    TestEqual(TEXT("Removing power pauses the terminal without delaying its zero count"), Terminal->GetExternalSpeedMultiplier(), 0.f);

    Test.Expedition->SetFacilityFlag(AJTSWindrowTurner::PowerFlag);
    auto* ExtraBed = Test.Spawn<AJTSSoilBed>(FVector(0, 2800, 0));
    auto* Auto = Test.SpawnTurner(ExtraBed, nullptr, 2800);
    TestFalse(TEXT("An untouched turner starts idle"), Auto->bRunning);
    Test.Expedition->SetFacilityFlag(AJTSWindrowTurner::RestartingFlag);
    Test.Advance(.1f);
    TestTrue(TEXT("Docking the communicator starts the restart surge"), Auto->bRunning && Auto->bAutomatic);
    Test.Expedition->SetFacilityFlag(AJTSWindrowTurner::RestartedFlag);
    Test.Expedition->ClearFacilityFlag(AJTSWindrowTurner::RestartingFlag);
    Test.Advance(179.75f);
    TestTrue(TEXT("Restart adds a full three-minute automatic patrol"), Auto->bRunning && Auto->bAutomatic);
    Test.Advance(.4f);
    TestFalse(TEXT("Automatic patrol expires at 180 seconds"), Auto->bRunning || Auto->bAutomatic);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB4Burrow, "JTS.Mars.B4SoilFactory.BurrowBite",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB4Burrow::RunTest(const FString&)
{
    FSoilWorld Test;
    Test.Expedition->SetFacilityFlag(AJTSWindrowTurner::PowerFlag);
    auto* Bed = Test.Spawn<AJTSSoilBed>();
    auto* Terminal = Test.Spawn<AJTSControlTerminal>(FVector(-1500, 450, 70));
    auto* Turner = Test.SpawnTurner(Bed, Terminal, 0);
    auto* Player = Test.SpawnPlayer(FVector(-1500, -250, 95));
    Turner->Interact_Implementation(Player);
    auto* Worm = Test.SpawnWorm(-1100, 0);
    auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
    Test.Advance(.1f);
    Tactics->Update(Test.Planet, 0);
    auto* Dust = Worm->FindComponentByClass<UInstancedStaticMeshComponent>();
    TestTrue(TEXT("A turner locks the worm into a visible dust warning while underground"),
        Tactics->Posture == EJTSCreaturePosture::Warning && Dust && Dust->IsVisible() && !Worm->GetActorEnableCollision());
    Test.Advance(1.225f);
    Tactics->Update(Test.Planet, 0);
    TestFalse(TEXT("Solo warning lasts at least 1.25 seconds"), Turner->bJammed);
    Test.Advance(.05f);
    Tactics->Update(Test.Planet, 0);
    TestTrue(TEXT("The worm first emerges without instantly jamming the turner"),
        Tactics->Posture == EJTSCreaturePosture::Attack && Dust && !Dust->IsVisible() && Worm->GetActorEnableCollision()
        && !Turner->bJammed);
    Test.Advance(.9f);
    Tactics->Update(Test.Planet, 0);
    TestTrue(TEXT("The worm jams the running turner at the end of the lunge"), Turner->bJammed && !Turner->bRunning);
    TestEqual(TEXT("The jam pauses the actual room terminal"), Terminal->GetExternalSpeedMultiplier(), 0.f);
    FJTSMarsVibration Signal;
    TestFalse(TEXT("A jam stops attracting other worms immediately"), Test.Perception->FindBurrowVibration(Test.Point(0), Signal));
    const FVector Contact = Worm->GetActorLocation() + Worm->GetActorRightVector() * 67 + Worm->GetActorUpVector() * 95;
    Player->SetActorLocation(Contact, false, nullptr, ETeleportType::TeleportPhysics);
    Test.Advance(.58f);
    const float BeforeContact = Player->GetHealthComponent()->GetHealth();
    Tactics->Update(Test.Planet, 0);
    const float FirstContact = Player->GetHealthComponent()->GetHealth();
    TestTrue(TEXT("The jammed worm hurts a player touching its exposed body"), FirstContact < BeforeContact);
    Test.Advance(.4f);
    Tactics->Update(Test.Planet, 0);
    TestEqual(TEXT("The same player is protected during the contact cooldown"), Player->GetHealthComponent()->GetHealth(), FirstContact);
    Test.Advance(.73f);
    Tactics->Update(Test.Planet, 0);
    TestTrue(TEXT("Sustained contact with the jammed worm hurts again"), Player->GetHealthComponent()->GetHealth() < FirstContact);
    Test.Advance(.25f);
    Tactics->Update(Test.Planet, 0);
    TestTrue(TEXT("Jammer stays exposed past the normal attack window for players to clear it"), Worm->GetActorEnableCollision());
    Test.Advance(1.f);
    TestTrue(TEXT("A living worm holds the jam beyond three seconds and cannot be reset"), Turner->bJammed
        && !Turner->CanExecuteInteraction_Implementation(Player));
    TestTrue(TEXT("An exposed jammer can be hit through the normal damage entry point"),
        Worm->TakeDamage(10000, FDamageEvent(), nullptr, Player) > 0);
    Test.Advance(.1f);
    TestTrue(TEXT("Killing the worm releases the jam and resumes the previous operating state"), !Turner->bJammed && Turner->bRunning);

    // A second player changes the warning duration. With no machine nearby the worm attacks the player.
    auto* Partner = Test.SpawnPlayer(FVector(1370, 900, 95));
    auto* Other = Test.SpawnWorm(1200, 900);
    auto* OtherTactics = Other->FindComponentByClass<UJTSCreatureTacticsComponent>();
    Test.Perception->EmitVibration(Test.Point(1200, 900), 4.f, Partner);
    OtherTactics->Update(Test.Planet, 0);
    Test.Advance(.975f);
    OtherTactics->Update(Test.Planet, 0);
    TestEqual(TEXT("Multiplayer warning is still active before 1.0 seconds"), OtherTactics->Posture, EJTSCreaturePosture::Warning);
    Test.Advance(.05f);
    OtherTactics->Update(Test.Planet, 0);
    Test.Advance(.92f);
    OtherTactics->Update(Test.Planet, 0);
    TestEqual(TEXT("A worm without a machine enters its attack window"), OtherTactics->Posture, EJTSCreaturePosture::Attack);
    TestTrue(TEXT("Its forward lunge hurts the nearby player"), Partner->GetHealthComponent()->GetHealth() < 100.f);
    Test.Advance(1.8f);
    OtherTactics->Update(Test.Planet, 0);
    TestEqual(TEXT("Unattached worms stay exposed while recovering"), OtherTactics->Posture, EJTSCreaturePosture::Attack);
    Test.Advance(.2f);
    OtherTactics->Update(Test.Planet, 0);
    TestEqual(TEXT("A nearby player keeps the exposed worm attacking"), OtherTactics->Posture, EJTSCreaturePosture::Attack);
    const float BeforeSweep = Partner->GetHealthComponent()->GetHealth();
    Test.Advance(.92f);
    OtherTactics->Update(Test.Planet, 0);
    TestTrue(TEXT("The follow-up sweep damages the nearby player"), Partner->GetHealthComponent()->GetHealth() < BeforeSweep);
    Partner->SetActorLocation(Test.Point(2100, 900, 95), false, nullptr, ETeleportType::TeleportPhysics);
    Test.Advance(1.5f);
    OtherTactics->Update(Test.Planet, 0);
    TestEqual(TEXT("The worm retreats when no player remains in reach"), OtherTactics->Posture, EJTSCreaturePosture::Retreat);

    auto* Quick = Test.SpawnWorm(Test.Local(*Turner).X, 0);
    TestTrue(TEXT("Second worm can jam the same machine"), Turner->TryJam(Quick));
    Quick->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000, nullptr, Player, true);
    Test.Advance(2.9f);
    TestTrue(TEXT("An early kill cannot bypass the three-second jam minimum"), Turner->bJammed);
    Test.Advance(.2f);
    TestFalse(TEXT("A dead jammer is cleared when the minimum expires"), Turner->bJammed);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB1Roll, "JTS.Mars.B1Roll.WarningsChaseAndHardImpact",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB1Roll::RunTest(const FString&)
{
    FSoilWorld Test;
    const auto SpawnRoller = [&](const FVector& Local, bool bPassive)
    {
        const FTransform Pose = Test.At(Local);
        auto* Creature = Test.World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(AJTSPlanetSurfaceCreature::StaticClass(), Pose);
        auto* Tactics = Creature->FindComponentByClass<UJTSCreatureTacticsComponent>();
        Tactics->Tactic = EJTSCreatureTactic::Roll;
        Tactics->bPassive = bPassive;
        Tactics->DetectRadius = 1100;
        Tactics->AttackSpeed = 285;
        Creature->FinishSpawning(Pose);
        Creature->InitializeForSettlement_Implementation(Test.Planet, Pose.GetLocation(), Pose.GetLocation());
        return Creature;
    };
    const auto Obstacle = [&](const FVector& Local)
    {
        auto* Actor = Test.Spawn<AActor>(Local);
        auto* Box = NewObject<UBoxComponent>(Actor);
        Actor->SetRootComponent(Box);
        Box->SetBoxExtent(FVector(25, 190, 130));
        Box->SetCollisionProfileName(TEXT("BlockAll"));
        Box->RegisterComponent();
        Actor->SetActorTransform(Test.At(Local));
        return Actor;
    };
    auto* Player = Test.SpawnPlayer(FVector(960, 0, 95));
    auto* Roller = SpawnRoller(FVector::ZeroVector, false);
    auto* Ally = SpawnRoller(FVector(-33, 38, 0), true);
    auto* Tactics = Roller->FindComponentByClass<UJTSCreatureTacticsComponent>();
    const FVector Start = Roller->GetActorLocation();
    Test.Advance(.15f);
    TestEqual(TEXT("The unlit player is detected beyond charge range and shown a warning"), Tactics->Posture, EJTSCreaturePosture::Warning);
    Test.Advance(.66f);
    TestTrue(TEXT("The roller chases toward the unlit player while separating from its close companion"),
        FVector::Dist(Roller->GetActorLocation(), Start) > 60.
        && FVector::Dist(Ally->GetActorLocation(), Roller->GetActorLocation()) > 90.
        && Tactics->Posture != EJTSCreaturePosture::Stunned);
    double WarningAt = -1.;
    for (int32 Index = 0; Index < 125 && Tactics->Posture != EJTSCreaturePosture::Attack; ++Index)
    {
        Test.Step();
        if (Tactics->Posture == EJTSCreaturePosture::Warning && WarningAt < 0.) WarningAt = Test.World->GetTimeSeconds();
    }
    if (!TestEqual(TEXT("The roller eventually charges a reachable target"), Tactics->Posture, EJTSCreaturePosture::Attack)) return false;
    TestTrue(TEXT("The locked charge has at least half a second of warning and starts within its range"),
        WarningAt >= 0. && Test.World->GetTimeSeconds() - WarningAt >= .55
        && FVector::Dist(Roller->GetActorLocation(), Player->GetActorLocation()) <= 770.);
    const FVector ChargeStart = Roller->GetActorLocation();
    const FVector Heading = Roller->GetActorForwardVector();
    const FVector Side = Roller->GetActorRightVector();
    const FVector Up = Roller->GetActorUpVector();
    Ally->SetActorLocation(ChargeStart + Heading * 170, false, nullptr, ETeleportType::TeleportPhysics);
    Player->SetActorLocation(ChargeStart + Heading * 450 + Side * 520 + Up * 95, false, nullptr, ETeleportType::TeleportPhysics);
    auto* Wall = Obstacle(RoomPose.InverseTransformPosition(ChargeStart + Heading * 520 + Up * 100));
    Test.Advance(.47f);
    TestTrue(TEXT("A full-speed path through a companion does not stun the roller"),
        Tactics->Posture == EJTSCreaturePosture::Attack && FVector::Dist(Roller->GetActorLocation(), ChargeStart) > 200.);
    Test.Advance(.52f);
    TestEqual(TEXT("A frontal collision with a solid wall stuns"), Tactics->Posture, EJTSCreaturePosture::Stunned);
    Wall->Destroy();
    TestTrue(TEXT("Stunned B1 rollers can be damaged immediately"), Tactics->DamageMultiplier() > 1.);
    const double ObservedStun = Test.World->GetTimeSeconds();
    while (Tactics->Posture == EJTSCreaturePosture::Stunned && Test.World->GetTimeSeconds() - ObservedStun < 4.)
        Test.Step();
    TestTrue(TEXT("Solo hard-impact stun clears after about three seconds"),
        Tactics->Posture == EJTSCreaturePosture::Rest
        && FMath::IsNearlyEqual(Test.World->GetTimeSeconds() - ObservedStun, 3., .55));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB1RollMeleeAndPlatform, "JTS.Mars.B1Roll.MeleeAndPlatform",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB1RollMeleeAndPlatform::RunTest(const FString&)
{
    FSoilWorld Test;
    auto* Player = Test.SpawnPlayer(FVector(250, 0, 95));
    const FTransform Pose = Test.At(FVector::ZeroVector);
    auto* Roller = Test.World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(AJTSPlanetSurfaceCreature::StaticClass(), Pose);
    auto* Tactics = Roller->FindComponentByClass<UJTSCreatureTacticsComponent>();
    Tactics->Tactic = EJTSCreatureTactic::Roll;
    Tactics->AttackSpeed = 285;
    Roller->FinishSpawning(Pose);
    Roller->InitializeForSettlement_Implementation(Test.Planet, Pose.GetLocation(), Pose.GetLocation());
    const float Health = Player->GetHealthComponent()->GetHealth();
    Test.Advance(.2f);
    TestTrue(TEXT("Close target is approached on foot"), Test.Local(*Roller).X > 10
        && Tactics->Posture == EJTSCreaturePosture::Rest);
    for (int32 I = 0; I < 32 && !Tactics->IsRollMeleeAttack(); ++I) Test.Step();
    TestTrue(TEXT("Close attack uses the uncurled melee posture"), Tactics->IsRollMeleeAttack());
    Test.Advance(.25f);
    TestTrue(TEXT("Melee hits in front during the lunge"), Player->GetHealthComponent()->GetHealth() < Health);
    Test.Advance(.28f);
    TestTrue(TEXT("Melee recovers without a stun"), Tactics->Posture == EJTSCreaturePosture::Rest);

    const FVector BeforeProbe = Test.Local(*Roller);
    Player->SetActorLocation(Test.At(BeforeProbe + FVector(200, 0, 260)).GetLocation());
    Test.Advance(1.5f);
    TestTrue(TEXT("Roller pauses near the elevated target"), FVector::Dist(Test.Local(*Roller), BeforeProbe) < 30
        && Tactics->Posture == EJTSCreaturePosture::Rest);
    Test.Advance(.9f);
    TestTrue(TEXT("Roller walks away after the brief platform probe"), Tactics->Posture == EJTSCreaturePosture::Rest
        && FVector::Dist(Test.Local(*Roller), BeforeProbe) > 20);
    Player->SetActorLocation(Roller->GetActorLocation() + Roller->GetActorForwardVector() * 135 + Roller->GetActorUpVector() * 95);
    Test.Advance(.23f);
    TestTrue(TEXT("A ground-level return reacquires the player before the ignore timer"), Tactics->IsRollMeleeAttack());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsElevatorLook, "JTS.Mars.Elevator.LookQueueAndThreshold",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsElevatorLook::RunTest(const FString&)
{
    FSoilWorld Test;
    auto* Lift = Test.Spawn<AJTSPhysicalElevator>();
    Lift->DoorSeconds = .25f;
    Lift->TravelSeconds = .6f;
    const FTransform PanelPose = Test.At(FVector(360, -150, 123));
    auto* UpperHall = Test.World->SpawnActorDeferred<AJTSPhysicalElevatorButton>(
        AJTSPhysicalElevatorButton::StaticClass(), PanelPose);
    UpperHall->Elevator = Lift;
    UpperHall->FinishSpawning(PanelPose);
    TestTrue(TEXT("Idle hall panel has an empty call indicator"), UpperHall->CallLight->Text.IsEmpty());

    Lift->Request(0, true);
    TestEqual(TEXT("Cabin destination starts closing"), Lift->GetPhase(), EJTSElevatorPhase::Closing);
    Lift->Request(1, false);
    TestEqual(TEXT("Same-floor exterior call reopens immediately"), Lift->GetPhase(), EJTSElevatorPhase::Opening);
    TestTrue(TEXT("Reopening retains the other-floor request"), Lift->IsCallPending(0, true));
    Test.Advance(.28f);
    Lift->Request(0, true);
    TestEqual(TEXT("Selecting the destination again releases boarding hold"), Lift->GetPhase(), EJTSElevatorPhase::Closing);
    Test.Advance(.3f);
    Lift->Request(1, false);
    Lift->Request(0, false);
    TestTrue(TEXT("Both hall calls and the car call can coexist while traveling"), Lift->IsCallPending(0, false)
        && Lift->IsCallPending(1, false) && Lift->IsCallPending(0, true));
    TestEqual(TEXT("Queued hall call displays the ASCII indicator"), UpperHall->CallLight->Text.ToString(), FString(TEXT("ON")));
    TestEqual(TEXT("An opposite call preserves the current direction"), Lift->GetDirection(), -1);
    Test.Advance(.87f);
    TestTrue(TEXT("Downward stop serves both requests at B0 and retains upper call"),
        Lift->GetStop() == 0 && Lift->GetPhase() == EJTSElevatorPhase::Stopped && !Lift->IsCallPending(0, true)
        && !Lift->IsCallPending(0, false) && Lift->IsCallPending(1, false));
    auto* Passenger = Test.SpawnPlayer(FVector(120, 0, 95));
    Test.Advance(3.1f);
    TestEqual(TEXT("Threshold occupancy pauses the hold"), Lift->GetPhase(), EJTSElevatorPhase::Stopped);
    Passenger->SetActorLocation(Test.Point(500, 500, 95));
    Test.Advance(2.75f);
    TestEqual(TEXT("The remaining boarding interval is preserved"), Lift->GetPhase(), EJTSElevatorPhase::Stopped);
    Test.Advance(.35f);
    TestTrue(TEXT("Queued upper call reverses only after boarding"), Lift->GetDirection() == 1
        && Lift->GetPhase() == EJTSElevatorPhase::Closing);
    Passenger->SetActorLocation(Test.Point(120, 0, 95));
    Test.Advance(.05f);
    TestTrue(TEXT("A passenger entering during closing reverses the doors and retains demand"),
        Lift->GetPhase() == EJTSElevatorPhase::Opening && Lift->IsCallPending(1, false));
    Passenger->Destroy();
    Test.Advance(4.55f);
    TestTrue(TEXT("The elevator returns to idle after serving the final call"),
        Lift->GetStop() == 1 && Lift->GetDirection() == 0 && Lift->GetPhase() == EJTSElevatorPhase::Stopped
        && !Lift->IsCallPending(1, false));
    TestTrue(TEXT("Serving the hall call clears the indicator"), UpperHall->CallLight->Text.IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB4Population, "JTS.Mars.B4SoilFactory.WormPopulation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB4Population::RunTest(const FString&)
{
    FSoilWorld Test;
    struct FSettlementAccess : AJTSPlanetEnemySettlement
    {
        static void Configure(AJTSPlanetEnemySettlement* Settlement, const TArray<TObjectPtr<AActor>>& Anchors)
        {
            Settlement->*(&FSettlementAccess::EnemyClass) = AJTSPlanetSurfaceCreature::StaticClass();
            Settlement->*(&FSettlementAccess::SpawnAnchors) = Anchors;
            Settlement->*(&FSettlementAccess::ReductionFlag) = AJTSWindrowTurner::RestartedFlag;
            Settlement->*(&FSettlementAccess::bMaintainPopulation) = true;
            Settlement->SetInitialPopulation(Anchors.Num());
        }
    };
    TArray<TObjectPtr<AActor>> Anchors;
    for (int32 Index = 0; Index < 4; ++Index) Anchors.Add(Test.Spawn<AActor>(FVector(300 + Index * 400, 0, 0)));
    // Plain AActor has no root by default. Supply one so the placement uses the real test floor.
    for (int32 Index = 0; Index < Anchors.Num(); ++Index)
    {
        auto* Root = NewObject<USceneComponent>(Anchors[Index]);
        Anchors[Index]->SetRootComponent(Root);
        Root->RegisterComponent();
        Anchors[Index]->SetActorTransform(Test.At(FVector(300 + Index * 400, 0, 0)));
    }
    auto* Settlement = Test.Spawn<AJTSPlanetEnemySettlement>();
    FSettlementAccess::Configure(Settlement, Anchors);
    Settlement->Activate(Test.Planet, nullptr);
    if (!TestEqual(TEXT("Each anchored mouth spawns one occupant"), Settlement->GetSpawnedEnemyCount(), 4)) return false;
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(Test.World); It; ++It)
        if (FMath::IsNearlyEqual(Test.Local(**It).X, 300., 2.))
        {
            It->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000, nullptr, nullptr, true);
            break;
        }
    TestEqual(TEXT("Dead occupants are removed from the live count"), Settlement->GetSpawnedEnemyCount(), 3);
    Test.Advance(89.75f);
    TestEqual(TEXT("The empty anchor stays empty before 90 seconds"), Settlement->GetSpawnedEnemyCount(), 3);
    Test.Advance(.5f);
    TestEqual(TEXT("A dead occupant returns to its anchor at 90 seconds"), Settlement->GetSpawnedEnemyCount(), 4);
    Test.Expedition->SetFacilityFlag(AJTSWindrowTurner::RestartedFlag);
    Test.Advance(.3f);
    TestEqual(TEXT("Restart immediately halves the active occupants"), Settlement->GetSpawnedEnemyCount(), 2);
    TestTrue(TEXT("Restart hides exactly half of the mouths"),
        !Anchors[0]->IsHidden() && !Anchors[1]->IsHidden() && Anchors[2]->IsHidden() && Anchors[3]->IsHidden());
    Test.Advance(90.3f);
    TestEqual(TEXT("Closed mouths stay empty beyond another respawn cycle"), Settlement->GetSpawnedEnemyCount(), 2);
    return true;
}


IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsB4FuelCell, "JTS.Mars.B4SoilFactory.VermicakePower",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsB4FuelCell::RunTest(const FString&)
{
    FSoilWorld Test;
    auto* Player = Test.SpawnPlayer(FVector(160, 0, 90));
    auto* Terminal = Test.Spawn<AJTSControlTerminal>(FVector(650, 0, 90));
    auto* Cell = Test.Spawn<AJTSBioFuelCell>();
    Cell->Terminal = Terminal;
    Cell->Feedstock = EJTSItemId::Vermicake;
    Cell->SecondsPerItem = .6f;
    Test.Advance(.15f);
    TestEqual(TEXT("An empty fuel cell pauses the terminal"), Terminal->GetExternalSpeedMultiplier(), 0.f);
    auto* Inventory = Player->GetInventoryComponent();
    FIntProperty* Capacity = FindFProperty<FIntProperty>(UJTSInventoryComponent::StaticClass(), TEXT("BaseInventoryCapacity"));
    if (!TestNotNull(TEXT("Inventory capacity can exercise a second page"), Capacity)) return false;
    Capacity->SetPropertyValue_InContainer(Inventory, 12);
    TArray<FJTSItemInstance> Legacy;
    Legacy.SetNum(12);
    Legacy[9] = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake, 3);
    Inventory->RestoreItems(Legacy, 0);
    TestEqual(TEXT("New specimens start unknown"), UJTSDiscoveryComponent::DisplayName(Player, Legacy[9]).ToString(), FString(TEXT("???")));
    TestTrue(TEXT("Pickup enters the visible quickbar even with a partial storage stack"),
        Inventory->TryAddItemById(EJTSItemId::Vermicake, 10));
    TestEqual(TEXT("Stack cap is eight"), Inventory->GetItemAtSlot(0).StackCount, 8);
    TestEqual(TEXT("Remainder uses the next visible slot"), Inventory->GetItemAtSlot(1).StackCount, 2);
    TestEqual(TEXT("Previous saves keep their stored stacks"), Inventory->GetItemAtSlot(9).StackCount, 3);
    TestTrue(TEXT("Feedstock can be dropped from the first page"), Inventory->DropItemQuantityAtSlot(0, 1));
    TestEqual(TEXT("Dropping reduces the visible stack by one"), Inventory->GetItemAtSlot(0).StackCount, 7);
    AJTSWorldPickupActor* Dropped = nullptr;
    for (TActorIterator<AJTSWorldPickupActor> It(Test.World); It; ++It)
        if (It->GetItemInstance().ItemId == EJTSItemId::Vermicake)
        {
            Dropped = *It;
            break;
        }
    if (TestNotNull(TEXT("Dropping creates a physical pickup"), Dropped))
    {
        const FVector Local = Test.Local(*Dropped);
        TestTrue(TEXT("A drop in an interior pocket stays on its local floor"), Local.Z >= 0. && Local.Z < 55.);
        TestEqual(TEXT("The dropped stack contains one cake"), Dropped->GetItemInstance().StackCount, 1);
    }
    Inventory->RestoreItems({}, 0);
    TestTrue(TEXT("Feedstock fits into the inventory"), Inventory->TryAddItemById(EJTSItemId::Vermicake, 2));
    Cell->Interact_Implementation(Player);
    TestEqual(TEXT("One interaction consumes exactly one cake"), Inventory->GetItemCount(EJTSItemId::Vermicake), 1);
    TestTrue(TEXT("Feeding supplies power immediately"), Cell->OutputLevel > 0 && Terminal->GetExternalSpeedMultiplier() > 0.f);
    Test.Advance(.8f);
    TestEqual(TEXT("Exhausted fuel returns power to zero"), Terminal->GetExternalSpeedMultiplier(), 0.f);
    Cell->Interact_Implementation(Player);
    TestTrue(TEXT("The next cake restores power"), Terminal->GetExternalSpeedMultiplier() > 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsThermalWorm, "JTS.Mars.ThermalWorm.Transition",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsThermalWorm::RunTest(const FString&)
{
    FSoilWorld Test;
    UClass* Class = LoadClass<AJTSPlanetSurfaceCreature>(nullptr,
        TEXT("/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_Earthworm.BP_Mars_Earthworm_C"));
    if (!TestNotNull(TEXT("Worm class"), Class)) return false;
    for (bool bYoung : { false, true })
    {
        const FVector Ground = Test.Point(bYoung ? 250 : -250, 0, 0);
        auto* Worm = Test.World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(Class, FTransform(Ground),
            nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        Worm->FinishSpawning(FTransform(Ground));
        auto* T = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
        if (!TestTrue(TEXT("Room worm configured"), T && T->ConfigureRoomWorm(
            AJTSInteriorZone::FindAt(Test.World, Ground), bYoung ? &Ground : nullptr))) return false;
        auto* Mesh = Worm->FindComponentByClass<USkeletalMeshComponent>();
        auto* Asset = Mesh->GetSkeletalMeshAsset();
        TestTrue(TEXT("Stage-specific mesh"), Asset && Asset == (bYoung ? T->YoungWormMesh.Get() : T->AdultWormMesh.Get()));
        auto* Anim = Cast<UJTSThermalWormAnimInstance>(Mesh->GetAnimInstance());
        if (!TestNotNull(TEXT("Transition animation instance"), Anim)) return false;
        Mesh->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        T->SetWormTamed(true);
        Test.Advance(1.3f);
        TestTrue(TEXT("Tamed on server"), T->bIsTamed && Anim->ClosedFraction == 1.f);
        const auto Head = [Mesh]() { return Mesh->GetSocketTransform(TEXT("Head_Root_Tuck"), RTS_Component).GetLocation(); };
        TestTrue(TEXT("Closed head tucked ten centimetres"), FMath::IsNearlyEqual(Head().X, 14.5, .5));
        auto* Seams = Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(Mesh->GetMaterialIndex(TEXT("M_Worm_ThermalSeams"))));
        if (!TestNotNull(TEXT("Heat material instance"), Seams)) return false;
        TestTrue(TEXT("Cooled seams"), Seams->K2_GetScalarParameterValue(TEXT("HeatAlpha")) < .01f);
        auto* Freight = Test.World->SpawnActor<AJTSMineStation>();
        Freight->Action = EJTSMineAction::Worm;
        Freight->SetActorLocation(Ground);
        Freight->SetWormBody(Asset, T->WormTransition);
        auto* Body = Freight->WormBody.Get();
        if (!TestTrue(TEXT("Follower keeps age-specific mesh"), Body && Body->GetSkeletalMeshAsset() == Asset)) return false;
        Body->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
        Test.Advance(.2f);
        const auto Spine = [Body]() {
            return Body->GetSocketTransform(TEXT("Spine_01"), RTS_Component).GetLocation()
                - Body->GetSocketTransform(TEXT("Spine_11"), RTS_Component).GetLocation();
        };
        const auto Rest = Spine();
        for (int I = 0; I < 16; ++I)
        {
            Freight->AddActorWorldOffset(FVector(9, 0, 0));
            Test.Advance(StepSeconds);
        }
        TestTrue(TEXT("Moving follower flexes spine"), FVector::Dist(Rest, Spine()) > 1.);
        Freight->Destroy();
        T->SetWormTamed(false);
        Test.Advance(.45f);
        TestTrue(TEXT("Head cleared collar"), FMath::IsNearlyEqual(Head().X, 24.5, .5));
        Test.Advance(.85f);
        TestTrue(TEXT("Hot open pose restored"), !T->bIsTamed && Anim->ClosedFraction == 0.f
            && Seams->K2_GetScalarParameterValue(TEXT("HeatAlpha")) > .99f);
        TestTrue(TEXT("No transformation mesh swap"), Mesh->GetSkeletalMeshAsset() == Asset);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsHandScanner, "JTS.Mars.HandScanner.Authority",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsHandScanner::RunTest(const FString&)
{
    FSoilWorld Test;
    auto* State = Test.World->GetGameState<AJTSGameState>();
    State->SetGameplayPhase(EJTSGameplayPhase::EarthCollection);
    auto* Player = Test.SpawnPlayer(FVector(0, 0, 97));
    auto* Controller = Test.Spawn<AJTSPlayerController>();
    Controller->Possess(Player);
    Controller->SetPlayer(NewObject<ULocalPlayer>(GEngine));
    auto* ScanView = Test.Spawn<ACameraActor>();
    Controller->SetViewTarget(ScanView);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    auto* Scanner = Player->FindComponentByClass<UJTSHandScannerComponent>();
    auto* Inventory = Player->GetInventoryComponent();
    const auto SpawnSample = [&](const FVector& Location, FName SpecimenId = NAME_None)
    {
        auto* Sample = Test.Spawn<AJTSWorldPickupActor>(Location);
        auto Item = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake);
        Item.SpecimenId = SpecimenId;
        Sample->InitializeItemInstance(Item);
        auto* Mesh = Sample->FindComponentByClass<UStaticMeshComponent>();
        Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));
        Mesh->SetRelativeTransform(FTransform(FQuat::Identity, FVector::ZeroVector, FVector(.3)));
        Mesh->UpdateBounds();
        return Sample;
    };
    auto* Sample = SpawnSample(FVector(235, -38, 105));
    auto* Partial = SpawnSample(FVector(235, 48, 105));
    auto* Second = SpawnSample(FVector(201, 6, 118), TEXT("SecondType"));
    auto* Far = SpawnSample(FVector(455, -5, 105), TEXT("Distant"));
    const FVector Center = Test.Point(235, 2, 105);
    const FVector Away = Test.Point(1, 500, 105);
    const auto Aim = [&](const FVector& Point)
    {
        FMinimalViewInfo View;
        View.Location = Player->GetPawnViewLocation();
        View.Rotation = (Point - View.Location).Rotation();
        ScanView->SetActorLocationAndRotation(View.Location, View.Rotation);
        Controller->PlayerCameraManager->SetCameraCachePOV(View);
    };
    const auto HoldAim = [&](const FVector& Point, float Seconds)
    {
        for (int32 Index = 0; Index < FMath::RoundToInt(Seconds / StepSeconds); ++Index)
        {
            Aim(Point);
            Test.Step();
        }
    };
    const auto AddBlocker = [&](const FVector& Location, const FVector& Extent)
    {
        auto* Wall = Test.Spawn<AActor>();
        auto* Block = NewObject<UBoxComponent>(Wall);
        Wall->SetRootComponent(Block);
        Block->SetBoxExtent(Extent);
        Block->SetCollisionProfileName(TEXT("BlockAll"));
        Block->RegisterComponent();
        Wall->SetActorTransform(Test.At(Location));
        return Wall;
    };
    const auto CheckCoverage = [&](const AJTSWorldPickupActor* Pickup, float Expected, bool bIdentified)
    {
        const TArray<FJTSHandScanResult> Results = Scanner->GetLastScanResults();
        const auto* Result = Results.FindByPredicate([Pickup](const FJTSHandScanResult& Entry) { return Entry.Pickup == Pickup; });
        if (TestNotNull(TEXT("The sweep reports the candidate separately"), Result))
        {
            const FString Description = FString::Printf(TEXT("Coverage for sample at %s"), *Test.Local(*Pickup).ToString());
            TestEqual(Description, Result->Coverage, Expected);
            TestEqual(TEXT("Item identification follows its own coverage"), Result->bIdentified, bIdentified);
        }
    };

    const FJTSItemInstance Communicator = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
    TestEqual(TEXT("The ground prompt conceals the unscanned item"), Sample->GetItemDisplayName().ToString(), FString(TEXT("???")));
    TestFalse(TEXT("No active communicator prevents scanning"), Scanner->CanScan());
    Inventory->RestoreItems({Communicator}, 0);
    TestTrue(TEXT("The held communicator can enter scanner aim"), Scanner->CanUseScanner());
    TestFalse(TEXT("A lowered communicator cannot scan"), Scanner->CanScan());
    Scanner->RequestScan();
    TestFalse(TEXT("Requesting a scan with the communicator lowered leaves the scanner idle"), Scanner->IsScanning());
    auto* Ranged = Player->FindComponentByClass<UJTSRangedWeaponComponent>();
    Aim(Center);
    Ranged->StartAim();
    TestFalse(TEXT("Secondary weapon aim leaves the communicator lowered"), Ranged->IsAiming());
    Player->SetCommunicatorFocusHeld(true);
    TestTrue(TEXT("A raised communicator enables scanning"), Scanner->CanScan());

    HoldAim(Center, .3f);
    const FQuat RaisedFacing = Player->GetActorQuat();
    FTransform RaisedEmitter;
    float EmitterWidth;
    TestTrue(TEXT("The raised communicator has an emitter"), Player->GetCommunicatorEmitter(RaisedEmitter, EmitterWidth));
    HoldAim(Away, .3f);
    TestTrue(TEXT("Third-person orbit preserves the stationary player's facing"), Player->GetActorQuat().Equals(RaisedFacing));
    FTransform OrbitEmitter;
    TestTrue(TEXT("Third-person orbit keeps the raised communicator in front of the player"),
        Player->GetCommunicatorEmitter(OrbitEmitter, EmitterWidth) && OrbitEmitter.Equals(RaisedEmitter, .05));

    Controller->SetControlRotation(FRotator(-55.,0.,0.));
    Test.Step();
    FTransform Down, Up;
    Player->GetCommunicatorEmitter(Down, EmitterWidth);
    Controller->SetControlRotation(FRotator(55.,0.,0.));
    Test.Step();
    Player->GetCommunicatorEmitter(Up, EmitterWidth);
    TestTrue(TEXT("Third-person pitch steers the physical scan aperture relative to local gravity"),
        Up.GetUnitAxis(EAxis::X).Dot(Player->GetActorUpVector()) > .4
        && Down.GetUnitAxis(EAxis::X).Dot(Player->GetActorUpVector()) < -.4);
    Controller->SetControlRotation(FRotator::ZeroRotator);
    Test.Step();

    // The directed sweeps below use the first-person camera to aim the communicator.
    Player->PawnClientRestart();
    const auto* Input = Cast<UEnhancedInputComponent>(Player->InputComponent);
    if (!TestNotNull(TEXT("The test player has an Enhanced Input component"), Input)) return false;
    const auto* ToggleCamera = Input->GetActionEventBindings().FindByPredicate([](const auto& Binding)
    {
        const UInputAction* Action = Binding->GetAction();
        return Action && Action->GetFName() == TEXT("ToggleCameraAction") && Binding->GetTriggerEvent() == ETriggerEvent::Started;
    });
    if (!TestNotNull(TEXT("The camera toggle is bound"), ToggleCamera)) return false;
    (*ToggleCamera)->Execute(FInputActionInstance((*ToggleCamera)->GetAction()));
    if (!TestTrue(TEXT("The focused communicator can switch to first person"), Player->IsFirstPersonView())) return false;
    Controller->SetViewTarget(ScanView);
    HoldAim(Center, .3f);

    Scanner->RequestScan();
    TestTrue(TEXT("The server starts a timed sweep"), Scanner->IsScanning());
    HoldAim(Center, .20f);
    TestTrue(TEXT("Progress stays fractional before completion"), Scanner->GetProgress() > 0 && Scanner->GetProgress() < 1);
    HoldAim(Away, 1.3f);
    CheckCoverage(Sample, 0.f, false);
    TestFalse(TEXT("An incomplete pass does not identify the item"), State->GetDiscoveryComponent()->Knows(EJTSItemId::Vermicake));

    auto* Wall = AddBlocker(FVector(110, 0, 95), FVector(8, 100, 95));
    Aim(Center);
    Scanner->RequestScan();
    HoldAim(Center, 1.5f);
    CheckCoverage(Sample, 0.f, false);
    Wall->Destroy();

    auto* BoundaryBlock = AddBlocker(FVector(230, -38, 72), FVector(.5, 22, 24.5));
    auto* PartialBlock = AddBlocker(FVector(230, 48, 72), FVector(.5, 22, 30));
    Aim(Center);
    Scanner->RequestScan();
    HoldAim(Center, 1.5f);
    TestFalse(TEXT("The sweep completes in one pass"), Scanner->IsScanning());
    CheckCoverage(Sample, .8f, true);
    CheckCoverage(Partial, .6f, false);
    CheckCoverage(Second, 1.f, true);
    TestFalse(TEXT("Objects beyond reach never acquire laser coverage"), Scanner->GetLastScanResults().ContainsByPredicate(
        [Far](const FJTSHandScanResult& Result) { return Result.Pickup == Far; }));
    auto* Discovery = State->GetDiscoveryComponent();
    TestTrue(TEXT("Both successful identities reach the shared discovery catalogue"),
        Discovery->Knows(EJTSItemId::Vermicake) && Discovery->Knows(EJTSItemId::Vermicake, TEXT("SecondType")));
    TestFalse(TEXT("An out-of-range identity stays unknown"), Discovery->Knows(EJTSItemId::Vermicake, TEXT("Distant")));
    TestTrue(TEXT("The sample remains on the ground with its known label"),
        Sample->IsAvailableForAnalysis() && Sample->GetItemDisplayName().ToString() != TEXT("???"));
    TestEqual(TEXT("A partially occluded sample of the same type keeps its unknown label"),
        Partial->GetItemDisplayName().ToString(), FString(TEXT("???")));
    TestEqual(TEXT("Scanning does not grant items"), Inventory->GetItemCount(EJTSItemId::Vermicake), 0);
    BoundaryBlock->Destroy();
    PartialBlock->Destroy();
    Aim(Center);
    Scanner->RequestScan();
    HoldAim(Center, 1.5f);
    CheckCoverage(Partial, 1.f, true);
    TestTrue(TEXT("A later complete sweep identifies the individual sample"), Partial->GetItemDisplayName().ToString() != TEXT("???"));

    UClass* WormClass = LoadClass<AJTSPlanetSurfaceCreature>(nullptr,
        TEXT("/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_Earthworm.BP_Mars_Earthworm_C"));
    if (!TestNotNull(TEXT("BM worm Blueprint"), WormClass)) return false;
    auto* Catalog = LoadObject<UJTSAnalysisCatalog>(nullptr, TEXT("/Game/Space/Ships/Analysis/DA_AnalysisCatalog.DA_AnalysisCatalog"));
    if (!TestNotNull(TEXT("Expedition analysis catalogue"), Catalog)) return false;
    Discovery->SetCatalog(Catalog);
    FTransform HatchlingPose = Test.At(FVector(190, -100, 25));
    HatchlingPose.SetScale3D(FVector(.42));
    auto* Worm = Test.World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(WormClass, HatchlingPose,
        nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if (!TestNotNull(TEXT("BM hatchling spawns"), Worm)) return false;
    Worm->FinishSpawning(HatchlingPose);
    const FVector EggExit = Test.Point(190, -100, 0);
    auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
    if (!TestTrue(TEXT("The hatchling emerges into the room"), Tactics && Tactics->ConfigureRoomWorm(
        AJTSInteriorZone::FindAt(Test.World, EggExit), &EggExit))) return false;
    FJTSItemInstance WormSample;
    const UPrimitiveComponent* WormVisual = nullptr;
    TestTrue(TEXT("The hatchling has a scannable live body"), Worm->GetHandScanSample(WormSample, WormVisual));
    auto* Health = Worm->FindComponentByClass<UJTSHealthComponent>();
    Health->ApplyDamage(Health->GetMaxHealth() + 1.f, Controller, Player);
    Test.Advance(.9f);
    if (!TestTrue(TEXT("The scanner uses the hatchling's curled death visual"),
        Worm->GetHandScanSample(WormSample, WormVisual) && Cast<USkeletalMeshComponent>(WormVisual))) return false;
    const FName WormSpecies = Worm->GetSpecimenId();
    const FVector Corpse = WormVisual->Bounds.Origin;
    const FVector CorpseInRoom = RoomPose.InverseTransformPosition(Corpse);
    TestTrue(TEXT("The field sample stays on the original creature actor"),
        !Worm->IsAlive() && Worm->CanInteract_Implementation(Player) && !WormSpecies.IsNone());
    TestTrue(FString::Printf(TEXT("The hatchling sample center is above the test floor: %s"), *CorpseInRoom.ToString()), CorpseInRoom.Z > 0);
    auto* CorpseWall = AddBlocker(FVector(106, -53, 65), FVector(10, 55, 65));
    Aim(Corpse);
    Scanner->RequestScan();
    HoldAim(Corpse, 1.5f);
    TestFalse(TEXT("A worm hidden by a wall is not identified"), Discovery->Knows(EJTSItemId::MoonAntCorpse, WormSpecies));
    CorpseWall->Destroy();
    Aim(Corpse);
    Scanner->RequestScan();
    HoldAim(Corpse, 1.5f);
    const TArray<FJTSHandScanResult> ScanResults = Scanner->GetLastScanResults();
    const auto* WormResult = ScanResults.FindByPredicate([Worm](const FJTSHandScanResult& Result) { return Result.Creature == Worm; });
    TestTrue(FString::Printf(TEXT("The handheld scanner identifies the floor-level worm sample in place (center %s; coverage %.2f)"),
        *CorpseInRoom.ToString(), WormResult ? WormResult->Coverage : -1.f),
        Discovery->Knows(EJTSItemId::MoonAntCorpse, WormSpecies));
    TestTrue(TEXT("The result references the creature and preserves the carry action"),
        WormResult && WormResult->bIdentified && Worm->CanInteract_Implementation(Player));
    Scanner->RequestScan();
    TestTrue(TEXT("The raised communicator can start another scan"), Scanner->IsScanning());
    Player->SetCommunicatorFocusHeld(false);
    TestFalse(TEXT("Releasing aim lowers the communicator and removes scan availability"), Scanner->CanScan());
    Test.Step();
    TestFalse(TEXT("Releasing aim ends the active sweep on the server"), Scanner->IsScanning());
    return true;
}

#endif
