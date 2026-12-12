#pragma once
#include "Widgets/SLeafWidget.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Rendering/DrawElements.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSInteriorZone.h"

/** Geometry is sampled from the placed fixtures in the local deck frame. */
class SJTSHallRadar : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSHallRadar) {}
        SLATE_ARGUMENT(AJTSInteriorZone*, Zone)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Zone=Args._Zone;
        if (!Zone.IsValid()) return;
        for (TActorIterator<AActor> It(Zone->GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TEXT("HallRadarRack")) || It->ActorHasTag(TEXT("HallRadarControl"))) Outlines.Add(*It);
            if (auto* Device=Cast<AJTSFacilityController>(*It))
            {
                if (Device->ActorHasTag(TEXT("HallFan"))) Fans.Add(Device);
                if (Device->ActorHasTag(TEXT("HallBioData"))) Bio=Device;
                if (Device->ActorHasTag(TEXT("HallPlanData"))) Plan=Device;
            }
        }
    }
    void Sample(const FVector& Position)
    {
        Viewer=Position;
        Blips.Reset();
        if (Bio.IsValid() && Bio->bActive && Zone.IsValid())
            for (TActorIterator<AJTSPlanetSurfaceCreature> It(Zone->GetWorld()); It; ++It)
                if ((It->ActorHasTag(TEXT("BioLouseAdult")) || It->ActorHasTag(TEXT("BioLouseYoung"))) && It->IsAlive())
                    Blips.Add(It->GetActorLocation());
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    FText Caption() const
    {
        return Bio.IsValid() && Bio->bActive
            ? NSLOCTEXT("JTS","HallLouseEntry","生化虱 · 半盲听声，咬伤较轻。成年虱不怕风，在台边打底。幼虱逐层攀上，强风可将其驱离。")
            : NSLOCTEXT("JTS","HallSurveyEmpty","B1 孢子培养与样本初筛大厅 · 生物与地形数据可在入口兑换。");
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(420,370); }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        if (!Zone.IsValid()) return Layer;
        const FVector E=Zone->Bounds->GetScaledBoxExtent();
        const FVector2D Size=G.GetLocalSize();
        const double Scale=.46*FMath::Min(Size.X/E.X,Size.Y/E.Y);
        auto XY=[&](const FVector& W)
        {
            const FVector P=Zone->GetActorTransform().InverseTransformPositionNoScale(W);
            return Size*.5+FVector2D(P.X,-P.Y)*Scale;
        };
        auto Rect=[&](const FTransform& T,double X,double Y)
        {
            TArray<FVector2D> Pts;
            for (auto P:{FVector(-X,-Y,0),FVector(X,-Y,0),FVector(X,Y,0),FVector(-X,Y,0),FVector(-X,-Y,0)})
                Pts.Add(XY(T.TransformPositionNoScale(P)));
            FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),Pts,ESlateDrawEffect::None,FLinearColor(.22f,.65f,.75f),true,2);
        };
        auto Mark=[&](const FVector& Where,FLinearColor Color,float Width)
        {
            const FVector2D P=XY(Where);
            const TArray<FVector2D> Dots={P-FVector2D(1,0),P+FVector2D(1,0)};
            FSlateDrawElement::MakeLines(Out,Layer+2,G.ToPaintGeometry(),Dots,ESlateDrawEffect::None,Color,true,Width);
        };
        if (Plan.IsValid() && Plan->bActive)
        {
            Rect(Zone->GetActorTransform(),E.X,E.Y);
            for (auto Ref:Outlines) if (const auto* A=Ref.Get())
                Rect(A->GetActorTransform(),50*A->GetActorScale3D().X,50*A->GetActorScale3D().Y);
            for (auto Ref:Fans) if (const auto* Fan=Ref.Get())
                Mark(Fan->GetActorLocation(),Fan->bActive?FLinearColor::Green:FLinearColor::Red,9);
        }
        for (const auto& P:Blips) Mark(P,FLinearColor(1.f,.12f,.12f),4);
        Mark(Viewer,FLinearColor::White,6);
        return Layer+2;
    }
private:
    TWeakObjectPtr<AJTSInteriorZone> Zone;
    TWeakObjectPtr<AJTSFacilityController> Bio,Plan;
    TArray<TWeakObjectPtr<AJTSFacilityController>> Fans;
    TArray<TWeakObjectPtr<AActor>> Outlines;
    TArray<FVector> Blips;
    FVector Viewer=FVector::ZeroVector;
};

