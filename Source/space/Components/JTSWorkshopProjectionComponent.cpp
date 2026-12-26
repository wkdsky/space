#include "space/Components/JTSWorkshopProjectionComponent.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/UI/JTSWorkshopGeometry.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // A gap anywhere on an outgoing belt can move up to the first cell.
    bool CanDischarge(const FShopMachine& M,const FJTSWorkshop& Shop)
    {
        for(const auto& E:Shop.Belts)
            if(E.From==M.Id && E.Cargo.Contains(0))return true;
        return false;
    }

    enum class ESignal { Off, Running, Supply, Blocked, Ready };
    ESignal Signal(const FShopMachine& M,const FJTSWorkshop& Shop,bool Full)
    {
        if(!M.On)return ESignal::Off;
        if(M.MissingWeapon || (Full && M.Kind>=JTSShop::Light && M.Kind<=JTSShop::Heavy))return ESignal::Blocked;
        if(M.Ready)return CanDischarge(M,Shop)?ESignal::Ready:ESignal::Blocked;
        if(M.Work || M.Kind==JTSShop::Beacon || M.Rider())return ESignal::Running;
        return ESignal::Supply;
    }

    // All markings are one non-colliding vertex-coloured mesh.
    struct FSignals
    {
        TArray<FVector> Points;
        TArray<FColor> Colors;
        TArray<int32> Indices;
        void Bar(FVector P,FVector Size,FColor Color)
        {
            const int Base=Points.Num();
            for(int I=0;I<8;++I)
            {
                Points.Add(P+Size*FVector(I&1?.5:-.5,I&2?.5:-.5,I&4?.5:-.5));
                Colors.Add(Color);
            }
            for(int I:{0,1,3,0,3,2,4,6,7,4,7,5,0,4,5,0,5,1,2,3,7,2,7,6,
                       0,2,6,0,6,4,1,5,7,1,7,3})Indices.Add(Base+I);
        }
    };
}

struct FWorkshopDisplay
{
    WorkshopStage::FBatch Parts[WorkshopStage::Count];
    UProceduralMeshComponent* Indicators=nullptr;

    bool Init(AJTSMineStation& Panel)
    {
        auto Attach=[&](UPrimitiveComponent* Mesh)
        {
            Mesh->SetupAttachment(Panel.GetRootComponent());
            Mesh->SetAbsolute(false,false,true);
            Mesh->SetRelativeScale3D(FVector(.057));
            Mesh->SetMobility(EComponentMobility::Movable);
            Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Mesh->SetCanEverAffectNavigation(false);
            Mesh->SetCastShadow(false);
            Mesh->SetCullDistance(4500);
            Mesh->RegisterComponent();
        };
        if(!WorkshopStage::LoadCatalogue([&](int I,UStaticMesh* Asset){
            auto* Mesh=NewObject<UInstancedStaticMeshComponent>(&Panel);
            Mesh->SetStaticMesh(Asset);
            Attach(Mesh);
            Parts[I].Mesh=Mesh;
        }))return false;
        Indicators=NewObject<UProceduralMeshComponent>(&Panel);
        Indicators->SetMaterial(0,Panel.ActiveMaterial);
        Attach(Indicators);
        return true;
    }

    void Draw(const FJTSWorkshop& Shop,bool Full)
    {
        using namespace WorkshopStage;
        FSignals Marks;
        const FColor Red(255,22,9);
        const FColor Palette[]={FColor(70,86,104),FColor(16,255,174),FColor(255,155,12),Red,FColor(45,164,255)};
        auto Add=[this](int Kind,const FTransform& Transform){Parts[Kind].Poses.Add(Transform);};
        for(int I=0;I<Shop.LedLevel*10;++I)for(double Y:{-.42,34.42})
        {
            const bool Lit=I<Shop.Demand/FMath::Max(1.f,Shop.Capacity)*Shop.LedLevel*10;
            Marks.Bar(World({1.+I*1.85,Y},.14),{148,25,18},Shop.Rate<1?Red:Lit?Palette[1]:Palette[4]);
        }
        TSet<int32> Blocked;
        for(const auto& M:Shop.Machines)
        {
            const V P=V(M.Origin)+V(M.Size())*.5;
            Machine(M,Pose(P,0,M.Rotation*90),M.Work,Add);
            const auto State=Signal(M,Shop,Full);
            const auto Tint=M.Flash>0?Palette[1]:M.Flash<0?Red:Palette[int(State)];
            const FColor Border[]={Tint,Palette[4],Palette[2],Red};
            if(M.Overclock && M.On)
                for(int I=0;I<5;++I)
                    Marks.Bar(World(P,2.8)+FVector(I*20.-40.,0,(I%2)*24.+Shop.Phase*3.),{23,20,28},FColor(88,230,255));
            if(M.Kind==JTSShop::Beacon && M.On)
                for(int I=0;I<64;++I)
                {
                    double A=I*UE_PI/32.;
                    V Point=P+V(FMath::Cos(A),FMath::Sin(A))*Shop.Radius;
                    if(Point.X>=0 && Point.Y>=0 && Point.X<56 && Point.Y<34)
                        Marks.Bar(World(Point,.12),{17,17,8},Palette[1]);
                }
            const FVector Center=World(P,2.36);
            Marks.Bar(Center,{80,80,32},Tint);
            if(State==ESignal::Blocked || State==ESignal::Supply)
            {
                Marks.Bar(Center+FVector(0,0,84),{29,29,85},Tint);
                Blocked.Add(M.Id);
            }
            if(!M.On)Blocked.Add(M.Id);
            const auto Size=M.Size();
            const double Width=Size.X*100.-10;
            for(int S:{-1,1})
            {
                Marks.Bar(World(P,.05)+FVector(0,S*Size.Y*49.,0),{Width,7,10},Border[M.Level]);
                Marks.Bar(World(P,.05)+FVector(S*Size.X*49.,0,0),{7,Size.Y*100.,10},Border[M.Level]);
            }
        }
        TSet<FIntPoint> Used;
        for(const auto& E:Shop.Belts)
        {
            if(E.Cargo.Num()!=E.Cells.Num() || E.Item<0 || E.Item>JTSShop::Heavy)continue;
            int Tail=E.Cargo.Num();
            // Mark only contiguous backed-up cargo at a stalled receiver.
            if(Blocked.Contains(E.To))
                while(Tail && E.Cargo[Tail-1])--Tail;
            Track(Shop,E,Used,Add,[&](int I,FVector P){
                if(!E.Cargo[I])return;
                Add(Payload(E.Item),FTransform(P));
                if(I>=Tail)Marks.Bar(P+FVector(0,0,82),{72,72,12},Red);
            });
        }
        for(auto& Part:Parts)Part.Commit();
        if(Marks.Points.IsEmpty())Indicators->ClearAllMeshSections();
        else Indicators->CreateMeshSection(0,Marks.Points,Marks.Indices,{}, {},Marks.Colors,{},false);
    }
};

void UJTSWorkshopProjectionComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UJTSWorkshopProjectionComponent,Shop);
    DOREPLIFETIME(UJTSWorkshopProjectionComponent,bFleetFull);
}

void UJTSWorkshopProjectionComponent::Publish(const FJTSWorkshop& Live,bool bFull)
{
    if(!GetOwner()->HasAuthority())return;
    if(Live.Machines.IsEmpty() && Shop.Machines.IsEmpty() && !Live.LedLevel && !Shop.LedLevel)return;
    // Revision alone misses cargo and restored saves.
    auto Same=[]<class T>(const TArray<T>& A,const TArray<T>& B){
        if(A.Num()!=B.Num())return false;
        for(int I=0;I<A.Num();++I)
            if(!T::StaticStruct()->CompareScriptStruct(&A[I],&B[I],0))return false;
        return true;
    };
    if(bFleetFull==bFull && Shop.LedLevel==Live.LedLevel && Shop.Radius==Live.Radius &&
        Shop.Demand==Live.Demand && Shop.Capacity==Live.Capacity &&
        Same(Shop.Machines,Live.Machines) && Same(Shop.Belts,Live.Belts))return;
    Shop.Machines=Live.Machines;
    Shop.Belts=Live.Belts;
    Shop.Radius=Live.Radius;
    Shop.LedLevel=Live.LedLevel;
    Shop.Phase=Live.Phase;
    Shop.Rate=Live.Rate;
    Shop.Demand=Live.Demand;
    Shop.Capacity=Live.Capacity;
    bFleetFull=bFull;
    Render();
}

void UJTSWorkshopProjectionComponent::Render()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(!Display)
    {
        if(Shop.Machines.IsEmpty() && !Shop.LedLevel)return;
        Display=MakeShared<FWorkshopDisplay>();
        if(!Display->Init(*CastChecked<AJTSMineStation>(GetOwner())))return;
    }
    if(Display->Indicators)Display->Draw(Shop,bFleetFull);
}
