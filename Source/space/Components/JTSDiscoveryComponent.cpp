#include "space/Components/JTSDiscoveryComponent.h"
#include "Engine/World.h"
#include "Engine/GameInstance.h"
#include "Net/UnrealNetwork.h"
#include "space/Core/JTSGameState.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Items/JTSItemDefinition.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
bool IsInitiallyKnownWithoutCatalog(EJTSItemId Id)
{
	if (Id == EJTSItemId::Vermicake) return false;
	EJTSResourceType Resource;
	return !UJTSItemDefinitionLibrary::TryGetResourceType(Id, Resource)
		|| Id == EJTSItemId::Fuel || Id == EJTSItemId::Water || Id == EJTSItemId::Food;
}
}

UJTSDiscoveryComponent::UJTSDiscoveryComponent() { SetIsReplicatedByDefault(true); PrimaryComponentTick.bCanEverTick=false; }
UJTSDiscoveryComponent* UJTSDiscoveryComponent::Find(const UObject* C)
{
	const UWorld* W=C?C->GetWorld():nullptr;
	const AJTSGameState* S=W?W->GetGameState<AJTSGameState>():nullptr;
	return S?S->GetDiscoveryComponent():nullptr;
}
void UJTSDiscoveryComponent::BeginPlay()
{
	Super::BeginPlay();
	if(GetOwner()->HasAuthority() && GetWorld()->GetGameInstance())
		if(auto* E=GetWorld()->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>()) Records=E->GetSnapshot().AnalyzedTypes;
}
void UJTSDiscoveryComponent::SetCatalog(UJTSAnalysisCatalog* Value)
{
	if(GetOwner()->HasAuthority() && Value) { Catalog=Value; OnRep_Catalog(); GetOwner()->ForceNetUpdate(); }
}
const FJTSAnalyzedTypeRecord* UJTSDiscoveryComponent::GetRecord(EJTSItemId Id,FName Species) const
{ return Records.FindByPredicate([Id,Species](const FJTSAnalyzedTypeRecord& R){return R.ItemId==Id && R.SpecimenId==Species;}); }
bool UJTSDiscoveryComponent::Knows(EJTSItemId Id,FName Species) const
{
	if(GetRecord(Id,Species)) return true;
	if(GetCatalog()) if(const auto* E=GetCatalog()->Find(Id,Species)) return E->bInitiallyKnown;
	// Natural resources default to unidentified, even before the configured catalogue replicates.
	return IsInitiallyKnownWithoutCatalog(Id);
}
bool UJTSDiscoveryComponent::IsKnown(const UObject* C,EJTSItemId Id,FName Species)
{
	if(Id != EJTSItemId::Vermicake && Id != EJTSItemId::MoonAntCorpse && !AJTSSpaceWorldManager::FindSpaceWorldManager(C)) return true;
	if(auto* D=Find(C)) return D->Knows(Id,Species);
	return IsInitiallyKnownWithoutCatalog(Id);
}
FText UJTSDiscoveryComponent::DisplayName(const UObject* C,EJTSItemId Id,FName Species)
{
	if(!IsKnown(C,Id,Species)) return FText::FromString(TEXT("???"));
	if(auto* D=Find(C)) if(D->GetCatalog()) if(const auto* E=D->GetCatalog()->Find(Id,Species)) return E->Name;
	return UJTSItemDefinitionLibrary::GetItemDisplayName(Id);
}

FText UJTSDiscoveryComponent::DisplayName(const UObject* Context, const FJTSItemInstance& Item)
{
	if (Item.IsBiologicalCorpse()) return CreatureName(Context, Item.SpecimenId, Item.CreatureLifeStage, true);
	return Item.bNeedsHandScan ? FText::FromString(TEXT("???")) : DisplayName(Context, Item.ItemId, Item.SpecimenId);
}

FText UJTSDiscoveryComponent::CreatureName(const UObject* Context, FName Species, EJTSCreatureLifeStage Stage, bool bDead)
{
	const EJTSItemId Id = EJTSItemId::MoonAntCorpse;
	FText Name = DisplayName(Context, Id, Species);
	if (IsKnown(Context, Id, Species))
	{
		const auto* Discovery = Find(Context);
		const auto* Catalog = Discovery ? Discovery->GetCatalog() : nullptr;
		const auto* Entry = Catalog ? Catalog->Find(Id, Species) : nullptr;
		if ((Entry && Entry->bHasCreatureLifeStages) || Stage == EJTSCreatureLifeStage::Juvenile)
		{
			Name = FText::Format(Stage == EJTSCreatureLifeStage::Juvenile
				? NSLOCTEXT("JTS", "JuvenileCreatureName", "{0}（幼年）")
				: NSLOCTEXT("JTS", "AdultCreatureName", "{0}（成年）"), Name);
		}
	}
	return bDead ? FText::Format(NSLOCTEXT("JTS", "DeadCreatureName", "{0}[死亡]"), Name) : Name;
}
void UJTSDiscoveryComponent::StampPickup(const UObject* C,FJTSItemInstance& Item,float Span,int32 Variant)
{
	// Dropped/carried samples retain their true provenance; moving them to another planet is not a discovery.
	if(Item.ObservedPlanetIds.IsEmpty())
	{
		if(const UWorld* W=C?C->GetWorld():nullptr) if(const auto* S=W->GetGameState<AJTSGameState>())
			if(!S->GetCurrentPlanetId().IsEmpty()) Item.ObservedPlanetIds.Add(FName(*S->GetCurrentPlanetId()));
	}
	if(Item.SampleSpanCm<=0) Item.SampleSpanCm=FMath::Clamp(Span,1.f,2000.f);
	Item.SampleVisualVariant=Variant;
}
bool UJTSDiscoveryComponent::Analyze(const FJTSItemInstance& Item)
{
	if(!GetOwner()->HasAuthority() || Item.IsEmpty()) return false;
	FJTSAnalyzedTypeRecord* R=Records.FindByPredicate([&](const FJTSAnalyzedTypeRecord& V){return V.ItemId==Item.ItemId && V.SpecimenId==Item.SpecimenId;});
	bool Changed=!R;
	if(!R) { FJTSAnalyzedTypeRecord New; New.ItemId=Item.ItemId; New.SpecimenId=Item.SpecimenId; R=&Records.Add_GetRef(New); }
	for(FName P:Item.ObservedPlanetIds) if(!P.IsNone() && !R->Sources.Contains(P)) { R->Sources.Add(P); Changed=true; }
	if(Changed) Persist();
	return Changed;
}
void UJTSDiscoveryComponent::ObservePickup(const FJTSItemInstance& Item) { if(Knows(Item.ItemId,Item.SpecimenId)) Analyze(Item); }
void UJTSDiscoveryComponent::OnRep_Catalog()
{
	ExtendedCatalog = nullptr;
	const auto Id = EJTSItemId::MoonAntCorpse;
	// Existing Mars catalogues predate the B2 specimen. Never alter the shared asset.
	if (!Catalog || !Catalog->Find(Id, TEXT("Mars_Icegill")) || Catalog->Find(Id, TEXT("ShadowMantis"))) return;
	ExtendedCatalog = DuplicateObject<UJTSAnalysisCatalog>(Catalog, this);
	auto& Entry = ExtendedCatalog->Entries.AddDefaulted_GetRef();
	Entry.ItemId = Id;
	Entry.SpecimenId = TEXT("ShadowMantis");
	Entry.Name = NSLOCTEXT("JTS","B2Mantis","影螳");
	Entry.Description = NSLOCTEXT("JTS","B2MantisDesc","火星生态基地 B2 区标本。");
	Entry.bHasCreatureLifeStages = true;
}

bool UJTSDiscoveryComponent::RegisterEcoSpecimens()
{
	if (!GetOwner() || !GetOwner()->HasAuthority()) return false;
	bool Changed = false;
	for (FName Species : { FName("BioLouseYoung"), FName("BioLouseAdult"), FName("ShadowMantis"),
		FName("Mars_Icegill"), FName("Mars_Worm") })
	{
		auto* Record = Records.FindByPredicate([Species](const FJTSAnalyzedTypeRecord& R)
			{ return R.ItemId == EJTSItemId::MoonAntCorpse && R.SpecimenId == Species; });
		if (!Record)
		{
			Record = &Records.AddDefaulted_GetRef();
			Record->ItemId = EJTSItemId::MoonAntCorpse;
			Record->SpecimenId = Species;
		}
		if (!Record->Sources.Contains(TEXT("Mars"))) { Record->Sources.Add(TEXT("Mars")); Changed = true; }
	}
	if (Changed) Persist();
	return true;
}

void UJTSDiscoveryComponent::Persist()
{
	GetOwner()->ForceNetUpdate();
	if(auto* GI=GetWorld()->GetGameInstance()) if(auto* E=GI->GetSubsystem<UJTSExpeditionSubsystem>())
	{ E->GetMutableSnapshot().AnalyzedTypes=Records; E->RequestSave(); }
}
void UJTSDiscoveryComponent::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps); DOREPLIFETIME(UJTSDiscoveryComponent,Catalog); DOREPLIFETIME(UJTSDiscoveryComponent,Records);
}
