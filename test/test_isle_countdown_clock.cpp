/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <limits>
#include <string>

#include <gtest/gtest.h>

#include "Creature/CreatureFight.h"
#include "ScriptHeaders/IsleCountdownClock.h"

using namespace openblack::script::isle_clock;

namespace
{
constexpr uint32_t k_TurnMs = 100;

/// Every character is half as wide as it is high, and the digits are all the same width
float FakeWidth(char16_t /*character*/, float size)
{
	return size * 0.5f;
}
} // namespace

TEST(IsleCountdownClock, StartsWithTheWholeTurnsOfTheSeconds)
{
	IsleCountdownClock clock;
	EXPECT_FALSE(clock.IsRunning());
	clock.Start(false, 450.0f, k_TurnMs);
	EXPECT_TRUE(clock.IsRunning());
	EXPECT_FALSE(clock.CountsUp());
	EXPECT_EQ(clock.GetTurns(), 4500);
	// The product is cut, not rounded: 0.7 as a float is a little under
	clock.Start(true, 0.7f, k_TurnMs);
	EXPECT_EQ(clock.GetTurns(), 6);
	EXPECT_TRUE(clock.CountsUp());
}

TEST(IsleCountdownClock, ASaveKeepsTheClockOnlyAfterAScriptUsedIt)
{
	IsleCountdownClock clock;
	EXPECT_TRUE(clock.IsUnused());
	clock.SetDrawPlace(2);
	EXPECT_FALSE(clock.IsUnused());
	clock.Reset();
	clock.Start(false, 1.0f, k_TurnMs);
	clock.End();
	// The time stays after the end, and the scripts can still read it
	EXPECT_FALSE(clock.IsUnused());
	clock.Reset();
	EXPECT_TRUE(clock.IsUnused());
}

TEST(IsleCountdownClock, CountsDownPastZero)
{
	IsleCountdownClock clock;
	clock.Start(false, 0.2f, k_TurnMs);
	EXPECT_EQ(clock.GetTurns(), 2);
	clock.ProcessTurn();
	clock.ProcessTurn();
	EXPECT_EQ(clock.GetTurns(), 0);
	EXPECT_TRUE(clock.IsRunning());
	clock.ProcessTurn();
	EXPECT_EQ(clock.GetTurns(), -1);
	EXPECT_FLOAT_EQ(clock.GetSeconds(k_TurnMs), -0.1f);
}

TEST(IsleCountdownClock, CountsUpAsAStopwatch)
{
	IsleCountdownClock clock;
	clock.Start(true, 0.0f, k_TurnMs);
	for (int i = 0; i < 25; ++i)
	{
		clock.ProcessTurn();
	}
	EXPECT_EQ(clock.GetTurns(), 25);
	EXPECT_FLOAT_EQ(clock.GetSeconds(k_TurnMs), 2.5f);
}

TEST(IsleCountdownClock, EndStopsTheCountAndKeepsTheTime)
{
	IsleCountdownClock clock;
	clock.Start(false, 10.0f, k_TurnMs);
	clock.SetDrawPlace(2);
	EXPECT_TRUE(clock.IsShown());
	clock.ProcessTurn();
	clock.End();
	clock.ProcessTurn();
	EXPECT_FALSE(clock.IsRunning());
	EXPECT_FALSE(clock.IsShown());
	EXPECT_EQ(clock.GetTurns(), 99);
	EXPECT_FLOAT_EQ(clock.GetSeconds(k_TurnMs), 9.9f);
}

TEST(IsleCountdownClock, PlaceZeroHidesTheClock)
{
	IsleCountdownClock clock;
	clock.Start(false, 10.0f, k_TurnMs);
	EXPECT_FALSE(clock.IsShown());
	clock.SetDrawPlace(3);
	EXPECT_TRUE(clock.IsShown());
	clock.SetDrawPlace(0);
	EXPECT_FALSE(clock.IsShown());
}

TEST(IsleCountdownClock, ResetStopsTheClock)
{
	IsleCountdownClock clock;
	clock.Start(false, 10.0f, k_TurnMs);
	clock.SetDrawPlace(2);
	clock.Reset();
	EXPECT_FALSE(clock.IsRunning());
	EXPECT_EQ(clock.GetTurns(), 0);
	EXPECT_EQ(clock.GetDrawPlace(), 0);
}

TEST(IsleCountdownClock, ColourByTimeLeft)
{
	EXPECT_EQ(ColourFor(-3.0f), 0xFFFF0000u);
	EXPECT_EQ(ColourFor(9.99f), 0xFFFF0000u);
	EXPECT_EQ(ColourFor(10.0f), 0xFFFFFF00u);
	EXPECT_EQ(ColourFor(14.9f), 0xFFFFFF00u);
	EXPECT_EQ(ColourFor(15.0f), 0xFF00FF00u);
	EXPECT_EQ(ColourFor(19.9f), 0xFF00FF00u);
	EXPECT_EQ(ColourFor(20.0f), 0xFFFFFFFFu);
	EXPECT_EQ(ColourFor(450.0f), 0xFFFFFFFFu);
}

TEST(IsleCountdownClock, TextHasMinutesSecondsAndHundredths)
{
	EXPECT_EQ(TextFor(450.0f), u"07:30.00");
	EXPECT_EQ(TextFor(65.25f), u"01:05.25");
	// In the second half of a second a space replaces the colon
	EXPECT_EQ(TextFor(12.5f), u"00 12.50");
	EXPECT_EQ(TextFor(12.49f), u"00:12.49");
	// The hundredths round half up before the sign goes
	EXPECT_EQ(TextFor(-1.25f), u"00:01.24");
	EXPECT_EQ(TextFor(0.0f), u"00:00.00");
	// More than 99 minutes shows all the digits
	EXPECT_EQ(TextFor(6000.0f), u"100:00.00");
}

TEST(IsleCountdownClock, LayOutAtTheBottomLeft)
{
	const auto screen = glm::vec2(800.0f, 600.0f);
	const auto layout = Lay(2, 450.0f, screen, 0.0f, FakeWidth);
	ASSERT_TRUE(layout.has_value());
	// The size is 40 x 0.00125 of the width: 40 pixels on 800
	const float size = 40.0f;
	EXPECT_EQ(layout->count, 8u);
	EXPECT_EQ(layout->colour, 0xFFFFFFFFu);
	EXPECT_EQ(layout->shadowColour, 0x7F000000u);
	const auto& first = layout->glyphs.at(0);
	EXPECT_EQ(first.character, u'0');
	EXPECT_FLOAT_EQ(first.size, size);
	// A digit fills its cell: it starts at the margin
	EXPECT_FLOAT_EQ(first.at.x, 2.0f);
	EXPECT_FLOAT_EQ(first.at.y, 600.0f - size - 2.0f);
	// The colon has half a cell, and the next digit comes after it
	const float cell = 0.5f * size;
	EXPECT_FLOAT_EQ(layout->glyphs.at(2).at.x, 2.0f + 2.0f * cell + (cell * 0.5f - cell) * 0.5f);
	EXPECT_FLOAT_EQ(layout->glyphs.at(3).at.x, 2.0f + 2.5f * cell);
	// The point and the hundredths are smaller, and lower
	const auto& point = layout->glyphs.at(5);
	EXPECT_EQ(point.character, u'.');
	EXPECT_FLOAT_EQ(point.size, size * 0.66f);
	EXPECT_FLOAT_EQ(point.at.y, 600.0f - size - 2.0f + size * 0.66f * 0.35f);
	EXPECT_FLOAT_EQ(layout->glyphs.at(7).at.y, point.at.y);
}

TEST(IsleCountdownClock, LayOutInEachPlace)
{
	const auto screen = glm::vec2(800.0f, 600.0f);
	const float size = 40.0f;
	const float textWidth = 0.5f * size * 6.5f;
	const auto firstAt = [&](int32_t place, float bars) { return Lay(place, 30.0f, screen, bars, FakeWidth)->glyphs[0].at; };
	EXPECT_EQ(firstAt(1, 0.0f), glm::vec2(2.0f, 2.0f));
	EXPECT_EQ(firstAt(3, 0.0f), glm::vec2(800.0f - textWidth - 2.0f, 2.0f));
	EXPECT_EQ(firstAt(4, 0.0f), glm::vec2(800.0f - textWidth - 2.0f, 600.0f - size - 2.0f));
	EXPECT_EQ(firstAt(5, 0.0f), glm::vec2(400.0f - textWidth * 0.5f, 300.0f - size * 0.5f));
	EXPECT_EQ(firstAt(6, 0.0f), glm::vec2(400.0f - textWidth * 0.5f, 2.0f));
	EXPECT_EQ(firstAt(7, 0.0f), glm::vec2(400.0f - textWidth * 0.5f, 600.0f - size - 2.0f));
	// The bars move the top and the bottom places, not the centre
	EXPECT_EQ(firstAt(1, 75.0f), glm::vec2(2.0f, 77.0f));
	EXPECT_EQ(firstAt(2, 75.0f), glm::vec2(2.0f, 600.0f - size - 2.0f - 75.0f));
	EXPECT_EQ(firstAt(5, 75.0f), glm::vec2(400.0f - textWidth * 0.5f, 300.0f - size * 0.5f));
	// A place below 1 puts the clock at the corner with no margin
	EXPECT_EQ(firstAt(-1, 0.0f), glm::vec2(0.0f, 0.0f));
}

TEST(IsleCountdownClock, NoLayoutWhereTheGameShowsNothing)
{
	const auto screen = glm::vec2(800.0f, 600.0f);
	EXPECT_FALSE(Lay(0, 30.0f, screen, 0.0f, FakeWidth).has_value());
	EXPECT_FALSE(Lay(8, 30.0f, screen, 0.0f, FakeWidth).has_value());
	// A screen so narrow that the text is less than a pixel high
	EXPECT_FALSE(Lay(2, 30.0f, glm::vec2(19.0f, 600.0f), 0.0f, FakeWidth).has_value());
	EXPECT_TRUE(Lay(7, 30.0f, screen, 0.0f, FakeWidth).has_value());
}

TEST(IsleCountdownClock, BarOffsetIsHalfTheFreeHeight)
{
	EXPECT_EQ(BarOffset(glm::vec2(1024.0f, 768.0f)), 96.0f);
	EXPECT_EQ(BarOffset(glm::vec2(1280.0f, 720.0f)), 0.0f);
	EXPECT_EQ(BarOffset(glm::vec2(801.0f, 600.0f)), 74.0f);
	// A screen wider than 16 to 9 has no offset (deviation CI-15)
	EXPECT_EQ(BarOffset(glm::vec2(2560.0f, 1080.0f)), 0.0f);
}

TEST(IsleFightCharge, AShareOfTheFullCharge)
{
	using openblack::creature_fight::ScriptChargeOfIsle;
	EXPECT_FLOAT_EQ(ScriptChargeOfIsle(0.0f), 0.0f);
	EXPECT_FLOAT_EQ(ScriptChargeOfIsle(0.5f), 600.0f);
	EXPECT_FLOAT_EQ(ScriptChargeOfIsle(1.0f), 1200.0f);
	EXPECT_FLOAT_EQ(ScriptChargeOfIsle(3.0f), 1200.0f);
	// Cut to whole milliseconds
	EXPECT_FLOAT_EQ(ScriptChargeOfIsle(0.3333f), 399.0f);
}
