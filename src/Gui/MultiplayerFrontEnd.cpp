/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "MultiplayerFrontEnd.h"

#include <algorithm>
#include <chrono>
#include <iterator>
#include <utility>

#include <LobbyApiJson.h>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "ECS/Systems/ClanCreatureSystemInterface.h"
#include "ECS/Systems/LobbyClientSystemInterface.h"
#include "ECS/Systems/LobbyRoomSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "Online/ConnectionLostNotice.h"
#include "Online/GameBuildId.h"
#include "Online/GodsRingMap.h"
#include "Online/GodsRingMapPackage.h"
#include "Online/LanDiscoveryInterface.h"
#include "Online/MapDownload.h"
#include "Online/NetworkSession.h"
#include "Online/OnlineMapStoreInterface.h"
#include "TextDatabase.h"

using namespace openblack::gui;
using namespace openblack::gui::multiplayer;

namespace
{

/// The path of a wss:// address, for the browser, which opens a socket only on the page's own host
std::string PathOf(std::string_view url)
{
	const auto scheme = url.find("://");
	if (scheme == std::string_view::npos)
	{
		return std::string(url);
	}
	const auto path = url.find('/', scheme + 3);
	return path == std::string_view::npos ? std::string("/") : std::string(url.substr(path));
}

std::string ChannelOf(std::string_view serverId)
{
	return std::string(openblack::lobby_api::k_ServerChannelPrefix) + std::string(serverId);
}

} // namespace

MultiplayerFrontEnd::MultiplayerFrontEnd(Services services, Settings settings)
    : _services(std::move(services))
    , _settings(std::move(settings))
    , _maps(ParseLocalMaps(_settings.localMaps))
    , _ownBuild(online::build_id::Own())
{
	if (_services.lobby != nullptr)
	{
		_listener = _services.lobby->AddEventListener([this](const lobby_api::PushEvent& event) { HandleEvent(event); });
	}
	// The default connection is the internet one, else the local network
	const auto connections = GetConnections();
	if (!connections.empty())
	{
		_connection = connections.size() - 1;
	}
	_flow = multiplayer::FirstFlow(_settings.start);
	// The site's lobby opens the login box at once, as Next on the internet does. With no lobby, the box tells the player.
	if (_flow.start == multiplayer::FrontEndStart::SiteLobby)
	{
		if (HasInternetConnection())
		{
			EnterLogin();
		}
		else
		{
			Show(Message::NoConnections);
		}
	}
}

MultiplayerFrontEnd::~MultiplayerFrontEnd()
{
	LeaveRoom();
	if (_services.lobbyRoom != nullptr)
	{
		_services.lobbyRoom->WatchList(false);
	}
	if (_services.lobby != nullptr)
	{
		_services.lobby->WatchServers(false);
		WatchMainRoom(false);
		if (_listener.has_value())
		{
			_services.lobby->RemoveEventListener(*_listener);
		}
	}
	if (_services.lan != nullptr)
	{
		_services.lan->Stop();
	}
}

void MultiplayerFrontEnd::Update()
{
	if (_services.poll)
	{
		_services.poll(*this);
	}
	SendDelayedPieces();
	const bool inLanRoom = _room.has_value() && (_flow.box == Box::Room || _flow.box == Box::Conditions);
	if (_services.lan != nullptr && _flow.kind == LobbyKind::Lan && (_flow.box == Box::GameList || inLanRoom))
	{
		_services.lan->Poll();
		HideLanGameNames();
		if (inLanRoom)
		{
			FollowLanRoom();
		}
	}
	if (_askSiteAgain && _services.lobby != nullptr &&
	    _services.lobby->GetState() != ecs::systems::LobbySessionState::LoggingIn)
	{
		_askSiteAgain = false;
		if (_flow.box == Box::Login && !_busy && _message == Message::None)
		{
			EnterLogin();
		}
	}
	FollowSession();
	FollowLanChat();
	FollowStart();
	FollowMapDownload();
	FollowLobbySession();
	if (_flow.box == Box::GameList)
	{
		FollowSelectedGame();
	}
	// The lobby ended the session, for example after a ban: the game list and the room need it
	if (_loggedIn && _flow.kind == LobbyKind::Internet && _services.lobby != nullptr &&
	    _services.lobby->GetState() == ecs::systems::LobbySessionState::LoggedOut && !IsStarted())
	{
		_loggedIn = false;
		const bool lobbyBox = _flow.box == Box::LobbyList || _flow.box == Box::CreateLobby || _flow.box == Box::LobbyRoom;
		if (_flow.box == Box::GameList || _flow.box == Box::Room || _flow.box == Box::Conditions || lobbyBox)
		{
			++_generation;
			_busy = false;
			LeaveRoom();
			ForgetLobbyRoom();
			_services.lobby->WatchServers(false);
			_flow.box = Box::Login;
			_message = Message::ConnectionFailed;
		}
	}
}

const openblack::online::NetworkSession* MultiplayerFrontEnd::Session() const
{
	return _services.network != nullptr ? _services.network->Session() : nullptr;
}

std::optional<uint64_t> MultiplayerFrontEnd::GetRoundTrip() const
{
	const auto* session = Session();
	return _joined && session != nullptr ? session->RoundTrip() : std::nullopt;
}

bool MultiplayerFrontEnd::IsStarted() const
{
	const auto* session = Session();
	return _joined && session != nullptr && session->GetStart().has_value();
}

void MultiplayerFrontEnd::FollowSession()
{
	if (!_joining)
	{
		return;
	}
	const auto* session = Session();
	if (session == nullptr)
	{
		return;
	}
	using State = online::NetworkSession::State;
	const auto state = session->GetState();
	if (!_joined && session->GetJoined().has_value() && state != State::Ended && _lobbyGame)
	{
		// The game of a lobby session starts when its players joined: the room of the session stays on its box. The
		// player was ready in the lobby before the start, so the player is ready in the room of the game server too. The
		// game server starts the room only when each god in it is ready.
		_busy = false;
		_joined = true;
		_observer = session->GetJoined()->role == game_socket::Role::Observer;
		TakeHostPicks(session->GetJoined()->start);
		if (!_observer)
		{
			_services.network->SetReady(true);
		}
		return;
	}
	if (!_joined && session->GetJoined().has_value() && state != State::Ended)
	{
		// The server let the player in: the room opens
		_busy = false;
		_joined = true;
		_observer = session->GetJoined()->role == game_socket::Role::Observer;
		TakeHostPicks(session->GetJoined()->start);
		_flow.box = Box::Room;
		_tab = RoomTab::Chat;
		_chat.clear();
		_ready = false;
		UpdateRoom();
		return;
	}
	if (state != State::Ended || IsStarted())
	{
		return;
	}
	_joining = false;
	_busy = false;
	if (_lobbyGame)
	{
		// The game server of a lobby session refused the player, or the connection went: the box tells why
		_lobbyGame = false;
		_joined = false;
		const auto refusal =
		    session->GetEnd() == online::NetworkSession::End::Refused ? session->RefusedReason() : std::string();
		// The game server ended the room before the start: the lobby tells the players why, in the room of the session
		if (refusal == lobby_screens::k_EndedRefusal)
		{
			return;
		}
		// A file of the game data is not the server's: the box names the file (deviation 266). The player also leaves
		// the lobby room, so that no front end asks for a ticket of this game again (user, 2026-11-16).
		if (const auto text = online::DataRefusalText(session->GetEnd(), refusal, session->RefusedPath()))
		{
			if (_services.lobbyRoom != nullptr)
			{
				_services.lobbyRoom->LeaveGame();
			}
			ShowLobbyNotice(ToUtf16(*text));
			return;
		}
		ShowLobbyNotice(ToUtf16(lobby_screens::GameRefusalText(refusal, ClientKind(), VersionNeedOf(*session))));
		return;
	}
	if (_joined)
	{
		// The server removed the player, the room's server went, or the player could not come back to it
		const auto reason =
		    session->GetEnd() == online::NetworkSession::End::Refused ? session->RefusedReason() : std::string();
		_joined = false;
		if (reason == "kicked")
		{
			ShowKicked();
			return;
		}
		// The server closed the player for another version of the format of the turns: the box tells the player to
		// update the game, not that the host left
		if (reason == lobby_screens::k_VersionRefusal)
		{
			LeaveRoom();
			_flow.box = Box::GameList;
			EnterGameList();
			ShowLobbyNotice(ToUtf16(lobby_screens::VersionRefusalText(ClientKind(), VersionNeedOf(*session))));
			return;
		}
		Show(Message::HostLeft);
		return;
	}
	const auto refusal = session->GetEnd() == online::NetworkSession::End::Refused ? session->RefusedReason() : std::string();
	// A file of the game data is not the server's: the box names the file (deviation 266)
	if (const auto text = online::DataRefusalText(session->GetEnd(), refusal, session->RefusedPath()))
	{
		ShowLobbyNotice(ToUtf16(*text));
		return;
	}
	// A server of another version refused the join: the box tells the player to update the game, not "Connection
	// Failed."
	if (refusal == lobby_screens::k_VersionRefusal)
	{
		ShowLobbyNotice(ToUtf16(lobby_screens::VersionRefusalText(ClientKind(), VersionNeedOf(*session))));
		return;
	}
	Show(JoinFailureMessage(refusal, _flow.kind));
}

openblack::lobby_api::ClientKind MultiplayerFrontEnd::ClientKind() const noexcept
{
	return _settings.browser ? lobby_api::ClientKind::Browser : lobby_api::ClientKind::Desktop;
}

const std::string& MultiplayerFrontEnd::OwnBuild() const
{
	return _services.lobbyRoom != nullptr ? _services.lobbyRoom->BuildId() : _ownBuild;
}

openblack::gui::lobby_screens::VersionNeed MultiplayerFrontEnd::VersionNeedOf(const online::NetworkSession& session) const
{
	return {.own = OwnBuild(), .needed = session.RefusedBuild(), .download = {}};
}

void MultiplayerFrontEnd::FollowStart()
{
	if (_services.network == nullptr)
	{
		return;
	}
	while (const auto event = _services.network->TakeStartEvent())
	{
		if (!_joined || IsStarted())
		{
			continue;
		}
		// The boxes of the start have no button: they go when the next step comes
		const bool waiting = _message == Message::WaitingForTransfer || _message == Message::SendingStartData;
		switch (*event)
		{
		case online::StartEvent::HasLand:
			Show(Message::WaitingForTransfer);
			break;
		case online::StartEvent::LacksLand:
			// The server took the player's Ready
			_ready = false;
			Show(Message::StillDownloading);
			break;
		case online::StartEvent::Transfer:
			Show(Message::SendingStartData);
			break;
		case online::StartEvent::Cancelled:
			// A player who does not have the land keeps its own box
			if (waiting)
			{
				Show(Message::OthersDownloading);
			}
			break;
		case online::StartEvent::Stopped:
			// A player left during the start: the boxes of the start go, with no message
			if (waiting)
			{
				_message = Message::None;
			}
			break;
		}
	}
}

void MultiplayerFrontEnd::ShowKicked()
{
	_messageName = _room.has_value() ? ToUtf16(_room->hostname) : std::u16string();
	Show(Message::KickedFromGame);
}

bool MultiplayerFrontEnd::TakeLeft()
{
	return std::exchange(_left, false);
}

bool MultiplayerFrontEnd::HasLanConnection() const
{
	return _services.lan != nullptr && _services.lan->IsAvailable();
}

bool MultiplayerFrontEnd::HasInternetConnection() const
{
	return _services.lobby != nullptr && _services.lobby->IsConfigured();
}

std::vector<LobbyKind> MultiplayerFrontEnd::GetConnections() const
{
	std::vector<LobbyKind> kinds;
	if (HasLanConnection())
	{
		kinds.push_back(LobbyKind::Lan);
	}
	if (HasInternetConnection())
	{
		kinds.push_back(LobbyKind::Internet);
	}
	return kinds;
}

void MultiplayerFrontEnd::SelectConnection(std::optional<size_t> line)
{
	_connection = line.has_value() && *line < GetConnections().size() ? line : std::nullopt;
}

void MultiplayerFrontEnd::Next()
{
	if (_busy || _message != Message::None)
	{
		return;
	}
	switch (_flow.box)
	{
	case Box::ChooseConnection:
		if (GetConnections().empty())
		{
			Show(Message::NoConnections);
			return;
		}
		if (!_connection.has_value())
		{
			return;
		}
		multiplayer::Next(_flow);
		break;
	case Box::FindGames:
		multiplayer::Next(_flow);
		if (_flow.box == Box::GameList)
		{
			EnterGameList();
		}
		else if (_flow.box == Box::Login)
		{
			EnterLogin();
		}
		break;
	case Box::Room:
		multiplayer::Next(_flow);
		break;
	case Box::Login:
	case Box::GameList:
	case Box::Conditions:
	case Box::LobbyList:
	case Box::CreateLobby:
	case Box::LobbyRoom:
		break;
	}
}

void MultiplayerFrontEnd::Back()
{
	if (_message != Message::None)
	{
		return;
	}
	// A call in progress is dropped: its answer comes to a box that moved on
	++_generation;
	_busy = false;
	switch (_flow.box)
	{
	case Box::GameList:
		if (_flow.kind == LobbyKind::Internet && _services.lobby != nullptr)
		{
			_services.lobby->WatchServers(false);
		}
		if (_flow.kind == LobbyKind::Lan && _services.lan != nullptr)
		{
			_services.lan->Stop();
		}
		multiplayer::Back(_flow);
		// A session of the site needs no login box: the player goes back to the box before it
		if (_flow.box == Box::Login && _services.lobby != nullptr && _services.lobby->IsSignedInFromSite())
		{
			multiplayer::Back(_flow);
		}
		break;
	case Box::Room:
	case Box::Conditions:
		LeaveRoom();
		multiplayer::Back(_flow);
		EnterGameList();
		break;
	case Box::LobbyList:
		if (_services.lobbyRoom != nullptr)
		{
			_services.lobbyRoom->WatchList(false);
		}
		WatchMainRoom(false);
		multiplayer::Back(_flow);
		break;
	case Box::CreateLobby:
		// Back from the settings of the room goes to the room and keeps the settings
		if (_editsLobby)
		{
			_editsLobby = false;
			_flow.box = Box::LobbyRoom;
			break;
		}
		EnterLobbyList();
		break;
	case Box::LobbyRoom:
		LeaveLobby();
		break;
	default:
		multiplayer::Back(_flow);
		break;
	}
	// Back on a first box leaves the front end
	if (_flow.left)
	{
		_left = true;
	}
}

void MultiplayerFrontEnd::AnswerMessage(Answer answer)
{
	const auto message = std::exchange(_message, Message::None);
	switch (message)
	{
	case Message::NotRegistered:
		// Yes opens the registration page of the lobby's site
		if (answer == Answer::Yes && _services.openPage && !_settings.registerPage.empty())
		{
			_services.openPage(_settings.registerPage);
		}
		break;
	case Message::EmailRequired:
		// Yes opens the account page of the lobby's site, where the player adds an email address. The player then logs
		// in again.
		if (answer == Answer::Yes && _services.openPage && !_settings.accountPage.empty())
		{
			_services.openPage(_settings.accountPage);
		}
		break;
	case Message::NoConnections:
		// The site's lobby has no box before it: the front end closes
		if (_flow.start == multiplayer::FrontEndStart::SiteLobby)
		{
			_left = true;
		}
		break;
	case Message::HostLeft:
	case Message::KickedFromGame:
		LeaveRoom();
		_flow.box = Box::GameList;
		EnterGameList();
		break;
	case Message::CouldNotDownloadMap:
		// OK does not start the download again, so that one failure shows one box (deviation 257). A new map of the
		// room, a new map set of the host, or a new entry into the room starts it again from the kept bytes.
		break;
	case Message::LobbyNotice:
	case Message::LobbyQuestion:
	case Message::LobbyPassword:
	case Message::LobbyCode:
	case Message::LobbyNewPassword:
		AnswerLobbyMessage(message, answer);
		break;
	default:
		break;
	}
}

void MultiplayerFrontEnd::EnterLogin()
{
	// A player with a session goes to the list at once
	if (UsesLobbySessions() && _services.lobby->GetState() == ecs::systems::LobbySessionState::LoggedIn &&
	    !_services.lobby->IsEmailRequired())
	{
		// The sign-in at the start of the game opens no push channel. The front end needs the events of the lobby, so
		// the session continues with the push channel open.
		_services.lobby->ResumeSession([](ecs::systems::LobbyResult<lobby_api::AccountRef>&&) {});
		_loggedIn = true;
		EnterGameList();
		return;
	}
	SignInFromSite();
}

void MultiplayerFrontEnd::SignInFromSite()
{
	auto* lobby = _services.lobby;
	if (_flow.kind != LobbyKind::Internet || lobby == nullptr || !lobby->CanSignInFromSite())
	{
		return;
	}
	_busy = true;
	const auto generation = ++_generation;
	lobby->SignInFromSite([this, generation](ecs::systems::LobbyResult<lobby_api::AccountRef>&& result) {
		if (generation != _generation)
		{
			return;
		}
		_busy = false;
		if (!result.Ok())
		{
			// The lobby client continues a stored session, as at the start of the game: the login box asks again later
			if (result.error.kind == ecs::systems::LobbyErrorKind::Busy)
			{
				_askSiteAgain = true;
			}
			// Nobody is signed in on the site, or the page cannot ask: the login box stays for a name and a password
			return;
		}
		// The lobby refuses the server list until the account has an email address
		if (_services.lobby->IsEmailRequired())
		{
			Show(Message::EmailRequired);
			return;
		}
		_loggedIn = true;
		EnterGameList();
	});
}

void MultiplayerFrontEnd::Login(std::u16string name, std::u16string password)
{
	if (_busy || _message != Message::None)
	{
		return;
	}
	_loginName = std::move(name);
	switch (CheckLogin(_loginName, password))
	{
	case LoginProblem::InvalidDetails:
		Show(Message::InvalidDetails);
		return;
	case LoginProblem::IncorrectPassword:
		Show(Message::IncorrectPassword);
		return;
	case LoginProblem::None:
		break;
	}
	if (_services.lobby == nullptr)
	{
		Show(Message::IncorrectPassword);
		return;
	}
	_busy = true;
	const auto generation = ++_generation;
	auto nameUtf8 = ToUtf8(_loginName);
	_services.lobby->Login(
	    nameUtf8, ToUtf8(password), [this, generation, nameUtf8](ecs::systems::LobbyResult<lobby_api::AccountRef>&& result) {
		    if (generation != _generation)
		    {
			    return;
		    }
		    if (result.Ok())
		    {
			    _busy = false;
			    // The lobby refuses the server list until the account has an email address
			    if (_services.lobby->IsEmailRequired())
			    {
				    Show(Message::EmailRequired);
				    return;
			    }
			    _loggedIn = true;
			    EnterGameList();
			    return;
		    }
		    const auto kind = result.error.kind;
		    if (!AsksAboutName(kind))
		    {
			    _busy = false;
			    Show(LoginFailureMessage(kind, std::nullopt));
			    return;
		    }
		    // The lobby gives one answer for an unknown name and a wrong password: a name that is free
		    // has no account
		    _services.lobby->CheckAccountName(
		        nameUtf8, [this, generation, kind](ecs::systems::LobbyResult<lobby_api::AccountNameCheck>&& check) {
			        if (generation != _generation)
			        {
				        return;
			        }
			        _busy = false;
			        const auto available = check.Ok() ? std::optional(check.value->available) : std::nullopt;
			        Show(LoginFailureMessage(kind, available));
		        });
	    });
}

std::span<const openblack::lobby_api::ServerEntry> MultiplayerFrontEnd::GetGames() const
{
	if (_flow.kind == LobbyKind::Lan)
	{
		return _services.lan != nullptr ? _services.lan->GetServers() : std::span<const lobby_api::ServerEntry> {};
	}
	return _services.lobby != nullptr ? _services.lobby->GetKnownServers() : std::span<const lobby_api::ServerEntry> {};
}

std::vector<size_t> MultiplayerFrontEnd::GetShownGames() const
{
	return FilteredGames(GetGames(), _filter, !_selectedGame.has_value());
}

void MultiplayerFrontEnd::SelectGame(std::optional<size_t> game)
{
	const auto games = GetGames();
	_selectedGame = game.has_value() && *game < games.size() ? game : std::nullopt;
	_selectedId = _selectedGame.has_value() ? games[*_selectedGame].id : std::string();
}

void MultiplayerFrontEnd::FollowSelectedGame()
{
	if (!_selectedGame.has_value() || _selectedId.empty())
	{
		return;
	}
	const auto games = GetGames();
	if (*_selectedGame < games.size() && games[*_selectedGame].id == _selectedId)
	{
		return;
	}
	const auto found = std::ranges::find(games, _selectedId, &lobby_api::ServerEntry::id);
	if (found == games.end())
	{
		_selectedGame.reset();
		_selectedId.clear();
		return;
	}
	_selectedGame = static_cast<size_t>(found - games.begin());
}

void MultiplayerFrontEnd::FollowLanRoom()
{
	const auto games = _services.lan->GetServers();
	const auto found = std::ranges::find(games, _room->id, &lobby_api::ServerEntry::id);
	if (found == games.end())
	{
		return;
	}
	const auto same = [](const lobby_api::RoomPlayer& a, const lobby_api::RoomPlayer& b) {
		return a.account.name == b.account.name && a.role == b.role;
	};
	if (std::ranges::equal(found->players, _room->players, same) && found->gamemode == _room->gamemode)
	{
		return;
	}
	_room->players = found->players;
	_room->numplayers = found->numplayers;
	_room->gamemode = found->gamemode;
	SetSeats(Seats(_room->players));
}

void MultiplayerFrontEnd::FollowLanChat()
{
	if (_flow.kind != LobbyKind::Lan || _services.network == nullptr)
	{
		return;
	}
	// The game server of the room sends the lines of the other players
	auto lines = _services.network->TakeRoomChat();
	if (!_joined || !_room.has_value())
	{
		return;
	}
	const auto names = SeatNames();
	const auto ownPlace = FindChatName(names, _settings.profileName);
	for (const auto& line : lines)
	{
		if (_services.hideName)
		{
			_services.hideName(line.from);
		}
		const auto from = ToUtf16(line.from);
		const auto text = ClampChat(ToUtf16(line.text));
		const auto place = FindChatName(names, from);
		// A line from the player self, for example a private line to the player self, shows as an own line
		if (place == ownPlace)
		{
			_chat.push_back(OwnChatLine(from, text));
		}
		else
		{
			const auto privacy =
			    !line.privateLine ? ChatPrivacy::Public : (line.team ? ChatPrivacy::Team : ChatPrivacy::Private);
			const auto god = place.has_value() ? std::optional(_seats[*place].god) : std::nullopt;
			_chat.push_back(ReceivedChatLine(from, text, privacy, god));
		}
		// The log keeps that a line came, never who spoke or the words
		if (auto logger = spdlog::get("game"))
		{
			logger->info("A chat line came on the room's game server");
		}
	}
}

void MultiplayerFrontEnd::EnterGameList()
{
	if (_flow.kind == LobbyKind::Internet && UsesLobbySessions())
	{
		EnterLobbyList();
		return;
	}
	_flow.box = Box::GameList;
	_selectedGame.reset();
	_selectedId.clear();
	_filter.clear();
	if (_flow.kind == LobbyKind::Lan)
	{
		if (_services.lan != nullptr)
		{
			_services.lan->Start();
		}
		return;
	}
	RefreshGames();
}

void MultiplayerFrontEnd::RefreshGames()
{
	if (_flow.kind == LobbyKind::Lan)
	{
		if (_services.lan != nullptr)
		{
			_services.lan->Start();
		}
		return;
	}
	if (_services.lobby == nullptr)
	{
		return;
	}
	_services.lobby->WatchServers(true);
	_busy = true;
	const auto generation = ++_generation;
	_services.lobby->GetServers([this, generation](ecs::systems::LobbyResult<lobby_api::ServerList>&& result) {
		if (generation != _generation)
		{
			return;
		}
		_busy = false;
		if (!result.Ok())
		{
			Show(Message::ConnectionFailed);
		}
		// A list that shrank loses the pick of a game that went
		FollowSelectedGame();
	});
	// The names of the lobby's lands go in the list of the lands, for the lands of the games
	GetLobbyMaps({});
}

void MultiplayerFrontEnd::GetLobbyMaps(std::function<void(bool ok)> then)
{
	if (_flow.kind != LobbyKind::Internet || _services.lobby == nullptr)
	{
		if (then)
		{
			then(false);
		}
		return;
	}
	_services.lobby->GetMaps([this, then = std::move(then)](ecs::systems::LobbyResult<lobby_api::MapList>&& result) {
		if (result.Ok())
		{
			_lobbyMaps = std::move(result.value->maps);
			for (const auto& map : _lobbyMaps)
			{
				if (!FindLand(_maps, map.file).has_value())
				{
					_maps.push_back(LocalMap {.name = ToUtf16(map.name), .file = map.file, .players = map.players});
				}
			}
		}
		if (then)
		{
			then(result.Ok());
		}
	});
}

void MultiplayerFrontEnd::FetchRoomMap(std::string sha256, std::string land)
{
	_roomMapHash = sha256;
	_mapFailed = false;
	if (_mapDownload != nullptr)
	{
		_mapDownload->Stop();
	}
	if (_services.maps == nullptr || _services.lobby == nullptr)
	{
		return;
	}
	GetLobbyMaps([this, sha256 = std::move(sha256), land = std::move(land)](bool ok) {
		// The player left the room, or the room has a different land now
		if (_roomMapHash != sha256)
		{
			return;
		}
		const auto map = ok ? online::MapDownload::MapOfRoom(_lobbyMaps, sha256, land) : std::nullopt;
		if (!map.has_value())
		{
			_mapFailed = true;
			return;
		}
		if (_mapDownload == nullptr)
		{
			auto* lobby = _services.lobby;
			auto lastError = _lastPieceError;
			// The pieces come from the lobby, or from the site for a map with a package (deviation 257)
			auto fetch = [this, lobby, lastError](const lobby_api::OnlineMap& wanted, uint64_t offset, uint64_t count,
			                                      auto done) {
				// The tests have no game log
				if (const auto log = spdlog::get("game"); log != nullptr)
				{
					SPDLOG_LOGGER_INFO(log, "The map download asks for {} bytes from byte {} of {}", count, offset,
					                   wanted.file);
				}
				auto send = [lobby, lastError, wanted, offset, count, done = std::move(done)]() mutable {
					lobby->DownloadMapPiece(
					    wanted, offset, count,
					    [lastError, done = std::move(done)](ecs::systems::LobbyResult<lobby_api::FilePiece>&& piece) mutable {
						    if (!piece.Ok())
						    {
							    *lastError = {piece.error.status, static_cast<int32_t>(piece.error.kind)};
						    }
						    done(std::move(piece.value));
					    });
				};
				if (_settings.mapPieceDelayMs == 0)
				{
					send();
					return;
				}
				// The game gives no clock of its own, so the delay uses the clock of the computer
				_delayedPieces.emplace_back(NowMs() + _settings.mapPieceDelayMs, std::move(send));
			};
			// A map with a package: the game adds the village of its own game data to the package (deviation 249)
			auto assemble = [read = _services.readGameFile,
			                 line = _mapFailureLine](const lobby_api::OnlineMap& wanted,
			                                         std::vector<uint8_t> bytes) -> std::optional<std::vector<uint8_t>> {
				if (wanted.packageSha256.empty())
				{
					return bytes;
				}
				const auto templateMap = read ? read(gods_ring_map::k_TemplateMap) : std::nullopt;
				auto map = gods_ring_map_package::AssembleDownloaded(
				    wanted, bytes,
				    templateMap.has_value() ? std::optional<std::span<const uint8_t>>(*templateMap) : std::nullopt);
				if (const auto* failure = std::get_if<gods_ring_map_package::Failure>(&map); failure != nullptr)
				{
					// The tests have no game log
					if (const auto log = spdlog::get("game"); log != nullptr)
					{
						SPDLOG_LOGGER_ERROR(log, "The map {} does not come from its package: {}", wanted.file,
						                    gods_ring_map_package::TextOf(*failure));
					}
					*line = gods_ring_map_package::BoxLineOf(*failure);
					return std::nullopt;
				}
				return std::move(std::get<std::vector<uint8_t>>(map));
			};
			_mapDownload = std::make_unique<online::MapDownload>(*_services.maps, std::move(fetch), std::move(assemble));
		}
		if (const auto log = spdlog::get("game"); log != nullptr)
		{
			SPDLOG_LOGGER_INFO(log, "The map download starts or continues: {} ({}), {} bytes kept", map->file, map->sha256,
			                   _mapDownload->KeptBytes(map->sha256));
		}
		_mapFailureLine->clear();
		_mapDownload->Start(*map);
	});
}

void MultiplayerFrontEnd::SendDelayedPieces()
{
	if (_delayedPieces.empty())
	{
		return;
	}
	const auto now = NowMs();
	std::vector<std::function<void()>> due;
	std::erase_if(_delayedPieces, [now, &due](auto& delayed) {
		if (delayed.first > now)
		{
			return false;
		}
		due.push_back(std::move(delayed.second));
		return true;
	});
	for (auto& send : due)
	{
		send();
	}
}

void MultiplayerFrontEnd::FollowMapDownload()
{
	if (_flow.kind != LobbyKind::Internet || !_room.has_value() || !_joining || IsStarted())
	{
		return;
	}
	// The room's game server gives the lobby its land after it opens, so the game list can have a newer hash
	const auto games = GetGames();
	const auto current = std::ranges::find(games, _room->id, &lobby_api::ServerEntry::id);
	const auto& hash = current != games.end() ? current->map : _room->map;
	if (!hash.empty() && hash != _roomMapHash)
	{
		FetchRoomMap(hash, current != games.end() ? current->land : _room->land);
	}
	const bool failed =
	    _mapFailed || (_mapDownload != nullptr && _mapDownload->GetState() == online::MapDownload::State::Failed);
	if (failed && _flow.box == Box::Room && _message == Message::None)
	{
		ReportMapFailure();
		_mapFailed = false;
		if (_mapDownload != nullptr)
		{
			_mapDownload->Stop();
		}
		Show(Message::CouldNotDownloadMap);
	}
}

void MultiplayerFrontEnd::ReportMapFailure()
{
	const auto map = online::MapDownload::MapOfRoom(_lobbyMaps, _roomMapHash);
	std::string_view step = "list";
	uint64_t offset = 0;
	if (!_mapFailed && _mapDownload != nullptr)
	{
		switch (_mapDownload->GetFailure())
		{
		case online::MapDownload::Failure::Piece:
			step = "piece";
			offset = _mapDownload->GetFailedOffset();
			break;
		case online::MapDownload::Failure::Check:
			step = "check";
			break;
		case online::MapDownload::Failure::Store:
			step = "store";
			break;
		case online::MapDownload::Failure::None:
			break;
		}
	}
	const auto [status, error] = *_lastPieceError;
	auto event = online::MapDownload::ReportOf(_roomMapHash, map.has_value() ? &*map : nullptr, step, offset, status, error);
	// The tests have no game log
	if (const auto log = spdlog::get("game"); log != nullptr)
	{
		SPDLOG_LOGGER_WARN(log, "The map download of {} failed at the step {}: byte {}, HTTP status {}, error kind {}",
		                   _roomMapHash, step, offset, status, error);
	}
	*_lastPieceError = {0, 0};
	if (_services.report)
	{
		_services.report(event);
	}
}

void MultiplayerFrontEnd::Join(std::u16string password)
{
	if (_busy || _message != Message::None || !_selectedGame.has_value() || _services.network == nullptr)
	{
		return;
	}
	const auto games = GetGames();
	if (*_selectedGame >= games.size())
	{
		return;
	}
	const auto& server = games[*_selectedGame];
	_busy = true;
	++_generation;
	if (_flow.kind == LobbyKind::Lan)
	{
		_room = server;
		RoomOpened({}, std::move(password));
		return;
	}
	if (_services.lobby == nullptr)
	{
		_busy = false;
		Show(Message::ConnectionFailed);
		return;
	}
	RequestTicket(server, game_socket::Role::God, std::move(password));
}

void MultiplayerFrontEnd::RequestTicket(const lobby_api::ServerEntry& server, game_socket::Role role, std::u16string password)
{
	const auto generation = _generation;
	const auto asked = std::chrono::steady_clock::now();
	LogConnection(fmt::format("The client asks the lobby for a ticket of the {} for game server {}",
	                          game_socket::RoleName(role), server.id));
	_services.lobby->RequestJoinTicket(
	    server.id, role,
	    [this, generation, server, role, asked,
	     password = std::move(password)](ecs::systems::LobbyResult<lobby_api::JoinTicket>&& result) mutable {
		    if (generation != _generation)
		    {
			    return;
		    }
		    const auto milliseconds =
		        std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - asked).count();
		    if (!result.Ok())
		    {
			    LogConnection(fmt::format("The lobby gave no ticket after {} ms: HTTP status {}, problem \"{}\"", milliseconds,
			                              result.error.status, result.error.code));
			    // The gods fill the room, or the game started and the account has no god in it: the player joins as an
			    // observer (MP-Q12)
			    if (role == game_socket::Role::God && (result.error.code == lobby_api::problems::k_ServerFull ||
			                                           result.error.code == lobby_api::problems::k_GameStarted))
			    {
				    RequestTicket(server, game_socket::Role::Observer, std::move(password));
				    return;
			    }
			    _busy = false;
			    Show(TicketFailureMessage(result.error.kind, result.error.code));
			    return;
		    }
		    LogConnection(fmt::format("The lobby gave a ticket after {} ms", milliseconds));
		    _room = server;
		    _room->url = result.value->url;
		    RoomOpened(std::move(result.value->ticket), std::move(password));
	    });
}

void MultiplayerFrontEnd::LogConnection(std::string_view text) const
{
	if (_services.network != nullptr)
	{
		_services.network->LogConnection(text);
	}
}

void MultiplayerFrontEnd::RoomOpened(std::string ticket, std::u16string password)
{
	const auto lanName = _flow.kind == LobbyKind::Lan ? ToUtf8(_settings.profileName) : std::string();
	_joined = false;
	_observer = false;
	// The browser opens a game socket only on the page's own host
	_joining = _services.network->Join(ecs::systems::NetworkJoin {
	    .url = _settings.browser ? PathOf(_room->url) : _room->url,
	    .ticket = std::move(ticket),
	    .gamePassword = ToUtf8(password),
	    .name = lanName,
	    .testAuthorities = std::nullopt,
	    .fromCommandLine = false,
	    .partAt = std::nullopt,
	    .partAgain = false,
	    .testCreatureFile = std::nullopt,
	    .origin = _flow.kind == LobbyKind::Lan ? online::GameOrigin::Lan : online::GameOrigin::InternetLobby,
	    // Only a room that the search of the local network found gives the key of its server
	    .serverKey = _flow.kind == LobbyKind::Lan ? online::server_key::ParseHex(_room->key) : std::nullopt,
	    .testBuildId = std::nullopt,
	    .roomName = _room->hostname,
	});
	if (!_joining)
	{
		_busy = false;
		Show(JoinFailureMessage({}, _flow.kind));
	}
}

void MultiplayerFrontEnd::TakeHostPicks(const std::optional<game_socket::Start>& start)
{
	_timeLimit = multiplayer::k_DefaultTimeLimitMinutes;
	_conditionPicks.clear();
	if (!start.has_value())
	{
		return;
	}
	_timeLimit = start->timeLimit.value_or(multiplayer::k_DefaultTimeLimitMinutes);
	for (const auto& each : start->conditions)
	{
		_conditionPicks.push_back(
		    {.condition = static_cast<game_end::Condition>(each.condition), .value = static_cast<int32_t>(each.value)});
	}
}

void MultiplayerFrontEnd::UpdateRoom()
{
	_seats = Seats(_room->players);
	HideSeatNames();
	_shownSeat.reset();
	_pickedName.reset();
	// The lines of a player who left the room go. The game asks again when that player comes back.
	std::erase_if(_details, [this](const auto& entry) {
		return std::ranges::none_of(_seats, [&entry](const Seat& seat) { return seat.account.id == entry.first; });
	});
	_shownClan.reset();
	_shownLogo.reset();
	_myClans.clear();
	// The player's own clan in the room, from the server's list, or no clan
	const auto* own = GetOwnSeat();
	KeepUsedClan(own != nullptr ? own->clan : std::nullopt);
	const auto land = GetServerLand();
	_shownLand = land;
	_conditions = land.has_value() ? FindConditions(_settings.conditionTemplate, _maps.at(*land).file) : std::nullopt;
	if (_flow.kind != LobbyKind::Internet || _services.lobby == nullptr)
	{
		return;
	}
	_services.lobby->WatchChannel(ChannelOf(_room->id), true);
	const auto generation = _generation;
	_services.lobby->GetMyClans([this, generation](ecs::systems::LobbyResult<lobby_api::ClanList>&& result) {
		if (generation == _generation && result.Ok())
		{
			_myClans = std::move(result.value->clans);
		}
	});
}

void MultiplayerFrontEnd::LeaveRoom()
{
	if (_room.has_value() && _flow.kind == LobbyKind::Internet && _services.lobby != nullptr)
	{
		_services.lobby->WatchChannel(ChannelOf(_room->id), false);
	}
	// After the start the network game keeps the session for the game
	if (_joining && !IsStarted() && _services.network != nullptr)
	{
		_services.network->Leave();
	}
	_joining = false;
	_room.reset();
	_roomMapHash.clear();
	_mapFailed = false;
	if (_mapDownload != nullptr)
	{
		_mapDownload->Stop();
	}
	_joined = false;
	_observer = false;
	_ready = false;
	_seats.clear();
	_details.clear();
	_chat.clear();
}

const openblack::lobby_api::ServerEntry* MultiplayerFrontEnd::GetRoomServer() const
{
	return _room.has_value() ? &*_room : nullptr;
}

const Seat* MultiplayerFrontEnd::GetOwnSeat() const
{
	if (_flow.kind == LobbyKind::Lan)
	{
		const auto name = ToUtf8(_settings.profileName);
		const auto found = std::ranges::find(_seats, name, [](const Seat& seat) { return seat.account.name; });
		return found != _seats.end() ? &*found : nullptr;
	}
	if (_services.lobby == nullptr)
	{
		return nullptr;
	}
	const auto account = _services.lobby->GetAccount();
	if (!account.has_value())
	{
		return nullptr;
	}
	const auto found = std::ranges::find(_seats, account->id, [](const Seat& seat) { return seat.account.id; });
	return found != _seats.end() ? &*found : nullptr;
}

std::u16string MultiplayerFrontEnd::GetPlayerName() const
{
	if (_flow.kind == LobbyKind::Internet && _services.lobby != nullptr)
	{
		if (const auto account = _services.lobby->GetAccount(); account.has_value())
		{
			return ToUtf16(account->name);
		}
		return _loginName;
	}
	return _settings.profileName;
}

void MultiplayerFrontEnd::SendChat(std::u16string_view text)
{
	const auto line = ClampChat(text);
	// The game sends no line of only spaces
	if (!HasChatText(line) || !_joined || !_room.has_value())
	{
		return;
	}
	// On the internet the game shows its own line at once and the lobby sends it to the other players. A picked
	// player gets a private line, as on the local network. The lobby sends the line back to the sender too, and the
	// game leaves that copy out
	if (_flow.kind == LobbyKind::Internet && _services.lobby != nullptr)
	{
		const auto own = GetPlayerName();
		const auto names = SeatNames();
		const auto picked = _pickedName.has_value() ? std::optional(ToUtf16(*_pickedName)) : std::nullopt;
		const auto plan = PlanRoomChat(
		    names, own, picked.has_value() ? std::optional<std::u16string_view>(*picked) : std::nullopt, std::nullopt);
		if (plan.ownLine)
		{
			_chat.push_back(OwnChatLine(own, line));
		}
		for (const auto& send : plan.sends)
		{
			std::optional<int64_t> to;
			if (!send.to.empty())
			{
				const auto seat = std::ranges::find_if(
				    _seats, [&send](const Seat& s) { return SameChatName(ToUtf16(s.account.name), send.to); });
				to = seat != _seats.end() ? std::optional(seat->account.id) : std::nullopt;
			}
			_services.lobby->SendChatLine(ChannelOf(_room->id), ToUtf8(line), to,
			                              [](ecs::systems::LobbyResult<ecs::systems::LobbyDone>&&) {});
		}
	}
	// On the local network the room's game server sends the line to the other players, as the host's lobby does. A
	// picked player gets a private line. The game shows its own line at once.
	else if (_flow.kind == LobbyKind::Lan && _services.network != nullptr)
	{
		const auto names = SeatNames();
		const auto picked = _pickedName.has_value() ? std::optional(ToUtf16(*_pickedName)) : std::nullopt;
		const auto plan =
		    PlanRoomChat(names, _settings.profileName,
		                 picked.has_value() ? std::optional<std::u16string_view>(*picked) : std::nullopt, std::nullopt);
		if (plan.ownLine)
		{
			_chat.push_back(OwnChatLine(_settings.profileName, line));
		}
		for (const auto& send : plan.sends)
		{
			_services.network->SendRoomChat(ToUtf8(line), ToUtf8(send.to), send.team);
		}
	}
}

void MultiplayerFrontEnd::HandleEvent(const lobby_api::PushEvent& event)
{
	if (_mainRoom.Apply(event))
	{
		return;
	}
	if (!_room.has_value())
	{
		return;
	}
	const auto channel = ChannelOf(_room->id);
	if (event.type == lobby_api::events::k_ChatLine)
	{
		const auto line = lobby_api::ParseChatLine(event.data);
		if (!line.has_value() || line->channel != channel)
		{
			return;
		}
		const auto account = _services.lobby != nullptr ? _services.lobby->GetAccount() : std::nullopt;
		// The game showed its own line when the player sent it. A private line to the player self shows a second time
		// as an own line, as on the local network.
		if (account.has_value() && account->id == line->from.id)
		{
			if (line->to.has_value() && line->to->id == account->id)
			{
				_chat.push_back(OwnChatLine(ToUtf16(line->from.name), ClampChat(ToUtf16(line->text))));
			}
			return;
		}
		const auto seat = std::ranges::find(_seats, line->from.id, [](const Seat& s) { return s.account.id; });
		const auto god = seat != _seats.end() ? std::optional(seat->god) : std::nullopt;
		// A line with one player in "to" is a private line
		const auto privacy = line->to.has_value() ? ChatPrivacy::Private : ChatPrivacy::Public;
		_chat.push_back(ReceivedChatLine(ToUtf16(line->from.name), ClampChat(ToUtf16(line->text)), privacy, god));
		// The log keeps neither the words nor the name of the player, because the log goes with the error reports
		if (auto logger = spdlog::get("game"))
		{
			logger->info("A chat line came on the room's channel");
		}
		return;
	}
	if (event.type == lobby_api::events::k_RoomChanged)
	{
		const auto change = lobby_api::ParseRoomChange(event.data);
		if (!change.has_value() || change->server != _room->id)
		{
			return;
		}
		_room->players = change->players;
		_room->numplayers =
		    static_cast<int32_t>(std::ranges::count(change->players, std::string("god"), &lobby_api::RoomPlayer::role));
		if (!change->gamemode.empty())
		{
			_room->gamemode = change->gamemode;
		}
		SetSeats(Seats(_room->players));
		return;
	}
	if (event.type == lobby_api::events::k_ServerBanned)
	{
		// A ban of the room's server takes the player out of the room before the start, as a kick from the game does
		const auto ban = lobby_api::ParseServerBanned(event.data);
		if (!ban.has_value() || ban->server != _room->id || IsStarted())
		{
			return;
		}
		++_generation;
		_busy = false;
		ShowKicked();
		LeaveRoom();
		return;
	}
	if (event.type == lobby_api::events::k_RoomClanChosen)
	{
		const auto choice = lobby_api::ParseRoomClanChoice(event.data);
		if (!choice.has_value() || choice->server != _room->id)
		{
			return;
		}
		for (auto& seat : _seats)
		{
			if (seat.account.id == choice->account.id)
			{
				seat.clan = choice->clan.has_value() ? std::optional(choice->clan->id) : std::nullopt;
			}
		}
		if (const auto* own = GetOwnSeat(); own != nullptr && own->account.id == choice->account.id)
		{
			KeepUsedClan(own->clan);
		}
	}
}

std::optional<size_t> MultiplayerFrontEnd::GetServerLand() const
{
	return _room.has_value() ? FindLand(_maps, _room->land) : std::nullopt;
}

void MultiplayerFrontEnd::HideSeatNames() const
{
	if (_services.hideName)
	{
		std::ranges::for_each(_seats, [this](const Seat& seat) { _services.hideName(seat.account.name); });
	}
}

void MultiplayerFrontEnd::HideLanGameNames() const
{
	if (_services.hideName && _services.lan != nullptr)
	{
		for (const auto& game : _services.lan->GetServers())
		{
			std::ranges::for_each(game.players,
			                      [this](const lobby_api::RoomPlayer& player) { _services.hideName(player.account.name); });
		}
	}
}

void MultiplayerFrontEnd::SetSeats(std::vector<Seat> seats)
{
	_seats = std::move(seats);
	HideSeatNames();
	// The pick stays on its player when the list changes, and goes when the player left the room
	const auto found = _pickedName.has_value()
	                       ? std::ranges::find(_seats, *_pickedName, [](const Seat& s) { return s.account.name; })
	                       : _seats.end();
	if (found == _seats.end())
	{
		_pickedName.reset();
		_shownSeat.reset();
		return;
	}
	_shownSeat = static_cast<size_t>(found - _seats.begin());
}

std::vector<std::u16string> MultiplayerFrontEnd::SeatNames() const
{
	std::vector<std::u16string> names;
	names.reserve(_seats.size());
	std::ranges::transform(_seats, std::back_inserter(names), [](const Seat& s) { return ToUtf16(s.account.name); });
	return names;
}

void MultiplayerFrontEnd::ShowSeat(std::optional<size_t> seat)
{
	_shownSeat = seat.has_value() && *seat < _seats.size() ? seat : std::nullopt;
	// The picked player also gets the player's lines of the room's chat as private lines
	_pickedName = _shownSeat.has_value() ? std::optional(_seats[*_shownSeat].account.name) : std::nullopt;
	// The game asks for the lines of a player when the player picks that player on the Player Details tab, one time
	if (!_shownSeat.has_value() || _tab != RoomTab::PlayerDetails || _flow.kind != LobbyKind::Internet ||
	    _services.lobby == nullptr || !_room.has_value())
	{
		return;
	}
	const auto account = _seats[*_shownSeat].account.id;
	if (_details.contains(account))
	{
		return;
	}
	_details.emplace(account, std::vector<PlayerDetail> {});
	_services.lobby->GetPlayerDetailLines(
	    account, _settings.gameVersion,
	    [this, account, room = _room->id](ecs::systems::LobbyResult<lobby_api::PlayerDetailLines>&& result) {
		    // An answer that comes after the player left the room has no place to go. A failed request keeps no lines.
		    if (!_room.has_value() || _room->id != room || !result.Ok())
		    {
			    return;
		    }
		    std::vector<PlayerDetail> lines;
		    lines.reserve(result.value->lines.size());
		    for (const auto& line : result.value->lines)
		    {
			    lines.push_back({.label = ToUtf16(line.label), .value = ToUtf16(line.value)});
		    }
		    _details[account] = std::move(lines);
	    });
}

std::vector<PlayerDetail> MultiplayerFrontEnd::GetShownDetails() const
{
	const auto* seat = _shownSeat.has_value() && *_shownSeat < _seats.size() ? &_seats[*_shownSeat] : GetOwnSeat();
	if (seat == nullptr)
	{
		return {};
	}
	const auto found = _details.find(seat->account.id);
	return found != _details.end() ? found->second : std::vector<PlayerDetail> {};
}

std::optional<int64_t> MultiplayerFrontEnd::GetUsedClan() const
{
	return _usedClan;
}

void MultiplayerFrontEnd::KeepUsedClan(std::optional<int64_t> clan)
{
	_usedClan = clan;
	// At the start, the network game tells whether the god of this computer plays for a clan
	if (_services.network != nullptr)
	{
		_services.network->SetPlaysForClan(clan.has_value());
	}
	// The game asks the lobby for the creature of the clan, which the god sends at the start
	if (_services.clanCreature != nullptr)
	{
		_services.clanCreature->UseClan(clan);
	}
}

void MultiplayerFrontEnd::ShowClan(std::optional<size_t> clan)
{
	_shownClan.reset();
	_shownLogo.reset();
	_logoChanged = true;
	if (!clan.has_value() || *clan >= _myClans.size() || _services.lobby == nullptr)
	{
		return;
	}
	const auto id = _myClans[*clan].id;
	const auto generation = _generation;
	_services.lobby->GetClan(id, [this, generation](ecs::systems::LobbyResult<lobby_api::ClanDetails>&& result) {
		if (generation == _generation && result.Ok())
		{
			_shownClan = std::move(*result.value);
		}
	});
	_services.lobby->GetClanLogo(id, [this, generation, id](ecs::systems::LobbyResult<std::vector<uint8_t>>&& result) {
		if (generation != _generation || !result.Ok() || (_shownClan.has_value() && _shownClan->id != id))
		{
			return;
		}
		_shownLogo = DecodeClanLogo(*result.value);
		_logoChanged = true;
	});
}

bool MultiplayerFrontEnd::TakeLogoChanged()
{
	return std::exchange(_logoChanged, false);
}

void MultiplayerFrontEnd::UseShownClan()
{
	if (!_room.has_value() || !_shownClan.has_value() || _services.lobby == nullptr)
	{
		return;
	}
	const auto generation = _generation;
	_services.lobby->UseClan(
	    _room->id, _shownClan->id, [this, generation](ecs::systems::LobbyResult<lobby_api::UsedClan>&& result) {
		    if (generation == _generation && result.Ok())
		    {
			    KeepUsedClan(result.value->clan.has_value() ? std::optional(result.value->clan->id) : std::nullopt);
		    }
	    });
}

void MultiplayerFrontEnd::UseNoClan()
{
	if (!_room.has_value() || _services.lobby == nullptr)
	{
		return;
	}
	const auto generation = _generation;
	_services.lobby->UseClan(
	    _room->id, std::nullopt, [this, generation](ecs::systems::LobbyResult<lobby_api::UsedClan>&& result) {
		    if (generation == _generation && result.Ok())
		    {
			    KeepUsedClan(result.value->clan.has_value() ? std::optional(result.value->clan->id) : std::nullopt);
		    }
	    });
}

void MultiplayerFrontEnd::SetReady(bool ready)
{
	if (!_joined || _services.network == nullptr)
	{
		return;
	}
	_ready = ready;
	_services.network->SetReady(ready);
	// The server starts the game when its gods are ready. The room shows no box while the player waits, and the tick
	// of the Ready box takes the Ready away.
}
