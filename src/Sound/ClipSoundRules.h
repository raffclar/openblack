/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include "Common/Edition.h"

namespace openblack::audio::clip_sounds
{

/// The rules of the sounds of the clips that are different in each game
struct SoundRules
{
	/// The villagers' banter is quiet while a script holds the widescreen bars for its cut scene
	bool banterQuietInCutScene {false};
	/// In a script's cut scene, the normal footstep of a villager that no script holds stops the rest of the clip. When
	/// this is false, only that footstep is quiet.
	bool cutSceneFootstepStopsClip {true};
};

/// The rules of the base game
inline constexpr SoundRules k_BaseRules {};
/// The rules of Creature Isle: the banter is quiet in a cut scene, and a footstep in a cut scene is quiet alone
inline constexpr SoundRules k_IsleRules {.banterQuietInCutScene = true, .cutSceneFootstepStopsClip = false};

/// The rules of a game. The game selects them one time, when it starts.
[[nodiscard]] constexpr const SoundRules& RulesOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseRules;
	case edition::Edition::CreatureIsle:
		return k_IsleRules;
	}
	return k_BaseRules;
}

} // namespace openblack::audio::clip_sounds
