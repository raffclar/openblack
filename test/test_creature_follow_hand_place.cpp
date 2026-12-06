/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "Creature/CreatureIdleMind.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CreatureMindSystemDetail.h"
#include "ECS/ThingMapPlace.h"
#include "Enums.h"

using namespace openblack;
using namespace openblack::ecs::components;
namespace mind_detail = openblack::ecs::systems::mind_detail;

namespace
{

/// A creature of the first player that stands at a point and follows the hand
entt::entity FollowingCreature(ecs::Registry& registry, glm::vec3 at, glm::vec3 hand)
{
	const auto creature = registry.Create();
	registry.Assign<Transform>(creature, at, glm::mat3(1.0f), glm::vec3(1.0f));
	auto& body = registry.Assign<Creature>(creature);
	body.owner = PlayerNames::PLAYER_ONE;
	registry.Assign<CreatureLocomotion>(creature);
	auto& mind = registry.Assign<CreatureMindState>(creature);
	creature_mind::Step step;
	step.kind = creature_mind::Step::Kind::FollowHand;
	mind.idle.agenda.push_back(step);
	mind.playerInterest.lastHand = hand;
	return creature;
}

} // namespace

// A creature that follows the hand measures the distance to the hand from the map position of its last turn. Its walk
// since then does not move this place.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureFollowHandPlace, TheDistanceToTheHandStartsAtTheMapPositionOfTheLastTurn)
{
	ecs::Registry registry;
	const auto creature = FollowingCreature(registry, {100.0f, 0.0f, 100.0f}, {100.0f, 0.0f, 110.0f});
	ASSERT_TRUE(ecs::thing_map_place::TakeFromBody(registry, creature, false));
	// The walk takes the body thirty metres along +x
	auto& at = registry.Get<Transform>(creature).position;
	const glm::vec2 from {at.x, at.z};
	at = {130.0f, 0.0f, 100.0f};
	ecs::thing_map_place::FollowWalk(registry, creature, from);

	const auto view = mind_detail::FollowHandViewOf(registry, creature, registry.Get<const CreatureMindState>(creature), false);
	ASSERT_TRUE(view.has_value());
	ASSERT_TRUE(view->hasPlayer);
	// Ten metres from the map position of the turn, not about thirty-two metres from the body
	EXPECT_NEAR(view->distance, 10.0f, 0.01f);
}
