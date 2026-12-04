#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/WorldSettings.h"
#include "Components/StaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/Level.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/Planets/Mars/JTSDustDevil.h"
#include "space/Planets/Mars/JTSDustDevilSpawner.h"
#include "space/World/Facility/JTSInteriorTransit.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
struct FSurfaceTestWorld
{
    uint64 OriginalFrame=GFrameCounter;
    UWorld* World;
    AJTSGameState* State;
    FSurfaceTestWorld()
    {
        auto Values=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
            .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
        World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Values);
        GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
        World->SetGameInstance(NewObject<UGameInstance>(GEngine));
        World->InitializeActorsForPlay(FURL());
        State=World->SpawnActor<AJTSGameState>();
        World->SetGameState(State);
    }
    void Start() { World->BeginPlay(); World->GetWorldSettings()->NotifyBeginPlay(); }
    void Advance(float Seconds)
    {
        for (int I=0;I<FMath::RoundToInt(Seconds*50);++I) { ++GFrameCounter; World->Tick(LEVELTICK_All,.02f); }
    }
    ~FSurfaceTestWorld()
    {
        World->EndPlay(EEndPlayReason::Quit);
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
        GFrameCounter=OriginalFrame;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSReaderAndTransitTest,"JTS.Mars.Surface.ReaderAndTransit",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FJTSReaderAndTransitTest::RunTest(const FString&)
{
    FSurfaceTestWorld Fixture;
    auto* W=Fixture.World;
    auto* Door=W->SpawnActor<AJTSAutomaticAccessDoor>();
    Door->bSingleSidedReader=Door->bRequireManualActivation=true;
    Door->RequiredCredentialIds={TEXT("A"),TEXT("A"),TEXT("B"),TEXT("C"),TEXT("D")};
    Door->RequiredCredentialCount=3;
    Door->UnlockedFlag=TEXT("TestLatch");
    Door->SwipeSeconds=.2f;
    auto* Player=W->SpawnActor<AJTSCharacter>(FVector(-160,0,120),FRotator::ZeroRotator);
    Player->GetCharacterMovement()->SetComponentTickEnabled(false);
    Fixture.Start();
    TestFalse(TEXT("Back of the tilted reader plane cannot start a scan"),Door->CanInteract_Implementation(Player));
    auto* Inventory=Player->FindComponentByClass<UJTSInventoryComponent>();
    Inventory->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)},0);
    Inventory->RecordActiveCredentials({TEXT("A"),TEXT("D")});
    Player->SetActorLocation(FVector(160,0,120));
    Door->Interact_Implementation(Player);
    TestTrue(TEXT("Front side reads the held communicator"),Door->ReaderState==EJTSAccessReaderState::Reading);
    Fixture.Advance(.3f);
    TestTrue(TEXT("Duplicate ID cannot stand in for a third badge"),Door->ReaderState==EJTSAccessReaderState::Denied);
    Fixture.Advance(1.6f);
    Inventory->RecordActiveCredentials({TEXT("C")});
    Door->Interact_Implementation(Player);
    Fixture.Advance(.3f);
    TestTrue(TEXT("Three distinct matches finish the read"),Door->ReaderState==EJTSAccessReaderState::Idle);
    auto* Transit=W->SpawnActor<AJTSInteriorTransit>();
    Transit->Destination=Door;
    Transit->InsideUnlockFlag=TEXT("TestInsideOpened");
    TestFalse(TEXT("Exterior endpoint has no interaction before inside opening"),Transit->CanInteract_Implementation(Player));
    Transit->bInsideEndpoint=true;
    TestTrue(TEXT("Interior endpoint can start the first transit"),Transit->CanExecuteInteraction_Implementation(Player));
    Transit->bInsideEndpoint=false;
    Fixture.State->FacilityFlagIds.Add(Transit->InsideUnlockFlag);
    TestTrue(TEXT("A restored expedition flag opens the exterior"),Transit->CanExecuteInteraction_Implementation(Player));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSDustTravelTest,"JTS.Mars.Surface.DustLifecycle",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FJTSDustTravelTest::RunTest(const FString&)
{
    FSurfaceTestWorld Fixture;
    auto* W=Fixture.World;
    auto* Planet=W->SpawnActor<AJTSPlanetAnchor>();
    auto* Surface=W->SpawnActor<AStaticMeshActor>();
    Surface->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
    Surface->SetActorScale3D(FVector(800));
    Surface->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
    FindFProperty<FObjectProperty>(Planet->GetClass(),TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Planet,Surface);
    FindFProperty<FFloatProperty>(Planet->GetClass(),TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Planet,40000.f);
    auto* Source=W->SpawnActor<AJTSDustDevilSpawner>();
    Source->StormClass=AJTSDustDevil::StaticClass();
    Fixture.Start();
    Source->Activate(Planet);
    Fixture.Advance(1.2f);
    TestFalse(TEXT("No storm with nobody on the surface"),bool(TActorIterator<AJTSDustDevil>(W)));
    FVector Ground;
    if (!TestTrue(TEXT("Use the real mesh on the equator"),Source->SafeGround(FVector(40000,0,0),0,Ground))) return false;
    const auto Pose=FRotationMatrix::MakeFromZX(FVector::ForwardVector,FVector::RightVector).Rotator();
    auto* Player=W->SpawnActor<AJTSCharacter>(Ground+FVector(110,0,0),Pose);
    W->SpawnActor<APlayerController>()->Possess(Player);
    Player->SetGameplayPlanet(Planet);
    Player->GetCharacterMovement()->SetComponentTickEnabled(false);
    FJTSDustExclusion Zone;
    Zone.Center=Player;
    Zone.Radius=1000;
    Source->Exclusions.Add(Zone);
    FVector Ignored;
    TestFalse(TEXT("Exclusion rejects projected ground at its center"),Source->SafeGround(Ground,100,Ignored));
    TestTrue(TEXT("Outdoor possessed pawn satisfies the weather surface filter"),Source->IsSurfacePlayer(Player));
    Fixture.Advance(2);
    if (!Source->IsSurfacePlayer(Player))
        AddError(FString::Printf(TEXT("Surface eligibility lost: controller=%s player=%d planet=%s position=%s initialGround=%s"),
            *GetNameSafe(Player->GetController()),Player->IsPlayerControlled(),*GetNameSafe(Player->GetGameplayPlanet()),
            *Player->GetActorLocation().ToString(),*Ground.ToString()));
    TActorIterator<AJTSDustDevil> It(W);
    if (!TestTrue(TEXT("A surface player admits a storm"),bool(It))) return false;
    auto* Storm=*It;
    const FVector Spawn=Storm->GetActorLocation();
    const double Distance=FVector::Dist(Spawn,Player->GetActorLocation());
    TestTrue(TEXT("Spawn respects nearest-player annulus"),Distance>=6000 && Distance<=15000);
    Source->Exclusions.Reset();
    Player->SetActorLocation(Spawn+Storm->GetActorUpVector()*105);
    auto* Inventory=Player->FindComponentByClass<UJTSInventoryComponent>();
    const auto Device=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
    Inventory->RestoreItems({Device},0);
    auto* Animal=W->SpawnActor<AJTSPlanetSurfaceCreature>(Spawn+Storm->GetActorRightVector()*110,Pose);
    Animal->InitializeForSettlement_Implementation(Planet,Spawn,Animal->GetActorLocation());
    Source->SusceptibleSpecies.Add(AJTSPlanetSurfaceCreature::StaticClass());
    const float Health=Player->GetHealthComponent()->GetHealth();
    Fixture.Advance(.3f);
    TestFalse(TEXT("Warning cannot lift its target"),Player->IsWindCarried());
    Fixture.Advance(1.5f);
    TestTrue(TEXT("Storm carries the target after the warning"),Player->IsWindCarried());
    TestEqual(TEXT("Configured small animal shares the orbit"),Animal->GetAttachParentActor(),static_cast<AActor*>(Storm));
    TestTrue(TEXT("Wind travels along the actual equatorial mesh"),FVector::Dist(Spawn,Storm->GetActorLocation())>80);
    Fixture.Advance(4.f);
    TestFalse(TEXT("Target released and normal movement restored"),Player->IsWindCarried());
    TestFalse(TEXT("A second storm cannot immediately recapture the target"),Player->CanBeCarriedByWind());
    TestEqual(TEXT("Ride and release preserve health"),Player->GetHealthComponent()->GetHealth(),Health);
    TestNull(TEXT("Released animal resumes independent movement"),Animal->GetAttachParentActor());
    TestEqual(TEXT("Held item retains physical identity"),Inventory->GetActiveItem().InstanceId,Device.InstanceId);
    TestEqual(TEXT("Communicator remains in inventory"),Inventory->GetItemCount(EJTSItemId::PortableCommunicator),1);
    Fixture.Advance(4.1f);
    TestTrue(TEXT("Recapture immunity expires"),Player->CanBeCarriedByWind());
    Source->Deactivate();
    TestFalse(TEXT("Surface shutdown removes its weather"),IsValid(Storm));
    return true;
}
#if WITH_EDITOR
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsGardenMapTest,"JTS.Mars.Surface.GardenAndWeatherMap",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FJTSMarsGardenMapTest::RunTest(const FString&)
{
    UWorld* Map=LoadObject<UWorld>(nullptr,TEXT("/Game/Space/Maps/L_SpaceWorld.L_SpaceWorld"));
    if (!TestNotNull(TEXT("Authored SpaceWorld loads"),Map)) return false;
    TMap<FString,AActor*> Actors;
    for (AActor* Actor:Map->PersistentLevel->Actors)
        if (IsValid(Actor)) Actors.Add(Actor->GetActorLabel(),Actor);
    auto* Source=Cast<AJTSDustDevilSpawner>(Actors.FindRef(TEXT("MC_Surface_DustDevilSpawner")));
    auto* Dome=Actors.FindRef(TEXT("MC_R_Lift_Housing"));
    auto* Power=Cast<AJTSFacilityController>(Actors.FindRef(TEXT("MC_Power")));
    auto* Lining=Cast<AStaticMeshActor>(Actors.FindRef(TEXT("MC_Garden_LanternLining")));
    if (!TestNotNull(TEXT("Station has a level-owned spawner"),Source) || !TestNotNull(TEXT("Existing dome frame"),Dome)
        || !TestNotNull(TEXT("Original power controller"),Power) || !TestNotNull(TEXT("Powered glazing"),Lining)) return false;
    TestTrue(TEXT("Glazing initially dark and on existing power circuit"),Lining->IsHidden() && Power->PoweredActors.Contains(Lining));
    TestTrue(TEXT("Lining has no collision"),Lining->GetStaticMeshComponent()->GetCollisionEnabled()==ECollisionEnabled::NoCollision);
    TestTrue(TEXT("Generator bound to Mars"),Source->ActorHasTag(TEXT("Mars")) && Source->StormClass);
    if (!Source->StormClass) return false;
    auto* Weather=Source->StormClass->GetDefaultObject<AJTSDustDevil>();
    TestTrue(TEXT("Warning ring, column and spatial wind are configured"),Weather->Column->GetStaticMesh() &&
        Weather->GroundDust->GetStaticMesh() && Weather->Wind->GetSound() && Weather->Wind->bOverrideAttenuation);
    TestEqual(TEXT("Wind falloff ends at 30 metres"),Weather->Wind->AttenuationOverrides.AttenuationShapeExtents.X+
        Weather->Wind->AttenuationOverrides.FalloffDistance,3000.);
    for (const TCHAR* Center:{TEXT("MC_R_Dome_Ribs"),TEXT("MC_Station_Landing"),TEXT("MC_S22_SurfaceCollapsePit"),
         TEXT("MC_Noctis_Entrance"),TEXT("Mars_Site_Shaft_1"),TEXT("Mars_Site_Shaft_2")})
    {
        AActor* Expected=Actors.FindRef(Center);
        TestTrue(Center,Expected && Source->Exclusions.ContainsByPredicate([Expected](const FJTSDustExclusion& Zone)
            {return Zone.Center==Expected && Zone.Radius>0;}));
    }
    int32 Inner=0,Outer=0,Trees=0;
    for (const TCHAR* Label : {TEXT("MC_Noctis_Landing"), TEXT("MC_Noctis_ExitShaft_Surface")})
    {
        AActor* Center = Actors.FindRef(Label);
        TestTrue(Label, Center && Source->Exclusions.ContainsByPredicate([Center](const FJTSDustExclusion& Zone)
            { return Zone.Center == Center && Zone.Radius >= 1200.f; }));
    }
    const auto Frame=Dome->GetActorTransform();
    for (const auto& Pair:Actors)
    {
        if (Pair.Key.StartsWith(TEXT("MC_Garden_FruitTree_"))) ++Trees;
        if (!Pair.Key.StartsWith(TEXT("MC_R_Dome_Grow_")) && !Pair.Key.StartsWith(TEXT("MC_Garden_FrozenBed_"))) continue;
        auto* Bed=Cast<AStaticMeshActor>(Pair.Value);
        if (!Bed || !Bed->GetStaticMeshComponent()->GetStaticMesh()) { AddError(Pair.Key); continue; }
        const auto* Mesh=Bed->GetStaticMeshComponent();
        const FBox Box=Mesh->GetStaticMesh()->GetBoundingBox();
        const FVector Center=Frame.InverseTransformPosition(Mesh->GetComponentTransform().TransformPosition(Box.GetCenter()));
        const bool IsInner=Center.Size2D()<1100;
        if (IsInner) ++Inner; else ++Outer;
        for (double X:{Box.Min.X,Box.Max.X}) for (double Y:{Box.Min.Y,Box.Max.Y})
        {
            const FVector Q=Frame.InverseTransformPosition(Mesh->GetComponentTransform().TransformPosition(FVector(X,Y,Box.Min.Z)));
            TestTrue(Pair.Key,Q.X*FMath::Sign(Center.X)>=199.9 && Q.Size2D()<=(IsInner?1000.1:1600.1));
            // Projection on the bed's radial axis bounds its entire inside edge, including edge midpoints.
            TestTrue(TEXT("Clear inner edge"),(Q.X*Center.X+Q.Y*Center.Y)/Center.Size2D()>=(IsInner?699.9:1199.9));
        }
    }
    TestTrue(TEXT("Both planted rings and frozen fruit trees exist"),Inner>=8 && Outer>=8 && Trees>=4);
    AddInfo(FString::Printf(TEXT("Persisted garden: %d inner beds, %d outer beds, %d trees, %d exclusions"),
        Inner,Outer,Trees,Source->Exclusions.Num()));
    return true;
}
#endif
#endif
