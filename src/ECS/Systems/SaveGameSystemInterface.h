/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <ChallengePictureFiles.h>
#include <SaveSlots.h>
#include <WorldFile.h>

#include "Temple/SaveGameRoomRules.h"

namespace openblack::ecs::systems
{

/// The saved games of the current player. A slot keeps the whole world in openblack's own layout, and each creature's
/// record in the game's layout, its mind file and its player's leash on it. A save writes its world files to temporary
/// files first, and they take the place of the old files only when every write is complete. A load puts the whole world
/// of the slot in place of the land that is open. A slot of the game itself (its world file in the game's layout) loads
/// its creatures into the land that is open. A save after such a load also writes the game's file again, with the
/// creatures as openblack has them.
class SaveGameSystemInterface
{
public:
	struct Slot
	{
		/// The slot that the info file keeps
		uint32_t slot {0};
		/// The land of the folder for each land that keeps the save, or 0 for the slot's own folder
		uint32_t land {0};
		std::u16string date;
		std::u16string name;
	};

	/// A creature that came from a world file in the game's layout: whether the record that a save writes for it now has
	/// the same bytes as the file's record
	struct VanillaCheck
	{
		/// The number of the creature in the stream of the file
		uint32_t number {0};
		uint32_t entity {0};
		bool same {false};
		/// The size of the file's record
		size_t size {0};
		/// The first byte of the record that is not the same
		std::optional<size_t> firstDifference;
	};

	/// How the system takes back the pictures of the screen that it asked the renderer for
	struct Screens
	{
		/// The picture made under a name, once; none while it is not made
		std::function<std::optional<std::vector<uint8_t>>(const std::string& name)> take;
		/// Whether the renderer gave up the picture under a name
		std::function<bool(const std::string& name)> failed;
	};

	virtual ~SaveGameSystemInterface() = default;

	/// Saves the game into the slot with the name. Returns whether it wrote every file.
	virtual bool Save(uint32_t slot, std::u16string_view name) = 0;
	/// Loads the creatures of the slot into the land that is open. Returns whether the slot's land is open and the
	/// slot has a creature that the land has.
	virtual bool Load(uint32_t slot) = 0;
	/// The saved games that the save game room lists, in its order: the folders of the slots in the order the system
	/// lists them, each with its world file and its info file. The autosaves are those of the current land, the previous
	/// land's save that of the land before and the next land's save that of the land after.
	[[nodiscard]] virtual std::vector<Slot> Slots() const = 0;
	/// Deletes the saved game of the slot that the save game room lists: the files in its folder. A folder in the
	/// folder stays, and so does the folder that holds it. Returns whether the room listed a save in the slot.
	virtual bool Delete(uint32_t slot) = 0;
	/// A file of the saved games' pictures, by its name, nothing when there is none
	[[nodiscard]] virtual std::optional<std::vector<uint8_t>> ReadPictureFile(std::string_view name) const = 0;
	/// What the save game room's list and small pictures come from now. The stamp changes when the game starts to write a
	/// save or the picture of a slot, deletes a save, or when the player or the land changes.
	[[nodiscard]] virtual temple::save_game_room::SavedGamesStamp GetSavedGamesStamp() const = 0;
	/// After a load of a world file in the game's layout: the creatures of the file, and whether openblack writes their
	/// records with the same bytes now
	[[nodiscard]] virtual std::vector<VanillaCheck> CheckVanillaRecords() const = 0;

	/// The whole world at the end of the last turn, as the bytes of a world file in openblack's own layout, with no file
	/// and no picture. The game server sends it to a player who comes back to a network game.
	[[nodiscard]] virtual std::vector<uint8_t> WorldState() { return {}; }
	/// Gets the bytes of a world state in parts, in their order
	using WorldStateSink = std::function<void(std::span<const uint8_t>)>;
	/// Makes ready the data that each world state uses, so that the first world state takes no more time than the next
	virtual void PrepareWorldState() {}
	/// The same bytes as WorldState, in two steps. The game thread takes copies of the world now. The function that it
	/// gives makes the bytes from the copies later, on another thread, while the world turns. The function gives the bytes
	/// to the sink one chunk after the other, so that it does not keep all the bytes in memory at one time.
	[[nodiscard]] virtual std::function<void(const WorldStateSink&)> WorldStateLater()
	{
		return [](const WorldStateSink& /*sink*/) {};
	}
	/// Puts back the whole world from the bytes that WorldState gave. The land of the bytes starts again, and the world
	/// goes on from the turn of the bytes. Returns whether the world loaded.
	virtual bool LoadWorldState(std::span<const uint8_t> /*bytes*/) { return false; }
	/// Puts back the world state that a game server sent. The state must be of the land that is open, and its scripts must
	/// run the program that the land loaded: the game opens no file that the state names and runs no code that the
	/// state brings. Returns whether the world loaded.
	virtual bool LoadServerWorldState(std::span<const uint8_t> /*bytes*/) { return false; }

	/// The player goes into the temple: the game takes a picture of the screen for the saves that come next
	virtual void TakeTemplePicture() = 0;
	/// A save that the game does by itself into the slot: a new picture of the screen, and the slot's own name. Returns
	/// whether it wrote every file of the world.
	virtual bool InstantSave(uint32_t slot) = 0;
	/// A script asks for an instant save of a slot, as a packet of the player of this computer does. In Creature Isle,
	/// the save of the script goes this way.
	virtual void AskSlotSave([[maybe_unused]] uint32_t slot) {}
	/// After the turns of the frame: the asked saves go with the commands that this computer sends
	virtual void SendAskedSlotSaves() {}
	/// At the start of a turn, after the commands of the players: the game does the instant saves that were sent
	virtual void DoSentSlotSaves() {}
	/// The save as a game ends, into the slot of the save on exit, when the rules let it. When the player quits, the game
	/// makes the screen black before it saves, so the picture of this save is black. When another game starts after this
	/// one, the picture is the screen of the last frame.
	virtual bool SaveOnExit(bool quitting) = 0;
	/// Whether the save on exit of the current player is there and the game can open its world file. A plain start of
	/// the program continues from it.
	[[nodiscard]] virtual bool HasExitSave() const = 0;
	/// The rules of the slots of the edition: the autosave slots, the slots of the previous land and the next land, and
	/// the names of the saves that the game does by itself
	[[nodiscard]] virtual const gamesave::SlotRules& GetSlotRules() const { return gamesave::k_BaseSlotRules; }
	/// The end of a game turn: the game autosaves when an autosave is due
	virtual void EndTurn() = 0;
	/// The quick save key. When the rules let the key save, it keeps the turn of the key and returns true. Then the
	/// key sends the command of the quick save.
	virtual bool PressQuickSave() = 0;
	/// The quick load key. Returns true when the rules let the key load. Then the key sends the command of the quick load.
	virtual bool PressQuickLoad() = 0;
	/// The command of the quick save, at its turn: the game saves into the quick save slot. Returns whether it wrote
	/// every file of the world.
	virtual bool DoQuickSave() = 0;
	/// The command of the quick load, at its turn: the game loads the quick save slot after the draw of the frame
	virtual void DoQuickLoad() = 0;
	/// The Yes of the save room to a load, or the Yes to leave the Gods' Playground: the game loads the slot after the
	/// draw of the frame, as the quick load does
	virtual void AskLoad(uint32_t slot) = 0;
	/// Whether a command, the save room or the way back from the Playground asked for a load that waits for the end of
	/// the frame
	[[nodiscard]] virtual bool LoadAsked() const = 0;
	/// At the end of the frame, after its draw: the game loads the slot that a command, the save room or the way back
	/// from the Playground asked for.
	/// Returns whether it loaded.
	virtual bool LoadAskedSlot() = 0;
	/// A new land starts: the turns go from zero again, so the turn of the last autosave does too
	virtual void NewLand() = 0;
	/// Whether a picture of the screen that the system asked for is not back yet
	[[nodiscard]] virtual bool AnyPictureWaiting() const = 0;
	/// Takes the pictures of the screen that are back, and writes the picture files with them
	virtual void CollectPictures(const Screens& screens) = 0;
	/// Keeps the picture of the challenge at a place of the challenge room in the challenge picture files of the game
	/// that the player plays now. The writer writes the two files that change on its own thread.
	virtual void PutChallengePicture(uint32_t place, std::span<const uint8_t> picture) = 0;
	/// The compressed blocks of the picture of the challenge at a place, as the files of the game that the player plays
	/// now hold them
	[[nodiscard]] virtual gamesave::ChallengePictureCells ChallengePictureCells(uint32_t place) = 0;
	/// Shows the box of a save or a load at once, as a frame of its own: whether it loads, and whether it makes the
	/// screen darker
	using ShowBox = std::function<void(bool loading, bool darken)>;
	/// The game gives the function that shows the box. Each save and each load shows the box before it starts.
	virtual void SetShowBox(ShowBox /*show*/) {}
	/// Tells the player that a save did not write its world files completely
	using ReportProblem = std::function<void()>;
	/// The game gives the function that tells the player
	virtual void SetReportProblem(ReportProblem /*report*/) {}
	/// Writes and reads the help record of the player in their profile folder
	struct HelpRecordFile
	{
		/// Writes the help record to the file
		std::function<void()> write;
		/// Reads the help record from the file. Without a file, the record stays as it is.
		std::function<void()> read;
	};
	/// The game gives the functions. Each save writes the help record to its file. Each load reads the record from the
	/// file again, so the help that the player got after the last write goes.
	virtual void SetHelpRecordFile(HelpRecordFile /*file*/) {}
	/// Gives and takes the names of the files that start a new game
	struct StartFiles
	{
		std::function<gamesave::StartFileNames()> get;
		std::function<void(const gamesave::StartFileNames&)> put;
	};
	/// Only a game of Creature Isle gives the functions. Each save then keeps the names, and each load puts the names of
	/// the save back. With no functions, a save has no block for the names.
	virtual void SetStartFiles(StartFiles /*files*/) {}
	/// Once a frame, on the game's thread: the player is told of the saves whose world files did not write completely
	/// since the last frame
	virtual void ReportWriteProblems() {}
};

} // namespace openblack::ecs::systems
