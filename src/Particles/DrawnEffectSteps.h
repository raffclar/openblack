/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <algorithm>
#include <chrono>
#include <iterator>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>

#include "Common/FramePace.h"

/// When the effects that the land's draw moves on take a step. The game moves some effects on in the draw of the thing
/// that has them, by the game time of the frame: such as the pool of a teleport stone, the swirl of a miracle dispenser,
/// the glints of a scroll and the symbols over a village centre.
/// Such an effect takes a step only in a frame that draws its thing. Its random numbers are only this computer's, so its
/// steps do not change the world.
namespace openblack::particles::drawn_steps
{

/// The game time by which the effects that the land draws move on after a frame, none in a frame where they do not step.
/// They step no more often than 60 times a second, and each step takes all the game time since the last. In a frame
/// that does not draw the land, a step that is due does not occur and its game time is lost, as in the game.
[[nodiscard]] inline std::optional<std::chrono::milliseconds> StepTime(frame_pace::Pace& pace,
                                                                       std::chrono::milliseconds frameRealTime,
                                                                       std::chrono::milliseconds frameGameTime, bool landDrawn)
{
	pace.gameSinceStep += frameGameTime;
	if (!frame_pace::Due(pace, frameRealTime))
	{
		return std::nullopt;
	}
	const auto step = std::exchange(pace.gameSinceStep, std::chrono::milliseconds {0});
	if (!landDrawn)
	{
		return std::nullopt;
	}
	return step;
}

/// The game time of a frame in seconds, as the game gets it: the whole milliseconds times a thousandth. This result is
/// not always equal to a division by a thousand.
[[nodiscard]] inline float FrameSeconds(std::chrono::duration<float, std::milli> frameGameTime)
{
	return frame_pace::Seconds(frameGameTime);
}

/// The same steps as StepTime, in seconds as the game gets them: the whole milliseconds times a thousandth
[[nodiscard]] inline std::optional<float> StepSeconds(frame_pace::Pace& pace, std::chrono::milliseconds frameRealTime,
                                                      std::chrono::milliseconds frameGameTime, bool landDrawn)
{
	const auto step = StepTime(pace, frameRealTime, frameGameTime, landDrawn);
	if (!step.has_value())
	{
		return std::nullopt;
	}
	return frame_pace::Seconds(*step);
}

/// The seconds by which an effect moves on after a frame, for an effect that the game moves on by a whole turn's time
/// in each frame that draws it, such as the symbols of belief over a village centre: also while the game is paused, and
/// faster or slower with the frame rate. It steps no more often than 60 times a second, and not in a frame that does not
/// draw the land.
[[nodiscard]] inline std::optional<float> TurnStepSeconds(frame_pace::Pace& pace, std::chrono::milliseconds frameRealTime,
                                                          std::chrono::milliseconds turn, bool landDrawn)
{
	if (!frame_pace::Due(pace, frameRealTime) || !landDrawn)
	{
		return std::nullopt;
	}
	return static_cast<float>(turn.count()) * 0.001f;
}

/// How far between its last two steps the draw shows an effect. Most effects show the share of the turn that the frame
/// is at. An effect that its draw shows at its last step, as the seed over an icon does, shows all of the last step.
[[nodiscard]] constexpr float DrawFraction(bool atLastStep, float turnFraction)
{
	return atLastStep ? 1.0f : turnFraction;
}

/// The order in which the frame draws some things, such as the stones or the dispensers. With a camera and a land the
/// frame draws the things of the land's list in the list's order, the nearest blocks first, then the things that are
/// not on the list's blocks. Without a camera or a land it draws every thing, in the given order.
/// `onBlocks(thing)` tells whether a thing is on the land's blocks, so that the list decides whether the frame draws it.
template <typename OnBlocks>
[[nodiscard]] std::vector<entt::entity> DrawOrder(std::span<const entt::entity> list, std::span<const entt::entity> things,
                                                  bool listDecides, OnBlocks&& onBlocks)
{
	if (!listDecides)
	{
		return {things.begin(), things.end()};
	}
	std::vector<entt::entity> order;
	order.reserve(things.size());
	// The list can hold many thousands of things. A sorted copy of the things lets each listed thing find its match in
	// a binary search, and the order stays the order of the list.
	std::vector<entt::entity> sorted(things.begin(), things.end());
	std::ranges::sort(sorted);
	std::ranges::copy_if(list, std::back_inserter(order),
	                     [&sorted](entt::entity listed) { return std::ranges::binary_search(sorted, listed); });
	std::ranges::copy_if(things, std::back_inserter(order), [&onBlocks](entt::entity thing) { return !onBlocks(thing); });
	return order;
}

/// The things that the frame does not draw: the things that are not in the draw order. The effects of these things do
/// not show in the frame, because only the draw of a thing shows its effects.
[[nodiscard]] inline std::vector<entt::entity> LeftOut(std::span<const entt::entity> things,
                                                       std::span<const entt::entity> order)
{
	std::vector<entt::entity> left;
	std::ranges::copy_if(things, std::back_inserter(left),
	                     [order](entt::entity thing) { return std::ranges::find(order, thing) == order.end(); });
	return left;
}

} // namespace openblack::particles::drawn_steps
