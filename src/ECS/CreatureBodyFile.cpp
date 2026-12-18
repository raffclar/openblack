/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureBodyFile.h"

#include <vector>

#include <glm/vec3.hpp>

#include "3D/CreatureBody.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/CreatureTallies.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureOwnValueRule.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

creature_mind_body::Body creature_body_file::Capture(const Registry& registry, entt::entity creature)
{
	creature_mind_body::Body body;
	if (const auto* self = registry.TryGet<const Creature>(creature))
	{
		body.species = self->species;
		body.alignment = self->alignment;
		body.strength = self->strength;
		body.size = self->size;
		body.fatness = self->fatness;
		body.shownFatness = self->fatness;
		body.bornWith = self->bornWith;
		body.environmentMap = self->environmentMap;
		body.magicMushroomsEaten = self->magicMushroomsEaten;
	}
	if (const auto* morph = registry.TryGet<const CreatureMorph>(creature))
	{
		body.shownFatness = morph->shownFatness;
	}
	if (const auto* needs = registry.TryGet<const CreatureNeeds>(creature))
	{
		if (needs->started)
		{
			body.needs = creature_physiology::Keep(needs->needs);
		}
		else if (needs->kept.has_value())
		{
			body.needs = needs->kept;
		}
	}
	if (const auto* tattoos = registry.TryGet<const CreatureTattoos>(creature))
	{
		body.tattoos = tattoos->slots;
		body.tattooPictures = tattoos->pictures;
	}
	if (const auto* marks = registry.TryGet<const CreatureMarks>(creature))
	{
		body.wounds = marks->marks.wounds;
		body.blood = marks->marks.blood;
	}
	// A creature that has not yet counted a thing has the counts 0
	creature_mind_body::LifeCounts counts;
	if (const auto* tallies = registry.TryGet<const CreatureTallies>(creature))
	{
		counts.peopleKilled = tallies->meals.peopleKilled;
		counts.animalsKilled = tallies->meals.animalsKilled;
		counts.creaturesKilled = tallies->meals.creaturesKilled;
		counts.poos = tallies->poos;
	}
	if (const auto* record = registry.TryGet<const CreatureFightRecord>(creature))
	{
		counts.battlesFought = record->fights;
		counts.battlesWon = record->wins;
	}
	body.counts = counts;
	return body;
}

void creature_body_file::TakeSpecies(Registry& registry, entt::entity creature, CreatureType species)
{
	auto* self = registry.TryGet<Creature>(creature);
	if (self == nullptr || self->species == species)
	{
		return;
	}
	if (Locator::creatureArtSystem::has_value())
	{
		Locator::creatureArtSystem::value().AskFor(species);
	}
	self->species = species;
	self->bornWith = archetypes::CreatureArchetype::SpeciesBornWith(species);
	registry.AssignOrReplace<Mesh>(creature, creature::GetIdFromType(species, creature::CreatureBody::Appearance::Base));
	// The pose, the skin and the hair of the old mesh do not fit the new mesh
	registry.AssignOrReplace<CreatureAnimation>(creature);
	registry.AssignOrReplace<CreatureSkin>(creature);
	registry.AssignOrReplace<CreatureHair>(creature);
	if (auto* morph = registry.TryGet<CreatureMorph>(creature))
	{
		++morph->revision;
	}
	if (auto* transform = registry.TryGet<Transform>(creature))
	{
		transform->scale = glm::vec3(archetypes::CreatureArchetype::DrawnScale(species, components::ShownSize(*self)));
	}
}

void creature_body_file::Apply(Registry& registry, entt::entity creature, const creature_mind_body::Body& body)
{
	if (auto* self = registry.TryGet<Creature>(creature))
	{
		const auto rule = CreatureOwnValueRule();
		// The load does not change the pending alignment. A file older than version 11 has no alignment, and its load
		// sets the alignment to 0 also while a spell is on. A nice spell, else a nasty spell, keeps the file's value as
		// it is, and the spell puts it back at its end. With no spell on, the load holds the value to -1..1.
		// In Creature Isle, a spell that waits for its delay does not keep a value. This is also true for the size and the
		// strength.
		if (!body.alignment.has_value())
		{
			self->alignment = 0.0f;
		}
		else
		{
			const float alignment = body.fileAlignment.value_or(*body.alignment);
			auto* spells = registry.TryGet<CreatureSpells>(creature);
			if (spells != nullptr && creature_spells::CountsAsOn(spells->spells, creature_spells::Spell::Nice, rule))
			{
				spells->spells[creature_spells::Spell::Nice].before = alignment;
			}
			else if (spells != nullptr && creature_spells::CountsAsOn(spells->spells, creature_spells::Spell::Nasty, rule))
			{
				spells->spells[creature_spells::Spell::Nasty].before = alignment;
			}
			else
			{
				self->alignment = creature_mind_body::AlignmentFromFile(alignment);
			}
		}
		// The file's size and strength go to the creature's own values. While a spell of that kind is on, the spell
		// keeps the file's value, and the creature keeps the size or the strength that the spell gave it.
		auto* spells = registry.TryGet<CreatureSpells>(creature);
		if (spells != nullptr)
		{
			creature_spells::SetOwnStrength(spells->spells, self->strength, body.strength, rule);
		}
		else
		{
			self->strength = body.strength;
		}
		self->fatness = body.fatness;
		if (body.bornWith.has_value())
		{
			self->bornWith = *body.bornWith;
		}
		if (body.environmentMap.has_value())
		{
			self->environmentMap = *body.environmentMap;
		}
		if (body.magicMushroomsEaten.has_value())
		{
			self->magicMushroomsEaten = *body.magicMushroomsEaten;
		}
		if (body.size.has_value() && spells != nullptr)
		{
			creature_spells::SetOwnSize(spells->spells, self->size, *body.size, rule);
		}
		else if (body.size.has_value())
		{
			self->size = *body.size;
		}
		// The loaded mind shows the body at its size now at once. This size is not the size that the body showed at
		// the save: the step at the start of the next turn of the creature sets the shown size again.
		components::ShowAtSize(*self, self->size);
		if (auto* transform = registry.TryGet<Transform>(creature))
		{
			transform->scale =
			    glm::vec3(archetypes::CreatureArchetype::DrawnScale(self->species, components::ShownSize(*self)));
		}
	}
	if (auto* morph = registry.TryGet<CreatureMorph>(creature))
	{
		morph->shownFatness = body.shownFatness;
		// The load of a mind file gives the body its looks two times: after the body and after the whole mind. So the
		// shown fatness moves two steps.
		archetypes::CreatureArchetype::TakeLooks(registry, creature);
		archetypes::CreatureArchetype::TakeLooks(registry, creature);
		++morph->revision;
		// The load paints the skin and the hair of a creature of a player with the evil to good target
		if (const auto* owner = registry.TryGet<const Creature>(creature);
		    owner != nullptr && owner->owner != PlayerNames::NEUTRAL)
		{
			archetypes::CreatureArchetype::PaintWithTarget(registry, creature);
		}
	}
	if (auto* needs = registry.TryGet<CreatureNeeds>(creature); needs != nullptr && body.needs.has_value())
	{
		if (needs->started)
		{
			creature_physiology::TakeUp(needs->needs, *body.needs);
		}
		else
		{
			needs->kept = body.needs;
		}
	}
	if (auto* tattoos = registry.TryGet<CreatureTattoos>(creature); tattoos != nullptr && body.tattoos.has_value())
	{
		tattoos->slots = *body.tattoos;
		tattoos->pictures = body.tattooPictures.value_or(std::vector<uint8_t> {});
		// A creature of a player makes the player's masks again from the designs that the game ships with
		const auto* owner = registry.TryGet<const Creature>(creature);
		if (owner != nullptr && owner->owner != PlayerNames::NEUTRAL && Locator::creatureSkinSystem::has_value())
		{
			Locator::creatureSkinSystem::value().RemakeTattooMasks(creature, creature_tattoo::Sheet::Shipped);
		}
		++tattoos->revision;
	}
	if (auto* marks = registry.TryGet<CreatureMarks>(creature))
	{
		// The healing counted since the marks last aged isn't kept
		marks->marks = {.wounds = body.wounds, .blood = body.blood, .counts = 0};
		++marks->revision;
	}
	if (body.counts.has_value())
	{
		// A creature with no tallies or no fight record has the counts 0, so only a count above 0 needs one
		const auto& counts = *body.counts;
		auto* tallies = registry.TryGet<CreatureTallies>(creature);
		if (tallies == nullptr &&
		    (counts.peopleKilled != 0 || counts.animalsKilled != 0 || counts.creaturesKilled != 0 || counts.poos != 0))
		{
			tallies = &registry.Assign<CreatureTallies>(creature);
		}
		if (tallies != nullptr)
		{
			tallies->meals.peopleKilled = counts.peopleKilled;
			tallies->meals.animalsKilled = counts.animalsKilled;
			tallies->meals.creaturesKilled = counts.creaturesKilled;
			tallies->poos = counts.poos;
		}
		auto* record = registry.TryGet<CreatureFightRecord>(creature);
		if (record == nullptr && (counts.battlesFought != 0 || counts.battlesWon != 0))
		{
			record = &registry.Assign<CreatureFightRecord>(creature);
		}
		if (record != nullptr)
		{
			record->fights = counts.battlesFought;
			record->wins = counts.battlesWon;
		}
	}
}

void creature_body_file::TakeUpSwappedMind(Registry& registry, entt::entity creature,
                                           const std::optional<creature_mind_body::Body>& body, const OwnBody& own)
{
	if (body.has_value())
	{
		// The body keeps its own size. The alignment is the other mind's, so the load paints with it.
		auto loaded = *body;
		loaded.size = own.size;
		Apply(registry, creature, loaded);
	}
	if (auto* self = registry.TryGet<Creature>(creature))
	{
		self->name = own.name;
		self->size = own.size;
		self->alignment = own.alignment;
		self->pendingAlignment = own.pendingAlignment;
	}
	// The body takes its looks with its own alignment, then one morph step paints again if the target moved far enough
	archetypes::CreatureArchetype::TakeLooks(registry, creature);
	archetypes::CreatureArchetype::MorphStep(registry, creature);
}
