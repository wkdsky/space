#include "space/Components/JTSMarsRobotMotionComponent.h"

#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "space/Core/JTSWorkshop.h"
#include "Engine/SkeletalMesh.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

using ERobotPoseAction = EJTSRobotAction;

FJTSRobotWeaponPose FJTSRobotWeaponPose::Sample(const UJTSMarsRobotProfile& P,const FJTSRobotState& S,float Now)
{
    FJTSRobotWeaponPose Pose;
    const auto Move=P.Strike(S.Action);
    const float Age=FMath::Max(0.f,Now-S.Started);
    const auto Fraction=[](float T,float Span){return FMath::Clamp(T/FMath::Max(.0001f,Span),0.f,1.f);};
    const float Wind=Fraction(Age,Move.Windup);
    const float Active=Fraction(Age-Move.Windup,Move.Active);
    const float Recover=Fraction(Age-Move.Windup-Move.Active,Move.Recovery);
    const float Load=FMath::SmoothStep(0.f,1.f,Wind);
    const float Cut=JTSRobot::SweepProgress(Active);
    if (S.bBlade || S.bHammer) Pose.Flip=180;
    if (S.Action==ERobotPoseAction::Sweep || S.Action==ERobotPoseAction::Reverse)
    {
        const bool bReturn=S.Action==ERobotPoseAction::Reverse;
        Pose.Flip=180*(S.bBlade || bReturn ? 1.f : Load);
        // Hold the far end until the combo decision. Return to neutral during the next idle.
        Pose.Sweep=(bReturn ? -1 : 1)*P.SweepDegrees*(Cut-.5f*(bReturn ? 1.f : Load));
        Pose.Slide=S.bBlade ? 0.f : P.Medium.SlideCm*FMath::Sin(PI*Wind);
    }
    else if (S.Action==ERobotPoseAction::Stow)
    {
        Pose.Flip=180*(1-Load);
        Pose.Slide=P.Medium.SlideCm*FMath::Sin(PI*Wind);
    }
    else if (S.Action==ERobotPoseAction::DrawHammer || S.Action==ERobotPoseAction::StowHammer)
    {
        const float U=S.Action==ERobotPoseAction::DrawHammer ? Wind : 1-Wind;
        Pose.Slide=P.Heavy.SlideCm*FMath::SmoothStep(0.f,.2f,U)*(1-FMath::SmoothStep(.8f,1.f,U));
        Pose.Flip=180*FMath::SmoothStep(.2f,.8f,U);
    }
    else if (S.Action==ERobotPoseAction::HammerSwing)
    {
        const float Ready=FMath::SmoothStep(0.f,1.f,Wind), Hold=1-FMath::SmoothStep(0.f,1.f,Recover);
        Pose.Slide=P.Heavy.SlideCm*FMath::SmoothStep(0.f,.35f,Wind)*(1-FMath::SmoothStep(.6f,1.f,Recover));
        Pose.Extension=P.HammerStroke*.66f*Ready*Hold;
        Pose.Flip=180+(-8*Ready+12*Cut)*Hold;
        // Offset of the striking face from the ring center in bind-space cm.
        const float Offset=FMath::RadiansToDegrees(FMath::Atan2(32.6f+Pose.Slide,
            (27.55f+Pose.Extension)*FMath::Cos(FMath::DegreesToRadians(Pose.Flip-180))));
        Pose.Sweep=(P.HammerDegrees*(Cut-.5f*Ready)-Offset*Ready)*Hold;
    }
    else if (S.Action==ERobotPoseAction::Slam)
    {
        const float Pull=FMath::SmoothStep(.15f,.95f,Recover);
        // Begin the fall before contact. The ground strike remains at 30% of the active window.
        const float Drop=Fraction(Age-.96f*Move.Windup,.04f*Move.Windup+.3f*Move.Active);
        const float Down=Drop*Drop*Drop, Raise=FMath::SmoothStep(.22f,.78f,Wind);
        Pose.Sweep=-43*Raise*(1-Pull);
        Pose.Flip=180+(-66*Raise*(1-Down)+77*Down)*(1-Pull);
        Pose.Slide=P.Heavy.SlideCm*FMath::SmoothStep(0.f,.25f,Wind)*(1-FMath::SmoothStep(.85f,1.f,Recover));
        Pose.Extension=P.HammerStroke*(.35f*Raise+.65f*Down)*(1-Pull);
        Pose.Crouch=P.HammerDrop*Down*(1-FMath::SmoothStep(.7f,1.f,Recover));
    }
    else if (S.Action==ERobotPoseAction::Poke || S.Action==ERobotPoseAction::Kick)
    {
        Pose.LegRaise=Load*(1-FMath::SmoothStep(.25f,1.f,Recover));
        Pose.LegReach=FMath::SmoothStep(0.f,.45f,Active)*(1-FMath::SmoothStep(0.f,.8f,Recover));
    }
    return Pose;
}

void UJTSMarsRobotMotionComponent::CacheBones(USkeletalMeshComponent& Mesh)
{
    const auto& Skeleton=Mesh.GetSkeletalMeshAsset()->GetRefSkeleton();
    Rest=Skeleton.GetRefBonePose();
    Indices.Reset();
    for (int32 I=0;I<Rest.Num();++I)
    {
        Indices.Add(Skeleton.GetBoneName(I),I);
        const int32 Parent=Skeleton.GetParentIndex(I);
        if (Parent!=INDEX_NONE) Rest[I]*=Rest[Parent];
    }
    for (FName Name : {FName(TEXT("J_Root")),FName(TEXT("J_Chassis")),FName(TEXT("J_HoverCore")),
                       FName(TEXT("J_BellyPod")),FName(TEXT("J_RingRail"))})
        if (!Indices.Contains(Name)) return;
    for (int32 I=0;I<4;++I)
    {
        auto Bone=[&](const TCHAR* Suffix){return Mesh.GetBoneIndex(JTSRobot::LegBone(I,Suffix));};
        auto& F=Feet[I];
        F.Hip=Bone(TEXT("Hip"));
        F.Upper=Bone(TEXT("Upper"));
        F.Knee=Bone(TEXT("Knee"));
        F.Lower=Bone(TEXT("Lower"));
        F.Tip=Bone(TEXT("Tip"));
        F.Ankle=Bone(TEXT("Ankle"));
        F.Pad=Bone(TEXT("Foot"));
        if (F.Hip<0 || F.Upper<0 || F.Knee<0 || F.Lower<0 || F.Tip<0 ||
            (Setup.Tier==EJTSRobotTier::Heavy && (F.Ankle<0 || F.Pad<0))) return;
    }
    BodyIndex=Indices.FindChecked(TEXT("J_Chassis"));
}

FVector UJTSMarsRobotMotionComponent::Stance(int32 Index) const
{
    const double Shrink=Setup.Tier==EJTSRobotTier::Light ? .12 : Setup.Tier==EJTSRobotTier::Medium ? .19 : .23;
    const double Reach=Setup.Tier==EJTSRobotTier::Light ? 4 : Setup.Tier==EJTSRobotTier::Medium ? 14 : 30;
    FVector Point=FVector(Index<2 ? Spread.X : -Spread.X,Index%2 ? Spread.Y : -Spread.Y,0)*(1-Shrink*Grade);
    // Give the uphill pair room to bend below the rail, with equal and opposite lateral offsets.
    Point.Y+=(Index%2 ? 1 : -1)*Reach*FMath::Max(0.f,Index<2 ? Uphill : -Uphill);
    return Point;
}

void UJTSMarsRobotMotionComponent::UpdateStride(float Dt,float Now)
{
    auto* Owner=GetOwner();
    const auto& P=Setup.Config();
    const auto& G=P.Gait(Setup.Tier);
    const auto& Actor=Owner->GetActorTransform();
    const FVector Origin=Actor.GetLocation();
    // Once the pad descends the old floor is no longer a valid IK contact.
    if(State.bInTransfer)
    {
        const FVector Delta=Origin-Previous;
        Previous=Origin;
        for(auto& Foot:Feet) Foot.Planted+=Delta;
        return;
    }
    const FVector Up=AJTSInteriorZone::GetGameplayUp(*Setup.Planet,Origin);
    const FVector Delta=FVector::VectorPlaneProject(Origin-Previous,Up);
    const float Vertical=(Origin-Previous).Dot(Up);
    Previous=Origin;
    const float Old=Speed;
    Speed=FMath::Min(float(Delta.Size()/Dt),float(G.Speed.Y));
    const FVector Forward=Owner->GetActorForwardVector();
    TurnRate=PreviousForward.IsNearlyZero() || Spread.IsNearlyZero() ? 0.f :
        FMath::Clamp(float(FMath::Atan2(Up.Dot(PreviousForward.Cross(Forward)),PreviousForward.Dot(Forward))/Dt),
            -FMath::DegreesToRadians(G.TurnDegreesPerSecond),FMath::DegreesToRadians(G.TurnDegreesPerSecond));
    PreviousForward=Forward;
    const float PaceSpeed=Speed+FMath::Abs(TurnRate)*Spread.Size2D();
    const bool bMoving=PaceSpeed>3, bHeavy=Setup.Tier==EJTSRobotTier::Heavy;
    const float Alpha=FMath::Clamp(PaceSpeed/G.TravelSpeed(),0.f,1.f);
    const int32 Groups=bHeavy ? 4 : 2;
    if (Speed>3) Travel=Delta.GetSafeNormal();
    const FVector Heading=Travel.IsNearlyZero() ? Owner->GetActorForwardVector() : Travel;
    const FTransform Frame=G.RigTransform*Actor;
    const bool bFirst=Spread.IsNearlyZero();
    if (bFirst)
    {
        // The authority also runs the phase clock when no visual rig is loaded.
        if (BodyIndex!=INDEX_NONE)
            for (const auto& Foot:Feet) Spread+=Rest[Foot.Tip].GetLocation().GetAbs()*.25;
        else Spread=FVector(G.RestHalfSize,0);
        Spread*=Frame.GetScale3D().GetAbs();
    }
    const double Probe=FMath::Max(Spread.X,Spread.Y);
    FJTSPlanetSurfaceHit Ahead,Behind;
    const FVector Across=Frame.GetUnitAxis(EAxis::X)*Probe;
    const bool bSampled=AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Origin+Across,Ahead) &&
        AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Origin-Across,Behind);
    const float RiseAcross=bSampled ? (Ahead.ImpactPoint-Behind.ImpactPoint).Dot(Up) : 0;
    const bool bStairs=FMath::Abs(RiseAcross)>4;
    const float Ramp=bFirst ? 1.f : Dt*9;
    const float Gradient=FMath::Clamp(RiseAcross/FMath::Max(1.f,2*P.MaxStep),-1.f,1.f);
    Uphill+=FMath::Clamp(Gradient-Uphill,-Ramp,Ramp);
    Grade=FMath::Clamp(Grade+(bStairs ? Ramp : -Ramp),0.f,1.f);
    if (bMoving)
    {
        const double Pace=FMath::Sqrt(Alpha);
        const double Safe=FMath::Max(1.,FMath::Min3(Spread.X,Spread.Y,FMath::Lerp(G.StrideCm.X,G.StrideCm.Y,Alpha))*(1-.55*Grade));
        // Slow shuffles and pivots need short, low steps. Limit the stance travel to leg reach.
        Cadence=FMath::Max(FMath::Lerp(G.Cadence.X*.28,G.Cadence.Y,Pace),PaceSpeed*(1.-1./Groups)/Safe);
        Cycle=FMath::Frac(Cycle+Dt*Cadence);
        Settle=0;
    }
    else
    {
        if (bStepping)
        {
            StopGroup=FMath::FloorToInt(Cycle*Groups);
            for (int32 I=0;I<4;++I)
            {
                auto& F=Feet[I];
                F.StopOffset=F.Offset-Stance(I);
                F.StopLift=F.ContactLift;
            }
        }
        Settle=FMath::Min(P.SettleTime,Settle+Dt);
    }
    bStepping=bMoving;
    if (Owner->HasAuthority()) State.Cycle=uint8(Cycle*256);
    else if (bMoving)
    {
        const float Error=FMath::UnwindDegrees((State.Cycle/256.f-Cycle)*360)/360;
        Cycle=FMath::Frac(1+Cycle+Error*FMath::Min(1.f,Dt*7));
    }
    const int32 Steps=JTSRobot::StepsAhead(Setup.Tier,bHeavy && Slope>=0 && bMoving ? 1.f : Alpha);
    const float Run=FMath::Max(1.f,P.TreadDepth)*Steps;
    Slope=0;
    if (AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Origin+Heading*Run,Ahead))
    {
        const float Rise=(Ahead.ImpactPoint-Origin).Dot(Up);
        if (FMath::Abs(Rise)<=P.MaxStep*Steps+3) Slope=FMath::RadiansToDegrees(FMath::Atan2(Rise,Run));
    }
    // Transfer weight along the actual acceleration, including braking and backing away.
    const float Drive=FMath::Clamp((Speed-Old)*G.AccelerationTime/(Dt*G.TravelSpeed()),-1.f,1.f);
    const float Response=1-FMath::Exp(-Dt*(bHeavy ? 9.f : 14.f));
    Lean=FMath::Lerp(Lean,float(Drive*Heading.Dot(Forward)),Response);
    Bank=FMath::Lerp(Bank,float(Drive*Heading.Dot(Up.Cross(Forward)))+TurnRate*Alpha*.16f,Response);
    if (!bMoving && Settle>=P.SettleTime) Lean=Bank=0;
    auto Body=JTSRobot::Tilt(Setup.Tier,G,Slope*Heading.Dot(Forward),Cycle,Alpha,0);
    const float Brace=Weapon.LegRaise*(1-.65f*Weapon.LegReach);
    Body.Pitch=FMath::Clamp(Body.Pitch-(bHeavy ? 2.2f : 4.5f)*Lean+(State.Leg<2 ? 1 : -1)*Brace*2.f,
        -double(G.PitchLimit),double(G.PitchLimit));
    Body.Roll+=Bank*(bHeavy ? 1.6f : 3.f)+(State.Leg%2 ? -1 : 1)*Brace*3.f;
    // Counterbalance the mass travelling around the rail. The contact frame of a
    // vertical slam must stay level so the hammer face meets the marked floor point.
    if (State.Action!=ERobotPoseAction::Slam)
        Body.Roll-=FMath::Sin(FMath::DegreesToRadians(Weapon.Sweep))*(bHeavy ? 2.6f : 1.8f);
    const bool bAtRest=!bMoving && Settle>=P.SettleTime && FMath::Abs(Weapon.Sweep)<.1f && Brace<=0;
    const float Blend=bAtRest ? 1.f : 1-FMath::Exp(-Dt*16.f);
    Tilt=FQuat::Slerp(Tilt,Body.Quaternion(),Blend).GetNormalized();
    const float Scale=FMath::Max(.01f,float(G.RigTransform.GetScale3D().Z));
    float Floor=-14;
    if (bHeavy)
    {
        FVector Pivot(0,0,47.4),Bit(0,0,23.6-P.DrillBelowPivot);
        if (const int32* Drill=Indices.Find(TEXT("J_BellyDrill")); Drill && BodyIndex!=INDEX_NONE)
        {
            Pivot=Rest[BodyIndex].GetLocation();
            Bit=Rest[*Drill].GetLocation()-FVector(0,0,P.DrillBelowPivot);
        }
        const FVector Tip=G.RigTransform.TransformPosition(Pivot+Tilt.RotateVector(Bit-Pivot));
        Floor=2-Tip.Z;
        FJTSPlanetSurfaceHit Under;
        if (AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Actor.TransformPosition(FVector(Tip.X,Tip.Y,0)),Under))
            Floor+=FMath::Max(0.,(Under.ImpactPoint-Origin).Dot(Up));
    }
    // Compression peaks just after touchdown, then relaxes before the next transfer.
    const float Contact=FMath::Frac(Cycle*Groups);
    const float Compression=Alpha*(bHeavy ? 3.6f : 1.8f)*FMath::Square(FMath::Max(0.f,1.f-FMath::Abs(Contact-.17f)*3.f));
    const float Desired=JTSRobot::ChassisHeight(G,Slope,Weapon.Crouch*Scale,Floor)-Compression;
    Lift=FMath::Max(Floor,Weapon.Crouch>0 && !bStairs ? Desired :
        FMath::FInterpTo(Lift-Vertical,Desired,Dt,bStairs ? 8.f : 22.f));
    if (BodyIndex==INDEX_NONE) return;
    for (int32 I=0;I<4;++I) UpdateFoot(I,bMoving,Up);
    if (bMoving)
    {
        // Balance the footprint with the airborne group. Only share the correction
        // across the other legs if the swing runs out of room on a riser or tight turn.
        FVector Excess=FVector::ZeroVector;
        for (const auto& F:Feet) Excess+=F.Offset;
        Excess-=Excess.GetClampedToMaxSize(4.); // one cm of free weight transfer
        int32 Airborne=4/Groups;
        for (int32 I=0;I<4;++I)
        {
            auto& F=Feet[I];
            if (F.Swing<0) continue;
            const FVector Center=Stance(I);
            const FVector Half=Center.GetAbs()*.52;
            const FVector Before=F.Offset;
            const FVector Correction=Excess/FMath::Max(1,Airborne);
            --Airborne;
            F.Offset=(Before-Correction).ComponentMax(Center-Half).ComponentMin(Center+Half);
            Excess+=F.Offset-Before;
        }
        if (!Excess.IsNearlyZero())
            for (auto& F:Feet) F.Offset-=Excess*.25;
    }
    PlantFeet(Frame,Up,Floor,bMoving);
}

void UJTSMarsRobotMotionComponent::UpdateFoot(int32 Index,bool bWalking,const FVector& Up)
{
    auto& F=Feet[Index];
    const auto& P=Setup.Config();
    const auto& G=P.Gait(Setup.Tier);
    const FTransform Frame=G.RigTransform*GetOwner()->GetActorTransform();
    const FVector Center=Stance(Index);
    const int32 Groups=Setup.Tier==EJTSRobotTier::Heavy ? 4 : 2;
    const float Span=1.f/Groups, Phase=JTSRobot::PhaseOffset(Setup.Tier,Index);
    float Swing=-1;
    FVector Delta=FVector::ZeroVector;
    F.Lift=0;
    if (bWalking)
    {
        const float Local=FMath::Frac(1+Cycle-Phase), Half=(1-Span)/Cadence*.5f;
        const FVector Radial=Frame.TransformVectorNoScale(Center);
        const FVector Neutral=Frame.GetLocation()+Radial;
        const FVector FootVelocity=Travel*Speed+Up.Cross(Radial)*TurnRate;
        Swing=JTSRobot::Swing(Setup.Tier,Index,Cycle);
        if (Swing>=0)
        {
            const float Remaining=(Span-Local)/Cadence;
            const FVector Target=Neutral+Travel*(Speed*(Remaining+Half))+
                Radial.RotateAngleAxis(FMath::RadiansToDegrees(TurnRate*(Remaining+Half)),Up)-Radial;
            FJTSPlanetSurfaceHit Ground;
            const FVector Landing=AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Target,Ground) ? Ground.ImpactPoint : Target;
            if (!F.bInitialized || F.Swing<0 || Swing<F.Swing) F.Departure=F.bInitialized ? F.Planted : Neutral;
            F.Arc=FMath::Lerp(F.Departure,Landing,FMath::SmoothStep(0.f,1.f,Swing));
            Delta=Frame.InverseTransformVectorNoScale(F.Arc-Neutral);
            const float Height=FMath::Clamp(float(FootVelocity.Size()/G.TravelSpeed()),.18f,1.f);
            const float Arc=4.f*Swing*(1.f-Swing);
            F.Lift=Arc*Arc*G.Lift*FMath::Max(Grade,Height*(Groups==4 ? .42f : .66f));
        }
        else
        {
            // Keep the support foot fixed in world space until lift-off. Reacquire after
            // landing, a network correction or a change of stair footprint.
            const FVector Anchor=F.Planted-Neutral;
            const FVector Predicted=FootVelocity*(Half-(Local-Span)/Cadence);
            const bool bLocked=F.bInitialized && F.Swing<0 && FVector::VectorPlaneProject(Anchor,Up).Size()<Spread.Size2D();
            Delta=Frame.InverseTransformVectorNoScale(bLocked ? Anchor : Predicted);
        }
    }
    else if (Settle<P.SettleTime)
    {
        const int32 Order=(FMath::RoundToInt(Phase*Groups)-StopGroup+Groups)%Groups;
        const float U=FMath::Clamp(Settle/P.SettleTime*Groups-Order,0.f,1.f);
        const float Weight=1-FMath::SmoothStep(0.f,1.f,U);
        Delta=F.StopOffset*Weight;
        F.Lift=F.StopLift*Weight;
        if (U>0 && U<1 && (F.StopOffset.Size()>P.SettleThreshold || F.StopLift>.1f) && Weapon.LegRaise<=0)
        {
            Swing=U;
            F.Lift+=FMath::Sin(PI*U)*FMath::Min(5.5f,float(F.StopOffset.Size()*.3));
        }
    }
    F.Swing=Swing;
    F.Offset=Center+Delta;
    for (int32 Axis=0;Axis<2;++Axis)
        F.Offset[Axis]=Center[Axis]*FMath::Clamp(F.Offset[Axis]/Center[Axis],.48,1.52);
    F.Offset.Z=0;
}

void UJTSMarsRobotMotionComponent::PlantFeet(const FTransform& Frame,const FVector& Up,float Floor,bool bWalking)
{
    // Fit all four rigid chains together. On high risers lower the chassis before
    // reducing the footprint symmetrically. Never pull just the rear legs forward.
    const FVector Pivot=Rest[BodyIndex].GetLocation();
    const double Scale=Frame.GetScale3D().GetAbsMin();
    double Ceiling=BIG_NUMBER;
    for (int32 Attempt=0;Attempt<=6;++Attempt)
    {
        Ceiling=BIG_NUMBER;
        for (auto& F:Feet)
        {
            const FVector Probe=Frame.GetLocation()+Frame.TransformVectorNoScale(F.Offset)*(1-.08*Attempt);
            FJTSPlanetSurfaceHit Ground;
            const bool bHit=AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Probe,Ground);
            F.Normal=bHit ? Ground.ImpactNormal.GetSafeNormal(UE_SMALL_NUMBER,Up) : Up;
            F.Planted=bHit ? Ground.ImpactPoint : Probe;
            F.ContactLift=bWalking && F.Swing>=0 ? FMath::Max(F.Lift*.25,(F.Arc-F.Planted).Dot(Up)+F.Lift) : F.Lift;
            F.Planted+=Up*F.ContactLift;
            F.bInitialized=true;
            const FVector H=Rest[F.Hip].GetLocation(), K=Rest[F.Knee].GetLocation(), Tip=Rest[F.Tip].GetLocation();
            const FVector End=F.Ankle>=0 ? Rest[F.Ankle].GetLocation() : Tip;
            const FVector Hip=Frame.TransformPosition(Pivot+Tilt.RotateVector(H-Pivot));
            const FVector Pad=FQuat::FindBetweenNormals(Up,F.Normal).RotateVector(Frame.TransformVector(End-Tip));
            const FVector D=F.Planted+Pad-Hip;
            const double Reach=((K-H).Size()+(End-K).Size()-.01)*Scale;
            Ceiling=FMath::Min(Ceiling,D.Dot(Up)+FMath::Sqrt(FMath::Max(0.,Reach*Reach-FVector::VectorPlaneProject(D,Up).SizeSquared())));
        }
        if (Ceiling>=Floor) break;
    }
    Lift=FMath::Max(Floor,FMath::Min(Lift,float(Ceiling)));
}

namespace
{
    FTransform RobotPivot(const FVector& Old,const FVector& New,const FQuat& Rotation)
    {
        return FTransform(Rotation,New-Rotation.RotateVector(Old));
    }
}

void UJTSMarsRobotMotionComponent::PoseLeg(int32 Index,TArray<FTransform>& Pose,const FTransform& Frame,const FTransform& Chassis)
{
    const auto& F=Feet[Index];
    if (!F.bInitialized) return;
    const FVector H=Rest[F.Hip].GetLocation(), K=Rest[F.Knee].GetLocation(), Tip=Rest[F.Tip].GetLocation();
    const bool bClaws=F.Ankle>=0 && F.Pad>=0;
    const FVector End=bClaws ? Rest[F.Ankle].GetLocation() : Tip;
    const FVector Hip=Chassis.TransformPosition(H);
    FVector Goal=Frame.InverseTransformPosition(F.Planted);
    FQuat Pad=FQuat::FindBetweenNormals(FVector::UpVector,Frame.InverseTransformVectorNoScale(F.Normal).GetSafeNormal());
    if (Weapon.LegRaise>0 && State.Leg==Index)
    {
        const FVector Axis=FRotator(0,State.StrikeYaw,0).Vector();
        Goal+=FVector::UpVector*(Weapon.LegRaise*H.Z*.8)+Axis*(Weapon.LegReach*((K-H).Size()+(End-K).Size()));
        Pad=FQuat::Identity;
    }
    if (bClaws) Goal-=Pad.RotateVector(Tip-End);
    const bool bStrike=Weapon.LegRaise>0 && State.Leg==Index;
    if (F.Swing>=0 || bStrike)
    {
        const double Gap=Setup.Tier==EJTSRobotTier::Heavy ? 28.2 : Setup.Tier==EJTSRobotTier::Medium ? 26.5 : 25.5;
        const double Ground=Frame.InverseTransformPosition(F.Planted).Z+End.Z-Tip.Z+(.6-F.ContactLift)/Frame.GetScale3D().Z;
        Goal.Z=FMath::Max(Ground,FMath::Min(Goal.Z,Hip.Z-Gap));
    }
    const double A=(K-H).Size(), B=(End-K).Size();
    // A high tread can turn the bind pole inward. Intersect the two link spheres
    // with a sagittal plane outside the midline, keeping the knee below the weapon.
    const FVector D=Chassis.InverseTransformVector(Goal-Hip);
    const double Y=FMath::Sign(H.Y)*6.5-H.Y;
    const double Plane=FMath::Max(.01,D.X*D.X+D.Z*D.Z);
    const double Along=(D.SizeSquared()+A*A-B*B)*.5-Y*D.Y;
    const double Ratio=Along/Plane;
    const double Arc=FMath::Sign(H.X)*FMath::Sqrt(FMath::Max(0.,(A*A-Y*Y-Along*Ratio)/Plane));
    const FVector Bend(D.X*Ratio-D.Z*Arc,Y,D.Z*Ratio+D.X*Arc);
    const double Weight=FMath::SmoothStep(-39.,-29.,D.Z)*(1-FMath::SmoothStep(43.,56.,D.Size()));
    const FVector Pole=Chassis.TransformVector(FMath::Lerp(K-H,Bend,Weight));
    auto Solution=JTSRobot::Solve(Hip,Pole,Goal,A,B);
    if (bStrike)
    {
        const FVector Up=GetOwner()->GetActorUpVector();
        for (int32 Try=0;Try<4;++Try)
        {
            const FVector Point=Frame.TransformPosition(Solution.End+Tip-End);
            FJTSPlanetSurfaceHit Ground;
            if (!AJTSInteriorZone::ProjectGameplayGround(Setup.Planet,Point,Ground) || (Point-Ground.ImpactPoint).Dot(Up)>=-.001) break;
            Goal=Frame.InverseTransformPosition(Ground.ImpactPoint+Up*1.2)+End-Tip;
            Solution=JTSRobot::Solve(Hip,Chassis.TransformVector(K-H),Goal,(K-H).Size(),(End-K).Size());
        }
    }
    const FTransform Upper=RobotPivot(H,Hip,FQuat::FindBetweenVectors(K-H,Solution.Knee-Hip));
    const FTransform Lower=RobotPivot(K,Solution.Knee,FQuat::FindBetweenVectors(End-K,Solution.End-Solution.Knee));
    Pose[F.Hip]=Rest[F.Hip]*Upper;
    Pose[F.Upper]=Rest[F.Upper]*Upper;
    Pose[F.Knee]=Rest[F.Knee]*Lower;
    Pose[F.Lower]=Rest[F.Lower]*Lower;
    Pose[F.Tip]=Rest[F.Tip]*Lower;
    if (bClaws)
    {
        const FTransform Foot=RobotPivot(End,Solution.End,Pad);
        Pose[F.Ankle]=Rest[F.Ankle]*Foot;
        Pose[F.Pad]=Rest[F.Pad]*Foot;
        Pose[F.Tip]=Rest[F.Tip]*Foot;
    }
}

void UJTSMarsRobotMotionComponent::ApplyPose(USkeletalMeshComponent& Mesh)
{
    if (!bBound || BodyIndex==INDEX_NONE || !Mesh.GetSkeletalMeshAsset()) return;
    auto& Pose=Mesh.GetEditableComponentSpaceTransforms();
    if (Pose.Num()!=Rest.Num()) return;
    EvaluatePose(Pose,Mesh.GetComponentTransform());
    if(Setup.bFleet && !Mounts.IsEmpty() && !Mounts.Contains(nullptr))
    {
        const bool Melee=State.bBlade || State.bHammer || State.Action!=ERobotPoseAction::Ranged;
        const int32 Tool=Setup.Tier==EJTSRobotTier::Medium ? Setup.Weapons.IndexOfByKey(JTSShop::Laser) : 0;
        for(int32 I=0;I<Mounts.Num();++I)
            Mounts[I]->SetVisibility(!Melee || I!=Tool);
        // Restore the rig's flipping carriage and telescoping tool only for the strike.
        static const FName Stock[]={TEXT("J_Weapon_FrontGun"),TEXT("J_FixedLaser"),TEXT("J_CrystalCannon"),
            TEXT("J_Pitch"),TEXT("J_HammerSleeve1"),TEXT("J_HammerSleeve2"),TEXT("J_HammerHead")};
        for(int32 I=0;I<UE_ARRAY_COUNT(Stock);++I)
        {
            if(Melee && I>=3)continue;
            const FName Name=Stock[I];
            if(const int32* Index=Indices.Find(Name)) Pose[*Index].SetScale3D(FVector::ZeroVector);
        }
    }
}

void UJTSMarsRobotMotionComponent::EvaluatePose(TArray<FTransform>& Pose,const FTransform& Frame)
{
    const FVector Offset=Frame.InverseTransformVector(GetOwner()->GetActorUpVector()*Lift);
    const FVector Pivot=Rest[BodyIndex].GetLocation();
    const FTransform Chassis=RobotPivot(Pivot,Pivot+Offset,Tilt);
    Pose=Rest;
    auto Apply=[&](FName Name,const FTransform& Delta)
    {
        if (const int32* Bone=Indices.Find(Name)) Pose[*Bone]=Rest[*Bone]*Delta;
    };
    Apply(TEXT("J_Chassis"),Chassis);
    Apply(TEXT("J_BellyPod"),Chassis);
    Apply(TEXT("J_RingRail"),Chassis);
    const FVector Core=Rest[Indices.FindChecked(TEXT("J_HoverCore"))].GetLocation();
    const float Spin=FMath::Fmod(Clock(),8.f)*PI;
    // The free-floating core keeps its own vertical even as the chassis leans into a stair.
    Apply(TEXT("J_HoverCore"),FTransform(Offset));
    Apply(TEXT("J_HeadHalo"),RobotPivot(Core,Core+Offset,FQuat(FVector::UpVector,-Spin*.5f)));
    if (const int32* Drill=Indices.Find(TEXT("J_BellyDrill")))
    {
        const FVector Center=Rest[*Drill].GetLocation();
        Apply(TEXT("J_BellyDrill"),RobotPivot(Center,Center,FQuat(FVector::UpVector,Spin*2))*Chassis);
    }
    for (int32 I=0;I<4;++I) PoseLeg(I,Pose,Frame,Chassis);

    const FVector Aim=Frame.InverseTransformPosition(GetOwner()->GetActorTransform().TransformPosition(LocalAim));
    auto AimGun=[&](FName Name)
    {
        const int32* Bone=Indices.Find(Name);
        if (!Bone) return;
        const FVector Start=Rest[*Bone].GetLocation();
        const FVector Muzzle=Chassis.TransformPosition(Start);
        FRotator Look=(Aim-Muzzle).Rotation();
        Look.Pitch=FMath::Clamp(Look.Pitch,-65.,65.);
        Apply(Name,LocalAim.IsNearlyZero(2) ? Chassis : RobotPivot(Start,Muzzle,Look.Quaternion()));
    };
    if(Setup.bFleet && Setup.Tier==EJTSRobotTier::Light)
    {
        const FName Joint(TEXT("J_Weapon_FrontGun"));
        if(const int32* I=Indices.Find(Joint))
        {
            const FVector Pin=Rest[*I].GetLocation();
            Apply(Joint,RobotPivot(Pin,Pin,FQuat(FVector::UpVector,FMath::DegreesToRadians(Weapon.Sweep)))*Chassis);
        }
    }
    else AimGun(TEXT("J_Weapon_FrontGun"));
    AimGun(TEXT("J_FixedLaser"));
    if (State.Action==ERobotPoseAction::Ranged) AimGun(TEXT("J_CrystalCannon"));
    const int32* Pitch=Indices.Find(TEXT("J_Pitch"));
    if (!Pitch) return;
    const FTransform Carriage=FTransform(FQuat(FVector::UpVector,FMath::DegreesToRadians(Weapon.Sweep)))*Chassis;
    Apply(TEXT("J_RingCarriage"),Carriage);
    if (Setup.Tier==EJTSRobotTier::Heavy && State.Action!=ERobotPoseAction::Ranged)
    {
        Apply(TEXT("J_RingRail"),Carriage);
        Apply(TEXT("J_CrystalCannon"),Carriage);
    }
    const FVector Slide(0,Weapon.Slide,0);
    Apply(TEXT("J_Outer_slide"),FTransform(Slide/3)*Carriage);
    Apply(TEXT("J_Inner_slide"),FTransform(Slide*(2./3))*Carriage);
    Apply(TEXT("J_Axle"),FTransform(Slide)*Carriage);
    const FVector Bearing=Rest[*Pitch].GetLocation();
    FQuat Flip(FVector::RightVector,FMath::DegreesToRadians(Weapon.Flip));
    if (State.Action==ERobotPoseAction::Ranged && !State.bBlade && !LocalAim.IsNearlyZero(2))
    {
        const FVector Look=Carriage.InverseTransformPosition(Aim)-Bearing;
        Flip=FRotator(FMath::Clamp(Look.Rotation().Pitch,-35.,35.),0,0).Quaternion();
    }
    const FTransform WeaponFrame=RobotPivot(Bearing,Bearing+Slide,Flip)*Carriage;
    Apply(TEXT("J_Pitch"),WeaponFrame);
    const FVector Stroke(-Weapon.Extension,0,0);
    Apply(TEXT("J_HammerSleeve1"),FTransform(Stroke/3)*WeaponFrame);
    Apply(TEXT("J_HammerSleeve2"),FTransform(Stroke*(2./3))*WeaponFrame);
    Apply(TEXT("J_HammerHead"),FTransform(Stroke)*WeaponFrame);
}
