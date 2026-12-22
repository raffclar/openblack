/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FlockMiracle.h"

#include <cmath>

#include <chrono>

#include "3D/MapCoords.h"
#include "Common/GUtilsAngle.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/FlockSpell.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "FlockMiracleRules.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "MagicTables.h"
#include "SpellBehaviours.h"

using namespace openblack;
using namespace openblack::magic;
using openblack::ecs::components::FlockSpell;
using openblack::ecs::components::Spell;
using openblack::particles::SpellEventInfo;

namespace
{
constexpr float k_TurnSeconds = std::chrono::duration<float>(ecs::systems::TimeSystemInterface::k_TurnDuration).count();
/// A new flock's leader roams this far, and its followers keep this close to it
constexpr float k_FlockDomainRadius = 80.0f;

/// The numbers of the flock's tables
struct FlockTables
{
	uint32_t numberToCreate {0};
	float alignmentSwitch {0.0f};
	float distanceToTravel {0.0f};
	float huntingRadius {0.0f};
	bool ground {false};
};

FlockTables TablesOf(const InfoConstants& info, MagicType type)
{
	if (const auto* flying = GetMagicInfoAs<GMagicFlockFlyingInfo>(info, type))
	{
		return {flying->numberToCreate, flying->alignmentSwitch, flying->distanceToTravel, 0.0f, false};
	}
	if (const auto* ground = GetMagicInfoAs<GMagicFlockGroundInfo>(info, type))
	{
		return {ground->numberToCreate, ground->alignmentSwitch, ground->distanceToTravel, ground->huntingRadius, true};
	}
	return {};
}

float AlignmentOf(PlayerNames player)
{
	return Locator::alignmentSystem::has_value() ? Locator::alignmentSystem::value().GetPlayerAlignment(player) : 0.0f;
}

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

FlockSpell* DataOf(const Spell& spell)
{
	auto& registry = EntityRegistry();
	return registry.TryGet<FlockSpell>(registry.ToEntity(spell));
}

glm::vec2 Xz(const glm::vec3& point)
{
	return {point.x, point.z};
}

// The sweep keeps the hand's place across the land in map units, each axis cut towards zero
glm::ivec2 MapUnits(const glm::vec3& point)
{
	return {map_coords::ToFixed(point.x), map_coords::ToFixed(point.z)};
}

glm::vec2 Metres(glm::ivec2 units)
{
	return {map_coords::ToMetres(units.x), map_coords::ToMetres(units.y)};
}
} // namespace

ParticleType FlockMiracle::ParticleTypeOf(const Spell& spell) const
{
	if (spell.spellClass == SpellClass::FlockGround)
	{
		return ParticleType::FlockGroundDust;
	}
	const auto tables = TablesOf(Locator::infoConstants::value(), spell.magicType);
	return flock::IsEvil(AlignmentOf(spell.caster.player), tables.alignmentSwitch) ? ParticleType::FlockFlyingRainEvil
	                                                                               : ParticleType::FlockFlyingRainGood;
}

void FlockMiracle::Start(SpellServicesInterface& services, Spell& spell)
{
	auto& registry = EntityRegistry();
	const auto entity = registry.ToEntity(spell);
	const auto tables = TablesOf(services.Info(), spell.magicType);
	auto& data = registry.AssignOrReplace<FlockSpell>(entity);
	// The sweep starts where the hand is
	const auto hand = spell.processInfo.handPosition;
	data.lastSpawn = MapUnits(hand);
	data.lastSpawnHeight = hand.y - services.World().LandHeight(Xz(hand));
	data.evil = !tables.ground && flock::IsEvil(AlignmentOf(spell.caster.player), tables.alignmentSwitch);
	if (Locator::animalSystem::has_value())
	{
		// The flock is made at the map position of the cast. Its domain and how far its followers range are the same.
		data.flock = Locator::animalSystem::value().CreateFlockAt(spell.castPlace, k_FlockDomainRadius, k_FlockDomainRadius);
		// The flock belongs to the player of the miracle
		if (auto* flock = registry.TryGet<ecs::components::Flock>(data.flock))
		{
			flock->player = spell.caster.player;
		}
	}
}

void FlockMiracle::Resume(SpellServicesInterface& services, Spell& spell, const FlockSpell& saved)
{
	auto& registry = EntityRegistry();
	const auto tables = TablesOf(services.Info(), spell.magicType);
	auto& data = registry.AssignOrReplace<FlockSpell>(registry.ToEntity(spell), saved);
	// The doves or the bats come from the alignment of the caster now, as at each animal that the spell makes
	data.evil = !tables.ground && flock::IsEvil(AlignmentOf(spell.caster.player), tables.alignmentSwitch);
	// The saved game does not keep the trail of the hand, and the trail does not start again
	data.castEffect = 0;
	data.castEffectStarted = true;
}

bool FlockMiracle::AnimalsLeft(const Spell& spell) const
{
	const auto* data = DataOf(spell);
	return data != nullptr && Locator::animalSystem::has_value() &&
	       !Locator::animalSystem::value().MembersOf(data->flock).empty();
}

bool FlockMiracle::FollowsHand(SpellServicesInterface& services, const Spell& spell) const
{
	if (spell.closedDown || !spell.humanCasting || !spell.fromLocalHand)
	{
		return false;
	}
	return MakesAnimals(services, spell);
}

bool FlockMiracle::MakesAnimals(SpellServicesInterface& services, const Spell& spell) const
{
	const auto* data = DataOf(spell);
	if (data == nullptr)
	{
		return false;
	}
	const auto tables = TablesOf(services.Info(), spell.magicType);
	return data->created < flock::NumberToCreate(tables.numberToCreate, services.TribalPower(spell));
}

void FlockMiracle::ProcessTurn(SpellServicesInterface& services, Spell& spell)
{
	auto* data = DataOf(spell);
	if (data == nullptr || !Locator::animalSystem::has_value())
	{
		return;
	}
	auto& animals = Locator::animalSystem::value();
	auto& registry = EntityRegistry();
	// The miracle takes the map position of its leader, with the altitude of the leader
	if (const auto leader = animals.LeaderOf(data->flock); leader != entt::null)
	{
		spell.place = ecs::thing_map_place::OfWithAltitude(registry, leader);
	}
	// The hand's trail closes down in the turn after the last animal was made, also after the miracle is over
	const bool trailStops =
	    flock::TrailStops(data->created, flock::NumberToCreate(TablesOf(services.Info(), spell.magicType).numberToCreate,
	                                                           services.TribalPower(spell)));
	// The animals are made along the sweep until they all are, even once the miracle is over
	Emit(services, spell);
	if (!spell.closedDown)
	{
		CheckShields(services, spell);
	}
	else if (!data->closedDown)
	{
		// Over: every animal there fades out
		data->closedDown = true;
		for (const auto animal : animals.MembersOf(data->flock))
		{
			animals.StartFading(animal);
		}
	}
	// The frames move the trail with the hand. The turn only closes it down.
	if (trailStops && data->castEffect != 0 && Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Stop(data->castEffect);
		data->castEffect = 0;
	}
	// The leader wanders about wherever it is now
	if (const auto leader = animals.LeaderOf(data->flock); leader != entt::null)
	{
		animals.SetFlockCentre(data->flock, Xz(registry.Get<const ecs::components::Transform>(leader).position));
	}
}

void FlockMiracle::Emit(SpellServicesInterface& services, Spell& spell)
{
	auto& registry = EntityRegistry();
	const auto entity = registry.ToEntity(spell);
	auto& data = registry.Get<FlockSpell>(entity);
	auto& animals = Locator::animalSystem::value();
	auto& world = services.World();
	const auto& info = services.Info();
	const auto tables = TablesOf(info, spell.magicType);
	const int number = flock::NumberToCreate(tables.numberToCreate, services.TribalPower(spell));

	// The caster's hand leaves a trail of sparkles or smoke while the doves or bats are made. All computers mark the start
	// alike, because the mark is a part of the synced state. Only the computer of the caster shows the trail.
	if (!data.castEffectStarted && !tables.ground && spell.fromLocalHand && Locator::effectRequestSystem::has_value())
	{
		data.castEffectStarted = true;
		const auto thisComputer =
		    Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
		if (spells::IsCastOfThisComputer(spell, thisComputer))
		{
			// The particles of this computer give the trail its number. It starts at the cast point, then steps in each
			// frame at the hand. A save does not keep it.
			data.castEffect = Locator::effectRequestSystem::value().StartHere({
			    .type = data.evil ? ParticleType::FlockFlyingCastEvil : ParticleType::FlockFlyingCastGood,
			    .position = services.World().PointOf(spell.originalCastPlace),
			    .synced = false,
			    .player = static_cast<int>(spell.caster.player),
			    .processInfo = spell.processInfo,
			    .saved = false,
			    .followsLocalHand = true,
			    // The miracle draws the trail just before its own effect
			    .drawnBy = {.drawer = particles::draw::Drawer::Spells,
			                .slot = particles::draw::k_BeforeOwnEffect,
			                .after = spell.effect},
			});
		}
	}
	if (data.created >= number)
	{
		return;
	}
	// In Creature Isle, a flock on the ground that is gone gets no more animals
	if (!flock::MakesMore(_lostFlock, tables.ground,
	                      registry.Valid(data.flock) && registry.AllOf<ecs::components::Flock>(data.flock)))
	{
		return;
	}

	// The turn's piece of the sweep, from where the hand was to where it is
	const float before = data.emitted;
	data.emitted = flock::EmitAfterTurn(data.emitted, k_TurnSeconds);
	const auto from = data.lastSpawn;
	const float fromHeight = data.lastSpawnHeight;
	const auto hand = spell.processInfo.handPosition;
	data.lastSpawn = MapUnits(hand);
	data.lastSpawnHeight = hand.y - world.LandHeight(Xz(hand));
	const auto onMap = [&world](glm::vec2 point) { return world.InBounds({point.x, 0.0f, point.y}); };
	const bool ignoreInfluence = Locator::magicSystem::has_value() && Locator::magicSystem::value().IsIgnoringInfluence();

	while (static_cast<float>(data.created) < data.emitted)
	{
		++data.created;
		// The species by the caster's alignment now, for each animal
		const auto type = tables.ground                                                             ? AnimalInfo::SpellWolf
		                  : flock::IsEvil(AlignmentOf(spell.caster.player), tables.alignmentSwitch) ? AnimalInfo::SpellBat
		                                                                                            : AnimalInfo::SpellDove;
		const float f = flock::SpawnFraction(data.created, before, data.emitted);
		const auto spawnUnits = flock::SpawnPoint(from, data.lastSpawn, f);
		const auto spawn = Metres(spawnUnits);
		const float height = tables.ground ? 0.0f : fromHeight + ((data.lastSpawnHeight - fromHeight) * f);
		const float jitterX = services.GameRandom(2.0f * flock::k_SpawnJitter);
		const float jitterZ = services.GameRandom(2.0f * flock::k_SpawnJitter);
		const auto created = Metres(flock::Jitter(spawnUnits, jitterX, jitterZ));
		// Off the map, or outside a human caster's influence, nothing appears
		if (!onMap(created))
		{
			continue;
		}
		if (spell.humanCasting && !ignoreInfluence && !world.InInfluenceAt(spell.caster.player, spell.place))
		{
			continue;
		}
		const auto castPoint = world.PointOf(spell.castPlace);
		const auto direction =
		    flock::Direction(spell.humanCasting, spell.processInfo.cameraForward, castPoint, spell.processInfo.handPosition);
		const float side = flock::Side(spell.humanCasting, direction, spawn, Xz(castPoint), data.created);
		const auto heading = flock::Rotate(direction, flock::FanAngle(data.created, side, number));
		const auto target = flock::Destination(spawn, heading, tables.distanceToTravel, onMap);
		if (!target.has_value())
		{
			continue;
		}
		const bool wolf = type == AnimalInfo::SpellWolf;
		const auto& animalInfo = info.animal.at(static_cast<size_t>(type));
		const float altitude = wolf ? 0.0f : animalInfo.altitudeNormal;
		const float maxExtra =
		    wolf ? flock::k_WolfScaleMax - flock::k_WolfScaleMin : flock::k_BirdScaleMax - flock::k_BirdScaleMin;
		// Facing where it is going from where it appears, and then sized by the miracle whatever its size as it was born
		const auto facing = gutils::GetAngleFromXZ(created, *target);
		const auto animal = animals.CreateSpellAnimal(type, created, height, facing, spell.caster.player, data.flock, entity);
		// Make the land's draw list again for each animal
		if (Locator::objectDrawListSystem::has_value())
		{
			Locator::objectDrawListSystem::value().RequestRebuild(1);
		}
		animals.SetScale(animal, flock::SpawnScale(wolf, services.GameRandom(maxExtra)));
		services.AddEffectTarget(spell, animal);
		if (wolf && Locator::effectRequestSystem::has_value())
		{
			// Each wolf appears with a puff
			const glm::vec3 at(created.x, world.LandHeight(created), created.y);
			Locator::effectRequestSystem::value().Show({.type = SpotVisualType::MagicObjectCreated, .position = at});
		}
		const auto leader = animals.LeaderOf(data.flock);
		if (animal == leader)
		{
			// The leader's appearance is what the living about react to, moving as it moves
			const auto& transform = registry.Get<const ecs::components::Transform>(animal);
			spells::ApplyDefaultEffect(services, spell,
			                           {.type = SpellEventInfo::Type::Point,
			                            .position = transform.position,
			                            .velocity = animals.MovementOf(animal),
			                            .strength = 1.0f,
			                            .checkShields = false,
			                            .target = entt::null});
			if (wolf)
			{
				animals.SendWolf(animal, spawn, *target, tables.huntingRadius);
			}
			else
			{
				animals.SendBird(animal, *target, altitude, true);
			}
		}
		else
		{
			// The others go where the leader is heading as they appear: a wolf pack's, its leader's prey if it is
			// hunting by then
			const auto goal = leader != entt::null ? animals.GoalOf(leader) : *target;
			if (wolf)
			{
				animals.SendWolf(animal, spawn, goal, tables.huntingRadius);
			}
			else
			{
				animals.SendBird(animal, goal, leader != entt::null ? animals.GoalHeightOf(leader) : altitude, false);
			}
		}
	}
}

void FlockMiracle::CheckShields(SpellServicesInterface& services, Spell& spell)
{
	auto& registry = EntityRegistry();
	const auto* data = DataOf(spell);
	auto& animals = Locator::animalSystem::value();
	for (const auto animal : animals.MembersOf(data->flock))
	{
		auto* spellAnimal = registry.TryGet<ecs::components::SpellAnimal>(animal);
		if (spellAnimal == nullptr)
		{
			continue;
		}
		// The first shield that holds it now and did not hold it at the start of its turn, within its own radius. One
		// fading away still strikes it. The place at the start of its turn is on the land as it is now.
		const auto position = registry.Get<const ecs::components::Transform>(animal).position;
		const float radius = animals.RadiusOf(animal);
		const auto before = flock::PointAtTurnStart(spellAnimal->turnStart, [](const map_coords::MapCoords& place) {
			return Locator::terrainSystem::has_value() ? map_coords::GroundAt(Locator::terrainSystem::value(), place) : 0.0f;
		});
		const auto shield = services.ShieldCrossedInto(before, position, radius);
		if (!shield.has_value())
		{
			continue;
		}
		// It strikes the shield; held, the animal fades away
		const bool through = spells::ApplyDefaultEffect(services, spell,
		                                                {.type = SpellEventInfo::Type::HitSpell,
		                                                 .position = position,
		                                                 .velocity = glm::vec3(0.0f),
		                                                 .strength = 1.0f,
		                                                 .checkShields = false,
		                                                 .target = *shield});
		services.StrikeShield(*shield, position);
		if (!through)
		{
			animals.StartFading(animal);
		}
	}
}
