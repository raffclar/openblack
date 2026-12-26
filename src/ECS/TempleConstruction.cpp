/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TempleConstruction.h"

#include <cstddef>

#include <vector>

#include <SaveSlots.h>
#include <entt/core/hashed_string.hpp>
#include <glm/geometric.hpp>
#include <glm/gtx/transform.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <glm/vec2.hpp>

#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "Common/GUtilsAngle.h"
#include "Common/GameRandom.h"
#include "ECS/Archetypes/CitadelArchetype.h"
#include "ECS/Archetypes/PotArchetype.h"
#include "ECS/Archetypes/VillageTotemArchetype.h"
#include "ECS/BuildingConstruction.h"
#include "ECS/BuildingSiteList.h"
#include "ECS/BuildingSiteRules.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Workshop.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Creches.h"
#include "ECS/FinishedBuildings.h"
#include "ECS/FixedKinds.h"
#include "ECS/GameEndConditions.h"
#include "ECS/Graveyards.h"
#include "ECS/PlacedTurn.h"
#include "ECS/PotCall.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/FootpathSystemInterface.h"
#include "ECS/Systems/GameEndSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerBuild.h"
#include "ECS/Systems/Implementations/VillagerFootpath.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "ECS/Systems/ScriptMusicSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/WonderSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/TempleHeartOf.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/ThingModel.h"
#include "ECS/TownCensus.h"
#include "ECS/TownCentreParts.h"
#include "ECS/TownWorkshops.h"
#include "ECS/WorldObjects.h"
#include "ECS/WorshipSiteConstruction.h"
#include "Graphics/MeshDetail.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/VillagerReactionRules.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/MusicType.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{

constexpr auto k_TempleMesh = entt::hashed_string("temple/b_first_temple_l3d");
/// The music a temple plays as it is finished
constexpr auto k_FinishedTempleMusic = audio::MusicType::ScriptEpic01;
static_assert(static_cast<int32_t>(k_FinishedTempleMusic) == 61);

ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

/// The reach across the ground of a planned temple: its model's larger half width, scaled
float PlannedReach(const Transform& transform)
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(k_TempleMesh.value()))
	{
		return 0.0f;
	}
	const auto half = meshes.Handle(k_TempleMesh.value())->GetBoundingBox().Size() * 0.5f;
	return building_construction::ModelReach({half.x, half.z}, transform.scale.x);
}

/// The player a town's temple is built for: the town's own, else the one its plan names
PlayerNames OwnerOf(const PlannedTemple& planned)
{
	const auto town = town_census::TownBySignedNumber(Entities(), planned.townId);
	return town != entt::null ? Entities().Get<const Town>(town).owner : planned.owner;
}

/// The town a building belongs to, if any
std::optional<int32_t> TownOf(entt::entity building)
{
	const auto& registry = Entities();
	if (const auto* temple = registry.TryGet<const Temple>(building))
	{
		return temple->town;
	}
	if (const auto* abode = registry.TryGet<const Abode>(building))
	{
		return static_cast<int32_t>(abode->townId);
	}
	if (const auto* dispenser = registry.TryGet<const SpellDispenser>(building))
	{
		const auto* town = registry.Valid(dispenser->town) ? registry.TryGet<const Town>(dispenser->town) : nullptr;
		return town != nullptr ? std::optional(static_cast<int32_t>(town->id)) : std::nullopt;
	}
	return std::nullopt;
}

/// A temple finished plays its music for the player at this machine
/// A temple finished plays its music and saves the game, as the rules let it
void TempleFinished(PlayerNames owner)
{
	auto* music = Locator::scriptMusicSystem::has_value() ? &Locator::scriptMusicSystem::value() : nullptr;
	// The game server and an observer have no player of their own
	const bool local =
	    Locator::handSystem::has_value() ? Locator::handSystem::value().IsOwnPlayer(owner) : owner == PlayerNames::PLAYER_ONE;
	bool cutScene = false;
	if (Locator::cinematicDirectorSystem::has_value())
	{
		const auto& director = Locator::cinematicDirectorSystem::value();
		cutScene = director.IsWideScreenOn() && director.GetWideScreenOwner() != 0;
	}
	const auto temple = building_construction::FinishedTemple {
	    .localPlayers = local,
	    .scriptCutScene = cutScene,
	    .scriptMusic = music != nullptr && music->GetMusic().GetType() != audio::MusicType::None,
	    .landNumber = Entities().Context().mapScriptGlobals.landNumber,
	    .skirmish = Entities().Context().skirmish,
	    .networkGame = Locator::time::has_value() && Locator::time::value().IsNetworkGame(),
	};
	if (music != nullptr && building_construction::PlaysFinishedMusic(temple))
	{
		music->Start(k_FinishedTempleMusic);
	}
	// Then the game saves itself into the slot of the save on exit
	if (building_construction::SavesOnFinish(temple) && Locator::saveGameSystem::has_value())
	{
		Locator::saveGameSystem::value().InstantSave(gamesave::k_ExitSlot);
	}
}

/// A site's pile left with wood calls the villagers to come for it. A site's pile is a pile of the neutral player, so what
/// it shows impresses its watchers for the neutral player. It is still a site's pile, so they come whether or not their
/// town wants wood.
void CallForLeftoverWood(entt::entity pile)
{
	auto& registry = Entities();
	if (!Locator::reactionSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	// The pile calls the living to it, when it did not call before or its call was removed
	auto& pot = registry.Get<Pot>(pile);
	const auto type = Locator::infoConstants::value().pot.at(static_cast<size_t>(pot.type)).associatedReaction;
	pot_call::Make(pile, pot, Locator::reactionSystem::value(),
	               {.initiator = pile,
	                .type = type,
	                .player = PlayerNames::NEUTRAL,
	                .position = registry.Get<const Transform>(pile).position});
}

} // namespace

namespace
{
/// Whether the pile is the wood pile of the workshop at the building
bool IsWorkshopPile(entt::entity building, entt::entity pile)
{
	const auto* workshop = Entities().TryGet<const Workshop>(building);
	return workshop != nullptr && workshop->woodPile == pile;
}

/// A town's site at the building has closed: its workers are let go, each told to find something else to do, and of its
/// piles of wood, those with wood in them stay on as piles of their own and the empty ones go. A workshop keeps its pile.
void SiteClosed(entt::entity building, const BuildingSite& site)
{
	auto& registry = Entities();
	if (Locator::livingActionSystem::has_value())
	{
		villager_build::LetGoOfSite(building, site.workers);
	}
	// The scaffolds on the site go
	if (Locator::workshopSystem::has_value())
	{
		Locator::workshopSystem::value().SiteClosed(building);
	}
	for (const auto pile : site.piles)
	{
		if (!registry.Valid(pile) || !registry.AllOf<Pot>(pile))
		{
			continue;
		}
		switch (building_site::WhenSiteCloses(registry.Get<const Pot>(pile).amount, IsWorkshopPile(building, pile)))
		{
		case building_site::LeftoverPile::Remove:
			world_objects::Remove(pile);
			break;
		case building_site::LeftoverPile::CallForWood:
			CallForLeftoverWood(pile);
			break;
		case building_site::LeftoverPile::Keep:
			break;
		}
	}
}

/// The building's sites, to open another at
BuildingSites& SitesToOpenAt(entt::entity building)
{
	auto& registry = Entities();
	if (auto* sites = registry.TryGet<BuildingSites>(building))
	{
		return *sites;
	}
	return registry.Assign<BuildingSites>(building);
}

/// A town's site at the building closes, if it has one there: it is no longer the town's before its workers are let go
void CloseOne(entt::entity building, entt::entity town)
{
	auto& registry = Entities();
	auto* sites = registry.TryGet<BuildingSites>(building);
	if (sites == nullptr)
	{
		return;
	}
	auto closed = building_site_list::Close(*sites, town);
	if (sites->sites.empty())
	{
		registry.Remove<BuildingSites>(building);
	}
	if (closed.has_value())
	{
		SiteClosed(building, *closed);
	}
}
} // namespace

void construction::CloseSite(entt::entity building)
{
	auto& registry = Entities();
	if (!registry.Valid(building) || !registry.AllOf<BuildingSites>(building))
	{
		return;
	}
	for (const auto town : building_site_list::ClosingOrder(registry.Get<const BuildingSites>(building)))
	{
		CloseOne(building, town);
	}
}

void construction::CloseTownsSite(entt::entity building, entt::entity town)
{
	if (Entities().Valid(building))
	{
		CloseOne(building, town);
	}
}

void construction::CloseSitesOfTown(entt::entity town)
{
	for (const auto building : SitesOfTownNewestFirst(town))
	{
		while (SiteOf(town, building) != nullptr)
		{
			CloseTownsSite(building, town);
		}
	}
}

void construction::PruneSites(entt::entity town)
{
	for (const auto building : SitesOfTownNewestFirst(town))
	{
		const bool there = Entities().Valid(building);
		if (building_site::HasNoUse(there, there && IsBuilt(building), there && world_objects::LifeOf(building) >= 1.0f))
		{
			CloseTownsSite(building, town);
		}
	}
}

namespace
{

/// A town centre that its town finished gets its totem and its stone hands, when it has no totem yet
void StartTownCentre(entt::entity building)
{
	auto& registry = Entities();
	const auto* info = world_objects::AbodeInfoOf(building);
	if (info == nullptr)
	{
		return;
	}
	bool hasTotem = false;
	registry.Each<const VillageTotem>(
	    [&hasTotem, building](const VillageTotem& totem) { hasTotem = hasTotem || totem.townCentre == building; });
	if (!town_centre_parts::PartsWhenFinished(info->abodeType == AbodeType::TownCentre, hasTotem))
	{
		return;
	}
	archetypes::VillageTotemArchetype::Create(building, *info);
	if (Locator::spellIconSystem::has_value())
	{
		Locator::spellIconSystem::value().CentreWorking(building);
	}
}

/// A storage pit of a town that starts to work becomes the main pit of the town, and the town lets go of its temporary
/// piles
void StoragePitStartsWorking(entt::entity building)
{
	const auto& registry = Entities();
	if (!registry.AllOf<StoragePit>(building) || !Locator::townSystem::has_value())
	{
		return;
	}
	const auto id = TownOf(building);
	if (!id.has_value())
	{
		return;
	}
	const auto& towns = registry.Context().towns;
	if (const auto town = towns.find(static_cast<uint32_t>(*id)); town != towns.end())
	{
		Locator::townSystem::value().SetStoragePit(town->second, building);
	}
}

/// A building is finished: no longer under construction, its site gone. A temple's heart is whole again.
void Finish(entt::entity building)
{
	auto& registry = Entities();
	registry.Remove<BuildProgress>(building);
	// The land under it is painted again
	ecs::finished_buildings::Note(registry, building);
	construction::CloseSite(building);
	if (registry.AllOf<Temple>(building))
	{
		if (auto* life = registry.TryGet<ObjectLife>(building))
		{
			life->life = 1.0f;
		}
		// Its player's towns are given their worship sites, each asked to build its own
		if (Locator::worshipSiteSystem::has_value())
		{
			Locator::worshipSiteSystem::value().TempleBuilt(building);
		}
		TempleFinished(registry.Get<const Temple>(building).owner);
	}
	else
	{
		// A finished town centre gets its totem and its stone hands, which show the miracles its town offers
		StartTownCentre(building);
		// A finished graveyard starts working
		graveyards::StartsWorking(building);
		// A finished crèche starts working
		creches::StartsWorking(building);
		// A finished storage pit starts working, and its town lets go of its temporary piles
		StoragePitStartsWorking(building);
		// A finished workshop goes first in the workshops of its town, unless the town has it already
		town_workshops::StartsWorking(building);
		// A finished miracle dispenser of a town counts as put up for mending only while it is not whole, as an abode
		if (auto* dispenser = registry.TryGet<SpellDispenser>(building); dispenser != nullptr && TownOf(building).has_value())
		{
			dispenser->putUpForMending = world_objects::LifeOf(building) < 1.0f;
			// Its town's player counts one more building finished, of its kind. In a network game it counts as a house
			// built, as each building that is not a wonder does.
			const auto owner = world_objects::PlayerOf(building);
			if (const auto* info = world_objects::AbodeInfoOf(building); owner.has_value() && info != nullptr)
			{
				player_statistics::CountBuilt(registry, *owner, info->abodeType);
			}
			if (owner.has_value() && Locator::gameEndSystem::has_value())
			{
				Locator::gameEndSystem::value().AddToCondition(owner, game_end::Condition::HousesBuilt, 1);
			}
		}
		// A finished building of a town counts as put up for mending only while it isn't whole. No one is moved in: the
		// homeless and the crowded find it when they next look for a better home.
		if (auto* abode = registry.TryGet<Abode>(building); abode != nullptr && TownOf(building).has_value())
		{
			abode->putUpForMending = world_objects::LifeOf(building) < 1.0f;
			// Its town's player counts one more building finished, of its kind
			if (const auto owner = world_objects::PlayerOf(building);
			    owner.has_value() && abode->info != AbodeInfo::None && Locator::infoConstants::has_value())
			{
				const auto& info = Locator::infoConstants::value().abode.at(static_cast<size_t>(abode->info));
				player_statistics::CountBuilt(registry, *owner, info.abodeType);
			}
			// In a network game its player counts a wonder or a house built, for the winning conditions
			if (const auto owner = world_objects::PlayerOf(building); owner.has_value() && Locator::gameEndSystem::has_value())
			{
				const auto* info = world_objects::AbodeInfoOf(building);
				const bool wonder = info != nullptr && info->abodeType == AbodeType::Wonder;
				Locator::gameEndSystem::value().AddToCondition(
				    owner, wonder ? game_end::Condition::WondersBuilt : game_end::Condition::HousesBuilt, 1);
			}
			// It starts to work, and may make its town a new town
			if (Locator::gameEndSystem::has_value())
			{
				Locator::gameEndSystem::value().BuildingWorks(building);
			}
			// A finished wonder adds its power to the power that its tribe gives its player
			if (Locator::wonderSystem::has_value())
			{
				Locator::wonderSystem::value().Built(building);
			}
		}
		// A finished building or miracle dispenser of a town gets its footpath from the town's storage pit
		if (registry.AnyOf<Abode, SpellDispenser>(building) && TownOf(building).has_value() &&
		    Locator::footpathSystem::has_value())
		{
			Locator::footpathSystem::value().BuildingWorking(building);
		}
		// The people about a new building of the town's own come to dance round it
		if (const auto* abode = registry.TryGet<const Abode>(building);
		    abode != nullptr && abode->info != AbodeInfo::None && TownOf(building).has_value() &&
		    Locator::infoConstants::has_value() && Locator::reactionSystem::has_value())
		{
			const auto& info = Locator::infoConstants::value().abode.at(static_cast<size_t>(abode->info));
			if (magic::villager_reaction::ReactedToWhenBuilt(info.abodeType))
			{
				Locator::reactionSystem::value().Create(
				    {.initiator = building,
				     .type = Reaction::ReactToNewBuilding,
				     .player = world_objects::PlayerOf(building).value_or(PlayerNames::NEUTRAL),
				     .position = registry.Get<const Transform>(building).position,
				     .impressiveValue =
				         world_objects::InfoOf(building) != nullptr ? world_objects::InfoOf(building)->impressiveValue : 0.0f});
			}
		}
	}
}

/// A built building is repaired whole: its site for the repair goes, it is drawn whole again, and a town's building
/// starts working again as it did when it was first built
void Repaired(entt::entity building)
{
	auto& registry = Entities();
	registry.Remove<RepairSite>(building);
	construction::CloseSite(building);
	if (Locator::buildingDamageSystem::has_value())
	{
		Locator::buildingDamageSystem::value().Repaired(building);
	}
	if (!TownOf(building).has_value())
	{
		return;
	}
	// A repaired building of a town starts to work again, and may make its town a new town
	if (Locator::gameEndSystem::has_value())
	{
		Locator::gameEndSystem::value().BuildingWorks(building);
	}
	// A repaired building or miracle dispenser of a town gets another footpath from the town's storage pit, as when it
	// was first built
	if (registry.AnyOf<Abode, SpellDispenser>(building) && Locator::footpathSystem::has_value())
	{
		Locator::footpathSystem::value().BuildingWorking(building);
	}
	// A repaired graveyard counts a burial and takes its town back if the town has none
	graveyards::StartsWorking(building);
	// A repaired crèche takes its town back if the town has none
	creches::StartsWorking(building);
	// A repaired storage pit starts working again, and its town lets go of its temporary piles
	StoragePitStartsWorking(building);
	// A repaired workshop that is not in the workshops of its town goes first in them
	town_workshops::StartsWorking(building);
	// Whole again, the town may put it up for mending the next time it is hurt. No one is moved in: the homeless and
	// the crowded find it when they next look for a better home.
	if (auto* abode = registry.TryGet<Abode>(building))
	{
		abode->putUpForMending = false;
	}
	if (auto* dispenser = registry.TryGet<SpellDispenser>(building))
	{
		dispenser->putUpForMending = false;
	}
	registry.SetDirty();
}

void Apply(entt::entity building, building_construction::Progress progress)
{
	if (progress.finished)
	{
		Finish(building);
		return;
	}
	auto& registry = Entities();
	if (auto* current = registry.TryGet<BuildProgress>(building))
	{
		current->built = progress.built;
	}
	else
	{
		registry.Assign<BuildProgress>(building, progress.built);
	}
	// It is drawn as far up as it now stands
	registry.SetDirty();
}

} // namespace

float construction::PlannedTempleReach(entt::entity plan)
{
	return PlannedReach(Entities().Get<const Transform>(plan));
}

namespace
{
/// A planned temple goes up where it was planned, with as much of it built as given. It is no longer among its town's
/// plans, and the plan goes. The temple.
entt::entity PlaceTemple(entt::entity plan, float built)
{
	auto& registry = Entities();
	const auto planned = registry.Get<const PlannedTemple>(plan);
	const auto transform = registry.Get<const Transform>(plan);
	// It is no longer among its town's plans
	if (const auto town = registry.Context().towns.find(static_cast<uint32_t>(planned.townId));
	    planned.townId >= 0 && town != registry.Context().towns.end())
	{
		std::erase(registry.Get<Town>(town->second).planned, plan);
	}
	// The temple's heart goes up where it was planned, at the exact map position of the plan
	const auto place = thing_map_place::Of(registry, plan);
	const auto temple = archetypes::CitadelArchetype::Create(transform.position, OwnerOf(planned), planned.yAngle,
	                                                         transform.scale, built, place);
	registry.Get<Temple>(temple).town = planned.townId;
	// The heart has the size of the plan
	registry.Get<Temple>(temple).heartScale = transform.scale.x;
	// The temple and its heart keep that map position
	thing_map_place::Keep(registry, temple, place);
	if (const auto heart = temple_heart::Of(registry, temple); heart != entt::null)
	{
		thing_map_place::Keep(registry, heart, place);
	}
	// Move the footpaths of the plan to the heart. Then remove the plan.
	villager_footpath::HandOverFootpaths(plan, temple);
	registry.Destroy(plan);
	return temple;
}
} // namespace

entt::entity construction::StartPlannedTemple(entt::entity plan, float siteDesire)
{
	// Nothing of the temple is built, and a site wants builders for it
	const auto temple = PlaceTemple(plan, 0.0f);
	OpenSite(temple, siteDesire);
	return temple;
}

entt::entity construction::RaisePlannedTemple(entt::entity plan)
{
	return PlaceTemple(plan, 1.0f);
}

float construction::BuiltOf(entt::entity object)
{
	const auto& registry = Entities();
	if (!registry.Valid(object))
	{
		return 1.0f;
	}
	// The altar of a worship site keeps how much of it is built
	if (const auto* altar = registry.TryGet<const WorshipAltar>(object))
	{
		return altar->built;
	}
	const auto* progress = registry.TryGet<const BuildProgress>(object);
	return progress != nullptr ? progress->built : 1.0f;
}

bool construction::IsBuilt(entt::entity object)
{
	const auto& registry = Entities();
	// The altar of a worship site is built when all of the altar is built, not when its site is built
	if (const auto* altar = registry.TryGet<const WorshipAltar>(object))
	{
		return altar->built >= 1.0f;
	}
	return !registry.AllOf<BuildProgress>(object);
}

void construction::SetBuilt(entt::entity building, float built)
{
	auto& registry = Entities();
	if (!registry.Valid(building))
	{
		return;
	}
	// A feature, such as the explorers' ark, keeps how much of it is built and nothing more: it has no town to build it
	// and no site, and once all of it is built it stands whole
	if (registry.AllOf<Feature>(building))
	{
		if (const auto progress = building_construction::SetBuilt(built); progress.finished)
		{
			registry.Remove<BuildProgress>(building);
			// The land under it is painted again
			ecs::finished_buildings::Note(registry, building);
		}
		else
		{
			registry.AssignOrReplace<BuildProgress>(building, progress.built);
		}
		registry.SetDirty();
		return;
	}
	// A worship site keeps how much of it is built, and at the whole it stands built with its altar
	if (registry.AllOf<WorshipSite>(building))
	{
		if (Locator::worshipSiteSystem::has_value())
		{
			Locator::worshipSiteSystem::value().SetBuilt(building, built);
		}
		registry.SetDirty();
		return;
	}
	if (!(registry.AllOf<Temple>(building) || world_objects::IsBuilding(building)))
	{
		return;
	}
	const auto progress = building_construction::SetBuilt(built);
	Apply(building, progress);
	// A town's building left unfinished gets a site for its builders
	if (!progress.finished && TownOf(building).has_value() && SiteOf(TownOfSite(building), building) == nullptr)
	{
		OpenSite(building, 0.0f);
	}
}

void construction::SetBuiltOfUnbuilt(entt::entity building, float built)
{
	if (!Entities().Valid(building) || !world_objects::IsBuilding(building))
	{
		return;
	}
	Apply(building, building_construction::SetBuilt(built));
}

void construction::MendBy(entt::entity building, float amount)
{
	const float life = world_objects::LifeOf(building);
	const auto mending = building_construction::RepairBy(life, amount);
	if (mending.life == life)
	{
		return;
	}
	world_objects::IncreaseLife(building, mending.life - life);
	if (mending.repaired)
	{
		Repaired(building);
	}
}

void construction::BuildBy(entt::entity building, float amount)
{
	const auto& registry = Entities();
	if (!registry.Valid(building))
	{
		return;
	}
	// A worship site goes up with its altar, and its worship sites keep count of it. A built site short of its full life
	// is mended first, as other buildings are, and its altar takes the work after it.
	if (registry.AllOf<WorshipSite>(building))
	{
		if (!Locator::worshipSiteSystem::has_value())
		{
			return;
		}
		auto& sites = Locator::worshipSiteSystem::value();
		if (sites.IsBuilt(building))
		{
			MendBy(building, amount);
		}
		sites.BuildBy(building, amount);
		return;
	}
	// An altar keeps how much of it is built, and its builders mend it when it is built
	if (registry.AllOf<WorshipAltar>(building))
	{
		if (Locator::worshipSiteSystem::has_value())
		{
			Locator::worshipSiteSystem::value().BuildAltarBy(building, amount);
		}
		return;
	}
	if (!IsBuilt(building))
	{
		Apply(building, building_construction::BuildBy(BuiltOf(building), amount));
		return;
	}
	MendBy(building, amount);
}

namespace
{
/// The places round a building for its builders, from its model as it stands
building_site::Places PlacesRound(entt::entity building)
{
	auto& registry = Entities();
	const auto& transform = registry.Get<const Transform>(building);
	// An altar has its model also while the game does not show it
	const auto modelId = thing_model::ModelOf(registry, building);
	const auto& meshes = Locator::resources::value().GetMeshes();
	building_site::Places places;
	places.fill(transform.position);
	if (!modelId.has_value() || !meshes.Contains(*modelId))
	{
		return places;
	}
	const auto& model = *meshes.Handle(*modelId);
	std::vector<building_site::Triangle> triangles;
	for (const auto& surface : model.GetSurfaces())
	{
		for (const auto& primitive : surface.primitives)
		{
			for (uint32_t t = 0; t < primitive.numTriangles; ++t)
			{
				const auto first = primitive.indexBase + t * 3;
				if (first + 2 >= surface.indices.size())
				{
					break;
				}
				building_site::Triangle triangle {};
				bool inside = true;
				for (uint32_t c = 0; c < 3; ++c)
				{
					const auto vertex = primitive.vertexBase + surface.indices[first + c];
					inside = inside && vertex < surface.positions.size();
					triangle.corners.at(c) = inside ? surface.positions[vertex] : glm::vec3(0.0f);
				}
				if (inside)
				{
					triangles.push_back(triangle);
				}
			}
		}
	}
	const auto box = model.GetBoundingBox();
	const auto matrix = glm::translate(transform.position) * glm::mat4(transform.rotation) * glm::scale(transform.scale);
	// The model's reach is its box's half diagonal, scaled
	const float reach = transform.scale.x * openblack::graphics::mesh_detail::HalfDiagonal(box.Size());
	// The builders of a football pitch stand on a circle of the model's reach about the middle of its box
	const auto* abode = registry.TryGet<const Abode>(building);
	if (abode != nullptr && abode->type == AbodeNumber::FootballPitch)
	{
		const auto centre = glm::vec3(matrix * glm::vec4(box.Center(), 1.0f));
		return building_site::CirclePlaces(centre, reach, [](glm::vec2 ground) {
			return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(ground) : 0.0f;
		});
	}
	return building_site::OutlinePlaces(triangles, matrix, box.Center(), reach);
}

/// A new site takes the next number of the sites that its town opened
void NumberSite(BuildingSite& site, entt::entity town)
{
	if (auto* opener = town != entt::null && Entities().Valid(town) ? Entities().TryGet<Town>(town) : nullptr)
	{
		site.number = ++opener->sitesOpened;
	}
}
} // namespace

void construction::OpenSite(entt::entity building, float desire)
{
	auto& registry = Entities();
	if (!registry.Valid(building))
	{
		return;
	}
	// The building's own town opens a new site at it
	const auto town = TownOfSite(building);
	auto& site = building_site_list::Open(SitesToOpenAt(building), town);
	NumberSite(site, town);
	site.desire = desire;
	site.repair = IsBuilt(building);
	site.places = PlacesRound(building);
	// A site added to a town changes what it wants
	if (town != entt::null && Locator::townSystem::has_value())
	{
		Locator::townSystem::value().MarkDesiresChanged(town);
	}
	if (registry.AnyOf<Temple, Workshop>(building))
	{
		MakeSitePiles(building, site);
	}
}

bool construction::ShareSite(entt::entity building, entt::entity town)
{
	auto& registry = Entities();
	if (!registry.Valid(building) || !registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return false;
	}
	// The building's site is its newest site
	auto* sites = registry.TryGet<BuildingSites>(building);
	if (sites == nullptr || sites->sites.empty())
	{
		return false;
	}
	auto& site = sites->sites.front();
	auto& receiver = registry.Get<Town>(town);
	// The site goes first in the list of the town's sites
	if (!building_site_list::Share(site, town, receiver.sitesOpened + 1))
	{
		return true;
	}
	++receiver.sitesOpened;
	// A site added to a town changes what it wants
	if (Locator::townSystem::has_value())
	{
		Locator::townSystem::value().MarkDesiresChanged(town);
	}
	return true;
}

bool construction::OpenSiteForTown(entt::entity building, entt::entity town)
{
	auto& registry = Entities();
	if (!registry.Valid(building) || !registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return false;
	}
	if (SiteOf(town, building) != nullptr)
	{
		return true;
	}
	// The town opens a new site at it, wanting it built no more than its other building; its pile of wood is made when
	// the first wood comes. A workshop's site uses the wood pile of the workshop at once.
	auto& site = building_site_list::Open(SitesToOpenAt(building), town);
	NumberSite(site, town);
	site.repair = IsBuilt(building);
	site.places = PlacesRound(building);
	if (registry.AllOf<Workshop>(building))
	{
		MakeSitePiles(building, site);
	}
	// A site added to a town changes what it wants
	if (Locator::townSystem::has_value())
	{
		Locator::townSystem::value().MarkDesiresChanged(town);
	}
	return true;
}

void construction::OpenWorshipSite(entt::entity site, entt::entity town, float desire)
{
	// Each town asked to build it has a site of its own there, opened if it has none, which wants builders by the desire
	if (OpenSiteForTown(site, town))
	{
		SiteOf(town, site)->desire = desire;
	}
}

void construction::MakeSitePiles(entt::entity building, BuildingSite& site)
{
	auto& registry = Entities();
	const auto* abodeInfo = world_objects::AbodeInfoOf(building);
	const auto piles = building_site::PilesOf({.workshop = registry.AllOf<Workshop>(building),
	                                           .worshipSite = registry.AllOf<WorshipSite>(building),
	                                           .temple = registry.AllOf<Temple>(building),
	                                           .wonder = abodeInfo != nullptr && abodeInfo->abodeType == AbodeType::Wonder,
	                                           .fixedKind = fixed_kinds::IsFixedKind(registry, building)});
	const auto livePile = [&registry](entt::entity pile) { return registry.Valid(pile) && registry.AllOf<Pot>(pile); };
	// A pile stands on the land at its place and keeps its turn. With no land, it keeps the given height.
	const auto makePile = [&registry](glm::vec2 ground, float yAngle, float height) {
		auto position = glm::vec3(ground.x, height, ground.y);
		if (Locator::terrainSystem::has_value())
		{
			position.y = Locator::terrainSystem::value().GetHeightAt(ground);
		}
		const auto pile = archetypes::PotArchetype::CreateEmpty(position, yAngle, PotInfo::MagicWood);
		registry.Assign<SitePile>(pile);
		return pile;
	};
	auto& first = site.piles.front();
	switch (piles)
	{
	case building_site::SitePiles::None:
		return;
	case building_site::SitePiles::Workshop:
		// The wood of a workshop's site is the workshop's wood
		if (Locator::workshopSystem::has_value())
		{
			first = Locator::workshopSystem::value().WoodPileOf(building);
		}
		return;
	case building_site::SitePiles::WorshipSite:
		if (!livePile(first))
		{
			const auto& worship = registry.Get<const WorshipSite>(building);
			const auto& at = registry.Get<const Transform>(building).position;
			first = makePile(worship_site_construction::PilePlace({at.x, at.z}, worship.facing), worship.facing, at.y);
		}
		return;
	case building_site::SitePiles::Temple:
	{
		const auto& centre = registry.Get<const Transform>(building).position;
		const float heartYAngle = registry.Get<const Temple>(building).yAngle;
		for (size_t i = 0; i < site.piles.size(); ++i)
		{
			auto& pile = site.piles.at(i);
			if (!livePile(pile))
			{
				const auto position = centre + gutils::GetPointFromAngle(building_site::TemplePileAngle(heartYAngle, i),
				                                                         building_site::k_TemplePileDistance);
				pile = makePile({position.x, position.z}, 0.0f, position.y);
			}
		}
		return;
	}
	case building_site::SitePiles::Wonder:
		if (!livePile(first))
		{
			// The pile stands at the map position of the wonder's point, with the height of the point above the land
			const auto& transform = registry.Get<const Transform>(building);
			const auto point = building_site::WonderPilePoint(transform.position, transform.rotation, transform.scale);
			const auto place = Locator::terrainSystem::has_value()
			                       ? map_coords::FromWorld(Locator::terrainSystem::value(), point)
			                       : map_coords::FromWorld(point, [](const map_coords::MapCoords&) { return 0.0f; });
			first = makePile(map_coords::ToMetres(place), placed_turn::AnglesOf(registry, building).y, 0.0f);
			thing_map_place::Keep(registry, first, place);
		}
		return;
	case building_site::SitePiles::Beyond:
		if (!livePile(first))
		{
			const auto random = [](float limit) { return Locator::gameRandom::value().GameFloatRand(limit); };
			const auto place = building_site::StandardPilePlace(thing_map_place::Of(registry, building),
			                                                    villager_home::DoorPlace(building), random);
			// The pile stands at the exact map position that the game finds
			first = makePile(map_coords::ToMetres(place.position), place.yAngle, 0.0f);
			thing_map_place::Keep(registry, first, place.position);
		}
		return;
	}
}
