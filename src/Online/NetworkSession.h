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

#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <GameSocket.h>

#include "Commands/TurnCodec.h"
#include "Commands/TurnCommandSource.h"
#include "ECS/EntityHashes.h"
#include "Editor/EditorMindLoads.h"
#include "Editor/EditorScriptFiles.h"
#include "Online/Backoff.h"
#include "Online/ConnectionLog.h"
#include "Online/GameOrigin.h"
#include "Online/ResyncRule.h"
#include "Online/SentBlocks.h"
#include "Online/ServerSilence.h"
#include "Online/TurnPlayout.h"
#include "Online/TurnStream.h"
#include "Online/WebSocketInterface.h"

namespace openblack::online
{

struct NetworkSessionSettings
{
	/// The game socket of the server: a wss:// address on the desktop, a path in the browser
	WebSocketRequest request;
	/// The lobby's join ticket
	std::string ticket;
	std::string gamePassword;
	/// The name of the player's profile, on the local network only
	std::string name;
	/// The build id of the client (online::build_id), which the join gives. A server of another build refuses the
	/// client with "version".
	std::string build;
	/// The SHA-256 of the client's file of the land of the game, as 64 hex digits in lower case. Empty when the client
	/// does not know the land before the join.
	std::string map;
	/// How long the client tries to come back after it lost the socket. The server keeps the god for 5 minutes.
	int64_t comeBackMicroseconds {5LL * 60 * 1'000'000};
	/// How long the client tries again to open the socket of its first join to a game of the internet lobby. A pool
	/// server listens some seconds after the lobby gives it to the game.
	int64_t joinRetryMicroseconds {60LL * 1'000'000};
	/// Reads the file of a land in the Scripts folder of the game, for the check of the land before the start. None when
	/// the land is not on this computer. With no reader, the client has no land but the testbed.
	std::function<std::optional<std::vector<uint8_t>>(std::string_view land)> readLand;
	/// Reads the creature file of the player, which goes to the other players before the start. Empty when the player
	/// has no creature, and with no reader.
	std::function<std::vector<uint8_t>()> readCreature;
	/// Reads the alignment of the player's profile, which goes to the other players with the creature file. With no
	/// reader, the player sends an alignment of 0.
	std::function<float()> readAlignment;
	/// Reads the symbol of the player's profile, which goes to the other players with the creature file. With no reader,
	/// the player sends no symbol.
	std::function<game_socket::StartSymbol()> readSymbol;
	/// Reads whether the god of the player plays for a clan, as the start begins. With no reader, the god plays for no
	/// clan.
	std::function<bool()> readPlaysForClan;
	/// Tools: gets each turn at which the world of this computer differs from the server's world
	std::function<void(uint32_t turn)> parts;
	/// Reads the hash of each part of this computer's world at a turn. When the world parts from the server's world, the
	/// client sends the parts of that turn to the server after it comes back, and both logs name the parts that differ.
	/// With no reader, or for a turn that it does not keep, no parts go.
	std::function<PartHashes(uint32_t turn)> localParts;
	/// Where the game came from: the lobby on the internet or the local network
	GameOrigin origin {GameOrigin::Lan};
	/// Tests: the client tells the server this many microseconds late that its world loaded. The other players then see
	/// the pause for the loads (deviation 254) as for a slow computer.
	int64_t testLoadDelayMicroseconds {0};
	/// Gets each desync: the checksums of a turn differ, and the client starts a resync or leaves the game. The
	/// differences in a resync that is in progress do not count.
	std::function<void(uint32_t turn, uint64_t local, uint64_t server)> desynced;
	/// Gets the names of the parts that differ, in the order of the checksum, when the server's parts came
	std::function<void(std::span<const std::string> parts)> partedParts;
	/// Makes the print of these files of the game's folder, when the server names them in its join. The client sends it
	/// (data.print), and the server refuses a client whose land, scripts or table of objects differ. With none, the
	/// client sends no print.
	std::function<game_socket::DataPrint(std::span<const std::string> files)> printData;
	/// The hash of each entity of these parts of this computer's world now, for the capture of a desync
	std::function<std::vector<synced_state::PartEntities>(std::span<const std::string> parts)> entities;
	/// This computer's saved world now, for the capture of a desync. Empty: the client sends no world.
	std::function<std::vector<uint8_t>()> saveWorld;
};

/// A step of the start of the game that the front end shows to the player
enum class StartEvent : uint8_t
{
	/// The server asked for the land, and this computer has it
	HasLand,
	/// The server asked for the land, and this computer does not have it. The server takes the player's Ready.
	LacksLand,
	/// Each player has the land: the creature files go to all players
	Transfer,
	/// A player does not have the land, so the game does not start
	Cancelled,
	/// A player left the room during the start, so the game does not start
	Stopped,
};

/// The client of a network game: it joins the room of a game server with a ticket, sends the commands of its player at
/// once, and gives the world the turns that the server ordered (authoritative lockstep). It compares the checksum of
/// each turn with the server's checksum, and starts the resync when they differ. After a loss of the socket it comes
/// back with the secret of its session and gets the turns that it did not get.
class NetworkSession final: public player_commands::TurnCommandSourceInterface
{
public:
	/// Microseconds of a steady clock of this computer
	using Clock = std::function<int64_t()>;

	enum class State : uint8_t
	{
		Idle,
		/// The socket opens
		Connecting,
		/// The client sent its join and waits for the answer
		Joining,
		/// The server accepted the client. The client waits for the start of the game.
		Waiting,
		Playing,
		/// The socket closed during the game. The client tries to come back.
		Reconnecting,
		Ended,
	};

	enum class End : uint8_t
	{
		None,
		/// The server refused the join or the resume
		Refused,
		/// The player left the game
		Left,
		/// The resyncs did not put the world back in step
		OutOfSync,
		/// The client did not come back in time
		Lost,
		/// The socket closed before the server accepted the client
		NoConnection,
		/// The server sent more than the client keeps, or a land that is not a plain land name
		ServerLimit,
	};

	/// The most turns that wait to turn, also the most turns after the first turn that waits. The server keeps
	/// 5 minutes of turns for a client that comes back, which is fewer.
	static constexpr size_t k_MostWaitingTurns = 16 * 1024;
	/// The most commands in the turns that wait
	static constexpr size_t k_MostWaitingCommands = 1024 * 1024;
	/// The most bytes of a world state from the server. A world state of a land is a few megabytes.
	static constexpr size_t k_MostWorldBytes = 128 * 1024 * 1024;

	/// The counts of the checksums that the client compared with the server's
	struct Compares
	{
		uint32_t compared {0};
		uint32_t same {0};
		std::optional<uint32_t> firstDifferent;
	};

	/// With no connection log, the session makes its own
	NetworkSession(WebSocketClientInterface& sockets, Clock clock, std::shared_ptr<ConnectionLog> log = {});
	~NetworkSession() override;
	NetworkSession(const NetworkSession&) = delete;
	NetworkSession& operator=(const NetworkSession&) = delete;
	NetworkSession(NetworkSession&&) = delete;
	NetworkSession& operator=(NetworkSession&&) = delete;

	void Join(NetworkSessionSettings settings);
	/// The player is ready for the start, or cancels the ready before the start
	void SetReady(bool ready);
	/// A line of the room's chat on the local network goes to the server, which sends it to the other players in the
	/// room. Only in the room, before the start.
	/// @param to The name of the one player who gets the line, empty for all the players
	/// @param team The line goes to one player of a team that the player picked
	void SendRoomChat(std::string_view text, std::string_view to = {}, bool team = false);
	/// The lines of the room's chat that the server sent since the last call, in the order that they came
	[[nodiscard]] std::vector<game_socket::RoomChat> TakeRoomChat();
	/// Sends a mind file of the creature tools of the editor to the server, during the game. False when the socket is not
	/// open or the game did not start: then the file does not go.
	[[nodiscard]] bool SendEditorMindFile(std::vector<uint8_t> file);
	/// Sends a world file of the editor to the server in parts, during the game. The world of the server loads it, and
	/// every player gets the new world. False when the socket is not open, the game did not start or the file is empty or
	/// too large: then the file does not go.
	[[nodiscard]] bool SendEditorWorld(std::span<const uint8_t> file);
	/// Asks the server to start the room again on a testbed scenario, during the game. False when the socket is not open
	/// or the game did not start.
	[[nodiscard]] bool SendEditorScenario(std::string_view id);
	/// The editor asks the server to start the room again on a land, or on the testbed with no land. False when the
	/// request does not go.
	[[nodiscard]] bool SendEditorLand(const game_socket::EditorLand& land);
	/// True one time after the server started the game again (a new game.start in the game, for a scenario of the
	/// editor). The game then loads the land of the new start.
	[[nodiscard]] bool TakeRestart() { return std::exchange(_restarted, false); }
	/// Sends a file of the script tabs of the editor to the server in parts, during the game. False when the socket is not
	/// open, the game did not start or the file is too large: then the file does not go.
	[[nodiscard]] bool SendEditorScriptFile(game_socket::EditorScriptFile::Kind kind, std::vector<uint8_t> file);
	/// The player leaves the game. The server defeats the god.
	void Leave();
	/// The end box of a decided game opened: the client asks the server to stop the turns of the game, one time
	void StopGame();
	/// The editor asks the server to pause, play, step or change the speed of the clock of the room. The server takes the
	/// request only from a player with the editor claim, and then sends the new clock to every player.
	void RequestTime(const game_socket::EditorTime& request);
	/// The speed of the game asks the server for a new time between two turns in milliseconds, as the game does. The request
	/// does not go when the clock of the room already has that time, or when the socket is not open. The server takes it
	/// from each player.
	void RequestPace(uint32_t period);
	/// Tools: the client drops its socket in a game, as at a loss of the network, and tries to come back only after the
	/// time. Gives false when the session does not play.
	bool GoAwayForTest(int64_t microseconds);
	/// The clock of the room that the server sent last. None before the first.
	[[nodiscard]] const std::optional<game_socket::GameTime>& RoomClock() const { return _roomClock; }
	/// The count of the frames of the clock that came, so that the game sees each change one time
	[[nodiscard]] uint32_t RoomClockChanges() const { return _roomClockChanges; }
	/// The lines of the changes of the clock since the last call, such as "alice paused the game"
	[[nodiscard]] std::vector<std::string> TakeTimeNotices() { return std::exchange(_timeNotices, {}); }
	/// The last turn of the game, after the server stopped the turns. None before.
	[[nodiscard]] std::optional<uint32_t> StoppedAfter() const { return _stoppedAfter; }
	/// Once a frame, after the poll of the sockets: the attempts to come back and the pings
	void Update();

	/// The end of each turn of this computer's world, with the checksum of the world after a checked turn. A turn with
	/// no checksum goes to the server with nothing and is not compared (checksum_interval).
	void LocalChecksum(uint32_t turn, std::optional<uint64_t> checksum);

	void Send(const player_commands::Action& action) override;
	[[nodiscard]] bool HasTurn(uint32_t turn) const override;
	[[nodiscard]] std::vector<player_commands::Command> TakeTurn(uint32_t turn) override;
	/// The world of this computer loaded a land before the turn after. The session continues with the turns of the new land
	/// that the server sent after its game.turns_again frame.
	void TurnsStartAgain(uint32_t after, uint32_t turn) override;
	[[nodiscard]] std::span<const uint8_t> StartCreatureFile(PlayerNames god) const override;
	[[nodiscard]] std::optional<float> StartAlignment(PlayerNames god) const override;
	/// The symbol of the profile of the god's player, which the server sent before the start. None for a god that sent
	/// no symbol, and for a god with no human.
	[[nodiscard]] std::optional<game_socket::StartSymbol> StartSymbol(PlayerNames god) const;
	[[nodiscard]] std::span<const uint8_t> EditorMindFile(uint64_t hash) const override { return _mindFiles.Find(hash); }
	[[nodiscard]] std::span<const uint8_t> EditorScriptFile(uint8_t kind, uint64_t hash) const override
	{
		return _scriptFiles.Find(static_cast<game_socket::EditorScriptFile::Kind>(kind), hash);
	}
	/// The god of the slot that the server gave to this computer. None for an observer.
	[[nodiscard]] std::optional<PlayerNames> OwnGod() const override;
	/// The number of the observer that the server gave to this computer. None for a god, and for an observer of a
	/// server that gives no numbers.
	[[nodiscard]] std::optional<uint8_t> OwnObserver() const;
	/// Whether the god of this computer played for a clan as the start began
	[[nodiscard]] bool OwnGodPlaysForClan() const override { return _ownGodPlaysForClan; }

	[[nodiscard]] State GetState() const { return _state; }
	/// Where the game of the session came from: the lobby on the internet or the local network
	[[nodiscard]] GameOrigin Origin() const { return _settings.origin; }
	[[nodiscard]] End GetEnd() const { return _end; }
	[[nodiscard]] const std::optional<game_socket::Joined>& GetJoined() const { return _joined; }
	[[nodiscard]] const std::optional<game_socket::Start>& GetStart() const { return _start; }
	/// The next step of the start since the last call, one time each
	[[nodiscard]] std::optional<StartEvent> TakeStartEvent();
	/// The names of the observers that left the game since the last call, in the order that the server told them
	[[nodiscard]] std::vector<std::string> TakeObserversLeft() { return std::exchange(_observersLeft, {}); }
	/// The refusals of edits of the editor or of debug cheats that the server sent since the last call
	[[nodiscard]] uint32_t TakeEditorRefusals() { return std::exchange(_editorRefusals, 0); }
	/// The creature files of the gods that the server sent before the start, by god slot. An empty file is a god with no
	/// creature.
	[[nodiscard]] const std::map<uint8_t, std::vector<uint8_t>>& StartCreatures() const { return _startCreatures; }
	/// The reason that the server gave for a refusal
	[[nodiscard]] const std::string& RefusedReason() const { return _refusedReason; }
	/// The path of the file of the game data that is not the server's, with the refusal "data". Empty otherwise.
	[[nodiscard]] const std::string& RefusedPath() const { return _refusedPath; }
	/// The build id of the server, with the refusal "version" or "protocol". Empty otherwise.
	[[nodiscard]] const std::string& RefusedBuild() const { return _refusedBuild; }
	/// The computer loaded the world of the network game. The session tells the server after the start (game.loaded), as
	/// the turns of a lobby game wait for each god's player to load (deviation 254).
	void ReportLoaded();
	/// The wait of a lobby game for the loads of the players, as the computer sees it now
	struct LoadWaitView
	{
		/// The names of the players who did not load the world yet
		std::vector<std::string> loading;
		/// The whole seconds until the server stops the wait, counted down from the server's frame
		uint32_t secondsLeft {0};
	};
	/// The wait for the loads, while the turns wait. None when the turns do not wait. The screen shows "The game is
	/// paused: waiting for remaining players to load" with these names and the seconds left.
	[[nodiscard]] std::optional<LoadWaitView> LoadWait() const;
	[[nodiscard]] const ResyncRule& Resync() const { return _resync; }
	/// True while the game shows "Resynchronising..." (MI-4)
	[[nodiscard]] bool ShowsResync() const
	{
		return _resync.GetState() == ResyncRule::State::Resyncing || _worldTurn.has_value();
	}
	[[nodiscard]] const Compares& GetCompares() const { return _compares; }
	[[nodiscard]] const TurnPlayout& Playout() const { return _playout; }
	[[nodiscard]] std::optional<uint64_t> RoundTrip() const;
	/// The number of turns that the world did
	[[nodiscard]] uint32_t TurnsDone() const { return _turnsDone; }
	/// The last turn that the server sent
	[[nodiscard]] std::optional<uint32_t> LastTurnReceived() const;
	/// The number of times that the client came back after a loss or a resync
	[[nodiscard]] uint32_t Resumes() const { return _resumes; }
	/// The blocks of commands that went to the server, and that no turn holds yet
	[[nodiscard]] const SentBlocks& Sent() const { return _sent; }

	/// The server's world state at the start of a turn, once all its parts came
	// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign): each field has a default value, so the copy has no garbage
	struct WorldState
	{
		uint32_t turn {0};
		std::vector<uint8_t> bytes;
	};
	/// The world state that came after a resync, once. The world loads it, then tells the session with WorldLoaded.
	[[nodiscard]] std::optional<WorldState> TakeWorld();
	/// The world of this computer loaded the server's world state of the turn, and goes on from there
	void WorldLoaded(uint32_t turn);
	/// True from a resume with the server's world until the world loaded it
	[[nodiscard]] bool WaitsForWorld() const { return _worldTurn.has_value(); }

	/// The microseconds since the last message from the server, while the client waits for the turns and the silence is
	/// long enough to show. None in other cases. The game then stops the hand and the camera, and shows the seconds.
	[[nodiscard]] std::optional<int64_t> ServerSilence() const { return _silence.Shown(); }
	/// The time of the last message of any kind from the server, by the clock of the session. None before the first.
	[[nodiscard]] std::optional<int64_t> HeardAt() const { return _heardAt; }
	/// True while the client waits for the turns of the server: the game plays or the client tries to come back, and the
	/// server did not pause the clock of the room, wait for the loads or stop the turns
	[[nodiscard]] bool WaitsForTurns() const;
	/// The time between pings
	static constexpr int64_t k_PingMicroseconds = 1'000'000;
	/// The time between the lines of the health of the connection in the log, while the game plays
	static constexpr int64_t k_HealthLogMicroseconds = 30'000'000;
	/// The log warns once when this many pings in a row have no answer
	static constexpr uint32_t k_MissedPingsWarning = 3;
	/// The longest time that the first resync of a game waits for the capture of the desync. Then the client resyncs.
	static constexpr int64_t k_CaptureWaitMicroseconds = 50'000'000;

	/// The connection log of the session: each step of the connection, for the "Copy diagnostics" report
	[[nodiscard]] ConnectionLog& Log() const { return *_log; }

private:
	void Open(bool resume);
	void Text(std::string_view text);
	/// The frames of the steps of the start
	void StartFrame(const game_socket::Frame& frame);
	void Closed(const WebSocketClosed& closed);
	void Turn(const turn_codec::TurnBundle& turn);
	void ServerChecksum(const turn_codec::TurnChecksum& checksum);
	void WorldPart(const turn_codec::WorldPart& part);
	void Compare(uint32_t turn);
	void FinishWith(End end);
	/// The server sent more than the client keeps: the log names what, and the session ends
	void BreaksLimit(std::string_view what);
	/// Counts the commands of the turns that wait again
	void CountWaitingCommands();
	[[nodiscard]] static size_t CommandsIn(const turn_codec::TurnBundle& turn);
	void DropStream();
	void SendWaiting();
	/// Sends a block of commands with the next number of the session. False when the block did not go.
	bool SendNewBlock(std::span<const player_commands::Action> actions);
	/// True when this computer sends commands: the player of a god, or an observer with its number
	[[nodiscard]] bool SendsCommands() const;
	/// After the client came back: sends again the blocks that no turn holds. The server leaves out the blocks that it had.
	void SendKeptAgain();
	/// Closes the socket and starts the attempts to come back
	void ComeBack(bool resync);
	/// The facts of this computer's world, for the capture of a desync
	[[nodiscard]] game_socket::SyncFacts OwnFacts(uint32_t turn) const;
	/// The frames of the capture of a desync from the server
	void CaptureFrame(const game_socket::Frame& frame);
	/// The world of this computer did the turn of the capture: it sends the blocks of its entities and its world
	void Capture(uint32_t turn);
	/// The capture ended or cannot be: the resync that waited starts now
	void ResyncAfterCapture(std::string_view why);
	/// After the client came back from a part of the worlds: sends the hash of each part of its world at the turn of the
	/// part, once
	void SendPartedParts();
	/// Once a frame while the game plays: a line of the health of the connection now and then, and a warning when the
	/// pings get no answer
	void LogHealth(int64_t now);
	/// The milliseconds from a time of the clock to now
	[[nodiscard]] int64_t MillisecondsSince(int64_t time) const;

	WebSocketClientInterface& _sockets;
	Clock _clock;
	std::shared_ptr<ConnectionLog> _log;
	std::unique_ptr<TurnStream> _stream;
	NetworkSessionSettings _settings;
	State _state {State::Idle};
	End _end {End::None};
	bool _ready {false};
	std::optional<game_socket::Joined> _joined;
	std::optional<game_socket::Start> _start;
	std::vector<StartEvent> _startEvents;
	std::vector<game_socket::RoomChat> _roomChat;
	std::vector<std::string> _observersLeft;
	uint32_t _editorRefusals {0};
	std::optional<game_socket::GameTime> _roomClock;
	uint32_t _roomClockChanges {0};
	std::vector<std::string> _timeNotices;
	/// The computer loaded the world (ReportLoaded)
	bool _loaded {false};
	/// The session sent game.loaded on its socket
	bool _loadedSent {false};
	/// When the report of the load can go to the server: the load and the start, plus the delay of the tests
	std::optional<int64_t> _loadedDueAt;
	/// The last game.wait of the server with names, and the time when it came
	std::optional<game_socket::LoadWait> _loadWait;
	int64_t _loadWaitAt {0};
	/// The commands that the session did not send during the wait for the loads
	uint32_t _commandsInLoadWait {0};
	/// Sends game.loaded when the computer loaded, the game started and the socket is open
	void SendLoaded();
	std::map<uint8_t, std::vector<uint8_t>> _startCreatures;
	std::map<uint8_t, float> _startAlignments;
	std::map<uint8_t, game_socket::StartSymbol> _startSymbols;
	/// The mind files of the editor that the server sent during this game. A resume keeps them; a new join clears them.
	editor::mind_loads::MindFileStore _mindFiles;
	/// The files of the script tabs of the editor that the server sent during this game, and the parts of the file that
	/// comes now. A resume keeps the files; a new join clears them.
	editor::script_files::FileStore _scriptFiles;
	editor::script_files::PartAssembly _scriptParts;
	bool _ownGodPlaysForClan {false};
	std::string _refusedReason;
	std::string _refusedPath;
	std::string _refusedBuild;

	std::map<uint32_t, turn_codec::TurnBundle> _turns;
	TurnPlayout _playout;
	/// The turns of a land that the server loaded before a turn, while this computer still does the turns of the old land
	struct NextLand
	{
		/// The turn of the old land before which the land loads
		uint32_t after {0};
		/// The first turn of the new land
		uint32_t turn {0};
		std::map<uint32_t, turn_codec::TurnBundle> turns;
		/// The time of the arrival of each turn, for the input buffer
		std::map<uint32_t, int64_t> arrivals;
		std::map<uint32_t, uint64_t> serverChecksums;
	};
	/// The lands that the server loaded and that this computer did not load yet, in the order that they came
	std::deque<NextLand> _nextLands;
	uint32_t _turnsDone {0};
	/// The commands of the player that did not go yet, because the socket was not open
	std::vector<player_commands::Action> _waiting;
	/// The blocks of the session that went to the server
	SentBlocks _sent;

	std::map<uint32_t, uint64_t> _localChecksums;
	std::map<uint32_t, uint64_t> _serverChecksums;
	Compares _compares;
	/// The turn of the last compare that wrote the counts to the log
	uint32_t _countsLoggedTurn {0};
	ResyncRule _resync;
	/// The capture of the first desync of the game: the turn and the parts that the server asked for, and the hashes of
	/// the entities of the turn when this computer did it
	struct CaptureState
	{
		std::optional<uint32_t> turn;
		std::vector<std::string> parts;
		std::vector<synced_state::PartEntities> entities;
		bool sent {false};
	};
	std::optional<CaptureState> _capture;
	/// The game had its capture
	bool _captured {false};
	/// The time at which the resync that waits for the capture starts, at the latest
	std::optional<int64_t> _resyncAt;
	/// The hash and the hints of the print of the game data that the client sent
	uint64_t _dataHash {0};
	std::string _dataPatch;
	std::string _dataLanguage;

	ReconnectBackoff _backoff {std::chrono::milliseconds(250), std::chrono::milliseconds(5000)};
	int64_t _lostAt {0};
	int64_t _nextAttempt {0};
	/// When the first join started, and when the client opens the socket of the join again
	int64_t _joinStartedAt {0};
	std::optional<int64_t> _joinRetryAt;
	int64_t _nextPing {0};
	uint32_t _resumes {0};
	/// The generation of the socket, so that the handlers of an old socket do nothing
	uint32_t _generation {0};
	/// The socket closes at the next update
	bool _dropStream {false};
	/// The next resume asks for the server's world, because this computer's world parted
	bool _wantsWorld {false};
	/// The turn of the world state that comes, and its parts so far
	std::optional<uint32_t> _worldTurn;
	std::vector<std::vector<uint8_t>> _worldParts;
	/// The count of parts that the first part of the world state gave
	uint16_t _worldPartCount {0};
	/// The commands in the turns that wait
	size_t _waitingCommands {0};
	std::optional<WorldState> _world;
	/// The client asked the server to stop the turns of the game
	bool _stopAsked {false};
	/// The time that the socket started to open, and the time that it opened
	int64_t _connectAt {0};
	int64_t _openedAt {0};
	/// The attempts to open a socket since the last socket that the server accepted
	uint32_t _attempts {0};
	/// The time that the first part of the world state came, and the bytes so far
	int64_t _worldStartedAt {0};
	size_t _worldBytes {0};
	/// The quarters of the world state that the log told of
	size_t _worldQuartersLogged {0};
	/// The time that the world state came whole, for the time of its load
	int64_t _worldCameAt {0};
	/// The first turn after the start or after a resume is not done yet: the log tells of it
	bool _firstTurnDue {false};
	int64_t _firstTurnFrom {0};
	/// The turn at which the world parted, whose parts go to the server after the client comes back
	std::optional<uint32_t> _partedTurn;
	int64_t _nextHealthLog {0};
	bool _pingsWarned {false};
	/// The time of the last message from the server. A new socket keeps it, so the silence counts across a loss.
	std::optional<int64_t> _heardAt;
	server_silence::Watch _silence;
	/// The commands of the player that came while the silence showed, for the log
	uint32_t _commandsInSilence {0};
	/// Once a frame: the time of the last message, the watch of the silence and its lines in the log
	void WatchSilence(int64_t now);
	std::optional<uint32_t> _stoppedAfter;
	/// The server started the game again, and the game did not load the land of the new start yet
	bool _restarted {false};
	/// The server started the game again, and the land of the new start did not load yet: the world does no turn
	bool _landOfRestartDue {false};
};

[[nodiscard]] std::string_view StateName(NetworkSession::State state) noexcept;
[[nodiscard]] std::string_view EndName(NetworkSession::End end) noexcept;

} // namespace openblack::online
