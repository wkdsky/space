#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSMarsRobotStrokes.h"
#include "Engine/StaticMesh.h"
#include "space/Components/JTSMarsRobotTypes.h"
#include "Materials/MaterialInterface.h"

namespace MineBay
{
    constexpr int32 Slots=12;
    constexpr float Pace=205.f;
    constexpr float Separation=380.f;
    using E=EJTSMineBay;

    // The level supplies two ordered banks. Derive the aisle from the pairs
    // rather than from the road elevation outside the vehicle door.
    FVector Centre(const TArray<FVector>& Pads,int32 Row)
    {
        return (Pads[2*Row]+Pads[2*Row+1])*.5;
    }

    bool Moving(E State)
    {
        return State==E::Parking || State==E::Direct || State==E::Departing ||
            State==E::Returning || State==E::Storing;
    }
}

FVector AJTSMineSettlement::FactoryGate() const
{
    return MineBay::Centre(Berths,5)-GetActorForwardVector()*30;
}

FVector AJTSMineSettlement::TransferPoint() const
{
    return MineBay::Centre(Berths,0);
}

int32 AJTSMineSettlement::FreeBerth(int32 Preferred) const
{
    bool Taken[MineBay::Slots]={};
    for(const auto& Unit:State().Fleet)
        if(Unit.Berth>=0 && Unit.Berth<MineBay::Slots) Taken[Unit.Berth]=true;
    if(Preferred>=0 && Preferred<MineBay::Slots && !Taken[Preferred]) return Preferred;
    for(int32 I=0;I<MineBay::Slots;++I) if(!Taken[I]) return I;
    return INDEX_NONE;
}

void AJTSMineSettlement::BuildBayTrim()
{
    if(!Block || !Burning) return;
    const FVector Gate=FactoryGate(), X=GetActorForwardVector(), Y=GetActorRightVector(), Z=GetActorUpVector();
    const FVector Size=(Block->GetBounds().BoxExtent*2).ComponentMax(FVector(1));
    auto Batch=[&](UMaterialInterface* Material)
    {
        auto* Parts=NewObject<UInstancedStaticMeshComponent>(this);
        Parts->SetupAttachment(GetRootComponent());
        Parts->SetStaticMesh(Block);
        Parts->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Parts->SetCanEverAffectNavigation(false);
        if(Material) Parts->SetMaterial(0,Material);
        Parts->SetCastShadow(false);
        Parts->RegisterComponent();
        return Parts;
    };
    auto* Steel=Batch(RobotProfile ? RobotProfile->Gunmetal.Get() : nullptr);
    auto* Lights=Batch(Burning);
    Lights->SetNumCustomDataFloats(3);
    const FLinearColor Cyan(.025f,3.2f,2.4f);
    FJTSRobotStrokes Lines{*Lights,Size,Cyan};
    auto Local=[&](FVector P){return GetActorTransform().InverseTransformPosition(P);};
    auto Frame=[&](FVector P,FVector Extent)
    {
        Steel->AddInstance(FTransform(FQuat::Identity,Local(P),Extent/Size));
    };
    // Inset jambs and a split lintel, entirely inside the existing rear bulkhead.
    const FVector Back=Gate-X*76;
    // Rear bulkhead is 105 cm behind the gate. Leave a 3 cm gap to
    // the wall and return the tunnel lining to the inside of the jamb.
    const FVector Recess=Gate-X*100;
    Frame(Recess+Z*142,{4,264,284});
    for(int32 Row=0;Row<14;++Row)
        Frame(Recess+X*3.5+Z*(10+20*Row),{3,249,17});
    for(int Sign:{-1,1})
    {
        Frame(Recess+X*23+Y*(Sign*126)+Z*140,{42,5,280});
        Frame(Recess+X*10+Y*(Sign*119)+Z*140,{12,6,280});
    }
    Frame(Recess+X*23+Z*279,{42,252,6});
    Frame(Back+Z*293,{42,314,23});
    for(int Sign:{-1,1})
    {
        const FVector Side=Back+Y*(Sign*142);
        Frame(Side+Z*141,{36,26,282});
        Frame(Side+Z*29,{52,37,58});
        Frame(Side+Z*258,{52,37,46});
        Lines.Line(Local(Side+X*20+Z*78),Local(Side+X*20+Z*218),5,Cyan);
        Lines.Line(Local(Back+X*23+Z*293+Y*(Sign*9)),Local(Back+X*23+Z*293+Y*(Sign*106)),7,Cyan);
        const FVector Lift=TransferPoint()+Y*(Sign*106)+Z*2;
        Lines.Line(Local(Lift-X*78),Local(Lift+X*78),3,Cyan*.55f);
        for(int End:{-1,1})
            Lines.Line(Local(Lift+X*(End*78)),Local(Lift+X*(End*78)-Y*(Sign*38)),3,Cyan*.55f);
    }
    Lines.Finish();
}

void AJTSMineSettlement::StepHangar(float Dt)
{
    using namespace MineBay;
    auto& Team=State().Fleet;
    if(Team.IsEmpty()) return;
    if(Units.Num()<Team.Num()) Units.SetNum(Team.Num());
    const FVector Gate=FactoryGate(), Exit=Roads[0].Points[0], Front=TransferPoint();
    const FVector Axis=GetActorForwardVector(), Down=-GetActorUpVector();
    const FVector Window=Centre(Berths,3);
    const FVector Below=Front+Down*280;
    auto Hide=[&](int32 I)
    {
        if(auto* Bot=Units[I].Get()) Bot->Destroy();
        Units[I].Reset();
    };

    // Old saves used roster index as bay number. Resolve them once, including
    // the former negative-distance leg. New saves retain their exact leg and travel.
    for(int32 I=0;I<Team.Num();++I)
    {
        auto& B=Team[I];
        if(B.Bay!=E::Legacy) continue;
        if(B.Weapons.IsEmpty())
        {
            B.Weapons.Init(B.Model==2?JTSShop::Laser:B.Model==1?JTSShop::Gun:JTSShop::Pistol,B.Model==1?2:1);
        }
        if(B.bEnhanced) B.HP*=B.StatScale();
        B.HomeBerth=I<Slots?I:INDEX_NONE;
        if(B.Route>=0 && B.Distance>=0) B.Bay=E::Field;
        else
        {
            B.Berth=FreeBerth(B.HomeBerth);
            B.Bay=B.Berth<0?E::Reserve:E::Parked;
            B.Route=-1;
            B.Distance=0;
            if(B.Repair && B.Wait<=0) B.Wait=6;
            B.Returning=false;
        }
    }

    bool Busy=false, CanFeed=true;
    int32 Inbound=-1, Outbound=-1, Next=-1;
    for(int32 I=0;I<Team.Num();++I)
    {
        auto& B=Team[I];
        if(Moving(B.Bay))
        {
            Busy=true;
            // A common approach speed prevents overtaking. Reversing, merging
            // and the short dogleg back to the rear rows get an exclusive lane.
            if(B.Bay!=E::Parking || B.Berth>=8 || B.BayDistance<Separation ||
                !Units[I].IsValid() || FVector::Distance(Units[I]->GetActorLocation(),Gate)<300)
                CanFeed=false;
        }
        if(B.Bay==E::Field && B.Returning && B.Distance<=0 && B.Inside<=0 && Inbound<0) Inbound=I;
        if(B.Bay==E::Reserve || B.Bay==E::Parked)
        {
            if(B.Wait>0)
            {
                B.Wait=FMath::Max(0.f,B.Wait-Dt);
                if(B.Wait<=0)
                {
                    if(!B.Repair) B.Tech=B.Installing;
                    B.Repair=false;
                    B.HP=Models[B.Model].MaxHull(B);
                }
            }
            if(B.Bay==E::Reserve)
            {
                Hide(I);
                if(B.Wait<=0 && (B.Target>=0 || FreeBerth()>=0))
                {
                    B.Berth=B.Target<0?FreeBerth(B.HomeBerth):INDEX_NONE;
                    B.Bay=E::Queued;
                }
            }
            else if(B.Target>=0 && B.Wait<=0 && Outbound<0) Outbound=I;
        }
        if(B.Bay==E::Queued)
        {
            Hide(I);
            if(B.Target<0 && B.Berth<0) B.Berth=FreeBerth(B.HomeBerth);
            if(Next<0) Next=I;
        }
    }
    int32 Started=-1;
    if(!Busy && Inbound>=0)
    {
        Started=Inbound;
        auto& B=Team[Started];
        B.Berth=FreeBerth(B.HomeBerth);
        B.Bay=E::Returning;
    }
    else if(!Busy && Outbound>=0)
    {
        Started=Outbound;
        auto& B=Team[Started];
        B.Bay=E::Departing;
        B.Route=B.Target;
    }
    else if(CanFeed && Next>=0 && Inbound<0 && Outbound<0)
    {
        Started=Next;
        auto& B=Team[Started];
        if(B.Target>=0)
        {
            B.Route=B.Target;
            B.Bay=E::Direct;
        }
        else B.Bay=B.Berth<0?E::Storing:E::Parking;
    }
    if(Started>=0) Team[Started].BayDistance=0;

    for(int32 I=0;I<Team.Num();++I)
    {
        auto& B=Team[I];
        if(B.Bay==E::Parked)
        {
            MoveFleetUnit(I,B.Model,Berths[B.Berth],Axis);
            continue;
        }
        if(!Moving(B.Bay)) continue;
        FJTSMineRoute Path;
        if(B.Bay==E::Direct) Path.Points={Gate,Front,Exit};
        else if(B.Bay==E::Storing) Path.Points={Gate,Front,Below};
        else if(B.Berth<0) Path.Points={Exit,Front,Below};
        else
        {
            const FVector Park=Berths[B.Berth], Turn=Centre(Berths,B.Berth/2);
            if(B.Bay==E::Departing) Path.Points={Park,Turn,Exit};
            else if(B.Bay==E::Returning) Path.Points={Exit,Turn,Park};
            else if(B.Berth>=8)
            {
                const FVector Shoulder=(Park-Turn)*.48;
                Path.Points={Gate,Window,Window+Shoulder,Turn+Shoulder,Park};
            }
            else Path.Points={Gate,Turn,Park};
        }
        Path.Measure();
        // On admission show the actual first sample. Never advance an absent
        // actor past the gate, even on a failed spawn or a delayed server frame.
        if(I!=Started && Units[I].IsValid())
            B.BayDistance=FMath::Min(Path.Length(),B.BayDistance+Pace*Dt);
        const bool Sinking=Path.Points.Last()==Below && B.BayDistance>=Path.Lengths[1];
        MoveFleetUnit(I,B.Model,Path.At(B.BayDistance),Sinking?Axis:FVector::ZeroVector);
        if(Sinking && Units[I].IsValid()) Units[I]->GetMarsRobot()->BeginTransfer();
        if(B.BayDistance<Path.Length() || !Units[I].IsValid() ||
            !Units[I]->GetActorLocation().Equals(Path.Points.Last(),2.)) continue;
        B.BayDistance=0;
        B.Distance=0;
        if(B.Bay==E::Departing || B.Bay==E::Direct)
        {
            if(B.Berth>=0) B.HomeBerth=B.Berth;
            B.Berth=INDEX_NONE;
            B.Bay=E::Field;
            continue;
        }
        B.Route=-1;
        B.Returning=false;
        if(B.Repair) B.Wait=6;
        if(B.Berth<0)
        {
            Hide(I);
            B.Bay=E::Reserve;
        }
        else
        {
            B.HomeBerth=B.Berth;
            B.Bay=E::Parked;
            MoveFleetUnit(I,B.Model,Berths[B.Berth],Axis);
        }
    }
}
