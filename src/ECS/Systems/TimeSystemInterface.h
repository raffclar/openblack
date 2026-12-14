/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <chrono>
#include <optional>

#include <entt/fwd.hpp>

#include "Common/InputSteps.h"

namespace openblack::ecs::systems
{

/// The real time since the game started, and the game clock: a timer that runs at the game's speed and stops while the
/// game is paused, which the game's turns follow, ten a second.
///
/// A turn is due once the timer reaches the turn number times the turn's length, so no turn loses what is left of the
/// one before. When the game falls more than two seconds behind, it gives up on the lost time rather than racing to
/// catch up, and it never plays more than one turn a frame.
class TimeSystemInterface
{
public:
	static constexpr auto k_TurnDuration = std::chrono::milliseconds(100);

	virtual ~TimeSystemInterface() = default;

	virtual void Start() = 0;
	/// Moves the clock on to the frame: the time that frames take when they take a fixed time, and the real time since the
	/// start
	virtual void Update() = 0;
	/// Measures the real time of the frame as its draw starts. The game does not draw while its window is minimised, so
	/// the first frame that it draws after that takes all the time since the last draw.
	virtual void StartDraw() = 0;
	[[nodiscard]] virtual std::chrono::milliseconds GetElapsedTime() const = 0;

	/// Starts the game clock from turn 0, as a map starts
	virtual void StartGameClock(bool paused) = 0;
	/// The turn count starts again from 0 while the game clock runs on, as the story moving to its next land has it. The
	/// clock keeps its speed and whether it is paused. Far ahead of the new turn, the next turn gives up the time it is
	/// ahead by; and the frame clock, going back with the turn, gives its next frame no time.
	virtual void RestartTurns() = 0;
	/// The turn timer goes back to the start of the current turn, from now. It keeps its speed, and it stays stopped if
	/// it was stopped. The game does this just before its first frame, so the time of the load is not game time.
	virtual void ResetTimerToTurn() = 0;
	/// A saved game continues: the game clock starts again at the saved turn, with the saved time past that turn. The
	/// clock keeps its speed and whether it is paused.
	virtual void ResumeAtTurn(uint32_t turn, int32_t remainderMs) = 0;
	/// The time past the last turn that the frames have drawn, in milliseconds
	[[nodiscard]] virtual int32_t GetTurnRemainderMs() const = 0;

	/// Where the turn timer and the frame clock are, from the start of the last turn played. A save keeps it, so that the
	/// clock continues after a load as it does with no load.
	struct ClockPlace
	{
		/// The time past the last turn that the frames have drawn
		int32_t remainderMs = 0;
		/// The time of the turn timer. A pause in a frame stops the timer after the frame clock moved on, so this time
		/// can be after the time that the frames have drawn.
		int32_t timerMs = 0;
		/// The time of the turn timer at the last frame
		int32_t frameSampleMs = 0;
		/// The turns that started after the last frame clock, as in a save that a turn makes
		uint32_t turnsAfterFrame = 0;
		/// The clock of the steps of the input. The hand and the camera move by its steps.
		input_steps::Clock::Place input;
	};
	/// Where the clock is now, for a save
	[[nodiscard]] virtual ClockPlace GetClockPlace() const { return {.remainderMs = GetTurnRemainderMs()}; }
	/// A saved game continues at the saved turn, with the timer and the frame clock where they were at the save. The
	/// clock keeps its speed and whether it is paused.
	virtual void ResumeAtPlace(uint32_t turn, const ClockPlace& place) { ResumeAtTurn(turn, place.remainderMs); }
	/// Whether the game is to play a turn now
	[[nodiscard]] virtual bool IsTurnDue() = 0;
	/// Whether IsTurnDue can give true now. It changes nothing. By default it is true.
	[[nodiscard]] virtual bool MayPlayTurn() const { return true; }
	/// The turn number goes up as a turn starts, unless the game is paused
	virtual void StartTurn() = 0;
	/// Works out the frame's game time and how far through its turn the game is, after the frame's turns
	virtual void UpdateFrame() = 0;
	/// Between two turns of one frame, as a computer that catches up does them: the frame clock takes the time of the
	/// turn, as the frame after a turn does, and the frame keeps its count of turns
	virtual void CatchUpFrame() {}

	[[nodiscard]] virtual uint32_t GetTurn() const = 0;
	/// How far the game is through the turn after the last one played, from 0 to 0.99
	[[nodiscard]] virtual float GetTurnFraction() const = 0;
	/// The game time of the frame, in whole milliseconds: none while paused, and quicker or slower with the game's speed
	[[nodiscard]] virtual std::chrono::milliseconds GetFrameGameTime() const = 0;
	/// The real time of the frame in whole milliseconds, the wall clock's whole milliseconds at the start of this draw
	/// less those at the start of the last draw, at least 1: what the hand and the camera step by. Before the draw of the
	/// frame starts, it is the time of the last draw.
	[[nodiscard]] virtual std::chrono::milliseconds GetFrameRealTime() const = 0;
	/// The real time of the frame in whole milliseconds that the effects which step at most 60 times a second count
	/// towards their next step. It is the same as GetFrameRealTime, but it is none when the wall clock's whole
	/// milliseconds did not change since the last draw. Thus a frame shorter than a millisecond does not bring the next
	/// step sooner. Above 1000 frames a second, each step then takes the game time of 1000/60 milliseconds, as at 60.
	[[nodiscard]] virtual std::chrono::milliseconds GetFramePaceTime() const { return GetFrameRealTime(); }
	/// The input clock counts the fixed steps that the player's input takes in this frame, by the time that the hand and
	/// the camera step by (see CameraStep)
	virtual void StepInput(std::chrono::microseconds stepTime) = 0;
	/// The fixed steps that the player's input takes in this frame: the hand, the strokes, the throws and the camera
	[[nodiscard]] virtual const input_steps::Steps& GetInputSteps() const = 0;

	/// Pausing stops the game clock; unpausing starts it again from where it stopped
	virtual void SetPaused(bool paused) = 0;
	[[nodiscard]] virtual bool IsPaused() const = 0;
	/// The player's pause: the P key, the in-game menu, the start-of-game question and the films. It stops the clock as
	/// SetPaused does, but a network game ignores it and its clock continues to run.
	virtual void SetPlayerPause(bool paused) = 0;
	/// The temple holds the game clock while the player is in it. A hold stops the clock as a pause does, but it
	/// does not change the player's pause. The frame's game time is none from the moment that the hold starts. A network
	/// game ignores the hold.
	virtual void SetHeld(bool held) = 0;
	[[nodiscard]] virtual bool IsHeld() const = 0;
	/// A network game: the world of each computer must follow only the seed and the commands of the players. Its clock
	/// never stops for one player, and its turns read no part of a frame
	virtual void SetNetworkGame(bool networkGame) = 0;
	[[nodiscard]] virtual bool IsNetworkGame() const = 0;
	/// A player's computer in a network game does up to 10 turns a frame and keeps the time it lost, so that it catches up
	/// with the server's turns, as the game does. The game server's own world turns as a game alone does.
	virtual void SetCatchesUp([[maybe_unused]] bool catchesUp) {}
	/// The most turns that one frame plays while the clock does not catch up: 1 in a game alone. The game server plays more
	/// turns in a frame when the clock of the room is fast, so that its turns follow the clock.
	virtual void SetMostTurnsInFrame([[maybe_unused]] uint32_t turns) {}
	/// The game's speed: 1 is normal and 2 twice as fast. The time already gone keeps the speed it went at
	virtual void SetSpeed(float speed) = 0;
	[[nodiscard]] virtual float GetSpeed() const = 0;

	/// For stepping the game deterministically, as the debug inspector does: each frame takes this long, whatever the
	/// wall clock says, until it is set back to none. The clock carries on from where it was either way. A time with a
	/// part of a millisecond adds that part up, and the tick count takes each whole millisecond when it is complete.
	virtual void SetFixedFrameTime([[maybe_unused]] std::optional<std::chrono::microseconds> frameTime) {}
	[[nodiscard]] virtual std::optional<std::chrono::microseconds> GetFixedFrameTime() const { return std::nullopt; }

	/// The machine's millisecond count as the game reads it to time presses and pick among sounds: the wall clock's, or
	/// one moved on by the fixed time each frame while frames take a fixed time. It counts from when the clock was last
	/// restarted, so that a deterministic run reads the same numbers each time.
	[[nodiscard]] virtual uint32_t GetTicks() const = 0;
	/// Seconds since 1970 as the sky reads the date: the wall clock's, or once pinned the pinned date and the ticks since
	[[nodiscard]] virtual int64_t GetUnixTime() const = 0;
	/// For a deterministic run: the ticks count from 0 from now, and the date is pinned to this one (none for the wall
	/// clock's again)
	virtual void RestartClock(std::optional<int64_t> unixTime) = 0;
	/// The date pinned for a deterministic run, none while the wall clock's date is read
	[[nodiscard]] virtual std::optional<int64_t> GetPinnedDate() const = 0;
	/// Pins the date as GetPinnedDate gives it (none for the wall clock's again), and leaves the ticks as they are. So
	/// the date is this value and the ticks since the clock was last restarted.
	virtual void PinDate(std::optional<int64_t> pinnedDate) = 0;

	/// The date a seeded run pins unless given another: 1 January 2001, 12:00 UTC
	static constexpr int64_t k_DeterministicDate = 978350400;
};

/// The pinned date that makes the clock read this date now, with the ticks since the clock was last restarted
[[nodiscard]] constexpr int64_t PinForDateNow(int64_t date, uint32_t ticks) noexcept
{
	return date - static_cast<int64_t>(ticks / 1000u);
}

/// Whether the player's pause or the temple's hold stops the game clock. In a network game the other players continue
/// to play, so nothing that one player does stops the clock.
[[nodiscard]] constexpr bool PlayerCanStopClock(bool networkGame) noexcept
{
	return !networkGame;
}

/// What the hand and the camera step by in a frame: the frame's real time, except while a script holds the widescreen
/// for a cut scene, when they keep to the game's time. Inside the temple, where the world is paused, the rooms' camera
/// and the hand always go by the frame's real time, the advisors' scenes there included.
[[nodiscard]] constexpr std::chrono::milliseconds
CameraStep(std::chrono::milliseconds realTime, std::chrono::milliseconds gameTime, bool scriptWidescreen, bool insideTemple)
{
	return scriptWidescreen && !insideTemple ? gameTime : realTime;
}

} // namespace openblack::ecs::systems
