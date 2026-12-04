/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "TownDesireSystem.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <ranges>
#include <utility>
#include <vector>

#include <glm/gtx/euler_angles.hpp>

#include "3D/DayNightClock.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "Camera/Camera.h"
#include "Common/PortableRotations.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownAggression.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/StatisticsRules.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownCensus.h"
#include "ECS/TownDesire.h"
#include "ECS/TownDesireFlags.h"
#include "ECS/TownHomes.h"
#include "ECS/TownPlanning.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
namespace town_desire = openblack::ecs::town_desire;
namespace construction = openblack::ecs::construction;

namespace
{
constexpr size_t Index(TownDesireInfo desire)
{
	return static_cast<size_t>(static_cast<int>(desire));
}

bool Valid(TownDesireInfo desire)
{
	return static_cast<int>(desire) >= 0 && Index(desire) < town_desire::k_Count;
}

/// The info of a tribe's kind of abode, if it has one
const GAbodeInfo* FindAbodeInfo(Tribe tribe, AbodeNumber number)
{
	const auto& abodes = Locator::infoConstants::value().abode;
	const auto found = std::ranges::find_if(
	    abodes, [tribe, number](const GAbodeInfo& info) { return info.tribeType == tribe && info.abodeNumber == number; });
	return found != abodes.end() ? &*found : nullptr;
}

/// The info of the row that a villager uses, or none when the table has no such row
const GVillagerInfo* VillagerInfoOf(const Villager& villager)
{
	const auto& villagers = Locator::infoConstants::value().villager;
	const auto row = RowOf(villager, [&villagers](Tribe tribe, VillagerNumber number) {
		return GVillagerInfo::FindIn(villagers, tribe, number).value_or(VillagerInfo::None);
	});
	const auto index = static_cast<size_t>(row);
	return row != VillagerInfo::None && index < villagers.size() ? &villagers.at(index) : nullptr;
}

/// A town's people and buildings this turn, and what its desires read of them and the world
town_desire::DesireInputs GatherInputs(entt::entity townEntity, const Town& town, Tribe tribe)
{
	auto& registry = Locator::entitiesRegistry::value();
	town_desire::DesireInputs in;
	in.tribe = tribe;
	// The power that the Indian tribe gives the town's player, for its desire for children
	if (Locator::magicSystem::has_value())
	{
		in.tribalPower4 = Locator::magicSystem::value().GetTribalPower(town.owner, Tribe::INDIAN);
	}
	// The belief of the town in its own player, for its desire to build a wonder
	if (const auto* impression = registry.TryGet<const TownImpression>(townEntity); impression != nullptr)
	{
		in.belief = impression->belief.belief.at(static_cast<size_t>(town.owner));
	}
	auto& stats = in.stats;
	// The info of each kind of abode of the tribe, found in one walk of the table. Each kind keeps the first row that
	// matches, as a search of the table gives.
	std::array<const GAbodeInfo*, static_cast<size_t>(AbodeNumber::_COUNT)> tribeAbodes {};
	for (const auto& info : Locator::infoConstants::value().abode)
	{
		const auto number = static_cast<size_t>(info.abodeNumber);
		if (info.tribeType == tribe && number < tribeAbodes.size() && tribeAbodes.at(number) == nullptr)
		{
			tribeAbodes.at(number) = &info;
		}
	}
	const auto abodeInfoOf = [&tribeAbodes, tribe](AbodeNumber number) {
		const auto index = static_cast<size_t>(number);
		return index < tribeAbodes.size() ? tribeAbodes.at(index) : FindAbodeInfo(tribe, number);
	};

	// The town's people, abodes and miracle dispensers come from the census in the order of a walk of the world. The
	// last storage pit of that order gives the food and the wood in store.
	for (const auto entity : ecs::town_census::PeopleOf(registry, townEntity))
	{
		const auto& villager = registry.Get<const Villager>(entity);
		++(villager.sex == Villager::Sex::MALE ? stats.men : stats.women);
		if (villager.lifeStage == Villager::LifeStage::Child)
		{
			++stats.children;
		}
		else
		{
			++stats.adults;
		}
		if (const auto* disciple = registry.TryGet<const Disciple>(entity); disciple != nullptr)
		{
			++stats.disciples.at(static_cast<size_t>(disciple->type));
		}
		if (const auto* info = VillagerInfoOf(villager); info != nullptr)
		{
			stats.foodForDinner += static_cast<float>(info->foodReqiredForDinner);
		}
	}

	for (const auto entity : ecs::town_census::AbodesOf(registry, town.id))
	{
		const auto& abode = registry.Get<const Abode>(entity);
		const auto* info = abodeInfoOf(abode.type);
		// A building counts among the town's buildings and their places once it is built
		const auto* progress = registry.TryGet<const BuildProgress>(entity);
		if (progress == nullptr || progress->built >= 1.0f)
		{
			ecs::town_desire::CountBuiltBuilding(in, abode.type, info != nullptr ? info->abodeType : AbodeType {});
			if (info != nullptr && info->maxVillagersInAbode + info->maxChildrenInAbode != 0)
			{
				++stats.abodesWithPlaces;
				stats.adultPlaces += info->maxVillagersInAbode;
				stats.childPlaces += info->maxChildrenInAbode;
				stats.totalPlaces += info->maxVillagersInAbode + info->maxChildrenInAbode;
				const auto household = openblack::ecs::town_homes::HouseholdOf(registry, entity);
				stats.adultRoom += static_cast<int32_t>(info->maxVillagersInAbode) - static_cast<int32_t>(household.adults);
				stats.childRoom += static_cast<int32_t>(info->maxChildrenInAbode) - static_cast<int32_t>(household.children);
			}
		}
		if (abode.type == AbodeNumber::StoragePit)
		{
			in.storageFood = abode.foodAmount;
			in.storageWood = abode.woodAmount;
		}
		if (abode.type == AbodeNumber::Creche)
		{
			in.crecheFunctional = true;
		}
	}

	for (size_t i = 0; i < in.populationWhenNeeded.size(); ++i)
	{
		if (const auto* info = abodeInfoOf(static_cast<AbodeNumber>(i)); info != nullptr)
		{
			in.populationWhenNeeded.at(i) = info->populationWhenNeeded;
		}
	}
	// Its miracle dispensers count among its buildings
	for (const auto entity : ecs::town_census::DispensersOf(registry, townEntity))
	{
		const auto* info = ecs::world_objects::AbodeInfoOf(entity);
		// It is always built, thus it counts among the town's buildings, by its number, and among its civic buildings
		ecs::town_desire::CountBuiltBuilding(in, info != nullptr ? info->abodeNumber : AbodeNumber::SpellDispenser,
		                                     info != nullptr ? info->abodeType : AbodeType::SpellDispenser);
	}
	// Each of its buildings as worn as it is, by how much its kind wants mending, in the order of the town's own list
	// (the newest first), so that the sum of their wants rounds as in the game. Nobody lives in a miracle dispenser.
	in.abodes.reserve(town.abodes.size());
	for (const auto building : town.abodes)
	{
		if (!registry.Valid(building))
		{
			continue;
		}
		if (const auto* abode = registry.TryGet<const Abode>(building); abode != nullptr)
		{
			const auto* info = abodeInfoOf(abode->type);
			in.abodes.push_back({
			    .life = ecs::world_objects::LifeOf(building),
			    .livingQuarters = info != nullptr && (static_cast<uint32_t>(info->abodeType) &
			                                          static_cast<uint32_t>(AbodeType::LivingQuarters)) != 0,
			    .inhabitants = static_cast<uint32_t>(abode->inhabitants.size()),
			    .desireToBeRepaired = info != nullptr ? info->desireToBeRepaired : 0.0f,
			});
		}
		else if (registry.AllOf<SpellDispenser>(building))
		{
			const auto* info = ecs::world_objects::AbodeInfoOf(building);
			in.abodes.push_back({
			    .life = ecs::world_objects::LifeOf(building),
			    .livingQuarters = false,
			    .inhabitants = 0,
			    .desireToBeRepaired = info != nullptr ? info->desireToBeRepaired : 0.0f,
			});
		}
	}
	// Its plans, those of finished buildings that went wanting repair
	in.planRepairDesires.reserve(town.planned.size());
	for (const auto plan : town.planned)
	{
		if (registry.Valid(plan))
		{
			in.planRepairDesires.push_back(ecs::town_planning::PlanDesireToBeRepaired(plan));
		}
	}
	in.homeless = static_cast<uint32_t>(town.homelessVillagers.size());
	in.worshipping = static_cast<int32_t>(town.worshippers.size());
	in.onWayToWorship = static_cast<int32_t>(town.onWayToWorship.size());

	// Its building sites: how much each wants villagers, the builders at it and the most it takes
	const auto sites = construction::SitesOfTown(townEntity);
	in.siteDesires.reserve(sites.size());
	in.siteBuilders.reserve(sites.size());
	in.sitePlaces.reserve(sites.size());
	for (const auto building : sites)
	{
		in.siteDesires.push_back(construction::DesireForVillagers(townEntity, building));
		in.siteBuilders.push_back(static_cast<uint32_t>(construction::SiteOf(townEntity, building)->workerCount));
		in.sitePlaces.push_back(construction::MaxBuilders(building));
	}
	// What its people carry and the wood at its sites, as it has kept count
	if (const auto* tally = registry.TryGet<const TownResourceTally>(townEntity))
	{
		stats.foodCarried = tally->foodCarried;
		stats.woodCarried = tally->woodCarried;
		stats.woodAtSites = tally->woodAtSites;
	}

	// The game counts the sky from 2 at night to 0 by day
	if (Locator::skyClockSystem::has_value())
	{
		const auto& clock = Locator::skyClockSystem::value().GetClock();
		in.visualHour = clock.GetVisualTime();
		in.skyType = clock.NightSkyType(in.visualHour);
		in.dayFull = clock.GetVisualTimes()[3];
	}
	if (Locator::time::has_value())
	{
		in.turn = Locator::time::value().GetTurn();
	}
	// What it wants of protection and mercy is what it summed of the attacks on it last turn
	if (const auto* aggression = registry.TryGet<const TownAggression>(townEntity))
	{
		in.protection = aggression->record.protection;
		in.mercy = aggression->record.mercy;
	}
	return in;
}
} // namespace

void TownDesireSystem::ProcessTurn()
{
	std::vector<entt::entity> towns;
	Locator::entitiesRegistry::value().Each<const Town>([&towns](entt::entity town, const Town&) { towns.push_back(town); });
	for (const auto town : towns)
	{
		ProcessTown(town);
	}
}

void TownDesireSystem::ProcessTown(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity) || !registry.AllOf<Town, Tribe, TownDesire, TownStats>(entity))
	{
		return;
	}
	const auto& info = Locator::infoConstants::value();
	// The game takes a villager's load from its African farmer
	const auto& farmer = info.villager.at(10);
	const auto& town = registry.Get<const Town>(entity);
	auto& desire = registry.Get<TownDesire>(entity);
	const auto inputs = GatherInputs(entity, town, registry.Get<const Tribe>(entity));
	registry.Get<TownStats>(entity) = inputs.stats;
	const town_desire::DesireContext context {
	    .desire = desire,
	    .in = inputs,
	    .town = info.town,
	    .info = info.townDesire,
	    .farmerMaxFood = farmer.maxFoodCarried,
	    .farmerMaxWood = farmer.maxWoodCarried,
	};
	// The turn calculates the food desire first and then the wood desire. The food desire reads only the food and the
	// people of the town. The wood desire reads only the desires of the turn before. So the shortages before the turn
	// are the shortages that the turn measures. A high shortage can make the advisors warn of low food or low wood.
	const float foodShortage = town_desire::DesireForFood(context);
	const float woodShortage = town_desire::WoodShortage(context);
	if (Locator::guidanceSystem::has_value())
	{
		Locator::guidanceSystem::value().LowOnFood(entity, foodShortage);
		Locator::guidanceSystem::value().LowOnWood(entity, woodShortage);
	}
	// Every 50 turns the unhappiness of the villagers can make the advisors say so
	const auto unhappiness = town_desire::Process(desire, context);
	if (unhappiness.has_value() && Locator::guidanceSystem::has_value())
	{
		Locator::guidanceSystem::value().VillagersUnhappy(entity, *unhappiness);
	}
}

uint32_t TownDesireSystem::OfferVillager(entt::entity town, bool child, float trigger,
                                         const std::function<uint32_t(TownDesireInfo)>& satisfy)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (town == entt::null || !registry.Valid(town) || !registry.AllOf<TownDesire, TownStats>(town))
	{
		return 0;
	}
	const auto& desire = registry.Get<const TownDesire>(town);
	// The people of the town now, as the game counts each villager that joins or leaves the town
	const auto people = ecs::town_census::CountOf(registry, town).people;
	return town_desire::CheckVillagerNeeded(desire, Locator::infoConstants::value().townDesire, people, child, trigger,
	                                        [&satisfy](size_t d) { return satisfy(static_cast<TownDesireInfo>(d)); });
}

float TownDesireSystem::GetDesire(entt::entity town, TownDesireInfo desire) const
{
	const auto* townDesire = Locator::entitiesRegistry::value().TryGet<const TownDesire>(town);
	return townDesire != nullptr && Valid(desire) ? town_desire::GetDesire(*townDesire, Index(desire)) : 0.0f;
}

float TownDesireSystem::GetRawDesire(entt::entity town, TownDesireInfo desire) const
{
	const auto* townDesire = Locator::entitiesRegistry::value().TryGet<const TownDesire>(town);
	return townDesire != nullptr && Valid(desire) ? town_desire::GetRawDesire(*townDesire, Index(desire)) : 0.0f;
}

float TownDesireSystem::GetSignificanceToVillager(entt::entity town, TownDesireInfo desire) const
{
	const auto* townDesire = Locator::entitiesRegistry::value().TryGet<const TownDesire>(town);
	if (townDesire == nullptr || !Valid(desire) || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	const auto& info = Locator::infoConstants::value().townDesire.at(Index(desire));
	return town_desire::GetDesireSignificanceToVillager(*townDesire, info, Index(desire));
}

float TownDesireSystem::RecomputeDesire(entt::entity town, TownDesireInfo desire)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* townDesire = registry.TryGet<TownDesire>(town);
	const auto* data = registry.TryGet<const Town>(town);
	const auto* tribe = registry.TryGet<const Tribe>(town);
	if (townDesire == nullptr || data == nullptr || tribe == nullptr || !Valid(desire))
	{
		return 0.0f;
	}
	const auto& info = Locator::infoConstants::value();
	const auto& farmer = info.villager.at(10);
	const auto inputs = GatherInputs(town, *data, *tribe);
	const town_desire::DesireContext context {
	    .desire = *townDesire,
	    .in = inputs,
	    .town = info.town,
	    .info = info.townDesire,
	    .farmerMaxFood = farmer.maxFoodCarried,
	    .farmerMaxWood = farmer.maxWoodCarried,
	};
	// Each calculation of the food or wood desire measures the shortage. A high shortage can make the advisors warn of it.
	if (desire == TownDesireInfo::ForFood && Locator::guidanceSystem::has_value())
	{
		Locator::guidanceSystem::value().LowOnFood(town, town_desire::DesireForFood(context));
	}
	if (desire == TownDesireInfo::ForWood && Locator::guidanceSystem::has_value())
	{
		Locator::guidanceSystem::value().LowOnWood(town, town_desire::WoodShortage(context));
	}
	return town_desire::CallDesireFunction(*townDesire, context, Index(desire));
}

float TownDesireSystem::FoodShortage(entt::entity town) const
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* townDesire = registry.TryGet<const TownDesire>(town);
	const auto* data = registry.TryGet<const Town>(town);
	const auto* tribe = registry.TryGet<const Tribe>(town);
	if (townDesire == nullptr || data == nullptr || tribe == nullptr)
	{
		return 0.0f;
	}
	const auto& info = Locator::infoConstants::value();
	const auto& farmer = info.villager.at(10);
	const auto inputs = GatherInputs(town, *data, *tribe);
	return town_desire::DesireForFood({
	    .desire = *townDesire,
	    .in = inputs,
	    .town = info.town,
	    .info = info.townDesire,
	    .farmerMaxFood = farmer.maxFoodCarried,
	    .farmerMaxWood = farmer.maxWoodCarried,
	});
}

TownDesireSystemInterface::FoodNeed TownDesireSystem::FoodWantedAndHeld(entt::entity town) const
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* townDesire = registry.TryGet<const TownDesire>(town);
	const auto* data = registry.TryGet<const Town>(town);
	const auto* tribe = registry.TryGet<const Tribe>(town);
	if (townDesire == nullptr || data == nullptr || tribe == nullptr)
	{
		return {};
	}
	const auto& info = Locator::infoConstants::value();
	const auto& farmer = info.villager.at(10);
	const auto inputs = GatherInputs(town, *data, *tribe);
	const town_desire::DesireContext context {
	    .desire = *townDesire,
	    .in = inputs,
	    .town = info.town,
	    .info = info.townDesire,
	    .farmerMaxFood = farmer.maxFoodCarried,
	    .farmerMaxWood = farmer.maxWoodCarried,
	};
	return {.wanted = town_desire::FoodWanted(context), .held = town_desire::FoodHeld(inputs)};
}

TownDesireInfo TownDesireSystem::GetMostWanted(entt::entity town) const
{
	const auto* townDesire = Locator::entitiesRegistry::value().TryGet<const TownDesire>(town);
	return townDesire != nullptr ? static_cast<TownDesireInfo>(townDesire->sorted.at(0).index) : TownDesireInfo::None;
}

void TownDesireSystem::SetBoost(entt::entity town, TownDesireInfo desire, float boost, bool resort)
{
	auto* townDesire = Locator::entitiesRegistry::value().TryGet<TownDesire>(town);
	if (townDesire == nullptr || !Valid(desire))
	{
		return;
	}
	townDesire->boost.at(Index(desire)) = boost;
	if (resort)
	{
		town_desire::SortDesires(*townDesire);
	}
}

namespace
{

/// The height of the ground at a point, 0 while no land is loaded
float GroundAt(glm::vec2 point)
{
	return Locator::terrainSystem::has_value() && Locator::terrainSystem::value().IsLoaded()
	           ? Locator::terrainSystem::value().GetHeightAt(point)
	           : 0.0f;
}

/// Each new store of its town takes the flag to its own place for it, from the store's model, over the ground
void PlaceOnStore(TownDesireFlag& flag, entt::entity store)
{
	const auto& registry = Locator::entitiesRegistry::value();
	flag.store = store;
	const auto& transform = registry.Get<const Transform>(store);
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto meshId = registry.Get<const Mesh>(store).id;
	glm::vec3 local {0.0f};
	if (meshes.Contains(meshId))
	{
		if (const auto& points = meshes.Handle(meshId)->GetExtraMetrics(); flag.point < points.size())
		{
			local = glm::vec3(points.at(flag.point)[3]);
		}
	}
	flag.place = transform.position + (transform.rotation * (local * transform.scale));
	flag.overGround = flag.place.y - GroundAt({flag.place.x, flag.place.z});
}

/// The flag stands at its place in the map, upright and at its full size. Only the frames turn it to the camera and
/// change its height and size.
void StandAtPlace(ecs::Registry& registry, entt::entity entity, const TownDesireFlag& flag)
{
	auto& transform = registry.Get<Transform>(entity);
	transform.position = flag.place;
	transform.rotation = glm::mat3(1.0f);
	transform.scale = glm::vec3(1.0f);
}

} // namespace

void TownDesireSystem::MakeFlags(entt::entity town)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!Locator::infoConstants::has_value() || !registry.Valid(town) || registry.AllOf<TownDesireFlags>(town))
	{
		return;
	}
	const auto& info = Locator::infoConstants::value().townDesire;
	// A flag stands on the store of its town. Before the town has a store, the flag stands a short distance from the
	// town.
	const auto store = construction::StoragePitOf(town);
	const auto townPlace = ecs::thing_map_place::Of(registry, town);
	TownDesireFlags made;
	made.flags.fill(entt::null);
	for (size_t i = 0; i < info.size(); ++i)
	{
		const auto slot = info.at(i).worshipSiteSlot;
		const auto point = town_desire_flags::PointOf(slot);
		if (!point.has_value())
		{
			continue;
		}
		const auto flag = registry.Create();
		// Each flag takes its place in the order of the things made
		openblack::ecs::archetypes::TakeThingMadePlace();
		auto& component = registry.Assign<TownDesireFlag>(
		    flag, TownDesireFlag {.town = town, .desire = static_cast<TownDesireInfo>(i), .point = *point});
		registry.Assign<Mesh>(flag, resources::HashIdentifier(info.at(i).worshipSiteMesh), static_cast<int8_t>(0),
		                      static_cast<int8_t>(0));
		registry.Assign<Transform>(flag, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		std::optional<map_coords::MapCoords> placeWithoutStore;
		if (store.has_value() && Locator::resources::has_value())
		{
			PlaceOnStore(component, *store);
		}
		else
		{
			placeWithoutStore = town_desire_flags::PlaceWithoutStore(townPlace, static_cast<uint32_t>(slot));
			const glm::vec2 metres {map_coords::ToMetres(placeWithoutStore->x), map_coords::ToMetres(placeWithoutStore->z)};
			component.place = {metres.x, GroundAt(metres), metres.y};
			component.overGround = 0.0f;
		}
		StandAtPlace(registry, flag, component);
		if (placeWithoutStore.has_value())
		{
			ecs::thing_map_place::Keep(registry, flag, *placeWithoutStore);
		}
		component.madeAt = ecs::thing_map_place::Of(registry, flag);
		made.flags.at(i) = flag;
	}
	registry.Assign<TownDesireFlags>(town, made);
}

void TownDesireSystem::ProcessFlags()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> towns;
	registry.Each<const Town, const TownDesire>([&](entt::entity town, const Town&, const TownDesire&) {
		if (!registry.AllOf<TownDesireFlags>(town))
		{
			towns.push_back(town);
		}
	});
	for (const auto town : towns)
	{
		MakeFlags(town);
	}
	std::vector<entt::entity> orphans;
	std::vector<entt::entity> moved;
	registry.Each<TownDesireFlag>([&](entt::entity entity, TownDesireFlag& flag) {
		if (!registry.Valid(flag.town) || !registry.AllOf<Town>(flag.town))
		{
			orphans.push_back(entity);
			return;
		}
		// The flag keeps the raw desire that its town has after its turn. A change later in the game turn, as a boost
		// from a script, shows only after the next turn of the town.
		flag.turnDesire = GetRawDesire(flag.town, flag.desire);
		// A new store of the town takes the flag to its place on the store. The flag stays where it is after its store
		// is gone.
		const auto store = construction::StoragePitOf(flag.town);
		if (store.has_value() && *store != flag.store && Locator::resources::has_value())
		{
			PlaceOnStore(flag, *store);
			moved.push_back(entity);
		}
	});
	for (const auto entity : moved)
	{
		// The flag goes into the map cell of its new place, at the back of the things in the cell that do not move
		StandAtPlace(registry, entity, registry.Get<const TownDesireFlag>(entity));
		if (Locator::entitiesMap::has_value())
		{
			Locator::entitiesMap::value().Refile(entity);
		}
	}
	for (const auto orphan : orphans)
	{
		registry.Destroy(orphan);
	}
}

void TownDesireSystem::UpdateFlags(float seconds)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& info = Locator::infoConstants::value().townDesire;

	// A flag holds still while it is out of view, as the game moves it only as it draws it
	const auto* camera = Locator::camera::has_value() ? &Locator::camera::value() : nullptr;
	const auto viewProjection = camera != nullptr ? camera->GetViewProjectionMatrix() : glm::mat4(1.0f);
	const auto eye = camera != nullptr ? camera->GetOrigin() : glm::vec3(0.0f);
	// The main pit of each town, and whether it works, found one time for all the flags of the town. A store works while
	// built and not hurt down to the share at which it stops working.
	const auto pits = construction::MainStoragePits();
	std::vector<std::pair<uint32_t, bool>> workingPits;
	workingPits.reserve(pits.size());
	std::ranges::transform(pits, std::back_inserter(workingPits), [](const std::pair<uint32_t, entt::entity>& pit) {
		return std::pair(pit.first, villager_home::IsFunctional(pit.second));
	});

	registry.Each<TownDesireFlag>([&](TownDesireFlag& flag) {
		// The turn removes the flags of a town that has gone
		if (!registry.Valid(flag.town) || !registry.AllOf<Town>(flag.town))
		{
			return;
		}
		const auto id = registry.Get<const Town>(flag.town).id;
		const auto store = std::ranges::find(workingPits, id, &std::pair<uint32_t, bool>::first);
		const bool working = store != workingPits.end() && store->second;
		const float desire = flag.turnDesire;
		const float showsAfter = info.at(static_cast<size_t>(flag.desire)).showsAfterPercent;
		const bool shows = town_desire_flags::Shows(working, flag.level, showsAfter);
		if (shows && flag.shown && camera != nullptr &&
		    !town_desire_flags::InView(viewProjection * glm::vec4(flag.drawnPosition, 1.0f)))
		{
			return;
		}
		const auto next = town_desire_flags::Step({.position = flag.level, .speed = flag.speed}, shows, desire, seconds);
		flag.level = next.position;
		flag.speed = next.speed;
		flag.shown = shows;
		if (!shows)
		{
			return;
		}
		auto position = flag.place;
		const float ground =
		    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt({position.x, position.z}) : 0.0f;
		position.y = ground + flag.overGround + town_desire_flags::Rise(flag.level);
		flag.drawnPosition = position;
		flag.drawnRotation = glm::mat3(portable_math::EulerAngleY(-town_desire_flags::FacingAngle(position, eye)));
		flag.drawnScale = town_desire_flags::DrawnScale(flag.level, showsAfter);
	});
}

std::optional<TownDesireSystemInterface::FlagToolTip> TownDesireSystem::GetFlagToolTip(entt::entity flag) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* component = registry.Valid(flag) ? registry.TryGet<const TownDesireFlag>(flag) : nullptr;
	if (component == nullptr || !component->shown || !registry.Valid(component->town))
	{
		return std::nullopt;
	}
	const auto words = town_desire_flags::ToolTipWords(component->desire);
	if (!words.has_value())
	{
		return std::nullopt;
	}
	return FlagToolTip {.words = *words,
	                    .percent = town_desire_flags::NeedPercent(GetRawDesire(component->town, component->desire))};
}
