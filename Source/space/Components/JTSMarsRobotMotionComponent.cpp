#include "space/Components/JTSMarsRobotMotionComponent.h"

#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/GameStateBase.h"
#include "Materials/MaterialInterface.h"
#include "Net/UnrealNetwork.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/JTSPlanetAnchor.h"

UJTSMarsRobotMotionComponent::UJTSMarsRobotMotionComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
    SetIsReplicatedByDefault(true);
}

void UJTSMarsRobotMotionComponent::Initialize(const FJTSRobotSetup& InSetup)
{
    Setup=InSetup;
    if (GetOwner()->HasAuthority() && !Setup.bFleet)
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
    auto* HeavyMaterial=P.ShockMaterial ? P.ShockMaterial.Get() : Setup.Warning.Get();
    Effects=MakeSegments(Setup.Tier==EJTSRobotTier::Heavy ? HeavyMaterial : Setup.Burning.Get());
    Warning=MakeSegments(Setup.Warning);
}

void UJTSMarsRobotMotionComponent::StopForSalvage()
{
    // Let the creature's shutdown clip drive the same pose that the ship will display.
    bBound=false;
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

void UJTSMarsRobotMotionComponent::Advance(float Dt)
{
    if (!bBound || !IsValid(Setup.Planet) || Dt<=0) return;
    const float Now=Clock();
    if (Combat && GetOwner()->HasAuthority()) Combat->Simulate(*this,Now,Dt);
    const float PreviousSweep=Weapon.Sweep;
    Weapon=FJTSRobotWeaponPose::Sample(Setup.Config(),State,Now);
    if (State.Action==EJTSRobotAction::Ranged || State.Action==EJTSRobotAction::Stow)
        Weapon.Sweep=FMath::FInterpTo(PreviousSweep,0.f,Dt,14.f);
    UpdateStride(Dt,Now);
    auto* Creature=CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    const auto& G=Setup.Config().Gait(Setup.Tier);
    Creature->CombatBody->SetRelativeLocation(FVector(0,0,G.HitExtent.Z+Lift));
    if (GetNetMode()==NM_DedicatedServer) return;
    LocalAim=FMath::VInterpTo(LocalAim,State.Aim,Dt,24.f);
    if (Effects) UpdateEffects(Now);
}

void UJTSMarsRobotMotionComponent::Shot_Implementation(FVector_NetQuantize10 LocalEnd)
{
    ShotEnd=LocalEnd;
    ShotUntil=Clock()+.085f;
}

void UJTSMarsRobotMotionComponent::UpdateEffects(float Now)
{
    const auto& P=Setup.Config();
    const auto& G=P.Gait(Setup.Tier);
    const auto Phase=GetPhase();
    const auto Action=State.Action;
    const FVector Size=Setup.Beam->GetBounds().BoxExtent*2;
    // Reuse instances for continuous beams and arc segments, including on listen servers.
    int32 Bright=0,Dim=0;
    auto Line=[&](FVector A,FVector B,float Width,bool bWarning=false)
    {
        auto* Batch=bWarning ? Warning.Get() : Effects.Get();
        int32& Count=bWarning ? Dim : Bright;
        const FVector Scale((B-A).Size()/FMath::Max(1.,Size.X),Width/FMath::Max(1.,Size.Y),Width/FMath::Max(1.,Size.Z));
        const FTransform T((B-A).Rotation(),(A+B)*.5,Scale);
        if (Count<Batch->GetInstanceCount()) Batch->UpdateInstanceTransform(Count,T,false,true);
        else Batch->AddInstance(T);
        ++Count;
    };
    if (State.bLaser)
        Line(FVector(0,G.HitExtent.Y*.8,G.HitExtent.Z+Lift),LocalAim,2.5f);
    if (Now<ShotUntil)
    {
        Line(FVector(0,Setup.Tier==EJTSRobotTier::Light ? 0 : -G.HitExtent.Y*.6,G.HitExtent.Z+Lift),ShotEnd,2);
        if (Setup.Tier==EJTSRobotTier::Heavy) Line(FVector(0,G.HitExtent.Y*.6,G.HitExtent.Z+Lift),ShotEnd,3);
    }
    const bool bWarn=Phase==EJTSRobotPhase::Windup;
    const bool bSwing=Action==EJTSRobotAction::HammerSwing;
    const bool bBlade=Action==EJTSRobotAction::Sweep || Action==EJTSRobotAction::Reverse;
    const bool bHeavy=Setup.Tier==EJTSRobotTier::Heavy;
    // Same bind-space offsets and transform order as EvaluatePose. Sampling here avoids
    // reading the previous frame's skeletal mesh sockets on the game thread.
    auto WeaponPoint=[&](FVector Point)
    {
        const int32* Pitch=Indices.Find(TEXT("J_Pitch"));
        const FVector Bearing=Pitch ? Rest[*Pitch].GetLocation() : (bHeavy ? FVector(0,25.8,71.5) : FVector(-.3,-25.8,73.6));
        const FVector Pivot=BodyIndex!=INDEX_NONE ? Rest[BodyIndex].GetLocation() : FVector(0,0,bHeavy ? 47.4 : 48.2);
        Point.X-=Weapon.Extension;
        const FVector Rotated=Bearing+FVector(0,Weapon.Slide,0)+(Point-Bearing).RotateAngleAxis(Weapon.Flip,FVector::RightVector);
        const FVector Ring=Rotated.RotateAngleAxis(Weapon.Sweep,FVector::UpVector);
        return G.RigTransform.TransformPosition(Pivot+Tilt.RotateVector(Ring-Pivot))+FVector(0,0,Lift);
    };
    if (State.bHammer || Action==EJTSRobotAction::DrawHammer)
    {
        const float Width=1.3f+.64f*FMath::Sin(Now*9);
        for (int32 Sign:{-1,1})
        {
            const FVector Points[]={{-35.6,29.6,71.5+Sign*8},{-35.6,33.6,71.5+Sign*4},
                {-35.6,31.6,71.5+Sign*3},{-35.6,34.6,71.5}};
            for (int32 I=1;I<4;++I) Line(WeaponPoint(Points[I-1]),WeaponPoint(Points[I]),Width);
        }
    }
    if (Action==EJTSRobotAction::Slam && (bWarn || Phase==EJTSRobotPhase::Active))
    {
        const FVector Center=JTSRobot::ImpactOffset(G)+FVector(0,0,6);
        const float Radius=bWarn ? P.ShockRadius : JTSRobot::ShockReach(P,Now-State.Started);
        FVector Last=Center+FVector(Radius,0,0);
        for (int32 I=1;I<=32;++I)
        {
            const FVector End=Center+FVector(Radius,0,0).RotateAngleAxis(I*11.25,FVector::UpVector);
            Line(Last,End,bWarn ? 4 : 14,bWarn);
            Last=End;
        }
    }
    else if (bBlade || bSwing)
    {
        const auto Move=P.Strike(Action);
        const float Elapsed=Now-State.Started-Move.Windup;
        const float Degrees=bSwing ? P.HammerDegrees : P.SweepDegrees;
        const float Radius=bSwing ? P.HammerSwingRange : P.SweepRange;
        const float Sense=Action==EJTSRobotAction::Reverse ? -1.f : 1.f;
        const float Progress=FMath::Clamp(Elapsed/FMath::Max(.001f,Move.Active),0.f,1.f);
        const float Fade=1-FMath::Clamp((Elapsed-Move.Active)/FMath::Max(.001f,.32f*Move.Recovery),0.f,1.f);
        if (Fade>0)
        {
            const FVector Tip=WeaponPoint(bSwing ? FVector(-35.1,32.6,71.5) : FVector(-48.5,-32.8,73.6));
            const FVector Center(0,0,bWarn ? 6 : Tip.Z);
            const float Start=bWarn ? -.5f*Degrees : Sense*(Progress-.5f)*Degrees;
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
    while (Effects->GetInstanceCount()>Bright) Effects->RemoveInstance(Effects->GetInstanceCount()-1);
    while (Warning->GetInstanceCount()>Dim) Warning->RemoveInstance(Warning->GetInstanceCount()-1);
}
