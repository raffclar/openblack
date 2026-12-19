/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// help::DialogueText (src/Help/DialogueText.h): the scripts' texts, their reading time, the wait for a click, the voices
// and the draw gate, with the game's clock, texts and voices faked by the test.

#include <cmath>
#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <bit>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/meta/context.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Reflection/BinaryArchive.h"
#include "Help/DialogueText.h"

using namespace openblack::help;

namespace
{
struct Fixture
{
	struct FakeText
	{
		int32_t narrator {0};
		bool important {false};
		std::u16string text;
		std::optional<DialogueVoice> voice;
	};

	std::map<uint32_t, FakeText> texts;
	uint32_t turn {100};
	int32_t nowMs {10000};
	bool inTemple {false};
	bool advisorsTalking {false};
	bool narrationSounding {false};
	bool wideScreen {false};
	/// The height of the screen of the computer, in pixels
	int screenHeight {480};
	std::vector<std::pair<int32_t, uint32_t>> advisorSaid;
	std::vector<uint32_t> narrated;
	std::vector<std::pair<uint32_t, glm::vec3>> creatureSaid;
	int interrupts {0};
	int narrationStops {0};

	[[nodiscard]] DialogueText Make(DialogueText::Settings settings = {})
	{
		DialogueText::Queries queries;
		queries.text = [this](uint32_t number) {
			const auto it = texts.find(number);
			if (it == texts.end())
			{
				return DialogueText::Text {};
			}
			return DialogueText::Text {
			    .narrator = it->second.narrator, .important = it->second.important, .text = it->second.text};
		};
		queries.voice = [this](uint32_t number) -> std::optional<DialogueVoice> {
			const auto it = texts.find(number);
			return it == texts.end() ? std::nullopt : it->second.voice;
		};
		queries.turn = [this]() { return turn; };
		queries.nowMs = [this]() { return nowMs; };
		queries.inTemple = [this]() { return inTemple; };
		queries.advisorsTalking = [this]() { return advisorsTalking; };
		queries.narrationSounding = [this](uint32_t) { return narrationSounding; };
		queries.scriptWideScreen = [this]() { return wideScreen; };
		DialogueText::Hooks hooks;
		hooks.advisorSays = [this](int32_t narrator, uint32_t number) { advisorSaid.emplace_back(narrator, number); };
		hooks.narrate = [this](uint32_t number) { narrated.push_back(number); };
		hooks.interruptAdvisors = [this]() { ++interrupts; };
		hooks.stopNarration = [this]() { ++narrationStops; };
		hooks.creatureSays = [this](uint32_t number, glm::vec3 place) { creatureSaid.emplace_back(number, place); };
		return {screenHeight, false, settings, std::move(queries), std::move(hooks)};
	}
};
} // namespace

TEST(DialogueText, ReadSpeedFactor)
{
	EXPECT_FLOAT_EQ(ReadSpeedFactor(0.0f), 3.0f);
	EXPECT_FLOAT_EQ(ReadSpeedFactor(0.25f), 2.0f);
	EXPECT_FLOAT_EQ(ReadSpeedFactor(0.5f), 1.0f);
	EXPECT_FLOAT_EQ(ReadSpeedFactor(0.75f), 0.6f);
	EXPECT_FLOAT_EQ(ReadSpeedFactor(1.0f), 0.2f);
	// Each step rounds to a float with the double constants
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadSpeedFactor(0.75f)), 0x3F19999Au);
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadSpeedFactor(0.9f)), 0x3EB851EDu);
	EXPECT_EQ(std::bit_cast<uint32_t>(ReadSpeedFactor(0.6f)), 0x3F570A3Du);
	// Not a number counts as slow
	EXPECT_TRUE(std::isnan(ReadSpeedFactor(std::nanf(""))));
}

TEST(DialogueText, ReadingTimeIsFiveTurnsAWordAndEightMore)
{
	Fixture f;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	EXPECT_TRUE(dialogue.RunText(false, 10, 0));
	EXPECT_EQ(dialogue.GetCurrentText(), 10u);
	// 23 turns of 100 ms at the normal reading speed
	EXPECT_EQ(dialogue.GetEndTurn(), 123u);
	EXPECT_EQ(dialogue.GetEndMs(), 12300);
	EXPECT_FALSE(dialogue.IsTextRead());
	f.turn = 123;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.turn = 124;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, SlowReadersGetLonger)
{
	Fixture f;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make({.readSpeed = 0.0f});
	dialogue.RunText(false, 10, 0);
	EXPECT_EQ(dialogue.GetEndTurn(), 169u);
	EXPECT_EQ(dialogue.GetEndMs(), 16900);
}

TEST(DialogueText, InTheTempleTheTimeIsInMilliseconds)
{
	Fixture f;
	f.inTemple = true;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 0);
	f.nowMs = 12300;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.nowMs = 12301;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, InvalidTextShowsTheFirst)
{
	Fixture f;
	auto dialogue = f.Make();
	EXPECT_FALSE(dialogue.RunText(false, k_HelpTextCount, 0));
	EXPECT_EQ(dialogue.GetCurrentText(), 0u);
	EXPECT_TRUE(dialogue.RunText(false, k_HelpTextCount - 1, 0));
}

TEST(DialogueText, CreatureIsleHasMoreTexts)
{
	EXPECT_EQ(HelpTextCountOf(openblack::edition::Edition::Base), 6974u);
	EXPECT_EQ(HelpTextCountOf(openblack::edition::Edition::CreatureIsle), 8856u);
	Fixture f;
	auto base = f.Make();
	EXPECT_FALSE(base.RunText(false, 8855, 0));
	auto isle = f.Make({.textCount = k_IsleHelpTextCount});
	EXPECT_TRUE(isle.RunText(false, 8855, 0));
	EXPECT_EQ(isle.GetCurrentText(), 8855u);
	EXPECT_FALSE(isle.RunText(false, 8856, 0));
}

TEST(DialogueText, WaitsForAClick)
{
	Fixture f;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	EXPECT_TRUE(dialogue.IsWaitingForClick());
	f.turn += 1000;
	EXPECT_FALSE(dialogue.IsTextRead());
	// Shown a second: the click only ends the wait outside the cut scenes
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
	EXPECT_TRUE(dialogue.IsTextRead());
	EXPECT_EQ(f.interrupts, 0);
}

TEST(DialogueText, TheContinueCueFadesInWhileTheTextWaits)
{
	Fixture f;
	f.texts[10] = {.text = u"click me"};
	f.texts[11] = {.text = u"no click"};
	auto dialogue = f.Make();
	// Nothing waits: no cue
	dialogue.RunText(false, 11, 0);
	dialogue.AdvanceClickCue(0.5f);
	EXPECT_FALSE(dialogue.GetClickCueShare().has_value());
	// It fades in over a second of real time
	dialogue.RunText(false, 10, 1);
	EXPECT_FLOAT_EQ(dialogue.GetClickCueShare().value_or(-1.0f), 0.0f);
	dialogue.AdvanceClickCue(0.25f);
	EXPECT_FLOAT_EQ(dialogue.GetClickCueShare().value_or(-1.0f), 0.25f);
	dialogue.AdvanceClickCue(2.0f);
	EXPECT_FLOAT_EQ(dialogue.GetClickCueShare().value_or(-1.0f), 1.0f);
	// The next waiting text starts it again
	dialogue.RunText(false, 10, 1);
	EXPECT_FLOAT_EQ(dialogue.GetClickCueShare().value_or(-1.0f), 0.0f);
	// The click takes it away at once
	f.turn += 1000;
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.GetClickCueShare().has_value());
}

TEST(DialogueText, TheControlIconsFadeInOverAThirdOfASecond)
{
	Fixture f;
	f.texts[10] = {.text = u"click me $m2"};
	f.texts[11] = {.text = u"keys $m15 $m7 $m8"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 11, 0);
	EXPECT_FLOAT_EQ(dialogue.GetKeyIconShare(), 0.0f);
	dialogue.AdvanceControlIcons(0.15f);
	EXPECT_FLOAT_EQ(dialogue.GetKeyIconShare(), 0.5f);
	EXPECT_FLOAT_EQ(dialogue.GetActionIconShare().value_or(-1.0f), 0.5f);
	dialogue.AdvanceControlIcons(1.0f);
	EXPECT_FLOAT_EQ(dialogue.GetKeyIconShare(), 1.0f);
	// A new text starts them again; the bottom one waits while the "Continue" cue has its place
	dialogue.RunText(false, 10, 1);
	EXPECT_FLOAT_EQ(dialogue.GetKeyIconShare(), 0.0f);
	dialogue.AdvanceControlIcons(0.3f);
	EXPECT_FALSE(dialogue.GetActionIconShare().has_value());
	EXPECT_FLOAT_EQ(dialogue.GetKeyIconShare(), 1.0f);
	// The click ends the wait: the bottom icon fades in from nothing
	f.turn += 1000;
	dialogue.ProcessClick(true, false);
	EXPECT_FLOAT_EQ(dialogue.GetActionIconShare().value_or(-1.0f), 0.0f);
	dialogue.AdvanceControlIcons(0.1f);
	EXPECT_NEAR(dialogue.GetActionIconShare().value_or(-1.0f), 1.0f / 3.0f, 1e-6f);
	// Taking the texts away starts the key cap again
	dialogue.ClearAllText();
	EXPECT_FLOAT_EQ(dialogue.GetKeyIconShare(), 0.0f);
}

TEST(DialogueText, AClickCutsTheTextShortOnlyInACutSceneOrWithTheKey)
{
	Fixture f;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	f.turn += 1000;
	// Out of a cut scene the click only ends the wait: it does not take the hand
	EXPECT_FALSE(dialogue.CutsShort(true, false));
	EXPECT_FALSE(dialogue.CutsShort(false, false));
	// The key cuts it short, and so does a click in a cut scene
	EXPECT_TRUE(dialogue.CutsShort(false, true));
	f.wideScreen = true;
	EXPECT_TRUE(dialogue.CutsShort(true, false));
	// A text that was read takes nothing
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.CutsShort(true, false));
	EXPECT_FALSE(dialogue.CutsShort(false, true));
}

TEST(DialogueText, AClickOrTheKeyComesToATextThatIsNotReadAfterItShowedLongEnough)
{
	Fixture f;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	// No click and no key: nothing comes to the text
	EXPECT_FALSE(dialogue.TakesInput(false, false));
	// Too soon the click does not come to the text, but the key does
	f.turn += 9;
	EXPECT_FALSE(dialogue.TakesInput(true, false));
	EXPECT_TRUE(dialogue.TakesInput(false, true));
	f.turn += 1;
	EXPECT_TRUE(dialogue.TakesInput(true, false));
	// A text that was read takes nothing
	f.turn += 1000;
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.TakesInput(true, false));
	EXPECT_FALSE(dialogue.TakesInput(false, true));
}

TEST(DialogueText, AClickTooSoonDoesNothing)
{
	Fixture f;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	// Waiting for a click it must be shown a second: nine turns are not enough
	f.turn += 9;
	dialogue.ProcessClick(true, false);
	EXPECT_TRUE(dialogue.IsWaitingForClick());
	f.turn += 1;
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
}

TEST(DialogueText, TurnsStartingAgainLeaveATextUnreadUntilTheyPassItsEnd)
{
	Fixture f;
	f.turn = 5000;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 0);
	EXPECT_EQ(dialogue.GetEndTurn(), 5023u);
	// The story's next land starts the turns again from nothing
	f.turn = 0;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.turn = 5023;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.turn = 5024;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, TurnsStartingAgainHoldOffTheClickUntilTheyPassWhenTheTextCame)
{
	Fixture f;
	f.turn = 5000;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	f.turn = 3;
	dialogue.ProcessClick(true, false);
	EXPECT_TRUE(dialogue.IsWaitingForClick());
	f.turn = 5009;
	dialogue.ProcessClick(true, false);
	EXPECT_TRUE(dialogue.IsWaitingForClick());
	f.turn = 5010;
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
}

TEST(DialogueText, TurnsStartingAgainDoNotHoldOffTheKey)
{
	Fixture f;
	f.turn = 5000;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	f.turn = 3;
	dialogue.ProcessClick(false, true);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
}

TEST(DialogueText, TheKeyNeedsNoWait)
{
	Fixture f;
	f.texts[10] = {.text = u"click me"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	dialogue.ProcessClick(false, true);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
	// The key cuts the text short
	EXPECT_EQ(f.interrupts, 1);
	EXPECT_EQ(f.narrationStops, 1);
	EXPECT_EQ(dialogue.GetEndTurn(), 0u);
}

TEST(DialogueText, NoClickTextsIgnoreClicks)
{
	Fixture f;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 2);
	f.turn += 10;
	dialogue.ProcessClick(true, true);
	EXPECT_EQ(f.interrupts, 0);
	EXPECT_EQ(dialogue.GetEndTurn(), 123u);
}

TEST(DialogueText, AClickInACutSceneCutsTheTextShort)
{
	Fixture f;
	f.wideScreen = true;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 0);
	// Half a second must pass first
	f.turn += 4;
	dialogue.ProcessClick(true, false);
	EXPECT_EQ(f.interrupts, 0);
	f.turn += 1;
	dialogue.ProcessClick(true, false);
	EXPECT_EQ(f.interrupts, 1);
	EXPECT_EQ(f.narrationStops, 1);
	EXPECT_TRUE(dialogue.IsTextRead());
	// The text stays on screen
	EXPECT_EQ(dialogue.GetCurrentText(), 10u);
}

TEST(DialogueText, AReadTextIgnoresClicks)
{
	Fixture f;
	f.wideScreen = true;
	f.texts[10] = {.text = u"one"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 0);
	f.turn += 100;
	dialogue.ProcessClick(true, false);
	EXPECT_EQ(f.interrupts, 0);
}

TEST(DialogueText, AdvisorTextsAreSaidByTheAdvisor)
{
	Fixture f;
	f.texts[4431] = {.narrator = k_NarratorGoodAdvisor, .text = u"Greetings.", .voice = DialogueVoice {true}};
	f.texts[4432] = {.narrator = k_NarratorEvilAdvisor, .text = u"Hello.", .voice = DialogueVoice {true}};
	auto dialogue = f.Make();
	dialogue.RunText(false, 4431, 0);
	dialogue.RunText(false, 4432, 0);
	ASSERT_EQ(f.advisorSaid.size(), 2u);
	EXPECT_EQ(f.advisorSaid[0], std::make_pair(k_NarratorGoodAdvisor, 4431u));
	EXPECT_EQ(f.advisorSaid[1], std::make_pair(k_NarratorEvilAdvisor, 4432u));
	EXPECT_TRUE(f.narrated.empty());
	// Read once the advisors stop talking, whatever the time
	f.advisorsTalking = true;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.advisorsTalking = false;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, OtherVoicesAreNarration)
{
	Fixture f;
	// A villager's line, and an advisor's line in another bank
	f.texts[5187] = {.narrator = 5, .text = u"Help!", .voice = DialogueVoice {false}};
	f.texts[20] = {.narrator = k_NarratorGoodAdvisor, .text = u"Hi.", .voice = DialogueVoice {false}};
	auto dialogue = f.Make();
	dialogue.RunText(true, 5187, 0);
	dialogue.RunText(true, 20, 0);
	EXPECT_EQ(f.narrated, (std::vector<uint32_t> {5187, 20}));
	EXPECT_TRUE(f.advisorSaid.empty());
}

TEST(DialogueText, NarrationIsReadAShortWhileAfterItStops)
{
	Fixture f;
	f.texts[5187] = {.narrator = 5, .text = u"Help!", .voice = DialogueVoice {false}};
	auto dialogue = f.Make();
	dialogue.RunText(true, 5187, 0);
	f.nowMs = 30000;
	f.narrationSounding = true;
	EXPECT_FALSE(dialogue.IsTextRead());
	EXPECT_EQ(dialogue.GetEndMs(), 30450);
	f.narrationSounding = false;
	f.nowMs = 30449;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.nowMs = 30450;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, InCreatureIsleNarrationIsReadSoonerAfterItStops)
{
	Fixture f;
	f.texts[5187] = {.narrator = 5, .text = u"Help!", .voice = DialogueVoice {false}};
	auto dialogue = f.Make({.narrationGapMs = NarrationGapMsOf(openblack::edition::Edition::CreatureIsle)});
	dialogue.RunText(true, 5187, 0);
	f.nowMs = 30000;
	f.narrationSounding = true;
	EXPECT_FALSE(dialogue.IsTextRead());
	EXPECT_EQ(dialogue.GetEndMs(), 30200);
	EXPECT_EQ(NarrationGapMsOf(openblack::edition::Edition::Base), 450);
}

TEST(DialogueText, ACreatureSaysTheLineFromItsPlace)
{
	Fixture f;
	// A line of the lion, and an advisor's line: the creature says each, and no other voice speaks
	f.texts[7942] = {.narrator = 5, .text = u"Well done.", .voice = DialogueVoice {false}};
	f.texts[4431] = {.narrator = k_NarratorGoodAdvisor, .text = u"Greetings.", .voice = DialogueVoice {true}};
	f.texts[30] = {.narrator = 5, .text = u"No line."};
	auto dialogue = f.Make({.textCount = k_IsleHelpTextCount});
	const glm::vec3 place {1230.0f, 61.0f, 1002.0f};
	EXPECT_TRUE(dialogue.RunTextSaidByCreature(false, 7942, 0, place));
	EXPECT_TRUE(dialogue.RunTextSaidByCreature(false, 4431, 0, place));
	EXPECT_TRUE(dialogue.RunTextSaidByCreature(false, 30, 0, place));
	ASSERT_EQ(f.creatureSaid.size(), 2u);
	EXPECT_EQ(f.creatureSaid[0].first, 7942u);
	EXPECT_EQ(f.creatureSaid[0].second, place);
	EXPECT_EQ(f.creatureSaid[1].first, 4431u);
	EXPECT_TRUE(f.narrated.empty());
	EXPECT_TRUE(f.advisorSaid.empty());
	EXPECT_EQ(dialogue.GetCurrentText(), 30u);
}

TEST(DialogueText, WithoutAVoiceTheReadingTimeCounts)
{
	Fixture f;
	f.texts[10] = {.narrator = k_NarratorGoodAdvisor, .text = u"one two three"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 0);
	EXPECT_TRUE(f.advisorSaid.empty());
	EXPECT_TRUE(f.narrated.empty());
	f.advisorsTalking = true;
	f.turn = 124;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, ClearingTakesEveryTextAway)
{
	Fixture f;
	f.texts[10] = {.text = u"one"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 10, 1);
	dialogue.ClearAllText();
	EXPECT_EQ(dialogue.GetCurrentText(), 0u);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
	EXPECT_EQ(dialogue.GetEndTurn(), 0u);
	EXPECT_EQ(dialogue.GetEndMs(), 0);
	dialogue.RunText(false, 10, 0);
	dialogue.CloseDialogue();
	EXPECT_EQ(dialogue.GetCurrentText(), 0u);
	EXPECT_FALSE(dialogue.GetDisplay().IsBoxShown());
}

TEST(DialogueText, DrawGate)
{
	Fixture f;
	f.texts[10] = {.text = u"plain"};
	f.texts[11] = {.important = true, .text = u"important"};
	auto onlyImportant = f.Make({.textDraw = 1});
	// Nothing shown yet is drawn
	EXPECT_TRUE(onlyImportant.IsDrawn());
	onlyImportant.RunText(false, 10, 0);
	EXPECT_FALSE(onlyImportant.IsDrawn());
	onlyImportant.RunText(false, 11, 0);
	EXPECT_TRUE(onlyImportant.IsDrawn());

	auto never = f.Make({.textDraw = 0});
	never.RunText(false, 11, 0);
	EXPECT_FALSE(never.IsDrawn());

	auto always = f.Make({.textDraw = 2});
	always.RunText(false, 10, 0);
	EXPECT_TRUE(always.IsDrawn());
}

namespace
{
/// The words a frame draws, every character as wide as the font size
std::vector<std::u16string> DrawnWords(const DialogueText& dialogue)
{
	const WidthFn width = [](TextFont, std::u16string_view text, float size) { return static_cast<float>(text.size()) * size; };
	std::vector<std::u16string> words;
	for (const auto& run : dialogue.Layout(640, 480, 0, width).runs)
	{
		words.push_back(run.text);
	}
	return words;
}

bool Draws(const std::vector<std::u16string>& words, std::u16string_view word)
{
	return std::ranges::find(words, word) != words.end();
}
} // namespace

TEST(DialogueText, NumbersAreWrittenWithThreeDecimals)
{
	EXPECT_EQ(FormatTextNumber(45.5f, false), u"45.500");
	EXPECT_EQ(FormatTextNumber(45.5f, true), u"45.500%");
	EXPECT_EQ(FormatTextNumber(100.0f, true), u"100.000%");
	// Rounded to the nearest thousandth, the sign kept, no thousands separators
	EXPECT_EQ(FormatTextNumber(2.0004f, false), u"2.000");
	EXPECT_EQ(FormatTextNumber(2.0006f, false), u"2.001");
	EXPECT_EQ(FormatTextNumber(-3.25f, false), u"-3.250");
	EXPECT_EQ(FormatTextNumber(1234567.0f, false), u"1234567.000");
	EXPECT_EQ(FormatTextNumber(0.0f, false), u"0.000");
}

TEST(DialogueText, ATextCarriesItsNumber)
{
	Fixture f;
	f.texts[10] = {.text = u"Need $P now"};
	f.texts[11] = {.text = u"Count $D"};
	auto dialogue = f.Make({.textDraw = 2});
	EXPECT_TRUE(dialogue.RunText(false, 10, 0, 45.5f));
	EXPECT_TRUE(Draws(DrawnWords(dialogue), u"45.500%"));
	// Each text keeps its own number; a text shown without one writes 0
	dialogue.RunText(false, 11, 0);
	const auto words = DrawnWords(dialogue);
	EXPECT_TRUE(Draws(words, u"45.500%"));
	EXPECT_TRUE(Draws(words, u"0.000"));
	// The number is not spoken: the voice is the text's own
	EXPECT_EQ(dialogue.GetCurrentText(), 11u);
}

TEST(DialogueText, ScriptWordsGetAnAsterisk)
{
	EXPECT_EQ(ScriptWordsText("Already done"), u"*Already done");
	EXPECT_EQ(ScriptWordsText(""), u"*");
	// Characters are kept as they are: no line break conversion, bytes above 127 as Latin-1
	EXPECT_EQ(ScriptWordsText("a\nb"), u"*a\nb");
	EXPECT_EQ(ScriptWordsText("caf\xE9"), u"*caf\u00E9");
}

TEST(DialogueText, ScriptWordsAreShownWithoutAVoice)
{
	Fixture f;
	f.texts[0] = {.text = u"Invalid text string."};
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make({.textDraw = 1});
	dialogue.RunText(false, 10, 0);
	// A single line clears the texts before it
	dialogue.TempText(true, "Already done", 0);
	EXPECT_TRUE(f.advisorSaid.empty());
	EXPECT_TRUE(f.narrated.empty());
	EXPECT_EQ(dialogue.GetCurrentText(), 0u);
	EXPECT_TRUE(dialogue.GetDisplay().IsSingleLine());
	// Shown whatever the player's setting, in the plain font
	EXPECT_TRUE(dialogue.IsDrawn());
	const auto words = DrawnWords(dialogue);
	EXPECT_TRUE(Draws(words, u"*Already"));
	EXPECT_TRUE(Draws(words, u"done"));
	EXPECT_FALSE(Draws(words, u"three"));
	// Two words: read after 5 turns a word and 8 more
	f.turn = 118;
	EXPECT_FALSE(dialogue.IsTextRead());
	f.turn = 119;
	EXPECT_TRUE(dialogue.IsTextRead());
}

TEST(DialogueText, ScriptWordsCanWaitForAClick)
{
	Fixture f;
	auto dialogue = f.Make();
	dialogue.TempText(true, "Sorry, the boss got the cheat removed", 1);
	EXPECT_TRUE(dialogue.IsWaitingForClick());
	EXPECT_FALSE(dialogue.IsTextRead());
}

TEST(DialogueText, TextsKeptByTheTempleComeBackWithAFreshReadingTime)
{
	Fixture f;
	f.texts[10] = {.narrator = 2, .text = u"one two three"};
	f.texts[11] = {.narrator = 3, .text = u"four"};
	auto dialogue = f.Make();
	dialogue.RunText(false, 11, 0);
	dialogue.RunText(false, 10, 1);
	const auto held = dialogue.Hold();
	EXPECT_EQ(held.texts[0], 10u);
	EXPECT_EQ(held.texts[1], 11u);
	EXPECT_TRUE(held.waitClick);

	// The box closes and keeps the texts
	dialogue.CloseBox();
	EXPECT_FALSE(dialogue.GetDisplay().IsBoxShown());
	EXPECT_EQ(dialogue.GetCurrentText(), 10u);

	// The owner gets the dialogue back: the box clears the texts, then the texts come back later in the game
	dialogue.ClearAllText();
	EXPECT_FALSE(dialogue.IsWaitingForClick());
	f.turn = 500;
	dialogue.Restore(held);
	dialogue.ShowAgain();
	EXPECT_EQ(dialogue.GetCurrentText(), 10u);
	EXPECT_TRUE(dialogue.IsWaitingForClick());
	EXPECT_TRUE(dialogue.GetDisplay().IsBoxShown());
	EXPECT_FALSE(dialogue.GetDisplay().IsHidden());
	// The newest text's 23 turns start again from now
	EXPECT_EQ(dialogue.GetEndTurn(), 523u);
}

TEST(DialogueText, ShowingAgainWithNoTextsLeavesTheBoxHidden)
{
	Fixture f;
	auto dialogue = f.Make();
	dialogue.ShowAgain();
	EXPECT_TRUE(dialogue.GetDisplay().IsHidden());
	EXPECT_EQ(dialogue.GetEndTurn(), 0u);
}

namespace
{
std::vector<uint8_t> SavedBytes(const DialogueText& dialogue)
{
	const entt::meta_ctx context;
	openblack::ecs::reflection::BinaryWriter out(context);
	openblack::ecs::reflection::Save(out, dialogue);
	return std::move(out.Bytes());
}
} // namespace

TEST(DialogueText, TheTextsShownAgainAfterALoadShowAgainTheSameWay)
{
	// A save keeps the texts as a load shows them again, so that a save at once after a load has the same bytes
	Fixture f;
	f.texts[10] = {.text = u"one two three"};
	f.texts[11] = {.narrator = 2, .text = u"four five"};
	auto dialogue = f.Make();
	ASSERT_TRUE(dialogue.RunText(false, 10, 0));
	f.turn = 110;
	f.nowMs = 11000;
	ASSERT_TRUE(dialogue.RunText(false, 11, 1));
	f.turn = 130;
	f.nowMs = 13000;

	auto saved = dialogue;
	saved.EmptyBox();
	saved.ShowAgain();
	auto loaded = saved;
	loaded.EmptyBox();
	loaded.ShowAgain();
	EXPECT_EQ(SavedBytes(loaded), SavedBytes(saved));
	// The newest text reads from the load
	EXPECT_EQ(loaded.GetCurrentText(), 11u);
	EXPECT_EQ(loaded.GetEndTurn(), 130u + 18u);
}

TEST(DialogueText, AnEmptyBoxShownAgainAfterALoadStaysTheSame)
{
	Fixture f;
	auto dialogue = f.Make();
	auto saved = dialogue;
	saved.EmptyBox();
	saved.ShowAgain();
	auto loaded = saved;
	loaded.EmptyBox();
	loaded.ShowAgain();
	EXPECT_EQ(SavedBytes(loaded), SavedBytes(saved));
}

namespace
{
/// The bytes of a saved dialogue without its presentation parts, which only the frames change
std::vector<uint8_t> SyncedBytes(const DialogueText& dialogue)
{
	const entt::meta_ctx context;
	openblack::ecs::reflection::BinaryWriter out(context);
	openblack::ecs::reflection::Save(out, dialogue);
	std::vector<uint8_t> synced;
	size_t next = 0;
	for (const auto& [start, end] : out.PresentationRanges())
	{
		synced.insert(synced.end(), out.Bytes().begin() + static_cast<std::ptrdiff_t>(next),
		              out.Bytes().begin() + static_cast<std::ptrdiff_t>(start));
		next = end;
	}
	synced.insert(synced.end(), out.Bytes().begin() + static_cast<std::ptrdiff_t>(next), out.Bytes().end());
	return synced;
}
} // namespace

TEST(DialogueText, TheFramesChangeOnlyThePresentationPartsOfTheSave)
{
	Fixture f;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	ASSERT_TRUE(dialogue.RunText(false, 10, 1));
	const auto savedBytes = SavedBytes(dialogue);
	const auto syncedBytes = SyncedBytes(dialogue);

	// The slide of the newest text, the "Continue" cue and the control icons move on in the frames
	dialogue.Update(100.0f);
	dialogue.AdvanceClickCue(0.25f);
	dialogue.AdvanceControlIcons(0.25f);
	EXPECT_NE(SavedBytes(dialogue), savedBytes);
	EXPECT_EQ(SyncedBytes(dialogue), syncedBytes);

	// A click at the turn changes the synced part
	f.turn += 20;
	dialogue.ProcessClick(true, false);
	EXPECT_FALSE(dialogue.IsWaitingForClick());
	EXPECT_NE(SyncedBytes(dialogue), syncedBytes);
}

TEST(DialogueText, TheScreenOfTheComputerChangesOnlyThePresentationPartsOfTheSave)
{
	// A game server has no screen, and each client has its own screen
	Fixture small;
	Fixture large;
	large.screenHeight = 1440;
	for (auto* f : {&small, &large})
	{
		f->texts[10] = {.text = u"one two three"};
	}
	auto first = small.Make();
	auto second = large.Make();
	ASSERT_TRUE(first.RunText(false, 10, 1));
	ASSERT_TRUE(second.RunText(false, 10, 1));
	EXPECT_NE(first.GetDisplay().GetBaseLineHeight(), second.GetDisplay().GetBaseLineHeight());
	EXPECT_NE(SavedBytes(first), SavedBytes(second));
	EXPECT_EQ(SyncedBytes(first), SyncedBytes(second));
}

TEST(DialogueText, ALoadGivesBackThePresentationPartsOfTheSave)
{
	Fixture f;
	f.texts[10] = {.text = u"one two three"};
	auto dialogue = f.Make();
	ASSERT_TRUE(dialogue.RunText(false, 10, 1));
	dialogue.Update(100.0f);
	dialogue.AdvanceClickCue(0.25f);
	dialogue.AdvanceControlIcons(0.25f);
	const auto savedBytes = SavedBytes(dialogue);

	auto loaded = f.Make();
	const entt::meta_ctx context;
	const openblack::ecs::reflection::EntityRemap identity;
	openblack::ecs::reflection::BinaryReader in(context, savedBytes, identity);
	openblack::ecs::reflection::Load(in, loaded);
	ASSERT_FALSE(in.Failed());
	EXPECT_EQ(in.Remaining(), 0u);
	EXPECT_EQ(SavedBytes(loaded), savedBytes);
	EXPECT_FLOAT_EQ(loaded.GetDisplay().GetAnimation(), dialogue.GetDisplay().GetAnimation());
	EXPECT_EQ(loaded.GetClickCueShare(), dialogue.GetClickCueShare());
}

TEST(DialogueText, TheTempleTurnsTakeTheClickOnlyInTheTempleOfAGameAlone)
{
	EXPECT_FALSE(TempleTurnsTakeTheClick({}));
	EXPECT_TRUE(TempleTurnsTakeTheClick({.inTemple = true}));
	// The player goes in after this frame: the world's turns stop before the next turn
	EXPECT_TRUE(TempleTurnsTakeTheClick({.templeGoesIn = true}));
	// A network game does not stop the world's turns in the temple
	EXPECT_FALSE(TempleTurnsTakeTheClick({.networkGame = true, .inTemple = true}));
	EXPECT_FALSE(TempleTurnsTakeTheClick({.networkGame = true, .templeGoesIn = true}));
}

TEST(DialogueText, TheNewestTextStopsSlidingInWhileAVideoPlays)
{
	// Outside the temple the slide-in goes by the game's time, inside it by the real time
	EXPECT_EQ(SlideInMilliseconds({.gameMs = 40, .realMs = 25}), 40u);
	EXPECT_EQ(SlideInMilliseconds({.gameMs = 40, .realMs = 25, .inTemple = true}), 25u);
	// The game does not draw the texts while a video plays, and the slide-in moves only as they are drawn
	EXPECT_EQ(SlideInMilliseconds({.gameMs = 40, .realMs = 25, .videoPlaying = true}), 0u);
	EXPECT_EQ(SlideInMilliseconds({.gameMs = 40, .realMs = 25, .inTemple = true, .videoPlaying = true}), 0u);
}
