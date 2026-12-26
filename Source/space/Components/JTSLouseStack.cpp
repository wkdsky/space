#include "space/Components/JTSLouseBehavior.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSInteriorZone.h"

namespace
{
constexpr int32 MaxTiers = 4;
constexpr double LeapSeconds = .44;
constexpr double BraceSeconds = 4.2;
constexpr double GripSeconds = 3.4;

bool IsBuilder(const UJTSLouseBehavior* Peer)
{
    if (!Peer) return false;
    const auto* Creature = Cast<AJTSPlanetSurfaceCreature>(Peer->GetOwner());
    return IsValid(Creature) && Creature->IsAlive() && !Creature->IsHidden();
}
}

void UJTSLouseBehavior::ReleaseStack()
{
    StackPlatform.Reset();
    Row=Slot=INDEX_NONE;
    bSettled=false;
    ClimbStart=-1.;
    Tilt=0.;
    NextPlan=0.;
}

void UJTSLouseBehavior::JoinStack(AActor& Platform)
{
    ReleaseStack();
    StackPlatform=&Platform;
    StackSince=GetWorld()->GetTimeSeconds();
    FVector Adult=bYoung ? BodyDimensions*1.65 : BodyDimensions;
    FVector Young=bYoung ? BodyDimensions : BodyDimensions*.62;
    for (const auto& Ref : Neighbours)
    {
        const auto* Peer=Ref.Get();
        if (!IsBuilder(Peer)) continue;
        if (Peer->bYoung!=bYoung) (Peer->bYoung ? Young : Adult)=Peer->BodyDimensions;
        if (Peer->StackPlatform.Get()!=&Platform) continue;
        StackFoot=Ground(Peer->StackFoot);
        Across=Peer->Across;
        Outward=Peer->Outward;
        Pitch=Peer->Pitch;
        Layers=Peer->Layers;
        StackSince=Peer->StackSince;
        return;
    }

    // A broad foundation of interleaved legs, then narrower rows leaning into the rim.
    Pitch=FMath::Max(Young.Y*1.03,Adult.Y*.68);
    const FVector Size=Platform.GetActorScale3D().GetAbs()*50.;
    Layers=FMath::Clamp(FMath::CeilToInt((2.*Size.Z-55.)/FMath::Max(1.,Young.Z)),2,MaxTiers);
    double BestScore=TNumericLimits<double>::Max();
    for (int Axis=0; Axis<2; ++Axis)
        for (int Sign : {-1,1})
        {
            const FVector Tangent=Axis==0 ? Platform.GetActorForwardVector() : Platform.GetActorRightVector();
            const FVector Normal=Sign*(Axis==0 ? Platform.GetActorRightVector() : Platform.GetActorForwardVector());
            const FVector Foot=Ground(Platform.GetActorLocation()+Normal*((Axis==0 ? Size.Y : Size.X)+Adult.X*.51));
            double Score=FVector::Distance(Foot,Ground(ListenerTarget->GetActorLocation()));
            Score+=.12*FVector::Distance(Foot,Ground(GetOwner()->GetActorLocation()));
            for (int Lane : {-1,0,1})
            {
                const FVector Start=Foot+Tangent*(Lane*.5*(Layers-1)*Pitch);
                if (!ApproachClear(Start,Start+Normal*90.,&Platform)) Score+=10000.;
            }
            if (Score<BestScore) { BestScore=Score; StackFoot=Foot; Across=Tangent; Outward=Normal; }
        }
}

void UJTSLouseBehavior::ChooseStackSlot(FVector& Goal, double& Height)
{
    UJTSLouseBehavior* Occupied[MaxTiers][MaxTiers]={};
    int32 Climbers=0;
    for (const auto& Ref : Neighbours)
    {
        auto* Peer=Ref.Get();
        if (!Peer || Peer->StackPlatform!=StackPlatform || !IsBuilder(Peer)) continue;
        if (Peer->bYoung && Peer->Row!=0 && Peer->Cling==ECling::Free) ++Climbers;
        if (Peer->Row>=0) Occupied[Peer->Row][Peer->Slot]=Peer;
    }
    auto Available=[&](int R,int S)
    {
        if (R<0 || R>=Layers || S<0 || S>=Layers-R || Occupied[R][S]) return false;
        if (!R) return true;
        const auto* Left=Occupied[R-1][S];
        const auto* Right=Occupied[R-1][S+1];
        return Left && Right && Left->bSettled && Right->bSettled;
    };
    const FVector Here=GetOwner()->GetActorLocation();
    const double Now=GetWorld()->GetTimeSeconds();
    if (!Available(Row,Slot))
    {
        if (Row>0 && ClimbStart>=0.)
        {
            // Remove load immediately. Unsupported children fall on their next behaviour step.
            Tumble(Now,Ground(Here)+Outward*54.+Across*(EntrySide*22.));
            return;
        }
        Row=Slot=INDEX_NONE;
        bSettled=false;
        if (FVector::DistSquared(Ground(Here),StackFoot)<FMath::Square(270.))
        {
            // Adults only brace. Give them the first claim, then let young fill the gaps.
            // Reserve upper slots as soon as both backs are stable.
            for (int Pass=0; Pass<=int(bYoung) && Row<0; ++Pass)
            {
                const bool bFoundation=!bYoung || Pass==1;
                if (bFoundation && bYoung && Now-StackSince<.65) continue;
                for (int R=bFoundation ? 0 : Layers-1; R>=(bFoundation ? 0 : 1) && Row<0; --R)
                {
                    double Best=TNumericLimits<double>::Max();
                    for (int S=0; S<Layers-R; ++S)
                    {
                        if (!Available(R,S)) continue;
                        const double X=(S-.5*(Layers-R-1))*Pitch;
                        const double Cost=FMath::Abs(X)*1.2+FMath::Abs((Here-StackFoot).Dot(Across)-X);
                        if (Cost<Best) { Row=R; Slot=S; Best=Cost; }
                    }
                }
            }
            // A late adult can free a juvenile when there are too few upper bodies.
            // Replace an outside support first to disturb the fewest neighbours.
            if (!bYoung && Row<0 && Climbers<Layers*(Layers-1)/2)
            {
                for (int I=0; I<Layers; ++I)
                {
                    const int S=I%2==0 ? I/2 : Layers-1-I/2;
                    auto* Support=Occupied[0][S];
                    if (!Support || !Support->bYoung) continue;
                    Support->ReleaseStack();
                    Row=0;
                    Slot=S;
                    break;
                }
            }
        }
        if (Row>=0)
        {
            SettleAfter=Now+.26;
            EntrySide=Slot*2<Layers-Row-1 ? -1 : 1;
            ClimbStart=-1.;
            NextPlan=0.;
        }
    }
    if (Row<0)
    {
        const double Wing=(QueueIndex%2 ? 1. : -1.)*(105.+(QueueIndex/2%4)*32.);
        Goal=StackFoot+Across*Wing+Outward*(60.+(QueueIndex/8%5)*33.);
        if (!Room->Contains(Goal,30.)) Goal=StackFoot+Outward*118.;
        return;
    }
    const double X=(Slot-(Layers-Row-1)*.5)*Pitch;
    const double Phase=Now*3.8+QueueIndex*2.4;
    Goal=StackFoot+Across*X+Outward*(3.*FMath::Sin(QueueIndex*4.1)-Row*4.);
    double Base=0.;
    if (Row)
    {
        const auto* L=Occupied[Row-1][Slot];
        const auto* R=Occupied[Row-1][Slot+1];
        Base=.5*(L->BackHeight+R->BackHeight);
        const FVector Start=StackFoot+Across*(X+EntrySide*Pitch*.42*Row)+Outward*55.;
        if (ClimbStart<0.)
        {
            if (FVector::DistSquared(Ground(Here),Start)>FMath::Square(9.)) { Goal=Start; return; }
            ClimbStart=Now;
            SettleAfter=Now+.46+.26*Row;
        }
        // A hooked foreleg reaches over the next back before the abdomen follows.
        const double T=FMath::Clamp((Now-ClimbStart)/(.38+.26*Row),0.,1.);
        const double Reach=FMath::SmoothStep(0.,1.,T);
        const double Step=FMath::Sin(UE_TWO_PI*T*Row);
        Goal=FMath::Lerp(Start,Goal,Reach)+Across*(EntrySide*FMath::Sin(T*UE_PI)*6.);
        Height=Base*(Reach-.026*Step);
        Tilt=(.88+.12*Step)*FMath::Sin(T*UE_PI);
    }
    else Height=0.;
    BackHeight=Base+BodyDimensions.Z*(bYoung ? .88 : .90);
    const double Actual=(Here-Home).Dot(Up);
    const bool bContact=FVector::DistSquared(Ground(Here),Goal)<16. && FMath::Abs(Actual-Base)<3.;
    if (!bSettled && !bContact) SettleAfter=FMath::Max(SettleAfter,Now+.14);
    bSettled=bContact && Now>=SettleAfter;
    if (bSettled)
    {
        Height+=.7*FMath::Sin(Phase);
        Goal+=Across*FMath::Sin(Phase*.7)*1.35;
        Tilt=.10+.035*Row+.055*FMath::Sin(Phase);
    }
}

void UJTSLouseBehavior::TryPounce(AJTSCharacter& Target,double Now)
{
    if (!bYoung || !bSettled || Now<NextBite) return;
    // A full tower launches immediately. With a smaller brood the top of a stable
    // three-tier triangle can rear up against the lip after a longer warning.
    const bool bReachFromBelow=Layers==MaxTiers && Row==Layers-2;
    if (Row!=Layers-1 && !bReachFromBelow) return;
    const double Windup=bReachFromBelow ? BraceSeconds : .38;
    if (Now<SettleAfter+Windup) return;
    const FVector Feet=Target.GetActorLocation()-Up*Target.GetSimpleCollisionHalfHeight();
    const FVector Here=GetOwner()->GetActorLocation();
    const double Reach=BodyDimensions.Z*(bReachFromBelow ? 4. : 3.);
    if ((Feet-Here).Dot(Up)>Reach || FVector::DistSquared(Ground(Feet),Ground(Here))>FMath::Square(238.)) return;
    for (const auto& Ref:Neighbours)
    {
        const auto* Peer=Ref.Get();
        if (!IsBuilder(Peer)) continue;
        if (Peer->Victim.Get()==&Target) return;
        if (bReachFromBelow && Peer->StackPlatform==StackPlatform && Peer->Row>Row) return;
    }
    // A jump must give the player time to move before the second shoulder can launch.
    for (const auto& Ref:Neighbours)
        if (auto* Peer=Ref.Get(); Peer && Peer->StackPlatform==StackPlatform && Peer->Row==Layers-2)
            Peer->NextBite=FMath::Max(Peer->NextBite,Now+2.65);
    Launch=Here;
    Landing=Ground(Here)+Outward*72.;
    Victim=&Target;
    Cling=ECling::Leaping;
    ClingStart=Now;
    Row=Slot=INDEX_NONE;
    bSettled=false;
    GetOwner()->ForceNetUpdate();
}

void UJTSLouseBehavior::Tumble(double Now,const FVector& Destination)
{
    ReleaseStack();
    Victim.Reset();
    Launch=GetOwner()->GetActorLocation();
    Landing=Ground(Room->ClampToBounds(Destination,25.f));
    Cling=ECling::Falling;
    ClingStart=Now;
    RecoveryUntil=Now+1.45;
    NextBite=Now+2.2;
    GetOwner()->ForceNetUpdate();
}

bool UJTSLouseBehavior::AdvancePounce(double Now)
{
    if (Cling==ECling::Free) return Now<RecoveryUntil;
    AActor* Body=GetOwner();
    const double Age=Now-ClingStart;
    if (Cling==ECling::Falling)
    {
        const double T=FMath::Min(Age/.52,1.);
        // Cross the edge before dropping. Always return to this deck, never world Z.
        const FVector Delta=Landing-Launch;
        const FVector P=Launch+FVector::VectorPlaneProject(Delta,Up)*FMath::SmoothStep(0.,.76,T)
            +Up*(Delta.Dot(Up)*T*T+34.*FMath::Sin(T*UE_PI));
        const FQuat Q=FRotationMatrix::MakeFromXZ(Outward+Up*(.6*FMath::Sin(T*UE_TWO_PI)),Up).ToQuat();
        Body->SetActorLocationAndRotation(P,Q,false);
        if (T>=1.) Cling=ECling::Free;
        return true;
    }
    AJTSCharacter* Pawn=Victim.Get();
    FVector Escape;
    if (!Pawn || Pawn->IsBoarded() || Pawn->GetHealthComponent()->IsDead() ||
        !Room->Contains(Pawn->GetActorLocation()) || WindExit(Pawn->GetActorLocation(),Escape) ||
        Pawn->GetCharacterMovement()->IsFalling() || Pawn->GetVelocity().SizeSquared()>FMath::Square(435.) ||
        APawn::GetMovementBaseActor(Pawn)!=StackPlatform.Get() || Age>GripSeconds)
    {
        Tumble(Now,Landing);
        return true;
    }
    const double T=FMath::Min(Age/LeapSeconds,1.);
    const FVector Side=Pawn->GetActorRightVector()*EntrySide;
    const FVector Grip=Pawn->GetActorLocation()+Side*(Pawn->GetSimpleCollisionRadius()+5.)
        +Up*(-49.+31.*FMath::SmoothStep(LeapSeconds,1.3,Age)+2.*FMath::Sin(Age*10.));
    // Climb vertically first. The abdomen clears the cabinet before it crosses the edge.
    const FVector Delta=Grip-Launch;
    const FVector Pose=Launch+FVector::VectorPlaneProject(Delta,Up)*FMath::SmoothStep(.31,1.,T)
        +Up*(Delta.Dot(Up)*T*(2.-T)+40.*FMath::Sin(T*UE_PI));
    const FQuat Facing=FRotationMatrix::MakeFromXZ(Up-Side*.25,Side).ToQuat();
    Body->SetActorLocationAndRotation(Pose,Facing,false);
    if (T>=1.)
    {
        Cling=ECling::Gripping;
        if (Now>=NextBite)
        {
            Pawn->GetHealthComponent()->ApplyDamage(CastChecked<AJTSPlanetSurfaceCreature>(Body)->GetAttackDamage(),nullptr,Body);
            NextBite=Now+1.65;
        }
    }
    return true;
}
