#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "space/Interaction/IInteractable.h"
#include "space/Items/JTSItemTypes.h"
#include "space/Items/JTSWorldPickupItemType.h"

#include "JTSWorldPickupActor.generated.h"

class UMaterialInstanceDynamic;
class UMaterialInterface;
class APawn;
class USceneComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UJTSCorpseMeshComponent;
class UBoxComponent;
class UMaterialBillboardComponent;
class AJTSPlanetAnchor;
class AJTSWorldPickupActor;
struct FHitResult;
DECLARE_MULTICAST_DELEGATE_OneParam(FOnJTSWorldPickupCollected, AJTSWorldPickupActor*);

USTRUCT()
struct FJTSBMRoute
{
    GENERATED_BODY()
    UPROPERTY() FVector_NetQuantize10 Origin;
    UPROPERTY() double Start = 0;
    UPROPERTY() float Rate = -1;
};

USTRUCT()
struct FJTSShipCollectionEffect
{
	GENERATED_BODY()
	UPROPERTY() TObjectPtr<UMaterialInterface> Material;
	UPROPERTY() double StartedAt = 0;
	UPROPERTY() float Duration = .85f;
};

/** One manually collected Moon world item. It can represent resources or a unique equipment item. */
UCLASS()
class SPACE_API AJTSWorldPickupActor : public AActor, public IInteractable
{
	GENERATED_BODY()

public:
	AJTSWorldPickupActor();
    UPROPERTY(Replicated) FJTSBMRoute FeedRoute;
    bool IsGroundFeedstock() const { return ItemInstance.ItemId == EJTSItemId::Vermicake && IsAvailableForAnalysis(); }

	/** Places an initial world-generation pickup directly on an already-resolved ground location. */
	static AJTSWorldPickupActor* SpawnInitialGroundedPickup(
		UWorld* World,
		EJTSWorldPickupItemType NewItemType,
		const FVector& GroundLocation,
		AActor* SourceActor,
		const FTransform* AuthoredPose = nullptr,
		int32 VisualVariant = INDEX_NONE);

	/** Spawns one gameplay pickup with a short upward launch and grounded landing. */
	static AJTSWorldPickupActor* SpawnGameplayDrop(
		UWorld* World,
		EJTSWorldPickupItemType NewItemType,
		const FVector& Origin,
		APawn* SafetyPawn,
		AActor* SourceActor,
		const FVector& PreferredDirection = FVector::ZeroVector);

	/** Item-system overload used by mining, shop overflow, and inventory drops. */
	static AJTSWorldPickupActor* SpawnGameplayDrop(
		UWorld* World,
		const FJTSItemInstance& NewItem,
		const FVector& Origin,
		APawn* SafetyPawn,
		AActor* SourceActor,
		const FVector& PreferredDirection = FVector::ZeroVector);

	/** Drops an item from a fixed outlet onto its local receiving surface for manual pickup. */
	static AJTSWorldPickupActor* SpawnDispensedPickup(AActor& Dispenser, const FJTSItemInstance& Item,
		const FTransform& Outlet, const FVector& Gravity);

	FOnJTSWorldPickupCollected OnCollected;

	UFUNCTION(BlueprintPure, Category = "Pickup")
	EJTSWorldPickupItemType GetItemType() const;

	UFUNCTION(BlueprintPure, Category = "Pickup")
	FText GetItemDisplayName() const;

	void MarkPlayerDiscard() { bPlayerDiscard = true; }
	int32 GetDisplayStackCount() const { return bPlayerDiscard || ItemInstance.StackCount > 1 ? ItemInstance.StackCount : 0; }

	UFUNCTION(BlueprintPure, Category = "Pickup")
	FJTSItemInstance GetItemInstance() const;
	void SetNeedsHandScan(bool bNeedsScan);
	bool TryConsumeSupply(APawn* InteractingPawn);
	bool IsAvailableForAnalysis() const { return !bPickupConsumed && !bIsDropping && !IsActorBeingDestroyed() && !ItemInstance.IsEmpty(); }
	bool IsAvailableForShipScan() const { return !bManualPickupOnly && IsAvailableForAnalysis(); }
	bool ReserveForShipScan();
	void SetScannerCollisionSuppressed(const UObject* Scanner, bool bSuppress);
	void CancelShipScanReservation();
	void CompleteShipCollection(UMaterialInterface* Material);

	/** Bounds-based points used for forgiving target acquisition and world-space prompt placement. */
	UFUNCTION(BlueprintPure, Category = "Pickup|Interaction")
	virtual FVector GetInteractionTargetWorldLocation() const;

	UFUNCTION(BlueprintPure, Category = "Pickup|Interaction")
	virtual FVector GetInteractionAnchorWorldLocation() const;

	/** Sets this pickup's single-item payload before deferred spawning completes. */
	UFUNCTION(BlueprintCallable, Category = "Pickup")
	void InitializeItem(EJTSWorldPickupItemType NewItemType);

	/** Assigns an inventory payload. ItemType remains populated for old Blueprints. */
	void InitializeItemInstance(const FJTSItemInstance& NewItem);
	/** Lost portable devices return to the ship's issuer after this many world seconds. */
	/** Optional timeout. Reachable drops remain in the world by default. */
	UPROPERTY(EditDefaultsOnly, Category="Pickup|Recovery", meta=(ClampMin="0")) float CommunicatorRecoverySeconds = 0.f;
	UFUNCTION(BlueprintCallable, BlueprintAuthorityOnly, Category="Pickup|Recovery") void MarkCommunicatorUnreachable();
	/** Server-only credential write preserves drop motion and consumption state. */
	bool RecordItemCredential(EJTSItemId ItemId, FName CredentialId, bool bGrant = true);

	/** World-space visual extent used by ground-placement helpers. */
	virtual FVector GetVisualBoundsExtent() const;
	virtual void AdjustToGround(const FVector& GroundHitLocation);

	/** Aligns a pickup with real PlanetAnchor collision and makes local Z follow the surface normal. */
	void PlaceOnPlanetSurface(
		AJTSPlanetAnchor* Planet,
		const FVector& GroundLocation,
		const FVector& PreferredForward,
		float SurfaceOffset = 0.0f);

	bool IsUsingRealPlanetSurface() const;
	AJTSPlanetAnchor* GetSurfacePlanet() const;

	virtual bool CanInteract_Implementation(APawn* InteractingPawn) const override;
	virtual FText GetInteractionPrompt_Implementation(APawn* InteractingPawn) const override;
	virtual void Interact_Implementation(APawn* InteractingPawn) override;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void FellOutOfWorld(const UDamageType& DamageType) override;
	virtual void LifeSpanExpired() override;
	virtual void OnConstruction(const FTransform& Transform) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	UStaticMeshComponent* GetPickupMeshComponent() const;

private:
	UFUNCTION() void OnRep_ScannerCollision();
	UPROPERTY(ReplicatedUsing=OnRep_ScannerCollision) bool bScannerCollisionSuppressed = false;
	TSet<TWeakObjectPtr<const UObject>> SuppressingScanners;
	struct FPickupCollision
	{
		ECollisionEnabled::Type Enabled;
		FCollisionResponseContainer Responses;
	};
	TMap<TWeakObjectPtr<UPrimitiveComponent>, FPickupCollision> SavedPickupCollision;
	UFUNCTION() void OnRep_CollectionEffect();
	UPROPERTY(ReplicatedUsing=OnRep_CollectionEffect) FJTSShipCollectionEffect CollectionEffect;
	UPROPERTY(Transient) TArray<TObjectPtr<UMaterialInstanceDynamic>> CollectionMaterials;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UJTSCorpseMeshComponent> OriginalCorpseVisual;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> CorpseTarget;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UMaterialBillboardComponent> PickupGlint;
	UFUNCTION()
	void OnRep_ItemState();

	UFUNCTION()
	void OnRep_DropState();

	UFUNCTION()
	void OnRep_SurfacePresentation();

public:
	/** Starts a server-authoritative ballistic ejection using the resolved planetary gravity. */
	void StartDropMotion(
		const FVector& InitialVelocity,
		const FVector& GravityAcceleration,
		const FVector& SafeGroundLocation,
		AActor* SourceActor,
		APawn* SafetyPawn);
	void StartDropMotionFromGround(const FVector& GroundOrigin, const FVector& InitialVelocity,
		const FVector& GravityAcceleration, const FVector& SafeGroundLocation, AActor* SourceActor, APawn* SafetyPawn);
	void StartShortGroundDrop(const FVector& GroundLocation, const FVector& Up, float BounceHeight);
private:
	bool TryPickup(APawn* InteractingPawn, FString& OutFailureReason);
	void StartCommunicatorRecoveryWatch();
	void CheckCommunicatorReachability();
	FTimerHandle CommunicatorRecoveryWatch;
	bool IsResourceItem() const;
	float GetVisualSupportDistance(const FVector& GravityDirection) const;
	bool TraceDropGround(const FVector& TraceStart, const FVector& TraceEnd, FHitResult& OutGroundHit) const;
	void BuildDropTraceIgnoredActors(AActor* SourceActor, APawn* SafetyPawn);
	void SettleDropOnGround(const FVector& GroundHitLocation);
	void ConfigureAppearance();
	void ApplySurfacePresentationMaterial();
	void ApplyItemAppearance();
	void ShowFailureFeedback(const FString& FailureReason);
	FText GetFailureFeedback() const;
	static FString ItemTypeToString(EJTSWorldPickupItemType InItemType);
	static EJTSItemId ItemTypeToItemId(EJTSWorldPickupItemType InItemType);
	static EJTSWorldPickupItemType ItemIdToItemType(EJTSItemId ItemId);

	UPROPERTY(VisibleAnywhere, Category = "Pickup")
	TObjectPtr<USceneComponent> SceneRoot;

	/** Placeholder primitive only. It has no collision, overlap, or physics behavior. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Pickup", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UStaticMeshComponent> PickupMesh;

	/** Surface material used by every pickup, including Earth drops and planet-surface placements. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Planet|Rendering", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UMaterialInterface> RealPlanetSurfaceMaterial;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> RockMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> OreMesh;

	UPROPERTY(Transient)
	TObjectPtr<UStaticMesh> EquipmentMesh;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, ReplicatedUsing = OnRep_ItemState, Category = "Pickup", meta = (AllowPrivateAccess = "true"))
	EJTSWorldPickupItemType ItemType = EJTSWorldPickupItemType::Rock;

	/** Full runtime payload; resources can carry an entire stack while tools stay unique instances. */
	UPROPERTY(ReplicatedUsing = OnRep_ItemState, VisibleAnywhere, Category = "Pickup")
	FJTSItemInstance ItemInstance;

	UPROPERTY(Transient)
	TObjectPtr<UMaterialInstanceDynamic> PickupMaterial;

	/** Base material currently selected before the dynamic item-color instance is created. */
	UPROPERTY(Transient)
	TObjectPtr<UMaterialInterface> AppliedPresentationMaterial;

	/** A failed manual pickup remains attached to this target instead of drawing over the inventory. */
	UPROPERTY(EditDefaultsOnly, Category = "Pickup|Interaction", meta = (ClampMin = "0.1", UIMin = "0.1"))
	float FailureFeedbackDuration = 1.0f;

	FVector DropVelocity = FVector::ZeroVector;
	FVector DropGravityAcceleration = FVector::ZeroVector;
	FVector PlannedGroundLocation = FVector::ZeroVector;
	struct FShortGroundDrop
	{
		FVector RestLocation;
		FVector Up;
		double FallSeconds;
		double BounceApexSeconds;
	};
	TOptional<FShortGroundDrop> ShortGroundDrop;
	TArray<TWeakObjectPtr<AActor>> DropTraceIgnoredActors;
	TWeakObjectPtr<AJTSPlanetAnchor> SurfacePlanet;
	UPROPERTY(ReplicatedUsing = OnRep_SurfacePresentation)
	FVector SurfaceUp = FVector::UpVector;
	/** Optional authored appearance; item instance identity remains unique on every spawn. */
	UPROPERTY(ReplicatedUsing = OnRep_SurfacePresentation)
	int32 SurfaceVisualVariant = INDEX_NONE;
	float DropElapsedSeconds = 0.0f;
	UPROPERTY(Replicated)
	bool bManualPickupOnly = false;
	double FailureFeedbackEndTime = 0.0;
	FString FailureFeedbackText;
	UPROPERTY(ReplicatedUsing = OnRep_DropState)
	bool bIsDropping = false;

	UPROPERTY(Replicated)
	bool bPlayerDiscard = false;

	UPROPERTY(ReplicatedUsing = OnRep_ItemState)
	bool bPickupConsumed = false;

	UPROPERTY(ReplicatedUsing = OnRep_SurfacePresentation)
	bool bUsesRealPlanetSurface = false;
};
