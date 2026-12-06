// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "JTSPlanetGravityComponent.generated.h"

class AJTSInteriorZone;
class AJTSPlanetAnchor;
class AJTSSpaceWorldManager;
class ACharacter;
class UCharacterMovementComponent;

/**
 * Applies UE 5.8 CharacterMovement custom gravity for one real gameplay planet.
 * It deliberately does nothing in Earth and non-planet worlds, where normal World-Z gravity
 * remains authoritative.
 */
UCLASS(ClassGroup = (Movement), meta = (BlueprintSpawnableComponent))
class SPACE_API UJTSPlanetGravityComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJTSPlanetGravityComponent();

	/** Binds this character to one explicitly selected real gameplay planet and wakes gravity updates. */
	UFUNCTION(BlueprintCallable, Category = "Planet|Gravity")
	void SetPlanetAnchor(AJTSPlanetAnchor* InPlanetAnchor);

	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	AJTSPlanetAnchor* GetPlanetAnchor() const;

	UFUNCTION(BlueprintPure, Category = "Planet|Gravity")
	bool IsUsingPlanetGravity() const;
	bool IsInInteriorZone() const { return bInInteriorZone; }

	/** Wall climbing owns gravity until it lets go. The radial update must not turn it back on. */
	void SetSurfaceGravitySuspended(bool bSuspended);

protected:
	virtual void BeginPlay() override;
	virtual void TickComponent(
		float DeltaTime,
		enum ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;

private:
	AJTSSpaceWorldManager* ResolveSpaceWorldManager();
	bool CanUseSurfacePlanetGravity(const AJTSSpaceWorldManager* Manager, const AJTSPlanetAnchor* Planet) const;
	void UpdatePlanetGravity(float DeltaTime = 0.0f);
	void RestoreWorldGravity();
	void LogGravityDebug(
		const ACharacter* Character,
		const UCharacterMovementComponent* MovementComponent,
		const AJTSSpaceWorldManager* Manager,
		const AJTSPlanetAnchor* ComputedPlanet,
		const FVector& ComputedGravityDirection,
		bool bSurfaceGravityActive,
		const TCHAR* Reason);

	/** Set by the owning Character/GameMode; no world-wide planet selection is performed here. */
	UPROPERTY(EditInstanceOnly, BlueprintReadOnly, Category = "Planet|Gravity", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<AJTSPlanetAnchor> PlanetAnchor;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Planet|Gravity", meta = (AllowPrivateAccess = "true", ClampMin = "0.5", UIMin = "0.5"))
	float GravityDirectionInterpSpeed = 8.0f;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Planet|Gravity", meta = (AllowPrivateAccess = "true", ClampMin = "10.0", UIMin = "10.0"))
	float GravityMaxDegreesPerSecond = 85.0f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Planet|Debug", meta = (AllowPrivateAccess = "true"))
	bool bDebugPlanetGravity = false;

	TWeakObjectPtr<AJTSSpaceWorldManager> CachedSpaceWorldManager;
	TWeakObjectPtr<AJTSInteriorZone> ActiveInteriorZone;
	FVector SmoothedGravityDirection = FVector::ZeroVector;
	FVector LastGravitySampleLocation = FVector::ZeroVector;
	bool bHasSmoothedGravityDirection = false;
	bool bCapturedDefaultGravityScale = false;
	float DefaultGravityScale = 1.0f;
	bool bUsingPlanetGravity = false;
	bool bSurfaceGravitySuspended = false;
	bool bInInteriorZone = false;
	double LastDebugLogTime = -1.0;
};
