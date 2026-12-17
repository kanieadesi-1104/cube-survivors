#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteExpedition.h"
#include "RoguelitePresentation.h"
#include "RogueliteHostileProjectile.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"

bool ARogueliteDungeon::SpawnEscortPair(ARogueliteEnemy* Caller)
{
    using E = ERogueliteEnemyType;
    if (!IsValid(Caller) || !IsEnemyActiveForPlayer(Caller) || !Caller->CanSummonEscorts() ||
        !Rooms.IsValidIndex(ActiveRoomId) || EscortFirstIndex != INDEX_NONE) return false;
    FRogueliteRoom& Room = Rooms[ActiveRoomId];
    if (Room.PendingEnemies != 0 || Room.State != ERogueliteRoomState::Combat) return false;
    EscortCaller = Caller;
    EscortPhase = Caller->GetBossPhase();
    EscortFirstIndex = Room.NextSpawnIndex;
    // The regular deployment queue supplies the same warning, occupancy tests and spawn protection.
    Room.EnemyTypes.Add(uint8(E::Grunt));
    Room.EnemyTypes.Add(uint8(Caller->GetEnemyType() == E::DeepLantern ? E::WaterAmbusher : E::Runner));
    Room.EnemyCount += 2;
    Room.PendingEnemies = 2;
    Room.bDeploymentComplete = false;
    return true;
}

void ARogueliteDungeon::CancelInvalidEscorts(FRogueliteRoom& Room)
{
    if (EscortFirstIndex == INDEX_NONE) return;
    const ARogueliteEnemy* Caller = EscortCaller.Get();
    if (Room.PendingEnemies > 0)
    {
        if (Caller && Caller->IsAlive() && Caller->GetBossPhase() == EscortPhase && Caller->CanSummonEscorts()) return;
        Room.EnemyTypes.SetNum(Room.NextSpawnIndex);
        Room.EnemyCount = Room.NextSpawnIndex;
        Room.PendingEnemies = 0;
        Room.AnnouncedSpawns.Reset();
        Room.bDeploymentComplete = true;
    }
    EscortFirstIndex = EscortPhase = INDEX_NONE;
    EscortCaller.Reset();
}

void ARogueliteDungeon::ResetHazards()
{
    for (auto& Mark : Warnings) if (Mark.IsValid()) Mark->Destroy();
    Warnings.Reset();
    for (TActorIterator<ARogueliteHostileProjectile> Bolt(GetWorld()); Bolt; ++Bolt) Bolt->Destroy();
    EscortFirstIndex = EscortPhase = INDEX_NONE;
    EscortCaller.Reset();
    bHazardArmed = false;
    HazardClock = 2.f;
    HazardIndex = 0;
}

void ARogueliteDungeon::TickHazards(FRogueliteRoom& Room, ARoguelitePlayerCharacter& Player, float DeltaSeconds)
{
    HazardClock -= DeltaSeconds;
    if (HazardClock > 0) return;
    const bool bValve = Room.EventId == 7;
    const FVector Relative = Player.GetActorLocation()-Room.Center;
    if (!bHazardArmed)
    {
        Warnings.RemoveAll([](const TWeakObjectPtr<AActor>& A) { return !A.IsValid(); });
        const float Duration = (bValve ? 1.1f : 1.3f)*FMath::Max(1.f,RogueExpedition::WarningScale(this));
        bHazardArmed = true;
        HazardClock = Duration;
        if (FloorNumber == 1)
        {
            HazardPoint = Room.Center + FVector(FMath::Clamp(Relative.X,-1410.,1410.),FMath::Clamp(Relative.Y,-1410.,1410.),8);
            HazardRadius = 300;
            HazardSpan = 0;
            Warnings.Add(ARoguelitePresentation::Telegraph(GetWorld(),HazardPoint,FVector::ForwardVector, HazardRadius,180,Duration));
        }
        else
        {
            // The four valve jets alternate opposing halves. The centre and the flanks
            // exchange roles, leaving a connected safe arc for either movement speed.
            const int32 Face = (HazardIndex + Room.Id) % 4;
            HazardAxis = FRotator(0,90.*Face,0).Vector();
            const FVector Across(-HazardAxis.Y,HazardAxis.X,0);
            HazardRadius = bValve ? 630.f : FloorNumber == 2 ? 283.f : 185.f;
            const double Side = bValve ? -450. : FMath::Clamp(FVector::DotProduct(Relative,Across),-340.,340.);
            HazardSpan = (Face%2 == 0 ? Room.HalfExtent.X : Room.HalfExtent.Y) - HazardRadius - 52;
            HazardPoint = Room.Center + Across*Side - HazardAxis*HazardSpan + FVector(0,0,12);
            Warnings.Add(ARoguelitePresentation::ChargeLane(GetWorld(),HazardPoint,HazardAxis,2*HazardSpan,
                HazardRadius,2*HazardSpan + HazardRadius,Duration));
            if (FloorNumber == 2)
                for (float D : {0.f,.4f,.8f})
                    Warnings.Add(ARoguelitePresentation::Telegraph(GetWorld(),HazardPoint+HazardAxis*(2*D*HazardSpan),
                        HazardAxis,154,26,Duration));
        }
        RogueExpedition::Sound(this,TEXT("Warning"),HazardPoint);
        return;
    }
    bHazardArmed = false;
    ++HazardIndex;
    HazardClock = bValve ? .85f : 4.f;
    const FVector Nearest = FMath::ClosestPointOnSegment(Player.GetActorLocation(),HazardPoint,
        HazardPoint+HazardAxis*(2*HazardSpan));
    const FLinearColor Tint = FloorNumber == 2 ? FLinearColor(.04f,.70f,.95f) : FLinearColor(1,.31f,.05f);
    if (FloorNumber == 1)
    {
        ARoguelitePresentation::Impact(GetWorld(),HazardPoint,FVector::UpVector,true);
        ARoguelitePresentation::Pulse(GetWorld(),HazardPoint,HazardRadius,Tint);
        // Leave gaps if a pawn is still inside the strike area. Never spawn
        // blocking geometry on top of the hero or a recovering enemy.
        for (int32 X : {-1,1}) for (int32 Y : {-1,1})
        {
            const FVector Size(132,132,X==Y ? 127 : 88);
            const FVector Where = HazardPoint+FVector(X*93,Y*93,Size.Z*.5-8);
            if (GetWorld()->OverlapAnyTestByObjectType(Where,FQuat::Identity,FCollisionObjectQueryParams(ECC_Pawn),
                FCollisionShape::MakeBox(Size*.5+FVector(15)))) continue;
            if (AActor* Rubble = MakeBox(Where,Size,0,X==Y ? FLinearColor(.35f,.28f,.20f) : FLinearColor(.43f,.36f,.25f)))
            {
                Rubble->SetLifeSpan(2.3f);
                Warnings.Add(Rubble);
            }
        }
    }
    else for (int32 I=0; I<=6; ++I)
    {
        const FVector Jet = HazardPoint + HazardAxis*(HazardSpan*I/3.);
        ARoguelitePresentation::Pulse(GetWorld(),Jet,HazardRadius,Tint,.3f);
        ARoguelitePresentation::Impact(GetWorld(),Jet,FVector::UpVector);
    }
    if (Relative.Z > 210 || FVector::DistSquared2D(Nearest,Player.GetActorLocation()) > FMath::Square(HazardRadius)) return;
    if (FloorNumber == 2)
    {
        if (!Player.IsDashing()) Player.LaunchCharacter(HazardAxis*820 + FVector(0,0,95),true,true);
        return;
    }
    RogueExpedition::Threat(this,HazardPoint,FloorNumber == 1 ? TEXT("坍塌石门") : TEXT("熔炉喷口"),
        FloorNumber == 1 ? TEXT("落石") : TEXT("喷气"));
    Player.ReceiveEnemyHit(2.f);
}
