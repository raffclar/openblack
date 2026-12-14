/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "VortexSystem.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <glm/gtc/constants.hpp>
#include <glm/vec2.hpp>
#include <spdlog/spdlog.h>

#include "3D/AllMeshes.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/X87Angle.h"
#include "ECS/Archetypes/VillagerArchetype.h"
#include "ECS/Archetypes/VortexArchetype.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/Indestructible.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/Vortex.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/LandFollowers.h"
#include "ECS/Map.h"
#include "ECS/PlacedTurn.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFind.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/FixedOutlineSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerDisciples.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/RewardSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TornadoSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/VortexCrossingLines.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "LHScriptX/Script.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/VortexCrossingRules.h"
#include "Magic/VortexPullRules.h"
#include "Magic/VortexRules.h"
#include "MainThreadWork.h"
#include "Particles/DrawnEffectSteps.h"
#include "Particles/ParticleEffect.h"
#include "Particles/ParticleSpellLink.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using openblack::ecs::components::CarriedByTornado;
using openblack::ecs::components::Creature;
using openblack::ecs::components::DrawnIntoVortex;
using openblack::ecs::components::InPhysics;
using openblack::ecs::components::Transform;
using openblack::ecs::components::Vortex;

namespace
{
/// A vortex steps the effect drawing things in once a game turn
constexpr float k_TurnSeconds = std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
/// The crossing file, in the player's saved games
constexpr std::string_view k_CrossingFile = "vortex.txt";

/// The map's cells run 0 to 511 along each side
bool OnMap(glm::ivec2 cell)
{
	return cell.x >= 0 && cell.y >= 0 && cell.x < LandIslandInterface::k_MapCellsPerSide &&
	       cell.y < LandIslandInterface::k_MapCellsPerSide;
}

/// Where a vortex's time in its state is read: in the game turn or in a frame
enum class ReadIn
{
	Turn,
	Frame,
};

/// Seconds since a vortex's state began, now
float SecondsInState(const Vortex& vortex, ReadIn readIn)
{
	const auto& time = Locator::time::value();
	const auto turn = time.GetTurn();
	const auto turns = turn >= vortex.stateStartTurn ? turn - vortex.stateStartTurn : 0;
	const auto fraction = vortex::TurnFractionFor(time.GetTurnFraction(), readIn == ReadIn::Turn);
	return vortex::ElapsedSeconds(turns, fraction, static_cast<uint32_t>(TimeSystemInterface::k_TurnDuration.count()));
}

const GVortexInfo* InfoOf(VortexType type)
{
	const auto& tables = Locator::infoConstants::value().vortex;
	const auto row = static_cast<size_t>(type);
	return row < tables.size() ? &tables.at(row) : nullptr;
}

/// The vortex's swirl and its effect over the land are stepped by the vortex itself; no miracle hears from them
class NoMiracle final: public particles::SpellSink
{
public:
	bool SpellEvent(const particles::SpellEventInfo& /*event*/) override { return false; }
	[[nodiscard]] int PowerUpLevel() const override { return -1; }
};
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): the effects take a sink that is not const
NoMiracle g_NoMiracle;
} // namespace

entt::entity VortexSystem::Create(glm::vec3 position, VortexType type, float altitude)
{
	const auto* info = InfoOf(type);
	if (info == nullptr)
	{
		return entt::null;
	}
	const auto ground = Locator::terrainSystem::value().GetHeightAt({position.x, position.z});
	const glm::vec3 centre {position.x, ground + altitude, position.z};
	const auto entity = archetypes::VortexArchetype::Create(centre, type, info->initialState, Locator::time::value().GetTurn());
	auto& vortex = Locator::entitiesRegistry::value().Get<Vortex>(entity);
	vortex.altitude = altitude;
	// Until a script says otherwise, the animals that come out gather at the vortex itself
	vortex.arrival.gatheringPlace = centre;
	StartEffects(entity, vortex);
	if (type == VortexType::In)
	{
		StartCrossingFile(entity);
	}
	else if (type == VortexType::Out)
	{
		ReadCrossingFile(vortex);
	}
	return entity;
}

void VortexSystem::StartEffects(entt::entity entity, Vortex& vortex)
{
	if (!Locator::effectRequestSystem::has_value())
	{
		return;
	}
	const auto* info = InfoOf(vortex.type);
	auto& effects = Locator::effectRequestSystem::value();
	// The swirl starts on the ground under the middle, the others at the middle itself
	const auto ground = Locator::terrainSystem::value().GetHeightAt({vortex.centre.x, vortex.centre.z});
	const glm::vec3 onGround {vortex.centre.x, ground, vortex.centre.z};
	// The vortex steps the effect that draws things in itself, each turn just after it has handed it what it takes. A
	// loaded vortex keeps the effect of the save, with the things that it carries. Its random numbers are the shared
	// ones, because the turns step it. It takes its number from the simulation, the same on every computer.
	if (vortex.objectMoverEffect == k_NoEffectHandle && info->particleTypeObjectMover != ParticleType::None)
	{
		vortex.objectMoverEffect = effects.Start({
		    .type = info->particleTypeObjectMover,
		    .position = vortex.centre,
		    .synced = true,
		    .direction = glm::vec3(0.0f),
		    .sink = &g_NoMiracle,
		    .drawnBy = particles::draw::ObjectEffect(entity),
		});
		if (!effects.IsRunning(vortex.objectMoverEffect))
		{
			vortex.objectMoverEffect = k_NoEffectHandle;
		}
	}
	// The frames step the swirl and the effect over the land. Their random numbers are only this computer's, so that the
	// frames of each computer do not change the world. A save does not keep them: the vortex starts them again after a
	// load.
	const auto startHere = [&effects](ParticleType type, glm::vec3 origin, bool ownerSteps,
	                                  std::optional<particles::draw::DrawPath> path, particles::draw::DrawnBy by = {}) {
		if (type == ParticleType::None)
		{
			return k_NoEffectHandle;
		}
		auto request =
		    EffectRequest {.type = type, .position = origin, .synced = false, .drawPath = path, .saved = false, .drawnBy = by};
		if (ownerSteps)
		{
			request.direction = glm::vec3(0.0f);
			request.sink = &g_NoMiracle;
		}
		return effects.StartHere(request);
	};
	// The swirl is drawn before the land, which covers it but where the vortex opens its hole
	vortex.beforeLandEffect = startHere(info->particleTypePreLandscape, onGround, true, particles::draw::DrawPath::BeforeLand);
	// The vortex draws three effects at its place in the land's draw list: the effect that draws things in itself, the
	// effect over the land, then the glow of its light map
	auto afterMover = particles::draw::ObjectEffect(entity);
	afterMover.slot = 1;
	vortex.afterLandEffect = startHere(info->particleTypePostLandscape, vortex.centre, true, std::nullopt, afterMover);
	auto glow = particles::draw::ObjectEffect(entity);
	glow.slot = 2;
	vortex.lightMapEffect = startHere(info->particleTypeLightMap, vortex.centre, false, std::nullopt, glow);
}

void VortexSystem::DeleteEffects(const Vortex& vortex)
{
	if (!Locator::effectRequestSystem::has_value())
	{
		return;
	}
	auto& effects = Locator::effectRequestSystem::value();
	for (const auto effect : {vortex.objectMoverEffect, vortex.beforeLandEffect, vortex.afterLandEffect, vortex.lightMapEffect})
	{
		if (effect != k_NoEffectHandle)
		{
			effects.Remove(effect);
		}
	}
}

void VortexSystem::UpdateFrame(std::chrono::milliseconds frameRealTime, std::chrono::milliseconds frameGameTime, bool landDrawn)
{
	_groundMarks.clear();
	// The swirls step at the pace of the screen's refresh
	const auto effectStep = particles::drawn_steps::StepSeconds(_effectPace, frameRealTime, frameGameTime, landDrawn);
	auto& registry = Locator::entitiesRegistry::value();
	auto* effects = Locator::effectRequestSystem::has_value() ? &Locator::effectRequestSystem::value() : nullptr;
	registry.Each<Vortex>([this, effectStep, effects](entt::entity /*entity*/, Vortex& vortex) {
		const auto seconds = SecondsInState(vortex, ReadIn::Frame);
		const auto openness = vortex::Openness(vortex.state, seconds);
		if (openness != 0.0f)
		{
			if (const auto* info = InfoOf(vortex.type); info != nullptr)
			{
				const auto cell = vortex::CentreCell({vortex.centre.x, vortex.centre.z});
				_groundMarks.push_back({
				    .type = vortex.type,
				    .centre = {vortex.centre.x, vortex.centre.z},
				    .block = {cell.x >> 4, cell.y >> 4},
				    .baseScale = info->baseScale,
				    .holeThreshold = vortex::GroundHoleThreshold(openness),
				});
			}
		}
		if (effects == nullptr)
		{
			return;
		}
		// The swirl grows with the openness, stepped by the game time since its last step; it rises towards the ground as
		// the land is levelled
		const particles::ProcessInfo info {.power = openness, .enabled = true};
		if (effectStep.has_value() && openness != 0.0f && vortex.beforeLandEffect != k_NoEffectHandle)
		{
			const auto ground = Locator::terrainSystem::value().GetHeightAt({vortex.centre.x, vortex.centre.z});
			const auto depth = vortex::SwirlDepth(vortex::LevelAmount(vortex.state, seconds));
			effects->Move(vortex.beforeLandEffect, {vortex.centre.x, ground - depth, vortex.centre.z});
			// A swirl that ended keeps its number. The load starts it again with that number, so the numbers of the
			// next effects do not change.
			effects->Step(vortex.beforeLandEffect, info, *effectStep);
		}
	});
}

void VortexSystem::AddDrawSteps(ObjectDrawListSystemInterface& drawList, local_draw_walk::Walk& walk,
                                local_draw_walk::SortedPass& sorted, glm::vec3 camera, std::chrono::milliseconds frameRealTime,
                                std::chrono::milliseconds frameGameTime, bool landDrawn)
{
	// The effects over the land step at the pace of the screen's refresh
	const auto effectStep = particles::drawn_steps::StepSeconds(_drawnEffectPace, frameRealTime, frameGameTime, landDrawn);
	if (!Locator::effectRequestSystem::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> vortices;
	registry.Each<const Vortex>([&vortices](entt::entity entity, const Vortex&) { vortices.push_back(entity); });
	// The draw of a vortex in the walk
	const auto draw = [&drawList, &sorted, camera, effectStep](entt::entity entity, local_draw_walk::Part /*part*/) {
		auto& entities = Locator::entitiesRegistry::value();
		auto& effects = Locator::effectRequestSystem::value();
		const auto* vortex = entities.Valid(entity) ? entities.TryGet<Vortex>(entity) : nullptr;
		if (vortex == nullptr)
		{
			return;
		}
		// The effect over the land and the glow show only in the frames that draw their vortex
		const bool drawn = drawList.Drawn(entities, entity);
		effects.SetShown(vortex->afterLandEffect, drawn);
		effects.SetShown(vortex->lightMapEffect, drawn);
		if (!drawn)
		{
			return;
		}
		// The draw of a vortex does not test the screen, so the vortex stays drawn on the next frames of a still camera
		if (drawList.GetFrame().drawAll)
		{
			drawList.NoteFullFrame(entity, true);
		}
		// The point of the vortex on the land: its map position, the ground there now and its height above the ground
		const map_coords::MapCoords place {map_coords::ToFixed(vortex->centre.x), map_coords::ToFixed(vortex->centre.z),
		                                   vortex->altitude};
		const auto point = map_coords::ToWorld(Locator::terrainSystem::value(), place);
		sorted.Add(local_draw_walk::SortKey(point, camera), [entity, effectStep]() {
			auto& sortedEntities = Locator::entitiesRegistry::value();
			auto& sortedEffects = Locator::effectRequestSystem::value();
			const auto* sortedVortex = sortedEntities.Valid(entity) ? sortedEntities.TryGet<Vortex>(entity) : nullptr;
			if (sortedVortex == nullptr)
			{
				return;
			}
			const auto seconds = SecondsInState(*sortedVortex, ReadIn::Frame);
			const auto openness = vortex::Openness(sortedVortex->state, seconds);
			// The effect over the land grows with the openness, stepped by the game time since its last step. An effect
			// that ended keeps its number, as the swirl does.
			const particles::ProcessInfo info {.power = openness, .enabled = true};
			if (effectStep.has_value() && openness != 0.0f && sortedVortex->afterLandEffect != k_NoEffectHandle)
			{
				sortedEffects.Step(sortedVortex->afterLandEffect, info, *effectStep);
			}
			// The glow on the ground is as bright as the vortex's state has it
			if (sortedVortex->lightMapEffect != k_NoEffectHandle)
			{
				const auto glow = vortex::GlowBrightness(sortedVortex->state, seconds);
				sortedEffects.SetAlpha(sortedVortex->lightMapEffect, static_cast<float>(static_cast<int>(glow * 255.0f)));
			}
		});
	};
	// A vortex that is not on the land's list, for example far from the camera, is not drawn. Thus its effect over the
	// land and its glow do not show, and do not stay in the picture with their last step.
	const auto leftOut = [](std::span<const entt::entity> things) {
		auto& entities = Locator::entitiesRegistry::value();
		for (const auto entity : things)
		{
			if (const auto* vortex = entities.Valid(entity) ? entities.TryGet<const Vortex>(entity) : nullptr)
			{
				Locator::effectRequestSystem::value().SetShown(vortex->afterLandEffect, false);
				Locator::effectRequestSystem::value().SetShown(vortex->lightMapEffect, false);
			}
		}
	};
	walk.Add(local_draw_walk::Slot::AfterModel, std::move(vortices), draw, leftOut);
}

bool VortexSystem::StartFadeOut(entt::entity vortex)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(vortex))
	{
		return false;
	}
	auto* component = registry.TryGet<Vortex>(vortex);
	if (component == nullptr)
	{
		return false;
	}
	component->state = VortexStateType::FadeOut;
	component->stateStartTurn = Locator::time::value().GetTurn();
	return true;
}

bool VortexSystem::SetArrival(entt::entity vortex, const Vortex::Arrival& arrival)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(vortex))
	{
		return false;
	}
	auto* component = registry.TryGet<Vortex>(vortex);
	if (component == nullptr)
	{
		return false;
	}
	if (component->type == VortexType::Out)
	{
		component->arrival = arrival;
	}
	return true;
}

float VortexSystem::GetOpenness(entt::entity vortex) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(vortex))
	{
		return 0.0f;
	}
	const auto* component = registry.TryGet<Vortex>(vortex);
	if (component == nullptr)
	{
		return 0.0f;
	}
	return vortex::Openness(component->state, static_cast<float>(SecondsInState(*component, ReadIn::Frame)));
}

void VortexSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	bool levelled = false;
	std::vector<ecs::land_followers::Follower> followers;
	auto* effects = Locator::effectRequestSystem::has_value() ? &Locator::effectRequestSystem::value() : nullptr;
	registry.Each<Vortex>([&gone, &levelled, &followers, effects](entt::entity entity, Vortex& vortex) {
		// What is in it is dealt with first, as it stood before this turn's step of its fade
		if (vortex.type == VortexType::In && vortex.state == VortexStateType::Active)
		{
			Pull(entity, vortex);
		}
		else if (vortex.type == VortexType::Out)
		{
			ThrowOut(entity, vortex);
		}
		// Then its effect drawing things in steps, taking what it was just handed
		if (effects != nullptr && vortex.objectMoverEffect != k_NoEffectHandle &&
		    !effects->Step(vortex.objectMoverEffect, {.power = 1.0f, .enabled = true}, k_TurnSeconds))
		{
			vortex.objectMoverEffect = k_NoEffectHandle;
		}
		const auto seconds = SecondsInState(vortex, ReadIn::Turn);
		switch (vortex::Advance(vortex.state, seconds))
		{
		case vortex::Step::Open:
			vortex.state = VortexStateType::Active;
			break;
		case vortex::Step::Remove:
			vortex.state = VortexStateType::Inactive;
			gone.push_back(entity);
			return;
		case vortex::Step::Stay:
			break;
		}
		if (!vortex::LevelsGround(vortex.type))
		{
			return;
		}
		// The levelling only ever goes further
		const auto amount = vortex::LevelAmount(vortex.state, seconds);
		if (vortex.levelApplied < amount)
		{
			vortex.levelApplied = amount;
			// The living about it keep their height above the land as it is levelled under them
			const auto reach = static_cast<float>(vortex::k_LevelHalfSide + 1) * LandIslandInterface::k_CellSize;
			const glm::vec2 centre {vortex.centre.x, vortex.centre.z};
			// The static things about it don't move with the land, but keep the height above it they were put down at
			ecs::land_followers::KeepPlacedHeights(Locator::entitiesRegistry::value(), Locator::terrainSystem::value(),
			                                       centre - reach, centre + reach);
			for (const auto& follower : ecs::land_followers::Capture(
			         Locator::entitiesRegistry::value(), Locator::terrainSystem::value(), centre - reach, centre + reach))
			{
				// One about two vortices goes with the land under it once
				if (std::ranges::none_of(followers, [&follower](const auto& kept) { return kept.entity == follower.entity; }))
				{
					followers.push_back(follower);
				}
			}
			LevelGround(vortex, amount);
			levelled = true;
		}
	});
	for (const auto entity : gone)
	{
		DeleteEffects(registry.Get<Vortex>(entity));
		LetGoOfThrown(registry.Get<Vortex>(entity));
		registry.Destroy(entity);
	}
	RemoveTheTaken();
	if (levelled)
	{
		// The new heights are in the land at once. Only their draw goes to the main thread.
		PostToMainThread(MainThreadApi::Graphics, [] { Locator::terrainSystem::value().CommitAltitudeChanges(); });
		ecs::land_followers::Follow(registry, Locator::terrainSystem::value(), followers);
	}
}

void VortexSystem::Pull(entt::entity entity, const Vortex& vortex)
{
	if (!Locator::entitiesMap::has_value())
	{
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& map = Locator::entitiesMap::value();
	const auto* dynamics = Locator::dynamicsSystem::has_value() ? &Locator::dynamicsSystem::value() : nullptr;
	const auto centre = map_coords::FromMetres({vortex.centre.x, vortex.centre.z});
	const auto reach = vortex::PullReach(Locator::time::value().GetTurn(), vortex::k_PullRadius);
	for (const auto cell : vortex::CellsSearched(centre, reach))
	{
		// A copy: taking a pile may change the cell
		const auto things = map.GetAllInCell(cell);
		for (const auto thing : things)
		{
			const auto* transform = registry.Valid(thing) ? registry.TryGet<const Transform>(thing) : nullptr;
			// Only what stands in this cell; a thing over a cell's edge is met in its own
			if (transform == nullptr || map_coords::CellOf(transform->position) != cell)
			{
				continue;
			}
			// The creature is never drawn in: near the middle it sparkles away, if it may be taken
			if (const auto* creature = registry.TryGet<const Creature>(thing); creature != nullptr)
			{
				PullCreature(thing, *creature, transform->position, centre);
				continue;
			}
			// Whatever could be thrown is drawn in; buildings, features and the like stay
			if (dynamics != nullptr && dynamics->CanBecomePhysicsObject(thing))
			{
				HandOver(entity, vortex, thing);
			}
			else if (registry.AllOf<components::Pot>(thing))
			{
				TakeFromPile(entity, vortex, thing);
			}
		}
	}
}

void VortexSystem::HandOver(entt::entity vortexEntity, const Vortex& vortex, entt::entity thing,
                            const std::optional<DrawnIntoVortex::Flight>& flight)
{
	if (vortex.objectMoverEffect == k_NoEffectHandle || !Locator::effectRequestSystem::has_value())
	{
		return;
	}
	Locator::entitiesRegistry::value().AssignOrReplace<DrawnIntoVortex>(
	    thing, DrawnIntoVortex {.vortex = vortexEntity, .flight = flight});
	Locator::effectRequestSystem::value().AddTarget(vortex.objectMoverEffect, thing);
}

void VortexSystem::TakeFromPile(entt::entity vortexEntity, const Vortex& vortex, entt::entity pile)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& pot = registry.Get<const components::Pot>(pile);
	const auto& pots = Locator::infoConstants::value().pot;
	const auto row = static_cast<size_t>(pot.type);
	if (row >= pots.size() || (pots.at(row).potType != PotType::PileFood && pots.at(row).potType != PotType::PileWood) ||
	    !Locator::tornadoSystem::has_value())
	{
		return;
	}
	// A pot of up to so much, drawn at a share of its size
	const auto taken = Locator::tornadoSystem::value().TakeFromPile(pile, vortex::crossing::k_PileTake, 1.0f);
	if (taken == entt::null)
	{
		return;
	}
	const float random = Locator::gameRandom::has_value()
	                         ? Locator::gameRandom::value().GameFloatRand(vortex::crossing::k_PileShareRandom)
	                         : 0.0f;
	// A pot that changes its size goes out of the map's cells at its old size and into them again at its new size
	const auto share = vortex::crossing::PileShare(random);
	if (const auto before = registry.Get<const Transform>(taken).scale.x; before * share != before)
	{
		ecs::thing_map_place::ReinsertWith(taken,
		                                   [&registry, taken, share]() { registry.Get<Transform>(taken).scale *= share; });
	}
	HandOver(vortexEntity, vortex, taken);
}

std::optional<VortexSystemInterface::Taken> VortexSystem::EnterVortex(const std::shared_ptr<particles::CarriedObject>& carried)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (carried == nullptr || !registry.Valid(carried->object))
	{
		return std::nullopt;
	}
	const auto thing = carried->object;
	// The vortex it was handed by stays named on it while it is carried, as the thrower of a throw back out
	const auto* drawn = registry.TryGet<const DrawnIntoVortex>(thing);
	const entt::entity vortexEntity = drawn != nullptr ? drawn->vortex : entt::null;
	const auto flight = drawn != nullptr ? drawn->flight : std::nullopt;
	const auto* transform = registry.TryGet<const Transform>(thing);
	if (transform == nullptr || registry.AnyOf<CarriedByTornado>(thing))
	{
		registry.Remove<DrawnIntoVortex>(thing);
		return std::nullopt;
	}
	// A thing taken as it flew leaves the physics first, without going back onto the land; one that has stopped flying
	// since is not taken
	if (flight.has_value())
	{
		if (!registry.AllOf<InPhysics>(thing) || !Locator::dynamicsSystem::has_value())
		{
			registry.Remove<DrawnIntoVortex>(thing);
			return std::nullopt;
		}
		Locator::dynamicsSystem::value().RemoveObject(thing, false, false);
	}
	// It leaves the land as a thing starting to move does, without a body of its own: refused when it is moving already
	// or a script holds it where it is
	if (Locator::dynamicsSystem::has_value() &&
	    !Locator::dynamicsSystem::value().InitialisePhysics(thing, {.add = false}).started)
	{
		registry.Remove<DrawnIntoVortex>(thing);
		return std::nullopt;
	}
	// It starts where it stood, still, or where its body was as it flew, at the velocity it flew with
	Taken taken {.position = transform->position,
	             .rotation = transform->rotation,
	             .velocity = glm::vec3(0.0f),
	             .indestructible = registry.AllOf<components::Indestructible>(thing)};
	if (flight.has_value())
	{
		taken.position = flight->position;
		taken.rotation = flight->rotation;
		taken.velocity = flight->velocity;
	}
	registry.Assign<CarriedByTornado>(thing, carried);
	const auto* vortex = registry.Valid(vortexEntity) ? registry.TryGet<const Vortex>(vortexEntity) : nullptr;
	if (taken.indestructible || vortex == nullptr)
	{
		return taken;
	}
	// It leaves the land for good: a villager its town, an animal its flock; then it is written down for the next land
	if (registry.AllOf<components::Villager>(thing) && Locator::townSystem::has_value())
	{
		Locator::townSystem::value().RemoveVillager(thing);
	}
	if (Locator::animalSystem::has_value())
	{
		Locator::animalSystem::value().LeaveFlock(thing);
	}
	if (vortexEntity == _crossing.Owner())
	{
		WriteCrossing(*vortex, thing);
	}
	return taken;
}

void VortexSystem::StruckBy(entt::entity vortexEntity, entt::entity hitter, const DrawnIntoVortex::Flight& flight)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* vortex = registry.Valid(vortexEntity) ? registry.TryGet<const Vortex>(vortexEntity) : nullptr;
	if (vortex == nullptr || hitter == entt::null || !registry.Valid(hitter))
	{
		return;
	}
	// It takes what it would draw in from the land: a creature only as it would take one, anything else that can fly
	const auto* creature = registry.TryGet<const Creature>(hitter);
	const bool mayBeTaken = creature != nullptr ? CreatureMayBeTaken(hitter, *creature)
	                                            : Locator::dynamicsSystem::has_value() &&
	                                                  Locator::dynamicsSystem::value().CanBecomePhysicsObject(hitter);
	if (!vortex::TakesWhatStrikesIt(vortex->type, vortex->state, registry.AllOf<InPhysics>(hitter), mayBeTaken))
	{
		return;
	}
	if (creature != nullptr)
	{
		if (const auto* transform = registry.TryGet<const Transform>(hitter))
		{
			PullCreature(hitter, *creature, transform->position, map_coords::FromMetres({vortex->centre.x, vortex->centre.z}));
		}
		return;
	}
	HandOver(vortexEntity, *vortex, hitter, flight);
}

void VortexSystem::ThrowOutOfVortex(entt::entity object, float angle, float scale)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		return;
	}
	// Back onto the land where its particle left it, then thrown. It takes the angles of its turn in the vortex and gets
	// its turn again from them. A living thing keeps no angles, and stands upright with the angle about y.
	if (const auto* carried = registry.TryGet<const CarriedByTornado>(object);
	    carried != nullptr && carried->carried != nullptr)
	{
		const auto taken =
		    ecs::placed_turn::TurnFromBody(carried->carried->rotation, ecs::placed_turn::CanLean(registry, object));
		auto& transform = registry.Get<Transform>(object);
		transform.position = carried->carried->position;
		transform.rotation = taken.turn;
		if (!registry.AnyOf<components::Villager, components::Animal, Creature>(object))
		{
			ecs::placed_turn::KeepAngles(registry, object, taken.angles);
		}
	}
	registry.Remove<CarriedByTornado>(object);
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().EndPhysicsAsObject(object, true, false);
	}
	// The vortex that took it in throws it
	entt::entity thrower = entt::null;
	if (const auto* drawn = registry.TryGet<const DrawnIntoVortex>(object))
	{
		thrower = registry.Valid(drawn->vortex) ? drawn->vortex : entt::null;
		registry.Remove<DrawnIntoVortex>(object);
	}
	Throw(object, angle, scale, thrower);
}

void VortexSystem::Throw(entt::entity object, float angle, float scale, entt::entity thrower)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!Locator::dynamicsSystem::has_value() || !Locator::gameRandom::has_value())
	{
		return;
	}
	// Its model: its own mesh, or a globe's dome
	std::optional<entt::id_type> model;
	if (const auto* mesh = registry.TryGet<const components::Mesh>(object))
	{
		model = mesh->id;
	}
	else if (registry.AllOf<components::OneOffSpellSeed>(object))
	{
		model = components::OneOffSpellSeed::k_MeshId.value();
	}
	float height = 0.0f;
	if (model.has_value() && Locator::resources::has_value() && Locator::resources::value().GetMeshes().Contains(*model))
	{
		// Twice its model's reach above its origin, scaled
		height = Locator::resources::value().GetMeshes().Handle(*model)->GetBoundingBox().maxima.y * 2.0f *
		         registry.Get<const Transform>(object).scale.x;
	}
	auto& random = Locator::gameRandom::value();
	const float out = random.GameFloatRand(vortex::crossing::k_ThrowOutRandom);
	const float up = random.GameFloatRand(vortex::crossing::k_ThrowOutRandom);
	const auto throwOut = vortex::crossing::ThrowOutOf(angle, out, up, scale, height);
	Locator::dynamicsSystem::value().InitialisePhysics(
	    object, {.velocity = throwOut.velocity, .spin = throwOut.spin, .thrower = thrower});
}

void VortexSystem::StartCrossingFile(entt::entity vortex)
{
	_crossing.Close();
	if (!Locator::playerProfileSystem::has_value())
	{
		return;
	}
	const auto folder = Locator::playerProfileSystem::value().SavedGamesFolder();
	if (!folder.has_value())
	{
		return;
	}
	std::error_code error;
	std::filesystem::create_directories(*folder, error);
	if (!_crossing.Start(vortex, *folder / k_CrossingFile))
	{
		if (const auto logger = spdlog::get("game"); logger != nullptr)
		{
			logger->warn("Vortex: could not write the crossing file in {}", folder->string());
		}
		return;
	}
	if (!_vortexGone)
	{
		_vortexGone = Locator::entitiesRegistry::value().OnDestroy<Vortex>().connect<&VortexSystem::OnVortexGone>(*this);
	}
}

void VortexSystem::OnVortexGone(entt::registry& /*registry*/, entt::entity vortex)
{
	_crossing.OwnerGone(vortex);
}

void VortexSystem::WriteCrossing(const Vortex& vortex, entt::entity thing)
{
	// Each thing once
	if (!_crossing.MarkWritten(thing))
	{
		return;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto& land = Locator::terrainSystem::value();
	const auto& info = Locator::infoConstants::value();
	const ecs::vortex_crossing::World world {
	    .turn = Locator::time::value().GetTurn(),
	    .ground = [&land](glm::vec2 xz) { return land.GetHeightAt(xz); },
	    .villagerRow = [](Tribe tribe,
	                      VillagerNumber number) { return static_cast<int32_t>(GVillagerInfo::Find(tribe, number)); },
	    .potResource =
	        [&info](PotInfo type) {
		        const auto row = static_cast<size_t>(type);
		        return row < info.pot.size() ? static_cast<int32_t>(info.pot.at(row).resourceType) : 0;
	        },
	    .life = [](entt::entity object) { return world_objects::LifeOf(object); },
	    .player = [](entt::entity object) { return world_objects::PlayerOf(object); },
	    .magicName =
	        [&info](SpellSeedType seed, int powerUp) {
		        const auto& record = magic::GetMagicInfoFromPowerUpLevel(info, magic::GetSpellSeedInfo(info, seed), powerUp);
		        // The name fills its field up to the first nought, if it has one
		        const auto& name = magic::GetMagicEffectInfo(info, record.magicType).debugString;
		        return std::string(name.begin(), std::ranges::find(name, '\0'));
	        },
	    .filedAsStatic =
	        [](entt::entity object) {
		        const auto* objectInfo = world_objects::InfoOf(object);
		        return objectInfo != nullptr && objectInfo->type == ObjectType::MobileStatic;
	        },
	    .filedAsMobileObject =
	        [](entt::entity object) {
		        const auto* objectInfo = world_objects::InfoOf(object);
		        return objectInfo != nullptr && objectInfo->type == ObjectType::MobileObject;
	        },
	};
	auto place = map_coords::FromMetres({vortex.centre.x, vortex.centre.z});
	place.altitude = vortex.altitude;
	if (const auto line = ecs::vortex_crossing::LineFor(registry, thing, place, world))
	{
		const auto text = vortex::crossing::Text(*line);
		_crossing.Write(text);
		if (std::holds_alternative<vortex::crossing::MobileStaticLine>(*line))
		{
			for (const auto identical : ecs::vortex_crossing::IdenticalStatics(registry, thing, world))
			{
				std::ignore = _crossing.MarkWritten(identical);
			}
		}
		if (std::holds_alternative<vortex::crossing::MobileObjectLine>(*line))
		{
			for (const auto identical : ecs::vortex_crossing::IdenticalMobileObjects(registry, thing, world))
			{
				std::ignore = _crossing.MarkWritten(identical);
			}
		}
	}
}

namespace
{
/// The crossing file in the player's saved games, none without a player
std::optional<std::filesystem::path> CrossingFilePath()
{
	if (!Locator::playerProfileSystem::has_value())
	{
		return std::nullopt;
	}
	const auto folder = Locator::playerProfileSystem::value().SavedGamesFolder();
	return folder.has_value() ? std::optional(*folder / k_CrossingFile) : std::nullopt;
}
} // namespace

void VortexSystem::SaveState(reflection::BinaryWriter& out) const
{
	// The game copies the crossing file into the save while a vortex that leads away writes it or a vortex that leads
	// into the land has read it
	const bool writing = _crossing.IsOpen();
	bool read = false;
	Locator::entitiesRegistry::value().Each<const Vortex>(
	    [&read](const Vortex& vortex) { read = read || vortex.type == VortexType::Out; });
	std::optional<std::vector<uint8_t>> copy;
	if (const auto path = CrossingFilePath(); (writing || read) && path.has_value())
	{
		// The open file keeps what it put on the disk, so the save reads the disk only when the file is not open
		if (const auto contents = _crossing.Contents(*path); contents.has_value())
		{
			copy = std::vector<uint8_t>(contents->begin(), contents->end());
		}
		else
		{
			std::ifstream file(*path, std::ios::binary);
			copy =
			    file.is_open() ? std::optional(std::vector<uint8_t>(std::istreambuf_iterator<char>(file), {})) : std::nullopt;
		}
	}
	reflection::Save(out, writing);
	reflection::Save(out, writing ? _crossing.Owner() : entt::entity {entt::null});
	reflection::Save(out, copy);
}

bool VortexSystem::LoadState(reflection::BinaryReader& in)
{
	bool writing = false;
	auto owner = entt::entity {entt::null};
	std::optional<std::vector<uint8_t>> copy;
	reflection::Load(in, writing);
	reflection::Load(in, owner);
	reflection::Load(in, copy);
	if (in.Failed())
	{
		return false;
	}
	StartAgainAfterLoad();
	const auto path = CrossingFilePath();
	if (!path.has_value())
	{
		return true;
	}
	// The copy takes the place of the crossing file
	if (copy.has_value())
	{
		std::ofstream file(*path, std::ios::binary | std::ios::trunc);
		file.write(reinterpret_cast<const char*>(copy->data()), static_cast<std::streamsize>(copy->size()));
	}
	// The vortex that wrote the file opens it again and writes after its lines. The things it wrote before are not
	// known, so the vortex can write a thing again.
	if (writing && Locator::entitiesRegistry::value().Valid(owner) && _crossing.Resume(owner, *path) && !_vortexGone)
	{
		_vortexGone = Locator::entitiesRegistry::value().OnDestroy<Vortex>().connect<&VortexSystem::OnVortexGone>(*this);
	}
	return true;
}

entt::entity VortexSystem::Restore(const RestoredVortex& saved)
{
	const auto* info = InfoOf(saved.type);
	if (info == nullptr)
	{
		return entt::null;
	}
	const auto ground = Locator::terrainSystem::value().GetHeightAt({saved.position.x, saved.position.z});
	const glm::vec3 centre {saved.position.x, ground + saved.altitude, saved.position.z};
	const auto entity = archetypes::VortexArchetype::Create(centre, saved.type, saved.state, Locator::time::value().GetTurn());
	auto& vortex = Locator::entitiesRegistry::value().Get<Vortex>(entity);
	vortex.altitude = saved.altitude;
	vortex.arrival.gatheringPlace = centre;
	// The land is levelled again from the saved heights at the next turn
	vortex.groundHeights = saved.groundHeights;
	vortex.groundAverage = saved.groundAverage;
	// The effect that draws things in continues from its saved state; the other effects start again, as they do in the
	// game's load
	if (saved.mover && Locator::effectRequestSystem::has_value() && info->particleTypeObjectMover != ParticleType::None)
	{
		auto& effects = Locator::effectRequestSystem::value();
		vortex.objectMoverEffect = effects.Start({
		    .type = info->particleTypeObjectMover,
		    .position = vortex.centre,
		    .synced = true,
		    .direction = glm::vec3(0.0f),
		    .sink = &g_NoMiracle,
		    .restored = saved.mover,
		    .drawnBy = particles::draw::ObjectEffect(entity),
		});
		if (!effects.IsRunning(vortex.objectMoverEffect))
		{
			vortex.objectMoverEffect = k_NoEffectHandle;
		}
	}
	StartEffects(entity, vortex);
	const auto path = CrossingFilePath();
	if (saved.crossing.has_value() && path.has_value())
	{
		// The saved text takes the place of the crossing file, and the vortex writes after it
		_crossing.Close();
		std::error_code error;
		std::filesystem::create_directories(path->parent_path(), error);
		{
			std::ofstream file(*path, std::ios::binary | std::ios::trunc);
			file.write(reinterpret_cast<const char*>(saved.crossing->data()),
			           static_cast<std::streamsize>(saved.crossing->size()));
		}
		if (_crossing.Resume(entity, *path) && !_vortexGone)
		{
			_vortexGone = Locator::entitiesRegistry::value().OnDestroy<Vortex>().connect<&VortexSystem::OnVortexGone>(*this);
		}
	}
	return entity;
}

void VortexSystem::StartAgainAfterLoad()
{
	auto* effects = Locator::effectRequestSystem::has_value() ? &Locator::effectRequestSystem::value() : nullptr;
	bool levelled = false;
	Locator::entitiesRegistry::value().Each<Vortex>([&levelled, effects](entt::entity entity, Vortex& vortex) {
		if (const auto amount = vortex::LevelAfterLoad(vortex.type, vortex.levelApplied, vortex.groundHeights.size()))
		{
			// The things about the vortex came back where they were on the levelled land, so none of them moves
			LevelGround(vortex, *amount);
			levelled = true;
		}
		if (effects == nullptr)
		{
			return;
		}
		// The swirl, the effect over the land and the glow start again from their start, as at the vortex's creation.
		// The new effects make the hum again. A save of an older build kept the effects, which go first.
		const std::array saved {vortex.beforeLandEffect, vortex.afterLandEffect, vortex.lightMapEffect};
		for (auto* effect : {&vortex.beforeLandEffect, &vortex.afterLandEffect, &vortex.lightMapEffect})
		{
			if (*effect != k_NoEffectHandle)
			{
				effects->Remove(*effect);
				*effect = k_NoEffectHandle;
			}
		}
		// The record of the running effects knows the effects of the save
		if (!effects->IsRunning(vortex.objectMoverEffect))
		{
			vortex.objectMoverEffect = k_NoEffectHandle;
		}
		StartEffects(entity, vortex);
		// Each new effect takes the number that the save has for it, the last one made first, so that the numbers of
		// the next effects are as before the load
		const std::array made {&vortex.beforeLandEffect, &vortex.afterLandEffect, &vortex.lightMapEffect};
		for (size_t i = made.size(); i-- > 0;)
		{
			if (*made.at(i) != k_NoEffectHandle && effects->Renumber(*made.at(i), saved.at(i)))
			{
				*made.at(i) = saved.at(i);
			}
		}
	});
	if (levelled)
	{
		// The new heights are in the land at once. Only their draw goes to the main thread.
		PostToMainThread(MainThreadApi::Graphics, [] { Locator::terrainSystem::value().CommitAltitudeChanges(); });
	}
}

void VortexSystem::ReadCrossingFile(Vortex& vortex)
{
	// The file is read from the start; none is as good as an empty one
	auto& progress = vortex.throwingOut;
	progress = {};
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.lastObject = entt::null;
	if (!Locator::playerProfileSystem::has_value())
	{
		return;
	}
	const auto folder = Locator::playerProfileSystem::value().SavedGamesFolder();
	if (!folder.has_value())
	{
		return;
	}
	std::ifstream file(*folder / k_CrossingFile, std::ios::binary);
	for (std::string line; std::getline(file, line);)
	{
		if (!line.empty() && line.back() == '\r')
		{
			line.pop_back();
		}
		progress.lines.push_back(std::move(line));
	}
}

namespace
{
/// Makes again the reward chest of a line of the crossing file, on the land about the place where the vortex throws
/// things out. The place test of a loose object applies, so the chest does not come out on a fixed thing. The chest
/// joins the town of the vortex. Returns the chest, or none when the place test refuses it.
entt::entity MakeCarriedChest(const vortex::crossing::ReadReward& chest, const map_coords::MapCoords& place,
                              glm::vec2 placeMetres, entt::entity vortexTown)
{
	const auto onMap = chest.onMap + map_coords::MapCoords {.x = place.x, .z = place.z};
	if (Locator::fixedOutlineSystem::has_value() && !Locator::fixedOutlineSystem::value().IsOkToCreateAt(onMap))
	{
		if (const auto logger = spdlog::get("game"); logger != nullptr)
		{
			logger->info("Vortex: a fixed thing is at the place of the crossing reward chest, so the chest does not come out");
		}
		return entt::null;
	}
	if (!Locator::rewardSystem::has_value() || !Locator::terrainSystem::has_value())
	{
		return entt::null;
	}
	const glm::vec2 at = placeMetres + chest.offset;
	const glm::vec3 position {at.x, Locator::terrainSystem::value().GetHeightAt(at) + place.altitude, at.y};
	// The old town does not cross, so the chest joins the town of the vortex
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = ecs::vortex_crossing::CarriedChestTown(registry, vortexTown);
	const auto made = Locator::rewardSystem::value().Create(position, chest.type, chest.player, town, false);
	registry.Get<Transform>(made).rotation = x87::GameTurnMatrix(0.0f, chest.yAngle, 0.0f);
	ecs::placed_turn::KeepAngles(registry, made, glm::vec3(0.0f, chest.yAngle, 0.0f));
	return made;
}
} // namespace

void VortexSystem::ThrowOut(entt::entity entity, Vortex& vortex)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& progress = vortex.throwingOut;
	auto& arrival = vortex.arrival;
	// Flocks and a town that have gone are forgotten; with no town it takes the nearest
	if (!registry.Valid(progress.animalFlock) || !registry.AllOf<components::Flock>(progress.animalFlock))
	{
		progress.animalFlock = entt::null;
	}
	if (!registry.Valid(arrival.flock) || !ecs::script_flocks::IsFlock(registry, arrival.flock))
	{
		arrival.flock = entt::null;
	}
	if (!registry.Valid(arrival.town) || !registry.AllOf<components::Town>(arrival.town))
	{
		arrival.town =
		    NearestTownWithin(map_coords::FromMetres({vortex.centre.x, vortex.centre.z}), vortex::crossing::k_ArrivalTownReach);
	}
	// What it threw that has gone leaves its keeping; the villagers it still keeps stay at full life
	std::erase_if(progress.thrown, [&registry](entt::entity thing) { return !registry.Valid(thing); });
	for (const auto thing : progress.thrown)
	{
		if (registry.AllOf<components::Villager>(thing))
		{
			world_objects::SetLife(thing, 1.0f);
		}
	}
	// It doesn't start to fade out until the file is read and all its villagers are out
	const auto turn = Locator::time::value().GetTurn();
	if (vortex::crossing::HoldsFade(progress.reading, progress.villagersOut))
	{
		vortex.stateStartTurn = turn;
	}
	auto& lastObject = registry.Context().mapScriptGlobals.lastObject;
	if (!registry.Valid(lastObject))
	{
		lastObject = entt::null;
	}
	// Every second turn something comes out at a random angle
	if (turn % 2 != 0 || !Locator::gameRandom::has_value())
	{
		return;
	}
	auto& random = Locator::gameRandom::value();
	const float angle = random.GameFloatRand(glm::two_pi<float>());
	auto vortexPlace = map_coords::FromMetres({vortex.centre.x, vortex.centre.z});
	vortexPlace.altitude = vortex.altitude;
	const auto place = vortex::crossing::ThrowOutPlace(vortexPlace, angle);
	const auto placeMetres = map_coords::ToMetres(place);
	if (progress.reading)
	{
		// The file's next line makes its thing again about the place; at its end the reading stops
		if (progress.nextLine >= progress.lines.size())
		{
			progress.reading = false;
			progress.lines.clear();
			return;
		}
		const auto& line = progress.lines.at(progress.nextLine++);
		// The line of a reward chest is openblack's own, and the land scripts do not know it
		if (const auto chest = vortex::crossing::ReadRewardLine(line); chest.has_value())
		{
			if (const auto made = MakeCarriedChest(*chest, place, placeMetres, arrival.town); made != entt::null)
			{
				lastObject = made;
			}
		}
		else
		{
			try
			{
				lhscriptx::Script script(glm::vec3(placeMetres.x, place.altitude, placeMetres.y), place);
				script.Load(line);
			}
			catch (const std::runtime_error& error)
			{
				if (const auto logger = spdlog::get("game"); logger != nullptr)
				{
					logger->warn("Vortex: the crossing line \"{}\" failed: {}", line, error.what());
				}
			}
		}
		// The thing the line made or, when it made none, the last thing made before it that is still there
		const auto thing = lastObject;
		if (!registry.Valid(thing))
		{
			return;
		}
		if (registry.AllOf<components::Villager>(thing))
		{
			++progress.villagersOut;
		}
		JoinAndThrow(entity, vortex, thing, angle);
		return;
	}
	if (progress.villagersOut >= vortex::crossing::k_ArrivalVillagers)
	{
		return;
	}
	// Then new villagers of its town's tribe, every fifth a child
	const auto count = ++progress.villagersOut;
	const auto* tribe = registry.Valid(arrival.town) ? registry.TryGet<const Tribe>(arrival.town) : nullptr;
	const auto tribeNumber = tribe != nullptr ? static_cast<int32_t>(*tribe) : vortex::crossing::k_ArrivalTribeWithoutTown;
	const float housewife = random.GameFloatRand(1.0f);
	const uint32_t job = housewife < vortex::crossing::k_HousewifeShare ? 0 : random.GameRand(vortex::crossing::k_JobRandom);
	const auto row = vortex::crossing::NewVillagerRow(tribeNumber, housewife, job);
	const auto age = vortex::crossing::NewVillagerAge(count, random.GameRand(vortex::crossing::NewVillagerAgeLimit(count)));
	if (row < 0 || std::cmp_greater_equal(row, Locator::infoConstants::value().villager.size()))
	{
		return;
	}
	const glm::vec3 position {placeMetres.x, Locator::terrainSystem::value().GetHeightAt(placeMetres) + place.altitude,
	                          placeMetres.y};
	const auto villager = archetypes::VillagerArchetype::Create(position, position, static_cast<VillagerInfo>(row), age,
	                                                            archetypes::VillagerArchetype::Joins::Nobody);
	if (villager != entt::null)
	{
		// It comes out at the exact map position about the vortex until its throw moves it
		ecs::thing_map_place::Keep(registry, villager, place);
		JoinAndThrow(entity, vortex, villager, angle);
	}
}

void VortexSystem::JoinAndThrow(entt::entity entity, Vortex& vortex, entt::entity thing, float angle)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& progress = vortex.throwingOut;
	const auto& arrival = vortex.arrival;
	// Never twice
	if (std::ranges::find(progress.thrown, thing) != progress.thrown.end())
	{
		return;
	}
	if (const auto* person = registry.TryGet<const components::Villager>(thing))
	{
		// A villager joins the vortex's town, leaving its own; given a flock, it comes as a disciple from the vortex
		if (arrival.town != entt::null && Locator::townSystem::has_value())
		{
			auto& towns = Locator::townSystem::value();
			if (registry.Valid(person->town))
			{
				towns.RemoveVillager(thing);
			}
			towns.AddVillagerToTown(arrival.town, thing);
			if (arrival.flock != entt::null)
			{
				villager_disciple::SetType(thing, VillagerDisciple::FromVortex);
			}
		}
		// It joins the flock, and a flock a script holds hands it to the script, which takes control of it
		if (arrival.flock != entt::null)
		{
			ecs::script_flocks::AddLiving(registry, arrival.flock, thing);
			if (registry.AllOf<components::InScript>(arrival.flock) && Locator::scriptObjects::has_value())
			{
				Locator::scriptObjects::value().AddReference(thing);
				registry.AssignOrReplace<components::ScriptControlled>(thing);
			}
		}
	}
	const auto* animal = registry.TryGet<const components::Animal>(thing);
	const auto animalKind = animal != nullptr ? std::optional(animal->type) : std::nullopt;
	if (animal != nullptr && Locator::animalSystem::has_value())
	{
		// An animal joins the flock gathering where the script said: a new one when the flock's leader is of another kind
		auto& animals = Locator::animalSystem::value();
		const auto kind = animal->type;
		const auto leader = progress.animalFlock != entt::null ? animals.LeaderOf(progress.animalFlock) : entt::null;
		const auto* leading = registry.Valid(leader) ? registry.TryGet<const components::Animal>(leader) : nullptr;
		if (progress.animalFlock == entt::null || (leading != nullptr && leading->type != kind))
		{
			progress.animalFlock = animals.CreateFlock({arrival.gatheringPlace.x, arrival.gatheringPlace.z},
			                                           arrival.flockRadius, arrival.flockDistance);
		}
		animals.JoinFlock(thing, progress.animalFlock);
		registry.Get<components::Animal>(thing).town = arrival.town;
	}
	// Birds fly off on their own. The vortex keeps all other things and throws them out.
	if (!vortex::crossing::ThrowsOut(animalKind))
	{
		return;
	}
	progress.thrown.push_back(thing);
	Throw(thing, angle, 1.0f, entity);
	registry.AssignOrReplace<components::Indestructible>(thing);
}

bool VortexSystem::IsThrownOutByAVortex(entt::entity thing) const
{
	// Only the vortices into the land keep what they threw; the others never throw anything out
	bool kept = false;
	Locator::entitiesRegistry::value().Each<const Vortex>([thing, &kept](const Vortex& vortex) {
		kept = kept || vortex::crossing::KeepsThrown(vortex.type, vortex.throwingOut.thrown, thing);
	});
	return kept;
}

void VortexSystem::LetGoOfThrown(const Vortex& vortex)
{
	// What it threw out can be destroyed again once it has gone
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto thing : vortex.throwingOut.thrown)
	{
		if (registry.Valid(thing))
		{
			registry.Remove<components::Indestructible>(thing);
		}
	}
}

entt::entity VortexSystem::NearestTownWithin(const map_coords::MapCoords& place, float reach)
{
	// Each player's towns in turn and the neutral ones last, the first met winning a tie
	const auto& registry = Locator::entitiesRegistry::value();
	std::vector<ecs::script_find::Candidate> ordered;
	for (const auto town : ecs::player_towns::AllInOrder(registry))
	{
		if (const auto* transform = registry.TryGet<const Transform>(town))
		{
			ordered.push_back({.entity = town, .at = map_coords::FromMetres({transform->position.x, transform->position.z})});
		}
	}
	return ecs::script_find::FindNearestTown(place, reach, ordered);
}

void VortexSystem::RemoveTheTaken()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> taken;
	registry.Each<const CarriedByTornado>([&taken](entt::entity entity, const CarriedByTornado& carried) {
		if (carried.carried != nullptr && carried.carried->carrier == particles::CarriedObject::Carrier::Vortex &&
		    carried.carried->atom == nullptr)
		{
			taken.push_back(entity);
		}
	});
	for (const auto entity : taken)
	{
		registry.Remove<CarriedByTornado>(entity);
		world_objects::Remove(entity);
	}
}

bool VortexSystem::CreatureMayBeTaken(entt::entity entity, const Creature& creature)
{
	// Taken when a script let it through and it is on the leash, or whenever a script controls it
	const bool leashed = Locator::leashSystem::has_value() && Locator::leashSystem::value().IsLeashed(entity);
	const bool scripted = Locator::entitiesRegistry::value().AllOf<components::ScriptControlled>(entity);
	return vortex::CreatureMayBeTaken(creature.mayGoThroughVortex, leashed, scripted);
}

void VortexSystem::PullCreature(entt::entity entity, const Creature& creature, const glm::vec3& position,
                                const map_coords::MapCoords& centre)
{
	if (!CreatureMayBeTaken(entity, creature) || !Locator::creatureFizzSystem::has_value())
	{
		return;
	}
	// Near enough the middle it sparkles away for good: it crosses in its own files when the land is left
	const auto at = map_coords::FromMetres({position.x, position.z});
	if (gutils::GetDistanceInMetres(at, centre) < CreatureTakenDistance())
	{
		Locator::creatureFizzSystem::value().SetFizz(entity, 1.0f, vortex::k_CreatureSparkleSeconds, true);
	}
}

float VortexSystem::CreatureTakenDistance()
{
	// The vortex's own model, unscaled
	const auto meshId = resources::HashIdentifier(MeshId::SpellVortexCylinder);
	if (!Locator::resources::has_value() || !Locator::resources::value().GetMeshes().Contains(meshId))
	{
		return 0.0f;
	}
	const auto box = Locator::resources::value().GetMeshes().Handle(meshId)->GetBoundingBox();
	return vortex::CreatureTakenDistance(box.maxima.x, box.maxima.z, 1.0f);
}

void VortexSystem::LevelGround(Vortex& vortex, float amount)
{
	auto& island = Locator::terrainSystem::value();
	const glm::vec2 centre {vortex.centre.x, vortex.centre.z};
	const auto centreCell = vortex::CentreCell(centre);
	if (vortex.groundHeights.empty())
	{
		// The square's heights as they are now, cells off the land counting as 0
		vortex.groundHeights.resize(vortex::k_LevelCellCount);
		for (size_t i = 0; i < vortex.groundHeights.size(); ++i)
		{
			const auto cell = vortex::SquareCell(centreCell, i);
			const auto* landCell = OnMap(cell) ? island.FindCell(glm::u16vec2(cell)) : nullptr;
			vortex.groundHeights[i] = landCell != nullptr ? landCell->altitude : 0;
		}
		vortex.groundAverage = vortex::AverageAltitude(vortex.groundHeights);
	}
	const auto heights = vortex::LevelSquare(centre, vortex.groundHeights, vortex.groundAverage, amount);
	for (size_t i = 0; i < heights.size(); ++i)
	{
		const auto cell = vortex::SquareCell(centreCell, i);
		if (OnMap(cell))
		{
			island.SetCellAltitude(glm::u16vec2(cell), heights.at(i));
		}
	}
}
