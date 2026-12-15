/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FramePace.h"

#include <cmath>
#include <cstdint>

#include <algorithm>

namespace openblack::frame_pace
{

bool Due(std::chrono::duration<float, std::milli>& sinceStep, std::chrono::duration<float, std::milli> frameRealTime)
{
	sinceStep += frameRealTime;
	if (sinceStep < k_StepInterval - k_Early)
	{
		return false;
	}
	if (frameRealTime >= k_StepInterval)
	{
		// A slow frame steps once, and it leaves no steps owed
		sinceStep = std::chrono::duration<float, std::milli> {0.0f};
	}
	else
	{
		sinceStep -= k_StepInterval;
	}
	return true;
}

namespace
{
std::optional<std::chrono::milliseconds> StepDue(std::chrono::duration<float, std::milli>& sinceStep,
                                                 std::chrono::milliseconds& gameSinceStep,
                                                 std::chrono::milliseconds frameRealTime,
                                                 std::chrono::milliseconds frameGameTime)
{
	gameSinceStep += frameGameTime;
	if (!Due(sinceStep, std::chrono::duration<float, std::milli>(frameRealTime)))
	{
		return std::nullopt;
	}
	// The game time that the frame spent after the refresh of the step stays for the next step. When the step came
	// before its refresh, the step also takes the game time to the refresh.
	float afterRefresh = 0.0f;
	if (frameRealTime.count() > 0)
	{
		afterRefresh =
		    sinceStep.count() * static_cast<float>(frameGameTime.count()) / static_cast<float>(frameRealTime.count());
	}
	const auto toRefresh = static_cast<int64_t>(std::floor(static_cast<float>(gameSinceStep.count()) - afterRefresh));
	const std::chrono::milliseconds step {std::max<int64_t>(toRefresh, 0)};
	gameSinceStep -= step;
	return step;
}
} // namespace

std::chrono::milliseconds Step(std::chrono::duration<float, std::milli>& sinceStep, std::chrono::milliseconds& gameSinceStep,
                               std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime)
{
	return StepDue(sinceStep, gameSinceStep, frameRealTime, frameGameTime).value_or(std::chrono::milliseconds {0});
}

std::optional<std::chrono::milliseconds> StepIfDue(Pace& pace, std::chrono::milliseconds frameRealTime,
                                                   std::chrono::milliseconds frameGameTime)
{
	return StepDue(pace.sinceStep, pace.gameSinceStep, frameRealTime, frameGameTime);
}

std::chrono::milliseconds Step(Pace& pace, std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime)
{
	return Step(pace.sinceStep, pace.gameSinceStep, frameRealTime, frameGameTime);
}

bool Due(Pace& pace, std::chrono::milliseconds frameRealTime)
{
	return Due(pace.sinceStep, std::chrono::duration<float, std::milli>(frameRealTime));
}

} // namespace openblack::frame_pace
