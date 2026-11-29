#include "space/Planets/Mars/JTSMarsUndergroundVisuals.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "Net/UnrealNetwork.h"
#include "space/Core/JTSGameState.h"

namespace
{
	void ConfigureDecorativeMesh(UStaticMeshComponent* Mesh, USceneComponent* Root)
	{
		Mesh->SetupAttachment(Root);
		Mesh->SetCollisionProfileName(TEXT("NoCollision"));
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetCastShadow(false);
		Mesh->SetAffectDynamicIndirectLighting(false);
		Mesh->SetAffectDistanceFieldLighting(false);
		Mesh->SetVisibleInRayTracing(false);
		Mesh->SetEmissiveLightSource(false);
	}

	void ConfigureLocalLight(UPointLightComponent* Light, float Radius, float Intensity, bool bShadows)
	{
		Light->SetMobility(EComponentMobility::Movable);
		Light->SetAttenuationRadius(Radius);
		Light->SetIntensity(Intensity);
		Light->SetCastShadows(bShadows);
		Light->SetIndirectLightingIntensity(0.f);
		Light->SetVolumetricScatteringIntensity(0.f);
	}

	double SignalTime(const UWorld* World)
	{
		const auto* State = World->GetGameState<AJTSGameState>();
		return State ? State->GetSynchronizedServerTimeSeconds() : World->GetTimeSeconds();
	}

	bool HasFlag(const TWeakObjectPtr<AJTSGameState>& State, FName Flag)
	{
		return State.IsValid() && !Flag.IsNone() && State->FacilityFlagIds.Contains(Flag);
	}
}

AJTSDoorNeonSign::AJTSDoorNeonSign()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Frame = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Frame"));
	Neon = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Neon"));
	Glyph = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Glyph"));
	ConfigureDecorativeMesh(Frame, GetRootComponent());
	ConfigureDecorativeMesh(Neon, GetRootComponent());
	ConfigureDecorativeMesh(Glyph, GetRootComponent());
	WallWash = CreateDefaultSubobject<UPointLightComponent>(TEXT("WallWash"));
	WallWash->SetupAttachment(GetRootComponent());
	ConfigureLocalLight(WallWash, 260.f, 85.f, true);
}

void AJTSDoorNeonSign::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	CreateSignalSlots();
	GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
	BindGameState(GetWorld()->GetGameState());
}

void AJTSDoorNeonSign::EndPlay(EEndPlayReason::Type Reason)
{
	GetWorld()->GameStateSetEvent.RemoveAll(this);
	if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

void AJTSDoorNeonSign::BindGameState(AGameStateBase* NewState)
{
	if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
	GameState = Cast<AJTSGameState>(NewState);
	if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshSignal);
	RefreshSignal();
}

void AJTSDoorNeonSign::CreateSignalSlots()
{
	if (ClearedFlags.IsEmpty()) return;
	if (!ensureMsgf(Neon->GetStaticMesh() && ClearedFlags.Num() == Neon->GetInstanceCount(),
		TEXT("%s needs a neon mesh and one flag per instance"), *GetName())) return;

	// The authored instances and wash supply the geometry and lighting defaults for every slot.
	for (int32 Index = 0; Index < ClearedFlags.Num(); ++Index)
	{
		FTransform SlotTransform;
		Neon->GetInstanceTransform(Index, SlotTransform);
		auto* Mesh = NewObject<UStaticMeshComponent>(this, NAME_None, RF_Transient);
		ConfigureDecorativeMesh(Mesh, Neon);
		Mesh->SetStaticMesh(Neon->GetStaticMesh());
		Mesh->SetMaterial(0, Neon->GetMaterial(0));
		Mesh->SetRelativeTransform(SlotTransform);
		Mesh->RegisterComponent();
		SlotMeshes.Add(Mesh);

		auto* Wash = NewObject<UPointLightComponent>(this, NAME_None, RF_Transient, WallWash.Get());
		Wash->SetupAttachment(GetRootComponent());
		const FVector SlotCenter = Neon->GetRelativeTransform().TransformPosition(SlotTransform.GetLocation());
		Wash->SetRelativeLocation(WallWash->GetRelativeLocation() + SlotCenter);
		Wash->SetIntensity(WallWash->Intensity / ClearedFlags.Num());
		Wash->RegisterComponent();
		SlotWashes.Add(Wash);
	}
	Neon->SetVisibility(false);
	WallWash->SetVisibility(false);
}

const UStaticMeshComponent* AJTSDoorNeonSign::GetNeonSlot(int32 Index) const
{
	return SlotMeshes.IsValidIndex(Index) ? SlotMeshes[Index].Get() : nullptr;
}

const UPointLightComponent* AJTSDoorNeonSign::GetWallWashSlot(int32 Index) const
{
	return SlotWashes.IsValidIndex(Index) ? SlotWashes[Index].Get() : nullptr;
}

void AJTSDoorNeonSign::RefreshSignal()
{
	if (!SlotMeshes.IsEmpty())
	{
		for (int32 Index = 0; Index < SlotMeshes.Num(); ++Index)
		{
			const bool bCleared = HasFlag(GameState, ClearedFlags[Index]);
			auto* Material = bCleared ? ClearedMaterial.Get() : LockedMaterial.Get();
			SlotMeshes[Index]->SetMaterial(0, Material ? Material : Neon->GetMaterial(0));
			SlotWashes[Index]->SetLightColor(bCleared ? ClearedColor : LockedColor);
		}
		return;
	}
	const bool bCleared = HasFlag(GameState, ClearedFlag);
	if (auto* Material = bCleared ? ClearedMaterial.Get() : LockedMaterial.Get()) Neon->SetMaterial(0, Material);
	WallWash->SetLightColor(bCleared ? ClearedColor : LockedColor);
}

AJTSControlBeaconLight::AJTSControlBeaconLight()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
	Lens = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Lens"));
	ConfigureDecorativeMesh(Lens, GetRootComponent());
	LocalLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("LocalLight"));
	LocalLight->SetupAttachment(GetRootComponent());
	ConfigureLocalLight(LocalLight, 500.f, LitIntensity, true);
}

void AJTSControlBeaconLight::BeginPlay()
{
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	GetWorld()->GameStateSetEvent.AddUObject(this, &ThisClass::BindGameState);
	BindGameState(GetWorld()->GetGameState());
}

void AJTSControlBeaconLight::EndPlay(EEndPlayReason::Type Reason)
{
	GetWorld()->GameStateSetEvent.RemoveAll(this);
	GetWorldTimerManager().ClearTimer(PulseTimer);
	if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
	Super::EndPlay(Reason);
}

void AJTSControlBeaconLight::BindGameState(AGameStateBase* NewState)
{
	if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.RemoveAll(this);
	GameState = Cast<AJTSGameState>(NewState);
	if (auto* State = GameState.Get()) State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshSignal);
	RefreshSignal();
}

void AJTSControlBeaconLight::RefreshSignal()
{
	auto& Timers = GetWorldTimerManager();
	Timers.ClearTimer(PulseTimer);
	const bool bOnline = HasFlag(GameState, RestartedFlag);
	const double Period = FMath::Max(.2f, PulsePeriod);
	const double Phase = FMath::Fmod(FMath::Fmod(SignalTime(GetWorld()) + PulseOffset, Period) + Period, Period);
	const double BrightTime = Period * .55;
	const bool bBright = Phase < BrightTime;
	auto* Material = bOnline ? OnlineMaterial.Get() : bBright ? OfflineMaterial.Get() : DimMaterial.Get();
	if (Material) Lens->SetMaterial(0, Material);
	LocalLight->SetLightColor(bOnline ? OnlineColor : OfflineColor);
	LocalLight->SetIntensity(bOnline || bBright ? LitIntensity : 0.f);
	if (!bOnline)
	{
		const double Delay = (bBright ? BrightTime : Period) - Phase;
		Timers.SetTimer(PulseTimer, this, &ThisClass::RefreshSignal, FMath::Max(.01f, float(Delay)), false);
	}
}

AJTSFaultyFlickerLight::AJTSFaultyFlickerLight()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	FlashLight = CreateDefaultSubobject<UPointLightComponent>(TEXT("FlashLight"));
	SetRootComponent(FlashLight);
	ConfigureLocalLight(FlashLight, 2400.f, 12000.f, true);
	FlashLight->SetVisibility(false);
}

void AJTSFaultyFlickerLight::BeginPlay()
{
	Super::BeginPlay();
	if (HasAuthority()) ScheduleBurst();
	RefreshPulse();
}

void AJTSFaultyFlickerLight::EndPlay(EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(BurstTimer);
	GetWorldTimerManager().ClearTimer(PulseTimer);
	Super::EndPlay(Reason);
}

double AJTSFaultyFlickerLight::GetSignalTime() const
{
	return SignalTime(GetWorld());
}

void AJTSFaultyFlickerLight::ScheduleBurst(float Delay)
{
	const float MinIdle = FMath::Max(.1f, IdleSeconds.Min);
	const float Idle = FMath::FRandRange(MinIdle, FMath::Max(MinIdle, IdleSeconds.Max));
	GetWorldTimerManager().SetTimer(BurstTimer, this, &ThisClass::StartBurst, Idle + Delay, false);
}

void AJTSFaultyFlickerLight::StartBurst()
{
	const double Start = GetSignalTime();
	const float MinBurst = FMath::Max(.05f, BurstSeconds.Min);
	const float Duration = FMath::FRandRange(MinBurst, FMath::Max(MinBurst, BurstSeconds.Max));
	BurstWindow = FVector2D(Start, Start + Duration);
	ForceNetUpdate();
	RefreshPulse();
	ScheduleBurst(Duration);
}

void AJTSFaultyFlickerLight::RefreshPulse()
{
	if ((!HasActorBegunPlay() && !IsActorBeginningPlay()) || GetNetMode() == NM_DedicatedServer) return;
	auto& Timers = GetWorldTimerManager();
	Timers.ClearTimer(PulseTimer);
	const double Now = GetSignalTime();
	const double Age = Now - BurstWindow.X;
	constexpr double PulseLength = .105;
	constexpr double LitLength = .069;
	const double Phase = FMath::Fmod(FMath::Max(0., Age), PulseLength);
	const bool bLit = Age >= 0. && Now < BurstWindow.Y && Phase < LitLength;
	FlashLight->SetVisibility(bLit);
	if (Now < BurstWindow.Y)
	{
		const double Next = Age < 0. ? BurstWindow.X : Now + (bLit ? LitLength : PulseLength) - Phase;
		const float Delay = float(FMath::Min(Next, BurstWindow.Y) - Now);
		Timers.SetTimer(PulseTimer, this, &ThisClass::RefreshPulse, FMath::Max(.006f, Delay), false);
	}
}

void AJTSFaultyFlickerLight::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSFaultyFlickerLight, BurstWindow);
}
