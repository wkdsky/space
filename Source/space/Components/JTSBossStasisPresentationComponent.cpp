#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/DecalComponent.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sound/SoundBase.h"
#include "Components/AudioComponent.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "NiagaraComponent.h"

UJTSBossStasisPresentationComponent::UJTSBossStasisPresentationComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetCollisionEnabled(ECollisionEnabled::NoCollision);
	SetGenerateOverlapEvents(false);
	SetCanEverAffectNavigation(false);
}

void UJTSBossStasisPresentationComponent::BeginPlay()
{
	Super::BeginPlay();
	auto* Boss = Cast<AJTSPlanetBoss>(GetOwner());
	if (!Boss || !Boss->Mesh->DoesSocketExist(CollarSocket)) return;
	// The imported skin includes the collar on a dedicated bone. Draw only its detachable replacement.
	Boss->Mesh->HideBoneByName(Boss->Mesh->GetSocketBoneName(CollarSocket), PBO_None);
	SetAbsolute(false, false, true);
	AttachToComponent(Boss->Mesh, FAttachmentTransformRules::SnapToTargetIncludingScale, CollarSocket);
	BodyScale = Boss->Mesh->GetComponentScale().X;
	SetWorldScale3D(FVector(BodyScale));
	SetRelativeRotation(SocketCorrection);
	if (GetNetMode() == NM_DedicatedServer) return;
	if (ShellOcclusion)
		BodyShadow = UGameplayStatics::SpawnDecalAttached(ShellOcclusion, FVector(12, 236, 397) * BodyScale,
			Boss->GetRootComponent(), NAME_None, FVector::ZeroVector, FRotator(-90, 0, 0));
	if (!MistMesh || !MistMaterial) return;
	for (const FTransform& Pose : MistLayers)
	{
		auto* Layer = NewObject<UStaticMeshComponent>(Boss);
		Layer->SetupAttachment(Boss->GetRootComponent());
		Layer->SetRelativeTransform(Pose * FTransform(FQuat::Identity, FVector::ZeroVector, FVector(BodyScale)));
		Layer->SetStaticMesh(MistMesh);
		Layer->SetMaterial(0, MistMaterial);
		Layer->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Layer->SetGenerateOverlapEvents(false);
		Layer->SetCanEverAffectNavigation(false);
		Layer->SetCastShadow(false);
		Layer->RegisterComponent();
		Mist.Add(Layer);
	}
}

void UJTSBossStasisPresentationComponent::Refresh(bool bPresent, EJTSBossAction Action)
{
	const bool bAlive = bPresent && Action != EJTSBossAction::Death;
	SetVisibility(bPresent && !bHandedOff);
	if (BodyShadow.IsValid()) BodyShadow->SetVisibility(bAlive);
	if (!bPresent && HasBegunPlay())
	{
		ClearEffects();
		StopFields();
		SetChainsLive(false);
		LastPresentation = -1;
	}
	if (!bPresent || !HasBegunPlay() || (bAlive && GetNetMode() == NM_DedicatedServer)) return;
	auto* Mesh = CastChecked<AJTSPlanetBoss>(GetOwner())->Mesh.Get();
	if (Action == EJTSBossAction::IdleDormant)
	{
		Mesh->SetScalarParameterValueOnMaterials(TEXT("Phase2"), 0);
		Mesh->SetScalarParameterValueOnMaterials(TEXT("DeathFade"), 0);
		Mesh->SetScalarParameterValueOnMaterials(TEXT("BroodPulse"), 0);
	}
	const auto* Combat = CastChecked<AJTSPlanetBoss>(GetOwner())->Combat.Get();
	// Several properties in one replication bunch can refresh the same single-node animation.
	// Re-align its markers each time, but schedule the cue and projections only once.
	if (Action == EJTSBossAction::CrossCombo || Action == EJTSBossAction::AnchorSlingshot)
	{
		if (const auto* Attack = Combat->Attacks.Find(Action))
		{
			const float Time = Combat->GetActionElapsed();
			const float Marker = Action == EJTSBossAction::CrossCombo ? 1.02f : 1.2f;
			const float Rate = Marker / Attack->Windup;
			Mesh->SetPlayRate(Time < Attack->Windup ? Rate : 1.f);
			Mesh->SetPosition(Time < Attack->Windup ? Time * Rate : Marker + Time - Attack->Windup, false);
		}
	}
	if (PresentedAction == Action && LastPresentation == Combat->GetActionStart()) return;
	LastPresentation = Combat->GetActionStart();
	const bool bTetherBroken = Action == EJTSBossAction::Stagger && PresentedAction == EJTSBossAction::AnchorSlingshot
		&& Combat->GetSecondAim().IsZero();
	PresentedAction = Action;
	ClearEffects();
	if (bTetherBroken) PlayCue(SlingBreakCue, GetComponentLocation(), .59f, Combat->GetActionElapsed());
	Mesh->SetScalarParameterValueOnMaterials(TEXT("MeleeLight"), 0);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("StasisPower"), 1);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("EyePower"), 1);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("SeamPressure"), 0);
	if (!bAlive)
	{
		SetChainsLive(false);
		StartDeath();
		return;
	}
	PresentAction(Action);
}

void UJTSBossStasisPresentationComponent::Schedule(float Delay, TFunction<void()> Callback)
{
	if (Delay <= 0) { Callback(); return; }
	GetWorld()->GetTimerManager().SetTimer(ActionTimers.AddDefaulted_GetRef(),
		FTimerDelegate::CreateWeakLambda(this, [Fn = MoveTemp(Callback)] { Fn(); }), Delay, false);
}

void UJTSBossStasisPresentationComponent::ClearEffects()
{
	GetWorld()->GetTimerManager().ClearTimer(MotionTimer);
	ResetTransition();
	Beams.Reset();
	WaveLights.Reset();
	for (auto& Timer : ActionTimers) GetWorld()->GetTimerManager().ClearTimer(Timer);
	ActionTimers.Reset();
	for (auto& Sound : ActionSounds) if (Sound.IsValid()) Sound->FadeOut(.055f, 0);
	ActionSounds.Reset();
	for (auto& C : Effects) if (C.IsValid()) C->DestroyComponent();
	Effects.Reset();
}

void UJTSBossStasisPresentationComponent::EndPlay(const EEndPlayReason::Type Reason)
{
	ClearEffects();
	SetChainsLive(false);
	StopFields();
	Super::EndPlay(Reason);
}

UStaticMeshComponent* UJTSBossStasisPresentationComponent::Effect(EEffect Mode, const FVector& Point,
	const FQuat& Rotation, const FVector& Size, const FLinearColor& Color, float Duration)
{
	if (GetNetMode() == NM_DedicatedServer || !EffectMaterial || !ProjectionMesh) return nullptr;
	auto* C = NewObject<UStaticMeshComponent>(GetOwner());
	C->SetStaticMesh(Mode == EEffect::Mist ? MistMesh.Get() : ProjectionMesh.Get());
	C->SetWorldTransform(FTransform(Rotation, Point, Size / 100.));
	C->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	C->SetGenerateOverlapEvents(false);
	C->SetCanEverAffectNavigation(false);
	C->SetCastShadow(false);
	auto* Mat = UMaterialInstanceDynamic::Create(EffectMaterial, C);
	Mat->SetScalarParameterValue(TEXT("Mode"), static_cast<float>(Mode));
	Mat->SetScalarParameterValue(TEXT("StartSec"), GetWorld()->GetTimeSeconds());
	Mat->SetScalarParameterValue(TEXT("Lifetime"), Duration);
	Mat->SetVectorParameterValue(TEXT("Tint"), Color);
	C->SetMaterial(0, Mat);
	C->RegisterComponent();
	Effects.Add(C);
	if (Duration > 0)
	{
		FTimerHandle Removal;
		GetWorld()->GetTimerManager().SetTimer(Removal,
			FTimerDelegate::CreateWeakLambda(C, [C] { C->DestroyComponent(); }), Duration, false);
	}
	return C;
}

void UJTSBossStasisPresentationComponent::PresentAction(EJTSBossAction Action)
{
	using A = EJTSBossAction;
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	auto* Mesh = Boss->Mesh.Get();
	const auto* Combat = Boss->Combat.Get();
	const auto* Rules = Boss->FindComponentByClass<UJTSBossStasisCombatComponent>();
	if (!Rules) return;
	const bool bStun = Action == A::Stagger;
	const bool bSecond = Rules->IsPhaseTwo() && Action != A::IdleDormant && Action != A::Phase2Transform;
	SetPhaseLight(bSecond ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("ChainCharge"), bSecond ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("RainFlash"), Action == A::CrystalRain ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("BroodPulse"), Action == A::BroodSpawn ? 1.f : 0.f);
	SetChainsLive((bSecond && !bStun) || Action == A::ScissorSweep);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("ChargeEyes"), Action == A::Charge ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("WhipLight"), Action == A::LightningWhip ? .56f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("VentLight"), Action == A::CryoBlast || Action == A::AnchorSlingshot ? 1.f : 0.f);
	Mesh->SetScalarParameterValueOnMaterials(TEXT("SweepLight"), Action == A::ScissorSweep ? .34f : 0.f);
	const FVector Center = Boss->GetActorLocation();
	const FQuat Pose = Boss->GetActorQuat();
	const FVector Up = Boss->GetActorUpVector(), Forward = Boss->GetActorForwardVector();
	const FVector Floor = Center;
	const float Elapsed = Combat->GetActionElapsed();
	if (bStun || Action == A::Phase2Transform)
	{
		if (bStun) PresentStagger();
		else PresentMolt();
		return;
	}
	const auto* Attack = Combat->Attacks.Find(Action);
	if (Attack && Rules->IsMelee(Action))
	{
		PresentMelee(Action, *Attack);
		return;
	}
	if (!Attack) return;
	if (Action == A::BroodSpawn)
	{
		// Forefeet absorb the recoil at the bottom of the baked 3.46 s downswing.
		CueAt(3.46f - Elapsed, Cues.FindRef(Action), Floor + Forward * (235 * BodyScale), .62f);
		return;
	}
	if (bSecond)
	{
		PresentPhaseTwo(Action);
		return;
	}
	const float Windup = Attack->Windup;
	if (Action == A::LightningWhip)
	{
		// The imported WhipImpact marker is at 1.29 s. Replay the strike for the second lock.
		const bool bDouble = !Combat->GetSecondAim().IsZero();
		constexpr float Repeat = UJTSBossStasisCombatComponent::FollowupDelay;
		const float Rate = 1.29f / Windup;
		const float Restart = Windup + .14f;
		Mesh->SetPlayRate(Rate);
		Mesh->SetPosition((Elapsed - (bDouble && Elapsed >= Restart ? Repeat : 0.f)) * Rate, false);
		if (bDouble && Elapsed < Restart)
			Schedule(Restart - Elapsed, [Mesh, Rate, Combat]
			{
				Mesh->SetPosition((Combat->GetActionElapsed() - UJTSBossStasisCombatComponent::FollowupDelay) * Rate, false);
			});
		for (int32 I = 0; I < (bDouble ? 2 : 1); ++I)
		{
			const FVector Aim = I ? Combat->GetSecondAim() : Combat->GetAttackAim();
			const FVector Dir = FVector::VectorPlaneProject(Aim - Center, Up).GetSafeNormal(UE_SMALL_NUMBER, Forward);
			const float Left = I * Repeat + Windup - Elapsed;
			const float Reach = Attack->Reach;
			const FVector Point = Floor + Dir * (Reach * .5);
			const FQuat Frame = FRotationMatrix::MakeFromXZ(Dir, Up).ToQuat();
			CueAt(Left, Cues.FindRef(Action), Point + Dir * (.19 * Reach), .65f);
			if (Left <= 0) continue;
			Schedule(Left, [this, Point, Dir, Up, Frame, Reach]
			{
				const FVector Contact = Point + Dir * (.19 * Reach);
				PlayParticles(WhipImpact, Contact, Frame);
				Glint(Contact + Up * (84 * BodyScale), FLinearColor(.46f,.21f,1), 528, 6, .32f);
			});
		}
		for (const FName Bone : ArcBones)
		{
			if (!Bone.ToString().EndsWith(TEXT("_L"))) continue;
			if (auto* FX = Particles(WhipCharge, FVector::ZeroVector, FRotator(0,-90,0).Quaternion(), FVector::OneVector, Bone))
				Effects.Add(FX);
		}
	}
	if (Action == A::ScissorSweep)
	{
		CueAt(Windup - .33f - Elapsed, ChainLiftCue, Center, .48f);
		CueAt(Windup - Elapsed, Cues.FindRef(Action), Center + Forward * (Attack->Reach * .6), .58f);
		StartWhips();
	}
	if (Action == A::Charge)
	{
		ScheduleFootfalls(*Attack);
	}
	if (Action == A::CryoBlast)
	{
		const float Radius = Attack->Reach;
		if (Elapsed > Windup + 1.5f) return;
		Schedule(Windup - Elapsed, [this, Boss, Rules, Pose, Up, Radius, Center, Windup]
		{
			const float Age = FMath::Max(0.f, Boss->Combat->GetActionElapsed() - Windup);
			const FVector Vent = Boss->Mesh->GetSocketLocation(Rules->WaistSocket);
			const FVector Ground = FVector::PointPlaneProject(Vent, Center, Up);
			PlayCue(Cues.FindRef(EJTSBossAction::CryoBlast), Vent, .53f, Age);
			PlayParticles(CryoBlastBurst, Vent, Pose, Age);
			PlayParticles(CryoGroundSurge, Ground + Up * 14, Pose, Age);
			GroundMark(FrostFront, Ground, Pose, Radius * 2.36f, Radius * 2.36f, 1.52f, FLinearColor::White, UE_PI, Age);
			if (Age < .25f) Glint(Vent, FLinearColor(.11f,.57f,1), 1050 * BodyScale, 5.8f, .74f);
		});
	}
}

void UJTSBossStasisPresentationComponent::ShowHatch(FName Socket)
{
	if (GetNetMode() == NM_DedicatedServer || PresentedAction == EJTSBossAction::Death) return;
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	PlayParticles(BroodHatchPop, Boss->Mesh->GetSocketLocation(Socket), Boss->GetActorQuat());
}
