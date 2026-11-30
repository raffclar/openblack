/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <bit>
#include <initializer_list>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include <GameSocket.h>
#include <gtest/gtest.h>

using namespace openblack::game_socket;

namespace
{

template <typename Kind>
Kind RoundTrip(const Kind& value)
{
	const auto text = ToJson(value);
	const auto parsed = Parse(text);
	EXPECT_TRUE(parsed.has_value()) << text;
	EXPECT_TRUE(parsed.has_value() && std::holds_alternative<Kind>(*parsed)) << text;
	return parsed.has_value() && std::holds_alternative<Kind>(*parsed) ? std::get<Kind>(*parsed) : Kind {};
}

} // namespace

TEST(GameSocket, EachFrameGoesToJsonAndBack)
{
	const auto join = RoundTrip(Join {.ticket = "v4.public.abc", .gamePassword = "pw", .name = {}});
	EXPECT_EQ(join.ticket, "v4.public.abc");
	EXPECT_EQ(join.gamePassword, "pw");
	EXPECT_EQ(RoundTrip(Join {.ticket = {}, .gamePassword = {}, .name = "lan"}).name, "lan");

	const auto resume = RoundTrip(Resume {.session = "secret", .turn = 4321});
	EXPECT_EQ(resume.session, "secret");
	EXPECT_EQ(resume.turn, 4321u);

	EXPECT_FALSE(RoundTrip(Ready {.ready = false}).ready);
	RoundTrip(Leave {});

	const auto god = RoundTrip(Joined {.role = Role::God, .slot = 3, .session = "s", .name = "Alice", .start = std::nullopt});
	EXPECT_EQ(god.role, Role::God);
	EXPECT_EQ(god.slot, 3);
	EXPECT_EQ(god.name, "Alice");
	const auto observer =
	    RoundTrip(Joined {.role = Role::Observer, .slot = std::nullopt, .session = "o", .name = {}, .start = std::nullopt});
	EXPECT_EQ(observer.role, Role::Observer);
	EXPECT_FALSE(observer.slot.has_value());
	EXPECT_EQ(observer.observer, 0u);
	// An observer of a server that gives numbers has its number. A god never has one.
	const auto numbered = RoundTrip(Joined {
	    .role = Role::Observer, .slot = std::nullopt, .session = "o", .name = {}, .start = std::nullopt, .observer = 127});
	EXPECT_EQ(numbered.observer, 127u);
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"observer","slot":null,"session":"x","observer":128})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x","observer":1})").has_value());

	EXPECT_EQ(RoundTrip(Refused {.reason = "full"}).reason, "full");
	const auto start =
	    RoundTrip(Start {.land = "Land1.txt", .testbed = false, .seed = 7, .turn = 0, .opening = "cow", .godsRingMap = false});
	EXPECT_EQ(start.land, "Land1.txt");
	EXPECT_EQ(start.seed, 7u);
	EXPECT_EQ(start.opening, "cow");
	// The testbed has no opening, and the frame leaves it out
	EXPECT_EQ(ToJson(Start {.land = {}, .testbed = true, .seed = 1, .turn = 0, .opening = {}, .godsRingMap = false}),
	          R"({"land":"","seed":1,"testbed":true,"turn":0,"type":"game.start"})");
	EXPECT_EQ(RoundTrip(Resumed {.turn = 12}).turn, 12u);
	const auto state = RoundTrip(PlayerState {.slot = 5, .state = PlayerState::State::Left});
	EXPECT_EQ(state.slot, 5);
	EXPECT_EQ(state.state, PlayerState::State::Left);
}

TEST(GameSocket, TheStartNamesTheGods)
{
	Start start {.land = {}, .testbed = true, .seed = 1, .turn = 0, .opening = {}, .godsRingMap = false};
	start.gods = {{.slot = 0, .name = "Ann"}, {.slot = 3, .name = "Bob"}};
	EXPECT_EQ(RoundTrip(start).gods, start.gods);
	EXPECT_EQ(ToJson(start), R"({"gods":[{"name":"Ann","slot":0},{"name":"Bob","slot":3}],"land":"","seed":1,)"
	                         R"("testbed":true,"turn":0,"type":"game.start"})");
	// A list that is not a list, or a god with no name or a slot past 255, does not read
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"gods":3})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"gods":[{"slot":1}]})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"gods":[{"slot":256,"name":"a"}]})").has_value());
}

TEST(GameSocket, AGodCanGiveItsLobbyAccount)
{
	Start start {.land = {}, .testbed = true, .seed = 1, .turn = 0, .opening = {}, .godsRingMap = false};
	start.gods = {{.slot = 0, .name = "Ann", .account = 42}, {.slot = 1, .name = "Lan"}};
	EXPECT_EQ(RoundTrip(start).gods, start.gods);
	EXPECT_EQ(ToJson(start), R"({"gods":[{"account":42,"name":"Ann","slot":0},{"name":"Lan","slot":1}],"land":"",)"
	                         R"("seed":1,"testbed":true,"turn":0,"type":"game.start"})");
	// A null account is no account, and an account that is not a whole number above -1 does not read
	const auto parsed = Parse(R"({"type":"game.start","seed":1,"gods":[{"slot":1,"name":"a","account":null}]})");
	ASSERT_TRUE(parsed.has_value());
	EXPECT_FALSE(std::get<Start>(*parsed).gods[0].account.has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"gods":[{"slot":1,"name":"a","account":"42"}]})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"gods":[{"slot":1,"name":"a","account":-1}]})").has_value());
}

TEST(GameSocket, TheEditorMarkGoesWithTheGodAndTheJoinAndIsLeftOutWhenNotSet)
{
	Start start {.land = {}, .testbed = true, .seed = 1, .turn = 0, .opening = {}, .godsRingMap = false};
	start.gods = {{.slot = 0, .name = "Ann", .editor = true}, {.slot = 1, .name = "Bob"}};
	EXPECT_EQ(RoundTrip(start).gods, start.gods);
	EXPECT_EQ(ToJson(start), R"({"gods":[{"editor":true,"name":"Ann","slot":0},{"name":"Bob","slot":1}],"land":"",)"
	                         R"("seed":1,"testbed":true,"turn":0,"type":"game.start"})");
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"gods":[{"slot":1,"name":"a","editor":1}]})").has_value());

	EXPECT_TRUE(RoundTrip(Joined {.role = Role::God, .slot = 0, .session = "s", .editor = true}).editor);
	EXPECT_FALSE(RoundTrip(Joined {.role = Role::God, .slot = 0, .session = "s"}).editor);
	const auto old = Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x"})");
	ASSERT_TRUE(old.has_value());
	EXPECT_FALSE(std::get<Joined>(*old).editor);
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x","editor":"yes"})").has_value());
	// The debugger mark goes with the join, apart from the editor mark. An older server does not send it.
	EXPECT_TRUE(RoundTrip(Joined {.role = Role::God, .slot = 0, .session = "s", .debugger = true}).debugger);
	EXPECT_FALSE(RoundTrip(Joined {.role = Role::God, .slot = 0, .session = "s", .editor = true}).debugger);
	EXPECT_EQ(ToJson(Joined {.role = Role::God, .slot = 0, .session = "s", .debugger = true}),
	          R"({"debugger":true,"role":"god","session":"s","slot":0,"type":"room.joined"})");
	EXPECT_FALSE(std::get<Joined>(*old).debugger);
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x","debugger":1})").has_value());
	// The old staff mark of an older server gives no editor
	const auto staff = Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x","staff":true})");
	ASSERT_TRUE(staff.has_value());
	EXPECT_FALSE(std::get<Joined>(*staff).editor);
}

TEST(GameSocket, TheRefusalOfCommandsGivesTheReasonAndTheCount)
{
	const EditorRight right {.editor = true};
	EXPECT_EQ(ToJson(right), R"({"editor":true,"type":"editor.right"})");
	EXPECT_EQ(std::get<EditorRight>(*Parse(ToJson(right))), right);
	EXPECT_EQ(std::get<EditorRight>(*Parse(R"({"type":"editor.right","editor":false})")), EditorRight {});
	EXPECT_FALSE(Parse(R"({"type":"editor.right"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.right","editor":1})").has_value());

	const DebuggerRight debugger {.debugger = true};
	EXPECT_EQ(ToJson(debugger), R"({"debugger":true,"type":"debugger.right"})");
	EXPECT_EQ(std::get<DebuggerRight>(*Parse(ToJson(debugger))), debugger);
	EXPECT_EQ(std::get<DebuggerRight>(*Parse(R"({"type":"debugger.right","debugger":false})")), DebuggerRight {});
	EXPECT_FALSE(Parse(R"({"type":"debugger.right"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"debugger.right","debugger":"yes"})").has_value());

	const CommandRefused refused {.reason = std::string(k_NoEditorClaim), .commands = 2};
	EXPECT_EQ(ToJson(refused), R"({"commands":2,"reason":"no_editor_claim","type":"command.refused"})");
	EXPECT_EQ(std::get<CommandRefused>(*Parse(ToJson(refused))), refused);
	// The count is optional, and the reason is not
	const auto noCount = Parse(R"({"type":"command.refused","reason":"no_editor_claim"})");
	ASSERT_TRUE(noCount.has_value());
	EXPECT_EQ(std::get<CommandRefused>(*noCount).commands, 0u);
	EXPECT_FALSE(Parse(R"({"type":"command.refused","commands":1})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"command.refused","reason":7})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"command.refused","reason":")" + std::string(65, 'x') + R"("})").has_value());
}

TEST(GameSocket, TheRequestOfTheClockGivesItsActAndTheSpeedOnlyForTheActSpeed)
{
	const EditorTime pause {.act = TimeAct::Pause};
	EXPECT_EQ(ToJson(pause), R"({"act":"pause","type":"editor.time"})");
	EXPECT_EQ(std::get<EditorTime>(*Parse(ToJson(pause))), pause);
	for (const auto act : {TimeAct::Play, TimeAct::Step})
	{
		EXPECT_EQ(std::get<EditorTime>(*Parse(ToJson(EditorTime {.act = act}))).act, act);
	}
	// The speed keeps each bit of the float
	const EditorTime speed {.act = TimeAct::Speed, .speed = 0.1f};
	EXPECT_EQ(std::bit_cast<uint32_t>(std::get<EditorTime>(*Parse(ToJson(speed))).speed), std::bit_cast<uint32_t>(0.1f));
	EXPECT_EQ(std::get<EditorTime>(*Parse(ToJson(EditorTime {.act = TimeAct::Speed, .speed = 7.25f}))).speed, 7.25f);
	// A request with no act, another act, or a speed that is not a number does not read
	EXPECT_FALSE(Parse(R"({"type":"editor.time"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.time","act":"rewind"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.time","act":"speed","speed":"fast"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.time","act":"speed","speed":0})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.time","act":"speed","speed":1e9})").has_value());
	// A speed out of the range of the editor reads: the server refuses it with its reason
	EXPECT_EQ(std::get<EditorTime>(*Parse(R"({"type":"editor.time","act":"speed","speed":20})")).speed, 20.0f);
}

TEST(GameSocket, TheTurnsAgainFrameGivesTheTurnOfTheOldLandAndTheFirstTurnOfTheNewLand)
{
	const TurnsAgain again {.after = 10, .turn = 0};
	EXPECT_EQ(ToJson(again), R"({"after":10,"turn":0,"type":"game.turns_again"})");
	EXPECT_EQ(std::get<TurnsAgain>(*Parse(ToJson(again))), again);
	// Both turns are needed
	EXPECT_FALSE(Parse(R"({"type":"game.turns_again","after":10})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.turns_again","turn":0})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.turns_again","after":-1,"turn":0})").has_value());
}

TEST(GameSocket, TheClockOfTheRoomGivesThePauseTheSpeedTheActThePlayerAndTheTurn)
{
	const GameTime time {.paused = true, .speed = 2.5f, .act = TimeAct::Pause, .by = "alice", .turn = 120};
	EXPECT_EQ(ToJson(time), R"({"act":"pause","by":"alice","paused":true,"speed":2.5,"turn":120,"type":"game.time"})");
	EXPECT_EQ(std::get<GameTime>(*Parse(ToJson(time))), time);
	const GameTime back {.paused = false, .speed = 0.1f, .act = TimeAct::Play, .by = {}, .turn = 0};
	EXPECT_EQ(std::get<GameTime>(*Parse(ToJson(back))), back);
	// The paused member is needed; the name of the player has a most length
	EXPECT_FALSE(Parse(R"({"type":"game.time","act":"play","speed":1})").has_value());
	EXPECT_FALSE(
	    Parse(R"({"type":"game.time","act":"play","paused":false,"by":")" + std::string(65, 'x') + R"("})").has_value());
	EXPECT_EQ(TimeActFrom(TimeActName(TimeAct::Speed)), TimeAct::Speed);
	EXPECT_FALSE(TimeActFrom("Pause").has_value());
}

TEST(GameSocket, TheRequestOfTheSpeedOfTheGameGivesTheTimeBetweenTwoTurns)
{
	const GamePace pace {.period = 50};
	EXPECT_EQ(ToJson(pace), R"({"period":50,"type":"game.pace"})");
	EXPECT_EQ(std::get<GamePace>(*Parse(ToJson(pace))), pace);
	EXPECT_EQ(std::get<GamePace>(*Parse(R"({"type":"game.pace","period":100000})")).period, 100'000u);
	// The time is needed, and it is a whole number from 1 to 100000
	EXPECT_FALSE(Parse(R"({"type":"game.pace"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.pace","period":0})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.pace","period":100001})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.pace","period":-5})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.pace","period":"fast"})").has_value());
}

TEST(GameSocket, TheClockOfTheRoomGivesTheTimeBetweenTwoTurnsOnlyWhenTheSpeedOfTheGameSetIt)
{
	const GameTime time {.paused = false, .speed = 0.5f, .act = TimeAct::Speed, .by = {}, .turn = 30, .period = 50};
	EXPECT_EQ(ToJson(time), R"({"act":"speed","by":"","paused":false,"period":50,"speed":0.5,"turn":30,"type":"game.time"})");
	EXPECT_EQ(std::get<GameTime>(*Parse(ToJson(time))), time);
	EXPECT_FALSE(std::get<GameTime>(*Parse(R"({"type":"game.time","act":"play","paused":false})")).period.has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.time","act":"play","paused":false,"period":0})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.time","act":"play","paused":false,"period":100001})").has_value());
}

TEST(GameSocket, TheReplyToAJoinGivesTheServersWorld)
{
	const auto joined = RoundTrip(Joined {.role = Role::God,
	                                      .slot = 0,
	                                      .session = "s",
	                                      .name = {},
	                                      .start = Start {.land = "Playgrounds/construct.txt",
	                                                      .testbed = false,
	                                                      .seed = 9,
	                                                      .turn = 0,
	                                                      .opening = "normal",
	                                                      .godsRingMap = false}});
	ASSERT_TRUE(joined.start.has_value());
	EXPECT_EQ(joined.start->land, "Playgrounds/construct.txt");
	EXPECT_EQ(joined.start->seed, 9u);
	EXPECT_EQ(joined.start->opening, "normal");
	EXPECT_FALSE(joined.start->godsRingMap);
	// The map for 32 gods goes as a member of its own, and an old reply with no start still reads
	const auto map = RoundTrip(Start {.land = {}, .testbed = false, .seed = 2, .turn = 5, .opening = {}, .godsRingMap = true});
	EXPECT_TRUE(map.godsRingMap);
	EXPECT_EQ(map.turn, 5u);
	const auto old = Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x"})");
	ASSERT_TRUE(old.has_value());
	EXPECT_FALSE(std::get<Joined>(*old).start.has_value());
	// A start that is not an object, or has no seed, does not read
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x","start":3})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","slot":1,"session":"x","start":{"land":"a"}})").has_value());
}

TEST(GameSocket, TheToolModesOfTheSoakGoInTheStartAndAreLeftOutWhenNotSet)
{
	Start tools {.land = {}, .testbed = true, .seed = 1, .turn = 0, .opening = {}, .godsRingMap = false};
	tools.allComputerGods = true;
	tools.aiSeed = 4000000000u;
	const auto read = RoundTrip(tools);
	EXPECT_TRUE(read.allComputerGods);
	ASSERT_TRUE(read.aiSeed.has_value());
	EXPECT_EQ(*read.aiSeed, 4000000000u);
	const auto plain = RoundTrip(Start {.land = "Land1.txt", .testbed = false, .seed = 1, .turn = 0, .opening = "cow"});
	EXPECT_FALSE(plain.allComputerGods);
	EXPECT_FALSE(plain.aiSeed.has_value());
	// A seed of 0 is a seed, not a missing seed
	tools.aiSeed = 0u;
	ASSERT_TRUE(RoundTrip(tools).aiSeed.has_value());
	// A seed that is not a number does not read
	EXPECT_FALSE(Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"ai_seed":"x"})").has_value());
	EXPECT_FALSE(
	    Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"all_computer_gods":3})").has_value());
}

TEST(GameSocket, TheScenarioOfTheToolsGoesInTheStartAndIsLeftOutWhenNotSet)
{
	Start tools {.land = {}, .testbed = true, .seed = 1, .turn = 0, .opening = {}, .godsRingMap = false};
	tools.scenario = "mind.computer_god_rivals";
	const auto read = RoundTrip(tools);
	ASSERT_TRUE(read.scenario.has_value());
	EXPECT_EQ(*read.scenario, "mind.computer_god_rivals");
	EXPECT_FALSE(
	    RoundTrip(Start {.land = "Land1.txt", .testbed = false, .seed = 1, .turn = 0, .opening = "cow"}).scenario.has_value());
	// A scenario that is not a word, or is empty, does not read
	EXPECT_FALSE(Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"scenario":3})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"scenario":""})").has_value());
}

TEST(GameSocket, TheTimeLimitGoesInTheStartAndIsLeftOutWhenNotSet)
{
	Start start {.land = "Land1.txt", .testbed = false, .seed = 1, .turn = 0, .opening = "cow"};
	EXPECT_FALSE(RoundTrip(start).timeLimit.has_value());
	start.timeLimit = 30;
	const auto read = RoundTrip(start);
	ASSERT_TRUE(read.timeLimit.has_value());
	EXPECT_EQ(*read.timeLimit, 30u);
	// A time limit that is not a number does not read
	EXPECT_FALSE(Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"time_limit":"30"})").has_value());
}

TEST(GameSocket, TheChecksumIntervalGoesInTheStartAndIsLeftOutWhenNotSet)
{
	Start start {.land = "Land1.txt", .testbed = false, .seed = 1, .turn = 0, .opening = "cow"};
	EXPECT_FALSE(RoundTrip(start).checksumEvery.has_value());
	start.checksumEvery = 10;
	const auto read = RoundTrip(start);
	ASSERT_TRUE(read.checksumEvery.has_value());
	EXPECT_EQ(*read.checksumEvery, 10u);
	// An interval that is not a number does not read
	EXPECT_FALSE(
	    Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"checksum_every":"10"})").has_value());
}

TEST(GameSocket, TheGameIdGoesInTheStartAndIsLeftOutWhenEmpty)
{
	Start start {.land = "Land1.txt", .testbed = false, .seed = 1, .turn = 0, .opening = "cow"};
	// A start with no id is the frame of an old server: it reads with an empty id
	EXPECT_TRUE(RoundTrip(start).gameId.empty());
	const auto old = Parse(R"({"type":"game.start","land":"Land1.txt","testbed":false,"seed":1,"turn":0})");
	ASSERT_TRUE(old.has_value());
	start.gameId = "0123abcd";
	EXPECT_EQ(RoundTrip(start).gameId, "0123abcd");
	// An id that is not a word, or is too long, does not read
	EXPECT_FALSE(Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"game_id":3})").has_value());
	start.gameId = std::string(k_MostGameIdCharacters + 1, 'a');
	EXPECT_FALSE(Parse(ToJson(start)).has_value());
}

TEST(GameSocket, TheClosedSlotsGoInTheStartAndAreLeftOutWhenNone)
{
	Start start {.land = "Online Maps/mpm_4p_1.map", .testbed = false, .seed = 1, .turn = 0, .opening = {}};
	EXPECT_EQ(ToJson(start).find("closed_slots"), std::string::npos);
	EXPECT_TRUE(RoundTrip(start).closedSlots.empty());
	start.closedSlots = {1, 3};
	EXPECT_EQ(RoundTrip(start).closedSlots, (std::vector<uint8_t> {1, 3}));
	// A slot that is not a number, or is after the last slot of a game, does not read
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"closed_slots":["1"]})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"closed_slots":[32]})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"closed_slots":[-1]})").has_value());
}

TEST(GameSocket, TheRandomAlignmentSlotsGoInTheStartAndAreLeftOutWhenNone)
{
	Start start {.land = "Online Maps/mpm_2p_1.map", .testbed = false, .seed = 1, .turn = 0, .opening = {}};
	EXPECT_EQ(ToJson(start).find("random_alignment_slots"), std::string::npos);
	EXPECT_TRUE(RoundTrip(start).randomAlignmentSlots.empty());
	start.randomAlignmentSlots = {1};
	EXPECT_EQ(RoundTrip(start).randomAlignmentSlots, (std::vector<uint8_t> {1}));
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"random_alignment_slots":["1"]})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"random_alignment_slots":[32]})").has_value());
}

TEST(GameSocket, TheConditionsGoInTheStartAndAreLeftOutWhenNone)
{
	Start start {.land = "Land1.txt", .testbed = false, .seed = 1, .turn = 0, .opening = "cow"};
	EXPECT_TRUE(RoundTrip(start).conditions.empty());
	start.conditions = {{.condition = 3, .value = 2}, {.condition = 14, .value = 100}};
	EXPECT_EQ(RoundTrip(start).conditions, start.conditions);
	// A condition past the last, a value that is not a whole number, or a list that is not a list does not read
	EXPECT_FALSE(
	    Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"conditions":[{"condition":15,"value":1}]})")
	        .has_value());
	EXPECT_FALSE(
	    Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"conditions":[{"condition":1,"value":-1}]})")
	        .has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","land":"","testbed":true,"seed":1,"turn":0,"conditions":3})").has_value());
}

TEST(GameSocket, TheJoinOfTheFrontEndReads)
{
	// The front end's join frame (lobby_api::RoomJoinFrame) has the same members
	const auto parsed = Parse(R"({"type":"room.join","ticket":"t","game_password":"p","name":"lan"})");
	ASSERT_TRUE(parsed.has_value());
	EXPECT_EQ(std::get<Join>(*parsed).ticket, "t");
	EXPECT_EQ(std::get<Join>(*parsed).name, "lan");
}

TEST(GameSocket, BadFramesDoNotRead)
{
	EXPECT_FALSE(Parse("").has_value());
	EXPECT_FALSE(Parse("[]").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.unknown"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.resume","session":"s"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.resume","session":"s","turn":-1})").has_value());
	// A god always has a slot, and an observer never has one
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","session":"s","slot":null})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"observer","session":"s","slot":1})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"king","session":"s","slot":1})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.joined","role":"god","session":"s","slot":32})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"player.state","slot":1,"state":"gone"})").has_value());
}

TEST(GameSocket, AResumeCanAskForTheWorldOfTheServer)
{
	const auto resume = RoundTrip(Resume {.session = "secret", .turn = 9, .world = true});
	EXPECT_TRUE(resume.world);
	EXPECT_FALSE(RoundTrip(Resume {.session = "secret", .turn = 9}).world);
	const auto resumed = RoundTrip(Resumed {.turn = 30, .world = true});
	EXPECT_EQ(resumed.turn, 30u);
	EXPECT_TRUE(resumed.world);
	// A resume of an older client has no world member
	EXPECT_EQ(ToJson(Resumed {.turn = 30}).find("world"), std::string::npos);
	const auto parsed = Parse(R"({"type":"room.resumed","turn":3})");
	ASSERT_TRUE(parsed.has_value());
	EXPECT_FALSE(std::get<Resumed>(*parsed).world);
}

TEST(GameSocket, TheFramesOfTheStartGoToJsonAndBack)
{
	const auto query =
	    RoundTrip(StartQuery {.land = "Playgrounds/TwoGods.txt", .testbed = false, .checksum = 0xFFFFFFFF00000001ull});
	EXPECT_EQ(query.land, "Playgrounds/TwoGods.txt");
	EXPECT_EQ(query.checksum, 0xFFFFFFFF00000001ull);
	const auto reply = RoundTrip(StartReply {.have = true, .checksum = 123});
	EXPECT_TRUE(reply.have);
	EXPECT_EQ(reply.checksum, 123u);
	RoundTrip(StartCancel {});
	RoundTrip(StartStop {});
	RoundTrip(StartTransfer {});
	const auto fromClient = RoundTrip(StartCreature {.slot = std::nullopt, .file = {0, 1, 2, 255}});
	EXPECT_FALSE(fromClient.slot.has_value());
	EXPECT_EQ(fromClient.file, (std::vector<uint8_t> {0, 1, 2, 255}));
	const auto toClient = RoundTrip(StartCreature {.slot = 31, .file = {}});
	EXPECT_EQ(toClient.slot, 31);
	EXPECT_TRUE(toClient.file.empty());
	EXPECT_EQ(toClient.alignment, 0.0f);
}

// The alignment of the start reads back as the same float, and only from -1 to 1
TEST(GameSocket, TheAlignmentOfTheStartReadsBackAsTheSameFloat)
{
	for (const float alignment : {0.7f, -0.5f, 0.002555664f, 1.0f, -1.0f, -0.0f, 1.0e-30f})
	{
		const auto creature = RoundTrip(StartCreature {.slot = 2, .file = {1}, .alignment = alignment});
		EXPECT_EQ(std::bit_cast<uint32_t>(creature.alignment), std::bit_cast<uint32_t>(alignment));
	}
	// A frame with no alignment is a god at 0
	const auto none = Parse(R"({"type":"start.creature","file":""})");
	ASSERT_TRUE(none.has_value());
	EXPECT_EQ(std::get<StartCreature>(*none).alignment, 0.0f);
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"","alignment":1.5})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"","alignment":-1.0001})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"","alignment":"0.5"})").has_value());
	EXPECT_TRUE(Parse(R"({"type":"start.creature","file":"","alignment":-1})").has_value());
}

// The symbol of the profile goes with the creature file, with the player's own picture when there is one
TEST(GameSocket, TheSymbolOfTheStartReadsBack)
{
	const std::vector<uint8_t> picture(k_SymbolPictureBytes, 0x5A);
	const auto drawn =
	    RoundTrip(StartCreature {.slot = 3, .file = {1}, .alignment = 0.0f, .symbol = {.design = 15, .picture = picture}});
	EXPECT_EQ(drawn.symbol.design, 15);
	EXPECT_EQ(drawn.symbol.picture, picture);
	const auto design = RoundTrip(StartCreature {.slot = 3, .file = {}, .alignment = 0.0f, .symbol = {.design = 0}});
	EXPECT_EQ(design.symbol.design, 0);
	EXPECT_TRUE(design.symbol.picture.empty());
	// A frame of an earlier build has no symbol
	const auto none = Parse(R"({"type":"start.creature","file":""})");
	ASSERT_TRUE(none.has_value());
	EXPECT_EQ(std::get<StartCreature>(*none).symbol, StartSymbol {});
	// A design after the last, a picture of another size, or a picture with no design does not read
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"","symbol":16})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"","symbol":2,"symbol_picture":"AAAA"})").has_value());
	auto noDesign =
	    ToJson(StartCreature {.slot = 3, .file = {}, .alignment = 0.0f, .symbol = {.design = 1, .picture = picture}});
	const auto at = noDesign.find("\"symbol\":1,");
	ASSERT_NE(at, std::string::npos);
	noDesign.erase(at, std::string_view("\"symbol\":1,").size());
	EXPECT_FALSE(Parse(noDesign).has_value());
}

TEST(GameSocket, ACreatureFileThatIsTooLargeDoesNotRead)
{
	const std::vector<uint8_t> largest(k_MostCreatureFileBytes, 7);
	EXPECT_TRUE(Parse(ToJson(StartCreature {.slot = std::nullopt, .file = largest})).has_value());
	const std::vector<uint8_t> tooLarge(k_MostCreatureFileBytes + 1, 7);
	EXPECT_FALSE(Parse(ToJson(StartCreature {.slot = std::nullopt, .file = tooLarge})).has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"!!"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.creature","file":"","slot":32})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.reply"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"start.query","land":"Land1.txt"})").has_value());
}

TEST(GameSocket, AMindFileOfTheEditorGoesToJsonAndBackUpToItsLimit)
{
	const std::vector<uint8_t> file {0, 1, 2, 250, 251, 252, 253};
	const auto back = RoundTrip(EditorMindFile {.file = file});
	EXPECT_EQ(back.file, file);
	EXPECT_EQ(ToJson(EditorMindFile {.file = {1, 2, 3}}), R"({"file":"AQID","type":"editor.mind_file"})");
	const std::vector<uint8_t> largest(k_MostEditorMindFileBytes, 7);
	EXPECT_TRUE(Parse(ToJson(EditorMindFile {.file = largest})).has_value());
	const std::vector<uint8_t> tooLarge(k_MostEditorMindFileBytes + 1, 7);
	EXPECT_FALSE(Parse(ToJson(EditorMindFile {.file = tooLarge})).has_value());
	// A frame with no file, an empty file or bytes that are not Base64 is not a mind file
	EXPECT_FALSE(Parse(R"({"type":"editor.mind_file"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.mind_file","file":""})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.mind_file","file":"!!"})").has_value());
}

TEST(GameSocket, APartOfAScriptFileOfTheEditorGoesToJsonAndBackUpToItsLimit)
{
	const EditorScriptFile part {.kind = EditorScriptFile::Kind::LandScript,
	                             .hash = 0xFEDCBA9876543210ULL,
	                             .index = 1,
	                             .count = 3,
	                             .size = 100000,
	                             .bytes = {0, 1, 2, 250, 251}};
	EXPECT_EQ(RoundTrip(part), part);
	EditorScriptFile largest = part;
	largest.bytes.assign(k_MostEditorScriptPartBytes, 7);
	EXPECT_TRUE(Parse(ToJson(largest)).has_value());
	EditorScriptFile tooLarge = part;
	tooLarge.bytes.assign(k_MostEditorScriptPartBytes + 1, 7);
	EXPECT_FALSE(Parse(ToJson(tooLarge)).has_value());
	// A part after the last part, a file that is too large, or a kind that is not a kind of the file is not a part
	EditorScriptFile after = part;
	after.index = 3;
	EXPECT_FALSE(Parse(ToJson(after)).has_value());
	EditorScriptFile huge = part;
	huge.size = static_cast<uint32_t>(k_MostEditorScriptFileBytes + 1);
	EXPECT_FALSE(Parse(ToJson(huge)).has_value());
	EXPECT_FALSE(
	    Parse(R"({"type":"editor.script_file","kind":3,"hash":1,"index":0,"count":1,"size":1,"data":"AQ"})").has_value());
	EXPECT_TRUE(
	    Parse(R"({"type":"editor.script_file","kind":2,"hash":1,"index":0,"count":1,"size":1,"data":"AQ"})").has_value());
}

// The start names the players of the gods by slot, and the server tells the clients that the turns of the game stopped
TEST(GameSocket, TheNamesOfTheGodsAndTheStopOfTheGameGoToJsonAndBack)
{
	const auto start = RoundTrip(Start {.land = "Online Maps/mpm_2p_1.map",
	                                    .testbed = false,
	                                    .seed = 3,
	                                    .turn = 0,
	                                    .opening = {},
	                                    .godsRingMap = false,
	                                    .names = {"Alice", "", "Bob"}});
	EXPECT_EQ(start.names, (std::vector<std::string> {"Alice", "", "Bob"}));
	RoundTrip(StopRequest {});
	EXPECT_EQ(RoundTrip(GameStop {.turn = 1254}).turn, 1254u);
	EXPECT_FALSE(Parse(R"({"type":"game.stop"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"names":[1]})").has_value());
}

// A line of the room's chat on the local network: a client sends only the text, the server adds the sender's name
TEST(GameSocket, TheLinesOfTheRoomsChatGoToJsonAndBack)
{
	const auto fromClient = RoundTrip(RoomChat {.from = {}, .text = "Hello, all!"});
	EXPECT_EQ(fromClient, (RoomChat {.from = {}, .text = "Hello, all!"}));
	EXPECT_EQ(ToJson(RoomChat {.from = {}, .text = "Hi"}).find("from"), std::string::npos);
	const auto fromServer = RoundTrip(RoomChat {.from = "Ian", .text = "Hi"});
	EXPECT_EQ(fromServer, (RoomChat {.from = "Ian", .text = "Hi"}));
	// A private line names its player from the client, and keeps the private and team marks from the server
	const RoomChat toOne {.from = {}, .text = "psst", .to = "Ian", .privateLine = false, .team = true};
	EXPECT_EQ(RoundTrip(toOne), toOne);
	EXPECT_EQ(ToJson(toOne), R"({"team":true,"text":"psst","to":"Ian","type":"room.chat"})");
	const RoomChat privateLine {.from = "Ian", .text = "psst", .to = {}, .privateLine = true, .team = false};
	EXPECT_EQ(RoundTrip(privateLine), privateLine);
	EXPECT_EQ(ToJson(privateLine), R"({"from":"Ian","private":true,"text":"psst","type":"room.chat"})");
	EXPECT_FALSE(Parse(R"({"type":"room.chat"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.chat","text":1})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"room.chat","text":"Hi","from":2})").has_value());
}

// The server tells the clients the name of an observer that left the game
TEST(GameSocket, TheLeaveOfAnObserverGoesToJsonAndBack)
{
	EXPECT_EQ(RoundTrip(ObserverLeft {.name = "carol"}).name, "carol");
	EXPECT_EQ(ToJson(ObserverLeft {.name = "carol"}), R"({"name":"carol","type":"observer.left"})");
	EXPECT_FALSE(Parse(R"({"type":"observer.left"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"observer.left","name":7})").has_value());
}

TEST(GameSocket, TheJoinCarriesTheBuild)
{
	const auto text = ToJson(Join {.ticket = "t", .build = "0.1.0+abc/codec34"});
	EXPECT_EQ(text, R"({"build":"0.1.0+abc/codec34","ticket":"t","type":"room.join"})");
	const auto parsed = Parse(text);
	ASSERT_TRUE(parsed.has_value());
	EXPECT_EQ(std::get<Join>(*parsed).build, "0.1.0+abc/codec34");
	// An older client sends no build
	const auto old = Parse(R"({"type":"room.join","ticket":"t"})");
	ASSERT_TRUE(old.has_value());
	EXPECT_TRUE(std::get<Join>(*old).build.empty());
}

// The join and a refusal for the protocol or the version give a build id. A frame of an older build has none, and
// still reads.
TEST(GameSocket, TheJoinAndTheRefusalCanGiveABuildId)
{
	const auto join = RoundTrip(Join {.ticket = "t", .gamePassword = {}, .name = {}, .build = "0.1.0+abc/codec34"});
	EXPECT_EQ(join.build, "0.1.0+abc/codec34");
	EXPECT_EQ(ToJson(Join {.ticket = "t", .gamePassword = {}, .name = {}}), R"({"ticket":"t","type":"room.join"})");
	ASSERT_TRUE(Parse(R"({"type":"room.join","ticket":"t"})").has_value());
	EXPECT_TRUE(std::get<Join>(*Parse(R"({"type":"room.join","ticket":"t"})")).build.empty());
	EXPECT_FALSE(Parse(R"({"type":"room.join","ticket":"t","build":7})").has_value());

	const auto refused = RoundTrip(Refused {.reason = "version", .build = "0.1.0+def/codec35"});
	EXPECT_EQ(refused.reason, "version");
	EXPECT_EQ(refused.build, "0.1.0+def/codec35");
	EXPECT_EQ(ToJson(Refused {.reason = "full"}), R"({"reason":"full","type":"room.refused"})");
	EXPECT_TRUE(RoundTrip(Refused {.reason = "full"}).build.empty());
	EXPECT_FALSE(Parse(R"({"type":"room.refused","reason":"protocol","build":[]})").has_value());
}

TEST(GameSocket, TheFramesOfTheDesyncCaptureGoToJsonAndBack)
{
	Joined joined {.role = Role::God, .slot = 1, .session = "s", .name = {}, .start = std::nullopt};
	joined.dataFiles = {"Data/info.dat", "Scripts/Online Maps/mpm_2p_1.txt"};
	joined.capture = true;
	const auto backJoined = RoundTrip(joined);
	EXPECT_EQ(backJoined.dataFiles, joined.dataFiles);
	EXPECT_TRUE(backJoined.capture);
	// An older server sends neither
	const auto old = RoundTrip(Joined {.role = Role::God, .slot = 1, .session = "s", .name = {}, .start = std::nullopt});
	EXPECT_TRUE(old.dataFiles.empty());
	EXPECT_FALSE(old.capture);

	Refused refused {.reason = "data"};
	refused.file = "Data/info.dat is not the server's";
	refused.path = "Data/info.dat";
	EXPECT_EQ(RoundTrip(refused).file, refused.file);
	EXPECT_EQ(RoundTrip(refused).path, refused.path);
	// An older server sends no path
	EXPECT_TRUE(RoundTrip(Refused {.reason = "data"}).path.empty());

	const DataPrint print {.files = {{.path = "Data/info.dat", .present = true, .size = 10, .hash = 0xfedcba9876543210ull},
	                                 {.path = "Data/x.lnd", .present = false, .size = 0, .hash = 0}},
	                       .patch = "1.20",
	                       .language = "0809"};
	EXPECT_EQ(RoundTrip(print), print);

	const SyncFacts facts {.turn = 3,
	                       .build = "b",
	                       .land = "Land1.txt",
	                       .landSha256 = "ab",
	                       .map = "",
	                       .seed = 9,
	                       .data = 0xffffffffffffffffull,
	                       .patch = "1.10",
	                       .language = ""};
	EXPECT_EQ(RoundTrip(facts), facts);

	const SyncCapture capture {.turn = 40, .parts = {"Transform", "VillagerPose"}};
	EXPECT_EQ(RoundTrip(capture), capture);

	const SyncBlocks blocks {.turn = 40,
	                         .parts = {{.part = "Transform", .entities = 300, .blocks = {1, 0xffffffffffffffffull}}}};
	EXPECT_EQ(RoundTrip(blocks), blocks);

	const SyncAsk ask {.turn = 40, .parts = {{.part = "Transform", .blocks = {1}}}};
	EXPECT_EQ(RoundTrip(ask), ask);
	EXPECT_EQ(RoundTrip(SyncAsk {.turn = 40, .parts = {}}), (SyncAsk {.turn = 40, .parts = {}}));

	const SyncEntities entities {
	    .turn = 40,
	    .parts = {
	        {.part = "Transform",
	         .entities = {{.entity = 270, .hash = 6, .kind = "Villager", .position = std::array<float, 3> {1.5F, -2.0F, 3.25F}},
	                      {.entity = 271, .hash = 7, .kind = "", .position = std::nullopt}}}}};
	EXPECT_EQ(RoundTrip(entities), entities);

	const SyncWorld world {.turn = 40, .index = 0, .count = 1, .size = 3, .bytes = {0, 1, 255}};
	EXPECT_EQ(RoundTrip(world), world);
	EXPECT_FALSE(Parse(R"({"type":"sync.world","turn":1,"index":2,"count":1,"size":3,"data":"AAH_"})").has_value());
}

TEST(GameSocket, TheEditorWorldAndScenarioFramesGoBothWays)
{
	const EditorWorld world {.index = 1, .count = 3, .size = 100'000, .bytes = {1, 2, 3, 250}};
	const auto parsedWorld = Parse(ToJson(world));
	ASSERT_TRUE(parsedWorld.has_value());
	ASSERT_TRUE(std::holds_alternative<EditorWorld>(*parsedWorld));
	EXPECT_EQ(std::get<EditorWorld>(*parsedWorld), world);
	const EditorScenario scenario {.id = "creature.walk"};
	const auto parsedScenario = Parse(ToJson(scenario));
	ASSERT_TRUE(parsedScenario.has_value());
	ASSERT_TRUE(std::holds_alternative<EditorScenario>(*parsedScenario));
	EXPECT_EQ(std::get<EditorScenario>(*parsedScenario), scenario);
	// A part after the last, a file over the limit, an empty part and an empty or long id do not read
	EXPECT_FALSE(Parse(R"({"type":"editor.world","index":3,"count":3,"size":10,"data":"AQ"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.world","index":0,"count":1,"size":99999999,"data":"AQ"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.world","index":0,"count":1,"size":10,"data":""})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.scenario","id":""})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.scenario","id":")" + std::string(200, 'a') + R"("})").has_value());
}

TEST(GameSocket, TheEditorLandFrameNamesALandOrTheTestbed)
{
	const EditorLand land {.land = "Land2.txt", .testbed = false, .godsRingMap = false};
	const auto parsedLand = Parse(ToJson(land));
	ASSERT_TRUE(parsedLand.has_value());
	ASSERT_TRUE(std::holds_alternative<EditorLand>(*parsedLand));
	EXPECT_EQ(std::get<EditorLand>(*parsedLand), land);
	const EditorLand testbed {.land = {}, .testbed = true, .godsRingMap = false};
	const auto parsedTestbed = Parse(ToJson(testbed));
	ASSERT_TRUE(parsedTestbed.has_value());
	EXPECT_EQ(std::get<EditorLand>(*parsedTestbed), testbed);
	// A frame with no land and no testbed, with both, or with a long name does not read
	EXPECT_FALSE(Parse(R"({"type":"editor.land","land":""})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.land","land":"Land1.txt","testbed":true})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.land","land":")" + std::string(300, 'a') + R"("})").has_value());
}

TEST(GameSocket, TheEditorLandFrameCanNameTheMapFor32GodsAndTheStartGivesTheFileOfTheServer)
{
	const EditorLand map {.land = {}, .testbed = false, .godsRingMap = true};
	const auto parsedMap = Parse(ToJson(map));
	ASSERT_TRUE(parsedMap.has_value());
	ASSERT_TRUE(std::holds_alternative<EditorLand>(*parsedMap));
	EXPECT_EQ(std::get<EditorLand>(*parsedMap), map);
	// The map goes with no land and no testbed
	EXPECT_FALSE(Parse(R"({"type":"editor.land","land":"Land1.txt","gods_ring_map":true})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.land","testbed":true,"gods_ring_map":true})").has_value());
	// A start of the map gives the SHA-256 of the server's file. A start of an older server has none.
	Start start {.land = "Online Maps/gods_ring.map", .seed = 7, .godsRingMap = true, .mapSha256 = std::string(64, 'f')};
	const auto parsedStart = Parse(ToJson(start));
	ASSERT_TRUE(parsedStart.has_value());
	ASSERT_TRUE(std::holds_alternative<Start>(*parsedStart));
	EXPECT_EQ(std::get<Start>(*parsedStart).mapSha256, start.mapSha256);
	EXPECT_TRUE(std::get<Start>(*parsedStart).godsRingMap);
	start.mapSha256.clear();
	const auto json = ToJson(start);
	EXPECT_EQ(json.find("map_sha256"), std::string::npos);
	EXPECT_TRUE(std::get<Start>(*Parse(json)).mapSha256.empty());
	// A SHA-256 has 64 digits
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"map_sha256":"abc"})").has_value());
}

TEST(GameSocket, TheEditorLandFrameCanAskForTheLandBeforeTheGeneratorAndTheStartGivesTheHashOfAGeneratedLand)
{
	const EditorLand generated {.land = "landgen:7;ranges=5"};
	EXPECT_EQ(std::get<EditorLand>(*Parse(ToJson(generated))), generated);
	const EditorLand before {.landBefore = true};
	const auto json = ToJson(before);
	EXPECT_NE(json.find("land_before"), std::string::npos);
	EXPECT_EQ(std::get<EditorLand>(*Parse(json)), before);
	// The land from before goes with no other land
	EXPECT_FALSE(Parse(R"({"type":"editor.land","land":"Land1.txt","land_before":true})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"editor.land","testbed":true,"land_before":true})").has_value());
	EXPECT_FALSE(NamesOneLand({.godsRingMap = true, .landBefore = true}));
	// A start of a generated land gives the hash of the land of the server. A start of another land has none.
	Start start {.land = "landgen:7", .seed = 7, .landHash = "0123456789abcdef"};
	EXPECT_EQ(std::get<Start>(*Parse(ToJson(start))).landHash, start.landHash);
	start.landHash.clear();
	EXPECT_EQ(ToJson(start).find("land_hash"), std::string::npos);
	EXPECT_TRUE(std::get<Start>(*Parse(ToJson(start))).landHash.empty());
	// A hash has 16 digits
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"land_hash":"abc"})").has_value());
	EXPECT_FALSE(Parse(R"({"type":"game.start","seed":1,"land_hash":"0123456789abcdef0"})").has_value());
}
