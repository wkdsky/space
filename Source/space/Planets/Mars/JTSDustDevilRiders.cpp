#include "space/Planets/Mars/JTSDustDevil.h"
#include "space/Planets/Mars/JTSDustDevilSpawner.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

void AJTSDustDevil::CaptureNearby()
{
    auto* Source=Spawner.Get();
    if (!Source || !Source->GetPlanet()) return;
    const FVector Up=GetActorUpVector();
    TArray<FOverlapResult> Hits;
    FCollisionObjectQueryParams Objects;
    Objects.AddObjectTypesToQuery(ECC_Pawn);
    Objects.AddObjectTypesToQuery(ECC_WorldDynamic);
    const FVector Center=GetActorLocation()+Up*CaptureRadius;
    GetWorld()->OverlapMultiByObjectType(Hits,Center,GetActorQuat(),Objects,
        FCollisionShape::MakeCapsule(CaptureRadius,CaptureRadius*2));
    for (auto& Hit:Hits)
    {
        AActor* Actor=Hit.GetActor();
        auto* Player=Cast<AJTSCharacter>(Actor);
        auto* Creature=Cast<AJTSPlanetSurfaceCreature>(Actor);
        if (Player)
        {
            if (!Player->CanBeCarriedByWind() || !Source->IsSurfacePlayer(Player)) continue;
        }
        else if (!Creature || !Creature->CanBeCarriedByWind(Source->GetPlanet()) || !Source->CanLiftSpecies(Creature)) continue;
        const FVector Location=Actor->GetActorLocation();
        const FVector Local=GetActorTransform().InverseTransformPosition(Location);
        if (Local.SizeSquared2D()>FMath::Square(CaptureRadius) || Local.Z< -20 || Local.Z>CaptureRadius*2 ||
            AJTSInteriorZone::FindAt(GetWorld(),Location)) continue;
        FVector Ground;
        if (!Source->SafeGround(Location,50,Ground)) continue;
        if (!Actor->AttachToActor(this,FAttachmentTransformRules::KeepWorldTransform)) continue;
        FRider& Rider=Riders.AddDefaulted_GetRef();
        Rider.Actor=Actor;
        Rider.InitialLocal=Local;
        Rider.GroundOffset=Player ? Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3 :
            FMath::Clamp((Location-Ground).Dot(Up),4.,100.);
        if (Player) Player->SetWindCarried(true);
        else Creature->SetWindCarried(true);
    }
}

void AJTSDustDevil::BeginThrow(FRider& Rider)
{
    AActor* Actor=Rider.Actor.Get();
    const FVector Up=GetActorUpVector();
    const FVector Out=FVector::VectorPlaneProject(Actor->GetActorLocation()-GetActorLocation(),Up).GetSafeNormal(UE_SMALL_NUMBER,Heading);
    const FVector Tangent=(Up.Cross(Out)+Out*.35).GetSafeNormal();
    Rider.Start=Actor->GetActorLocation();
    Rider.Elapsed=0;
    Rider.FlightSeconds=FMath::Max(.1f,ThrowDistance/FMath::Max(1.f,ThrowSpeed));
    FVector Ground;
    // A safe footprint along the whole flight matters as much as the destination.
    for (float Angle:{0.f,30.f,-30.f,60.f,-60.f,90.f,-90.f,120.f,-120.f,150.f,-150.f,180.f})
    {
        const FVector Direction=Tangent.RotateAngleAxis(Angle,Up);
        bool Clear=true;
        for (int32 I=0;I<=8;++I)
            if (!Spawner->SafeGround(Rider.Start+Direction*(ThrowDistance*I/8.f),70,Ground)) { Clear=false; break; }
        if (Clear)
        {
            Rider.Landing=Ground+Spawner->GetPlanet()->GetRadialUpVector(Ground)*Rider.GroundOffset;
            return;
        }
    }
    // A pocket surrounded by exclusions permits only a vertical set-down.
    FJTSPlanetSurfaceHit Hit;
    Rider.Landing=Spawner->GetPlanet()->ProjectPointToSurface(Rider.Start,Hit) ?
        Hit.ImpactPoint+Up*Rider.GroundOffset:Rider.Start;
}

void AJTSDustDevil::UpdateRiders(float Dt)
{
    for (int32 I=Riders.Num()-1;I>=0;--I)
    {
        FRider& Rider=Riders[I];
        AActor* Actor=Rider.Actor.Get();
        const auto* Health=Actor ? Actor->FindComponentByClass<UJTSHealthComponent>():nullptr;
        if (!Actor || !Spawner.IsValid() || !Spawner->GetPlanet() || (Health && Health->IsDead()) || Actor->GetAttachParentActor()!=this)
        {
            Release(Rider);
            Riders.RemoveAtSwap(I);
            continue;
        }
        Rider.Elapsed+=Dt;
        FHitResult BlockingHit;
        if (Rider.FlightSeconds==0)
        {
            const float Alpha=FMath::Clamp(Rider.Elapsed/FMath::Max(.01f,OrbitSeconds),0.f,1.f);
            FVector Offset=FVector(Rider.InitialLocal.X,Rider.InitialLocal.Y,0);
            const FVector Orbit=Offset.GetSafeNormal(UE_SMALL_NUMBER,FVector::ForwardVector)*CaptureRadius*.48f;
            Offset=FMath::Lerp(Offset,Orbit,FMath::Min(1.f,Alpha*4)).RotateAngleAxis(360.f*OrbitTurns*Alpha,FVector::UpVector);
            Offset.Z=FMath::Lerp(Rider.InitialLocal.Z,Rider.GroundOffset+LiftHeight,FMath::SmoothStep(0.f,.55f,Alpha));
            Actor->SetActorLocation(GetActorTransform().TransformPosition(Offset),true,&BlockingHit);
            if (Alpha>=1 || BlockingHit.bBlockingHit) BeginThrow(Rider);
        }
        else
        {
            const float T=FMath::Min(Rider.Elapsed/Rider.FlightSeconds,1.f);
            const FVector Up=Spawner->GetPlanet()->GetRadialUpVector(Rider.Start);
            // A bounded ballistic arc ends on the validated real surface, independent of planet gravity.
            const FVector Delta=Rider.Landing-Rider.Start;
            const double Height=FVector::DotProduct(Delta,Up);
            const FVector Position=Rider.Start+FVector::VectorPlaneProject(Delta,Up)*T+
                Up*(ThrowRiseSpeed*Rider.FlightSeconds*T*(1-T)+Height*T*T);
            Actor->SetActorLocation(Position,true,&BlockingHit);
            if (T>=1 || BlockingHit.bBlockingHit)
            {
                Release(Rider);
                Riders.RemoveAtSwap(I);
            }
        }
    }
}

void AJTSDustDevil::Release(FRider& Rider)
{
    AActor* Actor=Rider.Actor.Get();
    if (!Actor) return;
    if (Actor->GetAttachParentActor()==this) Actor->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    const float Immunity=FMath::Max(0.f,ImmunitySeconds-(Rider.FlightSeconds>0?Rider.Elapsed:0));
    if (auto* Player=Cast<AJTSCharacter>(Actor)) Player->SetWindCarried(false,Immunity);
    if (auto* Creature=Cast<AJTSPlanetSurfaceCreature>(Actor)) Creature->SetWindCarried(false,Immunity);
    Actor->ForceNetUpdate();
}
