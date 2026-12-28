#include "space/Systems/JTSMoonCrowd.h"
#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "space/Planets/Moon/JTSMoonTactics.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "GameFramework/PlayerController.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

void FJTSMoonCrowd::Publish(FAnimal& A)
{
	auto* T = A.MoonTactics();
	if (!T || !A.HasAuthority() || !A.IsAlive() || A.Activity() == EJTSForagerState::Hidden || A.IsHidden())
	{
		Remove(A);
		return;
	}
	const FVector P = A.GetActorLocation();
	const auto Key = UJTSPlanetEnemySubsystem::SpatialKey(P);
	auto* Old = Locations.Find(&A);
	if (Old && *Old != Key)
	{
		auto& Bucket = Cells.FindChecked(*Old);
		Bucket.RemoveAllSwap([&](const FSample& S){ return S.Actor == &A; });
		if (Bucket.IsEmpty()) Cells.Remove(*Old);
	}
	auto& Cell = Cells.FindOrAdd(Key);
	auto* Sample = Cell.FindByPredicate([&](const FSample& S){ return S.Actor == &A; });
	if (!Sample) Sample = &Cell.AddDefaulted_GetRef();
	*Sample = {&A,A.ActivePlanet,P,A.GetActorForwardVector(),T->Radius(),uint8(T->Role)};
	Locations.Add(&A,Key);
	if (T->Role == EJTSMoonRole::Skimmer) Grazers.Add(&A);
	const double Now = A.GetWorld()->GetTimeSeconds();
	if (Now >= LastReport + 5)
	{
		const double Dt = Now - LastReport;
		UE_LOG(LogTemp,Verbose,TEXT("MoonGrid t=%.2f bodies=%d queries/s=%.2f candidates/s=%.2f LOS/s=%.2f corrections/s=%.2f"),
			Now,Locations.Num(),Queries/Dt,Candidates/Dt,Rays/Dt,Corrections/Dt);
		LastReport = Now;
		Queries = Candidates = Rays = Corrections = 0;
	}
}

void FJTSMoonCrowd::Remove(FAnimal& A)
{
	FIntVector Key;
	if (Locations.RemoveAndCopyValue(&A,Key))
	{
		auto& Cell = Cells.FindOrAdd(Key);
		Cell.RemoveAllSwap([&](const FSample& S){ return S.Actor == &A; });
		if (Cell.IsEmpty()) Cells.Remove(Key);
	}
	Grazers.Remove(&A);
	Release(A);
	Claims.Remove(&A);
}

void FJTSMoonCrowd::Nearby(FAnimal& A, float Range, TArray<FAnimal*>& Out)
{
	++Queries;
	const FVector P = A.GetActorLocation();
	const auto Lo = UJTSPlanetEnemySubsystem::SpatialKey(P-FVector(Range));
	const auto Hi = UJTSPlanetEnemySubsystem::SpatialKey(P+FVector(Range));
	for (int X=Lo.X; X<=Hi.X; ++X)
	for (int Y=Lo.Y; Y<=Hi.Y; ++Y)
	for (int Z=Lo.Z; Z<=Hi.Z; ++Z)
	if (const auto* Cell = Cells.Find(FIntVector(X,Y,Z)))
	for (const auto& S : *Cell)
	{
		if (S.Actor == &A || S.Planet != A.ActivePlanet || !S.Actor.IsValid()) continue;
		++Candidates;
		if (FVector::DistSquared(P,S.Position) < FMath::Square(Range)) Out.Add(S.Actor.Get());
	}
}

FVector FJTSMoonCrowd::Correct(FAnimal& A, const FVector& Proposed)
{
	const auto Up = A.ActivePlanet->GetRadialUpVector(Proposed);
	const float Radius = A.MoonTactics()->Radius();
	FVector Result = Proposed;
	TArray<FAnimal*> Neighbors;
	Nearby(A,210,Neighbors);
	// Resolve a swept segment too, so a fast dash cannot cross a capsule in one step.
	auto Push = [&](AActor& Other, double Hard, double Soft)
	{
		auto Flat = [&](FVector V){ return FVector::VectorPlaneProject(V,Up); };
		const FVector From = Flat(A.GetActorLocation()-Other.GetActorLocation());
		FVector D = Flat(Result-Other.GetActorLocation());
		if (D.SizeSquared() >= Soft*Soft && (D|From) >= 0) return;
		if ((From|D) < 0 && From.SizeSquared() >= Hard*Hard &&
			FMath::PointDistToSegment(FVector::ZeroVector,From,D) < Hard) D = From.GetSafeNormal()*Hard;
		if (D.Size() > Soft) return;
		FVector Away = D.GetSafeNormal();
		if (Away.IsNearlyZero())
		{
			FVector Side;
			Up.FindBestAxisVectors(Away,Side);
			if (A.GetUniqueID() < Other.GetUniqueID()) Away *= -1;
		}
		Result += Away * FMath::Max(Hard,D.Size() + (Soft-D.Size())*.28) - Flat(Result-Other.GetActorLocation());
	};
	for (int Pass=0; Pass<3; ++Pass)
	{
		const FVector Before = Result;
		for (auto* Other : Neighbors)
		{
			const float Sum = Radius + Other->MoonTactics()->Radius();
			Push(*Other,Sum*.82,Sum*.985);
		}
		for (auto It=A.GetWorld()->GetPlayerControllerIterator(); It; ++It)
		{
			APawn* Pawn = It->IsValid() ? It->Get()->GetPawn() : nullptr;
			if (!Pawn || FVector::DistSquared(Proposed,Pawn->GetActorLocation()) > 90000) continue;
			const auto* Capsule = Cast<UCapsuleComponent>(Pawn->GetRootComponent());
			if (!Capsule || FMath::Abs((Proposed-Pawn->GetActorLocation())|Up) > Capsule->GetScaledCapsuleHalfHeight()+45) continue;
			const float Gap = Capsule->GetScaledCapsuleRadius()+Radius*.85f;
			Push(*Pawn,Gap,Gap+4);
		}
		if (Before.Equals(Result,.15)) break;
	}
	if (!Result.Equals(Proposed,.25)) ++Corrections;
	return Result;
}

void FJTSMoonCrowd::Release(FAnimal& A)
{
	TWeakObjectPtr<AActor> Key;
	if (!Owners.RemoveAndCopyValue(&A,Key)) return;
	if (auto* List = Claims.Find(Key))
	{
		List->RemoveAllSwap([&](const FLease& L){ return L.Actor == &A || !L.Actor.IsValid(); });
		if (List->IsEmpty()) Claims.Remove(Key);
	}
}

int32 FJTSMoonCrowd::Reserve(FAnimal& A, AActor* Resource, int32 Limit, int32 Channel)
{
	if (!IsValid(Resource) || Limit <= 0 || !A.HasAuthority()) return INDEX_NONE;
	const double Now = A.GetWorld()->GetTimeSeconds();
	if (Owners.FindRef(&A) != Resource) Release(A);
	auto& List = Claims.FindOrAdd(Resource);
	List.RemoveAllSwap([&](const FLease& L){ return !L.Actor.IsValid() || L.Until < Now || (L.Actor == &A && L.Channel != Channel); });
	for (auto& L : List)
		if (L.Actor == &A) { L.Until=Now+6; return L.Slot; }
	for (int32 I=0; I<Limit; ++I)
	{
		if (List.ContainsByPredicate([&](const FLease& L){ return L.Channel==Channel && L.Slot==I; })) continue;
		List.Add({&A,Channel,I,Now+6});
		Owners.Add(&A,Resource);
		return I;
	}
	return INDEX_NONE;
}

FJTSMoonCrowd::FAnimal* FJTSMoonCrowd::FindGrazer(AJTSPlanetAnchor* Planet, const FVector& Origin, float Limit)
{
	// Once per tower sortie. Only active adults on real feeding grounds, no nest guards.
	FAnimal* Best = nullptr;
	for (const auto& Weak : Grazers)
	{
		auto* A = Weak.Get();
		if (!A || A->ActivePlanet != Planet || !A->MoonTactics()->CanPatrol()
			|| !A->Habitat.IsValid() || !A->Habitat->bStationaryFeeding) continue;
		const float Arc = Planet->ApproximateSurfaceArcDistance(Origin,A->GetActorLocation());
		if (Arc < Limit) { Best=A; Limit=Arc; }
	}
	return Best;
}
