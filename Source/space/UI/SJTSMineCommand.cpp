#include "space/UI/SJTSMineCommand.h"
#include "space/Planets/Mars/JTSMineTerminal.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"

namespace MineVisor
{
    using V=FVector2D;
    using C=FLinearColor;
    const C Ink(.002f,.009f,.018f,.94f), Steel(.025f,.065f,.102f,.96f), Ice(.78f,.92f,1),
        Soft(.34f,.55f,.66f), Blue(.035f,.55f,1), Teal(.12f,1,.77f), Red(1,.074f,.065f), Gold(1,.57f,.11f);
    float Scale(const FGeometry& G){return FMath::Max(.01f,float(FMath::Min(G.GetLocalSize().X/1600.,G.GetLocalSize().Y/900.)));}
    V Point(const FGeometry& G,const FPointerEvent& E){return G.AbsoluteToLocal(E.GetScreenSpacePosition())/Scale(G);}
    bool Ready(const FJTSMineUnit& B){return B.Wait<=0 && !B.Repair && B.HP>0;}
    struct FGroup
    {
        FVector Center=FVector::ZeroVector;
        FIntVector Counts=FIntVector::ZeroValue;
        TArray<int32,TInlineAllocator<4>> Members;
        bool Friendly=false;
        int32 Count() const {return Counts.X+Counts.Y+Counts.Z;}
    };
    struct FGlass
    {
        const FGeometry& G;
        FSlateWindowElementList& List;
        int32 Base;
        FPaintGeometry Geo(V P,V Size) const
        {
            return G.ToPaintGeometry(FVector2f(Size),FSlateLayoutTransform(Scale(G),FVector2f(P*Scale(G))));
        }
        void Box(V P,V Size,C Color,int32 Z=1) const
        {
            FSlateDrawElement::MakeBox(List,Base+Z,Geo(P,Size),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Color);
        }
        void Line(V A,V B,C Color,float Width=1,int32 Z=0) const
        {
            FSlateDrawElement::MakeLines(List,Base+Z,Geo({0,0},V(G.GetLocalSize())/Scale(G)),
                TArray<FVector2f>{FVector2f(A),FVector2f(B)},ESlateDrawEffect::None,Color,true,Width);
        }
        void Text(V P,const FString& S,int32 Size,C Color,int32 Z=6) const
        {
            FSlateDrawElement::MakeText(List,Base+Z,Geo(P,{800,100}),S,
                FCoreStyle::GetDefaultFontStyle("Bold",Size),ESlateDrawEffect::None,Color);
        }
        // Labels sit above the projected chassis. A narrow outline keeps them
        // readable over work lights without occluding the surrounding deck.
        void Label(V P,const FString& S,int32 Size,C Color,int32 Z=6) const
        {
            auto Font=FCoreStyle::GetDefaultFontStyle("Bold",Size);
            Font.OutlineSettings.OutlineSize=1;
            Font.OutlineSettings.OutlineColor=C(.001f,.006f,.012f,.95f);
            FSlateDrawElement::MakeText(List,Base+Z,Geo(P,{480,48}),S,Font,ESlateDrawEffect::None,Color);
        }
        void Head(V P,int32 Tier,C Color,double K=1,int32 Z=3) const
        {
            auto Plate=[&](double X,double Y,double W,double H,C Tint,int32 Depth)
                {Box(P+V(X,Y)*K,V(W,H)*K,Tint,Z+Depth);};
            const double W=9+2*Tier;
            Plate(-W,-8,W*2,15,Color*.62f,0);
            Plate(-W+2,-10,W*2-4,3,Color,0);
            Plate(-W+2,-5,W*2-4,8,Ink,1);
            Plate(-5,5,10,5,Color,1);
            if(Tier==0)Plate(-3,-4,6,6,Ice,2);
            else if(Tier==1)
            {
                for(int Side:{-1,1})
                {
                    Plate(Side*12-1,-13,2,14,Color,1);
                    Plate(Side*5-3,-3,6,4,Ice,2);
                }
            }
            else
            {
                Plate(-8,-2,16,3,Ice,2);
                for(int Side:{-1,1})Plate(Side*15-2,-6,5,14,Color,1);
            }
        }
    };
}

void SJTSMineCommand::Construct(const FArguments& Args)
{
    Session=Args._Session;
    SetCanTick(false);
    ForceVolatile(true);
}
SJTSMineCommand::FHotspot SJTSMineCommand::Hit(FVector2D P) const
{
    for(int32 I=Spots.Num()-1;I>=0;--I)if(Spots[I].Bounds.IsInsideOrOn(P))return Spots[I];
    return {FBox2D(ForceInit)};
}
void SJTSMineCommand::Close()
{
    if(auto* T=Session.Get()){FShopOrder Order;Order.Op=EShopOp::Close;T->Submit(Order);}
}
FReply SJTSMineCommand::OnKeyDown(const FGeometry&,const FKeyEvent& E)
{
    if(E.GetKey()==EKeys::Escape || E.GetKey()==EKeys::E)Close();
    else if(E.GetKey()==EKeys::Home && Session.IsValid())Session->ZoomAt(FVector2D::ZeroVector,-10);
    else if(E.GetKey()==EKeys::A && E.IsControlDown() && Session.IsValid())
    {
        Chosen.Reset();
        for(int32 I=0;I<Session->Team.Num();++I)if(MineVisor::Ready(Session->Team[I]))Chosen.Add(I);
    }
    return FReply::Handled();
}
FReply SJTSMineCommand::OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)
{
    if(E.GetEffectingButton()==EKeys::MiddleMouseButton && !Pressed)
    {
        Cursor=MineVisor::Point(G,E);
        Panning=true;
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    if(Panning)return FReply::Handled();
    if(E.GetEffectingButton()==EKeys::RightMouseButton){Chosen.Reset();Pressed=false;return FReply::Handled().ReleaseMouseCapture();}
    if(E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Handled();
    Start=Cursor=MineVisor::Point(G,E);
    Additive=E.IsShiftDown();
    DragUnit=Hit(Start).Unit;
    DragMembers.Reset();
    if(DragUnit>=0)
    {
        const auto Group=Hit(Start).Bounds;
        for(const auto& S:Spots)
            if(S.Unit>=0 && S.Bounds.Min==Group.Min && S.Bounds.Max==Group.Max)DragMembers.AddUnique(S.Unit);
    }
    Pressed=true;
    return FReply::Handled().CaptureMouse(SharedThis(this));
}
FReply SJTSMineCommand::OnMouseWheel(const FGeometry& G,const FPointerEvent& E)
{
    if(Session.IsValid() && !Pressed)
    {
        Cursor=MineVisor::Point(G,E);
        const FVector2D UV=G.AbsoluteToLocal(E.GetScreenSpacePosition())/FVector2D(G.GetLocalSize());
        Session->ZoomAt({2*UV.X-1,1-2*UV.Y},E.GetWheelDelta());
    }
    return FReply::Handled();
}
FReply SJTSMineCommand::OnMouseMove(const FGeometry& G,const FPointerEvent& E)
{
    const FVector2D At=MineVisor::Point(G,E);
    if(Panning && Session.IsValid())
    {
        const FVector2D Delta=(At-Cursor)*MineVisor::Scale(G)/FVector2D(G.GetLocalSize());
        Session->LensOffset+=FVector2D(-2*Delta.X,2*Delta.Y);
        Session->ZoomAt(FVector2D::ZeroVector,0);
    }
    Cursor=At;
    return FReply::Handled();
}
FReply SJTSMineCommand::OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)
{
    using namespace MineVisor;
    auto* T=Session.Get();
    if(Panning && E.GetEffectingButton()==EKeys::MiddleMouseButton)
    {
        Panning=false;
        return FReply::Handled().ReleaseMouseCapture();
    }
    if(!Pressed || !T || E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Handled();
    Pressed=false;
    Cursor=Point(G,E);
    auto End=Hit(Cursor);
    if(End.Unit>=0 && DragUnit>=0 && V::Distance(Cursor,Start)>5)
        for(const auto& S:Spots)if(S.District>=-1 && S.Bounds.IsInsideOrOn(Cursor)){End=S;break;}
    const bool Drag=V::Distance(Cursor,Start)>5;
    if(End.District==-3 && !Drag){Close();return FReply::Handled().ReleaseMouseCapture();}
    auto Available=[&](int32 I){return T->Team.IsValidIndex(I) && Ready(T->Team[I]);};
    Chosen.RemoveAll([&](int32 I){return !Available(I);});
    if(Drag && DragUnit>=0 && Available(DragUnit) && !Chosen.Contains(DragUnit))
    {
        if(!Additive)Chosen.Reset();
        for(int32 I:DragMembers)if(Available(I))Chosen.AddUnique(I);
    }
    if(End.District>=-1 && !Chosen.IsEmpty() && (!Drag || DragUnit>=0))
    {
        T->Deploy(Chosen,End.District,End.Stage);
        NoticeUntil=FPlatformTime::Seconds()+2.;
        Chosen.Reset();
    }
    else if(Drag)
    {
        const FBox2D Area(Start.ComponentMin(Cursor),Start.ComponentMax(Cursor));
        if(!Additive)Chosen.Reset();
        for(const auto& Spot:Spots)
            if(Available(Spot.Unit) && Area.IsInsideOrOn(Spot.Bounds.GetCenter()))Chosen.AddUnique(Spot.Unit);
    }
    else if(Available(End.Unit))
    {
        if(!Additive)Chosen.Reset();
        if(!DragMembers.Contains(End.Unit))DragMembers={End.Unit};
        const bool Remove=Chosen.Contains(End.Unit);
        for(int32 I:DragMembers)
            if(Remove)Chosen.Remove(I);
            else if(Available(I))Chosen.AddUnique(I);
    }
    else if(!Additive)Chosen.Reset();
    return FReply::Handled().ReleaseMouseCapture();
}

int32 SJTSMineCommand::OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& List,
    int32 Layer,const FWidgetStyle&,bool) const
{
    using namespace MineVisor;
    Spots.Reset();
    const auto* T=Session.Get();
    const auto* Mine=T && IsValid(T->Station)?T->Station->Mine.Get():nullptr;
    const auto* PC=T?Cast<APlayerController>(T->GetOwner()):nullptr;
    if(!Mine || !PC)return Layer;
    int32 Width=0,Height=0;
    PC->GetViewportSize(Width,Height);
    if(!Width || !Height)return Layer;
    const V Size=V(G.GetLocalSize())/Scale(G);
    const double W=Size.X,H=Size.Y;
    const FGlass Draw{G,List,Layer};
    auto Project=[&](FVector World)
    {
        V Pixel;
        return PC->ProjectWorldLocationToScreen(World,Pixel,true)?Pixel*Size/V(Width,Height):V(-500,-500);
    };
    auto Spot=[&](V At,V Extent,int32 Unit,int32 District=-2,int32 Stage=-1)
    {
        const auto& New=Spots.Add_GetRef({FBox2D(At,At+Extent),Unit,District,Stage});
        return New.Bounds.IsInsideOrOn(Cursor);
    };
    int32 InBay=0,Active=0,EnemyCount=0;
    for(const auto& B:T->Team)InBay+=B.Bay!=EJTSMineBay::Field;
    for(int32 I:Chosen)Active+=T->Team.IsValidIndex(I) && Ready(T->Team[I]);
    for(uint8 Alive:T->GuardAlive)EnemyCount+=Alive;
    const bool Targeting=Active || (Pressed && DragUnit>=0);
    const double Dock=H-(T->Team.Num()>18?164:103);
    Draw.Box({0,0},Size,C(.002f,.025f,.044f,.13f),0);
    Draw.Box({0,0},{W,58},Ink);
    Draw.Box({0,56},{W,2},Steel,2);
    Draw.Box({26,18},{4,23},Teal,2);
    Draw.Text({43,13},TEXT("N  /  复垦区    ·    全景指挥"),18,Ice);
    Draw.Text({340,20},TEXT("NOCTIS     /     LIVE"),11,Teal);
    Draw.Text({W-685,16},FString::Printf(TEXT("基地   %02d       在外   %02d       固定守军   %03d"),InBay,T->Team.Num()-InBay,EnemyCount),14,Ice);
    Draw.Text({W-164,16},TEXT("退出    [ ESC ]"),14,Spot({W-182,0},{182,58},-1,-3)?Teal:Soft);
    for(int32 Side:{-1,1})
    {
        const double X=Side<0?9:W-9;
        for(int32 K=0;K<=32;++K)
            Draw.Line({X,74+(Dock-90)*K/32},{X-Side*(K%4?3:8),74+(Dock-90)*K/32},K==16?Teal:Soft);
    }
    if(T->Magnification>1.01f)
        Draw.Text({525,18},FString::Printf(TEXT("%.1f×    中键平移    Home 全景"),T->Magnification),12,Soft);
    const C Ruby(1,.19f,.14f),Cyan(.15f,.78f,1);
    const FVector Up=Mine->GetActorUpVector();
    TArray<FGroup> Groups;
    TArray<FBox2D> Occupied;
    TArray<V> Anchors;
    Anchors.Init(V(0,DBL_MAX),Mine->Sectors.Num());
    TArray<FIntVector> Rosters;
    Rosters.Init(FIntVector::ZeroValue,Mine->Sectors.Num());
    for(const auto& Pair:T->Contacts)
    {
        const auto& Contact=Pair.Value;
        const bool Friendly=Contact.Unit>=0;
        const FVector Pos=Contact.Body.IsValid()?Contact.Body->GetActorLocation():Contact.Point;
        const V Pixel=Project(Pos);
        const double Gap=(1.1+.65*Contact.Tier)*T->Magnification;
        if(Pixel.X>=0 && Pixel.X<=W && Pixel.Y>=58 && Pixel.Y<=Dock)
            Occupied.Emplace(Pixel-V(Gap,Gap),Pixel+V(Gap,Gap*.6));
        if(Mine->Guards.IsValidIndex(Contact.Guard))
        {
            const auto& Guard=Mine->Guards[Contact.Guard];
            // Do not count an advancing guard twice. A guard leaving formation
            // gets its own overhead tracking just like a patrol.
            if(Rosters.IsValidIndex(Guard.Sector) && Contact.Point.Equals(Guard.Point,45.) &&
                (!Contact.Body.IsValid() || Contact.Body->GetVelocity().SizeSquared()<25.))
            {
                ++Rosters[Guard.Sector][Contact.Tier];
                if(Pixel.Y<Anchors[Guard.Sector].Y)Anchors[Guard.Sector]=Pixel;
                continue;
            }
        }
        FGroup* Joined=nullptr;
        for(auto& Group:Groups)
        {
            if(Group.Friendly!=Friendly)continue;
            const FVector Delta=Pos-Group.Center;
            if(FMath::Abs(Delta.Dot(Up))>140 || Delta.SizeSquared()>FMath::Square(440.))continue;
            if(V::DistSquared(Project(Pos),Project(Group.Center))>FMath::Square(23.))continue;
            Joined=&Group;
            break;
        }
        if(!Joined)Joined=&Groups.AddDefaulted_GetRef();
        Joined->Friendly=Friendly;
        Joined->Counts[Contact.Tier]++;
        Joined->Center+=(Pos-Joined->Center)/Joined->Count();
        if(Friendly)Joined->Members.Add(Contact.Unit);
    }
    const TCHAR* Names[]={TEXT("深脉采矿场"),TEXT("冷热调温站"),TEXT("双炉精炼厂"),TEXT("机件装配厂")};
    auto Lineup=[](const FIntVector& R)
    {
        return FString::Printf(TEXT("轻 %d   中 %d   重 %d"),R.X,R.Y,R.Z);
    };
    auto Place=[&](V P,V Extent,bool Follow=false)
    {
        // At melee range, prefer a small horizontal adjustment over stacking
        // one team's count several rows above the other team's robot.
        const double X=FMath::Clamp(P.X,8.,W-Extent.X-8.);
        V At(X,FMath::Clamp(P.Y,61.,Dock-Extent.Y-3.));
        double Best=DBL_MAX;
        for(int32 Row=0;Row<=5;++Row)
        {
            const double Y=P.Y-Row*(Extent.Y+1);
            if(Y<60 || Y+Extent.Y>Dock)continue;
            const int32 Steps=Follow?4:0;
            for(int32 I=-Steps;I<=Steps;++I)
            {
                const V Candidate(X+I*14,Y);
                const double Score=V::DistSquared(Candidate,P);
                if(Candidate.X<8 || Candidate.X+Extent.X>W-8 || Score>=Best)continue;
                const FBox2D Bounds(Candidate,Candidate+Extent);
                if(Occupied.ContainsByPredicate([&](const auto& Other){return Bounds.Intersect(Other);}))continue;
                Best=Score;
                At=Candidate;
            }
            if(Best<=FMath::Square((Row+1)*(Extent.Y+1)))break;
        }
        Occupied.Emplace(At,At+Extent);
        return At;
    };
    for(int32 I=0;I<Mine->Sectors.Num();++I)
    {
        const auto& Sector=Mine->Sectors[I];
        const V P=Project(Sector.Center);
        if(P.X<0 || P.X>W || P.Y<60 || P.Y>Dock)continue;
        const FString Code=Sector.Code.ToString();
        const int32 D=FString(TEXT("ABCD")).Find(Code.Left(1));
        const bool Factory=D>=0 && Code.Len()==1;
        const bool Station=D>=0 && Code.Len()==2 && Code[1]>='1' && Code[1]<='5';
        const bool Base=Code==TEXT("H");
        auto R=Rosters[I];
        if(Factory)
            for(int32 J:Sector.Neighbours)
                if(Mine->Sectors.IsValidIndex(J) && Mine->Sectors[J].Code.ToString().StartsWith(Code+TEXT("_G")))R+=Rosters[J];
        const int32 N=R.X+R.Y+R.Z;
        const bool Held=Factory && T->Sites.IsValidIndex(D) && T->Sites[D].Held();
        const int32 Stage=Station?Code[1]-'1':-1;
        if(!Factory && !Base && !Station)
        {
            if(!N || Code.Contains(TEXT("_G")))continue;
            const V Pivot=N==1?Anchors[I]:P;
            const bool Hover=V::Distance(Pivot,Cursor)<18;
            if(!Hover && N==1 && T->Magnification<2.5f)
            {
                // Quiet lone posts have a small beacon. Moving units always carry a count.
                const V Dot=Pivot-V(0,6);
                Draw.Box(Dot-V(2,2),{4,4},Ink);
                Draw.Box(Dot-V(1,1),{2,2},Ruby,2);
                continue;
            }
            const bool Detail=Hover || (T->Magnification>=2.5f && N>1);
            const V Extent=Detail?V(96,17):V(10,14);
            const V At=Place(V(Pivot.X-Extent.X*.5,Anchors[I].Y-4*T->Magnification-Extent.Y-3),Extent);
            Draw.Label(At,Detail?Lineup(R):FString::FromInt(N),Detail?10:9,Ruby);
            continue;
        }
        // Keep the entire firing line visible even when zoomed into a post.
        const double Lift=FMath::Max(9.,FMath::Max(P.Y-Anchors[I].Y,0.)+4*T->Magnification+3);
        const bool Close=Station && T->Magnification>=2.5f && N;
        const V Extent=Factory?V(143,43):Base?V(95,24):V(45,18);
        V At=P-V(Extent.X*.5,Extent.Y+Lift);
        if(At.Y<(Close?81:61))At.Y=P.Y+Lift+(Close?18:0);
        At.X=FMath::Clamp(At.X,8.,W-Extent.X-12.);
        if(Close)At=N==1?Place(At-V(0,18),{45,36})+V(0,18):Place(At-V(22,18),{100,36})+V(22,18);
        const bool Hot=Spot(At-V(4,2),Extent+V(8,4),-1,Base?-1:D,Stage);
        const double Radius=FMath::Clamp(V::Distance(P,Project(Sector.Center+Mine->GetActorRightVector()*Sector.Radius)),16.,150.);
        const bool Aim=Spot(P-V(Radius,Radius),V(Radius,Radius)*2,-1,Base?-1:D,Stage) || Hot;
        const C Tint=Aim && Targeting?Gold:Base || Held?Cyan:N?Ruby:Teal;
        Occupied.Emplace(At,At+Extent);
        if(Base)
        {
            Draw.Label(At,FString::Printf(TEXT("H  机库  %02d"),InBay),14,Tint);
            continue;
        }
        if(Factory)
        {
            Draw.Label(At,Code+TEXT("  ")+Names[D],13,Aim?Gold:Ice);
            Draw.Label(At+V(117,0),FString::FromInt(N),14,Tint);
            Draw.Label(At+V(12,22),Held?TEXT("我方控制"):N?Lineup(R):TEXT("中继待接管"),11,Tint);
        }
        else
        {
            Draw.Label(At,Code,11,Aim?Gold:Ice);
            Draw.Label(At+V(25,0),FString::FromInt(N),11,Tint);
            if((Aim || Close) && N)
            {
                if(N==1)Draw.Label(At+V(1,-18),R.Z?TEXT("重型"):R.Y?TEXT("中型"):TEXT("轻型"),10,Ruby);
                else Draw.Label(At-V(22,17),Lineup(R),10,Ruby);
            }
        }
        int32 Incoming=0;
        for(const auto& B:T->Team)
            if(B.Target==D && B.TargetStage==Stage && !B.Repair && !B.Returning)++Incoming;
        if(Incoming)Draw.Label(At+V(Extent.X+1,0),FString::Printf(TEXT("+%d"),Incoming),11,Cyan);
    }
    for(const auto& Group:Groups)
    {
        const V P=Project(Group.Center);
        if(P.X<0 || P.X>W || P.Y<62 || P.Y>Dock)continue;
        const bool Selected=Group.Members.ContainsByPredicate([&](int32 I){return Chosen.Contains(I);});
        const C Tint=Selected?Gold:Group.Friendly?Cyan:Ruby;
        const int32 Count=Group.Count();
        const V Head=Project(Group.Center+Up*175);
        const bool Mixed=Count>1 && FMath::Max3(Group.Counts.X,Group.Counts.Y,Group.Counts.Z)!=Count;
        const bool Detail=Mixed && (V::Distance(Cursor,P)<24 || T->Magnification>2.5f);
        const V Extent(Detail?98:32,18);
        const double Clearance=(Group.Counts.Z?3.4:2.6)*T->Magnification;
        const V At=Place(V(P.X-Extent.X*.5,FMath::Min(P.Y-Clearance,Head.Y)-21),Extent,true);
        if(Detail)Draw.Label(At,Lineup(Group.Counts),10,Tint,10);
        else
        {
            if(!Mixed)
            {
                Draw.Head(At+V(8,10),Group.Counts.Z?2:Group.Counts.Y?1:0,Ink,.64f,7);
                Draw.Head(At+V(8,10),Group.Counts.Z?2:Group.Counts.Y?1:0,Tint,.52f,8);
            }
            Draw.Label(At+V(Mixed?11:18,0),FString::FromInt(Count),11,Tint,11);
            if(Mixed)Draw.Box(At+V(8,18),{15,2},Tint,10);
        }
        // Every member stays independently selectable from the bottom roster.
        for(int32 Id:Group.Members)
        {
            Spot(At,Extent,Id);
            Spot(P-V(9,7),{18,14},Id);
        }
    }
    Draw.Box({0,Dock},{W,H-Dock},Ink);
    Draw.Box({0,Dock},{W,2},Steel,2);
    Draw.Text({26,Dock+7},FString::Printf(TEXT("我方机队    %02d / %02d       已选   %02d"),T->Team.Num(),T->Capacity,Active),12,Teal);
    Draw.Text({W-695,Dock+7},TEXT("滚轮缩放    框选 / Shift 加选    拖到据点或点击派遣    右键清空    Ctrl+A 全选"),11,Soft);
    if(NoticeUntil>FPlatformTime::Seconds())Draw.Text({W*.41f,Dock+7},T->Notice,12,Gold);
    if(T->Team.IsEmpty())Draw.Text({26,Dock+47},TEXT("机库待命    /    在机器人工厂组装首台机体"),15,Soft);
    for(int32 I=0;I<T->Team.Num();++I)
    {
        const auto& B=T->Team[I];
        const V At(25+86*(I%18),Dock+33+61*(I/18));
        const bool Hot=Spot(At,{81,56},I);
        const bool Selected=Chosen.Contains(I) && Ready(B);
        const C Tint=!Ready(B)?Soft:Selected?Gold:Blue;
        Draw.Box(At,{81,56},Selected?C(.19f,.105f,.035f):Hot?C(.04f,.18f,.26f):Steel,2);
        Draw.Head(At+V(20,24),B.Model,Tint,.96f);
        Draw.Text(At+V(41,3),FString::Printf(TEXT("%02d"),I+1),12,Ice);
        FString Order=B.Target<0?TEXT("H"):FString::Chr('A'+B.Target);
        if(B.TargetStage>=0)Order+=FString::FromInt(B.TargetStage+1);
        Draw.Text(At+V(40,25),!Ready(B)?TEXT("检修"):B.Returning?TEXT("返航"):Order,10,Tint);
        const float Max=Mine->Models.IsValidIndex(B.Model)?Mine->Models[B.Model].MaxHull(B):1;
        Draw.Box(At+V(4,49),{73*FMath::Clamp(B.HP/FMath::Max(1.f,Max),0.f,1.f),3},Tint,3);
        if(Selected)Draw.Box(At,{81,2},Gold,3);
    }
    if(Pressed && V::Distance(Start,Cursor)>5)
    {
        if(DragUnit>=0 && T->Team.IsValidIndex(DragUnit))
        {
            Draw.Line(Start,Cursor,Gold,1.5f,15);
            Draw.Head(Cursor+V(15,-15),T->Team[DragUnit].Model,Gold,1,16);
            if(Active>1 && Chosen.Contains(DragUnit))Draw.Text(Cursor+V(34,-27),FString::FromInt(Active),14,Gold,16);
        }
        else
        {
            V A=Start.ComponentMin(Cursor),B=Start.ComponentMax(Cursor);
            Draw.Box(A,B-A,C(.04f,.65f,1,.14f),15);
            for(auto X:{A.X,B.X})Draw.Line({X,A.Y},{X,B.Y},Teal,1,16);
            for(auto Y:{A.Y,B.Y})Draw.Line({A.X,Y},{B.X,Y},Teal,1,16);
        }
    }
    return Layer+19;
}
