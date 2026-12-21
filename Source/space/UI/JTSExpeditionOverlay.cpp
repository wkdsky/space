#include "space/UI/JTSExpeditionOverlay.h"
#include "Blueprint/UserWidget.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Fonts/FontMeasure.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/PlayerController.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "space/Core/JTSGameState.h"
#include "space/Components/JTSSpacecraftDurabilityComponent.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/World/JTSSpaceEncounterUnit.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/World/Facility/JTSFacilityHazard.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "Components/BoxComponent.h"

bool FJTSExpeditionOverlay::CanShowShipInfo(const APawn* Pawn)
{
    if (!IsValid(Pawn)) return false;
    if (Pawn->IsA<AJTSSpacecraftActor>()) return true;
    const auto* Viewer = Cast<AJTSCharacter>(Pawn);
    return Viewer && (Viewer->IsBoarded() ||
        (Viewer->HasCommunicatorInHand() && !Viewer->IsCommunicatorFocusedInFirstPerson()));
}

int32 FJTSExpeditionOverlay::Paint(const UUserWidget* W,const FGeometry& G,FSlateWindowElementList& E,int32 L)
{
    auto* PC=W->GetOwningPlayer(); if (!PC) return L;
    const auto* GS=W->GetWorld()->GetGameState<AJTSGameState>(); const auto* Ship=GS?GS->GetActiveSpacecraft():nullptr;
    const FVector2D Size=G.GetLocalSize();
    auto Text=[&](const FString& S,FVector2D P,FLinearColor Color=FLinearColor::White)
    { FSlateDrawElement::MakeText(E,L+1,G.ToPaintGeometry(FVector2D(500,30),FSlateLayoutTransform(P)),S,FCoreStyle::GetDefaultFontStyle(TEXT("Regular"),16),ESlateDrawEffect::None,Color); };
    auto Point=[&](FVector P,FVector2D& Out) { return UWidgetLayoutLibrary::ProjectWorldLocationToWidgetPosition(PC,P,Out,true); };
    if (GS && GS->GetSolarHeat().IsTerminal())
    {
        const auto& Melt = GS->GetSolarHeat();
        const double Age = Melt.SwallowSeconds(GS->GetSynchronizedServerTimeSeconds());
        // The HDR camera effect owns contact. Fade only after the incandescent peak.
        if (Age < 1.04) return L;
        const float Fade = FMath::SmoothStep(1.04, 2.28, Age);
        const float Settle = FMath::SmoothStep(1.45, Melt.SwallowDuration, Age);
        auto Shade = [&](FLinearColor Night)
        {
            const FLinearColor Ember = FMath::Lerp(FLinearColor(1.f,.53f,.135f,Fade),
                FLinearColor(.16f,.014f,.001f,Fade),Fade);
            return FMath::Lerp(Ember,Night,Settle);
        };
        TArray<FSlateGradientStop> Sky;
        Sky.Emplace(FVector2f(0,0), Shade(FLinearColor(.004f,.004f,.008f)));
        Sky.Emplace(FVector2f(0,Size.Y*.51), Shade(FLinearColor(.018f,.009f,.008f)));
        Sky.Emplace(FVector2f(0,Size.Y), Shade(FLinearColor(.052f,.012f,.003f)));
        FSlateDrawElement::MakeGradient(E,L,G.ToPaintGeometry(),MoveTemp(Sky),Orient_Horizontal);
        if (Age < 2.25) return L;

        const auto Measure = FSlateApplication::Get().GetRenderer()->GetFontMeasureService();
        const float Scale = FMath::Clamp(float(Size.X / 1260.), .55f, 1.f);
        const double Clock = GS->GetSynchronizedServerTimeSeconds();
        const auto* White = FCoreStyle::Get().GetBrush(TEXT("WhiteBrush"));
        for (int32 I = 1; I <= 31; ++I)
        {
            const double Y = FMath::Frac(I*.381966 + Clock*(.018+.003*(I%7)));
            const double X = FMath::Frac(I*.754878) + .009*FMath::Sin(.64*Clock+I);
            if (FMath::Abs(X-.5)<.3 && FMath::Abs(Y-.5)<.15) continue;
            const float Alpha = Settle * FMath::Sin(PI*Y) * (.22f+.13f*FMath::Sin(Clock*1.5+I));
            const float D = Scale*(1.1f+.48f*(I%4));
            FSlateDrawElement::MakeBox(E,L+1,G.ToPaintGeometry(FVector2D(D,D*1.35f),
                FSlateLayoutTransform(FVector2D(X*Size.X,(1.-Y)*Size.Y))),White,
                ESlateDrawEffect::None,FLinearColor(1.f,.28f,.036f,Alpha));
        }
        const float Half = 129.f*Scale*FMath::SmoothStep(2.35,3.08,Age);
        if (Half > 0.f)
        {
            TArray<FSlateGradientStop> Rule;
            Rule.Emplace(FVector2f(0,0),FLinearColor(1.f,.38f,.09f,0.f));
            Rule.Emplace(FVector2f(Half,0),FLinearColor(1.f,.54f,.17f,.8f*Settle));
            Rule.Emplace(FVector2f(Half*2,0),FLinearColor(1.f,.38f,.09f,0.f));
            FSlateDrawElement::MakeGradient(E,L+1,G.ToPaintGeometry(FVector2D(Half*2,1.25),
                FSlateLayoutTransform(Size*.5+FVector2D(-Half,9.*Scale))),MoveTemp(Rule),Orient_Vertical);
        }
        auto Center = [&](const FString& Line, FName Face, int32 Points, float Offset, FLinearColor Tint)
        {
            const auto Font = FCoreStyle::GetDefaultFontStyle(Face, FMath::RoundToInt(Points * Scale));
            const FVector2D Extent = Measure->Measure(Line,Font);
            const FVector2D Pos = (Size - Extent) * .5 + FVector2D(0,Scale * (Offset + 9.f*(1.f-Tint.A)));
            FSlateDrawElement::MakeText(E,L+1,G.ToPaintGeometry(Extent,FSlateLayoutTransform(Pos)),
                Line,Font,ESlateDrawEffect::None,Tint);
        };
        Center(TEXT("光球熔毁 · 全队远征结束"),TEXT("Bold"),34,-28,
            FLinearColor(1.f,.66f,.34f,FMath::SmoothStep(2.25,3.1,Age)));
        Center(TEXT("飞船失能并被太阳吞没 · 当前远征存档已终结"),TEXT("Regular"),17,34,
            FLinearColor(.88f,.78f,.68f,FMath::SmoothStep(2.65,Melt.SwallowDuration,Age)));
        return L+1;
    }
    if (!PC->GetPawn()) return L;
    const bool bShowShip = CanShowShipInfo(PC->GetPawn());
    if (Ship && bShowShip)
        if (const auto* H=Ship->FindComponentByClass<UJTSSpacecraftDurabilityComponent>())
        {
            const float Fraction=FMath::Clamp(H->Hull/FMath::Max(1.f,H->MaximumHull),0.f,1.f);
            const FVector2D P(Size.X*.5-140,38);
            FSlateDrawElement::MakeBox(E,L,G.ToPaintGeometry(FVector2D(280,8),FSlateLayoutTransform(P)),FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,FLinearColor(.08f,.09f,.1f,.85f));
            FSlateDrawElement::MakeBox(E,L+1,G.ToPaintGeometry(FVector2D(280*Fraction,8),FSlateLayoutTransform(P)),FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,Fraction<.3f?FLinearColor(1,.2f,.1f):FLinearColor(.4f,.8f,.75f));
            Text(H->bDisabled?(PC->GetPawn()==Ship?TEXT("飞船失能 · 按 R 重构"):TEXT("飞船失能 · 靠近船体按 E 重构")):FString::Printf(TEXT("船体 %.0f / %.0f"),H->Hull,H->MaximumHull),P+FVector2D(0,12));
            const auto Band = GS->GetSolarHeat().Band;
            if (Band == EJTSSolarBand::Warning)
                Text(TEXT("太阳高温预警 · 请转向"), P+FVector2D(0,34), FLinearColor(1,.58f,.08f));
            else if (Band == EJTSSolarBand::Scorch)
                Text(H->EstimatedSurvivalSeconds > 0.f && !H->bDisabled
                    ? FString::Printf(TEXT("船体过热 · 预计 %.1f 秒失能"), H->EstimatedSurvivalSeconds)
                    : FString(TEXT("船体过热 · 耐久损失中")), P+FVector2D(0,34), FLinearColor(1,.32f,.06f));
            else if (!H->bDisabled && H->EstimatedSurvivalSeconds>0) Text(FString::Printf(TEXT("持续受击：预计 %.0f 秒失能"),H->EstimatedSurvivalSeconds),P+FVector2D(0,34),FLinearColor(1,.5f,.2f));
        }
    for(TActorIterator<AJTSPlanetSurfaceCreature> It(W->GetWorld());It;++It)
    {
        const auto* T=It->FindComponentByClass<UJTSCreatureTacticsComponent>();
        const auto* Health=It->FindComponentByClass<UJTSHealthComponent>();
        if(!T || !Health || Health->IsDead() || FVector::DistSquared(It->GetActorLocation(),PC->GetPawn()->GetActorLocation())>FMath::Square(1400.f)) continue;
        if(T->Posture==EJTSCreaturePosture::Warning)
        {
            TArray<FVector2D> Ring;
            for(int32 I=0;I<=24;++I) { FVector2D P; if(Point(It->GetActorLocation()+It->GetActorUpVector()*8+(It->GetActorForwardVector()*FMath::Cos(I*2*PI/24)+It->GetActorRightVector()*FMath::Sin(I*2*PI/24))*180,P)) Ring.Add(P); }
            if(Ring.Num()>2) FSlateDrawElement::MakeLines(E,L+1,G.ToPaintGeometry(),Ring,ESlateDrawEffect::None,FLinearColor(.85f,.5f,.2f,.85f),true,3);
        }
    }
    const auto* Perception = W->GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    if (const auto* Character = Cast<AJTSCharacter>(PC->GetPawn()); Perception && Character)
    {
        if (UJTSMarsPerceptionSubsystem::IsSubmerged(Character))
        {
            FSlateDrawElement::MakeBox(E, L, G.ToPaintGeometry(), FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),
                ESlateDrawEffect::None, FLinearColor(.10f, .36f, .72f, .18f));
            const FString Warning = NSLOCTEXT("JTS", "MarsHypothermiaStatus",
                "落水失温 · 武器已禁用").ToString();
            const auto Font = FCoreStyle::GetDefaultFontStyle(TEXT("Regular"), 16);
            const FVector2D WarningSize = FSlateApplication::Get().GetRenderer()->GetFontMeasureService()->Measure(Warning, Font);
            const FVector2D Position((Size.X - WarningSize.X) * .5, Size.Y * .72);
            const FVector2D Padding(12., 6.);
            FSlateDrawElement::MakeBox(E, L + 1,
                G.ToPaintGeometry(WarningSize + Padding * 2., FSlateLayoutTransform(Position - Padding)),
                FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")), ESlateDrawEffect::None, FLinearColor(.02f, .08f, .16f, .8f));
            FSlateDrawElement::MakeText(E, L + 2, G.ToPaintGeometry(WarningSize, FSlateLayoutTransform(Position)),
                Warning, Font, ESlateDrawEffect::None, FLinearColor(.78f, .92f, 1.f));
        }
        if (Perception->GetWaistLampMultiplier(Character) < 1)
        {
            const float Time = W->GetWorld()->GetTimeSeconds();
            for (int32 I = 0; I < 24; ++I)
            {
                const FVector2D P = Size*.5 + FVector2D(FMath::Sin(Time*3+I*2.4f)*Size.X*.38, FMath::Cos(Time*4+I*1.7f)*Size.Y*.35);
                FSlateDrawElement::MakeBox(E,L+1,G.ToPaintGeometry(FVector2D(24+I%3*8,9),FSlateLayoutTransform(P)),FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,FLinearColor(.17f,.14f,.1f,.75f));
            }
            Text(TEXT("绒蛾遮挡 · 关闭腰灯"),FVector2D(Size.X*.5-100,Size.Y*.65),FLinearColor(1,.8f,.5f));
        }
        const float Density = Perception->GetFogDensity(AJTSFacilityHazard::GetSporeSampleLocation(*Character));
        if (Density > 0)
            FSlateDrawElement::MakeBox(E,L,G.ToPaintGeometry(Size,FSlateLayoutTransform()),FCoreStyle::Get().GetBrush(TEXT("WhiteBrush")),ESlateDrawEffect::None,FLinearColor(.65f,.62f,.48f,.24f * Density));
    }
    for(TActorIterator<AJTSFacilityHazard> It(W->GetWorld());It;++It)
    {
        const FVector Local=It->GetActorTransform().InverseTransformPosition(PC->GetPawn()->GetActorLocation()).GetAbs();
        const FVector Extent=It->Bounds->GetUnscaledBoxExtent();
        if(Local.X>Extent.X || Local.Y>Extent.Y || Local.Z>Extent.Z) continue;
        if(It->bWarning && It->Kind!=EJTSFacilityHazardKind::DustSweep) Text(It->Kind==EJTSFacilityHazardKind::IceLoad?TEXT("冰面开裂 · 立即分散"):TEXT("落冰预警 · 离开此处"),FVector2D(Size.X*.5-110,Size.Y*.6),FLinearColor(1,.5f,.2f));
    }
    if (!bShowShip) return L+2;
    struct FTeam { FBox2D Box=FBox2D(ForceInit); bool bRay=false,bHostile=false; };
    TMap<int32,FTeam> Teams;
    for (TActorIterator<AJTSSpaceEncounterUnit> It(W->GetWorld());It;++It)
    {
        FVector2D P; if (!Point(It->GetActorLocation(),P) || It->bIsSalvage) continue;
        auto& T=Teams.FindOrAdd(It->TeamId); T.Box+=P; T.bRay=It->bLightSailRay; T.bHostile|=It->bHostile;
        if (It->bHeating && Ship) { FVector2D Heat; if (Point(It->HeatPoint,Heat)) Text(TEXT("◎ 热斑 · 改变航向"),Heat,FLinearColor(1,.3f,.1f)); }
    }
    for (const auto& Pair:Teams)
    {
        const auto& T=Pair.Value; const FVector2D Center=T.Box.GetCenter(); const double R=FMath::Max(Size.Y*.02,T.Box.GetExtent().Size()+12);
        TArray<FVector2D> Ring; for(int I=0;I<=32;++I) Ring.Add(Center+FVector2D(FMath::Cos(I*2*PI/32),FMath::Sin(I*2*PI/32))*R);
        FLinearColor Color=T.bRay?FLinearColor(1,.7f,.25f):FLinearColor(.8f,.85f,.9f); Color.A=T.bHostile?.5f+.5f*FMath::Sin(W->GetWorld()->GetTimeSeconds()*5):.45f;
        FSlateDrawElement::MakeLines(E,L+1,G.ToPaintGeometry(),Ring,ESlateDrawEffect::None,Color,true,2);
    }
    return L+2;
}
