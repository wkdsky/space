#include "space/World/JTSVibrationLure.h"
#include "Components/StaticMeshComponent.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "Engine/World.h"

AJTSVibrationLure::AJTSVibrationLure()
{
    bReplicates = true;
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    SetRootComponent(Mesh);
}
bool AJTSVibrationLure::CanInteract_Implementation(APawn* Pawn) const
{
    return UJTSBossCombatComponent::IsLivingParticipant(Pawn) && IsValid(Encounter)
        && FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) <= FMath::Square(300.f);
}
void AJTSVibrationLure::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanInteract_Implementation(Pawn) || GetWorld()->GetTimeSeconds() < NextPulse) return;
    NextPulse = GetWorld()->GetTimeSeconds() + 3.;
    GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>()->EmitVibration(GetActorLocation(), 12.f, this);
    if (IsValid(Encounter->ActiveBoss)) Encounter->ActiveBoss->Combat->ApproachLure(this);
}
