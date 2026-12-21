#include "space/World/Facility/JTSIndoorLightingPreset.h"
#include "Curves/CurveFloat.h"

UJTSIndoorLightingPreset::UJTSIndoorLightingPreset()
{
    Blackout.Multiplier = Blackout.EmissiveIntensity = Blackout.IndirectLightingIntensity = 0.f;
    Blackout.AccentMultiplier = Blackout.AccentEmissive = 0.f;
    Blackout.EmergencyMultiplier = 1.f;
    Blackout.EmergencyEmissive = 2.4f;
    Blackout.VolumetricScattering = .025f;
    Blackout.Seconds = .15f;
    Blackout.bFlicker = true;

    Low.Multiplier = .12f;
    Low.Kelvin = 6000.f;
    Low.Tint = FLinearColor(.55f, .74f, 1.f);
    Low.EmissiveIntensity = .8f;
    Low.IndirectLightingIntensity = .55f;
    Low.EmergencyMultiplier = .5f;
    Low.EmergencyEmissive = 1.2f;
    Low.VolumetricScattering = .02f;
    Low.Seconds = .5f;

    Medium.Multiplier = .55f;
    Medium.Kelvin = 4500.f;
    Medium.EmissiveIntensity = 3.f;
    Medium.IndirectLightingIntensity = .9f;
    Medium.Seconds = .5f;
}

FJTSLightingTierConfig UJTSIndoorLightingPreset::GetTier(EJTSIndoorLightingTier Tier) const
{
    switch (Tier)
    {
    case EJTSIndoorLightingTier::High: return High;
    case EJTSIndoorLightingTier::Medium: return Medium;
    case EJTSIndoorLightingTier::Low: return Low;
    default: return Blackout;
    }
}

float FJTSLightingTierConfig::Progress(float Elapsed) const
{
    if (Elapsed >= Seconds || Seconds <= 0.f) return 1.f;
    if (Elapsed <= 0.f) return 0.f;
    const float T = Elapsed / Seconds;
    if (TransitionCurve) return FMath::Clamp(TransitionCurve->GetFloatValue(T), 0.f, 1.f);
    if (!bFlicker) return FMath::SmoothStep(0.f, 1.f, T);
    return FMath::SmoothStep(0.f, .32f, T)
        - .32f * (FMath::SmoothStep(.34f, .53f, T) - FMath::SmoothStep(.53f, .86f, T));
}
