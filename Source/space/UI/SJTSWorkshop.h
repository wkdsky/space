#pragma once
#include "Widgets/SLeafWidget.h"
#include "space/Core/JTSWorkshop.h"

class AJTSMineTerminal;
struct FWorkshopCanvas;

class SJTSWorkshop : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSWorkshop) {}
        SLATE_ARGUMENT(AJTSMineTerminal*,Session)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual void Tick(const FGeometry&,double Time,float Delta) override;
    virtual bool SupportsKeyboardFocus() const override {return true;}
    virtual FVector2D ComputeDesiredSize(float) const override {return {1440,800};}
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&,const FSlateRect&,FSlateWindowElementList&,int32,const FWidgetStyle&,bool) const override;
    virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseWheel(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseMove(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent&) override;
private:
    TWeakObjectPtr<AJTSMineTerminal> Session;
    using Op=EShopOp;
    struct FHit {FSlateRect Rect; TFunction<void()> Click;};
    TArray<FHit> Hits;
    FIntPoint Hover={-1,-1};
    float Zoom=1;
    FVector2D Pan=FVector2D::ZeroVector;
    void ClampPan();
    void FrameLine();
    FVector2D Pointer{-1,-1};
    int PreviousCount=-1;
    int ShelfPage=0;
    bool Panning=false;
    int Tool=-1,Rotation=0,Selected=0,Belt=0,Unit=-1;
    bool Moving=false,Vertical=false,Reverse=false;
    bool PaletteDrag=false;
    FIntPoint PortDrag={-1,-1};
    FShopOrder Wire,Pending;
    TArray<int> Stops;
    FString Hint;
    void ResetTools();
    void Order(Op Kind,int A=0,int B=0);
    void Send(FShopOrder Command);
    void Confirm();
    void Undo();
    bool UndoPending=false;
    void Turn(bool Back);
    void ClickGrid();
    TArray<FIntPoint> Extend(FIntPoint End) const;
    void Draw(FWorkshopCanvas& C);
    TSharedPtr<class FJTSWorkshopScene> Monitor;
    double Opened=0;
    float Fade=1;
    bool PreviewMachine(FShopMachine& Ghost) const;
    void DrawShelf(FWorkshopCanvas& C);
    void DrawOverlay(FWorkshopCanvas& C);
    void DrawMap(FWorkshopCanvas& C);
    void Button(FWorkshopCanvas& C,int X,int Y,int W,FString Text,TFunction<void()> Action,bool Active=false);
};
