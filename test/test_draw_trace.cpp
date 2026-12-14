/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The draw trace is a developer tool: a build without the developer tools has nothing to test
#if defined(OPENBLACK_DEVELOPER_TOOLS)

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <memory>
#include <source_location>
#include <sstream>
#include <string>
#include <vector>

#include <gtest/gtest.h>

#include "Common/DrawTrace.h"
#include "Common/GameRandomProduction.h"

using namespace openblack;
using namespace openblack::draw_trace;

namespace
{

/// The lines that a trace wrote
std::vector<std::string> LinesOf(const std::stringstream& stream)
{
	std::vector<std::string> lines;
	std::istringstream in(stream.str());
	for (std::string line; std::getline(in, line);)
	{
		lines.push_back(line);
	}
	return lines;
}

/// A trace that writes to a string stream, and the stream to read it back
struct StringTrace
{
	std::shared_ptr<DrawTrace> trace;
	std::stringstream* stream {nullptr};
};

StringTrace MakeTrace()
{
	auto stream = std::make_unique<std::stringstream>();
	auto* raw = stream.get();
	return {.trace = std::make_shared<DrawTrace>(std::move(stream)), .stream = raw};
}

/// The file and line of a site, as the trace writes them
std::string WhereOf(const std::source_location& site)
{
	return ShortFile(site.file_name()) + ":" + std::to_string(site.line());
}

} // namespace

TEST(DrawTrace, ShortFileKeepsThePathFromTheSourceFolder)
{
	EXPECT_EQ(ShortFile("E:\\work\\openblack\\src\\Common\\GameRandom.cpp"), "src/Common/GameRandom.cpp");
	EXPECT_EQ(ShortFile("/home/a/src/x/src/ECS/Forest.cpp"), "src/ECS/Forest.cpp");
	EXPECT_EQ(ShortFile("test\\test_draw_trace.cpp"), "test/test_draw_trace.cpp");
}

TEST(DrawTrace, DrawLineHasTheTurnPhaseIndexAndPlace)
{
	const auto site = std::source_location::current();
	const auto line = DrawLine(42, Phase::Frame, 7, site);
	EXPECT_EQ(line.rfind("draw\t42\tframe\t7\t" + WhereOf(site) + "\t", 0), 0u) << line;
}

TEST(DrawTrace, TurnScopeSetsThePhaseOfTheDraws)
{
	auto [trace, stream] = MakeTrace();
	const auto site = std::source_location::current();
	trace->Draw(1, site);
	{
		const TurnScope scope(trace.get(), 5);
		EXPECT_EQ(trace->CurrentPhase(), Phase::Turn);
		trace->Draw(2, site);
	}
	EXPECT_EQ(trace->CurrentPhase(), Phase::Frame);
	trace->Draw(3, site);
	const auto lines = LinesOf(*stream);
	ASSERT_EQ(lines.size(), 3u);
	EXPECT_EQ(lines[0].rfind("draw\t0\tframe\t1\t", 0), 0u) << lines[0];
	EXPECT_EQ(lines[1].rfind("draw\t5\tturn\t2\t", 0), 0u) << lines[1];
	// A draw after the turn keeps the number of the last turn
	EXPECT_EQ(lines[2].rfind("draw\t5\tframe\t3\t", 0), 0u) << lines[2];
}

TEST(DrawTrace, TurnScopeWithNoTraceDoesNothing)
{
	const TurnScope scope(nullptr, 3);
	SUCCEED();
}

TEST(DrawTrace, GeneratorWritesEachSyncedDrawWithThePlaceOfItsCall)
{
	auto [trace, stream] = MakeTrace();
	GameRandomProduction random;
	random.SetDrawTrace(trace);
	ASSERT_EQ(random.GetDrawTrace(), trace.get());

	const auto first = std::source_location::current();
	random.GameRand(10);
	const auto second = std::source_location::current();
	random.GameFloatRand(2.0f);
	// No draw: a range of 0, a float of 0, and the local seed
	random.GameRand(0);
	random.GameFloatRand(0.0f);
	random.LocalRand(10);
	random.LocalFloatRand(1.0f);

	const auto lines = LinesOf(*stream);
	ASSERT_EQ(lines.size(), 2u);
	// Each call is on the line after its site
	const auto file = ShortFile(first.file_name());
	EXPECT_NE(lines[0].find("\t1\t" + file + ":" + std::to_string(first.line() + 1) + "\t"), std::string::npos) << lines[0];
	EXPECT_NE(lines[1].find("\t2\t" + file + ":" + std::to_string(second.line() + 1) + "\t"), std::string::npos) << lines[1];
	EXPECT_EQ(random.GetSyncedDraws(), 2u);
}

TEST(DrawTrace, ParticleDrawsShowTheCallerOfTheParticleFunction)
{
	auto [trace, stream] = MakeTrace();
	GameRandomProduction random;
	random.SetDrawTrace(trace);
	{
		const ParticleRandomStep step(random, true);
		const auto site = std::source_location::current();
		random.ParticleRand(4);
		const auto lines = LinesOf(*stream);
		ASSERT_EQ(lines.size(), 1u);
		EXPECT_NE(lines[0].find(":" + std::to_string(site.line() + 1) + "\t"), std::string::npos) << lines[0];
	}
	{
		// A local effect draws on the local seed, which the trace does not show
		const ParticleRandomStep step(random, false);
		random.ParticleRand(4);
		random.ParticleFloatRand(1.0f);
	}
	EXPECT_EQ(LinesOf(*stream).size(), 1u);
}

TEST(DrawTrace, ContextAndTaskStopsGoToTheTrace)
{
	auto [trace, stream] = MakeTrace();
	trace->SetContext([] { return std::string("script a.txt Wait at 7"); });
	{
		const TurnScope scope(trace.get(), 9);
		trace->Draw(1, std::source_location::current());
		trace->TaskStopped("4 a.txt Wait");
	}
	const auto lines = LinesOf(*stream);
	ASSERT_EQ(lines.size(), 2u);
	EXPECT_TRUE(lines[0].ends_with("\tscript a.txt Wait at 7")) << lines[0];
	EXPECT_EQ(lines[1], "stop\t9\tturn\t4 a.txt Wait");
}

TEST(DrawTrace, GeneratorWritesRestartsAndLoadedCounts)
{
	auto [trace, stream] = MakeTrace();
	GameRandomProduction random;
	random.SetDrawTrace(trace);
	random.GameRand(3);
	random.Restart();
	random.SetSyncedDraws(12);
	const auto lines = LinesOf(*stream);
	ASSERT_EQ(lines.size(), 3u);
	EXPECT_EQ(lines[1], "restart");
	EXPECT_EQ(lines[2], "set\t12");
	// The restart keeps the trace
	EXPECT_EQ(random.GetDrawTrace(), trace.get());
}

TEST(DrawTrace, NoTraceKeepsTheSameDraws)
{
	auto [trace, stream] = MakeTrace();
	GameRandomProduction traced;
	traced.SetDrawTrace(trace);
	GameRandomProduction plain;
	for (uint32_t n = 1; n < 50; ++n)
	{
		EXPECT_EQ(traced.GameRand(n), plain.GameRand(n));
		EXPECT_EQ(traced.GameFloatRand(static_cast<float>(n)), plain.GameFloatRand(static_cast<float>(n)));
	}
	EXPECT_EQ(traced.GetSeeds(), plain.GetSeeds());
	EXPECT_EQ(traced.GetSyncedDraws(), plain.GetSyncedDraws());
	traced.SetDrawTrace(nullptr);
	traced.GameRand(5);
	EXPECT_EQ(LinesOf(*stream).size(), 98u);
}

TEST(RecentDraws, KeepsTheTurnAndPhaseOfEachDraw)
{
	RecentDraws recent;
	const auto site = std::source_location::current();
	recent.Draw(1, site);
	{
		const TurnScope scope(nullptr, 4, &recent);
		recent.Draw(2, site);
	}
	recent.Draw(3, site);
	const auto draws = recent.OfTurns(0, 10);
	ASSERT_EQ(draws.size(), 3u);
	EXPECT_EQ(draws[0].turn, 0u);
	EXPECT_EQ(draws[0].phase, Phase::Frame);
	EXPECT_EQ(draws[1].turn, 4u);
	EXPECT_EQ(draws[1].phase, Phase::Turn);
	// A draw after the turn keeps the number of the last turn
	EXPECT_EQ(draws[2].turn, 4u);
	EXPECT_EQ(draws[2].phase, Phase::Frame);
	EXPECT_EQ(draws[2].index, 3u);
	EXPECT_EQ(WhereOf(draws[2].site), WhereOf(site));
}

TEST(RecentDraws, KeepsOnlyTheNewestDrawsOldestFirst)
{
	RecentDraws recent(4);
	const auto site = std::source_location::current();
	for (uint32_t turn = 1; turn <= 6; ++turn)
	{
		recent.BeginTurn(turn);
		recent.Draw(turn, site);
		recent.EndTurn();
	}
	EXPECT_EQ(recent.Size(), 4u);
	EXPECT_EQ(recent.OldestTurn(), 3u);
	const auto draws = recent.OfTurns(0, 100);
	ASSERT_EQ(draws.size(), 4u);
	for (size_t i = 0; i < draws.size(); ++i)
	{
		EXPECT_EQ(draws[i].index, 3u + i);
	}
	const auto middle = recent.OfTurns(4, 5);
	ASSERT_EQ(middle.size(), 2u);
	EXPECT_EQ(middle[0].turn, 4u);
	EXPECT_EQ(middle[1].turn, 5u);
}

TEST(RecentDraws, PartLogHasTheDrawsFromTheLastTurnThatAgreed)
{
	RecentDraws recent;
	const auto site = std::source_location::current();
	uint64_t index = 0;
	for (uint32_t turn = 1; turn <= 20; ++turn)
	{
		recent.BeginTurn(turn);
		recent.Draw(++index, site);
		recent.EndTurn();
		recent.Draw(++index, site);
	}
	// A checksum each 10 turns: turn 10 agreed, turn 20 parted
	const auto lines = PartLogLines(recent, {.partTurn = 20, .interval = 10, .who = "the client"});
	ASSERT_EQ(lines.size(), 1u + 22u);
	EXPECT_NE(lines[0].find("the client from turn 10 to the part at turn 20"), std::string::npos) << lines[0];
	const auto first = std::string(k_PartDrawTag) + " " + DrawLine(10, Phase::Turn, 19, site);
	EXPECT_EQ(lines[1], first);
	EXPECT_EQ(lines.back().rfind(std::string(k_PartDrawTag) + " draw\t20\tframe\t40\t", 0), 0u) << lines.back();
	// A checksum each turn
	EXPECT_EQ(PartLogLines(recent, {.partTurn = 20, .interval = 1, .who = "x"}).size(), 1u + 4u);
	// A part at the first turn starts at turn 0
	EXPECT_EQ(PartLogLines(recent, {.partTurn = 1, .interval = 10, .who = "x"}).size(), 1u + 2u);
}

TEST(RecentDraws, PartLogKeepsTheFirstDrawsAndTellsALostStart)
{
	RecentDraws recent(k_MostPartLogLines + 100);
	const auto site = std::source_location::current();
	recent.BeginTurn(1);
	for (uint64_t index = 1; index <= k_MostPartLogLines + 50; ++index)
	{
		recent.Draw(index, site);
	}
	recent.BeginTurn(2);
	recent.Draw(k_MostPartLogLines + 51, site);
	auto lines = PartLogLines(recent, {.partTurn = 2, .interval = 1, .who = "x"});
	ASSERT_EQ(lines.size(), 1u + k_MostPartLogLines);
	EXPECT_EQ(lines[1], std::string(k_PartDrawTag) + " " + DrawLine(1, Phase::Turn, 1, site));
	EXPECT_EQ(lines[0].find("oldest kept draw"), std::string::npos) << lines[0];

	RecentDraws small(2);
	small.BeginTurn(5);
	small.Draw(1, site);
	small.Draw(2, site);
	lines = PartLogLines(small, {.partTurn = 9, .interval = 6, .who = "x"});
	EXPECT_NE(lines[0].find("(the oldest kept draw is of turn 5)"), std::string::npos) << lines[0];
}

TEST(RecentDraws, AsksForAFewPartLogsInEachGame)
{
	RecentDraws recent;
	EXPECT_FALSE(recent.TakePartLog().has_value());
	EXPECT_TRUE(recent.AskForPartLog({.partTurn = 3, .interval = 1, .who = "a"}));
	// One request waits at a time
	EXPECT_FALSE(recent.AskForPartLog({.partTurn = 4, .interval = 1, .who = "b"}));
	const auto taken = recent.TakePartLog();
	ASSERT_TRUE(taken.has_value());
	EXPECT_EQ(taken->partTurn, 3u);
	EXPECT_EQ(taken->who, "a");
	EXPECT_FALSE(recent.TakePartLog().has_value());
	for (uint32_t i = 1; i < k_MostPartLogs; ++i)
	{
		EXPECT_TRUE(recent.AskForPartLog({.partTurn = i, .interval = 1, .who = "c"}));
		EXPECT_TRUE(recent.TakePartLog().has_value());
	}
	EXPECT_FALSE(recent.AskForPartLog({.partTurn = 9, .interval = 1, .who = "d"}));
	// A new game can log parts again, and forgets the draws of the last game
	recent.Draw(1, std::source_location::current());
	recent.Restart();
	EXPECT_EQ(recent.Size(), 0u);
	EXPECT_FALSE(recent.OldestTurn().has_value());
	EXPECT_TRUE(recent.AskForPartLog({.partTurn = 2, .interval = 1, .who = "e"}));
}

TEST(RecentDraws, GeneratorKeepsEachSyncedDrawWithNoTrace)
{
	GameRandomProduction random;
	auto* recent = random.GetRecentDraws();
	ASSERT_NE(recent, nullptr);
	random.GameRand(10);
	random.GameFloatRand(2.0f);
	// No draw: a range of 0, a float of 0, and the local seed
	random.GameRand(0);
	random.GameFloatRand(0.0f);
	random.LocalRand(10);
	EXPECT_EQ(recent->Size(), 2u);
	const auto draws = recent->OfTurns(0, 0);
	ASSERT_EQ(draws.size(), 2u);
	EXPECT_EQ(draws[1].index, 2u);
	random.Restart();
	EXPECT_EQ(recent->Size(), 0u);
}

#endif
