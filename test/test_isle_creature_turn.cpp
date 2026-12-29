/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <memory>
#include <string_view>
#include <utility>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "Creature/CreatureMode.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/DumbCreature.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/MapProduction.h"
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/CreatureMindSystemDetail.h"
#include "Resources/Resources.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using creature_desires::Desire;

namespace
{

constexpr uint32_t k_LookForeverRow = 1;
constexpr uint32_t k_TakeRow = 2;

creature_turn_order::HoldAndFaintRule RuleOf(edition::Edition edition)
{
	return creature_turn_order::HoldAndFaintRuleOf(edition);
}

/// A mind system with the rule of an edition for the hold and the faint
std::unique_ptr<CreatureMindSystem> MakeMinds(edition::Edition edition)
{
	return std::make_unique<CreatureMindSystem>(
	    creature_build_help::Rule {}, creature_planned_build::Rule {}, creature_tyke::SightingRule {},
	    creature_friendship::FriendRule {}, false, 0u, creature_self_fast::Rule {}, creature_spell_casting::FightGestureRule {},
	    creature_mind::StartFireAgenda::None, true, false, false, false, false, std::nullopt, false, false, RuleOf(edition));
}

/// In Creature Isle, the steps of the turn of a creature that is a tyke, a master or a dumb creature
class IsleCreatureTurn: public ::testing::Test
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
		std::ranges::copy(std::string_view("LookForever"), _info->creatureAction.at(k_LookForeverRow).name.begin());
		std::ranges::copy(std::string_view("TakeObjectFromHand"), _info->creatureAction.at(k_TakeRow).name.begin());
		Locator::infoConstants::emplace(*_info);
		Locator::resources::emplace<resources::Resources>();
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::entitiesMap::emplace<MapProduction>();
		_minds = MakeMinds(edition::Edition::CreatureIsle);
		_master = Make({50.0f, 0.0f, 50.0f});
		_tyke = Make({70.0f, 0.0f, 50.0f});
		World().Assign<Tyke>(_tyke);
		World().Assign<TykeMaster>(_tyke, TykeMaster {.master = _master});
	}
	void TearDown() override
	{
		_minds.reset();
		Locator::entitiesMap::reset();
		Locator::entitiesRegistry::reset();
		Locator::resources::reset();
		Locator::infoConstants::reset();
	}

	static Registry& World() { return Locator::entitiesRegistry::value(); }
	static CreatureMindState& Mind(entt::entity creature) { return World().Get<CreatureMindState>(creature); }

	entt::entity Make(glm::vec3 at)
	{
		const auto creature = World().Create();
		World().Assign<Creature>(creature);
		World().Assign<Transform>(creature, at, glm::mat3(1.0f), glm::vec3(1.0f));
		World().Assign<CreatureAnimation>(creature);
		World().Assign<CreatureMindState>(creature);
		World().Assign<CreatureNeeds>(creature);
		_minds->StartMind(creature);
		_minds->MindTurnStart(creature);
		return creature;
	}

	/// The creature does a plan with one step that does not end
	static void Do(entt::entity creature, uint32_t action, bool forced)
	{
		auto& mind = Mind(creature);
		creature_mind::Plan(mind.idle, creature_mind::Activity::Planned,
		                    {creature_mind::Step {.kind = creature_mind::Step::Kind::Wait, .seconds = 1000.0f}});
		mind.planner.current =
		    creature_planner::Plan {.desire = Desire::Curiosity, .action = action, .object = entt::to_integral(creature)};
		mind.planActive = true;
		mind.planForced = forced;
		mind.planSerial = mind.idle.serial;
	}

	void Turn(entt::entity creature)
	{
		_minds->MindTurnStart(creature);
		_minds->MindTurn(creature);
		_minds->DesiresTurn(creature);
		_minds->AgendaTurn(creature);
	}

	/// One turn in which the creature can decide
	void Decide(entt::entity creature)
	{
		_minds->MindTurnStart(creature);
		_minds->PlanCreatureTurn(creature);
	}

	std::unique_ptr<InfoConstants> _info;
	std::unique_ptr<CreatureMindSystem> _minds;
	entt::entity _master {entt::null};
	entt::entity _tyke {entt::null};
};

} // namespace

// NOLINTBEGIN(cppcoreguidelines-avoid-non-const-global-variables): external macro

TEST_F(IsleCreatureTurn, ATykeLooksAtTheHeadOfItsMasterInPlaceOfEachOtherLook)
{
	const auto head = mind_detail::HeadPoint(World(), _master);
	EXPECT_GT(head.y, 0.0f);
	Turn(_tyke);
	EXPECT_EQ(World().Get<const CreatureAnimation>(_tyke).lookAt, head);
	// Also in place of the look that a script gives it
	World().Assign<ScriptControlled>(_tyke);
	Mind(_tyke).scriptFocus = {.point = glm::vec3(1.0f, 2.0f, 3.0f)};
	Turn(_tyke);
	EXPECT_EQ(World().Get<const CreatureAnimation>(_tyke).lookAt, head);
	// A creature that is no longer a tyke looks where the script says
	World().Remove<Tyke>(_tyke);
	Turn(_tyke);
	EXPECT_EQ(World().Get<const CreatureAnimation>(_tyke).lookAt, glm::vec3(1.0f, 2.0f, 3.0f));
}

TEST_F(IsleCreatureTurn, OnlyATykeWithAMasterHasTheLookAtTheMaster)
{
	EXPECT_TRUE(mind_detail::MasterLook(World(), _tyke).has_value());
	EXPECT_FALSE(mind_detail::MasterLook(World(), _master).has_value());
	World().Destroy(_master);
	EXPECT_FALSE(mind_detail::MasterLook(World(), _tyke).has_value());
}

TEST_F(IsleCreatureTurn, TheEyesOfADumbCreatureDoNotSweep)
{
	const auto dumb = Make({200.0f, 0.0f, 200.0f});
	World().Assign<DumbCreature>(dumb);
	Turn(dumb);
	EXPECT_EQ(Mind(dumb).sweep.left, 0u);
	World().Remove<DumbCreature>(dumb);
	Turn(dumb);
	EXPECT_GT(Mind(dumb).sweep.left, 0u);
}

TEST_F(IsleCreatureTurn, ADumbCreatureDecidesNothing)
{
	const auto dumb = Make({200.0f, 0.0f, 200.0f});
	World().Assign<DumbCreature>(dumb);
	// The first step of a decision clears the mark of a forced plan when no plan runs
	Mind(dumb).planForced = true;
	Decide(dumb);
	EXPECT_TRUE(Mind(dumb).planForced);
	World().Remove<DumbCreature>(dumb);
	Decide(dumb);
	EXPECT_FALSE(Mind(dumb).planForced);
}

TEST_F(IsleCreatureTurn, AMasterThatNoticesADeedOrCopiesItGivesNoCare)
{
	World().Get<CreatureNeeds>(_tyke).needs.exhaustion = 0.7f;
	Do(_master, k_LookForeverRow, false);
	ASSERT_TRUE(Mind(_master).learnt.has_value());
	const auto rested = [this] {
		const auto* care = World().TryGet<const TykeCare>(_master);
		return care != nullptr && care->rested.has_value();
	};
	for (const auto stage : {creature_watching::MimicStage::Notice, creature_watching::MimicStage::CopyAction})
	{
		Mind(_master).learnt->mimicry = creature_watching::Mimicry {.stage = stage, .limit = 1};
		Decide(_master);
		EXPECT_FALSE(rested());
	}
	Mind(_master).learnt->mimicry = creature_watching::Mimicry {.stage = creature_watching::MimicStage::CopyDesire, .limit = 1};
	Decide(_master);
	EXPECT_TRUE(rested());
}

TEST_F(IsleCreatureTurn, AMasterWithAForcedPlanGivesCare)
{
	World().Get<CreatureNeeds>(_tyke).needs.exhaustion = 0.7f;
	Do(_master, k_LookForeverRow, true);
	Decide(_master);
	const auto* care = World().TryGet<const TykeCare>(_master);
	ASSERT_NE(care, nullptr);
	EXPECT_TRUE(care->rested.has_value());
}

TEST_F(IsleCreatureTurn, ATykeOfNobodyStopsItsCopyAfterTheTimeout)
{
	const auto grown = Make({200.0f, 0.0f, 200.0f});
	for (const auto creature : {_tyke, grown})
	{
		World().Get<Creature>(creature).owner = PlayerNames::NEUTRAL;
		Mind(creature).turnsWithoutOwnPlan = 100000;
		Mind(creature).ownPlanSinceStop = false;
		Mind(creature).learnt->mimicry = creature_watching::Mimicry {.limit = 1};
		_minds->MindTurnStart(creature);
		_minds->MindTurn(creature);
	}
	EXPECT_FALSE(Mind(_tyke).learnt->mimicry.has_value());
	EXPECT_TRUE(Mind(grown).learnt->mimicry.has_value());
}

TEST_F(IsleCreatureTurn, ATakeFromTheHandKeepsTheCreatureFromAFaintOnlyInCreatureIsle)
{
	Do(_master, k_TakeRow, true);
	EXPECT_TRUE(_minds->TakeStopsFaint(_master));
	EXPECT_FALSE(_minds->TakeStopsFaint(_tyke));
	EXPECT_FALSE(MakeMinds(edition::Edition::Base)->TakeStopsFaint(_master));
	// The creature does the take to its end: the faint of this turn goes, and the plan stays
	World().Get<CreatureNeeds>(_master).faint = creature_physiology::Faint::Starving;
	_minds->MindTurnStart(_master);
	_minds->MindTurn(_master);
	_minds->DesiresTurn(_master);
	EXPECT_FALSE(World().Get<const CreatureNeeds>(_master).faint.has_value());
	EXPECT_TRUE(Mind(_master).planActive);
	EXPECT_FALSE(creature_mind::IsUnconscious(Mind(_master).idle));
}

TEST_F(IsleCreatureTurn, AForcedPlanThatStartsAgainAfterAHoldStaysForcedOnlyInCreatureIsle)
{
	for (const auto edition : {edition::Edition::Base, edition::Edition::CreatureIsle})
	{
		_minds = MakeMinds(edition);
		Do(_master, k_LookForeverRow, true);
		Mind(_master).forcedPlanCounts = true;
		Mind(_master).heldSinceRestart = true;
		const auto serial = Mind(_master).idle.serial;
		_minds->MindTurnStart(_master);
		_minds->MindTurn(_master);
		ASSERT_FALSE(Mind(_master).heldSinceRestart);
		ASSERT_NE(Mind(_master).idle.serial, serial);
		EXPECT_TRUE(Mind(_master).planActive);
		EXPECT_EQ(Mind(_master).planForced, edition == edition::Edition::CreatureIsle);
		EXPECT_FALSE(Mind(_master).forcedPlanCounts);
	}
}

// NOLINTEND(cppcoreguidelines-avoid-non-const-global-variables)
