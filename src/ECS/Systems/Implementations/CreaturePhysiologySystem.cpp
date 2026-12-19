/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CreaturePhysiologySystem.h"

#include <cmath>

#include <algorithm>
#include <chrono>
#include <numbers>
#include <optional>
#include <string_view>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <glm/vec4.hpp>

#include "3D/ChimneySmoke.h"
#include "3D/CreatureBody.h"
#include "3D/DayNightClock.h"
#include "3D/LandIslandInterface.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureFart.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreaturePhysiology.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureSpells.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Archetypes/MobileObjectArchetype.h"
#include "ECS/Components/ChimneySmoke.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/CreatureSquat.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureBodyTurnRule.h"
#include "ECS/CreatureOwnValueRule.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "Graphics/Texture2D.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
namespace physiology = openblack::creature_physiology;

namespace
{
constexpr float k_TurnsPerSecond = 1.0f / std::chrono::duration<float>(TimeSystemInterface::k_TurnDuration).count();
/// Without a stage of growing up to go by, a creature's body works as a grown up's does
constexpr uint32_t k_GrownUpPhase = 13;
/// The time scale can't run more than this many turns of the body in a game turn
constexpr float k_MaxTimeScale = 3600.0f;

const GCreatureInfo* SpeciesInfo(CreatureType species)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& creatures = Locator::infoConstants::value().creature;
	const auto row = creature::InfoRow(species);
	return row < creatures.size() ? &creatures.at(row) : nullptr;
}

/// What the species' body is like, from its row of the game's creature table
physiology::Species SpeciesOf(CreatureType species)
{
	const auto* info = SpeciesInfo(species);
	if (info == nullptr)
	{
		return {};
	}
	return {
	    .startEnergy = info->startEnergy,
	    .startWarmth = info->startWarmth,
	    .comfortTemperature = info->comfortTemperature,
	    .secondsPerAgeTick = info->secondsPerAgeTick,
	    .growUpMinutes = info->growUpMinutes,
	    .lowEnergyThreshold = info->lowEnergyThreshold,
	    .exhaustionRate = info->exhaustionRate,
	    .secondsToDehydrate = info->secondsToDehydrate,
	    .strengthDecay = info->strengthDecay,
	    .carryStrengthMinutes = info->carryStrengthMinutes,
	    .energyDrain = info->energyDrain,
	    .fatBurn = info->fatBurn,
	    .overeatFatFactor = info->overeatFatFactor,
	    .sleepHeal = info->sleepHeal,
	    .sleepRecover = info->sleepRecover,
	    .sleepLength = info->sleepLength,
	    .foodToEnergy = info->foodToEnergy,
	    .pooPerEnergy = info->pooPerEnergy,
	};
}

uint32_t PhaseOf(ecs::Registry& registry, entt::entity entity)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(entity);
	return mind != nullptr ? mind->developmentPhase : k_GrownUpPhase;
}

bool IsNight()
{
	return Locator::skyClockSystem::has_value() && Locator::skyClockSystem::value().GetClock().IsVisualNight();
}

/// The seconds of game time in a whole day and night, which set how long a creature sleeps
float DayLength()
{
	return Locator::skyClockSystem::has_value() ? Locator::skyClockSystem::value().GetCycle().duration : DayCycle {}.duration;
}

float TemperatureAt(const glm::vec3& position)
{
	if (!Locator::weatherSystem::has_value())
	{
		return 0.0f;
	}
	// The creature feels the temperature of the air and of the climates where it stands
	return static_cast<float>(Locator::weatherSystem::value().GetClimateWeather(position, false).temperature);
}

bool IsMoving(const CreatureLocomotion* locomotion)
{
	return locomotion != nullptr && InMove(*locomotion);
}

/// The creature's body as its needs see it, and back
physiology::Shape ShapeOf(const Creature& creature)
{
	return {.fatness = creature.fatness, .strength = creature.strength, .size = creature.size, .shownSize = creature.shownSize};
}

/// Takes on a changed shape; returns whether its own size changed. The size that it shows follows at the start of its
/// next turn.
bool TakeShape(Creature& creature, CreatureMorph* morph, const physiology::Shape& shape)
{
	creature.fatness = shape.fatness;
	creature.strength = shape.strength;
	// The body shows a change of its strength by an amount at once. It shows the fade at the end of the turn.
	if (morph != nullptr && shape.shownStrength.has_value())
	{
		morph->strengthLook = creature_morph::StrengthLook(
		    *shape.shownStrength, ecs::archetypes::CreatureArchetype::SpeciesStrength(creature.species));
	}
	if (shape.size == creature.size)
	{
		return false;
	}
	creature.size = shape.size;
	return true;
}

void StartNeeds(CreatureNeeds& needs, const physiology::Species& species)
{
	if (!needs.started)
	{
		needs.needs = needs.kept.has_value() ? physiology::Start(species, *needs.kept) : physiology::Start(species);
		needs.kept.reset();
		needs.started = true;
	}
}

/// Where the creature faces on the land, for its rotation; its mesh looks back along +z
glm::vec3 AheadOf(const Transform& transform)
{
	auto ahead = -(transform.rotation * glm::vec3(0.0f, 0.0f, 1.0f));
	ahead.y = 0.0f;
	return glm::length(ahead) > 0.0f ? glm::normalize(ahead) : glm::vec3(0.0f, 0.0f, -1.0f);
}
/// The heading of the creature as the game keeps it. When it has no walk, the heading of where its rotation faces.
GameHeading HeadingOf(const ecs::Registry& registry, entt::entity creature, const Transform& transform)
{
	if (const auto* walk = registry.TryGet<const CreatureLocomotion>(creature); walk != nullptr)
	{
		return walk->heading;
	}
	const auto ahead = AheadOf(transform);
	return GameHeading::Of(ahead.x, ahead.z);
}
/// Where the creature's groin is as its body is posed at the end of its newest game turn; its feet when its species' bones
/// aren't known
glm::vec3 GroinOf(const ecs::Registry& registry, entt::entity creature, const Creature& self, const Transform& transform)
{
	const auto* animation = registry.TryGet<const CreatureAnimation>(creature);
	if (animation == nullptr || !Locator::resources::has_value())
	{
		return transform.position;
	}
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto rigId = creature::GetRigId(self.species);
	if (!rigs.Contains(rigId) || !rigs.Handle(rigId)->actionPoints.has_value())
	{
		return transform.position;
	}
	const auto pose = creature::TurnPose(animation->newerTurnPose, animation->boneMatrices,
	                                     creature::PlacementMatrix(transform.position, transform.rotation, transform.scale));
	const auto groin = rigs.Handle(rigId)->actionPoints->groin;
	return {creature::PosedBone(groin, pose.bones, pose.placement)[3]};
}
/// The name of the action that the creature's plan carries out, none without a plan
std::optional<std::string_view> PlanActionOf(const ecs::Registry& registry, entt::entity creature)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	if (mind == nullptr || !mind->planActive || !mind->planner.current.has_value() || !Locator::creatureMindSystem::has_value())
	{
		return std::nullopt;
	}
	const auto* tables = Locator::creatureMindSystem::value().GetTables();
	const auto action = mind->planner.current->action;
	if (tables == nullptr || action >= tables->actions.size())
	{
		return std::nullopt;
	}
	return std::string_view {tables->actions[action].name};
}
} // namespace

void CreaturePhysiologySystem::SaveState(reflection::BinaryWriter& out) const
{
	reflection::Save(out, _timeScale);
	reflection::Save(out, _owedTurns);
	reflection::Save(out, _fainting);
}

bool CreaturePhysiologySystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _timeScale);
	reflection::Load(in, _owedTurns);
	reflection::Load(in, _fainting);
	return !in.Failed();
}

void CreaturePhysiologySystem::ProcessTurn()
{
	BeginTurn();
	std::vector<entt::entity> creatures;
	Locator::entitiesRegistry::value().Each<const Creature>(
	    [&creatures](entt::entity entity, const Creature& /*creature*/) { creatures.push_back(entity); });
	for (const auto creature : creatures)
	{
		CreatureTurn(creature);
	}
}

void CreaturePhysiologySystem::BeginTurn()
{
	_owedTurns += _timeScale;
	_turns = static_cast<uint32_t>(std::floor(_owedTurns));
	_owedTurns -= static_cast<float>(_turns);
}

void CreaturePhysiologySystem::CreatureTurn(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto turns = _turns;
	const bool night = IsNight();
	const float dayLength = DayLength();
	bool resized = false;
	// The player's creature, whose size the creatures scripts scale to follow. The scale follows its own size, not the
	// size that a size spell gives it.
	std::optional<float> playersSize;
	if (Locator::playerSystem::has_value())
	{
		if (const auto players = Locator::playerSystem::value().GetPrimaryCreature(PlayerNames::PLAYER_ONE);
		    players.has_value() && registry.Valid(*players))
		{
			if (const auto* body = registry.TryGet<const Creature>(*players))
			{
				const auto* spells = registry.TryGet<const CreatureSpells>(*players);
				playersSize = spells != nullptr
				                  ? creature_spells::OwnSize(spells->spells, body->size, ecs::CreatureOwnValueRule())
				                  : body->size;
			}
		}
	}

	const auto bodyTurn = [&](Creature& creature, CreatureNeeds& needs) {
		const auto species = SpeciesOf(creature.species);
		StartNeeds(needs, species);
		auto* transform = registry.TryGet<Transform>(entity);
		needs.moving = IsMoving(registry.TryGet<const CreatureLocomotion>(entity));
		const auto phase = PhaseOf(registry, entity);
		if (needs.rest == CreatureNeeds::Rest::Awake)
		{
			needs.restTurns = 0;
			needs.rested = false;
		}

		const auto pace = physiology::PaceOfPlan(PlanActionOf(registry, entity));
		const physiology::Turn turn {
		    .moving = needs.moving,
		    .slowEnergyUse = pace.slowEnergyUse,
		    .fastGrowth = pace.fastGrowth,
		    .phase = phase,
		    .carriedWeight = needs.carriedWeight,
		    .temperature = transform != nullptr ? TemperatureAt(transform->position) : 0.0f,
		    .turnsPerSecond = k_TurnsPerSecond,
		};
		auto shape = ShapeOf(creature);
		// In Creature Isle, the body has no turn while the wide-screen bars of a script show, while a script controls the
		// creature, or while it walks back
		const bool bodyTurns = ecs::CreatureBodyTurns(registry, entity);
		const bool autoScaled = physiology::AutoScales({
		    .on = creature.autoScale.has_value(),
		    .playersCreature = playersSize.has_value(),
		    .held = registry.AllOf<InHand>(entity),
		    .networkGame = Locator::time::has_value() && Locator::time::value().IsNetworkGame(),
		});
		// While the hand of a player holds it to interact with it, its body's turns stand still: it lives no turns and
		// its body neither grows hungry, tired nor older
		const bool interacting =
		    Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsLocked(entity);
		for (uint32_t i = 0; i < (interacting ? 0 : turns); ++i)
		{
			if (autoScaled)
			{
				// The new size goes to the creature's own size. While a size spell is on it, the spell keeps the size
				// that it shows.
				const auto scaled = physiology::AutoScaledSize(shape.size, *playersSize, *creature.autoScale);
				if (auto* spells = registry.TryGet<CreatureSpells>(entity); spells != nullptr)
				{
					creature_spells::SetOwnSize(spells->spells, shape.size, scaled, ecs::CreatureOwnValueRule());
				}
				else
				{
					shape.size = scaled;
				}
			}
			if (bodyTurns)
			{
				physiology::TickTurn(needs.needs, shape, species, turn);
			}
			// Asleep or resting, it heals and rests, and may be ready to wake
			if (needs.rest == CreatureNeeds::Rest::Asleep || needs.rest == CreatureNeeds::Rest::Resting)
			{
				++needs.restTurns;
				needs.rested =
				    physiology::SleepTurn(needs.needs, species, shape.size, needs.restTurns, night, dayLength) || needs.rested;
			}
		}
		resized = TakeShape(creature, registry.TryGet<CreatureMorph>(entity), shape) || resized;

		needs.faint.reset();
		if (_fainting && needs.rest != CreatureNeeds::Rest::Unconscious)
		{
			const bool owned = creature.owner != PlayerNames::NEUTRAL;
			const bool computer =
			    Locator::playerSystem::has_value() && Locator::playerSystem::value().IsComputerPlayer(creature.owner);
			if (physiology::CanFaintFromNeeds(owned, computer, registry.AllOf<ScriptControlled>(entity)))
			{
				needs.faint = physiology::ShouldFaint(needs.needs, phase, owned);
			}
		}
	};
	if (registry.AllOf<Creature, CreatureNeeds>(entity))
	{
		bodyTurn(registry.Get<Creature>(entity), registry.Get<CreatureNeeds>(entity));
	}
	if (resized)
	{
		registry.SetDirty();
	}
	// The squats count real game turns. The time scale of the bodies has no effect on them
	StepSquat(entity);
}

void CreaturePhysiologySystem::StepSquat(entt::entity entity)
{
	if (!Locator::creatureMindSystem::has_value())
	{
		return;
	}
	const auto* tables = Locator::creatureMindSystem::value().GetTables();
	const auto fart = tables != nullptr ? creature_mind_tables::FindAction(*tables, "Fart") : std::nullopt;
	auto& registry = Locator::entitiesRegistry::value();
	const auto* mind = registry.TryGet<const CreatureMindState>(entity);
	if (mind == nullptr)
	{
		return;
	}
	// When the plan that made a fart smoke stops, the smoke stops at once
	if (auto* squat = registry.TryGet<CreatureSquat>(entity); squat != nullptr && registry.AllOf<ChimneySmoke>(entity))
	{
		if (!squat->smokePlan.has_value() ||
		    !creature_fart::SmokeContinues(*squat->smokePlan, mind->planActive, mind->planSerial))
		{
			squat->smokePlan.reset();
			registry.Remove<ChimneySmoke>(entity);
		}
	}
	const auto* animation = registry.TryGet<const CreatureAnimation>(entity);
	if (animation == nullptr || !creature_fart::PlaysSquatLoop(animation->body))
	{
		return;
	}
	// The creature counts the game turns of its squat loops
	auto* squat = registry.TryGet<CreatureSquat>(entity);
	if (squat == nullptr)
	{
		squat = &registry.Assign<CreatureSquat>(entity);
	}
	if (!creature_fart::CountTurn(squat->turns))
	{
		return;
	}
	// A fart makes a cloud. Any other squat drops a lump of poo
	const bool farting =
	    fart.has_value() && mind->planActive && mind->planner.current.has_value() && mind->planner.current->action == *fart;
	if (creature_fart::BurstOf(farting) == creature_fart::Burst::Cloud)
	{
		LetOutWind(entity);
	}
	else
	{
		DropPooLump(entity);
	}
}

void CreaturePhysiologySystem::LetOutWind(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* self = registry.TryGet<const Creature>(creature);
	const auto* transform = registry.TryGet<const Transform>(creature);
	if (self == nullptr || transform == nullptr || !Locator::gameRandom::has_value())
	{
		return;
	}
	const float size = ShownSize(*self);
	// A cloud of grey dust moves out behind the creature
	const auto heading = HeadingOf(registry, creature, *transform);
	auto& random = Locator::gameRandom::value();
	const auto velocities =
	    creature_fart::PuffVelocities(heading, size, [&random](float limit) { return random.GameFloatRand(limit); });
	if (Locator::liquidParticleSystem::has_value())
	{
		for (const auto& velocity : velocities)
		{
			Locator::liquidParticleSystem::value().Add(transform->position, velocity, size * creature_fart::k_PuffSize,
			                                           creature_fart::k_PuffColour, liquid_particles::Kind::Dust);
		}
	}
	// A new white smoke starts at the groin. It replaces the last smoke of the creature
	registry.AssignOrReplace<ChimneySmoke>(
	    creature, chimney_smoke::Create(GroinOf(registry, creature, *self, *transform), chimney_smoke::k_HomeSmoke,
	                                    [&random](float a, float b) { return random.CrtRandom(a, b); }));
	// The smoke continues only while the creature does the plan that made it
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	auto* squat = registry.TryGet<CreatureSquat>(creature);
	if (mind != nullptr && squat != nullptr)
	{
		squat->smokePlan = mind->planSerial;
	}
	// If the evil to good target of the body is evil, the villagers near it faint. The drawn axis can differ from the
	// target by a small amount, and the game does not use it here.
	const auto* morph = registry.TryGet<const CreatureMorph>(creature);
	if (morph != nullptr && creature_fart::Stinks(ecs::archetypes::CreatureArchetype::Targets(*self, *morph).evilGood) &&
	    Locator::reactionSystem::has_value())
	{
		// The reaction has no value of its own. The creature is the thing of the reaction, so it impresses a villager
		// by its size and its last action, as in all reactions that a creature makes
		Locator::reactionSystem::value().Create(
		    {.initiator = creature, .type = Reaction::Fainting, .player = self->owner, .position = transform->position});
	}
}

float CreaturePhysiologySystem::Eat(entt::entity creature, float foodValue)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* self = registry.TryGet<Creature>(creature);
	auto* needs = registry.TryGet<CreatureNeeds>(creature);
	if (self == nullptr || needs == nullptr)
	{
		return 0.0f;
	}
	const auto species = SpeciesOf(self->species);
	StartNeeds(*needs, species);
	auto shape = ShapeOf(*self);
	const auto energy = physiology::Eat(needs->needs, shape, species, foodValue);
	if (TakeShape(*self, registry.TryGet<CreatureMorph>(creature), shape))
	{
		registry.SetDirty();
	}
	return energy;
}

float CreaturePhysiologySystem::MealEnergy(entt::entity creature, float foodValue) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* self = registry.TryGet<const Creature>(creature);
	if (self == nullptr)
	{
		return 0.0f;
	}
	return physiology::MealEnergy(ShapeOf(*self), SpeciesOf(self->species), foodValue);
}

void CreaturePhysiologySystem::Drink(entt::entity creature)
{
	if (auto* needs = Locator::entitiesRegistry::value().TryGet<CreatureNeeds>(creature))
	{
		physiology::Drink(needs->needs);
	}
}

void CreaturePhysiologySystem::StartBody(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* self = registry.TryGet<const Creature>(creature);
	auto* needs = registry.TryGet<CreatureNeeds>(creature);
	if (self != nullptr && needs != nullptr)
	{
		StartNeeds(*needs, SpeciesOf(self->species));
	}
}

void CreaturePhysiologySystem::SitTurn(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* self = registry.TryGet<const Creature>(creature);
	auto* needs = registry.TryGet<CreatureNeeds>(creature);
	if (self == nullptr || needs == nullptr)
	{
		return;
	}
	const auto species = SpeciesOf(self->species);
	StartNeeds(*needs, species);
	physiology::SitTurn(needs->needs, species);
}

void CreaturePhysiologySystem::DropPooLump(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* needs = registry.TryGet<CreatureNeeds>(creature);
	const auto* self = registry.TryGet<const Creature>(creature);
	const auto* transform = registry.TryGet<const Transform>(creature);
	if (needs == nullptr || self == nullptr || transform == nullptr)
	{
		return;
	}
	physiology::Poo(needs->needs);
	// Every lump counts among the creature's poos
	player_statistics::CountCreaturePoo(registry, creature);
	// The desire to poo becomes zero and stops for a time
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().ChangeDesires(creature, [](creature_desires::Desires& desires) {
			desires[creature_desires::Desire::Poo].value = 0.0f;
			creature_desires::Suppress(desires, creature_desires::Desire::Poo, physiology::k_PooHoldsDesireBackSeconds,
			                           k_TurnsPerSecond);
		});
	}
	// The lump comes out at the groin as the body squats, turned any way, and is thrown back along the ground
	if (!Locator::infoConstants::has_value() || !Locator::gameRandom::has_value())
	{
		return;
	}
	const auto lump = physiology::PooLumpOf(GroinOf(registry, creature, *self, *transform),
	                                        HeadingOf(registry, creature, *transform), ShownSize(*self));
	const auto yaw = Locator::gameRandom::value().GameFloatRand(2.0f * std::numbers::pi_v<float>);
	const auto entity =
	    ecs::archetypes::MobileObjectArchetype::Create(lump.position, MobileObjectInfo::LumpOfPoo, yaw, lump.scale);
	if (Locator::dynamicsSystem::has_value())
	{
		Locator::dynamicsSystem::value().InitialisePhysics(entity, {.velocity = lump.velocity, .thrower = creature});
	}
}

void CreaturePhysiologySystem::EmptyBowels(entt::entity creature)
{
	if (auto* needs = Locator::entitiesRegistry::value().TryGet<CreatureNeeds>(creature); needs != nullptr)
	{
		physiology::Poo(needs->needs);
	}
}

void CreaturePhysiologySystem::WakeFromFaint(entt::entity creature)
{
	if (auto* needs = Locator::entitiesRegistry::value().TryGet<CreatureNeeds>(creature))
	{
		physiology::WakeFromFaint(needs->needs);
		needs->faint.reset();
	}
}

void CreaturePhysiologySystem::FinishAction(entt::entity creature, std::string_view action)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* self = registry.TryGet<Creature>(creature);
	auto* needs = registry.TryGet<CreatureNeeds>(creature);
	if (self == nullptr || needs == nullptr || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& actions = Locator::infoConstants::value().creatureAction;
	const auto found = std::ranges::find_if(actions, [action](const auto& row) {
		return std::string_view(row.name.data(), strnlen(row.name.data(), row.name.size())) == action;
	});
	if (found == actions.end())
	{
		return;
	}
	auto shape = ShapeOf(*self);
	physiology::ApplyActionCost(
	    needs->needs, shape,
	    {.strengthGain = found->strengthGain, .energyCost = found->energyCost, .exhaustionCost = found->exhaustionCost},
	    PhaseOf(registry, creature));
	if (TakeShape(*self, registry.TryGet<CreatureMorph>(creature), shape))
	{
		registry.SetDirty();
	}
}

void CreaturePhysiologySystem::ModifyStrength(entt::entity creature, float amount)
{
	if (auto* self = Locator::entitiesRegistry::value().TryGet<Creature>(creature))
	{
		auto shape = ShapeOf(*self);
		physiology::ModifyStrength(shape, amount);
		self->strength = shape.strength;
		ecs::archetypes::CreatureArchetype::ShowStrength(creature);
	}
}

void CreaturePhysiologySystem::GainStrengthOf(entt::entity creature, std::string_view action)
{
	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& actions = Locator::infoConstants::value().creatureAction;
	const auto found = std::ranges::find_if(actions, [action](const auto& row) {
		return std::string_view(row.name.data(), strnlen(row.name.data(), row.name.size())) == action;
	});
	if (found != actions.end())
	{
		ModifyStrength(creature, found->strengthGain);
	}
}

void CreaturePhysiologySystem::SetTimeScale(float scale)
{
	_timeScale = std::clamp(scale, 0.0f, k_MaxTimeScale);
}

float CreaturePhysiologySystem::GetTimeScale() const
{
	return _timeScale;
}

void CreaturePhysiologySystem::SetFaintingEnabled(bool enabled)
{
	_fainting = enabled;
}

bool CreaturePhysiologySystem::IsFaintingEnabled() const
{
	return _fainting;
}
