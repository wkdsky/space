#include "space/Planets/Mars/JTSMarsBioDevices.h"

#include "Components/BoxComponent.h"
#include "Components/LocalFogVolumeComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SphereComponent.h"
#include "Components/SplineComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/GameStateBase.h"
#include "space/Core/JTSGameState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/Facility/JTSInteriorZone.h"

namespace
{
const FName B1Restarting(TEXT("Mars_B1_Restarting"));
const FName B1Restarted(TEXT("Mars_B1_Restarted"));
const FName B2Restarting(TEXT("Mars_B2_Restarting"));
const FName B2Restarted(TEXT("Mars_B2_Restarted"));

constexpr float DeviceInterval = .1f;
constexpr float WorkLightRange = 1200.f;
constexpr float TrapLureRange = 1500.f;
constexpr float TrapBurnRange = 350.f;
constexpr float TrapDamagePerSecond = 5.f;
constexpr float BarrierDamagePerHit = 25.f;
constexpr int32 BarrierHits = 13;

UJTSMarsPerceptionSubsystem* Perception(const AActor* Actor)
{
    return Actor->GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
}

bool HasUndergroundPower(const AActor* Actor)
{
    const auto* System = Perception(Actor);
    return System && System->HasUndergroundPower();
}

FText UndergroundPowerPrompt()
{
    return NSLOCTEXT("JTS", "MarsGreenhousePowerRequired", "需要 BM 地下主电源");
}

void SpawnSporeFog(AActor* Source, TSubclassOf<AJTSSporeFogCloud> FogClass)
{
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    Source->GetWorld()->SpawnActor<AJTSSporeFogCloud>(
        FogClass ? FogClass.Get() : AJTSSporeFogCloud::StaticClass(), Source->GetActorLocation(), Source->GetActorRotation(), Params);
}
}

AJTSMarsTimedDevice::AJTSMarsTimedDevice()
{
    bReplicates = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Root")));
}

void AJTSMarsTimedDevice::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority()) return;
    UpdateDevice();
    GetWorldTimerManager().SetTimer(DeviceTimer, this, &ThisClass::UpdateDevice, DeviceInterval, true);
}

void AJTSMarsTimedDevice::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(DeviceTimer);
    Super::EndPlay(Reason);
}

double AJTSMarsTimedDevice::GetServerTime() const
{
    const auto* State = GetWorld()->GetGameState();
    return State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
}

AJTSMarsInteractableDevice::AJTSMarsInteractableDevice()
{
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
}

FVector AJTSMarsInteractableDevice::GetDeviceInteractionPoint() const
{
    return Mesh->GetComponentLocation();
}

bool AJTSMarsInteractableDevice::CanInteract_Implementation(APawn* Pawn) const
{
    const FVector Target = GetDeviceInteractionPoint();
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Cast<AJTSCharacter>(Pawn)) || Pawn->GetWorld() != GetWorld()
        || FVector::DistSquared(Pawn->GetActorLocation(), Target) > FMath::Square(300.f)) return false;

    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsDeviceInteraction), true, Pawn);
    return !GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), Target, ECC_Visibility, Query)
        || Hit.GetActor() == this;
}

AJTSSporeFogCloud::AJTSSporeFogCloud()
{
    bReplicates = true;
    Bounds = CreateDefaultSubobject<USphereComponent>(TEXT("Bounds"));
    SetRootComponent(Bounds);
    Bounds->InitSphereRadius(Radius);
    Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
    Visual->SetupAttachment(Bounds);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FogVolume = CreateDefaultSubobject<ULocalFogVolumeComponent>(TEXT("FogVolume"));
    FogVolume->SetupAttachment(Bounds);
    FogVolume->SetRelativeScale3D(FVector(Radius / ULocalFogVolumeComponent::GetBaseVolumeSize()));
    FogVolume->RadialFogExtinction = 1.35f;
    FogVolume->HeightFogExtinction = .3f;
    FogVolume->FogAlbedo = FLinearColor(.69f, .76f, .39f);
}

void AJTSSporeFogCloud::BeginPlay()
{
    Super::BeginPlay();
    Visual->SetVisibility(false, true);
    if (auto* System = Perception(this)) System->RegisterFog(this, Radius, 1.f);
    if (HasAuthority()) SetLifeSpan(Lifetime);
}

void AJTSSporeFogCloud::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* System = Perception(this)) System->UnregisterFog(this);
    Super::EndPlay(Reason);
}

void AJTSMyceliumBarrier::BeginPlay()
{
    Super::BeginPlay();
    if (!HasAuthority()) return;
    Health->SetMaxHealth(BarrierDamagePerHit * BarrierHits);
    Health->OnDeath.AddDynamic(this, &ThisClass::SpawnFog);
}

bool AJTSMyceliumBarrier::BlocksAttackInitiation_Implementation(APawn* Pawn) const
{
    const auto* Character = Cast<AJTSCharacter>(Pawn);
    return !Character || Character->GetInventoryComponent()->GetActiveItemId() != EJTSItemId::Pickaxe;
}

float AJTSMyceliumBarrier::ApplyPickaxeContact(APawn* Pawn)
{
    if (!HasAuthority() || !CanReceiveMeleeHit_Implementation(Pawn)) return 0;
    return Health->ApplyDamage(BarrierDamagePerHit, Pawn->GetController(), Pawn, true);
}

void AJTSMyceliumBarrier::ReceiveMeleeHit_Implementation(APawn* Pawn, EJTSMeleeAttackType Type)
{
    if (Type == EJTSMeleeAttackType::Tool) ApplyPickaxeContact(Pawn);
}

float AJTSMyceliumBarrier::TakeDamage(float Damage, const FDamageEvent&, AController*, AActor* Causer)
{
    return Damage > 0 && FMath::IsFinite(Damage) ? ApplyPickaxeContact(Cast<APawn>(Causer)) : 0;
}

void AJTSMyceliumBarrier::SpawnFog(AController*, AActor*)
{
    SpawnSporeFog(this, FogClass);
}

AJTSSporeSac::AJTSSporeSac()
{
    Bounds = CreateDefaultSubobject<USphereComponent>(TEXT("Bounds"));
    Bounds->SetupAttachment(GetRootComponent());
    Bounds->InitSphereRadius(35.f);
    Bounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    Bounds->SetCollisionObjectType(ECC_WorldDynamic);
    Bounds->SetCollisionResponseToAllChannels(ECR_Ignore);
    Bounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);

    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
    Mesh->SetupAttachment(Bounds);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Health = CreateDefaultSubobject<UJTSHealthComponent>(TEXT("Health"));
}

void AJTSSporeSac::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        Health->SetMaxHealth(1.f);
        Health->OnDeath.AddDynamic(this, &ThisClass::Burst);
    }
    OnRep_Burst();
}

void AJTSSporeSac::BurstAlongRoll(const AJTSPlanetSurfaceCreature* Roller, const FVector& Start, const FVector& End,
    float RollRadius, const AActor* HitRack)
{
    if (!Roller->HasAuthority()) return;
    for (TActorIterator<AJTSSporeSac> It(Roller->GetWorld()); It; ++It)
    {
        if (It->bBurst) continue;
        const FVector Center = It->Bounds->GetComponentLocation();
        if (HitRack && It->IsAttachedTo(HitRack) && FVector::DistSquared(Center, End) <= FMath::Square(400.f))
        {
            It->Health->ApplyDamage(It->Health->GetMaxHealth(), nullptr, nullptr, true);
            continue;
        }
        const FVector Closest = FMath::ClosestPointOnSegment(Center, Start, End);
        if (FVector::DistSquared(Center, Closest) > FMath::Square(RollRadius + It->Bounds->GetScaledSphereRadius())) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsRollSporeSac), true, Roller);
        Query.AddIgnoredActor(*It);
        if (!Roller->GetWorld()->LineTraceTestByChannel(Closest, Center, ECC_Visibility, Query))
            It->Health->ApplyDamage(It->Health->GetMaxHealth(), nullptr, nullptr, true);
    }
}

void AJTSSporeSac::Burst(AController*, AActor*)
{
    if (!HasAuthority() || bBurst) return;
    bBurst = true;
    RegrowAt = GetWorld()->GetTimeSeconds() + 180;
    OnRep_Burst();
    const FVector Center = Bounds->GetComponentLocation();
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)
            || FVector::DistSquared(It->GetActorLocation(), Center) > FMath::Square(BlastRadius)) continue;
        FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsSporeBlast), false, this);
        Query.AddIgnoredActor(*It);
        if (!GetWorld()->LineTraceTestByChannel(Center, It->GetActorLocation(), ECC_Visibility, Query))
            It->GetHealthComponent()->ApplyDamage(BlastDamage, nullptr, this);
    }
    SpawnSporeFog(this, FogClass);
    ForceNetUpdate();
}

void AJTSSporeSac::UpdateDevice()
{
    if (!bBurst)
    {
        if (ProximityRadius <= 0.f) return;
        for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
        {
            if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(*It)
                || FVector::DistSquared(It->GetActorLocation(), Bounds->GetComponentLocation()) > FMath::Square(ProximityRadius)) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsSporeProximity), false, this);
            Query.AddIgnoredActor(*It);
            if (!GetWorld()->LineTraceTestByChannel(Bounds->GetComponentLocation(), It->GetActorLocation(), ECC_Visibility, Query))
            {
                Burst(nullptr, *It);
                break;
            }
        }
        return;
    }
    if (GetWorld()->GetTimeSeconds() < RegrowAt) return;
    auto* System = Perception(this);
    if (System && System->HasFacilityFlag(B1Restarted))
    {
        GetWorldTimerManager().ClearTimer(DeviceTimer);
        return;
    }
    Health->RestoreAuthoritativeHealth(Health->GetMaxHealth());
    bBurst = false;
    OnRep_Burst();
    ForceNetUpdate();
}

void AJTSSporeSac::OnRep_Burst()
{
    Mesh->SetVisibility(!bBurst, true);
    Bounds->SetCollisionEnabled(bBurst ? ECollisionEnabled::NoCollision : ECollisionEnabled::QueryOnly);
    SetCanBeDamaged(!bBurst);
}

void AJTSSporeSac::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSSporeSac, bBurst);
}

AJTSFluorescentGuide::AJTSFluorescentGuide()
{
    Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
    Light->SetupAttachment(GetRootComponent());
    Light->SetLightColor(FLinearColor(.25f, 1.f, .6f));
    Light->SetCastShadows(false);
    OnRep_Charged();
}

void AJTSFluorescentGuide::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Charged();
}

void AJTSFluorescentGuide::UpdateDevice()
{
    FJTSMarsLightTarget Lamp;
    const double Now = GetWorld()->GetTimeSeconds();
    // The actor pivot can be flush with the floor. Charge the visible guide lamp above it.
    if (auto* System = Perception(this); System && System->FindWaistLamp(Light->GetComponentLocation(), Lamp, this)) ChargedUntil = Now + 60;
    const bool bNext = Now < ChargedUntil;
    if (bCharged == bNext) return;
    bCharged = bNext;
    OnRep_Charged();
    ForceNetUpdate();
}

void AJTSFluorescentGuide::OnRep_Charged()
{
    Light->SetAttenuationRadius(bCharged ? 800.f : 300.f);
    Light->SetIntensity(bCharged ? 1200.f : UnchargedIntensity);
}

void AJTSFluorescentGuide::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSFluorescentGuide, bCharged);
}

AJTSWorkLight::AJTSWorkLight()
{
    bAlwaysRelevant = true;
    Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
    Light->SetupAttachment(GetRootComponent());
    Light->SetAttenuationRadius(WorkLightRange);
    Light->SetIntensity(5000.f);
    Light->SetVisibility(false);
}

bool AJTSWorkLight::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return CanInteract_Implementation(Pawn) && GetServerTime() >= ReadyAt;
}

FText AJTSWorkLight::GetInteractionPrompt_Implementation(APawn*) const
{
    if (bActive) return NSLOCTEXT("JTS", "MarsWorkLightActive", "工作灯闪烁中");
    if (GetServerTime() < ReadyAt) return NSLOCTEXT("JTS", "MarsWorkLightCooling", "工作灯冷却中");
    return NSLOCTEXT("JTS", "MarsWorkLightOn", "[E] 启动工作灯");
}

void AJTSWorkLight::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    ActiveUntil = GetServerTime() + 15;
    ReadyAt = ActiveUntil + 30;
    bActive = true;
    if (auto* System = Perception(this)) System->RegisterLightSource(this, EJTSMarsLight::WorkLight, WorkLightRange);
    OnRep_Active();
    ForceNetUpdate();
}

void AJTSWorkLight::UpdateDevice()
{
    if (!bActive || GetServerTime() < ActiveUntil) return;
    bActive = false;
    if (auto* System = Perception(this)) System->UnregisterLightSource(this);
    OnRep_Active();
    ForceNetUpdate();
}

void AJTSWorkLight::OnRep_Active()
{
    GetWorldTimerManager().ClearTimer(FlashTimer);
    Light->SetVisibility(bActive);
    if (bActive && GetNetMode() != NM_DedicatedServer)
        GetWorldTimerManager().SetTimer(FlashTimer, this, &ThisClass::Flash, .25f, true);
}

void AJTSWorkLight::Flash()
{
    Light->SetVisibility(!Light->IsVisible());
}

void AJTSWorkLight::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(FlashTimer);
    if (auto* System = Perception(this)) System->UnregisterLightSource(this);
    Super::EndPlay(Reason);
}

void AJTSWorkLight::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSWorkLight, bActive);
    DOREPLIFETIME(AJTSWorkLight, ReadyAt);
}

AJTSFlowingFogBand::AJTSFlowingFogBand()
{
    bAlwaysRelevant = true;
    Path = CreateDefaultSubobject<USplineComponent>(TEXT("Path"));
    Path->SetupAttachment(GetRootComponent());
    BandBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("BandBounds"));
    BandBounds->SetupAttachment(GetRootComponent());
    BandBounds->SetBoxExtent(FVector(200, 200, 200));
    BandBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Visual"));
    Visual->SetupAttachment(BandBounds);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Visual->SetVisibility(false);
    FogVolume = CreateDefaultSubobject<ULocalFogVolumeComponent>(TEXT("FogVolume"));
    FogVolume->SetupAttachment(BandBounds);
    FogVolume->SetRelativeScale3D(FVector(.52));
    FogVolume->RadialFogExtinction = 1.1f;
    FogVolume->HeightFogExtinction = .15f;
    FogVolume->FogAlbedo = FLinearColor(.66f, .74f, .48f);
    FogVolume->SetVisibility(false);
}

void AJTSFlowingFogBand::UpdateDevice()
{
    auto* System = Perception(this);
    const double Now = GetWorld()->GetTimeSeconds();
    const float PathLength = Path->GetSplineLength();
    const bool bShouldFlow = System && System->HasUndergroundPower() && PathLength > UE_SMALL_NUMBER
        && System->HasFacilityFlag(B1Restarting) && !System->HasFacilityFlag(B1Restarted);
    if (bShouldFlow && !bFlowing) StartedAt = Now;
    if (!bShouldFlow && !bFlowing) return;
    bFlowing = bShouldFlow;
    if (bFlowing)
    {
        const double Distance = (Now - StartedAt) * 200;
        const float Along = bLoopPath ? FMath::Fmod(Distance, double(PathLength)) : FMath::Min(Distance, double(PathLength));
        BandWorldTransform = Path->GetTransformAtDistanceAlongSpline(Along, ESplineCoordinateSpace::World);
    }
    OnRep_Band();
    ForceNetUpdate();
}

void AJTSFlowingFogBand::OnRep_Band()
{
    if (bFlowing) BandBounds->SetWorldTransform(BandWorldTransform);
    FogVolume->SetVisibility(bFlowing, true);
    if (auto* System = Perception(this))
    {
        if (bFlowing) System->RegisterFog(this, 0, 1, BandBounds);
        else System->UnregisterFog(this);
    }
}

void AJTSFlowingFogBand::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* System = Perception(this)) System->UnregisterFog(this);
    Super::EndPlay(Reason);
}

void AJTSFlowingFogBand::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSFlowingFogBand, bFlowing);
    DOREPLIFETIME(AJTSFlowingFogBand, BandWorldTransform);
}

AJTSGreenhouseLightZone::AJTSGreenhouseLightZone()
{
    // Attached devices would otherwise inherit relevancy from the distant planet center.
    bAlwaysRelevant = true;
    Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
    Bounds->SetupAttachment(GetRootComponent());
    Bounds->SetBoxExtent(FVector(600, 800, 600));
    Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
    Light->SetupAttachment(Bounds);
    Light->SetRelativeLocation(FVector(0, 0, 550));
    Light->SetAttenuationRadius(1400.f);
    Light->SetIntensity(7000.f);
    Light->SetVisibility(false);
}

int32 AJTSGreenhouseLightZone::GetCyclingZone(double ElapsedSeconds, bool bRestarting)
{
    const double SlotSeconds = bRestarting ? 6 : 40;
    return FMath::FloorToInt(FMath::Fmod(FMath::Max(0., ElapsedSeconds), SlotSeconds * 6) / SlotSeconds);
}

bool AJTSGreenhouseLightZone::UVActive() const
{
    return bUVPanel && bLit && GetServerTime() < UVReadyAt - 2.5;
}

bool AJTSGreenhouseLightZone::ActivateUV(AJTSCharacter& Player)
{
    const auto* State = GetWorld()->GetGameState<AJTSGameState>();
    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation());
    if (!HasAuthority() || !bUVPanel || !State || !Room || !Room->Contains(Player.GetActorLocation())
        || !Player.HasCommunicatorInHand() || !UJTSMarsPerceptionSubsystem::IsActivePlayer(&Player)
        || GetServerTime() < UVReadyAt || !HasUndergroundPower(this)) return false;
    const auto B = State->GetMarsBMBattery();
    if (!B.Owns(4) || !B.Owns(5)) return false;
    UVReadyAt = GetServerTime() + 7.5;
    UpdateDevice();
    ForceNetUpdate();
    return true;
}

void AJTSGreenhouseLightZone::ForceLight(bool bOn)
{
    if (!HasAuthority() || !HasUndergroundPower(this)) return;
    bForcedOn = bOn;
    OverrideUntil = GetServerTime() + 60;
    UpdateDevice();
}

void AJTSGreenhouseLightZone::UpdateDevice()
{
    auto* System = Perception(this);
    if (!System) return;
    const bool bPowered = System->HasUndergroundPower();
    if (!bPowered) { OverrideUntil = 0; UVReadyAt = 0; }
    const bool bOverride = GetServerTime() < OverrideUntil;
    const double RestartAge = System->GetFacilityFlagAge(B2Restarting);
    const bool bRestarting = RestartAge >= 0 && !System->HasFacilityFlag(B2Restarted);
    const double Elapsed = bRestarting ? RestartAge : GetWorld()->GetTimeSeconds();
    const bool bNext = bPowered && (bUVPanel ? GetServerTime() < UVReadyAt - 2.5 :
        (bOverride ? bForcedOn : (bRestarting || bCycleInIdle) && ZoneIndex == GetCyclingZone(Elapsed, bRestarting)));
    if (bNext) System->RegisterLightSource(this, bOverride ? EJTSMarsLight::ForcedZone : EJTSMarsLight::NormalZone, 2600, Bounds);
    else if (bLit) System->UnregisterLightSource(this);
    if (bNext == bLit) return;
    bLit = bNext;
    OnRep_Lit();
    ForceNetUpdate();
}

bool AJTSGreenhouseLightZone::Contains(const FVector& Location) const
{
    return UJTSMarsPerceptionSubsystem::Contains(Bounds, Location);
}

bool AJTSGreenhouseLightZone::IsInsideGreenhouse(const UWorld* World, const FVector& Location)
{
    for (TActorIterator<AJTSGreenhouseLightZone> It(World); It; ++It)
        if (It->Contains(Location)) return true;
    return false;
}

bool AJTSGreenhouseLightZone::IsLitAt(const UWorld* World, const FVector& Location)
{
    for (TActorIterator<AJTSGreenhouseLightZone> It(World); It; ++It)
        if (It->bLit && It->Contains(Location)) return true;
    return false;
}

bool AJTSGreenhouseLightZone::FindDarkZone(const UWorld* World, const FVector& Location, FVector& Out)
{
    const auto* Interior = AJTSInteriorZone::FindAt(World, Location);
    double Nearest = TNumericLimits<double>::Max();
    for (TActorIterator<AJTSGreenhouseLightZone> It(World); It; ++It)
    {
        const FVector Center = It->Bounds->GetComponentLocation();
        const double Distance = FVector::DistSquared(Center, Location);
        if (It->bUVPanel || It->bLit || Distance >= Nearest || AJTSInteriorZone::FindAt(World, Center) != Interior || IsLitAt(World, Center)) continue;
        Out = Center;
        Nearest = Distance;
    }
    return Nearest < TNumericLimits<double>::Max();
}

void AJTSGreenhouseLightZone::OnRep_Lit()
{
    Light->SetVisibility(bLit);
}

void AJTSGreenhouseLightZone::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* System = Perception(this)) System->UnregisterLightSource(this);
    Super::EndPlay(Reason);
}

void AJTSGreenhouseLightZone::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSGreenhouseLightZone, bLit);
    DOREPLIFETIME(AJTSGreenhouseLightZone, UVReadyAt);
}

AJTSLightSwitchBox::AJTSLightSwitchBox()
{
    bAlwaysRelevant = true;
}

bool AJTSLightSwitchBox::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return CanInteract_Implementation(Pawn) && IsValid(Zone) && HasUndergroundPower(this) && GetServerTime() >= ReadyAt;
}

FText AJTSLightSwitchBox::GetInteractionPrompt_Implementation(APawn*) const
{
    if (!HasUndergroundPower(this)) return UndergroundPowerPrompt();
    if (GetServerTime() < ReadyAt) return NSLOCTEXT("JTS", "MarsSwitchCooling", "开关盒冷却中");
    if (!IsValid(Zone)) return FText::GetEmpty();
    return Zone->bLit ? NSLOCTEXT("JTS", "MarsSwitchOff", "[E] 强制关闭灯区")
        : NSLOCTEXT("JTS", "MarsSwitchOn", "[E] 强制点亮灯区");
}

void AJTSLightSwitchBox::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    ReadyAt = GetServerTime() + 20;
    Zone->ForceLight(!Zone->bLit);
    ForceNetUpdate();
}

void AJTSLightSwitchBox::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSLightSwitchBox, ReadyAt);
    DOREPLIFETIME(AJTSLightSwitchBox, Zone);
}

AJTSInsectTrap::AJTSInsectTrap()
{
    bAlwaysRelevant = true;
    Light = CreateDefaultSubobject<UPointLightComponent>(TEXT("Light"));
    Light->SetupAttachment(GetRootComponent());
    Light->SetLightColor(FLinearColor(.6f, .25f, 1.f));
    Light->SetAttenuationRadius(TrapLureRange);
    Light->SetIntensity(3000.f);
    Light->SetVisibility(false);
}

bool AJTSInsectTrap::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return CanInteract_Implementation(Pawn) && HasUndergroundPower(this) && !bContinuous && GetServerTime() >= ReadyAt;
}

FText AJTSInsectTrap::GetInteractionPrompt_Implementation(APawn*) const
{
    if (!HasUndergroundPower(this)) return UndergroundPowerPrompt();
    if (bContinuous) return NSLOCTEXT("JTS", "MarsTrapContinuous", "诱虫灯持续运行");
    if (bActive) return NSLOCTEXT("JTS", "MarsTrapActive", "诱虫灯运行中");
    if (GetServerTime() < ReadyAt) return NSLOCTEXT("JTS", "MarsTrapCooling", "诱虫灯过热，冷却中");
    return NSLOCTEXT("JTS", "MarsTrapOn", "[E] 启动诱虫灯");
}

void AJTSInsectTrap::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    ActiveUntil = GetServerTime() + 20;
    ReadyAt = ActiveUntil + 40;
    SetActive(true);
}

void AJTSInsectTrap::SetActive(bool bEnabled)
{
    if (bActive == bEnabled) return;
    bActive = bEnabled;
    if (auto* System = Perception(this))
    {
        if (bActive) System->RegisterLightSource(this, EJTSMarsLight::InsectTrap, TrapLureRange);
        else System->UnregisterLightSource(this);
    }
    LastBurnAt = GetServerTime();
    OnRep_Active();
    ForceNetUpdate();
}

void AJTSInsectTrap::UpdateDevice()
{
    const double Now = GetServerTime();
    const auto* System = Perception(this);
    const bool bPowered = System && System->HasUndergroundPower();
    const bool bShouldRunContinuously = bPowered && System->HasFacilityFlag(B2Restarted);
    if (bContinuous != bShouldRunContinuously)
    {
        bContinuous = bShouldRunContinuously;
        if (bContinuous)
        {
            ReadyAt = 0;
            SetActive(true);
        }
        ForceNetUpdate();
    }
    if (!bPowered)
    {
        ActiveUntil = 0;
        SetActive(false);
        return;
    }
    if (!bActive) return;
    const double BurnUntil = bContinuous ? Now : FMath::Min(Now, ActiveUntil);
    const float Damage = FMath::Max(0., BurnUntil - LastBurnAt) * TrapDamagePerSecond;
    LastBurnAt = BurnUntil;
    if (Damage > 0)
    {
        const FVector Origin = Light->GetComponentLocation();
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
        {
            const FVector Flock = It->GetActorLocation() + It->GetActorUpVector() * 90;
            if (FVector::DistSquared(Flock, Origin) > FMath::Square(TrapBurnRange)) continue;
            const auto* Tactics = It->FindComponentByClass<UJTSCreatureTacticsComponent>();
            if (!Tactics || Tactics->Tactic != EJTSCreatureTactic::LightFlock || Tactics->bPassive || !It->IsAlive()) continue;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(MarsTrapBurn), true, this);
            Query.AddIgnoredActor(*It);
            if (!GetWorld()->LineTraceTestByChannel(Origin, Flock, ECC_Visibility, Query))
                It->FindComponentByClass<UJTSHealthComponent>()->ApplyDamage(Damage, nullptr, this, true);
        }
    }
    if (!bContinuous && Now >= ActiveUntil) SetActive(false);
}

void AJTSInsectTrap::OnRep_Active()
{
    Light->SetVisibility(bActive);
}

void AJTSInsectTrap::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* System = Perception(this)) System->UnregisterLightSource(this);
    Super::EndPlay(Reason);
}

void AJTSInsectTrap::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSInsectTrap, bActive);
    DOREPLIFETIME(AJTSInsectTrap, ReadyAt);
    DOREPLIFETIME(AJTSInsectTrap, bContinuous);
}
