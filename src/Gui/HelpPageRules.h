/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

/// When F2 shows the help page of Creature Isle. These rules keep no game state, so the game and the tests share them.
namespace openblack::gui::help_page
{

/// What the game does as the player presses F2
struct Situation
{
	/// A skirmish on a playground land of the land menu
	bool skirmish {false};
	bool networkGame {false};
	/// The player is in the temple
	bool inTemple {false};
	/// A box on the screen takes the keyboard, so F2 goes to the box
	bool boxTakesKeys {false};
	/// A script has the cinema bars in for its cut scene
	bool scriptHoldsCinemaBars {false};
};

/// Whether F2 shows the help page. F2 does nothing in a skirmish, in a network game, in the temple, while a box takes the
/// keyboard, or while a script has the cinema bars in.
[[nodiscard]] constexpr bool MayShow(const Situation& situation) noexcept
{
	return !situation.skirmish && !situation.networkGame && !situation.inTemple && !situation.boxTakesKeys &&
	       !situation.scriptHoldsCinemaBars;
}

} // namespace openblack::gui::help_page
