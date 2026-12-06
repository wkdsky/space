#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Components/MaterialBillboardComponent.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "InputKeyEventArgs.h"
#include "Widgets/SViewport.h"
#include "space/Animation/JTSAnimInstance.h"
#include "space/World/Facility/JTSControlTerminal.h"
#include "space/World/Facility/JTSInteriorZone.h"
#include "Components/SpotLightComponent.h"
#include "Components/WidgetComponent.h"
#include "Editor.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "HAL/IConsoleManager.h"
#include "ImageUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "UnrealClient.h"
#include "space/Characters/JTSPlanetSurfaceCreature.h"
#include "space/Components/JTSCreatureTacticsComponent.h"
#include "space/Components/JTSHealthComponent.h"
#include "space/Components/JTSInventoryComponent.h"
#include "space/Core/JTSGameState.h"
#include "space/World/Facility/JTSFacilityLightingGroup.h"
#include "space/Interaction/InteractionComponent.h"
#include "space/Items/JTSWorldPickupActor.h"
#include "space/Modes/JTSGameplayGameModeBase.h"
#include "space/Player/JTSCharacter.h"
#include "space/Ships/JTSSpacecraftActor.h"
#include "space/Systems/JTSExpeditionSubsystem.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSFloatingDamageActor.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "space/Planets/Mars/JTSBMIntakeHopper.h"
#include "space/Planets/Mars/JTSBMRecycler.h"
#include "space/Planets/Mars/JTSMarsB4Devices.h"
#include "space/World/JTSPlanetAnchor.h"
#include "space/World/JTSSpaceWorldManager.h"

namespace
{
void SetStacks(FJTSBMBatteryState& Battery, EJTSBMUpgrade Upgrade, int32 Count)
{
    Battery.UpgradeStacks.SetNum(int32(EJTSBMUpgrade::Count));
    Battery.UpgradeStacks[int32(Upgrade)] = Count;
}

int32 SeedForRoll(bool bCrit)
{
    for (int32 Seed = 0; Seed < 1000; ++Seed)
    {
        FRandomStream Random(Seed);
        if ((Random.FRand() < .12f) == bCrit) return Seed;
    }
    return -1;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3BMBatteryRules, "JTS.Mars.V3BM.BatteryRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3BMBatteryRules::RunTest(const FString&)
{
    FRandomStream Normal(SeedForRoll(false));
    FRandomStream Critical(SeedForRoll(true));
    FJTSBMBatteryState Battery;
    TestFalse(TEXT("Empty reserve cannot ignite"), Battery.CanIgnite());
    TestEqual(TEXT("Opening offer requires three kilograms"), Battery.WeightToNextUpgrade(), 3000);
    const auto One = Battery.Deposit(1, Normal);
    TestTrue(TEXT("Single block gets a random weight and grants 15 power units per kilogram"),
        One.WeightGrams >= 750 && One.WeightGrams <= 1250 && !One.bSurge
        && FMath::IsNearlyEqual(One.GrantedSeconds, One.WeightGrams * .015f, .001f));
    TestEqual(TEXT("Progress reflects the exact weight from the popup"), Battery.WeightToNextUpgrade(), 3000 - One.WeightGrams);
    TestTrue(TEXT("Popup reports kilograms"), FJTSBMBatteryState::FormatIntake(One).ToString().EndsWith(TEXT("千克")));
    Battery.ReserveSeconds = 0.f;
    const auto Two = Battery.Deposit(1, Critical);
    TestTrue(TEXT("Natural surge adds 15 power units per kilogram"), Two.bSurge
        && FMath::IsNearlyEqual(Two.GrantedSeconds, Two.WeightGrams * .030f, .001f));

    SetStacks(Battery, EJTSBMUpgrade::CritChance, 1);
    SetStacks(Battery, EJTSBMUpgrade::AverageBlockWeight, 1);
    Battery.ReserveSeconds = 0.f;
    Normal.Reset();
    const auto Heavy = Battery.Deposit(1, Normal);
    TestEqual(TEXT("Each weight stack adds a quarter kilogram to the same roll"), Heavy.WeightGrams, One.WeightGrams + 250);
    TestTrue(TEXT("Generation efficiency raises the base rate by a fixed 3.75 per kilogram"),
        FMath::IsNearlyEqual(Heavy.GrantedSeconds, Heavy.WeightGrams * .01875f, .001f));
    SetStacks(Battery, EJTSBMUpgrade::AverageBlockWeight, 0);
    SetStacks(Battery, EJTSBMUpgrade::CritChance, 0);
    SetStacks(Battery, EJTSBMUpgrade::BatchDepositBonus, 2);
    SetStacks(Battery, EJTSBMUpgrade::Capacity, 2);
    SetStacks(Battery, EJTSBMUpgrade::DrainRate, 2);
    Battery.ReserveSeconds = 0.f;
    Normal.Reset();
    const auto Pair = Battery.Deposit(2, Normal);
    TestTrue(TEXT("Two items use the standard rate"), FMath::IsNearlyEqual(Pair.GrantedSeconds * Battery.DrainPerSecond(), Pair.WeightGrams * .0225f, .001f));
    Normal.Reset();
    auto BatchBattery = Battery;
    BatchBattery.CapacityStage = EJTSBMCapacityStage::Full;
    BatchBattery.ReserveSeconds = 0.f;
    const auto Batch = BatchBattery.Deposit(3, Normal);
    TestTrue(TEXT("Three items use the additive batch rate"), FMath::IsNearlyEqual(Batch.GrantedSeconds * BatchBattery.DrainPerSecond(), Batch.WeightGrams * .030f, .001f));
    TestEqual(TEXT("Capacity scales by stack"), Battery.CapacitySeconds(), 270.f);
    TestTrue(TEXT("Each drain stack saves .2 per second"), FMath::IsNearlyEqual(Battery.DrainPerSecond(), .6f));
    Battery.ReserveSeconds = Battery.CapacitySeconds() * Battery.IgnitionRatio - .01f;
    TestFalse(TEXT("Reserve below 10% blocks ignition"), Battery.CanIgnite());
    Battery.ReserveSeconds = Battery.CapacitySeconds() * Battery.IgnitionRatio;
    TestTrue(TEXT("Exactly 10% allows ignition"), Battery.CanIgnite());
    Battery.Deposit(41, Normal);
    TestTrue(TEXT("Total fuel exceeds the unlocked output ceiling"), Battery.ReserveSeconds > Battery.UnlockedCapacitySeconds());
    TestTrue(TEXT("Overflow queues multiple picks while retaining XP"), Battery.PendingOffers.Num() >= 4 && Battery.XP > 0);
    for (const auto& Offer : Battery.PendingOffers)
    {
        TSet<EJTSBMUpgrade> Distinct(Offer.Choices);
        TestEqual(TEXT("Every queued level has three distinct cards"), Distinct.Num(), 3);
    }
    const int32 OfferLevel = Battery.GetOfferLevel();
    const auto Choice = Battery.PendingOffers[0].Choices[1];
    const int32 OldStacks = Battery.GetStacks(Choice);
    TestTrue(TEXT("The middle card is selectable"), Battery.SelectUpgrade(OfferLevel, 1));
    TestEqual(TEXT("Selected card stacks"), Battery.GetStacks(Choice), OldStacks + 1);
    TestFalse(TEXT("Stale concurrent press cannot consume the next offer"), Battery.SelectUpgrade(OfferLevel, 2));
    TestEqual(TEXT("Next queued offer is shown"), Battery.GetOfferLevel(), OfferLevel + 1);
    SetStacks(Battery, EJTSBMUpgrade::DrainRate, 30);
    TestEqual(TEXT("Drain has a sensible floor"), Battery.DrainPerSecond(), .2f);
    FJTSBMBatteryState Tiered;
    TestEqual(TEXT("New batteries can only output 30 percent"), Tiered.UnlockedCapacityRatio(), .30f);
    Tiered.Deposit(6, Normal);
    TestEqual(TEXT("Early intake fills only the first segment"), Tiered.ReserveRatio(), .30f);
    const float PreviousRuntime = Tiered.RemainingRuntime();
    const auto FullIntake = Tiered.Deposit(1, Normal);
    const float ExtendedRuntime = Tiered.RemainingRuntime();
    TestTrue(TEXT("Intake at full output extends remaining runtime"),
        FullIntake.GrantedSeconds > 0.f && FMath::IsNearlyEqual(ExtendedRuntime - PreviousRuntime, FullIntake.GrantedSeconds, .001f));
    Tiered.bPowered = true;
    Tiered.ConsumeFuel(1.f);
    TestEqual(TEXT("Output stays full while burning the excess fuel"), Tiered.ReserveRatio(), .30f);
    const float BeforeExpansion = Tiered.RemainingRuntime();
    Tiered.CapacityStage = EJTSBMCapacityStage::Medium;
    TestTrue(TEXT("Capacity expansion uses the already loaded fuel"), Tiered.ReserveRatio() > .35f);
    TestEqual(TEXT("Capacity expansion preserves runtime"), Tiered.RemainingRuntime(), BeforeExpansion);
    Tiered.ConsumeFuel(BeforeExpansion + 1.f);
    TestFalse(TEXT("All loaded fuel can be burned"), Tiered.HasFuel());
    for (int32 Players = 1; Players <= 4; ++Players)
    {
        FJTSBMBatteryState Progress;
        Progress.UpdateCrewSize(Players);
        TestEqual(TEXT("Medium level scales with crew size"), Progress.MediumCapacityLevel(), 4 + Players);
        TestEqual(TEXT("Full level scales with crew size"), Progress.FullCapacityLevel(), 8 + 2 * Players);
        for (const int32 LevelRequired : {Progress.MediumCapacityLevel(), Progress.FullCapacityLevel()})
        {
            const float Before = Progress.UnlockedCapacityRatio();
            while (Progress.Level < LevelRequired) Progress.GrantUpgradePoint(Normal);
            TestEqual(TEXT("Queued choices alone do not expand the bank"), Progress.UnlockedCapacityRatio(), Before);
            const int32 Picks = LevelRequired == Progress.MediumCapacityLevel() ? Progress.MediumCapacityPicks() : Progress.FullCapacityPicks();
            while (Progress.AppliedUpgradeCount() < Picks && Progress.SelectUpgrade(Progress.GetOfferLevel(), 0)) {}
            TestEqual(TEXT("Required applied upgrades expand the bank at the team's level"), Progress.UnlockedCapacityRatio(),
                LevelRequired == Progress.MediumCapacityLevel() ? .70f : 1.f);
        }
        Progress.UpdateCrewSize(4);
        TestEqual(TEXT("Increasing crew size never revokes an earned capacity segment"), Progress.UnlockedCapacityRatio(), 1.f);
    }
    FJTSBMBatteryState ReducedCrew;
    ReducedCrew.UpdateCrewSize(4);
    ReducedCrew.Level = 5;
    ReducedCrew.RefreshCapacityUnlocks();
    TestEqual(TEXT("A four-player crew cannot unlock the solo milestone"), ReducedCrew.UnlockedCapacityRatio(), .30f);
    ReducedCrew.UpdateCrewSize(1);
    TestEqual(TEXT("A smaller crew can unlock from existing progress"), ReducedCrew.UnlockedCapacityRatio(), .70f);
    ReducedCrew.UpdateCrewSize(4);
    TestEqual(TEXT("A returning crew keeps the earned middle segment"), ReducedCrew.UnlockedCapacityRatio(), .70f);
    TestEqual(TEXT("The next milestone still reflects the returning crew"), ReducedCrew.FullCapacityLevel(), 16);
    Tiered.bPowered = true;
    const auto At = [this, &Tiered](EJTSBMCapacityStage Stage, float Ratio, EJTSBMLightingTier Expected)
    {
        Tiered.CapacityStage = Stage;
        Tiered.ReserveSeconds = Tiered.CapacitySeconds() * Ratio;
        TestTrue(FString::Printf(TEXT("Bank stage %d at %.1f%% gives lighting tier %d"), int32(Stage), Ratio * 100.f, int32(Expected)), Tiered.LightingTier() == Expected);
    };
    At(EJTSBMCapacityStage::Starting, 0.f, EJTSBMLightingTier::Off);
    At(EJTSBMCapacityStage::Starting, .099f, EJTSBMLightingTier::Low);
    At(EJTSBMCapacityStage::Starting, .10f, EJTSBMLightingTier::Low);
    At(EJTSBMCapacityStage::Starting, .50f, EJTSBMLightingTier::Low);
    At(EJTSBMCapacityStage::Medium, .349f, EJTSBMLightingTier::Low);
    At(EJTSBMCapacityStage::Medium, .35f, EJTSBMLightingTier::Medium);
    At(EJTSBMCapacityStage::Medium, .90f, EJTSBMLightingTier::Medium);
    At(EJTSBMCapacityStage::Full, .799f, EJTSBMLightingTier::Medium);
    At(EJTSBMCapacityStage::Full, .80f, EJTSBMLightingTier::Full);
    Tiered.CapacityStage = EJTSBMCapacityStage::Medium;
    TestEqual(TEXT("Power readout respects its unlocked ceiling"), Tiered.ReserveRatio(), .70f);
    TSet<EJTSBMUpgrade> Rolled;
    for (int32 Seed = 0; Seed < 32; ++Seed)
    {
        FJTSBMBatteryState OfferBattery;
        FRandomStream Roll(Seed);
        OfferBattery.Deposit(6, Roll);
        const auto& Offer = OfferBattery.PendingOffers[0];
        for (const auto Card : Offer.Choices) Rolled.Add(Card);
        const int32 SpeedCard = Offer.Choices.IndexOfByKey(EJTSBMUpgrade::TurnerSpeed);
        if (SpeedCard == INDEX_NONE) continue;
        TestTrue(TEXT("Rolled speed card has plain localized name and a value"),
            FJTSBMBatteryState::UpgradeName(EJTSBMUpgrade::TurnerSpeed).ToString() == TEXT("推车提速")
            && !OfferBattery.UpgradeDescription(EJTSBMUpgrade::TurnerSpeed).IsEmpty());
        OfferBattery.SelectUpgrade(Offer.Level, SpeedCard);
        TestTrue(TEXT("Selecting a naturally rolled speed card increases travel speed"),
            FMath::IsNearlyEqual(OfferBattery.TurnerSpeedBonus(), 31.5f));
    }
    TestEqual(TEXT("All seven opening upgrades appear across the level-one offers"), Rolled.Num(), 7);
    TestFalse(TEXT("The removed anti-jam card cannot roll"), Rolled.Contains(EJTSBMUpgrade::TurnerShockStun));
    FJTSBMBatteryState Legacy;
    Legacy.Level = 1;
    auto& LegacyOffer = Legacy.PendingOffers.AddDefaulted_GetRef();
    LegacyOffer.Level = 1;
    LegacyOffer.Choices = {EJTSBMUpgrade::TurnerSpeed, EJTSBMUpgrade::TurnerShockStun, EJTSBMUpgrade::Capacity};
    const auto Replacement = Legacy.GetOfferedUpgrade(1);
    TestTrue(TEXT("Old queued anti-jam cards resolve to a real distinct card"),
        Replacement != EJTSBMUpgrade::Count && !LegacyOffer.Choices.Contains(Replacement) && Legacy.SelectUpgrade(1, 1));
    Legacy.XP = 10;
    Legacy.GrantUpgradePoint(Normal);
    TestTrue(TEXT("Debug learns one new offer while retaining XP"), Legacy.GetOfferLevel() == 2 && Legacy.XP == 10);

    FJTSBMBatteryState Excavation;
    const auto CheckOdds = [this, &Excavation](TStaticArray<int32, 4> Expected)
    {
        const auto Actual = Excavation.ExcavationChances();
        TStaticArray<int32, 4> Tallies = {0, 0, 0, 0};
        for (int32 Percentile = 0; Percentile < 100; ++Percentile)
        {
            const int32 Quantity = Excavation.RollExcavationYield(Percentile);
            ++Tallies[Quantity == 5 ? 3 : Quantity - 1];
        }
        TestTrue(TEXT("All 100 roll values match the shown excavation distribution"), Actual == Expected && Tallies == Expected);
    };
    CheckOdds({100, 0, 0, 0});
    SetStacks(Excavation, EJTSBMUpgrade::ExtraDropChance, 1);
    CheckOdds({65, 35, 0, 0});
    SetStacks(Excavation, EJTSBMUpgrade::ExtraDropChance, 2);
    CheckOdds({40, 60, 0, 0});
    SetStacks(Excavation, EJTSBMUpgrade::ExtraDropChance, 4);
    CheckOdds({15, 85, 0, 0}); // Uncapped stacks on an older save still unlock the next tier.
    SetStacks(Excavation, EJTSBMUpgrade::TripleDropChance, 1);
    CheckOdds({13, 72, 15, 0});
    SetStacks(Excavation, EJTSBMUpgrade::TripleDropChance, 2);
    CheckOdds({9, 51, 40, 0});
    SetStacks(Excavation, EJTSBMUpgrade::TripleDropChance, 3);
    CheckOdds({5, 25, 70, 0});
    SetStacks(Excavation, EJTSBMUpgrade::QuintupleDropChance, 1);
    CheckOdds({5, 22, 63, 10});
    SetStacks(Excavation, EJTSBMUpgrade::QuintupleDropChance, 2);
    CheckOdds({4, 19, 52, 25});
    SetStacks(Excavation, EJTSBMUpgrade::QuintupleDropChance, 3);
    CheckOdds({3, 14, 38, 45});

    FJTSBMBatteryState Queue;
    for (int32 Seed = 0; Seed < 64; ++Seed)
    {
        FRandomStream Roll(Seed);
        Queue = {};
        Queue.GrantUpgradePoint(Roll);
        TestTrue(TEXT("Every opening offer contains double yield"), Queue.PendingOffers[0].Choices.Contains(EJTSBMUpgrade::ExtraDropChance));
        TestFalse(TEXT("Opening offers exclude advanced yield and frequency cards"),
            Queue.PendingOffers[0].Choices.Contains(EJTSBMUpgrade::TripleDropChance)
            || Queue.PendingOffers[0].Choices.Contains(EJTSBMUpgrade::QuintupleDropChance)
            || Queue.PendingOffers[0].Choices.Contains(EJTSBMUpgrade::ExcavationFrequency));
    }
    const int32 YieldCard = Queue.PendingOffers[0].Choices.IndexOfByKey(EJTSBMUpgrade::ExtraDropChance);
    SetStacks(Queue, EJTSBMUpgrade::ExtraDropChance, 2);
    TestEqual(TEXT("Queued yield stays double until it is maxed"), Queue.GetOfferedUpgrade(YieldCard), EJTSBMUpgrade::ExtraDropChance);
    SetStacks(Queue, EJTSBMUpgrade::ExtraDropChance, 3);
    TestEqual(TEXT("Queued yield updates to the newly unlocked triple card"), Queue.GetOfferedUpgrade(YieldCard), EJTSBMUpgrade::TripleDropChance);
    SetStacks(Queue, EJTSBMUpgrade::TripleDropChance, 3);
    TestEqual(TEXT("Five-block cards require max triple yield"), Queue.GetOfferedUpgrade(YieldCard), EJTSBMUpgrade::QuintupleDropChance);

    FJTSBMBatteryState Frequency;
    TestEqual(TEXT("Starting frequency keeps the authored cadence"), Frequency.ExcavationFrequency(), 5);
    auto& Offer = Frequency.PendingOffers.AddDefaulted_GetRef();
    Offer.Choices = {EJTSBMUpgrade::ExcavationFrequency};
    Offer.Level = 3;
    TestTrue(TEXT("First frequency rank starts at level four"), Frequency.GetOfferedUpgrade(0) != EJTSBMUpgrade::ExcavationFrequency);
    Offer.Level = 4;
    TestTrue(TEXT("First frequency rank raises the score to ten"),
        Frequency.SelectUpgrade(4, 0) && Frequency.ExcavationFrequency() == 10);
    auto& NextFrequency = Frequency.PendingOffers.AddDefaulted_GetRef();
    NextFrequency.Choices = {EJTSBMUpgrade::ExcavationFrequency};
    NextFrequency.Level = 8;
    TestTrue(TEXT("Second frequency rank starts at level nine"), Frequency.GetOfferedUpgrade(0) != EJTSBMUpgrade::ExcavationFrequency);
    NextFrequency.Level = 9;
    TestTrue(TEXT("Second frequency rank raises the score to fifteen"),
        Frequency.SelectUpgrade(9, 0) && Frequency.ExcavationFrequency() == 15);
    auto& LastFrequency = Frequency.PendingOffers.AddDefaulted_GetRef();
    LastFrequency.Choices = {EJTSBMUpgrade::ExcavationFrequency};
    LastFrequency.Level = 13;
    TestTrue(TEXT("Third frequency rank starts at level fourteen"), Frequency.GetOfferedUpgrade(0) != EJTSBMUpgrade::ExcavationFrequency);
    LastFrequency.Level = 14;
    TestTrue(TEXT("Third frequency rank caps the score at twenty"),
        Frequency.SelectUpgrade(14, 0) && Frequency.ExcavationFrequency() == 20 && Frequency.ExcavationFrequency(1) == 20);
    return true;
}

namespace
{
constexpr TCHAR Map[] = TEXT("/Game/Space/Maps/L_SpaceWorld");
const FName Solar(TEXT("Mars_Power"));
const FName MainLightTag(TEXT("MarsV3MainLight"));
const FName& Underground = UJTSMarsPerceptionSubsystem::UndergroundPowerFlag;

void AdmitDirectPIEClients(UWorld* World, ELevelTick, float)
{
    if (World->WorldType != EWorldType::PIE || World->GetNetMode() != NM_ListenServer) return;
    if (auto* Mode = World->GetAuthGameMode<AJTSGameplayGameModeBase>())
        if (const auto* Prop = FindFProperty<FBoolProperty>(AJTSGameplayGameModeBase::StaticClass(), TEXT("bRequireMatchingBuildVersion")))
            Prop->SetPropertyValue_InContainer(Mode, false);
    if (auto* State = World->GetGameState<AJTSGameState>())
    {
        State->SetGameplayPhase(EJTSGameplayPhase::WaitingToStart);
        State->SetAcceptingNewPlayers(true);
    }
}

// Direct-map audit sessions use temporary play settings and bypass normal lobby admission.
FDelegateHandle AuditAdmission;
TStrongObjectPtr<ULevelEditorPlaySettings> AuditPlaySettings;
FAutoConsoleCommandWithWorldAndArgs SetAuditAdmission(TEXT("JTS.Mars.BM.AuditAdmission"),
    TEXT("1 starts a two-player BM editor audit; 0 closes direct-map admission."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        FWorldDelegates::OnWorldTickStart.Remove(AuditAdmission);
        if (Args.Num() == 1 && Args[0] == TEXT("1") && World && World->WorldType == EWorldType::Editor && !GEditor->PlayWorld)
        {
            AuditAdmission = FWorldDelegates::OnWorldTickStart.AddStatic(AdmitDirectPIEClients);
            AuditPlaySettings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
            AuditPlaySettings->SetPlayNetMode(PIE_ListenServer);
            AuditPlaySettings->SetPlayNumberOfClients(2);
            AuditPlaySettings->SetRunUnderOneProcess(true);
            AuditPlaySettings->SetClientWindowSize(FIntPoint(1600, 900));
            AuditPlaySettings->NewWindowWidth = 1600;
            AuditPlaySettings->NewWindowHeight = 900;
            AuditPlaySettings->bLaunchSeparateServer = false;
            FRequestPlaySessionParams Request;
            Request.EditorPlaySettings = AuditPlaySettings.Get();
            Request.GlobalMapOverride = Map;
            Request.bAllowOnlineSubsystem = false;
            GEditor->RequestPlaySession(Request);
        }
        else
        {
            AuditAdmission.Reset();
            if (World && World->WorldType == EWorldType::Editor) AuditPlaySettings.Reset();
            if (World && World->WorldType == EWorldType::PIE && World->GetNetMode() == NM_ListenServer)
                if (auto* State = World->GetGameState<AJTSGameState>())
                {
                    State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
                    State->SetAcceptingNewPlayers(false);
                }
        }
    }));

FAutoConsoleCommandWithWorldAndArgs ClearAuditLoadouts(TEXT("JTS.Mars.BM.AuditClearLoadouts"),
    TEXT("Clear the direct-map test players' starter inventory in authority PIE."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>&, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() == NM_Client) return;
        for (FConstPlayerControllerIterator It = World->GetPlayerControllerIterator(); It; ++It)
            if (auto* Character = Cast<AJTSCharacter>(It->Get() ? It->Get()->GetPawn() : nullptr))
                Character->GetInventoryComponent()->RestoreItems({}, 0);
    }));

// Read the specified world's presented viewport. The global Shot command races between in-process PIE windows.
FAutoConsoleCommandWithWorldAndArgs CaptureAuditViewport(TEXT("JTS.Mars.BM.AuditScreenshot"),
    TEXT("Capture the calling server or client PIE viewport to a PNG."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || Args.Num() != 1) return;
        auto* Client = World->GetGameViewport();
        if (!Client || !Client->Viewport) return;
        const FIntPoint Size = Client->Viewport->GetSizeXY();
        TArray<FColor> Pixels;
        if (Size.X <= 0 || Size.Y <= 0 || !Client->Viewport->ReadPixels(Pixels)) return;
        for (FColor& Pixel : Pixels) Pixel.A = 255;
        FImageUtils::SaveImageByExtension(*Args[0], FImageView(Pixels.GetData(), Size.X, Size.Y));
    }));

FAutoConsoleCommandWithWorldAndArgs SetAuditReserve(TEXT("JTS.Mars.BM.AuditReserve"),
    TEXT("Preview a BM lighting tier in PIE with a team level and reserve ratio."),
    FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
    {
        if (!World || World->WorldType != EWorldType::PIE || World->GetNetMode() == NM_Client || Args.Num() != 2) return;
        auto* Expedition = World->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        if (!Expedition || !Expedition->GetSnapshot().DisplayName.StartsWith(TEXT("BM tier visual audit"))) return;
        auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
        Battery.Level = FMath::Max(0, FCString::Atoi(*Args[0]));
        Battery.RefreshCapacityUnlocks();
        Battery.ReserveSeconds = Battery.CapacitySeconds() * FCString::Atof(*Args[1]);
        if (Battery.bPowered) Expedition->SyncProgression();
        else Expedition->TryIgniteMarsBMBattery();
    }));

template <class T>
T* Find(UWorld* World, FStringView Label)
{
    for (TActorIterator<T> It(World); It; ++It)
        if (It->GetActorLabel() == Label) return *It;
    return nullptr;
}

bool AreAllLights(UWorld* World, bool bVisible)
{
    const auto* Circuit = Find<AJTSFacilityLightingGroup>(World, TEXT("MC_V3_BM_MainLightingCircuit"));
    const bool bLow = World->GetGameState<AJTSGameState>()->GetMarsBMLightingTier() == EJTSBMLightingTier::Low;
    int32 Count = 0;
    for (TActorIterator<ALight> It(World); It; ++It)
        if (It->ActorHasTag(MainLightTag))
        {
            const bool bExpected = bVisible && !(Circuit && bLow && Circuit->MediumPowerFixtures.Lights.Contains(*It));
            if (It->GetLightComponent()->IsVisible() != bExpected) return false;
            ++Count;
        }
    return Count > 0;
}

class FBMListenServer final : public IAutomationLatentCommand
{
public:
    explicit FBMListenServer(FAutomationTestBase& InTest)
        : Test(InTest), Prefix(TEXT("MarsV3BM_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)) {}

    ~FBMListenServer() override
    {
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        UGameplayStatics::DeleteGameInSlot(Prefix + TEXT("_04"), 0);
        if (Settings)
        {
            auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
            Defaults->SaveSlotPrefix = OriginalPrefix;
            Defaults->SaveSlotName = OriginalName;
        }
    }

    bool Update() override
    {
        if (!Settings) { Start(); return false; }
        if (Stage == EStage::Done) return !GEditor->PlayWorld;
        if (FPlatformTime::Seconds() >= Deadline)
        {
            Test.AddError(FString::Printf(TEXT("Mars BM PIE timed out at stage %d"), int32(Stage)));
            Finish();
            return false;
        }
        if (Stage == EStage::RemoteAdvance || Stage == EStage::RemoteFreelook) CheckExcavationDrop();
        switch (Stage)
        {
        case EStage::Connect: Connect(); break;
        case EStage::DualIntake: CheckDualIntake(); break;
        case EStage::Outside: CheckOutside(); break;
        case EStage::Intake: CheckIntake(); break;
        case EStage::Choice: CheckChoice(); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Panels: ReviewPanels(); break;
        case EStage::RemoteGrab: CheckRemoteGrab(); break;
        case EStage::RemoteAdvance: CheckRemoteAdvance(); break;
        case EStage::RemoteFreelook: CheckRemoteFreelook(); break;
        case EStage::RemoteRelease: CheckRemoteRelease(); break;
        case EStage::RestoredPower: CheckRestoredPower(); break;
        case EStage::Turn: CheckTurner(); break;
        case EStage::Depleted: CheckDepleted(); break;
        default: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, DualIntake, Outside, Intake, Choice, Powered, Panels, RemoteGrab, RemoteAdvance, RemoteFreelook, RemoteRelease, RestoredPower, Turn, Depleted, Done };

    void Start()
    {
        auto* Defaults = GetMutableDefault<UJTSExpeditionSubsystem>();
        OriginalPrefix = Defaults->SaveSlotPrefix;
        OriginalName = Defaults->SaveSlotName;
        Defaults->SaveSlotPrefix = Defaults->SaveSlotName = Prefix;
        Admission = FWorldDelegates::OnWorldTickStart.AddStatic(AdmitDirectPIEClients);
        Settings.Reset(DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage()));
        Settings->SetPlayNetMode(PIE_ListenServer);
        Settings->SetPlayNumberOfClients(2);
        Settings->SetRunUnderOneProcess(true);
        Settings->bLaunchSeparateServer = false;
        Settings->EnableGameSound = false;
        if (FParse::Value(FCommandLine::Get(), TEXT("JTSMarsUpgradeShots="), ShotDirectory))
        {
            IFileManager::Get().MakeDirectory(*ShotDirectory, true);
            Settings->SetClientWindowSize(FIntPoint(1600, 900));
            Settings->NewWindowWidth = 1600;
            Settings->NewWindowHeight = 900;
        }
        FRequestPlaySessionParams Request;
        Request.EditorPlaySettings = Settings.Get();
        Request.GlobalMapOverride = Map;
        Request.bAllowOnlineSubsystem = false;
        GEditor->RequestPlaySession(Request);
        Deadline = FPlatformTime::Seconds() + 105.;
    }

    void Finish() { Stage = EStage::Done; GEditor->RequestEndPlayMap(); }

    void Place(AJTSCharacter& Pawn, const AActor& Device, FVector Offset)
    {
        Pawn.SetActorLocationAndRotation(Device.GetActorTransform().TransformPositionNoScale(Offset),
            Device.GetActorRotation(), false, nullptr, ETeleportType::TeleportPhysics);
        Pawn.GetCharacterMovement()->DisableMovement();
    }

    void Connect()
    {
        for (const auto& Context : GEngine->GetWorldContexts())
        {
            UWorld* World = Context.World();
            if (!World || Context.WorldType != EWorldType::PIE || !World->HasBegunPlay()) continue;
            if (World->GetNetMode() == NM_ListenServer) Server = World;
            if (World->GetNetMode() == NM_Client) Client = World;
        }
        if (!Server || !Client || !Client->GetFirstPlayerController() || !Client->GetGameState<AJTSGameState>()) return;
        auto* State = Server->GetGameState<AJTSGameState>();
        auto* HostPC = Server->GetFirstPlayerController();
        if (!State || !HostPC) return;
        if (auto* Ship = State->GetActiveSpacecraft()) Ship->TryDisembarkPlayerForController(HostPC);
        Host = Cast<AJTSCharacter>(HostPC->GetPawn());
        Peer = Cast<AJTSCharacter>(Client->GetFirstPlayerController()->GetPawn());
        if (!Host || Host->IsBoarded() || !Peer) return;

        Island = Find<AJTSBMControlIsland>(Server, TEXT("MC_V3_BM_ControlIsland"));
        PeerIsland = Find<AJTSBMControlIsland>(Client, TEXT("MC_V3_BM_ControlIsland"));
        Hopper = Find<AJTSBMIntakeHopper>(Server, TEXT("MC_V3_BM_Intake_01"));
        OtherHopper = Find<AJTSBMIntakeHopper>(Server, TEXT("MC_V3_BM_Intake_02"));
        auto* Recycler = Find<AJTSBMRecycler>(Server, TEXT("MC_V3_BM_BioRecycler"));
        auto* PeerRecycler = Find<AJTSBMRecycler>(Client, TEXT("MC_V3_BM_BioRecycler"));
        Turner = Find<AJTSWindrowTurner>(Server, TEXT("MC_MVP_BM_Turner_03"));
        Power = Find<AJTSBMPanelButton>(Server, TEXT("MC_V3_BM_PowerButton_1"));
        Choice = Find<AJTSBMPanelButton>(Server, TEXT("MC_V3_BM_UpgradeButton_2"));
        PeerChoice = Find<AJTSBMPanelButton>(Client, TEXT("MC_V3_BM_UpgradeButton_2"));
        if (!Island || !PeerIsland || !Hopper || !OtherHopper
            || !Recycler || !PeerRecycler || !Turner || !Power || !Choice || !PeerChoice) return;
        for (FConstPlayerControllerIterator It = Server->GetPlayerControllerIterator(); It; ++It)
            if (It->Get() && It->Get() != HostPC) Guest = Cast<AJTSCharacter>(It->Get()->GetPawn());
        if (!Guest) return;
        if (Guest->IsBoarded())
        {
            if (auto* Ship = State->GetActiveSpacecraft())
                Ship->TryDisembarkPlayerForController(Cast<APlayerController>(Guest->GetController()));
            if (Guest->IsBoarded()) return;
        }
        FWorldDelegates::OnWorldTickStart.Remove(Admission);
        State->SetGameplayPhase(EJTSGameplayPhase::SpaceFlight);
        State->SetAcceptingNewPlayers(false);
        Expedition = Server->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        Expedition->BeginNewExpeditionInSlot(4, TEXT("Mars v3 BM automation"));
        Expedition->SetCurrentMap(Map);
        auto* PeerExpedition = Client->GetGameInstance()->GetSubsystem<UJTSExpeditionSubsystem>();
        Test.TestFalse(TEXT("Remote client cannot ignite BM"), PeerExpedition->TryIgniteMarsBMBattery());
        Test.TestFalse(TEXT("Remote client cannot select BM upgrades"), PeerExpedition->TrySelectMarsBMUpgrade(1, 0));
        Test.TestTrue(TEXT("Main lights initially dark"), AreAllLights(Server, false) && AreAllLights(Client, false));
        for (auto* Reactor : {Island, PeerIsland})
        {
            TInlineComponentArray<UWidgetComponent*> Displays(Reactor);
            Test.TestEqual(TEXT("The island owns three world-space displays"), Displays.Num(), 3);
            Test.TestTrue(TEXT("Battery, upgrade and standby displays are active"), Reactor->MainScreens.Num() == 1
                && Reactor->MainScreens[0]->GetUserWidgetObject() && Reactor->UpgradeScreen->GetUserWidgetObject()
                && Reactor->StandbyScreen->GetUserWidgetObject());
        }
        Test.TestTrue(TEXT("The fourth face is the attached recycler display on both peers"),
            Recycler->GetAttachParentActor() == Island && PeerRecycler->GetAttachParentActor() == PeerIsland
            && Recycler->Screen->GetUserWidgetObject() && PeerRecycler->Screen->GetUserWidgetObject());
        int32 Hoppers = 0;
        TArray<int32> ButtonChoices;
        for (TActorIterator<AJTSBMPanelButton> It(Server); It; ++It)
            if (It->Island == Island) ButtonChoices.Add(It->ChoiceIndex);
        ButtonChoices.Sort();
        for (TActorIterator<AJTSBMIntakeHopper> It(Server); It; ++It) ++Hoppers;
        Test.TestTrue(TEXT("Exactly one front power button and three distinct rear card buttons"),
            ButtonChoices == TArray<int32>{INDEX_NONE, 0, 1, 2});
        Test.TestEqual(TEXT("Two central intakes remain"), Hoppers, 2);
        Expedition->SetFacilityFlag(Solar);
        Test.TestTrue(TEXT("The authored BM cart can steer and starts clear"),
            Turner->CanSteer() && !Turner->bJammed && Turner->InitialObstructions.IsEmpty() && !Turner->bAllowWormJams);
        SetStacks(Expedition->GetMutableSnapshot().MarsBMBattery, EJTSBMUpgrade::BatchDepositBonus, 1);
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(145, 0, 0));
        Place(*Guest, *OtherHopper, OtherHopper->IntakeOffset + FVector(145, 0, 0));
        for (auto* Pawn : {Host, Guest})
        {
            auto* Inventory = Pawn->GetInventoryComponent();
            Inventory->RestoreItems({}, 0);
            Test.TestTrue(TEXT("Carry a full intake batch"), Inventory->TryAddItemById(EJTSItemId::Vermicake, 3));
        }
        Stage = EStage::DualIntake;
    }

    void CheckDualIntake()
    {
        for (const auto* Pawn : {Host, Guest})
            if (Pawn->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        if (PeerIsland->GetBattery().ReserveSeconds != Battery.ReserveSeconds) return;
        Test.TestTrue(TEXT("Both independent hoppers consume batches into the replicated battery"),
            Battery.Level >= 1 && Battery.Level <= 2 && Battery.WeightToNextUpgrade() > 0
            && FMath::IsNearlyEqual(Battery.ReserveRatio(), .30f));
        Place(*Guest, *Island, FVector(340, 0, 90));
        Expedition->GetMutableSnapshot().MarsBMBattery = {};
        Expedition->SyncProgression();
        Place(*Host, *Power, FVector(100, 0, -17));
        Test.TestFalse(TEXT("Physical E button blocks red zone"), Power->CanExecuteInteraction_Implementation(Host));
        auto* Inventory = Host->GetInventoryComponent();
        Inventory->RestoreItems({}, 0);
        if (!Test.TestTrue(TEXT("Carry Vermicake"), Inventory->TryAddItemById(EJTSItemId::Vermicake, 1)))
        {
            Finish();
            return;
        }
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(201, 0, 0));
        After = Server->GetTimeSeconds() + .3;
        Stage = EStage::Outside;
    }

    void CheckOutside()
    {
        if (Server->GetTimeSeconds() < After) return;
        Test.TestEqual(TEXT("Outside two metres keeps inventory"), Host->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake), 1);
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(199, 0, 0));
        Stage = EStage::Intake;
    }

    void CheckIntake()
    {
        if (Host->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        Test.TestTrue(TEXT("Solar-only hopper generates from actual weight"), Battery.ReserveSeconds >= 11.25f && Battery.ReserveSeconds <= 37.5f);
        Test.TestTrue(TEXT("Auto-intake advances upgrade weight without E"),
            Battery.WeightToNextUpgrade() >= 1750 && Battery.WeightToNextUpgrade() <= 2250);
        Test.TestTrue(TEXT("Automatic intake creates a local world popup"), bool(TActorIterator<AJTSFloatingDamageActor>(Server)));
        Test.TestTrue(TEXT("Fill enough to produce several offers"), Host->GetInventoryComponent()->TryAddItemById(EJTSItemId::Vermicake, 14));
        Stage = EStage::Choice;
    }

    void CheckChoice()
    {
        const auto Battery = Island->GetBattery();
        if (Battery.GetOfferLevel() == 0 || PeerIsland->GetBattery().GetOfferLevel() != Battery.GetOfferLevel()) return;
        Test.TestTrue(TEXT("Pending offers with three distinct cards replicate"), Battery.PendingOffers.Num() >= 2
            && PeerIsland->GetBattery().PendingOffers[0].Choices == Battery.PendingOffers[0].Choices);
        Chosen = Battery.PendingOffers[0].Choices[1];
        SelectedOffer = Battery.GetOfferLevel();
        Place(*Host, *Choice, FVector(115, 0, -15));
        Test.TestTrue(TEXT("Physical yellow button can be pressed"), Choice->CanExecuteInteraction_Implementation(Host));
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryBMUpgrade(Choice, SelectedOffer);
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryBMUpgrade(Choice, SelectedOffer);
        Test.TestEqual(TEXT("Server consumes one offer even if two commands race"), Island->GetBattery().GetOfferLevel(), SelectedOffer + 1);
        Test.TestEqual(TEXT("Team stats reflect the acquired stack"), Island->GetBattery().GetStacks(Chosen), 1);
        Place(*Host, *Power, FVector(120, 0, -15));
        Test.TestTrue(TEXT("Power button is available with at least 10% reserve"), Power->CanExecuteInteraction_Implementation(Host));
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(Power);
        Test.TestTrue(TEXT("Power button energizes the underground circuit"), Island->GetBattery().bPowered);
        Stage = EStage::Powered;
    }

    void CheckPowered()
    {
        const auto ServerBattery = Island->GetBattery();
        const auto ClientBattery = PeerIsland->GetBattery();
        if (!ClientBattery.bPowered || ClientBattery.GetStacks(Chosen) < 1 || !AreAllLights(Server, true) || !AreAllLights(Client, true)) return;
        if (!bReviewedUpgrades)
        {
            if (ShotDirectory.IsEmpty()) { StartRemoteGrab(); return; }
            auto* Panel = Find<AJTSControlTerminal>(Server, TEXT("MC_BM_ControlTerminal"));
            PeerPanel = Find<AJTSControlTerminal>(Client, TEXT("MC_BM_ControlTerminal"));
            if (!Test.TestTrue(TEXT("Placed tactical map exposes three permission sources on both peers"),
                Panel && PeerPanel && Panel->AggregationSourceFlags.Num() == 3)) { Finish(); return; }
            Expedition->SetFacilityFlag(Panel->AggregationSourceFlags[0]);
            Expedition->SetFacilityFlag(Panel->AggregationSourceFlags[2]);
            Place(*Host, *Island, FVector(80, 520, 92));
            Place(*Guest, *Island, FVector(80, -670, 92));
            auto* Shaft = Find<AActor>(Client, TEXT("MC_CSL_Shaft"));
            if (!Test.TestNotNull(TEXT("Shipped shaft and corridor frame"), Shaft)) { Finish(); return; }
            SetReviewCamera(*Client, *Shaft, FVector(1380, -140, 178), FVector(1900, 236, 245), 82.f);
            Stage = EStage::Panels;
            return;
        }
        Test.TestTrue(TEXT("Client countdown tracks server"), FMath::IsNearlyEqual(Island->GetCountdownSeconds(), PeerIsland->GetCountdownSeconds(), .5f));
        Test.TestTrue(TEXT("Active snapshot saves"), Expedition->SaveNow());
        const auto Saved = Expedition->GetSnapshot().MarsBMBattery;
        Expedition->GetMutableSnapshot().MarsBMBattery = {};
        Expedition->ClearFacilityFlag(Underground);
        Test.TestTrue(TEXT("Serialized snapshot reloads"), Expedition->LoadExpeditionSlot(4));
        const auto& Restored = Expedition->GetSnapshot().MarsBMBattery;
        Test.TestEqual(TEXT("Save restores exact reserve seconds"), Restored.ReserveSeconds, Saved.ReserveSeconds);
        Test.TestEqual(TEXT("Save restores reserve ratio"), Restored.ReserveRatio(), Saved.ReserveRatio());
        Test.TestTrue(TEXT("Save restores powered state, XP, pending picks and stacks"), Restored.bPowered
            && Restored.Level == Saved.Level && Restored.XP == Saved.XP && Restored.XPFraction == Saved.XPFraction
            && Restored.UpgradeStacks == Saved.UpgradeStacks
            && Restored.PendingOffers.Num() == Saved.PendingOffers.Num()
            && Restored.PendingOffers[0].Choices == Saved.PendingOffers[0].Choices
            && Expedition->GetSnapshot().FacilityFlagIds.Contains(Underground));
        Stage = EStage::RestoredPower;
    }

    void CheckRestoredPower()
    {
        if (!AreAllLights(Server, true) || !AreAllLights(Client, true)) return;
        auto& Live = Expedition->GetMutableSnapshot().MarsBMBattery;
        Live.ReserveSeconds = 1.5f;
        SetStacks(Live, EJTSBMUpgrade::TurnerSpeed, 2);
        SetStacks(Live, EJTSBMUpgrade::ExtraDropChance, 0);
        Expedition->SyncProgression();
        Test.TestTrue(TEXT("Turner speed uses stacked team upgrade"),
            FMath::IsNearlyEqual(Turner->GetEffectiveTravelSpeed(), Turner->TravelSpeed + 63.f));
        Stage = EStage::Turn;
    }

    void SetReviewCamera(UWorld& World, const AActor& Device, FVector Eye, FVector Focus, float FieldOfView = 57.f)
    {
        const FTransform Transform = Device.GetActorTransform();
        const FVector Location = Transform.TransformPositionNoScale(Eye);
        const FVector LookAt = Transform.TransformPositionNoScale(Focus);
        const FRotator Rotation = FRotationMatrix::MakeFromXZ(LookAt - Location, Device.GetActorUpVector()).Rotator();
        if (!ReviewCamera.IsValid()) ReviewCamera = World.SpawnActor<ACameraActor>(Location, Rotation);
        ReviewCamera->SetActorLocationAndRotation(Location, Rotation);
        ReviewCamera->GetCameraComponent()->SetFieldOfView(FieldOfView);
        ReviewCamera->GetCameraComponent()->SetConstraintAspectRatio(false);
        auto* Controller = World.GetFirstPlayerController();
        if (Controller->GetViewTarget() != ReviewCamera.Get()) Controller->SetViewTarget(ReviewCamera.Get());
        After = World.GetTimeSeconds() + .80;
    }

    void SaveReview(UWorld& World, const TCHAR* Name, bool bIncludePrompt = false)
    {
        if (ShotDirectory.IsEmpty()) return;
        auto* ClientViewport = World.GetGameViewport();
        TArray<FColor> Pixels;
        FIntPoint Size = FIntPoint::ZeroValue;
        if (ClientViewport && ClientViewport->Viewport)
        {
            Size = ClientViewport->Viewport->GetSizeXY();
            if (bIncludePrompt)
            {
                FIntVector SlateSize = FIntVector::ZeroValue;
                const auto Widget = ClientViewport->GetGameViewportWidget();
                if (Widget && FSlateApplication::Get().TakeScreenshot(Widget.ToSharedRef(), Pixels, SlateSize))
                    Size = FIntPoint(SlateSize.X, SlateSize.Y);
            }
            if (Pixels.IsEmpty()) ClientViewport->Viewport->ReadPixels(Pixels);
        }
        const FString File = FPaths::Combine(ShotDirectory, FString(Name) + TEXT(".png"));
        for (FColor& Pixel : Pixels) Pixel.A = 255;
        Test.TestTrue(*FString::Printf(TEXT("Captured %s"), *File), Size.X > 0 && Size.Y > 0
            && Pixels.Num() == Size.X * Size.Y
            && FImageUtils::SaveImageByExtension(*File, FImageView(Pixels.GetData(), Size.X, Size.Y)));
    }

    void ReviewPanels()
    {
        if (Client->GetTimeSeconds() < After) return;
        auto* Shaft = Find<AActor>(Client, TEXT("MC_CSL_Shaft"));
        if (ReviewView == 0)
        {
            if (!PeerPanel->HasAggregationSource(0) || !PeerPanel->HasAggregationSource(2)) return;
            Test.TestFalse(TEXT("Unacquired middle permission remains red on client"), PeerPanel->HasAggregationSource(1));
            SaveReview(*Client, TEXT("Shot1_CorridorRamp_Close"));
            SetReviewCamera(*Client, *Shaft, FVector(2250, -138, 439), FVector(1080, 32, 135), 93.f);
        }
        else if (ReviewView == 1)
        {
            SaveReview(*Client, TEXT("Shot2_CorridorRamp_Wide"));
            SetReviewCamera(*Client, *Shaft, FVector(470, -372, 139), FVector(568, -770, 32), 74.f);
        }
        else if (ReviewView == 2)
        {
            SaveReview(*Client, TEXT("Shot3_ElevatorBaseboard"));
            SetReviewCamera(*Client, *PeerIsland, FVector(665, 0, 214), FVector(0, 0, 149), 64.f);
        }
        else if (ReviewView == 3)
        {
            SaveReview(*Client, TEXT("Shot6_BioBattery_Front"));
            auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
            // Guarantee the capture shows the speed card with a real roll from the same upgrade pool.
            auto& Offer = Battery.PendingOffers[0];
            for (int32 Seed = 0; !Offer.Choices.Contains(EJTSBMUpgrade::TurnerSpeed) && Seed < 32; ++Seed)
            {
                FJTSBMBatteryState RollBattery;
                FRandomStream Random(Seed);
                RollBattery.Deposit(6, Random);
                const auto& Choices = RollBattery.PendingOffers[0].Choices;
                if (Choices.Contains(EJTSBMUpgrade::TurnerSpeed)) Offer.Choices = Choices;
            }
            Expedition->SyncProgression();
            SetReviewCamera(*Client, *PeerIsland, FVector(-655, 0, 204), FVector(0, 0, 152), 65.f);
        }
        else
        {
            const auto Battery = PeerIsland->GetBattery();
            if (Battery.PendingOffers.IsEmpty()) return;
            const int32 Index = Battery.PendingOffers[0].Choices.IndexOfByKey(EJTSBMUpgrade::TurnerSpeed);
            if (Index == INDEX_NONE) return;
            SaveReview(*Client, TEXT("Shot7_BioBattery_Upgrades"));
            auto* SpeedButton = Find<AJTSBMPanelButton>(Server,
                *FString::Printf(TEXT("MC_V3_BM_UpgradeButton_%d"), Index + 1));
            if (!Test.TestNotNull(TEXT("Visible speed card has its physical rear button"), SpeedButton)) { Finish(); return; }
            Place(*Host, *SpeedButton, FVector(115, 0, -15));
            const float PreviousSpeed = Turner->GetEffectiveTravelSpeed();
            Host->FindComponentByClass<UInteractionComponent>()->ServerTryBMUpgrade(SpeedButton, Battery.GetOfferLevel());
            Test.TestTrue(TEXT("Selecting the displayed TurnerSpeed card increases authoritative travel speed"),
                Turner->GetEffectiveTravelSpeed() > PreviousSpeed);
            Client->GetFirstPlayerController()->SetViewTarget(Peer);
            if (ReviewCamera.IsValid()) ReviewCamera->Destroy();
            StartRemoteGrab();
        }
        ++ReviewView;
    }

    void PlaceAtHandle(AJTSCharacter& Pawn, AJTSWindrowTurner& Lane, bool bReverse, double GripClearance = 57.)
    {
        const double X = (FMath::Abs(Lane.HandleOffset.X) + GripClearance) * (bReverse ? 1. : -1.);
        const FVector Location = Lane.GetActorTransform().TransformPositionNoScale(FVector(X, 0., 70.));
        const FVector Forward = Lane.GetActorForwardVector() * (bReverse ? -1. : 1.);
        const FVector Up = Lane.GetActorUpVector();
        if (const auto* Zone = AJTSInteriorZone::FindAt(Pawn.GetWorld(), Lane.GetActorLocation()))
            Pawn.SetGameplayPlanet(Zone->Planet);
        Pawn.SetActorLocationAndRotation(Location, FRotationMatrix::MakeFromXZ(Forward, Up).ToQuat(),
            false, nullptr, ETeleportType::TeleportPhysics);
        Pawn.InitializePlanetFrame();
        Pawn.GetCharacterMovement()->SetGravityDirection(-Up);
        Pawn.GetCharacterMovement()->SetMovementMode(MOVE_Walking);
    }

    void StartRemoteGrab()
    {
        for (FConstPlayerControllerIterator It = Server->GetPlayerControllerIterator(); It; ++It)
            if (It->Get() != Server->GetFirstPlayerController() && It->Get())
                Guest = Cast<AJTSCharacter>(It->Get()->GetPawn());
        if (!Test.TestNotNull(TEXT("Remote owning pawn on server"), Guest)) { Finish(); return; }
        auto* State = Server->GetGameState<AJTSGameState>();
        if (Guest->IsBoarded())
            if (auto* Ship = State->GetActiveSpacecraft())
                Ship->TryDisembarkPlayerForController(Cast<APlayerController>(Guest->GetController()));
        if (const auto* Room = AJTSInteriorZone::FindAt(Server, Turner->GetActorLocation()))
            if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(Server))
            {
                Manager->SetCurrentPlanet(Room->Planet);
                Manager->SetTravelState(EJTSSpaceTravelState::Surface);
                Manager->SetSurfaceGameplayReady(true);
            }
        State->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
        PeerTurner = Find<AJTSWindrowTurner>(Client, Turner->GetActorLabel());
        if (!Test.TestNotNull(TEXT("Authored walk-behind turner on client"), PeerTurner)) { Finish(); return; }
        if (!ShotDirectory.IsEmpty()) Guest->GetInventoryComponent()->RestoreItems({}, 0);
        auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
        OpeningYieldRank = Battery.GetStacks(EJTSBMUpgrade::ExtraDropChance);
        SetStacks(Battery, EJTSBMUpgrade::ExtraDropChance, 0);
        PlaceAtHandle(*Guest, *Turner, false, 5.);
        Guest->GetController()->ResetIgnoreInputFlags();
        Client->GetFirstPlayerController()->ResetIgnoreInputFlags();
        SetReviewCamera(*Client, *PeerTurner, FVector(-242, 0, 172), FVector(-220, 310, 64));
        RemoteStart = Turner->GetActorLocation();
        Stage = EStage::RemoteGrab;
    }

    void CheckRemoteGrab()
    {
        if (!bSentGrab)
        {
            // Possession and actor relevancy can change while the guest moves from the ship to BM.
            Peer = Cast<AJTSCharacter>(Client->GetFirstPlayerController()->GetPawn());
            PeerTurner = Find<AJTSWindrowTurner>(Client, Turner->GetActorLabel());
            if (!Peer || !PeerTurner) return;
            if (Client->GetTimeSeconds() < After || !Turner->CanGrab(Guest) || !PeerTurner->CanGrab(Peer)) return;
            Peer->SetActorRotation(PeerTurner->GetActorQuat(), ETeleportType::TeleportPhysics);
            Peer->InitializePlanetFrame();
            auto* Interaction = Peer->FindComponentByClass<UInteractionComponent>();
            Interaction->RefreshInteractable();
            Test.TestTrue(TEXT("A close rear handle is reachable without the general interaction ray"),
                Interaction->GetCurrentInteractable() != PeerTurner && AJTSWindrowTurner::FindReachablePushHandle(*Peer) == PeerTurner);
            Test.TestFalse(TEXT("E cannot activate a walk-behind turner"), Turner->CanExecuteInteraction_Implementation(Guest));
            Client->GetFirstPlayerController()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.f));
            bSentGrab = true;
            return;
        }
        if (Turner->GetOperator() != Guest || Peer->GetActiveWindrowTurner() != PeerTurner || PeerTurner->GetOperator() != Peer) return;
        Test.TestFalse(TEXT("Primary combat disabled while pushing on both worlds"),
            Guest->CanUseCombatInput() || Peer->CanUseCombatInput());
        Test.TestTrue(TEXT("Moving machine is attached to the authoritative capsule"), Turner->GetAttachParentActor() == Guest);
        StartGripOffset = Guest->GetActorLocation() - Turner->GetActorLocation();
        if (!ShotDirectory.IsEmpty())
            SetReviewCamera(*Client, *PeerTurner, FVector(-155, -409, 246), FVector(-90, 0, 74), 55.f);
        Stage = EStage::RemoteAdvance;
    }

    void CheckRemoteAdvance()
    {
        if (!Test.TestTrue(TEXT("Remote player maintains the grab with LMB held"), Turner->GetOperator() == Guest))
        {
            Finish();
            return;
        }
        if (FVector::Dist(Turner->GetActorLocation(), RemoteStart) < 92. || Client->GetTimeSeconds() < After) return;
        Test.TestTrue(TEXT("Server and owning client retain a fixed capsule to chassis offset in the track frame"),
            (Guest->GetActorLocation() - Turner->GetActorLocation()).Equals(StartGripOffset, 2.)
            && (Peer->GetActorLocation() - PeerTurner->GetActorLocation()).Equals(StartGripOffset, 3.));
        const auto* Anim = Cast<UJTSAnimInstance>(Peer->GetMesh()->GetAnimInstance());
        Test.TestTrue(TEXT("Remote client animates a two-hand grip and forward lean at actual travel speed"),
            Anim && Anim->bIsPushingWindrowTurner && Anim->HandIKAlpha > .9f && Anim->PushForwardLeanAngle > 9.f
            && Anim->PushSpeedRatio > .4f && !Anim->LeftHandIKTarget.GetLocation().Equals(Anim->RightHandIKTarget.GetLocation()));
        if (Anim)
        {
            const double LeftError = FVector::Dist(Peer->GetMesh()->GetSocketLocation(TEXT("Middle1_L")),
                Anim->LeftHandIKTarget.GetLocation());
            const double RightError = FVector::Dist(Peer->GetMesh()->GetSocketLocation(TEXT("Middle1_R")),
                Anim->RightHandIKTarget.GetLocation());
            Test.TestTrue(*FString::Printf(TEXT("Both hands reach their grips (errors %.1f / %.1f cm)"), LeftError, RightError),
                LeftError <= 15. && RightError <= 15.);
        }
        auto* Controller = Client->GetFirstPlayerController();
        if (!ShotDirectory.IsEmpty()) SaveReview(*Client, TEXT("Shot4_Turner_ThirdPerson"));
        Controller->SetViewTarget(Peer);
        if (ReviewCamera.IsValid()) ReviewCamera->Destroy();
        BeforeLook = Controller->GetControlRotation().Vector();
        After = Client->GetTimeSeconds() + .25;
        Stage = EStage::RemoteFreelook;
    }

    void CheckRemoteFreelook()
    {
        if (!Test.TestTrue(TEXT("Continuous LMB preserves both peer locks and the coupled grip offset"),
            Turner->GetOperator() == Guest && PeerTurner->GetOperator() == Peer
            && Peer->GetActiveWindrowTurner() == PeerTurner
            && (Guest->GetActorLocation() - Turner->GetActorLocation()).Equals(StartGripOffset, 2.)))
        {
            Finish();
            return;
        }
        if (Client->GetTimeSeconds() < After) return;
        auto* Controller = Client->GetFirstPlayerController();
        const FVector Up = PeerTurner->GetTrackUp();
        const FVector View = FVector::VectorPlaneProject(Controller->GetControlRotation().Vector(), Up).GetSafeNormal();
        if (LookStep == 0) BeforeLook = View;
        else
            Test.TestEqual(TEXT("The requested camera switch takes effect without releasing LMB"),
                Peer->IsFirstPersonView(), ((LookStep + 1) / 2) % 2 != 0);
        if (LookStep > 0 && LookStep <= 4)
        {
            const float Degrees = FMath::RadiansToDegrees(FMath::Acos(FMath::Clamp(View.Dot(BeforeLook), -1., 1.)));
            Test.TestTrue(TEXT("Mouse input advances the actual camera through the sweep"), Degrees > 45.f);
            SweptDegrees += Degrees;
        }
        const auto* Profile = Client->GetGameInstance()->GetSubsystem<UJTSLocalProfileSubsystem>()->Profile.Get();
        const float DegreesPerUnit = .07f * Profile->Sensitivity;
        if (LookStep < 4)
        {
            BeforeLook = View;
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, 60.f / DegreesPerUnit, 1));
        }
        if (LookStep < 10)
        {
            if (LookStep % 2 == 0)
                Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::V, IE_Pressed, 1.f));
            else
                Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::V, IE_Released, 0.f));
        }
        if (LookStep == 4)
        {
            Test.TestTrue(TEXT("Camera swept more than 180 degrees while the client held LMB"), SweptDegrees > 180.f);
            const FVector Forward = PeerTurner->GetPushDirection();
            const double BackToTrack = FMath::RadiansToDegrees(FMath::Atan2(Up.Dot(View.Cross(Forward)), View.Dot(Forward)));
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseX, IE_Axis, BackToTrack / DegreesPerUnit, 1));
            Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::MouseY, IE_Axis, -560.f, 1));
        }
        if (LookStep++ < 10)
        {
            After = Client->GetTimeSeconds() + .23;
            return;
        }
        Test.TestTrue(TEXT("First-person mode is active after five camera toggles while pushing"), Peer->IsFirstPersonView());
        Test.TestTrue(TEXT("First-person view shows the grip pose and hides the local helmet"),
            !Peer->GetMesh()->bOwnerNoSee && Peer->GetMesh()->IsBoneHiddenByName(TEXT("Head")));
        SaveReview(*Client, TEXT("Shot5_Turner_FirstPerson"));
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.f));
        Stage = EStage::RemoteRelease;
    }

    void CheckRemoteRelease()
    {
        if (Turner->GetOperator() || Peer->GetActiveWindrowTurner() || Client->GetTimeSeconds() < After) return;
        const auto* Anim = Cast<UJTSAnimInstance>(Peer->GetMesh()->GetAnimInstance());
        if (Anim && (Anim->HandIKAlpha > UE_KINDA_SMALL_NUMBER || Anim->PushForwardLeanAngle > UE_KINDA_SMALL_NUMBER)) return;
        Test.TestNull(TEXT("Server clears the operator lock on release"), Guest->GetActiveWindrowTurner());
        Test.TestTrue(TEXT("Vermicake is visible below the chute and near the operator before pickup"),
            OpeningDropGround.IsSet());
        int32 OpeningDrops = 0;
        for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
        {
            if (It->GetOwner() != Turner || It->GetItemInstance().ItemId != EJTSItemId::Vermicake) continue;
            ++OpeningDrops;
            Test.TestTrue(TEXT("The opening drop becomes collectable after landing"), It->CanInteract_Implementation(Guest));
            if (OpeningDropGround.IsSet())
                Test.TestTrue(TEXT("The opening drop lands directly below its airborne position"),
                    FVector::VectorPlaneProject(It->GetActorLocation() - OpeningDropGround.GetValue(), Turner->GetTrackUp()).Size() < 5.);
        }
        Test.TestEqual(TEXT("The opening push yields only one roll before crossing the old spacing"), OpeningDrops, 1);
        SetStacks(Expedition->GetMutableSnapshot().MarsBMBattery, EJTSBMUpgrade::ExtraDropChance, OpeningYieldRank);
        Test.TestFalse(TEXT("The helmet is restored when the push pose ends"), Peer->GetMesh()->IsBoneHiddenByName(TEXT("Head")));
        Test.TestTrue(TEXT("Released handle advertises a left mouse hold"), PeerTurner->GetInteractionPrompt_Implementation(Peer)
            .EqualTo(NSLOCTEXT("JTS", "WalkBehindTurnerPush", "按住鼠标左键推行")));
        if (!ShotDirectory.IsEmpty())
        {
            auto* Interaction = Peer->FindComponentByClass<UInteractionComponent>();
            Interaction->RefreshInteractable();
            Test.TestTrue(TEXT("Released handle prompt is visible to the owning player"),
                Interaction->GetCurrentInteractable() == PeerTurner && !Interaction->GetCurrentInteractionPrompt().IsEmpty());
        }
        Client->GetFirstPlayerController()->SetViewTarget(Peer);
        if (ReviewCamera.IsValid()) ReviewCamera->Destroy();
        bReviewedUpgrades = true;
        Stage = EStage::Powered;
    }

    void CheckExcavationDrop()
    {
        if (OpeningDropGround.IsSet()) return;
        for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
        {
            if (It->GetOwner() != Turner || It->GetItemInstance().ItemId != EJTSItemId::Vermicake
                || It->CanInteract_Implementation(Guest)) continue;
            const FVector Location = It->GetActorLocation();
            const auto* Zone = AJTSInteriorZone::FindAt(Server, Location);
            FJTSPlanetSurfaceHit Floor;
            if (Zone && AJTSInteriorZone::ProjectFloor(Zone->Planet, Location, Floor))
            {
                const FVector Up = Zone->GetGravityUp(Location);
                const double Height = FVector::DotProduct(Location - Floor.ImpactPoint, Up);
                const double FromOperator = FVector::VectorPlaneProject(Location - Guest->GetActorLocation(), Up).Size();
                if (Height <= 8. || Height >= 60. || FromOperator >= 120.) continue;
                const auto* Glint = It->FindComponentByClass<UMaterialBillboardComponent>();
                Test.TestTrue(TEXT("An airborne Vermicake has a visible glint billboard"),
                    Glint && Glint->IsVisible() && !Glint->Elements.IsEmpty());
                OpeningDropGround = Floor.ImpactPoint;
                break;
            }
        }
    }

    void CheckTurner()
    {
        if (Island->GetBattery().bPowered) return;
        // Loading the expedition can replace the possessed character.
        auto* HostController = Server->GetFirstPlayerController();
        if (!HostController) return;
        if (auto* State = Server->GetGameState<AJTSGameState>())
            if (auto* Ship = State->GetActiveSpacecraft())
                Ship->TryDisembarkPlayerForController(HostController);
        Host = Cast<AJTSCharacter>(HostController->GetPawn());
        if (!Host || Host->IsBoarded()) return;
        HostController->ResetIgnoreInputFlags();
        Test.TestTrue(TEXT("Server lights clear at depletion"), AreAllLights(Server, false));

        // Use a short copy of a live lane to exercise both physical endpoints at gameplay speed.
        const FTransform Track = Turner->GetActorTransform();
        // The fixture can share a section of track with the original after the remote push.
        Turner->SetActorEnableCollision(false);
        auto* Copy = Server->SpawnActorDeferred<AJTSWindrowTurner>(AJTSWindrowTurner::StaticClass(), Track);
        Copy->Bed = Turner->Bed;
        Copy->bWalkBehind = Copy->bBidirectional = Copy->bUseHeadlight = true;
        Copy->bAllowWormJams = false;
        Copy->ExcavatedItem = EJTSItemId::Vermicake;
        Copy->TravelLength = 400;
        Copy->TravelSpeed = 200;
        Copy->ExcavationSpacing = 400;
        Copy->HandleOffset = FVector(138, 0, 49);
        Copy->FinishSpawning(Track);
        CheckLane = Copy;
        SetStacks(Expedition->GetMutableSnapshot().MarsBMBattery, EJTSBMUpgrade::ExcavationFrequency, 3);
        OriginalOrientation = Copy->GetActorQuat();
        PlaceAtHandle(*Host, *Copy, true);
        Test.TestTrue(TEXT("Front handle labels the start travel limit"), Copy->CanInteract_Implementation(Host) && !Copy->CanGrab(Host));
        PlaceAtHandle(*Host, *Copy, false);
        if (!Test.TestTrue(TEXT("Rear handle grabs via server validation"), Copy->TryGrab(*Host))) { Finish(); return; }
        Test.TestTrue(TEXT("Rear handle grabs under solar alone and aims lamp along track"), Copy->GetOperator() == Host
            && Copy->Headlight->IsVisible() && Copy->Headlight->GetForwardVector().Dot(Copy->GetActorForwardVector()) > .9);
        auto* Worm = Server->SpawnActor<AJTSPlanetSurfaceCreature>(Copy->GetActorLocation() + Copy->GetActorRightVector() * 184., Track.Rotator());
        auto* Tactics = Worm->FindComponentByClass<UJTSCreatureTacticsComponent>();
        Tactics->Tactic = EJTSCreatureTactic::BurrowBite;
        Tactics->Posture = EJTSCreaturePosture::Attack;
        Test.TestTrue(TEXT("An exposed worm cannot jam the cleared BM cart"), !Copy->TryJam(Worm)
            && Tactics->Posture == EJTSCreaturePosture::Attack && !Copy->bJammed);
        Worm->Destroy();
        After = 0.;
        Stage = EStage::Depleted;
    }

    void CheckDepleted()
    {
        const double Now = Server->GetTimeSeconds();
        if (After == 0.)
        {
            if (CheckLane->GetPushTravelRemaining(*Host) <= .05) After = Now + .2;
            return;
        }
        if (Now < After) return;
        Test.TestTrue(TEXT("The operator stays on the same handle after reaching the end with LMB held"),
            CheckLane->GetOperator() == Host && Host->GetActiveWindrowTurner() == CheckLane);
        Host->ServerEndWindrowPush();
        After = 0.;
        Test.TestTrue(TEXT("Travel limit never turns the machine around"), CheckLane->GetActorQuat().Equals(OriginalOrientation));
        if (!bReturning)
        {
            PlaceAtHandle(*Host, *CheckLane, false);
            Test.TestTrue(TEXT("Rear handle blocks at the far end"), !CheckLane->CanGrab(Host));
            int32 Drops = 0;
            for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
                if (It->GetOwner() == CheckLane && It->GetItemInstance().ItemId == EJTSItemId::Vermicake) ++Drops;
            Test.TestEqual(TEXT("Max frequency produces four rolls across one authored interval"), Drops, 4);
            PlaceAtHandle(*Host, *CheckLane, true);
            if (!Test.TestTrue(TEXT("Front handle grabs for the return trip"), CheckLane->TryGrab(*Host))) { Finish(); return; }
            Test.TestTrue(TEXT("Opposite handle immediately reverses the light and travel"), CheckLane->GetOperator() == Host
                && CheckLane->Headlight->GetForwardVector().Dot(CheckLane->GetActorForwardVector()) < -.9);
            bReturning = true;
            return;
        }
        int32 ReturnDrops = 0;
        for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
            if (It->GetOwner() == CheckLane && It->GetItemInstance().ItemId == EJTSItemId::Vermicake) ++ReturnDrops;
        Test.TestEqual(TEXT("Reversing respects the soil cooldown for all four rolls"), ReturnDrops, 4);
        PlaceAtHandle(*Host, *CheckLane, true);
        Test.TestTrue(TEXT("Front handle blocks again at the original end"), !CheckLane->CanGrab(Host));
        Test.TestTrue(TEXT("Client lights also extinguish"), !PeerIsland->GetBattery().bPowered && AreAllLights(Client, false));
        Finish();
    }

    FAutomationTestBase& Test;
    FString Prefix, OriginalPrefix, OriginalName;
    FDelegateHandle Admission;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    UWorld *Server = nullptr, *Client = nullptr;
    AJTSCharacter* Guest = nullptr;
    AJTSWindrowTurner* PeerTurner = nullptr;
    AJTSControlTerminal* PeerPanel = nullptr;
    TWeakObjectPtr<ACameraActor> ReviewCamera;
    FVector RemoteStart = FVector::ZeroVector;
    FVector StartGripOffset = FVector::ZeroVector;
    FVector BeforeLook = FVector::ZeroVector;
    int32 LookStep = 0;
    int32 OpeningYieldRank = 0;
    float SweptDegrees = 0.f;
    FString ShotDirectory;
    int32 ReviewView = 0;
    bool bSentGrab = false;
    TOptional<FVector> OpeningDropGround;
    bool bReviewedUpgrades = false;
    AJTSCharacter *Host = nullptr, *Peer = nullptr;
    UJTSExpeditionSubsystem* Expedition = nullptr;
    AJTSBMControlIsland *Island = nullptr, *PeerIsland = nullptr;
    AJTSBMIntakeHopper* Hopper = nullptr;
    AJTSBMIntakeHopper* OtherHopper = nullptr;
    AJTSWindrowTurner *Turner = nullptr, *CheckLane = nullptr;
    AJTSBMPanelButton *Power = nullptr, *Choice = nullptr, *PeerChoice = nullptr;
    EJTSBMUpgrade Chosen = EJTSBMUpgrade::Count;
    int32 SelectedOffer = 0;
    double Deadline = 0, After = 0;
    FQuat OriginalOrientation;
    bool bReturning = false;
    EStage Stage = EStage::Connect;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3BMListenServer, "JTS.Mars.V3BM.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3BMListenServer::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FBMListenServer(*this));
    return true;
}

#endif
