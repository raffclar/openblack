/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <optional>
#include <span>

// The moves of the dolphin of Creature Isle and the clips that they play. The dolphin has six moves. Each move has a
// clip, and it can have a clip that plays when the dolphin starts the move and a clip that plays when the dolphin stops
// it. Pure functions, tested on their own.

namespace openblack::animals::dolphin_moves
{

/// The six moves of the dolphin
enum class Move : uint8_t
{
	/// The dolphin rests at the surface and moves its head up and down
	HeadBob,
	Swim,
	Glide,
	/// The dolphin stands on its tail
	OnTail,
	Somersault,
	/// The dolphin turns round
	TurnRound,
};

/// What the clip that plays now is for
enum class Phase : uint8_t
{
	/// The clip of the move
	Move,
	/// The clip that plays when the dolphin stops its last move
	Leave,
	/// The clip that plays when the dolphin starts its move
	Enter,
};

/// A clip number that names no clip
inline constexpr int32_t k_NoClip = -1;

/// The clips of one move, as numbers of the animation pack of Creature Isle
struct MoveClips
{
	int32_t move;
	int32_t enter;
	int32_t leave;
};

/// The clips of the six moves in the data of Creature Isle. No move has a clip to enter or to leave it, so the dolphin
/// changes from one clip to the next at once.
inline constexpr std::array<MoveClips, 6> k_Moves {{
    {.move = 5, .enter = k_NoClip, .leave = k_NoClip},  // the head bob
    {.move = 7, .enter = k_NoClip, .leave = k_NoClip},  // the swim
    {.move = 8, .enter = k_NoClip, .leave = k_NoClip},  // the glide
    {.move = 6, .enter = k_NoClip, .leave = k_NoClip},  // on the tail
    {.move = 0, .enter = k_NoClip, .leave = k_NoClip},  // the somersault
    {.move = 10, .enter = k_NoClip, .leave = k_NoClip}, // the turn
}};

/// What a dolphin keeps of its move
struct State
{
	Move move {Move::HeadBob};
	Phase phase {Phase::Move};
	/// The milliseconds since the dolphin started its move
	uint32_t msInMove {0};
};

/// The state after a change of move and the clip that starts to play
struct Change
{
	State state;
	int32_t clip;
};

/// The dolphin changes to another move. It plays the clip that leaves the last move, or else the clip that enters the
/// next move, or else the clip of the next move. The time in the move starts again.
[[nodiscard]] constexpr Change ChangeMove(const State& state, Move next, std::span<const MoveClips> moves)
{
	const auto& last = moves[static_cast<size_t>(state.move)];
	const auto& coming = moves[static_cast<size_t>(next)];
	if (last.leave != k_NoClip)
	{
		return {.state = {.move = next, .phase = Phase::Leave, .msInMove = 0}, .clip = last.leave};
	}
	if (coming.enter != k_NoClip)
	{
		return {.state = {.move = next, .phase = Phase::Enter, .msInMove = 0}, .clip = coming.enter};
	}
	return {.state = {.move = next, .phase = Phase::Move, .msInMove = 0}, .clip = coming.move};
}

/// The result of one turn of the dolphin
struct Turn
{
	State state;
	/// The clip that starts to play in this turn, if one starts
	std::optional<int32_t> clip;
	/// Whether the move does its own work in this turn
	bool moveRuns;
};

/// One turn of the dolphin. The time in the move grows by the length of the turn. While the clip that leaves or enters a
/// move plays, the move waits. When the leave clip ends, the enter clip plays and the move waits one more turn, or the
/// clip of the move plays. When the enter clip ends, the clip of the move plays. The move does its work in the same turn.
[[nodiscard]] constexpr Turn StepTurn(const State& state, uint32_t turnMs, bool clipEnded, std::span<const MoveClips> moves)
{
	auto next = state;
	next.msInMove += turnMs;
	const auto& clips = moves[static_cast<size_t>(state.move)];
	switch (state.phase)
	{
	case Phase::Move:
		return {.state = next, .clip = std::nullopt, .moveRuns = true};
	case Phase::Leave:
		if (!clipEnded)
		{
			return {.state = next, .clip = std::nullopt, .moveRuns = false};
		}
		if (clips.enter != k_NoClip)
		{
			next.phase = Phase::Enter;
			return {.state = next, .clip = clips.enter, .moveRuns = false};
		}
		next.phase = Phase::Move;
		return {.state = next, .clip = clips.move, .moveRuns = true};
	case Phase::Enter:
		if (!clipEnded)
		{
			return {.state = next, .clip = std::nullopt, .moveRuns = false};
		}
		next.phase = Phase::Move;
		return {.state = next, .clip = clips.move, .moveRuns = true};
	}
	return {.state = next, .clip = std::nullopt, .moveRuns = true};
}

/// The clip that the dolphin's body starts to play when the dolphin asks for a clip. A negative number does nothing. A
/// number past the clips of the pack gives the first clip of the pack. Nothing starts when the clip plays already.
[[nodiscard]] constexpr std::optional<int32_t> ClipToStart(int32_t asked, int32_t playing, uint32_t packClipCount)
{
	if (asked < 0)
	{
		return std::nullopt;
	}
	const auto clip = static_cast<uint32_t>(asked) >= packClipCount ? 0 : asked;
	if (clip == playing)
	{
		return std::nullopt;
	}
	return clip;
}

} // namespace openblack::animals::dolphin_moves
