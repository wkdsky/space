#include "space/Components/JTSBossStasisPresentationComponent.h"
#include "space/Characters/JTSPlanetBoss.h"
#include "Components/AudioComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundConcurrency.h"

void UJTSBossStasisPresentationComponent::PlayCue(USoundBase* Cue, const FVector& Point, float Volume, float Age)
{
	// Preserve the attack of a recent contact. Never seek into an old impulse on replication.
	if (!Cue || Age > .15f || GetNetMode() == NM_DedicatedServer) return;
	const auto* PC = GetWorld()->GetFirstPlayerController();
	const auto* Listener = PC ? PC->GetPawn().Get() : nullptr;
	const auto* Combat = CastChecked<AJTSPlanetBoss>(GetOwner())->Combat.Get();
	if (!Listener || !Combat->IsInEncounterArea(Listener->GetActorLocation(), 0)) return;
	if (!FoleyAttenuation)
	{
		FoleyAttenuation = NewObject<USoundAttenuation>(this);
		auto& Spatial = FoleyAttenuation->Attenuation;
		Spatial.bSpatialize = true;
		Spatial.bAttenuate = true;
		Spatial.AttenuationShapeExtents = FVector(500, 0, 0);
		Spatial.FalloffDistance = 3300;
		Spatial.bEnableReverbSend = false;
		FoleyConcurrency = NewObject<USoundConcurrency>(this);
		auto& Limit = FoleyConcurrency->Concurrency;
		Limit.MaxCount = 2;
		Limit.ResolutionRule = EMaxConcurrentResolutionRule::StopOldest;
		Limit.VoiceStealReleaseTime = .012f;
	}
	const float Pitch = FMath::FRandRange(.95f, 1.05f);
	auto* Sound = UGameplayStatics::SpawnSoundAtLocation(this, Cue, Point, FRotator::ZeroRotator,
		Volume, Pitch, 0.f, FoleyAttenuation, FoleyConcurrency);
	if (Sound) ActionSounds.Add(Sound);
#if !UE_BUILD_SHIPPING
	if (FParse::Param(FCommandLine::Get(), TEXT("BRAudioAudit")))
		UE_LOG(LogTemp, Display, TEXT("BRFoley %s %s t=%.3f gain=%.2f pitch=%.4f voice=%d"),
			GetOwner()->HasAuthority() ? TEXT("host") : TEXT("client"), *Cue->GetName(),
			Combat->GetActionElapsed(), Volume, Pitch, Sound != nullptr);
#endif
}

void UJTSBossStasisPresentationComponent::CueAt(float Remaining, USoundBase* Cue, FVector Point, float Volume)
{
	if (!Cue) return;
	Schedule(Remaining, [this, Cue, Point, Volume, Remaining] { PlayCue(Cue, Point, Volume, -Remaining); });
}

void UJTSBossStasisPresentationComponent::ScheduleFootfalls(const FJTSBossAttack& Attack)
{
	const auto* Boss = CastChecked<AJTSPlanetBoss>(GetOwner());
	const float Elapsed = Boss->Combat->GetActionElapsed();
	LastFootfall = Boss->GetActorLocation();
	// One accented contact per 3.78 Hz gait cycle. Suppress planted feet after a blocked run.
	constexpr float Stride = 1.f / 3.78f;
	for (int32 I = 0; (I + .5f) * Stride < Attack.Active; ++I)
	{
		const float Delay = Attack.Windup + (I + .5f) * Stride - Elapsed;
		if (Delay <= 0) continue;
		Schedule(Delay, [this, Boss, I]
		{
			const FVector Foot = Boss->GetActorLocation();
			if (FVector::DistSquared(LastFootfall, Foot) < FMath::Square(36.)) return;
			LastFootfall = Foot;
			PlayCue(I % 2 ? AlternateStepCue.Get() : Cues.FindRef(EJTSBossAction::Charge).Get(),
				Foot + Boss->GetActorRightVector() * (I % 2 ? 110 : -110), .49f);
		});
	}
}
