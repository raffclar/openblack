/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <entt/entity/entity.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/Animal.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/Systems/Implementations/AnimalSystem.h"
#include "Locator.h"

using namespace openblack;
using ecs::components::Animal;
using ecs::components::InScript;
namespace script_flocks = ecs::script_flocks;

namespace
{
class AnimalScriptFlock: public ::testing::Test
{
protected:
	void SetUp() override { Locator::entitiesRegistry::emplace<ecs::Registry>(); }
	void TearDown() override { Locator::entitiesRegistry::reset(); }

	static entt::entity AnimalAloneIn(entt::entity flock)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto animal = registry.Create();
		registry.Assign<Animal>(animal);
		script_flocks::AddLiving(registry, flock, animal);
		return animal;
	}
};
} // namespace

TEST_F(AnimalScriptFlock, AFlockThatAScriptHoldsStaysWhenItsLastAnimalGoes)
{
	auto& registry = Locator::entitiesRegistry::value();
	ecs::systems::AnimalSystem animals;
	const auto flock = script_flocks::Create(registry, {});
	registry.Assign<InScript>(flock);

	const auto left = AnimalAloneIn(flock);
	animals.LeaveFlock(left);
	EXPECT_EQ(registry.Get<const Animal>(left).flock, static_cast<entt::entity>(entt::null));
	ASSERT_TRUE(script_flocks::IsFlock(registry, flock));
	EXPECT_EQ(script_flocks::Size(registry, flock), 0u);
}

TEST_F(AnimalScriptFlock, AFlockThatNoScriptHoldsGoesWithItsLastAnimal)
{
	auto& registry = Locator::entitiesRegistry::value();
	ecs::systems::AnimalSystem animals;

	const auto flock = script_flocks::Create(registry, {});
	animals.LeaveFlock(AnimalAloneIn(flock));
	EXPECT_FALSE(registry.Valid(flock));
}
