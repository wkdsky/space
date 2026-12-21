#include "space/World/Facility/JTSFacilityLightingGroup.h"

#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#if WITH_EDITOR
#include "Editor.h"
#endif
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Core/JTSGameState.h"

FVector2f AJTSFacilityLightingGroup::GetBrightness(EJTSBMLightingTier Tier) const
{
    switch (Tier)
    {
    case EJTSBMLightingTier::Low: return FVector2f(LowPowerBrightness);
    case EJTSBMLightingTier::Medium: return FVector2f(MediumPowerBrightness);
    case EJTSBMLightingTier::Full: return FVector2f(FullPowerBrightness);
    default: return FVector2f::ZeroVector;
    }
}

AJTSFacilityLightingGroup::AJTSFacilityLightingGroup()
{
    PrimaryActorTick.bCanEverTick = false;
    bReplicates = true;
    bAlwaysRelevant = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
    Conditions = CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}

void AJTSFacilityLightingGroup::BeginPlay()
{
    Super::BeginPlay();
    if (bAnimateCircuit && GetNetMode() != NM_DedicatedServer)
        CacheFixtures();
    GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
    BindGameState(GetWorld()->GetGameState());
}

void AJTSFacilityLightingGroup::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(InitializationTimer);
    GetWorldTimerManager().ClearTimer(TransitionTimer);
    GetWorld()->GameStateSetEvent.RemoveAll(this);
    if (auto* State = GameState.Get())
    {
        State->OnExpeditionStateChanged.RemoveAll(this);
        State->OnMarsBMBatteryChanged.RemoveAll(this);
    }
    RestoreFixtures();
    Super::EndPlay(Reason);
}

void AJTSFacilityLightingGroup::CacheFixtures()
{
    for (const auto& Bank : MainBanks) CacheBank(Bank);
    CacheBank(EmergencyBank);
    bPresentationReady = true;
}

void AJTSFacilityLightingGroup::RestoreFixtures()
{
    bPresentationReady = false;
    for (auto& Bank : CachedBanks)
    {
        Bank.Standard.Restore();
        Bank.Deferred.Restore();
    }
    CachedBanks.Reset();
}

void AJTSFacilityLightingGroup::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = GameState.Get())
    {
        State->OnExpeditionStateChanged.RemoveAll(this);
        State->OnMarsBMBatteryChanged.RemoveAll(this);
    }
    GameState = Cast<AJTSGameState>(NewState);
    if (auto* State = GameState.Get(); State && (!bAnimateCircuit || HasAuthority()))
    {
        State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshLights);
        if (bAnimateCircuit && bUseBMBatteryLightingTiers)
            State->OnMarsBMBatteryChanged.AddUniqueDynamic(this, &ThisClass::RefreshLights);
    }

    if (bAnimateCircuit)
    {
        if (HasAuthority() && GameState.IsValid() && !CircuitState.bInitialized)
        {
            GetWorldTimerManager().ClearTimer(InitializationTimer);
            InitializationTimer = GetWorldTimerManager().SetTimerForNextTick(this, &ThisClass::InitializeCircuit);
        }
        PresentCircuit();
        return;
    }
    RefreshLights();
}

void AJTSFacilityLightingGroup::InitializeCircuit()
{
    if (!GameState.IsValid()) return;
    // The expedition snapshot is hydrated during map startup.
    const auto Tier = ResolveLightingTier();
    CircuitState = {true, Tier, Tier, -1.};
    ForceNetUpdate();
    PresentCircuit();
}

EJTSBMLightingTier AJTSFacilityLightingGroup::ResolveLightingTier() const
{
    if (!Conditions->IsSatisfied()) return EJTSBMLightingTier::Off;
    if (bUseBMBatteryLightingTiers && GameState.IsValid()) return GameState->GetMarsBMLightingTier();
    return EJTSBMLightingTier::Full;
}

void AJTSFacilityLightingGroup::RefreshLights()
{
    if (bAnimateCircuit)
    {
        auto* State = GameState.Get();
        if (!State || !HasAuthority()) return;
        const auto Tier = ResolveLightingTier();
        if (!CircuitState.bInitialized) return;
        if (CircuitState.Tier == Tier) return;
        CircuitState = {true, Tier, CircuitState.Tier, State->GetSynchronizedServerTimeSeconds()};
        ForceNetUpdate();
        PresentCircuit();
        return;
    }
    const bool bPowered = Conditions->IsSatisfied();
    for (const auto& Light : Lights)
    {
        if (IsValid(Light)) Light->GetLightComponent()->SetVisibility(bPowered);
    }
}

void AJTSFacilityLightingGroup::CacheBank(const FJTSFacilityLightBank& Bank)
{
    auto& Cache = CachedBanks.AddDefaulted_GetRef();
    for (ALight* Light : Bank.Lights)
        if (IsValid(Light) && !Light->GetLightComponent()->ComponentHasTag(TEXT("JTS.Light.Exclude")))
            (MediumPowerFixtures.Lights.Contains(Light) ? Cache.Deferred : Cache.Standard).Add(Light->GetLightComponent());
    for (AStaticMeshActor* Emitter : Bank.Emitters)
        if (IsValid(Emitter) && !Emitter->GetStaticMeshComponent()->ComponentHasTag(TEXT("JTS.Light.Exclude")))
            (MediumPowerFixtures.Emitters.Contains(Emitter) ? Cache.Deferred : Cache.Standard).Add(Emitter->GetStaticMeshComponent());
}

FJTSLightingTierConfig AJTSFacilityLightingGroup::GetConfig(EJTSBMLightingTier Tier) const
{
    const auto* Preset = IndoorPreset ? IndoorPreset.Get() : GetDefault<UJTSIndoorLightingPreset>();
    EJTSIndoorLightingTier Indoor = EJTSIndoorLightingTier::Blackout;
    switch (Tier)
    {
    case EJTSBMLightingTier::Low: Indoor = EJTSIndoorLightingTier::Low; break;
    case EJTSBMLightingTier::Medium: Indoor = EJTSIndoorLightingTier::Medium; break;
    case EJTSBMLightingTier::Full: Indoor = EJTSIndoorLightingTier::High; break;
    default: break;
    }
    auto Config = Preset->GetTier(Indoor);
    if (Tier == EJTSBMLightingTier::Low && !bEmergencyAtLow)
        Config.EmergencyMultiplier = Config.EmergencyEmissive = 0.f;
    Config.EmergencyMultiplier *= EmergencyBrightness;
    return Config;
}

void AJTSFacilityLightingGroup::PresentCircuit()
{
    if (!bPresentationReady || CachedBanks.Num() != MainBanks.Num() + 1) return;
    const auto* State = GameState.Get();
    const bool bTimed = CircuitState.bInitialized && CircuitState.TransitionServerTime >= 0. && State;
    const float Age = bTimed ? float(State->GetSynchronizedServerTimeSeconds() - CircuitState.TransitionServerTime) : 0.f;
    const auto From = GetConfig(CircuitState.PreviousTier);
    const auto To = GetConfig(CircuitState.Tier);
    const bool bStarting = CircuitState.PreviousTier == EJTSBMLightingTier::Off;
    bool bInProgress = false;
    const auto Progress = [&](float Delay)
    {
        if (!bTimed || Age >= Delay + To.Seconds) return 1.f;
        bInProgress = true;
        return To.Progress(Age - Delay);
    };
    const auto Main = [this](const FJTSLightingTierConfig& Config, EJTSBMLightingTier Tier, bool bDeferred)
    {
        auto Output = FJTSIndoorOutput::From(Config, EJTSLamp::Main);
        const auto Levels = GetBrightness(Tier);
        // Preserve map-authored staging. A custom preset replaces the standard bank rating.
        const float Rating = bDeferred ? Levels.Y : Levels.X;
        Output.Power = IndoorPreset && Levels.X > 0.f ? Config.Multiplier * Rating / Levels.X : Rating;
        if (Output.Power <= 0.f) Output.Emission = 0.f;
        return Output;
    };
    const auto Start = Main(From, CircuitState.PreviousTier, false);
    const auto End = Main(To, CircuitState.Tier, false);
    const auto LateStart = Main(From, CircuitState.PreviousTier, true);
    const auto LateEnd = Main(To, CircuitState.Tier, true);
    for (int32 Index = 0; Index < MainBanks.Num(); ++Index)
    {
        const float T = Progress(bStarting ? MainBanks[Index].StartupDelay : 0.f);
        CachedBanks[Index].Standard.Apply(EJTSLamp::Main, FJTSIndoorOutput::Blend(Start, End, T));
        CachedBanks[Index].Deferred.Apply(EJTSLamp::Main, FJTSIndoorOutput::Blend(LateStart, LateEnd, T));
    }
    // The backup relay opens before the first staggered bank energizes.
    const float EmergencyAlpha = bStarting && To.EmergencyMultiplier == 0.f ? 1.f : Progress(0.f);
    CachedBanks.Last().Standard.Apply(EJTSLamp::Emergency, FJTSIndoorOutput::Blend(
        FJTSIndoorOutput::From(From, EJTSLamp::Emergency), FJTSIndoorOutput::From(To, EJTSLamp::Emergency), EmergencyAlpha));

    if (!GetWorld()->IsGameWorld()) return;

    auto& Timers = GetWorldTimerManager();
    if (!bInProgress) Timers.ClearTimer(TransitionTimer);
    else if (!Timers.IsTimerActive(TransitionTimer))
        Timers.SetTimer(TransitionTimer, this, &ThisClass::PresentCircuit, 1.f / 60.f,
            FTimerManagerTimerParameters{.bLoop = true, .bMaxOncePerFrame = true});
}

void AJTSFacilityLightingGroup::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSFacilityLightingGroup, CircuitState);
}

void AJTSFacilityLightingGroup::PreviewLighting()
{
#if WITH_EDITOR
    if (!bAnimateCircuit || !GetWorld() || GetWorld()->WorldType != EWorldType::Editor || (GEditor && GEditor->PlayWorld)) return;
    RestoreLighting();
    CacheFixtures();
    const auto SavedState = CircuitState;
    CircuitState = {true, PreviewTier, PreviewTier, -1.};
    PresentCircuit();
    CircuitState = SavedState;
    FJTSIndoorFixtures::WatchPreview(this, [this] { RestoreLighting(); });
#endif
}

void AJTSFacilityLightingGroup::RestoreLighting()
{
#if WITH_EDITOR
    if (GetWorld() && GetWorld()->IsGameWorld()) return;
    RestoreFixtures();
    FJTSIndoorFixtures::EndPreview(this);
#endif
}

#if WITH_EDITOR
void AJTSFacilityLightingGroup::Destroyed()
{
    RestoreLighting();
    Super::Destroyed();
}
#endif
