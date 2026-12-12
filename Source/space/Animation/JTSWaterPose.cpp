#include "space/Animation/JTSAnimInstance.h"

#include "Components/SkeletalMeshComponent.h"
#include "ReferenceSkeleton.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSCharacterMovementComponent.h"

namespace
{
FVector StrokeArc(float Phase, const FVector& Reach, const FVector& Catch, const FVector& Push, const FVector& Recover)
{
    const auto Arc = [](const FVector& A, const FVector& B, float T)
    {
        return FMath::Lerp(A, B, FMath::SmoothStep(0.f, 1.f, T));
    };
    if (Phase < .16f) return Arc(Reach, Catch, Phase / .16f);
    if (Phase < .60f) return Arc(Catch, Push, (Phase - .16f) / .44f);
    if (Phase < .81f) return Arc(Push, Recover, (Phase - .60f) / .21f);
    return Arc(Recover, Reach, (Phase - .81f) / .19f);
}

FVector BreaststrokePull(double Phase, const FVector& Axis, const FVector& Outside, const FVector& Back)
{
    const FVector Reach = Axis * 59. - Outside * 4.;
    const FVector Catch = Axis * 41. + Outside * 37. - Back * 9.;
    const FVector InSweep = Axis * 14. - Outside * 6. - Back * 24.;
    if (Phase < .34) return FMath::Lerp(Reach, Catch, FMath::SmoothStep(.13, .34, Phase));
    if (Phase < .55) return FMath::Lerp(Catch, InSweep, FMath::SmoothStep(.34, .55, Phase));
    return FMath::Lerp(InSweep, Reach, FMath::SmoothStep(.55, .78, Phase));
}

struct FLadderContact
{
    FVector Position;
    double LiftAlpha;
};

FLadderContact ClimbContact(const FVector& FirstRung, const FVector& Up, const FVector& Forward,
    double Travel, int32 Side, double StartRung, double RungSpacing, int32 RungCount, bool bHand)
{
    // Hold each rung while the opposite limb moves, then lift clear of the bar.
    const double Cycle = (Travel + Side) * .5;
    const double Step = FMath::FloorToDouble(Cycle) * 2.;
    const double Swing = FMath::SmoothStep(bHand ? .56 : .70, 1., FMath::Frac(Cycle));
    const double LastRung = double(RungCount - 1);
    const double From = FMath::Clamp(StartRung + Step, 0., LastRung);
    const double To = FMath::Clamp(StartRung + Step + 2., 0., LastRung);
    const double LiftAlpha = To > From ? FMath::Sin(UE_DOUBLE_PI * Swing) : 0.;
    const double Lift = LiftAlpha * (bHand ? 9. : 13.);
    const double Height = FMath::Lerp(From, To, Swing) * RungSpacing + (bHand ? 0. : 6.);
    return {FirstRung + Up * Height - Forward * ((bHand ? 10. : 16.) + Lift), LiftAlpha};
}
}

bool UJTSAnimInstance::ApplyWaterPose(TArray<FTransform>& Pose, USkeletalMeshComponent& Mesh,
    const FReferenceSkeleton& Skeleton, const FVector& Forward, const FVector& Right, const FVector& Up,
    TFunctionRef<void(FName, FName, FName, const FVector&, const FVector&, double)> PlaceLimb,
    TFunctionRef<void(FName, const FVector&, const FQuat&)> RotateBranch)
{
    const auto* Character = Cast<AJTSCharacter>(Mesh.GetOwner());
    const auto* Movement = Character ? Cast<UJTSCharacterMovementComponent>(Character->GetCharacterMovement()) : nullptr;
    if (!Movement) return false;
    const bool bSwimming = Movement->IsPoolSwimming();
    const bool bClimbing = Movement->IsPoolClimbing();
    WaterPoseAlpha = FMath::FInterpConstantTo(WaterPoseAlpha, bSwimming || bClimbing ? 1.f : 0.f,
        PoseDeltaSeconds, 6.f);
    if (WaterPoseAlpha <= UE_SMALL_NUMBER) return false;
    if (!bSwimming && !bClimbing)
    {
        if (LastWaterPose.Num() != Pose.Num()) return false;
        for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
            Pose[Bone].BlendWith(LastWaterPose[Bone], WaterPoseAlpha);
        return true;
    }

    const FName PelvisName = Mesh.GetBoneIndex(TEXT("pelvis")) != INDEX_NONE ? FName(TEXT("pelvis")) : FName(TEXT("Hips"));
    const int32 Pelvis = Mesh.GetBoneIndex(PelvisName);
    if (!Pose.IsValidIndex(Pelvis) || Skeleton.GetNum() != Pose.Num()) return false;
    const bool bManny = Mesh.GetBoneIndex(TEXT("thigh_l")) != INDEX_NONE;
    const FName UpperArm[] = {TEXT("UpperArm_L"), TEXT("UpperArm_R")};
    const FName Forearm[] = {TEXT("LowerArm_L"), TEXT("LowerArm_R")};
    const FName Hand[] = {bManny ? TEXT("hand_l") : TEXT("Wrist_L"), bManny ? TEXT("hand_r") : TEXT("Wrist_R")};
    const FName Thigh[] = {bManny ? TEXT("thigh_l") : TEXT("UpperLeg_L"), bManny ? TEXT("thigh_r") : TEXT("UpperLeg_R")};
    const FName Knee[] = {bManny ? TEXT("calf_l") : TEXT("LowerLeg_L"), bManny ? TEXT("calf_r") : TEXT("LowerLeg_R")};
    const FName Foot[] = {bManny ? TEXT("foot_l") : TEXT("LowerLeg_L_end"), bManny ? TEXT("foot_r") : TEXT("LowerLeg_R_end")};
    const FName Toe[] = {bManny ? TEXT("ball_l") : TEXT("Toe_L"), bManny ? TEXT("ball_r") : TEXT("Toe_R")};
    const int32 Shoulders[] = {Mesh.GetBoneIndex(UpperArm[0]), Mesh.GetBoneIndex(UpperArm[1])};
    if (!Pose.IsValidIndex(Shoulders[0]) || !Pose.IsValidIndex(Shoulders[1])) return false;

    const TArray<FTransform> Previous = Pose;
    const auto& RestPose = Skeleton.GetRefBonePose();
    for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
    {
        const int32 Parent = Skeleton.GetParentIndex(Bone);
        Pose[Bone] = Parent == INDEX_NONE ? RestPose[Bone] : RestPose[Bone] * Pose[Parent];
    }

    const FVector PelvisPosition = Pose[Pelvis].GetLocation();
    const auto& Exit = Movement->GetPoolExitPath();
    double EntryBlend = 1.;
    if (bClimbing && Exit.bActive)
    {
        const FTransform& Frame = Mesh.GetComponentTransform();
        const FVector Mount = Frame.InverseTransformPosition(Exit.Mount);
        const FVector MountStart = Frame.InverseTransformPosition(Exit.MountStart);
        const FVector FirstRung = Frame.InverseTransformPosition(Exit.FirstRung);
        const FVector Crest = Frame.InverseTransformPosition(Exit.Crest);
        const FVector Landing = Frame.InverseTransformPosition(Exit.Landing);
        const FVector Center = Frame.InverseTransformPosition(Character->GetActorLocation());
        const FVector TowardBars = FVector::VectorPlaneProject(Landing - Mount, Up).GetSafeNormal();
        const FVector AlongBars = FVector::CrossProduct(Up, TowardBars).GetSafeNormal();
        const FVector Approach = Mount - MountStart;
        const double Entry = Exit.bInputDriven && !Exit.bMountFromDeck && !Approach.IsNearlyZero(2.)
            ? FMath::Clamp(FVector::DotProduct(Center - MountStart, Approach) / Approach.SizeSquared(), 0., 1.)
            : 1.;
        EntryBlend = FMath::SmoothStep(0., .45, Entry);
        const double Finish = 1. - FMath::SmoothStep(0., 58., FVector::DotProduct(Crest - Center, Up));
        const double StepOff = FMath::SmoothStep(0., 1.,
            FVector::DotProduct(Center - Crest, Forward) / FMath::Max(1., FVector::DotProduct(Landing - Crest, Forward)));
        const double ReachLean = 20. * (1. - FMath::SmoothStep(.59, .96, Entry));
        RotateBranch(PelvisName, PelvisPosition,
            FQuat(Right, FMath::DegreesToRadians(ReachLean + Finish * (1. - StepOff) * 35.)));

        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double Sign = Side == 0 ? -1. : 1.;
            const FVector Shoulder = Pose[Shoulders[Side]].GetLocation();
            FVector Palm = Shoulder + Forward * 38. + Up * 21. + Right * (6. * Sign);
            FVector Ankle = PelvisPosition + Forward * 24. - Up * (Side == 0 ? 61. : 77.) + Right * (17. * Sign);
            double Grasp = 0.;
            double FootPlant = 0.;
            if (Exit.RungSpacing > 0.f && Exit.RungCount > 0)
            {
                const double Spacing = Exit.RungSpacing;
                const double GripHeight = FVector::DotProduct(Mount - FirstRung, Up)
                    + UJTSCharacterMovementComponent::PoolLadderGripAboveMount;
                const double Grip = FMath::RoundToDouble(GripHeight / Spacing);
                const double Travel = FMath::Max(0., FVector::DotProduct(Center - Mount, Up) / Spacing);
                const FLadderContact RungPalm = ClimbContact(FirstRung, Up, TowardBars, Travel, Side,
                    Grip - Side, Spacing, Exit.RungCount, true);
                const FLadderContact RungAnkle = ClimbContact(FirstRung, Up, TowardBars, Travel, 1 - Side,
                    Grip - 5 + Side, Spacing, Exit.RungCount, false);
                const double Grab = FMath::SmoothStep(.03 + Side * .16, .48 + Side * .15, Entry);
                // Each boot can plant once its natural contact has a real rung below the hands.
                const double LowestFootGrip = 5. - Side;
                const double FootReach = FMath::SmoothStep(LowestFootGrip, LowestFootGrip + .85, Grip + Travel);
                const double Plant = FootReach * FMath::SmoothStep(.54 + Side * .12, .94 + Side * .06, Entry);
                Palm = FMath::Lerp(Palm - Up * 21., RungPalm.Position + AlongBars * (25. * Sign), Grab);
                const FVector HangingFoot = PelvisPosition - Up * (85. + Side * 3.) - TowardBars * (15. + Side * 4.)
                    + AlongBars * (13. * Sign);
                Ankle = FMath::Lerp(HangingFoot, RungAnkle.Position + AlongBars * (18. * Sign), Plant);
                Grasp = Grab * (1. - StepOff) * (1. - .85 * RungPalm.LiftAlpha);
                FootPlant = Plant * (1. - StepOff) * (1. - .65 * RungAnkle.LiftAlpha);
            }
            const FVector FinalPalm = Shoulder + Forward * 30. - Up * 20. + Right * (7. * Sign);
            PlaceLimb(UpperArm[Side], Forearm[Side], Hand[Side], FMath::Lerp(Palm, FinalPalm, StepOff),
                -Up + Right * (.7 * Sign), .99999);
            const FVector FinalAnkle = PelvisPosition - Up * 82. + Right * (12. * Sign) + Forward * (Sign * 11.);
            PlaceLimb(Thigh[Side], Knee[Side], Foot[Side], FMath::Lerp(Ankle, FinalAnkle, StepOff), Forward, .99999);
            const int32 ToeIndex = Mesh.GetBoneIndex(Toe[Side]);
            const int32 AnkleIndex = Mesh.GetBoneIndex(Foot[Side]);
            if (FootPlant > 0. && Pose.IsValidIndex(ToeIndex) && Pose.IsValidIndex(AnkleIndex))
            {
                const FVector AnklePosition = Pose[AnkleIndex].GetLocation();
                const FVector ToeDirection = (Pose[ToeIndex].GetLocation() - AnklePosition).GetSafeNormal();
                const FQuat SeatBoot = FQuat::FindBetweenNormals(ToeDirection, (TowardBars - Up * .1).GetSafeNormal());
                RotateBranch(Foot[Side], AnklePosition, FQuat::Slerp(FQuat::Identity, SeatBoot, FootPlant));
            }
            if (bManny && Grasp > .01)
            {
                static const FName Digits[2][4][2] = {
                    {{TEXT("index_01_l"), TEXT("index_02_l")}, {TEXT("middle_01_l"), TEXT("middle_02_l")},
                     {TEXT("ring_01_l"), TEXT("ring_02_l")}, {TEXT("pinky_01_l"), TEXT("pinky_02_l")}},
                    {{TEXT("index_01_r"), TEXT("index_02_r")}, {TEXT("middle_01_r"), TEXT("middle_02_r")},
                     {TEXT("ring_01_r"), TEXT("ring_02_r")}, {TEXT("pinky_01_r"), TEXT("pinky_02_r")}}
                };
                const int32 Wrist = Mesh.GetBoneIndex(Hand[Side]);
                const int32 IndexRoot = Mesh.GetBoneIndex(Digits[Side][0][0]);
                const int32 MiddleRoot = Mesh.GetBoneIndex(Digits[Side][1][0]);
                const int32 PinkyRoot = Mesh.GetBoneIndex(Digits[Side][3][0]);
                if (!Pose.IsValidIndex(Wrist) || !Pose.IsValidIndex(IndexRoot)
                    || !Pose.IsValidIndex(MiddleRoot) || !Pose.IsValidIndex(PinkyRoot)) continue;
                const FVector WristPosition = Pose[Wrist].GetLocation();
                const FQuat PalmFrame = FRotationMatrix::MakeFromXY(Pose[MiddleRoot].GetLocation() - WristPosition,
                    Pose[PinkyRoot].GetLocation() - Pose[IndexRoot].GetLocation()).ToQuat();
                const FQuat GripFrame = FRotationMatrix::MakeFromXY(TowardBars + Up * .22, AlongBars * Sign).ToQuat();
                RotateBranch(Hand[Side], WristPosition, FQuat::Slerp(FQuat::Identity, GripFrame * PalmFrame.Inverse(), Grasp));
                const FQuat Curl(AlongBars, FMath::DegreesToRadians(43. * Grasp));
                for (const auto& Joints : Digits[Side])
                    for (const FName Joint : Joints)
                        if (const int32 Index = Mesh.GetBoneIndex(Joint); Pose.IsValidIndex(Index))
                            RotateBranch(Joint, Pose[Index].GetLocation(), Curl);
            }
        }
    }
    else
    {
        const FVector WorldUp = -Movement->GetGravityDirection();
        const FVector Velocity = Character->GetVelocity();
        const double Speed = FVector::VectorPlaneProject(Velocity, WorldUp).Size();
        const double SwimVerticalSpeed = FVector::DotProduct(Velocity, WorldUp);
        const float Stroke = FMath::Clamp(float((Velocity.Size() - 12.) / 125.), 0.f, 1.f);
        const bool bDiving = Movement->IsPoolDiving();
        SwimStroke = FMath::FInterpTo(SwimStroke, bSwimming ? Stroke : 0.f, PoseDeltaSeconds, 6.f);
        DivePoseAlpha = FMath::FInterpTo(DivePoseAlpha, bDiving ? 1.f : 0.f, PoseDeltaSeconds, 6.f);
        // Velocity is available on simulated proxies, where the sprint button state is not.
        const double StrokeSpeed = FVector2D(Speed, SwimVerticalSpeed / .85).Size();
        const double Streamline = FMath::SmoothStep(230., 310., StrokeSpeed);
        const double SurfaceRate = 1. + FMath::Min(Speed / 420., .85);
        const double DiveRate = FMath::Lerp(.88, 1.17, Streamline);
        SwimPhase = FMath::Frac(SwimPhase + PoseDeltaSeconds * FMath::Lerp(SurfaceRate, DiveRate, double(DivePoseAlpha)));
        const float Tilt = FMath::RadiansToDegrees(FMath::Atan2(SwimVerticalSpeed, FMath::Max(45., Speed)));
        SwimPitch = FMath::FInterpTo(SwimPitch, bDiving ? FMath::Clamp(Tilt, -62.f, 58.f) : 0.f, PoseDeltaSeconds, 5.f);
        const double Wave = FMath::Sin(SwimPhase * UE_TWO_PI);
        const double DolphinPhase = SwimPhase * UE_TWO_PI * 2.;
        const double DolphinWave = FMath::Sin(DolphinPhase);
        const double SurfaceLean = FMath::Lerp(7., 68., SwimStroke);
        const double DiveLean = FMath::Lerp(21., 85. + Streamline * (5. + DolphinWave * 3.) - SwimPitch, double(SwimStroke));
        const double Lean = FMath::Lerp(SurfaceLean, DiveLean, double(DivePoseAlpha));
        const double Bob = FMath::Lerp(SwimStroke * 25. + Wave * 2.4,
            DolphinWave * Streamline * 2.5, double(DivePoseAlpha));
        const FQuat Roll(Forward, FMath::DegreesToRadians(Wave * SwimStroke * (1. - DivePoseAlpha) * 11.));
        RotateBranch(PelvisName, PelvisPosition, Roll * FQuat(Right, FMath::DegreesToRadians(Lean)));
        for (int32 Bone = Pelvis; Bone < Pose.Num(); ++Bone)
        {
            if (Bone == Pelvis || Skeleton.BoneIsChildOf(Bone, Pelvis)) Pose[Bone].AddToTranslation(Up * Bob);
        }
        const FVector Hips = Pose[Pelvis].GetLocation();
        const FVector BodyAxis = FQuat(Right, FMath::DegreesToRadians(Lean)).RotateVector(Up);
        const FVector BodyBack = FVector::CrossProduct(BodyAxis, Right).GetSafeNormal();
        const double Tuck = FMath::SmoothStep(.37, .60, double(SwimPhase)) * (1. - FMath::SmoothStep(.63, .79, double(SwimPhase)));
        const double Flare = FMath::SmoothStep(.44, .63, double(SwimPhase)) * (1. - FMath::SmoothStep(.66, .79, double(SwimPhase)));
        // Both legs follow the same wave. The shin lags behind the hip and extends on the downbeat.
        const double DolphinThighAngle = DolphinWave * 10. - 5.;
        const double DolphinKneeFlex = 7. + 39. * FMath::Square(.5 + .5 * FMath::Sin(DolphinPhase - .8));
        const FVector DolphinThigh = FQuat(Right, FMath::DegreesToRadians(DolphinThighAngle)).RotateVector(-BodyAxis);
        const FVector DolphinShin = FQuat(Right, FMath::DegreesToRadians(DolphinThighAngle + DolphinKneeFlex)).RotateVector(-BodyAxis);

        for (int32 Side = 0; Side < 2; ++Side)
        {
            const double Sign = Side == 0 ? -1. : 1.;
            const FVector SideAxis = Right * Sign;
            const FVector Shoulder = Pose[Shoulders[Side]].GetLocation();
            const float Phase = FMath::Frac(SwimPhase + Side * .5f);
            const double Kick = FMath::Sin((SwimPhase * 2.f + Side * .5f) * UE_TWO_PI);
            const FVector Scull = Forward * (27. + 8. * Wave) + SideAxis * (24. - 13. * Wave) - Up * 35.;
            const FVector Crawl = StrokeArc(Phase,
                Forward * 59. + SideAxis * 8.,
                Forward * 36. + SideAxis * 18. - Up * 29.,
                -Forward * 48. + SideAxis * 16. - Up * 15.,
                Forward * 8. + SideAxis * 26. + Up * 27.);
            const FVector Reach = BodyAxis * 65. - SideAxis * 11. - BodyBack * 2.;
            const FVector DivePalm = FMath::Lerp(BreaststrokePull(SwimPhase, BodyAxis, SideAxis, BodyBack), Reach, Streamline);
            const FVector Palm = FMath::Lerp(Scull, FMath::Lerp(Crawl, DivePalm, DivePoseAlpha), SwimStroke);
            PlaceLimb(UpperArm[Side], Forearm[Side], Hand[Side], Shoulder + Palm, SideAxis - BodyBack * .64, .99999);

            const int32 HipIndex = Mesh.GetBoneIndex(Thigh[Side]);
            const int32 KneeIndex = Mesh.GetBoneIndex(Knee[Side]);
            const int32 FootIndex = Mesh.GetBoneIndex(Foot[Side]);
            if (!Pose.IsValidIndex(HipIndex) || !Pose.IsValidIndex(KneeIndex) || !Pose.IsValidIndex(FootIndex)) continue;
            const FVector Hip = Pose[HipIndex].GetLocation();
            const double ThighLength = FVector::Dist(Hip, Pose[KneeIndex].GetLocation());
            const double ShinLength = FVector::Dist(Pose[KneeIndex].GetLocation(), Pose[FootIndex].GetLocation());
            const double LegLength = ThighLength + ShinLength;
            const FVector TreadFoot = Hips - Up * (64. + Kick * 9.) - Forward * (10. + Kick * 8.) + SideAxis * 19.;
            const FVector CrawlFoot = Hips - BodyAxis * 81. + SideAxis * 12. + BodyBack * (Kick * 12.);
            const FVector WhipKick = Hip - BodyAxis * (LegLength * (.986 - .40 * Tuck))
                + SideAxis * (1. + 24. * Flare) + BodyBack * (19. * Tuck - 1.);
            const FVector DolphinKick = Hip + DolphinThigh * ThighLength + DolphinShin * ShinLength - SideAxis * 1.5;
            const FVector DiveFoot = FMath::Lerp(WhipKick, DolphinKick, Streamline);
            const FVector Ankle = FMath::Lerp(TreadFoot, FMath::Lerp(CrawlFoot, DiveFoot, DivePoseAlpha), SwimStroke);
            const double KneeSpread = FMath::Lerp(.24, FMath::Lerp(.55 * Tuck, .02, Streamline), double(DivePoseAlpha));
            PlaceLimb(Thigh[Side], Knee[Side], Foot[Side], Ankle,
                FMath::Lerp(Forward, -BodyBack, SwimStroke) + SideAxis * KneeSpread, .99999);

            const int32 ToeIndex = Mesh.GetBoneIndex(Toe[Side]);
            if (!Pose.IsValidIndex(ToeIndex)) continue;
            const FVector FootPosition = Pose[FootIndex].GetLocation();
            const FVector ToeDirection = (Pose[ToeIndex].GetLocation() - FootPosition).GetSafeNormal();
            const FVector ShinDirection = (FootPosition - Pose[KneeIndex].GetLocation()).GetSafeNormal();
            const FVector PointedToe = (ShinDirection - BodyBack * .22).GetSafeNormal();
            const FVector HeelFirst = (SideAxis * .65 - BodyBack).GetSafeNormal();
            const FVector DiveToe = FMath::Lerp(PointedToe, HeelFirst, Flare * (1. - Streamline)).GetSafeNormal();
            const FVector SwimToe = FMath::Lerp(ToeDirection, DiveToe, DivePoseAlpha * SwimStroke).GetSafeNormal();
            RotateBranch(Foot[Side], FootPosition, FQuat::FindBetweenNormals(ToeDirection, SwimToe));
        }
    }

    if (EntryBlend < 1. && LastWaterPose.Num() == Pose.Num())
        for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
            Pose[Bone].BlendWith(LastWaterPose[Bone], 1. - EntryBlend);
    LastWaterPose = Pose;
    for (int32 Bone = 0; Bone < Pose.Num(); ++Bone)
    {
        const FTransform WaterPose = Pose[Bone];
        Pose[Bone].Blend(Previous[Bone], WaterPose, WaterPoseAlpha);
    }
    return true;
}
