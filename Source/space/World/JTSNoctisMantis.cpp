#include "space/World/JTSNoctisRig.h"

namespace NoctisPose
{
void Mantis(FRig& Rig, const FMotion& M)
{
    // Reference-space pivots, including the two independent wing flex joints.
    // Propagate deltas here so the deformation is independent of FBX bone roll.
    const auto Joint = [&Rig](FName Name, const FTransform& Parent, double Pitch, double Yaw, double Roll)
    {
        const FTransform Bind = Rig.Ref(Name);
        const FVector P = Bind.GetLocation();
        const FQuat Q = FRotator(Pitch, Yaw, Roll).Quaternion();
        const FTransform Delta = FTransform(Q, P - Q.RotateVector(P)) * Parent;
        Rig.Set(Name, Bind * Delta);
        return Delta;
    };
    const double T = M.Contact;
    const auto Ramp = [T](double Start, double End) { return FMath::SmoothStep(Start, End, T); };
    const auto Window = [Ramp](double A, double B, double C, double D) { return Ramp(A,B) - Ramp(C,D); };
    const double Down = FMath::SmoothStep(.05, .67, double(M.Death));
    const double Live = 1. - Down;
    const double Flight = (1. - Window(-.16,-.02,1.04,1.34)) * Live;
    const double Lock = Window(-2.23,-1.51,-.76,-.52) * Live;
    const double Coil = Window(-1.53,-.82,-.67,-.36) * Live;
    const double Dive = Window(-.68,-.34,-.23,-.005) * Live;
    const double Spread = Window(-.36,-.155,-.13,0.) * Live;
    const double Close = Window(-.13,0.,.13,.40) * Live;
    const double Land = Window(-.035,.092,.106,.37) * Live;
    const double Spring = Window(.72,.945,.965,1.095) * Live;
    const double Lift = Window(.96,1.105,1.17,1.49) * Live;
    const double Brace = Window(-.18,-.035,.03,.20) * Live;
    const double Overrun = Window(0.,.12,.16,.38) * (M.bHit ? .28 : 1.) * Live;
    const double W = M.Time * 5.4;
    const double Beat = M.Time * 44.8;
    const double Roll = FMath::Clamp(M.Turn * .065, -16., 16.) * Flight;
    const double Thrust = FMath::Clamp(M.Speed / 1300., 0., 1.);
    const double FallAngle = FMath::Clamp(M.Pitch * .74, -30., -9.);
    // Lead with the hooks. Their closing point sits ~105 cm ahead of the root
    // in bind space. Plant the legs behind the impact and step up during recovery.
    const double Reach = Window(-.58,-.05,.15,.85);
    const double Retract = 33.*Coil + 95.*Reach + 5.*M.Hit;
    const double BodyZ = 14.*Coil - 18.*Land - 16.*Spring + 4.*Lift - 46.*Down;
    const FTransform Body = Joint(TEXT("thorax"), FTransform(FVector(-Retract,0,BodyZ)),
        Flight * (2.4*FMath::Sin(W) - 5.*Thrust) + 10.*Coil + FallAngle*Dive
        - 8.*Brace - 2.*Overrun + 9.*Lift - 12.*Down + 3.*M.Hit,
        -6.*Coil + 3.*Overrun, Roll + Flight*2.*FMath::Sin(.63*W) + 8.*Down + 6.*M.Hit);
    const FTransform Head = Joint(TEXT("head"), Body,
        -14.*Lock - 6.*Dive + 5.*Spread + 4.*M.Hit - 12.*Down,
        5.*FMath::Sin(.72*W)*(1.-Lock)*Live + 6.*Coil, -.45*Roll);
    const FTransform Abdomen = Joint(TEXT("abdomen"), Body, 6.*Coil - 7.*Dive + 8.*Land + 3.*Flight*FMath::Sin(W-.52),
        -.38*Roll, -.28*Roll);
    const FTransform Tail = Joint(TEXT("tail"), Abdomen, 6.*Flight*FMath::Sin(W-1.) - 8.*Dive + 7.*Land - 9.*Down,
        3.*Live*FMath::Sin(.53*W)-.25*Roll, 0.);
    Joint(TEXT("sting"), Tail, 7.*Flight*FMath::Sin(W-1.46) - 9.*Lift - 13.*Down, -5.*Dive, 0.);
    for (int32 Side : {-1,1})
    {
        const double S = Side;
        const bool R = Side > 0;
        const double Flutter = 3.*Live*FMath::Sin(1.7*W + S);
        const double Airflow = 16.*Dive + 6.*Thrust*Flight;
        Joint(R ? TEXT("jawR") : TEXT("jawL"), Head, 3.*Close,
            S*(3.*Lock + 17.*Spread - 8.*Close + Flutter), 0.);
        const FTransform Feeler = Joint(R ? TEXT("feelerR") : TEXT("feelerL"), Head,
            Airflow - 13.*Land - 24.*Down, S*(Flutter + 6.*Lock), -Roll);
        Joint(R ? TEXT("filamentR") : TEXT("filamentL"), Feeler,
            Airflow + 4.*Live*FMath::Sin(W*1.8-1.) - 15.*Down, S*(Flutter + 8.*Land), 0.);
        // Fold against the back for the dive, then flare to arrest the descent.
        const double Power = FMath::Clamp(Flight + .88*Brace + Spring + .52*Land - .89*Dive,0.,1.);
        const double Stroke = 31.*Power*FMath::Sin(Beat+.055*S);
        const FTransform Wing = Joint(R ? TEXT("wingR") : TEXT("wingL"), Body,
            9.*Power*FMath::Cos(Beat) - 10.*Dive - 21.*Down,
            S*(55. - 48.*Power + 3.*FMath::Cos(Beat)*Power - 12.*Down),
            -S*(7. + Stroke + 9.*Coil + 21.*Brace - 19.*Down) - .25*Roll);
        Joint(R ? TEXT("vaneR") : TEXT("vaneL"), Wing,
            6.*Power*FMath::Sin(Beat-.5), S*6.*Dive,
            S*(14.*Power*FMath::Cos(Beat-.3) + 4.*Dive + 9.*Down));
        const double Groom = Window(.35,.53,.58,.8) * (R ? 1. : .15) * Live;
        const FTransform Shoulder = Joint(R ? TEXT("armR") : TEXT("armL"), Body,
            -24.*Coil + 14.*Spread + 24.*Close + 8.*Groom - 12.*Down + Flutter,
            S*(4.*Lock + 12.*Spread + 6.*Close + 4.*Down), S*(2.*Close + 4.*Spread));
        const FTransform Elbow = Joint(R ? TEXT("hookR") : TEXT("hookL"), Shoulder,
            17.*Coil - 8.*Close + 12.*Down + 6.*M.Hit,
            S*(18.*Spread - 8.*Close + 3.*Groom), -S*4.*Close);
        Joint(R ? TEXT("sickleR") : TEXT("sickleL"), Elbow,
            -26.*Coil + 30.*Spread - 13.*Overrun + 15.*Groom + 54.*Down,
            -S*(9.*Close + 4.*Lock), S*(4.*Coil - 18.*Spread + 43.*Close + 4.*Overrun - 14.*Down));

        // Two-link legs. Hold each tarsus in deck space through compression,
        // then stagger diagonal pairs before the launch. Preserve link lengths.
        for (bool Rear : {false,true})
        {
            const FName HipName(Rear ? (R ? TEXT("rearR") : TEXT("rearL")) : (R ? TEXT("midR") : TEXT("midL")));
            const FName KneeName(Rear ? (R ? TEXT("rearCalfR") : TEXT("rearCalfL")) : (R ? TEXT("midCalfR") : TEXT("midCalfL")));
            const FName FootName(Rear ? (R ? TEXT("rearFootR") : TEXT("rearFootL")) : (R ? TEXT("midFootR") : TEXT("midFootL")));
            const FTransform Hip = Rig.Ref(HipName), Knee = Rig.Ref(KneeName), Foot = Rig.Ref(FootName);
            const FVector A = Hip.GetLocation(), B = Knee.GetLocation(), C = Foot.GetLocation();
            const FTransform& Base = Rear ? Abdomen : Body;
            const FVector H = Base.TransformPosition(A);
            const double Wave = FMath::Sin(W + S + (Rear ? 1.1 : 0.));
            const double Pair = (Rear==R) ? -.035 : .035;
            const double Progress = FMath::Clamp((T-.15)/.70,0.,1.);
            const double Step = FMath::SmoothStep(.075+Pair,.49+Pair,Progress)
                + FMath::SmoothStep(.51+Pair,.925+Pair,Progress);
            const double Hop = FMath::Abs(FMath::Sin(Step*UE_PI));
            const double PlantX = FMath::Lerp(-95.*(1.-Step*.5), -Retract, Down);
            const FVector Ground = C + FVector(PlantX, 4.*Down*S, (Rear ? -9.35 : .25) + 13.*Hop);
            const FVector Tuck = Base.TransformPosition(C + FVector(Rear ? -12. : -25., -S*(10.+13.*Dive),
                15.+13.*Coil + 16.*Dive + 4.*Wave));
            const FVector Want = FMath::Lerp(Ground, Tuck, Flight);
            const FVector Dir = (Want-H).GetSafeNormal();
            const double U = (B-A).Size(), L = (C-B).Size();
            const double D = FMath::Clamp((Want-H).Size(),FMath::Abs(U-L)+1.,U+L-.2);
            const double Along = (D*D+U*U-L*L)/(2.*D);
            const FVector Pole = FVector::VectorPlaneProject(Base.TransformVector(B-A),Dir).GetSafeNormal();
            const FVector J = H + Along*Dir + Pole*FMath::Sqrt(FMath::Max(0.,U*U-Along*Along));
            const FVector K = H + Dir*D;
            Rig.Set(HipName,FTransform(FQuat::FindBetweenVectors(B-A,J-H)*Hip.GetRotation(),H));
            Rig.Set(KneeName,FTransform(FQuat::FindBetweenVectors(C-B,K-J)*Knee.GetRotation(),J));
            const FQuat Q = FRotator(-22.*Flight + 9.*Hop, S*8.*Dive, S*12.*Down).Quaternion();
            Rig.Set(FootName,FTransform(Q*Foot.GetRotation(),K));
        }
    }
}
}
