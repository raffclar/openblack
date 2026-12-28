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
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureLocomotionSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{

constexpr glm::vec3 k_Start {50.0f, 0.0f, 50.0f};
constexpr glm::vec3 k_Place {400.0f, 5.0f, 300.0f};
constexpr glm::vec3 k_Look {60.0f, 2.0f, 60.0f};
constexpr glm::vec2 k_Destination {70.0f, 70.0f};

/// A creature that walks and looks at a point when a script moves it
class CreaturePlaceInFight: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<Registry>();
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature, k_Start, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(_creature).lookAt = k_Look;
		registry.Assign<CreatureLocomotion>(_creature).destination = k_Destination;
	}
	void TearDown() override { Locator::entitiesRegistry::reset(); }

	[[nodiscard]] static Registry& Entities() { return Locator::entitiesRegistry::value(); }

	CreatureLocomotionSystem _locomotion;
	entt::entity _creature {entt::null};
};

} // namespace

// In Creature Isle, a script moves a creature in a fight and the creature keeps its walk and its head look
TEST_F(CreaturePlaceInFight, ACreatureInAFightKeepsItsWalkAndLook)
{
	_locomotion.PlaceInFight(_creature, k_Place);
	EXPECT_EQ(Entities().Get<Transform>(_creature).position, k_Place);
	EXPECT_EQ(Entities().Get<CreatureAnimation>(_creature).lookAt, k_Look);
	EXPECT_EQ(Entities().Get<CreatureLocomotion>(_creature).destination, k_Destination);
}

// Any other move of a script stops the walk, and the head looks straight ahead
TEST_F(CreaturePlaceInFight, AMoveOutOfAFightStopsTheWalkAndTheLook)
{
	_locomotion.PlaceWithoutWalking(_creature, k_Place);
	EXPECT_EQ(Entities().Get<Transform>(_creature).position, k_Place);
	EXPECT_FALSE(Entities().Get<CreatureAnimation>(_creature).lookAt.has_value());
	EXPECT_FALSE(Entities().Get<CreatureLocomotion>(_creature).destination.has_value());
}
