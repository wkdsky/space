#include "space/Core/JTSWorkshop.h"
#include "space/Core/JTSBMBatteryState.h"
#include "space/Core/JTSMineProgress.h"

namespace JTSShop
{
    static float Reduction(double Steps)
    {
        return float(.2+.8/(1.+Steps));
    }
    float MaterialFactor(const FJTSReclaimSkillState& Tree,bool MakeParts)
    {
        return Reduction(.25*Tree.Level(44)+.35*Tree.Level(45)+.5*Tree.Level(46)+(MakeParts?.3*Tree.Level(36):0.));
    }
    float MaterialKg(const FShopMachine& M,const FJTSReclaimSkillState& Tree)
    {
        return Recipes[M.Kind].Fee.X*(1.f+.1f*M.Level)*MaterialFactor(Tree,M.Kind==Parts);
    }

    static float Drive(const FShopMachine& M)
    {
        constexpr float Speed[]={1,1.4f,1.85f,2.5f};
        return Speed[M.Level]*(M.Overclock?2.f:1.f);
    }
}

void FJTSWorkshop::Power(const FJTSReclaimSkillState& Tree,const FJTSBMBatteryState& Battery,bool Full)
{
    using namespace JTSShop;
    LedLevel=Tree.Level(63);
    constexpr float Supply[]={340,540,800,1200,1750,2500};
    constexpr float Stable[]={.8f,.7f,.5f,.3f,.1f};
    Threshold=Stable[Tree.Level(65)?Tree.Level(65)+1:Tree.Level(62)];
    // The shared reserve includes overflow above BM's lighting cap. Keep the drives
    // turning at low charge so the last paid batch can still leave the line.
    const float Charge=FMath::Clamp(Battery.ReserveSeconds/Battery.CapacitySeconds(),0.f,1.f);
    Capacity=Supply[Tree.Level(51)+LedLevel]*FMath::Clamp(Charge/Threshold,.2f,1.f);
    Radius=5.f+FMath::Min(Tree.Level(68),60);
    const float Efficiency=Reduction(.14*Tree.Level(32)+.22*Tree.Level(64));
    const float ExtraCost=Reduction(.25*Tree.Level(67));
    const float ExtraFactor=FMath::Max(.2f,Efficiency*ExtraCost);
    Demand=0;
    TArray<const FShopMachine*,TInlineAllocator<8>> Towers;
    for(auto& M:Machines)
    {
        const bool Assembly=(M.Kind>=Light && M.Kind<=Heavy) || M.Kind==Arming;
        const bool Active=M.On && !(Full && Assembly) && Unlocked(Tree,M.Kind);
        M.Watts=Active ? Devices[M.Kind].Watts*
            ((M.Kind==Beacon?ExtraFactor:Efficiency)+(M.Overclock?1.5f*ExtraFactor:0.f)) : 0.f;
        Demand+=M.Watts;
        if(M.Watts>0 && M.Kind==Beacon)Towers.Add(&M);
    }
    Rate=Demand>Capacity?Capacity/Demand:1.f;
    for(auto& M:Machines)
    {
        M.Speed=0;
        if(M.Watts<=0)continue;
        float Boost=0;
        if(M.Kind!=Beacon)for(const auto* Tower:Towers)
            if(FVector2D::DistSquared(M.Center(),Tower->Center())<=Radius*Radius)
                Boost=FMath::Max(Boost,(.3f+.1f*FMath::Min(Tree.Level(69),20))*Drive(*Tower));
        M.Speed=Rate*Drive(M)*(1.f+Boost);
        if(M.Kind==Parts)M.Speed*=1.f+.2f*FMath::Min(Tree.Level(35),40);
        if(M.Kind==Enhancer)M.Speed*=1.f+.1f*FMath::Min(Tree.Level(41)-1,30);
    }
}

namespace JTSShop
{
    // Hold the original in its cell during processing. Extra is a second output,
    // kept there until the downstream cell accepts both, even across a save.
    static void ProcessRider(FShopMachine& M,uint8& Cargo,float Dt,int Rank)
    {
        if(!Cargo || (Cargo&Processed) || M.Speed<=0)return;
        M.Work+=Dt*M.Speed;
        if(M.Work<Recipes[M.Kind].Seconds)return;
        M.Work=0;
        Cargo|=Processed;
        if(M.Kind==Enhancer)Cargo|=Enhanced;
        else if(FMath::FRand()<.6f+.35f*(1.f-1.f/FMath::Max(1,Rank)))
        {
            Cargo|=Extra;
            M.Flash=.8f;
        }
        else
        {
            Cargo=0;
            M.Flash=-.8f;
        }
    }

    static bool Arm(FJTSWorkshop& Shop,FShopMachine& M,FShopBelt& Input,
        const FJTSReclaimSkillState& Tree,float Dt,TFunctionRef<bool(const FJTSWorkshopProducedRobot&)> Emit)
    {
        M.MissingWeapon=true;
        if(Input.Item!=M.Source || M.Weapons.Num()!=(M.Source==Medium?2:1))return false;
        int Needed[4]={};
        for(int W:M.Weapons)
        {
            if(!Compatible(Tree,M.Source,W) || ++Needed[W-Pistol]>Shop.Arsenal[W-Pistol])return false;
        }
        M.MissingWeapon=false;
        int Exit=INDEX_NONE;
        for(int K=0;K<M.Dest.Num();++K)
        {
            int I=(M.Cursor+K)%M.Dest.Num();
            if(M.Dest[I]>=-1 && M.Dest[I]<=3){Exit=I;break;}
        }
        if(Exit<0)return false;
        M.Work=FMath::Min(float(Recipes[Arming].Seconds),M.Work+Dt*M.Speed);
        if(M.Work<Recipes[Arming].Seconds)return false;
        FJTSWorkshopProducedRobot Robot;
        Robot.Model=M.Source-Light;
        Robot.Weapons=M.Weapons;
        Robot.Target=M.Dest[Exit];
        Robot.bEnhanced=(Input.Cargo.Last()&Enhanced)!=0;
        for(int W:M.Weapons)Robot.bEnhanced|=Shop.EnhancedStock[W-Pistol]>0;
        // Both slots and the chassis stay untouched if the settlement refuses delivery.
        if(!Emit(Robot))return false;
        for(int W:M.Weapons)
        {
            --Shop.Arsenal[W-Pistol];
            int& Special=Shop.EnhancedStock[W-Pistol];
            if(Special>0)--Special;
        }
        ++Shop.Produced[Robot.Model];
        Input.Cargo.Last()=0;
        M.Cursor=(Exit+1)%M.Dest.Num();
        M.Work=0;
        return true;
    }
}

void FJTSWorkshop::Advance(float Seconds,FJTSMineProgress& Mine,FJTSBMBatteryState& Battery,int Limit,
    TFunctionRef<bool(const FJTSWorkshopProducedRobot&)> Emit)
{
    using namespace JTSShop;
    if(LayoutVersion!=8)Restore();
    const auto& Tree=Mine.Skills;
    int Slots=Limit-Mine.Fleet.Num();
    Power(Tree,Battery,Slots<=0);
    if(Machines.IsEmpty())return;

    TMap<int,FShopBelt*> Inputs;
    TMap<int,FShopBelt*> Outputs;
    TSet<FIntPoint> Riders;
    for(auto& E:Belts)
    {
        Inputs.Add(E.To*3+E.In,&E);
        Outputs.Add(E.From*3+E.Out,&E);
    }
    for(auto& M:Machines)if(M.Rider())Riders.Add(M.Origin);
    float LastReserve=Battery.ReserveSeconds;
    constexpr float Dt=.05f;
    Remainder+=Seconds;
    while(Remainder+1.e-6f>=Dt)
    {
        Remainder-=Dt;
        if(LastReserve!=Battery.ReserveSeconds)
        {
            Power(Tree,Battery,Slots<=0);
            LastReserve=Battery.ReserveSeconds;
        }
        for(auto& M:Machines)if(M.Rider())
        {
            M.Flash=FMath::FInterpConstantTo(M.Flash,0.f,Dt,1.f);
            auto* E=Belts.FindByPredicate([&](const auto& B){return B.Id==M.BeltId;});
            if(!E)continue;
            const int I=E->Cells.IndexOfByKey(M.Origin);
            if(E->Cargo.IsValidIndex(I))ProcessRider(M,E->Cargo[I],Dt,Tree.Level(42));
        }
        if(++Phase>=9)
        {
            Phase=0;
            for(auto& E:Belts)for(int I=E.Cargo.Num()-1;I>0;--I)
            {
                uint8& Prev=E.Cargo[I-1];
                if(E.Cargo[I] || !Prev)continue;
                if(Riders.Contains(E.Cells[I-1]) && !(Prev&Processed))continue;
                E.Cargo[I]=Prev&(Loaded|Enhanced);
                if(Prev&Extra)Prev&=~Extra;
                else Prev=0;
            }
            for(auto& M:Machines)if(M.Speed>0 && M.Ready)
                for(int K=0;K<M.Outputs();++K)
                {
                    const int I=(M.Cursor+K)%M.Outputs();
                    auto* E=Outputs.FindRef(M.Id*3+I);
                    if(!E || E->Cargo[0])continue;
                    E->Cargo[0]=Loaded|(M.Enhanced?Enhanced:0);
                    M.Ready=false;
                    M.Enhanced=false;
                    M.Cursor=(I+1)%M.Outputs();
                    break;
                }
        }
        for(auto& M:Machines)
        {
            M.MissingWeapon=false;
            if(M.Speed<=0 || M.Ready || M.Rider() || M.Kind==Beacon)continue;
            if(M.Kind==Arming)
            {
                auto* E=Inputs.FindRef(M.Id*3);
                if(E && E->Cargo.Last() && Slots>0 && Arm(*this,M,*E,Tree,Dt,Emit))
                    if(--Slots==0)Power(Tree,Battery,true);
                continue;
            }
            const auto& R=Recipes[M.Kind];
            if(!M.Work)
            {
                TArray<FShopBelt*,TInlineAllocator<3>> Feed;
                for(int I=0;I<R.Needs.Num();++I)
                {
                    auto* E=Inputs.FindRef(M.Id*3+I);
                    if(E && E->Item==R.Needs[I] && E->Cargo.Last())Feed.Add(E);
                }
                if(Feed.Num()!=R.Needs.Num())continue;
                const float Kg=MaterialKg(M,Tree);
                if(!Battery.CanSpendKg(Kg) || !Mine.SpendParts(R.Fee.Y))continue;
                if(Kg>0)Battery.DebitKg(Kg);
                M.Enhanced=false;
                for(auto* E:Feed)
                {
                    M.Enhanced|=(E->Cargo.Last()&Enhanced)!=0;
                    E->Cargo.Last()=0;
                }
            }
            M.Work+=M.Speed*Dt;
            if(M.Work<R.Seconds)continue;
            M.Work=0;
            if(M.Kind==Parts)
            {
                Mine.CreditParts(1);
            }
            else if(M.Kind>=Pistol && M.Kind<=Cannon)
            {
                int& Count=Arsenal[M.Kind-Pistol];
                if(Count<MAX_int32)
                {
                    ++Count;
                    if(M.Enhanced)++EnhancedStock[M.Kind-Pistol];
                }
            }
            else M.Ready=true;
        }
    }
    if(LastReserve!=Battery.ReserveSeconds)Power(Tree,Battery,Slots<=0);
}
