#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS

#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/LightComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/AudioComponent.h"
#include "space/Components/JTSCorpseMeshComponent.h"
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
#include "Components/CapsuleComponent.h"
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
#include "space/Systems/JTSExpeditionSaveGame.h"
#include "space/World/Facility/JTSFacilityController.h"
#include "space/Systems/JTSLocalProfileSubsystem.h"
#include "space/Systems/JTSMarsPerceptionSubsystem.h"
#include "space/UI/JTSFloatingDamageActor.h"
#include "space/Planets/Mars/JTSBMControlIsland.h"
#include "space/Planets/Mars/JTSBMTransport.h"
#include "space/Planets/Mars/JTSB2StorageRack.h"
#include "space/Planets/Mars/JTSB3Heating.h"
#include "space/Items/JTSItemDefinitionLibrary.h"
#include "space/Components/JTSDiscoveryComponent.h"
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
        Random.FRand();
        if ((Random.FRand() < .12f) != bCrit) continue;
        if (bCrit || (Random.FRand() > .18f && Random.FRand() > .18f)) return Seed;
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
    TestEqual(TEXT("Each weight stack adds a quarter kilogram to the mean"), Battery.AverageBlockGrams(), 1250);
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
    TestTrue(TEXT("Two items use the standard rate"), FMath::IsNearlyEqual(Pair.GrantedSeconds * Battery.DrainPerSecond(), Pair.WeightGrams * .030f, .001f));
    Normal.Reset();
    auto BatchBattery = Battery;
    BatchBattery.CapacityStage = EJTSBMCapacityStage::Full;
    BatchBattery.ReserveSeconds = 0.f;
    const auto Batch = BatchBattery.Deposit(3, Normal);
    TestTrue(TEXT("Three items use the additive batch rate"), FMath::IsNearlyEqual(Batch.GrantedSeconds * BatchBattery.DrainPerSecond(), Batch.WeightGrams * .0375f, .001f));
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
        OfferBattery.GrantUpgradePoint(Roll);
        for (const auto Card : OfferBattery.PendingOffers[0].Choices) Rolled.Add(Card);
        OfferBattery.SelectUpgrade(1,0);
        OfferBattery.GrantUpgradePoint(Roll);
        const auto& Offer = OfferBattery.PendingOffers[0];
        const int32 SpeedCard = Offer.Choices.IndexOfByKey(EJTSBMUpgrade::TurnerSpeed);
        TestTrue(TEXT("Second offer always includes turbo"), SpeedCard != INDEX_NONE);
        TestTrue(TEXT("Rolled speed card has plain localized name and a value"),
            FJTSBMBatteryState::UpgradeName(EJTSBMUpgrade::TurnerSpeed).ToString() == TEXT("涡轮翻土")
            && !OfferBattery.UpgradeDescription(EJTSBMUpgrade::TurnerSpeed).IsEmpty());
        OfferBattery.SelectUpgrade(Offer.Level, SpeedCard);
        TestTrue(TEXT("Selecting a naturally rolled speed card increases travel speed"),
            FMath::IsNearlyEqual(OfferBattery.TurnerSpeedBonus(), 31.5f));
    }
    TestEqual(TEXT("All five opening upgrades appear across the level-one offers"), Rolled.Num(), 5);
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

    using U = EJTSBMUpgrade;
    for (int Crew=1; Crew<=4; ++Crew)
    {
        FJTSBMBatteryState B;
        B.UpdateCrewSize(Crew);
        const int32 Targets[][4] = {{3,6,8,9},{16,30,40,50},{115,213,245,270},{395,732,837,905},{1310,2425,2765,2990}};
        int Index = 0;
        for (int32 Level : {0,3,9,14,19})
        {
            B.Level = Level;
            TestEqual(TEXT("Crew milestones in kg"), B.NextLevelXP(), Targets[Index++][Crew-1]*15);
            B.XP = B.NextLevelXP()*95/100;
            B.XPFraction = 375;
            const float Ratio = B.UpgradeProgress();
            B.UpdateCrewSize(Crew%4+1);
            TestTrue(TEXT("Crew switch preserves progress"), FMath::IsNearlyEqual(B.UpgradeProgress(),Ratio,.00002f) && B.Level == Level);
            B.UpdateCrewSize(Crew);
        }
    }
    FJTSBMBatteryState Run;
    Run.DepositMass(1706,1706000,Normal);
    TestEqual(TEXT("Solo per-level table through graduation"), Run.Level,15);
    while (!Run.PendingOffers.IsEmpty())
    {
        const auto& Choices = Run.PendingOffers[0].Choices;
        const int L = Run.GetOfferLevel();
        TestEqual(TEXT("Three choices after a multi-level intake"), TSet<U>(Choices).Num(),3);
        if (L < 4) TestFalse(TEXT("No early automation"), Choices.Contains(U::BlowerChain));
        if (L%2==0) TestFalse(TEXT("Even picks are mechanical"), Choices.Contains(U::DrainRate) || Choices.Contains(U::Capacity));
        if (L==4 || L==8 || L==10 || (L>=12 && Run.ChainTier()<5)) TestTrue(TEXT("Chain milestones"), Choices.Contains(U::BlowerChain));
        if (L==6) TestTrue(TEXT("Sixth level pulse"), Choices.Contains(U::BatchDepositBonus));
        if (L==8 || L==12) TestTrue(TEXT("Frequency catch-up"), Choices.Contains(U::ExcavationFrequency));
        int Pick = 0;
        for (U Card : {U::StormSweep,U::BlowerChain,U::BatchDepositBonus,U::TurnerSpeed,U::ExtraDropChance})
            if (Choices.Contains(Card)) { Pick = Choices.IndexOfByKey(Card); break; }
        if (!TestTrue(TEXT("Pick queued offer"), Run.SelectUpgrade(L,Pick))) break;
    }
    FJTSBMBatteryState Shop;
    Shop.ReserveSeconds = 78*15;
    Shop.bPowered = true;
    Shop.CapacityStage = EJTSBMCapacityStage::Full;
    SetStacks(Shop,U::BlowerChain,5);
    SetStacks(Shop,U::BatchDepositBonus,2);
    Shop.Level = 11;
    Shop.GrantUpgradePoint(Normal);
    TestTrue(TEXT("Storm at level 12"),Shop.SelectUpgrade(12,Shop.PendingOffers[0].Choices.IndexOfByKey(U::StormSweep)));
    TestEqual(TEXT("Full chain"),Shop.ChainMultiplier(),1.5f);
    TestTrue(TEXT("Storm and batch chances"),FMath::IsNearlyEqual(Shop.SurgeChance(1),.24f) && FMath::IsNearlyEqual(Shop.SurgeChance(3),.30f, KINDA_SMALL_NUMBER));
    TestEqual(TEXT("Only biology before sync"), Shop.ShopCount(false), 3);
    TestEqual(TEXT("Six products added together"), Shop.ShopCount(true), 9);
    for (int32 I : {0,3,6})
    {
        TestTrue(TEXT("Biology available from arrival"), Shop.IsListed(I,false));
        TestEqual(TEXT("Forward cycles biology"), Shop.NextProduct(I,1,false), (I+3)%9);
        TestEqual(TEXT("Back cycles biology"), Shop.NextProduct(I,-1,false), (I+6)%9);
        TestEqual(TEXT("Visible numbering is contiguous"), Shop.ShopPosition(I,false), 1+I/3);
        for (int32 J : {I+1,I+2})
        {
            TestFalse(TEXT("No hidden page"), Shop.IsListed(J,false));
            TestFalse(TEXT("No hidden purchase"), Shop.Purchase(J,true,false));
            TestEqual(TEXT("Sync restores both pages"), Shop.NextProduct(J-1,1,true), J);
        }
    }
    TestTrue(TEXT("Hidden pages cost nothing"), Shop.PoolKg()==78 && Shop.PurchasedShopFlags==0);
    TestFalse(TEXT("Cannot buy hidden key"), Shop.Purchase(9,true,true));
    TestFalse(TEXT("Terrain gates UVC"), Shop.Purchase(5,true,true));
    TestFalse(TEXT("Terrain gates condenser"), Shop.Purchase(8,true,true));
    for (int I=0; I<9; ++I)
    {
        TestTrue(TEXT("Buy regular product"),Shop.Purchase(I,false,true));
        TestFalse(TEXT("No double debit"),Shop.Purchase(I,false,true));
        if (I==0) TestTrue(TEXT("Overflow consumed first"), Shop.ReserveRatio()==1.f && Shop.OverflowRuntime()==960.f);
    }
    TestTrue(TEXT("Forced downgrade"),Shop.PoolKg()==4.f && Shop.LightingTier()==EJTSBMLightingTier::Low);
    Shop.bWormKingDefeated=true;
    TestFalse(TEXT("Requires pheromone"),Shop.Purchase(9,false,true));
    TestTrue(TEXT("Exact exhaustion stops line, retains upgrades"),Shop.Purchase(9,true,true) && !Shop.bPowered && !Shop.ChainMultiplier()
        && Shop.Level==12 && Shop.ChainTier()==5 && Shop.PurchasedShopFlags==1023);
    TestFalse(TEXT("No ignition on empty"),Shop.CanIgnite());
    Shop.DepositMass(2,2000,Normal);
    TestTrue(TEXT("Manual recovery"),Shop.CanIgnite());
    const auto* Line = GetDefault<AJTSBMTransport>();
    for (int Side : {-1,1}) for (int Tier=1; Tier<=5; ++Tier)
    {
        const double Edge = Tier==5 ? 8400 : 200+1600*Tier;
        const FVector Start(2450*Side,Edge,12);
        TestTrue(TEXT("Paired wall coverage"),Line->Covered(Start,Tier) && !Line->Covered(Start,Tier-1));
        TestTrue(TEXT("Constant lateral speed"),Line->Route(Start,1,1).Equals(FVector(1800*Side,Edge,12)));
        TestTrue(TEXT("Falls down the guide and stops inside the grate"),Line->Route(Start,1,30).Equals(FVector(160*Side,8500,-24)));
        TestTrue(TEXT("Frozen in place"),Line->Route(Start,0,30)==Start);
    }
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
    explicit FBMListenServer(FAutomationTestBase& InTest, bool bInFeedRun = false, bool bInShop = false)
        : Test(InTest), bFeedRun(bInFeedRun), bShop(bInShop), Prefix(TEXT("MarsV3BM_") + FGuid::NewGuid().ToString(EGuidFormats::Digits)) {}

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
        case EStage::Convey: CheckLine(); break;
        case EStage::Paused: ResumeLine(); break;
        case EStage::Settled: CheckShop(); break;
        case EStage::Replicated:
            if (PeerIsland->GetBattery().PurchasedShopFlags==1023 && PeerIsland->GetBattery().ShopCursorIndex==9) StartGreenhouse();
            break;
        case EStage::Greenhouse: CheckGreenhouse(); break;
        case EStage::Cooldown: CheckCooldown(); break;
        case EStage::Recycler: CheckRecycler(); break;
        case EStage::DualIntake: CheckDualIntake(); break;
        case EStage::Drain: CheckDrain(); break;
        case EStage::Outside: CheckOutside(); break;
        case EStage::Intake: CheckIntake(); break;
        case EStage::Choice: CheckChoice(); break;
        case EStage::Powered: CheckPowered(); break;
        case EStage::Panels: ReviewPanels(); break;
        case EStage::RemoteGrab: CheckRemoteGrab(); break;
        case EStage::RemoteAdvance: CheckRemoteAdvance(); break;
        case EStage::RemoteFreelook: CheckRemoteFreelook(); break;
        case EStage::RemoteRelease: CheckRemoteRelease(); break;
        case EStage::Collect: CollectDrop(); break;
        case EStage::Carry: CarryDrop(); break;
        case EStage::Deposit: CheckDeposit(); break;
        case EStage::RestoredPower: CheckRestoredPower(); break;
        case EStage::Turn: CheckTurner(); break;
        case EStage::Depleted: CheckDepleted(); break;
        default: break;
        }
        return false;
    }

private:
    enum class EStage { Connect, Recycler, DualIntake, Drain, Outside, Intake, Choice, Powered, Panels, RemoteGrab, RemoteAdvance, RemoteFreelook, RemoteRelease, RestoredPower, Turn, Depleted, Collect, Carry, Deposit, Convey, Paused, Settled, Replicated, Greenhouse, Cooldown, Done };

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
        Test.TestEqual(TEXT("Two interaction targets serve the feed hopper"), Hoppers, 2);
        Expedition->SetFacilityFlag(Solar);
        Test.TestTrue(TEXT("The authored BM cart can steer and starts clear"),
            Turner->CanSteer() && !Turner->bJammed && Turner->InitialObstructions.IsEmpty() && !Turner->bAllowWormJams);
        if (bFeedRun)
        {
            auto* Line = Find<AJTSBMTransport>(Server, TEXT("MC_BM_FeedLine"));
            Test.TestTrue(TEXT("Meter starts empty"), Line && !Line->Gauge.IsEmpty()
                && !Line->Gauge.ContainsByPredicate([](const auto& Cell) { return !Cell || !Cell->IsHidden(); }));
            const auto* Catalog = Server->GetGameState<AJTSGameState>()->GetDiscoveryComponent()->GetCatalog();
            auto Sample = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse, 1);
            Sample.SpecimenId = TEXT("Mars_Worm");
            auto* Body = NewObject<UJTSCorpseMeshComponent>(Host);
            if (!Test.TestTrue(TEXT("Worm pose available"), Body->SetSample(Sample, Catalog))) { Finish(); return; }
            const FVector AdultSize = Body->GetSourceBounds().GetSize();
            Sample.CreatureLifeStage = EJTSCreatureLifeStage::Juvenile;
            Sample.SampleSpanCm = AdultSize.GetMax() * .37f;
            Test.TestTrue(TEXT("Switching to a hatchling preserves its dimensions"), Body->SetSample(Sample, Catalog)
                && Body->GetSourceBounds().GetSize().Equals(AdultSize * .37, .01));
            Body->DestroyComponent();
            auto* Soil = Server->SpawnActor<AJTSSoilBed>(Turner->GetActorLocation(), Turner->GetActorRotation());
            const FVector Patch = Soil->GetActorTransform().TransformPositionNoScale(FVector(10, 10, 0));
            Test.TestTrue(TEXT("Fresh patch gives full yield"), Soil->ConsumeExcavationCell(Patch, 0., 75.));
            for (int I = 0; I < 3; ++I) Soil->ConsumeExcavationCell(Patch, 0., 75.);
            int32 Slow = 0;
            for (int I = 0; I < 20; ++I) Slow += Soil->ConsumeExcavationCell(Patch, 0., 75.);
            Test.TestEqual(TEXT("Depleted soil has no guaranteed drops"), Slow, 0);
            Test.TestFalse(TEXT("Repeated passes within the rest window stay dry"), Soil->ConsumeExcavationCell(Patch, 20., 75.));
            Test.TestTrue(TEXT("Another lane stays fresh"), Soil->ConsumeExcavationCell(Patch + Soil->GetActorRightVector() * 260., 0., 75.));
            Test.TestTrue(TEXT("Rest restores full output"), Soil->ConsumeExcavationCell(Patch, 95., 75.));
            for (int I=0; I<4; ++I)
                Soil->ConsumeExcavationCell(Patch, 100., 75., Soil->GetActorForwardVector(),480.);
            Test.TestFalse(TEXT("Reversing over the same pass cannot dodge exhaustion"),
                Soil->ConsumeExcavationCell(Patch + Soil->GetActorForwardVector()*100., 101., 75., -Soil->GetActorForwardVector(),120.));
            Soil->Destroy();
            Expedition->DepositBM(1, 450); // Below ignition even on a surge.
            Place(*Host, *Recycler, FVector(355, 0, 95));
            auto Corpse = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::MoonAntCorpse);
            Corpse.SpecimenId = TEXT("TestWorm");
            Host->GetInventoryComponent()->RestoreItems({Corpse}, 0);
            Recycler->AdultSeconds = .5f;
            Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(Recycler);
            if (!Test.TestFalse(TEXT("E reaches the authored corpse intake"), Recycler->GetState().Queue.IsEmpty()))
            { Finish(); return; }
            After = Server->GetTimeSeconds() + 1.8;
            Stage = EStage::Recycler;
            return;
        }
        StartDualIntake();
    }

    void CheckRecycler()
    {
        if (Server->GetTimeSeconds() < After) return;
        auto* Recycler = Find<AJTSBMRecycler>(Server, TEXT("MC_V3_BM_BioRecycler"));
        int32 Food = 0, Water = 0;
        for (TActorIterator<AJTSWorldPickupActor> It(Server); It; ++It)
        {
            if (It->GetOwner() != Recycler) continue;
            const auto Id = It->GetItemInstance().ItemId;
            if (Id == EJTSItemId::Food) ++Food;
            if (Id == EJTSItemId::Water) ++Water;
            auto* Outlet = Find<AActor>(Server, Id == EJTSItemId::Food
                ? TEXT("MC_V3_BM_RecyclerFoodOutlet") : TEXT("MC_V3_BM_RecyclerWaterOutlet"));
            if (Test.TestNotNull(TEXT("Supply outlet"), Outlet))
            {
                const FVector P = Outlet->GetActorTransform().InverseTransformPositionNoScale(It->GetActorLocation());
                Test.TestTrue(TEXT("Supply ejected forward onto its tray"), P.X > 15 && P.X < 85 && FMath::Abs(P.Y) < 50 && P.Z < 0 && P.Z > -90);
            }
        }
        Test.TestTrue(TEXT("Both physical outlets dispense"), Food == 1 && Water == 1);
        CheckMeter(false);
        Expedition->GetMutableSnapshot().MarsBMBattery = {};
        Expedition->SyncProgression();
        StartDualIntake();
    }

    void CheckMeter(bool bPowered)
    {
        for (auto* World : {Server, Client})
        {
            auto* Line = Find<AJTSBMTransport>(World, TEXT("MC_BM_FeedLine"));
            auto* First = Line && !Line->Gauge.IsEmpty() ? Line->Gauge[0].Get() : nullptr;
            auto* Mesh = First ? Cast<UPrimitiveComponent>(First->GetRootComponent()) : nullptr;
            if (!Test.TestTrue(TEXT("Non-empty meter is visible"), Mesh && !First->IsHidden())) continue;
            const auto& Data = Mesh->GetCustomPrimitiveData().Data;
            Test.TestTrue(TEXT("Meter turns from red to yellow at automatic start"),
                Data.Num() >= 3 && Data[0] > 1 && (bPowered ? Data[1] > 1 : Data[1] < .1f));
            Test.TestEqual(TEXT("Underground circuit matches charge"), World->GetGameState<AJTSGameState>()->GetMarsBMBattery().bPowered, bPowered);
        }
    }

    void StartDualIntake()
    {
        SetStacks(Expedition->GetMutableSnapshot().MarsBMBattery, EJTSBMUpgrade::BatchDepositBonus, 1);
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(145, 0, 0));
        Place(*Guest, *OtherHopper, OtherHopper->IntakeOffset + FVector(145, 0, 0));
        for (auto* Pawn : {Host, Guest})
        {
            auto* Inventory = Pawn->GetInventoryComponent();
            Inventory->RestoreItems({}, 0);
            Test.TestTrue(TEXT("Carry a full intake batch"), Inventory->TryAddItemById(EJTSItemId::Vermicake, 3));
        }
        After = Server->GetTimeSeconds() + .6;
        Stage = EStage::DualIntake;
    }

    void CheckDualIntake()
    {
        if (Server->GetTimeSeconds() < After) return;
        if (After > 0.)
        {
            After = 0.;
            for (auto* Pawn : {Host, Guest})
                Test.TestEqual(TEXT("Standing at the rim retains all blocks"), Pawn->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake), 3);
            Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(Hopper);
            Guest->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(OtherHopper);
            Test.TestFalse(TEXT("No double spend on a second press"), Hopper->CanExecuteInteraction_Implementation(Host));
            return;
        }
        for (const auto* Pawn : {Host, Guest})
            if (Pawn->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        if (!Battery.HasFuel() || !PeerIsland->GetBattery().bPowered) return;
        if (bFeedRun)
        {
            if (!AreAllLights(Server, true) || !AreAllLights(Client, true)) return;
            CheckMeter(true);
        }
        Test.TestTrue(TEXT("Automatic start replicates the running reserve without a button press"),
            Battery.bPowered && FMath::IsNearlyEqual(PeerIsland->GetBattery().ReserveSeconds, Battery.ReserveSeconds, .5f));
        Test.TestTrue(TEXT("Both independent hoppers consume batches into the replicated battery"),
            Battery.Level >= 1 && Battery.Level <= 2 && Battery.WeightToNextUpgrade() > 0
            && FMath::IsNearlyEqual(Battery.ReserveRatio(), .30f));
        if (bShop)
        {
            auto* Line = Find<AJTSBMTransport>(Server,TEXT("MC_BM_FeedLine"));
            if (!Test.TestNotNull(TEXT("Configured feed line"),Line)) { Finish(); return; }
            Test.TestEqual(TEXT("Five vent pairs"),Line->VentLamps.Num(),10);
            int32 Racks = 0, Lamps = 0;
            for (TActorIterator<AJTSB2StorageRack> It(Server); It; ++It) if (It->Rack) ++Racks;
            for (TActorIterator<AJTSGreenhouseLightZone> It(Server); It; ++It) if (It->bUVPanel) ++Lamps;
            Test.TestEqual(TEXT("All UVC panels"),Lamps,8);
            Test.TestEqual(TEXT("All storage rails"),Racks,16);
            auto& B = Expedition->GetMutableSnapshot().MarsBMBattery;
            SetStacks(B,EJTSBMUpgrade::BlowerChain,5);
            Expedition->SyncProgression();
            Test.TestTrue(TEXT("Loaded line starts automatically"), B.bPowered);
            for (int I=0; I<3; ++I)
            {
                const FTransform Pose(Line->GetActorQuat(), Line->GetActorTransform().TransformPositionNoScale(FVector(I==1?-1100:1100,7800+I*30,16)));
                auto* Block = Server->SpawnActorDeferred<AJTSWorldPickupActor>(AJTSWorldPickupActor::StaticClass(),Pose);
                auto Item = UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::Vermicake);
                Item.BlockGrams.Add(999+I);
                Block->InitializeItemInstance(Item);
                Block->FinishSpawning(Pose);
                TestBlock = Block;
            }
            Stage = EStage::Convey;
            return;
        }
        Place(*Guest, *Island, FVector(340, 0, 90));
        if (bFeedRun)
        {
            // Remove the random batch surplus, then let the real server timer drain the last 10%.
            auto& Running = Expedition->GetMutableSnapshot().MarsBMBattery;
            Running.ReserveSeconds = Running.CapacitySeconds() * .10f;
            Expedition->SyncProgression();
            Stage = EStage::Drain;
            return;
        }
        Expedition->StopMarsBMBattery();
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

    void CheckDrain()
    {
        const auto& Snapshot = Expedition->GetSnapshot();
        const auto& Battery = Snapshot.MarsBMBattery;
        if (Battery.HasFuel())
        {
            if (!Battery.bPowered || !Snapshot.FacilityFlagIds.Contains(Underground))
            {
                Test.AddError(TEXT("BM shut down with fuel remaining"));
                Finish();
                return;
            }
            if (DrainCheckpoint && Battery.ReserveRatio() <= DrainCheckpoint * .01f)
            {
                Test.TestTrue(FString::Printf(TEXT("Both peers keep low lights at %d%%"), DrainCheckpoint),
                    Battery.LightingTier() == EJTSBMLightingTier::Low && PeerIsland->GetBattery().LightingTier() == EJTSBMLightingTier::Low
                    && AreAllLights(Server, true) && AreAllLights(Client, true));
                DrainCheckpoint = DrainCheckpoint == 9 ? 1 : 0;
            }
            return;
        }
        if (PeerIsland->GetBattery().bPowered || !AreAllLights(Server, false) || !AreAllLights(Client, false)) return;
        Test.TestEqual(TEXT("Observed both low reserve checkpoints"), DrainCheckpoint, 0);
        Test.TestTrue(TEXT("Exhaustion clears underground power"), !Battery.bPowered && !Snapshot.FacilityFlagIds.Contains(Underground));
        Expedition->GetMutableSnapshot().MarsBMBattery = {};
        Expedition->SyncProgression();
        StartRemoteGrab();
    }

    void CheckLine()
    {
        if (!TestBlock.IsValid() || TestBlock->FeedRoute.Rate <= 0) return;
        auto* Line = Find<AJTSBMTransport>(Server,TEXT("MC_BM_FeedLine"));
        auto* Plume = FindObject<UInstancedStaticMeshComponent>(Line, TEXT("DustTrail"));
        Test.TestTrue(TEXT("Powered vents show both streams for every row"), Plume && Plume->GetInstanceCount() >= 64);
        Test.TestTrue(TEXT("Fan has a spatial looping sound"), Line && Line->FindComponentByClass<UAudioComponent>()->Sound != nullptr);
        Expedition->StopMarsBMBattery();
        After = Server->GetTimeSeconds()+.3;
        Stage = EStage::Paused;
    }

    void ResumeLine()
    {
        if (Server->GetTimeSeconds()<After || !TestBlock.IsValid()) return;
        if (Paused.IsZero())
        {
            Paused=TestBlock->FeedRoute.Origin;
            After=Server->GetTimeSeconds()+.4;
            return;
        }
        TestTruePaused();
        Test.TestTrue(TEXT("Restart resumes conveyor"),Expedition->TryIgniteMarsBMBattery());
        Stage = EStage::Settled;
    }

    void TestTruePaused()
    {
        auto* Line = Find<AJTSBMTransport>(Server,TEXT("MC_BM_FeedLine"));
        auto* PeerLine = Find<AJTSBMTransport>(Client,TEXT("MC_BM_FeedLine"));
        const auto Local = Line->GetActorTransform().InverseTransformPositionNoScale(TestBlock->GetActorLocation());
        Test.TestTrue(*FString::Printf(TEXT("Blackout parks the block in the Mars frame, displacement %.2f rate %.1f"),
            (Local-Paused).Size(), TestBlock->FeedRoute.Rate), Local.Equals(Paused,1) && TestBlock->FeedRoute.Rate==0);
        Test.TestFalse(TEXT("Power off on peer"),PeerIsland->GetBattery().bPowered);
        auto* Plume = FindObject<UInstancedStaticMeshComponent>(Line, TEXT("DustTrail"));
        Test.TestTrue(TEXT("Wind stops during blackout"), Plume && Plume->GetInstanceCount() == 0);
        bool bPeerFrozen = false;
        for (TActorIterator<AJTSWorldPickupActor> It(Client); PeerLine && It; ++It)
            if (It->FeedRoute.Rate==0 && It->FeedRoute.Origin.Equals(Paused,1))
                bPeerFrozen = PeerLine->GetActorTransform().InverseTransformPositionNoScale(It->GetActorLocation()).Equals(Paused,2);
        Test.TestTrue(TEXT("Peer parked the same block"),bPeerFrozen);
    }

    void CheckShop()
    {
        auto& B = Expedition->GetMutableSnapshot().MarsBMBattery;
        if (B.XP != 45 || TestBlock.IsValid()) return;
        Test.TestTrue(TEXT("Automatic batch delivered all 3000 grams"),B.PendingBlocks==0 && B.XPFraction==0);
        Expedition->StopMarsBMBattery();
        B.ReserveSeconds = 1170;
        Test.TestTrue(TEXT("Unsynced shop advances to B2 biology"), Expedition->UseBMShop(Host,1,0) && B.ShopCursorIndex==3);
        Test.TestTrue(TEXT("Return to first product"), Expedition->UseBMShop(Host,-1,3) && B.ShopCursorIndex==0);
        Expedition->SetFacilityFlag(B.BasePlanFlag());
        Expedition->SyncProgression();
        auto* OK = Find<AJTSB3ModuleButton>(Server,TEXT("MC_B3MVP_Exchange_MAP"));
        auto* Next = Find<AJTSB3ModuleButton>(Server,TEXT("MC_B3MVP_Exchange_CRYO"));
        if (!Test.TestTrue(TEXT("Physical shop controls"), OK && Next)) { Finish(); return; }
        for (int I=0; I<9; ++I)
        {
            Place(*Host,*OK,FVector(114,0,-15));
            OK->Press(Host,I);
            OK->Press(Host,I);
            Test.TestTrue(TEXT("Authoritative OK"),B.Owns(I));
            Place(*Host,*Next,FVector(114,0,-15));
            Next->Press(Host,I);
        }
        Test.TestTrue(TEXT("Cursor wraps with key hidden"),B.ShopCursorIndex==0 && B.ReserveSeconds==60);
        Test.TestTrue(TEXT("Remaining four kilograms can power the line"),Expedition->TryIgniteMarsBMBattery() && B.ChainMultiplier()>0);
        Expedition->RevealWormKey();
        Test.TestTrue(TEXT("Select hidden item"),Expedition->UseBMShop(Host,-1,0));
        Test.TestFalse(TEXT("No pheromone"),Expedition->UseBMShop(Host,0,9));
        auto* Inv=Host->GetInventoryComponent();
        Test.TestTrue(TEXT("Pick up physical pheromone"),Inv->TryAddItemById(EJTSItemId::WormKingPheromone));
        Test.TestFalse(TEXT("Only holder can redeem"),Expedition->UseBMShop(Guest,0,9));
        Test.TestTrue(TEXT("Key committed"),Expedition->UseBMShop(Host,0,9) && !B.HasFuel() && !Inv->GetItemCount(EJTSItemId::WormKingPheromone));
        Test.TestTrue(TEXT("Key purchase cuts power and stops the whole line"),!B.bPowered && B.ChainMultiplier()==0
            && !Expedition->GetSnapshot().FacilityFlagIds.Contains(Underground));
        Test.TestTrue(TEXT("B1 and B3 species discovered"),UJTSDiscoveryComponent::IsKnown(Host,EJTSItemId::MoonAntCorpse,TEXT("BioLouseYoung"))
            && UJTSDiscoveryComponent::IsKnown(Host,EJTSItemId::MoonAntCorpse,TEXT("Mars_Icegill")));
        Test.TestTrue(TEXT("Host save"), Expedition->SaveNow());
        Stage = EStage::Replicated;
    }

    void StartGreenhouse()
    {
        // Direct PIE suppresses disk writes when an editor loadout is active.
        auto* Save = NewObject<UJTSExpeditionSaveGame>();
        Save->Snapshot = Expedition->GetSnapshot();
        Test.TestTrue(TEXT("Persist isolated test slot"), UGameplayStatics::SaveGameToSlot(Save,Prefix+TEXT("_04"),0));
        Expedition->GetMutableSnapshot().MarsBMBattery = {};
        Test.TestTrue(TEXT("Host reload"), Expedition->LoadMostRecentSnapshot());
        const auto& B = Expedition->GetSnapshot().MarsBMBattery;
        Test.TestTrue(TEXT("Shop and progress survived reload"), B.PurchasedShopFlags == 1023 && B.bWormKingDefeated
            && B.ChainTier()==5 && B.ShopCursorIndex==9 && B.XP==45 && !B.bPowered);
        auto* Room = Find<AJTSInteriorZone>(Server,TEXT("MC_B2_Zone"));
        if (!Test.TestNotNull(TEXT("B2 greenhouse"),Room)) { Finish(); return; }
        if (auto* Manager = AJTSSpaceWorldManager::FindSpaceWorldManager(Server))
        {
            Manager->SetCurrentPlanet(Room->Planet);
            Manager->SetTravelState(EJTSSpaceTravelState::Surface);
            Manager->SetSurfaceGameplayReady(true);
        }
        Server->GetGameState<AJTSGameState>()->SetGameplayPhase(EJTSGameplayPhase::MoonExploration);
        Place(*Host,*Room,FVector(-950,-1700,-493));
        Place(*Guest,*Room,FVector(950,-1500,-493));
        Host->GetInventoryComponent()->RestoreItems({UJTSItemDefinitionLibrary::MakeInstance(EJTSItemId::PortableCommunicator)},0);
        Test.TestTrue(TEXT("Communicator equipped"),Host->HasCommunicatorInHand());
        for (TActorIterator<AJTSGreenhouseLightZone> It(Server); It; ++It)
            if (It->bUVPanel) Test.TestFalse(TEXT("No UVC during blackout"),It->ActivateUV(*Host));
        Expedition->DepositBM(3,3000);
        Test.TestTrue(TEXT("Recharge automatically restarts BM"), Island->GetBattery().bPowered);
        CountdownEnd = Server->GetTimeSeconds() + Island->GetCountdownSeconds();
        After=Server->GetTimeSeconds()+3.;
        Stage=EStage::Greenhouse;
    }

    void CheckGreenhouse()
    {
        if (Server->GetTimeSeconds()<After) return;
        const double Expected = CountdownEnd - Server->GetTimeSeconds();
        Test.TestTrue(TEXT("Power time tracks elapsed seconds on both panels"),
            FMath::Abs(Island->GetCountdownSeconds() - Expected) < .25 &&
            FMath::Abs(PeerIsland->GetCountdownSeconds() - Expected) < .5);
        int Threats=0;
        for (TActorIterator<AJTSPlanetSurfaceCreature> It(Server); It; ++It)
            if (It->ActorHasTag(TEXT("ShadowMantis")))
                if (auto* AI=It->FindComponentByClass<UJTSCreatureTacticsComponent>(); AI && AI->Posture==EJTSCreaturePosture::Warning)
                    ++Threats;
        Test.TestTrue(TEXT("Shadow mantis winds up in the occupied aisle"),Threats>0);
        for (TActorIterator<AJTSGreenhouseLightZone> It(Server); It; ++It)
            if (It->bUVPanel)
            {
                Test.TestTrue(TEXT("Purchased control can illuminate each zone"),It->ActivateUV(*Host) && It->UVActive());
                Test.TestFalse(TEXT("Cannot spam the same zone"),It->ActivateUV(*Host));
            }
        auto* Rail = Find<AJTSB2StorageRack>(Server,TEXT("MC_B2_Rail_00"));
        if (Test.TestNotNull(TEXT("B2 rail"),Rail))
        {
            // Start just in front of the moving handle, clear of the rack's collision box.
            Place(*Host,*Rail,FVector(Rail->GetRackExtent().X + 65., 0., 99.));
            Rail->Interact_Implementation(Host);
            Test.TestTrue(TEXT("Can pull from the rack handle"),Rail->bExtended);
        }
        After=Server->GetTimeSeconds()+1.;
        Stage=EStage::Cooldown;
    }

    void CheckCooldown()
    {
        if (Server->GetTimeSeconds()<After) return;
        if (!bUVChecked)
        {
            bool bInterrupted=false;
            for (TActorIterator<AJTSPlanetSurfaceCreature> It(Server); It; ++It)
                if (It->ActorHasTag(TEXT("ShadowMantis")))
                    if (auto* AI=It->FindComponentByClass<UJTSCreatureTacticsComponent>(); AI && AI->Posture==EJTSCreaturePosture::Stunned)
                        bInterrupted=true;
            Test.TestTrue(TEXT("Radiation interrupts the warning"),bInterrupted);
            auto* Copy=Find<AJTSB2StorageRack>(Client,TEXT("MC_B2_Rail_00"));
            const double Distance = Copy && Copy->Rack ? FVector::Dist(Copy->Rack->GetActorLocation(),Copy->GetActorLocation()) : -1.;
            Test.TestTrue(*FString::Printf(TEXT("Peer sees pulled rack, extended %d distance %.2f"),Copy && Copy->bExtended,Distance),
                Copy && Copy->bExtended && FMath::IsNearlyEqual(Distance,double(Copy->Travel),2.));
            bUVChecked=true;
            After+=4.5;
            return;
        }
        for (TActorIterator<AJTSGreenhouseLightZone> It(Server); It; ++It)
            if (It->bUVPanel) Test.TestTrue(TEXT("After five seconds lights are dark and recharging"),
                !It->UVActive() && !It->ActivateUV(*Host));
        int Fans = 0;
        for (TActorIterator<AJTSFacilityController> It(Server); It; ++It)
            if (It->ActorHasTag(TEXT("HallFan")))
            {
                ++Fans;
                Place(*Host,**It,FVector(85,0,0));
                Test.TestTrue(TEXT("Shared ventilation key unlocks fan"),It->CanExecuteInteraction_Implementation(Host));
                It->Interact_Implementation(Host);
                Test.TestTrue(TEXT("B1 fan switched on"),It->bActive);
            }
        Test.TestEqual(TEXT("All B1 fans"),Fans,6);
        Finish();
    }

    bool bUVChecked=false;

    void CheckOutside()
    {
        if (Server->GetTimeSeconds() < After) return;
        Test.TestEqual(TEXT("Outside two metres keeps inventory"), Host->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake), 1);
        Place(*Host, *Hopper, Hopper->IntakeOffset + FVector(199, 0, 0));
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(Hopper);
        Stage = EStage::Intake;
    }

    void CheckIntake()
    {
        if (Host->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 0) return;
        const auto Battery = Island->GetBattery();
        if (!Battery.HasFuel()) return;
        Test.TestTrue(TEXT("Solar-only hopper generates from actual weight"), Battery.ReserveSeconds >= 11.25f && Battery.ReserveSeconds <= 37.5f);
        Test.TestTrue(TEXT("Manual intake advances upgrade weight"),
            Battery.WeightToNextUpgrade() == 5000);
        Test.TestTrue(TEXT("Manual intake creates a local world popup"), bool(TActorIterator<AJTSFloatingDamageActor>(Server)));
        Test.TestTrue(TEXT("Fill enough to produce several offers"), Host->GetInventoryComponent()->TryAddItemById(EJTSItemId::Vermicake, 18));
        Host->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(Hopper);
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
        Test.TestTrue(TEXT("Deposits energize the underground circuit without E"), Island->GetBattery().bPowered);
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
        auto* ActiveSave = NewObject<UJTSExpeditionSaveGame>();
        ActiveSave->Snapshot = Expedition->GetSnapshot();
        Test.TestTrue(TEXT("Persist isolated active slot"), UGameplayStatics::SaveGameToSlot(ActiveSave,Prefix+TEXT("_04"),0));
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
        SetStacks(Live, EJTSBMUpgrade::RidingTurner, 1);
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
                RollBattery.Level = 1;
                RollBattery.GrantUpgradePoint(Random);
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
        if (!Test.TestNotNull(TEXT("Authored driver vehicle on client"), PeerTurner)) { Finish(); return; }
        if (!ShotDirectory.IsEmpty()) Guest->GetInventoryComponent()->RestoreItems({}, 0);
        auto& Battery = Expedition->GetMutableSnapshot().MarsBMBattery;
        OpeningYieldRank = Battery.GetStacks(EJTSBMUpgrade::ExtraDropChance);
        SetStacks(Battery, EJTSBMUpgrade::ExtraDropChance, 0);
        PlaceAtHandle(*Guest, *Turner, false, 90.);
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
            Peer->GetMesh()->VisibilityBasedAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
            auto* Interaction = Peer->FindComponentByClass<UInteractionComponent>();
            Interaction->RefreshInteractable();
            Test.TestTrue(TEXT("The cab can be entered from the rear"), AJTSWindrowTurner::FindReachablePushHandle(*Peer) == PeerTurner);
            Test.TestFalse(TEXT("E remains available for pickups"), Turner->CanExecuteInteraction_Implementation(Guest));
            Client->GetFirstPlayerController()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.f));
            bSentGrab = true;
            return;
        }
        if (Turner->GetOperator() != Guest || Peer->GetActiveWindrowTurner() != PeerTurner || PeerTurner->GetOperator() != Peer) return;
        Test.TestFalse(TEXT("Primary combat disabled while driving on both worlds"),
            Guest->CanUseCombatInput() || Peer->CanUseCombatInput());
        Test.TestTrue(TEXT("Moving machine is attached to the authoritative capsule"), Turner->GetAttachParentActor() == Guest);
        StartGripOffset = Guest->GetActorLocation() - Turner->GetActorLocation();
        if (!ShotDirectory.IsEmpty())
            SetReviewCamera(*Client, *PeerTurner, FVector(-155, -409, 246), FVector(-90, 0, 74), 55.f);
        auto* PC = Client->GetFirstPlayerController();
        PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.f));
        Test.TestTrue(TEXT("Driver sits in the configured seat"), Turner->bRideable
            && Turner->GetActorTransform().TransformPositionNoScale(Turner->DriverOffset).Equals(Guest->GetActorLocation(), 3.));
        After = Client->GetTimeSeconds() + .35;
        Stage = EStage::RemoteAdvance;
    }

    void CheckRemoteAdvance()
    {
        if (!Test.TestTrue(TEXT("Driver stays seated after releasing the mouse"), Turner->GetOperator() == Guest))
        {
            Finish();
            return;
        }
        auto* PC = Client->GetFirstPlayerController();
        if (Client->GetTimeSeconds() < After) return;
        if (!bDriving)
        {
            Test.TestTrue(TEXT("No movement until throttle"), Turner->GetActorLocation().Equals(RemoteStart, 2.));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, IE_Pressed, 1.f));
            bDriving = true;
            return;
        }
        if (!bReversing)
        {
            // Leave the first drop behind the rear bumper even after braking and reversing.
            if (FVector::Dist(Turner->GetActorLocation(), RemoteStart) < (bFeedRun ? 245. : 125.)) return;
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::W, IE_Released, 0.f));
            if (bFeedRun)
            {
                ReverseStart = Turner->GetActorLocation();
                ReverseRight = Turner->GetActorRightVector();
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::D, IE_Pressed, 1.f));
                PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::S, IE_Pressed, 1.f));
                bReversing = true;
                return;
            }
        }
        if (bFeedRun)
        {
            if ((ReverseStart - Turner->GetActorLocation()).Dot(Turner->GetActorForwardVector()) < 40.) return;
            Test.TestTrue(TEXT("Reverse moves backwards without flipping the driver"), Guest->GetActorForwardVector().Dot(Turner->GetActorForwardVector()) > .99);
            Test.TestTrue(TEXT("Reverse with right lock turns the nose to the left"), Turner->GetActorForwardVector().Dot(ReverseRight) < -.06);
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::D, IE_Released, 0.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::S, IE_Released, 0.f));
            PC->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.f));
            Stage = EStage::Collect;
            return;
        }
        Test.TestTrue(TEXT("Server and owning client retain a fixed capsule to chassis offset in the track frame"),
            (Guest->GetActorLocation() - Turner->GetActorLocation()).Equals(StartGripOffset, 2.)
            && (Peer->GetActorLocation() - PeerTurner->GetActorLocation()).Equals(StartGripOffset, 3.));
        const auto* Anim = Cast<UJTSAnimInstance>(Peer->GetMesh()->GetAnimInstance());
        Test.TestTrue(TEXT("Remote client animates a two-hand grip and forward lean at actual travel speed"),
            Anim && Anim->bIsPushingWindrowTurner && Anim->HandIKAlpha > .9f && Anim->PushForwardLeanAngle > 0.f && Anim->PushForwardLeanAngle < 9.f
            && Anim->PushSpeedRatio > .4f && !Anim->LeftHandIKTarget.GetLocation().Equals(Anim->RightHandIKTarget.GetLocation()));
        if (Anim)
        {
            const bool PalmRig = Peer->GetMesh()->DoesSocketExist(TEXT("GripSocket_L"));
            const FTransform Chassis = PeerTurner->GetActorTransform();
            const FVector Hip = Chassis.InverseTransformPositionNoScale(Peer->GetMesh()->GetSocketLocation(PalmRig ? TEXT("pelvis") : TEXT("Hips")));
            const FVector Head = Chassis.InverseTransformPositionNoScale(Peer->GetMesh()->GetSocketLocation(TEXT("Head")));
            Test.TestTrue(TEXT("Hips rest on the seat and the driver's head clears the wheel"),
                Hip.Equals(PeerTurner->DriverOffset, 4.) && Head.Z > Chassis.InverseTransformPositionNoScale(Anim->LeftHandIKTarget.GetLocation()).Z + 20.);
            const double LeftError = FVector::Dist(Peer->GetMesh()->GetSocketLocation(PalmRig ? TEXT("GripSocket_L") : TEXT("Middle1_L")),
                Anim->LeftHandIKTarget.GetLocation());
            const double RightError = FVector::Dist(Peer->GetMesh()->GetSocketLocation(PalmRig ? TEXT("GripSocket_R") : TEXT("Middle1_R")),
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

    void CollectDrop()
    {
        if (Turner->GetOperator() || Peer->GetActiveWindrowTurner()) return;
        if (!bWalkedToDrop)
        {
            Test.TestTrue(TEXT("Driver exits to a clear side"), FMath::Abs((Guest->GetActorLocation()-Turner->GetActorLocation()).Dot(Turner->GetActorRightVector())) > 135.);
            Client->GetFirstPlayerController()->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Released, 0.f));
            if (!Test.TestTrue(TEXT("The first load exits the rear chute"), OpeningDropGround.IsSet())) { Finish(); return; }
            const FVector Drop = Turner->GetActorTransform().InverseTransformPositionNoScale(OpeningDropGround.GetValue());
            Place(*Guest, *Turner, Drop + FVector(-52., 0., Guest->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+2.));
            bWalkedToDrop = true;
            return;
        }
        for (TActorIterator<AJTSWorldPickupActor> It(Client); It; ++It)
        {
            if (It->GetOwner() != PeerTurner || It->GetItemInstance().ItemId != EJTSItemId::Vermicake
                || !It->CanInteract_Implementation(Peer)) continue;
            // Wait for the owner's position to replicate before sending the normal pickup request.
            if (FVector::Dist(Peer->GetActorLocation(), It->GetActorLocation()) > 150.) return;
            Test.TestEqual(TEXT("Empty before collecting the turner drop"), Guest->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake), 0);
            Peer->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(*It);
            Stage = EStage::Carry;
            return;
        }
    }

    void CarryDrop()
    {
        if (Guest->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 1
            || Peer->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake) != 1) return;
        // Exercise the owning client RPC after walking back from the soil.
        Place(*Guest, *Hopper, Hopper->IntakeOffset + FVector(145, 0, 0));
        auto* RemoteHopper = Find<AJTSBMIntakeHopper>(Client, Hopper->GetActorLabel());
        if (!Test.TestNotNull(TEXT("Remote hopper"), RemoteHopper)) { Finish(); return; }
        Test.TestTrue(TEXT("Manual intake available with cargo"), Hopper->CanExecuteInteraction_Implementation(Guest));
        Peer->FindComponentByClass<UInteractionComponent>()->ServerTryInteract(RemoteHopper);
        Stage = EStage::Deposit;
    }

    void CheckDeposit()
    {
        if (Guest->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake)
            || Peer->GetInventoryComponent()->GetItemCount(EJTSItemId::Vermicake)) return;
        const float Reserve = Island->GetBattery().ReserveSeconds;
        if (Reserve <= 0.f || !FMath::IsNearlyEqual(PeerIsland->GetBattery().ReserveSeconds, Reserve, .5f)) return;
        Test.TestTrue(TEXT("One excavated drop powers the shared battery"), Reserve >= 11.25f && Reserve <= 37.5f);
        Test.AddInfo(FString::Printf(TEXT("Turner drop picked up on client and deposited via E at the hopper: %.2f seconds"), Reserve));
        Finish();
    }

    void CheckRemoteFreelook()
    {
        if (!Test.TestTrue(TEXT("Driving preserves both peer locks and the seated offset"),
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
            Test.TestEqual(TEXT("The requested camera switch takes effect without leaving the vehicle"),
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
            Test.TestTrue(TEXT("Camera swept more than 180 degrees while the driver was seated"), SweptDegrees > 180.f);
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
        const auto* Arms = Peer->FindComponentByTag<USkeletalMeshComponent>(TEXT("JTS.FirstPersonArms"));
        Test.TestTrue(TEXT("First-person view shows the grip pose and hides the local helmet"),
            Arms && Arms->GetSkeletalMeshAsset() ? Arms->IsVisible() && Peer->GetMesh()->bOwnerNoSee :
            !Peer->GetMesh()->bOwnerNoSee && Peer->GetMesh()->IsBoneHiddenByName(TEXT("Head")));
        SaveReview(*Client, TEXT("Shot5_Turner_FirstPerson"));
        Controller->InputKey(FInputKeyEventArgs::CreateSimulated(EKeys::LeftMouseButton, IE_Pressed, 1.f));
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
        Test.TestTrue(TEXT("Driver prompt advertises reversing"), PeerTurner->GetInteractionPrompt_Implementation(Peer)
            .ToString().Contains(TEXT("前进倒车")));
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
                if (Height <= 8. || Height >= 60. || FromOperator >= 180.) continue;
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
        Test.TestTrue(TEXT("Reversing uses the same soil cells"), ReturnDrops >= 4 && ReturnDrops <= 8);
        PlaceAtHandle(*Host, *CheckLane, true);
        Test.TestTrue(TEXT("Front handle blocks again at the original end"), !CheckLane->CanGrab(Host));
        Test.TestTrue(TEXT("Client lights also extinguish"), !PeerIsland->GetBattery().bPowered && AreAllLights(Client, false));
        Finish();
    }

    FAutomationTestBase& Test;
    const bool bFeedRun, bShop;
    TWeakObjectPtr<AJTSWorldPickupActor> TestBlock;
    FVector Paused = FVector::ZeroVector;
    FString Prefix, OriginalPrefix, OriginalName;
    FDelegateHandle Admission;
    TStrongObjectPtr<ULevelEditorPlaySettings> Settings;
    UWorld *Server = nullptr, *Client = nullptr;
    AJTSCharacter* Guest = nullptr;
    AJTSWindrowTurner* PeerTurner = nullptr;
    AJTSControlTerminal* PeerPanel = nullptr;
    TWeakObjectPtr<ACameraActor> ReviewCamera;
    double CountdownEnd = 0.;
    FVector RemoteStart = FVector::ZeroVector;
    bool bDriving = false, bReversing = false, bWalkedToDrop = false;
    FVector ReverseStart = FVector::ZeroVector, ReverseRight = FVector::ZeroVector;
    FVector StartGripOffset = FVector::ZeroVector;
    FVector BeforeLook = FVector::ZeroVector;
    int32 LookStep = 0;
    int32 DrainCheckpoint = 9;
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSBMShopAndChain, "JTS.Mars.V3BM.ShopAndChain",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FJTSBMShopAndChain::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FBMListenServer(*this, false, true));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsV3BMListenServer, "JTS.Mars.V3BM.ListenServer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsV3BMListenServer::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FBMListenServer(*this));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FJTSMarsBMExcavationDeposit, "JTS.Mars.V3BM.ExcavationDeposit",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FJTSMarsBMExcavationDeposit::RunTest(const FString&)
{
    ADD_LATENT_AUTOMATION_COMMAND(FBMListenServer(*this, true));
    return true;
}

#endif
