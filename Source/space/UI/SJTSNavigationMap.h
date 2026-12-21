#pragma once

#include "Widgets/SLeafWidget.h"
#include "Styling/SlateBrush.h"
#include "space/UI/JTSNavigationMapModel.h"

/** Slate drawing and reversible animations; data collection belongs to FJTSNavigationMapModel. */
class SJTSCruiseNavigation : public SLeafWidget
{
public:
	SLATE_BEGIN_ARGS(SJTSCruiseNavigation) : _FullScreenGroundMap(false) {}
		SLATE_ARGUMENT(bool, FullScreenGroundMap)
	SLATE_END_ARGS()
	void Construct(const FArguments& Args) { SetFullScreenGroundMap(Args._FullScreenGroundMap); SetCanTick(true); }
	void SetFullScreenGroundMap(bool bFullScreen);
	void SetPresentation(const FJTSNavigationMapFrame& InFrame);
	void SetSurfaceTexture(UObject* Resource);
	FVector2D SurfacePan=FVector2D::ZeroVector;
    float SurfaceScale=1.f;
    void FocusWaypoint(const FJTSNavigationMapFrame::FWaypoint& Point)
    {
        SurfacePan+=Point.Position*SurfaceScale;
        SelectedWaypoint=Point.Name;
    }
    void ResetSurfaceView();
    virtual FReply OnMouseButtonDown(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseMove(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseButtonUp(const FGeometry&,const FPointerEvent&) override;
    virtual FReply OnMouseWheel(const FGeometry&,const FPointerEvent&) override;
	float GetZoom() const { return Zoom; }
	virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(520, 560); }
	virtual void Tick(const FGeometry& Geometry, double CurrentTime, float DeltaTime) override;
	virtual int32 OnPaint(const FPaintArgs& Args, const FGeometry& Geometry, const FSlateRect& CullingRect,
		FSlateWindowElementList& Elements, int32 Layer, const FWidgetStyle& Style, bool bEnabled) const override;

private:
	FJTSNavigationMapFrame Frame;
	FJTSNavigationMapFrame GroundFrame;
	struct FChartHit { FBox2D Bounds; TWeakObjectPtr<const AActor> Target; };
	mutable TArray<FChartHit> ChartHits;
	float Zoom = 2.0f;
	// Independent of the near-surface altimeter, so a fast crossing never waits for that stage.
	float GlobalBlend = 1.f;
	TArray<FVector2D, TInlineAllocator<8>> DepartingMoons;
	FVector2D DepartureAnchor = FVector2D::ZeroVector;
	float GroundBlend = 0.0f;
	bool bInitialized = false;
	bool bFullScreenGroundMap = false;
	double LastTickTime = 0.0;
	FSlateBrush SurfaceBrush;
    FVector2D PointerOrigin=FVector2D::ZeroVector;
    FVector2D LastPointer=FVector2D::ZeroVector;
    FString SelectedWaypoint;
	FVector2D GetGroundCenter(const FVector2D& Size) const;
	double GetGroundRadius(const FVector2D& Size) const;
	FVector2D GetGroundMarkerOffset(const FVector2D& Position, const FVector2D& Size, double Edge) const;
	void PaintFlight(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry, const FLinearColor& Tint) const;
	void PaintGround(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry, const FLinearColor& Tint) const;
	void DrawText(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry, const FSlateFontInfo& Font,
		const FString& Text, const FVector2D& Position, const FLinearColor& Color, ETextJustify::Type Justify) const;
};
