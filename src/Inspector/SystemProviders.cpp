/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "SystemProviders.h"

#include <cmath>

#include <algorithm>
#include <numeric>
#include <string>
#include <utility>
#include <variant>

#include <InspectorQuery.h>

#include "3D/MapCoords.h"
#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureIdleMind.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureMindModel.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureMindView.h"
#include "Creature/CreaturePlanner.h"
#include "Creature/CreatureTreeView.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/AudioEmitter.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FixedOutline.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Wonder.h"
#include "ECS/Components/WorshipChants.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/CreatureReactionNotice.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "Sound/SoundId.h"

using namespace openblack;
using namespace openblack::inspector;
using namespace openblack::ecs::components;

namespace
{

constexpr std::string_view k_NoRegistry = "there is no registry: no land is loaded";
/// A creature's desires are given this many at a time unless asked for more
constexpr size_t k_DefaultTopDesires = 5;
/// An agenda's steps are given only this many from the current one
constexpr size_t k_MostSteps = 8;

Json Point(const glm::vec3& point)
{
	return {point.x, point.y, point.z};
}

Json Id(entt::entity entity)
{
	return entity == entt::null ? Json(nullptr) : Json(ToId(entity));
}

QueryDescription Query(std::string name, std::string description, std::vector<ParameterDescription> parameters = {},
                       ResultKind kind = ResultKind::Object, bool needsNear = false)
{
	return {.name = std::move(name),
	        .description = std::move(description),
	        .parameters = std::move(parameters),
	        .kind = kind,
	        .needsNear = needsNear,
	        .writes = false};
}

ParameterDescription Parameter(std::string name, std::string type, std::string description, bool required)
{
	return {.name = std::move(name), .type = std::move(type), .description = std::move(description), .required = required};
}

/// The entity a request names by its id, if it exists
std::optional<entt::entity> EntityParam(const ecs::Registry& registry, const Json& params, std::string_view key = "id")
{
	const auto it = params.find(key);
	const auto entity = it == params.end() ? std::nullopt : FromId(*it);
	if (!entity.has_value() || !registry.Valid(*entity))
	{
		return std::nullopt;
	}
	return entity;
}

/// The rules of the attributes of the game that runs
creature_tree::AttributeRules RulesOf(const CreatureSources& sources)
{
	const auto* tables = sources.tables ? sources.tables() : nullptr;
	return tables != nullptr ? tables->attributeRules : creature_tree::AttributeRules {};
}

const InfoConstants* Info(const WorldSources& sources)
{
	return sources.info ? sources.info() : nullptr;
}

const ecs::Registry* Registry(const WorldSources& sources)
{
	return sources.registry ? sources.registry() : nullptr;
}

/// The player a request names by number, the first player's by default
int PlayerParam(const Json& params)
{
	return static_cast<int>(NumberMember(params, "player").value_or(0.0));
}

// Creatures

/// The creature a request names, or the only creature when it names none and there is just one
std::variant<entt::entity, std::string> CreatureParam(const ecs::Registry& registry, const Json& params)
{
	if (params.contains("id"))
	{
		const auto entity = EntityParam(registry, params);
		if (!entity.has_value() || !registry.AllOf<CreatureMindState>(*entity))
		{
			return std::string("no creature with a mind has that id");
		}
		return *entity;
	}
	std::vector<entt::entity> creatures;
	registry.Each<const CreatureMindState>(
	    [&creatures](entt::entity entity, const CreatureMindState& /*mind*/) { creatures.push_back(entity); });
	if (creatures.size() == 1)
	{
		return creatures.front();
	}
	return std::string(creatures.empty() ? "there is no creature" : "there are several creatures: give an id (creature.list)");
}

/// Gives the order to the creature that the request names, and answers what came of it
QueryResult GiveOrder(const CreatureSources& sources, const Json& params, const CreatureOrder& order)
{
	const auto* registry = Registry(sources.world);
	if (registry == nullptr)
	{
		return QueryResult::Error(std::string(k_NoRegistry));
	}
	if (!sources.order)
	{
		return QueryResult::Error("this game cannot give orders to a creature");
	}
	const auto creature = CreatureParam(*registry, params);
	if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
	{
		return QueryResult::Error(*problem);
	}
	const auto entity = std::get<entt::entity>(creature);
	const auto result = sources.order(entity, order);
	if (!result.taken)
	{
		return QueryResult::Error("the creature did not take the order: " + result.detail);
	}
	Json answer {{"id", ToId(entity)}, {"taken", true}, {"doing", result.detail}};
	if (!result.warning.empty())
	{
		answer["warning"] = result.warning;
	}
	return QueryResult::Value(std::move(answer));
}

/// The thing that a request names by its object parameter, if it exists
std::variant<entt::entity, std::string> ObjectParam(const ecs::Registry& registry, const Json& params)
{
	const auto object = EntityParam(registry, params, "object");
	if (!object.has_value())
	{
		return std::string("give object: the entity id of a thing that exists");
	}
	return *object;
}

/// The queries that order a creature to lift a thing, to put it on the land or throw it, and to eat
void AddCreatureOrders(FunctionProvider& provider, const CreatureSources& sources, const ParameterDescription& id)
{
	auto pickUp = Query("pick_up",
	                    "The creature goes to a thing, picks it up and holds it, as a leash order does on a thing that it "
	                    "can lift: the first times it holds a thing of that sort it plays with it, then it holds it facing "
	                    "the player for 40 to 50 seconds. Give it creature.put_down to let go before that. The creature "
	                    "gives up an order on the way when it has not moved for 50 turns (a long route search can cause "
	                    "it): give it for a thing that is near, and read the warning in the answer. It is refused while a "
	                    "cut scene plays",
	                    {id, Parameter("object", "integer", "The thing to pick up", true)});
	pickUp.writes = true;
	provider.Add(std::move(pickUp), [sources](const QueryContext& context) {
		const auto* registry = Registry(sources.world);
		if (registry == nullptr)
		{
			return QueryResult::Error(std::string(k_NoRegistry));
		}
		const auto object = ObjectParam(*registry, context.params);
		if (const auto* problem = std::get_if<std::string>(&object); problem != nullptr)
		{
			return QueryResult::Error(*problem);
		}
		return GiveOrder(sources, context.params,
		                 {.kind = CreatureOrder::Kind::PickUp, .object = std::get<entt::entity>(object)});
	});

	auto putDown = Query("put_down",
	                     "The creature lets go of what it carries. With no point it puts it down where it stands with the "
	                     "game's put-down action. With a point it carries it there and puts it down at rest, as a leash "
	                     "order on the land does while it carries something. Where it cannot stand, or with throw true, it "
	                     "throws it at the point from near enough instead",
	                     {id, Parameter("point", "point", "Where it takes the thing, [x, z] or [x, y, z]", false),
	                      Parameter("throw", "boolean", "It throws the thing at the point (false by default)", false)});
	putDown.writes = true;
	provider.Add(std::move(putDown), [sources](const QueryContext& context) {
		const auto at = context.params.find("point");
		const auto point = at == context.params.end() ? std::nullopt : ReadPoint(*at);
		if (at != context.params.end() && !point.has_value())
		{
			return QueryResult::Error("give point as [x, z] or [x, y, z]");
		}
		const auto throwParam = context.params.find("throw");
		const bool throws = throwParam != context.params.end() && throwParam->is_boolean() && throwParam->get<bool>();
		if (throws && !point.has_value())
		{
			return QueryResult::Error("a throw needs a point");
		}
		CreatureOrder order {.kind = throws ? CreatureOrder::Kind::Throw : CreatureOrder::Kind::PutDown};
		if (point.has_value())
		{
			order.point = glm::vec2(static_cast<float>((*point)[0]), static_cast<float>((*point)[2]));
		}
		return GiveOrder(sources, context.params, order);
	});

	auto eat = Query("eat",
	                 "The creature goes to a thing and eats from it as its own plan to eat does: from a storage pit "
	                 "(EatFromStoragePit), a field (EatFromContainer), a tree (EatFromTree) or the thing itself "
	                 "(EatAfterExamining), or with the eat action given. The limits of creature.pick_up hold here too: a "
	                 "thing that is near, and no cut scene",
	                 {id, Parameter("object", "integer", "The thing to eat from: give a storage pit, not its food pile", true),
	                  Parameter("action", "string", "An eat action of the game's table, e.g. EatAlive", false)});
	eat.writes = true;
	provider.Add(std::move(eat), [sources](const QueryContext& context) {
		const auto* registry = Registry(sources.world);
		if (registry == nullptr)
		{
			return QueryResult::Error(std::string(k_NoRegistry));
		}
		const auto object = ObjectParam(*registry, context.params);
		if (const auto* problem = std::get_if<std::string>(&object); problem != nullptr)
		{
			return QueryResult::Error(*problem);
		}
		const auto thing = std::get<entt::entity>(object);
		const auto action = context.params.find("action");
		return GiveOrder(sources, context.params,
		                 {.kind = CreatureOrder::Kind::Eat,
		                  .object = thing,
		                  .action = action != context.params.end() && action->is_string()
		                                ? action->get<std::string>()
		                                : std::string(EatActionFor(*registry, thing))});
	});
}

std::string_view StepKindName(creature_mind::Step::Kind kind)
{
	using Kind = creature_mind::Step::Kind;
	switch (kind)
	{
	case Kind::Wait:
		return "wait";
	case Kind::Action:
		return "action";
	case Kind::Static:
		return "static";
	case Kind::Move:
		return "move";
	case Kind::Object:
		return "object";
	case Kind::Cast:
		return "cast";
	case Kind::Gesture:
		return "gesture";
	case Kind::WaitInMap:
		return "wait_in_map";
	case Kind::Douse:
		return "douse";
	case Kind::Shatter:
		return "shatter";
	case Kind::WatchFlying:
		return "watch_flying";
	case Kind::Repair:
		return "repair";
	case Kind::Build:
		return "build";
	case Kind::PlanAbode:
		return "plan_abode";
	case Kind::PlanCivicBuilding:
		return "plan_civic_building";
	case Kind::GoNearPlan:
		return "go_near_plan";
	case Kind::FacePlan:
		return "face_plan";
	case Kind::CastPlan:
		return "cast_plan";
	case Kind::StartPlan:
		return "start_plan";
	case Kind::UseUp:
		return "use_up";
	case Kind::UseUpHeld:
		return "use_up_held";
	case Kind::ActOnItself:
		return "act_on_itself";
	case Kind::WatchCamera:
		return "watch_camera";
	case Kind::Observe:
		return "observe";
	case Kind::SwapMind:
		return "swap_mind";
	case Kind::Overlay:
		return "overlay";
	case Kind::Inspect:
		return "inspect";
	case Kind::WatchHand:
		return "watch_hand";
	case Kind::StopMoving:
		return "stop_moving";
	case Kind::Dance:
		return "dance";
	case Kind::FollowWatching:
		return "follow_watching";
	case Kind::Face:
		return "face";
	case Kind::FollowCamera:
		return "follow_camera";
	case Kind::Heal:
		return "heal";
	case Kind::Fight:
		return "fight";
	case Kind::RaiseTotem:
		return "raise_totem";
	case Kind::LowerTotem:
		return "lower_totem";
	case Kind::MakeDisciple:
		return "make_disciple";
	case Kind::Kiss:
		return "kiss";
	case Kind::PracticeDance:
		return "practice_dance";
	case Kind::RenderImmobile:
		return "render_immobile";
	case Kind::RequestPartner:
		return "request_partner";
	case Kind::Order:
		return "order";
	case Kind::Demobilise:
		return "demobilise";
	case Kind::Remobilise:
		return "remobilise";
	case Kind::WaitForStill:
		return "wait_for_still";
	case Kind::Apply:
		return "apply";
	case Kind::ApplyDesire:
		return "apply_desire";
	case Kind::WaitForFree:
		return "wait_for_free";
	case Kind::WaitUntilFree:
		return "wait_until_free";
	case Kind::Communicate:
		return "communicate";
	case Kind::Teleport:
		return "teleport";
	case Kind::Transported:
		return "transported";
	case Kind::FishFromSea:
		return "fish_from_sea";
	case Kind::FoodFromNothing:
		return "food_from_nothing";
	case Kind::CoolDown:
		return "cool_down";
	case Kind::HealItself:
		return "heal_itself";
	case Kind::FollowHand:
		return "follow_hand";
	case Kind::WatchPlayer:
		return "watch_player";
	case Kind::StopTeleportControl:
		return "stop_teleport_control";
	case Kind::CountActionDone:
		return "count_action_done";
	case Kind::UseItself:
		return "use_itself";
	case Kind::NavigationOff:
		return "navigation_off";
	case Kind::NavigationOn:
		return "navigation_on";
	case Kind::CastBeforeWalk:
		return "cast_before_walk";
	case Kind::OrderUnasked:
		return "order_unasked";
	case Kind::RespondToDie:
		return "respond_to_die";
	case Kind::Empty:
		return "empty";
	}
	return "unknown";
}

Json OptionalNumber(const std::optional<uint32_t>& value)
{
	return value.has_value() ? Json(*value) : Json(nullptr);
}

Json PlanItem(const creature_planner::Plan& plan, const creature_mind_tables::Tables* tables)
{
	Json action = plan.action;
	if (tables != nullptr && plan.action < tables->actions.size())
	{
		action = tables->actions[plan.action].name;
	}
	return {
	    {"desire", creature_desires::Name(plan.desire)}, {"action", std::move(action)},
	    {"object", OptionalNumber(plan.object)},         {"priority", plan.priority},
	    {"action_priority", plan.actionPriority},        {"goal_usefulness", plan.goalUsefulness},
	};
}

/// The turns in a second, for the growth of a desire in one turn
constexpr float k_MindTurnsPerSecond = 1000.0f / static_cast<float>(ecs::systems::TimeSystemInterface::k_TurnDuration.count());

Json MindRowJson(const creature_mind_view::DesireRow& row)
{
	Json parts = Json::array();
	for (const auto& source : row.sources)
	{
		parts.push_back({
		    {"type", source.type},
		    {"name", std::string(creature_mind_view::SourceName(source.type))},
		    {"value", source.value},
		    {"threshold", source.threshold},
		    {"multiplier", source.multiplier},
		    {"part", source.part},
		    {"drive", source.drive},
		});
	}
	return {
	    {"desire", creature_desires::Name(row.desire)},
	    {"value", row.value},
	    {"max", row.max},
	    {"change", row.change.has_value() ? Json(*row.change) : Json(nullptr)},
	    {"drive", row.drive},
	    {"growth_per_turn", row.growthPerTurn},
	    {"suppressed_turns", row.suppressedTurns},
	    {"winner", row.winner},
	    {"sources", std::move(parts)},
	};
}

Json PlanStepJson(const creature_mind_view::PlanStep& step, const creature_mind_tables::Tables* tables)
{
	return {
	    {"turn", step.turn},
	    {"desire", creature_desires::Name(step.desire)},
	    {"plan", step.plan.has_value() ? PlanItem(*step.plan, tables) : Json(nullptr)},
	    {"outcome", std::string(creature_mind_view::Name(step.outcome))},
	    {"current_priority", step.current.has_value() ? Json(*step.current) : Json(nullptr)},
	    {"best_desire", step.best.has_value() ? Json(std::string(creature_desires::Name(*step.best))) : Json(nullptr)},
	    {"best_priority", step.best.has_value() ? Json(step.bestPriority) : Json(nullptr)},
	};
}

// Towns

std::variant<std::pair<entt::entity, const Town*>, std::string> TownParam(const ecs::Registry& registry, const Json& params)
{
	const auto entity = EntityParam(registry, params);
	if (!entity.has_value())
	{
		return std::string("no entity with that id: give a town's id (town.list)");
	}
	const auto* town = registry.TryGet<const Town>(*entity);
	if (town == nullptr)
	{
		return std::string("that entity is not a town");
	}
	return std::pair {*entity, town};
}

Json Listed(const ecs::Registry& registry, const InfoConstants* info, entt::entity entity)
{
	if (!registry.Valid(entity))
	{
		return {{"id", ToId(entity)}, {"gone", true}};
	}
	return ToListItem(entity, Describe(registry, entity, info));
}

// Sounds

std::string_view StatusName(audio::AudioStatus status)
{
	switch (status)
	{
	case audio::AudioStatus::Initial:
		return "initial";
	case audio::AudioStatus::Playing:
		return "playing";
	case audio::AudioStatus::Paused:
		return "paused";
	case audio::AudioStatus::Stopped:
		return "stopped";
	}
	return "unknown";
}

std::string_view LoopName(audio::PlayType type)
{
	switch (type)
	{
	case audio::PlayType::Repeat:
		return "repeat";
	case audio::PlayType::Once:
		return "once";
	case audio::PlayType::Overlap:
		return "overlap";
	}
	return "unknown";
}

} // namespace

Json openblack::inspector::BodyItem(const BodyInfo& body)
{
	return {
	    {"id", Id(body.entity)},
	    {"position", Point(body.centre)},
	    {"velocity", Point(body.velocity)},
	    {"speed", body.speed},
	    {"mass", body.mass},
	    {"radius", body.radius},
	    {"resting", body.resting},
	    {"in_water", body.inWater},
	    {"kind", body.kind},
	    {"flags", body.flags},
	    {"player", body.player.has_value() ? Json(*body.player) : Json(nullptr)},
	    {"thrower", Id(body.thrower)},
	    {"impact", body.impact},
	    {"contacts", body.contacts},
	};
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakePhysicsProvider(PhysicsSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("physics");
	const auto bodies = [sources]() { return sources.bodies ? sources.bodies() : std::nullopt; };
	constexpr std::string_view k_NoPhysics = "there is no physics: no land is loaded";
	provider->Add(Query("state", "How many bodies the physics has: flying, resting and in water"),
	              [bodies, k_NoPhysics](const QueryContext& /*context*/) {
		              const auto all = bodies();
		              if (!all.has_value())
		              {
			              return QueryResult::Error(std::string(k_NoPhysics));
		              }
		              const auto resting = std::ranges::count_if(*all, &BodyInfo::resting);
		              const auto inWater = std::ranges::count_if(*all, &BodyInfo::inWater);
		              return QueryResult::Value({{"bodies", all->size()},
		                                         {"flying", static_cast<int64_t>(all->size()) - resting},
		                                         {"resting", resting},
		                                         {"in_water", inWater}});
	              });
	provider->Add(Query("body", "One object's body in the physics: place, velocity, mass, resting, who threw it",
	                    {Parameter("id", "integer", "The object's entity id", true)}),
	              [bodies, k_NoPhysics](const QueryContext& context) {
		              const auto all = bodies();
		              if (!all.has_value())
		              {
			              return QueryResult::Error(std::string(k_NoPhysics));
		              }
		              const auto id = context.params.find("id");
		              const auto entity = id == context.params.end() ? std::nullopt : FromId(*id);
		              const auto found = std::ranges::find_if(
		                  *all, [&entity](const BodyInfo& body) { return entity.has_value() && body.entity == *entity; });
		              if (found == all->end())
		              {
			              return QueryResult::Error("it has no body: it isn't in the physics");
		              }
		              return QueryResult::Value(BodyItem(*found));
	              });
	provider->Add(Query("bodies", "The bodies about a point, nearest first", {}, ResultKind::List, true),
	              [bodies, k_NoPhysics](const QueryContext& /*context*/) {
		              const auto all = bodies();
		              if (!all.has_value())
		              {
			              return QueryResult::Error(std::string(k_NoPhysics));
		              }
		              Json items = Json::array();
		              for (const auto& body : *all)
		              {
			              items.push_back(BodyItem(body));
		              }
		              return QueryResult::Value(std::move(items));
	              });
	return provider;
}

Json openblack::inspector::DesireItems(const creature_desires::Desires& desires, size_t top)
{
	std::vector<size_t> order(desires.desires.size());
	std::iota(order.begin(), order.end(), size_t {0});
	std::erase_if(order, [&desires](size_t i) { return !desires.IsActivated(i); });
	std::ranges::stable_sort(
	    order, [&desires](size_t a, size_t b) { return desires.desires.at(a).value > desires.desires.at(b).value; });
	Json items = Json::array();
	for (size_t i = 0; i < std::min(top, order.size()); ++i)
	{
		const auto& desire = desires.desires.at(order[i]);
		items.push_back({
		    {"desire", creature_desires::Name(static_cast<creature_desires::Desire>(order[i]))},
		    {"value", desire.value},
		    {"max", desire.max},
		    {"suppressed_turns", desire.suppressedTurns},
		    {"carried_out", desire.carriedOut},
		});
	}
	return items;
}

Json openblack::inspector::DesireSources(const creature_desires::Desires& desires, std::string_view name)
{
	Json sources = Json::array();
	for (size_t i = 0; i < desires.desires.size(); ++i)
	{
		if (creature_desires::Name(static_cast<creature_desires::Desire>(i)) != name)
		{
			continue;
		}
		for (const auto& source : desires.desires.at(i).sources)
		{
			sources.push_back({
			    {"type", source.type},
			    {"value", source.value},
			    {"threshold", source.threshold},
			    {"multiplier", source.multiplier},
			    {"drive", source.drive},
			});
		}
	}
	return sources;
}

Json openblack::inspector::PlanJson(const CreatureMindState& mind, const creature_mind_tables::Tables* tables)
{
	Json steps = Json::array();
	const auto& agenda = mind.idle.agenda;
	for (size_t i = mind.idle.step; i < agenda.size() && steps.size() < k_MostSteps; ++i)
	{
		const auto& step = agenda[i];
		steps.push_back({
		    {"kind", StepKindName(step.kind)},
		    {"seconds", step.seconds},
		    {"animation", step.animation},
		    {"object", OptionalNumber(step.object)},
		    {"point", step.kind == creature_mind::Step::Kind::Move ? Json::array({step.movement.point.x, step.movement.point.y})
		                                                           : Json(nullptr)},
		});
	}
	return {
	    {"plan", mind.planner.current.has_value() ? PlanItem(*mind.planner.current, tables) : Json(nullptr)},
	    {"plan_active", mind.planActive},
	    {"activity", creature_mind::Name(mind.idle.activity)},
	    {"step", mind.idle.step},
	    {"step_started", mind.idle.stepStarted},
	    {"agenda_steps", agenda.size()},
	    {"next_steps", std::move(steps)},
	    {"turn", mind.turn},
	    {"planned_turn", mind.plannedTurn},
	};
}

Json openblack::inspector::AnimationClipJson(const creature_animation_log::Clip& clip, const std::optional<ClipLine>& line)
{
	return {
	    {"layer", creature_animation_log::Name(clip.layer)},
	    {"clip", clip.animation},
	    {"name", line.has_value() ? Json(line->name) : Json(nullptr)},
	    {"type", line.has_value() ? Json(std::string(1, line->type)) : Json(nullptr)},
	    {"set", line.has_value() ? Json(line->set) : Json(nullptr)},
	    {"time_ms", clip.timeMs},
	    {"weight", clip.weight},
	    {"mirrored", clip.mirrored},
	    {"blended_with", clip.blendedWith.has_value() ? Json(*clip.blendedWith) : Json(nullptr)},
	    {"blend_weight", clip.blendWeight},
	    {"found", clip.found},
	    {"loop", clip.looping},
	    {"duration_ms", clip.durationMs.has_value() ? Json(*clip.durationMs) : Json(nullptr)},
	};
}

Json openblack::inspector::AnimationCauseJson(const creature_animation_log::Cause& cause)
{
	const auto text = [](const std::string& value) { return value.empty() ? Json(nullptr) : Json(value); };
	return {
	    {"by", text(cause.by)},
	    {"activity", text(cause.activity)},
	    {"plan_action", cause.planAction.has_value() ? Json(*cause.planAction) : Json(nullptr)},
	    {"plan_action_name", text(cause.planActionName)},
	    {"agenda_step", cause.agendaStep.has_value() ? Json(*cause.agendaStep) : Json(nullptr)},
	    {"agenda_step_kind", cause.agendaStepKind.has_value()
	                             ? Json(StepKindName(static_cast<creature_mind::Step::Kind>(*cause.agendaStepKind)))
	                             : Json(nullptr)},
	    {"agenda_step_clip", cause.agendaStepClip.has_value() ? Json(*cause.agendaStepClip) : Json(nullptr)},
	    {"object_action", text(cause.objectAction)},
	    {"fight", text(cause.fightStage)},
	    {"body", text(cause.body)},
	};
}

Json openblack::inspector::AnimationEntryJson(const creature_animation_log::Entry& entry, const std::optional<ClipLine>& line)
{
	constexpr auto k_TurnMs = static_cast<float>(ecs::systems::TimeSystemInterface::k_TurnDuration.count());
	auto json = AnimationClipJson(entry.last, line);
	json["start_turn"] = entry.startTurn;
	json["end_turn"] = entry.endTurn.has_value() ? Json(*entry.endTurn) : Json(nullptr);
	json["turns"] = entry.turns;
	json["first_time_ms"] = entry.first.timeMs;
	// The speed is how far the clip moved on in the last turn, for each millisecond of the turn
	json["advance_ms"] = entry.lastAdvanceMs;
	json["speed"] = entry.turns > 1 ? Json(entry.lastAdvanceMs / k_TurnMs) : Json(nullptr);
	json["cause"] = AnimationCauseJson(entry.cause);
	return json;
}

std::string_view openblack::inspector::EatActionFor(const ecs::Registry& registry, entt::entity thing)
{
	if (registry.AllOf<StoragePit>(thing))
	{
		return "EatFromStoragePit";
	}
	if (registry.AllOf<Field>(thing))
	{
		return "EatFromContainer";
	}
	if (registry.AllOf<Tree>(thing))
	{
		return "EatFromTree";
	}
	return "EatAfterExamining";
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeCreatureProvider(CreatureSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("creature");
	const ParameterDescription id =
	    Parameter("id", "integer", "The creature's entity id; may be left out when there is one creature", false);
	provider->Add(Query("list", "The creatures with minds: what each is doing and its strongest desire", {}, ResultKind::List),
	              [sources](const QueryContext& /*context*/) {
		              const auto* registry = Registry(sources.world);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              Json items = Json::array();
		              registry->Each<const CreatureMindState>([&](entt::entity entity, const CreatureMindState& mind) {
			              auto item = ToListItem(entity, Describe(*registry, entity, Info(sources.world)));
			              item["activity"] = creature_mind::Name(mind.idle.activity);
			              const auto strongest = mind.desires.has_value() ? DesireItems(*mind.desires, 1) : Json::array();
			              item["strongest_desire"] = strongest.empty() ? Json(nullptr) : strongest[0]["desire"];
			              items.push_back(std::move(item));
		              });
		              return QueryResult::Value(std::move(items));
	              });
	provider->Add(
	    Query("desires",
	          "A creature's strongest desires, strongest first. Also the active desires (activated, with a value or a "
	          "drive of 0.001 or more), each with the name, value, threshold, part and drive of its sources, and the winner "
	          "(the desire that the creature shows). The change since the turn before is there while a tool records the "
	          "mind (creature.plan with record)",
	          {id, Parameter("top", "integer", "How many desires (5 by default)", false),
	           Parameter("sources", "boolean",
	                     "Also write out each desire's sources: kind, value, threshold, multiplier and drive", false)}),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    if (registry == nullptr)
		    {
			    return QueryResult::Error(std::string(k_NoRegistry));
		    }
		    const auto creature = CreatureParam(*registry, context.params);
		    if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		    {
			    return QueryResult::Error(*problem);
		    }
		    const auto entity = std::get<entt::entity>(creature);
		    const auto& mind = registry->Get<const CreatureMindState>(entity);
		    if (!mind.desires.has_value())
		    {
			    return QueryResult::Error("its desires aren't set up yet: its mind hasn't thought");
		    }
		    const auto top =
		        static_cast<size_t>(std::max(1.0, NumberMember(context.params, "top").value_or(k_DefaultTopDesires)));
		    auto items = DesireItems(*mind.desires, top);
		    if (BoolMember(context.params, "sources").value_or(false))
		    {
			    for (auto& item : items)
			    {
				    item["sources"] = DesireSources(*mind.desires, item["desire"].get<std::string>());
			    }
		    }
		    // The reading of the developer view: the drive of each desire, the change since the turn before while a tool
		    // records the mind, and the active desires with the parts of their sources
		    const auto* trace = sources.mindTrace ? sources.mindTrace(entity) : nullptr;
		    const auto rows = creature_mind_view::ActiveDesires(*mind.desires, trace != nullptr ? trace->Before() : nullptr,
		                                                        k_MindTurnsPerSecond);
		    for (auto& item : items)
		    {
			    const auto name = item["desire"].get<std::string>();
			    const auto row = std::ranges::find_if(rows, [&name](const creature_mind_view::DesireRow& active) {
				    return creature_desires::Name(active.desire) == name;
			    });
			    item["drive"] = row != rows.end() ? row->drive : 0.0f;
			    item["change"] = row != rows.end() && row->change.has_value() ? Json(*row->change) : Json(nullptr);
		    }
		    Json active = Json::array();
		    for (const auto& row : rows)
		    {
			    active.push_back(MindRowJson(row));
		    }
		    const auto winner = std::ranges::find_if(rows, &creature_mind_view::DesireRow::winner);
		    return QueryResult::Value(
		        {{"id", ToId(entity)},
		         {"sum", mind.desires->sum},
		         {"desires", std::move(items)},
		         {"winner", winner != rows.end() ? Json(std::string(creature_desires::Name(winner->desire))) : Json(nullptr)},
		         {"active", std::move(active)},
		         {"recording", trace != nullptr}});
	    });
	provider->Add(Query("reactions",
	                    "Whether a creature takes notice of reactions. A creature that a script makes takes no notice until a "
	                    "script or a swap of minds tells it to: it reacts to nothing near it and catches nothing",
	                    {id}),
	              [sources](const QueryContext& context) {
		              const auto* registry = Registry(sources.world);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto creature = CreatureParam(*registry, context.params);
		              if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto entity = std::get<entt::entity>(creature);
		              return QueryResult::Value(
		                  {{"id", ToId(entity)}, {"notice", ecs::creature_reaction_notice::TakesNotice(*registry, entity)}});
	              });
	auto setReactions =
	    Query("set_reactions",
	          "A debug tool, not a rule of the game: the creature starts (notice true) or stops (notice false) to take "
	          "notice of reactions; answers what it now does",
	          {id, Parameter("notice", "boolean", "Whether it takes notice of reactions", true)});
	setReactions.writes = true;
	provider->Add(std::move(setReactions), [sources](const QueryContext& context) {
		const auto* registry = Registry(sources.world);
		if (registry == nullptr)
		{
			return QueryResult::Error(std::string(k_NoRegistry));
		}
		if (!sources.setReactionNotice)
		{
			return QueryResult::Error("this game cannot set it");
		}
		const auto notice = context.params.find("notice");
		if (notice == context.params.end() || !notice->is_boolean())
		{
			return QueryResult::Error("give notice as true or false");
		}
		const auto creature = CreatureParam(*registry, context.params);
		if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		{
			return QueryResult::Error(*problem);
		}
		const auto entity = std::get<entt::entity>(creature);
		sources.setReactionNotice(entity, notice->get<bool>());
		return QueryResult::Value(
		    {{"id", ToId(entity)}, {"notice", ecs::creature_reaction_notice::TakesNotice(*registry, entity)}});
	});
	AddCreatureOrders(*provider, sources, id);
	provider->Add(
	    Query("known", "The ordinary skills and miracles a creature knows, and how often it has seen each miracle", {id}),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    if (registry == nullptr)
		    {
			    return QueryResult::Error(std::string(k_NoRegistry));
		    }
		    const auto creature = CreatureParam(*registry, context.params);
		    if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		    {
			    return QueryResult::Error(*problem);
		    }
		    const auto entity = std::get<entt::entity>(creature);
		    const auto& mind = registry->Get<const CreatureMindState>(entity);
		    if (!mind.learnt.has_value())
		    {
			    return QueryResult::Error("its learning isn't set up yet: its mind hasn't thought");
		    }
		    const auto* tables = sources.tables ? sources.tables() : nullptr;
		    const auto& knowledge = mind.learnt->knowledge;
		    auto skills = Json::array();
		    for (size_t i = 0; i < knowledge.skillsKnown.size(); ++i)
		    {
			    if (knowledge.skillsKnown[i])
			    {
				    skills.push_back(
				        {{"skill", i},
				         {"name", tables != nullptr && i < tables->skills.size() ? tables->skills[i].name : std::string()}});
			    }
		    }
		    auto miracles = Json::array();
		    for (size_t i = 0; i < knowledge.miraclesKnown.size(); ++i)
		    {
			    const auto seen = i < knowledge.miraclesSeen.size() ? knowledge.miraclesSeen[i].count : 0u;
			    if (knowledge.miraclesKnown[i] || seen > 0)
			    {
				    miracles.push_back(
				        {{"miracle", i},
				         {"name", tables != nullptr && i < tables->miracles.size() ? tables->miracles[i].name : std::string()},
				         {"known", static_cast<bool>(knowledge.miraclesKnown[i])},
				         {"seen", seen}});
			    }
		    }
		    // A skill or miracle with no row in its table has no name and no sightings
		    for (const auto skill : knowledge.skillsKnownPastTable)
		    {
			    skills.push_back({{"skill", skill}, {"name", std::string()}});
		    }
		    for (const auto miracle : knowledge.miraclesKnownPastTable)
		    {
			    miracles.push_back({{"miracle", miracle}, {"name", std::string()}, {"known", true}, {"seen", 0u}});
		    }
		    return QueryResult::Value({{"id", ToId(entity)},
		                               {"skills", std::move(skills)},
		                               {"miracles", std::move(miracles)},
		                               {"pending_teaching", mind.pendingTeaching.size()}});
	    });
	provider->Add(
	    Query("learnt",
	          "What a creature has learnt: each action's opinion that is not 0, and for each desire's tree of what to act on "
	          "and of what the desire is about that has examples, the examples (kind of thing, attributes, feedback) and the "
	          "tree as text; and the actions that a stroke or a slap can teach about now (contexts, the oldest first)",
	          {id}),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    if (registry == nullptr)
		    {
			    return QueryResult::Error(std::string(k_NoRegistry));
		    }
		    const auto creature = CreatureParam(*registry, context.params);
		    if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		    {
			    return QueryResult::Error(*problem);
		    }
		    const auto entity = std::get<entt::entity>(creature);
		    const auto& mind = registry->Get<const CreatureMindState>(entity);
		    if (!mind.learnt.has_value())
		    {
			    return QueryResult::Error("its learning isn't set up yet: its mind hasn't thought");
		    }
		    const auto* tables = sources.tables ? sources.tables() : nullptr;
		    const auto& learnt = *mind.learnt;
		    auto opinions = Json::array();
		    const auto rules = RulesOf(sources);
		    for (size_t a = 0; a < learnt.opinions.size(); ++a)
		    {
			    if (learnt.opinions[a] != 0.0f)
			    {
				    opinions.push_back(
				        {{"action", a},
				         {"name", tables != nullptr && a < tables->actions.size() ? tables->actions[a].name : std::string()},
				         {"opinion", learnt.opinions[a]}});
			    }
		    }
		    auto trees = Json::array();
		    for (size_t k = 0; k < learnt.episodes.size(); ++k)
		    {
			    for (size_t d = 0; d < learnt.episodes[k].size(); ++d)
			    {
				    const auto& episodes = learnt.episodes[k][d];
				    if (episodes.empty())
				    {
					    continue;
				    }
				    auto examples = Json::array();
				    for (const auto& episode : episodes)
				    {
					    auto attributes = Json::object();
					    for (const auto attribute : creature_tree::SlotsFor(episode.belief.type))
					    {
						    const auto value = episode.belief.Value(attribute);
						    attributes[creature_tree::Name(attribute, rules)] =
						        value.has_value() ? Json(*value) : Json(nullptr);
					    }
					    examples.push_back({{"kind", creature_tree::BeliefName(episode.belief.type)},
					                        {"attributes", std::move(attributes)},
					                        {"feedback", episode.feedback}});
				    }
				    // The trees go by kind: the first is of what the desire is about, the second of what to act on
				    trees.push_back(
				        {{"tree", k == static_cast<size_t>(creature_mind_model::TreeKind::ActOn) ? "act on" : "activity"},
				         {"desire", creature_desires::Name(static_cast<creature_desires::Desire>(d))},
				         {"examples", std::move(examples)},
				         {"lines", creature_tree::Describe(learnt.trees[k][d], rules)}});
			    }
		    }
		    // The actions that the next stroke or slap can teach about, the oldest first, with the share of the lesson that
		    // each would get now
		    auto contexts = Json::array();
		    for (const auto& remembered : learnt.contexts)
		    {
			    contexts.push_back({{"action", remembered.action},
			                        {"name", tables != nullptr && remembered.action < tables->actions.size()
			                                     ? tables->actions[remembered.action].name
			                                     : std::string()},
			                        {"desire", creature_desires::Name(remembered.desire)},
			                        {"object", remembered.object.has_value() ? Json(*remembered.object) : Json(nullptr)},
			                        {"running", remembered.running},
			                        {"done", remembered.done},
			                        {"seen", remembered.seen},
			                        {"ordered", remembered.ordered},
			                        {"seconds_since", creature_learning::WholeSecondsSince(remembered)},
			                        {"window_seconds", remembered.windowSeconds},
			                        {"priority", creature_learning::LearningPriority(remembered)}});
		    }
		    return QueryResult::Value({{"id", ToId(entity)},
		                               {"opinions", std::move(opinions)},
		                               {"opinions_size", learnt.opinions.size()},
		                               {"contexts", std::move(contexts)},
		                               {"trees", std::move(trees)}});
	    });
	provider->Add(
	    Query("trees",
	          "A creature's decision trees as nodes: for each desire and tree kind (activity: the whole thing that the desire "
	          "is about; act_on: the thing to act on), each node's test, branches and child nodes, a leaf's value (-1 to 1) "
	          "and count of examples, and its place in the drawing (x in leaf columns, y the depth); the examples that the "
	          "tree grew from; and, given a thing, the path of the thing from the root",
	          {id, Parameter("desire", "string", "Only this desire, by name (e.g. Hunger) or number", false),
	           Parameter("tree", "string", "Only this tree: activity or act_on", false),
	           Parameter("thing", "integer", "The entity id of a thing: the path of the thing through each tree", false),
	           Parameter("empty", "boolean", "Also the trees with no examples", false)}),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    if (registry == nullptr)
		    {
			    return QueryResult::Error(std::string(k_NoRegistry));
		    }
		    const auto creature = CreatureParam(*registry, context.params);
		    if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		    {
			    return QueryResult::Error(*problem);
		    }
		    const auto entity = std::get<entt::entity>(creature);
		    const auto& mind = registry->Get<const CreatureMindState>(entity);
		    if (!mind.learnt.has_value())
		    {
			    return QueryResult::Error("its learning isn't set up yet: its mind hasn't thought");
		    }
		    const auto rules = RulesOf(sources);
		    std::optional<size_t> onlyDesire;
		    if (const auto name = StringMember(context.params, "desire"); name.has_value())
		    {
			    for (size_t d = 0; d < creature_desires::k_DesireCount; ++d)
			    {
				    if (creature_desires::Name(static_cast<creature_desires::Desire>(d)) == *name || std::to_string(d) == *name)
				    {
					    onlyDesire = d;
				    }
			    }
			    if (!onlyDesire.has_value())
			    {
				    return QueryResult::Error("no desire of that name or number");
			    }
		    }
		    else if (const auto number = NumberMember(context.params, "desire"); number.has_value())
		    {
			    if (*number < 0.0 || *number >= static_cast<double>(creature_desires::k_DesireCount))
			    {
				    return QueryResult::Error("no desire of that number");
			    }
			    onlyDesire = static_cast<size_t>(*number);
		    }
		    std::optional<size_t> onlyKind;
		    if (const auto kind = StringMember(context.params, "tree"); kind.has_value())
		    {
			    if (*kind == "activity")
			    {
				    onlyKind = static_cast<size_t>(creature_mind_model::TreeKind::Activity);
			    }
			    else if (*kind == "act_on" || *kind == "act on")
			    {
				    onlyKind = static_cast<size_t>(creature_mind_model::TreeKind::ActOn);
			    }
			    else
			    {
				    return QueryResult::Error("tree is activity or act_on");
			    }
		    }
		    const auto thing = EntityParam(*registry, context.params, "thing");
		    if (context.params.contains("thing") && !thing.has_value())
		    {
			    return QueryResult::Error("no such thing");
		    }
		    const bool withEmpty = BoolMember(context.params, "empty").value_or(false) || onlyDesire.has_value();
		    const auto& learnt = *mind.learnt;
		    auto trees = Json::array();
		    for (size_t k = 0; k < creature_mind_model::k_TreeKinds; ++k)
		    {
			    if (onlyKind.has_value() && *onlyKind != k)
			    {
				    continue;
			    }
			    const bool actOn = k == static_cast<size_t>(creature_mind_model::TreeKind::ActOn);
			    for (size_t d = 0; d < creature_desires::k_DesireCount; ++d)
			    {
				    const auto& tree = learnt.trees.at(k).at(d);
				    const auto& episodes = learnt.episodes.at(k).at(d);
				    if ((onlyDesire.has_value() && *onlyDesire != d) || (!withEmpty && episodes.empty()))
				    {
					    continue;
				    }
				    const auto layout = creature_tree_view::LayOut(tree);
				    auto nodes = Json::array();
				    for (size_t i = 0; i < tree.nodes.size(); ++i)
				    {
					    const auto& node = tree.nodes[i];
					    Json item {
					        {"node", i}, {"examples", node.examples}, {"x", layout.nodes.at(i).x}, {"y", layout.nodes.at(i).y}};
					    if (node.test.has_value())
					    {
						    auto branches = Json::array();
						    for (const auto& [value, child] : node.children)
						    {
							    branches.push_back({{"value", value},
							                        {"value_name", creature_tree_view::ValueName(*node.test, value)},
							                        {"node", child}});
						    }
						    item["test"] = creature_tree::Name(*node.test, rules);
						    item["branches"] = std::move(branches);
						    // Each value of the range with no branch above is a branch with no examples: a leaf with the
						    // value of this node, the mean of its examples
						    item["value_count"] = node.branches;
						    item["empty_branch_leaf"] = creature_tree_view::LeafValue(node);
					    }
					    else
					    {
						    item["leaf"] = creature_tree_view::LeafValue(node);
						    item["bucket"] = node.bucket;
					    }
					    nodes.push_back(std::move(item));
				    }
				    auto examples = Json::array();
				    for (size_t e = 0; e < episodes.size(); ++e)
				    {
					    const auto& episode = episodes[e];
					    auto attributes = Json::object();
					    for (const auto attribute : creature_tree::SlotsFor(episode.belief.type))
					    {
						    const auto value = episode.belief.Value(attribute);
						    attributes[creature_tree::Name(attribute, rules)] =
						        value.has_value() ? Json(*value) : Json(nullptr);
					    }
					    examples.push_back({{"order", e + 1},
					                        {"kind", creature_tree::BeliefName(episode.belief.type)},
					                        {"attributes", std::move(attributes)},
					                        {"feedback", episode.feedback},
					                        {"lesson_kind", episode.lessonKind}});
				    }
				    Json item {{"tree", actOn ? "act_on" : "activity"},
				               {"desire", creature_desires::Name(static_cast<creature_desires::Desire>(d))},
				               {"columns", layout.columns},
				               {"rows", layout.rows},
				               {"nodes", std::move(nodes)},
				               {"examples", std::move(examples)}};
				    if (thing.has_value())
				    {
					    const auto& believe = actOn ? sources.actedOnBeliefAbout : sources.beliefAbout;
					    const auto belief = believe ? believe(entity, *thing) : std::nullopt;
					    if (belief.has_value())
					    {
						    const auto path = creature_tree_view::PathOf(tree, *belief);
						    item["path"] = {
						        {"thing", ToId(*thing)},
						        {"kind", creature_tree::BeliefName(belief->type)},
						        {"nodes", path.nodes},
						        {"reaches_leaf", path.reachesLeaf},
						        {"empty_branch", path.emptyBranch.has_value() ? Json(*path.emptyBranch) : Json(nullptr)},
						        {"value", creature_tree::Evaluate(tree, *belief)}};
					    }
					    else
					    {
						    item["path"] = nullptr;
					    }
				    }
				    trees.push_back(std::move(item));
			    }
		    }
		    return QueryResult::Value({{"id", ToId(entity)}, {"trees", std::move(trees)}});
	    });
	provider->Add(
	    Query("beliefs",
	          "A creature's beliefs about things: kind, last place (in metres, and in map units as place_map), the whole "
	          "thing, the attributes it last took in, which its "
	          "decision trees test; "
	          "and how nice it finds other creatures",
	          {id, Parameter("kind", "integer", "Only beliefs of this kind (the game's belief type, 0 to 23)", false)}),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    if (registry == nullptr)
		    {
			    return QueryResult::Error(std::string(k_NoRegistry));
		    }
		    const auto creature = CreatureParam(*registry, context.params);
		    if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		    {
			    return QueryResult::Error(*problem);
		    }
		    const auto entity = std::get<entt::entity>(creature);
		    const auto& mind = registry->Get<const CreatureMindState>(entity);
		    const auto kind = NumberMember(context.params, "kind");
		    const auto rules = RulesOf(sources);
		    auto counts = Json::object();
		    auto beliefs = Json::array();
		    for (const auto& belief : mind.beliefs.InListOrder())
		    {
			    const auto name = std::string(creature_tree::BeliefName(belief.kind));
			    counts[name] = counts.value(name, 0) + 1;
			    if (kind.has_value() && static_cast<uint32_t>(*kind) != belief.kind)
			    {
				    continue;
			    }
			    auto attributes = Json::object();
			    // The attributes that the creature last took in, else what the mind makes of the thing
			    const auto held = belief.attributes.has_value()
			                          ? belief.attributes
			                          : (sources.beliefAbout ? sources.beliefAbout(entity, belief.thing) : std::nullopt);
			    if (held.has_value())
			    {
				    for (const auto attribute : creature_tree::SlotsFor(held->type))
				    {
					    const auto value = held->Value(attribute);
					    attributes[creature_tree::Name(attribute, rules)] = value.has_value() ? Json(*value) : Json(nullptr);
				    }
			    }
			    beliefs.push_back({{"thing", ToId(belief.thing)},
			                       {"kind", belief.kind},
			                       {"kind_name", name},
			                       {"place", {map_coords::ToMetres(belief.place.x), map_coords::ToMetres(belief.place.z)}},
			                       {"place_map", {belief.place.x, belief.place.z}},
			                       {"part_of", belief.partOf.has_value() ? Json(ToId(*belief.partOf)) : Json(nullptr)},
			                       {"attributes", std::move(attributes)}});
		    }
		    auto attitudes = Json::array();
		    if (mind.learnt.has_value())
		    {
			    for (const auto& attitude : mind.learnt->creatures)
			    {
				    attitudes.push_back({{"creature", attitude.creature}, {"how_nice", attitude.howNice}});
			    }
		    }
		    return QueryResult::Value({{"id", ToId(entity)},
		                               {"count", mind.beliefs.Size()},
		                               {"counts", std::move(counts)},
		                               {"beliefs", std::move(beliefs)},
		                               {"attitudes", std::move(attitudes)}});
	    });
	provider->Add(Query("plan",
	                    "A creature's plan (desire, action, object, priority), activity and next agenda steps. Also the best "
	                    "plan of each desire, and the planner steps of the last turns (the plan, what became of it and why) "
	                    "while a tool records the mind",
	                    {id, Parameter("record", "boolean",
	                                   "Start (true) or stop (false) the record of the creature's mind at the end of each "
	                                   "turn. The record only reads the mind.",
	                                   false)}),
	              [sources](const QueryContext& context) {
		              const auto* registry = Registry(sources.world);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto creature = CreatureParam(*registry, context.params);
		              if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto entity = std::get<entt::entity>(creature);
		              const auto* tables = sources.tables ? sources.tables() : nullptr;
		              const auto& mind = registry->Get<const CreatureMindState>(entity);
		              if (const auto record = BoolMember(context.params, "record"); record.has_value() && sources.recordMind)
		              {
			              sources.recordMind(entity, *record);
		              }
		              auto plan = PlanJson(mind, tables);
		              plan["id"] = ToId(entity);
		              Json best = Json::array();
		              for (const auto& each : mind.planner.best)
		              {
			              if (each.has_value())
			              {
				              best.push_back(PlanItem(*each, tables));
			              }
		              }
		              plan["best"] = std::move(best);
		              plan["plan_forced"] = mind.planForced;
		              const auto* trace = sources.mindTrace ? sources.mindTrace(entity) : nullptr;
		              Json history = Json::array();
		              if (trace != nullptr)
		              {
			              for (const auto& step : trace->Steps())
			              {
				              history.push_back(PlanStepJson(step, tables));
			              }
		              }
		              plan["recording"] = trace != nullptr;
		              plan["history"] = std::move(history);
		              return QueryResult::Value(std::move(plan));
	              });
	// The developer log of the clips. Each query finds the creature, then its log.
	const auto logOf = [sources](const QueryContext& context)
	    -> std::variant<std::pair<entt::entity, const creature_animation_log::Log*>, std::string> {
		const auto* registry = Registry(sources.world);
		if (registry == nullptr)
		{
			return std::string(k_NoRegistry);
		}
		const auto creature = CreatureParam(*registry, context.params);
		if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		{
			return *problem;
		}
		const auto entity = std::get<entt::entity>(creature);
		const auto* log = sources.animationLog ? sources.animationLog(entity) : nullptr;
		if (log == nullptr)
		{
			return std::string("the creature has no log of its clips yet: the log starts with the inspector, and the "
			                   "body logs its clips each game turn");
		}
		return std::make_pair(entity, log);
	};
	const auto lineOf = [sources](entt::entity creature, size_t clip) -> std::optional<ClipLine> {
		return sources.clipLine ? sources.clipLine(creature, clip) : std::nullopt;
	};
	provider->Add(Query("animation",
	                    "The clips that a creature's body plays now: for each, its layer (body, blend, face or gesture), "
	                    "the clip's place and name in the creature spec file, the time in it, its speed (clip "
	                    "milliseconds for each millisecond of the turn), whether it loops, its weight and pair blend, and "
	                    "what asked for it (the mind's activity, plan and agenda step, the action with a thing, the fight)",
	                    {id}),
	              [logOf, lineOf](const QueryContext& context) {
		              const auto found = logOf(context);
		              if (const auto* problem = std::get_if<std::string>(&found); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto [entity, log] = std::get<0>(found);
		              Json clips = Json::array();
		              for (const auto& entry : log->Current())
		              {
			              clips.push_back(AnimationEntryJson(entry, lineOf(entity, entry.last.animation)));
		              }
		              return QueryResult::Value({{"id", ToId(entity)},
		                                         {"turn", log->LastTurn().has_value() ? Json(*log->LastTurn()) : Json(nullptr)},
		                                         {"clips", std::move(clips)},
		                                         {"problems", log->Problems().size()}});
	              });
	provider->Add(Query("animation_history",
	                    "The clips that a creature's body played and that stopped, the newest last: each with the turn that "
	                    "it started, the turn that it stopped, its speed and what asked for it. The log keeps the newest 256.",
	                    {id, Parameter("last", "integer", "How many of the newest clips (all by default)", false)}),
	              [logOf, lineOf](const QueryContext& context) {
		              const auto found = logOf(context);
		              if (const auto* problem = std::get_if<std::string>(&found); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto [entity, log] = std::get<0>(found);
		              const auto& history = log->History();
		              const auto last = static_cast<size_t>(
		                  std::max(0.0, NumberMember(context.params, "last").value_or(static_cast<double>(history.size()))));
		              Json clips = Json::array();
		              for (size_t i = history.size() - std::min(last, history.size()); i < history.size(); ++i)
		              {
			              clips.push_back(AnimationEntryJson(history[i], lineOf(entity, history[i].last.animation)));
		              }
		              return QueryResult::Value({{"id", ToId(entity)}, {"clips", std::move(clips)}});
	              });
	provider->Add(Query("animation_problems",
	                    "The clips that something asked a creature's body for that did not play: missing (the species has "
	                    "no such clip: the body showed the stand, the action ended at once, or a face or gesture showed "
	                    "nothing) or refused (the body "
	                    "played another action), with the turn, what asked and how many turns in a row it came again",
	                    {id}),
	              [logOf, lineOf](const QueryContext& context) {
		              const auto found = logOf(context);
		              if (const auto* problem = std::get_if<std::string>(&found); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto [entity, log] = std::get<0>(found);
		              Json problems = Json::array();
		              for (const auto& problem : log->Problems())
		              {
			              const auto line = lineOf(entity, problem.animation);
			              problems.push_back({{"problem", creature_animation_log::Name(problem.problem)},
			                                  {"layer", creature_animation_log::Name(problem.layer)},
			                                  {"clip", problem.animation},
			                                  {"name", line.has_value() ? Json(line->name) : Json(nullptr)},
			                                  {"turn", problem.turn},
			                                  {"repeats", problem.repeats},
			                                  {"by", problem.by},
			                                  {"detail", problem.detail}});
		              }
		              return QueryResult::Value({{"id", ToId(entity)}, {"problems", std::move(problems)}});
	              });
	auto clearLogs = Query("animation_clear", "Removes the logs of the clips of all the creatures. The logs start again.");
	clearLogs.writes = true;
	provider->Add(std::move(clearLogs), [sources](const QueryContext& /*context*/) {
		if (!sources.clearAnimationLogs)
		{
			return QueryResult::Error("this game has no log of the clips");
		}
		sources.clearAnimationLogs();
		return QueryResult::Value({{"cleared", true}});
	});
	provider->Add(
	    Query("clear_area",
	          "The cells about a point that are not clear for a creature to go to (land it can't walk on, or things in "
	          "its way), and the middle of the nearest clear area so wide, as its search for a place to cast, sit or "
	          "get away finds it",
	          {id, Parameter("position", "point", "The point searched about, [x, z] or [x, y, z]", true),
	           Parameter("width", "number", "How wide the area must be, in metres", true),
	           Parameter("living", "boolean", "Whether anything living also keeps a cell from being clear", false)}),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    if (registry == nullptr || !sources.cellClear || !sources.clearArea)
		    {
			    return QueryResult::Error(std::string(k_NoRegistry));
		    }
		    const auto creature = CreatureParam(*registry, context.params);
		    if (const auto* problem = std::get_if<std::string>(&creature); problem != nullptr)
		    {
			    return QueryResult::Error(*problem);
		    }
		    const auto entity = std::get<entt::entity>(creature);
		    const auto position = context.params.find("position");
		    const auto point = position == context.params.end() ? std::nullopt : ReadPoint(*position);
		    const auto width = context.params.find("width");
		    if (!point.has_value() || width == context.params.end() || !width->is_number())
		    {
			    return QueryResult::Error("give position [x, z] and width in metres");
		    }
		    const bool living = context.params.value("living", false);
		    const glm::vec2 at(static_cast<float>((*point)[0]), static_cast<float>((*point)[2]));
		    const float wide = width->get<float>();
		    constexpr float k_CellSize = 10.0f;
		    const auto reach = static_cast<int32_t>(std::ceil(wide / k_CellSize)) + 1;
		    const auto middleX = static_cast<int32_t>(std::floor(at.x / k_CellSize));
		    const auto middleZ = static_cast<int32_t>(std::floor(at.y / k_CellSize));
		    Json blocked = Json::array();
		    for (int32_t x = middleX - reach; x <= middleX + reach; ++x)
		    {
			    for (int32_t z = middleZ - reach; z <= middleZ + reach; ++z)
			    {
				    if (!sources.cellClear(entity, x, z, living))
				    {
					    blocked.push_back({x, z});
				    }
			    }
		    }
		    const auto found = sources.clearArea(entity, at, wide, living);
		    return QueryResult::Value({{"id", ToId(entity)},
		                               {"blocked", std::move(blocked)},
		                               {"found", found.has_value() ? Json {found->x, found->y} : Json(nullptr)}});
	    });
	return provider;
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeMapProvider(MapSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("map");
	provider->Add(
	    Query("cell",
	          "What stands in a map cell (10 by 10) as a search meets it: the things that stay put, then those that move",
	          {Parameter("position", "point", "A point in the cell, [x, z] or [x, y, z]", false),
	           Parameter("cell", "array", "The cell's [column, row] instead", false)},
	          ResultKind::List),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    const auto* map = sources.map ? sources.map() : nullptr;
		    if (registry == nullptr || map == nullptr)
		    {
			    return QueryResult::Error("there is no map: no land is loaded");
		    }
		    std::optional<glm::ivec2> cell;
		    const auto& params = context.params;
		    if (const auto it = params.find("cell"); it != params.end())
		    {
			    if (it->is_array() && it->size() == 2 && (*it)[0].is_number_integer() && (*it)[1].is_number_integer())
			    {
				    cell = glm::ivec2((*it)[0].get<int>(), (*it)[1].get<int>());
			    }
		    }
		    else if (const auto position = params.find("position"); position != params.end())
		    {
			    if (const auto point = ReadPoint(*position); point.has_value())
			    {
				    constexpr double k_CellSize = 10.0;
				    cell = glm::ivec2(static_cast<int>(std::floor((*point)[0] / k_CellSize)),
				                      static_cast<int>(std::floor((*point)[2] / k_CellSize)));
			    }
		    }
		    if (!cell.has_value())
		    {
			    return QueryResult::Error("give position [x, z] or cell [column, row]");
		    }
		    Json items = Json::array();
		    for (const auto entity : map->GetAllInCell(*cell))
		    {
			    items.push_back(Listed(*registry, Info(sources.world), entity));
		    }
		    return QueryResult::Value(std::move(items));
	    });
	provider->Add(
	    Query("free",
	          "Whether the game makes a tree, a pot or an object at a place: a circle of half a unit there touches no "
	          "outline of a fixed thing in the cell, or the place is water; and those outlines",
	          {Parameter("position", "point", "The place, [x, z] or [x, y, z]", true)}, ResultKind::Object),
	    [sources](const QueryContext& context) {
		    const auto* registry = Registry(sources.world);
		    const auto* map = sources.map ? sources.map() : nullptr;
		    const auto* outlines = sources.outlines ? sources.outlines() : nullptr;
		    if (registry == nullptr || map == nullptr || outlines == nullptr)
		    {
			    return QueryResult::Error("there is no map: no land is loaded");
		    }
		    const auto position = context.params.find("position");
		    const auto point = position != context.params.end() ? ReadPoint(*position) : std::nullopt;
		    if (!point.has_value())
		    {
			    return QueryResult::Error("give position [x, z]");
		    }
		    const auto place = map_coords::FromMetres({static_cast<float>((*point)[0]), static_cast<float>((*point)[2])});
		    const auto toJson = [](const ecs::fixed_outlines::Circle& circle) {
			    return Json {{"centre", {circle.centre.x, circle.centre.y}}, {"radius", circle.radius}};
		    };
		    Json things = Json::array();
		    const auto cell = map_coords::Cell(place);
		    if (map_coords::InBounds(place))
		    {
			    for (const auto entity : map->GetFixedInGridCell(ecs::MapInterface::CellId(cell.x, cell.y)))
			    {
				    const auto* outline = registry->TryGet<const ecs::components::FixedOutline>(entity);
				    if (outline == nullptr)
				    {
					    continue;
				    }
				    Json parts = Json::array();
				    for (const auto& part : outline->outline.parts)
				    {
					    parts.push_back(toJson(part));
				    }
				    things.push_back(
				        {{"id", ToId(entity)}, {"bounds", toJson(outline->outline.bounds)}, {"parts", std::move(parts)}});
			    }
		    }
		    return QueryResult::Value({{"cell", {cell.x, cell.y}},
		                               {"collidesWithFixed", outlines->CollidesWithFixed(place)},
		                               {"water", outlines->IsWater(place)},
		                               {"okToCreate", outlines->IsOkToCreateAt(place)},
		                               {"outlines", std::move(things)}});
	    });
	provider->Add(
	    Query("shade",
	          "The land's shading of the last drawn frame: the clouds' shadows and the lights cast, the blocks "
	          "they changed and those in view, and the shaded luminosity of the corners of a point's cell",
	          {Parameter("position", "point", "A point on the land, [x, z] or [x, y, z]", false)}, ResultKind::Object),
	    [sources](const QueryContext& context) {
		    const auto* shade = sources.shade ? sources.shade() : nullptr;
		    if (shade == nullptr)
		    {
			    return QueryResult::Error("there is no land shading");
		    }
		    const auto& land = shade->Land();
		    const auto blocks = land.Blocks();
		    const auto inView = std::ranges::count_if(blocks, [&land](glm::ivec2 block) { return land.InView(block); });
		    Json result = {{"shadows", shade->ShadowCount()},
		                   {"lights", shade->LightCount()},
		                   {"blocks", blocks.size()},
		                   {"blocksInView", inView},
		                   {"blocksChanged", land.Changed().size()}};
		    if (const auto position = context.params.find("position"); position != context.params.end())
		    {
			    if (const auto point = ReadPoint(*position); point.has_value())
			    {
				    constexpr double k_CellSize = 10.0;
				    const auto x = static_cast<int32_t>(std::floor((*point)[0] / k_CellSize));
				    const auto z = static_cast<int32_t>(std::floor((*point)[2] / k_CellSize));
				    result["cell"] = {x, z};
				    const auto corners = land.CornersAt(x, z);
				    result["corners"] =
				        corners.has_value() ? Json {(*corners)[0], (*corners)[1], (*corners)[2], (*corners)[3]} : Json(nullptr);
			    }
		    }
		    return QueryResult::Value(std::move(result));
	    });
	return provider;
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakePuzzleProvider(WorldSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("puzzle");
	provider->Add(Query("list",
	                    "The puzzle games: kind, their order, solved, started, calm turns, each piece of the beach "
	                    "temple puzzle with the pieces above and below it, and each spot of the tree puzzle with its "
	                    "count of changes, its tree and the size of the tree",
	                    {}, ResultKind::List),
	              [sources](const QueryContext& /*context*/) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto pieceJson = [registry](entt::entity piece) {
			              Json item = Json::object();
			              item["id"] = ToId(piece);
			              const auto* block = piece != entt::null && registry->Valid(piece)
			                                      ? registry->TryGet<const HanoiBlock>(piece)
			                                      : nullptr;
			              if (block != nullptr)
			              {
				              item["above"] = ToId(block->above);
				              item["below"] = ToId(block->below);
				              item["altitude"] = block->home.altitude;
				              item["fixed"] = block->fixed;
				              item["cannotBePickedUp"] = registry->AllOf<CannotBePickedUp>(piece);
			              }
			              return item;
		              };
		              Json items = Json::array();
		              registry->Each<const PuzzleGame>([&](entt::entity entity, const PuzzleGame& game) {
			              auto item = ToListItem(entity, Describe(*registry, entity, Info(sources)));
			              item["type"] = static_cast<int>(game.type);
			              item["order"] = game.order;
			              item["played"] = game.played;
			              item["started"] = game.started;
			              item["calmTurns"] = game.calmTurns;
			              Json bases = Json::array();
			              for (const auto base : game.bases)
			              {
				              bases.push_back(pieceJson(base));
			              }
			              Json rings = Json::array();
			              for (const auto ring : game.rings)
			              {
				              rings.push_back(pieceJson(ring));
			              }
			              item["bases"] = std::move(bases);
			              item["rings"] = std::move(rings);
			              // The tree puzzle: the count of changes of each spot, and its tree with its size
			              Json spots = Json::array();
			              for (size_t spot = 0; spot < game.trees.size(); ++spot)
			              {
				              Json spotJson = Json::object();
				              const auto tree = game.trees.at(spot);
				              spotJson["count"] = game.treeCounts.at(spot);
				              spotJson["tree"] = ToId(tree);
				              if (const auto* transform = tree != entt::null && registry->Valid(tree)
				                                              ? registry->TryGet<const Transform>(tree)
				                                              : nullptr)
				              {
					              spotJson["size"] = transform->scale.y;
				              }
				              spotJson["mist"] = ToId(game.mists.at(spot));
				              spotJson["bat"] = ToId(game.bats.at(spot));
				              spots.push_back(std::move(spotJson));
			              }
			              item["spots"] = std::move(spots);
			              items.push_back(std::move(item));
		              });
		              return QueryResult::Value(std::move(items));
	              });
	provider->Add(Query("totems",
	                    "The puzzle totems that rise out of the land and sink back into it: height, greatest height (-1 "
	                    "for a totem that only takes taps), whether a hand holds it, and its place",
	                    {}, ResultKind::List),
	              [sources](const QueryContext& /*context*/) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              Json items = Json::array();
		              registry->Each<const PuzzleTotem>([&](entt::entity entity, const PuzzleTotem& totem) {
			              auto item = ToListItem(entity, Describe(*registry, entity, Info(sources)));
			              item["height"] = totem.height;
			              item["highest"] = totem.highest;
			              item["held"] = totem.held;
			              item["puzzle"] = ToId(totem.puzzle);
			              items.push_back(std::move(item));
		              });
		              return QueryResult::Value(std::move(items));
	              });
	return provider;
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeTownProvider(WorldSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("town");
	const ParameterDescription id = Parameter("id", "integer", "The town's entity id (town.list)", true);
	provider->Add(Query("list", "The towns: number, owner, buildings and people without a home", {}, ResultKind::List),
	              [sources](const QueryContext& /*context*/) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              Json items = Json::array();
		              registry->Each<const Town>([&](entt::entity entity, const Town& town) {
			              auto item = ToListItem(entity, Describe(*registry, entity, Info(sources)));
			              item["number"] = town.id;
			              item["owner"] = static_cast<int>(town.owner);
			              item["homes"] = town.abodes.size();
			              item["homeless"] = town.homelessVillagers.size();
			              item["uninhabitable"] = town.uninhabitable;
			              items.push_back(std::move(item));
		              });
		              return QueryResult::Value(std::move(items));
	              });
	provider->Add(Query("homes", "A town's buildings, newest first, with who lives in each, its couple and who is at home",
	                    {id}, ResultKind::List),
	              [sources](const QueryContext& context) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto town = TownParam(*registry, context.params);
		              if (const auto* problem = std::get_if<std::string>(&town); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              Json items = Json::array();
		              for (const auto abode : std::get<0>(town).second->abodes)
		              {
			              auto item = Listed(*registry, Info(sources), abode);
			              if (const auto* home = registry->Valid(abode) ? registry->TryGet<const Abode>(abode) : nullptr)
			              {
				              Json people = Json::array();
				              for (const auto villager : home->inhabitants)
				              {
					              people.push_back(ToId(villager));
				              }
				              item["inhabitants"] = std::move(people);
				              item["couple"] = Json::array({Id(home->couple[0]), Id(home->couple[1])});
				              item["present_at_home"] = home->presentAtHome;
				              item["food"] = home->foodAmount;
				              item["wood"] = home->woodAmount;
			              }
			              items.push_back(std::move(item));
		              }
		              return QueryResult::Value(std::move(items));
	              });
	provider->Add(Query("wonders",
	                    "The wonders: town number, tribe, power, whether finished; and the power that each tribe gives "
	                    "each player, with the most it gave",
	                    {}, ResultKind::Object),
	              [sources](const QueryContext& /*context*/) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto* info = Info(sources);
		              Json wonders = Json::array();
		              registry->Each<const ecs::components::Wonder, const Abode>(
		                  [&](entt::entity entity, const ecs::components::Wonder& wonder, const Abode& abode) {
			                  auto item = ToListItem(entity, Describe(*registry, entity, info));
			                  item["town"] = abode.townId;
			                  item["tribe"] = info != nullptr && abode.info != AbodeInfo::None
			                                      ? static_cast<int>(info->abode.at(static_cast<size_t>(abode.info)).tribeType)
			                                      : -1;
			                  item["power"] = wonder.power;
			                  item["finished"] = !registry->AllOf<ecs::components::BuildProgress>(entity);
			                  wonders.push_back(std::move(item));
		                  });
		              Json players = Json::array();
		              registry->Each<const ecs::components::Player>([&](const ecs::components::Player& player) {
			              players.push_back({{"player", static_cast<int>(player.name)},
			                                 {"tribalPower", player.miracles.tribalPower},
			                                 {"mostTribalPower", player.miracles.maxTribalPower}});
		              });
		              return QueryResult::Value({{"wonders", std::move(wonders)}, {"players", std::move(players)}});
	              });
	provider->Add(Query("belief", "A town's owner and its belief in each player", {id}),
	              [sources](const QueryContext& context) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto town = TownParam(*registry, context.params);
		              if (const auto* problem = std::get_if<std::string>(&town); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto [entity, component] = std::get<0>(town);
		              Json result = Json::object();
		              result["id"] = ToId(entity);
		              result["number"] = component->id;
		              result["owner"] = static_cast<int>(component->owner);
		              result["gained"] = component->gained;
		              result["worship_site"] = Id(component->worshipSite);
		              if (const auto* impression = registry->TryGet<const ecs::components::TownImpression>(entity))
		              {
			              const auto& belief = impression->belief;
			              result["belief"] = belief.belief;
			              result["pending"] = belief.pending;
			              result["recent"] = belief.recent;
			              result["cap"] = belief.cap;
			              result["neutral"] = belief.neutral;
			              result["scale"] = belief.scale;
		              }
		              return QueryResult::Value(std::move(result));
	              });
	provider->Add(Query("spells", "A town's miracles, its centre's stone hands and its site's icons", {id}),
	              [sources](const QueryContext& context) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto town = TownParam(*registry, context.params);
		              if (const auto* problem = std::get_if<std::string>(&town); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              const auto [entity, component] = std::get<0>(town);
		              Json result = Json::object();
		              result["id"] = ToId(entity);
		              result["owner"] = static_cast<int>(component->owner);
		              Json held = Json::array();
		              if (const auto* magic = registry->TryGet<const ecs::components::TownMagic>(entity))
		              {
			              for (size_t i = 0; i < magic->held.size(); ++i)
			              {
				              if (magic->held.at(i))
				              {
					              held.push_back(static_cast<int>(i));
				              }
			              }
		              }
		              result["magic_held"] = std::move(held);
		              Json hands = Json::array();
		              registry->Each<const ecs::components::TownCentreIcon>(
		                  [&](entt::entity icon, const ecs::components::TownCentreIcon& hand) {
			                  if (hand.town == entity)
			                  {
				                  hands.push_back(Json {{"id", ToId(icon)},
				                                        {"hand", hand.hand},
				                                        {"seed", static_cast<int>(hand.seed)},
				                                        {"power_ups", hand.powerUps}});
			                  }
		                  });
		              result["hands"] = std::move(hands);
		              Json siteIcons = Json::array();
		              registry->Each<const ecs::components::WorshipIcon>(
		                  [&](entt::entity icon, const ecs::components::WorshipIcon& worship) {
			                  if (worship.site == component->worshipSite && worship.site != entt::null)
			                  {
				                  Json seedsOut = Json::array();
				                  for (const auto seed : worship.seedsOut)
				                  {
					                  seedsOut.push_back(Id(seed));
				                  }
				                  siteIcons.push_back(Json {{"id", ToId(icon)},
				                                            {"seed", static_cast<int>(worship.seed)},
				                                            {"place", worship.place},
				                                            {"charging", worship.charging},
				                                            {"store", worship.store},
				                                            {"seeds_out", std::move(seedsOut)}});
			                  }
		                  });
		              result["site_icons"] = std::move(siteIcons);
		              return QueryResult::Value(std::move(result));
	              });
	provider->Add(Query("homeless", "A town's people without a home, newest first", {id}, ResultKind::List),
	              [sources](const QueryContext& context) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              const auto town = TownParam(*registry, context.params);
		              if (const auto* problem = std::get_if<std::string>(&town); problem != nullptr)
		              {
			              return QueryResult::Error(*problem);
		              }
		              Json items = Json::array();
		              for (const auto villager : std::get<0>(town).second->homelessVillagers)
		              {
			              items.push_back(Listed(*registry, Info(sources), villager));
		              }
		              return QueryResult::Value(std::move(items));
	              });
	return provider;
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeWorshipProvider(WorldSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("worship");
	provider->Add(Query("sites",
	                    "The worship sites: their temple, player, tribe, place round the temple, towns, altar, how far "
	                    "they are built, their worshippers (newest first) and food on its way, and their prayer power: "
	                    "dancers, battery, what can be drawn this turn and what has been, the dance's intensity and the "
	                    "strain",
	                    {}, ResultKind::List),
	              [sources](const QueryContext& /*context*/) {
		              const auto* registry = Registry(sources);
		              if (registry == nullptr)
		              {
			              return QueryResult::Error(std::string(k_NoRegistry));
		              }
		              Json items = Json::array();
		              registry->Each<const WorshipSite>([&](entt::entity entity, const WorshipSite& site) {
			              auto item = Listed(*registry, Info(sources), entity);
			              item["temple"] = Id(site.temple);
			              item["player"] = static_cast<int>(site.player);
			              item["tribe"] = static_cast<int>(site.tribe);
			              item["place"] = site.place;
			              item["facing"] = site.facing;
			              Json towns = Json::array();
			              for (const auto town : site.towns)
			              {
				              towns.push_back(Id(town));
			              }
			              item["towns"] = std::move(towns);
			              item["altar"] = Id(site.altar);
			              item["dance"] = Id(site.dance);
			              item["food_pot"] = Id(site.foodPot);
			              Json worshippers = Json::array();
			              for (const auto villager : site.worshippers)
			              {
				              worshippers.push_back(Id(villager));
			              }
			              item["worshippers"] = std::move(worshippers);
			              item["food_on_the_way"] = site.foodOnTheWay;
			              const auto* dance = registry->Valid(site.dance) ? registry->TryGet<const Dance>(site.dance) : nullptr;
			              item["dancers"] = dance != nullptr ? dance->dancers : 0;
			              item["dancing"] = dance != nullptr && dance->state == Dance::State::Dancing;
			              const auto* progress = registry->TryGet<const BuildProgress>(entity);
			              item["built"] = progress == nullptr ? 1.0f : progress->built;
			              if (const auto* chants = registry->TryGet<const WorshipChants>(entity); chants != nullptr)
			              {
				              item["battery"] = chants->battery;
				              item["available"] = chants->available;
				              item["used"] = chants->used;
				              item["requested"] = chants->requested;
				              item["dance_intensity"] = chants->danceIntensity;
				              item["strain"] = chants->strain;
			              }
			              items.push_back(std::move(item));
		              });
		              return QueryResult::Value(std::move(items));
	              });
	return provider;
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeInfluenceProvider(InfluenceSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("influence");
	const ParameterDescription player = Parameter("player", "integer", "The player's number, 0 (the first) by default", false);
	const auto influenceJson = [](const InfluenceAt& at) {
		return Json {
		    {"influence", at.influence}, {"hand_point", at.handPoint}, {"raw", at.raw}, {"inside", at.handPoint > 0.0f}};
	};
	const ParameterDescription handPlayer =
	    Parameter("player", "integer", "The player's number, the player of this computer by default", false);
	provider->Add(Query("hand",
	                    "The hand's share: the player's influence where their hand is (with what the hand keeps past the "
	                    "border), at the hand's own place, and their own; whether the hand is inside",
	                    {handPlayer}),
	              [sources, influenceJson](const QueryContext& context) {
		              const auto number = context.params.contains("player") || !sources.ownPlayer ? PlayerParam(context.params)
		                                                                                          : sources.ownPlayer();
		              const auto hand = sources.hand ? sources.hand(number) : std::nullopt;
		              if (!hand.has_value())
		              {
			              return QueryResult::Error("the player has no hand");
		              }
		              const auto at = sources.at ? sources.at(number, *hand) : std::nullopt;
		              if (!at.has_value())
		              {
			              return QueryResult::Error("there is no influence: no land is loaded");
		              }
		              auto result = influenceJson(*at);
		              result["player"] = number;
		              result["hand"] = Point(*hand);
		              result["border_shown"] = sources.borderShown ? sources.borderShown(number) : false;
		              return QueryResult::Value(std::move(result));
	              });
	provider->Add(
	    Query("at", "A player's influence at a point", {Parameter("position", "point", "[x, z] or [x, y, z]", true), player}),
	    [sources, influenceJson](const QueryContext& context) {
		    const auto position = context.params.find("position");
		    const auto point = position == context.params.end() ? std::nullopt : ReadPoint(*position);
		    if (!point.has_value())
		    {
			    return QueryResult::Error("position must be [x, z] or [x, y, z]");
		    }
		    const glm::vec3 at3(static_cast<float>((*point)[0]), static_cast<float>((*point)[1]),
		                        static_cast<float>((*point)[2]));
		    const auto number = PlayerParam(context.params);
		    const auto at = sources.at ? sources.at(number, at3) : std::nullopt;
		    if (!at.has_value())
		    {
			    return QueryResult::Error("there is no influence: no land is loaded");
		    }
		    auto result = influenceJson(*at);
		    result["player"] = number;
		    return QueryResult::Value(std::move(result));
	    });
	provider->Add(Query("state", "How many circles of influence there are"), [sources](const QueryContext& /*context*/) {
		return QueryResult::Value({{"circles", sources.circles ? sources.circles() : 0}});
	});
	return provider;
}

std::unique_ptr<ProviderInterface> openblack::inspector::MakeAudioProvider(AudioSources sources)
{
	auto provider = std::make_unique<FunctionProvider>("audio");
	provider->Add(Query("state", "The volumes, whether music plays, how many sounds play, and where the placed sounds are "
	                             "heard from (listener: the camera, or a camera.set override while it is shown)"),
	              [sources](const QueryContext& /*context*/) {
		              const auto state = sources.state ? sources.state() : std::nullopt;
		              if (!state.has_value())
		              {
			              return QueryResult::Error("there is no audio");
		              }
		              size_t playing = 0;
		              if (const auto* registry = sources.emitters ? sources.emitters() : nullptr; registry != nullptr)
		              {
			              registry->Each<const AudioEmitter>([&playing](entt::entity /*entity*/, const AudioEmitter& emitter) {
				              playing += emitter.state == audio::AudioStatus::Playing ? 1 : 0;
			              });
		              }
		              Json attached = Json::array();
		              for (const auto& [music, thing] : state->attachedMusic)
		              {
			              attached.push_back({{"music", music}, {"thing", thing}});
		              }
		              Json channels = Json::array();
		              for (const auto& channel : state->musicChannels)
		              {
			              Json item = {{"bank", channel.bank}, {"volume", channel.volume}};
			              if (channel.position)
			              {
				              item["position"] = {channel.position->x, channel.position->y, channel.position->z};
			              }
			              channels.push_back(std::move(item));
		              }
		              return QueryResult::Value(
		                  {{"global_volume", state->globalVolume},
		                   {"sfx_volume", state->sfxVolume},
		                   {"music_volume", state->musicVolume},
		                   {"music_active", state->musicActive},
		                   {"music_playing", state->musicPlaying},
		                   {"land_music", state->landMusic},
		                   {"script_music", state->scriptMusic},
		                   {"script_music_line", state->scriptMusicLine},
		                   {"script_music_word", state->scriptMusicWord},
		                   {"script_music_ms", state->scriptMusicMs.has_value() ? Json(*state->scriptMusicMs) : Json(nullptr)},
		                   {"alignment_music", state->alignmentMusic},
		                   {"attached_music", std::move(attached)},
		                   {"music_channels", std::move(channels)},
		                   {"sounds_playing", playing},
		                   {"listener", {state->listener.x, state->listener.y, state->listener.z}}});
	              });
	// A sound as the tools see it, with the name of its bank file, its sample and its wave file
	const auto soundItem = [sources](entt::entity entity, const AudioEmitter& emitter) {
		Json item = {
		    {"id", ToId(entity)},
		    {"sound", emitter.soundId},
		    {"name", sources.soundName ? sources.soundName(emitter.soundId) : std::string()},
		    {"bank", emitter.bank},
		    {"state", StatusName(emitter.state)},
		    {"loop", LoopName(emitter.loop)},
		    {"volume", emitter.volume},
		    {"gain", emitter.gain},
		    {"music", emitter.music},
		    {"owner", Id(emitter.owner)},
		};
		if (emitter.spatial)
		{
			item["position"] = Point(emitter.position);
			item["min_distance"] = emitter.minDistance;
			item["max_distance"] = emitter.maxDistance;
		}
		return item;
	};
	provider->Add(Query("sounds", "The sounds about a point, nearest first (sounds without a place are left out)", {},
	                    ResultKind::List, true),
	              [sources, soundItem](const QueryContext& /*context*/) {
		              const auto* registry = sources.emitters ? sources.emitters() : nullptr;
		              if (registry == nullptr)
		              {
			              return QueryResult::Error("there is no audio");
		              }
		              Json items = Json::array();
		              registry->Each<const AudioEmitter>(
		                  [&items, &soundItem](entt::entity entity, const AudioEmitter& emitter) {
			                  if (emitter.spatial)
			                  {
				                  items.push_back(soundItem(entity, emitter));
			                  }
		                  });
		              return QueryResult::Value(std::move(items));
	              });
	provider->Add(
	    Query("unplaced", "The sounds that play without a place, such as a script's sound with no place", {}, ResultKind::List),
	    [sources, soundItem](const QueryContext& /*context*/) {
		    const auto* registry = sources.emitters ? sources.emitters() : nullptr;
		    if (registry == nullptr)
		    {
			    return QueryResult::Error("there is no audio");
		    }
		    Json items = Json::array();
		    registry->Each<const AudioEmitter>([&items, &soundItem](entt::entity entity, const AudioEmitter& emitter) {
			    if (!emitter.spatial && emitter.state != audio::AudioStatus::Stopped)
			    {
				    items.push_back(soundItem(entity, emitter));
			    }
		    });
		    return QueryResult::Value(std::move(items));
	    });
	provider->Add(Query("recent",
	                    "The last requests to start a sound, oldest first, also the short sounds that have stopped and the "
	                    "requests that did not start (why_not tells why). Give after: the serial of the last request that you "
	                    "saw, to get only the newer ones",
	                    {Parameter("after", "integer", "Only the requests with a larger serial (0 by default)", false)},
	                    ResultKind::List),
	              [sources](const QueryContext& context) {
		              if (!sources.recentStarts)
		              {
			              return QueryResult::Error("there is no audio");
		              }
		              uint64_t after = 0;
		              if (const auto it = context.params.find("after"); it != context.params.end())
		              {
			              if (!it->is_number_integer() || it->get<int64_t>() < 0)
			              {
				              return QueryResult::Error("give after as a whole number, 0 or more");
			              }
			              after = it->get<uint64_t>();
		              }
		              Json items = Json::array();
		              for (const auto& start : sources.recentStarts(after))
		              {
			              Json item = {
			                  {"serial", start.serial},
			                  {"turn", start.turn},
			                  {"sound", start.sound},
			                  {"name", sources.soundName ? sources.soundName(start.sound) : std::string()},
			                  {"started", start.notStarted.empty()},
			              };
			              if (start.position.has_value())
			              {
				              item["position"] = Point(*start.position);
			              }
			              if (!start.notStarted.empty())
			              {
				              item["why_not"] = start.notStarted;
			              }
			              items.push_back(std::move(item));
		              }
		              return QueryResult::Value(std::move(items));
	              });
	auto loseDevice = Query("lose_device",
	                        "A debug tool, not a rule of the game: the game acts as if the machine lost its sound device "
	                        "(lost true), or has it again (lost false); answers whether the device counts as lost",
	                        {Parameter("lost", "boolean", "Whether the device counts as lost", true)});
	loseDevice.writes = true;
	provider->Add(std::move(loseDevice), [sources](const QueryContext& context) {
		if (!sources.simulateDeviceLoss || !sources.deviceLost)
		{
			return QueryResult::Error("there is no audio");
		}
		const auto lost = context.params.find("lost");
		if (lost == context.params.end() || !lost->is_boolean())
		{
			return QueryResult::Error("give lost as true or false");
		}
		sources.simulateDeviceLoss(lost->get<bool>());
		return QueryResult::Value({{"device_lost", sources.deviceLost()}});
	});
	return provider;
}
