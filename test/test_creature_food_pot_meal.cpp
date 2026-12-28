/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureObjectActions.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/CreatureTallies.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "Enums.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1

#include "ECS/Systems/Implementations/CreatureObjectActionSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_object_actions::EditionRulesOf;
using creature_object_actions::Kind;

namespace
{
/// A creature that swallows a poisoned pot with too little food in it
class FoodPotMealTest: public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<Registry>();
		_info = std::make_unique<InfoConstants>();
		_info->pot.at(static_cast<size_t>(PotInfo::FoodPot)).resourceType = ResourceType::Food;
		_info->pot.at(static_cast<size_t>(PotInfo::HandWood)).resourceType = ResourceType::Wood;
		Locator::infoConstants::emplace(*_info);
	}
	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	/// Whether the creature keeps the meal down in the game of the edition
	[[nodiscard]] static bool KeepsDown(edition::Edition edition, PotInfo kind)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		const auto pot = registry.Create();
		registry.Assign<Transform>(pot);
		auto& contents = registry.Assign<Pot>(pot);
		contents.type = kind;
		contents.amount = 1;
		contents.poisoned = true;
		registry.Assign<CreatureObjectAction>(creature, CreatureObjectAction {.kind = Kind::Eat, .eaten = pot});
		CreatureObjectActionSystem hands(EditionRulesOf(edition));
		hands.Cancel(creature);
		const auto* tallies = registry.TryGet<const CreatureTallies>(creature);
		return tallies != nullptr && !tallies->meals.keptDown.empty();
	}

	std::unique_ptr<InfoConstants> _info;
};
} // namespace

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FoodPotMealTest, APotOfFoodNeverComesBackUpInCreatureIsle)
{
	EXPECT_TRUE(KeepsDown(edition::Edition::CreatureIsle, PotInfo::FoodPot));
	EXPECT_FALSE(KeepsDown(edition::Edition::Base, PotInfo::FoodPot));
	// Wood is no food in each game
	EXPECT_FALSE(KeepsDown(edition::Edition::CreatureIsle, PotInfo::HandWood));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FoodPotMealTest, EachPotOfFoodIsTheSameMealInCreatureIsle)
{
	EXPECT_EQ(EditionRulesOf(edition::Edition::CreatureIsle).foodPotMeal, creature_object_actions::k_IsleFoodPotMeal);
	EXPECT_FALSE(EditionRulesOf(edition::Edition::Base).foodPotMeal.has_value());
}
