/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "DolphinSystem.h"

#include <cstdint>

#include <limits>
#include <optional>
#include <vector>

#include <glm/vec2.hpp>

#include "3D/L3DAnim.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/PackNumbers.h"
#include "Animals/AnimalAnimation.h"
#include "Animals/DolphinMoves.h"
#include "Animals/ScriptDolphin.h"
#include "Common/GameRandom.h"
#include "Common/X87Angle.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/ScriptDolphin.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/WaterCannonSystemInterface.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace moves = openblack::animals::dolphin_moves;
namespace trip = openblack::animals::script_dolphin;

namespace
{
/// The milliseconds of a turn
constexpr uint32_t k_TurnMilliseconds = 100;
/// The scripts can change the wait and the speed of all dolphins, but the scripts of Creature Isle never do
constexpr float k_WaitScale = 1.0f;
constexpr float k_SpeedScale = 1.0f;

glm::ivec2 XZ(const map_coords::MapCoords& coords)
{
	return {coords.x, coords.z};
}

/// The point in metres of a map position, on the land
glm::vec3 OnLand(const map_coords::MapCoords& coords)
{
	const glm::vec2 xz(map_coords::ToMetres(coords.x), map_coords::ToMetres(coords.z));
	const float height = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
	return {xz.x, height, xz.y};
}

/// The dolphin starts a move to the place. It does nothing when its last destination is off the map.
void MoveTo(ScriptDolphin& dolphin, const map_coords::MapCoords& place, moves::Move move)
{
	if (!map_coords::InBounds(dolphin.destination))
	{
		return;
	}
	dolphin.destination = place;
	dolphin.angle = trip::Facing(XZ(dolphin.position), XZ(place), move);
	dolphin.move = moves::ChangeMove(dolphin.move, move, moves::k_Moves).state;
}

/// At the end of a trip the dolphin waits. Each turn it counts one more turn and rolls a new wait. When the count gets
/// to the wait, the dolphin rolls a speed and a move, and it starts back to the other place.
void WaitThenGo(ScriptDolphin& dolphin, const map_coords::MapCoords& next)
{
	auto& random = Locator::gameRandom::value();
	++dolphin.waited;
	if (dolphin.waited < trip::WaitTurns(random.GameFloatRand(1.0f), k_WaitScale))
	{
		return;
	}
	dolphin.waited = 0;
	dolphin.speed = trip::TripSpeed(random.GameFloatRand(1.0f), k_SpeedScale);
	MoveTo(dolphin, next, trip::PickMove(random.GameRand(trip::MoveWeightSum())));
}

void PlaceTransform(const ScriptDolphin& dolphin, Transform& transform)
{
	transform.position = OnLand(dolphin.position);
	transform.rotation = x87::GameTurnMatrix(0.0f, trip::DrawnAngle(dolphin.angle), 0.0f);
}

/// The scripts ask for the last thing that was hit. A shot of a water cannon that is near a dolphin hits it, and the shot
/// flies on.
void RecordShotThatHits(entt::entity dolphin, const Transform& transform)
{
	if (!Locator::waterCannonSystem::has_value() || !Locator::dynamicsSystem::has_value())
	{
		return;
	}
	const auto shot = Locator::waterCannonSystem::value().ShotThatHits(transform.position);
	if (shot != entt::null)
	{
		Locator::dynamicsSystem::value().RecordHit(dolphin, shot);
	}
}
} // namespace

void DolphinSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Each<ScriptDolphin, Transform>([](entt::entity entity, ScriptDolphin& dolphin, Transform& transform) {
		dolphin.turnStart = dolphin.position;
		const auto turn = moves::StepTurn(dolphin.move, k_TurnMilliseconds, false, moves::k_Moves);
		dolphin.move = turn.state;
		// A move that travels takes the dolphin to its destination, and there it rests with its head bob
		if (turn.moveRuns && trip::Travels(dolphin.move.move))
		{
			const auto step = trip::StepTowards(XZ(dolphin.position), XZ(dolphin.destination), dolphin.speed);
			dolphin.position.x = step.position.x;
			dolphin.position.z = step.position.y;
			if (step.arrived)
			{
				dolphin.move = moves::ChangeMove(dolphin.move, moves::Move::HeadBob, moves::k_Moves).state;
			}
		}
		// On a trip, it waits at each end and then goes to the other end
		if (dolphin.onTrip)
		{
			if (trip::Arrived(XZ(dolphin.position), XZ(dolphin.to), dolphin.speed))
			{
				WaitThenGo(dolphin, dolphin.from);
			}
			else if (trip::Arrived(XZ(dolphin.position), XZ(dolphin.from), dolphin.speed))
			{
				WaitThenGo(dolphin, dolphin.to);
			}
		}
		PlaceTransform(dolphin, transform);
		RecordShotThatHits(entity, transform);
	});
}

bool DolphinSystem::StartTrip(entt::entity entity, const map_coords::MapCoords& from, const map_coords::MapCoords& to)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity))
	{
		return false;
	}
	auto* dolphin = registry.TryGet<ScriptDolphin>(entity);
	if (dolphin == nullptr)
	{
		return false;
	}
	// The count of the wait and the speed stay as they are
	dolphin->onTrip = true;
	dolphin->from = from;
	dolphin->to = to;
	MoveTo(*dolphin, from, trip::PickMove(Locator::gameRandom::value().GameRand(trip::MoveWeightSum())));
	if (auto* transform = registry.TryGet<Transform>(entity); transform != nullptr)
	{
		PlaceTransform(*dolphin, *transform);
	}
	return true;
}

bool DolphinSystem::SwimTo(entt::entity entity, const map_coords::MapCoords& place)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* dolphin = registry.Valid(entity) ? registry.TryGet<ScriptDolphin>(entity) : nullptr;
	if (dolphin == nullptr)
	{
		return false;
	}
	MoveTo(*dolphin, place, moves::Move::Swim);
	if (auto* transform = registry.TryGet<Transform>(entity); transform != nullptr)
	{
		PlaceTransform(*dolphin, *transform);
	}
	return true;
}

void DolphinSystem::Update(std::chrono::duration<float, std::milli> gameTime, float turnFraction)
{
	if (!Locator::resources::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	bool any = false;
	registry.Each<const ScriptDolphin>([&any](const ScriptDolphin& /*dolphin*/) { any = true; });
	if (!any)
	{
		return;
	}
	auto& resources = Locator::resources::value();
	const auto& animations = resources.GetAnimations();
	auto& meshes = resources.GetMeshes();
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	const auto& numbers = pack_numbers::PackNumbersOf(edition);
	const auto frameMilliseconds = static_cast<uint32_t>(gameTime.count());
	registry.Each<ScriptDolphin, const Transform, const Mesh, AnimalPose>(
	    [&](ScriptDolphin& dolphin, const Transform& transform, const Mesh& mesh, AnimalPose& pose) {
		    // Drawn between its places of the last two turns, on the land
		    const auto start = OnLand(dolphin.turnStart);
		    const auto end = OnLand(dolphin.position);
		    dolphin.drawn =
		        ScriptDolphin::DrawnPlace {.position = start + ((end - start) * turnFraction), .rotation = transform.rotation};

		    // The clip of the move. A new clip starts at its start.
		    const auto& clips = moves::k_Moves.at(static_cast<size_t>(dolphin.move.move));
		    const auto gameClip = pack_numbers::GameAnimation(numbers, clips.move);
		    if (gameClip != dolphin.drawnClip)
		    {
			    dolphin.drawnClip = gameClip;
			    dolphin.clipPlace = 0;
			    dolphin.clipCarry = 0.0f;
		    }
		    const auto clipId = resources::HashIdentifier(static_cast<uint32_t>(gameClip));
		    if (gameClip < 0 || !animations.Contains(clipId) || !meshes.Contains(mesh.id))
		    {
			    pose.bones.clear();
			    return;
		    }
		    const auto clip = animations.Handle(clipId);
		    const animals::ClipTiming timing {.playTime = clip->GetPlayTime(),
		                                      .frameCount = clip->GetFrames().size(),
		                                      .looping = clip->IsLooping(),
		                                      .playedByTime = !trip::PlaysBySpeed(dolphin.move.move),
		                                      .stride = clip->GetStride()};
		    // The clips of the moves that travel play by the ground that the speed of the dolphin covers
		    const auto played = animals::FramePlay(timing, true, static_cast<uint16_t>(dolphin.speed), frameMilliseconds,
		                                           transform.scale.x, dolphin.clipCarry);
		    dolphin.clipCarry = played.carry;
		    dolphin.clipPlace = animals::AdvanceClip(timing, dolphin.clipPlace, played.played);

		    const auto model = meshes.Handle(mesh.id);
		    const auto& frames = clip->GetFrames();
		    const auto& parents = model->GetBoneParents();
		    const auto span = animals::SpanAt(timing, dolphin.clipPlace);
		    if (!model->IsBoned() || frames.empty() || frames[span.from].bones.size() < parents.size() ||
		        frames[span.to].bones.size() < parents.size())
		    {
			    pose.bones.clear();
			    return;
		    }
		    pose.bones.resize(parents.size());
		    animals::PoseBetween(frames[span.from].bones, frames[span.to].bones, span.t, parents, pose.bones);
	    });
	registry.SetDirty();
}
