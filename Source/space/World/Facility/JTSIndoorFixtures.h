#pragma once

#include "CoreMinimal.h"
#include "space/World/Facility/JTSIndoorLightingPreset.h"
#include "UObject/StrongObjectPtr.h"

class AActor;
class ULightComponent;
class UMeshComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;

enum class EJTSLamp : uint8 { Main, Emergency, Accent };

struct FJTSIndoorOutput
{
    float Power = 0.f;
    float Emission = 0.f;
    float Kelvin = 5400.f;
    float Bounce = 0.f;
    float Scatter = 0.f;
    float Radius = 325.f;
    FLinearColor Tint = FLinearColor::White;

    static FJTSIndoorOutput From(const FJTSLightingTierConfig& Config, EJTSLamp Layer);
    static FJTSIndoorOutput Blend(const FJTSIndoorOutput& A, const FJTSIndoorOutput& B, float Alpha);
};

/** Shared presentation cache. The owning circuit supplies time and authority. */
class FJTSIndoorFixtures
{
public:
    void Add(ULightComponent* Light);
    void Add(UMeshComponent* Mesh);
    void Apply(EJTSLamp Layer, const FJTSIndoorOutput& Output);
    void Restore();
#if WITH_EDITOR
    static void WatchPreview(AActor* Owner, TFunction<void()> Reset);
    static void EndPreview(AActor* Owner);
#endif
private:
    struct FLamp
    {
        TWeakObjectPtr<ULightComponent> Light;
        float BaseIntensity, Temperature, Indirect, Scatter, Radius;
        FColor Color;
        bool bVisible, bTemperature, bInverseSquared;
    };
    struct FOptic
    {
        TWeakObjectPtr<UMeshComponent> Mesh;
        int32 Slot;
        TStrongObjectPtr<UMaterialInterface> Original;
        TWeakObjectPtr<UMaterialInstanceDynamic> MID;
    };
    TArray<FLamp> Lamps;
    TArray<FOptic> Optics;
};
