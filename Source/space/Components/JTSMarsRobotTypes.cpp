#include "space/Components/JTSMarsRobotTypes.h"

using ETierRobot = EJTSRobotTier;
using ERobotMove = EJTSRobotAction;

UJTSMarsRobotProfile::UJTSMarsRobotProfile()
{
    Medium.RestHalfSize = {33.59375,33.53882};
    Medium.StrideCm = {100,130};
    Medium.Cadence = {2.2,2.8};
    Medium.Speed = {360,420};
    Medium.DriveScale = .85f;
    Medium.AccelerationTime = .46f;
    Medium.TurnDegreesPerSecond = 205.f;
    Medium.Lift = 30;
    Medium.SlideCm = -12.7f;
    Medium.RigTransform.SetScale3D(FVector(1.4));
    Medium.PitchLimit = 10;
    Medium.Range = 1650;
    Medium.ShotInterval = .12f;
    Medium.ShotDamage = .24f;
    Medium.LaserDPS = .35f;
    Medium.HitExtent = FVector(56,52,65);
    Heavy.RestHalfSize = {23.97461,29.15649};
    Heavy.StrideCm = {160,200};
    Heavy.Cadence = {.8,1.1};
    Heavy.Speed = {180,230};
    Heavy.DriveScale = 1.f;
    Heavy.AccelerationTime = .65f;
    Heavy.TurnDegreesPerSecond = 135.f;
    Heavy.Lift = 45;
    Heavy.SlideCm = 14.f;
    Heavy.RigTransform.SetScale3D(FVector(2.1));
    Heavy.PitchLimit = 5;
    Heavy.StairClearance = 35;
    Heavy.Range = 1900;
    Heavy.ShotInterval = 1.45f;
    Heavy.ShotDamage = .85f;
    Heavy.LaserDPS = .8f;
    Heavy.HitExtent = FVector(80,75,92);
    // Damage defaults are placeholders. Encounter tuning belongs to the profile.
    Poke = FJTSRobotStrike(.25f,.15f,.30f,1,105);
    Sweep = FJTSRobotStrike(.45f,.25f,.55f,3,0);
    Slam = FJTSRobotStrike(.90f,.25f,.85f,6,180);
    HammerSwing = FJTSRobotStrike(.55f,.25f,.55f,4,390);
    Kick = FJTSRobotStrike(.50f,.20f,.50f,3,550);
}

const FJTSRobotGait& UJTSMarsRobotProfile::Gait(EJTSRobotTier Tier) const
{
    return Tier==ETierRobot::Heavy ? Heavy : Tier==ETierRobot::Medium ? Medium : Light;
}

FJTSRobotStrike UJTSMarsRobotProfile::Strike(EJTSRobotAction Action) const
{
    switch (Action)
    {
    case ERobotMove::Poke: return Poke;
    case ERobotMove::Sweep: return Sweep;
    case ERobotMove::Reverse: return FJTSRobotStrike(0,Sweep.Active,Sweep.Recovery,Sweep.Damage,Sweep.KnockbackCm);
    case ERobotMove::Stow: return FJTSRobotStrike(Sweep.Windup,0,0,0,0);
    case ERobotMove::Slam: return Slam;
    case ERobotMove::Kick: return Kick;
    case ERobotMove::HammerSwing: return HammerSwing;
    case ERobotMove::DrawHammer:
    case ERobotMove::StowHammer: return FJTSRobotStrike(HammerFlipTime,0,0,0,0);
    default: return {};
    }
}

EJTSRobotPhase FJTSRobotStrike::Phase(float Age) const
{
    if (Age < Windup) return EJTSRobotPhase::Windup;
    if (Age < Windup+Active) return EJTSRobotPhase::Active;
    if (Age < Duration()) return EJTSRobotPhase::Recovery;
    return EJTSRobotPhase::Ready;
}

EJTSRobotPhase FJTSRobotState::Phase(const UJTSMarsRobotProfile& Profile, float Now) const
{
    return Profile.Strike(Action).Phase(FMath::Max(0.f,Now-Started));
}

float FJTSRobotState::HammerApproachRange(const UJTSMarsRobotProfile& P,float Now) const
{
    // A successful shock pushes the target out of reach. Close the gap for one swing
    // before allowing another slam. The timeout also covers blocked paths.
    const bool bFollowUp=Action==ERobotMove::HammerIdle && LastHeavy==ERobotMove::Slam && Now-Started<P.HammerChaseTime;
    return bFollowUp ? P.HammerSwingRange : P.SlamRange;
}

bool FJTSRobotState::Decide(const UJTSMarsRobotProfile& P, EJTSRobotTier Tier, float Now, float D,
                          bool bRearBlocked, bool bBlindSpot, uint8 ClosestLeg,float LateralSpeed)
{
    if (Tier==ETierRobot::Light)
        bRetreat = bRetreat ? D<=P.RetreatEnd : D<P.RetreatStart;
    auto Start = [&](EJTSRobotAction Next)
    {
        Action=Next;
        Started=Now;
        Leg=ClosestLeg;
        return true;
    };
    if (Tier==ETierRobot::Heavy)
    {
        if (!CanMove())
        {
            if (Phase(P,Now)!=EJTSRobotPhase::Ready) return false;
            if (Action==ERobotMove::StowHammer)
            {
                bHammer=false;
                return Start(ERobotMove::Ranged);
            }
            const bool bDraw=Action==ERobotMove::DrawHammer;
            if (Action==ERobotMove::Slam || Action==ERobotMove::HammerSwing) LastHeavy=Action;
            bHammer=true;
            if (D!=BIG_NUMBER && D>P.StowHammerRange) return Start(ERobotMove::StowHammer);
            if (!bDraw) return Start(ERobotMove::HammerIdle);
        }
        if (!bHammer) return D<=P.DrawHammerRange && Start(ERobotMove::DrawHammer);
        // Losing sight is not evidence that the player crossed the outer threshold.
        if (D==BIG_NUMBER) return Action!=ERobotMove::HammerIdle && Start(ERobotMove::HammerIdle);
        if (D>P.StowHammerRange) return Start(ERobotMove::StowHammer);
        if (Action==ERobotMove::HammerIdle && Now-Started<P.HammerPause) return false;
        if (D<P.KickRange || bBlindSpot) return Start(ERobotMove::Kick);
        const bool bInArc=D>=P.HammerSwingMin && D<=P.HammerSwingRange;
        if (bInArc && (LastHeavy==ERobotMove::Slam ||
            (LastHeavy!=ERobotMove::HammerSwing && (D<=320 || FMath::Abs(LateralSpeed)>=P.StrafeSpeed))))
            return Start(ERobotMove::HammerSwing);
        if (D<=HammerApproachRange(P,Now)) return Start(ERobotMove::Slam);
        return Action!=ERobotMove::HammerIdle && Start(ERobotMove::HammerIdle);
    }
    if (Action!=ERobotMove::Ranged)
    {
        if (Phase(P,Now)!=EJTSRobotPhase::Ready) return false;
        if (Action==ERobotMove::Stow) bBlade=false;
        if (Action==ERobotMove::Sweep || Action==ERobotMove::Reverse) bBlade=true;
        if (Action==ERobotMove::Sweep && D<P.ComboRange) return Start(ERobotMove::Reverse);
        if (bBlade && D>P.StowRange) return Start(ERobotMove::Stow);
        return Start(ERobotMove::Ranged);
    }
    if (Tier==ETierRobot::Light && D<P.PokeRange && bRearBlocked)
        return Start(ERobotMove::Poke);
    if (Tier==ETierRobot::Medium)
    {
        if (bBlade && D>P.StowRange) return Start(ERobotMove::Stow);
        if (D<P.SweepRange) return Start(ERobotMove::Sweep);
    }
    return false;
}

FName JTSRobot::LegBone(int32 Index, const TCHAR* Suffix)
{
    static const TCHAR* Tags[] = {TEXT("FL"),TEXT("FR"),TEXT("BL"),TEXT("BR")};
    return FName(*FString::Printf(TEXT("J_Leg_%s_%s"),Tags[Index],Suffix));
}

float JTSRobot::PhaseOffset(EJTSRobotTier Tier,int32 Leg)
{
    constexpr float Crawl[]={0,.5f,.75f,.25f};
    constexpr float Trot[]={0,.5f,.5f,0};
    return Tier==ETierRobot::Heavy ? Crawl[Leg] : Trot[Leg];
}

float JTSRobot::Swing(EJTSRobotTier Tier,int32 Leg,float Cycle)
{
    const float Local=FMath::Frac(Cycle+1.f-PhaseOffset(Tier,Leg));
    const float Span=Tier==ETierRobot::Heavy ? .25f : .5f;
    return Local<Span ? Local/Span : -1.f;
}

int32 JTSRobot::StepsAhead(EJTSRobotTier Tier,float SpeedAlpha)
{
    if (Tier==ETierRobot::Medium) return 1;
    return (Tier==ETierRobot::Heavy ? 2 : 1)+(SpeedAlpha>.65f ? 1 : 0);
}

FRotator JTSRobot::Tilt(EJTSRobotTier Tier,const FJTSRobotGait& G,float Slope,float Cycle,float Speed,float Accel)
{
    float Pitch=Slope, Roll=0;
    if (Tier==ETierRobot::Medium) Pitch-=7.f*FMath::Clamp(Accel,0.f,1.f);
    if (Tier==ETierRobot::Heavy)
    {
        Pitch+=2.f*FMath::Cos(4*PI*Cycle)*Speed;
        Roll=4.f*FMath::Sin(2*PI*Cycle)*Speed;
    }
    return FRotator(FMath::Clamp(Pitch,-G.PitchLimit,G.PitchLimit),0,Roll);
}

float JTSRobot::ChassisHeight(const FJTSRobotGait& G,float Slope,float Crouch,float DrillFloor)
{
    return FMath::Max((Slope>2 ? G.StairClearance : 0.f)-Crouch,DrillFloor);
}

FJTSRobotLegSolution JTSRobot::Solve(const FVector& Hip,const FVector& Bend,const FVector& Goal,double A,double B)
{
    // All vectors are in the rig's local gravity frame. Never scale a rigid link.
    const FVector Axis=(Goal-Hip).GetSafeNormal(UE_SMALL_NUMBER,FVector::DownVector);
    FVector Pole=FVector::VectorPlaneProject(Bend,Axis).GetSafeNormal();
    if (Pole.IsNearlyZero())
    {
        FVector Other;
        Axis.FindBestAxisVectors(Pole,Other);
    }
    A=FMath::Max(.01,A);
    B=FMath::Max(.01,B);
    const double D=FMath::Clamp((Goal-Hip).Size(),FMath::Abs(A-B)+.001,A+B-.001);
    const double X=(A*A-B*B+D*D)/(2*D);
    return {Hip+Axis*X+Pole*FMath::Sqrt(FMath::Max(0.,A*A-X*X)), Hip+Axis*D};
}

FVector JTSRobot::Launch(const FVector& Away,const FVector& Up,float Gravity,float Distance)
{
    if (Distance<=0) return FVector::ZeroVector;
    const float Flight=FMath::Clamp(Distance/900.f,.32f,.68f);
    FVector Dir=FVector::VectorPlaneProject(Away,Up).GetSafeNormal();
    if (Dir.IsNearlyZero()) { FVector Other; Up.FindBestAxisVectors(Dir,Other); }
    return Dir*(Distance/Flight)+Up*(.5f*FMath::Abs(Gravity)*Flight);
}

bool JTSRobot::InSweep(float Yaw,float Start,float End,float HalfWidth)
{
    return Yaw>=FMath::Min(Start,End)-HalfWidth && Yaw<=FMath::Max(Start,End)+HalfWidth;
}

FVector JTSRobot::ImpactOffset(const FJTSRobotGait& Gait)
{
    // Projection of the extended hammer face after the ring turns clear of the front claw.
    return Gait.RigTransform.TransformPosition(FVector(12.04,46.6,0).RotateAngleAxis(-43,FVector::UpVector));
}

float JTSRobot::ShockReach(const UJTSMarsRobotProfile& Profile,float Age)
{
    const float T=(Age-Profile.Slam.Windup)/FMath::Max(.001f,Profile.Slam.Active);
    return Profile.ShockRadius*FMath::Clamp((T-.3f)/.7f,0.f,1.f);
}
