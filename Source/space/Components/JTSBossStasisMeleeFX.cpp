#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "Camera/CameraModifier_CameraShake.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/SkeletalMeshComponent.h"
#include "GameFramework/PlayerController.h"
#include "Sound/SoundBase.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "space/Components/JTSBossEmergenceFeedbackComponent.h"
#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Player/JTSCharacter.h"

void UJTSBossStasisCombatComponent::MulticastBiteImpact_Implementation(AJTSCharacter* Victim)
{
	if (!IsValid(Victim) || !Victim->IsLocallyControlled()) return;
	const auto* PC = Cast<APlayerController>(Victim->GetController());
	if (!PC || !PC->PlayerCameraManager) return;
	FAddCameraShakeParams Params(.72f);
	Params.DurationOverride = .34f;
	PC->PlayerCameraManager->StartCameraShake(UJTSGroundTremorShake::StaticClass(), Params);
}

void UJTSBossStasisPresentationComponent::PresentMelee(EJTSBossAction Action, const FJTSBossAttack& Attack)
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Combat = Boss->Combat.Get();
	auto* Mesh = Boss->Mesh.Get();
	const bool bBite = Action == EJTSBossAction::Bite;
	const float Rate = Mesh->GetPlayRate();
	const float Elapsed = Combat->GetActionElapsed();
	const float Remaining = Attack.Windup - Elapsed;
	const FVector Origin = Boss->GetActorLocation(), Up = Boss->GetActorUpVector(), Forward = Boss->GetActorForwardVector();
	const FVector Side = Combat->GetSecondAim();
	if (Remaining < -.28f) return;
	const float Light = bBite ? 1.f : -1.f;
	Mesh->SetScalarParameterValueOnMaterials(TEXT("MeleeLight"), Light * .38f);
	Schedule(Remaining - .16f / Rate, [Mesh, Light] { Mesh->SetScalarParameterValueOnMaterials(TEXT("MeleeLight"), Light * 1.6f); });
	Schedule(Remaining + .29f / Rate, [Mesh] { Mesh->SetScalarParameterValueOnMaterials(TEXT("MeleeLight"), 0); });
	const FLinearColor Cyan(.21f, 9.f, 11.f), Purple(7.f, .57f, 13.f);
	if (bBite)
	{
		CueAt(Remaining, Cues.FindRef(Action), Origin + Forward * (Attack.Reach - 12 * BodyScale) + Up * 98 * BodyScale, .58f);
		Schedule(Remaining - .04f / Rate, [this, Forward, Origin, Up, Cyan, Purple, Rate, Reach = Attack.Reach]
		{
			const FVector Jaw = Origin + Forward * (Reach - 12 * BodyScale) + Up * 98 * BodyScale;
			for (int32 I = 0; I < 2; ++I)
			{
				const double Sign = I ? -1. : 1.;
				const auto Mouth = FRotationMatrix::MakeFromXZ(Forward - Up * (.32 * Sign), Up).ToQuat();
				Effect(EEffect::JawArc, Jaw + Up * (Sign * 22 * BodyScale), Mouth, FVector(155, 294, 1) * BodyScale,
					I ? Purple : Cyan, .31f / Rate);
			}
			Effect(EEffect::Embers, Jaw + Forward * 48 * BodyScale, FRotationMatrix::MakeFromXY(Forward, Up).ToQuat(),
				FVector(175, 149, 1) * BodyScale, Cyan, .26f / Rate);
		});
		return;
	}

	const double HalfArc = FMath::DegreesToRadians(Attack.ArcDegrees * .5);
	const FVector Out = Forward * FMath::Cos(HalfArc) + Side * FMath::Sin(HalfArc);
	const FVector Tangent = Side * FMath::Cos(HalfArc) - Forward * FMath::Sin(HalfArc);
	const float Reach = Attack.Reach;
	CueAt(Remaining, Cues.FindRef(Action), Origin + Out * (.64 * Reach) + Up * 18, .55f);
	Schedule(Remaining - .10f / Rate, [this, Origin, Up, Out, Tangent, Cyan, Purple, Rate, Reach]
	{
		const auto R = FRotationMatrix::MakeFromXY(Out, Tangent - Up * .23).ToQuat();
		Effect(EEffect::ClawArc, Origin + Up * 128 * BodyScale, R, FVector(Reach * 1.88, Reach * 1.88, 1), Cyan, .38f / Rate);
		Effect(EEffect::ClawArc, Origin + Up * 111 * BodyScale, R, FVector(Reach * 1.62, Reach * 1.62, 1), Purple, .32f / Rate);
	});
	Schedule(Remaining, [this, Origin, Up, Out, Tangent, Rate, Reach]
	{
		for (int32 I = 0; I < 4; ++I)
		{
			const FVector Radial = (Out + Tangent * (.37 * I - .3)).GetSafeNormal();
			const FVector Ground = Origin + Radial * (Reach * (.60 + .03 * I)) + Up * 18;
			const auto Dust = FRotationMatrix::MakeFromXZ(Tangent, Up).ToQuat();
			Effect(EEffect::Mist, Ground, Dust, FVector(212, 96, 69) * BodyScale, FLinearColor(.93f, .39f, .17f), .47f / Rate);
			const FVector Spray = Tangent + Radial * .55 + Up * (.27 + .14 * I);
			Effect(EEffect::Embers, Ground + Spray * 80, FRotationMatrix::MakeFromXY(Spray, Up).ToQuat(),
				FVector(255, 92, 1) * BodyScale, FLinearColor(16, 4.1f, .35f), .36f / Rate);
		}
	});
}
