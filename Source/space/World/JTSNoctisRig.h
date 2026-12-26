#pragma once

#include "Components/PoseableMeshComponent.h"
#include "Engine/SkeletalMesh.h"

namespace NoctisPose
{
struct FMotion
{
    float Time=0, Contact=-10, Death=-1, Hit=0, Speed=0, Turn=0, Distance=0;
    float Reach=0, Height=0, Pitch=0;
    bool bHit=false, bYoung=false;
};

// One parent-first pass. Explicit targets are in mesh space, untouched children inherit.
struct FRig
{
    TWeakObjectPtr<UPoseableMeshComponent> Skin;
    TArray<FTransform> Bind, Pose;
    TBitArray<> Written;
    void Init(AActor* Owner, USkeletalMesh* Asset)
    {
        auto* Part=NewObject<UPoseableMeshComponent>(Owner);
        Part->SetupAttachment(Owner->GetRootComponent());
        Part->SetSkinnedAssetAndUpdate(Asset);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetBoundsScale(2.5f);
        Part->RegisterComponent();
        Part->SetComponentTickEnabled(false);
        Skin=Part;
        const auto& S=Asset->GetRefSkeleton();
        Bind=S.GetRefBonePose();
        for (int32 I=1; I<Bind.Num(); ++I) Bind[I]*=Bind[S.GetParentIndex(I)];
        Pose=Bind;
        Written.Init(false,Bind.Num());
    }
    FTransform Ref(FName Bone) const
    {
        const int32 I=Skin->GetBoneIndex(Bone);
        return ensure(Bind.IsValidIndex(I)) ? Bind[I] : FTransform::Identity;
    }
    void Set(FName Bone,const FTransform& Transform)
    {
        const int32 I=Skin->GetBoneIndex(Bone);
        if (ensure(Pose.IsValidIndex(I))) {Pose[I]=Transform; Written[I]=true;}
    }
    void Apply()
    {
        auto* Part=Skin.Get();
        const auto& S=Part->GetSkinnedAsset()->GetRefSkeleton();
        auto& Local=Part->BoneSpaceTransforms;
        if (!ensure(Local.Num()==Bind.Num())) return;
        for (int32 I=0; I<Bind.Num(); ++I)
        {
            const int32 P=S.GetParentIndex(I);
            if (Written[I]) Local[I]=P<0 ? Pose[I] : Pose[I].GetRelativeTransform(Pose[P]);
            else
            {
                Local[I]=S.GetRefBonePose()[I];
                Pose[I]=P<0 ? Local[I] : Local[I]*Pose[P];
            }
            Local[I].NormalizeRotation();
            Written[I]=false;
        }
        Part->MarkRefreshTransformDirty();
        Part->RefreshBoneTransforms();
    }
};

struct FSpecimen
{
    FRig Rig;
    FMotion Motion;
    FVector Point=FVector::ZeroVector, Lock=FVector::ZeroVector;
    TWeakObjectPtr<class UAudioComponent> Wings;
    FQuat Face=FQuat::Identity;
    double LastTime=0, Died=-1, Cue=0, LastContact=-1, Health=1;
    uint8 Kind=0;
    bool bSeen=false;
};

struct FPress
{
    FRig Rig;
    FVector StartShoe=FVector::ZeroVector;
    double StartExtension=0;
    bool bFromLeft=false, bBlade=false, bOuter=false;
    double Yaw=0, Sensor=0, LastTime=0, PreviousYaw=0;
    int32 Serial=-1;
    TArray<FTransform> From;
    FVector Ram=FVector::ZeroVector, Shoe=FVector::ZeroVector, Muzzle=FVector::ZeroVector;
    FVector Shot=FVector::ZeroVector;
    double Extension=0, ShotAge=-1;
    bool bLeft=false, bCaptured=false;
    uint32 Sounds=0;
};

float ListenerGain(UWorld* World,const FVector& Location);

enum ESound : uint8
{
    Lift, Strike, Brake, Vent, Swish, Fire, Step, Bite, Land, Strain, Shell, Flutter, Furnace, Ratchet, Exhaust
};
}

struct FNoctisPerformance
{
    NoctisPose::FPress Press;
    TMap<int32,NoctisPose::FSpecimen> Animals;
};
