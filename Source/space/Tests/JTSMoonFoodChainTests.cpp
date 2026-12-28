#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "space/Planets/Moon/JTSMoonTactics.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Pawn.h"
#include "Math/RotationMatrix.h"
#include "UObject/UnrealType.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSColonyDefenseComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMirrorDefenseComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetColonyNest.h"
#include "space/World/JTSPlanetEcologyHabitat.h"

#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "space/Components/JTSExperienceRewardComponent.h"
#include "space/Components/JTSNestBlockadeComponent.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Characters/JTSPlanetBoss.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMoonFoodChainTests,"JTS.Moon.FoodChain.CrowdAndPredation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSMoonFoodChainTests::RunTest(const FString&)
{
	using S = EJTSForagerState;
	using R = EJTSMoonRole;
	struct FScope
	{
		UWorld* World;
		uint64 OriginalFrame = GFrameCounter;
		FScope()
		{
			auto Values = UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
				.CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
			World = UWorld::CreateWorld(EWorldType::Game, false, NAME_None, nullptr, true, ERHIFeatureLevel::Num, &Values);
			GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
			World->SetGameInstance(NewObject<UGameInstance>(GEngine));
			const FURL URL(nullptr,TEXT("/Engine/Maps/Entry?game=/Script/Engine.GameModeBase"),TRAVEL_Absolute);
			World->SetGameMode(URL);
			World->InitializeActorsForPlay(URL);
		}
		~FScope() { World->EndPlay(EEndPlayReason::Quit); World->DestroyWorld(false); GEngine->DestroyWorldContext(World); GFrameCounter=OriginalFrame; }
	} Scope;
	const FVector Center(2700000,370000,200000), Origin = Center + FVector(10000,0,0);
	const FRotator Frame = FRotationMatrix::MakeFromXZ(FVector::YAxisVector, FVector::XAxisVector).Rotator();
	auto* Planet = Scope.World->SpawnActor<AJTSPlanetAnchor>(); Planet->SetActorLocation(Center);
	auto* Surface = Scope.World->SpawnActor<AStaticMeshActor>();
	Surface->GetStaticMeshComponent()->SetMobility(EComponentMobility::Movable);
	Surface->SetActorLocation(Center); Surface->SetActorScale3D(FVector(200));
	Surface->GetStaticMeshComponent()->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
	Surface->GetStaticMeshComponent()->SetCollisionProfileName(TEXT("BlockAll"));
	FindFProperty<FObjectProperty>(Planet->GetClass(),TEXT("GameplaySurfaceActor"))->SetObjectPropertyValue_InContainer(Planet,Surface);
	FindFProperty<FFloatProperty>(Planet->GetClass(),TEXT("ApproximateRadius"))->SetPropertyValue_InContainer(Planet,10000);
	auto Tick = [&](float Seconds)
	{
		for (int32 I=0; I<FMath::CeilToInt(Seconds/.05f); ++I) { ++GFrameCounter; Scope.World->Tick(LEVELTICK_All,.05f); }
	};
	Scope.World->BeginPlay();
	auto* Pawn=Scope.World->SpawnActor<APawn>();
	auto* Capsule=NewObject<UCapsuleComponent>(Pawn); Capsule->InitCapsuleSize(40,96); Pawn->SetRootComponent(Capsule); Capsule->RegisterComponent();
	auto* PawnHealth=NewObject<UJTSHealthComponent>(Pawn);Pawn->AddInstanceComponent(PawnHealth);PawnHealth->RegisterComponent();
	if (!Pawn->HasActorBegunPlay()) Pawn->DispatchBeginPlay();
	PawnHealth->SetMaxHealth(100000,true);

	auto Spawn = [&](R Role)
	{
		auto* Animal = Scope.World->SpawnActor<AJTSPlanetSurfaceCreature>(Origin, Frame);
		*FindFProperty<FEnumProperty>(Animal->GetClass(),TEXT("MoonRole"))->ContainerPtrToValuePtr<R>(Animal) = Role;
		if (!Animal->HasActorBegunPlay()) Animal->DispatchBeginPlay();
		Animal->InitializeForSettlement_Implementation(Planet, Origin, Origin);
		Animal->FindComponentByClass<UJTSHealthComponent>()->SetMaxHealth(200,true);
		return Animal;
	};
	Pawn->SetActorLocation(Origin+FVector(96,3000,0));
	auto* Host = Scope.World->GetSubsystem<UJTSPlanetEnemySubsystem>();
	if (!TestNotNull(TEXT("Server crowd"),Host)) return false;
	auto* Mirror=Spawn(R::Skimmer);
	Mirror->FindComponentByClass<UJTSMirrorDefenseComponent>()->bEnabled=true;
	auto* Worker=Spawn(R::Worker);
	auto* Second=Spawn(R::Worker);
	auto* Soldier=Spawn(R::Soldier);
	auto* Extra=Spawn(R::Worker);
	Mirror->SetActorLocation(Origin+FVector(0,-750,0));
	Tick(1.1f);
	TestTrue(TEXT("Exact coincidence resolved"),FVector::Dist(Worker->GetActorLocation(),Second->GetActorLocation())>37);
	auto Put = [&](AJTSPlanetSurfaceCreature* A,float Y,float Z)
	{
		A->SetActorLocation(Origin+FVector(0,Y,Z));
		A->MoonTactics()->Publish();
	};
	Put(Mirror,0,0); Put(Worker,75,0); Put(Second,-85,0); Put(Soldier,0,99); Put(Extra,0,-110);
	TestFalse(TEXT("Surface actors cannot enter Mass steering"),Host->RegisterEnemy(Worker,Planet,Origin,Origin,{}).IsValid());
	TestTrue(TEXT("Flank A"),Worker->MoonTactics()->Engage(Mirror));
	TestTrue(TEXT("Flank B"),Second->MoonTactics()->Engage(Mirror));
	TestTrue(TEXT("Guard"),Soldier->MoonTactics()->Engage(Mirror));
	TestFalse(TEXT("No fourth seat"),Extra->MoonTactics()->Engage(Mirror));
	TestTrue(TEXT("Reflector aims at real worker"),Mirror->MoonTactics()->Engage(Worker));
	Tick(.15f);
	TestTrue(TEXT("Flash breaks lock"),Worker->MoonTactics()->Blinded() && !Worker->MoonTactics()->Target());
	Tick(.97f);
	TestTrue(TEXT("Shield pulse flips and repels"),Worker->Activity()==S::FlipRecover && FVector::Dist(Worker->GetActorLocation(),Origin)>120);
	Tick(.6f);
	TestTrue(TEXT("Skimmer disengages"),Mirror->Activity()==S::Flee || Mirror->Activity()==S::Burrow || Mirror->Activity()==S::Hidden);
	for (auto* A:{Mirror,Worker,Second,Soldier,Extra}) A->Destroy();

	auto* Encounter=Scope.World->SpawnActor<AJTSNestBossEncounter>();
	for (int32 I=0; I<7; ++I)
	{
		auto* Mouth=Scope.World->SpawnActor<AJTSPlanetEcologyHabitat>(Origin,Frame);
		Mouth->Blockade->PersistentEntranceId=FName(*FString::Printf(TEXT("FoodChainTest_%02d"),I+1));
		Mouth->Blockade->bFinitePopulation=true;
		Encounter->Nests.Add(Mouth);
	}
	for (R Kind:{R::Worker,R::Soldier})
	{
		auto* Lip=Spawn(R::Riftlip);
		auto* Prey=Spawn(Kind);
		auto* HP=Prey->FindComponentByClass<UJTSHealthComponent>();
		auto* Mouth=Encounter->Nests[0].Get();
		const int32 Before=Mouth->Blockade->GetRemainingPopulation();
		TestTrue(TEXT("Register finite resident"),Mouth->Blockade->TryRegisterResident(Prey));
		HP->SetMaxHealth(Kind==R::Worker ? 24 : 42,true);
		Put(Prey,145,0);
		Tick(1.25f);
		TestTrue(TEXT("Dash before damage"),Prey->IsAlive());
		Tick(1.8f);
		TestFalse(TEXT("Wild bite defeats ant"),Prey->IsAlive());
		for (const auto& Nest : Encounter->Nests) TestFalse(TEXT("No entrance blocked"),Nest->IsEntranceBlocked());
		TestFalse(TEXT("Boss gate closed"),Encounter->AreAllNestsDestroyed());
		TestNull(TEXT("No early boss"),Encounter->ActiveBoss.Get());
		TestTrue(TEXT("Finite reserve remains available"),Mouth->Blockade->CanReleaseResident());
		TestEqual(TEXT("One finite resident consumed"),Mouth->Blockade->GetRemainingPopulation(),Before-1);
		TestNull(TEXT("Wild attack cannot resolve player credit"),UJTSExperienceRewardComponent::ResolvePlayer(nullptr,Lip));
		TestFalse(TEXT("No corpse reward"),Prey->CanInteract_Implementation(Pawn));
		Tick(2);
		TestTrue(TEXT("Withdraws underground"),Lip->Activity()==S::Burrow || Lip->Activity()==S::Hidden);
		Prey->Destroy(); Lip->Destroy();
	}
	auto* Controller=Scope.World->SpawnActor<APlayerController>();
	Controller->Possess(Pawn);
	Pawn->SetActorLocation(Origin+FVector(96,0,0));
	auto* Intruder=Spawn(R::Riftlip);
	const FVector Safe=Intruder->MoonTactics()->Separate(Origin);
	TestTrue(TEXT("Coincident player capsule is excluded"),FVector::VectorPlaneProject(Safe-Origin,FVector::XAxisVector).Size()>=66);
	Intruder->Destroy();
	TestFalse(TEXT("Mars excluded"),FJTSMoonTactics::Enabled(R::Worker,TEXT("Mars")));
	TestFalse(TEXT("Europa excluded"),FJTSMoonTactics::Enabled(R::Riftlip,TEXT("Europa")));
	TestFalse(TEXT("Boss is not a surface creature"),AJTSPlanetBoss::StaticClass()->IsChildOf(AJTSPlanetSurfaceCreature::StaticClass()));
	return true;
}
#endif
