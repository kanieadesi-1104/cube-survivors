#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteProfile.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"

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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueProfileProtectionTest, "Roguelite.Expedition.Saves.VersionAndLoss",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueProfileProtectionTest::RunTest(const FString&)
{
    using ELoad = FRogueProfileStore::ELoad;
    const FString Dir = FPaths::ProjectSavedDir() / TEXT("Validation/SaveIO") / FGuid::NewGuid().ToString();
    FRogueProfileStore Store(Dir);
    FExpeditionProfile Profile,Copy;
    Profile.Points=317;
    Profile.Trials=13;
    Profile.Stories=7;
    FExpeditionRecord Entry;
    Entry.Id=FGuid::NewGuid();
    Entry.Outcome=TEXT("主动撤回");
    Entry.Credit(101,3);
    Profile.History.Add(Entry);
    TestTrue(TEXT("A is readable"),Store.Write(0,Profile));
    Profile.Points=401;
    TestTrue(TEXT("B is current"),Store.Write(0,Profile));
    TArray<uint8> A,B,Unchanged;
    auto Same=[&Store,&Unchanged](int32 Index,const TArray<uint8>& Initial)
    {
        Unchanged.Reset();
        return FFileHelper::LoadFileToArray(Unchanged,*Store.Bank(0,Index)) && Initial==Unchanged;
    };
    if (FFileHelper::LoadFileToArray(A,*Store.Bank(0,0)) &&
        FFileHelper::LoadFileToArray(B,*Store.Bank(0,1)) && B.Num()>24)
    {
        // Exercise a valid checksum from a future schema separately from bit loss.
        const int32 Future=1000;
        FMemory::Memcpy(B.GetData()+8,&Future,sizeof(Future));
        const uint32 Sum=FCrc::MemCrc32(B.GetData()+4,B.Num()-4);
        FMemory::Memcpy(B.GetData(),&Sum,sizeof(Sum));
        TestTrue(TEXT("Stage a future generation"),FFileHelper::SaveArrayToFile(B,*Store.Bank(0,1)));
        TestTrue(TEXT("One newer bank protects both generations"), Store.Read(0,Copy)==ELoad::Incompatible &&
            Copy.Points==0 && Copy.History.IsEmpty() && !Store.Write(0,Profile) && Same(0,A) && Same(1,B));
        B[3]^=1;
        TestTrue(TEXT("Bad checksum recovers the intact data"), FFileHelper::SaveArrayToFile(B,*Store.Bank(0,1)) &&
            Store.Read(0,Copy)==ELoad::Recovered && Copy.Points==317 && Copy.Trials==13 && Copy.Stories==7 &&
            Copy.History.Num()==1 && Copy.History[0].Id==Entry.Id);
        A.SetNum(19);
        TestTrue(TEXT("A truncated header and failed checksum are retained verbatim"),
            FFileHelper::SaveArrayToFile(A,*Store.Bank(0,0)) && Store.Read(0,Copy)==ELoad::Damaged &&
            !Store.Write(0,FExpeditionProfile()) && Same(0,A) && Same(1,B));
        TestTrue(TEXT("Another slot can still be used"),Store.Write(2,Profile) && Store.Read(2,Copy)==ELoad::Ready &&
            Copy.Points==401 && Copy.History.Num()==1 && Copy.History[0].Ledger==Entry.Ledger);
    }
    else AddError(TEXT("Missing version fixtures"));
    Profile.History[0].Ledger.Add(101);
    TestFalse(TEXT("Ambiguous event receipt rejected"),Store.Write(2,Profile));
    Entry.Earned=MAX_int32;
    TestFalse(TEXT("Credit overflow cannot mutate ledger"),Entry.Credit(102,3));
    TestEqual(TEXT("Ledger unchanged"),Entry.Ledger.Num(),1);
    TestFalse(TEXT("Extreme valid timestamp still formats"),RogueProfile::DisplayTime(FDateTime::MaxValue().GetTicks()).IsEmpty());
    IFileManager::Get().DeleteDirectory(*Dir,false,true);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueTravelHistoryTest, "Roguelite.Expedition.Saves.TravelAndUpgrade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueTravelHistoryTest::RunTest(const FString&)
{
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Validation/SaveIO")/FGuid::NewGuid().ToString();
    IFileManager::Get().MakeDirectory(*Dir,true);
    FRogueProfileStore Store(Dir);
    FExpeditionProfile P;
    auto& R=P.Saved.Record;
    R.Id=FGuid::NewGuid();
    R.Seed=9517;
    P.Saved.Dungeon={1,2};
    P.Saved.Player={3,4};
    P.Points=87;
    P.History.Add(R);
    P.History[0].Id=FGuid::NewGuid();
    P.History[0].Outcome=TEXT("救援撤回");
    P.Favorites=P.History;
    TArray<uint8> File;
    FMemoryWriter Writer(File,true);
    uint32 Crc=0, Magic=0x46534345;
    int32 Old=1, Slot=0;
    int64 Generation=5;
    Writer << Crc << Magic << Old << Slot << Generation;
    P.Serialize(Writer,Old);
    Crc=FCrc::MemCrc32(File.GetData()+4,File.Num()-4);
    Writer.Seek(0);
    Writer << Crc;
    FExpeditionProfile Migrated;
    using ELoad=FRogueProfileStore::ELoad;
    TestTrue(TEXT("v1 history, favorites, progress and current run keep their values and gain no imaginary visits"),
        !Writer.IsError() && FFileHelper::SaveArrayToFile(File,*Store.Bank(0,0)) &&
        Store.Read(0,Migrated)==ELoad::Ready && Migrated.Saved.Record.Id==R.Id &&
        Migrated.Saved.Dungeon==P.Saved.Dungeon && Migrated.Saved.Player==P.Saved.Player &&
        Migrated.Points==87 && Migrated.History.Num()==1 && Migrated.History[0].Stops.IsEmpty() &&
        Migrated.Favorites.Num()==1 && Migrated.Favorites[0].Id==P.History[0].Id);
    auto& Journey=Migrated.Saved.Record;
    FSurveyStop Start;
    Start.Name=TEXT("石门入口");
    Start.Health=6;
    Journey.Visit(Start);
    FSurveyStop Combat=Start;
    Combat.Grid=FIntPoint(1,0);
    Combat.Room=1;
    Combat.Name=TEXT("双柱小庭");
    Combat.Seconds=12;
    Journey.Visit(Combat);
    Combat.Seconds=29;
    Combat.Marks=FSurveyStop::Clear | FSurveyStop::Collected;
    Combat.Gold=34;
    Journey.Visit(Combat);
    Start.Seconds=43;
    Journey.Visit(Start);
    Journey.Seconds=43;
    FExpeditionProfile Reopened;
    TArray<uint8> First;
    TestTrue(TEXT("v2 reopens the ordered trip, with one stop per visit and the v1 bank intact"),
        Store.Write(0,Migrated) && Store.Read(0,Reopened)==ELoad::Ready &&
        Reopened.Saved.Record.Stops.Num()==3 && Reopened.Saved.Record.Stops[1].Gold==34 &&
        Reopened.Saved.Record.Stops[1].Has(FSurveyStop::Collected) &&
        Reopened.Saved.Record.Stops.Last().Room==0 && Reopened.Saved.Record.Stops.Last().Seconds==43 &&
        FFileHelper::LoadFileToArray(First,*Store.Bank(0,0)) && First==File);
    for (int32 I=0; I<140; ++I)
    {
        Combat.Room=1+I%2;
        Combat.Seconds=50+I;
        Journey.Visit(Combat);
    }
    TestTrue(TEXT("Repeated backtracking keeps a bounded recent trail"),
        Journey.Stops.Num()==RogueProfile::StopLimit && Journey.EarlierStops==143-RogueProfile::StopLimit &&
        Journey.Stops.Last().Seconds==189 && Journey.IsValid());
    if (Journey.Stops.Num()) Journey.Stops.Last().Grid.X=MAX_int32;
    TestFalse(TEXT("Unsafe coordinates rejected before drawing or saving"),Store.Write(0,Migrated));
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
