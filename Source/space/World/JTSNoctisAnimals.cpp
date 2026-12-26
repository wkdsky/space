#include "space/World/JTSNoctisRig.h"
#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSNoctisAdds.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSMirrorDefenseComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Pawn.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"

namespace NoctisPose
{
void Louse(FRig&, const FMotion&);
void Mantis(FRig&, const FMotion&);
void Worm(FRig&, const FMotion&);

void Animate(FSpecimen& A,const FTransform& Frame)
{
    auto* Mesh=A.Rig.Skin.Get();
    if (!Mesh) return;
    auto P=A.Point;
    if (A.Motion.Death>=0) P.Z=FMath::Max(0.,P.Z-490.*FMath::Square(A.Motion.Death));
    Mesh->SetWorldTransform(FTransform(A.Face,P)*Frame);
    if (A.Kind==1) Mantis(A.Rig,A.Motion);
    else if (A.Kind==2)
    {
        Worm(A.Rig,A.Motion);
        Mesh->SetScalarParameterValueOnMaterials(TEXT("HeatAlpha"),.24f+.41f*FMath::Exp(-4.f*FMath::Abs(A.Motion.Contact)));
    }
    else Louse(A.Rig,A.Motion);
    A.Rig.Apply();
}
}

void UJTSNoctisComponent::PoseAnimals(double Time)
{
    using namespace NoctisPose;
    auto& Animals=Performance->Animals;
    const auto Frame=ArenaFrame();
    for (auto& Entry : Animals) Entry.Value.bSeen=false;
    for (const FJTSAddMotion& Event : Room()->Adds->GetMotions())
    {
        auto* Body=Event.Body.Get();
        if (!IsValid(Body) || Action==ENocAction::Idle || Committed()) continue;
        auto& A=Animals.FindOrAdd(Event.Id);
        A.bSeen=true;
        A.Lock=Event.Lock;
        auto& M=A.Motion;
        const bool Fly=Event.Kind==1, Tunnel=Event.Kind==2;
        FVector P=Frame.InverseTransformPosition(Body->GetActorLocation());
        FQuat Face=Frame.GetRotation().Inverse()*Body->GetActorQuat();
        if (!A.Rig.Skin.IsValid())
        {
            A.Kind=Event.Kind;
            M.bYoung=Body->ActorHasTag(TEXT("BioLouseYoung"));
            auto* Original=Body->FindComponentByClass<UJTSReflectorSkeletalMeshComponent>();
            auto* Tactics=Body->FindComponentByClass<UJTSCreatureTacticsComponent>();
            if (!Original || !Tactics) continue;
            auto* Asset=Tunnel ? Original->GetSkeletalMeshAsset() : Skins[Fly ? 2 : int32(M.bYoung)].Get();
            if (!Asset) continue;
            A.Rig.Init(GetOwner(),Asset);
            A.Rig.Skin->SetCustomPrimitiveDataFloat(0,0.f);
            Original->SetHiddenInGame(true,true);
            for (auto* Part : TInlineComponentArray<UStaticMeshComponent*>(Body))
                if (Part->GetStaticMesh()==Tactics->BodyMesh || Tunnel) Part->SetHiddenInGame(true);
            M.Distance=FMath::Fmod(53.43f*Event.Id,219.f);
            A.Point=P;
            A.Face=Face;
            A.LastTime=Time-.016;
        }
        const double Dt=FMath::Clamp(Time-A.LastTime,.001,.15);
        if (Dt<.064 && !A.Rig.Skin->WasRecentlyRendered(.22f) && A.Rig.Skin->GetLastRenderTime()>0 &&
            FMath::Abs(Time-Event.Contact)>.16) continue;
        const double Elapsed=Event.Contact ? Time-Event.Contact : -10.;
        M.Time=Time+.17*Event.Id;
        M.Contact=Elapsed;
        M.bHit=Event.bHit;
        if (Tunnel || (Fly && Event.Contact))
        {
            const FVector D=Event.Lock-Event.Origin;
            if (D.SizeSquared2D()>1.) Face=D.GetSafeNormal2D().Rotation().Quaternion();
            if (Tunnel)
            {
                P=Event.Lock;
                // The original thermal effect is created lazily by the shared
                // taming path. Suppress the duplicate, detached emitter.
                for (USceneComponent* Child:Body->FindComponentByClass<UJTSReflectorSkeletalMeshComponent>()->GetAttachChildren())
                    if (Child && Child->GetAttachSocketName()==TEXT("Neck_Collar_Sheath")) Child->SetHiddenInGame(true);
            }
            else if (Elapsed<=0.) P=FMath::Lerp(Event.Origin,Event.Lock,FMath::Square(FMath::Clamp(1.+Elapsed/.68,0.,1.)));
            else P=Event.Lock+(FVector(0,0,650)-470.*Event.Lock.GetSafeNormal2D(UE_SMALL_NUMBER,FVector::ForwardVector))*FMath::SmoothStep(1.,2.5,Elapsed);
        }
        else if (!Fly)
        {
            const double Range=IsValid(Event.Target) ? FVector::Dist2D(P,Frame.InverseTransformPosition(Event.Target->GetActorLocation())) : 1.e5;
            M.Reach=Event.Contact && Elapsed<.48 ? Event.Reach : FMath::Min(100.,Range);
            if (!Event.Contact || Elapsed>.48)
            {
                const double ETA=FMath::Max((Range-100.)/720.,Event.Contact ? 1.5-Elapsed : 0.);
                M.Contact=-FMath::Max(.012,ETA);
            }
            P.Z=0;
            if (M.Contact<-.10 && FVector::DistSquared(P,A.Point)<180.*180.)
                P=FMath::VInterpConstantTo(A.Point,P,Dt,740.f);
        }
        const FVector Travel=P-A.Point;
        M.Distance+=Travel.Size2D();
        M.Speed=FMath::FInterpTo(M.Speed,float(Travel.Size()/Dt),float(Dt),14.f);
        M.Height=P.Z;
        if (Travel.SizeSquared()>1.) M.Pitch=Travel.Rotation().Pitch;
        const auto Rot=FMath::QInterpConstantTo(A.Face,Face,Dt,Fly ? 4. : 13.);
        M.Turn=FMath::FInterpTo(M.Turn,float((Rot*A.Face.Inverse()).Rotator().Yaw/Dt),float(Dt),9.f);
        A.Face=Rot;
        A.Point=P;
        const double Health=Body->FindComponentByClass<UJTSHealthComponent>()->GetHealthNormalized();
        M.Hit=FMath::Clamp(float(M.Hit-Dt*5.+(A.Health-Health)*3.),0.f,1.f);
        A.Health=Health;
        if (Event.Contact && Time>=Event.Contact && Event.Contact!=A.LastContact)
        {
            A.LastContact=Event.Contact;
            if (Elapsed<.13)
            {
                Burst(Frame.TransformPosition(P),7);
                Sound(Fly?Land:Bite,P,Fly?.49f:.28f,Tunnel?.76f:1.22f);
            }
        }
        if (Fly && P.Z>40. && !A.Wings.IsValid() && CueAttenuation)
            A.Wings=UGameplayStatics::SpawnSoundAttached(Foley[Flutter],A.Rig.Skin.Get(),TEXT("thorax"),
                FVector::ZeroVector,EAttachLocation::KeepRelativeOffset,true,.32f,1.25f,0.f,CueAttenuation);
        if (A.Wings.IsValid()) A.Wings->SetVolumeMultiplier(.35f*FMath::SmoothStep(0.f,160.f,M.Height)*ListenerGain(GetWorld(),Frame.TransformPosition(P)));
        if (Time>A.Cue)
        {
            if (Tunnel && Elapsed<-.6) { Sound(Shell,P,.33f,.86f); A.Cue=Time+1.5; }
            else if (!Fly && !Tunnel && M.Speed>70) { Sound(Step,P,.13f,M.bYoung?1.72f:1.28f); A.Cue=Time+.24; }
        }
        A.LastTime=Time;
        Animate(A,Frame);

    }
    // Presentation mesh belongs to the encounter, never to a surviving damage target.
    for (auto It=Animals.CreateIterator(); It; ++It)
    {
        auto& A=It.Value();
        if (A.bSeen) continue;
        if (A.Died<0) { A.Died=Time; if (A.Wings.IsValid()) A.Wings->FadeOut(.18f,0.f); }
        A.Motion.Death=Time-A.Died;
        if (A.Motion.Death>=1.4f || Action==ENocAction::Idle)
        {
            if (auto* Skin=A.Rig.Skin.Get()) Skin->DestroyComponent();
            It.RemoveCurrent();
        }
        else Animate(A,Frame);
    }
}
