#pragma once
#include "Widgets/SLeafWidget.h"

class AJTSMineTerminal;

class SJTSMineCommand final : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSMineCommand) {}
        SLATE_ARGUMENT(AJTSMineTerminal*, Session)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    bool SupportsKeyboardFocus() const override {return true;}
    FVector2D ComputeDesiredSize(float) const override {return {1600,900};}
    int32 OnPaint(const FPaintArgs&,const FGeometry&,const FSlateRect&,FSlateWindowElementList&,
        int32,const FWidgetStyle&,bool) const override;
    FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
    FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&) override;
    FReply OnMouseWheel(const FGeometry&,const FPointerEvent&) override;
    FReply OnMouseMove(const FGeometry&,const FPointerEvent&) override;
    FReply OnKeyDown(const FGeometry&,const FKeyEvent&) override;
    void OnMouseCaptureLost(const FCaptureLostEvent&) override {Pressed=Panning=false;}
private:
    struct FHotspot
    {
        FBox2D Bounds;
        int32 Unit=-1,District=-2,Stage=-1;
    };
    TWeakObjectPtr<AJTSMineTerminal> Session;
    mutable TArray<FHotspot> Spots;
    TArray<int32> Chosen;
    FVector2D Cursor=FVector2D::ZeroVector,Start=FVector2D::ZeroVector;
    bool Pressed=false,Additive=false,Panning=false;
    TArray<int32> DragMembers;
    int32 DragUnit=-1;
    double NoticeUntil=0;
    FHotspot Hit(FVector2D P) const;
    void Close();
};
