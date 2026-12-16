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

#include <atomic>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <spdlog/common.h>

#include "Common/ChecksumInterval.h"
#include "Common/DeveloperTools.h"
#include "Debug/SimRun.h"
#include "EngineConfig.h"
#include "Server/DesyncBundle.h"
#include "Server/GameLifetime.h"
#include "Server/LobbyGame.h"
#include "Server/NetworkFaults.h"
#include "Server/ServerSnapshots.h"
#include "Simulation/WorldStart.h"
#include "Story/NewGameChoice.h"

namespace openblack::server
{

/// The game time of one frame of the server. A turn of the game is 100 ms at the normal speed, so each frame plays one
/// turn, and the server plays 10 turns a second.
constexpr double k_DefaultFrameMilliseconds = 100.0;
/// Tools: the turns that the server plays after the load of each kept world state
constexpr uint32_t k_DefaultLoadWorldsTurns = 60;

/// The land of the server when none is asked for: the first land for two gods of a network game, as the game's first
/// network map
inline constexpr std::string_view k_ServerDefaultLand = "Online Maps/mpm_2p_1.map";

/// The seed of the world of a room when no tool gives one. Every room starts from this seed.
constexpr uint32_t k_RoomSeed = 1;

/// How the world of the server starts its random numbers and its date
struct RoomStart
{
	/// The seed of every random number of the world, which the clients get in the start of the game
	uint32_t seed {k_RoomSeed};
	/// The date of the world for a run of a tool. None: each computer reads the date from its own clock.
	std::optional<int64_t> pinnedDate;

	bool operator==(const RoomStart&) const = default;
};

/// The game role of the server: the game socket that the clients join with a ticket of the lobby
struct NetworkSettings
{
	/// The IPv4 address and the TCP port of the game socket. Port 0 lets the system choose a free port.
	std::string address {"127.0.0.1"};
	uint16_t port {0};
	/// The certificate chain and the key of TLS, as PEM files. With none, the socket speaks plain WebSocket, only on a
	/// loopback address, behind a reverse proxy that does the TLS.
	std::optional<std::filesystem::path> certificate;
	std::optional<std::filesystem::path> key;
	/// The id of the server at the lobby, which the tickets name
	std::string serverId;
	/// The keys that sign the tickets: the https:// address of the lobby's /api/v1/ticket-keys, or a file with the same
	/// JSON
	std::string ticketKeys;
	/// The fewest gods with a player that start the game. The game starts when each god in the room is ready and the room
	/// has this many gods at least. The room has a slot for each citadel of the land, which can be more.
	uint32_t minGods {1};
	/// How long a god's player can be away before the god is defeated
	uint32_t comeBackSeconds {300};
	/// How long the gods wait when the players of all the gods lost the connection. Then the game ends.
	uint32_t allGoneSeconds {10};
	/// Tests: the server lets through the commands of the test tools (player_commands::CreatureFightCheat)
	bool testCommands {false};
	/// Tests: the delay and the losses of the network between the server and its clients (--test-net-delay-ms,
	/// --test-net-loss). None in a normal game.
	NetworkFaults testFaults;
	/// The game servers' API of the lobby, such as https://srv.example.org/api/v1. With it, the server reports its room
	/// every 5 seconds, so that the lobby lists the server and gives tickets for it.
	std::string lobbyApi;
	/// The client certificate and its key (PEM files) that the server shows to the lobby for mutual TLS
	std::optional<std::filesystem::path> clientCertificate;
	std::optional<std::filesystem::path> clientKey;
	/// The PEM file of the server's Ed25519 private key. With it, the server signs the end of each game and sends it to
	/// the lobby, which ranks the gods from it.
	std::optional<std::filesystem::path> resultKey;
	/// The name of the room in the list of the lobby
	std::string roomName {"Game"};
	/// The room is on the local network with no lobby (deviation 113): the server answers the search of the clients on the
	/// UDP port of the search, and a player joins with the name of the profile in place of a ticket. The server then needs
	/// no id and no ticket keys.
	bool lan {false};
	/// The computer name in the address of the game socket that the answers give, which the TLS certificate names. Empty:
	/// each client uses the address of the server.
	std::string lanHost;
	/// Tests on this computer only: a PEM file of more certificate authorities for a lobby on a loopback address
	std::optional<std::filesystem::path> lobbyTestAuthorities;
	/// The snapshots of the shared world on the server's own disk (deviation 100)
	snapshots::Settings snapshots;
	/// The records of the desyncs that the server captures, on the server's own disk
	desync_bundle::Settings desyncRecords;
	/// The game of one lobby on a server of the pool (deviation 236): the lobby's id and members. The room takes only
	/// these members, and the server ends after its game. None for a server with no lobby.
	std::optional<lobby_game::Lobby> lobby;
	/// The id of the game at the lobby, which the server's log and its results name. Empty: the server makes an id.
	std::string gameId;
	/// The time in seconds after the server started to listen in which the members of the lobby join
	int64_t joinWindowSeconds {game_lifetime::k_DefaultJoinWindowSeconds};
	/// The lobby's deadline of the game in seconds since 1970 (UTC). The server also ends 6 hours after it started to
	/// listen at the latest.
	std::optional<int64_t> deadline;
	/// The SHA-256 of the file of the land that the lobby gives its members, as 64 hex digits in lower case. The server
	/// does not start with another file. Empty: no check.
	std::string mapSha256;
	/// The kinds of the god slots from slot 0 (deviation 243). A computer slot gets a computer god at the start, and no
	/// god plays a closed slot. No player can take either slot. The slots after the last kind are open.
	std::vector<lobby_api::SlotKind> slotKinds;
};

/// What the command line of the dedicated server gives
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): the fields stay in the order of their meaning
struct ServerSettings
{
	/// The folder of the game's data
	std::filesystem::path gamePath;
	/// The script of the land under the game's Scripts folder, or a land of a network game in the game's folder
	std::string land {k_ServerDefaultLand};
	/// The flat testbed in place of a land
	bool testbed {false};
	/// Tools: the testbed scenario of this id, which the server plays on the testbed from its first frame, as the game's
	/// --scenario does. Thus input that the game recorded can get to what the scenario sets up.
	std::optional<std::string> scenario;
	/// The network map for 32 gods in place of a land
	bool godsRingMap {false};
	/// A land of a network game from a file outside the game folder (--custom-map or --map-package). The server plays it as the
	/// land "Online Maps/<file>.map" and sends it to the lobby, so that the players get it.
	struct CustomMapFile
	{
		/// The name of the file with no folder and no extension
		std::string file;
		/// The bytes of the ".map" file
		std::vector<uint8_t> bytes;
		/// The name of the land in the list of the lands. Empty gives the name of the file.
		std::string name;
		/// The SHA-256 of the map package that gave the land (--map-package), as 64 hex digits. Empty for a ".map" file.
		/// The lobby then gives the players the package in place of the file (deviation 249).
		std::string packageSha256;
		/// The bytes of the map package
		int64_t packageSize {0};
	};
	std::optional<CustomMapFile> customMap;
	/// Tools: the modes of the AI soak. Every client takes them from the start of the game.
	developer_tools::SoakTools soak;
	/// The god slots from 0 whose computer god and its creature start at a random alignment (deviation 280). Every client
	/// takes them from the start of the game. The kinds of the slots of a lobby replace them.
	std::vector<uint8_t> randomAlignmentSlots;
	/// How the new game on the first land starts, as the game's --skip-opening gives it
	std::optional<new_game_choice::NewGameStart> opening;
	/// The text of --skip-opening, which the game server sends to the clients in the start of the game
	std::string openingName;
	/// Tools: the seed of every random number of the world. A seed from a tool also pins the date of the world. With
	/// none, the world starts from the seed of a room and reads the date from the clock of the computer.
	std::optional<uint32_t> seed;
	/// The server stops when the world gets to this turn. None for a server that runs until a signal stops it.
	std::optional<uint32_t> turns;
	/// Tests: the loss of a temple at a turn, which every client of the network game must also have
	std::optional<sim_run::TempleLoss> templeLoss;
	/// Tests: a god with no temple stays in the game, which every client of the network game must also have
	bool godsNeedNoTemple {false};
	/// The time limit of the network game in minutes, which the operator picks as a host does. The start sends it to
	/// every client. None: the default time limit.
	std::optional<uint32_t> timeLimit;
	/// The winning conditions of the network game, which the operator picks as a host does. The start sends them to
	/// every client. None: the game has no winning conditions.
	std::optional<sim_run::ConditionsRequest> conditions;
	/// The turns between two checksums of the synced world (deviation 308). The start sends it to every client. A build
	/// for players checks each 10 turns, and a build with the developer tools each turn.
	uint32_t checksumEvery {checksum_interval::k_Default};
	/// The game time of each frame in milliseconds
	double frameMilliseconds {k_DefaultFrameMilliseconds};
	/// Tools: play the frames one after the other with no wait for the wall clock
	bool fast {false};
	/// A folder for the server's profile. The server does not use it: it plays as a profile in memory and writes no
	/// profile, no saved game and no player data. The server only says in its log that it did not use the folder.
	std::optional<std::filesystem::path> profileFolder;
	/// Tools: the server writes the run record of each turn to this file, as the game's --sim-record does, with the hash
	/// of each component. It starts the inspector on a free port of 127.0.0.1.
	std::optional<std::filesystem::path> recordPath;
	/// Tools: the run record also has the hash of each field of each component
	bool recordFields {false};
	/// The inspector of the server on this port of 127.0.0.1, 0 for a free port. It is the door of the operator and of
	/// the tools on the same computer. The inspector refuses the queries that change the world of a network game.
	std::optional<uint16_t> inspectPort;
	/// Tools: the server writes each draw on the synced seed to this file, as the game's --sim-trace-draws does
	std::optional<std::filesystem::path> traceDrawsPath;
	/// Tools: the commands of each turn that a game wrote (the game's --sim-commands). The server does them at the same
	/// turns, as if the game sent them over the network.
	std::optional<std::filesystem::path> commandsPath;
	/// Tools: at this turn the server takes its whole world as a world state and loads it again
	std::optional<uint32_t> reloadAt;
	/// Tools: after reloadAt, the server loads its own world again each time that this number of turns goes by
	std::optional<uint32_t> reloadEvery;
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	/// Tools: the file of the row dump (row_dump::RowDump). The server writes the rows of a turn at which the world of a
	/// client parts from the server's world, and at the turn of the settings.
	std::optional<std::filesystem::path> rowDumpPath;
	row_dump::Settings rowDump;
	/// Tools: the turns at which the server writes its world state, and the folder of the files
	std::optional<world_state_at_turn::Settings> worldStates;
	/// Tools: the folder of kept world states. The server loads each one and plays some turns after it, then it stops.
	std::optional<std::filesystem::path> loadWorlds;
	uint32_t loadWorldsTurns {k_DefaultLoadWorldsTurns};
#endif
	/// The file of the log, or "stdout"
	/// The game role. With none, the server plays the world alone, as the tools use it.
	std::optional<NetworkSettings> network;
	std::string logFile {"stdout"};
	spdlog::level::level_enum logLevel {spdlog::level::info};
	/// Tools: write the checksum of each turn to the log. A deployed server does not: its log would fill the disk.
	bool logChecksums {false};
};

/// The configuration of the engine for the server: no window, no device for the renderer or the audio
[[nodiscard]] EngineConfig ServerConfig(const ServerSettings& settings);

/// The clock of the server: each frame takes a fixed game time and, unless the run is fast, waits until the wall clock
/// gives that time. No pointer moves the hand.
[[nodiscard]] sim_run::Request SimulationFor(const ServerSettings& settings);

/// The seed and the date of the world: those of a tool when it gives a seed, else the seed of a room and the clock of the
/// computer
[[nodiscard]] RoomStart RoomStartFor(const ServerSettings& settings);

/// The line of the log that tells the seed and the date of the world
[[nodiscard]] std::string RoomStartLine(const RoomStart& start);

/// What the server does with the commands of its own player at the end of a frame
enum class OwnCommands
{
	/// The next turn does them
	Send,
	/// No turn does them
	Drop,
};

/// The commands of the own player of a server that plays the commands of a file. The file has all the commands of the
/// game, also the commands of the game's testbed scenario. Thus the server drops the same commands of its own scenario,
/// and each command occurs one time only.
[[nodiscard]] OwnCommands OwnCommandsOf(const ServerSettings& settings);

/// The line of the log for the checksum of one turn, which the tools read
[[nodiscard]] std::string ChecksumLine(uint32_t turn, uint64_t checksum);

/// Reads the turn and the checksum from a line of the log, when the line has them
[[nodiscard]] std::optional<std::pair<uint32_t, uint64_t>> ParseChecksumLine(std::string_view line);

/// Starts the devices of the server, which use no hardware. Gives false when they do not start.
using StartDevices = std::function<bool()>;

/// Runs the world of the server until it gets to its last turn, or until the stop flag goes on. The function gets the
/// checksum of each turn. Gives the exit code of the program. The devices of the server are the devices with no hardware
/// (InitializeHeadlessEngine). Only the library of these devices (openblack_headless) has this function.
int Run(const ServerSettings& settings, const std::atomic<bool>& stop,
        const std::function<void(uint32_t turn, uint64_t checksum)>& onTurn);

/// Runs the world of the server as Run does, with the devices that startDevices starts after the core services. The
/// simulation does not know the renderer and the audio, so the caller gives them.
int RunWithDevices(const ServerSettings& settings, const std::atomic<bool>& stop,
                   const std::function<void(uint32_t turn, uint64_t checksum)>& onTurn, const StartDevices& startDevices);

} // namespace openblack::server
