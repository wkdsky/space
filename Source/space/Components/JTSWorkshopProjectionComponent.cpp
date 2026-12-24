#include "space/Components/JTSWorkshopProjectionComponent.h"
#include "space/Planets/Mars/JTSMineSettlement.h"
#include "space/UI/JTSWorkshopGeometry.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"

namespace
{
    // Match the discharge pass in Advance. A full first cell alone is not a
    // jam if a gap will move up to it on the next conveyor pulse.
    bool CanDischarge(const FShopMachine& M,const FJTSWorkshop& Shop,bool Full)
    {
        if(M.Kind>=JTSShop::Light)
            return !Full && M.Dest.ContainsByPredicate([](int D){return D!=-2;});
        for(const auto& E:Shop.Belts)
            if(E.From==M.Id && E.Cargo.Contains(0))return true;
        return false;
    }

    enum class ESignal { Off, Running, Supply, Blocked, Ready };
    ESignal Signal(const FShopMachine& M,const FJTSWorkshop& Shop,bool Full)
    {
        if(!M.On)return ESignal::Off;
        if(M.Ready)return CanDischarge(M,Shop,Full)?ESignal::Ready:ESignal::Blocked;
        if(M.Work)return ESignal::Running;
        if(M.Product()<0)return ESignal::Supply;
        const auto& Recipe=JTSShop::Recipes[M.Product()];
        if(Shop.Stock.X<Recipe.Fee.X || Shop.Stock.Y<Recipe.Fee.Y)return ESignal::Supply;
        for(int I=0;I<Recipe.Needs.Num();++I)
            if(!Shop.Belts.ContainsByPredicate([&](const auto& E){
                return E.To==M.Id && E.In==I && E.Item==Recipe.Needs[I] && E.Cargo.Num() && E.Cargo.Last();
            }))return ESignal::Supply;
        return ESignal::Running;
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
        TSet<int32> Blocked;
        for(const auto& M:Shop.Machines)
        {
            const V P=V(M.Origin)+V(M.Size())*.5;
            Machine(M,Pose(P,0,M.Rotation*90),M.Work*.0125,Add);
            const auto State=Signal(M,Shop,Full);
            const auto Tint=Palette[int(State)];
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
                Marks.Bar(World(P,.05)+FVector(0,S*Size.Y*49.,0),{Width,7,10},Tint);
                Marks.Bar(World(P,.05)+FVector(S*Size.X*49.,0,0),{7,Size.Y*100.,10},Tint);
            }
        }
        TSet<FIntPoint> Used;
        for(const auto& E:Shop.Belts)
        {
            if(E.Cargo.Num()!=E.Cells.Num() || E.Item<0 || E.Item>=10)continue;
            int Tail=E.Cargo.Num();
            // Mark only contiguous backed-up cargo at a stalled receiver.
            if(Blocked.Contains(E.To))
                while(Tail && E.Cargo[Tail-1])--Tail;
            Track(Shop,E,Used,Add,[&](int I,FVector P){
                if(!E.Cargo[I])return;
                Add(Body+E.Item,FTransform(P));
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
    if(Live.Machines.IsEmpty() && Shop.Machines.IsEmpty())return;
    // Revision alone misses cargo and restored saves.
    auto Same=[]<class T>(const TArray<T>& A,const TArray<T>& B){
        if(A.Num()!=B.Num())return false;
        for(int I=0;I<A.Num();++I)
            if(!T::StaticStruct()->CompareScriptStruct(&A[I],&B[I],0))return false;
        return true;
    };
    if(bFleetFull==bFull && Shop.Stock==Live.Stock &&
        Same(Shop.Machines,Live.Machines) && Same(Shop.Belts,Live.Belts))return;
    Shop.Machines=Live.Machines;
    Shop.Belts=Live.Belts;
    Shop.Stock=Live.Stock;
    bFleetFull=bFull;
    Render();
}

void UJTSWorkshopProjectionComponent::Render()
{
    if(GetNetMode()==NM_DedicatedServer)return;
    if(!Display)
    {
        if(Shop.Machines.IsEmpty())return;
        Display=MakeShared<FWorkshopDisplay>();
        if(!Display->Init(*CastChecked<AJTSMineStation>(GetOwner())))return;
    }
    if(Display->Indicators)Display->Draw(Shop,bFleetFull);
}
