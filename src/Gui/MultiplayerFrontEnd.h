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

#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <LobbyApi.h>

#include "Common/ErrorReportsInterface.h"
#include "LobbyScreenRules.h"
#include "MultiplayerFrontEndRules.h"
#include "Online/LobbyNotices.h"
#include "Online/MainLobbyRoom.h"

namespace openblack::ecs::systems
{
class ClanCreatureSystemInterface;
class LobbyClientSystemInterface;
class LobbyRoomSystemInterface;
class NetworkGameSystemInterface;
} // namespace openblack::ecs::systems

namespace openblack::online
{
class LanDiscoveryInterface;
class MapDownload;
class NetworkSession;
class OnlineMapStoreInterface;
} // namespace openblack::online

namespace openblack::gui
{

/// The state of the multiplayer front end over the temple's future room, and its calls to the lobby client and the
/// game server. The boxes (MultiplayerBoxes) show this state and give it the player's clicks.
///
/// The player chooses a connection, then finds the games on the internet or on the local network. On the internet the
/// player logs in to the lobby, which gives the list of the game servers. A join asks the lobby for a ticket, then the
/// network game joins the server with it. The game room shows the server's players, its chat (on the lobby's channel of
/// the server, or on the local network through the game server), its land, the player's clans and the winning
/// conditions. When the server starts the game, the network
/// game keeps its session with the server, and the game loads the server's land.
///
/// The lobby gives a ticket for a full room only to an observer, so a join of a full room asks again for an observer's
/// ticket.
// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): the fields stay in the order of their meaning
class MultiplayerFrontEnd
{
public:
	/// The services of the front end. A service that is missing makes its part unavailable.
	struct Services
	{
		ecs::systems::LobbyClientSystemInterface* lobby {nullptr};
		/// The network game, which joins the game server and keeps the session for the game
		ecs::systems::NetworkGameSystemInterface* network {nullptr};
		online::LanDiscoveryInterface* lan {nullptr};
		/// Opens a web page in the system's browser, or a new tab in the browser build
		std::function<void(std::string_view url)> openPage;
		/// Keeps the services above alive when the front end has services of its own, as the testbed's demonstration lobby
		std::shared_ptr<void> owner;
		/// Once a frame, for services of its own that the game does not move on
		std::function<void(MultiplayerFrontEnd& frontEnd)> poll;
		/// Keeps the lands of network games that the lobby gives (deviation 169). With no store, the room gets no land.
		online::OnlineMapStoreInterface* maps {nullptr};
		/// The clan creature: the game asks the lobby for it when the player uses a clan in the room
		ecs::systems::ClanCreatureSystemInterface* clanCreature {nullptr};
		/// Reads a file of the game folder, for example the land that a map package needs (deviation 249). Nothing when
		/// the game folder does not have the file.
		std::function<std::optional<std::vector<uint8_t>>(std::string_view path)> readGameFile;
		/// The lobby sessions of the lobby service. With them, the internet shows the lobby list in place of the game
		/// list.
		ecs::systems::LobbyRoomSystemInterface* lobbyRoom {nullptr};
		/// The time in milliseconds since 1970 (UTC), for the countdown and the time of a game. The clock of the system
		/// when it is empty.
		std::function<int64_t()> nowMs;
		/// Gives the notice of the events of the lobby room: a sound, or a flash of the window (deviation 251). When this
		/// function is empty, the room gives no notices.
		std::function<void(const online::lobby::LobbyNotice& notice)> notice;
		/// Sends an event of a failure to the error reports, for example a map download that failed. When this function
		/// is empty, the front end sends no events.
		std::function<void(const error_reports::FailureEvent& event)> report;
		/// Gets the name of each player of the room, on the LAN and on the internet, for example to keep the names out
		/// of the error reports. When this function is empty, nothing gets the names.
		std::function<void(std::string_view name)> hideName;
	};

	struct Settings
	{
		/// The address of the registration page of the lobby's site
		std::string registerPage;
		/// The address of the account page of the lobby's site, where the player adds an email address
		std::string accountPage;
		/// The address of the page of the site where the desktop game gets the new version. The service gives its own
		/// address with the refusal. Empty: Yes in the box opens no page when the service gives none.
		std::string downloadPage;
		/// The name of the internet connection in the connections' list: the lobby's host
		std::u16string internetName;
		/// The name of the player's profile, which the player has on the LAN
		std::u16string profileName;
		/// The version that the game servers must have, else the list shows "(Wrong Version)"
		std::string gameVersion;
		/// The browser build opens a game socket by its path on the page's own host
		bool browser {false};
		/// The text of "Online Maps\localmaps.txt"
		std::string localMaps;
		/// The text of "Online Maps\ConditionTemplate.txt"
		std::string conditionTemplate;
		/// The room's player list shows the ping after the player's own name (deviation 143, --show-ping)
		bool showPing {false};
		/// Tests: the wait in milliseconds before each request of a piece of a map (--map-piece-delay-ms)
		uint32_t mapPieceDelayMs {0};
		/// The box where the front end opens: the connection list, or the site's lobby in the browser build
		multiplayer::FrontEndStart start {multiplayer::FrontEndStart::ConnectionList};
	};

	/// How the player answers a message box
	enum class Answer : uint8_t
	{
		Ok,
		Yes,
		No,
	};

	MultiplayerFrontEnd(Services services, Settings settings);
	~MultiplayerFrontEnd();
	MultiplayerFrontEnd(const MultiplayerFrontEnd&) = delete;
	MultiplayerFrontEnd& operator=(const MultiplayerFrontEnd&) = delete;
	MultiplayerFrontEnd(MultiplayerFrontEnd&&) = delete;
	MultiplayerFrontEnd& operator=(MultiplayerFrontEnd&&) = delete;

	/// Once a frame
	void Update();

	[[nodiscard]] multiplayer::Box GetBox() const noexcept { return _flow.box; }
	[[nodiscard]] multiplayer::LobbyKind GetLobbyKind() const noexcept { return _flow.kind; }
	/// The message box over the box, None when there is none
	[[nodiscard]] multiplayer::Message GetMessage() const noexcept { return _message; }
	/// The front end ended since this was last asked: the player left it from the first box
	[[nodiscard]] bool TakeLeft();
	/// A call is in progress, so the box takes no other click
	[[nodiscard]] bool IsBusy() const noexcept { return _busy; }

	void Next();
	void Back();
	void AnswerMessage(Answer answer);

	// Choose a connection
	[[nodiscard]] bool HasLanConnection() const;
	[[nodiscard]] bool HasInternetConnection() const;
	/// The kind of each line of the connections' list, in order
	[[nodiscard]] std::vector<multiplayer::LobbyKind> GetConnections() const;
	[[nodiscard]] std::optional<size_t> GetConnection() const noexcept { return _connection; }
	void SelectConnection(std::optional<size_t> line);
	[[nodiscard]] const std::u16string& GetInternetName() const noexcept { return _settings.internetName; }
	[[nodiscard]] const std::string& GetGameVersion() const noexcept { return _settings.gameVersion; }

	// Find games
	void SetLobbyKind(multiplayer::LobbyKind kind) noexcept { _flow.kind = kind; }

	// Login
	[[nodiscard]] const std::u16string& GetLoginName() const noexcept { return _loginName; }
	/// Next on the login box: the name and the password go to the lobby
	void Login(std::u16string name, std::u16string password);

	// The game list
	/// The games of the lobby or of the local network, in the order that they came
	[[nodiscard]] std::span<const lobby_api::ServerEntry> GetGames() const;
	/// The games that the list shows, by their places in GetGames
	[[nodiscard]] std::vector<size_t> GetShownGames() const;
	[[nodiscard]] std::optional<size_t> GetSelectedGame() const noexcept { return _selectedGame; }
	/// A click on a line of the list (by the place in GetGames), or on no line
	void SelectGame(std::optional<size_t> game);
	/// The filter of the game names, which the password's box holds while no game is picked
	void SetFilter(std::u16string filter) { _filter = std::move(filter); }
	void RefreshGames();
	/// Join game: a ticket from the lobby, then the game socket. The password is for a game that needs one.
	void Join(std::u16string password);

	// The game room
	[[nodiscard]] const lobby_api::ServerEntry* GetRoomServer() const;
	[[nodiscard]] std::span<const multiplayer::Seat> GetSeats() const noexcept { return _seats; }
	/// The player's own place in the room, none before the room knows the player
	[[nodiscard]] const multiplayer::Seat* GetOwnSeat() const;
	/// The player's name in the caption and in the chat
	[[nodiscard]] std::u16string GetPlayerName() const;
	[[nodiscard]] multiplayer::RoomTab GetTab() const noexcept { return _tab; }
	void SelectTab(multiplayer::RoomTab tab) noexcept { _tab = tab; }
	[[nodiscard]] const std::vector<multiplayer::ChatItem>& GetChat() const noexcept { return _chat; }
	/// Return in the chat's box: the line goes to the room's channel
	void SendChat(std::u16string_view text);
	/// Whether the game server let the player in the room
	[[nodiscard]] bool IsJoined() const noexcept { return _joined; }
	/// The player is in the room as an observer, who watches the game and has no god
	[[nodiscard]] bool IsObserver() const noexcept { return _observer; }
	/// The server started the game: the network game has the session now, and the front end leaves it open
	[[nodiscard]] bool IsStarted() const;
	/// The room's player list shows the ping after the player's own name
	[[nodiscard]] bool ShowsPing() const noexcept { return _settings.showPing; }
	/// The time of the round trip of this computer's last ping to the room's server, in microseconds. None before the
	/// server lets the player in, and before its first answer.
	[[nodiscard]] std::optional<uint64_t> GetRoundTrip() const;

	// The Landscape tab
	[[nodiscard]] std::span<const multiplayer::LocalMap> GetLocalMaps() const noexcept { return _maps; }
	/// The server's land in the local maps, none when the player does not have it
	[[nodiscard]] std::optional<size_t> GetServerLand() const;
	[[nodiscard]] std::optional<size_t> GetShownLand() const noexcept { return _shownLand; }
	void ShowLand(std::optional<size_t> land) noexcept { _shownLand = land; }

	// The Clans tab
	[[nodiscard]] std::span<const lobby_api::ClanSummary> GetMyClans() const noexcept { return _myClans; }
	[[nodiscard]] const std::optional<lobby_api::ClanDetails>& GetShownClan() const noexcept { return _shownClan; }
	[[nodiscard]] const std::optional<multiplayer::LogoOpacities>& GetShownLogo() const noexcept { return _shownLogo; }
	/// The clan that the player plays for in this room, none for no clan
	[[nodiscard]] std::optional<int64_t> GetUsedClan() const;
	/// A click on a clan of the player's list: its details and its logo come from the lobby
	void ShowClan(std::optional<size_t> clan);
	/// Use This Clan, for the clan that the tab shows
	void UseShownClan();
	/// Don't use any Clan.
	void UseNoClan();
	/// A change of the logo's picture since this was last asked, for the texture of the boxes
	[[nodiscard]] bool TakeLogoChanged();

	// The Player Details tab
	[[nodiscard]] std::optional<size_t> GetShownSeat() const noexcept { return _shownSeat; }
	/// A click on a player of the room's list. On the Player Details tab, the front end asks the lobby one time for the
	/// lines of that player.
	void ShowSeat(std::optional<size_t> seat);
	/// The lines of the Player Details tab: those of the picked player, else those of the player. Empty until the lobby
	/// gives the lines.
	[[nodiscard]] std::vector<multiplayer::PlayerDetail> GetShownDetails() const;

	// The conditions page
	/// The winning conditions of the server's land, from the template; none before a land is known
	[[nodiscard]] const std::optional<multiplayer::ConditionTemplate>& GetConditions() const noexcept { return _conditions; }
	/// The time limit of the game in minutes, which the server gives when the player joins
	[[nodiscard]] uint32_t GetTimeLimit() const noexcept { return _timeLimit; }
	/// The winning conditions of the game, which the server gives when the player joins
	[[nodiscard]] std::span<const game_end::ConditionPick> GetConditionPicks() const noexcept { return _conditionPicks; }
	[[nodiscard]] bool IsReady() const noexcept { return _ready; }
	/// The Ready box: the player is ready for the start, which the server makes
	void SetReady(bool ready);

	// The lobby sessions (MultiplayerFrontEndLobby.cpp)
	/// A map that the host can choose for a lobby session: a land of the game or a map of the lobby service
	struct SessionMap
	{
		std::u16string name;
		int32_t places {0};
		lobby_api::LobbyMap map;
	};
	/// The internet uses the lobby sessions: the lobby list, the box that makes a session and the room of a session
	[[nodiscard]] bool UsesLobbySessions() const noexcept;
	/// The sessions that the list shows, after the filter and in the order of the sort
	[[nodiscard]] std::vector<lobby_api::LobbySummary> GetShownLobbies() const;
	[[nodiscard]] std::optional<lobby_api::PoolState> GetServerPool() const;
	/// The build id of this game, which the list compares with the build of each session
	[[nodiscard]] std::string GetLobbyBuild() const;
	[[nodiscard]] const online::lobby::ListFilter& GetListFilter() const noexcept { return _listFilter; }
	void SetListFilter(online::lobby::ListFilter filter) { _listFilter = std::move(filter); }
	[[nodiscard]] lobby_screens::Sort GetListSort() const noexcept { return _listSort; }
	void ClickListHeading(lobby_screens::Column column) { _listSort = lobby_screens::ClickHeading(_listSort, column); }
	/// The session that the player clicked, else the game in which the player still holds a god
	[[nodiscard]] std::string_view GetSelectedLobby() const;
	/// The game that plays in which the player still holds a god, or empty
	[[nodiscard]] std::string_view GetRejoinLobby() const;
	void SelectLobby(std::string id) { _selectedLobby = std::move(id); }
	/// The picked session, none when the list does not have it
	[[nodiscard]] const lobby_api::LobbySummary* GetSelectedSummary() const;
	void RefreshLobbies();
	/// Join: the picked session opens its room, or the box asks for its password, or the box tells why it cannot
	void JoinSelectedLobby();
	void QuickJoinLobby();
	/// The box asks for the code of a private session
	void AskLobbyCode();
	/// "Create session": the box that makes a session opens
	void OpenCreateLobby();
	[[nodiscard]] std::vector<SessionMap> GetSessionMaps() const;
	[[nodiscard]] const lobby_screens::CreateForm& GetCreateForm() const noexcept { return _createForm; }
	void SetCreateForm(lobby_screens::CreateForm form) { _createForm = std::move(form); }
	void SubmitCreateLobby();
	/// The host opens the box of the settings of the session before the start. The box is the box "Create session" with
	/// the settings of the session, and its Next sends only the changes (user, 2026-11-12).
	void OpenLobbySettings();
	/// True while the box "Create session" changes the settings of the room of the host
	[[nodiscard]] bool EditsLobbySettings() const noexcept { return _editsLobby; }
	/// The room of the lobby session, none outside a room
	[[nodiscard]] const online::lobby::LobbyRoom* GetLobbyRoom() const;
	void ToggleLobbyReady();
	void SendLobbyChat(std::u16string_view text);
	/// The main lobby room at the right of the list of the sessions (deviation 267)
	[[nodiscard]] const online::main_room::MainLobbyRoom& GetMainRoom() const noexcept { return _mainRoom; }
	/// The account of the player, 0 before the login
	[[nodiscard]] int64_t GetOwnAccount() const;
	/// Sends a line to the main lobby room. The line shows when the lobby sends it back to the room.
	void SendMainRoomChat(std::u16string_view text);
	void PickLobbySlot(int32_t slot);
	void DoHostAction(int32_t slot, lobby_screens::HostAction action);
	/// Start, or Cancel during the countdown and the wait in the line
	void StartOrCancelLobby();
	/// The host changes the map of the room. A map with fewer places than the players is refused.
	void ChangeLobbyMap(size_t map);
	/// The box asks the host for a new password of the session
	void AskLobbyPassword();
	/// The host closes the session: the box asks first
	void CloseLobby();
	/// Leave: the box asks first when the player is ready or is the host
	void LeaveLobby();
	/// The seconds to the start in the countdown, none outside the countdown
	[[nodiscard]] std::optional<int32_t> GetCountdownSeconds() const;
	/// The text of a LobbyNotice, a LobbyQuestion or a box that asks for a text
	[[nodiscard]] const std::u16string& GetLobbyMessageText() const noexcept { return _lobbyMessageText; }
	/// OK on a box that asks for a text: the text goes to the session
	void AnswerLobbyText(std::u16string text);
	[[nodiscard]] int64_t NowMs() const;

	// For the testbed
	/// The name in the message box of a message with a name: the room's server for KickedFromGame
	[[nodiscard]] const std::u16string& GetMessageName() const noexcept { return _messageName; }
	/// The line under the vanilla text of the box "Could not download map": why the map package did not give the map.
	/// Empty for other failures.
	[[nodiscard]] const std::string& GetMapFailureLine() const noexcept { return *_mapFailureLine; }

	/// The download of the room's land from the lobby, none when the room has no such land
	[[nodiscard]] const online::MapDownload* GetMapDownload() const noexcept { return _mapDownload.get(); }

private:
	/// Keeps the clan that the player plays for in this room, and tells the network game
	void KeepUsedClan(std::optional<int64_t> clan);
	void Show(multiplayer::Message message) noexcept { _message = message; }
	void EnterGameList();
	/// In the login box: logs in as the account that is signed in on the lobby site, when the lobby client can. The login
	/// box stays when nobody is signed in on the site.
	void SignInFromSite();
	/// The login box opens on the internet: a player with a session of the lobby goes to the list at once, else the front
	/// end asks the site for its session
	void EnterLogin();
	void LeaveRoom();
	void HandleEvent(const lobby_api::PushEvent& event);
	/// Asks the lobby for the lines and the people of the main lobby room, or stops them and forgets them
	void WatchMainRoom(bool watch);
	void RequestTicket(const lobby_api::ServerEntry& server, game_socket::Role role, std::u16string password);
	/// Writes a line to the connection log of the network game
	void LogConnection(std::string_view text) const;
	void RoomOpened(std::string ticket, std::u16string password);
	/// Gets the lobby's list of the lands of network games. The function then gets true when the list is current.
	void GetLobbyMaps(std::function<void(bool ok)> then);
	/// Starts the download of the room's land, by the hash of its file, when the store does not have it
	void FetchRoomMap(std::string sha256, std::string land);
	/// Starts the download when the room gets a land of the lobby, and shows the box of a download that failed
	void FollowMapDownload();
	/// Writes the failure of the download of the room's map to the game log, and sends it to the error reports
	void ReportMapFailure();
	/// Tests: sends each request of a map piece whose wait ended
	void SendDelayedPieces();
	/// Follows the session of the network game: the join, a refusal, a loss
	void FollowSession();
	/// Shows the steps of the start that the server makes
	void FollowStart();
	/// The server removed the player from the room: the box names the server
	void ShowKicked();
	void UpdateRoom();
	/// The time limit and the winning conditions of the server's start, or the defaults with no start
	void TakeHostPicks(const std::optional<game_socket::Start>& start);
	/// Puts the pick on the place of its game in a list that changed, or takes it away when its game went
	void FollowSelectedGame();
	/// Changes the places of the room's players and keeps the pick on its player
	void SetSeats(std::vector<multiplayer::Seat> seats);
	/// Gives the names of the seats to the service that hides names
	void HideSeatNames() const;
	/// Gives the names of the players of the other LAN games in the list to the service that hides names
	void HideLanGameNames() const;
	/// The names of the room's players, in the order of the roster
	[[nodiscard]] std::vector<std::u16string> SeatNames() const;
	/// On the local network, the search gives the players of the room: the room follows its server's answers
	void FollowLanRoom();
	/// On the local network, the room's game server sends the lines of the room's chat
	void FollowLanChat();
	[[nodiscard]] const online::NetworkSession* Session() const;
	/// The lobby list opens in place of the game list
	void EnterLobbyList();
	/// Follows the room of the lobby session: the box of the room, its map, its game server and its end
	void FollowLobbySession();
	/// Compares the room to the room of the frame before, and gives the notice of the events between them
	void FollowLobbyNotices(const online::lobby::LobbyRoom* room);
	/// The map of the room: the download of a map of the service, then the report to the session
	void FollowLobbyMap(const online::lobby::LobbyRoom& room);
	/// After the session gets a game server: a ticket, then the network game joins the server
	void FollowLobbyGame(const online::lobby::LobbyRoom& room);
	/// A start that a game server of another version stopped: the box tells the player to update the game
	void FollowServerVersion(const online::lobby::LobbyRoom& room);
	/// The box for a problem of a call of the lobby sessions
	void ShowLobbyProblem(const ecs::systems::LobbyError& error);
	void ShowLobbyNotice(std::u16string text);
	/// The box for a refusal for the version. The desktop game asks to open the page of the download, and the web
	/// page tells the player to load it again.
	void ShowVersionBox(const lobby_screens::VersionNeed& need);
	/// The question that offers the page of the download. An empty page is the page of the site.
	void ShowDownloadQuestion(std::string text, std::string_view page);
	/// The desktop game or the web page
	[[nodiscard]] lobby_api::ClientKind ClientKind() const noexcept;
	/// The build id that this game gives in its joins
	[[nodiscard]] const std::string& OwnBuild() const;
	/// The versions of a refusal of the game server for the version
	[[nodiscard]] lobby_screens::VersionNeed VersionNeedOf(const online::NetworkSession& session) const;
	/// The answer of a call of the lobby sessions: the busy state ends, and a problem shows its box
	[[nodiscard]] ecs::systems::LobbyCallback<ecs::systems::LobbyDone> LobbyDoneCallback();
	void JoinLobby(std::string id, std::optional<std::string> password);
	void ForgetLobbyRoom();
	void SubmitLobbySettings(const SessionMap& map);
	void AnswerLobbyMessage(multiplayer::Message message, Answer answer);

	Services _services;
	Settings _settings;
	multiplayer::Flow _flow;
	multiplayer::Message _message {multiplayer::Message::None};
	std::u16string _messageName;
	bool _left {false};
	bool _busy {false};
	std::optional<size_t> _connection;
	/// The calls that come back after the front end moved on are dropped: each move makes a new number
	uint32_t _generation {0};
	std::optional<uint32_t> _listener;

	std::u16string _loginName;
	std::optional<size_t> _selectedGame;
	/// The id of the picked game: the list changes on the push channel, and the pick stays on its game
	std::string _selectedId;
	std::u16string _filter;
	/// The game of the room, by its id, and a copy for the LAN
	std::optional<lobby_api::ServerEntry> _room;
	std::vector<multiplayer::Seat> _seats;
	std::vector<multiplayer::ChatItem> _chat;
	multiplayer::RoomTab _tab {multiplayer::RoomTab::Chat};
	/// The front end asked the network game to join the room's server
	bool _joining {false};
	bool _joined {false};
	bool _observer {false};
	/// The player was logged in to the lobby, so a loss of the session goes back to the login box
	bool _loggedIn {false};
	/// The lobby client was busy with another login when the login box asked the site. The login box asks again when
	/// the lobby client is free.
	bool _askSiteAgain {false};

	std::vector<multiplayer::LocalMap> _maps;
	/// The lands of network games that the lobby gives, with the hash of each file
	std::vector<lobby_api::OnlineMap> _lobbyMaps;
	std::unique_ptr<online::MapDownload> _mapDownload;
	/// The hash of the room's land that the front end asked for
	std::string _roomMapHash;
	/// The count of the map sets of the lobby room (LobbyRoom::MapSets) at the last start of the download of its map
	uint32_t _roomMapSets {0};
	/// The lobby room of the frame before, for the notices
	std::optional<online::lobby::NoticeSnapshot> _noticeSnapshot;
	/// The lobby's list did not have the room's land, or the list did not come
	bool _mapFailed {false};
	/// The HTTP status and the kind of error of the last piece of a map that the lobby did not give. The answers of the
	/// lobby hold a copy, so that an answer after the end of the front end writes nothing of the front end.
	std::shared_ptr<std::pair<int32_t, int32_t>> _lastPieceError {std::make_shared<std::pair<int32_t, int32_t>>(0, 0)};
	/// Why the map package of the last download did not give the map, in the words of the box. The download holds a
	/// copy, as the answers of the lobby hold a copy of the error above.
	std::shared_ptr<std::string> _mapFailureLine {std::make_shared<std::string>()};
	/// Tests: the requests of map pieces that wait for the time of --map-piece-delay-ms, with the time to send each
	std::vector<std::pair<int64_t, std::function<void()>>> _delayedPieces;
	std::optional<size_t> _shownLand;

	std::vector<lobby_api::ClanSummary> _myClans;
	std::optional<lobby_api::ClanDetails> _shownClan;
	std::optional<multiplayer::LogoOpacities> _shownLogo;
	bool _logoChanged {false};
	std::optional<int64_t> _usedClan;
	std::optional<size_t> _shownSeat;
	/// The name of the player picked in the roster. The pick follows the name when the list of the room changes.
	std::optional<std::string> _pickedName;
	/// The lines of the Player Details tab of each account in the room, which the lobby gave. An account in the map has a
	/// request that the front end sent, so the front end does not ask again.
	std::map<int64_t, std::vector<multiplayer::PlayerDetail>> _details;

	// The lobby sessions
	/// The list of the sessions does not come from this lobby, so the internet uses the game list
	bool _noLobbySessions {false};
	online::lobby::ListFilter _listFilter;
	lobby_screens::Sort _listSort;
	std::string _selectedLobby;
	online::main_room::MainLobbyRoom _mainRoom;
	lobby_screens::CreateForm _createForm;
	bool _editsLobby {false};
	std::u16string _lobbyMessageText;
	/// The build id of this build, for a front end with no lobby sessions
	std::string _ownBuild;
	/// The lines of the room that tell of a game server of another version, which the front end showed
	uint32_t _serverVersionLines {0};
	/// What Yes does on a LobbyQuestion
	enum class LobbyQuestionKind : uint8_t
	{
		None,
		Leave,
		Close,
		Create,
		Kick,
		Ban,
		OpenDownload,
	};
	LobbyQuestionKind _lobbyQuestion {LobbyQuestionKind::None};
	/// The page that Yes opens in an OpenDownload question
	std::string _downloadPage;
	/// The account that a Kick or a Ban question names
	int64_t _questionAccount {0};
	/// The session that a LobbyPassword box joins
	std::string _passwordLobby;
	/// The map that the front end told the session about, by its hash, and whether the player has it
	std::optional<std::pair<std::string, bool>> _reportedMap;
	/// The front end asked for a ticket of the game of the room
	std::string _ticketGame;
	/// The network game joins the game of a lobby session: the room stays on its box
	bool _lobbyGame {false};

	std::optional<multiplayer::ConditionTemplate> _conditions;
	/// The time limit and the winning conditions of the game. The game server is the host: it gives its picks when the
	/// player joins. With no picks, the game has no conditions and the default time limit.
	uint32_t _timeLimit {multiplayer::k_DefaultTimeLimitMinutes};
	std::vector<game_end::ConditionPick> _conditionPicks;
	bool _ready {false};
};

/// The notice of the game: the click sound of the front end, and a flash of the window or of the browser tab when the
/// window does not have the focus
void GiveLobbyNotice(const online::lobby::LobbyNotice& notice);

} // namespace openblack::gui
