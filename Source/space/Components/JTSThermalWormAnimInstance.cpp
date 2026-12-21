#include "space/Components/JTSThermalWormAnimInstance.h"

#include "Animation/AnimInstanceProxy.h"
#include "Animation/AnimationPoseData.h"
#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"

void UJTSThermalWormAnimInstance::NativeUpdateAnimation(float Dt)
{
    Super::NativeUpdateAnimation(Dt);
    if(!bFreight || Dt<=0.f) return;
    auto* Body=GetSkelMeshComponent();
    const auto* Owner=Body->GetOwner();
    const bool Riding=Owner->GetAttachParentSocketName()==TEXT("WormCargoSocket");
    const auto Target=Owner->GetActorLocation()-Owner->GetActorUpVector()*(Riding?20.:36.);
    const auto From=Body->GetComponentLocation();
    const double Gap=FVector::Distance(From,Target);
    const bool Snap=Riding || Gap>320.;
    const double Blend=Snap?1.:1.-FMath::Exp(-Dt*11.);
    const auto Next=FMath::Lerp(From,Target,Blend);
    Body->SetWorldLocationAndRotation(Next,FQuat::Slerp(Body->GetComponentQuat(),Owner->GetActorQuat(),Blend));
    const float Speed=Snap?0.f:float(FVector::Dist(From,Next)/Dt);
    CrawlWeight=FMath::FInterpTo(CrawlWeight,FMath::Clamp(Speed/85.f,0.f,1.f),Dt,7.f);
    CrawlPhase=FMath::Fmod(CrawlPhase+Dt*FMath::Min(14.f,Speed*.055f),4.f*PI);
}

namespace
{
// Copy the replicated presentation phase on the game thread before parallel evaluation.
struct FThermalWormProxy final : FAnimInstanceProxy
{
    explicit FThermalWormProxy(UAnimInstance* Instance) : FAnimInstanceProxy(Instance) {}
    UAnimSequence* Clip = nullptr;
    double Seconds = 0.;
    float Crawl=0, Phase=0;
    FCompactPoseBoneIndex Chain[11];
    virtual void CacheBones() override
    {
        FAnimInstanceProxy::CacheBones();
        const auto& Bones=GetRequiredBones();
        for(int i=0;i<11;++i)
        {
            const FName Name(*FString::Printf(TEXT("Spine_%02d"),i+1));
            Chain[i]=Bones.MakeCompactPoseIndex(FMeshPoseBoneIndex(Bones.GetReferenceSkeleton().FindBoneIndex(Name)));
        }
    }

    virtual void PreUpdate(UAnimInstance* Instance, float DeltaSeconds) override
    {
        FAnimInstanceProxy::PreUpdate(Instance, DeltaSeconds);
        const auto* Worm = CastChecked<UJTSThermalWormAnimInstance>(Instance);
        Crawl=Worm->CrawlWeight; Phase=Worm->CrawlPhase;
        Clip = Worm->bIsClosing ? Worm->Closing.Get() : Worm->Opening.Get();
        const float Time = Worm->bIsClosing ? Worm->ClosedFraction : 1.f - Worm->ClosedFraction;
        Seconds = Clip ? Time * Clip->GetPlayLength() : 0.;
    }

    virtual bool Evaluate(FPoseContext& Output) override
    {
        if (!Clip) return false;
        FAnimationPoseData Pose(Output);
        Clip->GetAnimationPose(Pose, FAnimExtractContext(Seconds));
        if(Crawl<=.001f) return true;
        // Preserve the tucked head, jaw and plated shell. Uncoil the tail with a
        // traveling compression wave in the root frame, then return to local space.
        FTransform Closed[11],Moving[11];
        for(int i=10;i>=0;--i)
        {
            if(Chain[i].GetInt()<0) return true;
            Closed[i]=Output.Pose[Chain[i]];
            if(i<10) Closed[i]*=Closed[i+1];
        }
        FVector P=Closed[0].GetLocation();
        P.Y+=4.*FMath::Sin(Phase);
        for(int i=0;i<11;++i)
        {
            const double Wave=Phase-i*.72;
            const auto D=Closed[FMath::Max(0,i-1)].GetLocation()-Closed[FMath::Max(1,i)].GetLocation();
            const double Yaw=.21*FMath::Sin(Wave)+.08*FMath::Sin(Phase*.5-i*.45);
            auto Target=Closed[i];
            Target.SetRotation(FQuat(FVector::UpVector,Yaw-FMath::Atan2(D.Y,D.X))*Target.GetRotation());
            P.Z=Closed[i].GetLocation().Z+2.8*(1.+FMath::Sin(Wave));
            Target.SetLocation(P);
            Moving[i].Blend(Closed[i],Target,Crawl);
            P-=FVector(FMath::Cos(Yaw),FMath::Sin(Yaw),0)*D.Size2D()*(1.+.095*FMath::Cos(Wave));
        }
        for(int i=0;i<10;++i)Output.Pose[Chain[i]]=Moving[i].GetRelativeTransform(Moving[i+1]);
        Output.Pose[Chain[10]]=Moving[10];
        return true;
    }
};
}

FAnimInstanceProxy* UJTSThermalWormAnimInstance::CreateAnimInstanceProxy()
{
    return new FThermalWormProxy(this);
}

void UJTSThermalWormAnimInstance::DestroyAnimInstanceProxy(FAnimInstanceProxy* InProxy)
{
    delete static_cast<FThermalWormProxy*>(InProxy);
}
