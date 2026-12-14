/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>

#include <memory>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/LivingAction.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/DyingVillager.h"
#include "ECS/Registry.h"
#include "ECS/SoundPoint.h"
#include "Enums.h"
#include "InfoConstants.h"
#include "Locator.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/LivingActionSystem.h"

using namespace openblack;
using ecs::components::LivingAction;

namespace
{

/// A test with the villagers' states and a table of villager states. The table marks the state of a death as final
/// when the test asks for it.
class DyingVillager: public ::testing::Test
{
protected:
	void SetUp() override { Locator::livingActionSystem::emplace<ecs::systems::LivingActionSystem>(); }

	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::livingActionSystem::reset();
	}

	void UseStateTable(bool dyingIsFinal)
	{
		_info = std::make_unique<InfoConstants>();
		_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Dying)).isFinalState = dyingIsFinal ? 1 : 0;
		Locator::infoConstants::emplace(*_info);
	}

	entt::entity Villager()
	{
		const auto villager = _registry.Create();
		_registry.Assign<ecs::components::Transform>(villager,
		                                             ecs::components::Transform {.position = glm::vec3(10.0f, 3.0f, 20.0f)});
		_registry.Assign<ecs::components::Villager>(villager);
		_registry.Assign<LivingAction>(villager, VillagerStates::DecideWhatToDo, uint16_t {0});
		return villager;
	}

	void SetState(entt::entity villager, LivingAction::Index index, VillagerStates state)
	{
		_registry.Get<LivingAction>(villager).states.at(static_cast<size_t>(index)) = static_cast<uint8_t>(state);
	}

	ecs::Registry _registry;

private:
	std::unique_ptr<InfoConstants> _info;
};

} // namespace

// A villager whose top state is the final state of a death is on its way to die, whatever its final slot keeps
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(DyingVillager, TheTopStateOfADeathMakesTheVillagerDie)
{
	UseStateTable(true);
	const auto villager = Villager();
	EXPECT_FALSE(ecs::IsDyingVillager(_registry, villager));
	SetState(villager, LivingAction::Index::Top, VillagerStates::Dying);
	EXPECT_EQ(ecs::VillagerFinalStateOf(_registry.Get<const LivingAction>(villager)), VillagerStates::Dying);
	EXPECT_TRUE(ecs::IsDyingVillager(_registry, villager));
	// Its sounds stop, as the game stops the sounds of a thing that is not available
	EXPECT_FALSE(ecs::SoundPointOf(_registry, villager).has_value());
}

// A top state that the table does not mark as final gives way to the final slot
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(DyingVillager, ATopStateThatIsNotFinalGivesWayToTheFinalSlot)
{
	UseStateTable(false);
	const auto villager = Villager();
	SetState(villager, LivingAction::Index::Top, VillagerStates::Dying);
	EXPECT_FALSE(ecs::IsDyingVillager(_registry, villager));
	SetState(villager, LivingAction::Index::Final, VillagerStates::Dying);
	EXPECT_TRUE(ecs::IsDyingVillager(_registry, villager));
}

// Only a villager can be a villager on its way to die
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(DyingVillager, AThingThatIsNotAVillagerDoesNotDie)
{
	UseStateTable(true);
	const auto thing = _registry.Create();
	_registry.Assign<LivingAction>(thing, VillagerStates::Dying, uint16_t {0});
	EXPECT_FALSE(ecs::IsDyingVillager(_registry, thing));
	EXPECT_FALSE(ecs::IsDyingVillager(_registry, entt::null));
	const auto gone = Villager();
	_registry.Destroy(gone);
	EXPECT_FALSE(ecs::IsDyingVillager(_registry, gone));
}

// Without the villagers' states, only the final slot tells
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(DyingVillager, WithoutTheVillagersStatesTheFinalSlotTells)
{
	Locator::livingActionSystem::reset();
	const auto villager = Villager();
	SetState(villager, LivingAction::Index::Top, VillagerStates::Dying);
	EXPECT_FALSE(ecs::IsDyingVillager(_registry, villager));
	SetState(villager, LivingAction::Index::Final, VillagerStates::Dying);
	EXPECT_TRUE(ecs::IsDyingVillager(_registry, villager));
}
