#include "JTSMarsEcoStation.h"
#include "JTSMarsMixFocusController.h"
#include "Engine/StaticMesh.h"
#include "JTSMarsMixConsole.h"
#include "JTSMarsEcoPresentation.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

namespace
{
template<class T>
T* Prop(AActor* Owner,UStaticMesh* Mesh)
{
	auto* C=NewObject<T>(Owner,NAME_None,RF_Transient);
	C->SetMobility(EComponentMobility::Movable);
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetCanEverAffectNavigation(false);
	C->SetStaticMesh(Mesh);
	C->RegisterComponent();
	return C;
}
}


// The shaft origin is the cutting edge. The detector lives at the opposite end.
// The grip is a point on the shaft, never a distance derived from the terrain.
void UJTSMarsMixFocusController::StartSpadeStroke(FVector Target,FVector Normal,FVector Out,bool Toss)
{
	StrokeTime=GetWorld()->GetTimeSeconds();
	StrokePoint=Target;
	StrokeNormal=Normal;
	StrokeOut=Out;
	bThrowStone=Toss;
}

void UJTSMarsMixFocusController::SolveSpadeGrip(FVector& Center,FQuat& Palm,float& Lean)
{
	const APawn* Pawn=CastChecked<APawn>(GetOwner());
	const FVector U=Pawn->GetActorUpVector(), F=Pawn->GetActorForwardVector(), R=Pawn->GetActorRightVector();
	const FVector Foot=Pawn->GetActorLocation()-U*Pawn->GetSimpleCollisionHalfHeight();
	const double Now=GetWorld()->GetTimeSeconds();
	const double T=Now-StrokeTime;
	const double Stroke=FMath::SmoothStep(0.,.25,T)*(1.-FMath::SmoothStep(.68,.95,T));
	const double Lift=FMath::SmoothStep(.26,.58,T), Flick=FMath::SmoothStep(.48,.68,T);
	const float Dt=FMath::Clamp(float(Now-LastPoseTime),0.f,.06f);
	LastPoseTime=Now;
	ProbeBlend=FMath::FInterpConstantTo(ProbeBlend,IsProbing()?1.f:0.f,Dt,3.7f);
	const double Scan=FMath::SmoothStep(0.f,1.f,ProbeBlend);
	// A relaxed forward handle and trailing blade rotate together about a closed fist.
	// No periodic sway. Probe direction follows body heading and the local slope.
	const double Pitch=FMath::DegreesToRadians(FMath::Lerp(34.,-57.,Scan));
	// Yaw the detector inward so the cutting edge sweeps outside the thigh.
	const FVector Sweep=(F-R*(.32*Scan)).GetSafeNormal();
	FVector Shaft=Sweep*FMath::Cos(Pitch)+U*FMath::Sin(Pitch);
	Center=Foot+F*18+R*33+U*96;
	if (Scan>0 && Stroke<1)
	{
		const double Reach=SpadeLength-ShaftGrip;
		const FVector Under=Foot+F*31+R*38+(Sweep*FMath::Cos(FMath::DegreesToRadians(57.)))*Reach;
		FHitResult Hit;
		const double Surface=GetWorld()->LineTraceSingleByChannel(Hit,Under+U*46,Under-U*60,ECC_Visibility,
			FCollisionQueryParams(SCENE_QUERY_STAT(SpadeGround),true,Pawn)) ? FMath::Clamp((Hit.ImpactPoint-Under)|U,-10.,18.) : 0.;
		ProbeGround=FMath::FInterpTo(ProbeGround,Surface,double(Dt),18.);
		const double Height=17.+ProbeGround+FMath::Sin(FMath::DegreesToRadians(57.))*Reach;
		Center=FMath::Lerp(Center,Foot+F*31+R*38+U*Height,Scan);
	}
	Lean=Scan*(1.-Stroke);
	GripOffset=ShaftGrip;
	SupportAlpha=FMath::SmoothStep(.08,.255,T)*(1.-FMath::SmoothStep(.57,.81,T));
	if (Stroke>0)
	{
		// Regrip farther up the same shaft for loading, without spawning a free-floating shovel.
		const FVector Tip=bThrowStone ? StrokePoint+StrokeNormal*(Lift*44.)+StrokeOut*(Flick*26.) :
			Foot+F*55+R*2+U*(3.+Lift*30.);
		const FVector Aim=FVector::VectorPlaneProject(Tip-Foot,U).GetSafeNormal(SMALL_NUMBER,F);
		const FVector Loading=Foot+Aim*30+FVector::CrossProduct(U,Aim)*10+U*(84.+Lift*30.);
		const FVector Working=(Loading-Tip).GetSafeNormal(SMALL_NUMBER,U);
		const FQuat Arc=FQuat::FindBetweenNormals(Shaft,Working);
		Shaft=FQuat::Slerp(FQuat::Identity,Arc,Stroke).RotateVector(Shaft);
		// Saddle below the detector yoke, clear of its grille and switch.
		const double RearGrip=SpadeLength-24.;
		GripOffset=FMath::Lerp(ShaftGrip,RearGrip,Stroke);
		const FVector WorkingGrip=Tip+Working*RearGrip;
		Center=FMath::Lerp(Center,WorkingGrip,Stroke);
		Lean+=Stroke*(1.-Lift*.84);
	}
	// GripSocket_R's Z axis goes through the fist from pinky to index finger.
	// The wrist rolls outward during inversion, while the fingers continue to wrap the shaft.
	const FVector Approach=FVector::VectorPlaneProject(Center-Shaft*GripOffset-Foot,U).GetSafeNormal(SMALL_NUMBER,F);
	const FVector Knuckles=FMath::Lerp(-U+R*(.18+.60*Scan)+F*.2,Approach+FVector::CrossProduct(U,Approach)*.22,Stroke);
	Palm=FRotationMatrix::MakeFromZY(Shaft,Knuckles).ToQuat();
	SpadeOrientation=FRotationMatrix::MakeFromZX(Shaft,-R).ToQuat();
}

void UJTSMarsMixFocusController::PoseSpade(UStaticMeshComponent* Tool,const FVector& Hand, double WrapCenter)
{
	if (!Tool->GetStaticMesh()) return;
	const FBox Box=Tool->GetStaticMesh()->GetBoundingBox();
	const double Scale=Tool->GetComponentScale().Z;
	SpadeLength=Box.Max.Z*Scale;
	ShaftGrip=WrapCenter;
	const double Offset=LastPoseTime>=0 ? GripOffset : ShaftGrip;
	const FQuat Frame=LastPoseTime>=0 ? SpadeOrientation :
		FRotationMatrix::MakeFromZX(GetOwner()->GetActorForwardVector()+GetOwner()->GetActorUpVector()*.67,-GetOwner()->GetActorRightVector()).ToQuat();
	Tool->SetWorldLocationAndRotation(Hand-Frame.GetAxisZ()*Offset,Frame);
}

// Cosmetic trajectory only. No client collision or subsequent input can change the committed mask.
void AJTSMarsEcoStation::MulticastSpade_Implementation(APawn* Pawn,FVector Target)
{
	if (GetNetMode()==NM_DedicatedServer || !IsValid(Pawn) || !ShovelMesh || !IsValid(Hub)) return;
	const bool Toss=Kind==EJTSEcoPort::Rock;
	auto* Planet=GetAttachParentActor();
	const FVector Up=Planet?(Target-Planet->GetActorLocation()).GetSafeNormal():Pawn->GetActorUpVector();
	const FVector Forward=FVector::VectorPlaneProject(Target-Pawn->GetActorLocation(),Up).GetSafeNormal();
	const FVector Aim=Forward.IsNearlyZero()?Pawn->GetActorForwardVector():Forward;
	const FVector Normal=Toss?Body->GetUpVector():Up;
	// Aim down the slope to clear the short edge even on the uppermost cell.
	const FVector Run=FVector::VectorPlaneProject(Normal,Up).GetSafeNormal();
	const FVector Out=Run.IsNearlyZero()?Aim:Run;
	if (auto* Focus=Pawn->FindComponentByClass<UJTSMarsMixFocusController>())
		Focus->StartSpadeStroke(Target,Normal,Out,Toss);
	auto* Stone=Toss?Prop<UStaticMeshComponent>(this,Body->GetStaticMesh()):nullptr;
	const FTransform Rest=Body->GetComponentTransform();
	if (Stone) Stone->SetWorldTransform(Rest);
	const auto* FX=Hub->Presentation.Get();
	auto* Dust=Prop<UInstancedStaticMeshComponent>(this,FX->DustGrain);
	if (FX->DustMaterial) Dust->SetMaterial(0,FX->DustMaterial);
	const double Start=GetWorld()->GetTimeSeconds();
	auto Timer=MakeShared<FTimerHandle>();
	auto Animate=[this,Timer,Start,Target,Up,Out,Normal,Rest,Stone,Dust,
		Previous=Target,Hit=false,Launched=false]() mutable
	{
		const double T=GetWorld()->GetTimeSeconds()-Start;
		const double Lift=FMath::SmoothStep(.26,.58,T);
		const double Snap=FMath::SmoothStep(.48,.68,T);
		const FVector Rise=Normal*(Lift*44.)+Out*(Snap*26.);
		if (!Launched && T>=.26)
		{
			Launched=true;
			if (ShovelSound) UGameplayStatics::PlaySoundAtLocation(this,ShovelSound,Target,.9f);
		}
		const double Age=T-.26;
		Dust->ClearInstances();
		if (Age>=0 && Age<.55)
		{
			FRandomStream R(101);
			for (int32 I=0;I<36;++I)
			{
				const FVector P=Target+(Normal*R.FRandRange(60,140)+R.VRand()*53.-Up*(185.5*Age))*Age;
				if (((P-Target)|Normal)>0) Dust->AddInstance(FTransform(FQuat::Identity,P,FVector(.042*(1.-Age/.55))),true);
			}
		}
		if (Stone && !Hit)
		{
			const double Flight=FMath::Max(0.,T-.68);
			const FVector P=Target+Rise+(Out*680.+Up*(245.-185.5*Flight))*Flight;
			FHitResult Contact;
			FCollisionQueryParams Params(SCENE_QUERY_STAT(EcoLanding),true,this);
			Hit=Flight>.7 && GetWorld()->LineTraceSingleByChannel(Contact,Previous,P,ECC_WorldStatic,Params);
			Stone->SetWorldLocationAndRotation(Hit?Contact.ImpactPoint:P,FQuat(Up.Cross(Out),Flight*6.)*Rest.GetRotation());
			Previous=P;
			if (Hit && ShovelSound) UGameplayStatics::PlaySoundAtLocation(this,ShovelSound,Contact.ImpactPoint,.65f,.74f);
		}
		if (T>=(Stone?3.25:1.))
		{
			if (Stone) Stone->DestroyComponent();
			Dust->DestroyComponent();
			GetWorldTimerManager().ClearTimer(*Timer);
		}
	};
	GetWorldTimerManager().SetTimer(*Timer,FTimerDelegate::CreateWeakLambda(this,MoveTemp(Animate)),.016f,true);
}
