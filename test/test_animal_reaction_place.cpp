/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <memory>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/MapCoords.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/AnimalSystem.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using ecs::components::Animal;
using ecs::components::Transform;
using ecs::components::Villager;
using ecs::components::WallHug;

namespace
{
class AnimalReactionPlace: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		_info = std::make_unique<InfoConstants>();
		Locator::infoConstants::emplace(*_info);
	}
	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	/// An animal whose walk took it to the map position at the metres, while its body stays at the place of the last
	/// turn end
	static entt::entity AnimalWalkedTo(glm::vec3 bodyAt, float x, float z)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto animal = registry.Create();
		registry.Assign<Transform>(animal,
		                           Transform {.position = bodyAt, .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)});
		auto& data = registry.Assign<Animal>(animal);
		data.position = bodyAt;
		data.move.position = {map_coords::ToFixed(x), map_coords::ToFixed(z)};
		data.move.goal = data.move.position;
		return animal;
	}

	static entt::entity ThingAt(glm::vec3 at)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto thing = registry.Create();
		registry.Assign<Transform>(thing, Transform {.position = at, .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)});
		return thing;
	}

	std::unique_ptr<InfoConstants> _info;
};
} // namespace

TEST_F(AnimalReactionPlace, AnAnimalMeasuresAFlyingThingFromWhereItsWalkTookIt)
{
	// The body of the animal is 100 m from the thing, but its walk took it to 4 m from the thing in this turn
	const auto animal = AnimalWalkedTo({0.0f, 0.0f, 0.0f}, 100.0f, 0.0f);
	const auto thing = ThingAt({104.0f, 0.0f, 0.0f});
	ecs::systems::AnimalSystem animals;
	// The thing flies 3 m a second, so it runs from the thing within 6 m
	EXPECT_TRUE(animals.SetupReactToFlyingObject(animal, thing, 3.0f));
	EXPECT_EQ(Locator::entitiesRegistry::value().Get<const Animal>(animal).reactingTo, thing);
}

TEST_F(AnimalReactionPlace, AnAnimalThatItsWalkTookAwayDoesNotRunFromAFlyingThing)
{
	// The body of the animal is 4 m from the thing, but its walk took it to 100 m from the thing in this turn
	const auto animal = AnimalWalkedTo({100.0f, 0.0f, 0.0f}, 0.0f, 0.0f);
	const auto thing = ThingAt({104.0f, 0.0f, 0.0f});
	ecs::systems::AnimalSystem animals;
	EXPECT_FALSE(animals.SetupReactToFlyingObject(animal, thing, 3.0f));
	EXPECT_TRUE(Locator::entitiesRegistry::value().Get<const Animal>(animal).reactingTo == entt::null);
}

TEST_F(AnimalReactionPlace, AHunterSeesAPreyAnimalAtItsMapPositionAndItsOwnHeight)
{
	// The body of the dove stays at the last turn end, 1 m above the land. Its walk took it to 30 m and 5 m up
	const auto dove = AnimalWalkedTo({0.0f, 1.0f, 0.0f}, 30.0f, 0.0f);
	Locator::entitiesRegistry::value().Get<Animal>(dove).height = 5.0f;
	const auto place = ecs::systems::AnimalSystem::PreyPlaceOf(dove);
	EXPECT_EQ(place.x, map_coords::ToFixed(30.0f));
	EXPECT_EQ(place.z, map_coords::ToFixed(0.0f));
	// Too high for the hunter now, although the body is low
	EXPECT_FLOAT_EQ(place.altitude, 5.0f);
}

TEST_F(AnimalReactionPlace, AHunterSeesAnyOtherPreyAtTheHeightOfItsBodyAboveTheLand)
{
	const auto villager = ThingAt({12.0f, 3.0f, 8.0f});
	const auto place = ecs::systems::AnimalSystem::PreyPlaceOf(villager);
	EXPECT_EQ(place.x, map_coords::ToFixed(12.0f));
	EXPECT_EQ(place.z, map_coords::ToFixed(8.0f));
	// With no land, the land is at height 0
	EXPECT_FLOAT_EQ(place.altitude, 3.0f);
}

TEST_F(AnimalReactionPlace, ABroughtDownVillagerKeepsTheGoalOfItsWalk)
{
	// The animals write to the game log, which the tests do not make
	if (spdlog::get("game") == nullptr)
	{
		spdlog::create<spdlog::sinks::null_sink_st>("game");
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = ThingAt({12.0f, 0.0f, 8.0f});
	registry.Assign<Villager>(villager).life = 1.0f;
	const glm::ivec2 goal {map_coords::ToFixed(40.0f), map_coords::ToFixed(30.0f)};
	registry.Assign<WallHug>(villager).goalPlace = goal;
	const auto wolf = AnimalWalkedTo({10.0f, 0.0f, 8.0f}, 10.0f, 8.0f);
	ecs::systems::AnimalSystem animals;
	animals.BringDown(wolf, villager);
	EXPECT_TRUE(registry.AllOf<ecs::components::BroughtDown>(villager));
	EXPECT_FLOAT_EQ(registry.Get<const Villager>(villager).life, 0.05f);
	// The walk waits while the villager is down, and keeps the place that it went to
	EXPECT_EQ(registry.Get<const WallHug>(villager).goalPlace, goal);
}

TEST_F(AnimalReactionPlace, ARememberedPlaceOfZeroIsNoPlace)
{
	ecs::components::HuntState hunt;
	EXPECT_FALSE(hunt.HasRememberedPlace());
	hunt.remembered = glm::ivec2(0, 0);
	EXPECT_FALSE(hunt.HasRememberedPlace());
	// A place with one map unit away from the corner is a place
	hunt.remembered = glm::ivec2(0, 1);
	EXPECT_TRUE(hunt.HasRememberedPlace());
	hunt.remembered = glm::ivec2(1, 0);
	EXPECT_TRUE(hunt.HasRememberedPlace());
}
