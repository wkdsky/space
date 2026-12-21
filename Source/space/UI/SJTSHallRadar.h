#pragma once
#include "Widgets/SLeafWidget.h"
#include "space/UI/JTSRoomSurvey.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "Components/BoxComponent.h"
#include "EngineUtils.h"
#include "Rendering/DrawElements.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Core/JTSGameState.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/World/Facility/JTSInteriorZone.h"

/** Geometry is sampled from the placed fixtures in the local deck frame. */
class SJTSHallRadar : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSHallRadar) {}
        SLATE_ARGUMENT(AJTSInteriorZone*, Zone)
        SLATE_ARGUMENT(AJTSCharacter*, Character)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Zone=Args._Zone;
        Character=Args._Character;
        ForceVolatile(true);
        if (!Zone.IsValid()) return;
        for (TActorIterator<AActor> It(Zone->GetWorld()); It; ++It)
        {
            if (It->ActorHasTag(TEXT("HallRadarRack")) || It->ActorHasTag(TEXT("HallRadarControl"))) Outlines.Add(*It);
            if (!Zone->Contains(It->GetActorLocation())) continue;
            if (It->IsA<AJTSControlTerminal>()) Terminals.Add(*It);
            if (auto* Device=Cast<AJTSFacilityController>(*It); Device && Device->ActorHasTag(TEXT("HallFan"))) Fans.Add(Device);
        }
    }
    void Sample(const FVector& Position)
    {
        Viewer=Position;
        Blips.Reset();
        const auto* State = Zone.IsValid() ? Zone->GetWorld()->GetGameState<AJTSGameState>() : nullptr;
        bBio = State && State->GetMarsBMBattery().Owns(0);
        bPlan = State && State->GetMarsBMBattery().Owns(1);
        bKey = State && State->GetMarsBMBattery().Owns(2);
        if (bBio)
            for (TActorIterator<AJTSPlanetSurfaceCreature> It(Zone->GetWorld()); It; ++It)
                if (It->IsAlive() && JTSRoomSurvey::InRange(Viewer, It->GetActorLocation()) && Zone->Contains(It->GetActorLocation()))
                    Blips.Add(It->GetActorLocation());
        Invalidate(EInvalidateWidgetReason::Paint);
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(420,410); }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        if (!Zone.IsValid() || !Character.IsValid()) return Layer;
        const JTSBDeckMap::FRoomView Map(*Zone,*Character,G.GetLocalSize());
        auto XY=[&](const FVector& W) { return Map.Point(W); };
        auto Rect=[&](const FTransform& T,double X,double Y)
        {
            TArray<FVector2D> Pts;
            for (auto P:{FVector(-X,-Y,0),FVector(X,-Y,0),FVector(X,Y,0),FVector(-X,Y,0),FVector(-X,-Y,0)})
                Pts.Add(XY(T.TransformPositionNoScale(P)));
            FSlateDrawElement::MakeLines(Out,Layer+1,G.ToPaintGeometry(),Pts,ESlateDrawEffect::None,FLinearColor(.22f,.65f,.75f),true,2);
        };
        auto Mark=[&](const FVector& Where,FLinearColor Color,float Width)
        {
            JTSRoomSurvey::Dot(Out,Layer+2,G,XY(Where),Width,Color);
        };
        if (bPlan)
        {
            for (auto Ref:Outlines) if (const auto* A=Ref.Get())
                Rect(A->GetActorTransform(),50*A->GetActorScale3D().X,50*A->GetActorScale3D().Y);
            for (auto Ref:Terminals) if (const auto* Device=Ref.Get())
                Mark(Device->GetActorLocation(), FLinearColor(.27f,.72f,1.f), 10);
        }
        if (bPlan || bKey)
            for (auto Ref:Fans) if (const auto* Fan=Ref.Get())
                Mark(Fan->GetActorLocation(), Fan->bActive ? FLinearColor::Green :
                    bKey ? FLinearColor(1.f,.62f,.1f) : FLinearColor(.46f,.53f,.6f), 9);
        for (const auto& P:Blips) Mark(P,FLinearColor(1.f,.045f,.045f),10);
        return Layer+5;
    }
private:
    TWeakObjectPtr<AJTSInteriorZone> Zone;
    TWeakObjectPtr<AJTSCharacter> Character;
    bool bBio = false, bPlan = false, bKey = false;
    TArray<TWeakObjectPtr<AActor>> Terminals;
    TArray<TWeakObjectPtr<AJTSFacilityController>> Fans;
    TArray<TWeakObjectPtr<AActor>> Outlines;
    TArray<FVector> Blips;
    FVector Viewer=FVector::ZeroVector;
};

