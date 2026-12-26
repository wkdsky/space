#include "space/World/JTSNoctisComponent.h"
#include "space/World/JTSNoctisRig.h"
#include "space/World/JTSNestBossEncounter.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "Components/PointLightComponent.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "HAL/IConsoleManager.h"

namespace NoctisFX
{
static TAutoConsoleVariable<int32> Detail(TEXT("jts.Noctis.Decoration"),1,
    TEXT("Set to zero to inspect joint motion without particles or targeting aids."));
static const FVector Z(0,0,1);
static const FLinearColor Steel(.22f,.25f,.26f), Dark(.037f,.044f,.046f), Brass(.54f,.245f,.065f);
static FVector Radial(double A) { return FVector(FMath::Cos(A),FMath::Sin(A),0.); }

// All vertices, velocity and gravity are expressed in encounter coordinates.
struct FBatch
{
    TArray<FVector> V,N;
    TArray<FLinearColor> C;
    TArray<int32> I;

    void Quad(FVector A,FVector B,FVector D,FVector E,FLinearColor Tint)
    {
        const int32 J=V.Num();
        V.Append({A,B,D,E});
        const auto Normal=(D-A).Cross(B-A).GetSafeNormal();
        for (int K=0; K<4; ++K) { C.Add(Tint); N.Add(Normal); }
        I.Append({J,J+1,J+2,J,J+2,J+3});
    }

    void Rod(FVector A,FVector B,double Radius,FLinearColor Color,int Count=8)
    {
        FVector U,W;
        const auto Axis=(B-A).GetSafeNormal();
        if (Axis.IsNearlyZero() || Radius<.1) return;
        Axis.FindBestAxisVectors(U,W);
        const auto Rim=[&](double K)
        {
            const double Phase=K*2.*UE_DOUBLE_PI/Count;
            return (U*FMath::Cos(Phase)+W*FMath::Sin(Phase))*Radius;
        };
        FVector Last=Rim(0);
        for (int K=1; K<=Count; ++K)
        {
            const FVector Next=Rim(K);
            Quad(A+Last,A+Next,B+Next,B+Last,Color);
            Quad(A,A+Next,A+Last,A,Color);
            Quad(B,B+Last,B+Next,B,Color);
            Last=Next;
        }
    }

    void Ram(FVector A,FVector B,double Width)
    {
        const FVector D=B-A;
        const double Len=D.Size();
        const FVector Dir=D.GetSafeNormal();
        if (Len<15.) return;
        const int Stages=FMath::Clamp(FMath::CeilToInt(Len/290.),1,9);
        for (int J=0; J<Stages; ++J)
        {
            const FVector Start=A+D*(double(J)/Stages);
            const double R=Width*(1.-.059*J);
            Rod(Start,A+D*(double(J+1)/Stages),R,J%2?Steel:Dark);
            Rod(Start,Start+Dir*15.,R+6.,Brass);
            Rod(Start+Dir*16.,Start+Dir*24.,R+5.,Steel);
        }
    }

    void Scatter(FVector A,double T,bool Water,bool Dust=false)
    {
        if (T<0. || T>.54) return;
        FRandomStream Stream(2207);
        for (int J=0; J<(Dust?7:14); ++J)
        {
            const FVector D=Radial(Stream.FRand()*6.283185);
            const FVector V0=(D*Stream.FRandRange(80,510)+Z*Stream.FRandRange(92,390))*(Dust?.42:1.);
            const FVector Head=A+V0*((1.-FMath::Exp(-2.2*T))/2.2)-Z*(490.*T*T);
            if (Head.Z<3) continue;
            const FVector Trail=(V0*FMath::Exp(-2.2*T)-Z*(980.*T))*.032;
            const FLinearColor Tint=Dust?FLinearColor(.29f,.245f,.20f):Water?FLinearColor(.42f,.59f,.63f):FLinearColor(1,.38f,.10f);
            const auto Color=Tint.CopyWithNewOpacity(float((1.-T/.54)*(Dust?.23:Water?.39:.95)));
            const auto Side=D.Cross(Z)*(Dust?6.:Water?3.:1.9);
            Quad(Head-Side,Head+Side,Head-Trail+Side,Head-Trail-Side,Color);
        }
    }

    void Marks(FVector Center,double R,float Alpha)
    {
        for (int J=0; J<8; ++J)
        {
            const auto D=Radial(J*UE_DOUBLE_PI/4.);
            const FVector P=Center+Z*14.+D*R, Side=D.Cross(Z)*17.;
            Quad(P-Side,P+Side,P+Side-D*7.,P-Side-D*7.,FLinearColor(.66f,.59f,.49f,Alpha));
        }
    }
    void Flush(UProceduralMeshComponent* Mesh,int Section)
    {
        if (V.IsEmpty())
        {
            if (Mesh->GetProcMeshSection(Section)) Mesh->ClearMeshSection(Section);
        }
        else Mesh->CreateMeshSection_LinearColor(Section,V,I,N,{},C,{},false);
    }
};

static void Cover(FBatch& Metal,const NoctisPose::FSpecimen& Animal)
{
    const FVector A=Animal.Point-Animal.Face.GetForwardVector()*90.+Z*6.;
    const double T=Animal.Motion.Contact;
    const double Open=FMath::SmoothStep(-1.14,-.73,T)-FMath::SmoothStep(2.74,2.99,T);
    Metal.Rod(A-Z*4.,A,54.,Dark,12);
    const FVector Right=Animal.Face.GetRightVector(), Forward=Animal.Face.GetForwardVector();
    for (double S:{-1.,1.})
    {
        const FVector P=A+Right*S*(24.+Open*49.)+Z*(3.+2.*FMath::Sin(57.*T)*(1.-Open));
        const FVector X=Forward*49., Y=Right*23.;
        Metal.Quad(P-X-Y,P-X+Y,P+X+Y,P+X-Y,Steel);
        for (int K=-2; K<=2; ++K)
        {
            const FVector Bar=P+Forward*(18.*K)+Z*2.;
            Metal.Rod(Bar-Y,Bar+Y,3.,K?Dark:Brass,4);
        }
    }
}
}

void UJTSNoctisComponent::Burst(FVector Point,uint8 Kind)
{
    if (GetNetMode()==NM_DedicatedServer || !bConfigured) return;
    if (Sparks.Num()>=20) Sparks.RemoveAt(0);
    Sparks.Add(FSpark{ArenaFrame().InverseTransformPosition(Point),Now(),Kind});
    SetComponentTickEnabled(true);
}

void UJTSNoctisComponent::Impact_Implementation(FVector Point,bool bClamp,bool bCannon)
{
    Burst(Point,bClamp?1:0);
    Sound(bClamp?NoctisPose::Brake:NoctisPose::Strike,ArenaFrame().InverseTransformPosition(Point),.8f,bCannon?1.34f:.82f);
}

void UJTSNoctisComponent::HitFX_Implementation(FVector Point,bool bClosed)
{
    Burst(Point,bClosed?2:3);
}

void UJTSNoctisComponent::Pulse_Implementation(FVector Point)
{
    Burst(Point,4);
    Sound(NoctisPose::Vent,ArenaFrame().InverseTransformPosition(Point),.46f,1.21f);
}

void UJTSNoctisComponent::Draw(double Time)
{
    using namespace NoctisFX;
    using M=ENocAction;
    const double T=FMath::Max(0.,Time-ActionStart);
    const bool Falling=Committed() || bDropped;
    const bool Extra=Detail.GetValueOnGameThread()!=0;
    const double Settle=Falling?FMath::SmoothStep(1.41,3.13,T):0.;
    if (Falling)
    {
        const double Open=FMath::SmoothStep(0.,.63,T);
        const double Fall=FMath::Square(FMath::Clamp((T-.57)/.84,0.,1.));
        Slide(TEXT("HatchL"),FVector(0,451*Open,0));
        Slide(TEXT("HatchR"),FVector(0,-451*Open,0));
        // The crucible origin is its bottom. The crown, not the lower gun,
        // is the first obstruction below the ceiling hatch.
        const double Lift=Rest.FindChecked(TEXT("Pot")).GetLocation().Z-1998.;
        Slide(TEXT("Pot"),-Z*(Lift*Fall+181.*Settle)-FVector(295.*Settle,0,0));
        if (auto* Pot=Fixture(TEXT("Pot"))) Pot->SetActorEnableCollision(false);
    }
    if (GetNetMode()==NM_DedicatedServer) return;
    if (!Mesh)
    {
        Mesh=NewObject<UProceduralMeshComponent>(GetOwner());
        Mesh->SetupAttachment(GetOwner()->GetRootComponent());
        Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Mesh->SetCanEverAffectNavigation(false);
        Mesh->SetCastShadow(false);
        Mesh->RegisterComponent();
        Mesh->SetMaterial(0,FXMaterial());
        Mesh->SetMaterial(1,Palette[8]);
        CoreLight=NewObject<UPointLightComponent>(GetOwner());
        CoreLight->SetupAttachment(GetOwner()->GetRootComponent());
        CoreLight->SetCastShadows(false);
        CoreLight->SetAttenuationRadius(805);
        CoreLight->SetLightColor(FLinearColor(1,.23f,.054f));
        CoreLight->RegisterComponent();
    }
    FBatch Dust,Metal;
    auto& P=Performance->Press;
    const bool Sweep=P.bBlade;
    const bool High=P.bOuter;
    const bool Armed=Action!=M::Idle;
    const bool WaterLive=Action==M::Current && !bDry;
    const double Charge=WaterLive?1.:Action==M::Flood && !bDry?FMath::SmoothStep(.3,3.1,T)*.32:0.;
    if (Rail) Rail->SetScalarParameterValue(TEXT("Discharge"),float(Charge));
    if (Water)
    {
        Water->SetVectorParameterValue(TEXT("PoolTint"),FLinearColor(.025f,.106f,.134f)+FLinearColor(.09f,.12f,.13f)*Charge);
        Water->SetScalarParameterValue(TEXT("Opacity"),float(.34+.12*Charge));
    }
    if (WaterLive && Extra)
        for (int J=0; J<28; ++J)
        {
            const double Age=T-.012*J;
            if (Age<0. || Age>.097) continue;
            const FVector D=Radial(2.4*J), Side=D.Cross(Z);
            const FVector Q=D*(927.+FMath::Fmod(J*471.,1840.))+Z*16.;
            for (int K=0; K<4; ++K)
            {
                const FVector B=Q+Side*(K*31.)+D*(K%2?15.:0.);
                Dust.Quad(B,B+Z*4.,B+Side*32.+D*(K%2?-15.:15.)+Z*5.,B+Side*32.+D*(K%2?-15.:15.),FLinearColor(.48f,.7f,.74f,.46f));
            }
            Dust.Scatter(Q,Age,true);
        }
    if (Armed && P.Rig.Skin.IsValid())
    {
        if (P.Extension>.01)
        {
            Metal.Ram(P.Ram,P.Shoe,Sweep?46.:58.);
            if (Sweep)
            {
                const auto D=P.Shoe.GetSafeNormal2D();
                const auto End=P.Shoe+D*53.;
                const auto Start=P.Shoe-D*((High?1170.:1280.)*P.Extension);
                Metal.Rod(Start,End,74.,Steel);
                for (int I=0; I<=6; ++I)
                {
                    const FVector Tooth=FMath::Lerp(Start,End,I/6.);
                    Metal.Rod(Tooth-D*16.,Tooth+D*16.,82.,I%3?Dark:Brass);
                    if (Extra && (Action==M::Low || Action==M::High) && Time>ActionEnd-2.6) Dust.Scatter(Tooth-Z*70.,FMath::Fmod(T+I*.07,.38),!bDry);
                }
            }
            else
            {
                Metal.Rod(P.Shoe,P.Shoe+Z*94.,108.,Dark,12);
                Metal.Rod(P.Shoe+Z*18.,P.Shoe+Z*38.,111.,Brass,12);
                Metal.Rod(P.Shoe+Z*94.,P.Shoe+Z*123.,76.,Steel);
                if (Action==M::Clamp)
                {
                    // Jaw guides are mounted to the anvil. The shoe stays at the
                    // locked point while the upper linkage pulls against it.
                    if (auto* Pad=NearbyAnvil(Focus))
                    {
                        const auto Base=ArenaFrame().InverseTransformPosition(Pad->GetActorLocation());
                        const FVector Across=P.Shoe.GetSafeNormal2D().Cross(Z);
                        const double Grip=FMath::SmoothStep(0.,.18,T)*FMath::SmoothStep(0.,.21,ActionEnd-Time);
                        for (double S:{-1.,1.})
                        {
                            const FVector Guide=Base+Across*S*182.+Z*20.;
                            const FVector Toe=P.Shoe+Across*S*(202.-66.*Grip)+Z*36.;
                            const FVector End=Toe+Z*(15.+62.*Grip);
                            Metal.Ram(Guide,Toe,31.);
                            Metal.Rod(Toe-Z*29.,End,30.,Dark);
                            Metal.Rod(End,End-Across*S*47.,23.,Brass);
                        }
                    }
                }
            }
        }
        if ((Action==M::Flood || WaterLive) && !bDry)
        {
            const double Reach=WaterLive?1.:FMath::SmoothStep(2.38,3.1,T);
            for (FName Name:{FName(TEXT("hammerL")),FName(TEXT("hammerR"))})
            {
                const FVector Pivot=P.Rig.Pose[P.Rig.Skin->GetBoneIndex(Name)].GetLocation();
                const FVector Tip=Pivot-Z*(Pivot.Z-10.)*Reach;
                if (Reach>.05) Metal.Ram(Pivot,Tip,42.);
                if (Extra && WaterLive) Dust.Scatter(Tip,T,true);
            }
        }
        if (IsVolley(Action))
        {
            const auto Endpoint=ArenaFrame().InverseTransformPosition(Focus)+Z*18.;
            const auto D=(Endpoint-P.Muzzle).GetSafeNormal();
            const FVector Collar=P.Muzzle-D*(112.-70.*FMath::SmoothStep(0.,.51,T));
            Metal.Rod(Collar-D*48.,Collar,57.,Dark);
            Metal.Rod(Collar-D*12.,Collar,61.,Brass);
            if (P.ShotAge>=0)
            {
                const auto Head=FMath::Lerp(P.Shot,Endpoint,P.ShotAge);
                Metal.Rod(Head-D*144.,Head,34.,Steel);
                Metal.Rod(Head-D*126.,Head-D*87.,38.,Brass);
                if (Extra) Dust.Scatter(P.Shot,P.ShotAge*.73,false);
            }
        }
        if (Extra && (IsVolley(Action)||Action==M::Aim||Action==M::Press||Action==M::Second))
            Dust.Marks(ArenaFrame().InverseTransformPosition(Focus),StrikeRadius(Action),T<TrackTime?.14f:.33f);
        if (Action==M::Wave || Action==M::Double)
            for (int J=0; J<(Action==M::Double?2:1); ++J)
            {
                const double R=RingRadius(T,J);
                if (R<0.) continue;
                // Debris follows the same clipped radius as the jump test.
                const double Energy=1.-(R-750.)/3720.;
                FRandomStream Seam(331+J);
                FVector LastEdge=FVector::ZeroVector,LastBase=FVector::ZeroVector;
                for (int I=0; I<=192; ++I)
                {
                    const auto D=Radial(I*UE_DOUBLE_PI/96.);
                    const auto Side=D.Cross(Z);
                    const double Scale=Seam.FRandRange(.5f,1.2f);
                    const FVector Edge=D*(R+Seam.FRandRange(-13,13))+Z*(9.+Energy*Scale*26.);
                    const FVector Base=D*(R-58.)+Z*8.;
                    if (I)
                    {
                        Metal.Quad(LastBase,LastEdge,Edge,Base,Scale<.7?Dark:Steel);
                        if (Extra) Dust.Quad(LastEdge,Edge,Base,LastBase,FLinearColor(.42f,.36f,.29f,float(.23*Scale*Energy)));
                    }
                    LastBase=Base;
                    LastEdge=Edge;
                    const double U=FMath::Frac(R/128.+Seam.FRand());
                    const auto A=D*(R+60.-120.*U)+Z*(9.+Energy*Scale*152.*U*(1.-U));
                    const auto W=Side*(3.+Scale*8.);
                    Metal.Quad(A-W,A+W,A+W-D*15.-Z*7.,A-W-D*13.-Z*6.,I%3?Steel:Dark);
                }
            }
    }
    for (const auto& Pair:Performance->Animals)
    {
        const auto& A=Pair.Value;
        if (A.Kind==2)
        {
            Cover(Metal,A);
            if (Extra && A.Motion.Contact<-.55) Dust.Scatter(A.Point-A.Face.GetForwardVector()*90.+Z*9.,FMath::Fmod(T,.25),false,true);
        }
        if (Extra && A.Motion.Death<0 && A.Motion.Contact<0)
        {
            if (A.Motion.Contact>-1.4 && A.Kind==2) Dust.Marks(A.Point,185.,.22f);
            if (A.Motion.Contact>-2.23 && A.Kind==1) Dust.Marks(A.Lock,255.,.18f);
        }
    }
    CoreLight->SetVisibility(Extra && Falling && T>1.41 && T<3.2);
    if (Falling && T>1.41 && T<3.2)
    {
        CoreLight->SetRelativeLocation(Z*(1860.-970.*Settle)+FVector(300,0,0));
        CoreLight->SetIntensity(54000.f);
        for (int I=0; I<12; ++I)
        {
            const double Age=T-1.41-.022*I;
            if (Age<0.) continue;
            const auto D=Radial(.524*I), Width=D.Cross(Z)*(15.+I%4*5.);
            FVector Prev=Z*(1995.-181.*Settle)+D*188.-FVector(295.*Settle,0,0);
            for (int K=1; K<=12; ++K)
            {
                const double U=FMath::Min(Age*Age*.67,K/12.);
                const FVector A=D*(188.+FMath::Min(U*760.,215.)+24.*FMath::Sin(U*23.+I))+
                    Z*(1995.-181.*Settle-1680.*U)-FVector(295.*Settle*(1.-U),0,0);
                Dust.Quad(Prev-Width,Prev+Width,A+Width,A-Width,FLinearColor(1,float(.17+.12*U),.015f,float(1.-.62*Settle)));
                Prev=A;
                if (U<K/12.) break;
            }
            if (Extra) Dust.Scatter(Prev,FMath::Fmod(Age,.49),false);
        }
    }
    Sparks.RemoveAll([Time](const FSpark& F){return Time-F.Start>.54;});
    if (Extra) for (const auto& F:Sparks)
    {
        const double Age=Time-F.Start;
        const bool Wet=!bDry && F.Point.Size2D()>820. && F.Point.Z<32.;
        Dust.Scatter(F.Point+Z*5.,Age,Wet,F.Kind==7);
        if (Wet)
        {
            const double R=Age*267.;
            for (int K=0; K<24; ++K)
            {
                const FVector D=Radial(K*UE_DOUBLE_PI/12.), E=Radial((K+1)*UE_DOUBLE_PI/12.);
                const FVector Center=F.Point+Z*13.;
                Dust.Quad(Center+D*R,Center+E*R,Center+E*(R+4.),Center+D*(R+4.),FLinearColor(.32f,.47f,.5f,float(.34*(1.-Age/.54))));
            }
        }
    }
    Dust.Flush(Mesh,0);
    Metal.Flush(Mesh,1);
}
