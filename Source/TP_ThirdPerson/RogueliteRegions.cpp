#include "RogueliteDungeon.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
    // Decorative meshes share material/shape batches within a room and never influence combat traces.
    struct FRegionDecor
    {
        AActor* Owner;
        UMaterialInterface* Material;
        TMap<FString, UInstancedStaticMeshComponent*> Groups;

        void Add(const TCHAR* Shape, FVector Position, FVector Dimensions, FRotator Rotation,
                 FColor Paint, FName GroupTag = NAME_None)
        {
            const FString Key = FString::Printf(TEXT("%s.%s.%s"), Shape, *Paint.ToHex(), *GroupTag.ToString());
            UInstancedStaticMeshComponent*& Group = Groups.FindOrAdd(Key);
            if (!Group)
            {
                const FString Asset = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape);
                UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Asset);
                if (!Mesh) return;
                Group = NewObject<UInstancedStaticMeshComponent>(Owner);
                Owner->AddInstanceComponent(Group);
                Group->SetupAttachment(Owner->GetRootComponent());
                Group->SetMobility(EComponentMobility::Static);
                Group->SetStaticMesh(Mesh);
                Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Group->SetCanEverAffectNavigation(false);
                if (!GroupTag.IsNone()) Group->ComponentTags.Add(GroupTag);
                if (Material)
                {
                    UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Material, Group);
                    MID->SetVectorParameterValue(TEXT("Tint"), FLinearColor(Paint));
                    Group->SetMaterial(0, MID);
                }
                Group->RegisterComponent();
            }
            Group->AddInstance(FTransform(Rotation, Position, Dimensions / 100.0), true);
        }
    };
}

const TCHAR* ARogueliteDungeon::GetPlaceName(const FRogueliteRoom& Room) const
{
    static const TCHAR* Sites[][3] = {
        { TEXT("断碑林地"), TEXT("树冠石径"), TEXT("苔阶空地") },
        { TEXT("双岸水门"), TEXT("引水桥庭"), TEXT("潮痕堤岸") },
        { TEXT("铸铁炉庭"), TEXT("风箱侧廊"), TEXT("赤铜工场") }
    };
    if (Room.Type == ERogueliteRoomType::Boss) return FloorNumber == 1 ? TEXT("古门禁地") : FloorNumber == 2 ? TEXT("潮心闸口") : TEXT("炉心大厅");
    if (Room.Type == ERogueliteRoomType::Start) return FloorNumber == 1 ? TEXT("林口营地") : FloorNumber == 2 ? TEXT("堤岸入口") : TEXT("熔炉前庭");
    if (Room.Type == ERogueliteRoomType::Passage) return FloorNumber == 1 ? TEXT("树荫驿道") : FloorNumber == 2 ? TEXT("静水驿道") : TEXT("运矿驿道");
    return Sites[FMath::Clamp(FloorNumber - 1, 0, 2)][Room.TemplateIndex % 3];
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
    FRegionDecor Decor{Scenery, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/V7/M_RegionInstanceTint.M_RegionInstanceTint")), {}};

    const int32 QuarterTurns = Room.TemplateIndex == 1 ? 2 : Room.TemplateIndex == 2 ? 1 : 0;
    const float Yaw = QuarterTurns * 90.0f;
    const FVector Across = FRotator(0,Yaw,0).Vector();
    const FVector Along(-Across.Y,Across.X,0);
    const FVector Up = FVector::UpVector;
    const double W = QuarterTurns % 2 ? Room.HalfExtent.Y : Room.HalfExtent.X;
    const double H = QuarterTurns % 2 ? Room.HalfExtent.X : Room.HalfExtent.Y;
    auto At = [&](double X, double Y, double Z = 0) { return Room.Center + Across*X + Along*Y + Up*Z; };
    auto Detail = [&](const TCHAR* Mesh, FVector Pos, FVector Size, FColor Color, FName Tag = NAME_None, float Turn = 0)
    { Decor.Add(Mesh, Pos, Size, FRotator(0,Yaw+Turn,0), Color, Tag); };
    auto Solid = [&](FVector Position, FVector Size, FColor Color, FName Tag, bool Cover = false, float Pitch = 0)
    {
        AActor* Block = MakeBox(Position, Size, FRotator(Pitch, Yaw, 0), FLinearColor(Color));
        if (Block)
        {
            Block->Tags.Add(Tag);
            if (Cover) Block->Tags.Add(TEXT("RoomCover"));
        }
    };
    const bool Combat = Room.Type == ERogueliteRoomType::Combat || Room.Type == ERogueliteRoomType::Boss;
    const FName Landmark(TEXT("AreaLandmark"));
    if (FloorNumber == 1)
    {
        // Both ramp tops meet the top of the seventy-two-centimetre forest terrace.
        const FVector Shelf = At(-.48*W,-.68*H);
        const FColor Stone(119,119,99), Moss(120,156,87), Bark(106,78,55);
        Solid(Shelf+Up*36,FVector(660,490,72),Moss,TEXT("RuinTerrace"));
        constexpr double Rise = 72, Run = 320, Thickness = 12;
        const double Slope = FMath::RadiansToDegrees(FMath::Atan(Rise / Run));
        for (int32 End : {-1,1})
        {
            const FVector Ramp = Shelf + Across*(End*(330+Run*.5));
            Solid(Ramp+Up*(Rise*.5-Thickness*.5),FVector(FMath::Sqrt(Run*Run+Rise*Rise)+4,490,Thickness),
                  Moss,TEXT("RuinRamp"),false,-End*Slope);
        }
        for (int32 I=0;I<3;++I)
            Detail(TEXT("Cube"),Shelf+Across*(-210+I*205)+Along*245+Up*30,FVector(175,14,45),Stone);
        const FVector Tree = At(.52*W,.49*H);
        Solid(Tree+Up*105,FVector(138,144,210),Bark,TEXT("RuinTree"),true);
        Detail(TEXT("Cylinder"),Tree+Up*254,FVector(80,85,124),Bark,Landmark);
        Detail(TEXT("Sphere"),Tree+Up*380,FVector(420,380,236),FColor(62,117,79),Landmark);
        Detail(TEXT("Sphere"),Tree+Across*113-Along*28+Up*340,FVector(248,250,148),FColor(109,158,88),Landmark);
        Detail(TEXT("Sphere"),Tree-Across*98+Along*50+Up*375,FVector(248,228,166),FColor(75,142,96),Landmark);
        const FVector Broken = At(-.42*W,.32*H);
        Solid(Broken+Up*131,FVector(238,154,262),Stone,TEXT("RuinStandingStone"),true);
        Detail(TEXT("Cube"),Broken+Up*268,FVector(230,158,14),Moss,Landmark);
        if (Combat)
        {
            const FVector Fallen = At(.33*W,-.39*H);
            Solid(Fallen+Up*39,FVector(370,130,78),Stone,TEXT("LowFlightCover"),true);
            Detail(TEXT("Cube"),Fallen+Up*80,FVector(320,123,7),Moss);
        }
        // Broad, irregular meadow edges give the open fighting lane a legible silhouette.
        for (int32 Edge : {-1,1})
        {
            for (int32 Clump=0;Clump<5;++Clump)
            {
                const FVector Patch = At((Clump-2)*W*.32,Edge*(.76+.06*(Clump%2))*H);
                Detail(TEXT("Cylinder"),Patch+Up*(1+Clump*.14),FVector(425,220,2),FColor(107,143,81),NAME_None,Clump*21);
                for(int32 Sprig=0;Sprig<3;++Sprig)
                {
                    const FVector P = Patch+Across*(Sprig*29-40)+Along*(Sprig%2?24:-21);
                    Detail(TEXT("Cone"),P+Up*(17+Sprig*4),FVector(31,30,34+Sprig*8),FColor(81,133,68));
                }
            }
        }
        for (int32 I=0;I<11;++I)
        {
            const double X=(-.78 + I*.152)*W, Y=(I%2 ? .86 : -.86)*H;
            Detail(TEXT("Cylinder"),At(X,Y,4),FVector(76+(I%3)*26,97,8),FColor(112,148,85));
            Detail(TEXT("Cone"),At(X+22,Y+15,39),FVector(58,62,74),FColor(67,127,75));
            Detail(TEXT("Cone"),At(X-14,Y+6,27),FVector(35,46,49),FColor(100,161,82));
        }
    }
    else if (FloorNumber == 2)
    {
        // A length of shallow canal ends before the side gates. Players can cross the central bridge or either bank.
        const FColor Water(65,159,174), Ripple(144,210,204), Stone(108,143,146), Brass(201,168,94);
        Detail(TEXT("Cube"),At(0,0,2),FVector(468,H*1.56,4),Water,Landmark);
        for (int32 I=-6;I<=6;++I)
        {
            if (FMath::Abs(I)<=1) continue;
            Detail(TEXT("Cube"),At((I%3)*28,I*H*.106,4.7),FVector(125,6,2),Ripple,NAME_None,8);
        }
        Solid(At(0,0,5),FVector(758,320,10),Stone,TEXT("TideBridge"));
        for (int32 I=-4;I<=4;++I) Detail(TEXT("Cube"),At(I*77,0,10.5),FVector(5,310,2),FColor(136,159,159));
        // Recessed quay slabs and paired edge courses follow the two banks. Leave central
        // approaches and the warning-colour range clear.
        for (int32 Bank : {-1,1})
        {
            for (int32 Tile=-4;Tile<=4;++Tile)
            {
                const double Y=Tile*H*.163;
                Detail(TEXT("Cube"),At(Bank*418,Y,1.1),FVector(286,H*.153,2.2),
                    Tile%2 ? FColor(100,131,135) : FColor(109,139,138));
                Detail(TEXT("Cube"),At(Bank*(W*.74+((Tile+4)%2)*33),Y,1.4),FVector(210,H*.143,2.8),
                    FColor(117,141,140));
            }
            Detail(TEXT("Cube"),At(Bank*246,0,2.4),FVector(18,H*1.59,4.8),FColor(181,171,128));
        }
        for (int32 Side : {-1,1})
        {
            const FVector Dam = At(Side*307,Side*.44*H);
            Solid(Dam+Up*120,FVector(122,520,240),Stone,TEXT("TideParapet"),true);
            Detail(TEXT("Cube"),Dam+Up*246,FVector(138,540,14),FColor(155,184,172),Landmark);
            const FVector Beacon = Dam+Along*(Side*184);
            Detail(TEXT("Cylinder"),Beacon+Up*308,FVector(89,89,116),Brass,Landmark);
            Detail(TEXT("Cone"),Beacon+Up*396,FVector(132,132,85),FColor(70,113,126),Landmark);
            const FVector Weir = At(-Side*307,Side*.34*H);
            Solid(Weir+Up*38,FVector(106,348,76),FColor(126,156,149),TEXT("LowFlightCover"),true);
            Detail(TEXT("Cube"),Weir+Up*79,FVector(107,333,7),Brass);
        }
    }
    else
    {
        const FColor Iron(102,88,84), Soot(69,65,70), Copper(196,115,72), Ember(248,128,53);
        for (int32 Side : {-1,1})
        {
            const FVector Base = At(Side*.40*W,Side*.43*H);
            const double Height = Side == 1 ? 270 : 220;
            Solid(Base+Up*(Height*.5),FVector(362,342,Height),Iron,TEXT("ForgeFurnace"),true);
            Detail(TEXT("Cube"),Base+Up*(Height+11),FVector(388,364,22),Copper,Landmark);
            Detail(TEXT("Cylinder"),Base+Up*(Height+96),FVector(118,118,170),Soot,Landmark);
            Detail(TEXT("Cylinder"),Base+Up*(Height+190),FVector(141,141,22),Copper,Landmark);
            for (int32 I=-1;I<=1;++I)
                Detail(TEXT("Cube"),Base-Across*(Side*182)+Along*(I*42)+Up*88,FVector(5,17,97),Ember,Landmark);
            const FVector Rack = At(-Side*.37*W,Side*.34*H);
            Solid(Rack+Up*40,FVector(412,110,80),Soot,TEXT("LowFlightCover"),true);
            for (int32 I=-2;I<=2;++I)
                Detail(TEXT("Cube"),Rack+Across*(I*75)+Up*81,FVector(23,100,5),Copper);
        }
        for (int32 I=0;I<7;++I)
            Detail(TEXT("Cube"),At(-W*.66+I*140,H*.79,3),FVector(22,198,5),Iron);
        for (int32 Side : {-1,1})
            Detail(TEXT("Cube"),At(-W*.66+420,H*.79+Side*67,6),FVector(880,10,6),Copper);
        for (int32 Bank : {-1,1})
        {
            // Bolted iron work pads reach each hearth; a flush service rail runs round its back.
            const FVector Hearth = At(Bank*.40*W,Bank*.43*H);
            for(int32 X=-1;X<=1;++X)
                for(int32 Y=-1;Y<=1;++Y)
                {
                    const FVector Pad = Hearth+Across*(X*246)+Along*(Y*228)+Up*1.6;
                    Detail(TEXT("Cube"),Pad,FVector(239,221,3.2),(X+Y)%2 ? FColor(94,80,76) : FColor(105,87,80));
                    Detail(TEXT("Cube"),Pad+Across*99+Along*87+Up*1.9,FVector(13,13,2),Copper);
                }
            for(int32 Slab=0;Slab<8;++Slab)
            {
                const FVector Bed = At(Bank*W*.79,(-.69+Slab*.185)*H,1.4);
                Detail(TEXT("Cube"),Bed,FVector(174,214,2.8),FColor(86,76,76));
            }
            for(int32 Rail : {-1,1})
                Detail(TEXT("Cube"),At(Bank*W*.79+Rail*54,0,4.2),FVector(10,H*1.49,5),FColor(158,109,79));
        }
    }

    // Frame each arena with the local architecture. Keep the door axis open even on a wall
    // that a different seed may turn into an exit. The relief projects only from the wall face.
    for (int32 Face = 0; Face < 4; ++Face)
    {
        const FRotator WallYaw(0, Face * 90, 0);
        const FVector Out = WallYaw.Vector(), Side(-Out.Y, Out.X, 0);
        const double Depth = Face % 2 ? Room.HalfExtent.Y : Room.HalfExtent.X;
        const double Span = Face % 2 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        for (int32 Sign : {-1,1})
        {
            const FVector Pier = Room.Center + Out*(Depth-32) + Side*(Sign*Span*.66);
            if (FloorNumber == 1)
            {
                const double Length = Span-322;
                const double Block = Length/5;
                for (int32 I=0;I<5;++I)
                {
                    const FVector Bluff = Room.Center+Out*(Depth-34)+Side*(Sign*(322+(I+.5)*Block));
                    const int32 Phase=(I+Face+(Sign>0?1:0)+Room.Id)%3;
                    const double Rise=Phase*10;
                    Decor.Add(TEXT("Cube"),Bluff-Out*(9+Phase*4)+Up*(111+Rise),
                        FVector(48,Block-12,188+Rise),WallYaw,FColor(129,126,104));
                    Decor.Add(TEXT("Cube"),Bluff-Out*(Phase*3)+Up*(320+Rise),
                        FVector(39,Block-9,165+Rise),WallYaw,Phase==1?FColor(125,127,99):FColor(137,134,107));
                    Decor.Add(TEXT("Cube"),Bluff+Up*(494+Rise*.55),
                        FVector(93,Block+5,35+Rise*.8),WallYaw,FColor(108,142,80));
                    if (Phase==1)
                        Decor.Add(TEXT("Sphere"),Bluff+Up*538,FVector(157,208,89),WallYaw,FColor(82,126,73));
                }
                Decor.Add(TEXT("Cube"),Pier-Out*10+Up*145,FVector(38,192,290),WallYaw,FColor(124,128,105));
                Decor.Add(TEXT("Cube"),Pier-Out*11+Up*297,FVector(48,213,20),WallYaw,FColor(133,155,107));
                if ((Face + (Sign>0)) % 2 == 0)
                {
                    Decor.Add(TEXT("Cylinder"),Pier-Out*20+Up*437,FVector(72,83,283),WallYaw,FColor(108,86,59));
                    Decor.Add(TEXT("Sphere"),Pier-Out*38+Up*591,FVector(340,500,214),WallYaw,FColor(66,115,77),Landmark);
                    Decor.Add(TEXT("Sphere"),Pier-Out*69+Side*95+Up*584,FVector(270,298,155),WallYaw,FColor(92,144,84),Landmark);
                }
            }
            else if (FloorNumber == 2)
            {
                Decor.Add(TEXT("Cube"),Pier+Up*203,FVector(42,155,406),WallYaw,FColor(113,149,155));
                Decor.Add(TEXT("Cube"),Pier-Out*23+Up*337,FVector(22,132,79),WallYaw,FColor(55,94,104));
                Decor.Add(TEXT("Cube"),Pier-Out*34+Up*300,FVector(44,159,13),WallYaw,FColor(190,168,108));
                Decor.Add(TEXT("Cube"),Pier+Side*(Sign*170)+Up*419,FVector(45,480,22),WallYaw,FColor(125,164,164));
            }
            else
            {
                Decor.Add(TEXT("Cube"),Pier+Up*213,FVector(41,88,426),WallYaw,FColor(107,86,75));
                Decor.Add(TEXT("Cube"),Pier+Side*(Sign*180)+Up*355,FVector(45,529,44),WallYaw,FColor(83,75,76));
                for (int32 Rivet = 0; Rivet<3; ++Rivet)
                    Decor.Add(TEXT("Cube"),Pier-Out*26+Up*(85+Rivet*105),FVector(18,45,14),WallYaw,FColor(190,128,84));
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
        const FColor Mark = Main ? FColor(237,186,83) : FColor(73,202,191);
        const FName Tag = Main ? TEXT("MainTrailMarker") : TEXT("SideTrailMarker");
        const float Edge = FMath::Abs(Out.X)>.5 ? Room.HalfExtent.X : Room.HalfExtent.Y;
        const FVector Portal = Room.Center + Out*(Edge-38);
        if (FloorNumber == 1)
        {
            // Flagstones point towards the gate long before its over-door marker comes into view.
            for (int32 Step=0;Step<7;++Step)
            {
                const FVector Stone = Room.Center + Out*(Edge*(.18+Step*.099)) + Side*(22*FMath::Sin(Step*.8));
                Decor.Add(TEXT("Cylinder"),Stone+Up*(1.7+Step*.03),FVector(134+Step*5,225,2.5),
                    FRotator(0,Out.Rotation().Yaw+(Step%3-1)*8,0),Step%2 ? FColor(167,156,111) : FColor(151,146,103));
            }
        }
        for (int32 Sign : {-1,1})
        {
            const FVector Foot = Portal + Side*(Sign*286);
            Decor.Add(TEXT("Cube"),Foot+Up*153,FVector(68,66,306),Out.Rotation(),FColor(86,97,95),Tag);
            const int32 Bands = Main ? 1 : 2;
            for (int32 Band=0;Band<Bands;++Band)
                Decor.Add(TEXT("Cube"),Foot-Out*38+Up*(223+Band*41),FVector(9,67,23),Out.Rotation(),Mark,Tag);
        }
        for (int32 Dash=0;Dash<3;++Dash)
        {
            const FVector DashPos = Portal - Out*(142+Dash*160);
            for (int32 Sign : {-1,1})
                Decor.Add(TEXT("Cube"),DashPos+Side*(Sign*28)+Up*3,FVector(80,14,4),
                          FRotator(0, Out.Rotation().Yaw-Sign*38, 0),Mark,Tag);
        }
    }
}

