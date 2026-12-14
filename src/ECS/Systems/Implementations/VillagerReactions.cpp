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

#include "VillagerReactions.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <utility>

#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>

#include "3D/InfluenceCircle.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Dances.h"
#include "ECS/GamePlayers.h"
#include "ECS/PlayerColour.h"
#include "ECS/ReactionGroups.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownCensus.h"
#include "ECS/TownDesire.h"
#include "ECS/VillagerAge.h"
#include "ECS/VillagerMemory.h"
#include "ECS/VillagerNeeds.h"
#include "ECS/VillagerSpeed.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/ReactionRules.h"
#include "Magic/TownBelief.h"
#include "Magic/VillagerReactionRules.h"
#include "MagicLiving.h"
#include "ObjectMeasures.h"
#include "Particles/ParticleEffect.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "VillagerAnimate.h"
#include "VillagerBuild.h"
#include "VillagerCover.h"
#include "VillagerCreatureReactions.h"
#include "VillagerDance.h"
#include "VillagerDisciples.h"
#include "VillagerFire.h"
#include "VillagerForester.h"
#include "VillagerHome.h"
#include "VillagerMagicTree.h"
#include "VillagerMourning.h"
#include "VillagerPhysics.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// A building at least this wide, in metres from its middle, is danced round by the large building dance
constexpr float k_LargeBuildingRadius = 10.0f;
/// A watching villager turns this many game angles (2048 to the circle) a turn towards what it watches: an eighth of a
/// half turn. A quick look turns twice as far.
constexpr int32_t k_WatchTurn = 0x80;
constexpr int32_t k_QuickWatchTurn = 0x100;

/// The share a town takes is padded by this, so that an empty town takes a share at all
constexpr float k_BeliefShareSmall = 0.001f;
/// A symbol of belief is worth the belief by this many
constexpr float k_BeliefSpriteScale = 10000.0f;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

const GVillagerInfo& InfoOf(const Villager& villager)
{
	const auto& infos = Locator::infoConstants::value().villager;
	return infos.at(static_cast<size_t>(RowOf(villager, GVillagerInfo::Find)));
}

/// The land balances of how fast villagers go and how belief speeds them
constexpr size_t k_SpeedBalance = 4;
constexpr size_t k_BeliefSpeedBalance = 7;

/// The state a villager is to end up in: the state it is in if that is an end in itself, else where it is going
VillagerStates FinalStateOf(const LivingAction& action);

const GVillagerStateTableInfo& StateInfo(VillagerStates state)
{
	return Locator::infoConstants::value().villagerStateTable.at(static_cast<size_t>(state));
}

VillagerStates FinalStateOf(const LivingAction& action)
{
	const auto top = static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Top)));
	return StateInfo(top).isFinalState != 0
	           ? top
	           : static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Final)));
}

VillagerStates StateOf(const LivingAction& action, LivingAction::Index index)
{
	return Locator::livingActionSystem::value().VillagerGetState(action, index);
}

void SetTop(LivingAction& action, VillagerStates state)
{
	Locator::livingActionSystem::value().VillagerSetState(action, LivingAction::Index::Top, state, false);
}

/// What the villager reacts to and where it is now, none once its reaction has gone
std::optional<ReactionSystemInterface::Active> ReactionOf(entt::entity villager)
{
	const auto* state = EntityRegistry().TryGet<const LivingReaction>(villager);
	if (state == nullptr || state->reaction == 0 || !Locator::reactionSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::reactionSystem::value().Find(state->reaction);
}

/// The villager stops reacting and goes back to what it was doing
uint32_t GiveUp(LivingAction& action)
{
	villager_reactions::StopReacting(action);
	return 0;
}

/// Whether the thing that the villager reacts to is there and available. A thing that the world removed is not
/// available. A villager that dies is not available
bool ThingAvailable(const ReactionSystemInterface::Active& reaction)
{
	const auto& registry = EntityRegistry();
	const auto thing = reaction.source.initiator;
	if (thing == entt::null || !registry.Valid(thing))
	{
		return false;
	}
	const auto* action = registry.AllOf<Villager>(thing) ? registry.TryGet<const LivingAction>(thing) : nullptr;
	return action == nullptr || Locator::livingActionSystem::value().VillagerGetFinalState(*action) != VillagerStates::Dying;
}

/// Whether the villager holds a reaction: one of the reactions going on, or a fire's
bool HoldsReaction(entt::entity villager)
{
	const auto* state = EntityRegistry().TryGet<const LivingReaction>(villager);
	const auto* fire = EntityRegistry().TryGet<const VillagerFireState>(villager);
	return (state != nullptr && state->reaction != 0) || (fire != nullptr && fire->reaction != 0);
}

/// The villager turns towards a point by at most a step a turn, in whole game angles: whether it now faces it
bool TurnTowards(entt::entity villager, const glm::vec3& point, int32_t step = k_WatchTurn)
{
	return ecs::villager_build::FaceTowards(villager, glm::xz(point), step);
}
/// The same towards a map position
bool TurnTowards(entt::entity villager, const map_coords::MapCoords& place, int32_t step = k_WatchTurn)
{
	return ecs::villager_build::FaceTowards(villager, map_coords::WholeXZ(place), step);
}

/// Where the thing of a reaction is, as the map keeps it: the thing while it has a place, else the point of the reaction
map_coords::MapCoords ThingPlace(const ReactionSystemInterface::Active& reaction)
{
	const auto& registry = EntityRegistry();
	const auto thing = reaction.source.initiator;
	if (thing != entt::null && registry.Valid(thing) && registry.AllOf<Transform>(thing))
	{
		return ecs::thing_map_place::Of(registry, thing);
	}
	return map_coords::FromMetres(glm::xz(reaction.source.position));
}

/// The point in the world of a thing at its map position: the land there plus the height of the thing above the land
glm::vec3 WorldPointOf(entt::entity thing)
{
	return map_coords::ToWorld(Locator::terrainSystem::value(), ecs::thing_map_place::OfWithAltitude(EntityRegistry(), thing));
}

/// The same for the thing of a reaction, else the point of the reaction
glm::vec3 ThingWorldPoint(const ReactionSystemInterface::Active& reaction)
{
	const auto& registry = EntityRegistry();
	const auto thing = reaction.source.initiator;
	if (thing != entt::null && registry.Valid(thing) && registry.AllOf<Transform>(thing))
	{
		return WorldPointOf(thing);
	}
	return reaction.source.position;
}
/// The awe of a town's people at the belief that it gained: the guidance sometimes plays a voice at the thing
void BeliefVoiceOf(entt::entity source, entt::entity town, PlayerNames player, GuidanceAlignment alignment)
{
	auto& registry = EntityRegistry();
	if (!Locator::guidanceSystem::has_value() || town == entt::null || !registry.Valid(town))
	{
		return;
	}
	const auto* impression = registry.TryGet<const TownImpression>(town);
	if (impression == nullptr)
	{
		return;
	}
	const auto share = guidance::BeliefVoiceShare(impression->belief.belief, static_cast<size_t>(player));
	if (!share.has_value())
	{
		return;
	}
	Locator::guidanceSystem::value().BeliefVoice(registry.Get<const Transform>(source).position, *share, alignment);
}
/// A town's celebration with no town centre makes one dance about the town, the dance about a person, as the first
/// villager takes it up. No villager joins this dance: only a script can put dancers in it.
void MakeTownCelebrationDance(uint32_t reactionId)
{
	auto& registry = EntityRegistry();
	if (!Locator::reactionSystem::has_value() || !Locator::danceSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	auto& reactions = Locator::reactionSystem::value();
	const auto reaction = reactions.Find(reactionId);
	if (!reaction.has_value() || (reaction->dance != entt::null && registry.Valid(reaction->dance)))
	{
		return;
	}
	const auto town = reaction->source.initiator;
	if (!registry.Valid(town) || !registry.AllOf<Transform>(town))
	{
		return;
	}
	const auto& info = Locator::infoConstants::value().dance.at(static_cast<size_t>(DanceInfo::DanceAroundPerson));
	const auto dance = Locator::danceSystem::value().Create(
	    DanceInfo::DanceAroundPerson, registry.Get<const Transform>(town).position, entt::null, info.duration, false, town);
	if (dance != entt::null)
	{
		reactions.SetDance(reactionId, dance);
	}
}

/// The dance a new building's reaction is danced round, made as the first villager joins: the small or the large
/// building dance by how wide the building is. Whether the villager joined a group of it (else it has no room); none
/// when there is no dance to join.
std::optional<bool> JoinNewBuildingDance(entt::entity villager, uint32_t reactionId)
{
	auto& registry = EntityRegistry();
	if (!Locator::reactionSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	auto& reactions = Locator::reactionSystem::value();
	const auto reaction = reactions.Find(reactionId);
	if (!reaction.has_value())
	{
		return std::nullopt;
	}
	auto dance = reaction->dance;
	if (dance == entt::null || !registry.Valid(dance))
	{
		const auto building = reaction->source.initiator;
		if (!Locator::danceSystem::has_value() || !registry.Valid(building) || !registry.AllOf<Transform>(building))
		{
			return std::nullopt;
		}
		const auto type = object_measures::TwoDRadius(registry, building) < k_LargeBuildingRadius ? DanceInfo::BuildingSmall
		                                                                                          : DanceInfo::BuildingLarge;
		const auto& info = Locator::infoConstants::value().dance.at(static_cast<size_t>(type));
		// The dance's footpath comes from the storage pit of the first dancer's town
		dance = Locator::danceSystem::value().Create(type, registry.Get<const Transform>(building).position, building,
		                                             info.duration, false, registry.Get<const Villager>(villager).town);
		if (dance == entt::null)
		{
			return std::nullopt;
		}
		reactions.SetDance(reactionId, dance);
	}
	return ecs::dances::AddDancer(registry, dance, villager, ecs::villager_dance::DanceSex(villager));
}
} // namespace

bool villager_reactions::Available(entt::entity villager, Reaction type)
{
	auto& registry = EntityRegistry();
	const auto* component = registry.TryGet<const Villager>(villager);
	const auto* action = registry.TryGet<const LivingAction>(villager);
	if (component == nullptr || action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return false;
	}
	// A villager that its worship site counts as a worshipper does not react
	if (const auto* worshipper = registry.TryGet<const Worshipper>(villager); worshipper != nullptr && worshipper->atWorship)
	{
		return false;
	}
	// Judged by the state it is to end up in, which must let it react, and not be dying, dead or past reacting
	const auto state = FinalStateOf(*action);
	bool stateLetsItReact = StateInfo(state).availableForReaction != 0;
	switch (state)
	{
	case VillagerStates::InDance:
	case VillagerStates::SetDying:
	case VillagerStates::Dying:
	case VillagerStates::Dead:
	case VillagerStates::Drowning:
	case VillagerStates::Downed:
	case VillagerStates::BeingEaten:
	case VillagerStates::WaitForAnimation:
		stateLetsItReact = false;
		break;
	default:
		break;
	}
	// Nor dying where it is now, nor under the control of a script, and too weak to react to anything but food
	const auto now = StateOf(*action, LivingAction::Index::Top);
	// A villager in a football match does not react. The game also tests for a villager on a structure, but no code of the game
	// puts a villager on a structure.
	if (const auto* player = registry.TryGet<const Footballer>(villager); player != nullptr && player->inMatch)
	{
		stateLetsItReact = false;
	}
	return magic::villager_reaction::Available({.stateLetsItReact = stateLetsItReact,
	                                            .dyingNow = now == VillagerStates::SetDying || now == VillagerStates::Dying,
	                                            .scriptControlled = registry.AllOf<ScriptControlled>(villager),
	                                            .life = component->life,
	                                            .crawlLife = InfoOf(*component).lifeWhenCrawlsWounded},
	                                           type);
}

villager_reactions::Taken villager_reactions::Start(entt::entity villager, Reaction type, LivingReaction& state,
                                                    bool wasReacting)
{
	auto& registry = EntityRegistry();
	auto* action = registry.TryGet<LivingAction>(villager);
	if (action == nullptr)
	{
		return Taken::Impressed;
	}
	// A new building: it joins the dance round it, or with no room in the dance looks at it
	if (type == Reaction::ReactToNewBuilding)
	{
		const auto joined = JoinNewBuildingDance(villager, state.reaction);
		if (!joined.has_value())
		{
			return Taken::No;
		}
		if (!wasReacting)
		{
			villager_reactions::RememberStateToGoBackTo(*action);
		}
		SetTop(*action, *joined ? VillagerStates::DanceWhileReacting : VillagerStates::LookingAtObjectReaction);
		return *joined ? Taken::NotImpressed : Taken::Impressed;
	}
	// A creature: its town starts to watch it, and by how the town feels about it the villager inspects it or runs; an
	// indifferent town's villager doesn't take it up
	if (type == Reaction::ReactToCreature)
	{
		const auto creature = ReactingTo(villager);
		const auto first = creature.has_value() ? ecs::villager_creature::Setup(villager, *creature) : std::nullopt;
		if (!first.has_value())
		{
			return Taken::No;
		}
		if (!wasReacting)
		{
			villager_reactions::RememberStateToGoBackTo(*action);
		}
		SetTop(*action, *first);
		// The creature impresses it by its size, what it last did and how its town feels about it
		return Taken::Impressed;
	}
	// A disciple near it starts its work: the villager can follow it to that work one time. The villager does not hold
	// the reaction, and the disciple does not impress it.
	if (type == Reaction::ReactToDroppedByHand)
	{
		if (const auto disciple = ReactingTo(villager); disciple.has_value())
		{
			ecs::villager_disciple::Follow(*action, *disciple);
		}
		return Taken::No;
	}
	// A hunter: one on its way to hide counts its time inside afresh and is neither taken up nor impressed; any other
	// is frightened by it
	if (type == Reaction::FleeFromPredator)
	{
		if (FinalStateOf(*action) == VillagerStates::GoAndHideInNearbyBuilding)
		{
			ecs::villager_cover::ResetHidingTurns(villager);
			return Taken::No;
		}
		if (!wasReacting)
		{
			villager_reactions::RememberStateToGoBackTo(*action);
		}
		SetTop(*action, VillagerStates::FleeingFromPredatorReaction);
		return Taken::Impressed;
	}
	if (!wasReacting)
	{
		villager_reactions::RememberStateToGoBackTo(*action);
	}
	switch (type)
	{
	case Reaction::FleeFromObject:
	case Reaction::FleeFromSpell:
	case Reaction::ReactToBurningObjectInHand:
		SetTop(*action, VillagerStates::FleeingFromObjectReaction);
		break;
	case Reaction::LookAtObject:
	case Reaction::LookAtSpell:
	case Reaction::LookAtNiceSpell:
	case Reaction::ReactToImpressiveSpell:
	case Reaction::ReactToScaffold:
		// It looks at it: a thing that came to rest, a miracle, a scaffold put up for a building
		SetTop(*action, VillagerStates::LookingAtObjectReaction);
		break;
	case Reaction::ReactToTeleport:
		// It turns aside into the stone
		if (Locator::teleportSystem::has_value())
		{
			if (const auto reaction = Locator::reactionSystem::value().Find(state.reaction))
			{
				Locator::teleportSystem::value().SetupReact(reaction->source.initiator, villager);
			}
		}
		break;
	case Reaction::ReactToFlyingObject:
		// It points at what flies by, or runs from it coming too near
		if (Locator::reactionSystem::has_value())
		{
			if (const auto reaction = Locator::reactionSystem::value().Find(state.reaction))
			{
				villager_physics::SetupReactToFlyingObject(villager, reaction->source.initiator);
			}
		}
		break;
	case Reaction::ReactToFight:
		// It goes to its place round the arena to watch the fight
		SetTop(*action, VillagerStates::InitialiseFightReaction);
		break;
	case Reaction::ReactToFood:
		// It goes to the food
		SetTop(*action, VillagerStates::GotoFoodReaction);
		break;
	case Reaction::ReactToWood:
		// It goes to the wood, remembering it
		if (Locator::reactionSystem::has_value())
		{
			if (const auto reaction = Locator::reactionSystem::value().Find(state.reaction))
			{
				ecs::villager_forester::SetupReactToWood(villager, reaction->source.initiator);
			}
		}
		SetTop(*action, VillagerStates::GotoWoodReaction);
		break;
	case Reaction::ReactToVillagerInHand:
		// It waits for the one held, a mate to be
		SetTop(*action, VillagerStates::WaitForMate);
		break;
	case Reaction::ReactToBreeder:
		// It goes to the breeder to make love
		SetTop(*action, VillagerStates::ReactToBreeder);
		break;
	case Reaction::ReactToTownCelebration:
		// Its own town celebrating with no town centre, it looks at the town. The first one makes the town's dance.
		MakeTownCelebrationDance(state.reaction);
		SetTop(*action, VillagerStates::LookingAtObjectReaction);
		break;
	case Reaction::ReactToDeath:
		// It points at the dead, goes to look or, at a dead creature, watches it
		if (const auto dead = ReactingTo(villager); dead.has_value())
		{
			ecs::villager_mourning::Setup(*action, *dead);
		}
		break;
	case Reaction::Fainting:
		// The fart of a creature makes the villager faint. It stays where it is and does nothing until the reaction ends
		SetTop(*action, VillagerStates::FaintingReaction);
		break;
	case Reaction::ReactToMagicTree:
		// It goes from tree to tree of the forest miracle and looks at them
		if (const auto tree = ReactingTo(villager); tree.has_value())
		{
			ecs::villager_magic_tree::Setup(*action, *tree);
		}
		break;
	case Reaction::ReactToFire:
		// The fire's own states take over, from the object burning
		if (Locator::reactionSystem::has_value())
		{
			if (const auto reaction = Locator::reactionSystem::value().Find(state.reaction))
			{
				villager_fire::SetupReactToFire(villager, reaction->source.initiator, state.reaction);
			}
		}
		break;
	default:
		break;
	}
	return Taken::Impressed;
}

bool villager_reactions::ActsOut(Reaction type)
{
	switch (type)
	{
	case Reaction::FleeFromObject:
	case Reaction::FleeFromSpell:
	case Reaction::ReactToBurningObjectInHand:
	case Reaction::LookAtObject:
	case Reaction::LookAtSpell:
	case Reaction::ReactToScaffold:
	case Reaction::LookAtNiceSpell:
	case Reaction::ReactToImpressiveSpell:
	case Reaction::ReactToTeleport:
	case Reaction::ReactToFlyingObject:
	case Reaction::ReactToFight:
	case Reaction::ReactToFood:
	case Reaction::ReactToWood:
	case Reaction::ReactToVillagerInHand:
	case Reaction::ReactToBreeder:
	case Reaction::ReactToDeath:
	case Reaction::ReactToFire:
	case Reaction::ReactToNewBuilding:
	case Reaction::ReactToTownCelebration:
	case Reaction::ReactToCreature:
	case Reaction::Fainting:
	case Reaction::FleeFromPredator:
	case Reaction::ReactToMagicTree:
		return true;
	default:
		return false;
	}
}

void villager_reactions::Stop(entt::entity villager, LivingReaction& state, bool resetState)
{
	// Ending a reaction leaves the villager's speed alone: only its next change of state sets it
	auto* action = EntityRegistry().TryGet<LivingAction>(villager);
	if (!resetState || action == nullptr)
	{
		return;
	}
	// TODO(raffclar): a reaction villagers don't act out yet left them doing what they were doing, so there is nothing
	// to go back from; it is only let go. Once each is acted out it ends as every other does.
	if (!ActsOut(state.type))
	{
		LetGo(villager);
		return;
	}
	StopReacting(*action);
}

void villager_reactions::RememberStateToGoBackTo(LivingAction& action)
{
	villager_memory::StorePreviousState(action);
}

void villager_reactions::GoBackToRemembered(LivingAction& action, bool firemanDecidesWhenNothingRemembered)
{
	auto& living = Locator::livingActionSystem::value();
	const auto remembered = StateOf(action, LivingAction::Index::Previous);
	auto resume = static_cast<VillagerStates>(StateInfo(remembered).resumeState);
	if (firemanDecidesWhenNothingRemembered)
	{
		resume = villager_fire::StateToGoBackTo(resume);
	}
	if (!living.VillagerChangeTopState(action, resume))
	{
		// The states it is in won't let it go: it is put straight into deciding what to do, with none of their rules
		living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::DecideWhatToDo, true);
	}
	living.VillagerSetState(action, LivingAction::Index::Previous, VillagerStates::InvalidState, true);
}

void villager_reactions::GoBackAfterReacting(LivingAction& action)
{
	const auto villager = EntityRegistry().ToEntity(action);
	const auto* state = EntityRegistry().TryGet<const LivingReaction>(villager);
	const bool fireman = villager_fire::IsFireMan(villager) || (state != nullptr && state->type == Reaction::ReactToFire);
	GoBackToRemembered(action, fireman);
	// Still heading for a reaction's state, with the reaction over, it decides afresh
	if (StateInfo(FinalStateOf(action)).isReactionState != 0)
	{
		SetTop(action, VillagerStates::DecideWhatToDo);
	}
}

void villager_reactions::LetGo(entt::entity villager)
{
	auto& registry = EntityRegistry();
	// Dancing in its reaction's dance, it leaves the dance
	if (const auto* action = registry.TryGet<const LivingAction>(villager);
	    action != nullptr && Locator::livingActionSystem::has_value() &&
	    StateOf(*action, LivingAction::Index::Top) == VillagerStates::DanceWhileReacting &&
	    ecs::dances::DanceOf(registry, villager) != entt::null)
	{
		ecs::dances::RemoveDancer(registry, villager);
	}
	if (auto* fire = registry.TryGet<VillagerFireState>(villager))
	{
		fire->reaction = 0;
		fire->reactionTarget = entt::null;
	}
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().StopReacting(villager);
	}
	else if (auto* state = registry.TryGet<LivingReaction>(villager))
	{
		state->reaction = 0;
		ecs::reaction_groups::Changed(registry, villager);
		state->type = Reaction::None;
	}
}

uint32_t villager_reactions::StopReacting(LivingAction& action)
{
	const auto villager = EntityRegistry().ToEntity(action);
	GoBackAfterReacting(action);
	if (HoldsReaction(villager))
	{
		LetGo(villager);
	}
	return 0;
}

bool villager_reactions::ExitReaction(LivingAction& action, VillagerStates next)
{
	auto& registry = EntityRegistry();
	const auto villager = registry.ToEntity(action);
	// The circle it was walking round, and any trial of going round it the other way, are forgotten
	registry.Remove<WallHugObjectReference, WallHugLookahead>(villager);
	if (StateInfo(next).isReactionState == 0 && HoldsReaction(villager))
	{
		LetGo(villager);
	}
	return false;
}

uint32_t villager_reactions::Fleeing(LivingAction& action)
{
	auto& registry = EntityRegistry();
	const auto villager = registry.ToEntity(action);
	const auto reaction = ReactionOf(villager);
	const auto* info = reaction.has_value() && Locator::infoConstants::has_value()
	                       ? &Locator::infoConstants::value().reaction.at(static_cast<size_t>(reaction->source.type))
	                       : nullptr;
	// The villager stops when the thing that it flees is not available
	if (info == nullptr || !ThingAvailable(*reaction))
	{
		return GiveUp(action);
	}
	const auto here = thing_map_place::Of(registry, villager);
	const auto object = ThingPlace(*reaction);
	// The distance is on the land between the two map positions. The height does not change it.
	const float distance = gutils::GetDistanceInMetres(here, object);
	if (distance > info->maxDistanceToRunAwayFromObject)
	{
		return GiveUp(action);
	}
	// Far enough from what isn't coming at it, it turns and watches. The way from the thing to the villager is between
	// their points in the world at their map positions.
	if (distance > info->minDistanceToRunAwayFromObject &&
	    !magic::ComingTowards(WorldPointOf(villager), ThingWorldPoint(*reaction), reaction->velocity))
	{
		SetTop(action, VillagerStates::FleeingAndLookingAtObjectReaction);
		TurnTowards(villager, object);
		return 0;
	}
	// The game takes random numbers only for a thing that moves
	std::optional<glm::vec2> random;
	if (magic::Moves(reaction->velocity) && Locator::gameRandom::has_value())
	{
		auto& gameRandom = Locator::gameRandom::value();
		const float x = gameRandom.GameFloatRand(magic::k_FleeJitter);
		const float z = gameRandom.GameFloatRand(magic::k_FleeJitter);
		random = glm::vec2(x, z);
	}
	// It runs there at its speed for fleeing and watching, then watches. With no point on the map it stays where it is
	// and tries again on the next turn.
	const auto& island = Locator::terrainSystem::value();
	const auto ground = [&island](const map_coords::MapCoords& place) { return map_coords::GroundAt(island, place); };
	if (const auto goal = magic::FleePlace(here, object, reaction->velocity, random, magic::k_FleeStep, ground);
	    goal.has_value())
	{
		villager_home::SetupMoveTo(action, *goal, VillagerStates::FleeingAndLookingAtObjectReaction);
	}
	return 0;
}

std::optional<entt::entity> villager_reactions::ReactingTo(entt::entity villager)
{
	const auto reaction = ReactionOf(villager);
	if (!reaction.has_value() || reaction->source.initiator == entt::null ||
	    !EntityRegistry().Valid(reaction->source.initiator))
	{
		return std::nullopt;
	}
	return reaction->source.initiator;
}

bool villager_reactions::AvailableForStateChange(entt::entity thing)
{
	return !EntityRegistry().AllOf<InHand>(thing);
}

bool villager_reactions::FreeForNewTask(entt::entity villager)
{
	auto& registry = EntityRegistry();
	const auto* action = registry.TryGet<const LivingAction>(villager);
	if (action == nullptr || registry.AllOf<ScriptControlled>(villager) || !AvailableForStateChange(villager) ||
	    !Locator::infoConstants::has_value())
	{
		return false;
	}
	return (StateInfo(FinalStateOf(*action)).availableFlags & 1) != 0;
}

bool villager_reactions::ReactionValidate(LivingAction& action)
{
	const auto villager = EntityRegistry().ToEntity(action);
	const auto reaction = ReactionOf(villager);
	if (!reaction.has_value() || !Locator::infoConstants::has_value())
	{
		return true;
	}
	// When the thing that the villager reacts to is gone, the villager stops at once
	const auto thing = ReactingTo(villager);
	if (!thing.has_value())
	{
		GoBackToRemembered(action, false);
		return true;
	}
	const auto& row = Locator::infoConstants::value().reaction.at(static_cast<size_t>(reaction->source.type));
	if (row.whetherReactionFinishesIfInitiatorInHand != 0 && !AvailableForStateChange(*thing))
	{
		GoBackToRemembered(action, false);
	}
	return true;
}

bool villager_reactions::LookAt(entt::entity villager, const glm::vec3& point, LookSpeed speed)
{
	return TurnTowards(villager, point, speed == LookSpeed::Quick ? k_QuickWatchTurn : k_WatchTurn);
}

bool villager_reactions::LookAt(entt::entity villager, const map_coords::MapCoords& place, LookSpeed speed)
{
	return TurnTowards(villager, place, speed == LookSpeed::Quick ? k_QuickWatchTurn : k_WatchTurn);
}

uint32_t villager_reactions::Fainting(LivingAction& /*action*/)
{
	return 1;
}

uint32_t villager_reactions::Watching(LivingAction& action)
{
	auto& registry = EntityRegistry();
	const auto villager = registry.ToEntity(action);
	const auto reaction = ReactionOf(villager);
	if (!reaction.has_value() || !Locator::infoConstants::has_value())
	{
		return GiveUp(action);
	}
	// The villager stops when the thing that it watches is not available
	if (!ThingAvailable(*reaction))
	{
		return GiveUp(action);
	}
	const auto& info = Locator::infoConstants::value().reaction.at(static_cast<size_t>(reaction->source.type));
	// The distance is between the map positions of the villager and the thing
	const auto object = ThingPlace(*reaction);
	if (gutils::GetDistanceInMetres(thing_map_place::Of(registry, villager), object) > info.maxDistanceToRunAwayFromObject)
	{
		return GiveUp(action);
	}
	TurnTowards(villager, object);
	return 0;
}

uint32_t villager_reactions::DanceWhileReacting(LivingAction& action)
{
	auto& registry = EntityRegistry();
	const auto villager = registry.ToEntity(action);
	// One that stands where a walk to the dance ends walks to its own place first
	if (ecs::villager_dance::WalkToOwnPlace(action, VillagerStates::DanceWhileReacting))
	{
		return 1;
	}
	if (ecs::dances::DanceOf(registry, villager) == entt::null)
	{
		// Out of the dance, it decides what to do at once
		SetTop(action, VillagerStates::DecideWhatToDo);
		return Locator::livingActionSystem::value().VillagerCallState(action, LivingAction::Index::Top);
	}
	return ecs::villager_dance::PerformDance(action, VillagerStates::DanceWhileReacting);
}

namespace
{
/// How far a villager is from a burning thing, between their map positions, and how fast the thing moves, in metres a
/// second: a thing that does not walk keeps still as far as this goes
std::pair<float, float> BurningThingFrom(entt::entity villager, entt::entity thing)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(thing) || !registry.AllOf<Transform>(thing) || !registry.AllOf<Transform>(villager))
	{
		return {std::numeric_limits<float>::max(), 0.0f};
	}
	const float distance =
	    gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, villager), ecs::thing_map_place::Of(registry, thing));
	const auto* walker = registry.TryGet<const WallHug>(thing);
	return {distance, walker != nullptr ? walker->speed : 0.0f};
}

float LeastRunDistance()
{
	return Locator::infoConstants::value()
	    .reaction.at(static_cast<size_t>(Reaction::ReactToBurningObjectInHand))
	    .minDistanceToRunAwayFromObject;
}
} // namespace

uint8_t villager_reactions::BurningInHandPriority(entt::entity villager, entt::entity thing, uint32_t tablePriority)
{
	const auto [distance, speed] = BurningThingFrom(villager, thing);
	return magic::villager_reaction::BurningInHandPriority(distance, LeastRunDistance(), speed, tablePriority);
}

uint32_t villager_reactions::BurningInHandAgainTurns(entt::entity villager, entt::entity thing, uint32_t tableTurns)
{
	const auto [distance, speed] = BurningThingFrom(villager, thing);
	return magic::villager_reaction::BurningInHandAgainTurns(distance, LeastRunDistance(), speed, tableTurns);
}

uint32_t villager_reactions::ReactToVillagerInHandPriority(entt::entity villager, entt::entity held)
{
	auto& registry = EntityRegistry();
	if (!Locator::infoConstants::has_value() || !registry.Valid(held))
	{
		return 0;
	}
	const auto* watcher = registry.TryGet<const Villager>(villager);
	const auto* heldVillager = registry.TryGet<const Villager>(held);
	const auto* heldAction = registry.TryGet<const LivingAction>(held);
	if (watcher == nullptr)
	{
		return 0;
	}
	const auto& kind = InfoOf(*watcher);
	const auto age = villager_age::AgeNow(*watcher);
	const auto& info = Locator::infoConstants::value();
	const auto watch = magic::villager_reaction::VillagerInHandWatch {
	    .heldIsVillager = heldVillager != nullptr,
	    .heldInHand = heldAction != nullptr && FinalStateOf(*heldAction) == VillagerStates::InHand,
	    .watcherSexuallyActive = kind.startHavingSexAge <= age && age < kind.stopHavingSexAge,
	    .otherSex = heldVillager != nullptr && InfoOf(*heldVillager).sex != kind.sex,
	    .samePlayer = world_objects::PlayerOf(held) == world_objects::PlayerOf(villager),
	    .watcherScripted = registry.AllOf<ScriptControlled>(villager),
	};
	return magic::villager_reaction::VillagerInHandPriority(
	    watch, info.reaction.at(static_cast<size_t>(Reaction::ReactToBreeder)).priority);
}

uint32_t villager_reactions::WaitForMate(LivingAction& action)
{
	auto& registry = EntityRegistry();
	const auto villager = registry.ToEntity(action);
	const auto reaction = ReactionOf(villager);
	if (!reaction.has_value() || !Locator::infoConstants::has_value())
	{
		return GiveUp(action);
	}
	const auto& info = Locator::infoConstants::value().reaction.at(static_cast<size_t>(reaction->source.type));
	// The distance is between the map positions of the villager and the one held
	const auto here = thing_map_place::Of(registry, villager);
	const auto there = ThingPlace(*reaction);
	if (!magic::villager_reaction::KeepsWaitingForMate(gutils::GetDistanceInMetres(here, there), info.maxReactionDistance))
	{
		GiveUp(action);
		return 1;
	}
	// It faces the one held, and stands afresh each time its clip has played through once it does
	if (TurnTowards(villager, there) && villager_animate::IsReadyForNewAnimation(action))
	{
		villager_animate::SetStateAnim(villager);
	}
	return 1;
}

float villager_reactions::TownShare(entt::entity town)
{
	auto& registry = EntityRegistry();
	// The town's people are its adults and children now, as the game counts each villager that joins or leaves the town.
	// The statistics of the town count them only at its turn, which is too late for a reaction during the land script.
	const uint32_t people = registry.Valid(town) ? ecs::town_census::CountOf(registry, town).people : 0;
	const float unmodified = Locator::infoConstants::value().town.populationForUnmodifiedBelief;
	return (unmodified + k_BeliefShareSmall) / (static_cast<float>(people) + k_BeliefShareSmall);
}

ecs::components::TownImpression& villager_reactions::ImpressionOf(entt::entity town)
{
	auto& registry = EntityRegistry();
	if (auto* impression = registry.TryGet<TownImpression>(town))
	{
		return *impression;
	}
	auto& impression = registry.Assign<TownImpression>(town);
	impression.belief.neutral = Locator::infoConstants::value().town.beliefInNeutralPlayer;
	return impression;
}

namespace
{
/// The most power the Indian tribe gave a player's miracles, none when the player is not on the land
std::optional<float> MostIndianPower(PlayerNames name)
{
	std::optional<float> power;
	EntityRegistry().Each<const Player>([name, &power](entt::entity, const Player& player) {
		if (player.name == name)
		{
			power = player.miracles.maxTribalPower.at(static_cast<size_t>(Tribe::INDIAN));
		}
	});
	return power;
}
} // namespace

void villager_reactions::SetStateSpeed(entt::entity villager, VillagerStates state)
{
	auto& registry = EntityRegistry();
	const auto* component = registry.TryGet<const Villager>(villager);
	auto* wallHug = registry.TryGet<WallHug>(villager);
	if (component == nullptr || wallHug == nullptr || !Locator::infoConstants::has_value() ||
	    !villager_speed::StateChangeSetsSpeed(registry.AllOf<ScriptControlled>(villager), registry.AllOf<Dancer>(villager)))
	{
		return;
	}
	const auto& info = InfoOf(*component);
	const auto& townInfo = Locator::infoConstants::value().town;
	const auto& globals = registry.Context().mapScriptGlobals;
	// A trader's load is weighed against the most a trader carries
	const auto* disciple = registry.TryGet<const Disciple>(villager);
	const bool trader = disciple != nullptr && disciple->type == VillagerDisciple::Trader;
	villager_speed::Inputs inputs {
	    .speeds = {static_cast<int32_t>(info.speedGroup.speedDefault), static_cast<int32_t>(info.speedGroup.speedFleeing),
	               static_cast<int32_t>(info.speedGroup.speed2), static_cast<int32_t>(info.speedGroup.speed3),
	               static_cast<int32_t>(info.speedGroup.speed4), static_cast<int32_t>(info.speedGroup.speed5)},
	    .speedIndex = StateInfo(state).speedIndex,
	    .life = magic_living::LifeOf(villager).value_or(1.0f),
	    .lifeWhenWalksWounded = info.lifeWhenWalksWounded,
	    .lifeWhenCrawlsWounded = info.lifeWhenCrawlsWounded,
	    .landSpeedBalance = globals.landBalance.at(k_SpeedBalance),
	    .landBeliefSpeedScale = globals.landBalance.at(k_BeliefSpeedBalance),
	    .beliefSpeedScaleMultiPlayer = townInfo.beliefSpeedScaleMultiPlayer,
	    .beliefSpeedScaleStory = townInfo.beliefSpeedScaleStory,
	    .multiplayer = villager_speed::MultiplayerBeliefScale(
	        registry.Context().skirmish, Locator::time::has_value() && Locator::time::value().IsNetworkGame()),
	    .landNumber = static_cast<uint32_t>(globals.landNumber),
	    .baseForTownNeedsSpeedMod = info.baseForTownNeedsSpeedMod,
	    .divisorForTownNeedsSpeedMod = info.divisorForTownNeedsSpeedMod,
	    .woodHeld = static_cast<float>(component->woodHeld),
	    .foodHeld = static_cast<float>(component->foodHeld),
	    .maxWood = static_cast<float>(trader ? info.maxTraderWoodCarried : info.maxWoodCarried),
	    .maxFood = static_cast<float>(trader ? info.maxTraderFoodCarried : info.maxFoodCarried),
	    .speedModWhenFullLoadOfWood = info.speedModWhenFullLoadOfWood,
	    .speedModWhenFullLoadOfFood = info.speedModWhenFullLoadOfFood,
	    .foodSpeedUp = component->foodSpeedUp != 0,
	    .foodPowerupIncrease = info.foodPowerupIncrease,
	};
	const auto* town = registry.Valid(component->town) ? registry.TryGet<const Town>(component->town) : nullptr;
	if (town != nullptr)
	{
		if (const auto* wants = registry.TryGet<const TownDesire>(component->town))
		{
			inputs.townNeeds = town_desire::TownNeedsSum(*wants);
		}
		// In an emergency of its town the villager runs
		inputs.townInEmergency =
		    Locator::townSystem::has_value() && Locator::townSystem::value().IsInStateOfEmergency(component->town);
		// The villager of a town with a player goes by the most Indian tribal power that player had, and in the town of
		// a player but the neutral one by the town's belief in the player against the town's own neutral belief
		const auto& belief = ImpressionOf(component->town).belief;
		const auto terms = villager_speed::TermsOfPlayer(MostIndianPower(town->owner), town->owner == PlayerNames::NEUTRAL,
		                                                 belief.belief.at(static_cast<size_t>(town->owner)), belief.neutral);
		inputs.indianPower = terms.indianPower;
		inputs.belief = terms.belief;
	}
	const auto speed = villager_speed::StateSpeed(inputs, [](float max) {
		return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameFloatRand(max) : 0.0f;
	});
	// Then its own way of going
	SetSpeed(villager, speed);
}

void villager_reactions::SetSpeed(entt::entity villager, int32_t speed)
{
	auto& registry = EntityRegistry();
	const auto* component = registry.TryGet<const Villager>(villager);
	auto* wallHug = registry.TryGet<WallHug>(villager);
	if (component == nullptr || wallHug == nullptr || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& info = InfoOf(*component);
	// Made its own way: when it was made, its age, and as an adult its belly, its life and its sex
	const auto factor = villager_speed::PersonalFactor({
	    .creationIndex = component->creationIndex,
	    .age = villager_age::AgeNow(*component),
	    .grownUpAge = info.grownUpAge,
	    .oldAge = info.oldAge,
	    .desireForFood = villager_needs::DesireForFood(component->food),
	    .life = magic_living::LifeOf(villager).value_or(1.0f),
	    .female = info.sex == SexType::Female,
	});
	wallHug->speed = GetSpeedStateSpeed(static_cast<SpeedState>(villager_speed::FinalSpeed(speed, factor)));
}

void villager_reactions::ShowTownBelief(const glm::vec3& centre, PlayerNames player, float belief)
{
	const auto amount = static_cast<int32_t>(belief * k_BeliefSpriteScale);
	if (!Locator::effectRequestSystem::has_value())
	{
		return;
	}
	const auto colour = ecs::game_players::Colour(player) & 0xFFFFFFu;
	Locator::effectRequestSystem::value().AddBeliefSprite({.position = centre, .amount = amount, .colour = colour});
}

void villager_reactions::ShowBelief(entt::entity villager, PlayerNames player, float belief, GuidanceAlignment alignment,
                                    bool symbol)
{
	ShowObjectBelief(villager, EntityRegistry().Get<const Villager>(villager).town, player, belief, alignment, symbol);
}

void villager_reactions::ShowObjectBelief(entt::entity object, entt::entity town, PlayerNames player, float belief,
                                          GuidanceAlignment alignment, bool symbol)
{
	auto& registry = EntityRegistry();
	const auto& transform = registry.Get<const Transform>(object);
	// A symbol worth at least one ten thousandth rises from the top of the thing, in the player's colour
	const auto amount = magic::town_belief::SymbolSize(belief, symbol);
	if (amount.has_value() && Locator::effectRequestSystem::has_value())
	{
		float height = 0.0f;
		if (const auto* mesh = registry.TryGet<const Mesh>(object);
		    mesh != nullptr && Locator::resources::value().GetMeshes().Contains(mesh->id))
		{
			height = Locator::resources::value().GetMeshes().Handle(mesh->id)->GetBoundingBox().Size().y * transform.scale.y;
		}
		const auto colour = ecs::game_players::Colour(player) & 0xFFFFFFu;
		Locator::effectRequestSystem::value().AddBeliefSprite(
		    {.position = transform.position + glm::vec3(0.0f, height, 0.0f), .amount = *amount, .colour = colour});
	}
	BeliefVoiceOf(object, town, player, alignment);
}
