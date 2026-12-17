/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <span>
#include <string>
#include <string_view>

#include "Common/Edition.h"

/// The spelling of the texts of each game. The texts of the base game use British spelling. The original Creature Isle
/// uses American spelling in its new texts. openblack changes these words to the British spelling of the base game
/// (deviation CI-1 of Creature Isle).
namespace openblack::gui::spelling
{

/// A word of the texts and the word that replaces it, both in lower case
struct WordChange
{
	std::u16string_view from;
	std::u16string_view to;
};

/// The American words of the texts of Creature Isle, with their British spelling. The list holds each American word
/// that the texts of Creature Isle have and that has a British spelling.
inline constexpr std::array<WordChange, 27> k_IsleBritishWords {{
    {.from = u"armor", .to = u"armour"},
    {.from = u"behavior", .to = u"behaviour"},
    {.from = u"center", .to = u"centre"},
    {.from = u"centers", .to = u"centres"},
    {.from = u"characterization", .to = u"characterisation"},
    {.from = u"color", .to = u"colour"},
    {.from = u"colored", .to = u"coloured"},
    {.from = u"defense", .to = u"defence"},
    {.from = u"favor", .to = u"favour"},
    {.from = u"favorite", .to = u"favourite"},
    {.from = u"fertilized", .to = u"fertilised"},
    {.from = u"flavor", .to = u"flavour"},
    {.from = u"harmonize", .to = u"harmonise"},
    {.from = u"honor", .to = u"honour"},
    {.from = u"honored", .to = u"honoured"},
    {.from = u"humor", .to = u"humour"},
    {.from = u"maneuver", .to = u"manoeuvre"},
    {.from = u"marvelous", .to = u"marvellous"},
    {.from = u"mesmerized", .to = u"mesmerised"},
    {.from = u"neighbor", .to = u"neighbour"},
    {.from = u"odor", .to = u"odour"},
    {.from = u"recognize", .to = u"recognise"},
    {.from = u"savior", .to = u"saviour"},
    {.from = u"summarized", .to = u"summarised"},
    {.from = u"synchronize", .to = u"synchronise"},
    {.from = u"synchronized", .to = u"synchronised"},
    {.from = u"vapourized", .to = u"vapourised"},
}};

/// The words that the texts of the edition change. The base game changes none.
[[nodiscard]] constexpr std::span<const WordChange> WordChangesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {};
	case edition::Edition::CreatureIsle:
		return k_IsleBritishWords;
	}
	return {};
}

/// The text with each word of the list changed. A word is a run of the letters A to Z, in any letter case, between two
/// characters that are not letters. The new word keeps the letter case of the old word: all small letters, a capital
/// letter first, or all capital letters. The text stays the same when the list is empty.
[[nodiscard]] std::u16string ChangeWords(std::u16string_view text, std::span<const WordChange> changes);

} // namespace openblack::gui::spelling
