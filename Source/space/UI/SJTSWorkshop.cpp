#include "space/UI/SJTSWorkshop.h"
#include "space/UI/JTSWorkshopScene.h"
#include "space/Planets/Mars/JTSMineTerminal.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Algo/Reverse.h"
#include "Algo/Count.h"

namespace WorkshopView
{
    using V=FVector2D;
    using Color=FLinearColor;
    const Color Ink(.006f,.013f,.025f),Panel(.019f,.042f,.065f),Edge(.055f,.105f,.146f),White(.85f,.93f,1),
        Muted(.42f,.59f,.68f),Mint(.13f,.92f,.72f),Gold(1,.59f,.16f),Red(1,.22f,.19f);
    const V View(207,42),Extent(1218,756),GridOrigin(228,63);
    constexpr int Cell=21;
    float Scale(const FGeometry& G){return FMath::Max(.01f,float(FMath::Min(G.GetLocalSize().X/1440.,G.GetLocalSize().Y/800.)));}
    V Offset(const FGeometry& G){return (V(G.GetLocalSize())-V(1440,800)*Scale(G))*.5;}
    V Mouse(const FGeometry& G,const FPointerEvent& E){return (G.AbsoluteToLocal(E.GetScreenSpacePosition())-Offset(G))/Scale(G);}
    bool Affordable(const FJTSWorkshop& Shop,int Kind)
    {
        auto Fee=JTSShop::Devices[Kind].Price;
        return Shop.Stock.X>=Fee.X && Shop.Stock.Y>=Fee.Y;
    }
    FString DestinationLabel(int Site)
    {
        if(Site<-2 || Site>=4)return FString();
        FString Name=JTSShop::Destinations[Site+2];
        if(Site<0)return Name;
        int32 Space;
        if(Name.FindChar(TEXT(' '),Space))Name.RightChopInline(Space+1);
        return FString::Printf(TEXT("N%d %s"),Site+1,*Name);
    }
    Color Tint(int K)
    {
        const Color Palette[]={Gold,{.23f,.74f,1},{.52f,.46f,1},{1,.29f,.18f},{.77f,.42f,1},Mint,{.21f,.72f,.89f},Gold};
        return Palette[K];
    }
}

struct FWorkshopCanvas
{
    using V=FVector2D;
    const FGeometry& G;
    FSlateWindowElementList& List;
    int Layer;
    float S;
    V Offset;
    FPaintGeometry Geo(V P,V Size) const
    {
        return G.ToPaintGeometry(FVector2f(Size),FSlateLayoutTransform(S,FVector2f(Offset+P*S)));
    }
    void Feed(V P,V Size,const FSlateBrush& Brush) const
    {
        FSlateDrawElement::MakeBox(List,Layer,Geo(P,Size),&Brush,ESlateDrawEffect::NoBlending,FLinearColor::White);
    }
    void Box(V P,V Size,FLinearColor Color) const
    {
        FSlateDrawElement::MakeBox(List,Layer,Geo(P,Size),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Color);
    }
    void Text(V P,const FString& Label,int Font=13,FLinearColor Color=FLinearColor::White) const
    {
        FSlateDrawElement::MakeText(List,Layer+1,Geo(P,{800,40}),Label,FCoreStyle::GetDefaultFontStyle("Regular",Font),ESlateDrawEffect::None,Color);
    }
    void Line(V A,V B,FLinearColor Color,float Width=2) const
    {
        FSlateDrawElement::MakeLines(List,Layer,Geo({0,0},{1440,800}),TArray<FVector2f>{FVector2f(A),FVector2f(B)},ESlateDrawEffect::None,Color,true,Width);
    }
};

void SJTSWorkshop::Construct(const FArguments& Args)
{
    Session=Args._Session;
    if(Session.IsValid() && Session->Station && Session->Station->Slot)
        Monitor=MakeShared<FJTSWorkshopScene>();
    ForceVolatile(true);
}
void SJTSWorkshop::ResetTools()
{
    Tool=-1; Selected=Belt=Rotation=0; Moving=Vertical=Reverse=false;
    PaletteDrag=false; PortDrag={-1,-1};
    UndoPending=false;
    Wire={}; Pending={}; Stops.Reset(); Hint.Empty();
}
void SJTSWorkshop::Order(Op Kind,int A,int B)
{
    FShopOrder O;
    O.Op=Kind; O.A=A; O.B=B; O.Point=Hover;
    Send(O);
}
void SJTSWorkshop::Send(FShopOrder O)
{
    if(!Session.IsValid())return;
    auto& Shop=Session->Shop;
    O.Revision=Shop.Revision;
    Hint.Empty();
    if(O.Op==Op::Remove || O.Op==Op::Cut || O.Op==Op::Weapon)
    {
        O.Consent=Shop.Loss(O);
        if(!O.Consent.IsEmpty())
        {
            Pending=O;
            Hint=TEXT("将损失");
            for(int I=0;I<O.Consent.Num();++I)if(O.Consent[I])
                Hint+=FString::Printf(TEXT("  %s ×%d"),JTSShop::Recipes[I].Name,O.Consent[I]);
            return;
        }
    }
    Session->Submit(O);
}
void SJTSWorkshop::Undo()
{
    ResetTools();
    if(Session->UndoLoss.IsEmpty())Session->Undo(Session->Shop.Revision,Session->UndoLoss);
    else
    {
        UndoPending=true;
        Pending.Revision=Session->Shop.Revision;
        Pending.Consent=Session->UndoLoss;
        Hint=TEXT("撤销将损失");
        for(int I=0;I<Pending.Consent.Num();++I)if(Pending.Consent[I])
            Hint+=FString::Printf(TEXT("  %s ×%d"),JTSShop::Recipes[I].Name,Pending.Consent[I]);
    }
}
void SJTSWorkshop::Confirm()
{
    if(!Pending.Consent.IsEmpty())
    {
        if(UndoPending)Session->Undo(Pending.Revision,Pending.Consent);
        else Session->Submit(Pending);
        ResetTools();
    }
    else if(Wire.A && Wire.B)
    {
        auto Preview=Session->Shop;
        Wire.Revision=Preview.Revision;
        Hint=Preview.Edit(Wire);
        if(Hint.IsEmpty()){Send(Wire);ResetTools();}
    }
}
void SJTSWorkshop::Turn(bool Back)
{
    if(Tool>=0)Rotation=(Rotation+(Back?3:1))%4;
    else if(Selected)Order(Op::Rotate,Selected,Back?-1:1);
}
FReply SJTSWorkshop::OnKeyDown(const FGeometry&,const FKeyEvent& E)
{
    if(!Session.IsValid())return FReply::Unhandled();
    if(E.IsRepeat())return FReply::Handled();
    auto Key=E.GetKey();
    if(Key==EKeys::Escape || Key==EKeys::E)Order(Op::Close);
    else if(Key==EKeys::Enter)Confirm();
    else if(!Pending.Consent.IsEmpty())ResetTools();
    else if(Key==EKeys::Z && E.IsControlDown() && Session->Station && Session->Station->Slot)Undo();
    else if(Key==EKeys::SpaceBar)Turn(E.IsShiftDown());
    else if(Key==EKeys::Delete && (Belt || Selected))Order(Belt?Op::Cut:Op::Remove,Belt?Belt:Selected);
    else if(Key==EKeys::Tab)Vertical=!Vertical;
    else if(Key==EKeys::BackSpace && !Stops.IsEmpty())
    {
        if(Wire.A && Wire.B){if(Reverse){Algo::Reverse(Wire.Path);Wire.A=0;}else Wire.B=0;}
        Wire.Path.SetNum(Stops.Pop());
        Hint.Empty();
    }
    return FReply::Handled();
}
void SJTSWorkshop::FrameLine()
{
    using namespace WorkshopView;
    FBox2D Bounds(ForceInit);
    for(auto& M:Session->Shop.Machines)
    {
        Bounds+=V(M.Origin);
        Bounds+=V(M.Origin+M.Size());
    }
    if(!Bounds.bIsValid)return;
    const V Size=Bounds.GetSize()+V(4,3);
    Zoom=FMath::Clamp(float(FMath::Min(58/Size.X,36/Size.Y)),1.f,3.f);
    Pan=(V(28,17)-Bounds.GetCenter()*Zoom)*Cell;
    ClampPan();
    Hover={-1,-1};
}
void SJTSWorkshop::ClampPan()
{
    using namespace WorkshopView;
    Pan.X=FMath::Clamp(Pan.X,(56.*Cell+Cell)*(1.-Zoom),double(Cell)*(Zoom-1));
    Pan.Y=FMath::Clamp(Pan.Y,(34.*Cell+Cell)*(1.-Zoom),double(Cell)*(Zoom-1));
}
FReply SJTSWorkshop::OnMouseWheel(const FGeometry& G,const FPointerEvent& E)
{
    using namespace WorkshopView;
    V P=Mouse(G,E)-GridOrigin;
    if(Monitor && P.X>=-Cell && P.X<57*Cell && P.Y>=-Cell && P.Y<35*Cell)
    {
        float Old=Zoom;
        Zoom=FMath::Clamp(Zoom+E.GetWheelDelta()*.25f,1.f,3.f);
        Pan=P-(P-Pan)*(Zoom/Old);
        ClampPan();
        OnMouseMove(G,E);
    }
    return FReply::Handled();
}
FReply SJTSWorkshop::OnMouseMove(const FGeometry& G,const FPointerEvent& E)
{
    using namespace WorkshopView;
    auto Previous=Pointer;
    Pointer=Mouse(G,E);
    V P=Pointer-GridOrigin;
    if(Panning && E.IsMouseButtonDown(EKeys::MiddleMouseButton))
    {
        Pan+=Pointer-Previous;
        ClampPan();
    }
    if(P.X<-Cell || P.Y<-Cell || P.X>=57*Cell || P.Y>=35*Cell){Hover={-1,-1};return FReply::Handled();}
    auto Pos=(P-Pan)/(Cell*Zoom);
    Hover={FMath::FloorToInt32(Pos.X),FMath::FloorToInt32(Pos.Y)};
    return FReply::Handled();
}
FReply SJTSWorkshop::OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)
{
    if(Panning && E.GetEffectingButton()==EKeys::MiddleMouseButton)
    {
        Panning=false;
        return FReply::Handled().ReleaseMouseCapture();
    }
    if(E.GetEffectingButton()!=EKeys::LeftMouseButton)return FReply::Handled();
    OnMouseMove(G,E);
    const bool Place=PaletteDrag && Tool>=0;
    const bool Link=PortDrag.X>=0 && PortDrag!=Hover && !Wire.Path.IsEmpty();
    PaletteDrag=false;
    PortDrag={-1,-1};
    if(Session.IsValid() && FJTSWorkshop::Inside(Hover) && (Place || Link))
    {
        ClickGrid();
        if(Place)Tool=-1;
    }
    return FReply::Handled().ReleaseMouseCapture();
}
FReply SJTSWorkshop::OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)
{
    if(!Session.IsValid() || !Session->Station)return FReply::Handled();
    OnMouseMove(G,E);
    if(E.GetEffectingButton()==EKeys::MiddleMouseButton)
    {
        if(!Monitor)return FReply::Handled();
        Panning=true;
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    if(E.GetEffectingButton()==EKeys::RightMouseButton)ResetTools();
    else
    {
        for(auto& H:Hits)if(H.Rect.ContainsPoint(FVector2f(WorkshopView::Mouse(G,E))))
        {
            auto Click=H.Click;
            Click();
            if(PaletteDrag)return FReply::Handled().CaptureMouse(SharedThis(this));
            return FReply::Handled();
        }
        if(Session->Station->Slot && FJTSWorkshop::Inside(Hover) && Pending.Consent.IsEmpty())
        {
            bool Starting=Wire.Path.IsEmpty();
            ClickGrid();
            if(Starting && !Wire.Path.IsEmpty())
            {
                PortDrag=Hover;
                return FReply::Handled().CaptureMouse(SharedThis(this));
            }
        }
    }
    return FReply::Handled();
}
TArray<FIntPoint> SJTSWorkshop::Extend(FIntPoint End) const
{
    auto Path=Wire.Path;
    auto P=Path.Last();
    for(int I=0;I<2;++I)
    {
        int Axis=Vertical?1-I:I;
        while(P[Axis]!=End[Axis]){P[Axis]+=P[Axis]<End[Axis]?1:-1;Path.Add(P);}
    }
    return Path;
}
void SJTSWorkshop::ClickGrid()
{
    const auto& S=Session->Shop;
    Hint.Empty();
    if(Tool>=0){Order(Op::Place,Tool,Rotation);Tool=-1;return;}
    if(Moving){Order(Op::Move,Selected); Moving=false;return;}
    if(Wire.A && Wire.B){Confirm();return;}
    for(const auto& M:S.Machines)
    {
        const auto D=Hover-M.Origin;
        if(D.X<0 || D.Y<0 || D.X>=M.Size().X || D.Y>=M.Size().Y)continue;
        for(bool Out:{true,false})for(int I=0;I<(Out?(M.Kind<5?2:0):M.Inputs());++I)
        {
            if(M.Port(Out,I)!=Hover)continue;
            auto End=M.Port(Out,I,true);
            if(!S.Inside(End)){Hint=TEXT("接口外至少留一格");return;}
            if(Wire.Path.IsEmpty())
            {
                ResetTools();
                Wire.Op=Op::Connect; Reverse=!Out; Wire.Path.Add(End);
            }
            else
            {
                if(Reverse!=Out){Hint=TEXT("请连接另一种端口");return;}
                Stops.Add(Wire.Path.Num());
                Wire.Path=Extend(End);
                if(Reverse)Algo::Reverse(Wire.Path);
            }
            if(Out){Wire.A=M.Id;Wire.Out=I;}else{Wire.B=M.Id;Wire.In=I;}
            if(Wire.A && Wire.B)
            {
                auto Preview=S; Wire.Revision=S.Revision;
                Hint=Preview.Edit(Wire);
            }
            return;
        }
        if(Wire.Path.IsEmpty()){ResetTools();Selected=M.Id;}
        return;
    }
    if(!Wire.Path.IsEmpty())
    {
        Stops.Add(Wire.Path.Num());Wire.Path=Extend(Hover);return;
    }
    ResetTools();
    for(const auto& E:S.Belts)if(E.Cells.Contains(Hover))Belt=E.Id;
}
int32 SJTSWorkshop::OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& List,int32 Layer,const FWidgetStyle&,bool) const
{
    using namespace WorkshopView;
    if(!Session.IsValid() || !IsValid(Session->Station) || !IsValid(Session->Station->Mine))return Layer;
    FSlateDrawElement::MakeBox(List,Layer,G.ToPaintGeometry(),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Ink);
    FWorkshopCanvas C{G,List,Layer+1,Scale(G),Offset(G)};
    const_cast<SJTSWorkshop*>(this)->Draw(C);
    return C.Layer+2;
}
void SJTSWorkshop::Button(FWorkshopCanvas& C,int X,int Y,int W,FString Text,TFunction<void()> Action,bool Active)
{
    using namespace WorkshopView;
    if(Monitor)
    {
        bool Over=Pointer.X>=X && Pointer.X<X+W && Pointer.Y>=Y && Pointer.Y<Y+36;
        C.Box(V(X,Y),V(W,36),Ink);
        C.Box(V(X+1,Y+1),V(W-2,32),Over?Edge:Color(.036f,.062f,.089f));
        C.Box(V(X+1,Y+1),V(W-2,1),Active?Mint:Over?Gold:Color(.16f,.21f,.25f));
        C.Box(V(X+2,Y+5),V(2,23),Active?Mint:Over?Gold:Edge);
        C.Text(V(X+10,Y+6),Text,12,Active?Mint:Over?Gold:White);
    }
    else
    {
        C.Box(V(X,Y),V(W,36),Active?Mint:Edge);
        C.Text(V(X+10,Y+6),Text,12,Active?Ink:White);
    }
    Hits.Add({FSlateRect(X,Y,X+W,Y+36),MoveTemp(Action)});
}
void SJTSWorkshop::Tick(const FGeometry&,double Time,float)
{
    if(!Monitor || !Session.IsValid())return;
    if(!Opened)Opened=Time;
    const auto& S=Session->Shop;
    FShopMachine Ghost;
    if(PreviousCount<=0 && S.Machines.Num()>1)FrameLine();
    if(PreviousCount>0 && S.Machines.IsEmpty()){Zoom=1;Pan=WorkshopView::V::ZeroVector;}
    PreviousCount=S.Machines.Num();
    const bool Show=PreviewMachine(Ghost);
    Monitor->Update(S,Show?&Ghost:nullptr,Pan/WorkshopView::Cell,Zoom,Time);
    Fade=1.f-FMath::SmoothStep(.14,.57,Time-Opened);
}
bool SJTSWorkshop::PreviewMachine(FShopMachine& Ghost) const
{
    if(!FJTSWorkshop::Inside(Hover))return false;
    if(Moving)
    {
        const auto* M=Session->Shop.Find(Selected);
        if(!M)return false;
        Ghost=*M;
    }
    else if(Tool>=0){Ghost.Kind=Tool;Ghost.Rotation=Rotation;}
    else return false;
    Ghost.Origin=Hover;
    return true;
}
void SJTSWorkshop::Draw(FWorkshopCanvas& C)
{
    using namespace WorkshopView;
    using namespace JTSShop;
    Hits.Reset();
    if(!Monitor)
    {
        C.Box({0,0},{1440,70},Panel);
        C.Text({22,15},TEXT("01   /   战略指挥"),22,Mint);
        C.Text({1010,21},FString::Printf(TEXT("在役   %d / %d"),Session->Team.Num(),Session->Capacity),15,Mint);
        DrawMap(C);
        C.Text({192,754},Session->Notice,14,Gold);
        Button(C,1258,17,156,TEXT("退出    E / Esc"),[this]{Order(Op::Close);});
        return;
    }
    if(!Monitor->Ready())
    {
        C.Text({565,375},TEXT("车间监控信号中断    E 返回"),18,Gold);
        return;
    }
    const auto& S=Session->Shop;
    C.Feed({0,0},{192,800},Monitor->Rack());
    C.Feed(View,Extent,Monitor->Floor());
    C.Layer+=2;
    C.Text({17,14},TEXT("H–02"),19,Gold);
    C.Text({95,20},TEXT("设备架"),13,White);
    C.Text({207,10},TEXT("●   车间监控"),13,Mint);
    C.Text({352,10},FString::Printf(TEXT("物料  %d      零件  %d"),S.Stock.X,S.Stock.Y),13,White);
    C.Text({602,10},FString::Printf(TEXT("出厂   轻 %d    中 %d    重 %d"),S.Produced.X,S.Produced.Y,S.Produced.Z),13,White);
    C.Text({872,10},FString::Printf(TEXT("在役  %d / %d"),Session->Team.Num(),Session->Capacity),13,Mint);
    Button(C,1024,3,90,TEXT("全开"),[this]{Order(Op::PowerAll,1);});
    Button(C,1118,3,86,TEXT("全停"),[this]{Order(Op::PowerAll);});
    Button(C,1208,3,93,TEXT("撤销"),[this]{Undo();});
    Button(C,1305,3,124,TEXT("断开    E"),[this]{Order(Op::Close);});
    C.List.PushClip(FSlateClippingZone(C.Geo(View,Extent)));
    DrawOverlay(C);
    C.List.PopClip();
    C.Layer+=3;
    DrawShelf(C);
    FString Message=Hint.IsEmpty()?Session->Notice:Hint;
    bool Loss=!Pending.Consent.IsEmpty();
    bool Connect=Wire.A && Wire.B;
    if(Message.IsEmpty())
    {
        if(Tool>=0 && !Affordable(S,Tool))Message=TEXT("建造资源不足    可从设备架下方取料或转入库存");
        else if(Tool>=0 || Moving)Message=TEXT("空格旋转    右键取消    绿色可放置");
        else if(!Wire.Path.IsEmpty())Message=Connect?TEXT("按 Enter 接通传送带"):TEXT("单击设拐点    Tab 换方向    退格撤回    右键取消");
        else if(!Selected && !Belt && S.Machines.IsEmpty())Message=TEXT("拖入设备    圆口出 · 方口进    滚轮变焦    中键平移");
    }
    if(!Message.IsEmpty())
    {
        C.Box({445,733},{736,40},Color(.009f,.014f,.022f,.9f));
        C.Text({461,741},Message,12,Hint.IsEmpty() && Session->Notice.IsEmpty()?White:Gold);
    }
    if(Loss || Connect)
    {
        if(Loss)Hits.Reset();
        Button(C,1184,735,193,Loss?TEXT("确认损失    Enter"):TEXT("确认接线    Enter"),[this]{Confirm();},true);
    }
    if(Fade>0)
    {
        C.Layer+=3;
        C.Box({0,0},{1440,800},Color(0,0,0,Fade));
    }
}

void SJTSWorkshop::DrawShelf(FWorkshopCanvas& C)
{
    using namespace WorkshopView;
    using namespace JTSShop;
    const auto& S=Session->Shop;
    const auto* M=S.Find(Selected);
    if(M && !Moving)
    {
        C.Box({6,54},{180,585},Panel);
        C.Text({16,70},FString::Printf(TEXT("%s   T%d"),Devices[M->Kind].Name,M->Level+1),15,Gold);
        Button(C,12,106,168,M->On?TEXT("停机"):TEXT("开机"),[this]{Order(Op::Power,Selected);},M->On);
        int Item=M->Product();
        if(Item>=0)
        {
            auto& R=Recipes[Item];
            int Pct=M->Ready?100:M->Work*100/(80*R.Seconds);
            C.Text({16,157},FString::Printf(TEXT("%s  %d%%"),R.Name,Pct),13,Mint);
            C.Box({16,187},{158,4},Edge);
            C.Box({16,187},{1.58*Pct,4},Mint);
            C.Text({16,198},FString::Printf(TEXT("消耗  %d / %d"),R.Fee.X,R.Fee.Y),11,Muted);
            bool Missing=false;
            for(int I=0;I<R.Needs.Num();++I)
            {
                const auto* E=S.Belts.FindByPredicate([&](const auto& B){return B.To==Selected && B.In==I;});
                bool Loaded=E && !E->Cargo.IsEmpty() && E->Cargo.Last();
                Missing|=!Loaded;
                C.Text({16.,234.+I*23},FString::Printf(TEXT("%d   %s   %s"),I+1,Recipes[R.Needs[I]].Name,Loaded?TEXT("就绪"):E?TEXT("等料"):TEXT("未接")),11,Loaded?Mint:Gold);
            }
            C.Text({16,235.+23.*R.Needs.Num()},!M->On?TEXT("已暂停"):M->Ready?TEXT("等待出口"):M->Work?TEXT("加工中"):Missing?TEXT("等待部件"):TEXT("等待资源"),12,White);
        }
        else C.Text({16,164},TEXT("请接入基础部件"),12,Gold);
        if(M->Kind==Enhancer && (M->Source<0 || M->Source==3))
            Button(C,12,351,168,FString::Printf(TEXT("武器   %s"),Recipes[M->Weapon].Name),[this]{Order(Op::Weapon,Selected);});
        for(int I=0;I<M->Dest.Num();++I)
            Button(C,12,380+I*39,168,FString::Printf(TEXT("%d   %s"),I+1,*DestinationLabel(M->Dest[I])),[this,I]{Order(Op::ExitRoute,Selected,I);});
        Button(C,12,542,80,TEXT("移动"),[this]{Moving=true;});
        Button(C,100,542,80,TEXT("旋转"),[this]{Turn(false);});
        Button(C,12,584,80,TEXT("拆除"),[this]{Order(Op::Remove,Selected);});
        Button(C,100,584,80,TEXT("返回"),[this]{ResetTools();});
        if(M->Level<2)Button(C,12,645,168,FString::Printf(TEXT("升级   %d / %d"),Upgrades[M->Level].X,Upgrades[M->Level].Y),[this]{Order(Op::Upgrade,Selected);});
    }
    else
    {
        for(int I=0;I<8;++I)
        {
            float Y=90+73.2f*I;
            const auto& D=Devices[I];
            if(Pointer.X<188 && FMath::Abs(Pointer.Y-Y)<35)C.Box({6,Y-33},{4,66},Gold);
            if(Tool==I)C.Box({6,Y-33},{179,66},Color(.06f,.94f,.72f,.18f));
            C.Text({91,Y-25},D.Name,12,White);
            C.Text({91,Y+1},FString::Printf(TEXT("%d / %d"),D.Price.X,D.Price.Y),11,Affordable(S,I)?Gold:Muted);
            Hits.Add({FSlateRect(5,Y-35,188,Y+35),[this,I]{ResetTools();Tool=I;PaletteDrag=true;}});
        }
        auto* E=S.Belts.FindByPredicate([this](auto& B){return B.Id==Belt;});
        if(E)
        {
            C.Text({15,645},FString::Printf(TEXT("%s   %d / %d"),Recipes[E->Item].Name,int32(Algo::Count(E->Cargo,uint8(1))),E->Cells.Num()),12,Gold);
            Button(C,12,675,168,TEXT("拆除传送带"),[this]{Order(Op::Cut,Belt);});
        }
        else
        {
            if(!S.Machines.Num())
                for(int I=0;I<3;++I)Button(C,10+I*58,648,56,FString::Printf(TEXT("建%s"),I==0?TEXT("轻"):I==1?TEXT("中"):TEXT("重")),[this,I]{ResetTools();Order(Op::Starter,I);});
            else Button(C,12,648,168,Zoom>1?TEXT("车间全景"):TEXT("聚焦产线"),[this]
            {
                if(Zoom>1){Pan=V::ZeroVector;Zoom=1;}
                else FrameLine();
            });
            Button(C,12,692,168,TEXT("手动取料   +20"),[this]{Order(Op::Deposit,2);});
        }
    }
    Button(C,10,738,84,FString::Printf(TEXT("转钢坯 %d"),Session->Supply.X),[this]{Order(Op::Deposit);});
    Button(C,98,738,84,FString::Printf(TEXT("转零件 %d"),Session->Supply.Y),[this]{Order(Op::Deposit,1);});
}

void SJTSWorkshop::DrawOverlay(FWorkshopCanvas& C)
{
    using namespace WorkshopView;
    const auto& S=Session->Shop;
    const auto At=[this](FIntPoint P){return GridOrigin+Pan+V(P)*Cell*Zoom;};
    const auto Mid=[&](FIntPoint P){return At(P)+V(.5,.5)*Cell*Zoom;};
    auto Brackets=[&](V A,V Size,Color T)
    {
        for(int I:{0,1})for(int J:{0,1})
        {
            V P=A+V(Size.X*I,Size.Y*J);
            C.Line(P,P+V(I?-13:13,0),T,2.5f);
            C.Line(P,P+V(0,J?-13:13),T,2.5f);
        }
    };
    FShopMachine Ghost;
    if(PreviewMachine(Ghost))
    {
        auto Space=S;
        if(Moving)Space.Belts.RemoveAll([&](const auto& E){return E.From==Selected || E.To==Selected;});
        const auto Size=Ghost.Size();
        bool Paid=Moving || Affordable(S,Ghost.Kind);
        for(int X=0;X<Size.X;++X)for(int Y=0;Y<Size.Y;++Y)
        {
            FIntPoint P=Hover+FIntPoint(X,Y);
            auto T=Paid && Space.Free(P,Ghost.Id)?Mint:Red;
            T.A=.32f;
            C.Box(At(P)+V(1,1),V(1,1)*(Zoom*Cell-2),T);
        }
        Brackets(At(Hover),V(Size)*Cell*Zoom,Paid && Space.Fits(Ghost)?Mint:Red);
        for(bool Out:{true,false})for(int I=0;I<(Out?(Ghost.Kind<5?2:0):Ghost.Inputs());++I)
        {
            auto Q=Mid(Ghost.Port(Out,I));
            C.Box(Q-V(6,6),{12,12},Out?Gold:Mint);
            C.Box(Q-V(4,4),{8,8},Ink);
        }
        return;
    }
    if(!Wire.Path.IsEmpty())
    {
        auto Path=(!Wire.A || !Wire.B) && S.Inside(Hover)?Extend(Hover):Wire.Path;
        Color T=S.CheckPath(Path).IsEmpty() && Hint.IsEmpty()?Mint:Red;
        for(int I=0;I<Path.Num();++I)
        {
            V P=Mid(Path[I]);
            if(I)C.Line(Mid(Path[I-1]),P,Color(T.R,T.G,T.B,.35f),Cell*Zoom*.72f);
            C.Box(P-V(3,3),{6,6},T);
        }
    }
    for(const auto& E:S.Belts)
    {
        if(E.Id==Belt)for(int I=1;I<E.Cells.Num();++I)C.Line(Mid(E.Cells[I-1]),Mid(E.Cells[I]),Mint,2);
        int I=E.Cells.IndexOfByKey(Hover);
        if(E.Cargo.IsValidIndex(I) && E.Cargo[I])
            C.Text(Mid(Hover)+V(7,-29),JTSShop::Recipes[E.Item].Name,12,White);
    }
    for(const auto& M:S.Machines)
    {
        auto Size=V(M.Size())*(Cell*Zoom);
        auto P=At(M.Origin);
        if(M.Id==Selected)Brackets(P,Size,Gold);
        if(M.On && (M.Work || M.Ready) && M.Product()>=0)
        {
            double Ratio=M.Ready?1.:M.Work/(80.*JTSShop::Recipes[M.Product()].Seconds);
            C.Box(P+V(2,Size.Y-3),{Size.X-4,3},Ink);
            C.Box(P+V(2,Size.Y-3),{(Size.X-4)*Ratio,3},M.Ready?Gold:Mint);
        }
        for(bool Out:{false,true})for(int I=0;I<(Out?(M.Kind<5?2:0):M.Inputs());++I)
        {
            if(M.Port(Out,I)!=Hover)continue;
            int Item=Out?M.Product():M.Kind==4?M.Source:JTSShop::Recipes[M.Product()].Needs[I];
            auto Q=Mid(Hover);
            Q.X=FMath::Clamp(Q.X-48.,View.X,View.X+Extent.X-156);
            Q.Y=Q.Y<View.Y+54?Q.Y+19:Q.Y-46;
            C.Box(Q,{152,29},Ink);
            C.Text(Q+V(8,4),FString::Printf(TEXT("%s%d   %s"),Out?TEXT("出"):TEXT("入"),I+1,
                Item<0?TEXT("基础部件"):JTSShop::Recipes[Item].Name),11,White);
        }
    }
}
void SJTSWorkshop::DrawMap(FWorkshopCanvas& C)
{
    using namespace WorkshopView;
    auto& Mine=*Session->Station->Mine;
    const auto Frame=Mine.GetActorTransform();
    const bool Online=Mine.IsProductionOnline();
    for(int I=0;I<4;++I)
        C.Text(V(275+I*122,21),FString::Printf(TEXT("AUTH-N%d"),I+1),14,Mine.IsPlantAuthorized(I)?Mint:Muted);
    C.Text({770,21},Online?TEXT("全线复产 · 供货中"):TEXT("未接通玩家供货"),14,Online?Mint:Gold);
    FBox2D Bounds(ForceInit);
    auto Local=[&](FVector P){auto L=Frame.InverseTransformPosition(P);return V(L.Y,-L.X);};
    for(auto* Routes:{&Mine.Roads,&Mine.Posts,&Mine.Responses,&Mine.Patrols,&Mine.Freight})
        for(auto& R:*Routes)for(auto P:R.Points)Bounds+=Local(P);
    if(!Bounds.bIsValid)return;
    auto Size=Bounds.GetSize();
    double K=FMath::Min(860./FMath::Max(Size.X,1.),486./FMath::Max(Size.Y,1.));
    auto Project=[&](FVector P){return V(530,406)+(Local(P)-Bounds.GetCenter())*K;};
    C.Box({18,90},{1024,620},Panel);
    for(auto* Routes:{&Mine.Responses,&Mine.Patrols,&Mine.Freight,&Mine.Roads,&Mine.Posts})
        for(auto& R:*Routes)for(int I=1;I<R.Points.Num();++I)
            C.Line(Project(R.Points[I-1]),Project(R.Points[I]),Routes==&Mine.Roads?Mint:Routes==&Mine.Patrols?Gold:Edge,Routes==&Mine.Roads?5:2);
    for(auto& W:Session->Enemies)
    {
        auto& Routes=W.Path<0?Mine.Patrols:Mine.Responses;
        int I=W.Path<0?-1-W.Path:W.Path;
        if(!Routes.IsValidIndex(I) || W.Distance<0)continue;
        auto Route=Routes[I]; Route.Measure();
        C.Box(Project(Route.At(W.Distance))-V(4,4),{8,8},Red);
    }
    C.Layer+=2;
    auto& Team=Session->Team;
    for(int D=-1;D<4;++D)
    {
        if(!Mine.Roads.IsValidIndex(FMath::Max(D,0)))continue;
        const auto& Road=Mine.Roads[FMath::Max(D,0)];
        if(Road.Points.IsEmpty())continue;
        auto P=Project(D<0?Road.Points[0]:Road.Points.Last());
        const bool Held=D<0 || Mine.IsPlantHeld(D);
        C.Box(P-V(78,0),{156,33},Ink);
        C.Text(P+V(-68,3),DestinationLabel(D),13,D<0 || Online?Mint:Held?Red:Gold);
        int Count=0;
        for(int I=0;I<Team.Num();++I)
        {
            const auto& B=Team[I];
            if(B.Route!=D)continue;
            auto R=Road; R.Measure();
            auto At=D<0 || B.Distance>=R.Length()?P+V(-72+(Count%5)*29,-30-(Count/5)*28):Project(R.At(B.Distance));
            ++Count;
            // Silhouettes distinguish wheeled, six-legged and eight-legged units.
            const auto Hue=Unit==I?White:Tint(B.Model+5);
            C.Box(At,{27,25},Ink);
            C.Box(At+V(5,4),{17,17},Hue);
            C.Box(At+V(8,6),{11,4},Ink);
            for(int Foot=0;Foot<B.Model+2;++Foot)
                for(int Side:{1,22})C.Box(At+V(Side,4+Foot*14/(1+B.Model)),{4,4},Hue);
            C.Text(At+V(I<9?10:7,9),FString::FromInt(I+1),8,Ink);
            Hits.Add({FSlateRect(At.X,At.Y,At.X+27,At.Y+25),[this,I]{Unit=I;}});
        }
        FString StateLabel=DestinationLabel(D);
        if(D>=0)
        {
            StateLabel+=Online?TEXT("   玩家复产"):Held?TEXT("   锁权待机"):TEXT("   敌控运转");
            if(!Held && Session->Sites.IsValidIndex(D))
                StateLabel+=Session->Sites[D].Locks>0?TEXT(" · 锁扣未拆"):TEXT(" · 等待中继");
        }
        Button(C,1065,495+(D+1)*43,340,StateLabel,[this,D]{Order(Op::Dispatch,Unit,D);});
    }
    Button(C,1065,90,340,TEXT("选择全队"),[this]{Unit=-1;},Unit<0);
    for(int I=0;I<Team.Num();++I)
    {
        auto& B=Team[I];
        const FString Target=B.Returning?TEXT("<"):B.Target<0?TEXT("-"):FString::Printf(TEXT("N%d"),B.Target+1);
        Button(C,1065+I%4*86,142+I/4*38,82,FString::Printf(TEXT("%c%d  %s"),"LMH"[B.Model],I+1,*Target),[this,I]{Unit=I;},Unit==I);
    }
    C.Text({26,724},TEXT("青色 主路 / 复产    橙色 巡逻 / 敌控    红字 锁权    红点 敌军    L 轻型    M 中型    H 重型    选中机体后点击右侧目的地"),13,Muted);
}
