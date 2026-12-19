/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureMouth.h"

#include <cmath>

namespace openblack::creature_mouth
{

namespace
{
constexpr double k_Half = 0.5;
} // namespace

float Opening(const std::array<float, 3>& weights)
{
	// The game adds the weights at a higher precision. The two halves are exact, so only the sum rounds.
	const double opening = ((static_cast<double>(weights[1]) * k_Half) + static_cast<double>(weights[0])) * k_Half;
	// A value that is not a number fails both tests and gives a closed mouth
	if (!(opening > 0.0))
	{
		return 0.0f;
	}
	if (!(opening < 1.0))
	{
		return 1.0f;
	}
	return static_cast<float>(opening);
}

size_t Frame(float opening, size_t frameCount)
{
	if (frameCount == 0)
	{
		return 0;
	}
	const auto last = static_cast<double>(frameCount - 1);
	return static_cast<size_t>(std::trunc(last * static_cast<double>(opening)));
}

bool LineEnded(std::optional<int64_t> positionMs, float secondsSinceStart)
{
	return (!positionMs.has_value() || *positionMs < 0) && secondsSinceStart > k_EndAfterSeconds;
}

float Measure(const Recording& recording, float positionSeconds, float stepSeconds, std::span<float> spectrum)
{
	if (recording.samples.empty() || recording.sampleRate <= 0)
	{
		return 0.0f;
	}
	// Each measure starts from a closed mouth, as the game does
	audio::lip_sync::Key key {};
	audio::lip_sync::UpdateKey(audio::lip_sync::Settings {}, key, stepSeconds, positionSeconds, recording.samples,
	                           recording.frames, recording.sampleRate, spectrum);
	return Opening(key.weights);
}

} // namespace openblack::creature_mouth
