#pragma once
#include "Widgets/SLeafWidget.h"
#include "InputCoreTypes.h"

class AJTSMineTerminal;

class SJTSReclaimSkillTree : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSReclaimSkillTree) {}
        SLATE_ARGUMENT(AJTSMineTerminal*, Session)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual bool SupportsKeyboardFocus() const override { return true; }
    virtual FVector2D ComputeDesiredSize(float) const override { return {1600,900}; }
    virtual int32 OnPaint(const FPaintArgs&,const FGeometry&,const FSlateRect&,FSlateWindowElementList&,
        int32,const FWidgetStyle&,bool) const override;
    virtual FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseMove(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseWheel(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnKeyDown(const FGeometry&,const FKeyEvent&) override;
    virtual void OnMouseCaptureLost(const FCaptureLostEvent&) override;
private:
    TWeakObjectPtr<AJTSMineTerminal> Session;
    FVector2D Pan=FVector2D::ZeroVector, Press=FVector2D::ZeroVector, StartPan=FVector2D::ZeroVector;
    double Zoom=1;
    int32 Hover=-1, Selected=0, Pressed=-1, SeenLevel=0;
    FKey DragButton;
    bool Dragging=false;
    int32 Hit(FVector2D Point) const;
    void Fit();
    void ClampPan();
    void Close();
};
