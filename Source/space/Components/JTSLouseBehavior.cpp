#include "space/Components/JTSLouseBehavior.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "space/World/Facility/JTSAutomaticAccessDoor.h"
#include "EngineUtils.h"
#include "TimerManager.h"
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
    if (BodyDimensions.GetMin()<=0.) return;
    Home+=Up*(BodyDimensions.Z*.5);
    Creature->SetActorLocation(Home);
    RestSite=Home;
    QueueIndex = SpawnIndex;
    bShuttle = Anchor.ActorHasTag(TEXT("LouseShuttle"));
    TArray<AActor*> Points;
    Anchor.GetAttachedActors(Points);
    Points.RemoveAll([](const AActor* A){ return !A || !A->ActorHasTag(TEXT("PatrolPoint")); });
    Points.Sort([](const AActor& A, const AActor& B) {
        return FCString::Atoi(*A.Tags.Last().ToString()) < FCString::Atoi(*B.Tags.Last().ToString());
    });
    for (AActor* Point : Points) Route.Add(Ground(Point->GetActorLocation()));
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
    {
        auto* Peer = It->FindComponentByClass<UJTSLouseBehavior>();
        if (!Peer || Peer == this || Peer->Room != Room) continue;
        Neighbours.Add(Peer);
        Peer->Neighbours.RemoveAll([](const auto& Ref){ return !Ref.IsValid(); });
        Peer->Neighbours.Add(this);
    }
    // One scan when the room comes online. Later brood members reuse the same weak
    // references and sample the current transforms, gate state and ventilation.
    if (!Neighbours.IsEmpty())
    {
        Barriers=Neighbours[0]->Barriers;
        Wind=Neighbours[0]->Wind;
    }
    if (Neighbours.IsEmpty() || (bReplacement && !bYoung))
    {
        AActor* NearestNest = nullptr;
        double Best = TNumericLimits<double>::Max();
        for (TActorIterator<AActor> It(GetWorld()); It; ++It)
        {
            if (Neighbours.IsEmpty())
            {
                if (It->ActorHasTag(TEXT("LousePlatform")) || It->ActorHasTag(TEXT("LouseBarrier"))) Barriers.Add(*It);
                if (auto* Fog = Cast<AJTSFacilityHazard>(*It); Fog && Fog->Kind == EJTSFacilityHazardKind::SporeFog && !Fog->CompletedFlag.IsNone()
                    && Room.IsValid() && Room->Contains(Fog->GetActorLocation()))
                    Wind.Add(Fog);
            }
            if (!bReplacement || bYoung || !It->ActorHasTag(TEXT("LouseNest"))) continue;
            for (const FVector& Point : Route)
            {
                const double D = FVector::DistSquared(Point, It->GetActorLocation());
                if (D < Best) { Best=D; NearestNest=*It; }
            }
        }
        if (NearestNest) Creature->SetActorLocation(Ground(NearestNest->GetActorLocation()));
    }
    if (auto* P = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        P->OnAudibleAction.AddUObject(this, &ThisClass::Hear);
    Creature->FindComponentByClass<UJTSHealthComponent>()->OnDamaged.AddDynamic(this, &ThisClass::OnInjured);
}

FVector UJTSLouseBehavior::Ground(const FVector& Point) const
{
    return Point - Up * FVector::DotProduct(Point - Home, Up);
}

bool UJTSLouseBehavior::IsOverStack(const AJTSCharacter& Target) const
{
    const auto* Platform=StackPlatform.Get();
    if (!Platform) return false;
    if (APawn::GetMovementBaseActor(&Target)==Platform) return true;
    // A hop sheds the rider. Keep the supports only while the feet still clear this ledge.
    if (!Target.GetCharacterMovement()->IsFalling()) return false;
    const FVector Feet=Target.GetActorLocation()-Up*Target.GetSimpleCollisionHalfHeight();
    const FVector Local=Platform->GetActorTransform().InverseTransformPositionNoScale(Feet);
    const FVector Half=Platform->GetActorScale3D().GetAbs()*50.;
    return FMath::Abs(Local.X)<=Half.X+12. && FMath::Abs(Local.Y)<=Half.Y+12. &&
        Local.Z>=Half.Z-9. && Local.Z<=Half.Z+170.;
}

bool UJTSLouseBehavior::CanReachAnkle(const AJTSCharacter& Target,double Now) const
{
    // One set of jaws at a time per victim. Never shield the other player or suppress fog damage.
    for (const auto& Ref:Neighbours)
        if (const auto* Peer=Ref.Get(); Peer && Peer->LastBitten.Get()==&Target &&
            Now-Peer->LastBiteAt<.44) return false;
    return true;
}

void UJTSLouseBehavior::Hear(const FVector& Position, AActor* Source, float Radius)
{
    // Young can investigate their own local sounds; an adult's call has a separate, local radius.
    if (Cling!=ECling::Free || (StackPlatform.IsValid() && ListenerTarget.IsValid() &&
        IsOverStack(*ListenerTarget.Get()) && Source!=ListenerTarget.Get())) return;
    const float HearingRange=bYoung && Radius<3500.f ? FMath::Min(Radius,450.f) : Radius;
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
        if (Peer->Cling!=ECling::Free || (Peer->StackPlatform.IsValid() && Peer->ListenerTarget.IsValid() &&
            APawn::GetMovementBaseActor(Peer->ListenerTarget.Get())==Peer->StackPlatform.Get())) continue;
        Peer->ListenerTarget=&Target;
        Peer->LastNoise=Peer->Ground(Target.GetActorLocation());
        Peer->InvestigateUntil=Now+10.+FVector::Distance(From,Target.GetActorLocation())/175.;
    }
}

void UJTSLouseBehavior::FinishFalling()
{
    if (!Room.IsValid() || Cling!=ECling::Falling) return;
    AdvancePounce(GetWorld()->GetTimeSeconds());
    if (Cling==ECling::Falling)
        GetWorld()->GetTimerManager().SetTimerForNextTick(this, &ThisClass::FinishFalling);
}

void UJTSLouseBehavior::OnInjured(float Health, float, float, AActor* Causer)
{
    if (Health<=0.f)
    {
        // The creature stops its behaviour timer on death. Complete a short fall
        // independently so a severed support or a dead rider never hangs in space.
        if (Room.IsValid() && (Cling!=ECling::Free || (Row>0 && ClimbStart>=0.)))
        {
            if (Cling!=ECling::Falling)
                Tumble(GetWorld()->GetTimeSeconds(), Cling==ECling::Free
                    ? Ground(GetOwner()->GetActorLocation())+Outward*52. : Landing);
            FinishFalling();
        }
        return;
    }
    if (bYoung || !Causer) return;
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

    static bool Read(const AActor& Actor, FDeckObstacle& Box)
    {
        Box.Frame=Actor.GetActorTransform();
        const FVector Scale=Actor.GetActorScale3D().GetAbs();
        FVector Extent=Scale*50.;
        if (const auto* Door=Cast<AJTSAutomaticAccessDoor>(&Actor))
        {
            if (Door->bOpen) return false;
            FBox Leaves(ForceInit);
            for (auto* Leaf : {Door->LeftLeaf.Get(),Door->RightLeaf.Get()})
                if (Leaf && Leaf->GetStaticMesh())
                    Leaves+=Leaf->GetStaticMesh()->GetBoundingBox().TransformBy(Leaf->GetRelativeTransform());
            if (!Leaves.IsValid) return false;
            Box.Frame.SetLocation(Box.Frame.TransformPosition(Leaves.GetCenter()));
            Extent=Leaves.GetExtent()*Scale;
        }
        Box.Half=FVector2D(Extent.X+12.,Extent.Y+12.);
        return true;
    }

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
    if (Now<NextPlan && FVector::DistSquared(Goal,LastGoal)<36 &&
        (!bPathFound || (FVector::DistSquared(Here,Detour)>36 && ApproachClear(Here,Detour)))) return Detour;
    LastGoal=Goal; NextPlan=Now+.9;
    bPathFound=true;
    TArray<FDeckObstacle> Boxes;
    for (auto Ref : Barriers)
        if (const AActor* A=Ref.Get())
        {
            FDeckObstacle Box;
            if (FDeckObstacle::Read(*A,Box)) Boxes.Add(Box);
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
    // A sliding leaf can briefly enclose a pursuer. Step to the nearest free face.
    for (const auto& Box:Boxes)
        if (Box.Cuts(Here,Here))
        {
            FVector P=Box.Frame.InverseTransformPositionNoScale(Here);
            const int Axis=(Box.Half.X-FMath::Abs(P.X))<(Box.Half.Y-FMath::Abs(P.Y)) ? 0 : 1;
            P[Axis]=(P[Axis]>=0. ? 1. : -1.)*(Box.Half[Axis]+4.);
            return Detour=Ground(Box.Frame.TransformPositionNoScale(P));
        }
    for (const auto& Box : Boxes)
        if (Box.Cuts(Goal,Goal)) { bPathFound=false; return Detour=Here; }
    // Reuse a visible corner chosen for the same stimulus before expanding a new graph.
    for (const auto& Ref:Neighbours)
    {
        const auto* Other=Ref.Get();
        if (!Other || Other->bYoung!=bYoung || !Other->bPathFound || Now>=Other->NextPlan ||
            FVector::DistSquared(Other->LastGoal,Goal)>FMath::Square(120.) ||
            FVector::DistSquared(Other->GetOwner()->GetActorLocation(),Here)>FMath::Square(170.)) continue;
        const auto Candidate=Ground(Other->Detour);
        if (FVector::DistSquared(Candidate,Here)>FMath::Square(55.) &&
            FVector::DistSquared(Candidate,Goal)<FVector::DistSquared(Here,Goal) && Free(Here,Candidate))
            return Detour=Candidate;
    }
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
            if (Cost[J]>=Score) continue;
            const double Candidate=Cost[J]+FVector::Distance(Nodes[J],Goal);
            if (Candidate<Score) { I=J; Score=Candidate; }
        }
        if (I==INDEX_NONE) { bPathFound=false; return Detour=Here; }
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

bool UJTSLouseBehavior::ApproachClear(const FVector& A, const FVector& B, const AActor* Ignore) const
{
    FVector Exit;
    if (!Room->Contains(B,22.) || WindExit(A,Exit) || WindExit(B,Exit)) return false;
    for (const auto& Ref:Barriers)
        if (const auto* Actor=Ref.Get(); Actor && Actor!=Ignore)
        {
            FDeckObstacle Box;
            if (FDeckObstacle::Read(*Actor,Box) && Box.Cuts(A,B)) return false;
        }
    return true;
}

FVector UJTSLouseBehavior::RestingPlace(double Now)
{
    // A quiet brood grazes around its anchor. Sample only between short walks.
    if (Now<PauseUntil) return RestSite;
    PauseUntil=Now+FMath::FRandRange(4.5,10.);
    FVector Centre=Home;
    FVector Exit;
    if (WindExit(Home,Exit)) Centre=Exit;
    for (int Attempt=0;Attempt<7;++Attempt)
    {
        const double Angle=FMath::FRandRange(0.,UE_TWO_PI);
        const FVector Offset=Room->GetActorForwardVector()*FMath::Cos(Angle)+Room->GetActorRightVector()*FMath::Sin(Angle);
        const FVector Spot=Ground(Centre+Offset*BodyDimensions.X*FMath::FRandRange(.65,2.7));
        if (!ApproachClear(Centre,Spot)) continue;
        const bool bTaken=Neighbours.ContainsByPredicate([&](const auto& Ref)
        {
            const auto* Peer=Ref.Get();
            if (!Peer || !Peer->bYoung) return false;
            const double Radius=(BodyDimensions.X+Peer->BodyDimensions.X)*.52;
            return FVector::DistSquared(Spot,Peer->RestSite)<Radius*Radius;
        });
        if (!bTaken) return RestSite=Spot;
    }
    if (WindExit(RestSite,Exit)) RestSite=Exit;
    return RestSite;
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
    if (!Room.IsValid() || !Creature->HasAuthority() || BodyDimensions.GetMin()<=0.) return;
    const double Now=GetWorld()->GetTimeSeconds();
    if (AdvancePounce(Now)) return;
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
        && IsOverStack(*ListenerTarget.Get());
    const bool bAlert=(Now<InvestigateUntil || bHoldingTarget) && !bEscaping;
    AJTSCharacter* Target=bAlert ? ListenerTarget.Get() : nullptr;
    if (Target && (!Target->GetHealthComponent() || Target->GetHealthComponent()->IsDead() || !Room->Contains(Target->GetActorLocation()))) Target=nullptr;
    FVector RejectedGoal;
    const bool bTargetInWind=Target && WindExit(Target->GetActorLocation(),RejectedGoal);
    if (bTargetInWind) Target=nullptr;
    AActor* BaseActor=Target ? APawn::GetMovementBaseActor(Target) : nullptr;
    AActor* Platform=BaseActor && BaseActor->ActorHasTag(TEXT("LousePlatform")) ? BaseActor : nullptr;
    if (!Platform && Target && bHoldingTarget) Platform=StackPlatform.Get();
    if (StackPlatform.IsValid() && StackPlatform.Get()!=Platform)
    {
        if (Row>0 && ClimbStart>=0.)
        {
            Tumble(Now,Ground(Here)+Outward*72.+Across*(EntrySide*23.));
            return;
        }
        ReleaseStack();
    }
    double Height=0;
    bool bCanBite=bAlert && !Platform;
    if (bEscaping) Goal=Escape;
    else if (Platform)
    {
        if (StackPlatform.Get()!=Platform) JoinStack(*Platform);
        ChooseStackSlot(Goal,Height);
        if (Cling!=ECling::Free) return;
        if (BaseActor==Platform) TryPounce(*Target,Now);
        if (Cling!=ECling::Free) return;
    }
    else if (bAlert)
    {
        Goal=bTargetInWind ? RejectedGoal : LastNoise;
        if (!bTargetInWind)
        {
            // Leave a ring of contact positions around the source of the vibration.
            const int32 PerRing=bYoung ? 7 : 5;
            // Spawn indices are room-wide. Keep both approach lanes near the source.
            const int32 Lane=(QueueIndex/PerRing)%2;
            const double Radius=(bYoung ? 67. : 73.)+Lane*(bYoung ? 46. : 66.);
            const double Angle=UE_TWO_PI*(QueueIndex%PerRing+.5*(Lane+int32(bYoung)))/PerRing;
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
    else if (bYoung) Goal=RestingPlace(Now);
    const FVector WalkTo=bEscaping || (ClimbStart>=0. && Row>0) ? Goal : NextStep(Goal,Now);
    const double Speed=bAlert || bEscaping ? 175. : (bYoung ? 62.+(QueueIndex%5)*7. : 100.);
    FVector Move=(WalkTo-Ground(Here)).GetClampedToMaxSize(Speed*Dt);
    if (bAlert && !(Platform && Row>=0 && FVector::DistSquared(Ground(Here),Goal)<FMath::Square(115.)))
    {
        const FVector Adjusted = Separate(Here,Move,Dt);
        if (ApproachClear(Here,Here+Adjusted)) Move=Adjusted;
    }
    const double Z=FMath::FInterpConstantTo((Here-Home).Dot(Up),Height,double(Dt),200.);
    const FVector NewLocation=Ground(Here)+Move+Up*Z;
    const bool bBracing=Platform && Row>=0 && (ClimbStart>=0. || FVector::DistSquared(Ground(Here),Goal)<FMath::Square(45.));
    // Neighbours brace at slightly different angles, turning inwards around a common support.
    FVector Heading=Move;
    if (bBracing)
    {
        const double Turn=.31*FMath::Sin(2.4*QueueIndex+.8*Row)-.16*EntrySide;
        Heading=-Outward+Up*Tilt+Across*(Turn+.045*FMath::Sin(Now*3.+Slot));
    }
    const FQuat Facing=Heading.IsNearlyZero() ? Creature->GetActorQuat() : FQuat::Slerp(
        Creature->GetActorQuat(), FRotationMatrix::MakeFromXZ(Heading,Up).ToQuat(),FMath::Min(1.,Dt*9.));
    Creature->SetActorLocationAndRotation(NewLocation,Facing,false);
    if (Target && bCanBite && Now>=NextBite)
    {
        const FVector Feet=Target->GetActorLocation()-Up*Target->GetSimpleCollisionHalfHeight();
        if (FVector::DistSquared(Ground(Feet),Ground(NewLocation))<FMath::Square(bYoung ? 69. : 80.) &&
            (Feet-NewLocation).Dot(Up)<50. && (Feet-NewLocation).Dot(Up)>-BodyDimensions.Z &&
            ApproachClear(NewLocation,Feet) && CanReachAnkle(*Target,Now))
        {
            LastBitten=Target;
            LastBiteAt=Now;
            Target->GetHealthComponent()->ApplyDamage(Creature->GetAttackDamage(),nullptr,Creature);
            NextBite=Now+2.;
        }
    }
}
