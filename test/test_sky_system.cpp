/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>

#include <gtest/gtest.h>

#include "ECS/Components/Sky.h"
#include "ECS/Registry.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/SkyClockSystem.h"
#include "ECS/Systems/Implementations/SkySystem.h"

using namespace openblack;
using namespace openblack::ecs;

namespace
{

/// The clock of the sky alone, as the dedicated server has it: no system shows the sky
class SkyClockSystemTest: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<Registry>();
		_clock = std::make_unique<systems::SkyClockSystem>();
	}
	void TearDown() override
	{
		_clock.reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] static Registry& Entities() { return Locator::entitiesRegistry::value(); }

	std::unique_ptr<systems::SkyClockSystem> _clock;
};

/// The clock of the sky and the sky that a computer shows. The shown sky finds the clock through the locator.
class SkySystemTest: public ::testing::Test
{
protected:
	void SetUp() override
	{
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::skyClockSystem::emplace<systems::SkyClockSystem>();
		Locator::skySystem::emplace<systems::SkySystem>();
	}
	void TearDown() override
	{
		Locator::skySystem::reset();
		Locator::skyClockSystem::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] static Registry& Entities() { return Locator::entitiesRegistry::value(); }
	[[nodiscard]] static systems::SkyClockSystemInterface& Clock() { return Locator::skyClockSystem::value(); }
	[[nodiscard]] static systems::SkySystemInterface& Sky() { return Locator::skySystem::value(); }
};

} // namespace

TEST_F(SkyClockSystemTest, TheSkyStartsAtNoonWithItsThreeEntities)
{
	const auto& entities = _clock->GetEntities();
	EXPECT_TRUE((Entities().AllOf<components::SkyDome, components::DayNightCycle>(entities.dome)));
	EXPECT_TRUE((Entities().AllOf<components::Sun, components::CelestialBody>(entities.sun)));
	EXPECT_TRUE((Entities().AllOf<components::Moon, components::CelestialBody, components::CelestialGlow>(entities.moon)));
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScriptTime(), 12.0f);
	EXPECT_FLOAT_EQ(_clock->GetCurrentSkyType(), 2.0f);
	EXPECT_FLOAT_EQ(_clock->GetCurrentNightSkyType(), 0.0f);
}

TEST_F(SkyClockSystemTest, WithNoShownSkyTheClockJumpsAndTheDomeStaysAsItWas)
{
	const auto before = Entities().Get<components::SkyDome>(_clock->GetEntities().dome).follow.Following();
	_clock->SetTime(0.0f);
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScriptTime(), 0.0f);
	EXPECT_FLOAT_EQ(Entities().Get<components::SkyDome>(_clock->GetEntities().dome).follow.Following(), before);
}

TEST_F(SkyClockSystemTest, TheSkyGoesOnAsItWasIntoTheNextLand)
{
	_clock->GetClock().SetCycle(600.0f, 0.2f, 0.1f);
	_clock->SetTime(20.0f);
	_clock->ProcessTurn();
	const auto before = _clock->GetClock().GetVisualTime();
	const auto times = _clock->GetDayNightTimes();

	_clock->KeepForNextLand();
	Entities().Reset();
	_clock->Initialize();

	EXPECT_TRUE(Entities().Valid(_clock->GetEntities().dome));
	EXPECT_FLOAT_EQ(_clock->GetClock().GetVisualTime(), before);
	EXPECT_FLOAT_EQ(_clock->GetDayNightTimes().duskStart, times.duskStart);
	EXPECT_FLOAT_EQ(_clock->GetDayNightTimes().dayFull, times.dayFull);
}

// The system keeps the numbers of the cycle that it sets, also into the next land, for a map save
TEST_F(SkyClockSystemTest, TheNumbersOfTheCycleStayForAMapSave)
{
	EXPECT_EQ(_clock->GetCycle().duration, DayNightClock::k_DefaultDuration);
	EXPECT_EQ(_clock->GetCycle().night, DayNightClock::k_DefaultNight);
	EXPECT_EQ(_clock->GetCycle().change, DayNightClock::k_DefaultChange);

	_clock->SetCycle({.duration = 1000.0f, .night = 0.23f, .change = 0.17f});
	DayNightClock expected;
	expected.SetCycle(1000.0f, 0.23f, 0.17f);
	EXPECT_EQ(_clock->GetDayNightTimes().duskStart, expected.GetDayNightTimes().duskStart);

	_clock->KeepForNextLand();
	Entities().Reset();
	_clock->Initialize();
	EXPECT_EQ(_clock->GetCycle().duration, 1000.0f);
	EXPECT_EQ(_clock->GetCycle().night, 0.23f);
	EXPECT_EQ(_clock->GetCycle().change, 0.17f);
}

// Only the first land since the program started puts the clock at noon. A later land keeps the clock of the land before
// it: the hour, the cycle, the speed and a move of the time.
TEST_F(SkyClockSystemTest, OnlyTheFirstLandStartsAtNoon)
{
	_clock->SetTime(20.0f);
	_clock->GetClock().SetScale(0.0f);
	_clock->StartLandClock();
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScriptTime(), 12.0f);
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScale(), 1.0f);

	_clock->SetCycle({.duration = 1000.0f, .night = 0.23f, .change = 0.17f});
	_clock->SetTime(20.0f);
	_clock->GetClock().SetScale(0.5f);
	_clock->GetClock().MoveScriptTime(23.0f, 4.0f);
	_clock->ProcessTurn();
	const auto before = _clock->GetClock();

	_clock->KeepForNextLand();
	Entities().Reset();
	_clock->Initialize();
	_clock->StartLandClock();

	EXPECT_FLOAT_EQ(_clock->GetClock().GetVisualTime(), before.GetVisualTime());
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScale(), 0.5f);
	EXPECT_EQ(_clock->GetCycle().duration, 1000.0f);
	EXPECT_EQ(_clock->GetDayNightTimes().duskStart, before.GetDayNightTimes().duskStart);
	// The move of the time continues on the next land
	_clock->ProcessTurn();
	auto expected = before;
	expected.ProcessTurn();
	EXPECT_FLOAT_EQ(_clock->GetClock().GetVisualTime(), expected.GetVisualTime());
}

// The testbed, a scenario and the start of a network game start as a new program, so their land starts at noon
TEST_F(SkyClockSystemTest, ALandAfterANewProgramStartsAtNoonAgain)
{
	_clock->StartLandClock();
	_clock->SetCycle({.duration = 1000.0f, .night = 0.23f, .change = 0.17f});
	_clock->SetTime(20.0f);
	_clock->GetClock().SetScale(0.0f);

	_clock->ForgetLandClock();
	_clock->KeepForNextLand();
	Entities().Reset();
	_clock->Initialize();
	_clock->StartLandClock();

	EXPECT_FLOAT_EQ(_clock->GetClock().GetScriptTime(), 12.0f);
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScale(), 1.0f);
	EXPECT_EQ(_clock->GetCycle().duration, DayNightClock::k_DefaultDuration);
	EXPECT_EQ(_clock->GetCycle().night, DayNightClock::k_DefaultNight);
	EXPECT_EQ(_clock->GetCycle().change, DayNightClock::k_DefaultChange);

	// The land after it keeps its clock again
	_clock->SetTime(18.0f);
	_clock->StartLandClock();
	EXPECT_FLOAT_EQ(_clock->GetClock().GetScriptTime(), 18.0f);
}

TEST_F(SkyClockSystemTest, ATurnMovesTheClockOn)
{
	const auto before = _clock->GetClock().GetVisualTime();
	_clock->ProcessTurn();
	EXPECT_GT(_clock->GetClock().GetVisualTime(), before);
	_clock->GetClock().SetRunning(false);
	const auto stopped = _clock->GetClock().GetVisualTime();
	_clock->ProcessTurn();
	EXPECT_FLOAT_EQ(_clock->GetClock().GetVisualTime(), stopped);
}

TEST_F(SkyClockSystemTest, TheMoonTakesItsPlaceFromTheClockBeforeTheTurnMovesIt)
{
	auto& moon = Entities().Get<ecs::components::Moon>(_clock->GetEntities().moon);
	EXPECT_EQ(moon.turnOffset, graphics::moon::k_OffsetBeforeFirstTurn);
	_clock->GetClock().SetScriptTime(23.0f);
	const auto hour = _clock->GetClock().GetScriptTime();
	_clock->PlaceMoon();
	_clock->ProcessTurn();
	EXPECT_EQ(moon.turnOffset, graphics::moon::Offset(hour));
	EXPECT_NE(_clock->GetClock().GetScriptTime(), hour);
}

TEST_F(SkyClockSystemTest, AfterALoadTheClockFindsTheSkysEntities)
{
	const auto entities = _clock->GetEntities();
	_clock->FindAfterLoad();
	EXPECT_EQ(_clock->GetEntities().dome, entities.dome);
	EXPECT_EQ(_clock->GetEntities().sun, entities.sun);
	EXPECT_EQ(_clock->GetEntities().moon, entities.moon);
}

TEST_F(SkySystemTest, TheShownSkyIsTheEntitiesOfTheClock)
{
	EXPECT_EQ(Sky().GetDome(), Clock().GetEntities().dome);
	EXPECT_EQ(Sky().GetSun(), Clock().GetEntities().sun);
	EXPECT_EQ(Sky().GetMoon(), Clock().GetEntities().moon);
}

TEST_F(SkySystemTest, SettingTheTimeBuildsTheWholeDomeAgain)
{
	Clock().SetTime(0.0f);
	EXPECT_FLOAT_EQ(Clock().GetClock().GetScriptTime(), 0.0f);
	const auto& dome = Entities().Get<components::SkyDome>(Sky().GetDome());
	EXPECT_FLOAT_EQ(dome.follow.Following(), Clock().GetCurrentNightSkyType());
	EXPECT_EQ(dome.follow.RowsDone(), 0);
}

// A saved world keeps how far the dome of the computer that saved followed the sky, but not the dome's picture. The
// renderer keeps its picture through the load, so the dome continues as it was before the load.
TEST_F(SkyClockSystemTest, ALoadKeepsHowFarTheShownDomeFollowsTheSky)
{
	auto& shown = Entities().Get<components::SkyDome>(_clock->GetEntities().dome);
	// The first frame builds all of the dome, then the dome follows the sky down to the night
	static_cast<void>(shown.follow.Advance(0.0f));
	static_cast<void>(shown.follow.Advance(1.5f));
	const auto before = shown.follow;
	ASSERT_EQ(before.RowsDone(), sky_dome::k_RowsPerFrame);

	_clock->KeepShownDome();
	Entities().Reset();
	// The saved dome had all of its picture built for the day
	const auto loaded = archetypes::SkyArchetype::Create();
	auto& saved = Entities().Get<components::SkyDome>(loaded.dome);
	static_cast<void>(saved.follow.Advance(0.0f));
	_clock->FindAfterLoad();

	const auto& dome = Entities().Get<components::SkyDome>(_clock->GetEntities().dome);
	EXPECT_FLOAT_EQ(dome.follow.Following(), before.Following());
	EXPECT_EQ(dome.follow.RowsDone(), before.RowsDone());
}

// With no dome before the load, the renderer has no picture of it: the dome builds all of its picture again
TEST_F(SkyClockSystemTest, ALoadWithNoShownDomeBuildsTheWholeDome)
{
	Entities().Reset();
	const auto loaded = archetypes::SkyArchetype::Create();
	auto& saved = Entities().Get<components::SkyDome>(loaded.dome);
	static_cast<void>(saved.follow.Advance(0.0f));
	_clock->FindAfterLoad();

	auto& dome = Entities().Get<components::SkyDome>(_clock->GetEntities().dome);
	const auto frame = dome.follow.Advance(_clock->GetCurrentNightSkyType());
	ASSERT_GE(frame.count, 1);
	EXPECT_EQ(frame.rows.at(0).first, 0);
	EXPECT_EQ(frame.rows.at(0).count, sky_dome::k_Rows);
}

// A load keeps the dome before the land starts again. The start of the land puts the clock at noon and builds all of the
// dome for noon. The dome after the load continues from the dome that the renderer showed, not from the noon dome.
TEST_F(SkySystemTest, ALoadKeepsTheShownDomeFromBeforeTheStartOfTheLand)
{
	Clock().SetTime(0.0f);
	const auto before = Entities().Get<components::SkyDome>(Sky().GetDome()).follow;
	ASSERT_GT(before.Following(), 0.0f);

	Clock().KeepShownDome();
	// The start of the land
	Clock().GetClock().Reset();
	Clock().SetTime(Clock().GetClock().GetScriptTime());
	ASSERT_EQ(Entities().Get<components::SkyDome>(Sky().GetDome()).follow.Following(), 0.0f);
	// The saved world takes the place of the land's entities
	Entities().Reset();
	static_cast<void>(archetypes::SkyArchetype::Create());
	Clock().FindAfterLoad();

	const auto& dome = Entities().Get<components::SkyDome>(Sky().GetDome());
	EXPECT_FLOAT_EQ(dome.follow.Following(), before.Following());
	EXPECT_EQ(dome.follow.RowsDone(), before.RowsDone());
}

// A saved game keeps the hour but not a move to another hour. After the load, the clock runs on from the loaded hour.
TEST_F(SkyClockSystemTest, ALoadOfASavedGameStopsAMoveOfTheClock)
{
	auto& clock = _clock->GetClock();
	const auto running = clock;
	clock.MoveScriptTime(0.0f, 60.0f);
	clock.ProcessTurn();
	auto moving = clock;
	auto free = running;
	free.ForceVisualTime(clock.GetVisualTime());

	_clock->ForceLoadedTime(clock.GetVisualTimes());
	clock.ProcessTurn();
	moving.ProcessTurn();
	free.ProcessTurn();

	EXPECT_FLOAT_EQ(clock.GetVisualTime(), free.GetVisualTime());
	EXPECT_NE(clock.GetVisualTime(), moving.GetVisualTime());
}

// The load of a saved game builds all of the dome again at once for the loaded hour, and not from the dome before the
// load
TEST_F(SkyClockSystemTest, ALoadOfASavedGameBuildsTheWholeDomeAtOnce)
{
	auto& shown = Entities().Get<components::SkyDome>(_clock->GetEntities().dome);
	static_cast<void>(shown.follow.Advance(0.0f));
	_clock->KeepShownDome();
	Entities().Reset();
	static_cast<void>(archetypes::SkyArchetype::Create());
	_clock->FindAfterLoad();
	_clock->GetClock().ForceVisualTime(0.0f);

	_clock->ForceLoadedTime(_clock->GetClock().GetVisualTimes());

	auto& dome = Entities().Get<components::SkyDome>(_clock->GetEntities().dome);
	EXPECT_FLOAT_EQ(dome.follow.Following(), 2.0f);
	const auto frame = dome.follow.Advance(_clock->GetCurrentNightSkyType());
	ASSERT_GE(frame.count, 1);
	EXPECT_EQ(frame.rows.at(0).first, 0);
	EXPECT_EQ(frame.rows.at(0).count, sky_dome::k_Rows);
}

// The saved game sets the hour before its cycle. Thus the dome jumps to the sky of the hour on the cycle of the land
// that was open before the load.
TEST_F(SkyClockSystemTest, TheDomeOfALoadedGameTakesTheHoursOfTheOpenLand)
{
	const auto before = _clock->GetClock().GetVisualTimes();
	auto& clock = _clock->GetClock();
	clock.SetCycle(DayNightClock::k_DefaultDuration, 0.3f, DayNightClock::k_DefaultChange);
	clock.ForceVisualTime(3.0f);
	ASSERT_FLOAT_EQ(_clock->GetCurrentNightSkyType(), 2.0f);

	_clock->ForceLoadedTime(before);

	const auto& dome = Entities().Get<components::SkyDome>(_clock->GetEntities().dome);
	EXPECT_FLOAT_EQ(dome.follow.Following(), DayNightClock::NightSkyType(3.0f, before));
	EXPECT_FLOAT_EQ(dome.follow.Following(), 0.0f);
}
