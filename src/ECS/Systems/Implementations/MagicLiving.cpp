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

#include "MagicLiving.h"

#include <cmath>

#include <algorithm>

#include <entt/entity/entity.hpp>

#include "3D/CreatureBody.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Animals/BirdRules.h"
#include "Common/GameRandom.h"
#include "Common/X87Vector.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureMarks.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Indestructible.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Poisoned.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/CreatureScars.h"
#include "ECS/Map.h"
#include "ECS/PosedModel.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/FightTranscriptNote.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Magic/HealTargets.h"
#include "Magic/MapSpiral.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/ScriptPropertyRules.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// Blocking in a fight, a creature takes this share of a miracle
constexpr float k_BlockedEffectShare = 0.1f;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

/// The kinds of effect whose weights against a creature change how nice it finds the caster, those it is given at all
constexpr std::array<magic::EffectKind, 4> k_OpinionKinds {magic::EffectKind::Burn, magic::EffectKind::Crush,
                                                           magic::EffectKind::Hit, magic::EffectKind::Heal};
} // namespace

const GObjectInfo* magic_living::InfoOf(entt::entity entity)
{
	const auto& registry = EntityRegistry();
	if (!Locator::infoConstants::has_value() || !registry.Valid(entity))
	{
		return nullptr;
	}
	const auto& info = Locator::infoConstants::value();
	if (const auto* creature = registry.TryGet<const Creature>(entity))
	{
		// In Creature Isle, the chicken and the crocodile have rows after the rows of the info struct
		const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
		return info::CreatureRowIn(info, extras, creature::InfoRow(creature->species));
	}
	if (const auto* villager = registry.TryGet<const Villager>(entity))
	{
		return GVillagerInfo::FindRow(RowOf(*villager, GVillagerInfo::Find));
	}
	if (const auto* animal = registry.TryGet<const Animal>(entity))
	{
		const auto kind = static_cast<size_t>(animal->type);
		return kind < info.animal.size() ? &info.animal.at(kind) : nullptr;
	}
	return nullptr;
}

std::optional<float> magic_living::LifeOf(entt::entity entity)
{
	const auto& registry = EntityRegistry();
	if (!registry.Valid(entity))
	{
		return std::nullopt;
	}
	if (const auto* needs = registry.TryGet<const CreatureNeeds>(entity))
	{
		return needs->needs.life;
	}
	if (const auto* villager = registry.TryGet<const Villager>(entity))
	{
		return villager->life;
	}
	if (const auto* animal = registry.TryGet<const Animal>(entity))
	{
		return animal->life;
	}
	return std::nullopt;
}

void magic_living::SetLife(entt::entity entity, float life)
{
	auto& registry = EntityRegistry();
	if (auto* needs = registry.TryGet<CreatureNeeds>(entity))
	{
		// The life of a creature takes the value as it is, also below 0. A creature that a script holds in a cutscene, or
		// an indestructible creature, keeps its life when the value is nearly no life.
		if (script::property_rules::CanSetLife(life, ecs::world_objects::HeldDuringCutscene(entity),
		                                       registry.AllOf<Indestructible>(entity)))
		{
			needs->needs.life = life;
		}
		return;
	}
	life = std::clamp(life, 0.0f, 1.0f);
	if (auto* villager = registry.TryGet<Villager>(entity))
	{
		const float before = ecs::world_objects::LifeOf(entity);
		villager->life = life;
		ecs::world_objects::CountInjury(entity, before, life);
	}
	else if (auto* animal = registry.TryGet<Animal>(entity))
	{
		animal->life = life;
	}
}

bool magic_living::IsDead(entt::entity entity)
{
	const auto& registry = EntityRegistry();
	if (registry.AnyOf<Creature>(entity))
	{
		return false;
	}
	const auto life = LifeOf(entity);
	return life.has_value() && !(*life > 0.0f);
}

bool magic_living::CanBeHealedByHeal(entt::entity entity)
{
	const auto& registry = EntityRegistry();
	if (!registry.Valid(entity))
	{
		return false;
	}
	if (registry.AnyOf<Creature>(entity))
	{
		return true;
	}
	if (const auto* animal = registry.TryGet<const Animal>(entity);
	    animal != nullptr && !animals::birds::TheHealHeals(animal->type))
	{
		return false;
	}
	return registry.AnyOf<Villager, Animal>(entity) && !IsDead(entity);
}

std::vector<entt::entity> magic_living::HealTargets(const map_coords::MapCoords& place, float radius, size_t maximum)
{
	if (!Locator::entitiesMap::has_value())
	{
		return {};
	}
	const auto& registry = EntityRegistry();
	const auto& map = Locator::entitiesMap::value();
	// The things that move in each cell, as the map keeps them: whoever came into the cell last first
	std::vector<magic::HealCandidate> inCell;
	return magic::FindHealTargets(place, radius, maximum, [&](glm::ivec2 cell) -> std::span<const magic::HealCandidate> {
		inCell.clear();
		if (!map_coords::InBounds(cell))
		{
			return {};
		}
		for (const auto entity : map.GetMobileInGridCell(ecs::MapInterface::CellId(cell)))
		{
			if (!registry.Valid(entity))
			{
				continue;
			}
			if (!registry.AllOf<Transform>(entity))
			{
				continue;
			}
			inCell.push_back({.entity = entity,
			                  .place = ecs::thing_map_place::Of(registry, entity),
			                  .living = registry.AnyOf<Villager, Animal, Creature>(entity),
			                  .healable = CanBeHealedByHeal(entity)});
		}
		return inCell;
	});
}

magic::EffectDefence magic_living::DefenceOf(entt::entity entity)
{
	const auto* info = InfoOf(entity);
	if (info == nullptr)
	{
		return {};
	}
	const auto defence = magic::EffectDefence::From(*info);
	const auto* creature = EntityRegistry().TryGet<const Creature>(entity);
	return creature != nullptr ? magic::CreatureDefence(defence, ShownSize(*creature)) : defence;
}

namespace
{
/// The burn of an effect heats the creature each time that the game finds the harm of the effect. Water cools it.
void Heat(entt::entity entity, const magic::EffectValues& values, const magic::EffectSource& source)
{
	const float burn = values[magic::EffectKind::Burn];
	if (burn != 0.0f && Locator::fireSystem::has_value())
	{
		Locator::fireSystem::value().ApplyBurn(entity, burn, source.player);
	}
}

/// A heal mends a creature's cuts and scars as though so much time had passed
void HealMarks(entt::entity entity, float heal)
{
	if (heal > 0.0f && Locator::creatureSkinSystem::has_value())
	{
		Locator::creatureSkinSystem::value().Heal(
		    entity, static_cast<uint32_t>(heal * static_cast<float>(creature_marks::k_HealEffectCounts)));
	}
}

/// How nice a creature finds a creature whose miracle reached it (itself too) changes, by how its burn, crush, hit and heal
/// weigh against a creature, no more often than every minute. The clock is the same clock that a creature leashed to it
/// uses to change how nice the two find each other.
void ChangeOpinion(entt::entity entity, const magic::EffectValues& values, const magic::EffectSource& source)
{
	auto& registry = EntityRegistry();
	auto* mind = registry.TryGet<CreatureMindState>(entity);
	if (mind == nullptr || source.casterCreature == entt::null || !registry.Valid(source.casterCreature) ||
	    !registry.AllOf<Creature>(source.casterCreature) || !Locator::infoConstants::has_value())
	{
		return;
	}
	const uint32_t turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	if (!creature_leash::AttitudeDue(mind->leash.attitudeTurn, turn))
	{
		return;
	}
	mind->leash.attitudeTurn = turn;
	const auto& table = Locator::infoConstants::value().alignment;
	float change = 0.0f;
	for (const auto kind : k_OpinionKinds)
	{
		const auto row = static_cast<size_t>(kind);
		if (row < table.size() && values[kind] > 0.0f)
		{
			change += values[kind] * table.at(row).creature;
		}
	}
	mind->leash.attitudes.push_back({.creature = static_cast<uint32_t>(source.casterCreature), .change = change});
}

/// The line from where a blow or burn came to the creature's groin marks its skin where it first meets the body: a
/// cut, deep for a hard blow, or a burn's scar, further along its row the harder it was. The synced draw is made also
/// when the body has no pose, but then nothing is marked.
void Scar(entt::entity entity, glm::vec3 from, glm::vec3 groin, bool posed, uint8_t kind, float harm)
{
	const auto direction = groin - from;
	// The squares add z, y, then x
	if (!(x87::Dot<x87::SumOrder::Zyx>(direction, direction) > creature_marks::scar::k_LeastReachSquared) ||
	    !Locator::gameRandom::has_value())
	{
		return;
	}
	const auto column = creature_marks::scar::Column(Locator::gameRandom::value().GameRand(5), harm);
	if (posed)
	{
		ecs::creature_scars::MarkAlong(entity, from, direction, kind, column);
	}
}

/// Hurt by an effect out of a fight, a creature is frightened and angered by it, unless its own player applied it, and
/// it is cut where a crushing effect came from, or now and then scarred by a burning one, about its groin
void CutAndScarred(entt::entity entity, float damage, const magic::EffectValues& values, const magic::EffectSource& source)
{
	auto& registry = EntityRegistry();
	const auto* creature = registry.TryGet<const Creature>(entity);
	if (creature == nullptr)
	{
		return;
	}
	const float harm = std::clamp(damage, 0.0f, 1.0f);
	// Only its own player, when the player applied the effect themself, spares the creature this. A thing that applied
	// it never does, also a spell icon of its own player, and nor does an effect that nothing applied.
	auto* mind = registry.TryGet<CreatureMindState>(entity);
	if (mind != nullptr && mind->desires.has_value() && !magic::AppliedByOwnPlayer(source, creature->owner))
	{
		creature_desires::ChangeSource(*mind->desires, creature_desires::sources::k_FearFromDamage, harm);
		creature_desires::ChangeSource(*mind->desires, creature_desires::sources::k_AngerFromDamage, harm);
	}
	if (!(harm > 0.0f) || !Locator::gameRandom::has_value())
	{
		return;
	}
	// The synced draws are made whether or not the posed body can be marked: without it they are drawn about where the
	// creature stands, and nothing is marked
	const auto posedGroin = ecs::creature_scars::GroinOf(entity);
	const auto* standing = registry.TryGet<const Transform>(entity);
	const glm::vec3 groin = posedGroin.value_or(standing != nullptr ? standing->position : glm::vec3(0.0f));
	const bool posed = posedGroin.has_value();
	const float reach = ShownSize(*creature) * creature_marks::scar::k_BurnReachPerSize;
	auto& random = Locator::gameRandom::value();
	if (values[magic::EffectKind::Burn] < values[magic::EffectKind::Crush])
	{
		// A crush comes from the centre of the body that struck. Only a blow gives the effect a place: a miracle's crush
		// comes from the corner of the map, at the land's height there.
		const float cornerHeight =
		    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(glm::vec2(0.0f)) : 0.0f;
		const auto from = source.point.value_or(glm::vec3(0.0f, cornerHeight, 0.0f));
		Scar(entity, from, groin, posed, creature_marks::scar::BlowKind(harm), harm);
		return;
	}
	const auto kind = creature_marks::scar::BurnKind(random.GameRand(3));
	const auto* marks = registry.TryGet<const CreatureMarks>(entity);
	if (random.GameRand(creature_marks::scar::BurnChance(marks != nullptr ? marks->marks.wounds.size() : 0)) != 0)
	{
		return;
	}
	const auto from =
	    creature_marks::scar::BurnFrom(groin, reach, [&random](float limit) { return random.GameFloatRand(limit); });
	Scar(entity, from, groin, posed, kind, harm);
}
} // namespace

bool magic_living::TakesEffectItsOwnWay(entt::entity entity, magic::EffectValues& values, const magic::EffectSource& source)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(entity) || !registry.AnyOf<Creature>(entity))
	{
		return false;
	}
	// The game finds the harm first, and this heats the creature, also when the creature then keeps the effect out
	Heat(entity, values, source);
	const auto defence = DefenceOf(entity);
	const float damage = magic::DamageFrom(values, defence);
	const bool self = source.casterCreature == entity;
	// A creature's own miracle never harms it
	if (damage > 0.0f && self)
	{
		return true;
	}
	auto* fighting = registry.TryGet<CreatureFighting>(entity);
	const bool inDuel = fighting != nullptr && fighting->stage == CreatureFighting::Stage::Duel;
	// In a fight a miracle that does no harm, such as a heal, reaches it only from itself, or from its own player when
	// the player applied it themself
	const bool ownPlayers = magic::AppliedByOwnPlayer(source, registry.Get<const Creature>(entity).owner);
	if (damage <= 0.0f && !self && inDuel && !ownPlayers)
	{
		fight_transcript::Note(entity, "miracle_hit", [&] {
			return fight_transcript::Fields {
			    {"creature", fight_transcript::Id(entity)},
			    {"magic_type", source.magicType.has_value() ? static_cast<int64_t>(*source.magicType) : int64_t {-1}},
			    {"caster_creature", fight_transcript::Id(source.casterCreature)},
			    {"player", static_cast<int32_t>(source.player)},
			    {"outcome", "kept_out"},
			    {"why", "harmless_from_another"}};
		});
		return true;
	}
	if (!inDuel)
	{
		// The cuts and scars find the harm again, and the heat goes on the creature a second time. The life takes the
		// third heat.
		Heat(entity, values, source);
		CutAndScarred(entity, damage, values, source);
		return false;
	}
	// A thing striking a fighting creature in the physics is neither a blow of the fight nor taken from its life; as
	// after any effect, a heal in it still mends its marks and its opinion of a creature behind it still changes
	if (source.blow)
	{
		HealMarks(entity, magic::HealFrom(values, defence));
		ChangeOpinion(entity, values, source);
		return true;
	}
	// In a fight it takes the miracle as a blow; it reels, a heal gives back the health it fights with, and harm takes it,
	// which can knock it out. Its life is untouched. While it blocks, the heal is a tenth, but the harm found before the
	// block stays full. The effect stays a tenth for all the things that it reaches after this creature.
	auto& taken = values;
	const bool blocking = Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsBlocking(entity);
	if (blocking)
	{
		std::ranges::for_each(taken.numbers, [](float& number) { number *= k_BlockedEffectShare; });
	}
	if (Locator::creatureFightSystem::has_value())
	{
		Locator::creatureFightSystem::value().Recoil(entity);
	}
	const float heal = magic::HealFrom(taken, defence);
	const auto healthBefore = fighting->fighter.health;
	const auto hitIndex = fight_transcript::Note(entity, "miracle_hit", [&] {
		return fight_transcript::Fields {
		    {"creature", fight_transcript::Id(entity)},
		    {"magic_type", source.magicType.has_value() ? static_cast<int64_t>(*source.magicType) : int64_t {-1}},
		    {"caster_creature", fight_transcript::Id(source.casterCreature)},
		    {"player", static_cast<int32_t>(source.player)},
		    {"outcome", blocking ? "blocked" : "hit"},
		    {"blocked_share", blocking ? k_BlockedEffectShare : 1.0f},
		    {"damage", damage},
		    {"heal", heal},
		    {"raw_damage", magic::DamageFrom(values, magic::EffectDefence {})}};
	});
	if (heal > 0.0f)
	{
		HealMarks(entity, heal);
		fighting->fighter.health = std::clamp(fighting->fighter.health + heal, 0.0f, 1.0f);
	}
	if (damage > 0.0f)
	{
		fighting->fighter.health -= damage;
	}
	if (fighting->fighter.health != healthBefore)
	{
		fight_transcript::Note(
		    entity, "level",
		    [&] {
			    return fight_transcript::Fields {{"creature", fight_transcript::Id(entity)},
			                                     {"level", "health"},
			                                     {"before", healthBefore},
			                                     {"after", fighting->fighter.health},
			                                     {"change", fighting->fighter.health - healthBefore},
			                                     {"why", "miracle"}};
		    },
		    hitIndex);
	}
	if (damage > 0.0f)
	{
		// In Creature Isle, a script can hold the end of the fight: the creature fights on with no fight health
		if (fighting->fighter.health <= 0.0f && Locator::creatureFightSystem::has_value() &&
		    !Locator::creatureFightSystem::value().FightLocked())
		{
			Locator::creatureFightSystem::value().KnockOut(entity);
		}
	}
	// As out of a fight, the heal mends its marks, and its opinion of a creature that cast it changes
	HealMarks(entity, heal);
	ChangeOpinion(entity, taken, source);
	return true;
}

void magic_living::AfterEffect(entt::entity entity, const magic::EffectValues& values, const magic::EffectSource& source)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(entity) || !registry.AnyOf<Creature>(entity))
	{
		return;
	}
	HealMarks(entity, magic::HealFrom(values, DefenceOf(entity)));
	ChangeOpinion(entity, values, source);
}

void magic_living::CurePoison(entt::entity entity)
{
	auto& registry = EntityRegistry();
	if (registry.Valid(entity))
	{
		registry.Remove<Poisoned>(entity);
	}
}
