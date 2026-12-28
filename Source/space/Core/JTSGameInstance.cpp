// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/Core/JTSGameInstance.h"

#include "space/Systems/JTSOnlineSessionSubsystem.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "space/Core/JTSMapPaths.h"
#include "Materials/MaterialInterface.h"
#include "GameFramework/GameUserSettings.h"

void UJTSGameInstance::PrewarmCrew()
{
	if (IsDedicatedServerInstance()) return;
	TArray<FSoftObjectPath> Paths;
	for (const auto& Material : LobbyPreload) Paths.AddUnique(Material.ToSoftObjectPath());
	for (const auto& Material : {AvatarRim, PreviewVisor, LobbyVisor, VisorInk})
		if (!Material.IsNull()) Paths.AddUnique(Material.ToSoftObjectPath());
	if (Paths.IsEmpty()) return;

	// Keep the handle across travel GC. Request the suit and pad mips without a render flush.
	CrewLoad = UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths, [Paths]()
	{
		int32 Loaded = 0;
		for (const auto& Path : Paths)
			if (auto* Material = Cast<UMaterialInterface>(Path.ResolveObject()))
			{
				Material->SetForceMipLevelsToBeResident(false, false, 12.f);
				++Loaded;
			}
		UE_LOG(LogTemp, Display, TEXT("Crew prewarm: %d/%d materials, requested texture residency"), Loaded, Paths.Num());
	});
}

void UJTSGameInstance::LoadComplete(const float LoadTime, const FString& MapName)
{
	Super::LoadComplete(LoadTime, MapName);
	MenuTravelAssets.Reset();
	if (UWorld::RemovePIEPrefix(MapName) != JTSMapPaths::FrontEnd) CrewLoad.Reset();
}

void UJTSGameInstance::HoldMenuBackdrop()
{
	UWorld* World = GetWorld();
	if (!World || World->GetNetMode() == NM_DedicatedServer) return;
	for (const auto& Material : LobbyPreload)
		if (auto* Loaded = Material.Get()) Loaded->SetForceMipLevelsToBeResident(false, false, 6.f);
	for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
	{
		const auto* Mesh = It->GetStaticMeshComponent();
		if (!Mesh) continue;
		if (UStaticMesh* Asset = Mesh->GetStaticMesh(); Asset && Asset->IsAsset()) MenuTravelAssets.Add(Asset);
		for (int32 Slot = 0; Slot < Mesh->GetNumMaterials(); ++Slot)
		{
			UMaterialInterface* Material = Mesh->GetMaterial(Slot);
			if (Material && Material->IsAsset()) MenuTravelAssets.Add(Material);
		}
	}
}

void UJTSGameInstance::Init()
{
	Super::Init();
	SelectedAvatarColor = EJTSAvatarColor::Blue;

	// Load and apply saved video settings on startup
	if (UGameUserSettings* Settings = UGameUserSettings::GetGameUserSettings())
	{
		Settings->LoadSettings(false);
		Settings->ApplySettings(false);
	}
}

void UJTSGameInstance::Shutdown()
{
	// UGameEngine calls this after EndPlay but before it removes local players and deinitializes
	// GameInstanceSubsystems. Stop session callbacks here so none can start travel in that window.
	if (UJTSOnlineSessionSubsystem* const Online = GetSubsystem<UJTSOnlineSessionSubsystem>())
	{
		Online->BeginShutdown();
	}

	Super::Shutdown();
}

EJTSAvatarColor UJTSGameInstance::GetSelectedAvatarColor() const { return SelectedAvatarColor; }
void UJTSGameInstance::SetSelectedAvatarColor(EJTSAvatarColor NewAvatarColor) { SelectedAvatarColor = NewAvatarColor; }

FLinearColor UJTSGameInstance::GetSelectedAvatarLinearColor() const
{
	switch (SelectedAvatarColor)
	{
	case EJTSAvatarColor::Orange: return FLinearColor(1.0f, 0.34f, 0.06f, 1.0f);
	case EJTSAvatarColor::Green: return FLinearColor(0.18f, 0.85f, 0.28f, 1.0f);
	case EJTSAvatarColor::Purple: return FLinearColor(0.58f, 0.25f, 0.90f, 1.0f);
	case EJTSAvatarColor::Blue:
	default: return FLinearColor(0.10f, 0.45f, 1.0f, 1.0f);
	}
}
