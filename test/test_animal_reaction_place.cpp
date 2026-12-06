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
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/AnimalSystem.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using ecs::components::Animal;
using ecs::components::Transform;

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
