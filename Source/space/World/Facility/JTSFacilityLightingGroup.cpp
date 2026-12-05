#include "space/World/Facility/JTSFacilityLightingGroup.h"

#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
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
    {
        for (const auto& Bank : MainBanks) CacheBank(Bank);
        CacheBank(EmergencyBank);
        bPresentationReady = true;
    }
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
    Super::EndPlay(Reason);
}

void AJTSFacilityLightingGroup::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = GameState.Get())
    {
        State->OnExpeditionStateChanged.RemoveAll(this);
        State->OnMarsBMBatteryChanged.RemoveAll(this);
    }
    GameState = Cast<AJTSGameState>(NewState);
    if (auto* State = GameState.Get(); State && (!bAnimateCircuit || HasAuthority() || bUseBMBatteryLightingTiers))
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
        if (!HasAuthority() && bUseBMBatteryLightingTiers) RefreshLights();
        else PresentCircuit();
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
        if (!State) return;
        const auto Tier = ResolveLightingTier();
        if (!HasAuthority())
        {
            // The shared battery can arrive before the circuit actor's update on busy connections.
            if (!ClientBatteryPresentation.bInitialized)
                ClientBatteryPresentation = {true, Tier, Tier, -1.};
            else if (ClientBatteryPresentation.Tier != Tier)
                ClientBatteryPresentation = {true, Tier, ClientBatteryPresentation.Tier, State->GetSynchronizedServerTimeSeconds()};
            PresentCircuit();
            return;
        }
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
    for (const auto& Light : Bank.Lights)
        if (IsValid(Light)) RatedIntensities.Add(Light->GetLightComponent(), Light->GetLightComponent()->Intensity);
}

void AJTSFacilityLightingGroup::ApplyBank(const FJTSFacilityLightBank& Bank, float Fraction, float DeferredFraction)
{
    for (const auto& Light : Bank.Lights)
    {
        if (!IsValid(Light)) continue;
        auto* Component = Light->GetLightComponent();
        const float Output = MediumPowerFixtures.Lights.Contains(Light) ? DeferredFraction : Fraction;
        Component->SetIntensity(RatedIntensities.FindRef(Component) * Output);
        Component->SetVisibility(Output > 0.f);
    }
    for (const auto& Emitter : Bank.Emitters)
        if (IsValid(Emitter)) Emitter->GetStaticMeshComponent()->SetCustomPrimitiveDataFloat(EmissivePowerDataIndex,
            MediumPowerFixtures.Emitters.Contains(Emitter) ? DeferredFraction : Fraction);
}

void AJTSFacilityLightingGroup::PresentCircuit()
{
    if (!bPresentationReady) return;

    const auto* State = GameState.Get();
    const auto& Presentation = ClientBatteryPresentation.bInitialized
        && (!CircuitState.bInitialized || ClientBatteryPresentation.Tier != CircuitState.Tier)
        ? ClientBatteryPresentation : CircuitState;
    const bool bTransition = Presentation.bInitialized && Presentation.TransitionServerTime >= 0. && State;
    const double Elapsed = bTransition ? State->GetSynchronizedServerTimeSeconds() - Presentation.TransitionServerTime : 0.;
    const bool bPowered = Presentation.Tier != EJTSBMLightingTier::Off;
    const bool bStarting = Presentation.PreviousTier == EJTSBMLightingTier::Off;
    bool bInProgress = false;
    const auto FadeIn = [Elapsed, &bInProgress](float Delay, float Rise)
    {
        if (Elapsed >= Delay + Rise) return 1.f;
        bInProgress = true;
        if (Elapsed <= Delay) return 0.f;
        return FMath::SmoothStep(0.f, 1.f, float((Elapsed - Delay) / Rise));
    };

    const FVector2f Target = GetBrightness(Presentation.Tier);
    const FVector2f Previous = GetBrightness(Presentation.PreviousTier);
    const float TierBlend = bPowered && bTransition && !bStarting ? FadeIn(0.f, .35f) : 1.f;
    for (const auto& Bank : MainBanks)
    {
        FVector2f Output = Target;
        if (bPowered && bTransition)
            Output = bStarting ? Target * FadeIn(Bank.StartupDelay, MainRiseSeconds) : FMath::Lerp(Previous, Target, TierBlend);
        ApplyBank(Bank, Output.X, Output.Y);
    }
    const float Backup = bPowered ? 0.f : (bTransition ? FadeIn(BlackoutSeconds, EmergencyRiseSeconds) : 1.f);
    ApplyBank(EmergencyBank, Backup * EmergencyBrightness, Backup * EmergencyBrightness);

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
