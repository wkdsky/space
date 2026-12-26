#include "space/UI/SJTSReclaimSkillTree.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/JTSMineTerminal.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"

namespace ReclaimView
{
    using V=FVector2D;
    using C=FLinearColor;
    using Node=FJTSReclaimSkill;
    const C Ink(.006f,.013f,.025f), Panel(.014f,.035f,.06f), Edge(.055f,.115f,.17f),
        Muted(.39f,.54f,.65f), White(.85f,.94f,1), Cyan(.1f,.78f,1), Mint(.1f,.93f,.66f),
        Gold(1,.58f,.12f), Red(1,.21f,.16f), Purple(.66f,.38f,1);
    const V Board(20,86), Extent(1188,726);
    float Scale(const FGeometry& G)
    {
        return FMath::Max(.01f,float(FMath::Min(G.GetLocalSize().X/1600.,G.GetLocalSize().Y/900.)));
    }
    V Offset(const FGeometry& G) { return (V(G.GetLocalSize())-V(1600,900)*Scale(G))*.5; }
    V Mouse(const FGeometry& G,const FPointerEvent& E)
    {
        return (G.AbsoluteToLocal(E.GetScreenSpacePosition())-Offset(G))/Scale(G);
    }
    bool Inside(V P,V Origin,V Size)
    {
        return P.X>=Origin.X && P.Y>=Origin.Y && P.X<Origin.X+Size.X && P.Y<Origin.Y+Size.Y;
    }
    const AJTSMineSettlement* Mine(const AJTSMineTerminal* T)
    {
        return T && IsValid(T->Station) && IsValid(T->Station->Mine) ? T->Station->Mine.Get() : nullptr;
    }
    struct FStatus
    {
        int32 Rank;
        FIntPoint Fee;
        bool Full, Ready, CanBuy, Active;
        FStatus(const Node& N,const FJTSReclaimSkillState& Tree,float Kg,int32 Parts)
        {
            Rank=Tree.Level(N.Id);
            Fee=N.Price(Rank);
            Full=N.AtCap(Rank);
            Ready=Tree.MeetsRequirements(N);
            CanBuy=!Full && Ready && Kg>=Fee.X && Parts>=Fee.Y;
            Active=Tree.Unlocked(N.Id);
        }
        C Tint() const { return Full ? Mint : CanBuy ? Gold : Active ? Cyan : Edge; }
        const TCHAR* Label() const
        {
            return Full ? TEXT("已完成") : CanBuy ? TEXT("可购买") : !Ready ? TEXT("前置未满足") : TEXT("余额不足");
        }
    };
    FString RankLabel(const Node& N,int32 Level)
    {
        return FString::Printf(TEXT("Lv.%d / %s"),Level,N.MaxLevel ? *FString::FromInt(N.MaxLevel) : TEXT("∞"));
    }
    FString Next(const Node& N,int32 Level,const FJTSReclaimSkillState& Tree)
    {
        const int32 Rank=Level+1;
        switch(N.Id)
        {
        case 1: return FString::Printf(TEXT("双份概率 %d%%"),35+25*Level);
        case 2: return FString::Printf(TEXT("三份概率 %d%%"),Level==0?15:Level==1?40:70);
        case 3: return FString::Printf(TEXT("五份概率 %d%%"),Level==0?10:Level==1?25:45);
        case 4: return FString::Printf(TEXT("挖掘频率 %d"),5*(Rank+1));
        case 5: return FString::Printf(TEXT("均重 %.2f kg · 暴击 %d%%"),1.+.25*Rank,2+4*Rank);
        case 6: return TEXT("移速 +0.315 m/s · 转向 +12.6°/s");
        case 7: return FString::Printf(TEXT("开启第 %d 排 · 链速 %.1f×"),Rank,1.+Level*.1);
        case 8: return TEXT("每千克 +3.75 · 批量涌流率 +3%");
        case 9: return TEXT("链速 1.5× · 基础涌流率 24%");
        case 32: return FString::Printf(TEXT("BM 每秒耗电 %.1f"),1.-.2*Rank);
        case 51: return Rank==1 ? TEXT("输出上限 70%") : TEXT("输出上限 100%");
        case 52: return FString::Printf(TEXT("启用第 %d 号仓"),Rank+1);
        case 55: return FString::Printf(TEXT("滚轮宽度 %.0f%%"),100.+10.*Rank);
        case 57: return TEXT("总作业速度 +15%");
        case 62: return TEXT("中亮 32% · 全亮 70%");
        case 63: return FString::Printf(TEXT("发电效率合计 Lv.%d"),Rank+Tree.Level(51));
        case 65: return FString::Printf(TEXT("满载门槛 %d%%"),70-20*Rank);
        default: return N.Brief;
        }
    }
    struct FCanvas
    {
        const FGeometry& G;
        FSlateWindowElementList& List;
        int32 Base;
        FPaintGeometry Geo(V P,V Size) const
        {
            return G.ToPaintGeometry(FVector2f(Size),FSlateLayoutTransform(Scale(G),FVector2f(Offset(G)+P*Scale(G))));
        }
        void Box(V P,V Size,C Tint,int32 Z=0) const
        {
            FSlateDrawElement::MakeBox(List,Base+Z,Geo(P,Size),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Tint);
        }
        void Text(V P,const FString& S,int32 Font,C Tint,bool Bold=false) const
        {
            FSlateDrawElement::MakeText(List,Base+5,Geo(P,{1600,900}),S,
                FCoreStyle::GetDefaultFontStyle(Bold?"Bold":"Regular",Font),ESlateDrawEffect::None,Tint);
        }
        double Paragraph(double Y,const FString& S,C Tint,int32 Font=12) const
        {
            FString Line;
            double Used=0;
            for(TCHAR Ch:S)
            {
                const double W=Font*(Ch<128?.83:1.38);
                if(Ch=='\n' || Used+W>327.)
                {
                    Text({1245,Y},Line,Font,Tint);
                    Line.Reset();
                    Used=0;
                    Y+=Font*1.8;
                }
                if(Ch!='\n'){Line.AppendChar(Ch);Used+=W;}
            }
            if(!Line.IsEmpty()){Text({1245,Y},Line,Font,Tint);Y+=Font*1.8;}
            return Y;
        }
        void Link(const Node& A,const Node& B,V Pan,double Zoom,C Tint) const
        {
            const V From=A.Position+A.Size*.5, To=B.Position+B.Size*.5, D=To-From;
            const bool Horizontal=FMath::Abs(D.X)>=FMath::Abs(D.Y);
            const V Dir=Horizontal?V(FMath::Sign(D.X),0):V(0,FMath::Sign(D.Y));
            const V Start=From+Dir*A.Size*.5, End=To-Dir*B.Size*.5;
            const V Pull=Dir*FMath::Max(Horizontal?40.:36.,.4*FMath::Abs(Horizontal?D.X:D.Y));
            TArray<FVector2f> Points;
            Points.Reserve(17);
            for(int32 I=0;I<=16;++I)
            {
                const double T=I/16., U=1.-T;
                const V P=Start*(U*U*U)+(Start+Pull)*(3*U*U*T)+(End-Pull)*(3*U*T*T)+End*(T*T*T);
                Points.Add(FVector2f(Pan+P*Zoom));
            }
            FSlateDrawElement::MakeLines(List,Base+1,Geo({0,0},{1600,900}),MoveTemp(Points),
                ESlateDrawEffect::None,Tint,true,float(FMath::Max(1.3,Zoom*3)));
        }
    };
}

void SJTSReclaimSkillTree::Construct(const FArguments& Args)
{
    Session=Args._Session;
    Fit();
    ForceVolatile(true);
}

void SJTSReclaimSkillTree::Fit()
{
    Zoom=.365;
    Pan=ReclaimView::Board+ReclaimView::Extent*.5-FVector2D(1675,780)*Zoom;
}
void SJTSReclaimSkillTree::ClampPan()
{
    using namespace ReclaimView;
    Pan.X=FMath::Clamp(Pan.X,Board.X+80-3180*Zoom,Board.X+Extent.X-80-145*Zoom);
    Pan.Y=FMath::Clamp(Pan.Y,Board.Y+80-1380*Zoom,Board.Y+Extent.Y-80-215*Zoom);
}
int32 SJTSReclaimSkillTree::Hit(FVector2D Point) const
{
    using namespace ReclaimView;
    if(Inside(Point,Board,Extent))
        for(const auto& N:Node::All()) if(Inside((Point-Pan)/Zoom,N.Position,N.Size))return N.Id;
    return -1;
}
void SJTSReclaimSkillTree::Close()
{
    if(!Session.IsValid())return;
    FShopOrder O;
    O.Op=EShopOp::Close;
    Session->Submit(O);
}
FReply SJTSReclaimSkillTree::OnKeyDown(const FGeometry&,const FKeyEvent& E)
{
    if(!E.IsRepeat() && (E.GetKey()==EKeys::E || E.GetKey()==EKeys::Escape))Close();
    if(E.GetKey()==EKeys::Home){Fit();Hover=-1;}
    return FReply::Handled();
}
FReply SJTSReclaimSkillTree::OnMouseWheel(const FGeometry& G,const FPointerEvent& E)
{
    using namespace ReclaimView;
    const V P=Mouse(G,E);
    if(!HasMouseCapture() && Inside(P,Board,Extent))
    {
        const V Anchor=(P-Pan)/Zoom;
        Zoom=FMath::Clamp(Zoom*FMath::Pow(1.2,double(E.GetWheelDelta())),.30,2.);
        Pan=P-Anchor*Zoom;
        ClampPan();
        Hover=Hit(P);
    }
    return FReply::Handled();
}
FReply SJTSReclaimSkillTree::OnMouseButtonDown(const FGeometry& G,const FPointerEvent& E)
{
    using namespace ReclaimView;
    const V P=Mouse(G,E);
    const FKey Key=E.GetEffectingButton();
    if(HasMouseCapture())return FReply::Handled();
    if(Key==EKeys::LeftMouseButton && Inside(P,{1440,16},{140,48}))Close();
    else if((Key==EKeys::LeftMouseButton || Key==EKeys::MiddleMouseButton) && Inside(P,Board,Extent))
    {
        DragButton=Key;
        Dragging=false;
        Press=P;
        StartPan=Pan;
        Pressed=Hit(P);
        if(const auto* M=Mine(Session.Get())) SeenLevel=M->GetSkillLevel(Pressed);
        return FReply::Handled().CaptureMouse(SharedThis(this));
    }
    return FReply::Handled();
}
FReply SJTSReclaimSkillTree::OnMouseMove(const FGeometry& G,const FPointerEvent& E)
{
    const auto P=ReclaimView::Mouse(G,E);
    if(HasMouseCapture() && (Dragging || (P-Press).SizeSquared()>16.))
    {
        Dragging=true;
        Pan=StartPan+P-Press;
        ClampPan();
    }
    Hover=Dragging ? -1 : Hit(P);
    return FReply::Handled();
}
FReply SJTSReclaimSkillTree::OnMouseButtonUp(const FGeometry& G,const FPointerEvent& E)
{
    using namespace ReclaimView;
    if(!HasMouseCapture() || E.GetEffectingButton()!=DragButton)return FReply::Handled();
    const V P=Mouse(G,E);
    Hover=Hit(P);
    if(!Dragging && DragButton==EKeys::LeftMouseButton && Hover>=0 && Hover==Pressed && (P-Press).SizeSquared()<=16.)
    {
        Selected=Hover;
        if(const auto* M=Mine(Session.Get()))
        {
            const FStatus Info(*Node::Find(Selected),M->Skills,Session->AvailableKg(),Session->Supply.Y);
            if(Info.Rank==SeenLevel && Info.CanBuy)Session->ServerTryPurchaseReclaimSkill(Selected,SeenLevel);
        }
    }
    return FReply::Handled().ReleaseMouseCapture();
}
void SJTSReclaimSkillTree::OnMouseCaptureLost(const FCaptureLostEvent& E)
{
    Pressed=-1;
    Dragging=false;
    SLeafWidget::OnMouseCaptureLost(E);
}
int32 SJTSReclaimSkillTree::OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,
    FSlateWindowElementList& List,int32 Layer,const FWidgetStyle&,bool) const
{
    using namespace ReclaimView;
    const auto* M=Mine(Session.Get());
    if(!M)return Layer;
    const auto& Tree=M->Skills;
    const float Kg=Session->AvailableKg();
    const int32 Parts=Session->Supply.Y;
    const int32 Focus=Hover>=0?Hover:Selected;
    const ReclaimView::FCanvas Draw{G,List,Layer};
    Draw.Box({0,0},{1600,900},Ink);
    Draw.Box({0,0},{1600,78},Panel);
    Draw.Box({20,19},{5,40},Cyan);
    Draw.Text({641,21},TEXT("SKILL TREE   /   复垦控制台"),20,White,true);
    Draw.Text({38,25},FString::Printf(TEXT("蠕窝    %.2f kg"),Kg),17,Gold,true);
    Draw.Text({295,25},FString::Printf(TEXT("机器人零件    %d"),Parts),17,Cyan,true);
    Draw.Box({1440,16},{140,48},Edge);
    Draw.Text({1456,29},TEXT("断开  E / Esc"),13,White);
    Draw.Box(Board,Extent,C(.008f,.02f,.036f));
    List.PushClip(FSlateClippingZone(Draw.Geo(Board,Extent)));
    for(int I=0;I<30;++I)
    {
        Draw.Box(Board+V(I*42,0),{1,Extent.Y},C(.016f,.04f,.061f));
        Draw.Box(Board+V(0,I*42),{Extent.X,1},C(.016f,.04f,.061f));
    }
    const auto Zone=[&](V Pos,V Size,const TCHAR* Label,C Tint)
    {
        const V Start=Pan+Pos*Zoom;
        Draw.Box(Start,Size*Zoom,C(Tint.R,Tint.G,Tint.B,.035f));
        Draw.Box(Start,{Size.X*Zoom,2},Tint);
        Draw.Text(Start+V(6,-24),Label,12,Tint,true);
    };
    Zone({105,180},{1370,495},TEXT("01   翻土车与吹风"),Gold);
    Zone({105,705},{1370,720},TEXT("02   土壤生态与施肥"),Mint);
    Zone({1835,180},{1430,495},TEXT("03   机器人底盘与武器"),Cyan);
    Zone({1835,705},{1430,720},TEXT("04   电力与改造"),Purple);
    for(const auto& N:Node::All())
    {
        const FStatus Info(N,Tree,Kg,Parts);
        for(int Parent:N.Parents)
            Draw.Link(*Node::Find(Parent),N,Pan,Zoom,Info.Active?Mint:Info.CanBuy?Gold:Edge);
    }
    for(const auto& N:Node::All())
    {
        const V P=Pan+N.Position*Zoom, Size=N.Size*Zoom;
        if(P.X+Size.X<Board.X || P.Y+Size.Y<Board.Y || P.X>Board.X+Extent.X || P.Y>Board.Y+Extent.Y)continue;
        const FStatus Info(N,Tree,Kg,Parts);
        if(N.Id==Focus) Draw.Box(P-V(3,3),Size+V(6,6),White,2);
        Draw.Box(P,Size,Info.Tint(),3);
        const double Rim=FMath::Max(1.,Zoom*2);
        Draw.Box(P+V(Rim,Rim),Size-V(2*Rim,2*Rim),Info.Full?C(.014f,.11f,.1f):Info.CanBuy?C(.12f,.072f,.024f):Panel,4);
        const int32 NameSize=FMath::Max(5,FMath::RoundToInt((N.Tier==3?14.:17.)*Zoom));
        Draw.Text(P+V(7,1)*Zoom,N.Name,NameSize,Info.Active || Info.CanBuy ? White : Muted,true);
        const int32 Small=FMath::Max(4,FMath::RoundToInt(12.*Zoom));
        Draw.Text(P+V(7,N.Size.Y-22)*Zoom,RankLabel(N,Info.Rank),Small,Info.Ready || Info.Active?White:Muted);
        if(N.bBM) Draw.Text(P+V(N.Size.X-36,N.Size.Y-22)*Zoom,TEXT("BM"),Small,Gold,true);
        if(*N.Scene) Draw.Box(P+V(N.Size.X-16,6)*Zoom,V(10,10)*Zoom,Mint,4);
    }
    List.PopClip();
    Draw.Box({1220,86},{360,726},Panel);
    const auto& N=*Node::Find(Focus);
    const FStatus Info(N,Tree,Kg,Parts);
    Draw.Text({1245,108},FString::Printf(TEXT("#%02d    %s"),Focus,N.Name),19,White,true);
    Draw.Text({1245,150},FString::Printf(TEXT("T%d    %s    %s"),N.Tier,*RankLabel(N,Info.Rank),N.bBM?TEXT("BM 继承"):TEXT("")),13,Gold);
    Draw.Box({1245,187},{307,1},Edge);
    Draw.Text({1245,205},TEXT("前置条件"),12,Muted);
    Draw.Paragraph(232,N.Requirement,Info.Ready?White:Red);
    Draw.Text({1245,282},Info.Full?TEXT("已生效"):TEXT("下一级"),12,Cyan);
    const double Y=Draw.Paragraph(307,Info.Full?FString(N.Brief):Next(N,Info.Rank,Tree),White);
    const double Bottom=Draw.Paragraph(Y+7,N.Effect,Muted,11);
    if(*N.Scene)
    {
        Draw.Text({1245,Bottom+15},TEXT("场景变化预览"),12,Mint,true);
        Draw.Paragraph(Bottom+42,N.Scene,White,11);
    }
    Draw.Box({1245,673},{307,1},Edge);
    Draw.Text({1245,691},FString::Printf(TEXT("蠕窝  %d kg"),Info.Fee.X),13,Kg<Info.Fee.X?Red:White);
    Draw.Text({1410,691},FString::Printf(TEXT("零件  %d"),Info.Fee.Y),13,Parts<Info.Fee.Y?Red:White);
    Draw.Text({1245,731},Info.Label(),15,Info.Full || Info.CanBuy ? Info.Tint() : Muted,true);
    Draw.Text({1245,774},Session->Notice,12,Cyan);
    Draw.Text({24,831},TEXT("左键点击购买   /   左键或中键拖动   /   滚轮缩放   /   Home 全景"),13,White);
    Draw.Text({24,867},TEXT("■ 已完成"),12,Mint);
    Draw.Text({163,867},TEXT("■ 可购买"),12,Gold);
    Draw.Text({300,867},TEXT("■ 已激活"),12,Cyan);
    Draw.Text({436,867},TEXT("■ 锁定或余额不足"),12,Muted);
    Draw.Text({664,867},TEXT("右上绿标 · 场景变化"),12,Mint);
    Draw.Text({1230,842},TEXT("共享 BM 储备  ·  耗尽将断电"),13,Gold);
    return Layer+5;
}
