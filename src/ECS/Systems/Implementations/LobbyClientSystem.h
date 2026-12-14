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

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "ECS/Systems/LobbyClientSystemInterface.h"
#include "Online/Backoff.h"
#include "Online/HttpClientInterface.h"
#include "Online/PushChannelInterface.h"
#include "Online/SiteSessionInterface.h"
#include "Online/TokenStoreInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

/// Where the lobby is
// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign): each field has a default value, so the copy has no garbage
struct LobbyClientConfig
{
	/// The https:// origin of the lobby on the desktop, for example "https://bw.example.org". In the browser it is
	/// empty: the lobby is the origin of the page.
	std::string origin;
	lobby_api::ClientKind client {lobby_api::ClientKind::Desktop};
};

/// The times of the client
namespace lobby_times
{
/// The client gets a new access token this long before the old one stops, so that a call does not arrive late
constexpr std::chrono::seconds k_RefreshMargin {30};
/// The shortest time between two refreshes that AccessTokenFor starts, so that a failed refresh does not go again at each
/// frame
constexpr std::chrono::seconds k_TokenRefreshWait {10};
/// The first wait before the push channel opens again after a loss. Each loss after it doubles the wait, to the most.
constexpr std::chrono::seconds k_FirstReconnectWait {1};
constexpr std::chrono::seconds k_MostReconnectWait {60};
/// While the push channel is not open, the client reads the editor right and the debugger right of the account again at
/// this interval, so that a change takes effect while the game runs. With the channel open, the events "account.editor"
/// and "account.debugger" give the change.
constexpr std::chrono::seconds k_RightCheckInterval {30};
} // namespace lobby_times

class LobbyClientSystem final: public LobbyClientSystemInterface
{
public:
	/// The clock of the computer. The lobby gives the end of each token as a time of the calendar.
	using Clock = std::function<std::chrono::system_clock::time_point()>;
	/// Gets the name of a player from an answer of the lobby, for example to keep the name out of the error reports
	using NameSink = std::function<void(std::string_view name)>;

	/// With no config, the game has no lobby, and each call fails with NotConfigured. With no site, the game cannot get a
	/// session from the sign-in of the lobby site. The names sink gets the names of the players in the rankings of
	/// players, in the clan pages and in the player pages, and the names in the chat channels, the presence events and the
	/// players of the servers in the list. When the sink is empty, nothing gets these names.
	LobbyClientSystem(std::optional<LobbyClientConfig> config, online::HttpClientInterface& http,
	                  std::unique_ptr<online::PushChannelInterface> push, std::unique_ptr<online::TokenStoreInterface> tokens,
	                  Clock clock, std::unique_ptr<online::SiteSessionInterface> site = nullptr, NameSink names = {});
	~LobbyClientSystem() override;
	LobbyClientSystem(const LobbyClientSystem&) = delete;
	LobbyClientSystem& operator=(const LobbyClientSystem&) = delete;
	LobbyClientSystem(LobbyClientSystem&&) = delete;
	LobbyClientSystem& operator=(LobbyClientSystem&&) = delete;

	void Update() override;

	[[nodiscard]] bool IsConfigured() const override { return _config.has_value(); }
	[[nodiscard]] LobbySessionState GetState() const override { return _state; }
	[[nodiscard]] std::optional<lobby_api::AccountRef> GetAccount() const override { return _account; }
	[[nodiscard]] bool IsPushOpen() const override { return _push->IsOpen(); }
	[[nodiscard]] bool IsEmailRequired() const override { return _emailRequired; }
	[[nodiscard]] std::optional<bool> GetAccountEditor() const override;
	[[nodiscard]] std::optional<bool> GetAccountDebugger() const override;
	[[nodiscard]] bool IsGuest() const override;
	[[nodiscard]] std::optional<error_reports::AccountConsent> GetAccountErrorReports() const override;
	void SendErrorReportsChoice(bool option) override;

	void Login(std::string name, std::string password, LobbyCallback<lobby_api::AccountRef> callback) override;
	void ResumeSession(LobbyCallback<lobby_api::AccountRef> callback) override;
	[[nodiscard]] bool CanSignInFromSite() const override { return _config.has_value() && _site != nullptr && !_siteDeclined; }
	[[nodiscard]] bool IsSignedInFromSite() const override { return _state == LobbySessionState::LoggedIn && _fromSite; }
	void SignInFromSite(LobbyCallback<lobby_api::AccountRef> callback) override;
	void SignInAtStart() override;
	[[nodiscard]] std::optional<std::string> AccessTokenFor(std::chrono::seconds margin) override;
	void Logout(bool everywhere, LobbyCallback<LobbyDone> callback) override;

	void GetMe(LobbyCallback<lobby_api::Me> callback) override;
	void GetServers(LobbyCallback<lobby_api::ServerList> callback) override;
	[[nodiscard]] std::span<const lobby_api::ServerEntry> GetKnownServers() const override { return _servers; }
	void WatchServers(bool watch) override;
	void WatchChannel(std::string channel, bool watch) override;
	void RequestJoinTicket(std::string serverId, game_socket::Role role,
	                       LobbyCallback<lobby_api::JoinTicket> callback) override;
	void SendChatLine(std::string channel, std::string text, std::optional<int64_t> to,
	                  LobbyCallback<LobbyDone> callback) override;
	void UseClan(std::string serverId, std::optional<int64_t> clanId, LobbyCallback<lobby_api::UsedClan> callback) override;
	void CheckAccountName(std::string name, LobbyCallback<lobby_api::AccountNameCheck> callback) override;

	void GetMyClans(LobbyCallback<lobby_api::ClanList> callback) override;
	void GetClan(int64_t clanId, LobbyCallback<lobby_api::ClanDetails> callback) override;
	void GetClanLogo(int64_t clanId, LobbyCallback<std::vector<uint8_t>> callback) override;
	void GetClanCreature(int64_t clanId, LobbyCallback<lobby_api::ClanCreatureReply> callback) override;
	void PutClanCreature(int64_t clanId, lobby_api::ClanCreature creature, LobbyCallback<LobbyDone> callback) override;
	void GetMaps(LobbyCallback<lobby_api::MapList> callback) override;
	void DownloadMap(const lobby_api::OnlineMap& map, LobbyCallback<std::vector<uint8_t>> callback) override;
	void DownloadMapPackage(const lobby_api::OnlineMap& map, LobbyCallback<std::vector<uint8_t>> callback) override;
	void DownloadMapPiece(const lobby_api::OnlineMap& map, uint64_t offset, uint64_t count,
	                      LobbyCallback<lobby_api::FilePiece> callback) override;

	void GetPlayerRanking(lobby_api::RankingQuery query, LobbyCallback<lobby_api::RankingPage> callback) override;
	void GetClanRanking(lobby_api::RankingQuery query, LobbyCallback<lobby_api::RankingPage> callback) override;
	void GetPlayer(int64_t playerId, LobbyCallback<lobby_api::PlayerDetails> callback) override;
	void GetPlayerDetailLines(int64_t playerId, std::string version,
	                          LobbyCallback<lobby_api::PlayerDetailLines> callback) override;

	void GetWeather(lobby_api::Date date, LobbyCallback<lobby_api::RealWeather> callback) override;
	void UploadCreature(lobby_api::CreatureUpload upload, LobbyCallback<lobby_api::CreatureUploadReply> callback) override;
	void PutPlayerFile(std::string folder, std::string name, std::vector<uint8_t> bytes,
	                   LobbyCallback<LobbyDone> callback) override;
	void SendSkirmishPing(LobbyCallback<LobbyDone> callback) override;
	void SendPing(std::vector<int64_t> friends, LobbyCallback<lobby_api::PingReply> callback) override;
	void SendPersonLine(int64_t account, std::string text, LobbyCallback<LobbyDone> callback) override;

	void SendApiCall(online::HttpMethod method, std::string path, std::string body, std::vector<online::HttpHeader> headers,
	                 LobbyCallback<online::HttpResponse> callback) override;

	uint32_t AddEventListener(LobbyEventListener listener) override;
	void RemoveEventListener(uint32_t id) override;

private:
	/// A call of the API that needs the access token
	struct Call
	{
		online::HttpMethod method {online::HttpMethod::Get};
		/// The path after the start of the API, for example "/me"
		std::string path;
		std::vector<online::HttpHeader> headers;
		std::vector<uint8_t> body;
		std::function<void(online::HttpResponse&&)> done;
		/// The lobby refused the access token one time, and the client got a new one
		bool retried {false};
		/// A large file (online::HttpRequest::large)
		bool large {false};
		/// A smaller limit of the answer (online::HttpRequest::mostBytes), 0 for none
		size_t mostBytes {0};
		/// The path is a path of the site, not a path after the start of the API
		bool site {false};
	};

	[[nodiscard]] std::string Address(std::string_view apiPath) const;
	/// The address of a path of the lobby's site, for example "/maps/<sha256>.obmap"
	[[nodiscard]] std::string SiteAddress(std::string_view sitePath) const;
	[[nodiscard]] bool AccessTokenValid() const;
	/// Sends the call with the access token, after a refresh of the tokens when the access token is old
	void Authorized(Call call);
	void Dispatch(Call call);
	/// Gets a new pair of tokens, or a new access token from the site for a session of the site. The function runs after
	/// it, with the error or with None.
	void Refresh(std::function<void(const LobbyError&)> after);
	/// Asks the site for a new access token of a session of the site
	void RefreshFromSite(const std::function<void(const LobbyError&)>& finish);
	/// The login with the refresh token. The push channel opens after it only when openPush is true.
	void Resume(LobbyCallback<lobby_api::AccountRef> callback, bool openPush);
	/// The login from the sign-in of the site. The push channel opens after it only when openPush is true.
	void SiteSignIn(LobbyCallback<lobby_api::AccountRef> callback, bool openPush);
	void ApplySession(const lobby_api::Session& session);
	/// Keeps a new editor right of the account, from a session answer, an event or a read of the account
	void FollowEditorRight(bool editor, std::string_view source);
	/// Keeps a new debugger right of the account, from a session answer, an event or a read of the account
	void FollowDebuggerRight(bool debugger, std::string_view source);
	/// While the push channel is not open, reads the account again at each interval to follow its editor right and its
	/// debugger right
	void CheckRight();
	/// Forgets the session and the tokens here and in the store
	void EndSession();
	/// Sends a call that needs the session, and reads its answer with a parser
	template <typename Value, typename Parser>
	void CallFor(online::HttpMethod method, std::string path, LobbyCallback<Value> callback, Parser parse, bool large = false,
	             size_t mostBytes = 0);

	/// Gives the name to the names sink, when the system has a sink
	void GiveName(std::string_view name) const;
	/// Gives the names of the players of the servers to the names sink
	void GiveServerNames(std::span<const lobby_api::ServerEntry> servers) const;
	/// Gives the names that a push event carries to the names sink: the senders of chat lines, the people that join or
	/// leave a channel, the members and history of a subscribed channel, and the players of a changed server
	void GiveEventNames(const lobby_api::PushEvent& event) const;

	void OpenPush();
	void HandlePush(std::string_view text);
	void HandleControl(const lobby_api::PushEvent& frame);
	void PushClosed(online::PushClose reason);

	std::optional<LobbyClientConfig> _config;
	online::HttpClientInterface& _http;
	std::unique_ptr<online::PushChannelInterface> _push;
	std::unique_ptr<online::TokenStoreInterface> _tokens;
	Clock _clock;
	std::unique_ptr<online::SiteSessionInterface> _site;
	NameSink _names;

	LobbySessionState _state {LobbySessionState::LoggedOut};
	/// The session came from the sign-in of the site. It has no refresh token: the site gives each new access token.
	bool _fromSite {false};
	/// The player logged out of a session of the site in this run. The client then does not use the site again.
	bool _siteDeclined {false};
	std::optional<lobby_api::AccountRef> _account;
	bool _emailRequired {false};
	/// The editor right of the account, from the last answer of the lobby with a session
	bool _accountEditor {false};
	/// The debugger mark of the account, from the last answer of the lobby with a session
	bool _accountDebugger {false};
	/// The rights of a guest session of the site: no account, and the site refuses the lobby calls
	std::optional<lobby_api::GuestRights> _guest;
	/// The choice of the account for the error reports, as the lobby gave it ("full", "anonymous", "off"), or empty
	std::string _accountErrorReports;
	/// The time of the next read of the rights of the account, while the push channel is not open

	std::optional<std::chrono::system_clock::time_point> _rightCheckAt;
	bool _checkingRight {false};
	std::string _accessToken;
	std::chrono::system_clock::time_point _accessExpiry {};
	/// The refresh token of this run, also when the store cannot keep it
	std::optional<std::string> _refreshToken;
	/// The number of the session. An answer that comes after the session ended is ignored.
	uint32_t _generation {0};
	bool _refreshing {false};
	/// The time of the last refresh that AccessTokenFor started
	std::optional<std::chrono::system_clock::time_point> _tokenRefreshStart;
	std::vector<std::function<void(const LobbyError&)>> _afterRefresh;
	bool _loggingOut {false};

	std::vector<lobby_api::ServerEntry> _servers;
	std::optional<std::string> _serversTag;
	/// The channels of the push channel that the client wants
	std::vector<std::string> _channels;

	/// The epoch of the push process and the number of the last event that the client got. Empty before the first
	/// connection.
	std::string _epoch;
	int64_t _lastSeq {0};
	bool _pushUnavailable {false};
	bool _pushWanted {false};
	std::optional<std::chrono::system_clock::time_point> _reconnectAt;
	online::ReconnectBackoff _reconnectWait {lobby_times::k_FirstReconnectWait, lobby_times::k_MostReconnectWait};

	std::vector<std::pair<uint32_t, LobbyEventListener>> _listeners;
	uint32_t _nextListener {1};
};

/// The error of an answer of the lobby. None for a 2xx answer.
[[nodiscard]] LobbyError LobbyErrorOf(const online::HttpResponse& response);

} // namespace openblack::ecs::systems
