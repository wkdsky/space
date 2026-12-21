#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Editor.h"
#include "Camera/CameraActor.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/TriggerBox.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "Kismet/GameplayStatics.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Core/JTSGameState.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/World/JTSRoomAmbushSettlement.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "Components/BoxComponent.h"
#include "Engine/DecalActor.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "space/Planets/Mars/JTSBreachSwarmDirector.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSPhysicalElevator.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/Facility/JTSInteriorTransit.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/World/JTSPlanetAnchor.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineEconomyTest,"JTS.Mars.Mine.Production",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineEconomyTest::RunTest(const FString&)
{
    FJTSMineProgress S;
    AJTSMineSettlement::Initialize(S);
    for(int I=0;I<5;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("Enemy cargo never enters player stock"),S.Product,FIntPoint::ZeroValue);
    S.Plants[0].Relay=0;
    for(int I=0;I<5;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("In-flight ore survives a change of owner"),S.Plants[0].Missing,0);
    for(int I=0;I<2;++I) AJTSMineSettlement::Produce(S);
    TestEqual(TEXT("Two empty batches before response"),S.Plants[0].Missing,2);
    for(auto& P:S.Plants)P.Relay=0;
    for(int Split=0;Split<=4;Split++)
    {
        S.Split=Split;
        for(int I=0;I<36;++I) AJTSMineSettlement::Produce(S);
        const auto Before=S.Product;
        for(int I=0;I<6;++I) AJTSMineSettlement::Produce(S);
        TestEqual(TEXT("Thirty seconds at steady state"),S.Product-Before,FIntPoint(6*(4-Split),6*Split));
    }
    return true;
}

class FJTSMineFlowTest final : public IAutomationLatentCommand
{
public:
    FJTSMineFlowTest(FAutomationTestBase& InTest,bool InRight,bool KeyOnly=false):Test(InTest),First(InRight?1:0),bKeyOnly(KeyOnly){}
    ~FJTSMineFlowTest()
    {
        if(!Settings)return;
        auto* D=GetMutableDefault<UJTSExpeditionSubsystem>();
        D->SaveSlotPrefix=OldPrefix; D->SaveSlotName=OldName;
        UGameplayStatics::DeleteGameInSlot(Prefix+TEXT("_04"),0);
    }
    template<class T> T* Find(const FString& Name)
    {
        for(TActorIterator<T> It(World);It;++It) if(It->GetActorLabel()==Name)return *It;
        return nullptr;
    }
    void Place(FVector Foot,bool Walking=false)
    {
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Mine->Planet,Foot);
        Host->SetActorLocationAndRotation(Foot+Up*99,FRotationMatrix::MakeFromZX(Up,Mine->GetActorForwardVector()).ToQuat(),false,nullptr,ETeleportType::TeleportPhysics);
        Host->GetCharacterMovement()->StopMovementImmediately();
        Host->GetCharacterMovement()->SetMovementMode(Walking?MOVE_Walking:MOVE_None);
    }
    void Activate(AActor* A)
    {
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(A);
    }
    void Press(const FString& Label,FVector Offset=FVector(-105,0,0))
    {
        auto* P=Find<AJTSMineStation>(TEXT("NM_")+Label);
        if(!Test.TestNotNull(*Label,P))return;
        Host->SetActorLocationAndRotation(P->GetActorTransform().TransformPositionNoScale(Offset),P->GetActorRotation(),false,nullptr,ETeleportType::TeleportPhysics);
        Host->GetCharacterMovement()->DisableMovement();
        FHitResult Hit;
        if(World->LineTraceSingleByChannel(Hit,Host->GetPawnViewLocation(),P->GetActorLocation(),
            ECC_Visibility,FCollisionQueryParams(SCENE_QUERY_STAT(MinePickup),false,Host)) && Hit.GetActor() && Hit.GetActor()!=P)
            Test.AddInfo(FString::Printf(TEXT("%s sightline touches %s"),*Label,*Hit.GetActor()->GetActorLabel()));
        Activate(P);
    }
    void MoveTo(const FVector& Local){Place(Mine->GetActorTransform().TransformPosition(Local*100));}
    void Defeat(AJTSNestBossEncounter& Fight)
    {
        auto* H=Fight.ActiveBoss->Health.Get();
        H->SetInvulnerable(false);
        H->ApplyDamage(100000,Host->GetController(),Host,true);
        Test.TestTrue(TEXT("Encounter recorded"),Exp->GetSnapshot().DefeatedEncounterIds.Contains(Fight.EncounterId));
    }
    void CheckPath(const TCHAR* Label,const TArray<FVector>& Points)
    {
        const auto* Cap=Host->GetCapsuleComponent();
        const float Radius=Cap->GetScaledCapsuleRadius();
        const auto Shape=FCollisionShape::MakeCapsule(Radius,Cap->GetScaledCapsuleHalfHeight());
        FCollisionQueryParams Query(SCENE_QUERY_STAT(MinePassage),false,Host);
        for(int I=1;I<Points.Num();++I)
        {
            int N=FMath::Max(1,FMath::CeilToInt(FVector::Dist(Points[I-1],Points[I])/45));
            FVector Prev=FVector::ZeroVector;
            for(int J=0;J<=N;++J)
            {
                const FVector P=FMath::Lerp(Points[I-1],Points[I],double(J)/N);
                const FVector Up=AJTSInteriorZone::GetGameplayUp(*Mine->Planet,P);
                FHitResult Hit;
                const auto Local=Mine->GetActorTransform().InverseTransformPosition(P)*.01;
                // A ray can land on the vertical bevel of a tread. Check the supporting surface under the foot too.
                const bool Ground=World->LineTraceSingleByChannel(Hit,P+Up*54,P-Up*77,ECC_Pawn,Query);
                if(Ground && FVector::DotProduct(Up,Hit.ImpactNormal)<.68)
                {
                    FHitResult Foot;
                    if(World->SweepSingleByChannel(Foot,P+Up*(Radius+54),P+Up*(Radius-77),FQuat::Identity,
                        ECC_Pawn,FCollisionShape::MakeSphere(Radius),Query) && !Foot.bStartPenetrating &&
                        FMath::Abs((Foot.Location-Hit.ImpactPoint).Dot(Up)-Radius)<6)
                        Hit=Foot;
                }
                if(!Ground || !AJTSInteriorZone::FindAt(World,P) || FVector::DotProduct(Up,Hit.ImpactNormal)<.68)
                {
                    Test.AddError(FString::Printf(TEXT("%s: floor gap %s (%s, up %.2f)"),Label,*Local.ToString(),Hit.GetActor()?*Hit.GetActor()->GetActorLabel():TEXT("unknown"),FVector::DotProduct(Up,Hit.ImpactNormal)));return;
                }
                const FVector Center=P+Up*((Hit.ImpactPoint-P).Dot(Up)+Shape.GetCapsuleHalfHeight()+28);
                if(J && World->SweepSingleByChannel(Hit,Prev,Center,FQuat::FindBetweenNormals(FVector::UpVector,Up),ECC_Pawn,Shape,Query))
                {
                    Test.AddError(FString::Printf(TEXT("%s: blocked %s by %s"),Label,*Local.ToString(),Hit.GetActor()?*Hit.GetActor()->GetActorLabel():TEXT("unknown")));return;
                }
                Prev=Center;
            }
        }
    }
    void CargoRun()
    {
        using W=FJTSMineCargo;
        const auto* Junction=Find<AStaticMeshActor>(TEXT("MC_NT_06_Shaft1"));
        if(!Test.TestNotNull(TEXT("Original junction"),Junction))return;
        const auto Rail=[Junction](double X,double Y)
        {
            return Junction->GetActorTransform().TransformPositionNoScale({(Y+12.8)*100,-(X+303)*100,0});
        };
        auto* Mouth=Find<AActor>(TEXT("MC_V3_BM_BreachPortalFrame"));
        const FVector Hole=Mouth->GetActorLocation();
        CheckPath(TEXT("Breach"),{Hole-Mouth->GetActorForwardVector()*100,Hole+Mouth->GetActorForwardVector()*300,
            Rail(-317,0),Rail(-315,0)});
        CheckPath(TEXT("Refuge to king"),{Rail(-315,0),Rail(-303,0),Rail(-303,-11.7),
            Rail(-298,-11.7),Rail(-291,-13),Rail(-282,-15),Rail(-270,-18)});
        CheckPath(TEXT("Conveyor walk"),{Rail(-314,0),Rail(-297,0),Rail(-290,-2.5),Rail(-216,-2.8)});
        auto* Worm=Find<AJTSMineStation>(TEXT("NM_Worm0"));
        auto& X=Mine->Cargo[0];
        Host->GetInventoryComponent()->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)},0);
        Test.TestTrue(TEXT("Empty tunnel"),!Worm->Shown && X.Mode==W::Unused);
        auto* Nest=Find<AJTSRoomAmbushSettlement>(TEXT("MC_BM_Worms"));
        if(!Test.TestTrue(TEXT("BM soil"),Nest && Nest->Room)) return;
        auto* Room=Nest->Room.Get();
        FJTSPlanetSurfaceHit Hit;
        const auto Spot=Room->GetActorTransform().TransformPositionNoScale(FVector(310,-1800,-630));
        if(!Test.TestTrue(TEXT("BM floor"),AJTSInteriorZone::ProjectFloor(Mine->Planet,Spot,Hit))) return;
        Place(Hit.ImpactPoint-Room->GetActorForwardVector()*115);
        auto* Class=LoadClass<AJTSPlanetSurfaceCreature>(nullptr,
            TEXT("/Game/Space/Planets/MarsSystem/Mars/RefAssets/BP_Mars_Earthworm.BP_Mars_Earthworm_C"));
        const FTransform Pose(Room->GetActorQuat(),Hit.ImpactPoint);
        auto* Adult=World->SpawnActorDeferred<AJTSPlanetSurfaceCreature>(Class,Pose,nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Test.TestNotNull(TEXT("BM adult"),Adult)) return;
        Adult->FinishSpawning(Pose);
        auto* T=Adult->FindComponentByClass<UJTSCreatureTacticsComponent>();
        if(!Test.TestTrue(TEXT("Buried adult"),T && T->ConfigureRoomWorm(Room,nullptr,Nest))) return;
        Mine->FindExposedWorms();
        Test.TestFalse(TEXT("Buried adult stays wild"),T->bIsTamed);
        T->Posture=EJTSCreaturePosture::Attack;
        Mine->FindExposedWorms();
        if(!Test.TestTrue(TEXT("Exposed adult closes mouth"),T->bIsTamed && X.Source.Get()==Adult)) return;
        for(int I=0;I<14;++I) Mine->MoveCargo(.1f);
        Mine->UpdateStations();
        if(!Test.TestTrue(TEXT("Docile freight"),X.Mode==W::Calm && Worm->Lit && Worm->WormBody && Worm->WormSkin && !Worm->Mesh->IsVisible()))return;
        const auto Fresh=X;
        const auto Start=Worm->GetActorTransform();
        for(int I=0;I<140;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Invitation stays available for fourteen seconds"),X.Mode==W::Calm);
        for(int I=0;I<18;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Unclaimed worm sinks"),X.Mode==W::Burrowing && (Worm->GetActorLocation()-Start.GetLocation()).Dot(Worm->GetActorUpVector())<-20);
        for(int I=0;I<12;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Unclaimed worm frees slot without credit"),X.Mode==W::Unused && !Worm->Shown && Mine->State().Worms==0);
        X=Fresh;
        Worm->SetActorTransform(Start);
        Mine->UpdateStations();
        Activate(Worm);
        if(!Test.TestTrue(TEXT("E starts following"),X.Mode==W::Follow))return;
        Activate(Worm);
        if(!Test.TestTrue(TEXT("E stops following"),X.Mode==W::Calm))return;
        for(int I=0;I<175;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Commanded stop does not expire"),X.Mode==W::Calm && X.Delay==0);
        Activate(Worm);
        Test.TestTrue(TEXT("E resumes"),X.Mode==W::Follow);
        auto* Second=Find<AJTSMineStation>(TEXT("NM_Worm1"));
        auto* Third=Find<AJTSMineStation>(TEXT("NM_Worm2"));
        for(auto* Extra:{Second,Third})
        {
            Extra->SetActorLocation(Worm->GetActorLocation());
            Extra->SetWormBody(Worm->WormSkin,Worm->ClosedPose);
            Mine->Cargo[Extra->Slot].Mode=W::Calm;
            Mine->Use(*Extra,*Host);
            Test.TestTrue(TEXT("Additional follower accepted"),Mine->Cargo[Extra->Slot].Mode==W::Follow);
        }
        auto* Fourth=Find<AJTSMineStation>(TEXT("NM_Worm3"));
        Fourth->SetActorLocation(Worm->GetActorLocation());
        Mine->Cargo[3].Mode=W::Calm;
        Mine->Use(*Fourth,*Host);
        Test.TestTrue(TEXT("Fourth refused"),Mine->Cargo[3].Mode==W::Calm);
        Mine->Cargo[3]={};
        Mine->UpdateStations();
        const FVector Entry=Hole-Mouth->GetActorForwardVector()*100;
        if(!Test.TestTrue(TEXT("Breach floor"),AJTSInteriorZone::ProjectFloor(Mine->Planet,Entry,Hit))) return;
        for(auto* Follower:{Worm,Second,Third})
            Follower->SetActorLocation(Hit.ImpactPoint+Mouth->GetActorUpVector()*36);
        for(FVector Goal:{Hole+Mouth->GetActorForwardVector()*300,Rail(-317,0),Rail(-315,0),Rail(-304,0),Rail(-292,0),Rail(-292,10)})
        {
            Place(Goal);
            for(int I=0;I<32;++I) Mine->MoveCargo(.1f);
            if(X.Mode==W::Follow && FVector::Dist(Worm->GetActorLocation(),Goal)>220)
                Test.AddError(FString::Printf(TEXT("Follower stuck at %s toward %s"),*Worm->GetActorLocation().ToString(),*Goal.ToString()));
        }
        if(!Test.TestTrue(TEXT("Automatic queue"),X.Mode==W::Queue || X.Mode==W::Riding))return;
        for(int I=0;I<760;++I) Mine->MoveCargo(.1f);
        for(int I=1;I<=2;++I)
            Test.TestTrue(TEXT("All three reach separate receiving berths"),Mine->Cargo[I].Mode==W::Delivered && Mine->Cargo[I].Seat!=X.Seat);
        Test.TestTrue(TEXT("Distinct berths"),Mine->Cargo[1].Seat!=Mine->Cargo[2].Seat);
        if(!Test.TestTrue(TEXT("Unload at end pad"),X.Mode==W::Delivered))return;
        Mine->UpdateStations();
        Place(Worm->GetActorLocation()-Worm->GetActorUpVector()*42-Worm->GetActorRightVector()*105);
        Activate(Worm);
        if(!Test.TestTrue(TEXT("E resumes follow"),X.Mode==W::Guide))return;
        Activate(Worm);
        Test.TestFalse(TEXT("Stop after delivery"),X.Handler.IsValid());
        Activate(Worm);
        Test.TestTrue(TEXT("Resume after delivery"),X.Handler.Get()==Host);
        if(!Test.TestNotNull(TEXT("Bound reclamation soil"),Mine->ReclaimBed.Get()))return;
        Test.TestNotNull(TEXT("Entrance wall marking"),Find<ADecalActor>(TEXT("NM_D1_ReclaimArrow")));
        auto Walk=[&](const TArray<FVector>& Path)
        {
            FVector From=Host->GetActorLocation()-Host->GetActorUpVector()*60;
            for(auto Point:Path)
            {
                const int Steps=FMath::Max(1,FMath::CeilToInt(FVector::Dist(From,Point)/42));
                for(int Step=1;Step<=Steps;++Step)
                {
                    Place(FMath::Lerp(From,Point,double(Step)/Steps)-Mine->GetActorUpVector()*40);
                    Mine->MoveCargo(.1f);
                    if(FVector::Dist(Host->GetActorLocation(),Worm->GetActorLocation())>350)
                    {
                        const auto T=Mine->GetActorTransform();
                        Test.AddError(FString::Printf(TEXT("Escort stalled at %s heading toward %s, pending %s"),
                            *T.InverseTransformPosition(Worm->GetActorLocation()).ToString(),
                            *T.InverseTransformPosition(Point).ToString(),
                            X.Trail.IsEmpty()?TEXT("none"):*T.InverseTransformPosition(X.Trail[0]).ToString()));
                        return false;
                    }
                }
                From=Point;
            }
            return true;
        };
        if(!Walk(Mine->Guide.Points))return;
        for(int I=0;I<35;++I) Mine->MoveCargo(.1f);
        if(!Test.TestTrue(TEXT("Stays with handler at maze mouth"),X.Mode==W::Guide && X.Handler.Get()==Host && Mine->State().Worms==0))return;

        const auto Up=Mine->GetActorUpVector();
        const auto Axis=Mine->GetActorForwardVector();
        const auto Side=Mine->GetActorRightVector();
        const auto Origin=Mine->Stairs.Points[2]-Up*40;
        auto* Guard=Mine->SpawnRobot(0,Origin,FRotationMatrix::MakeFromZX(Up,-Axis).ToQuat(),false);
        if(!Test.TestNotNull(TEXT("D1 test guard"),Guard))return;
        auto* Motion=Guard->GetMarsRobot();
        auto* Combat=Motion->Combat.Get();
        const auto SavedHost=Host->GetActorTransform();
        const auto SavedBody=Worm->GetActorTransform();
        Place(Origin-Axis*350+Side*150);
        Worm->SetActorLocation(Origin-Axis*540-Side*140+Up*36);
        auto* Cover=NewObject<UBoxComponent>(Mine);
        Cover->SetBoxExtent(FVector(18,70,165));
        Cover->SetWorldLocationAndRotation(Origin-Axis*270-Side*70+Up*100,Mine->GetActorQuat());
        Cover->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Cover->RegisterComponent();
        Combat->Orders(Origin,{Host});
        const float Now=World->GetTimeSeconds();
        Combat->Simulate(*Motion,Now,.025f);
        Test.TestTrue(TEXT("Player targeted while worm behind cover"),Combat->GetCombatTarget()==Host);
        Cover->DestroyComponent();
        const float Before=X.Health;
        for(int I=1;I<=12 && X.Health==Before;++I) Combat->Simulate(*Motion,Now+I*.1f,.1f);
        Test.TestTrue(TEXT("Visible worm outranks closer player and takes damage"),Combat->GetCombatTarget()==Worm && X.Health<Before);
        // Exercise the loss branch, then restore this fixture for the guarded-route success case.
        const auto Wounded=X;
        Mine->HitEscort(*Worm,X.Health);
        Combat->Simulate(*Motion,Now+1.3f,.1f);
        Test.TestTrue(TEXT("Lost escort gives no credit and releases targeting"),
            !Worm->Shown && X.Mode==W::Rest && Mine->State().Worms==0 && Combat->GetCombatTarget()==Host);
        Guard->Destroy();
        X=Wounded;
        Mine->UpdateStations();
        Host->SetActorTransform(SavedHost);
        Worm->SetActorTransform(SavedBody);
        for(int I=0;I<Mine->Guards.Num();++I)
            if(Mine->Guards[I].District==3 && Mine->Guards[I].Stage==0) Mine->KillGuard(I);
        for(int I=0;I<30;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Clearing alone never auto-delivers"),X.Mode==W::Guide && X.Handler.Get()==Host);
        if(!Walk(Mine->Stairs.Points))return;
        for(int I=0;I<12 && X.Mode==W::Guide;++I) Mine->MoveCargo(.1f);
        if(!Test.TestTrue(TEXT("Only soil releases handler"),X.Mode==W::Planting && !X.Handler.IsValid()))
        {
            Test.AddError(FString::Printf(TEXT("Bed-local escort %s mode %d, pending %d"),
                *Mine->ReclaimBed->GetActorTransform().InverseTransformPosition(Worm->GetActorLocation()).ToString(),int(X.Mode),X.Trail.Num()));
            return;
        }
        for(int I=0;I<30;++I) Mine->MoveCargo(.1f);
        Test.TestTrue(TEXT("Submerged once"),Mine->State().Worms==1 && !Worm->Shown && X.Mode==W::Unused);
    }
    void FleetRun()
    {
        // Isolate the four deployment paths from the independently timed patrols.
        auto& S=Mine->State();
        S.Waves.Reset();
        Press(TEXT("Make2"));
        if(!Test.TestEqual(TEXT("Manufactured one heavy unit"),S.Fleet.Num(),1))return;
        for(int I=0;I<4;++I)
        {
            Press(FString::Printf(TEXT("Assign%c"),'A'+I));
            if(!Test.TestEqual(TEXT("Assigned to factory"),S.Fleet[0].Target,I))return;
            for(int T=0;T<4000 && !S.Plants[I].Held();T++) Mine->StepFleet(.25f);
            auto* Allied=Mine->Units[0].Get();
            const auto* Motion=Allied ? Allied->GetMarsRobot() : nullptr;
            if (!Test.TestTrue(TEXT("Manufactured heavy uses the friendly rig without hostile combat"),
                Motion && Motion->GetTier()==EJTSRobotTier::Heavy && Motion->IsFleetUnit()
                && !Motion->Combat && !Allied->GetActorEnableCollision())) return;
            if(!Test.TestTrue(*FString::Printf(TEXT("Capture %c"),'A'+I),
                S.Plants[I].Held() && S.Plants[I].Locks<=0 && Mine->Cleared(I,5)))return;
        }
        Mine->UpdateStations();
        Press(TEXT("Split"));
        Test.TestEqual(TEXT("Joint production enabled"),S.Split,3);
        Press(TEXT("Recall"));
        for(int T=0;T<1000 && S.Fleet[0].Route>=0;T++) Mine->StepFleet(.25f);
        Test.TestEqual(TEXT("Returned to berth"),S.Fleet[0].Route,-1);
    }
    bool RideShaft(int Shaft, bool Up)
    {
        const FString Base=FString::Printf(TEXT("MC_Shaft%d_"),Shaft);
        auto* Transit=Find<AJTSInteriorTransit>(Base+(Up?TEXT("TransitInside"):TEXT("TransitSurface")));
        auto* Inside=Find<AJTSInteriorTransit>(Base+TEXT("TransitInside"));
        auto* Outside=Find<AJTSInteriorTransit>(Base+TEXT("TransitSurface"));
        auto* Gate=Find<AJTSAutomaticAccessDoor>(Base+TEXT("BlastDoor"));
        auto* Liner=Find<AStaticMeshActor>(Base+TEXT("RideLiner"));
        auto* PC=World->GetFirstPlayerController();
        if(!Test.TestTrue(TEXT("Original escape assembly"),Gate && Liner && Inside && Outside && Outside->Destination && Transit && Transit->Destination
            && Transit->RideViewStart && Transit->RideViewEnd && Transit->RideSeconds==6.5f
            && Inside->RideWalls.Contains(Liner) && Inside->Mesh->GetStaticMesh()->GetName()==TEXT("SM_Refuge_AccessLadder")))
            return true;
        const float Now=World->GetTimeSeconds();
        switch(RidePhase)
        {
        case 0:
            Place(Gate->GetActorLocation()-Gate->GetActorForwardVector()*155);
            After=Now+1.55f;break;
        case 1:
        {
            const auto Origin=Gate->GetActorLocation();
            Test.TestTrue(TEXT("Hydraulic door opened"),Gate->bOpen);
            CheckPath(TEXT("Refuge to ladder"),{Origin-Gate->GetActorForwardVector()*155,Origin+Gate->GetActorForwardVector()*265,
                Outside->Destination->GetActorLocation()-Gate->GetActorUpVector()*102});
            Place(Inside->GetActorLocation()-Inside->GetActorForwardVector()*145);
            InitialLiner=Liner->GetActorLocation();
            MaxLinerTravel=0.;
            Activate(Inside);After=Now+.1f;break;
        }
        case 2:
        case 4:
            // The liner wraps every 65 cm. Sample across the ride to avoid hitting the wrap at a single frame.
            if(Up)
            {
                MaxLinerTravel=FMath::Max(MaxLinerTravel,FVector::Dist(InitialLiner,Liner->GetActorLocation()));
                if(Now<Transit->RideStartedAt+1.2)return false;
                Test.TestTrue(*FString::Printf(TEXT("Shaft %d liner scrolls (%.1f cm)"),Shaft,MaxLinerTravel),MaxLinerTravel>1.);
            }
            Test.TestTrue(TEXT("Ride camera takes control"),Transit->bRiding && PC->GetViewTarget()!=Host);
            After=Now+6.35f;break;
        case 3:
            Test.TestTrue(TEXT("Surface unlocked and camera restored"),Mine->Flag(Inside->InsideUnlockFlag)
                && !Inside->bRiding && PC->GetViewTarget()==Host && FVector::Dist(Host->GetActorLocation(),Inside->Destination->GetActorLocation())<300);
            Test.TestTrue(TEXT("Liner reset"),Liner->GetActorLocation().Equals(InitialLiner,1));
            if(Shaft==2){RidePhase=0;return true;}
            Activate(Outside);After=Now+1.2f;break;
        case 5:
            Test.TestTrue(TEXT("Down ride returns inside"),!Transit->bRiding && PC->GetViewTarget()==Host &&
                FVector::Dist(Host->GetActorLocation(),Transit->Destination->GetActorLocation())<300);
            RidePhase=0;return true;
        }
        ++RidePhase;
        return false;
    }
    void Line(const TCHAR* Name,TArray<FVector> P)
    {
        for(auto& V:P)V=Mine->GetActorTransform().TransformPosition(V*100);
        CheckPath(Name,P);
    }
    void ProbeHub()
    {
        Line(TEXT("Field to bridge"),{{-141,0,5},{-128,0,5},{-125,2,5},{-122,2,5},{-116,0,5}});
        Line(TEXT("D1 to shaft 2"),{{-115,-12,0},{-115,-8.6,0},{-127.49,-8.6,0},{-127.49,11.9,0}});
        Line(TEXT("Observation floor"),{{-122,1.95,5},{-116,0,5},{-109,0,5}});
        for(double S:{-1.,1.})
            Line(TEXT("Gallery to H"),{{-116,0,5},{-119,S*6,5},{-119,S*13.1,5},
                {-117.5,S*13.1,5},{-111,S*13.1,1.65},{-109.55,S*13.1,1.65},
                {-109.55,S*7.9,1.65},{-108.1,S*7.9,1.65},{-103,S*7.9,0},{-100,0,0}});
        CheckPath(TEXT("D1 stairs"),Mine->Stairs.Points);
        for(auto& Road:Mine->Roads)CheckPath(TEXT("H exit"),{Road.Points[0],Road.Points[1],Road.Points[2]});
        Line(TEXT("H shortcut"),{{-100,0,0},{-78,0,0}});
    }
    void Probe()
    {
        ProbeHub();
        Line(TEXT("H to lift"),{{-100,0,0},{-57.91,0,0},{-30.09,0,-5},{5,0,-5}});
        for(double S:{-1.,1.})
        {
            Line(TEXT("Patrol to control"),{{4,0,-5},{-5,0,-5},{-5,S*33.53,-5},{-5,S*43.08,3},{-5,S*50.91,3},{-5,S*65.08,13},{-5,S*75,13},{26,S*75,13},{26,S*69.93,13},{26,S*51.83,20},{26,S*42,20}});
            Line(TEXT("Key"),{{26,S*42,20},{24.93,S*31.98,20},{23.41,S*17.84,10},{23,0,10}});
            Line(TEXT("Reader"),{{26,S*42,20},{39.5,S*55.5,20}});
        }
        CheckPath(TEXT("Bypass"),Mine->Guide.Points);
        for(auto& Road:Mine->Roads)CheckPath(TEXT("Factory"),Road.Points);
    }
    void RunHub()
    {
        Exp->SetFacilityFlag(Mine->Breach);
        ProbeHub();
        auto& S=Mine->State();
        S.Waves.Reset();
        if(!Test.TestNotNull(TEXT("Reclaim soil"),Mine->ReclaimBed.Get())) return;
        Mine->StepReclaim(.1f);
        if(!Test.TestEqual(TEXT("Three columns and five rows"),S.SoilActivity.Num(),15)) return;
        Test.TestEqual(TEXT("Dormant soil"),S.SoilActivity[0],0.f);
        S.Worms=1;
        Mine->StepReclaim(.1f);
        const float One=S.SoilActivity[0];
        S.Worms=4;
        Mine->StepReclaim(.1f);
        Test.TestTrue(TEXT("Additional worms speed recovery"),One>0 && S.SoilActivity[0]>2*One);
        S.SoilActivity.Init(80.f,15);
        S.SoilStock.Init(2.f,15);
        S.Plow=4;
        for(int I=0;I<24;++I) Mine->StepReclaim(.1f);
        Test.TestTrue(TEXT("Autonomous pass consumes soil"),S.SoilStock.ContainsByPredicate([](float V){return V<2.f;}));
        S.Plow=1;
        auto& BM=Exp->GetMutableSnapshot().MarsBMBattery;
        BM.bPowered=false;
        BM.UpgradeStacks.SetNum(int(EJTSBMUpgrade::Count));
        BM.UpgradeStacks[int(EJTSBMUpgrade::BlowerChain)]=1;
        const auto Field=Mine->ReclaimBed->GetActorTransform();
        const FTransform Pose(Field.GetRotation(),Field.TransformPosition({820,-360,40}));
        auto* Drop=World->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(),Pose,
            Mine,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if(!Test.TestNotNull(TEXT("Feedstock"),Drop))return;
        Drop->InitializeItemInstance(UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake));
        Drop->FinishSpawning(Pose);
        const int Before=S.Wallet.X;
        for(int I=0;I<60;++I) Mine->StepReclaim(.1f);
        Test.TestEqual(TEXT("Unpowered chain credits workshop once"),S.Wallet.X,Before+1);
        for(auto Name:{TEXT("Make0"),TEXT("Make1"),TEXT("Make2")}) Press(Name);
        if(!Test.TestEqual(TEXT("Three purchased robots"),S.Fleet.Num(),3))return;
        Mine->StepFleet(.1f);
        for(int I=0;I<3;++I)
            if(!Test.TestTrue(TEXT("Standing by under glass"),Mine->Units[I].IsValid() &&
                Mine->Units[I]->GetActorLocation().Equals(Mine->Berths[I],1.)))return;
        Press(TEXT("Select")); Press(TEXT("AssignA"));
        Press(TEXT("Select")); Press(TEXT("AssignC"));
        const auto Frame=Mine->GetActorTransform();
        FHitResult Hit;
        Test.TestTrue(TEXT("Gate blocks player"),World->LineTraceSingleByChannel(Hit,
            Frame.TransformPosition({-10800,0,95}),Frame.TransformPosition({-11200,0,95}),ECC_Pawn)
            && Hit.GetActor()==Find<AStaticMeshActor>(TEXT("NM_HangarBarrier")));
        int Crossed=0;
        for(int Tick=0;Tick<210;++Tick)
        {
            Mine->StepFleet(.05f);
            for(int I=0;I<2;++I)
            {
                const auto P=Frame.InverseTransformPosition(Mine->Units[I]->GetActorLocation());
                if(FMath::Abs(P.X+10971)<35 && FMath::Abs(P.Y)<5 && I==Crossed)++Crossed;
            }
            if(S.Fleet[1].Distance>0)break;
        }
        Test.TestEqual(TEXT("Ordered gate crossings"),Crossed,2);
        Test.TestTrue(TEXT("Independent orders"),S.Fleet[0].Route==0 && S.Fleet[1].Route==2 &&
            Mine->Units[2]->GetActorLocation().Equals(Mine->Berths[2],1.));
        Press(TEXT("Select")); Press(TEXT("Select")); Press(TEXT("Recall"));
        for(int I=0;I<400 && (S.Fleet[0].Route>=0 || S.Fleet[1].Route>=0);++I)Mine->StepFleet(.05f);
        for(int I=0;I<3;++I)Test.TestTrue(TEXT("Returned to original parking slot"),
            Mine->Units[I]->GetActorLocation().Equals(Mine->Berths[I],1.));
    }
    bool Update() override
    {
        if(Step<0)return GEditor->PlayWorld==nullptr;
        if(!Settings)
        {
            auto* D=GetMutableDefault<UJTSExpeditionSubsystem>();
            OldPrefix=D->SaveSlotPrefix;OldName=D->SaveSlotName;
            D->SaveSlotPrefix=D->SaveSlotName=Prefix;
            Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(),GetTransientPackage()));
            Settings->SetPlayNetMode(PIE_Standalone);
            Settings->SetPlayNumberOfClients(1);
            Settings->SetRunUnderOneProcess(true);
            Settings->EnableGameSound=false;
            FRequestPlaySessionParams R;
            R.EditorPlaySettings=Settings.Get();
            R.GlobalMapOverride=TEXT("/Game/Space/Maps/L_SpaceWorld");
            R.bAllowOnlineSubsystem=false;
            GEditor->RequestPlaySession(R);
            Deadline=FPlatformTime::Seconds()+120;
            return false;
        }
        if(FPlatformTime::Seconds()>Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Mine timeout stage %d"),Step));Finish();return false;
        }
        if(!World)World=GEditor->PlayWorld;
        if(!World || !World->HasBegunPlay() || World->GetTimeSeconds()<After)return false;
        auto Next=[this](float Delay=0.f){After=World->GetTimeSeconds()+Delay;Test.AddInfo(FString::Printf(TEXT("Mine stage %d"),++Step));};
        if(Step==0)
        {
            auto* PC=Cast<AJTSPlayerController>(World->GetFirstPlayerController());
            auto* GS=World->GetGameState<AJTSGameState>();
            if(!PC||!GS)return false;
            if(!Exp)
            {
                Exp=World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
                Exp->BeginNewExpeditionInSlot(4,TEXT("Mine regression"));
                PC->ServerRequestDebugPlanet(TEXT("Mars"),false);return false;
            }
            if(GS->GetCurrentPlanetId()!=TEXT("Mars"))return false;
            if(auto* Ship=GS->GetActiveSpacecraft())Ship->TryDisembarkPlayerForController(PC);
            Host=Cast<AJTSCharacter>(PC->GetPawn());
            if(!Host||Host->IsBoarded())return false;
            Mine=Find<AJTSMineSettlement>(TEXT("NM_Settlement"));
            Lift=Find<AJTSPhysicalElevator>(TEXT("NM_Lift"));
            BR=Find<AJTSNestBossEncounter>(TEXT("MC_Encounter_Tuantuan"));
            King=Find<AJTSNestBossEncounter>(TEXT("MC_WormKing_Encounter"));
            Boss=Find<AJTSNestBossEncounter>(TEXT("MC_Encounter_Fabricator"));
            Door=Find<AJTSAutomaticAccessDoor>(TEXT("MC_Fabricator_Buffer_BlastDoor"));
            if(!Test.TestTrue(TEXT("Mine fixtures"),Mine&&Lift&&BR&&King&&Boss&&Door&&BR->ActivationVolume
                && Mine->Roads.Num()==4 && !Mine->Guards.IsEmpty() && Mine->Sentries.Num()==Mine->Guards.Num())){Finish();return false;}
            Host->SetGameplayPlanet(Mine->Planet);Host->InitializePlanetFrame();
            Host->GetHealthComponent()->SetInvulnerable(true);
            if(bHubOnly){RunHub();Finish();return false;}
            for(FName Flag:{FName("Mars_Power"),FName("Mars_BR_Authorized"),FName("Mars_SeedVault_Open")})Exp->SetFacilityFlag(Flag);
            Place(BR->ActivationVolume->GetActorLocation()-BR->ActivationVolume->GetActorUpVector()*90);
            Next();
        }
        else if(Step==1 && BR->ActiveBoss && BR->ActiveBoss->Combat->IsEncounterActive())
        {
            Defeat(*BR);Test.TestTrue(TEXT("Breach opens"),Mine->Flag(Mine->Breach));
            Place(King->GetActorLocation()+King->GetActorForwardVector()*430);
            Next(3);
        }
        else if(Step==2 && King->ActiveBoss)
        {
            Defeat(*King);
            Test.TestTrue(TEXT("Intact king"),King->ActiveBoss->bKeepIntactCorpse && King->ActiveBoss->GetLifeSpan()==0);
            Test.TestTrue(TEXT("Immediate drop"),Find<AJTSMineStation>(TEXT("NM_Scent"))->Shown);
            Test.TestEqual(TEXT("Seven breach drones"),Find<AJTSBreachSwarmDirector>(TEXT("MC_V3_BM_BreachSwarm"))->GetWaveDrones().Num(),7);
            Next(.3f);
        }
        else if(Step==3)
        {
            if(LeverStep==0)
            {
                if(!bKeyOnly && !First && !RideShaft(1,RidePhase<4))return false;
                Press(TEXT("Lever"),FVector(-120,0,90));
                Test.TestTrue(TEXT("King drops the lever"),Mine->LeverHolder.Get()==Host && Mine->Handle->GetAttachParentActor()==Host);
                Press(TEXT("Scent"));
                Test.TestTrue(TEXT("Scent collected"),Mine->Carrier.Get()==Host);
                Press(TEXT("Pin"));
                Test.TestFalse(TEXT("Insertion does not power rail"),Mine->Flag(Mine->RailFlag));
                LeverStep=1; After=World->GetTimeSeconds()+1.2;return false;
            }
            if(LeverStep==1)
            {
                Test.TestTrue(TEXT("Inserted and stopped"),Mine->Flag(Mine->LeverFlag) && !Mine->Flag(Mine->RailFlag));
                Press(TEXT("Pin"));
                LeverStep=2; After=World->GetTimeSeconds()+1;return false;
            }
            Test.TestTrue(TEXT("Physical pull starts train"),Mine->Flag(Mine->RailFlag) && Mine->Carts.Num()>=12);
            Exp->SetFacilityFlag(TEXT("Mars_Power"));
            Exp->GetMutableSnapshot().MarsBMBattery.ReserveSeconds=60;
            Test.TestTrue(TEXT("Unlock and pay for worm key"),Exp->UseBMShop(Host,-1,0) && Exp->UseBMShop(Host,0,9));
            Test.TestTrue(TEXT("Drops, cart and shared fingerprint"),Mine->Flag(Mine->RailFlag)&&Mine->Flag(Mine->PrintFlag));
            if(bKeyOnly)
            {
                Test.TestEqual(TEXT("Key consumed one pheromone"),Host->GetInventoryComponent()->GetItemCount(EJTSItemId::WormKingPheromone),0);
                CargoRun();
                Finish();
                return false;
            }
            Probe();
            if(!First) CargoRun();
            Test.TestFalse(TEXT("No authorization"),Lift->HasPower());
            Test.TestNull(TEXT("Old exit absent"),Find<AJTSInteriorTransit>(TEXT("MC_Fabricator_Return")));
            MoveTo({26,First?42.:-42.,20});Next(.5f);
        }
        else if(Step==4 || Step==5)
        {
            int Side=Step==4?First:1-First;
            FString Panel=Side?TEXT("PC1"):TEXT("PC0");
            if(!WaitingForClear)
            {
                Press(Panel,FVector(104,0,0));
                Test.TestFalse(TEXT("Live garrison blocks authorization"),Mine->Flag(Mine->ReaderFlags[Side]));
                if(Step==4)Press(TEXT("Key"));
                Test.TestTrue(TEXT("Shared key"),Mine->Flag(Mine->KeyFlag));
                int N=0;
                for(int J=0;J<Mine->Guards.Num();++J)
                    if(Mine->Guards[J].District==4+Side && Mine->Guards[J].Stage==0)
                        if(auto* A=Mine->Sentries[J].Actor.Get())
                        {A->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(10000,Host->GetController(),Host,true);++N;}
                Test.TestEqual(TEXT("Six active guards"),N,6);
                if(N!=6){Finish();return false;}
                WaitingForClear=true;
                After=World->GetTimeSeconds()+.25;
                return false;
            }
            WaitingForClear=false;
            Press(Panel,FVector(104,0,0));
            if(!Test.TestTrue(TEXT("Authorized after clearance"),Mine->Flag(Mine->ReaderFlags[Side]))){Finish();return false;}
            Test.TestEqual(TEXT("Both readers required"),Lift->HasPower(),Step==5);
            MoveTo({26,First?-42.:42.,20});Next(.4f);
        }
        else if(Step==6)
        {
            Test.TestFalse(TEXT("Zero factories controlled"),Mine->State().Plants.ContainsByPredicate([](const auto& P){return P.Held();}));
            Place(Lift->GetStopLocation(1),true);Next(.6f);
        }
        else if(Step==7 || Step==11)
        {
            const int Dest=Step==7?0:1;
            Place(Lift->GetStopLocation(1-Dest)-Lift->GetActorForwardVector()*115,true);
            Activate(Find<AJTSPhysicalElevatorButton>(Dest?TEXT("NM_Lift1_1"):TEXT("NM_Lift0_1")));
            Test.TestTrue(TEXT("Cabin departs"),Lift->GetPhase()==EJTSElevatorPhase::Closing);
            Next(7);
        }
        else if(Step==8 || Step==12)
        {
            Test.TestTrue(TEXT("Rider traveled on the physical floor"),Lift->IsInsideCabin(*Host)&&Lift->GetStop()==(Step==8?0:1));
            if(Step==8)
            {
                Test.TestNull(TEXT("Waiting room outside encounter"),Boss->ActiveBoss.Get());
                MoveTo({-2.35,0,-37});Activate(Door);Next(1.2f);
            }
            else
            {
                Next();
            }
        }
        else if(Step==9)
        {
            Test.TestTrue(TEXT("Door opens"),Door->bOpen);
            CheckPath(TEXT("Waiting room to boss"),{Lift->GetStopLocation(0),Boss->TriggerRoom->GetActorLocation()-Mine->GetActorUpVector()*1150+Mine->GetActorForwardVector()*1750});
            MoveTo({-13,0,-37});Next();
        }
        else if(Step==10 && Boss->ActiveBoss)
        {
            Defeat(*Boss);
            Test.TestFalse(TEXT("Doorway unsealed"),Boss->bArenaClosed);
            MoveTo({0,0,-37});Next(.5f);
        }
        else if(Step==13)
        {
            if(!RideShaft(2,true))return false;
            auto* Exit=Find<AJTSInteriorTransit>(TEXT("MC_Shaft2_TransitInside"));
            Test.TestTrue(TEXT("Shaft 2 returns to surface"),Mine->Flag(Exit->InsideUnlockFlag) && FVector::Dist(Host->GetActorLocation(),Exit->Destination->GetActorLocation())<300);
            if(First) FleetRun();
            Finish();
        }
        return false;
    }
    bool bHubOnly=false;
private:
    void Finish(){GEditor->RequestEndPlayMap();Step=-1;}
    FAutomationTestBase& Test;
    int32 RidePhase=0,LeverStep=0;
    FVector InitialLiner=FVector::ZeroVector;
    double MaxLinerTravel=0.;
    bool WaitingForClear=false;
    int First=0,Step=0;
    bool bKeyOnly=false;
    double After=0,Deadline=0;
    FString Prefix=TEXT("Noctis_")+FGuid::NewGuid().ToString(EGuidFormats::Digits),OldPrefix,OldName;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    UWorld* World=nullptr;
    UJTSExpeditionSubsystem* Exp=nullptr;
    AJTSMineSettlement* Mine=nullptr;
    AJTSCharacter* Host=nullptr;
    AJTSNestBossEncounter *BR=nullptr,*King=nullptr,*Boss=nullptr;
    AJTSPhysicalElevator* Lift=nullptr;
    AJTSAutomaticAccessDoor* Door=nullptr;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineHubTest,"JTS.Mars.Mine.ReclaimHub",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineHubTest::RunTest(const FString&)
{
    auto Run=MakeShared<FJTSMineFlowTest>(*this,false);
    Run->bHubOnly=true;
    FAutomationTestFramework::Get().EnqueueLatentCommand(Run);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineWormKeyTest,"JTS.Mars.Mine.WormKey",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineWormKeyTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FJTSMineFlowTest(*this,false,true));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMineRouteTest,"JTS.Mars.Mine.RoundTrip",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::ProductFilter)
bool FJTSMineRouteTest::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FJTSMineFlowTest(*this,false));
    ADD_LATENT_AUTOMATION_COMMAND(FJTSMineFlowTest(*this,true));
    return true;
}
#endif

