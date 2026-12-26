#include "space/World/JTSNoctisRig.h"

namespace NoctisPose
{
// The hatch is 90 cm behind the locked position. +X points from the hatch to
// the bite. All coordinates below are in the moving deck's local frame.
void Worm(FRig& Rig, const FMotion& M)
{
    static const FName Spine[] = {
        TEXT("Spine_11"), TEXT("Spine_10"), TEXT("Spine_09"), TEXT("Spine_08"),
        TEXT("Spine_07"), TEXT("Spine_06"), TEXT("Spine_05"), TEXT("Spine_04"),
        TEXT("Spine_03"), TEXT("Spine_02"), TEXT("Spine_01")
    };
    static const FName Collar(TEXT("Neck_Collar_Sheath")), Head(TEXT("Head_Root_Tuck"));
    static const FName Maw(TEXT("InnerMaw_Retract"));
    static const FName Petals[] = { TEXT("Petal_UL"), TEXT("Petal_UR"), TEXT("Petal_LL"), TEXT("Petal_LR") };

    const double T = M.Contact;
    const auto Ease = [T](double A, double B) { return FMath::SmoothStep(A, B, T); };
    const auto Fail = [&M](double A, double B) { return FMath::SmoothStep(A, B, double(M.Death)); };
    const double Emergence = Ease(-.87, -.32) * (1. - Ease(2.15, 2.96)) * (1. - Fail(.37, 1.30));
    const double Arch = Ease(-.66, -.34) * (1. - Ease(1.91, 2.53)) * (1. - Fail(.32, .90));
    const double Load = Ease(-.43, -.21) - Ease(-.21, -.05);
    const double Free = 1. - (Ease(-.11, 0.) - Ease(.06, .23));
    const double Overrun = (M.bHit ? -6. : 17.) * (Ease(.01, .125) - Ease(.125, .44));
    const double Phase = 11.5 * T + 7. * FMath::Max(0., double(M.Death));

    // Tangents from tail to collar, then the head. Four basal segments stay
    // pinned in the throat of the vent. Follow-through travels back down.
    constexpr double Rest[] = {90,90,90,90,88,80,68,50,35,19,5};
    constexpr double Fold[] = {90,90,90,90,97,104,107,98,79,58,37};
    constexpr double Snap[] = {90,90,90,90,90,73,57,40,22,5,-16};
    FVector P(-90., 0., -214. + 183. * Emergence);
    FQuat Frame = FRotator(90., 0., 0.).Quaternion();
    Rig.Set(Spine[0], FTransform(Frame * Rig.Ref(Spine[0]).GetRotation(), P));
    for (int32 I = 0; I <= 10; ++I)
    {
        const double Lag = .009 * (10 - I);
        const double Reach = I * .1;
        const double Coil = Fail(.025 + 2. * Lag, .37 + 2. * Lag);
        const double Pre = FMath::Lerp(Rest[I], Fold[I], Ease(-.43 - Lag, -.21 - Lag));
        const double Cut = FMath::Lerp(Pre, Snap[I], Ease(-.166 - Lag, -Lag));
        const double Relax = FMath::Lerp(Cut, Rest[I], Ease(.03 + Lag, .42 + Lag));
        const double Pitch = Relax + Reach * (Free * (3. * FMath::Sin(Phase - .72 * (10 - I))
            + 13. * M.Hit) - Overrun - 12. * Coil);
        const double Yaw = Arch * Reach * (Free * (6. * FMath::Sin(3. * T + .28 * I) - 10. * M.Hit) + 54. * Coil);
        Frame = FRotator(FMath::Lerp(90., Pitch, Arch), Yaw, Arch * Reach * 36. * Coil).Quaternion();
        if (I == 10) break;

        // Compression runs from head to tail. Conserve segment volume by
        // compensating the transverse axes. The 50 plate pivots follow these bones.
        const double Stretch = 1. + Free * .115 * FMath::Sin(Phase - .87 * (10 - I)) - .10 * Load * Reach;
        const double Width = 1. / FMath::Sqrt(Stretch);
        const FTransform Joint = Rig.Ref(Spine[I + 1]);
        const FVector Axial = Joint.GetRotation().UnrotateVector(FVector::ForwardVector).GetAbs();
        const FVector Scale = FVector(Width) + Axial * (Stretch - Width);
        const double Length = FVector::Distance(Joint.GetLocation(), Rig.Ref(Spine[I]).GetLocation());
        P += Frame.GetForwardVector() * (Length * Stretch);
        Rig.Set(Spine[I + 1], FTransform(Frame * Joint.GetRotation(), P, Scale));
    }

    // Reconstruct the four valve axes from the actual bind pivots. Extend the
    // toothed inner ring only after the valves separate, retract before closing.
    const double Gape = (Ease(-.44, -.19) - Ease(-.092, 0.)
        + .74 * (Ease(.13, .52) - Ease(1.70, 2.28))) * (1. - Fail(.02, .34));
    const double Evert = FMath::SmoothStep(.28, .96, Gape);
    const FVector Base = Rig.Ref(Collar).GetLocation();
    const FVector Tuck(-5. * Load - 4. * Fail(.05, .35), 0., 0.);
    const auto Pose = [&](FName Bone, const FVector& Offset, const FQuat& Rotation, double Scale)
    {
        const FTransform Ref = Rig.Ref(Bone);
        Rig.Set(Bone, FTransform(Frame * Rotation * Ref.GetRotation(),
            P + Frame.RotateVector(Ref.GetLocation() - Base + Offset), FVector(Scale)));
    };
    Pose(Collar, FVector::ZeroVector, FQuat::Identity, 1.);
    Pose(Head, Tuck, FQuat::Identity, 1.);
    Pose(Maw, Tuck + FVector(18. * Evert, 0., 0.), FQuat::Identity, .15 + .85 * Evert);
    for (FName Petal : Petals)
    {
        const FVector Radial = Rig.Ref(Petal).GetLocation() - Rig.Ref(Head).GetLocation();
        const FVector Hinge = FVector::ForwardVector.Cross(Radial).GetSafeNormal();
        const double Angle = (Radial.Z > 0. ? 80. : 74.) * Gape;
        Pose(Petal, Tuck, FQuat(Hinge, FMath::DegreesToRadians(Angle)), 1.);
    }
}
}
