/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TownPlanning.h"

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <limits>
#include <optional>
#include <tuple>
#include <vector>

#include <LNDFile.h>
#include <glm/common.hpp>
#include <glm/gtx/vec_swizzle.hpp>

#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Common/PortableRotations.h"
#include "ECS/AbodeSurroundings.h"
#include "ECS/Archetypes/AbodeArchetype.h"
#include "ECS/BuildingConstruction.h"
#include "ECS/BuildingReplan.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/MapCellResident.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Map.h"
#include "ECS/MapCells.h"
#include "ECS/PlannedBuildingRules.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/FootballSystemInterface.h"
#include "ECS/Systems/Implementations/ObjectMeasures.h"
#include "ECS/Systems/Implementations/VillagerFootpath.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/WonderSystemInterface.h"
#include "ECS/TempleConstruction.h"
#include "ECS/TownCensus.h"
#include "ECS/TownStatsNow.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
namespace town_planning = openblack::ecs::town_planning;
namespace planned_building = openblack::ecs::planned_building;

namespace
{

Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

const GAbodeInfo& InfoOf(AbodeInfo info)
{
	return Locator::infoConstants::value().abode.at(static_cast<size_t>(info));
}

/// What a building going up counts as among its town's sites: an abode or a dispenser its kind, a temple or worship site
/// a citadel
AbodeType SiteTypeOf(entt::entity building)
{
	auto& registry = Entities();
	if (const auto* abode = registry.TryGet<const Abode>(building); abode != nullptr && abode->info != AbodeInfo::None)
	{
		return InfoOf(abode->info).abodeType;
	}
	// A miracle dispenser going up counts as its kind, as an abode does
	if (const auto* dispenser = registry.TryGet<const SpellDispenser>(building);
	    dispenser != nullptr && dispenser->building != AbodeInfo::None)
	{
		return InfoOf(dispenser->building).abodeType;
	}
	if (registry.AnyOf<Temple, WorshipSite>(building))
	{
		return AbodeType::Citadel;
	}
	return AbodeType::General;
}

planned_building::TownForPlans TownForPlans(entt::entity town)
{
	auto& registry = Entities();
	const auto& data = registry.Get<const Town>(town);
	planned_building::TownForPlans plans {
	    .neutral = data.owner == PlayerNames::NEUTRAL,
	    .football = Locator::footballSystem::has_value() && Locator::footballSystem::value().IsOn(),
	    .homeless = static_cast<uint32_t>(data.homelessVillagers.size()),
	    .holdsCreche = (data.creche != entt::null && registry.Valid(data.creche)) || data.crecheGone,
	    .holdsGraveyard = (data.graveyard != entt::null && registry.Valid(data.graveyard)) || data.graveyardGone,
	    .holdsStoragePit = data.storagePit != entt::null && registry.Valid(data.storagePit),
	};
	if (registry.AllOf<TownStats>(town))
	{
		// The people of the town, the room in its homes and its buildings now. The game changes them at each villager
		// that joins, leaves or moves home, and at each building that starts to work or goes.
		const auto stats = ecs::town_stats::Now(registry, town);
		plans.adultRoom = stats.adultRoom;
		const auto people = ecs::town_census::CountOf(registry, town);
		plans.adults = people.adults;
		plans.children = people.people - people.adults;
		plans.built = stats.abodesByNumber;
	}
	if (Locator::townDesireSystem::has_value())
	{
		plans.wonderDesire = Locator::townDesireSystem::value().GetDesire(town, TownDesireInfo::ToBuildWonder);
	}
	plans.wonderTrigger = Locator::infoConstants::value()
	                          .townDesire.at(static_cast<size_t>(TownDesireInfo::ToBuildWonder))
	                          .desireTriggersVillagerAction;
	return plans;
}

/// How the town's want reads one of its plans; none for what isn't a plan
std::optional<planned_building::PlannedKind> KindOf(entt::entity plan, const std::vector<AbodeType>& siteTypes)
{
	auto& registry = Entities();
	planned_building::PlannedKind kind;
	if (const auto* abode = registry.TryGet<const PlannedAbode>(plan))
	{
		const auto& info = InfoOf(abode->info);
		kind = {.type = info.abodeType,
		        .number = info.abodeNumber,
		        .desireToBeBuilt = info.desireToBeBuilt,
		        .maxAdults = info.maxVillagersInAbode};
	}
	else if (registry.AllOf<PlannedTemple>(plan))
	{
		kind = {.type = AbodeType::Citadel, .desireToBeBuilt = Locator::infoConstants::value().citadelHeart.desireToBeBuilt};
	}
	else
	{
		return std::nullopt;
	}
	kind.sitesOfSameType = static_cast<uint32_t>(std::ranges::count(siteTypes, kind.type));
	return kind;
}

/// The plan of a type the town wants built most, none if it wants none. Plans that have gone are dropped from its list.
std::optional<entt::entity> BestPlan(entt::entity town, AbodeType wanted)
{
	auto& registry = Entities();
	auto& planned = registry.Get<Town>(town).planned;
	std::erase_if(planned, [&registry](entt::entity plan) {
		return !registry.Valid(plan) || !registry.AnyOf<PlannedAbode, PlannedTemple>(plan);
	});
	std::vector<AbodeType> siteTypes;
	for (const auto building : construction::SitesOfTown(town))
	{
		siteTypes.push_back(SiteTypeOf(building));
	}
	const auto plans = TownForPlans(town);
	std::vector<planned_building::PlannedCandidate> candidates;
	candidates.reserve(planned.size());
	for (const auto plan : planned)
	{
		const auto kind = KindOf(plan, siteTypes);
		candidates.push_back({.type = kind->type, .desire = planned_building::DesireToBeBuilt(*kind, plans)});
	}
	const auto best = planned_building::BestPlanned(candidates, wanted);
	return best.has_value() ? std::optional(planned[*best]) : std::nullopt;
}

/// A map position's cell as the game keeps it: the whole map units, truncated, over the units in a cell
uint32_t CellOfMetres(float metres)
{
	const auto whole = static_cast<int32_t>(metres * 65536.0f / gutils::k_MetresPerCell);
	return static_cast<uint32_t>(whole) >> 16;
}

/// Every town in the game's order: the players' towns, player by player in the order each gained them, then the
/// neutral ones
std::vector<entt::entity> TownsInOrder()
{
	auto& registry = Entities();
	std::vector<std::tuple<std::tuple<bool, uint8_t, uint32_t, uint32_t>, entt::entity>> order;
	registry.Each<const Town>([&](entt::entity entity, const Town& data) {
		order.emplace_back(
		    std::tuple(data.owner == PlayerNames::NEUTRAL, static_cast<uint8_t>(data.owner), data.gained, data.id), entity);
	});
	std::ranges::stable_sort(order, {}, [](const auto& each) { return std::get<0>(each); });
	std::vector<entt::entity> towns;
	towns.reserve(order.size());
	for (const auto& [rank, entity] : order)
	{
		towns.push_back(entity);
	}
	return towns;
}

/// Every other town, in the game's order, with the box its buildings and fields cover
std::vector<planned_building::OtherTown> OtherTowns(entt::entity town)
{
	auto& registry = Entities();
	std::vector<planned_building::OtherTown> others;
	for (const auto entity : TownsInOrder())
	{
		if (entity == town)
		{
			continue;
		}
		const auto& data = registry.Get<const Town>(entity);
		const auto* at = registry.TryGet<const Transform>(entity);
		if (at == nullptr)
		{
			continue;
		}
		planned_building::OtherTown other {.cell = glm::ivec2(CellOfMetres(at->position.x), CellOfMetres(at->position.z))};
		// The cells of the ground that it keeps as covered: the box about its buildings and fields
		other.areaMin = glm::ivec2(map_coords::CellOf(data.area.min.x), map_coords::CellOf(data.area.min.y));
		other.areaMax = glm::ivec2(map_coords::CellOf(data.area.max.x), map_coords::CellOf(data.area.max.y));
		others.push_back(other);
	}
	return others;
}

/// Whether the land at a place is dry: a cell of the land without water
/// The land cell at a place, none off the map or where the land has no cell
const lnd::LNDCell* LandCellAt(glm::vec3 position)
{
	if (!Locator::terrainSystem::has_value())
	{
		return nullptr;
	}
	const auto cell = glm::floor(glm::xz(position) / gutils::k_MetresPerCell);
	if (cell.x < 0.0f || cell.y < 0.0f || cell.x >= static_cast<float>(map_coords::k_MapCells) ||
	    cell.y >= static_cast<float>(map_coords::k_MapCells))
	{
		return nullptr;
	}
	return Locator::terrainSystem::value().FindCell(glm::u16vec2(cell));
}

/// Whether the game can build a new building at a place: for each cell of the outline in turn, the land must take the
/// building (`landTakes` of the cell), and no building in the cell may stop it (see StopsNewBuilding). An outline with no
/// cell passes. The test stops at the first cell or building that fails. The things that it does not examine change
/// nothing, because the examination only reads them.
template <typename LandTakes>
bool ClearOfBuildings(const map_cells::Outline& outline, glm::vec3 place, const LandTakes& landTakes, float reach,
                      entt::entity ignored = entt::null)
{
	auto& registry = Entities();
	const auto& map = Locator::entitiesMap::value();
	for (const auto covered : map_cells::CellsCovered(outline))
	{
		// The first look at a cell files the things made since the last look, also when the land does not take the building
		const auto things = map.GetFixedInGridCell(MapInterface::CellId(covered));
		if (!landTakes(covered))
		{
			return false;
		}
		for (const auto thing : things)
		{
			const auto* resident = registry.TryGet<const MapCellResident>(thing);
			const auto* placed = registry.TryGet<const Transform>(thing);
			if (resident == nullptr || placed == nullptr || thing == ignored)
			{
				continue;
			}
			// Only buildings and the other fixed things of a building kind stop a new building
			if (!town_planning::SolidToNewBuilding(registry, thing))
			{
				continue;
			}
			const planned_building::BuildingNearby building {.distance = gutils::GetDistanceInMetres(place, placed->position),
			                                                 .radius = systems::object_measures::TwoDRadius(registry, thing)};
			if (planned_building::StopsNewBuilding(building, reach))
			{
				return false;
			}
		}
	}
	return true;
}

bool DryLandAt(glm::vec3 position)
{
	if (!Locator::terrainSystem::has_value())
	{
		return false;
	}
	const auto cell = glm::floor(glm::xz(position) / gutils::k_MetresPerCell);
	if (cell.x < 0.0f || cell.y < 0.0f || cell.x >= static_cast<float>(map_coords::k_MapCells) ||
	    cell.y >= static_cast<float>(map_coords::k_MapCells))
	{
		return false;
	}
	const auto* land = Locator::terrainSystem::value().FindCell(glm::u16vec2(cell));
	return land != nullptr && land->properties.hasWater == 0;
}

/// Whether a new building of a town may go up at a place, turned and at a scale. Near enough another town, it may go up
/// at once. Elsewhere it needs dry land and no building in its way. A building of no town always needs these.
bool FitsAsTownBuilding(entt::entity town, MeshId mesh, glm::vec3 place, const glm::mat3& rotation, float scale)
{
	const glm::ivec2 cell(CellOfMetres(place.x), CellOfMetres(place.z));
	if (town != entt::null && planned_building::WithinNearestOtherTown(cell, OtherTowns(town)))
	{
		return true;
	}
	if (!Locator::resources::has_value() || !Locator::entitiesMap::has_value())
	{
		return true;
	}
	const auto meshId = resources::HashIdentifier(mesh);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId))
	{
		return true;
	}
	const auto box = meshes.Handle(meshId)->GetBoundingBox();
	const auto halfSize = box.Size() * 0.5f;
	const float reach = std::max(halfSize.x, halfSize.z) * scale;
	const auto outline = map_cells::OutlineOfBox(place, rotation, scale, box.Center(), halfSize);
	const bool dry = DryLandAt(place);
	return ClearOfBuildings(
	    outline, place, [dry](glm::ivec2 /*cell*/) { return dry; }, reach);
}

/// Whether a new house may go up where a plan has it
bool TakesNewHouse(entt::entity town, entt::entity plan)
{
	auto& registry = Entities();
	const auto& transform = registry.Get<const Transform>(plan);
	return FitsAsTownBuilding(town, InfoOf(registry.Get<const PlannedAbode>(plan).info).meshId, transform.position,
	                          transform.rotation, transform.scale.x);
}

/// A building of a town goes up at a place, turned, scaled and with a part of it built. A miracle dispenser goes up as a
/// dispenser that holds no miracle and is off, and puts up the things round itself as any building does. Any other
/// building goes up as an abode. The building, none when it did not go up.
entt::entity MakeBuilding(uint32_t townId, AbodeInfo info, glm::vec3 position, float yAngle, float scale, float built)
{
	if (!building_replan::MadeAsDispenser(InfoOf(info).abodeType))
	{
		return archetypes::AbodeArchetype::Create(townId, position, info, yAngle, scale, 0, 0, built);
	}
	if (!Locator::magicSystem::has_value())
	{
		return entt::null;
	}
	const auto& towns = Entities().Context().towns;
	const auto town = towns.find(townId);
	const auto dispenser = Locator::magicSystem::value().CreateTownDispenser(
	    position, info, yAngle, scale, town != towns.end() ? town->second : entt::null, built);
	if (dispenser != entt::null)
	{
		abode_surroundings::Create(dispenser);
	}
	return dispenser;
}

/// A planned building goes up where it was planned, with nothing of it built and a site for its builders wanting them
/// by a desire. The town's people gather elsewhere if it stands on their gathering place. The building, if it went up.
entt::entity Start(entt::entity town, entt::entity plan, float siteDesire)
{
	auto& registry = Entities();
	if (registry.AllOf<PlannedTemple>(plan))
	{
		return construction::StartPlannedTemple(plan, siteDesire);
	}
	const auto planned = registry.Get<const PlannedAbode>(plan);
	const auto transform = registry.Get<const Transform>(plan);
	std::erase(registry.Get<Town>(town).planned, plan);
	const auto* kept = registry.TryGet<const PlannedDispenser>(plan);
	const auto miracle = kept != nullptr ? std::make_optional(*kept) : std::nullopt;
	const auto building =
	    MakeBuilding(planned.townId, planned.info, transform.position, planned.yAngle, transform.scale.x, 0.0f);
	// In Creature Isle, a new dispenser gets the miracle of the dispenser that went. When that dispenser was on, the new
	// one makes its globe at once, also with nothing built.
	if (building != entt::null && miracle.has_value() && Locator::magicSystem::has_value())
	{
		auto& magic = Locator::magicSystem::value();
		magic.SetDispenserMagic(building, miracle->magicType, miracle->period);
		magic.SetDispenserActive(building, miracle->active);
	}
	// The footpaths laid to the plan lead to the building that goes up in its place
	if (building != entt::null)
	{
		villager_footpath::HandOverFootpaths(plan, building);
	}
	registry.Destroy(plan);
	if (building == entt::null)
	{
		return entt::null;
	}
	// A finished building put up again from its plan counts as put up for mending until it is whole
	if (building_replan::PutUpForMending(planned.wasBuilt, miracle.has_value()))
	{
		if (auto* abode = registry.TryGet<Abode>(building))
		{
			abode->putUpForMending = true;
		}
		else if (auto* dispenser = registry.TryGet<SpellDispenser>(building))
		{
			dispenser->putUpForMending = true;
		}
	}
	if (Locator::townSystem::has_value())
	{
		Locator::townSystem::value().BuildingCreated(town, glm::xz(transform.position),
		                                             systems::object_measures::TwoDRadius(registry, building));
	}
	construction::OpenSite(building, siteDesire);
	return building;
}

/// The unfinished building that a town started from the plan of a building that went goes, when the building comes
/// back to its place. Its town does not plan it again.
void RemoveStartedPlan(entt::entity building)
{
	auto& registry = Entities();
	const auto gone = building_replan::Of(registry, building);
	if (!gone.has_value())
	{
		return;
	}
	const auto town = registry.Context().towns.at(gone->townId);
	for (const auto site : construction::SitesOfTown(town))
	{
		if (site == building || !registry.AllOf<BuildProgress>(site))
		{
			continue;
		}
		const auto started = building_replan::Of(registry, site);
		if (!started.has_value() || !building_replan::TakesPlaceOf(*gone, started->townId, started->info, started->position))
		{
			continue;
		}
		if (auto* abode = registry.TryGet<Abode>(site))
		{
			abode->notPlannedAgain = true;
		}
		else
		{
			registry.Get<SpellDispenser>(site).notPlannedAgain = true;
		}
		// The footpaths that the plan gave to the unfinished building go back to the building that came back
		villager_footpath::HandOverFootpaths(site, building);
		world_objects::Remove(site);
		return;
	}
}

/// The reach across the ground of a plan's model: its larger half width, scaled
float PlanReach(entt::entity plan)
{
	auto& registry = Entities();
	if (registry.AllOf<PlannedTemple>(plan))
	{
		return construction::PlannedTempleReach(plan);
	}
	const auto meshId = resources::HashIdentifier(InfoOf(registry.Get<const PlannedAbode>(plan).info).meshId);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId))
	{
		return 0.0f;
	}
	const auto half = meshes.Handle(meshId)->GetBoundingBox().Size() * 0.5f;
	return building_construction::ModelReach({half.x, half.z}, registry.Get<const Transform>(plan).scale.x);
}

} // namespace

bool town_planning::AskThisTurn(entt::entity town)
{
	auto& data = Entities().Get<Town>(town);
	const auto turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
	if (data.askedToBuildTurn == turn)
	{
		return false;
	}
	data.askedToBuildTurn = turn;
	return true;
}

bool town_planning::StartBestHouse(entt::entity town)
{
	const auto plan = BestPlan(town, AbodeType::LivingQuarters);
	return plan.has_value() && Entities().AllOf<PlannedAbode>(*plan) && TakesNewHouse(town, *plan) &&
	       Start(town, *plan, 0.0f) != entt::null;
}

bool town_planning::StartBestCivicBuilding(entt::entity town)
{
	const auto plan = BestPlan(town, AbodeType::Civic);
	return plan.has_value() && Start(town, *plan, 0.0f) != entt::null;
}

std::vector<entt::entity> town_planning::StartPlannedAt(glm::vec3 place, float scriptDesire)
{
	auto& registry = Entities();
	const auto towns = TownsInOrder();
	std::vector<std::vector<building_construction::PlannedCandidate>> candidates;
	std::vector<std::vector<entt::entity>> plans;
	candidates.reserve(towns.size());
	plans.reserve(towns.size());
	for (const auto town : towns)
	{
		auto& list = plans.emplace_back();
		auto& near = candidates.emplace_back();
		for (const auto plan : registry.Get<const Town>(town).planned)
		{
			if (!registry.Valid(plan) || !registry.AnyOf<PlannedAbode, PlannedTemple>(plan))
			{
				continue;
			}
			const auto& at = registry.Get<const Transform>(plan).position;
			list.push_back(plan);
			near.push_back({.position = {at.x, at.z}, .reach = PlanReach(plan)});
		}
	}
	const auto chosen = planned_building::StartedByScript(candidates, {place.x, place.z});
	std::vector<entt::entity> started;
	for (size_t i = 0; i < towns.size(); ++i)
	{
		if (!chosen[i].has_value())
		{
			continue;
		}
		const auto building = Start(towns[i], plans[i][*chosen[i]], building_construction::SiteDesire(scriptDesire));
		if (building != entt::null)
		{
			started.push_back(building);
		}
	}
	return started;
}

float town_planning::PlanDesireToBeRepaired(entt::entity plan)
{
	const auto* planned = Entities().TryGet<const PlannedAbode>(plan);
	if (planned == nullptr || !planned->wasBuilt || planned->info == AbodeInfo::None)
	{
		return 0.0f;
	}
	return InfoOf(planned->info).desireToBeRepaired;
}

void town_planning::MendBest(entt::entity town, MendLists& lists)
{
	auto& registry = Entities();
	if (!registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return;
	}
	const auto& data = registry.Get<const Town>(town);
	auto& [plans, planDesires, buildings, candidates] = lists;
	plans.clear();
	planDesires.clear();
	buildings.clear();
	candidates.clear();
	for (const auto plan : data.planned)
	{
		if (registry.Valid(plan) && registry.AnyOf<PlannedAbode, PlannedTemple>(plan))
		{
			plans.push_back(plan);
			planDesires.push_back(PlanDesireToBeRepaired(plan));
		}
	}
	for (const auto building : data.abodes)
	{
		// The town's buildings include its miracle dispensers
		const auto* abode = registry.TryGet<const Abode>(building);
		const auto* dispenser = registry.TryGet<const SpellDispenser>(building);
		if (abode == nullptr && dispenser == nullptr)
		{
			continue;
		}
		const bool putUp = abode != nullptr ? abode->putUpForMending : dispenser->putUpForMending;
		buildings.push_back(building);
		candidates.push_back({
		    .skipped = putUp || construction::BroughtWoodSite(building) != nullptr,
		    .desireToBeRepaired = construction::DesireToBeRepaired(building),
		});
	}
	const auto chosen = planned_building::ChooseToMend(planDesires, candidates);
	if (!chosen.has_value())
	{
		return;
	}
	if (chosen->kind == planned_building::MendChoice::Kind::Building)
	{
		const auto building = buildings[chosen->index];
		if (auto* abode = registry.TryGet<Abode>(building))
		{
			abode->putUpForMending = true;
		}
		else
		{
			registry.Get<SpellDispenser>(building).putUpForMending = true;
		}
		construction::OpenSite(building, 0.0f);
		return;
	}
	Start(town, plans[chosen->index], 0.0f);
}

void town_planning::PlanAgain(entt::entity building)
{
	auto& registry = Entities();
	const auto replan = building_replan::Of(registry, building);
	if (!replan.has_value())
	{
		return;
	}
	// On the land where it stood, as the land's script places a plan
	auto position = replan->position;
	if (Locator::terrainSystem::has_value() && Locator::terrainSystem::value().IsLoaded())
	{
		position.y = Locator::terrainSystem::value().GetHeightAt(glm::xz(position));
	}
	const auto plan =
	    archetypes::AbodeArchetype::CreatePlan(replan->townId, position, replan->info, replan->yAngle, replan->scale);
	if (plan == entt::null)
	{
		return;
	}
	registry.Get<PlannedAbode>(plan).wasBuilt = replan->wasBuilt;
	const auto edition = Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
	if (replan->dispenser.has_value() && building_replan::PlanKeepsMiracle(edition))
	{
		registry.Assign<PlannedDispenser>(plan, *replan->dispenser);
	}
	// The plan keeps the footpaths of the building, and gives them to the building that goes up in its place
	villager_footpath::HandOverFootpaths(building, plan);
}

void town_planning::TakeBackPlan(entt::entity building)
{
	auto& registry = Entities();
	const auto plan = building_replan::PlanLeftAt(registry, building);
	if (plan == entt::null)
	{
		RemoveStartedPlan(building);
		return;
	}
	const auto townId = registry.Get<const PlannedAbode>(plan).townId;
	std::erase(registry.Get<Town>(registry.Context().towns.at(townId)).planned, plan);
	villager_footpath::HandOverFootpaths(plan, building);
	registry.Destroy(plan);
}

std::vector<scaffold_offer::Candidate> town_planning::ScaffoldCandidates(entt::entity town, Tribe tribe, uint32_t value,
                                                                         std::optional<AbodeNumber> only, glm::vec3 place,
                                                                         Tribe wonderTribe)
{
	auto& registry = Entities();
	std::vector<scaffold_offer::Candidate> candidates;
	if (!registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return candidates;
	}
	std::vector<AbodeType> siteTypes;
	for (const auto building : construction::SitesOfTown(town))
	{
		siteTypes.push_back(SiteTypeOf(building));
	}
	const auto plans = TownForPlans(town);
	const auto& rows = Locator::infoConstants::value().abode;
	for (int32_t index = 0; index < static_cast<int32_t>(AbodeNumber::_COUNT); ++index)
	{
		const auto number = static_cast<AbodeNumber>(index);
		if (only.has_value() && *only != number)
		{
			continue;
		}
		// The wonder is of the wonder tribe. Its size comes from the power of a wonder of the town at the place.
		auto rowTribe = tribe;
		float scale = 1.0f;
		if (number == AbodeNumber::Wonder)
		{
			rowTribe = wonderTribe;
			if (Locator::wonderSystem::has_value())
			{
				scale = Locator::wonderSystem::value().ScaleAt(town, place);
			}
		}
		const auto found = GAbodeInfo::FindFirst(rows, rowTribe, number);
		if (!found.has_value())
		{
			continue;
		}
		const auto& info = InfoOf(*found);
		planned_building::PlannedKind kind {.type = info.abodeType,
		                                    .number = info.abodeNumber,
		                                    .desireToBeBuilt = info.desireToBeBuilt,
		                                    .maxAdults = info.maxVillagersInAbode,
		                                    .scaffoldsRequired = info.scaffoldsRequired};
		kind.sitesOfSameType = static_cast<uint32_t>(std::ranges::count(siteTypes, kind.type));
		candidates.push_back({
		    .offer = {.info = *found, .number = number, .mesh = info.meshId, .yAngle = 0.0f, .scale = scale},
		    .scaffoldsRequired = info.scaffoldsRequired,
		    .desire = planned_building::DesireToBeBuilt(kind, plans, value),
		});
	}
	return candidates;
}

bool town_planning::SolidToNewBuilding(const Registry& registry, entt::entity thing)
{
	return registry.AnyOf<Abode, Feature, AnimatedStatic, Flowers, BigForest, SpellDispenser, TeleportStone, WorshipSite,
	                      WorshipAltar, WorshipIcon, Temple, VillageTotem, FishFarm>(thing);
}

bool town_planning::FitsInTown(entt::entity town, AbodeInfo info, glm::vec3 place, float yAngle, float scale)
{
	return FitsAsTownBuilding(town, InfoOf(info).meshId, place, glm::mat3(portable_math::EulerAngleY(-yAngle)), scale);
}

bool town_planning::FitsAsFixed(glm::vec3 place, MeshId mesh, float yAngle, float scale)
{
	return FitsAsTownBuilding(entt::null, mesh, place, glm::mat3(portable_math::EulerAngleY(-yAngle)), scale);
}

bool town_planning::FitsForScaffold(glm::vec3 place, MeshId mesh, float yAngle, float scale, entt::entity ignored)
{
	const auto meshId = resources::HashIdentifier(mesh);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId) || !Locator::entitiesMap::has_value())
	{
		return true;
	}
	const auto box = meshes.Handle(meshId)->GetBoundingBox();
	const auto halfSize = box.Size() * 0.5f;
	const float reach = std::max(halfSize.x, halfSize.z) * scale;
	const auto outline =
	    map_cells::OutlineOfBox(place, glm::mat3(portable_math::EulerAngleY(-yAngle)), scale, box.Center(), halfSize);
	const auto* land = LandCellAt(place);
	const bool dry = land != nullptr && land->properties.hasWater == 0 && land->properties.coastLine == 0;
	return ClearOfBuildings(
	    outline, place, [dry](glm::ivec2 /*cell*/) { return dry; }, reach, ignored);
}

bool town_planning::FitsOnEachCell(glm::vec3 place, MeshId mesh, float yAngle, float scale, entt::entity ignored)
{
	const auto meshId = resources::HashIdentifier(mesh);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(meshId) || !Locator::entitiesMap::has_value())
	{
		return true;
	}
	const auto box = meshes.Handle(meshId)->GetBoundingBox();
	const auto halfSize = box.Size() * 0.5f;
	const float reach = std::max(halfSize.x, halfSize.z) * scale;
	const auto outline =
	    map_cells::OutlineOfBox(place, glm::mat3(portable_math::EulerAngleY(-yAngle)), scale, box.Center(), halfSize);
	// Each cell that the building covers must be land with no water, not on the coast, and with no mark that keeps
	// buildings off it
	const auto landTakes = [](glm::ivec2 cell) {
		if (!Locator::terrainSystem::has_value())
		{
			return false;
		}
		const auto* land = Locator::terrainSystem::value().FindCell(glm::u16vec2(cell));
		return land != nullptr && land->properties.hasWater == 0 && land->properties.coastLine == 0 &&
		       (land->flags & lnd::LNDCell::k_NoBuildingFlag) == 0;
	};
	return ClearOfBuildings(outline, place, landTakes, reach, ignored);
}

planned_building::TownForPlans town_planning::PlanFactsOf(entt::entity town)
{
	return TownForPlans(town);
}

std::vector<AbodeNumber> town_planning::SiteNumbersOf(entt::entity town)
{
	const auto& registry = Entities();
	std::vector<AbodeNumber> numbers;
	for (const auto building : construction::SitesOfTown(town))
	{
		if (const auto* abode = registry.TryGet<const Abode>(building))
		{
			numbers.push_back(InfoOf(abode->info).abodeNumber);
		}
		else if (const auto* dispenser = registry.TryGet<const SpellDispenser>(building);
		         dispenser != nullptr && dispenser->building != AbodeInfo::None)
		{
			numbers.push_back(InfoOf(dispenser->building).abodeNumber);
		}
	}
	return numbers;
}

entt::entity town_planning::StartPlanned(entt::entity town, entt::entity plan)
{
	auto& registry = Entities();
	if (!registry.Valid(town) || !registry.AllOf<Town>(town) || !registry.Valid(plan) ||
	    !registry.AnyOf<PlannedAbode, PlannedTemple>(plan))
	{
		return entt::null;
	}
	return Start(town, plan, 0.0f);
}

entt::entity town_planning::StartForScaffold(entt::entity town, AbodeInfo info, glm::vec3 place, float yAngle, float scale)
{
	auto& registry = Entities();
	if (!registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return entt::null;
	}
	const auto building = MakeBuilding(registry.Get<const Town>(town).id, info, place, yAngle, scale, 0.0f);
	if (building == entt::null)
	{
		return entt::null;
	}
	if (Locator::townSystem::has_value())
	{
		Locator::townSystem::value().BuildingCreated(town, glm::xz(place),
		                                             systems::object_measures::TwoDRadius(registry, building));
	}
	construction::OpenSite(building, 0.0f);
	return building;
}

void town_planning::DropPlansUnder(glm::vec3 place, float buildingRadius)
{
	// The game looks only at plans whose distance past the building's radius is under this, in metres
	constexpr float k_NearPlan = 100.0f;
	auto& registry = Entities();
	for (const auto town : TownsInOrder())
	{
		const auto planned = registry.Get<const Town>(town).planned;
		for (const auto plan : planned)
		{
			if (!registry.Valid(plan) || !registry.AnyOf<PlannedAbode, PlannedTemple>(plan))
			{
				continue;
			}
			const float gap = gutils::GetDistanceInMetres(place, registry.Get<const Transform>(plan).position) - buildingRadius;
			if (gap < k_NearPlan && gap - PlanReach(plan) <= 0.0f)
			{
				std::erase(registry.Get<Town>(town).planned, plan);
				registry.Destroy(plan);
			}
		}
	}
}
