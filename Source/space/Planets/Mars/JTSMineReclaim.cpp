#include "space/Planets/Mars/JTSMineSettlement.h"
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

namespace Reclaim
{
    constexpr int Rows=5, Cols=3, Cells=Rows*Cols;
    int Row(double Y,double Half)
    {
        return FMath::Clamp(int((Y+Half)*Rows/(2*Half)),0,Rows-1);
    }

    constexpr int Capacity=30;
    constexpr float Dose=40.f;
    int CellAt(const FVector& P,const FVector& E)
    {
        if(FMath::Abs(P.X)>=E.X || FMath::Abs(P.Y)>=E.Y)return INDEX_NONE;
        return Row(P.Y,E.Y)*Cols+FMath::Clamp(int((E.X-P.X)*Cols/(2*E.X)),0,Cols-1);
    }
    void ApplyDose(FJTSMineProgress& S,int Cell)
    {
        S.SoilActivity[Cell]=FMath::Min(100.f,S.SoilActivity[Cell]+Dose);
        S.SoilStock[Cell]=FMath::Min(3.f,S.SoilStock[Cell]+1.f);
    }
}

void AJTSMineSettlement::UpdateBioStation(AJTSMineStation& P)
{
    using A=EJTSMineAction;
    const auto& S=State();
    bool Lit=false, Can=true;
    FString Info;
    switch(P.Action)
    {
    case A::BioFeed:
        Info=S.bFertilizerMode?TEXT("尸体 ×1 → 肥料"):TEXT("尸体 ×1 → 食物和水");
        break;
    case A::BioMode:
        Lit=S.bFertilizerMode==(P.Slot==1);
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
        Can=S.Plow>=2 && S.FeederStock<Reclaim::Capacity;
        Lit=S.Plow>=2 && S.FeederStock>0;
        Info=S.Plow<2?TEXT("翻土车 T2 解锁 · 先在土里手动施肥"):
            FString::Printf(TEXT("自动施肥 %d/%d · 优先低活性地块"),S.FeederStock,Reclaim::Capacity);
        break;
    default:return;
    }
    P.Display(true,Lit,Can,Info);
}

bool AJTSMineSettlement::UseBioStation(AJTSMineStation& P,AJTSCharacter& C)
{
    using A=EJTSMineAction;
    using namespace Reclaim;
    auto* Bag=C.GetInventoryComponent();
    if(!Bag)return false;
    auto& S=State();
    const auto Fail=[&](const TCHAR* Message)
    {
        if(auto* PC=Cast<AJTSPlayerController>(C.GetController()))
            PC->ClientShowExpeditionNotice(FText::FromString(Message));
        return false;
    };
    switch(P.Action)
    {
    case A::BioMode:
        if(P.Slot!=0 && P.Slot!=1)return false;
        S.bFertilizerMode=P.Slot==1;
        return true;
    case A::BioFeed:
    {
        const auto Item=Bag->GetActiveItem();
        if(!Item.IsBiologicalCorpse())return Fail(TEXT("请先选中生物尸体"));
        const auto Yield=FJTSBiologicalYield::ForCorpse(Item.CreatureLifeStage);
        const FIntVector Output=S.bFertilizerMode?FIntVector(0,0,Yield.Food):FIntVector(Yield.Food,Yield.Water,0);
        for(int I=0;I<3;++I)if(S.BioOutput[I]>MAX_int32-Output[I])return false;
        if(!Bag->TryConsumeActiveItem(Item.ItemId,1))return false;
        S.BioOutput+=Output;
        return true;
    }
    case A::BioOutlet:
    {
        constexpr EJTSItemId Items[]={EJTSItemId::Food,EJTSItemId::Water,EJTSItemId::Fertilizer};
        if(P.Slot<0 || P.Slot>2 || S.BioOutput[P.Slot]<=0)return false;
        const bool Taken=P.Slot==2?Bag->TryTakeIntoQuickbar(Items[P.Slot]):Bag->TryAddItemById(Items[P.Slot],1);
        if(!Taken)return Fail(TEXT("背包或补给已满"));
        --S.BioOutput[P.Slot];
        return true;
    }
    case A::Doser:
        if(S.Plow<2 || S.FeederStock>=Capacity)return false;
        if(!Bag->TryRemoveItem(EJTSItemId::Fertilizer,1))return Fail(TEXT("需要 1 份生物肥料"));
        ++S.FeederStock;
        return true;
    case A::Spread:
    {
        if(!ReclaimBed.IsValid())return false;
        const auto* Bounds=ReclaimBed->Bounds.Get();
        const auto Local=Bounds->GetComponentTransform().InverseTransformPosition(C.GetActorLocation());
        const int Cell=CellAt(Local,Bounds->GetUnscaledBoxExtent());
        if(Cell==INDEX_NONE || Local.Z<0 || Local.Z>155)return false;
        S.SoilActivity.SetNumZeroed(Cells);
        S.SoilStock.SetNumZeroed(Cells);
        if(S.SoilActivity[Cell]>=100 && S.SoilStock[Cell]>=3)return Fail(TEXT("这片土壤已经饱和"));
        if(!Bag->TryConsumeActiveItem(EJTSItemId::Fertilizer,1))return false;
        ApplyDose(S,Cell);
        if(auto* PC=Cast<AJTSPlayerController>(C.GetController()))
            PC->ClientShowExpeditionNotice(FText::FromString(FString::Printf(TEXT("已施肥 · 地块活性 %.0f%%"),S.SoilActivity[Cell])));
        return true;
    }
    default:return false;
    }
}

void AJTSMineSettlement::StepReclaim(float Dt)
{
    using namespace Reclaim;
    auto& S=State();
    auto* Bed=ReclaimBed.Get();
    Bed->bReclaim=true;
    const auto Frame=Bed->Bounds->GetComponentTransform();
    const FVector E=Bed->Bounds->GetUnscaledBoxExtent();
    const auto& Battery=Expedition->GetSnapshot().MarsBMBattery;
    const int Tier=FMath::Clamp(Battery.ChainTier(),0,Rows);
    S.SoilActivity.SetNumZeroed(Cells);
    S.SoilStock.SetNumZeroed(Cells);
    if(S.Plow>=2 && S.FeederStock>0 && (NextDose-=Dt)<=0)
    {
        NextDose=5;
        int Target=0;
        for(int I=1;I<Cells;++I)
            if(S.SoilActivity[I]<S.SoilActivity[Target])Target=I;
        if(S.SoilActivity[Target]<=100.f-Dose)
        {
            ApplyDose(S,Target);
            --S.FeederStock;
            Expedition->RequestSave();
        }
    }
    TArray<int32> Values={S.Worms,Tier};
    for(int I=0; I<Cells; ++I)
    {
        float& A=S.SoilActivity[I];
        float& Stock=S.SoilStock[I];
        const float Gain=2.f*FMath::Sqrt(float(FMath::Max(0,S.Worms)));
        A=FMath::Clamp(A+Dt*(Gain-(Stock<1.f?.6f:0.f)),0.f,100.f);
        Stock=FMath::Min(3.f,Stock+Dt*A/1200.f);
        Values.Add(FMath::RoundToInt(A));
    }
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
    if(Tier || S.Plow>=2)
        GetWorld()->GetSubsystem<UJTSWorldPickupRegistrySubsystem>()->GetRegisteredPickups(Items);
    // Pause unattended harvesting if uncovered lanes are full.
    int Loose=0;
    for(auto* Item:Items)
        if(Item && Item->IsGroundFeedstock() && Bed->Bounds->Bounds.GetBox().IsInside(Item->GetActorLocation()))
            ++Loose;
    for(int32 Index=0;Index<Drivers.Num();++Index)
    {
        auto& D=Drivers[Index];
        auto* T=D.Cart.Get();
        if(!T) continue;
        FVector Pos=Frame.InverseTransformPosition(T->GetActorLocation());
        if(S.Plow>=2 && Loose<Cells*4 && !T->GetOperator() && (D.Rest-=Dt)<=0)
        {
            // Each machine covers a separate longitudinal strip across all five jets.
            const double Width=2*E.X/Drivers.Num();
            const double Center=-E.X+Width*(Index+.5);
            const bool Outbound=D.Goal.Y>0;
            FTransform Dest=T->GetActorTransform();
            const FVector Next=FMath::VInterpConstantTo(Pos,D.Goal,Dt,S.Plow==2?55.:115.);
            Dest.SetLocation(Frame.TransformPosition(Next));
            if(T->CanMoveChassis(nullptr,T->GetActorTransform(),Dest))
            {
                T->SetActorLocation(Dest.GetLocation());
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
        const double Step=FVector::Dist2D(Pos,D.Last);
        D.Last=Pos;
        if(Step>150 || FMath::Abs(Pos.X)>=E.X || FMath::Abs(Pos.Y)>=E.Y) continue;
        D.Travel+=Step;
        if(D.Travel<190) continue;
        D.Travel-=190;
        const int Cell=CellAt(Pos,E);
        if(S.SoilActivity[Cell]<=0 || S.SoilStock[Cell]<1) continue;
        auto Item=UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake);
        FRandomStream Roll(FMath::Rand());
        Item.BlockGrams.Add(Battery.RollGrams(Roll,Item.bAmberBlock));
        const FTransform Outlet(Frame.GetRotation(),Frame.TransformPosition(FVector(Pos.X,Pos.Y,95)));
        if(AJTSWorldPickupActor::SpawnDispensedPickup(*T,Item,Outlet,-Frame.GetUnitAxis(EAxis::Z)*980))
        {
            --S.SoilStock[Cell];
            S.SoilActivity[Cell]=FMath::Max(0.f,S.SoilActivity[Cell]-22.f);
        }
    }
    if(!Tier) return;
    const double Rate=Battery.GetStacks(EJTSBMUpgrade::StormSweep)?1.5:.9+.1*Tier;
    for(auto* Item:Items)
    {
        if(!Item || !Item->IsGroundFeedstock()) continue;
        FVector P=Frame.InverseTransformPosition(Item->GetActorLocation());
        if(FMath::Abs(P.Z)>100 || FMath::Abs(P.X)>E.X+1 || FMath::Abs(P.Y)>E.Y+1) continue;
        // All active rows blow directly toward the full-width flush collector.
        if(Row(P.Y,E.Y)>=Tier) continue;
        P.X+=Dt*320*Rate;
        if(P.X>=E.X)
        {
            const int Count=Item->GetItemInstance().StackCount;
            if(Item->Destroy()) { S.Harvest+=Count; S.Wallet.X+=Count; }
            continue;
        }
        Item->SetActorLocation(Frame.TransformPosition(P));
    }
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
        Label->SetText(FText::FromString(Fan?FString(N?TEXT(">>>"):TEXT("---")):FString::Printf(TEXT("%d%%"),N)));
        Label->SetTextRenderColor(FColor(255-2*N,110+N,85+N));
    }
}
