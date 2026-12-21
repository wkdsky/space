#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "space/Components/JTSMarsRobotMuzzle.h"

// Component-local strokes. The additive material reads linear HDR RGB from each instance.
struct FJTSRobotStrokes
{
    UInstancedStaticMeshComponent& Batch;
    FVector Size;
    FLinearColor Tint;
    int32 Count=0;

    void Line(const FVector& A,const FVector& B,float Width,FLinearColor Color)
    {
        const FVector Delta=B-A;
        if (Width<.05f || Delta.IsNearlyZero()) return;
        const FTransform T(Delta.Rotation(),(A+B)*.5,FVector(Delta.Size(),Width,Width)/Size);
        if (Count<Batch.GetInstanceCount()) Batch.UpdateInstanceTransform(Count,T,false,false);
        else Batch.AddInstance(T);
        if (Batch.NumCustomDataFloats==3)
        {
            const float RGB[]={Color.R,Color.G,Color.B};
            Batch.SetCustomData(Count,MakeArrayView(RGB),false);
        }
        ++Count;
    }

    void Finish()
    {
        while (Batch.GetInstanceCount()>Count) Batch.RemoveInstance(Batch.GetInstanceCount()-1);
        if (Count) Batch.MarkRenderStateDirty();
    }

    void Burst(FVector Center,FVector Axis,float Radius,float Age,int32 Rays)
    {
        FVector X,Y;
        Axis.FindBestAxisVectors(X,Y);
        for (int32 I=0;I<Rays;++I)
        {
            const float A=I*2.4f;
            const FVector Direction=X*FMath::Cos(A)+Y*FMath::Sin(A)+Axis*(.2f+.17f*(I%5));
            const float T=Age*(1+.11f*(I%4));
            if (T>=1) continue;
            const FVector Head=Center+Direction*(Radius*T);
            Line(Head-Direction*(Radius*.22f*T*(1-T)),Head,2.3f*(1-T),Tint*(14*(1-T)));
        }
    }

    void Laser(FVector A,FVector B,bool bHeavy,float Now)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        const float Pulse=.5f+.5f*FMath::Sin(Now*39);
        const float Width=bHeavy ? 2.6f : 1.05f;
        const float T=FMath::Frac(Now*3.7f);
        Line(A,B,Width*4,Tint*(.35f+.2f*Pulse));
        Line(A,B,Width*1.9f,Tint*4);
        Line(A,B,Width,Tint*11+FLinearColor::White*3);
        Line(FMath::Lerp(A,B,T*.87f),FMath::Lerp(A,B,T*.87f+.13f),Width*2.6f,Tint*3);
        Line(A,A+Axis*7,Width*(4+Pulse),Tint*6);
        Line(B-Axis*6,B,Width*(4+Pulse),Tint*8);
        Burst(B,-Axis,bHeavy ? 36 : 19,FMath::Frac(Now*8),6);
    }

    void Shot(FVector A,FVector B,bool bHeavy,float T)
    {
        const FVector Axis=(B-A).GetSafeNormal();
        const float Width=bHeavy ? 3.2f : 1.6f;
        const float Flash=FMath::Max(0.f,1-T*1.8f);
        if (Flash>0)
        {
            Line(A,A+Axis*(Flash*42),Width*5*Flash,Tint*9);
            Line(A,A+Axis*(Flash*62),Width*2*Flash,FLinearColor::White*8);
            Burst(A,Axis,23,1-Flash,7);
        }
        const float Head=FMath::Min(1.f,.19f+T*1.4f);
        const float Tail=FMath::Clamp(1.4f*T-(bHeavy ? .55f : .14f),0.f,1.f);
        const FVector Tip=FMath::Lerp(A,B,Head);
        Line(FMath::Lerp(A,B,Tail),Tip,Width*1.7f,Tint*4);
        Line(FMath::Lerp(A,B,.5f*(Head+Tail)),Tip,Width,Tint*10+FLinearColor::White*4);
        if (T>.52f) Burst(B,-Axis,bHeavy ? 66 : 38,(T-.52f)/.48f,9);
    }
};
