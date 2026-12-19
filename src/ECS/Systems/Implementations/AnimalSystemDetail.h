/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <tuple>
#include <vector>

#include <LNDFile.h>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/L3DAnim.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Animals/AnimalRules.h"
#include "Animals/AnimalScriptPlay.h"
#include "Animals/BirdRules.h"
#include "Animals/GrazerRules.h"
#include "Animals/HunterRules.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/ScriptAnimation.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Map.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFind.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Physics/LivingRules.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

// The animal system's own helpers, shared by its source files: not for use elsewhere

namespace openblack::ecs::systems::animal_detail
{
using components::Animal;
using components::AnimalState;
using components::Mesh;
using components::Transform;

inline ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

inline const GAnimalInfo& InfoOf(AnimalInfo type)
{
	return Locator::infoConstants::value().animal.at(static_cast<size_t>(type));
}

inline float Ground(glm::vec2 xz)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
}

/// The height of the land at a map position, with no change to metres
inline float Ground(glm::ivec2 position)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetAltitude(position.x, position.y) : 0.0f;
}

inline float Random(float max)
{
	return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameFloatRand(max) : 0.0f;
}

inline uint32_t RandomWhole(uint32_t n)
{
	return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameRand(n) : 0;
}

inline bool IsBird(AnimalInfo type)
{
	return animals::birds::IsBird(type);
}

inline uint16_t SpeedStateOf(const GAnimalInfo& info, size_t index)
{
	const auto& group = info.speedGroup;
	const std::array speeds {group.speedDefault, group.speedFleeing, group.speed2, group.speed3, group.speed4, group.speed5};
	return static_cast<uint16_t>(speeds.at(index));
}

inline uint16_t TurnAngleOf(const Animal& animal)
{
	return static_cast<uint16_t>(InfoOf(animal.type).turnAngle);
}

inline glm::vec2 Metres(glm::ivec2 fixed)
{
	return {map_coords::ToMetres(fixed.x), map_coords::ToMetres(fixed.y)};
}

inline glm::ivec2 Fixed(glm::vec2 metres)
{
	return {map_coords::ToFixed(metres.x), map_coords::ToFixed(metres.y)};
}

inline glm::vec2 Xz(const glm::vec3& point)
{
	return {point.x, point.z};
}

inline bool OnMap(glm::vec2 point)
{
	return map_coords::InBounds(map_coords::FromMetres(point));
}

/// The game's number for an animal's state, the row of its table of the animals' states
inline size_t GameStateOf(AnimalState state)
{
	switch (state)
	{
	case AnimalState::Invalid:
		return 0;
	case AnimalState::MoveToPos:
		return 1;
	case AnimalState::InScript:
		return 4;
	case AnimalState::FleeingFromObject:
		return 6;
	case AnimalState::LookingAtObject:
		return 7;
	case AnimalState::Flying:
		return 10;
	case AnimalState::Landed:
		return 11;
	case AnimalState::SetDying:
		return 13;
	case AnimalState::Dying:
		return 14;
	case AnimalState::Dead:
		return 15;
	case AnimalState::Downed:
		return 17;
	case AnimalState::BeingEaten:
		return 18;
	case AnimalState::GotoFood:
		return 19;
	case AnimalState::ArrivesAtFood:
		return 20;
	case AnimalState::WaitForClip:
		return 23;
	case AnimalState::InHand:
		return 24;
	case AnimalState::MoveInFlock:
		return 27;
	case AnimalState::FleeingAndLookingAtObject:
		return 30;
	case AnimalState::StartWander:
		return 31;
	case AnimalState::Wander:
		return 32;
	case AnimalState::Eat:
		return 33;
	case AnimalState::SeekSleep:
		return 34;
	case AnimalState::Sleeps:
		return 35;
	case AnimalState::StartToEat:
		return 38;
	case AnimalState::FinishEating:
		return 39;
	case AnimalState::Pounce:
		return 40;
	case AnimalState::Chase:
		return 41;
	case AnimalState::SpecialMoveToPos:
		return 44;
	case AnimalState::FollowFlock:
		return 45;
	case AnimalState::InteractDecideWhatToDo:
		return 48;
	case AnimalState::FleeingFromPredator:
		return 49;
	case AnimalState::GivesBirth:
		return 50;
	case AnimalState::HideInLair:
		return 51;
	case AnimalState::ScriptPlayAnim:
		return animals::script_play::k_GameState;
	case AnimalState::DecideWhatToDo:
	default:
		return 43;
	}
}

/// The animal state that has a number in the game's animal state table. The first state with the number, so that 43 is
/// DecideWhatToDo. None for a number that no state of openblack has
inline std::optional<AnimalState> AnimalStateOfGame(size_t gameState)
{
	for (auto value = 0; value <= static_cast<int>(AnimalState::ScriptPlayAnim); ++value)
	{
		if (const auto state = static_cast<AnimalState>(value); GameStateOf(state) == gameState)
		{
			return state;
		}
	}
	return std::nullopt;
}

/// The row of a state in the game's table of the animal states: a row of the info struct, or an extra row of the info
/// file. Only the info file of Creature Isle has an extra row. Nothing for a number that the table does not have.
inline std::optional<GAnimalStateTableInfo> AnimalStateRowOf(size_t gameState)
{
	const auto& rows = Locator::infoConstants::value().animalStateTable;
	if (gameState < rows.size())
	{
		return rows.at(gameState);
	}
	if (!Locator::infoExtras::has_value())
	{
		return std::nullopt;
	}
	return info::RowOf(rows, Locator::infoExtras::value(), info::Table::AnimalStateTable, gameState);
}

/// The number of the state that an animal is to end up in, in the game's animal state table. This is its state when the
/// table marks that state as final. Else it is the state after its clip when it waits for a clip, or the state after
/// its move.
inline uint8_t FinalGameStateOf(const Animal& animal)
{
	const auto current = GameStateOf(animal.state);
	if (const auto row = AnimalStateRowOf(current); row.has_value() && row->isFinalState != 0)
	{
		return static_cast<uint8_t>(current);
	}
	return static_cast<uint8_t>(GameStateOf(animal.state == AnimalState::WaitForClip ? animal.afterClip : animal.finalState));
}

/// The exit of the state that the animal is to end up in, before the animal takes a new state. When that state is a
/// move, the animal clears its target: the prey of a hunter
inline void LeaveFinalState(Animal& animal)
{
	if (!animals::ExitClearsTarget(FinalGameStateOf(animal)))
	{
		return;
	}
	animal.move.target.reset();
	auto& registry = EntityRegistry();
	const auto entity = registry.ToEntity(animal);
	if (entity == entt::null)
	{
		return;
	}
	if (auto* wolf = registry.TryGet<components::SpellWolf>(entity))
	{
		wolf->hunt.prey = entt::null;
	}
	else if (auto* wild = registry.TryGet<components::Hunter>(entity))
	{
		wild->hunt.prey = entt::null;
	}
}

/// A grazer's clip of a state: it stands to decide, to be born, while a script holds it, while it looks at a thing and
/// once up from a landing; it grazes, lowers and raises its head, sleeps, falls dead, and otherwise moves, walking or
/// running by its speed
inline AnimId GrazerClipFor(const Animal& animal, AnimalState state)
{
	using animals::grazers::ClipSlot;
	auto slot = ClipSlot::Move;
	switch (state)
	{
	case AnimalState::DecideWhatToDo:
	case AnimalState::InScript:
	case AnimalState::FleeingAndLookingAtObject:
	case AnimalState::LookingAtObject:
	case AnimalState::InteractDecideWhatToDo:
	case AnimalState::GivesBirth:
		slot = ClipSlot::Stand;
		break;
	case AnimalState::Eat:
		slot = ClipSlot::Eat;
		break;
	case AnimalState::StartToEat:
		slot = ClipSlot::StartToEat;
		break;
	case AnimalState::FinishEating:
		slot = ClipSlot::FinishEating;
		break;
	case AnimalState::Sleeps:
		slot = ClipSlot::Sleep;
		break;
	case AnimalState::Dying:
		slot = ClipSlot::Dying;
		break;
	default:
		break;
	}
	const auto& row =
	    Locator::infoConstants::value().speedThreshold.at(static_cast<size_t>(animals::grazers::ThresholdRowOf(animal.type)));
	return animals::grazers::Clip(
	    animal.type, slot, animal.move.speed,
	    {.walk = static_cast<uint16_t>(row.speedMaxWalk), .run = static_cast<uint16_t>(row.speedMaxRun)}, RandomWhole);
}

/// A wild hunter's clip of a state: it stands to decide, to give birth, while a script holds it and while it looks at a
/// thing. It eats, settles down to eat, gets up from its food, sleeps and leaps. Otherwise it moves: it prowls, walks or
/// runs by its speed
inline AnimId HunterClipFor(const Animal& animal, AnimalState state, const animals::hunters::KindClips& clips)
{
	switch (state)
	{
	case AnimalState::DecideWhatToDo:
	case AnimalState::InScript:
	case AnimalState::FleeingAndLookingAtObject:
	case AnimalState::LookingAtObject:
	case AnimalState::InteractDecideWhatToDo:
	case AnimalState::GivesBirth:
		return clips.stand;
	case AnimalState::Eat:
		return clips.eat;
	case AnimalState::StartToEat:
		return clips.startToEat;
	case AnimalState::FinishEating:
		return clips.upFromEat;
	case AnimalState::Sleeps:
	case AnimalState::HideInLair:
		return clips.sleep;
	case AnimalState::Pounce:
		return clips.pounce;
	default:
		break;
	}
	const auto& info = InfoOf(animal.type);
	const auto& row =
	    Locator::infoConstants::value().speedThreshold.at(static_cast<size_t>(animals::hunters::ThresholdRowOf(animal.type)));
	return animals::hunters::MoveClip(clips, animal.move.speed, SpeedStateOf(info, animals::hunters::k_UsualSpeed),
	                                  static_cast<uint16_t>(row.speedMaxRun));
}

/// The clip of a state that every kind of animal has: falling when brought down, lying dead, in a hand, flying and
/// landed. Each kind has its own clips. A kind with no clip for the state keeps the clip that it plays. None for the
/// other states
inline std::optional<AnimId> CommonStateClip(const Animal& animal, AnimalState state)
{
	const auto type = animal.type;
	switch (state)
	{
	case AnimalState::Downed:
		return animals::DyingClip(type).value_or(animal.animation);
	case AnimalState::BeingEaten:
	case AnimalState::Dead:
		return animals::DeadClip(type, animal.landingPose == physics::living::LandingPose::Front).value_or(animal.animation);
	case AnimalState::InHand:
		return physics::living::ClipsOf(type).inHand.value_or(animal.animation);
	case AnimalState::Flying:
		return physics::living::ClipsOf(type).thrown.value_or(animal.animation);
	case AnimalState::Landed:
		return physics::living::AnimalLandedClip(type, animal.landingPose).value_or(animal.animation);
	default:
		return std::nullopt;
	}
}

/// The clip of a state: the miracle's doves always flap their clip and its bats theirs; its wolves stand to decide,
/// leap, settle down to eat and eat, and run otherwise; the land's birds choose a flying clip afresh; the grazers and
/// the wild hunters take their own; a vulture keeps the clip that it plays
inline AnimId ClipFor(const Animal& animal, AnimalState state)
{
	const auto type = animal.type;
	// The state that plays for a script plays the clip that the script gave
	if (state == AnimalState::ScriptPlayAnim)
	{
		const auto entity = EntityRegistry().ToEntity(animal);
		const auto* script =
		    entity != entt::null ? EntityRegistry().TryGet<const components::ScriptAnimation>(entity) : nullptr;
		return script != nullptr ? script->clip : animal.animation;
	}
	if (const auto clip = CommonStateClip(animal, state))
	{
		return *clip;
	}
	if (animals::birds::KeepsItsClip(type))
	{
		return animal.animation;
	}
	if (animals::grazers::IsGrazer(type))
	{
		return GrazerClipFor(animal, state);
	}
	if (const auto clips = animals::hunters::ClipsOf(type))
	{
		return HunterClipFor(animal, state, *clips);
	}
	if (animals::birds::IsLandBird(type))
	{
		return animals::birds::FlyingClip(type, RandomWhole);
	}
	switch (type)
	{
	case AnimalInfo::SpellDove:
		return AnimId::SpellDoveFlap;
	case AnimalInfo::SpellBat:
		return AnimId::BatFlap;
	case AnimalInfo::SpellWolf:
		switch (state)
		{
		case AnimalState::DecideWhatToDo:
			return AnimId::AWolfStand;
		case AnimalState::Pounce:
			return AnimId::AWolfPounce;
		case AnimalState::StartToEat:
			return AnimId::AWolfGotoEat;
		case AnimalState::Eat:
			return AnimId::AWolfEat;
		default:
			return AnimId::AWolfRun;
		}
	default:
		return InfoOf(type).defaultAnim;
	}
}

/// A state the animal takes with the clip of that state, with no exit of its earlier state: a new clip starts from its
/// beginning
inline void EnterTopState(Animal& animal, AnimalState state)
{
	animal.state = state;
	animal.turnsInState = 0;
	const auto clip = ClipFor(animal, state);
	if (animal.animation != clip)
	{
		animal.animation = clip;
		animal.clipPlace = 0;
	}
}

/// A state the animal takes with the clip of that state, after the exit of the state that it was to end up in
inline void SetTopState(Animal& animal, AnimalState state)
{
	LeaveFinalState(animal);
	EnterTopState(animal, state);
}

/// A state the animal takes keeping its clip, with no exit of its earlier state
inline void SetState(Animal& animal, AnimalState state)
{
	animal.state = state;
	animal.turnsInState = 0;
}

inline const L3DAnim* ClipOf(AnimId clip)
{
	const auto& animations = Locator::resources::value().GetAnimations();
	const auto id = resources::HashIdentifier(static_cast<uint32_t>(clip));
	return animations.Contains(id) ? &*animations.Handle(id) : nullptr;
}

/// A clip's play time in milliseconds, 0 for none
inline uint32_t PlayTimeOf(AnimId clip)
{
	const auto* anim = ClipOf(clip);
	return anim != nullptr ? anim->GetPlayTime() : 0;
}

/// How far a clip carries its animal each play, in the model's units
inline float StrideOf(AnimId clip)
{
	const auto* anim = ClipOf(clip);
	return anim != nullptr ? anim->GetStride() : 0.0f;
}

/// An object's radius across the land: its model's widest half, across or along, times its scale
inline float RadiusOf(entt::entity entity)
{
	const auto& registry = EntityRegistry();
	const auto* mesh = registry.TryGet<const Mesh>(entity);
	const auto* transform = registry.TryGet<const Transform>(entity);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (mesh == nullptr || transform == nullptr || !meshes.Contains(mesh->id))
	{
		return 0.0f;
	}
	const auto half = meshes.Handle(mesh->id)->GetBoundingBox().Size() * 0.5f;
	return std::max(half.x, half.z) * transform->scale.x;
}

/// Where the animal is in the world, from its move and height, facing the given way. An animal that turns comes out of
/// its map cell and goes in again, at the front of the cell's list, unless its walk did that already.
inline void SyncWorldFacing(Animal& animal, float heading, bool walkReinserted)
{
	const auto xz = Metres(animal.move.position);
	animal.position = {xz.x, Ground(xz) + animal.height, xz.y};
	const bool turned = heading != animal.heading;
	animal.heading = heading;
	if (Locator::entitiesMap::has_value())
	{
		const auto entity = EntityRegistry().ToEntity(animal);
		if (turned && !walkReinserted)
		{
			Locator::entitiesMap::value().Reinsert(entity);
		}
		// It goes into the map cell that it moved into at once
		Locator::entitiesMap::value().Moved(entity);
	}
}

/// Where the animal is in the world and the way it faces, from its move and height
inline void SyncWorld(Animal& animal)
{
	SyncWorldFacing(animal, gutils::ConvertGameAngleTo3D(animal.move.angle), false);
}

/// Whether a map position is somewhere an animal of a collision mask can't stand: off the map or on no land, or in the
/// sea or on dry land as its mask says. (The game also marks the trees and fields in a cell and the map's edge, but
/// never a wall. The mask of each kind of animal takes only the sea or nothing.)
inline bool CellCollides(glm::ivec2 point, uint32_t mask)
{
	const map_coords::MapCoords place {.x = point.x, .z = point.y};
	if (!map_coords::InBounds(place) || !Locator::terrainSystem::has_value())
	{
		return true;
	}
	const auto* cell =
	    Locator::terrainSystem::value().FindCell(glm::u16vec2(map_coords::CellOf(point.x), map_coords::CellOf(point.y)));
	if (cell == nullptr)
	{
		return true;
	}
	const auto here = cell->properties.hasWater != 0 ? CollideType::Water : CollideType::Land;
	return (static_cast<uint32_t>(here) & mask) != 0;
}

/// The same for a point in metres, at its map position
inline bool CellCollides(glm::vec2 point, uint32_t mask)
{
	return CellCollides(Fixed(point), mask);
}

/// The nearest town strictly nearer a point (metres) than the reach, none for none. The search takes the towns of each
/// player in turn and the neutral towns last. The first town that it finds wins a tie.
inline entt::entity NearestTown(glm::vec2 point, float reach)
{
	std::vector<script_find::Candidate> ordered;
	for (const auto town : player_towns::AllInOrder(EntityRegistry()))
	{
		if (const auto* transform = EntityRegistry().TryGet<const Transform>(town))
		{
			ordered.push_back({.entity = town, .at = map_coords::FromMetres({transform->position.x, transform->position.z})});
		}
	}
	return script_find::FindNearestTown(map_coords::FromMetres(point), reach, ordered);
}

} // namespace openblack::ecs::systems::animal_detail
