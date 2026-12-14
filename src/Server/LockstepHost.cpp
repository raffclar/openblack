/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LockstepHost.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <ranges>
#include <utility>
#include <variant>

#include <fmt/format.h>
#include <fmt/ranges.h>
#include <spdlog/spdlog.h>

#include "3D/GeneratedLandChoices.h"
#include "Common/DebugActs.h"
#include "Common/DebugCheats.h"
#include "Common/ErrorReportsRules.h"
#include "Editor/EditorCreatureEdits.h"
#include "Editor/EditorLandEdits.h"
#include "Editor/EditorNetworkEdits.h"
#include "Editor/EditorScriptActs.h"
#include "Gui/TextDatabase.h"
#include "Online/ConnectionLog.h"
#include "Online/GameBuildId.h"
#include "Online/GodsRingMapFile.h"
#include "Online/StartRules.h"
#include "PlayerSlots.h"
#include "Server/ConnectionLimits.h"
#include "Server/GameLifetime.h"
#include "Server/LobbyBans.h"
#include "Server/LobbyStatus.h"
#include "Server/ServerLogNames.h"

namespace openblack::server
{
namespace
{

/// The server writes a line of each god's compares to the log after this many compares
constexpr uint32_t k_CompareLogEvery = 100;
/// The clients' checksums that wait for the server's own, at most, for each god
constexpr size_t k_MostEarlyChecksums = 64;
/// The server writes a line about the refused blocks of a god after this many refused blocks
constexpr uint32_t k_RefusedLogEvery = 100;
/// The most bytes of the commands of one god in one turn: the commands of a turn that fills a frame
constexpr size_t k_MostGodBytesInTurn =
    turn_codec::k_MostFrameBytes - turn_codec::sizes::k_Header - turn_codec::sizes::k_TurnBody;

/// A text for the log, with at most a number of characters. Each character that the log cannot show becomes '?'.
[[nodiscard]] std::string Printable(std::string_view text, size_t mostCharacters)
{
	std::string printable;
	for (const char c : text.substr(0, mostCharacters))
	{
		printable += c >= 0x20 && c < 0x7F ? c : '?';
	}
	return printable;
}

/// The text of a string member of a JSON text that the server could not read, for the log. It has at most a number of
/// characters. Empty when the text has no such member.
[[nodiscard]] std::string StringMember(std::string_view text, std::string_view name, size_t mostCharacters)
{
	const auto key = fmt::format("\"{}\"", name);
	auto at = text.find(key);
	if (at == std::string_view::npos)
	{
		return {};
	}
	at = text.find('"', at + key.size());
	if (at == std::string_view::npos)
	{
		return {};
	}
	const auto end = text.find('"', at + 1);
	return Printable(text.substr(at + 1, end == std::string_view::npos ? std::string_view::npos : end - at - 1),
	                 mostCharacters);
}

/// The value of the "type" member of a JSON text frame, for the log. At most 32 characters; empty when the text has none.
[[nodiscard]] std::string FrameType(std::string_view text)
{
	constexpr size_t k_MostCharacters = 32;
	return StringMember(text, "type", k_MostCharacters);
}

/// The most characters of a build id of a client in the log
constexpr size_t k_MostBuildCharacters = 64;

/// The refusals that name the build of the client and of the server: the client cannot talk with this server
[[nodiscard]] bool NamesBuilds(std::string_view reason) noexcept
{
	return reason == "protocol" || reason == "version";
}

/// The builds of a client and of the server for the log of a refusal
[[nodiscard]] std::string BuildsText(std::string_view client, std::string_view server)
{
	const auto printable = Printable(client, k_MostBuildCharacters);
	return fmt::format("{}, the server has the build \"{}\"",
	                   printable.empty() ? std::string("the client gave no build id")
	                                     : fmt::format("the client has the build \"{}\"", printable),
	                   server);
}

void Log(spdlog::level::level_enum level, std::string_view text)
{
	if (auto logger = spdlog::get("game"))
	{
		logger->log(level, "{}", text);
	}
}

/// The player of a seat. The room has no more seats than the gods of a network game.
[[nodiscard]] PlayerNames SeatPlayer(size_t seat)
{
	return player_slots::PlayerOfSlot(seat).value_or(PlayerNames::PLAYER_ONE);
}

/// True when two secrets are the same. The time of the compare does not depend on where the texts differ, so that a
/// client cannot find a secret from the times of the answers.
[[nodiscard]] bool SameSecret(std::string_view a, std::string_view b) noexcept
{
	uint8_t difference = a.size() == b.size() ? 0 : 1;
	for (size_t i = 0; i < a.size(); ++i)
	{
		difference |= static_cast<uint8_t>(static_cast<uint8_t>(a[i]) ^ static_cast<uint8_t>(i < b.size() ? b[i] : 0));
	}
	return difference == 0;
}

/// The sender with the most bytes of commands in the blocks. None when no block has a command.
[[nodiscard]] std::optional<PlayerNames> HeaviestSender(std::span<const turn_codec::StampedBlock> blocks)
{
	std::map<PlayerNames, size_t> bytes;
	for (const auto& block : blocks)
	{
		bytes[block.sender] += turn_codec::BlockSize(block);
	}
	const auto heaviest = std::ranges::max_element(bytes, {}, [](const auto& entry) { return entry.second; });
	return heaviest != bytes.end() ? std::optional(heaviest->first) : std::nullopt;
}

/// The seat of a player, as the key of the start files. The neutral player has no seat.
[[nodiscard]] std::optional<uint8_t> PlayerSeat(PlayerNames player)
{
	const auto slot = player_slots::SlotOfPlayer(player);
	return slot.has_value() ? std::optional(static_cast<uint8_t>(*slot)) : std::nullopt;
}

} // namespace

uint8_t GodSlotsOfLand(std::span<const bool> slotHasCitadel) noexcept
{
	const auto reversed = slotHasCitadel | std::views::reverse;
	const auto last = std::ranges::find(reversed, true);
	if (last == reversed.end())
	{
		return k_DefaultGodSlots;
	}
	const auto slots = static_cast<size_t>(std::ranges::distance(last, reversed.end()));
	return static_cast<uint8_t>(std::min<size_t>(slots, std::numeric_limits<uint8_t>::max()));
}

std::optional<join_ticket::Claims> LanClaims(std::string_view name)
{
	const bool control = std::ranges::any_of(name, [](char letter) {
		const auto byte = static_cast<uint8_t>(letter);
		return byte < 0x20 || byte == 0x7F;
	});
	if (name.empty() || name.size() > k_MostLanNameBytes || control)
	{
		return std::nullopt;
	}
	join_ticket::Claims claims;
	// The prefix keeps a name apart from the account ids of the lobby
	claims.subject = "lan:" + std::string(name);
	claims.name = std::string(name);
	claims.role = game_socket::Role::God;
	return claims;
}

bool LeavesOut(const player_commands::Action& action, bool testCommands) noexcept
{
	using namespace player_commands;
	return std::holds_alternative<PlayerLeft>(action) || std::holds_alternative<PlayerJoined>(action) ||
	       std::holds_alternative<ObserversJoined>(action) || std::holds_alternative<ObserversLeft>(action) ||
	       std::holds_alternative<QuickSave>(action) || std::holds_alternative<QuickLoad>(action) ||
	       std::holds_alternative<MusicMood>(action) || std::holds_alternative<CreatureTattoo>(action) ||
	       (!testCommands && std::holds_alternative<CreatureFightCheat>(action));
}

bool IsRoomChatLine(std::string_view text) noexcept
{
	size_t units = 0;
	bool visible = false;
	for (const char letter : text)
	{
		const auto byte = static_cast<uint8_t>(letter);
		// A continuation byte adds no code unit. A lead byte of four bytes gives two code units.
		if ((byte & 0xC0) == 0x80)
		{
			continue;
		}
		units += byte >= 0xF0 ? 2 : 1;
		visible = visible || byte > 0x20;
	}
	return visible && units <= game_socket::k_MostRoomChatCharacters;
}

bool RoomStarts(size_t godsInRoom, size_t readyGods, uint32_t minGods) noexcept
{
	return godsInRoom > 0 && readyGods == godsInRoom && readyGods >= minGods;
}

LockstepHost::LockstepHost(WebSocketServerInterface& sockets, CheckTicket checkTicket, Clock clock, MakeSecret makeSecret,
                           HostSettings settings)
    : _sockets(sockets)
    , _checkTicket(std::move(checkTicket))
    , _clock(std::move(clock))
    , _makeSecret(std::move(makeSecret))
    , _settings(std::move(settings))
    , _seats(std::min<size_t>(_settings.godSlots, player_slots::k_MaxPlayers))
    , _godsToWaitFor(_settings.lobby.has_value()
                         ? game_lifetime::GodsToWaitFor(_settings.lobby->Gods(), _settings.minGods, false)
                         : _settings.minGods)
    , _createdAt(_clock())
{
	ShutSlots();
	_sockets.SetHandlers(ServerSocketHandlers {
	    .opened = [this](ConnectionId connection) { Opened(connection); },
	    .text = [this](ConnectionId connection, std::string_view text) { Text(connection, text); },
	    .binary = [this](ConnectionId connection, std::span<const uint8_t> bytes) { Binary(connection, bytes); },
	    .closed = [this](ConnectionId connection, uint16_t code) { Closed(connection, code); },
	});
}

LockstepHost::~LockstepHost()
{
	_sockets.SetHandlers({});
}

void LockstepHost::Opened(ConnectionId connection)
{
	_peers[connection] = Peer {.joined = false,
	                           .role = game_socket::Role::God,
	                           .seat = std::nullopt,
	                           .openedAt = _clock(),
	                           .name = {},
	                           .observer = 0,
	                           .account = {}};
}

void LockstepHost::SendTo(ConnectionId connection, const game_socket::Frame& frame)
{
	_sockets.SendText(connection, game_socket::ToJson(frame));
}

std::vector<error_reports::ReportedPlayer> LockstepHost::ReportedPlayers() const
{
	std::vector<error_reports::ReportedPlayer> players;
	for (const auto& [connection, peer] : _peers)
	{
		if (!peer.joined)
		{
			continue;
		}
		if (auto player = error_reports::ReportedPlayerOf(peer.name, _sockets.AddressOf(connection), peer.reports);
		    player.has_value())
		{
			players.push_back(std::move(*player));
		}
	}
	return players;
}

void LockstepHost::Broadcast(const game_socket::Frame& frame)
{
	const auto text = game_socket::ToJson(frame);
	for (const auto& [connection, peer] : _peers)
	{
		if (peer.joined)
		{
			_sockets.SendText(connection, text);
		}
	}
}

void LockstepHost::BroadcastBinary(std::span<const uint8_t> bytes)
{
	for (const auto& [connection, peer] : _peers)
	{
		if (peer.joined)
		{
			_sockets.SendBinary(connection, bytes);
		}
	}
}

std::string LockstepHost::Who(const Peer& peer)
{
	return log_names::PlayerOf(peer.seat, peer.observer, peer.joined);
}

std::string LockstepHost::WhoIs(ConnectionId connection) const
{
	const auto found = _peers.find(connection);
	if (found == _peers.end())
	{
		return "not known";
	}
	if (!found->second.joined)
	{
		return "not joined";
	}
	return Who(found->second);
}

void LockstepHost::Refuse(ConnectionId connection, std::string_view reason, std::string_view detail, std::string_view path)
{
	// A refusal for the protocol or the version names the two builds, in the log and in the frame to the client
	std::string text(detail);
	std::string serverBuild;
	if (NamesBuilds(reason))
	{
		serverBuild = online::build_id::Own();
		const auto found = _peers.find(connection);
		const auto builds =
		    BuildsText(found != _peers.end() ? std::string_view {found->second.build} : std::string_view(), serverBuild);
		text = text.empty() ? builds : text + "; " + builds;
	}
	Log(spdlog::level::info, fmt::format("The server refuses connection {} ({}): {}{}{}", connection, WhoIs(connection), reason,
	                                     text.empty() ? "" : ": ", text));
	// A refusal for the game data names the file in the frame, so that the player sees which file differs
	SendTo(connection, game_socket::Refused {.reason = std::string(reason),
	                                         .build = std::move(serverBuild),
	                                         .file = reason == "data" ? std::string(detail) : std::string(),
	                                         .path = std::string(path)});
	_sockets.Close(connection, server_close::k_Refused);
	std::optional<std::pair<std::string, uint8_t>> observer;
	if (const auto found = _peers.find(connection);
	    found != _peers.end() && found->second.joined && found->second.role == game_socket::Role::Observer)
	{
		observer.emplace(found->second.name, found->second.observer);
	}
	_peers.erase(connection);
	// A refused observer cannot come back with its session
	std::erase_if(_watchers, [connection](const Watcher& watcher) { return watcher.connection == connection; });
	if (observer.has_value())
	{
		// The next turn tells the worlds that the observer left
		ObserverGone(observer->second);
		ObserverLeft(observer->first);
	}
}

void LockstepHost::EndRoom(std::string_view reason)
{
	std::vector<ConnectionId> connections;
	connections.reserve(_peers.size());
	std::ranges::copy(_peers | std::views::keys, std::back_inserter(connections));
	for (const auto connection : connections)
	{
		Refuse(connection, reason);
	}
}

void LockstepHost::Text(ConnectionId connection, std::string_view text)
{
	const auto found = _peers.find(connection);
	if (found == _peers.end())
	{
		return;
	}
	auto& peer = found->second;
	const auto frame = game_socket::Parse(text);
	if (!frame.has_value())
	{
		// A client of another build can send a join that this server cannot read. The log then names its build.
		if (peer.build.empty())
		{
			peer.build = StringMember(text, "build", k_MostBuildCharacters);
		}
		// The game server closes a connection that sends a message that it does not know
		Refuse(connection, "protocol",
		       fmt::format("a text frame that the server does not know ({} bytes, type \"{}\")", text.size(), FrameType(text)));
		return;
	}
	if (const auto* join = std::get_if<game_socket::Join>(&*frame))
	{
		Join(connection, peer, *join);
	}
	else if (const auto* resume = std::get_if<game_socket::Resume>(&*frame))
	{
		Resume(connection, peer, *resume);
	}
	else if (const auto* ready = std::get_if<game_socket::Ready>(&*frame))
	{
		if (peer.seat.has_value())
		{
			_seats[*peer.seat].ready = ready->ready;
		}
	}
	else if (std::holds_alternative<game_socket::Loaded>(*frame))
	{
		// The client sends the report after the checksums of the world that the editor replaced
		if (peer.seat.has_value() && std::exchange(_seats[*peer.seat].oldWorldChecksums, false))
		{
			Log(spdlog::level::info,
			    fmt::format("The player of slot {} loaded the new world: the server compares its checksums again", *peer.seat));
		}
		if (_started && peer.seat.has_value() && !_seats[*peer.seat].loaded)
		{
			_seats[*peer.seat].loaded = true;
			Log(spdlog::level::info, fmt::format("The player of slot {} loaded the world", *peer.seat));
			UpdateLoadWait();
		}
	}
	else if (std::holds_alternative<game_socket::Leave>(*frame))
	{
		if (peer.seat.has_value())
		{
			const auto seat = *peer.seat;
			Log(spdlog::level::info, fmt::format("The player of slot {} leaves the game", seat));
			peer.seat.reset();
			_seats[seat].connection.reset();
			CloseSeat(seat);
			// A god who leaves during the start stops the start
			if (Starting())
			{
				StopStart(game_socket::StartStop {});
			}
		}
		// An observer that leaves cannot come back with its session
		if (std::erase_if(_watchers, [connection](const Watcher& watcher) { return watcher.connection == connection; }) > 0)
		{
			Log(spdlog::level::info, "An observer leaves the game");
		}
		const bool observer = peer.joined && peer.role == game_socket::Role::Observer;
		const auto name = peer.name;
		const auto number = peer.observer;
		_sockets.Close(connection, server_close::k_Normal);
		_peers.erase(connection);
		if (observer)
		{
			ObserverGone(number);
			ObserverLeft(name);
		}
	}
	else if (std::holds_alternative<game_socket::StopRequest>(*frame))
	{
		// Only the player of a god can stop the turns. The end box of an observer does not stop the game. A room with
		// no human god has only observers, so an observer stops its turns.
		const bool god = peer.role == game_socket::Role::God && peer.seat.has_value();
		if (peer.joined && (god || AllComputerGods()))
		{
			StopTurns();
		}
		else
		{
			Log(spdlog::level::warn,
			    fmt::format("Connection {} has no god: the server refuses its request to stop the turns", connection));
		}
	}
	else if (const auto* reply = std::get_if<game_socket::StartReply>(&*frame))
	{
		StartReply(connection, peer, *reply);
	}
	else if (const auto* creature = std::get_if<game_socket::StartCreature>(&*frame))
	{
		StartCreature(connection, peer, *creature);
	}
	else if (const auto* chat = std::get_if<game_socket::RoomChat>(&*frame))
	{
		ChatInRoom(connection, peer, *chat);
	}
	else if (const auto* mind = std::get_if<game_socket::EditorMindFile>(&*frame))
	{
		EditorMindFileFrom(connection, peer, *mind);
	}
	else if (const auto* world = std::get_if<game_socket::EditorWorld>(&*frame))
	{
		EditorWorldFrom(connection, peer, *world);
	}
	else if (const auto* scenario = std::get_if<game_socket::EditorScenario>(&*frame))
	{
		EditorScenarioFrom(connection, peer, *scenario);
	}
	else if (const auto* land = std::get_if<game_socket::EditorLand>(&*frame))
	{
		EditorLandFrom(connection, peer, *land);
	}
	else if (const auto* time = std::get_if<game_socket::EditorTime>(&*frame))
	{
		TimeFrom(connection, peer, *time);
	}
	else if (const auto* pace = std::get_if<game_socket::GamePace>(&*frame))
	{
		PaceFrom(peer, *pace);
	}
	else if (const auto* script = std::get_if<game_socket::EditorScriptFile>(&*frame))
	{
		EditorScriptFileFrom(connection, peer, *script);
	}
	else if (const auto* parts = std::get_if<game_socket::SyncParts>(&*frame))
	{
		PartsFrom(connection, peer, *parts);
	}
	else if (const auto* print = std::get_if<game_socket::DataPrint>(&*frame))
	{
		DataPrintFrom(connection, peer, *print);
	}
	else if (std::holds_alternative<game_socket::SyncFacts>(*frame) ||
	         std::holds_alternative<game_socket::SyncBlocks>(*frame) ||
	         std::holds_alternative<game_socket::SyncEntities>(*frame) ||
	         std::holds_alternative<game_socket::SyncWorld>(*frame))
	{
		CaptureFrame(peer, *frame);
	}
	else
	{
		Refuse(connection, "protocol", fmt::format("a frame that only the server sends (type \"{}\")", FrameType(text)));
	}
}

void LockstepHost::PartsFrom(ConnectionId connection, Peer& peer, const game_socket::SyncParts& parts)
{
	if (!peer.joined || ++peer.partReports > k_MostPartReports)
	{
		return;
	}
	auto own = _partsOfTurn ? _partsOfTurn(parts.turn) : std::vector<std::pair<std::string, uint64_t>> {};
	if (own.empty())
	{
		Log(spdlog::level::warn, fmt::format("Connection {} ({}) sent its parts of turn {}; the server does not keep that turn",
		                                     connection, WhoIs(connection), parts.turn));
		return;
	}
	const auto differences = online::DifferentParts(own, parts.parts);
	Log(spdlog::level::warn, fmt::format("The world of connection {} ({}) parted at turn {}: {}", connection, WhoIs(connection),
	                                     parts.turn, online::DescribeParts(differences, "server", "client")));
	if ((_partedListener || _capture) && peer.seat.has_value())
	{
		std::vector<std::string> names;
		names.reserve(differences.size());
		std::ranges::transform(differences, std::back_inserter(names), &online::PartDifference::name);
		if (_partedListener)
		{
			_partedListener(*peer.seat, names);
		}
		if (_capture)
		{
			_capture->Parted(*peer.seat, connection, parts.turn, _turnsDone, names, _clock());
		}
	}
	if (own.size() > game_socket::k_MostSyncParts)
	{
		own.resize(game_socket::k_MostSyncParts);
	}
	SendTo(connection, game_socket::SyncParts {.turn = parts.turn, .parts = std::move(own)});
}

void LockstepHost::SetCapture(
    game_socket::SyncFacts facts,
    std::function<std::vector<synced_state::PartEntities>(std::span<const std::string> parts)> entities,
    std::function<void(CaptureRecord record)> finished)
{
	_capture = std::make_unique<DesyncCapture>(
	    std::move(facts),
	    DesyncCapture::Hooks {
	        .send = [this](ConnectionId connection, const game_socket::Frame& frame) { SendTo(connection, frame); },
	        .entities = std::move(entities),
	        .world = [this] { return _worldState ? _worldState() : std::vector<uint8_t> {}; },
	        .finished = std::move(finished),
	    });
}

void LockstepHost::FinishCaptures()
{
	if (_capture)
	{
		_capture->FinishAll();
	}
}

std::vector<std::string> LockstepHost::DataFiles() const
{
	std::vector<std::string> files;
	files.reserve(_dataPrint.size());
	std::ranges::transform(_dataPrint, std::back_inserter(files), &online::game_data::FilePrint::path);
	return files;
}

void LockstepHost::DataPrintFrom(ConnectionId connection, Peer& peer, const game_socket::DataPrint& print)
{
	if (!peer.joined || _dataPrint.empty() || std::exchange(peer.printed, true))
	{
		return;
	}
	std::vector<online::game_data::FilePrint> theirs;
	theirs.reserve(print.files.size());
	for (const auto& file : print.files)
	{
		theirs.push_back({.path = file.path, .present = file.present, .size = file.size, .hash = file.hash});
	}
	const auto copy = fmt::format("patch {}, language {}", print.patch.empty() ? "not known" : print.patch,
	                              print.language.empty() ? "not known" : print.language);
	const auto difference = online::game_data::FirstDifference(_dataPrint, theirs);
	if (!difference.has_value())
	{
		Log(spdlog::level::info, fmt::format("The game data of connection {} ({}) is the server's: {} files ({})", connection,
		                                     WhoIs(connection), _dataPrint.size(), copy));
		return;
	}
	const auto words = online::game_data::Describe(*difference);
	// A god of a game that started keeps its god: its world parts, and the capture of the desync names the file too
	const bool refuses =
	    online::game_data::RefusesJoin(difference->server.path) && (!_started || peer.role == game_socket::Role::Observer);
	Log(spdlog::level::warn, fmt::format("The game data of connection {} ({}) is not the server's: {} ({}){}", connection,
	                                     WhoIs(connection), words, copy, refuses ? "" : "; the player stays"));
	if (!refuses)
	{
		return;
	}
	if (peer.seat.has_value() && !_started)
	{
		const auto seat = *peer.seat;
		peer.seat.reset();
		_seats[seat] = Seat {};
		if (Starting())
		{
			StopStart(game_socket::StartCancel {});
		}
	}
	Refuse(connection, "data", words, difference->server.path);
}

void LockstepHost::CaptureFrame(const Peer& peer, const game_socket::Frame& frame)
{
	if (!_capture || !peer.joined || !peer.seat.has_value())
	{
		return;
	}
	const auto seat = *peer.seat;
	if (const auto* facts = std::get_if<game_socket::SyncFacts>(&frame))
	{
		_capture->Facts(seat, *facts);
	}
	else if (const auto* blocks = std::get_if<game_socket::SyncBlocks>(&frame))
	{
		_capture->Blocks(seat, *blocks);
	}
	else if (const auto* entities = std::get_if<game_socket::SyncEntities>(&frame))
	{
		_capture->Entities(seat, *entities);
	}
	else if (const auto* world = std::get_if<game_socket::SyncWorld>(&frame))
	{
		_capture->World(seat, *world);
	}
}

void LockstepHost::ChatInRoom(ConnectionId connection, const Peer& peer, const game_socket::RoomChat& chat)
{
	// Only a room on the local network has its chat on the game socket. On the internet the lobby's channel of the room
	// has it. The chat of the room ends when the game starts.
	if (!_settings.lanNames || !peer.joined || _started || !IsRoomChatLine(chat.text))
	{
		return;
	}
	auto from = PeerName(connection, peer);
	if (from.empty())
	{
		return;
	}
	// A line with an addressee goes only to the joined player with that name, also when that player is the sender. A
	// name that is not in the room gets no line.
	if (!chat.to.empty())
	{
		const auto target = std::ranges::find_if(_peers, [this, &chat](const auto& entry) {
			return entry.second.joined && PeerName(entry.first, entry.second) == chat.to;
		});
		if (target == _peers.end())
		{
			return;
		}
		const auto text = game_socket::ToJson(game_socket::RoomChat {
		    .from = std::move(from), .text = chat.text, .to = {}, .privateLine = true, .team = chat.team});
		_sockets.SendText(target->first, text);
		Log(spdlog::level::info,
		    fmt::format("A private chat line from connection {} goes to connection {}", connection, target->first));
		return;
	}
	// The line goes to every other player in the room, as the host's lobby sends it. The sender's game shows its own line
	// when it sends it. The log keeps who spoke, never the words.
	const auto text = game_socket::ToJson(game_socket::RoomChat {.from = std::move(from), .text = chat.text});
	for (const auto& [other, otherPeer] : _peers)
	{
		if (otherPeer.joined && other != connection)
		{
			_sockets.SendText(other, text);
		}
	}
	Log(spdlog::level::info, fmt::format("A chat line from connection {} goes to the room", connection));
}

std::string LockstepHost::PeerName(ConnectionId connection, const Peer& peer) const
{
	if (peer.seat.has_value())
	{
		return _seats[*peer.seat].name;
	}
	if (const auto watcher = std::ranges::find(_watchers, std::optional(connection), &Watcher::connection);
	    watcher != _watchers.end())
	{
		return watcher->name;
	}
	return peer.name;
}

void LockstepHost::Join(ConnectionId connection, Peer& peer, const game_socket::Join& join)
{
	if (peer.joined)
	{
		Refuse(connection, "protocol", "a second join on a connection that joined");
		return;
	}
	peer.build = Printable(join.build, k_MostBuildCharacters);
	// On the local network, a join with no ticket gives the name of the player's profile
	const bool lan = _settings.lanNames && join.ticket.empty();
	join_ticket::Claims claims;
	if (lan)
	{
		auto named = LanClaims(join.name);
		if (!named.has_value())
		{
			Refuse(connection, "ticket", "the name on the local network is not valid");
			return;
		}
		claims = std::move(*named);
	}
	else
	{
		auto result = _checkTicket ? _checkTicket(join.ticket) : TicketCheck::Result {};
		if (result.problem != TicketProblem::None || !result.claims.has_value())
		{
			Refuse(connection, "ticket", fmt::format("the ticket is not valid: {}", ProblemName(result.problem)));
			return;
		}
		claims = std::move(*result.claims);
	}
	// The room takes only a client of its own build, with the same file of the land (deviation 248)
	if (const auto refusal = lobby_game::BuildRefusal(_settings.buildId, join.build, _settings.lobby.has_value());
	    refusal.has_value())
	{
		Log(spdlog::level::info, fmt::format(R"(Connection {} has the build "{}", not the build "{}" of the server)",
		                                     connection, join.build, _settings.buildId));
		Refuse(connection, *refusal);
		return;
	}
	if (const auto refusal = lobby_game::MapRefusal(_settings.mapSha256, join.map); refusal.has_value())
	{
		Log(spdlog::level::info, fmt::format("Connection {} has another file of the land: SHA-256 {}", connection, join.map));
		Refuse(connection, *refusal);
		return;
	}
	// The game of a lobby takes only the members of the lobby, in the role that the lobby gave them (deviation 236)
	const auto* member = _settings.lobby.has_value() && !lan ? _settings.lobby->MemberOf(claims.subject) : nullptr;
	if (_settings.lobby.has_value())
	{
		const auto admission = lan ? lobby_game::Admission::NotMember
		                           : lobby_game::Admit(*_settings.lobby, claims.lobby, claims.subject, claims.role);
		if (admission != lobby_game::Admission::Member)
		{
			Log(spdlog::level::info,
			    fmt::format("The server refuses connection {}: {}", connection, lobby_game::AdmissionName(admission)));
			Refuse(connection, "ticket");
			return;
		}
	}
	// The lobby's host can kick or ban an account also after the start: the server refuses the account in every role
	if (!lan && lobby_bans::IsBanned(claims.subject, _bans))
	{
		Log(spdlog::level::info,
		    fmt::format("The lobby removed the account of connection {}: the server refuses it", connection));
		Refuse(connection, "kicked");
		return;
	}
	// The room takes nobody new during the start
	if (Starting())
	{
		Refuse(connection, "started", "a player joins during the start of the game");
		return;
	}
	if (_started)
	{
		JoinRunning(connection, peer, claims, lan);
		return;
	}
	ShutSlotsOfTicket(claims);
	// The slot that the lobby gave the god: from the member list of the lobby, or from the ticket of the lobby's game on a
	// server with no member list
	std::optional<uint8_t> wanted;
	if (member != nullptr)
	{
		wanted = member->slot;
	}
	else if (!_settings.lobby.has_value() && !lan && !claims.lobby.empty())
	{
		wanted = claims.slot;
	}
	game_socket::Joined joined {
	    .role = claims.role, .slot = std::nullopt, .session = {}, .name = claims.name, .start = _settings.start};
	joined.editor = claims.editor;
	joined.debugger = claims.debugger;
	joined.dataFiles = DataFiles();
	joined.capture = _capture != nullptr;
	if (claims.role == game_socket::Role::God)
	{
		// The room refuses a god that the lobby banned, as the host's channel refuses a banned player
		if (lobby_bans::IsBanned(claims.subject, _bans))
		{
			Refuse(connection, "kicked", "the lobby banned the account");
			return;
		}
		const auto same = std::ranges::find_if(
		    _seats, [&claims](const Seat& seat) { return seat.state != SeatState::Open && seat.account == claims.subject; });
		if (same != _seats.end())
		{
			Refuse(connection, "already", fmt::format("the player already has the god of slot {}", same - _seats.begin()));
			return;
		}
		const auto free = std::ranges::find(_seats, SeatState::Open, &Seat::state);
		if (free == _seats.end() && !lan)
		{
			Refuse(connection, "full", fmt::format("the player finds each of the {} god slots taken", _seats.size()));
			return;
		}
		// A member of the lobby with a slot takes that slot. The room refuses the god when another player or the lobby
		// holds the slot.
		if (wanted.has_value() && (*wanted >= _seats.size() || _seats.at(*wanted).state != SeatState::Open))
		{
			Log(spdlog::level::info, fmt::format("The slot {} of the player is not free in the room", *wanted));
			Refuse(connection, "full");
			return;
		}
		// On the local network, a player who finds no free slot watches the game, as the game puts that player with the
		// observers
		if (free == _seats.end())
		{
			claims.role = game_socket::Role::Observer;
			joined.role = claims.role;
		}
	}
	if (claims.role == game_socket::Role::God)
	{
		const auto free =
		    wanted.has_value() ? _seats.begin() + *wanted : std::ranges::find(_seats, SeatState::Open, &Seat::state);
		const auto seat = static_cast<uint8_t>(free - _seats.begin());
		*free = Seat {.state = SeatState::Taken,
		              .connection = connection,
		              .session = _makeSecret ? _makeSecret() : std::string(),
		              .sessionHash = std::nullopt,
		              .account = claims.subject,
		              .name = claims.name,
		              .ready = false,
		              .awaySince = 0,
		              .compares = {},
		              .resumes = 0,
		              .commands = {},
		              .sessionNumber = ++_sessions,
		              .lastBlock = std::nullopt,
		              .lastBlockInTurn = std::nullopt,
		              .blocksAgain = 0,
		              .refusedBlocks = 0,
		              .editor = claims.editor,
		              .debugger = claims.debugger};
		free->sessionHash = HashOf(free->session);
		peer.seat = seat;
		joined.slot = seat;
		joined.session = free->session;
		Log(spdlog::level::info, fmt::format("The player of god {} joins", seat));
		WaitForGodsOfTicket(claims);
	}
	else
	{
		if (ObserversFull())
		{
			Refuse(connection, "full");
			return;
		}
		peer.observer = ObserverCame(claims.name);
		joined.observer = peer.observer;
		joined.session = NewWatcher(connection, claims.name, lan ? std::string() : claims.subject, peer.observer, claims.editor,
		                            claims.debugger);
		Log(spdlog::level::info, fmt::format("An observer joins as observer {}", peer.observer));
	}
	peer.joined = true;
	peer.role = claims.role;
	peer.name = claims.name;
	peer.account = lan ? std::string() : claims.subject;
	peer.reports = lan ? std::nullopt : error_reports::ParseReportsConsent(claims.errorReports);
	peer.editor = claims.editor;
	peer.debugger = claims.debugger;
	if (claims.editor)
	{
		Log(spdlog::level::info, fmt::format("{} has the editor claim: the server takes the edits and the debug cheats of "
		                                     "this player",
		                                     log_names::Capitalised(Who(peer))));
	}
	SendTo(connection, joined);
}

bool LockstepHost::ObserversFull() const
{
	return std::max(Observers(), _watchers.size()) >= _settings.mostObservers || !FreeObserverNumber().has_value();
}

void LockstepHost::Resume(ConnectionId connection, Peer& peer, const game_socket::Resume& resume)
{
	const auto found = std::ranges::find_if(_seats, [this, &resume](const Seat& seat) {
		return (seat.state == SeatState::Taken || seat.state == SeatState::Away) &&
		       SessionMatches(seat.session, seat.sessionHash, resume.session);
	});
	// The server sends again only the turns that it kept, unless it sends its world. After a restart from a snapshot, a
	// client that the kept turns cannot bring back gets the world too.
	const bool ahead = resume.turn > _turnsDone;
	// A player who was away when the editor changed the world has the turns of the old world
	const auto watcher = std::ranges::find_if(_watchers, [this, &resume](const Watcher& each) {
		return SessionMatches(each.session, each.sessionHash, resume.session);
	});
	const bool missed =
	    found != _seats.end() ? found->missedWorldChange : watcher != _watchers.end() && watcher->missedWorldChange;
	// The scenario keeps its state out of the world, so the server has no world of it to send. The player gets the start of
	// the scenario again, and then each turn of it.
	const bool scenarioAgain = missed && _settings.start.scenario.has_value();
	if (scenarioAgain && !KeepsScenarioTurns())
	{
		Refuse(connection, "resume",
		       "the room started again on a testbed scenario while the player was away, and the server no longer keeps "
		       "the first turn of the scenario");
		return;
	}
	const bool keptTurns = scenarioAgain || (!missed && (resume.turn == _turnsDone || _history.contains(resume.turn)));
	const bool world =
	    !scenarioAgain && static_cast<bool>(_worldState) && (resume.world || missed || (_restored && (ahead || !keptTurns)));
	const bool kept = world || keptTurns;
	if (peer.joined)
	{
		Refuse(connection, "resume", "a resume on a connection that joined");
		return;
	}
	if (ahead && !world && !missed)
	{
		Refuse(connection, "resume",
		       fmt::format("the client is at turn {}, after the server's turn {}, and the server has no world to send",
		                   resume.turn, _turnsDone));
		return;
	}
	if (!kept)
	{
		Refuse(connection, "resume",
		       fmt::format("the server does not keep turn {} (it keeps from turn {} to {}) and has no world to send",
		                   resume.turn, _history.empty() ? _turnsDone : _history.begin()->first, _turnsDone));
		return;
	}
	if (found == _seats.end())
	{
		// A session of no god can be the session of an observer
		if (!ResumeObserver(connection, peer, resume, world, scenarioAgain))
		{
			const bool awayGod = std::ranges::any_of(_seats, [](const Seat& seat) { return seat.state == SeatState::Away; });
			Refuse(connection, "resume",
			       fmt::format("no god or observer has the secret of the session (gods away: {}, observers that can come "
			                   "back: {}, restored game: {})",
			                   awayGod ? "yes" : "no", _watchers.size(), _restored ? "yes" : "no"));
		}
		return;
	}
	const auto seat = static_cast<uint8_t>(found - _seats.begin());
	if (found->connection.has_value() && *found->connection != connection)
	{
		// A new socket of the same player replaces the old one
		_sockets.Close(*found->connection, server_close::k_GoingAway);
		_peers.erase(*found->connection);
	}
	const bool wasAway = found->state == SeatState::Away;
	found->state = SeatState::Taken;
	found->connection = connection;
	found->session = resume.session;
	++found->resumes;
	peer.joined = true;
	peer.role = game_socket::Role::God;
	peer.seat = seat;
	peer.editor = found->editor;
	peer.debugger = found->debugger;
	// The client keeps the editor claim of its join. When the lobby changed the right since then, the client gets it again.
	if (found->editorChanged)
	{
		SendTo(connection, game_socket::EditorRight {.editor = found->editor});
	}
	if (found->debuggerChanged)
	{
		SendTo(connection, game_socket::DebuggerRight {.debugger = found->debugger});
	}
	// A client whose world parted gets the server's world at the start of the next turn, and then the turns from there
	found->missedWorldChange = false;
	found->oldWorldChecksums = false;
	// A player who missed a change of the land loads the new land before the world of the server
	if (world && missed)
	{
		SendLandStart(connection);
	}
	if (world && SendWorld(connection))
	{
		// The checksums that the client sent for the turns of its parted world are no longer of use
		std::erase_if(_early, [seat](const auto& early) { return early.first.first == seat; });
		// The client loads the server's world, so the next checksum that differs starts a new desync
		found->compares.differs = false;
		Log(spdlog::level::info,
		    fmt::format("The player of slot {} is back from turn {} with the world of turn {}", seat, resume.turn, _turnsDone));
		if (wasAway)
		{
			Broadcast(game_socket::PlayerState {.slot = seat, .state = game_socket::PlayerState::State::Back});
		}
		return;
	}
	if (scenarioAgain)
	{
		// The checksums that the client sends are of its old world until its report that the testbed of the scenario
		// loaded
		std::erase_if(_early, [seat](const auto& early) { return early.first.first == seat; });
		found->compares.differs = false;
		found->oldWorldChecksums = true;
		SendScenarioAgain(connection);
		Log(spdlog::level::info,
		    fmt::format("The player of slot {} is back from turn {} and plays the testbed scenario {} from its turn {}; the "
		                "server is at turn {}",
		                seat, resume.turn, *_settings.start.scenario, _scenarioStart->turn, _turnsDone));
		if (wasAway)
		{
			Broadcast(game_socket::PlayerState {.slot = seat, .state = game_socket::PlayerState::State::Back});
		}
		return;
	}
	SendTo(connection, game_socket::Resumed {.turn = _turnsDone});
	SendKeptTurns(connection, resume.turn);
	Log(spdlog::level::info,
	    fmt::format("The player of slot {} is back from turn {}; the server is at turn {}", seat, resume.turn, _turnsDone));
	if (wasAway)
	{
		Broadcast(game_socket::PlayerState {.slot = seat, .state = game_socket::PlayerState::State::Back});
	}
}

bool LockstepHost::ResumeObserver(ConnectionId connection, Peer& peer, const game_socket::Resume& resume, bool world,
                                  bool scenarioAgain)
{
	const auto found = std::ranges::find_if(_watchers, [this, &resume](const Watcher& watcher) {
		return SessionMatches(watcher.session, watcher.sessionHash, resume.session);
	});
	if (found == _watchers.end())
	{
		return false;
	}
	if (found->connection.has_value() && *found->connection != connection)
	{
		// A new socket of the same observer replaces the old one
		_sockets.Close(*found->connection, server_close::k_GoingAway);
		_peers.erase(*found->connection);
	}
	found->connection = connection;
	found->session = resume.session;
	found->awaySince = 0;
	const bool missed = found->missedWorldChange;
	found->missedWorldChange = false;
	++found->resumes;
	peer.joined = true;
	peer.role = game_socket::Role::Observer;
	peer.name = found->name;
	peer.account = found->account;
	peer.seat.reset();
	peer.observer = found->number;
	peer.editor = found->editor;
	peer.debugger = found->debugger;
	if (found->editorChanged)
	{
		SendTo(connection, game_socket::EditorRight {.editor = found->editor});
	}
	if (found->debuggerChanged)
	{
		SendTo(connection, game_socket::DebuggerRight {.debugger = found->debugger});
	}
	// An observer comes back as a god does: the world of the server when its world parted, else the turns that it missed.
	// An observer has no god, so the other players get no message.
	if (world && missed)
	{
		SendLandStart(connection);
	}
	if (world && SendWorld(connection))
	{
		Log(spdlog::level::info,
		    fmt::format("An observer is back from turn {} with the world of turn {}", resume.turn, _turnsDone));
		return true;
	}
	if (scenarioAgain)
	{
		SendScenarioAgain(connection);
		Log(spdlog::level::info, fmt::format("An observer is back from turn {} and plays the testbed scenario from its turn {}",
		                                     resume.turn, _scenarioStart->turn));
		return true;
	}
	SendTo(connection, game_socket::Resumed {.turn = _turnsDone});
	SendKeptTurns(connection, resume.turn);
	Log(spdlog::level::info,
	    fmt::format("An observer is back from turn {}; the server is at turn {}", resume.turn, _turnsDone));
	return true;
}

bool LockstepHost::KeepsScenarioTurns() const
{
	return _scenarioStart.has_value() && (_turnsDone == _scenarioStart->turn || _history.contains(_scenarioStart->turn));
}

std::optional<uint32_t> LockstepHost::HeldScenarioTurn() const
{
	if (!_scenarioStart.has_value() || !_settings.start.scenario.has_value())
	{
		return std::nullopt;
	}
	// An away seat or observer that missed the start loses its place after the time to come back, and the hold then ends
	const bool seatMissed = std::ranges::any_of(_seats, [](const Seat& seat) {
		return (seat.state == SeatState::Taken || seat.state == SeatState::Away) && seat.missedWorldChange;
	});
	const bool observerMissed = std::ranges::any_of(_watchers, &Watcher::missedWorldChange);
	if (!seatMissed && !observerMissed)
	{
		return std::nullopt;
	}
	return _scenarioStart->turn;
}

void LockstepHost::ForgetOldTurns(uint32_t turn)
{
	_history.erase(_history.begin(), _history.lower_bound(FirstKeptTurn(turn, _settings.keptTurns, HeldScenarioTurn())));
}

void LockstepHost::SendScenarioAgain(ConnectionId connection)
{
	// The client starts the game again on the testbed with the scenario, as the other players did at the start of the
	// scenario. It then does each turn from the first turn of the scenario.
	SendTo(connection, *_scenarioStart);
	SendTo(connection, game_socket::Resumed {.turn = _turnsDone});
	SendKeptTurns(connection, _scenarioStart->turn);
}

void LockstepHost::SendLandStart(ConnectionId connection)
{
	if (!_landStart.has_value())
	{
		return;
	}
	// The client starts the game again on the land, as the other players did at the change. The world of the server then
	// replaces the world of the land.
	auto start = *_landStart;
	start.gods = Gods();
	SendTo(connection, start);
}

void LockstepHost::SendKeptTurns(ConnectionId connection, uint32_t from)
{
	// A kept turn can hold a mind load or a script act of the editor: its file goes first
	SendEditorMindFiles(connection);
	SendEditorScriptFiles(connection);
	for (auto turn = _history.lower_bound(from); turn != _history.end(); ++turn)
	{
		_sockets.SendBinary(connection, turn->second);
		if (const auto checksum = _checksums.find(turn->first + 1); checksum != _checksums.end())
		{
			_sockets.SendBinary(connection, turn_codec::Encode(turn_codec::TurnChecksum {.turn = checksum->first,
			                                                                             .checksum = checksum->second}));
		}
	}
	if (_stoppedAfter.has_value())
	{
		SendTo(connection, game_socket::GameStop {.turn = *_stoppedAfter});
	}
	SendLoadWait(connection);
	SendRoomClock(connection);
}

void LockstepHost::SendLoadWait(ConnectionId connection)
{
	// A player who comes back or joins during the wait for the loads gets the wait, and counts down from the same end
	if (_loadWait && !_loadingSent.empty())
	{
		SendTo(connection, game_socket::LoadWait {.loading = _loadingSent, .secondsLeft = LoadSecondsLeft()});
	}
}

game_socket::GameTime LockstepHost::RoomClockFrame(game_socket::TimeAct act, std::string by) const
{
	return game_socket::GameTime {.paused = _roomClock.paused,
	                              .speed = _roomClock.speed,
	                              .act = act,
	                              .by = std::move(by),
	                              .turn = _turnsDone,
	                              .period = _roomClock.period};
}

void LockstepHost::SendRoomClock(ConnectionId connection)
{
	// The clock of a player who comes back can be from before a change, or from before a restart of the server
	if (_started)
	{
		SendTo(connection, RoomClockFrame(game_socket::TimeAct::Play, {}));
	}
}

bool LockstepHost::AnyEditorInGame() const
{
	const bool god = std::ranges::any_of(_seats, [](const Seat& seat) {
		return seat.editor && (seat.state == SeatState::Taken || seat.state == SeatState::Away);
	});
	return god || std::ranges::any_of(_watchers, &Watcher::editor);
}

void LockstepHost::TimeFrom(ConnectionId connection, const Peer& peer, const game_socket::EditorTime& request)
{
	namespace room_clock = online::room_clock;
	if (!peer.joined || !_started)
	{
		return;
	}
	if (const auto refusal =
	        room_clock::RefusalOf(room_clock::k_Rule, {.editor = peer.editor, .debugger = peer.debugger}, _roomClock, request))
	{
		++_refusedTimeRequests;
		Log(spdlog::level::warn,
		    fmt::format("The server refuses the request \"{}\" of the clock from {}: {}", game_socket::TimeActName(request.act),
		                Who(peer), room_clock::RefusalText(*refusal)));
		const auto reason =
		    *refusal == room_clock::Refusal::NoRight ? game_socket::k_NoEditorClaim : game_socket::k_TimeRefused;
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(reason), .commands = 1});
		return;
	}
	_roomClock = room_clock::Apply(_roomClock, request);
	switch (request.act)
	{
	case game_socket::TimeAct::Pause:
		Log(spdlog::level::info, fmt::format("{} paused the game after turn {}: the server sends no turns",
		                                     log_names::Capitalised(Who(peer)), _turnsDone));
		break;
	case game_socket::TimeAct::Play:
		Log(spdlog::level::info,
		    fmt::format("{} started the game again after turn {}", log_names::Capitalised(Who(peer)), _turnsDone));
		break;
	case game_socket::TimeAct::Step:
		Log(spdlog::level::info,
		    fmt::format("{} asked for one turn after turn {}", log_names::Capitalised(Who(peer)), _turnsDone));
		break;
	case game_socket::TimeAct::Speed:
		Log(spdlog::level::info, fmt::format("{} set the time of a turn to {:.2f} times a tenth of a second after turn {}",
		                                     log_names::Capitalised(Who(peer)), _roomClock.speed, _turnsDone));
		break;
	}
	// With the rule, every player sees a line. Without it, each computer sets its clock but shows no line.
	Broadcast(RoomClockFrame(request.act, room_clock::k_Rule.tellsEveryPlayer ? peer.name : std::string()));
}

void LockstepHost::PaceFrom(const Peer& peer, const game_socket::GamePace& request)
{
	// The speed of the game of each player sets the time between two turns for all the players, as in the game. The
	// change needs no claim, and no player sees a line for it.
	if (!peer.joined || !_started)
	{
		return;
	}
	_roomClock = online::room_clock::ApplyPeriod(_roomClock, request.period);
	Log(spdlog::level::info, fmt::format("The speed of the game of {} sets the time between two turns to {} ms after turn {}",
	                                     Who(peer), request.period, _turnsDone));
	Broadcast(RoomClockFrame(game_socket::TimeAct::Speed, {}));
}

std::string LockstepHost::NewWatcher(ConnectionId connection, std::string name, std::string account, uint8_t number,
                                     bool editor, bool debugger)
{
	if (!_makeSecret)
	{
		return {};
	}
	auto session = _makeSecret();
	_watchers.push_back(Watcher {.session = session,
	                             .sessionHash = HashOf(session),
	                             .connection = connection,
	                             .awaySince = 0,
	                             .resumes = 0,
	                             .name = std::move(name),
	                             .account = std::move(account),
	                             .number = number,
	                             .editor = editor,
	                             .debugger = debugger});
	return session;
}

std::optional<uint8_t> LockstepHost::FreeObserverNumber() const
{
	for (uint8_t number = 1; number <= turn_codec::k_MostObserverNumber; ++number)
	{
		if (!_observerBlocks.contains(number))
		{
			return number;
		}
	}
	return std::nullopt;
}

uint8_t LockstepHost::ObserverCame(std::string_view name)
{
	const auto number = FreeObserverNumber();
	if (!number.has_value())
	{
		return 0;
	}
	_observerBlocks.emplace(*number, ObserverBlocks {});
	_observerArrivals.emplace_back(*number, std::string(name));
	return *number;
}

void LockstepHost::ObserverGone(uint8_t number)
{
	if (number == 0 || !_observerBlocks.contains(number))
	{
		return;
	}
	// An observer that leaves before a turn told of its come is not told at all, and its number is free at once
	if (std::erase_if(_observerArrivals, [number](const auto& arrival) { return arrival.first == number; }) > 0)
	{
		_observerBlocks.erase(number);
		return;
	}
	_observerDepartures.push_back(number);
}

std::vector<uint8_t> LockstepHost::ObserverNumbers() const
{
	std::vector<uint8_t> numbers;
	numbers.reserve(_observerBlocks.size());
	for (const auto& [number, blocks] : _observerBlocks)
	{
		numbers.push_back(number);
	}
	return numbers;
}

void LockstepHost::RefuseEditorCommands(ConnectionId connection, const Peer& peer,
                                        std::vector<player_commands::Action>& actions)
{
	// A network game has no lands of the story. Thus the server refuses each skip to a land of the story, also from a player
	// with the editor claim.
	const auto refusedSkips =
	    std::erase_if(actions, [](const auto& action) { return player_commands::ServerAlwaysRefuses(action); });
	if (refusedSkips > 0)
	{
		_refusedEditorCommands += static_cast<uint32_t>(refusedSkips);
		Log(spdlog::level::warn,
		    fmt::format("The server refuses {} skips to a land of the story of {}: a network game has none", refusedSkips,
		                Who(peer)));
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(game_socket::k_NoStoryLands),
		                                                .commands = static_cast<uint32_t>(refusedSkips)});
	}
	// The server refuses the edits of the editor and the debug cheats of a player with no editor claim. No turn holds them,
	// so the other players do not get them. The log tells each refusal, and the player gets the reason.
	const auto refused = std::erase_if(
	    actions, [&peer](const auto& action) { return player_commands::OnlyEditorSends(action) && !peer.editor; });
	if (refused > 0)
	{
		_refusedEditorCommands += static_cast<uint32_t>(refused);
		Log(spdlog::level::warn,
		    fmt::format("The server refuses {} edit or cheat commands of {}: the join ticket has no editor claim", refused,
		                Who(peer)));
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(game_socket::k_NoEditorClaim),
		                                                .commands = static_cast<uint32_t>(refused)});
	}
	// The server refuses the acts of the debug windows of a player with no debugger claim, and an act with a value that no
	// computer takes. The log tells each refusal, and a player with no claim gets the reason.
	const auto noDebugger = std::erase_if(
	    actions, [&peer](const auto& action) { return player_commands::OnlyDebuggerSends(action) && !peer.debugger; });
	if (noDebugger > 0)
	{
		_refusedDebuggerCommands += static_cast<uint32_t>(noDebugger);
		Log(spdlog::level::warn,
		    fmt::format("The server refuses {} acts of the debug windows of {}: the join ticket has no debugger claim",
		                noDebugger, Who(peer)));
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(game_socket::k_NoDebuggerClaim),
		                                                .commands = static_cast<uint32_t>(noDebugger)});
	}
	const auto badDebugValue = std::erase_if(actions, [this, &peer](const auto& action) {
		const auto refusal = debug_acts::RefusalOf(action);
		if (refusal.has_value())
		{
			Log(spdlog::level::warn,
			    fmt::format("The server refuses an act of the debug windows of {}: {}", Who(peer), *refusal));
		}
		return refusal.has_value();
	});
	_refusedDebuggerCommands += static_cast<uint32_t>(badDebugValue);
	// The server also refuses an edit of the editor with a value that no computer takes, such as a scale out of the range
	// of the editor. The editor of the game does not send such an edit, so the player gets no line. The log tells each one.
	const auto badValue = std::erase_if(actions, [this, &peer](const auto& action) {
		std::optional<std::string_view> refusal;
		if (const auto* edit = std::get_if<player_commands::EditorEdit>(&action))
		{
			refusal = editor::EditRefusal(*edit);
		}
		else if (const auto* spawn = std::get_if<player_commands::EditorCreatureSpawn>(&action))
		{
			refusal = editor::CreatureSpawnRefusal(*spawn);
		}
		else if (const auto* villager = std::get_if<player_commands::EditorVillagerEdit>(&action))
		{
			refusal = editor::VillagerEditRefusal(*villager);
		}
		else if (const auto* stroke = std::get_if<player_commands::EditorLandStroke>(&action))
		{
			refusal = editor::land_edits::LandStrokeRefusal(*stroke, _settings.landCountries ? _settings.landCountries()
			                                                                                 : std::optional<int> {});
		}
		else if (const auto* path = std::get_if<player_commands::EditorPath>(&action))
		{
			refusal = editor::land_edits::PathRefusal(*path);
		}
		else if (const auto* remake = std::get_if<player_commands::EditorRemake>(&action))
		{
			refusal = editor::RemakeRefusal(*remake);
		}
		else if (const auto* load = std::get_if<player_commands::EditorMindLoad>(&action))
		{
			// The file came on the game socket before the block, so the server keeps it now
			refusal = editor::mind_loads::MindLoadRefusal(*load, !_mindFiles.Find(load->file).empty());
		}
		else if (const auto* script = std::get_if<player_commands::EditorScript>(&action))
		{
			refusal = editor::script_acts::ScriptActRefusal(*script);
		}
		else if (const auto* land = std::get_if<player_commands::EditorLandScript>(&action))
		{
			// The file of an open came on the game socket before the block, so the server keeps it now
			refusal = editor::script_acts::LandScriptRefusal(
			    *land, !_scriptFiles.Find(game_socket::EditorScriptFile::Kind::LandScript, land->file).empty());
		}
		else if (const auto* program = std::get_if<player_commands::EditorScriptProgram>(&action))
		{
			const auto kind = editor::script_acts::FileKindOf(*program);
			refusal = editor::script_acts::ProgramRefusal(*program, !kind.has_value() ||
			                                                            !_scriptFiles.Find(*kind, program->file).empty());
		}
		if (refusal.has_value())
		{
			Log(spdlog::level::warn, fmt::format("The server refuses an edit of the editor of {}: {}", Who(peer), *refusal));
		}
		return refusal.has_value();
	});
	_refusedEditorValues += static_cast<uint32_t>(badValue);
}

void LockstepHost::LogDebugCheats(const Peer& peer, const std::vector<player_commands::Action>& actions)
{
	for (const auto& action : actions)
	{
		if (const auto* cheat = std::get_if<player_commands::DebugCheat>(&action))
		{
			Log(spdlog::level::info, fmt::format("The server takes the debug cheat {} {} of {}, who has the editor claim",
			                                     debug_cheats::NameOf(static_cast<debug_cheats::Cheat>(cheat->cheat)),
			                                     cheat->on ? "on" : "off", Who(peer)));
		}
	}
}

void LockstepHost::ObserverBlock(ConnectionId connection, const Peer& peer, turn_codec::CommandBlock& block)
{
	const auto found = _observerBlocks.find(peer.observer);
	if (found == _observerBlocks.end())
	{
		++_refusedBlocks;
		return;
	}
	// An observer sends only the report of its hand and camera and the lines of the chat. An observer with the editor claim
	// also sends the edits of the editor.
	RefuseEditorCommands(connection, peer, block.actions);
	if (std::erase_if(block.actions, [&peer](const auto& action) {
		    return !player_commands::ServerTakesFromObserver(action, peer.editor);
	    }) > 0)
	{
		++_refusedBlocks;
	}
	auto& blocks = found->second;
	// An observer that came back sends again the blocks that no turn held, as the player of a god does
	if (blocks.lastBlock.has_value() && !turn_codec::SequenceAfter(block.sequence, *blocks.lastBlock))
	{
		return;
	}
	blocks.lastBlock = block.sequence;
	turn_codec::StampedBlock stamped {
	    .sender = ObserversGod(), .sequence = block.sequence, .actions = std::move(block.actions), .observer = peer.observer};
	auto& used = _pendingObserverBytes[peer.observer];
	const auto blockBytes = turn_codec::BlockSize(stamped);
	if (used + blockBytes > k_MostGodBytesInTurn)
	{
		++_refusedBlocks;
		stamped.actions.clear();
	}
	else
	{
		used += blockBytes;
	}
	_pending.push_back(PendingBlock {.block = std::move(stamped), .seat = 0, .session = 0, .observer = peer.observer});
}

void LockstepHost::AddObserverBlocks(turn_codec::TurnBundle& bundle, uint32_t turn)
{
	const auto god = ObserversGod();
	const bool in = ObserversInGame() > 0;
	// The god of the observers comes into the game with its first observer
	if (in && !_observersIn)
	{
		_observersIn = true;
		bundle.blocks.push_back(
		    turn_codec::StampedBlock {.sender = god, .sequence = 0, .actions = {player_commands::ObserversJoined {}}});
		Log(spdlog::level::info,
		    fmt::format("Turn {}: the god of player {} of the observers comes into the game", turn, static_cast<int>(god)));
	}
	for (const auto number : _observerDepartures)
	{
		bundle.blocks.push_back(turn_codec::StampedBlock {
		    .sender = god, .sequence = 0, .actions = {player_commands::ObserverOut {}}, .observer = number});
		_observerBlocks.erase(number);
	}
	_observerDepartures.clear();
	for (const auto& [number, name] : _observerArrivals)
	{
		auto text = gui::ToUtf16(name);
		text.resize(std::min(text.size(), turn_codec::k_MostObserverNameCharacters));
		bundle.blocks.push_back(turn_codec::StampedBlock {.sender = god,
		                                                  .sequence = 0,
		                                                  .actions = {player_commands::ObserverIn {.name = std::move(text)}},
		                                                  .observer = number});
	}
	_observerArrivals.clear();
	// The god goes when its last observer left
	if (!in && _observersIn)
	{
		_observersIn = false;
		bundle.blocks.push_back(
		    turn_codec::StampedBlock {.sender = god, .sequence = 0, .actions = {player_commands::ObserversLeft {}}});
		Log(spdlog::level::info,
		    fmt::format("Turn {}: the god of player {} of the observers leaves the game", turn, static_cast<int>(god)));
	}
}

void LockstepHost::ObserverLeft(std::string_view name)
{
	// Before the start, the room shows who is in it. A session that a restore gave has no name, so no player can be told.
	if (!_started || name.empty())
	{
		return;
	}
	Broadcast(game_socket::ObserverLeft {.name = std::string(name)});
}

void LockstepHost::AnnounceToPlayers(std::string_view text)
{
	if (!_started || text.empty())
	{
		return;
	}
	Broadcast(game_socket::RoomChat {.from = std::string(game_socket::k_ServerSpeaker), .text = std::string(text)});
}

std::optional<SessionHash> LockstepHost::HashOf(std::string_view secret) const
{
	if (secret.empty() || !_settings.sessionHasher)
	{
		return std::nullopt;
	}
	return _settings.sessionHasher->Hash(secret);
}

bool LockstepHost::SessionMatches(std::string_view session, const std::optional<SessionHash>& hash,
                                  std::string_view given) const
{
	if (given.empty())
	{
		return false;
	}
	if (!session.empty())
	{
		return SameSecret(session, given);
	}
	return hash.has_value() && _settings.sessionHasher && _settings.sessionHasher->Matches(*hash, given);
}

bool LockstepHost::SendWorld(ConnectionId connection)
{
	const auto state = _worldState ? _worldState() : std::vector<uint8_t> {};
	if (state.empty())
	{
		return false;
	}
	SendTo(connection, game_socket::Resumed {.turn = _turnsDone, .world = true});
	// The turns after the world can hold a mind load or a script act of the editor: the files go first
	SendEditorMindFiles(connection);
	SendEditorScriptFiles(connection);
	size_t parts = 0;
	size_t refused = 0;
	for (const auto& part : turn_codec::SplitWorld(_turnsDone, state))
	{
		++parts;
		if (!_sockets.SendBinary(connection, turn_codec::Encode(part)))
		{
			++refused;
		}
	}
	// The socket of the server writes a line when the client has all the bytes, with the time that it took
	Log(refused == 0 ? spdlog::level::info : spdlog::level::warn,
	    fmt::format("The server sends its world of turn {} ({} bytes in {} parts) to connection {} ({}){}", _turnsDone,
	                state.size(), parts, connection, WhoIs(connection),
	                refused == 0 ? std::string() : fmt::format("; the socket refused {} parts", refused)));
	// A client that was away when the turns stopped did not get the stop. No turn comes after this world.
	if (_stoppedAfter.has_value())
	{
		SendTo(connection, game_socket::GameStop {.turn = *_stoppedAfter});
	}
	SendLoadWait(connection);
	SendRoomClock(connection);
	return true;
}

void LockstepHost::JoinRunning(ConnectionId connection, Peer& peer, const join_ticket::Claims& claims, bool byName)
{
	// A player who joins the game that turns needs the server's world. The testbed scenario of the tools keeps its state
	// out of the world and plays from the first turn, so nobody can join its game as it turns.
	if (!_worldState || _settings.start.scenario.has_value())
	{
		Refuse(connection, "started",
		       fmt::format("a player joins a game that turns, and {}",
		                   _worldState ? "a scenario game takes nobody after the start" : "the server has no world to send"));
		return;
	}
	// The player of a god that waits, or whose old socket is not closed yet, comes back into the god (MP-Q6). The ticket
	// of the lobby shows the account, so a new process of the player needs no secret of the old session. A name on the
	// local network is only a label that any computer can give: a player who joins by name never takes a god. The player
	// of the god comes back only with the secret of the session.
	const auto own = std::ranges::find_if(_seats, [&claims, byName](const Seat& seat) {
		return !byName && claims.role == game_socket::Role::God && !seat.account.empty() && seat.account == claims.subject &&
		       (seat.state == SeatState::Taken || seat.state == SeatState::Away);
	});
	if (own == _seats.end() && ObserversFull())
	{
		Refuse(connection, "full", fmt::format("a player finds the room full of observers ({})", _settings.mostObservers));
		return;
	}
	auto start = _settings.start;
	start.turn = _turnsDone;
	start.gods = Gods();
	game_socket::Joined joined {
	    .role = game_socket::Role::Observer, .slot = std::nullopt, .session = {}, .name = claims.name, .start = start};
	joined.editor = claims.editor;
	joined.debugger = claims.debugger;
	joined.dataFiles = DataFiles();
	joined.capture = _capture != nullptr;
	if (own != _seats.end())
	{
		const auto seat = static_cast<uint8_t>(own - _seats.begin());
		if (own->connection.has_value() && *own->connection != connection)
		{
			// The new socket of the player replaces the old one
			_sockets.Close(*own->connection, server_close::k_GoingAway);
			_peers.erase(*own->connection);
		}
		const bool wasAway = own->state == SeatState::Away;
		own->state = SeatState::Taken;
		own->connection = connection;
		// A new secret, so that the old process of the player cannot take the god back
		own->session = _makeSecret ? _makeSecret() : std::string();
		own->sessionHash = HashOf(own->session);
		// The new process of the player counts its blocks of commands from 0
		own->sessionNumber = ++_sessions;
		own->lastBlock.reset();
		own->lastBlockInTurn.reset();
		++own->resumes;
		own->editor = claims.editor;
		own->debugger = claims.debugger;
		std::erase_if(_early, [seat](const auto& early) { return early.first.first == seat; });
		peer.role = game_socket::Role::God;
		peer.seat = seat;
		joined.role = game_socket::Role::God;
		joined.slot = seat;
		joined.session = own->session;
		Log(spdlog::level::info, fmt::format("The player of god {} comes back at turn {}", seat, _turnsDone));
		if (wasAway)
		{
			Broadcast(game_socket::PlayerState {.slot = seat, .state = game_socket::PlayerState::State::Back});
		}
	}
	else
	{
		// Any other player who joins after the start is an observer (MP-Q12)
		peer.role = game_socket::Role::Observer;
		peer.observer = ObserverCame(claims.name);
		joined.observer = peer.observer;
		joined.session = NewWatcher(connection, claims.name, byName ? std::string() : claims.subject, peer.observer,
		                            claims.editor, claims.debugger);
		Log(spdlog::level::info,
		    fmt::format("An observer joins the game at turn {} as observer {}", _turnsDone, peer.observer));
	}
	peer.joined = true;
	peer.name = claims.name;
	peer.account = byName ? std::string() : claims.subject;
	peer.reports = byName ? std::nullopt : error_reports::ParseReportsConsent(claims.errorReports);
	peer.editor = claims.editor;
	peer.debugger = claims.debugger;
	SendTo(connection, joined);
	SendTo(connection, start);
	SendWorld(connection);
}

void LockstepHost::Binary(ConnectionId connection, std::span<const uint8_t> bytes)
{
	const auto found = _peers.find(connection);
	if (found == _peers.end() || !found->second.joined)
	{
		return;
	}
	const auto& peer = found->second;
	auto decoded = turn_codec::Decode(bytes);
	// A client with another version of the format of the turns cannot play in this game. The server closes it.
	if (decoded.error == turn_codec::DecodeError::Version)
	{
		++_refusedBlocks;
		Refuse(connection, "version",
		       fmt::format("a binary frame of version {} of the format of the turns, not version {}",
		                   static_cast<unsigned>(bytes.front()), static_cast<unsigned>(turn_codec::k_Version)));
		return;
	}
	if (!decoded.frame.has_value())
	{
		++_refusedBlocks;
		return;
	}
	if (auto* block = std::get_if<turn_codec::CommandBlock>(&*decoded.frame))
	{
		// A god and an observer send commands, only during the game. A command that only the server sends is left out.
		if (!_started)
		{
			++_refusedBlocks;
			return;
		}
		if (peer.role == game_socket::Role::Observer)
		{
			ObserverBlock(connection, peer, *block);
			return;
		}
		if (peer.role != game_socket::Role::God || !peer.seat.has_value())
		{
			++_refusedBlocks;
			return;
		}
		const auto before = block->actions.size();
		RefuseEditorCommands(connection, peer, block->actions);
		std::erase_if(block->actions, [this](const auto& action) { return LeavesOut(action, _settings.testCommands); });
		LogDebugCheats(peer, block->actions);
		if (block->actions.size() != before)
		{
			++_refusedBlocks;
		}
		auto& seat = _seats[*peer.seat];
		// A client that came back sends again the blocks that no turn held. The server takes each block one time only.
		if (seat.lastBlock.has_value() && !turn_codec::SequenceAfter(block->sequence, *seat.lastBlock))
		{
			++seat.blocksAgain;
			Log(spdlog::level::info, fmt::format("The server had block {} of slot {}: it leaves out the block that came again",
			                                     block->sequence, *peer.seat));
			return;
		}
		seat.lastBlock = block->sequence;
		// The commands of one god in a turn fit in one frame at most. The server refuses the commands of a block that go
		// over this, so that the flood of one god does not push the commands of the other gods out of the turn.
		auto& used = _pendingBytes[*peer.seat];
		const auto blockBytes =
		    turn_codec::BlockSize({.sender = SeatPlayer(*peer.seat), .sequence = block->sequence, .actions = block->actions});
		if (used + blockBytes > k_MostGodBytesInTurn)
		{
			++_refusedBlocks;
			// The log gets the first refused block of the god and then one line for each 100 blocks
			if (seat.refusedBlocks++ % k_RefusedLogEvery == 0)
			{
				Log(spdlog::level::warn,
				    fmt::format("The commands of slot {} do not fit in the turn: the server refuses block {}", *peer.seat,
				                block->sequence));
			}
			block->actions.clear();
		}
		else
		{
			used += blockBytes;
		}
		if (!block->actions.empty())
		{
			for (const auto& action : block->actions)
			{
				++seat.commands[static_cast<uint8_t>(turn_codec::TagOf(action))];
			}
		}
		// A block with no command left still goes to the next turn's count of blocks, so its number is in a turn
		_pending.push_back(PendingBlock {
		    .block = {.sender = SeatPlayer(*peer.seat), .sequence = block->sequence, .actions = std::move(block->actions)},
		    .seat = *peer.seat,
		    .session = seat.sessionNumber});
	}
	else if (const auto* checksum = std::get_if<turn_codec::TurnChecksum>(&*decoded.frame))
	{
		if (peer.seat.has_value() && !_seats[*peer.seat].oldWorldChecksums)
		{
			CompareClient(*peer.seat, checksum->turn, checksum->checksum);
		}
	}
	else if (const auto* ping = std::get_if<turn_codec::Ping>(&*decoded.frame))
	{
		_sockets.SendBinary(connection, turn_codec::Encode(turn_codec::Pong {.id = ping->id, .time = ping->time}));
	}
}

void LockstepHost::Closed(ConnectionId connection, uint16_t code)
{
	const auto found = _peers.find(connection);
	if (found == _peers.end())
	{
		return;
	}
	// The socket of the server writes the cause of a close with no close frame on the line before
	Log(spdlog::level::info,
	    fmt::format("Connection {} ({}) closed from the side of the client: code {}{}, open for {} s", connection,
	                WhoIs(connection), code, code == server_close::k_NoCloseFrame ? " (no close frame)" : "",
	                (_clock() - found->second.openedAt) / 1'000'000));
	const auto seat = found->second.seat;
	const bool observer = found->second.joined && found->second.role == game_socket::Role::Observer;
	const auto name = found->second.name;
	const auto number = found->second.observer;
	_peers.erase(found);
	if (_capture && seat.has_value())
	{
		_capture->Gone(*seat);
	}
	if (const auto watcher = std::ranges::find(_watchers, std::optional(connection), &Watcher::connection);
	    watcher != _watchers.end())
	{
		// Before the start, the session of the observer ends. After the start, the observer can come back for a time.
		if (!_started)
		{
			ObserverGone(watcher->number);
			_watchers.erase(watcher);
		}
		else
		{
			watcher->connection.reset();
			watcher->awaySince = _clock();
			Log(spdlog::level::info, "An observer lost the connection; it can come back");
		}
		return;
	}
	// An observer with no session cannot come back: it left the game
	if (observer)
	{
		ObserverGone(number);
		ObserverLeft(name);
		return;
	}
	if (!seat.has_value() || _seats[*seat].connection != connection)
	{
		return;
	}
	auto& place = _seats[*seat];
	place.connection.reset();
	if (!_started)
	{
		// Before the start, the slot is free again. A god who leaves during the start stops the start.
		Log(spdlog::level::info, fmt::format("The player of slot {} left the room", *seat));
		place = Seat {};
		if (Starting())
		{
			StopStart(game_socket::StartStop {});
		}
		return;
	}
	place.state = SeatState::Away;
	place.awaySince = _clock();
	// The player lost the connection after a change of the world and before the report that the client loaded the new
	// world. The client can still have the old world, so it comes back as a player who was away at the change.
	if (std::exchange(place.oldWorldChecksums, false))
	{
		place.missedWorldChange = true;
	}
	Log(spdlog::level::info, fmt::format("The player of slot {} lost the connection; the god waits", *seat));
	Broadcast(game_socket::PlayerState {.slot = *seat, .state = game_socket::PlayerState::State::Away});
}

void LockstepHost::CloseSeat(uint8_t seat)
{
	auto& place = _seats[seat];
	if (place.state == SeatState::Closed || place.state == SeatState::Open)
	{
		return;
	}
	place.state = SeatState::Closed;
	place.connection.reset();
	if (_started)
	{
		_leaving.push_back(seat);
		Broadcast(game_socket::PlayerState {.slot = seat, .state = game_socket::PlayerState::State::Left});
	}
	else
	{
		place = Seat {};
	}
}

void LockstepHost::Update()
{
	const auto now = _clock();
	if (_capture)
	{
		_capture->Update(now);
	}
	// A change of the world that the editor asked for comes between two turns, before the next turn
	ApplyWorldChange();
	// A connection that does not join or come back in its time closes, so that a socket with no ticket does not stay
	std::vector<ConnectionId> late;
	for (const auto& [connection, peer] : _peers)
	{
		if (!peer.joined && now - peer.openedAt > connection_limits::k_JoinMicroseconds)
		{
			late.push_back(connection);
		}
	}
	for (const auto connection : late)
	{
		Refuse(connection, "protocol",
		       fmt::format("no join or resume in {} s after the socket opened",
		                   connection_limits::k_JoinMicroseconds / 1'000'000));
	}
	// An observer that does not come back in the time to come back loses its session, and so leaves the game
	std::vector<std::pair<std::string, uint8_t>> gone;
	if (std::erase_if(_watchers, [this, now, &gone](const Watcher& watcher) {
		    const bool ends = !watcher.connection.has_value() && now - watcher.awaySince > _settings.comeBackMicroseconds;
		    if (ends)
		    {
			    gone.emplace_back(watcher.name, watcher.number);
		    }
		    return ends;
	    }) > 0)
	{
		Log(spdlog::level::info, "An observer did not come back: its session ends");
	}
	for (const auto& [name, number] : gone)
	{
		ObserverGone(number);
		ObserverLeft(name);
	}
	if (AllComputerGods())
	{
		// A room with no human god starts at once. The observers join the running game and get its world.
		if (!_started)
		{
			StartGame();
		}
		const auto observers = Observers();
		_observerSeen = _observerSeen || observers > 0;
		if (!_observersJoined && observers >= _settings.minGods)
		{
			_observersJoined = true;
			Log(spdlog::level::info, fmt::format("{} observers joined: the world of computer gods turns", observers));
		}
		return;
	}
	if (!_started)
	{
		const auto inRoom = std::ranges::count(_seats, SeatState::Taken, &Seat::state);
		if (inRoom == 0 && !_settings.lobby.has_value() && _godsToWaitFor != _settings.minGods)
		{
			// The gods of a lobby's game left the room before the start: the room waits for its own fewest gods again
			_godsToWaitFor = _settings.minGods;
			Log(spdlog::level::info, fmt::format("The room is empty: it starts with {} gods at least", _godsToWaitFor));
		}
		const auto ready =
		    std::ranges::count_if(_seats, [](const Seat& seat) { return seat.state == SeatState::Taken && seat.ready; });
		if (!Starting() && RoomStarts(static_cast<size_t>(inRoom), static_cast<size_t>(ready), _godsToWaitFor))
		{
			QueryLands();
		}
		return;
	}
	// The shorter time starts when no god's player is connected and a god waits for its player. It starts only after a
	// god's player connected to this process, so that the players have the full time to come back after a restore.
	if (AnyGodConnected())
	{
		_allGoneSince.reset();
		_godConnectedHere = true;
	}
	else if (_godConnectedHere && !_allGoneSince.has_value() &&
	         std::ranges::any_of(_seats, [](const Seat& seat) { return seat.state == SeatState::Away; }))
	{
		_allGoneSince = now;
	}
	// When the players of all the gods lost the connection, the gods wait only for the shorter time
	const bool allGone = _allGoneSince.has_value() && now - *_allGoneSince > _settings.allGoneMicroseconds;
	if (allGone)
	{
		Log(spdlog::level::info, fmt::format("No god's player came back in {} s: each away god is defeated",
		                                     _settings.allGoneMicroseconds / 1'000'000));
		_allGoneSince.reset();
	}
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		auto& seat = _seats[i];
		if (seat.state == SeatState::Away && (allGone || now - seat.awaySince > _settings.comeBackMicroseconds))
		{
			Log(spdlog::level::info, fmt::format("The player of slot {} did not come back: the god is defeated", i));
			CloseSeat(static_cast<uint8_t>(i));
		}
	}
	// A god who left or did not come back no longer holds the wait for the loads. At the end of the time to load, each
	// god whose player did not load leaves the game.
	if (_loadWait && now >= _loadWaitEndsAt)
	{
		EndLoadWait();
	}
	UpdateLoadWait();
	// A pause of the editor does not stay when no player with the editor claim is in the game to end it
	if (_roomClock.paused && !AnyEditorInGame())
	{
		_roomClock =
		    online::room_clock::State {.paused = false, .speed = _roomClock.speed, .steps = 0, .period = _roomClock.period};
		Log(spdlog::level::info, "No player with the editor claim is in the game: the game plays again");
		Broadcast(RoomClockFrame(game_socket::TimeAct::Play, {}));
	}
	const bool paused = Paused();
	if (paused != _pausedBefore)
	{
		Log(spdlog::level::info,
		    paused ? "No god's player is connected: the world waits" : "A god's player is connected: the world turns again");
		_pausedBefore = paused;
	}
}

std::set<ConnectionId> LockstepHost::GodConnections() const
{
	std::set<ConnectionId> connections;
	for (const auto& seat : _seats)
	{
		if (seat.state == SeatState::Taken && seat.connection.has_value())
		{
			connections.insert(*seat.connection);
		}
	}
	return connections;
}

void LockstepHost::QueryLands()
{
	_startStep = StartStep::Query;
	_awaited = GodConnections();
	Log(spdlog::level::info, fmt::format("The gods are ready: the server asks {} gods if they have the land", _awaited.size()));
	const auto& start = _settings.start;
	// The testbed has no land file, so the players need nothing to compare. The map for 32 gods is a file that the
	// players got from the lobby: they compare it as a land of the game.
	Broadcast(game_socket::StartQuery {.land = start.land, .testbed = start.testbed, .checksum = _settings.landChecksum});
}

void LockstepHost::StartReply(ConnectionId connection, const Peer& peer, const game_socket::StartReply& reply)
{
	// The server does not use a reply that comes after its step
	if (_startStep != StartStep::Query || !_awaited.contains(connection) || !peer.seat.has_value())
	{
		return;
	}
	_awaited.erase(connection);
	const auto seat = *peer.seat;
	switch (online::start_rules::Judge(_settings.landChecksum, reply))
	{
	case online::start_rules::Verdict::Same:
		break;
	case online::start_rules::Verdict::Missing:
		// The god cannot play the land: it is not ready, and the start stops for all
		Log(spdlog::level::info, fmt::format("The player of slot {} does not have the land: the start stops", seat));
		_seats[seat].ready = false;
		StopStart(game_socket::StartCancel {});
		return;
	case online::start_rules::Verdict::Different:
		// The god's land is not the server's: the start stops, and the player leaves the room
		Log(spdlog::level::info, fmt::format("The land of the player of slot {} is not the server's: the start stops", seat));
		StopStart(game_socket::StartCancel {});
		_seats[seat] = Seat {};
		Refuse(connection, "kicked");
		return;
	}
	if (_awaited.empty())
	{
		TransferCreatures();
	}
}

void LockstepHost::TransferCreatures()
{
	_startStep = StartStep::Transfer;
	_awaited = GodConnections();
	_startCreatures.clear();
	_startAlignments.clear();
	Log(spdlog::level::info, "Every god has the land: the gods send their creatures");
	Broadcast(game_socket::StartTransfer {});
}

void LockstepHost::StartCreature(ConnectionId connection, const Peer& peer, const game_socket::StartCreature& creature)
{
	if (_startStep != StartStep::Transfer || !_awaited.contains(connection) || !peer.seat.has_value())
	{
		return;
	}
	_awaited.erase(connection);
	// Each player gets the creature file and the alignment of each god at once. The server keeps them in memory for its own
	// world.
	Log(spdlog::level::info,
	    fmt::format("The god of slot {} sends a creature file of {} bytes and the alignment {}, symbol {}, picture {} bytes",
	                *peer.seat, creature.file.size(), creature.alignment,
	                creature.symbol.design.has_value() ? static_cast<int>(*creature.symbol.design) : -1,
	                creature.symbol.picture.size()));
	auto file = creature.file;
	// No computer brings a creature from a file that does not read, so the server sends no file in its place
	if (_settings.relaysCreature && !_settings.relaysCreature(file))
	{
		Log(spdlog::level::warn,
		    fmt::format("The creature file of slot {} does not read: the server sends no creature file for it", *peer.seat));
		file.clear();
	}
	_startCreatures[*peer.seat] = file;
	_startAlignments[*peer.seat] = creature.alignment;
	// The symbol of the god's player goes to each player as it came. The server's world has no view, so it keeps none.
	Broadcast(game_socket::StartCreature {
	    .slot = *peer.seat, .file = std::move(file), .alignment = creature.alignment, .symbol = creature.symbol});
	if (_awaited.empty())
	{
		StartGame();
	}
}

void LockstepHost::EditorMindFileFrom(ConnectionId connection, const Peer& peer, const game_socket::EditorMindFile& mind)
{
	if (!peer.joined || !_started)
	{
		Log(spdlog::level::warn,
		    fmt::format("Connection {} sends a mind file of the editor out of a game: the server does not take it",
		                connection));
		return;
	}
	// Only a player with the editor claim sends a mind file, as only that player sends the command that uses it
	if (!peer.editor)
	{
		++_refusedEditorCommands;
		Log(spdlog::level::warn,
		    fmt::format("The server refuses a mind file of {}: the join ticket has no editor claim", Who(peer)));
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(game_socket::k_NoEditorClaim), .commands = 1});
		return;
	}
	// No computer loads a mind from a file that does not read, so the server does not send such a file
	if (_settings.readsMindFile && !_settings.readsMindFile(mind.file))
	{
		++_refusedEditorValues;
		Log(spdlog::level::warn, fmt::format("The server refuses a mind file of {} bytes of {}: the file does not read",
		                                     mind.file.size(), Who(peer)));
		return;
	}
	const auto size = mind.file.size();
	const auto [added, hash] = _mindFiles.Add(mind.file);
	switch (added)
	{
	case editor::mind_loads::MindFileStore::Added::New:
		Log(spdlog::level::info,
		    fmt::format("The server keeps a mind file of the editor of {} bytes (hash {:016x}) of {} and sends it to every "
		                "player",
		                size, hash, Who(peer)));
		Broadcast(mind);
		break;
	case editor::mind_loads::MindFileStore::Added::Known:
		// Every player got the file when it came first, or when the player came back
		Log(spdlog::level::info, fmt::format("The server keeps the mind file {:016x} of {} from before", hash, Who(peer)));
		break;
	case editor::mind_loads::MindFileStore::Added::Refused:
		++_refusedEditorValues;
		Log(spdlog::level::warn, fmt::format("The server refuses a mind file of {}: it keeps the most files ({})", Who(peer),
		                                     editor::mind_loads::k_MostKeptFiles));
		break;
	}
}

void LockstepHost::EditorScriptFileFrom(ConnectionId connection, Peer& peer, const game_socket::EditorScriptFile& part)
{
	if (!peer.joined || !_started)
	{
		Log(spdlog::level::warn,
		    fmt::format("Connection {} sends a script file of the editor out of a game: the server does not take it",
		                connection));
		return;
	}
	// Only a player with the editor claim sends a script file, as only that player sends the command that uses it. The
	// first part of the file gives the line to the player.
	if (!peer.editor)
	{
		if (part.index == 0)
		{
			++_refusedEditorCommands;
			Log(spdlog::level::warn,
			    fmt::format("The server refuses a script file of {}: the join ticket has no editor claim", Who(peer)));
			SendTo(connection,
			       game_socket::CommandRefused {.reason = std::string(game_socket::k_NoEditorClaim), .commands = 1});
		}
		return;
	}
	using Step = editor::script_files::PartAssembly::Step;
	const auto step = peer.scriptParts.Add(part);
	if (step == Step::Bad)
	{
		++_refusedEditorValues;
		Log(spdlog::level::warn,
		    fmt::format("The server refuses a part of the script file {:016x} of {}: the part does not continue the file",
		                part.hash, Who(peer)));
		return;
	}
	if (step == Step::Waiting)
	{
		return;
	}
	auto file = peer.scriptParts.Take();
	// No computer loads a program that does not read, so the server does not send such a program
	if (file->kind == game_socket::EditorScriptFile::Kind::Program && _settings.readsScriptProgram &&
	    !_settings.readsScriptProgram(file->bytes))
	{
		++_refusedEditorValues;
		Log(spdlog::level::warn, fmt::format("The server refuses a script program of {} bytes of {}: the program does not read",
		                                     file->bytes.size(), Who(peer)));
		return;
	}
	const auto size = file->bytes.size();
	const auto kind = file->kind;
	const auto [added, hash] = _scriptFiles.Add(kind, std::move(file->bytes));
	switch (added)
	{
	case editor::script_files::FileStore::Added::New:
		Log(spdlog::level::info,
		    fmt::format("The server keeps a script file of the editor of {} bytes (hash {:016x}) of {} and sends it to every "
		                "player",
		                size, hash, Who(peer)));
		for (const auto& out : editor::script_files::SplitFile(kind, _scriptFiles.Find(kind, hash)))
		{
			Broadcast(out);
		}
		break;
	case editor::script_files::FileStore::Added::Known:
		// Every player got the file when it came first, or when the player came back
		Log(spdlog::level::info, fmt::format("The server keeps the script file {:016x} of {} from before", hash, Who(peer)));
		break;
	case editor::script_files::FileStore::Added::Refused:
		++_refusedEditorValues;
		Log(spdlog::level::warn, fmt::format("The server refuses a script file of {}: it keeps the most files ({})", Who(peer),
		                                     editor::script_files::k_MostKeptFiles));
		break;
	}
}

void LockstepHost::SendEditorScriptFiles(ConnectionId connection)
{
	for (const auto& file : _scriptFiles.Files())
	{
		for (const auto& part : editor::script_files::SplitFile(file.kind, file.bytes))
		{
			SendTo(connection, part);
		}
	}
}

void LockstepHost::SendEditorMindFiles(ConnectionId connection)
{
	for (const auto& [hash, file] : _mindFiles.Files())
	{
		SendTo(connection, game_socket::EditorMindFile {.file = file});
	}
}

bool LockstepHost::TakesWorldChange(ConnectionId connection, const Peer& peer, std::string_view what)
{
	if (!peer.joined || !_started)
	{
		Log(spdlog::level::warn,
		    fmt::format("Connection {} sends {} of the editor out of a game: the server does not take it", connection, what));
		return false;
	}
	// Only a player with the editor claim changes the world of the room
	if (!peer.editor)
	{
		++_refusedEditorCommands;
		Log(spdlog::level::warn,
		    fmt::format("The server refuses {} of {}: the join ticket has no editor claim", what, Who(peer)));
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(game_socket::k_NoEditorClaim), .commands = 1});
		return false;
	}
	if (_stoppedAfter.has_value())
	{
		RefuseWorldChange(connection, Who(peer), fmt::format("{}: the turns of the game stopped", what));
		return false;
	}
	return true;
}

void LockstepHost::RefuseWorldChange(ConnectionId connection, std::string_view by, std::string_view why)
{
	++_refusedEditorValues;
	Log(spdlog::level::warn, fmt::format("The server refuses a change of the world of {}: {}", by, why));
	if (_peers.contains(connection))
	{
		SendTo(connection, game_socket::CommandRefused {.reason = std::string(game_socket::k_WorldRefused), .commands = 1});
	}
}

void LockstepHost::EditorWorldFrom(ConnectionId connection, Peer& peer, const game_socket::EditorWorld& part)
{
	if (!TakesWorldChange(connection, peer, "a world file"))
	{
		peer.worldUpload.Clear();
		return;
	}
	switch (peer.worldUpload.Add(part))
	{
	case online::editor_world::Upload::Added::More:
		return;
	case online::editor_world::Upload::Added::Broken:
		RefuseWorldChange(connection, Who(peer),
		                  fmt::format("part {} of {} of a world file is not the next part", part.index, part.count));
		return;
	case online::editor_world::Upload::Added::Done:
		break;
	}
	// The testbed scenario keeps its state out of the world, so a world file would part the scenarios of the computers
	if (_settings.start.scenario.has_value())
	{
		RefuseWorldChange(connection, Who(peer), "a room that plays a testbed scenario loads no world file");
		return;
	}
	auto file = peer.worldUpload.Take();
	Log(spdlog::level::info, fmt::format("{} sends a world file of {} bytes: the world loads it before the next turn",
	                                     log_names::Capitalised(Who(peer)), file.size()));
	_worldChange = WorldChange {.kind = WorldChange::Kind::WorldFile,
	                            .file = std::move(file),
	                            .scenario = {},
	                            .land = {},
	                            .testbed = false,
	                            .godsRingMap = false,
	                            .opening = {},
	                            .by = peer.name,
	                            .seed = 0,
	                            .players = {}};
	_worldChangeFrom = connection;
}

void LockstepHost::EditorScenarioFrom(ConnectionId connection, const Peer& peer, const game_socket::EditorScenario& scenario)
{
	if (!TakesWorldChange(connection, peer, fmt::format("the testbed scenario {}", scenario.id)))
	{
		return;
	}
	if (_scenarioRefusal)
	{
		if (const auto refusal = _scenarioRefusal(scenario.id); refusal.has_value())
		{
			RefuseWorldChange(connection, Who(peer), fmt::format("the testbed scenario {}: {}", scenario.id, *refusal));
			return;
		}
	}
	Log(spdlog::level::info, fmt::format("{} runs the testbed scenario {}: the room starts again on it before the next turn",
	                                     log_names::Capitalised(Who(peer)), scenario.id));
	_worldChange = WorldChange {.kind = WorldChange::Kind::Scenario,
	                            .file = {},
	                            .scenario = scenario.id,
	                            .land = {},
	                            .testbed = true,
	                            .godsRingMap = false,
	                            .opening = {},
	                            .by = peer.name,
	                            .seed = _settings.start.seed,
	                            .players = {}};
	_worldChangeFrom = connection;
}

void LockstepHost::EditorLandFrom(ConnectionId connection, const Peer& peer, const game_socket::EditorLand& request)
{
	// The exit of the land generator asks for the land that the room played before the first generated land
	const auto land = request.landBefore && _landBefore.has_value() ? *_landBefore : request;
	const auto name = land.landBefore    ? std::string("the land from before the land generator")
	                  : land.testbed     ? std::string("the testbed")
	                  : land.godsRingMap ? std::string("the map for 32 gods")
	                                     : fmt::format("the land {}", land.land);
	if (!TakesWorldChange(connection, peer, name))
	{
		return;
	}
	if (land.landBefore)
	{
		RefuseWorldChange(connection, Who(peer), fmt::format("{}: the room played no land before the land generator", name));
		return;
	}
	const bool scriptLand = !land.testbed && !land.godsRingMap;
	const bool generated = scriptLand && land.land.starts_with(generated_land::k_PathPrefix);
	if (scriptLand && _landRefusal)
	{
		if (const auto refusal = _landRefusal(land.land); refusal.has_value())
		{
			RefuseWorldChange(connection, Who(peer), fmt::format("{}: {}", name, *refusal));
			return;
		}
	}
	Log(spdlog::level::info,
	    fmt::format("{} loads {}: the room starts again on it before the next turn", log_names::Capitalised(Who(peer)), name));
	// The new game on the land starts as the game of the room started. The testbed, the map for 32 gods and a generated
	// land have no opening.
	_worldChange = WorldChange {.kind = WorldChange::Kind::Land,
	                            .file = {},
	                            .scenario = {},
	                            .land = scriptLand ? land.land : std::string(),
	                            .testbed = land.testbed,
	                            .godsRingMap = land.godsRingMap,
	                            .opening = !scriptLand || generated ? std::string()
	                                       : request.landBefore     ? _openingBefore
	                                                                : _settings.start.opening,
	                            .by = peer.name,
	                            .seed = _settings.start.seed,
	                            .players = {}};
	_worldChangeFrom = connection;
}

void LockstepHost::ApplyWorldChange()
{
	if (!_worldChange.has_value())
	{
		return;
	}
	auto change = std::move(*_worldChange);
	_worldChange.reset();
	// The gods of the players of the room at the change, also of a player who is away
	change.players.clear();
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		if (_seats[i].state == SeatState::Taken || _seats[i].state == SeatState::Away)
		{
			change.players.push_back(SeatPlayer(i));
		}
	}
	if (!_changeWorld)
	{
		RefuseWorldChange(_worldChangeFrom, WhoIs(_worldChangeFrom), "the server has no world that can change");
		return;
	}
	const auto changed = _changeWorld(change);
	if (!changed.turn.has_value())
	{
		RefuseWorldChange(_worldChangeFrom, WhoIs(_worldChangeFrom), changed.refusal);
		return;
	}
	const auto before = _turnsDone;
	++_worldChanges;
	// The new world counts its own turns. The turns and the checksums of the old world are of no use: no player gets
	// them again.
	_turnsDone = *changed.turn;
	_history.clear();
	_checksums.clear();
	_early.clear();
	for (auto& seat : _seats)
	{
		seat.compares.differs = false;
		if ((seat.state == SeatState::Taken || seat.state == SeatState::Away) && !seat.connection.has_value())
		{
			seat.missedWorldChange = true;
		}
		seat.oldWorldChecksums = seat.state == SeatState::Taken && seat.connection.has_value();
	}
	for (auto& watcher : _watchers)
	{
		watcher.missedWorldChange = !watcher.connection.has_value();
	}
	if (change.kind == WorldChange::Kind::WorldFile)
	{
		_landBefore.reset();
		Log(spdlog::level::info,
		    fmt::format("After turn {}, the world of the server loaded the world file of {} ({} bytes): the world goes on "
		                "from turn {}, and every player gets it",
		                before, WhoIs(_worldChangeFrom), change.file.size(), _turnsDone));
		// Every player loads the server's new world, as a player whose world parted
		std::vector<ConnectionId> connections;
		for (const auto& [connection, peer] : _peers)
		{
			if (peer.joined)
			{
				connections.push_back(connection);
			}
		}
		for (const auto connection : connections)
		{
			SendWorld(connection);
		}
		return;
	}
	// The room starts again on the new start, as a room that the server started on it. Every computer loads the land of
	// the start before the first turn. The computers lay a scenario out on the testbed before that turn.
	auto start = _settings.start;
	start.scenario.reset();
	if (change.kind == WorldChange::Kind::Scenario)
	{
		start.scenario = change.scenario;
	}
	start.testbed = change.testbed;
	start.land = change.godsRingMap ? gods_ring_map_file::WireName() : change.land;
	start.opening = change.opening;
	start.godsRingMap = change.godsRingMap;
	// A client that did not get the map for 32 gods from the lobby makes its file, and checks it against the server's
	start.mapSha256 = change.godsRingMap ? changed.mapSha256 : std::string();
	// Each client makes a generated land itself, and checks it against the hash of the server's land
	start.landHash = changed.landHash;
	if (change.kind == WorldChange::Kind::Land)
	{
		KeepLandBefore(change.land);
	}
	else
	{
		_landBefore.reset();
	}
	// The snapshots keep the start of the command line, so that a server that continues the game can check it
	if (change.kind == WorldChange::Kind::Land && !_firstStart.has_value())
	{
		_firstStart = _settings.start;
	}
	_settings.start = start;
	const auto frame = StartRoomAgain(start);
	if (change.kind == WorldChange::Kind::Scenario)
	{
		_scenarioStart = frame;
		_landStart.reset();
		Log(spdlog::level::info,
		    fmt::format("After turn {}, {} started the room again on the testbed scenario {}: the game starts again at turn {}",
		                before, WhoIs(_worldChangeFrom), change.scenario, _turnsDone));
		return;
	}
	_landStart = frame;
	_scenarioStart.reset();
	// The test tools find the words "started the room again on the land"
	Log(spdlog::level::info,
	    fmt::format("After turn {}, {} started the room again on the land {}: the game starts again at turn {}", before,
	                WhoIs(_worldChangeFrom),
	                change.testbed       ? std::string("of the testbed")
	                : change.godsRingMap ? std::string("for 32 gods")
	                                     : change.land,
	                _turnsDone));
}

void LockstepHost::KeepLandBefore(std::string_view next)
{
	if (!next.starts_with(generated_land::k_PathPrefix))
	{
		_landBefore.reset();
		return;
	}
	// The room keeps the land from before the first generated land. The next generated lands keep it too.
	const auto& now = _settings.start;
	if (_landBefore.has_value() || now.land.starts_with(generated_land::k_PathPrefix))
	{
		return;
	}
	// A room on a testbed scenario goes back to the testbed with no scenario
	const bool testbed = now.testbed || now.scenario.has_value();
	game_socket::EditorLand before {
	    .land = testbed || now.godsRingMap ? std::string() : now.land,
	    .testbed = testbed,
	    .godsRingMap = now.godsRingMap && !testbed,
	};
	if (game_socket::NamesOneLand(before))
	{
		_landBefore = std::move(before);
		_openingBefore = now.opening;
	}
}

game_socket::Start LockstepHost::StartRoomAgain(game_socket::Start start)
{
	JoinNewLand();
	start.turn = _turnsDone;
	start.gods = Gods();
	Broadcast(start);
	return start;
}

void LockstepHost::JoinNewLand()
{
	// The first turn gives each god with a player its hands again, and brings the god of the observers and each observer.
	// A player who is away keeps a god too: the player comes back into the new game later.
	_joining.clear();
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		if (_seats[i].state == SeatState::Taken || _seats[i].state == SeatState::Away)
		{
			_joining.push_back(static_cast<uint8_t>(i));
		}
	}
	_observersIn = false;
	for (const auto& watcher : _watchers)
	{
		if (watcher.number != 0 && std::ranges::none_of(_observerArrivals, [&watcher](const auto& arrival) {
			    return arrival.first == watcher.number;
		    }))
		{
			_observerArrivals.emplace_back(watcher.number, watcher.name);
		}
	}
}

void LockstepHost::RestoreEditorFiles(std::vector<snapshots::EditorFile> files)
{
	size_t minds = 0;
	size_t scripts = 0;
	size_t refused = 0;
	for (auto& file : files)
	{
		bool kept = false;
		if (file.kind == snapshots::EditorFileKind::Mind)
		{
			kept = _mindFiles.Add(std::move(file.bytes)).first != editor::mind_loads::MindFileStore::Added::Refused;
			minds += kept ? 1 : 0;
		}
		else
		{
			const auto kind = static_cast<editor::script_files::Kind>(static_cast<uint8_t>(file.kind) - 1);
			kept = _scriptFiles.Add(kind, std::move(file.bytes)).first != editor::script_files::FileStore::Added::Refused;
			scripts += kept ? 1 : 0;
		}
		refused += kept ? 0 : 1;
	}
	if (minds + scripts + refused > 0)
	{
		Log(refused == 0 ? spdlog::level::info : spdlog::level::warn,
		    fmt::format("The server keeps the files of the editor of the snapshot again: {} mind files, {} script files, {} "
		                "refused",
		                minds, scripts, refused));
	}
}

void LockstepHost::StartGame()
{
	_startStep = StartStep::None;
	_awaited.clear();
	_started = true;
	auto start = _settings.start;
	start.turn = _turnsDone;
	// Every computer names the god of a slot by the name of its player
	start.names.clear();
	for (const auto& seat : _seats)
	{
		start.names.push_back(seat.state == SeatState::Taken ? seat.name : std::string());
	}
	// A player who joins later, such as an observer, gets the same names
	_settings.start.names = start.names;
	start.gods = Gods();
	const auto gods = std::ranges::count(_seats, SeatState::Taken, &Seat::state);
	Log(spdlog::level::info, fmt::format("The network game starts with {} gods", gods));
	// The first turn names the humans of the game on every computer: each gets its player and its hands, and the slots
	// with no human fill
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		if (_seats[i].state == SeatState::Taken)
		{
			_joining.push_back(static_cast<uint8_t>(i));
		}
	}
	Broadcast(start);
	// Each player gets the clock of the room, so that the editor of a player with the editor claim can change it
	Broadcast(RoomClockFrame(game_socket::TimeAct::Play, {}));
	// The turns of a lobby game wait until each god's player loaded the world (deviation 254)
	if (_settings.lobby.has_value() && !AllComputerGods())
	{
		_loadWait = true;
		// The time to load counts from the time when the room was made. A start after that time gets the whole time from
		// the start, so that the players can load.
		const auto now = _clock();
		const auto fromCreation = _createdAt + _settings.loadWindowMicroseconds;
		_loadWaitEndsAt = now < fromCreation ? fromCreation : now + _settings.loadWindowMicroseconds;
		UpdateLoadWait();
	}
}

std::vector<uint8_t> LockstepHost::LoadingSeats() const
{
	std::vector<uint8_t> loading;
	if (!_loadWait)
	{
		return loading;
	}
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		const auto& seat = _seats[i];
		if ((seat.state == SeatState::Taken || seat.state == SeatState::Away) && !seat.loaded)
		{
			loading.push_back(static_cast<uint8_t>(i));
		}
	}
	return loading;
}

uint32_t LockstepHost::LoadSecondsLeft() const
{
	if (!_loadWait)
	{
		return 0;
	}
	const auto left = std::max<int64_t>(_loadWaitEndsAt - _clock(), 0);
	return static_cast<uint32_t>((left + 999'999) / 1'000'000);
}

void LockstepHost::UpdateLoadWait()
{
	if (!_loadWait)
	{
		return;
	}
	std::vector<std::string> names;
	for (const auto seat : LoadingSeats())
	{
		names.push_back(_seats[seat].name);
	}
	if (names.empty())
	{
		_loadWait = false;
		Log(spdlog::level::info, "Each god's player loaded the world: the turns of the game start");
	}
	else if (names != _loadingSent)
	{
		Log(spdlog::level::info, fmt::format("The turns wait for {} players to load the world", names.size()));
	}
	if (names != _loadingSent || names.empty())
	{
		_loadingSent = names;
		Broadcast(game_socket::LoadWait {.loading = std::move(names), .secondsLeft = LoadSecondsLeft()});
	}
}

void LockstepHost::EndLoadWait()
{
	for (const auto seat : LoadingSeats())
	{
		Log(spdlog::level::info,
		    fmt::format("The player of slot {} did not load the world in time: the god leaves the game", seat));
		const auto connection = _seats[seat].connection;
		if (const auto peer = connection.has_value() ? _peers.find(*connection) : _peers.end(); peer != _peers.end())
		{
			peer->second.seat.reset();
		}
		CloseSeat(seat);
		if (connection.has_value())
		{
			Refuse(*connection, "load");
		}
	}
	UpdateLoadWait();
}

std::vector<game_socket::God> LockstepHost::Gods() const
{
	std::vector<game_socket::God> gods;
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		if (_seats[i].state == SeatState::Taken || _seats[i].state == SeatState::Away)
		{
			gods.push_back({.slot = static_cast<uint8_t>(i),
			                .name = _seats[i].name,
			                .account = lobby_status::AccountId(_seats[i].account),
			                .editor = _seats[i].editor});
		}
	}
	return gods;
}

void LockstepHost::SetBans(std::set<int64_t> accounts)
{
	_bans = std::move(accounts);
	if (_started)
	{
		RemoveBannedFromGame();
		return;
	}
	const auto banned = lobby_bans::BannedSeats(_seats, _bans);
	for (const auto seat : banned)
	{
		// The server takes the banned god out of the room, as the host kicks a player that it bans
		Log(spdlog::level::info, fmt::format("The lobby banned the player of slot {}: the player leaves the room", seat));
		const auto connection = _seats[seat].connection;
		_seats[seat] = Seat {};
		if (connection.has_value())
		{
			Refuse(*connection, "kicked");
		}
	}
	// A god who leaves during the start stops the start
	if (!banned.empty() && Starting())
	{
		StopStart(game_socket::StartStop {});
	}
}

void LockstepHost::SetEditors(std::span<const int64_t> accounts)
{
	FollowRoomRight(RoomRight::Editor, accounts);
}

void LockstepHost::SetDebuggers(std::span<const int64_t> accounts)
{
	FollowRoomRight(RoomRight::Debugger, accounts);
}

void LockstepHost::FollowRoomRight(RoomRight right, std::span<const int64_t> accounts)
{
	const bool editorRight = right == RoomRight::Editor;
	const auto follow = [this, accounts, editorRight](std::string_view account, std::string_view name, bool& value,
	                                                  bool& changed, std::optional<ConnectionId> connection) {
		const auto id = lobby_status::AccountId(account);
		if (!id.has_value())
		{
			return;
		}
		const bool granted = std::ranges::find(accounts, *id) != accounts.end();
		if (granted == value)
		{
			return;
		}
		value = granted;
		changed = true;
		// The test tools find the words "the editor right of" and "the debugger right of"
		Log(spdlog::level::info,
		    fmt::format("The lobby {} the {} right of {}: the server {} the {} of this player", granted ? "gave" : "removed",
		                editorRight ? "editor" : "debugger", name, granted ? "takes" : "refuses",
		                editorRight ? "edits and the debug cheats" : "acts of the debug windows"));
		if (!connection.has_value())
		{
			return;
		}
		if (const auto peer = _peers.find(*connection); peer != _peers.end())
		{
			(editorRight ? peer->second.editor : peer->second.debugger) = granted;
		}
		if (editorRight)
		{
			SendTo(*connection, game_socket::EditorRight {.editor = granted});
		}
		else
		{
			SendTo(*connection, game_socket::DebuggerRight {.debugger = granted});
		}
	};
	for (auto& seat : _seats)
	{
		if (seat.state == SeatState::Taken || seat.state == SeatState::Away)
		{
			follow(seat.account, seat.name, editorRight ? seat.editor : seat.debugger,
			       editorRight ? seat.editorChanged : seat.debuggerChanged, seat.connection);
		}
	}
	for (auto& watcher : _watchers)
	{
		follow(watcher.account, watcher.name, editorRight ? watcher.editor : watcher.debugger,
		       editorRight ? watcher.editorChanged : watcher.debuggerChanged, watcher.connection);
	}
}

void LockstepHost::RemoveBannedFromGame()
{
	// The lobby's host kicked or banned a player after the start: the server closes the player's socket at once with
	// "kicked", and the god leaves the game as a player who leaves. The closed seat takes no resume and no join.
	for (const auto seat : lobby_bans::BannedSeats(_seats, _bans))
	{
		Log(spdlog::level::info,
		    fmt::format("The lobby removed the player of slot {} from the game: the god leaves the game", seat));
		const auto connection = _seats[seat].connection;
		if (const auto peer = connection.has_value() ? _peers.find(*connection) : _peers.end(); peer != _peers.end())
		{
			peer->second.seat.reset();
		}
		CloseSeat(seat);
		if (connection.has_value())
		{
			Refuse(*connection, "kicked");
		}
	}
	// An observer of a removed account leaves the game too
	std::vector<ConnectionId> observers;
	for (const auto& [connection, peer] : _peers)
	{
		if (peer.joined && peer.role == game_socket::Role::Observer && !peer.account.empty() &&
		    lobby_bans::IsBanned(peer.account, _bans))
		{
			observers.push_back(connection);
		}
	}
	for (const auto connection : observers)
	{
		Log(spdlog::level::info, fmt::format("The lobby removed the observer of connection {} from the game", connection));
		Refuse(connection, "kicked");
	}
	// The away session of an observer of a removed account ends, so that the observer cannot come back with it
	std::vector<std::pair<std::string, uint8_t>> gone;
	std::erase_if(_watchers, [this, &gone](const Watcher& watcher) {
		const bool ends =
		    !watcher.connection.has_value() && !watcher.account.empty() && lobby_bans::IsBanned(watcher.account, _bans);
		if (ends)
		{
			gone.emplace_back(watcher.name, watcher.number);
		}
		return ends;
	});
	for (const auto& [name, number] : gone)
	{
		Log(spdlog::level::info, fmt::format("The lobby removed the away observer {} from the game: its session ends", number));
		ObserverGone(number);
		ObserverLeft(name);
	}
}

void LockstepHost::StopStart(const game_socket::Frame& why)
{
	_startStep = StartStep::None;
	_awaited.clear();
	_startCreatures.clear();
	_startAlignments.clear();
	Broadcast(why);
}

void LockstepHost::Send(const player_commands::Action& /*action*/) {}

std::span<const uint8_t> LockstepHost::StartCreatureFile(PlayerNames god) const
{
	const auto seat = PlayerSeat(god);
	const auto file = seat.has_value() ? _startCreatures.find(*seat) : _startCreatures.end();
	return file != _startCreatures.end() ? std::span<const uint8_t>(file->second) : std::span<const uint8_t> {};
}

std::optional<float> LockstepHost::StartAlignment(PlayerNames god) const
{
	const auto seat = PlayerSeat(god);
	const auto alignment = seat.has_value() ? _startAlignments.find(*seat) : _startAlignments.end();
	return alignment != _startAlignments.end() ? std::optional<float>(alignment->second) : std::nullopt;
}

bool LockstepHost::AnyGodConnected() const
{
	return std::ranges::any_of(_seats, [](const Seat& seat) { return seat.state == SeatState::Taken; });
}

bool LockstepHost::Paused() const
{
	return _started && !AllComputerGods() && !AnyGodConnected();
}

void LockstepHost::StopTurns()
{
	// The first request stops the turns. The turns closed before it are the last turns of the game.
	if (!_started || _stoppedAfter.has_value() || _turnsDone == 0)
	{
		return;
	}
	_stoppedAfter = _turnsDone - 1;
	// The world gives each turn the number after the number of its commands, as the checksums and the records do. The
	// log uses the number of the world, so that it names the same turn as the line of the decision.
	Log(spdlog::level::info, fmt::format("The game is decided: the turns of the game stop after turn {}", *_stoppedAfter + 1));
	Broadcast(game_socket::GameStop {.turn = *_stoppedAfter});
}

void LockstepHost::ShutSlots()
{
	// The lobby shuts its computer slots and its closed slots to the players. The start tells every computer the closed
	// slots, so that no computer god takes them.
	for (size_t slot = 0; slot < _seats.size() && slot < _settings.slotKinds.size(); ++slot)
	{
		if (_seats[slot].state != SeatState::Open)
		{
			continue;
		}
		switch (_settings.slotKinds[slot])
		{
		case lobby_api::SlotKind::Open:
			break;
		case lobby_api::SlotKind::Computer:
		case lobby_api::SlotKind::ComputerRandom:
			_seats[slot].state = SeatState::Computer;
			break;
		case lobby_api::SlotKind::Closed:
			_seats[slot].state = SeatState::Closed;
			break;
		}
	}
	if (!_settings.slotKinds.empty())
	{
		_settings.start.closedSlots = lobby_game::ClosedSlotsOf(_settings.slotKinds);
		_settings.start.randomAlignmentSlots = lobby_game::RandomAlignmentSlotsOf(_settings.slotKinds);
	}
}

void LockstepHost::ShutSlotsOfTicket(const join_ticket::Claims& claims)
{
	// A server with no member list of the lobby gets the kinds of the slots from the first ticket of the lobby's game
	// that gives them, before its start. The kinds of the server's own command line come first.
	if (_settings.lobby.has_value() || claims.lobby.empty() || claims.slotKinds.empty() || !_settings.slotKinds.empty() ||
	    _started || _startStep != StartStep::None)
	{
		return;
	}
	_settings.slotKinds = claims.slotKinds;
	ShutSlots();
	std::vector<std::string_view> names;
	std::ranges::transform(_settings.slotKinds, std::back_inserter(names), lobby_api::SlotKindName);
	Log(spdlog::level::info,
	    fmt::format("The game of the lobby {} gives the kinds of the slots: {}", claims.lobby, fmt::join(names, ",")));
}

void LockstepHost::WaitForGodsOfTicket(const join_ticket::Claims& claims)
{
	// A server with no member list of the lobby gets the gods of the lobby's game from the tickets. The room then waits
	// for each of these gods, so that a god alone does not start a game of two.
	if (_settings.lobby.has_value() || claims.lobby.empty() || claims.gods == 0)
	{
		return;
	}
	const auto gods = game_lifetime::GodsToWaitFor(claims.gods, _settings.minGods, false);
	if (gods == _godsToWaitFor)
	{
		return;
	}
	_godsToWaitFor = gods;
	Log(spdlog::level::info,
	    fmt::format("The game of the lobby {} has {} gods: the room starts when each of them is ready", claims.lobby, gods));
}

void LockstepHost::EndJoinWindow()
{
	if (!_settings.lobby.has_value() || _godsToWaitFor == _settings.minGods)
	{
		return;
	}
	_godsToWaitFor = _settings.minGods;
	Log(spdlog::level::info,
	    fmt::format("The time to join ended with {} gods in the room: the room starts with {} gods at least", GodsInRoom(),
	                _settings.minGods));
}

size_t LockstepHost::GodsInRoom() const
{
	return static_cast<size_t>(std::ranges::count(_seats, SeatState::Taken, &Seat::state));
}

bool LockstepHost::GameOver() const
{
	if (AllComputerGods())
	{
		// A room with no human god is over when the observers that joined all left. An observer that lost its socket can
		// come back for a time, so the room stays open until it is back or its session ends.
		return _started && _observerSeen && Observers() == 0 && _watchers.empty();
	}
	// After the turns stop, the defeat of a god that left comes at no turn
	return _started && (_leaving.empty() || _stoppedAfter.has_value()) && std::ranges::none_of(_seats, [](const Seat& seat) {
		       return seat.state == SeatState::Taken || seat.state == SeatState::Away;
	       });
}

bool LockstepHost::HasTurn(uint32_t turn) const
{
	// A restored game first turns the turns that the server sent before its restart
	if (_replayed.contains(turn))
	{
		return true;
	}
	// While the editor paused the clock of the room, only the turns of its steps come
	if (!online::room_clock::SendsTurn(_roomClock))
	{
		return false;
	}
	// The defeat of a god that left still comes at a turn, so a world with a god leaving turns once more. No turn comes
	// after the turns of the game stop.
	if (AllComputerGods())
	{
		return _started && _observersJoined && !_stoppedAfter.has_value();
	}
	// The turns of a lobby game wait for the loads of the gods' players. A god who leaves in this time leaves in the
	// first turn after the wait.
	if (_loadWait)
	{
		return false;
	}
	return _started && !_stoppedAfter.has_value() && (AnyGodConnected() || !_leaving.empty());
}

std::vector<player_commands::Command> LockstepHost::TakeTurn(uint32_t turn)
{
	if (_replayed.contains(turn))
	{
		return TakeReplayedTurn(turn);
	}
	_roomClock = online::room_clock::TurnSent(_roomClock);
	turn_codec::TurnBundle bundle {.turn = turn, .blocks = {}};
	for (const auto seat : _joining)
	{
		bundle.blocks.push_back(turn_codec::StampedBlock {
		    .sender = SeatPlayer(seat), .sequence = 0, .actions = {player_commands::PlayerJoined {}}});
	}
	_joining.clear();
	for (const auto seat : _leaving)
	{
		bundle.blocks.push_back(
		    turn_codec::StampedBlock {.sender = SeatPlayer(seat), .sequence = 0, .actions = {player_commands::PlayerLeft {}}});
	}
	_leaving.clear();
	// The god of the observers comes into the game with its first observer, and goes when its last observer left. Each
	// observer that came or left goes in the turn between them.
	AddObserverBlocks(bundle, turn);
	// The joins and the leaves of the gods and of the observers always go in the turn
	const auto fixedBlocks = bundle.blocks.size();
	for (auto& pending : _pending)
	{
		// The turn holds the block even when the turn is too large and drops its commands. The client never sends it again.
		if (pending.observer != 0)
		{
			if (const auto blocks = _observerBlocks.find(pending.observer); blocks != _observerBlocks.end())
			{
				blocks->second.lastBlockInTurn = pending.block.sequence;
			}
		}
		else if (auto& seat = _seats[pending.seat]; pending.session == seat.sessionNumber)
		{
			seat.lastBlockInTurn = pending.block.sequence;
		}
		if (!pending.block.actions.empty())
		{
			bundle.blocks.push_back(std::move(pending.block));
		}
	}
	_pending.clear();
	_pendingBytes.clear();
	_pendingObserverBytes.clear();
	auto bytes = turn_codec::Encode(bundle);
	// A turn larger than a frame drops the commands of the god with the most bytes in the turn, until the turn fits. The
	// commands of the other gods stay in the turn. The turn itself always goes.
	while (bytes.empty())
	{
		const auto heaviest = HeaviestSender(std::span(bundle.blocks).subspan(fixedBlocks));
		if (!heaviest.has_value())
		{
			Log(spdlog::level::err, fmt::format("The commands of turn {} do not fit in a frame", turn));
			bundle.blocks.resize(fixedBlocks);
			bytes = turn_codec::Encode(bundle);
			break;
		}
		Log(spdlog::level::err, fmt::format("The commands of turn {} do not fit in a frame: the server drops the commands "
		                                    "of slot {}",
		                                    turn, PlayerSeat(*heaviest).value_or(0)));
		const auto from = bundle.blocks.begin() + static_cast<std::ptrdiff_t>(fixedBlocks);
		bundle.blocks.erase(
		    std::remove_if(from, bundle.blocks.end(),
		                   [&heaviest](const turn_codec::StampedBlock& block) { return block.sender == *heaviest; }),
		    bundle.blocks.end());
		bytes = turn_codec::Encode(bundle);
	}
	// The journal keeps the turn before any client gets it, so that a restart of the server can send it again
	if (_turnJournal)
	{
		_turnJournal(turn, bytes, BlocksInTurns());
	}
	BroadcastBinary(bytes);
	_history[turn] = std::move(bytes);
	ForgetOldTurns(turn);
	_turnsDone = turn + 1;

	std::vector<player_commands::Command> commands;
	for (auto& block : bundle.blocks)
	{
		for (auto& action : block.actions)
		{
			commands.push_back(
			    player_commands::Command {.player = block.sender, .action = std::move(action), .observer = block.observer});
		}
	}
	return commands;
}

void LockstepHost::TurnsStartAgain(uint32_t after, uint32_t turn)
{
	++_turnRestarts;
	Log(spdlog::level::info,
	    fmt::format("Before turn {}, the world of the server loaded a land: the turns start again at turn {}", after, turn));
	// The new land counts its own turns. No player gets the turns and the checksums of the old land again.
	_turnsDone = turn;
	_history.clear();
	_checksums.clear();
	_early.clear();
	// The scenario keeps its state out of the world. A player who was away cannot play it again to the new land.
	_scenarioStart.reset();
	for (auto& seat : _seats)
	{
		seat.compares.differs = false;
		if ((seat.state == SeatState::Taken || seat.state == SeatState::Away) && !seat.connection.has_value())
		{
			seat.missedWorldChange = true;
		}
		// The checksums that the client sends before its own land loads are of the old land
		seat.oldWorldChecksums = seat.state == SeatState::Taken && seat.connection.has_value();
	}
	for (auto& watcher : _watchers)
	{
		watcher.missedWorldChange = !watcher.connection.has_value();
	}
	// The new land has no player of a human yet. Its first turn names the humans again, as the first turn of the game
	// did, so that each god gets its hands and the slots with no human fill.
	JoinNewLand();
	// The frame goes before the first turn of the new land, so each client knows the turns that come after it
	Broadcast(game_socket::TurnsAgain {.after = after, .turn = turn});
}

std::vector<player_commands::Command> LockstepHost::TakeReplayedTurn(uint32_t turn)
{
	auto bytes = std::move(_replayed.at(turn));
	_replayed.erase(turn);
	std::vector<player_commands::Command> commands;
	auto decoded = turn_codec::Decode(bytes);
	auto* bundle = decoded.frame.has_value() ? std::get_if<turn_codec::TurnBundle>(&*decoded.frame) : nullptr;
	if (bundle == nullptr || bundle->turn != turn)
	{
		Log(spdlog::level::err, fmt::format("The replayed turn {} does not read", turn));
	}
	else
	{
		for (auto& block : bundle->blocks)
		{
			// The replayed turn already has the joins and the leaves that waited in the room of the snapshot
			const auto seat = PlayerSeat(block.sender);
			for (auto& action : block.actions)
			{
				if (seat.has_value() && std::holds_alternative<player_commands::PlayerLeft>(action))
				{
					std::erase(_leaving, *seat);
				}
				if (seat.has_value() && std::holds_alternative<player_commands::PlayerJoined>(action))
				{
					std::erase(_joining, *seat);
				}
				if (std::holds_alternative<player_commands::ObserversJoined>(action))
				{
					_observersIn = true;
				}
				if (std::holds_alternative<player_commands::ObserversLeft>(action))
				{
					_observersIn = false;
				}
				// The replayed turn already told of the observers that came and left in the room of the snapshot
				if (std::holds_alternative<player_commands::ObserverIn>(action))
				{
					std::erase_if(_observerArrivals, [&block](const auto& arrival) { return arrival.first == block.observer; });
				}
				if (std::holds_alternative<player_commands::ObserverOut>(action))
				{
					std::erase(_observerDepartures, block.observer);
					_observerBlocks.erase(block.observer);
				}
				commands.push_back(
				    player_commands::Command {.player = block.sender, .action = std::move(action), .observer = block.observer});
			}
		}
	}
	_history[turn] = std::move(bytes);
	ForgetOldTurns(turn);
	_turnsDone = turn + 1;
	if (_replayed.empty())
	{
		Log(spdlog::level::info,
		    fmt::format("The server did again the turns that it sent before its restart, to turn {}", _turnsDone));
	}
	return commands;
}

snapshots::Room LockstepHost::RoomRecord() const
{
	snapshots::Room room {.start = game_socket::ToJson(_settings.start),
	                      .seats = {},
	                      .watchers = {},
	                      .stoppedAfter = _stoppedAfter,
	                      .leaving = _leaving,
	                      .joining = _joining,
	                      .watcherNames = {},
	                      .observersIn = _observersIn};
	for (const auto& seat : _seats)
	{
		room.seats.push_back({.state = static_cast<uint8_t>(seat.state),
		                      .session = seat.sessionHash,
		                      .account = seat.account,
		                      .name = seat.name,
		                      .editor = seat.editor,
		                      .debugger = seat.debugger});
	}
	for (const auto& watcher : _watchers)
	{
		if (watcher.sessionHash.has_value())
		{
			room.watchers.push_back(*watcher.sessionHash);
			room.watcherNames.push_back(watcher.name);
			room.watcherNumbers.push_back(watcher.number);
			room.watcherEditors.push_back(watcher.editor);
			room.watcherDebuggers.push_back(watcher.debugger);
			room.watcherAccounts.push_back(watcher.account);
		}
	}
	for (const auto& [number, name] : _observerArrivals)
	{
		room.arrivingNumbers.push_back(number);
		room.arrivingNames.push_back(name);
	}
	room.departingNumbers = _observerDepartures;
	room.clock = _roomClock;
	if (_firstStart.has_value())
	{
		room.firstStart = game_socket::ToJson(*_firstStart);
	}
	if (_landBefore.has_value())
	{
		room.landBefore = game_socket::ToJson(*_landBefore);
		room.openingBefore = _openingBefore;
	}
	return room;
}

std::vector<snapshots::EditorFile> LockstepHost::EditorFilesAfter(EditorFileCounts counts) const
{
	std::vector<snapshots::EditorFile> files;
	const auto& minds = _mindFiles.Files();
	for (size_t i = std::min(counts.minds, minds.size()); i < minds.size(); ++i)
	{
		files.push_back({.kind = snapshots::EditorFileKind::Mind, .bytes = minds[i].second});
	}
	const auto& scripts = _scriptFiles.Files();
	for (size_t i = std::min(counts.scripts, scripts.size()); i < scripts.size(); ++i)
	{
		// The kinds of the script files come after the mind file in the same order
		files.push_back({.kind = static_cast<snapshots::EditorFileKind>(static_cast<uint8_t>(scripts[i].kind) + 1),
		                 .bytes = scripts[i].bytes});
	}
	return files;
}

snapshots::BlockSequences LockstepHost::BlocksInTurns() const
{
	snapshots::BlockSequences blocks;
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		if (_seats[i].lastBlockInTurn.has_value())
		{
			blocks.emplace(static_cast<uint8_t>(i), *_seats[i].lastBlockInTurn);
		}
	}
	for (const auto& [number, observer] : _observerBlocks)
	{
		if (observer.lastBlockInTurn.has_value())
		{
			blocks.emplace(static_cast<uint8_t>(snapshots::k_ObserverBlocksKey + number), *observer.lastBlockInTurn);
		}
	}
	return blocks;
}

void LockstepHost::Restore(const snapshots::Room& room, uint32_t turnsDone, std::map<uint32_t, std::vector<uint8_t>> replayed,
                           const snapshots::BlockSequences& blocks, std::vector<snapshots::EditorFile> editorFiles)
{
	const auto now = _clock();
	_started = true;
	_restored = true;
	_startStep = StartStep::None;
	_awaited.clear();
	_turnsDone = turnsDone;
	_stoppedAfter = room.stoppedAfter;
	_leaving = room.leaving;
	_joining = room.joining;
	_observersIn = room.observersIn;
	// An editor pause and the speed of the room continue. The players get the clock when they come back.
	_roomClock = room.clock;
	RestoreEditorFiles(std::move(editorFiles));
	// No player is connected yet: each god with a player waits for the player to come back
	for (size_t i = 0; i < _seats.size() && i < room.seats.size(); ++i)
	{
		const auto& saved = room.seats[i];
		auto state = static_cast<SeatState>(saved.state);
		if (state == SeatState::Taken)
		{
			state = SeatState::Away;
		}
		_seats[i] = Seat {.state = state,
		                  .connection = std::nullopt,
		                  .session = {},
		                  .sessionHash = saved.session,
		                  .account = saved.account,
		                  .name = saved.name,
		                  .ready = true,
		                  .awaySince = now,
		                  .compares = {},
		                  .resumes = 0,
		                  .commands = {},
		                  .sessionNumber = ++_sessions,
		                  .lastBlock = std::nullopt,
		                  .lastBlockInTurn = std::nullopt,
		                  .blocksAgain = 0,
		                  .refusedBlocks = 0,
		                  .editor = saved.editor,
		                  .debugger = saved.debugger};
		// The server takes only the blocks after the last block that the sent turns hold
		if (const auto last = blocks.find(static_cast<uint8_t>(i)); last != blocks.end())
		{
			_seats[i].lastBlock = last->second;
			_seats[i].lastBlockInTurn = last->second;
		}
	}
	_watchers.clear();
	_observerBlocks.clear();
	_observerArrivals.clear();
	_observerDepartures = room.departingNumbers;
	for (const auto number : room.departingNumbers)
	{
		_observerBlocks.emplace(number, ObserverBlocks {});
	}
	for (size_t i = 0; i < room.arrivingNumbers.size(); ++i)
	{
		_observerBlocks.emplace(room.arrivingNumbers[i], ObserverBlocks {});
		_observerArrivals.emplace_back(room.arrivingNumbers[i],
		                               i < room.arrivingNames.size() ? room.arrivingNames[i] : std::string());
	}
	// The players and the observers come back with the secrets of their sessions, which the server checks against the
	// hashes
	for (size_t i = 0; i < room.watchers.size(); ++i)
	{
		auto name = i < room.watcherNames.size() ? room.watcherNames[i] : std::string();
		const auto saved = i < room.watcherNumbers.size() ? room.watcherNumbers[i] : uint8_t {0};
		uint8_t number = 0;
		if (saved != 0 && saved <= turn_codec::k_MostObserverNumber && !_observerBlocks.contains(saved))
		{
			number = saved;
			_observerBlocks.emplace(number, ObserverBlocks {});
		}
		else
		{
			// An observer of a file of format 4 or older has no number: it gets one, and the next turn tells the worlds
			number = ObserverCame(name);
		}
		_watchers.push_back(Watcher {.session = {},
		                             .sessionHash = room.watchers[i],
		                             .connection = std::nullopt,
		                             .awaySince = now,
		                             .resumes = 0,
		                             .name = std::move(name),
		                             .account = i < room.watcherAccounts.size() ? room.watcherAccounts[i] : std::string(),
		                             .number = number,
		                             .editor = i < room.watcherEditors.size() && room.watcherEditors[i],
		                             .debugger = i < room.watcherDebuggers.size() && room.watcherDebuggers[i]});
	}
	// The server takes only the blocks of each observer after the last block that the sent turns hold
	for (const auto& [key, sequence] : blocks)
	{
		if (key <= snapshots::k_ObserverBlocksKey)
		{
			continue;
		}
		if (const auto found = _observerBlocks.find(static_cast<uint8_t>(key - snapshots::k_ObserverBlocksKey));
		    found != _observerBlocks.end())
		{
			found->second.lastBlock = sequence;
			found->second.lastBlockInTurn = sequence;
		}
	}
	// A room with no human god turned before the restart, so it turns again when an observer comes back
	_observersJoined = true;
	_observerSeen = true;
	RestoreLandChange(room);
	std::erase_if(replayed, [turnsDone](const auto& entry) { return entry.first < turnsDone; });
	_replayed = std::move(replayed);
	Log(spdlog::level::info, fmt::format("The game continues from the snapshot of turn {}, with {} sent turns to do again",
	                                     turnsDone, _replayed.size()));
}

void LockstepHost::RestoreLandChange(const snapshots::Room& room)
{
	_firstStart.reset();
	_landStart.reset();
	_landBefore.reset();
	_openingBefore.clear();
	// The exit of the land generator still has the land from before it
	if (!room.landBefore.empty())
	{
		if (const auto frame = game_socket::Parse(room.landBefore); frame.has_value())
		{
			if (const auto* land = std::get_if<game_socket::EditorLand>(&*frame);
			    land != nullptr && game_socket::NamesOneLand(*land))
			{
				_landBefore = *land;
				_openingBefore = room.openingBefore;
			}
		}
	}
	if (room.firstStart.empty())
	{
		return;
	}
	if (const auto frame = game_socket::Parse(room.firstStart); frame.has_value())
	{
		if (const auto* start = std::get_if<game_socket::Start>(&*frame); start != nullptr)
		{
			_firstStart = *start;
		}
	}
	// A player who was away can still be on the old land. The player and each observer load the land of the room
	// before the world of the server. A player who was in the game is on the land of the room already.
	_landStart = _settings.start;
	for (size_t i = 0; i < _seats.size() && i < room.seats.size(); ++i)
	{
		_seats[i].missedWorldChange = static_cast<SeatState>(room.seats[i].state) == SeatState::Away;
	}
	for (auto& watcher : _watchers)
	{
		watcher.missedWorldChange = true;
	}
}

void LockstepHost::TurnChecksum(uint32_t turn, uint64_t checksum)
{
	_checksums[turn] = checksum;
	if (_capture)
	{
		_capture->TurnDone(turn);
	}
	_checksums.erase(_checksums.begin(), _checksums.lower_bound(FirstKeptTurn(turn, _settings.keptTurns, HeldScenarioTurn())));
	BroadcastBinary(turn_codec::Encode(turn_codec::TurnChecksum {.turn = turn, .checksum = checksum}));
	for (auto early = _early.begin(); early != _early.end();)
	{
		if (early->first.second <= turn)
		{
			const auto [seat, clientTurn] = early->first;
			const auto value = early->second;
			early = _early.erase(early);
			CompareClient(seat, clientTurn, value);
		}
		else
		{
			++early;
		}
	}
}

void LockstepHost::TurnDone(uint32_t turn)
{
	if (_capture)
	{
		_capture->TurnDone(turn);
	}
}

void LockstepHost::CompareClient(uint8_t seat, uint32_t turn, uint64_t checksum)
{
	const auto own = _checksums.find(turn);
	if (own == _checksums.end())
	{
		if (turn > _turnsDone && _early.size() < k_MostEarlyChecksums * _seats.size())
		{
			_early[{seat, turn}] = checksum;
		}
		return;
	}
	auto& compares = _seats[seat].compares;
	++compares.compared;
	const bool differs = own->second != checksum;
	if (differs && !compares.differs)
	{
		if (_partListener)
		{
			_partListener(seat, turn);
		}
		if (_desyncListener)
		{
			_desyncListener(seat, turn, own->second, checksum);
		}
	}
	compares.differs = differs;
	if (!differs)
	{
		++compares.same;
	}
	else if (!compares.firstDifferent.has_value())
	{
		compares.firstDifferent = turn;
		Log(spdlog::level::warn,
		    fmt::format("The world of slot {} parts from the server's world at turn {} (client {:016x}, server {:016x})", seat,
		                turn, checksum, own->second));
	}
	if (compares.compared % k_CompareLogEvery == 0)
	{
		Log(spdlog::level::info,
		    fmt::format("Slot {}: {} checksums compared, {} the same", seat, compares.compared, compares.same));
	}
}

PlayerNames LockstepHost::ObserversGod() const
{
	return player_slots::ObserversGodOf(_seats.size());
}

size_t LockstepHost::ObserversInGame() const
{
	if (!_started)
	{
		return 0;
	}
	const auto away = std::ranges::count_if(_watchers, [](const Watcher& watcher) { return !watcher.connection.has_value(); });
	return Observers() + static_cast<size_t>(away);
}

size_t LockstepHost::Observers() const
{
	return static_cast<size_t>(std::ranges::count_if(
	    _peers, [](const auto& entry) { return entry.second.joined && entry.second.role == game_socket::Role::Observer; }));
}

std::vector<std::string> LockstepHost::SummaryLines() const
{
	std::vector<std::string> lines;
	for (size_t i = 0; i < _seats.size(); ++i)
	{
		const auto& seat = _seats[i];
		if (seat.account.empty() && seat.compares.compared == 0)
		{
			continue;
		}
		std::string commands;
		for (const auto& [tag, count] : seat.commands)
		{
			commands += fmt::format("{}{}x{}", commands.empty() ? "" : " ", count, tag);
		}
		lines.push_back(fmt::format(
		    "slot {}: commands [{}], {} checksums compared, {} the same, first different {}, {} resumes", i, commands,
		    seat.compares.compared, seat.compares.same,
		    seat.compares.firstDifferent.has_value() ? std::to_string(*seat.compares.firstDifferent) : std::string("none"),
		    seat.resumes));
	}
	return lines;
}

} // namespace openblack::server
