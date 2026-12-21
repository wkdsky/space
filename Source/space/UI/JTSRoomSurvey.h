#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "space/UI/JTSBDeckMap.h"

namespace JTSRoomSurvey
{
    inline void Dot(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
        FVector2D Center, float Diameter, FLinearColor Tint)
    {
        static const FSlateRoundedBoxBrush Disc(FLinearColor::White);
        FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(FVector2f(Diameter, Diameter),
            FSlateLayoutTransform(FVector2f(Center - FVector2D(Diameter * .5f)))), &Disc, ESlateDrawEffect::None, Tint);
    }

    inline void Fill(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G,
        const TArray<FVector2D>& Points, FLinearColor Color)
    {
        TArray<FSlateVertex> Vertices;
        TArray<SlateIndex> Indices;
        for (const auto& P : Points)
            Vertices.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(G.GetAccumulatedRenderTransform(),
                FVector2f(P), FVector2f(.5f,.5f), Color.ToFColor(true)));
        for (int32 I = 1; I+1 < Points.Num(); ++I)
            Indices.Append({0, static_cast<SlateIndex>(I), static_cast<SlateIndex>(I+1)});
        const auto* Brush = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        FSlateDrawElement::MakeCustomVerts(Out, Layer, Brush->GetRenderingResource(), Vertices, Indices, nullptr, 0, 0);
    }

    inline void Player(FSlateWindowElementList& Out, int32 Layer, const FGeometry& G,
        FVector2D Center, FVector2D Heading, double Radius = 14.)
    {
        const FVector2D D = Heading.GetSafeNormal();
        const FVector2D Right(-D.Y,D.X);
        auto Chevron = [&](double R, FLinearColor Color, int32 Z)
        {
            const auto Nose = Center + D * R;
            const auto Tail = Center - D * (.76 * R);
            Fill(Out, Z, G, {Nose,Tail + Right * (.72*R), Center - D * (.42*R),Tail - Right * (.72*R)}, Color);
        };
        Chevron(Radius+6., FLinearColor(.002f,.013f,.023f), Layer);
        Chevron(Radius+2., FLinearColor(.87f,1.f,1.f), Layer+1);
        Chevron(Radius-1.8, FLinearColor(.015f,.83f,.75f), Layer+2);
    }

    constexpr double BiologyRadiusCm = 1500.;
    inline bool InRange(const FVector& Viewer, const FVector& Target)
    {
        return FVector::DistSquared(Viewer, Target) <= FMath::Square(BiologyRadiusCm);
    }
}
