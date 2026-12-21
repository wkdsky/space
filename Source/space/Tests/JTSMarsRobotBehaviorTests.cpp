#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/BoxComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/WorldSettings.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

namespace
{
    constexpr auto MarsRobotFlags=EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter;
    using ETier=EJTSRobotTier;
    using EMove=EJTSRobotAction;
    using EPhase=EJTSRobotPhase;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsRobotGaitTest,"JTS.Mars.Robot.GaitAndIK",MarsRobotFlags)
bool FJTSMarsRobotGaitTest::RunTest(const FString&)
{
    const auto& P=*GetDefault<UJTSMarsRobotProfile>();
    const float Limits[]={25,10,5}, Heights[]={15,30,45}, Speeds[]={472.5f,331.5f,205};
    for (int32 T=0;T<3;++T)
    {
        const auto Tier=ETier(T);
        const auto& G=P.Gait(Tier);
        TestEqual(TEXT("Nominal speed"),G.TravelSpeed(),Speeds[T]);
        TestEqual(TEXT("Swing clearance"),G.Lift,Heights[T]);
        bool bValid=true;
        for (int32 Frame=0;Frame<1024;++Frame)
        {
            const float Cycle=Frame/1024.f;
            int32 Support=0;
            for (int32 Leg=0;Leg<4;++Leg)
                Support+=JTSRobot::Swing(Tier,Leg,Cycle)<0;
            bValid&=Support==(T==2 ? 3 : 2);
            for (float Rise : {-21.f,21.f})
            {
                const float Slope=FMath::RadiansToDegrees(FMath::Atan2(Rise,P.TreadDepth));
                const auto Tilt=JTSRobot::Tilt(Tier,G,Slope,Cycle,1,1);
                bValid&=!Tilt.ContainsNaN() && FMath::Abs(Tilt.Pitch)<=Limits[T];
                const float Height=JTSRobot::ChassisHeight(G,Slope,0,-10);
                bValid&=Height==(T==2 && Rise>0 ? 35 : 0);
            }
        }
        TestTrue(TEXT("Every phase maintains support and pitch limit on 21cm risers"),bValid);
    }
    TestEqual(TEXT("Diagonal left front"),JTSRobot::PhaseOffset(ETier::Light,0),0.f);
    TestEqual(TEXT("Diagonal right rear"),JTSRobot::PhaseOffset(ETier::Light,3),0.f);
    TestEqual(TEXT("Other diagonal"),JTSRobot::PhaseOffset(ETier::Medium,2),.5f);
    TestEqual(TEXT("Stable order heavy"),JTSRobot::PhaseOffset(ETier::Heavy,1),.5f);
    TestEqual(TEXT("Heavy rear left last"),JTSRobot::PhaseOffset(ETier::Heavy,2),.75f);
    TestEqual(TEXT("Light two treads"),JTSRobot::StepsAhead(ETier::Light,1),2);
    TestEqual(TEXT("Medium one tread"),JTSRobot::StepsAhead(ETier::Medium,1),1);
    TestEqual(TEXT("Heavy three treads"),JTSRobot::StepsAhead(ETier::Heavy,1),3);
    TestEqual(TEXT("Medium leans on acceleration"),JTSRobot::Tilt(ETier::Medium,P.Medium,0,0,1,1).Pitch,-7.);
    TestEqual(TEXT("Rig foot mapping"),JTSRobot::LegBone(3,TEXT("Foot")),FName(TEXT("J_Leg_BR_Foot")));
    // Heavy FL measurements in cm, including degenerate and unreachable contacts.
    const FVector Hip(8.446,-10.219,47.44),Pole(14.7,-18.1,-2.65);
    for (const auto& Goal : {Hip,FVector(24,-29,7.05),FVector(24,-29,28.05),FVector(-300,12,-65)})
    {
        auto Sol=JTSRobot::Solve(Hip,Pole,Goal,23.46065,37.76034);
        TestTrue(TEXT("Finite rigid transforms"),!Sol.Knee.ContainsNaN() && !Sol.End.ContainsNaN()
            && FMath::IsNearlyEqual((Sol.Knee-Hip).Size(),23.46065,.001)
            && FMath::IsNearlyEqual((Sol.End-Sol.Knee).Size(),37.76034,.001));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsRobotDecisionTest,"JTS.Mars.Robot.RangeAndCombo",MarsRobotFlags)
bool FJTSMarsRobotDecisionTest::RunTest(const FString&)
{
    const auto& P=*GetDefault<UJTSMarsRobotProfile>();
    FJTSRobotState S;
    auto Decide=[&](ETier Tier,float Time,float D,bool Rear=false,bool Blind=false,float Strafe=0)
    {S.Decide(P,Tier,Time,D,Rear,Blind,3,Strafe);return S.Action;};
    Decide(ETier::Light,0,600);
    TestFalse(TEXT("At 6m"),S.bRetreat);
    Decide(ETier::Light,.1f,599);
    TestTrue(TEXT("Inside 6m"),S.bRetreat);
    Decide(ETier::Light,.2f,1000);
    TestTrue(TEXT("Hold all the way to 10m"),S.bRetreat);
    Decide(ETier::Light,.3f,1001);
    TestFalse(TEXT("Release above 10m"),S.bRetreat);
    TestEqual(TEXT("Not trapped"),Decide(ETier::Light,1,190),EMove::Ranged);
    TestEqual(TEXT("Poke exclusive threshold"),Decide(ETier::Light,2,220,true),EMove::Ranged);
    TestEqual(TEXT("Trapped"),Decide(ETier::Light,3,219,true),EMove::Poke);
    S={};
    TestEqual(TEXT("225cm exclusive"),Decide(ETier::Medium,0,225),EMove::Ranged);
    TestEqual(TEXT("Begin flip"),Decide(ETier::Medium,0,224),EMove::Sweep);
    TestEqual(TEXT("Hold through recovery"),Decide(ETier::Medium,1.24f,300),EMove::Sweep);
    TestEqual(TEXT("Reverse inside 195"),Decide(ETier::Medium,1.26f,194),EMove::Reverse);
    TestEqual(TEXT("Only two"),Decide(ETier::Medium,2.07f,300),EMove::Ranged);
    TestTrue(TEXT("Keep blade"),S.bBlade);
    TestEqual(TEXT("No stow yet"),Decide(ETier::Medium,2.1f,420),EMove::Ranged);
    TestEqual(TEXT("Flip back"),Decide(ETier::Medium,2.2f,421),EMove::Stow);
    Decide(ETier::Medium,2.7f,900);
    TestFalse(TEXT("Gun restored"),S.bBlade);
    TestTrue(TEXT("Missed frame sweep covers interval"),JTSRobot::InSweep(0,75,-75,12));
    TestFalse(TEXT("Sweep excludes back"),JTSRobot::InSweep(-135,-75,75,12));
    S={};
    Decide(ETier::Medium,0,200);
    TestEqual(TEXT("No combo at 195 cm"),Decide(ETier::Medium,1.26f,195),EMove::Ranged);
    S={};
    TestEqual(TEXT("Rail outside 600"),Decide(ETier::Heavy,0,601),EMove::Ranged);
    TestEqual(TEXT("Draw at 600"),Decide(ETier::Heavy,0,600),EMove::DrawHammer);
    TestEqual(TEXT("Finish flipping before melee"),Decide(ETier::Heavy,.55f,180),EMove::DrawHammer);
    TestEqual(TEXT("Hold at 850"),Decide(ETier::Heavy,.58f,850),EMove::HammerIdle);
    TestTrue(TEXT("Can pursue with hammer"),S.bHammer && S.CanMove());
    TestEqual(TEXT("No stow on occlusion"),Decide(ETier::Heavy,.8f,BIG_NUMBER),EMove::HammerIdle);
    TestEqual(TEXT("Stow beyond 850"),Decide(ETier::Heavy,1,851),EMove::StowHammer);
    TestTrue(TEXT("Rails not yet ready"),S.bHammer && !S.CanMove());
    TestEqual(TEXT("Rails restored"),Decide(ETier::Heavy,1.58f,900),EMove::Ranged);
    TestFalse(TEXT("Latch cleared"),S.bHammer);
    auto Held=[&](float D,bool Blind=false,float Speed=0)
    {
        S={};
        Decide(ETier::Heavy,0,D);
        return Decide(ETier::Heavy,.58f,D,false,Blind,Speed);
    };
    TestEqual(TEXT("Hammer chase"),Held(551),EMove::HammerIdle);
    TestEqual(TEXT("Outer slam"),Held(550),EMove::Slam);
    TestEqual(TEXT("Kick near"),Held(249),EMove::Kick);
    TestEqual(TEXT("Blind spot"),Held(280,true),EMove::Kick);
    TestEqual(TEXT("Nearest leg"),S.Leg,uint8(3));
    TestEqual(TEXT("Kick returns to hammer"),Decide(ETier::Heavy,1.8f,300),EMove::HammerIdle);
    TestEqual(TEXT("Near swing"),Held(250),EMove::HammerSwing);
    TestEqual(TEXT("Outside swing"),Held(421,false,300),EMove::Slam);
    TestEqual(TEXT("Lateral target at arc edge"),Held(420,false,-180),EMove::HammerSwing);
    TestEqual(TEXT("Ready after swing"),Decide(ETier::Heavy,1.94f,390),EMove::HammerIdle);
    TestEqual(TEXT("Pause without firing"),Decide(ETier::Heavy,2,390),EMove::HammerIdle);
    TestEqual(TEXT("Alternate to slam"),Decide(ETier::Heavy,2.15f,390),EMove::Slam);
    TestEqual(TEXT("Slam keeps hammer"),Decide(ETier::Heavy,4.16f,390),EMove::HammerIdle);
    TestEqual(TEXT("Alternate back to swing"),Decide(ETier::Heavy,4.37f,390),EMove::HammerSwing);
    TestTrue(TEXT("Persistent hammer"),S.bHammer);
    Held(400);
    Decide(ETier::Heavy,2.6f,580);
    TestEqual(TEXT("Close in after shock knockback"),Decide(ETier::Heavy,3,515),EMove::HammerIdle);
    TestEqual(TEXT("Aim to close to the swing radius"),S.HammerApproachRange(P,3),420.f);
    TestEqual(TEXT("Resume slam if unable to close"),Decide(ETier::Heavy,4,515),EMove::Slam);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsRobotAttackTest,"JTS.Mars.Robot.TimingsAndImpulse",MarsRobotFlags)
bool FJTSMarsRobotAttackTest::RunTest(const FString&)
{
    const auto& P=*GetDefault<UJTSMarsRobotProfile>();
    auto Check=[&](EMove Action,float Wind,float Active,float Recovery,float Throw)
    {
        const auto Move=P.Strike(Action);
        TestEqual(TEXT("Windup"),Move.Windup,Wind);
        TestEqual(TEXT("Active"),Move.Active,Active);
        TestEqual(TEXT("Recovery"),Move.Recovery,Recovery);
        TestEqual(TEXT("Throw distance"),Move.KnockbackCm,Throw);
        if (Wind>0) TestEqual(TEXT("Telegraph"),Move.Phase(Wind-.001f),EPhase::Windup);
        TestEqual(TEXT("Strike"),Move.Phase(Wind),EPhase::Active);
        TestEqual(TEXT("Punish window"),Move.Phase(Wind+Active),EPhase::Recovery);
        TestEqual(TEXT("Ready"),Move.Phase(Wind+Active+Recovery),EPhase::Ready);
        if (Throw>0)
        {
            const FVector Up=FVector(1,-2,3).GetSafeNormal();
            const FVector V=JTSRobot::Launch(FVector::RightVector,Up,-371,Throw);
            const double T=2*V.Dot(Up)/371;
            TestTrue(TEXT("Ballistic range in arbitrary gravity"),T>0 && FMath::IsNearlyEqual(FVector::VectorPlaneProject(V,Up).Size()*T,double(Throw),.01));
        }
        FJTSRobotState State;
        State.Action=Action;
        bool bSafe=true;
        for (int32 Frame=0;Frame<=200;++Frame)
        {
            const auto Pose=FJTSRobotWeaponPose::Sample(P,State,Frame*.01f);
            bSafe&=FMath::IsFinite(Pose.Flip+Pose.Sweep+Pose.LegReach+Pose.LegRaise+Pose.Extension+Pose.Slide+Pose.Crouch);
            const float Bit=23.6f-P.DrillBelowPivot;
            for (float Obstacle : {0.f,21.f,42.f})
                bSafe&=Bit+JTSRobot::ChassisHeight(P.Heavy,0,Pose.Crouch,Obstacle+2-Bit)>=Obstacle+1.99f;
        }
        TestTrue(TEXT("All samples finite and drill above floor"),bSafe);
    };
    Check(EMove::Poke,.25f,.15f,.30f,105);
    Check(EMove::Sweep,.45f,.25f,.55f,0);
    Check(EMove::Reverse,0,.25f,.55f,0);
    Check(EMove::Slam,.90f,.25f,.85f,180);
    Check(EMove::HammerSwing,.55f,.25f,.55f,390);
    Check(EMove::Kick,.50f,.20f,.50f,550);
    FJTSRobotState S;
    S.Action=EMove::Sweep;
    const auto Start=FJTSRobotWeaponPose::Sample(P,S,.45f);
    const auto End=FJTSRobotWeaponPose::Sample(P,S,.70f);
    TestEqual(TEXT("Flip"),Start.Flip,180.f);
    TestTrue(TEXT("150 degree rail"),FMath::IsNearlyEqual(End.Sweep-Start.Sweep,150.f,.01f));
    const auto Quarter=FJTSRobotWeaponPose::Sample(P,S,P.Sweep.Windup+.25f*P.Sweep.Active);
    TestTrue(TEXT("Blade accelerates through the attack using the hit clock"),
        Quarter.Sweep<Start.Sweep+P.SweepDegrees*.25f &&
        FMath::IsNearlyEqual(Quarter.Sweep,P.SweepDegrees*(JTSRobot::SweepProgress(.25f)-.5f),.001f));
    TestEqual(TEXT("Swing inner clearance"),P.HammerSwingMin,220.f);
    TestEqual(TEXT("Swing outer limit"),P.HammerSwingRange,420.f);
    TestEqual(TEXT("Swing degrees"),P.HammerDegrees,135.f);
    for (auto Flip:{EMove::DrawHammer,EMove::StowHammer})
    {
        S.Action=Flip;
        TestEqual(TEXT("Flip duration"),P.Strike(Flip).Duration(),.575f);
        TestTrue(TEXT("Slide clears rotor"),FJTSRobotWeaponPose::Sample(P,S,.2875f).Slide==P.Heavy.SlideCm);
        TestTrue(TEXT("Half flip"),FMath::IsNearlyEqual(FJTSRobotWeaponPose::Sample(P,S,.2875f).Flip,90.f,.01f));
    }
    S.bBlade=false;
    S.bHammer=true;
    for (auto Move:{EMove::HammerIdle,EMove::HammerSwing,EMove::Kick,EMove::Slam})
    {
        S.Action=Move;
        const auto Rest=FJTSRobotWeaponPose::Sample(P,S,P.Strike(Move).Duration()+.01f);
        TestTrue(TEXT("Finish in hammer stance"),Rest.Flip==180 && Rest.Extension==0 && Rest.Slide==0 && Rest.Sweep==0);
    }
    S.Action=EMove::HammerSwing;
    const auto Back=FJTSRobotWeaponPose::Sample(P,S,.55f),Follow=FJTSRobotWeaponPose::Sample(P,S,.8f);
    TestTrue(TEXT("Ring counter wind, horizontal arc and sleeves"),Back.Sweep<-90 && Follow.Sweep>0 &&
        Back.Flip>=170 && Follow.Flip<=190 && Back.Extension>0 && Back.Extension<P.HammerStroke &&
        FMath::IsNearlyEqual(Follow.Sweep-Back.Sweep,135.f,.5f));
    S.Action=EMove::Slam;
    TestTrue(TEXT("Raise above head without redrawing"),FJTSRobotWeaponPose::Sample(P,S,.9f).Flip<120);
    const auto Strike=FJTSRobotWeaponPose::Sample(P,S,1.1f);
    TestTrue(TEXT("Full hammer stroke at contact"),Strike.Flip==257 && Strike.Crouch==P.HammerDrop && Strike.Extension==P.HammerStroke);
    TestTrue(TEXT("Shockwave radius"),FMath::IsNearlyEqual(JTSRobot::ShockReach(P,1.15f),550.f,.001f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsRobotDeckTest,"JTS.Mars.Robot.DeckAndServerCombat",MarsRobotFlags)
bool FJTSMarsRobotDeckTest::RunTest(const FString&)
{
    struct FDeckWorld
    {
        UWorld* World;
        const uint64 OriginalFrame=GFrameCounter;
        FDeckWorld()
        {
            auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(true)
                .CreateNavigation(false).CreateAISystem(false).ShouldSimulatePhysics(false);
            World=UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,true,ERHIFeatureLevel::Num,&Init);
            GEngine->CreateNewWorldContext(EWorldType::Game).SetCurrentWorld(World);
            World->SetGameInstance(NewObject<UGameInstance>(GEngine));
            World->InitializeActorsForPlay(FURL());
        }
        ~FDeckWorld()
        {
            World->EndPlay(EEndPlayReason::Quit);
            World->DestroyWorld(false);
            GEngine->DestroyWorldContext(World);
            GFrameCounter=OriginalFrame;
        }
        void Tick(int32 Frames)
        {
            for (int32 I=0;I<Frames;++I) { ++GFrameCounter; World->Tick(LEVELTICK_All,.02f); }
        }
    } Scope;
    auto* W=Scope.World;
    auto* Planet=W->SpawnActor<AJTSPlanetAnchor>(FVector(-40000,0,0),FRotator::ZeroRotator);
    auto* Zone=W->SpawnActor<AJTSInteriorZone>();
    Zone->Planet=Planet;
    Zone->bUseDeckGravity=true;
    Zone->Bounds->SetBoxExtent(FVector(3000));
    for (int I=-4;I<=8;++I)
    {
        auto* Tile=W->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(Tile);
        Tile->SetRootComponent(Box);
        Box->SetBoxExtent(FVector(12.5,500,10));
        Box->SetCollisionObjectType(ECC_WorldStatic);
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->SetWorldLocation(FVector(25*I,0,FMath::Clamp(I,0,4)*21-10));
        Box->RegisterComponent();
        Zone->FloorActors.Add(Tile);
    }
    W->BeginPlay();
    W->GetWorldSettings()->NotifyBeginPlay();
    TestTrue(TEXT("Deck normal overrides radial gravity"),AJTSInteriorZone::GetGameplayUp(*Planet,FVector::ZeroVector).Equals(FVector::UpVector));
    auto* Mine=W->SpawnActor<AJTSMineSettlement>();
    Mine->Planet=Planet;
    Mine->Models.SetNum(3);
    for (int32 I=0;I<3;++I)
    {
        auto* Player=W->SpawnActor<AJTSCharacter>(FVector(0,I==1 ? 190 : 350,88),FRotator::ZeroRotator);
        if (!TestNotNull(TEXT("Target pawn"),Player)) return false;
        Player->SetGameplayPlanet(Planet);
        Player->GetCharacterMovement()->SetComponentTickEnabled(false);
        Player->SetActorTickEnabled(false);
        Mine->Players={Player};
        FJTSMineSentry Unit;
        float HP=88;
        Mine->Defend(Unit,FVector::ZeroVector,HP,I);
        auto* Bot=Unit.Actor.Get();
        if (!TestNotNull(TEXT("Mine spawned a surface creature"),Bot)) return false;
        auto* Motion=Bot->GetMarsRobot();
        if (!TestTrue(TEXT("Replicated motion installed"),Motion && Bot->GetMarsRobot()==Motion && Motion->GetIsReplicated() && Motion->Combat)) return false;
        const auto& Setup=Motion->Setup;
        TestEqual(TEXT("Mine model chooses robot tier"),Motion->GetTier(),ETier(I));
        Motion->Combat->Orders(FVector(100,0,84),{});
        const FVector FirstHeading=Bot->GetActorForwardVector();
        Scope.Tick(1);
        const double FirstSpeed=Bot->GetVelocity().Size2D();
        const double FirstTurn=FMath::RadiansToDegrees(FMath::Acos(FirstHeading.Dot(Bot->GetActorForwardVector())));
        const auto& Drive=Setup.Config().Gait(Setup.Tier);
        TestTrue(TEXT("First frame ramps speed and bounds yaw"),FirstSpeed>0 && FirstSpeed<Drive.TravelSpeed()*.1f &&
            FirstTurn>0 && FirstTurn<=Drive.TurnDegreesPerSecond*.02+.01);
        Scope.Tick(109);
        TestTrue(*FString::Printf(TEXT("Tier %d climbed to %s"),I,*Bot->GetActorLocation().ToString()),Bot->GetActorLocation().Z>83);
        Mine->Defend(Unit,FVector::ZeroVector,HP,I);
        TestTrue(TEXT("Fresh orders do not teleport the guard back to post"),Bot->GetActorLocation().Z>83);
        Motion->Combat->Orders(FVector::ZeroVector,{});
        Scope.Tick(165);
        TestTrue(*FString::Printf(TEXT("Tier %d returned to %s"),I,*Bot->GetActorLocation().ToString()),Bot->GetActorLocation().Size()<5);
        // Exercise the same component-space evaluator used by the mesh. Mirror
        // the measured FL pivots to isolate IK from model import and rendering.
        const auto& P=Setup.Config();
        const auto& G=P.Gait(Setup.Tier);
        const FTransform Frame=G.RigTransform*Bot->GetActorTransform();
        auto Joint=[&](FName Name,FVector Position)
        {
            const int32 Index=Motion->Rest.Add(FTransform(Position));
            Motion->Indices.Add(Name,Index);
            return Index;
        };
        const FVector Hips[]={{9.3,-9.5,49},{12.77,-12.62,48.18},{8.446,-10.219,47.44}};
        const FVector Knees[]={{31.1,-44.67,49},{32.95,-33.63,48.18},{23.17,-28.29,44.79}};
        const FVector Tips[]={{32.64,-44.79,0},{33.13,-33.81,0},{24.21,-29.61,0}};
        Joint(TEXT("J_Root"),FVector::ZeroVector);
        Motion->BodyIndex=Joint(TEXT("J_Chassis"),FVector(0,0,Hips[I].Z));
        Joint(TEXT("J_RingRail"),FVector(0,0,61));
        Joint(TEXT("J_BellyPod"),FVector(0,0,33));
        Joint(TEXT("J_HoverCore"),FVector(0,0,84));
        if (I==0) Joint(TEXT("J_Weapon_FrontGun"),FVector(0,0,59));
        if (I!=0)
        {
            const FVector Bearing(0,I==1 ? -25.8 : 25.8,71.5);
            for (const TCHAR* Name : {TEXT("J_Outer_slide"),TEXT("J_Inner_slide"),TEXT("J_Axle"),TEXT("J_Pitch")})
                Joint(Name,Bearing);
            if (I==1)
            {
                Joint(TEXT("J_RingCarriage"),FVector(0,0,61));
                Joint(TEXT("J_FixedLaser"),FVector(0,24,71));
            }
            else
            {
                Joint(TEXT("J_CrystalCannon"),FVector(0,-24,71));
                Joint(TEXT("J_HeadHalo"),FVector(0,0,85));
                Joint(TEXT("J_BellyDrill"),FVector(0,0,23.6));
                Joint(TEXT("J_HammerSleeve1"),Bearing);
                Joint(TEXT("J_HammerSleeve2"),Bearing);
                Joint(TEXT("J_HammerHead"),FVector(-19.6,32.6,71.5));
            }
        }
        for (int32 Leg=0;Leg<4;++Leg)
        {
            auto& Foot=Motion->Feet[Leg];
            const FVector Mirror(Leg>=2 ? -1 : 1,Leg%2 ? -1 : 1,1);
            auto Attach=[&](const TCHAR* Suffix,FVector At){return Joint(JTSRobot::LegBone(Leg,Suffix),At*Mirror);};
            Foot.Hip=Attach(TEXT("Hip"),Hips[I]);
            Foot.Upper=Attach(TEXT("Upper"),Hips[I]);
            Foot.Knee=Attach(TEXT("Knee"),Knees[I]);
            Foot.Lower=Attach(TEXT("Lower"),Knees[I]);
            Foot.Tip=Attach(TEXT("Tip"),Tips[I]);
            if (I==2)
            {
                Foot.Ankle=Attach(TEXT("Ankle"),FVector(24.08,-29.32,7.05));
                Foot.Pad=Attach(TEXT("Foot"),Tips[I]);
            }
            Foot.Planted=Frame.TransformPosition(Tips[I]*Mirror);
            Foot.Normal=Frame.GetUnitAxis(EAxis::Z);
            Foot.bInitialized=true;
        }
        const EMove Moves[]={EMove::Poke,EMove::Sweep,EMove::Slam,EMove::Kick,EMove::HammerSwing,EMove::DrawHammer,EMove::StowHammer};
        Motion->Tilt=FQuat::Identity;
        bool bSafe=true;
        TArray<FTransform> Bones;
        for (int32 Action=I;Action<=(I==2 ? 6 : I);++Action)
        {
            Motion->State.Action=Moves[Action];
            Motion->State.bHammer=I==2 && Moves[Action]!=EMove::DrawHammer;
            Motion->State.Leg=Action==3 ? 3 : 0;
            for (int32 Sample=0;Sample<=100;++Sample)
            {
                Motion->Weapon=FJTSRobotWeaponPose::Sample(P,Motion->State,Sample*P.Strike(Moves[Action]).Duration()/100);
                Motion->Lift=-Motion->Weapon.Crouch*G.RigTransform.GetScale3D().Z;
                Motion->EvaluatePose(Bones,Frame);
                int32 Support=0;
                for (const auto& Foot:Motion->Feet) Support+=FMath::Abs(Bones[Foot.Tip].GetLocation().Z)<.01;
                bSafe&=Support>=(Action==0 || Action==3 ? 3 : 4);
                for (const FTransform& Bone:Bones) bSafe&=Bone.IsValid();
                if (Moves[Action]==EMove::HammerSwing)
                {
                    const auto At=[&](FName N){return Bones[Motion->Indices.FindChecked(N)].GetLocation();};
                    const auto Angle=Bones[Motion->Indices.FindChecked(TEXT("J_RingRail"))].Rotator().Yaw;
                    bSafe&=FMath::Abs(Angle-Motion->Weapon.Sweep)<.01;
                    bSafe&=At(TEXT("J_HammerHead")).Size2D()>36 && At(TEXT("J_HammerHead")).Z>60;
                    bSafe&=At(TEXT("J_Outer_slide")).Size2D()<=At(TEXT("J_Inner_slide")).Size2D()+.001;
                    bSafe&=At(TEXT("J_Inner_slide")).Size2D()<=At(TEXT("J_Axle")).Size2D()+.001;
                    if (Sample==50)
                    {
                        const FVector Face=At(TEXT("J_HammerHead"))+Bones[Motion->Indices.FindChecked(TEXT("J_HammerHead"))].TransformVector(FVector(-7.95,0,0));
                        bSafe&=FMath::Abs(Face.Y)<.1 && Face.X>60;
                    }
                }
                if (I==2) bSafe&=Bones[Motion->Indices.FindChecked(TEXT("J_BellyDrill"))].GetLocation().Z>P.DrillBelowPivot;
            }
        }
        TestTrue(*FString::Printf(TEXT("Tier %d finite bone poses, planted supports and drill clearance"),I),bSafe);
        Motion->State={};
        const auto SavedActor=Bot->GetActorTransform();
        // Use the real ground projection and final component-space tip bones at 120 Hz.
        for (const int32 Grade:{0,1,-1})
        {
            const FVector Axis=Grade ? FVector(Grade,0,0) : FVector::RightVector;
            const FVector Start=Grade ? FVector(Grade>0 ? -30 : 130,0,Grade>0 ? 0 : 84) : FVector(-57,-200,0);
            Motion->Previous=Start;
            Motion->Weapon={};
            Motion->Tilt=FQuat::Identity;
            Motion->Lift=Motion->Grade=Motion->Speed=0;
            Motion->Spread=FVector::ZeroVector;
            for (auto& F:Motion->Feet) { F.bInitialized=false; F.Swing=-1; }
            double MaxBias=0;
            bool bStable=true,bAdjusted=false;
            const double Length=Grade ? 160 : 400;
            double Distance=0;
            constexpr float Dt=1.f/120;
            for (int32 Step=0;Step<1200;++Step)
            {
                const bool Moving=Distance<Length;
                if (Moving) Distance=FMath::Min(Length,Distance+Dt*G.TravelSpeed()*(.35+.65*FMath::Abs(FMath::Sin(.07*Step))));
                FVector Loc=Start+Axis*Distance;
                Loc.Z=FMath::Clamp(FMath::FloorToInt((Loc.X+12.5)/25),0,4)*21;
                Bot->SetActorLocationAndRotation(Loc,Axis.Rotation());
                Motion->UpdateStride(Dt,Step*Dt);
                const FTransform Basis=G.RigTransform*Bot->GetActorTransform();
                Motion->EvaluatePose(Bones,Basis);
                FVector Center=FVector::ZeroVector;
                int32 Grounded=0;
                for (int32 L=0;L<4;++L)
                {
                    const auto& Foot=Motion->Feet[L];
                    const FVector Tip=Bones[Foot.Tip].GetLocation();
                    Center+=Tip*.25;
                    bStable&=Tip.X*(L<2 ? 1 : -1)>5 && Tip.Y*(L%2 ? 1 : -1)>5;
                    if (Foot.Swing<0)
                    {
                        ++Grounded;
                        bStable&=Basis.TransformPosition(Tip).Equals(Foot.Planted,.05);
                    }
                    if (!Moving && Motion->Settle>=P.SettleTime && !Grade)
                        bStable&=(Tip*Basis.GetScale3D()).Equals(Motion->Stance(L),.05);
                }
                bStable&=Grounded>=(I==2 ? 3 : 2);
                if (Moving) MaxBias=FMath::Max(MaxBias,Center.Size2D()*G.RigTransform.GetScale3D().X);
                else
                {
                    bAdjusted|=Grounded<4;
                    if (Motion->Settle>=P.SettleTime)
                    {
                        bStable&=Grounded==4 && Center.Size2D()<.01 && (Grade || Motion->Tilt.IsIdentity(.001));
                        break;
                    }
                }
            }
            TestTrue(*FString::Printf(TEXT("Tier %d grade %d quadrant, reach, support and stop, max bias %.3f cm"),I,Grade,MaxBias),bStable && MaxBias<1.5);
            if (!Grade) TestTrue(TEXT("Correction finishes in 0.25 to 0.4 seconds"),bAdjusted && P.SettleTime>=.25f && P.SettleTime<=.4f);
        }
        // Change pace during each stance. Compare consecutive contacts in world space,
        // not merely the tip against the current frame's IK target.
        Motion->Spread=FVector::ZeroVector;
        Motion->Previous=FVector(-57,-180,0);
        Motion->Grade=Motion->Uphill=0;
        for(auto& F:Motion->Feet) { F.bInitialized=false; F.Swing=-1; }
        FVector At=Motion->Previous;
        int32 Samples=0;
        double Drift=0;
        for (int32 N=0;N<90;++N)
        {
            constexpr float Dt=1.f/120;
            At.Y+=Dt*G.TravelSpeed()*(.45+.3*N/90.);
            Bot->SetActorLocationAndRotation(At,FVector::RightVector.Rotation());
            const auto Last=Motion->Feet[0];
            Motion->UpdateStride(Dt,N*Dt);
            const auto& Foot=Motion->Feet[0];
            if (Last.bInitialized && Last.Swing<0 && Foot.Swing<0 &&
                FMath::Abs(Foot.Offset.X-Motion->Spread.X)<Motion->Spread.X*.50)
            {
                ++Samples;
                Drift=FMath::Max(Drift,FVector::Distance(Foot.Planted,Last.Planted));
            }
        }
        TestTrue(*FString::Printf(TEXT("Tier %d support drift %.3f cm in %d frames"),I,Drift,Samples),Samples>12 && Drift<.1);
        Bot->SetActorTransform(SavedActor);
        Motion->Previous=Bot->GetActorLocation();
        Motion->BodyIndex=INDEX_NONE;
        const float Before=Player->GetHealthComponent()->GetHealth();
        Mine->Defend(Unit,FVector::ZeroVector,HP,I);
        if (I==0)
        {
            Scope.Tick(4);
            TestTrue(TEXT("Retreat with precision shot"),Motion->State.bRetreat && Bot->GetActorLocation().Y<0 &&
                Player->GetHealthComponent()->GetHealth()<Before);
            auto* Wall=W->SpawnActor<AActor>();
            auto* Block=NewObject<UBoxComponent>(Wall);
            Wall->SetRootComponent(Block);
            Block->SetBoxExtent(FVector(70,10,90));
            Block->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            Block->SetCollisionResponseToAllChannels(ECR_Block);
            Block->SetWorldLocation(Bot->GetActorLocation()-Bot->GetActorForwardVector()*100+Bot->GetActorUpVector()*70);
            Block->RegisterComponent();
            Player->SetActorLocation(Bot->GetActorLocation()+Bot->GetActorForwardVector()*180+Bot->GetActorUpVector()*88);
            const float BeforePoke=Player->GetHealthComponent()->GetHealth();
            Scope.Tick(16);
            TestTrue(TEXT("Real rear obstacle triggers a damaging front poke"),Motion->GetAction()==EMove::Poke &&
                Motion->State.Leg<2 && Player->GetHealthComponent()->GetHealth()<BeforePoke);
            Wall->Destroy();
        }
        else if (I==1)
        {
            Scope.Tick(12);
            TestTrue(TEXT("Laser stays on during flip"),Motion->State.bLaser && Motion->GetPhase()==EPhase::Windup);
            const float DuringFlip=Player->GetHealthComponent()->GetHealth();
            TestTrue(TEXT("Laser damages the target"),DuringFlip<Before);
            // Isolate blade contact from the continuing beam without specifying any damage amount.
            Motion->Setup.Profile=NewObject<UJTSMarsRobotProfile>(Motion);
            Motion->Setup.Profile->Medium.LaserDPS=0;
            Scope.Tick(30);
            TestTrue(TEXT("Sweep damages the target"),Player->GetHealthComponent()->GetHealth()<DuringFlip);
            const float FirstSweep=Player->GetHealthComponent()->GetHealth();
            Scope.Tick(32);
            TestTrue(TEXT("Reverse gets its own hit window"),Motion->GetAction()==EMove::Reverse &&
                Player->GetHealthComponent()->GetHealth()<FirstSweep);
        }
        else
        {
            Scope.Tick(15);
            TestTrue(TEXT("Draw locks both railguns"),Motion->GetAction()==EMove::DrawHammer && !Motion->State.bLaser);
            Scope.Tick(54);
            TestEqual(TEXT("Server enters slam windup"),Motion->GetPhase(),EPhase::Windup);
            TestEqual(TEXT("No windup damage"),Player->GetHealthComponent()->GetHealth(),Before);
            Scope.Tick(17);
            const float AfterHit=Player->GetHealthComponent()->GetHealth();
            TestTrue(TEXT("Shock damages the target"),AfterHit<Before);
            Scope.Tick(7);
            TestEqual(TEXT("No repeated shock hit"),Player->GetHealthComponent()->GetHealth(),AfterHit);
            TestTrue(TEXT("Recovery core exposed"),Motion->DamageScale()>1);
            Player->GetHealthComponent()->SetMaxHealth(Before,true);
            Player->SetActorLocation(Bot->GetActorLocation()+Bot->GetActorForwardVector()*310+Bot->GetActorUpVector()*88);
            auto* Movement=Player->GetCharacterMovement();
            Movement->Activate(true);
            Movement->bRunPhysicsWithNoController=true;
            Movement->SetMovementMode(MOVE_Walking);
            Movement->SetComponentTickEnabled(false);
            Movement->ClearAccumulatedForces();
            for (int32 Step=0;Step<100 && Player->GetHealthComponent()->GetHealth()>=Before;++Step) Scope.Tick(1);
            const float SwingHealth=Player->GetHealthComponent()->GetHealth();
            TestTrue(TEXT("Hammer swing damage without rail fire"),SwingHealth<Before && Motion->State.bHammer &&
                Motion->GetAction()==EMove::HammerSwing && !Motion->State.bLaser);
            const FVector ImpulseSide=Movement->PendingLaunchVelocity;
            TestTrue(*FString::Printf(TEXT("Swing launches laterally: %s"),*ImpulseSide.ToString()),ImpulseSide.Dot(Bot->GetActorRightVector())>850 &&
                FMath::Abs(ImpulseSide.Dot(Bot->GetActorForwardVector()))<1);
            Scope.Tick(10);
            TestEqual(TEXT("One hit per swing"),Player->GetHealthComponent()->GetHealth(),SwingHealth);
            Player->GetHealthComponent()->SetMaxHealth(Before,true);
            Player->SetActorLocation(Bot->GetActorLocation()-Bot->GetActorForwardVector()*180+Bot->GetActorUpVector()*96);
            Movement->ClearAccumulatedForces();
            Movement->Activate(true);
            Movement->bRunPhysicsWithNoController=true;
            Movement->SetMovementMode(MOVE_Walking);
            // Launch is deferred until the next movement update, which may
            // already have consumed the queued vector by the end of the frame.
            for (int32 Step=0;Step<70 && Player->GetHealthComponent()->GetHealth()>=Before;++Step) Scope.Tick(1);
            TestTrue(*FString::Printf(TEXT("Kick damages the target (action %d, age %.2f, target %s, local aim %s, HP %.2f -> %.2f)"),
                int(Motion->GetAction()),Motion->Clock()-Motion->State.Started,
                *Bot->GetActorTransform().InverseTransformPosition(Player->GetActorLocation()).ToString(),
                *Motion->State.Aim.ToString(),Before,Player->GetHealthComponent()->GetHealth()),
                Motion->GetAction()==EMove::Kick && Player->GetHealthComponent()->GetHealth()<Before);
            const double Impulse=FMath::Max(Movement->PendingLaunchVelocity.Size(),Movement->Velocity.Size());
            TestTrue(TEXT("Rear leg selected before turning"),Motion->State.Leg>=2);
            TestTrue(*FString::Printf(TEXT("Kick applies launch (%.1f cm/s, mode %d)"),Impulse,int(Movement->MovementMode)),Impulse>800);
        }
        Bot->Destroy();
        Player->Destroy();
    }

    // Simulate both unloaded patrols on a short test track without spawning combat actors.
    Mine->Players.Reset();
    auto* Session=NewObject<UGameInstance>(GEngine);
    Mine->Expedition=NewObject<UJTSExpeditionSubsystem>(Session);
    auto& Progress=Mine->State();
    Mine->Initialize(Progress);
    Mine->Patrols.SetNum(2);
    for (auto& Route:Mine->Patrols)
    {
        Route.Points={FVector::ZeroVector,FVector(10000,0,0)};
        Route.Measure();
    }
    Progress.Patrol={0.f,0.f};
    Mine->StepFactory(.1f);
    if (!TestEqual(TEXT("Two patrol pairs"),Progress.Waves.Num(),4)) return false;
    Mine->StepWaves(.1f);
    for (int32 I=0;I<2;++I)
    {
        const auto& Rear=Progress.Waves[2*I];
        const auto& Lead=Progress.Waves[2*I+1];
        TestTrue(TEXT("Light/medium and medium/heavy patrols maintain spacing"),Rear.Model==I && Lead.Model==I+1 &&
            FMath::IsNearlyEqual(Lead.Distance-Rear.Distance,240.f,.01f) &&
            FMath::IsNearlyEqual(Rear.Distance,GetDefault<UJTSMarsRobotProfile>()->Gait(ETier(I+1)).TravelSpeed()*.1f,.01f));
    }
    return true;
}

#endif
