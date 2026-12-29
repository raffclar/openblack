/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <algorithm>
#include <array>
#include <iterator>
#include <optional>
#include <ranges>
#include <span>
#include <unordered_map>
#include <utility>
#include <vector>

#include <VanillaWorld.h>
#include <glm/geometric.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "3D/TempleExteriorMorph.h"
#include "Common/GameRandom.h"
#include "ECS/Archetypes/AbodeArchetype.h"
#include "ECS/Archetypes/PotArchetype.h"
#include "ECS/Archetypes/SpellSeedArchetype.h"
#include "ECS/Archetypes/TownArchetype.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/Archetypes/VillagerArchetype.h"
#include "ECS/BuildingSiteList.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/Breeding.h"
#include "ECS/Components/ComputerPlayer.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureDance.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Footpath.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/MagicForest.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PlayerRelations.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/ResourcePile.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptAnimation.h"
#include "ECS/Components/ScriptStateArguments.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/TempleExterior.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownArtefact.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerDeath.h"
#include "ECS/Components/VillagerWork.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/Workshop.h"
#include "ECS/Components/WorshipChants.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/CreatureCastPlayer.h"
#include "ECS/Dances.h"
#include "ECS/ListOrder.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ArtefactSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TempleDestructionSystemInterface.h"
#include "ECS/Systems/TempleExteriorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/WonderSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/TempleConstruction.h"
#include "ECS/ThingCircles.h"
#include "ECS/VanillaParticleImport.h"
#include "ECS/VanillaPlayerImport.h"
#include "ECS/VanillaReactionImport.h"
#include "ECS/VanillaScriptImport.h"
#include "ECS/VanillaWorldImport.h"
#include "ECS/WallHugRules.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/ShieldRules.h"
#include "Magic/SpellLifetime.h"
#include "SaveGameSystem.h"
#include "SaveGameVanillaPlaces.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace world_import = openblack::ecs::vanilla_world_import;
namespace vanilla_reaction_import = openblack::ecs::vanilla_reaction_import;
namespace particle_import = openblack::ecs::vanilla_particle_import;
using openblack::ecs::systems::vanilla_import::EntityOf;
using openblack::ecs::systems::vanilla_import::GroundPosition;
using openblack::ecs::systems::vanilla_import::PutMoveTag;

namespace
{

/// Each player of the file gets the power of each tribe and the most power that the tribe gave it, as the file keeps
/// them
void PutTribalPowers(ecs::Registry& registry, const std::vector<world_import::ImportedTribalPower>& powers)
{
	if (!Locator::playerSystem::has_value())
	{
		return;
	}
	for (const auto& imported : powers)
	{
		const auto player = Locator::playerSystem::value().FindPlayer(imported.player);
		if (!player.has_value() || !registry.Valid(*player))
		{
			continue;
		}
		auto& miracles = registry.Get<Player>(*player).miracles;
		miracles.tribalPower = imported.power;
		miracles.maxTribalPower = imported.most;
	}
}
std::shared_ptr<spdlog::logger> ImportLog()
{
	return spdlog::get("game");
}

/// The game clears the map before it reads the world of a file. The import removes the villagers of the land, and the
/// buildings of the kinds that it makes again and the fields, before it makes them from the file.
void RemoveLandTownsContents(ecs::Registry& registry)
{
	std::vector<entt::entity> villagers;
	registry.Each<const Villager>([&villagers](entt::entity entity, const Villager&) { villagers.push_back(entity); });
	for (const auto villager : villagers)
	{
		if (Locator::townSystem::has_value())
		{
			Locator::townSystem::value().RemoveVillager(villager);
		}
		ecs::world_objects::Remove(villager);
	}
	std::ranges::fill(registry.Context().namedVillagersUsed, uint8_t {0});

	// The file gives the scaffolds
	std::vector<entt::entity> scaffolds;
	registry.Each<const Scaffold>([&scaffolds](entt::entity entity, const Scaffold&) { scaffolds.push_back(entity); });
	for (const auto scaffold : scaffolds)
	{
		ecs::world_objects::Remove(scaffold);
	}

	// The file gives the plans of buildings of the towns. A building that goes also puts a plan of itself into its town.
	// The import removes all these plans, but keeps the plans of temples.
	std::vector<entt::entity> buildings;
	registry.Each<const Abode>([&registry, &buildings](entt::entity entity, const Abode& abode) {
		if (world_import::IsImportedBuilding(abode.info) || registry.AllOf<Field>(entity))
		{
			buildings.push_back(entity);
		}
	});
	for (const auto building : buildings)
	{
		// The wood pile of a workshop goes with the workshop
		if (const auto* workshop = registry.TryGet<const Workshop>(building);
		    workshop != nullptr && registry.Valid(workshop->woodPile))
		{
			ecs::world_objects::Remove(workshop->woodPile);
		}
		ecs::world_objects::Remove(building);
	}
	std::vector<entt::entity> dispensers;
	registry.Each<const SpellDispenser>(
	    [&dispensers](entt::entity entity, const SpellDispenser&) { dispensers.push_back(entity); });
	for (const auto dispenser : dispensers)
	{
		ecs::world_objects::Remove(dispenser);
	}
	registry.Each<Town>([&registry](entt::entity, Town& town) {
		std::vector<entt::entity> removed;
		std::ranges::copy_if(town.planned, std::back_inserter(removed), [&registry](entt::entity plan) {
			return !registry.Valid(plan) || registry.AllOf<PlannedAbode>(plan);
		});
		std::erase_if(town.planned,
		              [&removed](entt::entity plan) { return std::ranges::find(removed, plan) != removed.end(); });
		for (const auto plan : removed)
		{
			if (registry.Valid(plan))
			{
				registry.Destroy(plan);
			}
		}
		town.homelessVillagers.clear();
	});
	registry.SetDirty();
}

/// Makes the miracle dispensers of the towns of the file, each with its miracle, its count of turns and its globe
void PutDispensers(ecs::Registry& registry, const world_import::ImportedTowns& imported,
                   std::unordered_map<uint32_t, entt::entity>& made)
{
	if (!Locator::magicSystem::has_value())
	{
		return;
	}
	auto& magic = Locator::magicSystem::value();
	for (const auto& file : imported.dispensers)
	{
		const auto town = made.find(file.town);
		if (town == made.end() || !registry.AllOf<Town>(town->second))
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The miracle dispenser {} of the file has no town of the file, so it is not made",
			                   file.number);
			continue;
		}
		const auto entity = magic.CreateTownDispenser(GroundPosition(file.position), file.row, file.heading, file.scale,
		                                              town->second, file.built);
		if (entity == entt::null)
		{
			continue;
		}
		ecs::world_objects::SetLife(entity, file.life);
		magic.ImportDispenser(entity, file.miracle, file.timer, file.hasGlobe);
		made.emplace(file.number, entity);
	}
}

/// Each town plans the buildings of the file, in the order of its list
void PutPlans(ecs::Registry& registry, const world_import::ImportedTowns& imported,
              std::unordered_map<uint32_t, entt::entity>& made)
{
	std::unordered_map<uint32_t, const world_import::ImportedPlan*> plans;
	for (const auto& plan : imported.plans)
	{
		plans.emplace(plan.number, &plan);
	}
	for (const auto& town : imported.towns)
	{
		for (const auto number : town.planned)
		{
			const auto plan = plans.find(number);
			if (plan == plans.end())
			{
				continue;
			}
			const auto& file = *plan->second;
			const auto entity = ecs::archetypes::AbodeArchetype::CreatePlan(town.id, GroundPosition(file.position), file.row,
			                                                                file.heading, file.scale);
			if (entity != entt::null)
			{
				registry.Get<PlannedAbode>(entity).wasBuilt = file.wasBuilt;
				made.emplace(file.number, entity);
			}
		}
	}
}

/// A pile of the land takes the amount, the poison and the rise of a pile of the file, and becomes the pile of the file
void PutPileValues(ecs::Registry& registry, entt::entity entity, const world_import::ImportedPile& file,
                   std::unordered_map<uint32_t, entt::entity>& made)
{
	auto& pot = registry.Get<Pot>(entity);
	pot.amount = file.amount;
	pot.poisoned = file.poisoned;
	pot.calling = file.calling;
	// The pile goes on from the rise of the file and does not rise again out of the ground
	if (auto* pile = registry.TryGet<ResourcePile>(entity); pile != nullptr)
	{
		pile->rise = file.rise;
		pile->risen = true;
		pile->shownAmount = file.amount;
	}
	made.emplace(file.number, entity);
}

/// Each town opens the building sites of the file. The list of a town gives the newest site first, so the import opens
/// the sites from the end of the list. A site keeps the places, the builders and the desire of the file, and its piles
/// take the values of the piles of the file.
void PutSites(ecs::Registry& registry, const world_import::ImportedTowns& imported,
              std::unordered_map<uint32_t, entt::entity>& made)
{
	std::unordered_map<uint32_t, const world_import::ImportedSite*> sites;
	for (const auto& site : imported.sites)
	{
		sites.emplace(site.number, &site);
	}
	std::vector<entt::entity> towns;
	towns.reserve(imported.towns.size());
	for (const auto& town : imported.towns)
	{
		towns.push_back(EntityOf(made, town.number));
	}
	const auto buildingOf = [&sites, &made](uint32_t number) {
		const auto site = sites.find(number);
		return site != sites.end() ? EntityOf(made, site->second->building) : entt::null;
	};
	// The town of a site is the town of its building
	const auto ownerOf = [&towns, &buildingOf](uint32_t number) -> std::optional<std::size_t> {
		const auto building = buildingOf(number);
		if (building == entt::null)
		{
			return std::nullopt;
		}
		const auto found = std::ranges::find(towns, ecs::construction::TownOfSite(building));
		return found != towns.end() ? std::optional(static_cast<std::size_t>(found - towns.begin())) : std::nullopt;
	};
	const auto listings = world_import::PlanSiteListings(imported.towns, ownerOf);
	// The sites that each town had before the load. The towns number the sites of their lists after them.
	std::vector<uint32_t> numbers(towns.size(), 0);
	for (std::size_t i = 0; i < towns.size(); ++i)
	{
		if (const auto* town = registry.Valid(towns[i]) ? registry.TryGet<Town>(towns[i]) : nullptr)
		{
			numbers[i] = town->sitesOpened;
		}
	}
	// The listings that gave a town a site it did not have before
	std::vector<bool> added(listings.size(), false);
	// First each site opens for one town and takes the values of the file
	for (std::size_t index = 0; index < listings.size(); ++index)
	{
		const auto& listing = listings[index];
		const auto site = sites.find(listing.site);
		if (listing.town != listing.opener || site == sites.end())
		{
			continue;
		}
		const auto townEntity = towns[listing.town];
		const auto& file = *site->second;
		const auto building = EntityOf(made, file.building);
		const bool had = building != entt::null && ecs::construction::SiteOf(townEntity, building) != nullptr;
		if (building == entt::null || !ecs::construction::OpenSiteForTown(building, townEntity))
		{
			continue;
		}
		added[index] = !had;
		auto* opened = ecs::construction::SiteOf(townEntity, building);
		opened->desire = file.desire;
		// A worship site that goes up has the town among the towns asked to build it, the newest first
		if (auto* worship = registry.TryGet<WorshipSite>(building);
		    worship != nullptr && registry.AllOf<BuildProgress>(building))
		{
			auto& requests = worship->buildRequests;
			if (std::ranges::none_of(requests, [townEntity](const auto& asked) { return asked.town == townEntity; }))
			{
				requests.insert(requests.begin(), {.town = townEntity, .desireBoost = file.desire});
			}
		}
		opened->places = file.places;
		opened->workerCount = file.workerCount;
		opened->workers.clear();
		for (const auto worker : file.workers)
		{
			if (const auto villager = EntityOf(made, worker); villager != entt::null)
			{
				opened->workers.push_back(villager);
			}
		}
		// The site keeps the piles that it made, and each takes the values of the pile of the file in its place. A
		// pile of the file that the site did not make yet (a site makes its pile when the first wood comes) is made at
		// the place of the file.
		const auto put = [&registry, &made](entt::entity& own, const std::optional<world_import::ImportedPile>& values) {
			if (!values.has_value())
			{
				return;
			}
			if (!registry.Valid(own) || !registry.AllOf<Pot>(own))
			{
				own =
				    ecs::archetypes::PotArchetype::CreateEmpty(GroundPosition(values->position), values->heading, values->row);
				if (own == entt::null)
				{
					return;
				}
				registry.Assign<SitePile>(own);
			}
			PutPileValues(registry, own, *values, made);
		};
		if (!file.temple)
		{
			put(opened->piles.front(), file.woodPileValues);
			continue;
		}
		// A pile that the file does not have is not on the site after the load. The site makes its piles again
		// only when wood comes and no pile is left.
		const auto count = std::min({file.piles.size(), file.pileValues.size(), opened->piles.size()});
		for (size_t i = 0; i < count; ++i)
		{
			auto& own = opened->piles.at(i);
			switch (world_import::SitePileAfterLoad(file.piles[i], file.pileValues[i].has_value()))
			{
			case world_import::SitePileLoad::Remove:
				if (registry.Valid(own) && registry.AllOf<Pot>(own))
				{
					ecs::world_objects::Remove(own);
				}
				own = entt::null;
				break;
			case world_import::SitePileLoad::TakeValues:
				put(own, file.pileValues[i]);
				break;
			case world_import::SitePileLoad::Keep:
				break;
			}
		}
	}
	// Then each other town that lists a site gets the same site
	for (std::size_t index = 0; index < listings.size(); ++index)
	{
		const auto& listing = listings[index];
		const auto building = buildingOf(listing.site);
		if (listing.town == listing.opener || building == entt::null)
		{
			continue;
		}
		auto* site = ecs::construction::SiteOf(towns[listing.opener], building);
		if (site == nullptr || !registry.Valid(towns[listing.town]) || !registry.AllOf<Town>(towns[listing.town]) ||
		    !ecs::building_site_list::Share(*site, towns[listing.town], 0))
		{
			continue;
		}
		added[index] = true;
		// A site added to a town changes what it wants
		if (Locator::townSystem::has_value())
		{
			Locator::townSystem::value().MarkDesiresChanged(towns[listing.town]);
		}
	}
	// Last each town numbers the sites of its list, the oldest first
	for (std::size_t index = 0; index < listings.size(); ++index)
	{
		const auto& listing = listings[index];
		const auto building = buildingOf(listing.site);
		auto* site =
		    added[index] && building != entt::null ? ecs::construction::SiteOf(towns[listing.opener], building) : nullptr;
		if (site != nullptr)
		{
			ecs::building_site_list::SetNumberFor(*site, towns[listing.town], ++numbers[listing.town]);
		}
	}
	for (std::size_t i = 0; i < towns.size(); ++i)
	{
		if (auto* town = registry.Valid(towns[i]) ? registry.TryGet<Town>(towns[i]) : nullptr)
		{
			town->sitesOpened = numbers[i];
		}
	}
}

/// The town takes its belief in each player from the file, and how weary it is of each kind of reaction
void PutBelief(ecs::Registry& registry, entt::entity entity, const world_import::ImportedTown& imported)
{
	auto& impression = registry.Get<TownImpression>(entity);
	auto& belief = impression.belief;
	belief.neutral = imported.beliefInNeutral;
	belief.scale = imported.beliefScale;
	if (!imported.belief.has_value())
	{
		return;
	}
	const auto& file = *imported.belief;
	// The 8 players of the file fill the start of each table
	std::ranges::copy(file.belief, belief.belief.begin());
	std::ranges::copy(file.recent, belief.recent.begin());
	std::ranges::copy(file.cap, belief.cap.begin());
	std::ranges::copy(file.pending, belief.pending.begin());
	std::ranges::copy(file.gainedSinceShown, belief.gainedSinceShown.begin());
	belief.desireLevel = file.desireLevel;
	// A kind of reaction that the town has never seen has a weariness of 1, as a kind that the town does not list
	impression.boredom.clear();
	for (size_t index = 0; index < file.boredom.size(); ++index)
	{
		if (file.boredom.at(index) != 1.0f)
		{
			impression.boredom.emplace(static_cast<Reaction>(index), file.boredom.at(index));
		}
	}
}

/// The desires of the town, as the file keeps them
void PutDesire(TownDesire& desire, const world_import::ImportedDesire& file)
{
	const auto sorts = [](const auto& entries) {
		std::array<DesireSort, k_TownDesireCount> sorted {};
		std::ranges::transform(entries, sorted.begin(), [](const world_import::ImportedDesireSort& entry) {
			return DesireSort {.boosts = entry.boosts, .value = entry.value, .index = entry.index};
		});
		return sorted;
	};
	desire.boostA = file.cheat;
	desire.boost = file.boost;
	desire.desire = file.desire;
	desire.population = file.population;
	desire.raw = file.raw;
	desire.sorted = sorts(file.sorted);
	desire.sortedRaw = sorts(file.sortedRaw);
	desire.doingNow = file.doing;
	desire.doingNowCount = file.doingCount;
	desire.doingNowAtStart = file.doingAtStart;
	desire.doingNowCountAtStart = file.doingCountAtStart;
	desire.turnsOverAlignmentLevel = file.turnsOverAlignment;
}

/// The town of the file: the town of the land with the same number, or a new town
entt::entity PutTown(ecs::Registry& registry, const world_import::ImportedTown& imported)
{
	const auto position = GroundPosition(imported.position);
	auto& towns = registry.Context().towns;
	auto found = towns.find(static_cast<int>(imported.id));
	const auto entity = found != towns.end() ? found->second
	                                         : ecs::archetypes::TownArchetype::Create(static_cast<int>(imported.id), position,
	                                                                                  imported.owner, imported.tribe);
	auto& town = registry.Get<Town>(entity);
	town.owner = imported.owner;
	town.uninhabitable = imported.uninhabitable;
	town.cannotHaveWorshipSite = imported.cannotBuildWorshipSite;
	town.emptyTownTimer = imported.emptyTownTimer;
	town.worshipShare = imported.worshipShare;
	PutBelief(registry, entity, imported);
	if (imported.desire.has_value())
	{
		PutDesire(registry.AssignOrReplace<TownDesire>(entity), *imported.desire);
	}
	if (imported.tally.has_value())
	{
		registry.AssignOrReplace<TownResourceTally>(entity, TownResourceTally {.foodCarried = imported.tally->foodCarried,
		                                                                       .woodCarried = imported.tally->woodCarried,
		                                                                       .woodAtSites = imported.tally->woodAtSites,
		                                                                       .woodUsed = imported.tally->woodUsed,
		                                                                       .foodUsed = imported.tally->foodUsed});
	}
	registry.AssignOrReplace<Tribe>(entity, imported.tribe);
	if (auto* transform = registry.TryGet<Transform>(entity))
	{
		transform->position = position;
	}
	return entity;
}

/// Each flag of a desire of a town flies at the height of the file. The flag starts at rest, as the game makes it again.
void PutDesireFlags(ecs::Registry& registry, const world_import::ImportedTowns& imported,
                    const std::unordered_map<uint32_t, entt::entity>& made)
{
	for (const auto& file : imported.desireFlags)
	{
		const auto town = EntityOf(made, file.town);
		const auto* flags = town != entt::null ? registry.TryGet<const TownDesireFlags>(town) : nullptr;
		const auto flag = flags != nullptr ? flags->flags.at(file.desire) : entt::null;
		if (flag == entt::null || !registry.Valid(flag))
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The town {} of the file has no flag for the desire {}", file.town, file.desire);
			continue;
		}
		auto& component = registry.Get<TownDesireFlag>(flag);
		component.level = file.level;
		component.speed = 0.0f;
	}
}

/// The villager keeps the walk of the file: its goal, its step, its speed, the way it faces and its move state
void PutWalk(ecs::Registry& registry, entt::entity entity, const world_import::ImportedVillager& villager, glm::ivec2 goal)
{
	const auto& walk = villager.walk;
	auto& wallHug = registry.Get<WallHug>(entity);
	wallHug.goalPlace = goal;
	wallHug.goalHeight = walk.goal.altitude;
	wallHug.step = {walk.stepX, walk.stepZ};
	wallHug.stepAltitude = walk.stepAltitude;
	wallHug.yAngle = villager.heading;
	wallHug.speed = world_import::WalkSpeedOf(walk.speed);
	wallHug.gameAngle = walk.angle;
	wallHug.turnsUntilStepRebuild = walk.turnsUntilStepRebuild;
	// The walk holds the villager at the map position of the file
	wallHug.position = {villager.position.x, villager.position.z};
	wallHug.placedAt = glm::vec2(registry.Get<Transform>(entity).position.x, registry.Get<Transform>(entity).position.z);
	PutMoveTag(registry, entity, villager.moveState, ecs::wall_hug::ToPoint(wallHug.position));
}

} // namespace

void openblack::ecs::systems::vanilla_import::PutMoveTag(ecs::Registry& registry, entt::entity entity, uint8_t moveState,
                                                         glm::vec2 at)
{
	switch (moveState)
	{
	case 0x01:
		registry.Assign<MoveStateArrivedTag>(entity, MoveStateClockwise::Undefined, at);
		break;
	case 0x04:
		registry.Assign<MoveStateFinalStepTag>(entity, MoveStateClockwise::Undefined, at);
		break;
	case 0x0B:
		registry.Assign<MoveStateStepThroughTag>(entity, MoveStateClockwise::Undefined, at);
		break;
	case 0x0C:
		registry.Assign<MoveStateLinearTag>(entity, MoveStateClockwise::Undefined, at);
		break;
	case 0x0D:
		registry.Assign<MoveStateLinearTag>(entity, MoveStateClockwise::Clockwise, at);
		break;
	case 0x0E:
		registry.Assign<MoveStateLinearTag>(entity, MoveStateClockwise::CounterClockwise, at);
		break;
	case 0x0F:
		registry.Assign<MoveStateOrbitTag>(entity, MoveStateClockwise::Clockwise, at);
		break;
	case 0x10:
		registry.Assign<MoveStateOrbitTag>(entity, MoveStateClockwise::CounterClockwise, at);
		break;
	case 0x11:
		registry.Assign<MoveStateExitCircleTag>(entity, MoveStateClockwise::CounterClockwise, at);
		break;
	case 0x12:
		registry.Assign<MoveStateExitCircleTag>(entity, MoveStateClockwise::Clockwise, at);
		break;
	default:
		break;
	}
}

glm::vec3 openblack::ecs::systems::vanilla_import::GroundPosition(const gamesave::MapCoords& position)
{
	const map_coords::MapCoords coords {position.x, position.z, position.altitude};
	if (Locator::terrainSystem::has_value())
	{
		return map_coords::ToWorld(Locator::terrainSystem::value(), coords);
	}
	return {map_coords::ToMetres(coords.x), coords.altitude, map_coords::ToMetres(coords.z)};
}

namespace
{
/// The villagers of the file that keep their states, by their numbers in the file
using KeptVillagers = std::unordered_map<uint32_t, const world_import::ImportedVillager*>;

/// The flag of a villager that is on its way to the dance of its worship site. Its first turn at worship clears it.
constexpr uint16_t k_OnTheWayToDanceFlag = 0x0010;

/// The dance of a worship site takes the values and the groups of the dance of the file. Its dancers are only the
/// villagers that keep their states, and the dancers on their way are only those of its dancers that have not had their
/// first turn at worship.
void PutSiteDance(ecs::Registry& registry, entt::entity dance, const world_import::ImportedWorshipSite& file,
                  const std::unordered_map<uint32_t, entt::entity>& made, const KeptVillagers& kept)
{
	if (!file.danceValues.has_value() || !registry.AllOf<Dance>(dance))
	{
		return;
	}
	auto& values = registry.Get<Dance>(dance);
	if (values.type != file.danceValues->type)
	{
		SPDLOG_LOGGER_WARN(ImportLog(), "The dance {} of the worship site {} is the dance {} of the table, and the site has {}",
		                   file.dance, file.number, static_cast<int>(file.danceValues->type), static_cast<int>(values.type));
	}
	world_import::PutDanceValues(values, *file.danceValues);
	if (values.file != nullptr && !world_import::SameKeyFrames(*values.file, file.danceValues->keyFrames))
	{
		SPDLOG_LOGGER_WARN(ImportLog(), "The key frames of the dance {} are not the key frames of its dance file", file.dance);
	}

	std::unordered_map<uint32_t, entt::entity> dancers;
	for (const auto& [number, villager] : kept)
	{
		if (const auto entity = EntityOf(made, number); villager->importedDancer && entity != entt::null)
		{
			dancers.emplace(number, entity);
		}
	}
	values.onTheirWay = 0;
	for (const auto& placed : world_import::PutDanceGroups(values, *file.danceValues, dancers))
	{
		registry.AssignOrReplace<Dancer>(placed.dancer, Dancer {.dance = dance, .group = placed.group});
	}
	for (const auto& [number, entity] : dancers)
	{
		if ((kept.at(number)->villagerFlags & k_OnTheWayToDanceFlag) != 0)
		{
			++values.onTheirWay;
			registry.AssignOrReplace<Worshipper>(entity, Worshipper {.atWorship = false, .onTheWay = true});
		}
	}
	if (file.danceValues->dancers != values.dancers || file.danceValues->onTheirWay != values.onTheirWay)
	{
		SPDLOG_LOGGER_WARN(
		    ImportLog(), "The dance {} has {} dancers and {} on their way in the file, and the import keeps {} and {}",
		    file.dance, file.danceValues->dancers, file.danceValues->onTheirWay, values.dancers, values.onTheirWay);
	}
}

/// Each spell icon of a worship site of the file is the icon of its seed that the site made for its towns. The icon takes
/// the charge and the store of the file, and the seeds out from it that the import made.
void PutSiteIcons(ecs::Registry& registry, entt::entity site, const world_import::ImportedWorshipSite& file,
                  std::unordered_map<uint32_t, entt::entity>& made)
{
	const auto* siteIcons = registry.TryGet<const SiteIcons>(site);
	for (const auto& values : file.iconValues)
	{
		entt::entity icon = entt::null;
		if (siteIcons != nullptr)
		{
			const auto found = std::ranges::find_if(siteIcons->icons, [&registry, &values](entt::entity candidate) {
				const auto* component = registry.TryGet<const WorshipIcon>(candidate);
				return component != nullptr && component->seed == values.seed;
			});
			icon = found != siteIcons->icons.end() ? *found : entt::null;
		}
		if (icon == entt::null)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The worship site {} has no icon of the seed {} of the icon {} of the file",
			                   file.number, static_cast<int>(values.seed), values.number);
			continue;
		}
		made.emplace(values.number, icon);
		auto& component = registry.Get<WorshipIcon>(icon);
		world_import::PutIconValues(component, values);
		if (values.charging && !values.charger.has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The icon {} of the file charges for no hand of a player", values.number);
		}
		component.seedsOut.clear();
		for (const auto number : values.seedsOut)
		{
			if (const auto seed = EntityOf(made, number); seed != entt::null)
			{
				component.seedsOut.push_back(seed);
			}
			else
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The seed {} out from the icon {} of the file is not made", number,
				                   values.number);
			}
		}
	}
}

/// A worship site of the file takes the values of the file: how much of it is built, its altar, the food in its pot,
/// its prayer power and its needs
void PutWorshipSiteValues(ecs::Registry& registry, WorshipSiteSystemInterface& sites, entt::entity site,
                          const world_import::ImportedWorshipSite& file, std::unordered_map<uint32_t, entt::entity>& made,
                          const KeptVillagers& kept)
{
	sites.SetBuilt(site, file.built);
	const auto dance = registry.Get<const WorshipSite>(site).dance;
	const auto foodPot = registry.Get<const WorshipSite>(site).foodPot;
	const auto altar = registry.Get<const WorshipSite>(site).altar;
	// The dance and the food pot of the site are the dance and the pot of the file
	if (file.dance != 0 && dance != entt::null)
	{
		made.emplace(file.dance, dance);
		PutSiteDance(registry, dance, file, made, kept);
	}
	if (file.foodPot != 0 && foodPot != entt::null)
	{
		made.emplace(file.foodPot, foodPot);
		if (file.food.has_value() && registry.AllOf<Pot>(foodPot))
		{
			registry.Get<Pot>(foodPot).amount = *file.food;
		}
	}
	// The altar shows when all of it is built, as when its builders finish it
	if (file.altar.has_value() && altar != entt::null)
	{
		made.emplace(file.altar->number, altar);
		sites.BuildAltarBy(altar, file.altar->built);
		ecs::world_objects::SetLife(altar, file.altar->life);
	}
	auto& chants = registry.Get<WorshipChants>(site);
	chants.battery = file.chants.battery;
	chants.sacrificed = file.chants.sacrificed;
	chants.available = file.chants.available;
	chants.used = file.chants.used;
	chants.requested = file.chants.requested;
	chants.chantsPerDancer = file.chants.chantsPerDancer;
	chants.strain = file.chants.strain;
	chants.infinite = file.chants.infinite;
	chants.freeMaintenance = file.chants.freeMaintenance;
	auto& worship = registry.Get<WorshipSite>(site);
	worship.foodOnTheWay = file.foodOnTheWay;
	if (file.needs.has_value())
	{
		std::ranges::copy(*file.needs, worship.needs.begin());
	}
}

/// The game clears the map before it reads the world of a file, so the worship sites of the land go. Then each worship
/// site of the file stands in its place round the temple of its player, in the order of the file, with its towns, its
/// worshippers and the values of the file.
void PutWorshipSites(ecs::Registry& registry, const world_import::ImportedTowns& imported,
                     std::unordered_map<uint32_t, entt::entity>& made)
{
	if (!Locator::worshipSiteSystem::has_value())
	{
		return;
	}
	auto& sites = Locator::worshipSiteSystem::value();
	std::vector<entt::entity> temples;
	registry.Each<const CitadelWorship>([&temples](entt::entity temple, const CitadelWorship&) { temples.push_back(temple); });
	for (const auto temple : temples)
	{
		sites.RemoveSites(temple);
	}
	// Only a villager that keeps the states of the file can be at worship or dance. A villager that decides again
	// cannot.
	KeptVillagers kept;
	for (const auto& villager : imported.villagers)
	{
		if (world_import::StartStates(villager) == villager.states)
		{
			kept.emplace(villager.number, &villager);
		}
	}
	for (const auto& file : imported.worshipSites)
	{
		const auto temple = EntityOf(made, file.citadel);
		const auto site = temple != entt::null ? sites.MakeLoaded(temple, file.tribe, file.place) : entt::null;
		if (site == entt::null)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The worship site {} of the file has no temple or no free place {}", file.number,
			                   file.place);
			continue;
		}
		made.emplace(file.number, site);
		PutWorshipSiteValues(registry, sites, site, file, made, kept);

		// The towns of the site in the order of the file. Each town keeps the site, and the site keeps an icon for each
		// miracle that the town shows, the oldest town first.
		std::vector<entt::entity> towns;
		for (const auto number : file.towns)
		{
			if (const auto town = EntityOf(made, number); town != entt::null && registry.AllOf<Town>(town))
			{
				towns.push_back(town);
				registry.Get<Town>(town).worshipSite = site;
			}
		}
		registry.Get<WorshipSite>(site).towns = towns;
		if (Locator::spellIconSystem::has_value())
		{
			for (const auto town : std::views::reverse(towns))
			{
				Locator::spellIconSystem::value().TownJoinedSite(site, town);
			}
		}
		PutSiteIcons(registry, site, file, made);
		// A site with footpaths links them at its gate. The footpaths of the file come later.
		if (file.footpathLink != 0 && !registry.AllOf<FootpathLink>(site))
		{
			if (const auto gate = sites.PlaceAt(site, WorshipSiteSystemInterface::SitePlace::Gate); gate.has_value())
			{
				const auto height =
				    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(*gate) : 0.0f;
				registry.Assign<FootpathLink>(site, glm::vec3(gate->x, height, gate->y), std::vector<Footpath::Id> {});
			}
		}

		// The villagers at worship, in the order of the file. Each town counts its own.
		std::vector<entt::entity> worshippers;
		for (const auto number : file.worshippers)
		{
			const auto villager = EntityOf(made, number);
			if (villager == entt::null || !kept.contains(number) || !registry.AllOf<Villager>(villager))
			{
				continue;
			}
			worshippers.push_back(villager);
			// A dancer on its way to the dance stays on its way until its first turn at worship
			const auto* dancer = registry.TryGet<const Worshipper>(villager);
			registry.AssignOrReplace<Worshipper>(
			    villager, Worshipper {.atWorship = true, .onTheWay = dancer != nullptr && dancer->onTheWay});
			if (const auto town = registry.Get<const Villager>(villager).town; town != entt::null && registry.AllOf<Town>(town))
			{
				registry.Get<Town>(town).worshippers.push_back(villager);
			}
		}
		if (worshippers.size() != file.worshipCount)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The worship site {} counts {} villagers at worship, and the import keeps {}",
			                   file.number, file.worshipCount, worshippers.size());
		}
		registry.Get<WorshipSite>(site).worshippers = std::move(worshippers);
		if (file.goHome != 0)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The worship site {} has {} villagers that ask to go home", file.number,
			                   file.goHome);
		}
	}
}

/// The temple of the player in the land, or none
entt::entity LandTempleOf(ecs::Registry& registry, PlayerNames player)
{
	entt::entity found = entt::null;
	registry.Each<const Temple>([&found, player](entt::entity entity, const Temple& temple) {
		if (found == entt::null && temple.owner == player)
		{
			found = entity;
		}
	});
	return found;
}

/// The game clears the land before it reads the file. So a temple of the land goes when its player has no temple in the
/// file. The leash posts of that player go with it, because they hang on the temple.
void RemoveLandTemples(ecs::Registry& registry, std::span<const ecs::vanilla_script_import::ImportedTemple> file)
{
	std::vector<std::pair<entt::entity, PlayerNames>> land;
	registry.Each<const Temple>(
	    [&land](entt::entity entity, const Temple& temple) { land.emplace_back(entity, temple.owner); });
	std::vector<PlayerNames> owners;
	std::ranges::transform(land, std::back_inserter(owners), &std::pair<entt::entity, PlayerNames>::second);
	const auto removed = ecs::vanilla_script_import::LandTemplesToRemove(owners, file);
	for (const auto& [temple, owner] : land)
	{
		if (std::ranges::find(removed, owner) == removed.end())
		{
			continue;
		}
		if (Locator::templeDestructionSystem::has_value())
		{
			Locator::templeDestructionSystem::value().Remove(temple);
		}
		std::vector<entt::entity> posts;
		registry.Each<const LeashPost>([&posts, owner](entt::entity entity, const LeashPost& post) {
			if (post.owner == owner)
			{
				posts.push_back(entity);
				posts.push_back(post.glow);
			}
		});
		for (const auto post : posts)
		{
			if (registry.Valid(post))
			{
				registry.Destroy(post);
			}
		}
		SPDLOG_LOGGER_INFO(ImportLog(),
		                   "The temple of the player {} of the land goes, because the file has no temple of that player",
		                   static_cast<int>(owner));
	}
}

/// Each temple of the file is the temple of its player in the land. When the land has only the plan of the temple, the
/// temple goes up on the plan: a whole temple with no site, no music and no save, or a temple that goes up with its site
/// and as much of it built as the file has. The temple and its heart in the file become the temple of the land.
void RaiseFileTemples(ecs::Registry& registry, const gamesave::VanillaWorld& world,
                      const std::vector<world_import::ImportedSite>& sites, std::unordered_map<uint32_t, entt::entity>& made)
{
	const auto files = ecs::vanilla_script_import::ReadTemples(world);
	RemoveLandTemples(registry, files);
	for (const auto& file : files)
	{
		auto temple = LandTempleOf(registry, file.player);
		if (temple == entt::null)
		{
			entt::entity plan = entt::null;
			registry.Each<const PlannedTemple>([&plan, &file](entt::entity entity, const PlannedTemple& planned) {
				if (plan == entt::null && planned.owner == file.player)
				{
					plan = entity;
				}
			});
			if (plan == entt::null)
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The land has no temple and no plan of a temple for the player {} of the file",
				                   static_cast<int>(file.player));
				continue;
			}
			if (file.Whole())
			{
				temple = ecs::construction::RaisePlannedTemple(plan);
				SPDLOG_LOGGER_INFO(ImportLog(), "The temple of the player {} goes up whole on its plan",
				                   static_cast<int>(file.player));
			}
			else
			{
				const auto site = std::ranges::find(sites, file.site, &world_import::ImportedSite::number);
				temple = ecs::construction::StartPlannedTemple(plan, site != sites.end() ? site->desire : 0.0f);
				SPDLOG_LOGGER_INFO(ImportLog(), "The temple of the player {} starts to go up on its plan",
				                   static_cast<int>(file.player));
			}
		}
		// A temple that goes up has as much of it built as the file has
		if (!file.Whole())
		{
			ecs::construction::SetBuilt(temple, file.built);
		}
		// The file keeps no look of the temple. The game makes the temple again, so it is small and neutral after the load
		// and grows back from there.
		if (auto* exterior = registry.TryGet<TempleExterior>(temple))
		{
			exterior->size = TempleExteriorMorph::k_NewLook.x;
			exterior->sizeTarget = TempleExteriorMorph::k_NewLook.x;
			exterior->alignment = TempleExteriorMorph::k_NewLook.y;
			exterior->alignmentTarget = TempleExteriorMorph::k_NewLook.y;
			exterior->morphed = TempleExteriorMorph::k_NewLook;
		}
		made.emplace(file.citadel, temple);
		made.emplace(file.heart, temple);
	}
	// The game blends the mesh of each temple of the file for the new look at once
	if (Locator::templeExteriorSystem::has_value())
	{
		Locator::templeExteriorSystem::value().FindAfterLoad();
	}
}

/// The piles of a storage pit take the amounts, the poison and the rise of the piles of the file. Each pile of the file
/// is the pile of the storage pit with the same row of the table of pots. Gives the number of piles of the file that the
/// storage pit does not have.
uint32_t PutPiles(ecs::Registry& registry, entt::entity pit, std::span<const world_import::ImportedPile> piles,
                  std::unordered_map<uint32_t, entt::entity>& made)
{
	const auto* storage = registry.TryGet<const StoragePit>(pit);
	uint32_t lost = 0;
	for (const auto& file : piles)
	{
		entt::entity entity = entt::null;
		if (storage != nullptr)
		{
			for (const auto own : storage->woodPiles)
			{
				if (registry.Valid(own) && registry.Get<const Pot>(own).type == file.row)
				{
					entity = own;
				}
			}
			if (registry.Valid(storage->foodPile) && registry.Get<const Pot>(storage->foodPile).type == file.row)
			{
				entity = storage->foodPile;
			}
		}
		// The wood pile of a workshop
		if (const auto* workshop = registry.TryGet<const Workshop>(pit);
		    workshop != nullptr && registry.Valid(workshop->woodPile) &&
		    registry.Get<const Pot>(workshop->woodPile).type == file.row)
		{
			entity = workshop->woodPile;
		}
		if (entity == entt::null)
		{
			++lost;
			continue;
		}
		PutPileValues(registry, entity, file, made);
	}
	return lost;
}

/// Each totem of the file is the totem that its town centre made. It takes the heading, the life and the share of the
/// file. A town centre gives its town no worship share when it makes its totem, but the load keeps the share of the
/// town in the file, so each town gets the share of the file again.
void PutTotems(ecs::Registry& registry, const world_import::ImportedTowns& imported,
               std::unordered_map<uint32_t, entt::entity>& made)
{
	for (const auto& town : imported.towns)
	{
		if (const auto entity = made.find(town.number); entity != made.end())
		{
			if (auto* component = registry.TryGet<Town>(entity->second))
			{
				component->worshipShare = town.worshipShare;
			}
		}
	}
	if (!Locator::villageTotemSystem::has_value())
	{
		return;
	}
	uint32_t put = 0;
	for (const auto& file : imported.totems)
	{
		const auto centre = made.find(file.townCentre);
		entt::entity totem = entt::null;
		if (centre != made.end())
		{
			registry.Each<const VillageTotem>([&totem, &centre](entt::entity each, const VillageTotem& component) {
				if (component.townCentre == centre->second)
				{
					totem = each;
				}
			});
		}
		if (totem == entt::null)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The totem {} of the file has no totem of a town centre, so it is not made",
			                   file.number);
			continue;
		}
		ecs::world_objects::SetLife(totem, file.life);
		Locator::villageTotemSystem::value().Restore(totem, file.heading, file.share);
		made.emplace(file.number, totem);
		++put;
	}
	SPDLOG_LOGGER_INFO(ImportLog(), "Put {} totems of the file on their town centres", put);
}

/// A workshop takes the turns until its scaffold is finished, the count of its scaffolds and the places of its yard
/// from the file. A workshop of the file with no wood pile loses the pile that it made, because the load gives it only
/// the pile of the file.
void PutWorkshop(ecs::Registry& registry, entt::entity entity, const world_import::ImportedWorkshop& file)
{
	auto* workshop = registry.TryGet<Workshop>(entity);
	if (workshop == nullptr)
	{
		return;
	}
	workshop->makingTurns = file.makingTurns;
	workshop->counted = file.counted;
	for (size_t place = 0; place < workshop->places.size(); ++place)
	{
		workshop->places.at(place) = static_cast<Workshop::Place>(file.places.at(place));
	}
	workshop->scaffolds.clear();
	if (file.woodPile == 0 && registry.Valid(workshop->woodPile))
	{
		const auto pile = std::exchange(workshop->woodPile, entt::null);
		ecs::world_objects::Remove(pile);
	}
}

/// The building that a scaffold offers, from the row of the plan of the file. Nothing for no plan.
std::optional<ScaffoldOffer> OfferOf(const std::optional<world_import::ImportedScaffoldOffer>& file)
{
	if (!file.has_value() || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& rows = Locator::infoConstants::value().abode;
	const auto index = static_cast<size_t>(file->row);
	if (index >= rows.size())
	{
		return std::nullopt;
	}
	const auto& info = rows.at(index);
	return ScaffoldOffer {
	    .info = file->row, .number = info.abodeNumber, .mesh = info.meshId, .yAngle = file->heading, .scale = file->scale};
}

/// Makes the scaffolds of the file with their values. Each workshop takes its scaffolds in the order of its list in the
/// file, and a scaffold on a site shows the phantom of the building of the site. The load gives each scaffold the turn
/// 1 as the turn that a hand put it down.
void PutScaffolds(ecs::Registry& registry, const world_import::ImportedTowns& imported,
                  std::unordered_map<uint32_t, entt::entity>& made)
{
	if (!Locator::workshopSystem::has_value())
	{
		return;
	}
	auto& workshops = Locator::workshopSystem::value();
	std::unordered_map<uint32_t, uint32_t> owners;
	for (const auto& abode : imported.abodes)
	{
		if (abode.workshop.has_value())
		{
			for (const auto number : abode.workshop->scaffolds)
			{
				owners.emplace(number, abode.number);
			}
		}
	}
	uint32_t put = 0;
	for (const auto& file : imported.scaffolds)
	{
		const auto owner = owners.find(file.number);
		const auto workshop = owner != owners.end() ? EntityOf(made, owner->second) : entt::null;
		const auto entity = workshops.CreateScaffold(GroundPosition(file.position), EntityOf(made, file.town), workshop,
		                                             file.heading, file.scale);
		if (entity == entt::null)
		{
			continue;
		}
		auto& data = registry.Get<Scaffold>(entity);
		data.place = file.flags.place;
		data.putDownTurn = world_import::k_ScaffoldPutDownTurnAfterLoad;
		data.scriptBuilding = file.scriptBuilding;
		data.destroysThingsInWay = file.flags.destroysThingsInWay;
		data.gentle = file.flags.gentle;
		data.handPlayer = file.handPlayer;
		data.phantom = ScaffoldPhantom {.shown = OfferOf(file.offer),
		                                .next = OfferOf(file.nextOffer),
		                                .changeMs = file.changeMs,
		                                .grows = file.flags.grows,
		                                .yAngle = file.phantomAngle,
		                                .scale = file.phantomScale,
		                                .looked = file.flags.looked,
		                                .noOfferTurns = file.flags.noOfferTurns,
		                                .foundsTown = file.flags.foundsTown,
		                                .fixedAngle = file.flags.fixedAngle};
		made.emplace(file.number, entity);
		++put;
		if (const auto site = EntityOf(made, file.site); site != entt::null)
		{
			workshops.PutLoadedOnSite(entity, site);
		}
	}
	for (const auto& abode : imported.abodes)
	{
		const auto entity = EntityOf(made, abode.number);
		auto* workshop = abode.workshop.has_value() && entity != entt::null ? registry.TryGet<Workshop>(entity) : nullptr;
		if (workshop == nullptr)
		{
			continue;
		}
		for (const auto number : abode.workshop->scaffolds)
		{
			if (const auto scaffold = EntityOf(made, number); scaffold != entt::null)
			{
				workshop->scaffolds.push_back(scaffold);
			}
		}
	}
	if (!imported.scaffolds.empty())
	{
		SPDLOG_LOGGER_INFO(ImportLog(), "Made {} of the {} scaffolds of the file", put, imported.scaffolds.size());
	}
}

/// Gives a villager whose states the import keeps the values of its top state and of its final state. The game's load
/// writes these values into the villager, and the states use them as they are.
void PutStateValues(ecs::Registry& registry, entt::entity entity, const world_import::ImportedVillager& villager,
                    const std::unordered_map<uint32_t, entt::entity>& made)
{
	const std::array<std::pair<uint8_t, const std::vector<world_import::ImportedStateValue>*>, 2> states = {
	    std::pair {villager.states[0], &villager.topValues}, std::pair {villager.states[1], &villager.finalValues}};
	for (const auto& [state, values] : states)
	{
		if (const auto script = world_import::ScriptValuesOf(state, *values); script.has_value())
		{
			// The game keeps the clip and the plays of a script clip in the same pair of whole numbers
			registry.AssignOrReplace<ScriptStateArguments>(
			    entity, ScriptStateArguments {
			                .place = {world_import::MetresOfMapUnits(script->x), world_import::MetresOfMapUnits(script->z)},
			                .number = script->number,
			                .first = script->first,
			                .second = script->second});
			registry.AssignOrReplace<ScriptAnimation>(
			    entity, ScriptAnimation {.clip = static_cast<AnimId>(script->first), .playsLeft = script->second});
		}
		if (const auto shepherd = world_import::ShepherdValuesOf(state, *values); shepherd.has_value())
		{
			registry.AssignOrReplace<ShepherdWork>(
			    entity,
			    ShepherdWork {.countdown = shepherd->countdown, .pending = static_cast<VillagerStates>(shepherd->pending)});
		}
		if (const auto breeder = world_import::BreederValuesOf(state, *values); breeder.has_value())
		{
			// The lover can come later in the file, so the import gives it after it made all the villagers
			registry.AssignOrReplace<BreederSpot>(entity, BreederSpot {.spot = {breeder->x, breeder->z}});
		}
		if (const auto reason = world_import::DeathReasonOf(state, *values); reason.has_value())
		{
			// The body lies for the turns that its state still counts. The people about it knew of the death as it fell.
			registry.AssignOrReplace<VillagerDeath>(entity, VillagerDeath {.turnsLeft = villager.turnsUntilStateChange,
			                                                               .skeleton = false,
			                                                               .reason = *reason,
			                                                               .killer = std::nullopt,
			                                                               .onBack = world_import::LiesOnBack(villager.status),
			                                                               .noticed = true});
		}
		if (const auto trade = world_import::TradeOf(state, villager.discipleType, *values); trade.has_value())
		{
			if (registry.AllOf<Disciple>(entity))
			{
				registry.AssignOrReplace<DiscipleTrade>(
				    entity, DiscipleTrade {.town = EntityOf(made, trade->town), .resource = trade->resource});
			}
		}
	}
}

/// Gives a villager the disciple work of the file: a disciple, or a villager that follows a disciple one time
void PutDisciple(ecs::Registry& registry, entt::entity entity, const world_import::ImportedVillager& villager)
{
	const auto disciple = world_import::DiscipleOf(villager.discipleType, villager.villagerFlags);
	if (!disciple.has_value())
	{
		if (villager.discipleType != 0)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The villager {} of the file has the disciple type {} with no disciple flag",
			                   villager.number, villager.discipleType);
		}
		return;
	}
	if (disciple->follower)
	{
		registry.AssignOrReplace<DiscipleFollower>(entity, DiscipleFollower {.type = disciple->type});
	}
	else if (disciple->type != VillagerDisciple::None)
	{
		registry.AssignOrReplace<Disciple>(entity, Disciple {.type = disciple->type});
	}
}
} // namespace

bool SaveGameSystem::ImportVanillaTowns(const gamesave::VanillaWorld& world, VanillaMade& made, VanillaWorks& works,
                                        VanillaCircles& circles, VanillaFootpathWalks& footpathWalks, VanillaDances& dances)
{
	const auto imported = world_import::ReadTowns(world);
	for (const auto& why : imported.skipped)
	{
		SPDLOG_LOGGER_WARN(ImportLog(), "The import does not take {}", why);
	}
	auto& registry = Locator::entitiesRegistry::value();

	// The ages and the timers of the villagers count from the turn of the file
	if (Locator::time::has_value())
	{
		Locator::time::value().ResumeAtTurn(imported.turn, 0);
	}
	_lastAutosaveTurn = imported.turn;
	_lastLoadTurn = imported.turn;

	RemoveLandTownsContents(registry);

	std::unordered_map<uint32_t, uint32_t> townIds;
	for (const auto& town : imported.towns)
	{
		made.emplace(town.number, PutTown(registry, town));
		townIds.emplace(town.number, town.id);
	}
	// Each town takes its place in the list of its player as the file keeps it. A town that no list of the file holds
	// keeps its place before the towns of the lists.
	for (const auto number : imported.townLists)
	{
		const auto town = made.find(number);
		if (town != made.end() && townIds.contains(number))
		{
			registry.Get<Town>(town->second).gained = registry.Context().nextTownGained++;
		}
	}
	// The towns take their places in the game's list of all the towns as the file keeps it. A town that the list of the
	// file does not hold comes after the towns of the list.
	std::vector<entt::entity> madeOrder;
	for (const auto number : imported.gameTownList)
	{
		if (const auto town = made.find(number); town != made.end() && townIds.contains(number))
		{
			madeOrder.push_back(town->second);
		}
	}
	ecs::player_towns::PutFirstInMadeOrder(registry, madeOrder);
	RaiseFileTemples(registry, world, imported.sites, made);

	for (const auto& abode : imported.abodes)
	{
		const auto townId = townIds.find(abode.town);
		if (townId == townIds.end())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The building {} of the file has no town of the file, so it is not made",
			                   abode.number);
			continue;
		}
		// A workshop keeps its wood in its pile, which takes the amount of the pile of the file below
		const bool workshop = abode.workshop.has_value();
		const auto entity = ecs::archetypes::AbodeArchetype::Create(townId->second, GroundPosition(abode.position), abode.row,
		                                                            abode.heading, abode.scale, workshop ? 0U : abode.food,
		                                                            workshop ? 0U : abode.wood, abode.built);
		if (entity == entt::null)
		{
			continue;
		}
		ecs::world_objects::SetLife(entity, abode.life);
		if (workshop)
		{
			PutWorkshop(registry, entity, *abode.workshop);
		}
		if (const auto lost = PutPiles(registry, entity, abode.piles, made); lost != 0)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The building {} has no pile for {} piles of the file", abode.number, lost);
		}
		// A wonder keeps the power of the file. The game reads the power and the tribal powers of the players from the
		// file and adds no power again, so the tribal powers below replace what the new wonder added.
		if (abode.wonderPower.has_value() && Locator::wonderSystem::has_value())
		{
			Locator::wonderSystem::value().SetPower(entity, *abode.wonderPower);
		}
		made.emplace(abode.number, entity);
	}
	PutDispensers(registry, imported, made);
	for (const auto& file : imported.towns)
	{
		if (const auto town = EntityOf(made, file.number); town != entt::null)
		{
			auto& data = registry.Get<Town>(town);
			world_import::PutCivicRef(file.creche, EntityOf(made, file.creche.number), data.creche, data.crecheGone);
			world_import::PutCivicRef(file.graveyard, EntityOf(made, file.graveyard.number), data.graveyard,
			                          data.graveyardGone);
		}
	}
	PutTotems(registry, imported, made);
	PutTribalPowers(registry, imported.tribalPowers);

	uint32_t present = 0;
	for (const auto& villager : imported.villagers)
	{
		const auto states = world_import::StartStates(villager);
		const auto entity =
		    ecs::archetypes::VillagerArchetype::CreateLoaded({.position = GroundPosition(villager.position),
		                                                      .heading = villager.heading,
		                                                      .scale = villager.scale,
		                                                      .type = villager.row,
		                                                      .nameRow = villager.nameRow,
		                                                      .life = villager.life,
		                                                      .birthTurn = villager.birthTurn,
		                                                      .food = villager.food,
		                                                      .lastCheckTurn = villager.lastCheckTurn,
		                                                      .made = villager.made,
		                                                      .foodSpeedUp = villager.foodSpeedUp,
		                                                      .foodHeld = villager.foodHeld,
		                                                      .woodHeld = villager.woodHeld,
		                                                      .pregnancy = villager.pregnancy,
		                                                      .states = states,
		                                                      .turnsUntilStateChange = villager.turnsUntilStateChange,
		                                                      .turnsSinceStateChange = villager.turnsSinceStateChange});
		made.emplace(villager.number, entity);
		PutDisciple(registry, entity, villager);
		if (states == villager.states)
		{
			PutStateValues(registry, entity, villager, made);
			PutWalk(registry, entity, villager, {villager.walk.goal.x, villager.walk.goal.z});
			if (villager.walk.circle.has_value())
			{
				circles.emplace_back(entity, *villager.walk.circle);
			}
			if (states[0] == static_cast<uint8_t>(VillagerStates::MoveOnPath))
			{
				footpathWalks.emplace_back(entity, villager.footpathWalk);
			}
			if (auto work = world_import::WorkOf(states[0], villager.topValues); work.has_value())
			{
				works.emplace_back(entity, *work);
			}
			else if (auto finalWork = world_import::WorkOf(states[1], villager.finalValues); finalWork.has_value())
			{
				works.emplace_back(entity, *finalWork);
			}
		}
		auto& person = registry.Get<Villager>(entity);
		person.town = EntityOf(made, villager.town);
		registry.TownMembersChanged();
		person.abode = EntityOf(made, villager.home);
		if (person.abode != entt::null && world_import::IsInsideHome(static_cast<VillagerStates>(states[0])))
		{
			registry.Assign<AtHome>(entity,
			                        AtHome {.beenToBed = states[0] == static_cast<uint8_t>(VillagerStates::SleepingAtHome)});
			++present;
		}
	}
	// The mothers and the lovers of breeders come after all the villagers, because they can come later in the file
	for (const auto& villager : imported.villagers)
	{
		const auto entity = EntityOf(made, villager.number);
		registry.Get<Villager>(entity).mother = EntityOf(made, villager.mother);
		if (world_import::StartStates(villager) != villager.states)
		{
			continue;
		}
		auto breeder = world_import::BreederValuesOf(villager.states[0], villager.topValues);
		if (!breeder.has_value())
		{
			breeder = world_import::BreederValuesOf(villager.states[1], villager.finalValues);
		}
		if (const auto lover = breeder.has_value() ? EntityOf(made, breeder->lover) : entt::null; lover != entt::null)
		{
			registry.AssignOrReplace<Lover>(entity, Lover {.partner = lover});
		}
	}

	// Each building takes its villagers in the order of the file, and the villagers that are in it
	uint32_t presentInFile = 0;
	for (const auto& abode : imported.abodes)
	{
		const auto entity = EntityOf(made, abode.number);
		if (entity == entt::null)
		{
			continue;
		}
		auto& building = registry.Get<Abode>(entity);
		building.inhabitants.clear();
		for (const auto number : abode.villagers)
		{
			if (const auto villager = EntityOf(made, number); villager != entt::null)
			{
				building.inhabitants.push_back(villager);
			}
		}
		building.presentAtHome = static_cast<uint32_t>(std::ranges::count_if(
		    building.inhabitants, [&registry](entt::entity villager) { return registry.AllOf<AtHome>(villager); }));
		presentInFile += abode.present;
	}
	if (present != presentInFile)
	{
		SPDLOG_LOGGER_WARN(ImportLog(), "{} villagers of the file are in their homes, but the buildings count {}", present,
		                   presentInFile);
	}
	// Each town takes its homeless villagers, the order of its buildings and the order of its workshops from the file
	for (const auto& town : imported.towns)
	{
		auto& component = registry.Get<Town>(EntityOf(made, town.number));
		for (const auto number : town.homeless)
		{
			if (const auto villager = EntityOf(made, number); villager != entt::null)
			{
				component.homelessVillagers.push_back(villager);
			}
		}
		std::vector<entt::entity> ordered;
		for (const auto number : town.abodes)
		{
			if (const auto abode = EntityOf(made, number);
			    abode != entt::null && std::ranges::find(component.abodes, abode) != component.abodes.end())
			{
				ordered.push_back(abode);
			}
		}
		// The buildings that the import does not make stay after them, in their order
		std::ranges::copy_if(component.abodes, std::back_inserter(ordered),
		                     [&ordered](entt::entity abode) { return std::ranges::find(ordered, abode) == ordered.end(); });
		component.abodes = std::move(ordered);
		// The town takes the order of its workshops from the file
		component.workshops.clear();
		for (const auto number : town.workshops)
		{
			if (const auto workshop = EntityOf(made, number);
			    workshop != entt::null && std::ranges::find(component.abodes, workshop) != component.abodes.end())
			{
				component.workshops.push_back(workshop);
			}
		}
	}
	PutWorshipSites(registry, imported, made);
	// The other dances come when the things that they are for are made. Only a villager that keeps the states of the
	// file can dance in them.
	dances.dances = imported.dances;
	dances.artefacts = imported.artefacts;
	for (const auto& villager : imported.villagers)
	{
		if (const auto entity = EntityOf(made, villager.number);
		    villager.importedDancer && entity != entt::null && world_import::StartStates(villager) == villager.states)
		{
			dances.dancers.emplace(villager.number, entity);
		}
	}
	PutDesireFlags(registry, imported, made);
	PutPlans(registry, imported, made);
	PutSites(registry, imported, made);
	PutScaffolds(registry, imported, made);
	registry.SetDirty();
	SPDLOG_LOGGER_INFO(ImportLog(),
	                   "Imported {} towns, {} buildings, {} plans, {} building sites and {} villagers of the game's file at "
	                   "turn {}",
	                   imported.towns.size(), imported.abodes.size(), imported.plans.size(), imported.sites.size(),
	                   imported.villagers.size(), imported.turn);
	return true;
}

void SaveGameSystem::ImportVanillaDances(const VanillaDances& dances, VanillaMade& made)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!Locator::danceSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	auto& system = Locator::danceSystem::value();
	const auto& table = Locator::infoConstants::value().dance;
	std::vector<entt::entity> ownerGone;
	for (const auto& file : dances.dances.made)
	{
		const auto row = static_cast<size_t>(file.type);
		auto danceFile = system.FileOf(file.type);
		if (danceFile == nullptr || row >= table.size())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The dance {} of the file has the row {} of the table, which has no dance file",
			                   file.number, row);
			continue;
		}
		const auto owner = EntityOf(made, file.owner);
		// The game reads no footpath for the dance here: its link comes with the footpaths of the file
		const auto dance = ecs::dances::Create(
		    registry, world_import::SetupOf(file, owner, table.at(row).startsAutomatically != 0), std::move(danceFile));
		made.emplace(file.number, dance);
		auto& values = registry.Get<Dance>(dance);
		world_import::PutDanceValues(values, file);
		if (values.file != nullptr && !world_import::SameKeyFrames(*values.file, file.keyFrames))
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The key frames of the dance {} are not the key frames of its dance file",
			                   file.number);
		}
		for (const auto& placed : world_import::PutDanceGroups(values, file, dances.dancers))
		{
			registry.AssignOrReplace<Dancer>(placed.dancer, Dancer {.dance = dance, .group = placed.group});
		}
		// Only the villagers on their way to the dance of a worship site count as on their way
		values.onTheirWay = 0;
		if (file.dancers != values.dancers || file.onTheirWay != values.onTheirWay)
		{
			SPDLOG_LOGGER_WARN(ImportLog(),
			                   "The dance {} has {} dancers and {} on their way in the file, and the import keeps {} and {}",
			                   file.number, file.dancers, file.onTheirWay, values.dancers, values.onTheirWay);
		}
		if (file.owner != 0 && owner == entt::null)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The thing {} that the dance {} is for is not made, so the dance stops", file.owner,
			                   file.number);
			ownerGone.push_back(dance);
		}
	}

	// Each creature of the file takes its dance and the villagers that it called to dance, the last called first
	if (_vanilla.has_value())
	{
		for (const auto& creature : _vanilla->creatures)
		{
			const auto entity = EntityOf(made, creature.number);
			const auto& file = creature.object.creature;
			if (entity == entt::null)
			{
				continue;
			}
			// A creature gets its record of a dance the first time that it needs one
			auto* record = registry.TryGet<CreatureDance>(entity);
			if (record == nullptr && (!file.dance.Empty() || !file.dancePartners.empty()))
			{
				record = &registry.Assign<CreatureDance>(entity);
			}
			if (record == nullptr)
			{
				continue;
			}
			const auto dance = EntityOf(made, static_cast<uint32_t>(file.dance.key));
			record->dance = dance != entt::null && registry.AllOf<Dance>(dance) ? dance : entt::null;
			record->dancers.clear();
			for (const auto& partner : file.dancePartners)
			{
				// Only a villager that keeps its state of the dance stays on the list
				if (const auto number = static_cast<uint32_t>(partner.key); dances.dancers.contains(number))
				{
					record->dancers.push_back(dances.dancers.at(number));
				}
			}
			if (!file.dance.Empty() && record->dance == entt::null)
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The dance {} of the creature {} is not made", file.dance.key, creature.number);
			}
		}
	}

	// Each artefact of a town of the file goes on its thing, with its dance. The game does not keep the worship site of
	// an artefact in the file, so the artefact is in no site after the load.
	size_t artefacts = 0;
	for (const auto& file : dances.artefacts)
	{
		const auto object = EntityOf(made, file.object);
		if (object == entt::null || !Locator::artefactSystem::has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The artefact {} of the file is for the thing {}, which the import does not make",
			                   file.number, file.object);
			continue;
		}
		const auto dance = EntityOf(made, file.dance);
		Locator::artefactSystem::value().Restore(
		    object, TownArtefact {.town = EntityOf(made, file.town),
		                          .inTown = file.inTown,
		                          .player = file.player,
		                          .value = file.value,
		                          .dance = dance != entt::null && registry.AllOf<Dance>(dance) ? dance : entt::null,
		                          .dancing = file.dancing,
		                          .danceStarted = file.danceStarted});
		++artefacts;
	}
	SPDLOG_LOGGER_INFO(ImportLog(), "Imported {} artefacts of towns of the game's file", artefacts);

	// A dance whose thing is gone stops at once, as the game stops it, and its dancers decide again
	for (const auto dance : ownerGone)
	{
		system.Destroy(dance);
	}
	// The game's load keeps the order of the list of dances of the file. The dances of the sites and the other dances
	// join the list again in that order, so the newest dance of the file is first in the list.
	const auto all = ecs::list_order::Walk<Dance>(registry);
	for (const auto dance : world_import::DancesToJoin(dances.dances.gameList, made, all))
	{
		ecs::list_order::Join(registry, dance);
	}
	SPDLOG_LOGGER_INFO(ImportLog(), "Imported {} dances of creatures and scripts of the game's file ({} stopped)",
	                   dances.dances.made.size() - ownerGone.size(), ownerGone.size());
}

void SaveGameSystem::ImportVanillaCircles(const VanillaCircles& circles, const VanillaMade& made)
{
	auto& registry = Locator::entitiesRegistry::value();
	uint32_t onThings = 0;
	uint32_t onLandscape = 0;
	uint32_t lost = 0;
	for (const auto& [walker, file] : circles)
	{
		std::optional<ecs::wall_hug::BlockingCircle> circle;
		entt::entity thing = entt::null;
		switch (world_import::KindOf(file))
		{
		case world_import::CircleKind::None:
			break;
		case world_import::CircleKind::Landscape:
			circle = world_import::LandscapeCircleOf(file.coords);
			++onLandscape;
			break;
		case world_import::CircleKind::Thing:
		{
			thing = EntityOf(made, file.object);
			if (thing == entt::null || !registry.Valid(thing))
			{
				// The walker goes on with no circle, as when the thing of its circle goes
				SPDLOG_LOGGER_WARN(ImportLog(), "The thing {} of the circle of a walk of the file is not made", file.object);
				++lost;
				break;
			}
			// After a load the game gives the walker the last circle of the thing, whichever circle the save gave
			const auto shape = ecs::thing_circles::CirclesOf(registry, thing);
			const auto index = world_import::CircleAfterLoad(shape.size());
			if (!index.has_value())
			{
				break;
			}
			circle = shape.at(*index);
			++onThings;
			SPDLOG_LOGGER_INFO(ImportLog(),
			                   "A walker takes the circle {} of {} of the thing {} (the save gave {}), {:.2f} m from its "
			                   "middle with a radius of {:.2f} m",
			                   *index, shape.size(), file.object, file.index,
			                   glm::distance(ecs::wall_hug::ToPoint(registry.Get<WallHug>(walker).position), circle->centre),
			                   circle->radius);
			break;
		}
		}
		if (!circle.has_value())
		{
			continue;
		}
		registry.AssignOrReplace<WallHugObjectReference>(walker, WallHugObjectReference {.stepsAway = file.turnsToObject,
		                                                                                 .entity = thing,
		                                                                                 .centre = circle->centre,
		                                                                                 .radius = circle->radius,
		                                                                                 .entryDistance = file.entryDistance});
	}
	SPDLOG_LOGGER_INFO(ImportLog(),
	                   "{} walkers of the file have circles: {} take circles of things, {} take circles of the landscape "
	                   "and {} have things that are not made",
	                   circles.size(), onThings, onLandscape, lost);
}

void SaveGameSystem::ImportVanillaPlayers(const gamesave::VanillaWorld& world)
{
	namespace player_import = ecs::vanilla_player_import;
	auto& registry = Locator::entitiesRegistry::value();
	const auto players = player_import::ReadPlayers(world);
	std::vector<std::pair<entt::entity, PlayerNames>> entities;
	registry.Each<const Player>(
	    [&entities](entt::entity entity, const Player& player) { entities.emplace_back(entity, player.name); });
	for (const auto& [entity, name] : entities)
	{
		const auto file = std::ranges::find(players, name, &player_import::ImportedPlayer::player);
		if (file == players.end() || !file->computer.has_value())
		{
			// The game deletes the computer god of the land, and the file gives the player no computer god
			if (registry.AllOf<ComputerPlayer>(entity))
			{
				SPDLOG_LOGGER_INFO(ImportLog(), "The computer god of the player {} of the land goes, because the file has none",
				                   static_cast<int>(name));
				registry.Remove<ComputerPlayer>(entity);
			}
			continue;
		}
		const auto& god = *file->computer;
		if (auto* attitudes = registry.TryGet<ComputerAttitudes>(entity); attitudes != nullptr)
		{
			player_import::PutAttitudes(*attitudes, god);
		}
		// A god that never played has no mind in openblack until a land script asks for it
		if (!registry.AllOf<ComputerPlayer>(entity) && player_import::IsUnusedGod(*file, god))
		{
			continue;
		}
		const float land =
		    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetAltitude(god.hand.x, god.hand.z) : 0.0f;
		registry.AssignOrReplace<ComputerPlayer>(entity, player_import::ComputerOf(*file, god, land));
		if (god.casts + god.seen + god.queue != 0)
		{
			SPDLOG_LOGGER_WARN(ImportLog(),
			                   "The computer god of the player {} has {} miracles, {} seen things and {} queued actions in the "
			                   "file, which the import does not take",
			                   static_cast<int>(name), god.casts, god.seen, god.queue);
		}
		SPDLOG_LOGGER_INFO(ImportLog(), "The player {} takes the computer god of the file (switched on {}, started {})",
		                   static_cast<int>(name), god.switchedOn, god.started);
	}
}

namespace
{

/// The reaction to a spell that a creature holds. The spell is as impressive as the table of its magic type says. It is
/// as strong as it is now, and the creature that cast it does not react to it.
std::optional<vanilla_reaction_import::Initiator> SpellInitiatorOf(const ecs::Registry& registry, entt::entity entity)
{
	const auto& spell = registry.Get<const Spell>(entity);
	if (!Locator::infoConstants::has_value() || !Locator::magicSystem::has_value())
	{
		return std::nullopt;
	}
	const auto& effect = magic::GetMagicEffectInfo(Locator::infoConstants::value(), spell.magicType);
	return vanilla_reaction_import::Initiator {
	    .entity = entity,
	    .position = GroundPosition({.x = spell.place.x, .z = spell.place.z, .altitude = spell.place.altitude}),
	    .impressiveValue = effect.impressiveValue,
	    .strength = Locator::magicSystem::value().SpellStrength(entity),
	    .magicType = spell.magicType,
	    .casterCreature = spell.caster.kind == SpellCaster::Kind::Creature ? spell.caster.entity : entt::null,
	    .balance = ReactionSystemInterface::Balance::Miracles,
	};
}

/// The kinds of reaction that a shield keeps: to the shield standing, to its strikes and to its fall
bool IsShieldReaction(uint32_t type)
{
	return type == static_cast<uint32_t>(Reaction::ReactToMagicShield) ||
	       type == static_cast<uint32_t>(Reaction::ReactToMagicShieldStruck) ||
	       type == static_cast<uint32_t>(Reaction::ReactToMagicShieldDestroyed);
}

/// The object of a shield spell, which a reaction of the file to the shield comes from. The shield system keeps the
/// reaction. None for a thing that is not a shield spell with an object.
entt::entity ShieldObjectOf(const ecs::Registry& registry, entt::entity entity, uint32_t type)
{
	if (!IsShieldReaction(type) || entity == entt::null || !registry.Valid(entity) || !Locator::magicShieldSystem::has_value())
	{
		return entt::null;
	}
	const auto* spell = registry.TryGet<const Spell>(entity);
	return spell != nullptr && spell->spellClass == magic::SpellClass::Shield
	           ? Locator::magicShieldSystem::value().ObjectOf(entity)
	           : entt::null;
}

/// A reaction of the file to a shield comes from the object of the shield, as impressive as the shield miracle makes it
std::optional<vanilla_reaction_import::Initiator> ShieldInitiatorOf(const ecs::Registry& registry, entt::entity object,
                                                                    uint32_t type)
{
	const auto& shield = registry.Get<const MagicShield>(object);
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto magicType = shield.kind == MagicShield::Kind::Physical ? MagicType::PhysicalShield : MagicType::Shield;
	const float multiplier = magic::shield::ImpressiveMultiplier(static_cast<Reaction>(type), false);
	return vanilla_reaction_import::Initiator {
	    .entity = object,
	    .position = registry.Get<const Transform>(object).position,
	    .impressiveValue = magic::GetMagicEffectInfo(Locator::infoConstants::value(), magicType).impressiveValue * multiplier,
	    .balance = ReactionSystemInterface::Balance::Miracles,
	};
}

/// The thing that the living react to, as the import made it. None when the import did not make it, or when another
/// system keeps the reaction of the thing: a fire or a shield. The import makes neither of these. The import makes each
/// spell of the file and the preaching of each missionary.
std::optional<vanilla_reaction_import::Initiator> InitiatorOf(const ecs::Registry& registry, entt::entity entity)
{
	if (entity == entt::null || !registry.Valid(entity) || registry.AnyOf<Fire, MagicShield>(entity))
	{
		return std::nullopt;
	}
	// The reactions system gets the value of a preaching from the row of its missionary at each turn
	if (registry.AllOf<MissionaryControl>(entity))
	{
		return vanilla_reaction_import::Initiator {.entity = entity,
		                                           .position = registry.Get<const Transform>(entity).position,
		                                           .balance = ReactionSystemInterface::Balance::Missionaries};
	}
	if (registry.AllOf<Spell>(entity))
	{
		return SpellInitiatorOf(registry, entity);
	}
	// A teleport stone is not impressive, as when the stone is made
	if (registry.AllOf<TeleportStone>(entity))
	{
		return vanilla_reaction_import::Initiator {.entity = entity,
		                                           .position = registry.Get<const Transform>(entity).position};
	}
	const auto* transform = registry.TryGet<const Transform>(entity);
	if (transform == nullptr)
	{
		return std::nullopt;
	}
	// A thing in the world is as impressive as the table row of its kind. A magic tree keeps the value of its miracle. The
	// reactions of a creature do not have its impressiveness yet, as when a creature makes a reaction.
	float impressiveValue = 0.0f;
	if (const auto* tree = registry.TryGet<const MagicTree>(entity))
	{
		impressiveValue = tree->impressiveValue;
	}
	else if (!registry.AllOf<Creature>(entity))
	{
		const auto* info = ecs::world_objects::InfoOf(entity);
		impressiveValue = info != nullptr ? info->impressiveValue : 0.0f;
	}
	return vanilla_reaction_import::Initiator {
	    .entity = entity, .position = transform->position, .impressiveValue = impressiveValue};
}

/// The things that a spell of the file made, which the spell keeps: the trees of a forest, the object of a shield, the
/// stones of a teleport
void ImportSpellThings(const gamesave::VanillaWorld& world, std::unordered_map<uint32_t, entt::entity>& made,
                       const world_import::ImportedHeldSpell& file, entt::entity spell)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& miracle = registry.Get<Spell>(spell);
	const auto entityOf = [&made](uint32_t number) { return EntityOf(made, number); };
	if (miracle.spellClass == magic::SpellClass::Forest && file.forest.has_value() && file.forest->forest != 0 &&
	    Locator::forestSystem::has_value())
	{
		const auto trees = Locator::forestSystem::value().RestoreForest(spell, miracle, EntityOf(made, file.forest->forest));
		SPDLOG_LOGGER_INFO(ImportLog(), "The forest spell {} takes its forest {} again with {} trees", file.number,
		                   file.forest->forest, trees);
	}
	// A teleport that closed down has no stones
	if (miracle.spellClass == magic::SpellClass::Teleport && !miracle.closedDown && Locator::teleportSystem::has_value())
	{
		for (const auto number : file.objects)
		{
			const auto* record = world.Record(number);
			const auto stone = record != nullptr ? world_import::ReadTeleportStone(world, *record) : std::nullopt;
			if (!stone.has_value())
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The object {} of the teleport spell {} is not a stone", number, file.number);
				continue;
			}
			// The stone has the player of its spell
			const auto entity =
			    Locator::teleportSystem::value().RestoreStone(GroundPosition(stone->position), miracle.caster.player, spell);
			if (entity != entt::null)
			{
				made.emplace(stone->number, entity);
			}
		}
	}
	if (miracle.spellClass == magic::SpellClass::Shield && Locator::magicShieldSystem::has_value())
	{
		auto& shields = Locator::magicShieldSystem::value();
		const auto data = world.GameData();
		const uint32_t turn = data.has_value() ? data->gameTurn : 0;
		for (const auto number : file.objects)
		{
			const auto* record = world.Record(number);
			const auto object = record != nullptr ? world_import::ReadShieldObject(world, *record) : std::nullopt;
			if (!object.has_value())
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The object {} of the shield spell {} is not a shield", number, file.number);
				continue;
			}
			MagicShieldSystemInterface::RestoredShield restored {.position = GroundPosition(object->position)};
			if (const auto& dome = object->dome)
			{
				restored.dome = magic::shield::SavedDome {
				    .turns = turn > dome->raisedTurn ? turn - dome->raisedTurn : 0,
				    .startScale = dome->startScale,
				    .finalScale = dome->finalScale,
				    .startSpin = dome->startSpin,
				    .endSpin = dome->endSpin,
				    .angle = dome->angle,
				    .bob = dome->bob,
				    .dying = dome->dying,
				    .dieTime = dome->dieTime,
				    .alpha = dome->alpha,
				    .height = object->position.altitude,
				    .solidScale = object->scale,
				    .pose = dome->pose,
				    .lastPose = dome->lastPose,
				};
				if (dome->effect != 0)
				{
					const auto effect = particle_import::ReadEffect(world, dome->effect, entityOf);
					if (effect.effect.has_value())
					{
						restored.effect = std::make_shared<particles::RestoredEffect>(effect.effect->state);
					}
					else
					{
						SPDLOG_LOGGER_WARN(ImportLog(), "The import does not take the effect of the dome {}: {}", number,
						                   effect.why);
					}
				}
			}
			const auto entity = shields.Restore(spell, miracle, restored);
			if (entity == entt::null)
			{
				continue;
			}
			made.emplace(object->number, entity);
			// The shield takes away the influence of the other players itself, so the rings of the file for it go
			if (file.shield.has_value())
			{
				for (const auto ring : file.shield->rings)
				{
					if (const auto found = made.find(ring); found != made.end())
					{
						if (registry.Valid(found->second))
						{
							registry.Destroy(found->second);
						}
						made.erase(found);
					}
				}
			}
		}
	}
}

/// The spell that the file keeps, as the magic system makes it again. The effect of the spell continues from its state
/// in the file. A spell that a creature casts from above gives its particles the second point of the file.
magic::ImportedCast CastOf(const gamesave::VanillaWorld& world, std::unordered_map<uint32_t, entt::entity>& made,
                           const world_import::ImportedHeldSpell& file, bool fromAbove)
{
	const auto entityOf = [&made](uint32_t number) { return EntityOf(made, number); };
	const auto point = [](const std::array<float, 3>& value) { return glm::vec3(value[0], value[1], value[2]); };
	magic::ImportedCast cast {
	    .type = file.magicType,
	    .place = {.x = file.position.x, .z = file.position.z, .altitude = file.position.altitude},
	    .chants = file.chants,
	    .initialChants = file.initialChants,
	    .closedDown = file.closedDown,
	    .duration = file.duration,
	    .age = file.age,
	    .magnitude = file.magnitude,
	    .strengthMultiplier = file.strengthMultiplier,
	    .upkeepMotes = file.upkeepMotes,
	    .eventMotes = file.eventMotes,
	    .movement = point(file.movement),
	    .processInfo = {.handPosition = point(fromAbove ? file.abovePoint : file.casterPoint),
	                    .cameraForward = point(file.cameraForward),
	                    .direction = point(file.handMovement),
	                    .power = file.power,
	                    .enabled = file.casting},
	    .humanCasting = file.humanCasting,
	    .firstDone = file.firstDone,
	    .lastRipple = file.lastRipple,
	    .target = file.target.has_value() ? EntityOf(made, *file.target) : entt::null,
	};
	// The spell keeps the map positions where it was cast, as the file keeps them
	const auto place = [](const gamesave::MapCoords& coords) {
		return map_coords::MapCoords {.x = coords.x, .z = coords.z, .altitude = coords.altitude};
	};
	cast.castPlace = file.castPlace.transform(place);
	cast.originalCastPlace = file.originalCastPlace.transform(place);
	if (file.forest.has_value())
	{
		cast.forest = magic::ImportedForestCast {.planted = file.forest->planted, .mostTrees = file.forest->mostTrees};
	}
	if (file.flock.has_value())
	{
		cast.flock = magic::ImportedFlock {
		    .flock = EntityOf(made, file.flock->flock),
		    .created = file.flock->created,
		    .emitted = file.flock->emitted,
		    .lastSpawn = {file.flock->lastSpawnX, file.flock->lastSpawnZ},
		    .lastSpawnHeight = file.flock->lastSpawnHeight,
		};
	}
	if (file.system != 0)
	{
		const auto effect = particle_import::ReadSpellEffect(world, file.system, file.number, entityOf);
		if (effect.effect.has_value())
		{
			cast.effect = std::make_shared<particles::RestoredEffect>(effect.effect->state);
		}
		else
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The import does not take the effect of the spell {}: {}", file.number, effect.why);
		}
	}
	return cast;
}

} // namespace

void SaveGameSystem::ImportVanillaHeldCasts(const gamesave::VanillaWorld& world, VanillaMade& made,
                                            const VanillaEffects& effects)
{
	if (!_vanilla.has_value() || !Locator::magicSystem::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& magicSystem = Locator::magicSystem::value();
	// The balls go first, so that the effects of the spells carry them again
	ImportVanillaFireBalls(world, made);
	for (const auto& creature : _vanilla->creatures)
	{
		const auto entity = EntityOf(made, creature.number);
		if (entity == entt::null)
		{
			continue;
		}
		// The beams from its hands of a cast from above, its left hand first
		std::array<uint32_t, 2> beams {};
		for (size_t hand = 0; hand < beams.size(); ++hand)
		{
			const auto number = gamesave::NumberOf(creature.object.creature.handParticles.at(hand).key);
			const auto found = number.has_value() ? effects.find(*number) : effects.end();
			beams.at(hand) = found != effects.end() ? found->second : 0;
		}
		const auto number = gamesave::NumberOf(creature.object.creature.spellVisuals[0].key);
		if (!number.has_value())
		{
			magicSystem.ImportCreatureCastBeams(entity, beams);
			continue;
		}
		const auto* record = world.Record(*number);
		const auto file = record != nullptr ? world_import::ReadHeldSpell(world, *record) : std::nullopt;
		if (!file.has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The creature {} of the file holds the object {}, which is not a spell",
			                   creature.number, *number);
			magicSystem.ImportCreatureCastBeams(entity, beams);
			continue;
		}
		if (file->creator != creature.number)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The creature {} of the file holds the spell {} of the object {}", creature.number,
			                   file->number, file->creator);
		}
		// The spell gives its particles the point of the creature's hands. A creature that casts from above casts from
		// the second point of the file.
		const bool fromAbove = Locator::infoConstants::has_value() &&
		                       magic::IsCreatureCastFromAbove(Locator::infoConstants::value(), file->magicType);
		const auto cast = CastOf(world, made, *file, fromAbove);
		const auto spell = magicSystem.ImportCreatureCast(entity, cast);
		magicSystem.ImportCreatureCastBeams(entity, beams);
		if (spell == entt::null)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The spell {} of magic type {} that the creature {} holds is not made",
			                   file->number, static_cast<int>(file->magicType), creature.number);
			continue;
		}
		made.emplace(file->number, spell);
		ImportSpellThings(world, made, *file, spell);
		SPDLOG_LOGGER_INFO(
		    ImportLog(), "The creature {} holds the spell {} of magic type {} again: time {} of {} seconds, size {}",
		    creature.number, file->number, static_cast<int>(file->magicType), file->age, file->duration, file->magnitude);
	}
	// The spells that no creature holds, such as the spells that the hand cast
	ImportVanillaOtherCasts(world, made);
	// Each creature spell that a creature of the file has, or waits for, takes its spell
	for (const auto& creature : _vanilla->creatures)
	{
		const auto entity = EntityOf(made, creature.number);
		auto* spells = entity != entt::null ? registry.TryGet<CreatureSpells>(entity) : nullptr;
		if (spells == nullptr)
		{
			continue;
		}
		const auto spellOf = [&made](const gamesave::ObjectRef& ref) {
			const auto number = gamesave::NumberOf(ref.key);
			return number.has_value() ? EntityOf(made, *number) : entt::null;
		};
		const auto& file = creature.object.creature;
		for (size_t i = 0; i < file.spells.size() && i < spells->spells.slots.size(); ++i)
		{
			if (const auto spell = spellOf(file.spells.at(i).miracle); spell != entt::null)
			{
				spells->spells.slots.at(i).miracle = spell;
			}
		}
		// The load of the creature keeps only the waiting spells of a known kind, in the order of the file
		size_t waiting = 0;
		for (const auto& queued : file.queued)
		{
			if (queued.spell >= creature_spells::k_SpellCount)
			{
				continue;
			}
			if (const auto spell = spellOf(queued.miracle); spell != entt::null && waiting < spells->spells.waiting.size())
			{
				spells->spells.waiting.at(waiting).miracle = spell;
			}
			++waiting;
		}
	}
}

void SaveGameSystem::ImportVanillaFireBalls(const gamesave::VanillaWorld& world, VanillaMade& made)
{
	if (!Locator::fireSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto& info = Locator::infoConstants::value();
	const auto data = world.GameData();
	const uint32_t turn = data.has_value() ? data->gameTurn : 0;
	// The file keeps the fireballs from the head of the game's list, the newest first
	std::vector<entt::entity> balls;
	std::vector<uint32_t> places;
	for (const auto* record : world.OfType(gamesave::VanillaType::MagicFireBall))
	{
		const auto ball = world_import::ReadFireBall(world, *record);
		if (!ball.has_value())
		{
			continue;
		}
		// The power-up of the spell gives the row of the ball. A ball with no spell uses the first row.
		const auto* spellRecord = ball->spell != 0 ? world.Record(ball->spell) : nullptr;
		const auto spell = spellRecord != nullptr ? world_import::ReadHeldSpell(world, *spellRecord) : std::nullopt;
		const auto row =
		    spell.has_value() ? magic::FireBallInfoRow(magic::GetPowerUpLevel(info, spell->magicType)) : size_t {0};
		const auto entity = registry.Create();
		const auto place = ecs::archetypes::TakeThingMadePlace();
		registry.Assign<Transform>(entity, GroundPosition(ball->position), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<MagicFireBall>(entity, MagicFireBall {
		                                           .strength = ball->strength,
		                                           .radius = ball->radius,
		                                           .infoRow = static_cast<uint8_t>(row),
		                                           .affectedByRain = ball->affectedByRain,
		                                           .player = ball->player.value_or(PlayerNames::NEUTRAL),
		                                           .hasPlayer = ball->player.has_value(),
		                                           .lastTurn = ball->lastTurn.value_or(turn),
		                                       });
		auto& fires = Locator::fireSystem::value();
		fires.SetTemperature(entity, ball->temperature, EntityOf(made, ball->source));
		auto* fire = registry.TryGet<Fire>(entity);
		if (fire == nullptr)
		{
			// A ball that is not hotter than the air gets no fire, and a ball with no fire does not stay
			SPDLOG_LOGGER_WARN(ImportLog(), "The fireball {} of the file has no fire, so the import does not make it",
			                   ball->number);
			registry.Destroy(entity);
			continue;
		}
		fire->state.previous = ball->previous;
		balls.push_back(entity);
		places.push_back(place);
		made.emplace(ball->number, entity);
		SPDLOG_LOGGER_INFO(ImportLog(), "The fireball {} of the spell {} burns again at the temperature {}", ball->number,
		                   ball->spell, ball->temperature);
	}
	// The newest fireball takes the last place in the order of the things made
	for (size_t i = 0; i < balls.size(); ++i)
	{
		registry.Get<MagicFireBall>(balls[i]).made = places[places.size() - 1 - i];
	}
}

void SaveGameSystem::ImportVanillaSeeds(const gamesave::VanillaWorld& world, VanillaMade& made)
{
	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto* record : world.OfType(gamesave::VanillaType::SpellSeed))
	{
		const auto file = world_import::ReadSpellSeed(world, *record);
		if (!file.has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The spell seed {} of the file has no seed of the table", record->number);
			continue;
		}
		if (!file->player.has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The spell seed {} of the file has no player, so it has the neutral player",
			                   file->number);
		}
		const auto entity = ecs::archetypes::SpellSeedArchetype::Create(GroundPosition(file->position), file->seedType,
		                                                                file->player.value_or(PlayerNames::NEUTRAL),
		                                                                file->powerUp, file->castMultiplier);
		if (entity == entt::null)
		{
			continue;
		}
		world_import::PutSeedValues(registry.Get<SpellSeed>(entity), *file);
		made.emplace(file->number, entity);
		SPDLOG_LOGGER_INFO(ImportLog(), "The spell seed {} of the file continues: seed {}, power-up {}, charge {}",
		                   file->number, static_cast<int>(file->seedType), file->powerUp, file->chantStore);
	}
}

void SaveGameSystem::ImportVanillaSeedLinks(const gamesave::VanillaWorld& world, const VanillaMade& made)
{
	if (!Locator::infoConstants::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto& info = Locator::infoConstants::value();
	const auto spellOf = [&registry, &made](uint32_t number) {
		const auto entity = EntityOf(made, number);
		return entity != entt::null && registry.Valid(entity) && registry.AllOf<Spell>(entity) ? entity : entt::null;
	};
	// Each seed takes the worship site of the icon that made it, and its spell
	for (const auto* record : world.OfType(gamesave::VanillaType::SpellSeed))
	{
		const auto file = world_import::ReadSpellSeed(world, *record);
		const auto entity = file.has_value() ? EntityOf(made, file->number) : entt::null;
		if (entity == entt::null)
		{
			continue;
		}
		auto& seed = registry.Get<SpellSeed>(entity);
		if (file->icon != 0)
		{
			const auto icon = EntityOf(made, file->icon);
			if (icon != entt::null && Locator::spellIconSystem::has_value())
			{
				seed.worshipSite = Locator::spellIconSystem::value().SiteOfIcon(icon);
			}
			if (seed.worshipSite == entt::null)
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The icon {} that made the spell seed {} has no worship site", file->icon,
				                   file->number);
			}
		}
		if (file->spell != 0)
		{
			seed.spell = spellOf(file->spell);
			if (seed.spell == entt::null)
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The spell {} of the spell seed {} is not made", file->spell, file->number);
			}
		}
	}
	// Each spell of a seed takes its seed again. A spell of a seed that the hand holds while the spell runs, such as food,
	// wood, water or the lightning, follows the hand.
	for (const auto& record : world.Records())
	{
		if (!world_import::IsSpellRecord(record))
		{
			continue;
		}
		const auto file = world_import::ReadHeldSpell(world, record);
		const auto entity = file.has_value() && file->seed != 0 ? spellOf(file->number) : entt::null;
		if (entity == entt::null)
		{
			continue;
		}
		const auto seedEntity = EntityOf(made, file->seed);
		const auto* seed = seedEntity != entt::null ? registry.TryGet<const SpellSeed>(seedEntity) : nullptr;
		if (seed == nullptr)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The spell seed {} of the spell {} is not made", file->seed, file->number);
			continue;
		}
		auto& spell = registry.Get<Spell>(entity);
		spell.seed = seedEntity;
		spell.castFromHand = magic::GetSpellSeedInfo(info, seed->seedType).castType == SpellCastType::SpellCastInHand;
	}
	// Each hand of the file takes its seed again
	std::vector<entt::entity> held;
	if (Locator::magicSystem::has_value())
	{
		auto& magicSystem = Locator::magicSystem::value();
		for (const auto& hand : world_import::ReadHandSeeds(world))
		{
			const auto seed = EntityOf(made, hand.seed);
			if (seed == entt::null || !magicSystem.ImportHeldSeed(hand.player, seed))
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The hand of player {} does not take the spell seed {} of the file",
				                   static_cast<int>(hand.player), hand.seed);
				continue;
			}
			held.push_back(seed);
		}
	}
	// A seed out of the hand with its spell stays with the spell. The table of the seed tells if the seed follows it.
	registry.Each<SpellSeed>([&held, &info](entt::entity entity, SpellSeed& seed) {
		if (seed.spell == entt::null || std::ranges::find(held, entity) != held.end())
		{
			return;
		}
		const auto& seedInfo = magic::GetSpellSeedInfo(info, seed.seedType);
		seed.followsSpell = magic::SeedAfterCastOf(seedInfo.isKeptInHand != 0, seedInfo.seedFollowsSpell != 0) ==
		                    magic::SeedAfterCast::FollowsSpell;
	});
}

void SaveGameSystem::ImportVanillaOtherCasts(const gamesave::VanillaWorld& world, VanillaMade& made)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& magicSystem = Locator::magicSystem::value();
	for (const auto& record : world.Records())
	{
		if (!world_import::IsSpellRecord(record) || made.contains(record.number))
		{
			continue;
		}
		const auto file = world_import::ReadHeldSpell(world, record);
		if (!file.has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The spell {} of the file has no magic type", record.number);
			continue;
		}
		if (!world_import::CanImportSpell(*file))
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The import does not make the spell {} of magic type {} of save type {}",
			                   file->number, static_cast<int>(file->magicType), file->saveType);
			continue;
		}
		// The object that cast the spell decides who pays for it
		using Kind = world_import::ImportedSpellCaster::Kind;
		const auto from = world_import::CasterOfSpell(world, *file);
		SpellCaster caster {.kind = SpellCaster::Kind::Player, .player = from.player};
		bool fromAbove = false;
		switch (from.kind)
		{
		case Kind::None:
			break;
		case Kind::Hand:
			// A seed that no icon made is the player's own, which the player tops up with nothing
			caster.withoutIcon = true;
			break;
		case Kind::Icon:
		{
			// The worship site of the icon tops up the spell while the site stands
			caster.madeBySpellIcon = true;
			caster.icon = EntityOf(made, from.creator);
			if (caster.icon != entt::null && Locator::spellIconSystem::has_value())
			{
				caster.worshipSite = Locator::spellIconSystem::value().SiteOfIcon(caster.icon);
			}
			if (caster.worshipSite == entt::null)
			{
				SPDLOG_LOGGER_WARN(ImportLog(), "The icon {} that cast the spell {} has no worship site", from.creator,
				                   file->number);
			}
			break;
		}
		case Kind::Creature:
		case Kind::Object:
		{
			caster.entity = EntityOf(made, from.creator);
			if (caster.entity == entt::null)
			{
				// The spell has no caster, so it closes down
				SPDLOG_LOGGER_WARN(ImportLog(), "The object {} that cast the spell {} is not made", from.creator, file->number);
				caster.kind = SpellCaster::Kind::None;
				break;
			}
			caster.kind = from.kind == Kind::Creature ? SpellCaster::Kind::Creature : SpellCaster::Kind::Object;
			if (registry.AllOf<Creature>(caster.entity))
			{
				caster.player = ecs::PlayerOfCreatureCast(registry, caster.entity);
			}
			fromAbove = from.kind == Kind::Creature && Locator::infoConstants::has_value() &&
			            magic::IsCreatureCastFromAbove(Locator::infoConstants::value(), file->magicType);
			break;
		}
		}
		auto cast = CastOf(world, made, *file, fromAbove);
		cast.fromHand = from.kind == Kind::Hand || from.kind == Kind::Icon;
		const auto spell = magicSystem.ImportCast(caster, cast);
		if (spell == entt::null)
		{
			SPDLOG_LOGGER_WARN(ImportLog(), "The spell {} of magic type {} of the object {} is not made", file->number,
			                   static_cast<int>(file->magicType), from.creator);
			continue;
		}
		made.emplace(file->number, spell);
		ImportSpellThings(world, made, *file, spell);
		SPDLOG_LOGGER_INFO(ImportLog(), "The spell {} of magic type {} of player {} continues: time {} of {} seconds, size {}",
		                   file->number, static_cast<int>(file->magicType), static_cast<int>(caster.player), file->age,
		                   file->duration, file->magnitude);
	}
	// The stones of each player take the order of the list of the player in the file
	if (Locator::teleportSystem::has_value())
	{
		for (const auto& list : world_import::ReadStoneLists(world))
		{
			std::vector<entt::entity> stones;
			for (const auto number : list.stones)
			{
				if (const auto stone = EntityOf(made, number); stone != entt::null)
				{
					stones.push_back(stone);
				}
			}
			Locator::teleportSystem::value().OrderStones(list.player, stones);
		}
	}
}

void SaveGameSystem::ImportVanillaMissionaries(const gamesave::VanillaWorld& world, VanillaMade& made)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The towns of the file replace the towns of the land, so the missionaries of the land stop
	std::vector<entt::entity> land;
	registry.Each<const MissionaryControl>([&land](entt::entity entity, const MissionaryControl&) { land.push_back(entity); });
	for (const auto control : land)
	{
		registry.Destroy(control);
	}
	// The player of a preaching is the player of its reaction, which the import of the reactions gives
	const auto missionaries = world_import::ReadMissionaries(world);
	for (const auto& file : missionaries)
	{
		const auto control = registry.Create();
		registry.Assign<Transform>(control, GroundPosition(file.position), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<MissionaryControl>(
		    control, MissionaryControl {.villager = EntityOf(made, file.villager), .town = EntityOf(made, file.town)});
		made.emplace(file.number, control);
	}
	SPDLOG_LOGGER_INFO(ImportLog(), "Imported {} missionaries of the game's file", missionaries.size());
}

void SaveGameSystem::ImportVanillaReactions(const gamesave::VanillaWorld& world, const VanillaMade& made)
{
	if (!Locator::reactionSystem::has_value())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto data = world.GameData();
	const uint32_t turn = data.has_value() ? data->gameTurn : 0;
	const auto living = [&](uint32_t number) {
		const auto entity = EntityOf(made, number);
		return entity != entt::null && registry.Valid(entity) ? entity : entt::null;
	};
	// Each living thing that the import made remembers the kinds of reaction that it took up. A living thing that
	// remembers nothing gets no record.
	for (const auto& record : world.Records())
	{
		const auto entity = living(record.number);
		auto entries = vanilla_reaction_import::ReadMemory(world, record);
		if (entity == entt::null || entries.empty())
		{
			continue;
		}
		if (registry.AllOf<Villager>(entity))
		{
			auto* memory = registry.TryGet<VillagerReactionMemory>(entity);
			if (memory == nullptr)
			{
				memory = &registry.Assign<VillagerReactionMemory>(entity);
			}
			memory->memory.SetRecords(entries);
		}
		else if (registry.AnyOf<Creature, Animal>(entity))
		{
			auto* state = registry.TryGet<LivingReaction>(entity);
			if (state == nullptr)
			{
				state = &registry.Assign<LivingReaction>(entity);
			}
			state->creatureMemory.SetRecords(entries);
		}
	}
	// Each reaction of the file comes from the thing that the import made for its target
	const auto files = vanilla_reaction_import::ReadReactions(world);
	std::vector<ReactionSystemInterface::Restored> restored;
	std::vector<const vanilla_reaction_import::ImportedReaction*> kept;
	// The reactions to a shield, which the shield system keeps: the place of each in the kept reactions, and its object
	std::vector<std::pair<size_t, entt::entity>> shieldReactions;
	for (const auto& file : files)
	{
		const auto shieldObject = ShieldObjectOf(registry, living(file.target), file.type);
		const auto initiator = shieldObject != entt::null ? ShieldInitiatorOf(registry, shieldObject, file.type)
		                                                  : InitiatorOf(registry, living(file.target));
		if (file.type >= vanilla_reaction_import::k_ReactionKinds || !initiator.has_value())
		{
			SPDLOG_LOGGER_WARN(ImportLog(),
			                   "The reaction {} of the file is of the kind {} for the thing {}, which the import does not "
			                   "make, so the reaction is not made",
			                   file.number, file.type, file.target);
			// Its dance stops at once, and its dancers decide again
			if (const auto dance = living(file.dance);
			    dance != entt::null && registry.AllOf<Dance>(dance) && Locator::danceSystem::has_value())
			{
				Locator::danceSystem::value().Destroy(dance);
			}
			continue;
		}
		ReactionSystemInterface::Restored reaction {.reaction = vanilla_reaction_import::ActiveOf(file, *initiator, turn)};
		// The villagers that take up a reaction to a shield keep to it through the shield system
		if (shieldObject != entt::null)
		{
			shieldReactions.emplace_back(kept.size(), shieldObject);
		}
		else
		{
			for (const auto number : file.takers)
			{
				if (const auto taker = living(number); taker != entt::null)
				{
					reaction.takers.push_back(taker);
				}
			}
		}
		restored.push_back(std::move(reaction));
		kept.push_back(&file);
	}
	auto& reactions = Locator::reactionSystem::value();
	const auto ids = reactions.Restore(restored, turn);
	// Each reaction to a shield goes to its shield, with the villagers that take it up
	for (const auto& [place, object] : shieldReactions)
	{
		if (place >= ids.size())
		{
			continue;
		}
		const auto& file = *kept[place];
		// Each villager that shelters under the shield looks at the point of the file
		std::vector<MagicShieldSystemInterface::RestoredTaker> takers;
		for (const auto number : file.takers)
		{
			if (const auto taker = living(number); taker != entt::null)
			{
				const auto* record = world.Record(number);
				takers.push_back(
				    {.villager = taker,
				     .lookAt = record != nullptr ? world_import::ShieldLookPointOf(world, *record) : std::nullopt});
			}
		}
		Locator::magicShieldSystem::value().RestoreReaction(object, ids[place], static_cast<Reaction>(file.type), file.reach,
		                                                    file.firstTaken.value_or(0), takers);
	}
	// Each reaction takes its dance, a spell takes its reaction and a teleport stone takes its reaction
	for (size_t i = 0; i < ids.size() && i < kept.size(); ++i)
	{
		const auto target = living(kept[i]->target);
		if (auto* stone = target != entt::null ? registry.TryGet<TeleportStone>(target) : nullptr)
		{
			stone->reaction = ids[i];
		}
		// A preaching takes its reaction and the player of its reaction
		if (auto* preaching = target != entt::null ? registry.TryGet<MissionaryControl>(target) : nullptr)
		{
			preaching->reaction = ids[i];
			preaching->player = kept[i]->player.value_or(PlayerNames::NEUTRAL);
		}
		if (std::ranges::any_of(shieldReactions, [i](const auto& entry) { return entry.first == i; }))
		{
			continue;
		}
		if (const auto spell = target; spell != entt::null && registry.AllOf<Spell>(spell))
		{
			registry.Get<Spell>(spell).reaction = ids[i];
		}
		if (const auto dance = living(kept[i]->dance); dance != entt::null && registry.AllOf<Dance>(dance))
		{
			reactions.SetDance(ids[i], dance);
		}
	}
	SPDLOG_LOGGER_INFO(ImportLog(), "Imported {} reactions of the game's file ({} not made) at turn {}", ids.size(),
	                   files.size() - ids.size(), turn);
}
