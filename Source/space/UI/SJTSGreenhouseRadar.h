#pragma once

#include "Widgets/SLeafWidget.h"
#include "space/UI/JTSRoomSurvey.h"
#include "EngineUtils.h"
#include "Rendering/DrawElements.h"
#include "Styling/CoreStyle.h"
#include "Components/BoxComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Core/JTSGameState.h"
#include "space/Planets/Mars/JTSB2StorageRack.h"
#include "space/Player/JTSCharacter.h"
#include "space/World/Facility/JTSInteriorZone.h"

class SJTSGreenhouseRadar : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SJTSGreenhouseRadar) {}
        SLATE_ARGUMENT(AJTSInteriorZone*, Zone)
        SLATE_ARGUMENT(AJTSCharacter*, Viewer)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args)
    {
        Room = Args._Zone;
        Viewer = Args._Viewer;
        ForceVolatile(true);
        for (TActorIterator<AActor> It(Room->GetWorld()); It; ++It)
        {
            if (!Room->Contains(It->GetActorLocation())) continue;
            if (auto* Lamp = Cast<AJTSGreenhouseLightZone>(*It); Lamp && Lamp->bUVPanel) Lights.Add(Lamp);
            if (It->ActorHasTag(TEXT("B2Equipment"))) Equipment.Add(*It);
            if (auto* Rack = Cast<AJTSB2StorageRack>(*It)) Racks.Add(Rack);
        }
    }
    FVector2D ComputeDesiredSize(float) const override { return FVector2D(420,410); }
    static FVector2D Button(FVector2D Size, int I)
    {
        return FVector2D(I%2 ? Size.X-26. : 26., Size.Y*(.875-.25*(I/2)));
    }
    FReply OnMouseButtonDown(const FGeometry& G, const FPointerEvent& Event) override
    {
        if (!Viewer.IsValid() || !Viewer->IsCommunicatorFocusedInFirstPerson()
            || Event.GetEffectingButton() != EKeys::LeftMouseButton) return FReply::Unhandled();
        const auto* S = Viewer->GetWorld()->GetGameState<AJTSGameState>();
        if (!S || !S->GetMarsBMBattery().Owns(5)) return FReply::Unhandled();
        const FVector2D P = G.AbsoluteToLocal(Event.GetScreenSpacePosition());
        for (int I=0; I<8; ++I)
            if ((P-Button(G.GetLocalSize(),I)).Size()<26)
            {
                Viewer->ServerActivateBMUV(I);
                return FReply::Handled();
            }
        return FReply::Unhandled();
    }
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        if (!Room.IsValid() || !Viewer.IsValid()) return Layer;
        const auto* State = Room->GetWorld()->GetGameState<AJTSGameState>();
        if (!State) return Layer;
        const auto B = State->GetMarsBMBattery();
        const FVector2D Size = G.GetLocalSize();
        const FVector Extent = Room->Bounds->GetScaledBoxExtent();
        const JTSBDeckMap::FRoomView Map(*Room,*Viewer,Size);
        const auto XY = [&](FVector P) { return Map.Point(P); };
        const auto DeckBox = [&](FVector2D Center, FVector2D Half, FLinearColor Tint)
        {
            const FVector2D D(Half.X,-Half.Y);
            JTSRoomSurvey::Fill(Out,Layer,G,{Map.Local(Center-Half), Map.Local(Center+D),
                Map.Local(Center+Half),Map.Local(Center-D)},Tint);
        };
        const auto Box = [&](FVector2D Center,FVector2D Half,FLinearColor Color, int32 Offset = 1)
        {
            FSlateDrawElement::MakeBox(Out,Layer+Offset,G.ToPaintGeometry(FVector2f(Half*2),
                FSlateLayoutTransform(FVector2f(Center-Half))),FCoreStyle::Get().GetBrush("WhiteBrush"),ESlateDrawEffect::None,Color);
        };
        const FLinearColor Ink(.03f,.14f,.19f), Cyan(.16f,.76f,.87f), Gold(1,.66f,.13f);
        if (B.Owns(4))
        {
            DeckBox(FVector2D::ZeroVector,FVector2D(Extent.X,Extent.Y),Ink);
            DeckBox(FVector2D::ZeroVector,FVector2D(1000,2800),FLinearColor(.07f,.26f,.32f));
            for (int Sign : {-1,1}) DeckBox(FVector2D(0,Sign*(Extent.Y-400)),FVector2D(340,400),Cyan);
            for (auto Ref : Equipment) if (auto* A=Ref.Get())
            {
                auto* Trap = Cast<AJTSInsectTrap>(A);
                auto* Switch = Cast<AJTSLightSwitchBox>(A);
                const bool Active = (Trap && Trap->bActive) || (Switch && Switch->Zone && Switch->Zone->bLit);
                const FLinearColor Color = Active ? FLinearColor::Green : Trap ? FLinearColor(.75f,.34f,1.f) : Switch ? Gold : Cyan;
                Box(XY(A->GetActorLocation()), Trap || Switch ? FVector2D(5,5) : FVector2D(3,3), Color);
            }
            for (auto Ref : Racks) if (Ref.IsValid() && Ref->Rack)
            {
                const auto Half = Ref->GetRackExtent();
                const bool Horizontal = FMath::Abs(Ref->GetActorForwardVector() | Room->GetActorForwardVector()) > .5;
                DeckBox(FVector2D(Room->GetActorTransform().InverseTransformPositionNoScale(Ref->Rack->GetActorLocation())),
                    Horizontal ? FVector2D(Half.X,Half.Y) : FVector2D(Half.Y,Half.X),
                    Ref->bExtended ? Gold : FLinearColor(.36f,.57f,.77f));
            }
        }
        TSet<int32> Alert;
        const bool Blink = FMath::Fmod(State->GetServerWorldTimeSeconds(),.5)<.25;
        if (B.Owns(3))
            for (TActorIterator<AJTSPlanetSurfaceCreature> It(Room->GetWorld()); It; ++It)
            {
                if (!It->IsAlive() || !JTSRoomSurvey::InRange(Viewer->GetActorLocation(), It->GetActorLocation())
                    || !Room->Contains(It->GetActorLocation())) continue;
                const auto* AI = It->FindComponentByClass<UJTSCreatureTacticsComponent>();
                const bool Threat = AI && AI->Posture == EJTSCreaturePosture::Warning;
                const auto Pos = It->GetActorLocation();
                if (Threat && B.Owns(5)) for (auto Ref : Lights) if (Ref.IsValid() && Ref->Contains(Pos)) Alert.Add(Ref->ZoneIndex);
                JTSRoomSurvey::Dot(Out, Layer+2, G, XY(Pos), Threat ? 14.f : 10.f, FLinearColor::Red);
            }
        if (!B.Owns(5) || JTSBDeckMap::FindRoom(Viewer->GetWorld(),Viewer->GetActorLocation()) != Room.Get()) return Layer+4;
        for (auto Ref : Lights) if (const auto* L=Ref.Get())
        {
            const int I = L->ZoneIndex;
            const auto P = Button(Size,I);
            const double Remaining = L->UVReadyAt - State->GetServerWorldTimeSeconds();
            Box(P,FVector2D(23,19), Alert.Contains(I) && Blink ? FLinearColor::Red :
                L->UVActive() ? FLinearColor(.38f,.16f,.95f) : Remaining>0 ? FLinearColor(.22f,.24f,.25f) : FLinearColor(.009f,.05f,.08f), 3);
            const auto Label = FString::Printf(TEXT("%c%d"),I%2 ? 'R':'L',I/2+1);
            FSlateDrawElement::MakeText(Out,Layer+4,G.ToPaintGeometry(FVector2f(45,32),FSlateLayoutTransform(FVector2f(P-FVector2D(14,12)))),
                FText::FromString(Label),FCoreStyle::GetDefaultFontStyle("Bold",15),ESlateDrawEffect::None,Alert.Contains(I) ? Gold : Cyan);
        }
        return Layer+6;
    }
private:
    TWeakObjectPtr<AJTSInteriorZone> Room;
    TWeakObjectPtr<AJTSCharacter> Viewer;
    TArray<TWeakObjectPtr<AJTSGreenhouseLightZone>> Lights;
    TArray<TWeakObjectPtr<AJTSB2StorageRack>> Racks;
    TArray<TWeakObjectPtr<AActor>> Equipment;
};
