#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionArt.h"
#include "RogueliteRegionPlans.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Materials/MaterialInterface.h"
#include "Misc/App.h"

namespace
{
    const FName PavingBatch(TEXT("RegionPaving"));
    const FName VistaBatch(TEXT("RegionVista"));
    const FName AmbientBatch(TEXT("RegionAmbient"));
    const FName StreamBatch(TEXT("RegionCurrent"));
    const FName GatewayBatch(TEXT("RegionGateway"));
    const FName DetailBatch(TEXT("RegionDetail"));
    const FName ServiceBatch(TEXT("RegionService"));
    const FName RecordBatch(TEXT("RegionFieldNote"));
    const FName SignalBatch(TEXT("RegionHarborSignal"));
    const FName BladeRack(TEXT("TrialBlades"));
    const FName RifleRack(TEXT("TrialRifles"));
    const FName ElitePlaque(TEXT("EliteTrailMarker"));
    const FName EventPlaque(TEXT("EventTrailMarker"));
    const FName MainPlaque(TEXT("MainTrailMarker"));
    const FName SidePlaque(TEXT("SideTrailMarker"));
    const FName AxisFragment(TEXT("AtriumFragment"));
    const FName AxisDocked(TEXT("AtriumDocked"));
    const FName EscortTicks[] = {TEXT("EscortShield1"),TEXT("EscortShield2"),TEXT("EscortShield3")};

    FVector BridgeBeacon(const FRogueliteRoom& Room, int32 Visited)
    {
        if (Room.EventState!=ERogueEventState::Running)
            return RogueRegion::ServicePoint(Room)+FVector(0,0,269);
        const int32 Next=FMath::Clamp(Visited+1,1,4);
        return RogueRegion::BridgePoint(Room,Next)+FVector(0,0,Next==4 ? 176 : 109);
    }

    FVector EventBeacon(const FRogueliteRoom& Room, int32 Visited)
    {
        if (Room.EventId==1) return BridgeBeacon(Room,Visited);
        return RogueRegion::ServicePoint(Room)+FVector(0,0,Room.Type==ERogueliteRoomType::Shop ? 367 : 269);
    }

    bool WantsSceneryDetail()
    {
        static const auto* Effects=IConsoleManager::Get().FindConsoleVariable(TEXT("sg.EffectsQuality"));
        return !Effects || Effects->GetInt()>0;
    }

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

        UInstancedStaticMeshComponent* Add(const TCHAR* Shape, FVector Position, FVector Dimensions, FRotator Rotation,
                 FColor Paint, FName GroupTag = NAME_None, float Light = 0.f, bool bGuardLens = false)
        {
            const bool bService = GroupTag==ServiceBatch || GroupTag==BladeRack || GroupTag==RifleRack ||
                GroupTag==RecordBatch || GroupTag==SignalBatch;
            const bool bDressing = GroupTag==PavingBatch || GroupTag==VistaBatch || GroupTag==AmbientBatch ||
                GroupTag==GatewayBatch || GroupTag==DetailBatch || GroupTag==AxisFragment || bService;
            // Looking away from a portal can place the lens behind its sign.
            // Probe the whole backing plate once. Fine glyphs, blade tips and
            // the floor arrows stay out of both camera and gameplay queries.
            const bool bSign = Dimensions.Y>=150 && Dimensions.Z>=100 &&
                (GroupTag==ElitePlaque || GroupTag==EventPlaque || GroupTag==MainPlaque || GroupTag==SidePlaque);
            const bool bCamera = !bDressing && (bGuardLens || bSign || (Dimensions.GetMax() >= 270 && Dimensions.Z >= 85)) &&
                Owner->GetRootComponent()->GetMobility()==EComponentMobility::Static;
            const FString Key = FString::Printf(TEXT("%s.%s.%d"), Shape, *GroupTag.ToString(),int32(bCamera));
            FBatch& Batch = Groups.FindOrAdd(Key);
            UInstancedStaticMeshComponent*& Group = Batch.Mesh;
            if (!Group)
            {
                const FString Asset = FString::Printf(TEXT("/Engine/BasicShapes/%s.%s"), Shape, Shape);
                UStaticMesh* Mesh = LoadObject<UStaticMesh>(nullptr, *Asset);
                if (!Mesh) return nullptr;
                Group = NewObject<UInstancedStaticMeshComponent>(Owner);
                Owner->AddInstanceComponent(Group);
                Group->SetupAttachment(Owner->GetRootComponent());
                Group->SetMobility(Owner->GetRootComponent()->GetMobility());
                Group->SetCanEverAffectNavigation(false);
                Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
                Group->SetGenerateOverlapEvents(false);
                Group->SetVisibleInRayTracing(false);
                Group->SetReceivesDecals(false);
                if (bDressing)
                {
                    // Leave visual seams, water highlights and far silhouettes
                    // out of the shadow cascades and the spring arm.
                    Group->SetCastShadow(false);
                    Group->SetCullDistances(0,GroupTag==VistaBatch ? 23500 : GroupTag==PavingBatch ? 16100 : 9400);
                    if (GroupTag==DetailBatch) Group->SetVisibility(WantsSceneryDetail());
                }
                Group->SetStaticMesh(Mesh);
                if (bCamera)
                {
                    // Floor queries for fliers and warnings filter by object
                    // type. Camera relief must never substitute for terrain.
                    Group->SetCollisionObjectType(ECC_WorldDynamic);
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
            // A small baked-in bounce keeps silhouettes and masonry legible
            // when the random route places them directly against the key.
            const bool Backdrop=GroupTag==VistaBatch || GroupTag==DetailBatch || GroupTag==GatewayBatch || bService;
            const float Glow = Light+(Backdrop ? .107f : GroupTag.IsNone() && Dimensions.Z>=120 ? .071f :
                bDressing ? .006f : .024f);
            Batch.Pigments.Append({Tint.R,Tint.G,Tint.B,Tint.R*Glow,Tint.G*Glow,Tint.B*Glow});
            return Group;
        }

        UInstancedStaticMeshComponent* Append(const TArray<RogueRegionArt::FBlock>& Parts,FName Kind)
        {
            UInstancedStaticMeshComponent* Result=nullptr;
            for (const auto& Piece : Parts)
                Result=Add(TEXT("Cube"),Piece.Where,Piece.Size,Piece.Facing,Piece.Tint,Kind,Piece.Glow);
            return Result;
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

    // Flush deck inlays stop at the crest and just inside the side rails.
    // The climb and its hand-painted stripes use the same physical slope.
    void DeckSurface(FRegionDecor& Decor,FVector Top,FVector Size,int32 Floor)
    {
        const double Width=Size.X-12, Depth=Size.Y-78;
        const int32 Count=FMath::Max(2,FMath::RoundToInt(Width/(Floor==1 ? 184. : Floor==2 ? 143. : 215.)));
        const double Pitch=Width/Count;
        auto Inlay=[&](double X,double Y,double Z,double W,double H,double Height,FColor Color,double Turn=0.)
        {
            Decor.Add(TEXT("Cube"),Top+FVector(X,Y,Z),FVector(W,H,Height),FRotator(0,Turn,0),Color,PavingBatch);
        };
        for (int32 I=0; I<Count; ++I)
        {
            const double X=(I+.5)*Pitch-Width*.5;
            if (Floor==1)
            {
                // Moss breaks into small courses of worn grey stone.
                const double Split=Depth*(I%2 ? .15 : -.13);
                for (int32 Side : {-1,1})
                {
                    const double Spread=Depth*.5+Split*Side;
                    Inlay(X,Side*(Depth-Spread)*.5,1.,Pitch-7,Spread-6,1.68,
                        (I+Side+1)%3 ? FColor(119,147,93) : FColor(131,151,99));
                }
                if (I%2==0)
                {
                    Inlay(X-.21*Pitch,.34*Depth,2.1,Pitch*.41,29,1.,FColor(106,139,82),7.);
                    Inlay(X-.085*Pitch,.29*Depth,2.55,Pitch*.19,13,.75,FColor(116,154,89),7.);
                }
            }
            else
            {
                const bool Quay=Floor==2;
                const FColor Plate=Quay ? (I%3 ? FColor(97,133,136) : FColor(107,142,142)) :
                    (I%2 ? FColor(126,93,76) : FColor(113,86,72));
                Inlay(X,0,1.,Pitch-5,Depth,1.74,Plate);
                for (int32 Side : {-1,1})
                {
                    Inlay(X-Pitch*.35,Side*(Depth*.5-18),2.22,12,12,1.28,
                        Quay ? FColor(66,93,96) : FColor(194,138,81),45.);
                    if (!Quay)
                        Inlay(X+Pitch*.23,Side*Depth*.28,2.07,Pitch*.31,12,.97,FColor(77,62,63),-12.);
                }
            }
        }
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

    void PaintTrail(FRegionDecor& Decor,const FRogueliteRoom& Room,int32 Floor,const FVector& Out,
        bool Forward,bool Main,FColor Mark,FName Tag)
    {
        const TArray<FVector> Path=RogueRegionArt::GateTrail(Room,Floor,Out);
        if (Path.Num()<2) return;
        const double W=Room.HalfExtent.X, H=Room.HalfExtent.Y;
        const FVector Up=FVector::UpVector;
        TArray<double,TInlineAllocator<12>> Distances{0.};
        for (int32 I=1;I<Path.Num();++I)
        {
            const FVector A=Path[I-1], Step=Path[I]-A;
            Distances.Add(Distances.Last()+Step.Size2D());
            if (Floor!=3 || FMath::Abs(Step.Y)<1.) continue;
            // The glowing slag trough runs under the walking surface. Plate
            // the crossing where this particular gate's trail intersects it.
            for (int32 S : {-1,1})
            {
                const double T=(S*H*.805-A.Y)/Step.Y;
                if (T<0 || T>=1.) continue;
                const FVector Crossing=Room.Center+A+Step*T;
                if (FMath::Abs(Crossing.X-Room.Center.X)>W*.81) continue;
                const double Width=FMath::Clamp(331+FMath::Abs(Step.X/Step.Y)*170,337.,695.);
                auto Cap=[&](double X,double Y,double Z,FVector Size,FColor Color)
                {
                    Decor.Add(TEXT("Cube"),Crossing+FVector(X,Y,Z),Size,FRotator::ZeroRotator,Color,PavingBatch);
                };
                Cap(0,0,5.4,FVector(Width,211,2),FColor(60,62,70));
                for (int32 Panel=-1;Panel<=1;++Panel)
                    Cap(0,Panel*64,6.5,FVector(Width-34,59,1),FColor(110,99,89));
                for (int32 End : {-1,1})
                {
                    const double X=End*(Width*.5-10);
                    Cap(X,0,6.8,FVector(19,214,2),FColor(159,123,83));
                    for (int32 Bolt : {-1,1}) Cap(X,Bolt*74,8.1,FVector(11,11,2),FColor(70,66,68));
                }
            }
        }
        auto Sample=[&](double Distance)
        {
            if (Distance<=0) return Path[0];
            for (int32 I=1;I<Path.Num();++I)
            {
                if (Distances[I]<Distance) continue;
                const double Length=Distances[I]-Distances[I-1];
                return FMath::Lerp(Path[I-1],Path[I],(Distance-Distances[I-1])/FMath::Max(Length,.01));
            }
            return Path.Last();
        };
        const double Length=Distances.Last();
        const bool Bent=Path.Num()>2;
        auto IsDeck=[&](const FVector& P)
        {
            return Floor==2 && FMath::Abs(P.X)<.8*W && (FMath::Abs(P.Y)<250 ||
                (Room.Type==ERogueliteRoomType::Combat && !Room.bElite && Room.TemplateIndex==3 &&
                    FMath::Abs(FMath::Abs(P.Y)-H*.46)<173));
        };
        const double Start=FMath::Min(174.,Length*.16);
        const int32 Steps=FMath::Max(4,FMath::RoundToInt((Length-Start)/(Floor==1 ? 151. : 109.)));
        const double Stride=(Length-Start-28)/Steps;
        for (int32 I=0; I<Steps; ++I)
        {
            const double D=Start+(I+.5)*Stride;
            const FVector At=Sample(D);
            const FVector Axis=(Sample(D+38)-Sample(D-38)).GetSafeNormal2D();
            const FVector Right(-Axis.Y,Axis.X,0);
            const FRotator Turn=Axis.Rotation();
            const FVector P=Room.Center+At;
            if (Floor==1)
            {
                const FVector Course=P+Right*(11*FMath::Sin(I*.87));
                const double Split=I%2 ? 38 : -32;
                for (int32 S : {-1,1})
                {
                    const double Width=125+Split*S;
                    const FColor Color=(I+S+1)%3 ? FColor(110,108,83) : FColor(120,114,84);
                    Decor.Add(TEXT("Cube"),Course+Right*(S*(128-Width*.5))+Up*(2.6+(I%2)*.27),
                        FVector(Stride-7,Width,2.05),Turn,Color,PavingBatch);
                    if ((I+S+1)%3==0)
                        Decor.Add(TEXT("Cube"),Course+Right*(S*154)+Up*2.1,FVector(Stride*.51,34,1.78),
                            FRotator(0,Turn.Yaw+S*9,0),FColor(96,101,75),PavingBatch);
                }
            }
            if (Floor==2 && FMath::Abs(At.X)<.82*W && FMath::Abs(At.Y)<.706*H && !IsDeck(At))
            {
                // Shallow, staggered stone steps mark the ford. Keep a strip
                // of open water between each pair and the physical dry deck.
                const FVector Ford=P+Right*(I%2 ? 18 : -18);
                Decor.Add(TEXT("Cube"),Ford+Up*5.1,FVector(Stride*.82,158,1.63),Turn,
                    I%2 ? FColor(79,109,118) : FColor(84,116,120),PavingBatch);
                Decor.Add(TEXT("Cube"),Ford+Up*6.1+Right*(I%2 ? 66 : -66),FVector(Stride*.79,13,1.13),
                    Turn,FColor(126,154,147),PavingBatch);
            }
            // The stone road and central brass deck are continuous. On
            // metal plates and side fords retain the route code between
            // thresholds as well, with quiet gaps through the fight area.
            const bool Repeat=Floor==3 || (Floor==2 && (!Main || !IsDeck(At))) || (!Main && Floor==1);
            if ((Bent || (Repeat && I%2==0)) && Length-D>506 && D>240)
            {
                const FColor Band=Main ? FColor(175,142,86) : FColor(74,157,149);
                const double Lift=IsDeck(At) ? 13. : Floor==1 ? 5.25 : 8.;
                for (int32 Stripe=0; Stripe<(Main ? 1 : 2); ++Stripe)
                    Decor.Add(TEXT("Cube"),P+Right*(Main ? 0 : Stripe ? 18 : -18)+Up*Lift,
                        FVector(Stride*(Bent ? .65 : .53),Bent ? 13 : 10,1.7),Turn,Band,Tag);
            }
        }
        for (int32 Dash=0;Dash<3;++Dash)
        {
            const double D=Length-(142+Dash*160);
            const FVector At=Sample(D);
            const FVector Axis=(Sample(D+58)-Sample(D-58)).GetSafeNormal2D();
            const FVector Side(-Axis.Y,Axis.X,0);
            const double Height=IsDeck(At) ? 14. : Floor==1 ? 6. : 9.;
            for (int32 Sign : {-1,1})
                Decor.Add(TEXT("Cube"),Room.Center+At+Side*(Sign*28)+Up*Height,FVector(89,17,4),
                    FRotator(0,Axis.Rotation().Yaw+Sign*(Forward ? -38 : 38),0),Mark,Tag,.08f);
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
bool ARogueliteDungeon::GetStoryAnchor(int32 RoomId,FVector& OutLocation) const
{
    RogueRegionArt::FStorySite Exhibit;
    if (!RogueRegionArt::StorySite(Rooms,FloorNumber,RoomId,Exhibit)) return false;
    OutLocation=Exhibit.Letter();
    return true;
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

    if (Room.Id==0) bSceneryDetailed=WantsSceneryDetail();
    TArray<RogueRegionArt::FBlock> Inlays, Skyline, Details;
    RogueRegionArt::Compose(Rooms,Room,FloorNumber,RunSeed,Inlays,Skyline,Details);
    Decor.Append(Inlays,PavingBatch);
    Decor.Append(Skyline,VistaBatch);
    if (!Details.IsEmpty())
    {
        Scenery->Tags.Add(DetailBatch);
        Decor.Append(Details,DetailBatch);
    }
    RogueRegionArt::FStorySite Exhibit;
    if (RogueRegionArt::StorySite(Rooms,FloorNumber,Room.Id,Exhibit))
    {
        // Keep the letter, its physical exhibit and its backing in a single
        // batch on the existing room actor. Only the lantern glass changes.
        TArray<RogueRegionArt::FBlock> Display, Lens;
        RogueRegionArt::StoryProps(Exhibit,FloorNumber,Room.Id,Display,Lens);
        auto* Record=Decor.Append(Display,RecordBatch);
        if (Room.Id==3)
        {
            ExitRecord=Record;
            HarborSignal=Decor.Append(Lens,SignalBatch);
            const bool Cleared=Room.State==ERogueliteRoomState::Cleared;
            if (Record) Record->SetVisibility(Cleared);
            if (HarborSignal.IsValid()) HarborSignal->SetVisibility(Cleared);
        }
    }

    const FVector Up = FVector::UpVector;
    const double W = Room.HalfExtent.X, H = Room.HalfExtent.Y;
    auto At = [&](double X,double Y,double Z=0) { return Room.Center + FVector(X,Y,Z); };
    const FName Landmark(TEXT("AreaLandmark"));
    const FColor Pale(196,191,155), Brass(201,159,93), Stone(120,125,114), Moss(120,156,87), Bark(98,72,53);
    const FColor Iron(92,81,78), Soot(56,56,64), Copper(178,105,65), Ember(231,116,47), Lake(38,93,112);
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
            const int32 Hue=(Room.Id+I*I+Edge+3)%4;
            const FVector P = At(I*W*.18,Edge*H*(.834+.029*Hue),2.85);
            Decor.Add(TEXT("Cube"),P,FVector(192+Hue*28,123,1.1),FRotator(0,I*3,0),
                FColor(65,91,64),PavingBatch);
            Decor.Add(TEXT("Cube"),P+FVector(-61,-Edge*54,.65),FVector(126,73,1.15),FRotator::ZeroRotator,
                FColor(76,106,65),PavingBatch);
            for (int32 Sprig=-1; Sprig<=1; ++Sprig)
            {
                const FVector Rootlet = P+FVector(Sprig*37-22,22*(Sprig%2),17);
                Decor.Add(TEXT("Cube"),Rootlet,FVector(19,20,29+Sprig*10+Hue*3),FRotator(0,I*19,Sprig*19),
                    FColor(67,113,62),PavingBatch);
                Decor.Add(TEXT("Cube"),Rootlet+Up*(16+Sprig*5+Hue*1.5),FVector(20,18,11),FRotator::ZeroRotator,
                    Hue==0 ? Pale : FColor(119,151,71),PavingBatch);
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
            auto Water = [&](FVector Position,FVector Size,FColor Color,double Turn=0)
                { Decor.Add(TEXT("Cube"),Position,Size,FRotator(0,Turn,0),Color,PavingBatch); };
            Water(At(0,Bank*H*.424,1.65),FVector(1.63*W,.55*H,1),Lake);
            Water(At(0,Bank*H*.625,2.23),FVector(1.63*W,.129*H,1),FColor(42,108,122));
            Water(At(0,Bank*H*.677,2.76),FVector(1.63*W,.024*H,1),FColor(64,128,138));
            for (int32 End : {-1,1})
            {
                ShoreLamp(Decor,At(End*.874*W,Bank*.598*H,1.2),.48);
                // Stone returns run down both ends of each channel. The
                // darker wet course is broken where the lamp reflects.
                const double Pitch=H*.11;
                for (int32 K=0; K<5; ++K)
                {
                    const double V=Bank*H*(.204+.11*K);
                    const int32 Tide=(Room.Id+K+2*End+Bank+6)%4;
                    Water(At(End*W*.839,V,1.9),FVector(W*.047,Pitch-5,1.94),
                        K%2 ? FColor(81,106,111) : FColor(69,93,104));
                    Water(At(End*(W*.815-14),V,3.13),FVector(27,Pitch-7,.92),FColor(45,93,105));
                    Water(At(End*(W*.815-36),V+Bank*17,3.48),FVector(19+Tide*6,Pitch*.44,.88),
                        Tide==3 ? FColor(83,137,145) : FColor(51,114,128));
                }
                for (int32 Reflection=0; Reflection<3; ++Reflection)
                    Water(At(End*(W*.808-28*Reflection),Bank*(H*.598+9*(Reflection%2)),4.21),
                        FVector(21,44-Reflection*8,.91),Reflection==1 ? FColor(104,147,137) : FColor(170,150,93));
            }
            for (int32 I=-6; I<=6; ++I)
            {
                const int32 Bend=(I*I+I+Room.Id+Bank+2)%7;
                const FVector Swell=At(I*W*.119,Bank*H*(.263+.041*Bend),2.69);
                Water(Swell,FVector(188+7*I,56+4*Bend,.74),FColor(39,101,117),3*Bank);
                Water(Swell+FVector(37,19,1.),FVector(93+7*I,9,.66),FColor(73,134,145),3*Bank);
                Water(At(I*W*.128,Bank*H*.789,2.2),FVector(W*.125,H*.175,2.2),FColor(77,102,111));
                Water(At(I*W*.128,Bank*H*.699,4.5),FVector(11,29,5),FColor(54,78,84));
                // Irregular shallow facets connect the moving lamp glints
                // to the bank. Keep the deeper crossing open for warnings.
                const double X=I*W*.119;
                Water(At(X,Bank*(H*.657-6*Bend),3.51),FVector(W*.10,32+8*Bend,.63),
                    Bend%2 ? FColor(57,124,134) : FColor(51,118,130));
                Water(At(X-17,Bank*(H*.658-9*Bend),3.85),FVector(W*.052,8,.83),
                    Bend%3 ? FColor(81,148,151) : FColor(98,154,153),Bank*3);
                if (FMath::Abs(I)>1 && Bend%2)
                    Water(At(X,Bank*H*.552,2.48),FVector(W*.078,H*.12,.69),FColor(39,101,116));
            }
            Cube(At(0,Bank*H*.69,3),FVector(1.68*W,13,2),Brass);
        }
        for (int32 I=0; I<Bridges; ++I)
        {
            const double Y = I==0 ? 0. : (I==1 ? .46 : -.46)*H;
            const double Span = I==0 ? 500 : 346;
            if (AActor* Deck = MakeBox(At(0,Y,5),FVector(W*1.60,Span,10),0,FLinearColor(FColor(66,86,97))))
                Deck->Tags.Add(TEXT("TideBridge"));
            for (int32 K=-8; K<=8; ++K)
                Decor.Add(TEXT("Cube"),At(K*.091*W,Y,10.63),FVector(W*.091-5,Span-42,1),
                    FRotator::ZeroRotator,(K+Room.Id)%3 ? FColor(88,107,113) : FColor(94,111,115),PavingBatch);
            for (int32 S : {-1,1})
            {
                if (Room.Type==ERogueliteRoomType::Combat && !Room.bElite && Room.TemplateIndex==2)
                {
                    // Two solid cross-channel piers interrupt the deck here.
                    // End the brass before each pier and open both shoulders
                    // of the bridge where the route turns into the ford.
                    Cube(At(0,Y+S*(Span*.5-12),11),FVector(671,13,2),Brass);
                    for (int32 End : {-1,1})
                    {
                        Cube(At(End*324,Y+S*196,11.5),FVector(14,92,2),Brass,End*S*21);
                        Cube(At(End*W*.739,Y+S*211,11.5),FVector(57,16,2),Brass,End*S*31);
                    }
                    continue;
                }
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
            auto Grate = [&](FVector P,FVector Size,FColor Tint)
                { Decor.Add(TEXT("Cube"),P,Size,FRotator::ZeroRotator,Tint,PavingBatch); };
            Grate(At(0,Bank*H*.805,1.55),FVector(W*1.62,157,1.43),FColor(43,41,49));
            const double Cell=FMath::Min(124.,W*.091-6.);
            for (int32 K=-8; K<=8; ++K)
            {
                Grate(At(K*.091*W,Bank*H*.805,2.38),FVector(Cell,86,.91),K%3 ? FColor(128,61,36) : FColor(169,79,37));
                Grate(At(K*.091*W,Bank*H*.805,3.66),FVector(24,132,1.68),Soot);
            }
            for (int32 Rail : {-1,1})
                Grate(At(0,Bank*H*.805+Rail*70,4.04),FVector(W*1.62,14,1.99),Copper);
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
                // Stepped supports sit inside the existing incline. They
                // explain the side elevation without narrowing either lane.
                const FColor Strut=FloorNumber==1 ? Stone : FloorNumber==2 ? FColor(56,88,95) : Soot;
                for (int32 Section=0; Section<4; ++Section)
                {
                    const double Height=F.Size.Z*(.8-.2*Section)-5;
                    const double X=End*(F.Size.X*.5+F.Ramp*(.1+.2*Section));
                    Cube(Base+FVector(X,0,Height*.5),FVector(F.Ramp*.2-3,F.Size.Y-19,Height),Strut);
                }
                for (int32 Rail : {-1,1})
                    Decor.Add(TEXT("Cube"),Mid+FVector(0,Rail*(F.Size.Y*.5-25),1),FVector(Run,14,2),Turn,Pale);
                for (int32 Step=-2; Step<=2; ++Step)
                    Decor.Add(TEXT("Cube"),Mid+Turn.Vector()*(Step*Run/5.)+Up,FVector(6,F.Size.Y-72,2),Turn,
                        FloorNumber == 1 ? Stone : Brass);
                Cube(Top+FVector(0,End*(F.Size.Y*.5-20),1),FVector(F.Size.X,14,2),Pale);
            }
            DeckSurface(Decor,Top,F.Size,FloorNumber);
            if (F.Type == E::Quay)
            {
                for (int32 Sign : {-1,1})
                    ShoreLamp(Decor,Top+FVector(Sign*(F.Size.X*.5-33),Sign*(F.Size.Y*.5-34),0),.43);
            }
            else if (F.Type == E::Terrace)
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
            // A high shoulder orbit can clear the solid furnace and enter
            // the narrower flue. Guard that silhouette on the camera channel.
            Decor.Add(TEXT("Cube"),Top+Up*130,FVector(127,127,144),FRotator::ZeroRotator,Soot,Landmark,0.f,true);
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
        else if (F.Type==E::Bench && FloorNumber==3 && Room.Type==ERogueliteRoomType::Combat)
        {
            // Solid, riveted work stations stay within the cover silhouette.
            // The raised edge and pressed work slots read from both ends.
            Cube(Top+Up*3,FVector(F.Size.X+6,F.Size.Y+6,7),Iron);
            const double Along=F.Size.X*.5-23;
            for (int32 S : {-1,1})
            {
                Cube(Top+FVector(Along*S,0,5),FVector(27,F.Size.Y+10,11),Copper);
                for (int32 Side : {-1,1})
                {
                    Cube(Top+FVector(Along*S,Side*(F.Size.Y*.5-21),11),FVector(14,14,5),Soot,45);
                    Cube(Base+FVector(Along*S,Side*(F.Size.Y*.5+2),F.Size.Z*.5),
                        FVector(27,9,F.Size.Z),Copper);
                }
            }
            for (int32 K=-2;K<=2;++K)
                Cube(Top+FVector(K*36,0,7),FVector(17,F.Size.Y*.71,3),Soot,12);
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
            Cube(Plinth+Side*79+Up*225,FVector(218,268,450),Stone,WallYaw.Yaw);
            Cube(Plinth+Side*79+Up*444,FVector(245,309,51),Moss,WallYaw.Yaw);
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
                    if (Phase==1 && (I+Face+Room.Id)%3)
                        Crown(Decor,Bluff+Up*537,WallYaw,.31+.092*((I+Room.Id)%4),Sign);
                }
                Decor.Add(TEXT("Cube"),Pier-Out*10+Up*145,FVector(38,192,290),WallYaw,FColor(124,128,105));
                Decor.Add(TEXT("Cube"),Pier-Out*11+Up*297,FVector(48,213,20),WallYaw,FColor(133,155,107));
                if ((Face + (Sign>0)) % 2 == 0)
                {
                    Decor.Add(TEXT("Cube"),Pier-Out*20+Up*437,FVector(72,83,283),WallYaw,FColor(108,86,59));
                    Crown(Decor,Pier-Out*34+Up*599,WallYaw,.91+.17*((Room.Id+Face)%3),Sign);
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
                    const int32 Pattern=Room.Type==ERogueliteRoomType::Passage ? 1 :
                        (Post+Face*2+Room.TemplateIndex+Room.Id+1+(Sign>0))%5;
                    if (Pattern==0 || Pattern==3)
                    {
                        // Lamp-lit harbour offices alternate with unlit panes.
                        for (int32 Pane=-1; Pane<=1; ++Pane)
                        {
                            const bool Lit=Pattern==0 && Pane!=Sign;
                            Decor.Add(TEXT("Cube"),Grill+Side*(Pane*Length*.071)-Out*22+Up*11,
                                FVector(21,Length*.059,99),WallYaw,Lit ? FColor(202,163,99) : FColor(54,108,117),
                                VistaBatch,Lit ? .056f : 0.f);
                        }
                        Decor.Add(TEXT("Cube"),Grill-Out*33-Up*57,FVector(33,Length*.237,17),WallYaw,
                            Pattern==0 ? FColor(148,114,76) : Lake,VistaBatch);
                    }
                    else if (Pattern==2)
                    {
                        for (int32 Louver=-2; Louver<=2; ++Louver)
                            Decor.Add(TEXT("Cube"),Grill-Out*16+Up*(Louver*31),
                                FVector(21,Length*.207,18),WallYaw,FColor(74,124,132),VistaBatch);
                    }
                    else
                    {
                        for (int32 Slot=-2; Slot<=2; ++Slot)
                            Decor.Add(TEXT("Cube"),Grill+Side*(Slot*Length*.046)-Out*13,FVector(13,22,174),WallYaw,
                                Slot==0 ? Brass : Lake);
                    }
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
        // Keep the emblem off the door axis. Its camera-only backing plate
        // catches oblique views from the room without blocking a shot.
        const FVector Signpost = Portal-Out*57+Side*369+Up*337;
        if (Adjacent.bElite)
        {
            for (int32 EdgeSign : {-1,1})
            {
                const FVector Spike = Signpost+Side*(369*(EdgeSign-1));
                // The inner edge stays 5 cm outside the 520 cm opening.
                // The outer lip protects both centred and shoulder cameras.
                Decor.Add(TEXT("Cube"),Spike,FVector(19,208,116),Out.Rotation(),Soot,TEXT("EliteTrailMarker"));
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
        PaintTrail(Decor,Room,FloorNumber,Out,Forward,Main,Mark,Tag);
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

    // Twelve articulated pieces form the rim beyond the arena wall. Each
    // coloured arc faces its own wedge. No panel is a playable platform.
    int32 ArcAt(const FVector& Offset)
    {
        const double Angle=Offset.Rotation().Yaw;
        return FMath::Abs(Angle)<60 ? 2 : Angle<0 ? 0 : 1;
    }

    AActor* BuildRimSector(UWorld* World,TArray<TObjectPtr<AActor>>& Parts,const FVector& Center,const FVector& Home)
    {
        FRegionDecor Frame=NewRegionAssembly(World,Parts,Home,true);
        if (!Frame.Owner) return nullptr;
        Frame.Owner->Tags.Add(AxisFragment);
        const FVector Radial=(Home-Center).GetSafeNormal2D();
        const FRotator Direction=Radial.Rotation();
        const FColor Border(66,83,108),Plate(101,116,134),Cap(202,179,129);
        const FColor Sector[]={FColor(180,203,117),FColor(86,206,221),FColor(245,143,82)};
        const int32 Arc=ArcAt(Radial);
        const FColor Mark=Sector[Arc];
        auto Part=[&](double X,double Y,double Z,FVector Size,FColor Color,double Roll=0,float Glow=.08f)
        {
            Frame.Add(TEXT("Cube"),Home+Direction.RotateVector(FVector(X,Y,Z)),Size,
                FRotator(0,Direction.Yaw,Roll),Color,AxisFragment,Glow);
        };
        Part(0,0,0,FVector(194,1184,67),Border);
        Part(0,0,39,FVector(212,1228,23),Plate);
        Part(-101,0,17,FVector(17,1214,17),Mark,0,.29f);
        for (int32 S : {-1,1})
        {
            Part(0,S*593,-11,FVector(219,59,74),Cap);
            Part(0,S*619,-7,FVector(116,36,43),Mark,0,.22f);
            for (int32 K=0; K<3; ++K)
                Part(-97,S*(203+K*117),-9,FVector(24,74,21),Plate);
        }
        Part(-105,0,-1,FVector(23,95,95),Border,45);
        Part(-121,0,-1,FVector(20,61,61),Mark,45,.33f);
        for (int32 I=0;I<=Arc;++I)
            Part(-139,24*I-12*Arc,-1,FVector(12,9,27),Cap,0,.25f);
        return Frame.Owner;
    }

    FVector HoverSector(const FVector& Home,const FVector& Center,double Time)
    {
        const FVector Axis=(Home-Center).GetSafeNormal2D();
        const double Phase=FMath::DegreesToRadians(Axis.Rotation().Yaw)*7.;
        return Home+Axis*(72+12*FMath::Cos(Time*.8+Phase))+FVector(0,0,131+39*FMath::Sin(Time+Phase));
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
            // Maps can be generated at the title screen before a class has
            // been chosen. Reveal the matching set when stock is rolled.
            for (bool Gunner : {false,true})
            {
                TArray<RogueRegionArt::FBlock> Rack;
                RogueRegionArt::ServiceProps(Room,1,Gunner,Rack);
                After.Append(Rack,Gunner ? RifleRack : BladeRack);
            }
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
            Part(Site+FVector(217,0,250),FVector(59,95,33),Green,EventDone);
            for (int32 S : {-1,1}) Part(Site+FVector(217,S*34,250),FVector(67,13,39),Pale,EventDone);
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
    const FColor Stone(107,105,86), Copper(168,112,72), Slag(72,64,63), Shore(80,112,124), Moss(79,114,75);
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
    TArray<RogueRegionArt::FBlock> Details;
    RogueRegionArt::MovingDetails(Room,FloorNumber,Details);
    if (!Details.IsEmpty())
    {
        FRegionDecor Motion = NewRegionAssembly(GetWorld(),Geometry,Room.Center,true);
        if (Motion.Owner)
        {
            Motion.Owner->Tags.Add(AmbientBatch);
            Motion.Owner->SetActorHiddenInGame(!bSceneryDetailed);
            Motion.Append(Details,AmbientBatch);
            MovingProps.Add(FMotionProp{Motion.Owner,Room.Center,Room.Id,0,0,0});
        }
    }
    if (FloorNumber==2 || FloorNumber==3)
    {
        const bool Tide = FloorNumber==2;
        const double Span = Room.HalfExtent.X*.19;
        for (int32 Side : {-1,1})
        {
            const FVector Channel = Room.Center+FVector(0,Side*Room.HalfExtent.Y*(Tide ? .414 : .805),Tide ? 4.1 : 2.81);
            FRegionDecor Flow = NewRegionAssembly(GetWorld(),Geometry,Channel,true);
            if (!Flow.Owner) continue;
            Flow.Owner->Tags.Add(StreamBatch);
            Flow.Owner->SetActorHiddenInGame(!bSceneryDetailed);
            for (int32 I=-3; I<=3; ++I)
            {
                const FVector Here = Channel+FVector(I*Span,0,0);
                if (Tide)
                {
                    const int32 Pitch=(Room.Id+I*I+Side+1)%5;
                    Flow.Add(TEXT("Cube"),Here+FVector(0,-57-26*Pitch,.33),FVector(113+17*Pitch,13,1.06),
                        FRotator(0,Side*6,0),FColor(88,151,157),AmbientBatch);
                    Flow.Add(TEXT("Cube"),Here+FVector(74,61+21*Pitch,.51),FVector(95-11*Pitch,10,1.12),
                        FRotator(0,-Side*8,0),FColor(68,132,144),AmbientBatch);
                }
                else
                {
                    Flow.Add(TEXT("Cube"),Here,FVector(124,69,1.03),FRotator::ZeroRotator,FColor(198,91,37),AmbientBatch,.09f);
                    Flow.Add(TEXT("Cube"),Here+FVector(-18,3,.59),FVector(63,41,1.1),FRotator::ZeroRotator,FColor(221,145,60),AmbientBatch,.14f);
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
        if (bMoving)
        {
            Room.EventActor = Body.Owner;
            // One independently visible brass-framed diamond per remaining
            // guard point. The whole row follows the guide's moving assembly.
            for (int32 I=0; I<3; ++I)
            {
                const FVector P=Base+FVector(0,33*(I-1),232);
                Body.Add(TEXT("Cube"),P,FVector(22,22,22),FRotator(0,0,45),Gold,EscortTicks[I],.19f);
                Body.Add(TEXT("Cube"),P,FVector(26,14,14),FRotator(0,0,45),Teal,EscortTicks[I],.71f);
            }
        }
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
            auto FaceTile = [&](double Depth,double Offset,double Z,FVector Size,FColor Color,double Roll=0,float Light=0.f)
            {
                Decor.Add(TEXT("Cube"),Pier-Dir*Depth+Side*(Offset*S)+Up*Z,Size,
                    FRotator(0,Rot.Yaw,Roll*S),Color,GatewayBatch,Light);
            };
            for (int32 Layer=0; Layer<6; ++Layer)
            {
                const FColor Panel=FloorNumber==1 ? (Layer%2 ? FColor(114,115,93) : FColor(127,126,97)) : Truss;
                Block(Pier+Up*(80+Layer*148),FVector(214,228+(Layer%2)*26,141),Panel,Rot);
            }
            if (FloorNumber == 1)
            {
                // A fallen lintel leaves a jagged opening above the gold trail.
                FaceTile(0,-124,855+46*S,FVector(237,491,126),FColor(115,119,98),S<0 ? -14 : 9);
                FaceTile(20,-339,826+57*S,FVector(201,113,141),FColor(139,135,109),S<0 ? -14 : 9);
                FaceTile(14,-162,909+56*S,FVector(262,307,53),Accent,S<0 ? -14 : 9);
                FaceTile(114,0,425,FVector(27,164,373),FColor(76,85,74));
                FaceTile(136,0,431,FVector(25,99,99),FColor(188,142,77),45);
                FaceTile(153,0,431,FVector(13,47,47),Glow,45,.12f);
                for (int32 Band : {-1,1}) FaceTile(132,0,432+Band*121,FVector(14,79,17),Sand);
                for (int32 Vine=-2; Vine<=2; ++Vine)
                {
                    const double Length=111+((Vine+3)*67+S*48)%177;
                    FaceTile(135,Vine*42,856-Length*.5,FVector(32,39,Length),Vine%2 ? FColor(56,92,65) : Accent);
                    FaceTile(142,Vine*42,863-Length,FVector(39,43,32),FColor(128,156,88));
                }
                for (int32 K=0;K<3;++K)
                    FaceTile(125,89+40*K,58-14*K,FVector(69,83,116-28*K),K ? Accent : FColor(47,84,61),-11);
                // A low crown bonded to the lintel keeps the upper sky open.
                FaceTile(-22,67,899+46*S,FVector(215,189,105),FColor(93,109,79),S*5);
            }
            else if (FloorNumber == 2)
            {
                FaceTile(0,-205,927,FVector(237,597,109),Accent,5);
                FaceTile(9,0,695,FVector(251,269,47),FColor(65,112,122));
                FaceTile(12,0,271,FVector(236,259,20),FColor(197,149,73));
                for (int32 Pane=-1;Pane<=1;++Pane)
                    FaceTile(113,Pane*41,153,FVector(22,22,122),Pane ? Ink : Glow,0,.11f);
                Wheel(Pier-Dir*175+Up*474,182,Rot.Yaw);
            }
            else
            {
                FaceTile(0,-237,907,FVector(236,664,87),Accent);
                FaceTile(109,0,321,FVector(22,189,254),FColor(38,36,45));
                for (int32 Band : {-1,1}) FaceTile(118,0,321+Band*138,FVector(37,204,34),Accent);
                for (int32 Clamp : {-1,1})
                {
                    FaceTile(114,Clamp*72,647,FVector(31,42,331),FColor(59,52,54));
                    for (int32 RingIndex : {-1,1})
                        FaceTile(126,Clamp*72,647+RingIndex*109,FVector(26,63,42),Accent);
                }
                for (int32 Vent=0; Vent<4; ++Vent)
                    AddMobile(Pier-Dir*136+Side*((Vent-1.5)*37)+Up*321,FVector(25,19,163),Glow,13,0);
            }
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
            if (Room.bElite)
            {
                const FVector Crest=Center+FVector(S*Reach,-S*643,377);
                Block(Crest+FVector(S*51,0,0),FVector(84,528,269),Truss);
                Block(Crest+FVector(S*21,0,0),FVector(23,497,219),Ink);
                for (int32 Sign : {-1,1})
                {
                    Block(Crest+FVector(0,0,Sign*121),FVector(46,558,26),Accent);
                    Block(Crest+FVector(0,Sign*249,0),FVector(42,24,226),Accent);
                    Block(Crest+FVector(-S*25,Sign*249,0),FVector(18,18,61),Glow);
                }
                for (int32 Tooth=-2; Tooth<=2; ++Tooth)
                    Block(Crest+FVector(0,-S*79*Tooth,0),FVector(75,64,125+39*FMath::Abs(Tooth)),Gold,FRotator(0,0,45));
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
                const FRotator Rot(0,15+K*30,0);
                const FVector Home=Center+Rot.Vector()*2390+Up*568;
                if (AActor* Frame=BuildRimSector(GetWorld(),Geometry,Center,Home))
                {
                    Frame->SetActorLocation(HoverSector(Home,Center,0));
                    MovingProps.Add(FMotionProp{Frame,Home,Room.Id,0,0,0});
                }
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
    if (Room.Type==R::Shop || (Room.Type==R::Event && Id!=0))
    {
        Details.Reset();
        RogueRegionArt::ServiceProps(Room,FloorNumber,false,Details);
        Decor.Append(Details,ServiceBatch);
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
            RogueRegionArt::FStorySite StationExhibit;
            RogueRegionArt::StorySite(Rooms,FloorNumber,Room.Id,StationExhibit);
            const FVector Bench = StationExhibit.Base;
            MakeBox(Bench+Up*39,FVector(152,164,78),0,FLinearColor(Ink));
            Block(Bench+Up*84,FVector(162,174,14),Sand);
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
                Block(Site+FVector(96,S*186,105),FVector(33,31,210),Oak);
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
                AddMobile(Anvil+FVector(62,S*105,192),FVector(47,42,41),Glow,15,21);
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
    const FVector Marker = EventBeacon(Room,EventStep);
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
    const bool Running=Room.EventState==S::Running;
    const bool Bridge=Room.EventId==1;
    Room.EventMarker->SetActorHiddenInGame(Running && !Bridge);
    if (Bridge || Room.EventId==2) Room.EventMarker->SetActorLocation(EventBeacon(Room,EventStep));
    const FLinearColor Color = Room.EventState == S::Complete ? FLinearColor(.14f,.82f,.38f) :
        bClosed ? FLinearColor(.3f,.32f,.34f) : Room.EventState == S::Prize || (Running && Bridge) ?
        FLinearColor(.18f,.79f,.91f) : FLinearColor(1,.64f,.13f);
    TInlineComponentArray<UInstancedStaticMeshComponent*> Groups(Room.EventMarker.Get());
    const float Strength = bClosed ? .08f : .42f;
    const float Paint[] = {Color.R,Color.G,Color.B,Color.R*Strength,Color.G*Strength,Color.B*Strength};
    for (auto* Group : Groups)
        if (Group->GetInstanceCount()>0 && Group->SetCustomData(0,MakeArrayView(Paint),false))
            Group->MarkRenderInstancesDirty();
    if (!Room.EventActor.IsValid()) return;
    if (Room.EventId==2)
    {
        Room.EventActor->SetActorHiddenInGame(bClosed || (Running && EscortHealth<=0));
        if (!bClosed && !Running) Room.EventActor->SetActorLocation(RogueRegion::ServicePoint(Room)+FVector(0,0,80));
        TInlineComponentArray<UInstancedStaticMeshComponent*> Guard(Room.EventActor.Get());
        for (auto* Piece : Guard)
            for (int32 I=0; I<3; ++I)
                if (Piece->ComponentHasTag(EscortTicks[I])) Piece->SetVisibility(Running && I<EscortHealth);
        return;
    }
    const bool Completed = Room.EventState==S::Complete;
    TInlineComponentArray<UInstancedStaticMeshComponent*> Changes(Room.EventActor.Get());
    for (auto* Piece : Changes)
    {
        if (Piece->ComponentHasTag(BladeRack) || Piece->ComponentHasTag(RifleRack))
        {
            const auto* PC=GetWorld()->GetFirstPlayerController();
            const auto* Hero=PC ? Cast<ARoguelitePlayerCharacter>(PC->GetPawn()) : nullptr;
            const bool Gunner=Room.Choices[0]>=0 ? Room.Choices[0]>=9 : Hero && Hero->GetRole()==ERogueliteRole::Gunner;
            Piece->SetVisibility(Piece->ComponentHasTag(Gunner ? RifleRack : BladeRack));
            continue;
        }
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

void ARogueliteDungeon::ApplySceneryDetail(bool bEnabled)
{
    if (bSceneryDetailed==bEnabled) return;
    bSceneryDetailed=bEnabled;
    // These are the same actors and transforms before and after a quality
    // change. Keep architectural silhouettes, trail plaques, ramps, encounter
    // fixtures and the active event's markers independent of these layers.
    for (AActor* Actor : Geometry)
    {
        if (!IsValid(Actor)) continue;
        if (Actor->ActorHasTag(AmbientBatch) || Actor->ActorHasTag(StreamBatch))
            Actor->SetActorHiddenInGame(!bEnabled);
        else if (Actor->ActorHasTag(DetailBatch))
        {
            TInlineComponentArray<UInstancedStaticMeshComponent*> Parts(Actor);
            for (auto* Piece : Parts)
                if (Piece->ComponentHasTag(DetailBatch)) Piece->SetVisibility(bEnabled);
        }
    }
}

void ARogueliteDungeon::TickScenery(float DeltaSeconds)
{
    ApplySceneryDetail(WantsSceneryDetail());
    const bool Paused=GetWorld()->IsPaused();
    const auto* Viewer=Cast<ARoguelitePlayerController>(GetWorld()->GetFirstPlayerController());
    const bool Reduced=Viewer && (Viewer->Controls.bLowFlash || Viewer->Controls.Shake<=0.f);
    // Game time stops at the selection screen. Only the decorative layer
    // advances, at half speed. Reduced-motion and Low leave it still.
    const float AmbientDelta=!bSceneryDetailed ? 0.f : Paused ? (Reduced ? 0.f :
        float(FMath::Clamp(FApp::GetDeltaTime(),0.,.05)*.5)) : DeltaSeconds*(Reduced ? .43f : 1.f);
    RegionAmbientClock+=AmbientDelta;
    if (!Paused && ExitRecord.IsValid() && Rooms.IsValidIndex(3))
    {
        // The last exhibit only appears after the fight, including when a
        // saved run is restored beside an unclaimed reward.
        const bool Cleared=Rooms[3].State==ERogueliteRoomState::Cleared;
        if (ExitRecord->IsVisible()!=Cleared)
        {
            ExitRecord->SetVisibility(Cleared);
            if (HarborSignal.IsValid()) HarborSignal->SetVisibility(Cleared);
        }
        if (Cleared && CurrentRoomId==3 && HarborSignal.IsValid())
        {
            const bool Steady=Reduced || !bSceneryDetailed;
            if (!Steady) SignalTime=FMath::Fmod(SignalTime+DeltaSeconds,5.8f);
            const int32 Level=Steady ? 22 : FMath::RoundToInt(RogueRegionArt::SignalPulse(SignalTime)*32.f);
            if (Level!=SignalLevel)
            {
                const float Intensity=float(Level)/32.f;
                const FLinearColor Color=FMath::Lerp(FLinearColor(FColor(162,104,52)),FLinearColor(FColor(255,218,128)),Intensity);
                const float Glow=.15f+Intensity*.72f;
                const float Light[]={Color.R,Color.G,Color.B,Color.R*Glow,Color.G*Glow,Color.B*Glow};
                if (HarborSignal->SetCustomData(0,MakeArrayView(Light),false))
                {
                    HarborSignal->MarkRenderInstancesDirty();
                    SignalLevel=Level;
                }
            }
        }
    }
    if (Paused && AmbientDelta<=0) return;
    // The chest commits the grant before its lid shuts. Show the earned
    // stone now while keeping the exit unavailable until the animation ends.
    if (!Paused && CurrentRoomId==4 && !bRegionExitReady && Rooms.IsValidIndex(4))
    {
        auto& Guard = Rooms[4];
        if (Guard.EventActor.IsValid() && Guard.EventActor->IsHidden() && IsRewardClaimed(4))
            Guard.EventActor->SetActorHiddenInGame(false);
    }
    if (!Paused) SceneryClock += DeltaSeconds;
    int32 LockedArcs=0;
    if (!Paused && IsFinalArena())
    {
        if (bFinalDefeated) LockedArcs=3;
        else if (Mode && IsValid(Mode->GetBoss())) LockedArcs=Mode->GetBoss()->GetLockedWedges();
    }
    for (const FMotionProp& Part : MovingProps)
    {
        AActor* Actor = Part.Actor.Get();
        if (!Actor || Part.RoomId != CurrentRoomId) continue;
        if (Actor->ActorHasTag(AmbientBatch))
        {
            RogueRegionArt::Animate(*Actor,Rooms[Part.RoomId],FloorNumber,RegionAmbientClock,AmbientDelta);
            continue;
        }
        if (Actor->IsHidden()) continue;
        if (Actor->ActorHasTag(StreamBatch))
        {
            const FRogueliteRoom& Here = Rooms[Part.RoomId];
            const double Span = Here.HalfExtent.X*.19;
            // The tide reverses smoothly. The identical embers in the two
            // covered foundry channels can circulate continuously.
            const double Travel = FloorNumber==2 ?
                Span*.45*FMath::Sin(RegionAmbientClock*Part.Speed/(Span*.45)+Part.Home.Y*.012) :
                FMath::Fmod(double(RegionAmbientClock)*Part.Speed,Span)-.5*Span;
            Actor->SetActorLocation(Part.Home+FVector(Part.Home.Y>Here.Center.Y ? Travel : -Travel,0,0));
            continue;
        }
        if (Paused) continue;
        if (Actor->ActorHasTag(AxisFragment))
        {
            const FVector Origin=Rooms[Part.RoomId].Center;
            if (LockedArcs>ArcAt(Part.Home-Origin))
            {
                if (Actor->ActorHasTag(AxisDocked)) continue;
                const FVector Next=Reduced || bFinalDefeated ? Part.Home :
                    FMath::VInterpConstantTo(Actor->GetActorLocation(),Part.Home,DeltaSeconds,718.);
                Actor->SetActorLocation(Next);
                if (Next.Equals(Part.Home,.1)) Actor->Tags.Add(AxisDocked);
            }
            else
            {
                Actor->Tags.Remove(AxisDocked);
                if (!Reduced) Actor->SetActorLocation(HoverSector(Part.Home,Origin,SceneryClock));
            }
            continue;
        }
        if (Part.Bob != 0)
        {
            const auto& Here=Rooms[Part.RoomId];
            const FVector Anchor=Here.EventMarker.Get()==Actor ? EventBeacon(Here,EventStep) : Part.Home;
            Actor->SetActorLocation(Anchor+FVector(0,0,Part.Bob*FMath::Sin(SceneryClock*Part.Speed + Part.Home.X*.01)));
        }
        if (Part.Spin != 0)
            Actor->AddActorLocalRotation(Part.Spin < 0 ? FRotator(0,0,Part.Spin*DeltaSeconds) : FRotator(0,Part.Spin*DeltaSeconds,0));
    }
}

