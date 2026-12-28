#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "JTSMarsEcoTypes.h"
#include "JTSMarsEcoPresentation.generated.h"

class AJTSMarsMixConsole;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UNiagaraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInterface;
class UStaticMesh;
class USoundBase;

UENUM(BlueprintType)
enum class EJTSEcoDisplay : uint8
{
	Powered, Emergency, Line, Panel, Screen, Badge, Stone, Sand, Joint, Door, Burnt, Spare,
	MainDevice, LabDevice, Lever, Hatch, Beam, SweepPoint, LockLamp, TubeLock
};

USTRUCT(BlueprintType)
struct FJTSEcoDisplayLink
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) TObjectPtr<AActor> Target;
	UPROPERTY(EditAnywhere) EJTSEcoDisplay Mode = EJTSEcoDisplay::Powered;
	UPROPERTY(EditAnywhere) int32 Index = 0;
	UPROPERTY(EditAnywhere) int32 Slot = -1;
	UPROPERTY(EditAnywhere) int32 Bit = 0;
	UPROPERTY(EditAnywhere) FTransform Offset;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Material;
	TWeakObjectPtr<UNiagaraComponent> ActiveArc;
	FTransform Rest;
	int32 Last = -1;
};

/** Scene bindings live on the hub instance. Only collision and transforms are needed on dedicated servers. */
UCLASS()
class SPACE_API UJTSMarsEcoPresentation : public UActorComponent
{
	GENERATED_BODY()
public:
	UPROPERTY(EditInstanceOnly) TArray<FJTSEcoDisplayLink> Links;
	UPROPERTY(EditAnywhere) TObjectPtr<UNiagaraSystem> Arc;
	UPROPERTY(EditAnywhere) TObjectPtr<UStaticMesh> DustGrain;
	UPROPERTY(EditAnywhere) TObjectPtr<UMaterialInterface> DustMaterial;
	UPROPERTY(EditAnywhere) TArray<TObjectPtr<USoundBase>> Sounds;
	void Select(int32 Tube, int32 Handle, int32 View, bool InBand);
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
	UFUNCTION() void Apply();
	UFUNCTION() void Cue(EJTSEcoCue Event, int32 Index, int32 Detail);
	UFUNCTION() void LocalCue(EJTSEcoCue Event, int32 Index, int32 Detail);
	struct FPanelSweep
	{
		double StartTime = 0;
		TWeakObjectPtr<UInstancedStaticMeshComponent> Dust;
	};
	TMap<int32,FPanelSweep> Sweeps;
	FTimerHandle SweepTimer;
	void StartSweep(int32 Index);
	void UpdateSweeps();
	void BindPlayer();
	UFUNCTION() void PawnChanged(APawn* Previous, APawn* Current);
	FTimerHandle BindTimer, ZoneTimer, ProbeFlash;
	UPROPERTY(Transient) TObjectPtr<class UAudioComponent> Beep;
	UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ProbeLamp;
	int32 Zone = -1;
	bool bInitialized = false;
};
