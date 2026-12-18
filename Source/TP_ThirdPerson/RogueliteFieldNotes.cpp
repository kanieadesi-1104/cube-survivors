#include "RogueliteFieldNotes.h"
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "Engine/World.h"

namespace RogueNotes
{
    // Three short lines fit the side of the map even at maximum map scale.
    static const FLetter Letters[] = {
        {TEXT("石牌上的炭画"),
            {TEXT("刻着「陆桥」的小牌下，"), TEXT("有人添了四条腿。"), TEXT("看起来像一只蹩脚的羊。")},
            TEXT("宁的批注    陆桥一直说那是张工作台。搬来石门那天，他还没桌子高。")},
        {TEXT("失而复得"),
            {TEXT("拓纸一揭，青苔里露出"), TEXT("半个「宁」字。石牌背面"), TEXT("还有一只更小的羊。")},
            TEXT("陆桥的批注    她小时候老跟着我。刻刀太沉，我帮她握着刀背。")},
        {TEXT("留给后来人"),
            {TEXT("门边挂着一块新石牌。"), TEXT("正面还空着，翻过来，"), TEXT("羊群里又多了一只。")},
            TEXT("宁的批注    旧名册到这里就写完了。明天我去和守卫商量，再腾出一面墙。")},
        {TEXT("上岸的船"),
            {TEXT("船舱里摆着一双小雨靴。"), TEXT("缆绳打了死结，甲板上"), TEXT("一串湿脚印朝山上去。")},
            TEXT("阿澜的批注    撤离那晚我掌舵。最后一船上有个孩子，抱着小狗不肯松手。")},
        {TEXT("闸门的刻度"),
            {TEXT("水痕比小雨靴高出半尺。"), TEXT("阀门旁贴着一张信号表。"), TEXT("三短一长，最后一船靠岸。")},
            TEXT("陆桥的批注    当时我在下游等信号。天一黑，整条水道只剩闸门上这盏灯还亮着。")},
        {TEXT("岸上的回信"),
            {TEXT("三短，一长。船灯亮起。"), TEXT("灯座的泥里一前一后，"), TEXT("印着小脚丫和狗爪子。")},
            TEXT("阿澜的批注    原来是他们替我回了信。给孩子捎上那双靴子吧。")},
        {TEXT("断口"),
            {TEXT("半枚桥扣卡在传送槽里。"), TEXT("裂缝里夹着一截红线，"), TEXT("线头系着铜铃。")},
            TEXT("宁的批注    以前人们会把铃系在桥扣上。隔着一道谷，也能听见家人过桥的脚步。")},
        {TEXT("翻模"),
            {TEXT("铸模里躺着两半桥扣。"), TEXT("旧图纸上，有人特意"), TEXT("给系铃的线留了个孔。")},
            TEXT("陆桥的批注    图纸边角有我师父的手印。他退休以后，炉子还在照着他的图纸浇铸。")},
        {TEXT("归程"),
            {TEXT("一枚新桥扣滑出铁槽。"), TEXT("红线正好能穿过去。"), TEXT("送达地写着「回响营地」。")},
            TEXT("宁的批注    听见铃声我就知道，该去桥头接你们了。")}
    };
    static_assert(UE_ARRAY_COUNT(Letters)==Count);

    const FLetter& At(int32 Id)
    {
        check(Id>=0 && Id<Count);
        return Letters[Id];
    }

    FString Hint(int32 Id)
    {
        static const TCHAR* Clue[]={TEXT("入口的路旁"),TEXT("驿站的柜台边"),TEXT("第三间主路清场后的出口旁")};
        return FString::Printf(TEXT("到%s的%s，靠近盖有印记的白纸。"),*RogueProfile::Region(Id/3+1),Clue[Id%3]);
    }
}

bool URogueliteJourney::KnowsNote(int32 Floor,int32 RoomId) const
{
    const int32 Id=RogueNotes::Index(Floor,RoomId);
    return Id>=0 && (Profile.FieldNotes & (1u<<Id))!=0;
}

void URogueliteJourney::ObserveFieldNote(const ARogueliteDungeon& Dungeon,const ARoguelitePlayerCharacter& Hero)
{
    const int32 Room=Dungeon.GetCurrentRoomId(), Floor=Dungeon.GetFloorNumber();
    const int32 Id=RogueNotes::Index(Floor,Room);
    if (Id<0 || bReadOnly || KnowsNote(Floor,Room) || Dungeon.GetActiveRoomId()!=INDEX_NONE ||
        !Dungeon.GetRooms().IsValidIndex(Room) || (Room==3 && Dungeon.GetRooms()[Room].State!=ERogueliteRoomState::Cleared)) return;
    FVector Letter=FVector::ZeroVector;
    if (!Dungeon.GetStoryAnchor(Room,Letter) || FVector::DistSquared2D(Hero.GetActorLocation(),Letter)>610.*610.) return;

    Profile.FieldNotes |= uint16(1u<<Id);
    bDirty=true; // The normal save scheduler owns snapshots, including the current position.
    const auto* PC=Cast<ARoguelitePlayerController>(Hero.GetController());
    const FString Key=PC?PC->Binding(ESurveyAction::Map):FString();
    Discovery=FString::Printf(TEXT("沿途手记   ·   %s     %s 查看地图"),RogueNotes::At(Id).Title,*Key);
    DiscoveryUntil=GetWorld()->GetTimeSeconds()+4;
    UE_LOG(LogTemp,Display,TEXT("FIELD_NOTE floor=%d room=%d collected=%d mask=%d"),Floor,Room,Id,int32(Profile.FieldNotes));
}
