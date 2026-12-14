/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "LobbyClientSystem.h"

#include <charconv>

#include <algorithm>
#include <array>
#include <string>
#include <string_view>
#include <utility>

#include <LobbyApiJson.h>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "Common/ErrorReportsRules.h"

namespace openblack::ecs::systems
{

using online::HttpMethod;
using online::HttpResponse;

namespace
{

constexpr std::string_view k_JsonType = "application/json";

/// The text of the body of an answer
std::string_view TextOf(const HttpResponse& response)
{
	return response.Text();
}

/// Writes a line of the session to the game log, when the game has the log
template <typename... Args>
void LogSession(fmt::format_string<Args...> text, Args&&... args)
{
	if (const auto logger = spdlog::get("game"))
	{
		logger->info(text, std::forward<Args>(args)...);
	}
}

std::vector<uint8_t> BytesOf(std::string_view text)
{
	return {text.begin(), text.end()};
}

template <typename Value>
void Fail(const LobbyCallback<Value>& callback, LobbyError error)
{
	if (callback)
	{
		callback(LobbyResult<Value> {.value = std::nullopt, .error = std::move(error)});
	}
}

template <typename Value>
void Succeed(const LobbyCallback<Value>& callback, Value value)
{
	if (callback)
	{
		callback(LobbyResult<Value> {.value = std::move(value), .error = {}});
	}
}

LobbyError ErrorOfKind(LobbyErrorKind kind)
{
	return LobbyError {.kind = kind};
}

/// The text of a value in the query of an address: each byte that is not a letter, a digit, "-", ".", "_" or "~" becomes
/// "%" and two hexadecimal digits
std::string QueryText(std::string_view text)
{
	constexpr std::string_view k_Digits = "0123456789ABCDEF";
	std::string out;
	for (const auto character : text)
	{
		const auto byte = static_cast<uint8_t>(character);
		const bool plain = (byte >= 'a' && byte <= 'z') || (byte >= 'A' && byte <= 'Z') || (byte >= '0' && byte <= '9') ||
		                   byte == '-' || byte == '.' || byte == '_' || byte == '~';
		if (plain)
		{
			out.push_back(character);
			continue;
		}
		out.push_back('%');
		out.push_back(k_Digits[byte >> 4]);
		out.push_back(k_Digits[byte & 0x0F]);
	}
	return out;
}

bool IsSuccess(int32_t status)
{
	return status >= 200 && status < 300;
}

/// The answer that gives the same error as a failed refresh of the tokens, for a call that waited for the refresh
HttpResponse ResponseOf(const LobbyError& error)
{
	switch (error.kind)
	{
	case LobbyErrorKind::AddressRefused:
		return {.error = online::HttpError::AddressRefused};
	case LobbyErrorKind::Network:
		return {.error = online::HttpError::Network};
	case LobbyErrorKind::Tls:
		return {.error = online::HttpError::Tls};
	case LobbyErrorKind::Timeout:
		return {.error = online::HttpError::Timeout};
	case LobbyErrorKind::Cancelled:
		return {.error = online::HttpError::Cancelled};
	default:
		// Each other failure of the refresh means that the session cannot continue
		return {.error = online::HttpError::None, .status = error.status >= 500 ? error.status : 401};
	}
}

} // namespace

namespace
{
/// The piece that an answer to the request of a range of a map file gives. The answer 206 must give the range that the
/// request asked for, or a shorter range at the end of the file. The answer 200 gives the full file. The size of the
/// list must agree when the list gives one.
std::optional<lobby_api::FilePiece> MapPieceOf(online::HttpResponse& response, uint64_t offset, uint64_t count, uint64_t size)
{
	constexpr int32_t k_PartialContent = 206;
	const auto received = static_cast<uint64_t>(response.body.size());
	if (response.status == k_PartialContent)
	{
		const auto header = response.Header("content-range");
		const auto range = header.has_value() ? lobby_api::ParseContentRange(*header) : std::nullopt;
		if (!range.has_value() || range->first != offset || received != range->last - range->first + 1 || received > count ||
		    (size != 0 && range->total != size) || (received < count && range->last + 1 != range->total))
		{
			return std::nullopt;
		}
		return lobby_api::FilePiece {.offset = offset, .total = range->total, .bytes = std::move(response.body)};
	}
	if (response.status != 200 || (size != 0 && received != size))
	{
		return std::nullopt;
	}
	return lobby_api::FilePiece {.offset = 0, .total = received, .bytes = std::move(response.body)};
}
} // namespace

LobbyError LobbyErrorOf(const online::HttpResponse& response)
{
	switch (response.error)
	{
	case online::HttpError::None:
		break;
	case online::HttpError::AddressRefused:
		return ErrorOfKind(LobbyErrorKind::AddressRefused);
	case online::HttpError::Network:
		return ErrorOfKind(LobbyErrorKind::Network);
	case online::HttpError::Tls:
		return ErrorOfKind(LobbyErrorKind::Tls);
	case online::HttpError::Timeout:
		return ErrorOfKind(LobbyErrorKind::Timeout);
	case online::HttpError::Cancelled:
		return ErrorOfKind(LobbyErrorKind::Cancelled);
	}
	if (IsSuccess(response.status))
	{
		return {};
	}
	LobbyError error {.status = response.status};
	if (const auto problem = lobby_api::ParseProblem(TextOf(response)); problem.has_value())
	{
		error.detail = !problem->detail.empty() ? problem->detail : problem->title;
		error.code = problem->code;
		error.members = problem->members;
		error.slots = problem->slots;
		error.expected = problem->expected;
		error.download = problem->download;
	}
	if (response.status == 401)
	{
		error.kind = LobbyErrorKind::NotLoggedIn;
	}
	else if (response.status == 429)
	{
		error.kind = LobbyErrorKind::RateLimited;
		if (const auto wait = response.Header("retry-after"); wait.has_value())
		{
			int32_t seconds = 0;
			const auto* end = wait->data() + wait->size();
			if (std::from_chars(wait->data(), end, seconds).ptr == end)
			{
				error.retryAfterSeconds = seconds;
			}
		}
	}
	else if (response.status >= 500)
	{
		error.kind = LobbyErrorKind::ServerFault;
	}
	else if (response.status >= 400)
	{
		error.kind = LobbyErrorKind::Refused;
	}
	else
	{
		error.kind = LobbyErrorKind::BadAnswer;
	}
	return error;
}

LobbyClientSystem::LobbyClientSystem(std::optional<LobbyClientConfig> config, online::HttpClientInterface& http,
                                     std::unique_ptr<online::PushChannelInterface> push,
                                     std::unique_ptr<online::TokenStoreInterface> tokens, Clock clock,
                                     std::unique_ptr<online::SiteSessionInterface> site, NameSink names)
    : _config(std::move(config))
    , _http(http)
    , _push(std::move(push))
    , _tokens(std::move(tokens))
    , _clock(std::move(clock))
    , _site(std::move(site))
    , _names(std::move(names))
{
}

void LobbyClientSystem::GiveName(std::string_view name) const
{
	if (_names)
	{
		_names(name);
	}
}

void LobbyClientSystem::GiveServerNames(std::span<const lobby_api::ServerEntry> servers) const
{
	for (const auto& server : servers)
	{
		for (const auto& player : server.players)
		{
			GiveName(player.account.name);
		}
	}
}

void LobbyClientSystem::GiveEventNames(const lobby_api::PushEvent& event) const
{
	if (!_names)
	{
		return;
	}
	if (event.type == lobby_api::events::k_ChatLine)
	{
		if (const auto line = lobby_api::ParseChatLine(event.data); line.has_value())
		{
			GiveName(line->from.name);
		}
	}
	else if (event.type == lobby_api::events::k_ChatJoined || event.type == lobby_api::events::k_ChatLeft)
	{
		if (const auto presence = lobby_api::ParseChatPresence(event.data); presence.has_value())
		{
			GiveName(presence->account.name);
		}
	}
	else if (event.type == lobby_api::events::k_Subscribed)
	{
		if (const auto subscribed = lobby_api::ParseChannelSubscribed(event.data); subscribed.has_value())
		{
			for (const auto& member : subscribed->members)
			{
				GiveName(member.name);
			}
			for (const auto& line : subscribed->history)
			{
				GiveName(line.from.name);
			}
		}
	}
	else if (event.type == lobby_api::events::k_ServersChanged)
	{
		if (const auto change = lobby_api::ParseServerChange(event.type, event.data); change.has_value())
		{
			GiveServerNames(std::span(&change->server, 1));
		}
	}
}

LobbyClientSystem::~LobbyClientSystem()
{
	_push->Close();
}

std::string LobbyClientSystem::Address(std::string_view apiPath) const
{
	return fmt::format("{}{}{}", _config.has_value() ? _config->origin : std::string {}, lobby_api::k_ApiPrefix, apiPath);
}

std::string LobbyClientSystem::SiteAddress(std::string_view sitePath) const
{
	return fmt::format("{}{}", _config.has_value() ? _config->origin : std::string {}, sitePath);
}

bool LobbyClientSystem::AccessTokenValid() const
{
	return !_accessToken.empty() && _clock() + lobby_times::k_RefreshMargin < _accessExpiry;
}

void LobbyClientSystem::Update()
{
	if (_site != nullptr)
	{
		_site->Poll();
	}
	_push->Poll();
	if (_reconnectAt.has_value() && _clock() >= *_reconnectAt)
	{
		_reconnectAt.reset();
		if (_state == LobbySessionState::LoggedIn && _pushWanted)
		{
			OpenPush();
		}
	}
	CheckRight();
}

void LobbyClientSystem::CheckRight()
{
	if (_state != LobbySessionState::LoggedIn || _push->IsOpen() || _checkingRight)
	{
		return;
	}
	const auto now = _clock();
	if (!_rightCheckAt.has_value())
	{
		_rightCheckAt = now + lobby_times::k_RightCheckInterval;
		return;
	}
	if (now < *_rightCheckAt)
	{
		return;
	}
	_checkingRight = true;
	const auto generation = _generation;
	GetMe([this, generation](LobbyResult<lobby_api::Me>&& result) {
		if (generation != _generation)
		{
			return;
		}
		_checkingRight = false;
		_rightCheckAt = _clock() + lobby_times::k_RightCheckInterval;
		// An older lobby does not give the rights in the account: a right then changes only with a session answer
		if (!result.Ok())
		{
			return;
		}
		if (result.value->editor.has_value())
		{
			FollowEditorRight(*result.value->editor, "the account");
		}
		if (result.value->debugger.has_value())
		{
			FollowDebuggerRight(*result.value->debugger, "the account");
		}
	});
}

void LobbyClientSystem::FollowEditorRight(bool editor, std::string_view source)
{
	if (_state != LobbySessionState::LoggedIn || !_account.has_value() || editor == _accountEditor)
	{
		return;
	}
	_accountEditor = editor;
	// The test tools find the words "the editor right"
	LogSession("The lobby session of {} {} the editor right now ({})", _account->name, editor ? "has" : "does not have",
	           source);
}

void LobbyClientSystem::FollowDebuggerRight(bool debugger, std::string_view source)
{
	if (_state != LobbySessionState::LoggedIn || !_account.has_value() || debugger == _accountDebugger)
	{
		return;
	}
	_accountDebugger = debugger;
	// The test tools find the words "the debugger right"
	LogSession("The lobby session of {} {} the debugger right now ({})", _account->name, debugger ? "has" : "does not have",
	           source);
}

void LobbyClientSystem::Login(std::string name, std::string password, LobbyCallback<lobby_api::AccountRef> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	if (_state == LobbySessionState::LoggingIn || _loggingOut)
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::Busy));
		return;
	}
	if (!lobby_api::IsValidAccountName(name))
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::InvalidName));
		return;
	}
	if (password.empty() || password.size() > lobby_api::k_MostPasswordCharacters)
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::InvalidPassword));
		return;
	}
	// A new login replaces the session before it
	if (_state == LobbySessionState::LoggedIn)
	{
		EndSession();
	}
	_state = LobbySessionState::LoggingIn;
	const auto generation = ++_generation;
	const auto body = lobby_api::ToJson(lobby_api::LoginRequest {
	    .name = std::move(name),
	    .password = std::move(password),
	    .cookie = _config->client == lobby_api::ClientKind::Browser,
	});
	online::HttpRequest request {
	    .method = HttpMethod::Post,
	    .url = Address("/sessions"),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(body),
	};
	_http.Send(std::move(request), [this, generation, callback = std::move(callback)](HttpResponse&& response) {
		if (generation != _generation)
		{
			Fail(callback, ErrorOfKind(LobbyErrorKind::Cancelled));
			return;
		}
		_state = LobbySessionState::LoggedOut;
		if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		{
			// The lobby gives the same answer for an unknown name and a wrong password
			if (error.kind == LobbyErrorKind::NotLoggedIn)
			{
				error.kind = LobbyErrorKind::Refused;
			}
			Fail(callback, std::move(error));
			return;
		}
		const auto session = lobby_api::ParseSession(TextOf(response));
		if (!session.has_value())
		{
			Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			return;
		}
		ApplySession(*session);
		_fromSite = false;
		OpenPush();
		Succeed(callback, session->account);
	});
}

std::optional<bool> LobbyClientSystem::GetAccountEditor() const
{
	if (_state != LobbySessionState::LoggedIn || !_account.has_value())
	{
		return IsGuest() ? std::optional<bool>(_guest->editor) : std::nullopt;
	}
	return _accountEditor;
}

std::optional<bool> LobbyClientSystem::GetAccountDebugger() const
{
	if (_state != LobbySessionState::LoggedIn || !_account.has_value())
	{
		return IsGuest() ? std::optional<bool>(_guest->debugger) : std::nullopt;
	}
	return _accountDebugger;
}

bool LobbyClientSystem::IsGuest() const
{
	// The guest session ends at its time: after that, the guest has no rights
	return _guest.has_value() && !_account.has_value() &&
	       std::chrono::duration_cast<std::chrono::milliseconds>(_clock().time_since_epoch()).count() < _guest->expires;
}

std::optional<error_reports::AccountConsent> LobbyClientSystem::GetAccountErrorReports() const
{
	if (_state != LobbySessionState::LoggedIn || !_account.has_value())
	{
		return std::nullopt;
	}
	const auto choice = error_reports::ParseReportsConsent(_accountErrorReports);
	if (!choice.has_value())
	{
		return std::nullopt;
	}
	return error_reports::AccountConsent {.choice = *choice, .accountId = std::to_string(_account->id), .name = _account->name};
}

void LobbyClientSystem::SendErrorReportsChoice(bool option)
{
	if (!_config.has_value() || _state != LobbySessionState::LoggedIn)
	{
		return;
	}
	const auto generation = _generation;
	const auto choice = error_reports::ReportsConsentText(error_reports::ConsentOfOption(option));
	// The choice applies at once. When the call fails, the next answer of the lobby with a session gives the kept choice.
	_accountErrorReports = choice;
	Authorized(Call {
	    .method = HttpMethod::Put,
	    .path = "/me/consent",
	    .headers = {{"Accept", std::string(k_JsonType)}, {"Content-Type", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ConsentBody(choice)),
	    .done =
	        [this, generation](HttpResponse&& response) {
		        if (generation != _generation)
		        {
			        return;
		        }
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        LogSession("The lobby did not keep the choice for the error reports (status {})", response.status);
			        return;
		        }
		        if (const auto consent = lobby_api::ParseConsent(TextOf(response)); consent.has_value())
		        {
			        _accountErrorReports = consent->errorReports;
			        LogSession("The lobby keeps the choice \"{}\" for the error reports", _accountErrorReports);
		        }
	        },
	});
}

void LobbyClientSystem::ResumeSession(LobbyCallback<lobby_api::AccountRef> callback)
{
	Resume(std::move(callback), true);
}

void LobbyClientSystem::SignInAtStart()
{
	if (!_config.has_value() || _state != LobbySessionState::LoggedOut || _loggingOut)
	{
		return;
	}
	auto quiet = [](LobbyResult<lobby_api::AccountRef>&& result) {
		if (!result.Ok())
		{
			LogSession("The game starts with no lobby session: no account gives the editor right");
		}
	};
	if (CanSignInFromSite())
	{
		SiteSignIn(std::move(quiet), false);
		return;
	}
	Resume(std::move(quiet), false);
}

std::optional<std::string> LobbyClientSystem::AccessTokenFor(std::chrono::seconds margin)
{
	if (_state != LobbySessionState::LoggedIn || _loggingOut)
	{
		return std::nullopt;
	}
	// A token that stops soon gets a refresh now. A request in the time of the refresh still uses the old token.
	const auto now = _clock();
	const bool waited = !_tokenRefreshStart.has_value() || now >= *_tokenRefreshStart + lobby_times::k_TokenRefreshWait;
	if (!_refreshing && waited && now + margin >= _accessExpiry)
	{
		_tokenRefreshStart = now;
		Refresh([](const LobbyError& /*error*/) {});
	}
	if (!AccessTokenValid())
	{
		return std::nullopt;
	}
	return _accessToken;
}

void LobbyClientSystem::Resume(LobbyCallback<lobby_api::AccountRef> callback, bool openPush)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	if (_state == LobbySessionState::LoggedIn && _account.has_value())
	{
		// The quiet login at the start of the game did not open the push channel
		if (openPush && !_pushWanted)
		{
			OpenPush();
		}
		Succeed(callback, *_account);
		return;
	}
	if (_state == LobbySessionState::LoggingIn || _loggingOut)
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::Busy));
		return;
	}
	_state = LobbySessionState::LoggingIn;
	Refresh([this, openPush, callback = std::move(callback)](const LobbyError& error) {
		if (error.kind != LobbyErrorKind::None || !_account.has_value())
		{
			if (_state == LobbySessionState::LoggingIn)
			{
				_state = LobbySessionState::LoggedOut;
			}
			Fail(callback, error.kind != LobbyErrorKind::None ? error : ErrorOfKind(LobbyErrorKind::NotLoggedIn));
			return;
		}
		if (openPush)
		{
			OpenPush();
		}
		Succeed(callback, *_account);
	});
}

void LobbyClientSystem::SignInFromSite(LobbyCallback<lobby_api::AccountRef> callback)
{
	SiteSignIn(std::move(callback), true);
}

void LobbyClientSystem::SiteSignIn(LobbyCallback<lobby_api::AccountRef> callback, bool openPush)
{
	if (!CanSignInFromSite())
	{
		Fail(callback, ErrorOfKind(_siteDeclined ? LobbyErrorKind::NotLoggedIn : LobbyErrorKind::NotConfigured));
		return;
	}
	if (_state == LobbySessionState::LoggedIn && _account.has_value())
	{
		// The quiet login at the start of the game did not open the push channel
		if (openPush && !_pushWanted)
		{
			OpenPush();
		}
		Succeed(callback, *_account);
		return;
	}
	if (_state == LobbySessionState::LoggingIn || _loggingOut)
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::Busy));
		return;
	}
	_state = LobbySessionState::LoggingIn;
	const auto generation = ++_generation;
	_site->Request([this, generation, openPush, callback = std::move(callback)](HttpResponse&& response) {
		if (generation != _generation)
		{
			Fail(callback, ErrorOfKind(LobbyErrorKind::Cancelled));
			return;
		}
		_state = LobbySessionState::LoggedOut;
		if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		{
			// Nobody is signed in on the site, or the page cannot ask: the player logs in with a name and a password
			if (error.kind == LobbyErrorKind::Refused)
			{
				error.kind = LobbyErrorKind::NotLoggedIn;
			}
			LogSession("The site gives no lobby session (status {}): the login box stays", response.status);
			Fail(callback, std::move(error));
			return;
		}
		if (const auto guest = lobby_api::ParseGuestRights(TextOf(response)); guest.has_value())
		{
			// A guest session of the site: no account, so no lobby. The rights of the guest open the editor and the
			// debug menu bar. The client does not ask the site again, and the lobby refuses a login of the guest.
			_guest = *guest;
			_siteDeclined = true;
			// The test tools find the words "the editor right" and "the debugger right"
			LogSession("The site gives a guest session with no account: the guest {} the editor right and {} the "
			           "debugger right",
			           guest->editor ? "has" : "does not have", guest->debugger ? "has" : "does not have");
			Fail(callback, ErrorOfKind(LobbyErrorKind::NotLoggedIn));
			return;
		}
		const auto session = lobby_api::ParseSession(TextOf(response));
		if (!session.has_value() || session->refreshToken.has_value())
		{
			Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			return;
		}
		ApplySession(*session);
		_fromSite = true;
		// The log goes with the error reports, so it has no account name
		LogSession("The lobby session comes from the sign-in of the site");
		if (openPush)
		{
			OpenPush();
		}
		Succeed(callback, session->account);
	});
}

void LobbyClientSystem::RefreshFromSite(const std::function<void(const LobbyError&)>& finish)
{
	_refreshing = true;
	const auto generation = _generation;
	_site->Request([this, generation, finish](HttpResponse&& response) {
		if (generation != _generation)
		{
			finish(ErrorOfKind(LobbyErrorKind::Cancelled));
			return;
		}
		auto error = LobbyErrorOf(response);
		if (error.kind == LobbyErrorKind::NotLoggedIn || error.kind == LobbyErrorKind::Refused)
		{
			// The player signed out on the site, or the sign-in of the site ended: the session of the game ends too
			LogSession("The site ended the lobby session (status {})", response.status);
			EndSession();
			finish(ErrorOfKind(LobbyErrorKind::NotLoggedIn));
			return;
		}
		if (error.kind != LobbyErrorKind::None)
		{
			finish(error);
			return;
		}
		const auto session = lobby_api::ParseSession(TextOf(response));
		if (!session.has_value() || session->refreshToken.has_value() || !_account.has_value() ||
		    session->account.id != _account->id)
		{
			// The site now has another account: the session of the game ends, and the player logs in again
			EndSession();
			finish(ErrorOfKind(LobbyErrorKind::NotLoggedIn));
			return;
		}
		ApplySession(*session);
		_fromSite = true;
		finish({});
	});
}

void LobbyClientSystem::Refresh(std::function<void(const LobbyError&)> after)
{
	_afterRefresh.push_back(std::move(after));
	if (_refreshing)
	{
		return;
	}
	const auto finish = [this](const LobbyError& error) {
		_refreshing = false;
		auto waiting = std::move(_afterRefresh);
		_afterRefresh.clear();
		for (auto& function : waiting)
		{
			function(error);
		}
	};

	if (_fromSite && _site != nullptr)
	{
		RefreshFromSite(finish);
		return;
	}

	// The desktop sends the refresh token. The browser sends none, because the cookie holds it.
	lobby_api::RefreshRequest refresh;
	if (_config->client == lobby_api::ClientKind::Desktop)
	{
		if (!_refreshToken.has_value())
		{
			_refreshToken = _tokens->Load();
		}
		if (!_refreshToken.has_value())
		{
			finish(ErrorOfKind(LobbyErrorKind::NotLoggedIn));
			return;
		}
		refresh.refreshToken = _refreshToken;
	}
	_refreshing = true;
	const auto generation = _generation;
	online::HttpRequest request {
	    .method = HttpMethod::Post,
	    .url = Address("/sessions/refresh"),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(refresh)),
	};
	_http.Send(std::move(request), [this, generation, finish](HttpResponse&& response) {
		if (generation != _generation)
		{
			finish(ErrorOfKind(LobbyErrorKind::Cancelled));
			return;
		}
		auto error = LobbyErrorOf(response);
		if (error.kind == LobbyErrorKind::NotLoggedIn || error.kind == LobbyErrorKind::Refused)
		{
			// The lobby refused the refresh token: it is old, used, or the session ended. The player must log in again.
			EndSession();
			finish(ErrorOfKind(LobbyErrorKind::NotLoggedIn));
			return;
		}
		if (error.kind != LobbyErrorKind::None)
		{
			finish(error);
			return;
		}
		const auto session = lobby_api::ParseSession(TextOf(response));
		if (!session.has_value())
		{
			finish(LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			return;
		}
		ApplySession(*session);
		finish({});
	});
}

void LobbyClientSystem::ApplySession(const lobby_api::Session& session)
{
	_accessToken = session.accessToken;
	_accessExpiry = std::chrono::system_clock::time_point(std::chrono::milliseconds(session.accessTokenExpires));
	const bool known = _state == LobbySessionState::LoggedIn && _account.has_value() && _account->id == session.account.id;
	if (!known || _accountEditor != session.editor)
	{
		// The test tools find the words "the editor right". The log goes with the error reports, so it has no account
		// name.
		LogSession("The lobby session {} the editor right", session.editor ? "has" : "does not have");
	}
	if (!known || _accountErrorReports != session.errorReports)
	{
		LogSession("The lobby session gives the choice \"{}\" for the error reports",
		           session.errorReports.empty() ? "none" : session.errorReports);
	}
	if (!known || _accountDebugger != session.debugger)
	{
		// The test tools find the words "the debugger right"
		LogSession("The lobby session of {} {} the debugger right", session.account.name,
		           session.debugger ? "has" : "does not have");
	}
	_account = session.account;
	_emailRequired = session.emailRequired;
	_accountEditor = session.editor;
	_accountDebugger = session.debugger;
	_accountErrorReports = session.errorReports;
	_state = LobbySessionState::LoggedIn;
	if (session.refreshToken.has_value())
	{
		// Each refresh token works one time, so the new token replaces the old token at once
		_refreshToken = session.refreshToken;
		_tokens->Save(*session.refreshToken);
	}
}

void LobbyClientSystem::EndSession()
{
	++_generation;
	_state = LobbySessionState::LoggedOut;
	_account.reset();
	_emailRequired = false;
	_accountEditor = false;
	_accountDebugger = false;
	_accountErrorReports.clear();
	_rightCheckAt.reset();
	_checkingRight = false;
	_accessToken.clear();
	_accessExpiry = {};
	_refreshToken.reset();
	_fromSite = false;
	_tokens->Clear();
	_pushWanted = false;
	_reconnectAt.reset();
	_push->Close();
}

void LobbyClientSystem::Logout(bool everywhere, LobbyCallback<LobbyDone> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	if (_fromSite)
	{
		// The player chose to leave the session of the site: the client does not sign in from the site again
		_siteDeclined = true;
	}
	if (_state != LobbySessionState::LoggedIn)
	{
		// Nothing to end at the lobby, but a token that the store keeps goes
		EndSession();
		Succeed(callback, LobbyDone {});
		return;
	}
	if (_loggingOut)
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::Busy));
		return;
	}
	_loggingOut = true;
	Authorized(Call {
	    .method = HttpMethod::Delete,
	    .path = everywhere ? "/sessions" : "/sessions/current",
	    .done =
	        [this, callback = std::move(callback)](HttpResponse&& response) {
		        _loggingOut = false;
		        // The client forgets the tokens also when the lobby did not answer
		        EndSession();
		        const auto error = LobbyErrorOf(response);
		        if (error.kind != LobbyErrorKind::None && error.kind != LobbyErrorKind::NotLoggedIn)
		        {
			        Fail(callback, error);
			        return;
		        }
		        Succeed(callback, LobbyDone {});
	        },
	});
}

void LobbyClientSystem::Authorized(Call call)
{
	if (!_config.has_value())
	{
		if (call.done)
		{
			call.done(HttpResponse {.error = online::HttpError::None, .status = 401});
		}
		return;
	}
	if (AccessTokenValid())
	{
		Dispatch(std::move(call));
		return;
	}
	if (_state != LobbySessionState::LoggedIn)
	{
		if (call.done)
		{
			// The client has no session: the call fails as the lobby would refuse it
			call.done(HttpResponse {.error = online::HttpError::None, .status = 401});
		}
		return;
	}
	Refresh([this, call = std::move(call)](const LobbyError& error) mutable {
		if (error.kind != LobbyErrorKind::None)
		{
			if (call.done)
			{
				call.done(ResponseOf(error));
			}
			return;
		}
		Dispatch(std::move(call));
	});
}

void LobbyClientSystem::Dispatch(Call call)
{
	online::HttpRequest request {
	    .method = call.method,
	    .url = call.site ? SiteAddress(call.path) : Address(call.path),
	    .headers = call.headers,
	    .body = call.body,
	    .large = call.large,
	    .mostBytes = call.mostBytes,
	};
	request.headers.emplace_back("Authorization", "Bearer " + _accessToken);
	const auto generation = _generation;
	_http.Send(std::move(request), [this, generation, call = std::move(call)](HttpResponse&& response) mutable {
		if (response.status == 401 && !call.retried && generation == _generation && _state == LobbySessionState::LoggedIn)
		{
			// The lobby refused the access token before its time: the client gets a new pair one time and calls again
			call.retried = true;
			_accessToken.clear();
			Authorized(std::move(call));
			return;
		}
		if (call.done)
		{
			call.done(std::move(response));
		}
	});
}

template <typename Value, typename Parser>
void LobbyClientSystem::CallFor(HttpMethod method, std::string path, LobbyCallback<Value> callback, Parser parse, bool large,
                                size_t mostBytes)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	Authorized(Call {
	    .method = method,
	    .path = std::move(path),
	    .headers = {{"Accept", large ? std::string("application/octet-stream") : std::string(k_JsonType)}},
	    .done =
	        [callback = std::move(callback), parse = std::move(parse)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        auto value = parse(response);
		        if (!value.has_value())
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(*value));
	        },
	    .large = large,
	    .mostBytes = mostBytes,
	});
}

void LobbyClientSystem::GetMe(LobbyCallback<lobby_api::Me> callback)
{
	CallFor<lobby_api::Me>(HttpMethod::Get, "/me", std::move(callback),
	                       [](const HttpResponse& response) { return lobby_api::ParseMe(TextOf(response)); });
}

void LobbyClientSystem::GetServers(LobbyCallback<lobby_api::ServerList> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	Call call {
	    .method = HttpMethod::Get,
	    .path = "/servers",
	    .headers = {{"Accept", std::string(k_JsonType)}},
	};
	if (_serversTag.has_value())
	{
		call.headers.emplace_back("If-None-Match", *_serversTag);
	}
	call.done = [this, callback = std::move(callback)](HttpResponse&& response) {
		if (response.error == online::HttpError::None && response.status == 304 && _serversTag.has_value())
		{
			// The list did not change
			Succeed(callback, lobby_api::ServerList {.servers = _servers});
			return;
		}
		if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		{
			Fail(callback, std::move(error));
			return;
		}
		auto list = lobby_api::ParseServerList(TextOf(response));
		if (!list.has_value())
		{
			Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			return;
		}
		_servers = list->servers;
		GiveServerNames(_servers);
		if (const auto tag = response.Header("etag"); tag.has_value())
		{
			_serversTag = std::string(*tag);
		}
		else
		{
			_serversTag.reset();
		}
		Succeed(callback, std::move(*list));
	};
	Authorized(std::move(call));
}

void LobbyClientSystem::WatchServers(bool watch)
{
	WatchChannel(std::string(lobby_api::k_ServersChannel), watch);
}

void LobbyClientSystem::WatchChannel(std::string channel, bool watch)
{
	const auto found = std::ranges::find(_channels, channel);
	if ((found != _channels.end()) == watch)
	{
		return;
	}
	if (watch)
	{
		_channels.push_back(channel);
	}
	else
	{
		_channels.erase(found);
	}
	if (_push->IsOpen())
	{
		_push->Send(lobby_api::SubscribeFrame(watch, channel));
	}
}

void LobbyClientSystem::RequestJoinTicket(std::string serverId, game_socket::Role role,
                                          LobbyCallback<lobby_api::JoinTicket> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	const lobby_api::TicketRequest ticketRequest {.role = std::string(game_socket::RoleName(role))};
	Authorized(Call {
	    .method = HttpMethod::Post,
	    .path = fmt::format("/servers/{}/tickets", serverId),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(ticketRequest)),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        auto ticket = lobby_api::ParseJoinTicket(TextOf(response));
		        if (!ticket.has_value())
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        // The game socket is encrypted too
		        if (!online::http_policy::IsWssAddress(ticket->url))
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::AddressRefused, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(*ticket));
	        },
	});
}

void LobbyClientSystem::SendChatLine(std::string channel, std::string text, std::optional<int64_t> to,
                                     LobbyCallback<LobbyDone> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	// The lobby refuses an empty line and a line of more than 254 characters
	if (text.empty() || text.size() > lobby_api::k_MostChatCharacters)
	{
		Fail(callback, LobbyError {.kind = LobbyErrorKind::Refused, .status = 0});
		return;
	}
	Authorized(Call {
	    .method = HttpMethod::Post,
	    .path = fmt::format("/chat/channels/{}/messages", channel),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(lobby_api::ChatLineRequest {.text = std::move(text), .to = to})),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        Succeed(callback, LobbyDone {});
	        },
	});
}

void LobbyClientSystem::UseClan(std::string serverId, std::optional<int64_t> clanId,
                                LobbyCallback<lobby_api::UsedClan> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	Authorized(Call {
	    .method = HttpMethod::Put,
	    .path = fmt::format("/servers/{}/clan", serverId),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(lobby_api::UseClanRequest {.clan = clanId})),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        auto used = lobby_api::ParseUsedClan(TextOf(response));
		        if (!used.has_value())
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(*used));
	        },
	});
}

void LobbyClientSystem::CheckAccountName(std::string name, LobbyCallback<lobby_api::AccountNameCheck> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	// Only letters and digits can be in a name, so the name needs no escape in the path
	if (!lobby_api::IsValidAccountName(name))
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::InvalidName));
		return;
	}
	online::HttpRequest request {
	    .method = HttpMethod::Get,
	    .url = Address(fmt::format("/account-names/{}", name)),
	    .headers = {{"Accept", std::string(k_JsonType)}},
	};
	_http.Send(std::move(request), [callback = std::move(callback)](HttpResponse&& response) {
		if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		{
			Fail(callback, std::move(error));
			return;
		}
		auto check = lobby_api::ParseAccountNameCheck(TextOf(response));
		if (!check.has_value())
		{
			Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			return;
		}
		Succeed(callback, std::move(*check));
	});
}

void LobbyClientSystem::GetMyClans(LobbyCallback<lobby_api::ClanList> callback)
{
	CallFor<lobby_api::ClanList>(HttpMethod::Get, "/me/clans", std::move(callback),
	                             [](const HttpResponse& response) { return lobby_api::ParseClanList(TextOf(response)); });
}

void LobbyClientSystem::GetClan(int64_t clanId, LobbyCallback<lobby_api::ClanDetails> callback)
{
	// The page of a clan names its leader
	CallFor<lobby_api::ClanDetails>(HttpMethod::Get, fmt::format("/clans/{}", clanId), std::move(callback),
	                                [this](const HttpResponse& response) {
		                                auto clan = lobby_api::ParseClanDetails(TextOf(response));
		                                if (clan.has_value())
		                                {
			                                GiveName(clan->leader);
		                                }
		                                return clan;
	                                });
}

void LobbyClientSystem::GetClanLogo(int64_t clanId, LobbyCallback<std::vector<uint8_t>> callback)
{
	CallFor<std::vector<uint8_t>>(HttpMethod::Get, fmt::format("/clans/{}/logo", clanId), std::move(callback),
	                              [](const HttpResponse& response) -> std::optional<std::vector<uint8_t>> {
		                              // The logo is a BMP file, which starts with "BM"
		                              if (response.body.size() < 2 || response.body[0] != 'B' || response.body[1] != 'M')
		                              {
			                              return std::nullopt;
		                              }
		                              return response.body;
	                              });
}

void LobbyClientSystem::GetClanCreature(int64_t clanId, LobbyCallback<lobby_api::ClanCreatureReply> callback)
{
	CallFor<lobby_api::ClanCreatureReply>(
	    HttpMethod::Get, fmt::format("/clans/{}/creature", clanId), std::move(callback),
	    [](const HttpResponse& response) { return lobby_api::ParseClanCreatureReply(TextOf(response)); });
}

void LobbyClientSystem::PutClanCreature(int64_t clanId, lobby_api::ClanCreature creature, LobbyCallback<LobbyDone> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	Authorized(Call {
	    .method = HttpMethod::Put,
	    .path = fmt::format("/clans/{}/creature", clanId),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(creature)),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        Succeed(callback, LobbyDone {});
	        },
	});
}

void LobbyClientSystem::GetMaps(LobbyCallback<lobby_api::MapList> callback)
{
	CallFor<lobby_api::MapList>(HttpMethod::Get, "/maps", std::move(callback),
	                            [](const HttpResponse& response) { return lobby_api::ParseMapList(TextOf(response)); });
}

void LobbyClientSystem::DownloadMap(const lobby_api::OnlineMap& map, LobbyCallback<std::vector<uint8_t>> callback)
{
	// The file has its place on the lobby by its hash, which the list checked. The transfer stops at the size that the list
	// gave, and an answer of another size is a bad answer. A list with no size keeps the limit of a large file.
	const auto size = static_cast<size_t>(std::max<int64_t>(map.size, 0));
	CallFor<std::vector<uint8_t>>(
	    HttpMethod::Get, "/maps/" + map.sha256, std::move(callback),
	    [size](const HttpResponse& response) -> std::optional<std::vector<uint8_t>> {
		    if (size != 0 && response.body.size() != size)
		    {
			    return std::nullopt;
		    }
		    return response.body;
	    },
	    true, size);
}

void LobbyClientSystem::DownloadMapPackage(const lobby_api::OnlineMap& map, LobbyCallback<std::vector<uint8_t>> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	// The list gave the path and the size of the package. The transfer stops at that size, and an answer of another size
	// is a bad answer.
	if (map.packageSha256.empty() || !map.packageUrl.starts_with(lobby_api::k_MapPackagePath) || map.packageSize <= 0)
	{
		Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer});
		return;
	}
	const auto size = static_cast<size_t>(map.packageSize);
	Authorized(Call {
	    .method = HttpMethod::Get,
	    .path = map.packageUrl,
	    .headers = {{"Accept", "application/octet-stream"}},
	    .done =
	        [callback = std::move(callback), size](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        if (response.body.size() != size)
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(response.body));
	        },
	    .large = true,
	    .mostBytes = size,
	    .site = true,
	});
}

void LobbyClientSystem::DownloadMapPiece(const lobby_api::OnlineMap& map, uint64_t offset, uint64_t count,
                                         LobbyCallback<lobby_api::FilePiece> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	// A land with a package comes as its package from the site. Any other land comes from the lobby by its hash.
	const bool package = !map.packageSha256.empty();
	if (count == 0 || (package && (!map.packageUrl.starts_with(lobby_api::k_MapPackagePath) || map.packageSize <= 0)))
	{
		Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer});
		return;
	}
	const auto size = static_cast<uint64_t>(std::max<int64_t>(package ? map.packageSize : map.size, 0));
	// A server that does not give ranges gives the full file. The transfer then stops at the size that the list gave.
	Authorized(Call {
	    .method = HttpMethod::Get,
	    .path = package ? map.packageUrl : "/maps/" + map.sha256,
	    .headers = {{"Accept", "application/octet-stream"}, {"Range", lobby_api::RangeHeaderOf(offset, offset + count - 1)}},
	    .done =
	        [callback = std::move(callback), size, offset, count](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        auto piece = MapPieceOf(response, offset, count, size);
		        if (!piece.has_value())
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(*piece));
	        },
	    .large = true,
	    .mostBytes = static_cast<size_t>(size),
	    .site = package,
	});
}

void LobbyClientSystem::GetPlayerRanking(lobby_api::RankingQuery query, LobbyCallback<lobby_api::RankingPage> callback)
{
	CallFor<lobby_api::RankingPage>(
	    HttpMethod::Get, fmt::format("/rankings/players?limit={}&offset={}", query.limit, query.offset), std::move(callback),
	    [this](const HttpResponse& response) {
		    auto page = lobby_api::ParsePlayerRanking(TextOf(response));
		    if (page.has_value())
		    {
			    std::ranges::for_each(page->entries, [this](const auto& entry) { GiveName(entry.name); });
		    }
		    return page;
	    });
}

void LobbyClientSystem::GetClanRanking(lobby_api::RankingQuery query, LobbyCallback<lobby_api::RankingPage> callback)
{
	CallFor<lobby_api::RankingPage>(
	    HttpMethod::Get, fmt::format("/rankings/clans?limit={}&offset={}", query.limit, query.offset), std::move(callback),
	    [](const HttpResponse& response) { return lobby_api::ParseClanRanking(TextOf(response)); });
}

void LobbyClientSystem::GetPlayer(int64_t playerId, LobbyCallback<lobby_api::PlayerDetails> callback)
{
	CallFor<lobby_api::PlayerDetails>(HttpMethod::Get, fmt::format("/players/{}", playerId), std::move(callback),
	                                  [this](const HttpResponse& response) {
		                                  auto player = lobby_api::ParsePlayerDetails(TextOf(response));
		                                  if (player.has_value())
		                                  {
			                                  GiveName(player->name);
		                                  }
		                                  return player;
	                                  });
}

void LobbyClientSystem::GetPlayerDetailLines(int64_t playerId, std::string version,
                                             LobbyCallback<lobby_api::PlayerDetailLines> callback)
{
	CallFor<lobby_api::PlayerDetailLines>(
	    HttpMethod::Get, fmt::format("/players/{}/details?version={}", playerId, QueryText(version)), std::move(callback),
	    [](const HttpResponse& response) { return lobby_api::ParsePlayerDetailLines(TextOf(response)); });
}

void LobbyClientSystem::GetWeather(lobby_api::Date date, LobbyCallback<lobby_api::RealWeather> callback)
{
	CallFor<lobby_api::RealWeather>(HttpMethod::Get, fmt::format("/me/weather?date={}", lobby_api::DateText(date)),
	                                std::move(callback),
	                                [](const HttpResponse& response) { return lobby_api::ParseRealWeather(TextOf(response)); });
}

void LobbyClientSystem::UploadCreature(lobby_api::CreatureUpload upload, LobbyCallback<lobby_api::CreatureUploadReply> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	constexpr std::string_view k_Binary = "application/octet-stream";
	const std::array parts {
	    lobby_api::FormPart {.name = std::string(lobby_api::k_UploadPackageField),
	                         .fileName = std::string(lobby_api::k_UploadPackageFileName),
	                         .contentType = std::string(k_Binary),
	                         .bytes = std::move(upload.package)},
	    lobby_api::FormPart {.name = std::string(lobby_api::k_UploadMindField),
	                         .fileName = std::move(upload.mindFileName),
	                         .contentType = std::string(k_Binary),
	                         .bytes = std::move(upload.mind)},
	    lobby_api::FormPart {.name = std::string(lobby_api::k_UploadPhysiqueField),
	                         .fileName = std::move(upload.physiqueFileName),
	                         .contentType = std::string(k_Binary),
	                         .bytes = std::move(upload.physique)},
	};
	const auto seed = static_cast<uint64_t>(_clock().time_since_epoch().count());
	const auto boundary = lobby_api::MultipartBoundary(parts, seed);
	Authorized(Call {
	    .method = HttpMethod::Post,
	    .path = "/me/creatures",
	    .headers = {{"Content-Type", lobby_api::MultipartContentType(boundary)}, {"Accept", std::string(k_JsonType)}},
	    .body = lobby_api::MultipartBody(boundary, parts),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        auto reply = lobby_api::ParseCreatureUploadReply(TextOf(response));
		        if (!reply.has_value())
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(*reply));
	        },
	});
}

void LobbyClientSystem::PutPlayerFile(std::string folder, std::string name, std::vector<uint8_t> bytes,
                                      LobbyCallback<LobbyDone> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	Authorized(Call {
	    .method = HttpMethod::Put,
	    .path = lobby_api::PlayerFilePath(folder, name),
	    .headers = {{"Content-Type", "application/octet-stream"}, {"Accept", std::string(k_JsonType)}},
	    .body = std::move(bytes),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        Succeed(callback, LobbyDone {});
	        },
	});
}

void LobbyClientSystem::SendPing(std::vector<int64_t> friends, LobbyCallback<lobby_api::PingReply> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	// The lobby takes at most 100 friends in one ping
	if (friends.size() > lobby_api::k_MostPingFriends)
	{
		friends.resize(lobby_api::k_MostPingFriends);
	}
	Authorized(Call {
	    .method = HttpMethod::Post,
	    .path = "/me/pings",
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(lobby_api::PingRequest {.friends = std::move(friends)})),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        auto reply = lobby_api::ParsePingReply(TextOf(response));
		        if (!reply.has_value())
		        {
			        Fail(callback, LobbyError {.kind = LobbyErrorKind::BadAnswer, .status = response.status});
			        return;
		        }
		        Succeed(callback, std::move(*reply));
	        },
	});
}

void LobbyClientSystem::SendPersonLine(int64_t account, std::string text, LobbyCallback<LobbyDone> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	// The lobby refuses an empty line and a line of more than 254 characters
	if (text.empty() || text.size() > lobby_api::k_MostChatCharacters)
	{
		Fail(callback, LobbyError {.kind = LobbyErrorKind::Refused, .status = 0});
		return;
	}
	Authorized(Call {
	    .method = HttpMethod::Post,
	    .path = fmt::format("/accounts/{}/lines", account),
	    .headers = {{"Content-Type", std::string(k_JsonType)}, {"Accept", std::string(k_JsonType)}},
	    .body = BytesOf(lobby_api::ToJson(lobby_api::ChatLineRequest {.text = std::move(text)})),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        Succeed(callback, LobbyDone {});
	        },
	});
}

void LobbyClientSystem::SendSkirmishPing(LobbyCallback<LobbyDone> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	Authorized(Call {
	    .method = HttpMethod::Post,
	    .path = "/me/skirmish-pings",
	    .headers = {{"Accept", std::string(k_JsonType)}},
	    .body = {},
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        Succeed(callback, LobbyDone {});
	        },
	});
}

void LobbyClientSystem::SendApiCall(HttpMethod method, std::string path, std::string body,
                                    std::vector<online::HttpHeader> headers, LobbyCallback<HttpResponse> callback)
{
	if (!_config.has_value())
	{
		Fail(callback, ErrorOfKind(LobbyErrorKind::NotConfigured));
		return;
	}
	headers.emplace_back("Accept", std::string(k_JsonType));
	if (!body.empty())
	{
		headers.emplace_back("Content-Type", std::string(k_JsonType));
	}
	Authorized(Call {
	    .method = method,
	    .path = std::move(path),
	    .headers = std::move(headers),
	    .body = BytesOf(body),
	    .done =
	        [callback = std::move(callback)](HttpResponse&& response) {
		        // A 304 answer tells that the value of the tag that the call sent did not change
		        if (response.error == online::HttpError::None && response.status == 304)
		        {
			        Succeed(callback, std::move(response));
			        return;
		        }
		        if (auto error = LobbyErrorOf(response); error.kind != LobbyErrorKind::None)
		        {
			        Fail(callback, std::move(error));
			        return;
		        }
		        Succeed(callback, std::move(response));
	        },
	});
}

uint32_t LobbyClientSystem::AddEventListener(LobbyEventListener listener)
{
	const auto id = _nextListener++;
	_listeners.emplace_back(id, std::move(listener));
	return id;
}

void LobbyClientSystem::RemoveEventListener(uint32_t id)
{
	std::erase_if(_listeners, [id](const auto& entry) { return entry.first == id; });
}

void LobbyClientSystem::OpenPush()
{
	_pushWanted = true;
	if (_pushUnavailable || _push->IsOpen() || !_config.has_value())
	{
		return;
	}
	if (!AccessTokenValid())
	{
		// The handshake needs a new access token first
		Refresh([this](const LobbyError& error) {
			if (error.kind == LobbyErrorKind::None && _state == LobbySessionState::LoggedIn && AccessTokenValid())
			{
				OpenPush();
			}
			else if (_state == LobbySessionState::LoggedIn)
			{
				_reconnectAt = _clock() + _reconnectWait.Current();
			}
		});
		return;
	}
	std::string url;
	if (_config->client == lobby_api::ClientKind::Browser)
	{
		url = std::string(lobby_api::k_EventsPath);
	}
	else
	{
		// The origin is an https:// address, and the channel is at the same host over WSS
		constexpr std::string_view k_Https = "https://";
		url = fmt::format("wss://{}{}", std::string_view {_config->origin}.substr(k_Https.size()), lobby_api::k_EventsPath);
	}
	const auto generation = _generation;
	_push->Open(std::move(url), _accessToken,
	            online::PushHandlers {
	                .opened =
	                    [this, generation]() {
		                    if (generation != _generation)
		                    {
			                    return;
		                    }
		                    // The lobby sends "hello" first; the client then asks for its channels
		                    _reconnectWait.Reset();
	                    },
	                .message =
	                    [this, generation](std::string_view text) {
		                    if (generation == _generation)
		                    {
			                    HandlePush(text);
		                    }
	                    },
	                .closed =
	                    [this, generation](online::PushClose reason) {
		                    if (generation == _generation)
		                    {
			                    PushClosed(reason);
		                    }
	                    },
	            });
}

void LobbyClientSystem::PushClosed(online::PushClose reason)
{
	switch (reason)
	{
	case online::PushClose::Closed:
		return;
	case online::PushClose::Unavailable:
		// This build has no transport for the channel. The REST calls still work.
		_pushUnavailable = true;
		return;
	case online::PushClose::SignedOut:
	case online::PushClose::Banned:
		// The lobby ended the session, or banned the account
		EndSession();
		return;
	case online::PushClose::Refused:
		// The access token is old: the next open gets a new one first
		_accessToken.clear();
		[[fallthrough]];
	case online::PushClose::Lost:
		if (_state == LobbySessionState::LoggedIn && _pushWanted)
		{
			_reconnectAt = _clock() + _reconnectWait.Next();
		}
		return;
	}
}

void LobbyClientSystem::HandleControl(const lobby_api::PushEvent& frame)
{
	if (frame.type == lobby_api::events::k_Hello)
	{
		const auto position = lobby_api::ParsePushPosition(frame.data);
		if (!position.has_value())
		{
			return;
		}
		if (_epoch.empty())
		{
			// The first connection: the client wants the events from now
			_epoch = position->epoch;
			_lastSeq = position->seq;
			for (const auto& channel : _channels)
			{
				_push->Send(lobby_api::SubscribeFrame(true, channel));
			}
			return;
		}
		// A connection after a loss: the lobby sends again the events after the last one that the client got, and
		// subscribes the channels again
		_push->Send(lobby_api::ResumeFrame(_epoch, _lastSeq, _channels));
		return;
	}
	if (frame.type == lobby_api::events::k_Resumed || frame.type == lobby_api::events::k_Resync)
	{
		const auto position = lobby_api::ParsePushPosition(frame.data);
		if (!position.has_value())
		{
			return;
		}
		_epoch = position->epoch;
		if (frame.type == lobby_api::events::k_Resync)
		{
			// The lobby could not send the events that the client missed: the client continues from now, and the
			// next server list comes whole
			_lastSeq = position->seq;
			_serversTag.reset();
		}
	}
}

void LobbyClientSystem::HandlePush(std::string_view text)
{
	const auto event = lobby_api::ParsePushEvent(text);
	if (!event.has_value())
	{
		return;
	}
	if (!event->seq.has_value())
	{
		HandleControl(*event);
	}
	else
	{
		// An event that the client got before comes again after a resume
		if (*event->seq <= _lastSeq)
		{
			return;
		}
		_lastSeq = *event->seq;
	}
	if (event->type == lobby_api::events::k_ServersChanged || event->type == lobby_api::events::k_ServersRemoved)
	{
		if (const auto change = lobby_api::ParseServerChange(event->type, event->data); change.has_value())
		{
			const auto found =
			    std::ranges::find_if(_servers, [&change](const auto& server) { return server.id == change->server.id; });
			if (change->removed)
			{
				if (found != _servers.end())
				{
					_servers.erase(found);
				}
			}
			else if (found != _servers.end())
			{
				*found = change->server;
			}
			else
			{
				_servers.push_back(change->server);
			}
		}
	}
	GiveEventNames(*event);
	// The listeners get the events and the control frames. They can add or remove listeners, so they run from a copy.
	const auto listeners = _listeners;
	for (const auto& [id, listener] : listeners)
	{
		if (listener)
		{
			listener(*event);
		}
	}
	if (event->type == lobby_api::events::k_AccountEditor)
	{
		// Staff changed the editor right of the account: the game follows it at once
		if (const auto change = lobby_api::ParseEditorChange(event->data); change.has_value())
		{
			FollowEditorRight(change->editor, "an event of the lobby");
		}
	}
	if (event->type == lobby_api::events::k_AccountDebugger)
	{
		// Staff changed the debugger mark of the account: the debug menu bar shows or hides at once
		if (const auto change = lobby_api::ParseDebuggerChange(event->data); change.has_value())
		{
			FollowDebuggerRight(change->debugger, "an event of the lobby");
		}
	}
	if (event->type == lobby_api::events::k_AccountBanned)
	{
		// The lobby ended every session of the account and closes the channel
		EndSession();
	}
}

} // namespace openblack::ecs::systems
