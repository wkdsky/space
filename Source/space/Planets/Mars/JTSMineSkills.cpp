#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/JTSReclaimEcology.h"
#include "space/Components/JTSNewIndicatorComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Player/JTSCharacter.h"
#include "Engine/StaticMeshActor.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "Components/StaticMeshComponent.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "Engine/World.h"
#include "Components/WidgetComponent.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

void AJTSMineSettlement::PublishSkills()
{
    const auto& Current = State().Skills;
    const FString& Id=Expedition->GetSnapshot().ExpeditionId;
    const bool Changed=WorkshopScope.IsEmpty() || (!Id.IsEmpty() && WorkshopScope!=Id);
    if(Changed)WorkshopScope=Id.IsEmpty()?FGuid::NewGuid().ToString(EGuidFormats::Digits):Id;
    if (!Changed && Skills.Levels == Current.Levels) return;
    const auto Previous = Skills;
    Skills = Current;
    ForceNetUpdate();
    OnRep_Skills(Previous);
}

void AJTSMineSettlement::OnRep_Skills(const FJTSReclaimSkillState& Previous)
{
    RefreshFacilities();
    bool Reset = false;
    for (const auto& Node : FJTSReclaimSkill::All())
    {
        const int32 Rank = Skills.Level(Node.Id);
        if (Rank > Previous.Level(Node.Id)) OnReclaimSkillUnlocked.Broadcast(Node.Id, Rank);
        Reset |= Rank < Previous.Level(Node.Id);
    }
    if (Reset) RefreshTurners();
}

void AJTSMineSettlement::HandleTurnerUnlock(int32 Id, int32 /*Rank*/)
{
    if (Id == 53 || Id == 54 || Id == 55 || Id == 56 || Id == 58) RefreshTurners();
}

void AJTSMineSettlement::RefreshTurners()
{
    for (auto& Cart : ReclaimTurners)
        if (Cart.IsValid()) Cart->ApplyReclaimAppearance(*this);
}

void AJTSWindrowTurner::ApplyReclaimAppearance(AJTSMineSettlement& Mine)
{
    ReclaimMine = &Mine;
    const bool Ride = Mine.IsSkillUnlocked(53);
    const bool Tracked = Mine.IsSkillUnlocked(54);
    const int32 Wide = Mine.GetSkillLevel(55);
    const int32 Twin = Mine.GetSkillLevel(56);
    const int32 Giant = Mine.GetSkillLevel(58);
    const FName Roller(Giant ? TEXT("RH.Giant") : Twin ? TEXT("RH.Twin") : Wide ? TEXT("RH.Wide") : TEXT("RH.Single"));

    // Keep the BP's original seated chassis, controls and animated wheels.
    // All kits share its interaction and steering boxes, never its old drum.
    TInlineComponentArray<UStaticMeshComponent*> Original(this);
    for (auto* Mesh : Original)
    {
        if (Mesh == HeadlightBeam) continue;
        const FString Name = Mesh->GetName();
        const bool Steering = Mesh->ComponentHasTag(TEXT("SteeringWheel")) || Name.StartsWith(TEXT("Grip0"));
        Mesh->SetVisibility(Ride && !Name.StartsWith(TEXT("Drum")) && (!Tracked || Steering));
    }
    TArray<AActor*> Parts;
    GetAttachedActors(Parts);
    for (AActor* Part : Parts)
    {
        auto* Model = Cast<AStaticMeshActor>(Part);
        if (!Model || !Model->ActorHasTag(TEXT("RH.TurnerPart"))) continue;
        // When both branches are owned, keep a second toothed row behind
        // the giant head. A late width purchase applies to either head.
        const bool SecondRow = Giant && Twin && Model->ActorHasTag(TEXT("RH.Wide"));
        const bool Head = Model->ActorHasTag(Roller) || SecondRow;
        const bool Body = Model->ActorHasTag(Tracked ? TEXT("RH.Track") : TEXT("RH.Push"));
        auto* Mesh = Model->GetStaticMeshComponent();
        Mesh->SetVisibility(Head || (Body && (Tracked || !Ride)));
        if (Head)
        {
            const auto Drum = Reclaim::FRoller::For(Mine.Skills);
            const double Offset = SecondRow ? 79. : Drum.HeadOffset - 46.;
            Mesh->SetRelativeScale3D(FVector(1., Drum.MeshScale, 1.));
            Mesh->SetRelativeLocation(FVector(Offset, 0., 0.));
        }
    }
}

FString AJTSMineSettlement::PurchaseSkill(int32 Id, int32 ExpectedLevel)
{
    const auto* Node = FJTSReclaimSkill::Find(Id);
    if (!HasAuthority() || !Expedition.IsValid() || !Node || !Flag(Breach)) return TEXT("终端不可用");
    Expedition->AdvanceMarsBMBattery();
    auto& Snapshot = Expedition->GetMutableSnapshot();
    auto& Battery = Snapshot.MarsBMBattery;
    auto& Mine = Snapshot.Mine;
    auto& Tree = Mine.Skills;
    Tree.MergeBattery(Battery);
    const int32 Rank = Tree.Level(Id);
    if (Rank != ExpectedLevel) return TEXT("等级已变化，请重新选择");
    if (Node->AtCap(Rank)) return TEXT("已满级");
    if (!Tree.MeetsRequirements(*Node)) return TEXT("前置条件未满足");
    const auto Fee = Node->Price(Rank);
    if (!Battery.CanSpendKg(Fee.X)) return TEXT("蠕窝不足");
    if (!Mine.SpendParts(Fee.Y)) return TEXT("机器人零件不足");

    // The parts debit is the last fallible operation. Publish only after both debits and the level change.
    Battery.DebitKg(Fee.X);
    Tree.Levels[Id] = Rank + 1;
    Tree.MergeBattery(Battery);
    if (!Battery.HasFuel()) Snapshot.FacilityFlagIds.Remove(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
    Expedition->SyncProgression();
    PublishSkills();
    UpdateStations();
    Expedition->RequestSave();
    return FString::Printf(TEXT("%s  ·  Lv.%d"), Node->Name, Rank + 1);
}


// Slots are physical endpoints. Slot 152 is the second expansion, 701..705
// are independent readers of the same five-level chain.
bool AJTSMineSettlement::IsFacilityActive(int32 Slot) const
{
    if (Slot >= 701 && Slot <= 705) return GetSkillLevel(7) >= Slot - 700;
    if (Slot == 52 || Slot == 152) return IsSkillUnlocked(15) && GetSkillLevel(52) >= (Slot == 52 ? 1 : 2);
    if (Slot == 53) return IsSkillUnlocked(53) || IsSkillUnlocked(55);
    return IsSkillUnlocked(Slot);
}

FString AJTSMineSettlement::WorkshopKey(int32 Device) const
{
    // Replicate the scope with the skills. GameState can arrive later on a joining client.
    if(WorkshopScope.IsEmpty())return {};
    FString Key=WorkshopScope+TEXT("/H02/");
    if(Device>=0)return Key+FString::Printf(TEXT("Device/%d"),Device);
    bool Active=false;
    for(const auto& Node:FJTSReclaimSkill::All())
    {
        if(FCString::Strcmp(Node.Track,TEXT("r1")) && FCString::Strcmp(Node.Track,TEXT("r2")))continue;
        const int Rank=Skills.Level(Node.Id);
        if(!Rank)continue;
        Active=true;
        Key+=FString::Printf(TEXT("%d.%d/"),Node.Id,Rank);
    }
    return Active?Key:FString();
}

FString AJTSMineSettlement::FacilityKey(int32 Slot) const
{
    const auto* GS = GetWorld()->GetGameState<AJTSGameState>();
    const FString Id = GS ? GS->GetExpeditionId() : FString();
    if (Slot == 47) return Id + TEXT("/BioProcessor/47");
    if (Slot == 53)
        return Id + FString::Printf(TEXT("/Turners/%d/%d/%d/%d/%d"), GetSkillLevel(53), GetSkillLevel(54),
            GetSkillLevel(55), GetSkillLevel(56), GetSkillLevel(58));
    return Id + FString::Printf(TEXT("/Reclaim/%d/%d"), Slot, Slot == 49 ? GetSkillLevel(15) : 0);
}

void AJTSMineSettlement::ReadFacility(AJTSCharacter& Player, int32 Slot) const
{
    if (!HasAuthority() || !IsFacilityActive(Slot)) return;
    if (auto* PC = Cast<AJTSPlayerController>(Player.GetController()))
        PC->ClientReadFacilityUpdate(FacilityKey(Slot));
}

void AJTSMineStation::RefreshReadings()
{
    if (!IsReclaimPanel() || Slot != 49)
    {
        RefreshField();
        return;
    }
    if (GetNetMode() == NM_DedicatedServer) return;
    const bool Visible = Shown && FacilityAvailable() && Readings.Num() == 4;
    if (Census)
    {
        Census->SetVisibility(Visible);
        if (!Visible) Census->SetComponentTickEnabled(false);
    }
    if (!Visible) return;
    if (!Census)
    {
        // The touch plane's X points up the tilted glass, Z points out.
        // Cover just the baked sample rows below the original illuminated header.
        Census = NewObject<UWidgetComponent>(this);
        Census->SetupAttachment(GetRootComponent());
        Census->SetAbsolute(false, false, true);
        Census->SetWidgetSpace(EWidgetSpace::World);
        Census->SetWindowFocusable(false);
        Census->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Census->SetGenerateOverlapEvents(false);
        Census->SetCanEverAffectNavigation(false);
        Census->SetCastShadow(false);
        Census->SetBlendMode(EWidgetBlendMode::Opaque);
        Census->SetManuallyRedraw(true);
        Census->SetDrawSize(FVector2D(992,340));
        Census->SetRelativeScale3D(FVector(.25));
        Census->RegisterComponent();
        Census->SetTickMode(ETickMode::Disabled); // RequestRenderUpdate wakes one draw.
        const FVector Vertical = GetActorForwardVector(), Normal = GetActorUpVector();
        Census->SetWorldLocationAndRotation(GetActorLocation() - 13. * Vertical - 1.5 * Normal,
            FRotationMatrix::MakeFromXZ(Normal, Vertical).ToQuat());
    }

    const int32 Larvae = Readings[0], Adults = Readings[1], Limit = FMath::Max(1,Readings[2]);
    const int32 Share = Readings[3];
    const FLinearColor Cyan(.05f,.83f,1.f), Amber(1.f,.39f,.04f), Ice(.72f,.9f,1.f), Track(.026f,.09f,.16f);
    const auto* Brush = FCoreStyle::Get().GetBrush("WhiteBrush");
    auto Label = [](const FString& Value, int32 Size, FLinearColor Tint)
    {
        return SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
            [ SNew(STextBlock).Text(FText::FromString(Value)).ColorAndOpacity(Tint)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",Size)) ];
    };
    auto Bar = [Brush](float Fraction, FLinearColor Fill, FLinearColor Rest)
    {
        return SNew(SBox).HeightOverride(14)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(Fraction)[ SNew(SBorder).BorderImage(Brush).BorderBackgroundColor(Fill) ]
            + SHorizontalBox::Slot().FillWidth(1.f-Fraction)[ SNew(SBorder).BorderImage(Brush).BorderBackgroundColor(Rest) ]
        ];
    };
    auto Counts = SNew(SVerticalBox);
    auto Row = [&](const TCHAR* Name, int32 Value, FLinearColor Tint, bool Total=false)
    {
        const FString Number = Total ? FString::Printf(TEXT("%d / %d"),Value,Limit) : FString::FromInt(Value);
        Counts->AddSlot().FillHeight(1.f).Padding(0,6)
        [
            SNew(SVerticalBox)
            + SVerticalBox::Slot().FillHeight(1.f)
            [
                SNew(SHorizontalBox)
                + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[ Label(Name,32,Tint) ]
                + SHorizontalBox::Slot().Padding(12,0,0,0).HAlign(HAlign_Right).VAlign(VAlign_Center)[ Label(Number,36,Ice) ]
            ]
            + SVerticalBox::Slot().AutoHeight()[ Bar(FMath::Clamp(float(Value)/Limit,0.f,1.f),Tint,Track) ]
        ];
    };
    Row(TEXT("SWARM"), int32(FMath::Min<int64>(Limit,int64(Larvae)+Adults)), Ice, true);
    Row(TEXT("LARVAE"), Larvae, Amber);
    Row(TEXT("ADULTS"), Adults, Cyan);
    Census->SetSlateWidget(
        SNew(SBorder).BorderImage(Brush).BorderBackgroundColor(FLinearColor(.003f,.014f,.04f)).Padding(24,10)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(3.f).Padding(0,0,28,0)[ Counts ]
            + SHorizontalBox::Slot().AutoWidth().Padding(0,12)
                [ SNew(SBox).WidthOverride(4)[ SNew(SBorder).BorderImage(Brush).BorderBackgroundColor(Cyan) ] ]
            + SHorizontalBox::Slot().FillWidth(2.f).Padding(28,12,0,6)
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().FillHeight(1.f).HAlign(HAlign_Center).VAlign(VAlign_Center)[ Label(TEXT("RATIO"),34,Ice) ]
                + SVerticalBox::Slot().FillHeight(1.5f).HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [ Label(FString::Printf(TEXT("%d : %d"),Share,10-Share),64,FLinearColor(.18f,1.f,.48f)) ]
                + SVerticalBox::Slot().AutoHeight()[ Bar(Share * .1f,Amber,Cyan) ]
            ]
        ]);
    Census->RequestRenderUpdate();
}

void AJTSMineSettlement::RefreshFacilities()
{
    // The authored mesh actors inherit this settlement's deck transform.
    // Planet streaming owns actor hiding, so gate the actual components.
    TArray<AActor*> Parts;
    GetAttachedActors(Parts);
    for (AActor* Part : Parts)
    {
        auto* Model = Cast<AStaticMeshActor>(Part);
        if (!Model || !Model->ActorHasTag(TEXT("RH.Facility"))) continue;
        int32 Slot = INDEX_NONE;
        for (const FName& Tag : Model->Tags)
        {
            FString Value = Tag.ToString();
            if (Value.RemoveFromStart(TEXT("RH.")) && Value.IsNumeric())
            {
                Slot = FCString::Atoi(*Value);
                break;
            }
        }
        const bool Visible = Slot != INDEX_NONE && (IsFacilityActive(Slot) != Model->ActorHasTag(TEXT("RH.Inverse")));
        auto* Mesh = Model->GetStaticMeshComponent();
        Mesh->SetVisibility(Visible);
        Mesh->SetCollisionEnabled(Visible && Model->ActorHasTag(TEXT("RH.Solid"))
            ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
    }

    for (AJTSMineStation* P : Stations)
    {
        if (!IsValid(P)) continue;
        if (P->IsBioStation() || P->IsReclaimPanel()) P->Refresh();
        if (GetNetMode() == NM_DedicatedServer) continue;
        // NM_Make1 and NM_Make2 share one table centre. Only the projection gets a label.
        if(P->Action==EJTSMineAction::Manufacture && P->Slot==1)
        {
            const FString Key=WorkshopKey();
            if(!Key.IsEmpty() && !P->Notice)
            {
                P->Notice=NewObject<UJTSNewIndicatorComponent>(P);
                P->Notice->SetupAttachment(P->GetRootComponent());
                P->Notice->SetAbsolute(false,true,true);
                P->Notice->RegisterComponent();
                P->Notice->SetWorldLocationAndRotation(P->GetActorLocation()+GetActorUpVector()*68.,
                    FRotationMatrix::MakeFromXZ(GetActorRightVector(),GetActorUpVector()).ToQuat());
            }
            if(P->Notice)P->Notice->SetUpdate(Key,!Key.IsEmpty(),true);
            continue;
        }
        const bool Dock = P->ActorHasTag(TEXT("RH.Dock"));
        int32 Slot = INDEX_NONE;
        if (P->Action == EJTSMineAction::BioFeed) Slot = 47;
        else if (P->Action == EJTSMineAction::Doser) Slot = 12;
        else if (Dock || P->IsReclaimPanel()) Slot = P->Slot;
        if (Slot == INDEX_NONE) continue;
        const bool Active = IsFacilityActive(Slot);
        if (Active && !P->Notice)
        {
            double Height = 0;
            for (const FName& Tag : P->Tags)
            {
                FString Value = Tag.ToString();
                if (Value.RemoveFromStart(TEXT("RH.Height="))) Height = FCString::Atod(*Value);
            }
            if (Slot == 15 || Slot == 52 || Slot == 152 || Slot == 18) Height -= 25.;
            const FVector Up = GetActorUpVector();
            // Vertical touch planes have their local X aligned with deck up.
            const FVector Face = FVector::VectorPlaneProject(P->GetActorUpVector(), Up).GetSafeNormal();
            P->Notice = NewObject<UJTSNewIndicatorComponent>(P);
            P->Notice->SetupAttachment(P->GetRootComponent());
            P->Notice->SetAbsolute(false, true, true);
            P->Notice->RegisterComponent();
            P->Notice->SetWorldLocationAndRotation(P->GetActorLocation()+Up*Height+Face*22,
                FRotationMatrix::MakeFromXZ(Face, Up).ToQuat());
        }
        if (P->Notice) P->Notice->SetUpdate(FacilityKey(Slot), Active,
            Slot == 47 || Dock || (Slot == 49 && IsSkillUnlocked(15)));
    }
}
