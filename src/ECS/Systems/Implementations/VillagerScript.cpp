/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// NOLINTNEXTLINE(modernize-macro-to-enum): The headers test this macro with ifdef.
#define LOCATOR_IMPLEMENTATIONS 1

#include "VillagerScript.h"

#include <cmath>

#include <array>
#include <optional>

#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/CameraEdits.h"
#include "3D/CameraTrack.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsAngle.h"
#include "Common/GameRandom.h"
#include "Common/PortableRotations.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/DetailMeshes.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptAnimation.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptRemind.h"
#include "ECS/Components/ScriptStateArguments.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WalkPath.h"
#include "ECS/Components/WallHug.h"
#include "ECS/LivingFacing.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownCensus.h"
#include "ECS/VillagerAge.h"
#include "ECS/VillagerClips.h"
#include "ECS/VillagerMemory.h"
#include "ECS/VillagerScriptRules.h"
#include "ECS/VillagerSkeletons.h"
#include "ECS/WalkerPlacement.h"
#include "ECS/WallHugRules.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "VillagerAnimate.h"
#include "VillagerHome.h"

using namespace openblack;
using namespace openblack::ecs::components;
namespace villager_script = openblack::ecs::villager_script;
namespace rules = openblack::ecs::villager_script_rules;

namespace
{
auto& Entities()
{
	return Locator::entitiesRegistry::value();
}

VillagerStates StateOf(const LivingAction& action, LivingAction::Index index)
{
	return static_cast<VillagerStates>(action.states.at(static_cast<size_t>(index)));
}

const GVillagerStateTableInfo& StateInfo(VillagerStates state)
{
	return Locator::infoConstants::value().villagerStateTable.at(static_cast<size_t>(state));
}

/// The state its top state works towards: the top state itself when that is a final one
VillagerStates FinalStateOf(const LivingAction& action)
{
	const auto top = StateOf(action, LivingAction::Index::Top);
	if (StateInfo(top).isFinalState != 0)
	{
		return top;
	}
	return StateOf(action, LivingAction::Index::Final);
}
} // namespace

namespace
{
/// How a villager stands for a script: on the land or not, dead or not, drowning or not
struct ScriptStanding
{
	bool onLand;
	bool dead;
	bool drowning;
};

std::optional<ScriptStanding> StandingOf(entt::entity villager)
{
	auto& registry = Entities();
	const auto* action = registry.TryGet<const LivingAction>(villager);
	if (action == nullptr || !registry.AllOf<Villager>(villager) || !Locator::livingActionSystem::has_value() ||
	    !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	// A villager is on the land unless held, flying or carried off; one just made is on it before it is filed in the
	// map's cells
	return ScriptStanding {.onLand = !registry.AnyOf<InHand, InPhysics, CarriedByTornado>(villager),
	                       .dead = FinalStateOf(*action) == VillagerStates::Dead,
	                       .drowning = StateOf(*action, LivingAction::Index::Top) == VillagerStates::Drowning};
}
} // namespace

bool villager_script::CanBeDirected(entt::entity villager)
{
	const auto standing = StandingOf(villager);
	return standing.has_value() && rules::CanBeDirected(standing->onLand, standing->dead, standing->drowning);
}

void villager_script::SetScriptState(entt::entity villager, VillagerStates state)
{
	// A drowning villager is taken too: only the natives refuse one
	const auto standing = StandingOf(villager);
	if (!standing.has_value() || !rules::CanTakeScriptState(standing->onLand, standing->dead))
	{
		return;
	}
	auto& action = Entities().Get<LivingAction>(villager);
	auto& living = Locator::livingActionSystem::value();
	villager_memory::StorePreviousState(action);
	// The states it leaves are told, but have no say: the script's word goes
	living.VillagerCallExitState(action, LivingAction::Index::Top, state);
	if (FinalStateOf(action) != StateOf(action, LivingAction::Index::Top))
	{
		living.VillagerCallExitState(action, LivingAction::Index::Final, state);
	}
	// Only the walking states take steps: in any other the walk it was on ends where it stands
	if (!rules::KeepsWalking(state))
	{
		walker_placement::Stop(Entities(), villager);
	}
	// Only the new state's entry has its say: it can refuse, or send the villager back to the script's work first
	living.VillagerEnterState(action, state);
	// Its clip starts from the beginning, and the new state has no turns to wait before it acts
	villager_animate::SetAnim(villager, villager_animate::StateClip(villager), true);
	action.turnsSinceStateChange = 0;
	action.turnsUntilStateChange = 0;
}

void villager_script::MoveTo(entt::entity villager, const map_coords::MapCoords& goal)
{
	auto& registry = Entities();
	// A villager that a creature lost from its hand comes back on the map, and walks when it lands (deviation row 328)
	if (const auto standing = StandingOf(villager);
	    standing.has_value() && rules::PutsBackForWalk(registry.AllOf<LostFromCreatureHand>(villager), standing->dead) &&
	    Locator::creatureObjectActionSystem::has_value())
	{
		if (registry.AllOf<ScriptControlled>(villager))
		{
			registry.AssignOrReplace<ScriptMoveOnLanding>(villager, ScriptMoveOnLanding {.goal = goal});
		}
		Locator::creatureObjectActionSystem::value().PutBackLost(villager);
		return;
	}
	if (!CanBeDirected(villager))
	{
		// A villager that flies in the script's hands keeps the order and walks when it lands
		const auto standing = StandingOf(villager);
		if (standing.has_value() &&
		    rules::KeepsMoveUntilLanding(registry.AllOf<ScriptControlled>(villager), registry.AllOf<InPhysics>(villager),
		                                 registry.AnyOf<InHand, CarriedByTornado>(villager), standing->dead))
		{
			registry.AssignOrReplace<ScriptMoveOnLanding>(villager, ScriptMoveOnLanding {.goal = goal});
		}
		return;
	}
	if (!registry.AllOf<WallHug, Transform>(villager))
	{
		return;
	}
	// A new order replaces an order that waited for the landing
	registry.Remove<ScriptMoveOnLanding>(villager);
	// Already within a turn's step of the goal: it waits there for the script
	const auto here = glm::xz(registry.Get<const Transform>(villager).position);
	if (rules::WithinAStepOfGoalPlace(here, glm::ivec2(goal.x, goal.z), registry.Get<const WallHug>(villager).speed))
	{
		SetScriptState(villager, VillagerStates::InScript);
		return;
	}
	auto& action = registry.Get<LivingAction>(villager);
	if (Locator::livingActionSystem::value().VillagerSetCurrentAndDestinationState(action, VillagerStates::MoveToPos,
	                                                                               VillagerStates::InScript))
	{
		// A script's walk goes straight to the point, through anything in the way: buildings, gates, rocks
		villager_home::SetupMobileMoveTo(action, goal, villager_home::WalkWay::StraightThrough);
	}
}

std::optional<map_coords::MapCoords> villager_script::TakeMoveOnLanding(entt::entity villager)
{
	auto& registry = Entities();
	const auto* order = registry.TryGet<const ScriptMoveOnLanding>(villager);
	if (order == nullptr)
	{
		return std::nullopt;
	}
	const auto goal = order->goal;
	registry.Remove<ScriptMoveOnLanding>(villager);
	return goal;
}

void villager_script::SetScriptAnimation(entt::entity villager, AnimId clip, uint32_t plays)
{
	Entities().AssignOrReplace<ScriptAnimation>(villager, clip, plays);
}

namespace
{
ScriptStateArguments& ArgumentsOf(entt::entity villager)
{
	auto& registry = Entities();
	if (auto* arguments = registry.TryGet<ScriptStateArguments>(villager); arguments != nullptr)
	{
		return *arguments;
	}
	return registry.Assign<ScriptStateArguments>(villager);
}
} // namespace

void villager_script::SetScriptPlace(entt::entity villager, glm::vec2 place)
{
	ArgumentsOf(villager).place = place;
}

void villager_script::SetScriptNumber(entt::entity villager, float number)
{
	ArgumentsOf(villager).number = number;
}

void villager_script::SetScriptNumbers(entt::entity villager, uint32_t first, uint32_t second)
{
	auto& arguments = ArgumentsOf(villager);
	arguments.first = first;
	arguments.second = second;
}

bool villager_script::HasPlayedScriptAnimation(entt::entity villager)
{
	auto& registry = Entities();
	const auto* action = registry.TryGet<const LivingAction>(villager);
	if (action == nullptr)
	{
		return true;
	}
	const auto* animation = registry.TryGet<const ScriptAnimation>(villager);
	return rules::HasPlayedScriptClip(StateOf(*action, LivingAction::Index::Top),
	                                  animation != nullptr ? animation->playsLeft : 0);
}

int32_t villager_script::ScriptClip(entt::entity villager)
{
	const auto* animation = Entities().TryGet<const ScriptAnimation>(villager);
	return animation != nullptr ? static_cast<int32_t>(animation->clip) : static_cast<int32_t>(AnimId::Invalid);
}

void villager_script::SetAge(entt::entity villager, uint32_t age)
{
	auto& registry = Entities();
	auto* person = registry.TryGet<Villager>(villager);
	if (person == nullptr || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& info = GVillagerInfo::Row(RowOf(*person, GVillagerInfo::Find));
	const auto setting = villager_age::SetAge(age, villager_age::AgeNow(*person), info.grownUpAge);
	person->lifeStage = setting.child ? Villager::LifeStage::Child : Villager::LifeStage::Adult;
	ecs::town_census::VillagerChanged(registry, villager);
	if (setting.childModel.has_value())
	{
		// A grown villager made young wears its kind's child models at their three distances; a child made grown its
		// kind's adult models. A skeleton keeps the skeleton's model either way.
		const auto models = villager_skeleton::ModelsFor(villager, *setting.childModel);
		if (auto* mesh = registry.TryGet<Mesh>(villager); mesh != nullptr)
		{
			mesh->id = models[0];
		}
		if (auto* detail = registry.TryGet<DetailMeshes>(villager); detail != nullptr)
		{
			detail->meshes = models;
		}
	}
	// Its size starts at its age's and then grows, as a newly made villager's does
	if (auto* transform = registry.TryGet<Transform>(villager); transform != nullptr)
	{
		const auto start = villager_age::StartScale(setting.age, info.grownUpAge, info.ageToScale.values,
		                                            villager_age::BeforeTable(info.dancingSpeed));
		const auto grown =
		    villager_age::GrownScale(setting.age, info.grownUpAge, info.ageToScale.values, start, [](float limit) {
			    return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameFloatRand(limit) : 0.0f;
		    });
		// The size changes two times: to the start size, then to the grown size. For each change that gives a new size, a
		// villager in the map's cells comes out of them at its old size and goes in again at its new size.
		ecs::thing_map_place::Resize(registry, villager, start);
		ecs::thing_map_place::Resize(registry, villager, grown);
	}
	villager_age::SetBirthTurnForAge(*person, setting.age);
	registry.SetDirty();
}

namespace
{
/// The rules of the script states of the game that the program plays. The base rules when no system gives them.
rules::EditionRules ScriptRules()
{
	return Locator::livingActionSystem::has_value() ? Locator::livingActionSystem::value().ScriptRules()
	                                                : rules::EditionRules {};
}

ScriptRemind& RemindOf(entt::entity villager)
{
	auto& registry = Entities();
	if (auto* remind = registry.TryGet<ScriptRemind>(villager); remind != nullptr)
	{
		return *remind;
	}
	return registry.Assign<ScriptRemind>(villager);
}

/// The villager keeps in mind the goal of its walk (or where it stands) and what its script gave it
void KeepInMind(entt::entity villager, ScriptRemind& remind)
{
	auto& registry = Entities();
	const auto* wallHug = registry.TryGet<const WallHug>(villager);
	// The goal keeps its height above the land. A villager that stands on the land has no height.
	const auto goal =
	    wallHug != nullptr
	        ? map_coords::MapCoords {.x = wallHug->goalPlace.x, .z = wallHug->goalPlace.y, .altitude = wallHug->goalHeight}
	        : map_coords::MapCoords {};
	remind.goal = rules::KeptGoal(goal, ecs::thing_map_place::Of(registry, villager), remind.returnTo);
	const auto* arguments = registry.TryGet<const ScriptStateArguments>(villager);
	remind.arguments = arguments != nullptr ? *arguments : ScriptStateArguments {};
	const auto* animation = registry.TryGet<const ScriptAnimation>(villager);
	remind.animation = animation != nullptr ? std::optional(*animation) : std::nullopt;
}

/// The villager takes back the goal and the script's values it kept in mind
void BringBackToMind(entt::entity villager, const ScriptRemind& remind)
{
	auto& registry = Entities();
	if (auto* wallHug = registry.TryGet<WallHug>(villager); wallHug != nullptr)
	{
		wallHug->goalPlace = {remind.goal.x, remind.goal.z};
		wallHug->goalHeight = remind.goal.altitude;
	}
	registry.AssignOrReplace<ScriptStateArguments>(villager, remind.arguments);
	if (remind.animation.has_value())
	{
		registry.AssignOrReplace<ScriptAnimation>(villager, *remind.animation);
	}
	else
	{
		registry.Remove<ScriptAnimation>(villager);
	}
}

/// The point of its track that the walk of a villager is at, as a map position at altitude 0
std::optional<map_coords::MapCoords> TrackPointOf(entt::entity villager)
{
	auto* path = Entities().TryGet<WalkPath>(villager);
	if (path == nullptr || !path->living)
	{
		return std::nullopt;
	}
	return map_coords::FromMetres(camera_track::LivingWalkPoint(path->walk, *path->track));
}
} // namespace

void villager_script::OverrideAnimation(entt::entity villager, int32_t clip)
{
	// A clip the game doesn't have plays its first
	const auto played = clip >= 0 && clip < static_cast<int32_t>(AnimId::_count) ? clip : 0;
	// The same clip plays on; another starts from its beginning, and plays until its state next chooses a clip
	if (villager_animate::CurrentClip(villager) != static_cast<AnimId>(played))
	{
		villager_animate::SetAnim(villager, played, true);
	}
	// It keeps the clip in mind, to play it again when it comes back to the script's clip after something takes it away
	auto& remind = RemindOf(villager);
	KeepInMind(villager, remind);
	remind.returnTo = VillagerStates::InvalidState;
	remind.clip = clip;
}

std::optional<float> villager_script::YAngle(entt::entity villager)
{
	const auto* wallHug = Entities().TryGet<const WallHug>(villager);
	return wallHug != nullptr ? std::optional(wallHug->yAngle) : std::nullopt;
}

void villager_script::SetYAngle(entt::entity villager, float angle)
{
	auto& registry = Entities();
	auto* transform = registry.TryGet<Transform>(villager);
	auto* wallHug = registry.TryGet<WallHug>(villager);
	if (transform == nullptr || wallHug == nullptr)
	{
		return;
	}
	openblack::ecs::living_facing::FaceAngle(registry, villager, angle);
}

bool villager_script::StartPathWalk(entt::entity villager, int32_t number, bool forward, float from, float to)
{
	auto& registry = Entities();
	auto track = camera_edits::FindTrack(number);
	if (track == nullptr || !registry.AllOf<LivingAction, WallHug>(villager))
	{
		return false;
	}
	const auto speed = wall_hug::WholeSpeed(registry.Get<const WallHug>(villager).speed);
	auto walk = camera_track::StartWalk(*track, forward, from, to);
	walk.step = camera_track::LivingStep(*track, speed, false);
	registry.AssignOrReplace<WalkPath>(
	    villager, WalkPath {.number = number, .track = std::move(track), .walk = walk, .living = true, .speed = speed});
	// It walks it, then waits for the script; its clip starts again
	auto& action = registry.Get<LivingAction>(villager);
	if (Locator::livingActionSystem::value().VillagerSetCurrentAndDestinationState(action, VillagerStates::MoveAlongPath,
	                                                                               VillagerStates::InScript))
	{
		villager_animate::SetAnim(villager, villager_animate::StateClip(villager), true);
	}
	return true;
}

std::optional<float> villager_script::PathWalkPercentage(entt::entity villager)
{
	const auto* path = Entities().TryGet<const WalkPath>(villager);
	if (path == nullptr || !path->living)
	{
		return std::nullopt;
	}
	return camera_track::Percentage(path->walk, *path->track);
}

uint32_t villager_script::MoveAlongPath(LivingAction& action)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	auto* path = registry.TryGet<WalkPath>(villager);
	if (path == nullptr || !path->living || !registry.AllOf<WallHug, Transform>(villager))
	{
		return 1;
	}
	// A change of walking speed changes how far along the track it gets each turn, and its clip starts again
	const auto speed = wall_hug::WholeSpeed(registry.Get<const WallHug>(villager).speed);
	if (speed != path->speed)
	{
		path->walk.step = camera_track::LivingStep(*path->track, speed, true);
		villager_animate::SetAnim(villager, villager_animate::StateClip(villager), true);
		path->speed = speed;
	}
	const auto point = camera_track::LivingWalkTurn(path->walk, *path->track);
	if (!point.has_value())
	{
		Locator::livingActionSystem::value().VillagerSetTopStateToFinal(action);
		return 1;
	}
	auto& transform = registry.Get<Transform>(villager);
	// It faces where it goes, unless that is right where it stands
	const auto offset = *point - glm::xz(transform.position);
	constexpr float k_LeastSquaredDistance = 0.001f;
	if (glm::dot(offset, offset) > k_LeastSquaredDistance)
	{
		SetYAngle(villager, portable_math::Atan2(offset.y, offset.x));
	}
	// At the map position there, on the ground
	const auto place = map_coords::FromMetres(*point);
	const auto placed = map_coords::ToMetres(place);
	const float height = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(placed) : 0.0f;
	ecs::thing_map_place::Put(registry, villager, place, height);
	registry.SetDirty();
	return 1;
}

uint32_t villager_script::InScript(LivingAction& /*action*/)
{
	return 1;
}

uint32_t villager_script::ScriptPlayAnim(LivingAction& action)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	auto* animation = registry.TryGet<ScriptAnimation>(villager);
	if (animation == nullptr)
	{
		return 1;
	}
	const auto step = rules::StepScriptClip(animation->playsLeft);
	animation->playsLeft = step.playsLeft;
	// In Creature Isle, a clip that does not loop starts again for the next play
	if (step.then.has_value() &&
	    rules::RestartsClipForPlay(ScriptRules(),
	                               villager_clips::ClipLoops(villager_animate::CurrentClip(villager)).value_or(true),
	                               action.turnsSinceStateChange))
	{
		villager_animate::RestartClip(villager);
	}
	if (step.then.has_value())
	{
		Locator::livingActionSystem::value().VillagerPlayAnimThenSetState(action, *step.then);
	}
	return 1;
}

uint32_t villager_script::ScriptWanderAroundPosition(LivingAction& action)
{
	const auto step = rules::StepWander(action.turnsUntilStateChange);
	action.turnsUntilStateChange = step.turnsLeft;
	if (!step.setsOff)
	{
		return 1;
	}
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	const auto* found = registry.TryGet<const ScriptStateArguments>(villager);
	const auto arguments = found != nullptr ? *found : ScriptStateArguments {};
	// A stop at a random bearing from the place, up to the script's distance away
	auto& random = Locator::gameRandom::value();
	auto stop = map_coords::FromMetres(arguments.place);
	const float bearing = random.GameFloatRand(rules::k_FullTurn);
	const float distance = random.GameFloatRand(arguments.number);
	gutils::AddDistanceFromAngle(stop, bearing, distance);
	villager_home::SetupMoveTo(action, stop, VillagerStates::ScriptWanderAroundPosition);
	action.turnsUntilStateChange =
	    rules::WanderPause(arguments.first, arguments.second, [&random](uint32_t limit) { return random.GameRand(limit); });
	return 1;
}

uint32_t villager_script::ScriptGoAndMoveAlongPath(LivingAction& action)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	const auto* path = registry.TryGet<const WalkPath>(villager);
	const auto* wallHug = registry.TryGet<const WallHug>(villager);
	if (path == nullptr || !path->living || wallHug == nullptr)
	{
		return 1;
	}
	// At the point: it walks on along the track from the share of the way it had walked, then waits for the script
	if (villager_home::AreWeThere(villager, wallHug->goalPlace))
	{
		const auto number = path->number;
		const auto forward = path->walk.forward;
		const auto from = camera_track::Percentage(path->walk, *path->track);
		const auto to = path->walk.to;
		StartPathWalk(villager, number, forward, from, to);
		return 1;
	}
	if (const auto point = TrackPointOf(villager); point.has_value())
	{
		villager_home::SetupMoveTo(action, *point, VillagerStates::ScriptGoAndMoveAlongPath,
		                           villager_home::WalkWay::StraightThrough);
	}
	return 1;
}

ecs::VillagerStateEntry villager_script::EnterInScript(LivingAction& action, VillagerStates from, VillagerStates into)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	auto* remind = registry.TryGet<ScriptRemind>(villager);
	if (remind == nullptr || !rules::GoesBackToKeptWork(from, into, remind->returnTo))
	{
		return true;
	}
	remind->returnTo = VillagerStates::InvalidState;
	const auto kept = *remind;
	BringBackToMind(villager, kept);
	SPDLOG_LOGGER_DEBUG(spdlog::get("ai"), "Villager #{}: goes back to its script's work, state {}, place ({}, {})",
	                    static_cast<uint32_t>(villager), static_cast<int>(into), kept.goal.x, kept.goal.z);
	// It walks back to its kept place, or to the point of its track that it had got to; the walk takes it on into the
	// state
	if (const auto point = TrackPointOf(villager); point.has_value())
	{
		villager_home::SetupMoveTo(action, *point, VillagerStates::ScriptGoAndMoveAlongPath,
		                           villager_home::WalkWay::StraightThrough);
	}
	else
	{
		// The walk keeps the height of the kept place above the land
		villager_home::SetupMoveTo(action, kept.goal, into, villager_home::WalkWay::StraightThrough);
	}
	return ecs::VillagerStateEntry::Outcome::SentOn;
}

ecs::VillagerStateEntry villager_script::EnterPlayAnim(LivingAction& action, VillagerStates from, VillagerStates into)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	auto* remind = registry.TryGet<ScriptRemind>(villager);
	if (remind == nullptr || !rules::GoesBackToKeptWork(from, into, remind->returnTo))
	{
		return true;
	}
	BringBackToMind(villager, *remind);
	remind->returnTo = VillagerStates::InvalidState;
	// Away from its kept place: it walks back there first, and the walk takes it on into the state
	if (const auto goal = remind->goal;
	    rules::HasKeptGoal(goal) && !villager_home::AreWeThere(villager, glm::ivec2 {goal.x, goal.z}))
	{
		// The walk keeps the height of the kept place above the land
		villager_home::SetupMoveTo(action, goal, into, villager_home::WalkWay::StraightThrough);
		return ecs::VillagerStateEntry::Outcome::SentOn;
	}
	// There: the clip a script forced starts again, unless it plays already
	const auto clip = rules::KeptClipToPlay(remind->clip, static_cast<int32_t>(AnimId::_count));
	if (villager_animate::CurrentClip(villager) != static_cast<AnimId>(clip))
	{
		villager_animate::SetAnim(villager, clip, true);
	}
	return true;
}

void villager_script::KeepScriptWorkInMind(entt::entity villager, VillagerStates returnTo)
{
	auto& remind = RemindOf(villager);
	remind.returnTo = returnTo;
	KeepInMind(villager, remind);
}

bool villager_script::ExitInScript(LivingAction& action, VillagerStates next)
{
	auto& registry = Entities();
	const auto villager = registry.ToEntity(action);
	// It stops going round anything it was going round
	registry.Remove<WallHugObjectReference, WallHugLookahead>(villager);
	const auto& info = StateInfo(next);
	if (info.isScriptState != 0)
	{
		// In Creature Isle, a villager that keeps work in mind keeps its place and its script's values again. It then has
		// no state to go back to.
		if (auto* remind = registry.TryGet<ScriptRemind>(villager); remind != nullptr && ScriptRules().keepsWorkOnScriptChange)
		{
			KeepInMind(villager, *remind);
			remind->returnTo = VillagerStates::InvalidState;
		}
		return false;
	}
	// It leaves the script's hands: it keeps in mind the state it worked towards and its place
	KeepScriptWorkInMind(villager, FinalStateOf(action));
	const rules::StateRules nextRules {.isScriptState = info.isScriptState != 0,
	                                   .isScriptInterruptable = info.isScriptInterruptableState != 0};
	return !rules::ScriptLetsGo(FinalStateOf(action), next, nextRules);
}
