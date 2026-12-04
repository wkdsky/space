#include "space/World/Facility/JTSInteriorTransit.h"
#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Engine/GameInstance.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "space/World/JTSPlanetEnemySettlement.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "space/Components/JTSInteriorStateComponent.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
AJTSInteriorTransit::AJTSInteriorTransit()
{
    bReplicates=true; PrimaryActorTick.bCanEverTick=true; PrimaryActorTick.bStartWithTickEnabled=false; PrimaryActorTick.TickInterval=.03f;
    Mesh=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh")); SetRootComponent(Mesh);
    Mesh->SetCollisionProfileName(TEXT("BlockAll"));
    Conditions=CreateDefaultSubobject<UJTSFacilityConditionComponent>(TEXT("Conditions"));
}
bool AJTSInteriorTransit::CanInteract_Implementation(APawn* Pawn) const
{
    auto* C=Cast<AJTSCharacter>(Pawn);
    if (!InsideUnlockFlag.IsNone() && !bInsideEndpoint)
    {
        const auto* State=GetWorld()->GetGameState<AJTSGameState>();
        if (!State || !State->FacilityFlagIds.Contains(InsideUnlockFlag)) return false;
    }
    return C && !C->IsBoarded() && !C->GetHealthComponent()->IsDead() && IsValid(Destination)
        && !Pending.Contains(Pawn) && FVector::DistSquared(Pawn->GetActorLocation(),GetActorLocation())<FMath::Square(350.f);
}
bool AJTSInteriorTransit::CanExecuteInteraction_Implementation(APawn* Pawn) const { return CanInteract_Implementation(Pawn) && Conditions->IsSatisfied(); }
FText AJTSInteriorTransit::GetInteractionPrompt_Implementation(APawn*) const
{
    if (!Conditions->IsSatisfied()) return LockedPrompt.IsEmpty()?NSLOCTEXT("JTS","TransitLocked","通道锁定 · 前置条件尚未满足"):LockedPrompt;
    return FText::Format(NSLOCTEXT("JTS","Transit","[E] {0}"),DisplayName);
}
void AJTSInteriorTransit::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    auto* Rider = CastChecked<AJTSCharacter>(Pawn);
    const bool bCombatRide = RideRoom && RideBoardingPoint && RideSeconds > 0.f;
    if (bCombatRide)
    {
        const FVector Berth = RideBoardingPoint->GetActorLocation()
            + RideBoardingPoint->GetActorRightVector() * (Pending.Num() - 1.5f) * 95.f;
        if (!Rider->TeleportTo(Berth, RideBoardingPoint->GetActorRotation(), false, false)) return;
        if (auto* Controller = Rider->GetController()) Controller->SetControlRotation(RideBoardingPoint->GetActorRotation());
    }
    Pending.Add(Pawn);
    if (RideSeconds>0)
    {
        if (!bRiding)
        {
            const auto* State = GetWorld()->GetGameState();
            RideStartedAt = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
            bRiding = true;
            OnRep_Riding();
            const auto* Zone = RideRoom ? RideRoom.Get() : AJTSInteriorZone::FindAt(GetWorld(), GetActorLocation());
            if (RideGuards && Zone)
            {
                RideGuards->Activate(Zone->Planet, this);
                RideGuards->RallyLivingEnemies(Pawn, RideSeconds);
            }
            ForceNetUpdate();
        }
        if (RideViewStart && RideViewEnd)
            if (auto* Interior = Pawn->FindComponentByClass<UJTSInteriorStateComponent>())
            {
                const float IntroSeconds = bCombatRide ? FMath::Min(2.f, RideSeconds) : RideSeconds;
                Interior->ClientBeginRideView(RideViewStart, RideViewEnd, IntroSeconds);
                if (bCombatRide)
                {
                    FTimerHandle IntroTimer;
                    GetWorldTimerManager().SetTimer(IntroTimer, FTimerDelegate::CreateWeakLambda(Interior,
                        [Interior]() { Interior->ClientFade(false); }), IntroSeconds, false);
                }
            }
        if (auto* PC=Cast<AJTSPlayerController>(Pawn->GetController())) PC->ClientPlayExpeditionSound(RideSound);
        auto* C=Cast<AJTSCharacter>(Pawn); C->GetCharacterMovement()->StopMovementImmediately(); if (!bCombatRide) C->GetCharacterMovement()->DisableMovement();
        if (auto* PC=Cast<AJTSPlayerController>(C->GetController()); bShowRideNotice && PC) PC->ClientShowExpeditionNotice(NSLOCTEXT("JTS","CageRide","货笼正在下降 · 守住笼门"));
    }
    else if (auto* S=Pawn->FindComponentByClass<UJTSInteriorStateComponent>()) S->ClientFade(true);
    const auto* State = GetWorld()->GetGameState();
    const double Now = State ? State->GetServerWorldTimeSeconds() : GetWorld()->GetTimeSeconds();
    const float Duration = bCombatRide ? RideSeconds - float(Now - RideStartedAt) : TransitSeconds + RideSeconds;
    FTimerHandle Handle;
    GetWorldTimerManager().SetTimer(Handle,FTimerDelegate::CreateWeakLambda(this,[this,Weak=TWeakObjectPtr<APawn>(Pawn)]()
    {
        if (RideSeconds>0 && Weak.IsValid())
        {
            if (auto* S=Weak->FindComponentByClass<UJTSInteriorStateComponent>()) S->ClientFade(true);
            FTimerHandle Fade; GetWorldTimerManager().SetTimer(Fade,FTimerDelegate::CreateWeakLambda(this,[this,Weak](){CompleteTransit(Weak);}),.3f,false);
        }
        else CompleteTransit(Weak);
    }),FMath::Max(.26f, Duration - ((bCombatRide || bIncludeFadeInRideTime) && RideSeconds > 0.f ? .3f : 0.f)),false);
}
void AJTSInteriorTransit::CompleteTransit(TWeakObjectPtr<APawn> Weak)
{
    Pending.Remove(Weak); if (Pending.IsEmpty() && bRiding) { bRiding=false; OnRep_Riding(); if (RideGuards) RideGuards->Deactivate(); ForceNetUpdate(); }
    auto* C=Cast<AJTSCharacter>(Weak.Get()); if (!C) return;
    C->GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    const bool bCanArrive = RideRoom && RideBoardingPoint
        ? IsValid(Destination) && !C->IsBoarded() && !C->GetHealthComponent()->IsDead()
            && RideRoom->Contains(C->GetActorLocation()) && Conditions->IsSatisfied()
        : CanExecuteInteraction_Implementation(C);
    if (bCanArrive)
    {
        C->GetCharacterMovement()->StopMovementImmediately();
        const int32 Remaining = Pending.Num();
        const int32 Lane = (Remaining % 2 == 0 ? -1 : 1) * ((Remaining + 1) / 2);
        const FVector Landing = Destination->GetActorLocation() + Destination->GetActorRightVector() * Lane * ArrivalSpacing;
        if (C->TeleportTo(Landing, Destination->GetActorRotation(), false, false))
        {
            if (auto* PC=C->GetController()) PC->SetControlRotation(Destination->GetActorRotation());
            if (bInsideEndpoint && !InsideUnlockFlag.IsNone() && GetGameInstance())
                if (auto* Expedition=GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
                {
                    Expedition->SetFacilityFlag(InsideUnlockFlag);
                    if (!UnlockCoordinate.IsNone()) Expedition->LoadCoordinate(UnlockCoordinate);
                }
        }
    }
    if (auto* S=C->FindComponentByClass<UJTSInteriorStateComponent>()) S->ClientFade(false);
}
void AJTSInteriorTransit::EndPlay(const EEndPlayReason::Type R)
{
    for (auto Weak:Pending) if (auto* C=Cast<AJTSCharacter>(Weak.Get())) { C->GetCharacterMovement()->SetMovementMode(MOVE_Walking); if (auto* S=C->FindComponentByClass<UJTSInteriorStateComponent>()) S->ClientFade(false); }
    Super::EndPlay(R);
}

void AJTSInteriorTransit::OnRep_Riding()
{
    SetActorTickEnabled(bRiding);
    for (auto A:RideWalls) if (IsValid(A))
    {
        if (bRiding) WallOrigins.FindOrAdd(A)=A->GetActorLocation();
        else if (const auto* P=WallOrigins.Find(A))
        {
            A->SetActorLocation(*P,false);
            if (!RideStrata.IsEmpty())
                if (auto* MeshComp = Cast<UStaticMeshComponent>(A->GetRootComponent()))
                    MeshComp->SetStaticMesh(RideStrata[0]);
        }
    }
    if (!bRiding) WallOrigins.Reset();
}
void AJTSInteriorTransit::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (!RideStrata.IsEmpty() && RideRoom && GetWorld()->GetGameState())
    {
        const double Age = FMath::Max(0., GetWorld()->GetGameState()->GetServerWorldTimeSeconds() - RideStartedAt);
        const double Length = FMath::Max(1.f, RideWallRepeatDistance);
        const double Distance = Age * 450.;
        for (int32 Index = 0; Index < RideWalls.Num(); ++Index)
        {
            AActor* Wall = RideWalls[Index];
            const FVector* Origin = WallOrigins.Find(Wall);
            if (!Origin || !IsValid(Wall)) continue;
            const double Shift = Distance - Length * RideWalls.Num()
                * FMath::FloorToDouble((Distance / Length + Index) / RideWalls.Num());
            Wall->SetActorLocation(*Origin + RideRoom->GetActorUpVector() * Shift, false);
            const double SampleTime = Age - (Shift + (Index - 1) * Length) / 450.;
            const int32 Band = FMath::Clamp(FMath::FloorToInt(SampleTime * RideStrata.Num() / FMath::Max(1.f, RideSeconds)), 0, RideStrata.Num()-1);
            if (auto* MeshComp = Cast<UStaticMeshComponent>(Wall->GetRootComponent()))
                if (RideStrata[Band] && MeshComp->GetStaticMesh() != RideStrata[Band]) MeshComp->SetStaticMesh(RideStrata[Band]);
        }
        return;
    }
    const float Offset=FMath::Fmod(GetWorld()->GetTimeSeconds()*450.f,FMath::Max(1.f, RideWallRepeatDistance));
    for (auto& Pair:WallOrigins) if (Pair.Key.IsValid()) Pair.Key->SetActorLocation(Pair.Value+GetActorUpVector()*Offset,false);
}
void AJTSInteriorTransit::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(AJTSInteriorTransit,RideStartedAt); DOREPLIFETIME(AJTSInteriorTransit,bRiding);
}
