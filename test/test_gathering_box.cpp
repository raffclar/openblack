/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1

#include "ECS/ChatRules.h"
#include "ECS/GatheringBoxRules.h"
#include "ECS/Systems/Implementations/GatheringBoxSystem.h"
#include "Online/PingServerInterface.h"

using namespace openblack;
using namespace openblack::gathering_box;
using openblack::chat::people::List;
using openblack::chat::people::Person;

namespace
{

constexpr UserId k_Ann = 1001;
constexpr UserId k_Bob = 1002;
constexpr UserId k_Cid = 1003;
constexpr UserId k_Own = 1999;

/// What the fake ping server got, and the messages that it gives
struct ServerLog
{
	bool connected {true};
	int pings {0};
	std::vector<std::vector<UserId>> asked;
	std::vector<std::pair<UserId, std::u16string>> lines;
	std::vector<std::vector<uint8_t>> reports;
	std::vector<std::pair<std::u16string, std::u16string>> staffLines;
	std::vector<std::pair<UserId, std::u16string>> announcements;
	std::vector<online::PingServerInterface::Message> messages;
};

class FakePingServer final: public online::PingServerInterface
{
public:
	explicit FakePingServer(ServerLog& log)
	    : _log(log)
	{
	}
	[[nodiscard]] bool IsConnected() const override { return _log.connected; }
	void Ping() override { ++_log.pings; }
	void AskOnline(std::span<const UserId> friends) override { _log.asked.emplace_back(friends.begin(), friends.end()); }
	void SendLine(UserId user, std::u16string_view text) override { _log.lines.emplace_back(user, std::u16string(text)); }
	void SendStaffLine(std::u16string_view name, std::u16string_view text) override
	{
		_log.staffLines.emplace_back(std::u16string(name), std::u16string(text));
	}
	void SendAnnouncement(UserId user, std::u16string_view name) override
	{
		_log.announcements.emplace_back(user, std::u16string(name));
	}
	void SendHostReport(std::span<const uint8_t> report) override { _log.reports.emplace_back(report.begin(), report.end()); }
	[[nodiscard]] std::vector<Message> TakeMessages() override { return std::exchange(_log.messages, {}); }

private:
	ServerLog& _log;
};

Person Friend(UserId user, std::u16string name)
{
	return {.user = user, .name = std::move(name), .isFriend = true};
}

struct Fixture
{
	List people;
	ServerLog log;
	int opened {0};
	int changed {0};
	bool plain {false};
	std::optional<host_report::Facts> facts;
	std::vector<std::u16string> shown;
	std::unique_ptr<ecs::systems::GatheringBoxSystem> system;

	Fixture()
	{
		ecs::systems::GatheringBoxSystem::Services services;
		services.ownUser = []() { return std::optional<UserId>(k_Own); };
		services.ownName = []() { return std::u16string(u"Me"); };
		services.showLine = [this](std::u16string_view name, std::u16string_view text) {
			shown.push_back(chat::NamedLine(name, text));
		};
		services.plainChat = [this]() { return plain; };
		services.hostFacts = [this]() { return facts; };
		system = std::make_unique<ecs::systems::GatheringBoxSystem>(std::move(services));
		system->SetBox(
		    {.people = [this]() { return &people; }, .peopleChanged = [this]() { ++changed; }, .open = [this]() { ++opened; }});
		system->SetPingServer(std::make_unique<FakePingServer>(log));
	}
};

} // namespace

TEST(GatheringBoxRules, PingClockIsDueAtOnceAndThenEach20001Milliseconds)
{
	PingClock clock;
	EXPECT_TRUE(clock.Due(5000));
	EXPECT_FALSE(clock.Due(5000 + 20000));
	EXPECT_TRUE(clock.Due(5000 + 20001));
	EXPECT_FALSE(clock.Due(5000 + 20001 + 1));
	// The time of the computer wraps
	PingClock wrapping;
	EXPECT_TRUE(wrapping.Due(0xFFFFFF00u));
	EXPECT_FALSE(wrapping.Due(0x100u));
	EXPECT_TRUE(wrapping.Due(0xFFFFFF00u + 20001u));
}

TEST(GatheringBoxRules, QuestionNeedsTheSecretWordAndOneMoreCharacter)
{
	EXPECT_FALSE(question::Parse(u"Staff", u"!SaMuElGR", k_Ann, false).has_value());
	EXPECT_FALSE(question::Parse(u"Staff", u"!samuelgrX", k_Ann, false).has_value());
	EXPECT_FALSE(question::Parse(u"Staff", u"Hello there", k_Ann, false).has_value());
	const auto yesNo = question::Parse(u"Staff", u"!SaMuElGRDo you like it?", k_Ann, false);
	ASSERT_TRUE(yesNo.has_value());
	EXPECT_EQ(yesNo->kind, question::Kind::YesNo);
	EXPECT_EQ(yesNo->text, u"Staff Do you like it?");
	EXPECT_EQ(yesNo->sender, k_Ann);
	const auto line = question::Parse(u"Staff", u"!SaMuElGR!Your town?", k_Ann, false);
	ASSERT_TRUE(line.has_value());
	EXPECT_EQ(line->kind, question::Kind::Line);
	EXPECT_EQ(line->text, u"Staff Your town?");
	// The setting makes the questions plain lines
	EXPECT_FALSE(question::Parse(u"Staff", u"!SaMuElGRDo you like it?", k_Ann, true).has_value());
}

TEST(GatheringBoxRules, QuestionKeysAndAnswers)
{
	using question::Key;
	using question::Kind;
	using question::Push;
	EXPECT_EQ(question::PushOf(Key::Return, true), Push::FocusFirstButton);
	EXPECT_EQ(question::PushOf(Key::Return, false), Push::First);
	EXPECT_EQ(question::PushOf(Key::Escape, true), Push::No);
	EXPECT_EQ(question::AnswerOf(Kind::YesNo, Push::First, u"typed"), u"YES");
	EXPECT_EQ(question::AnswerOf(Kind::YesNo, Push::No, u"typed"), u"NO");
	// A question that asks for a line sends the line from either button, Escape too
	EXPECT_EQ(question::AnswerOf(Kind::Line, Push::No, u"typed"), u"typed");
	EXPECT_EQ(question::AnswerOf(Kind::Line, Push::First, std::u16string(150, u'a')).size(), 100u);
	EXPECT_EQ(question::FirstButtonText(Kind::YesNo), 2593u);
	EXPECT_EQ(question::FirstButtonText(Kind::Line), 2596u);
}

TEST(GatheringBoxRules, ClippedLineKeeps254Characters)
{
	const std::u16string longLine(300, u'x');
	EXPECT_EQ(ClippedLine(longLine).size(), 254u);
	EXPECT_EQ(ClippedLine(u"short"), u"short");
}

TEST(GatheringBoxRules, SeePersonUpdatesEachGroupAndAddsAnOther)
{
	List list;
	list.players.people.push_back({.slot = PlayerNames::PLAYER_TWO, .user = k_Ann, .name = u"Ann"});
	list.friends.people.push_back(Friend(k_Bob, u"Bob"));
	EXPECT_FALSE(SeePerson(list, u"Annie", k_Ann, k_Own, 500000));
	EXPECT_EQ(list.players.people[0].name, u"Annie");
	// A player is not a friend, so the player goes to the others too
	ASSERT_EQ(list.others.people.size(), 1u);
	EXPECT_EQ(list.others.people[0].user, k_Ann);

	EXPECT_FALSE(SeePerson(list, u"Bobby", k_Bob, k_Own, 500000));
	EXPECT_EQ(list.friends.people[0].name, u"Bobby");
	EXPECT_TRUE(list.friends.people[0].online);
	EXPECT_EQ(list.friends.people[0].lastSeen, 500000u);
	EXPECT_EQ(list.others.people.size(), 1u);

	EXPECT_FALSE(SeePerson(list, u"Ann2", k_Ann, k_Own, 500000));
	EXPECT_EQ(list.others.people[0].name, u"Ann2");
	EXPECT_EQ(list.others.people.size(), 1u);

	// The own number does not go to the others
	EXPECT_FALSE(SeePerson(list, u"Me", k_Own, k_Own, 500000));
	EXPECT_EQ(list.others.people.size(), 1u);

	// A long name keeps 47 characters
	SeePerson(list, std::u16string(60, u'n'), k_Cid, k_Own, 500000);
	EXPECT_EQ(list.others.people[0].name.size(), 47u);
}

TEST(GatheringBoxRules, AdminExpandsTheOthersInTheStaffColour)
{
	List list;
	list.others.expanded = false;
	EXPECT_TRUE(SeePerson(list, u"Admin", k_AdminUser, k_Own, 500000));
	EXPECT_TRUE(list.others.expanded);
	ASSERT_EQ(list.others.people.size(), 1u);
	EXPECT_EQ(list.others.people[0].colour, chat::people::k_StaffColour);
	// An announcement comes as staff names, each at the top of the others
	SeePerson(list, u"Line one", 10000000, k_Own, 500000);
	SeePerson(list, u"Line two", 10000001, k_Own, 500000);
	EXPECT_EQ(list.others.people[0].name, u"Line two");
	EXPECT_EQ(list.others.people[1].colour, chat::people::k_StaffColour);
}

TEST(GatheringBoxRules, ShowsLineOnlyFromAGroupWithItsMessagesOn)
{
	List list;
	list.friends.people.push_back(Friend(k_Bob, u"Bob"));
	EXPECT_TRUE(ShowsLine(list, k_Bob));
	EXPECT_FALSE(ShowsLine(list, k_Cid));
	list.friends.messagesOn = false;
	EXPECT_FALSE(ShowsLine(list, k_Bob));
}

TEST(GatheringBoxRules, PickedFriendsAndOthersNeedAPick)
{
	List list;
	list.players.people.push_back({.slot = PlayerNames::PLAYER_TWO, .user = k_Ann, .name = u"Ann"});
	list.friends.people.push_back(Friend(k_Bob, u"Bob"));
	list.others.people.push_back({.user = k_Cid, .name = u"Cid"});
	EXPECT_TRUE(PickedFriendsAndOthers(list).empty());
	list.players.people[0].selected = true;
	EXPECT_TRUE(PickedFriendsAndOthers(list).empty());
	list.others.people[0].selected = true;
	list.friends.people[0].selected = true;
	EXPECT_EQ(PickedFriendsAndOthers(list), (std::vector<UserId> {k_Bob, k_Cid}));
}

TEST(GatheringBoxRules, HostReportWritesOverTheDecidedMark)
{
	host_report::Facts facts;
	facts.decided = true;
	facts.turn = 1;
	host_report::Condition condition {.aim = 7};
	condition.players[0] = {.current = 3, .met = false};
	condition.players[1] = {.current = 9, .met = true};
	facts.conditions[2] = condition;
	const auto bytes = host_report::Encode(facts);
	ASSERT_EQ(bytes.size(), 64u + 4u + 4u + 4u + 16u);
	// The mark is 1 on the first turn, not 2 for the decided game
	EXPECT_EQ(bytes[64], 1);
	EXPECT_EQ(bytes[68], 1u << 2);
	EXPECT_EQ(bytes[72], 7);
	EXPECT_EQ(bytes[76], 3);
	EXPECT_EQ(bytes[80], 7);
	EXPECT_EQ(bytes[84], 0);
}

TEST(GatheringBoxRules, HostReportMarkIsOneOnTheFirstTurnOnly)
{
	for (const auto [turn, mark] : {std::pair {0u, 0}, std::pair {1u, 1}, std::pair {2u, 0}, std::pair {601u, 0}})
	{
		host_report::Facts facts;
		facts.turn = turn;
		facts.decided = true;
		const auto bytes = host_report::Encode(facts);
		ASSERT_EQ(bytes.size(), 72u);
		EXPECT_EQ(bytes[64], mark) << turn;
		EXPECT_EQ(bytes[68], 0) << turn;
	}
}

TEST(GatheringBoxRules, HostReportStartsWithTheMembersOfTheFirstTwoTeams)
{
	host_report::Facts facts;
	facts.teams[0][0] = {.number = 0xE1234567, .clan = 9};
	facts.teams[0][3] = {.number = 5, .clan = 0};
	facts.teams[1][1] = {.number = 0x1FFFFFFF, .clan = 0x01020304};
	// The third and the fourth team are not in the report
	facts.teams[2][0] = {.number = 77, .clan = 1};
	facts.teams[3][0] = {.number = 88, .clan = 2};
	const auto bytes = host_report::Encode(facts);
	ASSERT_EQ(bytes.size(), 72u);
	const auto number = [&bytes](size_t at) {
		return static_cast<uint32_t>(bytes[at]) | static_cast<uint32_t>(bytes[at + 1]) << 8 |
		       static_cast<uint32_t>(bytes[at + 2]) << 16 | static_cast<uint32_t>(bytes[at + 3]) << 24;
	};
	// The number keeps its low 29 bits
	EXPECT_EQ(number(0), 0x01234567u);
	EXPECT_EQ(number(4), 9u);
	EXPECT_EQ(number(8), 0u);
	EXPECT_EQ(number(24), 5u);
	EXPECT_EQ(number(32), 0u);
	EXPECT_EQ(number(40), 0x1FFFFFFFu);
	EXPECT_EQ(number(44), 0x01020304u);
	for (size_t at = 48; at < 64; at += 4)
	{
		EXPECT_EQ(number(at), 0u) << at;
	}
}

TEST(GatheringBoxSystem, NothingWithNoPingServer)
{
	const Fixture fixture;
	fixture.system->SetPingServer(nullptr);
	fixture.system->Update(1000);
	EXPECT_FALSE(fixture.system->HasPingServer());
	EXPECT_EQ(fixture.changed, 0);
}

TEST(GatheringBoxSystem, PingsAndAsksForTheFriends)
{
	Fixture fixture;
	fixture.system->Update(1000);
	EXPECT_EQ(fixture.log.pings, 1);
	EXPECT_TRUE(fixture.log.asked.empty());
	fixture.people.friends.people.push_back(Friend(k_Bob, u"Bob"));
	fixture.system->Update(1000 + 20000);
	EXPECT_EQ(fixture.log.pings, 1);
	fixture.system->Update(1000 + 20001);
	EXPECT_EQ(fixture.log.pings, 2);
	ASSERT_EQ(fixture.log.asked.size(), 1u);
	EXPECT_EQ(fixture.log.asked[0], std::vector<UserId> {k_Bob});
}

TEST(GatheringBoxSystem, NoConnectionStillAgesTheOnlineMarks)
{
	Fixture fixture;
	fixture.log.connected = false;
	auto bob = Friend(k_Bob, u"Bob");
	bob.online = true;
	bob.lastSeen = 0;
	fixture.people.friends.people.push_back(bob);
	fixture.system->Update(1000);
	EXPECT_EQ(fixture.log.pings, 0);
	// The online clock starts at 450000, so a friend seen at 0 is not online
	EXPECT_FALSE(fixture.people.friends.people[0].online);
}

TEST(GatheringBoxSystem, OnlineAnswerMarksTheFriends)
{
	Fixture fixture;
	fixture.people.friends.people.push_back(Friend(k_Bob, u"Bob"));
	fixture.log.messages.emplace_back(online::PingServerInterface::Online {.users = {k_Bob}});
	fixture.system->Update(1000);
	EXPECT_TRUE(fixture.people.friends.people[0].online);
	// After 450 seconds with no news, the friend is no longer online
	fixture.system->Update(1000 + 450000);
	EXPECT_FALSE(fixture.people.friends.people[0].online);
}

TEST(GatheringBoxSystem, TheTalkKeyGoesToTheBoxHook)
{
	const Fixture fixture;
	// The box with no Talk hook does nothing
	fixture.system->Talk();
	EXPECT_EQ(fixture.opened, 0);
	int talked = 0;
	fixture.system->SetBox({.talk = [&talked]() { ++talked; }});
	fixture.system->Talk();
	EXPECT_EQ(talked, 1);
	EXPECT_EQ(fixture.opened, 0);
	// The box that the game has with no interface is empty
	fixture.system->SetBox({});
	fixture.system->Talk();
	EXPECT_EQ(talked, 1);
}

TEST(GatheringBoxSystem, LineShowsAndTheAdminOpensTheBox)
{
	Fixture fixture;
	fixture.log.messages.emplace_back(online::PingServerInterface::Line {.user = k_Cid, .name = u"Cid", .text = u"Hi"});
	fixture.log.messages.emplace_back(
	    online::PingServerInterface::Line {.user = k_AdminUser, .name = u"Admin", .text = u"Server news"});
	fixture.system->Update(1000);
	EXPECT_EQ(fixture.shown, (std::vector<std::u16string> {u"Cid: Hi", u"Admin: Server news"}));
	EXPECT_EQ(fixture.opened, 1);
	EXPECT_EQ(fixture.people.others.people.size(), 2u);
	// A line from a group with its messages off does not show
	fixture.people.others.messagesOn = false;
	fixture.log.messages.emplace_back(online::PingServerInterface::Line {.user = k_Cid, .name = u"Cid", .text = u"Again"});
	fixture.system->Update(1001);
	EXPECT_EQ(fixture.shown.size(), 2u);
}

TEST(GatheringBoxSystem, HereAddsWithNoLine)
{
	Fixture fixture;
	fixture.log.messages.emplace_back(online::PingServerInterface::Here {.user = k_Cid, .name = u"Cid"});
	fixture.system->Update(1000);
	EXPECT_TRUE(fixture.shown.empty());
	ASSERT_EQ(fixture.people.others.people.size(), 1u);
	EXPECT_EQ(fixture.people.others.people[0].name, u"Cid");
}

TEST(GatheringBoxSystem, QuestionGoesToTheBoxAndTheAnswerBack)
{
	Fixture fixture;
	fixture.log.messages.emplace_back(
	    online::PingServerInterface::Line {.user = k_AdminUser, .name = u"Admin", .text = u"!SaMuElGRHappy?"});
	fixture.system->Update(1000);
	// A question is not a line: it does not show, and the sender does not go to the others
	EXPECT_TRUE(fixture.shown.empty());
	EXPECT_TRUE(fixture.people.others.people.empty());
	const auto asked = fixture.system->TakeQuestion();
	ASSERT_TRUE(asked.has_value());
	EXPECT_EQ(asked->text, u"Admin Happy?");
	EXPECT_FALSE(fixture.system->TakeQuestion().has_value());
	fixture.system->Answer(*asked, question::AnswerOf(asked->kind, question::Push::First, {}));
	ASSERT_EQ(fixture.log.lines.size(), 1u);
	EXPECT_EQ(fixture.log.lines[0], std::make_pair(k_AdminUser, std::u16string(u"YES")));

	// With the setting, the question is a plain line
	fixture.plain = true;
	fixture.log.messages.emplace_back(
	    online::PingServerInterface::Line {.user = k_AdminUser, .name = u"Admin", .text = u"!SaMuElGRHappy?"});
	fixture.system->Update(1001);
	EXPECT_EQ(fixture.shown, std::vector<std::u16string> {u"Admin: !SaMuElGRHappy?"});
}

TEST(GatheringBoxSystem, LinesGoToThePickedFriendsAndOthers)
{
	Fixture fixture;
	fixture.people.friends.people.push_back(Friend(k_Bob, u"Bob"));
	fixture.people.others.people.push_back({.user = k_Cid, .name = u"Cid"});
	fixture.system->SendToPicked(u"Hello");
	EXPECT_TRUE(fixture.log.lines.empty());
	fixture.people.others.people[0].selected = true;
	fixture.system->SendToPicked(u"Hello");
	ASSERT_EQ(fixture.log.lines.size(), 1u);
	EXPECT_EQ(fixture.log.lines[0], std::make_pair(k_Cid, std::u16string(u"Hello")));
}

TEST(GatheringBoxSystem, HostReportGoesWithEachPing)
{
	Fixture fixture;
	fixture.system->Update(1000);
	EXPECT_TRUE(fixture.log.reports.empty());
	fixture.facts = host_report::Facts {};
	fixture.system->Update(1000 + 20001);
	ASSERT_EQ(fixture.log.reports.size(), 1u);
	EXPECT_EQ(fixture.log.reports[0].size(), 72u);
	fixture.system->SendHostReport();
	EXPECT_EQ(fixture.log.reports.size(), 2u);
}

TEST(GatheringBoxSystem, TheBoxGetsTheKeptFriendsAndTheProfileKeepsTheChanges)
{
	using chat::people::FriendRecord;
	const std::vector<FriendRecord> kept {{.user = k_Ann, .name = u"Ann"}};
	std::vector<std::vector<FriendRecord>> written;
	ecs::systems::GatheringBoxSystem::Services services;
	// NOLINTNEXTLINE(performance-no-automatic-move): the lambda must copy the value on each call
	services.readFriends = [&kept]() { return kept; };
	services.writeFriends = [&written](std::span<const FriendRecord> friends) {
		written.emplace_back(friends.begin(), friends.end());
	};
	ecs::systems::GatheringBoxSystem system(std::move(services));
	std::vector<FriendRecord> loaded;
	std::optional<std::vector<FriendRecord>> changed;
	system.SetBox(
	    {.takeChangedFriends = [&changed]() { return std::exchange(changed, std::nullopt); },
	     .setFriends = [&loaded](std::span<const FriendRecord> friends) { loaded.assign(friends.begin(), friends.end()); }});
	EXPECT_EQ(loaded, kept);

	// The profile keeps the friends only after a change of the player
	system.Update(1000);
	EXPECT_TRUE(written.empty());
	changed = std::vector<FriendRecord> {{.user = k_Bob, .name = u"Bob"}, {.user = k_Ann, .name = u"Ann"}};
	system.Update(1001);
	ASSERT_EQ(written.size(), 1u);
	EXPECT_EQ(written[0], (std::vector<FriendRecord> {{.user = k_Bob, .name = u"Bob"}, {.user = k_Ann, .name = u"Ann"}}));
	system.Update(1002);
	EXPECT_EQ(written.size(), 1u);
}

TEST(GatheringBoxSystem, TheNamesOfTheFriendsAndOfThePingServerGoToTheService)
{
	using chat::people::FriendRecord;
	std::vector<std::u16string> hidden;
	ServerLog log;
	List people;
	ecs::systems::GatheringBoxSystem::Services services;
	services.ownUser = []() { return std::optional<UserId>(k_Own); };
	services.readFriends = []() { return std::vector<FriendRecord> {{.user = k_Ann, .name = u"Ann"}}; };
	services.writeFriends = [](std::span<const FriendRecord> /*friends*/) {};
	services.hideName = [&hidden](std::u16string_view name) { hidden.emplace_back(name); };
	ecs::systems::GatheringBoxSystem system(std::move(services));
	std::optional<std::vector<FriendRecord>> changed;
	system.SetBox({.people = [&people]() { return &people; },
	               .takeChangedFriends = [&changed]() { return std::exchange(changed, std::nullopt); },
	               .setFriends = [](std::span<const FriendRecord> /*friends*/) {}});
	system.SetPingServer(std::make_unique<FakePingServer>(log));

	// The kept friends go to the service before the box shows them
	EXPECT_EQ(hidden, std::vector<std::u16string> {u"Ann"});

	// A friend that the player adds, a person that is here, and the sender of a line go to the service
	changed = std::vector<FriendRecord> {{.user = k_Bob, .name = u"Bob"}};
	log.messages.emplace_back(online::PingServerInterface::Here {.user = k_Cid, .name = u"Cid"});
	log.messages.emplace_back(online::PingServerInterface::Line {.user = k_Ann, .name = u"Dee", .text = u"Hello"});
	system.Update(1000);
	EXPECT_EQ(hidden, (std::vector<std::u16string> {u"Ann", u"Bob", u"Cid", u"Dee"}));
}

TEST(GatheringBoxSystem, TheFriendButtonNeedsAConnectionAndNumberedPlayers)
{
	Fixture fixture;
	std::vector<bool> calls;
	fixture.system->SetBox(
	    {.people = [&fixture]() { return &fixture.people; }, .setFriendsOn = [&calls](bool on) { calls.push_back(on); }});
	fixture.people.players.people.push_back({.user = k_Ann, .name = u"Ann"});

	// The button comes on with the connection, and the hook runs only on a change
	fixture.system->Update(1000);
	fixture.system->Update(1001);
	EXPECT_EQ(calls, std::vector<bool> {true});

	// A player with no lasting number turns the button off
	fixture.people.players.people.push_back({.user = std::nullopt, .name = u"Lan"});
	fixture.system->Update(1002);
	EXPECT_EQ(calls, (std::vector<bool> {true, false}));
	fixture.people.players.people.pop_back();
	fixture.system->Update(1003);
	EXPECT_EQ(calls, (std::vector<bool> {true, false, true}));

	// The loss of the connection turns it off
	fixture.log.connected = false;
	fixture.system->Update(1004);
	EXPECT_EQ(calls, (std::vector<bool> {true, false, true, false}));
}

TEST(GatheringBoxSystem, WithNoPingServerTheSystemNeverTouchesTheFriendButton)
{
	Fixture fixture;
	fixture.system->SetPingServer(nullptr);
	std::vector<bool> calls;
	fixture.system->SetBox(
	    {.people = [&fixture]() { return &fixture.people; }, .setFriendsOn = [&calls](bool on) { calls.push_back(on); }});
	fixture.system->Update(1000);
	EXPECT_TRUE(calls.empty());
}

TEST(GatheringBoxRules, OnlyTheSettingFiveMakesTheQuestionsPlainLines)
{
	EXPECT_FALSE(question::IsPlainChat(std::nullopt));
	EXPECT_FALSE(question::IsPlainChat(0));
	EXPECT_FALSE(question::IsPlainChat(4));
	EXPECT_TRUE(question::IsPlainChat(5));
	EXPECT_FALSE(question::IsPlainChat(6));
}

TEST(GatheringBoxRules, StaffCodeNeedsTheWholeCodeAtTheStart)
{
	EXPECT_FALSE(staff_code::Parse(u"").has_value());
	EXPECT_FALSE(staff_code::Parse(u"!SGR hello").has_value());
	EXPECT_FALSE(staff_code::Parse(u" !SGRBhello").has_value());
	EXPECT_FALSE(staff_code::Parse(u"!sgrbhello").has_value());
	EXPECT_EQ(staff_code::Parse(u"!SGRB"), (staff_code::Send {}));
	EXPECT_EQ(staff_code::Parse(u"!SGRBHello all"), (staff_code::Send {.text = u"Hello all"}));
}

TEST(GatheringBoxRules, StaffCodeReadsTheAnnounceMarkAndTheName)
{
	EXPECT_EQ(staff_code::Parse(u"!SGRBOHello"), (staff_code::Send {.announce = true, .text = u"Hello"}));
	EXPECT_EQ(staff_code::Parse(u"!SGRBNBoss#Hello"), (staff_code::Send {.name = u"Boss", .text = u"Hello"}));
	EXPECT_EQ(staff_code::Parse(u"!SGRBONBoss#Hello"),
	          (staff_code::Send {.announce = true, .name = u"Boss", .text = u"Hello"}));
	// The name mark before the announce mark makes the 'O' a part of the name
	EXPECT_EQ(staff_code::Parse(u"!SGRBNO#Hello"), (staff_code::Send {.name = u"O", .text = u"Hello"}));
	// An empty name
	EXPECT_EQ(staff_code::Parse(u"!SGRBN#Hello"), (staff_code::Send {.name = u"", .text = u"Hello"}));
}

TEST(GatheringBoxRules, StaffCodeNameKeeps19CharactersAndSkipsTheNextCharacter)
{
	// 19 characters and the end mark
	EXPECT_EQ(staff_code::Parse(u"!SGRBNabcdefghijklmnopqrs#Hello"),
	          (staff_code::Send {.name = u"abcdefghijklmnopqrs", .text = u"Hello"}));
	// 20 characters: the name keeps 19, the 20th is skipped, and the end mark is the first character of the words
	EXPECT_EQ(staff_code::Parse(u"!SGRBNabcdefghijklmnopqrst#Hello"),
	          (staff_code::Send {.name = u"abcdefghijklmnopqrs", .text = u"#Hello"}));
	// A name with no end mark goes to the end of the line and gives no words
	EXPECT_EQ(staff_code::Parse(u"!SGRBNBoss"), (staff_code::Send {.name = u"Boss"}));
	EXPECT_EQ(staff_code::Parse(u"!SGRBN"), (staff_code::Send {.name = u""}));
}

TEST(GatheringBoxRules, AnnouncementLinesCloseAtSpacesAnd14Characters)
{
	using Lines = std::vector<std::u16string>;
	EXPECT_EQ(staff_code::AnnouncementLines(u""), (Lines {u""}));
	EXPECT_EQ(staff_code::AnnouncementLines(u"hi"), (Lines {u"hi"}));
	EXPECT_EQ(staff_code::AnnouncementLines(u"New maps"), (Lines {u"New ", u"maps"}));
	// A space at the end gives an empty last line
	EXPECT_EQ(staff_code::AnnouncementLines(u"hi "), (Lines {u"hi ", u""}));
	// The 14th character closes a line, and a space after it makes a line of its own
	EXPECT_EQ(staff_code::AnnouncementLines(u"abcdefghijklmnop"), (Lines {u"abcdefghijklmn", u"op"}));
	EXPECT_EQ(staff_code::AnnouncementLines(u"abcdefghijklmn x"), (Lines {u"abcdefghijklmn", u" ", u"x"}));
	EXPECT_EQ(staff_code::AnnouncerOf(0), k_AdminUser);
	EXPECT_EQ(staff_code::AnnouncerOf(14), k_AdminUser + 14);
}

TEST(GatheringBoxRules, AnnouncementsKeep15Lines)
{
	std::u16string words;
	for (int word = 0; word < 20; ++word)
	{
		words += u"w ";
	}
	const auto lines = staff_code::AnnouncementLines(words);
	ASSERT_EQ(lines.size(), staff_code::k_MostAnnouncements);
	EXPECT_EQ(lines.front(), u"w ");
	EXPECT_EQ(lines.back(), u"w ");
}

TEST(GatheringBoxSystem, AStaffLineGoesToTheServerWithTheNameOfTheCodeOrOfThePlayer)
{
	const Fixture fixture;
	fixture.system->SendStaffCode(u"Hello");
	fixture.system->SendStaffCode(u"!SGRBHello all");
	fixture.system->SendStaffCode(u"!SGRBNBoss#Listen");
	using Lines = std::vector<std::pair<std::u16string, std::u16string>>;
	EXPECT_EQ(fixture.log.staffLines, (Lines {{u"Me", u"Hello all"}, {u"Boss", u"Listen"}}));
	EXPECT_TRUE(fixture.log.lines.empty());
	EXPECT_TRUE(fixture.log.announcements.empty());
}

TEST(GatheringBoxSystem, AnnouncementsGoLastLineFirstFromTheStaffNumbers)
{
	const Fixture fixture;
	fixture.system->SendStaffCode(u"!SGRBONBoss#New maps");
	using Lines = std::vector<std::pair<UserId, std::u16string>>;
	EXPECT_EQ(fixture.log.announcements, (Lines {{k_AdminUser + 1, u"maps"}, {k_AdminUser, u"New "}}));
	EXPECT_TRUE(fixture.log.staffLines.empty());
}

TEST(GatheringBoxSystem, TheStaffCodeSendsNothingWithNoConnection)
{
	Fixture fixture;
	fixture.log.connected = false;
	fixture.system->SendStaffCode(u"!SGRBHello");
	fixture.system->SendStaffCode(u"!SGRBOHello");
	EXPECT_TRUE(fixture.log.staffLines.empty());
	EXPECT_TRUE(fixture.log.announcements.empty());
}
