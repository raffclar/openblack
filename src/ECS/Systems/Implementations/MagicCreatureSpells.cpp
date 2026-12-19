/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The creature spells in the game: who they may be cast on, how a creature takes one, and what each does to it turn by
// turn. A creature takes a spell two seconds after it is cast; the spell eases over it, holds, and eases off again,
// putting the creature back as it was unless a script has turned that off.

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <array>
#include <chrono>
#include <string>

#include <entt/entity/entity.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "Camera/Camera.h"
#include "Creature/CreatureAudio.h"
#include "Creature/CreatureHelp.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureSpellCasting.h"
#include "Creature/CreatureSpellMind.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/HandMotion.h"
#include "Magic/MagicTables.h"
#include "MagicSystem.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The advisor tells of a spell taking hold of the player's creature, and of it wearing off
void TellSpellHelp(entt::entity creature, const creature_spells::TurnEvent& event)
{
	using creature_spells::Event;
	if (!Locator::creatureHelpSystem::has_value() || (event.event != Event::Start && event.event != Event::Finish))
	{
		return;
	}
	Locator::creatureHelpSystem::value().Raise(
	    creature, creature_help::SpellMessage(event.event == Event::Start, static_cast<uint32_t>(event.spell)));
}

constexpr float k_TurnSeconds = std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
constexpr float k_TurnsPerSecond = 1.0f / k_TurnSeconds;
/// The spells' sound bank, which a creature spell's own sound is played from
constexpr std::string_view k_SpellSoundBank = "spells.sad";

/// A creature of size 1 is about this tall
constexpr float k_HeightOfSizeOne = 15.0f;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

/// The least a creature's desires are wanted while another is made dominant, by its species
float DesireFloorOf(entt::entity entity)
{
	const auto* creature = EntityRegistry().TryGet<const Creature>(entity);
	if (creature == nullptr || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	const auto& species = Locator::infoConstants::value().creature;
	const auto row = creature::InfoRow(creature->species);
	return row < species.size() ? species.at(row).desireFloor : 0.0f;
}

/// A mood that wears off clears its cheat by the rule of creature_spell_mind::MoodEndClearsCheat. The rule uses the leash
/// that the player picked last, also when no leash is on the creature.
void ClearCheat(entt::entity entity, CreatureSpells& component, creature_desires::Desires& desires)
{
	const auto& registry = EntityRegistry();
	const auto* creature = registry.TryGet<const Creature>(entity);
	const auto* leashes = registry.TryGet<const CreatureLeash>(entity);
	const bool hasPlayer = creature != nullptr && creature->owner != PlayerNames::NEUTRAL;
	if (!creature_spell_mind::MoodEndClearsCheat(hasPlayer, leashes != nullptr ? leashes->selected : LeashType::Rope))
	{
		return;
	}
	if (component.cheat.has_value())
	{
		creature_spell_mind::ClearCheatDominance(desires);
	}
	component.cheat.reset();
}
} // namespace

float CreatureSpellCaster::MaintainSpell(float amount)
{
	auto& registry = EntityRegistry();
	auto* creature = registry.Valid(_creature) ? registry.TryGet<Creature>(_creature) : nullptr;
	auto* needs = creature != nullptr ? registry.TryGet<CreatureNeeds>(_creature) : nullptr;
	if (needs == nullptr || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	const auto& info = Locator::infoConstants::value();
	const auto row = creature::InfoRow(creature->species);
	if (row >= info.creature.size())
	{
		return 0.0f;
	}
	const auto& species = info.creature.at(row);
	const creature_spell_casting::Rates rates {.chantsPerEnergy = species.chantsPerEnergy,
	                                           .energyFloor = species.spellEnergyFloor,
	                                           .sizeFactor = species.spellSizeFactor};
	creature_spell_casting::Body body {.size = ShownSize(*creature),
	                                   .strength = creature->strength,
	                                   .energy = needs->needs.energy,
	                                   .exhaustion = needs->needs.exhaustion};
	// Each magic type's share of the energy it costs
	const auto* known = magic::GetKnownAboutEntry(info, _type);
	const float share = known != nullptr ? known->energyShare : 0.0f;
	const float paid = creature_spell_casting::MaintainSpell(body, rates, amount, share);
	needs->needs.energy = body.energy;
	needs->needs.exhaustion = body.exhaustion;
	return paid;
}

bool MagicSystem::CanCastOn(MagicType type, entt::entity target) const
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(target))
	{
		return false;
	}
	// The creature spells are cast on creatures only, and not on one with too many spells waiting
	if (magic::ClassOf(type) == magic::SpellClass::Creature)
	{
		if (!registry.AllOf<Creature>(target) || !creature_spells::SpellOf(type).has_value())
		{
			return false;
		}
		const auto* spells = registry.TryGet<const CreatureSpells>(target);
		return spells == nullptr || !spells->spells.QueueFull();
	}
	return true;
}

void MagicSystem::AddAntiSpellShield(entt::entity creature, CreatureAntiSpell& anti, bool strong)
{
	// The frames show a new shield, and a flash, for each count that goes up
	++anti.shields;
	if (!strong)
	{
		return;
	}
	++anti.flashes;
	// The flash shakes the camera when the camera is within 50 of the creature: at full strength, for 800 ms, along all
	// three axes
	constexpr float k_ShakeRadius = 50.0f;
	constexpr float k_ShakeStrength = 1.0f;
	constexpr int32_t k_ShakeMs = 800;
	const auto* transform = EntityRegistry().TryGet<const Transform>(creature);
	if (transform != nullptr && Locator::explosionSystem::has_value())
	{
		Locator::explosionSystem::value().AddShake(transform->position, k_ShakeRadius, k_ShakeStrength, k_ShakeMs, false);
	}
}

void MagicSystem::ReceiveCreatureSpell(entt::entity creature, entt::entity miracle, Spell& spell)
{
	auto& registry = EntityRegistry();
	const auto which = creature_spells::SpellOf(spell.magicType);
	if (!which.has_value() || !registry.AllOf<Creature>(creature))
	{
		return;
	}
	// In Creature Isle, a creature under the Anti-Spell refuses the spell. The miracle keeps no time limit, as when the
	// creature takes it. The shield flashes over the creature again.
	if (auto* anti = registry.TryGet<CreatureAntiSpell>(creature); anti != nullptr)
	{
		spell.duration = magic::k_NoTimeLimit;
		AddAntiSpellShield(creature, *anti, true);
		return;
	}
	auto* component = registry.TryGet<CreatureSpells>(creature);
	if (component == nullptr)
	{
		component = &registry.Assign<CreatureSpells>(creature);
	}
	component->spells.startDelayTurns = creature_spells::TurnsOf(creature_spells::k_StartDelaySeconds, k_TurnsPerSecond);
	// The creature holds the spell for the miracle's time, made longer by the caster's tribal power; the miracle itself
	// then runs until the creature lets it go
	const float seconds = spell.duration > 0.0f ? spell.duration * TribalPower(spell) : spell.duration;
	const auto result = creature_spells::Receive(component->spells, *which,
	                                             creature_spells::HoldTurnsOf(seconds, k_TurnsPerSecond), miracle, seconds);
	spell.duration = magic::k_NoTimeLimit;
	if (result.replaced != entt::null && result.replaced != miracle)
	{
		CloseDown(result.replaced);
	}
}

void MagicSystem::PourPhialTurn(entt::entity entity, const Spell& spell)
{
	// The miracle starts the pour in its turn, one time, while the hand of this computer holds its phial
	auto& registry = EntityRegistry();
	const auto held = HeldOf(OwnPlayer());
	const bool hasCreature = spell.target != entt::null && registry.Valid(spell.target);
	if (!magic::PoursPhial({.pouredBefore = _pouredSpell == entity,
	                        .hasCreature = hasCreature,
	                        .hasSeed = spell.seed != entt::null,
	                        .castOfThisComputer = magic::spells::IsCastOfThisComputer(spell, OwnPlayer()),
	                        .handHoldsSeed = held.has_value() && *held == spell.seed}))
	{
		return;
	}
	_pouredSpell = entity;
	const auto* body = registry.TryGet<const Creature>(spell.target);
	const float height = body != nullptr ? ShownSize(*body) * k_HeightOfSizeOne : k_HeightOfSizeOne;
	magic::StartPour(_pour, magic::PhialPour(height), _hand.handPosition);
	_pourCreature = spell.target;
}

magic::PourPose MagicSystem::GetHandPour(float fraction) const
{
	// The pour of a phial keeps the hand at the head of its creature, as the frame draws the creature
	std::optional<glm::vec3> head;
	if (_pour.active && _pourCreature != entt::null && EntityRegistry().Valid(_pourCreature) &&
	    Locator::creatureAnimationSystem::has_value())
	{
		head = Locator::creatureAnimationSystem::value().DrawnHeadOf(_pourCreature);
	}
	return magic::PourPoseAt(_pour, fraction, head);
}

void MagicSystem::StopHandGrain(const Spell& spell)
{
	// Any miracle the hand of this computer cast stops the hand's pour as it closes down, whatever is pouring
	if (magic::spells::IsCastOfThisComputer(spell, OwnPlayer()) && _pour.active)
	{
		magic::StopPour(_pour);
	}
}

void MagicSystem::ProcessCreatureSpells()
{
	auto& registry = EntityRegistry();
	std::array<creature_spells::Timing, creature_spells::k_SpellCount> timings {};
	for (size_t i = 0; i < timings.size(); ++i)
	{
		const auto type = static_cast<MagicType>(static_cast<size_t>(MagicType::CreatureSpellFreeze) + i);
		if (const auto* info = magic::GetMagicInfoAs<GMagicCreatureSpellInfo>(Info(), type))
		{
			timings.at(i) = {.startSeconds = info->startTransitionDuration, .finishSeconds = info->finishTransitionDuration};
		}
	}
	std::vector<entt::entity> creatures;
	registry.Each<const CreatureSpells>([&](entt::entity entity, const CreatureSpells&) { creatures.push_back(entity); });
	for (const auto entity : creatures)
	{
		auto& component = registry.Get<CreatureSpells>(entity);
		// A spell whose miracle has gone wears off early
		for (auto& slot : component.spells.slots)
		{
			if (slot.phase != creature_spells::Phase::Off && slot.miracle != entt::null && FindSpell(slot.miracle) == nullptr)
			{
				creature_spells::FinishEarly(slot);
				slot.miracle = entt::null;
			}
		}
		for (auto& waiting : component.spells.waiting)
		{
			if (waiting.miracle != entt::null && FindSpell(waiting.miracle) == nullptr)
			{
				waiting.miracle = entt::null;
			}
		}
		// A desire a spell made dominant lasts its time
		if (component.cheat.has_value())
		{
			auto* mind = registry.TryGet<CreatureMindState>(entity);
			if (mind == nullptr || !mind->desires.has_value() ||
			    !creature_spell_mind::StepCheat(*mind->desires, *component.cheat, k_TurnsPerSecond))
			{
				component.cheat.reset();
			}
		}
		const auto turn = creature_spells::Step(component.spells, timings, k_TurnsPerSecond);
		for (const auto& event : turn.events)
		{
			ApplyCreatureSpell(entity, event);
			TellSpellHelp(entity, event);
		}
		for (const auto miracle : turn.ended)
		{
			CloseDown(miracle);
		}
	}
}

void MagicSystem::ApplyCreatureSpell(entt::entity entity, const creature_spells::TurnEvent& event)
{
	using creature_desires::Desire;
	using creature_spells::Event;
	using creature_spells::Spell;
	auto& registry = EntityRegistry();
	auto* creature = registry.TryGet<Creature>(entity);
	if (creature == nullptr)
	{
		return;
	}
	auto& component = registry.Get<CreatureSpells>(entity);
	auto& slot = component.spells[event.spell];
	const auto effect = creature_spells::EffectOf(event.spell);
	// The body value a spell pulls, if it pulls one
	float* value = nullptr;
	switch (event.spell)
	{
	case Spell::Small:
	case Spell::Big:
		value = &creature->size;
		break;
	case Spell::Weak:
	case Spell::Strong:
		value = &creature->strength;
		break;
	case Spell::Fat:
	case Spell::Thin:
		value = &creature->fatness;
		break;
	case Spell::Nice:
	case Spell::Nasty:
		value = &creature->alignment;
		break;
	default:
		break;
	}
	auto* mind = registry.TryGet<CreatureMindState>(entity);
	auto* desires = mind != nullptr && mind->desires.has_value() ? &*mind->desires : nullptr;
	auto* animation = registry.TryGet<CreatureAnimation>(entity);
	// Set apart from its declaration: GCC on ARM otherwise takes the optional for possibly uninitialised
	std::optional<Desire> desire = std::nullopt;
	if (effect.desire.has_value())
	{
		desire = static_cast<Desire>(*effect.desire);
	}
	auto* minds = Locator::creatureMindSystem::has_value() ? &Locator::creatureMindSystem::value() : nullptr;
	auto* leash = Locator::leashSystem::has_value() ? &Locator::leashSystem::value() : nullptr;
	const bool mood = event.spell == Spell::Nice || event.spell == Spell::Nasty || event.spell == Spell::Itchy;
	switch (event.event)
	{
	case Event::Start:
		if (value != nullptr)
		{
			slot.before = *value;
		}
		// Freezing it stops all that it was doing as a failure: its plan, its agenda, a walk to a thing, its hands and a
		// fight. A mood taking it, or making it itch, stops it the same way, but not when a script controls the creature.
		if (creature_spells::StopsAction(event.spell, registry.AllOf<ScriptControlled>(entity)) && minds != nullptr)
		{
			minds->StopAndGiveUpAction(entity);
		}
		if (event.spell == Spell::Freeze)
		{
			// Frozen where it stands, its mind still: no plans, no learning
			if (mind != nullptr && !mind->paused)
			{
				mind->paused = true;
				component.pausedMind = true;
			}
			// It stops as the game stops a walk: a walking creature walks on and slows to a stand. The freeze slows its
			// steps and turns, but not its walk along the route.
			if (Locator::creatureLocomotionSystem::has_value())
			{
				Locator::creatureLocomotionSystem::value().Stop(entity);
			}
			component.freeze = 0.0f;
		}
		if (event.spell == Spell::Invisible)
		{
			component.invisible = true;
			component.fizz = 0.0f;
		}
		// In Creature Isle, the Anti-Spell brings each spell on the creature to its end, its own time too. Then the
		// creature refuses new spells until the Anti-Spell wears off.
		if (event.spell == Spell::AntiSpell)
		{
			static_cast<void>(creature_spells::TryFinishAll(component.spells));
			// The shield is strong when it took hold over a spell of the base game that was still on
			const auto& slots = component.spells.slots;
			const bool strong =
			    std::any_of(slots.begin(), slots.begin() + std::min(slots.size(), creature_spells::k_BaseSpellCount),
			                [](const creature_spells::Slot& slot) { return slot.phase != creature_spells::Phase::Off; });
			auto* anti = registry.TryGet<CreatureAntiSpell>(entity);
			if (anti == nullptr)
			{
				anti = &registry.Assign<CreatureAntiSpell>(entity);
			}
			AddAntiSpellShield(entity, *anti, strong);
		}
		// In Creature Isle, the Fast spell gives the creature the speed of the largest creature from its next turn
		if (event.spell == Spell::Fast)
		{
			registry.AssignOrReplace<CreatureFast>(entity);
		}
		if (desire.has_value() && desires != nullptr)
		{
			// It wants this above all else, and most else is held down
			component.cheat = creature_spell_mind::SetCheatDominant(
			    *desires, *desire, {.all = true, .floor = DesireFloorOf(entity)}, k_TurnsPerSecond);
			// The body values behind the full sources change at once: a hungry creature has no energy left
			if (minds != nullptr)
			{
				minds->TakeWrittenSources(entity);
			}
		}
		// Nice puts it on the compassion leash, nasty on the aggression leash, if it is on one
		if ((event.spell == Spell::Nice || event.spell == Spell::Nasty) && leash != nullptr && leash->IsLeashed(entity))
		{
			leash->SpellChangesType(entity, event.spell == Spell::Nice ? LeashType::Good : LeashType::Evil);
		}
		// The spell's own sound starts on the creature as the spell takes hold, from the spells' bank: the growing
		// creature's as it grows, the shrinking one's as it shrinks. It plays only as its sample allows, and never while
		// the camera is inside the temple.
		if (effect.soundAction != 0 && Locator::sounds::has_value() &&
		    !openblack::audio::CurrentSoundEffectConditions().insideTemple)
		{
			const std::array<int32_t, 5> keys {0, 0, 0, 0, effect.soundAction};
			if (const auto* transform = registry.TryGet<const Transform>(entity))
			{
				// The sound counts as at the camera, so the distance never stops it
				auto& audio = Locator::sounds::value();
				const auto played = audio.PlayAnimEffect(std::string(k_SpellSoundBank), keys, entity, transform->position,
				                                         openblack::audio::CurrentSoundEffectConditions(),
				                                         openblack::audio::AnimEffectMeasure::AtCamera);
				// The sound stays with the creature while it plays
				audio.SetEmitterFollows(played.emitter, audio::Follows::Owner);
				SPDLOG_LOGGER_DEBUG(spdlog::get("audio"), "Creature spell {} on creature {}: sound {} sample {} outcome {}",
				                    static_cast<int>(event.spell), entt::to_integral(entity), effect.soundAction,
				                    played.sample.value_or(-1), static_cast<int>(played.outcome));
				if (played.emitter != entt::null && played.sample.has_value())
				{
					_creatureSpellSounds.push_back({.emitter = played.emitter, .creature = entity, .sample = *played.sample});
				}
			}
		}
		break;
	case Event::Ease:
		if (value != nullptr)
		{
			// NOLINTNEXTLINE(clang-analyzer-deadcode.DeadStores): the start value stays as a guard for later changes
			float target = slot.before;
			if (event.spell == Spell::Small || event.spell == Spell::Big)
			{
				// In a fight the size spells go by its size now rather than all the way
				const auto inFight = registry.AllOf<CreatureFighting>(entity) ? std::optional(creature->size) : std::nullopt;
				target = creature_spells::SizeTarget(event.spell, slot.before, component.smallestSize, component.largestSize,
				                                     inFight);
			}
			else
			{
				target = creature_spells::Target(event.spell).value_or(slot.before);
			}
			*value = creature_spells::Ease(slot.before, target, event.ratio);
			if (value == &creature->strength)
			{
				ecs::archetypes::CreatureArchetype::ShowStrength(entity);
			}
		}
		if (event.spell == Spell::Freeze)
		{
			component.freeze = std::clamp(event.ratio, 0.0f, 1.0f);
			if (animation != nullptr)
			{
				animation->playbackScale = 1.0f - component.freeze;
			}
		}
		if (event.spell == Spell::Invisible)
		{
			component.fizz = creature_spells::k_InvisibleFizz * std::clamp(event.ratio, 0.0f, 1.0f);
		}
		break;
	case Event::Hold:
		// An itchy creature won't be led: the leash comes off, and it wants to scratch over and over
		if (event.spell == Spell::Itchy)
		{
			if (leash != nullptr && leash->IsLeashed(entity))
			{
				leash->TakeOff(entity);
			}
			if (desires != nullptr)
			{
				component.cheat = creature_spell_mind::SetCheatDominant(
				    *desires, Desire::Scratch, {.all = true, .floor = DesireFloorOf(entity)}, k_TurnsPerSecond);
				if (minds != nullptr)
				{
					minds->TakeWrittenSources(entity);
				}
			}
		}
		break;
	case Event::BeginFinish:
		break;
	case Event::Finish:
		if (value != nullptr)
		{
			*value = slot.before;
			if (value == &creature->strength)
			{
				ecs::archetypes::CreatureArchetype::ShowStrength(entity);
			}
		}
		if (event.spell == Spell::Freeze)
		{
			component.freeze = 0.0f;
			if (animation != nullptr)
			{
				animation->playbackScale = 1.0f;
			}
			if (mind != nullptr && component.pausedMind)
			{
				mind->paused = false;
			}
			component.pausedMind = false;
		}
		if (event.spell == Spell::Invisible)
		{
			component.invisible = false;
			component.fizz = 0.0f;
		}
		if (event.spell == Spell::AntiSpell)
		{
			registry.Remove<CreatureAntiSpell>(entity);
		}
		if (event.spell == Spell::Fast)
		{
			registry.Remove<CreatureFast>(entity);
		}
		if (desire.has_value() && desires != nullptr)
		{
			// What it wanted most it now wants least of all; the moods let the other desires go, the needs don't
			creature_learning::MakeLeastDominant(*desires, *desire, creature_spell_mind::k_LeastDominantFactor,
			                                     DesireFloorOf(entity));
			if (mood)
			{
				ClearCheat(entity, component, *desires);
			}
		}
		break;
	}
}

void MagicSystem::KeepCreatureSpellSounds()
{
	if (!Locator::sounds::has_value() || !Locator::camera::has_value() || !Locator::resources::has_value())
	{
		_creatureSpellSounds.clear();
		return;
	}
	auto& audio = Locator::sounds::value();
	auto& registry = EntityRegistry();
	auto& sounds = Locator::resources::value().GetSounds();
	const auto eye = Locator::camera::value().GetOrigin();
	// A creature spell's sound, the itch's going round and round, stops once its creature has gone or the camera is as
	// far from it as the sound carries
	std::erase_if(_creatureSpellSounds, [&](const CreatureSpellSound& playing) {
		if (!audio.EmitterExists(playing.emitter))
		{
			return true;
		}
		const auto* at = registry.Valid(playing.creature) ? registry.TryGet<const Transform>(playing.creature) : nullptr;
		const auto id = entt::hashed_string(fmt::format("{}/{}", k_SpellSoundBank, playing.sample).c_str()).value();
		if (at == nullptr || (sounds.Contains(id) && glm::distance(eye, at->position) >= sounds.Handle(id)->maxDistance))
		{
			audio.StopEmitter(playing.emitter);
			return true;
		}
		return false;
	});
}
