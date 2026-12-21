/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

/// The scripts' switches that change as a script takes or gives back the camera or the dialogue
namespace openblack::script::switches
{

/// The switches a change of control sets; a switch left empty is left as it is
struct SwitchChanges
{
	/// The scripts' switch for the leashes (see leash_rope::Shown)
	std::optional<bool> leashesDrawn;
	/// The challenge scrolls are drawn (the signs always are)
	std::optional<bool> highlightsDrawn;
	/// In Creature Isle, the score boards are drawn
	std::optional<bool> scoreboardsDrawn;
	/// The creatures of the other players are heard in their own voices
	std::optional<bool> otherCreatureVoices;
	/// In Creature Isle, the villagers' clips make their ordinary sounds
	std::optional<bool> villagerSounds;

	bool operator==(const SwitchChanges&) const = default;
};

/// A script takes the camera: out in the world the scrolls go and the leashes' switch goes off (the ropes then hide in
/// its cinema bars and while the hand is put away). The score boards of Creature Isle show. Inside the temple nothing
/// changes.
[[nodiscard]] constexpr SwitchChanges CameraTaken(bool insideTemple)
{
	if (insideTemple)
	{
		return {};
	}
	return {.leashesDrawn = false, .highlightsDrawn = false, .scoreboardsDrawn = true};
}

/// The script gives the camera back, or stops while it has it: the leashes, the scrolls and the score boards are drawn
/// again, the other players' creatures are heard again whatever the script asked for, and the villagers' clips make
/// their sounds again
[[nodiscard]] constexpr SwitchChanges CameraReleased()
{
	return {.leashesDrawn = true,
	        .highlightsDrawn = true,
	        .scoreboardsDrawn = true,
	        .otherCreatureVoices = true,
	        .villagerSounds = true};
}

/// The script with the dialogue gives it back at its end: the other players' creatures are heard again, and the villagers'
/// clips make their sounds again. A script that stops while it has the dialogue leaves the switches as they are.
[[nodiscard]] constexpr SwitchChanges DialogueEnded()
{
	return {.otherCreatureVoices = true, .villagerSounds = true};
}

} // namespace openblack::script::switches
