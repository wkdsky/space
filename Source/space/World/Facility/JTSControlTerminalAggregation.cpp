#include "space/World/Facility/JTSControlTerminal.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "space/Components/JTSFacilityConditionComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"

bool AJTSControlTerminal::IsAggregationScreenOn() const
{
    return bAggregationTerminal && !DockedItem.IsEmpty() && Conditions->IsSatisfied();
}

bool AJTSControlTerminal::HasAggregationOverlay() const
{
    return IsAggregationScreenOn() && IsCradleSeated();
}

bool AJTSControlTerminal::IsAggregationAuthorized() const
{
    const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
    return bAggregationTerminal && State && !AggregationGrantFlag.IsNone()
        && State->FacilityFlagIds.Contains(AggregationGrantFlag);
}

bool AJTSControlTerminal::HasAggregationSource(int32 Index) const
{
    if (!bAggregationTerminal || !AggregationSourceFlags.IsValidIndex(Index)) return false;
    const FName Id = AggregationSourceFlags[Index];
    if (Id.IsNone() || AggregationSourceFlags.IndexOfByKey(Id) != Index) return false;
    const auto* State = GetWorld() ? GetWorld()->GetGameState<AJTSGameState>() : nullptr;
    return DockedItem.CredentialIds.Contains(Id) || (State && (State->HasImportantItem(Id) || State->FacilityFlagIds.Contains(Id)));
}

int32 AJTSControlTerminal::GetAggregationSourceCount() const
{
    int32 Count = 0;
    for (int32 Index = 0; Index < AggregationSourceFlags.Num(); ++Index)
        Count += HasAggregationSource(Index);
    return Count;
}

bool AJTSControlTerminal::IsAggregationReady() const
{
    return AggregationSourceFlags.Num() == 3 && GetAggregationSourceCount() == 3;
}

bool AJTSControlTerminal::CanExecuteSecondaryInteraction(APawn* Pawn) const
{
    return IsAggregationScreenOn() && DockedItem.ItemId == EJTSItemId::PortableCommunicator
        && IsCradleSeated() && !AggregationGrantFlag.IsNone() && !IsAggregationAuthorized()
        && IsAggregationReady() && CanInteract_Implementation(Pawn);
}

void AJTSControlTerminal::ExecuteSecondaryInteraction(APawn* Pawn)
{
    if (!HasAuthority() || !CanExecuteSecondaryInteraction(Pawn) || !GetGameInstance()) return;
    auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
    if (!Expedition) return;

    DockedItem.CredentialIds.AddUnique(AggregationGrantFlag);
    SaveAggregationDock();
    // Commit the flag before RecordImportantItem performs its immediate progression save.
    Expedition->SetFacilityFlag(AggregationGrantFlag);
    Expedition->RecordImportantItem(AggregationGrantFlag);
    RefreshVisuals();
    ForceNetUpdate();
}

void AJTSControlTerminal::SaveAggregationDock()
{
    if (!HasAuthority() || AggregationGrantFlag.IsNone() || !GetGameInstance()) return;
    if (auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
    {
        auto& Items = Expedition->GetMutableSnapshot().AggregationDockedItems;
        if (DockedItem.IsEmpty()) Items.Remove(AggregationGrantFlag);
        else Items.Add(AggregationGrantFlag, DockedItem);
        Expedition->RequestSave();
    }
}

void AJTSControlTerminal::BindGameState(AGameStateBase* NewState)
{
    if (auto* State = BoundGameState.Get())
    {
        State->OnExpeditionStateChanged.RemoveAll(this);
        State->OnMarsBMBatteryChanged.RemoveAll(this);
    }
    BoundGameState = Cast<AJTSGameState>(NewState);
    if (auto* State = BoundGameState.Get())
    {
        if (bAggregationTerminal)
        {
            State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::OnAggregationProgressionChanged);
            if (GetNetMode() != NM_DedicatedServer)
                State->OnMarsBMBatteryChanged.AddUniqueDynamic(this, &ThisClass::RefreshScreenContent);
        }
        else if (GetNetMode() != NM_DedicatedServer)
        {
            State->OnExpeditionStateChanged.AddUniqueDynamic(this, &ThisClass::RefreshScreenContent);
            if (bRequiresMediumBMBattery)
                State->OnMarsBMBatteryChanged.AddUniqueDynamic(this, &ThisClass::RefreshScreenContent);
        }
    }
    if (bAggregationTerminal) OnAggregationProgressionChanged();
    else RefreshScreenContent();
}

void AJTSControlTerminal::OnAggregationProgressionChanged()
{
    if (HasAuthority() && GetGameInstance())
        if (const auto* Expedition = GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>())
        {
            const auto* Saved = Expedition->GetSnapshot().AggregationDockedItems.Find(AggregationGrantFlag);
            const FJTSItemInstance Item = Saved && Saved->ItemId == EJTSItemId::PortableCommunicator ? *Saved : FJTSItemInstance();
            if (DockedItem.InstanceId != Item.InstanceId || DockedItem.CredentialIds != Item.CredentialIds)
            {
                if (DockedItem.InstanceId != Item.InstanceId) CradleTransitionTime = 0.;
                DockedItem = Item;
                ForceNetUpdate();
            }
        }
    RefreshVisuals();
}
