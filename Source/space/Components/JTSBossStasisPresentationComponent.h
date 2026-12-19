#pragma once

#include "CoreMinimal.h"
#include "Components/StaticMeshComponent.h"
#include "space/Components/JTSBossCombatComponent.h"
#include "JTSBossStasisPresentationComponent.generated.h"

class UNiagaraSystem;
class UNiagaraComponent;
class UPointLightComponent;
struct FJTSStasisHazard;
struct FJTSStasisCrystal;

/** Optional socket-mounted collar. Visuals follow the owning boss's replicated action. */
UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class SPACE_API UJTSBossStasisPresentationComponent : public UStaticMeshComponent
{
	GENERATED_BODY()
public:
	UJTSBossStasisPresentationComponent();
	void Refresh(bool bPresent, EJTSBossAction Action);
	void UpdateDeath();
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UAnimSequence> LeftClawSwipe;
	void HandOffCollar();
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<class USoundBase> UnlatchCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<USoundBase> LandingCue;
	void ShowCracks(const TArray<FJTSStasisHazard>& Hazards);
	void ShowShellHit(FVector Offset, FVector Direction, double Start);
	void ShowHatch(FName Socket);
	void ShowPulse(FVector Ground, float Radius, bool bCleanse);
	void ShowCrystals(const TArray<FJTSStasisCrystal>& Crystals);
	void ShowDeflection(FVector Contact, FVector Normal);
	void ShowSlingSweep(FVector Landing);

	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UStaticMesh> ProjectionMesh;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UMaterialInterface> EffectMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TMap<EJTSBossAction, TObjectPtr<class USoundBase>> Cues;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<USoundBase> CleanseCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<USoundBase> ExplosionCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> ChainLiftCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> ChainDropCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> RightSweepCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> DeflectCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> CrossLeftCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> CrossRightCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> SlingLandCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> SlingBreakCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> StrainCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Foley") TObjectPtr<USoundBase> AlternateStepCue;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TArray<FName> ChainTips;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UStaticMesh> CrystalMesh;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TArray<FName> AntennaBones;

	UPROPERTY(EditDefaultsOnly, Category="Stasis") FName CollarSocket;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") FRotator SocketCorrection = FRotator::ZeroRotator;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UStaticMesh> MistMesh;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UMaterialInterface> MistMaterial;
	UPROPERTY(EditDefaultsOnly, Category="Stasis") TArray<FTransform> MistLayers;

	UPROPERTY(EditDefaultsOnly, Category="Stasis") TObjectPtr<UMaterialInterface> ShellOcclusion;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Impact") TObjectPtr<UNiagaraSystem> PillarImpact;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Impact") TObjectPtr<UNiagaraSystem> HeadDizzyStars;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Impact") TObjectPtr<UNiagaraSystem> SeamDischarge;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Impact") FName HeadBone;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Impact") float StarHeight = 140.f;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TObjectPtr<UNiagaraSystem> PressureLeaks;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TObjectPtr<UNiagaraSystem> Inflow;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TObjectPtr<UNiagaraSystem> ShatterBurst;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TObjectPtr<UNiagaraSystem> RimeFront;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TObjectPtr<UNiagaraSystem> RimeAfterglow;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TObjectPtr<UNiagaraSystem> ChainEnergizedArc;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Molt") TArray<FName> ArcBones;

	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> ChainWhipRibbon;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> ChainScrapeSparks;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> PillarDeflectSparks;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> WhipImpact;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> ElectricCrack;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> CryoBlastBurst;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> CrossLightningWave;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> CrystalTrail;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> ToxicSporeFog;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> MiteCleansePulse;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> BroodHatchPop;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> AnchorBeam;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> CrystalImpact;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> CryoGroundSurge;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UNiagaraSystem> WhipCharge;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> SweepScan;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> IonPath;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> FrostFront;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> LandingReticle;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> PlasmaRift;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> ImpactBasin;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> WaveScorch;
	UPROPERTY(EditDefaultsOnly, Category="Stasis|Skills") TObjectPtr<UMaterialInterface> CleanseFront;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
	void StartDeath();
	bool bHandedOff = false;
	bool bUnlatched = false;
	bool bImpacted = false;
	TWeakObjectPtr<UStaticMeshComponent> RimShadow;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Smoke;
	void PresentStagger();
	void PresentMolt();
	void UpdateStagger();
	void UpdateShellHit(float Time);
	float BodyScale = 1;
	float ShellHitTime = -1;
	FVector ShellDirection = FVector::ZeroVector;
	void UpdateMolt();
	void SetChainsLive(bool bLive);
	void ResetTransition();
	UNiagaraComponent* PlayParticles(UNiagaraSystem* System, FVector Point, FQuat Rotation, float Age = 0);
	void Flash(FVector Point, FLinearColor Color, float Radius, float Intensity);
	TArray<TWeakObjectPtr<UNiagaraComponent>> ActionParticles;
	TArray<TWeakObjectPtr<UNiagaraComponent>> ChainArcs;
	TWeakObjectPtr<UNiagaraComponent> Stars;
	TWeakObjectPtr<UNiagaraComponent> Vents;
	TWeakObjectPtr<UPointLightComponent> FlashLight;
	TWeakObjectPtr<class UDecalComponent> BodyShadow;
	void PresentAction(EJTSBossAction Action);
	void PresentPhaseTwo(EJTSBossAction Action);
	void PresentMelee(EJTSBossAction Action, const FJTSBossAttack& Attack);
	void UpdateWhips();
	void UpdateShards();
	void UpdateWaves();
	void StartWhips();
	void Trail(int32 Side, float Delay, float Lifetime);
	void GroundMark(UMaterialInterface* Surface, FVector Point, FQuat Frame, float Length, float Width,
		float Life, FLinearColor Hue = FLinearColor::White, float HalfArc = UE_PI, float Age = 0);
	UNiagaraComponent* Particles(UNiagaraSystem* System, FVector Point, FQuat Frame,
		FVector Scale = FVector::OneVector, FName Socket = NAME_None);
	UPointLightComponent* Glint(FVector Point, FLinearColor Hue, float Range, float Power, float Seconds);
	void StopFields();
	void ClearAirborne();
	void SetPhaseLight(float Intensity);
	void ClearCrystals();
	void ClearEffects();
	void PlayCue(USoundBase* Cue, const FVector& Point, float Volume, float Age = 0.f);
	void CueAt(float Remaining, USoundBase* Cue, FVector Point, float Volume);
	void ScheduleFootfalls(const FJTSBossAttack& Attack);
	UPROPERTY(Transient) TObjectPtr<class USoundAttenuation> FoleyAttenuation;
	UPROPERTY(Transient) TObjectPtr<class USoundConcurrency> FoleyConcurrency;
	FVector LastFootfall = FVector::ZeroVector;
	double LastCrystalImpact = -1;
	double NextPulseSound = 0;
	bool bDeflected[2] = {};
	TArray<TWeakObjectPtr<class UAudioComponent>> ActionSounds;
	enum class EEffect { Mist = 4, BodyContact = 11, RimContact, JawArc, ClawArc, Embers };
	UStaticMeshComponent* Effect(EEffect Mode, const FVector& Point, const FQuat& Rotation, const FVector& Size,
		const FLinearColor& Color, float Duration = 0);
	void Schedule(float Delay, TFunction<void()> Callback);
	TArray<FTimerHandle> ActionTimers;
	TArray<TWeakObjectPtr<USceneComponent>> Effects;
	TArray<TWeakObjectPtr<USceneComponent>> Cracks;
	TArray<TWeakObjectPtr<UNiagaraComponent>> Beams;
	TArray<TWeakObjectPtr<UPointLightComponent>> WaveLights;
	TArray<TWeakObjectPtr<USceneComponent>> RainEffects;
	TMap<FVector, TWeakObjectPtr<UNiagaraComponent>> Clouds;
	float NextScrape[2] = {};
	double NextDeflection = 0;
	float Scorched = 0;
	TArray<TWeakObjectPtr<UStaticMeshComponent>> Shards;
	FTimerHandle ShardTimer;
	FTimerHandle MotionTimer;
	double LastPresentation = -1;
	EJTSBossAction PresentedAction = EJTSBossAction::IdleDormant;
	UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> Mist;
};
