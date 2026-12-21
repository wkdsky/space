#include "space/World/Facility/JTSIndoorLightingView.h"
#include "Components/SceneComponent.h"
#include "Engine/PostProcessVolume.h"
#include "Engine/World.h"
#include "SceneInterface.h"
#include "SceneView.h"

const APostProcessVolume* FJTSIndoorLightingView::Find(const UWorld* World, const FVector& Position)
{
    if (!World) return nullptr;
    const APostProcessVolume* Match = nullptr;
    static const FName IndoorTag(TEXT("JTS.Light.Interior"));
    for (IInterface_PostProcessVolume& Volume : World->GetPostProcessVolumeIterator())
    {
        const auto* PP = Cast<APostProcessVolume>(&Volume);
        if (!PP || PP->bUnbound || !PP->bEnabled || PP->BlendWeight <= 0.f || !PP->ActorHasTag(IndoorTag)) continue;
        if (PP->GetRootComponent() && PP->GetRootComponent()->Bounds.GetBox().IsInsideOrOn(Position)
            && Volume.EncompassesPoint(Position, 0.f, nullptr))
            Match = PP;
    }
    return Match;
}

void FJTSIndoorLightingView::SetupView(FSceneViewFamily& Family, FSceneView& View)
{
    if (!Family.Scene || View.bIsSceneCapture || View.bIsReflectionCapture) return;
    const auto* PP = Find(Family.Scene->GetWorld(), View.ViewLocation);
    if (!PP) return;
    // View families are local to the viewport. Never switch off a shared outdoor sky actor.
    Family.EngineShowFlags.SetSkyLighting(false);
#if !UE_BUILD_SHIPPING && !UE_BUILD_TEST
    Family.EngineShowFlags.SetDirectionalLights(false);
#endif
    // The player's camera overrides bloom after the volume blend. Restore only the indoor value.
    if (PP->Settings.bOverride_BloomIntensity)
        View.FinalPostProcessSettings.BloomIntensity = PP->Settings.BloomIntensity;
}
