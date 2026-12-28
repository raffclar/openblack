/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <array>
#include <iterator>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureDiceGame.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureKindAgendas.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/CreatureSubStates.h"

using namespace openblack;
using namespace openblack::creature_dice_game;
using creature_mind::ObjectOrder;
using creature_mind::Step;
using creature_sub_states::SubState;
namespace plan_actions = openblack::creature_plan_actions;

namespace
{
constexpr uint32_t k_Die = 7;
constexpr Player k_Self {.creature = 1, .point = {100.0f, 200.0f}, .height = 10.0f};
constexpr Player k_Friend {.creature = 2, .point = {130.0f, 210.0f}, .height = 20.0f};

/// A source of draws that gives one number, and keeps the range of each draw
struct Draws
{
	uint32_t number {0};
	std::vector<uint32_t> ranges;

	[[nodiscard]] creature_mind::Random Source()
	{
		return [this](uint32_t range) {
			ranges.push_back(range);
			return number % range;
		};
	}
};

std::vector<Step::Kind> KindsOf(const std::vector<Step>& agenda)
{
	std::vector<Step::Kind> kinds;
	std::ranges::transform(agenda, std::back_inserter(kinds), &Step::kind);
	return kinds;
}

creature_mind::IdleMind Responding()
{
	creature_mind::IdleMind mind;
	mind.agenda = {{.kind = Step::Kind::RespondToDie, .object = k_Die}, {.kind = Step::Kind::Wait, .seconds = 9.0f}};
	return mind;
}
} // namespace

TEST(CreatureDiceGame, TheCreatureThrowsOneToFourTimes)
{
	for (uint32_t draw = 0; draw < k_MostThrows; ++draw)
	{
		Draws draws {.number = draw};
		EXPECT_EQ(Throws(draws.Source()), draw + 1);
		EXPECT_EQ(draws.ranges, std::vector<uint32_t> {4u});
	}
}

TEST(CreatureDiceGame, ASixIsHappyAndEachOtherFaceIsNot)
{
	constexpr std::array<size_t, 10> k_Happy {55, 55, 55, 55, 55, 55, 220, 220, 218, 218};
	constexpr std::array<size_t, 10> k_Sad {56, 56, 56, 56, 56, 56, 219, 219, 53, 53};
	for (uint32_t draw = 0; draw < k_ReactionLots; ++draw)
	{
		SCOPED_TRACE(draw);
		Draws draws {.number = draw};
		EXPECT_EQ(ReactionTo(6, draws.Source()), k_Happy.at(draw));
		for (const int32_t face : {-1, 1, 2, 3, 4, 5})
		{
			EXPECT_EQ(ReactionTo(face, draws.Source()), k_Sad.at(draw));
		}
		EXPECT_TRUE(std::ranges::all_of(draws.ranges, [](uint32_t range) { return range == 10u; }));
	}
}

TEST(CreatureDiceGame, AThrowAloneHasFiveSteps)
{
	Draws draws;
	const auto agenda = PlayAlone(k_Self, k_Die, draws.Source());
	ASSERT_EQ(KindsOf(agenda), (std::vector {Step::Kind::Object, Step::Kind::Object, Step::Kind::WatchFlying,
	                                         Step::Kind::WaitInMap, Step::Kind::RespondToDie}));
	EXPECT_EQ(agenda[0].order.kind, ObjectOrder::Kind::PickUp);
	EXPECT_EQ(agenda[0].order.object, k_Die);
	EXPECT_EQ(agenda[1].order.kind, ObjectOrder::Kind::Throw);
	EXPECT_FALSE(agenda[1].order.object.has_value());
	// The place is 0.8 of the height of the creature further along both axes
	EXPECT_NEAR(agenda[1].order.point.x, 108.0f, 0.01f);
	EXPECT_NEAR(agenda[1].order.point.y, 208.0f, 0.01f);
	EXPECT_EQ(agenda[2].face, creature_face::Cue::Amazed);
	EXPECT_EQ(creature_mind::SubStateOf(agenda[4]), SubState::RespondToDie);
	EXPECT_EQ(creature_mind::MainStep(agenda), 2u);
	// The game draws only the number of throws
	EXPECT_EQ(draws.ranges.size(), 1u);
}

TEST(CreatureDiceGame, TheMainStepIsInTheLastThrow)
{
	Draws draws {.number = 3};
	const auto agenda = PlayAlone(k_Self, k_Die, draws.Source());
	EXPECT_EQ(agenda.size(), 20u);
	EXPECT_EQ(creature_mind::MainStep(agenda), 17u);
	EXPECT_EQ(std::ranges::count(agenda, true, &Step::main), 1);
}

TEST(CreatureDiceGame, AHandThatIsFullAtTheStartNeverPicksTheDieUp)
{
	Draws draws {.number = 1};
	auto self = k_Self;
	self.handFull = true;
	const auto agenda = PlayAlone(self, k_Die, draws.Source());
	ASSERT_EQ(agenda.size(), 8u);
	EXPECT_TRUE(std::ranges::none_of(agenda, [](const Step& step) {
		return step.kind == Step::Kind::Object && step.order.kind == ObjectOrder::Kind::PickUp;
	}));
}

TEST(CreatureDiceGame, TheFriendGetsTheSameStepsAsOrdersWithNoQuestion)
{
	Draws draws;
	const auto agenda = PlayWithFriend(k_Self, k_Friend, k_Die, draws.Source());
	ASSERT_EQ(agenda.size(), 10u);
	for (size_t i = 0; i < 5; ++i)
	{
		SCOPED_TRACE(i);
		const auto& order = agenda[i + 5];
		EXPECT_EQ(order.kind, Step::Kind::OrderUnasked);
		EXPECT_EQ(creature_mind::SubStateOf(order), SubState::OrderCreature);
		EXPECT_EQ(order.object, k_Friend.creature);
		ASSERT_NE(order.ordered, nullptr);
		EXPECT_EQ(order.ordered->kind, agenda[i].kind);
		// The look and the face are of the creature that gives the order
		EXPECT_FALSE(order.ordered->gaze.has_value());
		EXPECT_EQ(order.ordered->face, creature_face::Cue::None);
		EXPECT_EQ(order.face, agenda[i].face);
		EXPECT_TRUE(order.gaze.has_value());
	}
	// The friend throws from where it stands, by its own height
	EXPECT_NEAR(agenda[6].ordered->order.point.x, 146.0f, 0.01f);
	EXPECT_NEAR(agenda[6].ordered->order.point.y, 226.0f, 0.01f);
	EXPECT_EQ(creature_mind::MainStep(agenda), 2u);
}

TEST(CreatureDiceGame, AFriendWithAFullHandGetsNoOrderToPickUp)
{
	Draws draws {.number = 3};
	auto friendly = k_Friend;
	friendly.handFull = true;
	EXPECT_EQ(PlayWithFriend(k_Self, friendly, k_Die, draws.Source()).size(), 36u);
	EXPECT_EQ(PlayWithFriend(k_Self, k_Friend, k_Die, draws.Source()).size(), 40u);
}

TEST(CreatureDiceGame, TheOrderGoesOutUnasked)
{
	Draws draws;
	creature_mind::IdleMind mind;
	mind.agenda = PlayWithFriend(k_Self, k_Friend, k_Die, draws.Source());
	mind.step = 9;
	const auto commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f}, draws.Source());
	ASSERT_TRUE(commands.order.has_value());
	EXPECT_TRUE(commands.order->unasked);
	EXPECT_EQ(commands.order->partner, k_Friend.creature);
	ASSERT_NE(commands.order->step, nullptr);
	EXPECT_EQ(commands.order->step->kind, Step::Kind::RespondToDie);
	EXPECT_EQ(mind.step, 10u);

	creature_mind::IdleMind partner;
	partner.agenda = {{.kind = Step::Kind::Order, .object = 2u, .ordered = std::make_shared<const Step>()}};
	const auto asked = creature_mind::Think(partner, creature_mind::Senses {.seconds = 0.1f}, draws.Source());
	ASSERT_TRUE(asked.order.has_value());
	EXPECT_FALSE(asked.order->unasked);
}

TEST(CreatureDiceGame, TheResponsePlaysTheMoveOfTheFace)
{
	Draws draws;
	auto mind = Responding();
	auto commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f, .dieFace = 6}, draws.Source());
	EXPECT_EQ(commands.playOnce, 55u);
	// The move, then the side of the body
	EXPECT_EQ(draws.ranges, (std::vector<uint32_t> {10u, 2u}));
	commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f, .bodyBusy = true}, draws.Source());
	EXPECT_EQ(mind.step, 0u);
	commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f}, draws.Source());
	EXPECT_EQ(mind.step, 1u);

	auto sad = Responding();
	commands = creature_mind::Think(sad, creature_mind::Senses {.seconds = 0.1f, .dieFace = 3}, draws.Source());
	EXPECT_EQ(commands.playOnce, 56u);
}

TEST(CreatureDiceGame, TheResponseWaitsForAnActionWithNoDraw)
{
	Draws draws;
	auto mind = Responding();
	const auto commands =
	    creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f, .bodyBusy = true, .dieFace = 6}, draws.Source());
	EXPECT_FALSE(commands.playOnce.has_value());
	EXPECT_FALSE(mind.stepStarted);
	EXPECT_TRUE(draws.ranges.empty());
}

TEST(CreatureDiceGame, ABodyThatOnlyMovesRefusesTheMoveThatItDraws)
{
	Draws draws;
	auto mind = Responding();
	const auto commands = creature_mind::Think(
	    mind, creature_mind::Senses {.seconds = 0.1f, .bodyBusy = true, .onlyMoves = true, .dieFace = 6}, draws.Source());
	EXPECT_FALSE(commands.playOnce.has_value());
	EXPECT_FALSE(mind.stepStarted);
	EXPECT_EQ(draws.ranges, (std::vector<uint32_t> {10u, 2u}));
}

TEST(CreatureDiceGame, AThingThatIsNotADieEndsTheAgenda)
{
	Draws draws;
	auto mind = Responding();
	const auto commands = creature_mind::Think(mind, creature_mind::Senses {.seconds = 0.1f}, draws.Source());
	EXPECT_FALSE(commands.playOnce.has_value());
	EXPECT_TRUE(mind.gaveUp);
}

TEST(CreatureDiceGame, TheActionsNeedADieOfAGame)
{
	const auto* alone = plan_actions::For("SinglePlayerDiceGame");
	const auto* both = plan_actions::For("TwoPlayerDiceGame");
	ASSERT_NE(alone, nullptr);
	ASSERT_NE(both, nullptr);
	EXPECT_EQ(alone->target, plan_actions::Target::Die);
	EXPECT_EQ(both->target, plan_actions::Target::Creature);
	EXPECT_EQ(both->use, plan_actions::Target::Die);

	Draws draws;
	plan_actions::Situation situation {.self = k_Self.creature};
	situation.instrument = k_Die;
	situation.friendly = plan_actions::Situation::Friend {.point = k_Friend.point, .height = k_Friend.height};
	EXPECT_FALSE(plan_actions::Agenda(*alone, k_Die, {}, situation, draws.Source()).has_value());
	EXPECT_FALSE(plan_actions::Agenda(*both, k_Friend.creature, {}, situation, draws.Source()).has_value());
	situation.dieOfGame = true;
	const auto game = plan_actions::Agenda(*alone, k_Die, {}, situation, draws.Source());
	ASSERT_TRUE(game.has_value());
	EXPECT_EQ(game->size(), 5u);
	const auto together = plan_actions::Agenda(*both, k_Friend.creature, {}, situation, draws.Source());
	ASSERT_TRUE(together.has_value());
	EXPECT_EQ(together->size(), 10u);
	situation.friendly.reset();
	EXPECT_FALSE(plan_actions::Agenda(*both, k_Friend.creature, {}, situation, draws.Source()).has_value());
}
