/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "EditionScreens.h"

#include <algorithm>

#include <fmt/format.h>

namespace openblack::edition_screens
{
namespace
{

/// The base game has no logo picture files
constexpr std::array<std::string_view, 0> k_NoStems {};
/// The tips that the base game holds back are in its own pick rule
constexpr std::array<int32_t, 0> k_NoTips {};

/// Creature Isle reads the logo pictures from the disc first, then from its data folder. The folder of the game is the
/// disc for openblack.
constexpr std::array<std::string_view, 2> k_IsleLogoStems {"logo", "Data/logo"};
/// Creature Isle does not show these tips before the fifth play: they tell of the apprentice and of Shift and C
constexpr std::array<int32_t, 4> k_IsleTipsForLaterPlays {1, 11, 12, 18};

constexpr ScreenFiles k_BaseScreens {
    .logoSource = PictureSource::FilmFrames,
    .logoFilm = "Data/logo.bik",
    .logoStems = k_NoStems,
    .preIntroFilm = "Data/pre_intro.bik",
    .tips = {.source = PictureSource::FilmFrames,
             .film = "Data/tips.bik",
             .pictureStem = {},
             .count = 34,
             .textPrefix = "HELP_TEXT_TOTD_",
             .countsPlays = false,
             .heldBackFromNewPlayers = k_NoTips,
             .playsBeforeAllTips = 0},
};

constexpr ScreenFiles k_IsleScreens {
    .logoSource = PictureSource::NumberedFiles,
    .logoFilm = {},
    .logoStems = k_IsleLogoStems,
    .preIntroFilm = {},
    .tips = {.source = PictureSource::NumberedFiles,
             .film = {},
             .pictureStem = "Data/Tips/tips",
             .count = 19,
             .textPrefix = "HELP_TEXT_CREATURE_ISLE_TOTD_",
             .countsPlays = true,
             .heldBackFromNewPlayers = k_IsleTipsForLaterPlays,
             .playsBeforeAllTips = 5},
};

} // namespace

const ScreenFiles& ScreenFilesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseScreens;
	case edition::Edition::CreatureIsle:
		return k_IsleScreens;
	}
	return k_BaseScreens;
}

std::string NumberedPicture(std::string_view stem, int32_t number)
{
	return fmt::format("{}{}.jpg", stem, number);
}

std::string TipTextName(std::string_view prefix, int32_t tip)
{
	return fmt::format("{}{:02}", prefix, tip + 1);
}

int32_t PickCountedTip(const std::function<uint32_t()>& milliseconds, uint32_t plays, const TipFiles& tips)
{
	if (tips.count <= 0)
	{
		return 0;
	}
	const bool newPlayer = plays < tips.playsBeforeAllTips;
	while (true)
	{
		const auto tip = static_cast<int32_t>((milliseconds() >> 4) % static_cast<uint32_t>(tips.count));
		if (!newPlayer || std::ranges::find(tips.heldBackFromNewPlayers, tip) == tips.heldBackFromNewPlayers.end())
		{
			return tip;
		}
	}
}

} // namespace openblack::edition_screens
