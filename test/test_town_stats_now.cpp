/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The figures of a town's people and buildings as they are now, before the town desire turn counts them again

#include <memory>

#include <gtest/gtest.h>

#include "ECS/Components/Abode.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PlayerStatistics.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/TownStatsNow.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{
constexpr uint32_t k_TownId = 4;
constexpr auto k_Tribe = Tribe::NORSE;
/// The rows of the villager table that the test villagers use
constexpr auto k_ManRow = static_cast<VillagerInfo>(0);
constexpr auto k_WomanRow = static_cast<VillagerInfo>(1);

/// A town with a town desire turn that has not come yet: its statistics component holds nothing
class TownStatsNow: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto& registry = Locator::entitiesRegistry::emplace<Registry>();
		_info = std::make_unique<InfoConstants>();
		// A house of the tribe with places for 3 adults and 2 children
		auto& house = _info->abode.at(0);
		house.tribeType = k_Tribe;
		house.abodeNumber = AbodeNumber::A;
		house.abodeType = AbodeType::LivingQuarters;
		house.maxVillagersInAbode = 3;
		house.maxChildrenInAbode = 2;
		_info->villager.at(static_cast<size_t>(k_ManRow)).foodReqiredForDinner = 4;
		_info->villager.at(static_cast<size_t>(k_WomanRow)).foodReqiredForDinner = 3;
		Locator::infoConstants::emplace(*_info);
		_town = registry.Create();
		registry.Assign<Town>(_town, Town {.id = k_TownId, .owner = PlayerNames::PLAYER_ONE});
		registry.Assign<Tribe>(_town, k_Tribe);
		registry.Assign<TownStats>(_town);
	}
	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	static Registry& Entities() { return Locator::entitiesRegistry::value(); }

	entt::entity AddHouse()
	{
		auto& registry = Entities();
		const auto house = registry.Create();
		registry.Assign<Abode>(house, Abode {.type = AbodeNumber::A, .townId = k_TownId});
		registry.TownMembersChanged();
		return house;
	}

	entt::entity AddVillager(Villager::Sex sex, Villager::LifeStage stage, entt::entity home = entt::null)
	{
		auto& registry = Entities();
		const auto villager = registry.Create();
		auto& person = registry.Assign<Villager>(villager);
		person.sex = sex;
		person.lifeStage = stage;
		person.town = _town;
		person.abode = home;
		person.kind = sex == Villager::Sex::MALE ? k_ManRow : k_WomanRow;
		registry.TownMembersChanged(villager);
		if (home != entt::null)
		{
			registry.Get<Abode>(home).inhabitants.push_back(villager);
		}
		return villager;
	}

	[[nodiscard]] TownStats Now() const { return town_stats::Now(Entities(), _town); }

	std::unique_ptr<InfoConstants> _info;
	entt::entity _town {entt::null};
};
} // namespace

// The room in the homes changes as each villager moves in, with no town turn between
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownStatsNow, TheRoomInTheHomesChangesAsEachVillagerMovesIn)
{
	const auto house = AddHouse();
	EXPECT_EQ(Now().adultRoom, 3);
	EXPECT_EQ(Now().childRoom, 2);
	AddVillager(Villager::Sex::MALE, Villager::LifeStage::Adult, house);
	AddVillager(Villager::Sex::FEMALE, Villager::LifeStage::Child, house);
	EXPECT_EQ(Now().adultRoom, 2);
	EXPECT_EQ(Now().childRoom, 1);
	// The statistics of the last town turn still have no room
	EXPECT_EQ(Entities().Get<const TownStats>(_town).adultRoom, 0);
}

// A home gives its places once it is built, and its places go with it
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownStatsNow, AHomeGivesItsPlacesOnceItIsBuiltAndTakesThemWhenItGoes)
{
	auto& registry = Entities();
	const auto house = AddHouse();
	registry.Assign<BuildProgress>(house).built = 0.5f;
	EXPECT_EQ(Now().adultPlaces, 0u);
	EXPECT_EQ(Now().abodesWithPlaces, 0u);
	registry.Get<BuildProgress>(house).built = 1.0f;
	EXPECT_EQ(Now().adultPlaces, 3u);
	EXPECT_EQ(Now().childPlaces, 2u);
	EXPECT_EQ(Now().abodesWithPlaces, 1u);
	EXPECT_EQ(Now().abodesByNumber.at(static_cast<size_t>(AbodeNumber::A)), 1u);
	registry.Destroy(house);
	registry.TownMembersChanged();
	EXPECT_EQ(Now().adultPlaces, 0u);
	EXPECT_EQ(Now().abodesByNumber.at(static_cast<size_t>(AbodeNumber::A)), 0u);
}

// The men, the women and the food that the town needs for dinner change with each villager that joins or leaves
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownStatsNow, TheMenWomenAndFoodForDinnerCountEachVillagerThatJoinsOrLeaves)
{
	AddVillager(Villager::Sex::MALE, Villager::LifeStage::Adult);
	const auto woman = AddVillager(Villager::Sex::FEMALE, Villager::LifeStage::Adult);
	AddVillager(Villager::Sex::FEMALE, Villager::LifeStage::Child);
	EXPECT_EQ(Now().men, 1u);
	EXPECT_EQ(Now().women, 2u);
	EXPECT_FLOAT_EQ(Now().foodForDinner, 4.0f + 3.0f + 3.0f);
	auto& registry = Entities();
	registry.Get<Villager>(woman).town = entt::null;
	registry.TownMembersChanged(woman);
	EXPECT_EQ(Now().women, 1u);
	EXPECT_FLOAT_EQ(Now().foodForDinner, 4.0f + 3.0f);
}

// A villager that becomes a disciple counts among the disciples of its kind at once
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownStatsNow, AVillagerThatBecomesADiscipleCountsAtOnce)
{
	const auto villager = AddVillager(Villager::Sex::MALE, Villager::LifeStage::Adult);
	const auto builder = static_cast<size_t>(VillagerDisciple::Builder);
	EXPECT_EQ(Now().disciples.at(builder), 0u);
	Entities().Assign<Disciple>(villager).type = VillagerDisciple::Builder;
	EXPECT_EQ(Now().disciples.at(builder), 1u);
}

// The statistics of a player check the men and women of the player's towns now, each turn
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownStatsNow, ThePlayerStatisticsCheckTheMenAndWomenOfTheTownsNow)
{
	auto& registry = Entities();
	const auto player = registry.Create();
	registry.Assign<Player>(player).name = PlayerNames::PLAYER_ONE;
	registry.Assign<PlayerStatistics>(player);
	AddVillager(Villager::Sex::MALE, Villager::LifeStage::Adult);
	AddVillager(Villager::Sex::MALE, Villager::LifeStage::Child);
	AddVillager(Villager::Sex::FEMALE, Villager::LifeStage::Adult);
	player_statistics::ProcessTurn(1);
	const auto& statistics = registry.Get<const PlayerStatistics>(player);
	EXPECT_EQ(statistics.men.highest, 2u);
	EXPECT_EQ(statistics.women.highest, 1u);
	EXPECT_EQ(statistics.population.highest, 3u);
}
