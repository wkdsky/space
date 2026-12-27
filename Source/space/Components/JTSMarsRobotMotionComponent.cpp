#include "space/Components/JTSMarsRobotMotionComponent.h"

#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "space/Core/JTSWorkshop.h"
#include "Components/MaterialBillboardComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "space/Components/JTSMarsRobotStrokes.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/Facility/JTSInteriorZone.h"

namespace
{
    void RobotReport(AActor* Bot,EJTSRobotTier Tier,const FVector& Point,bool bSlam)
    {
        FVector Listener;
        if (!UGameplayStatics::GetClosestListenerLocation(Bot,Point,3000,false,Listener)) return;
        const bool bHeavy=Tier==EJTSRobotTier::Heavy;
        const auto Id=bHeavy ? EJTSItemId::RailSniper :
            Tier==EJTSRobotTier::Light ? EJTSItemId::RailPistol : EJTSItemId::HeavyMachineGun;
        if (const auto* Item=UJTSItemDefinitionLibrary::GetItemDefinition(Bot,Id))
        {
            const float Volume=FMath::Square(1.f-float(FVector::Distance(Point,Listener))/3000.f);
            if (auto* Sound=Item->RangedFireSound.LoadSynchronous())
                UGameplayStatics::PlaySoundAtLocation(Bot,Sound,Point,Volume*(bHeavy ? .52f : .21f),
                    (bSlam ? .48f : bHeavy ? .8f : 1.13f)*FMath::FRandRange(.95f,1.05f));
            if (bSlam)
                if (auto* Hit=Item->RangedImpactSound.LoadSynchronous())
                    UGameplayStatics::PlaySoundAtLocation(Bot,Hit,Point,Volume*.8f,.52f);
        }
    }
}

UJTSMarsRobotMotionComponent::UJTSMarsRobotMotionComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
    SetIsReplicatedByDefault(true);
}

void UJTSMarsRobotMotionComponent::Initialize(const FJTSRobotSetup& InSetup)
{
    Setup=InSetup;
    if (GetOwner()->HasAuthority())
    {
        Combat=NewObject<UJTSMarsRobotCombatComponent>(GetOwner());
        Combat->RegisterComponent();
    }
}

void UJTSMarsRobotMotionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME_CONDITION(UJTSMarsRobotMotionComponent,Setup,COND_InitialOnly);
    DOREPLIFETIME(UJTSMarsRobotMotionComponent,State);
}

void UJTSMarsRobotMotionComponent::BeginPlay()
{
    Super::BeginPlay();
    Bind();
}

void UJTSMarsRobotMotionComponent::Bind()
{
    auto* Bot=Cast<AJTSPlanetSurfaceCreature>(GetOwner());
    if (!Bot || bBound || !IsValid(Setup.Planet)) return;
    const auto& P=Setup.Config();
    const auto& G=P.Gait(Setup.Tier);
    Bot->MarsRobot=this;
    Bot->SetActorTickEnabled(true);
    Previous=Bot->GetActorLocation();
    Bot->Steering->MaxStepHeight=P.MaxStep;
    Bot->Steering->MaxSlopeDegrees=P.MaxSlope;
    Bot->Steering->BodyGroundClearance=P.MaxStep+18;
    Bot->Steering->BodyRadius=G.HitExtent.Y*.45;
    Bot->Steering->HeadingResponse=16;
    Bot->Steering->AvoidanceCommitSeconds=.32f;
    Bot->Body->SetCollisionResponseToChannel(ECC_Visibility,ECR_Ignore);
    Bot->CombatBody->AttachToComponent(Bot->Body,FAttachmentTransformRules::SnapToTargetIncludingScale);
    Bot->CombatBody->SetRelativeLocation(FVector(0,0,G.HitExtent.Z));
    Bot->CombatBody->SetBoxExtent(G.HitExtent);
    Bot->CombatBody->SetCollisionEnabled(Setup.bFleet ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
    if (Setup.bFleet) Bot->SetActorEnableCollision(false);
    bBound=true;
    if (GetNetMode()==NM_DedicatedServer) return;

    auto* Mesh=Bot->Mesh.Get();
    if (G.Rig) Mesh->SetSkeletalMeshAsset(G.Rig);
    if (Mesh->GetSkeletalMeshAsset())
    {
        Mesh->SetRelativeTransform(G.RigTransform);
        Mesh->SetAnimationMode(EAnimationMode::AnimationSingleNode);
        Mesh->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::OnlyTickPoseWhenRendered;
        CacheBones(*Mesh);
    }
    Mesh->SetVisibility(BodyIndex!=INDEX_NONE);
    if (Bot->State==EJTSForagerState::Dead) { Bot->OnRep_State(); return; }
    if (BodyIndex!=INDEX_NONE) AssembleVisuals(*Mesh);
    if (!Setup.Beam) return;
    auto MakeSegments=[&](UMaterialInterface* Material)
    {
        auto* Parts=NewObject<UInstancedStaticMeshComponent>(Bot);
        Parts->SetupAttachment(Bot->Body);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        Parts->SetStaticMesh(Setup.Beam);
        if (Material) Parts->SetMaterial(0,Material);
        Parts->SetCastShadow(false);
        Parts->RegisterComponent();
        return Parts;
    };
    Effects=MakeSegments(Setup.Burning);
    Effects->SetNumCustomDataFloats(3);
    Warning=MakeSegments(Setup.Warning);
}

void UJTSMarsRobotMotionComponent::StopForSalvage()
{
    // Let the creature's shutdown clip drive the same pose that the ship will display.
    bBound=false;
    if (TierMarker) TierMarker->SetVisibility(false);
    if (Effects) Effects->ClearInstances();
    if (Warning) Warning->ClearInstances();
    if (auto* Bot=Cast<AJTSPlanetSurfaceCreature>(GetOwner()))
        Bot->SetActorTickEnabled(false);
}

float UJTSMarsRobotMotionComponent::Clock() const
{
    const auto* GS=GetWorld()->GetGameState();
    return GS ? GS->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

EJTSRobotPhase UJTSMarsRobotMotionComponent::GetPhase() const
{
    return State.Phase(Setup.Config(),Clock());
}

float UJTSMarsRobotMotionComponent::DamageScale() const
{
    return State.Action==EJTSRobotAction::Slam && GetPhase()==EJTSRobotPhase::Recovery ?
        Setup.Config().ExposedMultiplier : 1.f;
}

// The settlement owns the route at 10 Hz. Move the visible unit between its samples.
void UJTSMarsRobotMotionComponent::SetFleetTarget(const FVector& Point,const FVector& Facing)
{
    if (!Setup.bFleet || !GetOwner()->HasAuthority()) return;
    FleetTarget=Point;
    FleetFacing=Facing;
    FleetRemaining=.1f;
}

void UJTSMarsRobotMotionComponent::Advance(float Dt)
{
    if (!bBound || !IsValid(Setup.Planet) || Dt<=0) return;
    const float Now=Clock();
    if (!Setup.bFleet && Combat && GetOwner()->HasAuthority()) Combat->Simulate(*this,Now,Dt);
    if (FleetRemaining>0)
    {
        AActor* Unit=GetOwner();
        const FVector Start=Unit->GetActorLocation();
        const FVector Next=FMath::Lerp(Start,FleetTarget,FMath::Min(1.f,Dt/FleetRemaining));
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Next);
        const FVector Forward=Unit->GetActorForwardVector();
        const FVector Facing=FleetFacing.IsNearlyZero() ? (Next-Start).GetSafeNormal(UE_SMALL_NUMBER,Forward) : FleetFacing;
        const double Angle=FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(Forward.Cross(Facing)),Forward.Dot(Facing)));
        const double Limit=Setup.Config().Gait(Setup.Tier).TurnDegreesPerSecond*Dt;
        Unit->SetActorLocationAndRotation(Next,FRotationMatrix::MakeFromZX(Up,
            Forward.RotateAngleAxis(FMath::Clamp(Angle,-Limit,Limit),Up)).ToQuat());
        Unit->GetRootComponent()->ComponentVelocity=(Next-Start)/Dt;
        FleetRemaining-=Dt;
    }
    const float PreviousSweep=Weapon.Sweep;
    Weapon=FJTSRobotWeaponPose::Sample(Setup.Config(),State,Now);
    if (State.Action==EJTSRobotAction::Ranged || State.Action==EJTSRobotAction::Stow)
        Weapon.Sweep=PreviousSweep*FMath::Exp(-14.f*Dt);
    else if (State.Action==EJTSRobotAction::Sweep && State.bBlade)
    {
        // If a new attack interrupts the return, wind from the current carriage angle.
        // Converge to the exact arc start before the first damaging frame.
        const auto& P=Setup.Config();
        const float Left=P.Sweep.Windup-(Now-State.Started);
        if (Left>0)
            Weapon.Sweep=FMath::Lerp(PreviousSweep,-.5f*P.SweepDegrees,1-FMath::Square(Left/(Left+Dt)));
    }
    // Slew the traversing mounts towards the replicated shot. The opposite
    // medium pedestal stays on its own fixed saddle.
    if(Setup.bFleet && State.Action==EJTSRobotAction::Ranged && !State.bBlade && Setup.Tier!=EJTSRobotTier::Heavy)
    {
        const FVector Target=GetOwner()->GetActorTransform().InverseTransformPosition(FleetEnds[0]);
        const float Yaw=FleetFlash[0]+.25f>Now && FleetFlash[0]>0 ?
            float(FMath::Clamp(Target.Rotation().Yaw,-15.,15.)) : 0.f;
        Weapon.Sweep=FMath::FInterpTo(PreviousSweep,Yaw,Dt,13.f);
    }
    UpdateStride(Dt,Now);
    auto* Creature=CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    const auto& G=Setup.Config().Gait(Setup.Tier);
    Creature->CombatBody->SetRelativeLocation(FVector(0,0,G.HitExtent.Z+Lift));
    if (GetNetMode()==NM_DedicatedServer) return;
    if (State.Action==EJTSRobotAction::Slam)
    {
        const auto& Slam=Setup.Config().Slam;
        const float SinceContact=Now-State.Started-Slam.Windup-.3f*Slam.Active;
        if (SinceContact>=0 && SinceContact<Dt)
            RobotReport(Creature,Setup.Tier,Creature->GetActorTransform().TransformPosition(JTSRobot::ImpactOffset(G)),true);
    }
    LocalAim=LocalAim.IsNearlyZero() || State.Aim.IsNearlyZero() ? FVector(State.Aim) :
        FMath::VInterpTo(LocalAim,FVector(State.Aim),Dt,24.f);
    if (Effects)
    {
        if(Setup.bFleet && State.Action==EJTSRobotAction::Ranged && !State.bBlade) DrawFleetShots(Now);
        else UpdateEffects(Now);
    }
}

void UJTSMarsRobotMotionComponent::Shot_Implementation(FVector_NetQuantize10 LocalEnd)
{
    if (GetNetMode()==NM_DedicatedServer) return;
    RobotReport(GetOwner(),Setup.Tier,GetOwner()->GetActorLocation(),false);
    ShotEnd=LocalEnd;
    ShotUntil=Clock()+.085f;
}

void UJTSMarsRobotMotionComponent::UpdateEffects(float Now)
{
    const auto& P=Setup.Config();
    const auto& G=P.Gait(Setup.Tier);
    const auto Phase=GetPhase();
    const auto Action=State.Action;
    const FVector Size=(Setup.Beam->GetBounds().BoxExtent*2).ComponentMax(FVector(1));
    const bool bHeavy=Setup.Tier==EJTSRobotTier::Heavy;
    const FLinearColor Tint=Setup.bFleet?FLinearColor(.004f,.29f,1.f):FLinearColor(1,.008f,.015f);
    FJTSRobotStrokes Bright{*Effects,Size,Tint}, Dim{*Warning,Size,Tint};
    auto Line=[&](FVector A,FVector B,float Width,bool bWarning=false)
    {
        (bWarning ? Dim : Bright).Line(A,B,Width,Tint*6);
    };
    // The off-hand keeps its own shot clock while the carriage carries the blade.
    if(Setup.bFleet && Setup.Tier==EJTSRobotTier::Medium)
    {
        const int32 Slot=Setup.Weapons.IndexOfByKey(JTSShop::Laser)==0?1:0;
        if(Mounts.IsValidIndex(Slot) && Mounts[Slot] && FleetFlash[Slot]>Now)
        {
            const auto Frame=Effects->GetComponentTransform();
            const FVector Start=Frame.InverseTransformPosition(Mounts[Slot]->GetSocketLocation(TEXT("Muzzle")));
            const FVector End=Frame.InverseTransformPosition(FleetEnds[Slot]);
            if(Setup.Weapons[Slot]==JTSShop::Laser) Bright.Laser(Start,End,false,Now);
            else Bright.Shot(Start,End,false,1-(FleetFlash[Slot]-Now)/.085f);
        }
    }
    if (State.bLaser && !LocalAim.IsNearlyZero())
        Bright.Laser(JTSRobot::Muzzle(Setup,Tilt,Lift,LocalAim,true),LocalAim,bHeavy,Now);
    if (Now<ShotUntil && Action==EJTSRobotAction::Ranged && !State.bBlade)
    {
        const float T=FMath::Clamp(1-(ShotUntil-Now)/.085f,0.f,1.f);
        for (int32 I=0;I<(bHeavy ? 2 : 1);++I)
            Bright.Shot(JTSRobot::Muzzle(Setup,Tilt,Lift,ShotEnd,false,I),ShotEnd,bHeavy,T);
    }
    const bool bWarn=Phase==EJTSRobotPhase::Windup;
    const bool bSwing=Action==EJTSRobotAction::HammerSwing;
    const bool bBlade=Action==EJTSRobotAction::Sweep || Action==EJTSRobotAction::Reverse;
    // Same bind-space offsets and transform order as EvaluatePose. Sampling here avoids
    // reading the previous frame's skeletal mesh sockets on the game thread.
    auto WeaponPoint=[&](FVector Point,float Trail=0.f)
    {
        const int32* Pitch=Indices.Find(TEXT("J_Pitch"));
        const FVector Bearing=Pitch ? Rest[*Pitch].GetLocation() : (bHeavy ? FVector(0,25.8,71.5) : FVector(-.3,-25.8,73.6));
        const FVector Pivot=BodyIndex!=INDEX_NONE ? Rest[BodyIndex].GetLocation() : FVector(0,0,bHeavy ? 47.4 : 48.2);
        Point.X-=Weapon.Extension;
        const FVector Rotated=Bearing+FVector(0,Weapon.Slide,0)+(Point-Bearing).RotateAngleAxis(Weapon.Flip-Trail,FVector::RightVector);
        const FVector Ring=Rotated.RotateAngleAxis(Weapon.Sweep,FVector::UpVector);
        return G.RigTransform.TransformPosition(Pivot+Tilt.RotateVector(Ring-Pivot))+FVector(0,0,Lift);
    };
    if (Weapon.Flip>0 && Weapon.Flip<180 &&
        (Action==EJTSRobotAction::DrawHammer || (Action==EJTSRobotAction::Sweep && !State.bBlade)))
    {
        const FVector End=bHeavy ? FVector(-35.1,32.6,71.5) : FVector(-48.5,-32.8,73.6);
        const float Step=FMath::Min(Weapon.Flip,84.f)/12;
        for (int32 I=0;I<12;++I)
            Bright.Line(WeaponPoint(End,I*Step),WeaponPoint(End,(I+1)*Step),
                (1-I/12.f)*(bHeavy ? 9 : 5),Tint*(12-I));
    }
    if (State.bHammer || Action==EJTSRobotAction::DrawHammer)
    {
        const float Charge=Action==EJTSRobotAction::Slam && bWarn ?
            FMath::Clamp((Now-State.Started)/FMath::Max(.01f,P.Slam.Windup),0.f,1.f) : 0;
        const float Width=1.3f+.64f*FMath::Sin(Now*9)+Charge*Charge*4;
        for (int32 Sign:{-1,1})
        {
            const FVector Points[]={{-35.6,29.6,71.5+Sign*8},{-35.6,33.6,71.5+Sign*4},
                {-35.6,31.6,71.5+Sign*3},{-35.6,34.6,71.5}};
            for (int32 I=1;I<4;++I) Line(WeaponPoint(Points[I-1]),WeaponPoint(Points[I]),Width);
        }
    }
    if (Action==EJTSRobotAction::Slam)
    {
        const FVector Center=JTSRobot::ImpactOffset(G)+FVector(0,0,6);
        const float Age=Now-State.Started;
        const float SinceContact=Age-P.Slam.Windup-.3f*P.Slam.Active;
        const bool bTelegraph=SinceContact<0;
        const float Radius=bTelegraph ? P.ShockRadius : JTSRobot::ShockReach(P,Age);
        const float Fade=1-FMath::SmoothStep(0.f,.18f,Age-P.Slam.Windup-P.Slam.Active);
        if (SinceContact>=0 && SinceContact<.42f)
        {
            Bright.Burst(Center,FVector::UpVector,165,SinceContact/.42f,26);
            const float Flash=FMath::Max(0.f,1-SinceContact/.13f);
            Bright.Line(Center,Center+FVector(0,0,55*Flash),62*Flash,Tint*12+FLinearColor::White*5);
        }
        if (Fade>0 && Radius>0)
        {
            FVector Last=Center+FVector(Radius,0,0);
            for (int32 I=1;I<=40;++I)
            {
                const FVector End=Center+FVector(Radius,0,0).RotateAngleAxis(I*9,FVector::UpVector);
                if (bTelegraph) Line(Last,End,3+FMath::Sin(24*Age),true);
                else
                {
                    Bright.Line(Last,End,18*Fade,Tint*(2*Fade));
                    Bright.Line(Last,End,5*Fade,(Tint*9+FLinearColor::White*2)*Fade);
                }
                Last=End;
            }
        }
    }
    else if (bBlade || bSwing)
    {
        const auto Move=P.Strike(Action);
        const float Elapsed=Now-State.Started-Move.Windup;
        const float Degrees=bSwing ? P.HammerDegrees : P.SweepDegrees;
        const float Radius=bSwing ? P.HammerSwingRange : P.SweepRange;
        const float Sense=Action==EJTSRobotAction::Reverse ? -1.f : 1.f;
        const float Progress=JTSRobot::SweepProgress(Elapsed/FMath::Max(.001f,Move.Active));
        const float Fade=1-FMath::Clamp((Elapsed-Move.Active)/FMath::Max(.001f,.32f*Move.Recovery),0.f,1.f);
        if (Fade>0)
        {
            const FVector Tip=WeaponPoint(bSwing ? FVector(-35.1,32.6,71.5) : FVector(-48.5,-32.8,73.6));
            const FVector Center(0,0,bWarn ? 6 : Tip.Z);
            const float Start=bWarn ? (bBlade ? State.StrikeYaw : 0)-.5f*Degrees : Sense*(Progress-.5f)*Degrees;
            const float Span=bWarn ? Degrees : -Sense*FMath::Min(.55f,Progress)*Degrees;
            FVector PreviousEdge=Center,PreviousInner=Center,PreviousBase=Tip;
            for (int32 I=0;I<=36;++I)
            {
                const float T=I/36.f;
                const FVector Ray=FRotator(0,Start+Span*T,0).Vector();
                const FVector Edge=Center+Ray*(Radius-(bWarn ? 0.f : (bSwing ? 37.f : 16.f)*T*T));
                const FVector Inner=Edge-Ray*((bSwing ? 40.f : 18.f)*(1-T));
                const FVector Base=FMath::Lerp(Center+(Tip-Center).RotateAngleAxis(Span*T,FVector::UpVector),Inner,T);
                if (I>0 && bWarn) Line(PreviousEdge,Edge,3,true);
                else if (I>0 && I<36 && Progress>0)
                {
                    const float Weight=Fade*(1-T);
                    Line(PreviousEdge,Edge,Weight*(bSwing ? 8.f : 4.f));
                    Line(PreviousInner,Inner,Weight*(bSwing ? 4.f : 2.f));
                    Line(PreviousBase,Base,Weight*(bSwing ? 5.f : 2.f));
                }
                PreviousEdge=Edge;
                PreviousInner=Inner;
                PreviousBase=Base;
            }
        }
    }
    else if ((Action==EJTSRobotAction::Kick || Action==EJTSRobotAction::Poke) && (bWarn || Phase==EJTSRobotPhase::Active))
    {
        const FVector Center(0,0,bWarn ? 5 : G.HitExtent.Z*.6);
        Line(Center,Center+FRotator(0,State.StrikeYaw,0).Vector()*(Action==EJTSRobotAction::Kick ? P.KickRange : P.PokeRange),8,bWarn);
    }
    Bright.Finish();
    Dim.Finish();
}
