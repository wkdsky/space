#include "space/Planets/Mars/JTSMarsB4Devices.h"

#include "Components/BoxComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "space/Core/JTSGameState.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/World/Facility/JTSControlTerminal.h"

const FName AJTSWindrowTurner::PowerFlag(TEXT("Mars_Power"));
const FName AJTSWindrowTurner::RestartingFlag(TEXT("Mars_B4_Restarting"));
const FName AJTSWindrowTurner::RestartedFlag(TEXT("Mars_B4_Restarted"));

namespace
{
constexpr float UpdateInterval = .05f;
constexpr float VibrationInterval = .2f;
constexpr float RestartCruiseSeconds = 180.f;
constexpr float JamSeconds = 3.f;
constexpr float BiteRange = 300.f;

const FJTSBMBatteryState* GetBattery(const AActor& Actor)
{
    const auto* Instance = Actor.GetGameInstance();
    const auto* Expedition = Instance ? Instance->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    return Expedition ? &Expedition->GetSnapshot().MarsBMBattery : nullptr;
}
}

AJTSSoilBed::AJTSSoilBed()
{
    Bounds = CreateDefaultSubobject<UBoxComponent>(TEXT("Bounds"));
    SetRootComponent(Bounds);
    Bounds->InitBoxExtent(FVector(1500, 200, 150));
    Bounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SoilMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SoilMesh"));
    SoilMesh->SetupAttachment(Bounds);
    SoilMesh->SetCollisionProfileName(TEXT("BlockAll"));
}

void AJTSSoilBed::BeginPlay()
{
    Super::BeginPlay();
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        Perception->RegisterSoilZone(this, true);
}

void AJTSSoilBed::EndPlay(EEndPlayReason::Type Reason)
{
    if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        Perception->UnregisterSoilZone(this);
    Super::EndPlay(Reason);
}

AJTSWindrowTurner::AJTSWindrowTurner()
{
    bReplicates = true;
    // The operating state and moving chassis must reach nearby crew while attached to the planet anchor.
    bAlwaysRelevant = true;
    SetReplicateMovement(true);
    SetNetUpdateFrequency(20);
    InteractionBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("InteractionBounds"));
    SetRootComponent(InteractionBounds);
    InteractionBounds->InitBoxExtent(FVector(75, 200, 75));
    InteractionBounds->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
    InteractionBounds->SetCollisionResponseToAllChannels(ECR_Ignore);
    InteractionBounds->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
    Headlight = CreateDefaultSubobject<USpotLightComponent>(TEXT("Headlight"));
    Headlight->SetupAttachment(InteractionBounds);
    Headlight->SetMobility(EComponentMobility::Movable);
    Headlight->SetRelativeLocation(FVector(70, 0, 62));
    Headlight->SetRelativeRotation(FRotator(-8, 0, 0));
    Headlight->SetVisibility(false);
    HeadlightBeam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeadlightBeam"));
    HeadlightBeam->SetupAttachment(Headlight);
    HeadlightBeam->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeadlightBeam->SetCastShadow(false);
    HeadlightBeam->SetVisibility(false);
}

void AJTSWindrowTurner::BeginPlay()
{
    Super::BeginPlay();
    RefreshHeadlight();
    if (!HasAuthority()) return;
    bTravelReverse = bInitiallyReverse;
    const double InitialDistance = FMath::Clamp(InitialProgress, 0.f, 1.f) * TravelLength;
    const FVector Center = IsValid(Bed) ? Bed->GetActorLocation() : GetActorLocation();
    TrackCenter = GetActorLocation() - GetActorForwardVector() * FVector::DotProduct(GetActorLocation() - Center, GetActorForwardVector());
    TrackForward = GetActorForwardVector();
    PushDistance = InitialDistance;
    NextExcavationDistance = 70.;
    Phase = bInitiallyReverse ? 2 * TravelLength - InitialDistance : InitialDistance;
    SetActorLocation(TrackCenter + GetActorForwardVector() * (InitialDistance - TravelLength * .5));
    LastUpdate = GetWorld()->GetTimeSeconds();
    UpdateTurner();
    UpdateTerminal();
    GetWorldTimerManager().SetTimer(UpdateTimer, this, &ThisClass::UpdateTurner, UpdateInterval, true);
}

void AJTSWindrowTurner::EndPlay(EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(UpdateTimer);
    if (HasAuthority() && Reason == EEndPlayReason::Destroyed) UpdateTerminal();
    Super::EndPlay(Reason);
}

bool AJTSWindrowTurner::HasPower() const
{
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    return Perception && Perception->HasFacilityFlag(PowerFlag);
}

void AJTSWindrowTurner::UpdateTurner()
{
    const double Now = GetWorld()->GetTimeSeconds();
    const double Delta = FMath::Max(0., Now - LastUpdate);
    LastUpdate = Now;
    RefreshOperatingState();
    if (!bRunning) return;

    if (bBidirectional && Now >= NextShockScan)
    {
        NextShockScan = Now + .2;
        const auto* Battery = GetBattery(*this);
        if (Now >= NextShock && Battery && Battery->GetStacks(EJTSBMUpgrade::TurnerShockStun) > 0)
            for (TActorIterator<AJTSPlanetSurfaceCreature> It(GetWorld()); It; ++It)
                if (TryShock(*It)) break;
    }

    if (bWalkBehind)
    {
        const FVector Previous = GetActorLocation();
        UpdatePush(Delta, Now);
        if (FVector::DistSquared(Previous, GetActorLocation()) < 1.) return;
    }
    else MoveAlongBed(Delta);
    if (Now >= NextVibration)
    {
        if (auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
        {
            FVector Local = Bed->GetActorTransform().InverseTransformPosition(GetActorLocation());
            Local.Z = 0;
            const FVector Location = Bed->GetActorTransform().TransformPosition(Local);
            Perception->EmitVibration(Location, 10.f, this, Bed);
        }
        NextVibration = Now + VibrationInterval;
    }
}

void AJTSWindrowTurner::RefreshOperatingState()
{
    auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const bool bHadAutomatic = bAutomatic;
    const bool bWasRunning = bRunning;
    const bool bWasJammed = bJammed;
    const bool bWasBlocked = bJammerBlocking;
    const bool bPowered = HasPower();
    const double Age = Perception ? Perception->GetFacilityFlagAge(RestartedFlag) : -1;
    bAutomatic = !bWalkBehind
        && (Age >= 0 ? Age < RestartCruiseSeconds : Perception && Perception->HasFacilityFlag(RestartingFlag));
    if (bJammed)
    {
        const auto* Worm = Jammer.Get();
        const bool bAlive = Worm && Worm->IsAlive();
        const FVector Up = GetActorUpVector();
        bJammerBlocking = bAlive
            && FVector::VectorPlaneProject(Worm->GetActorLocation() - GetActorLocation(), Up).SizeSquared()
                <= FMath::Square(BiteRange + 100.f)
            && FMath::Abs(FVector::DotProduct(Worm->GetActorLocation() - GetActorLocation(), Up)) <= 180.f;
        if ((!bAlive || (bWalkBehind && !bJammerBlocking)) && GetWorld()->GetTimeSeconds() >= JammedUntil)
        {
            bJammed = false;
            Jammer.Reset();
        }
    }
    // Movement can arrive before the device timer, especially on a remote or slow frame.
    const double HeldForwardAllowance = 110.;
    if (bWalkBehind && (!bPowered || bJammed || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Operator)
        || !IsNearHandle(Operator, HeldForwardAllowance)))
    {
        if (Operator)
        {
            Operator = nullptr;
            ForceNetUpdate();
        }
    }
    bRunning = bPowered && IsValid(Bed) && !bJammed && (bWalkBehind ? Operator != nullptr : bManualRun || bAutomatic);
    if (!bRunning) ImpactedPlayers.Reset();
    if (bWasRunning != bRunning) UpdateTerminal();
    if (bHadAutomatic != bAutomatic || bWasRunning != bRunning || bWasJammed != bJammed || bWasBlocked != bJammerBlocking)
    {
        OnRep_OperatingState();
        ForceNetUpdate();
    }
}

void AJTSWindrowTurner::UpdateTerminal() const
{
    if (bWalkBehind || !IsValid(Terminal) || Terminal->IsActorBeingDestroyed()) return;
    int32 Count = 0;
    for (TActorIterator<AJTSWindrowTurner> It(GetWorld()); It; ++It)
        if (It->Terminal == Terminal && It->bRunning && !It->IsActorBeingDestroyed()) ++Count;
    Terminal->SetExternalOperatingUnits(Count);
    constexpr float Multipliers[] = {0.f, 1.f, 1.6f, 2.f};
    Terminal->SetExternalSpeedMultiplier(Multipliers[FMath::Min(Count, 3)]);
}

FVector AJTSWindrowTurner::GetPatrolLocation(double PatrolPhase, double Length) const
{
    const double Offset = Length * .5 - FMath::Abs(PatrolPhase - Length);
    return TrackCenter + GetActorForwardVector() * Offset;
}

FVector AJTSWindrowTurner::PredictPatrolLocation(double SecondsAhead) const
{
    if (!bRunning) return GetActorLocation();
    if (bWalkBehind)
    {
        const double Direction = (bBidirectional ? bTravelReverse : FVector::DotProduct(TrackForward, GetActorForwardVector()) < 0.) ? -1. : 1.;
        const double Ahead = FMath::Clamp(PushDistance + SecondsAhead * GetEffectiveTravelSpeed() * Direction, 0., double(TravelLength));
        return TrackCenter + TrackForward * (Ahead - TravelLength * .5);
    }
    const double Length = FMath::Max(1.f, TravelLength);
    return GetPatrolLocation(FMath::Fmod(Phase + SecondsAhead * TravelSpeed, 2 * Length), Length);
}

void AJTSWindrowTurner::MoveAlongBed(double DeltaSeconds)
{
    const double Length = FMath::Max(1.f, TravelLength);
    const FVector Forward = GetActorForwardVector();
    const FVector Up = Bed->GetActorUpVector();
    const FVector Previous = GetActorLocation();
    Phase = FMath::Fmod(Phase + DeltaSeconds * TravelSpeed, 2 * Length);
    const bool bNewReverse = Phase >= Length;
    if (bTravelReverse != bNewReverse)
    {
        bTravelReverse = bNewReverse;
        RefreshHeadlight();
        ForceNetUpdate();
    }
    const FVector Next = GetPatrolLocation(Phase, Length);
    const double Step = FVector::DotProduct(Next - Previous, Forward);
    SetActorLocation(Next);
    if (FMath::IsNearlyZero(Step)) return;

    const FVector Travel = Step > 0 ? Forward : -Forward;
    const double LeadingEdge = InteractionBounds->GetScaledBoxExtent().X;
    TSet<TWeakObjectPtr<AJTSCharacter>> Contacts;
    for (TActorIterator<AJTSCharacter> It(GetWorld()); It; ++It)
    {
        AJTSCharacter* Player = *It;
        if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Player)) continue;
        const FVector Feet = Player->GetActorLocation() - Player->GetActorUpVector() * Player->GetSimpleCollisionHalfHeight();
        if (!UJTSMarsPerceptionSubsystem::Contains(Bed->Bounds, Feet)) continue;
        const FVector Relative = Feet - Previous;
        const double Along = FVector::DotProduct(Relative, Travel);
        if (FMath::Abs(FVector::DotProduct(Relative, GetActorRightVector())) > InteractionBounds->GetScaledBoxExtent().Y
            || Along < -LeadingEdge || Along > FMath::Abs(Step) + LeadingEdge) continue;
        Contacts.Add(Player);
        if (Along >= 0 && !ImpactedPlayers.Contains(Player))
        {
            Player->GetHealthComponent()->ApplyDamage(ImpactDamage, nullptr, this);
            if (!Player->GetHealthComponent()->IsDead())
                Player->GetCharacterMovement()->AddImpulse(Travel * 220 + Up * 90, true);
        }
    }
    ImpactedPlayers = MoveTemp(Contacts);
}

bool AJTSWindrowTurner::IsNearHandle(const APawn* Pawn, double ForwardAllowance) const
{
    if (!Pawn) return false;
    const bool bReverse = bBidirectional && (Pawn == Operator ? bTravelReverse : IsFrontHandleClosest(Pawn));
    const FVector Local = GetActorTransform().InverseTransformPositionNoScale(Pawn->GetActorLocation()) - GetLocalHandle(bReverse);
    const double Along = bReverse ? -Local.X : Local.X;
    return Along >= -155. && Along <= 62. + ForwardAllowance
        && FMath::Abs(Local.Y) <= 85. && FMath::Abs(Local.Z) <= 115.;
}

FVector AJTSWindrowTurner::GetLocalHandle(bool bReverse) const
{
    if (!bBidirectional) return HandleOffset;
    return FVector((bReverse ? 1. : -1.) * FMath::Abs(HandleOffset.X), HandleOffset.Y, HandleOffset.Z);
}

bool AJTSWindrowTurner::IsFrontHandleClosest(const APawn* Pawn) const
{
    return Pawn && GetActorTransform().InverseTransformPositionNoScale(Pawn->GetActorLocation()).X > 0.;
}

bool AJTSWindrowTurner::IsAtTravelLimit(bool bReverse) const
{
    return bReverse ? PushDistance <= .01 : PushDistance >= TravelLength - .01;
}

float AJTSWindrowTurner::GetEffectiveTravelSpeed() const
{
    if (bBidirectional)
    {
        if (HasAuthority())
        {
            if (const auto* Battery = GetBattery(*this)) return TravelSpeed * Battery->TurnerSpeedMultiplier();
        }
        else if (const auto* State = GetWorld()->GetGameState<AJTSGameState>())
            return TravelSpeed * State->GetMarsBMBattery().TurnerSpeedMultiplier();
    }
    return TravelSpeed;
}

void AJTSWindrowTurner::UpdatePush(double DeltaSeconds, double Now)
{
    if (!Operator) return;
    const FVector Forward = GetActorForwardVector() * (bBidirectional && bTravelReverse ? -1. : 1.);
    const auto* Movement = Operator->GetCharacterMovement();
    if (FVector::DotProduct(Operator->GetVelocity(), Forward) <= 10.
        && FVector::DotProduct(Movement->GetCurrentAcceleration(), Forward) <= 10.) return;

    const double Direction = FVector::DotProduct(TrackForward, Forward) > 0. ? 1. : -1.;
    const FVector Grip = GetActorTransform().TransformPositionNoScale(GetLocalHandle(bTravelReverse)) - Forward * 45.;
    // Let the handle yield slightly when the player is pressing against it at zero velocity.
    constexpr double GripTravel = 12.;
    const double RequestedStep = FVector::DotProduct(Operator->GetActorLocation() - Grip, Forward) + GripTravel;
    if (RequestedStep <= 0.) return;
    const double Next = FMath::Clamp(PushDistance + Direction * FMath::Min(RequestedStep, DeltaSeconds * GetEffectiveTravelSpeed()), 0., double(TravelLength));
    const double Step = FMath::Abs(Next - PushDistance);
    if (Step > 0.)
    {
        PushDistance = Next;
        SetActorLocation(TrackCenter + TrackForward * (Next - TravelLength * .5));
        NextExcavationDistance -= Step;
        if (NextExcavationDistance <= 0.)
        {
            Excavate(Now);
            NextExcavationDistance += FMath::Max(50.f, ExcavationSpacing);
        }
    }
    if ((Direction > 0. && Next >= TravelLength) || (Direction < 0. && Next <= 0.))
    {
        Operator = nullptr;
        if (!bBidirectional) AddActorLocalRotation(FRotator(0, 180, 0));
        RefreshOperatingState();
    }
}

void AJTSWindrowTurner::Excavate(double Now)
{
    if (ExcavatedItem == EJTSItemId::None) return;
    const int32 Cell = FMath::FloorToInt(PushDistance / FMath::Max(50.f, ExcavationSpacing));
    if (const double* Last = ExcavatedCells.Find(Cell); Last && Now - *Last < SoilRecoverySeconds) return;
    const auto* Room = AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation());
    if (!Room || !Room->Planet) return;
    const FVector Up = GetActorUpVector();
    const double Side = Cell % 2 ? 1. : -1.;
    const FVector Forward = GetActorForwardVector() * (bBidirectional && bTravelReverse ? -1. : 1.);
    const FVector Toward = Forward * 100. + GetActorRightVector() * Side * 235.;
    FJTSPlanetSurfaceHit Ground;
    if (!AJTSInteriorZone::ProjectGameplayGround(Room->Planet, GetActorLocation() + Toward, Ground)) return;
    const auto* Battery = bBidirectional ? GetBattery(*this) : nullptr;
    const float Chance = Battery ? Battery->ExtraDropChance() : 0.f;
    const int32 DropCount = 1 + FMath::FloorToInt(Chance) + int32(Chance > 0.f && FMath::FRand() < FMath::Frac(Chance));
    for (int32 Index = 0; Index < DropCount; ++Index)
    {
        const FVector Spread = Forward * (Index == 0 ? 0. : FMath::FRandRange(-100., 100.));
        const FTransform Pose(GetActorQuat(), GetActorLocation() + Up * 32. + Forward * 65. + Spread * .2);
        auto* Pickup = GetWorld()->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(), Pose,
            this, Operator, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
        if (!Pickup) continue;
        Pickup->InitializeItemInstance(UJTSItemDefinitionLibrary::MakeInstance(ExcavatedItem));
        Pickup->FinishSpawning(Pose);
        Pickup->StartDropMotion(Toward + Spread + Up * 260., -Up * 680., Ground.ImpactPoint + Spread, this, Operator);
        ExcavatedCells.Add(Cell, Now);
    }
}

bool AJTSWindrowTurner::TryShock(AJTSPlanetSurfaceCreature* Worm)
{
    if (!bBidirectional || !IsValid(Worm) || Worm->GetWorld() != GetWorld() || !Worm->IsAlive()
        || FVector::DistSquared(Worm->GetActorLocation(), GetActorLocation()) > FMath::Square(BiteRange)) return false;
    const double Now = GetWorld()->GetTimeSeconds();
    const auto* Battery = GetBattery(*this);
    const int32 Stacks = Battery ? Battery->GetStacks(EJTSBMUpgrade::TurnerShockStun) : 0;
    auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
    if (!Tactics || Stacks == 0 || Now < NextShock || !Tactics->ShockBurrowingWorm(GetActorLocation())) return false;
    NextShock = Now + FMath::Max(.75, 3. * FMath::Pow(.8, Stacks - 1));
    return true;
}

bool AJTSWindrowTurner::TryJam(AJTSPlanetSurfaceCreature* Worm)
{
    if (!HasAuthority() || !bRunning || bJammed || !IsValid(Worm) || !Worm->IsAlive()
        || Worm->GetWorld() != GetWorld() || FVector::DistSquared(Worm->GetActorLocation(), GetActorLocation()) > FMath::Square(BiteRange))
        return false;
    if (TryShock(Worm)) return false;
    Jammer = Worm;
    JammedUntil = GetWorld()->GetTimeSeconds() + JamSeconds;
    bJammed = bJammerBlocking = true;
    RefreshOperatingState();
    return true;
}

bool AJTSWindrowTurner::CanClearJam() const
{
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    return !bJammerBlocking && Now >= JammedUntil;
}

bool AJTSWindrowTurner::CanInteract_Implementation(APawn* Pawn) const
{
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Cast<AJTSCharacter>(Pawn)) || Pawn->GetWorld() != GetWorld()
        || FVector::DistSquared(Pawn->GetActorLocation(), GetActorLocation()) > FMath::Square(420.f)
        || (bWalkBehind && !IsNearHandle(Pawn))) return false;
    FHitResult Hit;
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(WindrowTurnerInteraction), true, Pawn);
    return !GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), GetHandleAnchor(Pawn),
        ECC_Visibility, Query) || Hit.GetActor() == this;
}

bool AJTSWindrowTurner::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (bWalkBehind && Operator && Operator != Pawn) return false;
    if (bWalkBehind && bBidirectional && !bJammed && Operator != Pawn && IsAtTravelLimit(IsFrontHandleClosest(Pawn))) return false;
    return CanInteract_Implementation(Pawn) && HasPower() && IsValid(Bed) && (bJammed ? CanClearJam() : !bAutomatic);
}

void AJTSWindrowTurner::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    LastUpdate = GetWorld()->GetTimeSeconds();
    if (bJammed)
    {
        bJammed = false;
        Jammer.Reset();
    }
    else if (bWalkBehind)
    {
        if (bBidirectional && !Operator)
        {
            bTravelReverse = IsFrontHandleClosest(Pawn);
            RefreshHeadlight();
        }
        Operator = Operator == Pawn ? nullptr : Cast<AJTSCharacter>(Pawn);
        ForceNetUpdate();
    }
    else bManualRun = !bManualRun;
    RefreshOperatingState();
}

FText AJTSWindrowTurner::GetInteractionLabel_Implementation() const
{
    return NSLOCTEXT("JTS", "WindrowTurnerLabel", "翻堆机");
}

FText AJTSWindrowTurner::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (!HasPower()) return NSLOCTEXT("JTS", "TurnerUnpowered", "等待主电源");
    if (bJammed)
    {
        if (bJammerBlocking) return NSLOCTEXT("JTS", "TurnerWormJam", "滚筒卡住 · 清除蠕虫");
        return CanClearJam() ? NSLOCTEXT("JTS", "TurnerReset", "[E] 排除卡机")
            : NSLOCTEXT("JTS", "TurnerJamDelay", "滚筒保护中");
    }
    if (bWalkBehind)
    {
        if (Operator == Pawn) return NSLOCTEXT("JTS", "WalkBehindTurnerRelease", "[E] 松开翻土机");
        if (Operator) return NSLOCTEXT("JTS", "WalkBehindTurnerBusy", "队友正在推行");
        if (bBidirectional && IsAtTravelLimit(IsFrontHandleClosest(Pawn)))
            return NSLOCTEXT("BM", "TurnerLimit", "已达土床末端 · 请到另一端扶手反向推动");
        return NSLOCTEXT("JTS", "WalkBehindTurnerPush", "[E] 推行翻土机");
    }
    if (bAutomatic) return NSLOCTEXT("JTS", "TurnerAutomatic", "自动巡航中");
    return bRunning ? NSLOCTEXT("JTS", "TurnerStop", "[E] 停止翻堆机") : NSLOCTEXT("JTS", "TurnerStart", "[E] 启动翻堆机");
}

FVector AJTSWindrowTurner::GetInteractionPromptAnchor_Implementation() const
{
    return GetHandleAnchor(nullptr);
}

FVector AJTSWindrowTurner::GetHandleAnchor(const APawn* Pawn) const
{
    if (bWalkBehind) return GetActorTransform().TransformPositionNoScale(GetLocalHandle(bBidirectional && IsFrontHandleClosest(Pawn)));
    return GetActorLocation() + GetActorUpVector() * 35;
}

void AJTSWindrowTurner::OnRep_OperatingState()
{
    RefreshHeadlight();
    OperatingStateChanged();
}

void AJTSWindrowTurner::RefreshHeadlight()
{
    Headlight->SetRelativeLocation(FVector(bTravelReverse ? -70 : 70, 0, 62));
    Headlight->SetRelativeRotation(FRotator(Headlight->GetRelativeRotation().Pitch, bTravelReverse ? 180 : 0, 0));
    Headlight->SetVisibility(bUseHeadlight && bRunning);
    HeadlightBeam->SetVisibility(bUseHeadlight && bRunning);
}

void AJTSWindrowTurner::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSWindrowTurner, Bed);
    DOREPLIFETIME(AJTSWindrowTurner, Operator);
    DOREPLIFETIME(AJTSWindrowTurner, PushDistance);
    DOREPLIFETIME(AJTSWindrowTurner, bUseHeadlight);
    DOREPLIFETIME(AJTSWindrowTurner, bTravelReverse);
    DOREPLIFETIME(AJTSWindrowTurner, bRunning);
    DOREPLIFETIME(AJTSWindrowTurner, bJammed);
    DOREPLIFETIME(AJTSWindrowTurner, bAutomatic);
    DOREPLIFETIME(AJTSWindrowTurner, bJammerBlocking);
    DOREPLIFETIME(AJTSWindrowTurner, JammedUntil);
}


void AJTSBioFuelCell::BeginPlay()
{
    Super::BeginPlay();
    OnRep_Power();
}

void AJTSBioFuelCell::UpdateDevice()
{
    const double Reserve = PoweredUntil - GetWorld()->GetTimeSeconds();
    const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
    const bool bStable = !StablePowerFlag.IsNone() && Perception && Perception->HasFacilityFlag(StablePowerFlag);
    const uint8 NewLevel = bStable || Reserve >= SecondsPerItem * 2. ? 3 : Reserve >= SecondsPerItem ? 2 : Reserve > 0. ? 1 : 0;
    constexpr float Speeds[] = {0.f, .8f, 1.25f, 1.7f};
    if (IsValid(Terminal)) Terminal->SetExternalSpeedMultiplier(Speeds[NewLevel]);
    if (NewLevel == OutputLevel) return;
    OutputLevel = NewLevel;
    OnRep_Power();
    ForceNetUpdate();
}

bool AJTSBioFuelCell::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!CanInteract_Implementation(Pawn) || Feedstock == EJTSItemId::None) return false;
    const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    return Inventory && Inventory->GetItemCount(Feedstock) > 0;
}

FVector AJTSBioFuelCell::GetDeviceInteractionPoint() const
{
    return GetActorTransform().TransformPosition(HopperOffset);
}

FVector AJTSBioFuelCell::GetInteractionPromptAnchor_Implementation() const
{
    return GetDeviceInteractionPoint() + GetActorUpVector() * 22.f;
}

void AJTSBioFuelCell::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    const double Now = GetWorld()->GetTimeSeconds();
    if (PoweredUntil - Now + SecondsPerItem > MaximumReserve) return;
    if (!Pawn->FindComponentByClass<UJTSInventoryComponent>()->TryRemoveItem(Feedstock, 1)) return;
    PoweredUntil = FMath::Max(Now, PoweredUntil) + SecondsPerItem;
    UpdateDevice();
}

FText AJTSBioFuelCell::GetInteractionLabel_Implementation() const
{
    return NSLOCTEXT("JTS", "BioFuelCellLabel", "生物电堆 MFC-04");
}

FText AJTSBioFuelCell::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (CanExecuteInteraction_Implementation(Pawn)) return NSLOCTEXT("JTS", "BioFuelCellFeed", "[E] 投入蚓珀块");
    return OutputLevel ? NSLOCTEXT("JTS", "BioFuelCellOnline", "电堆输出中")
        : NSLOCTEXT("JTS", "BioFuelCellEmpty", "需要蚓珀块");
}

void AJTSBioFuelCell::OnRep_Power()
{
    const bool bPowered = OutputLevel != 0;
    for (AActor* Indicator : PoweredIndicators)
    {
        if (!IsValid(Indicator)) continue;
        Indicator->SetActorHiddenInGame(!bPowered);
        if (auto* Light = Indicator->FindComponentByClass<ULightComponent>()) Light->SetVisibility(bPowered);
    }
}

void AJTSBioFuelCell::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSBioFuelCell, OutputLevel);
}
