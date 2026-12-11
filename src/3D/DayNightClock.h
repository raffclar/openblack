/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>

namespace openblack
{

/// Hours of the morning at which the sky reaches each state, mirrored around midday for the evening
struct DayNightTimes
{
	float nightFull;
	float duskStart;
	float duskEnd;
	float dayFull;
};

/// The numbers that give a cycle of day and night. The default values give the game's cycle: a day of 1700 seconds, with
/// 8.3% of it at night and 7% of it in change.
struct DayCycle
{
	/// The seconds of game time in a whole day
	float duration {1700.0f};
	/// The part of the day at night
	float night {0.083f};
	/// The part of the day that changes between night and day
	float change {0.07f};
};

/// Black & White's clock of day and night, in hours from 0 to 24.
///
/// The visual time runs evenly, a whole day in a number of seconds of game time, moving on once a turn. The sky turns
/// at four hours of each half day: full night, the start and end of dusk, and full day, which the cycle's length of
/// night and of change decide. Scripts see the script time instead: the visual time stretched so those four hours fall
/// at 3.5, 7.5, 8 and 8.5.
class DayNightClock
{
public:
	/// The hours of the script time the sky turns at: full night, dusk's start and end, full day
	static constexpr std::array<float, 4> k_ScriptTimes = {3.5f, 7.5f, 8.0f, 8.5f};
	/// The game's cycle: a day of 1700 seconds, 8.3% of it night and 7% of it changing
	static constexpr float k_DefaultDuration = DayCycle {}.duration;
	static constexpr float k_DefaultNight = DayCycle {}.night;
	static constexpr float k_DefaultChange = DayCycle {}.change;

	/// As a land opens: the game's cycle, running, at noon
	void Reset();
	/// One turn of game time
	void ProcessTurn();

	/// A day of `duration` seconds, with `night` and `change` the fractions of it at night and changing
	void SetCycle(float duration, float night, float change);
	/// As a land's script sets it: the night at most the whole day, and the change at most what is left
	void SetCycleFromLand(float duration, float night, float change);
	/// The cycle that a land's script gives: the night at most the whole day, and the change at most what is left
	[[nodiscard]] static DayCycle LandCycle(DayCycle cycle);
	/// Whether the clock runs
	void SetRunning(bool running) { _scale = running ? 1.0f : 0.0f; }
	[[nodiscard]] bool IsRunning() const { return _scale != 0.0f; }
	/// The rate that the clock runs at, as a saved game keeps it: 1 runs, 0 stands
	void SetScale(float scale) { _scale = scale; }
	[[nodiscard]] float GetScale() const { return _scale; }
	/// Jumps to an hour of visual time, as a saved game sets it, and stops a move to another hour
	void ForceVisualTime(float hour);
	/// Jumps to an hour of script time
	void SetScriptTime(float hour);
	/// Moves to an hour of script time over `seconds` of game time, the short way round
	void MoveScriptTime(float hour, float seconds);

	[[nodiscard]] float GetVisualTime() const { return _visualTime; }
	[[nodiscard]] float GetScriptTime() const { return VisualToScript(_visualTime); }
	/// The hours of the visual time the sky turns at, as k_ScriptTimes
	[[nodiscard]] const std::array<float, 4>& GetVisualTimes() const { return _times; }
	[[nodiscard]] DayNightTimes GetDayNightTimes() const
	{
		return {.nightFull = _times[0], .duskStart = _times[1], .duskEnd = _times[2], .dayFull = _times[3]};
	}
	/// The sky at an hour of visual time: 0 at night, 1 at dusk and 2 by day, between them as it turns
	[[nodiscard]] float SkyType(float visualHour) const;
	/// The sky at an hour of visual time the other way round: 2 at night, 1 at dusk and 0 by day. The game calculates
	/// each turn of the sky from this end, thus the value is not always 2 minus SkyType in the last bit
	[[nodiscard]] float NightSkyType(float visualHour) const { return NightSkyType(visualHour, _times); }
	/// The same value for other hours of the visual time that the sky turns at
	[[nodiscard]] static float NightSkyType(float visualHour, const std::array<float, 4>& times);
	/// Whether the visual time is night, as the game judges it for its houses' windows
	[[nodiscard]] bool IsVisualNight() const { return IsNight(NightSkyType(_visualTime)); }
	/// Whether a sky type as the game counts it is night: more than 1.2, compared as a double
	[[nodiscard]] static bool IsNight(float nightSkyType);

	[[nodiscard]] float ScriptToVisual(float hour) const;
	[[nodiscard]] float VisualToScript(float hour) const;

private:
	void SetTarget(float hour, float seconds);

	float _visualTime {12.0f};
	/// The hour the visual time moves to, and how many hours a second it moves at most
	float _target {12.0f};
	float _step {2.5f};
	/// The seconds of a move to an hour, while one is under way
	float _moveSeconds {0.0f};
	/// Hours a second by day and by night
	float _dayRate {0.0f};
	float _nightRate {0.0f};
	float _scale {1.0f};
	std::array<float, 4> _times {k_ScriptTimes};

public:
	/// Gives each field to a visitor, so that a save writes only the bytes of the fields
	template <typename Visitor>
	static void VisitPlainFields(const DayNightClock& self, Visitor&& visit)
	{
		visit(self._visualTime, self._target, self._step, self._moveSeconds, self._dayRate, self._nightRate, self._scale,
		      self._times);
	}
};

} // namespace openblack
