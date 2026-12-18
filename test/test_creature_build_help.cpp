/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Creature/CreatureBuildHelp.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/CreatureSubStates.h"

using namespace openblack;
using namespace openblack::creature_build_help;
using creature_mind::Movement;
using creature_mind::Step;
namespace plan_actions = openblack::creature_plan_actions;

namespace
{
uint32_t BuildHelpFirst(uint32_t /*range*/)
{
	return 0;
}
} // namespace

TEST(CreatureBuildHelp, OnlyCreatureIsleHasAnAgendaAndOnlookersThatLearn)
{
	EXPECT_EQ(RuleOf(edition::Edition::Base), (Rule {.agenda = Agenda::None, .onlookersSeeSkill = false}));
	EXPECT_EQ(RuleOf(edition::Edition::CreatureIsle), (Rule {.agenda = Agenda::FaceThenBuild, .onlookersSeeSkill = true}));
	EXPECT_FALSE(HelpBuildHouse(Agenda::None, 7).has_value());
}

TEST(CreatureBuildHelp, TheCreatureTurnsCastsUpForThreeSecondsAndBuilds)
{
	const auto agenda = HelpBuildHouse(Agenda::FaceThenBuild, 7);
	ASSERT_TRUE(agenda.has_value());
	ASSERT_EQ(agenda->size(), 3);
	const auto& turn = (*agenda)[0];
	EXPECT_EQ(turn.kind, Step::Kind::Move);
	EXPECT_EQ(turn.movement.kind, Movement::Kind::TurnToFaceObject);
	EXPECT_EQ(turn.movement.object, 7u);
	EXPECT_FLOAT_EQ(turn.seconds, 0.1f);
	ASSERT_TRUE(turn.gaze.has_value());
	EXPECT_EQ(turn.gaze->object, 7u);
	const auto& cast = (*agenda)[1];
	EXPECT_EQ(cast.kind, Step::Kind::Static);
	EXPECT_EQ(cast.sequence, (std::array<size_t, 3> {43, 44, 45}));
	EXPECT_FLOAT_EQ(cast.seconds, 3.0f);
	const auto& build = (*agenda)[2];
	EXPECT_EQ(build.kind, Step::Kind::Build);
	EXPECT_EQ(build.object, 7u);
	EXPECT_FALSE(build.main);
	// The step that builds is the game's build step, and it needs empty hands
	EXPECT_EQ(creature_mind::SubStateOf(build), creature_sub_states::SubState::Build);
	EXPECT_EQ(creature_mind::HandsNeededFor(build), creature_mind::HandsNeed::Free);
}

TEST(CreatureBuildHelp, TheActionActsOnABuildingThatGoesUp)
{
	const auto* executor = plan_actions::For("HelpBuildHouse");
	ASSERT_NE(executor, nullptr);
	EXPECT_EQ(executor->target, plan_actions::Target::BuildingBeingBuilt);
	EXPECT_EQ(executor->build, plan_actions::Build::HelpBuildHouse);
	// The base game gives the action no steps. Creature Isle gives its three steps.
	plan_actions::Situation situation;
	EXPECT_FALSE(plan_actions::Agenda(*executor, 7u, {}, situation, BuildHelpFirst, std::nullopt).has_value());
	situation.buildHelp = Agenda::FaceThenBuild;
	const auto agenda = plan_actions::Agenda(*executor, 7u, {}, situation, BuildHelpFirst, std::nullopt);
	ASSERT_TRUE(agenda.has_value());
	EXPECT_EQ(agenda->size(), 3);
}

TEST(CreatureBuildHelp, TheBuildStepIsDoneAtOnce)
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::Build, .object = 5}};
	const auto commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f}, BuildHelpFirst);
	EXPECT_EQ(mind.step, 1u);
	EXPECT_EQ(commands.build, 5u);
}

TEST(CreatureBuildHelp, TheShareIsTheWoodOverTheWorthOfTheBuilding)
{
	EXPECT_FLOAT_EQ(ShareOfWood(50, 200.0f), 0.25f);
	EXPECT_FLOAT_EQ(ShareOfWood(0, 200.0f), 0.0f);
	EXPECT_FLOAT_EQ(ShareOfWood(50, 0.0f), 0.0f);
}

TEST(CreatureBuildHelp, AnOnlookerThatSeesTheBuildingLearnsUnlessItKnowsOrBuilds)
{
	EXPECT_TRUE(OnlookerSeesSkill(false, true, true, false));
	EXPECT_FALSE(OnlookerSeesSkill(true, true, true, false));
	EXPECT_FALSE(OnlookerSeesSkill(false, false, true, false));
	EXPECT_FALSE(OnlookerSeesSkill(false, true, false, false));
	EXPECT_FALSE(OnlookerSeesSkill(false, true, true, true));
}
