#include "space/UI/JTSWorkshopScene.h"
#include "space/Core/JTSWorkshop.h"
#include "PreviewScene.h"
#include "RenderingThread.h"
#include "Algo/Reverse.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "Misc/ConfigCacheIni.h"
#include "Styling/SlateBrush.h"

#include "space/UI/JTSWorkshopGeometry.h"

namespace WorkshopStage
{
    struct FDelivery
    {
        FVector From,To;
        double When;
    };
    struct FTrack
    {
        TArray<FVector> Positions;
        TArray<FDelivery> Loads;
        // Match from the discharge end. An item advances by at most one cell per
        // server pulse. An occupied cell that stays blocked must not slide.
        void Sync(const FShopBelt& Line,double Time)
        {
            int32 Prev=Loads.Num()-1;
            TArray<FDelivery> Next;
            for(int I=Line.Cargo.Num()-1;I>=0;--I)
            {
                if(!Line.Cargo[I])continue;
                const FVector End=Positions[I];
                while(Prev>=0 && !Loads[Prev].To.Equals(End) && !(I && Loads[Prev].To.Equals(Positions[I-1])))--Prev;
                if(Prev>=0 && Loads[Prev].To.Equals(End))Next.Add(Loads[Prev--]);
                else
                {
                    const FVector Start=Prev>=0?Loads[Prev--].To:End;
                    Next.Add({Start,End,Time});
                }
            }
            Algo::Reverse(Next);
            Loads=MoveTemp(Next);
        }
    };
}

struct FJTSWorkshopScene::FStage
{
    using V=FVector2D;
    FPreviewScene Scene;
    USceneCaptureComponent2D* Camera=nullptr;
    FSlateBrush DeckImage,RackImage;
    TStrongObjectPtr<UTextureRenderTarget2D> RackTarget;
    WorkshopStage::FBatch Parts[WorkshopStage::Count];
    UStaticMeshComponent* Ghost=nullptr;
    TArray<WorkshopStage::FTrack> Tracks;
    TMap<int,FIntPoint> Origins;
    TMap<int,double> Arrivals;
    int Revision=-1,Phase=-1;
    V LastPan=V::ZeroVector;
    float LastZoom=0;
    double LastTime=-1;
    bool bReady=false;
    FStage();
    void BuildTracks(const FJTSWorkshop& Shop);
    void Machines(const FJTSWorkshop& Shop,double Time);
    void Refresh(const FJTSWorkshop& Shop,const FShopMachine* Preview,V Pan,float Zoom,double Time);
    UTextureRenderTarget2D* Target(int W,int H,FSlateBrush& Brush)
    {
        auto* RT=NewObject<UTextureRenderTarget2D>(Camera);
        RT->ClearColor=FLinearColor(.015f,.025f,.037f);
        RT->RenderTargetFormat=RTF_RGBA8_SRGB;
        RT->InitAutoFormat(W,H);
        RT->UpdateResourceImmediate(true);
        Brush.SetResourceObject(RT);
        Brush.DrawAs=ESlateBrushDrawType::Image;
        return RT;
    }
    void Add(int Kind,const FTransform& T){Parts[Kind].Poses.Add(T);}
};

FJTSWorkshopScene::FStage::FStage()
    :Scene(FPreviewScene::ConstructionValues().SetEditor(false).SetTransactional(false)
        .SetCreateDefaultLighting(false).SetForceMipsResident(false))
{
    using namespace WorkshopStage;
    if(!LoadCatalogue([this](int I,UStaticMesh* Mesh)
    {
        auto* Batch=NewObject<UInstancedStaticMeshComponent>();
        Batch->SetStaticMesh(Mesh);
        if(I>=Lamp)Batch->SetCastShadow(false);
        Batch->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Batch->SetCanEverAffectNavigation(false);
        Scene.AddComponent(Batch,FTransform::Identity);
        Parts[I].Mesh=Batch;
    }))return;
    Ghost=NewObject<UStaticMeshComponent>();
    Ghost->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Ghost->SetCastShadow(false);
    Ghost->SetVisibility(false);
    Scene.AddComponent(Ghost,FTransform::Identity);
    auto Light=[this](FRotator Angle,float Strength,FLinearColor Tint,bool Shadows)
    {
        auto* Sun=NewObject<UDirectionalLightComponent>();
        Sun->SetMobility(EComponentMobility::Movable);
        Sun->SetIntensity(Strength);
        Sun->SetLightColor(Tint);
        Sun->SetCastShadows(Shadows);
        Sun->DynamicShadowDistanceMovableLight=16000;
        Sun->LightSourceAngle=3;
        Scene.AddComponent(Sun,FTransform(Angle));
    };
    Light({-52,54,0},2.25f,{1,.94f,.86f},true);
    Light({-32,-134,0},.97f,{.74f,.84f,1},false);
    // Pools of light from the overhead service rails break up the steel floor.
    auto ServiceLight=[this](V P,FLinearColor Color,float Intensity=1.65f)
    {
        auto* L=NewObject<UPointLightComponent>();
        L->SetMobility(EComponentMobility::Movable);
        L->SetCastShadows(false);
        L->SetUseInverseSquaredFalloff(false);
        L->SetLightFalloffExponent(2);
        L->SetAttenuationRadius(1840);
        L->SetLightColor(Color);
        L->SetSourceRadius(110);
        L->SetIntensity(Intensity);
        Scene.AddComponent(L,FTransform(WorkshopStage::World(P,8)));
    };
    ServiceLight({14,9},{1,.85f,.63f});
    ServiceLight({38,13},{.76f,.9f,1});
    ServiceLight({26,30},{.56f,.88f,1});
    Camera=NewObject<USceneCaptureComponent2D>();
    Camera->ProjectionType=ECameraProjectionMode::Orthographic;
    Camera->CaptureSource=SCS_FinalColorLDR;
    Camera->bCaptureEveryFrame=false;
    Camera->bCaptureOnMovement=false;
    Camera->bAutoCalculateOrthoPlanes=false;
    Camera->bUpdateOrthoPlanes=false;

    Camera->ShowFlags.SetTemporalAA(false);
    Camera->ShowFlags.SetMotionBlur(false);
    Camera->ShowFlags.SetFog(false);
    Camera->ShowFlags.SetAtmosphere(false);
    Camera->ShowFlags.SetBloom(false);
    auto& PP=Camera->PostProcessSettings;
    PP.bOverride_AutoExposureMethod=true; PP.AutoExposureMethod=AEM_Manual;
    PP.bOverride_AutoExposureApplyPhysicalCameraExposure=true; PP.AutoExposureApplyPhysicalCameraExposure=false;
    PP.bOverride_AutoExposureBias=true; PP.AutoExposureBias=0;
    PP.bOverride_DynamicGlobalIlluminationMethod=true; PP.DynamicGlobalIlluminationMethod=EDynamicGlobalIlluminationMethod::None;
    PP.bOverride_ReflectionMethod=true; PP.ReflectionMethod=EReflectionMethod::None;
    PP.bOverride_VignetteIntensity=true; PP.VignetteIntensity=.19f;
    // A square, independently lit atlas. Only unlocked tiles are submitted to Slate.
    const V Shelf(-18,17);
    ServiceLight(Shelf,{1,.98f,.92f},5.f);
    Camera->ShowFlags.SetDynamicShadows(false);
    PP.AutoExposureBias=1.15f;
    PP.VignetteIntensity=0;
    for(int I=0;I<JTSShop::DeviceCount;++I)
    {
        FShopMachine M;
        M.Kind=I;
        V P=Shelf+V(-6.+4*(I%4),-6.+4*(I/4));
        Machine(M,Pose(P,0,0,M.Size().X>3?.59:1.12),0,
            [this](int Kind,const FTransform& T){Add(Kind,T);},true);
    }
    Add(Deck,Pose({28,17},0));
    for(auto& Part:Parts)Part.Commit();
    Camera->OrthoWidth=1600;
    RackTarget.Reset(Target(640,640,RackImage));
    Camera->TextureTarget=RackTarget.Get();
    Scene.AddComponent(Camera,FTransform(FRotator(-90,-90,0),World(Shelf,15)));
    Camera->CaptureScene();
    Camera->ShowFlags.SetDynamicShadows(true);
    PP.AutoExposureBias=0;
    PP.VignetteIntensity=.19f;
    for(int I=0;I<Count;++I)if(I!=Deck)Parts[I].Commit();
    Camera->TextureTarget=Target(2088,1296,DeckImage);
    bReady=true;
}

void FJTSWorkshopScene::FStage::BuildTracks(const FJTSWorkshop& Shop)
{
    using namespace WorkshopStage;
    Tracks.Reset();
    TSet<FIntPoint> Used;
    for(const auto& E:Shop.Belts)
    {
        auto& T=Tracks.AddDefaulted_GetRef();
        Track(Shop,E,Used,[this](int Kind,const FTransform& X){Add(Kind,X);},
            [&T](int,FVector P){T.Positions.Add(P);});
    }
    for(int I=Belt;I<=Bridge;++I)Parts[I].Commit();
}

void FJTSWorkshopScene::FStage::Machines(const FJTSWorkshop& Shop,double Time)
{
    using namespace WorkshopStage;
    for(const auto& M:Shop.Machines)
    {
        const V P=V(M.Origin)+V(M.Size())*.5;
        double Z=0,K=1;
        if(const double* Start=Arrivals.Find(M.Id))
        {
            double A=FMath::Clamp((Time-*Start)/.34,0.,1.);
            Z=A<.73?2.7*(1-FMath::Square(A/.73)):.16*FMath::Sin((A-.73)*UE_PI/.27);
            K=1+Z*.048;
            if(A>=1)Arrivals.Remove(M.Id);
        }
        FTransform Base=Pose(P,Z,M.Rotation*90,K);
        Machine(M,Base,Time,[this](int Kind,const FTransform& X){Add(Kind,X);});
    }
    for(int I=0;I<=Heavy;++I)Parts[I].Commit();
    for(int I=Rotor;I<=Scan;++I)Parts[I].Commit();
}

void FJTSWorkshopScene::FStage::Refresh(const FJTSWorkshop& Shop,const FShopMachine* Preview,V Pan,float Zoom,double Time)
{
    using namespace WorkshopStage;
    if(!bReady)return;
    const bool Layout=Revision!=Shop.Revision || Tracks.Num()!=Shop.Belts.Num();
    if(Layout)
    {
        TMap<int,FIntPoint> Next;
        for(auto& M:Shop.Machines)
        {
            const auto* Old=Origins.Find(M.Id);
            if(Revision>=0 && (!Old || *Old!=M.Origin))Arrivals.Add(M.Id,Time);
            Next.Add(M.Id,M.Origin);
        }
        for(auto It=Arrivals.CreateIterator();It;++It)if(!Next.Contains(It.Key()))It.RemoveCurrent();
        Origins=MoveTemp(Next);
        BuildTracks(Shop);
        Revision=Shop.Revision;
    }
    bool Changed=Layout || Zoom!=LastZoom || Pan!=LastPan || (Preview!=nullptr)!=Ghost->IsVisible();
    if(Preview)
    {
        UStaticMesh* Asset=Parts[Housing(Preview->Kind)].Mesh->GetStaticMesh();
        const auto T=Pose(V(Preview->Origin)+V(Preview->Size())*.5,1.97,Preview->Rotation*90,BodyScale(*Preview));
        Changed|=Ghost->GetStaticMesh()!=Asset || !T.Equals(Ghost->GetComponentTransform());
        Ghost->SetStaticMesh(Asset);
        Ghost->SetWorldTransform(T);
    }
    Ghost->SetVisibility(Preview!=nullptr);
    bool Active=!Arrivals.IsEmpty() || Phase!=Shop.Phase ||
        Shop.Machines.ContainsByPredicate([](const auto& M){return M.On && M.Work>0 && !M.Ready;});
    if(!Active)for(const auto& Track:Tracks)
        if(Track.Loads.ContainsByPredicate([Time](const auto& P){return Time-P.When<.5;})){Active=true;break;}
    if(!Changed && (!Active || Time-LastTime<1./30))return;
    LastTime=Time;
    Machines(Shop,Time);
    for(int I=0;I<Tracks.Num();++I)
    {
        auto& T=Tracks[I];
        const auto& E=Shop.Belts[I];
        if(E.Cargo.Num()!=T.Positions.Num() || E.Item<0 || E.Item>JTSShop::Heavy)continue;
        if(Layout || Phase!=Shop.Phase)T.Sync(E,Time);
        for(auto& Pack:T.Loads)
        {
            double A=FMath::Clamp((Time-Pack.When)/.43,0.,1.);
            Add(Payload(E.Item),FTransform(FMath::Lerp(Pack.From,Pack.To,A)));
        }
    }
    Phase=Shop.Phase;
    for(int I=Body;I<=Coil;++I)Parts[I].Commit();
    LastZoom=Zoom; LastPan=Pan;
    Camera->OrthoWidth=5800/Zoom;
    Camera->SetWorldLocation(World((V(28,17)-Pan)/Zoom,15));
    Camera->CaptureScene();
}

FJTSWorkshopScene::FJTSWorkshopScene():Stage(MakeUnique<FStage>()){}
FJTSWorkshopScene::~FJTSWorkshopScene()
{
    // Orthographic virtual shadows can trace against this preview world's
    // physics scene until the last capture completes, even on a quick close.
    if(Stage && Stage->Camera)FlushRenderingCommands();
}
bool FJTSWorkshopScene::Ready() const{return Stage->bReady;}
const FSlateBrush& FJTSWorkshopScene::Floor() const{return Stage->DeckImage;}
const FSlateBrush& FJTSWorkshopScene::Rack() const{return Stage->RackImage;}
void FJTSWorkshopScene::Update(const FJTSWorkshop& Shop,const FShopMachine* Preview,FVector2D Pan,float Zoom,double Time)
{
    Stage->Refresh(Shop,Preview,Pan,Zoom,Time);
}
