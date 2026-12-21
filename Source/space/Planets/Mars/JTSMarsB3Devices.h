#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/Planets/Mars/JTSB3VoronoiIce.h"
#include "JTSMarsB3Devices.generated.h"

class AJTSCharacter;
class AJTSB3HeatingValve;
class AJTSGameState;
class AGameStateBase;
class AJTSWorldPickupActor;
class AJTSPoolLadder;
class UBoxComponent;
class UMaterialInterface;
class UPointLightComponent;
class UProceduralMeshComponent;
class USoundBase;
class UStaticMeshComponent;

UENUM(BlueprintType)
enum class EJTSIceCellState : uint8 { Thick, Cracked, Broken, Thin };

// Purpose: Simulate a rectangular grid of breakable ice.
// Responsibility: Build local cell geometry and replicate server-owned ice state.
// Dependency: Box collision, cell meshes and the Mars perception subsystem.
UCLASS()
class SPACE_API AJTSIcePoolGrid : public AActor
{
    GENERATED_BODY()

public:
    AJTSIcePoolGrid();
    static constexpr int32 CellCount = 9 * 9; // Default layout, retained for existing callers.
    static constexpr float CellSize = 400.f;
    static const FName RestartingFlag;
    static const FName RestartedFlag;

    UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_Cells, BlueprintReadOnly, Category="Ice Pool", meta=(ClampMin="1", ClampMax="64")) int32 Cols = 9;
    UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_Cells, BlueprintReadOnly, Category="Ice Pool", meta=(ClampMin="1", ClampMax="64")) int32 Rows = 9;
    UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_Cells, BlueprintReadOnly, Category="Ice Pool") TArray<int32> PierCells;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ice Pool") TArray<int32> OutletCells;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ice Pool") TArray<FVector> SafePlatforms;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ice Pool", meta=(ClampMin="70")) float PoolDepth = 200;
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Ice Pool", meta=(ClampMin="0")) float HypothermiaDamagePerSecond = 1.8f;
    UPROPERTY(EditDefaultsOnly, Category="Ice Pool") TObjectPtr<UStaticMesh> CellMesh;
    UPROPERTY(EditDefaultsOnly, Category="Ice Pool") TArray<TObjectPtr<UMaterialInterface>> CellMaterials;
    UPROPERTY(EditDefaultsOnly, Category="Ice Pool") TObjectPtr<UStaticMesh> RippleMesh;
    UPROPERTY(EditDefaultsOnly, Category="Ice Pool") TObjectPtr<UMaterialInterface> RippleMaterial;
    UPROPERTY(EditDefaultsOnly, Category="Ice Pool") TObjectPtr<UMaterialInterface> ShadowMaterial;
    UPROPERTY(EditDefaultsOnly, Category="Ice Pool") TObjectPtr<USoundBase> WarningSound;
    UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_Cells, Category="Ice Pool|Voronoi") bool bVoronoi = false;
    UPROPERTY(EditAnywhere, ReplicatedUsing=OnRep_Cells, Category="Ice Pool|Voronoi") int32 VoronoiSeed = 20481;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi") TArray<TObjectPtr<UMaterialInterface>> VoronoiMaterials;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi") TArray<FVector2D> EscapeWells;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi", meta=(ClampMin="0")) float FootLoadPerSecond = 44.f;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi", meta=(ClampMin="0")) float SprintLoadPerSecond = 80.f;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi") TObjectPtr<USoundBase> ShatterSound;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi") TObjectPtr<USoundBase> JuvenileBeaconSound;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi") TObjectPtr<UStaticMesh> JuvenileRippleMesh;
    UPROPERTY(EditAnywhere, Category="Ice Pool|Voronoi") TObjectPtr<UMaterialInterface> JuvenileRippleMaterial;

    UFUNCTION(BlueprintPure, Category="Ice Pool") EJTSIceCellState GetCellState(int32 Index) const;
    UFUNCTION(BlueprintPure, Category="Ice Pool") FVector GetCellCenter(int32 Index) const;
    UFUNCTION(BlueprintPure, Category="Ice Pool") bool IsPier(int32 Index) const;
    int32 GetCellCount() const { return bVoronoi ? Voronoi.Floes.Num() : Cols * Rows; }
    int32 CellAt(const FVector& Point) const;
    float GetDurability(int32 Index) const;
    const UPrimitiveComponent* GetCellCollision(int32 Index) const;
    bool IsSubmergedAt(const FVector& Feet) const;
    bool NeedsPickupRecovery(const AJTSWorldPickupActor& Pickup) const;
    bool IsNearIce(const FVector& Point) const;
    bool IsRestarting() const;
    bool DamageCell(int32 Index, float Amount);
    bool StrikeIce(const FVector& Contact, AJTSCharacter* Source);
    void ApplyBlast(const FVector& Origin, float Radius);
    void SetCellWarning(int32 Index, bool bAdd);
    bool IsCellWarning(int32 Index) const;
    AJTSCharacter* FindRescueTarget(AJTSCharacter* Rescuer, const FVector& Station, int32 HoleIndex) const;
    bool CanRescue(const AJTSCharacter* Rescuer, const AJTSCharacter* Target, const FVector& Station, int32 HoleIndex) const;
    bool Rescue(AJTSCharacter& Target, const FVector& Near);
    bool ApplyPatrolBite(AJTSCharacter& Target, float Damage, AActor& Source);
    bool MoveToSurface(AJTSCharacter& Target, const FVector& Surface);
    bool ContainsTacticalLocation(const FVector& Point) const;
    bool ActivateCondenser(int32 Zone, AJTSCharacter& Operator);
    double GetCondenserAge(int32 Zone) const;
    UFUNCTION(NetMulticast, Unreliable) void MulticastAquaticCue(FVector_NetQuantize Location, bool bRam);
    void ReportJuvenileContact(AJTSCharacter& Player);
    bool HasJuvenileBeacon(const AJTSCharacter& Player) const;
    const TArray<TObjectPtr<AJTSCharacter>>& GetSubmergedPlayers() const { return SubmergedPlayers; }

protected:
    virtual void PostRegisterAllComponents() override;
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
    UPROPERTY(ReplicatedUsing=OnRep_Cells) TArray<EJTSIceCellState> CellStates;
    UPROPERTY(ReplicatedUsing=OnRep_Cells) TArray<uint8> PackedVoronoiStates;
    UPROPERTY(Replicated) TArray<double> CondenserTimes;
    UPROPERTY(Replicated) TArray<uint8> ReplicatedDurability;
    UPROPERTY(ReplicatedUsing=OnRep_Cells) TArray<uint8> WarningCounts;
    UPROPERTY(Replicated, BlueprintReadOnly, Category="Ice Pool", meta=(AllowPrivateAccess="true"))
    TArray<TObjectPtr<AJTSCharacter>> SubmergedPlayers;
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UBoxComponent>> CellCollisions;
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UStaticMeshComponent>> CellVisuals;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WarningRipples;
    UPROPERTY(Transient) TArray<TObjectPtr<UStaticMeshComponent>> WarningShadows;
    TArray<FTimerHandle> WarningTimers;
    TArray<float> Durability;
    TArray<float> BrokenSeconds;
    TMap<int32, TWeakObjectPtr<AJTSPoolLadder>> HoleStations;
    TMap<TWeakObjectPtr<AJTSWorldPickupActor>, double> CommunicatorSubmergedAt;
    TMap<TWeakObjectPtr<AJTSCharacter>, double> PatrolBiteReadyAt;
    FTimerHandle PoolTimer;
    double LastUpdate = 0;

    int32 BuiltCols = 0;
    int32 BuiltRows = 0;
    int32 BuiltVoronoiSeed = 0;
    bool bHasVoronoiSnapshot = false;
    FJTSB3VoronoiIce Voronoi;
    UPROPERTY(Transient, DuplicateTransient) TArray<TObjectPtr<UProceduralMeshComponent>> FloeMeshes;
    TArray<FJTSB3VoronoiIce::ECondition> DisplayedConditions;
    TMap<int32, double> SinkingFloes;
    TMap<TWeakObjectPtr<AJTSCharacter>, double> NextSprintStep;
    struct FJuvenileBeacon
    {
        double FirstContact = 0.0;
        double LastContact = 0.0;
        double NextCue = 0.0;
    };
    TMap<TWeakObjectPtr<AJTSCharacter>, FJuvenileBeacon> JuvenileBeacons;
    FTimerHandle SinkTimer;
    double NextLightCrackCue = 0.;
    double NextDeepCrackCue = 0.;
    double NextBreakCue = 0.;

    UFUNCTION() void OnRep_Cells();
    void RebuildCellGeometry();
    void InitializeCellState();
    FVector LocalCellCenter(int32 Index) const;
    void RefreshCell(int32 Index);
    void RefreshWarning(int32 Index);
    void ApplyCellDamage(int32 Index, float Amount);
    void SetDurability(int32 Index, float Value);
    void SetCellState(int32 Index, EJTSIceCellState State);
    void UpdatePool();
    void UpdatePickups(double Now);
    void BuildVoronoiGeometry();
    void KeepSwimmersBelowFloe(int32 Index);
    void RefreshVoronoiCell(int32 Index, bool bAnimate = true);
    void AnimateSinkingFloes();
    void PublishVoronoiChanges(const TArray<int32>& Changed);
    void UpdateVoronoiPool(double Now, float Seconds);
#if WITH_DEV_AUTOMATION_TESTS
    friend class FJTSMarsB3AuthorityTest;
#endif
    bool IsSafeRescuer(const AJTSCharacter& Character) const;
    bool FindSafeSurface(const FVector& Near, const AJTSCharacter* Target, FVector& Out) const;
};

/** A placed wall ladder or a temporary rescue interaction at one open ice cell. */
UCLASS()
class SPACE_API AJTSPoolLadder : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    AJTSPoolLadder();
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Rescue") TObjectPtr<UBoxComponent> Reach;
    UPROPERTY(EditInstanceOnly, Replicated, BlueprintReadOnly, Category="Rescue") TObjectPtr<AJTSIcePoolGrid> Pool;
    UPROPERTY(EditAnywhere, Category="Rescue") bool bUseFixedLanding = false;
    UPROPERTY(EditAnywhere, Category="Rescue") FVector FixedLanding = FVector::ZeroVector;
    UPROPERTY(EditAnywhere, Category="Rescue") float FirstRungHeight = -154.f;
    UPROPERTY(EditAnywhere, Category="Rescue", meta=(ClampMin="1")) float RungSpacing = 24.8f;
    UPROPERTY(EditAnywhere, Category="Rescue", meta=(ClampMin="1")) int32 RungCount = 10;
    void SetHole(AJTSIcePoolGrid* InPool, int32 Index);
    FVector GetInteractionWorldLocation(const FVector& Reference, const AJTSCharacter* Player = nullptr) const;
    double GetMountDistanceSquared(const AJTSCharacter& Player, bool bDescending) const;
    bool TryMount(AJTSCharacter& Player, bool bDescending) const;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual float GetInteractionHoldDuration_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionLabel_Implementation() const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld) override;
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
    struct FRescueHold
    {
        TWeakObjectPtr<AJTSCharacter> Target;
        double StartedAt;
    };
    UPROPERTY(Replicated) int32 HoleIndex = INDEX_NONE;
    TMap<TWeakObjectPtr<AJTSCharacter>, FRescueHold> HeldRescues;
    AJTSCharacter* GetTarget(AJTSCharacter* Rescuer) const;
};

UCLASS()
class SPACE_API AJTSFeederDevice : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    AJTSFeederDevice();
    static constexpr float AttractionRadius = 1000;
    static constexpr float ActiveSeconds = 20;
    static constexpr float CooldownSeconds = 30;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Feeder") TObjectPtr<UStaticMeshComponent> Mesh;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Feeder") TObjectPtr<UPointLightComponent> Light;
    UPROPERTY(EditInstanceOnly, Category="Feeder") TObjectPtr<AJTSIcePoolGrid> Pool;
    UPROPERTY(EditInstanceOnly, Category="Feeder", meta=(ClampMin="0", ClampMax="80")) int32 BaitCell = 0;

    bool IsActive() const;
    int32 GetBaitCell(const AJTSIcePoolGrid* InPool) const;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
    bool HasPower() const;
    void BindGameState(AGameStateBase* NewState);
    UFUNCTION() void RefreshPower();
    UPROPERTY(ReplicatedUsing=OnRep_Active) double ActiveUntil = 0;
    UPROPERTY(Replicated) double ReadyAt = 0;
    UFUNCTION() void OnRep_Active();
    FTimerHandle ActiveTimer;
    TWeakObjectPtr<AJTSGameState> GameState;
};

UCLASS()
class SPACE_API AJTSB3Bridge : public AActor, public IInteractable
{
    GENERATED_BODY()

public:
    AJTSB3Bridge();
    static constexpr float Width = 250;
    static const FName BridgeFlag;
    static const FName HeatingCompleteFlag;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Bridge") TObjectPtr<UBoxComponent> DeckCollision;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Bridge") TObjectPtr<UStaticMeshComponent> Deck;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Bridge") TObjectPtr<UStaticMeshComponent> FoldedDeck;
    UPROPERTY(EditAnywhere, Category="Bridge", meta=(ClampMin="100")) float Span = 400;
    UPROPERTY(EditInstanceOnly, Replicated, Category="Bridge") FName RequiredFlag;
    UPROPERTY(EditAnywhere, Category="Bridge|Automatic") bool bAutomatic = false;
    UPROPERTY(EditAnywhere, Category="Bridge|Automatic") TObjectPtr<UStaticMesh> SegmentMesh;
    UPROPERTY(EditInstanceOnly, Category="Bridge|Automatic") TArray<TObjectPtr<AJTSB3HeatingValve>> HeatingValves;
    UPROPERTY(EditInstanceOnly, Category="Bridge|Automatic") TObjectPtr<AActor> IslandIndicator;
    bool IsDeployed() const { return bDeployed; }
    bool IsDeploying() const { return bAutomatic && bDeployed && GetDeployRatio() < 1.; }
    double GetDeployRatio() const;
    UFUNCTION() void TryAutoDeploy();
    FVector GetInteractionWorldLocation(const FVector& Reference) const;
    virtual bool CanInteract_Implementation(APawn* Pawn) const override;
    virtual bool CanExecuteInteraction_Implementation(APawn* Pawn) const override;
    virtual FText GetInteractionPrompt_Implementation(APawn* Pawn) const override;
    virtual void Interact_Implementation(APawn* Pawn) override;

protected:
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(EEndPlayReason::Type Reason) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;

private:
    UPROPERTY(VisibleAnywhere, Category="Bridge") TObjectPtr<UBoxComponent> NearHandle;
    UPROPERTY(VisibleAnywhere, Category="Bridge") TObjectPtr<UBoxComponent> FarHandle;
    UPROPERTY(ReplicatedUsing=OnRep_Deployed) bool bDeployed = false;
    UPROPERTY(ReplicatedUsing=OnRep_Deployed) double DeployedAt = 0.;
    UPROPERTY(Transient) TObjectPtr<class UMaterialInstanceDynamic> IslandLamp;
    UPROPERTY(VisibleAnywhere, Category="Bridge") TArray<TObjectPtr<UStaticMeshComponent>> Segments;
    FTimerHandle DeployTimer;
    TWeakObjectPtr<AJTSGameState> GameState;
    void BindGameState(AGameStateBase* NewState);
    void UpdateAutomaticDeck();
    UFUNCTION() void OnRep_Deployed();
};
