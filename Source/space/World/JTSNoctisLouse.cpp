#include "space/World/JTSNoctisRig.h"

namespace NoctisPose
{
// Local +X is the direction of travel. The Noctis steering point lies on the deck.
// All distances here are cm in that moving frame, including the foot contact plane.
void Louse(FRig& Rig, const FMotion& M)
{
    const bool Young = M.bYoung;
    const double T = M.Contact;
    auto Ramp = [](double A, double B, double X) { return FMath::SmoothStep(A, B, X); };
    const double Fold = Ramp(0., .64, M.Death);
    const double Alive = 1. - Ramp(0., .27, M.Death);
    const double Brace = Ramp(-.39, -.18, T) * (1. - Ramp(-.15, -.045, T)) * Alive;
    const double Launch = Young ? -.15 : -.115;
    const double Release = Young ? .235 : .38;
    const double Forward = Ramp(Launch, 0., T) * (1. - Ramp(.05, Release, T)) * Alive;
    const double Snatch = Ramp(-.235, -.065, T) * (1. - Ramp(-.045, .002, T)) * Alive;
    const double Land = Ramp(-.025, .045, T) * (1. - Ramp(.045, Release, T)) * Alive;
    const double Load = Ramp(-.36, -.14, T) * (1. - Ramp(.08, Release, T)) * Alive;
    const double Overrun = Ramp(0., .075, T) * (1. - Ramp(.075, Release, T)) * Alive;
    const double Leap = FMath::Clamp(1. - T / Launch, 0., 1.);
    const double Arc = 4. * Leap * (1. - Leap) * Alive;
    const double Run = Ramp(6., 160., M.Speed) * Alive * (1. - Ramp(Launch, -.018, T) * (1. - Ramp(.04, Release, T)));
    const double Bend = FMath::Clamp(M.Turn / (Young ? 470. : 310.), -1., 1.) * Alive;
    const double Pace = Young ? 65. : 85.;
    const double Beat = M.Distance / Pace;
    const double Drift = M.Time * (Young ? 7.3 : 4.8) + Beat * 1.71;
    const double Sway = FMath::Sin(2. * UE_PI * Beat) * Run;
    const double Push = FMath::Max(0., FMath::Min(100., double(M.Reach)) - (Young ? 17. : 34.));
    const double Slide = Push * Forward + (M.bHit ? -3. : 6.) * Overrun;
    const double Rise = Arc * (Young ? 15. : 4.5);
    const double Compression = .88 * Brace + .62 * Land;
    const double Tilt = (Young ? 12. : 9.) * Arc - 6. * Forward + 4. * Brace
        + M.Hit * 9. - 4. * Fold;
    const FVector Center = Rig.Ref(TEXT("thorax")).GetLocation();
    const FVector Shift(Slide - Brace * 4. - M.Hit * 3., Sway * 1.2 - Bend * 1.5,
        Rise - Compression * (Young ? 3.2 : 4.6) - Fold * (Young ? 4. : 7.)
        + .68 * FMath::Abs(Sway) + .18 * FMath::Sin(Drift) * Alive);
    auto Pivot = [](FVector From, FVector To, FQuat Q)
    {
        return FTransform(Q, To - Q.RotateVector(From));
    };
    const FTransform Body = Pivot(Center, Center + Shift,
        FRotator(Tilt, Bend * 5., Sway * 3. + Bend * 8. + M.Hit * 7. + Fold * 5.).Quaternion());
    Rig.Set(TEXT("thorax"), Rig.Ref(TEXT("thorax")) * Body);
    auto RotatePart = [&](FName Name, const FTransform& Parent, FRotator Rot)
    {
        const FTransform Rest = Rig.Ref(Name);
        const FVector P = Rest.GetLocation();
        const FTransform Basis = Pivot(P, P, Rot.Quaternion()) * Parent;
        Rig.Set(Name, Rest * Basis);
        return Basis;
    };
    const FTransform Head = RotatePart(TEXT("forehead"), Body,
        FRotator(-8. * Brace + 10. * Forward - 11. * Land - 12. * Fold, Bend * 16., 0.));
    RotatePart(TEXT("sac"), Body, FRotator((Young ? 12. : 5.) * (Land - Arc) + Sway * 2. + Fold * 8., -9. * Bend, 0.));
    static const FName Plates[] = {TEXT("scute0"), TEXT("scute1"), TEXT("scute2"), TEXT("scute3"),
        TEXT("scute4"), TEXT("scute5"), TEXT("scute6")};
    for (int32 J = 0; J < (Young ? 5 : 7); ++J)
    {
        const double Lag = T - J * (Young ? .013 : .019);
        const double Flare = Ramp(-.15, 0., Lag) - Ramp(0., .18, Lag);
        RotatePart(Plates[J], Body, FRotator(-Flare * 9. * Alive + Fold * J
            + (1. + 2. * Run) * FMath::Sin(Drift - J * .67) * Alive, 0., .65 * J * Sway));
    }

    // Names are cached once. Both brood stages share the same appendage hierarchy.
    struct FSide
    {
        FName Fan, Jaw, Feel, Tip;
        FName Legs[3][5];
    };
    static const FSide Sides[] =
    {
        {TEXT("fanL"), TEXT("jawL"), TEXT("feelL"), TEXT("tipL"), {
            {TEXT("coxaL0"), TEXT("femurL0"), TEXT("tibiaL0"), TEXT("ankleL0"), TEXT("padL0")},
            {TEXT("coxaL1"), TEXT("femurL1"), TEXT("tibiaL1"), TEXT("ankleL1"), TEXT("padL1")},
            {TEXT("coxaL2"), TEXT("femurL2"), TEXT("tibiaL2"), TEXT("ankleL2"), TEXT("padL2")}}},
        {TEXT("fanR"), TEXT("jawR"), TEXT("feelR"), TEXT("tipR"), {
            {TEXT("coxaR0"), TEXT("femurR0"), TEXT("tibiaR0"), TEXT("ankleR0"), TEXT("padR0")},
            {TEXT("coxaR1"), TEXT("femurR1"), TEXT("tibiaR1"), TEXT("ankleR1"), TEXT("padR1")},
            {TEXT("coxaR2"), TEXT("femurR2"), TEXT("tibiaR2"), TEXT("ankleR2"), TEXT("padR2")}}}
    };
    for (int32 I = 0; I < 2; ++I)
    {
        const FSide& Side = Sides[I];
        const double S = I ? 1. : -1.;
        const double Scan = FMath::Sin(Drift * 1.91 + S) * Alive;
        RotatePart(Side.Fan, Head, FRotator(4. * Scan, S * (18. * Load - 21. * Fold), 0.));
        RotatePart(Side.Jaw, Head, FRotator(19. * Snatch + 3. * Scan, S * (46. * Snatch - 8. * Forward), 0.));
        const FTransform Feel = RotatePart(Side.Feel, Head,
            FRotator(9. * Scan - 31. * Fold, S * (8. * Scan + 27. * Brace) + 16. * Bend, 0.));
        RotatePart(Side.Tip, Feel, FRotator(18. * Sway - 14. * Land - 22. * Fold, S * 17. * Scan, 0.));

        for (int32 J = 0; J < 3; ++J)
        {
            const auto& Leg = Side.Legs[J];
            const FVector Root = Rig.Ref(Leg[0]).GetLocation(), H = Rig.Ref(Leg[1]).GetLocation();
            const FVector K = Rig.Ref(Leg[2]).GetLocation(), A = Rig.Ref(Leg[3]).GetLocation();
            const FVector P = Rig.Ref(Leg[4]).GetLocation();
            // During stance dX/dDistance = -1 on straight runs. The adjacent legs
            // overlap in sequence. Swing returns the toe in a raised arc.
            const double Cycle = Beat + .5 * I - (Young ? .34 : .385) * J;
            const double Phase = Cycle - FMath::FloorToDouble(Cycle);
            const double Stance = (Young ? .23 : .27) * (.74 + .26 * Ramp(80., 650., M.Speed));
            const double Swing = FMath::Clamp((Phase - Stance) / (1. - Stance), 0., 1.);
            const double Travel = Phase <= Stance ? .5 * Stance - Phase : Stance * (Ramp(0., 1., Swing) - .5);
            const double Lift = FMath::Square(FMath::Sin(UE_PI * Swing)) * Run;
            const double Plant = J == 0 ? 1. - .7 * Brace : 1.;
            const double ToeX = Pace * Travel * Run * Plant * (1. - .15 * S * Bend);
            const double Latch = Ramp(.021 * J, .53 + .035 * J, M.Death);
            const double Tuck = (J == 0 ? 1. : J == 2 ? -1. : 0.);
            const double Extension = ToeX + (Young ? 2. : 4.) * Tuck * (Forward + Arc) - 4. * Tuck * Latch;
            const FVector Goal = A + FVector(Slide + Extension, S * (Lift * 1.7 - (Young ? 3. : 6.) * Latch - Arc * (Young ? -2.6 : 3.)),
                Rise + Lift * Plant * (Young ? 3.7 : 6.4) + (Young ? 1. : 3.) * Arc * (J == 2 ? 1. : .3));
            const FVector Base = Body.TransformPosition(Root);
            const FQuat Swivel = FRotator(0., -S * (Extension * (Young ? 3.6 : 2.45) + 8. * Brace), 0.).Quaternion();
            const double Cock = 55. * Latch + (Young ? 29. * Arc + 32. * Brace + 18. * Lift : 0.);
            const FQuat Coxa = Body.GetRotation() * Swivel * FRotator(0., 0., -S * Cock).Quaternion();
            const FVector Hip = Base + Coxa.RotateVector(H - Root);
            // Intersect two spheres in the plane of the original leg. Clamp just
            // inside full extension to keep the knee on the dorsal side.
            const double U = (K - H).Size(), V = (A - K).Size();
            const FVector Axis = (Goal - Hip).GetSafeNormal(UE_SMALL_NUMBER, FVector(0., S, 0.));
            const double D = FMath::Clamp((Goal - Hip).Size(), FMath::Abs(U - V) + .01, U + V - .01);
            const FVector End = Hip + D * Axis;
            const double Along = (U * U - V * V + D * D) / (2. * D);
            const FVector Pole = FVector::VectorPlaneProject(Swivel.RotateVector(K - H), Axis)
                .GetSafeNormal(UE_SMALL_NUMBER, FVector::UpVector);
            const FVector Knee = Hip + Axis * Along + Pole * FMath::Sqrt(FMath::Max(0., U * U - Along * Along));
            Rig.Set(Leg[0], Rig.Ref(Leg[0]) * Pivot(Root, Base, Coxa));
            Rig.Set(Leg[1], Rig.Ref(Leg[1]) * Pivot(H, Hip, FQuat::FindBetweenVectors(K - H, Knee - Hip)));
            Rig.Set(Leg[2], Rig.Ref(Leg[2]) * Pivot(K, Knee, FQuat::FindBetweenVectors(A - K, End - Knee)));
            const FQuat Toe = FRotator(12. * Lift, S * (9. * Lift - 26. * Latch), S * Arc * 16.).Quaternion();
            Rig.Set(Leg[3], Rig.Ref(Leg[3]) * Pivot(A, End, Toe));
            Rig.Set(Leg[4], Rig.Ref(Leg[4]) * Pivot(P, End + Toe.RotateVector(P - A),
                FRotator(23. * Lift, -S * Latch * 37., 0.).Quaternion()));
        }
    }
}
}
