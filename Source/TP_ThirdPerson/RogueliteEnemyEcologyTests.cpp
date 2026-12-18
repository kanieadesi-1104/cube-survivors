#if WITH_DEV_AUTOMATION_TESTS
#include "RogueliteDungeon.h"
#include "RogueliteMVP.h"
#include "RogueliteRegionPlans.h"
#include "Misc/AutomationTest.h"

namespace RogueEcology
{
	using E = ERogueliteEnemyType;
	using R = ERogueliteRoomType;
	using D = ARogueliteDungeon;
	static_assert(uint8(E::Device)<32);
	constexpr uint32 Bit(E Type) { return 1u << uint8(Type); }
	constexpr E Precursor[] = {
		E::Bulwark,E::WindDiver,E::GateRoller,E::MistMage,E::ForgeCharger,E::CoreMender
	};
	constexpr uint32 Region[] = {
		Bit(E::Grunt)|Bit(E::Shooter)|Bit(E::WindDiver)|Bit(E::RuinsMite)|Bit(E::Bulwark)|
			Bit(E::RootWhip)|Bit(E::SeedLobber)|Bit(E::BellKeeper)|Bit(E::Runner)|Bit(E::Guard),
		Bit(E::TideCaster)|Bit(E::HoverArcher)|Bit(E::GateRoller)|Bit(E::MistMage)|
			Bit(E::WaterAmbusher)|Bit(E::Stormcaller),
		Bit(E::ForgeCharger)|Bit(E::Riveter)|Bit(E::ChainWarden)|Bit(E::CoreMender)|Bit(E::IronRam)
	};

	int32 OriginalWaves(const FRogueliteRoom& Room,int32 Floor)
	{
		if (Room.Type==R::Boss) return Floor==4 ? 1 : 2;
		if (Room.bElite) return 3;
		if (Floor==3 && Room.Id==5 && Room.TemplateIndex==7) return 4;
		if ((Room.Id==1 && Floor==1) || (Room.TemplateIndex==2 && Room.Id!=3)) return 2;
		return 3;
	}

	// Checkpoint rooms recover their graph and template from the seed.
	// No active enemy, pending reinforcement or former wave is persisted.
	bool Repeatable(const FRogueliteRoom& Planned,int32 Seed,int32 Floor,int32 Wave,int32 Depth)
	{
		FRogueliteRoom Rebuilt;
		Rebuilt.Id=Planned.Id;
		Rebuilt.TemplateIndex=Planned.TemplateIndex;
		Rebuilt.Type=Planned.Type;
		Rebuilt.bElite=Planned.bElite;
		Rebuilt.bMainRoute=Planned.bMainRoute;
		Rebuilt.EnemyTypes.Add(uint8(E::Device));
		Rebuilt.AnnouncedSpawns.Add(FVector(230,240,70));
		Rebuilt.NextSpawnIndex=7;
		Rebuilt.SpawnAt=15;
		D::PreviewWave(Rebuilt,Seed,Floor,Wave,Depth);
		return Rebuilt.WaveNumber==Wave && Rebuilt.WaveCount==OriginalWaves(Planned,Floor) &&
			Rebuilt.EnemyTypes==Planned.EnemyTypes && Rebuilt.FirstPocket==Planned.FirstPocket &&
			Rebuilt.ThreatBudget==Planned.ThreatBudget && Rebuilt.PendingEnemies==Planned.EnemyCount &&
			Rebuilt.NextSpawnIndex==0 && Rebuilt.AnnouncedSpawns.IsEmpty() && Rebuilt.SpawnAt==0;
	}

	bool HasPartners(const TArray<uint8>& Types)
	{
		auto Has = [&](E Type){ return Types.Contains(uint8(Type)); };
		if (Has(E::CoreMender))
		{
			const int32 At=Types.IndexOfByKey(uint8(E::CoreMender));
			if (At<1 || Types[At-1]!=uint8(E::ForgeCharger)) return false;
		}
		if (Has(E::MasterMender) && (!Has(E::Riveter) || !Has(E::ForgeCharger))) return false;
		if (Has(E::BellKeeper) && !Has(E::Grunt)) return false;
		if (Has(E::BannerBulwark) && (!Has(E::Runner) || !Has(E::Grunt))) return false;
		return true;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRogueEnemyEcologyTest, "Roguelite.Encounters.Ecology",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FRogueEnemyEcologyTest::RunTest(const FString&)
{
	using namespace RogueEcology;
	const int32 NamedSeeds[] = {441,0,-1,MAX_int32,MIN_int32,27,20261217};
	TSet<int32> Courts;
	uint32 All=0;
	int32 Layouts=0, Lessons=0, Routes=0;
	for (int32 Sample=0; Sample<48; ++Sample)
	{
		const int32 Seed=Sample<int32(UE_ARRAY_COUNT(NamedSeeds)) ? NamedSeeds[Sample] : int32(uint32(Sample)*2654435761u);
		for (bool bForced : {false,true})
		{
			uint32 Guaranteed=Bit(E::Grunt); // The opening patrol is the baseline attack.
			for (int32 Floor=1; Floor<=3; ++Floor)
			{
				TArray<FRogueliteRoom> Plan;
				bool bFallback=false;
				if (!D::PreviewLayout(Seed,Plan,bFallback,bForced,Floor,Sample%2!=0) ||
					(bForced && !bFallback) || !RogueRegion::ValidateGraph(Plan))
				{
					AddError(FString::Printf(TEXT("Cannot build floor=%d seed=%d forced=%d"),Floor,Seed,int32(bForced)));
					return false;
				}
				++Layouts;
				TArray<uint32> LessonsByRoom[7];
				for (int32 Id : {1,2,3,4,5,6})
				{
					const auto& Layout=Plan[Id];
					if (Layout.Type==R::Combat && !Layout.bElite) Courts.Add(8*(Floor-1)+Layout.TemplateIndex);
					for (int32 Wave=1; Wave<=OriginalWaves(Layout,Floor); ++Wave)
					{
						FRogueliteRoom Room=Layout;
						D::PreviewWave(Room,Seed,Floor,Wave);
						const TArray<uint8>& Types=Room.EnemyTypes;
						const auto Fail = [&](const TCHAR* Why)
						{
							AddError(FString::Printf(TEXT("%s floor=%d room=%d template=%d wave=%d seed=%d fallback=%d"),
								Why,Floor,Id,Layout.TemplateIndex,Wave,Seed,int32(bFallback)));
							return false;
						};
						if (Types.IsEmpty() || Types.Num()>6+Floor || Room.EnemyCount!=Types.Num() ||
							Room.PendingEnemies!=Types.Num() || Room.WaveCount!=Layout.WaveCount ||
							Room.ThreatBudget<Types.Num() || !Repeatable(Room,Seed,Floor,Wave,0))
							return Fail(TEXT("Unstable wave size, warning state or checkpoint replay"));
						const bool bScripted=Layout.Type==R::Boss || (Layout.bElite && Wave==3);
						if (!bScripted && Room.ThreatBudget>(Layout.bElite?8:7)+Floor*2+Wave+1)
							return Fail(TEXT("Wave exceeds its region budget"));
						if (!HasPartners(Types)) return Fail(TEXT("Support cannot open beside an eligible ally"));
						uint32 Present=0;
						for (uint8 Type : Types)
						{
							if (Type>=uint8(E::Device)) return Fail(TEXT("Device or invalid actor in the initial roster"));
							Present |= Bit(E(Type));
						}
						if (Floor==1 && Id==1 && (Present!=(Bit(E::Grunt)|Bit(Wave==1?E::Shooter:E::WindDiver)) ||
							Types.Num()!=(Wave==1?4:5) || Types[1]!=uint8(Wave==1?E::Shooter:E::WindDiver)))
							return Fail(TEXT("The first landing lesson must be free of other specialist threats"));
						LessonsByRoom[Id].Add(Present);
						All |= Present;
						++Lessons;

						FRogueliteRoom Deep=Layout;
						D::PreviewWave(Deep,Seed,Floor,Wave,5);
						if (Deep.WaveCount!=Room.WaveCount || Deep.FirstPocket!=Room.FirstPocket ||
							!Repeatable(Deep,Seed,Floor,Wave,5) || !HasPartners(Deep.EnemyTypes))
							return Fail(TEXT("Deep expedition changed the checkpoint layout or lost a support ally"));
						if (Id==3 && Wave==Room.WaveCount)
						{
							const E Bonus[] = {E::WindAlpha,E::TwinRoller,E::MoltenRam};
							if (Deep.EnemyTypes.IsEmpty() || Deep.EnemyTypes[0]!=uint8(Bonus[Floor-1]) ||
								Deep.EnemyTypes.Num()>6+Floor || Deep.ThreatBudget>Room.ThreatBudget+6)
								return Fail(TEXT("Deep expedition reserve is absent or exceeds the elite allowance"));
						}
						else if (Deep.EnemyTypes!=Types) return Fail(TEXT("Unrelated roster changed with expedition depth"));
					}
				}
				// A detour can precede the next main room. Optional lessons
				// cannot be prerequisites for a player taking the direct path.
				const uint32 Required=Guaranteed|Region[Floor-1];
				for (int32 Branch=0; Branch<4; ++Branch)
				{
					uint32 Known=Guaranteed;
					for (int32 Id : {1,5,2,6,3,4})
					{
						if ((Id==5 && !(Branch&1)) || (Id==6 && !(Branch&2))) continue;
						for (int32 Index=0; Index<LessonsByRoom[Id].Num(); ++Index)
						{
							const uint32 Present=LessonsByRoom[Id][Index];
							const uint32 New=Present & ~Known;
							if ((New & (New-1u))!=0)
							{
								AddError(FString::Printf(TEXT("Two new threats mask=%08x seed=%d floor=%d room=%d wave=%d branch=%d fallback=%d"),
									New,Seed,Floor,Id,Index+1,Branch,int32(bFallback)));
								return false;
							}
							for (int32 Elite=0; Elite<int32(UE_ARRAY_COUNT(Precursor)); ++Elite)
								if ((Present & Bit(E(uint8(E::BannerBulwark)+Elite))) && !(Known & Bit(Precursor[Elite])))
								{
									AddError(FString::Printf(TEXT("Elite precedes its base lesson seed=%d floor=%d elite=%d"),Seed,Floor,Elite));
									return false;
								}
							Known |= Present;
						}
					}
					if ((Known & Required)!=Required || (!Branch && Known!=Required))
					{
						AddError(FString::Printf(TEXT("Missing or misplaced main-route encounter seed=%d floor=%d branch=%d difference=%08x"),
							Seed,Floor,Branch,Known^Required));
						return false;
					}
					++Routes;
				}
				Guaranteed=Required;
			}
		}
		TArray<FRogueliteRoom> Last;
		bool bFallback=false;
		if (!D::PreviewLayout(Seed,Last,bFallback,false,4) || Last.Num()!=1 || Last[0].EnemyTypes.Num()!=1 ||
			Last[0].EnemyTypes[0]!=uint8(E::ZeroCore) || !Repeatable(Last[0],Seed,4,1,0))
		{
			AddError(FString::Printf(TEXT("The final encounter cannot be rebuilt seed=%d"),Seed));
			return false;
		}
		All |= Bit(E::ZeroCore);
	}
	TestEqual(TEXT("All 18 ordinary species, six elites and four bosses are reachable"),All,Bit(E::Device)-1u);
	TestEqual(TEXT("Every regional combat template has been exercised"),Courts.Num(),24);
	TestEqual(TEXT("Standard and fallback layouts"),Layouts,48*2*3);
	TestEqual(TEXT("All combinations of early and late branches"),Routes,48*2*3*4);
	AddInfo(FString::Printf(TEXT("ENCOUNTER_ECOLOGY layouts=%d waves=%d routes=%d"),Layouts,Lessons,Routes));
	return !HasAnyErrors();
}

#endif
