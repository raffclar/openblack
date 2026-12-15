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
#include "ECS/Components/Physics.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/AnimalSystem.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using ecs::components::Animal;
using ecs::components::AnimalState;
using ecs::components::Grazer;
using ecs::components::Hunter;
using ecs::components::InPhysics;
using ecs::components::Transform;

namespace
{
/// The row of the flying state in the game's table of the animals' states
constexpr size_t k_FlyingRow = 10;

class AnimalFlyingTurn: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		_info = std::make_unique<InfoConstants>();
		// As in the game's table, every state sees to the needs, but not the flight
		for (auto& row : _info->animalStateTable)
		{
			row.seesToNeeds = 1;
		}
		_info->animalStateTable.at(k_FlyingRow).seesToNeeds = 0;
		Locator::infoConstants::emplace(*_info);
	}
	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
	}

	/// An animal that the physics moves through the air
	static entt::entity FlyingAnimal(AnimalInfo type)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto animal = registry.Create();
		const glm::vec3 at {10.0f, 5.0f, 20.0f};
		registry.Assign<Transform>(animal, Transform {.position = at, .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)});
		auto& data = registry.Assign<Animal>(animal);
		data.position = at;
		data.move.position = {map_coords::ToFixed(at.x), map_coords::ToFixed(at.z)};
		data.move.goal = data.move.position;
		data.type = type;
		data.state = AnimalState::Flying;
		data.turnsInState = 3;
		registry.Assign<InPhysics>(animal);
		return animal;
	}

	std::unique_ptr<InfoConstants> _info;
};
} // namespace

TEST_F(AnimalFlyingTurn, AFlyingAnimalCountsItsTurnAndStaysInTheAir)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto animal = FlyingAnimal(AnimalInfo::Sheep);
	auto& grazer = registry.Assign<Grazer>(animal);
	grazer.needs = {.hunger = 7, .sleep = 8, .breed = 9};
	ecs::systems::AnimalSystem animals;
	animals.AnimalTurn(animal);
	const auto& data = registry.Get<const Animal>(animal);
	EXPECT_EQ(data.turnsInState, 4u);
	EXPECT_EQ(data.state, AnimalState::Flying);
	// The state of the flight does not see to the needs, so they do not grow
	EXPECT_EQ(grazer.needs.hunger, 7);
	EXPECT_EQ(grazer.needs.sleep, 8);
	EXPECT_EQ(grazer.needs.breed, 9);
}

TEST_F(AnimalFlyingTurn, AFlyingHunterLetsGoOfFoodThatIsGoneButStaysInTheAir)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto animal = FlyingAnimal(AnimalInfo::Wolf);
	const auto food = registry.Create();
	auto& hunter = registry.Assign<Hunter>(animal);
	hunter.hunt.food = food;
	registry.Get<Animal>(animal).turnsUntilStateChange = 5;
	registry.Destroy(food);
	ecs::systems::AnimalSystem animals;
	animals.AnimalTurn(animal);
	const auto& data = registry.Get<const Animal>(animal);
	EXPECT_TRUE(hunter.hunt.food == entt::null);
	EXPECT_EQ(data.turnsUntilStateChange, 0);
	// The state of the flight refuses to decide again
	EXPECT_EQ(data.state, AnimalState::Flying);
}

TEST_F(AnimalFlyingTurn, AFlyingHunterKeepsFoodThatIsInTheWorld)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto animal = FlyingAnimal(AnimalInfo::Wolf);
	const auto food = registry.Create();
	auto& hunter = registry.Assign<Hunter>(animal);
	hunter.hunt.food = food;
	registry.Get<Animal>(animal).turnsUntilStateChange = 5;
	ecs::systems::AnimalSystem animals;
	animals.AnimalTurn(animal);
	const auto& data = registry.Get<const Animal>(animal);
	EXPECT_TRUE(hunter.hunt.food == food);
	EXPECT_EQ(data.turnsUntilStateChange, 5);
	EXPECT_EQ(data.state, AnimalState::Flying);
}
