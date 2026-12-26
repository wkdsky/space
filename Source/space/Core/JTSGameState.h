// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "space/Core/JTSExpeditionTypes.h"

#include "JTSGameState.generated.h"

class AJTSSpacecraftActor;
class UJTSDiscoveryComponent;

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnJTSGameplayPhaseChanged, EJTSGameplayPhase, NewGameplayPhase);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnJTSEarthCollectionTimeChanged, float, RemainingTime);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnJTSExpeditionStateChanged);
DECLARE_DYNAMIC_MULTICAST_DELEGATE(FOnJTSBMBatteryChanged);

USTRUCT()
struct FJTSBMBatterySample
{
	GENERATED_BODY()
	UPROPERTY() FJTSBMBatteryState Battery;
	UPROPERTY() double ServerTime = 0.;
};

UENUM(BlueprintType)
enum class EJTSCredentialLocation : uint8 { OnShip, Carried, Dropped, Terminal, Locker };

USTRUCT(BlueprintType)
struct FJTSCredentialTracking
{
	GENERATED_BODY()
	UPROPERTY(BlueprintReadOnly) EJTSCredentialLocation Location=EJTSCredentialLocation::OnShip;
	UPROPERTY(BlueprintReadOnly) FVector Position=FVector::ZeroVector;
	UPROPERTY(BlueprintReadOnly) FString Label;

	bool operator==(const FJTSCredentialTracking& Other) const
	{
		return Location==Other.Location && Position.Equals(Other.Position,10.) && Label==Other.Label;
	}
};

/** Globally replicated game state. GameMode is the only writer during a live session. */
UCLASS()
class SPACE_API AJTSGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AJTSGameState();
	UFUNCTION(BlueprintPure, Category="Discovery") UJTSDiscoveryComponent* GetDiscoveryComponent() const { return Discovery; }
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Discovery") TObjectPtr<UJTSDiscoveryComponent> Discovery;

	UFUNCTION(BlueprintPure, Category = "Gameplay")
	EJTSGameplayPhase GetGameplayPhase() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Earth Collection")
	float GetEarthCollectionRemainingTime() const;

	/** Server-configured launch fuel target replicated for every Earth HUD. */
	UFUNCTION(BlueprintPure, Category = "Gameplay|Earth Collection")
	float GetEarthLaunchFuelRequirement() const { return EarthLaunchFuelRequirement; }

	UFUNCTION(BlueprintPure, Category = "Gameplay|Earth Collection")
	bool IsEarthCollectionActive() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay")
	bool IsWaitingToStart() const;
	UFUNCTION(BlueprintPure) double GetLaunchDeadline() const { return LaunchDeadline; }
	const FJTSSolarHeatState& GetSolarHeat() const { return SolarHeat; }
	void PublishSolarHeat(EJTSSolarBand Band, double ServerTime, const FVector& HitPoint = FVector::ZeroVector, bool bRestored = false);
	void SetLaunchDeadline(double Value);

	/** Replicated lobby admission state. A closed lobby remains visible to its current players. */
	UFUNCTION(BlueprintPure, Category = "Multiplayer")
	bool IsAcceptingNewPlayers() const { return bAcceptingNewPlayers; }

	UFUNCTION(BlueprintPure, Category = "Gameplay|Earth Collection")
	bool IsEarthCollectionFinished() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Launch")
	bool IsLaunching() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Outcome")
	bool IsEarthCaptureFailure() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Outcome")
	bool IsMoonArrivalSuccess() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Moon")
	bool IsMoonExploration() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Flight")
	bool IsSpaceFlight() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Outcome")
	bool IsSuccessfulOutcome() const;

	UFUNCTION(BlueprintPure, Category = "Gameplay|Outcome")
	EJTSFailureReason GetFailureReason() const;

	UFUNCTION(BlueprintPure, Category = "Expedition")
	AJTSSpacecraftActor* GetActiveSpacecraft() const { return ActiveSpacecraft; }

	UFUNCTION(BlueprintPure, Category = "Expedition")
	FString GetCurrentPlanetId() const { return CurrentPlanetId; }

	UFUNCTION(BlueprintPure, Category = "Expedition")
	FString GetExpeditionId() const { return ExpeditionId; }

	/** Uses replicated server time on clients, avoiding a local timer as source of truth. */
	UFUNCTION(BlueprintPure, Category = "Gameplay")
	double GetSynchronizedServerTimeSeconds() const;

	/** Server-only mutation entry points used by the gameplay GameModes and surface controller. */
	void SetGameplayPhase(EJTSGameplayPhase NewGameplayPhase);
	void SetAcceptingNewPlayers(bool bNewAcceptingNewPlayers);
	void SetFailureReason(EJTSFailureReason NewFailureReason);
	void SetEarthCollectionEndTime(double NewEndTimeSeconds);
	void SetEarthCollectionRemainingTime(float NewRemainingTime);
	void SetEarthLaunchFuelRequirement(float NewRequirement);
	void SetActiveSpacecraft(AJTSSpacecraftActor* NewSpacecraft);
	void SetCurrentPlanetId(const FString& NewPlanetId);
	void SetExpeditionId(const FString& NewExpeditionId);
	UFUNCTION(BlueprintPure, Category="Expedition") bool HasImportantItem(FName ItemId) const { return !ItemId.IsNone() && ImportantItemIds.Contains(ItemId); }
	void SetImportantItems(const TArray<FName>& ItemIds);
	void SetCredentialTracking(const FJTSCredentialTracking& Tracking);
	const FJTSCredentialTracking& GetCredentialTracking() const { return CredentialTracking; }
	UPROPERTY(ReplicatedUsing=OnRep_ExpeditionState, BlueprintReadOnly) TArray<FName> LoadedCoordinateIds;
	// Chart simulation is shared for this world only. Never modify credentials or the expedition save.
	bool HasNavigationCoordinate(FName Id) const;
	bool HasDebugNavigationOverrides() const { return !DebugChartShown.IsEmpty() || !DebugChartHidden.IsEmpty(); }
	void SetDebugNavigationCoordinate(FName Id, bool bShow);
private:
	UPROPERTY(Transient, Replicated) TArray<FName> DebugChartShown;
	UPROPERTY(Transient, Replicated) TArray<FName> DebugChartHidden;
public:
	UPROPERTY(ReplicatedUsing=OnRep_Noctis, BlueprintReadOnly) FJTSNoctisProgress Noctis;
	UFUNCTION() void OnRep_Noctis();
	UPROPERTY(ReplicatedUsing=OnRep_ExpeditionState, BlueprintReadOnly) TArray<FName> FacilityFlagIds;
	UPROPERTY(ReplicatedUsing=OnRep_ExpeditionState, BlueprintReadOnly) TArray<FName> BlockedEntranceIds;
	UPROPERTY(ReplicatedUsing=OnRep_ExpeditionState, BlueprintReadOnly) TArray<FName> DefeatedEncounterIds;

	UFUNCTION(BlueprintPure, Category="Mars|BM") FJTSBMBatteryState GetMarsBMBattery() const;
	EJTSBMLightingTier GetMarsBMLightingTier() const { return MarsBMBattery.Battery.LightingTier(); }
	UPROPERTY(BlueprintAssignable, Category="Mars|BM") FOnJTSBMBatteryChanged OnMarsBMBatteryChanged;
	void PublishMarsBMBattery(const FJTSBMBatteryState& Battery);

	UPROPERTY(BlueprintAssignable, Category = "Gameplay")
	FOnJTSGameplayPhaseChanged OnGameplayPhaseChanged;

	UPROPERTY(BlueprintAssignable, Category = "Gameplay|Earth Collection")
	FOnJTSEarthCollectionTimeChanged OnEarthCollectionTimeChanged;

	UPROPERTY(BlueprintAssignable, Category = "Expedition")
	FOnJTSExpeditionStateChanged OnExpeditionStateChanged;

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

private:
	UPROPERTY(ReplicatedUsing=OnRep_SolarHeat) FJTSSolarHeatState SolarHeat;
	UFUNCTION() void OnRep_SolarHeat(const FJTSSolarHeatState& Previous);
	UPROPERTY(ReplicatedUsing=OnRep_MarsBMBattery) FJTSBMBatterySample MarsBMBattery;
	UFUNCTION() void OnRep_MarsBMBattery();
	UPROPERTY(Replicated) FJTSCredentialTracking CredentialTracking;
	UPROPERTY(ReplicatedUsing=OnRep_ExpeditionState) TArray<FName> ImportantItemIds;
	UPROPERTY(Replicated) double LaunchDeadline = 0;
	void RefreshCachedRemainingTime();

	UFUNCTION()
	void OnRep_GameplayPhase();

	UFUNCTION()
	void OnRep_EarthCollectionDeadline();

	UFUNCTION()
	void OnRep_ExpeditionState();

	UPROPERTY(ReplicatedUsing = OnRep_GameplayPhase, VisibleInstanceOnly, BlueprintReadOnly, Category = "Gameplay", meta = (AllowPrivateAccess = "true"))
	EJTSGameplayPhase GameplayPhase = EJTSGameplayPhase::WaitingToStart;

	UPROPERTY(ReplicatedUsing = OnRep_ExpeditionState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Multiplayer", meta = (AllowPrivateAccess = "true"))
	bool bAcceptingNewPlayers = true;

	UPROPERTY(ReplicatedUsing = OnRep_GameplayPhase, VisibleInstanceOnly, BlueprintReadOnly, Category = "Gameplay|Outcome", meta = (AllowPrivateAccess = "true"))
	EJTSFailureReason FailureReason = EJTSFailureReason::None;

	UPROPERTY(ReplicatedUsing = OnRep_EarthCollectionDeadline, VisibleInstanceOnly, BlueprintReadOnly, Category = "Gameplay|Earth Collection", meta = (AllowPrivateAccess = "true"))
	double EarthCollectionEndTimeSeconds = 0.0;

	UPROPERTY(ReplicatedUsing = OnRep_EarthCollectionDeadline, VisibleInstanceOnly, BlueprintReadOnly, Category = "Gameplay|Earth Collection", meta = (AllowPrivateAccess = "true"))
	float EarthCollectionRemainingTime = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_ExpeditionState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Gameplay|Earth Collection", meta = (AllowPrivateAccess = "true"))
	float EarthLaunchFuelRequirement = 0.0f;

	UPROPERTY(ReplicatedUsing = OnRep_ExpeditionState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Expedition", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSSpacecraftActor> ActiveSpacecraft;

	UPROPERTY(ReplicatedUsing = OnRep_ExpeditionState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Expedition", meta = (AllowPrivateAccess = "true"))
	FString CurrentPlanetId;

	UPROPERTY(ReplicatedUsing = OnRep_ExpeditionState, VisibleInstanceOnly, BlueprintReadOnly, Category = "Expedition", meta = (AllowPrivateAccess = "true"))
	FString ExpeditionId;
};
