/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>
#include <cstdlib>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <LobbyApi.h>
#include <LobbyApiJson.h>
#include <MindFile.h>
#include <gtest/gtest.h>

#include "Common/PlayerProfiles.h"
#include "Gui/TextDatabase.h"
#include "Online/CreatureUpload.h"
#include "Online/ProfileRecord.h"

using namespace openblack;

namespace
{

player_profiles::Profile TestProfile()
{
	return {.name = "Odin",
	        .creatureFile = "12345678.erc",
	        .creatureName = "Stripes",
	        .symbol = 5,
	        .settings = {.leftHanded = true, .pushScrolling = true},
	        .statistics = {.secondsPlayed = 0x01020304, .saves = 7, .loads = 9}};
}

std::u16string TextAt(std::span<const uint8_t> record, size_t at)
{
	std::u16string text;
	for (size_t i = at; i < at + profile_record::k_TextBytes; i += 2)
	{
		const auto c = static_cast<char16_t>(record[i] | (record[i + 1] << 8));
		if (c == 0)
		{
			break;
		}
		text.push_back(c);
	}
	return text;
}

uint32_t NumberAt(std::span<const uint8_t> record, size_t at)
{
	uint32_t value = 0;
	for (size_t i = 0; i < 4; ++i)
	{
		value |= static_cast<uint32_t>(record[at + i]) << (8 * i);
	}
	return value;
}

bool IsZero(std::span<const uint8_t> record, size_t at, size_t bytes)
{
	return std::ranges::all_of(record.subspan(at, bytes), [](uint8_t byte) { return byte == 0; });
}

/// Whether the bytes hold the text, as UTF-8 or as UTF-16
bool Holds(std::span<const uint8_t> bytes, std::string_view text)
{
	std::vector<uint8_t> wide;
	for (const char c : text)
	{
		wide.push_back(static_cast<uint8_t>(c));
		wide.push_back(0);
	}
	return !std::ranges::search(bytes, wide).empty() ||
	       !std::ranges::search(bytes, text, {}, {}, [](char c) { return static_cast<uint8_t>(c); }).empty();
}

/// A recorded message of the calls of the clan creature. bwgame-service has the same files, and its tests use them.
std::string Recorded(std::string_view name)
{
	// NOLINTNEXTLINE(concurrency-mt-unsafe): the test has one thread
	const char* source = std::getenv("OPENBLACK_SOURCE_DIR");
	std::ifstream file(std::filesystem::path(source != nullptr ? source : ".") / "test" / "online" / "clan_creature" / name);
	std::string text {std::istreambuf_iterator<char>(file), {}};
	while (text.ends_with('\n'))
	{
		text.pop_back();
	}
	return text;
}

} // namespace

TEST(ProfileRecord, TheRecordHasTheValuesOfTheProfile)
{
	const auto record = profile_record::Write(TestProfile(), {}, {});
	ASSERT_EQ(record.size(), profile_record::k_Bytes);
	EXPECT_EQ(TextAt(record, profile_record::k_CreatureNameAt), u"Stripes");
	EXPECT_EQ(TextAt(record, profile_record::k_ProfileNameAt), u"Odin");
	EXPECT_EQ(NumberAt(record, profile_record::k_SymbolAt), 5u);
	EXPECT_EQ(NumberAt(record, profile_record::k_SecondsPlayedAt), 0x01020304u);
	EXPECT_EQ(NumberAt(record, profile_record::k_SavesAt), 7u);
	EXPECT_EQ(NumberAt(record, profile_record::k_LoadsAt), 9u);
	EXPECT_EQ(NumberAt(record, profile_record::k_PushScrollingAt), 1u);
	EXPECT_EQ(NumberAt(record, profile_record::k_LeftHandedAt), 1u);
	EXPECT_EQ(NumberAt(record, profile_record::k_ForceFeedbackAt), 1u);
	EXPECT_EQ(NumberAt(record, profile_record::k_FlagsAt), 0u);
}

TEST(ProfileRecord, ThePictureOfTheSymbolComesAfterTheRecord)
{
	const std::vector<uint8_t> picture(2048, 0xA5);
	const auto record = profile_record::Write(TestProfile(), picture, {});
	ASSERT_EQ(record.size(), profile_record::k_Bytes + picture.size());
	EXPECT_EQ(NumberAt(record, profile_record::k_FlagsAt), profile_record::k_HasPicture);
	EXPECT_TRUE(std::ranges::equal(std::span(record).subspan(profile_record::k_Bytes), picture));
}

TEST(ProfileRecord, TheFieldsOfTheLoginNameAndThePasswordAreAlwaysZero)
{
	const std::vector<std::u16string> loginNames {u"zeusofthenorth", u"winuser"};
	for (const auto* name : {"Odin", "zeusofthenorth", "someone@example.org", ""})
	{
		auto profile = TestProfile();
		profile.name = name;
		profile.creatureName = name;
		for (const auto& picture : {std::vector<uint8_t> {}, std::vector<uint8_t>(2048, 0xFF)})
		{
			const auto record = profile_record::Write(profile, picture, loginNames);
			EXPECT_TRUE(IsZero(record, profile_record::k_LoginNameAt, profile_record::k_TextBytes)) << name;
			EXPECT_TRUE(IsZero(record, profile_record::k_LoginPasswordAt, profile_record::k_TextBytes)) << name;
		}
	}
}

TEST(ProfileRecord, ANameOfALoginOrAnEmailDoesNotGoInTheNames)
{
	const std::vector<std::u16string> loginNames {u"ZeusOfTheNorth", u"winuser"};
	for (const auto* name : {"ZeusOfTheNorth", "zeusofthenorth", "WinUser", "someone@example.org"})
	{
		auto profile = TestProfile();
		profile.name = name;
		profile.creatureName = name;
		const auto record = profile_record::Write(profile, {}, loginNames);
		EXPECT_FALSE(Holds(record, name)) << name;
		EXPECT_TRUE(IsZero(record, 0, profile_record::k_SymbolAt)) << name;
	}
}

TEST(ProfileRecord, ALongNameIsCutInsideItsField)
{
	auto profile = TestProfile();
	profile.creatureName = std::string(600, 'c');
	profile.name = std::string(600, 'p');
	const auto record = profile_record::Write(profile, {}, {});
	EXPECT_EQ(TextAt(record, profile_record::k_CreatureNameAt).size(), player_profiles::k_LongestName);
	EXPECT_EQ(TextAt(record, profile_record::k_ProfileNameAt).size(), player_profiles::k_LongestName);
	EXPECT_TRUE(IsZero(record, profile_record::k_LoginNameAt, 2 * profile_record::k_TextBytes));
}

TEST(ClanCreatureWire, TheGameSendsTheRecordedUpload)
{
	// The game's reader takes the creature file of the recorded body, and the game's writer gives the same bytes
	const auto recorded = lobby_api::ParseClanCreature(Recorded("put.json"));
	ASSERT_TRUE(recorded.has_value());
	creaturemind::MindFileData mind;
	ASSERT_EQ(creaturemind::Read(recorded->mind, mind), creaturemind::MindResult::Success);
	const std::vector<std::u16string> loginNames {u"zeusofthenorth"};
	const auto record = profile_record::Write(TestProfile(), {}, loginNames);
	const auto creature = creature_upload::PackClanCreature(0.25f, creaturemind::Write(mind), record);
	ASSERT_TRUE(creature.has_value());
	const auto text = lobby_api::ToJson(*creature);
	EXPECT_EQ(text, Recorded("put.json"));
	// The body of the call has no login name and no password, also not in the decoded bytes
	EXPECT_EQ(text.find("zeusofthenorth"), std::string::npos);
	EXPECT_FALSE(Holds(creature->mind, "zeusofthenorth"));
	const auto sent = lobby_api::ParseClanCreature(text);
	ASSERT_TRUE(sent.has_value());
	EXPECT_TRUE(IsZero(sent->physique, profile_record::k_LoginNameAt, 2 * profile_record::k_TextBytes));
}

TEST(ClanCreatureWire, TheGameReadsTheRecordedAnswersOfTheLobby)
{
	const auto stored = lobby_api::ParseClanCreatureReply(Recorded("get_stored.json"));
	const auto sent = lobby_api::ParseClanCreature(Recorded("put.json"));
	ASSERT_TRUE(stored.has_value());
	ASSERT_TRUE(sent.has_value());
	EXPECT_EQ(stored->kind, lobby_api::ClanCreatureKind::Stored);
	ASSERT_TRUE(stored->creature.has_value());
	EXPECT_EQ(stored->creature->alignment, 0.25f);
	EXPECT_EQ(stored->creature->mind, sent->mind);
	EXPECT_EQ(stored->creature->physique, sent->physique);
	EXPECT_EQ(creature_upload::StartData(*stored), sent->mind);

	const auto create = lobby_api::ParseClanCreatureReply(Recorded("get_create.json"));
	ASSERT_TRUE(create.has_value());
	EXPECT_EQ(create->kind, lobby_api::ClanCreatureKind::Create);
	ASSERT_TRUE(create->make.has_value());
	EXPECT_EQ(create->make->type, 10);
	EXPECT_EQ(create->make->name, "Frost");

	const auto none = lobby_api::ParseClanCreatureReply(Recorded("get_none.json"));
	ASSERT_TRUE(none.has_value());
	EXPECT_EQ(none->kind, lobby_api::ClanCreatureKind::None);

	// The code of the refusal that makes the game wait for the result
	const auto problem = lobby_api::ParseProblem(Recorded("put_no_result.json"));
	ASSERT_TRUE(problem.has_value());
	EXPECT_EQ(problem->code, "no_clan_result");
}
