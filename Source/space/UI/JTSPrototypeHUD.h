// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/HUD.h"

#include "JTSPrototypeHUD.generated.h"

class UJTSPrototypeHUDWidget;
class UTexture2D;
class AJTSCharacter;

/** HUD host that installs the native C++ UMG presentation for the prototype. */
UCLASS()
class SPACE_API AJTSPrototypeHUD : public AHUD
{
	GENERATED_BODY()

public:
	AJTSPrototypeHUD();

	UJTSPrototypeHUDWidget* GetPrototypeWidget() const;

protected:
	virtual void BeginPlay() override;

public:
	virtual void DrawHUD() override;

private:
	UPROPERTY(Transient)
	TObjectPtr<UTexture2D> DamageEdgeMask;
	TWeakObjectPtr<AJTSCharacter> FeedbackCharacter;
	float InjuryPressure = 0.f;

	UPROPERTY(Transient)
	TObjectPtr<UJTSPrototypeHUDWidget> PrototypeWidget;
};
