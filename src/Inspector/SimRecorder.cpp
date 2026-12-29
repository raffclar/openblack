/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SimRecorder.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <mutex>
#include <numeric>
#include <optional>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

#include <fmt/format.h>
#include <spdlog/details/log_msg.h>
#include <spdlog/sinks/base_sink.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Camera/Camera.h"
#include "Common/GameRandom.h"
#include "Common/RandomNumberManager.h"
#include "ComponentReflection.h"
#include "Creature/CreatureFeedback.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureObjectBeliefs.h"
#include "Creature/CreaturePhysiology.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureFriends.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Reflection/WorldArchive.h"
#include "ECS/Registry.h"
#include "ECS/SyncedState.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/SimulationSystemInterface.h"
#include "ECS/Systems/SyncChecksumSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "EntityDescription.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Profiler.h"
#include "Simulation/TurnBody.h"
#include "SystemProviders.h"

using namespace openblack;
using namespace openblack::inspector;
using namespace openblack::ecs::components;

namespace openblack::inspector
{

/// Keeps the warnings, errors and critical messages of every log until the record takes them
class SimLogSink final: public spdlog::sinks::base_sink<std::mutex>
{
public:
	struct Message
	{
		sim_checks::LogLevel level {sim_checks::LogLevel::Other};
		std::string text;
	};

	[[nodiscard]] std::vector<Message> Take()
	{
		const std::lock_guard lock(mutex_);
		return std::exchange(_messages, {});
	}

protected:
	void sink_it_(const spdlog::details::log_msg& message) override
	{
		if (message.level < spdlog::level::warn || _messages.size() >= k_MostKept)
		{
			return;
		}
		const auto level = message.level == spdlog::level::critical ? sim_checks::LogLevel::Critical
		                   : message.level == spdlog::level::err    ? sim_checks::LogLevel::Error
		                                                            : sim_checks::LogLevel::Warning;
		_messages.push_back({.level = level, .text = std::string(message.payload.data(), message.payload.size())});
	}
	void flush_() override {}

private:
	/// The most messages that the sink keeps between two records
	static constexpr size_t k_MostKept = 256;
	std::vector<Message> _messages;
};

} // namespace openblack::inspector

namespace
{

/// Where a slap lands by default, as a share of the creature's height
constexpr double k_SlapHeight = 0.5;
/// The most desires, beliefs and opinions that a record shows
constexpr size_t k_TopItems = 5;
constexpr double k_BytesPerMegabyte = 1024.0 * 1024.0;

/// The ranges of the creature's values, from the comments on their fields. The audit checks them against the game.
constexpr sim_checks::Range k_Unit {.lowest = 0.0f, .highest = 1.0f};
constexpr sim_checks::Range k_Signed {.lowest = -1.0f, .highest = 1.0f};

const ecs::Registry* RegistryOrNone()
{
	return Locator::entitiesRegistry::has_value() ? &Locator::entitiesRegistry::value() : nullptr;
}

/// The player's first creature, or else the first creature with a mind
std::optional<entt::entity> RecordedCreature(const ecs::Registry& registry)
{
	if (Locator::playerSystem::has_value())
	{
		if (const auto primary = Locator::playerSystem::value().GetPrimaryCreature(PlayerNames::PLAYER_ONE);
		    primary.has_value() && registry.Valid(*primary) && registry.AllOf<CreatureMindState>(*primary))
		{
			return primary;
		}
	}
	std::optional<entt::entity> first;
	registry.Each<const CreatureMindState>([&first](entt::entity entity, const CreatureMindState&) {
		if (!first.has_value() || entity < *first)
		{
			first = entity;
		}
	});
	return first;
}

/// Goes through a component's fields as JSON: each number is checked, and the sizes of the lists add up by their path,
/// the places in a list left out of the path
void Walk(const Json& value, const std::string& path, uint32_t turn, std::vector<sim_checks::Flag>& flags,
          std::map<std::string, size_t, std::less<>>& lists)
{
	if (value.is_number_float())
	{
		if (auto flag = sim_checks::CheckValue(path, value.get<double>(), std::nullopt, turn); flag.has_value())
		{
			flags.push_back(std::move(*flag));
		}
		return;
	}
	if (value.is_array())
	{
		lists[path] += value.size();
		const auto inner = path + "[]";
		for (const auto& item : value)
		{
			Walk(item, inner, turn, flags, lists);
		}
		return;
	}
	if (value.is_object())
	{
		// The wait step of an agenda is the only step that can have an infinite time
		const auto kind = value.find("kind");
		const bool waitStep = kind != value.end() && kind->is_number_integer() &&
		                      kind->get<int64_t>() == static_cast<int64_t>(creature_mind::Step::Kind::Wait);
		for (const auto& [key, item] : value.items())
		{
			const auto inner = fmt::format("{}.{}", path, key);
			if (item.is_number_float() && sim_checks::IsEndlessWait(inner, waitStep, item.get<double>()))
			{
				continue;
			}
			Walk(item, inner, turn, flags, lists);
		}
	}
}

/// FNV-1a over bytes, as ecs.hash makes its hash
constexpr uint64_t k_HashOffset = 14695981039346656037ull;
constexpr uint64_t k_HashPrime = 1099511628211ull;
void Mix(uint64_t& hash, const void* data, size_t size)
{
	const auto* bytes = static_cast<const unsigned char*>(data);
	for (size_t i = 0; i < size; ++i)
	{
		hash = (hash ^ bytes[i]) * k_HashPrime;
	}
}

/// The hash that ecs.hash gives with no parameters: the entities in the order of their ids, each with its transform
uint64_t TransformHash(const ecs::Registry& registry)
{
	std::vector<std::pair<entt::entity, const Transform*>> entities;
	registry.Each<const Transform>(
	    [&entities](entt::entity entity, const Transform& transform) { entities.emplace_back(entity, &transform); });
	std::ranges::sort(entities, {}, &std::pair<entt::entity, const Transform*>::first);
	uint64_t hash = k_HashOffset;
	for (const auto& [entity, placed] : entities)
	{
		const auto id = entt::to_integral(entity);
		Mix(hash, &id, sizeof(id));
		const auto& transform = *placed;
		Mix(hash, &transform.position, sizeof(transform.position));
		Mix(hash, &transform.rotation, sizeof(transform.rotation));
		Mix(hash, &transform.scale, sizeof(transform.scale));
	}
	return hash;
}

Json FlagJson(const sim_checks::Flag& flag)
{
	return {
	    {"kind", sim_checks::Name(flag.kind)},
	    {"what", flag.what},
	    {"turn", flag.turn},
	    {"detail", flag.detail},
	};
}

std::string_view RestName(CreatureNeeds::Rest rest)
{
	switch (rest)
	{
	case CreatureNeeds::Rest::Awake:
		return "awake";
	case CreatureNeeds::Rest::Asleep:
		return "asleep";
	case CreatureNeeds::Rest::Resting:
		return "resting";
	case CreatureNeeds::Rest::Unconscious:
		return "unconscious";
	}
	return "unknown";
}

std::string ActionName(uint32_t action, const creature_mind_tables::Tables* tables)
{
	if (tables != nullptr && action < tables->actions.size())
	{
		return {tables->actions[action].name};
	}
	return std::to_string(action);
}

/// The action that the creature carries out now and the number of the plan or agenda it is part of: its plan's action
/// while a plan is active, else the action that its idle mind started
std::optional<CreatureMindState::ActionUnderway> CurrentAction(const CreatureMindState& mind)
{
	if (mind.planActive && mind.planner.current.has_value())
	{
		return CreatureMindState::ActionUnderway {.serial = mind.planSerial,
		                                          .action = static_cast<uint32_t>(mind.planner.current->action)};
	}
	return mind.underway;
}

/// A stage of the profiler that takes less time than this each turn is left out of the record
constexpr float k_LeastStageMs = 0.005f;

/// The glow and spark sprites that the highlights of the world hold now. Each highlight holds one glow, and a gold scroll
/// also holds one sprite for each of its sparks. A sprite that no highlight holds is not in this count.
size_t HeldHighlightSprites(const ecs::Registry& registry)
{
	size_t held = 0;
	const auto valid = [&registry](entt::entity sprite) { return sprite != entt::null && registry.Valid(sprite); };
	registry.Each<const ScriptHighlight>([&held, &valid](entt::entity /*unused*/, const ScriptHighlight& highlight) {
		held += (valid(highlight.glow) ? 1 : 0) + static_cast<size_t>(std::ranges::count_if(highlight.sparkSprites, valid));
	});
	return held;
}

} // namespace

std::optional<std::vector<sim_checks::StuckLimit>> openblack::inspector::ParseStuckLimits(const Json& table)
{
	const auto rows = table.find("limits");
	if (!table.is_object() || rows == table.end() || !rows->is_array())
	{
		return std::nullopt;
	}
	std::vector<sim_checks::StuckLimit> limits;
	for (const auto& row : *rows)
	{
		const auto key = StringMember(row, "key");
		if (!key.has_value())
		{
			return std::nullopt;
		}
		const auto turns = NumberMember(row, "turns");
		if (turns.has_value() && (*turns < 0.0 || std::floor(*turns) != *turns))
		{
			return std::nullopt;
		}
		limits.push_back(
		    {.key = *key, .turns = turns.has_value() ? std::optional(static_cast<uint32_t>(*turns)) : std::nullopt});
	}
	return limits;
}

SimProvider::SimProvider(const entt::meta_ctx& context)
    : _context(context)
{
}

SimProvider::~SimProvider()
{
	StopRecord();
}

std::vector<QueryDescription> SimProvider::Describe() const
{
	return {
	    {.name = "state",
	     .description = "The fast simulation mode, the fixed frame time and the run record that the game writes",
	     .parameters = {},
	     .kind = ResultKind::Object,
	     .needsNear = false},
	    {.name = "fast",
	     .description = "Turns the fast simulation mode on or off. In the mode the game plays its frames one after the "
	                    "other and draws none or only some. Each frame takes the fixed frame time, so that the turns are "
	                    "the same at any speed. The state after",
	     .parameters = {{.name = "on", .type = "boolean", .description = "The fast mode on or off", .required = true},
	                    {.name = "draw_every",
	                     .type = "integer",
	                     .description = "Draw one frame in this many (0 for no frame)",
	                     .required = false},
	                    {.name = "frame_ms",
	                     .type = "integer",
	                     .description = "The fixed game time of each frame, 1 to 1000 (20 by default when the mode turns "
	                                    "on with no fixed frame time; 0 for the wall clock)",
	                     .required = false},
	                    {.name = "until_turn",
	                     .type = "integer",
	                     .description = "Stop the game at this turn (0 for never)",
	                     .required = false}},
	     .kind = ResultKind::Object,
	     .needsNear = false,
	     .writes = true},
	    {.name = "record",
	     .description = "Starts the run record in a file of JSON lines, or stops it with stop. The state after",
	     .parameters = {{.name = "path", .type = "string", .description = "The file to write", .required = false},
	                    {.name = "every",
	                     .type = "integer",
	                     .description = "Write a record each time this many turns go by (100 by default)",
	                     .required = false},
	                    {.name = "limits",
	                     .type = "string",
	                     .description = "The JSON table of how long a plan or an activity can stay the same",
	                     .required = false},
	                    {.name = "parts",
	                     .type = "boolean",
	                     .description = "Also keep the hash of the transforms of the entities of each component",
	                     .required = false},
	                    {.name = "fields",
	                     .type = "boolean",
	                     .description = "As parts, and the synced hash of each field of each component too",
	                     .required = false},
	                    {.name = "stop", .type = "boolean", .description = "Stop the record", .required = false}},
	     .kind = ResultKind::Object,
	     .needsNear = false,
	     .writes = true},
	    {.name = "feedback",
	     .description = "The player's hand strokes or slaps the player's creature, as the button would: it takes hold of "
	                    "the creature by a command first. With release, or kind release, it lets go, and the creature "
	                    "learns from the sum. The right button let go, input.release or input.gesture also lets go. The "
	                    "command does not wait for the clocks of the hand. The body refuses a stroke until it is more "
	                    "than four fifths through its action, and a slap until it is more than about a third through: an "
	                    "answer of busy is no stroke or slap, and the sum does not change",
	     .parameters = {{.name = "kind", .type = "string", .description = "stroke, slap or release", .required = true},
	                    {.name = "id",
	                     .type = "integer",
	                     .description = "The creature (the player's creature by default)",
	                     .required = false},
	                    {.name = "part",
	                     .type = "integer",
	                     .description = "The part stroked, 0 (the head) to 8 (the left hand); 3, the belly, by default",
	                     .required = false},
	                    {.name = "height",
	                     .type = "number",
	                     .description = "Where the slap lands, as a share of the creature's height (0.5 by default)",
	                     .required = false},
	                    {.name = "gentle", .type = "boolean", .description = "A gentle slap", .required = false},
	                    {.name = "release", .type = "boolean", .description = "Let go afterwards", .required = false}},
	     .kind = ResultKind::Object,
	     .needsNear = false,
	     .writes = true},
	    {.name = "sample",
	     .description = "The record of the game now: the player's creature, the counts, the times, and the problems in "
	                    "its values. Only the records keep the times of the turns and the frames",
	     .parameters = {},
	     .kind = ResultKind::Object,
	     .needsNear = false},
	    {.name = "flags",
	     .description = "The problems that the stability checks found since the record started",
	     .parameters = {},
	     .kind = ResultKind::List,
	     .needsNear = false},
	    {.name = "limits",
	     .description = "The limits of how long a plan or an activity can stay the same, and the longest time that each "
	                    "stayed the same in this record",
	     .parameters = {},
	     .kind = ResultKind::Object,
	     .needsNear = false},
	};
}

Json SimProvider::State() const
{
	const auto& settings = Locator::simulation::value().GetSettings();
	std::optional<uint32_t> fixed;
	if (Locator::time::has_value())
	{
		if (const auto frame = Locator::time::value().GetFixedFrameTime(); frame.has_value())
		{
			fixed = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(*frame).count());
		}
	}
	return {
	    {"fast", settings.fast},
	    {"draw_every", settings.drawEvery},
	    {"pace_to_wall_clock", settings.paceToWallClock},
	    {"until_turn", settings.untilTurn.has_value() ? Json(*settings.untilTurn) : Json(nullptr)},
	    {"frame_ms", fixed.has_value() ? Json(*fixed) : Json(nullptr)},
	    {"turn", Locator::time::has_value() ? Locator::time::value().GetTurn() : 0},
	    {"recording", _out.has_value()},
	    {"path", _out.has_value() ? Json(_path.generic_string()) : Json(nullptr)},
	    {"every", _every},
	    {"records", _records},
	    {"flags", _flags.size()},
	};
}

QueryResult SimProvider::Run(std::string_view query, const QueryContext& context)
{
	const auto& params = context.params;
	if (query == "state")
	{
		return QueryResult::Value(State());
	}
	if (query == "fast")
	{
		const auto on = BoolMember(params, "on");
		if (!on.has_value())
		{
			return QueryResult::Error("sim.fast needs on, true or false");
		}
		auto settings = Locator::simulation::value().GetSettings();
		settings.fast = *on;
		if (const auto draw = NumberMember(params, "draw_every"); draw.has_value())
		{
			if (*draw < 0.0 || std::floor(*draw) != *draw)
			{
				return QueryResult::Error("draw_every is a whole number from 0");
			}
			settings.drawEvery = static_cast<uint32_t>(*draw);
		}
		if (const auto until = NumberMember(params, "until_turn"); until.has_value())
		{
			if (*until < 0.0 || std::floor(*until) != *until)
			{
				return QueryResult::Error("until_turn is a whole number from 0");
			}
			settings.untilTurn = *until == 0.0 ? std::nullopt : std::optional(static_cast<uint32_t>(*until));
		}
		auto& time = Locator::time::value();
		if (const auto ms = NumberMember(params, "frame_ms"); ms.has_value())
		{
			if (*ms < 0.0 || *ms > sim_run::k_LongestFrameMs || std::floor(*ms) != *ms)
			{
				return QueryResult::Error("frame_ms is a whole number of milliseconds from 0 (the wall clock) to 1000");
			}
			time.SetFixedFrameTime(*ms == 0.0 ? std::nullopt
			                                  : std::optional(std::chrono::milliseconds(static_cast<uint32_t>(*ms))));
		}
		else if (settings.fast && !time.GetFixedFrameTime().has_value())
		{
			time.SetFixedFrameTime(std::chrono::milliseconds(sim_run::k_DefaultFastFrameMs));
		}
		// The inspector steps the game by its own clock: the normal speed waits for no wall clock
		settings.paceToWallClock = false;
		Locator::simulation::value().SetSettings(settings);
		return QueryResult::Value(State());
	}
	if (query == "record")
	{
		if (BoolMember(params, "stop").value_or(false))
		{
			StopRecord();
			return QueryResult::Value(State());
		}
		const auto path = StringMember(params, "path");
		if (!path.has_value())
		{
			return QueryResult::Error("sim.record needs a path, or stop");
		}
		const auto every = NumberMember(params, "every").value_or(sim_run::Request::k_DefaultRecordEvery);
		if (every < 1.0 || std::floor(every) != every)
		{
			return QueryResult::Error("every is a whole number of turns from 1");
		}
		const auto limits = StringMember(params, "limits");
		_hashParts = BoolMember(params, "fields").value_or(false)  ? sim_run::HashDetail::Fields
		             : BoolMember(params, "parts").value_or(false) ? sim_run::HashDetail::Components
		                                                           : sim_run::HashDetail::None;
		if (const auto error = StartRecord(*path, static_cast<uint32_t>(every),
		                                   limits.has_value() ? std::optional(std::filesystem::path(*limits)) : std::nullopt);
		    error.has_value())
		{
			return QueryResult::Error(*error);
		}
		return QueryResult::Value(State());
	}
	if (query == "feedback")
	{
		return Feedback(params);
	}
	if (query == "sample")
	{
		std::vector<sim_checks::Flag> flags;
		const auto turn = simulation::WholeTurns();
		auto record = Sample(turn, _frame, false, flags);
		Json problems = Json::array();
		for (const auto& flag : flags)
		{
			problems.push_back(FlagJson(flag));
		}
		record["flags"] = std::move(problems);
		return QueryResult::Value(std::move(record));
	}
	if (query == "flags")
	{
		Json items = Json::array();
		for (const auto& flag : _flags)
		{
			items.push_back(FlagJson(flag));
		}
		return QueryResult::Value(std::move(items));
	}
	if (query == "limits")
	{
		Json limits = Json::array();
		for (const auto& limit : _stuck.Limits())
		{
			limits.push_back({{"key", limit.key}, {"turns", limit.turns.has_value() ? Json(*limit.turns) : Json(nullptr)}});
		}
		Json longest = Json::array();
		for (const auto& run : _stuck.LongestRuns())
		{
			longest.push_back(
			    {{"key", run.key}, {"turns", run.turns}, {"limit", run.limit.has_value() ? Json(*run.limit) : Json(nullptr)}});
		}
		return QueryResult::Value({{"limits", std::move(limits)}, {"longest", std::move(longest)}});
	}
	return QueryResult::Error("no query sim." + std::string(query));
}

std::optional<std::string> SimProvider::StartRecord(const std::filesystem::path& path, uint32_t every,
                                                    const std::optional<std::filesystem::path>& limitsPath)
{
	std::vector<sim_checks::StuckLimit> limits;
	if (limitsPath.has_value())
	{
		std::ifstream file(*limitsPath);
		const std::string text((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
		const auto table = file ? Parse(text) : std::nullopt;
		const auto parsed = table.has_value() ? ParseStuckLimits(*table) : std::nullopt;
		if (!parsed.has_value())
		{
			return "the limits file " + limitsPath->generic_string() + " is not a table of limits";
		}
		limits = *parsed;
	}
	StopRecord();
	std::error_code error;
	if (path.has_parent_path())
	{
		std::filesystem::create_directories(path.parent_path(), error);
	}
	_out.emplace(path, std::ios::out | std::ios::trunc);
	if (!*_out)
	{
		_out.reset();
		return "the record cannot open " + path.generic_string();
	}
	_path = path;
	_every = every;
	_records = 0;
	_lastTurn.reset();
	_started = std::chrono::steady_clock::now();
	_stuck = sim_checks::StuckTracker(std::move(limits));
	_growth = sim_checks::GrowthTracker();
	_turnTime = sim_checks::TurnTimeTrend();
	_flags.clear();
	_flagged.clear();
	// The record sees the messages of every log
	_sink = std::make_shared<SimLogSink>();
	spdlog::apply_all([this](const std::shared_ptr<spdlog::logger>& logger) { logger->sinks().push_back(_sink); });
	// The record keeps the times of the stages
	if (Locator::profiler::has_value())
	{
		Locator::profiler::value().SetReader(Profiler::Reader::RunRecord, true);
	}
	// The times so far are not the record's
	[[maybe_unused]] const auto before = Locator::simulation::value().TakeTimings();
	// The record keeps the synced part of the world at the end of each turn that it records
	_synced.clear();
	Locator::simulation::value().SetTurnEndWatcher([this](uint32_t turn) { TurnEnded(turn); });
	if (Locator::syncChecksumSystem::has_value())
	{
		Locator::syncChecksumSystem::value().SetHashListener(
		    [this](uint32_t turn, const synced_state::Hash& hash) { HashEnded(turn, hash); });
	}
	auto start = State();
	start["type"] = "start";
	start["seed"] = Locator::rng::has_value() ? Json(Locator::rng::value().GetRunSeed()) : Json(nullptr);
	*_out << Dump(start) << '\n';
	_out->flush();
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Simulation record: {} every {} turns", path.generic_string(), every);
	return std::nullopt;
}

void SimProvider::StopRecord()
{
	if (Locator::profiler::has_value())
	{
		Locator::profiler::value().SetReader(Profiler::Reader::RunRecord, false);
	}
	if (Locator::simulation::has_value())
	{
		Locator::simulation::value().SetTurnEndWatcher({});
	}
	if (Locator::syncChecksumSystem::has_value())
	{
		Locator::syncChecksumSystem::value().SetHashListener({});
	}
	_synced.clear();
	if (_sink != nullptr)
	{
		spdlog::apply_all([this](const std::shared_ptr<spdlog::logger>& logger) {
			auto& sinks = logger->sinks();
			sinks.erase(std::remove(sinks.begin(), sinks.end(), _sink), sinks.end());
		});
		_sink.reset();
	}
	if (!_out.has_value())
	{
		return;
	}
	std::map<std::string, size_t> counts;
	for (const auto& flag : _flags)
	{
		++counts[std::string(sim_checks::Name(flag.kind))];
	}
	Json longest = Json::array();
	for (const auto& run : _stuck.LongestRuns())
	{
		longest.push_back(
		    {{"key", run.key}, {"turns", run.turns}, {"limit", run.limit.has_value() ? Json(*run.limit) : Json(nullptr)}});
	}
	// The end line tells when the player lost the game, because then the run ends before its last turn
	const auto* registry = RegistryOrNone();
	const Json end = {
	    {"type", "end"},
	    {"turn", Locator::time::has_value() ? Locator::time::value().GetTurn() : 0},
	    {"records", _records},
	    {"wall_s", std::chrono::duration<double>(std::chrono::steady_clock::now() - _started).count()},
	    {"flag_counts", counts},
	    {"longest", std::move(longest)},
	    {"game_over", registry != nullptr && registry->Context().gameOver},
	};
	*_out << Dump(end) << '\n';
	_out->close();
	_out.reset();
}

void SimProvider::TurnEnded(uint32_t turn)
{
	const auto* registry = RegistryOrNone();
	if (!_out.has_value() || _every == 0 || turn % _every != 0 || registry == nullptr)
	{
		return;
	}
	// The values of the systems that the checksum mixes, as the turn left them
	Synced synced {.turn = turn};
	if (Locator::scriptMusicSystem::has_value())
	{
		synced.music = Locator::scriptMusicSystem::value().GetMusic().SyncedValues();
	}
	if (Locator::terrainSystem::has_value() && Locator::terrainSystem::value().IsLoaded())
	{
		synced.land = Locator::terrainSystem::value().LandDigest();
	}
	if (Locator::gameRandom::has_value())
	{
		const auto& random = Locator::gameRandom::value();
		synced.random = std::pair {random.GetSeeds().synced, random.GetSyncedDraws()};
	}
	// The hash of the entities and of every saved component, but for the parts that only show the world on this computer.
	// The checksum of a network game hashed the same world in this turn, so the record uses that hash when it has one.
	// When that hash waits for the draw of the frame, the record takes it when it ends (HashEnded).
	const bool byField = _hashParts == sim_run::HashDetail::Fields;
	auto* checksums = Locator::syncChecksumSystem::has_value() ? &Locator::syncChecksumSystem::value() : nullptr;
	if (checksums != nullptr && !byField && checksums->HashWaits(turn))
	{
		_synced.push_back(std::move(synced));
		return;
	}
	const auto* checksumHash = checksums != nullptr ? checksums->GetHashOfTurn(turn, byField) : nullptr;
	synced_state::Hash ownHash;
	if (checksumHash == nullptr)
	{
		Locator::entitiesRegistry::value().GiveRowMarks(_hashMemo.marks);
		ownHash = synced_state::HashOf(registry->Underlying(), _context, synced_state::PresentationParts(), byField, {},
		                               nullptr, nullptr, &_hashMemo);
	}
	AddHash(synced, checksumHash != nullptr ? *checksumHash : ownHash);
	_synced.push_back(std::move(synced));
}

void SimProvider::HashEnded(uint32_t turn, const synced_state::Hash& hash)
{
	const auto waiting =
	    std::ranges::find_if(_synced, [turn](const Synced& synced) { return synced.turn == turn && synced.value.is_null(); });
	if (waiting != _synced.end())
	{
		AddHash(*waiting, hash);
	}
}

void SimProvider::AddHash(Synced& synced, const synced_state::Hash& hash)
{
	Json value = {{"hash", fmt::format("{:016x}", hash.hash)}};
	// A component with no registration is left out of the hash: tell of each name once, and show the names in the record
	if (!hash.unregistered.empty())
	{
		value["unregistered"] = hash.unregistered;
		if (const auto fresh = _unregisteredTold.Fresh(hash.unregistered); !fresh.empty())
		{
			if (const auto logger = spdlog::get("game"); logger != nullptr)
			{
				logger->error("{}", synced_state::UnregisteredLine(fresh));
			}
		}
	}
	// The music that the scripts start is synced too
	auto stateHash = hash.hash;
	if (synced.music.has_value())
	{
		value["script_music"] = *synced.music;
		stateHash = synced_state::MixValues(stateHash, *synced.music);
	}
	// The land is synced too, as the checksum of the turn mixes it
	if (synced.land.has_value())
	{
		value["land"] = fmt::format("{:016x}", *synced.land);
		const std::array land {static_cast<int64_t>(*synced.land)};
		stateHash = synced_state::MixValues(stateHash, land);
	}
	if (synced.random.has_value())
	{
		const auto [seed, draws] = *synced.random;
		value["seed"] = seed;
		value["draws"] = draws;
		// The checksum that a network game compares each turn
		value["checksum"] = fmt::format("{:016x}", synced_state::Checksum(stateHash, seed, draws));
	}
	// The record keeps the parts of the hash only when the tool asks for them
	if (_hashParts != sim_run::HashDetail::None)
	{
		Json parts = Json::object();
		for (const auto& [name, part] : hash.parts)
		{
			parts[name] = fmt::format("{:016x}", part);
		}
		value["parts"] = std::move(parts);
	}
	synced.value = std::move(value);
}

bool SimProvider::Keep(const sim_checks::Flag& flag)
{
	// A value that stays wrong flags once, not at each record
	const bool once = flag.kind == sim_checks::FlagKind::NotANumber || flag.kind == sim_checks::FlagKind::OutOfRange;
	if (once)
	{
		const auto key = std::string(sim_checks::Name(flag.kind)) + ":" + flag.what;
		if (!_flagged.insert(key).second)
		{
			return false;
		}
	}
	_flags.push_back(flag);
	return true;
}

void SimProvider::Frame(uint64_t frame)
{
	_frame = frame;
	if (!_out.has_value() || !Locator::time::has_value())
	{
		return;
	}
	// The record comes after each whole turn. A turn that waits between two players to continue is not whole yet.
	const auto turn = simulation::WholeTurns();
	if (_lastTurn == turn)
	{
		return;
	}
	_lastTurn = turn;
	if (turn % _every != 0)
	{
		return;
	}
	std::vector<sim_checks::Flag> found;
	auto record = Sample(turn, frame, true, found);
	if (_sink != nullptr)
	{
		for (const auto& message : _sink->Take())
		{
			if (auto flag = sim_checks::CheckLogMessage(message.level, message.text, turn); flag.has_value())
			{
				found.push_back(std::move(*flag));
			}
		}
	}
	Json problems = Json::array();
	for (const auto& flag : found)
	{
		if (Keep(flag))
		{
			problems.push_back(FlagJson(flag));
			if (flag.kind != sim_checks::FlagKind::Log)
			{
				SPDLOG_LOGGER_WARN(spdlog::get("game"), "Simulation check at turn {}: {} {}: {}", flag.turn,
				                   sim_checks::Name(flag.kind), flag.what, flag.detail);
			}
		}
	}
	record["type"] = "record";
	// The seeds and the count of the synced draws: two runs with the same draws in the same order keep the same
	if (Locator::gameRandom::has_value())
	{
		const auto& random = Locator::gameRandom::value();
		const auto seeds = random.GetSeeds();
		record["seeds"] = {seeds.synced, seeds.local};
		record["draws"] = random.GetSyncedDraws();
	}
	// The synced part of the world at the end of the turn, which the frame rate must not change. A turn that ended
	// before the turn of this record gets a line of its own, so that each recorded turn keeps its synced part. The hash of
	// a turn can wait for the draw of the frame, as when the turn played beside the draw of the frame before. That turn
	// stays in the list, and a later record writes it in a line of its own.
	std::vector<Synced> waiting;
	for (auto& synced : _synced)
	{
		if (synced.value.is_null())
		{
			waiting.push_back(std::move(synced));
			continue;
		}
		if (synced.turn == turn)
		{
			record["synced"] = std::move(synced.value);
			continue;
		}
		const Json line = {{"type", "synced"}, {"turn", synced.turn}, {"frame", frame}, {"synced", std::move(synced.value)}};
		*_out << Dump(line) << '\n';
	}
	_synced = std::move(waiting);
	record["flags"] = std::move(problems);
	*_out << Dump(record) << '\n';
	_out->flush();
	++_records;
}

Json SimProvider::Sample(uint32_t turn, uint64_t frame, bool track, std::vector<sim_checks::Flag>& flags)
{
	auto& simulation = Locator::simulation::value();
	const auto timings = track ? simulation.TakeTimings() : sim_run::Timings {};
	const auto memory = simulation.ProcessMemoryBytes();
	Json record = {
	    {"turn", turn},
	    {"frame", frame},
	    {"wall_s", std::chrono::duration<double>(std::chrono::steady_clock::now() - _started).count()},
	    {"turn_ms", timings.TurnAverageMs()},
	    {"turn_ms_max", timings.turnLongestMs},
	    {"turn_cpu_ms", timings.TurnCpuAverageMs().has_value() ? Json(*timings.TurnCpuAverageMs()) : Json(nullptr)},
	    {"turns", timings.turns},
	    {"record_ms", timings.RecordAverageMs()},
	    {"record_ms_max", timings.recordLongestMs},
	    {"frame_ms", timings.FrameAverageMs()},
	    {"frame_ms_max", timings.frameLongestMs},
	    {"frames", timings.frames},
	    {"memory_mb", memory.has_value() ? Json(static_cast<double>(*memory) / k_BytesPerMegabyte) : Json(nullptr)},
	};
	// The stages of the profiler that took the most time, in milliseconds for each turn
	if (timings.turns > 0)
	{
		Json stages = Json::object();
		for (size_t i = 0; i < timings.stageTotalMs.size() && i < Profiler::k_StageNames.size(); ++i)
		{
			const auto perTurn = timings.stageTotalMs[i] / static_cast<float>(timings.turns);
			if (perTurn >= k_LeastStageMs)
			{
				stages[fmt::format("{}:{}", i, Profiler::k_StageNames.at(i))] = perTurn;
			}
		}
		record["stages"] = std::move(stages);
	}
	if (track && timings.turns > 0)
	{
		// The processor time of the turns, when the system gives it: other load on the machine does not make it longer
		const auto cpuMs = timings.TurnCpuAverageMs();
		if (auto flag = _turnTime.Observe(cpuMs.value_or(timings.TurnAverageMs()), turn); flag.has_value())
		{
			flag->what = cpuMs.has_value() ? "turn_cpu_ms" : "turn_ms";
			flags.push_back(std::move(*flag));
		}
	}
	if (Locator::camera::has_value())
	{
		const auto eye = Locator::camera::value().GetOrigin();
		const auto focus = Locator::camera::value().GetFocus();
		record["camera"] = {eye.x, eye.y, eye.z, focus.x, focus.y, focus.z};
	}
	const auto* registry = RegistryOrNone();
	if (registry == nullptr)
	{
		record["creature"] = nullptr;
		return record;
	}
	// The counts of the entities by their components, and the reactions now in the world
	Json counts = Json::object();
	size_t entities = 0;
	const auto sizeOf = [registry](const entt::type_info& type) {
		const auto* storage = registry->Underlying().storage(type.hash());
		return storage != nullptr ? storage->size() : size_t {0};
	};
	// A villager, an animal or a creature keeps what it is reacting to and its memory of reactions for all its life. The
	// count of these cannot be more than the count of the villagers, animals and creatures.
	const auto livings =
	    sizeOf(entt::type_id<Villager>()) + sizeOf(entt::type_id<Animal>()) + sizeOf(entt::type_id<Creature>());
	for (const auto& [id, storage] : registry->Underlying().storage())
	{
		const auto& type = reflection::StorageType(storage);
		if (type == entt::type_id<entt::entity>())
		{
			continue;
		}
		const auto name = reflection::ShortTypeName(type);
		if (type == entt::type_id<Transform>())
		{
			entities = storage.size();
		}
		if (track)
		{
			std::optional<size_t> limit;
			if (type == entt::type_id<LivingReaction>())
			{
				limit = livings;
			}
			else if (type == entt::type_id<ScriptHighlightGlow>())
			{
				// The glow and spark sprites come and go with their highlights. Their count grows when a script puts up
				// a new highlight or a gold scroll starts its sparks, but it is not more than the sprites that the
				// highlights hold. Sprites that no highlight holds are above this limit, thus they can flag.
				limit = HeldHighlightSprites(*registry);
			}
			if (auto flag = _growth.Observe("count:" + std::string(name), storage.size(), turn, limit); flag.has_value())
			{
				flags.push_back(std::move(*flag));
			}
		}
		if (!storage.empty())
		{
			counts[std::string(name)] = storage.size();
		}
	}
	record["entities"] = entities;
	// How many entities the world made and lost since it started: a count that two computers do not share shows a step
	// that made or removed an entity outside the turns
	record["entities_made"] = registry->GetEntitiesMade();
	record["entities_gone"] = registry->GetEntitiesGone();
	record["hash"] = fmt::format("{:016x}", TransformHash(*registry));
	// The hashes of the transforms of the entities of each component, to find what made two runs part
	if (_hashParts != sim_run::HashDetail::None)
	{
		Json parts = Json::object();
		for (const auto& [id, storage] : registry->Underlying().storage())
		{
			const auto& type = reflection::StorageType(storage);
			if (type == entt::type_id<entt::entity>() || storage.empty())
			{
				continue;
			}
			std::vector<entt::entity> members;
			for (const auto member : storage)
			{
				if (registry->AllOf<Transform>(member))
				{
					members.push_back(member);
				}
			}
			if (members.empty())
			{
				continue;
			}
			std::ranges::sort(members);
			uint64_t hash = k_HashOffset;
			for (const auto member : members)
			{
				const auto value = entt::to_integral(member);
				Mix(hash, &value, sizeof(value));
				const auto& transform = registry->Get<const Transform>(member);
				Mix(hash, &transform.position, sizeof(transform.position));
				Mix(hash, &transform.rotation, sizeof(transform.rotation));
				Mix(hash, &transform.scale, sizeof(transform.scale));
			}
			parts[reflection::ShortTypeName(type)] = fmt::format("{:016x}", hash);
		}
		record["hash_parts"] = std::move(parts);
	}
	record["counts"] = std::move(counts);
	const auto reactions = Locator::reactionSystem::has_value() ? Locator::reactionSystem::value().GetReactions().size() : 0;
	record["reactions"] = reactions;
	if (track)
	{
		if (auto flag = _growth.Observe("count:reactions", reactions, turn); flag.has_value())
		{
			flags.push_back(std::move(*flag));
		}
	}
	record["creature"] = CreatureRecord(turn, track, flags);
	return record;
}

Json SimProvider::CreatureRecord(uint32_t turn, bool track, std::vector<sim_checks::Flag>& flags)
{
	const auto& registry = *RegistryOrNone();
	const auto entity = RecordedCreature(registry);
	if (!entity.has_value())
	{
		return nullptr;
	}
	const auto check = [&flags, turn](std::string_view what, double value, std::optional<sim_checks::Range> range) {
		if (auto flag = sim_checks::CheckValue(what, value, range, turn); flag.has_value())
		{
			flags.push_back(std::move(*flag));
		}
	};
	const auto* tables = Locator::creatureMindSystem::has_value() ? Locator::creatureMindSystem::value().GetTables() : nullptr;
	const auto& mind = registry.Get<const CreatureMindState>(*entity);
	Json creature = {{"id", ToId(*entity)}, {"stage", mind.developmentPhase}};

	// The body
	if (const auto* body = registry.TryGet<const Creature>(*entity); body != nullptr)
	{
		creature["size"] = body->size;
		creature["fatness"] = body->fatness;
		creature["strength"] = body->strength;
		creature["alignment"] = body->alignment;
		check("creature.size", body->size, std::nullopt);
		check("creature.fatness", body->fatness, k_Unit);
		check("creature.strength", body->strength, k_Unit);
		check("creature.alignment", body->alignment, k_Signed);
	}
	if (const auto* needs = registry.TryGet<const CreatureNeeds>(*entity); needs != nullptr)
	{
		const auto& body = needs->needs;
		const auto* shape = registry.TryGet<const Creature>(*entity);
		const auto largestEnergy = std::max(1.0f, shape != nullptr ? shape->size : 1.0f);
		creature["age"] = body.age;
		creature["lived_turns"] = body.turns;
		creature["hunger"] = creature_physiology::Hunger(body);
		creature["energy"] = body.energy;
		creature["tiredness"] = body.exhaustion;
		creature["health"] = body.life;
		creature["thirst"] = body.dehydration;
		creature["warmth"] = body.warmth;
		creature["rest"] = RestName(needs->rest);
		check("needs.energy", body.energy, sim_checks::Range {.lowest = 0.0f, .highest = largestEnergy});
		check("needs.exhaustion", body.exhaustion, k_Unit);
		// The payments for a fight can take the life below 0, as in the game
		check("needs.life", body.life, std::nullopt);
		check("needs.dehydration", body.dehydration, k_Unit);
		check("needs.itchiness", body.itchiness, k_Unit);
		check("needs.poo", body.poo, k_Unit);
		check("needs.warmth", body.warmth, k_Signed);
	}

	// The desires
	if (mind.desires.has_value())
	{
		creature["desires"] = DesireItems(*mind.desires, k_TopItems);
		creature["desire_sum"] = mind.desires->sum;
		for (size_t i = 0; i < mind.desires->desires.size(); ++i)
		{
			const auto& desire = mind.desires->desires.at(i);
			const auto name = "desire." + std::string(creature_desires::Name(static_cast<creature_desires::Desire>(i)));
			check(name, desire.value, sim_checks::Range {.lowest = 0.0f, .highest = std::max(desire.max, 0.0f)});
			for (const auto& source : desire.sources)
			{
				check(name + ".source", source.value, std::nullopt);
			}
		}
	}

	// The plan, the activity and the action
	const auto plan = PlanJson(mind, tables);
	creature["plan"] = plan["plan"];
	creature["plan_active"] = mind.planActive;
	creature["plan_serial"] = mind.planSerial;
	creature["activity"] = plan["activity"];
	creature["agenda_steps"] = plan["agenda_steps"];
	// The action it is carrying out: its plan's while a plan is active, else the one the idle mind started
	const auto action = CurrentAction(mind);
	creature["action"] = action.has_value() ? Json(ActionName(action->action, tables)) : Json(nullptr);
	creature["idle_action"] = mind.underway.has_value() ? Json(ActionName(mind.underway->action, tables)) : Json(nullptr);
	creature["last_action_done"] =
	    mind.lastActionDone.has_value() ? Json(ActionName(*mind.lastActionDone, tables)) : Json(nullptr);
	// What the player's hand last told it
	creature["feedback_seconds"] = mind.feedbackSeconds.has_value() ? Json(*mind.feedbackSeconds) : Json(nullptr);
	creature["feedback_was_stroke"] = mind.feedbackWasStroke;
	creature["last_feedback"] = mind.lastFeedback.has_value() ? Json(mind.lastFeedback->value) : Json(nullptr);
	creature["attitude_to_player"] = mind.attitudeToPlayer;
	check("mind.attitude_to_player", mind.attitudeToPlayer, std::nullopt);
	creature["plan_forced"] = mind.planForced;
	creature["emergency"] = mind.emergencyRunning;
	if (track)
	{
		const auto planName =
		    mind.planner.current.has_value() ? ActionName(mind.planner.current->action, tables) : std::string("none");
		for (auto flag : {_stuck.Observe("plan", planName, mind.planSerial, turn),
		                  _stuck.Observe("activity", plan["activity"].get<std::string>(), 0, turn),
		                  _stuck.Observe("action", action.has_value() ? ActionName(action->action, tables) : "none",
		                                 action.has_value() ? action->serial : 0, turn)})
		{
			if (flag.has_value())
			{
				flags.push_back(std::move(*flag));
			}
		}
	}

	// What it reacts to, its leash and its friends
	if (const auto* reaction = registry.TryGet<const LivingReaction>(*entity); reaction != nullptr)
	{
		creature["reaction"] = {{"type", static_cast<uint32_t>(reaction->type)}, {"since", reaction->startTurn}};
	}
	else
	{
		creature["reaction"] = nullptr;
	}
	creature["reacting"] = mind.keptPlan.has_value();
	if (const auto* leash = registry.TryGet<const CreatureLeash>(*entity); leash != nullptr)
	{
		creature["leash"] = {
		    {"worn", leash->worn.has_value()}, {"order", leash->order.has_value()}, {"radius", leash->confinementRadius}};
	}
	else
	{
		creature["leash"] = nullptr;
	}
	if (const auto* friends = registry.TryGet<const CreatureFriends>(*entity); friends != nullptr)
	{
		creature["friends"] = friends->friends;
	}
	else
	{
		creature["friends"] = Json::array();
	}

	// The beliefs, the opinions and the lists of what it learnt
	Json beliefs = Json::array();
	for (const auto* belief : mind.beliefs.HeldNewestFirst())
	{
		if (beliefs.size() >= k_TopItems)
		{
			break;
		}
		beliefs.push_back({{"thing", ToId(belief->thing)}, {"kind", belief->kind}});
	}
	Json byKind = Json::object();
	for (uint32_t kind = 0; kind < creature_object_beliefs::k_KindCount; ++kind)
	{
		if (const auto count = mind.beliefs.Count(kind); count > 0)
		{
			byKind[std::to_string(kind)] = count;
		}
	}
	creature["beliefs"] = {{"count", mind.beliefs.Size()}, {"by_kind", std::move(byKind)}, {"newest", std::move(beliefs)}};
	if (mind.learnt.has_value())
	{
		const auto& learnt = *mind.learnt;
		std::vector<size_t> order(learnt.opinions.size());
		std::iota(order.begin(), order.end(), size_t {0});
		std::ranges::stable_sort(order, [&learnt](size_t a, size_t b) { return learnt.opinions[a] > learnt.opinions[b]; });
		Json opinions = Json::array();
		for (size_t i = 0; i < std::min(k_TopItems, order.size()); ++i)
		{
			opinions.push_back(
			    {{"action", ActionName(static_cast<uint32_t>(order[i]), tables)}, {"value", learnt.opinions[order[i]]}});
		}
		creature["opinions"] = std::move(opinions);
		creature["attitudes"] = learnt.creatures.size();
		creature["thoughts"] = learnt.thoughts.size();
		// A thing it did that feedback can be credited to, as a player sees it: the action, its desire, the kind of
		// thing it acted on, and whether it can learn from it
		const auto contextJson = [&tables](const creature_learning::Context& context) -> Json {
			// How the game's table of desires says a plan for the desire moves the creature's alignment each turn
			std::optional<float> alignmentChange;
			if (Locator::infoConstants::has_value())
			{
				const auto& desires = Locator::infoConstants::value().creatureInitialDesire;
				if (const auto index = static_cast<size_t>(context.desire); index < desires.size())
				{
					alignmentChange = desires.at(index).alignmentChange;
				}
			}
			return {
			    {"action", ActionName(context.action, tables)},
			    {"desire", std::string(creature_desires::Name(context.desire))},
			    {"object", context.object.has_value() ? Json(*context.object) : Json(nullptr)},
			    {"object_kind", context.belief.has_value() ? Json(context.belief->type) : Json(nullptr)},
			    {"alignment_change", alignmentChange.has_value() ? Json(*alignmentChange) : Json(nullptr)},
			    {"learnable", context.learnable},
			    {"running", context.running},
			    {"done", context.done},
			    {"seconds_since", creature_learning::WholeSecondsSince(context)},
			    {"window_seconds", context.windowSeconds},
			};
		};
		// The newest thing it did
		creature["context"] = learnt.contexts.empty() ? Json(nullptr) : contextJson(learnt.contexts.back());
		// The newest thing that it finished and that feedback can still be credited to
		const auto finished = std::ranges::find_if(learnt.contexts.rbegin(), learnt.contexts.rend(), [](const auto& context) {
			return !context.running &&
			       static_cast<float>(creature_learning::WholeSecondsSince(context)) <= context.windowSeconds;
		});
		creature["last_finished"] = finished != learnt.contexts.rend() ? contextJson(*finished) : Json(nullptr);
		check("learnt.alignment", learnt.alignment, k_Signed);
		for (size_t i = 0; i < learnt.opinions.size(); ++i)
		{
			check("learnt.opinion." + ActionName(static_cast<uint32_t>(i), tables), learnt.opinions[i], std::nullopt);
		}
	}
	if (track)
	{
		// The creature keeps only so many beliefs of each kind: a new belief then takes the place of an old one
		if (auto flag = _growth.Observe("list:beliefs", mind.beliefs.Size(), turn, creature_object_beliefs::k_MostBeliefs);
		    flag.has_value())
		{
			flags.push_back(std::move(*flag));
		}
	}

	// Every field of every component of the creature that the inspector can read: its numbers and its lists. A tool
	// that does not need them on each record asks for them on fewer records.
	if (turn % _fieldsEvery != 0)
	{
		return creature;
	}
	std::map<std::string, size_t, std::less<>> lists;
	// The hash of all the fields, to compare two runs. A field that has a meaning only in one run, such as a place in a
	// store of the renderer, stays out of the hash.
	uint64_t stateHash = k_HashOffset;
	for (const auto& [id, storage] : registry.Underlying().storage())
	{
		if (!storage.contains(*entity) || reflection::StorageType(storage) == entt::type_id<entt::entity>())
		{
			continue;
		}
		const auto& type = reflection::StorageType(storage);
		// A component of one run only stays out, as a field of one run does
		if (!reflection::IsReflected(_context, type) || reflection::IsRunOnly(_context, type))
		{
			continue;
		}
		const auto fields = reflection::ComponentToJson(_context, type, storage.value(*entity), reflection::RunFields::Leave);
		const auto text = Dump(fields);
		Mix(stateHash, text.data(), text.size());
		Walk(fields, (reflection::ShortTypeName(type)), turn, flags, lists);
	}
	if (track)
	{
		for (const auto& [path, size] : lists)
		{
			if (auto flag = _growth.Observe("list:" + path, size, turn); flag.has_value())
			{
				flags.push_back(std::move(*flag));
			}
		}
	}
	creature["lists"] = lists.size();
	creature["state_hash"] = fmt::format("{:016x}", stateHash);
	return creature;
}

QueryResult SimProvider::Feedback(const Json& params)
{
	const auto* registry = RegistryOrNone();
	if (registry == nullptr || !Locator::creatureHandSystem::has_value())
	{
		return QueryResult::Error("there is no land or no hand");
	}
	auto creature = RecordedCreature(*registry);
	if (const auto id = params.find("id"); id != params.end())
	{
		creature = FromId(*id);
	}
	if (!creature.has_value() || !registry->Valid(*creature))
	{
		return QueryResult::Error("no creature");
	}
	auto& hand = Locator::creatureHandSystem::value();
	const auto kind = StringMember(params, "kind").value_or("");
	std::string did;
	if (kind == "stroke")
	{
		const auto part = NumberMember(params, "part").value_or(static_cast<double>(creature_feedback::BodyPart::Belly));
		if (part < 0.0 || part >= static_cast<double>(creature_feedback::k_BodyPartCount))
		{
			return QueryResult::Error("part is 0 to 8");
		}
		did = hand.Stroke(*creature, static_cast<creature_feedback::BodyPart>(static_cast<uint8_t>(part))) ? "stroked" : "busy";
	}
	else if (kind == "slap")
	{
		const auto height = static_cast<float>(NumberMember(params, "height").value_or(k_SlapHeight));
		did = hand.Slap(*creature, height, BoolMember(params, "gentle").value_or(false), true) ? "slapped" : "busy";
	}
	else if (kind != "release")
	{
		return QueryResult::Error("kind is stroke, slap or release");
	}
	std::optional<float> sum;
	if (kind == "release" || BoolMember(params, "release").value_or(false))
	{
		if (hand.GetCreature() == *creature)
		{
			sum = hand.GetFeedbackSum();
			hand.Release();
		}
	}
	return QueryResult::Value({
	    {"id", ToId(*creature)},
	    {"did", did.empty() ? Json(nullptr) : Json(did)},
	    {"held", hand.GetCreature().has_value()},
	    {"sum", hand.GetFeedbackSum()},
	    {"released_with", sum.has_value() ? Json(*sum) : Json(nullptr)},
	});
}
