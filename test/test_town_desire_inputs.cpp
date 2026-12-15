/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// What the desires of a town read of the world, from a small world to the inputs of the rules

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <memory>
#include <optional>

#include <gtest/gtest.h>

#include "ECS/Components/Abode.h"
#include "ECS/Components/Alignment.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownAggression.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Villager.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/AlignmentSystem.h"
#include "ECS/Systems/Implementations/TownDesireSystem.h"
#include "ECS/TemporaryStoreRules.h"
#include "ECS/TownDesire.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using openblack::ecs::systems::TownDesireSystem;

namespace
{
constexpr uint32_t k_TownId = 4;
constexpr auto k_Tribe = Tribe::NORSE;

/// A town of the first player, with one man and places for children
class TownDesireInputs: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto& registry = Locator::entitiesRegistry::emplace<Registry>();
		_info = std::make_unique<InfoConstants>();
		auto& house = _info->abode.at(0);
		house.tribeType = k_Tribe;
		house.abodeNumber = AbodeNumber::A;
		house.abodeType = AbodeType::LivingQuarters;
		house.maxVillagersInAbode = 3;
		house.maxChildrenInAbode = 2;
		_info->villager.at(0).foodReqiredForDinner = 100;
		_info->town.foodWantedMultiplier = 10.0f;
		_info->town.minimumWoodForDesire = 1000.0f;
		_info->town.maximumWoodForDesire = 2000.0f;
		_info->town.numOfBuildingsForDesiredWood = 10.0f;
		for (auto& desire : _info->townDesire)
		{
			desire.tribeMultiplier.fill(1.0f);
		}
		Locator::infoConstants::emplace(*_info);
		Locator::alignmentSystem::emplace<systems::AlignmentSystem>();
		_player = AddPlayer(PlayerNames::PLAYER_ONE, 0.0f);
		AddPlayer(PlayerNames::PLAYER_TWO, 0.25f);
		AddPlayer(PlayerNames::NEUTRAL, 0.0f);

		_town = registry.Create();
		registry.Assign<Town>(_town, Town {.id = k_TownId, .owner = PlayerNames::PLAYER_ONE});
		registry.Assign<Tribe>(_town, k_Tribe);
		registry.Assign<TownStats>(_town);
		registry.Assign<TownDesire>(_town);

		const auto villager = registry.Create();
		auto& person = registry.Assign<Villager>(villager);
		person.lifeStage = Villager::LifeStage::Adult;
		person.town = _town;
		person.kind = static_cast<VillagerInfo>(0);
		registry.TownMembersChanged(villager);
		AddBuilding(AbodeNumber::A);
	}
	void TearDown() override
	{
		Locator::alignmentSystem::reset();
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	static Registry& Entities() { return Locator::entitiesRegistry::value(); }

	static entt::entity AddPlayer(PlayerNames name, float alignment)
	{
		auto& registry = Entities();
		const auto player = registry.Create();
		registry.Assign<Player>(player).name = name;
		registry.Assign<Alignment>(player).value = alignment;
		return player;
	}

	entt::entity AddBuilding(AbodeNumber number, float built = 1.0f, uint32_t food = 0, uint32_t wood = 0)
	{
		auto& registry = Entities();
		const auto building = registry.Create();
		registry.Assign<Abode>(building, Abode {.type = number, .townId = k_TownId, .foodAmount = food, .woodAmount = wood});
		if (built < 1.0f)
		{
			registry.Assign<BuildProgress>(building).built = built;
		}
		if (number == AbodeNumber::StoragePit)
		{
			registry.Assign<StoragePit>(building);
		}
		auto& abodes = registry.Get<Town>(_town).abodes;
		abodes.insert(abodes.begin(), building);
		registry.TownMembersChanged();
		return building;
	}

	entt::entity AddPile(ResourceType type, uint32_t amount)
	{
		auto& registry = Entities();
		const auto pile = registry.Create();
		registry.Assign<Pot>(pile, Pot {.amount = amount, .maxAmount = 5000, .type = temporary_store::PileOf(type)});
		registry.Get<Town>(_town).temporaryStores.at(*temporary_store::SlotOf(type)) = pile;
		return pile;
	}

	[[nodiscard]] town_desire::DesireInputs Gather() const
	{
		return TownDesireSystem::GatherInputs(_town, Entities().Get<const Town>(_town), k_Tribe);
	}

	[[nodiscard]] float DesireForChildren(float alignment) const
	{
		Entities().Get<Alignment>(_player).value = alignment;
		return TownDesireSystem().RecomputeDesire(_town, TownDesireInfo::ForChildren);
	}

	std::unique_ptr<InfoConstants> _info;
	entt::entity _player {entt::null};
	entt::entity _town {entt::null};
};
} // namespace

// The alignment is that of the player of the town now, without the change that waits
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownDesireInputs, TheAlignmentIsThatOfThePlayerOfTheTown)
{
	auto& alignment = Entities().Get<Alignment>(_player);
	alignment.value = -0.75f;
	alignment.pending = 0.5f;
	EXPECT_EQ(Gather().alignment, -0.75f);
	Entities().Get<Town>(_town).owner = PlayerNames::PLAYER_TWO;
	EXPECT_EQ(Gather().alignment, 0.25f);
	Entities().Get<Town>(_town).owner = PlayerNames::NEUTRAL;
	EXPECT_EQ(Gather().alignment, 0.0f);
	EXPECT_TRUE(Gather().hasPlayer);
}

// The same town wants children half as much with a fully evil god, and half as much again with a fully good god
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownDesireInputs, TheWishForChildrenFollowsTheAlignmentOfThePlayer)
{
	const float neutral = DesireForChildren(0.0f);
	ASSERT_GT(neutral, 0.0f);
	EXPECT_FLOAT_EQ(DesireForChildren(-1.0f), neutral * 0.5f);
	EXPECT_FLOAT_EQ(DesireForChildren(1.0f), neutral * 1.5f);
	// The cube of a half is an eighth, and half of that counts
	EXPECT_FLOAT_EQ(DesireForChildren(0.5f), neutral * 1.0625f);
}

// A town with no main storage pit counts the food and the wood of its temporary piles
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownDesireInputs, ATownWithNoPitCountsItsTemporaryPiles)
{
	EXPECT_FALSE(Gather().potFood.has_value());
	EXPECT_FALSE(Gather().potWood.has_value());
	EXPECT_FLOAT_EQ(TownDesireSystem().FoodShortage(_town), 1.0f);

	const auto food = AddPile(ResourceType::Food, 250);
	AddPile(ResourceType::Wood, 700);
	const auto in = Gather();
	EXPECT_FALSE(in.storageFood.has_value());
	EXPECT_FALSE(in.storageWood.has_value());
	EXPECT_EQ(in.potFood, std::optional(250u));
	EXPECT_EQ(in.potWood, std::optional(700u));
	EXPECT_EQ(town_desire::FoodHeld(in), 250u);
	// The town wants 1000 food for its one man
	EXPECT_NEAR(TownDesireSystem().FoodShortage(_town), 0.75f, 1e-5f);

	// A pile that went holds nothing
	Entities().Destroy(food);
	EXPECT_FALSE(Gather().potFood.has_value());
	EXPECT_EQ(Gather().potWood, std::optional(700u));
}

// The main storage pit counts in place of the piles, and only the main pit. A pit that is not built yet does not count.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownDesireInputs, OnlyTheMainStoragePitCounts)
{
	AddPile(ResourceType::Food, 250);
	AddPile(ResourceType::Wood, 700);
	AddBuilding(AbodeNumber::StoragePit, 0.5f);
	EXPECT_FALSE(Gather().storageFood.has_value());
	EXPECT_EQ(town_desire::FoodHeld(Gather()), 250u);

	const auto main = AddBuilding(AbodeNumber::StoragePit, 1.0f, 400, 600);
	AddBuilding(AbodeNumber::StoragePit, 1.0f, 30, 40);
	Entities().Get<Town>(_town).storagePit = main;
	const auto in = Gather();
	EXPECT_EQ(in.storageFood, std::optional(400u));
	EXPECT_EQ(in.storageWood, std::optional(600u));
	EXPECT_EQ(town_desire::FoodHeld(in), 400u);
}

// The count of the buildings, which raises the wood that a large town wants, has each building from its first day
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownDesireInputs, ABuildingThatIsNotBuiltYetCountsAmongTheBuildings)
{
	EXPECT_EQ(Gather().abodeCount, 1u);
	const auto site = AddBuilding(AbodeNumber::A, 0.0f);
	EXPECT_EQ(Gather().abodeCount, 2u);
	// It gives no places until it is built
	EXPECT_EQ(Gather().stats.adultPlaces, 3u);
	Entities().Destroy(site);
	Entities().TownMembersChanged();
	EXPECT_EQ(Gather().abodeCount, 1u);
}

// The other inputs that come from the town itself
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(TownDesireInputs, TheTownGivesItsPeopleAndItsFears)
{
	auto& registry = Entities();
	auto& town = registry.Get<Town>(_town);
	town.homelessVillagers.push_back(registry.Create());
	town.worshippers.assign({registry.Create(), registry.Create()});
	town.onWayToWorship.assign({registry.Create(), registry.Create(), registry.Create()});
	auto& aggression = registry.Assign<TownAggression>(_town);
	aggression.record.protection = 0.25f;
	aggression.record.mercy = 0.5f;
	const auto in = Gather();
	EXPECT_EQ(in.tribe, k_Tribe);
	EXPECT_EQ(in.homeless, 1u);
	EXPECT_EQ(in.worshipping, 2);
	EXPECT_EQ(in.onWayToWorship, 3);
	EXPECT_EQ(in.protection, 0.25f);
	EXPECT_EQ(in.mercy, 0.5f);
	EXPECT_EQ(in.stats.adults, 1u);
	EXPECT_EQ(in.stats.childPlaces, 2u);
	EXPECT_EQ(in.stats.foodForDinner, 100.0f);
	EXPECT_EQ(in.abodes.size(), 1u);
	EXPECT_EQ(in.populationWhenNeeded.at(0), std::optional(0));
}
