/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>

#include <gtest/gtest.h>

#include "3D/PackNumbers.h"
#include "Animals/DolphinMoves.h"

using namespace openblack;
namespace moves = openblack::animals::dolphin_moves;

namespace
{
// Fake clips: the move clip of each move is 10 + the move, the enter clip 20 + the move, the leave clip 30 + the move
constexpr std::array<moves::MoveClips, 6> k_WithEnterAndLeave {{
    {.move = 10, .enter = 20, .leave = 30},
    {.move = 11, .enter = 21, .leave = 31},
    {.move = 12, .enter = moves::k_NoClip, .leave = moves::k_NoClip},
    {.move = 13, .enter = 23, .leave = moves::k_NoClip},
    {.move = 14, .enter = moves::k_NoClip, .leave = 34},
    {.move = 15, .enter = moves::k_NoClip, .leave = moves::k_NoClip},
}};

int32_t GameClip(int32_t packClip)
{
	return pack_numbers::GameAnimation(pack_numbers::PackNumbersOf(edition::Edition::CreatureIsle), packClip);
}
} // namespace

TEST(DolphinMoves, EachMovePlaysANewClipOfTheIsle)
{
	// The new clips of Creature Isle come after the base list, in the order of the pack. The somersault is the first.
	constexpr auto k_First = static_cast<int32_t>(pack_numbers::k_BaseAnimationCount);
	const std::array<int32_t, 6> expected {k_First + 5, k_First + 7, k_First + 8, k_First + 6, k_First, k_First + 10};
	for (size_t i = 0; i < moves::k_Moves.size(); ++i)
	{
		EXPECT_EQ(GameClip(moves::k_Moves.at(i).move), expected.at(i)) << "move " << i;
	}
}

TEST(DolphinMoves, NoMoveOfTheIsleHasAClipToEnterOrLeaveIt)
{
	for (const auto& clips : moves::k_Moves)
	{
		EXPECT_EQ(clips.enter, moves::k_NoClip);
		EXPECT_EQ(clips.leave, moves::k_NoClip);
	}
	// So a change of move plays the clip of the next move at once
	const auto change = moves::ChangeMove({.move = moves::Move::Swim}, moves::Move::OnTail, moves::k_Moves);
	EXPECT_EQ(change.clip, 6);
	EXPECT_EQ(change.state.phase, moves::Phase::Move);
}

TEST(DolphinMoves, AChangePlaysTheLeaveClipOfTheLastMoveFirst)
{
	const moves::State state {.move = moves::Move::HeadBob, .phase = moves::Phase::Move, .msInMove = 900};
	const auto change = moves::ChangeMove(state, moves::Move::Swim, k_WithEnterAndLeave);
	EXPECT_EQ(change.clip, 30);
	EXPECT_EQ(change.state.move, moves::Move::Swim);
	EXPECT_EQ(change.state.phase, moves::Phase::Leave);
	EXPECT_EQ(change.state.msInMove, 0U);
}

TEST(DolphinMoves, WithNoLeaveClipAChangePlaysTheEnterClipOfTheNextMove)
{
	const auto change = moves::ChangeMove({.move = moves::Move::Glide}, moves::Move::OnTail, k_WithEnterAndLeave);
	EXPECT_EQ(change.clip, 23);
	EXPECT_EQ(change.state.phase, moves::Phase::Enter);
}

TEST(DolphinMoves, WithNoLeaveOrEnterClipAChangePlaysTheClipOfTheNextMove)
{
	const auto change = moves::ChangeMove({.move = moves::Move::Glide}, moves::Move::TurnRound, k_WithEnterAndLeave);
	EXPECT_EQ(change.clip, 15);
	EXPECT_EQ(change.state.phase, moves::Phase::Move);
}

TEST(DolphinMoves, TheTimeInTheMoveGrowsByTheTurn)
{
	const auto turn = moves::StepTurn({.move = moves::Move::Swim, .msInMove = 100}, 50, false, k_WithEnterAndLeave);
	EXPECT_EQ(turn.state.msInMove, 150U);
	EXPECT_FALSE(turn.clip.has_value());
	EXPECT_TRUE(turn.moveRuns);
}

TEST(DolphinMoves, TheMoveWaitsWhileTheLeaveOrEnterClipPlays)
{
	for (const auto phase : {moves::Phase::Leave, moves::Phase::Enter})
	{
		const auto turn = moves::StepTurn({.move = moves::Move::Swim, .phase = phase}, 50, false, k_WithEnterAndLeave);
		EXPECT_FALSE(turn.moveRuns);
		EXPECT_FALSE(turn.clip.has_value());
		EXPECT_EQ(turn.state.phase, phase);
		EXPECT_EQ(turn.state.msInMove, 50U);
	}
}

TEST(DolphinMoves, AfterTheLeaveClipTheEnterClipPlaysAndTheMoveWaitsOneMoreTurn)
{
	const auto turn = moves::StepTurn({.move = moves::Move::Swim, .phase = moves::Phase::Leave}, 50, true, k_WithEnterAndLeave);
	EXPECT_EQ(turn.clip, 21);
	EXPECT_EQ(turn.state.phase, moves::Phase::Enter);
	EXPECT_FALSE(turn.moveRuns);
}

TEST(DolphinMoves, AfterTheLeaveClipWithNoEnterClipTheMoveClipPlaysAndTheMoveRuns)
{
	const auto turn =
	    moves::StepTurn({.move = moves::Move::Glide, .phase = moves::Phase::Leave}, 50, true, k_WithEnterAndLeave);
	EXPECT_EQ(turn.clip, 12);
	EXPECT_EQ(turn.state.phase, moves::Phase::Move);
	EXPECT_TRUE(turn.moveRuns);
}

TEST(DolphinMoves, AfterTheEnterClipTheMoveClipPlaysAndTheMoveRuns)
{
	const auto turn =
	    moves::StepTurn({.move = moves::Move::OnTail, .phase = moves::Phase::Enter}, 50, true, k_WithEnterAndLeave);
	EXPECT_EQ(turn.clip, 13);
	EXPECT_EQ(turn.state.phase, moves::Phase::Move);
	EXPECT_TRUE(turn.moveRuns);
}

TEST(DolphinMoves, ANegativeClipStartsNothing)
{
	EXPECT_FALSE(moves::ClipToStart(-1, 5, 471).has_value());
}

TEST(DolphinMoves, AClipPastThePackStartsTheFirstClip)
{
	EXPECT_EQ(moves::ClipToStart(471, 5, 471), 0);
	EXPECT_EQ(moves::ClipToStart(1000, 5, 471), 0);
}

TEST(DolphinMoves, TheClipThatPlaysDoesNotStartAgain)
{
	EXPECT_FALSE(moves::ClipToStart(5, 5, 471).has_value());
	EXPECT_FALSE(moves::ClipToStart(471, 0, 471).has_value());
	EXPECT_EQ(moves::ClipToStart(7, 5, 471), 7);
}
