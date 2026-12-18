#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "Kismet/GameplayStatics.h"

void FRogueStation::Serialize(FArchive& Ar)
{
    Ar << Circuit << Weapon << bFreeHeal << bPaidHeal << bCircuitSold << bWeaponSold << bRefreshed;
    const bool HasVisit=bFreeHeal || bPaidHeal || bCircuitSold || bWeaponSold || bRefreshed;
    if (Circuit < -1 || Circuit >= 18 || Weapon < -1 || Weapon >= 18 || (Weapon>=0 && Weapon%3==0) ||
        ((Circuit==INDEX_NONE)!=(Weapon==INDEX_NONE)) || (HasVisit && Circuit==INDEX_NONE))
        Ar.SetError();
}

namespace RogueDungeonSave
{
    struct FRoom
    {
        bool bVisited = false;
        bool bCleared = false;
        bool bClaimed = false;
        bool bCharted = false;
        int32 Event = INDEX_NONE;
        uint8 EventState = 0;
        uint8 Outcome = 0;
        int32 A = INDEX_NONE;
        int32 B = INDEX_NONE;

        bool HasValidEvent() const
        {
            using S = ERogueEventState;
            const S Stage = S(EventState);
            if (Outcome>3 || Stage==S::Running || Stage>S::Abandoned) return false;
            if (Event==INDEX_NONE) return Stage==S::Available && !Outcome && A<0 && B<0;
            // Outcome belongs only to a settled choice. In particular a
            // purchased but unclaimed prize cannot also contain a receipt.
            if (Stage!=S::Complete && Outcome) return false;
            if (Stage==S::Complete && (Event==1 ? Outcome!=0 : Outcome==0)) return false;
            if (Outcome==3 && Event!=0 && Event!=2 && Event!=4 && Event!=7) return false;
            if (Stage==S::Prize && Event!=2 && Event!=4 && Event!=6 && Event!=7) return false;
            if (Stage==S::Failed && Event!=2 && Event!=4 && Event!=7) return false;
            if (Stage!=S::Available && !bCleared) return false;
            // Only the forge offers a dynamic list of eligible slots after
            // payment. Other pending rewards need their exact saved pair.
            if (A<0 && B<0)
            {
                if (Stage==S::Prize) return Event==6;
                // Once the preview is committed, returning to the room
                // must never be allowed to roll a new pair from a new build.
                if (Stage==S::Available && bCleared)
                    return Event==1 || Event==5 || Event==6;
                return true;
            }
            if (A<0 || B<0 || A==B) return false;
            switch (Event)
            {
            case 0: case 4: return A/9==B/9 && A%3!=0 && B%3!=0;
            case 2: case 3: return true;
            case 7: case 8: return A>=8 && A<=11 && B>=8 && B<=11;
            default: return false;
            }
        }

        void Serialize(FArchive& Ar)
        {
            Ar << bVisited << bCleared << bClaimed << bCharted << Event << EventState << Outcome << A << B;
            if (Event < INDEX_NONE || Event >= 9 || !HasValidEvent() || A < -1 || A >= 18 || B < -1 || B >= 18 ||
                (bClaimed && !bCleared) || (bCleared && !bVisited)) Ar.SetError();
        }
    };
}

bool ARogueliteDungeon::IsCheckpointLocation(const FVector& Position) const
{
    // The camp can still exist during load. Use the restored room's actual
    // footprint, independent of world queries against the outgoing scene.
    // Capsule centres may be on a ramp, above a repaired bridge or in a jump.
    if (Position.ContainsNaN() || !Rooms.IsValidIndex(CurrentRoomId) ||
        FindRoom(Position)!=CurrentRoomId) return false;
    const FRogueliteRoom& Here = Rooms[CurrentRoomId];
    return Position.Z>Here.Center.Z && Here.bDiscovered && !Here.bRetryNeedsExit &&
        (Here.State == ERogueliteRoomState::Cleared || (IsFinalArena() && !bFinalConfirmed));
}

bool ARogueliteDungeon::IsSafeToSave() const
{
    if (!Mode || !bStarted || Mode->IsRunOver() || ActiveRoomId != INDEX_NONE ||
        TrialRoom != INDEX_NONE || bFinalConfirmed) return false;
    const auto* Player = Cast<ARoguelitePlayerCharacter>(UGameplayStatics::GetPlayerCharacter(this,0));
    return Player && !Player->IsDead() && IsCheckpointLocation(Player->GetActorLocation());
}

void ARogueliteDungeon::SerializeExpedition(FArchive& Ar)
{
    using namespace RogueDungeonSave;
    constexpr int32 LayoutVersion = 0x44474e03;
    int32 Version = LayoutVersion, Seed = RunSeed, Level = FloorNumber, Difficulty = Depth;
    int32 Current = CurrentRoomId, Wedges = GetWedgeCount();
    bool bForced = bUsedFallback, bForge = bForgeEligible, bChart = bChartNextStation;
    FRogueStation Stock = Station;
    Ar << Version << Seed << Level << Difficulty << Current << Wedges << bForced << bForge << bChart;
    Stock.Serialize(Ar);
    if (Ar.IsError() || Version != LayoutVersion || Seed != RunSeed || Level < 1 || Level > 4 ||
        Difficulty < 0 || Difficulty > 5 || Wedges < 0 || Wedges > FMath::Min(3,Level) ||
        (Level == 4 && Wedges != 3))
    {
        Ar.SetError();
        return;
    }
    int32 Count = Rooms.Num();
    Ar << Count;
    if (Ar.IsError() || (Level == 4 ? Count != 1 : (Count < 10 || Count > 12)) ||
        Current < 0 || Current >= Count)
    {
        Ar.SetError();
        return;
    }
    FRoom State[12];
    for (int32 I=0; I<Count; ++I)
    {
        FRoom& Record = State[I];
        if (Ar.IsSaving())
        {
            const FRogueliteRoom& Room = Rooms[I];
            Record.bVisited = Room.bDiscovered;
            Record.bCleared = Room.State == ERogueliteRoomState::Cleared || Room.bRewardGranted;
            Record.bClaimed = IsRewardClaimed(I);
            Record.bCharted = Room.bCharted;
            Record.Event = Room.EventId;
            Record.EventState = uint8(Room.EventState);
            Record.Outcome = Room.ResultIndex;
            Record.A = Room.Choices[0];
            Record.B = Room.Choices[1];
        }
        Record.Serialize(Ar);
    }
    if (Stock.Circuit!=INDEX_NONE && (Level==4 || !State[7].bCleared)) Ar.SetError();
    if (Ar.IsSaving() || Ar.IsError()) return;

    // Validate a complete candidate before touching the live map. No actor identity is persisted.
    TArray<FRogueliteRoom> Planned;
    bool bFallback = false;
    if (!PreviewLayout(Seed,Planned,bFallback,bForced,Level,bForge,Difficulty) || bFallback != bForced ||
        Planned.Num() != Count || !State[Current].bVisited ||
        (Level <= 3 && (!State[Current].bCleared || State[4].bClaimed != (Wedges == Level))) ||
        (Level == 4 && State[0].bCleared))
    {
        Ar.SetError();
        return;
    }
    for (int32 I=0; I<Count; ++I)
    {
        const FRoom& Record = State[I];
        const FRogueliteRoom& Room = Planned[I];
        const bool bCombat = Room.Type == ERogueliteRoomType::Combat || Room.Type == ERogueliteRoomType::Boss;
        if (Record.Event != Room.EventId || (!bCombat && Record.bClaimed) ||
            (Room.Type == ERogueliteRoomType::Boss && Record.bCleared &&
                !(State[1].bCleared && State[2].bCleared && State[3].bCleared)))
        {
            Ar.SetError();
            return;
        }
    }
    DestroyFloor();
    FloorNumber = Level;
    Depth = Difficulty;
    WedgeCount = Wedges;
    bForgeEligible = bForge;
    bChartNextStation = bChart;
    Station = Stock;
    bUsedFallback = bForced;
    Rooms = MoveTemp(Planned);
    CurrentRoomId = Current;
    for (FRogueliteRoom& Room : Rooms)
    {
        const FRoom& Record = State[Room.Id];
        Room.bDiscovered = Record.bVisited;
        Room.bCharted = Record.bCharted;
        Room.EventState = ERogueEventState(Record.EventState);
        Room.ResultIndex = Record.Outcome;
        Room.Choices[0] = Record.A;
        Room.Choices[1] = Record.B;
        if (!Record.bCleared) continue;
        Room.State = ERogueliteRoomState::Cleared;
        if (Room.Type != ERogueliteRoomType::Combat && Room.Type != ERogueliteRoomType::Boss) continue;
        Room.bRewardGranted = Room.bDeploymentComplete = true;
        Room.bRewardClaimed = Record.bClaimed;
        Room.RewardCount = 1;
        Room.PendingEnemies = 0;
        Room.WaveNumber = Room.WaveCount;
    }
    bRegionExitReady = !IsFinalArena() && IsRewardClaimed(4);
    BuildGeometry();
    for (FRogueliteRoom& Room : Rooms)
    {
        if (Room.bRewardGranted && !Room.bRewardClaimed && !SpawnReward(Room)) Ar.SetError();
        SetEventMarker(Room);
    }
    UpdateDoors(); // Reconstruct closed boss gates instantly while the dungeon is inactive.
    // A claimed wedge unlocks the physical exit. Resuming a side room must
    // not interrupt exploration by opening the first chapter's summary again.
    // A region challenge, however, ends at the claim even after a restart.
    bBossLootCollected = bRegionExitReady && RogueExpedition::Challenge(this) == EExpeditionChallenge::Region;
    bStarted = true;
    if (!ValidateLayout()) Ar.SetError();
    UE_LOG(LogTemp,Display,TEXT("DUNGEON_RESTORE seed=%d floor=%d room=%d wedges=%d valid=%d"),
        RunSeed,FloorNumber,CurrentRoomId,WedgeCount,!Ar.IsError());
}
