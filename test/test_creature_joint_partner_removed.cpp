/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <limits>
#include <memory>
#include <string_view>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "Creature/CreatureDesires.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreaturePlanner.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreaturePartner.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_desires::Desire;

namespace
{

constexpr std::string_view k_ObeyCreature = "ObeyCreature";

/// Two creatures in a joint action. The game removes the asker, and the partner that stays has its next turn.
class CreatureJointPartnerRemoved: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		_info = std::make_unique<InfoConstants>();
		auto& row = _info->creatureAction.at(0);
		std::ranges::copy(k_ObeyCreature, row.name.begin());
		row.desire = static_cast<uint32_t>(Desire::ObeyCreature);
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		auto& registry = Locator::entitiesRegistry::value();
		_asker = registry.Create();
		registry.Assign<Creature>(_asker);
		_partner = registry.Create();
		registry.Assign<Creature>(_partner);
		registry.Assign<Transform>(_partner, glm::vec3(50.0f, 0.0f, 50.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<CreatureAnimation>(_partner);
		registry.Assign<CreatureMindState>(_partner);
		_minds.StartMind(_partner);
		registry.Assign<CreaturePartner>(_asker, CreaturePartner {.partner = _partner});
		registry.Assign<CreaturePartner>(_partner, CreaturePartner {.partner = _asker});
		// The asker made the mind of the partner stand still
		registry.Assign<CreatureDemobilised>(_partner);
	}

	void TearDown() override
	{
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	CreatureMindState& Mind() { return Locator::entitiesRegistry::value().Get<CreatureMindState>(_partner); }

	/// The partner obeys the order of the asker: its plan is about the asker, and it waits, watching the asker
	void ObeyTheAsker()
	{
		auto& mind = Mind();
		mind.planner.current = creature_planner::Plan {
		    .desire = Desire::ObeyCreature,
		    .action = 0,
		    .object = entt::to_integral(_asker),
		    .priority = 1.0f,
		    .activityObject = entt::to_integral(_asker),
		};
		mind.planActive = true;
		mind.idle.agenda = {
		    creature_mind::Step {.kind = creature_mind::Step::Kind::Wait, .seconds = std::numeric_limits<float>::infinity()}};
		mind.idle.step = 0;
	}

	void RemoveTheAskerAndThink()
	{
		auto& registry = Locator::entitiesRegistry::value();
		registry.Destroy(_asker);
		auto& mind = Mind();
		// The start of the turn moves the turn on and makes the mind forget the things that went
		mind.turn = mind.plannedTurn;
		_minds.MindTurnStart(_partner);
		_minds.MindTurn(_partner);
	}

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	entt::entity _asker {entt::null};
	entt::entity _partner {entt::null};
};

} // namespace

// Before the order, the plan of the partner does not use the asker. The partner does not stop. The mind forgets the
// asker and goes free, because no partner is left to free it (deviation 320, vanilla-bugs 2920).
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureJointPartnerRemoved, BeforeTheOrderTheMindForgetsTheAskerAndGoesFree)
{
	RemoveTheAskerAndThink();
	const auto& registry = Locator::entitiesRegistry::value();
	EXPECT_FALSE(registry.AllOf<CreaturePartner>(_partner));
	EXPECT_FALSE(registry.AllOf<CreatureDemobilised>(_partner));
	EXPECT_FALSE(Mind().idle.gaveUp);
}

// After the order, the plan of the partner uses the asker. The partner stops, and the stop with its partner frees its
// mind.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureJointPartnerRemoved, AfterTheOrderThePartnerStopsAndItsMindGoesFree)
{
	ObeyTheAsker();
	RemoveTheAskerAndThink();
	const auto& registry = Locator::entitiesRegistry::value();
	EXPECT_FALSE(registry.AllOf<CreaturePartner>(_partner));
	EXPECT_FALSE(registry.AllOf<CreatureDemobilised>(_partner));
	EXPECT_FALSE(Mind().planActive);
	EXPECT_TRUE(Mind().idle.gaveUp);
}

// A partner that the game did not remove stays the partner of the creature
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureJointPartnerRemoved, APartnerThatStaysIsNotForgotten)
{
	auto& mind = Mind();
	mind.turn = mind.plannedTurn + 1;
	_minds.MindTurn(_partner);
	const auto& registry = Locator::entitiesRegistry::value();
	EXPECT_TRUE(registry.AllOf<CreaturePartner>(_partner));
	EXPECT_TRUE(registry.AllOf<CreatureDemobilised>(_partner));
}
