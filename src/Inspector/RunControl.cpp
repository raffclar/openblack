/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "RunControl.h"

#include <cmath>

#include <algorithm>
#include <limits>
#include <utility>

using namespace openblack::inspector;

namespace
{

/// The most frames or turns one step may run, so that a mistyped count doesn't run away
constexpr double k_LongestStep = 100000.0;
/// The longest a fixed frame may take
constexpr double k_LongestFrameMs = 1000.0;

std::optional<uint32_t> Count(const Json& params, std::string_view key)
{
	const auto value = NumberMember(params, key);
	if (!value.has_value() || *value < 1.0 || *value > k_LongestStep || std::floor(*value) != *value)
	{
		return std::nullopt;
	}
	return static_cast<uint32_t>(*value);
}

} // namespace

void RunControl::Cancel()
{
	_framesLeft.reset();
	_untilTurn.reset();
}

void RunControl::StepFrames(uint32_t frames)
{
	Cancel();
	_framesLeft = frames;
}

void RunControl::StepTurns(uint32_t turns, uint32_t currentTurn)
{
	Cancel();
	_untilTurn = currentTurn + turns;
}

std::optional<bool> RunControl::Frame(bool paused, uint32_t turn)
{
	if (_framesLeft.has_value())
	{
		if (*_framesLeft == 0)
		{
			_framesLeft.reset();
			return true;
		}
		--*_framesLeft;
		return paused ? std::optional(false) : std::nullopt;
	}
	if (_untilTurn.has_value())
	{
		if (turn >= *_untilTurn)
		{
			_untilTurn.reset();
			return true;
		}
		return paused ? std::optional(false) : std::nullopt;
	}
	return std::nullopt;
}

GameProvider::GameProvider(RunTargetInterface& target)
    : _target(target)
{
}

std::vector<QueryDescription> GameProvider::Describe() const
{
	const auto state = [](std::string name, std::string description, std::vector<ParameterDescription> parameters = {}) {
		return QueryDescription {.name = std::move(name),
		                         .description = std::move(description),
		                         .parameters = std::move(parameters),
		                         .kind = ResultKind::Object,
		                         .needsNear = false};
	};
	return {
	    state("state", "The game that the program plays (edition: base or creature-isle), whether the game is paused, its "
	                   "turn, the frames served, its speed and any stepping"),
	    state("pause", "Pauses the game, stopping any stepping; the state after"),
	    state("resume", "Lets the game run, stopping any stepping; the state after"),
	    state("step",
	          "Runs the game for some frames or turns from the next frame, then pauses it; poll game.state until "
	          "stepping is null. A land that loads during the step ends it there: the game is paused at the start of "
	          "the new land and game.state.last_step has ended_by_land_load true. With fixed_ms each frame takes that long "
	          "whatever the wall clock says, so that the same input gives the same frames. After a step with fixed_ms the "
	          "game stays held: it plays no frame and its frame time stays fixed_ms until game.resume, game.frame_time or "
	          "a step without fixed_ms. A picture taken while it is held shows the last frame again, with no time added",
	          {{.name = "frames", .type = "integer", .description = "Frames to run", .required = false},
	           {.name = "turns", .type = "integer", .description = "Game turns to run (ten a second)", .required = false},
	           {.name = "fixed_ms",
	            .type = "integer",
	            .description = "Milliseconds each frame takes while stepping (1 to 1000)",
	            .required = false}}),
	    state("frame_time",
	          "Each frame takes a fixed time from now on, whatever the wall clock says, or the wall clock's time again "
	          "with 0; the state after",
	          {{.name = "ms",
	            .type = "integer",
	            .description = "Milliseconds a frame (1 to 1000), 0 for none",
	            .required = true}}),
	    state("speed", "Sets the game's speed; the state after",
	          {{.name = "speed", .type = "number", .description = "1 is normal, 2 twice as fast", .required = true}}),
	    state("scenario", "Loads a testbed scenario on a fresh testbed",
	          {{.name = "id", .type = "string", .description = "The scenario's id, from game.scenarios", .required = true}}),
	    state("device", "The graphics device: the renderer, how many times the renderer made the device again and the "
	                    "bytes that it keeps for that. Null when the game has no graphics device"),
	    QueryDescription {.name = "restore_device",
	                      .description = "Makes the graphics device again with all its textures, buffers and shaders, "
	                                     "as after a lost device, at the start of a next frame. Poll game.device until "
	                                     "restores goes up. Null device when the game has none",
	                      .parameters = {{.name = "lose",
	                                      .type = "boolean",
	                                      .description = "Lose the device first: Direct3D 12 removes its device, Vulkan "
	                                                     "acts as if a call gave a lost device (false by default)",
	                                      .required = false}},
	                      .kind = ResultKind::Object,
	                      .needsNear = false,
	                      .writes = true},
	    QueryDescription {.name = "scenarios",
	                      .description = "The testbed scenarios: id, name, facet and what each sets up",
	                      .parameters = {},
	                      .kind = ResultKind::List,
	                      .needsNear = false},
	    QueryDescription {.name = "scenario_checks",
	                      .description = "The verdict of the checks that the last testbed scenario states about its own "
	                                     "outcome: the scenario, passed or failed or waiting, and a line for each check. Null "
	                                     "before a scenario has a verdict. A scenario with no checks has none.",
	                      .parameters = {},
	                      .kind = ResultKind::Object,
	                      .needsNear = false},
	    QueryDescription {
	        .name = "seed",
	        .description =
	            "The run's seed, the date pinned (null for the wall clock's) and the machine's milliseconds as the game "
	            "reads them. With seed: every random number the game draws starts again from it, and the clock counts "
	            "from 0 at a pinned date; each land or scenario loaded afterwards starts them again the same way. For two "
	            "runs to go the same way: game.pause, game.frame_time, game.seed, load the land or scenario, then step; "
	            "compare ecs.hash",
	        .parameters = {{.name = "seed", .type = "integer", .description = "The seed, 0 to 4294967295", .required = false},
	                       {.name = "date",
	                        .type = "integer",
	                        .description = "With seed: the date pinned, in seconds since 1970 (1 January 2001 by default)",
	                        .required = false},
	                       {.name = "wall_clock",
	                        .type = "boolean",
	                        .description = "With seed: keep reading the wall clock's date and ticks",
	                        .required = false},
	                       {.name = "pause_on_load",
	                        .type = "boolean",
	                        .description = "With seed: each land or scenario loaded afterwards starts paused, before "
	                                       "any of its frames (true by default)",
	                        .required = false}},
	        .kind = ResultKind::Object,
	        .needsNear = false,
	        .writes = true},
	};
}

Json GameProvider::State() const
{
	Json stepping = nullptr;
	if (const auto frames = _control.FramesLeft(); frames.has_value())
	{
		stepping = {{"frames_left", *frames}};
	}
	else if (const auto turn = _control.UntilTurn(); turn.has_value())
	{
		stepping = {{"until_turn", *turn}};
	}
	const auto fixed = _target.GetFixedFrameTime();
	if (!stepping.is_null() && _lastStep.has_value())
	{
		stepping["fixed_ms"] = _lastStep->fixedMs.has_value() ? Json(*_lastStep->fixedMs) : Json(nullptr);
	}
	return {
	    // The frames are being served: while a land loads the inspector answers on its own with ready false
	    {"ready", true},
	    {"edition", _target.EditionId()},
	    {"paused", _target.IsPaused()},
	    {"turn", _target.GetTurn()},
	    {"frame", _frame},
	    {"speed", _target.GetSpeed()},
	    {"stepping", std::move(stepping)},
	    {"fixed_ms", fixed.has_value() ? Json(*fixed) : Json(nullptr)},
	    {"last_step", _lastStep.has_value() ? ToJson(*_lastStep) : Json(nullptr)},
	    {"input_lock", _target.InputLock()},
	};
}

Json GameProvider::ToJson(const StepRecord& step)
{
	const auto optional = [](const auto& value) { return value.has_value() ? Json(*value) : Json(nullptr); };
	Json json = {
	    {"fixed_ms", optional(step.fixedMs)}, {"from_frame", step.fromFrame},     {"from_turn", step.fromTurn},
	    {"to_frame", optional(step.toFrame)}, {"to_turn", optional(step.toTurn)}, {"done", step.toFrame.has_value()},
	};
	if (step.endedByLoad)
	{
		json["ended_by_land_load"] = true;
	}
	if (step.frames.has_value())
	{
		json["frames"] = *step.frames;
	}
	if (step.turns.has_value())
	{
		json["turns"] = *step.turns;
	}
	return json;
}

void GameProvider::Loaded()
{
	// A step ends at a land load: the turn count starts again from 0 in the new land, so a target turn of the old land
	// would never come
	if (_control.Stepping())
	{
		_control.Cancel();
		_target.SetPaused(true);
		if (_lastStep.has_value() && !_lastStep->toFrame.has_value())
		{
			_lastStep->endedByLoad = true;
		}
	}
	if (_pauseOnLoad)
	{
		_control.Cancel();
		_target.SetPaused(true);
	}
}

void GameProvider::Frame()
{
	++_frame;
	if (const auto paused = _control.Frame(_target.IsPaused(), _target.GetTurn()); paused.has_value())
	{
		_target.SetPaused(*paused);
	}
	if (!_control.Stepping() && _lastStep.has_value() && !_lastStep->toFrame.has_value())
	{
		_lastStep->toFrame = _frame;
		_lastStep->toTurn = _target.GetTurn();
	}
	// A step with a fixed frame time keeps that time while the game stays paused after it. The game gets its frame time
	// back when it plays again.
	if (!_control.Stepping() && !_target.IsPaused())
	{
		EndFixedStepHold();
	}
}

void GameProvider::EndFixedStepHold()
{
	if (_frameTimeAfterStep.has_value())
	{
		_target.SetFixedFrameTime(*std::exchange(_frameTimeAfterStep, std::nullopt));
	}
}

QueryResult GameProvider::Run(std::string_view query, const QueryContext& context)
{
	const auto& params = context.params;
	if (query == "state")
	{
		return QueryResult::Value(State());
	}
	if (query == "pause" || query == "resume")
	{
		_control.Cancel();
		_target.SetPaused(query == "pause");
		return QueryResult::Value(State());
	}
	if (query == "step")
	{
		const auto frames = Count(params, "frames");
		const auto turns = Count(params, "turns");
		if (frames.has_value() == turns.has_value())
		{
			return QueryResult::Error("game.step needs either frames or turns, a whole number from 1");
		}
		const auto fixed = NumberMember(params, "fixed_ms");
		if (fixed.has_value() && (*fixed < 1.0 || *fixed > k_LongestFrameMs || std::floor(*fixed) != *fixed))
		{
			return QueryResult::Error("fixed_ms is a whole number of milliseconds from 1 to 1000");
		}
		// A step without a fixed frame time runs with the frame time that the game had before the last fixed step
		if (!fixed.has_value())
		{
			EndFixedStepHold();
		}
		else
		{
			if (!_frameTimeAfterStep.has_value())
			{
				_frameTimeAfterStep = _target.GetFixedFrameTime();
			}
			_target.SetFixedFrameTime(static_cast<uint32_t>(*fixed));
		}
		_lastStep = StepRecord {
		    .frames = frames,
		    .turns = turns,
		    .fixedMs = fixed.has_value() ? std::optional(static_cast<uint32_t>(*fixed)) : _target.GetFixedFrameTime(),
		    .fromFrame = _frame,
		    .fromTurn = _target.GetTurn(),
		    .toFrame = std::nullopt,
		    .toTurn = std::nullopt,
		};
		if (frames.has_value())
		{
			_control.StepFrames(*frames);
		}
		else
		{
			_control.StepTurns(*turns, _target.GetTurn());
		}
		return QueryResult::Value(State());
	}
	if (query == "speed")
	{
		const auto speed = NumberMember(params, "speed");
		if (!speed.has_value() || *speed < k_SlowestSpeed || *speed > k_FastestSpeed)
		{
			return QueryResult::Error("game.speed needs a speed from 0.1 to 16");
		}
		_target.SetSpeed(static_cast<float>(*speed));
		return QueryResult::Value(State());
	}
	if (query == "frame_time")
	{
		const auto ms = NumberMember(params, "ms");
		if (!ms.has_value() || *ms < 0.0 || *ms > k_LongestFrameMs || std::floor(*ms) != *ms)
		{
			return QueryResult::Error("game.frame_time needs ms, a whole number from 0 (the wall clock) to 1000");
		}
		_frameTimeAfterStep.reset();
		_target.SetFixedFrameTime(*ms == 0.0 ? std::nullopt : std::optional(static_cast<uint32_t>(*ms)));
		return QueryResult::Value(State());
	}
	if (query == "device")
	{
		return QueryResult::Value(_target.GraphicsDevice());
	}
	if (query == "restore_device")
	{
		const auto before = _target.GraphicsDevice();
		const auto loseParam = params.find("lose");
		const bool lose = loseParam != params.end() && loseParam->is_boolean() && loseParam->get<bool>();
		if (!_target.RestoreGraphicsDevice(lose))
		{
			return QueryResult::Error("the game has no graphics device");
		}
		return QueryResult::Value({{"asked", true}, {"device", before}});
	}
	if (query == "scenario")
	{
		const auto id = StringMember(params, "id").value_or("");
		if (!_target.LoadScenario(id))
		{
			return QueryResult::Error("no scenario " + id + "; ask game.scenarios for them");
		}
		_control.Cancel();
		return QueryResult::Value({{"loading", id}});
	}
	if (query == "seed")
	{
		if (params.contains("seed"))
		{
			const auto seed = NumberMember(params, "seed");
			if (!seed.has_value() || *seed < 0.0 || *seed > static_cast<double>(std::numeric_limits<uint32_t>::max()) ||
			    std::floor(*seed) != *seed)
			{
				return QueryResult::Error("game.seed's seed is a whole number from 0 to 4294967295");
			}
			const auto date = NumberMember(params, "date");
			if (params.contains("date") && (!date.has_value() || std::floor(*date) != *date))
			{
				return QueryResult::Error("game.seed's date is whole seconds since 1970");
			}
			const auto wallClockParam = params.find("wall_clock");
			const bool wallClock =
			    wallClockParam != params.end() && wallClockParam->is_boolean() && wallClockParam->get<bool>();
			if (wallClock && date.has_value())
			{
				return QueryResult::Error("give a date or wall_clock, not both");
			}
			const auto pauseParam = params.find("pause_on_load");
			_pauseOnLoad = pauseParam == params.end() || !pauseParam->is_boolean() || pauseParam->get<bool>();
			_target.SetSeed(static_cast<uint32_t>(*seed),
			                wallClock ? std::nullopt
			                          : std::optional(date.has_value() ? static_cast<int64_t>(*date) : k_SeededDate));
		}
		else if (params.contains("date") || params.contains("wall_clock") || params.contains("pause_on_load"))
		{
			return QueryResult::Error("date, wall_clock and pause_on_load go with a seed");
		}
		const auto pinned = _target.GetPinnedDate();
		return QueryResult::Value({
		    {"seed", _target.GetSeed()},
		    {"date", pinned.has_value() ? Json(*pinned) : Json(nullptr)},
		    {"ticks", _target.GetTicks()},
		    {"fixed_ms", _target.GetFixedFrameTime().has_value() ? Json(*_target.GetFixedFrameTime()) : Json(nullptr)},
		    {"pause_on_load", _pauseOnLoad},
		});
	}
	if (query == "scenario_checks")
	{
		return QueryResult::Value(_target.ScenarioChecks());
	}
	if (query == "scenarios")
	{
		Json items = Json::array();
		for (const auto& scenario : _target.Scenarios())
		{
			items.push_back({
			    {"id", scenario.id},
			    {"name", scenario.name},
			    {"facet", scenario.facet},
			    {"description", scenario.description},
			});
		}
		return QueryResult::Value(std::move(items));
	}
	return QueryResult::Error("no query game." + std::string(query));
}

std::optional<std::string> openblack::inspector::ScenarioLoading(const std::optional<std::string_view>& scenario)
{
	if (!scenario.has_value())
	{
		return std::nullopt;
	}
	return "scenario " + std::string(*scenario);
}

bool openblack::inspector::WriteChangesHeldView(std::string_view query)
{
	// The edits make, move, turn and take out things, and the editor's acts place them
	return query.starts_with("edit.") || query.starts_with("editor.") || query == "creatures.move";
}
