/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <optional>

#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureIdleMind.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CreatureMindSystemDetail.h"
#include "ECS/ThingMapPlace.h"
#include "Enums.h"

using namespace openblack;
using namespace openblack::ecs::components;
namespace mind_detail = openblack::ecs::systems::mind_detail;
using creature_mind::Step;

namespace
{

/// A step that follows the camera for thirty seconds and arrives within five metres
Step FollowCameraStep()
{
	return {.kind = Step::Kind::FollowCamera, .seconds = 30.0f, .movement = {.maxDistance = 5.0f}};
}

/// The mind of a creature that follows the camera, then plays an animation
creature_mind::IdleMind FollowingMind()
{
	creature_mind::IdleMind mind;
	creature_mind::Plan(mind, creature_mind::Activity::Planned,
	                    {FollowCameraStep(), {.kind = Step::Kind::Action, .animation = 55}});
	return mind;
}

/// What the mind senses: the body stands at a point, and the map keeps the creature at another point
creature_mind::Senses SensesWith(glm::vec2 body, glm::vec2 map, glm::vec3 focus)
{
	return {.seconds = 0.1f, .position = body, .mapPosition = map, .cameraFocus = focus};
}

} // namespace

// A creature that follows the camera measures the distance to the point of focus from its map position. The walk of
// its body since its last turn does not count.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureFollowCameraPlace, TheDistanceToTheFocusStartsAtTheMapPosition)
{
	const auto random = [](uint32_t) { return 0u; };
	const glm::vec3 focus {100.0f, 0.0f, 103.0f};

	// The map position is three metres from the point of focus: the step is done
	auto near = FollowingMind();
	const auto nearSenses = SensesWith({130.0f, 100.0f}, {100.0f, 100.0f}, focus);
	static_cast<void>(creature_mind::Think(near, nearSenses, random));
	EXPECT_EQ(near.step, 0u);
	const auto arrived = creature_mind::Think(near, nearSenses, random);
	EXPECT_FALSE(arrived.move.has_value());
	EXPECT_EQ(near.step, 1u);

	// The map position is with the body, thirty metres away: it walks to the point of focus again
	auto far = FollowingMind();
	const auto farSenses = SensesWith({130.0f, 100.0f}, {130.0f, 100.0f}, focus);
	static_cast<void>(creature_mind::Think(far, farSenses, random));
	const auto walk = creature_mind::Think(far, farSenses, random);
	ASSERT_TRUE(walk.move.has_value());
	EXPECT_EQ(walk.move->kind, creature_mind::Movement::Kind::ToPoint);
	EXPECT_EQ(far.step, 0u);
}

// While it walks, the creature finds whether the point of focus is ahead of it from its map position. A point in the
// map cell of its map position is ahead, also when its body walked away from that cell.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(CreatureFollowCameraPlace, TheFocusAheadStartsAtTheMapPositionOfTheLastTurn)
{
	ecs::Registry registry;
	const auto creature = registry.Create();
	registry.Assign<Transform>(creature, glm::vec3 {100.0f, 0.0f, 100.0f}, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Creature>(creature).owner = PlayerNames::PLAYER_ONE;
	registry.Assign<CreatureLocomotion>(creature);
	ASSERT_TRUE(ecs::thing_map_place::TakeFromBody(registry, creature, false));
	// The walk takes the body thirty metres along +x
	auto& at = registry.Get<Transform>(creature).position;
	const glm::vec2 from {at.x, at.z};
	at = {130.0f, 0.0f, 100.0f};
	ecs::thing_map_place::FollowWalk(registry, creature, from);

	auto mind = FollowingMind();
	const auto [focus, ahead] =
	    mind_detail::CameraFocusOf(registry, creature, mind, std::optional(glm::vec3 {105.0f, 0.0f, 105.0f}));
	ASSERT_TRUE(focus.has_value());
	// The point is in the map cell of the map position. From the body it is behind and to the side.
	EXPECT_TRUE(ahead);
	// Without a camera there is no point of focus
	EXPECT_FALSE(mind_detail::CameraFocusOf(registry, creature, mind, std::nullopt).first.has_value());
}
