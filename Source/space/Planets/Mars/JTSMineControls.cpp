#include "space/Planets/Mars/JTSMineSettlement.h"
#include "Engine/World.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"

bool AJTSMineSettlement::Pay(FIntVector Price,bool Commit)
{
    auto W=State().Wallet;
    auto P=State().Product;
    for(int I:{2,1,0})
    {
        const int Used=FMath::Min(W[I],Price[I]);
        W[I]-=Used;
        (I?P.Y:P.X)-=Price[I]-Used;
    }
    if(P.X<0 || P.Y<0) return false;
    if(Commit){State().Wallet=W;State().Product=P;}
    return true;
}
void AJTSMineSettlement::UpdateStations()
{
    using A=EJTSMineAction;
    auto& S=State();
    if (Defeated(King)) Expedition->RevealWormKey();
    for(AJTSMineStation* P:Stations)
    {
        if(!P) continue;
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
        case A::Indicator: On=Flag(ReaderFlags[I]);break;
        case A::Lever: Show=Can=Defeated(King) && !Flag(LeverFlag);break;
        case A::Scent: Show=Can=Defeated(King) && !Flag(PrintFlag) && !Carrier.IsValid();break;
        case A::Socket:
            On=Flag(RailFlag); Can=Flag(LeverFlag) && !On;
            if(!Can) Text=On?TEXT("已运行"):TEXT("需要蠕王巢穴的拉杆");
            break;
        case A::Exchange:
            Show=Can=false;
            break;
        case A::Worm:
        {
            auto M=Cargo[I].Mode;
            Show=Flag(Breach) && M!=FJTSMineCargo::Rest;
            On=M!=FJTSMineCargo::Angry;
            Can=M==FJTSMineCargo::Calm || M==FJTSMineCargo::Delivered;
            Text=!On?TEXT("面向蠕虫出示通讯器"):Can?TEXT("跟随"):M==FJTSMineCargo::Shelter?TEXT("清除平台守军"):TEXT("运输中");
            break;
        }
        case A::Harvest:
            Can=S.Worms>0 && S.Growing>=8;
            Text=FString::Printf(TEXT("田内 %d · 已收获 %d"),S.Worms,S.Harvest);
            break;
        case A::Plow:
            Can=S.Plow<3 && Pay({2,0,0},false);
            Text=FString::Printf(TEXT("T%d · %s"),S.Plow,S.Plow==3?TEXT("自动耕作"):TEXT("升级需 2 零件"));break;
        case A::Manufacture:
            Can=S.Fleet.Num()<12 && Pay(Models[I].Price,false);
            Text=FString::Printf(TEXT("%d/12 · 件%d 轴%d 板%d · 钢%d 机件%d"),S.Fleet.Num(),S.Wallet.X,S.Wallet.Y,S.Wallet.Z,S.Product.X,S.Product.Y);break;
        case A::Research:
        {
            const int L=S.Tech[I/3][I%3]; Can=L<2 && Pay({2+L,0,0},false);
            Text=FString::Printf(TEXT("Lv%d/2 · %d 件"),L,L<2?2+L:0);break;
        }
        case A::Select: Can=!S.Fleet.IsEmpty(); Text=Selected<0?TEXT("全队"):FString::Printf(TEXT("机体 %d"),Selected+1);break;
        case A::Assign:
            for(int J=0;J<S.Fleet.Num();++J)
                if((Selected<0||Selected==J) && S.Fleet[J].Wait<=0 && S.Fleet[J].Target!=I) Can=true;
            Text=Selected<0?TEXT("全队"):FString::Printf(TEXT("机体 %d"),Selected+1);
            if(I>=0) Text+=S.Plants[I].Held()?TEXT(" · 已占领"):TEXT(" · 未控制");
            break;
        case A::Split:
            Can=!S.Plants.ContainsByPredicate([](const auto& F){return !F.Held();});
            Text=Can?FString::Printf(TEXT("直存%d 加工%d"),4-S.Split,S.Split):TEXT("需控制四厂");break;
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
    if(!HasAuthority() || !Expedition.IsValid() || !Flag(Breach) || P.Mine!=this || !Stations.Contains(&P)) return;
    UpdateStations();
    if(!P.CanExecuteInteraction_Implementation(&C)) return;
    using A=EJTSMineAction;
    auto& S=State();
    int I=P.Slot;
    switch(P.Action)
    {
    case A::Key: Expedition->SetFacilityFlag(KeyFlag);break;
    case A::Reader:
        Expedition->SetFacilityFlag(ReaderFlags[I]);
        if(Flag(ReaderFlags[1-I])) Expedition->SetFacilityFlag(AccessFlag);
        break;
    case A::Lever:Expedition->SetFacilityFlag(LeverFlag);break;
    case A::Socket:Expedition->SetFacilityFlag(RailFlag);break;
    case A::Scent:
        if (C.GetInventoryComponent()->TryAddItemById(EJTSItemId::WormKingPheromone, 1)) Carrier=&C;
        break;
    case A::Exchange:
        return;
    case A::Worm:
        Cargo[I].Handler=&C;
        Cargo[I].Mode=Cargo[I].Mode==FJTSMineCargo::Delivered?FJTSMineCargo::Guide:FJTSMineCargo::Follow;
        Cargo[I].Seat=-1; Cargo[I].Distance=0;break;
    case A::Harvest:S.Harvest+=S.Plow; S.Wallet.X+=S.Plow;S.Growing=0;break;
    case A::Plow:if(Pay({2,0,0},true))S.Plow++;break;
    case A::Manufacture:
        if(Pay(Models[I].Price,true))
        {
            auto& B=S.Fleet.AddDefaulted_GetRef();
            B.Model=I; B.Tech=S.Tech[I];
            B.HP=FMath::Lerp(Models[I].Hull.X,Models[I].Hull.Y,B.Tech.Y*.5);
        }
        break;
    case A::Research:
    {
        auto& L=S.Tech[I/3][I%3];
        if(Pay({2+L,0,0},true))L++;
        break;
    }
    case A::Select:
        do { if(++Selected>=S.Fleet.Num()) Selected=-1; }
        while(Selected>=0 && S.Fleet[Selected].Wait>0);
        break;
    case A::Assign:
        for(int J=0;J<S.Fleet.Num();++J)
        {
            auto& B=S.Fleet[J];
            if((Selected<0 || Selected==J) && B.Wait<=0 && B.Target!=I)
            {
                B.Target=I;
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

void AJTSMineSettlement::MoveCargo(float Dt)
{
    using W=FJTSMineCargo;
    if(Flag(RailFlag)) RotationTime=FMath::Fmod(RotationTime+Dt,37.f);
    const auto Vacant=[this](W::EMode M)
    {
        for(int J=0;J<4;J++)if(!Cargo.ContainsByPredicate([=](const W& X){return X.Mode==M && X.Seat==J;}))return J;
        return -1;
    };
    for(int I=0;I<4;++I)
    {
        const float D=FMath::Fmod(RotationTime/37.f+I*.25f,1.f)*Track.Length();
        const FVector Pos=Track.At(D);
        auto* Car=Carts[I].Get();
        const FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Pos);
        Car->SetActorLocationAndRotation(Pos,FRotationMatrix::MakeFromZX(Up,Track.At(D+10)-Track.At(D-10)).ToQuat(),false);
        if(!Flag(RailFlag))continue;
        W* Rider=Cargo.FindByPredicate([I](const W& X){return X.Mode==W::Riding && X.Seat==I;});
        const int Free=Vacant(W::Delivered);
        if(Rider && Free>=0 && FMath::Abs(D-Track.Length()*.5f)<135){Rider->Mode=W::Delivered;Rider->Seat=Free;}
        if(!Rider && D<140)
            if(auto* Next=Cargo.FindByPredicate([](const W& X){return X.Mode==W::Queue;}))
            {Next->Mode=W::Riding;Next->Seat=I;}
    }
    for(AJTSMineStation* P:Stations)
    {
        if(!P || P->Action!=EJTSMineAction::Worm)continue;
        auto& X=Cargo[P->Slot];
        const FVector Pos=P->GetActorLocation();
        FVector Next=Pos;
        FVector Up=AJTSInteriorZone::GetGameplayUp(*Planet,Pos);
        FVector Heading=P->GetActorForwardVector();
        auto* Handler=X.Handler.Get();
        if(X.Mode==W::Rest && (X.Delay-=Dt)<=0){Next=Homes[P->Slot]; X={};}
        else if(X.Mode==W::Angry)
        {
            if(Flag(PrintFlag) && Players.ContainsByPredicate([Pos](const AJTSCharacter* C)
                {return FVector::DistSquared(C->GetActorLocation(),Pos)<FMath::Square(420.) && C->HasCommunicatorInHand()
                    && FVector::DotProduct(C->GetControlRotation().Vector(),(Pos-C->GetPawnViewLocation()).GetSafeNormal())>.8;}))
                X.Mode=W::Calm;
            else if(auto* Near=Nearest(Pos,420))
            {
                if(FVector::Dist(Pos,Near->GetActorLocation())<135 && (X.Delay-=Dt)<=0)
                { Near->GetHealthComponent()->ApplyDamage(4,nullptr,P);X.Delay=1; }
            }
        }
        else if(X.Mode==W::Follow)
        {
            if(!Handler || !Players.Contains(Handler)){X.Mode=W::Calm;continue;}
            const FVector Goal=Handler->GetActorLocation()-Up*56;
            // Constrain the follower to the intake side of the insect curtain.
            const FVector Axis=(Intake.Points.Last()-Intake.Points[0]).GetSafeNormal();
            const FVector Step=FMath::VInterpConstantTo(Pos,Goal,Dt,520);
            if(FVector::DotProduct(Step-Intake.Points.Last(),Axis)<0 && FVector::Distance(Pos,Goal)>90)
            {
                FJTSPlanetSurfaceHit Hit;
                if(AJTSInteriorZone::ProjectFloor(Planet,Step,Hit) && !GetWorld()->LineTraceTestByChannel(Pos,Step,ECC_WorldStatic,FCollisionQueryParams(NAME_None,false,P)))
                    Next=Hit.ImpactPoint+Up*36;
            }
            int Free=Vacant(W::Queue);
            if(Free>=0 && FVector::Dist(Next,Intake.Points[0])<420){X.Mode=W::Queue;X.Seat=Free;}
        }
        else if(X.Mode==W::Queue)Next=Waiting[X.Seat];
        else if(X.Mode==W::Delivered)Next=Receiving[X.Seat];
        else if(X.Mode==W::Riding)Next=Carts[X.Seat]->GetActorLocation()+Up*55;
        else if(X.Mode==W::Guide)
        {
            if(!Handler || !Players.Contains(Handler)){X.Handler=Nearest(Pos,450);continue;}
            // Follow the player's progress along the bend even if they sprint out of sight.
            float Lead=0;
            double Best=FMath::Square(1250.);
            for(int J=0;J<Guide.Points.Num();++J)
            {
                const double D=FVector::DistSquared(Handler->GetActorLocation(),Guide.Points[J]);
                if(D<Best){Best=D;Lead=Guide.Lengths[J];}
            }
            if(Lead>=Guide.Length()-450) Lead=Guide.Length()+150;
            if(Lead>X.Distance+95) X.Distance=FMath::Min(Lead-95,X.Distance+Dt*520);
            Next=Guide.At(X.Distance);
            if(X.Distance>=Guide.Length()){X.Mode=W::Shelter;X.Delay=.8f;X.Distance=0;}
        }
        else if(X.Mode==W::Shelter)
        {
            Heading=Stairs.Points[3]-Stairs.Points[2];
            Up=(Up+Heading.GetSafeNormal()*(.16+.1*FMath::Sin(X.Delay*6))).GetSafeNormal();
            if((X.Delay-=Dt)<=0 && Cleared(3,0))X.Mode=W::Climb;
        }
        else if(X.Mode==W::Climb)
        {
            X.Distance+=Dt*365;
            Next=Stairs.At(X.Distance);
            if(X.Distance>=Stairs.Length())
            {
                State().Worms++;
                Expedition->RequestSave();
                X.Mode=W::Rest;X.Delay=15;
            }
        }
        if(!Next.Equals(Pos,.1))Heading=Next-Pos;
        P->SetActorLocationAndRotation(Next,FRotationMatrix::MakeFromZX(Up,Heading).ToQuat(),false);
    }
}
