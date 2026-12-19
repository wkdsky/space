#pragma once

#include "CoreMinimal.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"

namespace JTSRoomSurvey
{
    inline void Dot(FSlateWindowElementList& Elements, int32 Layer, const FGeometry& Geometry,
        FVector2D Center, float Diameter, FLinearColor Tint)
    {
        static const FSlateRoundedBoxBrush Disc(FLinearColor::White);
        FSlateDrawElement::MakeBox(Elements, Layer, Geometry.ToPaintGeometry(FVector2f(Diameter, Diameter),
            FSlateLayoutTransform(FVector2f(Center - FVector2D(Diameter * .5f)))), &Disc, ESlateDrawEffect::None, Tint);
    }

    constexpr double BiologyRadiusCm = 1500.;
    inline bool InRange(const FVector& Viewer, const FVector& Target)
    {
        return FVector::DistSquared(Viewer, Target) <= FMath::Square(BiologyRadiusCm);
    }
}
