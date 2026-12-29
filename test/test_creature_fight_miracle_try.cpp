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
#include <optional>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/MagicSystem.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{

constexpr auto k_Miracle = MagicType::Heal;

/// A creature in a fight tries a miracle that it saw too few times, so the try fizzles
class CreatureFightMiracleTry: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game", "magic", "audio"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		// The miracle costs 0.3 of the stamina, and the creature needs ten sightings of it
		_info = std::make_unique<InfoConstants>();
		_info->magicEffect.at(static_cast<size_t>(k_Miracle)).costToCreate = 3000.0f;
		_info->creatureMagicActionKnownAboutEntry.at(static_cast<size_t>(k_Miracle)).timesToSee = 10;
		for (auto& species : _info->creature)
		{
			species.miracleSightingsMultiplier = 1.0f;
		}
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::magicSystem::emplace<MagicSystem>();
	}
	void TearDown() override
	{
		Locator::magicSystem::reset();
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	struct Result
	{
		float stamina;
		uint32_t sightings;
	};

	/// The stamina and the sightings of the creature after a try that fails
	Result Try(edition::Edition game, float stamina)
	{
		CreatureMindSystem minds(creature_build_help::Rule {}, creature_planned_build::Rule {}, creature_tyke::SightingRule {},
		                         creature_friendship::FriendRule {}, false, 0U, creature_self_fast::Rule {},
		                         creature_spell_casting::FightGestureRule {}, creature_mind::StartFireAgenda::None, true, false,
		                         false, false, false, std::nullopt, false, false, creature_turn_order::HoldAndFaintRule {},
		                         false, creature_spell_casting::FizzlesBeforeItPays(game));
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<Creature>(creature);
		registry.Assign<Transform>(creature, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(creature);
		registry.Assign<CreatureMindState>(creature);
		minds.StartMind(creature);
		registry.Assign<CreatureFighting>(creature).fighter.stamina = stamina;
		EXPECT_FALSE(minds.TryMiracle(creature, k_Miracle, creature));
		return {.stamina = registry.Get<const CreatureFighting>(creature).fighter.stamina,
		        .sightings = static_cast<uint32_t>(registry.Get<const CreatureMindState>(creature)
		                                               .learnt->knowledge.miraclesSeen.at(static_cast<size_t>(k_Miracle))
		                                               .count)};
	}

	std::unique_ptr<InfoConstants> _info;
};

} // namespace

// In the base game, a try that fizzles in a fight costs stamina
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightMiracleTry, InTheBaseGameAFizzleCostsStamina)
{
	const auto result = Try(edition::Edition::Base, 0.8f);
	EXPECT_FLOAT_EQ(result.stamina, 0.5f);
	EXPECT_EQ(result.sightings, 1U);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightMiracleTry, InCreatureIsleAFizzleCostsNoStamina)
{
	const auto result = Try(edition::Edition::CreatureIsle, 0.8f);
	EXPECT_FLOAT_EQ(result.stamina, 0.8f);
	EXPECT_EQ(result.sightings, 1U);
}

// With too little stamina, the creature of the base game does not try. In Creature Isle it tries, and the try counts as a
// sighting.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureFightMiracleTry, OnlyInCreatureIsleACreatureWithTooLittleStaminaFizzles)
{
	const auto base = Try(edition::Edition::Base, 0.2f);
	EXPECT_FLOAT_EQ(base.stamina, 0.2f);
	EXPECT_EQ(base.sightings, 0U);
	const auto isle = Try(edition::Edition::CreatureIsle, 0.2f);
	EXPECT_FLOAT_EQ(isle.stamina, 0.2f);
	EXPECT_EQ(isle.sightings, 1U);
}
