#include "space/Planets/Mars/JTSDustDevilSpawner.h"
#include "space/Planets/Mars/JTSDustDevil.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Player/JTSCharacter.h"
#include "space/Components/JTSHealthComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "TimerManager.h"

namespace
{
double FootprintDistance(const AJTSPlanetAnchor& Planet,const FVector& SurfacePoint,const AActor& Landmark)
{
    // The coarse navigation radius can differ greatly from the actual local mesh radius.
    const FVector Center=Planet.GetPlanetCenter();
    const FVector Up=(SurfacePoint-Center).GetSafeNormal();
    const FVector OtherUp=(Landmark.GetActorLocation()-Center).GetSafeNormal();
    return FMath::Atan2(Up.Cross(OtherUp).Size(),Up.Dot(OtherUp))*FVector::Distance(SurfacePoint,Center);
}
}

AJTSDustDevilSpawner::AJTSDustDevilSpawner()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AJTSDustDevilSpawner::Activate(AJTSPlanetAnchor* InPlanet)
{
    if (!HasAuthority() || !IsValid(InPlanet) || Planet==InPlanet) return;
    Deactivate();
    Planet=InPlanet;
    GetWorldTimerManager().SetTimer(PopulationTimer,this,&ThisClass::UpdatePopulation,1.f,true);
}

void AJTSDustDevilSpawner::Deactivate()
{
    GetWorldTimerManager().ClearTimer(PopulationTimer);
    Planet.Reset();
    auto OldStorms=MoveTemp(Storms);
    for (auto Storm:OldStorms) if (Storm.IsValid()) Storm->Destroy();
    SpawnedFor.Reset();
    Cooldowns.Reset();
    Players.Reset();
}

void AJTSDustDevilSpawner::EndPlay(const EEndPlayReason::Type Reason)
{
    Deactivate();
    Super::EndPlay(Reason);
}

bool AJTSDustDevilSpawner::IsSurfacePlayer(const AJTSCharacter* Player) const
{
    if (!Planet.IsValid() || !IsValid(Player) || !Cast<APlayerController>(Player->GetController()) ||
        Player->GetGameplayPlanet()!=Planet.Get() || Player->IsBoarded() || Player->GetHealthComponent()->IsDead()) return false;
    const FVector Position=Player->GetActorLocation();
    for (const auto& Zone:Exclusions)
        if (Zone.bShelter && IsValid(Zone.Center) &&
            FootprintDistance(*Planet.Get(),Position,*Zone.Center)<Zone.Radius) return false;
    FJTSPlanetSurfaceHit Hit;
    return !AJTSInteriorZone::FindAt(GetWorld(),Position) && Planet->ProjectPointToSurface(Position,Hit)
        && FVector::DistSquared(Position,Hit.ImpactPoint)<=FMath::Square(SurfaceTolerance)
        && FVector::DotProduct(Position-Hit.ImpactPoint,Planet->GetRadialUpVector(Position))>=-10;
}

bool AJTSDustDevilSpawner::CanLiftSpecies(const AJTSPlanetSurfaceCreature* Creature) const
{
    for (const auto& Species:SusceptibleSpecies)
        if (Species && Creature->IsA(Species)) return true;
    return false;
}

bool AJTSDustDevilSpawner::SafeGround(FVector Position,float Clearance,FVector& Ground) const
{
    FJTSPlanetSurfaceHit Hit;
    if (!Planet.IsValid() || !Planet->ProjectPointToSurface(Position,Hit)) return false;
    if (FVector::DotProduct(Hit.ImpactNormal,Planet->GetRadialUpVector(Hit.ImpactPoint))
        <FMath::Cos(FMath::DegreesToRadians(MaxSlopeDegrees))) return false;
    for (const auto& Zone:Exclusions)
    {
        if (!IsValid(Zone.Center)) continue;
        // Compare surface footprints even when the landmark origin sits above or below its rim.
        const float Distance=FootprintDistance(*Planet.Get(),Hit.ImpactPoint,*Zone.Center);
        if (Distance<=Zone.Radius+Clearance) return false;
    }
    Ground=Hit.ImpactPoint;
    return true;
}

bool AJTSDustDevilSpawner::CanRoam(const AJTSDustDevil* Storm,const FVector& Candidate) const
{
    const double RadiusSq=FMath::Square(SpawnDistance.Y);
    for (auto Player:Players)
    {
        if (!Player.IsValid() || FVector::DistSquared(Player->GetActorLocation(),Candidate)>RadiusSq) continue;
        for (auto Other:Storms)
            if (Other.IsValid() && Other.Get()!=Storm && FVector::DistSquared(Other->GetActorLocation(),Player->GetActorLocation())<=RadiusSq)
                return false;
    }
    return true;
}

void AJTSDustDevilSpawner::StormFinished(AJTSDustDevil* Storm)
{
    if (!Planet.IsValid()) return;
    Storms.Remove(Storm);
    TWeakObjectPtr<AJTSCharacter> OriginalPlayer;
    if (SpawnedFor.RemoveAndCopyValue(Storm,OriginalPlayer) && OriginalPlayer.IsValid())
        Cooldowns.Add(OriginalPlayer,GetWorld()->GetTimeSeconds()+FMath::RandRange(RespawnSeconds.X,RespawnSeconds.Y));
    for (auto Player:Players)
        if (Player.IsValid() && FVector::DistSquared(Player->GetActorLocation(),Storm->GetActorLocation())<=FMath::Square(SpawnDistance.Y+1000))
            Cooldowns.Add(Player,GetWorld()->GetTimeSeconds()+FMath::RandRange(RespawnSeconds.X,RespawnSeconds.Y));
}

void AJTSDustDevilSpawner::UpdatePopulation()
{
    Players.Reset();
    for (TActorIterator<AJTSCharacter> It(GetWorld());It;++It)
        if (IsSurfacePlayer(*It)) Players.Add(*It);
    for (auto It=Cooldowns.CreateIterator();It;++It)
        if (!It.Key().IsValid() || It.Value()<=GetWorld()->GetTimeSeconds()) It.RemoveCurrent();
    Storms.RemoveAll([](const auto& Storm){ return !Storm.IsValid(); });
    // When groups converge, keep the oldest weather front in each player's neighbourhood.
    TSet<TWeakObjectPtr<AJTSCharacter>> Occupied;
    for (auto Storm:Storms)
    {
        if (Players.IsEmpty()) { Storm->Dissipate(); continue; }
        TArray<TWeakObjectPtr<AJTSCharacter>> Near;
        for (auto Player:Players)
            if (FVector::DistSquared(Player->GetActorLocation(),Storm->GetActorLocation())<=FMath::Square(SpawnDistance.Y))
                Near.Add(Player);
        if (Near.ContainsByPredicate([&Occupied](auto Player){return Occupied.Contains(Player);})) Storm->Dissipate();
        else for (auto Player:Near) Occupied.Add(Player);
    }
    for (const auto& Pair:SpawnedFor) Occupied.Add(Pair.Value);
    if (!StormClass || Storms.Num()>=MaxStorms) return;
    const auto* Defaults=StormClass->GetDefaultObject<AJTSDustDevil>();
    for (auto Player:Players)
    {
        if (Occupied.Contains(Player) || Cooldowns.Contains(Player)) continue;
        const FVector P=Player->GetActorLocation();
        const FVector Up=Planet->GetRadialUpVector(P);
        FVector Forward,Right;
        Up.FindBestAxisVectors(Forward,Right);
        for (int32 Try=0;Try<16;++Try)
        {
            const FVector Dir=Forward.RotateAngleAxis(FMath::FRandRange(-180.f,180.f),Up);
            FVector Ground;
            if (!SafeGround(P+Dir*FMath::RandRange(SpawnDistance.X,SpawnDistance.Y),Defaults->CaptureRadius,Ground) || !CanRoam(nullptr,Ground)) continue;
            double Nearest=MAX_dbl;
            bool Cooling=false;
            for (auto Other:Players)
            {
                const double Distance=FVector::Distance(Ground,Other->GetActorLocation());
                Nearest=FMath::Min(Nearest,Distance);
                Cooling |= Distance<=SpawnDistance.Y && Cooldowns.Contains(Other);
            }
            if (Cooling || Nearest<SpawnDistance.X || Nearest>SpawnDistance.Y) continue;
            FActorSpawnParameters Params;
            Params.Owner=this;
            Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
            const FRotator Rotation=FRotationMatrix::MakeFromZX(Planet->GetRadialUpVector(Ground),-Dir).Rotator();
            if (auto* NewStorm=GetWorld()->SpawnActor<AJTSDustDevil>(StormClass,Ground,Rotation,Params))
            {
                Storms.Add(NewStorm);
                SpawnedFor.Add(NewStorm,Player);
            }
            return;
        }
    }
}
