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

#include <string>
#include <string_view>
#include <vector>

/// Reads the map script that the game runs when a new game starts (Scripts/map.txt in the base game). Each edition names
/// its map script (edition::StartFilesOf).
/// The shipped map script has one command: LOAD_FEATURE_SCRIPT, which names the land script of the first land.
namespace openblack::lhscriptx::map_script
{

/// The command that names a land script to load
constexpr std::string_view k_LoadFeatureScript = "LOAD_FEATURE_SCRIPT";
/// The command of Creature Isle that tells how the story starts
constexpr std::string_view k_SetStartup = "SET_STARTUP";

/// How the story of a new game starts. The map script of Creature Isle selects it with SET_STARTUP.
enum class StartupMode : uint8_t
{
	/// The game asks the start-of-game question as usual
	Default,
	/// The game always asks the start-of-game question
	AllowSkip,
	/// The game never asks the start-of-game question, so the intro always plays
	ForceIntro,
};

/// Gives the path of each LOAD_FEATURE_SCRIPT command in the source, in the order of the source.
/// The paths are as the script writes them, for example ".\scripts\land1.txt".
/// The function ignores all other commands and the REM lines.
[[nodiscard]] std::vector<std::string> FeatureScripts(const std::string& source);

/// The start mode that the SET_STARTUP commands of the source select. The mode starts as Default, and each command
/// changes it in the order of the source. The word "Default", "AllowSkip" or "ForceIntro" selects that mode, in any
/// letter case. Another word does not change the mode.
[[nodiscard]] StartupMode Startup(const std::string& source);

} // namespace openblack::lhscriptx::map_script
