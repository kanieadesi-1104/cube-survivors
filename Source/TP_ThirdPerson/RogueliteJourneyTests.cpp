#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteJourney.h"
#include "RogueliteDungeon.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueJourneyContracts, "Roguelite.P1.OnboardingContracts",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)
bool FRogueJourneyContracts::RunTest(const FString&)
{
    TestEqual(TEXT("Dead displays zero"), RogueJourney::ResourceText(0), FString(TEXT("0")));
    TestEqual(TEXT("Positive fractional health is visible"), RogueJourney::ResourceText(.4f), FString(TEXT("0.4")));
    TestEqual(TEXT("Very small positive health never displays zero"), RogueJourney::ResourceText(.001f), FString(TEXT("<0.1")));
    TestEqual(TEXT("Whole points stay concise"), RogueJourney::ResourceText(6), FString(TEXT("6")));
    for (int32 Seed = 1; Seed <= 100; ++Seed)
    {
        for (bool Fallback : {false, true})
        {
            TArray<FRogueliteRoom> Rooms; bool UsedFallback = false;
            TestTrue(TEXT("First region remains a connected formal dungeon"), ARogueliteDungeon::PreviewLayout(Seed, Rooms, UsedFallback, Fallback));
            TSet<int32> Shapes; int32 MainRooms=0, Branches=0, Bosses=0;
            for (const auto& Room : Rooms)
            {
                if (Room.Type == ERogueliteRoomType::Combat && Room.bMainRoute) { ++MainRooms; Shapes.Add(Room.TemplateIndex); }
                if (Room.Type == ERogueliteRoomType::Combat && !Room.bMainRoute) ++Branches;
                if (Room.Type == ERogueliteRoomType::Boss) ++Bosses;
            }
            TestTrue(TEXT("Two representative layouts, three main fights, branch and guardian"), MainRooms==3 && Shapes.Num()>=2 && Branches>=1 && Bosses==1);
        }
    }
    return true;
}
#endif
