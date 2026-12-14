/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <array>
#include <numbers>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "ECS/BuildingSiteRules.h"
#include "ECS/VillagerCarry.h"

using namespace openblack;
using namespace openblack::building_site;

namespace
{
/// A random source that answers what it was told, as the game's draws would
FloatRandom FixedFloat(float value)
{
	return [value](float) { return value; };
}
IntRandom FixedInt(uint32_t value)
{
	return [value](uint32_t) { return value; };
}
} // namespace

TEST(BuildingSiteRules, BuildersNeededIsTheMostLessThoseWorking)
{
	EXPECT_EQ(BuildersNeeded({.maxBuilders = 6, .workers = 2, .built = false, .repaired = false, .repairDesire = 0.0f}), 4);
	// More may work at it than it takes
	EXPECT_EQ(BuildersNeeded({.maxBuilders = 6, .workers = 9, .built = false, .repaired = false, .repairDesire = 0.0f}), -3);
	// A built one wants none once whole, or when nobody wants it mended
	EXPECT_EQ(BuildersNeeded({.maxBuilders = 6, .workers = 0, .built = true, .repaired = true, .repairDesire = 1.0f}), 0);
	EXPECT_EQ(BuildersNeeded({.maxBuilders = 6, .workers = 0, .built = true, .repaired = false, .repairDesire = 0.0f}), 0);
	EXPECT_EQ(BuildersNeeded({.maxBuilders = 6, .workers = 1, .built = true, .repaired = false, .repairDesire = 0.5f}), 5);
}

TEST(BuildingSiteRules, DesireForVillagersIsHeldBetweenNoneAndAll)
{
	EXPECT_FLOAT_EQ(DesireForVillagers(3, 6, 0.0f), 0.5f);
	EXPECT_FLOAT_EQ(DesireForVillagers(3, 6, 5.0f), 1.0f);
	EXPECT_FLOAT_EQ(DesireForVillagers(-12, 6, 0.0f), 0.0f);
}

TEST(BuildingSiteRules, WoodValueAndWoodStillNeeded)
{
	EXPECT_FLOAT_EQ(WoodValue(1.0f, 20000, 1.0f), 20000.0f);
	EXPECT_FLOAT_EQ(WoodValue(1.5f, 2000, 2.0f), 1500.0f);
	// A quarter built, with 1000 at the site
	EXPECT_FLOAT_EQ(WoodNeededToBuild(0.25f, 8000.0f, 1000), 5000.0f);
}

namespace
{
/// The drop-off point can make a temporary pile, so a rule that does not need its distance must not ask for it
float FailIfAsked()
{
	ADD_FAILURE() << "The rule asked for the distance to the drop-off point";
	return 0.0f;
}
} // namespace

TEST(BuildingSiteRules, NearTheBuildingAVillagerFetchesOnlyWhenTheSiteHasNoWood)
{
	ShouldFetchInputs in {.woodAtSite = 0,
	                      .woodNeeded = 1000.0f,
	                      .distanceToBuilding = 10.0f,
	                      .distanceToDropOff = FailIfAsked,
	                      .woodHeld = 148,
	                      .maxWoodCarried = 250,
	                      .woodPerBuilderWanted = 50};
	EXPECT_TRUE(ShouldFetchWood(in));
	in.woodAtSite = 1;
	EXPECT_FALSE(ShouldFetchWood(in));
}

TEST(BuildingSiteRules, FarFromTheBuildingAVillagerWeighsTheWays)
{
	const std::array<int16_t, 2> workers {0, 0};
	ShouldFetchInputs in {.woodAtSite = 0,
	                      .workersWood = workers,
	                      .woodNeeded = 1000.0f,
	                      .distanceToBuilding = 100.0f,
	                      .distanceToDropOff = [] { return 10.0f; },
	                      .woodHeld = 0,
	                      .maxWoodCarried = 250,
	                      .woodPerBuilderWanted = 50};
	// Empty-handed, with nothing at the site and the store nearer: it fetches
	EXPECT_TRUE(ShouldFetchWood(in));
	// Carrying a full load it goes straight to build
	in.woodHeld = 250;
	EXPECT_FALSE(ShouldFetchWood(in));
	// Nothing more wanted than lies there and is carried
	in.woodHeld = 0;
	in.woodAtSite = 1000;
	EXPECT_FALSE(ShouldFetchWood(in));
}

// With enough wood at the site and in the hands of its builders, the rule does not find the drop-off point
TEST(BuildingSiteRules, AStockedSiteDoesNotAskForTheDropOffPoint)
{
	const std::array<int16_t, 1> workers {500};
	const ShouldFetchInputs in {.woodAtSite = 500,
	                            .workersWood = workers,
	                            .woodNeeded = 1000.0f,
	                            .distanceToBuilding = 100.0f,
	                            .distanceToDropOff = FailIfAsked,
	                            .woodHeld = 0,
	                            .maxWoodCarried = 250,
	                            .woodPerBuilderWanted = 50};
	EXPECT_FALSE(ShouldFetchWood(in));
}

TEST(BuildingSiteRules, AStrokeUsesMoreWoodOnEvilLand)
{
	EXPECT_EQ(WoodPerStroke(50.0f, 1.0f), 50);
	EXPECT_EQ(WoodPerStroke(50.0f, 0.0f), 50);
	EXPECT_EQ(WoodPerStroke(50.0f, -0.5f), 55);
	EXPECT_EQ(WoodPerStroke(50.0f, -1.0f), 60);
	EXPECT_EQ(WoodPerStroke(40.0f, -1.0f), 48);
}

TEST(BuildingSiteRules, PlaceAtWrapsTheAngleRound)
{
	EXPECT_EQ(PlaceAt(0.0f), 0u);
	EXPECT_EQ(PlaceAt(3.1415927f), 64u);
	EXPECT_EQ(PlaceAt(-3.1415927f), 64u);
	EXPECT_EQ(PlaceAt(6.2831855f + 0.1f), PlaceAt(0.1f));
	// Beyond three turns forward it is half a turn's place, and backward the first
	EXPECT_EQ(PlaceAt(30.0f), 64u);
	EXPECT_EQ(PlaceAt(-30.0f), 0u);
}

TEST(BuildingSiteRules, NextPlaceStepsRoundOneWayOrTheOther)
{
	// A building 10 m across has about 2 places in 2 m of its outline
	const float radius = 10.0f;
	const float perOutline = 2.0f / (radius * 6.2831855f * 0.0078125f);
	const auto step = static_cast<uint32_t>(perOutline);
	EXPECT_EQ(NextPlace(10, radius, FixedFloat(0.0f), FixedInt(1)), 10 + step);
	EXPECT_EQ(NextPlace(10, radius, FixedFloat(0.0f), FixedInt(0)), 10 - step);
	// Round past either end
	EXPECT_EQ(NextPlace(127, radius, FixedFloat(0.0f), FixedInt(1)), step - 1);
	EXPECT_EQ(NextPlace(0, radius, FixedFloat(0.0f), FixedInt(0)), 128 - step);
}

TEST(BuildingSiteRules, FirstPlaceIsWithinAnEighthTurnOfTheBuilder)
{
	EXPECT_FLOAT_EQ(FirstPlaceAngle(1.0f, FixedFloat(0.0f)), 1.0f - 0.78539819f);
	EXPECT_FLOAT_EQ(FirstPlaceAngle(1.0f, FixedFloat(1.5707964f)), 1.0f + 0.78539819f);
}

TEST(BuildingSiteRules, OutlinePlacesFollowTheFootOfASquare)
{
	// A square 10 m a side about the origin, its walls rising from the ground; a roof triangle up high doesn't count
	std::vector<Triangle> triangles;
	const std::array<glm::vec3, 4> corners {glm::vec3(-5, 0, -5), glm::vec3(5, 0, -5), glm::vec3(5, 0, 5), glm::vec3(-5, 0, 5)};
	for (size_t i = 0; i < corners.size(); ++i)
	{
		const auto a = corners.at(i);
		const auto b = corners.at((i + 1) % corners.size());
		triangles.push_back({{a, b, b + glm::vec3(0, 10, 0)}});
	}
	triangles.push_back({{glm::vec3(-5, 10, -5), glm::vec3(5, 10, -5), glm::vec3(0, 12, 0)}});
	const auto places = OutlinePlaces(triangles, glm::mat4(1.0f), glm::vec3(0.0f), 20.0f);
	// Straight along +x the wall is 5 m out, and the place a metre beyond it
	EXPECT_NEAR(places.at(0).x, 6.0f, 1e-4f);
	EXPECT_NEAR(places.at(0).z, 0.0f, 1e-4f);
	// A sixteenth of a turn round the wall is crossed off the axis, and the place is put a metre farther along the way
	const float z = 5.0f * std::tan(8.0f * 0.049087387f);
	const float out = std::sqrt(25.0f + z * z);
	EXPECT_NEAR(places.at(8).x, 5.0f * (out + 1.0f) / out, 1e-3f);
	EXPECT_NEAR(places.at(8).z, z * (out + 1.0f) / out, 1e-3f);
}

TEST(BuildingSiteRules, OutlinePlacesWithNoFootStayAtTheBuilding)
{
	const std::vector<Triangle> triangles {{{glm::vec3(-5, 3, -5), glm::vec3(5, 3, -5), glm::vec3(0, 4, 0)}}};
	const auto model = glm::mat4(1.0f);
	const auto places = OutlinePlaces(triangles, model, glm::vec3(0.0f, 0.0f, 2.0f), 20.0f);
	// The building's place, put a metre out from the box's middle
	EXPECT_NEAR(places.at(5).z, -1.0f, 1e-5f);
	EXPECT_NEAR(places.at(5).x, 0.0f, 1e-5f);
}

TEST(BuildingSiteRules, TemplePilesAreASeventhOfATurnApart)
{
	EXPECT_FLOAT_EQ(TemplePileAngle(0.0f, 0), -1.1423974f);
	EXPECT_FLOAT_EQ(TemplePileAngle(0.5f, 2), 0.5f + 2.0f * 0.89759791f - 1.1423974f);
}

TEST(BuildingSiteRules, BestSiteWeighsDistanceByDesire)
{
	const std::array<SiteCandidate, 3> sites {
	    SiteCandidate {.wantsBuilders = true, .distanceToEdge = 100.0f, .desireForVillagers = 1.0f},
	    SiteCandidate {.wantsBuilders = true, .distanceToEdge = 50.0f, .desireForVillagers = 1.0f},
	    SiteCandidate {.wantsBuilders = false, .distanceToEdge = 1.0f, .desireForVillagers = 0.0f},
	};
	EXPECT_EQ(BestSite(sites, false), 1u);
	// A builder disciple takes even the one that wants nobody
	EXPECT_EQ(BestSite(sites, true), 2u);
	EXPECT_FALSE(BestSite(std::span(sites).last(1), false).has_value());
}

TEST(BuildingSiteRules, TheWayOutFromABuildingIsAddedInWholeMapUnits)
{
	// Ten metres along the x axis is 65536 whole units from the building. The altitude of the building stays.
	const map_coords::MapCoords building {.x = 1000000, .z = 2000000, .altitude = 1.5f};
	const map_coords::MapCoords place {.x = 6000000, .z = 2000000, .altitude = 7.0f};
	const auto out = OutFrom(building, place, 10.0f);
	EXPECT_EQ(out.x, 1065536);
	EXPECT_EQ(out.z, 2000000);
	EXPECT_FLOAT_EQ(out.altitude, 1.5f);
	// Towards a place behind it, the step goes the other way
	const map_coords::MapCoords behind {.x = 1000000, .z = 100, .altitude = 0.0f};
	const auto back = OutFrom(building, behind, 10.0f);
	EXPECT_EQ(back.x, 1000000);
	EXPECT_EQ(back.z, 2000000 - 65536);
}

TEST(BuildingSiteRules, ABuildersPlaceIsAGoalInWholeMapUnitsAtNoAltitude)
{
	// The metres change to map units and the fraction goes: 1.5 metres is 9830.4 units
	const auto goal = PlaceGoal({1.5f, 4.0f, 2.0f});
	EXPECT_EQ(goal.x, 9830);
	EXPECT_EQ(goal.z, 13107);
	EXPECT_FLOAT_EQ(goal.altitude, 0.0f);
}

TEST(BuildingSiteRules, ATemplePileIsTheNearestByWholeMapDistanceAndTheFirstOfEqualsStays)
{
	// An empty slot does not count, and the first of two equal distances stays
	const std::array<std::optional<int32_t>, 6> piles {std::nullopt, 900, 400, 400, std::nullopt, 401};
	EXPECT_EQ(NearestPile(piles), std::optional<size_t>(2));
	// With no pile there is no nearest
	const std::array<std::optional<int32_t>, 2> none {std::nullopt, std::nullopt};
	EXPECT_FALSE(NearestPile(none).has_value());
	// The nearest so far is kept as a float: past 2^24 map units, a whole distance one less is not strictly less
	const std::array<std::optional<int32_t>, 2> far {16777217, 16777216};
	EXPECT_EQ(NearestPile(far), std::optional<size_t>(0));
	// A distance that is less than the float of the kept distance replaces it
	const std::array<std::optional<int32_t>, 2> farther {16777219, 16777218};
	EXPECT_EQ(NearestPile(farther), std::optional<size_t>(1));
}

TEST(BuildingSiteRules, ForABuildingTheStoreCountsOnlyWhenItHasMoreThanTheRoom)
{
	WoodSourceInputs in {.forBuilding = true,
	                     .distanceToStore = 100.0f,
	                     .storeWood = 30000,
	                     .room = 102,
	                     .maxWoodCarried = 250,
	                     .distanceToForest = std::nullopt,
	                     .forestHasBigForest = false,
	                     .maxDistance = 250.0f};
	EXPECT_EQ(DecideWoodSource(in), WoodSource::Store);
	in.storeWood = 50;
	EXPECT_EQ(DecideWoodSource(in), WoodSource::None);
	// A forest beside it counts half, which beats a far store
	in.storeWood = 30000;
	in.distanceToStore = 200.0f;
	in.distanceToForest = 0.0f;
	EXPECT_EQ(DecideWoodSource(in), WoodSource::Forest);
	in.forestHasBigForest = true;
	EXPECT_EQ(DecideWoodSource(in), WoodSource::BigForest);
}

TEST(VillagerCarry, PickingUpAndPuttingDown)
{
	ecs::components::Villager villager {};
	EXPECT_EQ(ecs::villager_carry::PickUp(villager, ResourceType::Wood, 148, 6), 148);
	EXPECT_EQ(villager.woodHeld, 148);
	// Only four logs
	EXPECT_EQ(villager.woodGraphic, 2);
	ecs::villager_carry::PickUp(villager, ResourceType::Food, 148, 0);
	EXPECT_EQ(villager.foodHeld, 148);
	EXPECT_EQ(ecs::villager_carry::Room(villager, ResourceType::Wood, 150, 250), 102);
	EXPECT_EQ(ecs::villager_carry::HeldResource(villager), ResourceType::Wood);
	// Putting down none, or more than it has, puts down all
	EXPECT_EQ(ecs::villager_carry::PutDown(villager, ResourceType::Wood, 0), 148);
	EXPECT_EQ(villager.woodHeld, 0);
	// The log stays with the villager until the next wood that it picks up
	EXPECT_EQ(villager.woodGraphic, 2);
	EXPECT_EQ(ecs::villager_carry::PutDown(villager, ResourceType::Food, 500), 148);
	EXPECT_EQ(ecs::villager_carry::PutDown(villager, ResourceType::Food, 0), 0);
	EXPECT_EQ(ecs::villager_carry::HeldResource(villager), ResourceType::None);
}

TEST(VillagerCarry, TheStoreIsTheStoragePitOfTheTownElseTheHome)
{
	const auto pit = static_cast<entt::entity>(4);
	const auto home = static_cast<entt::entity>(9);
	EXPECT_EQ(ecs::villager_carry::StoreOf(pit, home), pit);
	EXPECT_EQ(ecs::villager_carry::StoreOf(pit, entt::null), pit);
	// A town with no storage pit, or no town, gives the home
	EXPECT_EQ(ecs::villager_carry::StoreOf(std::nullopt, home), home);
	EXPECT_EQ(ecs::villager_carry::StoreOf(std::nullopt, entt::null), std::nullopt);
}

TEST(BuildingSiteRules, AFinishedTemplesEmptyPilesGoAndThoseWithWoodCallTheVillagers)
{
	EXPECT_EQ(WhenSiteCloses(0, false), LeftoverPile::Remove);
	EXPECT_EQ(WhenSiteCloses(1, false), LeftoverPile::CallForWood);
	EXPECT_EQ(WhenSiteCloses(600, false), LeftoverPile::CallForWood);
}

TEST(BuildingSiteRules, AFinishedWorkshopKeepsTheWoodOfItsSiteOnItsOwnPile)
{
	EXPECT_EQ(WhenSiteCloses(0, true), LeftoverPile::Keep);
	EXPECT_EQ(WhenSiteCloses(1200, true), LeftoverPile::Keep);
}

TEST(BuildingSiteRules, ATownNeverCountsTheWoodAtTheSiteOfAWorkshop)
{
	EXPECT_EQ(WoodAtSitesAfter(10.0f, SiteWoodKind::Workshop, 500, 0), 10.0f);
	EXPECT_EQ(WoodAtSitesAfter(10.0f, SiteWoodKind::Workshop, 0, 300), 10.0f);
}

TEST(BuildingSiteRules, ATownCountsTheWoodAtItsSitesButNeverTakesOffATemplesWood)
{
	EXPECT_EQ(WoodAtSitesAfter(10.0f, SiteWoodKind::Other, 5, 0), 15.0f);
	EXPECT_EQ(WoodAtSitesAfter(15.0f, SiteWoodKind::Other, 0, 3), 12.0f);
	EXPECT_EQ(WoodAtSitesAfter(10.0f, SiteWoodKind::Temple, 5, 0), 15.0f);
	EXPECT_EQ(WoodAtSitesAfter(15.0f, SiteWoodKind::Temple, 0, 3), 15.0f);
	EXPECT_EQ(WoodAtSitesAfter(10.0f, SiteWoodKind::WorshipSite, 5, 3), 10.0f);
	// The running count over a house built from a pile filled twice and emptied
	float counted = 0.0f;
	counted = WoodAtSitesAfter(counted, SiteWoodKind::Other, 40, 0);
	counted = WoodAtSitesAfter(counted, SiteWoodKind::Other, 0, 25);
	counted = WoodAtSitesAfter(counted, SiteWoodKind::Other, 30, 0);
	counted = WoodAtSitesAfter(counted, SiteWoodKind::Other, 0, 45);
	EXPECT_EQ(counted, 0.0f);
}

TEST(BuildingSiteRules, ATownRemovesASiteWhoseBuildingHasGoneOrStandsWhole)
{
	EXPECT_TRUE(HasNoUse(false, false, false));
	EXPECT_TRUE(HasNoUse(true, true, true));
	// A building going up, or built but still short of its full life, keeps its site
	EXPECT_FALSE(HasNoUse(true, false, true));
	EXPECT_FALSE(HasNoUse(true, false, false));
	EXPECT_FALSE(HasNoUse(true, true, false));
}

TEST(BuildingSiteRules, AStandardSitesPileLiesBeyondTheBuildingAwayFromItsDoor)
{
	const glm::vec2 building {100.0f, 200.0f};
	const glm::vec2 door {97.0f, 196.0f}; // five metres off
	const auto buildingPlace = map_coords::FromMetres(building);
	const auto doorPlace = map_coords::FromMetres(door);
	constexpr float k_Eighth = std::numbers::pi_v<float> / 4.0f;
	// The map's distance and the game's angles are a little coarse
	constexpr float k_MapLeeway = 0.02f;
	const auto metres = [](const PilePlace& pile) { return map_coords::ToMetres(pile.position); };

	// A draw of a sixteenth of a turn cancels the turn: straight on from the door through the building
	const auto straight = StandardPilePlace(buildingPlace, doorPlace, FixedFloat(k_Eighth / 2.0f));
	const glm::vec2 out = metres(straight) - building;
	EXPECT_NEAR(glm::length(out), 9.0f, k_MapLeeway);
	const glm::vec2 away = glm::normalize(building - door);
	EXPECT_NEAR(glm::dot(glm::normalize(out), away), 1.0f, 1e-4f);

	// The point is laid out along a game angle (2048 to a turn), so it is only that close.
	// The extreme draws turn it an eighth of a turn's half either way, at the same distance, and it always faces back
	const auto left = StandardPilePlace(buildingPlace, doorPlace, FixedFloat(0.0f));
	const auto right = StandardPilePlace(buildingPlace, doorPlace, FixedFloat(k_Eighth));
	for (const auto& pile : {left, right})
	{
		const glm::vec2 offset = metres(pile) - building;
		EXPECT_NEAR(glm::length(offset), 9.0f, k_MapLeeway);
		EXPECT_NEAR(glm::dot(glm::normalize(offset), away), std::cos(k_Eighth / 2.0f), 5e-3f);
	}
	const glm::vec2 l = metres(left) - building;
	const glm::vec2 r = metres(right) - building;
	const float leftSide = away.x * l.y - away.y * l.x;
	const float rightSide = away.x * r.y - away.y * r.x;
	EXPECT_LT(leftSide * rightSide, 0.0f);
	EXPECT_NEAR(left.yAngle - straight.yAngle, k_Eighth / 2.0f, 1e-5f);
	EXPECT_NEAR(straight.yAngle - right.yAngle, k_Eighth / 2.0f, 1e-5f);
}

TEST(BuildingSiteRules, TheTownListsItsNewestSiteFirst)
{
	EXPECT_TRUE(NewestFirst({}).empty());
	// A higher number is a newer site; sites with the same number keep their order
	const std::array<uint32_t, 5> numbers {2, 7, 4, 7, 1};
	EXPECT_EQ(NewestFirst(numbers), (std::vector<size_t> {1, 3, 2, 0, 4}));
}

TEST(BuildingSiteRules, TheRepairSiteWantedMostIsChosen)
{
	EXPECT_EQ(BestRepairSite({}), std::nullopt);
	// Sites put up for new buildings are never chosen, however much they're wanted
	const std::array<RepairCandidate, 4> sites {
	    RepairCandidate {.repair = false, .desireToBeRepaired = 5.0f},
	    RepairCandidate {.repair = true, .desireToBeRepaired = 0.25f},
	    RepairCandidate {.repair = true, .desireToBeRepaired = 0.75f},
	    RepairCandidate {.repair = true, .desireToBeRepaired = 0.75f},
	};
	// The earlier one on a tie
	EXPECT_EQ(BestRepairSite(sites), 2u);
	// One not wanted at all is never chosen
	const std::array<RepairCandidate, 2> unwanted {
	    RepairCandidate {.repair = true, .desireToBeRepaired = 0.0f},
	    RepairCandidate {.repair = true, .desireToBeRepaired = -1.0f},
	};
	EXPECT_EQ(BestRepairSite(unwanted), std::nullopt);
}

namespace
{
/// A villager's states as the pairing rules see them: what it does now and what it works towards, each state either
/// building work or not, and either something to work towards (final) or a state passed through on the way
struct FakeState
{
	bool building;
	bool final;
};
constexpr FakeState k_Deciding {.building = false, .final = true};
constexpr FakeState k_Walking {.building = false, .final = false};
constexpr FakeState k_Pausing {.building = false, .final = false};
constexpr FakeState k_Arriving {.building = true, .final = true};
constexpr FakeState k_Building {.building = true, .final = true};
constexpr FakeState k_FetchingWood {.building = true, .final = true};
constexpr FakeState k_Sleeping {.building = false, .final = true};

/// Counts a site's workers over one villager's changes of state, leaving and joining by the rules
struct FakeBuilder
{
	FakeState top = k_Deciding;
	FakeState towards = k_Deciding;
	int32_t workers = 0;

	[[nodiscard]] FakeState WorkingTowards() const { return top.final ? top : towards; }

	void Leave(FakeState next)
	{
		if (WorkingTowards().building && LeavesWorkers(next.building, next.final))
		{
			--workers;
		}
	}

	void Join(FakeState previous, FakeState next)
	{
		if (next.building && JoinsWorkers(previous.building))
		{
			++workers;
		}
	}

	/// Goes straight into a state
	void Set(FakeState next)
	{
		Leave(next);
		const auto previous = WorkingTowards();
		Join(previous, next);
		top = next;
	}

	/// Passes through one state on its way to another
	void SetVia(FakeState current, FakeState destination)
	{
		Leave(destination);
		const auto previous = WorkingTowards();
		Join(previous, current);
		top = current;
		Join(previous, destination);
		towards = destination;
	}
};
} // namespace

TEST(BuildingSiteRules, AWorkerIsCountedOnceWhateverBuildingWorkItDoes)
{
	FakeBuilder builder;
	// Walks to the site, arrives, pauses on the way into building, fetches wood, walks back and builds again
	builder.SetVia(k_Walking, k_Arriving);
	EXPECT_EQ(builder.workers, 1);
	builder.Set(builder.towards);
	builder.SetVia(k_Pausing, k_Building);
	builder.Set(builder.towards);
	builder.SetVia(k_Walking, k_FetchingWood);
	builder.Set(builder.towards);
	builder.SetVia(k_Walking, k_Building);
	builder.Set(builder.towards);
	EXPECT_EQ(builder.workers, 1);
	// Walking off with nothing new to work towards keeps it counted
	builder.Set(k_Walking);
	EXPECT_EQ(builder.workers, 1);
	// Going home to sleep lets it go, and only once
	builder.Set(k_Sleeping);
	EXPECT_EQ(builder.workers, 0);
	builder.Set(k_Deciding);
	EXPECT_EQ(builder.workers, 0);
}

TEST(BuildingSiteRules, JoiningAndLeavingWorkers)
{
	EXPECT_TRUE(JoinsWorkers(false));
	EXPECT_FALSE(JoinsWorkers(true));
	EXPECT_TRUE(LeavesWorkers(false, true));
	EXPECT_FALSE(LeavesWorkers(false, false));
	EXPECT_FALSE(LeavesWorkers(true, true));
}

TEST(BuildingSiteRules, EveryThingWithTheFixedMarkKeepsOnePileBeyondIt)
{
	// A feature, flowers, an animated static, a rock, a field, a building of the abodes and an altar: each has the mark
	EXPECT_EQ(PilesOf({.fixedKind = true}), SitePiles::Beyond);
	EXPECT_EQ(PilesOf({.wonder = true, .fixedKind = true}), SitePiles::Wonder);
	// A thing with no mark keeps no pile
	EXPECT_EQ(PilesOf({}), SitePiles::None);
	// The workshop, the worship site and the temple keep their own piles
	EXPECT_EQ(PilesOf({.workshop = true, .fixedKind = true}), SitePiles::Workshop);
	EXPECT_EQ(PilesOf({.worshipSite = true, .fixedKind = true}), SitePiles::WorshipSite);
	EXPECT_EQ(PilesOf({.temple = true, .fixedKind = true}), SitePiles::Temple);
	EXPECT_EQ(PilesOf({.workshop = true}), SitePiles::Workshop);
}

TEST(BuildingSiteRules, AWondersPileIsNineAcrossAndFiftyBack)
{
	const auto still = WonderPilePoint({100.0f, 5.0f, 200.0f}, glm::mat3(1.0f), glm::vec3(1.0f));
	EXPECT_EQ(still.x, 109.0f);
	EXPECT_EQ(still.y, 5.0f);
	EXPECT_EQ(still.z, 150.0f);
	// Turned and sized with the wonder, each sum rounded to a float
	const glm::mat3 turned(glm::vec3(0.6f, 0.0f, -0.8f), glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.8f, 0.0f, 0.6f));
	const auto place = WonderPilePoint({1234.5f, 7.0f, 987.25f}, turned, glm::vec3(1.3f));
	EXPECT_EQ(place.x, 1189.52001953125f);
	EXPECT_EQ(place.y, 7.0f);
	EXPECT_EQ(place.z, 938.8900146484375f);
}

// The pile is the map position of the wonder's point: whole map units from the metres, and the height of the point
// above the land at that map position
TEST(BuildingSiteRules, AWondersPileKeepsTheHeightOfItsPointAboveTheLand)
{
	const auto point = WonderPilePoint({100.0f, 12.0f, 200.0f}, glm::mat3(1.0f), glm::vec3(1.0f));
	const auto place = map_coords::FromWorld(point, [](const map_coords::MapCoords&) { return 9.5f; });
	EXPECT_EQ(place.x, map_coords::ToFixed(109.0f));
	EXPECT_EQ(place.z, map_coords::ToFixed(150.0f));
	EXPECT_EQ(place.altitude, 2.5f);
}

TEST(BuildingSiteRules, ABuilderWithNoWoodAtItsSiteGetsWoodAndOneWithWoodBuildsOn)
{
	EXPECT_EQ(AfterStrokeOf(true, 0), AfterStroke::GetWood);
	EXPECT_EQ(AfterStrokeOf(true, 1), AfterStroke::BuildOn);
	EXPECT_EQ(AfterStrokeOf(false, 0), AfterStroke::Leave);
	EXPECT_EQ(AfterStrokeOf(false, 500), AfterStroke::Leave);
}

// The builders of a football pitch stand on a circle of its reach about the middle of its box, at the land's height.
// The first place is straight down the z axis, and each next place is a 128th of a turn on.
TEST(BuildingSiteRules, APitchPutsItsBuildersOnACircle)
{
	const auto places = CirclePlaces({10.0f, 3.0f, -20.0f}, 30.0f, [](glm::vec2 ground) { return ground.x * 0.5f; });
	EXPECT_FLOAT_EQ(places.front().x, 10.0f);
	EXPECT_FLOAT_EQ(places.front().z, 10.0f);
	EXPECT_FLOAT_EQ(places.front().y, 5.0f);
	// A quarter turn on, the place is at the reach along the x axis
	EXPECT_NEAR(places.at(k_Places / 4).x, 40.0f, 1e-3f);
	EXPECT_NEAR(places.at(k_Places / 4).z, -20.0f, 1e-3f);
	EXPECT_NEAR(places.at(k_Places / 4).y, 20.0f, 1e-3f);
	for (const auto& place : places)
	{
		EXPECT_NEAR(glm::distance(glm::vec2(place.x, place.z), glm::vec2(10.0f, -20.0f)), 30.0f, 1e-3f);
	}
}

// A temple's site takes all resources that come to a point. A workshop's site passes all resources to its workshop. All
// other sites take only wood, and a script's "any" resource gets nothing.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(BuildingSiteRules, OnlyATempleSiteOrAWorkshopSiteTakesMoreThanWood)
{
	for (const auto type : {ResourceType::Food, ResourceType::Wood, ResourceType::Any, ResourceType::None})
	{
		EXPECT_TRUE(SiteTakesIn(SiteWoodKind::Temple, type, true));
		EXPECT_FALSE(SiteTakesIn(SiteWoodKind::Temple, type, false));
		EXPECT_TRUE(SiteTakesIn(SiteWoodKind::Workshop, type, false));
		const bool wood = type == ResourceType::Wood;
		EXPECT_EQ(SiteTakesIn(SiteWoodKind::Other, type, true), wood);
		EXPECT_EQ(SiteTakesIn(SiteWoodKind::WorshipSite, type, false), wood);
	}
}

// A temple's site gives only wood to a hand, and all resources to all other askers. A workshop's site gives food and
// wood. All other sites give only wood, and a script's "any" resource gets nothing.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(BuildingSiteRules, OnlyATempleSiteOrAWorkshopSiteGivesMoreThanWood)
{
	for (const auto type : {ResourceType::Food, ResourceType::Wood, ResourceType::Any, ResourceType::None})
	{
		const bool wood = type == ResourceType::Wood;
		EXPECT_EQ(SiteGivesOut(SiteWoodKind::Temple, type, true), wood);
		EXPECT_TRUE(SiteGivesOut(SiteWoodKind::Temple, type, false));
		EXPECT_EQ(SiteGivesOut(SiteWoodKind::Workshop, type, false), wood || type == ResourceType::Food);
		EXPECT_EQ(SiteGivesOut(SiteWoodKind::Other, type, false), wood);
		EXPECT_EQ(SiteGivesOut(SiteWoodKind::WorshipSite, type, true), wood);
	}
}
