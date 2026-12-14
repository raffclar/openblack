/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <chrono>
#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <LobbyApi.h>
#include <LobbyApiJson.h>
#include <fmt/format.h>
#include <gtest/gtest.h>

#include "Online/CreatureMindSend.h"
#include "Online/HttpClientInterface.h"
#include "Online/PushChannelInterface.h"
#include "Online/SiteSessionInterface.h"
#include "Online/TokenStoreInterface.h"

// Enable this define because the test makes the system itself
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/LobbyClientSystem.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace std::chrono_literals;
using online::HttpMethod;
using online::HttpResponse;

namespace
{

/// A web client that keeps each request until the test answers it
class FakeHttp final: public online::HttpClientInterface
{
public:
	struct Sent
	{
		online::HttpRequest request;
		online::HttpCallback callback;
	};

	online::HttpRequestId Send(online::HttpRequest request, online::HttpCallback callback) override
	{
		sent.push_back({std::move(request), std::move(callback)});
		return static_cast<online::HttpRequestId>(sent.size());
	}
	void Cancel(online::HttpRequestId /*id*/) override {}
	void Poll() override {}
	[[nodiscard]] size_t Pending() const override { return sent.size(); }

	/// Answers the oldest request
	void Answer(int32_t status, std::string_view body, std::vector<online::HttpHeader> headers = {})
	{
		ASSERT_FALSE(sent.empty());
		auto next = std::move(sent.front());
		sent.pop_front();
		next.callback(HttpResponse {
		    .error = online::HttpError::None,
		    .status = status,
		    .headers = std::move(headers),
		    .body = {body.begin(), body.end()},
		});
	}
	void Fail(online::HttpError error)
	{
		ASSERT_FALSE(sent.empty());
		auto next = std::move(sent.front());
		sent.pop_front();
		next.callback(HttpResponse {.error = error});
	}
	[[nodiscard]] const online::HttpRequest& Next() const { return sent.front().request; }
	[[nodiscard]] std::string NextBody() const { return {Next().body.begin(), Next().body.end()}; }
	[[nodiscard]] std::optional<std::string> NextHeader(std::string_view name) const
	{
		for (const auto& [key, value] : Next().headers)
		{
			if (key == name)
			{
				return value;
			}
		}
		return std::nullopt;
	}

	std::deque<Sent> sent;
};

class FakePush final: public online::PushChannelInterface
{
public:
	void Open(std::string url, std::string accessToken, online::PushHandlers handlers) override
	{
		++opens;
		lastUrl = std::move(url);
		lastToken = std::move(accessToken);
		_handlers = std::move(handlers);
	}
	void Send(std::string_view text) override { frames.emplace_back(text); }
	void Close() override
	{
		if (_open)
		{
			_open = false;
			++closes;
		}
	}
	void Poll() override {}
	[[nodiscard]] bool IsOpen() const override { return _open; }

	void Accept()
	{
		_open = true;
		_handlers.opened();
	}
	void Deliver(std::string_view text) { _handlers.message(text); }
	void Lose(online::PushClose reason)
	{
		_open = false;
		_handlers.closed(reason);
	}

	int opens {0};
	int closes {0};
	std::string lastUrl;
	std::string lastToken;
	std::vector<std::string> frames;

private:
	online::PushHandlers _handlers;
	bool _open {false};
};

class FakeTokens final: public online::TokenStoreInterface
{
public:
	explicit FakeTokens(std::optional<std::string>& kept)
	    : _kept(kept)
	{
	}
	[[nodiscard]] std::optional<std::string> Load() override { return _kept; }
	bool Save(std::string_view token) override
	{
		_kept = std::string(token);
		return true;
	}
	void Clear() override { _kept.reset(); }

private:
	std::optional<std::string>& _kept;
};

/// A page of the site that keeps each question until the test answers it
class FakeSite final: public online::SiteSessionInterface
{
public:
	void Request(online::HttpCallback callback) override { asked.push_back(std::move(callback)); }
	void Poll() override { ++polls; }

	/// Answers the oldest question
	void Answer(int32_t status, std::string_view body)
	{
		ASSERT_FALSE(asked.empty());
		auto next = std::move(asked.front());
		asked.pop_front();
		next(HttpResponse {
		    .error = online::HttpError::None, .status = status, .headers = {}, .body = {body.begin(), body.end()}});
	}
	void Fail()
	{
		ASSERT_FALSE(asked.empty());
		auto next = std::move(asked.front());
		asked.pop_front();
		next(HttpResponse {.error = online::HttpError::Network});
	}

	std::deque<online::HttpCallback> asked;
	int polls {0};
};

/// The answers of the site: an access token and no refresh token
constexpr std::string_view k_SiteSession =
    R"({"token_type":"Bearer","access_token":"site1","access_token_expires":"2026-10-22T10:15:00Z",)"
    R"("account":{"id":7,"name":"abc"},"email_required":false,"second_factor":"not_needed"})";
constexpr std::string_view k_SiteRenewed =
    R"({"token_type":"Bearer","access_token":"site2","access_token_expires":"2026-10-22T10:30:00Z",)"
    R"("account":{"id":7,"name":"abc"},"email_required":false,"second_factor":"not_needed"})";
constexpr std::string_view k_SiteOtherAccount =
    R"({"token_type":"Bearer","access_token":"site3","access_token_expires":"2026-10-22T10:30:00Z",)"
    R"("account":{"id":8,"name":"xyz"},"email_required":false,"second_factor":"not_needed"})";
constexpr std::string_view k_NotSignedIn =
    R"({"type":"about:blank","title":"Unauthorized","status":401,"detail":"Nobody is signed in on the site.",)"
    R"("code":"not_signed_in"})";

/// The test starts at 10:00, and the access token of the login lasts until 10:15
constexpr std::string_view k_Session =
    R"({"token_type":"Bearer","access_token":"access1","access_token_expires":"2026-10-22T10:15:00.000Z",)"
    R"("refresh_token":"refresh1","refresh_token_expires":"2026-11-21T10:00:00.000Z","account":{"id":7,"name":"abc"}})";
constexpr std::string_view k_Rotated =
    R"({"token_type":"Bearer","access_token":"access2","access_token_expires":"2026-10-22T12:00:00.000Z",)"
    R"("refresh_token":"refresh2","refresh_token_expires":"2026-11-21T10:00:00.000Z","account":{"id":7,"name":"abc"}})";
/// The first frame of the push channel
constexpr std::string_view k_Hello = R"({"type":"hello","data":{"epoch":"e1","seq":0,"account":{"id":7,"name":"abc"}}})";

/// A server as the lobby lists it
std::string ServerJson(std::string_view id, int32_t players)
{
	return fmt::format(R"({{"id":"{}","hostname":"Room {}","land":"Test","gamemode":"openstaging","locked":false,)"
	                   R"("password":false,"numplayers":{},"maxplayers":32,"gamever":"1.0","infoversion":1,)"
	                   R"("creatureversion":1,"oosversion":1,"players":[],"url":"wss://bw.example/game/{}",)"
	                   R"("updated":"2026-10-22T10:00:00Z"}})",
	                   id, id, players, id);
}
constexpr std::string_view k_Origin = "https://bw.example";

/// A client with fakes, and a clock that the test moves
class LobbyClientTest: public ::testing::Test
{
protected:
	/// A browser client with a page of the site
	void MakeWithSite()
	{
		Make(lobby_api::ClientKind::Browser, true, true);
		_client->SignInFromSite([](auto&& /*result*/) {});
		_site->Answer(200, k_SiteSession);
		_push->Accept();
		_push->Deliver(k_Hello);
	}

	void Make(lobby_api::ClientKind client = lobby_api::ClientKind::Desktop, bool configured = true, bool withSite = false)
	{
		std::unique_ptr<FakeSite> site;
		_site = nullptr;
		if (withSite)
		{
			site = std::make_unique<FakeSite>();
			_site = site.get();
		}
		auto push = std::make_unique<FakePush>();
		_push = push.get();
		std::optional<LobbyClientConfig> config;
		if (configured)
		{
			config = LobbyClientConfig {
			    .origin = client == lobby_api::ClientKind::Desktop ? std::string(k_Origin) : std::string {},
			    .client = client,
			};
		}
		_client = std::make_unique<LobbyClientSystem>(
		    config, _http, std::move(push), std::make_unique<FakeTokens>(_kept), [this]() { return _now; }, std::move(site),
		    [this](std::string_view name) { _names.emplace_back(name); });
	}

	/// Logs in and opens the push channel
	void LogIn()
	{
		_client->Login("abc", "secret", [](auto&& /*result*/) {});
		_http.Answer(201, k_Session);
		_push->Accept();
		_push->Deliver(k_Hello);
	}

	FakeHttp _http;
	FakePush* _push {nullptr};
	FakeSite* _site {nullptr};
	std::optional<std::string> _kept;
	/// 2026-10-22T10:00:00Z
	std::chrono::system_clock::time_point _now {std::chrono::seconds {1792663200}};
	std::unique_ptr<LobbyClientSystem> _client;
	/// The names that the client gave to its names sink
	std::vector<std::string> _names;
};

} // namespace

TEST_F(LobbyClientTest, WithNoLobbyEachCallFailsAtOnce)
{
	Make(lobby_api::ClientKind::Desktop, false);
	std::optional<LobbyErrorKind> kind;
	_client->Login("abc", "secret", [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotConfigured);
	_client->GetWeather({}, [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotConfigured);
	EXPECT_TRUE(_http.sent.empty());
	EXPECT_FALSE(_client->IsConfigured());
}

TEST_F(LobbyClientTest, LoginChecksTheNameAndThePasswordFirst)
{
	Make();
	std::optional<LobbyErrorKind> kind;
	_client->Login("a_b", "secret", [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::InvalidName);
	_client->Login("abc", "", [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::InvalidPassword);
	_client->Login("abc", std::string(33, 'p'), [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::InvalidPassword);
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, LoginKeepsTheRefreshTokenAndOpensThePushChannel)
{
	Make();
	std::optional<lobby_api::AccountRef> account;
	_client->Login("abc", "secret", [&](auto&& result) { account = result.value; });
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggingIn);
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().method, HttpMethod::Post);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions");
	EXPECT_EQ(_http.NextBody(), R"({"cookie":false,"name":"abc","password":"secret"})");
	_http.Answer(201, k_Session);

	ASSERT_TRUE(account.has_value());
	EXPECT_EQ(account->name, "abc");
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	EXPECT_EQ(_kept, "refresh1");
	EXPECT_EQ(_push->opens, 1);
	EXPECT_EQ(_push->lastUrl, "wss://bw.example/api/v1/events");
	EXPECT_EQ(_push->lastToken, "access1");
	// The client waits for "hello", and with no channel it asks for nothing
	_push->Accept();
	_push->Deliver(k_Hello);
	EXPECT_TRUE(_push->frames.empty());
}

TEST_F(LobbyClientTest, WrongPasswordIsRefusedAndKeepsNothing)
{
	Make();
	std::optional<LobbyErrorKind> kind;
	_client->Login("abc", "wrong", [&](auto&& result) { kind = result.error.kind; });
	_http.Answer(401, R"({"title":"Unauthorized","status":401,"detail":"Wrong name or password"})");
	EXPECT_EQ(kind, LobbyErrorKind::Refused);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_kept.has_value());
	EXPECT_EQ(_push->opens, 0);
}

TEST_F(LobbyClientTest, CallsSendTheAccessToken)
{
	Make();
	LogIn();
	std::optional<lobby_api::Me> me;
	_client->GetMe([&](auto&& result) { me = result.value; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me");
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access1");
	_http.Answer(200, R"({"id":7,"name":"abc"})");
	ASSERT_TRUE(me.has_value());
	EXPECT_EQ(me->id, 7);
}

TEST_F(LobbyClientTest, AnOldAccessTokenIsRefreshedOnceForTheCallsThatWait)
{
	Make();
	LogIn();
	_now += 15min;
	int answers = 0;
	_client->GetMe([&](auto&& result) { answers += result.Ok() ? 1 : 0; });
	_client->GetMyClans([&](auto&& result) { answers += result.Ok() ? 1 : 0; });
	// One refresh, and the two calls wait for it
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	EXPECT_EQ(_http.NextBody(), R"({"refresh_token":"refresh1"})");
	_http.Answer(200, k_Rotated);
	// The new refresh token replaces the old one at once, because each token works one time
	EXPECT_EQ(_kept, "refresh2");
	ASSERT_EQ(_http.sent.size(), 2u);
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access2");
	_http.Answer(200, R"({"id":7,"name":"abc"})");
	_http.Answer(200, R"({"clans":[]})");
	EXPECT_EQ(answers, 2);
}

TEST_F(LobbyClientTest, TheTokenIsRefreshedBeforeItStops)
{
	Make();
	LogIn();
	// 30 seconds before the end the client already gets a new pair
	_now += 900s - lobby_times::k_RefreshMargin;
	_client->GetMe([](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
}

TEST_F(LobbyClientTest, TheAccessTokenForADownloadStartsARefreshBeforeItStops)
{
	Make();
	// With no session there is no token, and no call goes
	EXPECT_EQ(_client->AccessTokenFor(120s), std::nullopt);
	LogIn();
	EXPECT_EQ(_client->AccessTokenFor(120s), "access1");
	EXPECT_TRUE(_http.sent.empty());
	// Within the margin, the client starts one refresh, and the old token stays usable until the new one comes
	_now += 900s - 100s;
	EXPECT_EQ(_client->AccessTokenFor(120s), "access1");
	EXPECT_EQ(_client->AccessTokenFor(120s), "access1");
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	_http.Answer(200, k_Rotated);
	EXPECT_EQ(_client->AccessTokenFor(120s), "access2");
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, AFailedRefreshForADownloadWaitsBeforeTheNextTry)
{
	Make();
	LogIn();
	_now += 900s - 100s;
	EXPECT_EQ(_client->AccessTokenFor(120s), "access1");
	_http.Fail(online::HttpError::Timeout);
	// The next frame does not send a refresh again at once
	EXPECT_EQ(_client->AccessTokenFor(120s), "access1");
	EXPECT_TRUE(_http.sent.empty());
	_now += lobby_times::k_TokenRefreshWait;
	EXPECT_EQ(_client->AccessTokenFor(120s), "access1");
	EXPECT_EQ(_http.sent.size(), 1u);
	// A token that stopped is not given
	_now += 1h;
	EXPECT_EQ(_client->AccessTokenFor(120s), std::nullopt);
}

TEST_F(LobbyClientTest, ARefusedAccessTokenGetsOneRefreshAndOneRetry)
{
	Make();
	LogIn();
	std::optional<LobbyResult<lobby_api::Me>> got;
	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->GetMe([&](auto&& result) { got = std::move(result); });
	_http.Answer(401, "{}");
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	_http.Answer(200, k_Rotated);
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access2");
	// A second refusal goes to the caller
	_http.Answer(401, "{}");
	ASSERT_TRUE(got.has_value());
	EXPECT_EQ(got->error.kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, ARefusedRefreshEndsTheSession)
{
	Make();
	LogIn();
	_now += 1h;
	std::optional<LobbyErrorKind> kind;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	_http.Answer(401, R"({"detail":"The refresh token was used before"})");
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_kept.has_value());
	EXPECT_FALSE(_client->GetAccount().has_value());
	EXPECT_EQ(_push->closes, 1);
}

TEST_F(LobbyClientTest, ANetworkFailureOfTheRefreshKeepsTheSession)
{
	Make();
	LogIn();
	_now += 1h;
	std::optional<LobbyErrorKind> kind;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	_http.Fail(online::HttpError::Timeout);
	EXPECT_EQ(kind, LobbyErrorKind::Timeout);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	EXPECT_EQ(_kept, "refresh1");
}

TEST_F(LobbyClientTest, ResumeUsesTheTokenOfTheStore)
{
	_kept = "stored";
	Make();
	std::optional<lobby_api::AccountRef> account;
	_client->ResumeSession([&](auto&& result) { account = result.value; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	EXPECT_EQ(_http.NextBody(), R"({"refresh_token":"stored"})");
	_http.Answer(200, k_Rotated);
	ASSERT_TRUE(account.has_value());
	EXPECT_EQ(account->id, 7);
	EXPECT_EQ(_kept, "refresh2");
	EXPECT_EQ(_push->opens, 1);
}

TEST_F(LobbyClientTest, ResumeWithNoTokenFailsWithoutACall)
{
	Make();
	std::optional<LobbyErrorKind> kind;
	_client->ResumeSession([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_TRUE(_http.sent.empty());
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
}

TEST_F(LobbyClientTest, TheBrowserUsesThePathsOfTheOriginAndTheCookie)
{
	Make(lobby_api::ClientKind::Browser);
	_client->ResumeSession([](auto&& /*result*/) {});
	// The cookie holds the refresh token, so the body has none
	EXPECT_EQ(_http.Next().url, "/api/v1/sessions/refresh");
	EXPECT_EQ(_http.NextBody(), "{}");
	_http.Answer(200, R"({"access_token":"a","access_token_expires":"2026-10-22T10:15:00Z","refresh_token":null,)"
	                  R"("refresh_token_expires":"2026-11-21T10:00:00Z","account":{"id":7,"name":"abc"}})");
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	EXPECT_FALSE(_kept.has_value());
	EXPECT_EQ(_push->lastUrl, "/api/v1/events");

	_client->Login("abc", "pw", [](auto&& /*result*/) {});
	EXPECT_EQ(_http.NextBody(), R"({"cookie":true,"name":"abc","password":"pw"})");
}

TEST_F(LobbyClientTest, LogoutForgetsTheTokensAlsoWhenTheLobbyFails)
{
	Make();
	LogIn();
	std::optional<LobbyErrorKind> kind;
	_client->Logout(true, [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(_http.Next().method, HttpMethod::Delete);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions");
	_http.Fail(online::HttpError::Network);
	EXPECT_EQ(kind, LobbyErrorKind::Network);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_kept.has_value());

	LogIn();
	_client->Logout(false, [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/current");
	_http.Answer(204, "");
	EXPECT_EQ(kind, LobbyErrorKind::None);
}

TEST_F(LobbyClientTest, AnswersOfAnEndedSessionAreIgnored)
{
	Make();
	LogIn();
	std::optional<LobbyErrorKind> kind;
	_now += 1h;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	// The ban comes while the refresh waits
	_push->Deliver(R"({"seq":1,"type":"account.banned","time":"2026-10-22T10:00:01Z","data":{}})");
	_http.Answer(200, k_Rotated);
	EXPECT_EQ(kind, LobbyErrorKind::Cancelled);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	// The token of the late answer is not kept
	EXPECT_FALSE(_kept.has_value());
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, ServerListUsesTheTagAndThePushChanges)
{
	Make();
	LogIn();
	std::optional<lobby_api::ServerList> list;
	_client->GetServers([&](auto&& result) { list = result.value; });
	EXPECT_FALSE(_http.NextHeader("If-None-Match").has_value());
	_http.Answer(200, R"({"servers":[)" + ServerJson("a", 1) + "]}", {{"etag", "\"v1\""}});
	ASSERT_TRUE(list.has_value());
	EXPECT_EQ(_client->GetKnownServers().size(), 1u);

	list.reset();
	_client->GetServers([&](auto&& result) { list = result.value; });
	EXPECT_EQ(_http.NextHeader("If-None-Match"), "\"v1\"");
	_http.Answer(304, "");
	ASSERT_TRUE(list.has_value());
	EXPECT_EQ(list->servers.size(), 1u);

	_client->WatchServers(true);
	EXPECT_EQ(_push->frames.back(), R"({"channel":"servers","type":"subscribe"})");
	_push->Deliver(R"({"seq":1,"type":"servers.changed","time":"2026-10-22T10:00:01Z","data":{"server":)" + ServerJson("b", 0) +
	               "}}");
	_push->Deliver(R"({"seq":2,"type":"servers.changed","time":"2026-10-22T10:00:02Z","data":{"server":)" + ServerJson("a", 5) +
	               "}}");
	ASSERT_EQ(_client->GetKnownServers().size(), 2u);
	EXPECT_EQ(_client->GetKnownServers()[0].numplayers, 5);
	_push->Deliver(R"({"seq":3,"type":"servers.removed","time":"2026-10-22T10:00:03Z","data":{"id":"b","reason":"timeout"}})");
	EXPECT_EQ(_client->GetKnownServers().size(), 1u);
	_client->WatchServers(false);
	EXPECT_EQ(_push->frames.back(), R"({"channel":"servers","type":"unsubscribe"})");
}

TEST_F(LobbyClientTest, PushEventsGoToTheListenersOnceInOrder)
{
	Make();
	LogIn();
	std::vector<std::string> seen;
	const auto id = _client->AddEventListener([&](const lobby_api::PushEvent& event) {
		seen.push_back(event.type + (event.seq.has_value() ? std::to_string(*event.seq) : std::string {}));
	});
	_push->Deliver(R"({"seq":1,"type":"chat.line","time":"2026-10-22T10:00:01Z","data":{}})");
	_push->Deliver(R"({"seq":1,"type":"chat.line","time":"2026-10-22T10:00:01Z","data":{}})");
	_push->Deliver(R"({"seq":5,"type":"chat.line","time":"2026-10-22T10:00:02Z","data":{}})");
	_push->Deliver(R"({"type":"error","data":{"code":"no_access","detail":"Join the server's room first."}})");
	_push->Deliver("not json");
	EXPECT_EQ(seen, (std::vector<std::string> {"chat.line1", "chat.line5", "error"}));

	_client->RemoveEventListener(id);
	_push->Deliver(R"({"seq":6,"type":"chat.line","time":"2026-10-22T10:00:03Z","data":{}})");
	EXPECT_EQ(seen.size(), 3u);
}

TEST_F(LobbyClientTest, ALostChannelOpensAgainWithTheLastEvent)
{
	Make();
	LogIn();
	_client->WatchServers(true);
	_client->WatchChannel("lobby", true);
	_push->Deliver(R"({"seq":9,"type":"chat.line","time":"2026-10-22T10:00:01Z","data":{}})");
	_push->Lose(online::PushClose::Lost);
	_client->Update();
	EXPECT_EQ(_push->opens, 1);
	_now += lobby_times::k_FirstReconnectWait;
	_client->Update();
	EXPECT_EQ(_push->opens, 2);
	_push->frames.clear();
	_push->Accept();
	EXPECT_TRUE(_push->frames.empty());
	_push->Deliver(R"({"type":"hello","data":{"epoch":"e1","seq":12,"account":{"id":7,"name":"abc"}}})");
	ASSERT_EQ(_push->frames.size(), 1u);
	EXPECT_EQ(_push->frames[0], R"({"channels":["servers","lobby"],"epoch":"e1","seq":9,"type":"resume"})");

	// The lobby lost the events: the client continues from the lobby's number
	_push->Deliver(R"({"type":"resync","data":{"epoch":"e2","seq":50}})");
	std::vector<int64_t> seen;
	_client->AddEventListener([&](const lobby_api::PushEvent& event) { seen.push_back(event.seq.value_or(0)); });
	_push->Deliver(R"({"seq":45,"type":"chat.line","time":"2026-10-22T10:00:02Z","data":{}})");
	_push->Deliver(R"({"seq":51,"type":"chat.line","time":"2026-10-22T10:00:03Z","data":{}})");
	EXPECT_EQ(seen, (std::vector<int64_t> {51}));
}

TEST_F(LobbyClientTest, AFirstConnectionSubscribesTheChannels)
{
	Make();
	_client->WatchServers(true);
	_client->Login("abc", "secret", [](auto&& /*result*/) {});
	_http.Answer(201, k_Session);
	_push->Accept();
	EXPECT_TRUE(_push->frames.empty());
	_push->Deliver(k_Hello);
	ASSERT_EQ(_push->frames.size(), 1u);
	EXPECT_EQ(_push->frames[0], R"({"channel":"servers","type":"subscribe"})");
}

TEST_F(LobbyClientTest, ASignOutOrABanOfTheChannelEndsTheSession)
{
	Make();
	LogIn();
	_push->Lose(online::PushClose::SignedOut);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_kept.has_value());
	LogIn();
	_push->Lose(online::PushClose::Banned);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
}

TEST_F(LobbyClientTest, TheWaitAfterALossDoublesToTheMost)
{
	Make();
	LogIn();
	auto wait = lobby_times::k_FirstReconnectWait;
	for (int loss = 0; loss < 10; ++loss)
	{
		_push->Lose(online::PushClose::Lost);
		_now += wait - 1s;
		_client->Update();
		const auto opens = _push->opens;
		_now += 1s;
		_client->Update();
		EXPECT_EQ(_push->opens, opens + 1) << loss;
		wait = std::min(wait * 2, lobby_times::k_MostReconnectWait);
	}
}

TEST_F(LobbyClientTest, ABuildWithNoTransportDoesNotTryAgain)
{
	Make();
	LogIn();
	_push->Lose(online::PushClose::Unavailable);
	_now += 1h;
	_client->Update();
	EXPECT_EQ(_push->opens, 1);
}

TEST_F(LobbyClientTest, ABanEndsTheSession)
{
	Make();
	LogIn();
	bool told = false;
	_client->AddEventListener([&](const lobby_api::PushEvent& event) { told = event.type == "account.banned"; });
	_push->Deliver(R"({"seq":1,"type":"account.banned","time":"2026-10-22T10:00:01Z","data":{"reason":"cheat"}})");
	EXPECT_TRUE(told);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_kept.has_value());
}

TEST_F(LobbyClientTest, AJoinTicketMustBeForAnEncryptedSocket)
{
	Make();
	LogIn();
	std::optional<LobbyResult<lobby_api::JoinTicket>> got;
	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->RequestJoinTicket("eden", game_socket::Role::God, [&](auto&& result) { got = std::move(result); });
	EXPECT_EQ(_http.Next().method, HttpMethod::Post);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/servers/eden/tickets");
	EXPECT_EQ(_http.NextBody(), R"({"role":"god"})");
	_http.Answer(201, R"({"url":"ws://bw.example/game/eden","ticket":"t","expires":"2026-10-22T10:01:00Z"})");
	ASSERT_TRUE(got.has_value());
	EXPECT_EQ(got->error.kind, LobbyErrorKind::AddressRefused);

	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->RequestJoinTicket("eden", game_socket::Role::Observer, [&](auto&& result) { got = std::move(result); });
	EXPECT_EQ(_http.NextBody(), R"({"role":"observer"})");
	_http.Answer(201,
	             R"({"url":"wss://bw.example/game/eden","ticket":"t","expires":"2026-10-22T10:01:00Z","role":"observer"})");
	ASSERT_TRUE(got->Ok());
	EXPECT_EQ(got->value->ticket, "t");
	EXPECT_EQ(got->value->role, "observer");
}

TEST_F(LobbyClientTest, AFullRoomGivesTheCodeOfTheProblem)
{
	Make();
	LogIn();
	std::optional<LobbyResult<lobby_api::JoinTicket>> got;
	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->RequestJoinTicket("eden", game_socket::Role::God, [&](auto&& result) { got = std::move(result); });
	_http.Answer(409,
	             R"({"type":"about:blank","title":"Conflict","status":409,)"
	             R"("detail":"The room is full. You can still join as an observer.","instance":"/x","code":"server_full"})");
	ASSERT_TRUE(got.has_value());
	EXPECT_EQ(got->error.kind, LobbyErrorKind::Refused);
	EXPECT_EQ(got->error.code, "server_full");
}

TEST_F(LobbyClientTest, TheSessionSaysWhenTheAccountNeedsAnEmailAddress)
{
	Make();
	EXPECT_FALSE(_client->IsEmailRequired());
	_client->Login("abc", "secret", [](auto&& /*result*/) {});
	_http.Answer(201, R"({"token_type":"Bearer","access_token":"access1","access_token_expires":"2026-10-22T10:15:00.000Z",)"
	                  R"("refresh_token":"refresh1","refresh_token_expires":"2026-11-21T10:00:00.000Z",)"
	                  R"("account":{"id":7,"name":"abc"},"email_required":true,"second_factor":"not_needed"})");
	EXPECT_TRUE(_client->IsEmailRequired());
	_client->Logout(false, [](auto&& /*result*/) {});
	_http.Answer(204, "");
	EXPECT_FALSE(_client->IsEmailRequired());
}

TEST_F(LobbyClientTest, ClansRankingAndPlayerUseTheirPaths)
{
	Make();
	LogIn();
	_client->GetClan(3, [](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/clans/3");
	_http.Answer(200, R"({"id":3,"name":"A"})");
	_client->GetPlayerRanking({.limit = 50, .offset = 50}, [](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/rankings/players?limit=50&offset=50");
	_http.Answer(200, R"({"players":[],"count":60})");
	_client->GetClanRanking({}, [](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/rankings/clans?limit=50&offset=0");
	_http.Answer(200, R"({"clans":[],"count":0})");
	_client->GetPlayer(4, [](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/players/4");
	_http.Answer(200, R"({"id":4,"name":"x"})");
}

TEST_F(LobbyClientTest, ThePlayersOfTheRankingsAndThePagesGoToTheNamesSink)
{
	Make();
	LogIn();
	_names.clear();
	_client->GetPlayerRanking({}, [](auto&& /*result*/) {});
	_http.Answer(200, R"({"players":[{"position":1,"account":{"id":5,"name":"Ann"},"points":3,"games_ranked":1},)"
	                  R"({"position":2,"account":{"id":6,"name":"Bob"},"points":2,"games_ranked":1}],"count":2})");
	_client->GetClan(3, [](auto&& /*result*/) {});
	_http.Answer(200, R"({"id":3,"name":"The Clan","leader":"Cid"})");
	_client->GetPlayer(4, [](auto&& /*result*/) {});
	_http.Answer(200, R"({"id":4,"name":"Dee"})");
	EXPECT_EQ(_names, (std::vector<std::string> {"Ann", "Bob", "Cid", "Dee"}));

	// A clan ranking names clans, not players. An answer that does not read gives no names.
	_client->GetClanRanking({}, [](auto&& /*result*/) {});
	_http.Answer(200, R"({"clans":[{"position":1,"id":3,"name":"The Clan","points":5}],"count":1})");
	_client->GetPlayer(4, [](auto&& /*result*/) {});
	_http.Answer(200, "not json");
	EXPECT_EQ(_names.size(), 4u);
}

TEST_F(LobbyClientTest, TheNamesOfTheChatAndOfThePresenceEventsGoToTheNamesSink)
{
	Make();
	LogIn();
	_names.clear();
	_push->Deliver(R"({"seq":1,"type":"chat.line","time":"2026-10-22T10:00:01Z","data":{"channel":"lobby",)"
	               R"("from":{"id":5,"name":"Ann"},"text":"hello"}})");
	_push->Deliver(R"({"seq":2,"type":"chat.joined","time":"2026-10-22T10:00:02Z","data":{"channel":"lobby",)"
	               R"("account":{"id":6,"name":"Bob"}}})");
	_push->Deliver(R"({"seq":3,"type":"chat.left","time":"2026-10-22T10:00:03Z","data":{"channel":"lobby",)"
	               R"("account":{"id":7,"name":"Cid"}}})");
	EXPECT_EQ(_names, (std::vector<std::string> {"Ann", "Bob", "Cid"}));

	// The members and the history of a subscribed channel, and the players of a changed server
	_push->Deliver(
	    R"({"type":"subscribed","data":{"channel":"lobby","members":[{"account":{"id":8,"name":"Dee"},)"
	    R"("status":"online"}],"history":[{"seq":1,"time":"2026-10-22T10:00:00Z","from":{"id":9,"name":"Eli"},"text":"hi"}]}})");
	EXPECT_NE(std::ranges::find(_names, "Dee"), _names.end());
	EXPECT_NE(std::ranges::find(_names, "Eli"), _names.end());
	auto server = ServerJson("s1", 1);
	server.replace(server.find(R"("players":[])"), 12, R"("players":[{"account":{"id":10,"name":"Flo"},"role":"god"}])");
	_push->Deliver(R"({"seq":4,"type":"servers.changed","time":"2026-10-22T10:00:04Z","data":{"server":)" + server + "}}");
	EXPECT_NE(std::ranges::find(_names, "Flo"), _names.end());
}

TEST_F(LobbyClientTest, PlayerDetailLinesSendTheVersionOfTheGame)
{
	Make();
	LogIn();
	std::optional<LobbyResult<lobby_api::PlayerDetailLines>> got;
	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->GetPlayerDetailLines(4, "0.1.0+ab c", [&](auto&& result) { got = std::move(result); });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/players/4/details?version=0.1.0%2Bab%20c");
	_http.Answer(200, R"({"lines":[{"label":"Points","value":"12"}]})");
	ASSERT_TRUE(got.has_value() && got->Ok());
	EXPECT_EQ(got->value->lines.at(0).label, "Points");
}

TEST_F(LobbyClientTest, TheLogoMustBeABmpFile)
{
	Make();
	LogIn();
	std::optional<LobbyResult<std::vector<uint8_t>>> got;
	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->GetClanLogo(3, [&](auto&& result) { got = std::move(result); });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/clans/3/logo");
	_http.Answer(200, "BM\x01\x02");
	ASSERT_TRUE(got->Ok());
	EXPECT_EQ(got->value->size(), 4u);
	// NOLINTNEXTLINE(bugprone-move-forwarding-reference): the callback gets a value that it may take
	_client->GetClanLogo(3, [&](auto&& result) { got = std::move(result); });
	_http.Answer(200, "<html>");
	EXPECT_EQ(got->error.kind, LobbyErrorKind::BadAnswer);
}

TEST_F(LobbyClientTest, WeatherAsksForTheDay)
{
	Make();
	LogIn();
	std::optional<lobby_api::RealWeather> weather;
	_client->GetWeather({.year = 2026, .month = 10, .day = 2}, [&](auto&& result) { weather = result.value; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/weather?date=2026-10-02");
	_http.Answer(200, R"({"temperature":12,"visibility":80,"type":2,"city":"Guildford","area":"Surrey","country":"gb"})");
	ASSERT_TRUE(weather.has_value());
	EXPECT_EQ(weather->type, 2);
}

TEST_F(LobbyClientTest, CreatureUploadSendsTheThreeFiles)
{
	Make();
	LogIn();
	std::optional<lobby_api::CreatureUploadReply> reply;
	_client->UploadCreature(
	    lobby_api::CreatureUpload {
	        .package = {'L', 'H'},
	        .mind = {1},
	        .mindFileName = "_A_b_c.chl",
	        .physique = {2},
	        .physiqueFileName = "_A_b_c.phy",
	    },
	    [&](auto&& result) { reply = result.value; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/creatures");
	const auto type = _http.NextHeader("Content-Type");
	ASSERT_TRUE(type.has_value());
	EXPECT_TRUE(type->starts_with("multipart/form-data; boundary=openblack-"));
	const auto body = _http.NextBody();
	EXPECT_NE(body.find(R"(name="lhp"; filename="creature.lhp")"), std::string::npos);
	EXPECT_NE(body.find(R"(name="mind"; filename="_A_b_c.chl")"), std::string::npos);
	EXPECT_NE(body.find(R"(name="physique"; filename="_A_b_c.phy")"), std::string::npos);
	_http.Answer(201, R"({"url":"https://bw.example/creatures/abc"})");
	ASSERT_TRUE(reply.has_value());
	EXPECT_EQ(reply->url, "https://bw.example/creatures/abc");
}

TEST(LobbyPlayerFiles, ThePathOfAFileEncodesTheFolderAndTheName)
{
	EXPECT_EQ(lobby_api::PlayerFilePath(lobby_api::k_CreatureMindFolder, "C4a4f6e63.erc"),
	          "/me/files?folder=Scripts%2FCreatureMind&name=C4a4f6e63.erc");
	EXPECT_EQ(lobby_api::PercentEncoded("a b&c=d/~"), "a%20b%26c%3Dd%2F~");
	EXPECT_EQ(lobby_api::PercentEncoded("\xC3\xA9"), "%C3%A9");
}

TEST_F(LobbyClientTest, APlayerFileGoesAsItsBytesToItsPlaceInTheAccountsFiles)
{
	Make();
	LogIn();
	bool done = false;
	_client->PutPlayerFile("Scripts/CreatureMind", "C4a4f6e63.erc", {0x21, 0x00, 0xFF},
	                       [&](auto&& result) { done = result.Ok(); });
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().method, HttpMethod::Put);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/files?folder=Scripts%2FCreatureMind&name=C4a4f6e63.erc");
	EXPECT_EQ(_http.NextHeader("Content-Type"), "application/octet-stream");
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access1");
	EXPECT_EQ(_http.Next().body, (std::vector<uint8_t> {0x21, 0x00, 0xFF}));
	_http.Answer(201, R"({"id":"00000000-0000-0000-0000-000000000001"})");
	EXPECT_TRUE(done);
}

TEST(CreatureMindSendRules, OnlyASignedInAccountThatIsNotAGuestSendsTheMind)
{
	using online::creature_mind_send::Sends;
	EXPECT_TRUE(Sends(LobbySessionState::LoggedIn, false));
	EXPECT_FALSE(Sends(LobbySessionState::LoggedIn, true));
	EXPECT_FALSE(Sends(LobbySessionState::LoggingIn, false));
	EXPECT_FALSE(Sends(LobbySessionState::LoggedOut, false));
}

TEST_F(LobbyClientTest, TheMindFileGoesToTheFolderOfTheCreatureMindsOnlyWithASession)
{
	Make();
	const std::vector<uint8_t> mind {1, 2, 3};
	online::creature_mind_send::Send(*_client, "C4a4f6e63.erc", mind);
	EXPECT_TRUE(_http.sent.empty());

	LogIn();
	online::creature_mind_send::Send(*_client, "C4a4f6e63.erc", mind);
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/files?folder=Scripts%2FCreatureMind&name=C4a4f6e63.erc");
	EXPECT_EQ(_http.Next().body, mind);
	_http.Answer(200, "{}");
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, ErrorsOfTheLobbyHaveTheirKinds)
{
	EXPECT_EQ(LobbyErrorOf(HttpResponse {.status = 200}).kind, LobbyErrorKind::None);
	EXPECT_EQ(LobbyErrorOf(HttpResponse {.status = 404}).kind, LobbyErrorKind::Refused);
	EXPECT_EQ(LobbyErrorOf(HttpResponse {.status = 503}).kind, LobbyErrorKind::ServerFault);
	EXPECT_EQ(LobbyErrorOf(HttpResponse {.error = online::HttpError::Tls}).kind, LobbyErrorKind::Tls);
	EXPECT_EQ(LobbyErrorOf(HttpResponse {.error = online::HttpError::AddressRefused}).kind, LobbyErrorKind::AddressRefused);
	const std::string_view problem = R"({"detail":"Slow down"})";
	const auto limited =
	    LobbyErrorOf(HttpResponse {.status = 429, .headers = {{"retry-after", "5"}}, .body = {problem.begin(), problem.end()}});
	EXPECT_EQ(limited.kind, LobbyErrorKind::RateLimited);
	EXPECT_EQ(limited.retryAfterSeconds, 5);
	EXPECT_EQ(limited.detail, "Slow down");
}

TEST_F(LobbyClientTest, CallsWithNoSessionFailWithoutACall)
{
	Make();
	std::optional<LobbyErrorKind> kind;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, TheSkirmishMessageSendsNoDataWithTheAccessToken)
{
	Make();
	LogIn();
	std::optional<bool> ok;
	_client->SendSkirmishPing([&](auto&& result) { ok = result.Ok(); });
	EXPECT_EQ(_http.Next().method, HttpMethod::Post);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/skirmish-pings");
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access1");
	EXPECT_TRUE(_http.Next().body.empty());
	_http.Answer(204, "");
	EXPECT_EQ(ok, true);
}

TEST_F(LobbyClientTest, TheSkirmishMessageNeedsALobbyAndASession)
{
	Make(lobby_api::ClientKind::Desktop, false);
	std::optional<LobbyErrorKind> kind;
	_client->SendSkirmishPing([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotConfigured);
	Make();
	_client->SendSkirmishPing([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, ThePingSendsTheFriendsAndReadsTheOnlineFriends)
{
	Make();
	LogIn();
	std::optional<lobby_api::PingReply> reply;
	_client->SendPing({3, 4}, [&](auto&& result) { reply = result.value; });
	EXPECT_EQ(_http.Next().method, HttpMethod::Post);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/pings");
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access1");
	EXPECT_EQ(_http.NextBody(), R"({"friends":[3,4]})");
	_http.Answer(200, R"({"online": [4], "here": [{"id": 10000000, "name": "Hi"}]})");
	ASSERT_TRUE(reply.has_value());
	EXPECT_EQ(reply->online, std::vector<int64_t> {4});
	EXPECT_EQ(reply->here.at(0).name, "Hi");
}

TEST_F(LobbyClientTest, APingSendsAtMost100Friends)
{
	Make();
	LogIn();
	std::vector<int64_t> friends(120, 9);
	_client->SendPing(std::move(friends), [](auto&&) {});
	const auto body = _http.NextBody();
	EXPECT_EQ(std::ranges::count(body, '9'), 100);
}

TEST_F(LobbyClientTest, ALineToAnAccountGoesToItsAddress)
{
	Make();
	LogIn();
	std::optional<bool> ok;
	_client->SendPersonLine(301, "hello", [&](auto&& result) { ok = result.Ok(); });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/accounts/301/lines");
	EXPECT_EQ(_http.NextBody(), R"({"text":"hello"})");
	_http.Answer(201, R"({"seq": 3})");
	EXPECT_EQ(ok, true);
	std::optional<LobbyErrorKind> kind;
	_client->SendPersonLine(301, "", [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::Refused);
}

TEST_F(LobbyClientTest, AMapDownloadStopsAtTheSizeOfTheListAndRefusesAnotherSize)
{
	Make();
	LogIn();
	lobby_api::OnlineMap map;
	map.sha256 = std::string(64, 'a');
	map.size = 4;
	std::optional<std::vector<uint8_t>> file;
	_client->DownloadMap(map, [&](auto&& result) { file = result.value; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/maps/" + map.sha256);
	EXPECT_TRUE(_http.Next().large);
	EXPECT_EQ(_http.Next().mostBytes, 4u);
	_http.Answer(200, "abcd");
	ASSERT_TRUE(file.has_value());
	EXPECT_EQ(file->size(), 4u);

	// An answer of another size is a bad answer
	std::optional<LobbyErrorKind> kind;
	_client->DownloadMap(map, [&](auto&& result) { kind = result.error.kind; });
	_http.Answer(200, "abc");
	EXPECT_EQ(kind, LobbyErrorKind::BadAnswer);

	// A list with no size keeps the limit of a large file
	map.size = 0;
	file.reset();
	_client->DownloadMap(map, [&](auto&& result) { file = result.value; });
	EXPECT_EQ(_http.Next().mostBytes, 0u);
	_http.Answer(200, "abcdef");
	ASSERT_TRUE(file.has_value());
	EXPECT_EQ(file->size(), 6u);
}

TEST_F(LobbyClientTest, AMapPieceAsksForARangeAndTakesTheRangeOrTheFullFile)
{
	Make();
	LogIn();
	lobby_api::OnlineMap map;
	map.sha256 = std::string(64, 'a');
	map.size = 10;
	std::optional<lobby_api::FilePiece> piece;
	_client->DownloadMapPiece(map, 4, 4, [&](auto&& result) { piece = result.value; });
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/maps/" + map.sha256);
	EXPECT_EQ(_http.NextHeader("Range"), "bytes=4-7");
	EXPECT_TRUE(_http.Next().large);
	_http.Answer(206, "efgh", {{"content-range", "bytes 4-7/10"}});
	ASSERT_TRUE(piece.has_value());
	EXPECT_EQ(piece->offset, 4u);
	EXPECT_EQ(piece->total, 10u);
	EXPECT_EQ(piece->bytes.size(), 4u);

	// A server that gives no ranges gives the full file at offset 0
	piece.reset();
	_client->DownloadMapPiece(map, 4, 4, [&](auto&& result) { piece = result.value; });
	_http.Answer(200, "abcdefghij");
	ASSERT_TRUE(piece.has_value());
	EXPECT_EQ(piece->offset, 0u);
	EXPECT_EQ(piece->bytes.size(), 10u);

	// The last piece can be shorter than the request
	piece.reset();
	_client->DownloadMapPiece(map, 8, 4, [&](auto&& result) { piece = result.value; });
	_http.Answer(206, "ij", {{"content-range", "bytes 8-9/10"}});
	ASSERT_TRUE(piece.has_value());
	EXPECT_EQ(piece->bytes.size(), 2u);

	// A range at another place, of another file size, or with no header is a bad answer
	for (const auto& [range, body] : std::vector<std::pair<std::string, std::string>> {
	         {"bytes 5-8/10", "fghi"}, {"bytes 4-7/11", "efgh"}, {"", "efgh"}, {"bytes 4-5/10", "ef"}})
	{
		std::optional<LobbyErrorKind> kind;
		_client->DownloadMapPiece(map, 4, 4, [&](auto&& result) { kind = result.error.kind; });
		_http.Answer(206, body,
		             range.empty() ? std::vector<online::HttpHeader> {}
		                           : std::vector<online::HttpHeader> {{"content-range", range}});
		EXPECT_EQ(kind, LobbyErrorKind::BadAnswer) << range;
	}
}

TEST_F(LobbyClientTest, APieceOfAMapWithAPackageComesFromTheSite)
{
	Make();
	LogIn();
	lobby_api::OnlineMap map;
	map.sha256 = std::string(64, 'a');
	map.size = 100;
	map.packageSha256 = std::string(64, 'b');
	map.packageSize = 6;
	map.packageUrl = "/maps/" + map.packageSha256 + ".obmap";
	std::optional<lobby_api::FilePiece> piece;
	_client->DownloadMapPiece(map, 0, 4, [&](auto&& result) { piece = result.value; });
	EXPECT_TRUE(_http.Next().url.ends_with(map.packageUrl));
	EXPECT_EQ(_http.NextHeader("Range"), "bytes=0-3");
	_http.Answer(206, "pack", {{"content-range", "bytes 0-3/6"}});
	ASSERT_TRUE(piece.has_value());
	EXPECT_EQ(piece->total, 6u);
}

TEST(LobbyApiRange, TheHeadersOfARange)
{
	EXPECT_EQ(lobby_api::RangeHeaderOf(0, 262143), "bytes=0-262143");
	const auto range = lobby_api::ParseContentRange("bytes 4-7/10");
	ASSERT_TRUE(range.has_value());
	EXPECT_EQ(range->first, 4u);
	EXPECT_EQ(range->last, 7u);
	EXPECT_EQ(range->total, 10u);
	for (const auto* bad : {"bytes 4-7/*", "bytes */10", "bytes 7-4/10", "bytes 4-10/10", "items 4-7/10", "bytes 4-7/10x",
	                        "bytes -7/10", "bytes 4-/10", "bytes 4-7"})
	{
		EXPECT_FALSE(lobby_api::ParseContentRange(bad).has_value()) << bad;
	}
}

TEST(HttpLimits, ASmallerLimitOfTheRequestTakesThePlaceOfTheLimitOfItsKind)
{
	online::HttpRequest request;
	EXPECT_EQ(online::MostAnswerBytes(request, 100), 100u);
	request.mostBytes = 40;
	EXPECT_EQ(online::MostAnswerBytes(request, 100), 40u);
	// A limit of the request cannot make the limit of its kind larger
	request.mostBytes = 400;
	EXPECT_EQ(online::MostAnswerBytes(request, 100), 100u);
}

TEST_F(LobbyClientTest, TheSiteGivesASessionWithNoNameAndNoPassword)
{
	Make(lobby_api::ClientKind::Browser, true, true);
	EXPECT_TRUE(_client->CanSignInFromSite());
	std::optional<lobby_api::AccountRef> account;
	_client->SignInFromSite([&](auto&& result) { account = result.value; });
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggingIn);
	EXPECT_TRUE(_http.sent.empty());
	ASSERT_EQ(_site->asked.size(), 1u);
	_site->Answer(200, k_SiteSession);
	ASSERT_TRUE(account.has_value());
	EXPECT_EQ(account->id, 7);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	EXPECT_TRUE(_client->IsSignedInFromSite());
	// The game keeps no token in a store, and the push channel uses the access token of the site
	EXPECT_FALSE(_kept.has_value());
	EXPECT_EQ(_push->opens, 1);
	EXPECT_EQ(_push->lastToken, "site1");
	// A second sign-in while the session lives asks nothing
	_client->SignInFromSite([&](auto&& result) { account = result.value; });
	EXPECT_TRUE(_site->asked.empty());
	_client->Update();
	EXPECT_EQ(_site->polls, 1);
}

TEST_F(LobbyClientTest, WithNoPageOfTheSiteTheClientDoesNotAskIt)
{
	Make();
	EXPECT_FALSE(_client->CanSignInFromSite());
	std::optional<LobbyErrorKind> kind;
	_client->SignInFromSite([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotConfigured);
	EXPECT_TRUE(_http.sent.empty());
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
}

TEST_F(LobbyClientTest, NobodySignedInOnTheSiteGivesNotLoggedIn)
{
	Make(lobby_api::ClientKind::Browser, true, true);
	std::optional<LobbyErrorKind> kind;
	_client->SignInFromSite([&](auto&& result) { kind = result.error.kind; });
	_site->Answer(401, k_NotSignedIn);
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_EQ(_push->opens, 0);
	// A page with no site around it gives a failure of the network
	_client->SignInFromSite([&](auto&& result) { kind = result.error.kind; });
	_site->Fail();
	EXPECT_EQ(kind, LobbyErrorKind::Network);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	// The site can still answer later
	EXPECT_TRUE(_client->CanSignInFromSite());
}

TEST_F(LobbyClientTest, AGuestSessionOfTheSiteGivesTheRightsWithNoAccount)
{
	Make(lobby_api::ClientKind::Browser, true, true);
	EXPECT_EQ(_client->GetAccountEditor(), std::nullopt);
	_client->SignInAtStart();
	ASSERT_EQ(_site->asked.size(), 1u);
	// The session ends at 12:00 on the day of the test
	_site->Answer(200, R"({"guest":{"editor":true,"debugger":true,"multiplayer":false,"expires":"2026-10-22T12:00:00Z"}})");
	EXPECT_TRUE(_client->IsGuest());
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_client->GetAccount().has_value());
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(true));
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(true));
	EXPECT_EQ(_push->opens, 0);
	EXPECT_TRUE(_http.sent.empty());

	// The multiplayer screens do not ask the site again: the guest has no lobby session
	EXPECT_FALSE(_client->CanSignInFromSite());
	std::optional<LobbyErrorKind> kind;
	_client->SignInFromSite([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_TRUE(_site->asked.empty());

	// At the end of the guest session, the guest has no rights
	_now += 2h;
	EXPECT_FALSE(_client->IsGuest());
	EXPECT_EQ(_client->GetAccountEditor(), std::nullopt);
	EXPECT_EQ(_client->GetAccountDebugger(), std::nullopt);
}

TEST_F(LobbyClientTest, ASiteAnswerWithARefreshTokenIsRefused)
{
	Make(lobby_api::ClientKind::Browser, true, true);
	std::optional<LobbyErrorKind> kind;
	_client->SignInFromSite([&](auto&& result) { kind = result.error.kind; });
	_site->Answer(200, k_Session);
	EXPECT_EQ(kind, LobbyErrorKind::BadAnswer);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_kept.has_value());
}

TEST_F(LobbyClientTest, AnOldSiteTokenIsRenewedFromTheSite)
{
	MakeWithSite();
	_now += 15min;
	int answers = 0;
	_client->GetMe([&](auto&& result) { answers += result.Ok() ? 1 : 0; });
	_client->GetMyClans([&](auto&& result) { answers += result.Ok() ? 1 : 0; });
	// One question to the site, no refresh call, and the two calls wait for it
	EXPECT_TRUE(_http.sent.empty());
	ASSERT_EQ(_site->asked.size(), 1u);
	_site->Answer(200, k_SiteRenewed);
	ASSERT_EQ(_http.sent.size(), 2u);
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer site2");
	_http.Answer(200, R"({"id":7,"name":"abc"})");
	_http.Answer(200, R"({"clans":[]})");
	EXPECT_EQ(answers, 2);
	EXPECT_TRUE(_client->IsSignedInFromSite());
}

TEST_F(LobbyClientTest, ARefusedSiteTokenGetsANewOneFromTheSite)
{
	MakeWithSite();
	_client->GetMe([](auto&& /*result*/) {});
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer site1");
	_http.Answer(401, "");
	ASSERT_EQ(_site->asked.size(), 1u);
	_site->Answer(200, k_SiteRenewed);
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer site2");
}

TEST_F(LobbyClientTest, ASignOutOnTheSiteEndsTheSessionAtTheRenewal)
{
	MakeWithSite();
	_now += 15min;
	std::optional<LobbyErrorKind> kind;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	_site->Answer(401, k_NotSignedIn);
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_client->IsSignedInFromSite());
	EXPECT_FALSE(_push->IsOpen());
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, AnotherAccountOnTheSiteEndsTheSession)
{
	MakeWithSite();
	_now += 15min;
	std::optional<LobbyErrorKind> kind;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	_site->Answer(200, k_SiteOtherAccount);
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, ANetworkFailureOfTheSiteKeepsTheSession)
{
	MakeWithSite();
	_now += 15min;
	std::optional<LobbyErrorKind> kind;
	_client->GetMe([&](auto&& result) { kind = result.error.kind; });
	_site->Fail();
	EXPECT_EQ(kind, LobbyErrorKind::Network);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
}

TEST_F(LobbyClientTest, ALogoutStopsTheSignInFromTheSiteForTheRun)
{
	MakeWithSite();
	_client->Logout(false, [](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "/api/v1/sessions/current");
	_http.Answer(204, "");
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_client->CanSignInFromSite());
	std::optional<LobbyErrorKind> kind;
	_client->SignInFromSite([&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotLoggedIn);
	EXPECT_TRUE(_site->asked.empty());
}

TEST_F(LobbyClientTest, ALoginWithAPasswordIsNotASessionOfTheSite)
{
	MakeWithSite();
	_client->Login("abc", "pw", [](auto&& /*result*/) {});
	_http.Answer(201, R"({"access_token":"a","access_token_expires":"2026-10-22T10:15:00Z","refresh_token":null,)"
	                  R"("refresh_token_expires":"2026-11-21T10:00:00Z","account":{"id":7,"name":"abc"}})");
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	EXPECT_FALSE(_client->IsSignedInFromSite());
	// Its renewal uses the cookie of the refresh token, not the site
	_now += 15min;
	_client->GetMe([](auto&& /*result*/) {});
	EXPECT_EQ(_http.Next().url, "/api/v1/sessions/refresh");
	EXPECT_TRUE(_site->asked.empty());
}

TEST_F(LobbyClientTest, ApiCallsSendTheSessionAndGiveTheAnswer)
{
	Make();
	LogIn();
	std::optional<int32_t> status;
	std::optional<LobbyError> error;
	_client->SendApiCall(HttpMethod::Put, "/lobbies/l1/members/me", R"({"ready":true})", {{"If-None-Match", "\"t\""}},
	                     [&](auto&& result) {
		                     if (result.Ok())
		                     {
			                     status = result.value->status;
		                     }
		                     else
		                     {
			                     error = result.error;
		                     }
	                     });
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().method, HttpMethod::Put);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/lobbies/l1/members/me");
	EXPECT_EQ(_http.NextBody(), R"({"ready":true})");
	EXPECT_EQ(_http.NextHeader("Authorization"), "Bearer access1");
	EXPECT_EQ(_http.NextHeader("Content-Type"), "application/json");
	EXPECT_EQ(_http.NextHeader("If-None-Match"), "\"t\"");
	_http.Answer(304, "");
	EXPECT_EQ(status, 304);

	// A refusal gives the code of the problem
	_client->SendApiCall(HttpMethod::Post, "/lobbies/l1/members", "{}", {}, [&](auto&& result) {
		if (!result.Ok())
		{
			error = result.error;
		}
	});
	EXPECT_FALSE(_http.NextHeader("If-None-Match").has_value());
	_http.Answer(403, R"({"title":"Forbidden","status":403,"code":"wrong_password"})");
	ASSERT_TRUE(error.has_value());
	EXPECT_EQ(error->kind, LobbyErrorKind::Refused);
	EXPECT_EQ(error->code, "wrong_password");
}

TEST_F(LobbyClientTest, ApiCallsNeedALobby)
{
	Make(lobby_api::ClientKind::Desktop, false);
	std::optional<LobbyErrorKind> kind;
	_client->SendApiCall(HttpMethod::Get, "/lobbies", {}, {}, [&](auto&& result) { kind = result.error.kind; });
	EXPECT_EQ(kind, LobbyErrorKind::NotConfigured);
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, EachSessionAnswerGivesTheEditorRightOfTheAccount)
{
	Make();
	// With no account logged in, the right is not known
	EXPECT_FALSE(_client->GetAccountEditor().has_value());
	_client->Login("abc", "secret", [](auto&& /*result*/) {});
	_http.Answer(201, R"({"access_token":"access1","access_token_expires":"2026-10-22T10:15:00Z",)"
	                  R"("refresh_token":"refresh1","refresh_token_expires":"2026-11-21T10:00:00Z",)"
	                  R"("account":{"id":7,"name":"abc"},"editor":true})");
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(true));

	// Staff took the right away: the next refresh of the access token gives the new value
	_now += 15min;
	_client->GetMe([](auto&& /*result*/) {});
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	_http.Answer(200, k_Rotated);
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	_http.Answer(200, R"({"id":7,"name":"abc"})");

	_client->Logout(false, [](auto&& /*result*/) {});
	_http.Answer(204, "");
	EXPECT_FALSE(_client->GetAccountEditor().has_value());
}

TEST_F(LobbyClientTest, EachSessionAnswerGivesTheChoiceOfTheAccountForTheErrorReports)
{
	Make();
	EXPECT_FALSE(_client->GetAccountErrorReports().has_value());
	_client->Login("abc", "secret", [](auto&& /*result*/) {});
	_http.Answer(201, R"({"access_token":"access1","access_token_expires":"2026-10-22T10:15:00Z",)"
	                  R"("refresh_token":"refresh1","refresh_token_expires":"2026-11-21T10:00:00Z",)"
	                  R"("account":{"id":7,"name":"abc"},"error_reports":"full"})");
	const auto full = _client->GetAccountErrorReports();
	ASSERT_TRUE(full.has_value());
	EXPECT_EQ(*full,
	          (error_reports::AccountConsent {.choice = error_reports::ReportsConsent::Full, .accountId = "7", .name = "abc"}));

	// The next answer has no choice (the notice changed, or the lobby is older): the game has no choice of the account
	_now += 15min;
	_client->GetMe([](auto&& /*result*/) {});
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	_http.Answer(200, k_Rotated);
	EXPECT_FALSE(_client->GetAccountErrorReports().has_value());
	_http.Answer(200, R"({"id":7,"name":"abc"})");

	// A text that the game does not know counts as no choice
	EXPECT_FALSE(lobby_api::ParseSession(
	                 R"({"access_token":"a","access_token_expires":"2026-10-22T10:15:00Z","account":{"id":7,"name":"abc"},)"
	                 R"("error_reports":3})")
	                 .has_value());
	_client->Logout(false, [](auto&& /*result*/) {});
	_http.Answer(204, "");
	EXPECT_FALSE(_client->GetAccountErrorReports().has_value());
}

TEST_F(LobbyClientTest, TheBoxOfTheReportsKeepsItsValueWithTheAccount)
{
	Make();
	// With no session, nothing goes
	_client->SendErrorReportsChoice(false);
	EXPECT_TRUE(_http.sent.empty());

	_client->Login("abc", "secret", [](auto&& /*result*/) {});
	_http.Answer(201, R"({"access_token":"access1","access_token_expires":"2026-10-22T10:15:00Z",)"
	                  R"("refresh_token":"refresh1","refresh_token_expires":"2026-11-21T10:00:00Z",)"
	                  R"("account":{"id":7,"name":"abc"},"error_reports":"full"})");
	_client->SendErrorReportsChoice(false);
	ASSERT_EQ(_http.sent.size(), 1u);
	EXPECT_EQ(_http.Next().method, HttpMethod::Put);
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/me/consent");
	EXPECT_EQ(_http.NextBody(), R"({"error_reports":"off"})");
	// The choice applies at once, before the answer
	EXPECT_EQ(_client->GetAccountErrorReports()->choice, error_reports::ReportsConsent::Off);
	_http.Answer(200, R"({"error_reports":"off","version":1,"chosen":"2026-11-16T10:00:00Z","notice_version":1})");
	EXPECT_EQ(_client->GetAccountErrorReports()->choice, error_reports::ReportsConsent::Off);

	// A set box never gives the choice Full: the player gives it on the site
	_client->SendErrorReportsChoice(true);
	EXPECT_EQ(_http.NextBody(), R"({"error_reports":"anonymous"})");
	EXPECT_EQ(_client->GetAccountErrorReports()->choice, error_reports::ReportsConsent::Anonymous);
}

TEST_F(LobbyClientTest, AnAnswerWithNoEditorFieldGivesNoRight)
{
	// An older lobby sends no "editor" field
	const auto session = lobby_api::ParseSession(k_Session);
	ASSERT_TRUE(session.has_value());
	EXPECT_FALSE(session->editor);
	const auto granted = lobby_api::ParseSession(
	    R"({"access_token":"a","access_token_expires":"2026-10-22T10:15:00Z","account":{"id":7,"name":"abc"},"editor":true})");
	ASSERT_TRUE(granted.has_value());
	EXPECT_TRUE(granted->editor);
	// A field of the wrong type makes the answer bad
	EXPECT_FALSE(
	    lobby_api::ParseSession(
	        R"({"access_token":"a","access_token_expires":"2026-10-22T10:15:00Z","account":{"id":7,"name":"abc"},"editor":1})")
	        .has_value());
}

TEST_F(LobbyClientTest, EachSessionAnswerGivesTheDebuggerMarkOfTheAccountApartFromTheEditorRight)
{
	Make();
	EXPECT_FALSE(_client->GetAccountDebugger().has_value());
	_client->Login("abc", "secret", [](auto&& /*result*/) {});
	_http.Answer(201, R"({"access_token":"access1","access_token_expires":"2026-10-22T10:15:00Z",)"
	                  R"("refresh_token":"refresh1","refresh_token_expires":"2026-11-21T10:00:00Z",)"
	                  R"("account":{"id":7,"name":"abc"},"debugger":true})");
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(true));
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));

	// The next refresh of the access token gives the new value. An older lobby sends no field, which gives no mark.
	_now += 15min;
	_client->GetMe([](auto&& /*result*/) {});
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	_http.Answer(200, k_Rotated);
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(false));
	_http.Answer(200, R"({"id":7,"name":"abc"})");

	_client->Logout(false, [](auto&& /*result*/) {});
	_http.Answer(204, "");
	EXPECT_FALSE(_client->GetAccountDebugger().has_value());
	EXPECT_FALSE(
	    lobby_api::ParseSession(
	        R"({"access_token":"a","access_token_expires":"2026-10-22T10:15:00Z","account":{"id":7,"name":"abc"},"debugger":1})")
	        .has_value());
}

TEST_F(LobbyClientTest, TheLoginAtTheStartUsesTheStoredTokenAndOpensNoPushChannel)
{
	_kept = "stored";
	Make();
	_client->SignInAtStart();
	EXPECT_EQ(_http.Next().url, "https://bw.example/api/v1/sessions/refresh");
	_http.Answer(200, k_Rotated);
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	EXPECT_EQ(_push->opens, 0);

	// The multiplayer screens then use the session, and the push channel opens
	std::optional<lobby_api::AccountRef> account;
	_client->ResumeSession([&](auto&& result) { account = result.value; });
	ASSERT_TRUE(account.has_value());
	EXPECT_EQ(_push->opens, 1);
}

TEST_F(LobbyClientTest, AnEventOfTheLobbyChangesTheEditorRightAtOnce)
{
	Make();
	LogIn();
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	// Staff give the right during the game: the event comes on the push channel
	_push->Deliver(R"({"seq":1,"type":"account.editor","time":"2026-10-22T10:00:01Z","data":{"editor":true}})");
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(true));
	_push->Deliver(R"({"seq":2,"type":"account.editor","time":"2026-10-22T10:00:02Z","data":{"editor":false}})");
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	// Bad data changes nothing
	_push->Deliver(R"({"seq":3,"type":"account.editor","time":"2026-10-22T10:00:03Z","data":{"editor":1}})");
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	// With the channel open, the client does not read the account again
	_now += 5min;
	_client->Update();
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, WithNoPushChannelTheClientReadsTheEditorRightAgainAtAShortInterval)
{
	_kept = "stored";
	Make();
	_client->SignInAtStart();
	_http.Answer(200, k_Rotated);
	ASSERT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	ASSERT_EQ(_push->opens, 0);
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	_client->Update();
	EXPECT_TRUE(_http.sent.empty());
	// Before the interval ends, the client sends nothing
	_now += lobby_times::k_RightCheckInterval - 1s;
	_client->Update();
	EXPECT_TRUE(_http.sent.empty());
	_now += 1s;
	_client->Update();
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/me");
	// One read waits at a time
	_client->Update();
	EXPECT_EQ(_http.sent.size(), 1u);
	_http.Answer(200, R"({"id":7,"name":"abc","editor":true})");
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(true));
	// The next read comes one interval after the answer
	_now += lobby_times::k_RightCheckInterval;
	_client->Update();
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/me");
	// An older lobby gives no right in the account: the right stays
	_http.Answer(200, R"({"id":7,"name":"abc"})");
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(true));
	// After the logout, the client reads nothing
	_client->Logout(false, [](auto&& /*result*/) {});
	_http.Answer(204, "");
	_now += lobby_times::k_RightCheckInterval * 2;
	_client->Update();
	_client->Update();
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, AnEventOfTheLobbyChangesTheDebuggerRightAtOnce)
{
	Make();
	LogIn();
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(false));
	// Staff give the mark during the game: the event comes on the push channel
	_push->Deliver(R"({"seq":1,"type":"account.debugger","time":"2026-10-22T10:00:01Z","data":{"debugger":true}})");
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(true));
	// The editor right does not change
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	_push->Deliver(R"({"seq":2,"type":"account.debugger","time":"2026-10-22T10:00:02Z","data":{"debugger":false}})");
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(false));
	// Bad data changes nothing
	_push->Deliver(R"({"seq":3,"type":"account.debugger","time":"2026-10-22T10:00:03Z","data":{"debugger":"yes"}})");
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(false));
}

TEST_F(LobbyClientTest, WithNoPushChannelTheClientReadsTheDebuggerRightAgainAtAShortInterval)
{
	_kept = "stored";
	Make();
	_client->SignInAtStart();
	_http.Answer(200, k_Rotated);
	ASSERT_EQ(_client->GetState(), LobbySessionState::LoggedIn);
	ASSERT_EQ(_push->opens, 0);
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(false));
	_client->Update();
	_now += lobby_times::k_RightCheckInterval;
	_client->Update();
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/me");
	_http.Answer(200, R"({"id":7,"name":"abc","debugger":true})");
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(true));
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
	// An older lobby gives no mark in the account: the mark stays
	_now += lobby_times::k_RightCheckInterval;
	_client->Update();
	ASSERT_EQ(_http.Next().url, "https://bw.example/api/v1/me");
	_http.Answer(200, R"({"id":7,"name":"abc"})");
	EXPECT_EQ(_client->GetAccountDebugger(), std::optional<bool>(true));
}

TEST_F(LobbyClientTest, TheLoginAtTheStartWithNoTokenSendsNothing)
{
	Make();
	_client->SignInAtStart();
	EXPECT_TRUE(_http.sent.empty());
	EXPECT_EQ(_client->GetState(), LobbySessionState::LoggedOut);
	EXPECT_FALSE(_client->GetAccountEditor().has_value());

	// With no lobby, the login at the start does nothing
	Make(lobby_api::ClientKind::Desktop, false);
	_client->SignInAtStart();
	EXPECT_TRUE(_http.sent.empty());
}

TEST_F(LobbyClientTest, TheBrowserGameLogsInAtTheStartWithTheSignInOfTheSite)
{
	Make(lobby_api::ClientKind::Browser, true, true);
	_client->SignInAtStart();
	EXPECT_TRUE(_http.sent.empty());
	ASSERT_EQ(_site->asked.size(), 1u);
	_site->Answer(200, R"({"token_type":"Bearer","access_token":"site1","access_token_expires":"2026-10-22T10:15:00Z",)"
	                   R"("account":{"id":7,"name":"abc"},"email_required":false,"editor":true})");
	EXPECT_TRUE(_client->IsSignedInFromSite());
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(true));
	EXPECT_EQ(_push->opens, 0);

	_client->SignInFromSite([](auto&& /*result*/) {});
	EXPECT_EQ(_push->opens, 1);

	// The renewal from the site gives the right again
	_now += 15min;
	_client->GetMe([](auto&& /*result*/) {});
	_site->Answer(200, k_SiteRenewed);
	EXPECT_EQ(_client->GetAccountEditor(), std::optional<bool>(false));
}
