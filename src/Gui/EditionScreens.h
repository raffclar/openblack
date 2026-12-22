/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "Common/Edition.h"

/// The files of the screens that the game shows as it starts and while a land loads, for each edition.
///
/// The base game takes the logo pictures, the pre-intro and the tip pictures from its films. Creature Isle has no film
/// player: it shows two logo pictures and one of 19 tip pictures from JPEG files. The game selects these files one time,
/// as it starts. Then the screens read them and do not know the edition.
namespace openblack::edition_screens
{

/// Where a screen gets its pictures
enum class PictureSource : uint8_t
{
	/// The frames of a film, one frame for each picture
	FilmFrames,
	/// One JPEG file for each picture: a stem, the number of the picture from 1, then ".jpg"
	NumberedFiles,
};

/// The pictures and the texts of the tips screen
struct TipFiles
{
	PictureSource source {PictureSource::FilmFrames};
	/// The film of the pictures, when they come from a film
	std::string_view film;
	/// The stem of the picture files, when they are files
	std::string_view pictureStem;
	/// The tips that the clock picks from
	int32_t count {0};
	/// The names of the texts: this prefix, then the number of the text from 1 in two digits
	std::string_view textPrefix;
	/// Each pick of a tip adds one to the count of the plays of the computer
	bool countsPlays {false};
	/// The tips, from 0, that the clock picks again while the count of the plays is less than playsBeforeAllTips
	std::span<const int32_t> heldBackFromNewPlayers;
	/// The count of the plays from which the clock can give every tip
	uint32_t playsBeforeAllTips {0};
};

/// The files of the screens of one edition
struct ScreenFiles
{
	PictureSource logoSource {PictureSource::FilmFrames};
	/// The film of the logo pictures, when they come from a film
	std::string_view logoFilm;
	/// The stems of the logo picture files, in the order the game tries them. The first stem whose first picture exists
	/// gives all the pictures.
	std::span<const std::string_view> logoStems;
	/// The film that plays after the logos on a first run. Empty when the edition has none.
	std::string_view preIntroFilm;
	TipFiles tips;
};

/// The screens of the edition
[[nodiscard]] const ScreenFiles& ScreenFilesOf(edition::Edition edition) noexcept;

/// The file of a picture: the stem, the number from 1, then ".jpg"
[[nodiscard]] std::string NumberedPicture(std::string_view stem, int32_t number);

/// The name of the text of a tip, from 0: the prefix, then the number of the tip from 1 in two digits
[[nodiscard]] std::string TipTextName(std::string_view prefix, int32_t tip);

/// The tip, from 0, that a game which counts its plays shows. The pick is the count of 16 ms of the clock, in the range
/// of the tips. While the count of the plays is low, the game reads the clock again for each tip that it holds back.
[[nodiscard]] int32_t PickCountedTip(const std::function<uint32_t()>& milliseconds, uint32_t plays, const TipFiles& tips);

} // namespace openblack::edition_screens
