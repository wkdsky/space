#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"
#include "Sound/SoundClass.h"
#include "Sound/SoundMix.h"
#include "space/Player/JTSPlayerState.h"
void UJTSLocalProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
 Super::Initialize(Collection);
 Profile=Cast<UJTSLocalProfileSave>(UGameplayStatics::LoadGameFromSlot(TEXT("JTSLocalProfile"),0));
 if (!Profile) Profile=NewObject<UJTSLocalProfileSave>(this);
 if (!Profile->Appearance.IsValid()) Profile->Appearance=FJTSAvatarAppearance();
 FString Name;
 if (!Profile->DisplayName.IsEmpty() && !AJTSPlayerState::NormalizeDisplayName(Profile->DisplayName,Name)) Profile->DisplayName.Reset();
 else Profile->DisplayName=Name;
 Profile->UIScale=FMath::Clamp(Profile->UIScale,.8f,1.25f);
}
bool UJTSLocalProfileSubsystem::Save()
{
 return Profile && UGameplayStatics::SaveGameToSlot(Profile,TEXT("JTSLocalProfile"),0);
}

void UJTSLocalProfileSubsystem::ApplyAudio(UWorld* World)
{
    if(!Profile || !World || World->GetNetMode()==NM_DedicatedServer) return;
    if(AudioWorld.Get()!=World || !AudioMix)
    {
        AudioMix=NewObject<USoundMix>(this);
        AudioMix->Duration=-1;
        AudioWorld=World;
        UGameplayStatics::PushSoundMixModifier(World,AudioMix);
    }
    auto Apply=[&](TSoftObjectPtr<USoundClass>& Group,float Gain)
    {
        if(auto* SoundClass=Group.LoadSynchronous())
            UGameplayStatics::SetSoundMixClassOverride(World,AudioMix,SoundClass,Gain,1.f,.1f,true);
    };
    Apply(MasterClass,Profile->MasterVolume);
    Apply(EffectsClass,Profile->EffectsVolume);
    Apply(MusicClass,Profile->MusicVolume);
}
