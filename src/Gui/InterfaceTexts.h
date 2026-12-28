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
#include <span>
#include <string_view>

#include "Common/Edition.h"

/// The names of the texts that the menus and the boxes of the interface show. Creature Isle shows its own texts at some
/// places, because these texts give the name of the game.
namespace openblack::gui::interface_texts
{

/// The name of the text at each place of the interface that names the game
struct Names
{
	/// The question before a change of a setting starts the game again
	std::string_view restartQuestion;
	/// The notice that the game starts again now
	std::string_view restartNotice;
	/// The question before the player deletes a profile
	std::string_view deleteQuestion;
	/// The question of the Quit button of the main page
	std::string_view quitQuestion;
	/// The label of the Quit button of the main page
	std::string_view quitButton;
	/// The label of the Quit arrow of the Options page
	std::string_view optionsQuit;
	/// The notice that a new video detail starts at the next start of the game
	std::string_view videoChange;
	/// The line that greets the player by the name of the profile
	std::string_view welcome;
	/// The box of the future scroll in the temple
	std::string_view futureRoom;
	/// The title of the multiplayer box that asks where the games are
	std::string_view findGames;
	/// The tab of the end box that opens the box of the winning conditions. It is empty when the edition has no such tab.
	std::string_view endBoxConditionsTab;
	/// The labels of the special slots of the save game room that have no save: slots 14 to 20. These are the numbers of
	/// help texts in the base game.
	std::array<uint32_t, 7> saveSlotLabels;
	/// The paragraphs of the help page that F2 shows. They are empty when the edition has no help page.
	std::array<std::string_view, 10> helpPage;

	bool operator==(const Names&) const = default;
};

/// The texts of the base game
inline constexpr Names k_BaseNames {
    .restartQuestion = "HELP_TEXT_DIALOG_RESTART_WARNING",
    .restartNotice = "HELP_TEXT_DIALOG_RESTART",
    .deleteQuestion = "HELP_TEXT_DIALOG_AERYOUSUREDELETE",
    .quitQuestion = "HELP_TEXT_DIALOG_QUIT_QUESTION",
    .quitButton = "HELP_TEXT_DIALOG_QUIT",
    .optionsQuit = "HELP_TEXT_DIALOG_QUIT",
    .videoChange = "HELP_TEXT_DIALOG_VIDEOCHANGE",
    .welcome = "HELP_TEXT_DIALOG_WELCOME",
    .futureRoom = "HELP_TEXT_DIALOG_ADDITION_129",
    .findGames = "HELP_TEXT_DIALOG_ADDITION_56",
    .endBoxConditionsTab = "HELP_TEXT_MULTIPLAYER_MAIN_TAB",
    // "Previous Land", three times "Auto Save Land: %3.0f", "Next Land", "Quick Save" and "Auto Save On Exit"
    .saveSlotLabels = {6688, 6690, 6690, 6690, 6689, 6661, 6691},
    .helpPage = {},
};

/// The texts of Creature Isle. Each one replaces the base text at the same place. The Quit button of the main page
/// says "Quit", and the Quit arrow of the Options page gives the full name of the game.
inline constexpr Names k_IsleNames {
    .restartQuestion = "HELP_TEXT_DIALOG_CI_RESTART_WARNING",
    .restartNotice = "HELP_TEXT_DIALOG_CI_RESTART",
    .deleteQuestion = "HELP_TEXT_CI_DELETE",
    .quitQuestion = "HELP_TEXT_DIALOG_CI_QUIT_QUESTION",
    .quitButton = "HELP_TEXT_CI_QUIT",
    .optionsQuit = "HELP_TEXT_QUIT_CI_FULL",
    .videoChange = "HELP_TEXT_DIALOG_VIDEOCHANGE_CI",
    .welcome = "HELP_TEXT_DIALOG_CI_WELCOME",
    .futureRoom = "HELP_TEXT_CREATURE_ISLES_FUTURE_ROOM_DIALOG_BOX",
    .findGames = "HELP_TEXT_MPFE_FG_CI_TITLE",
    .endBoxConditionsTab = {},
    // Five times "AutoSave", then "Quick Save" and "Auto Save On Exit"
    .saveSlotLabels = {3528, 3528, 3528, 3528, 3528, 6661, 6691},
    .helpPage = {"HELP_TEXT_F2_SCREEN_10", "HELP_TEXT_F2_SCREEN_20", "HELP_TEXT_F2_SCREEN_30", "HELP_TEXT_F2_SCREEN_40",
                 "HELP_TEXT_F2_SCREEN_50", "HELP_TEXT_F2_SCREEN_60", "HELP_TEXT_F2_SCREEN_70", "HELP_TEXT_F2_SCREEN_80",
                 "HELP_TEXT_F2_SCREEN_90", "HELP_TEXT_F2_SCREEN_100"},
};

/// The names of the interface texts of the edition
[[nodiscard]] constexpr const Names& NamesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseNames;
	case edition::Edition::CreatureIsle:
		return k_IsleNames;
	}
	return k_BaseNames;
}

/// The text scripts of the base game, in the order that the game reads them. The first script has the help texts.
inline constexpr std::array<std::string_view, 3> k_BaseScripts {"InfoScript2.txt", "InfoScriptPatch2.txt",
                                                                "InfoScriptMultiplayer2.txt"};
/// The text scripts of Creature Isle. It does not read the script of the winning conditions of network games. The
/// folder of the base game has that script, so a search for the file finds it.
inline constexpr std::array<std::string_view, 2> k_IsleScripts {"InfoScript2.txt", "InfoScriptPatch2.txt"};

/// The text scripts of the edition
[[nodiscard]] constexpr std::span<const std::string_view> ScriptsOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseScripts;
	case edition::Edition::CreatureIsle:
		return k_IsleScripts;
	}
	return k_BaseScripts;
}

} // namespace openblack::gui::interface_texts
