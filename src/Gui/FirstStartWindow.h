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
#include <string_view>

#include <glm/vec2.hpp>

#include "Online/FirstStartRules.h"

/// The first-start window of the desktop game with no install (deviation 313). The game has no game files yet, thus the
/// window uses the plain font of the debug GUI and none of the pictures of the game.
namespace openblack::gui::first_start
{

/// What the player typed in the window
struct Fields
{
	std::array<char, 64> name {};
	std::array<char, 64> password {};
	/// The folder of the game files as UTF-8
	std::array<char, 1024> folder {};
};

/// What the player did in the window in this frame
enum class Action : uint8_t
{
	None,
	/// Send the name and the password
	SignIn,
	/// Use the folder of the fields
	ChooseFolder,
	/// Choose another folder
	ChangeFolder,
	/// Try the download again
	Retry,
	/// Sign in with another account
	SignInAgain,
	/// Stop the download
	Stop,
	/// Start the game on the kept folder with no network
	PlayWithNoNetwork,
	/// Close the window and stop the game
	Quit,
};

struct View
{
	const online::first_start::Flow& flow;
	online::GameFilesDownload::Progress progress;
	/// The name of the account that is signed in, else empty
	std::string_view account;
	/// The size of the window of the game in pixels
	glm::u16vec2 size;
};

/// Draws the window in the current frame of the debug GUI, and gives what the player did
[[nodiscard]] Action Draw(const View& view, Fields& fields);

} // namespace openblack::gui::first_start
