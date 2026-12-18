#include "RogueliteOutpostArt.h"
#include "Components/InstancedStaticMeshComponent.h"

namespace Outpost
{
void FBlocks::Place(FVector Base,float Yaw)
{
    Offset=Base;
    Angle=FRotator(0,Yaw,0);
}

void FBlocks::Box(FVector At,FVector Span,uint32 Color,double Light,FRotator Rotation)
{
    FBatch& Batch=Batches[Layer];
    const FVector Center=Offset+Angle.RotateVector(At)-Batch.Pivot;
    Batch.Transforms.Emplace(Angle.Quaternion()*Rotation.Quaternion(),Center,Span/100.);
    const FLinearColor Paint(FColor((Color>>16)&255,(Color>>8)&255,Color&255));
    const float Intensity=float(Light)+.021f;
    Batch.Paint.Append({Paint.R,Paint.G,Paint.B,Paint.R*Intensity,Paint.G*Intensity,Paint.B*Intensity});
}

void FBlocks::Beam(FVector A,FVector B,double Width,uint32 Color,double Light,double Height)
{
    const FVector D=B-A;
    if (D.IsNearlyZero()) return;
    Box((A+B)*.5,FVector(D.Size()+.4,Width,Height>0?Height:Width),Color,Light,D.Rotation());
}

void FBlocks::Ring(FVector At,double Radius,double Width,double Depth,uint32 Color,int32 Sides,double Light)
{
    auto Point=[&](int32 I)
    {
        const double A=(2*I+1)*UE_DOUBLE_PI/Sides;
        return At+FVector(FMath::Cos(A),FMath::Sin(A),0)*Radius;
    };
    for (int32 I=0;I<Sides;++I) Beam(Point(I),Point(I+1),Width,Color,Light,Depth);
}

void FBlocks::Lamp(FVector At,double Scale,uint32 Color)
{
    auto Part=[&](double Z,double X,double Y,double H,uint32 Tint,double Light=0)
    {
        Box(At+FVector(0,0,Z)*Scale,FVector(X,Y,H)*Scale,Tint,Light);
    };
    Part(0,23,23,35,Color,2.4);
    Part(1,26,26,3,Cedar);
    for (int32 S:{-1,1})
    {
        Part(S*18,31,31,5,Brass);
        Part(S*23,24,24,5,Ink);
        for (int32 Q:{-1,1}) Box(At+FVector(S*12,Q*12,0)*Scale,FVector(3,3,37)*Scale,Bark);
    }
    Part(28,9,9,9,Brass);
}

void FBlocks::PineTree(FVector At,double Height)
{
    const double Scale=Height/480.;
    auto Limb=[&](FVector Center,FVector Size,uint32 Hue,float Yaw=0)
    {
        Box(At+Center*Scale,Size*Scale,Hue,0,FRotator(0,Yaw,0));
    };
    Limb({0,0,175},{50,50,350},Bark);
    Limb({0,0,45},{73,73,90},Bark);
    const double Heading=Rand.FRandRange(0,70);
    constexpr uint32 Leaves[]={Spruce,0x15504A,Pine,0x237862,0x389575};
    for (int32 I=0;I<5;++I)
    {
        const double W=234-39*I;
        const double Z=160+I*66;
        const double Yaw=Heading+I*39;
        Limb({0,0,Z},{W*.88,W*.88,84},Leaves[I],Yaw);
        for (int32 J=0; J<4; ++J)
        {
            const FRotator Facing(0,Yaw+90*J,0);
            Limb(Facing.RotateVector({W*.43,0,Z-19}),{W*.35,W*.52,37},Leaves[I],Facing.Yaw);
        }
    }
    Limb({0,0,467},{24,24,50},Leaf);
}

void FBlocks::Upload(TArray<TObjectPtr<UInstancedStaticMeshComponent>>& BlockGroups)
{
    int32 Total=0;
    for (int32 Index=0;Index<Count;++Index)
    {
        auto* Mesh=BlockGroups[Index].Get();
        FBatch& Batch=Batches[Index];
        Mesh->ClearInstances();
        Mesh->SetRelativeLocationAndRotation(Batch.Pivot,FRotator::ZeroRotator);
        if (!Batch.Transforms.IsEmpty())
        {
            Mesh->AddInstances(Batch.Transforms,false,false,false);
            Mesh->SetCustomData(0,Batch.Transforms.Num()-1,Batch.Paint,true);
            Total+=Batch.Transforms.Num();
        }
    }
    UE_LOG(LogTemp,Display,TEXT("OUTPOST rendered blocks=%d batches=%d"),Total,int32(Count));
}
}
