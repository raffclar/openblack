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

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <InspectorProvider.h>

namespace openblack::inspector
{

/// Stepping the game by frames or by turns while it is held paused. Told each frame whether the game is paused and
/// its turn, it says whether the game should be paused or running for the frame.
class RunControl
{
public:
	/// Stops any stepping
	void Cancel();
	/// Runs the game for this many frames from the next, then pauses it
	void StepFrames(uint32_t frames);
	/// Runs the game until this many more turns have been played, then pauses it
	void StepTurns(uint32_t turns, uint32_t currentTurn);

	/// Once a frame before the game's turn: whether the game is to be paused (true) or to run (false) this frame,
	/// none to leave it as it is
	[[nodiscard]] std::optional<bool> Frame(bool paused, uint32_t turn);

	[[nodiscard]] bool Stepping() const { return _framesLeft.has_value() || _untilTurn.has_value(); }
	[[nodiscard]] std::optional<uint32_t> FramesLeft() const { return _framesLeft; }
	[[nodiscard]] std::optional<uint32_t> UntilTurn() const { return _untilTurn; }
	/// Whether the step ends at the next call of Frame with this turn, which then pauses the game
	[[nodiscard]] bool EndsAtFrame(uint32_t turn) const
	{
		return (_framesLeft.has_value() && *_framesLeft == 0) || (_untilTurn.has_value() && turn >= *_untilTurn);
	}

private:
	std::optional<uint32_t> _framesLeft;
	std::optional<uint32_t> _untilTurn;
};

/// A testbed scenario as the inspector lists it
struct ScenarioSummary
{
	std::string id;
	std::string name;
	std::string facet;
	std::string description;
};

/// What the inspector's run control drives: the game's clock and its scenarios
class RunTargetInterface
{
public:
	virtual ~RunTargetInterface() = default;
	[[nodiscard]] virtual bool IsPaused() const = 0;
	virtual void SetPaused(bool paused) = 0;
	[[nodiscard]] virtual uint32_t GetTurn() const = 0;
	/// The game's speed: 1 is normal, 2 twice as fast
	[[nodiscard]] virtual float GetSpeed() const = 0;
	virtual void SetSpeed(float speed) = 0;
	/// Each frame taking a fixed time in milliseconds, for deterministic stepping, or the wall clock's time again
	virtual void SetFixedFrameTime(std::optional<uint32_t> milliseconds) = 0;
	[[nodiscard]] virtual std::optional<uint32_t> GetFixedFrameTime() const = 0;
	/// The lock on the player's mouse and keyboard, as input.state gives it
	[[nodiscard]] virtual Json InputLock() const { return nullptr; }
	/// The id of the game that the program plays: "base" or "creature-isle"
	[[nodiscard]] virtual std::string_view EditionId() const { return "base"; }
	/// Starts a testbed scenario on a fresh testbed by its id: false if there is no such scenario
	virtual bool LoadScenario(std::string_view id) = 0;
	/// The seed every random number of the run is drawn from
	[[nodiscard]] virtual uint32_t GetSeed() const = 0;
	/// Starts every random number again from a seed, and the machine's clock as the game reads it from 0 at a pinned date
	/// (none for the wall clock's date again)
	virtual void SetSeed(uint32_t seed, std::optional<int64_t> date) = 0;
	/// The date pinned for a seeded run, none while the wall clock's is read
	[[nodiscard]] virtual std::optional<int64_t> GetPinnedDate() const = 0;
	/// The machine's milliseconds as the game reads them
	[[nodiscard]] virtual uint32_t GetTicks() const = 0;
	[[nodiscard]] virtual std::vector<ScenarioSummary> Scenarios() const = 0;
	/// The verdict of the testbed scenario's checks that ran last: null before any, or the scenario, the verdict and a
	/// line for each check
	[[nodiscard]] virtual Json ScenarioChecks() const { return nullptr; }
	/// The graphics device: how many times the renderer made it again and the bytes that it keeps for that. Null when
	/// the game has no graphics device.
	[[nodiscard]] virtual Json GraphicsDevice() const { return nullptr; }
	/// Asks the renderer to make its graphics device again, as after a lost device, or to lose the device first. False
	/// when the game has no graphics device.
	virtual bool RestoreGraphicsDevice(bool /*lose*/) { return false; }
};

///   game.state                       paused, turn, frame, speed and any stepping
///   game.pause / game.resume         and the state after
///   game.step     {frames | turns}   runs that many frames or turns, then pauses
///   game.speed    {speed}            1 is normal, 2 twice as fast
///   game.frame_time {ms}             each frame takes this long (0 for the wall clock's time), for deterministic runs
///   game.scenario {id}               loads a testbed scenario on a fresh testbed
///   game.scenarios                   the testbed scenarios there are
///   game.scenario_checks             the verdict of the last scenario's own checks (passed, failed, waiting)
///   game.device                      the graphics device: its restores and the bytes kept for them
///   game.restore_device {lose?}      makes the graphics device again, as after a lost device; with lose, loses it first
///   game.seed {seed?, date?, wall_clock?}   the run's seed; with seed, every random number starts again from it and
///                                    the date is pinned, for two runs to go the same way
class GameProvider final: public ProviderInterface
{
public:
	static constexpr float k_SlowestSpeed = 0.1f;
	/// The date a seeded run pins unless given another, as the game's own: 1 January 2001, 12:00 UTC
	static constexpr int64_t k_SeededDate = 978350400;
	static constexpr float k_FastestSpeed = 16.0f;

	explicit GameProvider(RunTargetInterface& target);

	[[nodiscard]] std::string_view Name() const override { return "game"; }
	[[nodiscard]] std::vector<QueryDescription> Describe() const override;
	[[nodiscard]] QueryResult Run(std::string_view query, const QueryContext& context) override;

	/// Once a frame before the game's turn: counts the frame and holds or releases the game for the stepping
	void Frame();
	/// A land or the testbed has just finished loading, before any frame of it has run: a seeded run that asked for it
	/// is paused there, so that what follows is stepped exactly
	void Loaded();

	[[nodiscard]] Json State() const;
	/// Whether the run stays held in a frame that the tool holds: the game is paused and no step releases it
	[[nodiscard]] bool HoldsFrame() const { return _target.IsPaused() && !_control.Stepping(); }
	/// Whether the run stays held after a step with a fixed frame time. Then the frames do not play, so that the hand
	/// and the other animations of the frames move only in the frames that the tool steps.
	[[nodiscard]] bool HoldsFixedStep() const { return HoldsFrame() && _frameTimeAfterStep.has_value(); }
	/// Whether the run will hold after a step with a fixed frame time when Frame is next called: it holds now, or the
	/// step ends there. The frame in which a step ends is a held frame too.
	[[nodiscard]] bool HoldsFixedStepAtFrame() const
	{
		if (!_frameTimeAfterStep.has_value())
		{
			return false;
		}
		return _control.Stepping() ? _control.EndsAtFrame(_target.GetTurn()) : _target.IsPaused();
	}
	/// Whether a step with a fixed frame time runs, or the game stays paused after such a step
	[[nodiscard]] bool InFixedStep() const { return _frameTimeAfterStep.has_value(); }
	/// Whether the tool holds the run: the game is paused between the tool's steps, or a step of the tool runs
	[[nodiscard]] bool HoldsRun() const { return _target.IsPaused() || _control.Stepping(); }
	/// The frames served so far
	[[nodiscard]] uint64_t FrameNumber() const { return _frame; }
	/// Each land or scenario loaded from now on starts paused, before any of its frames, as for a seeded run
	void SetPauseOnLoad(bool pause) { _pauseOnLoad = pause; }

private:
	RunTargetInterface& _target;
	RunControl _control;
	/// The last step asked for, as game.state reports it once done: what was asked, the frame time it ran with (the
	/// frame time goes back to what it was when the game plays again) and where it started and ended
	struct StepRecord
	{
		std::optional<uint32_t> frames;
		std::optional<uint32_t> turns;
		std::optional<uint32_t> fixedMs;
		uint64_t fromFrame {0};
		uint32_t fromTurn {0};
		std::optional<uint64_t> toFrame;
		std::optional<uint32_t> toTurn;
		/// A land loaded during the step, which ended it there
		bool endedByLoad {false};
	};
	[[nodiscard]] static Json ToJson(const StepRecord& step);
	/// Gives back the frame time that the game had before the last step with a fixed frame time
	void EndFixedStepHold();

	/// The frame time to go back to once the game plays again after a step with a fixed frame time
	std::optional<std::optional<uint32_t>> _frameTimeAfterStep;
	std::optional<StepRecord> _lastStep;
	/// Seeded through game.seed: each land or scenario loaded afterwards starts paused
	bool _pauseOnLoad {false};
	uint64_t _frame {0};
};

/// What the game says it is loading while a testbed scenario asked for hasn't laid out its things yet (its name, as the
/// scenario's own load says it): none when none is asked for. Until then every query but ping, describe and game.state
/// is answered as loading, so that none reads the testbed without the scenario's things.
[[nodiscard]] std::optional<std::string> ScenarioLoading(const std::optional<std::string_view>& scenario);

/// Whether a query that writes can change what the land's draw list holds: an edit or an act of the editor that makes,
/// moves, turns or takes out a thing. Then the draw list is made again, and the next picture of a held run makes the
/// things in view ready again. A picture, the input and the camera do not change the things on the land.
[[nodiscard]] bool WriteChangesHeldView(std::string_view query);

} // namespace openblack::inspector
