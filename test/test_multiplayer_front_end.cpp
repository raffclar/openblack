/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The rules of the multiplayer front end over the temple's future room, and its calls to the lobby client and the network
// game, with a fake lobby, a fake network game and a fake socket

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include <LobbyApiJson.h>
#include <fmt/format.h>
#include <gtest/gtest.h>

#include "ColourDifference.h"
#include "Commands/TurnCodec.h"
#include "Debug/TestbedLobbySessions.h"
#include "ECS/PlayerColour.h"
#include "ECS/Systems/ClanCreatureSystemInterface.h"
#include "ECS/Systems/LobbyClientSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "Gui/LandThumbnail.h"
#include "Gui/LobbyScreenRules.h"
#include "Gui/MultiplayerBoxes.h"
#include "Gui/MultiplayerFrontEnd.h"
#include "Gui/MultiplayerFrontEndRules.h"
#include "Gui/PingDisplay.h"
#include "Gui/ScreenFit.h"
#include "Gui/TextDatabase.h"
#include "Online/GameBuildId.h"
#include "Online/LanDiscoveryInterface.h"
#include "Online/MapDownload.h"
#include "Online/NetworkSession.h"
#include "Online/OnlineMapStoreInterface.h"
#include "Online/ServerKeyPin.h"
#include "Online/StartRules.h"
#include "gui/FakeGameFont.h"
#include "online/FakeWebSocketClient.h"

using namespace openblack;
using namespace openblack::gui;
using namespace openblack::gui::multiplayer;
using namespace openblack::ecs::systems;

namespace
{
/// The version of the client in these tests, as the build writes it
constexpr std::string_view k_GameVersion = "0.1.0+0123456789ab";
} // namespace

namespace
{

lobby_api::ServerEntry Server(std::string id, std::string name, int32_t players, int32_t most)
{
	lobby_api::ServerEntry server;
	server.id = std::move(id);
	server.hostname = std::move(name);
	server.numplayers = players;
	server.maxplayers = most;
	server.gamemode = "openstaging";
	server.gamever = std::string(k_GameVersion);
	server.url = "wss://lobby.test/game/" + server.id;
	server.land = "mpm_2p_1";
	return server;
}

lobby_api::RoomPlayer Player(int64_t id, std::string name, std::string role)
{
	return {.account = {.id = id, .name = std::move(name)}, .role = std::move(role), .clan = std::nullopt};
}

/// A lobby for the tests: it keeps each call's callback, and the test answers the calls
class FakeLobby final: public LobbyClientSystemInterface
{
public:
	void Update() override {}
	[[nodiscard]] bool IsConfigured() const override { return configured; }
	[[nodiscard]] LobbySessionState GetState() const override
	{
		return account ? LobbySessionState::LoggedIn : LobbySessionState::LoggedOut;
	}
	[[nodiscard]] std::optional<lobby_api::AccountRef> GetAccount() const override { return account; }
	[[nodiscard]] bool IsPushOpen() const override { return true; }
	[[nodiscard]] bool IsEmailRequired() const override { return emailRequired; }
	void Login(std::string name, std::string password, LobbyCallback<lobby_api::AccountRef> callback) override
	{
		loginName = std::move(name);
		loginPassword = std::move(password);
		login = std::move(callback);
	}
	void ResumeSession(LobbyCallback<lobby_api::AccountRef>) override { ++resumes; }
	[[nodiscard]] bool CanSignInFromSite() const override { return siteSignIn; }
	[[nodiscard]] bool IsSignedInFromSite() const override { return fromSite && account.has_value(); }
	void SignInFromSite(LobbyCallback<lobby_api::AccountRef> callback) override
	{
		++siteAsks;
		site = std::move(callback);
	}
	void Logout(bool, LobbyCallback<LobbyDone>) override {}
	void GetMe(LobbyCallback<lobby_api::Me>) override {}
	void GetServers(LobbyCallback<lobby_api::ServerList> callback) override { servers = std::move(callback); }
	[[nodiscard]] std::span<const lobby_api::ServerEntry> GetKnownServers() const override { return known; }
	void WatchServers(bool watch) override { watchingServers = watch; }
	void WatchChannel(std::string channel, bool watch) override { watched[channel] = watch; }
	void RequestJoinTicket(std::string serverId, game_socket::Role role, LobbyCallback<lobby_api::JoinTicket> callback) override
	{
		ticketFor = std::move(serverId);
		ticketRoles.push_back(role);
		ticket = std::move(callback);
	}
	void SendChatLine(std::string channel, std::string text, std::optional<int64_t> to, LobbyCallback<LobbyDone>) override
	{
		chatChannel = std::move(channel);
		chatText = std::move(text);
		chatTo = to;
		++chatSends;
	}
	void UseClan(std::string serverId, std::optional<int64_t> clanId, LobbyCallback<lobby_api::UsedClan> callback) override
	{
		useClanServer = std::move(serverId);
		useClanId = clanId;
		useClan = std::move(callback);
	}
	void CheckAccountName(std::string name, LobbyCallback<lobby_api::AccountNameCheck> callback) override
	{
		checkedName = std::move(name);
		nameCheck = std::move(callback);
	}
	void GetMyClans(LobbyCallback<lobby_api::ClanList> callback) override { myClans = std::move(callback); }
	void GetClan(int64_t clanId, LobbyCallback<lobby_api::ClanDetails> callback) override
	{
		clanAsked = clanId;
		clan = std::move(callback);
	}
	void GetClanLogo(int64_t, LobbyCallback<std::vector<uint8_t>> callback) override { logo = std::move(callback); }
	void GetPlayerRanking(lobby_api::RankingQuery, LobbyCallback<lobby_api::RankingPage>) override {}
	void GetClanRanking(lobby_api::RankingQuery, LobbyCallback<lobby_api::RankingPage>) override {}
	void GetPlayer(int64_t, LobbyCallback<lobby_api::PlayerDetails>) override {}
	void GetPlayerDetailLines(int64_t playerId, std::string version,
	                          LobbyCallback<lobby_api::PlayerDetailLines> callback) override
	{
		detailsAsked.push_back(playerId);
		detailsVersion = std::move(version);
		details = std::move(callback);
	}
	void GetWeather(lobby_api::Date, LobbyCallback<lobby_api::RealWeather>) override {}
	void UploadCreature(lobby_api::CreatureUpload, LobbyCallback<lobby_api::CreatureUploadReply>) override {}
	void SendSkirmishPing(LobbyCallback<LobbyDone>) override {}
	void GetMaps(LobbyCallback<lobby_api::MapList> callback) override { maps = std::move(callback); }
	void DownloadMap(const lobby_api::OnlineMap& map, LobbyCallback<std::vector<uint8_t>> callback) override
	{
		downloads.push_back(map.sha256);
		download = std::move(callback);
	}
	void DownloadMapPackage(const lobby_api::OnlineMap& map, LobbyCallback<std::vector<uint8_t>> callback) override
	{
		downloads.push_back(map.packageSha256);
		download = std::move(callback);
	}
	uint32_t AddEventListener(LobbyEventListener listener) override
	{
		listeners.push_back(std::move(listener));
		return static_cast<uint32_t>(listeners.size());
	}
	void RemoveEventListener(uint32_t id) override { removed.push_back(id); }

	void Event(std::string_view type, std::string_view data)
	{
		const lobby_api::PushEvent event {.seq = 1, .type = std::string(type), .time = {}, .data = std::string(data)};
		for (auto& listener : listeners)
		{
			listener(event);
		}
	}

	template <typename Value>
	static void Fail(LobbyCallback<Value>& callback, LobbyErrorKind kind)
	{
		auto done = std::move(callback);
		callback = {};
		done(LobbyResult<Value> {.value = std::nullopt, .error = {.kind = kind}});
	}
	template <typename Value>
	static void Give(LobbyCallback<Value>& callback, Value value)
	{
		// NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): the callback is set again right after the move
		auto done = std::move(callback);
		callback = {};
		done(LobbyResult<Value> {.value = std::move(value), .error = {}});
	}

	/// The game has the address of a lobby
	bool configured {true};
	/// The lobby can get a session from the sign-in of the site, as in the browser
	bool siteSignIn {false};
	bool fromSite {false};
	int siteAsks {0};
	LobbyCallback<lobby_api::AccountRef> site;
	std::optional<lobby_api::AccountRef> account;
	std::vector<lobby_api::ServerEntry> known;
	std::string loginName;
	std::string loginPassword;
	LobbyCallback<lobby_api::AccountRef> login;
	LobbyCallback<lobby_api::ServerList> servers;
	bool watchingServers {false};
	std::map<std::string, bool> watched;
	int resumes {0};
	std::string ticketFor;
	LobbyCallback<lobby_api::JoinTicket> ticket;
	std::vector<game_socket::Role> ticketRoles;
	bool emailRequired {false};
	std::string chatChannel;
	std::string chatText;
	std::optional<int64_t> chatTo;
	int chatSends {0};
	std::string useClanServer;
	std::optional<int64_t> useClanId;
	LobbyCallback<lobby_api::UsedClan> useClan;
	std::string checkedName;
	LobbyCallback<lobby_api::AccountNameCheck> nameCheck;
	LobbyCallback<lobby_api::ClanList> myClans;
	std::optional<int64_t> clanAsked;
	LobbyCallback<lobby_api::ClanDetails> clan;
	std::vector<int64_t> detailsAsked;
	std::string detailsVersion;
	LobbyCallback<lobby_api::PlayerDetailLines> details;
	LobbyCallback<std::vector<uint8_t>> logo;
	LobbyCallback<lobby_api::MapList> maps;
	LobbyCallback<std::vector<uint8_t>> download;
	std::vector<std::string> downloads;
	std::vector<LobbyEventListener> listeners;
	std::vector<uint32_t> removed;
};

/// A store of the lands of network games in memory
class FakeMapStore final: public online::OnlineMapStoreInterface
{
public:
	void Find(std::string file, uint64_t, FoundCallback done) override { done(files.contains(file)); }
	[[nodiscard]] std::optional<std::vector<uint8_t>> Read(std::string_view file) const override
	{
		const auto found = files.find(std::string(file));
		return found != files.end() ? std::optional(found->second) : std::nullopt;
	}
	void Write(std::string file, std::vector<uint8_t> bytes, WrittenCallback done) override
	{
		files[std::move(file)] = std::move(bytes);
		done(true);
	}

	std::map<std::string, std::vector<uint8_t>> files;
};

/// A network game for the tests: a real session on the fake socket, with a clock that the test moves
class FakeNetworkGame final: public NetworkGameSystemInterface
{
public:
	explicit FakeNetworkGame(online::WebSocketClientInterface& sockets)
	    : session(sockets, [this] { return now; })
	{
	}

	bool Join(NetworkJoin join) override
	{
		joins.push_back(join);
		session.Join(online::NetworkSessionSettings {
		    .request = {.url = join.url, .headers = {}, .subprotocols = {}, .serverKey = std::nullopt},
		    .ticket = join.ticket,
		    .gamePassword = join.gamePassword,
		    .name = join.name,
		    // The network game gives the build id of the client, as the game's network game does
		    .build = online::build_id::Own(),
		});
		return true;
	}
	void SetReady(bool ready) override { session.SetReady(ready); }
	void Leave() override
	{
		++leaves;
		session.Leave();
	}
	void Update() override { session.Update(); }
	[[nodiscard]] std::optional<game_socket::Start> TakeStart() override { return std::nullopt; }
	void BeginPlay() override {}
	void PlayAlone() override {}
	[[nodiscard]] bool InGame() const override { return session.GetState() != online::NetworkSession::State::Ended; }
	[[nodiscard]] const online::NetworkSession* Session() const override { return &session; }
	[[nodiscard]] std::optional<online::StartEvent> TakeStartEvent() override { return session.TakeStartEvent(); }
	void SendRoomChat(std::string text, std::string to, bool team) override { session.SendRoomChat(text, to, team); }
	[[nodiscard]] std::vector<game_socket::RoomChat> TakeRoomChat() override { return session.TakeRoomChat(); }

	int64_t now {0};
	online::NetworkSession session;
	std::vector<NetworkJoin> joins;
	int leaves {0};
};

class FakeLan final: public online::LanDiscoveryInterface
{
public:
	[[nodiscard]] bool IsAvailable() const override { return true; }
	void Start() override { ++starts; }
	void Stop() override { ++stops; }
	void Poll() override { ++polls; }
	[[nodiscard]] std::span<const lobby_api::ServerEntry> GetServers() const override { return servers; }

	std::vector<lobby_api::ServerEntry> servers;
	int starts {0};
	int stops {0};
	int polls {0};
};

/// Keeps each clan that the front end gave
class FakeClanCreature final: public ClanCreatureSystemInterface
{
public:
	void UseClan(std::optional<int64_t> clan) override { used.push_back(clan); }
	[[nodiscard]] std::optional<int64_t> UsedClan() const override { return used.empty() ? std::nullopt : used.back(); }
	[[nodiscard]] std::optional<ClanStartCreature> StartCreature() const override { return std::nullopt; }
	void KeepCreatureFile(std::vector<uint8_t> /*file*/) override {}
	[[nodiscard]] std::span<const uint8_t> KeptCreatureFile() const override { return {}; }
	ClanUpload SendAtGameEnd(float /*godAlignment*/) override { return ClanUpload::NoClan; }

	std::vector<std::optional<int64_t>> used;
};

constexpr std::string_view k_LocalMaps =
    "1:Bombardment - 2 players:mpm_2p_1:2:\r\n2:King of the hill - 3 players:mpm_3p_1:3:\r\n";
constexpr std::string_view k_Conditions = "FORMAP mpm_2p_1.txt\n"
                                          "//\tDefaultValue\tMinValue\n"
                                          "WC_KILL_NUM_VILLAGERS:\t\t1\t1\t500\t1 \t25\n"
                                          "WC_GROW_TREES:\t1\t1\t1000\t1\t100\n"
                                          "\n"
                                          "FORMAP mpm_3p_1.txt\n"
                                          "WC_KILL_NUM_VILLAGERS:\t7\t1\t500\t1\t25\n";

struct FrontEndTest: public ::testing::Test
{
	FakeLobby lobby;
	test_fakes::FakeWebSocketClient sockets;
	FakeNetworkGame network {sockets};
	FakeLan lan;
	std::vector<std::string> opened;
	std::unique_ptr<MultiplayerFrontEnd> frontEnd;
	/// The ping display of the room, as --show-ping turns it on
	bool showPing {false};
	/// The wait before each piece of a map, as --map-piece-delay-ms sets it
	uint32_t mapPieceDelayMs {0};
	/// The clock of the front end. The game gives none, so the front end uses the clock of the computer.
	std::function<int64_t()> clock = [] { return int64_t {0}; };
	FakeMapStore store;
	/// The store of the lands of network games, none when the test does not give one
	online::OnlineMapStoreInterface* mapStore {nullptr};
	/// The fake lobby sessions of the testbed, for the tests of the lobby list and the room; none for the game list
	std::unique_ptr<testbed_multiplayer::DemoLobbyRoom> lobbySessions;
	FakeClanCreature clanCreature;
	/// The notices of the lobby room that the front end gave
	std::vector<online::lobby::LobbyNotice> notices;
	std::vector<error_reports::FailureEvent> reports;
	/// The names that the front end gave to the service that hides names
	std::vector<std::string> hidden;

	/// The front end goes first, because it still uses the fake lobby sessions when it closes
	void TearDown() override { frontEnd.reset(); }

	void Make(bool withLan = false, FrontEndStart start = FrontEndStart::ConnectionList)
	{
		MultiplayerFrontEnd::Services services {
		    .lobby = &lobby,
		    .network = &network,
		    .lan = withLan ? &lan : nullptr,
		    .openPage = [this](std::string_view url) { opened.emplace_back(url); },
		    .owner = {},
		    .poll = {},
		    .maps = mapStore,
		    .clanCreature = &clanCreature,
		    .readGameFile = {},
		    .lobbyRoom = lobbySessions.get(),
		    .nowMs = clock,
		    .notice = [this](const online::lobby::LobbyNotice& notice) { notices.push_back(notice); },
		    .report = [this](const error_reports::FailureEvent& event) { reports.push_back(event); },
		    .hideName = [this](std::string_view name) { hidden.emplace_back(name); },
		};
		MultiplayerFrontEnd::Settings settings {
		    .registerPage = "https://lobby.test/register/",
		    .accountPage = "https://lobby.test/account/",
		    .internetName = u"lobby.test",
		    .profileName = u"Alice",
		    .gameVersion = std::string(k_GameVersion),
		    .browser = false,
		    .localMaps = std::string(k_LocalMaps),
		    .conditionTemplate = std::string(k_Conditions),
		    .showPing = showPing,
		    .mapPieceDelayMs = mapPieceDelayMs,
		    .start = start,
		};
		frontEnd = std::make_unique<MultiplayerFrontEnd>(std::move(services), std::move(settings));
	}

	/// The player goes through the boxes to the game list of the internet, logged in as Alice
	void ToGameList()
	{
		Make();
		frontEnd->Next();
		frontEnd->SetLobbyKind(LobbyKind::Internet);
		frontEnd->Next();
		ASSERT_EQ(frontEnd->GetBox(), Box::Login);
		frontEnd->Login(u"Alice", u"secret");
		lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
		FakeLobby::Give(lobby.login, *lobby.account);
		ASSERT_EQ(frontEnd->GetBox(), Box::GameList);
		lobby.known = {Server("w1", "Bob's game", 2, 4), Server("w2", "Fun", 1, 2)};
		lobby.known[0].players = {Player(3, "Bob", "god"), Player(7, "Alice", "god"), Player(9, "Eve", "observer")};
		FakeLobby::Give(lobby.servers, lobby_api::ServerList {.servers = lobby.known});
	}

	/// A frame: the socket, the network game and the front end move on
	void Step()
	{
		sockets.Poll();
		network.Update();
		frontEnd->Update();
	}

	/// The game server lets the player in on the last socket
	void ServerJoins(game_socket::Role role = game_socket::Role::God, std::optional<game_socket::Start> start = std::nullopt)
	{
		const std::optional<uint8_t> slot = role == game_socket::Role::God ? std::optional<uint8_t>(1) : std::nullopt;
		sockets.ServerText(sockets.order.back(),
		                   game_socket::ToJson(game_socket::Joined {
		                       .role = role, .slot = slot, .session = "s", .name = "Alice", .start = std::move(start)}));
		Step();
	}

	/// The player joins the first game, its socket opens and the server lets the player in with its start
	void ToRoom(std::optional<game_socket::Start> start = std::nullopt)
	{
		ToGameList();
		frontEnd->SelectGame(0);
		frontEnd->Join(u"");
		ASSERT_EQ(lobby.ticketFor, "w1");
		FakeLobby::Give(
		    lobby.ticket,
		    lobby_api::JoinTicket {.url = "wss://lobby.test/game/w1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
		ASSERT_FALSE(sockets.order.empty());
		sockets.Accept(sockets.order.back());
		Step();
		// The room opens only when the server lets the player in
		ASSERT_EQ(frontEnd->GetBox(), Box::GameList);
		ServerJoins(game_socket::Role::God, std::move(start));
		ASSERT_EQ(frontEnd->GetBox(), Box::Room);
	}
};

} // namespace

TEST(MultiplayerRules, LoginFieldsFollowTheLobbyRules)
{
	EXPECT_EQ(CheckLogin(u"Alice", u"secret"), LoginProblem::None);
	EXPECT_EQ(CheckLogin(u"Al", u"secret"), LoginProblem::InvalidDetails);
	EXPECT_EQ(CheckLogin(u"Al ice", u"secret"), LoginProblem::InvalidDetails);
	EXPECT_EQ(CheckLogin(u"Alice_1", u"secret"), LoginProblem::InvalidDetails);
	EXPECT_EQ(CheckLogin(u"Aléx", u"secret"), LoginProblem::InvalidDetails);
	EXPECT_EQ(CheckLogin(std::u16string(32, u'a'), u"secret"), LoginProblem::None);
	EXPECT_EQ(CheckLogin(std::u16string(33, u'a'), u"secret"), LoginProblem::InvalidDetails);
	// An empty password gets the answer of a wrong password
	EXPECT_EQ(CheckLogin(u"Alice", u""), LoginProblem::IncorrectPassword);
	EXPECT_EQ(CheckLogin(u"Alice", std::u16string(33, u'x')), LoginProblem::IncorrectPassword);
}

TEST(MultiplayerRules, LoginFailuresGiveTheGamesMessages)
{
	EXPECT_EQ(LoginFailureMessage(LobbyErrorKind::Refused, true), Message::NotRegistered);
	EXPECT_EQ(LoginFailureMessage(LobbyErrorKind::Refused, false), Message::IncorrectPassword);
	EXPECT_EQ(LoginFailureMessage(LobbyErrorKind::Refused, std::nullopt), Message::IncorrectPassword);
	EXPECT_EQ(LoginFailureMessage(LobbyErrorKind::InvalidName, std::nullopt), Message::InvalidDetails);
	EXPECT_EQ(LoginFailureMessage(LobbyErrorKind::Network, std::nullopt), Message::IncorrectPassword);
	EXPECT_TRUE(AsksAboutName(LobbyErrorKind::Refused));
	EXPECT_FALSE(AsksAboutName(LobbyErrorKind::Timeout));
	EXPECT_EQ(ButtonsOf(Message::NotRegistered), MessageButtons::YesNo);
}

TEST(MultiplayerRules, JoinFailuresGiveTheGamesMessages)
{
	// On the internet the game shows "Connection Failed." for each failed join
	EXPECT_EQ(TicketFailureMessage(LobbyErrorKind::Refused, "banned_from_server"), Message::ConnectionFailed);
	EXPECT_EQ(TicketFailureMessage(LobbyErrorKind::Refused, "game_started"), Message::ConnectionFailed);
	EXPECT_EQ(TicketFailureMessage(LobbyErrorKind::Network, ""), Message::ConnectionFailed);
	EXPECT_EQ(TicketFailureMessage(LobbyErrorKind::Refused, "email_required"), Message::EmailRequired);
	EXPECT_EQ(JoinFailureMessage("already", LobbyKind::Internet), Message::AlreadyInRoom);
	EXPECT_EQ(JoinFailureMessage("started", LobbyKind::Internet), Message::ConnectionFailed);
	EXPECT_EQ(JoinFailureMessage("kicked", LobbyKind::Internet), Message::ConnectionFailed);
	EXPECT_EQ(JoinFailureMessage("", LobbyKind::Internet), Message::ConnectionFailed);
	EXPECT_EQ(JoinFailureMessage("", LobbyKind::Lan), Message::CouldNotConnect);
	EXPECT_EQ(ButtonsOf(Message::IncorrectPassword), MessageButtons::Ok);
}

TEST(MultiplayerRules, FormatTextFillsTheCodesInOrder)
{
	const std::array<TextArgument, 4> arguments = {std::u16string_view(u"Alice"), std::u16string_view(u"Bob's game"),
	                                               std::u16string_view(u"Bombardment"), int64_t {2}};
	EXPECT_EQ(FormatText(u"%s, you are in %s, landscape: %s (%d players).", arguments),
	          u"Alice, you are in Bob's game, landscape: Bombardment (2 players).");
	const std::array<TextArgument, 1> one = {int64_t {5}};
	EXPECT_EQ(FormatText(u"God %d 100%%", one), u"God 5 100%");
	// A code with no argument stays as it is
	EXPECT_EQ(FormatText(u"%s and %s", std::span<const TextArgument>(arguments).first(1)), u"Alice and %s");
	EXPECT_EQ(TimeLimitText(90), u"1:30");
	EXPECT_EQ(TimeLimitText(5), u"0:05");
	EXPECT_EQ(TimeLimitText(k_DefaultTimeLimitMinutes), u"0:30");
}

TEST(MultiplayerRules, TheConditionsPageOfAPlayerWhoIsNotTheHost)
{
	// With a land: the list of the game's conditions, the time limit and View Chat
	constexpr auto k_WithLand = ConditionsPageOf(true);
	EXPECT_FALSE(k_WithLand.selectMap);
	EXPECT_TRUE(k_WithLand.conditions);
	EXPECT_TRUE(k_WithLand.timeLimit);
	EXPECT_TRUE(k_WithLand.viewChat);
	// With no land: only "Please select a map first."
	constexpr auto k_NoLand = ConditionsPageOf(false);
	EXPECT_TRUE(k_NoLand.selectMap);
	EXPECT_FALSE(k_NoLand.conditions);
	EXPECT_FALSE(k_NoLand.timeLimit);
	EXPECT_FALSE(k_NoLand.viewChat);
}

TEST(MultiplayerRules, GameLinesShowTheStatesOfAGame)
{
	const GameLineTexts texts {.playing = u" - PLAYING",
	                           .wrongVersion = u" (Wrong Version)",
	                           .needsPassword = u"(Needs Password)",
	                           .locked = u"Locked"};
	auto server = Server("w1", "Bob's game", 2, 4);
	EXPECT_EQ(GameLine(server, texts, k_GameVersion, LobbyKind::Internet), u"Bob's game (2/4)");
	server.gamemode = "closedplaying";
	server.gamever = "other";
	server.password = true;
	server.locked = true;
	EXPECT_EQ(GameLine(server, texts, k_GameVersion, LobbyKind::Internet),
	          u"Bob's game (2/4) - PLAYING (Wrong Version)(Needs Password)-Locked");
	// Only the internet list shows a lock
	EXPECT_EQ(GameLine(server, texts, k_GameVersion, LobbyKind::Lan),
	          u"Bob's game (2/4) - PLAYING (Wrong Version)(Needs Password)");
	// 32 players fit in the line, and a game with no maximum shows its players alone
	auto big = Server("w2", "Big", 32, 32);
	EXPECT_EQ(GameLine(big, texts, k_GameVersion, LobbyKind::Internet), u"Big (32/32)");
	big.maxplayers = 0;
	EXPECT_EQ(GameLine(big, texts, k_GameVersion, LobbyKind::Internet), u"Big (32)");
}

TEST(MultiplayerRules, TheFilterFindsNamesWithoutRegardToCase)
{
	EXPECT_TRUE(MatchesFilter(u"Bob's Game", u"game"));
	EXPECT_TRUE(MatchesFilter(u"Bob's Game", u""));
	EXPECT_FALSE(MatchesFilter(u"Bob's Game", u"clan"));
	const std::vector servers = {Server("a", "Clan war", 1, 4), Server("b", "Fun", 1, 2), Server("c", "CLAN night", 1, 4)};
	EXPECT_EQ(FilteredGames(servers, u"clan", true), (std::vector<size_t> {0, 2}));
	// With a game picked, the filter does not apply
	EXPECT_EQ(FilteredGames(servers, u"clan", false), (std::vector<size_t> {0, 1, 2}));
}

TEST(MultiplayerRules, ConnectionLinesAreNumbered)
{
	EXPECT_EQ(ConnectionLines(true, u"lobby.test", u"Local Area Network", u"(default)"),
	          (std::vector<std::u16string> {u"1.Local Area Network", u"2. lobby.test (default)"}));
	EXPECT_EQ(ConnectionLines(false, u"lobby.test", u"Local Area Network", u"(default)"),
	          (std::vector<std::u16string> {u"1. lobby.test (default)"}));
	EXPECT_TRUE(ConnectionLines(false, std::nullopt, u"Local Area Network", u"(default)").empty());
}

TEST(MultiplayerRules, SeatsNumberTheGodsInOrder)
{
	const std::vector players = {Player(1, "A", "god"), Player(2, "B", "observer"), Player(3, "C", "god")};
	const auto seats = Seats(players);
	ASSERT_EQ(seats.size(), 3u);
	EXPECT_EQ(seats[0].god, 1);
	EXPECT_EQ(seats[1].god, 0);
	EXPECT_EQ(seats[2].god, 2);
}

TEST(MultiplayerRules, ChatLinesHaveTheGodsColours)
{
	const auto own = OwnChatLine(u"Alice", u"hi");
	EXPECT_EQ(own.text, u"Alice> hi");
	EXPECT_EQ(own.colour, OwnLineColour());
	EXPECT_EQ(GodColour(0), GodColour(-1));
	EXPECT_EQ(GodColour(4), glm::vec4(1.0f, 1.0f, 0.0f, 1.0f));
	// The fifth god has a colour of its own, and a number past the last god is grey as the observers
	EXPECT_NE(GodColour(5), GodColour(1));
	EXPECT_EQ(GodColour(33), GodColour(0));
	EXPECT_EQ(GodColourBits(1), 0xFFFF0000u);
	EXPECT_EQ(GodColourBits(2), 0xFF00FF00u);
	EXPECT_EQ(GodColourBits(3), 0xFF0000FFu);
	EXPECT_EQ(GodColourBits(4), 0xFFFFFF00u);
	EXPECT_EQ(GodColourBits(0), 0xFF808080u);
	EXPECT_EQ(ClampChat(std::u16string(300, u'x')).size(), 254u);
}

TEST(MultiplayerRules, LocalMapsAndTheirConditions)
{
	const auto maps = ParseLocalMaps(k_LocalMaps);
	ASSERT_EQ(maps.size(), 2u);
	EXPECT_EQ(maps[0].name, u"Bombardment - 2 players");
	EXPECT_EQ(maps[1].file, "mpm_3p_1");
	EXPECT_EQ(maps[1].players, 3);
	EXPECT_EQ(FindLand(maps, "mpm_3p_1"), 1u);
	EXPECT_EQ(FindLand(maps, "Bombardment - 2 players"), 0u);
	EXPECT_FALSE(FindLand(maps, "mpm_9p_1").has_value());
	// The server sends the path of the map file of a network land
	EXPECT_EQ(FindLand(maps, "Online Maps/mpm_3p_1.map"), 1u);
	EXPECT_EQ(FindLand(maps, "Online Maps/MPM_2P_1.MAP"), 0u);
	EXPECT_FALSE(FindLand(maps, "Online Maps/mpm_9p_1.map").has_value());
	EXPECT_FALSE(FindLand(maps, "Playgrounds/TwoGods.txt").has_value());
	EXPECT_EQ(LandInfoText(0), "HELP_TEXT_DYK_RULES_02");
	EXPECT_EQ(LandInfoText(2), "HELP_TEXT_DYK_RULES_11");
	EXPECT_FALSE(LandInfoText(3).has_value());

	const auto conditions = FindConditions(k_Conditions, "mpm_2p_1");
	ASSERT_TRUE(conditions.has_value());
	EXPECT_EQ(conditions->at(0).value, 1);
	EXPECT_EQ(conditions->at(0).most, 500);
	EXPECT_EQ(conditions->at(0).rightStep, 25);
	EXPECT_EQ(conditions->at(14).most, 1000);
	EXPECT_EQ(FindConditions(k_Conditions, "mpm_3p_1")->at(0).value, 7);
	EXPECT_FALSE(FindConditions(k_Conditions, "mpm_4p_1").has_value());
	EXPECT_EQ(ConditionText(12), "HELP_TEXT_MULTIPLAYER_14");
}

TEST(MultiplayerRules, TheConditionsOfATestSwitchKeepToTheLimitsOfTheLand)
{
	EXPECT_EQ(ConditionIndex("WC_KILL_NUM_VILLAGERS"), 0u);
	EXPECT_EQ(ConditionIndex("WC_GROW_TREES"), 14u);
	EXPECT_EQ(ConditionKey(5), "WC_FOOD_IN_PITS");
	EXPECT_TRUE(ConditionKey(15).empty());
	EXPECT_FALSE(ConditionIndex("WC_NOTHING").has_value());
	using openblack::game_end::Condition;
	using openblack::game_end::ConditionPick;
	const auto limits = FindConditions(k_Conditions, "mpm_2p_1");
	const std::array inLimits {ConditionPick {.condition = Condition::VillagersKilled, .value = 500},
	                           ConditionPick {.condition = Condition::TreesGrown, .value = 1}};
	EXPECT_FALSE(ConditionsRefusal(limits, inLimits).has_value());
	const std::array tooMany {ConditionPick {.condition = Condition::VillagersKilled, .value = 501}};
	EXPECT_TRUE(ConditionsRefusal(limits, tooMany).has_value());
	const std::array tooFew {ConditionPick {.condition = Condition::TreesGrown, .value = 0}};
	EXPECT_TRUE(ConditionsRefusal(limits, tooFew).has_value());
	// A land with no block in the template has no limits, so the host can pick nothing there
	EXPECT_TRUE(ConditionsRefusal(FindConditions(k_Conditions, "Land1"), inLimits).has_value());
}

TEST(MultiplayerRules, AConditionThatTheHostOnlySwitchesOnKeepsTheFirstValueOfTheLand)
{
	using openblack::game_end::Condition;
	using openblack::game_end::ConditionPick;
	using openblack::game_end::SwitchedCondition;
	// A fake template with the food, wood, towns and belief lines of three lands of 2, 3 and 4 gods
	constexpr std::string_view k_Lands = "FORMAP land_2.txt\n"
	                                     "WC_FOOD_IN_PITS:\t9000\t9000\t250000\t1000\t10000\n"
	                                     "WC_WOOD_IN_PITS:\t4000\t4000\t500000\t1000\t10000\n"
	                                     "WC_TAKEOVER_NUM_TOWNS:\t1\t1\t8\t1\t1\n"
	                                     "WC_BELIEF_IN_WORLD:\t2100\t2100\t100000\t100\t10000\n"
	                                     "FORMAP land_3.txt\n"
	                                     "WC_FOOD_IN_PITS:\t5000\t5000\t250000\t1000\t10000\n"
	                                     "WC_TAKEOVER_NUM_TOWNS:\t1\t1\t12\t1\t1\n"
	                                     "FORMAP land_4.txt\n"
	                                     "WC_FOOD_IN_PITS:\t1000\t1000\t250000\t1000\t10000\n";
	const std::array switched {
	    SwitchedCondition {.condition = Condition::FoodInStores, .value = std::nullopt},
	    SwitchedCondition {.condition = Condition::WoodInStores, .value = std::nullopt},
	    SwitchedCondition {.condition = Condition::BeliefInWorld, .value = std::nullopt},
	    SwitchedCondition {.condition = Condition::TownsTakenOver, .value = 8},
	};
	const auto two = FindConditions(k_Lands, "land_2");
	ASSERT_TRUE(two.has_value());
	const auto picks = PicksOnLand(*two, switched);
	EXPECT_EQ(picks, (std::vector<ConditionPick> {
	                     {.condition = Condition::FoodInStores, .value = 9000},
	                     {.condition = Condition::WoodInStores, .value = 4000},
	                     {.condition = Condition::BeliefInWorld, .value = 2100},
	                     {.condition = Condition::TownsTakenOver, .value = 8},
	                 }));
	EXPECT_FALSE(ConditionsRefusal(two, picks).has_value());

	// The land of 2 gods lets the host take at most 8 towns, the land of 3 gods 12
	const std::array nineTowns {SwitchedCondition {.condition = Condition::TownsTakenOver, .value = 9}};
	EXPECT_TRUE(ConditionsRefusal(two, PicksOnLand(*two, nineTowns)).has_value());
	const auto three = FindConditions(k_Lands, "land_3");
	ASSERT_TRUE(three.has_value());
	EXPECT_FALSE(ConditionsRefusal(three, PicksOnLand(*three, nineTowns)).has_value());

	// Each land starts the food at its own first value
	const std::array food {SwitchedCondition {.condition = Condition::FoodInStores, .value = std::nullopt}};
	EXPECT_EQ(PicksOnLand(*three, food).at(0).value, 5000);
	EXPECT_EQ(PicksOnLand(*FindConditions(k_Lands, "land_4"), food).at(0).value, 1000);

	// A value under the first value is under the least value of these lands, so the host cannot pick it
	const std::array lessFood {SwitchedCondition {.condition = Condition::FoodInStores, .value = 8000}};
	EXPECT_TRUE(ConditionsRefusal(two, PicksOnLand(*two, lessFood)).has_value());
}

TEST(MultiplayerRules, TheConditionsPageListsTheLastConditionFirst)
{
	using game_end::Condition;
	using game_end::ConditionPick;
	const std::array picks = {
	    ConditionPick {.condition = Condition::HousesBuilt, .value = 20},
	    ConditionPick {.condition = Condition::TreesGrown, .value = 100},
	    ConditionPick {.condition = Condition::FoodInStores, .value = 9000},
	};
	// Each condition goes to the top of the list in the order of the game, whatever the order of the picks
	const auto lines = ConditionLines(picks);
	EXPECT_EQ(lines, (std::vector<ConditionPick> {
	                     {.condition = Condition::TreesGrown, .value = 100},
	                     {.condition = Condition::FoodInStores, .value = 9000},
	                     {.condition = Condition::HousesBuilt, .value = 20},
	                 }));
	// A condition that is in the picks two times shows one time, with the last value
	const std::array twice = {
	    ConditionPick {.condition = Condition::WoodInStores, .value = 4000},
	    ConditionPick {.condition = Condition::WoodInStores, .value = 5000},
	};
	EXPECT_EQ(ConditionLines(twice), (std::vector<ConditionPick> {{.condition = Condition::WoodInStores, .value = 5000}}));
	EXPECT_TRUE(ConditionLines({}).empty());
	EXPECT_EQ(ConditionLineText(u"Number of trees grown", 100), u"Number of trees grown (100)");
}

TEST(MultiplayerRules, ClanInfoLines)
{
	const lobby_api::ClanDetails clan {.id = 1,
	                                   .name = "The Clan",
	                                   .description = "Our motto",
	                                   .leader = "Bob",
	                                   .url = "www.example.com",
	                                   .points = 12.5,
	                                   .members = 3};
	const ClanInfoTexts texts {
	    .description = u"Clan Description:", .leader = u"Clan Leader:", .url = u"Clan URL:", .credits = u"Credits"};
	EXPECT_EQ(ClanInfoLines(clan, texts), (std::vector<std::u16string> {u"Clan Description: Our motto", u"Clan Leader: Bob",
	                                                                    u"Clan URL: www.example.com", u"Credits 12.50"}));
}

TEST(MultiplayerRules, ClanLogosKeepSixteenGreys)
{
	// A bottom-up 8-bit BMP of 2 by 2 with a palette of 4 colours: white, black, a mid grey and red
	std::vector<uint8_t> bmp(54 + 16 + 8, 0);
	const auto put32 = [&bmp](size_t at, uint32_t value) {
		for (size_t i = 0; i < 4; ++i)
		{
			bmp[at + i] = static_cast<uint8_t>(value >> (i * 8));
		}
	};
	bmp[0] = 'B';
	bmp[1] = 'M';
	put32(10, 54 + 16);
	put32(14, 40);
	put32(18, 2);
	put32(22, 2);
	bmp[26] = 1;
	bmp[28] = 8;
	put32(46, 4);
	const std::array<std::array<uint8_t, 4>, 4> palette = {
	    {{255, 255, 255, 0}, {0, 0, 0, 0}, {128, 128, 128, 0}, {0, 0, 255, 0}}};
	for (size_t i = 0; i < palette.size(); ++i)
	{
		std::copy(palette[i].begin(), palette[i].end(), bmp.begin() + 54 + static_cast<ptrdiff_t>(i * 4));
	}
	// The bottom row first, each row padded to 4 bytes: bottom = grey, red; top = white, black
	bmp[70] = 2;
	bmp[71] = 3;
	bmp[74] = 0;
	bmp[75] = 1;
	const auto logo = DecodeClanLogo(bmp);
	ASSERT_TRUE(logo.has_value());
	EXPECT_EQ(logo->at(0), 15);
	EXPECT_EQ(logo->at(1), 0);
	EXPECT_EQ(logo->at(static_cast<size_t>(k_LogoSize)), 8);
	// Red is the grey 85, whose top bits are 5
	EXPECT_EQ(logo->at(static_cast<size_t>(k_LogoSize) + 1), 5);
	// Past the picture the logo has no opacity
	EXPECT_EQ(logo->at(2), 0);
	// Each part of a colour goes to the middle of its step of eight before the grey: a blue of 46 gives the grey 17
	bmp[54 + 12] = 46;
	bmp[54 + 14] = 0;
	const auto blue = DecodeClanLogo(bmp);
	ASSERT_TRUE(blue.has_value());
	EXPECT_EQ(blue->at(static_cast<size_t>(k_LogoSize) + 1), 1);
	EXPECT_FALSE(DecodeClanLogo(std::span(bmp).first(20)).has_value());
}

TEST(MultiplayerRules, FlowGoesThroughTheBoxesInOrder)
{
	Flow flow;
	Next(flow);
	EXPECT_EQ(flow.box, Box::FindGames);
	Next(flow);
	EXPECT_EQ(flow.box, Box::Login);
	// The login box moves on only with the lobby's answer
	Next(flow);
	EXPECT_EQ(flow.box, Box::Login);
	Back(flow);
	EXPECT_EQ(flow.box, Box::FindGames);
	flow.kind = LobbyKind::Lan;
	Next(flow);
	EXPECT_EQ(flow.box, Box::GameList);
	Back(flow);
	EXPECT_EQ(flow.box, Box::FindGames);
	flow.kind = LobbyKind::Internet;
	flow.box = Box::GameList;
	Back(flow);
	EXPECT_EQ(flow.box, Box::Login);
	flow.box = Box::Room;
	Next(flow);
	EXPECT_EQ(flow.box, Box::Conditions);
	Back(flow);
	EXPECT_EQ(flow.box, Box::GameList);
	flow.box = Box::ChooseConnection;
	Back(flow);
	EXPECT_TRUE(flow.left);
}

TEST(MultiplayerRules, TheSiteLobbyHasNoBoxBeforeTheLogin)
{
	// The game opens at the list of the connections
	auto flow = FirstFlow(FrontEndStart::ConnectionList);
	EXPECT_EQ(flow.box, Box::ChooseConnection);
	flow.box = Box::Login;
	Back(flow);
	EXPECT_EQ(flow.box, Box::FindGames);
	flow.box = Box::LobbyList;
	Back(flow);
	EXPECT_EQ(flow.box, Box::FindGames);
	EXPECT_FALSE(flow.left);

	// The site's lobby opens at the login box of the internet
	flow = FirstFlow(FrontEndStart::SiteLobby);
	EXPECT_EQ(flow.box, Box::Login);
	EXPECT_EQ(flow.kind, LobbyKind::Internet);
	EXPECT_FALSE(flow.left);
	// The game list goes back to the login box, and Back on the login box leaves the front end
	flow.box = Box::GameList;
	Back(flow);
	EXPECT_EQ(flow.box, Box::Login);
	EXPECT_FALSE(flow.left);
	Back(flow);
	EXPECT_TRUE(flow.left);
	EXPECT_EQ(flow.box, Box::Login);
	// Back on the lobby list leaves the front end, and the rooms go back to the lists as before
	for (const auto box : {Box::LobbyList, Box::FindGames, Box::ChooseConnection})
	{
		flow = FirstFlow(FrontEndStart::SiteLobby);
		flow.box = box;
		Back(flow);
		EXPECT_TRUE(flow.left);
		EXPECT_EQ(flow.box, box);
	}
	flow = FirstFlow(FrontEndStart::SiteLobby);
	flow.box = Box::LobbyRoom;
	Back(flow);
	EXPECT_EQ(flow.box, Box::LobbyList);
	flow.box = Box::Room;
	Back(flow);
	EXPECT_EQ(flow.box, Box::GameList);
	EXPECT_FALSE(flow.left);
}

TEST(MultiplayerJson, RoomFramesAndLobbyShapes)
{
	EXPECT_EQ(lobby_api::RoomJoinFrame("t", "", ""), R"({"ticket":"t","type":"room.join"})");
	EXPECT_EQ(lobby_api::RoomJoinFrame("", "pw", "Alice"), R"({"game_password":"pw","name":"Alice","type":"room.join"})");
	EXPECT_EQ(lobby_api::RoomReadyFrame(true), R"({"ready":true,"type":"room.ready"})");
	EXPECT_EQ(lobby_api::ToJson(lobby_api::ChatLineRequest {.text = "hi"}), R"({"text":"hi"})");
	EXPECT_EQ(lobby_api::ToJson(lobby_api::ChatLineRequest {.text = "hi", .to = 3}), R"({"text":"hi","to":3})");
	const auto whisper = lobby_api::ParseChatLine(
	    R"({"channel":"server-w1","from":{"id":3,"name":"Bob"},"text":"psst","to":{"id":7,"name":"Alice"}})");
	ASSERT_TRUE(whisper.has_value() && whisper->to.has_value());
	EXPECT_EQ(whisper->to->id, 7);
	EXPECT_FALSE(
	    lobby_api::ParseChatLine(R"({"channel":"server-w1","from":{"id":3,"name":"Bob"},"text":"x","to":5})").has_value());
	EXPECT_EQ(lobby_api::ToJson(lobby_api::UseClanRequest {.clan = std::nullopt}), R"({"clan":null})");
	EXPECT_EQ(lobby_api::ToJson(lobby_api::UseClanRequest {.clan = 4}), R"({"clan":4})");
	const auto line = lobby_api::ParseChatLine(R"({"channel":"server-w1","from":{"id":3,"name":"Bob"},"text":"hello"})");
	ASSERT_TRUE(line.has_value());
	EXPECT_EQ(line->from.name, "Bob");
	const auto name = lobby_api::ParseAccountNameCheck(R"({"name":"Zed","valid":true,"available":true,"problems":[]})");
	ASSERT_TRUE(name.has_value());
	EXPECT_TRUE(name->available);
	const auto used = lobby_api::ParseUsedClan(R"({"clan":{"id":4,"name":"The Clan","role":"leader"}})");
	ASSERT_TRUE(used.has_value() && used->clan.has_value());
	EXPECT_EQ(used->clan->id, 4);
	EXPECT_FALSE(lobby_api::ParseUsedClan(R"({"clan":null})")->clan.has_value());
	const auto room = lobby_api::ParseRoomChange(
	    R"({"server":"w1","gamemode":"openstaging","players":[{"account":{"id":3,"name":"Bob"},"role":"god","clan":null}]})");
	ASSERT_TRUE(room.has_value());
	EXPECT_EQ(room->players.size(), 1u);
	// The clan's details in the shape of the lobby's contract
	const auto clan = lobby_api::ParseClanDetails(
	    R"({"id":4,"name":"The Clan","motto":"Our motto","website":"www.example.com","leader":{"id":3,"name":"Bob"},"points":12.5,"members":[{},{}]})");
	ASSERT_TRUE(clan.has_value());
	EXPECT_EQ(clan->description, "Our motto");
	EXPECT_EQ(clan->leader, "Bob");
	EXPECT_EQ(clan->url, "www.example.com");
	EXPECT_EQ(clan->members, 2);
}

TEST_F(FrontEndTest, TheFirstBoxListsTheConnections)
{
	Make(true);
	EXPECT_EQ(frontEnd->GetBox(), Box::ChooseConnection);
	EXPECT_EQ(frontEnd->GetConnections(), (std::vector<LobbyKind> {LobbyKind::Lan, LobbyKind::Internet}));
	// The internet connection is the default
	EXPECT_EQ(frontEnd->GetConnection(), 1u);
	frontEnd->Back();
	EXPECT_TRUE(frontEnd->TakeLeft());
}

TEST_F(FrontEndTest, LoginGoesToTheGameList)
{
	ToGameList();
	EXPECT_EQ(lobby.loginName, "Alice");
	EXPECT_EQ(lobby.loginPassword, "secret");
	EXPECT_TRUE(lobby.watchingServers);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(frontEnd->GetShownGames(), (std::vector<size_t> {0, 1}));
	// Back goes to the login box and stops the list's changes
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_FALSE(lobby.watchingServers);
}

TEST_F(FrontEndTest, TheLobbySessionsGoFromTheListToTheRoomAndBack)
{
	// The fake service of the testbed gives the lobby list and the rooms
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyList);
	EXPECT_FALSE(frontEnd->GetShownLobbies().empty());

	// A session with a password asks for it, and a wrong password shows the vanilla box
	frontEnd->SelectLobby("d2");
	frontEnd->JoinSelectedLobby();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyPassword);
	frontEnd->AnswerLobbyText(u"wrong");
	EXPECT_EQ(frontEnd->GetMessage(), Message::IncorrectPassword);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	frontEnd->JoinSelectedLobby();
	frontEnd->AnswerLobbyText(u"secret");
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyRoom);

	// Ready, then Leave asks first because the player is ready
	frontEnd->ToggleLobbyReady();
	ASSERT_NE(frontEnd->GetLobbyRoom(), nullptr);
	EXPECT_TRUE(frontEnd->GetLobbyRoom()->OwnMember()->ready);
	frontEnd->Back();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyQuestion);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Yes);
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	EXPECT_EQ(frontEnd->GetLobbyRoom(), nullptr);

	// The host cannot pick a land with fewer places than the players of the room
	frontEnd->OpenCreateLobby();
	ASSERT_EQ(frontEnd->GetBox(), Box::CreateLobby);
	EXPECT_EQ(frontEnd->GetCreateForm().name, u"Alice's game");
	auto form = frontEnd->GetCreateForm();
	form.map = 1;
	form.godSlots = 3;
	frontEnd->SetCreateForm(form);
	frontEnd->SubmitCreateLobby();
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
	EXPECT_TRUE(frontEnd->GetLobbyRoom()->IsHost());
	frontEnd->ChangeLobbyMap(0);
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyNotice);
	EXPECT_EQ(frontEnd->GetLobbyMessageText(), u"Remove players first: this land has 2 places.");
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_EQ(frontEnd->GetLobbyRoom()->Data().map.file, "mpm_3p_1");

	// The host changes the settings in the box of the settings, and Back goes to the room
	frontEnd->OpenLobbySettings();
	ASSERT_EQ(frontEnd->GetBox(), Box::CreateLobby);
	EXPECT_TRUE(frontEnd->EditsLobbySettings());
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::CreateLobby);
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
	frontEnd->OpenLobbySettings();
	auto settings = frontEnd->GetCreateForm();
	EXPECT_EQ(settings.name, u"Alice's game");
	settings.name = u"Renamed";
	settings.timeLimitMinutes += 10;
	frontEnd->SetCreateForm(settings);
	frontEnd->SubmitCreateLobby();
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
	EXPECT_FALSE(frontEnd->EditsLobbySettings());
	EXPECT_EQ(frontEnd->GetLobbyRoom()->Data().name, "Renamed");

	// The host closes the session after a question
	frontEnd->CloseLobby();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyQuestion);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Yes);
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	if (frontEnd->GetMessage() == Message::LobbyNotice)
	{
		frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	}

	// A kick shows its own box over the list, not "Connection Failed."
	frontEnd->SelectLobby("d1");
	frontEnd->JoinSelectedLobby();
	lobbySessions->KickPlayer();
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyNotice);
	EXPECT_EQ(frontEnd->GetLobbyMessageText(), u"Bob has kicked you from the game.");
}

TEST_F(FrontEndTest, AWrongLoginAsksAboutTheName)
{
	Make();
	frontEnd->Next();
	frontEnd->Next();
	frontEnd->Login(u"Zed", u"secret");
	FakeLobby::Fail(lobby.login, LobbyErrorKind::Refused);
	EXPECT_EQ(lobby.checkedName, "Zed");
	EXPECT_TRUE(frontEnd->IsBusy());
	FakeLobby::Give(lobby.nameCheck, lobby_api::AccountNameCheck {.name = "Zed", .valid = true, .available = true});
	EXPECT_EQ(frontEnd->GetMessage(), Message::NotRegistered);
	// Yes opens the registration page
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Yes);
	EXPECT_EQ(opened, (std::vector<std::string> {"https://lobby.test/register/"}));
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);

	// A taken name has an account: the password was wrong
	frontEnd->Login(u"Bob", u"wrong");
	FakeLobby::Fail(lobby.login, LobbyErrorKind::Refused);
	FakeLobby::Give(lobby.nameCheck, lobby_api::AccountNameCheck {.name = "Bob", .valid = true, .available = false});
	EXPECT_EQ(frontEnd->GetMessage(), Message::IncorrectPassword);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_TRUE(opened.size() == 1);

	// The box finds a bad name itself
	frontEnd->Login(u"A b", u"secret");
	EXPECT_EQ(frontEnd->GetMessage(), Message::InvalidDetails);
	EXPECT_FALSE(lobby.login);
}

TEST_F(FrontEndTest, TheFilterAppliesWithNoGamePicked)
{
	ToGameList();
	frontEnd->SetFilter(u"FUN");
	EXPECT_EQ(frontEnd->GetShownGames(), (std::vector<size_t> {1}));
	frontEnd->SelectGame(0);
	EXPECT_EQ(frontEnd->GetShownGames(), (std::vector<size_t> {0, 1}));
	frontEnd->SelectGame(5);
	EXPECT_FALSE(frontEnd->GetSelectedGame().has_value());
}

TEST_F(FrontEndTest, AFailedListShowsConnectionFailed)
{
	Make();
	frontEnd->Next();
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	FakeLobby::Give(lobby.login, lobby_api::AccountRef {.id = 7, .name = "Alice"});
	FakeLobby::Fail(lobby.servers, LobbyErrorKind::Network);
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
}

TEST_F(FrontEndTest, JoinTakesATicketThenOpensTheGameSocket)
{
	ToRoom();
	const auto& socket = sockets.sockets.at(sockets.order.back());
	EXPECT_EQ(socket.request.url, "wss://lobby.test/game/w1");
	ASSERT_EQ(socket.sent.size(), 1u);
	// The join gives the build id of the game to the server
	EXPECT_EQ(socket.sent[0].Text(),
	          R"({"build":")" + online::build_id::Own() + R"(","ticket":"v4.public.t","type":"room.join"})");
	// The network game joins for the front end: the server's land loads only after the start
	ASSERT_EQ(network.joins.size(), 1u);
	EXPECT_FALSE(network.joins[0].fromCommandLine);
	// A room of the lobby has no key: its certificate must come from an authority
	EXPECT_FALSE(network.joins[0].serverKey.has_value());
	EXPECT_EQ(lobby.ticketRoles, (std::vector<game_socket::Role> {game_socket::Role::God}));
	EXPECT_TRUE(frontEnd->IsJoined());
	EXPECT_FALSE(frontEnd->IsObserver());
	EXPECT_TRUE(lobby.watched.at("server-w1"));
	ASSERT_EQ(frontEnd->GetSeats().size(), 3u);
	ASSERT_NE(frontEnd->GetOwnSeat(), nullptr);
	EXPECT_EQ(frontEnd->GetOwnSeat()->god, 2);
	EXPECT_EQ(frontEnd->GetServerLand(), 0u);
	ASSERT_TRUE(frontEnd->GetConditions().has_value());
	// A server that gives no start has no picks: the game's default of 30 minutes shows, and no condition
	EXPECT_EQ(frontEnd->GetTimeLimit(), k_DefaultTimeLimitMinutes);
	EXPECT_TRUE(frontEnd->GetConditionPicks().empty());
	// Back leaves the room and its channel, and the server gets the leave
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_FALSE(lobby.watched.at("server-w1"));
	EXPECT_EQ(network.leaves, 1);
	EXPECT_EQ(socket.sent.back().Text(), R"({"type":"room.leave"})");
	Step();
	EXPECT_EQ(sockets.Count(), 0u);
}

TEST_F(FrontEndTest, TheRoomShowsTheTimeLimitAndTheConditionsThatTheServerPicked)
{
	// The game server is the host: its start gives the time limit and the winning conditions as the player joins
	ToRoom(game_socket::Start {
	    .land = "Online Maps/mpm_2p_1.txt",
	    .testbed = false,
	    .seed = 1,
	    .turn = 0,
	    .opening = {},
	    .godsRingMap = false,
	    .allComputerGods = false,
	    .aiSeed = std::nullopt,
	    .scenario = std::nullopt,
	    .timeLimit = 90,
	    .conditions = {{.condition = 14, .value = 100}, {.condition = 3, .value = 20}},
	    .names = {},
	    .gods = {},
	});
	EXPECT_EQ(frontEnd->GetTimeLimit(), 90u);
	EXPECT_EQ(frontEnd->GetConditionPicks().size(), 2u);
	EXPECT_EQ(ConditionLines(frontEnd->GetConditionPicks()), (std::vector<game_end::ConditionPick> {
	                                                             {.condition = game_end::Condition::TreesGrown, .value = 100},
	                                                             {.condition = game_end::Condition::HousesBuilt, .value = 20},
	                                                         }));
}

TEST_F(FrontEndTest, AStartWithNoTimeLimitShowsTheDefaultTimeLimit)
{
	ToRoom(game_socket::Start {});
	EXPECT_EQ(frontEnd->GetTimeLimit(), k_DefaultTimeLimitMinutes);
	EXPECT_TRUE(frontEnd->GetConditionPicks().empty());
}

TEST_F(FrontEndTest, ARefusedTicketShowsConnectionFailed)
{
	ToGameList();
	frontEnd->SelectGame(1);
	frontEnd->Join(u"");
	FakeLobby::Fail(lobby.ticket, LobbyErrorKind::Refused);
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_TRUE(network.joins.empty());
}

TEST_F(FrontEndTest, AServerBanShowsConnectionFailed)
{
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	auto done = std::move(lobby.ticket);
	done({.value = std::nullopt,
	      .error = {.kind = LobbyErrorKind::Refused, .status = 403, .detail = {}, .code = "banned_from_server"}});
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
	EXPECT_EQ(lobby.ticketRoles.size(), 1u);
}

TEST_F(FrontEndTest, AFullRoomIsJoinedAsAnObserver)
{
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	auto full = std::move(lobby.ticket);
	full({.value = std::nullopt,
	      .error = {.kind = LobbyErrorKind::Refused, .status = 409, .detail = {}, .code = "server_full"}});
	// The front end asks again, for an observer's ticket, with no message
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(lobby.ticketRoles, (std::vector<game_socket::Role> {game_socket::Role::God, game_socket::Role::Observer}));
	FakeLobby::Give(
	    lobby.ticket,
	    lobby_api::JoinTicket {.url = "wss://lobby.test/game/w1", .ticket = "v4.public.o", .expires = 0, .role = "observer"});
	sockets.Accept(sockets.order.back());
	Step();
	ServerJoins(game_socket::Role::Observer);
	EXPECT_EQ(frontEnd->GetBox(), Box::Room);
	EXPECT_TRUE(frontEnd->IsObserver());
	// A second full answer for the observer is a failure, not a loop
	frontEnd->Back();
	FakeLobby::Give(lobby.servers, lobby_api::ServerList {.servers = lobby.known});
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	full = std::move(lobby.ticket);
	full({.value = std::nullopt,
	      .error = {.kind = LobbyErrorKind::Refused, .status = 409, .detail = {}, .code = "server_full"}});
	auto again = std::move(lobby.ticket);
	again({.value = std::nullopt,
	       .error = {.kind = LobbyErrorKind::Refused, .status = 409, .detail = {}, .code = "server_full"}});
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
}

TEST_F(FrontEndTest, AStartedGameIsJoinedAsAnObserverWhenTheAccountHasNoGodInIt)
{
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	auto started = std::move(lobby.ticket);
	started({.value = std::nullopt,
	         .error = {.kind = LobbyErrorKind::Refused, .status = 409, .detail = {}, .code = "game_started"}});
	// The front end asks again, for an observer's ticket, with no message
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(lobby.ticketRoles, (std::vector<game_socket::Role> {game_socket::Role::God, game_socket::Role::Observer}));
	// The lobby also refuses the observer: the join fails, with no loop
	// NOLINTNEXTLINE(clang-analyzer-cplusplus.Move): the callback is taken once in this test
	auto again = std::move(lobby.ticket);
	again({.value = std::nullopt,
	       .error = {.kind = LobbyErrorKind::Refused, .status = 409, .detail = {}, .code = "game_started"}});
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
}

TEST_F(FrontEndTest, TheServerRefusesAnAccountThatIsInTheRoom)
{
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	FakeLobby::Give(lobby.ticket, lobby_api::JoinTicket {
	                                  .url = "wss://lobby.test/game/w1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	sockets.Accept(sockets.order.back());
	Step();
	sockets.ServerText(sockets.order.back(), game_socket::ToJson(game_socket::Refused {.reason = "already"}));
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::AlreadyInRoom);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_FALSE(frontEnd->IsBusy());
}

TEST_F(FrontEndTest, AJoinThatTheServerRefusesForABanShowsConnectionFailed)
{
	// The game server refuses the join of a banned god with a kick. The player was not in the room, so the game shows
	// the failed join, as the channel of a host refuses a banned player.
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	FakeLobby::Give(lobby.ticket, lobby_api::JoinTicket {
	                                  .url = "wss://lobby.test/game/w1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	sockets.Accept(sockets.order.back());
	Step();
	sockets.ServerText(sockets.order.back(), game_socket::ToJson(game_socket::Refused {.reason = "kicked"}));
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_FALSE(frontEnd->IsBusy());
}

TEST_F(FrontEndTest, ASocketThatNeverOpensShowsConnectionFailed)
{
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	FakeLobby::Give(lobby.ticket, lobby_api::JoinTicket {
	                                  .url = "wss://lobby.test/game/w1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	sockets.End(sockets.order.back(), {.end = online::WebSocketEnd::Network, .code = 0, .httpStatus = 0});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
}

TEST_F(FrontEndTest, AnAccountWithNoEmailIsSentToTheAccountPage)
{
	Make();
	frontEnd->Next();
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	lobby.emailRequired = true;
	FakeLobby::Give(lobby.login, *lobby.account);
	// The lobby would refuse the list: the box stays on the login
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::EmailRequired);
	EXPECT_EQ(ButtonsOf(Message::EmailRequired), MessageButtons::YesNo);
	EXPECT_FALSE(lobby.servers);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Yes);
	EXPECT_EQ(opened, (std::vector<std::string> {"https://lobby.test/account/"}));
}

TEST_F(FrontEndTest, TheEventsOfTheLobbyRoomGiveTheirNotices)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	frontEnd->SelectLobby("d1");
	frontEnd->JoinSelectedLobby();
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
	// The room as it opens gives no notice
	frontEnd->Update();
	EXPECT_TRUE(notices.empty());

	constexpr online::lobby::LobbyNotice k_Sound {.sound = true, .flash = false};
	constexpr online::lobby::LobbyNotice k_SoundAndFlash {.sound = true, .flash = true};
	lobbySessions->MemberJoins({.id = 34, .name = "Dave"}, 4);
	frontEnd->Update();
	lobbySessions->MemberReady(34);
	frontEnd->Update();
	lobbySessions->StartCountdown();
	frontEnd->Update();
	lobbySessions->KickPlayer();
	frontEnd->Update();
	frontEnd->Update();
	EXPECT_EQ(notices, (std::vector<online::lobby::LobbyNotice> {k_Sound, k_Sound, k_SoundAndFlash, k_SoundAndFlash}));
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
}

TEST_F(FrontEndTest, ALostLobbySessionGoesBackToTheLogin)
{
	ToRoom();
	// The lobby ended the session, for example for a ban
	lobby.account.reset();
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
	EXPECT_EQ(network.leaves, 1);
}

TEST_F(FrontEndTest, TheSiteLobbyAsksTheSiteWithNoConnectionBox)
{
	lobby.siteSignIn = true;
	Make(false, FrontEndStart::SiteLobby);
	// The front end opens at the login box and asks the site at once
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(lobby.siteAsks, 1);
	EXPECT_TRUE(frontEnd->IsBusy());
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	lobby.fromSite = true;
	FakeLobby::Give(lobby.site, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_TRUE(lobby.servers);
	// Back skips the login box of the site's session and leaves the front end
	frontEnd->Back();
	EXPECT_TRUE(frontEnd->TakeLeft());
	EXPECT_FALSE(lobby.watchingServers);
}

TEST_F(FrontEndTest, TheSiteLobbyAsksTheSiteAgainWhenTheLobbyClientWasBusy)
{
	lobby.siteSignIn = true;
	Make(false, FrontEndStart::SiteLobby);
	// The lobby client continues a stored session at the start of the game
	FakeLobby::Fail(lobby.site, LobbyErrorKind::Busy);
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(lobby.siteAsks, 1);
	frontEnd->Update();
	EXPECT_EQ(lobby.siteAsks, 2);
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	lobby.fromSite = true;
	FakeLobby::Give(lobby.site, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	// A refusal of the site does not ask again
	frontEnd->Update();
	EXPECT_EQ(lobby.siteAsks, 2);
}

TEST_F(FrontEndTest, TheSiteLobbyGoesToTheLobbyListWithASession)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	Make(false, FrontEndStart::SiteLobby);
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	EXPECT_EQ(lobby.siteAsks, 0);
	// The session of the start of the game has no push channel: the front end continues it with the channel open
	EXPECT_EQ(lobby.resumes, 1);
	EXPECT_FALSE(frontEnd->TakeLeft());
	frontEnd->Back();
	EXPECT_TRUE(frontEnd->TakeLeft());
}

TEST_F(FrontEndTest, TheSiteLobbyWithNoSiteSessionKeepsTheLoginBox)
{
	lobby.siteSignIn = true;
	Make(false, FrontEndStart::SiteLobby);
	FakeLobby::Fail(lobby.site, LobbyErrorKind::NotLoggedIn);
	EXPECT_FALSE(frontEnd->IsBusy());
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	// A login with a password goes to the list, and the list goes back to the login box
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::GameList);
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_FALSE(frontEnd->TakeLeft());
	frontEnd->Back();
	EXPECT_TRUE(frontEnd->TakeLeft());
}

TEST_F(FrontEndTest, TheSiteLobbyGoesToTheLoginBoxWhenTheLobbyEndsTheSession)
{
	lobby.siteSignIn = true;
	Make(false, FrontEndStart::SiteLobby);
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	lobby.fromSite = true;
	FakeLobby::Give(lobby.site, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::GameList);
	lobby.account.reset();
	frontEnd->Update();
	// The box tells the player, over the login box and not over a box of the connections
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::ConnectionFailed);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_FALSE(frontEnd->TakeLeft());
	frontEnd->Back();
	EXPECT_TRUE(frontEnd->TakeLeft());
}

TEST_F(FrontEndTest, TheSiteLobbyWithNoLobbyTellsThePlayerAndCloses)
{
	lobby.configured = false;
	Make(false, FrontEndStart::SiteLobby);
	EXPECT_EQ(frontEnd->GetMessage(), Message::NoConnections);
	EXPECT_FALSE(frontEnd->TakeLeft());
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_TRUE(frontEnd->TakeLeft());
}

TEST_F(FrontEndTest, ASignInOnTheSiteGoesToTheGameListWithNoLogin)
{
	Make();
	lobby.siteSignIn = true;
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	// The login box waits for the site, and the player types nothing
	EXPECT_EQ(lobby.siteAsks, 1);
	EXPECT_TRUE(frontEnd->IsBusy());
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	lobby.fromSite = true;
	FakeLobby::Give(lobby.site, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_TRUE(lobby.servers);
	EXPECT_FALSE(lobby.login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	// Back skips the login box of a session of the site, and Next goes to the list again
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::FindGames);
	frontEnd->Next();
	EXPECT_EQ(lobby.siteAsks, 2);
	FakeLobby::Give(lobby.site, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
}

TEST_F(FrontEndTest, NobodySignedInOnTheSiteLeavesTheLoginBox)
{
	Make();
	lobby.siteSignIn = true;
	frontEnd->Next();
	frontEnd->Next();
	FakeLobby::Fail(lobby.site, LobbyErrorKind::NotLoggedIn);
	EXPECT_FALSE(frontEnd->IsBusy());
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	// The name and the password still work
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	// A session of a password keeps the login box on Back
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
}

TEST_F(FrontEndTest, BackDuringTheSignInOnTheSiteDropsItsAnswer)
{
	Make();
	lobby.siteSignIn = true;
	frontEnd->Next();
	frontEnd->Next();
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::FindGames);
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.site, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::FindGames);
	EXPECT_FALSE(lobby.servers);
}

TEST_F(FrontEndTest, ASiteAccountWithNoEmailIsSentToTheAccountPage)
{
	Make();
	lobby.siteSignIn = true;
	frontEnd->Next();
	frontEnd->Next();
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	lobby.emailRequired = true;
	FakeLobby::Give(lobby.site, *lobby.account);
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(frontEnd->GetMessage(), Message::EmailRequired);
	EXPECT_FALSE(lobby.servers);
}

TEST_F(FrontEndTest, TheDesktopDoesNotAskTheSite)
{
	Make();
	frontEnd->Next();
	frontEnd->Next();
	EXPECT_EQ(frontEnd->GetBox(), Box::Login);
	EXPECT_EQ(lobby.siteAsks, 0);
	EXPECT_FALSE(frontEnd->IsBusy());
}

TEST_F(FrontEndTest, TheStartGivesTheSessionToTheNetworkGame)
{
	ToRoom();
	frontEnd->Next();
	frontEnd->SetReady(true);
	sockets.ServerText(sockets.order.back(),
	                   game_socket::ToJson(game_socket::Start {
	                       .land = {}, .testbed = true, .seed = 3, .turn = 0, .opening = {}, .godsRingMap = false}));
	Step();
	EXPECT_TRUE(frontEnd->IsStarted());
	// The front end closes, and the network game keeps the socket for the game
	frontEnd.reset();
	EXPECT_EQ(network.leaves, 0);
	EXPECT_EQ(sockets.Count(), 1u);
	EXPECT_EQ(network.session.GetState(), online::NetworkSession::State::Playing);
}

TEST_F(FrontEndTest, TheRoomChatUsesTheServersChannel)
{
	ToRoom();
	// The own line shows at once, cut to the chat box's length, and goes to the room's channel
	frontEnd->SendChat(std::u16string(300, u'a'));
	EXPECT_EQ(lobby.chatChannel, "server-w1");
	EXPECT_EQ(lobby.chatText.size(), 254u);
	ASSERT_EQ(frontEnd->GetChat().size(), 1u);
	EXPECT_EQ(frontEnd->GetChat()[0].text, u"Alice> " + std::u16string(254, u'a'));
	EXPECT_EQ(frontEnd->GetChat()[0].colour, OwnLineColour());
	// The lobby sends the line back to the sender too: the game leaves that copy out
	lobby.Event("chat.line",
	            R"({"channel":"server-w1","from":{"id":7,"name":"Alice"},"text":")" + std::string(254, 'a') + R"("})");
	lobby.Event("chat.line", R"({"channel":"server-w1","from":{"id":3,"name":"Bob"},"text":"hello"})");
	// A line of another channel is not the room's
	lobby.Event("chat.line", R"({"channel":"lobby","from":{"id":3,"name":"Bob"},"text":"elsewhere"})");
	const auto& chat = frontEnd->GetChat();
	ASSERT_EQ(chat.size(), 2u);
	EXPECT_EQ(chat[1].text, u"Bob: hello");
	EXPECT_EQ(chat[1].colour, glm::vec4(1.0f));
}

TEST_F(FrontEndTest, TheInternetRoomChatSendsAPrivateLineToThePickedPlayer)
{
	ToRoom();
	lobby.Event("room.changed", R"({"server":"w1","gamemode":"openstaging","players":[)"
	                            R"({"account":{"id":7,"name":"Alice"},"role":"god","clan":null},)"
	                            R"({"account":{"id":3,"name":"Bob"},"role":"god","clan":null}]})");
	ASSERT_EQ(frontEnd->GetSeats().size(), 2u);
	// A pick of Bob makes the line private to Bob. The own line shows at once.
	frontEnd->ShowSeat(1);
	frontEnd->SendChat(u"psst");
	EXPECT_EQ(lobby.chatSends, 1);
	EXPECT_EQ(lobby.chatChannel, "server-w1");
	EXPECT_EQ(lobby.chatTo, std::optional<int64_t>(3));
	ASSERT_EQ(frontEnd->GetChat().size(), 1u);
	EXPECT_EQ(frontEnd->GetChat()[0].text, u"Alice> psst");
	// The lobby sends the private line back to the sender too: the game leaves that copy out
	lobby.Event("chat.line",
	            R"({"channel":"server-w1","from":{"id":7,"name":"Alice"},"text":"psst","to":{"id":3,"name":"Bob"}})");
	EXPECT_EQ(frontEnd->GetChat().size(), 1u);
	// A private line from Bob is light red. A private line from the player self shows as an own line.
	lobby.Event("chat.line",
	            R"({"channel":"server-w1","from":{"id":3,"name":"Bob"},"text":"hi","to":{"id":7,"name":"Alice"}})");
	lobby.Event("chat.line",
	            R"({"channel":"server-w1","from":{"id":7,"name":"Alice"},"text":"me","to":{"id":7,"name":"Alice"}})");
	const auto& chat = frontEnd->GetChat();
	ASSERT_EQ(chat.size(), 3u);
	EXPECT_EQ(chat[1].text, u"Bob: hi");
	EXPECT_EQ(chat[1].colour, glm::vec4(1.0f, 200.0f / 255.0f, 200.0f / 255.0f, 1.0f));
	EXPECT_EQ(chat[2].text, u"Alice> me");
	EXPECT_EQ(chat[2].colour, OwnLineColour());
	// With no pick, the line goes to all again
	frontEnd->ShowSeat(std::nullopt);
	frontEnd->SendChat(u"all");
	EXPECT_EQ(lobby.chatSends, 2);
	EXPECT_FALSE(lobby.chatTo.has_value());
	// The pick goes when its player leaves the room, and the line goes to all
	frontEnd->ShowSeat(1);
	lobby.Event("room.changed", R"({"server":"w1","gamemode":"openstaging","players":[)"
	                            R"({"account":{"id":7,"name":"Alice"},"role":"god","clan":null}]})");
	frontEnd->SendChat(u"gone");
	EXPECT_EQ(lobby.chatSends, 3);
	EXPECT_FALSE(lobby.chatTo.has_value());
}

TEST_F(FrontEndTest, TheRoomChatShowsTheOwnLineEvenIfTheLobbyDropsIt)
{
	ToRoom();
	frontEnd->SendChat(u"hello");
	// No line comes back from the lobby
	ASSERT_EQ(frontEnd->GetChat().size(), 1u);
	EXPECT_EQ(frontEnd->GetChat()[0].text, u"Alice> hello");
}

TEST_F(FrontEndTest, TheRoomChatSendsNoLineOfOnlySpaces)
{
	ToRoom();
	frontEnd->SendChat(u"   ");
	EXPECT_TRUE(lobby.chatChannel.empty());
	frontEnd->SendChat(u" a ");
	EXPECT_EQ(lobby.chatText, " a ");
}

TEST_F(FrontEndTest, TheLanRoomChatGoesThroughTheGameServer)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32)};
	lan.servers[0].players = {Player(0, "Bob", "god"), Player(0, "Eve", "observer"), Player(0, "Alice", "god")};
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	frontEnd->Update();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	const auto socket = sockets.order.back();
	sockets.Accept(socket);
	Step();
	ServerJoins();
	ASSERT_EQ(frontEnd->GetBox(), Box::Room);
	// The own line shows at once and goes to the room's game server, cut to the chat box's length; the lobby gets
	// nothing
	frontEnd->SendChat(std::u16string(300, u'a'));
	frontEnd->SendChat(u"   ");
	ASSERT_EQ(frontEnd->GetChat().size(), 1u);
	EXPECT_EQ(frontEnd->GetChat()[0].text, u"Alice> " + std::u16string(254, u'a'));
	EXPECT_EQ(frontEnd->GetChat()[0].colour, OwnLineColour());
	Step();
	const auto& sent = sockets.sockets.at(socket).sent;
	const auto isChat = [](const auto& frame) { return frame.Text().find("room.chat") != std::string::npos; };
	ASSERT_EQ(std::ranges::count_if(sent, isChat), 1);
	EXPECT_EQ(std::ranges::find_if(sent, isChat)->Text(), R"({"text":")" + std::string(254, 'a') + R"(","type":"room.chat"})");
	EXPECT_TRUE(lobby.chatChannel.empty());
	// The server sends the lines of the other players to all, in white
	sockets.ServerText(socket, game_socket::ToJson(game_socket::RoomChat {.from = "Bob", .text = "hello"}));
	sockets.ServerText(socket, game_socket::ToJson(game_socket::RoomChat {.from = "Eve", .text = "I watch"}));
	Step();
	const auto& chat = frontEnd->GetChat();
	ASSERT_EQ(chat.size(), 3u);
	EXPECT_EQ(chat[1].text, u"Bob: hello");
	EXPECT_EQ(chat[1].colour, glm::vec4(1.0f));
	EXPECT_EQ(chat[2].text, u"Eve: I watch");
	EXPECT_EQ(chat[2].colour, glm::vec4(1.0f));
	// Back leaves the room and its chat
	frontEnd->Back();
	EXPECT_TRUE(frontEnd->GetChat().empty());
}

TEST(MultiplayerRules, TheRoomChatColoursEachKindOfLine)
{
	// A line to all is white, and a private line is light red, also from an observer
	const auto all = ReceivedChatLine(u"Bob", u"hello", ChatPrivacy::Public, 1);
	EXPECT_EQ(all.text, u"Bob: hello");
	EXPECT_EQ(all.colour, glm::vec4(1.0f));
	const auto whisper = ReceivedChatLine(u"Eve", u"psst", ChatPrivacy::Private, 0);
	EXPECT_EQ(whisper.text, u"Eve: psst");
	EXPECT_EQ(whisper.colour, glm::vec4(1.0f, 200.0f / 255.0f, 200.0f / 255.0f, 1.0f));
	// A team line has the colour of the sender's god, halfway to white
	const auto team = ReceivedChatLine(u"Bob", u"attack", ChatPrivacy::Team, 1);
	EXPECT_EQ(team.text, u"Bob: attack");
	EXPECT_EQ(team.colour, glm::vec4(1.0f, 127.0f / 255.0f, 127.0f / 255.0f, 1.0f));
	// A sender who is not in the room: only the text, and a team line is light green
	const auto stranger = ReceivedChatLine(u"Zed", u"who?", ChatPrivacy::Team, std::nullopt);
	EXPECT_EQ(stranger.text, u"who?");
	EXPECT_EQ(stranger.colour, glm::vec4(200.0f / 255.0f, 1.0f, 200.0f / 255.0f, 1.0f));
	EXPECT_EQ(ReceivedChatLine(u"Zed", u"hi", ChatPrivacy::Public, std::nullopt).text, u"hi");
}

TEST(MultiplayerRules, HalfwayToWhiteRemovesTheFraction)
{
	EXPECT_EQ(HalfwayToWhite(0xFFFF0000u), 0xFFFF7F7Fu);
	EXPECT_EQ(HalfwayToWhite(0x00808080u), 0xFFBFBFBFu);
	EXPECT_EQ(HalfwayToWhite(0xFF010203u), 0xFF808081u);
	EXPECT_EQ(HalfwayToWhite(0xFFFFFFFFu), 0xFFFFFFFFu);
}

TEST(MultiplayerRules, ChatNamesAgreeWithNoCaseInTheFirst128Characters)
{
	EXPECT_TRUE(SameChatName(u"Alice", u"aLICE"));
	EXPECT_FALSE(SameChatName(u"Alice", u"Alicia"));
	EXPECT_TRUE(SameChatName(std::u16string(128, u'a') + u"x", std::u16string(128, u'A') + u"y"));
	const std::vector<std::u16string> names = {u"Bob", u"Eve", u"Alice"};
	EXPECT_EQ(FindChatName(names, u"eve"), 1u);
	EXPECT_EQ(FindChatName(names, u"Zed"), std::nullopt);
}

TEST(MultiplayerRules, ThePickSendsTheRoomChatLine)
{
	const std::vector<std::u16string> names = {u"Bob", u"Eve", u"Alice"};
	// Nothing picked: one line to all, and the own line
	const auto all = PlanRoomChat(names, u"Alice", std::nullopt, std::nullopt);
	EXPECT_TRUE(all.ownLine);
	EXPECT_EQ(all.sends, (std::vector<RoomChatSend> {RoomChatSend {}}));
	// A picked player: one private line with the name as the room has it
	const auto one = PlanRoomChat(names, u"Alice", u"bob", std::nullopt);
	EXPECT_TRUE(one.ownLine);
	EXPECT_EQ(one.sends, (std::vector<RoomChatSend> {RoomChatSend {.to = u"Bob", .team = false}}));
	// A picked name that is not in the room: one line to all
	EXPECT_EQ(PlanRoomChat(names, u"Alice", u"Zed", std::nullopt).sends, (std::vector<RoomChatSend> {RoomChatSend {}}));
	// A picked team: one team line to each player. The own line shows only when the player is in the team.
	const std::vector<std::u16string> withAlice = {u"Eve", u"Alice"};
	const auto ownTeam = PlanRoomChat(names, u"Alice", std::nullopt, std::span<const std::u16string>(withAlice));
	EXPECT_TRUE(ownTeam.ownLine);
	EXPECT_EQ(ownTeam.sends, (std::vector<RoomChatSend> {RoomChatSend {.to = u"Eve", .team = true},
	                                                     RoomChatSend {.to = u"Alice", .team = true}}));
	const std::vector<std::u16string> other = {u"Bob"};
	const auto otherTeam = PlanRoomChat(names, u"Alice", std::nullopt, std::span<const std::u16string>(other));
	EXPECT_FALSE(otherTeam.ownLine);
	EXPECT_EQ(otherTeam.sends, (std::vector<RoomChatSend> {RoomChatSend {.to = u"Bob", .team = true}}));
	// An empty team: no line and no own line
	const auto empty = PlanRoomChat(names, u"Alice", std::nullopt, std::span<const std::u16string>());
	EXPECT_FALSE(empty.ownLine);
	EXPECT_TRUE(empty.sends.empty());
}

TEST_F(FrontEndTest, TheLanRoomChatSendsAPrivateLineToThePickedPlayer)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32)};
	lan.servers[0].players = {Player(0, "Bob", "god"), Player(0, "Eve", "observer"), Player(0, "Alice", "god")};
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	frontEnd->Update();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	const auto socket = sockets.order.back();
	sockets.Accept(socket);
	Step();
	ServerJoins();
	ASSERT_EQ(frontEnd->GetBox(), Box::Room);
	const auto chatFrames = [this, socket] {
		std::vector<std::string> frames;
		for (const auto& frame : sockets.sockets.at(socket).sent)
		{
			if (frame.Text().find("room.chat") != std::string::npos)
			{
				frames.push_back(frame.Text());
			}
		}
		return frames;
	};
	// A pick of Eve makes the line private to Eve. The own line shows at once.
	frontEnd->ShowSeat(1);
	frontEnd->SendChat(u"psst");
	Step();
	ASSERT_EQ(chatFrames().size(), 1u);
	EXPECT_EQ(chatFrames()[0], R"({"text":"psst","to":"Eve","type":"room.chat"})");
	ASSERT_EQ(frontEnd->GetChat().size(), 1u);
	EXPECT_EQ(frontEnd->GetChat()[0].text, u"Alice> psst");
	// A private line from Bob is light red. A private line from the player self shows as an own line.
	sockets.ServerText(socket, game_socket::ToJson(game_socket::RoomChat {
	                               .from = "Bob", .text = "hi", .to = {}, .privateLine = true, .team = false}));
	sockets.ServerText(socket, game_socket::ToJson(game_socket::RoomChat {
	                               .from = "Alice", .text = "me", .to = {}, .privateLine = true, .team = false}));
	Step();
	const auto& chat = frontEnd->GetChat();
	ASSERT_EQ(chat.size(), 3u);
	EXPECT_EQ(chat[1].text, u"Bob: hi");
	EXPECT_EQ(chat[1].colour, glm::vec4(1.0f, 200.0f / 255.0f, 200.0f / 255.0f, 1.0f));
	EXPECT_EQ(chat[2].text, u"Alice> me");
	EXPECT_EQ(chat[2].colour, OwnLineColour());
	// With no pick, the line goes to all again
	frontEnd->ShowSeat(std::nullopt);
	frontEnd->SendChat(u"all");
	Step();
	ASSERT_EQ(chatFrames().size(), 2u);
	EXPECT_EQ(chatFrames()[1], R"({"text":"all","type":"room.chat"})");
}

TEST_F(FrontEndTest, TheChatPickFollowsItsPlayerAndGoesWithThePlayer)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32)};
	lan.servers[0].players = {Player(0, "Bob", "god"), Player(0, "Eve", "observer"), Player(0, "Alice", "god")};
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	frontEnd->Update();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	const auto socket = sockets.order.back();
	sockets.Accept(socket);
	Step();
	ServerJoins();
	ASSERT_EQ(frontEnd->GetBox(), Box::Room);
	frontEnd->ShowSeat(1);
	ASSERT_EQ(frontEnd->GetShownSeat(), 1u);
	// Bob leaves: the pick stays on Eve, who is now first
	lan.servers[0].players = {Player(0, "Eve", "observer"), Player(0, "Alice", "god")};
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetShownSeat(), 0u);
	// Eve leaves: the pick goes
	lan.servers[0].players = {Player(0, "Alice", "god")};
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetShownSeat(), std::nullopt);
}

TEST_F(FrontEndTest, TheNamesOfTheSeatsGoToTheServiceThatHidesNames)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32)};
	lan.servers[0].players = {Player(0, "Bob", "god"), Player(0, "Eve", "observer"), Player(0, "Alice", "god")};
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	frontEnd->Update();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	sockets.Accept(sockets.order.back());
	Step();
	ServerJoins();
	ASSERT_EQ(frontEnd->GetBox(), Box::Room);
	EXPECT_NE(std::ranges::find(hidden, "Bob"), hidden.end());
	EXPECT_NE(std::ranges::find(hidden, "Eve"), hidden.end());
	EXPECT_NE(std::ranges::find(hidden, "Alice"), hidden.end());

	// A player that comes into the LAN room goes to the service too
	lan.servers[0].players.push_back(Player(0, "Dan", "god"));
	frontEnd->Update();
	EXPECT_NE(std::ranges::find(hidden, "Dan"), hidden.end());
}

TEST_F(FrontEndTest, ThePlayersOfTheOtherLanGamesInTheListGoToTheServiceThatHidesNames)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32), Server("l2", "Other game", 1, 32)};
	lan.servers[0].players = {Player(0, "Bob", "god")};
	lan.servers[1].players = {Player(0, "Eve", "god"), Player(0, "Fay", "observer")};
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	ASSERT_EQ(frontEnd->GetBox(), Box::GameList);
	frontEnd->Update();
	for (const auto* name : {"Bob", "Eve", "Fay"})
	{
		EXPECT_NE(std::ranges::find(hidden, name), hidden.end()) << name;
	}

	// A game that appears later goes to the service too
	lan.servers.push_back(Server("l3", "Third game", 1, 32));
	lan.servers[2].players = {Player(0, "Gus", "god")};
	frontEnd->Update();
	EXPECT_NE(std::ranges::find(hidden, "Gus"), hidden.end());
}

TEST_F(FrontEndTest, TheNamesOfTheSeatsOfAnInternetRoomGoToTheService)
{
	ToRoom();
	ASSERT_FALSE(frontEnd->GetSeats().empty());
	for (const auto& seat : frontEnd->GetSeats())
	{
		EXPECT_NE(std::ranges::find(hidden, seat.account.name), hidden.end());
	}
}

TEST(MultiplayerRules, AChatLineNeedsACharacterAboveTheSpace)
{
	EXPECT_TRUE(HasChatText(u"a"));
	EXPECT_TRUE(HasChatText(u"  .  "));
	EXPECT_FALSE(HasChatText(u""));
	EXPECT_FALSE(HasChatText(u"    "));
	EXPECT_FALSE(HasChatText(u"\t\n"));
}

TEST_F(FrontEndTest, RoomChangesUpdateTheSeats)
{
	ToRoom();
	lobby.Event(
	    "room.changed",
	    R"({"server":"w1","gamemode":"openstaging","players":[{"account":{"id":7,"name":"Alice"},"role":"god","clan":null}]})");
	ASSERT_EQ(frontEnd->GetSeats().size(), 1u);
	EXPECT_EQ(frontEnd->GetOwnSeat()->god, 1);
	EXPECT_EQ(frontEnd->GetRoomServer()->numplayers, 1);
}

TEST_F(FrontEndTest, UseThisClan)
{
	ToRoom();
	FakeLobby::Give(lobby.myClans, lobby_api::ClanList {.clans = {{.id = 4, .name = "The Clan", .points = 0.0}}});
	ASSERT_EQ(frontEnd->GetMyClans().size(), 1u);
	frontEnd->ShowClan(0);
	EXPECT_EQ(lobby.clanAsked, 4);
	FakeLobby::Give(lobby.clan, lobby_api::ClanDetails {.id = 4, .name = "The Clan"});
	ASSERT_TRUE(frontEnd->GetShownClan().has_value());
	frontEnd->UseShownClan();
	EXPECT_EQ(lobby.useClanServer, "w1");
	EXPECT_EQ(lobby.useClanId, 4);
	FakeLobby::Give(lobby.useClan,
	                lobby_api::UsedClan {.clan = lobby_api::ClanRef {.id = 4, .name = "The Clan", .role = "leader"}});
	EXPECT_EQ(frontEnd->GetUsedClan(), 4);
	// The game asks for the clan creature of the clan that the lobby accepted
	ASSERT_FALSE(clanCreature.used.empty());
	EXPECT_EQ(clanCreature.used.back(), 4);
	frontEnd->UseNoClan();
	EXPECT_FALSE(lobby.useClanId.has_value());
	FakeLobby::Give(lobby.useClan, lobby_api::UsedClan {});
	EXPECT_FALSE(frontEnd->GetUsedClan().has_value());
	EXPECT_FALSE(clanCreature.used.back().has_value());
}

TEST_F(FrontEndTest, PlayerDetailsAskTheLobbyOneTimeForThePickedPlayer)
{
	ToRoom();
	// A pick on another tab asks for nothing
	frontEnd->ShowSeat(0);
	EXPECT_TRUE(lobby.detailsAsked.empty());
	frontEnd->SelectTab(RoomTab::PlayerDetails);
	EXPECT_TRUE(frontEnd->GetShownDetails().empty());
	frontEnd->ShowSeat(0);
	const auto picked = frontEnd->GetSeats()[0].account.id;
	ASSERT_EQ(lobby.detailsAsked, (std::vector<int64_t> {picked}));
	EXPECT_EQ(lobby.detailsVersion, k_GameVersion);
	FakeLobby::Give(lobby.details, lobby_api::PlayerDetailLines {
	                                   .lines = {{.label = "Points", .value = "12"}, {.label = "Country", .value = "gb"}}});
	const auto shown = frontEnd->GetShownDetails();
	ASSERT_EQ(shown.size(), 2u);
	EXPECT_EQ(PlayerDetailLines(shown), (std::vector<std::u16string> {u"Points:12", u"Country:gb"}));
	// The game keeps the lines: a second pick of the same player does not ask again
	frontEnd->ShowSeat(std::nullopt);
	frontEnd->ShowSeat(0);
	EXPECT_EQ(lobby.detailsAsked.size(), 1u);
	EXPECT_EQ(frontEnd->GetShownDetails().size(), 2u);
}

TEST_F(FrontEndTest, PlayerDetailsShowTheOwnLinesWithNoPickAndNothingAfterAFailure)
{
	ToRoom();
	frontEnd->SelectTab(RoomTab::PlayerDetails);
	const auto seats = frontEnd->GetSeats();
	const auto own = static_cast<size_t>(frontEnd->GetOwnSeat() - seats.data());
	std::vector<size_t> others;
	for (size_t seat = 0; seat < seats.size(); ++seat)
	{
		if (seat != own)
		{
			others.push_back(seat);
		}
	}
	ASSERT_EQ(others.size(), 2u);
	frontEnd->ShowSeat(own);
	FakeLobby::Give(lobby.details, lobby_api::PlayerDetailLines {.lines = {{.label = "Points", .value = "3"}}});
	frontEnd->ShowSeat(others[0]);
	FakeLobby::Fail(lobby.details, LobbyErrorKind::Network);
	EXPECT_TRUE(frontEnd->GetShownDetails().empty());
	// With no pick, the tab shows the player's own lines
	frontEnd->ShowSeat(std::nullopt);
	EXPECT_EQ(PlayerDetailLines(frontEnd->GetShownDetails()), (std::vector<std::u16string> {u"Points:3"}));
	// An answer that comes after the player left the room changes nothing
	frontEnd->ShowSeat(others[1]);
	frontEnd->Back();
	FakeLobby::Give(lobby.details, lobby_api::PlayerDetailLines {.lines = {{.label = "Points", .value = "9"}}});
	EXPECT_TRUE(frontEnd->GetShownDetails().empty());
	EXPECT_EQ(lobby.detailsAsked.size(), 3u);
}

TEST_F(FrontEndTest, ThePlayerOfALobbyGameIsReadyInTheRoomOfTheGameServerAfterTheJoin)
{
	// The fake service of the testbed gives the room of the lobby session
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyList);
	frontEnd->OpenCreateLobby();
	frontEnd->SubmitCreateLobby();
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyRoom);

	// The countdown ends and the lobby gives the room a game server: the front end joins it with the room's ticket
	lobbySessions->StartCountdown();
	lobbySessions->AssignGame(
	    "game-1",
	    lobby_api::JoinTicket {.url = "wss://lobby.test/game/s1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	frontEnd->Update();
	ASSERT_FALSE(sockets.order.empty());
	ASSERT_EQ(network.joins.size(), 1u);
	EXPECT_EQ(network.joins.back().ticket, "v4.public.t");
	sockets.Accept(sockets.order.back());
	Step();
	const auto& socket = sockets.sockets.at(sockets.order.back());
	const auto readyFrame = std::string(R"({"ready":true,"type":"room.ready"})");
	EXPECT_TRUE(std::ranges::none_of(socket.sent, [&](const auto& frame) { return frame.Text() == readyFrame; }));

	// The server lets the player in: the player was ready in the lobby, so the player is ready in the room of the game
	// server, which starts only when each god in it is ready. The room of the session stays on its box.
	ServerJoins();
	EXPECT_EQ(socket.sent.back().Text(), readyFrame);
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
}

TEST_F(FrontEndTest, AfterTheLeaveOfALobbyGameANewFrontEndShowsTheLobbyListAndAsksNoTicket)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	frontEnd->OpenCreateLobby();
	frontEnd->SubmitCreateLobby();
	frontEnd->Update();
	lobbySessions->StartCountdown();
	lobbySessions->AssignGame(
	    "game-1",
	    lobby_api::JoinTicket {.url = "wss://lobby.test/game/s1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	frontEnd->Update();
	ASSERT_EQ(network.joins.size(), 1u);
	sockets.Accept(sockets.order.back());
	Step();
	ServerJoins();

	// The player plays the game and leaves it with Leave Game: the game leaves the game server, then the lobby room
	network.Leave();
	lobbySessions->LeaveGame();
	ASSERT_NE(lobbySessions->Room(), nullptr);
	EXPECT_EQ(lobbySessions->Room()->Phase(), online::lobby::RoomPhase::Ended);

	// The front end opens again: the lobby list shows, and the game of the lobby gets no new join
	frontEnd.reset();
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Update();
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	EXPECT_EQ(network.joins.size(), 1u);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(lobbySessions->Room(), nullptr);
}

TEST_F(FrontEndTest, APlayerWhoHoldsAGodRejoinsItFromTheFirstLineOfTheList)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	lobbySessions->HoldGod(
	    lobby_api::JoinTicket {.url = "wss://lobby.test/game/s7", .ticket = "v4.public.back", .expires = 0, .role = "god"});
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyList);

	// The game is the first line and the list picks it
	const auto shown = frontEnd->GetShownLobbies();
	ASSERT_FALSE(shown.empty());
	EXPECT_EQ(shown.front().id, "d7");
	EXPECT_EQ(frontEnd->GetSelectedLobby(), "d7");
	EXPECT_EQ(gui::lobby_screens::ListButtonOf(frontEnd->GetSelectedSummary(), frontEnd->GetRejoinLobby()),
	          gui::lobby_screens::ListButton::Rejoin);

	// Another game that plays has no button, and Return does nothing for it
	frontEnd->SelectLobby("d4");
	frontEnd->JoinSelectedLobby();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	EXPECT_EQ(lobbySessions->Room(), nullptr);

	// Rejoin opens the room of the game, and the front end joins its game server with the ticket of the god
	frontEnd->SelectLobby("d7");
	frontEnd->JoinSelectedLobby();
	frontEnd->Update();
	ASSERT_NE(lobbySessions->Room(), nullptr);
	EXPECT_EQ(lobbySessions->Room()->Phase(), online::lobby::RoomPhase::InGame);
	ASSERT_EQ(network.joins.size(), 1u);
	EXPECT_EQ(network.joins.back().ticket, "v4.public.back");
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
}

TEST_F(FrontEndTest, AnObserverOfALobbyGameSendsNoReady)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	frontEnd->OpenCreateLobby();
	frontEnd->SubmitCreateLobby();
	frontEnd->Update();
	lobbySessions->AssignGame(
	    "game-1",
	    lobby_api::JoinTicket {.url = "wss://lobby.test/game/s1", .ticket = "v4.public.t", .expires = 0, .role = "observer"});
	frontEnd->Update();
	ASSERT_FALSE(sockets.order.empty());
	sockets.Accept(sockets.order.back());
	Step();
	ServerJoins(game_socket::Role::Observer);
	const auto& socket = sockets.sockets.at(sockets.order.back());
	EXPECT_TRUE(std::ranges::none_of(socket.sent,
	                                 [](const auto& frame) { return frame.Text().find("room.ready") != std::string::npos; }));
}

TEST_F(FrontEndTest, ReadyShowsNoBoxAndTheTickTakesItAway)
{
	ToRoom();
	frontEnd->Next();
	EXPECT_EQ(frontEnd->GetBox(), Box::Conditions);
	frontEnd->SetReady(true);
	EXPECT_TRUE(frontEnd->IsReady());
	// The game shows no box while the player waits for the start
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	const auto& socket = sockets.sockets.at(sockets.order.back());
	EXPECT_EQ(socket.sent.back().Text(), R"({"ready":true,"type":"room.ready"})");
	// The tick of the Ready box takes the Ready away
	frontEnd->SetReady(false);
	EXPECT_FALSE(frontEnd->IsReady());
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(socket.sent.back().Text(), R"({"ready":false,"type":"room.ready"})");
}

TEST_F(FrontEndTest, TheServerGoingSendsThePlayerToTheList)
{
	ToRoom();
	sockets.End(sockets.order.back(), {.end = online::WebSocketEnd::ClosedByServer, .code = 1000, .httpStatus = 0});
	Step();
	// The session tries to come back to the server for its time, then gives up
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	network.now += 6LL * 60 * 1'000'000;
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::HostLeft);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
}

TEST_F(FrontEndTest, TheLanListComesFromTheSearch)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32)};
	lan.servers[0].url = "wss://192.168.1.5/game/l1";
	lan.servers[0].key = "000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f";
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_EQ(lan.starts, 1);
	frontEnd->Update();
	EXPECT_EQ(lan.polls, 1);
	ASSERT_EQ(frontEnd->GetGames().size(), 1u);
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	// The join takes the key of the server's own certificate from the answer of the search
	ASSERT_EQ(network.joins.size(), 1u);
	ASSERT_TRUE(network.joins[0].serverKey.has_value());
	EXPECT_EQ(online::server_key::HexOf(*network.joins[0].serverKey), lan.servers[0].key);
	// On the LAN there is no ticket: the profile's name goes in the join
	ASSERT_FALSE(sockets.order.empty());
	sockets.Accept(sockets.order.back());
	Step();
	EXPECT_EQ(sockets.sockets.at(sockets.order.back()).sent[0].Text(),
	          R"({"build":")" + online::build_id::Own() + R"(","name":"Alice","type":"room.join"})");
	ServerJoins();
	EXPECT_EQ(frontEnd->GetBox(), Box::Room);
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	frontEnd->Back();
	EXPECT_EQ(frontEnd->GetBox(), Box::FindGames);
	EXPECT_EQ(lan.stops, 1);
}

TEST_F(FrontEndTest, TheLanRoomFollowsTheAnswersOfItsServer)
{
	Make(true);
	lan.servers = {Server("l1", "LAN game", 1, 32)};
	lan.servers[0].players = {Player(0, "Bob", "god")};
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Lan);
	frontEnd->Next();
	frontEnd->Update();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	sockets.Accept(sockets.order.back());
	Step();
	ServerJoins();
	ASSERT_EQ(frontEnd->GetBox(), Box::Room);
	ASSERT_EQ(frontEnd->GetSeats().size(), 1u);
	EXPECT_EQ(frontEnd->GetOwnSeat(), nullptr);
	// The next answer of the server has the player in the room
	lan.servers[0].players.push_back(Player(0, "Alice", "god"));
	lan.servers[0].numplayers = 2;
	const auto polls = lan.polls;
	frontEnd->Update();
	EXPECT_EQ(lan.polls, polls + 1);
	ASSERT_EQ(frontEnd->GetSeats().size(), 2u);
	ASSERT_NE(frontEnd->GetOwnSeat(), nullptr);
	EXPECT_EQ(frontEnd->GetOwnSeat()->god, 2);
	EXPECT_EQ(frontEnd->GetRoomServer()->numplayers, 2);
}

TEST_F(FrontEndTest, TheListenerGoesWithTheFrontEnd)
{
	Make();
	frontEnd.reset();
	EXPECT_EQ(lobby.removed, (std::vector<uint32_t> {1}));
}

using openblack::test_colour::Difference;
using openblack::test_colour::Luminance;

TEST(MultiplayerRules, The32GodsHaveDistinctReadableChatColours)
{
	// Each pair of the 32 gods, the observers' grey and the player's own lines differ clearly
	std::vector<uint32_t> colours;
	for (int32_t god = 1; god <= k_MostGods; ++god)
	{
		EXPECT_EQ(GodColourBits(god) >> 24u, 0xFFu) << "god " << god;
		colours.push_back(GodColourBits(god));
	}
	colours.push_back(GodColourBits(0));
	colours.push_back(OwnLineColourBits());
	constexpr double k_LeastDifference = 25.0;
	for (size_t i = 0; i < colours.size(); ++i)
	{
		for (size_t j = i + 1; j < colours.size(); ++j)
		{
			EXPECT_GE(Difference(colours[i], colours[j]), k_LeastDifference) << std::hex << colours[i] << " and " << colours[j];
		}
	}
	// Gods 5 to 32 are bright enough to read on the dark chat box: a contrast of 4.5 to 1 or more with black
	for (int32_t god = 5; god <= k_MostGods; ++god)
	{
		const auto contrast = (Luminance(GodColourBits(god)) + 0.05) / 0.05;
		EXPECT_GE(contrast, 4.5) << "god " << god;
	}
}

TEST(MultiplayerRules, TheRoomAndTheLandShowGodsThreeAndFourInOtherColours)
{
	// Nobody picks a colour: the god's slot gives it. The room shows a god in the colour of its team, and the land shows
	// it in the colour of its player. The network lands have the land number 0, so the land takes the colours of the
	// players as they are. Gods 1 and 2 are red and green in both. God 3 is blue in the room but magenta on the land,
	// and god 4 is yellow in the room but cyan on the land, as in the game (vanilla-bugs 478).
	constexpr int32_t k_NetworkLand = 0;
	const auto onLand = [](int32_t god) {
		return openblack::player_colour::OnLand(static_cast<openblack::PlayerNames>(god - 1), k_NetworkLand);
	};
	EXPECT_EQ(GodColourBits(1), 0xFFFF0000u);
	EXPECT_EQ(onLand(1), 0xFFFF4646u);
	EXPECT_EQ(GodColourBits(2), 0xFF00FF00u);
	EXPECT_EQ(onLand(2), 0xFF47FF54u);
	EXPECT_EQ(GodColourBits(3), 0xFF0000FFu);
	EXPECT_EQ(onLand(3), 0xFFE347FFu);
	EXPECT_EQ(GodColourBits(4), 0xFFFFFF00u);
	EXPECT_EQ(onLand(4), 0xFF47F9FFu);
}

namespace
{

/// The text of a frame from the server to the player's last socket
void ServerSends(test_fakes::FakeWebSocketClient& sockets, const game_socket::Frame& frame)
{
	sockets.ServerText(sockets.order.back(), game_socket::ToJson(frame));
}

} // namespace

TEST_F(FrontEndTest, TheStepsOfTheStartShowTheGamesBoxes)
{
	ToRoom();
	frontEnd->Next();
	frontEnd->SetReady(true);
	const auto& socket = sockets.sockets.at(sockets.order.back());
	ServerSends(sockets, game_socket::StartQuery {.land = {}, .testbed = true, .checksum = 0});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::WaitingForTransfer);
	EXPECT_EQ(ButtonsOf(Message::WaitingForTransfer), MessageButtons::None);
	EXPECT_EQ(socket.sent.back().Text(), R"({"checksum":0,"have":true,"type":"start.reply"})");
	ServerSends(sockets, game_socket::StartTransfer {});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::SendingStartData);
	EXPECT_EQ(ButtonsOf(Message::SendingStartData), MessageButtons::None);
	// The player of the test has no creature: an empty file goes to the server
	EXPECT_EQ(socket.sent.back().Text(), R"({"alignment":0.0,"file":"","type":"start.creature"})");
	ServerSends(sockets, game_socket::StartCreature {.slot = 1, .file = {}});
	ServerSends(sockets, game_socket::Start {.land = {}, .testbed = true, .seed = 3, .turn = 0, .opening = {}});
	Step();
	EXPECT_TRUE(frontEnd->IsStarted());
	EXPECT_EQ(network.session.StartCreatures().size(), 1u);
}

TEST_F(FrontEndTest, AStartThatAnotherPlayerCannotMakeShowsTheGamesText)
{
	ToRoom();
	frontEnd->Next();
	frontEnd->SetReady(true);
	ServerSends(sockets, game_socket::StartQuery {.land = {}, .testbed = true, .checksum = 0});
	Step();
	ServerSends(sockets, game_socket::StartCancel {});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::OthersDownloading);
	EXPECT_EQ(ButtonsOf(Message::OthersDownloading), MessageButtons::Ok);
	// The player is still ready, and waits for the next start
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_TRUE(frontEnd->IsReady());
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
}

TEST_F(FrontEndTest, APlayerWithoutTheLandIsToldAndIsNotReady)
{
	ToRoom();
	frontEnd->Next();
	frontEnd->SetReady(true);
	// The test's network game reads no land: the player does not have it
	ServerSends(sockets, game_socket::StartQuery {.land = "Land1.txt", .testbed = false, .checksum = 9});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::StillDownloading);
	EXPECT_FALSE(frontEnd->IsReady());
	const auto& socket = sockets.sockets.at(sockets.order.back());
	EXPECT_EQ(socket.sent.back().Text(), R"({"checksum":0,"have":false,"type":"start.reply"})");
	// The stop of the start does not hide the player's own box
	ServerSends(sockets, game_socket::StartCancel {});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::StillDownloading);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(frontEnd->GetBox(), Box::Conditions);
}

TEST_F(FrontEndTest, APlayerWhoLeavesDuringTheStartTakesAwayItsBoxes)
{
	ToRoom();
	frontEnd->Next();
	frontEnd->SetReady(true);
	ServerSends(sockets, game_socket::StartQuery {.land = {}, .testbed = true, .checksum = 0});
	ServerSends(sockets, game_socket::StartTransfer {});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::SendingStartData);
	ServerSends(sockets, game_socket::StartStop {});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_TRUE(frontEnd->IsReady());
}

TEST_F(FrontEndTest, ARemovalFromTheRoomNamesTheServer)
{
	ToRoom();
	ServerSends(sockets, game_socket::Refused {.reason = "kicked"});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::KickedFromGame);
	EXPECT_EQ(frontEnd->GetMessageName(), u"Bob's game");
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
}

TEST_F(FrontEndTest, ABanOfTheRoomsServerTakesThePlayerOutOfTheRoom)
{
	ToRoom();
	// A ban of another server does nothing here
	lobby.Event("server.banned", R"({"server":{"id":"w2","name":"Fun"},"reason":"spam"})");
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	lobby.Event("server.banned", R"({"server":{"id":"w1","name":"Bob's game"},"reason":"spam"})");
	EXPECT_EQ(frontEnd->GetMessage(), Message::KickedFromGame);
	EXPECT_EQ(frontEnd->GetMessageName(), u"Bob's game");
	EXPECT_EQ(network.leaves, 1);
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
}

TEST_F(FrontEndTest, ThePickStaysOnItsGameWhenTheListChanges)
{
	ToGameList();
	frontEnd->SelectGame(1);
	// The first game goes from the list (servers.removed on the push channel)
	lobby.known.erase(lobby.known.begin());
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetSelectedGame(), 0u);
	// A new game comes before it
	lobby.known.insert(lobby.known.begin(), Server("w3", "New", 0, 2));
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetSelectedGame(), 1u);
	// The picked game goes
	lobby.known.erase(lobby.known.begin() + 1);
	frontEnd->Update();
	EXPECT_FALSE(frontEnd->GetSelectedGame().has_value());
}

namespace
{

/// The texts of the buttons, the check boxes and the tabs of the boxes. A control with no text has no name, and the
/// check below sees only the controls with a name.
TextDatabase ButtonTexts()
{
	constexpr std::array k_Names = {
	    u"HELP_TEXT_DIALOG_BACK",
	    u"HELP_TEXT_DIALOG_ADDITION_96",
	    u"HELP_TEXT_DIALOG_TATOOBACK",
	    u"HELP_TEXT_DIALOG_ADDITION_76",
	    u"HELP_TEXT_PATCH_09",
	    u"HELP_TEXT_DIALOG_ADDITION_104",
	    u"HELP_TEXT_DIALOG_ADDITION_105",
	    u"HELP_TEXT_DIALOG_ADDITION_142",
	    u"HELP_TEXT_DIALOG_ADDITION_49",
	    u"HELP_TEXT_MULTIPLAYER_TOCHAT",
	    u"HELP_TEXT_MULTIPLAYER_READY",
	    u"HELP_TEXT_PAUSE_STATS_126",
	    u"HELP_TEXT_PAUSE_STATS_127",
	    u"HELP_TEXT_PAUSE_STATS_128",
	    u"HELP_TEXT_DIALOG_ADDITION_110",
	};
	std::u16string script;
	for (const auto* name : k_Names)
	{
		// Each text is the end of its name, so that each control has a name of its own
		const std::u16string_view view(name);
		script.append(u"ADD_TEXT(1, N, \"").append(view).append(u"\", \"A").append(view.substr(10)).append(u"\")\n");
	}
	TextDatabase database;
	database.AddScript(gui::test::Utf16Script(script));
	return database;
}

/// The controls that act in the boxes, which are not in the frame of the box
std::vector<std::u16string> ControlsOutOfTheFrame(const MultiplayerBoxes& boxes)
{
	const auto frame = MultiplayerBoxes::FrameOf(boxes.GetFrontEnd()->GetBox());
	std::vector<std::u16string> outside;
	const auto controls = boxes.GetNamedControls();
	// Each box has Back at its bottom left
	EXPECT_TRUE(std::ranges::any_of(controls, [](const auto& control) { return control.name.starts_with(u"ADIALOG"); }));
	for (const auto& control : controls)
	{
		// The tabs of the game room stand on the top edge of the frame, out of it
		auto rect = control.rect;
		if (control.kind == "tab" && rect.max.y == frame.min.y)
		{
			rect.min.y = frame.min.y;
		}
		if (rect.min.x < frame.min.x || rect.min.y < frame.min.y || rect.max.x > frame.max.x || rect.max.y > frame.max.y)
		{
			outside.push_back(control.name);
		}
	}
	return outside;
}

} // namespace

TEST(MultiplayerBoxes, TheFrameOfEachBoxIsAsTallAsTheFrameOfTheGameRoom)
{
	// The game draws the frame of every box of the front end 40 below the box, as for a box with tabs
	EXPECT_EQ(MultiplayerBoxes::k_Box.min, glm::ivec2(10, 50));
	EXPECT_EQ(MultiplayerBoxes::k_Box.max, glm::ivec2(790, 590));
	EXPECT_EQ(MultiplayerBoxes::FrameOf(Box::GameList).max, MultiplayerBoxes::k_RoomBox.max);
	EXPECT_EQ(MultiplayerBoxes::FrameOf(Box::Conditions).max, MultiplayerBoxes::k_RoomBox.max);
}

TEST_F(FrontEndTest, EveryControlOfEachBoxIsInTheFrameOfTheBox)
{
	const auto texts = ButtonTexts();
	const auto font = gui::test::LoadFont();
	MultiplayerBoxes boxes {texts, font};

	// The boxes before the login
	Make();
	boxes.Open(std::move(frontEnd));
	EXPECT_EQ(boxes.GetFrontEnd()->GetBox(), Box::ChooseConnection);
	EXPECT_EQ(ControlsOutOfTheFrame(boxes), std::vector<std::u16string> {});
	boxes.GetFrontEnd()->Next();
	boxes.Update(0.0f);
	EXPECT_EQ(boxes.GetFrontEnd()->GetBox(), Box::FindGames);
	EXPECT_EQ(ControlsOutOfTheFrame(boxes), std::vector<std::u16string> {});
	boxes.GetFrontEnd()->SetLobbyKind(LobbyKind::Internet);
	boxes.GetFrontEnd()->Next();
	boxes.Update(0.0f);
	EXPECT_EQ(boxes.GetFrontEnd()->GetBox(), Box::Login);
	EXPECT_EQ(ControlsOutOfTheFrame(boxes), std::vector<std::u16string> {});

	// The game list
	ToGameList();
	boxes.Open(std::move(frontEnd));
	EXPECT_EQ(ControlsOutOfTheFrame(boxes), std::vector<std::u16string> {});

	// Each tab of the game room, then the conditions
	ToRoom();
	boxes.Open(std::move(frontEnd));
	for (size_t tab = 0; tab < k_RoomTabCount; ++tab)
	{
		boxes.GetFrontEnd()->SelectTab(static_cast<RoomTab>(tab));
		boxes.Update(0.0f);
		EXPECT_EQ(ControlsOutOfTheFrame(boxes), std::vector<std::u16string> {}) << "tab " << tab;
	}
	boxes.GetFrontEnd()->Next();
	boxes.Update(0.0f);
	EXPECT_EQ(boxes.GetFrontEnd()->GetBox(), Box::Conditions);
	EXPECT_EQ(ControlsOutOfTheFrame(boxes), std::vector<std::u16string> {});
}

TEST_F(FrontEndTest, NoControlOfTheGameListGoesUnderRefreshList)
{
	const auto texts = ButtonTexts();
	const auto font = gui::test::LoadFont();
	MultiplayerBoxes boxes {texts, font};
	ToGameList();
	boxes.Open(std::move(frontEnd));
	const auto check = [&boxes](std::string_view when) {
		const auto controls = boxes.GetNamedControls();
		const auto refresh = std::ranges::find(controls, std::u16string(u"APATCH_09"), &Dialog::NamedControl::name);
		ASSERT_NE(refresh, controls.end()) << when;
		const auto crosses = [](const DialogRect& a, const DialogRect& b) {
			return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
		};
		const auto rects = boxes.GetVisibleRects();
		// Only the button itself is in its place, on the default screen and on the screens of the looks
		EXPECT_EQ(std::ranges::count_if(rects, [&](const DialogRect& rect) { return crosses(rect, refresh->rect); }), 1)
		    << when;
		for (const auto& [width, height] : {std::pair {1280, 1024}, std::pair {1920, 1080}})
		{
			const auto space = FrontEndSpace(width, height);
			const auto onScreen = [&space](const DialogRect& rect) {
				return std::pair {space.ToScreen(glm::vec2(rect.min)), space.ToScreen(glm::vec2(rect.max))};
			};
			const auto [buttonMin, buttonMax] = onScreen(refresh->rect);
			const auto count = std::ranges::count_if(rects, [&](const DialogRect& rect) {
				const auto [min, max] = onScreen(rect);
				// NOLINTNEXTLINE(clang-analyzer-core.NullDereference): the bounds come from the rectangle of the lambda
				return min.x < buttonMax.x && buttonMin.x < max.x && min.y < buttonMax.y && buttonMin.y < max.y;
			});
			EXPECT_EQ(count, 1) << when << " " << width << "x" << height;
		}
	};
	check("no game picked");
	boxes.GetFrontEnd()->SelectGame(0);
	boxes.Update(0.0f);
	check("a game picked");
}

TEST(MultiplayerRules, PlayerDetailsShowTheLinesOfThePlayerDatabase)
{
	const std::array<PlayerDetail, 2> details {{{.label = u"Points", .value = u"12"}, {.label = u"Country", .value = u"gb"}}};
	EXPECT_EQ(PlayerDetailLines(details), (std::vector<std::u16string> {u"Points:12", u"Country:gb"}));
	EXPECT_TRUE(PlayerDetailLines({}).empty());
}

namespace
{
/// A BMP file of one white pixel, 24 bits a pixel
std::vector<uint8_t> WhitePixelBmp()
{
	std::vector<uint8_t> bmp(54 + 4, 0);
	const auto put32 = [&bmp](size_t at, uint32_t value) {
		for (size_t i = 0; i < 4; ++i)
		{
			bmp[at + i] = static_cast<uint8_t>(value >> (i * 8));
		}
	};
	bmp[0] = 'B';
	bmp[1] = 'M';
	put32(10, 54);
	put32(14, 40);
	put32(18, 1);
	put32(22, 1);
	bmp[26] = 1;
	bmp[28] = 24;
	bmp[54] = 0xFF;
	bmp[55] = 0xFF;
	bmp[56] = 0xFF;
	return bmp;
}

bool Inside(const DialogRect& inner, const DialogRect& outer)
{
	return inner.min.x >= outer.min.x && inner.min.y >= outer.min.y && inner.max.x <= outer.max.x && inner.max.y <= outer.max.y;
}

bool Crosses(const DialogRect& a, const DialogRect& b)
{
	return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
}
} // namespace

TEST_F(FrontEndTest, TheRoomsPicturesAreInTheFrameOfTheRoom)
{
	const auto texts = ButtonTexts();
	const auto font = gui::test::LoadFont();
	MultiplayerBoxes boxes {texts, font};
	std::vector<std::string> asked;
	boxes.SetThumbnailSource([&asked](const std::string& file) {
		asked.push_back(file);
		return std::make_shared<const land_thumbnail::LandThumbnail>(
		    land_thumbnail::LandThumbnail {.texture = nullptr, .side = 74, .description = "A land"});
	});
	ToRoom();
	boxes.Open(std::move(frontEnd));
	auto& room = *boxes.GetFrontEnd();
	const auto frame = MultiplayerBoxes::FrameOf(Box::Room);

	// The Landscape tab shows the thumbnail of the land picked, between the two lists
	room.SelectTab(RoomTab::Landscape);
	room.ShowLand(0);
	boxes.Update(0.0f);
	ASSERT_FALSE(asked.empty());
	EXPECT_EQ(asked.back(), room.GetLocalMaps()[0].file);
	ASSERT_EQ(boxes.GetPictureRects(), std::vector<DialogRect> {land_thumbnail::k_Place});
	EXPECT_TRUE(Inside(land_thumbnail::k_Place, frame));
	const auto rects = boxes.GetVisibleRects();
	// No control of the tab is at the place of the picture
	EXPECT_EQ(std::ranges::count_if(rects, [](const DialogRect& rect) { return Crosses(rect, land_thumbnail::k_Place); }), 0);

	// No other tab shows it
	room.SelectTab(RoomTab::Chat);
	boxes.Update(0.0f);
	EXPECT_TRUE(boxes.GetPictureRects().empty());

	// The Clans tab shows the logo of the clan picked, inside the clan's information
	FakeLobby::Give(lobby.myClans, lobby_api::ClanList {.clans = {{.id = 4, .name = "The Clan", .points = 0.0}}});
	room.ShowClan(0);
	FakeLobby::Give(lobby.clan, lobby_api::ClanDetails {.id = 4, .name = "The Clan"});
	FakeLobby::Give(lobby.logo, WhitePixelBmp());
	room.SelectTab(RoomTab::Clans);
	boxes.Update(0.0f);
	const DialogRect info {.min = {410, 410}, .max = {660, 530}};
	ASSERT_EQ(boxes.GetPictureRects(), std::vector<DialogRect> {land_thumbnail::LogoPlace(info)});
	EXPECT_TRUE(Inside(land_thumbnail::LogoPlace(info), info));
	EXPECT_TRUE(Inside(land_thumbnail::LogoPlace(info), frame));
	// The conditions page shows no picture
	room.Next();
	boxes.Update(0.0f);
	EXPECT_TRUE(boxes.GetPictureRects().empty());
}

TEST_F(FrontEndTest, ThePingDisplayIsOffByDefault)
{
	ToRoom();
	EXPECT_FALSE(frontEnd->ShowsPing());
}

TEST_F(FrontEndTest, TheRoomGivesTheRoundTripOfTheOwnGameSocket)
{
	showPing = true;
	ToRoom();
	EXPECT_TRUE(frontEnd->ShowsPing());
	EXPECT_FALSE(frontEnd->GetRoundTrip().has_value());
	const auto socket = sockets.order.back();
	sockets.TakeSent(socket);
	// The session pings the server one second after the join
	network.now = 1'000'000;
	Step();
	std::optional<turn_codec::Ping> ping;
	for (const auto& sent : sockets.TakeSent(socket))
	{
		const auto decoded = sent.text ? turn_codec::DecodeResult {} : turn_codec::Decode(sent.bytes);
		if (decoded.frame.has_value() && std::holds_alternative<turn_codec::Ping>(*decoded.frame))
		{
			ping = std::get<turn_codec::Ping>(*decoded.frame);
		}
	}
	ASSERT_TRUE(ping.has_value());
	network.now += 48'000;
	sockets.ServerBinary(socket, turn_codec::Encode(turn_codec::Pong {.id = ping->id, .time = ping->time}));
	Step();
	EXPECT_EQ(frontEnd->GetRoundTrip(), 48'000u);
	EXPECT_EQ(ping_display::Text(frontEnd->GetRoundTrip()), u"ping 48");
}

namespace
{
/// The hash of the land of the room in the tests of the land's download: the SHA-256 of the bytes 1, 2 and 3
constexpr std::string_view k_RoomMapHash = "039058c6f2c0cb492c533b0a4d14ef77cc0f78abccced5287d84a1a2011cfb81";

lobby_api::OnlineMap RoomMap()
{
	return {.number = 1,
	        .name = "Thirty-two gods",
	        .file = "obm_32p_1",
	        .players = 32,
	        .sha256 = std::string(k_RoomMapHash),
	        .checksum = online::start_rules::LandChecksum(std::vector<uint8_t> {1, 2, 3}),
	        .size = 3,
	        .url = "/api/v1/maps/" + std::string(k_RoomMapHash)};
}
} // namespace

TEST_F(FrontEndTest, TheRoomGetsALandThatThePlayerDoesNotHaveFromTheLobby)
{
	mapStore = &store;
	ToRoom();
	EXPECT_EQ(frontEnd->GetMapDownload(), nullptr);
	// The game server gives its land to the lobby after the room opened: the game list gets the hash
	lobby.known[0].map = std::string(k_RoomMapHash);
	lobby.known[0].land = "Online Maps/" + RoomMap().file + ".map";
	Step();
	ASSERT_TRUE(lobby.maps);
	FakeLobby::Give(lobby.maps, lobby_api::MapList {.maps = {RoomMap()}});
	ASSERT_NE(frontEnd->GetMapDownload(), nullptr);
	EXPECT_EQ(frontEnd->GetMapDownload()->GetState(), online::MapDownload::State::Downloading);
	EXPECT_EQ(lobby.downloads, (std::vector<std::string> {std::string(k_RoomMapHash)}));
	FakeLobby::Give(lobby.download, std::vector<uint8_t> {1, 2, 3});
	EXPECT_EQ(frontEnd->GetMapDownload()->GetState(), online::MapDownload::State::Ready);
	EXPECT_EQ(store.files.at("obm_32p_1.map"), (std::vector<uint8_t> {1, 2, 3}));
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	// The list of the lands has the lobby's land
	EXPECT_EQ(FindLand(frontEnd->GetLocalMaps(), "Online Maps/obm_32p_1.map").has_value(), true);
	// The land is asked for one time only
	Step();
	EXPECT_EQ(lobby.downloads.size(), 1u);
}

TEST_F(FrontEndTest, AFullSessionRefusesAGodAndAnObserverWithTheSameBox)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyList);
	// The session of 32 gods has no free slot
	frontEnd->SelectLobby("d3");
	frontEnd->JoinSelectedLobby();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyNotice);
	EXPECT_EQ(frontEnd->GetLobbyMessageText(), u"This game is full.");
	// The service refuses an observer of a full session with the same code (user, 2026-11-13)
	std::optional<ecs::systems::LobbyError> error;
	lobbySessions->Join("d3", std::nullopt, lobby_api::MemberRole::Observer, std::nullopt,
	                    [&error](auto&& result) { error = result.error; });
	ASSERT_TRUE(error.has_value());
	EXPECT_EQ(error->code, "full");
	EXPECT_EQ(frontEnd->GetLobbyRoom(), nullptr);
}

TEST_F(FrontEndTest, TheMapOfASessionShowsOneBoxForAFailureAndContinuesAfterANewMapSet)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	mapStore = &store;
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyList);
	frontEnd->SelectLobby("d1");
	frontEnd->JoinSelectedLobby();
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
	// The host sets a map of the service: the download starts in the room, before the start
	const auto map = RoomMap();
	lobby_api::LobbyChangeRequest change;
	change.map = lobby_api::LobbyMap {.file = "Online Maps/obm_32p_1.map", .name = map.name, .sha256 = map.sha256, .size = 3};
	lobbySessions->Change(std::move(change), [](auto&&) {});
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetLobbyRoom()->Data().map.sha256, map.sha256);
	ASSERT_TRUE(lobby.maps);
	FakeLobby::Give(lobby.maps, lobby_api::MapList {.maps = {map}});
	ASSERT_EQ(lobby.downloads.size(), 1u);
	FakeLobby::Fail(lobby.download, LobbyErrorKind::Network);
	FakeLobby::Fail(lobby.download, LobbyErrorKind::Network);
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetMessage(), Message::CouldNotDownloadMap);
	EXPECT_FALSE(frontEnd->GetLobbyRoom()->CanReady());
	// OK closes the box and does not start the download again: the room shows no second box (deviation 257)
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	for (int i = 0; i < 5; ++i)
	{
		frontEnd->Update();
	}
	EXPECT_FALSE(lobby.maps);
	EXPECT_EQ(lobby.downloads.size(), 2u);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_FALSE(frontEnd->GetLobbyRoom()->CanReady());
	// The host picks a land of the game, then the map of the service again: the download continues
	lobby_api::LobbyChangeRequest other;
	other.map = lobby_api::LobbyMap {.file = "Online Maps/mpm_2p_1.map", .name = "Two", .sha256 = {}, .size = 0};
	lobbySessions->Change(std::move(other), [](auto&&) {});
	frontEnd->Update();
	EXPECT_FALSE(lobby.maps);
	lobby_api::LobbyChangeRequest again;
	again.map = lobby_api::LobbyMap {.file = "Online Maps/obm_32p_1.map", .name = map.name, .sha256 = map.sha256, .size = 3};
	lobbySessions->Change(std::move(again), [](auto&&) {});
	frontEnd->Update();
	ASSERT_TRUE(lobby.maps);
	FakeLobby::Give(lobby.maps, lobby_api::MapList {.maps = {map}});
	ASSERT_EQ(lobby.downloads.size(), 3u);
	FakeLobby::Give(lobby.download, std::vector<uint8_t> {1, 2, 3});
	EXPECT_EQ(frontEnd->GetMapDownload()->GetState(), online::MapDownload::State::Ready);
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_TRUE(frontEnd->GetLobbyRoom()->CanReady());
}

/// The player joins session d1, and the host sets a map of the service
void SetRoomMapOfTheService(FrontEndTest& test, const lobby_api::OnlineMap& map)
{
	test.frontEnd->Next();
	test.frontEnd->SetLobbyKind(LobbyKind::Internet);
	test.frontEnd->Next();
	test.frontEnd->Login(u"Alice", u"secret");
	test.lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(test.lobby.login, *test.lobby.account);
	ASSERT_EQ(test.frontEnd->GetBox(), Box::LobbyList);
	test.frontEnd->SelectLobby("d1");
	test.frontEnd->JoinSelectedLobby();
	test.frontEnd->Update();
	ASSERT_EQ(test.frontEnd->GetBox(), Box::LobbyRoom);
	lobby_api::LobbyChangeRequest change;
	change.map = lobby_api::LobbyMap {.file = "Online Maps/obm_32p_1.map", .name = map.name, .sha256 = map.sha256, .size = 3};
	test.lobbySessions->Change(std::move(change), [](auto&&) {});
	test.frontEnd->Update();
	ASSERT_TRUE(test.lobby.maps);
	FakeLobby::Give(test.lobby.maps, lobby_api::MapList {.maps = {map}});
}

TEST_F(FrontEndTest, APackageThatGivesNoMapShowsTheReasonUnderTheVanillaText)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	mapStore = &store;
	Make();
	// The list names a package that the downloaded bytes are not
	auto map = RoomMap();
	map.packageSha256 = std::string(64, '0');
	map.packageSize = 3;
	map.packageUrl = "/maps/" + map.packageSha256 + ".obmap";
	SetRoomMapOfTheService(*this, map);
	ASSERT_EQ(lobby.downloads.size(), 1u);
	FakeLobby::Give(lobby.download, std::vector<uint8_t> {1, 2, 3});
	ASSERT_EQ(lobby.downloads.size(), 2u);
	FakeLobby::Give(lobby.download, std::vector<uint8_t> {1, 2, 3});
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetMessage(), Message::CouldNotDownloadMap);
	EXPECT_EQ(frontEnd->GetMapFailureLine(), "The map file is not the map of this game.");
}

TEST_F(FrontEndTest, AFailureOfThePiecesGivesNoLineOfAReason)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	mapStore = &store;
	Make();
	SetRoomMapOfTheService(*this, RoomMap());
	FakeLobby::Fail(lobby.download, LobbyErrorKind::Network);
	FakeLobby::Fail(lobby.download, LobbyErrorKind::Network);
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetMessage(), Message::CouldNotDownloadMap);
	EXPECT_TRUE(frontEnd->GetMapFailureLine().empty());
}

TEST_F(FrontEndTest, AfterTheGameServerRefusesTheGameDataThePlayerLeavesTheLobbyAndGetsNoNewTicket)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	frontEnd->OpenCreateLobby();
	frontEnd->SubmitCreateLobby();
	frontEnd->Update();
	lobbySessions->StartCountdown();
	lobbySessions->AssignGame(
	    "game-1",
	    lobby_api::JoinTicket {.url = "wss://lobby.test/game/s1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	frontEnd->Update();
	ASSERT_EQ(network.joins.size(), 1u);
	sockets.Accept(sockets.order.back());
	Step();

	// The game server refuses a file of the game data: the box names the file, and the player leaves the lobby room
	sockets.ServerText(sockets.order.back(),
	                   game_socket::ToJson(game_socket::Refused {.reason = "data", .path = "Data/landscape.txt"}));
	Step();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyNotice);
	EXPECT_NE(frontEnd->GetLobbyMessageText().find(u"Data/landscape.txt"), std::u16string::npos);
	ASSERT_NE(lobbySessions->Room(), nullptr);
	EXPECT_EQ(lobbySessions->Room()->Phase(), online::lobby::RoomPhase::Ended);

	// OK goes to the lobby list, and no new join of the game starts
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	frontEnd->Update();
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyList);
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(network.joins.size(), 1u);
	EXPECT_EQ(lobbySessions->Room(), nullptr);
}

TEST_F(FrontEndTest, EachPieceOfAMapWaitsForTheDelayOfTheTestsOnTheClockOfTheFrontEnd)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	mapStore = &store;
	mapPieceDelayMs = 1500;
	int64_t now = 1000;
	clock = [&now] { return now; };
	Make();
	SetRoomMapOfTheService(*this, RoomMap());
	// The piece waits until 1500 ms go by
	EXPECT_TRUE(lobby.downloads.empty());
	now = 2499;
	frontEnd->Update();
	EXPECT_TRUE(lobby.downloads.empty());
	now = 2500;
	frontEnd->Update();
	EXPECT_EQ(lobby.downloads.size(), 1u);
}

TEST_F(FrontEndTest, ThePieceDelayOfTheTestsAlsoWorksWithNoClockOfTheGame)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	mapStore = &store;
	mapPieceDelayMs = 60000;
	// The game gives the front end no clock
	clock = {};
	Make();
	SetRoomMapOfTheService(*this, RoomMap());
	// The piece waits on the clock of the computer, so it does not go at once
	frontEnd->Update();
	EXPECT_TRUE(lobby.downloads.empty());
}

TEST_F(FrontEndTest, ALandThatTheLobbyDoesNotGiveShowsTheBoxOfTheRoom)
{
	mapStore = &store;
	ToRoom();
	lobby.known[0].map = std::string(k_RoomMapHash);
	lobby.known[0].land = "Online Maps/" + RoomMap().file + ".map";
	Step();
	FakeLobby::Give(lobby.maps, lobby_api::MapList {.maps = {RoomMap()}});
	// The download asks one more time, as the game asks the map server again
	FakeLobby::Fail(lobby.download, LobbyErrorKind::Network);
	EXPECT_EQ(lobby.downloads.size(), 2u);
	FakeLobby::Fail(lobby.download, LobbyErrorKind::Network);
	EXPECT_EQ(frontEnd->GetMapDownload()->GetState(), online::MapDownload::State::Failed);
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::CouldNotDownloadMap);
	EXPECT_EQ(ButtonsOf(Message::CouldNotDownloadMap), MessageButtons::Ok);
	// The failure goes to the error reports with its step, its map and the error of the lobby
	ASSERT_EQ(reports.size(), 1u);
	EXPECT_EQ(reports[0].fingerprint, (std::vector<std::string> {"map-download", "piece"}));
	const auto tag = [this](std::string_view name, bool extra = false) {
		const auto& list = extra ? reports[0].extras : reports[0].tags;
		const auto found = std::ranges::find(list, name, &std::pair<std::string, std::string>::first);
		return found != list.end() ? found->second : std::string("missing");
	};
	EXPECT_EQ(tag("map_step"), "piece");
	EXPECT_EQ(tag("map_file"), RoomMap().file);
	EXPECT_EQ(tag("map_sha256", true), k_RoomMapHash);
	EXPECT_EQ(tag("map_address", true), "/api/v1/maps/" + std::string(k_RoomMapHash));
	EXPECT_EQ(tag("map_offset", true), "0");
	EXPECT_EQ(tag("map_error_kind", true), std::to_string(static_cast<int>(LobbyErrorKind::Network)));
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::Ok);
	Step();
	// OK closes the box, and the player stays in the room
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	EXPECT_EQ(frontEnd->GetBox(), Box::Room);
	EXPECT_TRUE(store.files.empty());
}

TEST_F(FrontEndTest, ALandThatIsNotInTheLobbysListShowsTheBoxOfTheRoom)
{
	mapStore = &store;
	ToRoom();
	lobby.known[0].map = std::string(k_RoomMapHash);
	lobby.known[0].land = "Online Maps/" + RoomMap().file + ".map";
	Step();
	FakeLobby::Give(lobby.maps, lobby_api::MapList {});
	Step();
	EXPECT_EQ(frontEnd->GetMessage(), Message::CouldNotDownloadMap);
	EXPECT_TRUE(lobby.downloads.empty());
	ASSERT_EQ(reports.size(), 1u);
	EXPECT_EQ(reports[0].fingerprint, (std::vector<std::string> {"map-download", "list"}));
}

TEST_F(FrontEndTest, ALandInTheStoreDoesNotComeAgain)
{
	mapStore = &store;
	store.files["obm_32p_1.map"] = {9};
	ToRoom();
	lobby.known[0].map = std::string(k_RoomMapHash);
	lobby.known[0].land = "Online Maps/" + RoomMap().file + ".map";
	Step();
	FakeLobby::Give(lobby.maps, lobby_api::MapList {.maps = {RoomMap()}});
	EXPECT_EQ(frontEnd->GetMapDownload()->GetState(), online::MapDownload::State::Ready);
	EXPECT_TRUE(lobby.downloads.empty());
}

TEST_F(FrontEndTest, AJoinThatTheServerRefusesForTheVersionTellsThePlayerToUpdate)
{
	// The game server of another build refuses the join and gives its build: the box is not "Connection Failed."
	ToGameList();
	frontEnd->SelectGame(0);
	frontEnd->Join(u"");
	FakeLobby::Give(lobby.ticket, lobby_api::JoinTicket {
	                                  .url = "wss://lobby.test/game/w1", .ticket = "v4.public.t", .expires = 0, .role = "god"});
	sockets.Accept(sockets.order.back());
	Step();
	sockets.ServerText(sockets.order.back(),
	                   game_socket::ToJson(game_socket::Refused {.reason = "version", .build = "0.9.0+new/codec36"}));
	Step();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyQuestion);
	EXPECT_EQ(frontEnd->GetLobbyMessageText(),
	          ToUtf16(fmt::format("Wrong Version. This game needs version 0.9.0+new/codec36. You have version {}. Get the "
	                              "new version at bw.zanidrak.com.\nOpen this page now?",
	                              online::build_id::Own())));
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
	EXPECT_FALSE(frontEnd->IsBusy());
}

TEST_F(FrontEndTest, AServerThatClosesThePlayerForTheVersionDoesNotSayThatTheHostLeft)
{
	// The server closes a player in the room that sends turns of another format
	ToRoom();
	ServerSends(sockets, game_socket::Refused {.reason = "version", .build = "0.9.0+new/codec36"});
	Step();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyQuestion);
	EXPECT_NE(frontEnd->GetLobbyMessageText().find(u"0.9.0+new/codec36"), std::u16string::npos);
	EXPECT_EQ(frontEnd->GetBox(), Box::GameList);
}

TEST_F(FrontEndTest, TheLobbySessionsTellThePlayerOfAVersionThatTheGameNeeds)
{
	lobbySessions = std::make_unique<testbed_multiplayer::DemoLobbyRoom>(lobby_api::AccountRef {.id = 7, .name = "Alice"}, 0);
	Make();
	frontEnd->Next();
	frontEnd->SetLobbyKind(LobbyKind::Internet);
	frontEnd->Next();
	frontEnd->Login(u"Alice", u"secret");
	lobby.account = lobby_api::AccountRef {.id = 7, .name = "Alice"};
	FakeLobby::Give(lobby.login, *lobby.account);
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyList);
	const auto own = online::build_id::Own();

	// A session of another version names the version that it needs
	frontEnd->SelectLobby("d6");
	frontEnd->JoinSelectedLobby();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyQuestion);
	EXPECT_EQ(frontEnd->GetLobbyMessageText(),
	          ToUtf16(fmt::format("Wrong Version. This game needs version 0.0.1+old/codec1. You have version {}. Get the "
	                              "new version at bw.zanidrak.com.\nOpen this page now?",
	                              own)));
	frontEnd->AnswerMessage(MultiplayerFrontEnd::Answer::No);

	// A game server of another version stops the start. The service needs this version: only the line of the room shows.
	frontEnd->SelectLobby("d1");
	frontEnd->JoinSelectedLobby();
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
	lobbySessions->StopForServerVersion("0.0.2+server/codec35", own);
	frontEnd->Update();
	EXPECT_EQ(frontEnd->GetMessage(), Message::None);
	ASSERT_NE(frontEnd->GetLobbyRoom(), nullptr);
	EXPECT_EQ(online::lobby::RoomLineText(frontEnd->GetLobbyRoom()->Lines().back()),
	          "The game could not start: the game server has version 0.0.2+server/codec35.");

	// The service needs a new version: the box tells the player to update the game
	lobbySessions->StopForServerVersion("0.9.0+new/codec36", "0.9.0+new/codec36");
	frontEnd->Update();
	ASSERT_EQ(frontEnd->GetMessage(), Message::LobbyQuestion);
	EXPECT_EQ(frontEnd->GetLobbyMessageText(),
	          ToUtf16(fmt::format("Wrong Version. This game needs version 0.9.0+new/codec36. You have version {}. Get the "
	                              "new version at bw.zanidrak.com.\nOpen this page now?",
	                              own)));
	EXPECT_EQ(frontEnd->GetBox(), Box::LobbyRoom);
}
