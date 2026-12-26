#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Planets/Mars/JTSReclaimEcology.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSWorldPickupRegistrySubsystem.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "EngineUtils.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSBiologicalYield.h"
#include "space/Core/JTSGameState.h"

namespace Reclaim
{
    // Each roll is one physical stack. Keep its individual gram values intact when
    // carried to the processor or blown into the trough.
    static bool Excavate(AActor& Source,FJTSMineProgress& S,const FJTSBMBatteryState& Battery,
        const FTransform& Frame,const FVector& E,int Cell,FVector Local,int& Loose,double Cost=1.)
    {
        if(Cell==INDEX_NONE || S.SoilStock[Cell]<Cost) return false;
        FRandomStream Roll(FMath::Rand());
        const float Multiplier=Fertility(S,Cell);
        const int Whole=FMath::FloorToInt(Multiplier);
        const int Rolls=Whole+(Roll.FRand()<Multiplier-Whole ? 1 : 0);
        const auto* Definition=UJTSItemDefinitionLibrary::GetItemDefinition(&Source,EJTSItemId::Vermicake);
        const float Scale=FMath::Min(1.4f,1.f+.1f*S.Skills.Level(5));
        const double Margin=FMath::Min(E.X*.25,150.);
        Local.X=FMath::Clamp(Local.X,-E.X+Margin,E.X-Margin);
        Local.Y=FMath::Clamp(Local.Y,-.98*E.Y,.98*E.Y);
        Local.Z=95.;
        bool Spawned=false;
        for(int I=0; I<Rolls; ++I)
        {
            const int Count=Battery.RollExcavationYield(Roll.RandRange(0,99));
            auto Item=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake,Count);
            for(int Piece=0; Piece<Count; ++Piece)
            {
                bool Amber=false;
                Item.BlockGrams.Add(Battery.RollGrams(Roll,Amber));
                Item.bAmberBlock|=Amber;
            }
            // SampleSpanCm is replicated with the item. Critical blocks already
            // use the pickup's 1.65x amber presentation instead of multiplying again.
            if(Definition && Scale>1.f && !Item.bAmberBlock)
                Item.SampleSpanCm=Definition->WorldPickupWidth*Scale;
            const FVector Point=Local-FVector(I*34.,0.,0.);
            const FTransform Outlet(Frame.GetRotation(),Frame.TransformPosition(Point));
            if(AJTSWorldPickupActor::SpawnDispensedPickup(Source,Item,Outlet,-Frame.GetUnitAxis(EAxis::Z)*980))
            {
                Spawned=true;
                ++Loose;
            }
        }
        if(Spawned)
        {
            S.SoilStock[Cell]-=float(Cost);
            S.SoilActivity[Cell]=FMath::Max(0.f,S.SoilActivity[Cell]-22.f*float(Cost));
        }
        return Spawned;
    }

    static int SampleRoller(const FJTSMineProgress& S,const FRoller& Roller,const FVector& Center,
        const FVector& Across,const FVector& E,FVector& Point)
    {
        int Best=INDEX_NONE;
        for(double Fraction:{0.,-.5,.5,-1.,1.})
        {
            const FVector Sample=Center+Across*(Roller.Width*.5*Fraction);
            const int Cell=CellAt(Sample,E);
            if(Cell==INDEX_NONE || S.SoilStock[Cell]<Roller.StockCost()) continue;
            if(Best==INDEX_NONE || S.SoilStock[Cell]>S.SoilStock[Best])
            {
                Best=Cell;
                Point=Sample;
            }
        }
        return Best;
    }
}

void AJTSMineSettlement::UpdateBioStation(AJTSMineStation& P)
{
    using A=EJTSMineAction;
    const auto& S=State();
    const bool Fertilizer=S.Skills.Unlocked(49) && S.Skills.Unlocked(47);
    if(!P.FacilityAvailable())
    {
        P.Display(false,false,false,FString());
        return;
    }
    bool Lit=false, Can=true;
    FString Info;
    switch(P.Action)
    {
    case A::BioFeed:
        Info=Fertilizer && S.bFertilizerMode?TEXT("尸体 ×1 → 肥料"):TEXT("尸体 ×1 → 食物和水");
        break;
    case A::BioMode:
        Lit=(Fertilizer && S.bFertilizerMode)==(P.Slot==1);
        Can=!Lit;
        Info=Lit?TEXT("当前模式"):TEXT("切换模式");
        break;
    case A::BioOutlet:
        if(P.Slot<0 || P.Slot>2)return;
        Can=Lit=S.BioOutput[P.Slot]>0;
        Info=Can?FString::Printf(TEXT("取出 1 · 剩余 %d"),S.BioOutput[P.Slot]):TEXT("空");
        break;
    case A::Spread:
        Info=TEXT("给脚下土壤施肥 ×1");
        break;
    case A::Doser:
        Can=S.FeederStock<Reclaim::Capacity;
        Lit=S.FeederStock>0;
        Info=FString::Printf(TEXT("风道喷肥 %d/%d · 优先低活性地块"),S.FeederStock,Reclaim::Capacity);
        break;
    default:return;
    }
    P.Display(true,Lit,Can,Info);
}

bool AJTSMineSettlement::UseBioStation(AJTSMineStation& P,AJTSCharacter& C)
{
    using A=EJTSMineAction;
    using namespace Reclaim;
    if(!HasAuthority() || !P.FacilityAvailable())return false;
    auto* Bag=C.GetInventoryComponent();
    if(!Bag)return false;
    auto& S=State();
    const bool Fertilizer=S.Skills.Unlocked(49) && S.Skills.Unlocked(47);
    const auto Fail=[&](const TCHAR* Message)
    {
        if(auto* PC=Cast<AJTSPlayerController>(C.GetController()))
            PC->ClientShowExpeditionNotice(FText::FromString(Message));
        return false;
    };
    switch(P.Action)
    {
    case A::BioMode:
        if(P.Slot!=0 && (P.Slot!=1 || !Fertilizer))return false;
        S.bFertilizerMode=P.Slot==1;
        return true;
    case A::BioFeed:
    {
        const auto Item=Bag->GetActiveItem();
        if(!Item.IsBiologicalCorpse())return Fail(TEXT("请先选中生物尸体"));
        const auto Yield=FJTSBiologicalYield::ForCorpse(Item.CreatureLifeStage);
        const FIntVector Output=Fertilizer && S.bFertilizerMode?FIntVector(0,0,FertilizerYield(S,Yield.Food)):FIntVector(Yield.Food,Yield.Water,0);
        for(int I=0;I<3;++I)if(S.BioOutput[I]>MAX_int32-Output[I])return false;
        if(!Bag->TryConsumeActiveItem(Item.ItemId,1))return false;
        S.BioOutput+=Output;
        return true;
    }
    case A::BioOutlet:
    {
        constexpr EJTSItemId Items[]={EJTSItemId::Food,EJTSItemId::Water,EJTSItemId::Fertilizer};
        if(P.Slot<0 || P.Slot>2 || (P.Slot==2 && !Fertilizer) || S.BioOutput[P.Slot]<=0)return false;
        const bool Taken=P.Slot==2?Bag->TryTakeIntoQuickbar(Items[P.Slot]):Bag->TryAddItemById(Items[P.Slot],1);
        if(!Taken)return Fail(TEXT("背包或补给已满"));
        --S.BioOutput[P.Slot];
        return true;
    }
    case A::Doser:
        if(!Fertilizer || !S.Skills.Unlocked(12) || !S.Skills.Unlocked(7) || S.FeederStock>=Capacity)return false;
        if(!Bag->TryRemoveItem(EJTSItemId::Fertilizer,1))return Fail(TEXT("需要 1 份生物肥料"));
        ++S.FeederStock;
        return true;
    case A::Spread:
    {
        if(!Fertilizer || !ReclaimBed.IsValid())return false;
        const auto* Bounds=ReclaimBed->Bounds.Get();
        const auto Local=Bounds->GetComponentTransform().InverseTransformPosition(C.GetActorLocation());
        const int Cell=CellAt(Local,Bounds->GetUnscaledBoxExtent());
        if(Cell==INDEX_NONE || Local.Z<0 || Local.Z>155)return false;
        PrepareSoil(S);
        if(S.SoilActivity[Cell]>=100 && S.SoilStock[Cell]>=6 && S.FertilizerSeconds[Cell]>10.f)return Fail(TEXT("这片土壤已经饱和"));
        if(!Bag->TryConsumeActiveItem(EJTSItemId::Fertilizer,1))return false;
        ApplyDose(S,Cell);
        if(auto* PC=Cast<AJTSPlayerController>(C.GetController()))
            PC->ClientShowExpeditionNotice(FText::FromString(FString::Printf(TEXT("已施肥 · 地块活性 %.0f%%"),S.SoilActivity[Cell])));
        return true;
    }
    default:return false;
    }
}

void AJTSMineSettlement::CreditHarvest(int32 Count,int32 Grams)
{
    // Reclaim produces spendable mass, not extra BM XP or a second payout in parts.
    Expedition->AdvanceMarsBMBattery();
    auto& Battery=Expedition->GetMutableSnapshot().MarsBMBattery;
    State().Harvest=int32(FMath::Min<int64>(MAX_int32,int64(State().Harvest)+Count));
    FRandomStream Roll(FMath::Rand());
    Battery.CreditMass(Count,Grams,Roll);
    if(auto* GS=GetWorld()->GetGameState<AJTSGameState>()) GS->PublishMarsBMBattery(Battery);
    // RequestSave restarts the expedition's one-second debounce. Batch streaming
    // deposits on a fixed window so continuous arrivals cannot postpone it forever.
    if(HarvestSaveDelay<=0.f) HarvestSaveDelay=2.f;
}

void AJTSMineSettlement::StepReclaim(float Dt)
{
    using namespace Reclaim;
    if(!HasAuthority() || !Expedition.IsValid() || !ReclaimBed.IsValid() || Dt<=0.f) return;
    auto& S=State();
    auto* Bed=ReclaimBed.Get();
    Bed->bReclaim=true;
    const auto Frame=Bed->Bounds->GetComponentTransform();
    const FVector E=Bed->Bounds->GetUnscaledBoxExtent();
    const auto& Battery=Expedition->GetSnapshot().MarsBMBattery;
    const int Tier=FMath::Clamp(S.Skills.Level(7),0,Rows);
    if(E.X<=0 || E.Y<=0) return;
    const int StockBefore=S.FeederStock;
    AdvanceSoil(S,Dt);
    if(HarvestSaveDelay>0.f && (HarvestSaveDelay-=Dt)<=0.f) Expedition->RequestSave();
    if(StockBefore!=S.FeederStock) Expedition->RequestSave();
    TArray<int32> Values={S.Worms,Tier};
    for(float Activity:S.SoilActivity) Values.Add(FMath::RoundToInt(Activity));
    for(AJTSMineStation* P:Stations)
    {
        if(!P || (P->Action!=EJTSMineAction::Harvest && P->Action!=EJTSMineAction::Plow)) continue;
        const bool Panel=P->Action==EJTSMineAction::Plow;
        if(P->Field==Bed && (!Panel || P->Readings==Values)) continue;
        P->Field=Bed;
        if(Panel) P->Readings=Values;
        P->RefreshField();
        P->ForceNetUpdate();
    }
    if(Drivers.IsEmpty())
    {
        for(TActorIterator<AJTSWindrowTurner> It(GetWorld());It;++It)
            if(It->Bed==Bed)
            {
                auto& D=Drivers.AddDefaulted_GetRef();
                D.Cart=*It;
                D.Last=Frame.InverseTransformPosition(It->GetActorLocation());
                D.Goal=D.Last;
                // Clear the recess straight ahead before spreading out.
                D.Goal.Y=E.Y-360;
            }
        Drivers.Sort([](const FDriver& A,const FDriver& B){return A.Last.X<B.Last.X;});
    }
    TArray<AJTSWorldPickupActor*> Items;
    const bool AutoTill=S.Skills.Unlocked(49) && S.Skills.Unlocked(16) && S.AdultCount>0;
    if(Tier || S.Plow>=2 || AutoTill)
        GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>()->GetRegisteredPickups(Items);
    // Count airborne drops as well. A full uncovered field must not create
    // an unbounded backlog or block the blower from clearing existing piles.
    int Loose=0, Collectible=0;
    for(auto* Item:Items)
    {
        if(!Item || Item->GetItemType()!=EJTSWorldPickupItemType::Vermicake) continue;
        const FVector P=Frame.InverseTransformPosition(Item->GetActorLocation());
        if(FMath::Abs(P.Z)>E.Z || CellAt(P,E)==INDEX_NONE) continue;
        ++Loose;
        if(Row(P.Y,E.Y)<Tier) ++Collectible;
    }
    constexpr int LooseLimit=Cells*4;
    if(AutoTill && (Tier ? Collectible : Loose)<LooseLimit && S.ReclaimTimers.Tilling>=1.f)
    {
        const int Cell=ChooseTillingCell(S,Tier);
        if(Cell!=INDEX_NONE)
        {
            const FVector Center(E.X*(1.-(2*(Cell%Cols)+1.)/Cols),
                E.Y*((2*(Cell/Cols)+1.)/Rows-1.),0.);
            const FVector Point=Center+FVector(FMath::FRandRange(-.6f,.6f)*E.X/Cols,
                FMath::FRandRange(-.6f,.6f)*E.Y/Rows,0.);
            if(Excavate(*this,S,Battery,Frame,E,Cell,Point,Loose))
            {
                S.NextTillingCell=(Cell+1)%Cells;
                S.ReclaimTimers.Tilling-=1.f;
            }
        }
    }
    const FRoller Roller=FRoller::For(S.Skills);
    for(int32 Index=0;Index<Drivers.Num();++Index)
    {
        auto& D=Drivers[Index];
        auto* T=D.Cart.Get();
        if(!T) continue;
        FVector Pos=Frame.InverseTransformPosition(T->GetActorLocation());
        double Step=T->TakeReclaimTravel();
        if(S.Plow>=2 && Loose<LooseLimit && !T->GetOperator() && (D.Rest-=Dt)<=0)
        {
            // Each machine covers a separate longitudinal strip across all five jets.
            const double Width=2*E.X/Drivers.Num();
            const double Center=-E.X+Width*(Index+.5);
            const bool Outbound=D.Goal.Y>0;
            FTransform Dest=T->GetActorTransform();
            const FVector Next=FMath::VInterpConstantTo(Pos,D.Goal,Dt,T->GetEffectiveTravelSpeed()*(S.Plow==2?.52:1.));
            Dest.SetLocation(Frame.TransformPosition(Next));
            if(T->CanMoveChassis(nullptr,T->GetActorTransform(),Dest))
            {
                T->SetActorLocation(Dest.GetLocation());
                Step+=FVector::Dist2D(Next,Pos);
                Pos=Next;
            }
            else D.Rest=1;
            if(Pos.Equals(D.Goal,1.) || D.Rest>0)
            {
                D.Goal.X=Center+(Outbound?-.31:.31)*Width;
                D.Goal.Y=(Outbound?-1.:1.)*(E.Y-360);
                D.Goal.Z=Pos.Z;
                if(D.Rest<=0) D.Rest=S.Plow==2?8:S.Plow==3?3:0;
            }
        }
        const FVector Previous=D.Last;
        D.Last=Pos;
        if(Step<=0. || (S.Plow>=2 && !T->GetOperator() && Loose>=LooseLimit)) continue;
        const FVector Across=Frame.InverseTransformVectorNoScale(T->GetActorRightVector());
        const FVector Forward=Frame.InverseTransformVectorNoScale(T->GetActorForwardVector());
        const FVector Head=Forward*Roller.HeadOffset;
        const FVector Reach=Across.GetAbs()*(Roller.Width*.5);
        if(CellAt(Pos+Head,E+Reach)==INDEX_NONE && CellAt(Previous+Head,E+Reach)==INDEX_NONE) continue;
        // A fast drive can cross several spacings in one mine step. Sample
        // each crossing on the actual path, without credit for attaching or turning.
        D.Travel=FMath::Fmod(D.Travel,Roller.Spacing)+Step;
        while(D.Travel>=Roller.Spacing)
        {
            D.Travel-=Roller.Spacing;
            const FVector Center=FMath::Lerp(Previous,Pos,1.-D.Travel/Step)+Head;
            FVector Point=Center;
            const int Cell=SampleRoller(S,Roller,Center,Across,E,Point);
            if(Cell!=INDEX_NONE) Excavate(*T,S,Battery,Frame,E,Cell,Point,Loose,Roller.StockCost());
        }
    }
    ReclaimSyncElapsed+=Dt;
    if(ReclaimSyncElapsed>=1.f)
    {
        ReclaimSyncElapsed=0;
        ReclaimTimers=S.ReclaimTimers;
    }
    if(!Tier) return;
    int32 Collected=0, TotalGrams=0;
    const double Rate=WindSpeed(S.Skills);
    for(auto* Item:Items)
    {
        if(!Item || !Item->IsGroundFeedstock()) continue;
        FVector P=Frame.InverseTransformPosition(Item->GetActorLocation());
        if(FMath::Abs(P.Z)>100 || FMath::Abs(P.X)>E.X+1 || FMath::Abs(P.Y)>E.Y+1) continue;
        // All active rows blow directly toward the full-width flush collector.
        if(Row(P.Y,E.Y)>=Tier) continue;
        P.X+=Dt*Rate;
        if(P.X>=E.X)
        {
            const auto Stack=Item->GetItemInstance();
            const int Grams=Stack.FeedstockGrams();
            if(Grams>0 && Item->Destroy())
            {
                Collected+=Stack.StackCount;
                TotalGrams+=Grams;
            }
            continue;
        }
        Item->SetActorLocation(Frame.TransformPosition(P));
    }
    if(Collected) CreditHarvest(Collected,TotalGrams);
}

void AJTSMineStation::RefreshField()
{
    using namespace Reclaim;
    if(!Field) return;
    Field->bReclaim=true;
    const FVector E=Field->Bounds->GetUnscaledBoxExtent();
    // Station placement belongs to the room. Never teleport the processor
    // onto the collector when the replicated soil reference arrives.
    if(Action!=EJTSMineAction::Plow) return;
    if(Readings.Num()!=Cells+2 || GetNetMode()==NM_DedicatedServer) return;
    if(!Hardware)
    {
        Hardware=NewObject<UInstancedStaticMeshComponent>(this);
        Hardware->SetupAttachment(Field->Bounds);
        Hardware->SetStaticMesh(Field->SoilMesh->GetStaticMesh());
        Hardware->SetMaterial(0,Field->SoilMesh->GetMaterial(0));
        Hardware->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Hardware->RegisterComponent();
        // Each blower carries its own three activity values and chain state.
        for(int I=0;I<Rows;++I)
        {
            const double Y=-E.Y+(2*I+1)*E.Y/Rows;
            Hardware->AddInstance(FTransform(FQuat::Identity,{-E.X+52,Y,114},{.05,2.96,.46}));
        }
        for(int I=-1;I<Cells+Rows;I++)
        {
            auto* Label=NewObject<UTextRenderComponent>(this);
            Label->SetupAttachment(Field->Bounds);
            Label->SetHorizontalAlignment(EHTA_Center);
            Label->SetVerticalAlignment(EVRTA_TextCenter);
            const bool Fan=I>=Cells;
            const int Lane=Fan?I-Cells:FMath::Max(0,I/Cols);
            const double Y=-E.Y+(2*Lane+1)*E.Y/Rows;
            Label->SetWorldSize(18);
            if(I<0)
            {
                // Keep the worm count above the plow controls.
                FVector Up=Field->GetActorUpVector();
                FVector Facing=-FVector::VectorPlaneProject(GetActorForwardVector(),Up).GetSafeNormal();
                Label->SetRelativeLocation(Field->GetActorTransform().InverseTransformPosition(
                    GetActorLocation()+Up*37-Facing*28));
                Label->SetRelativeRotation(Field->GetActorQuat().Inverse()*FRotationMatrix::MakeFromXZ(Facing,Up).ToQuat());
            }
            else
                Label->SetRelativeLocation({-E.X+56,Y+(Fan?0:(1-I%Cols)*89),Fan?124.:103.});
            Label->RegisterComponent();
            Readouts.Add(Label);
        }
    }
    Readouts[0]->SetText(FText::FromString(FString::Printf(TEXT("WORMS  %d"),Readings[0])));
    for(int I=0;I<Cells+Rows;I++)
    {
        const bool Fan=I>=Cells;
        const int N=Fan?(I-Cells<Readings[1]?100:0):Readings[I+2];
        auto* Label=Readouts[I+1].Get();
        Label->SetVisibility((Fan ? I-Cells : I/Cols)<Readings[1]);
        Label->SetText(FText::FromString(Fan?FString(N?TEXT(">>>"):TEXT("---")):FString::Printf(TEXT("%d%%"),N)));
        Label->SetTextRenderColor(FColor(255-2*N,110+N,85+N));
    }
}
