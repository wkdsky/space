#include "space/Planets/Mars/JTSMineTerminal.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/UI/SJTSWorkshop.h"
#include "space/UI/SJTSMineCommand.h"
#include "space/UI/JTSPrototypeHUD.h"
#include "space/UI/JTSPrototypeHUDWidget.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "Camera/CameraTypes.h"
#include "Components/WidgetComponent.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Layout/SBorder.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Core/JTSGameState.h"
#include "Engine/World.h"
#include "space/UI/SJTSReclaimSkillTree.h"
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
    if(Mine && Action==EJTSMineAction::Assign && Slot>=0)
    {
        Title=FText::FromString(TEXT("全景指挥台"));
        if(Slot!=0 || GetNetMode()==NM_DedicatedServer)return;
        auto* Face=NewObject<UWidgetComponent>(this);
        Face->SetupAttachment(Mesh);
        Face->SetAbsolute(false,false,true);
        Face->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Face->SetCastShadow(false);
        Face->SetWindowFocusable(false);
        Face->SetBlendMode(EWidgetBlendMode::Opaque);
        Face->SetDrawSize({1480,184});
        Face->SetRelativeScale3D(FVector(.5));
        Face->SetManuallyRedraw(true);
        Face->RegisterComponent();
        Face->SetWorldLocationAndRotation(GetActorLocation()+GetActorUpVector()*2.,
            FRotationMatrix::MakeFromXZ(GetActorUpVector(),GetActorForwardVector()).ToQuat());
        Face->SetSlateWidget(SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.004f,.018f,.035f)).HAlign(HAlign_Center).VAlign(VAlign_Center)
            [SNew(STextBlock).Text(FText::FromString(TEXT("N   /   01          NOCTIS    ◇    全景指挥台          [ E ]    接入")))
            .Font(FCoreStyle::GetDefaultFontStyle("Bold",38)).ColorAndOpacity(FLinearColor(.19f,.92f,1))]);
        Face->RequestRenderUpdate();
        return;
    }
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
    DOREPLIFETIME(AJTSMineTerminal,GuardAlive);
    DOREPLIFETIME(AJTSMineTerminal,Tracks);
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
    if(HasAuthority() && !IsActorBeingDestroyed() && IsValid(Station) && Station->IsTable())
        if(auto* Reader=Cast<AJTSPlayerController>(GetOwner()))
            Reader->ClientReadFacilityUpdate(Station->Mine->WorkshopKey());
}
void AJTSMineTerminal::Refresh()
{
    if(HasAuthority())
    {
        if(!Allowed()){Destroy();return;}
        auto& Mine=*Station->Mine;
        const auto& S=Mine.State();
        if(Station->Action==EJTSMineAction::Research)
        {
            Supply={0,S.AvailableParts()};
            Mine.PublishSkills();
        }
        else
        {
            Team=S.Fleet;
            Capacity=S.FleetLimit();
            if(Station->IsCommand())
            {
                Sites=S.Plants;
                Enemies=S.Waves;
                Tracks.Reset();
                const FTransform Frame=Mine.GetActorTransform();
                auto Track=[&](int32 Guard,int32 Unit,int32 Wave,int32 Tier,AActor* Body,FVector Fallback)
                {
                    auto& Sample=Tracks.AddDefaulted_GetRef();
                    Sample.Guard=Guard;
                    Sample.Unit=Unit;
                    Sample.Wave=Wave;
                    Sample.Tier=Tier;
                    Sample.Body=Body;
                    Sample.Local=Frame.InverseTransformPosition(Body?Body->GetActorLocation():Fallback);
                };
                GuardAlive.Reset();
                for(int32 I=0;I<Mine.Guards.Num();++I)
                {
                    const bool Alive=S.Guards.IsValidIndex(I) && S.Guards[I]>0;
                    GuardAlive.Add(Alive);
                    if(Alive && Mine.Sentries.IsValidIndex(I) && Mine.Sentries[I].Actor.IsValid())
                        Track(I,-1,-1,Mine.Guards[I].Model,Mine.Sentries[I].Actor.Get(),Mine.Guards[I].Point);
                }
                for(int32 K=0;K<S.Waves.Num();++K)
                {
                    const auto& W=S.Waves[K];
                    if(W.Model<0 || W.HP<=0 || W.Distance<0)continue;
                    auto* Bot=Mine.Mobile.IsValidIndex(K)?Mine.Mobile[K].Actor.Get():nullptr;
                    Track(-1,-1,K,W.Model,Bot,Mine.WavePoint(W));
                }
                for(int32 I=0;I<Team.Num();++I)
                {
                    const auto& B=Team[I];
                    if(B.Bay!=EJTSMineBay::Field)continue;
                    auto* Robot=Mine.Units.IsValidIndex(I)?Mine.Units[I].Get():nullptr;
                    Track(-1,I,-1,B.Model,Robot,Mine.FleetPoint(B));
                }
            }
            else
            {
                Mine.PublishSkills();
                if(!S.Workshop.LayoutVersion)Mine.State().Workshop.Restore();
                Shop=S.Workshop;
                Shop.Power(S.Skills,Mine.Expedition->GetSnapshot().MarsBMBattery,Team.Num()>=Capacity);
                UndoLoss=History.Loss(Shop);
                Supply={0,S.AvailableParts()};
            }
        }
    }
    if(IsValid(Station) && Station->Mine)
    {
        if(!Screen)Show();
        if(Screen && Station->IsCommand())
            if(auto* PC=Cast<APlayerController>(GetOwner());PC && PC->IsLocalController())
                RefreshFeed(*Station->Mine,*PC);
    }
}
float AJTSMineTerminal::AvailableKg() const
{
    const auto* GS=GetWorld()->GetGameState<AJTSGameState>();
    return GS ? GS->GetMarsBMBattery().PoolKg() : 0.f;
}

void AJTSMineTerminal::Show()
{
    auto* PC=Cast<APlayerController>(GetOwner());
    auto* View=GetWorld()->GetGameViewport();
    if(!View || !PC || !PC->IsLocalController())return;
    if(Station->Action==EJTSMineAction::Research) Screen=SNew(SJTSReclaimSkillTree).Session(this);
    else if(Station->IsCommand())
    {
        PreviousView=PC->GetViewTarget();
        if(auto* HUD=Cast<AJTSPrototypeHUD>(PC->GetHUD()))
        {
            if(auto* Widget=HUD->GetPrototypeWidget())
            {
                RestoreHud=[Weak=TWeakObjectPtr<UJTSPrototypeHUDWidget>(Widget),Visibility=Widget->GetVisibility()]()
                {
                    if(Weak.IsValid())Weak->SetVisibility(Visibility);
                };
                Widget->SetVisibility(ESlateVisibility::Collapsed);
            }
        }
        for(AActor* Cover:Station->Mine->VisorOccluders)
            if(IsValid(Cover) && !PC->HiddenActors.Contains(Cover))
            {
                PC->HiddenActors.Add(Cover);
                HiddenForView.Add(Cover);
            }
        PC->SetViewTarget(this);
        Screen=SNew(SJTSMineCommand).Session(this);
    }
    else Screen=SNew(SJTSWorkshop).Session(this);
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
            for(auto& Badge:HiddenBadges)PC->HiddenPrimitiveComponents.Remove(Badge);
            for(auto& Cover:HiddenForView)if(Cover.IsValid())PC->HiddenActors.Remove(Cover.Get());
            if(PC->GetViewTarget()==this)
                PC->SetViewTarget(PreviousView.IsValid()?PreviousView.Get():PC->GetPawn());
            PC->bShowMouseCursor=PreviousCursor;
            PC->SetInputMode(FInputModeGameOnly());
        }
        if(RestoreHud)RestoreHud();
        Screen.Reset();
    }
    Super::EndPlay(Reason);
}
void AJTSMineTerminal::ServerTryPurchaseReclaimSkill_Implementation(int32 SkillId,int32 ExpectedLevel)
{
    if(!Allowed() || Station->Action!=EJTSMineAction::Research || !Station->Mine->Stations.Contains(Station))return;
    Notice=Station->Mine->PurchaseSkill(SkillId,ExpectedLevel);
    Refresh();
    ForceNetUpdate();
}

void AJTSMineTerminal::Undo_Implementation(int32 Revision,const TArray<int32>& Consent)
{
    if(!Allowed() || !Station->IsTable())return;
    auto& Mine=*Station->Mine;
    Notice=History.Undo(Mine.State(),Revision,Consent);
    if(Notice.IsEmpty())Mine.Expedition->RequestSave();
    Refresh();
    ForceNetUpdate();
}

void AJTSMineTerminal::CalcCamera(float DeltaTime,FMinimalViewInfo& Out)
{
    const auto* Mine=IsValid(Station)?Station->Mine.Get():nullptr;
    if(!Mine || !Station->IsCommand()){Super::CalcCamera(DeltaTime,Out);return;}
    const FTransform Frame=Mine->GetActorTransform();
    MoveFeed(*Mine,DeltaTime);
    Out.Location=Frame.TransformPosition(Mine->ObservationEye);
    const FVector Forward=(Frame.GetLocation()-Out.Location).GetSafeNormal();
    Out.Rotation=FRotationMatrix::MakeFromXY(Forward,Mine->GetActorRightVector()).Rotator();
    int32 W=0,H=0;
    if(auto* PC=Cast<APlayerController>(GetOwner()))PC->GetViewportSize(W,H);
    const float Aspect=H>0?float(W)/H:16.f/9;
    Out.AspectRatioAxisConstraint=AspectRatio_MaintainXFOV;
    Out.bConstrainAspectRatio=false;
    Out.FOV=Out.DesiredFOV=FMath::RadiansToDegrees(2.f*FMath::Atan(FMath::Max(1.02f,(Team.Num()>18?.76f:.66f)*Aspect)/Magnification));
    Out.OffCenterProjectionOffset=LensOffset;
    // Section the rock above the gallery without affecting the other players.
    Out.PerspectiveNearClipPlane=Mine->ObservationEye.Size()*.765f;
}

void AJTSMineTerminal::Deploy_Implementation(const TArray<int32>& Selection,int32 District,int32 Stage)
{
    if(!Allowed() || !Station->IsCommand() || !Station->Mine->Stations.Contains(Station) ||
        District< -1 || District>=4 || Stage< -1 || Stage>=5 || (District<0 && Stage>=0))return;
    auto& Mine=*Station->Mine;
    auto& Fleet=Mine.State().Fleet;
    if(Selection.IsEmpty() || Selection.Num()>Fleet.Num() || Selection.Num()>36)return;
    for(int32 Id:Selection)if(!Fleet.IsValidIndex(Id))return;
    int32 Count=0;
    for(int32 Id:Selection)
    {
        auto& B=Fleet[Id];
        if(B.Wait>0 || B.Repair || B.HP<=0 || (B.Target==District && B.TargetStage==Stage))continue;
        B.Target=District;
        B.TargetStage=Stage;
        if(B.Route>=0)
        {
            const auto* Stop=Mine.Guards.FindByPredicate([&](const auto& G){return G.District==District && G.Stage==Stage;});
            if(B.Route!=District || (Stop && Stop->Along<B.Distance)) B.Returning=true;
        }
        ++Count;
    }
    if(Count)Mine.Expedition->RequestSave();
    Notice=Count?FString::Printf(TEXT("已调度 %d 台"),Count):TEXT("任务未变或机体检修中");
    Refresh();
    ForceNetUpdate();
}

void AJTSMineTerminal::Submit_Implementation(const FShopOrder& O)
{
    if(O.Op==EShopOp::Close || !Allowed()){Destroy();return;}
    auto& Mine=*Station->Mine;
    auto& S=Mine.State();
    if(Station->IsCommand())
    {
        if(O.Op!=EShopOp::Dispatch || O.A< -1 || O.A>=S.Fleet.Num())return;
        TArray<int32> Selection;
        for(int32 I=0;I<S.Fleet.Num();++I)if(O.A<0 || O.A==I)Selection.Add(I);
        Deploy_Implementation(Selection,O.B,-1);
        return;
    }
    if(!Station->IsTable())return;
    Notice=History.Apply(S,O);
    if(Notice.IsEmpty())Mine.Expedition->RequestSave();
    Refresh();
    ForceNetUpdate();
}
