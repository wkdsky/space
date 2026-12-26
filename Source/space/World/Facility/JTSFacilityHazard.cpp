#include "space/World/Facility/JTSFacilityHazard.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "Engine/GameInstance.h"
#include "Engine/LocalFogVolume.h"
#include "Components/LocalFogVolumeComponent.h"
#include "EngineUtils.h"
#include "TimerManager.h"
#include "Net/UnrealNetwork.h"
#include "Kismet/GameplayStatics.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
AJTSFacilityHazard::AJTSFacilityHazard()
{
    bReplicates=true; PrimaryActorTick.bCanEverTick=false;
    Bounds=CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds")); SetRootComponent(Bounds); Bounds->SetBoxExtent(FVector(300)); Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual")); Visual->SetupAttachment(Bounds); Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Conditions=CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}
void AJTSFacilityHazard::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Triggered();
    if (Kind == EJTSFacilityHazardKind::SporeFog)
    {
        bAlwaysRelevant = true;
        bShowSporeMesh = Visual->IsVisible();
        bSporePresentationInitialized = true;
        OnRep_FogCleared();
        if (HasAuthority()) Update();
    }
    if (HasAuthority()) GetWorldTimerManager().SetTimer(UpdateTimer,this,&ThisClass::Update,.25f,true);
}
void AJTSFacilityHazard::Arm() { if(HasAuthority() && !bTriggered && GetWorld()->GetTimeSeconds()>=ResetAt) bForcedTrigger=true; }
void AJTSFacilityHazard::Update()
{
    if (Kind == EJTSFacilityHazardKind::SporeFog)
    {
        const bool bShouldClear = ShouldClearSporeFog();
        const double Time = VentClock();
        // Already powered when loading the level: don't replay the purge.
        const double Start = !bShouldClear || VentSeconds <= 0.f ? -1. :
            VentStartedAt >= 0. ? VentStartedAt : HasActorBegunPlay() ? Time : 0.;
        const bool bFinished = bShouldClear && (bFogCleared || Start < 0. || !HasActorBegunPlay() || Time - Start >= VentSeconds);
        if (VentStartedAt != Start || bFogCleared != bFinished)
        {
            VentStartedAt = Start;
            bFogCleared = bFinished;
            OnRep_FogCleared();
            FlushNetDormancy();
            ForceNetUpdate();
        }
        if (bFogCleared) return;
    }
    if (!Conditions->IsSatisfied()) return;
    const double Now=GetWorld()->GetTimeSeconds();
    TArray<AJTSCharacter*> Occupants;
    const FVector Extent=Bounds->GetUnscaledBoxExtent();
    for (TActorIterator<AJTSCharacter> It(GetWorld());It;++It)
    {
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)) continue;
        if (Kind == EJTSFacilityHazardKind::SporeFog)
        {
            if (!ContainsSporeFog(GetSporeSampleLocation(**It))) continue;
            if (It->GetHealthComponent()->ApplyDamage(DamagePerSecond * .25f, nullptr, this, true) <= 0.f) continue;
            if (auto* Controller = Cast<AJTSPlayerController>(It->GetController()))
            {
                const TWeakObjectPtr<AJTSCharacter> Player(*It);
                if (Now >= NextSporeNotice.FindRef(Player))
                {
                    Controller->ClientShowExpeditionNotice(NSLOCTEXT("JTS", "SporeFogDamage", "孢子雾伤害 · 转移到高处"));
                    NextSporeNotice.Add(Player, Now + 4.3);
                }
            }
            continue;
        }
        const FVector L=GetActorTransform().InverseTransformPosition(It->GetActorLocation()).GetAbs();
        if (L.X>Extent.X || L.Y>Extent.Y || L.Z>Extent.Z) continue;
        Occupants.Add(*It);
        if (Kind == EJTSFacilityHazardKind::Slag && !bEruptingSlag)
            It->GetHealthComponent()->ApplyDamage(DamagePerSecond * .25f, nullptr, this);
    }
    const bool bOverloaded=Kind==EJTSFacilityHazardKind::IceLoad?Occupants.Num()>MaximumOccupants:!Occupants.IsEmpty();
    if (Kind==EJTSFacilityHazardKind::SporeFog || (Kind == EJTSFacilityHazardKind::Slag && !bEruptingSlag)) return;
    if (!bTriggered && ResetAt<=Now && (Kind==EJTSFacilityHazardKind::DustSweep || bOverloaded || bForcedTrigger))
    {
        if (!TriggerAt) { TriggerAt=Now+WarningSeconds; bWarning=true; OnRep_Warning(); ForceNetUpdate(); }
        if (Now>=TriggerAt)
        {
            bTriggered=true; bWarning=false;bForcedTrigger=false; OnRep_Triggered(); ForceNetUpdate(); ResetAt=Now+RecoverySeconds;
            auto* E=GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
            if (!CompletedFlag.IsNone()) E->SetFacilityFlag(CompletedFlag);
            if (Kind==EJTSFacilityHazardKind::DustSweep) { for (FName F:SweepFlags) E->SetFacilityFlag(F); for (auto* C:Occupants) C->LaunchCharacter(GetActorForwardVector()*350+C->GetActorUpVector()*100,true,true); }
            if (Kind==EJTSFacilityHazardKind::IceLoad || Kind==EJTSFacilityHazardKind::FallingIce) for (auto* C:Occupants) C->GetHealthComponent()->ApplyDamage(DamagePerSecond,nullptr,this);
        }
    }
    else if (!bTriggered) { TriggerAt=0; if (bWarning) { bWarning=false; ForceNetUpdate(); } }
    if (bTriggered && Now>=ResetAt) { bTriggered=false; TriggerAt=0; ResetAt=Now+RecoverySeconds; OnRep_Triggered(); ForceNetUpdate(); }
    if (bTriggered && Kind == EJTSFacilityHazardKind::Slag)
    {
        for (AJTSCharacter* Character : Occupants)
            Character->GetHealthComponent()->ApplyDamage(DamagePerSecond * .25f, nullptr, this);
    }
}
FVector AJTSFacilityHazard::GetSporeSampleLocation(const AJTSCharacter& Character)
{
    return Character.GetActorLocation() + Character.GetActorUpVector()
        * (Character.GetCapsuleComponent()->GetScaledCapsuleHalfHeight() * .75f);
}
double AJTSFacilityHazard::VentClock() const
{
    const auto* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}
bool AJTSFacilityHazard::ContainsSporeFog(const FVector& Point) const
{
    if (bFogCleared) return false;
    const FTransform& Transform = Bounds->GetComponentTransform();
    const FVector Local = Transform.InverseTransformPosition(Point);
    const FVector Extent = Bounds->GetUnscaledBoxExtent();
    const double Height = (Local.Z + Extent.Z) * FMath::Abs(Transform.GetScale3D().Z);
    // Adjacent fog tiles share an edge. Reject distant samples before querying power and the vent clock.
    if (Local.X < -Extent.X || Local.X >= Extent.X || Local.Y < -Extent.Y || Local.Y >= Extent.Y
        || Local.Z > Extent.Z || Height < 0. || Height > MaxFogTopHeightCm) return false;
    if (VentStartedAt >= 0. && VentSeconds > 0.f && Extent.X > 0.)
    {
        // Match the advancing front in the visual. Only the trailing air is safe.
        const double X = Local.X / Extent.X;
        const double Arrival = VentDirection ? .5 * (1. + X * VentDirection) : 1. - FMath::Abs(X);
        if (VentClock() - VentStartedAt >= VentSeconds * (.08 + .92 * Arrival)) return false;
    }
    return Conditions->IsSatisfied();
}
bool AJTSFacilityHazard::ShouldClearSporeFog() const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(CompletedFlag)
        && (FogClearPowerFlag.IsNone() || Perception->HasFacilityFlag(FogClearPowerFlag));
}
namespace
{
// One message per purge transition. A stationary bank may border two independent lanes.
// Primitive data slot 3 stores half-width, 4..6 and 8..10 drive the -Y and +Y edges.
void SendCrossflowToBanks(const AJTSFacilityHazard& Lane, float Start, float Seconds)
{
    const FVector Jet = Lane.Bounds->GetScaledBoxExtent();
    if (Jet.X <= UE_SMALL_NUMBER) return;
    const FVector Axis = Lane.GetActorRightVector();
    for (TActorIterator<AJTSFacilityHazard> It(Lane.GetWorld()); It; ++It)
    {
        if (It->Kind != EJTSFacilityHazardKind::SporeFog || It->VentSeconds > 0.f
            || It->ImmersedView != Lane.ImmersedView || It->GetActorRightVector().Dot(Axis) < .9999) continue;
        const FVector Delta = Lane.GetActorLocation() - It->GetActorLocation();
        const FVector Size = It->Bounds->GetScaledBoxExtent();
        const double Y = Delta.Dot(Axis);
        if (!FMath::IsNearlyEqual(FMath::Abs(Y), Size.Y + Jet.Y, 1.)
            || FMath::Abs(Delta.Dot(Lane.GetActorForwardVector())) > 1.
            || FMath::Abs(Delta.Dot(Lane.GetActorUpVector())) > 1.) continue;
        It->Visual->SetCustomPrimitiveDataFloat(3, float(Size.Y));
        It->Visual->SetCustomPrimitiveDataVector4(Y < 0. ? 4 : 8, FVector4(Start, Seconds, Size.X / Jet.X, 0.));
    }
}
}

void AJTSFacilityHazard::OnRep_FogCleared()
{
    if (Kind != EJTSFacilityHazardKind::SporeFog) return;
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
    {
        if (bFogCleared) Perception->UnregisterFog(this);
        else Perception->RegisterFog(this, 0, ImmersedView ? 1.f : .5f, Bounds);
    }
    // Initial replication can call this before BeginPlay captures the authored visibility.
    if (bSporePresentationInitialized && GetNetMode() != NM_DedicatedServer)
    {
        if (VentSeconds > 0.f)
        {
            // Translate the replicated server timestamp to material game time, also for late arrivals.
            const float Elapsed = float(FMath::Max(0., VentClock() - VentStartedAt));
            const float Start = GetWorld()->GetTimeSeconds() - Elapsed;
            const float Duration = VentStartedAt < 0. ? 0.f : VentSeconds;
            Visual->SetCustomPrimitiveDataFloat(0, Start);
            Visual->SetCustomPrimitiveDataFloat(1, Duration);
            Visual->SetCustomPrimitiveDataFloat(2, float(VentDirection));
            if (!VentDirection) SendCrossflowToBanks(*this, Start, Duration);
        }
        Visual->SetVisibility(bShowSporeMesh && !bFogCleared, true);
    }
    for (const auto& Volume : SporeFogVolumes)
    {
        if (IsValid(Volume)) Volume->GetComponent()->SetVisibility(!bFogCleared);
    }
}
void AJTSFacilityHazard::OnRep_Triggered()
{
    if(bTriggered && TriggerSound && GetNetMode()!=NM_DedicatedServer) UGameplayStatics::PlaySoundAtLocation(this,TriggerSound,GetActorLocation());
    if (Kind==EJTSFacilityHazardKind::DustSweep) Visual->SetVisibility(bTriggered,true);
    if (Kind == EJTSFacilityHazardKind::Slag && bEruptingSlag) Visual->SetVisibility(bTriggered, true);
    for (const auto& Floor:AffectedFloors) if (IsValid(Floor)) { Floor->SetActorEnableCollision(!bTriggered); Floor->SetActorHiddenInGame(bTriggered); }
    if (Kind==EJTSFacilityHazardKind::FallingIce)
        Visual->SetRelativeLocation(bTriggered?FVector(0,0,-300):FVector::ZeroVector);
}
void AJTSFacilityHazard::OnRep_Warning()
{
    if(bWarning && WarningSound && GetNetMode()!=NM_DedicatedServer) UGameplayStatics::PlaySoundAtLocation(this,WarningSound,GetActorLocation());
}
void AJTSFacilityHazard::EndPlay(const EEndPlayReason::Type R)
{
    if (auto* World=GetWorld())
    {
        World->GetTimerManager().ClearTimer(UpdateTimer);
        if (Kind == EJTSFacilityHazardKind::SporeFog)
            if (auto* Perception = World->GetSubsystem<UJTSMarsPerceptionSubsystem>()) Perception->UnregisterFog(this);
    }
    Super::EndPlay(R);
}
void AJTSFacilityHazard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AJTSFacilityHazard,bTriggered); DOREPLIFETIME(AJTSFacilityHazard,bWarning); DOREPLIFETIME(AJTSFacilityHazard,bFogCleared); DOREPLIFETIME(AJTSFacilityHazard,VentStartedAt); }
