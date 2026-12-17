#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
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
                Group->SetMobility(Owner->GetRootComponent()->GetMobility());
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
    FRegionDecor Decor{Scenery, LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/Roguelite/V7/M_RegionInstanceTint.M_RegionInstanceTint")), {}};

    const FVector Up = FVector::UpVector;
    const double W = Room.HalfExtent.X, H = Room.HalfExtent.Y;
    auto At = [&](double X,double Y,double Z=0) { return Room.Center + FVector(X,Y,Z); };
    const FName Landmark(TEXT("AreaLandmark"));
    const FColor Pale(196,191,155), Brass(201,159,93), Stone(120,125,114), Moss(120,156,87), Bark(98,72,53);
    const FColor Iron(102,88,84), Soot(67,65,71), Copper(196,115,72), Ember(247,126,51), Lake(76,150,159);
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
            const FVector P = At(I*W*.18,Edge*H*(.84+.04*(I%2)),1);
            Decor.Add(TEXT("Cylinder"),P,FVector(370,202,2),FRotator(0,I*19,0),FColor(105,141,84));
            for (int32 Sprig=0; Sprig<3; ++Sprig)
                Cube(P+FVector(Sprig*23-80,35*(Sprig%2),17),FVector(12,14,34+Sprig*7),FColor(81,133,68),I*21);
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
            for (int32 I=-6; I<=6; ++I)
            {
                Cube(At(I*W*.119,Bank*H*(.35+.09*(I%3)),3),FVector(102+6*I,8,1),FColor(132,195,194),7);
                Cube(At(I*W*.128,Bank*H*.789,1.7),FVector(W*.125,H*.175,3.2),FColor(117,144,146));
            }
            Cube(At(0,Bank*H*.69,3),FVector(1.68*W,13,2),Brass);
        }
        for (int32 I=0; I<Bridges; ++I)
        {
            const double Y = I==0 ? 0. : (I==1 ? .46 : -.46)*H;
            const double Span = I==0 ? 500 : 346;
            if (AActor* Deck = MakeBox(At(0,Y,5),FVector(W*1.60,Span,10),0,FLinearColor(FColor(113,144,148))))
                Deck->Tags.Add(TEXT("TideBridge"));
            for (int32 K=-8; K<=8; ++K)
                Cube(At(K*.091*W,Y,10.6),FVector(5,Span,1),FColor(137,164,160));
            for (int32 S : {-1,1}) Cube(At(0,Y+S*(Span*.5-12),11),FVector(W*1.59,13,2),Brass);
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
            Cube(At(I*.209*W,J*.211*H,1),FVector(W*.205,H*.207,1.7),(I+J)%2?FColor(100,83,77):FColor(106,90,82));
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
        }
        else if (F.Type == E::Root)
        {
            for (int32 Branch=-1; Branch<=1; ++Branch)
                Cube(Top+FVector(Branch*116,Branch*83,163+54*(Branch%2)),FVector(278,251,173),Branch?FColor(69,121,77):Moss,Branch*13);
            Cube(Top+Up*61,FVector(114,108,123),Bark);
            for (int32 S : {-1,1}) Cube(Base+FVector(S*130,0,16),FVector(180,82,31),Bark,S*24);
        }
        else if (F.Type == E::Pillar)
        {
            Cube(Top+Up*6,FVector(F.Size.X+23,F.Size.Y+18,13),Moss);
            for (int32 K : {-1,1})
                Cube(Base+FVector(0,K*(.5*F.Size.Y+2),F.Size.Z*.42),FVector(F.Size.X*.58,6,17),Pale);
        }
        else if (F.Type == E::Dam)
        {
            Cube(Top+Up*5,FVector(F.Size.X+12,F.Size.Y+9,11),Pale);
            Decor.Add(TEXT("Cylinder"),Top+Up*51,FVector(59,59,87),FRotator::ZeroRotator,Brass,Landmark);
            Cube(Top+Up*109,FVector(69,69,42),FColor(226,206,134));
            Cube(Top+Up*137,FVector(86,86,18),Lake);
        }
        else if (F.Type == E::Furnace)
        {
            Cube(Top+Up*9,FVector(F.Size.X+27,F.Size.Y+27,21),Copper);
            Decor.Add(TEXT("Cylinder"),Top+Up*102,FVector(132,132,185),FRotator::ZeroRotator,Soot,Landmark);
            Decor.Add(TEXT("Cylinder"),Top+Up*202,FVector(152,152,25),FRotator::ZeroRotator,Copper,Landmark);
            for (int32 S : {-1,1}) for (int32 K=-1; K<=1; ++K)
            {
                Cube(Base+FVector(S*(F.Size.X*.5+2),K*38,102),FVector(7,19,111),Ember);
                Cube(Base+FVector(K*38,S*(F.Size.Y*.5+2),102),FVector(19,7,111),Ember);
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
        for (int32 Sign : {-1,1})
        {
            const FVector Pier = Room.Center + Out*(WallDistance-32) + Side*(Sign*Span*.66);
            if (FloorNumber == 1)
            {
                const double Length = Span-322;
                const double Block = Length/5;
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
        if (Adjacent.bElite)
        {
            for (int32 Tooth=-2; Tooth<=2; ++Tooth)
                Decor.Add(TEXT("Cube"),Portal+Side*(Tooth*65)+Up*(370+FMath::Abs(Tooth)*17),FVector(38,52,52),
                    FRotator(0,Out.Rotation().Yaw,45),FColor(233,118,72),TEXT("EliteTrailMarker"));
        }
        if (Adjacent.Type == ERogueliteRoomType::Event || Adjacent.Type == ERogueliteRoomType::Shop)
        {
            const bool bShop = Adjacent.Type == ERogueliteRoomType::Shop;
            for (int32 S : {-1,1})
                Decor.Add(TEXT("Cube"),Portal+Up*368,FVector(25,104,25),
                    FRotator(0,Out.Rotation().Yaw,bShop ? 45+45*S : S*45),bShop ? FColor(135,232,152) : Mark,Tag);
        }
        if (FloorNumber == 1)
        {
            for (int32 Step=0;Step<7;++Step)
            {
                const FVector Paving = Room.Center + Out*(Edge*(.18+Step*.099)) + Side*(22*FMath::Sin(Step*.8));
                Decor.Add(TEXT("Cylinder"),Paving+Up*(1.7+Step*.03),FVector(134+Step*5,225,2.5),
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

namespace
{
    FRegionDecor NewRegionAssembly(UWorld* World, TArray<TObjectPtr<AActor>>& Parts, FVector Origin, bool bMoving = false)
    {
        AActor* Piece = World->SpawnActor<AActor>();
        if (!Piece) return {nullptr,nullptr,{}};
        Parts.Add(Piece);
        USceneComponent* Base = NewObject<USceneComponent>(Piece);
        Piece->AddInstanceComponent(Base);
        Piece->SetRootComponent(Base);
        Base->SetMobility(bMoving ? EComponentMobility::Movable : EComponentMobility::Static);
        Base->SetWorldLocation(Origin);
        Base->RegisterComponent();
        return { Piece,LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Roguelite/V7/M_RegionInstanceTint.M_RegionInstanceTint")),{} };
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
    for (int32 S : {-1,1})
        Block(0,S*244,359,FVector(Length-46,28,27),Paint);
}

ARogueliteEnemy* RogueRegion::SpawnPracticeTarget(UWorld* World, const FRogueliteRoom& Room)
{
    if (!World || (Room.Type != ERogueliteRoomType::Shop && Room.EventId != 0)) return nullptr;
    FActorSpawnParameters Params;
    Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    const FVector Post = Room.Center+FVector(727,741,98);
    auto* Dummy = World->SpawnActor<ARogueliteEnemy>(Post,FRotator(0,-135,0),Params);
    if (Dummy) Dummy->ConfigureTrainingDummy();
    return Dummy;
}

void ARogueliteDungeon::BuildServiceProps(FRogueliteRoom& Room)
{
    using R = ERogueliteRoomType;
    const int32 Id = Room.EventId;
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
        { Decor.Add(TEXT("Cube"),Position,Size,Turn,Color,TEXT("AreaLandmark")); };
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
    auto Wheel = [&](FVector Pivot,double Radius)
    {
        FRegionDecor Rotor = NewRegionAssembly(GetWorld(),Geometry,Pivot,true);
        if (!Rotor.Owner) return;
        for (int32 I=0; I<12; ++I)
        {
            const FRotator Turn(0,0,I*30);
            const FVector Spoke = Turn.RotateVector(Up);
            Rotor.Add(TEXT("Cube"),Pivot+Spoke*Radius,FVector(58,Radius*.55,32),Turn,Sand,TEXT("GateWheel"));
            if (!(I%2)) Rotor.Add(TEXT("Cube"),Pivot+Spoke*(Radius*.5),FVector(47,30,Radius),Turn,Truss);
        }
        Block(Pivot,FVector(127,56,56),Gold);
        MovingProps.Add(FMotionProp{Rotor.Owner,Pivot,Room.Id,1.f,0,-18.f});
    };
    auto Figure = [&](FVector Base,FColor Coat,bool bMoving)
    {
        FRegionDecor Body = NewRegionAssembly(GetWorld(),Geometry,Base+Up*80,bMoving);
        if (!Body.Owner) return;
        auto Part = [&](FVector Delta,FVector Size,FColor Paint)
            { Body.Add(TEXT("Cube"),Base+Delta,Size,FRotator::ZeroRotator,Paint,TEXT("Guide")); };
        Part(FVector(0,0,86),FVector(53,66,72),Coat);
        Part(FVector(0,0,145),FVector(54,57,50),Sand);
        Part(FVector(0,0,172),FVector(72,79,13),Oak);
        Part(FVector(0,0,184),FVector(57,59,18),Coat);
        Part(FVector(35,0,92),FVector(26,61,58),Oak);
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
            else if (FloorNumber == 2) Wheel(Pier-Dir*175+Up*474,182);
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
        for (int32 K=-1; K<=1; ++K)
        {
            const FVector Plinth = Site + FVector(IsFinalArena() ? -198 : 193,K*110,0);
            Block(Plinth+Up*32,FVector(76,97,62),Ink);
            Block(Plinth+Up*72,FVector(80,99,12),Sand);
            if (IsFinalArena() || K+1 <= FloorNumber)
            {
                AActor* Wedge = AddMobile(Plinth+Up*125,FVector(43,44,81),K==0 ? Teal : K==1 ? FColor(247,121,57) : Gold,8,31);
                if (!IsFinalArena() && K+1==FloorNumber) Room.EventActor = Wedge;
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
        const FVector Booth = Site + FVector(118,0,0);
        Figure(Booth+FVector(65,0,0),Accent,false);
        Block(Booth+FVector(-38,0,47),FVector(88,408,87),Truss);
        Block(Booth+FVector(-38,0,95),FVector(101,442,14),Sand);
        for (int32 Sign : {-1,1})
        {
            Block(Booth+FVector(84,Sign*196,145),FVector(29,28,300),Truss);
            Block(Booth+FVector(-67,Sign*198,232),FVector(39,41,68),Glow);
        }
        for (int32 Lane=-3; Lane<=3; ++Lane)
            Block(Booth+FVector(0,Lane*68,286),FVector(263,67,19),Lane%2 ? Accent : Sand,FRotator(12,0,0));
        for (int32 Item=-1; Item<=1; ++Item)
            Block(Booth+FVector(-52,Item*102,129),FVector(25,29,58),Item==0 ? Teal : Item<0 ? Gold : Glow);
        if (FloorNumber >= 2)
        {
            const FVector Bench = Site+FVector(0,-415,0);
            Block(Bench+Up*39,FVector(152,164,78),Ink);
            Block(Bench+Up*84,FVector(162,174,14),Sand);
            for (int32 K=0; K<3; ++K)
                AddMobile(Bench+FVector(0,(K-1)*47,140),FVector(31,31,54),K==0 ? Gold : K==1 ? Teal : Glow,8,32);
            if (FloorNumber==2) Wheel(Bench+FVector(120,-360,267),146);
        }
        else
        {
            Block(Booth+FVector(250,-235,230),FVector(115,126,460),Oak);
            for (int32 K=-1; K<=1; ++K)
                Block(Booth+FVector(241,-226+K*152,518+K*48),FVector(414,325,192),Accent,FRotator(0,K*15,0));
        }
    }
    if (Room.Type == R::Event)
    {
        switch (Id)
        {
        case 0:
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
            Wheel(Center+FVector(263,0,127),107);
            Block(Center+FVector(345,0,78),FVector(129,168,130),Oak);
            for (int32 K : {-1,1}) Block(Center+FVector(345,K*57,82),FVector(135,20,141),Sand);
            break;
        case 5:
            Block(Site+Up*54,FVector(265,361,108),Oak);
            Block(Site+Up*113,FVector(288,371,14),Sand);
            for (int32 K=-1; K<=1; ++K)
            {
                Block(Site+FVector(K*40,K*106,125),FVector(75,85,9),K==0 ? Gold : K<0 ? Teal : Accent);
                Block(Site+FVector(K*40,K*106,154),FVector(29,26,57+K*14),Ink);
            }
            break;
        case 6:
            Block(Site+Up*59,FVector(217,257,117),Ink);
            Block(Site+Up*133,FVector(252,321,31),Sand);
            for (int32 S : {-1,1})
            {
                Block(Site+FVector(105,S*149,184),FVector(57,54,246),Truss);
                AddMobile(Site+FVector(65,S*72,192),FVector(71,62,65),Glow,19,21);
            }
            break;
        case 7:
            Ring(Center+Up*7,980,66,Gold);
            for (int32 K=0; K<4; ++K)
            {
                const FRotator Turn(0,K*90,0);
                const FVector Nozzle = Center+Turn.RotateVector(FVector(-1260,-450,88));
                Block(Nozzle,FVector(321,376,173),Ink,Turn);
                for (int32 S=-2; S<=2; ++S)
                    Block(Nozzle+Turn.RotateVector(FVector(161,S*63,17)),FVector(11,32,98),Glow,Turn);
            }
            break;
        case 8:
            Figure(Site+FVector(49,0,0),Accent,false);
            for (int32 K=-1; K<=1; ++K)
            {
                Block(Site+FVector(40,-209+K*31,67),FVector(142,28,129),Oak);
                Block(Site+FVector(40,-209+K*31,144),FVector(148,28,24),Sand);
            }
            break;
        default: break;
        }
    }
    const FVector Marker = Site+Up*(Room.Type == R::Shop ? 367 : 269);
    Room.EventMarker = AddMobile(Marker,FVector(42,42,53),Gold,10,48);
    SetEventMarker(Room);
}

void ARogueliteDungeon::SetEventMarker(FRogueliteRoom& Room)
{
    using S = ERogueEventState;
    if (!Room.EventMarker.IsValid()) return;
    if (Room.Type == ERogueliteRoomType::Boss)
    {
        Room.EventMarker->SetActorHiddenInGame(IsFinalArena() ? bFinalConfirmed : !bRegionExitReady);
        if (Room.EventActor.IsValid()) Room.EventActor->SetActorHiddenInGame(!bRegionExitReady);
        return;
    }
    const bool bClosed = Room.EventState >= S::Complete;
    Room.EventMarker->SetActorHiddenInGame(Room.EventState == S::Running);
    const FLinearColor Color = Room.EventState == S::Complete ? FLinearColor(.14f,.82f,.38f) :
        bClosed ? FLinearColor(.3f,.32f,.34f) : Room.EventState == S::Prize ? FLinearColor(.18f,.79f,.91f) : FLinearColor(1,.64f,.13f);
    TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Room.EventMarker.Get());
    for (auto* Group : Groups)
        if (auto* Paint = Cast<UMaterialInstanceDynamic>(Group->GetMaterial(0))) Paint->SetVectorParameterValue(TEXT("Tint"),Color);
    if (Room.EventActor.IsValid())
    {
        Room.EventActor->SetActorHiddenInGame(bClosed);
        if (!bClosed) Room.EventActor->SetActorLocation(RogueRegion::ServicePoint(Room)+FVector(0,0,80));
    }
}

void ARogueliteDungeon::TickScenery(float DeltaSeconds)
{
    SceneryClock += DeltaSeconds;
    for (const FMotionProp& Part : MovingProps)
    {
        AActor* Actor = Part.Actor.Get();
        if (!Actor || Part.RoomId != CurrentRoomId || Actor->IsHidden()) continue;
        if (Part.Bob != 0)
            Actor->SetActorLocation(Part.Home+FVector(0,0,Part.Bob*FMath::Sin(SceneryClock*Part.Speed + Part.Home.X*.01)));
        if (Part.Spin != 0)
            Actor->AddActorLocalRotation(Part.Spin < 0 ? FRotator(0,0,Part.Spin*DeltaSeconds) : FRotator(0,Part.Spin*DeltaSeconds,0));
    }
}

