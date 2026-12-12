#include "space/Components/JTSLouseBehavior.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/World/Facility/JTSInteriorZone.h"

void UJTSLouseBehavior::Configure(AActor& Anchor, bool bReplacement, int32 SpawnIndex)
{
    auto* Creature = CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    Home = Creature->GetActorLocation();
    Up = Creature->GetActorUpVector();
    Room = AJTSInteriorZone::FindAt(GetWorld(), Home);
    bYoung = Creature->ActorHasTag(TEXT("BioLouseYoung"));
    const auto* Tactics = Creature->FindComponentByClass<UJTSCreatureTacticsComponent>();
    if (Tactics && Tactics->BodyMesh)
        BodyDimensions = Tactics->BodyMesh->GetBounds().BoxExtent * 2. * Tactics->BodySize.GetAbs();
    QueueIndex = SpawnIndex;
    bShuttle = Anchor.ActorHasTag(TEXT("LouseShuttle"));
    TArray<AActor*> Points;
    Anchor.GetAttachedActors(Points);
    Points.RemoveAll([](const AActor* A){ return !A || !A->ActorHasTag(TEXT("PatrolPoint")); });
    Points.Sort([](const AActor& A, const AActor& B) {
        return FCString::Atoi(*A.Tags.Last().ToString()) < FCString::Atoi(*B.Tags.Last().ToString());
    });
    for (AActor* Point : Points) Route.Add(Ground(Point->GetActorLocation()));
    AActor* NearestNest = nullptr;
    double Best = TNumericLimits<double>::Max();
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (It->ActorHasTag(TEXT("LousePlatform")) || It->ActorHasTag(TEXT("LouseBarrier"))) Barriers.Add(*It);
        if (auto* Fog = Cast<AJTSFacilityHazard>(*It); Fog && Fog->Kind == EJTSFacilityHazardKind::SporeFog && !Fog->CompletedFlag.IsNone())
            Wind.Add(Fog);
        if (!bReplacement || bYoung || !It->ActorHasTag(TEXT("LouseNest"))) continue;
        for (const FVector& Point : Route)
        {
            const double D = FVector::DistSquared(Point, It->GetActorLocation());
            if (D < Best) { Best=D; NearestNest=*It; }
        }
    }
    if (NearestNest) Creature->SetActorLocation(Ground(NearestNest->GetActorLocation()));
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
    {
        auto* Peer = It->FindComponentByClass<UJTSLouseBehavior>();
        if (!Peer || Peer == this || Peer->Room != Room) continue;
        Neighbours.Add(Peer);
        Peer->Neighbours.RemoveAll([](const auto& Ref){ return !Ref.IsValid(); });
        Peer->Neighbours.Add(this);
    }
    if (auto* P = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        P->OnAudibleAction.AddUObject(this, &ThisClass::Hear);
    if (!bYoung)
        Creature->FindComponentByClass<UJTSHealthComponent>()->OnDamaged.AddDynamic(this, &ThisClass::OnInjured);
}

FVector UJTSLouseBehavior::Ground(const FVector& Point) const
{
    return Point - Up * FVector::DotProduct(Point - Home, Up);
}

void UJTSLouseBehavior::Hear(const FVector& Position, AActor* Source, float Radius)
{
    // Young can investigate their own local sounds; an adult's call has a separate, local radius.
    const float HearingRange=bYoung ? FMath::Min(Radius,450.f) : Radius;
    if (!Source || !Room.IsValid() || !Room->Contains(Position) ||
        FVector::DistSquared(Ground(Position), Ground(GetOwner()->GetActorLocation())) > FMath::Square(HearingRange)) return;
    auto* Creature = CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    if (!Creature->IsAlive()) return;
    LastNoise=Ground(Position);
    ListenerTarget=Cast<AJTSCharacter>(Source);
    const double TravelSeconds = FVector::Distance(LastNoise, Ground(Creature->GetActorLocation())) / 175.;
    const double Until = GetWorld()->GetTimeSeconds() + (Radius <= 100 ? 1.5 : TravelSeconds + 10.);
    InvestigateUntil = FMath::Max(InvestigateUntil, Until);
    if (!bYoung && Radius>=850.f && ListenerTarget.IsValid()) AlertNearbyYoung(*ListenerTarget.Get());
}

void UJTSLouseBehavior::AlertNearbyYoung(AJTSCharacter& Target)
{
    const double Now=GetWorld()->GetTimeSeconds();
    for (const auto& Ref : Neighbours)
    {
        auto* Peer=Ref.Get();
        if (!Peer || !Peer->bYoung || !CastChecked<AJTSPlanetSurfaceCreature>(Peer->GetOwner())->IsAlive()) continue;
        const FVector From=Peer->GetOwner()->GetActorLocation();
        if (FVector::DistSquared(From,GetOwner()->GetActorLocation())>FMath::Square(650.)) continue;
        Peer->ListenerTarget=&Target;
        Peer->LastNoise=Peer->Ground(Target.GetActorLocation());
        Peer->InvestigateUntil=Now+10.+FVector::Distance(From,Target.GetActorLocation())/175.;
    }
}

void UJTSLouseBehavior::OnInjured(float, float, float, AActor* Causer)
{
    if (!Causer || !CastChecked<AJTSPlanetSurfaceCreature>(GetOwner())->IsAlive()) return;
    auto* Attacker=Cast<AJTSCharacter>(Causer);
    if (!Attacker) Attacker=Cast<AJTSCharacter>(Causer->GetInstigator());
    if (!Attacker) Attacker=Cast<AJTSCharacter>(Causer->GetOwner());
    if (!Attacker || !Room.IsValid() || !Room->Contains(Attacker->GetActorLocation())) return;
    ListenerTarget=Attacker;
    LastNoise=Ground(Attacker->GetActorLocation());
    InvestigateUntil=GetWorld()->GetTimeSeconds()+15.+FVector::Distance(LastNoise,GetOwner()->GetActorLocation())/175.;
    AlertNearbyYoung(*Attacker);
}

bool UJTSLouseBehavior::WindExit(const FVector& Position, FVector& Exit) const
{
    if (!bYoung) return false;
    for (const auto& Ref : Wind)
    {
        const auto* Fog=Ref.Get();
        if (!Fog || !Fog->bFogCleared) continue;
        const auto T=Fog->Bounds->GetComponentTransform();
        FVector P=T.InverseTransformPosition(Position);
        const auto E=Fog->Bounds->GetUnscaledBoxExtent();
        if (FMath::Abs(P.X)>E.X || FMath::Abs(P.Y)>E.Y) continue;
        P.Y=FMath::Sign(P.Y+.001)*(E.Y+40);
        Exit=Ground(T.TransformPosition(P));
        return true;
    }
    return false;
}

namespace
{
struct FDeckObstacle
{
    FTransform Frame;
    FVector2D Half;
    bool Cuts(const FVector& A,const FVector& B) const
    {
        const FVector P=Frame.InverseTransformPositionNoScale(A);
        const FVector Q=Frame.InverseTransformPositionNoScale(B);
        double Near=0, Far=1;
        for (int Axis=0; Axis<2; ++Axis)
        {
            const double D=Q[Axis]-P[Axis], H=Half[Axis];
            if (FMath::Abs(D)<.001) { if (FMath::Abs(P[Axis])>=H) return false; continue; }
            const double T0=(-H-P[Axis])/D, T1=(H-P[Axis])/D;
            Near=FMath::Max(Near,FMath::Min(T0,T1));
            Far=FMath::Min(Far,FMath::Max(T0,T1));
            if (Near>=Far) return false;
        }
        return true;
    }
};
}

// Resolve visibility around oriented bench footprints. Elevated racks leave a crawl space.
FVector UJTSLouseBehavior::NextStep(const FVector& Goal, double Now)
{
    const FVector Here=Ground(GetOwner()->GetActorLocation());
    if (FVector::DistSquared(Here,Goal)<1.) return Goal;
    if (Now<NextPlan && FVector::DistSquared(Goal,LastGoal)<36 && FVector::DistSquared(Here,Detour)>36) return Detour;
    LastGoal=Goal; NextPlan=Now+.9;
    TArray<FDeckObstacle> Boxes;
    for (auto Ref : Barriers)
        if (const AActor* A=Ref.Get())
        {
            const auto S=A->GetActorScale3D().GetAbs()*50.;
            Boxes.Add({A->GetActorTransform(),FVector2D(S.X+12,S.Y+12)});
        }
    if (bYoung)
        for (auto Ref : Wind)
            if (const auto* F=Ref.Get(); F && F->bFogCleared)
            {
                const auto E=F->Bounds->GetScaledBoxExtent();
                Boxes.Add({F->Bounds->GetComponentTransform(),FVector2D(E.X,E.Y)});
            }
    auto Free=[&](const FVector& A,const FVector& B)
    {
        for (const auto& Box:Boxes) if (Box.Cuts(A,B)) return false;
        return true;
    };
    if (Free(Here,Goal)) return Detour=Goal;
    TArray<FVector> Nodes={Here,Goal};
    for (const auto& Box:Boxes)
        for (int X:{-1,1}) for (int Y:{-1,1})
        {
            const FVector Corner=Ground(Box.Frame.TransformPositionNoScale(FVector(X*(Box.Half.X+4),Y*(Box.Half.Y+4),0)));
            if (Room.IsValid() && Room->Contains(Corner,22)) Nodes.Add(Corner);
        }
    TArray<double> Cost;
    TArray<int32> First;
    TBitArray<> Closed(false,Nodes.Num());
    Cost.Init(TNumericLimits<double>::Max(),Nodes.Num()); Cost[0]=0;
    First.Init(INDEX_NONE,Nodes.Num());
    for (;;)
    {
        int32 I=INDEX_NONE;
        double Score=TNumericLimits<double>::Max();
        for (int32 J=0;J<Nodes.Num();++J)
        {
            if (Closed[J]) continue;
            const double Candidate=Cost[J]+FVector::Distance(Nodes[J],Goal);
            if (Candidate<Score) { I=J; Score=Candidate; }
        }
        if (I==INDEX_NONE) return Detour=Here;
        if (I==1) return Detour=Nodes[First[I]];
        Closed[I]=true;
        for (int32 J=1;J<Nodes.Num();++J)
        {
            if (Closed[J]) continue;
            const double NewCost=Cost[I]+FVector::Distance(Nodes[I],Nodes[J]);
            if (NewCost>=Cost[J] || !Free(Nodes[I],Nodes[J])) continue;
            Cost[J]=NewCost; First[J]=I==0 ? J : First[I];
        }
    }
}

namespace
{
constexpr int32 StackLayers=7;
}

void UJTSLouseBehavior::JoinStack(AActor& Platform)
{
    StackPlatform=&Platform;
    Row=Slot=INDEX_NONE;
    bSettled=false;
    NextPlan=0.;
    FVector Adult=bYoung ? BodyDimensions*2. : BodyDimensions;
    FVector Young=bYoung ? BodyDimensions : BodyDimensions*.5;
    for (const auto& Ref : Neighbours)
    {
        const auto* Peer=Ref.Get();
        if (!Peer) continue;
        if (Peer->bYoung!=bYoung)
            (Peer->bYoung ? Young : Adult)=Peer->BodyDimensions;
        if (Peer->StackPlatform.Get()!=&Platform) continue;
        // All participants use the first builder's face, even if the player crosses the tabletop.
        StackFoot=Ground(Peer->StackFoot);
        Across=Peer->Across;
        Outward=Peer->Outward;
        Pitch=Peer->Pitch;
        AdultHeight=Peer->AdultHeight;
        YoungHeight=Peer->YoungHeight;
        return;
    }

    Pitch=FMath::Min(Adult.Y*.94,Young.X*1.35);
    AdultHeight=Adult.Z*.94;
    YoungHeight=Young.Z*.94;
    const FVector Size=Platform.GetActorScale3D().GetAbs()*50.;
    double BestScore=TNumericLimits<double>::Max();
    for (int Axis=0; Axis<2; ++Axis)
        for (int Sign : {-1,1})
        {
            const FVector Tangent=Axis==0 ? Platform.GetActorForwardVector() : Platform.GetActorRightVector();
            const FVector Normal=Sign*(Axis==0 ? Platform.GetActorRightVector() : Platform.GetActorForwardVector());
            const FVector Foot=Ground(Platform.GetActorLocation()+Normal*((Axis==0 ? Size.Y : Size.X)+Adult.X*.55));
            double Score=FVector::Distance(Foot,Ground(ListenerTarget->GetActorLocation()));
            for (int Lane : {-1,0,1})
            {
                const FVector Start=Foot+Tangent*(Lane*3.*Pitch);
                const FVector End=Start+Normal*90.;
                if (!Room->Contains(End,15)) Score+=10000.;
                for (const auto& Ref : Barriers)
                    if (const AActor* Obstacle=Ref.Get(); Obstacle && Obstacle!=&Platform)
                    {
                        const FVector Extent=Obstacle->GetActorScale3D().GetAbs()*50.;
                        if (FDeckObstacle{Obstacle->GetActorTransform(),{Extent.X+12.,Extent.Y+12.}}.Cuts(Start,End))
                            Score+=10000.;
                    }
            }
            if (Score<BestScore) { BestScore=Score; StackFoot=Foot; Across=Tangent; Outward=Normal; }
        }
}

void UJTSLouseBehavior::ChooseStackSlot(FVector& Goal, double& Height)
{
    bool Occupied[StackLayers][StackLayers]={}, Supported[StackLayers][StackLayers]={};
    for (const auto& Ref : Neighbours)
    {
        const auto* Peer=Ref.Get();
        if (!Peer || Peer->StackPlatform!=StackPlatform || Peer->Row<0) continue;
        if (!CastChecked<AJTSPlanetSurfaceCreature>(Peer->GetOwner())->IsAlive()) continue;
        Occupied[Peer->Row][Peer->Slot]=true;
        Supported[Peer->Row][Peer->Slot]=Peer->bSettled;
    }
    auto Available=[&](int32 R,int32 S)
    {
        return R>=0 && R<StackLayers && S>=0 && S<StackLayers-R && !Occupied[R][S] &&
            (R==0 || (Supported[R-1][S] && Supported[R-1][S+1]));
    };
    const FVector Here=GetOwner()->GetActorLocation();
    const double Now=GetWorld()->GetTimeSeconds();
    if (!Available(Row,Slot))
    {
        Row=Slot=INDEX_NONE;
        bSettled=false;
        // Nearby builders get first claim. Distant patrols cannot reserve the foundation and block arrivals.
        if (FVector::DistSquared(Ground(Here),StackFoot)<FMath::Square(330.))
        {
            for (int32 R=bYoung ? 1 : 0; R<(bYoung ? StackLayers : 1) && Row<0; ++R)
            {
                const int32 Width=StackLayers-R;
                int32 Best=MAX_int32;
                for (int32 S=0; S<Width; ++S)
                {
                    const int32 FromCenter=FMath::Abs(2*S-(Width-1));
                    if (FromCenter<Best && Available(R,S)) { Row=R; Slot=S; Best=FromCenter; }
                }
            }
        }
        if (Row>=0)
        {
            SettleAfter=Now+.18;
            ClimbStep=0;
            EntrySide=FVector::DotProduct(Here-StackFoot,Across)<(Slot-(StackLayers-Row-1)*.5)*Pitch ? -1 : 1;
            NextPlan=0.;
        }
    }
    if (Row<0)
    {
        // Two waiting wings leave the central approach open for replacement adults.
        const double Wing=(QueueIndex%2 ? 1. : -1.)*(90.+(QueueIndex/2%4)*26.);
        Goal=StackFoot+Across*Wing+Outward*(65.+(QueueIndex/8)*28.);
        return;
    }

    const double X=(Slot-(StackLayers-Row-1)*.5)*Pitch;
    const double BaseZ=FVector::DotProduct(Here-Home,Up);
    if (ClimbStep<Row)
    {
        // Follow the exposed front of the two-parent support chain, gaining one back height at a time.
        const double StepZ=ClimbStep==0 ? 0. : AdultHeight+(ClimbStep-1)*YoungHeight;
        const double StartX=X+EntrySide*(Row-ClimbStep)*Pitch*.5;
        Goal=StackFoot+Across*StartX+Outward*(ClimbStep==0 ? 32. : 8.);
        const double Distance=FVector::Distance(Ground(Here),Goal);
        Height=Distance<42. ? StepZ : FMath::Min(BaseZ,StepZ);
        if (Distance<7. && FMath::Abs(BaseZ-StepZ)<1.5) { ++ClimbStep; NextPlan=0.; }
        return;
    }
    Goal=StackFoot+Across*X;
    const double TierZ=Row==0 ? 0. : AdultHeight+(Row-1)*YoungHeight;
    const double Distance=FVector::Distance(Ground(Here),Goal);
    Height=Distance<42. ? TierZ : FMath::Min(BaseZ,TierZ);
    bSettled=Distance<2. && FMath::Abs(BaseZ-TierZ)<1.5 && Now>=SettleAfter;
}

FVector UJTSLouseBehavior::Separate(const FVector& Here, const FVector& Move, float Dt) const
{
    FVector Steering = FVector::ZeroVector;
    for (const auto& Ref : Neighbours)
    {
        const auto* Peer = Ref.Get();
        if (!Peer || !CastChecked<AJTSPlanetSurfaceCreature>(Peer->GetOwner())->IsAlive()) continue;
        // The assigned approach and the supported stack have their own 3D spacing.
        if (Row >= 0 && StackPlatform == Peer->StackPlatform && Peer->Row >= 0) continue;
        const FVector Delta = Here - Peer->GetOwner()->GetActorLocation();
        if (FMath::Abs(FVector::DotProduct(Delta,Up)) > 28.) continue;
        const FVector Flat = FVector::VectorPlaneProject(Delta, Up);
        const double Distance = Flat.Size();
        const double Gap = (BodyDimensions.X+Peer->BodyDimensions.X)*.48;
        if (Distance >= Gap) continue;
        const FVector Away = Distance > .01 ? Flat / Distance :
            GetOwner()->GetActorRightVector() * (GetOwner()->GetUniqueID() < Peer->GetOwner()->GetUniqueID() ? 1. : -1.);
        Steering += Away * (Gap - Distance);
    }
    const FVector Adjusted = Move + Steering.GetClampedToMaxSize(140.*Dt);
    return Adjusted.GetClampedToMaxSize(175.*Dt);
}

void UJTSLouseBehavior::Advance(float Dt)
{
    auto* Creature=CastChecked<AJTSPlanetSurfaceCreature>(GetOwner());
    if (!Room.IsValid()) return;
    const double Now=GetWorld()->GetTimeSeconds();
    const FVector Here=Creature->GetActorLocation();
    // A silent player physically obstructing the patrol can still be bitten.
    if (!bYoung && !StackPlatform.IsValid() && Now>=InvestigateUntil)
        for (FConstPlayerControllerIterator It=GetWorld()->GetPlayerControllerIterator(); It; ++It)
        {
            const auto* PC=It->Get();
            auto* Pawn=PC ? Cast<AJTSCharacter>(PC->GetPawn()) : nullptr;
            if (!Pawn || Pawn->IsBoarded() || Pawn->GetHealthComponent()->IsDead()) continue;
            const FVector Feet=Pawn->GetActorLocation()-Up*Pawn->GetSimpleCollisionHalfHeight();
            if (FVector::DistSquared(Here,Feet)<FMath::Square(65.f)) { Hear(Feet,Pawn,100.f); break; }
            const auto* Bench=APawn::GetMovementBaseActor(Pawn);
            if (Bench && Bench->ActorHasTag(TEXT("LousePlatform")) && Room->Contains(Feet)
                && FVector::DistSquared(Here,Feet)<FMath::Square(450.))
            {
                // A patrol may join the foundation on sight. Quiet detection never calls the brood.
                ListenerTarget=Pawn;
                LastNoise=Ground(Feet);
                InvestigateUntil=Now+4.;
                break;
            }
        }
    FVector Goal=Home, Escape;
    bool bEscaping=WindExit(Here,Escape);
    const bool bHoldingTarget=StackPlatform.IsValid() && ListenerTarget.IsValid()
        && APawn::GetMovementBaseActor(ListenerTarget.Get())==StackPlatform.Get();
    const bool bAlert=(Now<InvestigateUntil || bHoldingTarget) && !bEscaping;
    AJTSCharacter* Target=bAlert ? ListenerTarget.Get() : nullptr;
    if (Target && (!Target->GetHealthComponent() || Target->GetHealthComponent()->IsDead() || !Room->Contains(Target->GetActorLocation()))) Target=nullptr;
    FVector RejectedGoal;
    const bool bTargetInWind=Target && WindExit(Target->GetActorLocation(),RejectedGoal);
    if (bTargetInWind) Target=nullptr;
    AActor* BaseActor=Target ? APawn::GetMovementBaseActor(Target) : nullptr;
    AActor* Platform=BaseActor && BaseActor->ActorHasTag(TEXT("LousePlatform")) ? BaseActor : nullptr;
    if (!Platform) { StackPlatform.Reset(); Row=Slot=-1; bSettled=false; }
    double Height=0;
    bool bCanBite=bAlert && !Platform;
    if (bEscaping) Goal=Escape;
    else if (Platform)
    {
        if (StackPlatform.Get()!=Platform) JoinStack(*Platform);
        ChooseStackSlot(Goal,Height);
        bCanBite=bSettled && Row==StackLayers-1;
    }
    else if (bAlert)
    {
        Goal=bTargetInWind ? RejectedGoal : LastNoise;
        if (!bTargetInWind)
        {
            // Leave a ring of contact positions around the source of the vibration.
            const int32 PerRing=bYoung ? 7 : 5;
            const double Radius=(bYoung ? 70. : 79.)+(QueueIndex/PerRing)*(bYoung ? 46. : 80.);
            const double Angle=UE_TWO_PI*(QueueIndex%PerRing+.5*int32(bYoung))/PerRing;
            const FVector Offset=Room->GetActorForwardVector()*FMath::Cos(Angle)
                + Room->GetActorRightVector()*FMath::Sin(Angle);
            if (Room->Contains(Goal+Offset*Radius,22)) Goal=Ground(Goal+Offset*Radius);
        }
    }
    else if (!Route.IsEmpty())
    {
        Goal=Route[Waypoint];
        if (FVector::DistSquared(Ground(Here),Goal)<100)
        {
            if (bShuttle && (Waypoint+Direction<0 || Waypoint+Direction>=Route.Num())) Direction*=-1;
            Waypoint=(Waypoint+Direction+Route.Num())%Route.Num();
            PauseUntil=Now+FMath::FRandRange(3.,5.);
        }
        if (Now<PauseUntil) Goal=Ground(Here);
    }
    const FVector WalkTo=bEscaping ? Goal : NextStep(Goal,Now);
    FVector Move=(WalkTo-Ground(Here)).GetClampedToMaxSize((bAlert || bEscaping ? 175. : bShuttle ? 100. : 95.)*Dt);
    if (bAlert && !(Platform && Row>=0 && FVector::DistSquared(Ground(Here),Goal)<FMath::Square(115.)))
    {
        const FVector Adjusted = Separate(Here,Move,Dt);
        if (Room->Contains(Here+Adjusted,20) && !WindExit(Here+Adjusted,Escape))
        {
            // Keep avoidance on the same walkable side of a bench as the planned step.
            bool bClear = true;
            for (const auto& Ref : Barriers)
                if (const auto* A=Ref.Get())
                {
                    const auto S=A->GetActorScale3D().GetAbs()*50.;
                    if (FDeckObstacle{A->GetActorTransform(),{S.X+12,S.Y+12}}.Cuts(Here,Here+Adjusted)) { bClear=false; break; }
                }
            if (bClear) Move=Adjusted;
        }
    }
    const double Z=FMath::FInterpConstantTo(FVector::DotProduct(Here-Home,Up),Height,double(Dt),Row>0 ? 65. : 240.);
    const FVector NewLocation=Ground(Here)+Move+Up*Z;
    const FVector Heading=Platform && Row>=0 && FVector::DistSquared(Ground(Here),Goal)<FMath::Square(60.) ?
        (bYoung ? Across : -Outward) : Move;
    const FQuat Facing=!Heading.IsNearlyZero() ? FRotationMatrix::MakeFromXZ(Heading,Up).ToQuat() : Creature->GetActorQuat();
    Creature->SetActorLocationAndRotation(NewLocation,Facing,false);
    if (Target && bCanBite && Now>=NextBite)
    {
        const FVector Feet=Target->GetActorLocation()-Up*Target->GetSimpleCollisionHalfHeight();
        if (FVector::DistSquared(Ground(Feet),Ground(NewLocation))<FMath::Square(Platform?130.:80.)
            && FVector::DotProduct(Feet-NewLocation,Up)<(Platform?94.:50.))
        {
            Target->GetHealthComponent()->ApplyDamage(bYoung?2.f:4.f,nullptr,Creature);
            NextBite=Now+2.;
        }
    }
}

