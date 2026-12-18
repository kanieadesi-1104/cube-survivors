#include "RogueliteWeaponDetail.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Math/RotationMatrix.h"

namespace RogueGear
{
    namespace
    {
        const FLinearColor Bronze(.75f,.31f,.075f);
        const FLinearColor Brass(.98f,.63f,.2f);
        const FLinearColor Nickel(.53f,.68f,.76f);
        const FLinearColor Steel(.16f,.235f,.32f);
        const FLinearColor Inset(.022f,.043f,.072f);
        const FLinearColor Teal(.028f,.78f,.73f);
        const FLinearColor Ember(.95f,.24f,.042f);

        // The imported FBX supplies the steel edges, machined barrels and
        // leather grips. Only the fittings and inlaid details use blocks.
        struct FTrim
        {
            TArray<FTransform> Transforms;
            TArray<float> Paint;

            void Piece(FVector P, FVector Extent, FLinearColor Tint, FQuat Q = FQuat::Identity, float Glow = .045f)
            {
                Transforms.Emplace(Q, P, Extent * .01);
                Paint.Append({Tint.R,Tint.G,Tint.B, Tint.R*Glow,Tint.G*Glow,Tint.B*Glow});
            }

            // Coordinates are X/Z in the side view. An edge spans A to B,
            // with its flat faces normal to Y on both sword and firearm.
            void Bar(FVector2D A, FVector2D B, double Width, double Depth, FLinearColor Tint,
                double Y = 0., float Glow = .045f)
            {
                const FVector Axis(B.X-A.X, 0, B.Y-A.Y);
                Piece(FVector((A.X+B.X)*.5, Y, (A.Y+B.Y)*.5), FVector(Width,Depth,Axis.Size()), Tint,
                    FRotationMatrix::MakeFromZY(Axis, FVector::RightVector).ToQuat(), Glow);
            }

            void Inlay(FVector2D A, FVector2D B, double Width, double Surface, FLinearColor Tint)
            {
                for (double Side : {-1.,1.}) Bar(A,B,Width,.72,Tint,Side*Surface,.33f);
            }

            void Head(int32 V)
            {
                // Forge wedges, recurved quillons or a blunt breach shoe.
                for (double S : {-1.,1.})
                {
                    if (V == 0)
                    {
                        Bar({S*3,15},{S*11,12},2.7,6.2,Brass);
                        Bar({S*11,12},{S*15,7},3.6,5.2,Bronze);
                        Inlay({S*.6,22},{S*4.6,28},1.32,2.05,Brass);
                        Inlay({S*4.6,28},{S*.4,42},1.15,1.8,Bronze);
                    }
                    else if (V == 1)
                    {
                        Bar({S*4,14},{S*15,13},4.,6.5,Steel);
                        Bar({S*14,13},{S*21,23},4.9,5.6,Nickel);
                        Bar({S*21,23},{S*16,30},3.5,4.3,Steel);
                        Inlay({S*14,13},{S*21,23},1.72,2.76,Teal);
                        for (double Z : {24.,34.,44.}) Inlay({0,Z},{4.2*S,Z+5},1.55,1.97,Teal);
                    }
                    else
                    {
                        Piece({S*11,0,14},{13,8,7},Steel);
                        Piece({S*17,0,14},{5,9,13},Bronze);
                        Piece({S*17,0,20},{5.3,9.4,2.7},Nickel);
                        Bar({S*6,18},{S*8,43},4.7,5.3,Steel);
                        Inlay({S*6,21},{S*8,41},1.45,2.8,Ember);
                        for (double Z : {24.,33.,42.}) Piece({S*8.5,0,Z},{5,6,4},Bronze);
                    }
                }
            }

            void Dagger(int32 V)
            {
                if (V == 0)
                {
                    Bar({-6,6.8},{1,8},2.3,4.,Bronze);
                    Bar({1,8},{6,10.6},2.5,4.2,Brass);
                    for (double Z : {13.,16.,19.}) Inlay({-2.5,Z},{-.2,Z+1.2},1.1,.9,Nickel);
                }
                else if (V == 1)
                {
                    // A loop behind the knuckles and two swept vanes.
                    Bar({4,8},{10,6},2.35,3.5,Nickel);
                    Bar({10,6},{8,-4},2.25,3.2,Steel);
                    Bar({8,-4},{1,-7},2.4,3.,Nickel);
                    Inlay({10,5},{8,-4},1.1,1.68,Teal);
                    Bar({-3,8},{-9,13},2.4,3.1,Steel);
                    Bar({-3,12},{-7,17},1.6,2.8,Teal);
                    Inlay({-1,11},{1.1,27.8},1.3,.95,Teal);
                }
                else
                {
                    // The six teeth mark the short close-contact sequence.
                    Bar({-3,7},{-2.8,24},2.4,2.3,Steel);
                    for (int32 I=0; I<6; ++I)
                    {
                        const double Z = 9.2 + I*2.7;
                        Bar({-3.7,Z},{-6.8+I*.45,Z+1.2},1.65,2.6,I%2 ? Bronze : Ember);
                    }
                    Piece({2,0,7.2},{8,4.7,3},Bronze);
                    Piece({4.8,0,8.6},{2.4,4.9,5},Nickel);
                    Inlay({1.4,11},{1.85,23},1.,.93,Ember);
                }
            }

            void LongBlade(int32 V)
            {
                if (V == 0)
                {
                    for (double S : {-1.,1.})
                    {
                        Bar({0,9},{S*6,9},2.,6.8,Brass);
                        Bar({S*5.9,9},{S*8,11},1.6,4.,Bronze);
                    }
                    Inlay({-.8,11},{-1.3,34},.9,.84,Brass);
                    Inlay({-1.3,34},{-2.9,60},.75,.75,Nickel);
                }
                else if (V == 1)
                {
                    Bar({-2,8},{11,10},2.9,6.1,Nickel);
                    Bar({-1,8},{-10,6},3.4,5.6,Steel);
                    Bar({-8,6.4},{-18,1},3.2,4.4,Teal);
                    Bar({-5,8},{-14,12},2.6,3.9,Nickel);
                    for (double Z : {13.,19.,25.}) Inlay({-2.2,Z},{1.2,Z+4},1.,.9,Teal);
                }
                else
                {
                    // A crescent guard with three warm counters on the spine.
                    for (double S : {-1.,1.})
                    {
                        Bar({0,8.6},{S*8,10.6},3.2,6.1,Bronze);
                        Bar({S*8,10.6},{S*12,16},3.4,5.2,Brass);
                        Bar({S*12,16},{S*10,21.5},2.3,4.2,Nickel);
                    }
                    for (double Z : {13.,18.,23.}) Piece({-2.4,0,Z},{3.2,3.3,2.8},Ember);
                    Inlay({-.7,26},{-1.4,42},1.,.86,Ember);
                }
            }

            void Sidearm(int32 V)
            {
                if (V == 0)
                {
                    Bar({3,14},{16,14},1.9,5.4,Brass);
                    Piece({15,0,15.6},{2.1,2.8,2.5},Steel);
                    Inlay({7,8.5},{16.7,9},1.25,2.29,Nickel);
                    Bar({17,11},{20,11},6.,5.3,Steel);
                }
                else if (V == 1)
                {
                    Bar({-4,15.1},{14,15.1},2.7,5.9,Steel);
                    for (double X : {0.,5.,10.})
                    {
                        Piece({X,0,16.2},{3.5,7.,5.8},Nickel);
                        Piece({X,0,16.9},{1.8,7.4,3.7},Teal);
                    }
                    Bar({15.7,11},{20.7,11},7.1,7.,Bronze);
                    Inlay({14.9,11},{20.8,11},1.4,3.61,Teal);
                }
                else
                {
                    Bar({5,15},{17,15},2.8,6.,Steel);
                    Piece({18.7,0,11.2},{6.2,8.1,11.2},Bronze);
                    Bar({16.7,6.5},{12.5,.1},3.8,6.7,Steel);
                    Bar({12.5,.1},{5.5,.1},2.5,6.1,Nickel);
                    Inlay({18.7,7.4},{18.7,14.9},2.4,4.15,Ember);
                    Piece({15.9,0,17.4},{5.,6.6,2.4},Brass);
                }
            }

            void Compact(int32 V)
            {
                if (V == 0)
                {
                    Bar({-14,10},{-21,10},4.,5.1,Bronze);
                    Bar({18,11},{27,11},6.5,6.8,Steel);
                    for (double X : {19.5,22.5,25.5}) Inlay({X,8.9},{X+1.45,13},1.2,3.45,Brass);
                }
                else if (V == 1)
                {
                    Bar({0,14.5},{5,20},2.35,4.5,Nickel);
                    Bar({5,20},{17,20},2.35,4.5,Teal);
                    Bar({17,20},{21,14.1},2.35,4.5,Nickel);
                    for (double X : {20.,25.,30.}) Piece({X,0,10.4},{2.6,8,8},Steel);
                    Inlay({18.8,10.7},{31.,10.7},1.6,4.08,Teal);
                    Inlay({-21,8},{-12,9},2.,2.27,Teal);
                }
                else
                {
                    Bar({-12,13.6},{22,13.6},4.,7.6,Steel);
                    Bar({17,10.3},{32,10.3},9.2,8.6,Inset);
                    for (double X : {17.,22.,27.})
                    {
                        Piece({X,0,13.5},{2.9,9.,10.2},Nickel);
                        Inlay({X,11.8},{X,16.6},1.6,4.6,Ember);
                    }
                    Bar({-22,2},{-11,10},2.6,4.,Steel);
                    Piece({-23.6,0,6},{4.,5.6,15.5},Bronze);
                }
            }

            void LongGun(int32 V)
            {
                if (V == 0)
                {
                    Bar({-15,12},{-31,9.8},2.5,5.,Bronze);
                    Piece({34.1,0,10.4},{3.,6.,6.8},Brass);
                    Piece({39.8,0,13.8},{2.1,2.5,5.4},Steel);
                    Inlay({14,8.6},{29,8.6},1.45,2.95,Nickel);
                }
                else if (V == 1)
                {
                    for (double S : {-1.,1.})
                    {
                        Bar({18,10.4+S*4.3},{39,10.4+S*4.3},2.9,6.3,Nickel);
                        Bar({39,10.4+S*4.3},{44,10.4+S*2.},2.8,6.1,Steel);
                    }
                    Piece({24,0,10.4},{4,7.7,12.7},Bronze);
                    Inlay({12.2,10.4},{39,10.4},1.5,3.42,Teal);
                    Inlay({-31,8.6},{-18,11},1.6,2.2,Teal);
                }
                else
                {
                    Bar({-11,18.3},{11,18.3},5.7,5.8,Inset);
                    Piece({-10.5,0,18.3},{4.8,7,7.5},Bronze);
                    Piece({11,0,18.3},{6.,9.,9.},Steel);
                    Piece({14.4,0,18.3},{1.8,8.1,8.1},Ember);
                    Piece({-1,0,21.7},{4.8,6.,4.1},Brass);
                    Inlay({-7.2,18.3},{7.5,18.3},1.15,3.05,Ember);
                    Bar({-32,11.6},{-21,13.2},3.2,5.6,Bronze);
                    for (double X : {32.,38.}) Piece({X,0,10.4},{2.,5.8,6.4},Nickel);
                }
            }
        };
    }

    void Fit(UInstancedStaticMeshComponent& Parts, int32 Family, int32 Variant)
    {
        FTrim Set;
        switch (Family)
        {
        case 0: Set.Head(Variant); break;
        case 1: Set.Dagger(Variant); break;
        case 2: Set.LongBlade(Variant); break;
        case 3: Set.Sidearm(Variant); break;
        case 4: Set.Compact(Variant); break;
        case 5: Set.LongGun(Variant); break;
        default: return;
        }
        Parts.ClearInstances();
        Parts.AddInstances(Set.Transforms,false,false,false);
        Parts.SetCustomData(0,Set.Transforms.Num()-1,Set.Paint,true);
    }
}
