#pragma once

#include "CoreMinimal.h"
#include "SceneViewExtension.h"

class APostProcessVolume;

/** The same bounded volumes drive the editor view, player view and local stellar key. */
class FJTSIndoorLightingView final : public FSceneViewExtensionBase
{
public:
    explicit FJTSIndoorLightingView(const FAutoRegister& Register) : FSceneViewExtensionBase(Register) {}
    static const APostProcessVolume* Find(const UWorld* World, const FVector& Position);
    virtual void SetupView(FSceneViewFamily& Family, FSceneView& View) override;
};
