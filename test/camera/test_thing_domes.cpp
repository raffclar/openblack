/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <optional>
#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Camera/CameraLimits.h"
#include "Camera/IsleBuildingDomes.h"
#include "Camera/ThingDomes.h"
#include "Creature/IsleObstacles.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"

using namespace openblack;
using namespace openblack::ecs::components;
using camera_zones::Exclusion;

namespace
{
entt::entity PlaceAt(ecs::Registry& registry, const glm::vec3& position)
{
	const auto entity = registry.Create();
	registry.Assign<Transform>(entity, position, glm::mat3(1.0f), glm::vec3(1.0f));
	return entity;
}

entt::entity MakeCreature(ecs::Registry& registry, const glm::vec3& position, PlayerNames owner, float size, float radius)
{
	const auto entity = PlaceAt(registry, position);
	auto& creature = registry.Assign<Creature>(entity);
	creature.owner = owner;
	creature.size = size;
	auto& locomotion = registry.Assign<CreatureLocomotion>(entity);
	locomotion.started = true;
	locomotion.shownRadius = radius;
	return entity;
}

std::vector<Exclusion> DomesOf(const ecs::Registry& registry, std::optional<float> templeHeight)
{
	std::vector<Exclusion> domes;
	thing_domes::AddDomes(
	    registry, [templeHeight](entt::entity) { return templeHeight; }, domes);
	return domes;
}

const camera_limits::Ground k_Flat {
    .height = [](glm::vec2) { return 0.0f; },
    .normal = [](glm::vec2) { return glm::vec3(0.0f, 1.0f, 0.0f); },
};

/// One frame of a camera that the player does not move
glm::vec3 RestFrame(const Exclusion& dome, const glm::vec3& origin, const glm::vec3& focus)
{
	const std::vector all {dome};
	const auto nearby = camera_limits::NearbyExclusions(all, origin);
	return camera_limits::PushOffTheGround(k_Flat, nearby, true, origin, focus).origin;
}
} // namespace

TEST(ThingDomes, ATempleHasOneRadiusAndTheHeightOfItsOutside)
{
	const auto dome = thing_domes::DomeOfTemple({10.0f, 20.0f, 30.0f}, 44.0f);
	EXPECT_EQ(dome.kind, Exclusion::Kind::Dome);
	EXPECT_EQ(dome.position, glm::vec3(10.0f, 20.0f, 30.0f));
	EXPECT_FLOAT_EQ(dome.radius, 15.0f);
	EXPECT_FLOAT_EQ(dome.height, 44.0f);
	EXPECT_FLOAT_EQ(thing_domes::DomeOfTemple({}, 0.0f).height, 15.0f);
}

TEST(ThingDomes, ACreatureHasADomeALittleLargerThanItsBody)
{
	const auto dome = thing_domes::DomeOfCreature({1.0f, 2.0f, 3.0f}, 8.0f, 2.0f);
	EXPECT_EQ(dome.kind, Exclusion::Kind::Dome);
	EXPECT_FLOAT_EQ(dome.radius, 10.8f);
	EXPECT_FLOAT_EQ(dome.height, 40.5f);
}

TEST(ThingDomes, TheThingsOfEachPlayerHaveDomes)
{
	ecs::Registry registry;
	registry.Assign<Temple>(PlaceAt(registry, {100.0f, 0.0f, 0.0f})).owner = PlayerNames::PLAYER_ONE;
	registry.Assign<Temple>(PlaceAt(registry, {200.0f, 0.0f, 0.0f})).owner = PlayerNames::PLAYER_TWO;
	MakeCreature(registry, {300.0f, 0.0f, 0.0f}, PlayerNames::PLAYER_ONE, 1.0f, 5.0f);
	MakeCreature(registry, {400.0f, 0.0f, 0.0f}, PlayerNames::NEUTRAL, 1.0f, 5.0f);
	PlaceAt(registry, {500.0f, 0.0f, 0.0f});
	EXPECT_EQ(DomesOf(registry, 50.0f).size(), 4u);
	// A temple with no mesh yet has no dome
	EXPECT_EQ(DomesOf(registry, std::nullopt).size(), 2u);
}

TEST(ThingDomes, TheDojoAndTheStadiumHaveDomes)
{
	ecs::Registry registry;
	registry.Assign<CreatureIslesBuilding>(PlaceAt(registry, {100.0f, 0.0f, 0.0f})).row = isle_obstacles::k_DojoRow;
	registry.Assign<CreatureIslesBuilding>(PlaceAt(registry, {900.0f, 0.0f, 0.0f})).row = isle_obstacles::k_DojoRow + 1;
	auto domes = DomesOf(registry, std::nullopt);
	ASSERT_EQ(domes.size(), 2u);
	std::ranges::sort(domes, {}, [](const Exclusion& dome) { return dome.position.x; });
	// The dome of the Dojo is over the arena in front of the building
	EXPECT_EQ(domes[0].position, glm::vec3(100.0f, 0.0f, isle_building_domes::k_DojoDistance));
	EXPECT_FLOAT_EQ(domes[0].radius, isle_building_domes::k_DojoRadius);
	EXPECT_EQ(domes[1].position, glm::vec3(900.0f, 0.0f, 0.0f));
	EXPECT_FLOAT_EQ(domes[1].radius, isle_building_domes::k_StadiumRadius);
}

TEST(ThingDomes, TheDomeOfACreatureFollowsItsPlaceAndItsShownSize)
{
	ecs::Registry registry;
	const auto entity = MakeCreature(registry, {}, PlayerNames::PLAYER_ONE, 1.0f, 5.0f);
	registry.Get<Transform>(entity).position = {7.0f, 1.0f, 9.0f};
	registry.Get<CreatureLocomotion>(entity).shownRadius = 10.0f;
	// Its growth in the turn shows only from the next turn
	registry.Get<Creature>(entity).shownSize = 2.0f;
	registry.Get<Creature>(entity).size = 3.0f;
	auto domes = DomesOf(registry, std::nullopt);
	ASSERT_EQ(domes.size(), 1u);
	EXPECT_EQ(domes[0].position, glm::vec3(7.0f, 1.0f, 9.0f));
	EXPECT_FLOAT_EQ(domes[0].radius, 13.5f);
	EXPECT_FLOAT_EQ(domes[0].height, 40.5f);
	// No dome before the first turn of its body, and none after it goes
	registry.Get<CreatureLocomotion>(entity).started = false;
	EXPECT_TRUE(DomesOf(registry, std::nullopt).empty());
	registry.Get<CreatureLocomotion>(entity).started = true;
	registry.Destroy(entity);
	EXPECT_TRUE(DomesOf(registry, std::nullopt).empty());
}

TEST(ThingDomes, TheDomesComeAfterTheExclusionsOfTheZones)
{
	ecs::Registry registry;
	MakeCreature(registry, {}, PlayerNames::PLAYER_ONE, 1.0f, 5.0f);
	std::vector<Exclusion> exclusions {{.radius = 99.0f}};
	thing_domes::AddDomes(
	    registry, [](entt::entity) { return std::nullopt; }, exclusions);
	ASSERT_EQ(exclusions.size(), 2u);
	EXPECT_FLOAT_EQ(exclusions[0].radius, 99.0f);
}

TEST(ThingDomes, ACreatureThatComesPushesARestingCameraInSmallSteps)
{
	// The creature takes ten turns a second and 0.6 a turn, the camera takes six or ten frames a turn
	for (const int framesInTurn : {6, 10})
	{
		glm::vec3 origin {0.0f, 6.0f, 30.0f};
		const glm::vec3 focus {0.0f, 5.0f, 60.0f};
		float largest = 0.0f;
		for (int turn = 0; turn < 60; ++turn)
		{
			const auto dome = thing_domes::DomeOfCreature({0.0f, 0.0f, static_cast<float>(turn) * 0.6f}, 5.0f, 1.0f);
			for (int frame = 0; frame < framesInTurn; ++frame)
			{
				const auto next = RestFrame(dome, origin, focus);
				largest = std::max(largest, glm::distance(next, origin));
				origin = next;
			}
			// At the end of the turn no point of the camera's ball is far below the roof
			const auto rest = RestFrame(dome, origin, focus);
			EXPECT_LT(glm::distance(rest, origin), 0.5f) << framesInTurn << " frames, turn " << turn;
		}
		// It moved out of the way, and never by a jump
		EXPECT_GT(origin.y, 7.0f);
		EXPECT_LT(largest, 3.0f);
	}
}

TEST(ThingDomes, ACameraThatRestsOnADomeIsStill)
{
	const auto dome = thing_domes::DomeOfCreature({}, 5.0f, 1.0f);
	glm::vec3 origin {0.0f, 12.0f, 4.0f};
	const glm::vec3 focus {0.0f, 0.0f, 40.0f};
	for (int frame = 0; frame < 300; ++frame)
	{
		origin = RestFrame(dome, origin, focus);
	}
	const auto settled = origin;
	for (int frame = 0; frame < 300; ++frame)
	{
		origin = RestFrame(dome, origin, focus);
		EXPECT_LT(glm::distance(origin, settled), 0.01f);
	}
}
