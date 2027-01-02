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
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "SaveSlots.h"

// The saves that the game does by itself, with no name from the player: the autosaves, the quick save, the save as the
// player leaves the game and the saves that scripts ask for.
namespace openblack::gamesave
{

/// An autosave comes when more turns than this go by after the last autosave: ten minutes of game time
inline constexpr uint32_t k_AutosaveInterval = 6000;
/// The web game autosaves after five minutes of game time. The player of a browser can lose the page at any time.
inline constexpr uint32_t k_WebAutosaveInterval = 3000;
/// The game does not autosave in the Gods' Playground
inline constexpr uint32_t k_PlaygroundLand = 6;
/// A quick save or a quick load needs more turns than this after the last one
inline constexpr int32_t k_QuickTurnGap = 3;

/// What the game looks at at the end of each turn to know whether an autosave is due
struct AutosaveState
{
	/// The player's option for autosaves
	bool autosaveOn {true};
	bool gameOver {false};
	/// A script holds the widescreen for a cut scene
	bool scriptCutScene {false};
	bool paused {false};
	/// The game is a network game, which never saves
	bool networkGame {false};
	/// The view of the camera belongs to a script: its own camera, a camera of two things or the cannon camera
	bool cameraHeldByScript {false};
	/// A fade colour of a script covers the screen, a little or fully
	bool screenFaded {false};
	uint32_t land {0};
	uint32_t turn {0};
	uint32_t lastAutosaveTurn {0};
	/// The count of turns after the last autosave that the next autosave must pass
	uint32_t interval {k_AutosaveInterval};
};

/// The interval of the autosaves: the web game autosaves more frequently than the desktop game
[[nodiscard]] constexpr uint32_t AutosaveInterval(bool webGame)
{
	return webGame ? k_WebAutosaveInterval : k_AutosaveInterval;
}

/// Whether the game autosaves at the end of this turn. The count of turns since the last autosave wraps as a whole
/// number with no sign.
[[nodiscard]] constexpr bool AutosaveDue(const AutosaveState& state)
{
	return state.autosaveOn && !state.gameOver && !state.scriptCutScene && !state.networkGame && !state.cameraHeldByScript &&
	       state.land != k_PlaygroundLand && state.turn - state.lastAutosaveTurn > state.interval && !state.paused &&
	       !state.screenFaded;
}

/// The slot of an autosave: the autosaves of each land go in turn into the autosave slots, by the count of the land's
/// autosaves that the player's profile keeps
[[nodiscard]] constexpr uint32_t AutosaveSlot(uint32_t landAutosaves, const SlotRules& rules = k_BaseSlotRules)
{
	return rules.firstAutosaveSlot + (landAutosaves % rules.autosaveSlotCount);
}

/// Whether a script stops the keys of the quick save and the quick load: with its cinema bars in each game, and with its
/// camera when the rules say so
[[nodiscard]] constexpr bool ScriptStopsQuickKeys(const SlotRules& rules, bool scriptCutScene, bool cameraHeldByScript)
{
	return scriptCutScene || (rules.viewStopsQuickKeys && cameraHeldByScript);
}

/// Whether the key of the quick save or the quick load does its work: not in a network game, not while a script stops
/// it, not after the game is over, and only when the turn is more than three turns from the turn of the last one,
/// forward or back
[[nodiscard]] constexpr bool QuickTurnAllowed(uint32_t turn, uint32_t lastTurn, bool gameOver, bool scriptStops,
                                              bool networkGame)
{
	if (gameOver || scriptStops || networkGame)
	{
		return false;
	}
	const auto difference = static_cast<int32_t>(lastTurn - turn);
	// The game takes the size of the difference with 32 bits, so the most negative difference stays negative
	const auto size = difference < 0 ? static_cast<int32_t>(0u - static_cast<uint32_t>(difference)) : difference;
	return size > k_QuickTurnGap;
}

/// What the game looks at as the player leaves a game, to know whether it saves into the slot of the save on exit
struct ExitSaveState
{
	bool gameOver {false};
	bool skirmish {false};
	/// The game is a network game, which never saves
	bool networkGame {false};
	uint32_t land {0};
};

/// Whether the game saves into the slot of the save on exit as the player leaves the game. Once the game is over the
/// game does not save, so the saves that the player had stay. A skirmish, a network game and the Gods' Playground do not
/// save either.
[[nodiscard]] constexpr bool ExitSaveAllowed(const ExitSaveState& state)
{
	return !state.gameOver && !state.skirmish && !state.networkGame && state.land != k_PlaygroundLand;
}

/// The name of a save that the game does by itself: the slot's help text, with the land's number in the place of a
/// number in the text ("%3.0f" writes the number right-aligned in three characters)
[[nodiscard]] std::u16string InstantSaveName(std::u16string_view text, uint32_t land);

/// The slot that a packet of a save holds: the whole part of the number, in 16 bits. A number that does not fit in 32
/// bits, or a value that is not a number, gives the word 0, as the game gives the bits 0x80000000 for it.
[[nodiscard]] constexpr uint16_t PacketSlotWord(float number)
{
	// NOLINTNEXTLINE(readability-simplify-boolean-expr): The negated test also takes a value that is not a number.
	if (!(number > -2147483648.0f && number < 2147483648.0f))
	{
		return 0;
	}
	return static_cast<uint16_t>(static_cast<uint32_t>(static_cast<int32_t>(number)) & 0xFFFFu);
}

/// In Creature Isle, a script asks for an instant save of a slot as a packet of the player does. The packet goes with
/// the other packets of the computer after the turns of the frame. The next turn then saves the slot, after the commands
/// of the players. Each request makes one save.
class AskedSlotSaves
{
public:
	/// A script asks for the save of a slot
	void Ask(uint32_t slot) { _asked.push_back(slot); }
	/// After the turns of the frame: the asked saves go with the packets of the computer
	void Send()
	{
		_sent.insert(_sent.end(), _asked.begin(), _asked.end());
		_asked.clear();
	}
	/// At the start of a turn: the saves that were sent, in the order of the requests. The list is then empty.
	[[nodiscard]] std::vector<uint32_t> TakeSent() { return std::exchange(_sent, {}); }
	/// A new land removes the requests
	void Clear()
	{
		_asked.clear();
		_sent.clear();
	}

private:
	std::vector<uint32_t> _asked;
	std::vector<uint32_t> _sent;
};

} // namespace openblack::gamesave
