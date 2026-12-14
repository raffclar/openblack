/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "NetworkGameSystem.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <iterator>
#include <optional>
#include <random>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#if defined(__EMSCRIPTEN__)
#include <emscripten/heap.h>
#endif

#include "3D/PlayersSymbols.h"
#include "Commands/TurnCodec.h"
#include "Common/BuildVersion.h"
#include "Common/ChecksumInterval.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "Common/DrawTrace.h"
#endif
#include "Common/GameRandom.h"
#include "Common/RandomNumberManager.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/EntityHashes.h"
#include "ECS/ProfileAlignment.h"
#include "ECS/Systems/ClanCreatureSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/GameEndSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/SyncChecksumSystemInterface.h"
#include "ECS/Systems/TattooEditorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Locator.h"
#include "Online/GameBuildId.h"
#include "Online/GameDataFiles.h"
#include "Online/GodsRingMapFile.h"
#include "Online/HttpClientInterface.h"
#include "Online/NetworkLand.h"
#include "Online/OnlineMapStoreInterface.h"
#include "Online/RoomClock.h"
#include "PlayerSlots.h"
#include "Simulation/TurnBody.h"

using namespace openblack::ecs::systems;

namespace
{
/// The start creature of a god that plays for a clan, when the lobby gave one
std::optional<ClanStartCreature> ClanStart()
{
	return openblack::Locator::clanCreatureSystem::has_value() ? openblack::Locator::clanCreatureSystem::value().StartCreature()
	                                                           : std::nullopt;
}

/// The symbol of the profile that goes to the other players: its design, and the player's own picture for it when the
/// player has one. No symbol without a profile.
openblack::game_socket::StartSymbol SentSymbol(std::optional<int> profileSymbol)
{
	using openblack::Locator;
	if (!profileSymbol.has_value() || *profileSymbol < 0 || *profileSymbol >= openblack::game_socket::k_SymbolDesigns)
	{
		return {};
	}
	openblack::game_socket::StartSymbol sent {.design = static_cast<uint8_t>(*profileSymbol), .picture = {}};
	if (Locator::tattooEditorSystem::has_value())
	{
		if (const auto& picture = Locator::tattooEditorSystem::value().GetPictures().at(*sent.design); picture.has_value())
		{
			sent.picture = openblack::players_symbols::PackPicture(*picture);
		}
	}
	return sent;
}
} // namespace

namespace
{

/// The host of a wss:// address
std::string_view HostOf(std::string_view url)
{
	constexpr std::string_view k_Scheme = "wss://";
	if (!url.starts_with(k_Scheme))
	{
		return {};
	}
	url.remove_prefix(k_Scheme.size());
	const auto end = url.find_first_of(":/?#");
	return url.substr(0, end);
}

/// The size of the memory of the WebAssembly program in the browser build, as a part of a log line. Empty on the desktop.
std::string MemoryText()
{
#if defined(__EMSCRIPTEN__)
	return fmt::format(", the WebAssembly memory is {} MB", emscripten_get_heap_size() / (1024 * 1024));
#else
	return {};
#endif
}

int64_t Microseconds()
{
	return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

NetworkGameSystem::NetworkGameSystem(online::WebSocketClientInterface& sockets, MakeTestClient makeTestClient,
                                     ReadCreature readCreature)
    : _sockets(sockets)
    , _makeTestClient(std::move(makeTestClient))
    , _readCreature(std::move(readCreature))
    , _log(std::make_shared<online::ConnectionLog>(Microseconds))
{
}

std::string NetworkGameSystem::DiagnosticsReport() const
{
	std::vector<std::string> header {
	    "openblack diagnostics",
	    fmt::format("Build: {}", build_version::Text()),
	};
	if (_session)
	{
		const auto& joined = _session->GetJoined();
		const auto received = _session->LastTurnReceived();
		const auto roundTrip = _session->RoundTrip();
		const auto& compares = _session->GetCompares();
		header.push_back(fmt::format(
		    "Session: state {}, end {}, {}", online::StateName(_session->GetState()), online::EndName(_session->GetEnd()),
		    joined.has_value()
		        ? fmt::format("{}{}", game_socket::RoleName(joined->role),
		                      joined->slot.has_value() ? fmt::format(" in slot {}", *joined->slot) : std::string())
		        : std::string("not joined")));
		header.push_back(fmt::format(
		    "Turns: {} done, server turn {}, round trip {}, {} resumes, {} compared, {} the same, first different {}",
		    _session->TurnsDone(), received.has_value() ? std::to_string(*received) : std::string("none"),
		    roundTrip.has_value() ? fmt::format("{} ms", *roundTrip / 1000) : std::string("none"), _session->Resumes(),
		    compares.compared, compares.same,
		    compares.firstDifferent.has_value() ? std::to_string(*compares.firstDifferent) : std::string("none")));
		if (!_session->RefusedReason().empty())
		{
			header.push_back(fmt::format("Refused: {}", _session->RefusedReason()));
		}
	}
	else
	{
		header.emplace_back("Session: none");
	}
	if (const auto memory = MemoryText(); !memory.empty())
	{
		header.push_back(memory.substr(2));
	}
	return _log->Report(header);
}

NetworkGameSystem::~NetworkGameSystem()
{
	// A player who closes the game leaves the network game
	if (_session && _session->GetState() != online::NetworkSession::State::Ended)
	{
		_session->Leave();
		if (_testClient)
		{
			_testClient->Poll();
		}
	}
	Detach();
}

void NetworkGameSystem::LogCompareCounts(std::string_view reason)
{
	if (!_session || !_started)
	{
		return;
	}
	const auto& compares = _session->GetCompares();
	_log->Info(fmt::format("The network game ended ({}): {} turns compared with the server, {} the same, {} resumes", reason,
	                       compares.compared, compares.same, _session->Resumes()));
}

void NetworkGameSystem::FinishDesyncs()
{
	if (!_desyncs)
	{
		return;
	}
	if (const auto summary = _desyncs->Finish(_desyncBudget); summary.has_value())
	{
		SendDesyncReport(*summary);
	}
	_desyncs.reset();
}

void NetworkGameSystem::Detach()
{
	FinishDesyncs();
	if (!_session)
	{
		return;
	}
	if (Locator::playerCommandSystem::has_value())
	{
		Locator::playerCommandSystem::value().SetSource(nullptr);
	}
	// The next land that loads has the player of this computer as its one human again
	if (Locator::landSystem::has_value())
	{
		Locator::landSystem::value().SetHumansFromSession(false);
		Locator::landSystem::value().SetClosedSlots({});
	}
	if (Locator::time::has_value())
	{
		Locator::time::value().SetCatchesUp(false);
	}
	if (Locator::syncChecksumSystem::has_value())
	{
		Locator::syncChecksumSystem::value().SetTurnListener({});
	}
	_session.reset();
	_testClient.reset();
}

bool NetworkGameSystem::Join(NetworkJoin join)
{
	Detach();
	_roomName = join.roomName;
	online::WebSocketClientInterface* sockets = &_sockets;
	if (join.testAuthorities.has_value())
	{
		// The extra authorities are only for a test server on this computer
		if (!openblack::online::http_policy::IsLoopbackHost(HostOf(join.url)) || !_makeTestClient)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The test authorities are only for a game server on a loopback address");
			return false;
		}
		_testClient = _makeTestClient(*join.testAuthorities);
		if (!_testClient)
		{
			return false;
		}
		sockets = _testClient.get();
	}
	_session = std::make_unique<online::NetworkSession>(*sockets, Microseconds, _log);
	// Each network game has its own id in the desync events. The id is random, so it tells nothing about the player.
	std::random_device random;
	const uint64_t high = random();
	const uint64_t low = random();
	_desyncs.emplace(error_reports::ClientGameId((high << 32U) | low), turn_codec::k_Version);
	// A land that loads after the join gets its humans from the session at the start of the game
	if (Locator::landSystem::has_value())
	{
		Locator::landSystem::value().SetHumansFromSession(true);
	}
	_partAt = join.partAt;
	_partAgain = join.partAgain;
	_roomClockChanges = 0;
	_roomSpeed = online::room_clock::k_NormalSpeed;
	_roomPeriod.reset();
	_gameSpeed = 1.0f;
	_started = false;
	_endLogged = false;
	_awaitingLand = !join.fromCommandLine;
	_fromCommandLine = join.fromCommandLine;
	_joinReplyRead = false;
	_pendingStart.reset();
	_restarting = false;

	// A join from the command line: the clock of this computer waits for the server's land and start, so that the frames
	// of the wait take no game time
	if (join.fromCommandLine)
	{
		Locator::time::value().SetPaused(true);
	}

	_log->Info(fmt::format("Joining the game server at {} with build {}", join.url, build_version::Text()));
	auto readCreature = _readCreature;
	if (join.testCreatureFile.has_value())
	{
		// A test sends the creature file that it names, in place of the creature of the player's profile
		readCreature = [path = *join.testCreatureFile]() {
			auto& fileSystem = Locator::filesystem::value();
			return fileSystem.Exists(path) ? fileSystem.ReadAll(path) : std::vector<uint8_t> {};
		};
	}
	else
	{
		// A god that plays for a clan sends the clan creature that the lobby gave, in place of the creature of the profile
		readCreature = [profileCreature = std::move(readCreature)]() {
			if (auto clan = ClanStart(); clan.has_value())
			{
				return std::move(clan->file);
			}
			return profileCreature ? profileCreature() : std::vector<uint8_t> {};
		};
	}
	_session->Join(online::NetworkSessionSettings {
		.request = {.url = join.url, .headers = {}, .subprotocols = {}, .serverKey = join.serverKey},
		.ticket = std::move(join.ticket), .gamePassword = std::move(join.gamePassword), .name = std::move(join.name),
		// A game server of another build refuses the join (deviation 248)
		    .build = join.testBuildId.value_or(online::build_id::Own()), .map = {},
		.readLand = [](std::string_view land) -> std::optional<std::vector<uint8_t>> {
			// The land of the start is a file in the Scripts folder of the game on this computer, or a map file that the
			// player got from the lobby, or a map file in the "Online Maps" folder of the game
			const auto* store = Locator::onlineMapStore::has_value() ? &Locator::onlineMapStore::value() : nullptr;
			auto file = online::ReadStartLand(land, store, Locator::filesystem::value());
			// A player who did not get the map for 32 gods makes it from the game data, as the start of the land does.
			// The start check then compares its checksum with the checksum of the server's file.
			if (!file.has_value() && land == gods_ring_map_file::WireName())
			{
				file = gods_ring_map_file::MakeFromGameFolder(Locator::filesystem::value());
			}
			return file;
		},
		.readCreature = std::move(readCreature),
		.readAlignment =
		    []() {
			    // The clan creature goes with the alignment that the lobby kept with it
			    if (const auto clan = ClanStart(); clan.has_value())
			    {
				    return clan->alignment;
			    }
			    // The god starts the game at the alignment that the player's profile kept from earlier games
			    const auto profile = Locator::playerProfileSystem::has_value()
			                             ? Locator::playerProfileSystem::value().GetCurrentProfile()
			                             : std::nullopt;
			    return profile_alignment::Sent(profile.has_value() ? profile->alignment : 0.0);
		    },
		.readSymbol =
		    []() {
			    // The symbol of the player's profile goes to the other players, with the player's own picture for it
			    const auto profile = Locator::playerProfileSystem::has_value()
			                             ? Locator::playerProfileSystem::value().GetCurrentProfile()
			                             : std::nullopt;
			    return SentSymbol(profile.has_value() ? std::optional(profile->symbol) : std::nullopt);
		    },
		.readPlaysForClan = [this]() { return _playsForClan; },
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		.parts =
		    [](uint32_t turn) {
			    // The row dump of the tools writes the rows of the turn, when it started
			    Locator::syncChecksumSystem::value().DumpPart(turn, "parts from the server", 0);
		    },
#else
	    .parts = {},
#endif
		.localParts =
		    [](uint32_t turn) {
			    return Locator::syncChecksumSystem::has_value() ? Locator::syncChecksumSystem::value().PartsOfTurn(turn)
			                                                    : online::PartHashes {};
		    },
		.origin = join.origin,
		.testLoadDelayMicroseconds = static_cast<int64_t>(join.testLoadDelaySeconds.value_or(0)) * 1'000'000,
		.desynced =
		    [this](uint32_t turn, uint64_t local, uint64_t server) {
			    if (_desyncs)
			    {
				    _desyncs->Detected(0, {.turn = turn, .ownChecksum = local, .otherChecksum = server, .slot = std::nullopt},
				                       Microseconds() / 1000);
			    }
#if defined(OPENBLACK_DEVELOPER_TOOLS)
			    // The log gets the synced draws of this computer for the turns of the part. The server logs its own draws.
			    if (Locator::gameRandom::has_value())
			    {
				    const auto interval =
				        Locator::syncChecksumSystem::has_value() ? Locator::syncChecksumSystem::value().GetInterval() : 1u;
				    draw_trace::AskForPartLog(Locator::gameRandom::value(), turn, interval, "the client");
			    }
#endif
		    },
		.partedParts =
		    [this](std::span<const std::string> parts) {
			    if (_desyncs)
			    {
				    _desyncs->Parted(0, parts, Microseconds() / 1000);
			    }
		    },
		.printData =
		    [this](std::span<const std::string> files) {
			    // The print of the files that the server's world read, from the game's folder of this computer
			    auto& fileSystem = Locator::filesystem::value();
			    const auto hints = online::game_data::HintsOfGameFolder(fileSystem);
			    game_socket::DataPrint print {.files = {}, .patch = hints.patch, .language = hints.language};
			    for (const auto& file : online::game_data::PrintFiles(fileSystem, files, &_printCache))
			    {
				    print.files.push_back({.path = file.path, .present = file.present, .size = file.size, .hash = file.hash});
			    }
			    return print;
		    },
		.entities =
		    [](std::span<const std::string> parts) {
			    return Locator::syncChecksumSystem::has_value() ? Locator::syncChecksumSystem::value().EntitiesOfParts(parts)
			                                                    : std::vector<synced_state::PartEntities> {};
		    },
		.saveWorld = []() {
			return Locator::saveGameSystem::has_value() ? Locator::saveGameSystem::value().WorldState()
			                                            : std::vector<uint8_t> {};
		},
	});
	return true;
}

void NetworkGameSystem::Attach()
{
	// A network game: the clock never stops for one player
	auto& clock = Locator::time::value();
	clock.SetNetworkGame(true);
	clock.SetCatchesUp(true);
	Locator::playerCommandSystem::value().SetSource(_session.get());
	auto& checksums = Locator::syncChecksumSystem::value();
	checksums.SetEnabled(true);
	// A tool's file of the checksums (--sim-checksums) keeps getting them, to find the part where a client parts
	checksums.SetTurnListener([session = _session.get(), tool = checksums.GetTurnListener(),
	                           &checksums](const SyncChecksumSystemInterface::TurnChecksum& turn) {
		// The session compares only the checksums of the checked turns. A tool can make a hash of each turn.
		const bool checked = turn.hashed && checksum_interval::IsChecked(turn.turn, checksums.GetInterval());
		session->LocalChecksum(turn.turn, checked ? std::optional(turn.checksum) : std::nullopt);
		if (tool)
		{
			tool(turn);
		}
	});
}

void NetworkGameSystem::SetPlaysForClan(bool playsForClan)
{
	_playsForClan = playsForClan;
}

void NetworkGameSystem::SetReady(bool ready)
{
	if (_session)
	{
		_session->SetReady(ready);
	}
}

std::optional<openblack::game_socket::Start> NetworkGameSystem::TakeStart()
{
	return std::exchange(_pendingStart, std::nullopt);
}

void NetworkGameSystem::BeginPlay()
{
	if (!_session || !_awaitingLand)
	{
		return;
	}
	_awaitingLand = false;
	// Each start of the game sets the speed of the game of this computer to normal, as the game does
	_gameSpeed = 1.0f;
	Attach();
	// The server of a lobby game starts the turns when each god's player loaded the world
	_session->ReportLoaded();
	// The start of a game that the server started again came before its land: the world does the turns at once
	const bool restarting = std::exchange(_restarting, false);
	if (_fromCommandLine && !restarting)
	{
		// The land of the server loaded: the player is ready, and the world waits for the server's start
		Locator::time::value().SetPaused(true);
		_session->SetReady(true);
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The land of the game server loaded: the player is ready for the start");
		return;
	}
	// The new land started its clock at the normal speed, but the room keeps the speed of its clock
	if (restarting)
	{
		FollowRoomSpeed();
	}
	Locator::time::value().SetPaused(false);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The land of the network game loaded: the world does the server's turns");
}

void NetworkGameSystem::FollowRoomSpeed()
{
	if (const auto& room = _session->RoomClock(); room.has_value())
	{
		Locator::time::value().SetSpeed(online::room_clock::ClockSpeedOf(room->speed, room->period));
		_roomSpeed = room->speed;
		_roomPeriod = room->period;
	}
}

void NetworkGameSystem::SetGameSpeed(float speed)
{
	// The speed stays on this computer. The clock follows only the clock of the room that the server sends back.
	_gameSpeed = speed;
	if (!_session)
	{
		return;
	}
	if (const auto period = online::room_clock::PeriodOf(speed); period.has_value())
	{
		_session->RequestPace(*period);
	}
	else
	{
		// Vanilla has no limit here (vanilla-bugs row 1586). The guard sends no request and writes a warning.
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The speed of the game {} gives no time between two turns from {} to {} ms",
		                   speed, online::room_clock::k_ShortestPeriod, online::room_clock::k_LongestPeriod);
	}
}

void NetworkGameSystem::Leave()
{
	if (_session)
	{
		_session->Leave();
	}
}

void NetworkGameSystem::EndNetworkGame()
{
	if (!_session)
	{
		return;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The network game of this computer ends");
	Detach();
	_started = false;
	_awaitingLand = false;
	_fromCommandLine = false;
	_joinReplyRead = false;
	_stopped = false;
	_pendingStart.reset();
	_restarting = false;
	_resumeTurn.reset();
	// The clock is the clock of a game alone again, and it no longer waits for the turns of a server
	auto& clock = Locator::time::value();
	clock.SetNetworkGame(false);
	clock.SetPaused(false);
	// In a game alone, the player of this computer is the first player again: the next land and its creature need that
	if (Locator::handSystem::has_value())
	{
		Locator::handSystem::value().SetOwnPlayer(PlayerNames::PLAYER_ONE);
	}
	if (Locator::syncChecksumSystem::has_value())
	{
		// A game alone hashes each turn for the tools again
		Locator::syncChecksumSystem::value().SetEnabled(false);
		Locator::syncChecksumSystem::value().SetInterval(1);
	}
}

void NetworkGameSystem::StopGame()
{
	if (_session)
	{
		_session->StopGame();
	}
}

void NetworkGameSystem::PlayAlone()
{
	if (InGame())
	{
		return;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The world of this computer turns alone, with no game server");
	Detach();
}

void NetworkGameSystem::Update()
{
	if (!_session)
	{
		return;
	}
	if (_testClient)
	{
		_testClient->Poll();
	}
	_session->Update();
	// The desync events that the flood limits let go now
	if (_desyncs)
	{
		// The server of a lobby game tells the id of the game in its start. The events of both sides then match.
		if (const auto& start = _session->GetStart(); start.has_value())
		{
			_desyncs->AdoptGame(start->gameId);
		}
		else if (const auto& joined = _session->GetJoined(); joined.has_value() && joined->start.has_value())
		{
			_desyncs->AdoptGame(joined->start->gameId);
		}
		for (const auto& report : _desyncs->Update(Microseconds() / 1000, _desyncBudget))
		{
			SendDesyncReport(report);
		}
	}

	// A test parts this computer's world from the server's once
	if (_partAt.has_value() && simulation::WholeTurns() >= *_partAt)
	{
		_partAt.reset();
		std::ignore = Locator::gameRandom::value().GameRand(1000);
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "Test: the world parts from the server's at turn {}",
		                   Locator::time::value().GetTurn());
	}

	// The god of this computer's slot: its pointer moves that god's hand. An observer with a number is a human of the god
	// of the observers, from the turn that gave that god its hands: its pointer moves its own hand of that god.
	if (const auto& joined = _session->GetJoined(); joined.has_value() && Locator::handSystem::has_value())
	{
		auto& hands = Locator::handSystem::value();
		auto own = joined->slot.has_value() ? player_slots::PlayerOfSlot(*joined->slot) : std::nullopt;
		if (!own.has_value() && _session->OwnObserver().has_value() && Locator::gameEndSystem::has_value())
		{
			const auto god = Locator::gameEndSystem::value().ObserversGod();
			if (god.has_value() && hands.GetHandsOf(*god).has_value())
			{
				own = god;
			}
		}
		if (!own.has_value())
		{
			hands.ClearOwnPlayer();
		}
		else if (!hands.IsOwnPlayer(*own))
		{
			hands.SetOwnPlayer(*own);
		}
	}

	// The clock of this computer follows the clock of the room: the frames take the game time of the room's speed. While
	// the room is paused, the turns of the server do not come, so the world waits. After a pause, the next turn starts
	// from its turn, and not as a turn that is late.
	if (_session->RoomClockChanges() != _roomClockChanges)
	{
		_roomClockChanges = _session->RoomClockChanges();
		if (const auto& room = _session->RoomClock(); room.has_value())
		{
			auto& clock = Locator::time::value();
			const auto follow = online::room_clock::FollowOf(*room, _roomSpeed, _roomPeriod);
			if (follow.clockSpeed.has_value())
			{
				clock.SetSpeed(*follow.clockSpeed);
				_roomSpeed = room->speed;
				_roomPeriod = room->period;
			}
			if (follow.fromTurn)
			{
				clock.ResetTimerToTurn();
			}
		}
	}

	// The world of a loaded state goes on as the server's turn of the state is here: the next frame does that turn
	if (_resumeTurn.has_value() && _session->HasTurn(*_resumeTurn))
	{
		auto& clock = Locator::time::value();
		clock.SetPaused(false);
		clock.ResetTimerToTurn();
		_resumeTurn.reset();
	}

	// After the last turn of a decided game, the clock of this computer stops. The world stands still, and the frames
	// take no game time, as in a pause.
	if (const auto last = _session->StoppedAfter(); last.has_value() && !_stopped && simulation::WholeTurns() > *last)
	{
		_stopped = true;
		Locator::time::value().SetPaused(true);
		// The log names the last turn by the number of the world, as the line of the decision does
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The turns of the game stopped after turn {}: the clock stops", *last + 1);
	}

	// A join from the command line: the server's reply to the join gives the land, the seed and the start of its world,
	// which the game loads before the player is ready
	if (_fromCommandLine && !_joinReplyRead)
	{
		if (const auto& joined = _session->GetJoined(); joined.has_value())
		{
			_joinReplyRead = true;
			if (joined->start.has_value())
			{
				const auto& start = *joined->start;
				SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game server plays {} with seed {}: the game loads that land",
				                   network_land::DisplayName(start), start.seed);
				_pendingStart = start;
				_awaitingLand = true;
			}
			else
			{
				// A server that gives no land in its reply: the land of this computer must be the server's land
				Attach();
				_session->SetReady(true);
			}
		}
	}

	if (!_started && _session->GetStart().has_value())
	{
		const auto& start = *_session->GetStart();
		if (_awaitingLand && !_fromCommandLine)
		{
			// A join from the front end: the game loads the server's land, then calls BeginPlay
			_started = true;
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game server starts the game on {} with seed {}",
			                   network_land::DisplayName(start), start.seed);
			_pendingStart = start;
			return;
		}
		// A join from the command line that loads the server's land does the start once the land loaded
		if (!_awaitingLand)
		{
			_started = true;
			// The server's world must start from the same land and seed as this computer's world
			const auto& land = Locator::landSystem::value().GetLandPath();
			const bool sameLand = start.testbed || start.godsRingMap || network_land::IsLand(land, start.land);
			const bool sameSeed = Locator::rng::value().GetRunSeed() == start.seed;
			if (!sameLand || !sameSeed)
			{
				SPDLOG_LOGGER_ERROR(
				    spdlog::get("game"), "The game server plays land {} with seed {}; this computer has {} with seed {}",
				    network_land::DisplayName(start), start.seed, land.generic_string(), Locator::rng::value().GetRunSeed());
				_session->Leave();
			}
			else
			{
				Locator::time::value().SetPaused(false);
				// The start names the humans of the game, which the land did not know when it loaded
				if (Locator::computerPlayerSystem::has_value())
				{
					std::vector<uint8_t> humanSlots;
					std::ranges::transform(start.gods, std::back_inserter(humanSlots), &game_socket::God::slot);
					Locator::computerPlayerSystem::value().SetSessionHumans(computer_player::PlayersOfSlots(humanSlots));
				}
			}
		}
	}
	// The editor of a player started the room again on a scenario: the land of the new start loads, as after the front
	// end, and the world does the turns of the new game from its first turn
	if (_started && _session->TakeRestart())
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game server started the game again: the game loads {}",
		                   network_land::DisplayName(*_session->GetStart()));
		_pendingStart = *_session->GetStart();
		_awaitingLand = true;
		_restarting = true;
		_resumeTurn.reset();
		_stopped = false;
	}
	// After a resync, or after a join to a game that turns, the server's world comes. This computer's world loads it
	// after the land of the start, and continues from the turn of the world.
	if (_started && !_awaitingLand && !_pendingStart.has_value())
	{
		if (auto world = _session->TakeWorld(); world.has_value())
		{
			LoadWorld(*world);
		}
	}
	if (_session->GetState() == online::NetworkSession::State::Ended && !_endLogged)
	{
		_endLogged = true;
		const auto& compares = _session->GetCompares();
		_log->Info(fmt::format("The network game ended ({}): {} turns compared with the server, {} the same, {} resumes",
		                       online::EndName(_session->GetEnd()), compares.compared, compares.same, _session->Resumes()));
		FinishDesyncs();
	}
}

void NetworkGameSystem::LoadWorld(const online::NetworkSession::WorldState& world)
{
	// The checksum of the last turn takes the world of that turn, before the load replaces it
	Locator::syncChecksumSystem::value().FinishHash();
	const auto start = std::chrono::steady_clock::now();
	if (!Locator::saveGameSystem::has_value() || !Locator::saveGameSystem::value().LoadServerWorldState(world.bytes))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The world state of turn {} from the game server did not load", world.turn);
		_session->Leave();
		return;
	}
	// The log gives the time of the load, so that the tools can see how long a client stops when it comes back in step.
	// The tools find the line by its words.
	_log->Info(fmt::format("The world state of turn {} ({} bytes) loaded in {:.2f} ms{}", world.turn, world.bytes.size(),
	                       std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count(),
	                       MemoryText()));
	// The load starts the land again: the world is still the world of a network game, which turns with the server
	auto& clock = Locator::time::value();
	clock.SetNetworkGame(true);
	clock.SetCatchesUp(true);
	// The world state keeps the speed of the clock of the computer that wrote it. The clock of the room sets the speed.
	FollowRoomSpeed();
	// The clock stands still until the server's turn of the state is here, as it does before the start: the frames until
	// then take no game time, so the world is the same as the server's when that turn starts
	clock.SetPaused(true);
	_resumeTurn = world.turn;
	Locator::playerCommandSystem::value().SetSource(_session.get());
	Locator::syncChecksumSystem::value().SetEnabled(true);
	if (clock.GetTurn() != world.turn)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The world state is at turn {}, not at the server's turn {}", clock.GetTurn(),
		                    world.turn);
	}
	_session->WorldLoaded(world.turn);
	// A test parts the loaded world again at once
	if (_partAgain)
	{
		_partAt = world.turn;
	}
}

bool NetworkGameSystem::InGame() const
{
	return _session && _session->GetState() != online::NetworkSession::State::Ended;
}
