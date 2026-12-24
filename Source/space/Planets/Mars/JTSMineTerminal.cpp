#include "space/Planets/Mars/JTSMineTerminal.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/UI/SJTSWorkshop.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "Components/TextRenderComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"

void AJTSMineStation::SetupScreen()
{
    if(!Mine || Action!=EJTSMineAction::Manufacture || Slot==1)return;
    Title=FText::FromString(Slot==0?TEXT("战略指挥"):TEXT("机器人工厂 · 俯视放置"));
    if(ActorHasTag(TEXT("IntegratedTouchPanel")))return;
    // The outer two former printers flank the middle printer on the gallery.
    const FVector Up=Mine->GetActorUpVector(), Forward=Mine->GetActorRightVector();
    const FVector Right=FVector::CrossProduct(Up,Forward);
    const FVector Center=GetActorLocation()+Up*62+Right*(Slot==0?-26:26);
    if(!Mine->Block)return;
    Mesh->SetMobility(EComponentMobility::Movable);
    Mesh->SetStaticMesh(Mine->Block);
    ActiveGeometry=nullptr;
    ActiveMaterial=nullptr;
    const FVector Size=Mine->Block->GetBoundingBox().GetSize().ComponentMax(FVector::OneVector);
    const auto Facing=FRotationMatrix::MakeFromXZ(Forward,Up).ToQuat();
    SetActorTransform(FTransform(Facing,Center,FVector(12,272,155)/Size));
    if(GetNetMode()==NM_DedicatedServer)return;
    auto Label=[&](const FString& Text,float Height,float FontSize,FColor Color)
    {
        auto* L=NewObject<UTextRenderComponent>(this);
        L->SetupAttachment(Mesh);
        L->SetAbsolute(true,true,true);
        L->SetHorizontalAlignment(EHTA_Center);
        L->SetVerticalAlignment(EVRTA_TextCenter);
        L->SetWorldSize(FontSize);
        L->SetTextRenderColor(Color);
        L->SetText(FText::FromString(Text));
        L->RegisterComponent();
        L->SetWorldLocationAndRotation(Center-Forward*8+Up*Height,FRotationMatrix::MakeFromXZ(-Forward,Up).ToQuat());
    };
    auto Color=Slot==0?FColor(70,235,208):FColor(255,184,76);
    Label(Slot==0?TEXT("01   /   COMMAND"):TEXT("02   /   FACTORY"),43,21,Color);
    Label(Slot==0?TEXT("A    B    C    D"):TEXT("[ + ]   >>>   [ # ]"),0,30,FColor::White);
    Label(TEXT("[ E ]     CONNECT"),-47,17,Color);
}

AJTSMineTerminal::AJTSMineTerminal()
{
    bReplicates=true;
    bOnlyRelevantToOwner=true;
    SetNetUpdateFrequency(6);
}
void AJTSMineTerminal::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSMineTerminal,Station);
    DOREPLIFETIME(AJTSMineTerminal,Shop);
    DOREPLIFETIME(AJTSMineTerminal,Team);
    DOREPLIFETIME(AJTSMineTerminal,Sites);
    DOREPLIFETIME(AJTSMineTerminal,Enemies);
    DOREPLIFETIME(AJTSMineTerminal,Supply);
    DOREPLIFETIME(AJTSMineTerminal,Capacity);
    DOREPLIFETIME(AJTSMineTerminal,Notice);
    DOREPLIFETIME(AJTSMineTerminal,UndoLoss);
}
void AJTSMineTerminal::Open(AJTSMineStation& Panel,APawn& Pawn)
{
    auto* PC=Cast<APlayerController>(Pawn.GetController());
    if(!PC || !Pawn.HasAuthority())return;
    for(TActorIterator<AJTSMineTerminal> It(Pawn.GetWorld());It;++It)
        if(It->GetOwner()==PC)It->Destroy();
    auto* Session=Pawn.GetWorld()->SpawnActorDeferred<AJTSMineTerminal>(StaticClass(),Panel.GetActorTransform(),PC);
    if(!Session)return;
    Session->Station=&Panel;
    Session->FinishSpawning(Panel.GetActorTransform());
}
bool AJTSMineTerminal::Allowed() const
{
    auto* PC=Cast<APlayerController>(GetOwner());
    auto* Mine=IsValid(Station)?Station->Mine.Get():nullptr;
    return PC && IsValid(Mine) && Mine->Expedition.IsValid() && (Station->IsTable() || Mine->Flag(Mine->Breach))
        && Station->CanExecuteInteraction_Implementation(PC->GetPawn());
}
void AJTSMineTerminal::BeginPlay()
{
    Super::BeginPlay();
    GetWorldTimerManager().SetTimer(Timer,this,&ThisClass::Refresh,.2f,true);
    Refresh();
}
void AJTSMineTerminal::Refresh()
{
    if(HasAuthority())
    {
        if(!Allowed()){Destroy();return;}
        auto& Mine=*Station->Mine;
        const auto& S=Mine.State();
        Team=S.Fleet;
        Capacity=FMath::Min(36,Mine.Berths.Num());
        if(Station->Slot==0){Sites=S.Plants;Enemies=S.Waves;}
        else {Shop=S.Workshop;UndoLoss=History.Loss(Shop);Supply={S.Product.X,S.Product.Y+S.Wallet.X};}
    }
    if(!Screen && IsValid(Station) && Station->Mine)Show();
}
void AJTSMineTerminal::Show()
{
    auto* PC=Cast<APlayerController>(GetOwner());
    auto* View=GetWorld()->GetGameViewport();
    if(!View || !PC || !PC->IsLocalController())return;
    Screen=SNew(SJTSWorkshop).Session(this);
    View->AddViewportWidgetContent(Screen.ToSharedRef(),500);
    PreviousCursor=PC->bShowMouseCursor;
    PC->bShowMouseCursor=true;
    PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Screen).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}
void AJTSMineTerminal::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(Timer);
    if(Screen)
    {
        if(auto* View=GetWorld()->GetGameViewport())View->RemoveViewportWidgetContent(Screen.ToSharedRef());
        if(auto* PC=Cast<APlayerController>(GetOwner()))
        {
            PC->bShowMouseCursor=PreviousCursor;
            PC->SetInputMode(FInputModeGameOnly());
        }
        Screen.Reset();
    }
    Super::EndPlay(Reason);
}
void AJTSMineTerminal::Undo_Implementation(int32 Revision,const TArray<int32>& Consent)
{
    if(!Allowed() || Station->Slot==0)return;
    auto& Mine=*Station->Mine;
    Notice=History.Undo(Mine.State().Workshop,Revision,Consent);
    if(Notice.IsEmpty())Mine.Expedition->RequestSave();
    Refresh();
    ForceNetUpdate();
}

void AJTSMineTerminal::Submit_Implementation(const FShopOrder& O)
{
    if(O.Op==EShopOp::Close || !Allowed()){Destroy();return;}
    auto& Mine=*Station->Mine;
    auto& S=Mine.State();
    Notice.Empty();
    if(Station->Slot==0)
    {
        if(O.Op!=EShopOp::Dispatch || O.A< -1 || O.A>=S.Fleet.Num() || O.B< -1 || O.B>3)return;
        for(int I=0;I<S.Fleet.Num();++I)
        {
            auto& B=S.Fleet[I];
            if((O.A<0 || O.A==I) && B.Wait<=0 && B.Target!=O.B)
            {
                B.Target=O.B;
                if(B.Route>=0)B.Returning=true;
            }
        }
    }
    else if(O.Op==EShopOp::Deposit)
    {
        if(O.A==2)
        {
            // Shared by all operators, including after closing and reopening either screen.
            const double Now=GetWorld()->GetTimeSeconds();
            if(Now<Mine.NextManualSupply)
                Notice=FString::Printf(TEXT("取料冷却中，还需 %d 秒"),FMath::CeilToInt(Mine.NextManualSupply-Now));
            else
            {
                Mine.NextManualSupply=Now+40;
                S.Workshop.Stock.X+=20;
            }
        }
        else if(O.A==0 || O.A==1)
        {
            int& From=O.A==0?S.Product.X:S.Product.Y>0?S.Product.Y:S.Wallet.X;
            int Count=FMath::Clamp(From,0,O.A==0?20:5);
            From-=Count;
            S.Workshop.Stock[O.A]+=Count;
            if(!Count)Notice=TEXT("仓库没有可转入的资源");
        }
        else return;
    }
    else Notice=History.Apply(S.Workshop,O);
    if(Notice.IsEmpty())Mine.Expedition->RequestSave();
    Refresh();
    ForceNetUpdate();
}
