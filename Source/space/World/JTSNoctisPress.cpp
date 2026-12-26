#include "space/World/JTSNoctisRig.h"
#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "Components/BoxComponent.h"
#include "Components/AudioComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "GameFramework/PlayerController.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

// Evaluate distance on the same moving frame as the encounter. Keep the mixer
// responsible for panning, including for sounds attached to moving bones.
float NoctisPose::ListenerGain(UWorld* World,const FVector& Location)
{
    float Gain=0.f;
    for (auto It=World->GetPlayerControllerIterator(); It; ++It)
    {
        auto* PC=It->Get();
        if (!PC || !PC->IsLocalController()) continue;
        FVector Ear,Front,Right;
        PC->GetAudioListenerPosition(Ear,Front,Right);
        Gain=FMath::Max(Gain,float(1.-FMath::SmoothStep(420.,4270.,FVector::Distance(Ear,Location))));
    }
    return Gain;
}

void UJTSNoctisComponent::Sound(uint8 Index,FVector Local,float Volume,float Pitch)
{
    if (GetNetMode()==NM_DedicatedServer || !Foley.IsValidIndex(Index)) return;
    const FVector Site=ArenaFrame().TransformPosition(Local);
    if (!CueAttenuation)
    {
        CueAttenuation=NewObject<USoundAttenuation>(this);
        CueAttenuation->Attenuation.bSpatialize=true;
        CueAttenuation->Attenuation.bAttenuate=false;
        CueAttenuation->Attenuation.bEnableReverbSend=false;
    }
    Volume*=NoctisPose::ListenerGain(GetWorld(),Site);
    if (Volume<.005f) return;
    if (Index==NoctisPose::Furnace || Index==NoctisPose::Exhaust)
    {
        if (auto* Audio=UGameplayStatics::SpawnSoundAttached(Foley[Index],GetOwner()->GetRootComponent(),NAME_None,
            Local,EAttachLocation::KeepRelativeOffset,true,Volume,Pitch,0.f,CueAttenuation))
            Audio->FadeOut(Index==NoctisPose::Furnace?2.5f:.68f,0.f);
        return;
    }
    UGameplayStatics::SpawnSoundAtLocation(this,Foley[Index],Site,FRotator::ZeroRotator,Volume,Pitch,0.f,CueAttenuation);
}

namespace NoctisPose
{
static FVector Bearing(double A) { return FVector(FMath::Cos(A),FMath::Sin(A),0); }

// Solve the rigid two-link chain, leaving any extra travel to the nested shoe.
static FVector Arm(FRig& Rig,bool Left,const FTransform& Body,FVector Target,FVector EndDir,double Bend)
{
    const FName Upper=Left?TEXT("boomL"):TEXT("boomR");
    const FName Lower=Left?TEXT("elbowL"):TEXT("elbowR");
    const FName Tool=Left?TEXT("hammerL"):TEXT("hammerR");
    const FTransform A=Rig.Ref(Upper), B=Rig.Ref(Lower), C=Rig.Ref(Tool);
    const FVector U=B.GetLocation()-A.GetLocation(), V=C.GetLocation()-B.GetLocation();
    const double Sign=FMath::Sign(A.GetLocation().Y);
    const FVector Face(-19,Sign*(Left?47:73),-625);
    const FVector Base=Body.TransformPosition(A.GetLocation());
    const FVector Delta=Target-Base;
    const FVector Dir=Delta.GetSafeNormal();
    const double L=FMath::Clamp(Delta.Size(),FMath::Abs(U.Size()-V.Size())+80.,U.Size()+V.Size()-6.);
    const double X=(U.SizeSquared()-V.SizeSquared()+L*L)/(2.*L);
    const FVector Pole=Body.TransformVectorNoScale(FVector(-Bend,Sign,.25));
    const FVector Out=FVector::VectorPlaneProject(Pole,Dir).GetSafeNormal();
    const FVector Joint=Base+Dir*X+Out*FMath::Sqrt(FMath::Max(0.,U.SizeSquared()-X*X));
    const FVector Pivot=Base+Dir*L;
    auto Orient=[&](FVector Ref,FVector Aim)
    {
        return FQuat::FindBetweenNormals(Body.TransformVectorNoScale(Ref).GetSafeNormal(),Aim.GetSafeNormal())*Body.GetRotation();
    };
    Rig.Set(Upper,FTransform(Orient(U,Joint-Base)*A.GetRotation(),Base));
    Rig.Set(Lower,FTransform(Orient(V,Pivot-Joint)*B.GetRotation(),Joint));
    Rig.Set(Tool,FTransform(Orient(Face,EndDir)*C.GetRotation(),Pivot));
    return Pivot+EndDir.GetSafeNormal()*Face.Size();
}
}

void UJTSNoctisComponent::PoseMachine(double Time)
{
    using namespace NoctisPose;
    using M=ENocAction;
    auto* Boss=Room()->ActiveBoss.Get();
    auto& P=Performance->Press;
    const bool Final=Committed() || bDropped;
    if (!IsValid(Boss) || !Boss->Mesh->GetSkeletalMeshAsset()) return;
    if (Action==M::Idle && !bDropped)
    {
        if (auto* Skin=P.Rig.Skin.Get())
        {
            Skin->SetVisibility(false);
            Boss->Mesh->SetHiddenInGame(false);
        }
        return;
    }
    const FTransform Frame=ArenaFrame();
    if (LastBoss.Get()!=Boss || !P.Rig.Skin.IsValid())
    {
        LastBoss=Boss;
        P=FPress();
        P.Rig.Init(Boss,Boss->Mesh->GetSkeletalMeshAsset());
        // Keep original movement blockers. Only the articulated visibility
        // targets need to follow this pose on server and client.
        for (auto* Box:TInlineComponentArray<UBoxComponent*>(Boss))
            if (Box->GetAttachParent()==Boss->Mesh && Box->GetCollisionResponseToChannel(ECC_Pawn)!=ECR_Block)
                Box->AttachToComponent(P.Rig.Skin.Get(),FAttachmentTransformRules::KeepRelativeTransform,Box->GetAttachSocketName());
    }
    auto& R=P.Rig;
    auto* Skin=R.Skin.Get();
    Boss->Mesh->SetHiddenInGame(true);
    Skin->SetVisibility(true);
    Skin->SetWorldTransform(Frame);
    const bool Sweep=Action==M::Low || Action==M::High;
    const bool Outer=Action==M::High;
    const bool Wave=Action==M::Wave || Action==M::Double;
    const bool Wet=Action==M::Flood || Action==M::Current;
    const bool Trapped=Action==M::Clamp;
    const bool Slam=Action==M::Press || Action==M::Aim || Action==M::Second || Trapped;
    const bool Gun=IsVolley(Action);
    const bool Return=Action==M::FollowUp || Action==M::Second;
    const double Dt=FMath::Clamp(Time-P.LastTime,.0,.1);
    const double T=FMath::Max(0.,Time-ActionStart);
    const double Left=ActionEnd-Time;
    const auto Ease=[](double A,double B,double Value){return FMath::SmoothStep(A,B,Value);};
    const FVector Z(0,0,1);
    const FVector Goal=Frame.InverseTransformPosition(Focus);
    const double Aim=Goal.SizeSquared2D()>1.?FMath::Atan2(Goal.Y,Goal.X):P.Yaw;
    const bool LeftPositive=R.Ref(TEXT("boomL")).GetLocation().Y>0;
    if (ActionId!=P.Serial)
    {
        P.StartShoe=P.Shoe;
        P.StartExtension=P.Extension;
        P.bFromLeft=P.bLeft;
        if (Sweep || Slam) {P.bBlade=Sweep;P.bOuter=Outer;}
        P.From=R.Pose;
        P.Serial=ActionId;
        P.PreviousYaw=P.Yaw;
        P.Sounds=0;
        P.bCaptured=false;
        if (!Trapped) P.bLeft=(Return || Sweep)!=LeftPositive;
    }
    const auto Cue=[&](uint32 Bit,double At,uint8 Index,FVector Site,float Pitch)
    {
        if (T>=At && !(P.Sounds&Bit))
        {
            P.Sounds|=Bit;
            if (T-At<.15) Sound(Index,Site,.72f,Pitch);
        }
    };
    double Contact=Wave ? (Action==M::Double && T>=1.68 ? 3. : 1.35) : ActionEnd-ActionStart;
    double Age=T-Contact;
    if (Trapped) Age=.02;
    if (Action==M::Current) Age=0.;
    const double Raise=Ease(-1.28,-.51,Age)*(1.-Ease(-.37,-.018,Age));
    const double Drive=Ease(-.36,-.018,Age)*(1.-Ease(.085,.46,Age));
    const double Fall=Final?Ease(1.41,3.13,T):0.;
    const double Active=FMath::Clamp(2.6-Left,0.,2.6);
    const double Extension=Sweep?Ease(.35,1.64,T):0.;
    const double Tilt=Return?-1.:1.;
    const double Warm=Phase>1 ? .7:0.;
    const double Angle=Sweep?SweepStart+Active*UE_DOUBLE_PI/2.6:0.;
    const double Spin=Sweep?Angle+UE_HALF_PI-.72*(Ease(0.,.9,T)-Ease(.9,1.7,T)):
        (Slam || Gun) ? Aim+Tilt*(Slam?-.57+.31*Raise:0.):P.PreviousYaw;
    const double Follow=Ease(0.,Return?.34:.58,T);
    P.Yaw=Sweep && T>.65?Spin:P.PreviousYaw+FMath::UnwindRadians(Spin-P.PreviousYaw)*Follow;
    P.Sensor=FMath::UnwindRadians(P.Sensor+FMath::Clamp(FMath::UnwindRadians((Sweep?Angle:Aim)-P.Sensor),-6.*Dt,6.*Dt));
    P.LastTime=Time;
    double Kick=0.,Side=1.;
    for (const FSpark& F:Sparks)
    {
        if (F.Kind<2 || F.Kind>4) continue;
        const double Amp=(F.Kind==2?.10:F.Kind==3?.27:1.)*(1.-Ease(0.,.46,Time-F.Start));
        if (Amp>Kick) {Kick=Amp;Side=F.Point.Dot(Bearing(P.Yaw+UE_HALF_PI))<0?-1.:1.;}
    }
    const double Shift=Action==M::Shift?FMath::Sin(UE_PI*Ease(0.,ActionEnd-ActionStart,T)):0.;
    const double Pressure=(Wave||Slam||Wet)?Drive:0.;
    const double Pull=Trapped?FMath::Square(FMath::Sin(4.*T)):0.;
    const double Pitch=-(Wave?4.:Slam?3.:0.)*Pressure+2.*Pull+2.*Raise*int(Slam)-10.*Fall+4.*Shift;
    const double Roll=(Sweep?5.*Extension:Slam?Tilt*(3.*Raise-2.*Pressure):0.)+6.*Fall+Side*Kick*2.;
    const auto Rot=FRotator(Pitch,FMath::RadiansToDegrees(P.Yaw),Roll).Quaternion();
    const FVector Base=R.Ref(TEXT("body")).GetLocation();
    const double Sink=Pressure*52.+Kick*18.+Fall*158.+Shift*33.+(Action==M::Open?34.:0.);
    const FTransform Body(Rot,Base-Rot.RotateVector(Base)-Z*Sink);
    R.Set(TEXT("body"),R.Ref(TEXT("body"))*Body);
    const auto Head=R.Ref(TEXT("head"));
    const double Scan=FMath::Clamp(FMath::UnwindRadians(P.Sensor-P.Yaw),-.45,.45)*(1.-Fall);
    R.Set(TEXT("head"),FTransform(Rot*FRotator(-7.-12.*Pressure-19.*Fall+(1.-Fall)*2.*FMath::Sin(Time*1.8),
        FMath::RadiansToDegrees(Scan),0.).Quaternion()*Head.GetRotation(),Body.TransformPosition(Head.GetLocation())));
    const double Blend=Ease(0.,Trapped?.065:Return?.23:.32,T);
    P.Extension=0;
    for (int32 K=0; K<2; ++K)
    {
        const bool L=K==1;
        const double S=L==LeftPositive?1.:-1.;
        const FVector Radial=Bearing(P.Yaw+S*UE_HALF_PI);
        const FVector Forward=Bearing(P.Yaw);
        const bool Main=L==P.bLeft;
        const double Idle=(1.-Fall)*FMath::Sin(Time*(1.4+Warm)+S)*(12.+Warm*12.);
        FVector Wrist=Radial*485.+Forward*(95.+Idle)+Z*(750.+Idle+S*24.+85.*Shift);
        FVector Axis=-Z;
        double Bend=.32;
        FVector Shoe=FVector::ZeroVector;
        if (Final)
        {
            const double Fail=Ease(L?1.61:1.98,L?2.46:2.95,T);
            Wrist=Radial*(520.+Fail*212.)+Forward*(80.+Fail*(L?375.:214.))+Z*(830.-Fail*465.);
            Axis=FMath::Lerp(-Z,Forward*.78+Radial*.3-Z*.53,Fail);
        }
        else if (Slam && Main)
        {
            const double Reach=Trapped?1.:Ease(-.83,-.028,Age);
            Shoe=Goal+Z*(16.+(Action==M::Aim?1110.:Return?736.:940.)*Raise+135.*(1.-Reach)*(1.-Raise));
            const FVector From=Body.TransformPosition(R.Ref(L?TEXT("boomL"):TEXT("boomR")).GetLocation());
            const FVector Down=(Shoe-From).GetSafeNormal();
            const double Span=FMath::Clamp((Shoe-From).Size()-629.,315.,938.);
            Wrist=From+Down*Span+Radial*(295.*Raise)+Forward*(-180.*Raise+40.*Pull);
            Axis=(Shoe-Wrist).GetSafeNormal();
            Bend=.68+.5*Raise;
            P.Extension=Ease(-.82,-.4,Age);
        }
        else if (Sweep && Main)
        {
            const FVector D=Bearing(Angle);
            Wrist=FMath::Lerp(Wrist,D*(Outer?1080.:755.)+Z*(Outer?1190.:785.),Extension);
            Axis=FMath::Lerp(-Z,D*(Outer?.68:.62)-Z*(Outer?.74:.78),Extension);
            Shoe=D*(Outer?2940.:1890.)+Z*92.;
            P.Extension=Extension;
        }
        else if (Wave || Wet)
        {
            const double Delay=K*.063*(1.-Drive);
            const double Load=Wet?.54*(1.-Drive):Ease(-1.25+Delay,-.51+Delay,Age)*(1.-Ease(-.36+Delay,-.018,Age));
            const double Rattle=Age>0?36.*FMath::Abs(FMath::Sin(23.*Age))*(1.-Ease(.0,.27,Age)):0.;
            Wrist=Radial*((Wet?925.:740.)-Load*158.)+Forward*(70.+Load*205.)+
                Z*(759.+Load*561.-Drive*(L?120.:117.)+Rattle);
            Axis=(Forward*(Load*.28)-Z).GetSafeNormal();
            Shoe=Radial*(Wet?925.:740.)+Forward*155.+Z*15.;
            if (Wet) Wrist.Z+=Drive*78.;
        }
        else if (Slam || Sweep || Gun)
        {
            Wrist+=Radial*(72.+145.*Raise)+Z*(Gun?268.:242.+105.*Raise)-Forward*(120.+150.*Drive);
            Axis=Forward*(-.42-.25*Raise)-Z;
        }
        if (Side==S && !Final) Wrist+=Radial*(100.*Kick)-Z*(85.*Kick*(1.-Drive));
        const FVector Tip=Arm(R,L,Body,Wrist,Axis,Bend);
        if (Main)
        {
            P.Ram=Tip;
            const FVector End=FMath::Lerp(Tip,Shoe,P.Extension);
            P.Shoe=FMath::Lerp(P.StartShoe,End,Blend);
        }
        const FName GunName=L?TEXT("gunL"):TEXT("gunR");
        const FName TipName=L?TEXT("muzzleL"):TEXT("muzzleR");
        const FTransform G=R.Ref(GunName);
        const FVector Port=R.Ref(TipName).GetLocation()-G.GetLocation();
        const double FireAge=.39-Left;
        const double Recoil=Gun && !L?Ease(0.,.039,FireAge)-Ease(.048,.32,FireAge):0.;
        FVector Mount=Body.TransformPosition(G.GetLocation());
        FQuat Q=Rot;
        if (Gun && !L)
        {
            const FVector Direction=(Goal-Mount).GetSafeNormal();
            Q=FQuat::FindBetweenNormals(Rot.RotateVector(Port.GetSafeNormal()),Direction)*Rot;
            Mount+=Direction*(60.*Ease(.0,.34,T)-96.*Recoil);
        }
        R.Set(GunName,FTransform(Q*G.GetRotation(),Mount));
        if (!L) P.Muzzle=Mount+Q.RotateVector(Port);
    }
    if (P.From.Num()==R.Pose.Num() && Blend<1.)
        for (int32 I=0; I<R.Pose.Num(); ++I) if (R.Written[I])
        {
            const FTransform End=R.Pose[I];
            R.Pose[I].Blend(P.From[I],End,Blend);
        }
    R.Apply();
    const bool Withdrawing=P.StartExtension>.01 && Blend<1.;
    const bool ToolLeft=Withdrawing ? P.bFromLeft : P.bLeft;
    if (Withdrawing) P.Extension=FMath::Max(P.Extension,(1.-Blend)*P.StartExtension);
    const FName Hammer=ToolLeft?TEXT("hammerL"):TEXT("hammerR");
    P.Ram=R.Pose[Skin->GetBoneIndex(Hammer)].TransformPosition(R.Ref(Hammer).InverseTransformVectorNoScale(FVector(-19,(ToolLeft==LeftPositive?1.:-1.)*(ToolLeft?47.:73.),-625)));
    // While alternating arms withdraw into the previous hammer, not its opposite.
    if (Withdrawing) P.Shoe=FMath::Lerp(P.StartShoe,P.Ram,Blend);
    P.Muzzle=R.Pose[Skin->GetBoneIndex(TEXT("muzzleR"))].GetLocation();
    P.ShotAge=-1.;
    if (Gun)
    {
        Cue(1,.04,Lift,P.Muzzle,1.32f);
        Cue(2,Contact-.39,Fire,P.Muzzle,Return?1.17f:.96f);
        Cue(8,Contact-.54,Ratchet,P.Muzzle,.77f);
        Cue(4,Contact-.21,Exhaust,P.Muzzle,1.34f);
        if (Left<=.39)
        {
            if (!P.bCaptured) {P.Shot=P.Muzzle; P.bCaptured=true;}
            P.ShotAge=FMath::Clamp((.39-Left)/.365,0.,1.);
        }
    }
    else if (Wave)
    {
        const int Count=Action==M::Double?2:1;
        for (int I=0; I<Count; ++I)
        {
            Cue(1u<<(2*I),.03+1.65*I,Lift,Z*945.,.8f);
            Cue(2u<<(2*I),1.35+1.65*I,Strike,Z*43.,I?.78f:.87f);
        }
    }
    else if (Slam || Sweep || Wet || Final)
    {
        Cue(1,.04,Trapped?Strain:Lift,Z*979.,Return?1.15f:.87f);
        if (Sweep) {Cue(2,Contact-2.6,Swish,P.Ram,.7f);Cue(4,Contact-.12,Brake,P.Ram,.82f);}
        if (Slam && !Trapped) Cue(2,Contact-.42,Ratchet,P.Ram,.62f);
        if (Trapped || Wet) Cue(2,.12,Exhaust,P.Ram,.88f);
        if (Final) {Cue(2,1.41,Strike,Z*1920.,.7f);Cue(4,1.51,Furnace,Z*1610.,.73f);}
    }
}
