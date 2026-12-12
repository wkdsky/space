#include "space/World/Facility/JTSFacilityHazard.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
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
        if (bFogCleared != bShouldClear)
        {
            bFogCleared = bShouldClear;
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
bool AJTSFacilityHazard::ContainsSporeFog(const FVector& Point) const
{
    if (bFogCleared || !Conditions->IsSatisfied()) return false;
    const FTransform& Transform = Bounds->GetComponentTransform();
    const FVector Local = Transform.InverseTransformPosition(Point);
    const FVector Extent = Bounds->GetUnscaledBoxExtent();
    const double Height = (Local.Z + Extent.Z) * FMath::Abs(Transform.GetScale3D().Z);
    // Adjacent fog tiles share an edge; only one tile owns a point on that edge.
    return Local.X >= -Extent.X && Local.X < Extent.X && Local.Y >= -Extent.Y && Local.Y < Extent.Y && Local.Z <= Extent.Z
        && Height >= 0 && Height <= MaxFogTopHeightCm;
}
bool AJTSFacilityHazard::ShouldClearSporeFog() const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(CompletedFlag)
        && (FogClearPowerFlag.IsNone() || Perception->HasFacilityFlag(FogClearPowerFlag));
}
void AJTSFacilityHazard::OnRep_FogCleared()
{
    if (Kind != EJTSFacilityHazardKind::SporeFog) return;
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
    {
        if (bFogCleared) Perception->UnregisterFog(this);
        else Perception->RegisterFog(this, 0, .5f, Bounds);
    }
    // Initial replication can call this before BeginPlay captures the authored visibility.
    if (bSporePresentationInitialized)
        Visual->SetVisibility(bShowSporeMesh && !bFogCleared, true);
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
void AJTSFacilityHazard::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const { Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AJTSFacilityHazard,bTriggered); DOREPLIFETIME(AJTSFacilityHazard,bWarning); DOREPLIFETIME(AJTSFacilityHazard,bFogCleared); }
