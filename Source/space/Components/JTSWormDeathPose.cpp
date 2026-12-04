#include "space/Components/JTSWormDeathPose.h"

#include "Animation/AnimSequence.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"

bool FJTSWormDeathPose::Play(UStaticMeshComponent& Source, const FVector& Ground, const FQuat& GroundRotation,
    USkeletalMeshComponent** ScannableBody) const
{
    if (!Mesh || !Curl) return false;
    const bool bDedicated = Source.GetNetMode() == NM_DedicatedServer;
    if (bDedicated && !ScannableBody) return true;

    AActor* Owner = Source.GetOwner();
    auto* Corpse = NewObject<USkeletalMeshComponent>(Owner, TEXT("WormDeathVisual"));
    Corpse->SetSkeletalMeshAsset(Mesh);
    Corpse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Corpse->SetCanEverAffectNavigation(false);
    Corpse->SetAbsolute(true, true, true);
    Corpse->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
    const FTransform Start = Source.GetComponentTransform();
    const FTransform Finish(GroundRotation, Ground, Start.GetScale3D());
    Corpse->SetWorldTransform(bDedicated ? Finish : Start);
    Corpse->RegisterComponent();
    Corpse->PlayAnimation(Curl, false);
    Source.SetVisibility(false);
    if (ScannableBody) *ScannableBody = Corpse;
    const float Duration = Curl->GetPlayLength();
    if (bDedicated)
    {
        Corpse->SetPosition(Duration, false);
        Corpse->bPauseAnims = true;
        Corpse->RefreshBoneTransforms();
        Corpse->SetComponentTickEnabled(false);
        return true;
    }

    UWorld* World = Owner->GetWorld();
    const double Started = World->GetTimeSeconds();
    const TSharedRef<FTimerHandle> Timer = MakeShared<FTimerHandle>();
    World->GetTimerManager().SetTimer(*Timer, FTimerDelegate::CreateWeakLambda(Corpse,
        [Corpse, World, Started, Duration, Start, Finish, Timer]()
        {
            const double Age = World->GetTimeSeconds() - Started;
            const double Landing = FMath::SmoothStep(0., double(Duration) * .70, Age);
            FTransform Pose;
            Pose.Blend(Start, Finish, Landing);
            Corpse->SetWorldTransform(Pose);
            if (Age < Duration) return;
            Corpse->SetPosition(Duration, false);
            Corpse->bPauseAnims = true;
            Corpse->RefreshBoneTransforms();
            Corpse->SetComponentTickEnabled(false);
            World->GetTimerManager().ClearTimer(*Timer);
        }), 1.f / 30.f, true);
    return true;
}
