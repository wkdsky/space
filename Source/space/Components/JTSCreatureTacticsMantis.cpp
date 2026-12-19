#include "space/Components/JTSCreatureTacticsComponent.h"
#include "EngineUtils.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Planets/Mars/JTSMarsBioDevices.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"

void UJTSCreatureTacticsComponent::UpdateMantis(AJTSPlanetSurfaceCreature& C, float Dt)
{
    const auto Now = GetWorld()->GetTimeSeconds();
    const auto Position = C.GetActorLocation();
    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), Home);
    if (!Room) return;
    if (Posture == EJTSCreaturePosture::Stunned && Now < StateUntil) return;
    for (TActorIterator<AJTSGreenhouseLightZone> It(GetWorld()); It; ++It)
        if (It->UVActive() && It->Contains(Position))
        {
            SetPosture(EJTSCreaturePosture::Stunned, 1);
            return;
        }
    AJTSCharacter* Target = nullptr;
    double Best = FMath::Square(2400.);
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        const double D = FVector::DistSquared(Position, It->GetActorLocation());
        if (D < Best && UJTSMarsPerceptionSubsystem::IsActivePlayer(*It) && Room->Contains(It->GetActorLocation()))
        {
            Target = *It;
            Best = D;
        }
    }
    if (Target)
    {
        if (Posture != EJTSCreaturePosture::Warning && Posture != EJTSCreaturePosture::Attack)
            SetPosture(EJTSCreaturePosture::Warning, 7);
        if (Posture == EJTSCreaturePosture::Warning && Now >= StateUntil)
            SetPosture(EJTSCreaturePosture::Attack, 2.5);
        if (Posture == EJTSCreaturePosture::Attack)
        {
            C.MoveTowards(Target->GetActorLocation(), 1050, Dt);
            if (Best < FMath::Square(160.)) Target->GetHealthComponent()->ApplyDamage(18,nullptr,&C);
            if (Now >= StateUntil || Best < FMath::Square(160.)) SetPosture(EJTSCreaturePosture::Stunned, 2);
        }
        return;
    }
    if (Posture != EJTSCreaturePosture::Rest) SetPosture(EJTSCreaturePosture::Rest, 0);
    C.MoveTowards(Home + Room->GetActorRightVector() * (650*FMath::Sin(Now*.32+Home.X)), 180, Dt);
}
