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
#include <optional>

#include <glm/gtx/euler_angles.hpp>
#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1

#include "Creature/TemplePen.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CreaturePenSystem.h"
#include "ECS/ThingMapPlace.h"

using namespace openblack;
using namespace openblack::temple_pen;
using openblack::ecs::components::BuildProgress;
using openblack::ecs::components::Creature;
using openblack::ecs::components::CreatureLeash;
using openblack::ecs::components::Temple;
using openblack::ecs::components::Transform;
using openblack::ecs::systems::CreaturePenSystem;

namespace
{
/// A point (x, z) turned about the heart as a temple turned by the angle turns its mesh
glm::vec2 Turned(glm::vec2 point, float angle)
{
	const auto turned = glm::mat3(glm::eulerAngleY(-angle)) * glm::vec3(point.x, 0.0f, point.y);
	return {turned.x, turned.z};
}
} // namespace

TEST(TemplePen, ShownAtItsOwnSizeOutOfReach)
{
	EXPECT_EQ(ShownSize(2.0f, 16.5f, true), 2.0f);
	EXPECT_EQ(ShownSize(2.0f, 100.0f, true), 2.0f);
}

TEST(TemplePen, ShownAtItsOwnSizeOutsideTheWalls)
{
	EXPECT_EQ(ShownSize(2.0f, 0.0f, false), 2.0f);
	EXPECT_EQ(ShownSize(2.0f, 15.0f, false), 2.0f);
}

TEST(TemplePen, ShrinksToThePensSizeWithinTheInnerRadius)
{
	EXPECT_EQ(ShownSize(2.0f, 14.0f, true), k_PenSize);
	EXPECT_EQ(ShownSize(2.0f, 3.0f, true), k_PenSize);
	EXPECT_EQ(ShownSize(2.0f, 0.0f, true), k_PenSize);
}

TEST(TemplePen, EasesBetweenTheRadii)
{
	EXPECT_EQ(ShownSize(2.0f, 16.0f, true), 2.0f);
	EXPECT_NEAR(ShownSize(2.0f, 15.0f, true), 1.11f, 1e-6f);
	EXPECT_NEAR(ShownSize(2.0f, 14.5f, true), 0.665f, 1e-6f);
	// A creature smaller than the pen's size grows to it
	EXPECT_EQ(ShownSize(0.1f, 14.0f, true), k_PenSize);
}

TEST(TemplePen, WallsFanOutFromTheHeart)
{
	const glm::vec2 heart(100.0f, 200.0f);
	EXPECT_TRUE(BetweenWalls(heart, 0.0f, heart + glm::vec2(-1.0f, -2.0f)));
	EXPECT_TRUE(BetweenWalls(heart, 0.0f, heart + glm::vec2(-10.0f, -20.0f)));
	EXPECT_FALSE(BetweenWalls(heart, 0.0f, heart + glm::vec2(1.0f, 0.0f)));
	EXPECT_FALSE(BetweenWalls(heart, 0.0f, heart + glm::vec2(0.0f, 1.0f)));
	EXPECT_FALSE(BetweenWalls(heart, 0.0f, heart + glm::vec2(1.0f, 2.0f)));
	// The heart itself is on both walls
	EXPECT_TRUE(BetweenWalls(heart, 0.0f, heart));
}

TEST(TemplePen, WallsTurnWithTheTemple)
{
	const glm::vec2 heart(0.0f, 0.0f);
	for (const float angle : {0.5f, 1.5f, 3.0f, -2.0f})
	{
		EXPECT_TRUE(BetweenWalls(heart, angle, Turned({-1.0f, -2.0f}, angle))) << angle;
		EXPECT_FALSE(BetweenWalls(heart, angle, Turned({1.0f, 0.0f}, angle))) << angle;
	}
}

TEST(TemplePen, MapPlaceTruncatesTowardsZero)
{
	// -4 m is -26214.4 units, kept as -26214
	EXPECT_FLOAT_EQ(MapPlace({-4.0f, 0.0f, 4.0f}).x, -26214.0f * 10.0f / 65536.0f);
	EXPECT_FLOAT_EQ(MapPlace({-4.0f, 0.0f, 4.0f}).y, 26214.0f * 10.0f / 65536.0f);
}

TEST(TemplePen, AScriptHomeIsAMapPlaceOnTheGround)
{
	glm::vec2 asked {0.0f};
	const auto home = ScriptHome({-4.0f, 50.0f, 4.0f}, [&asked](glm::vec2 place) {
		asked = place;
		return 7.5f;
	});
	// The ground height comes from the map place, and the script's height has no effect
	EXPECT_FLOAT_EQ(asked.x, -26214.0f * 10.0f / 65536.0f);
	EXPECT_FLOAT_EQ(asked.y, 26214.0f * 10.0f / 65536.0f);
	EXPECT_FLOAT_EQ(home.x, asked.x);
	EXPECT_FLOAT_EQ(home.y, 7.5f);
	EXPECT_FLOAT_EQ(home.z, asked.y);
}

namespace
{
class CreaturePenSystemTest: public ::testing::Test
{
protected:
	// A pen at whole map units, so that the metres of the home are exact
	static constexpr glm::vec2 k_Pen {-5.0f, -10.0f};
	static constexpr float k_Ground = 3.0f;

	CreaturePenSystemTest()
	    : _system(CreaturePenSystem::World {
	          .penPlace = [](entt::entity) -> std::optional<map_coords::MapCoords> {
		          return map_coords::MapCoords {.x = map_coords::ToFixed(k_Pen.x), .z = map_coords::ToFixed(k_Pen.y)};
	          },
	          .groundAt = [](glm::vec2) { return k_Ground; },
	          .drawnScale = [](CreatureType, float size) { return size * 10.0f; },
	      })
	{
		_temple = _registry.Create();
		const auto temple = _temple;
		_registry.Assign<Transform>(temple, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		_registry.Assign<Temple>(temple, Temple {.owner = PlayerNames::PLAYER_ONE, .yAngle = 0.0f});
		// The temple is the own temple of its player
		_registry.Assign<ecs::components::Player>(_registry.Create(),
		                                          ecs::components::Player {.name = PlayerNames::PLAYER_ONE, .temple = temple});
	}

	entt::entity MakeCreature(PlayerNames owner, glm::vec3 position)
	{
		const auto creature = _registry.Create();
		_registry.Assign<Transform>(creature, position, glm::mat3(1.0f), glm::vec3(1.0f));
		_registry.Assign<Creature>(creature, Creature {.owner = owner, .species = CreatureType::Tiger, .size = 2.0f});
		return creature;
	}

	ecs::Registry _registry;
	CreaturePenSystem _system;
	entt::entity _temple {entt::null};
};
} // namespace

TEST_F(CreaturePenSystemTest, HomeFollowsTheTemplesPen)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {50.0f, 0.0f, 50.0f});
	_system.ProcessTurn(_registry);
	const auto* leash = _registry.TryGet<const CreatureLeash>(creature);
	ASSERT_NE(leash, nullptr);
	ASSERT_TRUE(leash->home.has_value());
	EXPECT_EQ(*leash->home, glm::vec3(k_Pen.x, k_Ground, k_Pen.y));
	// The home keeps the map position of the pen too, for the save
	ASSERT_TRUE(leash->homeOnMap.has_value());
	EXPECT_EQ(leash->homeOnMap->x, -0x8000);
	EXPECT_EQ(leash->homeOnMap->z, -0x10000);
}

TEST_F(CreaturePenSystemTest, ShownAsANewbornInThePen)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {k_Pen.x, 0.0f, k_Pen.y});
	_system.ProcessTurn(_registry);
	const auto& body = _registry.Get<const Creature>(creature);
	ASSERT_TRUE(body.shownSize.has_value());
	EXPECT_EQ(*body.shownSize, k_PenSize);
	EXPECT_EQ(body.size, 2.0f);
	// Whatever goes by how big it looks takes the pen's size; its own size is kept
	EXPECT_EQ(ShownSize(body), k_PenSize);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, k_PenSize * 10.0f);
}

TEST_F(CreaturePenSystemTest, GrowsBackWalkingOut)
{
	// Further out along the line from the heart through the pen, 15 m from it
	const auto out = k_Pen + glm::vec2(-1.0f, -2.0f) * (15.0f / std::sqrt(5.0f));
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {out.x, 0.0f, out.y});
	_system.ProcessTurn(_registry);
	EXPECT_NEAR(ShownSize(_registry.Get<const Creature>(creature)), 1.11f, 0.01f);

	auto& transform = _registry.Get<Transform>(creature);
	transform.position += glm::vec3(-5.0f, 0.0f, -10.0f);
	_system.ProcessTurn(_registry);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
	EXPECT_FLOAT_EQ(transform.scale.x, 20.0f);
}

TEST_F(CreaturePenSystemTest, ABigCreatureIsDrawnNoBiggerThanACreatureCanBe)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {50.0f, 0.0f, 50.0f});
	_registry.Get<Creature>(creature).size = 6.0f;
	_system.ProcessTurn(_registry);
	const auto& body = _registry.Get<const Creature>(creature);
	EXPECT_EQ(body.size, 6.0f);
	EXPECT_EQ(ShownSize(body), 4.0f);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, 40.0f);
}

TEST_F(CreaturePenSystemTest, ATinyCreatureIsDrawnNoSmallerThanACreatureCanBe)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {50.0f, 0.0f, 50.0f});
	_registry.Get<Creature>(creature).size = 0.01f;
	_system.ProcessTurn(_registry);
	const auto& body = _registry.Get<const Creature>(creature);
	EXPECT_EQ(body.size, 0.01f);
	EXPECT_EQ(ShownSize(body), 0.05f);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, 0.5f);
}

TEST_F(CreaturePenSystemTest, NotShrunkOutsideTheWalls)
{
	// Near the pen but on the far side of the heart
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {4.0f, 0.0f, 0.0f});
	_system.ProcessTurn(_registry);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
}

TEST_F(CreaturePenSystemTest, AnotherPlayersTempleIsNotItsPen)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_TWO, {k_Pen.x, 0.0f, k_Pen.y});
	_system.ProcessTurn(_registry);
	EXPECT_EQ(_registry.TryGet<const CreatureLeash>(creature), nullptr);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, 20.0f);
}

TEST_F(CreaturePenSystemTest, NotShrunkWhileTheTempleIsGoingUp)
{
	// Builders are still raising it: its home is already the pen, but the creature keeps its own size there
	_registry.Assign<BuildProgress>(_temple, BuildProgress {.built = 0.9f});
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {k_Pen.x, 0.0f, k_Pen.y});
	_system.ProcessTurn(_registry);
	const auto* leash = _registry.TryGet<const CreatureLeash>(creature);
	ASSERT_NE(leash, nullptr);
	ASSERT_TRUE(leash->home.has_value());
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, 20.0f);

	// Once it is finished the pen shrinks the creature
	_registry.Remove<BuildProgress>(_temple);
	_system.ProcessTurn(_registry);
	EXPECT_EQ(_registry.Get<const Creature>(creature).shownSize, std::optional<float>(k_PenSize));
}

TEST_F(CreaturePenSystemTest, AGrowthLaterInTheTurnShowsFromTheNextTurn)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {50.0f, 0.0f, 50.0f});
	_system.ProcessTurn(_registry);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
	// The body grows later in the turn: what reads the size that it shows still gets the size of the start of the turn
	_registry.Get<Creature>(creature).size = 1.5f;
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, 20.0f);
	// The start of its next turn shows the new size
	_system.ProcessTurn(_registry);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 1.5f);
	EXPECT_FLOAT_EQ(_registry.Get<const Transform>(creature).scale.x, 15.0f);
}

TEST_F(CreaturePenSystemTest, AGrowthInThePenShowsFromTheNextTurn)
{
	// Between 14 m and 16 m from the pen place the shrink goes by its own size
	const auto out = k_Pen + glm::vec2(-1.0f, -2.0f) * (15.0f / std::sqrt(5.0f));
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {out.x, 0.0f, out.y});
	_system.ProcessTurn(_registry);
	const auto before = ShownSize(_registry.Get<const Creature>(creature));
	_registry.Get<Creature>(creature).size = 1.0f;
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), before);
	_system.ProcessTurn(_registry);
	EXPECT_LT(ShownSize(_registry.Get<const Creature>(creature)), before);
}

// The shrink goes by the map position that the last turn of the creature gave it, not by the place of its body now
TEST_F(CreaturePenSystemTest, TheShrinkGoesByTheMapPositionOfTheLastTurn)
{
	const auto creature = MakeCreature(PlayerNames::PLAYER_ONE, {k_Pen.x, 0.0f, k_Pen.y});
	_system.ProcessTurn(_registry);
	ecs::thing_map_place::Keep(_registry, creature, {.x = map_coords::ToFixed(k_Pen.x), .z = map_coords::ToFixed(k_Pen.y)});

	// The walk moves the body 15 m out, between the walls; the map position stays at the pen until the next turn
	const glm::vec2 from {k_Pen.x, k_Pen.y};
	const auto out = k_Pen + glm::vec2(-1.0f, -2.0f) * (15.0f / std::sqrt(5.0f));
	_registry.Get<Transform>(creature).position = {out.x, 0.0f, out.y};
	ecs::thing_map_place::FollowWalk(_registry, creature, from);
	_system.ProcessTurn(_registry);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), k_PenSize);

	// Out of the walls, the body place stops the shrink at once
	_registry.Get<Transform>(creature).position = {4.0f, 0.0f, 0.0f};
	ecs::thing_map_place::FollowWalk(_registry, creature, out);
	_system.ProcessTurn(_registry);
	EXPECT_EQ(ShownSize(_registry.Get<const Creature>(creature)), 2.0f);
}

TEST(CreatureShownSize, BeforeItsFirstTurnItShowsItsOwnSize)
{
	Creature body {.size = 1.5f};
	EXPECT_EQ(ShownSize(body), 1.5f);
	body.size = 6.0f;
	EXPECT_EQ(ShownSize(body), 4.0f);
}

TEST(CreatureShownSize, ASizeShownAtOnceStaysWithinTheDrawnSizes)
{
	Creature body {.size = 1.0f};
	ShowAtSize(body, 6.0f);
	EXPECT_EQ(ShownSize(body), 4.0f);
	ShowAtSize(body, 0.0f);
	EXPECT_EQ(ShownSize(body), 0.05f);
	// Its own size does not change what it shows
	body.size = 2.0f;
	EXPECT_EQ(ShownSize(body), 0.05f);
}
