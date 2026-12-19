#include "space/Components/JTSBossStasisCombatComponent.h"
#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Components/SkeletalMeshComponent.h"
#include "Sound/SoundBase.h"
#include "TimerManager.h"

float UJTSBossStasisCombatComponent::CollarReleaseTime() const
{
	// Sync markers are authored on the clip. A dedicated server need not evaluate notifies.
	const auto* Clip = CastChecked<AJTSPlanetBoss>(GetOwner())->Animations.FindRef(EJTSBossAction::Death).Get();
	if (Clip && Clip->GetPlayLength() > 0)
		for (const auto& Marker : Clip->AuthoredSyncMarkers)
			if (Marker.MarkerName == TEXT("AN_DetachTrackingCollar"))
				return DeathSeconds * Marker.Time / Clip->GetPlayLength();
	return DeathSeconds * .65f;
}

void UJTSBossStasisCombatComponent::DetachCollar(const FTransform& Landing)
{
	if (!GetOwner()->HasAuthority() || bCollarDetached) return;
	const auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>();
	if (!View) return;
	CollarOrigin = View->GetComponentTransform();
	CollarLanding = Landing;
	bCollarDetached = true;
	OnRep_CollarDetached();
	GetOwner()->ForceNetUpdate();
}

void UJTSBossStasisCombatComponent::OnRep_CollarDetached()
{
	if (auto* View = GetOwner()->FindComponentByClass<UJTSBossStasisPresentationComponent>())
		View->UpdateDeath();
}

void UJTSBossStasisPresentationComponent::StartDeath()
{
	ClearCrystals();
	ShowCracks({});
	for (UStaticMeshComponent* Layer : Mist) Layer->SetVisibility(false);
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const float Age = Boss->Combat->GetActionElapsed();
	if (GetNetMode() != NM_DedicatedServer)
	{
		const FVector Floor = Boss->GetActorLocation() + Boss->GetActorUpVector() * 1.5;
		Effect(EEffect::BodyContact, Floor, Boss->GetActorQuat(), FVector(818, 537, 1) * BodyScale, FLinearColor::Black);
	}
	if (GetNetMode() != NM_DedicatedServer && Age < 3.6f)
	{
		CueAt(1.47f - Age, Cues.FindRef(EJTSBossAction::Death), Boss->GetActorLocation(), .67f);
		for (int32 I = 0; I < 6; ++I)
			Smoke.Add(Effect(EEffect::Mist, Boss->GetActorLocation(), Boss->GetActorQuat(),
				FVector::OneVector, FLinearColor(.68f, .73f, .77f), 3.6f - Age));
	}
	if (Age < UJTSBossStasisCombatComponent::DeathSeconds)
		GetWorld()->GetTimerManager().SetTimer(MotionTimer, this, &ThisClass::UpdateDeath, 1.f / 90.f,
			FTimerManagerTimerParameters{ .bLoop = true, .bMaxOncePerFrame = true });
	UpdateDeath();
}

void UJTSBossStasisPresentationComponent::HandOffCollar()
{
	bHandedOff = true;
	SetVisibility(false);
	if (RimShadow.IsValid()) RimShadow->DestroyComponent();
}

void UJTSBossStasisPresentationComponent::UpdateDeath()
{
	using FRules = UJTSBossStasisCombatComponent;
	if (!HasBegunPlay() || PresentedAction != EJTSBossAction::Death) return;
	auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const auto* Rules = Boss->FindComponentByClass<FRules>();
	const float Age = Boss->Combat->GetActionElapsed();
	auto* Mesh = Boss->Mesh.Get();
	if (GetNetMode() != NM_DedicatedServer)
	{
		Mesh->SetScalarParameterValueOnMaterials(TEXT("DeathFade"), FMath::SmoothStep(.08f, 2.35f, Age));
		const FVector Waist = Mesh->GetSocketLocation(Rules->WaistSocket);
		for (int32 I = 0; I < Smoke.Num(); ++I)
		{
			auto* Wisp = Smoke[I].Get();
			if (!Wisp) continue;
			const float T = FMath::Clamp((Age - .65f - .26f * I) / 1.58f, 0.f, 1.f);
			Wisp->SetVisibility(T > 0 && T < 1);
			const float Side = I % 2 ? 1.f : -1.f;
			const FVector Drift(26 * FMath::Sin(5 * T + I), Side * (88 + 28 * T), 68 + 110 * T);
			Wisp->SetWorldLocation(Waist + Boss->GetActorQuat().RotateVector(Drift * BodyScale));
			Wisp->SetWorldScale3D(FVector(.40, .46, .84) * BodyScale * FMath::Sin(UE_PI * T));
		}
	}

	if (Rules->IsCollarDetached() && !bUnlatched)
	{
		DetachFromComponent(FDetachmentTransformRules::KeepWorldTransform);
		bUnlatched = true;
		PlayCue(UnlatchCue, Rules->GetCollarOrigin().GetLocation(), .53f, FMath::Max(0.f, Age - Rules->CollarReleaseTime()));
	}
	if (bUnlatched && !bHandedOff)
	{
		const FTransform& From = Rules->GetCollarOrigin();
		const FTransform& To = Rules->GetCollarLanding();
		const float Time = FMath::Max(0.f, Age - Rules->CollarReleaseTime());
		if (GetNetMode() != NM_DedicatedServer)
			SetScalarParameterValueOnMaterials(TEXT("Unlatch"), FMath::SmoothStep(0.f, .11f, Time));
		const float Fall = FMath::Min(1.f, Time / FRules::FirstContact);
		const float Roll = FMath::Clamp((Time - FRules::FirstContact) / (FRules::SettleSeconds - FRules::FirstContact), 0.f, 1.f);
		// Slide over the head, tip onto the rim and rebound twice. The last pose is exactly
		// the pickup's mesh pose. Both peers use the same contact plane and server clock.
		const float Travel = .92f * Fall + .08f * Roll * (2 - Roll);
		const float Tilt = FMath::SmoothStep(.28f, .96f, Fall);
		const float Bounce = Roll < .68f ? 12.f * FMath::Sin(UE_PI * Roll / .68f)
			: 2.7f * FMath::Sin(UE_PI * (Roll - .68f) / .32f);
		const FVector Up = Boss->GetActorUpVector();
		const FVector Slide = FVector::VectorPlaneProject(To.GetLocation() - From.GetLocation(), Up);
		const double Height = ((From.GetLocation() - To.GetLocation()) | Up) * (1 - Fall)
			+ BodyScale * (224 * Fall * (1 - Fall) + Bounce);
		const FVector Center = To.GetLocation() - Slide * (1 - Travel) + Up * Height;
		const FQuat Spin(Up, .32f * FMath::Sin(Fall * UE_PI) + .11f * FMath::Sin(Roll * UE_PI));
		SetWorldLocationAndRotation(Center, Spin * FQuat::Slerp(From.GetRotation(), To.GetRotation(), Tilt));
		if (Fall > .65f && GetNetMode() != NM_DedicatedServer)
		{
			const FVector Floor = Center - Up * (((Center - Boss->GetActorLocation()) | Up) - 1.5);
			if (!RimShadow.IsValid())
				RimShadow = Effect(EEffect::RimContact, Floor, Boss->GetActorQuat(), FVector(190, 230, 1) * BodyScale, FLinearColor::Black);
			if (RimShadow.IsValid()) RimShadow->SetWorldLocation(Floor);
		}
		if (Fall >= 1 && !bImpacted)
		{
			bImpacted = true;
			PlayCue(LandingCue, Center, .56f, Time - FRules::FirstContact);
		}
	}
	if (Age >= FRules::DeathSeconds)
	{
		// A peer that became relevant after collection may never receive a pickup actor.
		HandOffCollar();
		if (auto* Anim = Mesh->GetSingleNodeInstance())
		{
			Anim->SetPosition(Anim->GetLength(), false);
			Anim->SetPlaying(false);
		}
		GetWorld()->GetTimerManager().ClearTimer(MotionTimer);
	}
}
