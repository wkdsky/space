#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "EngineUtils.h"
#include "Components/BoxComponent.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequence.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Player/JTSPlayerController.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Planets/Mars/JTSMineTerminal.h"

void AJTSMineSettlement::DropScent(const AActor& Boss)
{
    if (!HasAuthority() || !Planet || !Expedition.IsValid()) return;
    const FVector Origin=Boss.GetActorLocation();
    const FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Origin);
    for (AJTSMineStation* P : Stations)
    {
        if (!P || P->Action!=EJTSMineAction::Scent) continue;
        P->SetReplicateMovement(true);
        const FVector Side=FVector::VectorPlaneProject(P->GetActorLocation()-Origin,Up).GetSafeNormal();
        for (int Angle : {0,90,-90,180})
        {
            FJTSPlanetSurfaceHit Hit;
            const FVector Target=Origin+Side.RotateAngleAxis(Angle,Up)*260.;
            if (!AJTSInteriorZone::ProjectFloor(Planet,Target,Hit) || FVector::Dist(Hit.ImpactPoint,Target)>120) continue;
            P->SetActorLocation(Hit.ImpactPoint+Up*65);
            break;
        }
    }
    UpdateStations();
}

void AJTSMineSettlement::FindExposedWorms()
{
    if (!Flag(PrintFlag) || !Players.ContainsByPredicate([](const AJTSCharacter* C){return C->HasCommunicatorInHand();})) return;
    auto* Slot=Cargo.FindByPredicate([](const FJTSMineCargo& X){return X.Mode==FJTSMineCargo::Unused;});
    if (!Slot) return;
    for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
    {
        const FVector Pos=It->GetActorLocation();
        if (!It->IsAlive() || !Nearest(Pos,420)) continue;
        auto* T=It->FindComponentByClass<UJTSCreatureTacticsComponent>();
        if (!T || T->bIsTamed || !T->IsExposedRoomWorm()) continue;
        for (auto* C : Players)
        {
            if (!C->HasCommunicatorInHand() || FVector::DistSquared(Pos,C->GetActorLocation())>FMath::Square(420.)) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(WormSignal),false,C);
            Query.AddIgnoredActor(*It);
            if (GetWorld()->LineTraceTestByChannel(C->GetPawnViewLocation(),Pos+It->GetActorUpVector()*48,ECC_Visibility,Query)) continue;
            T->SetWormTamed(true);
            if (!T->bIsTamed) break;
            Slot->Source=*It;
            Slot->Mode=FJTSMineCargo::Closing;
            Slot->Delay=1.2f;
            return;
        }
    }
}

namespace
{
    FTransform LeverPose(const AActor& Base,float Pull,float Lift=0)
    {
        const auto Rotation=Base.GetActorQuat()*FQuat(FVector::RightVector,FMath::DegreesToRadians(26.-58.*Pull));
        return FTransform(Rotation,Base.GetActorLocation()+Base.GetActorUpVector()*36+Rotation.GetUpVector()*Lift);
    }
}

void AJTSMineSettlement::ToggleDebugRail()
{
    if (!HasAuthority() || !GetGameInstance() || LeverFlag.IsNone() || RailFlag.IsNone()) return;
    auto* E=GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!E) return;
    GetWorldTimerManager().ClearTimer(HandleTimer);
    LeverHolder.Reset();
    if (E->GetSnapshot().FacilityFlagIds.Contains(RailFlag))
    {
        GetWorldTimerManager().ClearTimer(RailTimer);
        E->ClearFacilityFlag(RailFlag);
    }
    else E->GrantProgression({LeverFlag,RailFlag},{});
    if (Expedition.IsValid()) SyncHandle();
}

void AJTSMineSettlement::SyncHandle()
{
    if(!Handle.IsValid() || !Pedestal.IsValid() || GetWorldTimerManager().IsTimerActive(HandleTimer)) return;
    auto* H=Handle.Get();
    if(LeverHolder.IsValid() && !LeverHolder->IsBoarded() && !LeverHolder->GetHealthComponent()->IsDead()) return;
    LeverHolder.Reset();
    if(H->GetAttachParentActor() && H->GetAttachParentActor()!=Planet)
        H->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    const auto Pose=Flag(LeverFlag)?LeverPose(*Pedestal.Get(),Flag(RailFlag)?1:0):HandleHome;
    if(!H->GetActorTransform().Equals(Pose,.01)) H->SetActorTransform(Pose);
}

void AJTSMineSettlement::MoveHandle()
{
    if(!Handle.IsValid() || !Pedestal.IsValid() || !Expedition.IsValid())
    {
        GetWorldTimerManager().ClearTimer(HandleTimer);
        return;
    }
    const float T=FMath::Clamp(float((GetWorld()->GetTimeSeconds()-HandleStart)/(Pulling?.72:1.05)),0.f,1.f);
    FTransform Pose;
    if(Pulling) Pose=LeverPose(*Pedestal.Get(),FMath::SmoothStep(0.f,1.f,T));
    else if(T<.65f) Pose.Blend(InsertFrom,LeverPose(*Pedestal.Get(),0,42),FMath::SmoothStep(0.f,.65f,T));
    else Pose=LeverPose(*Pedestal.Get(),0,42*(1-FMath::SmoothStep(.65f,1.f,T)));
    Handle->SetActorTransform(Pose);
    if(T>=1)
    {
        GetWorldTimerManager().ClearTimer(HandleTimer);
        Expedition->SetFacilityFlag(Pulling?RailFlag:LeverFlag);
        Expedition->RequestSave();
        UpdateStations();
    }
}

void AJTSMineSettlement::UpdateStations()
{
    using A=EJTSMineAction;
    auto& S=State();
    // A station can be used after a new expedition replaces the snapshot
    // and before the first settlement timer callback.
    Initialize(S);
    PublishProduction();
    SyncGarrison();
    if (Defeated(King)) Expedition->RevealWormKey();
    if (Carrier.IsValid() && (!Carrier->GetInventoryComponent() || !Carrier->GetInventoryComponent()->GetItemCount(EJTSItemId::WormKingPheromone)))
        Carrier.Reset();
    SyncHandle();
    const bool MovingHandle=GetWorldTimerManager().IsTimerActive(HandleTimer);
    for(AJTSMineStation* P:Stations)
    {
        if(!P) continue;
        if(P->IsReclaimPanel())
        {
            const bool Active=IsFacilityActive(P->Slot);
            FString Status;
            if(P->Slot==49 && Active)
            {
                const int32 Share=S.LarvaeTenths();
                const int32 Limit=S.SwarmCapacity();
                if(P->Readings.Num()!=4 || P->Readings[0]!=S.LarvaeCount || P->Readings[1]!=S.AdultCount
                    || P->Readings[2]!=Limit || P->Readings[3]!=Share)
                {
                    P->Readings={S.LarvaeCount,S.AdultCount,Limit,Share};
                    P->RefreshReadings();
                    P->ForceNetUpdate();
                }
                if(IsSkillUnlocked(15))
                    Status=FString::Printf(TEXT("切换繁育比例 · 当前 %d:%d"),Share,10-Share);
            }
            P->Display(Active,false,Active,Status);
            continue;
        }
        if(P->IsBioStation()){ UpdateBioStation(*P); continue; }
        bool Show=true,On=false,Can=false;
        FString Text;
        int I=P->Slot;
        switch(P->Action)
        {
        case A::Key:
            On=Flag(KeyFlag); Can=!On;
            if(On) Text=TEXT("全队已取得");
            break;
        case A::Reader:
            On=Flag(ReaderFlags[I]);
            Can=!On && Flag(KeyFlag) && Cleared(4+I,0);
            if(!Can) Text=On?TEXT("已授权"):!Flag(KeyFlag)?TEXT("需要共享密钥"):TEXT("先清除控制平台守军");
            break;
        case A::Authority:
        {
            const bool Clear=AuthorityAreaClear(I);
            const bool Prior=I==1 || (S.HasAuthorization(1) && (I==2 || S.HasAuthorization(2)));
            On=S.HasAuthorization(I);
            Can=!On && Flag(AccessFlag) && Prior && Clear;
            if(On) Text=TEXT("全队已授权");
            else if(!Flag(AccessFlag)) Text=TEXT("先解锁 N0 双中控");
            else if(!Prior) Text=TEXT("先领取上一区加工权限");
            else Text=Clear?TEXT("接管加工权限"):TEXT("清除本区驻军");
            break;
        }
        case A::Indicator: On=Flag(ReaderFlags[I]);break;
        case A::Lever:
            Show=Defeated(King) || Flag(LeverFlag);
            Can=Show && !LeverHolder.IsValid() && !MovingHandle && !Flag(LeverFlag);
            break;
        case A::Scent: Show=Can=Defeated(King) && !Flag(PrintFlag) && !Carrier.IsValid();break;
        case A::Socket:
            On=Flag(RailFlag);
            Can=!On && !MovingHandle && (Flag(LeverFlag) || LeverHolder.IsValid());
            Text=On?TEXT("已运行"):MovingHandle?(Pulling?TEXT("启动中"):TEXT("插入中")):
                Flag(LeverFlag)?TEXT("拉下拉杆，启动矿车"):LeverHolder.IsValid()?TEXT("插入拉杆"):TEXT("需要蠕王巢穴的拉杆");
            break;
        case A::Exchange:
            Show=Can=false;
            break;
        case A::Worm:
        {
            auto M=Cargo[I].Mode;
            Show=Flag(Breach) && M!=FJTSMineCargo::Unused && M!=FJTSMineCargo::Closing && M!=FJTSMineCargo::Rest;
            On=Show;
            Can=M==FJTSMineCargo::Calm || M==FJTSMineCargo::Delivered || M==FJTSMineCargo::Follow || M==FJTSMineCargo::Guide;
            Text=(M==FJTSMineCargo::Follow || (M==FJTSMineCargo::Guide && Cargo[I].Handler.IsValid()))?TEXT("停下"):Can?TEXT("跟随"):(M==FJTSMineCargo::Burrowing || M==FJTSMineCargo::Planting)?TEXT("钻入土壤"):TEXT("运输中");
            break;
        }
        case A::Harvest:
            Can=true;
            Text=FString::Printf(TEXT("投入 1 蠕窝 → 按重量入库 · 累计 %d"),S.Harvest);
            break;
        case A::Plow:
            Can=S.Plow<4 && S.AvailableParts()>=2;
            Text=FString::Printf(TEXT("T%d · %s"),S.Plow,S.Plow>=4?TEXT("连续巡航"):
                S.Plow==3?TEXT("连续巡航 · 2 零件"):S.Plow==2?TEXT("提速 / 休息 3 秒 · 2 零件"):TEXT("自动慢行 / 休息 8 秒 · 2 零件"));break;
        case A::Manufacture:
            Show=Can=I!=1;
            Text=I==0?JTSFleetSummary(S.Fleet,S.FleetLimit()):
                FString::Printf(TEXT("蠕窝 %.2f kg · 零件 %d"),Expedition->GetSnapshot().MarsBMBattery.PoolKg(),S.AvailableParts());
            break;
        case A::Research:
            Can=Flag(Breach);
            Text=TEXT("打开复垦技能树");
            break;
        case A::Select: Can=!S.Fleet.IsEmpty(); Text=Selected<0?TEXT("全队"):FString::Printf(TEXT("机体 %d"),Selected+1);break;
        case A::Assign:
            if(I>=0){Can=true;Text=JTSFleetSummary(S.Fleet,S.FleetLimit());break;}
            for(int J=0;J<S.Fleet.Num();++J)
                if(Selected<0||Selected==J)
                {
                    if(S.Fleet[J].Wait<=0 && S.Fleet[J].Target!=I) Can=true;
                    if(I>=0 && S.Fleet[J].Target==I) On=true;
                }
            Text=Selected<0?TEXT("全队"):FString::Printf(TEXT("机体 %d"),Selected+1);
            if(I>=0) Text+=S.Plants[I].Held()?TEXT(" · 已占领"):TEXT(" · 未控制");
            break;
        case A::Split:
            Can=S.PlayerProduction();
            Text=Can?FString::Printf(TEXT("直存%d 加工%d"),4-S.Split,S.Split):TEXT("需控制四厂并集齐四项权限");break;
        case A::Relay:
            On=S.Plants[I].Held();Can=!On && Cleared(I,5);
            Text=On?TEXT("已接管"):!Can?TEXT("清除厂内守军"):S.Plants[I].Locks>0?TEXT("拆除锁扣"):TEXT("架设中继");break;
        default:continue;
        }
        P->Display(Show,On,Can,Text);
    }
}
void AJTSMineSettlement::Use(AJTSMineStation& P,AJTSCharacter& C)
{
    if(!HasAuthority() || !Expedition.IsValid() || (!Flag(Breach) && !P.IsTable()) || P.Mine!=this || !Stations.Contains(&P)) return;
    UpdateStations();
    if(!P.CanExecuteInteraction_Implementation(&C)) return;
    using A=EJTSMineAction;
    auto& S=State();
    int I=P.Slot;
    if(P.IsReclaimPanel())
    {
        ReadFacility(C,I);
        if(I==49 && S.Skills.Unlocked(49) && S.Skills.Unlocked(15))
        {
            S.SwarmRatioIndex=(FMath::Clamp(S.SwarmRatioIndex,0,2)+1)%3;
            UpdateStations();
            Expedition->RequestSave();
        }
        return;
    }
    if(P.IsBioStation())
    {
        if(P.Action<=A::BioOutlet) ReadFacility(C,47);
        else if(P.Action==A::Doser) ReadFacility(C,12);
        if(UseBioStation(P,C))
        {
            Expedition->RequestSave();
            UpdateStations();
        }
        return;
    }
    switch(P.Action)
    {
    case A::Authority:
        // UpdateStations and CanExecuteInteraction just rechecked clearance, order, range and possession.
        if(!Expedition->SetFacilityFlag(FJTSMineProgress::AuthFlag(I))) return;
        break;
    case A::Key: Expedition->SetFacilityFlag(KeyFlag);break;
    case A::Reader:
        Expedition->SetFacilityFlag(ReaderFlags[I]);
        if(Flag(ReaderFlags[1-I])) Expedition->SetFacilityFlag(AccessFlag);
        break;
    case A::Lever:
    {
        if(Handle.Get()!=&P || !C.GetMesh()) return;
        const FName Grip=C.GetMesh()->DoesSocketExist(TEXT("GripSocket_L"))?TEXT("GripSocket_L"):TEXT("hand_l");
        if(!P.AttachToComponent(C.GetMesh(),FAttachmentTransformRules::SnapToTargetNotIncludingScale,Grip)) return;
        P.SetActorRelativeLocation(FVector(0,0,-52));
        LeverHolder=&C;
        P.ForceNetUpdate();
        break;
    }
    case A::Socket:
        if(!Handle.IsValid() || Pedestal.Get()!=&P) return;
        Pulling=Flag(LeverFlag);
        if(!Pulling && LeverHolder.Get()!=&C) return;
        Handle->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        InsertFrom=Handle->GetActorTransform();
        LeverHolder.Reset();
        HandleStart=GetWorld()->GetTimeSeconds();
        GetWorldTimerManager().SetTimer(HandleTimer,this,&ThisClass::MoveHandle,1.f/60.f,true);
        break;
    case A::Scent:
        if (C.GetInventoryComponent()->TryAddItemById(EJTSItemId::WormKingPheromone, 1)) Carrier=&C;
        break;
    case A::Exchange:
        return;
    case A::Worm:
    {
        auto& X=Cargo[I];
        if(X.Mode==FJTSMineCargo::Follow)
        {
            if(X.Handler.Get()!=&C) return;
            X.Handler.Reset();
            X.Trail.Reset();
            X.Mode=FJTSMineCargo::Calm;
            break;
        }
        if(X.Mode==FJTSMineCargo::Guide && X.Handler.IsValid())
        {
            if(X.Handler.Get()!=&C) return;
            X.Handler.Reset();
            X.Trail.Reset();
            break;
        }
        int Count=0;
        for(const auto& Other:Cargo)
            if((Other.Mode==FJTSMineCargo::Follow || Other.Mode==FJTSMineCargo::Guide) && Other.Handler.Get()==&C) ++Count;
        if(Count>=3)
        {
            if(auto* PC=Cast<AJTSPlayerController>(C.GetController()))
                PC->ClientShowExpeditionNotice(FText::FromString(TEXT("最多同时带领三只蠕虫")));
            return;
        }
        X.Delay=0;
        X.Handler=&C;
        if(X.Mode==FJTSMineCargo::Guide) break;
        X.Mode=X.Mode==FJTSMineCargo::Delivered?FJTSMineCargo::Guide:FJTSMineCargo::Follow;
        X.Seat=-1;
        break;
    }
    case A::Harvest:
        for(const auto& Item:C.GetInventoryComponent()->GetItemSlots())
        {
            if(Item.ItemId!=EJTSItemId::Vermicake || Item.IsEmpty())continue;
            const int Grams=Item.BlockGrams.IsEmpty()?1000:Item.BlockGrams[0];
            if(Grams>0 && C.GetInventoryComponent()->TryRemoveItem(EJTSItemId::Vermicake,1))
                CreditHarvest(1,Grams);
            break;
        }
        break;
    case A::Plow:if(S.SpendParts(2))S.Plow++;break;
    case A::Research:
    case A::Manufacture:
        AJTSMineTerminal::Open(P,C);
        return;
    case A::Select:
        do { if(++Selected>=S.Fleet.Num()) Selected=-1; }
        while(Selected>=0 && S.Fleet[Selected].Wait>0);
        break;
    case A::Assign:
        if(I>=0){AJTSMineTerminal::Open(P,C);return;}
        for(int J=0;J<S.Fleet.Num();++J)
        {
            auto& B=S.Fleet[J];
            if((Selected<0 || Selected==J) && B.Wait<=0 && B.Target!=I)
            {
                B.Target=I;
                B.TargetStage=INDEX_NONE;
                if(B.Route>=0) B.Returning=true;
            }
        }
        break;
    case A::Split:S.Split=(S.Split+1)%5;break;
    case A::Relay:
        if(S.Plants[I].Locks>0) S.Plants[I].Locks=FMath::Max(0.f,S.Plants[I].Locks-18);
        else S.Plants[I].Relay=0;
        break;
    default:return;
    }
    Expedition->RequestSave();
    UpdateStations();
}

namespace
{
    constexpr float RailPeriod=78.f;
    float CartDistance(float Time,int32 Index,int32 Count,float Length)
    {
        return FMath::Fmod(Time/RailPeriod+float(Index)/Count,1.f)*Length;
    }
}

void AJTSMineSettlement::PositionCarts(float Phase)
{
    if(Track.Length()<=KINDA_SMALL_NUMBER) return;
    for(int I=0;I<Carts.Num();++I)
    {
        const float D=CartDistance(Phase,I,Carts.Num(),Track.Length());
        const FVector Pos=Track.At(D);
        auto* Car=Carts[I].Get();
        if(!Car) continue;
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Pos);
        const float Length=Track.Length();
        const auto Sample=[this,Length](float S){return Track.At(FMath::Fmod(S+Length,Length));};
        const FVector Forward=Sample(D+45)-Sample(D-45);
        Car->SetActorLocationAndRotation(Pos,FRotationMatrix::MakeFromZX(Up,Forward).ToQuat(),false);
    }
}

void AJTSMineSettlement::MoveCargo(float Dt)
{
    using W=FJTSMineCargo;
    static const FName CargoSocket(TEXT("WormCargoSocket"));
    const bool Powered=Flag(RailFlag);
    if(Track.Length()<=KINDA_SMALL_NUMBER) return;
    if(Powered) RotationTime=FMath::Fmod(RotationTime+Dt,RailPeriod);
    const auto Vacant=[this](W::EMode M)
    {
        for(int J=0;J<4;J++)if(!Cargo.ContainsByPredicate([=](const W& X){return (X.Mode==M || (M==W::Queue && X.Mode==W::Approaching)) && X.Seat==J;}))return J;
        return -1;
    };
    PositionCarts(RotationTime);
    for(int I=0;Powered && I<Carts.Num();++I)
    {
        if(!Carts[I]) continue;
        const float Length=Track.Length();
        const float D=CartDistance(RotationTime,I,Carts.Num(),Length);

        W* Rider=Cargo.FindByPredicate([I](const W& X){return X.Mode==W::Riding && X.Seat==I;});
        // Unload before turning back, while still alongside the receiving bay.
        const float ToBay=(Track.Lengths.IsValidIndex(Track.Destination) ? Track.Lengths[Track.Destination] : Length*.5f)-D;
        if(Rider && ToBay>=0 && ToBay<140)
        {
            const int Free=Vacant(W::Delivered);
            if(Free>=0){Rider->Mode=W::Delivered;Rider->Seat=Free;}
        }
        if(!Rider && D<140)
        {
            W* Head=Cargo.FindByPredicate([](const W& X){return X.Mode==W::Queue && X.Seat==0;});
            if(!Head) continue;
            Head->Mode=W::Riding;
            Head->Seat=I;
            for(W& WaitingWorm:Cargo)
                if(WaitingWorm.Mode==W::Queue || WaitingWorm.Mode==W::Approaching) --WaitingWorm.Seat;
        }
    }
    for(AJTSMineStation* P:Stations)
    {
        if(!P || P->Action!=EJTSMineAction::Worm)continue;
        auto& X=Cargo[P->Slot];
        if(X.Mode==W::Riding)
        {
            AActor* Car=Carts[X.Seat];
            if(Car && P->GetAttachParentActor()!=Car)
            {
                P->AttachToActor(Car,FAttachmentTransformRules::SnapToTargetNotIncludingScale,CargoSocket);
                P->ForceNetUpdate();
            }
            continue;
        }
        if(P->GetAttachParentSocketName()==CargoSocket)
        {
            P->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
            P->ForceNetUpdate();
        }
        if(X.Mode==W::Unused) continue;
        const FVector Pos=P->GetActorLocation();
        FVector Next=Pos;
        FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Pos);
        FVector Heading=P->GetActorForwardVector();
        auto* Handler=X.Handler.Get();
        if(X.Mode==W::Rest){if((X.Delay-=Dt)<=0) X={}; continue;}
        if(X.Mode==W::Closing)
        {
            auto* Source=X.Source.Get();
            if(!Source || !Source->IsAlive()){X={};continue;}
            if((X.Delay-=Dt)>0) continue;
            // Transfer the closed worm to the replicated freight actor, releasing its ambush slot.
            auto* T=Source->FindComponentByClass<UJTSCreatureTacticsComponent>();
            if(!T || !T->WormTransition || !T->AdultWormMesh){X={};continue;}
            P->SetWormBody(T->IsYoungRoomWorm() && T->YoungWormMesh ? T->YoungWormMesh.Get() : T->AdultWormMesh.Get(),T->WormTransition);
            P->SetActorLocationAndRotation(Source->GetActorLocation()+Source->GetActorUpVector()*36,Source->GetActorQuat());
            Source->Destroy();
            X={}; X.Mode=W::Calm; X.Delay=15;
            X.Surface=P->GetActorLocation();
            continue;
        }
        if(X.Mode==W::Calm)
        {
            // Only the first invitation expires. A commanded stop is indefinite.
            if(X.Delay<=0) continue;
            X.Delay-=Dt;
            const double Phase=(15-X.Delay)*.65;
            const auto Tangent=FVector::VectorPlaneProject(GetActorRightVector(),Up).GetSafeNormal();
            const auto Desired=X.Surface+Tangent*32*FMath::Sin(Phase)
                +Up.Cross(Tangent)*19*(1.-FMath::Cos(Phase));
            FJTSPlanetSurfaceHit Floor{};
            if(AJTSInteriorZone::ProjectFloor(Planet,Desired,Floor) && FVector::Dist(Floor.ImpactPoint,Desired)<65
                && !GetWorld()->LineTraceTestByChannel(Pos,Desired,ECC_WorldStatic,FCollisionQueryParams(NAME_None,false,P)))
                Next=Floor.ImpactPoint+Up*36;
            if(X.Delay<=0){X.Mode=W::Burrowing;X.Surface=Next;X.Delay=1.5f;}
        }
        else if(X.Mode==W::Planting || X.Mode==W::Burrowing)
        {
            X.Delay-=Dt;
            const double Alpha=FMath::SmoothStep(0.,1.,1.-X.Delay/1.5);
            Next=X.Surface-Up*(115*Alpha);
            if(X.Delay<=0)
            {
                if(X.Mode==W::Planting)
                {
                    auto& Soil=State();
                    if(Soil.Worms>=Soil.SwarmCapacity())
                    {
                        // A birth can fill the last slot during the burrow animation.
                        X.Mode=W::Guide;
                        Next=X.Surface;
                        P->SetActorLocation(Next);
                        continue;
                    }
                    ++Soil.Worms;
                    Expedition->RequestSave();
                }
                X={};
                P->Display(false,false,false,FString());
                continue;
            }
        }
        else if(X.Mode==W::Follow || X.Mode==W::Guide)
        {
            if(!Handler || !Players.Contains(Handler))
            {
                X.Handler.Reset(); X.Trail.Reset();
                if(X.Mode==W::Follow) X.Mode=W::Calm;
                continue;
            }
            int Rank=0;
            for(int J=0;J<P->Slot;++J)
                if(Cargo[J].Mode==X.Mode && Cargo[J].Handler==X.Handler) ++Rank;
            FVector Goal=Handler->GetActorLocation()-Handler->GetActorUpVector()*56;
            FJTSPlanetSurfaceHit Foot{};
            if(AJTSInteriorZone::ProjectFloor(Planet,Goal,Foot))
                Goal=Foot.ImpactPoint+Handler->GetActorUpVector()*36;
            const auto OnSoil=[this,&X](const FVector& Point)
            {
                if(X.Mode!=W::Guide || !ReclaimBed.IsValid()) return false;
                const auto* Bounds=ReclaimBed->Bounds.Get();
                const auto Local=Bounds->GetComponentTransform().InverseTransformPosition(Point);
                const auto Size=Bounds->GetUnscaledBoxExtent();
                return FMath::Abs(Local.X)<Size.X-20 && FMath::Abs(Local.Y)<Size.Y-20 && FMath::Abs(Local.Z)<85;
            };
            // Let every follower reach soil even if the handler stops just inside the bed.
            const bool Entering=OnSoil(Goal);
            // Follow sampled footsteps through bends and the breach.
            if(Foot.bBlockingHit && X.Trail.Num()<512 && (X.Trail.IsEmpty() || FVector::DistSquared(X.Trail.Last(),Goal)>FMath::Square(45.)
                || (Entering && !OnSoil(X.Trail.Last()))))
                X.Trail.Add(Goal);
            while(!X.Trail.IsEmpty() && FVector::Dist(Pos,X.Trail[0])<32) X.Trail.RemoveAt(0);
            const FVector Axis=(Intake.Points.Last()-Intake.Points[0]).GetSafeNormal();
            if(!X.Trail.IsEmpty() && (Entering || X.Trail.Num()>2+Rank*2 || FVector::Distance(Pos,Goal)>126+Rank*105))
            {
                const FVector Step=FMath::VInterpConstantTo(Pos,X.Trail[0],Dt,750);
                FJTSPlanetSurfaceHit Hit;
                if((FVector::Dist(Pos,Intake.Points.Last())>500 || FVector::DotProduct(Step-Intake.Points.Last(),Axis)<0) && AJTSInteriorZone::ProjectFloor(Planet,Step,Hit)
                    && FVector::Distance(Hit.ImpactPoint,Step)<125
                    && !GetWorld()->LineTraceTestByChannel(Pos+Up*FMath::Max(0.,FVector::DotProduct(Step-Pos,Up)),
                        Step+Up*FMath::Max(0.,FVector::DotProduct(Pos-Step,Up)),ECC_WorldStatic,FCollisionQueryParams(NAME_None,false,P)))
                    Next=Hit.ImpactPoint+Up*36;
            }
            if(OnSoil(Next) && State().Worms<State().SwarmCapacity())
            {
                X={}; X.Mode=W::Planting; X.Surface=Next; X.Delay=1.5f;
            }
            else if(X.Mode==W::Follow && FVector::Dist(Next,Intake.Points[0])<420)
            {
                const int Free=Vacant(W::Queue);
                if(Free>=0)
                {
                    X.Trail.Reset(); X.Handler.Reset();
                    X.Mode=W::Approaching; X.Seat=Free;
                }
            }
        }
        else if(X.Mode==W::Approaching || X.Mode==W::Queue)
        {
            Next=FMath::VInterpConstantTo(Pos,Waiting[X.Seat],Dt,310);
            X.Mode=Next.Equals(Waiting[X.Seat],1.)?W::Queue:W::Approaching;
        }
        else if(X.Mode==W::Delivered)Next=Receiving[X.Seat];
        if(FVector::VectorPlaneProject(Next-Pos,Up).SizeSquared()>.01) Heading=Next-Pos;
        P->SetActorLocationAndRotation(Next,FRotationMatrix::MakeFromZX(Up,Heading).ToQuat(),false);
    }
}
