/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "3D/TempleToolTips.h"
#include "Gui/ToolTips.h"

using namespace openblack;
using namespace openblack::gui;

namespace
{
constexpr uint32_t k_Move = 0xE7E - 0xE73;
constexpr uint32_t k_ZoomIn = 0xE75 - 0xE73;
constexpr uint32_t k_Scroll = 0xEE2 - 0xE73;
constexpr uint32_t k_ZoomOut = 0xE8B - 0xE73;
constexpr uint32_t k_WorldRoom = 0xE9B - 0xE73;
constexpr uint32_t k_Stat = 20;
constexpr uint32_t k_OtherStat = 21;

/// Most tooltips' info, and one stat that matters more
std::array<ToolTipInfo, ToolTips::k_Count> Info()
{
	std::array<ToolTipInfo, ToolTips::k_Count> info {};
	info.fill({.priority = 0.5f, .displayTime = 1.0f, .displayTimeAfterFocus = 0.0f});
	info.at(k_Stat) = {.priority = 0.9f, .displayTime = 1.0f, .displayTimeAfterFocus = 1.0f};
	info.at(k_OtherStat) = {.priority = 0.9f, .displayTime = 1.0f, .displayTimeAfterFocus = 0.0f};
	return info;
}

/// Turns of a tooltip submitted, a frame of a tenth of a second each
void Show(ToolTips& toolTips, uint32_t index, int turns, ToolTipAction action = ToolTipAction::Select)
{
	for (int i = 0; i < turns; ++i)
	{
		toolTips.Submit(index, action, ToolTipArrows::k_None);
		toolTips.ProcessTurn();
		toolTips.Update(0.1f);
	}
}
} // namespace

TEST(ToolTips, NamesTheirTexts)
{
	EXPECT_EQ(ToolTips::TextName(0), "HELP_TEXT_TOOLTIP_01");
	EXPECT_EQ(ToolTips::TextName(k_Move), "HELP_TEXT_TOOLTIP_12");
	EXPECT_EQ(ToolTips::TextName(0xEED - 0xE73), "HELP_TEXT_TOOLTIP_123");
}

TEST(ToolTips, FadeInOverOneMoreSecondEachTimeShown)
{
	ToolTips toolTips(Info());
	Show(toolTips, k_Move, 5);
	ASSERT_TRUE(toolTips.GetShown().has_value());
	EXPECT_EQ(toolTips.GetShown()->index, k_Move);
	EXPECT_NEAR(toolTips.GetShown()->alpha, 0.5f, 1e-4f);

	// Not submitted, it ends at once
	toolTips.ProcessTurn();
	EXPECT_FALSE(toolTips.GetShown().has_value());

	// The second time it takes two seconds
	Show(toolTips, k_Move, 5);
	EXPECT_NEAR(toolTips.GetShown()->alpha, 0.25f, 1e-4f);
}

TEST(ToolTips, FadeInTakesAtMostEightySeconds)
{
	ToolTips toolTips(Info());
	for (int i = 0; i < 100; ++i)
	{
		Show(toolTips, k_Move, 1);
		toolTips.ProcessTurn();
	}
	// Shown a hundred times, it still fades in over 80 seconds: a tenth of a second is an 800th of the way
	Show(toolTips, k_Move, 1);
	EXPECT_NEAR(toolTips.GetShown()->alpha, 0.1f / 80.0f, 1e-6f);
}

TEST(ToolTips, ImportantOnesShowAtOnceHoweverOftenShown)
{
	// A village centre's belief and population, both stats, take turns a second each for as long as the hand is over it
	constexpr uint32_t k_Population = k_Stat + 1;
	auto info = Info();
	info.at(k_Stat).displayTimeAfterFocus = 0.0f;
	info.at(k_Population) = info.at(k_Stat);
	ToolTips toolTips(info);
	for (int second = 0; second < 300; ++second)
	{
		for (int turn = 0; turn < 25; ++turn)
		{
			toolTips.Submit(k_Stat, ToolTipAction::None, ToolTipArrows::k_None);
			toolTips.Submit(k_Population, ToolTipAction::None, ToolTipArrows::k_None);
			toolTips.ProcessTurn();
			toolTips.Update(0.04f);
			ASSERT_TRUE(toolTips.GetShown().has_value());
			ASSERT_EQ(toolTips.GetShown()->alpha, 1.0f) << second << " " << turn;
		}
	}
}

TEST(ToolTips, FadeOutOnceReadAtTheIntelligentLevel)
{
	ToolTips toolTips(Info());
	// In after a second, then shown for the rest of its 25 turns, then out over a second
	Show(toolTips, k_Move, 25);
	EXPECT_NEAR(toolTips.GetShown()->alpha, 1.0f, 1e-4f);
	Show(toolTips, k_Move, 5);
	EXPECT_NEAR(toolTips.GetShown()->alpha, 0.5f, 0.11f);
	Show(toolTips, k_Move, 10);
	ASSERT_TRUE(toolTips.GetShown().has_value());
	EXPECT_EQ(toolTips.GetShown()->alpha, 0.0f);
}

TEST(ToolTips, ShowAtOnceAndStayAtTheAllLevel)
{
	ToolTips toolTips(Info());
	toolTips.SetLevel(ToolTipLevel::All);
	Show(toolTips, k_Move, 1);
	EXPECT_EQ(toolTips.GetShown()->alpha, 1.0f);
	Show(toolTips, k_Move, 60);
	EXPECT_EQ(toolTips.GetShown()->alpha, 1.0f);
}

TEST(ToolTips, ShowOnlyTheImportantAtTheMinimumLevel)
{
	ToolTips toolTips(Info());
	toolTips.SetLevel(ToolTipLevel::Minimum);
	Show(toolTips, k_Move, 3);
	EXPECT_FALSE(toolTips.GetShown().has_value());
	Show(toolTips, k_Stat, 3);
	ASSERT_TRUE(toolTips.GetShown().has_value());
	EXPECT_EQ(toolTips.GetShown()->alpha, 1.0f);
}

TEST(ToolTips, KeepOthersOffForTheirDisplayTime)
{
	ToolTips toolTips(Info());
	Show(toolTips, k_Move, 2);
	// Another can't take over while the first is being shown, which then ends, and it shows from the next turn
	Show(toolTips, k_ZoomIn, 1);
	EXPECT_FALSE(toolTips.GetShown().has_value());
	Show(toolTips, k_ZoomIn, 1);
	ASSERT_TRUE(toolTips.GetShown().has_value());
	EXPECT_EQ(toolTips.GetShown()->index, k_ZoomIn);
}

TEST(ToolTips, DisplayTimeRunsOnlyWhileItIsAllowedTo)
{
	// Shown well past its display time, a tooltip still keeps another off while its time isn't running, and gives way
	// once it is
	const auto showMoveThenAsk = [](bool displayTimeRuns) {
		ToolTips toolTips(Info());
		for (int i = 0; i < 40; ++i)
		{
			toolTips.Submit(k_Move, ToolTipAction::Select, ToolTipArrows::k_None);
			toolTips.ProcessTurn(displayTimeRuns);
			toolTips.Update(0.1f);
		}
		toolTips.Submit(k_ZoomIn, ToolTipAction::Select, ToolTipArrows::k_None);
		toolTips.Submit(k_Move, ToolTipAction::Select, ToolTipArrows::k_None);
		toolTips.ProcessTurn(displayTimeRuns);
		return toolTips.GetShown();
	};
	const auto held = showMoveThenAsk(false);
	ASSERT_TRUE(held.has_value());
	EXPECT_EQ(held->index, k_Move);
	const auto running = showMoveThenAsk(true);
	ASSERT_TRUE(running.has_value());
	EXPECT_EQ(running->index, k_ZoomIn);
}

TEST(ToolTips, OneSecondOfDisplayTimeHoldsForTwoAndAHalfSecondsOfTurns)
{
	ToolTips toolTips(Info());
	// Display time counts 25 game turns a second and turns come 10 a second, so a 1 s tooltip holds for 2.5 s
	for (int turn = 0; turn < 25; ++turn)
	{
		toolTips.Submit(k_Move, ToolTipAction::Select, ToolTipArrows::k_None);
		toolTips.Submit(k_ZoomIn, ToolTipAction::Select, ToolTipArrows::k_None);
		toolTips.ProcessTurn();
		ASSERT_TRUE(toolTips.GetShown().has_value()) << turn;
		ASSERT_EQ(toolTips.GetShown()->index, k_Move) << turn;
	}
	toolTips.Submit(k_Move, ToolTipAction::Select, ToolTipArrows::k_None);
	toolTips.Submit(k_ZoomIn, ToolTipAction::Select, ToolTipArrows::k_None);
	toolTips.ProcessTurn();
	ASSERT_TRUE(toolTips.GetShown().has_value());
	EXPECT_EQ(toolTips.GetShown()->index, k_ZoomIn);
}

TEST(ToolTips, TwoStatsSubmittedTogetherTakeTurnsAndKeepTheirOwnNumbers)
{
	// As a village centre submits its belief then its population every turn: the first shows for its display time
	// with its own number, then the second takes over with its own, and so on
	ToolTips toolTips(Info());
	const auto turn = [&toolTips] {
		toolTips.SubmitNumbered(k_Stat, ToolTipAction::None, -12.0, std::nullopt);
		toolTips.SubmitNumbered(k_OtherStat, ToolTipAction::None, 7.0, 30.0);
		toolTips.ProcessTurn();
		toolTips.Update(0.1f);
	};
	const int displayTurns = static_cast<int>(ToolTips::k_TurnsPerSecond);
	for (int i = 0; i < displayTurns; ++i)
	{
		turn();
		const auto shown = toolTips.GetShown();
		ASSERT_TRUE(shown.has_value()) << i;
		EXPECT_EQ(shown->index, k_Stat) << i;
		ASSERT_TRUE(shown->number.has_value()) << i;
		EXPECT_DOUBLE_EQ(*shown->number, -12.0) << i;
		EXPECT_FALSE(shown->second.has_value()) << i;
	}
	turn();
	auto shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_EQ(shown->index, k_OtherStat);
	ASSERT_TRUE(shown->number.has_value());
	EXPECT_DOUBLE_EQ(*shown->number, 7.0);
	ASSERT_TRUE(shown->second.has_value());
	EXPECT_DOUBLE_EQ(*shown->second, 30.0);
	for (int i = 0; i < displayTurns; ++i)
	{
		turn();
	}
	shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_EQ(shown->index, k_Stat);
	EXPECT_DOUBLE_EQ(*shown->number, -12.0);
}

TEST(ToolTips, LingerAfterFocusWhenTheirInfoSaysSo)
{
	ToolTips toolTips(Info());
	Show(toolTips, k_Stat, 2);
	for (int i = 0; i < 25; ++i)
	{
		toolTips.ProcessTurn();
		ASSERT_TRUE(toolTips.GetShown().has_value()) << i;
	}
	toolTips.ProcessTurn();
	EXPECT_FALSE(toolTips.GetShown().has_value());
}

TEST(TempleToolTips, MainRoomMovesZoomsAndLeadsThroughDoors)
{
	TempleToolTip toolTip = k_FirstTempleToolTip;
	TempleToolTipInput input {.room = TempleRoom::Main, .inControl = true};
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_Move);
	EXPECT_EQ(toolTip.arrows, ToolTipArrows::k_All);

	input.overPool = true;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_ZoomIn);
	EXPECT_EQ(toolTip.arrows, ToolTipArrows::k_None);

	input.overPool = false;
	input.hoveredDoor = 1;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, 0xE99 - 0xE73);
	// The scroll's wall leaves Move
	input.hoveredDoor = 6;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_Move);
}

TEST(TempleToolTips, ScrollsZoomInScrollAndZoomOut)
{
	const std::array scrolls = {TempleScrolls::Control {.subMesh = 9, .focused = true}};
	TempleToolTip toolTip = k_FirstTempleToolTip;
	TempleToolTipInput input {.room = TempleRoom::Challenge, .inControl = true, .hoveredSubMesh = 9, .scrolls = scrolls};
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, 0xEE5 - 0xE73);

	input.zoom = 1.0f;
	input.lookingAtScroll = true;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_Scroll);
	EXPECT_EQ(toolTip.arrows, ToolTipArrows::k_UpDown);

	input.hoveredSubMesh = std::nullopt;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_ZoomOut);
}

TEST(TempleToolTips, CreatureRoomKeepsTheScrollsArrows)
{
	const std::array scrolls = {TempleScrolls::Control {.subMesh = 3, .focused = false},
	                            TempleScrolls::Control {.subMesh = 4, .focused = true}};
	TempleToolTip toolTip = k_FirstTempleToolTip;
	TempleToolTipInput input {.room = TempleRoom::CreatureCave, .inControl = true, .scrolls = scrolls};
	// An unfocused scroll hovered shows its title, which isn't a tooltip
	input.hoveredSubMesh = 3;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_FALSE(toolTip.index.has_value());

	input.hoveredSubMesh = 4;
	input.zoom = 1.0f;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_Scroll);

	// Moving off, the arrows stay up and down
	input.hoveredSubMesh = std::nullopt;
	input.zoom = 0.0f;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_Move);
	EXPECT_EQ(toolTip.arrows, ToolTipArrows::k_UpDown);

	input.overWayBack = true;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_WorldRoom);
}

TEST(TempleToolTips, CreatureRoomTargets)
{
	constexpr uint32_t k_ExitTemple = 0xE98 - 0xE73;
	TempleToolTip toolTip = k_FirstTempleToolTip;
	TempleToolTipInput input {.room = TempleRoom::CreatureCave, .inControl = true};
	input.caveTarget = CreatureCaveTargets::Target::Exit;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_ExitTemple);

	input.caveTarget = CreatureCaveTargets::Target::Belts;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_ZoomIn);

	// Zoomed to one, the camera zooms back wherever the cursor is
	input.zoomingToCaveTarget = true;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_ZoomOut);
	input.caveTarget = std::nullopt;
	UpdateTempleToolTip(toolTip, input);
	EXPECT_EQ(toolTip.index, k_ZoomOut);
}

TEST(TempleToolTips, NoneOnTheWayIn)
{
	TempleToolTip toolTip = k_FirstTempleToolTip;
	UpdateTempleToolTip(toolTip, {.room = TempleRoom::Main, .inControl = false});
	EXPECT_FALSE(toolTip.index.has_value());
	EXPECT_EQ(toolTip.action, ToolTipAction::None);
	// The options room leaves it so
	UpdateTempleToolTip(toolTip, {.room = TempleRoom::Options, .inControl = true});
	EXPECT_FALSE(toolTip.index.has_value());
}

TEST(TempleToolTips, SubmitTheRoomsToolTipWithNoBoxActive)
{
	const TempleToolTip chosen {.index = 0xE96 - 0xE73, .action = ToolTipAction::Select, .arrows = ToolTipArrows::k_None};
	const auto submitted = TempleToolTipToSubmit(chosen, false);
	ASSERT_TRUE(submitted.has_value());
	EXPECT_EQ(submitted->index, chosen.index);
	EXPECT_EQ(submitted->action, chosen.action);
	EXPECT_EQ(submitted->arrows, chosen.arrows);
}

TEST(TempleToolTips, SubmitNoneWhileAFrontEndBoxIsActive)
{
	// A question of the save game room, or the buttons of the story history, are up: the room's tooltip does not show
	const TempleToolTip chosen {.index = 0xE7E - 0xE73, .action = ToolTipAction::Select, .arrows = ToolTipArrows::k_All};
	EXPECT_FALSE(TempleToolTipToSubmit(chosen, true).has_value());
}

TEST(TempleToolTips, SubmitNoneWhenTheRoomsChoseNone)
{
	const TempleToolTip chosen {.index = std::nullopt, .action = ToolTipAction::None, .arrows = ToolTipArrows::k_None};
	EXPECT_FALSE(TempleToolTipToSubmit(chosen, false).has_value());
}

TEST(TempleToolTips, TheShownToolTipLingersAndThenGoesUnderABox)
{
	// The world's scroll tells of the world, and then a box of the front end becomes active
	ToolTips toolTips(Info());
	const TempleToolTip chosen {.index = k_Stat, .action = ToolTipAction::Select, .arrows = ToolTipArrows::k_None};
	const auto turn = [&toolTips, &chosen](bool boxActive) {
		if (const auto submitted = TempleToolTipToSubmit(chosen, boxActive); submitted.has_value())
		{
			toolTips.Submit(*submitted->index, submitted->action, submitted->arrows);
		}
		toolTips.ProcessTurn();
	};
	turn(false);
	turn(false);
	for (int i = 0; i < 25; ++i)
	{
		turn(true);
		ASSERT_TRUE(toolTips.GetShown().has_value()) << i;
	}
	turn(true);
	EXPECT_FALSE(toolTips.GetShown().has_value());
}

TEST(ToolTips, AChargeComesAfterTheWordsOfAForcedTooltip)
{
	ToolTips toolTips(Info());
	toolTips.ForceWithCharge(k_Move, 45.0f);
	toolTips.ProcessTurn();
	toolTips.Update(0.1f);
	auto shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_EQ(shown->index, k_Move);
	EXPECT_EQ(shown->action, ToolTipAction::None);
	EXPECT_TRUE(shown->chargeAfterWords);
	ASSERT_TRUE(shown->number.has_value());
	EXPECT_EQ(*shown->number, 45.0);
	// A charge that goes back to zero leaves only the words
	toolTips.ForceWithCharge(k_Move, std::nullopt);
	toolTips.ProcessTurn();
	shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_FALSE(shown->chargeAfterWords);
	EXPECT_FALSE(shown->number.has_value());
}

namespace
{
constexpr uint32_t k_GotBelief = 110;
constexpr uint32_t k_HeldAmount = 119;
constexpr uint32_t k_Stored = 134;

/// The priorities of the store, the amount in the hand and the belief that the towns got, as the game's info gives them
std::array<ToolTipInfo, ToolTips::k_Count> AmountInfo()
{
	auto info = Info();
	info.at(k_GotBelief) = {.priority = 0.5f, .displayTime = 2.0f, .displayTimeAfterFocus = 1.0f};
	info.at(k_HeldAmount) = {.priority = 0.925f, .displayTime = 1.0f, .displayTimeAfterFocus = 0.5f};
	info.at(k_Stored) = {.priority = 0.9f, .displayTime = 1.0f, .displayTimeAfterFocus = 0.0f};
	return info;
}
} // namespace

TEST(ToolTips, AForcedTooltipThatDoesNotShowKeepsTheNumbersOfTheStore)
{
	ToolTips toolTips(AmountInfo());
	toolTips.SubmitNumbered(k_Stored, ToolTipAction::None, 5.0, 120.0);
	toolTips.ProcessTurn();
	toolTips.Update(0.1f);
	// The belief that the towns got has a lower priority, so it does not show
	toolTips.Force(k_GotBelief, 12.0f);
	toolTips.ForceWithCharge(k_Move, 45.0f);
	toolTips.Update(0.1f);
	const auto shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_EQ(shown->index, k_Stored);
	ASSERT_TRUE(shown->number.has_value());
	EXPECT_EQ(*shown->number, 5.0);
	ASSERT_TRUE(shown->second.has_value());
	EXPECT_EQ(*shown->second, 120.0);
	EXPECT_FALSE(shown->chargeAfterWords);
}

TEST(ToolTips, TheAmountShowsTheLatestForcedNumber)
{
	ToolTips toolTips(AmountInfo());
	toolTips.Force(k_HeldAmount, 41.0f);
	toolTips.ProcessTurn();
	toolTips.Update(0.1f);
	auto shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_EQ(shown->index, k_HeldAmount);
	ASSERT_TRUE(shown->number.has_value());
	EXPECT_EQ(*shown->number, 41.0);
	// The forced number of the belief changes the one number of all the forced tooltips, also when it does not show
	toolTips.Force(k_GotBelief, 12.0f);
	shown = toolTips.GetShown();
	ASSERT_TRUE(shown.has_value());
	EXPECT_EQ(shown->index, k_HeldAmount);
	ASSERT_TRUE(shown->number.has_value());
	EXPECT_EQ(*shown->number, 12.0);
}

TEST(ToolTips, OnlyTheForcedTooltipsOfTheGameTakeTheForcedNumber)
{
	EXPECT_TRUE(ToolTips::TakesForcedNumber(47));
	EXPECT_TRUE(ToolTips::TakesForcedNumber(k_GotBelief));
	EXPECT_TRUE(ToolTips::TakesForcedNumber(k_HeldAmount));
	EXPECT_TRUE(ToolTips::TakesForcedNumber(120));
	EXPECT_FALSE(ToolTips::TakesForcedNumber(k_Stored));
	EXPECT_FALSE(ToolTips::TakesForcedNumber(138));
	EXPECT_FALSE(ToolTips::TakesForcedNumber(139));
}

namespace
{
constexpr uint32_t k_AttachLeash = 0xEA4 - 0xE73;
constexpr uint32_t k_LeashName = 0xEC8 - 0xE73;
constexpr uint32_t k_Tap = 0xE7A - 0xE73;

/// The tip of the leash and the tip of the thing under the hand, in this order, in each turn, as the hand submits them
std::vector<uint32_t> ShownWithTheLeash(ToolTips& toolTips, uint32_t other, int turns)
{
	std::vector<uint32_t> shown;
	for (int i = 0; i < turns; ++i)
	{
		toolTips.Submit(k_AttachLeash, ToolTipAction::Apply, ToolTipArrows::k_None);
		toolTips.Submit(other, ToolTipAction::Apply, ToolTipArrows::k_None);
		toolTips.ProcessTurn();
		toolTips.Update(0.1f);
		shown.push_back(toolTips.GetShown().has_value() ? toolTips.GetShown()->index : ToolTips::k_Count);
	}
	return shown;
}
} // namespace

// Over a leash on the temple, the tip of the leash comes first and the name of the leash after it. The name has a
// higher priority, so it shows when the display time of the tip of the leash ends, and then it stays.
TEST(ToolTips, AHigherTipAfterTheLeashTipShowsWhenTheLeashTipEnds)
{
	auto info = Info();
	info.at(k_LeashName) = {.priority = 0.6f, .displayTime = 1.0f, .displayTimeAfterFocus = 0.0f};
	ToolTips toolTips(info);
	const auto shown = ShownWithTheLeash(toolTips, k_LeashName, 100);
	EXPECT_EQ(shown.front(), k_AttachLeash);
	EXPECT_EQ(shown.back(), k_LeashName);
	// After the name shows, the tip of the leash does not come back
	const auto first = std::ranges::find(shown, k_LeashName);
	ASSERT_NE(first, shown.end());
	EXPECT_TRUE(std::all_of(first, shown.end(), [](uint32_t index) { return index == k_LeashName; }));
}

// Over a thing whose tip has the same priority as the tip of the leash, the two tips show in turns
TEST(ToolTips, AnEqualTipAfterTheLeashTipTakesTurnsWithIt)
{
	ToolTips toolTips(Info());
	const auto shown = ShownWithTheLeash(toolTips, k_Tap, 200);
	EXPECT_EQ(shown.front(), k_AttachLeash);
	const auto changes = std::ranges::count_if(
	    shown.begin() + 1, shown.end(), [&shown, i = size_t {0}](uint32_t index) mutable { return index != shown.at(i++); });
	EXPECT_GE(changes, 3);
	EXPECT_NE(std::ranges::find(shown, k_Tap), shown.end());
}
