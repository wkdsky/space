// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Core/JTSGameState.h"
#include "space/World/JTSNoctisInteraction.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "space/UI/JTSCommunicatorScreen.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Systems/JTSCoordinateSettings.h"

bool AJTSGameState::HasNavigationCoordinate(FName Id) const
{
	return !Id.IsNone() && GetDefault<UJTSCoordinateSettings>()->CoordinateGatedPlanetIds.Contains(Id)
		&& !DebugChartHidden.Contains(Id) && (DebugChartShown.Contains(Id) || LoadedCoordinateIds.Contains(Id));
}

void AJTSGameState::SetDebugNavigationCoordinate(FName Id, bool bShow)
{
#if !UE_BUILD_SHIPPING
	if (!HasAuthority()) return;
	if (Id.IsNone())
	{
		DebugChartShown.Reset();
		DebugChartHidden.Reset();
	}
	else
	{
		if (!GetDefault<UJTSCoordinateSettings>()->CoordinateGatedPlanetIds.Contains(Id)) return;
		DebugChartShown.Remove(Id);
		DebugChartHidden.Remove(Id);
		if (LoadedCoordinateIds.Contains(Id) != bShow)
			(bShow ? DebugChartShown : DebugChartHidden).Add(Id);
	}
	ForceNetUpdate();
#endif
}

void AJTSGameState::SetLaunchDeadline(double Value)
{
	if (HasAuthority()) { LaunchDeadline=Value; ForceNetUpdate(); }
}

#include "Engine/World.h"
#include "Net/UnrealNetwork.h"

AJTSGameState::AJTSGameState()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	Discovery=CreateDefaultSubobject<UJTSDiscoveryComponent>(TEXT("Discovery"));
}

EJTSGameplayPhase AJTSGameState::GetGameplayPhase() const { return GameplayPhase; }

float AJTSGameState::GetEarthCollectionRemainingTime() const
{
	if (GameplayPhase != EJTSGameplayPhase::EarthCollection)
	{
		return 0.0f;
	}
	if (EarthCollectionEndTimeSeconds <= 0.0)
	{
		return FMath::Max(0.0f, EarthCollectionRemainingTime);
	}
	return FMath::Max(0.0f, static_cast<float>(EarthCollectionEndTimeSeconds - GetSynchronizedServerTimeSeconds()));
}

bool AJTSGameState::IsEarthCollectionActive() const { return GameplayPhase == EJTSGameplayPhase::EarthCollection; }
bool AJTSGameState::IsWaitingToStart() const { return GameplayPhase == EJTSGameplayPhase::WaitingToStart; }
bool AJTSGameState::IsEarthCollectionFinished() const { return GameplayPhase == EJTSGameplayPhase::EarthCollectionFinished; }
bool AJTSGameState::IsLaunching() const { return GameplayPhase == EJTSGameplayPhase::Launching; }
bool AJTSGameState::IsEarthCaptureFailure() const { return GameplayPhase == EJTSGameplayPhase::EarthCaptureFailure; }
bool AJTSGameState::IsMoonArrivalSuccess() const { return GameplayPhase == EJTSGameplayPhase::MoonArrivalSuccess; }
bool AJTSGameState::IsMoonExploration() const { return GameplayPhase == EJTSGameplayPhase::MoonExploration; }
bool AJTSGameState::IsSpaceFlight() const { return GameplayPhase == EJTSGameplayPhase::SpaceFlight; }
bool AJTSGameState::IsSuccessfulOutcome() const { return IsMoonArrivalSuccess(); }
EJTSFailureReason AJTSGameState::GetFailureReason() const { return FailureReason; }

double AJTSGameState::GetSynchronizedServerTimeSeconds() const { return GetServerWorldTimeSeconds(); }

void AJTSGameState::PublishSolarHeat(EJTSSolarBand Band, double ServerTime, const FVector& HitPoint, bool bRestored)
{
	if (!HasAuthority() || SolarHeat.IsTerminal() || SolarHeat.Band == Band) return;
	const FJTSSolarHeatState Previous = SolarHeat;
	SolarHeat.Band = Band;
	SolarHeat.ServerTime = ServerTime;
	SolarHeat.HitPoint = HitPoint;
	SolarHeat.bRestored = bRestored;
	ForceNetUpdate();
	OnRep_SolarHeat(Previous);
}

void AJTSGameState::OnRep_SolarHeat(const FJTSSolarHeatState& Previous)
{
	if (GetNetMode() != NM_DedicatedServer && Previous.Band == EJTSSolarBand::Safe
		&& (SolarHeat.Band == EJTSSolarBand::Warning || SolarHeat.Band == EJTSSolarBand::Scorch))
	{
		if (USoundBase* Tone = GetDefault<UJTSCommunicatorArchive>()->HoverSound.LoadSynchronous())
			UGameplayStatics::PlaySound2D(this, Tone);
	}
}

void AJTSGameState::SetGameplayPhase(EJTSGameplayPhase NewGameplayPhase)
{
	if (!HasAuthority() || (SolarHeat.IsTerminal() && NewGameplayPhase != EJTSGameplayPhase::SolarMelt))
	{
		return;
	}
	const bool bChanged = GameplayPhase != NewGameplayPhase;
	GameplayPhase = NewGameplayPhase;
	if (GameplayPhase != EJTSGameplayPhase::WaitingToStart)
	{
		bAcceptingNewPlayers = false;
	}
	if (GameplayPhase == EJTSGameplayPhase::EarthCollection)
	{
		RefreshCachedRemainingTime();
	}
	else
	{
		EarthCollectionEndTimeSeconds = 0.0;
		SetEarthCollectionRemainingTime(0.0f);
	}
	if (bChanged)
	{
		OnRep_GameplayPhase();
	}
}

void AJTSGameState::SetAcceptingNewPlayers(bool bNewAcceptingNewPlayers)
{
	if (HasAuthority() && bAcceptingNewPlayers != bNewAcceptingNewPlayers)
	{
		bAcceptingNewPlayers = bNewAcceptingNewPlayers;
		OnRep_ExpeditionState();
	}
}

void AJTSGameState::SetFailureReason(EJTSFailureReason NewFailureReason)
{
	if (HasAuthority())
	{
		FailureReason = NewFailureReason;
		OnRep_GameplayPhase();
	}
}

void AJTSGameState::SetEarthCollectionEndTime(double NewEndTimeSeconds)
{
	if (HasAuthority())
	{
		EarthCollectionEndTimeSeconds = FMath::Max(0.0, NewEndTimeSeconds);
		RefreshCachedRemainingTime();
		OnRep_EarthCollectionDeadline();
	}
}

void AJTSGameState::SetEarthCollectionRemainingTime(float NewRemainingTime)
{
	if (!HasAuthority())
	{
		return;
	}
	const float ClampedRemainingTime = GameplayPhase == EJTSGameplayPhase::EarthCollection ? FMath::Max(0.0f, NewRemainingTime) : 0.0f;
	if (!FMath::IsNearlyEqual(EarthCollectionRemainingTime, ClampedRemainingTime))
	{
		EarthCollectionRemainingTime = ClampedRemainingTime;
		OnEarthCollectionTimeChanged.Broadcast(EarthCollectionRemainingTime);
	}
}

void AJTSGameState::SetEarthLaunchFuelRequirement(float NewRequirement)
{
	if (HasAuthority())
	{
		EarthLaunchFuelRequirement = FMath::Max(0.0f, NewRequirement);
		OnRep_ExpeditionState();
	}
}

void AJTSGameState::SetActiveSpacecraft(AJTSSpacecraftActor* NewSpacecraft)
{
	if (HasAuthority())
	{
		ActiveSpacecraft = NewSpacecraft;
		OnRep_ExpeditionState();
	}
}

void AJTSGameState::SetCurrentPlanetId(const FString& NewPlanetId)
{
	if (HasAuthority())
	{
		CurrentPlanetId = NewPlanetId;
		OnRep_ExpeditionState();
	}
}

void AJTSGameState::SetExpeditionId(const FString& NewExpeditionId)
{
	if (HasAuthority())
	{
		ExpeditionId = NewExpeditionId;
		OnRep_ExpeditionState();
	}
}

void AJTSGameState::SetImportantItems(const TArray<FName>& ItemIds)
{
	if (!HasAuthority()) return;
	ImportantItemIds = ItemIds;
	ForceNetUpdate();
	OnRep_ExpeditionState();
}

void AJTSGameState::RefreshCachedRemainingTime()
{
	if (GameplayPhase != EJTSGameplayPhase::EarthCollection || EarthCollectionEndTimeSeconds <= 0.0)
	{
		SetEarthCollectionRemainingTime(0.0f);
		return;
	}
	SetEarthCollectionRemainingTime(FMath::Max(0.0f, static_cast<float>(EarthCollectionEndTimeSeconds - GetSynchronizedServerTimeSeconds())));
}

void AJTSGameState::SetCredentialTracking(const FJTSCredentialTracking& Tracking)
{
	if (!HasAuthority() || CredentialTracking==Tracking) return;
	CredentialTracking=Tracking;
	ForceNetUpdate();
}

void AJTSGameState::OnRep_GameplayPhase() { OnGameplayPhaseChanged.Broadcast(GameplayPhase); }
void AJTSGameState::OnRep_EarthCollectionDeadline() { OnEarthCollectionTimeChanged.Broadcast(GetEarthCollectionRemainingTime()); }
void AJTSGameState::OnRep_Noctis()
{
	AJTSNoctisInteraction::RefreshPickups(this);
	OnExpeditionStateChanged.Broadcast();
}

void AJTSGameState::OnRep_ExpeditionState() { OnExpeditionStateChanged.Broadcast(); }

FJTSBMBatteryState AJTSGameState::GetMarsBMBattery() const
{
	FJTSBMBatteryState Battery = MarsBMBattery.Battery;
	if (Battery.bPowered)
	{
		const double Elapsed = FMath::Max(0., GetSynchronizedServerTimeSeconds() - MarsBMBattery.ServerTime);
		Battery.ConsumeFuel(float(Elapsed));
	}
	return Battery;
}

void AJTSGameState::PublishMarsBMBattery(const FJTSBMBatteryState& Battery)
{
	if (!HasAuthority()) return;
	MarsBMBattery.Battery = Battery;
	MarsBMBattery.ServerTime = GetSynchronizedServerTimeSeconds();
	ForceNetUpdate();
	OnRep_MarsBMBattery();
}

void AJTSGameState::OnRep_MarsBMBattery() { OnMarsBMBatteryChanged.Broadcast(); }

void AJTSGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSGameState, SolarHeat);
	DOREPLIFETIME(AJTSGameState, GameplayPhase);
	DOREPLIFETIME(AJTSGameState, LaunchDeadline);
	DOREPLIFETIME(AJTSGameState, bAcceptingNewPlayers);
	DOREPLIFETIME(AJTSGameState, FailureReason);
	DOREPLIFETIME(AJTSGameState, EarthCollectionEndTimeSeconds);
	DOREPLIFETIME(AJTSGameState, EarthCollectionRemainingTime);
	DOREPLIFETIME(AJTSGameState, EarthLaunchFuelRequirement);
	DOREPLIFETIME(AJTSGameState, ActiveSpacecraft);
	DOREPLIFETIME(AJTSGameState, CurrentPlanetId);
	DOREPLIFETIME(AJTSGameState, ExpeditionId);
	DOREPLIFETIME(AJTSGameState, ImportantItemIds);
	DOREPLIFETIME(AJTSGameState, LoadedCoordinateIds);
	DOREPLIFETIME(AJTSGameState, DebugChartShown);
	DOREPLIFETIME(AJTSGameState, DebugChartHidden);
	DOREPLIFETIME(AJTSGameState, Noctis);
	DOREPLIFETIME(AJTSGameState, FacilityFlagIds);
	DOREPLIFETIME(AJTSGameState, MarsBMBattery);
	DOREPLIFETIME(AJTSGameState, CredentialTracking);
	DOREPLIFETIME(AJTSGameState, BlockedEntranceIds);
	DOREPLIFETIME(AJTSGameState, DefeatedEncounterIds);
}
