// Copyright Epic Games, Inc. All Rights Reserved.

#include "space/UI/JTSPrototypeHUD.h"

#include "Blueprint/UserWidget.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "GameFramework/PlayerController.h"
#include "space/Components/JTSCharacterVitalsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Player/JTSCharacter.h"
#include "space/Player/JTSPlayerController.h"
#include "space/UI/JTSPrototypeHUDWidget.h"

namespace
{
	UTexture2D* CreateDamageEdgeMask()
	{
		constexpr int32 Side = 192;
		TArray<FColor> Pixels;
		Pixels.SetNumUninitialized(Side * Side);
		for (int32 Y = 0; Y < Side; ++Y)
		{
			const float V = (Y + .5f) * (2.f / Side) - 1.f;
			for (int32 X = 0; X < Side; ++X)
			{
				const float U = (X + .5f) * (2.f / Side) - 1.f;
				// A rounded rectangle follows the four screen edges while leaving the reticle clear.
				const float Radius = FMath::Sqrt(FMath::Sqrt(FMath::Square(U * U) + FMath::Square(V * V)));
				const uint8 Alpha = FMath::RoundToInt(255.f * FMath::SmoothStep(.55f, 1.06f, Radius));
				Pixels[Y * Side + X] = FColor(255, 255, 255, Alpha);
			}
		}
		return UTexture2D::CreateTransient(Side, Side, PF_B8G8R8A8, NAME_None,
			MakeArrayView(reinterpret_cast<const uint8*>(Pixels.GetData()), Pixels.Num() * sizeof(FColor)));
	}
}

AJTSPrototypeHUD::AJTSPrototypeHUD()
{
	PrimaryActorTick.bCanEverTick = false;
}

UJTSPrototypeHUDWidget* AJTSPrototypeHUD::GetPrototypeWidget() const
{
	return PrototypeWidget.Get();
}

void AJTSPrototypeHUD::BeginPlay()
{
	Super::BeginPlay();

	APlayerController* PlayerController = GetOwningPlayerController();
	if (PlayerController == nullptr)
	{
		UE_LOG(LogTemp, Warning, TEXT("Jump to Space HUD could not create its native widget because the owning PlayerController is unavailable."));
		return;
	}

	PrototypeWidget = CreateWidget<UJTSPrototypeHUDWidget>(PlayerController, UJTSPrototypeHUDWidget::StaticClass());
	if (PrototypeWidget != nullptr)
	{
		PrototypeWidget->AddToPlayerScreen(100);
	}
}

void AJTSPrototypeHUD::DrawHUD()
{
	Super::DrawHUD();
	const auto* Controller = Cast<AJTSPlayerController>(GetOwningPlayerController());
	AJTSCharacter* Character = Controller ? Controller->ResolveExpeditionCharacter() : nullptr;
	if (!IsValid(Character) || !Canvas || Character->GetHealthComponent()->IsDead())
	{
		FeedbackCharacter.Reset();
		InjuryPressure = 0.f;
		return;
	}

	const float Health = Character->GetHealthComponent()->GetHealthNormalized();
	const float TargetPressure = FMath::Square(1.f - Health);
	if (FeedbackCharacter.Get() != Character)
	{
		FeedbackCharacter = Character;
		InjuryPressure = TargetPressure;
	}
	else
	{
		const float Response = TargetPressure > InjuryPressure ? 9.f : 4.f;
		InjuryPressure = FMath::Lerp(TargetPressure, InjuryPressure, FMath::Exp(-Response * RenderDelta));
	}
	const float Impact = Character->GetVitalsComponent()->GetLocalDamagePulse();
	if (InjuryPressure + Impact < .003f) return;
	if (!DamageEdgeMask) DamageEdgeMask = CreateDamageEdgeMask();
	if (!DamageEdgeMask || !DamageEdgeMask->GetResource()) return;

	const float Critical = FMath::SmoothStep(.49f, .81f, InjuryPressure);
	const float Beat = FMath::Square(.5f + .5f * FMath::Cos(GetWorld()->GetTimeSeconds() * 6.f));
	const float Pressure = InjuryPressure * (.60f + .08f * Critical * Beat);
	const float Opacity = Pressure + (1.f - Pressure) * .55f * Impact;
	const float Span = FMath::Lerp(.79f, 1.f, FMath::Clamp(InjuryPressure + Impact * .75f, 0.f, 1.f));
	const float Inset = .5f * (1.f - Span);
	const FLinearColor Tint(FMath::Lerp(.10f, .36f, Impact), .012f, .021f, Opacity);
	DrawTexture(DamageEdgeMask, 0.f, 0.f, Canvas->ClipX, Canvas->ClipY, Inset, Inset, Span, Span, Tint);
}
