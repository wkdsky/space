#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "space/UI/SJTSNavigationMap.h"
#include "space/Player/JTSPlayerState.h"
#include "space/World/JTSSpaceDebugTravelManager.h"
#include "Components/CheckBox.h"
#include "Misc/ScopeExit.h"
#include "Slate/WidgetRenderer.h"
#include "ImageUtils.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Serialization/BufferArchive.h"
#include "Algo/Reverse.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalPlayer.h"
#include "Components/CanvasPanelSlot.h"
#include "space/UI/JTSPrototypeHUDWidget.h"
#include "space/UI/JTSExpeditionOverlay.h"
#include "space/UI/JTSSpaceDebugWidget.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Player/JTSPlayerController.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "Engine/Engine.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Components/StaticMeshComponent.h"
#include "Math/RotationMatrix.h"
#include "UObject/UnrealType.h"
#include "space/Components/JTSCompressedSpaceComponent.h"
#include "space/Components/JTSNavigationStageComponent.h"
#include "space/Components/JTSPlanetGravityComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Ships/JTSCruiseAssist.h"
#include "InputCoreTypes.h"
#include "space/UI/JTSNavigationMapModel.h"
#include "space/UI/JTSCruiseNavigationWidget.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"
#include "space/Core/JTSGameState.h"
#include "space/UI/JTSCelestialNavigationLibrary.h"
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	struct FNavigationWorld
	{
		UWorld* World;
		AJTSSpaceWorldManager* Manager;
		AJTSPlanetAnchor* Primary;
		AJTSSpacecraftActor* Ship;
		explicit FNavigationWorld(FName PrimaryId = TEXT("Main"))
		{
			const auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
				.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			Manager = World->SpawnActor<AJTSSpaceWorldManager>();
			Primary = AddPlanet(PrimaryId, FVector::ZeroVector, 10000);
			Ship = World->SpawnActor<AJTSSpacecraftActor>();
			Manager->SetCurrentPlanet(Primary);
			Manager->SetSurfaceGameplayReady(true);
		}
		~FNavigationWorld() { World->DestroyWorld(false); GEngine->DestroyWorldContext(World); }
		AJTSPlanetAnchor* AddPlanet(FName Id, FVector Center, float Radius)
		{
			auto* Planet = World->SpawnActor<AJTSPlanetAnchor>(Center, FRotator::ZeroRotator);
			FindFProperty<FNameProperty>(Planet->GetClass(), TEXT("PlanetId"))->SetPropertyValue_InContainer(Planet, Id);
			FindFProperty<FFloatProperty>(Planet->GetClass(), TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Planet, Radius);
			auto* Ground = World->SpawnActor<AStaticMeshActor>(Center, FRotator::ZeroRotator);
			Ground->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
			Ground->SetActorScale3D(FVector(Radius / 50));
			Ground->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
			FindFProperty<FObjectProperty>(Planet->GetClass(), TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Planet, Ground);
			Manager->RegisterPlanet(Planet);
			return Planet;
		}
		void AddBody(AActor* Actor, FVector Navigation, double Radius, FName Group)
		{
			FJTSCompressedCelestialBody Body;
			Body.Actor = Actor; Body.NavigationPositionKilometers = Navigation;
			Body.RadiusKilometers = Radius; Body.PresentationGroup = Group;
			Manager->CompressedSpace->Bodies.Add(Body);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationStellarTest, "JTS.NavigationMap.StellarProjection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationStellarTest::RunTest(const FString&)
{
	FNavigationWorld W;
	auto* Space = W.Manager->CompressedSpace.Get();
	auto* Core = W.World->SpawnActor<AStaticMeshActor>();
	Core->SetActorEnableCollision(false);
	Space->Star.Core = Core;
	W.AddBody(Core, FVector::ZeroVector, 1000, TEXT("Star"));
	auto& Entry = Space->Bodies.Last();
	Entry.IndependentDisplayName = FText::FromString(TEXT("Star"));
	Entry.bOverrideCenter = true;
	Entry.CoreRadiusCm = 600000;
	Entry.NavigationSurfaceGravity = 0;
	Space->CaptureAuthoredBodies();
	TestTrue(TEXT("Zero centre and explicit core survive missing visual layers"),
		Space->AuthoredCenter(Core).IsZero() && Space->AuthoredRadius(Core) == 600000);
	W.Ship->SetActorLocation(FVector(610000, 0, 0));
	const auto Frame = FJTSNavigationMapModel().Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Independent near flight has no surface or landing reference"),
		Frame.Stage == EJTSNavigationMapStage::System && Frame.SystemId == TEXT("Star")
		&& !Space->ContainingPlanet(W.Ship->GetActorLocation()));
	TestTrue(TEXT("Solar space contains the star as its sole local contact"),
		Frame.ShipPosition.IsNearlyZero() && Frame.Systems.Num() == 1 && Frame.RouteIndex == 0
		&& Frame.Systems[0].Target.Get() == Core && Frame.SystemName == TEXT("Star"));
	W.Ship->SetActorLocation(FVector(1.e8, 0, 0));
	const auto Wide = FJTSNavigationMapModel().Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Interstellar chart includes the solar system without a progression grant"),
		Wide.Stage == EJTSNavigationMapStage::Interstellar && Wide.Systems.Num() == 1
		&& Wide.Systems[0].Symbol == EJTSChartSymbol::Stellar && Wide.Systems[0].Target.Get() == Core);
	double Previous = UE_DOUBLE_BIG_NUMBER;
	for (int32 I = 0; I < 4096; ++I)
	{
		const FVector P(1200000. + 1000.*I, 0, 0);
		const double Diameter = Space->ApparentDiameterRadians(P, Core);
		if (Diameter <= 0 || !FMath::IsFinite(Diameter) || Diameter > Previous + 1.e-10)
			return false;
		Previous = Diameter;
	}
	Space->ApplyPresentation(FVector(5000000, 0, 0));
	TestTrue(TEXT("General presentation never rescales the core"), Core->GetActorScale3D().Equals(FVector::OneVector)
		&& Space->VisualScale(FVector(1200000,0,0), Core) == 1.);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationCoordinatesTest, "JTS.NavigationMap.SphericalCoordinates",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationCoordinatesTest::RunTest(const FString&)
{
	const FVector Center(100000, -2000, 3000);
	const FQuat Rotation(FVector(1, 1, 1).GetSafeNormal(), 1.3);
	for (const FVector Direction : {FVector(1, 0, 0), FVector(0, 1, 0), FVector(0, 0, 1), FVector(0, 0, -1), FVector(-1, -0.001, 0)})
	{
		const auto A = FJTSNavigationMapModel::SurfaceCoordinates(Direction * 10000, FVector::ZeroVector, FQuat::Identity);
		const auto B = FJTSNavigationMapModel::SurfaceCoordinates(Center + Rotation.RotateVector(Direction * 10000), Center, Rotation);
		TestTrue(TEXT("Planet rotation and translation preserve surface coordinates"), A.Equals(B, 0.001));
		TestTrue(TEXT("Finite latitude including both poles"), FMath::IsFinite(B.X) && FMath::Abs(B.X) <= 90.0);
	}
	FJTSNavigationTerrainPatch Patch; Patch.Radius = 10000; Patch.HalfWidth = 1000;
	for (const FVector Up : {FVector::UpVector,FVector(1,2,3).GetSafeNormal(),-FVector::UpVector})
	for (const float Heading : {0.f,90.f,180.f,270.f})
	{
		Patch.Up=Up; Patch.Origin=Center+Up*10000;
		const FVector Base=FVector::VectorPlaneProject(FVector::ForwardVector,Up).GetSafeNormal();
		Patch.AlignToView(Base.RotateAngleAxis(Heading,Up));
		const FVector Right=FVector::CrossProduct(Up,Patch.Forward).GetSafeNormal();
		TestTrue(TEXT("Movement right projects right on every spherical orientation"),Patch.Project(Patch.Origin+Right*100,Center).X>0);
		TestTrue(TEXT("Movement forward projects up"),Patch.Project(Patch.Origin+Patch.Forward*100,Center).Y<0);
		const FQuat CaptureRotation=FRotationMatrix::MakeFromXZ(-Up,Patch.Forward).ToQuat();
		const FVector Contact=Patch.Origin+Right*150+Patch.Forward*250;
		const FVector CameraPoint=CaptureRotation.UnrotateVector(Contact-Patch.Origin);
		TestTrue(TEXT("Terrain texture and markers share one unmirrored camera projection"),
			Patch.Project(Contact,Center).Equals(FVector2D(CameraPoint.Y,-CameraPoint.Z)/Patch.HalfWidth,.001));
	}
	Patch.Up=FVector::UpVector;Patch.Origin=FVector::ZeroVector;
	TestTrue(TEXT("Occluded far-side ship remains off-map"), Patch.Project(FVector(0, 0, -10000), FVector::ZeroVector).Size() > 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationAnimationTest, "JTS.NavigationMap.ReversibleAnimation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationAnimationTest::RunTest(const FString&)
{
	double Zoom30 = 0, Zoom120 = 0;
	for (int32 I = 0; I < 30; ++I) Zoom30 = FJTSNavigationMapModel::AdvanceZoom(Zoom30, 2, 1.0 / 30, 1.4);
	for (int32 I = 0; I < 120; ++I) Zoom120 = FJTSNavigationMapModel::AdvanceZoom(Zoom120, 2, 1.0 / 120, 1.4);
	TestTrue(TEXT("Zoom is independent of frame rate"), FMath::IsNearlyEqual(Zoom30, Zoom120, 1.e-6));
	const double Reversed = FJTSNavigationMapModel::AdvanceZoom(Zoom30, 0, 0.1, 1.4);
	TestTrue(TEXT("Reversal continues from the current geometry"), Reversed < Zoom30 && Reversed > 0);
	TestEqual(TEXT("Large delta clamps at the target"), FJTSNavigationMapModel::AdvanceZoom(0, 1, 20, 1.4), 1.0);
	TestEqual(TEXT("Negative delta never advances the animation"), FJTSNavigationMapModel::AdvanceZoom(0.5, 2, -1, 1.4), 0.5);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationGroupingTest, "JTS.NavigationMap.SystemGroupingAndStages",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationGroupingTest::RunTest(const FString&)
{
	FNavigationWorld W(TEXT("EarthFragments"));
	auto* State = W.World->SpawnActor<AJTSGameState>();
	W.World->SetGameState(State);
	State->LoadedCoordinateIds = {TEXT("EarthFragments"), TEXT("Moon"), TEXT("Titan"), TEXT("Mars")};
	auto* MoonA = W.AddPlanet(TEXT("Moon"), FVector(200000, 0, 0), 4000);
	auto* MoonB = W.AddPlanet(TEXT("Titan"), FVector(320000, 0, 0), 2000);
	auto* Remote = W.AddPlanet(TEXT("Mars"), FVector(3000000, 0, 0), 8000);
	W.AddBody(W.Primary, FVector::ZeroVector, 3000, TEXT("Local"));
	W.AddBody(MoonA, FVector(10000, 0, 0), 30, TEXT("Local"));
	W.AddBody(MoonB, FVector(20000, 0, 0), 10, TEXT("Local"));
	W.AddBody(Remote, FVector(1.e8, 0, 0), 2500, TEXT("Other"));
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	FJTSNavigationMapModel Model;
	W.Ship->SetActorLocation(FVector(0, 0, 12000));
	auto Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestEqual(TEXT("Near-flight shell keeps the altimeter stage"), Frame.Stage, EJTSNavigationMapStage::Surface);
	TestEqual(TEXT("All three members belong to the current system"), Frame.Bodies.Num(), 3);
	TestEqual(TEXT("Surface approach shows only local contacts"), Frame.Systems.Num(), 3);
	W.Ship->SetActorLocation(FVector(0, 0, 30000));
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestEqual(TEXT("Free flight outside the near shell remains in the local system"), Frame.Stage, EJTSNavigationMapStage::System);
	TestTrue(TEXT("Local system keeps the ship at its origin"), Frame.ShipPosition.IsNearlyZero());
	FindFProperty<FBoolProperty>(MoonA->GetClass(), TEXT("bShowOnStarChart"))->SetPropertyValue_InContainer(MoonA, false);
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Orbit references require charted satellites"),
		Frame.Bodies.ContainsByPredicate([](const auto& B) { return B.bOrbit && B.bCharted && !B.bPrimary; })
		&& !Frame.Bodies.ContainsByPredicate([](const auto& B) { return B.bOrbit && (!B.bCharted || B.bPrimary); }));
	TestTrue(TEXT("Local detection is independent of remote chart switches and excludes the remote planet"),
		Frame.Systems.Num() == 3 && Frame.Systems.ContainsByPredicate([&](const auto& C){ return C.Target.Get() == MoonA; })
		&& !Frame.Systems.ContainsByPredicate([&](const auto& C){ return C.Target.Get() == Remote; }));
	W.Ship->SetActorLocation(FVector(0, 0, 10000000));
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestEqual(TEXT("Leaving the whole system enters interstellar navigation"), Frame.Stage, EJTSNavigationMapStage::Interstellar);
	TestEqual(TEXT("Interstellar catalog collapses satellites into their primary"), Frame.Systems.Num(), 2);
	// Reorder authored membership: primary identity and catalog must not depend on insertion order.
	Algo::Reverse(W.Manager->CompressedSpace->Bodies);
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	const auto Reordered = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Primary identity survives reordered level data"), Reordered.Systems.Num() == 2
		&& Reordered.Systems.ContainsByPredicate([&](const auto& C){ return C.Target.Get() == W.Primary; }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationNameTest, "JTS.NavigationMap.DiscoveredSystemName",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationNameTest::RunTest(const FString&)
{
	FNavigationWorld W(TEXT("Saturn"));
	auto* State = W.World->SpawnActor<AJTSGameState>();
	W.World->SetGameState(State);
	W.Primary->NavigationRequiredImportantItem = TEXT("TestPrimary");
	auto* Titan = W.AddPlanet(TEXT("Titan"), FVector(200000, 0, 0), 4000);
	auto* Second = W.AddPlanet(TEXT("Second"), FVector(320000, 0, 0), 2000);
	Second->NavigationRequiredImportantItem = TEXT("TestSecond");
	// The authored fallback order deliberately differs from registration order.
	W.AddBody(Second, FVector(20000, 0, 0), 10, TEXT("SaturnSystem"));
	W.AddBody(Titan, FVector(10000, 0, 0), 30, TEXT("SaturnSystem"));
	W.AddBody(W.Primary, FVector::ZeroVector, 3000, TEXT("SaturnSystem"));
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	W.Ship->SetActorLocation(FVector(0, 0, 12000));
	FJTSNavigationMapModel Model;
	auto Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Local view surveys the primary and every satellite even before acquisition"),
		Frame.SystemTitle() == TEXT("Saturn星域") && Frame.Systems.Num() == 3 && State->LoadedCoordinateIds.IsEmpty()
		&& Frame.Bodies.ContainsByPredicate([](const auto& B) { return B.bPrimary && B.bCharted && B.Gravity > 0; }));
	W.Ship->SetActorLocation(FVector(0,0,1.e7));
	State->SetImportantItems({TEXT("TestSecond"), TEXT("TestPrimary")});
	State->LoadedCoordinateIds = {TEXT("Saturn"), TEXT("Second")};
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Neither local detection nor unsupported IDs grant a long-range destination"),
		Frame.Stage == EJTSNavigationMapStage::Interstellar && Frame.Systems.IsEmpty() && Frame.Bodies.IsEmpty());
	State->LoadedCoordinateIds.Add(TEXT("Titan"));
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Titan unlocks one Saturn destination with consistent name, aim and range"),
		Frame.Systems.Num() == 1 && Frame.Systems[0].Target.Get() == W.Primary && Frame.Systems[0].Name == TEXT("Saturn")
		&& Frame.Systems[0].Direction.Equals((W.Primary->GetPlanetCenter() - W.Ship->GetActorLocation()).GetSafeNormal(), .001)
		&& Frame.Systems[0].RangeCentimeters == W.Manager->GetCruiseRangeCentimeters(W.Ship, W.Primary));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSBackgroundCoordinateTest, "JTS.NavigationMap.BackgroundCoordinate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSBackgroundCoordinateTest::RunTest(const FString&)
{
	if (!TestEqual(TEXT("Live background metadata matches native layout"),
		FJTSCelestialBackgroundNavigation::StaticStruct()->GetStructureSize(), int32(sizeof(FJTSCelestialBackgroundNavigation)))
		|| !TestNotNull(TEXT("CoordinateId is reflected"), FindFProperty<FNameProperty>(
			FJTSCelestialBackgroundNavigation::StaticStruct(), TEXT("CoordinateId")))) return false;
	FNavigationWorld W(TEXT("Io"));
	FindFProperty<FBoolProperty>(W.Primary->GetClass(), TEXT("bShowOnStarChart"))->SetPropertyValue_InContainer(W.Primary, false);
	auto* Jupiter = W.World->SpawnActor<AStaticMeshActor>(FVector(200000, 0, 0), FRotator::ZeroRotator);
	Jupiter->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	FindFProperty<FArrayProperty>(W.Primary->GetClass(), TEXT("CelestialBackgroundActors"))
		->ContainerPtrToValuePtr<TArray<TObjectPtr<AActor>>>(W.Primary)->Add(Jupiter);
	auto& Entry = FindFProperty<FArrayProperty>(W.Primary->GetClass(), TEXT("BackgroundNavigation"))
		->ContainerPtrToValuePtr<TArray<FJTSCelestialBackgroundNavigation>>(W.Primary)->AddDefaulted_GetRef();
	Entry.Actor = Jupiter;
	Entry.CoordinateId = TEXT("Jupiter");
	Entry.DisplayName = FText::FromName(Entry.CoordinateId);
	Entry.bShowOnStarChart = Entry.bShowScreenMarker = true;
	W.AddBody(W.Primary, FVector::ZeroVector, 10, TEXT("JupiterSystem"));
	W.AddBody(Jupiter, FVector(20000, 0, 0), 7000, TEXT("JupiterSystem"));
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	auto CheckFlags = [&](bool Chart, bool Marker)
	{
		const auto Bodies = UJTSCelestialNavigationLibrary::GatherBodies(W.Manager, W.Ship);
		const auto* Body = Bodies.FindByPredicate([&](const auto& B) { return B.VisualActor == Jupiter; });
		return Body && !Body->Planet && Body->bShowOnStarChart == Chart && Body->bShowScreenMarker == Marker;
	};
	TestTrue(TEXT("No GameState hides the gated background"), CheckFlags(false, false));
	auto* State = W.World->SpawnActor<AJTSGameState>();
	W.World->SetGameState(State);
	FJTSNavigationMapModel Model;
	W.Ship->SetActorLocation(FVector(0,0,1.e7));
	const auto Locked = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Jupiter remains hidden before loading"), CheckFlags(false, false) && Locked.Systems.IsEmpty()
		&& Locked.SystemName.IsEmpty() && Locked.PlanetName.IsEmpty());
	State->LoadedCoordinateIds.Add(TEXT("Jupiter"));
	const auto Loaded = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Only charted Jupiter gets bands"), Loaded.Systems.Num() == 1
		&& Loaded.Systems[0].Symbol == EJTSChartSymbol::JupiterBands);
	TestTrue(TEXT("Loading Jupiter reveals both flags and one system"), CheckFlags(true, true)
		&& Loaded.Systems.Num() == 1 && Loaded.Systems[0].Name == TEXT("Jupiter") && Loaded.Systems[0].Target.Get() == Jupiter);
	Entry.bShowScreenMarker = false;
	TestTrue(TEXT("Loading does not override authored switches"), CheckFlags(true, false));
	State->LoadedCoordinateIds.Reset();
	Entry.CoordinateId = NAME_None;
	TestTrue(TEXT("No coordinate excludes even an opted-in background"), CheckFlags(false, false));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationLegacySystemsTest, "JTS.NavigationMap.EarthMoonAndMars",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationLegacySystemsTest::RunTest(const FString&)
{
	FNavigationWorld W(TEXT("EarthFragments"));
	auto* State = W.World->SpawnActor<AJTSGameState>();
	W.World->SetGameState(State);
	State->LoadedCoordinateIds = {TEXT("EarthFragments"), TEXT("Moon")};
	auto* Moon = W.AddPlanet(TEXT("Moon"), FVector(200000, 0, 0), 4000);
	auto* Mars = W.AddPlanet(TEXT("Mars"), FVector(3000000, 0, 0), 8000);
	W.AddBody(Moon, FVector(10000, 0, 0), 1700, TEXT("EarthMoon"));
	W.AddBody(W.Primary, FVector::ZeroVector, 6371, TEXT("EarthMoon"));
	W.AddBody(Mars, FVector(1.e8, 0, 0), 3390, TEXT("MarsSystem"));
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	FJTSNavigationMapModel Model;
	W.Ship->SetActorLocation(FVector(0,0,20000));
	auto Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Earth and Moon are separate local targets"), Frame.Systems.Num() == 2 && Frame.Bodies.Num() == 2);
	W.Ship->SetActorLocation(FVector(0,0,1.e7));
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Earth and Moon share a distant marker"), Frame.Systems.Num() == 1
		&& Frame.Systems[0].Name == TEXT("EarthFragments"));
	Mars->NavigationRequiredImportantItem = TEXT("MarsEcologyAccess");
	State->SetDebugNavigationCoordinate(TEXT("Mars"), true);
	State->SetDebugNavigationCoordinate(TEXT("EarthFragments"), false);
	State->SetDebugNavigationCoordinate(TEXT("Io"), true);
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Moon alone reveals the Earth system and debug Mars grants no key"),
		Frame.Systems.Num() == 2 && !State->HasNavigationCoordinate(TEXT("Io"))
		&& Frame.Systems.ContainsByPredicate([&](const auto& S) { return S.Target.Get() == W.Primary; })
		&& Frame.Systems.ContainsByPredicate([&](const auto& S) { return S.Target.Get() == Mars; })
		&& !State->HasImportantItem(TEXT("MarsEcologyAccess")) && State->LoadedCoordinateIds.Num() == 2);
	State->SetDebugNavigationCoordinate(NAME_None, false);
	TestTrue(TEXT("Normal chart follows actual progression again"), !State->HasDebugNavigationOverrides()
		&& State->HasNavigationCoordinate(TEXT("EarthFragments")) && !State->HasNavigationCoordinate(TEXT("Mars")));
	State->LoadedCoordinateIds.Add(TEXT("Mars"));
	Frame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Mars unlocks as a separate system"), Frame.Systems.Num() == 2
		&& Frame.Systems.ContainsByPredicate([](const auto& S) { return S.Id == TEXT("MarsSystem") && S.Name == TEXT("Mars"); }));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationCoordinateMenu, "JTS.NavigationMap.CoordinateMenu",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationCoordinateMenu::RunTest(const FString&)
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
	const FURL URL(nullptr, TEXT("/Temp/NavigationMenu?game=/Script/Engine.GameModeBase"), TRAVEL_Absolute);
	World->SetGameMode(URL);
	World->InitializeActorsForPlay(URL);
	auto* Shared = World->SpawnActor<AJTSGameState>();
	World->SetGameState(Shared);
	Shared->LoadedCoordinateIds = {TEXT("EarthFragments"), TEXT("Moon")};
	auto* Controller = World->SpawnActor<AJTSPlayerController>();
	Controller->SetPlayer(NewObject<ULocalPlayer>(GEngine));
	auto* State = World->SpawnActor<AJTSPlayerState>();
	FindFProperty<FObjectProperty>(Controller->GetClass(), TEXT("PlayerState"))->SetObjectPropertyValue_InContainer(Controller, State);
	World->SpawnActor<AJTSSpaceDebugTravelManager>();
	Controller->ServerSetDebugNavigationCoordinate(TEXT("Mars"), true);
	TestFalse(TEXT("Non-host denied"), Shared->HasDebugNavigationOverrides());
	State->SetExpeditionHost(true);
	Controller->ServerSetDebugNavigationCoordinate(TEXT("MarI"), true);
	TestFalse(TEXT("Invalid ID denied"), Shared->HasDebugNavigationOverrides());

	auto* Panel = CreateWidget<UJTSSpaceDebugWidget>(Controller);
	if (!TestNotNull(TEXT("Debug panel"), Panel)) return false;
	const auto SlateWidget = Panel->TakeWidget();
	const auto Find = [&](const TCHAR* Id)
	{
		return Cast<UButton>(Panel->GetWidgetFromName(*FString::Printf(TEXT("DebugCoordinate_%s"), Id)));
	};
	for (const TCHAR* Id : {TEXT("EarthFragments"), TEXT("Moon"), TEXT("Mars"), TEXT("Jupiter"),
		TEXT("Titan"), TEXT("Triton"), TEXT("Pluto")})
		if (!TestTrue(Id, Find(Id) && Cast<UCheckBox>(Find(Id)->GetContent()))) return false;
	for (const TCHAR* Id : {TEXT("MarI"), TEXT("Sun"), TEXT("Saturn"), TEXT("Mars_Noctis"), TEXT("Io")})
		TestNull(Id, Find(Id));
	auto* Restore = Find(TEXT("None"));
	if (!TestNotNull(TEXT("Restore normal button"), Restore)) return false;
	auto* MarsButton = Find(TEXT("Mars"));
	auto* MoonButton = Find(TEXT("Moon"));
	MarsButton->OnClicked.Broadcast();
	MoonButton->OnClicked.Broadcast();
	Panel->Refresh();
	TestTrue(TEXT("Checkboxes follow effective team chart"), CastChecked<UCheckBox>(MarsButton->GetContent())->IsChecked()
		&& !CastChecked<UCheckBox>(MoonButton->GetContent())->IsChecked()
		&& Shared->HasNavigationCoordinate(TEXT("Mars")) && !Shared->HasNavigationCoordinate(TEXT("Moon")));
	Restore->OnClicked.Broadcast();
	TestTrue(TEXT("Restore uses original data"), !Shared->HasDebugNavigationOverrides()
		&& !Shared->HasNavigationCoordinate(TEXT("Mars")) && Shared->HasNavigationCoordinate(TEXT("Moon")));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationMarsScope, "JTS.NavigationMap.MarsBoundary",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationMarsScope::RunTest(const FString&)
{
	FNavigationWorld W(TEXT("Mars"));
	auto* State = W.World->SpawnActor<AJTSGameState>();
	W.World->SetGameState(State);
	State->LoadedCoordinateIds = {TEXT("Mars"), TEXT("EarthFragments")};
	auto* First = W.AddPlanet(TEXT("MarI"), FVector(200000,0,0), 2000);
	auto* Second = W.AddPlanet(TEXT("MarII"), FVector(320000,0,0), 1500);
	auto* Earth = W.AddPlanet(TEXT("EarthFragments"), FVector(3.e6,0,0), 8000);
	W.AddBody(W.Primary, FVector::ZeroVector, 3390, TEXT("MarsSystem"));
	W.AddBody(First, FVector(10000,0,0), 11, TEXT("MarsSystem"));
	W.AddBody(Second, FVector(20000,0,0), 6, TEXT("MarsSystem"));
	W.AddBody(Earth, FVector(1.e8,0,0), 6371, TEXT("EarthMoon"));
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	FJTSNavigationMapModel Model;
	auto Check = [&](bool bLocal)
	{
		const auto Frame = Model.Build(W.Manager, W.Ship, nullptr);
		auto Has = [&](const AActor* Actor) { return Frame.Systems.ContainsByPredicate(
			[&](const auto& C){ return C.Target.Get() == Actor; }); };
		return Frame.ShipPosition.IsNearlyZero() && Frame.Systems.Num() == (bLocal ? 3 : 2)
			&& Has(W.Primary) && Has(Earth) != bLocal && Has(First) == bLocal && Has(Second) == bLocal;
	};
	W.Ship->SetActorLocation(FVector(0,0,30000));
	TestTrue(TEXT("Mars hides Earth and resolves both unnamed-on-chart moons"), Check(true));
	W.Ship->SetActorLocation(FVector(0,0,1.e7));
	TestTrue(TEXT("Exiting collapses Mars and restores Earth"), Check(false));
	W.Ship->SetActorLocation(FVector(0,0,12000));
	TestTrue(TEXT("Re-entry resolves all local moons without granting them coordinates"),
		Check(true) && State->LoadedCoordinateIds.Num() == 2);
	State->SetActiveSpacecraft(W.Ship);
	auto* Stage = W.Manager->FindComponentByClass<UJTSNavigationStageComponent>();
	if (!TestNotNull(TEXT("Replicated navigation stage"), Stage)) return false;
	Stage->SystemId = TEXT("MarsSystem");
	Stage->Stage = EJTSNavigationMapStage::Interstellar;
	TestTrue(TEXT("HUD and new cruise queries share the server boundary"),
		Check(false) && FJTSNavigationMapModel().Build(W.Manager,W.Ship,nullptr).Systems.Num() == 2);
	Stage->Stage = EJTSNavigationMapStage::System;
	TestTrue(TEXT("Server entry switches both sources to local"),
		Check(true) && FJTSNavigationMapModel().Build(W.Manager,W.Ship,nullptr).Systems.Num() == 3);
	State->LoadedCoordinateIds.Remove(TEXT("Mars"));
	TestTrue(TEXT("Entering without coordinates still reveals all local bodies"), Check(true));
	Stage->Stage = EJTSNavigationMapStage::Interstellar;
	const auto Away = Model.Build(W.Manager,W.Ship,nullptr);
	TestTrue(TEXT("Uncharted Mars disappears when leaving, even after a local scan"),
		Away.Systems.Num() == 1 && Away.Systems[0].Target.Get() == Earth && Away.Bodies.IsEmpty()
		&& !State->HasNavigationCoordinate(TEXT("Mars")));
	return true;
}

// Optional offscreen Slate captures for reviewing real font metrics and crowded bearings.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationDialPreview, "JTS.NavigationMap.DialPreview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationDialPreview::RunTest(const FString&)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("JTSNavigationPreview")) || !FApp::CanEverRender()) return true;
	const TCHAR* Systems[] = { TEXT("火星"), TEXT("地球"), TEXT("木星"), TEXT("土星"), TEXT("海王星"), TEXT("冥王星"), TEXT("太阳") };
	const TCHAR* Local[] = { TEXT("火星"), TEXT("火卫一"), TEXT("火卫二") };
	const double Angles[] = { 0, -76, 55, 119, -132, 164, -37 };
	const double Pitch[] = { 0, 18, -12, 36, 0, -9, 7 };
	auto* Renderer = new FWidgetRenderer(false);
	FJTSNavigationMapFrame GlobalSample, LocalSample;
	for (int32 Pass = 0; Pass < 5; ++Pass)
	{
		const bool bLocal = Pass == 2 || Pass == 3;
		FJTSNavigationMapFrame Frame;
		Frame.Stage = bLocal ? EJTSNavigationMapStage::System : EJTSNavigationMapStage::Interstellar;
		Frame.SystemName = TEXT("火星");
		Frame.SystemId = TEXT("MarsSystem");
		Frame.RouteIndex = 0;
		for (int32 I = 0; I < (bLocal ? 3 : 7); ++I)
		{
			auto& Contact = Frame.Systems.AddDefaulted_GetRef();
			Contact.Name = bLocal ? Local[I] : Systems[I];
			Contact.bPrimary = !bLocal || I == 0;
			Contact.bActive = bLocal || I == 0;
			Contact.Symbol = I == 6 ? EJTSChartSymbol::Stellar : !bLocal && I == 2
				? EJTSChartSymbol::JupiterBands : EJTSChartSymbol::Default;
			Contact.DistanceKm = bLocal || (Pass == 4 && I == 0) ? 1560. + 6280. * I : 149597870.7 * (I + 1);
			Contact.RangeCentimeters = Contact.DistanceKm * 100000.;
			Contact.ClosingKmPerSecond = Contact.DistanceKm / 74.;
			Contact.Palette = (I+1) % 3;
			Contact.SetRelativeCourse(FRotator(Pitch[I], Pass == 1 ? 180. : Angles[I], 0).Vector(),
				FQuat::Identity, FVector(100,0,0));
			Contact.LocalPosition = Contact.Position.GetSafeNormal() * (.43 + .16 * I);
		}
		if (Pass == 0) GlobalSample = Frame;
		if (Pass == 2)
		{
			LocalSample = Frame;
			GlobalSample.Systems[0] = Frame.Systems[0];
		}
		const auto Dial = SNew(SJTSCruiseNavigation);
		if (Pass >= 3) Dial->SetPresentation(bLocal ? GlobalSample : LocalSample);
		Dial->SetPresentation(Frame);
		if (Pass >= 3) Dial->Tick(FGeometry(), 0., Frame.TransitionSeconds * .5f);
		auto* Target = Renderer->DrawWidget(Dial, FVector2D(520,560));
		FBufferArchive Data;
		TestTrue(TEXT("Render navigation dial"), Target && FImageUtils::ExportRenderTarget2DAsPNG(Target, Data)
			&& FFileHelper::SaveArrayToFile(Data, *(FPaths::ProjectSavedDir() / FString::Printf(TEXT("NavigationDial_%d.png"), Pass))));
	}
	BeginCleanup(Renderer);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationDialTest, "JTS.NavigationMap.SixLabelsAndReadouts",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationDialTest::RunTest(const FString&)
{
	using Map = FJTSNavigationMapModel;
	TestEqual(TEXT("Local km"), Map::DistanceText(987), FString(TEXT("987 km")));
	TestEqual(TEXT("Ten thousand km"), Map::DistanceText(15600), FString(TEXT("1.6 万 km")));
	TestEqual(TEXT("Stopped"), Map::EtaText(100, 0), FString(TEXT("--")));
	TestEqual(TEXT("Receding"), Map::EtaText(100, -1), FString(TEXT("--")));
	TestEqual(TEXT("Closing"), Map::EtaText(125, 2), FString(TEXT("01:03")));
	const FVector2D Size(520, 560);
	for (int32 Pass = 0; Pass < 2; ++Pass)
	{
		TArray<FBox2D> Occupied;
		Occupied.Emplace(FVector2D(244, 254), FVector2D(276, 286));
		TArray<FVector2D> Points;
		for (double Angle : { -25., 17., -99., 91., -144., 144., 60. })
		{
			const auto P = FVector2D(260, 270) + Map::SystemDialPosition(Pass ? 180 : Angle, 1.e14f) * 206;
			Points.Add(P);
			Occupied.Emplace(P - FVector2D(16, 37), P + FVector2D(16, 13));
		}
		for (auto P : Points)
		{
			const auto Box = Map::PlaceLabel(Size, P + FVector2D(0, 18), FVector2D(140, 57), Occupied);
			TestTrue(TEXT("All seven fit inside the edge and legend safe area"), Box.bIsValid
				&& Box.Min.X >= 20 && Box.Max.X <= 500 && Box.Min.Y >= 70 && Box.Max.Y <= 438);
			TestFalse(TEXT("No contact, hull or label overlap"),
				Occupied.ContainsByPredicate([&](const auto& Other) { return Other.Intersect(Box); }));
			Occupied.Add(Box);
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationAssistTest, "JTS.NavigationMap.CruiseCancelAndSteer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationAssistTest::RunTest(const FString&)
{
	using namespace JTSCruiseAssist;
	for (const auto& Key : { EKeys::W, EKeys::A, EKeys::S, EKeys::D, EKeys::LeftShift, EKeys::RightShift, EKeys::SpaceBar,
		EKeys::LeftControl, EKeys::RightControl, EKeys::Up, EKeys::Down, EKeys::Left, EKeys::Right, EKeys::Q, EKeys::E, EKeys::T })
		TestTrue(*Key.ToString(), ManualKey(Key));
	FJTSSpacecraftInputState Intent;
	TestTrue(TEXT("Driver in free flight"), CanContinue(true, true, true, Intent));
	TestFalse(TEXT("Disembark or lose seat"), CanContinue(false, true, true, Intent));
	TestFalse(TEXT("Near bubble or landing"), CanContinue(true, false, true, Intent));
	TestFalse(TEXT("Discovery lost"), CanContinue(true, true, false, Intent));
	Steer(FVector(1, 1, 1).GetSafeNormal(), Intent);
	TestTrue(TEXT("Turn before thrust"), Intent.MoveForward == 0 && Intent.Yaw > 0 && Intent.Pitch > 0);
	TestFalse(TEXT("Manual steering"), CanContinue(true, true, true, Intent));
	Steer(FVector::ForwardVector, Intent);
	TestTrue(TEXT("Aligned uses ordinary thrust"), Intent.MoveForward == 1 && !Intent.bBoosting && Intent.Yaw == 0 && Intent.Pitch == 0);
	TestFalse(TEXT("Manual thrust"), CanContinue(true, true, true, Intent));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationGroundTest, "JTS.NavigationMap.PlayerCenteredSurface",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationGroundTest::RunTest(const FString&)
{
	FNavigationWorld W;
	W.Ship->SetActorLocation(FVector(0, 0, 10300));
	auto* A = W.World->SpawnActor<AJTSCharacter>(FVector(0, 0, 10100), FRotator::ZeroRotator);
	auto* B = W.World->SpawnActor<AJTSCharacter>(FVector(1000, 0, 10100), FRotator::ZeroRotator);
	A->FindComponentByClass<UJTSPlanetGravityComponent>()->SetPlanetAnchor(W.Primary);
	B->FindComponentByClass<UJTSPlanetGravityComponent>()->SetPlanetAnchor(W.Primary);
	FJTSNavigationMapModel MapA, MapB;
	const auto FrameA = MapA.Build(W.Manager, W.Ship, A);
	const auto FrameB = MapB.Build(W.Manager, W.Ship, B);
	TestTrue(TEXT("On-foot player gets the ground map"), FrameA.bGroundMap && FrameB.bGroundMap);
	TestNotEqual(TEXT("Each local player has independent live coordinates"), FrameA.Coordinates, FrameB.Coordinates);
	TestTrue(TEXT("Ground camera is centered exactly on the player"), FrameA.Terrain->Origin.Equals(A->GetActorLocation()));
	A->SetActorLocation(FVector(300, 0, 10100));
	const auto Moved = MapA.Build(W.Manager, W.Ship, A);
	TestNotEqual(TEXT("Moving player updates coordinates immediately"), Moved.Coordinates, FrameA.Coordinates);
	TestTrue(TEXT("Player stays at center while terrain follows continuously"), Moved.PlayerPosition.IsNearlyZero());
	TestTrue(TEXT("Camera follows immediately without cache-distance thresholds"), Moved.Terrain->Origin.Equals(A->GetActorLocation()));
	TestTrue(TEXT("Stationary shared ship shifts relative to the moving astronaut"), !Moved.ShipPosition.Equals(FrameA.ShipPosition));
	for (int32 I = 1; I <= 30; ++I)
	{
		A->SetActorLocation(FVector(300 + I, 0, 10100));
		const auto Step = MapA.Build(W.Manager, W.Ship, A);
		TestTrue(TEXT("Every small movement recenters the map"), Step.PlayerPosition.IsNearlyZero()
			&& Step.Terrain->Origin.Equals(A->GetActorLocation()));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSCommunicatorHudTest, "JTS.NavigationMap.CommunicatorHUD",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSCommunicatorHudTest::RunTest(const FString&)
{
	FNavigationWorld W;
	W.World->InitializeActorsForPlay(FURL());
	W.World->SetGameInstance(NewObject<UGameInstance>(GEngine));
	auto* State = W.World->SpawnActor<AJTSGameState>();
	W.World->SetGameState(State);
	State->SetActiveSpacecraft(W.Ship);
	State->SetGameplayPhase(EJTSGameplayPhase::EarthCollection);
	auto* Room = W.World->SpawnActor<AJTSInteriorZone>(FVector(4000, 0, 10100), FRotator::ZeroRotator);
	Room->ZoneId = TEXT("B1");
	auto* Controller = W.World->SpawnActor<AJTSPlayerController>();
	auto* Local = NewObject<ULocalPlayer>(GEngine);
	Controller->Player = Local;
	Local->PlayerController = Controller;
	auto* Viewer = W.World->SpawnActor<AJTSCharacter>(FVector(0, 0, 10100), FRotator::ZeroRotator);
	Viewer->DispatchBeginPlay();
	Controller->Possess(Viewer);
	Viewer->FindComponentByClass<UJTSPlanetGravityComponent>()->SetPlanetAnchor(W.Primary);
	auto* Other = W.World->SpawnActor<AJTSCharacter>(FVector(1000, 0, 10100), FRotator::ZeroRotator);
	const auto Device = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator);
	Other->GetInventoryComponent()->RestoreItems({Device}, 0);
	auto* Hud = CreateWidget<UJTSPrototypeHUDWidget>(Controller);
	if (!TestNotNull(TEXT("Local HUD"), Hud)) return false;
	const auto Slate = Hud->TakeWidget();
	auto Tick = [&]() { Slate->Tick(FGeometry(), 1., .016f); };
	auto Visible = [&](const TCHAR* Name)
	{
		const auto* Widget = Hud->GetWidgetFromName(Name);
		return TestNotNull(Name, Widget) && Widget->GetVisibility() != ESlateVisibility::Collapsed;
	};
	auto CheckHidden = [&]()
	{
		TestTrue(TEXT("Own status remains"), Visible(TEXT("PlayerCardPanel")));
		TestFalse(TEXT("Own hull readout denied"), FJTSExpeditionOverlay::CanShowShipInfo(Viewer));
		for (const auto* Name : {TEXT("RoomRadar"), TEXT("CruiseNavigation"), TEXT("RightSidebarPanel"),
			TEXT("FuelToMoonPanel"), TEXT("ShipResourcesPanel"), TEXT("SpacecraftWorldMarker"),
			TEXT("SpacecraftEdgeIndicator"), TEXT("FlightSpeedText"), TEXT("FlightControlsPanel"), TEXT("CelestialMarkers")})
			TestFalse(Name, Visible(Name));
	};
	auto CheckStack = [&](const TCHAR* Name)
	{
		TestTrue(Name, Visible(Name));
		TestTrue(TEXT("Visible sidebar and resources"), Visible(TEXT("RightSidebarPanel")) && Visible(TEXT("ShipResourcesPanel")));
		const auto* Map = Hud->GetWidgetFromName(Name);
		const auto* Slot = CastChecked<UCanvasPanelSlot>(Map->Slot);
		const auto* Sidebar = CastChecked<UCanvasPanelSlot>(Hud->GetWidgetFromName(TEXT("RightSidebarPanel"))->Slot);
		const double Bottom = Slot->GetPosition().Y + Slot->GetSize().Y * Map->GetRenderTransform().Scale.Y;
		TestTrue(TEXT("The debug tab cannot cover the resource counts"),
			Sidebar->GetPosition().X < -UJTSSpaceDebugWidget::TabWidth);
		TestTrue(TEXT("Scaled map ends just above the auto-sized resources"), Sidebar->GetAutoSize()
			&& Sidebar->GetPosition().Y > Bottom && Sidebar->GetPosition().Y <= Bottom + 16.);
	};
	Tick();
	W.Manager->SetSurfaceGameplayReady(false);
	State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
	Tick();
	W.Manager->SetSurfaceGameplayReady(true);
	Tick();
	CheckHidden();
	TestTrue(TEXT("Quickbar returns on late surface replication"), Visible(TEXT("InventoryPanel")));
	State->SetGameplayPhase(EJTSGameplayPhase::EarthCollection);
	TestTrue(TEXT("A different pawn holds the device"), FJTSExpeditionOverlay::CanShowShipInfo(Other));
	CheckHidden();
	Viewer->GetInventoryComponent()->RestoreItems({Device}, 0);
	Tick();
	CheckStack(TEXT("CruiseNavigation"));
	auto* Map = CastChecked<UJTSCruiseNavigationWidget>(Hud->GetWidgetFromName(TEXT("CruiseNavigation")));
	TestEqual(TEXT("Outdoor player map"), Map->GetNavigationStage(), FString(TEXT("Ground")));
	TestTrue(TEXT("Earth progress and hull granted"), Visible(TEXT("FuelToMoonPanel")) && FJTSExpeditionOverlay::CanShowShipInfo(Viewer));
	TestFalse(TEXT("Handheld has no driver controls"), Visible(TEXT("FlightControlsPanel")) || Visible(TEXT("FlightSpeedText")));
	Viewer->SetActorLocation(Room->GetActorLocation());
	Tick();
	CheckStack(TEXT("RoomRadar"));
	TestFalse(TEXT("No outdoor fallback in locked room"), Visible(TEXT("CruiseNavigation")));
	FJTSBMBatteryState Battery;
	Battery.PurchasedShopFlags = 1; // Biology alone cannot reveal a room.
	State->PublishMarsBMBattery(Battery);
	Tick();
	TestTrue(TEXT("No biology shortcut before sync"), Visible(TEXT("RoomRadar"))
		&& JTSBDeckMap::Resolve(Room->ZoneId, State) == JTSBDeckMap::EView::Blank);
	auto* Terminal = W.World->SpawnActor<AJTSControlTerminal>();
	Terminal->bAggregationTerminal = true;
	Terminal->AggregationPlanOutlines.AddDefaulted_GetRef().Points = {{0,0},{100,0},{100,100},{0,100}};
	State->FacilityFlagIds.Add(Battery.BasePlanFlag());
	Tick();
	CheckStack(TEXT("RoomRadar"));
	using JTSBDeckMap::EView;
	for (FName Id : {TEXT("Hub"), TEXT("V3Hall_BM_01"), TEXT("BM"), TEXT("BR")})
		TestTrue(TEXT("Shared overview only"), JTSBDeckMap::Resolve(Id, State) == EView::Overview);
	for (int32 I : {0,1,4,7})
	{
		Battery.PurchasedShopFlags = 1 << I;
		State->PublishMarsBMBattery(Battery);
		TestTrue(TEXT("Buying modules keeps the same deck map"),
			JTSBDeckMap::Resolve(TEXT("B1"), State) == EView::Overview
			&& JTSBDeckMap::Resolve(TEXT("B2"), State) == EView::Overview
			&& JTSBDeckMap::Resolve(TEXT("B3"), State) == EView::Overview);
	}
	Battery.PurchasedShopFlags = 2;
	State->PublishMarsBMBattery(Battery);
	Tick();
	CheckStack(TEXT("RoomRadar"));
	TestFalse(TEXT("Room replaces ground map"), Visible(TEXT("CruiseNavigation")));
	Viewer->GetInventoryComponent()->RestoreItems({}, 0);
	Tick();
	State->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
	State->SetGameplayPhase(EJTSGameplayPhase::EarthCollection);
	W.Ship->OnShipResourcesChanged.Broadcast(1, 2, 3);
	CheckHidden();
	TestTrue(TEXT("Passenger boards without device"), Viewer->EnterBoardedState(W.Ship));
	Tick();
	CheckStack(TEXT("CruiseNavigation"));
	TestTrue(TEXT("Passenger sees ship, no driver controls"), FJTSExpeditionOverlay::CanShowShipInfo(Viewer)
		&& Visible(TEXT("CelestialMarkers")) && !Visible(TEXT("FlightControlsPanel")));
	TestTrue(TEXT("Possessed spacecraft grants driver access"), FJTSExpeditionOverlay::CanShowShipInfo(W.Ship));
	Hud->ConditionalBeginDestroy();
	Controller->Player = nullptr;
	Local->PlayerController = nullptr;
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationScannerTest, "JTS.NavigationMap.ShipCentered3DScanner",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationScannerTest::RunTest(const FString&)
{
	FJTSNavigationMapSystem Course;
	Course.SetRelativeCourse(FVector::ForwardVector, FQuat::Identity, FVector(-100,0,0));
	TestTrue(TEXT("Aligned but reversing"), Course.IsAligned() && Course.IsLevel() && Course.TravelAlignment < 0
		&& Course.Position.Y < 0 && FMath::IsNearlyZero(Course.Position.X));
	Course.SetRelativeCourse(FVector(0,1,1), FQuat::Identity, FVector::ZeroVector);
	TestTrue(TEXT("Stationary, high and right"), Course.Position.X > 0 && !Course.bMoving && !Course.IsLevel()
		&& FMath::IsNearlyEqual(Course.Elevation, 45.f) && !Course.IsAligned());
	const FQuat Rotated = FRotator(15,128,65).Quaternion();
	const FVector Below = Rotated.RotateVector(FVector(1,0,-1));
	Course.SetRelativeCourse(Below, Rotated, Below * 100.);
	TestTrue(TEXT("Rolling preserves relative depression and actual travel"), Course.TravelAlignment > .999f
		&& FMath::IsNearlyEqual(Course.Elevation, -45.f) && Course.Position.Y < 0.);
	const FVector Contact(1000, 500, 200);
	const FVector Base = FJTSNavigationMapModel::ProjectSystemContact(Contact, FQuat::Identity, 5000);
	TestTrue(TEXT("Translation changes relative contact position"), !Base.Equals(FJTSNavigationMapModel::ProjectSystemContact(Contact - FVector(100, 0, 0), FQuat::Identity, 5000)));
	for (const FVector Axis : {FVector::ForwardVector, FVector::RightVector, FVector::UpVector})
	{
		const FQuat Rotation(Axis, 0.5);
		TestTrue(TEXT("Yaw, pitch and roll all affect the three-dimensional scanner"), !Base.Equals(FJTSNavigationMapModel::ProjectSystemContact(Contact, Rotation, 5000)));
		TestTrue(TEXT("Rotating both world and hull preserves relative geometry"), Base.Equals(FJTSNavigationMapModel::ProjectSystemContact(Rotation.RotateVector(Contact), Rotation, 5000), 0.00001));
	}
	TestTrue(TEXT("Above and below remain distinct when planar coordinates match"),
		FJTSNavigationMapModel::ProjectSystemContact(FVector(0, 0, 1000), FQuat::Identity, 5000).Z > 0
		&& FJTSNavigationMapModel::ProjectSystemContact(FVector(0, 0, -1000), FQuat::Identity, 5000).Z < 0);
	TestTrue(TEXT("Observer remains the exact origin"), FJTSNavigationMapModel::ProjectSystemContact(FVector::ZeroVector, FQuat::Identity, 5000).IsNearlyZero());
	TestTrue(TEXT("Distant contacts stay within the scanner sphere"), FJTSNavigationMapModel::ProjectSystemContact(FVector(1.e15, 0, 0), FQuat::Identity, 5000).Size() < 1);
	FNavigationWorld W;
	W.AddBody(W.Primary, FVector::ZeroVector, 3000, TEXT("Local"));
	W.Manager->CompressedSpace->CaptureAuthoredBodies();
	FJTSNavigationMapModel Model;
	W.Ship->SetActorLocation(FVector(0, 0, 30000));
	const auto First = Model.Build(W.Manager, W.Ship, nullptr);
	W.Ship->AddActorWorldOffset(FVector(20000, 0, 0));
	const auto Second = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Ship stays centered throughout free flight"), First.ShipPosition.IsNearlyZero() && Second.ShipPosition.IsNearlyZero());
	TestTrue(TEXT("Planets move around the centered ship"), !First.Bodies[0].Position.Equals(Second.Bodies[0].Position));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSNavigationWidgetLifecycleTest, "JTS.NavigationMap.WidgetLayoutAndLifetime",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSNavigationWidgetLifecycleTest::RunTest(const FString&)
{
	TestEqual(TEXT("Generated UObject allocation matches the native widget size"),
		UJTSCruiseNavigationWidget::StaticClass()->GetStructureSize(), static_cast<int32>(sizeof(UJTSCruiseNavigationWidget)));
	FNavigationWorld W;
	for (int32 I = 0; I < 4; ++I)
	{
		auto* Widget = NewObject<UJTSCruiseNavigationWidget>();
		Widget->UpdateNavigation(W.Manager, W.Ship, nullptr);
		Widget->TakeWidget();
		Widget->ConditionalBeginDestroy();
	}
	CollectGarbage(RF_NoFlags);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSImportantDiscoveryTest, "JTS.NavigationMap.ImportantItemDiscoveryAndSave", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSImportantDiscoveryTest::RunTest(const FString&)
{
	FNavigationWorld W(TEXT("Mars"));
	auto* State = W.World->SpawnActor<AJTSGameState>(); W.World->SetGameState(State);
	const FName Key(TEXT("TestEcologyAccess"));
	W.Primary->NavigationRequiredImportantItem = Key;
	auto FindPrimary = [&]() {
		for (const auto& Body : UJTSCelestialNavigationLibrary::GatherBodies(W.Manager, W.Ship)) if (Body.Planet == W.Primary) return Body;
		return FJTSCelestialNavigationBody();
	};
	auto Body = FindPrimary();
	TestNotNull(TEXT("Undiscovered planet remains physically registered"), Body.Planet.Get());
	TestFalse(TEXT("No star chart entry before picking up the key"), Body.bShowOnStarChart);
	TestFalse(TEXT("No approach marker before picking up the key"), Body.bShowScreenMarker);
	FJTSNavigationMapModel Model;
	const auto LockedFrame = Model.Build(W.Manager, W.Ship, nullptr);
	TestTrue(TEXT("Approaching a locked system reveals only anonymous gravity"), LockedFrame.Systems.IsEmpty()
		&& LockedFrame.Bodies.Num() == 1 && !LockedFrame.Bodies[0].bCharted && LockedFrame.Bodies[0].Name.IsEmpty());
	FJTSPlanetSurfaceHit Surface;
	TestTrue(TEXT("Undiscovered planet retains its real landing surface"), W.Primary->ProjectPointToSurface(W.Primary->GetPlanetCenter() + FVector::UpVector * 10000, Surface));
	State->SetImportantItems({Key});
	TestFalse(TEXT("Possession alone cannot bypass coordinate loading"), FindPrimary().bShowOnStarChart);
	State->LoadedCoordinateIds.Add(TEXT("Mars"));
	Body = FindPrimary();
	TestTrue(TEXT("Loading the coordinate reveals star chart entry"), Body.bShowOnStarChart);
	TestTrue(TEXT("Loading the coordinate enables the approach marker"), Body.bShowScreenMarker);
	TestTrue(TEXT("Unlocked planet appears in the actual navigation map"), Model.Build(W.Manager, W.Ship, nullptr).Bodies
		.ContainsByPredicate([](const auto& B) { return B.bCharted && B.Name == TEXT("Mars"); }));
	auto* Save = NewObject<UJTSExpeditionSaveGame>();
	Save->Snapshot.ImportantItemIds.Add(Key); Save->Snapshot.DefeatedEncounterIds.Add(TEXT("TestLeader"));
	TArray<uint8> Bytes;
	TestTrue(TEXT("Progress serializes through the real SaveGame envelope"), UGameplayStatics::SaveGameToMemory(Save, Bytes));
	auto* Restored = Cast<UJTSExpeditionSaveGame>(UGameplayStatics::LoadGameFromMemory(Bytes));
	if (TestNotNull(TEXT("Restore progression save"), Restored))
	{
		TestTrue(TEXT("Important key survives save and load"), Restored->Snapshot.ImportantItemIds.Contains(Key));
		TestTrue(TEXT("Defeated encounter survives save and load"), Restored->Snapshot.DefeatedEncounterIds.Contains(TEXT("TestLeader")));
		TestTrue(TEXT("Shared key never becomes a normal inventory item"), Restored->Snapshot.Players.IsEmpty() && Restored->Snapshot.SpacecraftStorage.IsEmpty());
	}
	return true;
}
#endif
