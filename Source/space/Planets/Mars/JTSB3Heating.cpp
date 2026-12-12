#include "space/Planets/Mars/JTSB3Heating.h"

#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Net/UnrealNetwork.h"
#include "Sound/SoundBase.h"
#include "space/Components/JTSDiscoveryComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Planets/Mars/JTSMarsB3Devices.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "TimerManager.h"

#define LOCTEXT_NAMESPACE "MarsB3"

FName JTSB3Progression::Flag(EJTSB3Module Module)
{
    switch (Module)
    {
    case EJTSB3Module::Biology: return TEXT("Mars_B3_Biology");
    case EJTSB3Module::Terrain: return TEXT("Mars_B3_Terrain");
    case EJTSB3Module::Condenser: return TEXT("Mars_B3_Condenser_Granted");
    }
    return NAME_None;
}

bool JTSB3Progression::Has(const UWorld* World, EJTSB3Module Module)
{
    const auto* Perception = World ? World->GetSubsystem<UJTSMarsPerceptionSubsystem>() : nullptr;
    return Perception && Perception->HasFacilityFlag(Flag(Module));
}

FText JTSB3Progression::Name(EJTSB3Module Module)
{
    switch (Module)
    {
    case EJTSB3Module::Biology: return LOCTEXT("Biology", "B3 生物数据");
    case EJTSB3Module::Terrain: return LOCTEXT("Terrain", "B3 地形数据");
    case EJTSB3Module::Condenser: return LOCTEXT("Condenser", "B3 冷凝器权限");
    }
    return FText::GetEmpty();
}

AJTSB3HeatingValve::AJTSB3HeatingValve()
{
    bAlwaysRelevant = true;
    Wheel = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Wheel"));
    Wheel->SetupAttachment(Mesh);
    Wheel->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Wheel->SetRelativeLocation(FVector(0, 51, -10));
}

bool AJTSB3HeatingValve::CanInteract_Implementation(APawn* Pawn) const
{
    if (!UJTSMarsPerceptionSubsystem::IsActivePlayer(Cast<AJTSCharacter>(Pawn))
        || Pawn->GetWorld() != GetWorld() || !UJTSMarsPerceptionSubsystem::CanReachPoolsideDevice(Pawn)) return false;
    const FVector Target = GetInteractionPromptAnchor_Implementation();
    if (FVector::DistSquared(Pawn->GetActorLocation(), Target) > FMath::Square(InteractionRange)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(B3ValveReach), true, Pawn);
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit, Pawn->GetPawnViewLocation(), Target, ECC_Visibility, Query)
        || Hit.GetActor() == this;
}

FVector AJTSB3HeatingValve::GetInteractionPromptAnchor_Implementation() const
{
    return Wheel->GetComponentLocation();
}
bool AJTSB3HeatingValve::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return Gear < FinalGear && CanInteract_Implementation(Pawn)
        && (!Operator || Operator == Pawn) && (HasAuthority() || GearStartedAt < 0. || Operator == Pawn);
}

float AJTSB3HeatingValve::GetSharedInteractionProgress_Implementation() const
{
    const double Partial = GearStartedAt < 0. ? 0.
        : FMath::Clamp((GetServerTime() - GearStartedAt) / SecondsPerGear, 0., 1.);
    return (Gear + Partial) / FinalGear;
}

FText AJTSB3HeatingValve::GetInteractionLabel_Implementation() const
{
    return LOCTEXT("ValveLabel", "供暖阀");
}

FText AJTSB3HeatingValve::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (Gear == FinalGear) return LOCTEXT("ValveReady", "供暖阀已开启");
    if (GearStartedAt >= 0. && Operator != Pawn) return LOCTEXT("ValveOccupied", "队友正在转动供暖阀");
    return FText::Format(LOCTEXT("ValveHold", "[按住 E] 转动供暖阀  {0}/5"), FText::AsNumber(Gear));
}

FName AJTSB3HeatingValve::GearFlag(int32 N) const
{
    return FName(*FString::Printf(TEXT("Mars_B3_Valve%d_Gear%d"), ValveIndex, N));
}

void AJTSB3HeatingValve::BeginPlay()
{
    Super::BeginPlay();
    if (HasAuthority())
    {
        const auto* Perception = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>();
        for (int32 N = FinalGear; N > 0; --N)
            if (Perception && Perception->HasFacilityFlag(GearFlag(N)))
            {
                Gear = N;
                break;
            }
    }
    const int32 LampSlot = Mesh->GetMaterialIndex(TEXT("B3_Status"));
    MainLamp = LampSlot != INDEX_NONE ? Mesh->CreateDynamicMaterialInstance(LampSlot) : nullptr;
    Ticks.Reset(FinalGear);
    for (int32 N = 1; N <= FinalGear; ++N)
    {
        const int32 Slot = Mesh->GetMaterialIndex(FName(*FString::Printf(TEXT("B3_Gear_%d"), N)));
        Ticks.Add(Slot != INDEX_NONE ? Mesh->CreateDynamicMaterialInstance(Slot) : nullptr);
    }
    DisplayedGear = Gear;
    RefreshPresentation();
}

void AJTSB3HeatingValve::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (!HasActorBegunPlay())
    {
        const int32 Slot = Mesh->GetMaterialIndex(TEXT("B3_Status"));
        MainLamp = Slot != INDEX_NONE ? Mesh->CreateDynamicMaterialInstance(Slot) : nullptr;
        RefreshPresentation();
    }
}

void AJTSB3HeatingValve::SetInteractionHeld_Implementation(APawn* Pawn, bool bHeld)
{
    if (!HasAuthority() || !IsValid(Pawn)) return;
    if (bHeld)
    {
        if (!CanExecuteInteraction_Implementation(Pawn) || Operator) return;
        Operator = Pawn;
        GearStartedAt = GetServerTime();
    }
    else
    {
        if (Operator.Get() != Pawn) return;
        if (CanExecuteInteraction_Implementation(Pawn)) LatchElapsedGears();
        Operator = nullptr;
        GearStartedAt = -1.;
    }
    OnRep_Ratchet();
    ForceNetUpdate();
}

void AJTSB3HeatingValve::LatchElapsedGears()
{
    const double Now = GetServerTime();
    if (GearStartedAt < 0 || Now - GearStartedAt < SecondsPerGear) return;
    const int32 Before = Gear;
    Gear = FMath::Min(FinalGear, Gear + FMath::FloorToInt((Now - GearStartedAt) / SecondsPerGear));
    GearStartedAt += (Gear - Before) * SecondsPerGear;
    if (auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr)
        Expedition->SetFacilityFlag(GearFlag(Gear));
    if (Gear == FinalGear)
    {
        Operator = nullptr;
        GearStartedAt = -1.;
        if (Bridge) Bridge->TryAutoDeploy();
    }
    OnRep_Ratchet();
    ForceNetUpdate();
}

void AJTSB3HeatingValve::UpdateDevice()
{
    if (HasAuthority() && GearStartedAt >= 0.)
    {
        if (CanExecuteInteraction_Implementation(Operator.Get())) LatchElapsedGears();
        else
        {
            Operator = nullptr;
            GearStartedAt = -1.;
            OnRep_Ratchet();
            ForceNetUpdate();
        }
    }
    RefreshPresentation();
    if (GearStartedAt < 0. && (!Bridge || !Bridge->IsDeploying())) GetWorldTimerManager().ClearTimer(DeviceTimer);
}

void AJTSB3HeatingValve::OnRep_Ratchet()
{
    if (!HasActorBegunPlay()) return;
    if (Gear > DisplayedGear && RatchetSound)
        UGameplayStatics::PlaySoundAtLocation(this, RatchetSound, GetActorLocation());
    else if (GearStartedAt < 0 && DisplayedStart >= 0 && Gear < FinalGear && ReturnSound)
        UGameplayStatics::PlaySoundAtLocation(this, ReturnSound, GetActorLocation());
    DisplayedGear = Gear;
    DisplayedStart = GearStartedAt;
    RefreshPresentation();
    if ((GearStartedAt >= 0 || !DeployedBodyOffset.IsNearlyZero()) && !GetWorldTimerManager().IsTimerActive(DeviceTimer))
        GetWorldTimerManager().SetTimer(DeviceTimer, this, &ThisClass::UpdateDevice, 1.f/30.f, true);
}

void AJTSB3HeatingValve::RefreshBridgeClearance()
{
    if (!DeployedBodyOffset.IsNearlyZero()) RefreshPresentation();
}

FVector AJTSB3HeatingValve::GetMeshLocation() const
{
    return Mesh->GetComponentLocation();
}

void AJTSB3HeatingValve::RefreshPresentation()
{
    const float Turn = GetSharedInteractionProgress_Implementation() * FinalGear;
    Wheel->SetRelativeRotation(FQuat(FVector::YAxisVector, FMath::DegreesToRadians(Turn * 72.f)));
    if (MainLamp)
        MainLamp->SetVectorParameterValue(TEXT("StatusGlow"), Gear == FinalGear
            ? FLinearColor(.06f, 3.7f, .44f) : FLinearColor(3.75f, .035f, .018f));
    for (int32 N = 0; N < Ticks.Num(); ++N)
        if (Ticks[N]) Ticks[N]->SetVectorParameterValue(TEXT("StatusGlow"),
            N < Gear ? FLinearColor(.18f, 1.75f, .8f) : FLinearColor(.026f, .042f, .048f));
    if (Bridge && !DeployedBodyOffset.IsNearlyZero())
    {
        const FVector Offset = DeployedBodyOffset * FMath::SmoothStep(0., .20, Bridge->GetDeployRatio());
        Mesh->SetRelativeLocation(FVector(Offset.X, Offset.Y, Mesh->GetRelativeLocation().Z));
    }
}

void AJTSB3HeatingValve::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSB3HeatingValve, Gear);
    DOREPLIFETIME(AJTSB3HeatingValve, GearStartedAt);
    DOREPLIFETIME(AJTSB3HeatingValve, Operator);
}

AJTSB3Condenser::AJTSB3Condenser()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Mount")));
    Mesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("CryoTower"));
    Mesh->SetupAttachment(GetRootComponent());
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
}

void AJTSB3Condenser::BeginPlay()
{
    Super::BeginPlay();
    const int32 StatusSlot = Mesh->GetMaterialIndex(TEXT("B3_Status"));
    if (UMaterialInterface* Material = Mesh->GetMaterial(StatusSlot); GetNetMode() != NM_DedicatedServer && Material)
    {
        Lamp = Mesh->CreateDynamicMaterialInstance(StatusSlot);
        CreateRipple(*Material);
    }
    if (GetNetMode() != NM_DedicatedServer && VaporMesh && VaporMaterial)
    {
        Vapor = NewObject<UInstancedStaticMeshComponent>(this, TEXT("CryogenicVapor"));
        Vapor->SetupAttachment(Mesh);
        Vapor->SetStaticMesh(VaporMesh);
        Vapor->SetMaterial(0, VaporMaterial);
        Vapor->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Vapor->SetCanEverAffectNavigation(false);
        Vapor->SetCastShadow(false);
        Vapor->SetVisibility(false);
        Vapor->RegisterComponent();
        for (int32 Index = 0; Index < 24; ++Index) Vapor->AddInstance(FTransform::Identity);
    }
    UpdateDevice();
    GetWorldTimerManager().SetTimer(DeviceTimer, this, &ThisClass::UpdateDevice, .05f, true);
}

void AJTSB3Condenser::CreateRipple(UMaterialInterface& Material)
{
    Ripple = NewObject<UProceduralMeshComponent>(this, TEXT("CryoRipple"));
    Ripple->SetupAttachment(GetRootComponent());
    Ripple->SetRelativeLocation(FVector(0, 0, 4));
    Ripple->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Ripple->SetCanEverAffectNavigation(false);
    Ripple->SetCastShadow(false);
    Ripple->SetVisibility(false);
    TArray<FVector> Vertices, Normals;
    TArray<int32> Triangles;
    constexpr int32 Sides = 56;
    for (int32 Side = 0; Side < Sides; ++Side)
    {
        const double Angle = 2. * UE_PI * Side / Sides;
        const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0.);
        Vertices.Append({Radial * .87, Radial * .892, Radial * .944, Radial});
        Normals.Append({FVector::UpVector, FVector::UpVector, FVector::UpVector, FVector::UpVector});
        const int32 I = Side * 4;
        const int32 N = (Side + 1) % Sides * 4;
        Triangles.Append({I, N, I + 1, I + 1, N, N + 1,
            I + 2, N + 2, I + 3, I + 3, N + 2, N + 3});
    }
    Ripple->CreateMeshSection_LinearColor(0, Vertices, Triangles, Normals, {}, {}, {}, false);
    Ripple->SetMaterial(0, &Material);
    Ripple->RegisterComponent();
    RippleLamp = Ripple->CreateDynamicMaterialInstance(0);
}

void AJTSB3Condenser::UpdateDevice()
{
    if (!Pool) return;
    const double Age = Pool->GetCondenserAge(Zone);
    const bool bFreezing = Age >= 0. && Age <= FJTSB3VoronoiIce::FreezeSeconds;
    const float Pulse = bFreezing ? static_cast<float>(4.4 + 2.4 * FMath::Sin(Age * 28.)) : .65f;
    if (Lamp) Lamp->SetVectorParameterValue(TEXT("StatusGlow"), FLinearColor(.04f, .83f, 1.5f) * Pulse);
    if (Ripple)
    {
        Ripple->SetVisibility(bFreezing);
        if (bFreezing)
        {
            const double Progress = Age / FJTSB3VoronoiIce::FreezeSeconds;
            const double Radius = FMath::Lerp(55., 800., Progress);
            Ripple->SetRelativeScale3D(FVector(Radius, Radius, 1.));
            if (RippleLamp) RippleLamp->SetVectorParameterValue(TEXT("StatusGlow"),
                FLinearColor(.045f, 2.7f, 4.2f) * static_cast<float>(1. - .63 * Progress));
        }
    }
    if (Vapor && bFreezing)
    {
        TArray<FTransform, TInlineAllocator<24>> Plumes;
        for (int32 Index = 0; Index < Vapor->GetInstanceCount(); ++Index)
        {
            const double Phase = FMath::Frac(Age * (1.05 + .04*(Index%4)) + Index*.412);
            const double Angle = UE_TWO_PI * Index / 24. + FMath::Sin(Index*2.2) * .15;
            const FVector Radial(FMath::Cos(Angle), FMath::Sin(Angle), 0);
            const double Width = (1.-Phase) * (.18 + .18*Phase);
            const FVector Point = Radial * (54. + 160.*Phase) + FVector(0,0,124.-75.*Phase);
            Plumes.Emplace(Radial.Rotation(), Point, FVector(Width*2.4,Width,Width*.75));
        }
        for (int32 Index = 0; Index < Plumes.Num(); ++Index)
            Vapor->UpdateInstanceTransform(Index, Plumes[Index], false, Index + 1 == Plumes.Num(), true);
    }
    if (Vapor) Vapor->SetVisibility(bFreezing);
    if (BridgeClearance)
        Mesh->SetRelativeLocation(FVector(0, 0, -176.*FMath::SmoothStep(0., .45, BridgeClearance->GetDeployRatio())));
}

bool AJTSB3ModuleButton::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    if (!CanInteract_Implementation(Pawn) || JTSB3Progression::Has(GetWorld(), Module)) return false;
    if (Module == EJTSB3Module::Condenser && !JTSB3Progression::Has(GetWorld(), EJTSB3Module::Terrain)) return false;
    const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
    return Inventory && Inventory->GetItemCount(EJTSItemId::Vermicake) >= VermicakeCost;
}

FText AJTSB3ModuleButton::GetInteractionLabel_Implementation() const
{
    return JTSB3Progression::Name(Module);
}

FText AJTSB3ModuleButton::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    if (JTSB3Progression::Has(GetWorld(), Module)) return LOCTEXT("AlreadyAcquired", "全队已兑换");
    if (Module == EJTSB3Module::Condenser && !JTSB3Progression::Has(GetWorld(), EJTSB3Module::Terrain))
        return LOCTEXT("NeedTerrain", "先兑换 B3 地形数据");
    return FText::Format(CanExecuteInteraction_Implementation(Pawn)
        ? LOCTEXT("Exchange", "[E] 兑换 · {0} 蚓珀块")
        : LOCTEXT("ExchangeCost", "需要 {0} 蚓珀块"), FText::AsNumber(VermicakeCost));
}

void AJTSB3ModuleButton::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Expedition = GetGameInstance() ? GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>() : nullptr;
    if (Expedition && Pawn->FindComponentByClass<UJTSInventoryComponent>()->TryRemoveItem(EJTSItemId::Vermicake, VermicakeCost))
    {
        if (Module == EJTSB3Module::Biology && !BiologySpecimen.IsNone())
            if (auto* Discovery = UJTSDiscoveryComponent::Find(this))
            {
                FJTSItemInstance Entry;
                Entry.ItemId = EJTSItemId::MoonAntCorpse;
                Entry.StackCount = 1;
                Entry.SpecimenId = BiologySpecimen;
                if (!BiologyPlanet.IsNone()) Entry.ObservedPlanetIds.Add(BiologyPlanet);
                Discovery->Analyze(Entry);
            }
        Expedition->SetFacilityFlag(JTSB3Progression::Flag(Module));
    }
}

#undef LOCTEXT_NAMESPACE
