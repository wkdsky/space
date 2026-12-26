#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Components/BoxComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSLouseBehavior.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSLouseStackTest, "JTS.Mars.B1.LouseStack",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSLouseStackTest::RunTest(const FString&)
{
    auto* Game=NewObject<UGameInstance>(GEngine);
    Game->InitializeStandalone();
    UWorld* World=Game->GetWorld();
    World->InitializeActorsForPlay(FURL());
    const uint64 Frame=GFrameCounter;
    World->BeginPlay();
    World->GetWorldSettings()->NotifyBeginPlay();
    ON_SCOPE_EXIT
    {
        World->EndPlay(EEndPlayReason::Quit);
        Game->Shutdown();
        World->DestroyWorld(false);
        GEngine->DestroyWorldContext(World);
        GFrameCounter=Frame;
    };

    const FRotator Turn(39.,21.,-34.);
    const FTransform Deck(Turn,FVector(11000,24000,8000));
    auto Point=[&](double X,double Y,double Z) { return Deck.TransformPosition(FVector(X,Y,Z)); };
    auto* Room=World->SpawnActor<AJTSInteriorZone>(Point(0,0,300),Turn);
    Room->Bounds->SetBoxExtent(FVector(1700,1700,400));
    auto* Platform=World->SpawnActor<AActor>();
    auto* Box=NewObject<UBoxComponent>(Platform);
    Platform->SetRootComponent(Box);
    Box->InitBoxExtent(FVector(50.));
    Box->RegisterComponent();
    Platform->Tags.Add(TEXT("LousePlatform"));
    Platform->SetActorTransform(FTransform(Turn,Point(0,0,85),FVector(1.65,1.65,1.70)));
    auto* Player=World->SpawnActor<AJTSCharacter>(Point(0,0,300),Turn);
    Player->GetCharacterMovement()->DisableMovement();
    Player->SetActorLocation(Point(0,0,172+Player->GetSimpleCollisionHalfHeight()));
    FMovementBaseInterfaceData Ledge(Box);
    Player->SetBase(&Ledge);
    auto* Health=Player->GetHealthComponent();
    Health->SetMaxHealth(30,true);
    auto* Hearing=World->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    TArray<UJTSLouseBehavior*> Bugs;
    auto AddBug=[&](bool Young)
    {
        const int I=Bugs.Num();
        auto* C=World->SpawnActor<AJTSPlanetSurfaceCreature>(Point((I%5-2)*46,-190-42*(I/5),0),Turn);
        C->Tags.Add(Young ? TEXT("BioLouseYoung") : TEXT("BioLouseAdult"));
        auto* Mesh=NewObject<UStaticMesh>(C);
        Mesh->SetExtendedBounds(FBoxSphereBounds(FVector::ZeroVector,Young ? FVector(21.5,18,14.5) : FVector(41,29.5,21),60.));
        C->FindComponentByClass<UJTSCreatureTacticsComponent>()->BodyMesh=Mesh;
        auto* Behavior=NewObject<UJTSLouseBehavior>(C);
        Behavior->RegisterComponent();
        Behavior->Configure(*C,false,I);
        Bugs.Add(Behavior);
    };
    AddBug(false);
    for (int I=0;I<9;++I) AddBug(true);
    auto Z=[&](int I) { return Deck.InverseTransformPosition(Bugs[I]->GetOwner()->GetActorLocation()).Z; };
    auto Step=[&]()
    {
        ++GFrameCounter;
        World->Tick(LEVELTICK_All,.05f);
        for (auto* Bug:Bugs)
            if (CastChecked<AJTSPlanetSurfaceCreature>(Bug->GetOwner())->IsAlive()) Bug->Advance(.05f);
    };
    auto MaxZ=[&]()
    {
        double Highest=0.;
        for (int I=1;I<=9;++I) Highest=FMath::Max(Highest,Z(I));
        return Highest;
    };
    Hearing->OnAudibleAction.Broadcast(Point(0,0,170),Player,1000.f);
    for (int I=0;I<210 && MaxZ()<90.;++I) Step();
    TestTrue(TEXT("One local adult and nine young can reach tier four"),MaxZ()>=90.);
    TestTrue(TEXT("Adult stays on the deck"),FMath::IsNearlyEqual(Z(0),21.,1.));
    TestEqual(TEXT("No bite before contact"),Health->GetHealth(),30.f);
    Bugs[0]->GetOwner()->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000.f,nullptr,Player);
    for (int I=0;I<45;++I) Step();
    TestTrue(TEXT("A missing foundation collapses the apex"),MaxZ()<85.);
    TestEqual(TEXT("Insufficient support cannot bite"),Health->GetHealth(),30.f);
    AddBug(false);
    Hearing->OnAudibleAction.Broadcast(Point(0,0,170),Player,1000.f);
    for (int I=0;I<240 && Health->GetHealth()==30.f;++I) Step();
    AddInfo(FString::Printf(TEXT("After replacement: apex %.1f cm, health %.1f"),MaxZ(),Health->GetHealth()));
    TestTrue(TEXT("Replacement restores a contact attack"),Health->GetHealth()<30.f && MaxZ()>190.);
    const float HealthAfterBite=Health->GetHealth();
    FMovementBaseInterfaceData Air;
    Player->SetBase(&Air);
    Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);
    Player->GetCharacterMovement()->SetComponentTickEnabled(false);
    Player->SetActorLocation(Point(0,0,335));
    for (int I=0;I<14;++I) Step();
    TestTrue(TEXT("Hopping in place sheds the rider but leaves supports under the rim"),MaxZ()>54. && MaxZ()<120.);
    TestEqual(TEXT("No extra bite while shaking free"),Health->GetHealth(),HealthAfterBite);
    Player->SetActorLocation(Point(730,0,340));
    for (int I=0;I<40;++I) Step();
    TestTrue(TEXT("Leaving the ledge shakes all young loose"),MaxZ()<20.);
    TestEqual(TEXT("No remote bite after disengagement"),Health->GetHealth(),HealthAfterBite);
    // Funnel several attackers into contact during a single simulation step.
    Health->SetMaxHealth(100,true);
    Player->SetActorLocation(Point(730,0,Player->GetSimpleCollisionHalfHeight()+2.));
    for (int I=1;I<=6;++I)
        Bugs[I]->GetOwner()->SetActorLocation(Point(730+(I-3)*9,-24,14.5));
    Hearing->OnAudibleAction.Broadcast(Point(730,0,1),Player,1000.f);
    Step();
    const auto* Young=CastChecked<AJTSPlanetSurfaceCreature>(Bugs[1]->GetOwner());
    TestEqual(TEXT("Simultaneous ankle contact costs one bite"),Health->GetHealth(),100.f-Young->GetAttackDamage());
    // A naturally sparse brood is a common outcome after a quiet arrival. Nine
    // juveniles can brace two shoulders but have no tenth body for a fourth row.
    Bugs.Last()->GetOwner()->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000.f,nullptr,Player);
    // End the earlier simulated jump. A falling victim should shake off any contact.
    Player->GetCharacterMovement()->DisableMovement();
    Player->SetActorLocation(Point(0,0,172+Player->GetSimpleCollisionHalfHeight()));
    Player->SetBase(&Ledge);
    TestFalse(TEXT("Sparse brood target has both feet on the ledge"),Player->GetCharacterMovement()->IsFalling());
    Health->SetMaxHealth(100,true);
    for (int I=1;I<=9;++I)
        Bugs[I]->GetOwner()->SetActorLocation(Point((I%5-2)*46,-190-42*(I/5),14.5));
    Hearing->OnAudibleAction.Broadcast(Point(0,0,170),Player,1000.f);
    for (int I=0;I<210 && MaxZ()<60.;++I) Step();
    TestTrue(TEXT("A partial brood reaches the third tier"),MaxZ()>=60. && MaxZ()<82.);
    for (int I=0;I<68;++I) Step();
    TestEqual(TEXT("A short tower has a longer warning"),Health->GetHealth(),100.f);
    for (int I=0;I<180 && Health->GetHealth()==100.f;++I) Step();
    AddInfo(FString::Printf(TEXT("Partial brood: apex %.1f cm, health %.1f"),MaxZ(),Health->GetHealth()));
    TestTrue(TEXT("Nine juveniles cannot leave the ledge safe indefinitely"),Health->GetHealth()<100.f && MaxZ()>190.);
    return true;
}
#endif
