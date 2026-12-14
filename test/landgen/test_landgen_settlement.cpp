/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <numbers>
#include <optional>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Features.h>
#include <landgen/Generator.h>
#include <landgen/Settlement.h>

using namespace openblack::landgen;
using settlement::Building;
using settlement::Plan;

namespace
{
constexpr float k_StartX = 60.0f;
constexpr float k_StartZ = 70.0f;

Grid<uint8_t> Clear()
{
	return {129, 0};
}

float Distance(float ax, float az, float bx, float bz)
{
	return std::sqrt(((ax - bx) * (ax - bx)) + ((az - bz) * (az - bz)));
}

size_t CountOf(const Plan& plan, Building building)
{
	return static_cast<size_t>(
	    std::ranges::count_if(plan.town.buildings, [building](const auto& placed) { return placed.building == building; }));
}

size_t HousesOf(const Plan& plan)
{
	return static_cast<size_t>(std::ranges::count_if(plan.town.buildings, [](const auto& placed) {
		return !placed.planned && std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end();
	}));
}

/// The town of the player on a land with only the player
settlement::StartTown Start()
{
	return settlement::SkirmishTown(1, 0);
}

/// The count of the people of all the houses of a start town
size_t PeopleOf(const settlement::StartTown& town)
{
	size_t people = 0;
	for (const auto& house : town.houses)
	{
		people += house.people.size();
	}
	return people;
}

features::Feature TreeAt(float x, float z)
{
	return {.kind = features::Kind::Tree, .type = 0, .x = x, .z = z, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f};
}

/// A small land that generates quickly
Settings SmallSettings(uint64_t seed)
{
	Settings settings;
	settings.seed = seed;
	settings.side = 129;
	settings.base.seaMargin = 12;
	settings.base.hollows = 2;
	settings.base.hollowRadius = 6.0f;
	settings.hydraulic.drops = 8000;
	settings.thermal.passes = 10;
	settings.rivers.sourceFlow = 150.0f;
	settings.wind = climate::Wind::West;
	settings.landType.type = landtypes::Type::BigIsland;
	return settings;
}
} // namespace

TEST(LandgenSettlement, ATownOnClearGroundHasRoom)
{
	const settlement::Settings settings;
	const settlement::Site start {.x = 60.0f, .z = 64.0f};
	const settlement::Site town {.x = 60.0f + (settings.townDistance / 10.0f), .z = 64.0f};
	for (size_t player = 0; player < 4; ++player)
	{
		EXPECT_TRUE(settlement::HasRoom(start, town, settlement::SkirmishTown(4, player), Clear(), 1, settings));
	}
}

TEST(LandgenSettlement, ATownWithNoFreeGroundHasNoRoom)
{
	const settlement::Settings settings;
	const settlement::Site start {.x = 60.0f, .z = 64.0f};
	const settlement::Site town {.x = 60.0f + (settings.townDistance / 10.0f), .z = 64.0f};
	const Grid<uint8_t> blocked(129, 1);
	EXPECT_FALSE(settlement::HasRoom(start, town, settlement::SkirmishTown(4, 0), blocked, 1, settings));
}

TEST(LandgenSettlement, ATownWithTheWaterOnItsFieldsUsesTheSparePlaces)
{
	// The water covers the ground past the town, where its fields are. The spare places on the two sides of the town hold
	// the fields, as Make puts them. The test gives the same result as Make.
	const settlement::Settings settings;
	const settlement::Site start {.x = 50.0f, .z = 64.0f};
	const settlement::Site town {.x = 50.0f + (settings.townDistance / 10.0f), .z = 64.0f};
	Grid<uint8_t> water(129, 0);
	for (int x = static_cast<int>(town.x) + 4; x < 129; ++x)
	{
		for (int z = 0; z < 129; ++z)
		{
			water.At(x, z) = 1;
		}
	}
	const auto wanted = settlement::SkirmishTown(2, 0);
	EXPECT_TRUE(settlement::HasRoom(start, town, wanted, water, 1, settings));
	Grid<uint8_t> ground(129, 0);
	ground.At(static_cast<int>(std::lround(town.x)), static_cast<int>(town.z)) = 1;
	const auto plan = settlement::Make(start.x, start.z, water, 1, settings, wanted, std::span(&ground, 1));
	EXPECT_NEAR(plan.town.x, town.x * 10.0f, 0.01f);
	EXPECT_EQ(plan.town.fields.size(), wanted.fields);
	// The water also covers the spare places past the side of the town: the fields have no room
	for (int x = 0; x < 129; ++x)
	{
		for (int z = 0; z < 129; ++z)
		{
			if (z < static_cast<int>(town.z) - 2 || z > static_cast<int>(town.z) + 2 || x < static_cast<int>(start.x) + 8)
			{
				water.At(x, z) = 1;
			}
		}
	}
	EXPECT_FALSE(settlement::HasRoom(start, town, wanted, water, 1, settings));
	EXPECT_LT(settlement::Make(start.x, start.z, water, 1, settings, wanted, std::span(&ground, 1)).town.fields.size(),
	          wanted.fields);
}

TEST(LandgenSettlement, TheTempleAndTheTownAreOnTwoSidesOfTheStart)
{
	const settlement::Settings settings;
	const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), 7, settings, Start());
	const float middleX = k_StartX * 10.0f;
	const float middleZ = k_StartZ * 10.0f;
	EXPECT_FLOAT_EQ(Distance(plan.citadelX, plan.citadelZ, middleX, middleZ), settings.citadelDistance);
	EXPECT_FLOAT_EQ(Distance(plan.town.x, plan.town.z, middleX, middleZ), settings.townDistance);
	EXPECT_FLOAT_EQ(Distance(plan.citadelX, plan.citadelZ, plan.town.x, plan.town.z),
	                settings.citadelDistance + settings.townDistance);
	EXPECT_GE(plan.citadelRotation, 0);
	EXPECT_LT(plan.citadelRotation, 6283);
}

TEST(LandgenSettlement, TheTempleOfAStartIsTheTempleOfThePlan)
{
	const settlement::Settings settings;
	for (uint64_t seed = 1; seed <= 8; ++seed)
	{
		const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start());
		const auto temple = settlement::TempleOfStart(k_StartX, k_StartZ, seed, settings);
		EXPECT_NEAR(temple.x * 10.0f, plan.citadelX, 0.01f) << seed;
		EXPECT_NEAR(temple.z * 10.0f, plan.citadelZ, 0.01f) << seed;
	}
}

TEST(LandgenSettlement, TheTownHasEachBuildingOfAStart)
{
	const settlement::Settings settings;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start());
		ASSERT_FALSE(plan.town.buildings.empty());
		// The town centre is first, at the place of the town
		EXPECT_EQ(plan.town.buildings.front().building, Building::TownCentre);
		EXPECT_EQ(plan.town.buildings.front().x, plan.town.x);
		EXPECT_EQ(plan.town.buildings.front().z, plan.town.z);
		EXPECT_EQ(CountOf(plan, Building::TownCentre), 1u);
		EXPECT_EQ(CountOf(plan, Building::StoragePit), 1u);
		EXPECT_EQ(CountOf(plan, Building::Creche), 1u);
		EXPECT_EQ(HousesOf(plan), Start().houses.size());
		EXPECT_TRUE(std::ranges::find(settlement::k_Tribes, plan.town.tribe) != settlement::k_Tribes.end());
	}
}

TEST(LandgenSettlement, TheSeedPicksEachTribe)
{
	const settlement::Settings settings;
	std::set<settlement::Tribe> tribes;
	for (uint64_t seed = 1; seed <= 200; ++seed)
	{
		tribes.insert(settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start()).town.tribe);
	}
	EXPECT_EQ(tribes.size(), settlement::k_Tribes.size());
}

TEST(LandgenSettlement, EachHouseHasThePeopleOfItsHouseOfTheStartTown)
{
	const settlement::Settings settings;
	const auto start = Start();
	const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), 11, settings, start);
	ASSERT_EQ(plan.town.villagers.size(), PeopleOf(start));
	// The same kinds and ages as the start town, and each person near a house
	std::multiset<std::pair<settlement::Villager, int32_t>> wanted;
	for (const auto& house : start.houses)
	{
		for (const auto& person : house.people)
		{
			wanted.insert({person.kind, person.age});
		}
	}
	std::multiset<std::pair<settlement::Villager, int32_t>> got;
	for (const auto& person : plan.town.villagers)
	{
		got.insert({person.kind, person.age});
		const bool nearHouse = std::ranges::any_of(plan.town.buildings, [&person](const auto& placed) {
			return std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end() &&
			       std::abs(placed.x - person.x) <= 4.0f && std::abs(placed.z - person.z) <= 4.0f;
		});
		EXPECT_TRUE(nearHouse);
	}
	EXPECT_EQ(got, wanted);
}

TEST(LandgenSettlement, EachPersonOfTheStartTownLivesInItsHouse)
{
	const settlement::Settings settings;
	const auto start = Start();
	const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), 11, settings, start);
	ASSERT_FALSE(plan.town.villagers.empty());
	// The people of each home, in order, are the people of a house of the start town with the same kind
	std::map<size_t, std::vector<std::pair<settlement::Villager, int32_t>>> homes;
	for (const auto& person : plan.town.villagers)
	{
		ASSERT_TRUE(person.home.has_value());
		ASSERT_LT(*person.home, plan.town.buildings.size());
		const auto& house = plan.town.buildings[*person.home];
		EXPECT_FALSE(house.planned);
		EXPECT_NE(std::ranges::find(settlement::k_AllHouses, house.building), settlement::k_AllHouses.end());
		EXPECT_LE(std::abs(house.x - person.x), 4.0f);
		EXPECT_LE(std::abs(house.z - person.z), 4.0f);
		homes[*person.home].emplace_back(person.kind, person.age);
	}
	for (const auto& [home, people] : homes)
	{
		const auto building = plan.town.buildings[home].building;
		const bool ofTheStart = std::ranges::any_of(start.houses, [&people, building](const auto& house) {
			// The analyzer does not see that the people of a home are all set.
			// NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage)
			return house.building == building && std::ranges::equal(house.people, people, {}, [](const auto& person) {
				       return std::pair {person.kind, person.age};
			       });
		});
		EXPECT_TRUE(ofTheStart) << home;
	}
}

TEST(LandgenTowns, EachPersonOfANeutralTownLivesInAHouseOfTheTown)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	for (uint32_t number = 0; number < 20; ++number)
	{
		const auto town =
		    settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Aztec, Clear(), 7, number, settings, mix);
		for (const auto& person : town.villagers)
		{
			ASSERT_TRUE(person.home.has_value());
			ASSERT_LT(*person.home, town.buildings.size());
			const auto& house = town.buildings[*person.home];
			EXPECT_FALSE(house.planned);
			EXPECT_NE(std::ranges::find(settlement::k_AllHouses, house.building), settlement::k_AllHouses.end());
		}
	}
}

TEST(LandgenSettlement, TheBuildingsDoNotTouch)
{
	const settlement::Settings settings;
	const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), 3, settings, Start());
	const float nearest = settings.buildingSpacing - (2.0f * settings.buildingShift);
	for (size_t i = 0; i < plan.town.buildings.size(); ++i)
	{
		for (size_t j = i + 1; j < plan.town.buildings.size(); ++j)
		{
			EXPECT_GE(Distance(plan.town.buildings[i].x, plan.town.buildings[i].z, plan.town.buildings[j].x,
			                   plan.town.buildings[j].z),
			          nearest - 0.001f);
		}
		// No building is on the side of the temple
		EXPECT_GE(Distance(plan.town.buildings[i].x, plan.town.buildings[i].z, plan.citadelX, plan.citadelZ),
		          settings.citadelDistance + settings.townDistance - settings.buildingShift * 2.0f);
	}
}

TEST(LandgenSettlement, TheFieldsAreSquaresOfTheTenMetreLines)
{
	const settlement::Settings settings;
	const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), 5, settings, Start());
	ASSERT_EQ(plan.town.fields.size(), Start().fields);
	std::set<std::pair<float, float>> places;
	for (const auto& field : plan.town.fields)
	{
		EXPECT_FLOAT_EQ(std::fmod(field.x, 10.0f), 5.0f);
		EXPECT_FLOAT_EQ(std::fmod(field.z, 10.0f), 5.0f);
		places.insert({field.x, field.z});
		// The fields are past the houses, away from the temple
		EXPECT_GT(Distance(field.x, field.z, plan.citadelX, plan.citadelZ),
		          Distance(plan.town.x, plan.town.z, plan.citadelX, plan.citadelZ) + settings.buildingSpacing);
	}
	EXPECT_EQ(places.size(), plan.town.fields.size());
}

TEST(LandgenSettlement, NothingGoesOnGroundThatTheLandKeepsClear)
{
	const settlement::Settings settings;
	auto keepClear = Clear();
	// A river along the far side of the town and its fields
	// The clear square has its middle 5 corners from the town centre, towards the temple
	const auto town = settlement::TownOfStart(k_StartX, k_StartZ, 9, settings);
	const float back = 5.0f / (settings.townDistance / 10.0f);
	const auto middleX = static_cast<int>(town.x + ((k_StartX - town.x) * back));
	const auto middleZ = static_cast<int>(town.z + ((k_StartZ - town.z) * back));
	for (int x = 0; x < keepClear.side; ++x)
	{
		for (int z = 0; z < keepClear.side; ++z)
		{
			if (std::abs(x - middleX) > 6 || std::abs(z - middleZ) > 6)
			{
				keepClear.At(x, z) = 1;
			}
		}
	}
	const auto plan = settlement::Make(k_StartX, k_StartZ, keepClear, 9, settings, Start());
	const auto free = [&keepClear](float x, float z) {
		// NOLINTNEXTLINE(bugprone-incorrect-roundings): A different rounding gives a different result.
		return keepClear.At(static_cast<int>((x / 10.0f) + 0.5f), static_cast<int>((z / 10.0f) + 0.5f)) == 0;
	};
	for (const auto& placed : plan.town.buildings)
	{
		EXPECT_TRUE(free(placed.x, placed.z));
	}
	for (const auto& field : plan.town.fields)
	{
		EXPECT_TRUE(free(field.x, field.z));
	}
	// A field whose square is not free goes to a free spare place, so the town keeps all its fields
	EXPECT_EQ(plan.town.fields.size(), Start().fields);
}

TEST(LandgenSettlement, TheSameSeedGivesTheSamePlan)
{
	const settlement::Settings settings;
	const auto first = settlement::Make(k_StartX, k_StartZ, Clear(), 42, settings, Start());
	const auto second = settlement::Make(k_StartX, k_StartZ, Clear(), 42, settings, Start());
	ASSERT_EQ(first.town.buildings.size(), second.town.buildings.size());
	for (size_t i = 0; i < first.town.buildings.size(); ++i)
	{
		EXPECT_EQ(first.town.buildings[i].building, second.town.buildings[i].building);
		EXPECT_EQ(first.town.buildings[i].x, second.town.buildings[i].x);
		EXPECT_EQ(first.town.buildings[i].z, second.town.buildings[i].z);
		EXPECT_EQ(first.town.buildings[i].rotation, second.town.buildings[i].rotation);
	}
	EXPECT_EQ(first.town.villagers.size(), second.town.villagers.size());
	EXPECT_EQ(first.town.tribe, second.town.tribe);

	// Other seeds give other towns
	bool differs = false;
	for (uint64_t seed = 43; seed < 48 && !differs; ++seed)
	{
		const auto other = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start());
		differs = other.citadelX != first.citadelX || other.town.tribe != first.town.tribe ||
		          other.town.buildings.size() != first.town.buildings.size() ||
		          other.town.buildings[1].x != first.town.buildings[1].x;
	}
	EXPECT_TRUE(differs);
}

TEST(LandgenForests, ASquareWithEnoughTreesIsAForest)
{
	const features::ForestSettings settings {.square = 100.0f, .fewest = 3, .most = 10};
	std::vector<features::Feature> features {
	    TreeAt(10.0f, 10.0f),  TreeAt(20.0f, 20.0f),  TreeAt(30.0f, 30.0f), // a forest in the first square
	    TreeAt(510.0f, 10.0f), TreeAt(520.0f, 20.0f),                       // too few trees
	};
	features.push_back(
	    {.kind = features::Kind::Static, .type = 3, .x = 40.0f, .z = 40.0f, .angle = 0.0f, .size = 1.0f, .maxSize = 1.0f});
	const auto forests = features::GroupForests(features, 0.0f, 0.0f, settings);
	ASSERT_EQ(forests.size(), 1u);
	EXPECT_EQ(forests[0].id, 1u);
	// The forest is at its first tree
	EXPECT_EQ(forests[0].x, 10.0f);
	EXPECT_EQ(forests[0].z, 10.0f);
	EXPECT_EQ(features[0].forest, 1u);
	EXPECT_EQ(features[2].forest, 1u);
	EXPECT_EQ(features[3].forest, 0u);
	EXPECT_EQ(features[5].forest, 0u);
}

TEST(LandgenForests, TheNearestSquaresMakeTheFirstForests)
{
	const features::ForestSettings settings {.square = 100.0f, .fewest = 2, .most = 2};
	std::vector<features::Feature> features;
	for (const float x : {950.0f, 50.0f, 450.0f})
	{
		features.push_back(TreeAt(x, 50.0f));
		features.push_back(TreeAt(x + 10.0f, 60.0f));
	}
	const auto forests = features::GroupForests(features, 400.0f, 50.0f, settings);
	ASSERT_EQ(forests.size(), 2u);
	// The square at 450 is nearest the point, then the square at 50. The square at 950 is past the most.
	EXPECT_EQ(features[4].forest, 1u);
	EXPECT_EQ(features[2].forest, 2u);
	EXPECT_EQ(features[0].forest, 0u);
}

TEST(LandgenGenerator, TheLandHasItsTownAndForests)
{
	const auto land = Generate(SmallSettings(77));
	const float middleX = land.start.x * 10.0f;
	const float middleZ = land.start.z * 10.0f;
	// The temple is on the flat top of the start, and the town is off it
	const settlement::Settings rules;
	EXPECT_NEAR(Distance(land.settlement.town.x, land.settlement.town.z, middleX, middleZ), rules.townDistance, 0.01f);
	EXPECT_GT(Distance(land.settlement.town.x, land.settlement.town.z, middleX, middleZ), land.start.radius * 10.0f);
	EXPECT_LT(Distance(land.settlement.citadelX, land.settlement.citadelZ, middleX, middleZ), land.start.radius * 10.0f);
	EXPECT_GE(HousesOf(land.settlement), 1u);
	std::set<uint32_t> ids;
	for (const auto& forest : land.forests)
	{
		EXPECT_TRUE(ids.insert(forest.id).second);
	}
	EXPECT_LE(land.forests.size(), Settings {}.forests.most);
	for (const auto& feature : land.features)
	{
		if (feature.forest != 0)
		{
			EXPECT_EQ(feature.kind, features::Kind::Tree);
			EXPECT_TRUE(ids.contains(feature.forest));
		}
	}
}

namespace
{
/// A flat fake land of 513 corners: 40 m high (60 altitudes), 150 m from the sea everywhere and far from rivers
struct FakeLand
{
	Grid<float> heights {513, 60.0f};
	Grid<float> sea {513, 15.0f};
	Grid<float> rivers {513, 100.0f};
};

float MinimumDistance(const std::vector<settlement::Site>& sites, settlement::Site first, size_t index)
{
	float closest = Distance(sites[index].x, sites[index].z, first.x, first.z);
	for (size_t j = 0; j < sites.size(); ++j)
	{
		if (j != index)
		{
			closest = std::min(closest, Distance(sites[index].x, sites[index].z, sites[j].x, sites[j].z));
		}
	}
	return closest;
}
} // namespace

TEST(LandgenTowns, TheLandHasAsManyTownsAsALandOfTheStory)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	std::set<size_t> counts;
	for (uint64_t seed = 1; seed <= 40; ++seed)
	{
		const auto sites =
		    settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, seed, settings);
		// The player's town and the neutral towns. A count of the story above the most neutral towns stops at it.
		const auto towns = sites.size() + 1;
		const bool ofTheStory =
		    std::ranges::find(settings.townCounts, static_cast<uint32_t>(towns)) != settings.townCounts.end();
		EXPECT_TRUE(ofTheStory || towns == settings.mostNeutral + 1) << towns;
		EXPECT_LE(sites.size(), settings.mostNeutral);
		counts.insert(towns);
	}
	EXPECT_EQ(counts, (std::set<size_t> {6, 8, 10, 11}));
}

TEST(LandgenTowns, EachTownIsInTheReachOfATownBeforeItAndNotTooNear)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	const auto sites = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, 5, settings);
	ASSERT_FALSE(sites.empty());
	for (size_t i = 0; i < sites.size(); ++i)
	{
		EXPECT_GE(MinimumDistance(sites, first, i) * 10.0f, settings.nearestTown - 0.01f);
		// The nearest town before this town is in the reach
		float before = Distance(sites[i].x, sites[i].z, first.x, first.z);
		for (size_t j = 0; j < i; ++j)
		{
			before = std::min(before, Distance(sites[i].x, sites[i].z, sites[j].x, sites[j].z));
		}
		EXPECT_LE(before * 10.0f, settings.farthestTown + 0.01f);
	}
}

TEST(LandgenTowns, TheSearchDoesNotTryThePlacesToSkip)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	const auto sites = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, 5, settings);
	ASSERT_FALSE(sites.empty());
	const std::vector<settlement::Site> firsts {first};
	const auto again = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, 5, settings,
	                                         nullptr, nullptr, std::span(sites.data(), 1));
	EXPECT_TRUE(std::ranges::none_of(
	    again, [&sites](const settlement::Site& site) { return site.x == sites.front().x && site.z == sites.front().z; }));
}

TEST(LandgenTowns, TheFlatGroundOfATownIsOnThePartWithTheMostOfItsCorners)
{
	Grid<uint32_t> parts(64, 0);
	// Part 2 covers the middle and the half of the land at the higher x, and part 1 the rest
	for (int x = 0; x < 64; ++x)
	{
		for (int z = 0; z < 64; ++z)
		{
			parts.At(x, z) = x >= 31 ? 2 : 1;
		}
	}
	EXPECT_EQ(settlement::PartOfFlatGround(parts, {.x = 32.0f, .z = 32.0f}, 6.0f), 2U);
	EXPECT_EQ(settlement::PartOfFlatGround(parts, {.x = 29.0f, .z = 32.0f}, 6.0f), 1U);
	// The corners on no part do not count
	Grid<uint32_t> none(64, 0);
	EXPECT_EQ(settlement::PartOfFlatGround(none, {.x = 32.0f, .z = 32.0f}, 6.0f), 0U);
	none.At(36, 32) = 5;
	EXPECT_EQ(settlement::PartOfFlatGround(none, {.x = 32.0f, .z = 32.0f}, 6.0f), 5U);
}

TEST(LandgenTowns, NoTownStandsOnGroundOutOfTheRules)
{
	FakeLand land;
	const settlement::SiteSettings settings;
	// The west half of the map is a set of bands that each break one rule. The east half is good ground.
	for (int x = 0; x < 256; ++x)
	{
		for (int z = 0; z < 513; ++z)
		{
			switch ((x / 32) % 5)
			{
			case 0:
				// 3.4 m: too low
				land.heights.At(x, z) = 5.0f;
				break;
			case 1:
				// 154 m: too high
				land.heights.At(x, z) = 230.0f;
				break;
			case 2:
				// 40 m from the sea
				land.sea.At(x, z) = 4.0f;
				break;
			case 3:
				// 400 m from the sea
				land.sea.At(x, z) = 40.0f;
				break;
			default:
				// On the bank of a river
				land.rivers.At(x, z) = 1.0f;
				break;
			}
		}
	}
	// A rough strip: the ground rises 40 m at each second corner
	for (int x = 256; x < 300; ++x)
	{
		for (int z = 0; z < 513; ++z)
		{
			land.heights.At(x, z) = 60.0f + (((x + z) % 2 == 0) ? 60.0f : 0.0f);
		}
	}
	const settlement::Site first {.x = 400.0f, .z = 256.0f};
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto sites =
		    settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, seed, settings);
		for (const auto& site : sites)
		{
			EXPECT_GE(site.x, 300.0f);
		}
	}
}

TEST(LandgenTowns, NoTownMakesTheGroundOfTheStartFlat)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	const std::array keepOut {settlement::Area {.x = 251.0f, .z = 256.0f, .radius = 15.0f}};
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto sites =
		    settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, keepOut, seed, settings);
		for (const auto& site : sites)
		{
			EXPECT_GE(Distance(site.x, site.z, keepOut[0].x, keepOut[0].z), keepOut[0].radius + settings.blendRadius);
		}
	}
}

// On a land for more than one player, a neutral town keeps the nearest distance of the skirmish lands from each player
// town, which is less than the nearest distance of the towns of the story
TEST(LandgenTowns, ANeutralTownKeepsTheSkirmishDistanceFromEachPlayerTown)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const std::array firsts {settlement::Site {.x = 200.0f, .z = 256.0f}, settlement::Site {.x = 312.0f, .z = 256.0f}};
	bool nearerThanTheStory = false;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		const auto sites =
		    settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed, settings);
		ASSERT_FALSE(sites.empty());
		for (const auto& site : sites)
		{
			for (const auto& first : firsts)
			{
				const float metres = Distance(site.x, site.z, first.x, first.z) * 10.0f;
				EXPECT_GE(metres, settings.nearestPlayerTown - 0.01f) << "seed " << seed;
				nearerThanTheStory = nearerThanTheStory || metres < settings.nearestTown;
			}
		}
	}
	EXPECT_TRUE(nearerThanTheStory);
}

TEST(LandgenTowns, NoTownStandsInALakeOrOnItsRim)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	const std::span<const settlement::Site> firsts(&first, 1);
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		// A lake covers the ground round each town that the land gets without lakes
		const auto dry = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed, settings);
		ASSERT_FALSE(dry.empty());
		Grid<uint8_t> lakes(land.heights.side, 0);
		const auto lakeRadius = static_cast<int>(settings.flatRadius);
		for (auto i : dry)
		{
			const auto cx = static_cast<int>(i.x);
			const auto cz = static_cast<int>(i.z);
			for (int dx = -lakeRadius; dx <= lakeRadius; ++dx)
			{
				for (int dz = -lakeRadius; dz <= lakeRadius; ++dz)
				{
					lakes.At(cx + dx, cz + dz) = 1;
				}
			}
		}
		const auto sites =
		    settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed, settings, &lakes);
		ASSERT_FALSE(sites.empty());
		// No lake is in the circle where the town ground blends into the land, so that the shore of each lake can have
		// its flat steps
		const auto reach = static_cast<int>(settings.blendRadius);
		for (size_t i = 0; i < sites.size(); ++i)
		{
			const auto cx = static_cast<int>(sites[i].x);
			const auto cz = static_cast<int>(sites[i].z);
			for (int dx = -reach; dx <= reach; ++dx)
			{
				for (int dz = -reach; dz <= reach; ++dz)
				{
					if ((dx * dx) + (dz * dz) <= reach * reach)
					{
						EXPECT_EQ(lakes.At(cx + dx, cz + dz), 0) << "seed " << seed << " town " << i;
					}
				}
			}
		}
	}
}

TEST(LandgenTowns, TheSameSeedGivesTheSamePlaces)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	const auto one = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, 9, settings);
	const auto two = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, 9, settings);
	ASSERT_EQ(one.size(), two.size());
	for (size_t i = 0; i < one.size(); ++i)
	{
		EXPECT_EQ(one[i].x, two[i].x);
		EXPECT_EQ(one[i].z, two[i].z);
	}
}

TEST(LandgenTowns, TheLandHasFourToSixTribesWithThePlayersTribeFirst)
{
	const settlement::SiteSettings settings;
	std::set<size_t> counts;
	for (uint64_t seed = 1; seed <= 40; ++seed)
	{
		const auto tribes = settlement::TribesOf(settlement::Tribe::Greek, seed, settings);
		ASSERT_FALSE(tribes.empty());
		EXPECT_EQ(tribes.front(), settlement::Tribe::Greek);
		EXPECT_EQ(std::set<settlement::Tribe>(tribes.begin(), tribes.end()).size(), tribes.size());
		EXPECT_GE(tribes.size(), 4u);
		EXPECT_LE(tribes.size(), 6u);
		counts.insert(tribes.size());
	}
	EXPECT_EQ(counts.size(), 3u);
}

TEST(LandgenTowns, EachOtherTribeOfTheLandHasATown)
{
	const std::vector tribes {settlement::Tribe::Norse, settlement::Tribe::Celtic, settlement::Tribe::Japanese,
	                          settlement::Tribe::Indian};
	const auto towns = settlement::TribesOfTowns(tribes, 9, 3);
	ASSERT_EQ(towns.size(), 9u);
	for (size_t i = 1; i < tribes.size(); ++i)
	{
		EXPECT_TRUE(std::ranges::find(towns, tribes[i]) != towns.end());
	}
	for (const auto tribe : towns)
	{
		EXPECT_TRUE(std::ranges::find(tribes, tribe) != tribes.end());
	}
	// A land with fewer towns than tribes gives each town a tribe
	EXPECT_EQ(settlement::TribesOfTowns(tribes, 2, 3).size(), 2u);
}

TEST(LandgenTowns, ANeutralTownHasTheMixOfBuildingsOfTheTownsOfTheStory)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	struct Count
	{
		size_t built {0};
		size_t planned {0};
	};
	std::array<Count, 5> counts {};
	constexpr std::array k_Kinds {Building::StoragePit, Building::Creche, Building::Workshop, Building::Graveyard,
	                              Building::Wonder};
	constexpr uint32_t k_Towns = 600;
	for (uint32_t number = 0; number < k_Towns; ++number)
	{
		const auto town =
		    settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Aztec, Clear(), 7, number, settings, mix);
		EXPECT_EQ(town.tribe, settlement::Tribe::Aztec);
		ASSERT_FALSE(town.buildings.empty());
		EXPECT_EQ(town.buildings.front().building, Building::TownCentre);
		EXPECT_FALSE(town.buildings.front().planned);
		EXPECT_FLOAT_EQ(town.x, k_StartX * 10.0f);
		EXPECT_FLOAT_EQ(town.z, k_StartZ * 10.0f);
		size_t houses = 0;
		size_t plannedHouses = 0;
		bool builtWonder = false;
		for (const auto& placed : town.buildings)
		{
			const auto kind = std::ranges::find(k_Kinds, placed.building);
			if (kind != k_Kinds.end())
			{
				auto& count = counts.at(static_cast<size_t>(kind - k_Kinds.begin()));
				++(placed.planned ? count.planned : count.built);
			}
			if (std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end())
			{
				++(placed.planned ? plannedHouses : houses);
			}
			builtWonder = builtWonder || (placed.building == Building::Wonder && !placed.planned);
		}
		// A wonder stands only in a town with 15 houses or more, with its planned houses
		EXPECT_TRUE(!builtWonder || houses + plannedHouses >= mix.largeTown);
		EXPECT_GE(houses, settings.fewestHouses);
		EXPECT_LE(houses, settings.mostHouses);
		EXPECT_EQ(town.fields.size(), static_cast<size_t>(settings.fieldRows * settings.fieldColumns));
		EXPECT_GE(town.villagers.size(), houses * settings.fewestPeople);
		EXPECT_LE(town.villagers.size(), houses * settings.mostPeople);
		// The buildings do not touch
		const float nearest = settings.buildingSpacing - (2.0f * settings.buildingShift);
		for (size_t i = 0; i < town.buildings.size(); ++i)
		{
			for (size_t j = i + 1; j < town.buildings.size(); ++j)
			{
				EXPECT_GE(Distance(town.buildings[i].x, town.buildings[i].z, town.buildings[j].x, town.buildings[j].z),
				          nearest - 0.001f);
			}
		}
	}
	// Near the shares of the 60 towns of the story with five buildings or more
	const std::array shares {mix.storagePit, mix.creche, mix.workshop, mix.graveyard, mix.wonder};
	for (size_t i = 0; i < k_Kinds.size(); ++i)
	{
		EXPECT_NEAR(static_cast<float>(counts.at(i).built) / k_Towns, shares.at(i).built, 0.05f) << i;
		EXPECT_NEAR(static_cast<float>(counts.at(i).planned) / k_Towns, shares.at(i).planned, 0.05f) << i;
	}
	// Few towns have 15 houses or more, so few towns have a wonder that stands
	EXPECT_LT(counts.at(4).built, k_Towns / 20);
}

TEST(LandgenTowns, ANeutralTownHasPlannedHousesAsTheTownsOfTheStory)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	constexpr uint32_t k_Towns = 600;
	size_t withPlanned = 0;
	std::vector<float> distances;
	for (uint32_t number = 0; number < k_Towns; ++number)
	{
		const auto town =
		    settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Celtic, Clear(), 9, number, settings, mix);
		size_t planned = 0;
		size_t built = 0;
		for (const auto& placed : town.buildings)
		{
			if (std::ranges::find(settlement::k_AllHouses, placed.building) == settlement::k_AllHouses.end())
			{
				continue;
			}
			if (!placed.planned)
			{
				++built;
				continue;
			}
			++planned;
			const float distance = Distance(placed.x, placed.z, town.x, town.z);
			distances.push_back(distance);
			// The farthest band of distance ends at 200 m. The place of a slot moves by the shift at most.
			EXPECT_LE(distance, 200.0f + (2.0f * settings.buildingShift));
		}
		// Nobody lives in a planned house
		EXPECT_LE(town.villagers.size(), built * settings.mostPeople);
		if (planned > 0)
		{
			++withPlanned;
			EXPECT_GE(planned, mix.fewestPlannedHouses);
			EXPECT_LE(planned, mix.fewestPlannedHouses + mix.plannedHouseWeights.size() - 1);
		}
	}
	// 38 of the 60 towns of the story have planned houses
	EXPECT_NEAR(static_cast<float>(withPlanned) / k_Towns, mix.plannedHouseShare, 0.06f);
	// The planned houses of the story are 65 m from the centre (the median), and 7.7 percent are farther than 120 m
	std::ranges::sort(distances);
	ASSERT_FALSE(distances.empty());
	EXPECT_NEAR(distances.at(distances.size() / 2), 65.0f, 15.0f);
	const auto far = std::ranges::count_if(distances, [](float distance) { return distance > 120.0f; });
	EXPECT_NEAR(static_cast<float>(far) / static_cast<float>(distances.size()), 21.0f / 271.0f, 0.04f);
}

TEST(LandgenTowns, NoPlannedHouseOrFarHouseStandsOnSteepGround)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	// The ground rises 1 m for each metre to the east (45 degrees)
	Grid<float> metres {129, 0.0f};
	for (int x = 0; x < 129; ++x)
	{
		for (int z = 0; z < 129; ++z)
		{
			metres.At(x, z) = static_cast<float>(x) * 10.0f;
		}
	}
	for (uint32_t number = 0; number < 200; ++number)
	{
		const auto town = settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Greek, Clear(), 4, number,
		                                       settings, mix, &metres);
		for (const auto& placed : town.buildings)
		{
			if (std::ranges::find(settlement::k_AllHouses, placed.building) == settlement::k_AllHouses.end())
			{
				continue;
			}
			EXPECT_FALSE(placed.planned);
			EXPECT_LE(Distance(placed.x, placed.z, town.x, town.z), 60.0f);
		}
	}
}

TEST(LandgenTowns, SomeNeutralTownsHaveAHouseFarOut)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	constexpr uint32_t k_Towns = 1000;
	size_t withFar = 0;
	for (uint32_t number = 0; number < k_Towns; ++number)
	{
		const auto town =
		    settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Norse, Clear(), 6, number, settings, mix);
		size_t far = 0;
		for (const auto& placed : town.buildings)
		{
			const float distance = Distance(placed.x, placed.z, town.x, town.z);
			if (placed.planned || distance <= 110.0f)
			{
				continue;
			}
			++far;
			EXPECT_NE(std::ranges::find(settlement::k_AllHouses, placed.building), settlement::k_AllHouses.end());
			// The distance of a far house of the story
			EXPECT_TRUE(std::ranges::any_of(mix.farHouseDistances, [distance](float story) {
				return std::fabs(story - distance) < 0.01f;
			})) << distance;
			// The people of the house live at the house
			EXPECT_TRUE(std::ranges::any_of(town.villagers, [&placed](const auto& person) {
				return Distance(person.x, person.z, placed.x, placed.z) < 6.0f;
			}));
		}
		EXPECT_LE(far, mix.farHouseWeights.size());
		withFar += far > 0 ? 1 : 0;
	}
	// 4 of the 47 towns of the story with 4 to 9 houses that stand have a house far out
	EXPECT_NEAR(static_cast<float>(withFar) / k_Towns, mix.farHouseShare, 0.03f);
}

TEST(LandgenTowns, EachTownIsOnThePartOfTheLandOfTheFirstTown)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	// A cliff divides the land in two parts at x = 300. The first town is on the west part.
	Grid<uint32_t> parts(land.heights.side, 1);
	for (int x = 300; x < land.heights.side; ++x)
	{
		for (int z = 0; z < land.heights.side; ++z)
		{
			parts.At(x, z) = 2;
		}
	}
	const settlement::Site first {.x = 280.0f, .z = 256.0f};
	const std::span<const settlement::Site> firsts(&first, 1);
	bool eastWithoutParts = false;
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		for (const auto& site :
		     settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed, settings))
		{
			eastWithoutParts = eastWithoutParts || site.x >= 300.0f;
		}
		const auto sites = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed,
		                                         settings, nullptr, &parts);
		ASSERT_FALSE(sites.empty());
		for (const auto& site : sites)
		{
			EXPECT_LT(site.x, 300.0f) << "seed " << seed;
		}
	}
	// Without the parts, some towns go to the east part
	EXPECT_TRUE(eastWithoutParts);
}

// The ground of a town becomes flat later, so the middle of a town on steep ground can be on a small part of its own.
// The town is on the part that has the most corners of its flat ground.
TEST(LandgenTowns, AFirstTownIsOnThePartOfMostOfItsFlatGround)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	// A cliff divides the land in two parts at x = 300. The first town is on the west part, but its middle corner is a
	// part of its own.
	Grid<uint32_t> parts(land.heights.side, 1);
	for (int x = 300; x < land.heights.side; ++x)
	{
		for (int z = 0; z < land.heights.side; ++z)
		{
			parts.At(x, z) = 2;
		}
	}
	const settlement::Site first {.x = 280.0f, .z = 256.0f};
	parts.At(280, 256) = 3;
	const std::span<const settlement::Site> firsts(&first, 1);
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto sites = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed,
		                                         settings, nullptr, &parts);
		// Without the rule, the part of the middle corner has no place for a town
		ASSERT_FALSE(sites.empty()) << "seed " << seed;
		EXPECT_LE(sites.size(), settlement::NeutralTownCount(seed, settings)) << "seed " << seed;
		for (const auto& site : sites)
		{
			EXPECT_LT(site.x, 300.0f) << "seed " << seed;
		}
	}
}

// The town of player one can be on a small part, for example next to a stream with steep banks. The paths join the
// town of each player, so the neutral towns go on the part of most of the towns of the players.
TEST(LandgenTowns, TheTownsAreOnThePartOfMostOfTheTownsOfThePlayers)
{
	const FakeLand land;
	const settlement::SiteSettings settings;
	// A cliff divides the land in two parts at x = 300. The town of player one is on the west part, and the towns of
	// players two and three are on the east part.
	Grid<uint32_t> parts(land.heights.side, 1);
	for (int x = 300; x < land.heights.side; ++x)
	{
		for (int z = 0; z < land.heights.side; ++z)
		{
			parts.At(x, z) = 2;
		}
	}
	const std::array<settlement::Site, 3> firsts {
	    {{.x = 280.0f, .z = 256.0f}, {.x = 340.0f, .z = 150.0f}, {.x = 340.0f, .z = 360.0f}}};
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto sites = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, firsts, {}, seed,
		                                         settings, nullptr, &parts);
		ASSERT_FALSE(sites.empty()) << "seed " << seed;
		for (const auto& site : sites)
		{
			EXPECT_GE(site.x, 300.0f) << "seed " << seed;
		}
	}
}

TEST(LandgenTowns, TheHousesOfANeutralTownAreTheKindsOfItsTribe)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	std::set<Building> indian;
	std::set<Building> japanese;
	for (uint32_t number = 0; number < 100; ++number)
	{
		for (const auto& [tribe, kinds] :
		     {std::pair {settlement::Tribe::Indian, &indian}, std::pair {settlement::Tribe::Japanese, &japanese}})
		{
			for (const auto& placed :
			     settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, tribe, Clear(), 3, number, settings, mix).buildings)
			{
				if (std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end())
				{
					kinds->insert(placed.building);
				}
			}
		}
	}
	// The Indian towns of the story have no house of kind B. The Japanese towns have all six kinds.
	EXPECT_EQ(indian.size(), 5u);
	EXPECT_FALSE(indian.contains(Building::AbodeB));
	EXPECT_EQ(japanese.size(), 6u);
}

TEST(LandgenTowns, TheTownOfTheStartKeepsItsBuildings)
{
	// The town of the start always has a storage pit and a creche that stand, and no wonder. The town of player one on
	// Two Gods has no planned building.
	const settlement::Settings settings;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start());
		EXPECT_EQ(CountOf(plan, Building::StoragePit), 1u);
		EXPECT_EQ(CountOf(plan, Building::Creche), 1u);
		EXPECT_EQ(CountOf(plan, Building::Wonder), 0u);
		EXPECT_TRUE(std::ranges::none_of(plan.town.buildings, [](const auto& placed) { return placed.planned; }));
		EXPECT_TRUE(plan.town.fishFarms.empty());
	}
}

TEST(LandgenTowns, TheTownOfEachPlayerTakesTheTownOfTheSkirmishLandWithTheSameCountOfPlayers)
{
	// Two Gods: 8 houses with 34 and 35 people, a workshop and no graveyard. A land with only the player takes player
	// one of Two Gods.
	const auto one = settlement::SkirmishTown(1, 0);
	const auto twoFirst = settlement::SkirmishTown(2, 0);
	const auto twoSecond = settlement::SkirmishTown(2, 1);
	EXPECT_EQ(one.houses.size(), 8u);
	EXPECT_EQ(PeopleOf(one), 34u);
	EXPECT_EQ(PeopleOf(twoFirst), 34u);
	EXPECT_EQ(PeopleOf(twoSecond), 35u);
	EXPECT_EQ(one.workshopWood, std::optional<int32_t>(0));
	EXPECT_FALSE(one.graveyard.has_value());
	EXPECT_EQ(one.fields, 6u);
	EXPECT_TRUE(one.plannedHouses.empty());
	// Three Gods: 7, 7 and 6 houses with 20, 19 and 19 people, 3 to 5 planned houses and a planned graveyard
	const std::array<size_t, 3> threeHouses {7, 7, 6};
	const std::array<size_t, 3> threePeople {20, 19, 19};
	const std::array<size_t, 3> threePlanned {3, 5, 4};
	for (size_t player = 0; player < 3; ++player)
	{
		const auto town = settlement::SkirmishTown(3, player);
		EXPECT_EQ(town.houses.size(), threeHouses.at(player)) << player;
		EXPECT_EQ(PeopleOf(town), threePeople.at(player)) << player;
		EXPECT_EQ(town.plannedHouses.size(), threePlanned.at(player)) << player;
		EXPECT_EQ(town.graveyard, std::optional(true)) << player;
	}
	EXPECT_EQ(settlement::SkirmishTown(3, 2).fields, 8u);
	// Four Gods: 9 or 10 houses with 14 people, a graveyard that stands and 2 fields. The workshop of player one holds
	// 12750 wood.
	for (size_t player = 0; player < 4; ++player)
	{
		const auto town = settlement::SkirmishTown(4, player);
		EXPECT_EQ(town.houses.size(), player == 1 ? 10u : 9u) << player;
		EXPECT_EQ(PeopleOf(town), 14u) << player;
		EXPECT_EQ(town.graveyard, std::optional(false)) << player;
		EXPECT_EQ(town.fields, 2u) << player;
		EXPECT_EQ(town.workshopWood, std::optional<int32_t>(player == 0 ? 12750 : 0)) << player;
	}
}

TEST(LandgenTowns, ThePlanOfEachPlayerHasTheBuildingsAndPeopleOfItsStartTown)
{
	const settlement::Settings settings;
	for (size_t players = 1; players <= 4; ++players)
	{
		for (size_t player = 0; player < players; ++player)
		{
			const auto start = settlement::SkirmishTown(players, player);
			const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), 7 + player, settings, start);
			const auto& buildings = plan.town.buildings;
			// The kinds of the houses that stand and of the planned houses
			std::multiset<Building> wantedHouses;
			std::ranges::transform(start.houses, std::inserter(wantedHouses, wantedHouses.end()),
			                       &settlement::StartHouse::building);
			std::multiset<Building> gotHouses;
			std::multiset<Building> gotPlanned;
			for (const auto& placed : buildings)
			{
				if (std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end())
				{
					(placed.planned ? gotPlanned : gotHouses).insert(placed.building);
				}
			}
			EXPECT_EQ(gotHouses, wantedHouses) << players << " " << player;
			EXPECT_EQ(gotPlanned, std::multiset<Building>(start.plannedHouses.begin(), start.plannedHouses.end()))
			    << players << " " << player;
			EXPECT_EQ(plan.town.villagers.size(), PeopleOf(start)) << players << " " << player;
			EXPECT_EQ(plan.town.fields.size(), start.fields) << players << " " << player;
			// The workshop with its wood, and the graveyard
			const auto workshop = std::ranges::find(buildings, Building::Workshop, &settlement::Placed::building);
			ASSERT_NE(workshop, buildings.end()) << players << " " << player;
			EXPECT_EQ(workshop->wood, start.workshopWood.value_or(-1)) << players << " " << player;
			const auto graveyard = std::ranges::find(buildings, Building::Graveyard, &settlement::Placed::building);
			ASSERT_EQ(graveyard != buildings.end(), start.graveyard.has_value()) << players << " " << player;
			if (graveyard != buildings.end())
			{
				EXPECT_EQ(graveyard->planned, *start.graveyard) << players << " " << player;
			}
			// No two buildings touch, also in the third row of a large town
			const float nearest = settings.buildingSpacing - (2.0f * settings.buildingShift);
			for (size_t i = 0; i < buildings.size(); ++i)
			{
				for (size_t j = i + 1; j < buildings.size(); ++j)
				{
					EXPECT_GE(Distance(buildings[i].x, buildings[i].z, buildings[j].x, buildings[j].z), nearest - 0.001f);
				}
			}
		}
	}
}

TEST(LandgenTowns, ATownOfAPlayerNearTheWaterKeepsAllItsBuildings)
{
	// The water or the ground near it covers one side of the town, up to one corner past its centre. The buildings whose
	// slots are on that side and the fields whose squares are on that side go to the spare places on the other side.
	const settlement::Settings settings;
	for (size_t players = 1; players <= 4; ++players)
	{
		for (size_t player = 0; player < players; ++player)
		{
			const auto start = settlement::SkirmishTown(players, player);
			const uint64_t seed = 7 + player;
			const auto clear = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, start);
			const auto centreX = static_cast<int>(std::lround(clear.town.x / 10.0f));
			const auto centreZ = static_cast<int>(std::lround(clear.town.z / 10.0f));
			const std::array<std::pair<int, int>, 4> sides {{{1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
			for (const auto& [sideX, sideZ] : sides)
			{
				Grid<uint8_t> water(129, 0);
				for (int x = 0; x < water.side; ++x)
				{
					for (int z = 0; z < water.side; ++z)
					{
						const int past = ((x - centreX) * sideX) + ((z - centreZ) * sideZ);
						water.At(x, z) = past >= -1 ? 1 : 0;
					}
				}
				const auto plan = settlement::Make(k_StartX, k_StartZ, water, seed, settings, start);
				std::multiset<Building> houses;
				std::multiset<Building> planned;
				for (const auto& placed : plan.town.buildings)
				{
					if (std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end())
					{
						(placed.planned ? planned : houses).insert(placed.building);
					}
					// No building other than the centre stands on the water side
					if (placed.building != Building::TownCentre)
					{
						// NOLINTBEGIN(bugprone-incorrect-roundings): The town finds the corner of a place in the same way.
						const auto x = static_cast<int>((placed.x / 10.0f) + 0.5f);
						const auto z = static_cast<int>((placed.z / 10.0f) + 0.5f);
						// NOLINTEND(bugprone-incorrect-roundings)
						EXPECT_EQ(water.At(x, z), 0) << players << " " << player;
					}
				}
				std::multiset<Building> wantedHouses;
				std::ranges::transform(start.houses, std::inserter(wantedHouses, wantedHouses.end()),
				                       &settlement::StartHouse::building);
				const auto where = std::to_string(players) + " players, player " + std::to_string(player) + ", side " +
				                   std::to_string(sideX) + " " + std::to_string(sideZ);
				EXPECT_EQ(houses, wantedHouses) << where;
				EXPECT_EQ(planned, std::multiset<Building>(start.plannedHouses.begin(), start.plannedHouses.end())) << where;
				EXPECT_EQ(plan.town.villagers.size(), PeopleOf(start)) << where;
				EXPECT_EQ(CountOf(plan, Building::StoragePit), 1u) << where;
				EXPECT_EQ(CountOf(plan, Building::Creche), 1u) << where;
				EXPECT_EQ(CountOf(plan, Building::Workshop), start.workshopWood.has_value() ? 1u : 0u) << where;
				EXPECT_EQ(CountOf(plan, Building::Graveyard), start.graveyard.has_value() ? 1u : 0u) << where;
				// The town has all its fields, none on the water side, and no two fields on one square
				EXPECT_EQ(plan.town.fields.size(), start.fields) << where;
				for (size_t i = 0; i < plan.town.fields.size(); ++i)
				{
					const auto& field = plan.town.fields[i];
					// NOLINTBEGIN(bugprone-incorrect-roundings): The town finds the corner of a place in the same way.
					const auto x = static_cast<int>((field.x / 10.0f) + 0.5f);
					const auto z = static_cast<int>((field.z / 10.0f) + 0.5f);
					// NOLINTEND(bugprone-incorrect-roundings)
					EXPECT_EQ(water.At(x, z), 0) << where;
					for (size_t j = i + 1; j < plan.town.fields.size(); ++j)
					{
						const auto& other = plan.town.fields[j];
						EXPECT_GE(Distance(field.x, field.z, other.x, other.z), 10.0f) << where;
					}
				}
				// Each person lives near a house of the town
				for (const auto& person : plan.town.villagers)
				{
					ASSERT_TRUE(person.home.has_value()) << where;
					const auto& home = plan.town.buildings.at(*person.home);
					EXPECT_TRUE(std::ranges::find(settlement::k_AllHouses, home.building) != settlement::k_AllHouses.end())
					    << where;
					EXPECT_LE(Distance(person.x, person.z, home.x, home.z), 6.0f) << where;
				}
			}
		}
	}
}

namespace
{
/// A fake shore: the land rises 1 metre for each 10 metres from the sea at x = 0. The town centre is 150 m inland.
struct FakeShore
{
	Grid<float> aboveSea {64, 0.0f};
	Grid<float> sea {64, 0.0f};
	settlement::Town town;

	FakeShore()
	{
		for (int x = 0; x < 64; ++x)
		{
			for (int z = 0; z < 64; ++z)
			{
				aboveSea.At(x, z) = static_cast<float>(x - 10) * 0.25f;
				sea.At(x, z) = static_cast<float>(std::max(x - 10, 0));
			}
		}
		town.x = 250.0f;
		town.z = 320.0f;
	}
};
} // namespace

TEST(LandgenTowns, AFishFarmIsOnLowFlatGroundOfTheShoreNearTheTown)
{
	const FakeShore shore;
	const settlement::FarmSettings settings;
	size_t towns = 0;
	for (uint32_t number = 0; number < 100; ++number)
	{
		const auto farms =
		    settlement::FishFarms(shore.town, shore.aboveSea, shore.sea, Grid<uint8_t> {64, 0}, {}, 5, number, settings);
		if (farms.empty())
		{
			continue;
		}
		++towns;
		EXPECT_GE(farms.size(), settings.fewest);
		EXPECT_LE(farms.size(), 6u);
		for (size_t i = 0; i < farms.size(); ++i)
		{
			const auto& farm = farms[i];
			// The middle of a 10 metre square
			EXPECT_FLOAT_EQ(std::fmod(farm.x, 10.0f), 5.0f);
			EXPECT_FLOAT_EQ(std::fmod(farm.z, 10.0f), 5.0f);
			const float distance = Distance(farm.x, farm.z, shore.town.x, shore.town.z);
			EXPECT_GE(distance, settings.nearest);
			EXPECT_LE(distance, settings.farthest);
			// The ground under the farm is 0.7 to 2.7 m above the sea
			const float height = ((farm.x / 10.0f) - 10.0f) * 0.25f;
			EXPECT_GE(height, settings.lowest);
			EXPECT_LE(height, settings.highest);
			// Each farm touches a farm before it
			if (i > 0)
			{
				const bool touches =
				    std::any_of(farms.begin(), farms.begin() + static_cast<std::ptrdiff_t>(i),
				                [&farm](const auto& other) { return Distance(farm.x, farm.z, other.x, other.z) < 14.2f; });
				EXPECT_TRUE(touches);
			}
		}
	}
	// The town is 150 m from the sea: 8 of 20 towns of the story at 100 to 150 m have fish farms, and 4 of 15 at 150 to
	// 200 m
	EXPECT_GT(towns, 15u);
	EXPECT_LT(towns, 55u);
}

TEST(LandgenTowns, AFishFarmKeepsOffClearGroundAndTakenSquares)
{
	const FakeShore shore;
	const settlement::FarmSettings settings;
	// The ground of the shore near the town is kept clear, except one strip at z = 32 to 34
	Grid<uint8_t> keepClear {64, 1};
	for (int x = 0; x < 64; ++x)
	{
		for (int z = 32; z <= 34; ++z)
		{
			keepClear.At(x, z) = 0;
		}
	}
	const std::vector taken {settlement::Field {.x = 145.0f, .z = 325.0f}};
	for (uint32_t number = 0; number < 100; ++number)
	{
		for (const auto& farm :
		     settlement::FishFarms(shore.town, shore.aboveSea, shore.sea, keepClear, taken, 5, number, settings))
		{
			EXPECT_GE(farm.z, 320.0f);
			EXPECT_LE(farm.z, 340.0f);
			EXPECT_FALSE(farm.x == 145.0f && farm.z == 325.0f);
		}
	}
}

TEST(LandgenTowns, TheLandGivesFishFarmsToTheShareOfItsTowns)
{
	// Ten towns with a share of 0.4 each: each land has 4 towns with fish farms, and each town has them 4 times in 10
	const std::vector<float> shares(10, 0.4f);
	std::array<size_t, 10> times {};
	for (uint64_t seed = 1; seed <= 500; ++seed)
	{
		const auto towns = settlement::FishFarmTowns(shares, seed);
		ASSERT_EQ(towns.size(), shares.size());
		EXPECT_EQ(std::ranges::count(towns, true), 4);
		for (size_t i = 0; i < towns.size(); ++i)
		{
			times.at(i) += towns[i] ? 1 : 0;
		}
	}
	for (const auto count : times)
	{
		EXPECT_NEAR(static_cast<float>(count) / 500.0f, 0.4f, 0.08f);
	}
	// A town with no share has no fish farms, and a town with a full share always has them
	const std::vector<float> ends {0.0f, 1.0f, 0.0f};
	EXPECT_EQ(settlement::FishFarmTowns(ends, 3), (std::vector<bool> {false, true, false}));
}

TEST(LandgenTowns, ATownThatTheLandGivesNoFishFarmsHasNone)
{
	const FakeShore shore;
	const settlement::FarmSettings settings;
	size_t towns = 0;
	for (uint32_t number = 0; number < 50; ++number)
	{
		EXPECT_TRUE(
		    settlement::FishFarms(shore.town, shore.aboveSea, shore.sea, Grid<uint8_t> {64, 0}, {}, 5, number, settings, false)
		        .empty());
		towns +=
		    settlement::FishFarms(shore.town, shore.aboveSea, shore.sea, Grid<uint8_t> {64, 0}, {}, 5, number, settings, true)
		            .empty()
		        ? 0
		        : 1;
	}
	// The shore near the town has room for the fish farms of each town
	EXPECT_EQ(towns, 50u);
}

TEST(LandgenTowns, ATownFarFromTheShoreHasNoFishFarm)
{
	FakeShore shore;
	// The whole land is 10 m above the sea
	for (auto& height : shore.aboveSea.values)
	{
		height = 10.0f;
	}
	for (uint32_t number = 0; number < 50; ++number)
	{
		EXPECT_TRUE(settlement::FishFarms(shore.town, shore.aboveSea, shore.sea, Grid<uint8_t> {64, 0}, {}, 5, number,
		                                  settlement::FarmSettings {})
		                .empty());
	}
}

TEST(LandgenTowns, TheTownOfTheStartIsWhereThePlanPutsIt)
{
	const settlement::Settings settings;
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start());
		const auto site = settlement::TownOfStart(k_StartX, k_StartZ, seed, settings);
		EXPECT_FLOAT_EQ(site.x * 10.0f, plan.town.x);
		EXPECT_FLOAT_EQ(site.z * 10.0f, plan.town.z);
	}
}

TEST(LandgenTowns, TheTownOfTheStartGoesOnTheGroundThatCanHoldIt)
{
	const settlement::Settings settings;
	const float distance = settings.townDistance / 10.0f;
	for (uint64_t seed = 1; seed <= 10; ++seed)
	{
		const auto first = settlement::TownOfStart(k_StartX, k_StartZ, seed, settings);
		// Only the ground of the opposite direction can hold the town
		Grid<uint8_t> ground(129, 0);
		const float x = (2.0f * k_StartX) - first.x;
		const float z = (2.0f * k_StartZ) - first.z;
		ground.At(static_cast<int>(std::lround(x)), static_cast<int>(std::lround(z))) = 1;
		const auto site = settlement::TownOfStart(k_StartX, k_StartZ, seed, settings, std::span(&ground, 1));
		EXPECT_NEAR(site.x, x, 0.01f) << seed;
		EXPECT_NEAR(site.z, z, 0.01f) << seed;
		EXPECT_NEAR(Distance(site.x, site.z, k_StartX, k_StartZ), distance, 0.01f) << seed;
		// The plan puts the town at the same place, and the other numbers of the seed do not change
		const auto plan = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start(), std::span(&ground, 1));
		const auto firstPlan = settlement::Make(k_StartX, k_StartZ, Clear(), seed, settings, Start());
		EXPECT_FLOAT_EQ(site.x * 10.0f, plan.town.x);
		EXPECT_FLOAT_EQ(site.z * 10.0f, plan.town.z);
		EXPECT_EQ(plan.town.tribe, firstPlan.town.tribe);
		EXPECT_EQ(plan.citadelRotation, firstPlan.citadelRotation);
		// With no ground that can hold the town, the town stays in the first direction
		const Grid<uint8_t> none(129, 0);
		const auto kept = settlement::TownOfStart(k_StartX, k_StartZ, seed, settings, std::span(&none, 1));
		EXPECT_FLOAT_EQ(kept.x, first.x);
		EXPECT_FLOAT_EQ(kept.z, first.z);
	}
}

TEST(LandgenTowns, TheTownOfTheStartStaysOnTheMap)
{
	// The start is 9 corners from the east edge of the map, so the town is off the map in the east direction. No
	// ground can hold the town.
	const settlement::Settings settings;
	const Grid<uint8_t> none(129, 0);
	constexpr float k_EdgeX = 119.0f;
	for (uint64_t seed = 1; seed <= 20; ++seed)
	{
		const auto site = settlement::TownOfStart(k_EdgeX, k_StartZ, seed, settings, std::span(&none, 1));
		EXPECT_TRUE(none.Contains(static_cast<int>(std::lround(site.x)), static_cast<int>(std::lround(site.z)))) << seed;
	}
}

TEST(LandgenTowns, TheTownsOfAGeneratedLandKeepTheirRules)
{
	const auto land = Generate(SmallSettings(77));
	const settlement::SiteSettings rules;
	// The flat ground of a town keeps the shore steps of the sea and the banks of the rivers. One corner more than the
	// shore steps, because the sea at the town stage can be one corner larger or smaller.
	const int side = land.cells.side;
	Grid<uint8_t> sea(side, 0);
	Grid<uint8_t> water(side, 0);
	for (size_t i = 0; i < water.values.size(); ++i)
	{
		sea.values[i] = static_cast<uint8_t>(land.cells.values[i].altitude <= 3 ? 1 : 0);
		water.values[i] = sea.values[i];
	}
	for (const auto& river : land.rivers)
	{
		for (const auto corner : river.corners)
		{
			water.values[corner] = 1;
		}
	}
	const auto toSea = climate::DistanceToWater(sea);
	const auto toWater = climate::DistanceToWater(water);
	const auto nearWater = static_cast<float>(terrain::k_ShoreSteps.size() + 1);
	for (const auto& town : land.settlement.neutral)
	{
		EXPECT_GE(Distance(town.x, town.z, land.settlement.town.x, land.settlement.town.z), rules.nearestTown - 0.01f);
		// The ground of the town is flat. Near the sea, no corner is higher than the town, as on the lands of the story.
		const auto cx = static_cast<int>(town.x / 10.0f);
		const auto cz = static_cast<int>(town.z / 10.0f);
		const auto centre = land.cells.At(cx, cz).altitude;
		for (int d = -4; d <= 4; ++d)
		{
			for (const auto& [x, z] : {std::pair {cx + d, cz}, std::pair {cx, cz + d}})
			{
				const auto altitude = land.cells.At(x, z).altitude;
				if (toWater.At(x, z) > nearWater)
				{
					EXPECT_NEAR(altitude, centre, 1) << "town " << cx << ", " << cz << " corner " << x << ", " << z;
				}
				else if (toSea.At(x, z) <= nearWater && toWater.At(x, z) == toSea.At(x, z))
				{
					EXPECT_LE(altitude, centre + 1) << "town " << cx << ", " << cz << " corner " << x << ", " << z;
				}
			}
		}
	}
	// No tree grows on the ground of a town. Only the idol of a ring village stands at its middle.
	for (const auto& feature : land.features)
	{
		for (const auto& town : land.settlement.neutral)
		{
			if (town.ring && feature.kind == features::Kind::Feature && feature.x == town.x && feature.z == town.z)
			{
				continue;
			}
			EXPECT_GE(Distance(feature.x, feature.z, town.x, town.z), rules.blendRadius * 10.0f - 0.01f);
		}
	}
}

TEST(LandgenTowns, NoShoreCornerInTheFlatGroundOfATownIsHigherThanTheTown)
{
	// On these lands a river comes to the sea next to a town. The banks of the river are also in the shore steps of the
	// sea, and the low shore steps have the altitude of the sea level.
	for (const uint64_t seed : {8u, 41u})
	{
		const auto land = Generate(SmallSettings(seed));
		const int side = land.cells.side;
		Grid<uint8_t> sea(side, 0);
		for (size_t i = 0; i < sea.values.size(); ++i)
		{
			sea.values[i] = static_cast<uint8_t>(land.cells.values[i].altitude <= 3 ? 1 : 0);
		}
		const auto toSea = climate::DistanceToWater(sea);
		const auto steps = static_cast<float>(terrain::k_ShoreSteps.size());
		for (const auto& town : land.settlement.neutral)
		{
			const float middleX = town.x / 10.0f;
			const float middleZ = town.z / 10.0f;
			const int centre = land.cells.At(static_cast<int>(middleX), static_cast<int>(middleZ)).altitude;
			for (int x = static_cast<int>(middleX) - 6; x <= static_cast<int>(middleX) + 6; ++x)
			{
				for (int z = static_cast<int>(middleZ) - 6; z <= static_cast<int>(middleZ) + 6; ++z)
				{
					if (land.cells.Contains(x, z) &&
					    Distance(static_cast<float>(x), static_cast<float>(z), middleX, middleZ) <= 6.0f && sea.At(x, z) == 0 &&
					    toSea.At(x, z) <= steps)
					{
						EXPECT_LE(land.cells.At(x, z).altitude, centre + 1) << "seed " << seed << " corner " << x << ", " << z;
					}
				}
			}
		}
	}
}

TEST(LandgenTowns, ASmallGeneratedLandHasARingVillageWithItsIdol)
{
	const auto land = Generate(SmallSettings(77));
	const auto ring = std::ranges::find_if(land.settlement.neutral, [](const auto& town) { return town.ring; });
	ASSERT_NE(ring, land.settlement.neutral.end());
	const auto idol = std::ranges::find_if(land.features, [&ring](const features::Feature& feature) {
		return feature.kind == features::Kind::Feature && feature.x == ring->x && feature.z == ring->z;
	});
	EXPECT_NE(idol, land.features.end());
}

TEST(LandgenTowns, TheHeightsOfTheTownsSpreadAsTheTownsOfTheStory)
{
	// Flat squares of 40 corners at heights from 6 m to 146 m in steps of 10 m
	FakeLand land;
	for (int x = 0; x < 513; ++x)
	{
		for (int z = 0; z < 513; ++z)
		{
			const int step = (((x / 40) * 7) + ((z / 40) * 3)) % 15;
			land.heights.At(x, z) = (6.0f + (10.0f * static_cast<float>(step))) / 0.67f;
		}
	}
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	std::vector<float> heights;
	for (uint64_t seed = 1; seed <= 30; ++seed)
	{
		for (const auto& site :
		     settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, seed, settings))
		{
			heights.push_back(land.heights.At(static_cast<int>(site.x), static_cast<int>(site.z)) * 0.67f);
		}
	}
	ASSERT_GT(heights.size(), 50u);
	std::ranges::sort(heights);
	// The median of the towns of each land of the story is from 27.5 m to 50.2 m
	const float median = heights[heights.size() / 2];
	EXPECT_GE(median, 27.5f);
	EXPECT_LE(median, 50.2f);
	EXPECT_LT(heights.front(), 27.5f);
	EXPECT_GT(heights.back(), 75.0f);
}

TEST(LandgenTowns, TheTownsOfOneLandTakeEachTenthOfTheHeights)
{
	// Flat squares of 40 corners at heights from 6 m to 146 m in steps of 2 m
	FakeLand land;
	for (int x = 0; x < 513; ++x)
	{
		for (int z = 0; z < 513; ++z)
		{
			const int step = (((x / 40) * 29) + ((z / 40) * 11)) % 71;
			land.heights.At(x, z) = (6.0f + (2.0f * static_cast<float>(step))) / 0.67f;
		}
	}
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 256.0f, .z = 256.0f};
	for (uint64_t seed = 1; seed <= 30; ++seed)
	{
		const auto sites =
		    settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, seed, settings);
		if (sites.size() < 10)
		{
			continue;
		}
		// The ten first towns take a tenth each, so they stand in most of the tenths. A town takes a near tenth where the
		// reach has no place of its own tenth.
		std::set<size_t> tenths;
		for (size_t i = 0; i < 10; ++i)
		{
			const float metres = land.heights.At(static_cast<int>(sites[i].x), static_cast<int>(sites[i].z)) * 0.67f;
			const auto above = std::ranges::upper_bound(settings.heightTenths, metres);
			tenths.insert(static_cast<size_t>(above - settings.heightTenths.begin()));
		}
		EXPECT_GE(tenths.size(), 7u) << seed;
		// No town is farther from the towns before it than the farthest town of the story from its nearest town
		for (size_t i = 0; i < sites.size(); ++i)
		{
			float before = Distance(sites[i].x, sites[i].z, first.x, first.z);
			for (size_t j = 0; j < i; ++j)
			{
				before = std::min(before, Distance(sites[i].x, sites[i].z, sites[j].x, sites[j].z));
			}
			EXPECT_LE(before * 10.0f, settings.farthestNearest + 0.01f);
		}
	}
}

TEST(LandgenTowns, AStartFarFromTheGoodGroundStillHasTowns)
{
	// Only the ground east of corner 300 is near enough to the sea. The start is 250 corners away from it.
	FakeLand land;
	for (int x = 0; x < 300; ++x)
	{
		for (int z = 0; z < 513; ++z)
		{
			land.sea.At(x, z) = 60.0f;
		}
	}
	const settlement::SiteSettings settings;
	const settlement::Site first {.x = 50.0f, .z = 256.0f};
	const auto sites = settlement::FindSites(land.heights, HeightCurve {}, land.sea, land.rivers, first, {}, 3, settings);
	ASSERT_GE(sites.size(), 5u);
	// The first town is on the nearest good ground, and the chain goes on from it
	EXPECT_LT(sites.front().x, 310.0f);
	for (const auto& site : sites)
	{
		EXPECT_GE(site.x, 300.0f);
	}
}

namespace
{
/// Whether a building of a ring village stands in the ring: the creche and the houses that stand
bool InRing(const settlement::Placed& placed)
{
	const bool house = std::ranges::find(settlement::k_AllHouses, placed.building) != settlement::k_AllHouses.end();
	return placed.building == Building::Creche || (house && !placed.planned);
}

/// Whether the door of a building of a town points to the middle of the town
bool FacesTheMiddle(const settlement::Town& town, const settlement::Placed& placed)
{
	const float door = (static_cast<float>(placed.rotation) / 1000.0f) + settlement::DoorDirection(town.tribe, placed.building);
	const float distance = Distance(placed.x, placed.z, town.x, town.z);
	const float toX = (town.x - placed.x) / distance;
	const float toZ = (town.z - placed.z) / distance;
	return (std::cos(door) * toX) + (std::sin(door) * toZ) > 0.9999f;
}
} // namespace

TEST(LandgenTowns, ARingVillagePutsItsBuildingsInARingThatFacesTheMiddle)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	for (const auto tribe : {settlement::Tribe::Aztec, settlement::Tribe::Tibetan, settlement::Tribe::Norse})
	{
		for (uint32_t number = 0; number < 40; ++number)
		{
			const auto town =
			    settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, tribe, Clear(), 5, number, settings, mix, nullptr, true);
			EXPECT_TRUE(town.ring);
			std::vector<settlement::Placed> ring;
			std::ranges::copy_if(town.buildings, std::back_inserter(ring), InRing);
			ASSERT_GE(ring.size(), 5u);
			EXPECT_TRUE(std::ranges::none_of(ring, [](const auto& placed) { return placed.building == Building::StoragePit; }));
			// Each building of the ring is at the same distance from the middle, and two buildings next to each other are
			// the distance between two places for buildings apart
			const float radius = Distance(ring.front().x, ring.front().z, town.x, town.z);
			EXPECT_GE(radius, settings.buildingSpacing - 0.01f);
			// The town centre stands outside the ring and faces the middle
			ASSERT_EQ(town.buildings.front().building, Building::TownCentre);
			EXPECT_EQ(std::ranges::count(town.buildings, Building::TownCentre, &settlement::Placed::building), 1);
			EXPECT_NEAR(Distance(town.buildings.front().x, town.buildings.front().z, town.x, town.z),
			            radius + settings.buildingSpacing, 0.01f);
			EXPECT_TRUE(FacesTheMiddle(town, town.buildings.front()));
			// The storage pit stands next to the town centre
			const auto pit = std::ranges::find(town.buildings, Building::StoragePit, &settlement::Placed::building);
			if (pit != town.buildings.end())
			{
				EXPECT_NEAR(Distance(pit->x, pit->z, town.buildings.front().x, town.buildings.front().z),
				            settings.buildingSpacing, 0.01f);
				EXPECT_EQ(pit->rotation, town.buildings.front().rotation);
			}
			for (size_t i = 0; i < ring.size(); ++i)
			{
				const auto& placed = ring[i];
				EXPECT_NEAR(Distance(placed.x, placed.z, town.x, town.z), radius, 0.01f);
				const auto& next = ring[(i + 1) % ring.size()];
				if (i + 1 < ring.size())
				{
					// A small ring keeps the distance from the middle, thus its buildings are farther apart
					const float apart = Distance(placed.x, placed.z, next.x, next.z);
					EXPECT_GE(apart, settings.buildingSpacing - 0.02f);
					if (radius > settings.buildingSpacing + 0.01f)
					{
						EXPECT_NEAR(apart, settings.buildingSpacing, 0.02f);
					}
				}
				// The door of the building points to the middle
				EXPECT_TRUE(FacesTheMiddle(town, placed));
				EXPECT_GE(placed.rotation, 0);
				EXPECT_LE(placed.rotation, 6284);
			}
			// The planned houses, the fields, the workshop, the graveyard and the wonder are outside the ring
			for (const auto& placed : town.buildings)
			{
				if (!InRing(placed))
				{
					EXPECT_GT(Distance(placed.x, placed.z, town.x, town.z), radius + 10.0f);
				}
			}
			for (const auto& field : town.fields)
			{
				EXPECT_GT(Distance(field.x, field.z, town.x, town.z), radius + 10.0f);
			}
		}
	}
}

TEST(LandgenTowns, ARingVillageLeavesThePlacesThatAreNotFreeEmpty)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	// Water covers the half of the land west of the middle of the town
	auto keepClear = Clear();
	for (int x = 0; x < static_cast<int>(k_StartX); ++x)
	{
		for (int z = 0; z < keepClear.side; ++z)
		{
			keepClear.At(x, z) = 1;
		}
	}
	for (uint32_t number = 0; number < 20; ++number)
	{
		const auto town = settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Aztec, keepClear, 2, number,
		                                       settings, mix, nullptr, true);
		ASSERT_FALSE(town.buildings.empty());
		EXPECT_EQ(town.buildings.front().building, Building::TownCentre);
		for (const auto& placed : town.buildings)
		{
			EXPECT_GE(placed.x, (k_StartX * 10.0f) - 5.0f);
		}
	}
}

TEST(LandgenTowns, OnlyTheTownsOfATribeWithAnIdolAreRingVillages)
{
	const settlement::RingSettings settings;
	constexpr uint32_t k_Towns = 6000;
	for (const auto tribe : settlement::k_Tribes)
	{
		uint32_t rings = 0;
		for (uint32_t number = 0; number < k_Towns; ++number)
		{
			rings += settlement::IsRingVillage(tribe, 11, number, settings) ? 1 : 0;
		}
		const float share = static_cast<float>(rings) / static_cast<float>(k_Towns);
		if (tribe == settlement::Tribe::Aztec)
		{
			EXPECT_NEAR(share, 1.0f / 5.0f, 0.02f);
		}
		else if (tribe == settlement::Tribe::Egyptian)
		{
			EXPECT_NEAR(share, 1.0f / 3.0f, 0.02f);
		}
		else if (tribe == settlement::Tribe::Tibetan)
		{
			EXPECT_NEAR(share, 1.0f / 6.0f, 0.02f);
		}
		else
		{
			EXPECT_EQ(rings, 0u);
		}
	}
}

TEST(LandgenTowns, ATownThatIsNotARingVillageDoesNotChange)
{
	const settlement::Settings settings;
	const settlement::TownMix mix;
	for (uint32_t number = 0; number < 30; ++number)
	{
		const auto a =
		    settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Aztec, Clear(), 8, number, settings, mix);
		const auto b = settlement::MakeTown({.x = k_StartX, .z = k_StartZ}, settlement::Tribe::Aztec, Clear(), 8, number,
		                                    settings, mix, nullptr, false);
		EXPECT_FALSE(a.ring);
		ASSERT_EQ(a.buildings.size(), b.buildings.size());
		EXPECT_EQ(a.buildings.front().x, a.x);
		EXPECT_EQ(a.buildings.front().z, a.z);
		for (size_t i = 0; i < a.buildings.size(); ++i)
		{
			EXPECT_EQ(a.buildings[i].x, b.buildings[i].x);
			EXPECT_EQ(a.buildings[i].rotation, b.buildings[i].rotation);
		}
	}
}

TEST(LandgenTowns, TheDoorOfEachHouseComesFromItsModel)
{
	using settlement::Tribe;
	// Most houses have the door on the negative z side. The Norse houses have it on the positive z side. A building
	// without a door faces along the negative z axis.
	EXPECT_NEAR(settlement::DoorDirection(Tribe::Celtic, Building::AbodeA), -std::numbers::pi_v<float> / 2.0f, 0.001f);
	EXPECT_NEAR(settlement::DoorDirection(Tribe::Norse, Building::AbodeA), 1.5348f, 0.001f);
	EXPECT_NEAR(settlement::DoorDirection(Tribe::Tibetan, Building::AbodeF), 2.5840f, 0.001f);
	EXPECT_NEAR(settlement::DoorDirection(Tribe::Aztec, Building::AbodeF),
	            settlement::DoorDirection(Tribe::Aztec, Building::AbodeA), 0.0001f);
	EXPECT_NEAR(settlement::DoorDirection(Tribe::Aztec, Building::TownCentre), -std::numbers::pi_v<float> / 2.0f, 0.001f);
	EXPECT_NEAR(settlement::DoorDirection(Tribe::Greek, Building::Creche), -std::numbers::pi_v<float> / 2.0f, 0.001f);
}
