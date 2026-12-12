#include "space/UI/JTSWorldScreen.h"

#include "Components/TextRenderComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/World.h"
#include "MaterialShared.h"
#include "Materials/Material.h"

void JTSWorldScreen::Apply(UWidgetComponent& Screen, UMaterialInterface* Override)
{
    if (Screen.GetWidgetSpace() != EWidgetSpace::World || !Screen.GetWorld() || Screen.GetWorld()->GetNetMode() == NM_DedicatedServer)
        return;

    const UMaterial* Base = Override ? Override->GetMaterial() : nullptr;
    const bool bCompatibleOverride = Base && Base->TranslucencyPass == MTP_AfterMotionBlur && IsTranslucentBlendMode(*Override);
    UMaterialInterface* Material = bCompatibleOverride ? Override : GetDefault<UJTSWorldScreenSettings>()->WidgetMaterial.LoadSynchronous();
    if (Material)
    {
        // Keep the widget's existing Slate texture, geometry and input. Only replace the scene composition pass.
        Screen.SetMaterial(0, Material);
    }
}

void JTSWorldScreen::Apply(UTextRenderComponent& Screen)
{
    if (!Screen.GetWorld() || Screen.GetWorld()->GetNetMode() == NM_DedicatedServer)
        return;

    if (UMaterialInterface* Material = GetDefault<UJTSWorldScreenSettings>()->TextMaterial.LoadSynchronous())
        Screen.SetTextMaterial(Material);
}
