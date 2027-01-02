/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstring>

#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include <HNDFile.h>
#include <gtest/gtest.h>

#include "Hand/HandDemo.h"
#include "Hand/HandGrabRules.h"

using namespace openblack;
using namespace openblack::hand_demo;

namespace
{
/// A record's bytes as the game writes them
std::array<uint8_t, hnd::k_RecordSize> RecordBytes(uint32_t message, float cursorX, float cursorY, uint32_t trigger,
                                                   uint32_t time)
{
	std::array<uint8_t, hnd::k_RecordSize> bytes {};
	const auto put = [&bytes](size_t offset, auto value) { std::memcpy(bytes.data() + offset, &value, sizeof(value)); };
	put(0x00, message);
	put(0x04, 1.5f);
	put(0x34, cursorX);
	put(0x38, cursorY);
	put(0x3C, 1867.5f);
	put(0x40, 54.5f);
	put(0x44, 2539.0f);
	put(0x48, 1914.0f);
	put(0x4C, 29.5f);
	put(0x50, 2509.0f);
	put(0x54, 0x202u);
	put(0x58, 1.25f);
	put(0x5C, trigger);
	put(0x60, time);
	put(0x64, 3.5f);
	put(0x68, int32_t {0x10000});
	put(0x6C, int32_t {-0x20000});
	put(0x70, 7.0f);
	put(0x74, 16u);
	put(0x78, 5u);
	return bytes;
}

/// Records every 10 ms from a time, the marks at the given ones
std::vector<hnd::HNDRecord> Records(size_t count, uint32_t from, std::vector<size_t> triggers = {})
{
	std::vector<hnd::HNDRecord> records(count);
	for (size_t i = 0; i < count; ++i)
	{
		records[i].time = from + static_cast<uint32_t>(i * 10);
		records[i].hints = 7;
		records[i].trigger = std::ranges::find(triggers, i) != triggers.end() ? 1 : 0;
	}
	return records;
}
} // namespace

TEST(HandDemoFile, ReadsItsRecords)
{
	const auto first = RecordBytes(0, 0.25f, 0.75f, 0, 1000);
	const auto second = RecordBytes(3, 0.5f, 0.5f, 1, 1030);
	std::vector<uint8_t> bytes(first.begin(), first.end());
	bytes.insert(bytes.end(), second.begin(), second.end());
	hnd::HNDFile file;
	ASSERT_EQ(file.Open(bytes), hnd::HNDResult::Success);
	ASSERT_EQ(file.records.size(), 2u);
	const auto& move = file.records[0];
	EXPECT_EQ(move.message, hnd::HNDMessage::Move);
	EXPECT_FLOAT_EQ(move.heldPlacement[0], 1.5f);
	EXPECT_FLOAT_EQ(move.cursor[0], 0.25f);
	EXPECT_FLOAT_EQ(move.cursor[1], 0.75f);
	EXPECT_FLOAT_EQ(move.cameraPosition[1], 54.5f);
	EXPECT_FLOAT_EQ(move.cameraFocus[2], 2509.0f);
	EXPECT_EQ(move.hints, 0x202u);
	EXPECT_FLOAT_EQ(move.hintValue, 1.25f);
	EXPECT_EQ(move.trigger, 0u);
	EXPECT_EQ(move.time, 1000u);
	const auto& press = file.records[1];
	EXPECT_EQ(press.message, hnd::HNDMessage::ActionButtonDown);
	EXPECT_EQ(press.trigger, 1u);
	EXPECT_FLOAT_EQ(press.objectDistance, 3.5f);
	EXPECT_EQ(press.objectPosition.x, 0x10000);
	EXPECT_EQ(press.objectPosition.z, -0x20000);
	EXPECT_FLOAT_EQ(press.objectPosition.altitude, 7.0f);
	EXPECT_EQ(press.objectType, 16u);
	EXPECT_EQ(press.objectSubtype, 5u);
}

TEST(HandDemoFile, IsAWholeNumberOfRecords)
{
	std::vector<uint8_t> bytes(hnd::k_RecordSize + 3);
	hnd::HNDFile file;
	EXPECT_EQ(file.Open(bytes), hnd::HNDResult::ErrPartialRecord);
	EXPECT_EQ(file.Open(std::span<const uint8_t> {}), hnd::HNDResult::Success);
	EXPECT_TRUE(file.records.empty());
}

TEST(HandDemo, GameTimeCountsHundredthsOfATurn)
{
	EXPECT_EQ(GameHundredths(12, 0.0f), 1200u);
	EXPECT_EQ(GameHundredths(12, 0.456f), 1245u);
	// Never a whole turn into one
	EXPECT_EQ(GameHundredths(12, 1.0f), 1299u);
}

TEST(HandDemo, TheCursorIsDownThePictureBetweenTheBars)
{
	const std::array cursor {0.5f, 0.25f};
	// No bars: the whole screen
	EXPECT_EQ(CursorPixel(cursor, {1280, 960}, 0.0f), glm::ivec2(640, 240));
	// Bars all the way in: 1280 by 720 between bars of 120
	EXPECT_EQ(CursorPixel(cursor, {1280, 960}, 1.0f), glm::ivec2(640, 300));
	const std::array corner {0.0f, 1.0f};
	EXPECT_EQ(CursorPixel(corner, {1280, 960}, 1.0f), glm::ivec2(0, 840));
	// A screen narrower than 4:3 also takes the cursor across its whole width
	EXPECT_EQ(CursorPixel(cursor, {1280, 1024}, 0.0f), glm::ivec2(640, 256));
}

TEST(HandDemo, OnAWideScreenTheCursorIsInTheFourByThreeMiddle)
{
	// The 4:3 middle of a 3840 by 1200 screen is 1600 wide and starts 1120 from the left
	constexpr glm::ivec2 k_Margin {1120, 0};
	const std::array<std::array<float, 2>, 4> cursors {{{0.5f, 0.25f}, {0.0f, 1.0f}, {0.126f, 0.47f}, {1.0f, 0.0f}}};
	for (const auto& cursor : cursors)
	{
		for (const float bars : {0.0f, 0.5f, 1.0f})
		{
			EXPECT_EQ(CursorPixel(cursor, {3840, 1200}, bars), CursorPixel(cursor, {1600, 1200}, bars) + k_Margin);
		}
	}
	// A very wide screen: the bars are those of the 4:3 middle, so the cursor stays on the screen
	const std::array middle {0.5f, 0.25f};
	EXPECT_EQ(CursorPixel(middle, {5120, 1190}, 1.0f), glm::ivec2(2560, 372));
	const std::array corner {0.0f, 1.0f};
	EXPECT_EQ(CursorPixel(corner, {5120, 1190}, 1.0f), glm::ivec2(1767, 1042));
}

TEST(HandDemo, TheFirstRecordPlaysAtOnceAndTheRestByTheirTimes)
{
	const auto records = Records(5, 5000);
	std::vector<Played> played;
	Playback playback(records, 100, played);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].record, records.data());
	bool trigger = false;
	played.clear();
	// 25 hundredths later: the records of 10 and 20
	EXPECT_TRUE(playback.Advance(125, false, trigger, played));
	ASSERT_EQ(played.size(), 2u);
	EXPECT_EQ(played[1].record, &records[2]);
	played.clear();
	// A slow frame catches up, and the last record ends it
	EXPECT_FALSE(playback.Advance(500, false, trigger, played));
	EXPECT_EQ(played.size(), 2u);
	EXPECT_TRUE(playback.Ended());
}

TEST(HandDemo, AMarkHoldsTheRestUntilTheScriptReadsIt)
{
	const auto records = Records(5, 0, {1});
	std::vector<Played> played;
	Playback playback(records, 0, played);
	bool trigger = false;
	played.clear();
	playback.Advance(10, true, trigger, played);
	EXPECT_TRUE(trigger);
	ASSERT_EQ(played.size(), 1u);
	played.clear();
	// Held while the mark stands, however long
	playback.Advance(1000, true, trigger, played);
	EXPECT_TRUE(played.empty());
	// Read: the rest keeps its pace from there
	trigger = false;
	playback.Advance(1000, true, trigger, played);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].record, &records[2]);
	played.clear();
	playback.Advance(1009, true, trigger, played);
	EXPECT_TRUE(played.empty());
	playback.Advance(1010, true, trigger, played);
	EXPECT_EQ(played.size(), 1u);
}

TEST(HandDemo, WithoutPauseAMarkIsOnlyNoted)
{
	const auto records = Records(4, 0, {1});
	std::vector<Played> played;
	Playback playback(records, 0, played);
	bool trigger = false;
	played.clear();
	playback.Advance(30, false, trigger, played);
	EXPECT_TRUE(trigger);
	EXPECT_EQ(played.size(), 3u);
}

namespace
{
/// Where the side of the turns of a demonstration is after each of the turns, with frames at the given hundredths into
/// each turn
std::vector<size_t> TurnSideWithFrames(const std::vector<hnd::HNDRecord>& records, std::vector<uint32_t> intoTurn)
{
	std::vector<Played> played;
	SplitPlayback playback(records, 100, true, played);
	bool trigger = false;
	std::vector<size_t> at;
	for (uint32_t turn = 2; turn < 8; ++turn)
	{
		// The scripts read the mark as soon as the turn reaches it
		playback.AdvanceTurn(turn * 100, trigger);
		if (std::exchange(trigger, false))
		{
			playback.MarkRead();
		}
		at.push_back(playback.TurnNext());
		for (const auto into : intoTurn)
		{
			played.clear();
			playback.AdvanceFrame((turn * 100) + into, played);
		}
	}
	return at;
}
} // namespace

TEST(HandDemoSplit, TheScriptsSeeTheTurnsAloneAtAnyFrameRate)
{
	const auto records = Records(40, 0, {12});
	const auto fast = TurnSideWithFrames(records, {7, 14, 21, 28, 35, 42, 49, 56, 63, 70, 77, 84, 91, 98});
	const auto slow = TurnSideWithFrames(records, {50});
	const auto none = TurnSideWithFrames(records, {});
	EXPECT_EQ(fast, slow);
	EXPECT_EQ(fast, none);
	// A turn plays the records of 10 hundredths each up to its own time; the mark of record 12 holds the next one until
	// the next turn
	EXPECT_EQ(fast, (std::vector<size_t> {11, 13, 24, 34, 40, 40}));
}

TEST(HandDemoSplit, TheFramesPlayByTheClockOfTheTurns)
{
	const auto records = Records(12, 5000);
	std::vector<Played> played;
	SplitPlayback playback(records, 300, false, played);
	ASSERT_EQ(played.size(), 1u);
	played.clear();
	// 25 hundredths into the turn after the start: the records of 10 and 20
	EXPECT_TRUE(playback.AdvanceFrame(325, played));
	EXPECT_EQ(played.size(), 2u);
	EXPECT_EQ(playback.FrameNext(), 3u);
	// The turns have not played them yet
	EXPECT_EQ(playback.TurnNext(), 1u);
	bool trigger = false;
	EXPECT_TRUE(playback.AdvanceTurn(400, trigger));
	EXPECT_EQ(playback.TurnNext(), 11u);
	EXPECT_FALSE(playback.TurnEnded());
	EXPECT_FALSE(playback.AdvanceTurn(500, trigger));
	EXPECT_TRUE(playback.TurnEnded());
}

// A recorded press of 150 ms is a tap, also when the clock of the turns and the time of the frames differ. The time of the
// pull is the time of the recording, thus the recorded let go always comes before the pull.
TEST(HandDemoSplit, TheLetGoOfARecordedTapComesBeforeThePull)
{
	constexpr size_t k_Press = 3;
	constexpr size_t k_LetGo = 18;
	const auto records = Records(22, 5000);
	ASSERT_EQ(records[k_LetGo].time - records[k_Press].time, 150u);
	for (const uint32_t frameMs : {1u, 4u, 7u, 10u, 16u, 17u, 33u, 50u})
	{
		for (uint32_t late = 0; late < frameMs; ++late)
		{
			std::vector<Played> played;
			SplitPlayback playback(records, 0, false, played);
			hand_grab::PullWait wait;
			bool pulls = false;
			bool pressFrame = true;
			for (uint32_t now = late; playback.FrameNext() <= k_LetGo; now += frameMs)
			{
				playback.AdvanceFrame(now, played);
				if (playback.FrameNext() <= k_Press || playback.FrameNext() > k_LetGo)
				{
					continue;
				}
				const auto heldMs = playback.FrameRecordedTime(now) - static_cast<int64_t>(records[k_Press].time);
				// The frames run ahead of the clock of the turns
				pulls |= hand_grab::AdvancePullWait(wait, static_cast<float>(frameMs + 2) / 1000.0f,
				                                    std::exchange(pressFrame, false), static_cast<float>(heldMs) / 1000.0f);
			}
			EXPECT_FALSE(pulls) << "frames of " << frameMs << " ms, " << late << " ms late";
		}
	}
}

TEST(HandDemoSplit, TheFramesHoldAtAMarkUntilTheScriptsReadIt)
{
	const auto records = Records(10, 0, {2});
	std::vector<Played> played;
	SplitPlayback playback(records, 100, true, played);
	played.clear();
	// The frames reach the mark before the turns do, and hold
	playback.AdvanceFrame(160, played);
	EXPECT_EQ(playback.FrameNext(), 3u);
	EXPECT_TRUE(playback.FrameHeld());
	played.clear();
	playback.AdvanceFrame(190, played);
	EXPECT_TRUE(played.empty());
	// The turn reaches the mark, and holds the record after it at the turn's time
	bool trigger = false;
	playback.AdvanceTurn(200, trigger);
	EXPECT_TRUE(trigger);
	EXPECT_EQ(playback.TurnNext(), 3u);
	playback.AdvanceFrame(200, played);
	EXPECT_TRUE(played.empty());
	// Read: the frames go on from the clock of the turn, the held record first, then by its pace
	playback.MarkRead();
	EXPECT_FALSE(playback.FrameHeld());
	playback.AdvanceFrame(205, played);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].record, &records[3]);
	played.clear();
	playback.AdvanceFrame(209, played);
	EXPECT_TRUE(played.empty());
	playback.AdvanceFrame(210, played);
	EXPECT_EQ(played.size(), 1u);
}

TEST(HandDemoSplit, ContinuesFromAPlaceAsIfItNeverStopped)
{
	const auto records = Records(60, 5000, {12, 30});
	std::vector<Played> played;
	SplitPlayback playback(records, 100, true, played);
	bool trigger = false;
	playback.AdvanceTurn(200, trigger);
	playback.AdvanceTurn(300, trigger);
	ASSERT_TRUE(trigger);
	ASSERT_EQ(playback.TurnNext(), 13u);

	// The save comes while the mark waits for the scripts
	SplitPlayback continued(records, playback.TurnPlace(), true, trigger);
	EXPECT_EQ(continued.FrameNext(), 13u);
	EXPECT_TRUE(continued.FrameHeld());
	bool continuedTrigger = trigger;
	for (uint32_t turn = 4; turn < 12; ++turn)
	{
		if (std::exchange(trigger, false))
		{
			playback.MarkRead();
		}
		if (std::exchange(continuedTrigger, false))
		{
			continued.MarkRead();
		}
		EXPECT_EQ(continued.AdvanceTurn(turn * 100, continuedTrigger), playback.AdvanceTurn(turn * 100, trigger));
		EXPECT_EQ(continued.TurnNext(), playback.TurnNext());
		EXPECT_EQ(continuedTrigger, trigger);
		played.clear();
		continued.AdvanceFrame((turn * 100) + 99, played);
		EXPECT_GE(continued.FrameNext(), continued.TurnNext());
	}
	EXPECT_TRUE(continued.TurnEnded());
}

TEST(HandDemoSplit, APlaceIsBetweenTheFirstRecordAndTheEnd)
{
	const auto records = Records(5, 0);
	EXPECT_FALSE(IsPlaceIn(records, {.next = 0}));
	EXPECT_TRUE(IsPlaceIn(records, {.next = 1}));
	EXPECT_TRUE(IsPlaceIn(records, {.next = 4}));
	EXPECT_FALSE(IsPlaceIn(records, {.next = 5}));
	EXPECT_FALSE(IsPlaceIn({}, {.next = 1}));
}

TEST(HandDemoSplit, APlaceShowsTheLastRecordAndTheButtonsHeld)
{
	auto records = Records(60, 0);
	records[10].message = hnd::HNDMessage::MoveButtonDown;
	records[40].message = hnd::HNDMessage::MoveButtonUp;
	const auto before = ShownAt(records, {.next = 10});
	EXPECT_EQ(before.last.record, &records[9]);
	EXPECT_EQ(before.last.hints, 0u);
	EXPECT_FALSE(before.held.move);
	const auto during = ShownAt(records, {.next = 30});
	EXPECT_EQ(during.last.record, &records[29]);
	EXPECT_EQ(during.last.hints, 7u);
	EXPECT_TRUE(during.held.move);
	EXPECT_FALSE(during.held.action);
	EXPECT_FALSE(ShownAt(records, {.next = 41}).held.move);
}

TEST(HandDemo, NoHintsNearEitherEnd)
{
	const auto records = Records(60, 0);
	std::vector<Played> played;
	Playback playback(records, 0, played);
	EXPECT_EQ(played[0].hints, 0u);
	bool trigger = false;
	played.clear();
	// One go up to the 30th record: counted from the second, the first of this go, all are near the start
	playback.Advance(290, false, trigger, played);
	ASSERT_EQ(played.size(), 29u);
	EXPECT_EQ(played.back().hints, 0u);
	played.clear();
	playback.Advance(300, false, trigger, played);
	ASSERT_EQ(played.size(), 1u);
	EXPECT_EQ(played[0].hints, 7u);
	played.clear();
	// The last twenty show none
	playback.Advance(400, false, trigger, played);
	playback.Advance(410, false, trigger, played);
	EXPECT_EQ(played.back().hints, 0u);
}

// A button's record gives the hand back the throw it was ready to make: its velocity is the first three numbers
TEST(HandDemo, ARecordCarriesTheThrowTheHandWasReadyToMake)
{
	hnd::HNDRecord record;
	record.heldPlacement = {73.9941f, 5.2013f, -52.1485f, 0.0f, 0.0f, 0.0f, 1966.6f, 17.5f, 2364.8f, 0.3f, 1.1f, -0.1f};
	EXPECT_EQ(hand_demo::RecordedThrowVelocity(record), glm::vec3(73.9941f, 5.2013f, -52.1485f));
}

TEST(HandDemoPlayback, AButtonIsHeldFromItsPressToItsRelease)
{
	HeldButtons held;
	held = AfterRecord(held, hnd::HNDMessage::MoveButtonDown);
	EXPECT_TRUE(held.move);
	EXPECT_FALSE(held.action);
	held = AfterRecord(held, hnd::HNDMessage::Move);
	EXPECT_TRUE(held.move);
	held = AfterRecord(held, hnd::HNDMessage::ActionButtonDown);
	EXPECT_TRUE(held.move);
	EXPECT_TRUE(held.action);
	held = AfterRecord(held, hnd::HNDMessage::MoveButtonUp);
	EXPECT_FALSE(held.move);
	EXPECT_TRUE(held.action);
	held = AfterRecord(held, hnd::HNDMessage::ActionButtonUp);
	EXPECT_FALSE(held.action);
}

namespace
{
/// A recorded press on the storage pit, as the wood lesson's recording has one: type 16 (a store), subtype 5, a little
/// over 1830 by 2642 metres
hnd::HNDRecord PressOnStore()
{
	hnd::HNDRecord record;
	record.message = hnd::HNDMessage::ActionButtonDown;
	record.objectType = static_cast<uint32_t>(script::ObjectType::Store);
	record.objectSubtype = 5;
	record.objectPosition = {.x = map_coords::ToFixed(1830.0f), .z = map_coords::ToFixed(2642.0f), .altitude = 0.0f};
	record.objectDistance = 40.0f;
	return record;
}

map_coords::MapCoords At(float x, float z)
{
	return map_coords::FromMetres({x, z});
}

ecs::script_find::Kind Store(uint32_t subtype)
{
	return {.type = script::ObjectType::Store, .subtype = subtype};
}
} // namespace

TEST(HandDemo, OnlyTheActionButtonAndTheUnusedMessageRetarget)
{
	EXPECT_TRUE(ClickCanRetarget(hnd::HNDMessage::ActionButtonDown));
	EXPECT_TRUE(ClickCanRetarget(hnd::HNDMessage::ActionButtonUp));
	EXPECT_TRUE(ClickCanRetarget(hnd::HNDMessage::Other));
	EXPECT_FALSE(ClickCanRetarget(hnd::HNDMessage::Move));
	EXPECT_FALSE(ClickCanRetarget(hnd::HNDMessage::MoveButtonDown));
	EXPECT_FALSE(ClickCanRetarget(hnd::HNDMessage::MoveButtonUp));
	EXPECT_FALSE(ClickCanRetarget(hnd::HNDMessage::DoubleClick));
}

TEST(HandDemo, AClickRecordedOnNothingLandsOnNothing)
{
	hnd::HNDRecord record;
	record.message = hnd::HNDMessage::ActionButtonDown;
	record.objectSubtype = hnd::k_NoObject;
	const ThingUnderHand under {.kind = Store(5), .at = At(1830.0f, 2642.0f)};
	EXPECT_EQ(TargetOfClick(record, under), ClickTarget::NoThing);
	EXPECT_EQ(TargetOfClick(record, std::nullopt), ClickTarget::NoThing);
}

TEST(HandDemo, AClickStaysOnTheRecordedKindUnderTheHandNearTheRecordedPlace)
{
	const auto record = PressOnStore();
	EXPECT_EQ(TargetOfClick(record, ThingUnderHand {.kind = Store(5), .at = At(1832.0f, 2642.0f)}), ClickTarget::UnderHand);
}

TEST(HandDemo, AClickLooksForTheRecordedKindWhenTheHandIsOverSomethingElse)
{
	const auto record = PressOnStore();
	EXPECT_EQ(TargetOfClick(record, std::nullopt), ClickTarget::NearestOfKind);
	// Another subtype, another type, or the right kind 3 metres or more away
	EXPECT_EQ(TargetOfClick(record, ThingUnderHand {.kind = Store(2), .at = At(1830.0f, 2642.0f)}), ClickTarget::NearestOfKind);
	EXPECT_EQ(TargetOfClick(record, ThingUnderHand {.kind = {.type = script::ObjectType::Rock, .subtype = 5},
	                                                .at = At(1830.0f, 2642.0f)}),
	          ClickTarget::NearestOfKind);
	EXPECT_EQ(TargetOfClick(record, ThingUnderHand {.kind = Store(5), .at = At(1833.1f, 2642.0f)}), ClickTarget::NearestOfKind);
	// The thing under the hand is compared exactly: a recorded "any" subtype is no match for it
	auto any = record;
	any.objectSubtype = ecs::script_find::k_AnySubtype;
	EXPECT_EQ(TargetOfClick(any, ThingUnderHand {.kind = Store(5), .at = At(1830.0f, 2642.0f)}), ClickTarget::NearestOfKind);
}

TEST(HandDemo, AThingWithNoSubtypeUnderTheHandMatchesARecordedNone)
{
	auto record = PressOnStore();
	record.objectSubtype = ecs::script_find::k_NoSubtype;
	const ThingUnderHand under {.kind = {.type = script::ObjectType::Store}, .at = At(1830.0f, 2642.0f)};
	EXPECT_EQ(TargetOfClick(record, under), ClickTarget::UnderHand);
}

TEST(HandDemo, TheClickMovesToAThingOfTheKindWithinThreeMetres)
{
	const auto record = PressOnStore();
	EXPECT_TRUE(TakesRecordedClick(record, Store(5), At(1832.0f, 2642.0f)));
	EXPECT_TRUE(TakesRecordedClick(record, Store(5), At(1832.9f, 2642.0f)));
	EXPECT_FALSE(TakesRecordedClick(record, Store(5), At(1833.5f, 2642.0f)));
	EXPECT_FALSE(TakesRecordedClick(record, Store(2), At(1830.0f, 2642.0f)));
	// A thing with no subtype is never one the search asks for, unless any will do
	EXPECT_FALSE(TakesRecordedClick(record, {.type = script::ObjectType::Store}, At(1830.0f, 2642.0f)));
	auto any = record;
	any.objectSubtype = ecs::script_find::k_AnySubtype;
	EXPECT_TRUE(TakesRecordedClick(any, Store(2), At(1830.0f, 2642.0f)));
	EXPECT_TRUE(TakesRecordedClick(any, {.type = script::ObjectType::Store}, At(1830.0f, 2642.0f)));
}

TEST(HandDemo, AStartShakesOffWhatTheHandHoldsUnlessItKeepsTheHand)
{
	EXPECT_TRUE(hand_demo::ShakesOffHeld(false, true));
	EXPECT_FALSE(hand_demo::ShakesOffHeld(false, false));
	// A demonstration without hand modify keeps what the hand holds
	EXPECT_FALSE(hand_demo::ShakesOffHeld(true, true));
}

TEST(HandDemo, AStartStopsTheChargesUnlessItKeepsTheHand)
{
	EXPECT_TRUE(hand_demo::StopsCharges(false));
	EXPECT_FALSE(hand_demo::StopsCharges(true));
}

TEST(HandDemo, AStartTakesOffOnlyALeashOnAndNotTiedToAThing)
{
	EXPECT_TRUE(hand_demo::TakesOffLeash(false, true, false));
	EXPECT_FALSE(hand_demo::TakesOffLeash(false, true, true));
	EXPECT_FALSE(hand_demo::TakesOffLeash(false, false, false));
	// A demonstration without hand modify keeps the leash on
	EXPECT_FALSE(hand_demo::TakesOffLeash(true, true, false));
}

TEST(HandDemo, AFoundThingThatTheHandCannotClickTakesNoClick)
{
	EXPECT_TRUE(FoundThingTakesClick({}));
	EXPECT_TRUE(FoundThingTakesClick({.building = true, .built = 0.25f}));
	EXPECT_FALSE(FoundThingTakesClick({.building = true, .built = 0.0f}));
	EXPECT_FALSE(FoundThingTakesClick({.dyingVillager = true}));
}
