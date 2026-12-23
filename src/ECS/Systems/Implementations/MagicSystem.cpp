/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "MagicSystem.h"

#include <algorithm>
#include <chrono>
#include <optional>
#include <utility>

#include <glm/geometric.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <spdlog/spdlog.h>

#include "Common/GameRandom.h"
#include "ECS/Components/HandHeldSeed.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/GamePlayers.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/ReportedCamera.h"
#include "ECS/SpellCreator.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/SpellLifetime.h"
#include "Magic/SpellSeedRules.h"
#include "MagicSpellLinks.h"
#include "Particles/DrawnEffectSteps.h"
#include "Particles/ParticleEffect.h"
#include "Particles/ParticleShields.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
constexpr float k_TurnSeconds = std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
constexpr float k_TurnsPerSecond = 1.0f / k_TurnSeconds;
constexpr auto k_TurnMilliseconds = static_cast<uint32_t>(TimeSystemInterface::k_TurnDuration.count());

/// How far round a point a struck shield is looked for, to show its spark
constexpr float k_ShieldStrikeMargin = 2.0f;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

} // namespace

// The system

MagicSystem::MagicSystem()
    : MagicSystem(magic::flock::LostFlockRule::KeepsMaking)
{
}

MagicSystem::MagicSystem(magic::flock::LostFlockRule lostFlock)
    : _flocks(lostFlock)
    , _handEffectLink(std::make_unique<HandEffectLink>(*this))
{
	for (size_t p = 0; p < _players.size(); ++p)
	{
		// A player pays for their miracles from their prayer power
		_players.at(p) = std::make_unique<magic::PlayerSpellCaster>(static_cast<PlayerNames>(p),
		                                                            [this](PlayerNames player) { return PrayerOf(player); });
	}
}

MagicSystem::~MagicSystem() = default;

const InfoConstants& MagicSystem::Info() const
{
	return Locator::infoConstants::value();
}

magic::SpellCasterInterface* MagicSystem::CasterOf(const Spell& spell)
{
	switch (spell.caster.kind)
	{
	case SpellCaster::Kind::Player:
		// A miracle from a globe's seed is the player's own, which they top up with nothing
		if (spell.caster.withoutIcon)
		{
			_globeCaster.Bind(spell.caster.player);
			return &_globeCaster;
		}
		// A miracle from a seed a worship site's icon made is topped up by that site while it stands
		if (spell.caster.worshipSite != entt::null)
		{
			if (!EntityRegistry().Valid(spell.caster.worshipSite))
			{
				return nullptr;
			}
			_siteCaster.Bind(spell.caster.worshipSite, EntityRegistry().ToEntity(spell));
			return &_siteCaster;
		}
		return _players.at(static_cast<size_t>(spell.caster.player)).get();
	case SpellCaster::Kind::Object:
		return EntityRegistry().Valid(spell.caster.entity) ? &_objectCaster : nullptr;
	case SpellCaster::Kind::Creature:
		// A creature pays with its body while it is there
		if (!EntityRegistry().Valid(spell.caster.entity))
		{
			return nullptr;
		}
		_creatureCaster.Bind(spell.caster.entity, spell.magicType);
		return &_creatureCaster;
	case SpellCaster::Kind::None:
		break;
	}
	return nullptr;
}

namespace
{
/// The player's record on the land, if they are on it
Player* PlayerRecord(PlayerNames player)
{
	Player* found = nullptr;
	EntityRegistry().Each<Player>([player, &found](entt::entity, Player& record) {
		if (record.name == player)
		{
			found = &record;
		}
	});
	return found;
}
} // namespace

std::array<float, magic::k_TribeCount> MagicSystem::PlayerTribalMultipliers(PlayerNames player) const
{
	// The power each tribe gives the player's miracles is the player's; a player not on the land has the usual
	const auto* record = PlayerRecord(player);
	return record != nullptr ? record->miracles.tribalPower : Player::k_UsualTribalPower;
}

void MagicSystem::SetTribalPower(PlayerNames player, Tribe tribe, float power)
{
	auto* record = PlayerRecord(player);
	if (record == nullptr || tribe == Tribe::NONE || static_cast<size_t>(tribe) >= magic::k_TribeCount)
	{
		return;
	}
	// The most it has been goes with it, so that the power holds
	const auto index = static_cast<size_t>(tribe);
	record->miracles.tribalPower.at(index) = power;
	record->miracles.maxTribalPower.at(index) = power;
}

float MagicSystem::GetTribalPower(PlayerNames player, Tribe tribe) const
{
	if (tribe == Tribe::NONE || static_cast<size_t>(tribe) >= magic::k_TribeCount)
	{
		return 1.0f;
	}
	return PlayerTribalMultipliers(player).at(static_cast<size_t>(tribe));
}

float MagicSystem::PlayerTribalPower(PlayerNames player, MagicType type) const
{
	return magic::GetTribalPower(magic::GetMagicEffectInfo(Info(), type), PlayerTribalMultipliers(player));
}

float MagicSystem::TribalPower(const Spell& spell) const
{
	// A creature's miracle takes its player's tribal power
	return spell.caster.kind == SpellCaster::Kind::Player || spell.caster.kind == SpellCaster::Kind::Creature
	           ? PlayerTribalPower(spell.caster.player, spell.magicType)
	           : 1.0f;
}

float MagicSystem::SeedPower(const Spell& spell) const
{
	const auto& registry = EntityRegistry();
	if (spell.seed != entt::null && registry.Valid(spell.seed))
	{
		if (const auto* seed = registry.TryGet<const SpellSeed>(spell.seed))
		{
			return seed->power;
		}
	}
	return 1.0f;
}

void MagicSystem::AddEffectTarget(const Spell& spell, entt::entity target)
{
	if (spell.effect != k_NoEffectHandle)
	{
		Locator::effectRequestSystem::value().AddTarget(spell.effect, target);
	}
}

std::optional<entt::entity> MagicSystem::ShieldAt(glm::vec3 point, float margin)
{
	const auto shield = Locator::effectRequestSystem::value().FindShield(point, margin);
	if (!shield || shield->spell == entt::null)
	{
		return std::nullopt;
	}
	return shield->spell;
}

std::optional<entt::entity> MagicSystem::ShieldCrossedInto(glm::vec3 before, glm::vec3 point, float margin)
{
	const auto shield = Locator::effectRequestSystem::value().FindShieldCrossing(before, point, margin);
	if (!shield || shield->spell == entt::null)
	{
		return std::nullopt;
	}
	return shield->spell;
}

void MagicSystem::StrikeShield(entt::entity shieldSpell, glm::vec3 point)
{
	if (const auto shield = Locator::effectRequestSystem::value().FindShield(point, k_ShieldStrikeMargin);
	    shield && shield->spell == shieldSpell)
	{
		particles::StrikeShield(*shield, point);
	}
}

entt::entity MagicSystem::SpellEntity(const Spell& spell) const
{
	return EntityRegistry().ToEntity(spell);
}

bool MagicSystem::ReactsToEvents(const Spell& spell) const
{
	const auto entity = SpellEntity(spell);
	const auto& registry = EntityRegistry();
	return !registry.Valid(entity) || !registry.AllOf<components::SpellWithoutEventReaction>(entity);
}

Spell* MagicSystem::FindSpell(entt::entity spell)
{
	auto& registry = EntityRegistry();
	return registry.Valid(spell) ? registry.TryGet<Spell>(spell) : nullptr;
}

float MagicSystem::GameRandom(float max)
{
	return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameFloatRand(max) : 0.0f;
}

entt::entity MagicSystem::CastAtPoint(MagicType type, PlayerNames player, glm::vec3 point, const magic::SpellCastData& cast,
                                      const particles::ProcessInfo& info)
{
	return Cast(type, {.kind = SpellCaster::Kind::Player, .player = player, .entity = entt::null}, PlaceOfPoint(point), cast,
	            info);
}

entt::entity MagicSystem::CastAtPlace(MagicType type, PlayerNames player, const map_coords::MapCoords& place,
                                      const magic::SpellCastData& cast, const particles::ProcessInfo& info)
{
	return Cast(type, {.kind = SpellCaster::Kind::Player, .player = player, .entity = entt::null}, place, cast, info);
}

map_coords::MapCoords MagicSystem::PlaceOfPoint(glm::vec3 point) const
{
	auto place = map_coords::FromMetres({point.x, point.z});
	place.altitude = point.y - _world.GroundAt(place);
	return place;
}

entt::entity MagicSystem::Cast(MagicType type, const components::SpellCaster& caster, const map_coords::MapCoords& place,
                               const magic::SpellCastData& cast, const particles::ProcessInfo& info)
{
	const auto player = caster.player;
	// The miracle acts at the point of the world of the map position
	const auto point = _world.PointOf(place);
	if (!Locator::infoConstants::has_value() || !magic::HasMagicType(Info(), type) || type == MagicType::None)
	{
		return entt::null;
	}
	// The caster player's creature, seeing it, takes it the player wants what the miracle answers; the player's last cast
	// is remembered
	Empathise(type, player, point);
	RecordCast(type, player, point);
	const auto entity = MakeSpell(type, caster, place, cast, info);
	if (entity == entt::null)
	{
		return entt::null;
	}
	auto& registry = EntityRegistry();
	if (!magic::spells::Start(*this, registry.Get<Spell>(entity)))
	{
		Delete(entity);
		return entt::null;
	}
	// One without an effect starts at its point by itself
	if (!registry.Get<Spell>(entity).hasParticleType)
	{
		OnSpellEvent(entity, {.type = particles::SpellEventInfo::Type::InitWithoutEffect, .position = point});
	}
	if (auto* started = FindSpell(entity);
	    started != nullptr && magic::GetMagicEffectInfo(Info(), type).createReactionOnCast != 0)
	{
		ReactToSpell(*started, true);
	}
	return FindSpell(entity) != nullptr ? entity : entt::null;
}

entt::entity MagicSystem::MakeSpell(MagicType type, const components::SpellCaster& caster, const map_coords::MapCoords& place,
                                    const magic::SpellCastData& cast, const particles::ProcessInfo& info,
                                    std::shared_ptr<const particles::RestoredEffect> restored)
{
	const auto player = caster.player;
	auto& registry = EntityRegistry();
	const auto entity = registry.Create();
	auto& spell = registry.Assign<Spell>(entity);
	spell.magicType = type;
	spell.spellClass = magic::ClassOf(type);
	spell.caster = caster;
	spell.creator = ecs::spell_creator::CreatorOf(caster);
	// A person casts it: the hand of a player that a person plays
	spell.humanCasting = caster.kind == SpellCaster::Kind::Player && player != PlayerNames::NEUTRAL &&
	                     (Locator::playerSystem::has_value() ? Locator::playerSystem::value().IsHumanPlayer(player)
	                                                         : player == PlayerNames::PLAYER_ONE);
	magic::SetChants(spell.chants, cast.chants);
	spell.duration = cast.duration;
	spell.magnitude = cast.magnitude;
	spell.maxObjectsToCreate = cast.maxObjectsToCreate;
	if (!cast.reactsToEvents)
	{
		registry.Assign<components::SpellWithoutEventReaction>(entity);
	}
	// The miracle keeps the map position where it was cast, and acts at the point of the world of that position
	const auto point = _world.PointOf(place);
	spell.place = place;
	spell.castPlace = place;
	spell.originalCastPlace = place;
	spell.direction = info.direction;
	spell.processInfo = info;
	magic::spells::Prepare(*this, spell);

	auto link = std::make_unique<SpellLink>(*this, entity);
	const auto particleType = magic::spells::ParticleTypeOf(*this, spell);
	spell.hasParticleType = particleType != ParticleType::None;
	// The miracle steps its effect, and the effect tells the miracle of its events
	auto& effects = Locator::effectRequestSystem::value();
	spell.effect = effects.Start({.type = particleType,
	                              .position = point,
	                              .magnitude = spell.magnitude,
	                              .player = static_cast<int>(player),
	                              .direction = spell.direction,
	                              .processInfo = spell.processInfo,
	                              .sink = link.get(),
	                              .restored = std::move(restored),
	                              .drawnBy = {.drawer = particles::draw::Drawer::Spells}});
	// A miracle whose effect did not start keeps no number
	if (!effects.IsRunning(spell.effect))
	{
		spell.effect = k_NoEffectHandle;
	}
	_links.insert_or_assign(entity, std::move(link));
	_spells.push_front(entity);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Magic: miracle {} cast at ({}, {})", static_cast<int>(type), point.x, point.z);
	// A miracle that is its particle effect is nothing if the effect can't start: the cast is refused
	if (magic::CastRefusedWithoutEffect(spell.hasParticleType, spell.effect != k_NoEffectHandle))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "Magic: miracle {} refused, its effect couldn't start", static_cast<int>(type));
		Delete(entity);
		return entt::null;
	}
	return entity;
}

entt::entity MagicSystem::CastOnObject(MagicType type, PlayerNames player, entt::entity target,
                                       const magic::SpellCastData& cast, const particles::ProcessInfo& info)
{
	return CastOn(type, {.kind = SpellCaster::Kind::Player, .player = player, .entity = entt::null}, target, cast, info);
}

entt::entity MagicSystem::CastOn(MagicType type, const components::SpellCaster& caster, entt::entity target,
                                 const magic::SpellCastData& cast, const particles::ProcessInfo& info)
{
	if (!_world.PositionOf(target).has_value() || !CanCastOn(type, target))
	{
		return entt::null;
	}
	// The miracle is cast at the map position of the object
	const auto entity = Cast(type, caster, thing_map_place::OfWithAltitude(EntityRegistry(), target), cast, info);
	if (entity == entt::null)
	{
		return entt::null;
	}
	auto& spell = EntityRegistry().Get<Spell>(entity);
	spell.target = target;
	AddEffectTarget(spell, target);
	if (spell.spellClass == magic::SpellClass::Creature)
	{
		ReceiveCreatureSpell(target, entity, spell);
	}
	return entity;
}

// The creature spells' casting, receiving and turns are in MagicCreatureSpells.cpp

void MagicSystem::CloseDown(entt::entity entity)
{
	auto* spell = FindSpell(entity);
	if (spell == nullptr)
	{
		return;
	}
	if (!spell->closedDown)
	{
		StopHandGrain(*spell);
	}
	spell->closedDown = true;
	// The things that the miracle made and that go with it, its teleport stones, go at once
	if (Locator::teleportSystem::has_value())
	{
		Locator::teleportSystem::value().RemoveStonesOf(entity);
	}
	// The spiritual shield's object goes at once, and the dome starts to fade
	if (spell->spellClass == magic::SpellClass::Shield && Locator::magicShieldSystem::has_value())
	{
		Locator::magicShieldSystem::value().MiracleClosedDown(entity, _inTurn);
	}
	if (spell->effect != k_NoEffectHandle)
	{
		Locator::effectRequestSystem::value().Stop(spell->effect);
	}
}

void MagicSystem::DeleteSpell(entt::entity entity)
{
	if (FindSpell(entity) == nullptr)
	{
		return;
	}
	CloseDown(entity);
	Delete(entity);
}

bool MagicSystem::CanCastAt(MagicType type, PlayerNames player, glm::vec3 point)
{
	return Locator::infoConstants::has_value() && magic::spells::CanCastAt(*this, type, player, point, _ignoreInfluence);
}

bool MagicSystem::MeetsKindRule(MagicType type, const map_coords::MapCoords& place, bool onThing)
{
	if (!Locator::infoConstants::has_value())
	{
		return false;
	}
	return onThing ? magic::spells::MeetsKindRuleOn(*this, type, place) : magic::spells::MeetsKindRuleAt(*this, type, place);
}

bool MagicSystem::SpellEvent(entt::entity entity, const particles::SpellEventInfo& event)
{
	return OnSpellEvent(entity, event);
}

void MagicSystem::PayForSpell(entt::entity entity, float cost)
{
	if (auto* spell = FindSpell(entity); spell != nullptr && !spell->closedDown)
	{
		magic::PayFor(spell->chants, magic::spells::RulesOf(*this, *spell), CasterOf(*spell), cost);
	}
}

entt::entity MagicSystem::CreateTeleportStone(const Spell& spell)
{
	return Locator::teleportSystem::has_value() ? Locator::teleportSystem::value().CreateStone(
	                                                  spell.castPlace, spell.caster.player, EntityRegistry().ToEntity(spell))
	                                            : entt::null;
}

bool MagicSystem::CanPlaceTeleportStone(const map_coords::MapCoords& place) const
{
	return !Locator::teleportSystem::has_value() || Locator::teleportSystem::value().CanPlaceStone(place);
}

bool MagicSystem::OnSpellEvent(entt::entity entity, const particles::SpellEventInfo& event)
{
	auto* spell = FindSpell(entity);
	return spell != nullptr && magic::spells::OnEvent(*this, *spell, event);
}

particles::ProcessInfo MagicSystem::TurnHandInfo(const particles::ProcessInfo& last, PlayerNames player) const
{
	// The turn reads the hand of the player as the turn has it, never the hand that this computer draws. Before the first
	// report the miracle keeps what it had.
	auto info = last;
	if (!Locator::handSystem::has_value())
	{
		return info;
	}
	const auto& hands = Locator::handSystem::value();
	if (const auto hand = WorldHandOf(player); hand.has_value())
	{
		info.handPosition = *hand;
	}
	// The camera looks along the line from the camera to its focus, made a unit line
	if (const auto camera = hands.GetReportedCamera(player); camera.has_value())
	{
		const auto line = camera->focus - camera->origin;
		if (line != glm::vec3(0.0f))
		{
			info.cameraForward = line * (1.0f / glm::length(line));
		}
	}
	info.direction = ecs::PlayerHandVelocityOf(player);
	info.enabled = true;
	return info;
}

void MagicSystem::Maintain(entt::entity entity, Spell& spell)
{
	if (magic::AgeOneTurn(spell.age, spell.duration, k_TurnSeconds))
	{
		CloseDown(entity);
	}
	// Its caster gone, it closes down and is left as it is. From then on it has no creator.
	if (CasterOf(spell) == nullptr)
	{
		CloseDown(entity);
		spell.creator = entt::null;
		return;
	}
	if (spell.target != entt::null && !EntityRegistry().Valid(spell.target))
	{
		CloseDown(entity);
	}
	// A storm's swirl plays only while whoever cast it is still there
	if (spell.castEffect != k_NoEffectHandle && CasterOf(spell) == nullptr)
	{
		Locator::effectRequestSystem::value().Remove(spell.castEffect);
		spell.castEffect = k_NoEffectHandle;
	}
	spell.processInfo.enabled = true;
	// A creature's miracle flows from its hands as they move; a locked miracle follows the hand; anything else stays
	// where it was cast
	if (spell.caster.kind == SpellCaster::Kind::Creature)
	{
		UpdateCreatureCast(spell);
	}
	else if (spell.castFromHand && spell.seed != entt::null)
	{
		// A miracle held in the hand follows it, keeping the spin it was cast with: it is cast on the land under the hand
		// itself, which hangs a little short of where the cursor points
		const float power = spell.processInfo.power;
		const float spin = spell.processInfo.spin;
		spell.processInfo = TurnHandInfo(spell.processInfo, spell.caster.player);
		spell.processInfo.power = power;
		spell.processInfo.spin = spin;
		const auto& hand = spell.processInfo.handPosition;
		spell.castPlace = map_coords::FromMetres({hand.x, hand.z});
	}
	else if (magic::spells::FollowsHand(*this, spell))
	{
		// A flock keeps taking the hand's sweep while it makes its animals, keeping the spin it was cast with
		const float power = spell.processInfo.power;
		const float spin = spell.processInfo.spin;
		spell.processInfo = TurnHandInfo(spell.processInfo, spell.caster.player);
		spell.processInfo.power = power;
		spell.processInfo.spin = spin;
	}
	if (!spell.closedDown)
	{
		const float strength = magic::spells::StrengthOf(*this, spell);
		magic::PayForOneTurn(spell.chants, magic::spells::RulesOf(*this, spell), CasterOf(spell));
		spell.processInfo.power = strength;
	}
	else
	{
		spell.processInfo.enabled = false;
		spell.processInfo.power = 0.0f;
	}
}

bool MagicSystem::Process(entt::entity entity, Spell& spell)
{
	if (!spell.closedDown)
	{
		if (auto* caster = CasterOf(spell))
		{
			magic::Recharge(spell.chants, magic::spells::RulesOf(*this, spell), *caster);
		}
		if (!(spell.processInfo.power > 0.0f))
		{
			CloseDown(entity);
		}
	}
	if (spell.effect != k_NoEffectHandle &&
	    !Locator::effectRequestSystem::value().Step(spell.effect, spell.processInfo, k_TurnSeconds))
	{
		spell.effect = k_NoEffectHandle;
		// Its effect over, the people's reactions to it go, even while what it made keeps it
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().RemoveFrom(entity);
		}
		spell.reaction = 0;
	}
	// The effect's events may have closed it down or cast others: look it up again
	auto* after = FindSpell(entity);
	if (after == nullptr)
	{
		return false;
	}
	magic::spells::ProcessTurn(*this, *after);
	if (after->spellClass == magic::SpellClass::Creature)
	{
		PourPhialTurn(entity, *after);
	}
	// A forest miracle whose forest went from the land with its last tree lets go of it and closes down. Its seed then
	// sinks under the land.
	if (after->spellClass == magic::SpellClass::Forest && Locator::forestSystem::has_value())
	{
		auto& forests = Locator::forestSystem::value();
		if (magic::forest::TurnWithForest(forests.ForestOf(entity)).closesDown)
		{
			forests.LetGoOfGoneForest(entity);
			CloseDown(entity);
		}
	}
	if (after->reaction != 0 && Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().Move(after->reaction, _world.PointOf(after->place), after->movement,
		                                      magic::spells::StrengthOf(*this, *after));
	}
	// It lives while its effect does, or until it closes down without one, or while what its kind made keeps it
	const magic::SpellLife life {
	    .hasParticleType = after->hasParticleType,
	    .effectRunning = after->effect != k_NoEffectHandle,
	    .closedDown = after->closedDown,
	    .keptByKind = magic::spells::KeptByKind(*this, *after),
	    .lostByKind = magic::spells::LostByKind(*this, *after),
	};
	const auto fate = magic::FateOf(life);
	// A running miracle that goes because the world destroyed what it made closes down first
	if (fate == magic::SpellFate::Delete && life.lostByKind && !life.closedDown)
	{
		CloseDown(entity);
	}
	return fate == magic::SpellFate::Continue;
}

void MagicSystem::Delete(entt::entity entity)
{
	auto& registry = EntityRegistry();
	if (auto* spell = FindSpell(entity))
	{
		// A miracle that goes closes down first: its teleport stones go with it
		if (Locator::teleportSystem::has_value())
		{
			Locator::teleportSystem::value().RemoveStonesOf(entity);
		}
		if (spell->effect != k_NoEffectHandle)
		{
			Locator::effectRequestSystem::value().Remove(spell->effect);
		}
		if (spell->castEffect != k_NoEffectHandle)
		{
			Locator::effectRequestSystem::value().Remove(spell->castEffect);
		}
		if (spell->seed != entt::null && registry.Valid(spell->seed))
		{
			if (auto* seed = registry.TryGet<SpellSeed>(spell->seed); seed != nullptr && seed->spell == entity)
			{
				seed->spell = entt::null;
				// A seed linked to its miracle goes with it, out of the hand if it is held
				if (const auto holder = HolderOf(spell->seed); holder.has_value())
				{
					const ActingAs acting(*this, *holder);
					LetGoOfSeed(true);
				}
				else
				{
					registry.Destroy(spell->seed);
				}
			}
		}
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().RemoveFrom(entity);
		}
		registry.Destroy(entity);
	}
	_links.erase(entity);
	std::erase(_spells, entity);
}

void MagicSystem::HeldSeedTurn()
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(*Held()))
	{
		SetHeld(std::nullopt);
		return;
	}
	const bool own = ActsOnOwnHand();
	auto& seed = registry.Get<SpellSeed>(*Held());
	// In its first turn in the hand, the seed makes the hand start the path of its gesture again
	if (own && seed.turnsInHand == 0 && Locator::gestureSystem::has_value())
	{
		Locator::gestureSystem::value().SeedFirstTurnInHand();
	}
	++seed.turnsInHand;
	const bool wasReady = seed.ready;
	seed.ready =
	    seed.ready || magic::SeedReadyAfter(seed.turnsInHand, k_TurnMilliseconds, Info().spellSystem.delayBeforeSeedActive);
	// Becoming ready calls off a press made too early, and ends the interface lock of the hand
	if (own && seed.ready && !wasReady)
	{
		Do(magic::Cancel(_input));
		if (Locator::handSystem::has_value())
		{
			Locator::handSystem::value().EndOwnInterfaceLock();
		}
	}
	// The hand looks again at how it holds the seed, and the miracle shows in the hand once ready
	ShowHeldSeed();
	// A miracle locked on in the hand whose prayer power or time ran out is over, and its seed with it
	if (Held().has_value() && registry.Get<SpellSeed>(*Held()).spell != entt::null)
	{
		const auto spellEntity = registry.Get<SpellSeed>(*Held()).spell;
		const auto* spell = FindSpell(spellEntity);
		if (spellEntity != entt::null && (spell == nullptr || spell->closedDown))
		{
			LetGoOfSeed(true);
		}
	}
}

void MagicSystem::ProcessTurn()
{
	// The hum of an armed seed starts at the turn after the press, before the audio turn
	if (_holdLoopWaits)
	{
		PlayHoldLoop();
	}
	if (!Locator::infoConstants::has_value() || !Locator::effectRequestSystem::has_value() ||
	    !Locator::effectRequestSystem::value().ShowsEffects())
	{
		return;
	}
	++_turn;
	_inTurn = true;
	_world.ProcessTurn();
	ProcessDispensers();
	ProcessCreatureSpells();
	KeepCreatureBeams();

	// The seed in the hand of each player waits until it is ready
	for (const auto player : ecs::game_players::Gods())
	{
		if (HeldOf(player).has_value())
		{
			const ActingAs acting(*this, player);
			HeldSeedTurn();
		}
	}

	for (const auto entity : std::vector<entt::entity>(_spells.begin(), _spells.end()))
	{
		if (auto* spell = FindSpell(entity))
		{
			Maintain(entity, *spell);
		}
	}
	for (const auto entity : std::vector<entt::entity>(_spells.begin(), _spells.end()))
	{
		// The seed it was cast from has its turn first
		if (const auto* before = FindSpell(entity))
		{
			KeepSeedInHand(*before);
		}
		if (const auto* before = FindSpell(entity))
		{
			KeepSeedInInfluence(entity, *before);
		}
		auto* spell = FindSpell(entity);
		if (spell == nullptr || !Process(entity, *spell))
		{
			Delete(entity);
		}
	}
	// A seed out of the hand shows over its miracle or not, as the miracles are after their turn
	ShowSeedsWithSpellsTurn();
	// The pour that lifts and tips the hand steps after the turns of the miracles. When the creature of the pour is gone,
	// the hand stays where the pour began.
	if (_pourCreature != entt::null && !EntityRegistry().Valid(_pourCreature))
	{
		_pourCreature = entt::null;
	}
	magic::StepPour(_pour, k_TurnSeconds);
	_inTurn = false;
}

void MagicSystem::Update(float /*seconds*/)
{
	TakeGestures();
	KeepCreatureSpellSounds();
	// A seed out of the hand stays with its miracle, shown over it or not
	ShowSeedsWithSpells();
	// A miracle held from this computer's hand, such as the lightning or the rain cloud, keeps up with the hand between
	// turns. The draw shows its particles that follow the hand at the live hand, with no limit of height.
	if (Locator::effectRequestSystem::has_value())
	{
		for (const auto entity : _spells)
		{
			if (const auto* spell = FindSpell(entity); spell != nullptr && spell->castFromHand &&
			                                           magic::spells::IsCastOfThisComputer(*spell, OwnPlayer()) &&
			                                           spell->effect != k_NoEffectHandle)
			{
				Locator::effectRequestSystem::value().SetLiveHand(spell->effect, _hand.handPosition);
			}
		}
	}
}

void MagicSystem::AddHandEffectStep(local_draw_walk::SortedPass& sorted, glm::vec3 handOrigin, glm::vec3 camera, bool handDrawn)
{
	auto& registry = EntityRegistry();
	if (!Held().has_value() || !registry.Valid(*Held()))
	{
		return;
	}
	// The time of the step adds the game time of each frame. Between its steps the miracle shows where the hand moved it
	// to (PlaceHandEffect).
	const auto step = Locator::time::has_value()
	                      ? particles::drawn_steps::StepTime(_handEffectPace, Locator::time::value().GetFramePaceTime(),
	                                                         Locator::time::value().GetFrameGameTime(), handDrawn)
	                      : (handDrawn ? std::optional(std::chrono::milliseconds {0}) : std::nullopt);
	if (!step.has_value() || registry.Get<const SpellSeed>(*Held()).handEffect == k_NoEffectHandle ||
	    !Locator::effectRequestSystem::has_value())
	{
		return;
	}
	sorted.Add(local_draw_walk::SortKey(handOrigin, camera), [this, step = *step]() { StepHandEffect(step); });
}

void MagicSystem::StepHandEffect(std::chrono::milliseconds step)
{
	auto& registry = EntityRegistry();
	if (!Held().has_value() || !registry.Valid(*Held()) || !Locator::effectRequestSystem::has_value())
	{
		return;
	}
	auto& seed = registry.Get<SpellSeed>(*Held());
	if (seed.handEffect == k_NoEffectHandle)
	{
		return;
	}
	const auto milliseconds = std::max<int64_t>(step.count(), 1);
	const auto info = HandEffectInfo();
	auto& effects = Locator::effectRequestSystem::value();
	if (!effects.Step(seed.handEffect, info, static_cast<float>(milliseconds) * 0.001f))
	{
		seed.handEffect = k_NoEffectHandle;
	}
	_handAtStep = info.handPosition;
	effects.SetDrawOffset(seed.handEffect, glm::vec3(0.0f));
}

void MagicSystem::UpdateDispenserFrame(const ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameRealTime,
                                       std::chrono::milliseconds frameGameTime, bool landDrawn, local_draw_walk::Walk& walk)
{
	const auto seconds = particles::drawn_steps::StepSeconds(_swirlPace, frameRealTime, frameGameTime, landDrawn);
	if (!Locator::particleRuleSystem::has_value())
	{
		return;
	}
	std::vector<entt::entity> dispensers;
	EntityRegistry().Each<const SpellDispenser>(
	    [&dispensers](entt::entity entity, const SpellDispenser&) { dispensers.push_back(entity); });
	const auto stepSwirl = [&drawList, seconds](entt::entity entity, local_draw_walk::Part /*part*/) {
		const auto& registry = Locator::entitiesRegistry::value();
		auto& particles = Locator::particleRuleSystem::value();
		const auto* dispenser = registry.TryGet<const SpellDispenser>(entity);
		if (dispenser == nullptr || dispenser->effect == ParticleRuleSystemInterface::k_NoEffect)
		{
			return;
		}
		// The swirl shows and moves only in the frames that draw its dispenser. A dispenser that has a site and none of
		// it built hides its swirl, and the swirl does not move.
		const bool siteEmpty =
		    Locator::buildingDamageSystem::has_value() && Locator::buildingDamageSystem::value().SiteShowsNothing(entity);
		const bool drawn = drawList.Drawn(registry, entity) && !siteEmpty;
		particles.SetShown(dispenser->effect, drawn);
		if (drawn && seconds.has_value())
		{
			particles.ProcessByFrame(dispenser->effect, *seconds);
		}
	};
	// A dispenser that is not on the land's list is not drawn, so its swirl does not show with its last step
	const auto hideSwirls = [](std::span<const entt::entity> leftOut) {
		const auto& registry = Locator::entitiesRegistry::value();
		for (const auto entity : leftOut)
		{
			const auto* dispenser = registry.TryGet<const SpellDispenser>(entity);
			if (dispenser != nullptr && dispenser->effect != ParticleRuleSystemInterface::k_NoEffect)
			{
				Locator::particleRuleSystem::value().SetShown(dispenser->effect, false);
			}
		}
	};
	// The dispenser steps its swirl before it draws its building and the flames of the building
	walk.Add(local_draw_walk::Slot::BeforeModel, std::move(dispensers), stepSwirl, hideSwirls);
}

void MagicSystem::Reset()
{
	_swirlPace = {};
	_handEffectPace = {};
	_spells.clear();
	_links.clear();
	StopHoldLoop();
	// No hand holds a seed
	_acting.reset();
	if (Locator::entitiesRegistry::has_value())
	{
		EntityRegistry().Each<HandHeldSeed>([](HandHeldSeed& held) { held.seed = entt::null; });
	}
	_input = {};
	_actionDown = false;
	_fireBallPress.reset();
	_pour = {};
	_pourCreature = entt::null;
	_pouredSpell = entt::null;
	_rainWatchers.clear();
	_circle.reset();
	_turn = 0;
	_driven.reset();
	_lastHandPosition.reset();
	_lastFrameHandPosition.reset();
	_handVelocity = glm::vec3(0.0f);
	_handEffectPoint.reset();
	_handScale = 1.0f;
	_lastHandResult = HandResult::None;
	_world.Reset();
	_creatureCasts.clear();
}
