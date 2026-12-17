#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteProfile.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueProfileTransactionsTest, "Roguelite.Expedition.Saves.Transactions",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueProfileTransactionsTest::RunTest(const FString&)
{
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("Validation/SaveIO") / FGuid::NewGuid().ToString();
    FRogueProfileStore Store(Dir);
    using ELoad = FRogueProfileStore::ELoad;
    FExpeditionProfile Profile;
    TestTrue(TEXT("Empty slot"),Store.Read(0,Profile)==ELoad::Empty);
    auto& Snapshot = Profile.Saved;
    Snapshot.Record.Id = FGuid::NewGuid();
    Snapshot.Record.Seed = 441;
    Snapshot.Record.Room = 3;
    Snapshot.Record.Acquired.Add(TEXT("回锋大剑"));
    Snapshot.Location = FVector(50,20,100);
    Snapshot.Player = {11,22};
    Snapshot.Dungeon = {1,0};
    TestTrue(TEXT("First settlement"), Snapshot.Record.Credit(103,3));
    TestFalse(TEXT("Duplicate settlement rejected"), Snapshot.Record.Credit(103,3));
    Profile.Points = Snapshot.Record.Earned;
    TestTrue(TEXT("Initial generation"), Store.Write(0,Profile));
    FExpeditionProfile Copy;
    TestTrue(TEXT("Independent second slot"),Store.Read(1,Copy)==ELoad::Empty);
    TestTrue(TEXT("Independent third slot"),Store.Read(2,Copy)==ELoad::Empty);
    TestTrue(TEXT("Reload complete first generation"),Store.Read(0,Copy)==ELoad::Ready &&
        Copy.Saved.Record.Id==Snapshot.Record.Id && Copy.Saved.Record.Acquired==Snapshot.Record.Acquired &&
        Copy.Saved.Player==Snapshot.Player && Copy.Saved.Dungeon==Snapshot.Dungeon && Copy.Points==3);
    TestFalse(TEXT("Event cannot be credited again after reload"),Copy.Saved.Record.Credit(103,3));
    Snapshot.Record.GoldOut = 180;
    Snapshot.Record.Acquired.Add(TEXT("蒸汽环"));
    Snapshot.Player.Add(18);
    Snapshot.Dungeon[1]=1;
    TestTrue(TEXT("Combination transaction"),Store.Write(0,Profile));
    TestTrue(TEXT("Payment, equipment, receipt and station are from one snapshot"),Store.Read(0,Copy)==ELoad::Ready &&
        Copy.Saved.Record.GoldOut==180 && Copy.Saved.Record.Acquired.Num()==2 && Copy.Saved.Player==Snapshot.Player && Copy.Saved.Dungeon==Snapshot.Dungeon);
    const TArray<uint8> TornWrite = {2,3,4};
    TestTrue(TEXT("Create interrupted write"),FFileHelper::SaveArrayToFile(TornWrite,*(Store.Bank(0,0)+TEXT(".new"))));
    TestTrue(TEXT("Incomplete temporary data is ignored"), Store.Read(0,Copy)==ELoad::Ready && Copy.Saved.Record.GoldOut==180);
    TArray<uint8> Damage;
    if (FFileHelper::LoadFileToArray(Damage,*Store.Bank(0,1)) && Damage.Num()>30)
    {
        Damage.Last() ^= 1;
        TestTrue(TEXT("Simulate bit corruption"),FFileHelper::SaveArrayToFile(Damage,*Store.Bank(0,1)));
    }
    else AddError(TEXT("Missing second generation"));
    TestTrue(TEXT("Fallback does not mix payment and purchase"), Store.Read(0,Copy)==ELoad::Recovered &&
        Copy.Saved.Record.GoldOut==0 && Copy.Saved.Record.Acquired.Num()==1 && Copy.Saved.Dungeon.Num()==2 && Copy.Saved.Dungeon[1]==0);
    TestTrue(TEXT("Recovery repairs broken bank"),Store.Write(0,Profile) && Store.Read(0,Copy)==ELoad::Ready && Copy.Saved.Record.GoldOut==180);
    Profile.Points = 117;
    Snapshot.Record.Rules = RogueProfile::Rules + 1;
    TestTrue(TEXT("Different rule set retains long-term credits"), Store.Write(1,Profile) &&
        Store.Read(1,Copy)==ELoad::LostRun && !Copy.Saved.Exists() && Copy.Points==117);
    TestTrue(TEXT("Mismatched slot owner"),IFileManager::Get().Copy(*Store.Bank(2,0),*Store.Bank(0,0))==COPY_OK &&
        Store.Read(2,Copy)==ELoad::Damaged);
    Profile.Saved = {};
    TestTrue(TEXT("End of run cannot resume"), Store.Write(0,Profile) && Store.Read(0,Copy)==ELoad::Ready && !Copy.Saved.Exists());
    TestFalse(TEXT("Malformed slot rejected"),Store.Write(3,Profile));
    Profile.Setup.Weapon[1]=0;
    TestFalse(TEXT("Invalid class weapon is not persisted"),Store.Write(0,Profile));
    IFileManager::Get().DeleteDirectory(*Dir,false,true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueBlueprintLedgerTest, "Roguelite.Expedition.Saves.Blueprints",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueBlueprintLedgerTest::RunTest(const FString&)
{
    for (int32 Role=0; Role<2; ++Role)
    {
        FExpeditionProfile Profile;
        Profile.Points = 2000;
        TestFalse(TEXT("Region locked even with funds"), Profile.Buy(0,1));
        for (int32 Region=1; Region<=3; ++Region)
        {
            const int32 Gift = Profile.UnlockRegion(Region,Role);
            TestTrue(TEXT("First clear awards own class form"), Gift>=0 && Gift / 9 == Role && Profile.Owns(Gift / 3,Gift % 3));
            TestEqual(TEXT("Gift cannot be duplicated"), Profile.UnlockRegion(Region,1-Role), INDEX_NONE);
            int32 Count = 0, Purchased = 0;
            for (int32 Family=0; Family<6; ++Family) for (int32 Form=1; Form<=2; ++Form)
            {
                if (RogueProfile::BlueprintGroup(Family,Form)!=Region) continue;
                ++Count;
                Purchased += Profile.Buy(Family,Form) ? 1 : 0;
                TestTrue(TEXT("Registered form"),Profile.Owns(Family,Form));
                TestFalse(TEXT("No second charge"),Profile.Buy(Family,Form));
            }
            TestTrue(TEXT("Four forms per set and three available for purchase"), Count==4 && Purchased==3);
        }
        TestEqual(TEXT("Net cost"),Profile.Points,2000-3*(60+120+180));
        TestEqual(TEXT("Six families have two unlocks each"),Profile.Blueprints,4095u);
        TestEqual(TEXT("Both classes graduated"),Profile.Graduates,3u);
    }
    return true;
}
#endif
