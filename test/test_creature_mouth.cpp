/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// creature_mouth (src/Creature/CreatureMouth.h): in Creature Isle, how far the mouth of a creature opens with the line
// that it says, on synthetic tones.

#include <cmath>
#include <cstdint>

#include <limits>
#include <numbers>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureMouth.h"

using namespace openblack;

namespace
{
constexpr int k_Rate = 22050;

/// A tone of `hz` at `amplitude` (of full scale), one second long
std::vector<int16_t> Tone(float hz, float amplitude)
{
	std::vector<int16_t> samples(static_cast<size_t>(k_Rate));
	for (size_t i = 0; i < samples.size(); ++i)
	{
		const double phase = 2.0 * std::numbers::pi * static_cast<double>(hz) * static_cast<double>(i) / k_Rate;
		samples[i] = static_cast<int16_t>(std::lround(std::sin(phase) * amplitude * 32767.0));
	}
	return samples;
}

float MeasureTone(const std::vector<int16_t>& samples, float stepSeconds)
{
	std::vector<float> spectrum(2 * audio::lip_sync::k_Window);
	return creature_mouth::Measure({.samples = samples, .frames = static_cast<int>(samples.size()), .sampleRate = k_Rate}, 0.5f,
	                               stepSeconds, spectrum);
}
} // namespace

TEST(CreatureMouth, OpeningIsHalfOfTheFirstWeightAndAQuarterOfTheSecond)
{
	EXPECT_FLOAT_EQ(creature_mouth::Opening({0.4f, 0.2f, 0.9f}), 0.25f);
	EXPECT_FLOAT_EQ(creature_mouth::Opening({0.0f, 1.0f, 0.0f}), 0.25f);
	// The third weight does not open the mouth
	EXPECT_EQ(creature_mouth::Opening({0.0f, 0.0f, 1.0f}), 0.0f);
}

TEST(CreatureMouth, OpeningStaysFromZeroToOne)
{
	EXPECT_EQ(creature_mouth::Opening({2.0f, 2.0f, 0.0f}), 1.0f);
	EXPECT_EQ(creature_mouth::Opening({-1.0f, 0.0f, 0.0f}), 0.0f);
	// A silent window gives weights that are not numbers: the mouth stays closed
	const float nan = std::numeric_limits<float>::quiet_NaN();
	EXPECT_EQ(creature_mouth::Opening({nan, nan, nan}), 0.0f);
}

TEST(CreatureMouth, FrameIsTheOpeningOfTheLastFrameCutToAWholeFrame)
{
	EXPECT_EQ(creature_mouth::Frame(0.0f, 11), 0u);
	EXPECT_EQ(creature_mouth::Frame(0.25f, 11), 2u);
	EXPECT_EQ(creature_mouth::Frame(0.299f, 11), 2u);
	EXPECT_EQ(creature_mouth::Frame(1.0f, 11), 10u);
	EXPECT_EQ(creature_mouth::Frame(1.0f, 1), 0u);
	EXPECT_EQ(creature_mouth::Frame(1.0f, 0), 0u);
}

TEST(CreatureMouth, ALineEndsHalfASecondAfterItHasNoPlayPosition)
{
	EXPECT_FALSE(creature_mouth::LineEnded(-1, 0.4f));
	EXPECT_FALSE(creature_mouth::LineEnded(-1, 0.5f));
	EXPECT_TRUE(creature_mouth::LineEnded(-1, 0.6f));
	EXPECT_TRUE(creature_mouth::LineEnded(std::nullopt, 0.6f));
	EXPECT_FALSE(creature_mouth::LineEnded(1200, 5.0f));
}

TEST(CreatureMouth, ALowToneOpensTheMouth)
{
	// A tone in the first band drives the first weight, which opens the mouth the most
	const auto low = Tone(300.0f, 0.5f);
	EXPECT_GT(MeasureTone(low, 1.0f), 0.4f);
	// A tone in the third band opens it almost not at all: only a small leak of the spectrum reaches the first two bands
	EXPECT_LT(MeasureTone(Tone(2000.0f, 0.5f), 1.0f), 1e-6f);
	// Silence keeps it closed
	EXPECT_EQ(MeasureTone(std::vector<int16_t>(k_Rate, 0), 1.0f), 0.0f);
}

TEST(CreatureMouth, EachMeasureStartsFromAClosedMouth)
{
	// The weights rise at most twice the rate times 0.18 a second: a step of a sixtieth of a second opens the mouth to
	// at most 0.24 x 0.5
	const auto low = Tone(300.0f, 0.5f);
	const float step = 1.0f / 60.0f;
	const float opening = MeasureTone(low, step);
	EXPECT_GT(opening, 0.0f);
	EXPECT_LE(opening, 2.0f * step * 40.0f * 0.18f * 0.5f + 1e-6f);
	// The same step again gives the same opening, because no weight carries over
	EXPECT_EQ(MeasureTone(low, step), opening);
	// No game time, as in a paused game, gives a closed mouth
	EXPECT_EQ(MeasureTone(low, 0.0f), 0.0f);
}
