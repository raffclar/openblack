/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The seed in the player's hand as the hand shows it. Until it is ready the hand holds it as a miracle not yet ready,
// shows no model and draws nothing of its in-hand effect, which runs all the same; once ready it is held as its record
// says, its model (for the seeds that show one) sits in the hand and the effect shows, centred in the fingers. A tribe's
// power behind a miracle it casts is announced.

#define LOCATOR_IMPLEMENTATIONS 1

#include <string>

#include <PackFile.h>
#include <entt/core/hashed_string.hpp>
#include <fmt/format.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "ECS/Components/ImmuneToSpells.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/HandHoldPose.h"
#include "Magic/HandMotion.h"
#include "Magic/MagicTables.h"
#include "Magic/SpellBehaviours.h"
#include "Magic/TribalPowerSpin.h"
#include "MagicSystem.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The announcer's line for a tribe's power is this sample of the spell dialogue, plus the tribe
constexpr int k_TribalPowerVoice = 27;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}
} // namespace

void MagicSystem::ShowHeldSeed()
{
	auto& registry = EntityRegistry();
	if (!Held().has_value() || !registry.Valid(*Held()) || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto entity = *Held();
	auto& seed = registry.Get<SpellSeed>(entity);
	const auto& seedInfo = magic::GetSpellSeedInfo(Info(), seed.seedType);
	seed.holdType = magic::hand_hold::HoldTypeOf(seed.ready, seedInfo.holdType);

	// Its model is drawn only once it is ready, and only for a miracle that shows one in the hand
	const auto type = magic::GetMagicTypeFromPowerUpLevel(seedInfo, seed.powerUp);
	const bool drawn = seed.ready && magic::GetMagicInfo(Info(), type).isSpellSeedDrawnInHand == 1;
	if (drawn && !registry.AllOf<Mesh>(entity))
	{
		registry.Assign<Mesh>(entity, resources::HashIdentifier(seedInfo.mesh), static_cast<int8_t>(0), static_cast<int8_t>(0));
	}
	else if (!drawn && registry.AllOf<Mesh>(entity))
	{
		registry.Remove<Mesh>(entity);
	}

	if (seed.handEffect != k_NoEffectHandle && Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().SetHidden(seed.handEffect, !seed.ready);
	}
}

particles::ProcessInfo MagicSystem::HandEffectInfo() const
{
	// The effect in the hand always has full power. The charge of the seed changes only the strength of what it casts.
	return magic::InHandEffectInfo(_handEffectPoint.value_or(_hand.handPosition));
}

void MagicSystem::PlaceHandEffect(glm::vec3 point, float handScale)
{
	_handEffectPoint = point;
	_handScale = handScale;
	auto& registry = EntityRegistry();
	if (!Held().has_value() || !registry.Valid(*Held()) || !Locator::effectRequestSystem::has_value())
	{
		return;
	}
	const auto& seed = registry.Get<const SpellSeed>(*Held());
	if (seed.handEffect == k_NoEffectHandle)
	{
		return;
	}
	// In each frame, the effect has the size of the hand. It draws at the point where its point moved to after its step.
	auto& effects = Locator::effectRequestSystem::value();
	effects.SetMagnitude(seed.handEffect, handScale);
	effects.SetDrawOffset(seed.handEffect, point - _handAtStep);
}

bool MagicSystem::PlayerHasSpellIcon(PlayerNames player, SpellSeedType seed) const
{
	// A player's icons stand on the worship sites of their citadel, one for each miracle their towns offer; a seed taken
	// from a globe is made at the icon the player has for it
	return Locator::spellIconSystem::has_value() && Locator::spellIconSystem::value().HasIconFor(player, seed);
}

bool MagicSystem::IsHandInInfluence() const
{
	auto& registry = EntityRegistry();
	if (!Held().has_value() || !registry.Valid(*Held()))
	{
		return false;
	}
	if (_ignoreInfluence)
	{
		return true;
	}
	const auto& seed = registry.Get<const SpellSeed>(*Held());
	return _hand.point.has_value() && _world.HandInInfluence(seed.player, *_hand.point);
}

std::optional<magic::HeldCastAtPointer> MagicSystem::HeldCastAt(std::optional<entt::entity> pointed) const
{
	auto& registry = EntityRegistry();
	if (!Held().has_value() || !registry.Valid(*Held()) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& seed = registry.Get<const SpellSeed>(*Held());
	const auto type = HeldMagicType();
	auto& self = const_cast<MagicSystem&>(*this);
	magic::HeldCastAtPointer held {
	    .handInInfluence = IsHandInInfluence(),
	    .ready = seed.ready,
	    .type = type,
	    .onPointed = std::nullopt,
	    .atPoint = false,
	};
	if (pointed.has_value() && registry.Valid(*pointed))
	{
		// A thing cast on stands where the miracle's table lets it be cast, and its kind must take it
		const auto* transform = registry.TryGet<const Transform>(*pointed);
		const bool castOnByKind =
		    magic::GetSpellSeedInfo(Info(), seed.seedType).castOnObject != 0 && transform != nullptr &&
		    magic::spells::MeetsCastRule(self, type, seed.player, transform->position, _ignoreInfluence) &&
		    CanCastOn(type, *pointed);
		held.onPointed = magic::MayCastOn(seed.seedType, {
		                                                     .immuneToSpells = registry.AllOf<ImmuneToSpells>(*pointed),
		                                                     .scriptHighlight = registry.AllOf<ScriptHighlight>(*pointed),
		                                                     .fireBall = registry.AllOf<MagicFireBall>(*pointed),
		                                                     .castOnByKind = castOnByKind,
		                                                     .ownDispenser = IsOwnDispenser(*pointed, seed.player),
		                                                     .heldSeedCastBefore = seed.lastCastType != MagicType::None,
		                                                 });
	}
	else if (_hand.point.has_value())
	{
		held.atPoint = self.CanCastAt(type, seed.player, *_hand.point);
	}
	return held;
}

std::optional<Tribe> MagicSystem::TribalPowerTribe(PlayerNames player, MagicType type) const
{
	return magic::GetTribalPowerTribe(magic::GetMagicEffectInfo(Info(), type), PlayerTribalMultipliers(player));
}

void MagicSystem::AfterSeedCast(const SpellSeed& seed, MagicType type, glm::vec3 place)
{
	const auto tribe = TribalPowerTribe(seed.player, type);
	if (!tribe.has_value())
	{
		return;
	}
	if (Locator::miracleFxSystem::has_value())
	{
		auto& fx = Locator::miracleFxSystem::value();
		if (ActsOnOwnHand())
		{
			// The hand of this computer releases the name round it, and the name rises from the hand
			fx.ReleaseTribalPowerRing(*tribe, _hand.handPosition);
		}
		else if (Locator::terrainSystem::has_value())
		{
			// The name of the tribe rises in the colour of the other player, from the map position of the cast
			const auto coords = map_coords::FromWorld(Locator::terrainSystem::value(), place);
			fx.TribalPowerColumn(*tribe, magic::tribal_spin::ColumnPlace(coords), seed.player);
		}
	}
	if (!Locator::sounds::has_value())
	{
		return;
	}
	// The announcer names the tribe whose power is behind the miracle, for the hand of each player
	const auto sample = k_TribalPowerVoice + static_cast<int>(*tribe);
	audio::StartGameSoundEffect(entt::hashed_string(fmt::format("SpellDialogue.sad/{}", sample).c_str()).value(),
	                            {.voicePlayType = pack::AudioBankLoop::Once});
}
