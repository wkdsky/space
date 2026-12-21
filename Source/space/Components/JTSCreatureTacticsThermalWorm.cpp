#include "space/Components/JTSCreatureTacticsComponent.h"
#include "Animation/AnimSequence.h"
#include "space/Components/JTSThermalWormAnimInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/World.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"

double UJTSCreatureTacticsComponent::WormProgress() const
{
    const double Elapsed = FMath::Clamp((GetBurrowTime() - WormTransitionStart) / 1.2, 0., 1.);
    return bIsTamed ? Elapsed : 1. - Elapsed;
}

void UJTSCreatureTacticsComponent::SetWormTamed(bool bTamed)
{
    auto* Creature = Cast<AJTSPlanetSurfaceCreature>(GetOwner());
    if (!Creature || !Creature->HasAuthority() || !Creature->IsAlive() || Tactic != EJTSCreatureTactic::BurrowBite
        || !AdultWormMesh || !WormTransition || bIsTamed == bTamed) return;
    const double Progress = WormProgress();
    bIsTamed = bTamed;
    WormTransitionStart = GetBurrowTime() - 1.2 * (bTamed ? Progress : 1. - Progress);
    RefreshPresentation();
    Creature->ForceNetUpdate();
}

void UJTSCreatureTacticsComponent::UpdateThermalWorm()
{
    if (GetNetMode() == NM_DedicatedServer)
    {
        if (bIsTamed && WormProgress() >= 1.) GetWorld()->GetTimerManager().ClearTimer(BurrowPoseTimer);
        return;
    }
    auto* Creature = CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    auto* Mesh = Creature->Mesh.Get();
    const bool bYoung = RoomWormMode == EJTSRoomWormMode::Hatchling || bSpawnAsRoomHatchling;
    auto* Asset = bYoung && YoungWormMesh ? YoungWormMesh.Get() : AdultWormMesh.Get();
    const bool bDead = Creature->Health->IsDead() || Creature->State == EJTSForagerState::Dead;
    if (Mesh->GetSkeletalMeshAsset() != Asset)
    {
        Mesh->EmptyOverrideMaterials();
        Mesh->SetSkeletalMesh(Asset);
        Mesh->SetRelativeScale3D(FVector::OneVector);
    }
    const float Alpha = bDead ? 1.f : float(WormProgress());
    if (Alpha > 0.f) Mesh->SetRelativeLocationAndRotation(BodyOffset, FRotator::ZeroRotator);
    if (auto* Anim = Cast<UJTSThermalWormAnimInstance>(Mesh->GetAnimInstance()))
    {
        Anim->ClosedFraction = Alpha;
        Anim->bIsClosing = bIsTamed || bDead;
    }
    else
    {
        if (!Mesh->GetSingleNodeInstance())
        {
            Mesh->PlayAnimation(WormTransition, false);
            Mesh->Stop();
        }
        Mesh->SetPosition(Alpha * WormTransition->GetPlayLength(), false);
    }
    const float Heat = Alpha < 1.f/3.f ? 1.f - 1.95f * Alpha : .525f * (1.f - Alpha);
    Mesh->SetScalarParameterValueOnMaterials(TEXT("HeatAlpha"), Heat);
    const bool bHot = !bDead && Heat > .08f && Posture == EJTSCreaturePosture::Attack;
    if (WormHeatEffect && bHot && !WormSteam)
    {
        WormSteam = NewObject<UNiagaraComponent>(Creature);
        WormSteam->SetupAttachment(Mesh, TEXT("Neck_Collar_Sheath"));
        WormSteam->SetAutoActivate(false);
        WormSteam->SetAsset(WormHeatEffect);
        WormSteam->SetRelativeScale3D(FVector(.12));
        WormSteam->RegisterComponent();
    }
    if (WormSteam && !bHot && WormSteam->IsActive()) WormSteam->Deactivate();
    if (bHot && WormSteam && !WormSteam->IsActive())
    {
        WormSteam->Activate(true);
        for (int32 Index = 0; Index < 4; ++Index)
        {
            WormSteam->SetEmitterEnable(FName(*FString::Printf(TEXT("SonicJet%d"), Index)), false);
            WormSteam->SetEmitterEnable(FName(*FString::Printf(TEXT("Filings%d"), Index)), false);
        }
    }
    if (bIsTamed && Alpha >= 1.f) GetWorld()->GetTimerManager().ClearTimer(BurrowPoseTimer);
}
