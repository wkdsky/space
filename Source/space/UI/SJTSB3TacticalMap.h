#pragma once

#include "CoreMinimal.h"
#include "Widgets/SLeafWidget.h"

class AJTSCharacter;
class AJTSInteriorZone;
class AJTSIcePoolGrid;

class SJTSB3TacticalMap : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSB3TacticalMap) {}
        SLATE_ARGUMENT(AJTSInteriorZone*, Room)
        SLATE_ARGUMENT(AJTSIcePoolGrid*, Pool)
        SLATE_ARGUMENT(AJTSCharacter*, Viewer)
    SLATE_END_ARGS()

    void Construct(const FArguments& Args);
    virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(420, 410); }
    virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&,
        int32, const FWidgetStyle&, bool) const override;
    virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) override;
    virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) override;
    virtual void OnMouseLeave(const FPointerEvent&) override;

private:
    bool HasCondenserAccess() const;
    int32 PickCondenser(const FGeometry&, const FVector2D& LocalPointer) const;
    TWeakObjectPtr<AJTSInteriorZone> Room;
    TWeakObjectPtr<AJTSIcePoolGrid> Pool;
    TWeakObjectPtr<AJTSCharacter> Viewer;
    int32 Hovered = INDEX_NONE;
};
