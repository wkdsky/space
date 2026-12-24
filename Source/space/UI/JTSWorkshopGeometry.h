#pragma once
#include "space/Core/JTSWorkshop.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Misc/ConfigCacheIni.h"

namespace WorkshopStage
{
    // One grid cell is a metre. The camera sees +X to the right and +Y down.
    enum EPart { Chassis, Optics, Joints, Arsenal, Forge, Rover, Spider, Heavy,
        Body, Head, Legs, Receiver, Armor, Sensor, Treads, Gatling, Laser, Coil,
        Deck, RackFrame, Belt, Bend, Bridge, Rotor, Arm, Lamp, Socket, Pin, Scan, Count };
    constexpr const TCHAR* Keys[] = {
        TEXT("Chassis"),TEXT("Optics"),TEXT("Joints"),TEXT("Arsenal"),TEXT("Forge"),TEXT("Rover"),TEXT("Spider"),TEXT("Heavy"),
        TEXT("Body"),TEXT("Head"),TEXT("Legs"),TEXT("Receiver"),TEXT("Armor"),TEXT("Sensor"),TEXT("Treads"),TEXT("Gatling"),TEXT("Laser"),TEXT("Coil"),
        TEXT("Deck"),TEXT("Rack"),TEXT("Belt"),TEXT("Bend"),TEXT("Bridge"),TEXT("Rotor"),TEXT("Arm"),TEXT("Lamp"),TEXT("Socket"),TEXT("Pin"),TEXT("Stripe")};
    static_assert(UE_ARRAY_COUNT(Keys)==Count);
    using V=FVector2D;
    inline V Cell(FIntPoint P){return V(P)+V(.5,.5);}
    inline FVector World(V P,double Z){return FVector(P.X-FJTSWorkshop::Width*.5,P.Y-FJTSWorkshop::Height*.5,Z)*100.;}
    inline FTransform Pose(V P,double Z,double Angle=0,double Size=1)
    {
        return FTransform(FRotator(0,Angle,0),World(P,Z),FVector(Size));
    }
    inline double Yaw(V D){return FMath::RadiansToDegrees(FMath::Atan2(D.Y,D.X));}

    struct FBatch
    {
        UInstancedStaticMeshComponent* Mesh=nullptr;
        TArray<FTransform> Poses,Last;
        void Commit()
        {
            if(Mesh->GetInstanceCount()!=Poses.Num())
            {
                Mesh->ClearInstances();
                if(Poses.Num())Mesh->AddInstances(Poses,false,false,false);
            }
            else if(Poses.Num())
            {
                bool Same=Last.Num()==Poses.Num();
                for(int I=0;Same && I<Poses.Num();++I)Same=Last[I].Equals(Poses[I]);
                if(!Same)Mesh->BatchUpdateInstancesTransforms(0,Poses,false,true,true);
            }
            Swap(Last,Poses);
            Poses.Reset();
        }
    };

    inline bool LoadCatalogue(TFunctionRef<void(int,UStaticMesh*)> Visit)
    {
        const TCHAR* Section=TEXT("JTSWorkshopMonitor");
        const FConfigFile* Settings=GConfig->FindConfigFile(GGameIni);
#if WITH_EDITOR
        FConfigFile Local;
        // A PIE session may be running across a live reload of the art catalogue.
        if((!Settings || !Settings->FindSection(Section)) && FConfigCacheIni::LoadLocalIniFile(Local,TEXT("Game"),true,nullptr,true))
            Settings=&Local;
#endif
        if(!Settings)return false;
        for(int I=0;I<Count;++I)
        {
            FString Path;
            Settings->GetString(Section,Keys[I],Path);
            auto* Mesh=Path.IsEmpty()?nullptr:LoadObject<UStaticMesh>(nullptr,*Path);
            if(!Mesh)
            {
                UE_LOG(LogTemp,Error,TEXT("Workshop monitor missing %s"),Keys[I]);
                return false;
            }
            Visit(I,Mesh);
        }
        return true;
    }

    // Earlier belts stay at deck level. Later belts bridge their occupied cells.
    inline void Track(const FJTSWorkshop& Shop,const FShopBelt& E,TSet<FIntPoint>& Used,
        TFunctionRef<void(int,const FTransform&)> Add,TFunctionRef<void(int,FVector)> CargoPoint)
    {
        auto* From=Shop.Find(E.From);
        auto* To=Shop.Find(E.To);
        if(!From || !To)return;
        for(int I=0;I<E.Cells.Num();++I)
        {
            FIntPoint P=E.Cells[I];
            V In(P-(I?E.Cells[I-1]:From->Port(true,E.Out)));
            V Out((E.Cells.IsValidIndex(I+1)?E.Cells[I+1]:To->Port(false,E.In))-P);
            bool High=Used.Contains(P);
            // The adjacent segments climb to meet the raised crossing.
            bool Up=E.Cells.IsValidIndex(I+1) && Used.Contains(E.Cells[I+1]);
            bool Down=I && Used.Contains(E.Cells[I-1]);
            double Z=High?.58:(Up || Down)?.29:0;
            if(In.Equals(Out))
            {
                auto X=Pose(Cell(P),Z,Yaw(In));
                if(!High && Up!=Down)
                {
                    X.SetRotation(FRotator(Up?30:-30,Yaw(In),0).Quaternion());
                    X.SetScale3D(FVector(1.16,1,1));
                }
                Add((High||Up||Down)?Bridge:Belt,X);
            }
            else
            {
                const bool Right=In.X*Out.Y-In.Y*Out.X>0;
                Add(Bend,Pose(Cell(P),Z,Right?Yaw(In):Yaw(-Out)));
            }
            CargoPoint(I,World(Cell(P),Z+.235));
        }
        for(auto P:E.Cells)Used.Add(P);
    }

    inline void Machine(const FShopMachine& M,const FTransform& Base,double Time,
        TFunctionRef<void(int,const FTransform&)> Add)
    {
        const double Z=Base.GetLocation().Z*.01;
        Add(M.Kind,Base);
        auto Local=[&](int Kind,double X,double Y,double H,double Angle=0,double Scale=1)
        {
            Add(Kind,FTransform(FRotator(0,Angle,0),FVector(X,Y,H)*100,FVector(Scale))*Base);
        };
        bool Working=M.On && M.Work>0 && !M.Ready;
        if(M.Kind>=Rover)Local(Arm,0,Working?.75*FMath::Sin(Time*2.6):-.91,1.34);
        if(M.Kind==Chassis || M.Kind==Forge)
            Local(Rotor,0,0,1.57,Working?Time*95:0,M.Kind==Forge?.67:1);
        if(Working && M.Kind>=Optics && M.Kind<=Arsenal)
        {
            auto Sweep=FTransform(FVector(86*FMath::Sin(Time*3.2),0,154));
            Sweep.SetScale3D(FVector(.044,1.24,.4));
            Add(Scan,Sweep*Base);
        }
        if(M.On)Local(Lamp,0,JTSShop::Devices[M.Kind].H*.5-.17,1.58,0,M.Ready?1.65:1);
        for(int I=0;I<M.Inputs();++I)Add(Socket,Pose(Cell(M.Port(false,I)),Z+1.54,0,1.38));
        if(M.Kind<Rover)for(int I=0;I<2;++I)Add(Pin,Pose(Cell(M.Port(true,I)),Z+1.54,0,1.36));
    }
}
