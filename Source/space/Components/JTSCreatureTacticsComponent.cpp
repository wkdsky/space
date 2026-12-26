#include "space/Components/JTSCreatureTacticsComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/BoxComponent.h"
#include "Components/SphereComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Components/JTSPlanetSurfaceSteeringComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/Facility/JTSInteriorZone.h"
UJTSCreatureTacticsComponent::UJTSCreatureTacticsComponent()
{
    SetIsReplicatedByDefault(true);
    PrimaryComponentTick.bCanEverTick = false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Dust(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    BurrowDustMesh = Dust.Object;
}
void UJTSCreatureTacticsComponent::BeginPlay()
{
    Super::BeginPlay();
    if (Tactic == EJTSCreatureTactic::BurrowBite)
    {
        BurrowHitBox = NewObject<UBoxComponent>(GetOwner(), TEXT("BurrowHitBox"));
        BurrowHitBox->SetupAttachment(GetOwner()->GetRootComponent());
        BurrowHitBox->SetBoxExtent(BurrowHitHalfExtent);
        BurrowHitBox->SetRelativeLocation(FVector(0, 0, BurrowHitHalfExtent.Z));
        BurrowHitBox->SetCollisionObjectType(ECC_WorldDynamic);
        BurrowHitBox->SetCollisionResponseToAllChannels(ECR_Ignore);
        BurrowHitBox->SetCollisionResponseToChannel(ECC_Visibility, ECR_Block);
        BurrowHitBox->SetGenerateOverlapEvents(false);
        BurrowHitBox->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        BurrowHitBox->RegisterComponent();
        CreateBurrowWarning();
    }
    auto* C=Cast<AJTSPlanetSurfaceCreature>(GetOwner()); if (!C) return;
    if (Tactic == EJTSCreatureTactic::GridBUG)
    {
        ConfigureGridBUG(*C);
        RefreshPresentation();
        return;
    }
    if (Tactic == EJTSCreatureTactic::BurrowBite && AdultWormMesh && WormTransition) { RefreshPresentation(); return; }
    if (!BodyMesh && (Tactic == EJTSCreatureTactic::FeignWreck || Tactic == EJTSCreatureTactic::HeavyMiner)
        && GetNetMode() != NM_DedicatedServer)
        GridBUGMaterial = C->Mesh->CreateDynamicMaterialInstance(0);
    if (Tactic==EJTSCreatureTactic::None || !BodyMesh) { RefreshPresentation(); return; }
    C->Mesh->SetVisibility(false);
    Visual=NewObject<UStaticMeshComponent>(GetOwner(),TEXT("TacticVisual")); Visual->SetupAttachment(C->GetRootComponent());
    Visual->SetStaticMesh(BodyMesh); Visual->SetRelativeScale3D(BodySize); Visual->SetRelativeLocation(BodyOffset);
    if (BodyMaterial) Visual->SetMaterial(0,BodyMaterial);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision); Visual->RegisterComponent();
    if (bAquaticPatrol && GetNetMode() != NM_DedicatedServer)
        AquaticGillLamp = Visual->CreateDynamicMaterialInstance(Visual->GetMaterialIndex(TEXT("B3_Status")));
    if (Tactic==EJTSCreatureTactic::LightFlock)
    {
        Visual->SetVisibility(false);
        Flock=NewObject<UInstancedStaticMeshComponent>(C,TEXT("Flock")); Flock->SetupAttachment(C->GetRootComponent()); Flock->SetStaticMesh(BodyMesh);
        if (BodyMaterial) Flock->SetMaterial(0,BodyMaterial); Flock->SetCollisionEnabled(ECollisionEnabled::NoCollision); Flock->RegisterComponent();
        for (int32 I=0;I<18;++I) { const float Angle=I*2.39996f; Flock->AddInstance(FTransform(FRotator(0,I*43.f,0),FVector(FMath::Cos(Angle)*90,FMath::Sin(Angle)*90,55+(I%5)*18),BodySize*.2f)); }
    }
    OnRep_Posture();
}
void UJTSCreatureTacticsComponent::SetPosture(EJTSCreaturePosture P,float Duration)
{
    if (Tactic == EJTSCreatureTactic::BurrowBite && P == EJTSCreaturePosture::Attack)
        BurrowAttackStarted = GetBurrowTime();
    if (RoomWormMode != EJTSRoomWormMode::None && P == EJTSCreaturePosture::Retreat)
        RoomWormDiveAt = GetBurrowTime();
    Posture=P; StateUntil=GetWorld()->GetTimeSeconds()+Duration; bHit=false; OnRep_Posture(); GetOwner()->ForceNetUpdate();
}
void UJTSCreatureTacticsComponent::OnRep_Posture()
{
    if (!Visual) { RefreshPresentation(); return; }
    Visual->SetRelativeScale3D(BodySize);
    if (Tactic == EJTSCreatureTactic::GlowMite && GetNetMode() != NM_DedicatedServer)
    {
        const bool bArmed = Posture == EJTSCreaturePosture::Warning;
        const bool bLanding = Posture == EJTSCreaturePosture::Landed;
        Visual->SetRelativeRotation(FRotator(0, MiteMeshYaw, 0));
        if (Posture == EJTSCreaturePosture::Hatching)
        {
            // Squeeze through the membrane, then unfold during the initial arc.
            Visual->SetRelativeScale3D(BodySize * FVector(.52, .64, .72));
            for (int32 I = 1; I <= 5; ++I)
            {
                FTimerHandle Step;
                GetWorld()->GetTimerManager().SetTimer(Step, FTimerDelegate::CreateWeakLambda(this, [this, I]
                {
                    if (!Visual || Posture != EJTSCreaturePosture::Hatching) return;
                    const float T = I / 5.f;
                    Visual->SetRelativeScale3D(BodySize * FMath::Lerp(FVector(.52, .64, .72), FVector::OneVector, T));
                    Visual->SetRelativeRotation(FRotator(0, MiteMeshYaw + 22 * FMath::Sin(2 * PI * T) * (1 - T), 0));
                }), .036f * I, false);
            }
        }
        Visual->SetScalarParameterValueOnMaterials(TEXT("MiteEyes"), bLanding ? 1.f : 0.f);
        Visual->SetScalarParameterValueOnMaterials(TEXT("BroodPulse"), bArmed ? 2.f : .45f);
        Visual->SetScalarParameterValueOnMaterials(TEXT("PulseRate"), bArmed ? 8.f : 2.5f);
        Visual->SetScalarParameterValueOnMaterials(TEXT("GlowStrength"), bArmed ? 6.f : 1.35f);
    }
    if (bAquaticPatrol)
    {
        const bool bWindup = Posture == EJTSCreaturePosture::Warning;
        if (AquaticGillLamp) AquaticGillLamp->SetVectorParameterValue(TEXT("StatusGlow"),
            bWindup ? FLinearColor(.24f, 3.8f, 6.8f) : FLinearColor(.025f, .31f, .54f));
        if (GetNetMode() != NM_DedicatedServer)
        {
            const int32 JawSlot = Visual->GetMaterialIndex(TEXT("B3_Jaw"));
            if (JawSlot != INDEX_NONE)
            {
                auto* Jaw = Cast<UMaterialInstanceDynamic>(Visual->GetMaterial(JawSlot));
                if (!Jaw) Jaw = Visual->CreateDynamicMaterialInstance(JawSlot);
                if (Jaw) Jaw->SetScalarParameterValue(TEXT("JawOpen"), bWindup ? 1.f : 0.f);
            }
        }
        Visual->SetRelativeRotation(FRotator(bWindup ? 10. : 0., 0., 0.));
        if (bWindup) Visual->SetRelativeScale3D(BodySize * FVector(.98, 1.1, 1.18));
    }
    if (Tactic == EJTSCreatureTactic::Roll)
    {
        const bool bAlert = Posture == EJTSCreaturePosture::Warning;
        Visual->SetRelativeRotation(FRotator(bAlert ? 9.f : 0.f, 0.f, 0.f));
        if (bAlert) Visual->SetRelativeScale3D(BodySize * FVector(.98, .98, 1.16));
    }
    const bool bDown = Posture == EJTSCreaturePosture::Stunned;
    Visual->SetRelativeLocation(BodyOffset+(bDown?StunnedBodyOffset:FVector::ZeroVector));
    if (Tactic==EJTSCreatureTactic::CeilingRunner) Visual->SetRelativeLocation(BodyOffset+(Posture==EJTSCreaturePosture::Rest?FVector(0,0,250):FVector::ZeroVector));
    RefreshPresentation();
}
void UJTSCreatureTacticsComponent::RefreshPresentation()
{
    auto* C=Cast<AJTSPlanetSurfaceCreature>(GetOwner());
    if (!C || Tactic==EJTSCreatureTactic::None) return;
    if (Tactic == EJTSCreatureTactic::Roll && Visual && GetNetMode() != NM_DedicatedServer)
    {
        auto& Timers = GetWorld()->GetTimerManager();
        if (Posture == EJTSCreaturePosture::Attack && C->IsAlive())
        {
            if (!Timers.IsTimerActive(RollVisualTimer))
            {
                LastRollVisualPosition = C->GetActorLocation();
                RollVisualAngle = -20.;
                Timers.SetTimer(RollVisualTimer, this, &ThisClass::UpdateRollVisual, 1.f / 30.f, true);
            }
            UpdateRollVisual();
        }
        else Timers.ClearTimer(RollVisualTimer);
    }
    if (Tactic == EJTSCreatureTactic::Roll && StunStarMesh && GetNetMode() != NM_DedicatedServer)
    {
        auto& Timers = GetWorld()->GetTimerManager();
        if (Posture == EJTSCreaturePosture::Stunned && C->IsAlive())
        {
            if (!Timers.IsTimerActive(StunEffectTimer))
                Timers.SetTimer(StunEffectTimer, this, &ThisClass::UpdateStunEffect, 1.f / 30.f, true);
            UpdateStunEffect();
        }
        else
        {
            Timers.ClearTimer(StunEffectTimer);
            for (UStaticMeshComponent* Star : StunStars) Star->SetVisibility(false);
        }
    }
    if (Tactic == EJTSCreatureTactic::IceAmbush)
    {
        const bool bExposed = Posture == EJTSCreaturePosture::Attack || C->Health->IsDead();
        C->SetActorEnableCollision(bExposed);
        C->Mesh->SetVisibility(bExposed && !Visual);
        if (Visual) Visual->SetVisibility(bExposed);
        return;
    }
    if (Tactic == EJTSCreatureTactic::BurrowBite)
    {
        const bool bDead = C->State == EJTSForagerState::Dead || C->Health->IsDead();
        const bool bExposed = bIsTamed || (AdultWormMesh && WormProgress() > 0.) || Posture == EJTSCreaturePosture::Attack || bDead
            || (RoomWormMode != EJTSRoomWormMode::None && Posture == EJTSCreaturePosture::Retreat);
        auto& Timers = GetWorld()->GetTimerManager();
        if (bExposed && !bDead && (!bIsTamed || WormProgress() < 1.) && (RoomWormMode != EJTSRoomWormMode::None || GetNetMode() != NM_DedicatedServer))
        {
            if (!Timers.IsTimerActive(BurrowPoseTimer))
                Timers.SetTimer(BurrowPoseTimer, this, &ThisClass::UpdateBurrowPose, 1.f / 30.f, true);
            UpdateBurrowPose();
        }
        else Timers.ClearTimer(BurrowPoseTimer);
        if (AdultWormMesh && WormTransition && !Timers.IsTimerActive(BurrowPoseTimer)) UpdateThermalWorm();
        C->SetActorEnableCollision(bExposed);
        if (bDead && BurrowHitBox) BurrowHitBox->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        if (BurrowWarning)
        {
            const bool bShowWarning = !bDead && Posture == EJTSCreaturePosture::Warning;
            BurrowWarning->SetVisibility(bShowWarning && (RoomWormMode == EJTSRoomWormMode::None || PrepareRoomBurrowWarning()));
        }
        C->Mesh->SetVisibility(bExposed && !Visual);
        if (Visual)
        {
            if (bDead && !bBurrowDeathPlaying)
            {
                USkeletalMeshComponent* Body = nullptr;
                bBurrowDeathPlaying = BurrowDeathPose.Play(*Visual, C->GetActorLocation(), C->GetActorQuat(), &Body);
                BurrowDeathVisual = Body;
            }
            Visual->SetVisibility(bExposed && !bBurrowDeathPlaying);
            if (bDead && !bBurrowDeathPlaying) Visual->SetRelativeRotation(FRotator(0, 0, 90));
        }
        return;
    }
    if (Tactic == EJTSCreatureTactic::LightFlock && !bPassive)
    {
        const bool bDispersed = Posture == EJTSCreaturePosture::Dispersed;
        C->SetActorEnableCollision(!bDispersed);
        if (Flock) Flock->SetVisibility(!bDispersed);
        if (Visual) Visual->SetVisibility(false);
        C->Mesh->SetVisibility(!Visual && !bDispersed && !C->IsHidden());
        return;
    }
    const bool Dead=C->Health->IsDead();
    if (GridBUGMaterial)
    {
        const bool bAlert = Posture == EJTSCreaturePosture::Warning || Posture == EJTSCreaturePosture::Attack;
        GridBUGMaterial->SetScalarParameterValue(TEXT("Alert"), Dead ? -1.f : float(bAlert));
    }
    if (Tactic == EJTSCreatureTactic::GridBUG)
    {
        C->Body->SetCollisionResponseToChannel(ECC_Visibility, ECR_Ignore);
        C->CombatBody->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        return;
    }
    if (!Visual) return;
    C->Mesh->SetVisibility(false);
    if (C->ActorHasTag(TEXT("BioLouseYoung")) || C->ActorHasTag(TEXT("BioLouseAdult")))
    {
        // Stride amplitude is instance data. Reuse one material across the whole brood.
        Visual->SetCustomPrimitiveDataFloat(0,Dead ? 0.f : C->State==EJTSForagerState::Walk ? 1.f : .12f);
    }
    Visual->SetVisibility(Tactic!=EJTSCreatureTactic::LightFlock || Dead);
    if (Flock) Flock->SetVisibility(!Dead);
    if (Dead) Visual->SetRelativeRotation(FRotator(0,0,90));
}

const UPrimitiveComponent* UJTSCreatureTacticsComponent::GetScannableBody() const
{
    if (const auto* Corpse = BurrowDeathVisual.Get(); Corpse && Corpse->IsVisible()) return Corpse;
    if (Visual && Visual->IsVisible()) return Visual;
    return Flock && Flock->IsVisible() ? Flock.Get() : nullptr;
}
void UJTSCreatureTacticsComponent::UpdateRollVisual()
{
    if (bRollMelee)
    {
        const double Age = GetBurrowTime() - RollMeleeStartedAt;
        const double Lunge = FMath::SmoothStep(0., .19, Age) - FMath::SmoothStep(.19, .46, Age);
        Visual->SetRelativeScale3D(BodySize * FVector(1. + .14 * Lunge, 1., 1. - .09 * Lunge));
        Visual->SetRelativeLocationAndRotation(BodyOffset + FVector(38. * Lunge, 0., 8. * Lunge),
            FRotator(-19. * Lunge, 0., 0.));
        return;
    }
    const FBoxSphereBounds Bounds = BodyMesh->GetBounds();
    const FVector Scale = BodySize * FVector(.64, .84, .82);
    const double Radius = FMath::Max(Bounds.BoxExtent.X * Scale.X, Bounds.BoxExtent.Z * Scale.Z);
    const FVector Position = GetOwner()->GetActorLocation();
    const double Travel = FVector::Dist(Position, LastRollVisualPosition);
    LastRollVisualPosition = Position;
    RollVisualAngle = FRotator::NormalizeAxis(RollVisualAngle - FMath::RadiansToDegrees(Travel / FMath::Max(1., Radius)));
    const FRotator Roll(RollVisualAngle, 0., 0.);
    Visual->SetRelativeScale3D(Scale);
    Visual->SetRelativeLocationAndRotation(FVector(BodyOffset.X, BodyOffset.Y, BodyOffset.Z + Radius + 2.)
        - Roll.RotateVector(Bounds.Origin * Scale), Roll);
}

void UJTSCreatureTacticsComponent::UpdateStunEffect()
{
    constexpr int32 StarCount = 4;
    if (StunStars.IsEmpty())
    {
        for (int32 Index = 0; Index < StarCount; ++Index)
        {
            auto* Star = NewObject<UStaticMeshComponent>(GetOwner());
            Star->SetupAttachment(GetOwner()->GetRootComponent());
            Star->SetStaticMesh(StunStarMesh);
            Star->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Star->SetCanEverAffectNavigation(false);
            Star->SetCastShadow(false);
            Star->RegisterComponent();
            StunStars.Add(Star);
        }
    }

    const double Now = GetWorld()->GetTimeSeconds();
    const FBoxSphereBounds Bounds = BodyMesh ? BodyMesh->GetBounds() : FBoxSphereBounds(FVector::ZeroVector, FVector(55.), 55.);
    const FVector Extent = Bounds.BoxExtent * BodySize;
    const double Height = BodyOffset.Z + StunnedBodyOffset.Z + Bounds.Origin.Z * BodySize.Z + Extent.Z + 32.;
    const double Radius = FMath::Clamp(Extent.Y + 15., 38., 85.);
    for (int32 Index = 0; Index < StarCount; ++Index)
    {
        const double Angle = Now * 5. + Index * UE_TWO_PI / StarCount;
        auto* Star = StunStars[Index].Get();
        Star->SetRelativeLocationAndRotation(
            FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, Height + 9. * FMath::Sin(Angle * 2.)),
            FRotator(58. + 14. * FMath::Sin(Angle), FMath::RadiansToDegrees(Angle) + 90., 25. * FMath::Sin(Angle)));
        Star->SetVisibility(true);
    }
}

float UJTSCreatureTacticsComponent::DamageMultiplier() const
{
    if ((Tactic == EJTSCreatureTactic::IceAmbush || Tactic == EJTSCreatureTactic::BurrowBite)
        && Posture != EJTSCreaturePosture::Attack
        && !(RoomWormMode == EJTSRoomWormMode::Ambush && Posture == EJTSCreaturePosture::Retreat)) return 0;
    if (Tactic==EJTSCreatureTactic::HeavyMiner) return .5f;
    if (Tactic == EJTSCreatureTactic::Roll && Posture == EJTSCreaturePosture::Stunned) return 2.f;
    return 1;
}
void UJTSCreatureTacticsComponent::RallyTo(AActor* Target, float Seconds)
{
    if (!GetOwner()->HasAuthority() || bPassive || !IsValid(Target) || Seconds<=0) return;
    RallyTarget=Target;
    RallyUntil=GetWorld()->GetTimeSeconds()+Seconds;
}
bool UJTSCreatureTacticsComponent::Update(AJTSPlanetAnchor* P,float Dt)
{
    auto* C=Cast<AJTSPlanetSurfaceCreature>(GetOwner()); if (!C || !C->HasAuthority() || Tactic==EJTSCreatureTactic::None || !P) return false;
    if (Tactic == EJTSCreatureTactic::GlowMite)
    {
        UpdateMite(*C, *P, Dt);
        return true;
    }
    if (bIsTamed || (AdultWormMesh && WormProgress() > 0.)) return true;
    if (!bInitialized)
    {
        Home = C->GetActorLocation();
        bInitialized = true;
        if (bSpawnAsRoomHatchling && RoomWormMode == EJTSRoomWormMode::None)
            ConfigureRoomWorm(AJTSInteriorZone::FindAt(GetWorld(), Home), &Home);
    }
    if (RoomWormMode != EJTSRoomWormMode::None)
    {
        UpdateRoomWorm(*C, Dt);
        return true;
    }
    const double Now=GetWorld()->GetTimeSeconds();
    if (Tactic == EJTSCreatureTactic::GridBUG)
    {
        UpdateGridBUG(*C, *P, Dt);
        return true;
    }
    if (Tactic == EJTSCreatureTactic::LightFlock && bPassive)
    {
        C->MoveTowards(Home+C->GetActorForwardVector().RotateAngleAxis(Now*25,P->GetRadialUpVector(Home))*180,50,Dt);
        return true;
    }
    if (auto* System = GetWorld()->GetSubsystem<UJTSMarsPerceptionSubsystem>())
    {
        if (Tactic == EJTSCreatureTactic::ShadowMantis) { UpdateMantis(*C, Dt); return true; }
        if (Tactic == EJTSCreatureTactic::Roll) { UpdateRoll(*C, *P, *System, Dt); return true; }
        if (Tactic == EJTSCreatureTactic::LightFlock) { UpdateFlock(*C, *P, *System, Dt); return true; }
        if (Tactic == EJTSCreatureTactic::IceAmbush) { UpdateIceAmbush(*C, *System, Dt); return true; }
        if (Tactic == EJTSCreatureTactic::IcePatrol) { UpdateIcePatrol(*C, *System, Dt); return true; }
        if (Tactic == EJTSCreatureTactic::BurrowBite) { UpdateBurrowBite(*C, *P, *System); return true; }
    }
    AJTSCharacter* Target=nullptr; float Best=FMath::Square(DetectRadius);
    for (TActorIterator<AJTSCharacter> It(GetWorld());It;++It)
    {
        if (It->IsBoarded() || It->GetHealthComponent()->IsDead()) continue;
        if (AJTSInteriorZone::FindAt(GetWorld(),It->GetActorLocation())!=AJTSInteriorZone::FindAt(GetWorld(),C->GetActorLocation())) continue;
        const float D=FVector::DistSquared(It->GetActorLocation(),C->GetActorLocation());
        if (D<Best) { Best=D; Target=*It; }
    }
    auto Hurt=[&](float Reach)
    {
        if (Target && Now>=NextHit && Best<FMath::Square(Reach))
        {
            FHitResult Hit; FCollisionQueryParams Q(SCENE_QUERY_STAT(CreatureAttack),false,C); Q.AddIgnoredActor(Target);
            if (!GetWorld()->LineTraceSingleByChannel(Hit,C->GetActorLocation()+C->GetActorUpVector()*60,Target->GetActorLocation(),ECC_Visibility,Q))
            { Target->GetHealthComponent()->ApplyDamage(Damage,nullptr,C); NextHit=Now+1.8; }
        }
    };
    if (Posture==EJTSCreaturePosture::Stunned) { if (Now>=StateUntil) SetPosture(EJTSCreaturePosture::Rest,2); return true; }
    if (RallyTarget.IsValid() && Now<RallyUntil)
    {
        const FVector Destination=RallyTarget->GetActorLocation();
        if (Posture!=EJTSCreaturePosture::Attack) SetPosture(EJTSCreaturePosture::Attack,float(RallyUntil-Now));
        if (FVector::DistSquared(C->GetActorLocation(),Destination)>FMath::Square(160.f))
            C->MoveTowards(Destination,AttackSpeed,Dt);
        else if (Now>=NextRallyStrike)
        {
            C->SetState(EJTSForagerState::Attack,.5f);
            UGameplayStatics::ApplyDamage(RallyTarget.Get(),Damage,nullptr,C,nullptr);
            NextRallyStrike=Now+1.8;
        }
        Hurt(180);
        return true;
    }
    if (RallyUntil>0)
    {
        RallyTarget.Reset();
        RallyUntil=0;
        SetPosture(EJTSCreaturePosture::Retreat,3);
    }
    if (!BodyMesh && (Tactic == EJTSCreatureTactic::HeavyMiner || Tactic == EJTSCreatureTactic::FeignWreck))
    {
        if ((C->State == EJTSForagerState::Hit || C->State == EJTSForagerState::Attack
            || C->State == EJTSForagerState::Startle) && Now < C->StateEnd)
            return true;
        if (Tactic == EJTSCreatureTactic::FeignWreck && !bAwake)
        {
            bAwake = (Target && Best < FMath::Square(450.f)) || C->State == EJTSForagerState::Hit;
            if (bAwake)
            {
                SetPosture(EJTSCreaturePosture::Warning, 0);
                C->SetState(EJTSForagerState::Startle, 0);
            }
            return true;
        }
        const auto DesiredPosture = Target ? EJTSCreaturePosture::Attack : EJTSCreaturePosture::Rest;
        if (Posture != DesiredPosture) SetPosture(DesiredPosture, 0);
        if (Target)
        {
            const double PreviousHit = NextHit;
            Hurt(Tactic == EJTSCreatureTactic::HeavyMiner ? 300.f : 170.f);
            if (NextHit != PreviousHit)
            {
                C->SetState(EJTSForagerState::Attack, 0);
                return true;
            }
            if (C->State != EJTSForagerState::Walk) C->SetState(EJTSForagerState::Walk, 0);
            C->MoveTowards(Target->GetActorLocation(), AttackSpeed, Dt);
        }
        else if (C->State != EJTSForagerState::Idle)
        {
            C->SetState(EJTSForagerState::Idle, 0);
            bAwake = false;
        }
        return true;
    }
    if (Tactic==EJTSCreatureTactic::FeignWreck || Tactic==EJTSCreatureTactic::CeilingRunner)
    {
        bAwake|=(Target && Best<FMath::Square(450.f)) || C->Health->GetHealthNormalized()<1;
        if (!bAwake) return true;
        if (Posture==EJTSCreaturePosture::Rest) { SetPosture(EJTSCreaturePosture::Warning,1); return true; }
        if (Posture==EJTSCreaturePosture::Warning && Now<StateUntil) return true;
        if (Posture!=EJTSCreaturePosture::Attack) SetPosture(EJTSCreaturePosture::Attack,60);
        if (Target) { C->MoveTowards(Target->GetActorLocation(),AttackSpeed,Dt); Hurt(170); }
        return true;
    }
    if (Tactic==EJTSCreatureTactic::HeavyMiner) { if (Target) { C->MoveTowards(Target->GetActorLocation(),AttackSpeed,Dt); Hurt(300); } return true; }
    return true;
}
void UJTSCreatureTacticsComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, bAtGridBUGStation);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, Posture);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, bRollMelee);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, RollMeleeStartedAt);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, ObscuredPlayer);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, BurrowAttackStarted);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, RoomWormMode);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, bIsTamed);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, WormTransitionStart);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, RoomBurrowPlanes);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, RoomWormBiteAt);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, RoomWormDiveAt);
    DOREPLIFETIME(UJTSCreatureTacticsComponent, bBurrowSweep);
}
