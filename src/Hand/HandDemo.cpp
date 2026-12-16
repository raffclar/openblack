/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HandDemo.h"

#include <algorithm>

#include "Camera/CameraLens.h"
#include "Common/GUtilsDistance.h"

namespace openblack::hand_demo
{

namespace
{
constexpr uint32_t k_HundredthsPerTurn = 100;
/// The height of a 16:9 picture across the screen's width
constexpr float k_WideScreenShape = 0.5625f;

/// A record as it plays, with no camera hints near the two ends of the recording. The count includes this record.
Played PlayedRecord(std::span<const hnd::HNDRecord> records, size_t index, size_t recordsRead)
{
	const auto& record = records[index];
	const bool nearAnEnd = recordsRead < k_HintlessRecords || records.size() - recordsRead < k_HintlessRecords;
	return {.record = &record, .hints = nearAnEnd ? 0u : record.hints};
}
} // namespace

uint32_t GameHundredths(uint32_t turn, float turnFraction)
{
	const auto into =
	    std::min(static_cast<uint32_t>(turnFraction * static_cast<float>(k_HundredthsPerTurn)), k_HundredthsPerTurn - 1);
	return (turn * k_HundredthsPerTurn) + into;
}

glm::ivec2 CursorPixel(std::span<const float, 2> cursor, glm::ivec2 screen, float wideScreenFraction)
{
	const auto height = static_cast<float>(screen.y);
	// A screen wider than 4:3 shows the view of a 4:3 screen in its middle. The cursor goes across that middle, so it
	// points at the same place in the world as on a 4:3 screen.
	const auto middleWidth = height * camera_lens::k_ReferenceAspect;
	const auto width = std::min(middleWidth, static_cast<float>(screen.x));
	const auto left = (static_cast<float>(screen.x) - width) * 0.5f;
	const auto bar = static_cast<int>((height - (k_WideScreenShape * width)) * wideScreenFraction) / 2;
	const auto barF = static_cast<float>(bar);
	// NOLINTNEXTLINE(bugprone-incorrect-roundings): A different rounding gives a different result.
	return {static_cast<int>(left + (width * cursor[0]) + 0.5f),
	        // NOLINTNEXTLINE(bugprone-incorrect-roundings): A different rounding gives a different result.
	        static_cast<int>(((height - (2.0f * barF)) * cursor[1]) + barF + 0.5f)};
}

glm::vec3 RecordedThrowVelocity(const hnd::HNDRecord& record)
{
	return {record.heldPlacement[0], record.heldPlacement[1], record.heldPlacement[2]};
}

bool ClickCanRetarget(hnd::HNDMessage message)
{
	return message == hnd::HNDMessage::ActionButtonDown || message == hnd::HNDMessage::ActionButtonUp ||
	       message == hnd::HNDMessage::Other;
}

map_coords::MapCoords RecordedPlace(const hnd::HNDRecord& record)
{
	return {.x = record.objectPosition.x, .z = record.objectPosition.z, .altitude = record.objectPosition.altitude};
}

ClickTarget TargetOfClick(const hnd::HNDRecord& record, const std::optional<ThingUnderHand>& underHand)
{
	const auto recordedType = static_cast<script::ObjectType>(record.objectType);
	if (recordedType == script::ObjectType::None)
	{
		return ClickTarget::NoThing;
	}
	if (!underHand.has_value())
	{
		return ClickTarget::NearestOfKind;
	}
	// The thing under the hand is compared as it is: a thing with no subtype tells the scripts it has the "none" subtype
	const auto subtype = underHand->kind.subtype.value_or(ecs::script_find::k_NoSubtype);
	if (underHand->kind.type != recordedType || subtype != record.objectSubtype ||
	    gutils::GetDistanceInMetres(underHand->at, RecordedPlace(record)) >= k_RetargetReach)
	{
		return ClickTarget::NearestOfKind;
	}
	return ClickTarget::UnderHand;
}

bool TakesRecordedClick(const hnd::HNDRecord& record, const ecs::script_find::Kind& kind, const map_coords::MapCoords& at)
{
	return ecs::script_find::Matches(kind, static_cast<script::ObjectType>(record.objectType), record.objectSubtype) &&
	       gutils::GetDistanceInMetres(RecordedPlace(record), at) <= k_RetargetReach;
}

HeldButtons AfterRecord(HeldButtons held, hnd::HNDMessage message)
{
	switch (message)
	{
	case hnd::HNDMessage::MoveButtonDown:
		held.move = true;
		break;
	case hnd::HNDMessage::MoveButtonUp:
		held.move = false;
		break;
	case hnd::HNDMessage::ActionButtonDown:
		held.action = true;
		break;
	case hnd::HNDMessage::ActionButtonUp:
		held.action = false;
		break;
	default:
		break;
	}
	return held;
}

Playback::Playback(std::span<const hnd::HNDRecord> records, uint32_t gameTime, std::vector<Played>& played)
    : _records(records)
{
	if (_records.empty())
	{
		return;
	}
	// The first record plays at once, and the time starts from it
	bool triggerReached = false;
	Play(1, triggerReached, played);
	_firstRecordTime = _records.front().time;
	_startTime = gameTime;
}

Playback::Playback(std::span<const hnd::HNDRecord> records, const Place& place)
    : _records(records)
    , _next(place.next)
    , _firstRecordTime(records.front().time)
    , _startTime(place.startTime)
{
}

void Playback::Play(size_t recordsRead, bool& triggerReached, std::vector<Played>& played)
{
	const auto& record = _records[_next];
	// No camera hints at either end of the recording, counted from the first record read in this go
	played.push_back(PlayedRecord(_records, _next, recordsRead));
	if (record.trigger != 0)
	{
		triggerReached = true;
	}
	++_next;
}

bool Playback::Advance(uint32_t gameTime, bool pauseOnTrigger, bool& triggerReached, std::vector<Played>& played)
{
	if (Ended())
	{
		return false;
	}
	const size_t recordsRead = _next + 1;
	while (!Ended())
	{
		const auto& record = _records[_next];
		const auto due = static_cast<int64_t>(record.time) - _firstRecordTime;
		const auto now = static_cast<int64_t>(gameTime) - _startTime;
		if (due > now)
		{
			return true;
		}
		if (pauseOnTrigger && triggerReached)
		{
			// Held: the clock is moved on so that this record stays due and the rest keep their pace
			_startTime = _firstRecordTime - static_cast<int64_t>(record.time) + static_cast<int64_t>(gameTime);
			return true;
		}
		Play(recordsRead, triggerReached, played);
	}
	return false;
}

namespace
{
/// The first record of a play that only the turns see
Playback TurnPlayback(std::span<const hnd::HNDRecord> records, uint32_t turnTime)
{
	std::vector<Played> unseen;
	return {records, turnTime, unseen};
}
} // namespace

SplitPlayback::SplitPlayback(std::span<const hnd::HNDRecord> records, uint32_t turnTime, bool pauseOnTrigger,
                             std::vector<Played>& played)
    : _turn(TurnPlayback(records, turnTime))
    , _frame(records, turnTime, played)
    , _pauseOnTrigger(pauseOnTrigger)
{
}

SplitPlayback::SplitPlayback(std::span<const hnd::HNDRecord> records, const Playback::Place& place, bool pauseOnTrigger,
                             bool markWaits)
    : _turn(records, place)
    , _frame(records, place)
    , _pauseOnTrigger(pauseOnTrigger)
    , _frameMarks(markWaits ? 1 : 0)
{
}

bool SplitPlayback::AdvanceTurn(uint32_t turnTime, bool& triggerReached)
{
	std::vector<Played> unseen;
	return _turn.Advance(turnTime, _pauseOnTrigger, triggerReached, unseen);
}

bool SplitPlayback::AdvanceFrame(uint32_t frameTime, std::vector<Played>& played)
{
	// A side that does not hold keeps the clock of the turns, which also holds at a mark until the scripts read it. A
	// side that holds plays nothing until then.
	const bool held = FrameHeld();
	if (!held)
	{
		_frame.KeepClockOf(_turn);
	}
	bool markReached = held;
	const bool goesOn = _frame.Advance(frameTime, _pauseOnTrigger, markReached, played);
	if (markReached && !held)
	{
		++_frameMarks;
	}
	return goesOn;
}

bool IsPlaceIn(std::span<const hnd::HNDRecord> records, const Playback::Place& place)
{
	return place.next > 0 && place.next < records.size();
}

Shown ShownAt(std::span<const hnd::HNDRecord> records, const Playback::Place& place)
{
	Shown shown {.last = PlayedRecord(records, place.next - 1, place.next), .held = {}};
	for (const auto& record : records.first(place.next))
	{
		shown.held = AfterRecord(shown.held, record.message);
	}
	return shown;
}

} // namespace openblack::hand_demo
