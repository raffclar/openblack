/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ArtefactSystem.h"

#include <algorithm>
#include <optional>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>

#include "3D/L3DMesh.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "ECS/ArtefactRules.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/MagicForest.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownArtefact.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Dances.h"
#include "ECS/DrawnPlace.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Registry.h"
#include "ECS/RegistryContext.h"
#include "ECS/RelaxationRules.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/FootballSystemInterface.h"
#include "ECS/Systems/FootpathSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/TownCensus.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Particles/ParticleDrawFrame.h"
#include "Physics/ObjectRules.h"
#include "Resources/ResourcesInterface.h"
#include "VillagerDance.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace rules = openblack::ecs::artefact_rules;

namespace
{
/// The land balances a script may set: how impressive things are, and how fast artefacts gain worth
constexpr size_t k_ImpressivenessBalance = 1;
constexpr size_t k_ArtefactSpeedBalance = 6;
/// An owner's symbol floats this far above its artefact's model (in its model's half heights), or this far above the
/// top of a thing without a model
constexpr float k_SymbolHalfHeights = 1.2f;
constexpr float k_SymbolOverTop = 2.0f;

ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

uint32_t Turn()
{
	return Locator::time::value().GetTurn();
}

float LandBalance(size_t index)
{
	return Entities().Context().mapScriptGlobals.landBalance.at(index);
}

/// The row of the dances' table of a dance, none for one out of it
const GDanceInfo* DanceInfoOf(const Dance& dance)
{
	const auto& table = Locator::infoConstants::value().dance;
	const auto row = static_cast<size_t>(dance.type);
	return dance.type != DanceInfo::None && row < table.size() ? &table.at(row) : nullptr;
}

Dance* DanceOf(const TownArtefact& artefact)
{
	return ecs::dances::IsDance(Entities(), artefact.dance) ? &Entities().Get<Dance>(artefact.dance) : nullptr;
}

glm::vec3 PositionOf(entt::entity thing)
{
	return Entities().Get<const Transform>(thing).position;
}

/// How impressive an object's kind is, by the land's balance of impressiveness
float ImpressivenessOf(entt::entity object)
{
	const auto* info = ecs::world_objects::InfoOf(object);
	return info != nullptr ? LandBalance(k_ImpressivenessBalance) * info->impressiveValue : 0.0f;
}

/// The adults and children of a town now. The game counts each villager that joins or leaves the town.
uint32_t PopulationOf(entt::entity town)
{
	return Entities().Valid(town) ? ecs::town_census::CountOf(Entities(), town).people : 0;
}

/// Whether a thing is of a kind that stays in its place: a building, a field, a tree, a dead tree, a rock or other
/// static, a feature or a big forest. A villager, a creature, a pot, a loose object, the football and a scaffold move.
bool StaysInPlace(entt::entity thing)
{
	return Entities().AnyOf<Abode, SpellDispenser, Field, Tree, DeadTree, MobileStatic, Feature, AnimatedStatic, BigForest>(
	    thing);
}

bool IsTown(entt::entity town)
{
	return town != entt::null && Entities().Valid(town) && Entities().AllOf<Town>(town);
}
} // namespace

void ArtefactSystem::AddToTown(entt::entity object, entt::entity town, PlayerNames player)
{
	auto& registry = Entities();
	auto* artefact = registry.TryGet<TownArtefact>(object);
	// An artefact that is not among the artefacts of this town now becomes its newest, also when it was among the
	// artefacts of another town
	const bool joinsFront = artefact == nullptr || artefact_rules::JoinsFrontOfTown(artefact->inTown, artefact->town == town);
	if (artefact == nullptr)
	{
		// A new artefact is worth what its kind impresses villagers
		const auto* info = world_objects::InfoOf(object);
		artefact = &registry.Assign<TownArtefact>(
		    object,
		    TownArtefact {.town = town, .player = player, .value = info != nullptr ? info->villagerImpressiveValue : 0.0f});
		CreateEffectIfNecessary(object, *artefact);
	}
	else
	{
		artefact->town = town;
	}
	if (joinsFront)
	{
		artefact->inTown = true;
		artefact->joined = ++_joined;
	}
	// The player always has a value here: the hand and the land's script both give a player, the neutral one at least
	if (artefact_rules::ShowsDeedToCreature(registry.AnyOf<Tree, MagicTree>(object)) &&
	    Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().PlayerDid(physics::objects::k_DeedMakeArtefact, PositionOf(object), object,
		                                               player);
	}
}

void ArtefactSystem::Restore(entt::entity object, const TownArtefact& artefact)
{
	auto& registry = Entities();
	auto& restored = registry.AssignOrReplace<TownArtefact>(object, artefact);
	restored.effect = 0;
	restored.symbol = false;
	restored.symbolMilliseconds = 0.0f;
	if (restored.inTown)
	{
		restored.joined = ++_joined;
	}
	CreateEffectIfNecessary(object, restored);
}

void ArtefactSystem::AddToSite(entt::entity object, entt::entity site, PlayerNames player)
{
	auto& registry = Entities();
	auto* artefact = registry.TryGet<TownArtefact>(object);
	if (artefact == nullptr)
	{
		const auto* info = world_objects::InfoOf(object);
		artefact = &registry.Assign<TownArtefact>(
		    object,
		    TownArtefact {.site = site, .player = player, .value = info != nullptr ? info->villagerImpressiveValue : 0.0f});
		CreateEffectIfNecessary(object, *artefact);
	}
	artefact->site = site;
	artefact->inSite = true;
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().PlayerDid(physics::objects::k_DeedMakeArtefact, PositionOf(object), object,
		                                               player);
	}
}

void ArtefactSystem::Taken(entt::entity object, PlayerNames player)
{
	auto* artefact = Entities().TryGet<TownArtefact>(object);
	if (artefact == nullptr)
	{
		return;
	}
	Remove(*artefact);
	artefact->player = player;
}

void ArtefactSystem::Remove(TownArtefact& artefact)
{
	// Out of its town and its site: a dance under way sends its dancers back to their lives
	const auto leave = [this, &artefact](bool& member) {
		if (!member)
		{
			return;
		}
		member = false;
		if (const auto* dance = DanceOf(artefact);
		    dance != nullptr && dance->state == Dance::State::Dancing && artefact.dancing)
		{
			SetDancersState(artefact.dance, VillagerStates::DecideWhatToDo);
			artefact.dancing = false;
		}
	};
	leave(artefact.inTown);
	leave(artefact.inSite);
}

std::vector<entt::entity> ArtefactSystem::ArtefactsOf(entt::entity town) const
{
	std::vector<std::pair<uint64_t, entt::entity>> found;
	Entities().Each<const TownArtefact>([&found, town](entt::entity object, const TownArtefact& artefact) {
		if (artefact.inTown && artefact.town == town)
		{
			found.emplace_back(artefact.joined, object);
		}
	});
	std::ranges::sort(found, std::greater {}, &std::pair<uint64_t, entt::entity>::first);
	std::vector<entt::entity> objects;
	objects.reserve(found.size());
	std::ranges::transform(found, std::back_inserter(objects), &std::pair<uint64_t, entt::entity>::second);
	return objects;
}

void ArtefactSystem::ProcessTurn()
{
	auto& registry = Entities();
	if (!Locator::infoConstants::has_value() || !Locator::time::has_value())
	{
		return;
	}
	std::vector<entt::entity> towns;
	registry.Each<const Town>([&towns](entt::entity town, const Town&) { towns.push_back(town); });
	for (const auto town : towns)
	{
		ProcessTown(town);
	}
}

void ArtefactSystem::ProcessTown(entt::entity town)
{
	auto& registry = Entities();
	if (!Locator::infoConstants::has_value() || !Locator::time::has_value())
	{
		return;
	}
	for (const auto object : ArtefactsOf(town))
	{
		if (registry.Valid(object) && registry.AllOf<TownArtefact>(object))
		{
			Process(object, registry.Get<TownArtefact>(object));
		}
	}
}

void ArtefactSystem::Process(entt::entity object, TownArtefact& artefact)
{
	// A glow that has gone out is forgotten
	if (artefact.effect != 0 &&
	    (!Locator::effectRequestSystem::has_value() || !Locator::effectRequestSystem::value().IsRunning(artefact.effect)))
	{
		artefact.effect = 0;
	}
	if (auto* dance = DanceOf(artefact))
	{
		if (dance->state == Dance::State::Dancing)
		{
			if (dance->dancers == 0)
			{
				// A dance left with no dancers ends
				dance->state = Dance::State::Stopped;
				artefact.dancing = false;
			}
			else
			{
				GiveBeliefIfNecessary(object, artefact);
				if (!artefact.dancing)
				{
					// The dance has started: every dancer dances
					artefact.dancing = true;
					artefact.danceStarted = Turn();
					SetDancersState(artefact.dance, VillagerStates::ArtifactDance);
				}
				else
				{
					StopDanceIfNecessary(object, artefact, false);
				}
			}
		}
		else if (artefact.dancing)
		{
			// The dance stopped by itself: it ends now
			StopDanceIfNecessary(object, artefact, true);
		}
	}
	else
	{
		artefact.dance = entt::null;
	}
	if (artefact.town != entt::null && !IsTown(artefact.town))
	{
		artefact.town = entt::null;
	}
}

void ArtefactSystem::StopDanceIfNecessary(entt::entity object, TownArtefact& artefact, bool force)
{
	auto* dance = DanceOf(artefact);
	if (dance == nullptr)
	{
		return;
	}
	const bool over = rules::DanceTimeLeft(dance->duration, Turn(), artefact.danceStarted) == 0;
	if (!over && !force)
	{
		return;
	}
	const bool townRelaxes = Locator::townDesireSystem::has_value() && artefact.town != entt::null &&
	                         Locator::townDesireSystem::value().GetMostWanted(artefact.town) == TownDesireInfo::ForRelaxation;
	const bool backToLife = !townRelaxes || force;
	// A dance in its owner's own town raises its worth
	if (IsTown(artefact.town) && artefact.player == Entities().Get<const Town>(artefact.town).owner)
	{
		const auto& town = Entities().Get<const Town>(artefact.town);
		std::optional<float> belief;
		if (town.owner != PlayerNames::NEUTRAL)
		{
			const auto* impression = Entities().TryGet<const TownImpression>(artefact.town);
			belief = impression != nullptr ? impression->belief.belief.at(static_cast<size_t>(town.owner)) : 0.0f;
		}
		const auto* info = world_objects::InfoOf(object);
		const auto* danceInfo = DanceInfoOf(*dance);
		const float gain = rules::DanceGain({
		    .townModifier = rules::TownModifier(belief),
		    .artefactMultiplier = info != nullptr ? info->artifactMultiplier : 0.0f,
		    .dancers = dance->dancers,
		    .maximumDancers = danceInfo != nullptr ? danceInfo->maximumDancers : 0,
		    .danced = Turn() - artefact.danceStarted,
		    .duration = dance->duration,
		    .artefactSpeed = LandBalance(k_ArtefactSpeedBalance),
		});
		SetValue(object, artefact, rules::AddToWorth(artefact.value, gain));
		dance = DanceOf(artefact);
		if (dance == nullptr)
		{
			return;
		}
	}
	// While the town most wants to relax, its dancers wait for the next dance; otherwise they go back to their lives
	SetDancersState(artefact.dance, backToLife ? VillagerStates::DecideWhatToDo : VillagerStates::WaitForArtifactDance);
	if (auto* stopped = DanceOf(artefact))
	{
		stopped->state = Dance::State::Stopped;
	}
	artefact.dancing = false;
}

void ArtefactSystem::GiveBeliefIfNecessary(entt::entity object, TownArtefact& artefact)
{
	auto& registry = Entities();
	if (!IsTown(artefact.town) || !artefact.player.has_value() ||
	    *artefact.player == registry.Get<const Town>(artefact.town).owner)
	{
		return;
	}
	const auto& townInfo = Locator::infoConstants::value().town;
	const uint32_t gap = townInfo.numGameTurnsBetweenGettingBeliefForArtifacts;
	auto& gifts = registry.AllOf<TownArtefactGifts>(artefact.town) ? registry.Get<TownArtefactGifts>(artefact.town)
	                                                               : registry.Assign<TownArtefactGifts>(artefact.town);
	auto& last = gifts.lastGift.at(static_cast<size_t>(*artefact.player));
	const uint32_t random = Locator::gameRandom::value().GameRand(rules::GiftRandomLimit(gap));
	if (!rules::BeliefGiftDue(Turn() - last, random, gap))
	{
		return;
	}
	last = Turn();
	const auto* dance = DanceOf(artefact);
	const float belief = rules::DancingBelief({
	    .worth = artefact.value,
	    .impressiveness = ImpressivenessOf(object),
	    .dancers = dance != nullptr ? dance->dancers : 0,
	    .population = PopulationOf(artefact.town),
	    .beliefMultiplier = townInfo.multiplierForBeliefFromVillagersDancingAroundArtifact,
	});
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().GiveTownBelief(artefact.town, *artefact.player, belief, object,
		                                                GuidanceAlignment::Good);
	}
}

bool ArtefactSystem::OfferRelaxation(entt::entity town, entt::entity villager)
{
	if (!IsTown(town) || !Locator::infoConstants::has_value())
	{
		return false;
	}
	// The town's football pitch is weighed first. Its player's creature comes next, but a creature never draws anyone.
	const auto football =
	    Locator::footballSystem::has_value() ? Locator::footballSystem::value().RelaxationDesire(town, villager) : std::nullopt;
	const auto artefacts = ArtefactsOf(town);
	std::vector<float> desires;
	desires.reserve(artefacts.size());
	for (const auto object : artefacts)
	{
		desires.push_back(JoiningDesire(object, Entities().Get<const TownArtefact>(object), villager));
	}
	const auto chosen = relaxation_rules::Choose(football, desires);
	switch (chosen.choice)
	{
	case relaxation_rules::Choice::Artefact:
	{
		const auto object = artefacts.at(chosen.index);
		return JoinDance(object, Entities().Get<TownArtefact>(object), villager);
	}
	case relaxation_rules::Choice::Football:
		// The villager comes to the town's pitch to play, to be the referee, or to watch
		return Locator::footballSystem::has_value() && Locator::footballSystem::value().Join(town, villager);
	case relaxation_rules::Choice::None:
		break;
	}
	return false;
}

float ArtefactSystem::JoiningDesire(entt::entity object, const TownArtefact& artefact, entt::entity villager) const
{
	const float distance = glm::distance(glm::xz(PositionOf(object)), glm::xz(PositionOf(villager)));
	rules::JoiningInputs in {.dancing = artefact.dancing, .distance = distance};
	const auto type = rules::DanceForRadius(world_objects::SizeOf(object).radius);
	const auto& table = Locator::infoConstants::value().dance;
	in.maximumDancers = table.at(static_cast<size_t>(type)).maximumDancers;
	if (const auto* dance = DanceOf(artefact))
	{
		in.dancers = dance->dancers;
		in.running = dance->state != Dance::State::Stopped;
		in.duration = dance->duration;
		in.sinceStart = Turn() - dance->startTurn;
		if (const auto* info = DanceInfoOf(*dance))
		{
			in.maximumDancers = info->maximumDancers;
		}
	}
	return rules::JoiningDesire(in, gutils::GetDistanceModifier(distance, rules::k_JoiningReach));
}

bool ArtefactSystem::JoinDance(entt::entity object, TownArtefact& artefact, entt::entity villager)
{
	auto& registry = Entities();
	const auto position = PositionOf(object);
	if (DanceOf(artefact) == nullptr && Locator::danceSystem::has_value())
	{
		// Its dance is chosen by how wide it is, made where it stands for its town, lasting the dance's length
		const auto type = rules::DanceForRadius(world_objects::SizeOf(object).radius);
		const auto& info = Locator::infoConstants::value().dance.at(static_cast<size_t>(type));
		artefact.dance = Locator::danceSystem::value().Create(type, position, object, info.duration, false, artefact.town);
	}
	auto* dance = DanceOf(artefact);
	if (dance == nullptr)
	{
		return false;
	}
	// An artefact moved since its dance was set out takes its dance with it
	const auto place = map_coords::FromMetres(glm::xz(position));
	if (dance->place.x != place.x || dance->place.z != place.z || dance->place.altitude != place.altitude)
	{
		dance->place = place;
		// A path goes to it from the storage pit of the town nearest it
		if (Locator::footpathSystem::has_value())
		{
			Locator::footpathSystem::value().DanceMoved(artefact.dance);
		}
	}
	if (!dances::AddDancer(registry, artefact.dance, villager, villager_dance::DanceSex(villager)))
	{
		return false;
	}
	if (auto* action = registry.TryGet<LivingAction>(villager); action != nullptr && Locator::livingActionSystem::has_value())
	{
		Locator::livingActionSystem::value().VillagerSetState(*action, LivingAction::Index::Top,
		                                                      VillagerStates::WaitForArtifactDance, false);
	}
	return true;
}

void ArtefactSystem::SetDancersState(entt::entity dance, VillagerStates state) const
{
	auto& registry = Entities();
	if (!Locator::livingActionSystem::has_value())
	{
		return;
	}
	for (const auto dancer : dances::Dancers(registry, dance))
	{
		if (!registry.Valid(dancer) || !registry.AllOf<Villager>(dancer))
		{
			continue;
		}
		if (auto* action = registry.TryGet<LivingAction>(dancer))
		{
			Locator::livingActionSystem::value().VillagerSetState(*action, LivingAction::Index::Top, state, false);
		}
	}
}

void ArtefactSystem::MakeArtefact(entt::entity object, std::optional<entt::entity> town, PlayerNames player, float worth)
{
	auto& registry = Entities();
	if (!registry.Valid(object) || !registry.AllOf<Transform>(object) || world_objects::InfoOf(object) == nullptr)
	{
		return;
	}
	// The script makes an artefact only of a kind of thing that stays in its place, and only of a thing that can become an
	// artefact
	const auto* kind = world_objects::InfoOf(object);
	if (!StaysInPlace(object) || !rules::CanBecomeArtefact(kind->artifactMultiplier, registry.AllOf<InScript>(object)))
	{
		return;
	}
	if (!town.has_value() || !IsTown(*town))
	{
		// Without a town of its own it joins its nearest town when that town is its player's. The search goes over the
		// game's list of all the towns, by the game's map distance.
		const auto at = glm::xz(PositionOf(object));
		std::vector<entt::entity> entities;
		std::vector<rules::NearbyTown> towns;
		for (const auto entity : ecs::player_towns::AllMadeNewestFirst(registry))
		{
			const auto* transform = registry.TryGet<const Transform>(entity);
			if (transform == nullptr)
			{
				continue;
			}
			towns.push_back({.index = entities.size(),
			                 .owner = registry.Get<const Town>(entity).owner,
			                 .distance = gutils::GetDistanceInMetres(at, glm::xz(transform->position))});
			entities.push_back(entity);
		}
		const auto chosen = rules::TownForMadeArtefact(towns, player);
		town = chosen.has_value() ? std::optional(entities.at(*chosen)) : std::nullopt;
	}
	if (town.has_value())
	{
		AddToTown(object, *town, player);
	}
	else if (!registry.AllOf<TownArtefact>(object))
	{
		const auto* info = world_objects::InfoOf(object);
		registry.Assign<TownArtefact>(object, TownArtefact {.player = player, .value = info->villagerImpressiveValue});
	}
	if (auto* artefact = registry.TryGet<TownArtefact>(object))
	{
		SetValue(object, *artefact, worth);
	}
}

bool ArtefactSystem::SetWorth(entt::entity object, float worth)
{
	auto* artefact = Entities().Valid(object) ? Entities().TryGet<TownArtefact>(object) : nullptr;
	if (artefact == nullptr)
	{
		return false;
	}
	SetValue(object, *artefact, worth);
	return true;
}

void ArtefactSystem::SetValue(entt::entity object, TownArtefact& artefact, float value)
{
	artefact.value = value;
	CreateEffectIfNecessary(object, artefact);
	if (artefact.effect == 0 || !Locator::effectRequestSystem::has_value())
	{
		return;
	}
	auto& effects = Locator::effectRequestSystem::value();
	if (!effects.IsRunning(artefact.effect))
	{
		artefact.effect = 0;
		return;
	}
	// The glow is as strong as it is worth
	effects.SetPower(artefact.effect, artefact.value);
}

void ArtefactSystem::CreateEffectIfNecessary(entt::entity object, TownArtefact& artefact)
{
	if (object == entt::null || artefact.effect != 0 || !rules::Glows(artefact.value))
	{
		return;
	}
	if (Locator::effectRequestSystem::has_value())
	{
		auto& effects = Locator::effectRequestSystem::value();
		artefact.effect =
		    effects.Start({.type = SpotVisualType::MagicFxOnObject, .position = PositionOf(object), .owner = object});
		// A glow that did not start keeps no number
		if (!effects.IsRunning(artefact.effect))
		{
			artefact.effect = 0;
		}
		else
		{
			// It acts on its object, in its owner's colours
			const auto& spot =
			    Locator::infoConstants::value().spotVisual.at(static_cast<size_t>(SpotVisualType::MagicFxOnObject));
			if (spot.targetOwnerObject != 1)
			{
				effects.AddTarget(artefact.effect, object);
			}
			if (artefact.player.has_value())
			{
				effects.SetPlayer(artefact.effect, static_cast<int>(*artefact.player));
			}
		}
	}
	// Its owner's symbol is made with it, shown once it is worth more
	artefact.symbol = true;
}

void ArtefactSystem::PowerUpSite(entt::entity site, uint32_t dancers)
{
	auto& registry = Entities();
	if (!Locator::time::has_value() || Turn() % rules::k_SitePowerUpTurns != 0 || !registry.Valid(site) ||
	    !registry.AllOf<WorshipSite>(site) || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto& component = registry.Get<const WorshipSite>(site);
	const auto& table = Locator::infoConstants::value().worshipSite;
	const auto row = static_cast<size_t>(component.tribe);
	if (row >= table.size())
	{
		return;
	}
	// By how many of its player's people dance at it
	uint32_t population = 0;
	registry.Each<const Town>([&population, &component](entt::entity town, const Town& data) {
		if (data.owner == component.player)
		{
			population += PopulationOf(town);
		}
	});
	const float gain =
	    rules::SitePowerUp(LandBalance(k_ArtefactSpeedBalance), table.at(row).artifactPowerupMultiplier, dancers, population);
	if (gain == 0.0f)
	{
		return;
	}
	std::vector<entt::entity> artefacts;
	registry.Each<const TownArtefact>([&artefacts, site](entt::entity object, const TownArtefact& artefact) {
		if (artefact.inSite && artefact.site == site)
		{
			artefacts.push_back(object);
		}
	});
	for (const auto object : artefacts)
	{
		auto& artefact = registry.Get<TownArtefact>(object);
		SetValue(object, artefact, rules::AddToWorth(artefact.value, gain));
	}
}

void ArtefactSystem::UpdateFrame(float gameMilliseconds)
{
	// Only a computer that shows the effects counts the time of the symbols
	if (!Locator::effectRequestSystem::has_value() || !Locator::effectRequestSystem::value().ShowsEffects() ||
	    !Locator::entitiesRegistry::has_value())
	{
		return;
	}
	auto& registry = Entities();
	std::vector<particles::draw::PlayerSymbol> symbols;
	const ecs::drawn_place::DrawnPlaces drawnPlaces(registry);
	registry.Each<TownArtefact, const Transform>([&symbols, &registry, &drawnPlaces, gameMilliseconds](
	                                                 entt::entity object, TownArtefact& artefact, const Transform& transform) {
		// Only a town's artefacts show their symbols, and only once worth enough
		if (!artefact.inTown || !artefact.symbol || !rules::ShowsSymbol(artefact.value) || !artefact.player.has_value())
		{
			return;
		}
		// Over the middle of its model, by more than its half height; over the top of a thing without one. The symbol is
		// over the model where the frame draws it, thus it stays on an artefact that moves between the turns.
		glm::vec3 at = transform.position + glm::vec3(0.0f, world_objects::SizeOf(object).height + k_SymbolOverTop, 0.0f);
		if (const auto* mesh = registry.TryGet<const Mesh>(object);
		    mesh != nullptr && Locator::resources::has_value() && Locator::resources::value().GetMeshes().Contains(mesh->id))
		{
			const auto box = Locator::resources::value().GetMeshes().Handle(mesh->id)->GetBoundingBox();
			at = glm::vec3(drawnPlaces.ModelMatrixOf(object, transform) * glm::vec4(box.Center(), 1.0f));
			at.y += box.Size().y * 0.5f * transform.scale.y * k_SymbolHalfHeights;
		}
		artefact.symbolMilliseconds += gameMilliseconds;
		symbols.push_back({.position = at,
		                   .scale = rules::k_SymbolScale,
		                   .milliseconds = artefact.symbolMilliseconds,
		                   .player = static_cast<int>(*artefact.player)});
	});
	Locator::effectRequestSystem::value().SetPlayerSymbols(std::move(symbols));
}

uint32_t ArtefactSystem::CountFor(PlayerNames player) const
{
	uint32_t count = 0;
	if (!Locator::entitiesRegistry::has_value())
	{
		return count;
	}
	Entities().Each<const TownArtefact>([&count, player](const TownArtefact& artefact) {
		if (artefact.inTown && artefact.player == player)
		{
			++count;
		}
	});
	return count;
}

float ArtefactSystem::ImpressiveModifier(entt::entity object) const
{
	const auto* artefact = Locator::entitiesRegistry::has_value() && Entities().Valid(object)
	                           ? Entities().TryGet<const TownArtefact>(object)
	                           : nullptr;
	return artefact != nullptr ? rules::ImpressiveModifier(artefact->value) : 1.0f;
}
