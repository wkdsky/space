#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/Components/JTSWorkshopProjectionComponent.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "space/Components/JTSThermalWormAnimInstance.h"
#include "Engine/GameInstance.h"
#include "Engine/TriggerBox.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Algo/BinarySearch.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "space/Components/JTSMarsRobotCombatComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

AJTSMineStation::AJTSMineStation()
{
    bReplicates=true;
    Mesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Panel"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionObjectType(ECC_WorldDynamic);
    Mesh->SetCollisionResponseToAllChannels(ECR_Ignore);
    Mesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
}
void AJTSMineStation::BindAuthorityTrigger()
{
    if(!IsValid(AuthorityTrigger) || AuthorityQuery) return;
    const auto* Box=Cast<UBoxComponent>(AuthorityTrigger->GetCollisionComponent());
    if(!Box) return;
    for(int32 I=1; I<=3; ++I)
    {
        if(!AuthorityTrigger->ActorHasTag(FJTSMineProgress::ZoneTag(I))) continue;
        Action=EJTSMineAction::Authority;
        Slot=I;
        Title=FText::FromName(FJTSMineProgress::AuthFlag(I));
        // Preserve the authored trigger and console. Only the interaction query belongs to this station.
        AuthorityQuery=NewObject<UBoxComponent>(this);
        AuthorityQuery->SetupAttachment(Mesh);
        AuthorityQuery->InitBoxExtent(Box->GetUnscaledBoxExtent());
        AuthorityQuery->SetCollisionObjectType(ECC_WorldDynamic);
        AuthorityQuery->SetCollisionResponseToAllChannels(ECR_Ignore);
        AuthorityQuery->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
        AuthorityQuery->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        AuthorityQuery->SetGenerateOverlapEvents(false);
        AuthorityQuery->SetCanEverAffectNavigation(false);
        AuthorityQuery->RegisterComponent();
        break;
    }
}
void AJTSMineStation::BeginPlay()
{
    Super::BeginPlay();
    SetupScreen();
    if(Action==EJTSMineAction::Research) Title=FText::FromString(TEXT("SKILL TREE"));
    IdleMaterial=Mesh->GetMaterial(0);
    IdleGeometry=Mesh->GetStaticMesh();
    Refresh();
}
void AJTSMineStation::SetWormBody(USkeletalMesh* Skin,UAnimSequence* Pose)
{
    WormSkin=Skin;
    ClosedPose=Pose;
    Refresh();
    ForceNetUpdate();
}
bool AJTSMineStation::FacilityAvailable() const
{
    using A=EJTSMineAction;
    if(IsReclaimPanel()) return Mine && Mine->IsFacilityActive(Slot);
    if(Action==A::Doser) return Mine && Mine->IsSkillUnlocked(12);
    if((Action==A::BioMode && Slot==1) || (Action==A::BioOutlet && Slot==2) || Action==A::Spread)
        return Mine && Mine->IsSkillUnlocked(47);
    return true;
}

void AJTSMineStation::Refresh()
{
    if(IsReclaimPanel() && Slot==49) RefreshReadings();
    if(!FacilityAvailable() || ActorHasTag(TEXT("RH.Dock")))
    {
        Mesh->SetVisibility(false);
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if(Hardware) Hardware->SetVisibility(false);
        return;
    }
    const bool Worm=Action==EJTSMineAction::Worm;
    const bool Spread=Action==EJTSMineAction::Spread;
    const bool Outlet=Action==EJTSMineAction::BioOutlet;
    Mesh->SetVisibility(Shown && !IsReclaimPanel() && !Worm && !Spread && !Outlet && !IsTable() && Action!=EJTSMineAction::BioFeed,false);
    if(Spread) Mesh->SetCollisionResponseToChannel(ECC_Visibility,ECR_Overlap);
    Mesh->SetCollisionEnabled(Shown && (Action<EJTSMineAction::Indicator || IsBioStation() || IsReclaimPanel()) && (Action!=EJTSMineAction::Lever || Enabled)
        ?ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
    if(Worm)
    {
        if(WormBody) WormBody->SetVisibility(Shown && WormSkin && ClosedPose);
        if(!Shown || !WormSkin || !ClosedPose || GetNetMode()==NM_DedicatedServer) return;
        if(!WormBody)
        {
            WormBody=NewObject<USkeletalMeshComponent>(this);
            WormBody->SetupAttachment(Mesh);
            WormBody->SetAbsolute(true,true,true);
            WormBody->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            WormBody->RegisterComponent();
            WormBody->SetWorldLocationAndRotation(GetActorLocation()-GetActorUpVector()*36,GetActorQuat());
        }
        if(WormBody->GetSkeletalMeshAsset()!=WormSkin)
        {
            WormBody->EmptyOverrideMaterials();
            WormBody->SetSkeletalMesh(WormSkin);
            WormBody->SetAnimInstanceClass(UJTSThermalWormAnimInstance::StaticClass());
            WormBody->SetScalarParameterValueOnMaterials(TEXT("HeatAlpha"),0.f);
        }
        if(auto* Anim=Cast<UJTSThermalWormAnimInstance>(WormBody->GetAnimInstance()))
        {
            Anim->Closing=ClosedPose;
            Anim->ClosedFraction=1.f;
            Anim->bIsClosing=Anim->bFreight=true;
        }
        return;
    }
    if(Outlet)
    {
        // The tray only previews the saved stock. Its full-size query surface stays fixed.
        if(!Hardware && Lit && ActiveGeometry && GetNetMode()!=NM_DedicatedServer)
        {
            Hardware=NewObject<UInstancedStaticMeshComponent>(this);
            Hardware->SetupAttachment(Mesh);
            Hardware->SetAbsolute(false,false,true);
            Hardware->SetStaticMesh(ActiveGeometry);
            Hardware->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Hardware->SetCanEverAffectNavigation(false);
            Hardware->RegisterComponent();
            FVector Min,Max;
            Mesh->GetLocalBounds(Min,Max);
            const double Lip=Min.X*GetActorScale3D().X+1;
            const auto Pose=FRotationMatrix::MakeFromZX(GetActorForwardVector(),-GetActorRightVector()).ToQuat();
            const FVector Base=GetActorLocation()+GetActorForwardVector()*Lip-GetActorUpVector()*31;
            Hardware->AddInstance(FTransform(Pose,Base,FVector(1.45)),true);
        }
        if(Hardware)Hardware->SetVisibility(Shown && Lit);
        return;
    }
    if(ActiveGeometry && IdleGeometry) Mesh->SetStaticMesh(Lit?ActiveGeometry:IdleGeometry);
    if (ActiveMaterial && IdleMaterial) Mesh->SetMaterial(0,Lit?ActiveMaterial:IdleMaterial);
}
void AJTSMineStation::Display(bool Visible,bool Active,bool Usable,const FString& Info)
{
    if (Shown==Visible && Lit==Active && Enabled==Usable && Status==Info) return;
    Shown=Visible; Lit=Active; Enabled=Usable; Status=Info;
    Refresh();
    ForceNetUpdate();
}
void AJTSMineStation::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSMineStation,WormSkin);
    DOREPLIFETIME_CONDITION(AJTSMineStation,AuthorityTrigger,COND_InitialOnly);
    DOREPLIFETIME(AJTSMineStation,ClosedPose);
    DOREPLIFETIME(AJTSMineStation,Shown);
    DOREPLIFETIME(AJTSMineStation,Lit);
    DOREPLIFETIME(AJTSMineStation,Enabled);
    DOREPLIFETIME(AJTSMineStation,Status);
    DOREPLIFETIME(AJTSMineStation,Field);
    DOREPLIFETIME(AJTSMineStation,Readings);
}
FVector AJTSMineStation::InteractionPoint(const APawn* Pawn) const
{
    if(!Pawn || (!IsTable() && !IsCommand() && Action!=EJTSMineAction::Spread)) return GetActorLocation();
    // Clamp in the authored local deck frame, independent of projection/label bounds.
    const auto Frame=Mesh->GetComponentTransform();
    auto P=Frame.InverseTransformPosition(Pawn->GetActorLocation());
    FVector Min,Extent;
    Mesh->GetLocalBounds(Min,Extent);
    P.X=FMath::Clamp(P.X,Min.X,Extent.X);
    P.Y=FMath::Clamp(P.Y,Min.Y,Extent.Y);
    P.Z=Extent.Z;
    return Frame.TransformPosition(P);
}
bool AJTSMineStation::CanInteract_Implementation(APawn* Pawn) const
{
    const auto* C=Cast<AJTSCharacter>(Pawn);
    if(!Shown || !FacilityAvailable() || !C || C->IsBoarded() || C->GetHealthComponent()->IsDead() ||
        (Action==EJTSMineAction::Lever && !Enabled) || (Action>=EJTSMineAction::Indicator && !IsBioStation() && !IsReclaimPanel() && Action!=EJTSMineAction::Authority))return false;
    if(Action==EJTSMineAction::Authority && (!IsValid(AuthorityTrigger) || !AuthorityTrigger->GetActorEnableCollision()))return false;
    if(Action==EJTSMineAction::Spread)
    {
        const auto* Bag=C->GetInventoryComponent();
        if(!Bag || Bag->GetActiveItemId()!=EJTSItemId::Fertilizer)return false;
        const auto Foot=C->GetActorLocation()-InteractionPoint(C);
        return Foot.Dot(GetActorUpVector())>0 && Foot.Size()<155 &&
            FVector::VectorPlaneProject(Foot,GetActorUpVector()).SizeSquared()<1.;
    }
    return FVector::DistSquared(C->GetActorLocation(),InteractionPoint(C))<=FMath::Square(Action==EJTSMineAction::Worm?350.:255.);
}
bool AJTSMineStation::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return Enabled && CanInteract_Implementation(Pawn);
}
FText AJTSMineStation::GetInteractionLabel_Implementation() const {return Title;}
FText AJTSMineStation::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if(Action==EJTSMineAction::BioFeed && Pawn)
    {
        auto* Bag=Pawn->FindComponentByClass<UJTSInventoryComponent>();
        if(!Bag || !Bag->GetActiveItem().IsBiologicalCorpse())
            return FText::FromString(TEXT("选中生物尸体 · ")+Status);
    }
    return FText::FromString((Enabled?FString(TEXT("[E] ")):FString())+Title.ToString()+TEXT("  ")+Status);
}
void AJTSMineStation::Interact_Implementation(APawn* Pawn)
{
    if (HasAuthority() && Mine && CanExecuteInteraction_Implementation(Pawn)) Mine->Use(*this,*CastChecked<AJTSCharacter>(Pawn));
}

void FJTSMineRoute::Measure()
{
    Lengths.Reset();
    float Sum=0;
    for(int32 I=0;I<Points.Num();++I)
    {
        if (I) Sum+=FVector::Distance(Points[I-1],Points[I]);
        Lengths.Add(Sum);
    }
}
FVector FJTSMineRoute::At(float Distance) const
{
    if (Points.IsEmpty()) return FVector::ZeroVector;
    const int32 I=Algo::LowerBound(Lengths,Distance);
    if(!I) return Points[0];
    if(!Points.IsValidIndex(I)) return Points.Last();
    return FMath::Lerp(Points[I-1],Points[I],(Distance-Lengths[I-1])/FMath::Max(.001f,Lengths[I]-Lengths[I-1]));
}
FJTSMineProgress& AJTSMineSettlement::State() const {return Expedition->GetMutableSnapshot().Mine;}
bool AJTSMineSettlement::Flag(FName Id) const {return Expedition->GetSnapshot().FacilityFlagIds.Contains(Id);}
bool AJTSMineSettlement::Defeated(FName Id) const {return Expedition->GetSnapshot().DefeatedEncounterIds.Contains(Id);}
AJTSMineSettlement::AJTSMineSettlement()
{
    bReplicates=true;
    bAlwaysRelevant=true;
}
void AJTSMineSettlement::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSMineSettlement,ProductionState);
    DOREPLIFETIME(AJTSMineSettlement,Skills);
    DOREPLIFETIME(AJTSMineSettlement,WorkshopScope);
    DOREPLIFETIME(AJTSMineSettlement,ReclaimTimers);
}
void AJTSMineSettlement::BindAuthorityStations()
{
    for(int32 I=1; I<=3; ++I)
    {
        const FName Tag=FJTSMineProgress::ZoneTag(I);
        const FName GuardTag=FJTSMineProgress::GuardTag(I);
        ATriggerBox* Trigger=nullptr;
        for(TActorIterator<ATriggerBox> It(GetWorld()); It; ++It)
            if(It->GetLevel()==GetLevel() && It->ActorHasTag(Tag))
            {
                Trigger=*It;
                break;
            }
        if(!Trigger) continue;
        for(TActorIterator<AJTSPlanetEnemySettlement> It(GetWorld()); It; ++It)
            if(It->GetLevel()==GetLevel() && It->ActorHasTag(GuardTag))
                AuthorityPosts[I-1].AddDefaulted_GetRef().Settlement=*It;

        FActorSpawnParameters Params;
        Params.Owner=this;
        Params.OverrideLevel=GetLevel();
        Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        auto* Panel=GetWorld()->SpawnActor<AJTSMineStation>(AJTSMineStation::StaticClass(),Trigger->GetActorTransform(),Params);
        if(!Panel) continue;
        Panel->Mine=this;
        Panel->AuthorityTrigger=Trigger;
        Panel->BindAuthorityTrigger();
        Stations.Add(Panel);
    }
}
bool AJTSMineSettlement::AuthorityAreaClear(int32 Slot)
{
    if(Slot<1 || Slot>3) return false;
    auto& ZonePosts=AuthorityPosts[Slot-1];
    // An empty, not-yet-streamed settlement is not evidence of a kill. Sample every post.
    bool Clear=!ZonePosts.IsEmpty();
    for(auto& Post:ZonePosts)
    {
        const auto* Group=Post.Settlement.Get();
        if(!Group) return false;
        const bool Alive=Group->GetSpawnedEnemyCount()>0;
        if(Alive) Post.bPopulated=true;
        if(!Post.bPopulated || Alive) Clear=false;
    }
    return Clear;
}
void AJTSMineSettlement::BindTunnelPatrols()
{
    // The conveyor and bypass use anchored, one-shot squads with the mine robot recipes.
    for (TActorIterator<AJTSPlanetEnemySettlement> It(GetWorld()); It; ++It)
        if (*It != this && It->GetLevel() == GetLevel())
            for (const auto& Model : Models)
                if (Model.GuardClass) It->BindPatrolSuppression(Model.GuardClass.Get(), PatrolClearFlag);
}

void AJTSMineSettlement::BeginPlay()
{
    Super::BeginPlay();
    if(GetNetMode()!=NM_DedicatedServer && Berths.Num()>=12) BuildBayTrim();
    RefreshProduction();
    for (TActorIterator<AJTSWindrowTurner> It(GetWorld()); It; ++It)
        if (It->GetLevel()==GetLevel() && It->ActorHasTag(TEXT("RH.Turner"))) ReclaimTurners.Add(*It);
    OnReclaimSkillUnlocked.AddUObject(this,&ThisClass::HandleTurnerUnlock);
    RefreshTurners();
    RefreshFacilities();
    if (!HasAuthority() || GetNetMode()==NM_Client || !GetGameInstance() || !Planet) return;
    Expedition=GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition.IsValid() || Roads.Num()!=4 || Models.Num()!=3 || ReaderFlags.Num()!=2 || Carts.IsEmpty()
        || Patrols.Num()!=2 || Responses.Num()<4 || Berths.Num()<12 || Waiting.Num()!=4 || Receiving.Num()!=4) return;
    BindTunnelPatrols();
    BindAuthorityStations();
    for(auto* List:{&Roads,&Posts,&Responses,&Patrols,&Freight}) for(auto& R:*List) R.Measure();
    Track.Measure(); Guide.Measure(); Stairs.Measure(); Intake.Measure();
    if(!Stairs.Points.IsEmpty())
        for(TActorIterator<AJTSSoilBed> Bed(GetWorld()); Bed; ++Bed)
            if(FBox::BuildAABB(FVector::ZeroVector,Bed->Bounds->GetUnscaledBoxExtent()).IsInside(
                Bed->Bounds->GetComponentTransform().InverseTransformPosition(Stairs.Points.Last()).GetAbs()))
            {
                ReclaimBed=*Bed;
                break;
            }
    Initialize(State());
    State().Skills.MergeBattery(Expedition->GetMutableSnapshot().MarsBMBattery);
    PublishSkills();
    Expedition->GetMutableSnapshot().RefreshMineAuthority();
    SyncGarrison();
    Sentries.SetNum(Guards.Num());
    Mobile.SetNum(State().Waves.Num());
    for(AJTSMineStation* P:Stations)
        if(P && P->Action==EJTSMineAction::Lever)
        {
            Handle=P; HandleHome=P->GetActorTransform();
            FJTSPlanetSurfaceHit Floor{};
            if(AJTSInteriorZone::ProjectFloor(Planet,HandleHome.GetLocation(),Floor))
                HandleHome.SetLocation(Floor.ImpactPoint+P->GetActorUpVector()*6.5);
            P->SetReplicateMovement(true);
            P->SetNetUpdateFrequency(60);
        }
        else if(P && P->Action==EJTSMineAction::Socket) Pedestal=P;
        else if(P && P->Action==EJTSMineAction::Worm)
        {
            P->SetNetUpdateFrequency(30);
            Cargo.SetNum(FMath::Max(Cargo.Num(),P->Slot+1));
            P->Display(false,false,false,FString());
        }
    PositionCarts(0);
    LastStep=GetWorld()->GetTimeSeconds();
    UpdateStations();
    GetWorldTimerManager().SetTimer(Timer,this,&ThisClass::Advance,.1f,true);
}
void AJTSMineSettlement::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(RailTimer);
    GetWorldTimerManager().ClearTimer(HandleTimer);
    GetWorldTimerManager().ClearTimer(Timer);
    if(HasAuthority())
        for(AJTSMineStation* Panel:Stations)
            if(IsValid(Panel) && Panel->GetOwner()==this && Panel->Action==EJTSMineAction::Authority) Panel->Destroy();
    for (auto& Unit:Units) if (Unit.IsValid()) Unit->Destroy();
    Super::EndPlay(Reason);
}
AJTSCharacter* AJTSMineSettlement::Nearest(FVector Point,float Radius) const
{
    AJTSCharacter* Found=nullptr;
    double Best=FMath::Square(Radius);
    for(auto* C:Players)
    {
        const double D=FVector::DistSquared(Point,C->GetActorLocation());
        if(D<Best){Found=C;Best=D;}
    }
    return Found;
}
void AJTSMineSettlement::StepWorkshop(float Dt)
{
    if(!HasAuthority() || !Expedition.IsValid())return;
    auto& S=State();
    if(!S.Workshop.Machines.IsEmpty())Expedition->AdvanceMarsBMBattery();
    auto& Snapshot=Expedition->GetMutableSnapshot();
    auto& Battery=Snapshot.MarsBMBattery;
    const float Before=Battery.ReserveSeconds;
    S.Workshop.Advance(Dt,S,Battery,S.FleetLimit(),[&](const FJTSWorkshopProducedRobot& Robot)
    {
        if(S.Fleet.Num()>=S.FleetLimit() || !Models.IsValidIndex(Robot.Model) || Robot.Weapons.IsEmpty())return false;
        auto& B=S.Fleet.AddDefaulted_GetRef();
        B.Model=Robot.Model;
        B.Weapons=Robot.Weapons;
        B.bEnhanced=Robot.bEnhanced;
        B.Target=Robot.Target;
        B.HP=Models[B.Model].Hull.X*B.StatScale();
        B.Bay=EJTSMineBay::Queued;
        B.Berth=FreeBerth();
        return true;
    });
    if(Before!=Battery.ReserveSeconds)
    {
        if(!Battery.HasFuel())Snapshot.FacilityFlagIds.Remove(UJTSMarsPerceptionSubsystem::UndergroundPowerFlag);
        Expedition->SyncProgression();
    }
    // The middle station remains visible to nearby clients even with both consoles closed.
    for(AJTSMineStation* Panel:Stations)
    {
        if(!IsValid(Panel) || Panel->Action!=EJTSMineAction::Manufacture || Panel->Slot!=1)continue;
        auto* View=Panel->FindComponentByClass<UJTSWorkshopProjectionComponent>();
        if(!View)
        {
            View=NewObject<UJTSWorkshopProjectionComponent>(Panel);
            View->SetIsReplicated(true);
            View->RegisterComponent();
        }
        View->Publish(S.Workshop,S.Fleet.Num()>=S.FleetLimit());
        break;
    }
}

void AJTSMineSettlement::Advance()
{
    const float Now=GetWorld()->GetTimeSeconds();
    const float Dt=FMath::Clamp(Now-LastStep,0.f,.5f);
    LastStep=Now;
    if (!Expedition.IsValid()) return;
    PublishSkills(); // BM upgrades can arrive before the breach opens.
    if (!Flag(Breach) || Dt<=0) return;
    // A host can load or replace the expedition after BeginPlay.
    if(State().Plants.IsEmpty() || State().Guards.Num()!=Guards.Num())
    {
        if(!Stairs.Points.IsEmpty())
        for(TActorIterator<AJTSSoilBed> Bed(GetWorld()); Bed; ++Bed)
            if(FBox::BuildAABB(FVector::ZeroVector,Bed->Bounds->GetUnscaledBoxExtent()).IsInside(
                Bed->Bounds->GetComponentTransform().InverseTransformPosition(Stairs.Points.Last()).GetAbs()))
            {
                ReclaimBed=*Bed;
                break;
            }
        Initialize(State());
        SyncGarrison();
    }
    for(int32 I=State().Fleet.Num();I<Units.Num();++I)
        if(Units[I].IsValid()) Units[I]->Destroy();
    Units.SetNum(State().Fleet.Num());
    for(int32 I=State().Waves.Num();I<Mobile.Num();++I)
        if(Mobile[I].Actor.IsValid()) Mobile[I].Actor->Destroy();
    Mobile.SetNum(State().Waves.Num());
    Players.Reset();
    for(auto It=GetWorld()->GetPlayerControllerIterator();It;++It)
        if(auto* C=Cast<AJTSCharacter>(It->Get()?It->Get()->GetPawn():nullptr))
            if(!C->IsBoarded() && !C->GetHealthComponent()->IsDead()) Players.Add(C);
    // Only the open mine decks use the fall return. The car and arena have separate zones.
    for(auto* C:Players)
    {
        const FVector Pos=C->GetActorLocation();
        if(C->GetGameplayPlanet()==Planet && GetActorTransform().InverseTransformPosition(Pos).Z<FallDepth
            && Platforms.Contains(AJTSInteriorZone::FindAt(GetWorld(),Pos)))
        {
            C->TeleportTo(FallReturn,GetActorRotation());
            C->GetCharacterMovement()->StopMovementImmediately();
        }
    }
    if(Players.IsEmpty())
    {
        // Keep production and the bay moving while the crew is aboard. Field combat stays paused.
        if(!State().Workshop.Machines.IsEmpty())
        {
            StepWorkshop(Dt);
            if(Now>NextSave) { NextSave=Now+30; Expedition->RequestSave(); }
        }
        if(!State().Fleet.IsEmpty()) StepHangar(Dt);
        if(ReclaimBed.IsValid() && (State().Skills.Unlocked(49) || State().Skills.Unlocked(7)))
        {
            StepReclaim(Dt);
            if(Now>NextSave) { NextSave=Now+30; Expedition->RequestSave(); }
        }
        if(State().PlayerProduction() && (State().Batch+=Dt)>=5.f)
        {
            State().Batch-=5.f;
            Produce(State());
            if(Now>NextSave) { NextSave=Now+30; Expedition->RequestSave(); }
        }
        PublishProduction();
        for (auto* List : {&Sentries,&Mobile})
            for(auto& Unit : *List)
                if(auto* A=Unit.Actor.Get()) A->GetMarsRobot()->Combat->Orders(A->GetActorLocation(),Players);
        return;
    }
    if(Carrier.IsValid() && !Players.Contains(Carrier.Get())) Carrier.Reset();
    FindExposedWorms();
    MoveCargo(Dt);
    // Sample the same rail clock between settlement steps without running AI or production faster.
    if(Flag(RailFlag) && !GetWorldTimerManager().IsTimerActive(RailTimer))
    {
        GetWorldTimerManager().SetTimer(RailTimer,FTimerDelegate::CreateWeakLambda(this,[this]()
        {
            if(Players.IsEmpty() || !Expedition.IsValid() || !Flag(Breach) || !Flag(RailFlag))
            {
                GetWorldTimerManager().ClearTimer(RailTimer);
                return;
            }
            const float Elapsed=GetWorld()->GetTimeSeconds()-LastStep;
            if(Elapsed>0.f) PositionCarts(RotationTime+FMath::Min(Elapsed,.5f));
        }),1.f/30.f,true);
    }
    for(int32 I=0;I<Guards.Num();++I)
    {
        float& HP=State().Guards[I];
        if(HP<=0) continue;
        Defend(Sentries[I],Guards[I].Point,HP,Guards[I].Model,Guards[I].Sector);
        if(HP<=0) KillGuard(I);
    }
    if(ReclaimBed.IsValid()) StepReclaim(Dt);
    StepWorkshop(Dt);
    if(Nearest(GetActorLocation(),25500) || !State().Fleet.IsEmpty() || State().PlayerProduction())
    {
        StepFactory(Dt);
        StepWaves(Dt);
        StepFleet(Dt);
    }
    UpdateStations();
    if (Now>NextSave && (State().PlayerProduction() || !State().Fleet.IsEmpty() || State().Worms>0 || State().Skills.Unlocked(49) || !State().Workshop.Machines.IsEmpty()))
    {
        NextSave=Now+30;
        Expedition->RequestSave();
    }
}
void AJTSMineSettlement::SyncGarrison()
{
    // Authored indices are save IDs. Extending the roster must never revive a cleared post.
    auto& Health=State().Guards;
    if(Health.Num()>Guards.Num())Health.SetNum(Guards.Num());
    while(Health.Num()<Guards.Num()) Health.Add(Guards[Health.Num()].HP);
}

bool AJTSMineSettlement::WithinSector(int32 Index,const FVector& Point) const
{
    if(!Sectors.IsValidIndex(Index)) return true;
    const auto& Home=Sectors[Index];
    const FVector Up=GetActorUpVector();
    for(int32 I=0;I<Sectors.Num();++I)
    {
        if(I==Index)continue;
        const auto& Other=Sectors[I];
        const FVector Offset=Point-Other.Center;
        if(Offset.SizeSquared()>FMath::Square(Other.Radius)+FMath::Square(200.f) ||
            FMath::Abs(Offset.Dot(Up))>200.) continue;
        const FVector Planar=FVector::VectorPlaneProject(Offset,Up);
        if(Planar.SizeSquared()>FMath::Square(Other.Radius)) continue;
        // The near third spans from R to R/3 on the approach axis.
        const FVector Inward=FVector::VectorPlaneProject(Home.Center-Other.Center,Up).GetSafeNormal();
        if(!Home.Neighbours.Contains(I) || Planar.Dot(Inward)<Other.Radius/3.) return false;
    }
    return true;
}

bool AJTSMineSettlement::IsFieldTarget(const AActor* Bot) const
{
    const int32 I=Units.IndexOfByPredicate([Bot](const auto& Entry){return Entry.Get()==Bot;});
    if(!Bot || !Expedition.IsValid() || !State().Fleet.IsValidIndex(I)) return false;
    const auto& B=State().Fleet[I];
    return B.Bay==EJTSMineBay::Field && !B.Repair && B.HP>0 && !Players.IsEmpty();
}

void AJTSMineSettlement::HitFleet(AActor* Bot,float Damage)
{
    if(!HasAuthority() || Damage<=0 || !IsFieldTarget(Bot)) return;
    const int32 I=Units.IndexOfByPredicate([Bot](const auto& Entry){return Entry.Get()==Bot;});
    auto& B=State().Fleet[I];
    B.HP=FMath::Max(0.f,B.HP-Damage);
    if(B.HP<=0) B.Repair=B.Returning=true;
}

bool AJTSMineSettlement::Cleared(int32 District,int32 Stage) const
{
    for(int32 I=0;I<Guards.Num();++I)
        if(Guards[I].District==District && Guards[I].Stage==Stage && State().Guards[I]>0) return false;
    return true;
}
void AJTSMineSettlement::KillGuard(int32 I)
{
    auto& G=Guards[I];
    if(Sentries[I].Actor.IsValid()) Sentries[I].Actor->Destroy();
    Sentries[I]={};
    State().Guards[I]=0;
    State().AwardRobotParts(G.Model);
    if(G.Model>0) State().Wallet[G.District==0||G.District==3?1:2]++;
    Expedition->RequestSave();
}
AJTSPlanetSurfaceCreature* AJTSMineSettlement::SpawnRobot(int32 Model,const FVector& Point,const FQuat& Facing,const FJTSMineUnit* Allied)
{
    if (!HasAuthority() || !Models.IsValidIndex(Model) || Model>2) return nullptr;
    UClass* Recipe=Models[Model].GuardClass.Get();
    if (!Recipe) Recipe=AJTSPlanetSurfaceCreature::StaticClass();
    FActorSpawnParameters Params;
    Params.Owner=this;
    Params.OverrideLevel=GetLevel();
    Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Bot=GetWorld()->SpawnActor<AJTSPlanetSurfaceCreature>(Recipe,FTransform(Facing,Point),Params);
    if (!Bot) return nullptr;
    FJTSRobotSetup Setup;
    Setup.Planet=Planet;
    Setup.Tier=static_cast<EJTSRobotTier>(Model);
    Setup.Profile=RobotProfile;
    Setup.bFleet=Allied!=nullptr;
    Setup.Beam=Block;
    Setup.Warning=Warning;
    Setup.Burning=Burning;
    if (Allied)
    {
        Setup.Weapons=Allied->Weapons;
        Setup.bEnhanced=Allied->bEnhanced;
        auto* Health=Bot->FindComponentByClass<UJTSHealthComponent>();
        Health->SetInvulnerable(true);
        Health->SetMaxHealth(Models[Model].MaxHull(*Allied));
    }
    if (!Bot->InstallMarsRobot(Setup)) { Bot->Destroy(); return nullptr; }
    return Bot;
}

void AJTSMineSettlement::MoveFleetUnit(int32 Index,int32 Model,const FVector& Point,const FVector& Facing)
{
    if (Units.Num()<=Index) Units.SetNum(Index+1);
    auto* Bot=Units[Index].Get();
    const auto& Allied=State().Fleet[Index];
    if (Bot && !Bot->GetMarsRobot()->MatchesFleet(Allied))
    {
        Bot->Destroy();
        Bot=nullptr;
    }
    if (Bot) Bot->GetMarsRobot()->SetFleetTarget(Point,Facing);
    else
    {
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Point);
        Units[Index]=SpawnRobot(Model,Point,FRotationMatrix::MakeFromZX(Up,GetActorForwardVector()).ToQuat(),&Allied);
        Bot=Units[Index].Get();
    }
    if(Bot)
    {
        auto* Health=Bot->FindComponentByClass<UJTSHealthComponent>();
        const float Hull=Models[Model].MaxHull(Allied);
        if(Health->GetMaxHealth()!=Hull) Health->SetMaxHealth(Hull,false);
        // A disabled ally walks back for repair instead of entering creature death.
        const float Current=FMath::Clamp(Allied.HP,.01f,Hull);
        if(Current!=Health->GetHealth()) Health->RestoreAuthoritativeHealth(Current);
    }
}

bool AJTSMineSettlement::Defend(FJTSMineSentry& U,FVector Point,float& HP,int32 Model,int32 Sector)
{
    if (!HasAuthority() || !Models.IsValidIndex(Model) || Model>2) return false;
    auto* Bot=U.Actor.Get();
    if (Bot && int32(Bot->GetMarsRobot()->GetTier())!=Model)
    {
        Bot->Destroy();
        U={};
        Bot=nullptr;
    }
    if(Bot)
    {
        auto* Health=Bot->FindComponentByClass<UJTSHealthComponent>();
        HP=FMath::Min(HP,Health->GetHealth());
        if(HP<=0) return false;
        if(HP<Health->GetHealth()) Health->RestoreAuthoritativeHealth(HP);
    }
    auto* C=Nearest(Point,3200);
    if(!C && Bot) C=Nearest(Bot->GetActorLocation(),3200);
    // Field units wake the same actors as an on-foot player, including on a remote route.
    TArray<AActor*,TInlineAllocator<12>> Nearby;
    for(int32 I=0;I<Units.Num();++I)
    {
        auto* Unit=Units[I].Get();
        if(!Unit || !State().Fleet.IsValidIndex(I))continue;
        const auto& B=State().Fleet[I];
        if(B.Bay==EJTSMineBay::Field && B.HP>0 && !B.Repair &&
            FVector::DistSquared(Unit->GetActorLocation(),Point)<FMath::Square(3400.)) Nearby.Add(Unit);
    }
    if(!C && Nearby.IsEmpty())
    {
        if(Bot) Bot->Destroy();
        U={};
        return false;
    }
    if(!Bot)
    {
        FJTSPlanetSurfaceHit Floor;
        if(AJTSInteriorZone::ProjectGameplayGround(Planet,Point,Floor)
            && FVector::Dist(Floor.ImpactPoint,Point)<120) Point=Floor.ImpactPoint;
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Point);
        const FQuat Facing=FRotationMatrix::MakeFromZX(Up,(C?C->GetActorLocation():Nearby[0]->GetActorLocation())-Point).ToQuat();
        Bot=SpawnRobot(Model,Point,Facing);
        if(!Bot) return false;
        Bot->FindComponentByClass<UJTSHealthComponent>()->SetMaxHealth(HP,true);
        SpawnedEnemies.RemoveAll([](const auto& A){return !A.IsValid();});
        SpawnedEnemies.Add(Bot);
        U.Actor=Bot;
    }
    auto* Combat=Bot->GetMarsRobot()->Combat.Get();
    Combat->Orders(Point,Players);
    Combat->SetDefence(*this,Sector,Nearby);
    return Combat->IsEngaged() || FVector::DistSquared(Bot->GetActorLocation(),Point)>FMath::Square(135.);
}

bool AJTSMineSettlement::IsEscorted(const AJTSMineStation& Station) const
{
    if(Station.Mine!=this || Station.Action!=EJTSMineAction::Worm || !Cargo.IsValidIndex(Station.Slot)) return false;
    const auto& X=Cargo[Station.Slot];
    return X.Mode==FJTSMineCargo::Guide || X.Mode==FJTSMineCargo::Follow;
}

void AJTSMineSettlement::HitEscort(AJTSMineStation& Station,float Damage)
{
    if(!HasAuthority() || Damage<=0 || !IsEscorted(Station)) return;
    auto& X=Cargo[Station.Slot];
    X.Health-=Damage;
    if(X.Health>0) return;
    X={};
    X.Mode=FJTSMineCargo::Rest;
    X.Delay=10;
    Station.Display(false,false,false,FString());
}
