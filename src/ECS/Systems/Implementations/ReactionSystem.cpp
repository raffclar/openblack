/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ReactionSystem.h"

#include <cassert>
#include <cstring>

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/MapCoords.h"
#include "Animals/PredatorRules.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureFireReaction.h"
#include "Creature/CreatureLocomotion.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureReactionRules.h"
#include "Creature/CreatureTeleportAgendas.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureArena.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/MagicForest.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownAggression.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/TykeMaster.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/CreatureSight.h"
#include "ECS/DyingVillager.h"
#include "ECS/FightWatchRules.h"
#include "ECS/GamePlayers.h"
#include "ECS/ListOrder.h"
#include "ECS/Map.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/PlayerRelations.h"
#include "ECS/PlayerTowns.h"
#include "ECS/ReactionGroups.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ScaffoldImpressionRules.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/ArtefactSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownDesire.h"
#include "ECS/TownHomes.h"
#include "ECS/WorkshopRules.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Magic/AreaEffect.h"
#include "Magic/Impressiveness.h"
#include "Magic/ReactionRules.h"
#include "Magic/ReactionTimingRules.h"
#include "Magic/ShieldRules.h"
#include "Magic/TownBelief.h"
#include "Magic/VillagerReactionRules.h"
#include "ObjectMeasures.h"
#include "Physics/LivingRules.h"
#include "VillagerBreeding.h"
#include "VillagerCreatureReactions.h"
#include "VillagerDisciples.h"
#include "VillagerFire.h"
#include "VillagerFood.h"
#include "VillagerForester.h"
#include "VillagerMourning.h"
#include "VillagerPhysics.h"
#include "VillagerReactions.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace villager_reaction = openblack::magic::villager_reaction;
namespace reaction_timing = openblack::magic::reaction_timing;

namespace
{
/// Whole seconds of game turns, at the game's ten turns a second
constexpr uint32_t k_TurnsPerSecond = 10;
/// A creature's way of moving, as those fleeing it see it: ten metres the way it faces
constexpr float k_CreatureFacingMetres = 10.0f;

/// The seed in the hand that cast a miracle, if the miracle has one
SpellSeed* SeedOf(ecs::Registry& registry, entt::entity spell)
{
	const auto* miracle = registry.Valid(spell) ? registry.TryGet<const ecs::components::Spell>(spell) : nullptr;
	return miracle != nullptr && registry.Valid(miracle->seed) ? registry.TryGet<SpellSeed>(miracle->seed) : nullptr;
}

/// Where a town's centre stands, if it has one
std::optional<glm::vec3> TownCentreOf(ecs::Registry& registry, uint32_t townId)
{
	std::optional<glm::vec3> found;
	registry.Each<const Abode, const Transform>([&](entt::entity, const Abode& abode, const Transform& transform) {
		if (!found.has_value() && abode.type == AbodeNumber::TownCentre && abode.townId == townId)
		{
			found = transform.position;
		}
	});
	return found;
}

const ReactionInfo* InfoOf(Reaction type)
{
	if (!Locator::infoConstants::has_value() || type == Reaction::None)
	{
		return nullptr;
	}
	const auto& table = Locator::infoConstants::value().reaction;
	const auto index = static_cast<size_t>(type);
	return index < table.size() ? &table.at(index) : nullptr;
}

/// The living table of a villager or creature
const GLivingInfo* LivingInfoOf(const ecs::Registry& registry, entt::entity entity)
{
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

/// Whether a reaction reaches a kind of living thing. Villagers and creatures take every kind. An animal gives every
/// other kind the priority 0, so it takes only these kinds:
/// - It flees a thing to flee, a miracle to flee, a creature, a fire, a falling tree and a hunter.
/// - It flees a thing that flies at it when the thing is near.
/// - It looks at a thing to look at.
/// - It goes to food that interests it.
bool Reaches(const ecs::Registry& registry, entt::entity entity, Reaction type)
{
	if (registry.AnyOf<Villager, Creature>(entity))
	{
		return true;
	}
	switch (type)
	{
	case Reaction::FleeFromObject:
	case Reaction::LookAtObject:
	case Reaction::FleeFromSpell:
	case Reaction::ReactToCreature:
	case Reaction::ReactToFood:
	case Reaction::ReactToFlyingObject:
	case Reaction::ReactToFire:
	case Reaction::AvoidFallingTree:
	case Reaction::FleeFromPredator:
		return registry.AllOf<Animal>(entity);
	default:
		return false;
	}
}

/// Whether a kind of living thing reacts to a kind of reaction at all, by its table's flags in the reactions' order
bool Reacts(const GLivingInfo& info, Reaction type)
{
	constexpr size_t k_Flags = sizeof(IsReacting) / sizeof(uint32_t);
	std::array<uint32_t, k_Flags> flags {};
	std::memcpy(flags.data(), &info.isReacting, sizeof(IsReacting));
	const auto index = static_cast<size_t>(type);
	return index < flags.size() && flags.at(index) != 0;
}

/// The shields' own reactions, which their villagers take up through the shields
bool ShieldKind(Reaction type)
{
	return type == Reaction::ReactToMagicShield || type == Reaction::ReactToMagicShieldStruck ||
	       type == Reaction::ReactToMagicShieldDestroyed;
}

villager_reaction::Distance DistanceOf(const ReactionInfo& info)
{
	return {.maxDistance = info.maxReactionDistance, .importance = info.howImportantIsDistance};
}

/// A map position as a point across the land in metres, at height 0
glm::vec3 FlatPoint(const map_coords::MapCoords& place)
{
	return {map_coords::ToMetres(place.x), 0.0f, map_coords::ToMetres(place.z)};
}

/// Who is reacting, as the reaction's timing tells them apart
reaction_timing::Reacting WhoOf(const ecs::Registry& registry, entt::entity living)
{
	if (registry.AllOf<Villager>(living))
	{
		return reaction_timing::Reacting::Villager;
	}
	return registry.AllOf<Creature>(living) ? reaction_timing::Reacting::Creature : reaction_timing::Reacting::Other;
}

/// Where a thing is, as the map keeps it, in metres: a creature is where its last turn put it, not where its walk moved
/// its body since then. The height is the height of the body.
glm::vec3 MapPlaceInMetres(const ecs::Registry& registry, entt::entity thing)
{
	const auto place = ecs::thing_map_place::Of(registry, thing);
	return {map_coords::ToMetres(place.x), registry.Get<const Transform>(thing).position.y, map_coords::ToMetres(place.z)};
}

/// Where a thing is now, as the turn knows it. A hand is at the point under the cursor that the last report of its player
/// gave, not at its drawn place, which follows the pointer of one computer only. Any other thing is at its map position.
/// Empty when the thing has no place.
std::optional<glm::vec3> TurnPlaceOf(const ecs::Registry& registry, entt::entity thing)
{
	if (thing == entt::null || !registry.Valid(thing))
	{
		return std::nullopt;
	}
	if (const auto* reported = registry.TryGet<const ReportedHand>(thing))
	{
		return reported->collidePoint;
	}
	if (registry.AllOf<Transform>(thing))
	{
		return MapPlaceInMetres(registry, thing);
	}
	return std::nullopt;
}

/// Where a thing is now, as TurnPlaceOf gives it, as a map position with altitude 0. A thing with a map position gives
/// that map position, not the map position of its metres.
std::optional<map_coords::MapCoords> TurnMapPlaceOf(const ecs::Registry& registry, entt::entity thing)
{
	if (thing == entt::null || !registry.Valid(thing))
	{
		return std::nullopt;
	}
	if (const auto* reported = registry.TryGet<const ReportedHand>(thing))
	{
		return map_coords::FromMetres({reported->collidePoint.x, reported->collidePoint.z});
	}
	if (registry.AllOf<Transform>(thing))
	{
		return ecs::thing_map_place::Of(registry, thing);
	}
	return std::nullopt;
}

/// Where a reaction is, as a map position with altitude 0
map_coords::MapCoords MapPlaceOf(const ReactionSystem::Active& reaction)
{
	return reaction.mapPlace.value_or(map_coords::FromMetres({reaction.source.position.x, reaction.source.position.z}));
}

/// Where the thing a reaction is about is now: the thing itself while it is there, else where the reaction is
glm::vec3 ThingAt(const ecs::Registry& registry, const ReactionSystem::Active& reaction)
{
	return TurnPlaceOf(registry, reaction.source.initiator).value_or(reaction.source.position);
}

/// Where the thing a reaction is about is now, as ThingAt gives it, as a map position with altitude 0
map_coords::MapCoords ThingMapAt(const ecs::Registry& registry, const ReactionSystem::Active& reaction)
{
	return TurnMapPlaceOf(registry, reaction.source.initiator).value_or(MapPlaceOf(reaction));
}

/// Whether what a living reacts to has gone: deleted, or a villager dying
bool ThingGone(const ecs::Registry& registry, entt::entity thing)
{
	if (thing == entt::null)
	{
		return false;
	}
	if (!registry.Valid(thing))
	{
		return true;
	}
	return ecs::IsDyingVillager(registry, thing);
}

/// Whether the deletion of a thing stops the living things that react to the reactions that the thing made. These things
/// stop them as they go:
/// - A creature.
/// - A building, a field, a fish farm, a feature, a forest, a rock, a dead tree, a teleport stone, a totem, a football
///   pitch, a spell dispenser, a worship site and its altar.
/// - A temple and its heart, a puzzle totem, a miracle icon of a town centre or a worship site, and a vortex.
/// - A magic tree, a miracle, a shield and an arena.
/// - A pot that called the living to it, for all its reactions. This stays after the time of the call ends.
/// The reactions of any other thing go without a stop, such as those of a villager, an animal, a tree or a ball.
[[nodiscard]] bool DeletionStopsGroup(const ecs::Registry& registry, entt::entity thing)
{
	if (thing == entt::null || !registry.Valid(thing))
	{
		return false;
	}
	if (registry.AnyOf<Creature, Abode, Field, FishFarm, Feature, Flowers, AnimatedStatic, BigForest, MobileStatic, Rock,
	                   DeadTree, TeleportStone, VillageTotem, FootballPitch, SpellDispenser, WorshipSite>(thing) ||
	    registry.AnyOf<MagicTree, Spell, MagicShield, CreatureArena>(thing) ||
	    registry.AnyOf<WorshipAltar, Temple, TempleHeart, PuzzleTotem, TownCentreIcon, WorshipIcon, Vortex>(thing))
	{
		return true;
	}
	const auto* pot = registry.TryGet<const Pot>(thing);
	return pot != nullptr && pot->calling;
}

/// What a living weighs about a predator it reacts to
reaction_timing::PredatorWatch PredatorWatchOf(const ecs::Registry& registry, entt::entity living, entt::entity predator,
                                               const ReactionInfo& info)
{
	reaction_timing::PredatorWatch watch {.leastRunDistance = info.minDistanceToRunAwayFromObject};
	if (predator == entt::null || !registry.Valid(predator) || !registry.AllOf<Transform>(predator) ||
	    !registry.AllOf<Transform>(living))
	{
		return watch;
	}
	// Both at their map positions: a hunter that walked this turn is where its walk took it. Each point has the height
	// of the land at the map position plus the altitude
	const auto predatorAt = ecs::thing_map_place::PointOf(registry, predator);
	const auto livingAt = ecs::thing_map_place::PointOf(registry, living);
	watch.animal = registry.AllOf<Animal>(predator);
	watch.distance =
	    gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, living), ecs::thing_map_place::Of(registry, predator));
	if (watch.animal && Locator::animalSystem::has_value())
	{
		// An animal by its own speed and step
		const auto& animalSystem = Locator::animalSystem::value();
		const auto step = animalSystem.MovementOf(predator);
		watch.speed = animals::predators::SpeedMetresPerSecond(animalSystem.SpeedOf(predator));
		watch.comingAt = reaction_timing::ComingAt(predatorAt, glm::vec2(step.x, step.z), livingAt);
	}
	else if (const auto* walker = registry.TryGet<const WallHug>(predator))
	{
		watch.speed = walker->speed;
		watch.comingAt = reaction_timing::ComingAt(predatorAt, glm::vec2(walker->step), livingAt);
	}
	if (const auto* action = registry.TryGet<const LivingAction>(living);
	    action != nullptr && registry.AllOf<Villager>(living) && Locator::livingActionSystem::has_value())
	{
		const auto& states = Locator::livingActionSystem::value();
		const auto top = states.VillagerGetState(*action, LivingAction::Index::Top);
		// The state it is to end up in: the state it is in when that is one of its own, else the one it is heading for
		const auto final = states.VillagerGetFinalState(*action);
		watch.lookingAtThing = top == VillagerStates::LookingAtObjectReaction;
		watch.hidingOrLooking =
		    final == VillagerStates::GoAndHideInNearbyBuilding || final == VillagerStates::LookToSeeIfItIsSafe;
		watch.lookingIfSafe = final == VillagerStates::LookToSeeIfItIsSafe;
	}
	// An animal looks at a thing while it keeps one of the reactions to look at something
	if (const auto* state = registry.TryGet<const LivingReaction>(living);
	    state != nullptr && state->reaction != 0 && registry.AllOf<Animal>(living))
	{
		watch.lookingAtThing = reaction_timing::LooksAtThing(state->type);
	}
	return watch;
}

/// The plan a creature is carrying out, if any
const creature_planner::Plan* CurrentPlanOf(const ecs::Registry& registry, entt::entity creature)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return mind != nullptr && mind->planner.current.has_value() ? &*mind->planner.current : nullptr;
}

/// Whether the creature's plan is an action of the game's table by its name
bool PlanIs(const ecs::Registry& registry, entt::entity creature, std::string_view action)
{
	const auto* plan = CurrentPlanOf(registry, creature);
	if (plan == nullptr || !Locator::creatureMindSystem::has_value())
	{
		return false;
	}
	const auto* tables = Locator::creatureMindSystem::value().GetTables();
	return tables != nullptr && plan->action < tables->actions.size() && tables->actions[plan->action].name == action;
}

/// Whether a creature sees a point: near enough the way its head looks, or the way its body faces when it looks at
/// nothing, or in its own map cell
bool CreatureSees(const ecs::Registry& registry, entt::entity creature, const glm::vec3& point)
{
	return ecs::creature_sight::CanSeePos(registry, creature, glm::vec2(point.x, point.z));
}

/// Whether the player of a reaction is an ally of the player of a creature, by the strength of the alliance that the
/// player of the reaction has
bool AlliedTo(PlayerNames reactionPlayer, PlayerNames creatureOwner)
{
	return Locator::playerSystem::has_value() &&
	       player_relations::IsAlly(Locator::playerSystem::value().AllyStrength(reactionPlayer, creatureOwner));
}

/// In Creature Isle, whether a creature is the master of a tyke
bool IsMasterOf(const ecs::Registry& registry, entt::entity master, entt::entity tyke)
{
	const auto* link = registry.TryGet<const TykeMaster>(tyke);
	return link != nullptr && link->master == master;
}

/// What a creature knows as it weighs a reaction
creature_reaction::Facts CreatureFactsOf(const ecs::Registry& registry, entt::entity creature,
                                         const ReactionSystem::Active& reaction, const ReactionInfo& info, uint32_t turn,
                                         creature_reaction::LookOverRule lookOver)
{
	const auto& source = reaction.source;
	const auto& body = registry.Get<const Creature>(creature);
	const auto thing = source.initiator;
	const bool there = thing != entt::null && registry.Valid(thing);
	const bool computer = Locator::playerSystem::has_value()
	                          ? Locator::playerSystem::value().IsComputerPlayer(body.owner)
	                          : body.owner != PlayerNames::PLAYER_ONE && body.owner != PlayerNames::NEUTRAL;
	creature_reaction::Facts facts {
	    .tablePriority = static_cast<uint8_t>(std::min<uint32_t>(info.priority, 255)),
	    .humanPlayer = !computer,
	    .otherPlayers = !source.playerless && source.player != body.owner,
	    .seesThing = CreatureSees(registry, creature, ThingAt(registry, reaction)),
	    .thingIsSelf = thing == creature,
	    .thingGone = !there,
	    .thingIsCreature = there && registry.AllOf<Creature>(thing),
	    .turn = turn,
	    .catching = PlanIs(registry, creature, "Catch"),
	    .fighting = PlanIs(registry, creature, "Fight"),
	};
	if (const auto* state = registry.TryGet<const LivingReaction>(creature))
	{
		facts.sawFlying = state->sawFlying;
		facts.sawCrushed = state->sawCrushed;
	}
	if (const auto* plan = CurrentPlanOf(registry, creature))
	{
		facts.angry = plan->desire == creature_desires::Desire::Anger;
	}
	if (facts.thingIsCreature && Locator::creatureFightSystem::has_value())
	{
		facts.thingFightsSelf = Locator::creatureFightSystem::value().OpponentOf(thing) == std::optional(creature);
	}
	if (source.type == Reaction::ReactToFlyingObject && there)
	{
		const auto* entry = Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().Find(thing) : nullptr;
		facts.thrownFromHand = entry != nullptr && entry->Has(ecs::PhysicsEntry::k_FromHand);
		// An alliance changes only the rule for a flying thing
		facts.alliedPlayers = facts.otherPlayers && AlliedTo(source.player, body.owner);
		facts.inTheAir = ecs::villager_physics::IsActuallyInTheAir(thing);
	}
	if (source.type == Reaction::ReactToCreature)
	{
		// A forced plan keeps it from looking over another creature, even when the leash leads the plan
		const auto* mind = registry.TryGet<const CreatureMindState>(creature);
		facts.planForced = mind != nullptr && mind->planForced;
		facts.hasOpponent =
		    Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().OpponentOf(creature).has_value();
		const auto* plan = CurrentPlanOf(registry, creature);
		facts.planActsOnThing = plan != nullptr && there && plan->object == std::optional(entt::to_integral(thing));
		facts.thingIsMasterOrTyke = there && (IsMasterOf(registry, thing, creature) || IsMasterOf(registry, creature, thing));
		const auto* leash = registry.TryGet<const CreatureLeash>(creature);
		facts.leashTied =
		    lookOver.tiedLeashStops && leash != nullptr && leash->worn.has_value() && leash->worn->tiedTo.has_value();
	}
	if (source.type == Reaction::ReactToHandPickUp && there)
	{
		const auto* grab = registry.TryGet<const HandGrab>(thing);
		facts.ownPlayersHand = registry.AllOf<Hand>(thing) && source.player == body.owner;
		facts.handHolds = grab != nullptr && registry.Valid(grab->object) &&
		                  (grab->state == HandGrab::State::Holding || grab->state == HandGrab::State::ReadyToThrow ||
		                   grab->state == HandGrab::State::LettingGo);
	}
	return facts;
}

/// How many turns a creature waits before it looks the same creature over again, by its species
uint32_t InspectWaitTurns(const ecs::Registry& registry, entt::entity creature)
{
	if (!Locator::infoConstants::has_value())
	{
		return 0;
	}
	const auto row = creature::InfoRow(registry.Get<const Creature>(creature).species);
	const auto* speciesInfo = LoadedCreatureRow(row);
	return speciesInfo != nullptr ? creature_reaction::InspectWaitTurns(speciesInfo->inspectCreatureSeconds, k_TurnsPerSecond)
	                              : 0;
}

/// What a creature does on taking up a reaction, for the kinds whose rules are its own; none for fire, teleport stones and
/// miracles
std::optional<creature_reaction::Setup> CreatureSetupOf(const ecs::Registry& registry, const ReactionSystem::Active& reaction)
{
	const auto thing = reaction.source.initiator;
	const bool inTheAir = reaction.source.type == Reaction::ReactToFlyingObject && thing != entt::null &&
	                      registry.Valid(thing) && ecs::villager_physics::IsActuallyInTheAir(thing);
	return creature_reaction::SetupFor(reaction.source.type, inTheAir);
}

/// Whether a creature ignores a nice miracle or a shield of a different god that is not an ally of its god
bool IgnoresNiceMiracle(const ecs::Registry& registry, entt::entity creature, const ReactionSystem::Source& source)
{
	const auto owner = registry.Get<const Creature>(creature).owner;
	if (!creature_reaction::IgnoresNiceMiracle(!source.playerless, source.player, owner,
	                                           !source.playerless && AlliedTo(source.player, owner)))
	{
		return false;
	}
	const auto* link = registry.TryGet<const TykeMaster>(creature);
	const bool foodForTyke =
	    link != nullptr && registry.Valid(link->master) && PlanIs(registry, link->master, creature_reaction::k_FoodCast);
	return !creature_reaction::TykeHeedsEachGod(registry.AllOf<Tyke>(creature), foodForTyke);
}

/// Whether a creature keeps a reaction it takes up: not a nice miracle or shield that it ignores, nor a magic tree's,
/// nor the kinds it heeds without keeping
bool CreatureKeeps(const ecs::Registry& registry, entt::entity creature, const ReactionSystem::Active& reaction)
{
	const auto& source = reaction.source;
	const bool nice = source.type == Reaction::LookAtNiceSpell || source.type == Reaction::ReactToImpressiveSpell ||
	                  source.type == Reaction::ReactToMagicShield;
	if ((nice && IgnoresNiceMiracle(registry, creature, source)) || source.type == Reaction::ReactToMagicTree)
	{
		return false;
	}
	const auto setup = CreatureSetupOf(registry, reaction);
	return !setup.has_value() || setup->keeps;
}

/// The kinds of reaction a living thing took up lately: a villager's shared with the shields
villager_reaction::Memory& MemoryOf(ecs::Registry& registry, entt::entity living, LivingReaction& state)
{
	if (!registry.AllOf<Villager>(living))
	{
		return state.creatureMemory;
	}
	auto* memory = registry.TryGet<VillagerReactionMemory>(living);
	if (memory == nullptr)
	{
		memory = &registry.Assign<VillagerReactionMemory>(living);
	}
	return memory->memory;
}

/// A creature copying the player takes up only reactions more urgent than this
constexpr uint32_t k_LeastPriorityWhileMimicking = 150;

/// Whether a living thing may take up a kind of reaction now: a villager able and alive and in a state that allows it, a
/// creature not fighting or out cold, and while copying the player only for the most urgent kinds
bool Available(const ecs::Registry& registry, entt::entity entity, Reaction type)
{
	if (registry.AllOf<Villager>(entity))
	{
		return villager_reactions::Available(entity, type);
	}
	if (registry.AllOf<Animal>(entity))
	{
		return Locator::animalSystem::has_value() && Locator::animalSystem::value().IsAvailableForReaction(entity);
	}
	if (!registry.AllOf<Creature>(entity))
	{
		return false;
	}
	// Only the duel keeps a creature from reactions. Before the duel and after it, the other creature takes them up. The
	// creature that started the fight is refused below.
	if (Locator::creatureFightSystem::has_value())
	{
		const auto& fights = Locator::creatureFightSystem::value();
		if (fights.IsDuelling(entity) || fights.IsKnockedOut(entity))
		{
			return false;
		}
	}
	// Nor does one a script has told to take no notice, or controls, one in a fight or whose opponent is, or one out cold
	// in a faint
	if (registry.AnyOf<CreatureReactionsOff, ScriptControlled>(entity))
	{
		return false;
	}
	// Nor does one with no life left, one that the hand holds, or one that a teleport stone carries
	const auto* needs = registry.TryGet<const CreatureNeeds>(entity);
	const bool held = Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsLocked(entity);
	// A stone controls the creature only while its plan still has a step of the teleport to do
	const auto* plans = registry.TryGet<const CreatureMindState>(entity);
	const bool teleporting =
	    registry.AllOf<TeleportTraveller>(entity) && plans != nullptr && creature_mind::StoneControls(plans->idle);
	if (!creature_reaction::BodyFree(
	        {.life = needs != nullptr ? needs->needs.life : 1.0f, .heldByHand = held, .teleporting = teleporting}))
	{
		return false;
	}
	// Nor does one that won or lost a fight by a knock-out, until what the knock-out made it do is over
	if (registry.AllOf<CreatureAfterFight>(entity))
	{
		return false;
	}
	// Nor does one in an emergency, until it stops what it does
	if (const auto* mind = registry.TryGet<const CreatureMindState>(entity); mind != nullptr && mind->emergencyRunning)
	{
		return false;
	}
	// Nor does one with a forced plan, unless the leash leads the plan
	if (const auto* mind = registry.TryGet<const CreatureMindState>(entity);
	    mind != nullptr && !creature_reaction::PlanFree({.forced = mind->planForced,
	                                                     .ledByLeash = creature_leash::LeadsPlan(mind->leashLead),
	                                                     .tyke = registry.AllOf<Tyke>(entity)}))
	{
		return false;
	}
	// Nor does one whose plan is a fight. Nor does the creature that started a fight, whatever its plan, until it stops
	// what it did.
	const auto* fight = registry.TryGet<const CreatureFighting>(entity);
	if (PlanIs(registry, entity, "Fight") || (fight != nullptr && LeadsFight(*fight)))
	{
		return false;
	}
	if (Locator::creatureFightSystem::has_value())
	{
		if (const auto opponent = Locator::creatureFightSystem::value().OpponentOf(entity);
		    opponent.has_value() && registry.Valid(*opponent) && PlanIs(registry, *opponent, "Fight"))
		{
			return false;
		}
	}
	if (const auto* mind = registry.TryGet<const CreatureMindState>(entity);
	    mind != nullptr && mind->idle.activity == creature_mind::Activity::Faint)
	{
		return false;
	}
	// In Creature Isle, nor does one with the mark that it fainted, which the act on a thing in the hand also sets
	if (Locator::creatureMindSystem::has_value() && Locator::creatureMindSystem::value().FaintMarkStopsReactions(entity))
	{
		return false;
	}
	if (const auto* mind = registry.TryGet<const CreatureMindState>(entity);
	    mind != nullptr && mind->learnt.has_value() && mind->learnt->mimicry.has_value())
	{
		const auto* info = InfoOf(type);
		return info != nullptr && info->priority > k_LeastPriorityWhileMimicking;
	}
	return true;
}

/// A villager that the hand cannot reach (at home, in a hand, or hiding in a building), or one of the kinds of reaction
/// only believed in, is impressed by what it sees without taking the reaction up
/// The table of a thing in the world that gives how impressive it is: its row of the world's things, or for an animal its
/// row of the animals' table
const GObjectInfo* ImpressingInfoOf(const ecs::Registry& registry, entt::entity thing)
{
	if (const auto* info = ecs::world_objects::InfoOf(thing))
	{
		return info;
	}
	const auto* animal = registry.TryGet<const Animal>(thing);
	if (animal == nullptr || !Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& rows = Locator::infoConstants::value().animal;
	const auto row = static_cast<size_t>(animal->type);
	return row < rows.size() ? &rows.at(row) : nullptr;
}

/// The value of the preaching of a missionary, from the row of its villager at this time. The villager can change its
/// tribe after the preaching starts. A preaching with no villager has the value 0.
float PreachingValueOf(const ecs::Registry& registry, entt::entity control)
{
	const auto* preaching =
	    control != entt::null && registry.Valid(control) ? registry.TryGet<const MissionaryControl>(control) : nullptr;
	if (preaching == nullptr || !registry.Valid(preaching->villager) || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	const auto* villager = registry.TryGet<const Villager>(preaching->villager);
	if (villager == nullptr)
	{
		return 0.0f;
	}
	const auto* row = GVillagerInfo::FindRow(RowOf(*villager, GVillagerInfo::Find));
	return row != nullptr ? row->missionaryImpressiveValue : 0.0f;
}

bool BelievesWithoutReacting(const ecs::Registry& registry, entt::entity entity, Reaction type)
{
	if (!registry.AllOf<Villager>(entity))
	{
		return false;
	}
	if (type == Reaction::ReactToMagicWaterPuttingOutFire || type == Reaction::ReactToMissionary ||
	    type == Reaction::ReactToFightWon)
	{
		return true;
	}
	if (registry.AnyOf<AtHome, InHand>(entity))
	{
		return true;
	}
	const auto* action = registry.TryGet<const LivingAction>(entity);
	return action != nullptr && Locator::livingActionSystem::has_value() &&
	       Locator::livingActionSystem::value().VillagerGetState(*action, LivingAction::Index::Top) ==
	           VillagerStates::GoAndHideInNearbyBuilding;
}

/// How urgent a hunter's reaction is to a living thing: a villager by how it sees the hunter, another hunter by their
/// strengths, anything else by how fast the hunter goes
uint8_t PredatorPriority(const ecs::Registry& registry, entt::entity living, entt::entity hunter, const ReactionInfo& info)
{
	namespace predators = animals::predators;
	const bool hunterAnimal = hunter != entt::null && registry.Valid(hunter) && registry.AllOf<Animal, Transform>(hunter);
	const auto tablePriority = info.priority;
	if (registry.AllOf<Villager>(living))
	{
		const auto* action = registry.TryGet<const LivingAction>(living);
		if (!hunterAnimal || action == nullptr || !Locator::livingActionSystem::has_value() ||
		    !Locator::animalSystem::has_value() || !registry.AllOf<Transform>(living))
		{
			return 0;
		}
		const auto& states = Locator::livingActionSystem::value();
		const auto& animalSystem = Locator::animalSystem::value();
		// Both at their map positions, with the height of the land there plus the altitude
		const auto hunterAt = ecs::thing_map_place::PointOf(registry, hunter);
		const auto livingAt = ecs::thing_map_place::PointOf(registry, living);
		const auto hunterState = animalSystem.TopGameStateOf(hunter).value_or(0);
		const auto step = animalSystem.MovementOf(hunter);
		const auto* memory = registry.TryGet<const VillagerReactionMemory>(living);
		const auto& hunterInfo =
		    Locator::infoConstants::value().animal.at(static_cast<size_t>(registry.Get<const Animal>(hunter).type));
		// The game's numbers for an animal asleep and one in its lair
		constexpr uint8_t k_Asleep = 35;
		constexpr uint8_t k_InLair = 51;
		return predators::VillagerPriority({
		    .animal = true,
		    .distance = gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, living),
		                                            ecs::thing_map_place::Of(registry, hunter)),
		    .leastRunDistance = info.minDistanceToRunAwayFromObject,
		    .atHome = registry.AllOf<AtHome>(living),
		    .hiding = states.VillagerGetState(*action, LivingAction::Index::Top) == VillagerStates::GoAndHideInNearbyBuilding,
		    .goingToHide =
		        states.VillagerGetState(*action, LivingAction::Index::Final) == VillagerStates::GoAndHideInNearbyBuilding,
		    .lookingAbout = states.VillagerGetFinalState(*action) == VillagerStates::LookToSeeIfItIsSafe,
		    .turnsLookingAbout = action->turnsSinceStateChange,
		    .hunterResting = hunterState == k_Asleep || hunterState == k_InLair,
		    .frightenedBefore =
		        memory != nullptr && memory->memory.LastReacted(static_cast<uint32_t>(Reaction::FleeFromPredator)) != 0,
		    .comingAt = reaction_timing::ComingAt(hunterAt, glm::vec2(step.x, step.z), livingAt),
		    .speed = predators::SpeedMetresPerSecond(animalSystem.SpeedOf(hunter)),
		    .kindSpeed3 = static_cast<uint32_t>(hunterInfo.speedGroup.speed3),
		    .tablePriority = tablePriority,
		});
	}
	const auto* own = registry.TryGet<const Animal>(living);
	if (own != nullptr && predators::IsPredator(own->type))
	{
		const auto* hunterInfo = registry.Valid(hunter) ? LivingInfoOf(registry, hunter) : nullptr;
		const auto* ownInfo = LivingInfoOf(registry, living);
		return predators::HunterPriority(hunterInfo != nullptr, hunterInfo != nullptr ? hunterInfo->strength : 0.0f,
		                                 ownInfo != nullptr ? ownInfo->strength : 0.0f, tablePriority);
	}
	if (!hunterAnimal || !Locator::animalSystem::has_value())
	{
		return predators::OtherPriority(false, 0, 0, tablePriority);
	}
	const auto& hunterInfo =
	    Locator::infoConstants::value().animal.at(static_cast<size_t>(registry.Get<const Animal>(hunter).type));
	return predators::OtherPriority(true, Locator::animalSystem::value().SpeedOf(hunter),
	                                static_cast<uint32_t>(hunterInfo.speedGroup.speed2), tablePriority);
}

/// The kinds of reaction a living thing switching to another reaction of the same kind may take up: fire, a predator, a
/// shield struck
bool SameKindRetakes(Reaction type)
{
	return type == Reaction::ReactToFire || type == Reaction::FleeFromPredator || type == Reaction::ReactToMagicShieldStruck;
}
/// How each thing a town wants wears away its belief in its owner, from the town desire table
std::array<magic::town_belief::DesireDecay, magic::town_belief::k_DesireCount>
DesireDecayTable(std::span<const GTownDesireInfo, magic::town_belief::k_DesireCount> info)
{
	std::array<magic::town_belief::DesireDecay, magic::town_belief::k_DesireCount> table {};
	std::ranges::transform(info, table.begin(), [](const GTownDesireInfo& row) {
		return magic::town_belief::DesireDecay {.toBelief = row.desireToBeliefScale,
		                                        .levelAfterGain = row.desireAffectsBeliefAfter,
		                                        .levelFall = row.desireToBeliefThresholdDecay};
	});
	return table;
}

/// How much a town wants each thing, with the boosts, added in the game's order
std::array<float, magic::town_belief::k_DesireCount> DesireWithBoosts(const TownDesire& wants)
{
	std::array<float, magic::town_belief::k_DesireCount> desire {};
	for (size_t d = 0; d < desire.size(); ++d)
	{
		desire.at(d) = wants.boostA.at(d) + wants.boost.at(d) + wants.desire.at(d);
	}
	return desire;
}

} // namespace

uint32_t ReactionSystem::Create(const Source& source)
{
	return Create(source, entt::null);
}

void ReactionSystem::CreateForNewCreature(entt::entity creature, PlayerNames owner, const glm::vec3& position)
{
	Create({.initiator = creature, .type = Reaction::ReactToCreature, .player = owner, .position = position}, creature);
}

uint32_t ReactionSystem::Create(const Source& source, entt::entity notInMap)
{
	const auto* info = InfoOf(source.type);
	const uint32_t id = _nextId++;
	_reactions.push_back(
	    {.id = id,
	     .source = source,
	     .age = 0,
	     .reach = source.reach.value_or(
	         info != nullptr ? magic::StartingReach(info->whetherReactionGrows != 0, info->maxReactionDistance) : 0.0f),
	     .firstTaken = source.onCast ? std::optional<uint32_t>(0) : std::nullopt});
	SetStopsGroupWhenGone(_reactions.back());
	// It is spread at once
	Spread(_reactions.back(), notInMap);
	return id;
}

void ReactionSystem::StartTime(uint32_t id)
{
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	if (found != _reactions.end() && !found->firstTaken.has_value())
	{
		found->firstTaken = found->age;
	}
}

void ReactionSystem::SetStopsGroupWhenGone(Active& reaction) const
{
	reaction.stopsGroupWhenGone = Locator::entitiesRegistry::has_value() &&
	                              DeletionStopsGroup(Locator::entitiesRegistry::value(), reaction.source.initiator);
}

void ReactionSystem::UpdateDeletionStop(entt::entity initiator)
{
	for (auto& reaction : _reactions)
	{
		if (reaction.source.initiator == initiator)
		{
			SetStopsGroupWhenGone(reaction);
		}
	}
}

void ReactionSystem::Move(uint32_t id, const glm::vec3& position, const glm::vec3& velocity, float strength)
{
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	if (found != _reactions.end())
	{
		found->source.position = position;
		found->mapPlace.reset();
		found->source.strength = strength;
		found->velocity = velocity;
	}
}

void ReactionSystem::SetInitiator(uint32_t id, entt::entity initiator)
{
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	if (found != _reactions.end())
	{
		found->source.initiator = initiator;
		SetStopsGroupWhenGone(*found);
	}
}

void ReactionSystem::SetPlayerOfNewest(entt::entity initiator, PlayerNames player)
{
	// The reactions are in the order that they started, so the newest is the last
	const auto newest = std::find_if(_reactions.rbegin(), _reactions.rend(),
	                                 [initiator](const Active& reaction) { return reaction.source.initiator == initiator; });
	if (newest != _reactions.rend())
	{
		newest->source.player = player;
	}
}

void ReactionSystem::SetDance(uint32_t id, entt::entity dance)
{
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	if (found != _reactions.end())
	{
		found->dance = dance;
	}
}

std::optional<ReactionSystemInterface::Active> ReactionSystem::Find(uint32_t id) const
{
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	return found != _reactions.end() ? std::optional(*found) : std::nullopt;
}

void ReactionSystem::RemoveFrom(entt::entity initiator, Reaction type)
{
	std::vector<uint32_t> gone;
	for (const auto& reaction : _reactions)
	{
		if (reaction.source.initiator == initiator && reaction.source.type == type)
		{
			gone.push_back(reaction.id);
		}
	}
	for (const auto id : gone)
	{
		ShutDown(id);
	}
}

void ReactionSystem::StopSpreadInHand(entt::entity initiator)
{
	for (auto& reaction : _reactions)
	{
		const auto* info = InfoOf(reaction.source.type);
		if (reaction.source.initiator == initiator && info != nullptr && info->whetherReactionFinishesIfInitiatorInHand != 0)
		{
			reaction.spreads = false;
		}
	}
}

void ReactionSystem::SpreadAgain(entt::entity initiator)
{
	for (auto& reaction : _reactions)
	{
		if (reaction.source.initiator == initiator)
		{
			reaction.spreads = true;
		}
	}
}

std::vector<uint32_t> ReactionSystem::Ids() const
{
	std::vector<uint32_t> ids;
	ids.reserve(_reactions.size());
	std::ranges::transform(_reactions, std::back_inserter(ids), &Active::id);
	return ids;
}

bool ReactionSystem::IsActive(uint32_t id) const
{
	return std::ranges::any_of(_reactions, [id](const Active& reaction) { return reaction.id == id; });
}

void ReactionSystem::RemoveFrom(entt::entity initiator)
{
	// The newest goes first
	std::vector<uint32_t> gone;
	for (const auto& reaction : std::ranges::reverse_view(_reactions))
	{
		if (reaction.source.initiator == initiator)
		{
			gone.push_back(reaction.id);
		}
	}
	for (const auto id : gone)
	{
		ShutDown(id);
	}
}

void ReactionSystem::ShutDown(uint32_t id)
{
	// It ends before those reacting to it are let go, so a state they go back to already finds it over
	const auto dance = Unlink(id);
	if (Locator::entitiesRegistry::has_value())
	{
		auto& registry = Locator::entitiesRegistry::value();
		// The group of the reaction stops in the order that its members joined it, the last to join first. A creature
		// that left the group for a reaction that it did not keep is not in the group.
		std::vector<ecs::list_order::Entry> group;
		registry.Each<LivingReaction>([&](entt::entity entity, const LivingReaction& state) {
			if (state.reaction == id && state.left != id)
			{
				group.push_back({.id = entity, .made = state.joined});
			}
		});
		ecs::list_order::NewestFirst(group);
		for (const auto& member : group)
		{
			// A member that stopped before, as the result of a member before it, is not stopped again
			auto* state = registry.Valid(member.id) ? registry.TryGet<LivingReaction>(member.id) : nullptr;
			if (state != nullptr && state->reaction == id)
			{
				Stop(member.id, *state, true);
			}
		}
	}
	// Its dance goes with it, once its dancers have gone back
	EndDance(dance);
}

void ReactionSystem::Drop(uint32_t id)
{
	EndDance(Unlink(id));
}

entt::entity ReactionSystem::Unlink(uint32_t id)
{
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	const auto dance = found != _reactions.end() ? found->dance : entt::null;
	// When it is the one that spread again last, the next older one takes its place
	const auto ids = Ids();
	const auto cursor = _cursor != 0 ? std::optional(static_cast<uint32_t>(_cursor)) : std::nullopt;
	_cursor = ecs::list_order::CursorAfterLeave(std::span<const uint32_t>(ids), cursor, id).value_or(0);
	std::erase_if(_reactions, [id](const Active& reaction) { return reaction.id == id; });
	return dance;
}

void ReactionSystem::EndDance(entt::entity dance)
{
	if (dance != entt::null && Locator::danceSystem::has_value() && Locator::entitiesRegistry::has_value() &&
	    Locator::entitiesRegistry::value().Valid(dance))
	{
		Locator::danceSystem::value().Destroy(dance);
	}
}

void ReactionSystem::Remove(uint32_t id)
{
	ShutDown(id);
}

bool ReactionSystem::HasReaction(entt::entity initiator) const
{
	return std::ranges::any_of(_reactions,
	                           [initiator](const Active& reaction) { return reaction.source.initiator == initiator; });
}

bool ReactionSystem::IsAvailable(entt::entity living, Reaction type) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	return registry.Valid(living) && Available(registry, living, type);
}

uint32_t ReactionSystem::PriorityTo(const Active& reaction, entt::entity living, const map_coords::MapCoords& at) const
{
	return PriorityTo(reaction, living, at, villager_reaction::SpreadDistance(at, MapPlaceOf(reaction)));
}

uint32_t ReactionSystem::PriorityTo(const Active& reaction, entt::entity living, const map_coords::MapCoords& at,
                                    float distance) const
{
	const auto* info = InfoOf(reaction.source.type);
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* livingInfo = LivingInfoOf(registry, living);
	if (info == nullptr || livingInfo == nullptr)
	{
		return 0;
	}
	// A living thing that does not react to the kind, or that is farther than the reach, gets no priority. This test
	// comes before the rule of each kind. Thus a rule that makes a random draw or records a turn does not run then.
	if (!villager_reaction::PassesReachGate(Reacts(*livingInfo, reaction.source.type), info->maxReactionDistance, distance))
	{
		return 0;
	}
	// A teleport stone matters only to one whose walk it would shorten enough
	if (reaction.source.type == Reaction::ReactToTeleport &&
	    (!Locator::teleportSystem::has_value() ||
	     !Locator::teleportSystem::value().ShouldReact(reaction.source.initiator, living)))
	{
		return 0;
	}
	// A villager or an animal in a flight or in its landing takes no notice of what else flies
	if (reaction.source.type == Reaction::ReactToFlyingObject && registry.AllOf<Villager>(living) &&
	    !villager_physics::TakesFlyingObjectReaction(living))
	{
		return 0;
	}
	if (reaction.source.type == Reaction::ReactToFlyingObject && registry.AllOf<Animal>(living) &&
	    Locator::animalSystem::has_value())
	{
		const auto top = Locator::animalSystem::value().TopGameStateOf(living);
		if (top.has_value() && !physics::living::HeedsFlyingThings(*top))
		{
			return 0;
		}
	}
	// A dancing villager notices a flying thing only when it comes at it
	if (reaction.source.type == Reaction::ReactToFlyingObject && registry.AllOf<Villager, Dancer>(living))
	{
		const auto* entry =
		    Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().Find(reaction.source.initiator) : nullptr;
		const auto* object =
		    registry.Valid(reaction.source.initiator) ? registry.TryGet<const Transform>(reaction.source.initiator) : nullptr;
		if (entry == nullptr || entry->body == nullptr || object == nullptr ||
		    !physics::living::FlyingAt(registry.Get<const Transform>(living).position, object->position, entry->body->velocity))
		{
			return 0;
		}
	}
	// A villager sheltering under a magic shield takes no notice of what flies outside the shield
	if (reaction.source.type == Reaction::ReactToFlyingObject && registry.AllOf<Villager>(living))
	{
		if (const auto* shelter = registry.TryGet<const VillagerShieldReaction>(living);
		    shelter != nullptr && shelter->type == Reaction::ReactToMagicShield)
		{
			const auto* shield =
			    registry.Valid(shelter->shield) ? registry.TryGet<const MagicShield>(shelter->shield) : nullptr;
			const auto* where = registry.Valid(shelter->shield) ? registry.TryGet<const Transform>(shelter->shield) : nullptr;
			if (shield == nullptr || where == nullptr ||
			    !physics::living::ShelterSeesFlyer(where->position, shield->radius, reaction.source.position))
			{
				return 0;
			}
		}
	}
	// Only a villager that might become the mate of one of its people held in the hand heeds it; nothing else does
	if (reaction.source.type == Reaction::ReactToVillagerInHand)
	{
		return registry.AllOf<Villager>(living)
		           ? villager_reactions::ReactToVillagerInHandPriority(living, reaction.source.initiator)
		           : 0;
	}
	// Only a villager of an age and of the other sex heeds a breeder's call, wherever it is in its reach, and only while
	// no villager is in the call
	if (reaction.source.type == Reaction::ReactToBreeder)
	{
		return registry.AllOf<Villager>(living)
		           ? ecs::villager_breeding::ReactToBreederPriority(living, reaction.source.initiator, reaction.id)
		           : 0;
	}
	// A creature weighs several kinds its own way: by whether it sees the thing, whether a person plays its player, and
	// what it is doing
	if (registry.AllOf<Creature>(living) && registry.AllOf<Transform>(living))
	{
		const auto random = [](uint32_t range) {
			return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameRand(range) : 0u;
		};
		auto facts = CreatureFactsOf(registry, living, reaction, *info, _turn, _lookOver);
		// Free to look another creature over, it comes across it, and is due a look once long enough has gone by since the
		// last, which it notes as it weighs it
		if (reaction.source.type == Reaction::ReactToCreature && !creature_reaction::BlocksInspecting(facts) &&
		    Locator::creatureMindSystem::has_value())
		{
			facts.inspectDue = Locator::creatureMindSystem::value().NoticeCreatureToInspect(
			    living, reaction.source.initiator, _turn, InspectWaitTurns(registry, living));
		}
		if (const auto kind = creature_reaction::Priority(reaction.source.type, facts, random); kind.has_value())
		{
			return villager_reaction::Priority(*kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
		}
	}
	// A hunter frightens by rules of its own
	if (reaction.source.type == Reaction::FleeFromPredator)
	{
		const auto kind = PredatorPriority(registry, living, reaction.source.initiator, *info);
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager weighs a creature by how its town feels about it; an animal heeds one as its table says
	if (reaction.source.type == Reaction::ReactToCreature)
	{
		if (registry.AllOf<Animal>(living))
		{
			return villager_reaction::Priority(static_cast<uint8_t>(std::min<uint32_t>(info->priority, 255)),
			                                   Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
		}
		if (!registry.AllOf<Villager>(living))
		{
			return 0;
		}
		const auto kind = ecs::villager_creature::Priority(living, reaction.source.initiator);
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// Animals take no notice of fights
	if (reaction.source.type == Reaction::ReactToFight && registry.AllOf<Animal>(living))
	{
		return 0;
	}
	// A villager heeds an arena only while a fight is on in it
	if (reaction.source.type == Reaction::ReactToFight && registry.AllOf<Villager>(living))
	{
		const auto* arena = registry.Valid(reaction.source.initiator)
		                        ? registry.TryGet<const CreatureArena>(reaction.source.initiator)
		                        : nullptr;
		const auto kind = ecs::fight_watch::Priority(arena != nullptr && arena->fightOn,
		                                             static_cast<uint8_t>(std::min<uint32_t>(info->priority, 255)));
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager heeds a burning thing in the hand when near it or the thing moves fast
	if (reaction.source.type == Reaction::ReactToBurningObjectInHand && registry.AllOf<Villager>(living))
	{
		const auto kind = villager_reactions::BurningInHandPriority(living, reaction.source.initiator, info->priority);
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager heeds its town's celebration only when the town itself makes it
	if (reaction.source.type == Reaction::ReactToTownCelebration && registry.AllOf<Villager>(living))
	{
		const auto& villager = registry.Get<const Villager>(living);
		const auto* disciple = registry.TryGet<const Disciple>(living);
		const auto kind = villager_reaction::TownCelebrationPriority(
		    {.disciple = disciple != nullptr && disciple->type != VillagerDisciple::None,
		     .dancing = registry.AllOf<Dancer>(living),
		     .hasTown = villager.town != entt::null,
		     .madeByOwnTown = villager.town != entt::null && villager.town == reaction.source.initiator},
		    info->priority);
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager heeds a disciple that starts its work only when it can follow the disciple. Other living things do not.
	if (reaction.source.type == Reaction::ReactToDroppedByHand)
	{
		if (!registry.AllOf<Villager>(living))
		{
			return 0;
		}
		const auto kind = ecs::villager_disciple::FollowPriority(living, reaction.source.initiator, info->priority);
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// An animal heeds food only when it is hungry and eats that kind of food
	if (reaction.source.type == Reaction::ReactToFood && registry.AllOf<Animal>(living))
	{
		const auto kind =
		    Locator::animalSystem::has_value()
		        ? Locator::animalSystem::value().ReactToFoodPriority(living, reaction.source.initiator, info->priority)
		        : 0u;
		return villager_reaction::Priority(static_cast<uint8_t>(std::min<uint32_t>(kind, 255)),
		                                   Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager heeds food lying about only when it catches its eye
	if (reaction.source.type == Reaction::ReactToFood && registry.AllOf<Villager>(living))
	{
		const auto kind = ecs::villager_food::ReactToFoodPriority(living, reaction.source.initiator, info->priority);
		return villager_reaction::Priority(static_cast<uint8_t>(std::min<uint32_t>(kind, 255)),
		                                   Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager heeds wood lying about only when it catches its eye
	if (reaction.source.type == Reaction::ReactToWood && registry.AllOf<Villager>(living))
	{
		const auto kind = ecs::villager_forester::ReactToWoodPriority(living, reaction.source.initiator, info->priority);
		return villager_reaction::Priority(static_cast<uint8_t>(std::min<uint32_t>(kind, 255)),
		                                   Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager heeds a death unless its town has a working graveyard, or enough heed it already
	if (reaction.source.type == Reaction::ReactToDeath && registry.AllOf<Villager>(living))
	{
		const auto kind = ecs::villager_mourning::Priority(living, reaction.source.initiator, reaction.id,
		                                                   static_cast<uint8_t>(std::min<uint32_t>(info->priority, 255)));
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	// A villager weighs a fire by its own rule: how far the fire reaches of its fiercest, and whether it fights it already
	if (reaction.source.type == Reaction::ReactToFire && registry.AllOf<Villager>(living))
	{
		return villager_fire::ReactToFirePriority(living, reaction.source.initiator, reaction.id);
	}
	// A creature heeds a fire only when it is near enough the burning thing and big enough beside it
	if (reaction.source.type == Reaction::ReactToFire && registry.AllOf<Creature>(living))
	{
		const auto burning = reaction.source.initiator;
		const auto burningAt = registry.Valid(burning) ? object_measures::PositionOf(registry, burning) : std::nullopt;
		if (!burningAt.has_value())
		{
			return 0;
		}
		const auto kind =
		    creature_fire::Priority(gutils::GetDistanceInMetres(map_coords::FromMetres({burningAt->x, burningAt->z}), at),
		                            object_measures::TwoDRadius(registry, burning),
		                            object_measures::TwoDRadius(registry, living), object_measures::Height(registry, living),
		                            object_measures::Height(registry, burning), static_cast<uint8_t>(info->priority));
		return villager_reaction::Priority(kind, Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
	}
	const auto kind = magic::KindPriority(reaction.source.type, info->priority,
	                                      magic::FastMapDistance(FlatPoint(at), reaction.source.position),
	                                      living == reaction.source.casterCreature);
	return villager_reaction::Priority(static_cast<uint8_t>(std::min<uint32_t>(kind, 255)),
	                                   Reacts(*livingInfo, reaction.source.type), DistanceOf(*info), distance);
}

void ReactionSystem::Spread(Active reaction, entt::entity notInMap)
{
	const auto* info = InfoOf(reaction.source.type);
	if (info == nullptr || !Locator::entitiesRegistry::has_value() || !Locator::entitiesMap::has_value())
	{
		return;
	}
	// The reaction spreads over the map's cells in a spiral out to its reach, as many cells as its initiator's strength
	// makes of the spiral, to the living each cell keeps, the last to come into it first
	const auto& map = Locator::entitiesMap::value();
	const auto start = MapPlaceOf(reaction);
	auto cell = start;
	map_coords::Spiral spiral;
	const auto steps =
	    static_cast<int32_t>(static_cast<float>(map_coords::CellSpiralSize(reaction.reach)) * reaction.source.strength);
	for (int32_t i = 0; i < steps; ++i)
	{
		if (i > 0)
		{
			map_coords::AddCells(cell, spiral.Next());
		}
		if (!map_coords::InBounds(cell) || gutils::GetDistanceInMetres(start, cell) > reaction.reach)
		{
			continue;
		}
		const auto id = ecs::MapInterface::CellId(map_coords::Cell(cell));
		const auto& mobiles = map.GetMobileInGridCell(id);
		SpreadInCell(reaction, std::vector<entt::entity>(mobiles.begin(), mobiles.end()), notInMap);
	}
}

void ReactionSystem::SpreadInCell(const Active& reaction, const std::vector<entt::entity>& mobiles, entt::entity notInMap)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto type = static_cast<uint32_t>(reaction.source.type);
	for (const auto entity : mobiles)
	{
		// The shields' villagers take up the shields' own reactions through the shields.
		// A living thing also weighs a reaction that it made, as it weighs all other reactions. Thus a burning creature
		// takes up its own fire, and an evil creature can take up the fainting of its own fart. The rule of each kind
		// refuses most villagers and animals: a villager in flight, a disciple and a hunter do not heed their own
		// reactions.
		if (!registry.Valid(entity) || entity == notInMap || !registry.AllOf<Transform>(entity) ||
		    !Reaches(registry, entity, reaction.source.type) ||
		    (registry.AllOf<Villager>(entity) && ShieldKind(reaction.source.type)) ||
		    !Available(registry, entity, reaction.source.type))
		{
			continue;
		}
		const auto at = ecs::thing_map_place::Of(registry, entity);
		// Under a shield that what made the reaction isn't inside, where it is now, it is kept off
		if (Locator::magicShieldSystem::has_value() && Locator::magicShieldSystem::value().KeepsReactionOff(
		                                                   MapPlaceInMetres(registry, entity), ThingAt(registry, reaction)))
		{
			continue;
		}
		auto* state = registry.TryGet<LivingReaction>(entity);
		if (state == nullptr)
		{
			state = &registry.Assign<LivingReaction>(entity);
		}
		auto& memory = MemoryOf(registry, entity, *state);
		const auto again = AgainTurns(reaction, entity, at);
		// Impressed without reacting, it is the last in the cell the reaction reaches
		if (BelievesWithoutReacting(registry, entity, reaction.source.type))
		{
			if (memory.MayReactAgain(type, _turn, again))
			{
				Impress(reaction, entity, at);
			}
			return;
		}
		// A villager with a shield reaction weighs the reaction against it as against any other reaction
		if (state->reaction == 0 && registry.AllOf<Villager, VillagerShieldReaction>(entity))
		{
			ChangeFromShield(reaction, entity, at, *state);
			continue;
		}
		if (state->reaction == 0)
		{
			if (PriorityTo(reaction, entity, at) != 0 && memory.MayReactAgain(type, _turn, again))
			{
				StartTime(reaction.id);
				// A villager heeds some kinds without ever taking them up
				if (registry.AllOf<Villager>(entity) && !villager_reaction::TakesUp(reaction.source.type))
				{
					continue;
				}
				Start(reaction, entity, *state);
			}
			continue;
		}
		const auto current = Find(state->reaction);
		if (!current.has_value())
		{
			continue;
		}
		// Weighed against what it reacts to now
		const auto currentPriority = HeldPriority(*current, entity, at);
		const auto priority = PriorityTo(reaction, entity, at);
		const bool differs =
		    state->type != reaction.source.type || (SameKindRetakes(reaction.source.type) && state->reaction != reaction.id);
		const auto seconds = (_turn - memory.LastReacted(static_cast<uint32_t>(state->type))) / k_TurnsPerSecond;
		if (differs && magic::ChangesReaction(state->type, currentPriority, priority, seconds))
		{
			memory.Record(type, _turn);
			// A villager keeps what it reacts to rather than change to a kind it never takes up. It leaves the group of the
			// reaction that it keeps. Thus the end of that reaction does not stop it: it stops when it next finds the
			// reaction gone.
			if (registry.AllOf<Villager>(entity) && !villager_reaction::TakesUp(reaction.source.type))
			{
				state->left = state->reaction;
				ecs::reaction_groups::Changed(registry, entity);
				continue;
			}
			// A creature heeds the new one, but keeps what it reacts to rather than change to one it does not keep. It
			// leaves the group of the old reaction. Thus the end of the old reaction does not stop it: it stops when it
			// next finds the old reaction gone.
			if (registry.AllOf<Creature>(entity) && !CreatureKeeps(registry, entity, reaction))
			{
				state->left = state->reaction;
				ecs::reaction_groups::Changed(registry, entity);
				Start(reaction, entity, *state, true);
				continue;
			}
			// A villager or an animal leaves the group of the old reaction, with no stop. Thus its memory of the old kind
			// stays as it is, unless the state that it leaves for the new reaction stops the old reaction. If it does not
			// take up the new reaction, it keeps the old reaction out of its group. A creature keeps the old reaction until
			// a plan that the new reaction forces stops it.
			if (!registry.AllOf<Creature>(entity))
			{
				state->left = state->reaction;
				ecs::reaction_groups::Changed(registry, entity);
			}
			Start(reaction, entity, *state, true);
		}
	}
}

uint32_t ReactionSystem::HeldPriority(const Active& held, entt::entity living, const map_coords::MapCoords& at) const
{
	const auto cell = map_coords::Cell(MapPlaceOf(held));
	return PriorityTo(held, living, at,
	                  gutils::GetDistanceInMetresToCell(at, {static_cast<int16_t>(cell.x), static_cast<int16_t>(cell.y)}));
}

void ReactionSystem::ChangeFromShield(const Active& reaction, entt::entity villager, const map_coords::MapCoords& at,
                                      LivingReaction& state)
{
	if (!Locator::magicShieldSystem::has_value())
	{
		return;
	}
	auto& shields = Locator::magicShieldSystem::value();
	const auto held = shields.HeldReactionOf(villager);
	if (!held.has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& memory = MemoryOf(registry, villager, state);
	const auto type = static_cast<uint32_t>(reaction.source.type);
	const auto seconds = (_turn - memory.LastReacted(static_cast<uint32_t>(held->type))) / k_TurnsPerSecond;
	if (!magic::ChangesReaction(held->type, held->priority, PriorityTo(reaction, villager, at), seconds))
	{
		return;
	}
	memory.Record(type, _turn);
	// It keeps the shield reaction rather than change to a kind it never takes up
	if (!villager_reaction::TakesUp(reaction.source.type))
	{
		return;
	}
	shields.LeaveForOtherReaction(villager);
	Start(reaction, villager, state, true);
}

std::optional<ReactionSystemInterface::HeldReaction> ReactionSystem::HeldReactionOf(entt::entity living) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* state = registry.Valid(living) ? registry.TryGet<const LivingReaction>(living) : nullptr;
	if (state == nullptr || state->reaction == 0 || !registry.AllOf<Transform>(living))
	{
		return std::nullopt;
	}
	const auto current = Find(state->reaction);
	if (!current.has_value())
	{
		return std::nullopt;
	}
	return HeldReaction {.type = state->type,
	                     .priority = HeldPriority(*current, living, ecs::thing_map_place::Of(registry, living))};
}

void ReactionSystem::LeaveForOtherReaction(entt::entity villager)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* state = registry.TryGet<LivingReaction>(villager);
	if (state == nullptr || state->reaction == 0)
	{
		return;
	}
	// What it did before it reacted stays remembered, and its memory of the kind stays as it is
	if (auto* fire = registry.TryGet<VillagerFireState>(villager))
	{
		fire->reaction = 0;
		fire->reactionTarget = entt::null;
	}
	state->reaction = 0;
	state->left = 0;
	ecs::reaction_groups::Changed(registry, villager);
	state->type = Reaction::None;
}

uint32_t ReactionSystem::AgainTurns(const Active& reaction, entt::entity living, const map_coords::MapCoords& at) const
{
	const auto* info = InfoOf(reaction.source.type);
	if (info == nullptr)
	{
		return 0;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto who = WhoOf(registry, living);
	const auto thing = reaction.source.initiator;
	// Weighed by how far it is from the reaction's thing as the reaction spreads
	const float distance = villager_reaction::SpreadDistance(at, ThingMapAt(registry, reaction));
	const auto standard = reaction_timing::StandardTurnsBeforeReactingAgain(reaction_timing::RowOf(*info), who, distance);
	int32_t turns = standard;
	switch (reaction_timing::AgainRule(reaction.source.type))
	{
	case reaction_timing::Rule::Creature:
		// Waiting for a creature goes by how impressive it is and how the town feels about it, for all alike
		turns = static_cast<int32_t>(ecs::villager_creature::TurnsBeforeReactingAgain(living, thing, distance));
		break;
	case reaction_timing::Rule::Predator:
		turns =
		    reaction_timing::PredatorTurnsBeforeReactingAgain(PredatorWatchOf(registry, living, thing, *info), who, standard);
		break;
	case reaction_timing::Rule::BurningObject:
		if (who == reaction_timing::Reacting::Villager)
		{
			turns = static_cast<int32_t>(
			    villager_reactions::BurningInHandAgainTurns(living, thing, static_cast<uint32_t>(standard)));
		}
		break;
	case reaction_timing::Rule::Wood:
		// A forester at work goes for wood again straight away
		if (who == reaction_timing::Reacting::Villager && ecs::villager_forester::ReactsToWoodAgainAtOnce(living))
		{
			turns = 0;
		}
		break;
	default:
		break;
	}
	// The wait is counted as a whole number of turns, so a negative one is a very long wait
	return static_cast<uint32_t>(turns);
}

int32_t ReactionSystem::TurnsToReact(const Active& reaction, entt::entity living, Reaction type) const
{
	const auto* info = InfoOf(type);
	const auto& registry = Locator::entitiesRegistry::value();
	if (info == nullptr || !registry.AllOf<Transform>(living))
	{
		return 0;
	}
	const auto who = WhoOf(registry, living);
	const auto thing = reaction.source.initiator;
	// Weighed by how far it is from what it reacts to: the thing, or itself
	const auto at = ecs::thing_map_place::Of(registry, living);
	const float distance =
	    reaction_timing::ReactsToItself(type) ? 0.0f : gutils::GetDistanceInMetres(at, ThingMapAt(registry, reaction));
	const auto standard = reaction_timing::StandardTurnsToReact(reaction_timing::RowOf(*info), who, distance);
	switch (reaction_timing::ReactRule(type))
	{
	case reaction_timing::Rule::Creature:
		return static_cast<int32_t>(ecs::villager_creature::TurnsToReact(living, thing, distance));
	case reaction_timing::Rule::Predator:
		return reaction_timing::PredatorTurnsToReact(PredatorWatchOf(registry, living, thing, *info), who, standard);
	case reaction_timing::Rule::None:
		return 0;
	default:
		// A burning thing in the hand and a shield go by the standard turns for whoever holds them here (the shields'
		// villagers are timed by the shields)
		return standard;
	}
}

void ReactionSystem::Start(const Active& reaction, entt::entity living, LivingReaction& state, bool takingOver)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& source = reaction.source;
	const bool nice = source.type == Reaction::LookAtNiceSpell || source.type == Reaction::ReactToImpressiveSpell;
	const bool shield = source.type == Reaction::ReactToMagicShield;
	if (registry.AllOf<Creature>(living))
	{
		// It keeps the plan that it does now aside, whatever it does with the reaction
		if (Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().StartReacting(living);
		}
		// It notes when it took up a flying or crushed thing's reaction, whether it keeps it or not
		const auto setup = CreatureSetupOf(registry, reaction);
		if (setup.has_value() && setup->notesFlying)
		{
			state.sawFlying = _turn;
		}
		if (setup.has_value() && setup->notesCrushed)
		{
			state.sawCrushed = _turn;
		}
		// What it doesn't keep it heeds without being impressed by it, carrying on with what it was reacting to
		if (!CreatureKeeps(registry, living, reaction))
		{
			return;
		}
		if (setup.has_value())
		{
			// A plan that the reaction forces stops the reaction that the creature had before. Then the creature keeps
			// the new reaction.
			if (Locator::creatureMindSystem::has_value())
			{
				Locator::creatureMindSystem::value().TakeUpReaction(living, source.initiator, *setup);
			}
			state.reaction = reaction.id;
			state.type = reaction.source.type;
			state.startTurn = _turn;
			state.joined = ++_joins;
			state.left = 0;
			ecs::reaction_groups::Changed(registry, living);
			Impress(reaction, living, ecs::thing_map_place::Of(registry, living));
			return;
		}
	}
	// An animal flees a fire, a thing to flee, a miracle to flee, a falling tree or a creature at once. It takes up a
	// flying thing's reaction only when the thing is near enough to flee. It looks at a thing to look at, and it goes to
	// food
	if (registry.AllOf<Animal>(living))
	{
		// An animal that does not react now remembers its state. An animal that changes to the new reaction keeps the
		// state that it remembered before.
		if (!takingOver && state.reaction == 0 && Locator::animalSystem::has_value())
		{
			Locator::animalSystem::value().RememberStateBeforeReaction(living);
		}
		const auto* entry =
		    Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().Find(source.initiator) : nullptr;
		const bool flees =
		    Locator::animalSystem::has_value() &&
		    ((source.type == Reaction::FleeFromPredator &&
		      Locator::animalSystem::value().SetupFleeFromPredator(living, source.initiator)) ||
		     ((source.type == Reaction::ReactToFire || source.type == Reaction::FleeFromObject ||
		       source.type == Reaction::FleeFromSpell || source.type == Reaction::AvoidFallingTree ||
		       source.type == Reaction::ReactToCreature) &&
		      Locator::animalSystem::value().SetupFleeFromObject(living, source.initiator, source.type)) ||
		     (source.type == Reaction::LookAtObject &&
		      Locator::animalSystem::value().SetupLookAtObject(living, source.initiator)) ||
		     (source.type == Reaction::ReactToFood && Locator::animalSystem::value().SetupGotoFood(living, source.initiator)) ||
		     (source.type == Reaction::ReactToFlyingObject && entry != nullptr && entry->body != nullptr &&
		      Locator::animalSystem::value().SetupReactToFlyingObject(living, source.initiator, entry->body->SpeedNow())));
		if (!flees)
		{
			return;
		}
		state.reaction = reaction.id;
		state.type = reaction.source.type;
		state.startTurn = _turn;
		state.joined = ++_joins;
		state.left = 0;
		ecs::reaction_groups::Changed(registry, living);
		Impress(reaction, living, ecs::thing_map_place::Of(registry, living));
		return;
	}
	const bool wasReacting = takingOver || state.reaction != 0;
	if (registry.AllOf<Villager>(living))
	{
		StartVillager(reaction, living, state, wasReacting);
		return;
	}
	// The plan that a creature's reaction forces comes first: it stops the reaction that the creature had before. Then
	// the creature keeps the new reaction and the reaction impresses it.
	const auto keep = [&]() {
		state.reaction = reaction.id;
		state.type = reaction.source.type;
		state.startTurn = _turn;
		state.joined = ++_joins;
		state.left = 0;
		ecs::reaction_groups::Changed(registry, living);
		Impress(reaction, living, ecs::thing_map_place::Of(registry, living));
	};
	if (!registry.AllOf<Creature>(living))
	{
		keep();
		return;
	}
	// A creature goes to put out a fire or runs from it
	if (source.type == Reaction::ReactToFire && Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().ReactToFire(living, source.initiator);
		keep();
		return;
	}
	// A creature turns aside into a teleport stone. This is a forced plan, so it stops the reaction that it had.
	if (source.type == Reaction::ReactToTeleport && Locator::teleportSystem::has_value())
	{
		StopReacting(living);
		keep();
		Locator::teleportSystem::value().SetupReact(source.initiator, living);
		return;
	}
	if (!Locator::creatureMindSystem::has_value())
	{
		keep();
		return;
	}
	// A creature learns a miracle it reacts to: one another creature cast, or a player's, but not a computer player's, nor
	// for a nasty one the neutral player's
	auto& minds = Locator::creatureMindSystem::value();
	const bool byCreature = source.casterCreature != entt::null;
	const bool computer = Locator::playerSystem::has_value()
	                          ? Locator::playerSystem::value().IsComputerPlayer(source.player)
	                          : source.player != PlayerNames::PLAYER_ONE && source.player != PlayerNames::NEUTRAL;
	// A shield, either kind, teaches the spiritual shield
	const auto magic = shield                                ? std::optional(static_cast<size_t>(MagicType::Shield))
	                   : source.magicType != MagicType::None ? std::optional(static_cast<size_t>(source.magicType))
	                                                         : std::nullopt;
	// A miracle from a seed teaches only the first creature that learns from it
	auto* seed = SeedOf(registry, source.initiator);
	const bool seedSpent = seed != nullptr && seed->learnedFrom;
	// A miracle that a spell icon made, with no seed linked to it now, teaches nothing. A creature does not look at a
	// nice one.
	const auto* miracle = registry.Valid(source.initiator) ? registry.TryGet<const Spell>(source.initiator) : nullptr;
	const bool iconWithoutSeed =
	    miracle != nullptr && creature_reaction::MadeByIconWithoutSeed(miracle->caster.madeBySpellIcon, seed != nullptr);
	if (iconWithoutSeed)
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Creature {} ignores miracle #{}: an icon made it and no seed holds it",
		                    entt::to_integral(living), entt::to_integral(source.initiator));
	}
	if (source.type == Reaction::FleeFromSpell)
	{
		const bool learnable =
		    (byCreature || (!computer && source.player != PlayerNames::NEUTRAL)) && !seedSpent && !iconWithoutSeed;
		minds.ReactToNastyMagic(living, source.position, learnable ? magic : std::nullopt);
		if (learnable && magic.has_value() && seed != nullptr)
		{
			seed->learnedFrom = true;
		}
		// On the leash, a creature that knows the miracle casts it after the reaction. A miracle that an icon made with
		// no seed does not make it cast.
		if (!iconWithoutSeed && magic.has_value())
		{
			minds.CastOnLeashAfterReaction(living, *magic);
		}
	}
	else if ((nice || shield) && magic.has_value() && (byCreature || !computer) && !seedSpent && !iconWithoutSeed &&
	         !(nice && IgnoresNiceMiracle(registry, living, source)))
	{
		// A seed's miracle a creature has already learnt from isn't looked at again
		minds.ReactToNiceMagic(living, source.position, magic);
		if (seed != nullptr)
		{
			seed->learnedFrom = true;
		}
	}
	keep();
}

void ReactionSystem::StartVillager(const Active& reaction, entt::entity living, LivingReaction& state, bool wasReacting)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The villager goes into the state of the new reaction before it holds the new reaction. Thus, when the state that it
	// leaves stops a reaction, the stop ends the reaction that it held before.
	const auto outer = _heldBefore;
	_heldBefore = HeldBefore {.living = living,
	                          .reaction = state.reaction,
	                          .type = state.type,
	                          .startTurn = state.startTurn,
	                          .joined = state.joined,
	                          .left = state.left};
	state.reaction = reaction.id;
	state.type = reaction.source.type;
	state.startTurn = _turn;
	state.joined = ++_joins;
	state.left = 0;
	ecs::reaction_groups::Changed(registry, living);
	// A villager is impressed only by what it takes up the usual way: not joining a dance round the thing
	const auto taken = villager_reactions::Start(living, reaction.source.type, state, wasReacting);
	const auto before = *_heldBefore;
	_heldBefore = outer;
	if (taken == villager_reactions::Taken::No)
	{
		// It keeps the reaction that it held before, if that reaction did not stop
		const bool keeps = !before.stopped && before.reaction != 0;
		state.reaction = keeps ? before.reaction : 0;
		state.type = keeps ? before.type : Reaction::None;
		state.startTurn = keeps ? before.startTurn : state.startTurn;
		state.joined = keeps ? before.joined : state.joined;
		state.left = keeps ? before.left : 0;
		ecs::reaction_groups::Changed(registry, living);
	}
	else if (taken == villager_reactions::Taken::Impressed)
	{
		Impress(reaction, living, ecs::thing_map_place::Of(registry, living));
	}
}

void ReactionSystem::TakeUp(uint32_t id, entt::entity living)
{
	auto& registry = Locator::entitiesRegistry::value();
	// A copy, because the state that the villager leaves can end a reaction, which moves the others in the list
	const auto reaction = Find(id);
	if (!reaction.has_value() || !registry.Valid(living) || !registry.AllOf<Villager, Transform>(living))
	{
		return;
	}
	auto* state = registry.TryGet<LivingReaction>(living);
	if (state == nullptr)
	{
		state = &registry.Assign<LivingReaction>(living);
	}
	// Its memory of the kind is left as it was, and the reaction's time doesn't start for it
	StartVillager(*reaction, living, *state, state->reaction != 0);
}

void ReactionSystem::Stop(entt::entity living, LivingReaction& state, bool resetState)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (state.reaction == 0)
	{
		return;
	}
	// Keep the kind, because a villager that lets go of its reaction clears it
	const auto type = state.type;
	if (registry.AllOf<Villager>(living))
	{
		villager_reactions::Stop(living, state, resetState);
	}
	else if (registry.AllOf<Animal>(living) && Locator::animalSystem::has_value())
	{
		Locator::animalSystem::value().StopReaction(living, resetState);
	}
	// A creature, a villager or an animal remembers the kind as now. Thus it waits its full time from the end of the
	// reaction before it takes up that kind again. This also occurs when the reaction is gone. The plan that a creature's
	// reaction forced continues.
	if (registry.AnyOf<Villager, Animal, Creature>(living))
	{
		MemoryOf(registry, living, state).Refresh(static_cast<uint32_t>(type), _turn);
	}
	state.reaction = 0;
	state.left = 0;
	ecs::reaction_groups::Changed(registry, living);
	state.type = Reaction::None;
}

void ReactionSystem::StopReacting(entt::entity living)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* state = registry.TryGet<LivingReaction>(living);
	if (state == nullptr || state->reaction == 0)
	{
		return;
	}
	// A villager that goes into the state of a new reaction stops the reaction that it held before, not the new one
	if (_heldBefore.has_value() && _heldBefore->living == living)
	{
		if (_heldBefore->reaction != 0 && !_heldBefore->stopped)
		{
			MemoryOf(registry, living, *state).Refresh(static_cast<uint32_t>(_heldBefore->type), _turn);
		}
		_heldBefore->stopped = true;
		return;
	}
	// Its memory of the kind is brought up to now, so it waits its time before taking up that kind again
	MemoryOf(registry, living, *state).Refresh(static_cast<uint32_t>(state->type), _turn);
	state->reaction = 0;
	state->left = 0;
	ecs::reaction_groups::Changed(registry, living);
	state->type = Reaction::None;
}

void ReactionSystem::EndReactionIfOver(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* state = registry.Valid(entity) ? registry.TryGet<LivingReaction>(entity) : nullptr;
	if (state == nullptr || state->reaction == 0)
	{
		return;
	}
	const auto reaction = Find(state->reaction);
	if (!reaction.has_value())
	{
		Stop(entity, *state, false);
		return;
	}
	// What it reacts to gone (deleted, or a villager dying), it stops at once; fainting or confused, it reacts to
	// itself
	const auto* info = InfoOf(state->type);
	const auto target = reaction_timing::ReactsToItself(state->type) ? entity : reaction->source.initiator;
	if (info == nullptr || !registry.AllOf<Transform>(entity) || ThingGone(registry, target))
	{
		Stop(entity, *state, true);
		return;
	}
	// Its time counts from when it last took up a reaction of the kind, and lasts by how far it is from what it reacts
	// to now
	const auto since =
	    static_cast<int32_t>(_turn - MemoryOf(registry, entity, *state).LastReacted(static_cast<uint32_t>(state->type)));
	if (const auto turns = TurnsToReact(*reaction, entity, state->type); since > turns)
	{
		if (const auto logger = spdlog::get("game"); logger != nullptr)
		{
			SPDLOG_LOGGER_DEBUG(logger, "Reaction: {} stops reacting to kind {} after {} turns (its time {})",
			                    static_cast<uint32_t>(entity), static_cast<int>(state->type), since, turns);
		}
		Stop(entity, *state, true);
	}
}

void ReactionSystem::StartTurn()
{
	// Each reaction ages as the turn starts, as the game turn does. Thus a reaction that a living thing takes up before
	// the turn of the reactions starts its time in this turn, as one that it takes up in the turn of the reactions.
	++_turn;
	for (auto& reaction : _reactions)
	{
		++reaction.age;
	}
}

void ReactionSystem::ProcessTurn()
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return;
	}
	// The debug builds make sure each turn that the kept counts of the members of all reactions are the same as a walk
	// gives
	assert(ecs::reaction_groups::CountsMatchWalk(Locator::entitiesRegistry::value()));
	// A reaction goes once what made it is deleted, or is a villager that dies. The newest goes first. When the deletion of
	// the thing stops the living that react to its reactions, they stop now and go back to what they did. Else they stop
	// when they next find the reaction gone, and keep what they do.
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<std::pair<uint32_t, bool>> gone;
	for (const auto& reaction : std::ranges::reverse_view(_reactions))
	{
		const auto thing = reaction.source.initiator;
		if (thing != entt::null && ThingGone(registry, thing))
		{
			const bool stops = std::ranges::any_of(_reactions, [thing](const Active& other) {
				return other.source.initiator == thing && other.stopsGroupWhenGone;
			});
			gone.emplace_back(reaction.id, stops);
		}
	}
	for (const auto& [id, stops] : gone)
	{
		if (stops)
		{
			ShutDown(id);
		}
		else
		{
			Drop(id);
		}
	}
	// Every hunter has a reaction of its own, which belongs to no player
	std::vector<Source> hunters;
	registry.Each<const Animal, const Transform>(
	    [this, &hunters](entt::entity hunter, const Animal& animal, const Transform& transform) {
		    if (!animals::predators::IsPredator(animal.type))
		    {
			    return;
		    }
		    const bool has = std::ranges::any_of(_reactions, [hunter](const Active& reaction) {
			    return reaction.source.initiator == hunter && reaction.source.type == Reaction::FleeFromPredator;
		    });
		    if (!has)
		    {
			    hunters.push_back({.initiator = hunter,
			                       .type = Reaction::FleeFromPredator,
			                       .player = PlayerNames::NEUTRAL,
			                       .position = transform.position});
		    }
	    });
	for (const auto& source : hunters)
	{
		Create(source);
	}
	// A reaction to a flying thing, to a villager or a burning thing held in the hand, or to a creature, is at the map
	// position of the thing now. A creature moves the way it faces, as far as matters to those fleeing it.
	for (auto& reaction : _reactions)
	{
		const bool creature = registry.Valid(reaction.source.initiator) && registry.AllOf<Creature>(reaction.source.initiator);
		const bool hunter = reaction.source.type == Reaction::FleeFromPredator;
		const bool follows = creature || hunter || reaction.source.type == Reaction::ReactToFlyingObject ||
		                     reaction.source.type == Reaction::ReactToVillagerInHand ||
		                     reaction.source.type == Reaction::ReactToBurningObjectInHand;
		if (!follows || !registry.Valid(reaction.source.initiator))
		{
			continue;
		}
		if (const auto place = TurnPlaceOf(registry, reaction.source.initiator))
		{
			reaction.source.position = *place;
			reaction.mapPlace = TurnMapPlaceOf(registry, reaction.source.initiator);
		}
		// A hunter moves by its step
		if (hunter && Locator::animalSystem::has_value())
		{
			reaction.velocity = Locator::animalSystem::value().MovementOf(reaction.source.initiator);
		}
		const auto* locomotion = creature ? registry.TryGet<const CreatureLocomotion>(reaction.source.initiator) : nullptr;
		if (locomotion != nullptr && locomotion->started)
		{
			const auto facing = creature_locomotion::DirectionOf(locomotion->heading) * k_CreatureFacingMetres;
			reaction.velocity = {facing.x, 0.0f, facing.y};
		}
	}
	// One reaction a turn, in turn, grows, ends once its time is up, or spreads again. A reaction that a hand stopped
	// does not spread.
	if (const auto next = NextToSpread(); next.has_value())
	{
		// The newest first, one a turn
		auto& reaction = *std::ranges::find(_reactions, *next, &Active::id);
		_cursor = reaction.id;
		const auto* info = InfoOf(reaction.source.type);
		if (info != nullptr && info->whetherReactionGrows != 0 && !reaction.source.reach.has_value())
		{
			reaction.reach += info->reactionGrowthPerGameTurn;
		}
		if (info != nullptr &&
		    magic::TimedOut(reaction.source.type, reaction.firstTaken, reaction.age, info->numGameTurnsForNormalThingsToReact))
		{
			ShutDown(reaction.id);
		}
		else if (reaction.spreads)
		{
			Spread(reaction);
		}
	}
}

std::optional<uint32_t> ReactionSystem::NextToSpread() const
{
	const auto ids = Ids();
	const auto cursor = _cursor != 0 ? std::optional(static_cast<uint32_t>(_cursor)) : std::nullopt;
	const auto place = ecs::list_order::NextInTurn(std::span<const uint32_t>(ids), cursor);
	return place.has_value() ? std::optional(ids.at(*place)) : std::nullopt;
}

void ReactionSystem::BelieveInTown(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* found = registry.Valid(entity) ? registry.TryGet<TownImpression>(entity) : nullptr;
	if (found == nullptr || !Locator::infoConstants::has_value())
	{
		return;
	}
	auto& impression = *found;
	const auto& info = Locator::infoConstants::value();
	const float decay = info.player.computerPlayerBeliefChangeDecay;
	const float lostTownScale = registry.Context().mapScriptGlobals.lostTownScale;
	const auto desireDecay = DesireDecayTable(info.townDesire);
	// Its boredom with each kind of reaction wears off, as long as it is still bored
	for (auto& [type, boredom] : impression.boredom)
	{
		if (const auto* reactionInfo = InfoOf(type))
		{
			boredom = magic::BoredomAtTownTurn(boredom, reactionInfo->additionToTownBoredomMultipliers, lostTownScale);
		}
	}
	const auto gained = magic::town_belief::Turn(impression.belief, decay);
	const auto* town = registry.TryGet<const Town>(entity);
	if (town == nullptr)
	{
		return;
	}
	// The belief gained rises as a symbol from the town centre's foot, in the believer's colour
	if (!gained.empty() && Locator::particleRuleSystem::has_value())
	{
		if (const auto centre = TownCentreOf(registry, town->id); centre.has_value())
		{
			for (const auto& [player, amount] : gained)
			{
				villager_reactions::ShowTownBelief(*centre, player, amount);
			}
		}
	}
	// When the town gets belief, its desire levels go back to the table values. A town that wants more than a level
	// loses belief in its owner. The loss shows no symbol.
	if (!gained.empty())
	{
		magic::town_belief::ResetDesireLevels(impression.belief, desireDecay);
	}
	if (const auto* wants = registry.TryGet<const TownDesire>(entity))
	{
		magic::town_belief::LoseBeliefToDesires(impression.belief, town->owner, DesireWithBoosts(*wants), desireDecay,
		                                        info.belief.minimumThreshold);
	}
	// The player it believes in most takes it; a player losing it believes less in every town they hold
	const auto taker = magic::town_belief::Ownership(impression.belief, town->owner, info.belief.claimedTownBeliefMultiplier,
	                                                 ecs::game_players::Count());
	if (!taker.has_value())
	{
		return;
	}
	const auto loser = town->owner;
	if (loser != PlayerNames::NEUTRAL)
	{
		registry.Each<const Town>([&](entt::entity held, const Town& heldTown) {
			auto* heldImpression = heldTown.owner == loser ? registry.TryGet<TownImpression>(held) : nullptr;
			if (heldImpression != nullptr)
			{
				magic::town_belief::LostTown(heldImpression->belief, loser, info.belief.lostATownBeliefInPlayerMultiplier,
				                             lostTownScale);
			}
		});
	}
	// The advisors of the player at this computer say a line about the town lost or won
	if (Locator::guidanceSystem::has_value())
	{
		Locator::guidanceSystem::value().TownChangedHands(entity, loser, *taker);
	}
	// The player it believes in most takes it at once, in its own turn
	if (Locator::townSystem::has_value())
	{
		Locator::townSystem::value().ClaimTown(entity, *taker);
	}
}

std::optional<float> ReactionSystem::CreatureImpressiveValue(const Active& reaction, entt::entity villager, entt::entity town,
                                                             float boredom) const
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto watched = reaction.source.initiator;
	const auto* info = InfoOf(reaction.source.type);
	// A creature that makes a reaction of any kind impresses by its own value. Villagers can see it, or it can win a
	// fight or burn. A miracle that a creature cast impresses as a miracle.
	if (reaction.source.balance != Balance::Things || info == nullptr || !registry.Valid(watched) ||
	    !registry.AllOf<Creature, Transform>(watched) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& constants = Locator::infoConstants::value();
	const auto& body = registry.Get<const Creature>(watched);
	// In Creature Isle, the chicken and the crocodile have rows after the rows of the info struct
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	const auto* speciesRow = info::CreatureRowIn(constants, extras, creature::InfoRow(body.species));
	if (speciesRow == nullptr)
	{
		return std::nullopt;
	}
	const auto& species = *speciesRow;
	// What it last finished doing, the first of the table before it has done anything
	const auto* mind = registry.TryGet<const CreatureMindState>(watched);
	const auto action = mind != nullptr ? mind->lastActionDone.value_or(0) : 0;
	const auto* actionRow = LoadedCreatureAction(action);
	const float actionImpressiveness = actionRow != nullptr ? actionRow->impressiveness : 0.0f;
	// A town still only curious about the creature believes as its table says for seeing one at all
	std::optional<float> curious;
	if (town != entt::null && ecs::villager_creature::AttitudeOf(town, watched) == ecs::creature_attitude::Attitude::Curious)
	{
		curious = float {constants.town.oneOffBeliefForCreature};
	}
	return magic::CreatureImpressiveValue({
	    .landBalance = GetLandBalance(Balance::Things),
	    .actionImpressiveness = actionImpressiveness,
	    .reactionMultiplier =
	        magic::ReactionMultiplier(reaction.source.type, info->defaultReactionImpressiveMultiplier, std::nullopt),
	    .curiousTownBelief = curious,
	    .distance = gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, villager),
	                                            ecs::thing_map_place::Of(registry, watched)),
	    .maxDistance = info->maxReactionDistance,
	    .boredom = boredom,
	    .size = ShownSize(body),
	    .sizeAddition = species.impressiveSizeAddition,
	    .sizeMultiplier = species.impressiveSizeMultiplier,
	});
}

void ReactionSystem::Impress(const Active& reaction, entt::entity living, const map_coords::MapCoords& at, bool symbol)
{
	const auto* info = InfoOf(reaction.source.type);
	const auto& source = reaction.source;
	// What belongs to no player impresses no one
	if (info == nullptr || source.playerless)
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	// Measured across the land between map positions, as the game measures it
	const float distance = gutils::GetDistanceInMetres(at, MapPlaceOf(reaction));
	// A reaction to food or wood impresses a villager by how much its town wants what it shows; one without a town by 1
	const auto multiplier = [&](entt::entity town) {
		std::optional<float> desire;
		if (info->correspondingTownDesire != TownDesireInfo::None && town != entt::null && registry.Valid(town))
		{
			if (const auto* wants = registry.TryGet<const TownDesire>(town))
			{
				desire = town_desire::GetDesire(*wants, static_cast<size_t>(info->correspondingTownDesire));
			}
		}
		return magic::ReactionMultiplier(source.type, info->defaultReactionImpressiveMultiplier, desire);
	};
	// An artefact worth enough makes the thing it is more impressive to whoever sees it, as long as it is worth so much
	const float artefact = Locator::artefactSystem::has_value() && source.initiator != entt::null
	                           ? Locator::artefactSystem::value().ImpressiveModifier(source.initiator)
	                           : 1.0f;
	// A thing in the world, which is not a miracle, a missionary or a creature, impresses by the value of its own table and
	// from where it is now. A thing with no table keeps the value that its reaction has.
	const bool thing =
	    source.balance == Balance::Things &&
	    !(source.initiator != entt::null && registry.Valid(source.initiator) && registry.AllOf<Creature>(source.initiator));
	float thingValue = source.impressiveValue;
	float thingDistance = distance;
	if (thing && source.initiator != entt::null && registry.Valid(source.initiator))
	{
		if (const auto* thingInfo = ImpressingInfoOf(registry, source.initiator))
		{
			thingValue = thingInfo->impressiveValue;
		}
		if (registry.AllOf<Transform>(source.initiator))
		{
			thingDistance = gutils::GetDistanceInMetres(at, ecs::thing_map_place::Of(registry, source.initiator));
		}
	}
	const auto value = [&](float boredom, entt::entity town) {
		// A scaffold has its own impressiveness, as a thing in the world with the value of its scaffolds
		if (const auto scaffold = ScaffoldImpressiveValue(reaction, at, boredom, multiplier(town), artefact))
		{
			return *scaffold;
		}
		if (thing)
		{
			return magic::ObjectImpressiveValue({.landBalance = GetLandBalance(Balance::Things),
			                                     .impressiveValue = thingValue,
			                                     .reactionMultiplier = multiplier(town),
			                                     .distance = thingDistance,
			                                     .maxDistance = info->maxReactionDistance,
			                                     .boredom = boredom,
			                                     .artefact = artefact});
		}
		// The preaching of a missionary has its own order of products, and no artefact or power changes it
		if (source.balance == Balance::Missionaries)
		{
			return magic::MissionaryImpressiveValue({.landBalance = GetLandBalance(source.balance),
			                                         .impressiveValue = PreachingValueOf(registry, source.initiator),
			                                         .reactionMultiplier = multiplier(town),
			                                         .distance = distance,
			                                         .maxDistance = info->maxReactionDistance,
			                                         .boredom = boredom});
		}
		return artefact * magic::ImpressiveValue({.landBalance = GetLandBalance(source.balance),
		                                          .impressiveValue = source.impressiveValue,
		                                          .reactionMultiplier = multiplier(town),
		                                          .distance = distance,
		                                          .maxDistance = info->maxReactionDistance,
		                                          .power = source.power,
		                                          .boredom = boredom});
	};
	if (const auto* villager = registry.TryGet<const Villager>(living))
	{
		// A villager believes in the player, through its town, which tires of the same kind of thing
		if (villager->town == entt::null || !registry.Valid(villager->town))
		{
			return;
		}
		auto* impression = &villager_reactions::ImpressionOf(villager->town);
		auto& boredom = impression->boredom.try_emplace(source.type, 1.0f).first->second;
		const float share = villager_reactions::TownShare(villager->town);
		const auto creature = CreatureImpressiveValue(reaction, living, villager->town, boredom);
		// A town that the shield's player attacked last takes nothing from the shield
		const auto* shieldObject = source.initiator != entt::null && registry.Valid(source.initiator)
		                               ? registry.TryGet<const MagicShield>(source.initiator)
		                               : nullptr;
		const auto* aggression = registry.TryGet<const TownAggression>(villager->town);
		const bool attackedByShieldPlayer = aggression != nullptr && aggression->record.lastAggressor == source.player;
		const bool ignored = shieldObject != nullptr && magic::shield::TownIgnoresShield(source.type, attackedByShieldPlayer);
		const float belief = ignored ? 0.0f : creature.value_or(value(boredom, villager->town)) * share;
		magic::town_belief::Add(impression->belief, source.player, belief);
		impression->lastImpression = belief;
		villager_reactions::ShowBelief(living, source.player, belief, info->alignmentForSFX, symbol);
		// Whatever a villager is impressed by moves the player's alignment a little, by how much its town wants what it
		// shows for those kinds that look to a desire
		std::optional<float> desire;
		if (info->correspondingTownDesireForAlignment != TownDesireInfo::None)
		{
			if (const auto* wants = registry.TryGet<const TownDesire>(villager->town))
			{
				desire = town_desire::GetRawDesire(*wants, static_cast<size_t>(info->correspondingTownDesireForAlignment));
			}
		}
		if (Locator::alignmentSystem::has_value())
		{
			auto& alignment = Locator::alignmentSystem::value();
			const float change = magic::DampAlignmentChange(magic::ImpressionAlignment(info->alignmentModifier, desire),
			                                                alignment.GetPlayerAlignment(source.player));
			alignment.AddToHistory(source.player, AlignmentCause::Reaction, change);
			alignment.AddPendingAlignment(source.player, change);
		}
		// The town tires of the kind of thing, by its share of the town. A scaffold tires the town by its own amount.
		if (Locator::infoConstants::has_value())
		{
			const bool scaffold = source.initiator != entt::null && registry.Valid(source.initiator) &&
			                      registry.AllOf<Scaffold>(source.initiator);
			const float step =
			    scaffold ? scaffold_impression::k_BoredomStep : Locator::infoConstants::value().belief.defaultBoredomOfMe;
			boredom = magic::BoredomAfterImpression(boredom, step * share);
		}
		return;
	}
	if (const auto* creature = registry.TryGet<const Creature>(living))
	{
		// A creature is impressed by what its own player does, by a creature's hand or the player's, and by what another
		// creature itself does; a miracle another player made impresses it not at all. Its own doings don't impress it.
		if (living == source.initiator)
		{
			return;
		}
		// A creature has no town
		const float base = value(1.0f, entt::null);
		auto* impression = registry.TryGet<CreatureImpression>(living);
		if (impression == nullptr)
		{
			impression = &registry.Assign<CreatureImpression>(living);
		}
		if (creature->owner == source.player)
		{
			impression->byOwnPlayer += base * magic::k_CreatureImpressedByOwnPlayer;
		}
		else if (registry.Valid(source.initiator) && registry.AllOf<Creature>(source.initiator))
		{
			impression->byOtherCreatures += base * magic::k_CreatureImpressedByOtherCreature;
		}
	}
}

std::optional<float> ReactionSystem::ScaffoldImpressiveValue(const Active& reaction, const map_coords::MapCoords& at,
                                                             float boredom, float reactionMultiplier, float artefact) const
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto scaffold = reaction.source.initiator;
	const auto* info = InfoOf(reaction.source.type);
	if (info == nullptr || scaffold == entt::null || !registry.Valid(scaffold) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto* data = registry.TryGet<const Scaffold>(scaffold);
	const auto* transform = registry.TryGet<const Transform>(scaffold);
	if (data == nullptr || transform == nullptr)
	{
		return std::nullopt;
	}
	// The scaffold is a thing in the world, at the distance between the watcher and the scaffold
	const auto& scaffoldInfo = static_cast<const GObjectInfo&>(Locator::infoConstants::value().scaffold);
	const float objectValue = magic::ObjectImpressiveValue({
	    .landBalance = GetLandBalance(Balance::Things),
	    .impressiveValue = scaffoldInfo.impressiveValue,
	    .reactionMultiplier = reactionMultiplier,
	    .distance = gutils::GetDistanceInMetres(at, map_coords::FromMetres({transform->position.x, transform->position.z})),
	    .maxDistance = info->maxReactionDistance,
	    .boredom = boredom,
	    .artefact = artefact,
	});
	// A scaffold on a site is as impressive as the town of the building wants that kind of building
	std::optional<float> siteWant;
	if (data->site != entt::null && registry.Valid(data->site))
	{
		const auto town = ecs::town_homes::TownOfAbode(registry, data->site);
		const auto* wants = town != entt::null && registry.Valid(town) ? registry.TryGet<const TownDesire>(town) : nullptr;
		if (wants != nullptr)
		{
			const auto kind = scaffold_impression::SiteWant(registry.AllOf<Abode>(data->site));
			siteWant = town_desire::GetRawDesire(*wants, static_cast<size_t>(kind));
		}
	}
	return scaffold_impression::ImpressiveValue(workshop::ValueOfScale(transform->scale.x), objectValue, siteWant);
}

void ReactionSystem::Impress(uint32_t id, entt::entity living)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto found = std::ranges::find(_reactions, id, &Active::id);
	if (found == _reactions.end() || living == entt::null || !registry.Valid(living))
	{
		return;
	}
	if (!registry.AllOf<Transform>(living))
	{
		return;
	}
	// This impression comes from the spread of a scaffold to the near towns, which shows no symbol of the belief
	Impress(*found, living, ecs::thing_map_place::Of(registry, living), false);
}

void ReactionSystem::GiveTownBelief(entt::entity town, PlayerNames player, float amount, entt::entity from,
                                    GuidanceAlignment alignment)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (town == entt::null || !registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return;
	}
	magic::town_belief::Add(villager_reactions::ImpressionOf(town).belief, player, amount);
	if (from != entt::null && registry.Valid(from) && registry.AllOf<Transform>(from))
	{
		villager_reactions::ShowObjectBelief(from, town, player, amount, alignment);
	}
}

void ReactionSystem::SaveState(reflection::BinaryWriter& out) const
{
	reflection::Save(out, _reactions);
	reflection::Save(out, _nextId);
	// A saved game keeps no reaction that spread last, because its load starts the turns of the reactions again
	reflection::Save(out, _savedGameForm ? size_t {0} : _cursor);
	reflection::Save(out, _turn);
	reflection::Save(out, _joins);
	reflection::Save(out, _landBalances);
	std::vector<std::optional<map_coords::MapCoords>> mapPlaces;
	mapPlaces.reserve(_reactions.size());
	std::ranges::transform(_reactions, std::back_inserter(mapPlaces), &Active::mapPlace);
	reflection::Save(out, mapPlaces);
}

bool ReactionSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _reactions);
	for (auto& reaction : _reactions)
	{
		SetStopsGroupWhenGone(reaction);
	}
	reflection::Load(in, _nextId);
	reflection::Load(in, _cursor);
	reflection::Load(in, _turn);
	reflection::Load(in, _joins);
	reflection::Load(in, _landBalances);
	// A save from before the map places has none: each reaction then measures from the map position of its metres
	if (in.Remaining() > 0)
	{
		std::vector<std::optional<map_coords::MapCoords>> mapPlaces;
		reflection::Load(in, mapPlaces);
		for (size_t i = 0; i < std::min(mapPlaces.size(), _reactions.size()); ++i)
		{
			_reactions[i].mapPlace = mapPlaces[i];
		}
	}
	// The load of a saved game starts the turns of the reactions again from the newest reaction, as the game's load does
	if (_savedGameForm)
	{
		_cursor = 0;
	}
	return !in.Failed();
}

void ReactionSystem::Reset()
{
	_reactions.clear();
	if (std::exchange(_freshIdsAtNextReset, false))
	{
		_nextId = 1;
	}
	_cursor = 0;
	_turn = 0;
	_joins = 0;
	_landBalances = {1.0f, 1.0f, 1.0f};
	_gainShown = {};
}

std::vector<uint32_t> ReactionSystem::Restore(std::span<const Restored> reactions, uint32_t turn)
{
	// The reactions of the land stop, as the game deletes them before it reads the saved game
	for (const auto id : Ids())
	{
		ShutDown(id);
	}
	// No reaction spread last, so the newest spreads first
	_cursor = 0;
	_turn = turn;
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<uint32_t> ids;
	ids.reserve(reactions.size());
	for (const auto& restored : reactions)
	{
		auto& reaction = _reactions.emplace_back(restored.reaction);
		reaction.id = _nextId++;
		SetStopsGroupWhenGone(reaction);
		ids.push_back(reaction.id);
		for (const auto living : restored.takers)
		{
			if (!registry.Valid(living))
			{
				continue;
			}
			auto* state = registry.TryGet<LivingReaction>(living);
			if (state == nullptr)
			{
				state = &registry.Assign<LivingReaction>(living);
			}
			state->reaction = reaction.id;
			ecs::reaction_groups::Changed(registry, living);
			state->type = reaction.source.type;
			state->startTurn = turn;
			state->joined = ++_joins;
		}
	}
	return ids;
}

void ReactionSystem::TownGainsTurn(uint32_t turn)
{
	_gainShown = {};
	if (turn % magic::town_belief::k_GainShownEvery != 0)
	{
		return;
	}
	// Each player adds what each town gained in them, in the order of the game's list of all the towns. Every tally
	// goes back to nothing.
	std::array<float, magic::town_belief::k_PlayerCount> gained {};
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto entity : ecs::player_towns::AllMadeNewestFirst(registry))
	{
		auto* impression = registry.TryGet<TownImpression>(entity);
		if (impression == nullptr)
		{
			continue;
		}
		const auto town = magic::town_belief::TakeGainedSinceShown(impression->belief);
		for (size_t p = 0; p < gained.size(); ++p)
		{
			gained.at(p) += town.at(p);
		}
	}
	for (size_t p = 0; p < gained.size(); ++p)
	{
		_gainShown.at(p) = magic::town_belief::GainShown(gained.at(p));
	}
}

std::optional<float> ReactionSystem::TakeGainShown(PlayerNames player)
{
	const auto p = static_cast<size_t>(player);
	return p < _gainShown.size() ? std::exchange(_gainShown.at(p), std::nullopt) : std::nullopt;
}

std::vector<ReactionSystemInterface::Active> ReactionSystem::ReactionsAt(const glm::vec3& point) const
{
	std::vector<Active> found;
	std::ranges::copy_if(_reactions, std::back_inserter(found), [&point](const Active& reaction) {
		return glm::distance(point, reaction.source.position) <= reaction.reach;
	});
	return found;
}
