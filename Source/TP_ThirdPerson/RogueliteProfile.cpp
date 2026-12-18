#include "RogueliteProfile.h"
#include "HAL/FileManager.h"
#include "Misc/Crc.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/MemoryReader.h"
#include "Serialization/MemoryWriter.h"

namespace RogueProfile
{
    // Indexed by family and form, independent of the order in the workshop.
    int32 BlueprintGroup(int32 Family, int32 Variant)
    {
        constexpr int32 Groups[6][2] = {{1,3},{1,2},{2,3},{1,2},{1,3},{2,3}};
        return Family >= 0 && Family < 6 && Variant > 0 && Variant <= 2 ? Groups[Family][Variant - 1] : 0;
    }
    int32 BlueprintBit(int32 Family, int32 Variant)
    {
        return BlueprintGroup(Family, Variant) ? 1 << (Family * 2 + Variant - 1) : 0;
    }
    FString DisplayTime(int64 UtcTicks)
    {
        if (UtcTicks <= 0 || UtcTicks > FDateTime::MaxValue().GetTicks()) return TEXT("尚未出发");
        const auto Local = FDateTime(UtcTicks) + (FDateTime::Now() - FDateTime::UtcNow());
        return Local.ToString(TEXT("%m/%d  %H:%M"));
    }
    FString Duration(float Seconds)
    {
        const int32 T = FMath::FloorToInt(FMath::Clamp(Seconds, 0.f, 9999999.f));
        return FString::Printf(TEXT("%02d:%02d"), T/60, T%60);
    }
    FString Region(int32 Floor)
    {
        static const TCHAR* Names[] = {TEXT("回响营地"), TEXT("石门遗迹"), TEXT("潮汐回廊"), TEXT("赤铁熔炉"), TEXT("界轴中庭")};
        return Names[FMath::Clamp(Floor, 0, 4)];
    }
    FString ChallengeName(EExpeditionChallenge Kind)
    {
        static const TCHAR* Labels[] = { TEXT("定界之旅"), TEXT("固定构筑试炼"), TEXT("地区连战"), TEXT("计时勘探") };
        return Labels[FMath::Clamp(int32(Kind), 0, 3)];
    }
    FString RuleText(int32 Depth)
    {
        static const TCHAR* RulesText[] = {
            TEXT("标准战役 · 从石门遗迹出发，取回三枚定界楔。"),
            TEXT("散兵 · 增援分散至房间两翼"),
            TEXT("护卫 · 各区精英支路增加护卫"),
            TEXT("限水 · 驿站免费治疗减少 1 点"),
            TEXT("回震 · 首领追加一次独立预警的攻击"),
            TEXT("短隙 · 楔台首次交互的保护时间缩短")
        };
        FString Result;
        for (int32 I=Depth > 0 ? 1 : 0; I<=FMath::Min(5, Depth); ++I)
        {
            if (!Result.IsEmpty()) Result += TEXT("\n");
            Result += RulesText[I];
        }
        return Result;
    }
    FString TrialText(int32 Index)
    {
        static const TCHAR* TrialNames[] = {
            TEXT("行云 · 同一房间三次长刃横扫命中多人"),
            TEXT("连星 · 同一房间四次完成短刃连刺"),
            TEXT("镜面 · 同一房间斩落三枚来弹"),
            TEXT("准绳 · 同一房间三次手瞄强化换弹"),
            TEXT("疾风 · 同一房间三次近距游击转移"),
            TEXT("折光 · 同一房间三次跨目标打击")
        };
        return TrialNames[FMath::Clamp(Index, 0, 5)];
    }
    FString PointName(int32 Id)
    {
        static const TCHAR* Names[] = {TEXT("失落武器架"),TEXT("断桥机关"),TEXT("迷途记录员"),TEXT("闸门分流"),TEXT("沉箱打捞"),
            TEXT("旧船航图"),TEXT("过载锻台"),TEXT("冷却阀"),TEXT("最后一班工匠")};
        return Id >= 0 && Id < UE_ARRAY_COUNT(Names) ? FString(Names[Id]) : FString(TEXT("未知地点"));
    }

    template<class T, typename SerializeElement>
    void List(FArchive& Ar, TArray<T>& Values, int32 MaxCount, SerializeElement Element)
    {
        if (Ar.IsError()) return;
        int32 Count = Values.Num();
        Ar << Count;
        if (Ar.IsError() || Count < 0 || Count > MaxCount) { Ar.SetError(); return; }
        if (Ar.IsLoading()) Values.SetNum(Count);
        for (T& Value : Values)
        {
            Element(Ar, Value);
            if (Ar.IsError()) break;
        }
    }
    void Bytes(FArchive& Ar, TArray<uint8>& Values)
    {
        int32 Count = Values.Num();
        Ar << Count;
        if (Ar.IsError() || Count < 0 || Count > MaxPayload/4 || (Ar.IsLoading() && Count > Ar.TotalSize() - Ar.Tell()))
        { Ar.SetError(); return; }
        if (Ar.IsLoading()) Values.SetNumUninitialized(Count);
        if (Count > 0) Ar.Serialize(Values.GetData(), Count);
    }

    // Bounds on strings are independent of the limits on arrays and the whole file.
    class FReader : public FMemoryReader
    {
    public:
        explicit FReader(const TArray<uint8>& BytesIn) : FMemoryReader(BytesIn, true) { ArMaxSerializeSize = 65536; }
    };
    constexpr uint32 Magic = 0x46534345;
    constexpr int32 Schema = 1;
    enum class EBank { Empty, Broken, Good, Newer };
    struct FBank
    {
        FExpeditionProfile Data;
        int64 Generation = 0;
        EBank State = EBank::Empty;
        bool bLostRun = false;
        explicit FBank(const FString& Path, int32 Slot)
        {
            const int64 Length = IFileManager::Get().FileSize(*Path);
            if (Length < 0) return;
            State = EBank::Broken;
            if (Length < 24 || Length > MaxPayload) return;
            TArray<uint8> Buffer;
            if (!FFileHelper::LoadFileToArray(Buffer, *Path) || Buffer.Num() != Length) return;
            FReader Ar(Buffer);
            uint32 StoredCrc = 0, FileMagic = 0;
            int32 Version = 0, FileSlot = INDEX_NONE;
            Ar << StoredCrc;
            if (StoredCrc != FCrc::MemCrc32(Buffer.GetData() + 4, Buffer.Num()-4)) return;
            Ar << FileMagic << Version << FileSlot << Generation;
            if (Ar.IsError() || FileMagic != Magic || FileSlot != Slot || Generation < 1 || Generation >= MAX_int64) return;
            if (Version > Schema) { State = EBank::Newer; return; }
            if (Version != Schema) return;
            Data.Serialize(Ar);
            if (Ar.IsError() || !Ar.AtEnd()) return;
            if (Data.Saved.Exists() && Data.Saved.Record.Rules != Rules)
            {
                Data.Saved = {};
                bLostRun = true;
            }
            if (Data.IsValid()) State = EBank::Good;
        }
    };
}

void FExpeditionSetup::Serialize(FArchive& Ar)
{
    for (int32 I=0; I<2; ++I) Ar << Weapon[I] << Form[I] << Skill[I] << Outfit[I];
    uint8 Kind = uint8(Challenge);
    Ar << Role << Depth << Region << Goal << Kind;
    Challenge = EExpeditionChallenge(Kind);
}

bool FExpeditionSetup::IsValid() const
{
    for (int32 I=0; I<2; ++I)
        if (Weapon[I] < I*3 || Weapon[I] >= I*3+3 || Form[I] < 0 || Form[I] > 2 || Skill[I] < 0 ||
            Skill[I] > 1 || Outfit[I] < 0 || Outfit[I] > 3) return false;
    return Role >= 0 && Role <= 1 && Depth >= 0 && Depth <= 5 && Region >= 1 && Region <= 3 &&
        Goal >= 0 && Goal <= 12 && uint8(Challenge) <= uint8(EExpeditionChallenge::Timed);
}

bool FExpeditionRecord::Credit(int32 EventId, int32 Points)
{
    if (!Id.IsValid() || EventId < 0 || Points < 0 || Ledger.Contains(EventId) || Ledger.Num() >= 128) return false;
    Ledger.Add(EventId);
    Earned += Points;
    return true;
}

void FExpeditionRecord::Serialize(FArchive& Ar)
{
    Ar << Id;
    Setup.Serialize(Ar);
    Ar << Seed << Rules << Floor << Room << Kills << Earned << Retries << Level << GoldIn << GoldOut << Triggers << Flags;
    Ar << Seconds << Time << Outcome << Build << Reason << Equipment;
    RogueProfile::List(Ar, Acquired, 96, [](FArchive& Stream, FString& S) { Stream << S; });
    RogueProfile::List(Ar, Ledger, 128, [](FArchive& Stream, int32& I) { Stream << I; });
}

bool FExpeditionRecord::IsValid() const
{
    return Setup.IsValid() && Floor >= 1 && Floor <= 4 && Room >= -1 && Room < 32 && Kills >= 0 &&
        FMath::IsFinite(Seconds) && Seconds >= 0 && Time >= 0 && Time <= FDateTime::MaxValue().GetTicks() &&
        Earned >= 0 && Level >= 1 && Level <= 10 && GoldIn >= 0 && GoldOut >= 0 && Retries >= 0 && Rules > 0;
}

FString FExpeditionRecord::Summary() const
{
    return FString::Printf(TEXT("%s  ·  %s  ·  %s  ·  %s"), Setup.Role ? TEXT("枪手") : TEXT("剑士"),
        *RogueProfile::Region(Floor), *RogueProfile::Duration(Seconds), Outcome.IsEmpty() ? TEXT("冒险中") : *Outcome);
}

FString FExpeditionRecord::Details() const
{
    FString Result = FString::Printf(TEXT("%s    %s\n%s  ·  深层 %d  ·  种子 %d  ·  重试 %d  ·  规则 %d\n等级 %d  ·  击败 %d  ·  路线触发 %d  ·  勘测 +%d\n收入 %d 金  ·  花费 %d 金  ·  %s%s%s\n%s"),
        *Summary(), *RogueProfile::DisplayTime(Time), *RogueProfile::ChallengeName(Setup.Challenge), Setup.Depth, Seed, Retries, Rules, Level, Kills, Triggers, Earned,
        GoldIn, GoldOut, Flags ? TEXT("辅助") : TEXT("标准"), Flags & 1 ? TEXT("  减伤") : TEXT(""), Flags & 2 ? TEXT("  延长预警") : TEXT(""),
        *(Build.IsEmpty()?Equipment:Build));
    if (!Reason.IsEmpty()) Result += TEXT("\n") + Reason;
    if (Acquired.Num()) Result += TEXT("\n\n获得顺序\n") + FString::Join(Acquired, TEXT("  ›  "));
    return Result;
}

void FExpeditionSnapshot::Serialize(FArchive& Ar)
{
    Record.Serialize(Ar);
    Ar << Location << Facing << Camera << Dropped;
    RogueProfile::Bytes(Ar, Player);
    RogueProfile::Bytes(Ar, Dungeon);
}

bool FExpeditionSnapshot::IsValid() const
{
    if (!Exists()) return Player.IsEmpty() && Dungeon.IsEmpty();
    return Record.IsValid() && !Player.IsEmpty() && !Dungeon.IsEmpty() && !Location.ContainsNaN() &&
        Location.GetAbsMax() < 5000000 && !Facing.ContainsNaN() && !Camera.ContainsNaN() && Dropped >= 0;
}

bool FExpeditionProfile::Owns(int32 Family, int32 Variant) const
{
    if (Family < 0 || Family >= 6) return false;
    return Variant == 0 || (Blueprints & RogueProfile::BlueprintBit(Family, Variant)) != 0;
}

bool FExpeditionProfile::CanBuy(int32 Family, int32 Variant) const
{
    const int32 Group = RogueProfile::BlueprintGroup(Family, Variant);
    return Group > 0 && !Owns(Family, Variant) && (Stories & (1u << (Group-1))) && Points >= 60 * Group;
}

bool FExpeditionProfile::Buy(int32 Family, int32 Variant)
{
    if (!CanBuy(Family, Variant)) return false;
    Points -= 60 * RogueProfile::BlueprintGroup(Family, Variant);
    Blueprints |= RogueProfile::BlueprintBit(Family, Variant);
    return true;
}

int32 FExpeditionProfile::UnlockRegion(int32 Floor, int32 Role)
{
    if (Floor < 1 || Floor > 3 || Role < 0 || Role > 1) return INDEX_NONE;
    if (Floor == 1) Graduates |= 1u << Role;
    if (Stories & (1u << (Floor - 1))) return INDEX_NONE;
    Stories |= 1u << (Floor - 1);
    for (int32 I = 0; I < 6; ++I)
    {
        const int32 Family = (I + Role * 3) % 6;
        for (int32 Form = 1; Form <= 2; ++Form)
            if (RogueProfile::BlueprintGroup(Family, Form) == Floor && !Owns(Family, Form))
            {
                Blueprints |= RogueProfile::BlueprintBit(Family, Form);
                return Family * 3 + Form;
            }
    }
    return INDEX_NONE;
}

bool FExpeditionProfile::IsValid() const
{
    if (!Saved.IsValid() || !Setup.IsValid() || Points < 0 || Rooms < 0 || Wins < 0 || MaxDepth < 0 || MaxDepth > 5 ||
        CompletedDepth < 0 || CompletedDepth > MaxDepth || Setup.Depth > MaxDepth ||
        History.Num() > RogueProfile::HistoryLimit || Favorites.Num() > RogueProfile::CollectionLimit) return false;
    for (const auto& Row : History) if (!Row.Id.IsValid() || !Row.IsValid()) return false;
    for (const auto& Row : Favorites) if (!Row.Id.IsValid() || !Row.IsValid()) return false;
    return true;
}

void FExpeditionProfile::Serialize(FArchive& Ar)
{
    Setup.Serialize(Ar);
    Ar << Points << Rooms << Wins << MaxDepth << CompletedDepth << Stories << Enemies << Blueprints << Circuits << Relics << Trials << Graduates;
    for (int32 I=0; I<2; ++I) Ar << Lessons[I] << LessonSeen[I] << LessonRepeated[I];
    for (FString& E : Events) Ar << E;
    Ar << Modified << bIntroduced << bRepaired;
    const auto RecordIO = [](FArchive& Stream, FExpeditionRecord& Record) { Record.Serialize(Stream); };
    RogueProfile::List(Ar, History, RogueProfile::HistoryLimit, RecordIO);
    RogueProfile::List(Ar, Favorites, RogueProfile::CollectionLimit, RecordIO);
    Saved.Serialize(Ar);
}

FRogueProfileStore::FRogueProfileStore(FString Base)
    : Folder(Base.IsEmpty() ? FPaths::ProjectSavedDir() / TEXT("SaveGames/Survey") : MoveTemp(Base)) {}

FString FRogueProfileStore::Bank(int32 Slot, int32 Copy) const
{
    return Folder / FString::Printf(TEXT("Slot%d-%c.sav"), Slot+1, Copy ? 'B' : 'A');
}

FRogueProfileStore::ELoad FRogueProfileStore::Read(int32 Slot, FExpeditionProfile& Out) const
{
    using namespace RogueProfile;
    Out = {};
    if (Slot < 0 || Slot >= Slots) return ELoad::Damaged;
    const FBank A(Bank(Slot,0),Slot), B(Bank(Slot,1),Slot);
    if (A.State == EBank::Newer || B.State == EBank::Newer) return ELoad::Incompatible;
    if (A.State == EBank::Empty && B.State == EBank::Empty) return ELoad::Empty;
    if (A.State != EBank::Good && B.State != EBank::Good) return ELoad::Damaged;
    const auto& Best = A.State == EBank::Good && (B.State != EBank::Good || A.Generation >= B.Generation) ? A : B;
    Out = Best.Data;
    if (Best.bLostRun) return ELoad::LostRun;
    return A.State == EBank::Broken || B.State == EBank::Broken ? ELoad::Recovered : ELoad::Ready;
}

bool FRogueProfileStore::Write(int32 Slot, const FExpeditionProfile& Profile) const
{
    using namespace RogueProfile;
    if (Slot < 0 || Slot >= Slots || !Profile.IsValid()) return false;
    IFileManager& Files = IFileManager::Get();
    if (!Files.MakeDirectory(*Folder, true)) return false;
    const FBank A(Bank(Slot,0),Slot), B(Bank(Slot,1),Slot);
    if (A.State == EBank::Newer || B.State == EBank::Newer) return false;
    const bool KeepA = A.State == EBank::Good && (B.State != EBank::Good || A.Generation >= B.Generation);
    const FString Destination = Bank(Slot, KeepA ? 1 : 0);
    int64 Generation = 1 + FMath::Max(A.State==EBank::Good ? A.Generation : int64(0), B.State==EBank::Good ? B.Generation : int64(0));
    FExpeditionProfile Next = Profile;
    Next.Modified = FDateTime::UtcNow().GetTicks();
    TArray<uint8> Buffer;
    FMemoryWriter Ar(Buffer, true);
    uint32 Crc = 0, FileMagic = Magic;
    int32 Version = Schema;
    Ar << Crc << FileMagic << Version << Slot << Generation;
    Next.Serialize(Ar);
    if (Ar.IsError() || Buffer.Num() > MaxPayload) return false;
    Crc = FCrc::MemCrc32(Buffer.GetData() + 4, Buffer.Num()-4);
    Ar.Seek(0);
    Ar << Crc;

    const FString Temp = Destination + TEXT(".new");
    if (!FFileHelper::SaveArrayToFile(Buffer,*Temp)) return false;
    const FBank Check(Temp,Slot);
    if (Check.State != EBank::Good || Check.Generation != Generation) return false;
    return Files.Move(*Destination,*Temp,true,false,false,true);
}
