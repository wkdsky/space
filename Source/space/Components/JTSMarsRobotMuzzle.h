#pragma once

#include "space/Components/JTSMarsRobotTypes.h"

namespace JTSRobot
{
    // Bind-space centimetres measured on the rigged rifles, prism and twin rails.
    // Use the same pivots on dedicated servers, where no skeletal pose is evaluated.
    inline FVector Muzzle(const FJTSRobotSetup& Setup, const FQuat& Tilt, float Lift,
                          const FVector& Aim, bool bLaser, int32 Rail=0)
    {
        const bool bHeavy=Setup.Tier==EJTSRobotTier::Heavy;
        const bool bLight=Setup.Tier==EJTSRobotTier::Light;
        const FTransform& Rig=Setup.Config().Gait(Setup.Tier).RigTransform;
        const FVector Center(0,0,bHeavy ? 47.44 : bLight ? 49. : 48.18);
        const FVector Offset(0,0,Lift);
        const FVector Target=Rig.InverseTransformPosition(Aim-Offset);
        if (bLight || bLaser)
        {
            const FVector Joint=bLight ? FVector(4.6,0,55.2) :
                bHeavy ? FVector(0,-26,67.5) : FVector(-.3,28,73.6);
            const FVector Base=Center+Tilt.RotateVector(Joint-Center);
            FRotator Look=(Target-Base).Rotation();
            Look.Pitch=FMath::Clamp(Look.Pitch,-65.,65.);
            return Offset+Rig.TransformPosition(Base+Look.Vector()*(bLight ? 58.1 : bHeavy ? 32.8 : 21.2));
        }
        const FVector Bearing=bHeavy ? FVector(0,25.8,71.5) : FVector(-.3,-25.8,73.6);
        const FVector End=bHeavy ? FVector(38.1,32.6,71.5+(Rail ? 3.2 : -3.2)) : FVector(28,-32.8,73.6);
        const FVector Look=Center+Tilt.UnrotateVector(Target-Center)-Bearing;
        const FRotator Pitch(FMath::Clamp(Look.Rotation().Pitch,-35.,35.),0,0);
        return Offset+Rig.TransformPosition(Center+Tilt.RotateVector(Bearing+Pitch.RotateVector(End-Bearing)-Center));
    }
}
