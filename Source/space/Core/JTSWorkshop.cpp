#include "space/Core/JTSWorkshop.h"
#include "space/Core/JTSWorkshopHistory.h"

namespace JTSShop
{
    const FDevice Devices[]={
        {TEXT("机身"),3,3,{16,1}}, {TEXT("头部"),3,2,{14,1}}, {TEXT("足部"),3,2,{12,0}},
        {TEXT("基础武器"),3,2,{16,1}}, {TEXT("强化台"),3,3,{22,1}},
        {TEXT("轻型组装台"),6,4,{34,2}}, {TEXT("中型组装台"),6,5,{48,3}}, {TEXT("重型组装台"),6,5,{68,4}}
    };
    const FRecipe Recipes[]={
        {TEXT("机身"),8,{5,0},{}},{TEXT("头部"),7,{4,1},{}},{TEXT("足部"),6,{4,0},{}},{TEXT("基础武器"),5,{3,0},{}},
        {TEXT("强化机身"),12,{8,1},{0}},{TEXT("强化头部"),9,{7,1},{1}},{TEXT("强化足部"),12,{7,1},{2}},
        {TEXT("机枪"),6,{3,0},{3}},{TEXT("激光枪"),8,{5,0},{3}},{TEXT("电磁炮"),12,{12,0},{3}},
        {TEXT("轻型机"),14,{5,1},{0,1,2,7}},{TEXT("中型机"),20,{14,2},{0,5,2,7,8}},{TEXT("重型机"),28,{33,4},{4,1,6,8,9}}
    };
    const FIntPoint Upgrades[]={{28,1},{54,2}};
    const TCHAR* const Destinations[]={TEXT("停用"),TEXT("待命"),TEXT("A 深脉采矿场"),TEXT("B 冷热调温站"),TEXT("C 双炉精炼厂"),TEXT("D 机件装配厂")};
    static FIntPoint Investment(int Item)
    {
        FIntPoint Sum=Recipes[Item].Fee;
        for(int Input:Recipes[Item].Needs) Sum+=Investment(Input);
        return Sum;
    }
    static bool Pay(FIntPoint& Bag,FIntPoint Cost)
    {
        if(Bag.X<Cost.X || Bag.Y<Cost.Y)return false;
        Bag-=Cost;
        return true;
    }
}
int FShopMachine::Product() const
{
    if(Kind==JTSShop::Enhancer)return Source<0?-1:Source==3?Weapon:Source+4;
    return Kind<JTSShop::Enhancer?Kind:Kind+5;
}
int FShopMachine::Inputs() const
{
    return Kind==JTSShop::Enhancer?1:JTSShop::Recipes[Product()].Needs.Num();
}
FIntPoint FShopMachine::Size() const
{
    const auto& D=JTSShop::Devices[Kind];
    return Rotation%2?FIntPoint(D.H,D.W):FIntPoint(D.W,D.H);
}
FIntPoint FShopMachine::Port(bool Output,int Index,bool Outside) const
{
    auto D=JTSShop::Devices[Kind];
    int N=Output?2:Inputs();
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
bool FJTSWorkshop::Fits(const FShopMachine& M) const
{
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
        if(!(O.Op==EShopOp::Cut?E.Id==O.A:O.Op==EShopOp::Remove?(E.From==O.A || E.To==O.A):
            O.Op==EShopOp::Weapon && E.From==O.A))continue;
        for(uint8 C:E.Cargo)if(C)
        {
            if(Counts.IsEmpty())Counts.SetNumZeroed(10);
            ++Counts[E.Item];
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
        for(auto C:From)Remaining+=C;
        if(Remaining>To.Num())return false;
        int Last=To.Num();
        for(int I=From.Num()-1;I>=0;--I)if(From[I])
        {
            Last=FMath::Max(--Remaining,FMath::Min(Last-1,To.Num()-From.Num()+I));
            To[Last]=1;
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

FString FJTSWorkshop::Edit(const FShopOrder& O)
{
    using namespace JTSShop;
    using Op=EShopOp;
    if(O.Revision!=Revision)return TEXT("布局已变化，请重试");
    auto* M=Machines.FindByPredicate([&](const auto& N){return N.Id==O.A;});
    const auto Invalid=TEXT("操作无效");
    if(O.Op==Op::Starter)
    {
        if(!Machines.IsEmpty())return TEXT("快速建线需要空车间");
        // Build through the same placement and connection checks as manual construction.
        auto Copy=*this;
        int Base=Serial;
        if(O.A<0 || O.A>2)return Invalid;
        const bool HeavyLine=O.A==2;
        const int Count=O.A==0?6:HeavyLine?9:8;
        const int Kinds[]={Light+O.A,Body,Head,Feet,Gun,Enhancer,Enhancer,Enhancer,Enhancer};
        const int X=HeavyLine?23:22;
        const FIntPoint Positions[]={{33,12},{16,8},{16,12},{16,15},{16,20},
            {X,O.A==0?19:HeavyLine?8:12},{X,HeavyLine?15:19},{X,HeavyLine?19:22},{X,22}};
        for(int I=0;I<Count;++I)
        {
            FShopOrder P; P.A=Kinds[I]; P.Point=Positions[I]; P.Revision=Copy.Revision;
            FString Err=Copy.Edit(P);
            if(!Err.IsEmpty())return Err;
            Copy.Machines.Last().On=true;
            if(I>=7)Copy.Machines.Last().Weapon=I+1;
        }
        struct FLink {int From,Out,To,In,Bend;};
        TArray<FLink> Links;
        if(O.A==0)Links={{5,0,6,0,21},{2,0,1,0,32},{3,0,1,1,31},{4,0,1,2,30},{6,0,1,3,31}};
        else if(O.A==1)Links={{3,0,6,0,21},{5,0,7,0,21},{5,1,8,0,20},{2,0,1,0,32},
            {6,0,1,1,31},{4,0,1,2,30},{7,0,1,3,31},{8,0,1,4,32}};
        else Links={{2,0,6,0,22},{4,0,7,0,22},{5,0,8,0,22},{5,1,9,0,20},{6,0,1,0,32},
            {3,0,1,1,31},{7,0,1,2,30},{8,0,1,3,31},{9,0,1,4,32}};
        for(auto Link:Links)
        {
            FShopOrder P; P.Op=Op::Connect; P.Revision=Copy.Revision;
            P.A=Base+Link.From; P.B=Base+Link.To; P.In=Link.In; P.Out=Link.Out;
            auto Start=Copy.Find(P.A)->Port(true,P.Out,true), End=Copy.Find(P.B)->Port(false,P.In,true);
            int Bend=Link.Bend;
            for(int Col=Start.X;Col<=Bend;++Col)P.Path.Add({Col,Start.Y});
            for(int Y=Start.Y;Y!=End.Y;){Y+=Y<End.Y?1:-1;P.Path.Add({Bend,Y});}
            for(int Col=Bend+1;Col<=End.X;++Col)P.Path.Add({Col,End.Y});
            FString Err=Copy.Edit(P);
            if(!Err.IsEmpty())return Err;
        }
        *this=MoveTemp(Copy);
        return {};
    }
    if(O.Op==Op::Place)
    {
        if(O.A<0 || O.A>=8 || O.B<0 || O.B>3 || !Inside(O.Point))return Invalid;
        FShopMachine New; New.Origin=O.Point; New.Kind=O.A; New.Rotation=O.B;
        if(!Fits(New))return TEXT("设备占地冲突");
        if(!Pay(Stock,Devices[New.Kind].Price))return TEXT("建设资源不足");
        if(New.Kind>=Light)New.Dest.Init(-1,4);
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
        if(!Belts.RemoveAll([&](const auto& E){return E.Id==O.A;}))return Invalid;
    }
    else if(!M)return Invalid;
    else if(O.Op==Op::Connect)
    {
        auto* N=Machines.FindByPredicate([&](const auto& V){return V.Id==O.B;});
        int Item=M->Product();
        if(!N || N==M || Item<0 || Item>=10 || O.Out<0 || O.Out>=2 || O.In<0 || O.In>=N->Inputs()
            || O.Path.IsEmpty() || O.Path.Num()>Width*Height)return Invalid;
        if(N->Kind==Enhancer ? Item>3 || (N->Source>=0 && N->Source!=Item) : Recipes[N->Product()].Needs[O.In]!=Item)
            return TEXT("部件不匹配，请检查入口配方");
        for(const auto& E:Belts)
            if((E.From==M->Id && E.Out==O.Out)||(E.To==N->Id && E.In==O.In))return TEXT("该端口已连接");
        if(O.Path[0]!=M->Port(true,O.Out,true)||O.Path.Last()!=N->Port(false,O.In,true))return Invalid;
        auto Err=CheckPath(O.Path);
        if(!Err.IsEmpty())return Err;
        auto& E=Belts.AddDefaulted_GetRef();
        E.Id=++Serial; E.From=M->Id; E.To=N->Id; E.Out=O.Out; E.In=O.In;
        E.Item=Item; E.Cells=O.Path; E.Cargo.Init(0,E.Cells.Num());
        if(N->Kind==Enhancer)N->Source=Item;
    }
    else if(O.Op==Op::Power)M->On=!M->On;
    else if(O.Op==Op::Upgrade)
    {
        if(M->Level>=2 || !Pay(Stock,Upgrades[M->Level]))return TEXT("已满级或资源不足");
        ++M->Level;
    }
    else if(O.Op==Op::ExitRoute && M->Dest.IsValidIndex(O.B))
    {
        auto& D=M->Dest[O.B]; D=D==3?-2:D+1;
    }
    else if(O.Op==Op::Move || O.Op==Op::Rotate)
    {
        auto Copy=*this;
        auto& Next=Copy.Machines[M-Machines.GetData()];
        if(O.Op==Op::Move)Next.Origin=O.Point;
        else Next.Rotation=(Next.Rotation+(O.B<0?3:1))%4;
        auto Attached=[&](const auto& E){return E.From==O.A || E.To==O.A;};
        Copy.Belts.RemoveAll(Attached);
        if(!Inside(Next.Origin)||!Copy.Fits(Next))return TEXT("设备占地冲突");
        for(auto E:Belts)if(Attached(E))
        {
            if(!Reroute(Copy,E))return TEXT("无法保留带上货物或自动绕线，请调整位置");
            Copy.Belts.Add(MoveTemp(E));
        }
        *this=MoveTemp(Copy);
    }
    else if(O.Op==Op::Remove || (O.Op==Op::Weapon && M->Kind==Enhancer && (M->Source==3 || M->Source<0)))
    {
        if(Loss(O)!=O.Consent)return TEXT("在途货物变化，请重新确认");
        if(M->Work || M->Ready)Stock+=Investment(M->Product());
        Belts.RemoveAll([&](const auto& E){return E.From==O.A || (O.Op==Op::Remove && E.To==O.A);});
        if(O.Op==Op::Remove)
        {
            Stock+=Devices[M->Kind].Price;
            for(int I=0;I<M->Level;++I)Stock+=Upgrades[I];
            Machines.RemoveAll([&](const auto& N){return N.Id==O.A;});
        }
        else { M->Weapon=M->Weapon==9?7:M->Weapon+1; M->Ready=false; M->Work=0; }
    }
    else return Invalid;
    for(auto& N:Machines)if(N.Kind==Enhancer && !N.Work && !N.Ready &&
        !Belts.ContainsByPredicate([&](const auto& E){return E.From==N.Id || E.To==N.Id;}))N.Source=-1;
    ++Revision;
    return {};
}


FString FJTSWorkshopHistory::Apply(FJTSWorkshop& Live,const FShopOrder& Order)
{
    auto Previous=Live;
    FString Error=Live.Edit(Order);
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
            if(Counts.IsEmpty())Counts.SetNumZeroed(10);
            ++Counts[B.Item];
        }
    }
    return Counts;
}

FString FJTSWorkshopHistory::Undo(FJTSWorkshop& Live,int Expected,const TArray<int32>& Consent)
{
    if(Steps.IsEmpty() || Expected!=Revision || Revision!=Live.Revision)return TEXT("没有可撤销的操作或其他玩家已修改布局");
    if(Loss(Live)!=Consent)return TEXT("在途货物变化，请重新确认");
    auto Previous=Steps.Last();
    for(auto& B:Previous.Belts)
    {
        auto* Current=Live.Belts.FindByPredicate([&](const auto& E){return E.Id==B.Id;});
        if(Current && !JTSShop::Transfer(Current->Cargo,B.Cargo))return TEXT("原路线放不下当前货物");
    }
    auto Stock=Live.Stock;
    auto Value=[](const FShopMachine& M)
    {
        auto Sum=JTSShop::Devices[M.Kind].Price;
        for(int I=0;I<M.Level;++I)Sum+=JTSShop::Upgrades[I];
        if(M.Work || M.Ready)Sum+=JTSShop::Investment(M.Product());
        return Sum;
    };
    for(auto& M:Live.Machines)Stock+=Value(M);
    for(auto& M:Previous.Machines)
    {
        if(auto* Current=Live.Find(M.Id))
        {
            M.Cursor=Current->Cursor;
            bool Compatible=M.Product()==Current->Product();
            M.Work=Compatible?Current->Work:0;
            M.Ready=Compatible && Current->Ready;
        }
        Stock-=Value(M);
    }
    if(Stock.X<0 || Stock.Y<0)return TEXT("库存不足，无法恢复已拆除的设备");
    Steps.Pop();
    Live.Stock=Stock;
    Live.Machines=MoveTemp(Previous.Machines);
    Live.Belts=MoveTemp(Previous.Belts);
    Revision=++Live.Revision;
    return {};
}

void FJTSWorkshop::Advance(float Seconds,TFunctionRef<bool(int,int)> Emit)
{
    using namespace JTSShop;
    if(Machines.IsEmpty())return;
    Remainder+=Seconds;
    while(Remainder+1.e-6f>=.05f)
    {
        Remainder-=.05f;
        if(++Phase==9)
        {
            Phase=0;
            for(auto& M:Machines)if(M.On && M.Ready && M.Kind>=Light)
                for(int K=0;K<4;++K)
                {
                    int I=(K+M.Cursor)%4;
                    if(M.Dest[I]==-2)continue;
                    if(Emit(M.Kind-Light,M.Dest[I])){++Produced[M.Kind-Light]; M.Ready=false; M.Cursor=(I+1)%4;}
                    break;
                }
            for(auto& E:Belts)
                for(int I=E.Cargo.Num()-1;I>0;--I)
                    if(!E.Cargo[I] && E.Cargo[I-1])Swap(E.Cargo[I],E.Cargo[I-1]);
            for(auto& M:Machines)if(M.On && M.Ready && M.Kind<Light)
                for(int K=0;K<2;++K)
                {
                    int I=(M.Cursor+K)%2;
                    auto* E=Belts.FindByPredicate([&](const auto& B){return B.From==M.Id && B.Out==I;});
                    if(!E || E->Cargo[0])continue;
                    E->Cargo[0]=1; M.Ready=false; M.Cursor=1-I; break;
                }
        }
        for(auto& M:Machines)
        {
            if(!M.On || M.Ready || M.Product()<0)continue;
            const auto& R=Recipes[M.Product()];
            if(!M.Work)
            {
                TArray<FShopBelt*,TInlineAllocator<5>> Loaded;
                for(auto& E:Belts)if(E.To==M.Id && E.Cargo.Last() && R.Needs[E.In]==E.Item)Loaded.Add(&E);
                if(Loaded.Num()!=R.Needs.Num() || !Pay(Stock,R.Fee))continue;
                for(auto* E:Loaded)E->Cargo.Last()=0;
            }
            constexpr int Speed[]={4,6,9};
            M.Work+=Speed[M.Level];
            if(M.Work>=80*R.Seconds){M.Work=0;M.Ready=true;}
        }
    }
}
