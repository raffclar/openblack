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
#include <functional>

#include "ECS/Systems/TimeSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack::ecs::systems
{

/// A timer of milliseconds that runs at a speed, and can be stopped and started again from where it stopped
struct GameTimer
{
	uint32_t base {0};       ///< the tick count it last counted from
	int32_t elapsed {0};     ///< the scaled milliseconds it had counted by then
	float speed {1.0f};      ///< 0 while stopped
	float savedSpeed {1.0f}; ///< the speed to start again at

	[[nodiscard]] int32_t Milliseconds(uint32_t now) const;
	void Stop(uint32_t now);
	/// Running, the time so far keeps the old speed; stopped, the speed is kept for when it starts again
	void SetSpeed(float factor, uint32_t now);
	/// Starts again at the saved speed, the time it was stopped not counting
	void Start(uint32_t now);
};

class TimeSystem final: public TimeSystemInterface
{
public:
	/// The tick count in milliseconds, which may wrap; the wall clock by default
	using TickSource = std::function<uint32_t()>;

	TimeSystem();
	explicit TimeSystem(TickSource ticks);

	void Start() override;
	void Update() override;
	void StartDraw() override;
	void StepInput(std::chrono::microseconds stepTime) override;
	[[nodiscard]] const input_steps::Steps& GetInputSteps() const override { return _inputSteps; }
	[[nodiscard]] std::chrono::milliseconds GetElapsedTime() const override;

	void StartGameClock(bool paused) override;
	void RestartTurns() override;
	void ResetTimerToTurn() override;
	void ResumeAtTurn(uint32_t turn, int32_t remainderMs) override;
	[[nodiscard]] int32_t GetTurnRemainderMs() const override { return _turnRemainderMs; }
	[[nodiscard]] ClockPlace GetClockPlace() const override;
	void ResumeAtPlace(uint32_t turn, const ClockPlace& place) override;
	[[nodiscard]] bool IsTurnDue() override;
	[[nodiscard]] bool MayPlayTurn() const override;
	void StartTurn() override;
	void UpdateFrame() override;
	void CatchUpFrame() override;

	[[nodiscard]] uint32_t GetTurn() const override { return _turn; }
	[[nodiscard]] float GetTurnFraction() const override { return _turnFraction; }
	[[nodiscard]] std::chrono::milliseconds GetFrameGameTime() const override
	{
		return std::chrono::milliseconds(_frameGameMs);
	}

	[[nodiscard]] std::chrono::milliseconds GetFrameRealTime() const override
	{
		return std::chrono::milliseconds(_frameRealMs);
	}
	[[nodiscard]] std::chrono::milliseconds GetFramePaceTime() const override
	{
		return std::chrono::milliseconds(_framePaceMs);
	}

	void SetPaused(bool paused) override;
	[[nodiscard]] bool IsPaused() const override { return _paused; }
	void SetPlayerPause(bool paused) override;
	void SetHeld(bool held) override;
	[[nodiscard]] bool IsHeld() const override { return _held; }
	void SetNetworkGame(bool networkGame) override;
	[[nodiscard]] bool IsNetworkGame() const override { return _networkGame; }
	void SetCatchesUp(bool catchesUp) override { _catchesUp = catchesUp; }
	void SetMostTurnsInFrame(uint32_t turns) override;
	void SetSpeed(float speed) override;
	[[nodiscard]] float GetSpeed() const override { return _speed; }

	void SetFixedFrameTime(std::optional<std::chrono::microseconds> frameTime) override;
	[[nodiscard]] std::optional<std::chrono::microseconds> GetFixedFrameTime() const override { return _fixedFrameTime; }

	[[nodiscard]] uint32_t GetTicks() const override { return Ticks() - _ticksEpoch; }
	[[nodiscard]] int64_t GetUnixTime() const override;
	void RestartClock(std::optional<int64_t> unixTime) override;
	[[nodiscard]] std::optional<int64_t> GetPinnedDate() const override { return _pinnedDate; }
	void PinDate(std::optional<int64_t> pinnedDate) override { _pinnedDate = pinnedDate; }

private:
	/// The tick count the clock goes by: the tick source's, or while frames take a fixed time, one moved on by that
	/// time each frame
	[[nodiscard]] uint32_t Ticks() const;
	/// True while a pause or a hold stops the clock
	[[nodiscard]] bool Stopped() const { return _paused || _held; }
	/// Stops or starts the timer when a change of the pause or the hold changes whether the clock is stopped
	void FollowStop(bool wasStopped);
	/// The time of the timer at the start of the last turn played, as a load puts it back
	[[nodiscard]] int32_t LastTurnStartMs() const;
	/// Puts the timer at a time, from now. It keeps its speed, and it stays stopped if it was stopped.
	void PutTimerAt(int32_t elapsedMs);

	TickSource _ticks;
	std::optional<std::chrono::microseconds> _fixedFrameTime;
	/// While frames take a fixed time, the tick count; after, what is added to the tick source's to carry on from it
	uint32_t _fixedTicks {0};
	/// The part of a millisecond that the fixed frame times added and the tick count did not take yet
	uint32_t _fixedRemainderUs {0};
	uint32_t _tickOffset {0};
	/// The wall clock's whole milliseconds at the last frame
	uint32_t _lastFrameTicks {0};
	/// The wall clock's whole milliseconds at the start of the last draw, and the real time of the draw
	uint32_t _lastDrawTicks {0};
	uint32_t _frameRealMs {1};
	uint32_t _framePaceMs {1};
	input_steps::Clock _inputClock;
	input_steps::Steps _inputSteps;
	std::chrono::milliseconds _elapsedTime {0};
	/// The tick count the game's reading of the clock counts from, and the date pinned at that moment, if any
	uint32_t _ticksEpoch {0};
	std::optional<int64_t> _pinnedDate;

	GameTimer _timer;
	uint32_t _turn {0};
	bool _paused {true};
	bool _held {false};
	bool _networkGame {false};
	bool _catchesUp {false};
	/// The most turns that a frame plays while the clock does not catch up
	uint32_t _mostTurnsInFrame {1};
	float _speed {1.0f};
	uint32_t _turnsThisFrame {0};
	// The frame clock: the timer at the last frame, the turn then, and the time past that turn
	int32_t _lastFrameSample {0};
	uint32_t _lastFrameTurn {0};
	int32_t _turnRemainderMs {0};
	/// The turn's start plus the time past it, which can go back
	uint32_t _visualMs {0};
	uint32_t _frameGameMs {0};
	float _turnFraction {0.0f};
};
} // namespace openblack::ecs::systems
