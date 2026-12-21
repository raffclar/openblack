/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "Gui/EditionScreens.h"
#include "Gui/LoadingScreenRules.h"

using namespace openblack::edition_screens;
using openblack::edition::Edition;

namespace
{

/// A clock that gives its times in order, then the last time again
class FakeClock
{
public:
	explicit FakeClock(std::vector<uint32_t> times)
	    : _times(std::move(times))
	{
	}
	uint32_t operator()()
	{
		const auto now = _times.at(std::min(_reads, _times.size() - 1));
		++_reads;
		return now;
	}
	[[nodiscard]] size_t Reads() const noexcept { return _reads; }

private:
	std::vector<uint32_t> _times;
	size_t _reads {0};
};

/// The time whose count of 16 ms gives this tip of 19
constexpr uint32_t TimeOfIsleTip(uint32_t tip)
{
	return tip * 16;
}

uint32_t ReadClock(FakeClock& clock)
{
	return clock();
}

} // namespace

TEST(EditionScreens, TheBaseGameTakesItsPicturesFromItsFilms)
{
	const auto& files = ScreenFilesOf(Edition::Base);
	EXPECT_EQ(files.logoSource, PictureSource::FilmFrames);
	EXPECT_EQ(files.logoFilm, "Data/logo.bik");
	EXPECT_EQ(files.preIntroFilm, "Data/pre_intro.bik");
	EXPECT_EQ(files.tips.source, PictureSource::FilmFrames);
	EXPECT_EQ(files.tips.film, "Data/tips.bik");
	EXPECT_EQ(files.tips.count, openblack::loading::k_TipCount);
	EXPECT_FALSE(files.tips.countsPlays);
	// The names of the texts are the names of the base rule
	for (const int32_t tip : {0, 1, 33})
	{
		EXPECT_EQ(TipTextName(files.tips.textPrefix, tip), openblack::loading::TipTextName(tip));
	}
}

TEST(EditionScreens, CreatureIsleTakesItsPicturesFromJpegFiles)
{
	const auto& files = ScreenFilesOf(Edition::CreatureIsle);
	EXPECT_EQ(files.logoSource, PictureSource::NumberedFiles);
	ASSERT_EQ(files.logoStems.size(), 2u);
	// The disc first, then the data folder
	EXPECT_EQ(NumberedPicture(files.logoStems[0], 1), "logo1.jpg");
	EXPECT_EQ(NumberedPicture(files.logoStems[1], 2), "Data/logo2.jpg");
	// Creature Isle has no film player, thus no pre-intro
	EXPECT_TRUE(files.preIntroFilm.empty());
	EXPECT_EQ(files.tips.source, PictureSource::NumberedFiles);
	EXPECT_EQ(files.tips.count, 19);
	EXPECT_EQ(NumberedPicture(files.tips.pictureStem, 1), "Data/Tips/tips1.jpg");
	EXPECT_EQ(NumberedPicture(files.tips.pictureStem, 19), "Data/Tips/tips19.jpg");
	// Tip 0 has the text number 8002, the first of the tips of Creature Isle
	EXPECT_EQ(TipTextName(files.tips.textPrefix, 0), "HELP_TEXT_CREATURE_ISLE_TOTD_01");
	EXPECT_EQ(TipTextName(files.tips.textPrefix, 18), "HELP_TEXT_CREATURE_ISLE_TOTD_19");
	EXPECT_TRUE(files.tips.countsPlays);
}

TEST(EditionScreens, TheClockPicksTheTipByItsCountOf16Milliseconds)
{
	const auto& tips = ScreenFilesOf(Edition::CreatureIsle).tips;
	for (const uint32_t tip : {0u, 2u, 10u, 17u})
	{
		FakeClock clock({TimeOfIsleTip(tip)});
		EXPECT_EQ(PickCountedTip([&clock] { return ReadClock(clock); }, 1, tips), static_cast<int32_t>(tip));
	}
	// The count goes round the 19 tips, and the last 4 bits do not change the pick
	FakeClock round({(19 * 16) + 15});
	EXPECT_EQ(PickCountedTip([&round] { return ReadClock(round); }, 9, tips), 0);
}

TEST(EditionScreens, ANewPlayerDoesNotGetFourTipsBeforeTheFifthPlay)
{
	const auto& tips = ScreenFilesOf(Edition::CreatureIsle).tips;
	for (const uint32_t held : {1u, 11u, 12u, 18u})
	{
		// The game reads the clock again until it gives another tip
		FakeClock clock({TimeOfIsleTip(held), TimeOfIsleTip(held), TimeOfIsleTip(3)});
		EXPECT_EQ(PickCountedTip([&clock] { return ReadClock(clock); }, 4, tips), 3);
		EXPECT_EQ(clock.Reads(), 3u);
		// From the fifth play on, each tip can show
		FakeClock later({TimeOfIsleTip(held)});
		EXPECT_EQ(PickCountedTip([&later] { return ReadClock(later); }, 5, tips), static_cast<int32_t>(held));
	}
}
