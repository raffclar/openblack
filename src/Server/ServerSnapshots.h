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

#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <GameSocket.h>

#include "Online/RoomClock.h"
#include "Server/SessionHash.h"

/// The snapshots of a game server (deviation 100). The server keeps the shared world of its game on its own disk, so that
/// it can continue the game after a crash or a restart. A snapshot holds the world state of one turn and the room of the
/// game. A journal after each snapshot holds the turns that the server sent after that snapshot. Thus a server that starts
/// again goes back to the last turn that it sent, and the clients come back to the game with no step back.
/// The files hold only the shared world and the room, never a saved game or the profile of a player. The room keeps a
/// salted hash of each secret of a session, never the secret.
namespace openblack::server::snapshots
{

/// The turns between two snapshots: 10 seconds of play at 10 turns a second
constexpr uint32_t k_DefaultEveryTurns = 100;
/// The snapshots that the folder keeps. When the last snapshot is torn, the server starts from the snapshot before it.
constexpr uint32_t k_DefaultKeep = 3;
/// The folder of the snapshots under the working folder of the server, when the command line gives none
inline constexpr std::string_view k_DefaultFolder = "snapshots";

/// What the command line of the server gives for the snapshots
struct Settings
{
	std::filesystem::path folder {k_DefaultFolder};
	/// The turns between two snapshots. 0 stops the snapshots.
	uint32_t everyTurns {k_DefaultEveryTurns};
	/// The snapshots that the folder keeps, at least 1
	uint32_t keep {k_DefaultKeep};
	/// At its start, the server loads the newest good snapshot of the folder and continues its game
	bool resume {false};
};

/// A god slot of the room, as the server must know it to let the player come back
struct RoomSeat
{
	/// The state of the slot, as the number of LockstepHost::SeatState
	uint8_t state {0};
	/// The salted hash of the secret of the session. The client of the player sends the secret to come back. None when
	/// the slot has no session.
	std::optional<SessionHash> session;
	/// The account id of the player in the lobby, and the name of the account
	std::string account;
	std::string name;
	/// The join ticket of the player had the editor claim. The player keeps the claim when it comes back to the server
	/// that a snapshot restored. A file of format 5 or older has no claims.
	bool editor {false};
	/// The join ticket of the player had the debugger claim, kept as the editor claim is
	bool debugger {false};

	bool operator==(const RoomSeat&) const = default;
};

/// The room of a game that started: what the game server needs, in addition to the world, to continue the game
struct Room
{
	/// The start of the game, as the text of the frame that the server sends to the clients
	std::string start;
	std::vector<RoomSeat> seats;
	/// The salted hashes of the secrets of the sessions of the observers
	std::vector<SessionHash> watchers;
	/// The last turn of a decided game
	std::optional<uint32_t> stoppedAfter;
	/// The slots of the gods that leave at the next turn, and the slots of the gods that get their hands at the next turn
	std::vector<uint8_t> leaving;
	std::vector<uint8_t> joining;
	/// The name of the account of each observer of `watchers`, in the same order. A file of format 3 has no names.
	std::vector<std::string> watcherNames;
	/// The turns sent the god of the observers into the game, and no turn sent it out again. False in a file of format 3.
	bool observersIn {false};
	/// The number of each observer of `watchers` in the game, in the same order. A file of format 4 or older has none.
	std::vector<uint8_t> watcherNumbers;
	/// The observers that came and that no turn told yet, with their names, and the numbers of the observers that left and
	/// that no turn told yet. A file of format 4 or older has none.
	std::vector<uint8_t> arrivingNumbers;
	std::vector<std::string> arrivingNames;
	std::vector<uint8_t> departingNumbers;
	/// For each observer of `watchers`, in the same order: true when the join ticket of the observer had the editor
	/// claim. A file of format 5 or older has no claims.
	std::vector<bool> watcherEditors;
	/// For each observer of `watchers`, in the same order: true when the join ticket of the observer had the debugger
	/// claim
	std::vector<bool> watcherDebuggers;
	/// The clock of the room: a pause of the editor, the steps that wait and the time of a turn. A file of format 6 or
	/// older has the clock that turns at the normal speed.
	online::room_clock::State clock;
	/// The account of the join ticket of each observer of `watchers`, in the same order. A kick or a ban of the account
	/// ends the session of the observer. A file of format 7 or older has no accounts.
	std::vector<std::string> watcherAccounts;
	/// The start of the game before the first change of its land, as the text of the frame. A server that continues the
	/// game compares this start with its command line, and loads the land of `start` before the world. Empty when the land
	/// of the room did not change. A file of format 8 or older has none.
	std::string firstStart;
	/// The land that the room played before its first generated land, as the text of an "editor.land" frame, and how the
	/// game on it started (its opening). The exit of the land generator goes back to it. Empty when the room has no such
	/// land. A file of format 10 or older has none.
	std::string landBefore;
	std::string openingBefore;

	bool operator==(const Room&) const = default;
};

/// The kind of a file that the editor sent to the server in a network game
enum class EditorFileKind : uint8_t
{
	/// A mind file of a creature
	Mind = 0,
	/// A compiled program of the scripts
	ScriptProgram = 1,
	/// The source of a script
	ScriptSource = 2,
	/// A land script
	LandScript = 3,
};

/// A file that the server keeps for the commands of the editor. A turn after a restart can use the file, and a player who
/// comes back gets it before the turns.
struct EditorFile
{
	EditorFileKind kind {EditorFileKind::Mind};
	std::vector<uint8_t> bytes;

	bool operator==(const EditorFile&) const = default;
};

/// The bytes of an editor file in a journal: the kind, then the bytes of the file
[[nodiscard]] std::vector<uint8_t> EditorFileRecordBytes(const EditorFile& file);
/// The editor file of the bytes of a journal record. None when the bytes do not read.
[[nodiscard]] std::optional<EditorFile> ReadEditorFileRecord(std::span<const uint8_t> bytes);

[[nodiscard]] std::vector<uint8_t> EncodeRoom(const Room& room);
/// The room of the bytes. None when the bytes do not read.
[[nodiscard]] std::optional<Room> DecodeRoom(std::span<const uint8_t> bytes);

/// The number of the last block of commands of each god slot that a closed turn holds, by god slot. A slot whose
/// session has no block in a turn has no number. The client of a player sends again the blocks that no turn held, and
/// the server leaves out the blocks up to this number. The blocks of an observer have the key k_ObserverBlocksKey plus
/// the number of the observer.
using BlockSequences = std::map<uint8_t, uint16_t>;

/// The key of the blocks of the observer with number 0 in BlockSequences. The god slots are all below it, and the
/// numbers of the observers fit above it.
constexpr uint8_t k_ObserverBlocksKey = 0x80;

/// True when the start of a snapshot is the start of the game that the server makes now: the same land, seed and modes
[[nodiscard]] bool SameGame(const game_socket::Start& saved, const game_socket::Start& now);

/// The state of a game server at the start of a turn
struct Snapshot
{
	/// The next turn of the game: the world state is the state at the start of this turn
	uint32_t turn {0};
	Room room;
	/// The world state of the turn, as SaveGameSystemInterface::WorldState gives it
	std::vector<uint8_t> world;
	/// The last block of each god that the turns before this turn hold
	BlockSequences blocks;
	/// The files of the editor that the server kept before this turn, in the order that they came. A file of format 6 or
	/// older has none.
	std::vector<EditorFile> editorFiles;
};

/// The bytes of a snapshot file, which end with a checksum of all the bytes before it
[[nodiscard]] std::vector<uint8_t> EncodeSnapshot(const Snapshot& snapshot);

/// Gets the bytes of a world state in parts, in their order
using WorldStateSink = std::function<void(std::span<const uint8_t>)>;
/// Gives the bytes of a world state to a sink in parts, in their order
using WorldStateParts = std::function<void(const WorldStateSink&)>;
/// The snapshot of the bytes. None when the file is torn or its checksum is not correct.
[[nodiscard]] std::optional<Snapshot> DecodeSnapshot(std::span<const uint8_t> bytes);

/// The kind of a record of a journal
enum class RecordKind : uint8_t
{
	/// The bytes of a turn that the server sent, after the number of the turn
	Turn = 1,
	/// The room, after a change
	Room = 2,
	/// A file of the editor that the server keeps from now
	EditorFile = 3,
};

struct Record
{
	RecordKind kind {RecordKind::Turn};
	std::vector<uint8_t> bytes;
};

/// The bytes of one record of a journal, with a checksum
[[nodiscard]] std::vector<uint8_t> EncodeRecord(RecordKind kind, std::span<const uint8_t> bytes);
/// A turn that the server sent, as a journal keeps it
struct TurnRecord
{
	uint32_t turn {0};
	/// The last block of each god that this turn and the turns before it hold
	BlockSequences blocks;
	/// The bytes that the server sent
	std::vector<uint8_t> bytes;
};

/// The bytes of a turn record: the number of the turn, the last blocks of the gods, then the bytes that the server sent
[[nodiscard]] std::vector<uint8_t> TurnRecordBytes(uint32_t turn, std::span<const uint8_t> bytes,
                                                   const BlockSequences& blocks = {});
/// The turn record of the bytes. None when the bytes do not read.
[[nodiscard]] std::optional<TurnRecord> ReadTurnRecord(std::span<const uint8_t> bytes);
/// The first bytes of a journal file
[[nodiscard]] std::vector<uint8_t> JournalHeader();
/// The records of a journal file, in order. The read stops at the first record that is torn: the server stopped while it
/// wrote that record. The second value is true when the file had a torn or bad part.
[[nodiscard]] std::pair<std::vector<Record>, bool> ReadJournal(std::span<const uint8_t> bytes);

/// The name of the snapshot file of a turn, and of the journal that starts at a turn
[[nodiscard]] std::string SnapshotFileName(uint32_t turn);
[[nodiscard]] std::string JournalFileName(uint32_t turn);
/// The turn in the name of a snapshot file or of a journal file. None for another file.
[[nodiscard]] std::optional<uint32_t> SnapshotTurnOf(std::string_view fileName);
[[nodiscard]] std::optional<uint32_t> JournalTurnOf(std::string_view fileName);

/// What a server loads to continue its game
struct Restored
{
	Snapshot snapshot;
	/// The room after the last change that the journals keep
	Room room;
	/// The turns that the server sent after the snapshot, by turn, with no gap
	std::map<uint32_t, std::vector<uint8_t>> turns;
	/// The last block of each god that the turns hold. A slot that got a new session after its last block has no number.
	BlockSequences blocks;
	/// The files of the editor of the snapshot and of the journals, in the order that they came. They move out of
	/// `snapshot`, which then has none.
	std::vector<EditorFile> editorFiles;
	/// The snapshot files that did not read, newest first
	std::vector<std::string> skipped;
	/// The journals ended with a torn or bad record
	bool tornJournal {false};
};

/// The folder of the snapshots of one game server. A snapshot goes into a temporary file first, and only a complete file
/// gets the name of a snapshot. Thus a crash during a write leaves the last snapshot as it was.
/// The writer thread calls Write. The game thread calls the functions of the journal. The two use different files.
class Store
{
public:
	Store(std::filesystem::path folder, uint32_t keep);
	~Store();
	Store(const Store&) = delete;
	Store& operator=(const Store&) = delete;
	Store(Store&&) = delete;
	Store& operator=(Store&&) = delete;

	[[nodiscard]] const std::filesystem::path& Folder() const { return _folder; }

	/// Writes the bytes of a snapshot of a turn, then removes the snapshots and journals after the newest snapshots
	/// that the folder keeps. Gives false when the snapshot did not get written.
	[[nodiscard]] bool Write(uint32_t turn, std::span<const uint8_t> bytes) const;
	/// Writes the snapshot with the same bytes as EncodeSnapshot, but the world state comes from `world` in parts. The
	/// `world` of the snapshot must be empty. Each part goes to the file at once, so the bytes of the world state are
	/// never all in memory. Then removes the old snapshots as Write does. Gives false when the snapshot did not get
	/// written.
	[[nodiscard]] bool Write(const Snapshot& snapshot, const WorldStateParts& world) const;

	/// Starts the journal of the turns from a turn, with the room at that turn. The journal before it closes.
	[[nodiscard]] bool OpenJournal(uint32_t turn, const Room& room);
	/// Adds a turn that the server sends, before it sends it, with the last block of each god that the closed turns hold.
	/// Nothing when no journal is open.
	void AddTurn(uint32_t turn, std::span<const uint8_t> bytes, const BlockSequences& blocks = {});
	/// Adds the room after a change. Nothing when no journal is open.
	void AddRoom(const Room& room);
	/// Adds a file that the editor sent, before a turn uses it. Nothing when no journal is open.
	void AddEditorFile(const EditorFile& file);
	[[nodiscard]] bool JournalOpen() const { return _journal.is_open(); }

	/// The newest snapshot that reads, with the turns and the room changes of the journals after it. None when the folder
	/// has no snapshot that reads.
	[[nodiscard]] std::optional<Restored> LoadNewest() const;
	/// Removes all the snapshots and journals, at the end of the game
	void Clear();

private:
	/// Writes a snapshot file of a turn with `fill`, into a temporary file first. Only a complete file gets the name of
	/// the snapshot. Then removes the old snapshots. Gives false when the file did not get written.
	[[nodiscard]] bool WriteFile(uint32_t turn, const std::function<bool(std::fstream&)>& fill) const;
	void AddRecord(RecordKind kind, std::span<const uint8_t> bytes);
	/// Removes the snapshots after the newest that the folder keeps, the journals before the oldest snapshot that it
	/// keeps, and the temporary files
	void Rotate() const;

	std::filesystem::path _folder;
	uint32_t _keep;
	std::ofstream _journal;
};

} // namespace openblack::server::snapshots
