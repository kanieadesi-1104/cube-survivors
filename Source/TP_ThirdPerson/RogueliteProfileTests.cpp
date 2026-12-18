#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteProfile.h"
#include "RogueliteFieldNotes.h"
#include "HAL/FileManager.h"
#include "Misc/AutomationTest.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryWriter.h"
#include "Serialization/MemoryReader.h"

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
    TestTrue(TEXT("Current schema reopens the ordered trip, with one stop per visit and the v1 bank intact"),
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueTideTrackingTest, "Roguelite.Expedition.Saves.TideTracking",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueTideTrackingTest::RunTest(const FString&)
{
    const FString Dir=FPaths::ProjectSavedDir()/TEXT("Validation/SaveIO")/FGuid::NewGuid().ToString();
    FRogueProfileStore Store(Dir);
    FExpeditionProfile Profile;
    auto& R=Profile.Saved.Record;
    R.Id=FGuid::NewGuid();
    R.Floor=2;
    R.Setup.Role=1;
    Profile.Saved.Player={3,4};
    Profile.Saved.Dungeon={1,2};
    for (const auto Route : {ERogueRoute::Sweep,ERogueRoute::Stab,ERogueRoute::Precision,ERogueRoute::Skirmish})
    {
        const int32 Goal=RogueProfile::TideGoal(Route);
        FExpeditionSetup S;
        S.Role=Route==ERogueRoute::Precision || Route==ERogueRoute::Skirmish;
        TestTrue(TEXT("Campaign supports both goals for its own profession"),S.CanTrack(Goal));
        S.Role^=1;
        TestFalse(TEXT("Other role cannot select this objective"),S.CanTrack(Goal));
        S.Role^=1;
        S.Challenge=EExpeditionChallenge::Timed;
        TestFalse(TEXT("First region time trial never offers a second region objective"),S.CanTrack(Goal));
        S.Challenge=EExpeditionChallenge::Region;
        for (int32 I=1; I<=3; ++I)
        {
            S.Region=I;
            TestEqual(TEXT("Regional run actually visits the required region"),S.CanTrack(Goal),I==2);
        }
    }
    TestFalse(TEXT("Unselected route has no recommendation"),R.Setup.CanTrack(RogueProfile::TideGoal(ERogueRoute::None)));
    FExpeditionSetup JourneySetup;
    JourneySetup.Goal=13;
    JourneySetup.SelectRole(1);
    TestEqual(TEXT("Switching profession clears an incompatible tide goal"),JourneySetup.Goal,0);
    JourneySetup.Goal=11;
    JourneySetup.SelectRole(0);
    TestEqual(TEXT("Shared objectives survive a role switch"),JourneySetup.Goal,11);
    FSurveyStop Start;
    Start.Floor=2;
    Start.Name=TEXT("堤岸入口");
    R.Visit(Start);
    R.Setup.Goal=5;
    R.bGoalMet=true;
    TArray<uint8> Data;
    FMemoryWriter Old(Data,true);
    Profile.Serialize(Old,2);
    FExpeditionProfile FromOld;
    FromOld.Saved.Record.TideProgress=2;
    FMemoryReader Load(Data,true);
    FromOld.Serialize(Load,2);
    TestTrue(TEXT("A v2 record keeps its goal and route, without invented tide progress"),
        !Load.IsError() && Load.AtEnd() && FromOld.IsValid() && FromOld.Saved.Record.bGoalMet &&
        FromOld.Saved.Record.Setup.Goal==5 && FromOld.Saved.Record.TideProgress==0 &&
        FromOld.Saved.Record.Stops.Num()==1 && FromOld.Saved.Record.Id==R.Id);

    R.Setup.Goal=RogueProfile::TideGoal(ERogueRoute::Precision);
    Profile.Setup=R.Setup;
    R.bGoalMet=false;
    TestFalse(TEXT("Doing the action too early cannot bank progress"),R.CountTideUse(1,ERogueRoute::Precision));
    TestFalse(TEXT("The other route does not count"),R.CountTideUse(2,ERogueRoute::Skirmish));
    TestTrue(TEXT("Uses in two separate rooms stack"),
        R.CountTideUse(2,ERogueRoute::Precision) && !R.bGoalMet && R.TideProgress==1);
    R.Room=3;
    TestTrue(TEXT("Still one enhanced reload to go"),R.CountTideUse(2,ERogueRoute::Precision) && !R.bGoalMet && R.TideProgress==2);
    FExpeditionProfile Restored;
    TestTrue(TEXT("Safe point preserves partial progress"),Store.Write(0,Profile) &&
        Store.Read(0,Restored)==FRogueProfileStore::ELoad::Ready && Restored.Saved.Record.TideProgress==2);
    auto& Next=Restored.Saved.Record;
    TestTrue(TEXT("Three uses complete the goal once without financial rewards"),
        Next.CountTideUse(2,ERogueRoute::Precision) && Next.bGoalMet &&
        !Next.CountTideUse(2,ERogueRoute::Precision) && Next.TideProgress==3 &&
        Next.Earned==0 && Restored.Points==0 && Store.Write(0,Restored));
    Restored.History.Add(Next);
    Restored.History[0].TideProgress=1;
    TestFalse(TEXT("Invalid completion state never overwrites the last good snapshot"),Store.Write(0,Restored));
    TestTrue(TEXT("Previous valid progress is readable"),
        Store.Read(0,Profile)==FRogueProfileStore::ELoad::Ready && Profile.Saved.Record.bGoalMet &&
        Profile.Saved.Record.Details().Contains(TEXT("精准强化换弹")));
    IFileManager::Get().DeleteDirectory(*Dir,false,true);
    return !HasAnyErrors();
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueFieldNoteTest, "Roguelite.Expedition.Saves.FieldNotes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueFieldNoteTest::RunTest(const FString&)
{
    using ELoad=FRogueProfileStore::ELoad;
    const FString Dir=FPaths::ProjectSavedDir() / TEXT("Validation/SaveIO") / FGuid::NewGuid().ToString();
    FRogueProfileStore Store(Dir);
    FExpeditionProfile Profile,Reopened;
    TSet<FString> Titles;
    for (int32 Floor=1;Floor<=3;++Floor)
    {
        for (int32 Room:{0,7,3})
        {
            const int32 Index=RogueNotes::Index(Floor,Room);
            if (!TestTrue(TEXT("Known landmark"),Index>=0 && Index<RogueNotes::Count)) return false;
            const auto& Letter=RogueNotes::At(Index);
            Titles.Add(FString(Letter.Title));
            for (const auto& Line:Letter.Lines)
                TestTrue(TEXT("A complete map line fits in the short card"),FCString::Strlen(Line)>1 && FCString::Strlen(Line)<=14);
            TestTrue(TEXT("A companion adds context in the archive"),FCString::Strlen(Letter.Postscript)>14);
            Profile.FieldNotes|=uint16(1u<<Index);
        }
        TestEqual(TEXT("No note on unmarked branches"),RogueNotes::Index(Floor,8),INDEX_NONE);
    }
    TestEqual(TEXT("Distinct titles"),Titles.Num(),9);
    TestEqual(TEXT("The final arena has no region notes"),RogueNotes::Index(4,0),INDEX_NONE);
    TestTrue(TEXT("Full notebook survives across storage generations"),
        Profile.FieldNotes==511 && Store.Write(0,Profile) && Store.Read(0,Reopened)==ELoad::Ready &&
        Reopened.FieldNotes==511 && !Reopened.Stories && !Reopened.Points);
    TestTrue(TEXT("Empty slot has no borrowed discoveries"),Store.Read(2,Reopened)==ELoad::Empty && !Reopened.FieldNotes);
    TArray<uint8> Bytes;
    FMemoryWriter Prior(Bytes,true);
    Profile.Serialize(Prior,3);
    Reopened.FieldNotes=511;
    FMemoryReader Reader(Bytes,true);
    Reopened.Serialize(Reader,3);
    TestTrue(TEXT("V3 discards stale note bits, without appending to its record"),Reader.AtEnd() &&
        !Reader.IsError() && !Reopened.FieldNotes && Reopened.IsValid());
    Reopened.FieldNotes=512;
    TestFalse(TEXT("Unknown bits cannot be saved"),Store.Write(1,Reopened));
    IFileManager::Get().DeleteDirectory(*Dir,false,true);
    return true;
}
#endif
