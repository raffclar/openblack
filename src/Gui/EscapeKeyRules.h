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

#include <chrono>
#include <optional>
#include <string_view>

#include "Common/Edition.h"

/// What the Escape key does in play, once a full-screen video and the game's open dialogs have had their turn. Free of
/// game state so that the game and the tests share it.
namespace openblack::escape_key
{

/// Escape doesn't open the menu again until this long after it last closed
inline constexpr std::chrono::milliseconds k_MenuReopenGuard {300};

/// The land number of the Gods' Playground
inline constexpr int32_t k_GodsPlaygroundLand = 6;

/// What the game is doing as Escape is pressed
struct Situation
{
	/// Shift or Ctrl is held
	bool shiftOrCtrl {false};
	/// A script has the cinema bars in for its cut scene
	bool scriptHoldsCinemaBars {false};
	/// A help script holds the dialogue
	bool helpScriptHoldsDialogue {false};
	/// A single player game on the Gods' Playground
	bool inGodsPlayground {false};
	/// No screen fade is under way and the screen isn't faded
	bool screenClear {true};
	/// One of the Gods' Playground's lessons is running, as it is when the player has just gone there
	bool playgroundLessonRunning {false};
	/// How long ago the menu last closed, nothing if it hasn't since the game started
	std::optional<std::chrono::milliseconds> sinceMenuClosed;
	/// The game is over: the temple of the player is in its destruction
	bool gameOver {false};
	/// In Creature Isle, a script holds the camera: its own camera, a camera on two things or the cannon view. Escape
	/// then does not open the menu, and the scripts can read the key.
	bool scriptCameraKeepsEscape {false};
};

/// Whether a camera that a script holds keeps Escape from the menu. In Creature Isle it does. In the base game, only the
/// cinema bars of a script keep Escape from the menu.
[[nodiscard]] constexpr bool ScriptCameraKeepsEscape(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return false;
	case edition::Edition::CreatureIsle:
		return true;
	}
	return false;
}

enum class Outcome : uint8_t
{
	Nothing,
	OpenMenu,
	/// "Are you sure you want to leave the Gods' Playground?", the game paused for the answer
	AskLeavePlayground,
	/// The Playground's lesson ends: its scripts start again with the land's own running control
	EndPlaygroundLesson,
	/// "Are you sure you want to start a completely new game?", with a Yes and a No. The game does not pause for it.
	AskNewGame,
};

struct Response
{
	Outcome outcome {Outcome::Nothing};
	/// The help scripts stop, and both advisors are cut short in what they say
	bool stopHelpScripts {false};
	/// The screen's fade is put back to clear at once
	bool clearScreenFade {false};
};

/// The main menu as a box of the screen, from one frame to the next
struct MainMenuChange
{
	/// The main menu was the box that takes the input in the last frame
	bool wasActive {false};
	/// The main menu is the box that takes the input now
	bool active {false};
	/// A click on the tab of the main menu closed all the boxes and showed the main menu again
	bool shownAgain {false};
};

/// Whether the time from which Escape waits to open the menu starts again. It starts each time that the main menu stops
/// being the box that takes the input: the menu closes, another page or a question shows over it, or the tab of the
/// main menu closes all the boxes and shows the main menu again.
[[nodiscard]] constexpr bool MainMenuLeft(const MainMenuChange& change) noexcept
{
	return (change.wasActive && !change.active) || change.shownAgain;
}

/// Whether the menu may open, given how long ago it last closed
[[nodiscard]] bool MenuMayOpen(std::optional<std::chrono::milliseconds> sinceMenuClosed) noexcept;

/// What Escape does. While a script has the cinema bars in, nothing: there is no skipping a script's cut scene. In
/// Creature Isle, Escape also does nothing while a script holds the camera. Once the
/// game is over, Escape asks about a new game, with Shift, Ctrl or Alt too, and does nothing else.
[[nodiscard]] Response Respond(const Situation& situation) noexcept;

/// The reason that Escape does not open the menu in this situation. It is empty when Escape opens the menu.
[[nodiscard]] std::string_view WhyMenuStaysShut(const Situation& situation) noexcept;

} // namespace openblack::escape_key
