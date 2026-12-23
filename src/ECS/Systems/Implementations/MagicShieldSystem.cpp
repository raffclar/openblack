/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "MagicShieldSystem.h"

#include <cmath>

#include <algorithm>
#include <chrono>
#include <limits>
#include <numbers>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/AllMeshes.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/PortableRotations.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownAggression.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/ShieldRules.h"
#include "Particles/ParticleEffect.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "VillagerShieldShelter.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace shield = openblack::magic::shield;

namespace
{
constexpr float k_TurnSeconds = std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
constexpr float k_TwoPi = 2.0f * std::numbers::pi_v<float>;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

float LandHeight(glm::vec3 point)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(glm::xz(point)) : 0.0f;
}

const InfoConstants& Info()
{
	return Locator::infoConstants::value();
}

uint32_t GameTurn()
{
	return Locator::time::has_value() ? static_cast<uint32_t>(Locator::time::value().GetTurn()) : 0;
}

/// What a thrown thing weighs, by its kind's table and its size; whether it is a rock, which the game's physics counts as
/// The town nearest to a point, strictly within the reach a shield protects, by the game's map distance. Each player's
/// town list in turn and the neutral list last: the first met wins a tie.
entt::entity NearestTown(glm::vec3 point)
{
	auto& registry = EntityRegistry();
	entt::entity nearest = entt::null;
	float best = shield::k_NearestTownDistance;
	for (const auto entity : ecs::player_towns::AllInOrder(registry))
	{
		const auto* transform = registry.TryGet<const Transform>(entity);
		if (transform == nullptr)
		{
			continue;
		}
		const float distance = gutils::GetDistanceInMetres(transform->position, point);
		if (distance < best)
		{
			best = distance;
			nearest = entity;
		}
	}
	return nearest;
}

/// Whether the people react to the shield of the miracle. In Creature Isle, a script cast can make a miracle that makes
/// no reaction.
bool MakesReactions(entt::entity spell)
{
	const auto& registry = EntityRegistry();
	return !registry.Valid(spell) || !registry.AllOf<SpellWithoutEventReaction>(spell);
}

} // namespace

void MagicShieldSystem::Raise(entt::entity spell, const Spell& miracle)
{
	const auto xz = map_coords::ToMetres(miracle.castPlace);
	glm::vec3 position(xz.x, 0.0f, xz.y);
	position.y = LandHeight(position);
	const auto object = MakeObject(spell, miracle, position, false);
	// Its player's people react to it as far as a little beyond its edge
	auto& shieldObject = EntityRegistry().Get<MagicShield>(object);
	if (MakesReactions(spell))
	{
		shieldObject.reaction = CreateReaction(object, Reaction::ReactToMagicShield, position, 1.0f);
		// Spread at once out to its table's reach, it reaches a little beyond the shield's edge from then on
		_reactions.at(shieldObject.reaction).radius = shield::ReactionReach(miracle.magnitude);
	}
	if (miracle.magicType == MagicType::PhysicalShield)
	{
		MakeDome(object, miracle, nullptr);
	}
}

entt::entity MagicShieldSystem::MakeObject(entt::entity spell, const Spell& miracle, glm::vec3 position, bool restored)
{
	auto& registry = EntityRegistry();
	const bool physical = miracle.magicType == MagicType::PhysicalShield;
	const auto object = registry.Create();
	// It takes its place in the order of the things made
	openblack::ecs::archetypes::TakeThingMadePlace();
	registry.Assign<Transform>(object, position, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MagicShield>(object,
	                             MagicShield {.kind = physical ? MagicShield::Kind::Physical : MagicShield::Kind::Spiritual,
	                                          .spell = spell,
	                                          .player = miracle.caster.player,
	                                          .radius = miracle.magnitude,
	                                          .town = restored ? entt::null : NearestTown(position),
	                                          .reaction = 0,
	                                          .struckReaction = 0});
	// No other player has influence under it
	registry.Assign<AntiInfluence>(object, AntiInfluence {.owner = miracle.caster.player, .radius = miracle.magnitude});
	_objects.insert_or_assign(spell, object);
	return object;
}

void MagicShieldSystem::MakeDome(entt::entity object, const Spell& miracle, const RestoredShield* file)
{
	auto& registry = EntityRegistry();
	const auto* info = magic::GetMagicInfoAs<GMagicShieldInfo>(Info(), miracle.magicType);
	if (info == nullptr)
	{
		return;
	}
	const auto position = registry.Get<const Transform>(object).position;
	auto& dome = registry.Assign<ShieldDome>(object);
	dome.shape = shield::MakeDomeShape(*info, miracle.magnitude, miracle.processInfo.spin);
	std::optional<shield::RestoredDome> restored;
	if (file != nullptr && file->dome.has_value())
	{
		restored = shield::RestoreDome(dome.shape, *file->dome, k_TurnSeconds);
		dome.shape = restored->shape;
	}
	dome.mesh = resources::HashIdentifier(ShieldDome::k_MeshId);
	if (Locator::resources::has_value())
	{
		const auto& meshes = Locator::resources::value().GetMeshes();
		if (meshes.Contains(dome.mesh))
		{
			const auto mesh = meshes.Handle(dome.mesh);
			dome.halfExtent = mesh->GetBoundingBox().Size() * 0.5f;
			dome.hull = shield::DomeHull(mesh->GetPhysicsTriangles(), position, dome.shape);
			dome.hullOrigin = shield::DomeHullOrigin(position, dome.shape);
			dome.hullScale = dome.shape.finalScale;
		}
	}
	if (restored.has_value())
	{
		// The dome of a saved game goes on from its turn of the file
		dome.state = restored->state;
		dome.pose = restored->pose;
		dome.previous = restored->previous;
		dome.turns = restored->turns;
		dome.solidScale = restored->solidScale;
		dome.alpha = restored->alpha;
	}
	else
	{
		// It takes its first two turns at once, so it starts as it would have been made
		for (int i = 0; i < 2; ++i)
		{
			dome.pose = shield::StepDome(dome.shape, dome.state, shield::DomeAge(dome.turns, k_TurnSeconds), k_TurnSeconds);
		}
		dome.previous = dome.pose;
		dome.solidScale = dome.pose.scale;
	}
	auto& transform = registry.Get<Transform>(object);
	transform.position.y = position.y + dome.pose.height;
	if (restored.has_value())
	{
		transform.rotation = portable_math::EulerAngleY(dome.pose.angle);
	}
	transform.scale = glm::vec3(dome.pose.scale);
	// Its sparkling trail and hum, on the dome. Its random numbers are only this computer's: the trail does not change
	// the world. The trail of a saved game goes on from its state in the file.
	if (Locator::effectRequestSystem::has_value())
	{
		auto& effects = Locator::effectRequestSystem::value();
		dome.effect = effects.Start({
		    .type = ParticleType::PhysicalShieldFx,
		    .position = transform.position,
		    .magnitude = miracle.magnitude,
		    .synced = false,
		    .player = static_cast<int>(miracle.caster.player),
		    .restored = file != nullptr ? file->effect : nullptr,
		    .drawnBy = {.drawer = particles::draw::Drawer::Shields},
		});
		// A state of the file that does not agree with the particle file starts the trail from its start
		if (file != nullptr && file->effect != nullptr && !effects.IsRunning(dome.effect))
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"),
			                   "Magic: the saved trail of a shield dome does not start, so it starts again");
			dome.effect = effects.Start({
			    .type = ParticleType::PhysicalShieldFx,
			    .position = transform.position,
			    .magnitude = miracle.magnitude,
			    .synced = false,
			    .player = static_cast<int>(miracle.caster.player),
			    .drawnBy = {.drawer = particles::draw::Drawer::Shields},
			});
		}
		effects.AddTarget(dome.effect, object);
	}
	// The dome goes into the physics at once as a body at rest. It stays there until it goes, so that what flies at it
	// bounces off.
	if (Locator::dynamicsSystem::has_value())
	{
		static_cast<void>(Locator::dynamicsSystem::value().AddObstacle(object));
	}
}

entt::entity MagicShieldSystem::Restore(entt::entity spell, const Spell& miracle, const RestoredShield& file)
{
	if (!Locator::infoConstants::has_value() || !Locator::entitiesRegistry::has_value() || _objects.contains(spell))
	{
		return entt::null;
	}
	const auto object = MakeObject(spell, miracle, file.position, true);
	if (miracle.magicType == MagicType::PhysicalShield)
	{
		MakeDome(object, miracle, &file);
	}
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Magic: a shield of a saved game stands again at ({}, {})", file.position.x,
	                    file.position.z);
	return object;
}

entt::entity MagicShieldSystem::ObjectOf(entt::entity spell) const
{
	const auto found = _objects.find(spell);
	return found != _objects.end() ? found->second : entt::null;
}

void MagicShieldSystem::Strip(entt::entity object, MagicShield& shieldObject)
{
	auto& registry = EntityRegistry();
	registry.Remove<AntiInfluence>(object);
	std::vector<uint32_t> ids;
	for (const auto& [id, reaction] : _reactions)
	{
		if (reaction.object == object)
		{
			ids.push_back(id);
		}
	}
	// In the order of their numbers: the order of the map is different on each C++ library
	std::ranges::sort(ids);
	for (const auto id : ids)
	{
		RemoveReaction(id, true);
	}
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().RemoveFrom(object);
	}
	shieldObject.reaction = 0;
	shieldObject.struckReaction = 0;
}

void MagicShieldSystem::LetGo(entt::entity object, MagicShield& shieldObject)
{
	auto& registry = EntityRegistry();
	const auto spell = shieldObject.spell;
	auto* dome = registry.TryGet<ShieldDome>(object);
	if (dome == nullptr)
	{
		// The spiritual shield's object goes at once, and its miracle goes in the same turn
		_objects.erase(spell);
		shieldObject.spell = entt::null;
		Destroy(object, shieldObject);
		return;
	}
	// The dome lets go of its miracle and is of the neutral player from now on. The miracle keeps it in its list, with
	// the reactions and the hold on influence, while the dome fades away.
	shieldObject.spell = entt::null;
	shieldObject.player = PlayerNames::NEUTRAL;
	dome->state.dying = true;
}

void MagicShieldSystem::Abandon(entt::entity object, MagicShield& shieldObject)
{
	auto& registry = EntityRegistry();
	if (const auto keeper = KeeperOf(object); keeper != entt::null)
	{
		_objects.erase(keeper);
	}
	shieldObject.spell = entt::null;
	shieldObject.player = PlayerNames::NEUTRAL;
	auto* dome = registry.TryGet<ShieldDome>(object);
	if (dome == nullptr)
	{
		Destroy(object, shieldObject);
		return;
	}
	// The reactions and the hold on influence go with the miracle. The dome fades away alone.
	Strip(object, shieldObject);
	dome->state.dying = true;
}

void MagicShieldSystem::DomeGone(entt::entity object)
{
	auto& registry = EntityRegistry();
	const auto keeper = KeeperOf(object);
	if (keeper != entt::null)
	{
		_objects.erase(keeper);
	}
	Strip(object, registry.Get<MagicShield>(object));
	registry.Destroy(object);
	// The closed-down miracle that kept the dome goes in the same turn, and its reactions go with it
	const auto* spell = keeper != entt::null && registry.Valid(keeper) ? registry.TryGet<const Spell>(keeper) : nullptr;
	if (spell != nullptr && spell->closedDown && Locator::magicSystem::has_value())
	{
		Locator::magicSystem::value().DeleteSpell(keeper);
	}
}

entt::entity MagicShieldSystem::KeeperOf(entt::entity object) const
{
	if (object == entt::null)
	{
		return entt::null;
	}
	const auto found = std::ranges::find_if(_objects, [object](const auto& entry) { return entry.second == object; });
	return found != _objects.end() ? found->first : entt::null;
}

void MagicShieldSystem::MiracleClosedDown(entt::entity spell, bool inMiracleTurn)
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return;
	}
	const auto found = _objects.find(spell);
	if (found == _objects.end() || found->second == entt::null)
	{
		return;
	}
	auto& registry = EntityRegistry();
	const auto object = found->second;
	auto* shieldObject = registry.Valid(object) ? registry.TryGet<MagicShield>(object) : nullptr;
	if (shieldObject == nullptr || shieldObject->spell != spell)
	{
		return;
	}
	// A dome takes its turn before the miracles. So a dome whose miracle closes down in the turn of the miracles takes
	// this turn of the domes as it stands, and it starts to fade after it.
	if (inMiracleTurn && registry.AllOf<ShieldDome>(object))
	{
		return;
	}
	LetGo(object, *shieldObject);
	registry.SetDirty();
}

bool MagicShieldSystem::StepDome(entt::entity object)
{
	auto& registry = EntityRegistry();
	auto& dome = registry.Get<ShieldDome>(object);
	auto& transform = registry.Get<Transform>(object);
	const auto& shieldObject = registry.Get<const MagicShield>(object);
	++dome.turns;
	dome.previous = dome.pose;
	dome.pose = shield::StepDome(dome.shape, dome.state, shield::DomeAge(dome.turns, k_TurnSeconds), k_TurnSeconds);
	if (dome.pose.gone)
	{
		if (Locator::effectRequestSystem::has_value())
		{
			Locator::effectRequestSystem::value().Remove(dome.effect);
		}
		return false;
	}
	// The solid shape follows the drawn dome only in steps. At each step the shield goes out of the map's cells at its
	// old size and into them again at its new size.
	if (shield::NeedsRescale(dome.pose.scale, dome.solidScale))
	{
		ecs::thing_map_place::ReinsertWith(object, [&dome]() { dome.solidScale = dome.pose.scale; });
	}
	const float strength = shieldObject.spell != entt::null && Locator::magicSystem::has_value()
	                           ? Locator::magicSystem::value().SpellStrength(shieldObject.spell)
	                           : 1.0f;
	if (!dome.state.dying)
	{
		dome.alpha = shield::DomeAlpha(strength);
	}
	transform.position.y = LandHeight(transform.position) + dome.pose.height;
	transform.rotation = portable_math::EulerAngleY(dome.pose.angle);
	transform.scale = glm::vec3(dome.pose.scale);
	if (Locator::effectRequestSystem::has_value() && Locator::effectRequestSystem::value().IsRunning(dome.effect))
	{
		auto& effects = Locator::effectRequestSystem::value();
		effects.Move(dome.effect, transform.position);
		effects.SetMagnitude(dome.effect, shieldObject.radius);
		const float alpha = dome.state.dying ? shield::DyingEffectAlpha(dome.alpha, dome.state.dieTime) : dome.alpha;
		effects.SetAlpha(dome.effect, alpha);
	}
	return true;
}

void MagicShieldSystem::ProcessTurn()
{
	if (!Locator::infoConstants::has_value() || !Locator::entitiesRegistry::has_value())
	{
		return;
	}
	auto& registry = EntityRegistry();

	// A miracle that has gone forgets that the world destroyed its object, and the reactions it kept go
	std::erase_if(_objects, [&registry](const auto& entry) {
		return entry.second == entt::null && (!registry.Valid(entry.first) || !registry.AllOf<Spell>(entry.first));
	});
	RemoveReactionsOfGoneMiracles();

	// Shield miracles without an object yet raise theirs
	std::vector<std::pair<entt::entity, const Spell*>> raise;
	registry.Each<const Spell>([&](entt::entity entity, const Spell& spell) {
		if (spell.spellClass == magic::SpellClass::Shield && !spell.closedDown && !_objects.contains(entity))
		{
			raise.emplace_back(entity, &spell);
		}
	});
	for (const auto& [entity, spell] : raise)
	{
		Raise(entity, *spell);
	}

	// A shield whose miracle has gone loses its reactions at once. A miracle that closed down in this turn of the
	// miracles lets go of its dome after the dome's turn.
	std::vector<entt::entity> abandoned;
	std::vector<entt::entity> letGo;
	std::vector<entt::entity> gone;
	registry.Each<MagicShield>([&](entt::entity object, MagicShield& shieldObject) {
		if (shieldObject.spell != entt::null)
		{
			const auto* spell = registry.Valid(shieldObject.spell) ? registry.TryGet<const Spell>(shieldObject.spell) : nullptr;
			if (spell == nullptr)
			{
				abandoned.push_back(object);
			}
			else if (spell->closedDown)
			{
				letGo.push_back(object);
			}
		}
		// The struck reaction is let go of once it has gone
		if (shieldObject.struckReaction != 0 && !_reactions.contains(shieldObject.struckReaction))
		{
			shieldObject.struckReaction = 0;
		}
	});
	for (const auto object : abandoned)
	{
		Abandon(object, registry.Get<MagicShield>(object));
	}
	registry.Each<const ShieldDome>([&](entt::entity object, const ShieldDome&) {
		if (!StepDome(object))
		{
			gone.push_back(object);
		}
	});
	for (const auto object : letGo)
	{
		if (registry.Valid(object))
		{
			LetGo(object, registry.Get<MagicShield>(object));
		}
	}
	for (const auto object : gone)
	{
		if (registry.Valid(object))
		{
			DomeGone(object);
		}
	}
	ProcessReactions();
	ProcessVillagers();
	registry.SetDirty();
}

void MagicShieldSystem::Update([[maybe_unused]] float seconds)
{
	// What flies against a dome bounces off its body in the physics, which tells the dome of each blow
}

void MagicShieldSystem::Impact(entt::entity object, entt::entity hitter, float momentum, std::optional<PlayerNames> player)
{
	auto& registry = EntityRegistry();
	auto& shieldObject = registry.Get<MagicShield>(object);
	if (shieldObject.spell == entt::null || !Locator::magicSystem::has_value())
	{
		return;
	}
	auto& magic = Locator::magicSystem::value();
	if (!(magic.SpellStrength(shieldObject.spell) > 0.0f))
	{
		return;
	}
	const auto& at = registry.Get<const Transform>(hitter);
	// The blow moves the alignment of the one who threw it, the shield's effect taken at the rock's place on the map
	// rather than by the rock, and costs the shield by its momentum
	magic.SendSpellEvent(shieldObject.spell,
	                     {.type = particles::SpellEventInfo::Type::Object,
	                      .position = {map_coords::Quantise(at.position.x), at.position.y, map_coords::Quantise(at.position.z)},
	                      .velocity = glm::vec3(0.0f),
	                      .strength = 1.0f,
	                      .checkShields = false,
	                      .target = entt::null});
	const auto* info = magic::GetMagicInfoAs<GMagicShieldInfo>(Info(), MagicType::PhysicalShield);
	const float perMomentum = info != nullptr ? info->chantCostPerImpactMomentum : 0.0f;
	const float cost = shield::ImpactCost(perMomentum, momentum, 1.0f);
	const float strength = magic.ForcePayForSpell(shieldObject.spell, cost);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"),
	                    "Magic: a dome was struck with momentum {:.1f}, costing it {:.1f}, strength {:.2f}", momentum, cost,
	                    strength);
	// The town it protects counts the thrower's player as having attacked it, with no harm done
	if (shieldObject.town != entt::null && registry.Valid(shieldObject.town))
	{
		const auto town = shieldObject.town;
		// The blow gives no voice, but the guidance looks at it as at any harm to the town, before the town counts it
		if (Locator::guidanceSystem::has_value())
		{
			Locator::guidanceSystem::value().TownAttackCry(town, std::nullopt, player);
		}
		const auto aggressor = player.value_or(PlayerNames::NEUTRAL);
		auto* aggression = registry.TryGet<TownAggression>(town);
		if (aggression == nullptr)
		{
			aggression = &registry.Assign<TownAggression>(town);
		}
		const bool owner = registry.Get<const Town>(town).owner == aggressor;
		ecs::town_aggression::Attacked(aggression->record, aggressor, owner, 0.0f, Info().town.firstTimeDamageDoneAddition,
		                               GameTurn());
		// The advisors can then remark on the player, or on the creature of the player, that threw the thing
		if (Locator::guidanceSystem::has_value())
		{
			const auto creature = registry.Valid(hitter) && registry.AllOf<Creature>(hitter) ? hitter : entt::null;
			Locator::guidanceSystem::value().TownAttacked(town, aggressor, creature);
		}
	}
	ShieldStruck(shieldObject.spell, !(strength > 0.0f));
}

void MagicShieldSystem::ShieldStruck(entt::entity spell, bool destroyed)
{
	const auto found = _objects.find(spell);
	if (found == _objects.end())
	{
		return;
	}
	auto& registry = EntityRegistry();
	const auto object = found->second;
	if (!registry.Valid(object))
	{
		return;
	}
	auto& shieldObject = registry.Get<MagicShield>(object);
	// The reactions to the strikes and to the fall are at the place of the miracle
	const auto* miracle = registry.Valid(spell) ? registry.TryGet<const Spell>(spell) : nullptr;
	const auto miraclePoint = [](const map_coords::MapCoords& place) {
		return Locator::terrainSystem::has_value()
		           ? map_coords::ToWorld(Locator::terrainSystem::value(), place)
		           : glm::vec3(map_coords::ToMetres(place.x), place.altitude, map_coords::ToMetres(place.z));
	};
	const auto position = miracle != nullptr ? miraclePoint(miracle->place) : registry.Get<const Transform>(object).position;
	if (destroyed)
	{
		// Its people no longer react to it standing, but to its fall
		RemoveReactions(object, Reaction::ReactToMagicShield);
		shieldObject.reaction = 0;
		if (!MakesReactions(spell))
		{
			return;
		}
		CreateReaction(object, Reaction::ReactToMagicShieldDestroyed, position,
		               shield::ImpressiveMultiplier(Reaction::ReactToMagicShieldDestroyed, false));
		return;
	}
	if (shieldObject.struckReaction == 0 || !_reactions.contains(shieldObject.struckReaction))
	{
		if (!MakesReactions(spell))
		{
			return;
		}
		shieldObject.struckReaction = CreateReaction(object, Reaction::ReactToMagicShieldStruck, position,
		                                             shield::ImpressiveMultiplier(Reaction::ReactToMagicShieldStruck, false));
		return;
	}
	// Struck again, its time runs from now
	_reactions.at(shieldObject.struckReaction).firstReacted = GameTurn();
}

bool MagicShieldSystem::HasObject(entt::entity spell) const
{
	const auto found = _objects.find(spell);
	return found != _objects.end() && found->second != entt::null;
}

bool MagicShieldSystem::LostObject(entt::entity spell) const
{
	const auto found = _objects.find(spell);
	return found != _objects.end() && found->second == entt::null;
}

void MagicShieldSystem::ObjectDestroyed(entt::entity object)
{
	auto& registry = EntityRegistry();
	auto* shieldObject = registry.Valid(object) ? registry.TryGet<MagicShield>(object) : nullptr;
	if (shieldObject == nullptr)
	{
		return;
	}
	// Its miracle keeps no object and does not raise another, also a closed-down miracle whose dome fades. The reactions
	// to the strikes and to the fall stay with the miracle until it goes.
	if (const auto keeper = shieldObject->spell != entt::null ? shieldObject->spell : KeeperOf(object); keeper != entt::null)
	{
		_objects.insert_or_assign(keeper, entt::null);
		PassToMiracle(object, keeper);
	}
	shieldObject->spell = entt::null;
	Destroy(object, *shieldObject);
}

void MagicShieldSystem::Destroy(entt::entity object, MagicShield& shieldObject)
{
	auto& registry = EntityRegistry();
	if (const auto* dome = registry.TryGet<const ShieldDome>(object);
	    dome != nullptr && Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().Remove(dome->effect);
	}
	Strip(object, shieldObject);
	registry.Destroy(object);
	registry.SetDirty();
}

bool MagicShieldSystem::KeepsReactionOff(glm::vec3 watcher, glm::vec3 initiator) const
{
	auto& registry = EntityRegistry();
	if (!Locator::resources::has_value())
	{
		return false;
	}
	// Every shield's object is drawn from the solid shield's model, the spiritual one at its radius's scale
	const auto meshId = resources::HashIdentifier(MeshId::SpellSolidShield);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId))
	{
		return false;
	}
	const auto halfExtent = meshes.Handle(meshId)->GetBoundingBox().Size() * 0.5f;
	// What made the reaction is judged where it is now, at its height above the land
	const float initiatorAbove = initiator.y - LandHeight(initiator);
	bool kept = false;
	registry.Each<const MagicShield, const Transform>(
	    [&](entt::entity entity, const MagicShield& shield, const Transform& transform) {
		    if (kept)
		    {
			    return;
		    }
		    const auto* dome = registry.TryGet<const ShieldDome>(entity);
		    const float scale = dome != nullptr ? dome->solidScale : shield.radius * shield::k_DomeScalePerRadius;
		    const auto volume = shield::VolumeOf(halfExtent, scale);
		    const float across = glm::distance(glm::xz(transform.position), glm::xz(watcher));
		    if (!(volume.radius > across))
		    {
			    return;
		    }
		    const glm::vec3 shieldOnLand(transform.position.x, LandHeight(transform.position), transform.position.z);
		    const bool within =
		        dome != nullptr
		            ? shield::WithinPhysicalShield(volume, glm::xz(initiator) - glm::xz(transform.position), initiatorAbove)
		            : shield.spell != entt::null && shield::WithinSpiritualShield(shieldOnLand, shield.radius, initiator);
		    kept = !within;
	    });
	return kept;
}

std::optional<entt::entity> MagicShieldSystem::ShieldAt(glm::vec3 point) const
{
	if (!Locator::entitiesRegistry::has_value() || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	// A shield's reach is its object's, drawn from the solid shield's model, the spiritual one at its radius's scale
	const auto meshId = resources::HashIdentifier(MeshId::SpellSolidShield);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId))
	{
		return std::nullopt;
	}
	auto& registry = EntityRegistry();
	const auto halfExtent = meshes.Handle(meshId)->GetBoundingBox().Size() * 0.5f;
	std::optional<entt::entity> found;
	registry.Each<const MagicShield, const Transform>(
	    [&](entt::entity entity, const MagicShield& shield, const Transform& transform) {
		    if (found.has_value())
		    {
			    return;
		    }
		    // A dome that fades after its miracle closed down gives that miracle. A dome whose miracle has gone does not
		    // count.
		    const auto keeper = shield.spell != entt::null ? shield.spell : KeeperOf(entity);
		    if (keeper == entt::null)
		    {
			    return;
		    }
		    const auto* dome = registry.TryGet<const ShieldDome>(entity);
		    const float scale = dome != nullptr ? dome->solidScale : shield.radius * shield::k_DomeScalePerRadius;
		    if (gutils::GetDistanceInMetres(transform.position, point) < shield::VolumeOf(halfExtent, scale).radius)
		    {
			    found = keeper;
		    }
	    });
	return found;
}

void MagicShieldSystem::FollowSpellRadius(entt::entity spell, float radius)
{
	const auto known = _objects.find(spell);
	if (known == _objects.end() || !EntityRegistry().Valid(known->second))
	{
		return;
	}
	// A dome that has let go of its miracle keeps its reach
	if (auto* shieldObject = EntityRegistry().TryGet<MagicShield>(known->second);
	    shieldObject != nullptr && shieldObject->spell == spell)
	{
		shieldObject->radius = radius;
	}
}

void MagicShieldSystem::RemoveWithSpell(entt::entity spell)
{
	// The reactions that the miracle kept after the world destroyed its object go with it
	std::vector<uint32_t> kept;
	for (const auto& [id, reaction] : _reactions)
	{
		if (reaction.object == spell)
		{
			kept.push_back(id);
		}
	}
	// In the order of their numbers: the order of the map is different on each C++ library
	std::ranges::sort(kept);
	for (const auto id : kept)
	{
		RemoveReaction(id, true);
	}
	const auto known = _objects.find(spell);
	if (known == _objects.end())
	{
		return;
	}
	const auto object = known->second;
	_objects.erase(known);
	auto& registry = EntityRegistry();
	if (!registry.Valid(object))
	{
		return;
	}
	// The spiritual shield's object goes at once with its miracle. The dome fades away alone.
	Abandon(object, registry.Get<MagicShield>(object));
	registry.SetDirty();
}

std::vector<MagicShieldSystemInterface::Avoid> MagicShieldSystem::CreatureAvoids(PlayerNames creaturePlayer,
                                                                                 bool scripted) const
{
	std::vector<Avoid> avoid;
	if (!Locator::entitiesRegistry::has_value())
	{
		return avoid;
	}
	EntityRegistry().Each<const MagicShield, const Transform>([&](const MagicShield& shieldObject, const Transform& transform) {
		if (shield::CreatureMustAvoid(creaturePlayer, shieldObject.player, scripted))
		{
			avoid.push_back({.centre = glm::xz(transform.position), .radius = shieldObject.radius});
		}
	});
	return avoid;
}

std::vector<MagicShieldSystemInterface::DomeDraw> MagicShieldSystem::GetDomes(float fraction) const
{
	std::vector<DomeDraw> domes;
	if (!Locator::entitiesRegistry::has_value())
	{
		return domes;
	}
	EntityRegistry().Each<const ShieldDome, const Transform>([&](const ShieldDome& dome, const Transform& transform) {
		if (!dome.pose.drawn)
		{
			return;
		}
		const auto& from = dome.previous.drawn ? dome.previous : dome.pose;
		// The angle turns the short way round between turns
		float turn = dome.pose.angle - from.angle;
		if (turn > std::numbers::pi_v<float>)
		{
			turn -= k_TwoPi;
		}
		else if (turn < -std::numbers::pi_v<float>)
		{
			turn += k_TwoPi;
		}
		const float land = LandHeight(transform.position);
		domes.push_back({.mesh = dome.mesh,
		                 .position = {transform.position.x, land + from.height + ((dome.pose.height - from.height) * fraction),
		                              transform.position.z},
		                 .angle = from.angle + (turn * fraction),
		                 .scale = from.scale + ((dome.pose.scale - from.scale) * fraction)});
	});
	return domes;
}

std::optional<MagicShieldSystemInterface::DomePieces> MagicShieldSystem::DomeBreakUp(entt::entity object,
                                                                                     bool beforeDomeStep) const
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return std::nullopt;
	}
	const auto& registry = EntityRegistry();
	const auto* dome = registry.TryGet<const ShieldDome>(object);
	const auto* transform = registry.TryGet<const Transform>(object);
	if (dome == nullptr || transform == nullptr)
	{
		return std::nullopt;
	}
	const auto at = shield::DomeAtBreakUp(dome->shape, dome->state, dome->pose, dome->turns, dome->solidScale, beforeDomeStep,
	                                      k_TurnSeconds);
	if (!at.has_value())
	{
		return std::nullopt;
	}
	const glm::vec3 place(transform->position.x, LandHeight(transform->position), transform->position.z);
	return DomePieces {.mesh = dome->mesh, .model = shield::DomeBreakUpModel(place, *at)};
}

void MagicShieldSystem::SaveState(reflection::BinaryWriter& out) const
{
	reflection::Save(out, _objects);
	reflection::Save(out, _reactions);
	reflection::Save(out, _cursor);
}

bool MagicShieldSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _objects);
	reflection::Load(in, _reactions);
	reflection::Load(in, _cursor);
	return !in.Failed();
}

void MagicShieldSystem::Reset()
{
	_objects.clear();
	_reactions.clear();
	_cursor = 0;
}
