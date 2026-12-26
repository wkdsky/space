// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"

#include "JTSExperienceRewardComponent.generated.h"

class AController;
class AActor;
class UJTSHealthComponent;

/** Awards an enemy's defeat once on the server. Crew members share XP and allocate their own ranks. */
UCLASS(ClassGroup = (Progression), meta = (BlueprintSpawnableComponent))
class SPACE_API UJTSExperienceRewardComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UJTSExperienceRewardComponent();

	static class AJTSPlayerState* ResolvePlayer(AController* Controller, AActor* Causer);
	int32 GetReward() const;

	/** Leave at zero to use combat health or the default boss value. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Experience", meta = (ClampMin = "0"))
	int32 ExperienceReward = 0;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Experience")
	bool bBossReward = false;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	UFUNCTION()
	void HandleOwnerDeath(AController* InstigatorController, AActor* DamageCauser);

	TWeakObjectPtr<UJTSHealthComponent> BoundHealthComponent;
	bool bRewardGranted = false;
};
