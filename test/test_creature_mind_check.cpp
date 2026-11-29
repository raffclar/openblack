/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>
#include <string>
#include <vector>

#include <MindCheck.h>
#include <MindFile.h>
#include <gtest/gtest.h>

using namespace openblack::creaturemind;

namespace
{
/// A small mind of the current version with 40 desires, two trees and a tattoo
MindFileData CheckSampleMind()
{
	MindFileData mind;
	mind.version = k_CurrentVersion;
	mind.speciesRow = 4;
	mind.savedAs = {'a', 0};
	mind.profile = {'P', 0, 0, 0};
	mind.name = u"Kaz";
	mind.counters = {1, 2, 3, 4, 5, 6, 7};
	mind.desires.resize(40);
	mind.treeDesireCount = 1;
	mind.trees = {
	    {.type = 0,
	     .desire = 2,
	     .desireAgain = 2,
	     .episodes = {{.kind = 0, .desire = 2, .action = 1, .belief = {.type = 6, .attributes = {1, 2}}, .feedback = 0.5f},
	                  {.kind = 0, .desire = 2, .action = 1, .belief = {.type = 6}, .feedback = -0.5f}}},
	    {.type = 1, .desire = 2, .desireAgain = 2},
	};
	mind.opinions = std::vector<float> {0.0f, 0.25f, -1.0f};
	mind.desireMemories.resize(40);
	mind.actionsSeen = {{.count = 3, .turn = 10}};
	mind.miraclesSeen = {{.count = 1, .turn = 20}, {.count = 2, .turn = 30}};
	mind.playerDesires = std::vector<float>(40, 0.5f);
	mind.townDesires = std::vector<float>(17, 0.25f);
	mind.known = {std::vector<MindKnownAction> {{.id = 0}, {.id = 3}}, std::vector<MindKnownAction> {{.id = 1}}};
	mind.unknown1 = 1;
	mind.alignment = -0.2f;
	mind.developmentPhase = 13;
	mind.physique = {.age = 40, .scratch = 0.1f, .unknown3 = 4, .size = 1.5f};
	mind.database = std::vector<MindDatabaseEntry> {};
	mind.unknown2 = 8;
	mind.leashWords = std::array<uint32_t, 4> {1, 2, 3, 4};
	mind.tattooHeader = std::array<uint32_t, 8> {};
	mind.tattoo = std::vector<uint8_t> {9, 8, 7};
	mind.learningCounts = std::vector<MindLearningCount>(45, {.a = 1, .b = 2, .c = 3});
	mind.fightHealth = 1.0f;
	mind.unknown4 = 0.5f;
	mind.unknown5 = std::array<int32_t, 2> {0, 0};
	return mind;
}
} // namespace

TEST(CreatureMindCheck, AcceptsAFileThatWritesBackTheSame)
{
	const auto bytes = Write(CheckSampleMind());
	const auto verdict = CheckMind(bytes);
	EXPECT_EQ(verdict.result, CheckResult::Accepted);
	EXPECT_EQ(verdict.read, MindResult::Success);
	EXPECT_EQ(verdict.bytes, bytes.size());
	ASSERT_TRUE(verdict.mind.has_value());
	EXPECT_EQ(verdict.mind->name, u"Kaz");
}

TEST(CreatureMindCheck, RefusesACutFile)
{
	auto bytes = Write(CheckSampleMind());
	bytes.resize(bytes.size() / 2);
	const auto verdict = CheckMind(bytes);
	EXPECT_EQ(verdict.result, CheckResult::Refused);
	EXPECT_EQ(verdict.read, MindResult::ErrTruncated);
	EXPECT_FALSE(verdict.mind.has_value());
}

TEST(CreatureMindCheck, RefusesAFileAboveTheLimitBeforeItReadsIt)
{
	const std::vector<uint8_t> bytes(k_MaxCheckBytes + 1, 0);
	const auto verdict = CheckMind(bytes);
	EXPECT_EQ(verdict.result, CheckResult::TooLarge);
	EXPECT_FALSE(verdict.read.has_value());
}

TEST(CreatureMindCheck, RefusesASpeciesRowThatTheGameDoesNotHave)
{
	auto mind = CheckSampleMind();
	mind.speciesRow = k_SpeciesRows;
	const auto verdict = CheckMind(Write(mind));
	EXPECT_EQ(verdict.result, CheckResult::Refused);
	EXPECT_EQ(verdict.read, MindResult::ErrNotAMindFile);
}

TEST(CreatureMindCheck, TheJsonOfAnAcceptedFileGivesTheShapeOfEachSection)
{
	const auto json = VerdictToJson(CheckMind(Write(CheckSampleMind())), true);
	const auto bytes = Write(CheckSampleMind()).size();
	const std::string expected = R"({"format":1,"sandboxed":true,"bytes":)" + std::to_string(bytes) +
	                             R"(,"result":"accepted","read":"success","version":33,"species_row":4,)"
	                             R"("name":[75,97,122],"counters":[1,2,3,4,5,6,7],"desires":40,"tree_desires":1,)"
	                             R"("trees":[2,0],"opinions":3,"actions_seen":1,"miracles_seen":2,"known":[2,1],)"
	                             R"("development_phase":13,"tunes":0,"tattoo":3,"trailing_bytes":0})"
	                             "\n";
	EXPECT_EQ(json, expected);
}

TEST(CreatureMindCheck, TheJsonOfARefusedFileHasNoShape)
{
	const std::vector<uint8_t> bytes = {33, 0, 0, 0};
	const auto json = VerdictToJson(CheckMind(bytes), false);
	EXPECT_EQ(json, R"({"format":1,"sandboxed":false,"bytes":4,"result":"refused","read":"truncated"})"
	                "\n");
}

TEST(CreatureMindCheck, TheJsonOfAFileAboveTheLimitHasNoReadResult)
{
	const std::vector<uint8_t> bytes(k_MaxCheckBytes + 1, 0);
	const auto json = VerdictToJson(CheckMind(bytes), true);
	EXPECT_EQ(json, R"({"format":1,"sandboxed":true,"bytes":)" + std::to_string(bytes.size()) +
	                    R"(,"result":"too_large","read":null})"
	                    "\n");
}
