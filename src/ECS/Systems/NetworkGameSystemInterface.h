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

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <GameSocket.h>

#include "Online/GameOrigin.h"
#include "Online/ServerKeyPin.h"

namespace openblack::online
{
class NetworkSession;
enum class StartEvent : uint8_t;
} // namespace openblack::online

namespace openblack::ecs::systems
{

/// How the game joins a game server
struct NetworkJoin
{
	/// The game socket of the server: a wss:// address on the desktop, a path in the browser
	std::string url;
	/// The lobby's join ticket
	std::string ticket;
	std::string gamePassword;
	/// The name of the player's profile, on the local network only, where no ticket names the player
	std::string name;
	/// Tests on this computer only: a PEM file of more certificate authorities, for a test server on a loopback address.
	/// The join refuses it for any other address.
	std::optional<std::string> testAuthorities;
	/// True for a join from the command line: the game loads the server's land as the server lets the player in (see
	/// TakeStart), then the player is ready and the world waits for the server's start. False for a join from the
	/// multiplayer front end: the player waits in the game room, and the game loads the server's land after the start.
	bool fromCommandLine {true};
	/// Tests: at this turn the world draws one synced random number more, so that it parts from the server's world
	std::optional<uint32_t> partAt;
	/// Tests: the world parts again after each load of the server's world
	bool partAgain {false};
	/// Tests: the creature file that the player sends before the start, in place of the creature of the player's
	/// profile
	std::optional<std::string> testCreatureFile;
	/// Where the game came from: the lobby on the internet or the local network
	online::GameOrigin origin {online::GameOrigin::Lan};
	/// A game server on the local network with a certificate of its own: the pin of its public key, from its answer to
	/// the search (deviation 113)
	std::optional<online::server_key::Pin> serverKey;
	/// Tests: the build id that the join gives in place of the build id of this build
	std::optional<std::string> testBuildId;
	/// Tests: the seconds by which the client delays the report that its world loaded, as a slow computer does
	std::optional<uint32_t> testLoadDelaySeconds;
	/// The name of the room in the game list, for the box that tells that the host kicked the player
	std::string roomName;
};

/// The network game of this computer: the session with the game server, which gives the turns of the world. A join
/// makes the game a network game (the clock never stops for one player, and the turns read no part of a frame). The
/// world does no turn that the server did not send.
///
/// A join from the multiplayer front end has two parts. In the game room the session only joins and sends the player's
/// Ready, and the land on this computer plays on as before. When the server starts the game, the game takes the start
/// (TakeStart), loads the server's land with the server's seed, and then calls BeginPlay: from then on the world does
/// only the server's turns.
///
/// A join from the command line gets the server's land, seed and start in the server's reply to the join. The game takes
/// them (TakeStart), loads that land with that seed, and calls BeginPlay. The player is then ready, and the world waits,
/// paused, for the server's start. Thus each computer starts the game from the server's world.
class NetworkGameSystemInterface
{
public:
	virtual ~NetworkGameSystemInterface() = default;

	/// Joins a game server, after the land of the game loaded. Gives false when the join cannot start.
	virtual bool Join(NetworkJoin join) = 0;
	/// The player is ready for the start, or cancels the ready, in the game room
	virtual void SetReady(bool ready) = 0;
	/// The god of the player plays for a clan in the game room, or for no clan. The start data of the god tells it to
	/// the game, so that the creature of a clan god does not go to the files of the player's profile.
	virtual void SetPlaysForClan(bool /*playsForClan*/) {}
	/// A line of the chat of a room on the local network: the game server sends it to the other players in the room, or
	/// to the one player that has the name in `to`. Only in the room, before the start.
	/// @param team The line goes to one player of a team that the player picked
	virtual void SendRoomChat(std::string /*text*/, std::string /*to*/, bool /*team*/) {}
	/// The lines of the room's chat that the game server sent since the last call, in the order that they came
	[[nodiscard]] virtual std::vector<game_socket::RoomChat> TakeRoomChat() { return {}; }
	/// A mind file of the creature tools of the editor goes to the game server on the game socket. The server sends it to
	/// every player. False when the socket of the game is not open: then the file does not go.
	[[nodiscard]] virtual bool SendEditorMindFile(std::vector<uint8_t> /*file*/) { return false; }
	/// A world file of Load world file of the editor goes to the game server on the game socket. The world of the server
	/// loads it, and every player gets the new world. False when the file does not go.
	[[nodiscard]] virtual bool SendEditorWorld(std::span<const uint8_t> /*file*/) { return false; }
	/// The editor asks the game server to start the room again on a testbed scenario. False when the request does not go.
	[[nodiscard]] virtual bool SendEditorScenario(std::string_view /*id*/) { return false; }
	/// The Load Island menu asks the game server to start the room again on a land, on the testbed with no land, or on the
	/// map for 32 gods. Only a player with the editor claim can do it. False when the request does not go.
	[[nodiscard]] virtual bool SendEditorLand(const game_socket::EditorLand& /*land*/) { return false; }
	/// A file of the script tabs of the editor goes to the game server in parts on the game socket. The server sends it to
	/// every player. False when the socket of the game is not open: then the file does not go.
	[[nodiscard]] virtual bool SendEditorScriptFile(game_socket::EditorScriptFile::Kind /*kind*/, std::vector<uint8_t> /*file*/)
	{
		return false;
	}
	/// The player leaves the network game
	virtual void Leave() = 0;
	/// The end box of a decided game opened: the game server stops the turns of the game. When the last turn came, the
	/// clock of this computer stops, as a pause stops it.
	virtual void StopGame() {}
	/// The land, the seed and the start of the server's world, one time: for a join from the front end when the server
	/// starts the game, and for a join from the command line when the server lets the player in. None before that.
	[[nodiscard]] virtual std::optional<game_socket::Start> TakeStart() = 0;
	/// After the game loaded the land of the start: the world does the server's turns from now on. For a join from the
	/// command line, the player is ready and the world waits for the server's start.
	virtual void BeginPlay() = 0;
	/// After the session ended: the world of this computer turns alone from now on, with no server
	virtual void PlayAlone() = 0;
	/// After the player left: the session goes, and the next land that loads is a game of this computer alone, not a
	/// network game
	virtual void EndNetworkGame() {}
	/// Once a frame: moves the session on
	virtual void Update() = 0;
	/// True from the join until the session ends
	[[nodiscard]] virtual bool InGame() const = 0;
	/// The session, while there is one
	[[nodiscard]] virtual const online::NetworkSession* Session() const = 0;
	/// The next step of the start of the game, for the front end to show, one time each
	[[nodiscard]] virtual std::optional<online::StartEvent> TakeStartEvent() = 0;
	/// The names of the observers that left the game since the last call
	[[nodiscard]] virtual std::vector<std::string> TakeObserversLeft() { return {}; }
	/// The refusals of the game server since the last call: each time that it refused edits of the editor or debug cheats
	/// of this player because the join ticket has no editor claim
	[[nodiscard]] virtual uint32_t TakeEditorRefusals() { return 0; }
	/// The editor asks the game server to pause, play, step or change the speed of the clock of the room
	virtual void RequestTime(const game_socket::EditorTime& /*request*/) {}
	/// The speed of the game changed in a network game: the speed keys, a script or the playback of the hand. This
	/// computer keeps the speed, and the session asks the game server for the time between two turns of every player.
	/// The clock of this computer changes only when the clock of the room comes back from the server.
	virtual void SetGameSpeed(float /*speed*/) {}
	/// The speed of the game that this computer set last in the network game, 1 from the start of the game. The speed
	/// keys and the words of the speed read it.
	[[nodiscard]] virtual float GetGameSpeed() const { return 1.0f; }
	/// Tools: the client drops its socket, as at a loss of the network, and tries to come back after the time
	virtual bool GoAwayForTest(int64_t /*microseconds*/) { return false; }
	/// The lines of the changes of the clock of the room since the last call, which every player sees
	[[nodiscard]] virtual std::vector<std::string> TakeTimeNotices() { return {}; }
	/// Writes a line to the connection log of the network games, such as a step of the request of a ticket
	virtual void LogConnection(std::string_view /*text*/) {}
	/// Writes the counts of the compares with the server to the log, with the reason that the caller gives. A run of the
	/// tools that stops at its last turn calls it, because its session does not end and the counts of each 100 turns can
	/// miss the last turns.
	virtual void LogCompareCounts(std::string_view /*reason*/) {}
	/// The text of the "Copy diagnostics" report: the build, the renderer, the state of the session and the last lines of
	/// the connection log. It holds no ticket, password or secret.
	[[nodiscard]] virtual std::string DiagnosticsReport() const { return {}; }
	/// The name of the room of the last join, empty for a join from the command line
	[[nodiscard]] virtual std::string_view RoomName() const { return {}; }
};

} // namespace openblack::ecs::systems
