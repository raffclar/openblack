/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// Which sample says a help text, from fake texts and banks, and telling when a voice has finished its line

#include <array>
#include <set>
#include <string>
#include <vector>

#include <Sound/HelpSpeech.h>
#include <gtest/gtest.h>

using namespace openblack::audio;

namespace
{
const std::vector<std::string> k_Texts {"HELP_TEXT_NONE",   "HELP_TEXT_FAMILY_01", "HELP_TEXT_ADVISOR_01",
                                        "HELP_TEXT_AWE_01", "HELP_TEXT_SILENT_01", "HELP_TEXT_BOTH_01"};

std::array<std::vector<SpeechBankSample>, k_SpeechBankFiles.size()> Banks()
{
	return {{
	    // Villagers
	    {{.sample = 1, .file = R"(C:\Dialogue\Characters\help_text_family_01.wav)", .sound = 101},
	     {.sample = 2, .file = R"(C:\Dialogue\Characters\HELP_TEXT_BOTH_01.wav)", .sound = 102}},
	    // HelpSprites
	    {{.sample = 1, .file = R"(C:\Dialogue\HelpSprites\HELP_TEXT_BOTH_01.wav)", .sound = 201},
	     {.sample = 7, .file = "C:/Dialogue/HelpSprites/HELP_TEXT_ADVISOR_01.wav", .sound = 207}},
	    // Guidance
	    {{.sample = 3, .file = "HELP_TEXT_AWE_01.wav", .sound = 303}},
	    // The people of Creature Isle: the base game has no sample here
	    {},
	    // The advisors of Creature Isle: the base game has no sample here
	    {},
	}};
}
} // namespace

TEST(HelpSpeech, SampleNameIsTheFileName)
{
	EXPECT_EQ(HelpSpeechTable::SampleName("C:\\Dialogue\\HelpSprites\\HELP_TEXT_X_01.wav"), "HELP_TEXT_X_01");
	EXPECT_EQ(HelpSpeechTable::SampleName("a/b/HELP_TEXT_Y.wav"), "HELP_TEXT_Y");
	EXPECT_EQ(HelpSpeechTable::SampleName("HELP_TEXT_Z"), "HELP_TEXT_Z");
}

TEST(HelpSpeech, TextsAreSpokenByTheSampleNamedAfterThem)
{
	const auto banks = Banks();
	const HelpSpeechTable table(k_Texts, banks);
	ASSERT_EQ(table.GetCount(), k_Texts.size());

	EXPECT_EQ(table.Find(1), (SpeechSample {.bank = SpeechBank::Villagers, .sample = 1, .sound = 101}));
	EXPECT_EQ(table.Find(2), (SpeechSample {.bank = SpeechBank::HelpSprites, .sample = 7, .sound = 207}));
	EXPECT_EQ(table.Find(3), (SpeechSample {.bank = SpeechBank::Guidance, .sample = 3, .sound = 303}));
	EXPECT_FALSE(table.Find(4).has_value());
	// The first and the silent text have no sample
	EXPECT_EQ(table.GetSpokenCount(), k_Texts.size() - 2);
}

TEST(HelpSpeech, TheVillagersBankComesFirst)
{
	const auto banks = Banks();
	const HelpSpeechTable table(k_Texts, banks);
	EXPECT_EQ(table.Find(5), (SpeechSample {.bank = SpeechBank::Villagers, .sample = 2, .sound = 102}));
}

TEST(HelpSpeech, TheBankOfThePeopleOfCreatureIsleSaysItsTexts)
{
	// In Creature Isle, a text of a new person of the isle has its sample in the bank of the people of the isle
	auto banks = Banks();
	banks[static_cast<size_t>(SpeechBank::IsleVillagers)].push_back(
	    {.sample = 1, .file = R"(C:\Dialogue\Villagers\HELP_TEXT_SILENT_01.wav)", .sound = 401});
	const HelpSpeechTable table(k_Texts, banks);
	EXPECT_EQ(table.Find(4), (SpeechSample {.bank = SpeechBank::IsleVillagers, .sample = 1, .sound = 401}));
	// Its sample numbers are separate from the numbers of the other banks
	EXPECT_EQ(table.FindSound(SpeechBank::IsleVillagers, 1), 401u);
	EXPECT_EQ(table.FindSound(SpeechBank::Villagers, 1), 101u);
	EXPECT_EQ(table.GetBankCount(SpeechBank::IsleVillagers), 1u);
}

TEST(HelpSpeech, TheBankOfTheAdvisorsOfCreatureIsleSaysItsTexts)
{
	// In Creature Isle, a new line of an advisor has its sample in the bank of the advisors of the isle
	auto banks = Banks();
	banks[static_cast<size_t>(SpeechBank::IsleHelpSprites)].push_back(
	    {.sample = 268, .file = R"(C:\Dialogue\HelpSprites\HELP_TEXT_SILENT_01.wav)", .sound = 568});
	const HelpSpeechTable table(k_Texts, banks);
	EXPECT_EQ(table.Find(4), (SpeechSample {.bank = SpeechBank::IsleHelpSprites, .sample = 268, .sound = 568}));
	EXPECT_EQ(table.FindSound(SpeechBank::IsleHelpSprites, 268), 568u);
	EXPECT_FALSE(table.FindSound(SpeechBank::HelpSprites, 268).has_value());
	EXPECT_EQ(table.GetBankCount(SpeechBank::IsleHelpSprites), 1u);
}

TEST(HelpSpeech, TheAdvisorsSayTheLinesOfTheTwoBanksOfTheAdvisors)
{
	EXPECT_TRUE(IsAdvisorsBank(SpeechBank::HelpSprites));
	EXPECT_TRUE(IsAdvisorsBank(SpeechBank::IsleHelpSprites));
	EXPECT_FALSE(IsAdvisorsBank(SpeechBank::Villagers));
	EXPECT_FALSE(IsAdvisorsBank(SpeechBank::Guidance));
	EXPECT_FALSE(IsAdvisorsBank(SpeechBank::IsleVillagers));
}

TEST(HelpSpeech, NumbersBeyondTheTextsAreTheFirstText)
{
	auto banks = Banks();
	banks[0].push_back({.sample = 9, .file = "HELP_TEXT_NONE.wav", .sound = 109});
	const HelpSpeechTable table(k_Texts, banks);
	EXPECT_EQ(table.Find(1000), table.Find(0));
	EXPECT_EQ(table.Find(0xFFFFFFFF)->sound, 109);
	EXPECT_FALSE(HelpSpeechTable().Find(0).has_value());
}

TEST(HelpSpeech, AVoiceSaysItsLineUntilTheSoundStops)
{
	SpeechVoices voices;
	const SpeechSample family {.bank = SpeechBank::Villagers, .sample = 1, .sound = 101};
	const SpeechSample advisor {.bank = SpeechBank::HelpSprites, .sample = 7, .sound = 207};
	const auto first = static_cast<entt::entity>(5);
	const auto second = static_cast<entt::entity>(6);
	std::set<entt::entity> playing {first, second};
	const auto isPlaying = [&playing](entt::entity emitter, const SilentPlayback&) { return playing.contains(emitter); };

	voices.Add(SpeechVoice::First, family, first, {}, false);
	voices.Add(SpeechVoice::Second, advisor, second, {}, false);
	voices.Add(SpeechVoice::First, advisor, entt::null, {}, false);
	EXPECT_EQ(voices.GetCount(), 2);

	EXPECT_TRUE(voices.IsSaying(SpeechVoice::First, family, isPlaying));
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::Second, family, isPlaying));
	EXPECT_TRUE(voices.IsSaying(SpeechVoice::Second, advisor, isPlaying));
	// A sound that never played says nothing
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::First, advisor, isPlaying));

	playing.erase(first);
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::First, family, isPlaying));
	// Forgotten once finished, even if the emitter comes back for something else
	playing.insert(first);
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::First, family, isPlaying));
}

TEST(HelpSpeech, WithTheDeviceLostAVoiceSaysItsLineForTheLengthOfItsSample)
{
	SpeechVoices voices;
	const SpeechSample family {.bank = SpeechBank::Villagers, .sample = 1, .sound = 101};
	uint32_t nowMs = 5000;
	const auto isPlaying = [&nowMs](entt::entity, const SilentPlayback& playback) {
		return PlaysOn(false, true, playback, nowMs);
	};
	// The lost device gives the line no sound; the game continues as if the line plays
	voices.Add(SpeechVoice::First, family, entt::null, {.startMs = 5000, .lengthMs = 3000.0f}, true);
	EXPECT_EQ(voices.GetCount(), 1);
	nowMs = 7999;
	EXPECT_TRUE(voices.IsSaying(SpeechVoice::First, family, isPlaying));
	nowMs = 8000;
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::First, family, isPlaying));
}

TEST(HelpSpeech, AStoppedLineIsNoLongerSaidByItsVoice)
{
	SpeechVoices voices;
	const SpeechSample family {.bank = SpeechBank::Villagers, .sample = 1, .sound = 101};
	const SpeechSample advisor {.bank = SpeechBank::HelpSprites, .sample = 7, .sound = 207};
	const auto isPlaying = [](entt::entity, const SilentPlayback&) { return true; };
	voices.Add(SpeechVoice::First, family, static_cast<entt::entity>(5), {}, false);
	voices.Add(SpeechVoice::Second, family, static_cast<entt::entity>(6), {}, false);
	voices.Add(SpeechVoice::Second, advisor, static_cast<entt::entity>(7), {}, false);

	voices.Forget(SpeechVoice::Second, family);
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::Second, family, isPlaying));
	// The other voice and the other lines of the voice go on
	EXPECT_TRUE(voices.IsSaying(SpeechVoice::First, family, isPlaying));
	EXPECT_TRUE(voices.IsSaying(SpeechVoice::Second, advisor, isPlaying));
}

TEST(HelpSpeech, ALineCutShortEndsOnlyWhilePlaying)
{
	SilentPlayback line {.startMs = 1000, .lengthMs = 3000.0f};
	// Not started yet: no change
	EXPECT_FALSE(CutShort(line, 900));
	EXPECT_FLOAT_EQ(line.lengthMs, 3000.0f);
	// Playing: it ends now, and the scripts find the advisors talking for the short time after
	EXPECT_TRUE(CutShort(line, 1500));
	EXPECT_FLOAT_EQ(line.lengthMs, 500.0f);
	EXPECT_FALSE(line.IsPlaying(1500));
	EXPECT_TRUE(TalkingForScripts(line, 1699, 200));
	EXPECT_FALSE(TalkingForScripts(line, 1700, 200));
	// Ended: no change
	EXPECT_FALSE(CutShort(line, 1600));
	EXPECT_FLOAT_EQ(line.lengthMs, 500.0f);
}

TEST(HelpSpeech, TheStopOfAGoodAdvisorTextStopsTheLinesOnTheOwnerNumberOfTheAdvisors)
{
	// A text of the good advisor: the advisors and, in Creature Isle, the line of a creature
	constexpr auto k_Good = TextStopVoicesOf(true);
	EXPECT_TRUE(k_Good.advisors);
	EXPECT_TRUE(k_Good.creature);
	EXPECT_FALSE(k_Good.second);
	// Any other text: only the second voice
	constexpr auto k_Other = TextStopVoicesOf(false);
	EXPECT_FALSE(k_Other.advisors);
	EXPECT_FALSE(k_Other.creature);
	EXPECT_TRUE(k_Other.second);
	// The line of a creature has the owner number of the advisors, and the second voice has another one
	EXPECT_EQ(OwnerNumberOf(SpeechVoice::Creature), k_AdvisorOwnerNumber);
	EXPECT_NE(OwnerNumberOf(SpeechVoice::Second), k_AdvisorOwnerNumber);
}

TEST(HelpSpeech, TheStopOfATextEndsTheLineOfACreatureOnlyForTheSameSample)
{
	// In Creature Isle, a creature says a line from the bank of the people of the isle
	const CreatureLineSound line {.creature = static_cast<entt::entity>(3), .sound = 401};
	EXPECT_TRUE(StopEndsCreatureLine(line, 401));
	// The same sample number in another bank has another sound, so the line continues
	EXPECT_FALSE(StopEndsCreatureLine(line, 201));
}

TEST(HelpSpeech, AStoppedCreatureLineIsNoLongerSaidAndTheVoicesContinue)
{
	SpeechVoices voices;
	const SpeechSample isle {.bank = SpeechBank::IsleVillagers, .sample = 4, .sound = 404};
	const SpeechSample advisor {.bank = SpeechBank::HelpSprites, .sample = 7, .sound = 207};
	const auto isPlaying = [](entt::entity, const SilentPlayback&) { return true; };
	voices.Add(SpeechVoice::Creature, isle, static_cast<entt::entity>(5), {}, false);
	voices.Add(SpeechVoice::Second, isle, static_cast<entt::entity>(6), {}, false);
	voices.Add(SpeechVoice::Creature, advisor, static_cast<entt::entity>(7), {}, false);

	// The stop of a good advisor text finds the line of the creature by its bank and its sample
	voices.Forget(SpeechVoice::Creature, isle);
	EXPECT_FALSE(voices.IsSaying(SpeechVoice::Creature, isle, isPlaying));
	// The second voice and the other line of the creature voice continue
	EXPECT_TRUE(voices.IsSaying(SpeechVoice::Second, isle, isPlaying));
	EXPECT_TRUE(voices.IsSaying(SpeechVoice::Creature, advisor, isPlaying));
}
