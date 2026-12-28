#pragma once

#include "CoreMinimal.h"
#include "JTSMoonCrowd.generated.h"

class AJTSPlanetSurfaceCreature;
class AJTSPlanetAnchor;

/** Only explicit lunar roles use these relations. All distances are surface centimetres. */
USTRUCT()
struct FJTSMoonRelations
{
	GENERATED_BODY()
	UPROPERTY(EditAnywhere) float WorkerVsMirror = 1.6f;
	UPROPERTY(EditAnywhere) float SoldierVsMirror = 2.f;
	UPROPERTY(EditAnywhere) float PulseVsAnt = .28f;
	UPROPERTY(EditAnywhere) float BiteVsWorker = 5.f;
	UPROPERTY(EditAnywhere) float BiteVsSoldier = 8.f;
	UPROPERTY(EditAnywhere) int32 Encirclement = 3;
	UPROPERTY(EditAnywhere) float AmbushRadius = 390;
	UPROPERTY(EditAnywhere) float ChaseArc = 720;
	UPROPERTY(EditAnywhere) float LostSeconds = 2.5f;
	UPROPERTY(EditAnywhere) float FlashImmunity = 5;
	UPROPERTY(EditAnywhere) float RelayFraction = .79f;
	UPROPERTY(EditAnywhere) float MaxRouteArc = 40000;
	UPROPERTY(EditAnywhere) float PatrolPeriod = 125;
	UPROPERTY(EditAnywhere) float AntPriority = 1;
	UPROPERTY(EditAnywhere) float SoldierPriority = 1.15f;
};

// Persistent sibling grid of the per-frame Mass buckets. The surface actor is
// the only writer of transforms. No Mass entity, second timer or extra tick.
struct FJTSMoonCrowd
{
	using FAnimal = AJTSPlanetSurfaceCreature;
	using FWeak = TWeakObjectPtr<FAnimal>;
	struct FSample
	{
		FWeak Actor;
		TWeakObjectPtr<AJTSPlanetAnchor> Planet;
		FVector Position, Forward;
		float Radius;
		uint8 Species;
	};
	void Publish(FAnimal& Animal);
	void Remove(FAnimal& Animal);
	void Nearby(FAnimal& Animal, float Range, TArray<FAnimal*>& Out);
	FVector Correct(FAnimal& Animal, const FVector& Proposed);
	int32 Reserve(FAnimal& Animal, AActor* Resource, int32 Limit, int32 Channel = 0);
	void Release(FAnimal& Animal);
	FAnimal* FindGrazer(AJTSPlanetAnchor* Planet, const FVector& Origin, float Limit);
	int32 Rays = 0;
private:
	struct FLease { FWeak Actor; int32 Channel, Slot; double Until; };
	TMap<TWeakObjectPtr<AActor>, TArray<FLease>> Claims;
	TMap<FWeak,TWeakObjectPtr<AActor>> Owners;
	TMap<FIntVector,TArray<FSample>> Cells;
	TMap<FWeak,FIntVector> Locations;
	TSet<FWeak> Grazers;
	double LastReport = 0;
	int32 Queries = 0, Candidates = 0, Corrections = 0;
};
