#include "space/Core/JTSWorkshop.h"
#include "space/Core/JTSWorkshopHistory.h"

#include "space/Core/JTSMineProgress.h"

namespace JTSShop
{
    const FDevice Devices[]={
        {TEXT("核心生产机"),20,3,3,36}, {TEXT("机身生产机"),21,3,3,42},
        {TEXT("机足生产机"),22,3,3,32}, {TEXT("武器原型机"),24,3,3,36},
        {TEXT("原型机组装台"),23,6,4,64}, {TEXT("中型组装台"),27,6,5,88},
        {TEXT("重型组装台"),30,6,5,126}, {TEXT("手枪加工台"),25,3,3,32},
        {TEXT("机关枪加工台"),28,3,3,48}, {TEXT("激光加工台"),29,3,3,68},
        {TEXT("电磁炮加工台"),31,3,3,96}, {TEXT("武器装配台"),23,6,4,54},
        {TEXT("零件制造机"),34,3,3,50}, {TEXT("增效信标"),43,3,3,100},
        {TEXT("部位强化器"),41,1,1,24}, {TEXT("随机翻倍机"),42,1,1,36}
    };
    const FRecipe Recipes[]={
        {TEXT("核心"),7,{4,0},{}}, {TEXT("机身"),8,{5,0},{}}, {TEXT("机足"),6,{4,0},{}},
        {TEXT("武器素坯"),5,{3,0},{}}, {TEXT("轻型原型底盘"),14,{0,2},{Core,Body,Feet}},
        {TEXT("中型双槽底盘"),20,{0,4},{Light}}, {TEXT("重型三环底盘"),28,{0,10},{Medium}},
        {TEXT("手枪"),6,{3,0},{Blank}}, {TEXT("机枪"),8,{5,0},{Blank}},
        {TEXT("激光"),10,{8,0},{Blank}}, {TEXT("电磁炮"),14,{12,0},{Blank}},
        {TEXT("武装出厂"),4,{0,0},{-1}}, {TEXT("机器人零件"),10,{8,0},{}},
        {TEXT("增效光环"),1,{0,0},{}}, {TEXT("强化"),1,{0,0},{}}, {TEXT("翻倍"),1,{0,0},{}}
    };
    const int Upgrades[]={2,4,8};
    const TCHAR* const Destinations[]={TEXT("停用"),TEXT("待命"),TEXT("A 深脉采矿场"),TEXT("B 冷热调温站"),TEXT("C 双炉精炼厂"),TEXT("D 机件装配厂")};

    bool Unlocked(const FJTSReclaimSkillState& Tree,int Kind)
    {
        if(Kind<0 || Kind>=DeviceCount)return false;
        const int Id=Devices[Kind].Skill;
        return Tree.Unlocked(Id) && Tree.MeetsRequirements(*FJTSReclaimSkill::Find(Id));
    }
    bool Compatible(const FJTSReclaimSkillState& Tree,int Chassis,int Weapon)
    {
        if(Chassis<Light || Chassis>Heavy || Weapon<Pistol || Weapon>Cannon || !Unlocked(Tree,Weapon))return false;
        return Chassis==Heavy ? Weapon==Laser || Weapon==Cannon : Weapon!=Cannon;
    }
}
int FShopMachine::Outputs() const
{
    if(Kind<=JTSShop::Blank)return Level==3?3:Level?2:1;
    return Kind<=JTSShop::Heavy?1:0;
}
int FShopMachine::Inputs() const
{
    return JTSShop::Recipes[Kind].Needs.Num();
}
FIntPoint FShopMachine::Size() const
{
    const auto& D=JTSShop::Devices[Kind];
    return Rotation%2?FIntPoint(D.H,D.W):FIntPoint(D.W,D.H);
}
FIntPoint FShopMachine::Port(bool Output,int Index,bool Outside) const
{
    auto D=JTSShop::Devices[Kind];
    // Keep already wired output coordinates stable across all three upgrades.
    int N=Output?1:Inputs();
    if(Output && Index>0){N=2; --Index;}
    FIntPoint P(Output?D.W-1:0,N==1?(D.H-1)/2:FMath::RoundToInt(float((D.H-1)*Index)/(N-1)));
    if(Outside)P.X+=Output?1:-1;
    for(int I=0;I<Rotation;++I){P={D.H-1-P.Y,P.X};Swap(D.W,D.H);}
    return Origin+P;
}
const FShopMachine* FJTSWorkshop::Find(int Id) const
{
    return Machines.FindByPredicate([Id](const auto& M){return M.Id==Id;});
}
bool FJTSWorkshop::Free(FIntPoint P,int Ignore) const
{
    if(!Inside(P))return false;
    for(const auto& M:Machines)
    {
        auto Delta=P-M.Origin;
        if(M.Id!=Ignore && Delta.X>=0 && Delta.Y>=0 && Delta.X<M.Size().X && Delta.Y<M.Size().Y)return false;
    }
    for(const auto& E:Belts)if(E.Cells.Contains(P))return false;
    return true;
}
void FJTSWorkshop::Restore()
{
    if(LayoutVersion!=8 || Arsenal.Num()!=4 || EnhancedStock.Num()!=4 ||
        Machines.ContainsByPredicate([](const auto& M){
            return M.Kind<0 || M.Kind>=JTSShop::DeviceCount || M.Level<0 || M.Level>3;
        }) || Belts.ContainsByPredicate([this](const auto& E){
            return !Find(E.From) || !Find(E.To) || E.Item<0 || E.Item>JTSShop::Heavy ||
                E.Cells.IsEmpty() || E.Cells.Num()!=E.Cargo.Num();
        }))
    {
        *this=FJTSWorkshop{};
        LayoutVersion=8;
        Arsenal.Init(0,4);
        EnhancedStock.Init(0,4);
    }
}
int FJTSWorkshop::RidingBelt(const FShopMachine& M) const
{
    int Id=0;
    for(const auto& E:Belts)
    {
        int I=E.Cells.IndexOfByKey(M.Origin);
        if(I<0)continue;
        if(Id || I==0 || I+1>=E.Cells.Num() || E.Cells[I+1]-E.Cells[I]!=E.Cells[I]-E.Cells[I-1])return 0;
        for(const auto& N:Machines)if(N.Id!=M.Id &&
            (N.Origin==M.Origin || (N.BeltId==E.Id && N.Kind==M.Kind)))return 0;
        Id=E.Id;
    }
    return Id;
}
bool FJTSWorkshop::Fits(const FShopMachine& M) const
{
    if(M.Rider())return RidingBelt(M)!=0;
    for(int Y=0;Y<M.Size().Y;++Y)for(int X=0;X<M.Size().X;++X)
        if(!Free(M.Origin+FIntPoint(X,Y),M.Id))return false;
    return true;
}
FString FJTSWorkshop::CheckPath(const TArray<FIntPoint>& Path) const
{
    auto Axis=[](const auto& Cells,int I){
        if(I<=0 || I+1>=Cells.Num() || Cells[I+1]-Cells[I]!=Cells[I]-Cells[I-1])return 0;
        return Cells[I+1].X==Cells[I].X?1:2;
    };
    TSet<FIntPoint> Seen;
    for(int I=0;I<Path.Num();++I)
    {
        auto P=Path[I];
        if(!Inside(P) || Seen.Contains(P) || (I && FMath::Abs(P.X-Path[I-1].X)+FMath::Abs(P.Y-Path[I-1].Y)!=1))
            return TEXT("路径越界、重叠或不连续");
        Seen.Add(P);
        if(Free(P))continue;
        for(const auto& M:Machines)if(M.Rider() && P==M.Origin)return TEXT("跨带设备不可架桥");
        int Cross=0;
        for(const auto& E:Belts)
        {
            int J=E.Cells.IndexOfByKey(P);
            if(J>=0 && (++Cross>1 || Axis(Path,I)+Axis(E.Cells,J)!=3))return TEXT("仅两条垂直直段可以架桥");
        }
        if(!Cross)return TEXT("路径穿过设备");
    }
    return {};
}
TArray<int32> FJTSWorkshop::Loss(const FShopOrder& O) const
{
    TArray<int32> Counts;
    for(const auto& E:Belts)
    {
        if(!(O.Op==EShopOp::Cut?E.Id==O.A:O.Op==EShopOp::Remove && (E.From==O.A || E.To==O.A)))continue;
        for(uint8 C:E.Cargo)if(C)
        {
            if(Counts.IsEmpty())Counts.SetNumZeroed(JTSShop::Heavy+1);
            Counts[E.Item]+=C&JTSShop::Extra?2:1;
        }
    }
    return Counts;
}
namespace JTSShop
{
    // Keep cargo as close as possible to the delivery end, preserving its order.
    static bool Transfer(const TArray<uint8>& From,TArray<uint8>& To)
    {
        int Remaining=0;
        for(auto C:From)Remaining+=C!=0;
        if(Remaining>To.Num())return false;
        int Last=To.Num();
        for(int I=From.Num()-1;I>=0;--I)if(From[I])
        {
            Last=FMath::Max(--Remaining,FMath::Min(Last-1,To.Num()-From.Num()+I));
            To[Last]=From[I];
        }
        return true;
    }

    static bool Reroute(FJTSWorkshop& Shop,FShopBelt& Belt)
    {
        auto A=Shop.Find(Belt.From)->Port(true,Belt.Out,true);
        auto B=Shop.Find(Belt.To)->Port(false,Belt.In,true);
        if(!Shop.Free(A) || !Shop.Free(B))return false;
        for(int Axis=0;Axis<2;++Axis)
        {
            const int Step=A[Axis]<B[Axis]?1:-1;
            for(int Bend=A[Axis];Bend!=B[Axis]+Step;Bend+=Step)
            {
                auto P=A;
                TArray<FIntPoint> Path={A};
                auto Go=[&](int D,int End)
                {
                    while(P[D]!=End){P[D]+=P[D]<End?1:-1;Path.Add(P);}
                };
                Go(Axis,Bend); Go(1-Axis,B[1-Axis]); Go(Axis,B[Axis]);
                if(!Shop.CheckPath(Path).IsEmpty())continue;
                TArray<uint8> Cargo;
                Cargo.Init(0,Path.Num());
                if(!Transfer(Belt.Cargo,Cargo))continue;
                Belt.Cells=MoveTemp(Path);
                Belt.Cargo=MoveTemp(Cargo);
                return true;
            }
        }
        return false;
    }
}

FString FJTSWorkshop::Edit(const FShopOrder& O,const FJTSReclaimSkillState& Tree,FJTSMineProgress* Mine)
{
    using namespace JTSShop;
    using Op=EShopOp;
    if(O.Revision!=Revision)return TEXT("布局已变化，请重试");
    if(LayoutVersion!=8)Restore();
    auto* M=Machines.FindByPredicate([&](const auto& N){return N.Id==O.A;});
    const auto Invalid=TEXT("操作无效");
    auto Mounted=[&](int Id){return Machines.ContainsByPredicate([Id](const auto& N){return N.BeltId==Id && Id!=0;});};
    if(O.Op==Op::Place)
    {
        if(!Unlocked(Tree,O.A) || O.B<0 || O.B>3 || !Inside(O.Point))return TEXT("设备未解锁或位置无效");
        FShopMachine New; New.Origin=O.Point; New.Kind=O.A; New.Rotation=O.B;
        if(!Fits(New))return New.Rider()?TEXT("请放在无交叉的直带中段 · 每种限一台"):TEXT("设备占地冲突");
        if(New.Rider())New.BeltId=RidingBelt(New);
        if(New.Kind==Arming)New.Dest.Init(-1,4);
        New.Id=++Serial;
        Machines.Add(New);
    }
    else if(O.Op==Op::PowerAll)
    {
        for(auto& N:Machines)N.On=O.A!=0;
    }
    else if(O.Op==Op::Cut)
    {
        if(Loss(O)!=O.Consent)return TEXT("在途货物变化，请重新确认");
        if(Mounted(O.A))return TEXT("请先拆除跨带设备");
        if(!Belts.RemoveAll([&](const auto& E){return E.Id==O.A;}))return Invalid;
    }
    else if(!M)return Invalid;
    else if(O.Op==Op::Connect)
    {
        auto* N=Machines.FindByPredicate([&](const auto& V){return V.Id==O.B;});
        int Item=M->Product();
        if(!N || N==M || Item<0 || Item>Heavy || O.Out<0 || O.Out>=M->Outputs() || O.In<0 || O.In>=N->Inputs()
            || O.Path.IsEmpty() || O.Path.Num()>Width*Height)return Invalid;
        if(N->Kind==Arming ? Item<Light : Recipes[N->Product()].Needs[O.In]!=Item)
            return TEXT("部件不匹配，请检查入口配方");
        for(const auto& E:Belts)
            if((E.From==M->Id && E.Out==O.Out)||(E.To==N->Id && E.In==O.In))return TEXT("该端口已连接");
        if(O.Path[0]!=M->Port(true,O.Out,true)||O.Path.Last()!=N->Port(false,O.In,true))return Invalid;
        auto Err=CheckPath(O.Path);
        if(!Err.IsEmpty())return Err;
        auto& E=Belts.AddDefaulted_GetRef();
        E.Id=++Serial; E.From=M->Id; E.To=N->Id; E.Out=O.Out; E.In=O.In;
        E.Item=Item; E.Cells=O.Path; E.Cargo.Init(0,E.Cells.Num());
        if(N->Kind==Arming)
        {
            N->Source=Item;
            N->Weapons.Init(-1,Item==Medium?2:1);
            for(int W=Pistol;W<=Cannon;++W)if(Compatible(Tree,Item,W))
            {
                N->Weapons.Init(W,Item==Medium?2:1);
                break;
            }
        }
    }
    else if(O.Op==Op::Power)M->On=!M->On;
    else if(O.Op==Op::Overclock && Tree.Unlocked(66))M->Overclock=!M->Overclock;
    else if(O.Op==Op::Weapon && M->Kind==Arming && M->Weapons.IsValidIndex(O.B))
    {
        if(!Compatible(Tree,M->Source,O.Out))return TEXT("武器未解锁或不适配");
        M->Weapons[O.B]=O.Out;
    }
    else if(O.Op==Op::Upgrade)
    {
        if(M->Level>=3 || !Tree.Unlocked(38+M->Level))return TEXT("已满级或未解锁改造");
        if(!Mine || !Mine->SpendParts(Upgrades[M->Level]))return TEXT("机器人零件不足");
        ++M->Level;
    }
    else if(O.Op==Op::ExitRoute && M->Dest.IsValidIndex(O.B))
    {
        auto& D=M->Dest[O.B]; D=D==3?-2:D+1;
    }
    else if(O.Op==Op::Move || O.Op==Op::Rotate)
    {
        if(M->Rider())return TEXT("跨带设备请拆除后重新放置");
        auto Copy=*this;
        auto& Next=Copy.Machines[M-Machines.GetData()];
        if(O.Op==Op::Move)Next.Origin=O.Point;
        else Next.Rotation=(Next.Rotation+(O.B<0?3:1))%4;
        auto Attached=[&](const auto& E){return E.From==O.A || E.To==O.A;};
        Copy.Belts.RemoveAll(Attached);
        if(!Inside(Next.Origin)||!Copy.Fits(Next))return TEXT("设备占地冲突");
        for(auto E:Belts)if(Attached(E))
        {
            if(Mounted(E.Id))return TEXT("请先拆除跨带设备");
            if(!Reroute(Copy,E))return TEXT("无法保留带上货物或自动绕线，请调整位置");
            Copy.Belts.Add(MoveTemp(E));
        }
        *this=MoveTemp(Copy);
    }
    else if(O.Op==Op::Remove)
    {
        if(Loss(O)!=O.Consent)return TEXT("在途货物变化，请重新确认");
        for(const auto& E:Belts)if((E.From==O.A || E.To==O.A) && Mounted(E.Id))return TEXT("请先拆除跨带设备");
        if(M->Rider())for(auto& E:Belts)if(E.Id==M->BeltId)
        {
            int I=E.Cells.IndexOfByKey(M->Origin);
            if(E.Cargo.IsValidIndex(I) && (E.Cargo[I]&Extra))return TEXT("请等待翻倍缓存送出");
        }
        Belts.RemoveAll([&](const auto& E){return E.From==O.A || E.To==O.A;});
        if(Mine)for(int I=0;I<M->Level;++I)Mine->CreditParts(Upgrades[I]);
        Machines.RemoveAll([&](const auto& N){return N.Id==O.A;});
    }
    else return Invalid;
    for(auto& N:Machines)if(N.Kind==Arming &&
        !Belts.ContainsByPredicate([&](const auto& E){return E.To==N.Id;}))
    {
        N.Source=-1; N.Weapons.Reset(); N.Work=0; N.MissingWeapon=false;
    }
    ++Revision;
    return {};
}


FString FJTSWorkshopHistory::Apply(FJTSMineProgress& Mine,const FShopOrder& Order)
{
    auto& Live=Mine.Workshop;
    auto Previous=Live;
    FString Error=Live.Edit(Order,Mine.Skills,&Mine);
    if(!Error.IsEmpty())return Error;
    if(Previous.Revision!=Revision)Steps.Reset();
    if(Steps.Num()==50)Steps.RemoveAt(0);
    for(auto& B:Previous.Belts)B.Cargo.Init(0,B.Cells.Num());
    Steps.Add(MoveTemp(Previous));
    Revision=Live.Revision;
    return {};
}

TArray<int32> FJTSWorkshopHistory::Loss(const FJTSWorkshop& Live) const
{
    TArray<int32> Counts;
    if(Steps.IsEmpty() || Live.Revision!=Revision)return Counts;
    for(auto& B:Live.Belts)
    {
        if(Steps.Last().Belts.ContainsByPredicate([&](const auto& E){return E.Id==B.Id;}))continue;
        for(uint8 C:B.Cargo)if(C)
        {
            if(Counts.IsEmpty())Counts.SetNumZeroed(JTSShop::Heavy+1);
            Counts[B.Item]+=C&JTSShop::Extra?2:1;
        }
    }
    return Counts;
}

FString FJTSWorkshopHistory::Undo(FJTSMineProgress& Mine,int Expected,const TArray<int32>& Consent)
{
    auto& Live=Mine.Workshop;
    if(Steps.IsEmpty() || Expected!=Revision || Revision!=Live.Revision)return TEXT("没有可撤销的操作或其他玩家已修改布局");
    if(Loss(Live)!=Consent)return TEXT("在途货物变化，请重新确认");
    auto Previous=Steps.Last();
    for(auto& B:Previous.Belts)
    {
        auto* Current=Live.Belts.FindByPredicate([&](const auto& E){return E.Id==B.Id;});
        if(Current && !JTSShop::Transfer(Current->Cargo,B.Cargo))return TEXT("原路线放不下当前货物");
    }
    // Undo layout only. Never roll back shared balances, weapon production or deliveries.
    auto Cost=[](const FShopMachine& M)
    {
        int Sum=0;
        for(int I=0;I<M.Level;++I)Sum+=JTSShop::Upgrades[I];
        return Sum;
    };
    int Delta=0;
    for(const auto& M:Live.Machines)Delta-=Cost(M);
    for(auto& M:Previous.Machines)
    {
        Delta+=Cost(M);
        const auto* Current=Live.Find(M.Id);
        // A dismantled processor can recover its paid batch. An existing one
        // always keeps the live batch, so undo cannot reissue a delivered robot.
        if(Current)
        {
            M.Cursor=Current->Cursor;
            M.Work=Current->Source==M.Source?Current->Work:0;
            M.Ready=Current->Ready;
            M.Enhanced=Current->Enhanced;
        }
        else if(M.Rider() || M.Kind==JTSShop::Arming)M.Work=0;
        M.MissingWeapon=false;
    }
    if(Delta>0 && !Mine.SpendParts(Delta))return TEXT("零件不足，无法恢复改造");
    if(Delta<0)Mine.CreditParts(-Delta);
    Steps.Pop();
    Live.Machines=MoveTemp(Previous.Machines);
    Live.Belts=MoveTemp(Previous.Belts);
    Revision=++Live.Revision;
    return {};
}
