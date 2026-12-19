#include "space/Planets/Mars/JTSB2StorageRack.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "space/Player/JTSCharacter.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "Net/UnrealNetwork.h"

AJTSB2StorageRack::AJTSB2StorageRack()
{
    bAlwaysRelevant = true;
}

void AJTSB2StorageRack::BeginPlay()
{
    Super::BeginPlay();
    GetWorldTimerManager().ClearTimer(DeviceTimer);
    MoveRack();
}

void AJTSB2StorageRack::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(AJTSB2StorageRack, bExtended);
}

FVector AJTSB2StorageRack::GetDeviceInteractionPoint() const { return Mesh->GetComponentLocation(); }

FVector AJTSB2StorageRack::GetRackExtent() const
{
    const FTransform ScaleOnly(FQuat::Identity, FVector::ZeroVector, Mesh->GetComponentScale());
    return Mesh->CalcBounds(ScaleOnly).BoxExtent;
}

FVector AJTSB2StorageRack::GetHandleLocation(const FVector& Reference) const
{
    const FVector Center = GetDeviceInteractionPoint();
    const FVector Axis = GetActorForwardVector();
    return Center + Axis * FMath::CopySign(GetRackExtent().X, FVector::DotProduct(Reference - Center, Axis));
}

bool AJTSB2StorageRack::CanInteract_Implementation(APawn* Pawn) const
{
    if (!IsValid(Rack) || !UJTSMarsPerceptionSubsystem::IsActivePlayer(Cast<AJTSCharacter>(Pawn))
        || Pawn->GetWorld() != GetWorld()) return false;
    const FVector Position = Pawn->GetActorLocation();
    const FVector End = GetHandleLocation(Position);
    const FVector Local = GetActorQuat().UnrotateVector(Position - GetDeviceInteractionPoint());
    const FVector Extent = GetRackExtent();
    if (FMath::Abs(Local.X) < Extent.X || FMath::Abs(Local.Y) > Extent.Y + 15.
        || FVector::DistSquared(Position, End) > FMath::Square(210.)) return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(B2RackReach), false, Pawn);
    Query.AddIgnoredActor(this);
    Query.AddIgnoredActor(Rack);
    return !GetWorld()->LineTraceTestByChannel(Pawn->GetPawnViewLocation(), End, ECC_Visibility, Query);
}

bool AJTSB2StorageRack::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
    return IsValid(Rack) && CanInteract_Implementation(Pawn);
}

void AJTSB2StorageRack::Interact_Implementation(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
    const FVector Start = GetDeviceInteractionPoint();
    const FVector Delta = GetActorForwardVector() * (bExtended ? -Travel : Travel);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(B2Rack),false,Rack);
    Query.AddIgnoredActor(this);
    Query.AddIgnoredActor(Pawn);
    if (GetWorld()->SweepTestByChannel(Start, Start + Delta, GetActorQuat(), ECC_Pawn,
        FCollisionShape::MakeBox(GetRackExtent() - FVector(1.)), Query)) return;
    // When pulling, the operator backs away with the handle. Check the entire path first.
    if (FVector::DotProduct(Pawn->GetActorLocation() - Start, Delta) > 0.)
    {
        auto* Capsule = Cast<UCapsuleComponent>(Pawn->GetRootComponent());
        if (!Capsule || GetWorld()->SweepTestByChannel(Pawn->GetActorLocation(), Pawn->GetActorLocation() + Delta,
            Capsule->GetComponentQuat(), ECC_Pawn, Capsule->GetCollisionShape(-1.f), Query)) return;
        Pawn->AddActorWorldOffset(Delta, false, nullptr, ETeleportType::TeleportPhysics);
    }
    bExtended = !bExtended;
    MoveRack();
    ForceNetUpdate();
}

void AJTSB2StorageRack::MoveRack()
{
    if (!IsValid(Rack)) return;
    const double X = bExtended ? Travel : 0;
    Rack->SetActorLocation(GetActorLocation()+GetActorForwardVector()*X);
    Mesh->SetRelativeLocation(FVector(X,0,GetRackExtent().Z));
}

FText AJTSB2StorageRack::GetInteractionLabel_Implementation() const { return FText::FromString(TEXT("储物架")); }
FText AJTSB2StorageRack::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
    return FText::FromString(bExtended ? TEXT("[E] 推回") : TEXT("[E] 拉出 · 侧身避让"));
}
