#include "space/World/Facility/JTSIndoorFixtures.h"
#include "Components/MeshComponent.h"
#include "GameFramework/Actor.h"
#include "Components/PointLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#if WITH_EDITOR
#include "Editor.h"
#include "UObject/ObjectSaveContext.h"
#endif

namespace
{
    const FName IntensityParam(TEXT("EmissiveIntensity"));
    const FName ColorParam(TEXT("EmissiveColor"));
    const FName AuthoredTint(TEXT("JTS.Indoor.Accent"));
}

FJTSIndoorOutput FJTSIndoorOutput::From(const FJTSLightingTierConfig& C, EJTSLamp Layer)
{
    if (Layer == EJTSLamp::Emergency)
        return {C.EmergencyMultiplier, C.EmergencyEmissive, C.EmergencyKelvin, 0.f,
            C.VolumetricScattering, C.EmergencyRadius, C.EmergencyTint};
    if (Layer == EJTSLamp::Accent)
        return {C.AccentMultiplier, C.AccentEmissive, 6500.f, 0.f, 0.f, 0.f, FLinearColor::White};
    return {C.Multiplier, C.EmissiveIntensity, C.Kelvin, C.IndirectLightingIntensity,
        C.VolumetricScattering, 0.f, C.Tint};
}

FJTSIndoorOutput FJTSIndoorOutput::Blend(const FJTSIndoorOutput& A, const FJTSIndoorOutput& B, float T)
{
    return {FMath::Lerp(A.Power, B.Power, T), FMath::Lerp(A.Emission, B.Emission, T),
        FMath::Lerp(A.Kelvin, B.Kelvin, T), FMath::Lerp(A.Bounce, B.Bounce, T),
        FMath::Lerp(A.Scatter, B.Scatter, T), FMath::Lerp(A.Radius, B.Radius, T),
        FMath::Lerp(A.Tint, B.Tint, T)};
}

void FJTSIndoorFixtures::Add(ULightComponent* L)
{
    if (!IsValid(L) || L->Mobility != EComponentMobility::Movable) return;
    const auto* P = Cast<UPointLightComponent>(L);
    Lamps.Add(FLamp{L, L->Intensity, L->Temperature, L->IndirectLightingIntensity,
        L->VolumetricScatteringIntensity, P ? P->AttenuationRadius : 0.f, L->LightColor,
        L->IsVisible(), !!L->bUseTemperature, P && P->bUseInverseSquaredFalloff});
}

void FJTSIndoorFixtures::Add(UMeshComponent* Mesh)
{
    if (!IsValid(Mesh)) return;
    for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
    {
        UMaterialInterface* Mat = Mesh->GetMaterial(Slot);
        float Value;
        FLinearColor Color;
        if (!Mat || !Mat->GetScalarParameterValue(FMaterialParameterInfo(IntensityParam), Value)
            || !Mat->GetVectorParameterValue(FMaterialParameterInfo(ColorParam), Color)) continue;
        auto* MID = UMaterialInstanceDynamic::Create(Mat, Mesh);
        if (!MID) continue;
        MID->SetFlags(RF_Transient);
        Optics.Add(FOptic{Mesh, Slot, TStrongObjectPtr<UMaterialInterface>(Mat), MID});
        Mesh->SetMaterial(Slot, MID);
    }
}

void FJTSIndoorFixtures::Apply(EJTSLamp Layer, const FJTSIndoorOutput& O)
{
    for (const auto& Lamp : Lamps)
    {
        auto* L = Lamp.Light.Get();
        if (!L) continue;
        if (Layer == EJTSLamp::Emergency)
        {
            if (auto* P = Cast<UPointLightComponent>(L))
            {
                P->SetUseInverseSquaredFalloff(true);
                P->SetAttenuationRadius(FMath::Clamp(O.Radius, 250.f, 400.f));
            }
        }
        // Accent fills in a staged bank follow its power curve and retain their authored hue.
        if (Layer != EJTSLamp::Accent && !(Layer == EJTSLamp::Main && L->ComponentHasTag(AuthoredTint)))
        {
            L->SetUseTemperature(true);
            L->SetTemperature(O.Kelvin);
            L->SetLightColor(O.Tint);
        }
        L->SetIndirectLightingIntensity(O.Bounce);
        L->SetVolumetricScatteringIntensity(O.Scatter);
        L->SetIntensity(Lamp.BaseIntensity * O.Power);
        L->SetVisibility(O.Power > 0.f);
    }
    const auto Color = Layer == EJTSLamp::Accent ? O.Tint : O.Tint * FLinearColor::MakeFromColorTemperature(O.Kelvin);
    for (const auto& Optic : Optics)
        if (auto* MID = Optic.MID.Get())
        {
            MID->SetScalarParameterValue(IntensityParam, O.Emission);
            MID->SetVectorParameterValue(ColorParam, Color);
        }
}

void FJTSIndoorFixtures::Restore()
{
    for (const auto& Lamp : Lamps)
        if (auto* L = Lamp.Light.Get())
        {
            L->SetIntensity(Lamp.BaseIntensity);
            L->SetTemperature(Lamp.Temperature);
            L->SetUseTemperature(Lamp.bTemperature);
            L->SetLightFColor(Lamp.Color);
            L->SetIndirectLightingIntensity(Lamp.Indirect);
            L->SetVolumetricScatteringIntensity(Lamp.Scatter);
            L->SetVisibility(Lamp.bVisible);
            if (auto* P = Cast<UPointLightComponent>(L))
            {
                P->SetAttenuationRadius(Lamp.Radius);
                P->SetUseInverseSquaredFalloff(Lamp.bInverseSquared);
            }
        }
    for (const auto& Optic : Optics)
        if (auto* M = Optic.Mesh.Get(); M && M->GetMaterial(Optic.Slot) == Optic.MID.Get())
            M->SetMaterial(Optic.Slot, Optic.Original.Get());
    Lamps.Reset();
    Optics.Reset();
}

#if WITH_EDITOR
void FJTSIndoorFixtures::WatchPreview(AActor* Owner, TFunction<void()> Reset)
{
    FEditorDelegates::PreBeginPIE.AddWeakLambda(Owner, [Reset](bool) { Reset(); });
    FEditorDelegates::PreSaveWorldWithContext.AddWeakLambda(Owner, [Owner, Reset](UWorld* World, FObjectPreSaveContext)
    {
        if (World == Owner->GetWorld()) Reset();
    });
    if (GEditor) GEditor->RedrawLevelEditingViewports();
}

void FJTSIndoorFixtures::EndPreview(AActor* Owner)
{
    FEditorDelegates::PreBeginPIE.RemoveAll(Owner);
    FEditorDelegates::PreSaveWorldWithContext.RemoveAll(Owner);
    if (GEditor) GEditor->RedrawLevelEditingViewports();
}
#endif
