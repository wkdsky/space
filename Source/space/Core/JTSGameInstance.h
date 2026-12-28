// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Engine/GameInstance.h"
#include "space/Core/JTSExpeditionTypes.h"

#include "JTSGameInstance.generated.h"

/** Local-only preferences. Shared expedition state lives in UJTSExpeditionSubsystem instead. */
UCLASS()
class SPACE_API UJTSGameInstance : public UGameInstance
{
	GENERATED_BODY()

public:
	virtual void Init() override;
	virtual void Shutdown() override;

	UFUNCTION(BlueprintPure, Category = "Settings")
	EJTSAvatarColor GetSelectedAvatarColor() const;

	UFUNCTION(BlueprintCallable, Category = "Settings")
	void SetSelectedAvatarColor(EJTSAvatarColor NewAvatarColor);

	UFUNCTION(BlueprintPure, Category = "Settings")
	FLinearColor GetSelectedAvatarLinearColor() const;

	// The two front-end worlds share their backdrop. Retain content assets
	// through travel GC, never actors, material instances owned by a world or UI.
	void HoldMenuBackdrop();

	virtual void LoadComplete(const float LoadTime, const FString& MapName) override
	{
		Super::LoadComplete(LoadTime, MapName);
		MenuTravelAssets.Reset();
	}

private:
	UPROPERTY(Transient)
	TSet<TObjectPtr<UObject>> MenuTravelAssets;

	UPROPERTY(VisibleInstanceOnly, BlueprintReadOnly, Category = "Settings", meta = (AllowPrivateAccess = "true"))
	EJTSAvatarColor SelectedAvatarColor = EJTSAvatarColor::Blue;
};
