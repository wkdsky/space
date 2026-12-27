#include "space/Components/JTSMarsRobotMotionComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/Actor.h"
#include "Materials/MaterialInterface.h"
#include "Components/StaticMeshComponent.h"
#include "space/Components/JTSMarsRobotStrokes.h"
#include "space/Core/JTSMineProgress.h"
#include "Components/MaterialBillboardComponent.h"
#include "Curves/CurveFloat.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace FleetArt
{
    const FLinearColor Blue(.004f,.29f,1.f);

    float Duration(int32 Kind)
    {
        return Kind==JTSShop::Laser?.21f:Kind==JTSShop::Cannon?.16f:.085f;
    }
}

bool UJTSMarsRobotMotionComponent::MatchesFleet(const FJTSMineUnit& Allied) const
{
    return Setup.bFleet && int32(Setup.Tier)==Allied.Model && Setup.Weapons==Allied.Weapons &&
        Setup.bEnhanced==Allied.bEnhanced;
}

void UJTSMarsRobotMotionComponent::AssembleVisuals(USkeletalMeshComponent& Mesh)
{
    const auto& Profile=Setup.Config();
    const auto& G=Profile.Gait(Setup.Tier);
    const bool Light=Setup.Tier==EJTSRobotTier::Light;
    const bool Medium=Setup.Tier==EJTSRobotTier::Medium;
    Mesh.SetCustomPrimitiveDataFloat(0,Setup.bFleet ? 1.f : 0.f);

    // All exported pivots are at the joint, in cm. Only the original weapon skin
    // is collapsed in ApplyPose. Inherit rotation and translation from the socket
    // and take the rig scale directly so the replacement never inherits that zero.
    auto Attach=[&](FName Joint,UStaticMesh* Asset) -> UStaticMeshComponent*
    {
        const int32* Index=Indices.Find(Joint);
        if(!Asset || !Index) return nullptr;
        auto* Part=NewObject<UStaticMeshComponent>(GetOwner());
        Part->SetupAttachment(&Mesh,Joint);
        Part->SetAbsolute(false,false,true);
        Part->SetRelativeScale3D(Mesh.GetComponentScale());
        Part->SetRelativeRotation(Rest[*Index].GetRotation().Inverse());
        Part->SetStaticMesh(Asset);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCustomPrimitiveDataFloat(0,Setup.bFleet ? 1.f : 0.f);
        Part->SetCustomPrimitiveDataFloat(1,Setup.bEnhanced ? 1.f : 0.f);
        Part->RegisterComponent();
        return Part;
    };
    if(Profile.TierMarker)
    {
        TierMarker=NewObject<UMaterialBillboardComponent>(GetOwner());
        TierMarker->SetupAttachment(GetOwner()->GetRootComponent());
        const double Top=G.RigTransform.TransformPosition(Rest[Indices.FindChecked(TEXT("J_HoverCore"))].GetLocation()+FVector(0,0,16)).Z;
        TierMarker->SetRelativeLocation(FVector(0,0,Top+62));
        TierMarker->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        TierMarker->SetCanEverAffectNavigation(false);
        TierMarker->SetCastShadow(false);
        auto* Ink=UMaterialInstanceDynamic::Create(Profile.TierMarker,TierMarker);
        Ink->SetScalarParameterValue(TEXT("Tier"),int32(Setup.Tier));
        Ink->SetVectorParameterValue(TEXT("Team"),Setup.bFleet ? FleetArt::Blue : FLinearColor(1,.008f,.015f));
        auto* Fade=NewObject<UCurveFloat>(TierMarker);
        Fade->FloatCurve.AddKey(1800,0);
        Fade->FloatCurve.AddKey(2000,1);
        TierMarker->AddElement(Ink,Fade,true,.018f,.032f,nullptr);
        TierMarker->RegisterComponent();
    }
    if(!Setup.bFleet) return;
    for(int32 Slot=0;Slot<FMath::Min(Setup.Weapons.Num(),Medium?2:1);++Slot)
    {
        const int32 Kind=Setup.Weapons[Slot];
        const int32 Id=Kind-JTSShop::Pistol;
        // Socket zero is the reversible carriage even if the player fitted the laser second.
        const bool Fixed=Medium && (Setup.Weapons.IndexOfByKey(JTSShop::Laser)==1 ? Slot==0 : Slot==1);
        const auto& Arms=Fixed ? G.SecondaryArm : G.PrimaryArm;
        const FName Joint=Light ? TEXT("J_Weapon_FrontGun") : Medium ?
            (Fixed ? TEXT("J_FixedLaser") : TEXT("J_Pitch")) :
            (Kind==JTSShop::Laser ? TEXT("J_CrystalCannon") : TEXT("J_Pitch"));
        auto* Arm=Arms.IsValidIndex(Id) ? Attach(Joint,Arms[Id]) : nullptr;
        Mounts.Add(Arm);
        if(!Arm) continue;
        Arm->ComponentTags.Add(TEXT("FactoryWeapon"));
        if(!Slot && Setup.bEnhanced) Arm->ComponentTags.Add(TEXT("FactoryEnhanced"));
    }
}

void UJTSMarsRobotMotionComponent::FleetShot_Implementation(uint8 Slot,FVector_NetQuantize10 LocalEnd)
{
    if(GetNetMode()==NM_DedicatedServer || Slot>=2 || !Setup.Weapons.IsValidIndex(Slot)) return;
    FleetEnds[Slot]=GetOwner()->GetActorTransform().TransformPosition(LocalEnd);
    FleetFlash[Slot]=Clock()+FleetArt::Duration(Setup.Weapons[Slot]);
}

void UJTSMarsRobotMotionComponent::DrawFleetShots(float Now)
{
    if(Effects->GetInstanceCount()==0 && Now>=FleetFlash[0] && Now>=FleetFlash[1]) return;
    FJTSRobotStrokes FX{*Effects,(Setup.Beam->GetBounds().BoxExtent*2).ComponentMax(FVector(1)),FLinearColor::White};
    for(int32 Slot=0;Slot<Mounts.Num();++Slot)
    {
        if(!Mounts[Slot] || FleetFlash[Slot]<=Now) continue;
        const int32 Kind=Setup.Weapons[Slot];
        const FVector Start=Effects->GetComponentTransform().InverseTransformPosition(
            Mounts[Slot]->GetSocketLocation(TEXT("Muzzle")));
        const FVector End=GetOwner()->GetActorTransform().InverseTransformPosition(FleetEnds[Slot]);
        const float Age=1-(FleetFlash[Slot]-Now)/FleetArt::Duration(Kind);
        FX.Tint=FleetArt::Blue;
        if(Kind==JTSShop::Laser) FX.Laser(Start,End,Setup.Tier==EJTSRobotTier::Heavy,Now);
        else FX.Shot(Start,End,Kind==JTSShop::Cannon,Age);
    }
    FX.Finish();
}
