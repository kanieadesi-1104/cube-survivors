#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Materials/MaterialInterface.h"

namespace
{
    // Decorative batches never block combat traces. Large overhangs shorten the
    // spring arm instead of letting the camera enter a tree crown or awning.
    struct FRegionDecor
    {
        struct FBatch
        {
            UInstancedStaticMeshComponent* Mesh = nullptr;
            TArray<FTransform> Transforms;
            TArray<float> Pigments;
        };

        AActor* Owner;
        UMaterialInterface* Material;
        TMap<FString, FBatch> Groups;

        explicit FRegionDecor(AActor* Piece) : Owner(Piece),
            Material(LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Roguelite/Materials/M_OutpostVoxel.M_OutpostVoxel"))) {}
        FRegionDecor(const FRegionDecor&) = delete;
        FRegionDecor& operator=(const FRegionDecor&) = delete;

        // Publish each shape, behaviour tag and camera profile only once. The
        // palette and light are per instance, including on the moving parts.
        ~FRegionDecor()
        {
            for (auto& Entry : Groups)
            {
                FBatch& Batch = Entry.Value;
                if (!Batch.Mesh || Batch.Transforms.IsEmpty()) continue;
                Batch.Mesh->AddInstances(Batch.Transforms,false,true,false);
                Batch.Mesh->SetCustomData(0,Batch.Transforms.Num()-1,Batch.Pigments,true);
            }
        }

        void Add(const TCHAR* Shape, FVector Position, FVector Dimensions, FRotator Rotation,
                 FColor Paint, FName GroupTag = NAME_None, float Light = 0.f)
        {
            const bool bCamera = Dimensions.GetMax() >= 270 && Dimensions.Z >= 85 &&
                Owner->GetRootComponent()->GetMobility()==EComponentMobility::Static;
            const FString Key = FString::Printf(TEXT("%s.%s.%d"), Shape, *GroupTag.ToString(),int32(bCamera));
            FBatch& Batch = Groups.FindOrAdd(Key);
            UInstancedStaticMeshComponent*& Group = Batch.Mesh;
            if (!Group)
            {
                const FString Asset = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape);
                UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Asset);
                if (!Mesh) return;
                Group = NewObject<UInstancedStaticMeshComponent>(Owner);
                Owner->AddInstanceComponent(Group);
                Group->SetupAttachment(Owner->GetRootComponent());
                Group->SetMobility(Owner->GetRootComponent()->GetMobility());
                Group->SetCanEverAffectNavigation(false);
                Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Group->SetGenerateOverlapEvents(false);
                Group->SetVisibleInRayTracing(false);
                Group->SetReceivesDecals(false);
                Group->SetStaticMesh(Mesh);
                if (bCamera)
                {
                    Group->SetCollisionResponseToAllChannels(ECR_Ignore);
                    Group->SetCollisionResponseToChannel(ECC_Camera,ECR_Block);
                    Group->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
                }
                if (!GroupTag.IsNone()) Group->ComponentTags.Add(GroupTag);
                Group->SetNumCustomDataFloats(6);
                if (Material) Group->SetMaterial(0, Material);
                Group->RegisterComponent();
            }
            Batch.Transforms.Emplace(Rotation,Position,Dimensions/100.);
            const FLinearColor Tint(Paint);
            const float Glow = Light+.024f;
            Batch.Pigments.Append({Tint.R,Tint.G,Tint.B,Tint.R*Glow,Tint.G*Glow,Tint.B*Glow});
        }
    };

    // Branch rooms are linked outwards from a main fight. Their event's other
    // connection rejoins the main path. The first neighbour of all other
    // non-start rooms is their predecessor, including inserted passages.
    bool PointsForward(const FRogueliteRoom& From,const FRogueliteRoom& To)
    {
        if (From.bMainRoute!=To.bMainRoute)
            return From.Type==ERogueliteRoomType::Event || (!To.bMainRoute && To.Type==ERogueliteRoomType::Combat);
        return To.Id!=0 && !To.Neighbors.IsEmpty() && To.Neighbors[0]==From.Id;
    }

    // A staircase outline catches the sky without a smooth sphere silhouette.
    // The lower tiers can shorten a camera arm, the narrow hanging leaves cannot.
    void Crown(FRegionDecor& Decor,FVector Origin,FRotator Yaw,double Scale,int32 Side)
    {
        const FName Tag(TEXT("AreaLandmark"));
        auto Layer = [&](FVector Offset,FVector Size,FColor Tint)
        {
            Offset.Y*=Side;
            Decor.Add(TEXT("Cube"),Origin+Yaw.RotateVector(Offset*Scale),Size*Scale,Yaw,Tint,Tag);
        };
        Layer(FVector(0,0,0),FVector(317,364,110),FColor(50,93,70));
        Layer(FVector(-33,87,68),FVector(279,341,110),FColor(70,123,76));
        Layer(FVector(37,-116,71),FVector(217,231,135),FColor(82,129,72));
        Layer(FVector(7,55,139),FVector(206,219,74),FColor(117,149,78));
        Layer(FVector(-97,-122,127),FVector(113,107,58),FColor(131,163,88));
        Layer(FVector(-159,161,20),FVector(81,117,80),FColor(93,145,79));
        for (int32 K : {0,1,3})
        {
            const double Length = 67+((K+1)*47)%104;
            Layer(FVector(-158,108+K*24,-Length*.5),FVector(25,24,Length),FColor(65,111,65));
            Layer(FVector(-159,108+K*24,-Length),FVector(30,25,30),FColor(104,154,72));
        }
    }

    void ShoreLamp(FRegionDecor& Decor,FVector Base,double Scale)
    {
        const FName Tag(TEXT("AreaLandmark"));
        auto Stack = [&](double Height,double Width,double Depth,FColor Color,float Light=0)
        {
            Decor.Add(TEXT("Cube"),Base+FVector(0,0,Height*Scale),FVector(Width,Width,Depth)*Scale,
                FRotator::ZeroRotator,Color,Tag,Light);
        };
        const FColor Bronze(157,112,64),Roof(41,82,99);
        Stack(10,87,20,Roof);
        Stack(47,35,62,Bronze);
        Stack(82,73,14,Roof);
        Stack(115,59,55,FColor(252,203,102),.25f);
        for (int32 X : {-1,1}) for (int32 Y : {-1,1})
            Decor.Add(TEXT("Cube"),Base+FVector(29*X,29*Y,115)*Scale,FVector(8,8,59)*Scale,
                FRotator::ZeroRotator,Bronze,Tag);
        Stack(146,86,12,Roof);
        Stack(158,64,13,FColor(68,139,149));
        Stack(171,41,14,Roof);
        Stack(186,19,19,Bronze);
    }

    // Each row is a seven-pixel silhouette. Merge adjacent lit cells into a
    // single bar so event signs share the same small set of instanced batches.
    void AddEventSign(FRegionDecor& Decor,int32 Id,FVector Pivot,const FVector& Out,FColor Paint)
    {
        static const uint8 Glyphs[9][7] = {
            {  3,  7, 14, 92, 56, 20, 32}, // blade
            { 65, 65,107,127, 65, 65,  0}, // bridge
            { 28, 62, 28,  8, 62,  8, 20}, // guide
            { 62, 42, 42, 42, 42,  0, 85}, // sluice
            {  8, 12,  8, 62, 65, 73,127}, // salvage chest
            {  8, 14, 31,127,124, 56,  8}, // compass
            {  0, 31,127, 62, 12, 30, 63}, // anvil
            {  8, 42, 73, 65, 42, 28,  8}, // steam
            { 28, 62,127,  8,  8,  8,  8}  // hammer
        };
        if (Id<0 || Id>=9) return;
        const FVector Side(-Out.Y,Out.X,0);
        const FRotator Rotation = Out.Rotation();
        const FName Tag(TEXT("EventTrailMarker"));
        Decor.Add(TEXT("Cube"),Pivot,FVector(14,162,162),Rotation,Paint,Tag);
        Decor.Add(TEXT("Cube"),Pivot-Out*9,FVector(11,146,146),Rotation,FColor(37,53,60),Tag);
        for (int32 Row=0; Row<7; ++Row)
        {
            const uint8 Mask = Glyphs[Id][Row];
            for (int32 X=0; X<7;)
            {
                if (!(Mask & (1<<X))) { ++X; continue; }
                const int32 First = X++;
                while (X<7 && (Mask & (1<<X))) ++X;
                const FVector At = Pivot-Out*17+Side*(9*(First+X-7))+FVector(0,0,(3-Row)*18);
                Decor.Add(TEXT("Cube"),At,FVector(8,18*(X-First),18),Rotation,FColor(254,226,155),Tag,.29f);
            }
        }
    }
}

const TCHAR* ARogueliteDungeon::GetPlaceName(const FRogueliteRoom& Room) const
{
    static const TCHAR* Sites[][8] = {
        { TEXT("双柱小庭"), TEXT("对角断碑"), TEXT("弯形根道"), TEXT("苔阶三台"), TEXT("高枝坡桥"), TEXT("缺口石门"), TEXT("崩石古道"), TEXT("苍苔方庭") },
        { TEXT("双岸浅滩"), TEXT("高低堤岸"), TEXT("环形水庭"), TEXT("三桥水埠"), TEXT("双层桥庭"), TEXT("长堤主桥"), TEXT("闸水暗渠"), TEXT("引水桥庭") },
        { TEXT("双炉前庭"), TEXT("错位炉体"), TEXT("回转铸台"), TEXT("三联工位"), TEXT("吊架平台"), TEXT("锅炉窄道"), TEXT("排压炉门"), TEXT("炉心外庭") }
    };
    static const TCHAR* Elite[][2] = {
        {TEXT("旌旗残庭"),TEXT("风剪栖台")}, {TEXT("双闸暗道"),TEXT("雾灯泊场")}, {TEXT("熔铠撞炉"),TEXT("总装车间")}
    };
    if (IsFinalArena()) return TEXT("界轴中庭");
    if (Room.Type == ERogueliteRoomType::Event) return RogueRegion::EventName(Room.EventId);
    if (Room.Type == ERogueliteRoomType::Boss) return FloorNumber == 1 ? TEXT("古门禁地") : FloorNumber == 2 ? TEXT("潮心闸口") : TEXT("炉心大厅");
    if (Room.Type == ERogueliteRoomType::Start) return FloorNumber == 1 ? TEXT("石门入口") : FloorNumber == 2 ? TEXT("堤岸入口") : TEXT("熔炉前庭");
    if (Room.Type == ERogueliteRoomType::Shop) return FloorNumber == 1 ? TEXT("树荫驿站") : FloorNumber == 2 ? TEXT("岸灯驿站") : TEXT("炉旁驿站");
    if (Room.Type == ERogueliteRoomType::Passage) return FloorNumber == 1 ? TEXT("树荫驿道") : FloorNumber == 2 ? TEXT("静水驿道") : TEXT("运矿驿道");
    const int32 Area = FMath::Clamp(FloorNumber - 1, 0, 2);
    return Room.bElite ? Elite[Area][Room.TemplateIndex%2] : Sites[Area][Room.TemplateIndex%8];
}
void ARogueliteDungeon::BuildRegion(const FRogueliteRoom& Room)
{
    AActor* Scenery = GetWorld()->SpawnActor<AActor>();
    if (!Scenery) return;
    Geometry.Add(Scenery);
    USceneComponent* Root = NewObject<USceneComponent>(Scenery);
    Scenery->AddInstanceComponent(Root);
    Scenery->SetRootComponent(Root);
    Root->SetMobility(EComponentMobility::Static);
    Root->RegisterComponent();
    FRegionDecor Decor(Scenery);

    const FVector Up = FVector::UpVector;
    const double W = Room.HalfExtent.X, H = Room.HalfExtent.Y;
    auto At = [&](double X,double Y,double Z=0) { return Room.Center + FVector(X,Y,Z); };
    const FName Landmark(TEXT("AreaLandmark"));
    const FColor Pale(196,191,155), Brass(201,159,93), Stone(120,125,114), Moss(120,156,87), Bark(98,72,53);
    const FColor Iron(92,81,78), Soot(56,56,64), Copper(178,105,65), Ember(231,116,47), Lake(49,117,131);
    auto Cube = [&](FVector P,FVector Size,FColor Tint,float Yaw=0)
        { Decor.Add(TEXT("Cube"),P,Size,FRotator(0,Yaw,0),Tint,Landmark); };
    auto Ring = [&](FVector Pivot,double Radius,int32 Count,float Band,FColor Tint)
    {
        for (int32 I=0; I<Count; ++I)
        {
            const FRotator Turn(0,360.*I/Count,0);
            Cube(Pivot+Turn.Vector()*Radius,FVector(Band,5.86*Radius/Count,3),Tint,Turn.Yaw);
        }
    };
    if (FloorNumber == 1)
    {
        for (int32 Edge : {-1,1}) for (int32 I=-4; I<=4; ++I)
        {
            if (FMath::Abs(I*W*.18)<303) continue;
            const FVector P = At(I*W*.18,Edge*H*(.866+.047*(I%2)),1);
            Cube(P,FVector(349,156,1.8),FColor(83,122,75),I*3);
            Cube(P+FVector(59,-Edge*64,.3),FVector(212,128,1.7),FColor(83,122,75));
            Cube(P+FVector(-62,-Edge*39,.5),FVector(165,97,2),Moss);
            for (int32 Sprig=-1; Sprig<=1; ++Sprig)
            {
                const FVector Rootlet = P+FVector(Sprig*37-22,22*(Sprig%2),17);
                Decor.Add(TEXT("Cube"),Rootlet,FVector(19,20,29+Sprig*10),FRotator(0,I*19,Sprig*19),
                    FColor(79,128,68),Landmark);
                Cube(Rootlet+Up*(16+Sprig*5),FVector(20,18,11),I%3==0 ? Pale : FColor(132,166,78));
            }
        }
        if (Room.Type == ERogueliteRoomType::Boss)
        {
            Ring(At(0,0,3),1210,40,67,Pale);
            Ring(At(0,0,3),1280,48,17,Brass);
        }
    }
    else if (FloorNumber == 2)
    {
        // Two reflective shallows, a central five-metre bridge and dry outer climbs.
        const int32 Bridges = Room.Type == ERogueliteRoomType::Combat && !Room.bElite && Room.TemplateIndex == 3 ? 3 : 1;
        for (int32 Bank : {-1,1})
        {
            Cube(At(0,Bank*H*.424,1.2),FVector(1.63*W,.55*H,2.3),Lake);
            Cube(At(0,Bank*H*.625,2.35),FVector(1.63*W,.129*H,1),FColor(54,130,137));
            Cube(At(0,Bank*H*.677,2.88),FVector(1.63*W,.024*H,1),FColor(79,152,155));
            for (int32 I=-6; I<=6; ++I)
            {
                Cube(At(I*W*.119,Bank*H*(.35+.09*(I%3)),3),FVector(102+6*I,8,1),FColor(132,195,194),7);
                Cube(At(I*W*.128,Bank*H*.789,1.7),FVector(W*.125,H*.175,3.2),FColor(98,120,126));
                Cube(At(I*W*.128,Bank*H*.699,4.5),FVector(11,29,5),FColor(72,94,101));
            }
            Cube(At(0,Bank*H*.69,3),FVector(1.68*W,13,2),Brass);
        }
        for (int32 I=0; I<Bridges; ++I)
        {
            const double Y = I==0 ? 0. : (I==1 ? .46 : -.46)*H;
            const double Span = I==0 ? 500 : 346;
            if (AActor* Deck = MakeBox(At(0,Y,5),FVector(W*1.60,Span,10),0,FLinearColor(FColor(96,116,124))))
                Deck->Tags.Add(TEXT("TideBridge"));
            for (int32 K=-8; K<=8; ++K)
                Cube(At(K*.091*W,Y,10.6),FVector(5,Span,1),FColor(137,164,160));
            for (int32 S : {-1,1})
            {
                Cube(At(0,Y+S*(Span*.5-12),11),FVector(W*1.59,13,2),Brass);
                for (int32 K=-4; K<=4; ++K)
                    Cube(At(K*.179*W,Y+S*(Span*.5-30),11.3),FVector(14,14,2),Soot,45);
            }
        }
    }
    else if (FloorNumber == 3)
    {
        for (int32 Bank : {-1,1})
        {
            Cube(At(0,Bank*H*.805,2),FVector(W*1.62,157,4),Soot);
            for (int32 K=-8; K<=8; ++K)
            {
                Cube(At(K*.091*W,Bank*H*.805,4.6),FVector(128,80,2),K%3 ? Copper : Ember);
                Cube(At(K*.091*W,Bank*H*.805,6),FVector(24,160,3),Iron);
            }
            for (int32 Rail : {-1,1})
                Cube(At(0,Bank*H*.805+Rail*70,6),FVector(W*1.62,14,4),Copper);
        }
        for (int32 I=-3; I<=3; ++I) for (int32 J=-3; J<=3; ++J)
        {
            if (FMath::Abs(I)+FMath::Abs(J)<2) continue;
            Cube(At(I*.209*W,J*.211*H,1),FVector(W*.205,H*.207,1.7),(I+J)%2?FColor(87,73,67):FColor(93,80,75));
            Cube(At((I*.209+.085)*W,(J*.211+.087)*H,2),FVector(13,13,2),Copper);
        }
    }
    else
    {
        Ring(At(0,0,2),415,24,22,Brass);
        Ring(At(0,0,2),1450,48,61,FColor(90,111,132));
        Ring(At(0,0,2),1590,52,15,Brass);
        const FColor Sector[] = {FColor(180,203,117),FColor(86,206,221),FColor(245,143,82)};
        const FVector DirectionsToLocks[] = {FVector(0,-1,0),FVector(0,1,0),FVector(1,0,0)};
        for (int32 I=0; I<3; ++I)
        {
            const FVector Out = DirectionsToLocks[I], Side(-Out.Y,Out.X,0);
            Ring(Room.Center + Out*1020+Up*3,165,16,22,Sector[I]);
            for (int32 S : {-1,1})
                Cube(Room.Center + Out*720+Side*(S*77)+Up*3,FVector(465,10,3),Sector[I],Out.Rotation().Yaw);
            const FVector Vista = Room.Center + Out*4250;
            for (int32 J=-2; J<=2; ++J)
            {
                const float Height = 1730 + ((I+J+3)%3)*390;
                Cube(Vista+Side*(J*570)+Up*(Height/2-980),FVector(465,483,Height),Soot,Out.Rotation().Yaw);
                Cube(Vista+Side*(J*570)+Up*(Height-950),FVector(504,512,50),Sector[I],Out.Rotation().Yaw);
                if (I==0) Cube(Vista+Side*(J*570)+Up*(Height-775),FVector(435,433,308),Moss,J*17);
                if (I==1) Cube(Vista-Out*260+Side*(J*570)+Up*(Height-1645),FVector(43,158,1414),Lake,Out.Rotation().Yaw);
                if (I==2) Cube(Vista+Side*(J*570)+Up*(Height-556),FVector(185,185,765),Copper);
            }
        }
    }

    using E = RogueRegion::EFeature;
    for (const RogueRegion::FFeature& F : RogueRegion::Features(FloorNumber,Room))
    {
        const FVector Base = Room.Center+F.Base, Top = Base+Up*F.Size.Z;
        const bool bDeck = F.Ramp > 0;
        const FColor Surface = F.Type == E::Root ? Bark : F.Type == E::Furnace ? Iron : F.Type == E::Bench ? Soot :
            F.Type == E::Terrace ? Moss : F.Type == E::Gantry ? Copper :
            F.Type == E::Dam || F.Type == E::Quay ? FColor(113,146,149) : Stone;
        const FName Tag = F.Type == E::Terrace ? TEXT("RuinTerrace") : F.Type == E::Root ? TEXT("RuinTree") :
            F.Type == E::Pillar ? TEXT("RuinStandingStone") : F.Type == E::Dam ? TEXT("TideParapet") :
            F.Type == E::Furnace ? TEXT("ForgeFurnace") : F.Type == E::Quay ? TEXT("TideQuay") :
            F.Type == E::Gantry ? TEXT("ForgeGantry") : TEXT("LowFlightCover");
        if (auto* Body = MakeBox(Base+Up*(F.Size.Z*.5),F.Size,0,FLinearColor(Surface)))
        {
            Body->Tags.Add(Tag);
            if (!bDeck) Body->Tags.Add(TEXT("RoomCover"));
        }
        if (bDeck)
        {
            const double Slope = FMath::Atan(F.Size.Z/F.Ramp);
            const double Run = F.Ramp/FMath::Cos(Slope);
            for (int32 End : {-1,1})
            {
                const FRotator Turn(-End*FMath::RadiansToDegrees(Slope),0,0);
                const FVector Mid = Base+FVector(End*.5*(F.Size.X+F.Ramp),0,F.Size.Z*.5);
                if (auto* Incline = MakeBox(Mid-Up*(7/FMath::Cos(Slope)),FVector(Run+4,F.Size.Y,14),Turn,FLinearColor(Surface)))
                    Incline->Tags.Add(FloorNumber == 1 ? TEXT("RuinRamp") : TEXT("ServiceRamp"));
                for (int32 Rail : {-1,1})
                    Decor.Add(TEXT("Cube"),Mid+FVector(0,Rail*(F.Size.Y*.5-25),1),FVector(Run,14,2),Turn,Pale);
                for (int32 Step=-2; Step<=2; ++Step)
                    Decor.Add(TEXT("Cube"),Mid+Turn.Vector()*(Step*Run/5.)+Up,FVector(6,F.Size.Y-50,2),Turn,
                        FloorNumber == 1 ? Stone : Brass);
                Cube(Top+FVector(0,End*(F.Size.Y*.5-20),1),FVector(F.Size.X,14,2),Pale);
            }
            if (F.Type == E::Gantry)
            {
                for (int32 Sign : {-1,1}) Cube(Top+FVector(Sign*F.Size.X*.38,0,894),FVector(35,37,535),Soot);
                Cube(Top+Up*627,FVector(F.Size.X+118,73,55),Copper);
            }
            else if (F.Type == E::Quay)
            {
                for (int32 Sign : {-1,1})
                    ShoreLamp(Decor,Top+FVector(Sign*(F.Size.X*.5-33),Sign*(F.Size.Y*.5-34),0),.43);
            }
            else
                for (int32 Side : {-1,1}) for (int32 I=-1;I<=1;++I)
                    Cube(Base+FVector(I*F.Size.X/3.,Side*(F.Size.Y*.5+5),F.Size.Z*.4),
                        FVector(F.Size.X/3.-6,17,F.Size.Z*.8),Stone);
        }
        else if (F.Type == E::Root)
        {
            Crown(Decor,Top+Up*142,FRotator(0,F.Base.X<0 ? 0 : 90,0),1.14,F.Base.Y>0 ? 1 : -1);
            Cube(Top+Up*61,FVector(114,108,123),Bark);
            for (int32 S : {-1,1})
            {
                Cube(Base+FVector(S*130,0,16),FVector(180,82,31),Bark,S*24);
                Decor.Add(TEXT("Cube"),Top+FVector(S*83,0,42),FVector(75,66,169),
                    FRotator(-S*39,0,0),Bark,Landmark);
                Cube(Base+FVector(S*F.Size.X*.49,S*24,F.Size.Z*.39),FVector(33,68,F.Size.Z*.78),
                    FColor(112,84,58));
                Cube(Base+FVector(S*127,14,36),FVector(59,59,11),Moss);
            }
        }
        else if (F.Type == E::Pillar)
        {
            Cube(Base+Up*15,FVector(F.Size.X+32,F.Size.Y+32,30),FColor(88,96,89));
            Cube(Base+Up*38,FVector(F.Size.X+15,F.Size.Y+15,16),Pale);
            Cube(Top-Up*23,FVector(F.Size.X+9,F.Size.Y+9,21),FColor(82,91,80));
            Cube(Top-Up*3,FVector(F.Size.X+32,F.Size.Y+32,20),FColor(148,148,121));
            Cube(Top+Up*10,FVector(F.Size.X+18,F.Size.Y+14,12),Moss);
            for (int32 Side=0; Side<4; ++Side)
            {
                const FRotator Rot(0,Side*90,0);
                const FVector Dir = Rot.Vector(), Across(-Dir.Y,Dir.X,0);
                const double Width = Side%2 ? F.Size.X : F.Size.Y;
                const FVector Center = Base+Dir*(Side%2 ? .5*F.Size.Y : .5*F.Size.X);
                const FVector Tablet = Center+Up*(F.Size.Z*.53);
                Cube(Tablet+Dir*3,FVector(9,Width*.62,F.Size.Z*.39),FColor(90,101,89),Rot.Yaw);
                for (int32 S : {-1,1})
                {
                    Cube(Tablet+Across*(S*Width*.36)+Dir*5,FVector(16,21,F.Size.Z*.58),Stone,Rot.Yaw);
                    Cube(Tablet+Up*(S*F.Size.Z*.11)+Dir*9,FVector(8,Width*.24,9),Pale,Rot.Yaw);
                }
                Decor.Add(TEXT("Cube"),Tablet+Dir*12,FVector(12,26,26),FRotator(0,Rot.Yaw,45),
                    Brass,Landmark,.07f);
                for (int32 Vine=0; Vine<3; ++Vine)
                {
                    const double Fall = 34+((Side+Vine*3+Room.Id)%5)*13;
                    Cube(Center+Dir*17+Across*(Width*.25-17*Vine)+Up*(F.Size.Z+12-Fall*.5),
                        FVector(12,17,Fall),Vine%2 ? FColor(69,113,69) : Moss,Rot.Yaw);
                }
            }
        }
        else if (F.Type == E::Dam)
        {
            Cube(Base+Up*22,FVector(F.Size.X+21,F.Size.Y+21,42),FColor(57,91,105));
            Cube(Top-Up*21,FVector(F.Size.X+6,F.Size.Y+6,17),Brass);
            Cube(Top+Up*5,FVector(F.Size.X+21,F.Size.Y+21,15),Pale);
            const double Angle = F.Size.X>F.Size.Y ? 0 : 90;
            const FVector Long = FRotator(0,Angle,0).Vector();
            const double Reach = FMath::Max(F.Size.X,F.Size.Y)*.5;
            for (int32 S : {-1,1})
                Cube(Base+Long*(S*(Reach-32))+Up*(F.Size.Z*.5),
                    FVector(26,FMath::Min(F.Size.X,F.Size.Y)+14,F.Size.Z),FColor(65,105,115),Angle);
            ShoreLamp(Decor,Top+Up*12,.87);
        }
        else if (F.Type == E::Furnace)
        {
            Cube(Base+Up*18,FVector(F.Size.X+28,F.Size.Y+28,36),Soot);
            Cube(Top-Up*43,FVector(F.Size.X+14,F.Size.Y+14,17),Soot);
            Cube(Top+Up*9,FVector(F.Size.X+27,F.Size.Y+27,21),Copper);
            Cube(Top+Up*41,FVector(185,185,46),Iron);
            Cube(Top+Up*130,FVector(127,127,144),Soot);
            Cube(Top+Up*91,FVector(137,137,17),Copper);
            Cube(Top+Up*199,FVector(152,152,28),Copper);
            Cube(Top+Up*214,FVector(111,111,8),FColor(36,35,44));
            for (int32 Side=0; Side<4; ++Side)
            {
                const FRotator Rot(0,Side*90,0);
                const FVector Dir = Rot.Vector(), Across(-Dir.Y,Dir.X,0);
                const double Width = Side%2 ? F.Size.X : F.Size.Y;
                const FVector Door = Base+Dir*(Side%2 ? .5*F.Size.Y : .5*F.Size.X)+Up*122;
                Cube(Door+Dir*3,FVector(11,186,166),Soot,Rot.Yaw);
                Cube(Door+Dir*9+Up*73,FVector(18,192,18),Copper,Rot.Yaw);
                for (int32 K=-2; K<=2; ++K)
                    Decor.Add(TEXT("Cube"),Door+Across*(K*32)+Dir*11,FVector(8,18,107-8*FMath::Abs(K)),
                        Rot,Ember,Landmark,.14f);
                for (int32 S : {-1,1})
                {
                    const FVector Beam = Door-Up*122+Across*(S*(Width*.5-33))+Dir*5;
                    Cube(Beam+Up*(F.Size.Z*.5),FVector(21,36,F.Size.Z),Iron,Rot.Yaw);
                    for (double Hinge : {.23,.73})
                        Cube(Beam+Dir*15+Up*(F.Size.Z*Hinge),FVector(13,17,16),Copper,Rot.Yaw);
                }
            }
        }
        else Cube(Top+Up*4,FVector(F.Size.X-4,F.Size.Y-5,8),FloorNumber == 1 ? Moss : Brass);
    }
    // Frame each arena with the local architecture. Keep the door axis open even on a wall
    // that a different seed may turn into an exit. The relief projects only from the wall face.
    for (int32 Face = 0; Face < 4; ++Face)
    {
        const FRotator WallYaw(0, Face * 90, 0);
        const FVector Out = WallYaw.Vector(), Side(-Out.Y, Out.X, 0);
        const double WallDistance = Face % 2 ? Room.HalfExtent.Y : Room.HalfExtent.X;
        const double Span = Face % 2 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        const bool HasPortal = Room.Neighbors.ContainsByPredicate([&](int32 Id)
            { return FVector::DotProduct((Rooms[Id].Center-Room.Center).GetSafeNormal2D(),Out)>.9; });
        const FVector Arch = Room.Center+Out*(WallDistance-39);
        if (!HasPortal && FloorNumber==1)
        {
            for (int32 Row=0; Row<3; ++Row) for (int32 Block=0; Block<3; ++Block)
                Decor.Add(TEXT("Cube"),Arch+Side*((Block-1)*215)+Up*(82+Row*153),
                    FVector(41+Row*4,206,142),WallYaw,(Row+Block)%2 ? FColor(129,126,104) : Stone);
            Decor.Add(TEXT("Cube"),Arch+Up*497,FVector(86,659,46),WallYaw,Moss);
        }
        if (!HasPortal && (FloorNumber==2 || FloorNumber==3))
        {
            const bool Tidal = FloorNumber==2;
            const FColor Frame = Tidal ? FColor(50,84,101) : Soot;
            const FColor Lip = Tidal ? Brass : Copper;
            Decor.Add(TEXT("Cube"),Arch+Up*286,FVector(25,554,554),WallYaw,Frame);
            for (int32 I=-3; I<=3; ++I)
            {
                const FVector Slit=Arch-Out*18+Side*(I*67)+Up*281;
                Decor.Add(TEXT("Cube"),Slit,FVector(27,45,521-53*FMath::Abs(I)),WallYaw,Tidal ? Lake : Iron);
                Decor.Add(TEXT("Cube"),Slit-Out*17,FVector(12,17,375-41*FMath::Abs(I)),WallYaw,
                    Tidal ? FColor(81,160,170) : FColor(189,99,56),Landmark,.065f);
            }
            for (int32 Beam : {104,421,572})
                Decor.Add(TEXT("Cube"),Arch-Out*38+Up*Beam,FVector(29,603,27),WallYaw,Beam==572 ? Lip : Frame);
        }
        if (FloorNumber==1 && Room.Type==ERogueliteRoomType::Boss && !Room.Neighbors.IsEmpty() &&
            FVector::DotProduct((Rooms[Room.Neighbors[0]].Center-Room.Center).GetSafeNormal2D(),Out)<-.9)
        {
            // The keeper's hammer is visible beyond the broken rear gate.
            const FVector Plinth=Arch+Out*116;
            for (int32 S : {-1,1})
            {
                Cube(Plinth+Side*(S*462)+Up*563,FVector(219,254,972+S*154),FColor(109,114,98),WallYaw.Yaw);
                Cube(Plinth+Side*(S*462)+Up*(1052+S*77),FVector(254,308,67),Moss,WallYaw.Yaw);
                Cube(Plinth+Side*(S*362)+Up*(948+S*69),FVector(339,273,124),Stone,WallYaw.Yaw+S*9);
            }
            const FRotator Lean(0,WallYaw.Yaw,12);
            Decor.Add(TEXT("Cube"),Plinth+Up*842,FVector(92,93,845),Lean,Bark);
            Decor.Add(TEXT("Cube"),Plinth-Side*72+Up*1180,FVector(270,572,217),Lean,FColor(104,112,106));
            for (int32 S : {-1,1})
                Decor.Add(TEXT("Cube"),Plinth-Side*72+Up*1180+Lean.RotateVector(FVector::RightVector)*(S*188),
                    FVector(283,46,235),Lean,Brass);
        }
        for (int32 Sign : {-1,1})
        {
            const FVector Pier = Room.Center + Out*(WallDistance-32) + Side*(Sign*Span*.66);
            const FVector Bay = Arch+Side*(Sign*(Span+302)*.5);
            const double Length = Span-302;
            if (FloorNumber == 1)
            {
                const double Block = (Length-20)/5;
                for (int32 I=0;I<5;++I)
                {
                    const FVector Bluff = Room.Center+Out*(WallDistance-34)+Side*(Sign*(322+(I+.5)*Block));
                    const int32 Phase=(I+Face+(Sign>0?1:0)+Room.Id)%3;
                    const double Rise=Phase*10;
                    Decor.Add(TEXT("Cube"),Bluff-Out*(9+Phase*4)+Up*(111+Rise),
                        FVector(48,Block-12,188+Rise),WallYaw,FColor(129,126,104));
                    Decor.Add(TEXT("Cube"),Bluff-Out*(Phase*3)+Up*(320+Rise),
                        FVector(39,Block-9,165+Rise),WallYaw,Phase==1?FColor(125,127,99):FColor(137,134,107));
                    Decor.Add(TEXT("Cube"),Bluff+Up*(494+Rise*.55),
                        FVector(93,Block+5,35+Rise*.8),WallYaw,FColor(108,142,80));
                    if (Phase==1)
                        Crown(Decor,Bluff+Up*537,WallYaw,.42,Sign);
                }
                Decor.Add(TEXT("Cube"),Pier-Out*10+Up*145,FVector(38,192,290),WallYaw,FColor(124,128,105));
                Decor.Add(TEXT("Cube"),Pier-Out*11+Up*297,FVector(48,213,20),WallYaw,FColor(133,155,107));
                if ((Face + (Sign>0)) % 2 == 0)
                {
                    Decor.Add(TEXT("Cube"),Pier-Out*20+Up*437,FVector(72,83,283),WallYaw,FColor(108,86,59));
                    Crown(Decor,Pier-Out*34+Up*599,WallYaw,1.21,Sign);
                }
            }
            else if (FloorNumber == 2)
            {
                Decor.Add(TEXT("Cube"),Pier+Up*203,FVector(42,155,406),WallYaw,FColor(113,149,155));
                Decor.Add(TEXT("Cube"),Pier-Out*23+Up*337,FVector(22,132,79),WallYaw,FColor(55,94,104));
                Decor.Add(TEXT("Cube"),Pier-Out*34+Up*300,FVector(44,159,13),WallYaw,FColor(190,168,108));
                Decor.Add(TEXT("Cube"),Pier+Side*(Sign*170)+Up*419,FVector(45,480,22),WallYaw,FColor(125,164,164));
                Decor.Add(TEXT("Cube"),Bay+Up*77,FVector(46,Length,146),WallYaw,FColor(65,98,114));
                Decor.Add(TEXT("Cube"),Bay-Out*6+Up*156,FVector(41,Length,12),WallYaw,Brass);
                Decor.Add(TEXT("Cube"),Bay+Up*646,FVector(42,Length,267),WallYaw,FColor(55,98,115));
                Decor.Add(TEXT("Cube"),Bay-Out*14+Up*503,FVector(62,Length,31),WallYaw,FColor(113,144,152));
                Decor.Add(TEXT("Cube"),Bay+Up*802,FVector(85,Length,47),WallYaw,FColor(63,131,141));
                for (int32 Post=-1; Post<=1; ++Post)
                {
                    const FVector Grill = Bay+Side*(Post*Length*.32)-Out*24+Up*647;
                    Decor.Add(TEXT("Cube"),Grill,FVector(25,Length*.226,166),WallYaw,FColor(33,70,83));
                    for (int32 Slot=-2; Slot<=2; ++Slot)
                        Decor.Add(TEXT("Cube"),Grill+Side*(Slot*Length*.046)-Out*13,FVector(13,22,174),WallYaw,
                            Slot==0 ? Brass : Lake);
                }
                ShoreLamp(Decor,Pier-Out*37+Up*428,.87);
                if ((Face+Room.Id+(Sign>0))%3==0)
                {
                    Decor.Add(TEXT("Cube"),Pier+Up*864,FVector(198,232,153),WallYaw,FColor(55,104,124));
                    ShoreLamp(Decor,Pier+Up*934,1.72);
                }
            }
            else if (FloorNumber==3)
            {
                Decor.Add(TEXT("Cube"),Pier+Up*213,FVector(41,88,426),WallYaw,FColor(107,86,75));
                Decor.Add(TEXT("Cube"),Pier+Side*(Sign*180)+Up*355,FVector(45,529,44),WallYaw,FColor(83,75,76));
                for (int32 Rivet = 0; Rivet<3; ++Rivet)
                    Decor.Add(TEXT("Cube"),Pier-Out*26+Up*(85+Rivet*105),FVector(18,45,14),WallYaw,FColor(190,128,84));
                Decor.Add(TEXT("Cube"),Bay+Up*66,FVector(38,Length,122),WallYaw,Soot);
                Decor.Add(TEXT("Cube"),Bay+Up*727,FVector(32,Length,126),WallYaw,Iron);
                for (int32 Pipe : {0,1})
                {
                    const FVector Tube=Bay-Out*14+Up*(495+Pipe*92);
                    Decor.Add(TEXT("Cube"),Tube,FVector(49,Length,58),WallYaw,Pipe ? Copper : Soot);
                    for (int32 Bolt=-2;Bolt<=2;++Bolt)
                        Decor.Add(TEXT("Cube"),Tube+Side*(Bolt*Length*.20),FVector(62,35,71),WallYaw,Iron);
                }
                for (int32 Frame : {-1,1})
                {
                    const FVector Support = Bay+Side*(Frame*Length*.414)-Out*19;
                    Decor.Add(TEXT("Cube"),Support+Up*404,FVector(62,94,804),WallYaw,Soot);
                    Decor.Add(TEXT("Cube"),Support-Out*34+Up*398,FVector(16,36,647),WallYaw,Iron);
                    for (int32 Band : {0,1,2})
                        Decor.Add(TEXT("Cube"),Support-Out*41+Up*(190+Band*222),FVector(18,86,24),WallYaw,Copper);
                }
                if ((Face+Room.Id+(Sign<0))%2==0)
                {
                    const double Height=224+(Room.Id+Face)%4*74;
                    Decor.Add(TEXT("Cube"),Pier+Up*(794+Height*.5),FVector(172,190,Height),WallYaw,Soot);
                    for (double K : {.22,.91})
                        Decor.Add(TEXT("Cube"),Pier+Up*(794+Height*K),FVector(198,212,33),WallYaw,Copper);
                }
            }
        }
    }

    // One gold bar signals the main road; two turquoise bars mark the side trail.
    for (int32 Next : Room.Neighbors)
    {
        const FRogueliteRoom& Adjacent = Rooms[Next];
        const FVector Out = (Adjacent.Center-Room.Center).GetSafeNormal2D();
        const FVector Side(-Out.Y, Out.X, 0);
        const bool Main = Room.bMainRoute && Adjacent.bMainRoute;
        const bool Forward = PointsForward(Room,Adjacent);
        const FColor Mark = Main ? FColor(237,186,83) : FColor(73,202,191);
        const FName Tag = Main ? TEXT("MainTrailMarker") : TEXT("SideTrailMarker");
        const float Edge = FMath::Abs(Out.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        const FVector Portal = Room.Center + Out*(Edge-38);
        // Keep the emblem out of the spring arm's swept volume when viewed
        // from either side, above a solid door post instead of in free air.
        const FVector Signpost = Portal-Out*57+Side*369+Up*337;
        if (Adjacent.bElite)
        {
            for (int32 EdgeSign : {-1,1})
            {
                const FVector Spike = Signpost+Side*(369*(EdgeSign-1));
                Decor.Add(TEXT("Cube"),Spike,FVector(19,183,116),Out.Rotation(),Soot,TEXT("EliteTrailMarker"));
                for (int32 Tooth=-1; Tooth<=1; ++Tooth)
                    Decor.Add(TEXT("Cube"),Spike-Out*14+Side*(Tooth*51)+Up*(FMath::Abs(Tooth)*18-9),
                        FVector(16,44,44),FRotator(0,Out.Rotation().Yaw,45),FColor(233,118,72),TEXT("EliteTrailMarker"),.3f);
            }
        }
        if (Adjacent.Type == ERogueliteRoomType::Event)
            AddEventSign(Decor,Adjacent.EventId,Signpost,Out,Mark);
        if (Adjacent.Type == ERogueliteRoomType::Shop)
        {
            Decor.Add(TEXT("Cube"),Signpost,FVector(15,164,164),Out.Rotation(),Mark,Tag);
            Decor.Add(TEXT("Cube"),Signpost-Out*9,FVector(12,148,148),Out.Rotation(),FColor(32,61,55),Tag);
            for (int32 S : {-1,1})
                Decor.Add(TEXT("Cube"),Signpost-Out*18,FVector(10,105,31),
                    FRotator(0,Out.Rotation().Yaw,45+45*S),FColor(135,232,152),Tag,.52f);
        }
        if (FloorNumber == 1)
        {
            const int32 Steps = FMath::Max(4,FMath::RoundToInt(Edge*.81/156));
            const double Stride = Edge*.81/Steps;
            for (int32 Step=0; Step<Steps; ++Step)
            {
                const FVector Paving = Room.Center + Out*(Edge*.14+(Step+.5)*Stride) + Side*(13*FMath::Sin(Step*.8));
                const double Split = Step%2 ? 38 : -32;
                for (int32 S : {-1,1})
                {
                    const double Width = 125+Split*S;
                    Decor.Add(TEXT("Cube"),Paving+Side*(S*(128-Width*.5))+Up*2.4,FVector(Stride-8,Width,2.1),
                        Out.Rotation(),(Step+S+1)%3 ? FColor(117,117,86) : FColor(126,121,91));
                    if ((Step+S+1)%3==0)
                        Decor.Add(TEXT("Cube"),Paving+Side*(S*154)+Up*1.4,FVector(Stride*.53,34,2),
                            FRotator(0,Out.Rotation().Yaw+S*9,0),FColor(99,107,79));
                }
            }
        }
        for (int32 Sign : {-1,1})
        {
            const FVector Foot = Portal + Side*(Sign*286);
            Decor.Add(TEXT("Cube"),Foot+Up*153,FVector(68,66,306),Out.Rotation(),FColor(86,97,95),Tag);
            Decor.Add(TEXT("Cube"),Foot+Side*(Sign*45)+Up*319,FVector(97,164,33),Out.Rotation(),Soot,Tag);
            Decor.Add(TEXT("Cube"),Foot+Side*(Sign*45)+Up*341,FVector(83,141,11),Out.Rotation(),Mark,Tag,.22f);
            Decor.Add(TEXT("Cube"),Foot-Out*36+Up*126,FVector(14,34,130),Out.Rotation(),Soot,Tag);
            const int32 Bands = Main ? 1 : 2;
            for (int32 Band=0;Band<Bands;++Band)
            {
                Decor.Add(TEXT("Cube"),Foot-Out*38+Up*(223+Band*41),FVector(9,67,23),Out.Rotation(),Mark,Tag,.22f);
                Decor.Add(TEXT("Cube"),Foot-Out*45+Side*(Band*17-(Bands-1)*8.5)+Up*126,
                    FVector(6,10,92),Out.Rotation(),Mark,Tag,.22f);
            }
        }
        for (int32 Dash=0;Dash<3;++Dash)
        {
            const FVector DashPos = Portal - Out*(142+Dash*160);
            const bool OnBridge = FloorNumber==2 && FMath::Abs(DashPos.X-Room.Center.X)<.8*W &&
                FMath::Abs(DashPos.Y-Room.Center.Y)<250;
            for (int32 Sign : {-1,1})
                Decor.Add(TEXT("Cube"),DashPos+Side*(Sign*28)+Up*(OnBridge ? 14 : 6),FVector(89,17,4),
                          FRotator(0,Out.Rotation().Yaw+Sign*(Forward ? -38 : 38),0),Mark,Tag,.08f);
        }
    }
}

namespace
{
    FRegionDecor NewRegionAssembly(UWorld* World, TArray<TObjectPtr<AActor>>& Parts, FVector Origin, bool bMoving = false)
    {
        AActor* Piece = World->SpawnActor<AActor>();
        if (!Piece) return FRegionDecor(nullptr);
        Parts.Add(Piece);
        USceneComponent* Base = NewObject<USceneComponent>(Piece);
        Piece->AddInstanceComponent(Base);
        Piece->SetRootComponent(Base);
        Base->SetMobility(bMoving ? EComponentMobility::Movable : EComponentMobility::Static);
        Base->SetWorldLocation(Origin);
        Base->RegisterComponent();
        return FRegionDecor(Piece);
    }

    // These are prebuilt end states, switched by the saved event outcome. The
    // moving record keeper and the active guardian wedge have their own actors.
    const FName FixedBridge(TEXT("BridgeRepaired"));
    const FName EventDone(TEXT("EventResolved"));
    const FName EventFirst(TEXT("EventFirstOutcome"));
    const FName EventSecond(TEXT("EventSecondOutcome"));
    const FName EventStopped(TEXT("EventBroken"));
    void BuildEventOutcome(UWorld* World,TArray<TObjectPtr<AActor>>& Parts,FRogueliteRoom& Room)
    {
        if (Room.EventId==2) return;
        FRegionDecor After = NewRegionAssembly(World,Parts,Room.Center);
        if (!After.Owner) return;
        Room.EventActor = After.Owner;
        const FVector Site = RogueRegion::ServicePoint(Room);
        const FColor Green(91,229,142), Pale(245,212,151), Copper(182,116,67), Water(87,209,230);
        const FColor Sealed(163,106,86);
        auto Part = [&](FVector At,FVector Size,FColor Tint,FName State,FRotator Rotation=FRotator::ZeroRotator)
            { After.Add(TEXT("Cube"),At,Size,Rotation,Tint,State); };
        for (int32 Sign : {-1,1})
            Part(Site+FVector(0,0,234),FVector(24,129,19),Sealed,EventStopped,FRotator(0,0,Sign*45));
        switch (Room.EventId)
        {
        case 0:
            // The keeper hangs the returned scabbard horizontally on the rack.
            Part(Site+FVector(44,0,132),FVector(23,268,29),Pale,EventDone,FRotator(0,0,-18));
            Part(Site+FVector(44,95,104),FVector(27,24,107),Green,EventDone,FRotator(0,0,-18));
            break;
        case 1:
            for (int32 K=0; K<4; ++K)
            {
                const FVector A = RogueRegion::BridgePoint(Room,K), B = RogueRegion::BridgePoint(Room,K+1);
                const FVector Mid = (A+B)*.5;
                Part(Mid-FVector(0,0,12),FVector(196,273,24),Copper,FixedBridge);
                for (int32 Rail : {-1,1})
                    Part(Mid+FVector(0,Rail*123,2),FVector(196,16,5),Pale,EventDone);
                Part(Mid+FVector(0,0,2),FVector(172,12,4),Green,EventDone);
            }
            break;
        case 3:
            for (int32 Side : {-1,1})
                for (int32 Drop=-2; Drop<=2; ++Drop)
                {
                    const FName State = Side<0 ? EventFirst : EventSecond;
                    Part(Site+FVector(80,Side*431+Drop*54,87),FVector(27,45,154),Water,State);
                    Part(Site+FVector(-32,Side*431+Drop*54,12),FVector(234,42,7),Water,State);
                }
            break;
        case 4:
            Part(Site+FVector(410,0,204),FVector(26,183,136),Copper,EventDone,FRotator(19,0,0));
            for (int32 Item : {-1,0,1})
                Part(Site+FVector(355,Item*42,159),FVector(73,34,26),Pale,EventDone);
            break;
        case 5:
            for (int32 Sign : {-1,1})
            {
                const FName State = Sign<0 ? EventFirst : EventSecond;
                Part(Site+FVector(244+Sign*40,Sign*106,218),FVector(9,9,165),Copper,State);
                Part(Site+FVector(244+Sign*40,Sign*67,277),FVector(13,87,57),Green,State);
            }
            break;
        case 6:
            Part(Site+FVector(236,0,175),FVector(141,66,46),Green,EventDone);
            for (int32 S : {-1,1}) Part(Site+FVector(236,S*72,164),FVector(137,23,28),Pale,EventDone);
            break;
        case 7:
            for (int32 K=0; K<4; ++K)
            {
                const FRotator Turn(0,K*90,0);
                Part(Room.Center+Turn.RotateVector(FVector(-1092,-450,94)),FVector(24,327,121),Green,EventDone,Turn);
                Part(Room.Center+Turn.RotateVector(FVector(-1078,-450,94)),FVector(8,198,26),Pale,EventDone,Turn);
            }
            break;
        case 8:
            Part(Site+FVector(35,-209,175),FVector(106,64,39),Green,EventDone);
            Part(Site+FVector(35,-209,178),FVector(19,69,47),Pale,EventDone);
            break;
        default: break;
        }
    }
}

void ARogueliteDungeon::BuildConnector(const FRogueliteRoom& A, const FRogueliteRoom& B, const FVector& Mid, float Length)
{
    FRegionDecor Decor = NewRegionAssembly(GetWorld(),Geometry,Mid);
    if (!Decor.Owner) return;
    const bool Main = A.bMainRoute && B.bMainRoute;
    const FVector Forward = (B.Center-A.Center).GetSafeNormal2D(), Side(-Forward.Y,Forward.X,0);
    const FRotator Rot = Forward.Rotation();
    const FColor Paint = Main ? FColor(235,184,84) : FColor(81,197,184);
    const FColor Stone(139,132,110), Copper(181,127,81), Slag(76,70,70), Shore(99,145,155), Moss(97,143,83);
    const FName Tag = Main ? TEXT("MainConnector") : TEXT("SideConnector");
    auto Block = [&](double X,double Y,double Z,FVector Size,FColor Color)
    {
        Decor.Add(TEXT("Cube"),Mid+Forward*X+Side*Y+FVector(0,0,Z),Size,Rot,Color,Tag);
    };
    const int32 Tiles = FMath::Max(3,FMath::RoundToInt(Length/200.f));
    const float Span = Length/Tiles;
    for (int32 I=0; I<Tiles; ++I)
    {
        const double X = (I-(Tiles-1)*.5)*Span;
        if (FloorNumber == 1)
        {
            Block(X,Main ? 0 : (I%2 ? 34 : -34),1,FVector(Span-6,Main ? 428 : 310,2),Stone);
            for (int32 S : {-1,1})
                Block(X,S*244,72,FVector(Span-5,32,144),Main || I%3 ? Stone : Moss);
        }
        else if (FloorNumber == 2)
        {
            Block(X,0,1,FVector(Span-5,Main ? 445 : 335,2),Shore);
            for (int32 S : {-1,1})
            {
                Block(X,S*222,3,FVector(Span,46,6),Main ? Copper : FColor(89,195,210));
                if (I%2 == 0) Block(X,S*247,155,FVector(34,17,57),FColor(248,216,143));
            }
        }
        else
        {
            Block(X,0,1,FVector(Span-8,447,2),Slag);
            for (int32 S : {-1,1})
            {
                Block(X,S*161,3,FVector(Span,17,4),Copper);
                Block(X,S*249,Main ? 177 : 236,FVector(Span,19,Main ? 18 : 46),Main ? Copper : FColor(208,100,52));
            }
        }
    }
    for (int32 Track=0; Track<(Main ? 1 : 2); ++Track)
        Block(0,Main ? 0 : -38 + 76*Track,5,FVector(Length-140,15,3),Paint);
    const int32 Guide = PointsForward(A,B) ? 1 : -1;
    for (int32 Exit : {-1,1}) for (int32 S : {-1,1})
        Decor.Add(TEXT("Cube"),Mid+Forward*(Exit*(Length*.5-170))+Side*(S*31)+FVector(0,0,9),
            FVector(94,20,4),FRotator(0,Rot.Yaw-S*Guide*38,0),Paint,Tag,.09f);
    for (int32 S : {-1,1})
        Block(0,S*244,359,FVector(Length-46,28,27),Paint);
}

ARogueliteEnemy* RogueRegion::SpawnPracticeTarget(UWorld* World, const FRogueliteRoom& Room)
{
    if (!World || (Room.Type != ERogueliteRoomType::Shop && Room.EventId != 0)) return nullptr;
    const FVector Post = Room.Center+FVector(727,741,98);
    for (TActorIterator<ARogueliteEnemy> It(World); It; ++It)
        if (It->IsTrainingDummy() && FVector::DistSquared2D(It->GetActorLocation(),Post)<FMath::Square(100.))
            return nullptr;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Dummy = World->SpawnActor<ARogueliteEnemy>(Post,FRotator(0,-135,0),Params);
    if (Dummy) Dummy->ConfigureTrainingDummy();
    return Dummy;
}

void ARogueliteDungeon::BuildServiceProps(FRogueliteRoom& Room)
{
    using R = ERogueliteRoomType;
    const int32 Id = Room.EventId;
    if (FloorNumber==2 || FloorNumber==3)
    {
        const bool Tide = FloorNumber==2;
        const double Span = Room.HalfExtent.X*.19;
        for (int32 Side : {-1,1})
        {
            const FVector Channel = Room.Center+FVector(0,Side*Room.HalfExtent.Y*(Tide ? .414 : .805),Tide ? 4.5 : 5.9);
            FRegionDecor Flow = NewRegionAssembly(GetWorld(),Geometry,Channel,true);
            if (!Flow.Owner) continue;
            Flow.Owner->Tags.Add(TEXT("RegionCurrent"));
            for (int32 I=-3; I<=3; ++I)
            {
                const FVector Here = Channel+FVector(I*Span,0,0);
                if (Tide)
                {
                    Flow.Add(TEXT("Cube"),Here+FVector(0,-57,0),FVector(103,10,2),
                        FRotator(0,Side*8,0),FColor(148,209,211));
                    Flow.Add(TEXT("Cube"),Here+FVector(74,61,0),FVector(84,7,1),
                        FRotator(0,-Side*9,0),FColor(115,182,193));
                }
                else
                {
                    Flow.Add(TEXT("Cube"),Here,FVector(124,69,2),FRotator::ZeroRotator,FColor(224,98,40),NAME_None,.09f);
                    Flow.Add(TEXT("Cube"),Here+FVector(-18,3,1.1),FVector(63,41,1),FRotator::ZeroRotator,FColor(249,175,63),NAME_None,.18f);
                }
            }
            MovingProps.Add(FMotionProp{Flow.Owner,Channel,Room.Id,Tide ? 84.f : 51.f,0,0});
        }
    }
    if (FloorNumber==3)
    {
        // A single movable grate assembly per room briefly exposes the coals
        // near the bottom of each furnace. It never touches the warning floor.
        const auto Furnishings = RogueRegion::Features(FloorNumber,Room);
        if (Furnishings.ContainsByPredicate([](const RogueRegion::FFeature& F)
            { return F.Type==RogueRegion::EFeature::Furnace; }))
        {
            FRegionDecor Grates = NewRegionAssembly(GetWorld(),Geometry,Room.Center,true);
            if (Grates.Owner)
            {
                for (const auto& F : Furnishings)
                {
                    if (F.Type!=RogueRegion::EFeature::Furnace) continue;
                    for (int32 Side=0; Side<4; ++Side)
                    {
                        const FRotator Rot(0,Side*90,0);
                        const FVector Pos=Room.Center+F.Base+Rot.Vector()*((Side%2 ? F.Size.Y : F.Size.X)*.5+19)+FVector(0,0,127);
                        Grates.Add(TEXT("Cube"),Pos,FVector(8,178,43),Rot,FColor(70,63,63));
                        Grates.Add(TEXT("Cube"),Pos+Rot.Vector()*6,FVector(7,105,8),Rot,FColor(155,92,62));
                    }
                }
                MovingProps.Add(FMotionProp{Grates.Owner,Room.Center,Room.Id,1.2f,35,0});
            }
        }
    }
    if (Room.Type == R::Combat && !Room.bElite && Room.TemplateIndex != 6) return;
    const FVector Up = FVector::UpVector;
    const FColor Oak(109,78,57), Sand(209,180,123), Gold(243,188,83), Ink(47,57,63), Teal(71,168,164);
    const FColor Accent = FloorNumber == 1 ? FColor(91,139,81) : FloorNumber == 2 ? FColor(66,141,162) : FColor(189,94,63);
    const FColor Truss = FloorNumber == 1 ? Oak : FloorNumber == 2 ? FColor(110,145,151) : FColor(93,78,76);
    const FColor Glow = FloorNumber == 1 ? FColor(232,223,174) : FloorNumber == 2 ? FColor(136,224,230) : FColor(248,152,77);
    const FVector Center = Room.Center;
    FRegionDecor Decor = NewRegionAssembly(GetWorld(),Geometry,Center);
    if (!Decor.Owner) return;
    auto Block = [&](FVector Position,FVector Size,FColor Color,FRotator Turn=FRotator::ZeroRotator)
        { Decor.Add(TEXT("Cube"),Position,Size,Turn,Color,TEXT("AreaLandmark"),Color==Glow ? .17f : 0.f); };
    auto Ring = [&](FVector Pivot,float Radius,int32 Count,FColor Color)
    {
        for (int32 I=0; I<Count; ++I)
        {
            const FRotator Turn(0,360.*I/Count,0);
            Block(Pivot+Turn.Vector()*Radius,FVector(18,5.85*Radius/Count,4),Color,Turn);
        }
    };
    auto AddMobile = [&](FVector Base,FVector Size,FColor Color,float Bob,float Spin) -> AActor*
    {
        FRegionDecor Part = NewRegionAssembly(GetWorld(),Geometry,Base,true);
        if (!Part.Owner) return nullptr;
        Part.Add(TEXT("Cube"),Base,Size,FRotator::ZeroRotator,Color,TEXT("MovingScenery"));
        MovingProps.Add(FMotionProp{Part.Owner,Base,Room.Id,2.4f,Bob,Spin});
        return Part.Owner;
    };
    auto Wheel = [&](FVector Pivot,double Radius,double Yaw=0)
    {
        FRegionDecor Rotor = NewRegionAssembly(GetWorld(),Geometry,Pivot,true);
        if (!Rotor.Owner) return;
        const FRotator Axis(0,Yaw,0);
        Rotor.Owner->SetActorRotation(Axis);
        for (int32 I=0; I<12; ++I)
        {
            const FRotator Turn(0,Yaw,I*30);
            const FVector Spoke = Turn.RotateVector(Up);
            Rotor.Add(TEXT("Cube"),Pivot+Spoke*Radius,FVector(58,Radius*.55,32),Turn,Sand,TEXT("GateWheel"));
            if (!(I%2)) Rotor.Add(TEXT("Cube"),Pivot+Spoke*(Radius*.5),FVector(47,30,Radius),Turn,Truss);
            if (!(I%3)) Rotor.Add(TEXT("Cube"),Pivot+Spoke*Radius-Axis.Vector()*32,
                FVector(19,32,31),Turn,Gold,TEXT("GateWheel"));
        }
        Block(Pivot,FVector(127,56,56),Gold,Axis);
        Block(Pivot-Axis.Vector()*66,FVector(14,37,37),Ink,Axis);
        MovingProps.Add(FMotionProp{Rotor.Owner,Pivot,Room.Id,1.f,0,-18.f});
    };
    auto Figure = [&](FVector Base,FColor Coat,bool bMoving)
    {
        FRegionDecor Body = NewRegionAssembly(GetWorld(),Geometry,Base+Up*80,bMoving);
        if (!Body.Owner) return;
        auto Part = [&](FVector Delta,FVector Size,FColor Paint)
            { Body.Add(TEXT("Cube"),Base+Delta,Size,FRotator::ZeroRotator,Paint,TEXT("Guide"),Paint==Sand ? .19f : .055f); };
        Part(FVector(0,0,86),FVector(53,66,72),Coat);
        Part(FVector(0,0,145),FVector(54,57,50),Sand);
        Part(FVector(0,0,172),FVector(72,79,13),Oak);
        Part(FVector(0,0,184),FVector(57,59,18),Coat);
        Part(FVector(35,0,92),FVector(26,61,58),Oak);
        Part(FVector(-3,0,122),FVector(59,71,13),Gold);
        Part(FVector(-28,20,104),FVector(8,14,32),Gold);
        Part(FVector(-13,0,177),FVector(54,63,6),Gold);
        Part(FVector(-28,0,135),FVector(4,11,4),Oak);
        for (int32 S : {-1,1})
        {
            Part(FVector(-28,S*13,149),FVector(4,7,9),Ink);
            Part(FVector(0,S*17,29),FVector(29,27,54),Ink);
            Part(FVector(-5,S*43,91),FVector(27,22,60),Coat);
            Part(FVector(-8,S*43,56),FVector(19,22,18),Sand);
        }
        if (bMoving) Room.EventActor = Body.Owner;
    };
    if (Room.Type == R::Start)
    {
        const FVector Dir = (Rooms[1].Center-Center).GetSafeNormal2D(), Side(-Dir.Y,Dir.X,0);
        const FRotator Rot = Dir.Rotation();
        const FVector Gate = Center+Dir*1110;
        for (int32 S : {-1,1})
        {
            const FVector Pier = Gate+Side*(S*530);
            MakeBox(Pier+Up*430,FVector(204,213,860),Rot.Yaw,FLinearColor(Truss));
            for (int32 Layer=0; Layer<6; ++Layer)
            {
                Block(Pier+Up*(80+Layer*148),FVector(214,228+(Layer%2)*26,141),Truss,Rot);
                Block(Pier-Dir*110+Up*(90+Layer*148),FVector(14,79,23),Glow,Rot);
            }
            Block(Pier-Side*(S*205)+Up*927,FVector(237,597,109),Accent,FRotator(0,Rot.Yaw,S*5));
            if (FloorNumber == 1)
            {
                for (int32 Vine=0; Vine<8; ++Vine)
                    Block(Pier-Dir*136+Side*FMath::Sin(Vine*.93)*94+Up*(80+Vine*92),FVector(48,62,138),
                        Vine%2 ? Accent : Oak,FRotator(0,Rot.Yaw,S*22));
                Block(Pier+Up*1140+Dir*215,FVector(155,176,502),Ink,Rot);
                Block(Pier+Up*1401+Dir*215,FVector(221,591,244),Sand,Rot);
            }
            else if (FloorNumber == 2) Wheel(Pier-Dir*175+Up*474,182,Rot.Yaw);
            else for (int32 Vent=0; Vent<4; ++Vent)
                AddMobile(Pier-Dir*116+Side*((Vent-1.5)*37)+Up*307,FVector(25,19,157),Glow,13,0);
        }
        return;
    }
    if (Room.Type == R::Combat || Room.Type == R::Passage)
    {
        for (int32 S : {-1,1})
        {
            const double Reach = Room.HalfExtent.X-99;
            if (FloorNumber == 2) Wheel(Center+FVector(S*Reach,513,357),127);
            else for (int32 J=0; J<4; ++J)
            {
                Block(Center+FVector(S*Reach,S*(389+55*J),221),FVector(78,27,351),Truss);
                Block(Center+FVector(S*(Reach-39),S*(389+55*J),215),FVector(8,16,230),Glow);
            }
            if (Room.bElite) for (int32 Tooth=-2; Tooth<=2; ++Tooth)
            {
                const FVector Base = Center+FVector(S*Reach,-S*(643+79*Tooth),377);
                Block(Base,FVector(75,64,125+39*FMath::Abs(Tooth)),Gold,FRotator(0,0,45));
            }
        }
        return;
    }

    const FVector Site = RogueRegion::ServicePoint(Room);
    if (Room.Type == R::Boss)
    {
        if (IsFinalArena())
        {
            for (int32 K=0; K<12; ++K)
            {
                const FRotator Rot(0,K*30,0);
                const FVector Position = Center+Rot.Vector()*2340+Up*(645+(K%3)*89);
                AddMobile(Position,FVector(260,281,66),K%3==0 ? Gold : K%3==1 ? Teal : Accent,32,5);
            }
        }
        Ring(Site+Up*15,244,20,Gold);
        for (int32 Slot=1; Slot<=3; ++Slot)
        {
            const FVector Plinth = Site + FVector(IsFinalArena() ? -198 : 193,(Slot-2)*110,0);
            Block(Plinth+Up*32,FVector(76,97,62),Ink);
            Block(Plinth+Up*72,FVector(80,99,12),Sand);
            if (IsFinalArena() || Slot <= WedgeCount || Slot == FloorNumber)
            {
                const FColor Stone = Slot==1 ? Gold : Slot==2 ? Teal : FColor(247,121,57);
                AActor* Wedge = AddMobile(Plinth+Up*125,FVector(43,44,81),Stone,8,31);
                if (Wedge) Wedge->Tags.Add(TEXT("ExitWedge"));
                if (Slot == FloorNumber) Room.EventActor = Wedge;
            }
        }
    }
    if (Room.Type == R::Shop || Id == 0)
    {
        Ring(Center+FVector(727,741,12),137,16,Gold);
        // A fresh game still has its camp in the world. Instantiate district
        // targets on the first visit, or here when restoring an explored shop.
        if (Room.bDiscovered)
            if (auto* Target = RogueRegion::SpawnPracticeTarget(GetWorld(),Room)) Geometry.Add(Target);
    }
    if (Room.Type == R::Shop)
    {
        const FVector Booth = Site + FVector(204,0,0);
        Figure(Booth+FVector(65,0,0),Accent,false);
        MakeBox(Booth+FVector(-38,0,47),FVector(94,408,94),0,FLinearColor(Truss));
        Block(Booth+FVector(-38,0,95),FVector(101,442,14),Sand);
        for (int32 Sign : {-1,1})
        {
            Block(Booth+FVector(84,Sign*196,145),FVector(29,28,300),Truss);
            Block(Booth+FVector(-91,Sign*195,168),FVector(16,16,152),Truss);
            Block(Booth+FVector(-99,Sign*195,228),FVector(39,41,57),Glow);
            Block(Booth+FVector(-99,Sign*195,195),FVector(46,47,12),Gold);
            Block(Booth+FVector(-99,Sign*195,257),FVector(46,47,10),Ink);
            Block(Booth+FVector(-92,Sign*176,47),FVector(18,21,88),Ink);
            for (int32 Fit : {-1,1})
                Block(Booth+FVector(-104,Sign*176,47+Fit*27),FVector(9,19,14),Gold);
        }
        Block(Booth+FVector(-91,0,47),FVector(13,272,68),Accent);
        Block(Booth+FVector(-101,0,47),FVector(13,52,16),Sand);
        Block(Booth+FVector(-101,0,47),FVector(14,16,52),Sand);
        for (int32 Lane=-3; Lane<=3; ++Lane)
        {
            Block(Booth+FVector(0,Lane*68,286),FVector(263,67,19),Lane%2 ? Accent : Sand,FRotator(12,0,0));
            Block(Booth+FVector(-125,Lane*68,252),FVector(17,67,26),Lane%2 ? Accent : Sand);
        }
        if (Room.bCharted && FloorNumber == 3)
        {
            // The same teal sail as the shipping chart identifies the loan
            // service. Keep the marker above the canopy and the aisle clear.
            const FVector Keel = Booth + FVector(-18,0,327);
            for (int32 Tier=0; Tier<3; ++Tier)
                Block(Keel+Up*(Tier*13),FVector(68+Tier*7,116+Tier*42,14),Tier==1 ? Gold : Oak);
            Block(Keel+FVector(0,18,101),FVector(11,11,141),Truss);
            for (int32 Reef=0; Reef<5; ++Reef)
            {
                Block(Keel+FVector(-2,-39+Reef*9,57+Reef*22),FVector(14,96-Reef*18,22),Reef==1 ? Sand : Teal);
                if (Reef<3) Block(Keel+FVector(-2,56-Reef*7,57+Reef*22),FVector(14,59-Reef*14,22),Sand);
            }
            Block(Keel+FVector(0,42,162),FVector(14,45,21),Gold);
        }
        for (int32 Item=-1; Item<=1; ++Item)
        {
            const FVector Bottle = Booth+FVector(-52,Item*105,120);
            const FColor Liquid = Item==0 ? Teal : Item<0 ? Gold : Glow;
            Block(Bottle,FVector(31,31,37),Liquid);
            Block(Bottle+Up*23,FVector(18,18,14),Liquid);
            Block(Bottle+Up*32,FVector(22,22,8),Oak);
            Block(Bottle+FVector(-16,0,0),FVector(3,16,11),Sand);
        }
        if (FloorNumber >= 2)
        {
            const FVector Bench = Site+FVector(0,-415,0);
            MakeBox(Bench+Up*39,FVector(152,164,78),0,FLinearColor(Ink));
            Block(Bench+Up*84,FVector(162,174,14),Sand);
            for (int32 K=0; K<3; ++K)
                AddMobile(Bench+FVector(0,(K-1)*47,140),FVector(31,31,54),K==0 ? Gold : K==1 ? Teal : Glow,8,32);
            if (FloorNumber==2)
            {
                const FVector Axle=Bench+FVector(120,-360,267);
                Wheel(Axle,146);
                Block(Axle+FVector(69,0,-121),FVector(59,71,281),Truss);
                Block(Axle+FVector(69,0,-236),FVector(118,139,55),Ink);
            }
        }
        else
        {
            MakeBox(Booth+FVector(250,-235,230),FVector(115,126,460),0,FLinearColor(Oak));
            Crown(Decor,Booth+FVector(244,-211,508),FRotator(0,9,0),1.66,1);
        }
    }
    if (Room.Type == R::Event)
    {
        switch (Id)
        {
        case 0:
            MakeBox(Site+FVector(112,0,29),FVector(60,403,58),0,FLinearColor(Oak));
            for (int32 S : {-1,1})
            {
                Block(Site+FVector(96,S*186,105),FVector(33,31,210),Oak);
                Block(Site+FVector(74,S*77,133),FVector(21,37,166),S>0 ? Gold : Teal,FRotator(0,0,S*15));
                Block(Site+FVector(74,S*62,178),FVector(32,76,16),Ink);
            }
            for (int32 K : {59,142}) Block(Site+FVector(97,0,K),FVector(20,378,25),Oak);
            break;
        case 1:
            Block(Center+FVector(0,473,3),FVector(2650,813,6),Ink);
            for (int32 Step=0; Step<=4; ++Step)
            {
                const FVector P = RogueRegion::BridgePoint(Room,Step);
                const double Rise = P.Z-Center.Z;
                if (auto* Tile = MakeBox(P-Up*(Rise*.5),FVector(343,355,Rise),0,FLinearColor(Truss)))
                    Tile->Tags.Add(TEXT("BridgeStep"));
                for (int32 S : {-1,1})
                {
                    Block(P+FVector(0,S*162,3),FVector(337,18,6),Gold);
                    Block(P+FVector(0,S*25,5),FVector(105,22,7),Sand,FRotator(0,-S*36,0));
                }
            }
            Wheel(RogueRegion::BridgePoint(Room,4)+FVector(130,0,134),86);
            break;
        case 2:
            Figure(Site,Teal,true);
            for (int32 X=-7; X<=7; ++X) Block(Center+FVector(X*114,0,5),FVector(69,13,4),Sand);
            for (int32 S : {-1,1}) Block(Center+FVector(889,S*126,112),FVector(36,42,224),Accent);
            break;
        case 3:
            for (int32 S : {-1,1})
            {
                Wheel(Site+FVector(150,S*431,231),169);
                for (int32 J=-3; J<=3; ++J) Block(Site+FVector(193,S*431+J*64,155),FVector(55,48,306),S<0 ? Teal : Gold);
                for (int32 J : {-1,1})
                    Block(Site+FVector(76,S*431,236),FVector(29,105,23),Glow,FRotator(0,0,S<0 ? J*45+45 : J*43));
            }
            break;
        case 4:
            Ring(Center+Up*16,300,29,Gold);
            Wheel(Center+FVector(274,0,127),107);
            for (int32 K : {-1,1}) Block(Center+FVector(355,K*57,82),FVector(139,20,142),Sand);
            break;
        case 5:
        {
            const FVector Chart = Site+FVector(244,0,0);
            MakeBox(Chart+Up*54,FVector(265,361,108),0,FLinearColor(Oak));
            Block(Chart+Up*113,FVector(288,371,14),Sand);
            for (int32 K=-1; K<=1; ++K)
            {
                Block(Chart+FVector(K*40,K*106,125),FVector(75,85,9),K==0 ? Gold : K<0 ? Teal : Accent);
                Block(Chart+FVector(K*40,K*106,154),FVector(29,26,57+K*14),Ink);
            }
            break;
        }
        case 6:
        {
            const FVector Anvil = Site+FVector(236,0,0);
            Block(Anvil+Up*133,FVector(252,321,31),Sand);
            for (int32 S : {-1,1})
            {
                Block(Anvil+FVector(105,S*149,184),FVector(57,54,246),Truss);
                AddMobile(Anvil+FVector(65,S*72,192),FVector(71,62,65),Glow,19,21);
            }
            break;
        }
        case 7:
            Ring(Center+Up*7,980,66,Gold);
            for (int32 K=0; K<4; ++K)
            {
                const FRotator Turn(0,K*90,0);
                const FVector Nozzle = Center+Turn.RotateVector(FVector(-1260,-450,88));
                MakeBox(Nozzle,FVector(321,376,173),Turn,FLinearColor(Ink));
                for (int32 S=-2; S<=2; ++S)
                    Block(Nozzle+Turn.RotateVector(FVector(161,S*63,17)),FVector(11,32,98),Glow,Turn);
            }
            break;
        case 8:
            Figure(Site+FVector(123,0,0),Accent,false);
            MakeBox(Site+FVector(40,-209,67),FVector(137,86,126),0,FLinearColor(Oak));
            for (int32 K=-1; K<=1; ++K)
            {
                Block(Site+FVector(40,-209+K*31,67),FVector(142,28,129),Oak);
                Block(Site+FVector(40,-209+K*31,144),FVector(148,28,24),Sand);
            }
            break;
        default: break;
        }
    }
    if (Room.Type == R::Event) BuildEventOutcome(GetWorld(),Geometry,Room);
    const FVector Marker = Site+Up*(Room.Type == R::Shop ? 367 : 269);
    // Keep the marker's accent on one independently tintable instance.
    {
        FRegionDecor Beacon = NewRegionAssembly(GetWorld(),Geometry,Marker,true);
        if (Beacon.Owner)
        {
            Beacon.Add(TEXT("Cube"),Marker,FVector(42,42,42),FRotator(35,0,45),Gold,TEXT("MovingScenery"));
            MovingProps.Add(FMotionProp{Beacon.Owner,Marker,Room.Id,2.4f,10,48});
            Room.EventMarker = Beacon.Owner;
        }
    }
    SetEventMarker(Room);
}

void ARogueliteDungeon::SetEventMarker(FRogueliteRoom& Room)
{
    using S = ERogueEventState;
    if (!Room.EventMarker.IsValid()) return;
    if (Room.Type == ERogueliteRoomType::Boss)
    {
        Room.EventMarker->SetActorHiddenInGame(IsFinalArena() ? bFinalConfirmed : !bRegionExitReady);
        if (Room.EventActor.IsValid()) Room.EventActor->SetActorHiddenInGame(!IsRewardClaimed(Room.Id));
        return;
    }
    const bool bClosed = Room.EventState >= S::Complete;
    Room.EventMarker->SetActorHiddenInGame(Room.EventState == S::Running);
    const FLinearColor Color = Room.EventState == S::Complete ? FLinearColor(.14f,.82f,.38f) :
        bClosed ? FLinearColor(.3f,.32f,.34f) : Room.EventState == S::Prize ? FLinearColor(.18f,.79f,.91f) : FLinearColor(1,.64f,.13f);
    TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Room.EventMarker.Get());
    const float Strength = bClosed ? .08f : .42f;
    const float Paint[] = {Color.R,Color.G,Color.B,Color.R*Strength,Color.G*Strength,Color.B*Strength};
    for (auto* Group : Groups)
        if (Group->GetInstanceCount()>0) Group->SetCustomData(0,MakeArrayView(Paint),true);
    if (!Room.EventActor.IsValid()) return;
    if (Room.EventId==2)
    {
        Room.EventActor->SetActorHiddenInGame(bClosed);
        if (!bClosed) Room.EventActor->SetActorLocation(RogueRegion::ServicePoint(Room)+FVector(0,0,80));
        return;
    }
    const bool Completed = Room.EventState==S::Complete;
    TInlineComponentArray<UInstancedStaticMeshComponent*> Changes(Room.EventActor.Get());
    for (auto* Piece : Changes)
    {
        const bool Show = Piece->ComponentHasTag(EventStopped) ? bClosed && !Completed :
            Completed && (!Piece->ComponentHasTag(EventFirst) || Room.ResultIndex==1) &&
                         (!Piece->ComponentHasTag(EventSecond) || Room.ResultIndex==2);
        Piece->SetVisibility(Show);
        if (Piece->ComponentHasTag(FixedBridge))
        {
            // Restored planks really support a return walk. They never cover a
            // doorway or contribute temporary nav geometry during the challenge.
            Piece->SetCollisionObjectType(ECC_WorldStatic);
            Piece->SetCollisionResponseToAllChannels(ECR_Block);
            Piece->SetCollisionEnabled(Show ? ECollisionEnabled::QueryAndPhysics : ECollisionEnabled::NoCollision);
        }
    }
}

void ARogueliteDungeon::TickScenery(float DeltaSeconds)
{
    // The chest commits the grant before its lid shuts. Show the earned
    // stone now while keeping the exit unavailable until the animation ends.
    if (CurrentRoomId==4 && !bRegionExitReady && Rooms.IsValidIndex(4))
    {
        auto& Guard = Rooms[4];
        if (Guard.EventActor.IsValid() && Guard.EventActor->IsHidden() && IsRewardClaimed(4))
            Guard.EventActor->SetActorHiddenInGame(false);
    }
    SceneryClock += DeltaSeconds;
    for (const FMotionProp& Part : MovingProps)
    {
        AActor* Actor = Part.Actor.Get();
        if (!Actor || Part.RoomId != CurrentRoomId || Actor->IsHidden()) continue;
        if (Actor->ActorHasTag(TEXT("RegionCurrent")))
        {
            const FRogueliteRoom& Here = Rooms[Part.RoomId];
            const double Span = Here.HalfExtent.X*.19;
            const double Travel = FMath::Fmod(double(SceneryClock)*Part.Speed,Span)-.5*Span;
            Actor->SetActorLocation(Part.Home+FVector(Part.Home.Y>Here.Center.Y ? Travel : -Travel,0,0));
            continue;
        }
        if (Part.Bob != 0)
            Actor->SetActorLocation(Part.Home+FVector(0,0,Part.Bob*FMath::Sin(SceneryClock*Part.Speed + Part.Home.X*.01)));
        if (Part.Spin != 0)
            Actor->AddActorLocalRotation(Part.Spin < 0 ? FRotator(0,0,Part.Spin*DeltaSeconds) : FRotator(0,Part.Spin*DeltaSeconds,0));
    }
}

