#include "space/Planets/Mars/JTSBMRecycler.h"

#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Engine/GameInstance.h"
#include "Net/UnrealNetwork.h"
#include "TimerManager.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Items/JTSBiologicalYield.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/UI/JTSBMPanelWidget.h"

AJTSBMRecycler::AJTSBMRecycler()
{
	Screen = CreateDefaultSubobject<UWidgetComponent>(TEXT("Screen"));
	Screen->SetupAttachment(GetRootComponent());
	Screen->SetDrawSize(FVector2D(1120, 600));
	Screen->SetWidgetClass(UJTSBMPanelWidget::StaticClass());
	Screen->SetBlendMode(EWidgetBlendMode::Opaque);
	Screen->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Screen->SetRedrawTime(.2f);
}

void AJTSBMRecycler::BeginPlay()
{
	if (HasAuthority() && !SaveId.IsNone())
	{
		if (const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
			if (const auto* Saved = Expedition->GetSnapshot().BMRecyclers.Find(SaveId)) State = *Saved;
	}
	Super::BeginPlay();
	if (GetNetMode() == NM_DedicatedServer) return;
	Screen->InitWidget();
	if (auto* Widget = Cast<UJTSBMPanelWidget>(Screen->GetUserWidgetObject())) Widget->SetPanel(EJTSBMPanel::Recycler);
	RefreshScreen();
	GetWorldTimerManager().SetTimer(ScreenTimer, this, &ThisClass::RefreshScreen, .2f, true);
}

void AJTSBMRecycler::EndPlay(EEndPlayReason::Type Reason)
{
	GetWorldTimerManager().ClearTimer(ScreenTimer);
	Super::EndPlay(Reason);
}

void AJTSBMRecycler::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AJTSBMRecycler, State);
	DOREPLIFETIME(AJTSBMRecycler, ProcessEndsAt);
}

bool AJTSBMRecycler::CanExecuteInteraction_Implementation(APawn* Pawn) const
{
	if (!CanInteract_Implementation(Pawn)) return false;
	const auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
	return Inventory && (Inventory->GetActiveItem().IsBiologicalCorpse() || State.Food > 0 || State.Water > 0);
}

void AJTSBMRecycler::Interact_Implementation(APawn* Pawn)
{
	if (!HasAuthority() || !CanExecuteInteraction_Implementation(Pawn)) return;
	auto* Inventory = Pawn->FindComponentByClass<UJTSInventoryComponent>();
	const FJTSItemInstance Active = Inventory->GetActiveItem();
	if (Active.IsBiologicalCorpse())
	{
		FJTSBMCorpseBatch Batch;
		Batch.Species = Active.SpecimenId;
		Batch.LifeStage = Active.CreatureLifeStage;
		Batch.Count = Active.StackCount;
		if (!Inventory->TryConsumeActiveItem(Active.ItemId, Active.StackCount)) return;
		if (!State.Queue.IsEmpty() && State.Queue.Last().IsSameKind(Batch)
			&& State.Queue.Last().Count <= MAX_int32 - Batch.Count)
			State.Queue.Last().Count += Batch.Count;
		else
			State.Queue.Add(Batch);
		if (ProcessEndsAt <= 0.) ProcessEndsAt = GetServerTime() + GetProcessSeconds();
	}
	else
	{
		const auto Collect = [Inventory](EJTSItemId Id, int32& Count)
		{
			if (Count <= 0) return;
			int32 Remaining = Count;
			Inventory->TryAddItem(UJTSItemDefinitionLibrary::MakeInstance(Id, Count), Remaining);
			Count = Remaining;
		};
		const int32 PreviousFood = State.Food;
		const int32 PreviousWater = State.Water;
		Collect(EJTSItemId::Food, State.Food);
		Collect(EJTSItemId::Water, State.Water);
		if (PreviousFood == State.Food && PreviousWater == State.Water) return;
	}
	PersistState();
}

FVector AJTSBMRecycler::GetInteractionPromptAnchor_Implementation() const
{
	return GetDeviceInteractionPoint();
}

FText AJTSBMRecycler::GetInteractionLabel_Implementation() const
{
	return NSLOCTEXT("BM", "RecyclerName", "生物回收装置");
}

FText AJTSBMRecycler::GetInteractionPrompt_Implementation(APawn* Pawn) const
{
	const auto* Inventory = Pawn ? Pawn->FindComponentByClass<UJTSInventoryComponent>() : nullptr;
	const FJTSItemInstance Item = Inventory ? Inventory->GetActiveItem() : FJTSItemInstance{};
	if (Item.IsBiologicalCorpse())
		return FText::Format(NSLOCTEXT("BM", "RecyclerDeposit", "[E] 投入当前格尸体 ×{0}"), Item.StackCount);
	if (State.Food > 0 || State.Water > 0)
		return NSLOCTEXT("BM", "RecyclerCollect", "[E] 领取食物和水");
	return NSLOCTEXT("BM", "RecyclerSelectCorpse", "选中尸体所在格后按 [E] 投入");
}

float AJTSBMRecycler::GetProcessSeconds() const
{
	return State.Queue[0].LifeStage == EJTSCreatureLifeStage::Juvenile ? JuvenileSeconds : AdultSeconds;
}

float AJTSBMRecycler::GetProgress() const
{
	if (State.Queue.IsEmpty() || ProcessEndsAt <= 0.) return 0.f;
	return FMath::Clamp(1.f - float((ProcessEndsAt - GetServerTime()) / GetProcessSeconds()), 0.f, 1.f);
}

void AJTSBMRecycler::UpdateDevice()
{
	if (State.Queue.IsEmpty()) return;
	const double Now = GetServerTime();
	if (ProcessEndsAt <= 0.)
	{
		ProcessEndsAt = Now + GetProcessSeconds();
		return;
	}
	if (Now < ProcessEndsAt) return;

	const auto Yield = FJTSBiologicalYield::ForCorpse(State.Queue[0].LifeStage);
	if (State.Food > MAX_int32 - Yield.Food || State.Water > MAX_int32 - Yield.Water) return;
	State.Food += Yield.Food;
	State.Water += Yield.Water;
	if (--State.Queue[0].Count == 0) State.Queue.RemoveAt(0);
	ProcessEndsAt = State.Queue.IsEmpty() ? 0. : Now + GetProcessSeconds();
	PersistState();
}

void AJTSBMRecycler::RefreshScreen()
{
	if (auto* Widget = Cast<UJTSBMPanelWidget>(Screen->GetUserWidgetObject()))
		Widget->RefreshRecycler(State, GetProgress(), GetServerTime());
}

void AJTSBMRecycler::PersistState()
{
	ForceNetUpdate();
	if (SaveId.IsNone()) return;
	if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
	{
		Expedition->GetMutableSnapshot().BMRecyclers.Add(SaveId, State);
		Expedition->RequestSave();
	}
}
