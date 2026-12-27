#include "JTSMarsEcoPresentation.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "TimerManager.h"
#include "NiagaraComponent.h"

namespace
{
	constexpr double SweepSeconds=2.2;
	constexpr double GrainSeconds=.55;

	// Each binding is a row: +X along the string, +Y up the slope, +Z out of the cells.
	// Offset scale carries row length, cell height and column pitch in centimetres.
	void AppendGrains(const FTransform& Row, const FVector& Down, double Time, FRandomStream& Random, TArray<FTransform>& Poses)
	{
		const FVector Size=Row.GetScale3D();
		const double Pitch=Size.Z;
		const int32 Columns=FMath::Max(1,FMath::RoundToInt(Size.X/Pitch));
		const FVector Acceleration=Down*371.;
		for (int32 I=0; I<144; ++I)
		{
			// Recycle each grain behind the advancing electrode, without spawning in the module gaps.
			const double Age=FMath::Fmod(Time+Random.FRand()*GrainSeconds,GrainSeconds);
			const double U=(Time-Age)/SweepSeconds;
			const double V=Random.FRandRange(-.485f,.485f);
			const double Speed=Random.FRandRange(31.f,98.f);
			const double Drift=Random.FRandRange(-31.f,31.f);
			const double Radius=Random.FRandRange(.32f,1.42f);
			if (U<0 || U>=1 || FMath::Abs(FMath::Frac(U*Columns)-.5)>.455) continue;
			const FVector Start=Row.TransformPositionNoScale(FVector((U-.5)*Size.X,V*Size.Y,0));
			const FVector Velocity=Row.TransformVectorNoScale(FVector(24.,Drift,Speed));
			const FVector Flight=(Velocity+Acceleration*(Age*.5))*Age;
			if (FVector::DotProduct(Flight,Row.GetUnitAxis(EAxis::Z))<0) continue;
			const double Scale=Radius*(1.-Age/GrainSeconds)/50.;
			Poses.Emplace(Row.GetRotation(),Start+Flight,FVector(Scale*1.3,Scale,Scale*.7));
		}
	}
}

void UJTSMarsEcoPresentation::StartSweep(int32 Index)
{
	FPanelSweep& State=Sweeps.FindOrAdd(Index);
	State.StartTime=GetWorld()->GetTimeSeconds();
	if (!State.Dust.IsValid() && DustGrain && DustMaterial)
	{
		auto* Dust=NewObject<UInstancedStaticMeshComponent>(GetOwner(),NAME_None,RF_Transient);
		Dust->SetMobility(EComponentMobility::Movable);
		Dust->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Dust->SetCanEverAffectNavigation(false);
		Dust->SetCastShadow(false);
		Dust->SetStaticMesh(DustGrain);
		Dust->SetMaterial(0,DustMaterial);
		Dust->SetupAttachment(GetOwner()->GetRootComponent());
		Dust->RegisterComponent();
		State.Dust=Dust;
	}
	UpdateSweeps();
	FTimerManagerTimerParameters Params;
	Params.bLoop=true;
	Params.bMaxOncePerFrame=true;
	GetWorld()->GetTimerManager().SetTimer(SweepTimer,this,&ThisClass::UpdateSweeps,1.f/90.f,Params);
}

void UJTSMarsEcoPresentation::UpdateSweeps()
{
	const double Now=GetWorld()->GetTimeSeconds();
	for (auto It=Sweeps.CreateIterator(); It; ++It)
	{
		const double Time=Now-It.Value().StartTime;
		const bool Done=Time>=SweepSeconds+GrainSeconds;
		auto* Dust=It.Value().Dust.Get();
		TArray<FTransform> Grains;
		FRandomStream Random(731+It.Key());
		FVector Front=FVector::ZeroVector, Axis=FVector::ZeroVector;
		for (const auto& L:Links)
		{
			if (L.Index!=It.Key() || L.Mode!=EJTSEcoDisplay::SweepPoint || !IsValid(L.Target)) continue;
			const FTransform Row=L.Offset*L.Target->GetActorTransform();
			if (Row.GetScale3D().Z<=0.) continue;
			Axis=Row.GetUnitAxis(EAxis::X);
			Front=Row.TransformPosition(FVector(Time/SweepSeconds-.5,0.,0.));
			if (!Done && Dust)
				if (auto* Planet=L.Target->GetAttachParentActor())
					AppendGrains(Row,(Planet->GetActorLocation()-Row.GetLocation()).GetSafeNormal(),Time,Random,Grains);
		}
		for (const auto& L:Links)
		{
			if (L.Index!=It.Key() || L.Mode!=EJTSEcoDisplay::Panel || !IsValid(L.Target) || !L.Material) continue;
			// Work in each mesh's own coordinates, including the separately pivoted prototype panel.
			const auto& Frame=L.Target->GetActorTransform();
			const FVector Local=Frame.InverseTransformVectorNoScale(Axis);
			const double D=Local|Frame.InverseTransformPosition(Front);
			L.Material->SetVectorParameterValue(TEXT("SweepAxis"),FLinearColor(Local.X,Local.Y,Local.Z));
			L.Material->SetScalarParameterValue(TEXT("SweepPosition"),D);
			L.Material->SetScalarParameterValue(TEXT("SweepActive"),Done || Axis.IsZero() ? 0.f : 1.f);
		}
		if (Done)
		{
			if (Dust) Dust->DestroyComponent();
			It.RemoveCurrent();
		}
		else if (Dust)
		{
			const int32 Count=Dust->GetInstanceCount();
			if (Grains.Num()>Count)
			{
				TArray<FTransform> Extra;
				Extra.Append(Grains.GetData()+Count,Grains.Num()-Count);
				Dust->AddInstances(Extra,false,true,false);
			}
			while (Grains.Num()<Count) Grains.Emplace(FQuat::Identity,Front,FVector::ZeroVector);
			if (Grains.Num()) Dust->BatchUpdateInstancesTransforms(0,Grains,true,true,true);
		}
	}
	if (Sweeps.IsEmpty()) GetWorld()->GetTimerManager().ClearTimer(SweepTimer);
}

void UJTSMarsEcoPresentation::EndPlay(const EEndPlayReason::Type Reason)
{
	GetWorld()->GetTimerManager().ClearTimer(SweepTimer);
	for (const auto& Pair:Sweeps)
		if (auto* Dust=Pair.Value.Dust.Get()) Dust->DestroyComponent();
	Sweeps.Reset();
	for (auto& L:Links)
		if (auto* FX=L.ActiveArc.Get()) FX->DestroyComponent();
	Super::EndPlay(Reason);
}
