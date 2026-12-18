#pragma once

#include "CoreMinimal.h"

class AActor;
struct FRogueliteRoom;

namespace RogueRegionArt
{
    // Scene dressing in centimetres. The dungeon publishes these through its
    // shared voxel material. None of the pieces participate in collision.
    struct FBlock
    {
        FVector Where;
        FVector Size;
        FRotator Facing;
        FColor Tint;
        float Glow = 0.f;
    };

    // Positive X points out of the room. Y follows the wall. Localising
    // the brush keeps portal clearance independent of the map's rotation.
    struct FBrush
    {
        TArray<FBlock>& Parts;
        FVector Origin;
        FRotator Turn{FRotator::ZeroRotator};

        void Put(double X,double Y,double Z,double W,double D,double H,FColor Color,
            double Roll=0,double Yaw=0,float Light=0) const
        {
            Parts.Add(FBlock{Origin+Turn.RotateVector(FVector(X,Y,Z)),FVector(W,D,H),
                FRotator(0,Turn.Yaw+Yaw,Roll),Color,Light});
        }
        void Bar(FVector From,FVector To,double Depth,double Width,FColor Color) const
        {
            const FVector Axis = Turn.RotateVector(To-From);
            Parts.Add(FBlock{Origin+Turn.RotateVector((From+To)*.5),FVector(Axis.Size(),Depth,Width),
                Axis.Rotation(),Color});
        }
        void Arch(double X,double Y,double Z,double Radius,int32 Count,int32 Pieces,FColor Tint,
            double Depth,double Width) const
        {
            for (int32 I=0;I<Pieces;++I)
            {
                const double Angle = (I+.5)*2.*PI/Count;
                Put(X,Y+Radius*FMath::Cos(Angle),Z+Radius*FMath::Sin(Angle),Depth,
                    Width,2.05*Radius*FMath::Tan(PI/Count),Tint,-FMath::RadiansToDegrees(Angle));
            }
        }
    };

    // Shared service silhouettes remain visible even on Low. Their single
    // non-colliding batch never participates in pickup or capsule queries.
    void ServiceProps(const FRogueliteRoom& Site,int32 Floor,bool bGunner,TArray<FBlock>& Parts);

    struct FStorySite
    {
        FVector Base = FVector::ZeroVector;
        FRotator Facing = FRotator::ZeroRotator;
        // The seal belongs at the roadside corner. From the centre lane it
        // must not project over the inscription, gauge or central clasp.
        FVector Letter() const { return Base+Facing.RotateVector(FVector(-49,118,126)); }
    };
    bool StorySite(const TArray<FRogueliteRoom>& Rooms,int32 Floor,int32 RoomId,FStorySite& OutSite);
    void StoryProps(const FStorySite& Site,int32 Floor,int32 RoomId,TArray<FBlock>& Parts,TArray<FBlock>& Lens);
    float SignalPulse(float Time);

    // Floor inlays use local positions, from the room centre to one gate.
    // The same path is checked against the live playable capsule in surveys.
    // A live approach starts at the player and ends just inside the door,
    // so a lateral approach can line up with the narrow opening.
    TArray<FVector> GateTrail(const FRogueliteRoom& Site,int32 Floor,const FVector& Outward,
        const FVector* Approach=nullptr);
    // Ground approach to a combat-room centre, starting at any clear
    // local point. Shares the same cover and ramp footprints as GateTrail.
    TArray<FVector> CenterTrail(const FRogueliteRoom& Site,int32 Floor,const FVector& Approach);
    void AtriumTrails(const FRogueliteRoom& Site,TArray<FBlock>& Surface);

    // Generate every layer with the same random stream at all quality levels.
    // A graphics change only toggles the last layer and the moving details.
    void Compose(const TArray<FRogueliteRoom>& Rooms,const FRogueliteRoom& Site,int32 Floor,
        int32 Seed,TArray<FBlock>& Surface,TArray<FBlock>& Outline,TArray<FBlock>& Detail);
    void MovingDetails(const FRogueliteRoom& Site,int32 Floor,TArray<FBlock>& Parts);
    void Animate(AActor& Group,const FRogueliteRoom& Site,int32 Floor,float Time,float Delta);
}
