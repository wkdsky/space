#include "space/Planets/Moon/JTSMoonTactics.h"
#include "space/Components/JTSColonyDefenseComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSMirrorDefenseComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSPlanetEcologyHabitat.h"
#include "space/Systems/JTSPlanetEnemySubsystem.h"
#include "Components/SkeletalMeshComponent.h"
#include "Materials/MaterialInterface.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

#include "Components/SpotLightComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "GameFramework/GameStateBase.h"
#include "Components/SphereComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "TimerManager.h"

float FJTSMoonTactics::Armor(AActor* Causer, AController* Instigator) const
{
	if (Role != R::Soldier) return 1;
	if (Vulnerable()) return 1.35f;
	if (C.State != S::ChargeWindup && C.State != S::Guard && C.State != S::Charge) return 1;
	const AActor* Origin = Instigator && Instigator->GetPawn() ? Instigator->GetPawn() : Causer;
	if (!IsValid(Origin)) return 1;
	const FVector Flat = FVector::VectorPlaneProject(Origin->GetActorLocation()-C.GetActorLocation(), C.GetActorUpVector());
	return (Flat.GetSafeNormal() | C.GetActorForwardVector()) > .55 ? .35f : 1.f;
}

bool FJTSMoonTactics::Damaged(AActor* Causer, float Damage)
{
	if (auto* Wild = Cast<AJTSPlanetSurfaceCreature>(Causer); Wild && Wild->MoonTactics())
	{
		if (C.IsAlive() && Role==R::Skimmer && !Focus.IsValid() && !Engage(Wild)
			&& C.LifeStage==EJTSCreatureLifeStage::Juvenile) Play(S::Startle,.28f);
		return true;
	}
	APawn* Pawn = Cast<APawn>(Causer);
	if (!Pawn && IsValid(Causer)) Pawn = Causer->GetInstigator();
	if (Pawn && Role==R::Skimmer && OnPatrol())
	{
		Recall();
		C.MirrorDefense->StopReflection();
	}
	if (Pawn && OnPatrol() && C.bColonyResident)
	{
		// An isolated hunter disengages from the pack. No remote tower alarm.
		ClearFocus();
		Quarry.Reset();
		if (Role==R::Soldier && C.IsAlive() && CanHit(Pawn,325,true) && C.GetWorld()->GetTimeSeconds()>=C.NextAttack)
			BeginStrike(Pawn);
		else Play(S::Stagger,.6f);
		return true;
	}
	if (C.bColonyResident && C.RefugeActor.IsValid())
	{
		if (auto* Colony = C.RefugeActor->FindComponentByClass<UJTSColonyDefenseComponent>())
			Colony->RaiseAlarm(Pawn);
		if (!C.IsAlive() || C.bColonySheltered) return true;
	}
	if (!C.IsAlive()) return true;
	const double Now = C.GetWorld()->GetTimeSeconds();
	if (Role == R::Soldier)
	{
		AActor* Origin = Pawn ? Pawn : Causer;
		if (IsValid(Origin) && !Vulnerable())
		{
			const FVector Flat = FVector::VectorPlaneProject(Origin->GetActorLocation()-C.GetActorLocation(), C.GetActorUpVector());
			if ((Flat.GetSafeNormal() | C.GetActorForwardVector()) <= .55)
			{
				if (Now - LastFlank <= 1.4)
				{
					LastFlank = -10;
					Focus.Reset();
					Play(S::Stagger,1.25f);
					C.MulticastContact(EJTSMoonContact::Dust);
					return true;
				}
				LastFlank = Now;
			}
		}
		return IsStriking() || Vulnerable() || C.State == S::Guard;
	}
	if (Role == R::Riftlip)
	{
		Until = Now + 2;
		if (Pawn && !IsStriking()) { C.Aggressor = Pawn; Play(S::Idle,.05f); return true; }
	}
	if (Role == R::Skimmer && C.LifeStage == EJTSCreatureLifeStage::Juvenile)
	{
		Play(S::Startle,.28f);
		return true;
	}
	if (Role == R::Worker && Damage >= 15) return Impulse(340);
	return IsStriking() || C.State == S::FlipRecover;
}

bool FJTSMoonTactics::Impulse(float Speed)
{
	if (!C.HasAuthority() || !C.IsAlive()) return false;
	if (C.bColonySheltered || C.State == S::Hidden || C.State == S::Burrow) return true;
	if ((Role != R::Worker && Role != R::Skimmer) || Speed < 300) return false;
	C.MirrorDefense->StopReflection();
	Play(S::FlipRecover);
	return true;
}

void FJTSMoonTactics::ReceiveMeal(AJTSPlanetSurfaceCreature* Worker)
{
	if (!C.HasAuthority() || !IsValid(Worker) || C.bEntranceDefense || Role != R::Soldier) return;
	C.bExitingEntrance = false;
	bGuarded = false;
	Face(Worker->GetActorLocation() - C.GetActorLocation());
	Play(S::FeedFromWorker,3);
}

bool FJTSMoonTactics::Turn(FVector To, double Now)
{
	const auto Local = C.GetActorTransform().InverseTransformVectorNoScale(To-C.GetActorLocation());
	if (Now < NextTurn || FMath::Abs(FMath::Atan2(Local.Y,Local.X)) < .62) return false;
	NextTurn = Now + 1.5;
	Destination = To;
	Play(Local.Y > 0 ? S::TurnRight : S::TurnLeft,.42f);
	return true;
}

void FJTSMoonTactics::Gather(double Now, float Dt)
{
	auto* Tower = C.RefugeActor.IsValid() ? C.RefugeActor->FindComponentByClass<UJTSColonyDefenseComponent>() : nullptr;
	if (!Tower || !C.Habitat.IsValid() || !Host.IsValid()) return;
	const bool End = Now >= C.StateEnd;
	const auto State = C.State;
	const auto Here = C.GetActorLocation();
	if (Role == R::Soldier)
	{
		if (!End) return;
		if (State == S::FeedFromWorker) Play(S::Idle,1.2f);
		else if (State == S::Idle) Play(S::Forage,1.6f);
		else if (State == S::Forage)
		{
			const float Side = FMath::RandBool() ? 1.f : -1.f;
			Turn(Here + C.GetActorRightVector()*Side*60,Now);
		}
		else C.RecallToColony(Tower->EntranceFor(&C));
		return;
	}
	bGuarded = false;
	if (State == S::Startle)
	{
		if (!End) return;
		Play(S::Flee,.75f);
		return;
	}
	if (State == S::Flee)
	{
		if (!End) { C.MoveTowards(Destination,C.FleeSpeed,Dt); return; }
		if (bLoaded) Destination = Tower->EntranceFor(&C);
		Play(S::Idle,.2f);
		return;
	}
	if (APawn* Pawn = C.FindThreat(); Pawn && Now >= NextIdle && State != S::FeedColony)
	{
		NextIdle = Now + 4;
		Destination = Here + FVector::VectorPlaneProject(Here - Pawn->GetActorLocation(),C.GetActorUpVector()).GetSafeNormal()*135;
		Face(Pawn->GetActorLocation()-Here);
		Play(S::Startle,.45f);
		return;
	}
	if (State == S::FeedColony || State == S::Repair)
	{
		if (!End) return;
		if (State == S::FeedColony && C.bRepairsRefuge && (++Cycle % 2 == 1))
		{
			Play(S::Repair,2.5f);
			C.MulticastContact(EJTSMoonContact::Dust);
		}
		else { Host->LunarGrid.Release(C); Source.Reset(); Play(S::Idle,.45f); }
		return;
	}
	if (bLoaded)
	{
		if (State != S::Carry)
		{
			Destination = Tower->EntranceFor(&C);
			Play(S::Carry,20);
		}
		const int32 Doors = Tower->EntranceOffsets.Num();
		if (!Doors) return;
		const int32 Dock = Host->LunarGrid.Reserve(C,C.RefugeActor.Get(),Doors*2,2);
		if (Dock==INDEX_NONE) return;
		const FVector Raw = C.RefugeActor->GetActorTransform().TransformPosition(Tower->EntranceOffsets[Dock/2]);
		FJTSPlanetSurfaceHit Delivery;
		if (!C.ActivePlanet->ProjectPointToSurface(Raw,Delivery)) return;
		const FVector Mouth = Delivery.ImpactPoint;
		const FVector Out = FVector::VectorPlaneProject(Mouth-C.RefugeActor->GetActorLocation(),C.GetActorUpVector()).GetSafeNormal();
		Destination = Mouth + Out*47 + FVector::CrossProduct(C.GetActorUpVector(),Out)*(Dock%2 ? 30 : -30);
		if (FVector::Dist(Here,Destination) < 24)
		{
			Face(Mouth-Here);
			if (Tower->OfferFood(&C))
			{
				bLoaded = false;
				Play(S::FeedColony,3);
				return;
			}
		}
		if (End && State == S::Carry) { Destination = Tower->EntranceFor(&C); Play(S::Carry,20); }
		C.MoveTowards(Destination,C.WalkSpeed*1.3f,Dt);
		return;
	}
	if (State == S::Idle && !End) return;
	if (State == S::Gather && End)
	{
		if (!Source.IsValid()) { Play(S::Idle,.4f); return; }
		bLoaded = true;
		Destination = Tower->EntranceFor(&C);
		Play(S::Carry,20);
		return;
	}
	if (State == S::Forage || State == S::Gather || State == S::Feed)
	{
		if (!End) return;
		if (State == S::Forage) Play(S::Feed,1.4f);
		else { Play(S::Gather,2); C.MulticastContact(EJTSMoonContact::Dust); }
		return;
	}
	if (!Source.IsValid())
	{
		// Local scatter and its resident resource patches only. Do not mine player inventory.
		double Best = DBL_MAX;
		auto Consider = [&](AActor* Food)
		{
			if (!IsValid(Food) || !C.Habitat->ContainsPoint(Food->GetActorLocation(),C.ActivePlanet.Get())) return;
			const double Score = FVector::Dist(Here,Food->GetActorLocation()) * FMath::FRandRange(.75f,1.35f);
			if (Score < Best) { Source = Food; Best = Score; }
		};
		for (AActor* Food : C.Habitat->FoodPoints) Consider(Food);
		for (const auto& Provider : C.Habitat->RefugeProviders)
			if (IsValid(Provider)) for (AActor* Food : Provider->FoodPoints) Consider(Food);
		if (!Source.IsValid()) { Play(S::Idle,3); return; }
	}
	const int32 Patch = Host->LunarGrid.Reserve(C,Source.Get(),4,3);
	if (Patch == INDEX_NONE) { Source.Reset(); Play(S::Idle,.8f); return; }
	const FVector Center = Source->GetActorLocation();
	FVector Axis, Side;
	C.GetActorUpVector().FindBestAxisVectors(Axis,Side);
	const FVector To = Center + FQuat(C.GetActorUpVector(),Patch*HALF_PI).RotateVector(Axis)*48;
	if (FVector::VectorPlaneProject(Here-To,C.GetActorUpVector()).Size() < 20)
	{
		Face(Center-Here);
		Play(S::Forage,1.8f);
	}
	else if (!Turn(To,Now))
	{
		if (State != S::Walk) Play(S::Walk,17);
		else if (End) { Source.Reset(); Play(S::Idle,.5f); return; }
		C.MoveTowards(To,C.WalkSpeed,Dt);
	}
}

void FJTSMoonTactics::Graze(double Now, float Dt)
{
	const bool Rift = Role == R::Riftlip;
	const bool End = Now >= C.StateEnd;
	const auto State = C.State;
	const auto Here = C.GetActorLocation();
	if (State == S::Walk)
	{
		if (FVector::Dist(Here,C.Goal) < 36 || End || C.bMovementBlocked)
			Play(Rift ? S::SurfaceProbe : S::Forage,1.6f);
		else if (!Turn(C.Goal,Now)) C.MoveTowards(C.Goal,C.WalkSpeed,Dt);
		return;
	}
	if (State == S::TurnLeft || State == S::TurnRight) { Play(S::Walk,9); return; }
	const auto* Sun = C.Habitat.IsValid() ? C.Habitat->SunLight.Get() : nullptr;
	if (State == S::Bask && Sun)
	{
		const FVector Light = -Sun->GetActorForwardVector();
		Face(Light, Dt*.75f);
		const auto Up = C.ActivePlanet->GetRadialUpVector(Here);
		C.SetActorRotation(FQuat::FindBetweenNormals(Up,(Up+Light*.09).GetSafeNormal()) * FRotationMatrix::MakeFromZX(Up,C.GetActorForwardVector()).ToQuat());
	}
	if (!End) return;
	if (State == S::SurfaceProbe || State == S::Bask)
	{
		if (C.FeedingTarget.IsValid()) Face(C.FeedingTarget->GetActorLocation()-Here);
		Play(S::Forage,1.8f);
	}
	else if (State == S::Forage) Play(S::Feed,Rift ? 2.f : 3.f);
	else if (!Rift && FMath::FRand() < .012f) Play(S::FlipRecover);
	else if (!Rift && Sun && (-Sun->GetActorForwardVector() | C.ActivePlanet->GetRadialUpVector(Here)) > .18 && Cycle++ % 2 == 0)
		Play(S::Bask,4);
	else if (C.FeedingTarget.IsValid())
	{
		Face(C.FeedingTarget->GetActorLocation()-Here);
		Play(Rift ? S::SurfaceProbe : S::Forage,1.8f);
	}
	else if (Rift && C.RefugeActor.IsValid())
	{
		const float Side = (Cycle++ % 2 == 0 ? 1.f : -1.f);
		C.Goal = C.Refuge + C.RefugeActor->GetActorForwardVector()*Side*78;
		Play(S::Walk,5);
	}
	else C.ChooseNextActivity();
}

bool FJTSMoonTactics::UpdateActivity(double Now, float Dt)
{
	if (C.State == S::Emerge || (C.bReturningFromFeeding && C.State != S::Flee) || C.bColonySheltered) return false;
	if (C.State == S::TurnLeft || C.State == S::TurnRight)
	{
		Face(Destination-C.GetActorLocation(),Dt*9);
		if (Now < C.StateEnd) return true;
	}
	if (C.bColonyResident) { Gather(Now,Dt); return true; }
	if (C.State == S::Startle) return false;
	if (C.State == S::Flee)
	{
		if (Role != R::Riftlip || !C.RefugeActor.IsValid()) return false;
		const FVector Homeward = C.Refuge - C.GetActorLocation();
		if (Age() < .45f && Homeward.SizeSquared() > 16)
		{
			Face(Homeward,Dt*9);
			if ((C.GetActorForwardVector() | Homeward.GetSafeNormal()) < .8f) return true;
		}
		Trail(Now);
		if (C.ActivePlanet->ApproximateSurfaceArcDistance(C.GetActorLocation(),C.Refuge) <= C.RefugeEntryDistance)
		{
			FJTSPlanetSurfaceFrame Frame;
			// The actor pivot stays on the real surface. Ease the remaining lip
			// distance along the fissure before the clip lowers the articulated body.
			if (C.ActivePlanet->GetSurfaceFrameAt(C.Refuge,C.GetActorForwardVector(),Frame))
			{
				const FVector Slide = Frame.Location-C.GetActorLocation();
				if (Slide.SizeSquared() > 4 && Now < C.StateEnd)
				{
					const FVector Before = C.GetActorLocation();
					Displace(Slide.GetClampedToMaxSize(110.f * Dt));
					if (!Before.Equals(C.GetActorLocation(),.1f)) return true;
				}
				if (!Separate(Frame.Location).Equals(Frame.Location,2)) return true;
				C.SetActorLocationAndRotation(Frame.Location, Frame.Transform.GetRotation());
				Play(S::Burrow);
				return true;
			}
		}
		C.MoveTowards(C.Refuge,C.FleeSpeed,Dt);
		return true;
	}
	if (Role == R::Skimmer && C.FindThreat()) { Play(S::Startle,.48f); return true; }
	Graze(Now,Dt);
	return true;
}

void AJTSPlanetSurfaceCreature::PresentMoonActivity()
{
	if (HasAuthority() && UsesLunarMirror() && State == EJTSForagerState::Dead)
	{
		FTimerHandle Landing;
		GetWorldTimerManager().SetTimer(Landing, FTimerDelegate::CreateWeakLambda(this,[this]()
		{
			MulticastContact(EJTSMoonContact::Dust);
		}), .24f, false);
	}
	if (MoonRole==EJTSMoonRole::Soldier)
	{
		if (State==EJTSForagerState::Stagger)
		{
			PreStagger = Mesh->GetRelativeRotation();
			Mesh->SetRelativeRotation(PreStagger+FRotator(16,0,24));
			bTilted = true;
		}
		else if (bTilted) { Mesh->SetRelativeRotation(PreStagger); bTilted=false; }
	}
	if (State == EJTSForagerState::Burrow && HasAuthority()) MulticastContact(EJTSMoonContact::Dust);
	if (!CargoMesh || GetNetMode() == NM_DedicatedServer) return;
	if (!Cargo && State == EJTSForagerState::Carry && Mesh->DoesSocketExist(CargoSocket))
	{
		Cargo = NewObject<UStaticMeshComponent>(this);
		Cargo->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Cargo->SetCanEverAffectNavigation(false);
		Cargo->SetStaticMesh(CargoMesh);
		Cargo->SetupAttachment(Mesh,CargoSocket);
		const FVector Scale(5.5 / FMath::Max(1.f,CargoMesh->GetBounds().SphereRadius));
		Cargo->SetAbsolute(false,false,true);
		Cargo->SetRelativeScale3D(Scale);
		Cargo->SetRelativeLocation(CargoOffset-CargoMesh->GetBounds().Origin*Scale/Mesh->GetComponentScale());
		if (CargoMaterial)
			for (int32 I=0; I<Cargo->GetNumMaterials(); ++I) Cargo->SetMaterial(I,CargoMaterial);
		Cargo->RegisterComponent();
	}
	if (Cargo) Cargo->SetVisibility(State == EJTSForagerState::Carry || State == EJTSForagerState::FeedColony);
}

void AJTSPlanetSurfaceCreature::MulticastContact_Implementation(EJTSMoonContact Effect)
{
	if (GetNetMode() == NM_DedicatedServer) return;
	const bool Glare = Effect == EJTSMoonContact::Glare;
	const bool Impact = Effect == EJTSMoonContact::Impact;
	const double Start = GetWorld()->GetTimeSeconds();
	if (Impact) LastMoonImpact = Start;
	if (!Glare && ContactDust)
	{
		const bool Trail = State==EJTSForagerState::Flee || State==EJTSForagerState::Charge || State==EJTSForagerState::CrackDash;
		const FVector Point = GetActorLocation() + GetActorForwardVector()*(Impact ? 0 : Trail ? -21 : 8) + GetActorUpVector()*2;
		UNiagaraFunctionLibrary::SpawnSystemAtLocation(GetWorld(),ContactDust,Point,GetActorRotation(),FVector(.065,.065,.022));
	}
	if (!UsesLunarMirror() || (!Glare && Effect != EJTSMoonContact::Pulse)) return;

	// Explicit event type survives an unreliable multicast arriving before the state property.
	USpotLightComponent* Beam = nullptr;
	if (Glare)
	{
		Beam = NewObject<USpotLightComponent>(this);
		Beam->SetCastShadows(false);
		Beam->SetLightColor(FLinearColor(.72f,.87f,1));
		Beam->SetAttenuationRadius(175);
		Beam->SetInnerConeAngle(7);
		Beam->SetOuterConeAngle(17);
		Beam->SetIntensity(0);
		Beam->RegisterComponent();
	}
	UStaticMeshComponent* Sheet = nullptr;
	UMaterialInstanceDynamic* Film = nullptr;
	if (WavePlane && WaveMaterial)
	{
		Sheet = NewObject<UStaticMeshComponent>(this);
		Sheet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Sheet->SetCanEverAffectNavigation(false);
		Sheet->SetCastShadow(false);
		Sheet->SetStaticMesh(WavePlane);
		Sheet->SetWorldLocationAndRotation(GetActorLocation()+GetActorUpVector()*4,GetActorQuat());
		Sheet->SetWorldScale3D(FVector((Glare ? 30.f : AttackReach)/FMath::Max(1.,double(WavePlane->GetBounds().BoxExtent.X))));
		Film = Sheet->CreateDynamicMaterialInstance(0,WaveMaterial);
		if (Film) Film->SetScalarParameterValue(TEXT("Glint"), Glare ? 1 : 0);
		Sheet->RegisterComponent();
	}
	if (!Sheet && !Beam) return;
	auto Clock = MakeShared<FTimerHandle>();
	GetWorldTimerManager().SetTimer(*Clock, FTimerDelegate::CreateWeakLambda(this,[this,Start,Beam,Sheet,Film,Clock]()
	{
		const float T = float(GetWorld()->GetTimeSeconds()-Start)/(Beam ? .34f : .38f);
		if (T >= 1 || !IsAlive())
		{
			if (Beam) Beam->DestroyComponent();
			if (Sheet) Sheet->DestroyComponent();
			GetWorldTimerManager().ClearTimer(*Clock);
			return;
		}
		if (Beam)
		{
			const FVector N = MirrorDefense->GetMirrorNormal();
			const FVector P = MirrorDefense->GetMirrorLocation()+N*1.5;
			Beam->SetWorldLocationAndRotation(P,N.Rotation());
			Beam->SetIntensity(620.f*FMath::SmoothStep(.15f,.62f,T)*(1-FMath::SmoothStep(.62f,1.f,T)));
			if (Sheet) Sheet->SetWorldLocationAndRotation(P,FRotationMatrix::MakeFromZX(N,GetActorForwardVector()).ToQuat());
		}
		if (Film) Film->SetScalarParameterValue(TEXT("Phase"),T);
	}),1.f/60.f,true);
}
