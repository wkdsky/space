#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Components/StaticMeshComponent.h"
#include "LevelSequenceActor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "LevelSequencePlayer.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotTypes.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Systems/JTSExpeditionSubsystem.h"

void AJTSMineSettlement::Initialize(FJTSMineProgress& S)
{
    if(!S.Plants.IsEmpty())return;
    S.Plants.SetNum(4);
    S.Plants[1].Buffer=S.Plants[2].Buffer=2;
    S.Plants[3].Buffer=4;
    S.Patrol={4.2f,8.f};
    constexpr int Sizes[]={5,4,6,3,4};
    constexpr int Initial[]={-1,-1,-4,0,-4};
    for(int I=0;I<5;++I) S.Lines.AddDefaulted_GetRef().Loads.Init(Initial[I],Sizes[I]);
}

void AJTSMineSettlement::StopFoundryWaves()
{
    if (!HasAuthority() || !Expedition.IsValid()) return;
    for (auto& Guard : Mobile)
        if (auto* Body = Guard.Actor.Get()) Body->Destroy();
    Mobile.Reset();
    State().Waves.Reset();
}

void AJTSMineSettlement::PublishProduction()
{
    if(!HasAuthority() || !Expedition.IsValid())return;
    const auto& S=State();
    if(S.Plants.Num()!=4)return;
    auto& Progress = Expedition->GetMutableSnapshot().Noctis;
    const bool bSealed = S.Plants[3].Held() || S.Plants[3].Restart > 0;
    if (Progress.bNorthSealed != bSealed)
    {
        Progress.bNorthSealed = bSealed;
        Expedition->SyncProgression();
        Expedition->RequestSave();
    }
    uint8 Next=static_cast<uint8>(S.AuthorityMask<<4);
    for(int I=0;I<4;++I)
        if(S.Plants[I].Held())Next|=1<<I;
    if(Next==ProductionState)return;
    ProductionState=Next;
    RefreshProduction();
    ForceNetUpdate();
}

void AJTSMineSettlement::RefreshProduction()
{
    // Only the mine's authored attachments participate. Sequencer replicates its
    // clock, while each peer switches visibility and the four zones of one mesh.
    static const FName Flows[]={TEXT("JTS.Flow.N1"),TEXT("JTS.Flow.N2"),TEXT("JTS.Flow.N3"),TEXT("JTS.Flow.N4")};
    static const FName Rates[]={TEXT("FlowN1"),TEXT("FlowN2"),TEXT("FlowN3"),TEXT("FlowN4")};
    const float Rate=IsProductionOnline()?1.25f:1.f;
    auto Running=[this](int I){return IsProductionOnline() || !IsPlantHeld(I);};
    TArray<AActor*> Parts;
    GetAttachedActors(Parts);
    for(AActor* Part:Parts)
    {
        if(!IsValid(Part))continue;
        if(Part->ActorHasTag(TEXT("JTS.Logistics")))
        {
            if(auto* Sequence=Cast<ALevelSequenceActor>(Part))
            {
                if(auto* Player=Sequence->GetSequencePlayer())
                {
                    const bool Moving=Running(0) || Running(1) || Running(2) || Running(3);
                    Player->SetPlayRate(Moving?Rate:0.f);
                }
                // The outer belts extend beyond the sequence actor's net cull radius.
                if(HasAuthority())
                {
                    Sequence->bAlwaysRelevant=true;
                    Sequence->ForceNetUpdate();
                }
            }
        }
        if(GetNetMode()==NM_DedicatedServer)continue;
        if(Part->ActorHasTag(TEXT("JTS.Treads")))
        {
            if(auto* Mesh=Part->FindComponentByClass<UStaticMeshComponent>())
                for(int I=0;I<4;++I)Mesh->SetScalarParameterValueOnMaterials(Rates[I],Running(I)?Rate:0.f);
        }
        else if(auto* Root=Part->GetRootComponent())
        {
            for(int I=0;I<4;++I)
                if(Part->ActorHasTag(Flows[I]))
                {
                    Root->SetHiddenInGame(!Running(I),true);
                    break;
                }
        }
    }
}

void AJTSMineSettlement::Produce(FJTSMineProgress& S)
{
    const bool Joint=S.PlayerProduction();
    bool DockBlocked[5]={};
    int Delivered[5]={};
    S.Depot.X=FMath::Max(0,S.Depot.X-1);
    S.Depot.Y=FMath::Max(0,S.Depot.Y-1);
    for(int I=0;I<5;I++)
    {
        auto& L=S.Lines[I].Loads;
        const int N=L[0];
        // Legacy saves can contain finished player goods in transit before the
        // new permissions are granted. Keep them queued, never tax or credit them early.
        if(I>=3 && N>0 && !Joint){DockBlocked[I]=true;continue;}
        L.RemoveAt(0,1,EAllowShrinking::No);
        Delivered[I]=FMath::Abs(N);
        if(I<3) S.Plants[I+1].Buffer+=Delivered[I];
        else if(N>0) S.Product[I-3]+=N;
        else S.Depot[I-3]=FMath::Min(10,S.Depot[I-3]-N);
    }
    auto Can=[&](int I){return Joint || (!S.Plants[I].Held() && S.Plants[I].Restart<=0);};
    auto Space=[&](int I,int Max)
    {
        int Room=Max-S.Plants[I+1].Buffer;
        for(int Held:S.Lines[I].Loads)Room-=FMath::Abs(Held);
        return FMath::Max(0,Room);
    };
    for(int I=0;I<4;++I)
    {
        auto& F=S.Plants[I];
        const int Receipt=I==2?Delivered[2]+Delivered[3]:Delivered[I==3?4:I];
        F.Missing=F.Held() && !Joint && !Receipt?F.Missing+1:0;
    }
    int Out[5]={};
    if(Can(3) && !DockBlocked[4])Out[4]=FMath::Min(4,S.Plants[3].Buffer);
    S.Plants[3].Buffer-=Out[4];
    if(Can(2) && !DockBlocked[3] && S.Plants[2].Buffer>0)
    {
        --S.Plants[2].Buffer;
        Out[2]=Can(3)?FMath::Min(Joint?S.Split:4,Space(2,26)):0;
        Out[3]=4-Out[2];
    }
    if(Can(1) && S.Plants[1].Buffer>0 && Space(1,7)>0){--S.Plants[1].Buffer;Out[1]=1;}
    if(Can(0) && Space(0,8)>0)Out[0]=1;
    for(int I=0;I<5;I++)if(!DockBlocked[I])S.Lines[I].Loads.Add(Joint?Out[I]:-Out[I]);
}
void AJTSMineSettlement::StepFactory(float Dt)
{
    auto& S=State();
    if((S.Batch+=Dt)>=5){S.Batch-=5;Produce(S);}
    for(int I=0;I<4;++I)
    {
        auto& F=S.Plants[I];
        F.Restart-=Dt;
        if(!F.Held() || Defeated(FinalBoss))continue;
        if((F.Reinforce-=Dt)<=0){Dispatch(I,true);F.Reinforce=65;}
        F.Retake-=Dt;
        if(F.Missing>=2 && F.Retake<=0) Dispatch(I,false);
    }
    if(!Defeated(FinalBoss))
        for(int I=0;I<2;++I)
            if((S.Patrol[I]-=Dt)<=0 && !S.Waves.ContainsByPredicate([I](const auto& W){return W.Path==-I-1;}))
            {
                for(int J=0;J<2;++J)
                {
                    auto& W=S.Waves.AddDefaulted_GetRef();
                    W.Path=-I-1; W.Model=I+J; W.HP=W.Model==2 ? 84 : 38; W.Speed=440; W.Distance=J*240;
                    Mobile.AddDefaulted();
                }
            }
}
void AJTSMineSettlement::Dispatch(int I,bool Sealed)
{
    auto& S=State();
    int Path=I;
    if(!Sealed)
    {
        S.Plants[I].Retake=5;
        Path=Responses.IndexOfByPredicate([&](const auto& R){return R.Destination==I && S.Plants.IsValidIndex(R.Source)
            && !S.Plants[R.Source].Held() && S.Plants[R.Source].Restart<=0;});
        if(Path<0)return;
        S.Plants[I].Retake=82;
    }
    Mobile.AddDefaulted();
    auto& W=S.Waves.AddDefaulted_GetRef();
    W.Path=Path;W.Target=I;W.HP=100;W.Speed=610;W.Model=2;
    if(Sealed)
    {
        W.Distance=-Responses[Path].Source*420.f;
        W.HP=58;W.Speed=420;W.Model=1;
        if(S.Depot.Y>=2){S.Depot.Y-=2;W.HP=84;W.Model=2;}
        if(S.Depot.X>=2){S.Depot.X-=2;W.HP+=18;}
    }
}
void AJTSMineSettlement::ResetPlant(int I)
{
    auto& F=State().Plants[I];F={};F.Restart=9;
    for(int K=0;K<Guards.Num();++K)
        if(Guards[K].District==I && Guards[K].Stage==5)
            State().Guards[K]=Guards[K].HP;
    for(auto& B:State().Fleet)if(B.Route==I)B.Returning=true;
    Expedition->RequestSave();
}
FVector AJTSMineSettlement::WavePoint(const FJTSMineWave& W) const
{
    return (W.Path<0?Patrols[-1-W.Path]:Responses[W.Path]).At(W.Distance);
}
void AJTSMineSettlement::StepWaves(float Dt)
{
    auto& S=State();
    const auto* Profile=RobotProfile ? RobotProfile.Get() : GetDefault<UJTSMarsRobotProfile>();
    if (Defeated(FinalBoss)) { StopFoundryWaves(); return; }
    // Match patrol pace to the slowest surviving member, including restored pairs.
    float Pace[2]={BIG_NUMBER,BIG_NUMBER};
    for (const auto& W:S.Waves)
        if (W.Path<0 && W.Path>=-2 && W.HP>0)
            Pace[-1-W.Path]=FMath::Min(Pace[-1-W.Path],Profile->Gait(static_cast<EJTSRobotTier>(W.Model)).TravelSpeed());
    for(int I=S.Waves.Num()-1;I>=0;--I)
    {
        auto& W=S.Waves[I];
        bool Done=W.Target>=0 && (!S.Plants[W.Target].Held() || S.PlayerProduction());
        if(!Done && W.HP>0 && W.Distance>=0)
        {
            if(W.Model==INDEX_NONE) W.Model=W.Path<0 ? 0 : W.Speed>500 || W.HP>=84 ? 2 : 1;
            const bool Engaged=Defend(Mobile[I],WavePoint(W),W.HP,W.Model);
            const float Speed=W.Path<0 && W.Path>=-2 ? Pace[-1-W.Path] : Profile->Gait(static_cast<EJTSRobotTier>(W.Model)).TravelSpeed();
            if(Engaged || W.HP<=0) W.Hold=0;
            else if(W.Path<0)W.Distance=FMath::Fmod(W.Distance+Dt*Speed,Patrols[-1-W.Path].Length());
            else if(W.Distance>=Responses[W.Path].Length())
            {
                if((W.Hold+=Dt)>=12 && W.HP>0){ ResetPlant(W.Target); Done=true; }
            }
            else W.Distance+=Dt*Speed;
        }
        else W.Distance+=Dt*W.Speed;
        if(W.HP>0 && !Done) continue;
        if(W.HP<=0 && W.Model>=0)S.AwardRobotParts(W.Model);
        if(W.Path<0)S.Patrol[-1-W.Path]=35;
        if(Mobile[I].Actor.IsValid()) Mobile[I].Actor->Destroy();
        Mobile.RemoveAt(I);S.Waves.RemoveAt(I);
    }
}
FVector AJTSMineSettlement::FleetPoint(const FJTSMineUnit& B) const
{
    if(B.Post>=0)return Posts[B.Post].At(B.Inside);
    return Roads[B.Route].At(B.Distance);
}
void AJTSMineSettlement::StepFleet(float Dt)
{
    auto& S=State();
    StepHangar(Dt);
    const auto* Profile=RobotProfile ? RobotProfile.Get() : GetDefault<UJTSMarsRobotProfile>();
    auto WaveLocation=[&](int32 K)
    {
        const auto* Active=Mobile[K].Actor.Get();
        return Active?Active->GetActorLocation():WavePoint(S.Waves[K]);
    };
    auto GuardLocation=[&](int32 K)
    {
        const auto* Active=Sentries[K].Actor.Get();
        return Active?Active->GetActorLocation():Guards[K].Point;
    };
    for(int I=0;I<S.Fleet.Num();++I)
    {
        auto& B=S.Fleet[I];
        if(B.Bay!=EJTSMineBay::Field) continue;
        auto& M=Models[B.Model];
        const float Speed=100*FMath::Lerp(M.Speed.X,M.Speed.Y,B.Tech.X*.5)*Profile->Gait(static_cast<EJTSRobotTier>(B.Model)).DriveScale;
        const float Power=FMath::Lerp(M.Power.X,M.Power.Y,B.Tech.Y*.5);
        const float Hull=M.MaxHull(B);
        const FVector Pos=FleetPoint(B);
        MoveFleetUnit(I,B.Model,Pos);
        if(!Units[I].IsValid()) continue;
        auto* Motion=Units[I]->GetMarsRobot();
        if(B.HP<=0){B.Repair=true;B.Returning=true;}
        if(B.Returning)
        {
            Motion->Combat->RelaxFleet(*Motion);
            if(B.Inside>0){B.Inside=FMath::Max(0.f,B.Inside-Dt*Speed);continue;}
            B.Post=-1;
            B.Distance=FMath::Max(B.Distance-Speed*Dt,0.f);
            continue;
        }
        const FVector Up=GetActorUpVector();
        const FVector Eye=Units[I]->GetActorLocation()+Up*65;
        auto Visible=[&](const FVector& Point,const AActor* Actor)
        {
            FCollisionQueryParams Query(SCENE_QUERY_STAT(MineDuel),false,Units[I].Get());
            if(Actor) Query.AddIgnoredActor(Actor);
            return !GetWorld()->LineTraceTestByChannel(Eye,Point+Up*65,ECC_Visibility,Query);
        };
        auto Fire=[&](FVector Point,int32 Wave,int32 Guard)
        {
            const FVector Aim=Point+GetActorUpVector()*65;
            const FVector From=Units[I]->GetActorLocation();
            const FVector Direction=(Aim-From).GetSafeNormal();
            const FVector Face=FVector::VectorPlaneProject(Direction,Up).GetSafeNormal();
            FVector Stance=From;
            // Jink within the walk surface, never displace the saved route coordinate.
            if((Wave>=0 || Guard>=0) && FVector::Dist(Pos,Point)>450 && B.Model!=2 && FVector::Dist(From,Pos)<140)
            {
                const double Offset=FMath::Sin(GetWorld()->GetTimeSeconds()*3.1+I*2.4)*85;
                const FVector Side=Pos+Up.Cross(Face)*Offset;
                FJTSPlanetSurfaceHit Floor;
                if(AJTSInteriorZone::ProjectGameplayGround(Planet,Side,Floor) &&
                    FVector::Dist(Floor.ImpactPoint,Side)<25 && !GetWorld()->LineTraceTestByChannel(Eye,Side+Up*65,ECC_Visibility))
                    Stance=Floor.ImpactPoint;
            }
            Motion->SetFleetTarget(Stance,Face);
            if(Units[I]->GetActorForwardVector().Dot(Face)<.74 && !Face.IsNearlyZero())return 0.f;
            float Through=0;
            const float Damage=Motion->Combat->FireFleet(*Motion,Dt,Power,Aim,Through,Wave>=0 || Guard>=0);
            if(Through>0)
            {
                auto Behind=[&](FVector Other)
                {
                    const FVector Delta=Other-Point;
                    const double Along=Delta.Dot(Direction);
                    FCollisionQueryParams Query(SCENE_QUERY_STAT(MinePenetration),false);
                    if(Guard>=0 && Sentries[Guard].Actor.IsValid())Query.AddIgnoredActor(Sentries[Guard].Actor.Get());
                    if(Wave>=0 && Mobile[Wave].Actor.IsValid())Query.AddIgnoredActor(Mobile[Wave].Actor.Get());
                    return Along>0 && Along<=600 && (Delta-Direction*Along).SizeSquared()<=80.*80. &&
                        !GetWorld()->LineTraceTestByChannel(Aim,Other+Up*65-Direction*100,ECC_WorldStatic,Query);
                };
                for(int32 K=0;K<S.Waves.Num();++K)
                    if(K!=Wave && S.Waves[K].HP>0 && S.Waves[K].Distance>=0 && Behind(WaveLocation(K)))
                        S.Waves[K].HP-=Through;
                for(int32 K=0;K<Guards.Num();++K)
                    if(K!=Guard && Guards[K].District==B.Route && S.Guards[K]>0 && Behind(GuardLocation(K)))
                    {
                        S.Guards[K]-=Through;
                        if(S.Guards[K]<=0) KillGuard(K);
                    }
            }
            return Damage;
        };
        int32 Threat=-1, Patrol=-1;
        // Keep advancing until both sides can exchange fire. A column must not
        // stop beyond the front guard's shorter acquisition radius.
        double Best=FMath::Square(1000.);
        for(int32 K=0;K<S.Waves.Num();++K)
        {
            if(S.Waves[K].Distance<0 || S.Waves[K].HP<=0 || !Mobile[K].Actor.IsValid())continue;
            const double D=FVector::DistSquared(Eye,WaveLocation(K)+Up*65);
            if(D<Best && Visible(WaveLocation(K),Mobile[K].Actor.Get())){Patrol=K;Best=D;}
        }
        for(int32 K=0;K<Guards.Num();++K)
        {
            if(S.Guards[K]<=0 || !Sentries[K].Actor.IsValid())continue;
            const FVector Enemy=GuardLocation(K);
            const double D=FVector::DistSquared(Eye,Enemy+Up*65);
            if(D<Best && WithinSector(Guards[K].Sector,Units[I]->GetActorLocation()) && Visible(Enemy,Sentries[K].Actor.Get()))
            {Threat=K;Best=D;}
        }
        if(Threat>=0)
        {
            S.Guards[Threat]-=Fire(GuardLocation(Threat),-1,Threat);
            if(S.Guards[Threat]<=0)KillGuard(Threat);
            continue;
        }
        if(Patrol>=0)
        {
            S.Waves[Patrol].HP-=Fire(WaveLocation(Patrol),Patrol,-1);
            continue;
        }
        Motion->Combat->RelaxFleet(*Motion);
        const bool Holding=B.Route>=0 && S.Plants[B.Route].Held() && B.Distance>=Roads[B.Route].Length();
        auto& F=S.Plants[B.Route];
        const float End=Roads[B.Route].Length();
        if(Holding)
        {
            B.HP=FMath::Min(Hull,B.HP+Dt*1.25f);
            if(B.Post<0)
                for(int J=0;J<Posts.Num();++J)
                    if(Posts[J].Destination==B.Route && !S.Fleet.ContainsByPredicate([J](const auto& Other){return Other.Post==J;}))
                    {B.Post=J;break;}
            if(B.Post>=0)
            {
                bool Alert=S.Waves.ContainsByPredicate([&](const auto& W){return W.Target==B.Route && Responses[W.Path].Length()-W.Distance<4300;});
                B.Inside=FMath::Clamp(B.Inside+(Alert?-1:1)*Dt*Speed,0.f,Posts[B.Post].Length());
            }
            continue;
        }
        int Target=-1;
        for(int J=0;J<Guards.Num();++J)
            if(Guards[J].District==B.Route && S.Guards[J]>0 && (Target<0 || Guards[J].Along<Guards[Target].Along))Target=J;
        int Post=Target<0?-1:Guards[Target].Post;
        if(B.Post!=Post && B.Inside>0){B.Inside=FMath::Max(0.f,B.Inside-Speed*Dt);continue;}
        B.Post=-1;
        const float Goal=Target<0?End:Guards[Target].Along;
        if(B.TargetStage>=0 && B.Route==B.Target)
        {
            const auto* Stop=Guards.FindByPredicate([&](const auto& Guard)
                {return Guard.District==B.Route && Guard.Stage==B.TargetStage;});
            if(Stop && Goal>Stop->Along)
            {
                B.Distance=FMath::Min(Stop->Along,B.Distance+Speed*Dt);
                continue;
            }
        }
        if(B.Distance<Goal){B.Distance=FMath::Min(Goal,B.Distance+Speed*Dt);continue;}
        if(Target>=0)
        {
            if(Post>=0)
            {
                B.Post=Post;
                if(B.Inside<Posts[Post].Length()){B.Inside=FMath::Min(Posts[Post].Length(),B.Inside+Speed*Dt);continue;}
            }
            // Close the last metres from the path to a sheltered post instead of firing through it.
            const FVector Enemy=GuardLocation(Target);
            const FVector From=Units[I]->GetActorLocation();
            const FVector Toward=FVector::VectorPlaneProject(Enemy-From,Up).GetSafeNormal();
            FJTSPlanetSurfaceHit Ground;
            const FVector Next=From+Toward*FMath::Min(Speed*Dt,40.f);
            if(AJTSInteriorZone::ProjectGameplayGround(Planet,Next,Ground) && FVector::Dist(Ground.ImpactPoint,Next)<40 &&
                !GetWorld()->LineTraceTestByChannel(Eye,Next+Up*65,ECC_Visibility))
                Motion->SetFleetTarget(Ground.ImpactPoint,Toward);
        }
        else if(F.Locks>0)
        {
            const auto* Relay=Stations.FindByPredicate([&](const auto& Panel)
                {return IsValid(Panel) && Panel->Action==EJTSMineAction::Relay && Panel->Slot==B.Route;});
            F.Locks-=Fire(Relay?(*Relay)->GetActorLocation():Pos+Units[I]->GetActorForwardVector()*150,-1,-1);
        }
        else if((F.Relay-=Dt)<=0) Expedition->RequestSave();
    }
}
