#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "TimerManager.h"
#include "JTSMarsUndergroundVisuals.generated.h"

class AJTSGameState;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UPointLightComponent;
class UStaticMeshComponent;

// Purpose: make underground routes readable in darkness.
// Responsibility: present a level-configured door label and the current access signal.
// Dependency: AJTSGameState facility flags; the actor never changes expedition progress.
UCLASS()
class SPACE_API AJTSDoorNeonSign : public AActor
{
	GENERATED_BODY()

public:
	AJTSDoorNeonSign();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sign") TObjectPtr<UStaticMeshComponent> Frame;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sign") TObjectPtr<UInstancedStaticMeshComponent> Neon;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sign") TObjectPtr<UInstancedStaticMeshComponent> Glyph;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Sign") TObjectPtr<UPointLightComponent> WallWash;
	UPROPERTY(EditAnywhere, Category = "Sign") FName ClearedFlag;
	/** One flag per Neon instance, in instance order. An empty array uses ClearedFlag for the whole sign. */
	UPROPERTY(EditAnywhere, Category = "Sign") TArray<FName> ClearedFlags;
	UPROPERTY(EditAnywhere, Category = "Sign") TObjectPtr<UMaterialInterface> LockedMaterial;
	UPROPERTY(EditAnywhere, Category = "Sign") TObjectPtr<UMaterialInterface> ClearedMaterial;
	UPROPERTY(EditAnywhere, Category = "Sign") FLinearColor LockedColor = FLinearColor(1.f, .025f, .04f);
	UPROPERTY(EditAnywhere, Category = "Sign") FLinearColor ClearedColor = FLinearColor(.045f, 1.f, .19f);

	const UStaticMeshComponent* GetNeonSlot(int32 Index) const;
	const UPointLightComponent* GetWallWashSlot(int32 Index) const;

protected:
	void BeginPlay() override;
	void EndPlay(EEndPlayReason::Type Reason) override;

private:
	void CreateSignalSlots();
	void BindGameState(AGameStateBase* State);
	UFUNCTION() void RefreshSignal();
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> SlotMeshes;
	UPROPERTY(Transient) TArray<TObjectPtr<UPointLightComponent>> SlotWashes;
	TWeakObjectPtr<AJTSGameState> GameState;
};

// Purpose: identify a distant control room using only a compact local light.
// Responsibility: pulse red until the terminal restarts, then hold green.
// Dependency: the replicated facility flags and synchronized server clock.
UCLASS()
class SPACE_API AJTSControlBeaconLight : public AActor
{
	GENERATED_BODY()

public:
	AJTSControlBeaconLight();

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Beacon") TObjectPtr<UStaticMeshComponent> Lens;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Beacon") TObjectPtr<UPointLightComponent> LocalLight;
	UPROPERTY(EditAnywhere, Category = "Beacon") FName RestartedFlag;
	UPROPERTY(EditAnywhere, Category = "Beacon") TObjectPtr<UMaterialInterface> OfflineMaterial;
	UPROPERTY(EditAnywhere, Category = "Beacon") TObjectPtr<UMaterialInterface> DimMaterial;
	UPROPERTY(EditAnywhere, Category = "Beacon") TObjectPtr<UMaterialInterface> OnlineMaterial;
	UPROPERTY(EditAnywhere, Category = "Beacon") FLinearColor OfflineColor = FLinearColor(1.f, .02f, .035f);
	UPROPERTY(EditAnywhere, Category = "Beacon") FLinearColor OnlineColor = FLinearColor(.045f, 1.f, .19f);
	UPROPERTY(EditAnywhere, Category = "Beacon", meta = (ClampMin = "0")) float LitIntensity = 65.f;
	UPROPERTY(EditAnywhere, Category = "Beacon", meta = (ClampMin = "0.2")) float PulsePeriod = 1.25f;
	UPROPERTY(EditAnywhere, Category = "Beacon") float PulseOffset = 0.f;

protected:
	void BeginPlay() override;
	void EndPlay(EEndPlayReason::Type Reason) override;

private:
	void BindGameState(AGameStateBase* State);
	UFUNCTION() void RefreshSignal();
	TWeakObjectPtr<AJTSGameState> GameState;
	FTimerHandle PulseTimer;
};

// Purpose: let players glimpse the room during brief electrical faults.
// Responsibility: schedule bursts on the server and render matching pulses locally.
// Dependency: GameState server time and a replicated burst window.
UCLASS()
class SPACE_API AJTSFaultyFlickerLight : public AActor
{
	GENERATED_BODY()

public:
	AJTSFaultyFlickerLight();
	void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Flicker") TObjectPtr<UPointLightComponent> FlashLight;
	UPROPERTY(EditAnywhere, Category = "Flicker") FFloatInterval IdleSeconds = FFloatInterval(3.5f, 8.5f);
	UPROPERTY(EditAnywhere, Category = "Flicker") FFloatInterval BurstSeconds = FFloatInterval(.15f, .4f);

protected:
	void BeginPlay() override;
	void EndPlay(EEndPlayReason::Type Reason) override;

private:
	double GetSignalTime() const;
	void StartBurst();
	void ScheduleBurst(float Delay = 0.f);
	UFUNCTION() void RefreshPulse();

	// X and Y are the server timestamps for the start and end of the same burst.
	UPROPERTY(ReplicatedUsing = RefreshPulse) FVector2D BurstWindow = FVector2D::ZeroVector;
	FTimerHandle BurstTimer;
	FTimerHandle PulseTimer;
};
