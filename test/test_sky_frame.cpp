/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <numbers>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "3D/LandLightTable.h"
#include "3D/SkyFrame.h"
#include "Graphics/Atmosphere.h"

using namespace openblack;
using namespace openblack::ecs::components;

namespace
{

// 2026-01-01
constexpr int64_t k_Date = 1767225600;
/// 2026-03-20, the day of the March equinox: the sun on its real path climbs to 50 degrees at noon
constexpr int64_t k_EquinoxDate = 1773964800;

/// A palette whose moon row is 0x336699 at every time of day and alignment, everything else black
const LandLightPalette& FakePalette()
{
	static const LandLightPalette k_Palette = []() {
		constexpr size_t k_MoonRow = 5;
		std::vector<uint8_t> bytes(LandLightPalette::k_Side * LandLightPalette::k_Side * 4, 0);
		for (size_t column = 0; column < LandLightPalette::k_Side; ++column)
		{
			const auto at = (k_MoonRow * LandLightPalette::k_Side + column) * 4;
			bytes[at] = 0x33;
			bytes[at + 1] = 0x66;
			bytes[at + 2] = 0x99;
			bytes[at + 3] = 0xFF;
		}
		return LandLightPalette(bytes);
	}();
	return k_Palette;
}

/// A frame with the land's light palette and the given overcast, or without the palette for none
sky_frame::Inputs Frame(float hour, std::optional<float> overcast = 0.0f, bool fog = true)
{
	return {
	    .scriptHour = hour,
	    .unixTime = k_Date,
	    .ticks = 100000,
	    .landLight = {.skyType = 0.5f, .sky = 1.25f, .overcast = overcast.value_or(0.75f), .flash = 3},
	    .palette = overcast.has_value() ? &FakePalette() : nullptr,
	    .fog = fog,
	};
}

/// A clear midnight at a date and a time of the machine's clock
sky_frame::Inputs Midnight(int64_t date, uint32_t ticks)
{
	auto frame = Frame(0.0f);
	frame.unixTime = date;
	frame.ticks = ticks;
	return frame;
}

/// A frame after a turn that put the moon for the frame's hour
void UpdateAfterTurn(const sky_frame::Inputs& inputs, SkyDome& dome, Sun& sun, Moon& moon)
{
	moon.turnOffset = graphics::moon::Offset(inputs.scriptHour);
	sky_frame::Update(inputs, dome, sun, moon);
}

} // namespace

TEST(SkyFrame, TheMoonStandsWhereTheLastTurnPutItNotAtTheFramesHour)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	// Before the first turn the moon is level with the camera, so it does not show
	sky_frame::Update(Frame(0.0f), dome, sun, moon);
	EXPECT_FALSE(moon.placement.has_value());
	EXPECT_EQ(moon.strength, 0.0f);

	// A turn put it for one hour, and the frame has a later hour: the moon stays at the turn's place
	moon.turnOffset = graphics::moon::Offset(23.0f);
	sky_frame::Update(Frame(0.5f), dome, sun, moon);
	ASSERT_TRUE(moon.placement.has_value());
	EXPECT_EQ(moon.placement->offset, graphics::moon::Offset(23.0f));
	EXPECT_EQ(moon.placement->alpha, graphics::moon::Place(23.0f)->alpha);
}

TEST(SkyFrame, AtNoonTheSunIsUpAndTheMoonDown)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	UpdateAfterTurn(Frame(12.0f), dome, sun, moon);

	const auto placement = graphics::sun::Place(12.0f);
	ASSERT_TRUE(placement.has_value());
	ASSERT_TRUE(sun.placement.has_value());
	EXPECT_EQ(sun.placement->position, placement->position);
	EXPECT_EQ(sun.strength, std::trunc(placement->alpha));
	EXPECT_FALSE(moon.placement.has_value());
	EXPECT_EQ(moon.strength, 0.0f);
}

TEST(SkyFrame, AtMidnightTheMoonIsUpWithItsPhaseAndColour)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	UpdateAfterTurn(Frame(0.0f), dome, sun, moon);

	const auto placement = graphics::moon::Place(0.0f);
	ASSERT_TRUE(placement.has_value());
	ASSERT_TRUE(moon.placement.has_value());
	EXPECT_EQ(moon.placement->offset, placement->offset);
	EXPECT_EQ(moon.strength, std::trunc(placement->alpha));
	EXPECT_EQ(moon.phase, graphics::moon::Phase(k_Date));
	EXPECT_EQ(moon.colour, glm::vec3(0x33, 0x66, 0x99) / 255.0f);
	EXPECT_FALSE(sun.placement.has_value());
	EXPECT_EQ(sun.strength, 0.0f);
}

TEST(SkyFrame, AFullOvercastLeavesANinthOnlyWithTheFogSetting)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	UpdateAfterTurn(Frame(12.0f, 1.0f), dome, sun, moon);
	EXPECT_EQ(dome.overcast, 1.0f);
	EXPECT_EQ(sun.strength, std::trunc(std::trunc(graphics::sun::Place(12.0f)->alpha) / 9.0f));

	UpdateAfterTurn(Frame(12.0f, 1.0f, false), dome, sun, moon);
	EXPECT_EQ(sun.strength, std::trunc(graphics::sun::Place(12.0f)->alpha));
}

TEST(SkyFrame, WithoutTheLightPaletteTheLastOvercastIsKept)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	UpdateAfterTurn(Frame(12.0f, 0.5f), dome, sun, moon);
	UpdateAfterTurn(Frame(12.0f, std::nullopt), dome, sun, moon);
	EXPECT_EQ(dome.overcast, 0.5f);
	EXPECT_EQ(sun.strength, sky_dome::ThroughOvercast(graphics::sun::Place(12.0f)->alpha, 0.5f, true));
}

TEST(SkyFrame, TheMoonsColourIsThePalettesForTheLandsLight)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	const auto frame = Frame(0.0f, 0.25f);
	UpdateAfterTurn(frame, dome, sun, moon);
	EXPECT_EQ(moon.colour,
	          sky_frame::Colour(LandLightTable::GetMoonColour(FakePalette(), frame.landLight.skyType, frame.landLight.sky)));

	// White without the palette
	UpdateAfterTurn(Frame(0.0f, std::nullopt), dome, sun, moon);
	EXPECT_EQ(moon.colour, glm::vec3(1.0f));
}

TEST(SkyFrame, TheDomeKeepsTheFramesLandLightForTheLandsLightTable)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	UpdateAfterTurn(Frame(12.0f, 0.25f), dome, sun, moon);
	EXPECT_EQ(dome.landLight.skyType, 0.5f);
	EXPECT_EQ(dome.landLight.sky, 1.25f);
	EXPECT_EQ(dome.landLight.overcast, 0.25f);
	EXPECT_EQ(dome.landLight.flash, 3);

	// Without the palette too, though the sun and moon keep the overcast they last showed through
	UpdateAfterTurn(Frame(12.0f, std::nullopt), dome, sun, moon);
	EXPECT_EQ(dome.landLight.overcast, 0.75f);
	EXPECT_EQ(dome.overcast, 0.25f);
}

TEST(SkyFrame, TheMoonTakesItsPhaseOnlyWhileItShows)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	UpdateAfterTurn(Frame(12.0f), dome, sun, moon);
	EXPECT_EQ(moon.phase, 0.0f);
	EXPECT_EQ(moon.date, 0);

	UpdateAfterTurn(Frame(0.0f), dome, sun, moon);
	const float shown = moon.phase;
	EXPECT_EQ(shown, graphics::moon::Phase(k_Date));

	// By day it keeps the phase it last showed with, whatever the date
	auto noon = Frame(12.0f);
	noon.unixTime = k_Date + (10 * 86400);
	noon.ticks += 60000;
	UpdateAfterTurn(noon, dome, sun, moon);
	EXPECT_EQ(moon.phase, shown);

	// A full overcast with the fog setting leaves it a ninth: still showing
	UpdateAfterTurn(Frame(0.0f, 1.0f), dome, sun, moon);
	EXPECT_GT(moon.strength, 0.0f);
}

TEST(SkyFrame, TheDateIsReadAtMostOnceEveryTwoSeconds)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	constexpr int64_t k_Later = k_Date + (7 * 86400);
	UpdateAfterTurn(Midnight(k_Date, 5000), dome, sun, moon);
	EXPECT_EQ(moon.date, k_Date);
	EXPECT_EQ(moon.dateReadAt, 5000u);

	// Two seconds exactly is not yet more than two seconds: the date read is kept
	UpdateAfterTurn(Midnight(k_Later, 7000), dome, sun, moon);
	EXPECT_EQ(moon.date, k_Date);
	EXPECT_EQ(moon.phase, graphics::moon::Phase(k_Date));

	UpdateAfterTurn(Midnight(k_Later, 7001), dome, sun, moon);
	EXPECT_EQ(moon.date, k_Later);
	EXPECT_EQ(moon.dateReadAt, 7001u);
	EXPECT_EQ(moon.phase, graphics::moon::Phase(k_Later));
}

TEST(SkyFrame, TheMachinesClockWrapsBetweenReads)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	moon.dateReadAt = 0xFFFFFF00u;
	moon.date = k_Date;
	// 0x100 + 1000 milliseconds after the last read, across the wrap: the date is kept
	UpdateAfterTurn(Midnight(k_Date + 86400, 1000), dome, sun, moon);
	EXPECT_EQ(moon.date, k_Date);
}

TEST(SkyFrame, ADateOverrideGivesThePhase)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	constexpr int64_t k_Override = k_Date + (12 * 86400);
	moon.dateOverride = k_Override;
	UpdateAfterTurn(Frame(0.0f), dome, sun, moon);
	EXPECT_EQ(sky_frame::MoonDate(moon), k_Override);
	EXPECT_EQ(moon.phase, graphics::moon::Phase(k_Override));
	// The computer's date is still read and kept for when the override goes
	EXPECT_EQ(moon.date, k_Date);
	moon.dateOverride.reset();
	EXPECT_EQ(sky_frame::MoonDate(moon), k_Date);
}

TEST(SkyFrame, MoonAtIsThePlaceAndPhaseAlone)
{
	const auto moon = sky_frame::MoonAt(1.0f, k_Date);
	EXPECT_EQ(moon.phase, graphics::moon::Phase(k_Date));
	ASSERT_TRUE(moon.placement.has_value());
	EXPECT_EQ(moon.placement->offset, graphics::moon::Place(1.0f)->offset);
	EXPECT_FALSE(sky_frame::MoonAt(12.0f, k_Date).placement.has_value());
}

TEST(SkyFrame, TheDomeFollowsOnlyWhileDrawn)
{
	SkyDome dome {.meshId = 0, .textureId = 0, .follow = sky_dome::Follow(2.0f)};
	// Not drawn: nothing to blend, and the follower waits
	sky_frame::AdvanceDome(dome, 2.0f, false);
	EXPECT_TRUE(dome.frameRows.Get().empty());

	// Drawn: the whole dome first, as a fresh follower gives it
	sky_dome::Follow expected(2.0f);
	sky_frame::AdvanceDome(dome, 2.0f, true);
	const auto rows = expected.Advance(2.0f);
	ASSERT_EQ(dome.frameRows.Get().size(), rows.Get().size());
	EXPECT_EQ(dome.frameRows.Get()[0], rows.Get()[0]);
}

TEST(SkyFrame, OnlyAFrameThatShowsTheWorldDrawsTheSky)
{
	EXPECT_TRUE(sky_frame::DrawsSky(true, false, false));
	EXPECT_FALSE(sky_frame::DrawsSky(false, false, false));
	// A film that covers the screen, and the film of the falling spell
	EXPECT_FALSE(sky_frame::DrawsSky(true, true, false));
	EXPECT_FALSE(sky_frame::DrawsSky(true, false, true));
}

TEST(SkyFrame, AFilmKeepsThePassOfTheDome)
{
	// The dome has the day sky, and the sky then goes to dusk
	SkyDome dome {.meshId = 0, .textureId = 0, .follow = sky_dome::Follow(0.0f)};
	sky_frame::AdvanceDome(dome, 0.0f, true);
	sky_frame::AdvanceDome(dome, 1.0f, true);
	ASSERT_EQ(dome.frameRows.Get().size(), 1u);
	EXPECT_EQ(dome.frameRows.Get()[0].first, 0);

	// A film covers the screen for more frames than the pass has rows. The dome blends no row in these frames.
	for (int frame = 0; frame < sky_dome::k_Rows; ++frame)
	{
		sky_frame::AdvanceDome(dome, 1.0f, sky_frame::DrawsSky(true, true, false));
		EXPECT_TRUE(dome.frameRows.Get().empty());
	}

	// After the film, the pass continues at the next rows and no row stays at the day sky
	sky_frame::AdvanceDome(dome, 1.0f, true);
	ASSERT_EQ(dome.frameRows.Get().size(), 1u);
	EXPECT_EQ(dome.frameRows.Get()[0],
	          (sky_dome::Rows {.skyType = 1.0f, .first = sky_dome::k_RowsPerFrame, .count = sky_dome::k_RowsPerFrame}));
}

TEST(SkyFrame, ColourIsOfTheThreeBytes)
{
	EXPECT_EQ(sky_frame::Colour(0xFF8000), glm::vec3(1.0f, 128.0f / 255.0f, 0.0f));
}

TEST(SkyFrame, OnTheRealPathTheSunClimbsHighAndTheFullMoonStandsOpposite)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	moon.dateOverride = graphics::moon::DateAtFraction(k_EquinoxDate, 0.5);
	auto noon = Frame(12.0f);
	noon.solarPath = true;
	sky_frame::Update(noon, dome, sun, moon);
	ASSERT_TRUE(sun.placement.has_value());
	// Much higher than the original game's sun, which stays near 10 degrees over the horizon
	const auto& position = sun.placement->position;
	EXPECT_GT(position.y / std::hypot(position.x, position.z), 1.0f);
	EXPECT_FLOAT_EQ(sun.placement->alpha, 255.0f);
	EXPECT_FALSE(moon.placement.has_value());

	auto midnight = Frame(0.0f);
	midnight.solarPath = true;
	sky_frame::Update(midnight, dome, sun, moon);
	EXPECT_FALSE(sun.placement.has_value());
	ASSERT_TRUE(moon.placement.has_value());
	EXPECT_GT(moon.placement->offset.y, 0.0f);
	EXPECT_FLOAT_EQ(moon.placement->alpha, 200.0f);
	// The full moon stands opposite the sun: at midnight it is high in the south, as the sun is at noon
	const auto opposite = -graphics::atmosphere::SunTowards(sky_frame::SkyTimeOf(moon, 0.0f));
	EXPECT_GT(glm::dot(glm::normalize(moon.placement->offset), opposite), 0.98f);
	EXPECT_LT(glm::dot(moon.placement->offset, graphics::atmosphere::k_North), 0.0f);
	EXPECT_NEAR(moon.phase, std::numbers::pi_v<float>, 0.15f);
}

TEST(SkyFrame, OnTheRealPathTheMoonFollowsItsPhaseAndTheDaysOfTheGame)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	moon.dateOverride = graphics::moon::DateAtFraction(k_EquinoxDate, 0.25);
	auto frame = Frame(18.0f);
	frame.solarPath = true;
	sky_frame::Update(frame, dome, sun, moon);
	// Near a first quarter the moon is about 90 degrees east of the sun, high in the south at sunset. Its angle from
	// the sun is its part of the moon month, and its phase is the same part.
	ASSERT_TRUE(moon.placement.has_value());
	const double fraction = sky_frame::MoonMonthFraction(moon, 18.0f);
	EXPECT_NEAR(fraction, 0.27, 0.06);
	const auto towards = glm::normalize(moon.placement->offset);
	EXPECT_NEAR(glm::dot(towards, graphics::atmosphere::SunTowards(sky_frame::SkyTimeOf(moon, 18.0f))),
	            std::cos(2.0f * std::numbers::pi_v<float> * static_cast<float>(fraction)), 0.1f);
	EXPECT_GT(towards.y, 0.8f);
	const float phase = moon.phase;
	EXPECT_FLOAT_EQ(phase, graphics::atmosphere::MoonPhase(fraction));

	// The hour goes past midnight: a day of the game starts, and the moon continues towards a full moon
	frame.scriptHour = 23.9f;
	sky_frame::Update(frame, dome, sun, moon);
	frame.scriptHour = 0.1f;
	sky_frame::Update(frame, dome, sun, moon);
	EXPECT_EQ(moon.passedDays, 1);
	EXPECT_LT(moon.phase, phase);
	// From 18:00 to 00:06 the next day: about a quarter of a day of a month of 29.53 days
	// The real moon is faster near the earth and slower far from it
	EXPECT_NEAR(phase - moon.phase, 2.0f * std::numbers::pi_v<float> * (6.1f / 24.0f) / 29.530589f, 0.012f);
}

TEST(SkyFrame, WithoutTheRealPathTheMoonIsTheOriginalGames)
{
	SkyDome dome {};
	Sun sun;
	Moon moon;
	moon.dateOverride = graphics::moon::DateAtFraction(k_Date, 0.25);
	// The moon stands where the last turn of the game put it
	moon.turnOffset = graphics::moon::Offset(0.0f);
	sky_frame::Update(Frame(0.0f), dome, sun, moon);
	ASSERT_TRUE(moon.placement.has_value());
	EXPECT_EQ(moon.placement->offset, graphics::moon::Offset(0.0f));
	EXPECT_FLOAT_EQ(moon.phase, graphics::moon::Phase(*moon.dateOverride));
}
