/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <numbers>

#include <gtest/gtest.h>

#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureLocomotionSystem.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
class CreatureFirstTurn: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::resources::emplace<resources::Resources>();
		Locator::entitiesRegistry::emplace<Registry>();
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, glm::vec3(705.0f, 11.0f, 1128.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureLocomotion>(_creature);
	}

	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::resources::reset();
	}

	entt::entity _creature {entt::null};
};
} // namespace

// A script makes a creature and tells it to face a point to the west before the creature moved. The creature starts
// where it stands and turns a quarter turn, as in the original game.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFirstTurn, ACreatureThatDidNotMoveTurnsToFaceThePoint)
{
	ASSERT_FALSE(Locator::entitiesRegistry::value().Get<const CreatureLocomotion>(_creature).started);

	EXPECT_TRUE(CreatureLocomotionSystem().TurnToFace(_creature, {680.0f, 1128.0f}));

	const auto& self = Locator::entitiesRegistry::value().Get<const CreatureLocomotion>(_creature);
	EXPECT_TRUE(self.started);
	EXPECT_EQ(self.toPosition, glm::vec3(705.0f, 11.0f, 1128.0f));
	EXPECT_NEAR(self.targetHeading.Radians(), -std::numbers::pi_v<float> / 2.0f, 1e-4f);
}
