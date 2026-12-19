/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <optional>
#include <span>

#include "Sound/LipSync.h"

/// In Creature Isle, the mouth of a creature moves with the line that the creature says. While the line plays, each
/// drawn frame measures the sound of the line with the lip sync of the advisors. The measure gives how far the mouth
/// opens. The mouth clip of the creature shows that opening on top of the body, in place of the face.
namespace openblack::creature_mouth
{

/// The clip of the creature that shows the mouth: its first frame is closed and its last frame is fully open
inline constexpr size_t k_MouthAnimation = 21;

/// After this time with no play position, the line counts as ended
inline constexpr float k_EndAfterSeconds = 0.5f;

/// How far the mouth opens, from 0 to 1: half of the sum of the first weight and half of the second weight. A value
/// that is not a number gives 0.
[[nodiscard]] float Opening(const std::array<float, 3>& weights);

/// The frame of the mouth clip for an opening: the opening times the last frame, cut to a whole frame
[[nodiscard]] size_t Frame(float opening, size_t frameCount);

/// Whether the line ended: the line has no play position, and more than half a second went since it started
[[nodiscard]] bool LineEnded(std::optional<int64_t> positionMs, float secondsSinceStart);

/// The recording of a line, as its sound plays it
struct Recording
{
	std::span<const int16_t> samples;
	int frames {0};
	int sampleRate {0};
};

/// How far the mouth opens at a play position, after a step of `stepSeconds` of game time. Each measure starts from a
/// closed mouth. Thus the weights rise only by the step: a short step opens the mouth less. The spectrum is the work
/// space of the measure, at least two windows long.
[[nodiscard]] float Measure(const Recording& recording, float positionSeconds, float stepSeconds, std::span<float> spectrum);

} // namespace openblack::creature_mouth
