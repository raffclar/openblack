/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <chrono>
#include <optional>

namespace openblack::frame_pace
{

/// The time between two refreshes of a 60 Hz screen
inline constexpr std::chrono::duration<float, std::milli> k_StepInterval {1000.0f / 60.0f};
/// A step can come up to half a refresh before its refresh. Thus at a 60 Hz screen, where the frames take 16, 17 and 17
/// whole milliseconds, each frame steps.
inline constexpr std::chrono::duration<float, std::milli> k_Early = k_StepInterval * 0.5f;

/// When an effect the game moved on once a frame moves on. The game drew its frames at the screen's refresh (it waits
/// for the vertical sync by default, at the display's default rate), so such an effect stepped once a frame, 60 times a
/// second. If it stepped every frame at hundreds of frames a second, it would look different. Thus it steps at most
/// once a frame and 60 times a second, and each step takes the game time of one refresh. Slower frames step once each
/// with their own game time, as the game's did.
struct Pace
{
	/// The time between steps at the screen's refresh
	static constexpr std::chrono::duration<float, std::milli> k_StepInterval = frame_pace::k_StepInterval;

	/// The real time since the refresh of the last step. It is less than zero when the last step came before its
	/// refresh.
	std::chrono::duration<float, std::milli> sinceStep {0.0f};
	/// The game time that the steps did not take. It is less than zero when a step took the game time to its refresh
	/// before that time went.
	std::chrono::milliseconds gameSinceStep {0};

	/// Gives the values that a saved game keeps to a visitor
	template <typename Self, typename Visitor>
	static void VisitSaved(Self& self, Visitor&& visit)
	{
		visit(self.sinceStep, self.gameSinceStep);
	}
};

/// Whether an effect steps after a frame of this real time. `sinceStep` is the real time since the refresh of the last
/// step, which the frame adds to. The rules are these:
/// - The effect steps when the time is half a refresh or more, at most once a frame.
/// - A frame of one refresh or more steps it, and the time starts again from zero.
/// - A shorter frame keeps the time past the refresh, or the time to the refresh as a value less than zero. Thus the
///   steps keep to 60 a second at all higher frame rates.
[[nodiscard]] bool Due(std::chrono::duration<float, std::milli>& sinceStep,
                       std::chrono::duration<float, std::milli> frameRealTime);
/// The game time an effect moves on by after a frame of this real and game time: none in a frame that does not step.
/// Each step takes the whole milliseconds of game time to its refresh. Thus at all frame rates above 60 a second, the
/// steps take 16 or 17 ms at the normal speed, as at 60. A frame of one refresh or more takes all the game time that
/// the steps did not take.
[[nodiscard]] std::chrono::milliseconds Step(std::chrono::duration<float, std::milli>& sinceStep,
                                             std::chrono::milliseconds& gameSinceStep, std::chrono::milliseconds frameRealTime,
                                             std::chrono::milliseconds frameGameTime);
/// The same as Step, but nothing in a frame that does not step. Thus a step of no game time, as while the game is
/// paused, is not the same as no step.
[[nodiscard]] std::optional<std::chrono::milliseconds> StepIfDue(Pace& pace, std::chrono::milliseconds frameRealTime,
                                                                 std::chrono::milliseconds frameGameTime);

/// The same as the Step above, with the times of a Pace. The real time is the time that the paces count
/// (TimeSystemInterface::GetFramePaceTime), not the frame's real time.
[[nodiscard]] std::chrono::milliseconds Step(Pace& pace, std::chrono::milliseconds frameRealTime,
                                             std::chrono::milliseconds frameGameTime);
/// Whether an effect that the game made once a frame steps after a frame of this real time. Use it for an effect that
/// steps while the game is paused too, such as the splashes that the rain makes.
[[nodiscard]] bool Due(Pace& pace, std::chrono::milliseconds frameRealTime);

/// The time of a frame or a step in seconds, as the game gets it: the whole milliseconds times a thousandth. The game does
/// not divide by a thousand, and that division gives a different result for about half of the values.
[[nodiscard]] constexpr float Seconds(std::chrono::duration<float, std::milli> gameTime)
{
	constexpr float k_SecondsPerMillisecond = 0.001f;
	return gameTime.count() * k_SecondsPerMillisecond;
}

} // namespace openblack::frame_pace
