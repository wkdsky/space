#include "space/World/Facility/JTSRoomLightingController.h"

#include "Components/LocalLightComponent.h"
#include "Components/MeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#if WITH_EDITOR
#include "Editor.h"
#endif

AJTSRoomLightingController::AJTSRoomLightingController()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    bReplicates = true;
    bAlwaysRelevant = true;
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
    PrimaryActorTick.bAllowTickOnDedicatedServer = false;
}

void AJTSRoomLightingController::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSRoomLightingController, CurrentTier);
}

void AJTSRoomLightingController::Collect()
{
    static const FName TagsByLayer[] = {TEXT("JTS.Light.Main"), TEXT("JTS.Light.Emergency"), TEXT("JTS.Light.Accent")};
    TArray<AActor*> Pending{this};
    for (AActor* Root : FixtureRoots) Pending.Add(Root);
    TSet<AActor*> Seen;
    while (!Pending.IsEmpty())
    {
        AActor* Actor = Pending.Pop();
        if (!IsValid(Actor) || Seen.Contains(Actor) || Actor->ActorHasTag(ExclusionTag)
            || (Actor != this && Actor->IsA<AJTSRoomLightingController>())) continue;
        Seen.Add(Actor);
        Actor->GetAttachedActors(Pending, false);
        for (UActorComponent* Comp : Actor->GetComponents())
        {
            if (!IsValid(Comp) || Comp->ComponentHasTag(ExclusionTag)) continue;
            for (int32 I = 0; I < UE_ARRAY_COUNT(TagsByLayer); ++I)
            {
                if (!Comp->ComponentHasTag(TagsByLayer[I])) continue;
                if (auto* L = Cast<ULocalLightComponent>(Comp)) LightLayers[I].Fixtures.Add(L);
                else if (auto* M = Cast<UMeshComponent>(Comp)) LightLayers[I].Fixtures.Add(M);
                break;
            }
        }
    }
}

void AJTSRoomLightingController::BeginPlay()
{
    Super::BeginPlay();
    if (GetNetMode() == NM_DedicatedServer) return;
    Collect();
    bReady = true;
    TransitionTo(CurrentTier, true);
}

void AJTSRoomLightingController::EndPlay(EEndPlayReason::Type Reason)
{
    bReady = false;
    SetActorTickEnabled(false);
    for (auto& Layer : LightLayers) Layer.Fixtures.Restore();
    Super::EndPlay(Reason);
}

void AJTSRoomLightingController::ServerSetLightingTier(EJTSIndoorLightingTier NewTier)
{
    if (!HasAuthority() || NewTier > EJTSIndoorLightingTier::High || CurrentTier == NewTier) return;
    CurrentTier = NewTier;
    ForceNetUpdate();
    OnRep_CurrentTier();
}

void AJTSRoomLightingController::OnRep_CurrentTier()
{
    if (bReady) TransitionTo(CurrentTier, false);
}

void AJTSRoomLightingController::TransitionTo(EJTSIndoorLightingTier Tier, bool bInstant)
{
    Transition = (Preset ? Preset.Get() : GetDefault<UJTSIndoorLightingPreset>())->GetTier(Tier);
    if (Tier == EJTSIndoorLightingTier::Blackout && !bAllowBlackoutAccents)
        Transition.AccentMultiplier = Transition.AccentEmissive = 0.f;
    for (int32 I = 0; I < UE_ARRAY_COUNT(LightLayers); ++I)
    {
        LightLayers[I].Start = LightLayers[I].Current;
        LightLayers[I].Target = FJTSIndoorOutput::From(Transition, static_cast<EJTSLamp>(I));
    }
    Elapsed = 0.f;
    if (bInstant || Transition.Seconds <= 0.f) Apply(1.f);
    SetActorTickEnabled(!bInstant && Transition.Seconds > 0.f);
}

void AJTSRoomLightingController::Apply(float Alpha)
{
    for (int32 I = 0; I < UE_ARRAY_COUNT(LightLayers); ++I)
    {
        auto& Layer = LightLayers[I];
        Layer.Current = FJTSIndoorOutput::Blend(Layer.Start, Layer.Target, Alpha);
        Layer.Fixtures.Apply(static_cast<EJTSLamp>(I), Layer.Current);
    }
}

void AJTSRoomLightingController::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    Elapsed += DeltaSeconds;
    Apply(Transition.Progress(Elapsed));
    if (Elapsed >= Transition.Seconds) SetActorTickEnabled(false);
}

void AJTSRoomLightingController::PreviewLighting()
{
#if WITH_EDITOR
    if (!GetWorld() || GetWorld()->WorldType != EWorldType::Editor || (GEditor && GEditor->PlayWorld)) return;
    RestoreLighting();
    Collect();
    TransitionTo(PreviewTier, true);
    FJTSIndoorFixtures::WatchPreview(this, [this] { RestoreLighting(); });
#endif
}

void AJTSRoomLightingController::RestoreLighting()
{
#if WITH_EDITOR
    if (GetWorld() && GetWorld()->IsGameWorld()) return;
    for (auto& Layer : LightLayers) Layer.Fixtures.Restore();
    FJTSIndoorFixtures::EndPreview(this);
#endif
}

#if WITH_EDITOR
void AJTSRoomLightingController::Destroyed()
{
    RestoreLighting();
    Super::Destroyed();
}
#endif
