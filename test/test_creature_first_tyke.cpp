/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{

class CreatureFirstTyke: public ::testing::Test
{
protected:
	void SetUp() override { Locator::entitiesRegistry::emplace<Registry>(); }
	void TearDown() override { Locator::entitiesRegistry::reset(); }

	static entt::entity MakeCreature()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<Creature>(creature);
		return creature;
	}

	CreatureMindSystem _minds;
};

TEST_F(CreatureFirstTyke, TheFirstTykeIsTheTykeOfTheFirstLink)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto master = MakeCreature();
	const auto other = MakeCreature();
	const auto lowNumber = MakeCreature();
	const auto highNumber = MakeCreature();
	const CreatureMindSystemInterface& minds = _minds;
	EXPECT_FALSE(minds.FirstTyke(master).has_value());

	// The tyke with the higher entity number has the earlier link. The link of another master does not count.
	registry.Assign<TykeMaster>(highNumber, TykeMaster {.master = master, .order = 1});
	registry.Assign<TykeMaster>(lowNumber, TykeMaster {.master = master, .order = 4});
	registry.Assign<TykeMaster>(other, TykeMaster {.master = lowNumber, .order = 0});
	EXPECT_EQ(minds.FirstTyke(master), highNumber);
	EXPECT_EQ(minds.FirstTyke(lowNumber), other);
	EXPECT_FALSE(minds.FirstTyke(highNumber).has_value());
}

} // namespace
