/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The stores of food and wood. A storage pit stores anything, in its one pile of food and its five of wood; a pile
// stores only through the pit it is part of. Giving a town's store a resource counts for the giver: their alignment
// moves by how much less the town now wants it, and the town believes in them by that, less when they took that
// resource from it lately and less again when the town isn't theirs. Taking from a store counts against the town's
// owner and is remembered of the taker.

#define LOCATOR_IMPLEMENTATIONS 1

#include "ResourceStoreSystem.h"

#include <cmath>

#include <algorithm>
#include <chrono>
#include <limits>
#include <ranges>
#include <utility>
#include <vector>

#include <LNDFile.h>
#include <entt/core/hashed_string.hpp>
#include <fmt/format.h>
#include <glm/gtx/euler_angles.hpp>
#include <spdlog/spdlog.h>

#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/MachineClock.h"
#include "Common/PortableMath.h"
#include "Creature/CreatureDeeds.h"
#include "ECS/Archetypes/PotArchetype.h"
#include "ECS/BuildingSiteRules.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/MagicForest.h"
#include "ECS/Components/MagicPile.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/ResourceLastTaken.h"
#include "ECS/Components/ResourcePile.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/Workshop.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/FixedKinds.h"
#include "ECS/Map.h"
#include "ECS/ObjectPhysics.h"
#include "ECS/PhysicsClasses.h"
#include "ECS/Registry.h"
#include "ECS/StoreRules.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/FishFarmSystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/TempleConstruction.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownCensus.h"
#include "ECS/VillagerCarry.h"
#include "ECS/VillagerWorkRules.h"
#include "ECS/WorkshopRules.h"
#include "ECS/WorldObjects.h"
#include "ECS/WorshipSiteConstruction.h"
#include "ECS/WorshipSites.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/AreaEffect.h"
#include "Magic/ResourcePiles.h"
#include "Magic/TownBelief.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace piles = openblack::magic::piles;

namespace
{
/// The in-game bank's wood mulch, four samples played one after another as wood goes into a store
/// The game's map is 512 cells each way
constexpr int k_MapCells = 512;
constexpr uint32_t k_MulchSample = 155;
constexpr uint32_t k_MulchSamples = 4;
/// The piles a storage pit holds its food and its wood in, for how much one can hold
constexpr auto k_PitFoodPile = PotInfo::StoragePitFoodPile;
constexpr auto k_PitWoodPile = PotInfo::WoodPile_1;

ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

const GPotInfo& PotInfoOf(PotInfo type)
{
	return Locator::infoConstants::value().pot.at(static_cast<size_t>(type));
}

uint32_t TickMs()
{
	return machine_clock::Ticks();
}

/// A sample of the in-game bank at a place, played for what owns it
void PlayInGame(uint32_t sample, glm::vec3 position, entt::entity owner)
{
	if (Locator::sounds::has_value())
	{
		audio::StartGameSoundEffect(entt::hashed_string(fmt::format("InGame.sad/{}", sample).c_str()).value(),
		                            {.position = position, .owner = owner});
	}
}

/// The thud of a pile, where it is
void Thud(entt::entity pile, ResourceType type, uint32_t amount, glm::vec3 position)
{
	PlayInGame(piles::PileSoundSample(type, amount, TickMs()), position, pile);
}

/// A pile that a store or a building site keeps stays when it is empty. It loses its poison and stops calling people.
void PileEmptied(entt::entity pile, Pot& pot)
{
	pot.poisoned = false;
	const auto reaction = PotInfoOf(pot.type).associatedReaction;
	if (reaction != Reaction::None && Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().RemoveFrom(pile, reaction);
	}
}

/// A pot takes its size from what it holds each time this changes. A pot on the land that changes its size goes out of the
/// map's cells at its old size and in again at its new size. A pile keeps its size: it rises out of the ground instead.
void ResizeAfterChange(entt::entity pot, const Pot& data)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* transform = registry.TryGet<Transform>(pot);
	const auto& info = PotInfoOf(data.type);
	const auto size = piles::SizeAfterChange(info.potType, data.amount, info.scaleEvery);
	if (transform == nullptr || !size.has_value() || transform->scale.x == *size)
	{
		return;
	}
	ecs::thing_map_place::Resize(registry, pot, *size);
}

/// The piles of a storage pit that exist: its food pile, then its wood piles
std::vector<entt::entity> PitPiles(const StoragePit& pit)
{
	std::vector<entt::entity> piles {pit.foodPile};
	piles.insert(piles.end(), pit.woodPiles.begin(), pit.woodPiles.end());
	std::erase_if(piles, [](entt::entity pile) { return !Entities().Valid(pile) || !Entities().AllOf<Pot>(pile); });
	return piles;
}

/// The pile a storage pit keeps its food or wood in, made empty where the pit's model says if it has none
entt::entity StorePile(entt::entity pit, entt::entity& slot, PotInfo type, size_t place)
{
	auto& registry = Entities();
	if (registry.Valid(slot))
	{
		return slot;
	}
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto& mesh = registry.Get<const Mesh>(pit);
	if (!meshes.Contains(mesh.id))
	{
		return entt::null;
	}
	const auto& metrics = meshes.Handle(mesh.id)->GetExtraMetrics();
	if (place >= metrics.size())
	{
		return entt::null;
	}
	// Turned as the pit is, which is turned about the vertical
	const auto& transform = registry.Get<const Transform>(pit);
	const float yaw = portable_math::Atan2(transform.rotation[0].z, transform.rotation[0].x);
	const auto offset = glm::vec3(glm::mat4(transform.rotation) * metrics.at(place)[3]);
	slot = ecs::archetypes::PotArchetype::CreateEmpty(transform.position + offset, yaw, type);
	return slot;
}

/// A building with a site for its builders, going up or being mended, which takes wood brought for it onto its newest
/// site, while one takes it
bool IsBuildingSite(entt::entity object)
{
	return ecs::construction::BroughtWoodSite(object) != nullptr;
}

/// The town an abode belongs to
entt::entity TownOf(entt::entity store)
{
	auto& registry = Entities();
	const auto* abode = registry.TryGet<const Abode>(store);
	return abode != nullptr ? ecs::town_census::TownByNumber(registry, abode->townId) : entt::null;
}

TownDesireInfo DesireFor(ResourceType type)
{
	return type == ResourceType::Food ? TownDesireInfo::ForFood : TownDesireInfo::ForWood;
}

float Desire(entt::entity town, ResourceType type)
{
	return Locator::townDesireSystem::has_value() ? Locator::townDesireSystem::value().RecomputeDesire(town, DesireFor(type))
	                                              : 0.0f;
}

/// A player's alignment moves by a change to a store, scaled as giving or taking and damped by how far it already is
/// that way. The alignment history of the owner of the store keeps the change.
void MoveAlignment(PlayerNames player, PlayerNames storeOwner, int64_t amount, float value)
{
	if (!Locator::alignmentSystem::has_value() || player == PlayerNames::NEUTRAL)
	{
		return;
	}
	const auto& town = Locator::infoConstants::value().town;
	const float multiplier = amount < 1 ? town.takeResourceAligmnetChangeMultiplier : town.giveResourceAligmnetChangeMultiplier;
	auto& alignment = Locator::alignmentSystem::value();
	const float change = magic::DampAlignmentChange(value * multiplier, alignment.GetPlayerAlignment(player));
	alignment.AddToHistory(storeOwner, AlignmentCause::Storage, change);
	alignment.AddPendingAlignment(player, change);
}

uint32_t& CountOf(Abode& abode, ResourceType type)
{
	return type == ResourceType::Food ? abode.foodAmount : abode.woodAmount;
}

bool IsMushroom(MobileObjectInfo type)
{
	return type == MobileObjectInfo::Champi || type == MobileObjectInfo::MagicMushroom || type == MobileObjectInfo::Toadstool;
}

/// Whether a point is on the land's map
bool InMap(glm::vec3 point)
{
	if (!Locator::terrainSystem::has_value())
	{
		return false;
	}
	const auto extent = Locator::terrainSystem::value().GetExtent();
	return point.x >= extent.minimum.x && point.z >= extent.minimum.y && point.x < extent.maximum.x &&
	       point.z < extent.maximum.y;
}

float LandHeight(glm::vec2 xz)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
}

/// Whether a point is in the water, as off the land is
bool IsWater(glm::vec3 point)
{
	if (!Locator::terrainSystem::has_value() || point.x < 0.0f || point.z < 0.0f)
	{
		return true;
	}
	const auto cell = piles::CellOf({point.x, point.z});
	if (cell.x >= k_MapCells || cell.y >= k_MapCells)
	{
		return true;
	}
	const auto* landCell = Locator::terrainSystem::value().FindCell(glm::u16vec2(cell));
	return landCell == nullptr || landCell->properties.hasWater != 0;
}

/// The half width and depth of an entity's model, unscaled
glm::vec2 HalfExtentOf(const Mesh& mesh)
{
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(mesh.id))
	{
		return glm::vec2(0.0f);
	}
	const auto size = meshes.Handle(mesh.id)->GetBoundingBox().Size();
	return glm::vec2(size.x, size.z) * 0.5f;
}

/// A worship site's food pot, the store of its food; none for anything else or a site without one
entt::entity WorshipSiteFoodPot(entt::entity site)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* data = registry.Valid(site) ? registry.TryGet<const WorshipSite>(site) : nullptr;
	if (data == nullptr || !registry.Valid(data->foodPot) || !registry.AllOf<Pot>(data->foodPot))
	{
		return entt::null;
	}
	return data->foodPot;
}

Pot* WorshipSitePot(entt::entity site)
{
	const auto pot = WorshipSiteFoodPot(site);
	return pot != entt::null ? Locator::entitiesRegistry::value().TryGet<Pot>(pot) : nullptr;
}

bool IsWorshipSite(entt::entity thing)
{
	auto& registry = Locator::entitiesRegistry::value();
	return registry.Valid(thing) && registry.AllOf<WorshipSite>(thing);
}

/// A worship site going up is a building site, taking wood brought for it onto the one pile of its newest town's site,
/// while one takes it
bool IsWorshipSiteGoingUp(entt::entity site)
{
	return ecs::construction::BroughtWoodSite(site) != nullptr;
}

/// A worship site takes food into its pot, and while it goes up wood onto its building site's pile, made for the first
/// wood brought. The food pot takes the food as any pile does: the pile makes its sound, and the pile takes no more than
/// it can hold.
uint32_t AddToWorshipSite(ResourceStoreSystem& stores, entt::entity site, ResourceType type, uint32_t amount, bool poisoned)
{
	namespace wsc = ecs::worship_site_construction;
	switch (wsc::WhereGiven(type, IsWorshipSiteGoingUp(site)))
	{
	case wsc::Destination::SitePile:
	{
		auto* building = ecs::construction::BroughtWoodSite(site);
		return building != nullptr ? stores.AddToSite(site, *building, type, amount, std::nullopt) : 0u;
	}
	case wsc::Destination::FoodPot:
	{
		const auto pot = WorshipSiteFoodPot(site);
		return pot != entt::null ? stores.AddToPile(pot, type, amount, poisoned) : 0u;
	}
	case wsc::Destination::Nowhere:
		break;
	}
	return 0;
}

/// A worship site gives food from its pot, and while it goes up wood from its building site's pile
uint32_t TakeFromWorshipSite(entt::entity site, ResourceType type, uint32_t amount)
{
	namespace wsc = ecs::worship_site_construction;
	auto& registry = Locator::entitiesRegistry::value();
	Pot* pot = nullptr;
	switch (wsc::WhereGiven(type, IsWorshipSiteGoingUp(site)))
	{
	case wsc::Destination::SitePile:
	{
		const auto* building = ecs::construction::BroughtWoodSite(site);
		const auto pile = building != nullptr ? building->piles.front() : entt::null;
		pot = registry.Valid(pile) ? registry.TryGet<Pot>(pile) : nullptr;
		break;
	}
	case wsc::Destination::FoodPot:
	{
		// The food pot gives food as any pile does. When the pot is empty, it loses its poison and stops calling people.
		const auto foodPot = WorshipSiteFoodPot(site);
		if (foodPot == entt::null)
		{
			return 0;
		}
		auto& food = registry.Get<Pot>(foodPot);
		const auto taken = std::min(amount, food.amount);
		food.amount -= taken;
		if (food.amount == 0)
		{
			PileEmptied(foodPot, food);
		}
		return taken;
	}
	case wsc::Destination::Nowhere:
		break;
	}
	if (pot == nullptr)
	{
		return 0;
	}
	const auto taken = std::min(amount, pot->amount);
	pot->amount -= taken;
	return taken;
}
} // namespace

ResourceStoreSystemInterface::ObjectResource ResourceStoreSystem::ResourceOf(entt::entity object) const
{
	auto& registry = Entities();
	if (!registry.Valid(object) || !Locator::infoConstants::has_value())
	{
		return {};
	}
	const auto& info = Locator::infoConstants::value();
	const auto* transform = registry.TryGet<const Transform>(object);
	const float scale = transform != nullptr ? transform->scale.x : 1.0f;
	const float life = ecs::world_objects::LifeOf(object);
	if (const auto* tree = registry.TryGet<const Tree>(object))
	{
		// A forest miracle's tree is worth more than an ordinary one
		const auto* magic = registry.TryGet<const MagicTree>(object);
		const float multiplier = magic != nullptr ? magic->woodMultiplier : 1.0f;
		const float balance = registry.Context().mapScriptGlobals.landBalance.at(5);
		return {ResourceType::Wood,
		        ecs::store_rules::TreeWood(life, multiplier, info.tree.at(static_cast<size_t>(tree->type)).woodValue, scale,
		                                   balance)};
	}
	if (const auto* dead = registry.TryGet<const DeadTree>(object))
	{
		return {ResourceType::Wood, ecs::store_rules::DeadTreeWood(
		                                scale, info.tree.at(static_cast<size_t>(dead->type)).woodValue, dead->woodMultiplier)};
	}
	if (const auto* still = registry.TryGet<const MobileStatic>(object))
	{
		const auto& row = info.mobileStatic.at(static_cast<size_t>(still->type));
		if (!physics_classes::IsFenceModel(row.meshId))
		{
			return {};
		}
		return {ResourceType::Wood, ecs::store_rules::FenceWood(life, row.woodValue, scale)};
	}
	if (const auto* mobile = registry.TryGet<const MobileObject>(object))
	{
		if (!IsMushroom(mobile->type))
		{
			return {};
		}
		const auto food = info.mobileObject.at(static_cast<size_t>(mobile->type)).foodValue;
		// Of the mushrooms only the toadstool is poisoned
		return {ResourceType::Food, food > 0.0f ? static_cast<uint32_t>(food) : 0u,
		        mobile->type == MobileObjectInfo::Toadstool};
	}
	if (const auto* animal = registry.TryGet<const Animal>(object))
	{
		const auto& row = info.animal.at(static_cast<size_t>(animal->type));
		return {ResourceType::Food, ecs::store_rules::AnimalFood(row.foodValue, static_cast<uint32_t>(row.foodType))};
	}
	if (const auto* pot = registry.TryGet<const Pot>(object))
	{
		return {PotInfoOf(pot->type).resourceType, pot->amount, pot->poisoned};
	}
	return {};
}

std::optional<entt::entity> ResourceStoreSystem::StoreOf(entt::entity pile) const
{
	std::optional<entt::entity> store;
	Entities().Each<const StoragePit>([pile, &store](entt::entity pit, const StoragePit& data) {
		if (data.foodPile == pile || std::ranges::find(data.woodPiles, pile) != data.woodPiles.end())
		{
			store = pit;
		}
	});
	// A workshop's wood pile is its store
	Entities().Each<const Workshop>([pile, &store](entt::entity workshop, const Workshop& data) {
		if (data.woodPile == pile)
		{
			store = workshop;
		}
	});
	// A worship site's food pot is its store
	Entities().Each<const WorshipSite>([pile, &store](entt::entity site, const WorshipSite& data) {
		if (data.foodPot == pile)
		{
			store = site;
		}
	});
	return store;
}

bool ResourceStoreSystem::IsStore(entt::entity store, ResourceType type) const
{
	auto& registry = Entities();
	if (!registry.Valid(store) || (type != ResourceType::Food && type != ResourceType::Wood && type != ResourceType::Any))
	{
		return false;
	}
	if (registry.AllOf<StoragePit, Abode>(store))
	{
		return true;
	}
	// A worship site stores food in its pot, and wood on its building site while it goes up
	if (IsWorshipSite(store))
	{
		return ecs::worship_site_construction::Stores(type, IsWorshipSiteGoingUp(store));
	}
	// A building going up stores wood on its site
	if (IsBuildingSite(store))
	{
		return ecs::store_rules::BuildingSiteStores(type);
	}
	// A workshop stores wood
	if (registry.AllOf<Workshop, Abode>(store))
	{
		return type == ResourceType::Wood || type == ResourceType::Any;
	}
	// A scaffold on a building site stores wood, for the site. It does not answer for any resource.
	if (const auto* scaffold = registry.TryGet<const Scaffold>(store))
	{
		return ecs::store_rules::ScaffoldStores(type, registry.Valid(scaffold->site));
	}
	// A pile stores only its own resource, and only through the store it is part of
	if (const auto* pot = registry.TryGet<const Pot>(store))
	{
		const auto own = PotInfoOf(pot->type).resourceType;
		const auto structure = StoreOf(store);
		return structure.has_value() && (type == own || type == ResourceType::Any) && IsStore(*structure, type);
	}
	return false;
}

uint32_t ResourceStoreSystem::AddToPile(entt::entity pile, ResourceType type, uint32_t amount, bool poisoned)
{
	auto& registry = Entities();
	auto* pot = registry.TryGet<Pot>(pile);
	if (pot == nullptr)
	{
		return 0;
	}
	const auto& info = PotInfoOf(pot->type);
	if (piles::Thuds(pot->type, info.potType))
	{
		Thud(pile, type, amount, registry.Get<const Transform>(pile).position);
	}
	const auto taken = piles::AmountTaken(pot->amount, amount, pot->maxAmount, piles::IsCapped(info.nextPotForResource));
	pot->amount += taken;
	ResizeAfterChange(pile, *pot);
	// A poisoned gift poisons the pile, which stays poisoned whatever is added after
	pot->poisoned = pot->poisoned || poisoned;
	return taken;
}

uint32_t ResourceStoreSystem::FillPit(entt::entity store, ResourceType type, uint32_t amount, bool poisoned)
{
	auto& registry = Entities();
	auto* abode = registry.TryGet<Abode>(store);
	auto* pit = registry.TryGet<StoragePit>(store);
	if (abode == nullptr || pit == nullptr)
	{
		return 0;
	}
	const auto& abodeInfo = Locator::infoConstants::value().abode.at(static_cast<size_t>(abode->type));
	uint32_t left = amount;
	if (type == ResourceType::Food)
	{
		// Its one pile of food
		const auto pile = StorePile(store, pit->foodPile, abodeInfo.potForResourceFood, pit->woodPiles.size());
		if (pile != entt::null && left > 0)
		{
			left -= AddToPile(pile, type, left, poisoned);
		}
	}
	else
	{
		// Its piles of wood, each in turn
		size_t place = 0;
		for (auto potType = abodeInfo.potForResourceWood;
		     potType != PotInfo::_COUNT && place < pit->woodPiles.size() && left > 0;
		     potType = PotInfoOf(potType).nextPotForResource, ++place)
		{
			const auto pile = StorePile(store, pit->woodPiles.at(place), potType, place);
			if (pile != entt::null)
			{
				left -= AddToPile(pile, type, left, poisoned);
			}
		}
	}
	return amount - left;
}

uint32_t ResourceStoreSystem::FillWorkshop(entt::entity store, ResourceType type, uint32_t amount, bool poisoned)
{
	// A workshop keeps only wood, in its one pile. The workshop makes the pile when it has none.
	if (type != ResourceType::Wood || amount == 0 || !Locator::workshopSystem::has_value())
	{
		return 0;
	}
	const auto pile = Locator::workshopSystem::value().WoodPileOf(store);
	return pile != entt::null ? AddToPile(pile, type, amount, poisoned) : 0u;
}

uint32_t ResourceStoreSystem::TakeFromWorkshop(entt::entity store, ResourceType type, uint32_t amount,
                                               std::optional<PlayerNames> taker)
{
	auto& registry = Entities();
	// Wood comes off the workshop's pile first, when it has one, and the workshop counts only that wood less
	if (const auto* data = registry.TryGet<const Workshop>(store);
	    type == ResourceType::Wood && data != nullptr && registry.Valid(data->woodPile) && registry.AllOf<Pot>(data->woodPile))
	{
		const auto pile = data->woodPile;
		auto& pot = registry.Get<Pot>(pile);
		const auto taken = std::min(amount, pot.amount);
		pot.amount -= taken;
		if (taken != 0 && pot.amount == 0)
		{
			PileEmptied(pile, pot);
		}
		amount = taken;
	}
	return RemovedFromStore(store, type, amount, taker);
}

uint32_t ResourceStoreSystem::AddToStore(entt::entity store, ResourceType type, uint32_t amount,
                                         std::optional<PlayerNames> giver, bool poisoned, std::optional<glm::vec3> at)
{
	auto& registry = Entities();
	// A store's pile passes what it is given to its store
	if (const auto structure = registry.AllOf<Pot>(store) ? StoreOf(store) : std::nullopt)
	{
		return AddToStore(*structure, type, amount, giver, poisoned, at);
	}
	if (IsWorshipSite(store))
	{
		return AddToWorshipSite(*this, store, type, amount, poisoned);
	}
	// A scaffold on a building site passes the wood to the site, as the builders bring it. Nobody's giving counts.
	if (const auto* scaffold = registry.TryGet<const Scaffold>(store))
	{
		return ecs::store_rules::ScaffoldStores(type, registry.Valid(scaffold->site))
		           ? AddResource(scaffold->site, ResourceType::Wood, amount, at)
		           : 0u;
	}
	// A building going up takes wood onto its site, where the builders take it from. A storage pit that goes up keeps
	// its food in its own pile. A workshop takes the wood itself, and its site uses the wood of the workshop.
	if (IsBuildingSite(store) && !registry.AllOf<Workshop>(store))
	{
		switch (ecs::store_rules::WhereSiteGiftGoes(type, registry.AllOf<StoragePit>(store)))
		{
		case ecs::store_rules::SiteGift::Site:
			return AddResource(store, ResourceType::Wood, amount, at);
		case ecs::store_rules::SiteGift::Refused:
			return 0u;
		case ecs::store_rules::SiteGift::OwnStore:
			break;
		}
	}
	auto* abode = registry.TryGet<Abode>(store);
	const bool workshop = registry.AllOf<Workshop>(store);
	if (abode == nullptr || !(workshop || registry.AllOf<StoragePit>(store)) ||
	    (type != ResourceType::Food && type != ResourceType::Wood))
	{
		return 0;
	}
	const auto town = TownOf(store);
	// A store stocked from empty changes what its town wants
	if (CountOf(*abode, type) == 0 && amount != 0 && town != entt::null && Locator::townSystem::has_value())
	{
		Locator::townSystem::value().MarkDesiresChanged(town);
	}
	const auto added = workshop ? FillWorkshop(store, type, amount, poisoned) : FillPit(store, type, amount, poisoned);
	if (!giver.has_value() || town == entt::null)
	{
		CountOf(*abode, type) += added;
		return added;
	}
	// The town wants less of what it was given; that, against how lately the giver took it, is what the gift counts for
	const float before = Desire(town, type);
	CountOf(*abode, type) += added;
	const float after = Desire(town, type);
	const auto& townInfo = Locator::infoConstants::value().town;
	const auto* lastTaken = registry.TryGet<const ResourceLastTaken>(town);
	const auto now = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0u;
	const auto taken =
	    lastTaken != nullptr ? lastTaken->turn.at(static_cast<size_t>(*giver)).at(static_cast<size_t>(type)) : std::nullopt;
	float value = ecs::store_rules::LastTakenModifier(taken, now, townInfo.maxGameturnsForBeliefAfterRemovingFromStoragePit) *
	              (before - after);
	MoveAlignment(*giver, registry.Get<const Town>(town).owner, added, value);
	if (registry.Get<const Town>(town).owner != *giver)
	{
		value *= townInfo.multiplierForNonOwnerAddingResource;
	}
	if (auto* impression = registry.TryGet<TownImpression>(town))
	{
		magic::town_belief::Add(impression->belief, *giver, value * townInfo.multiplierForAddingResourceToTown);
	}
	ReportGift(store, type, *giver);
	return added;
}

uint32_t ResourceStoreSystem::RemovedFromStore(entt::entity store, ResourceType type, uint32_t amount,
                                               std::optional<PlayerNames> taker)
{
	auto& registry = Entities();
	auto* abode = registry.TryGet<Abode>(store);
	if (abode == nullptr)
	{
		return 0;
	}
	const auto town = TownOf(store);
	auto& count = CountOf(*abode, type);
	if (town == entt::null)
	{
		const auto removed = std::min(count, amount);
		count -= removed;
		return removed;
	}
	const float before = Desire(town, type);
	const auto removed = std::min(count, amount);
	count -= removed;
	if (!taker.has_value())
	{
		return removed;
	}
	// The taker is remembered, and the town's owner is blamed for what the town now wants
	auto& lastTaken = registry.AllOf<ResourceLastTaken>(town) ? registry.Get<ResourceLastTaken>(town)
	                                                          : registry.Assign<ResourceLastTaken>(town);
	lastTaken.turn.at(static_cast<size_t>(*taker)).at(static_cast<size_t>(type)) =
	    Locator::time::has_value() ? std::optional(Locator::time::value().GetTurn()) : std::nullopt;
	const float after = Desire(town, type);
	const auto owner = registry.Get<const Town>(town).owner;
	MoveAlignment(owner, owner, -static_cast<int64_t>(amount), before - after);
	return removed;
}

uint32_t ResourceStoreSystem::TakeFromPit(entt::entity store, ResourceType type, uint32_t amount,
                                          std::optional<PlayerNames> taker)
{
	auto& registry = Entities();
	auto* pit = registry.TryGet<StoragePit>(store);
	if (pit == nullptr)
	{
		return 0;
	}
	uint32_t taken = 0;
	const auto takeFrom = [&](entt::entity pile) {
		if (amount == 0 || !registry.Valid(pile))
		{
			return;
		}
		auto& pot = registry.Get<Pot>(pile);
		const auto from = std::min(amount, pot.amount);
		pot.amount -= from;
		taken += from;
		amount -= from;
		if (from != 0 && pot.amount == 0)
		{
			PileEmptied(pile, pot);
		}
	};
	if (type == ResourceType::Food)
	{
		takeFrom(pit->foodPile);
	}
	else if (type == ResourceType::Wood)
	{
		// The last of its wood piles first
		for (auto& woodPile : std::ranges::reverse_view(pit->woodPiles))
		{
			takeFrom(woodPile);
		}
	}
	if (taken != 0)
	{
		RemovedFromStore(store, type, taken, taker);
	}
	return taken;
}

namespace
{
/// The building and its site that keep a pile, if a site keeps it
std::pair<entt::entity, BuildingSite*> SiteThatKeeps(entt::entity pile)
{
	entt::entity building = entt::null;
	BuildingSite* keeper = nullptr;
	Entities().Each<BuildingSites>([&](entt::entity entity, BuildingSites& sites) {
		for (auto& site : sites.sites)
		{
			if (keeper == nullptr && std::ranges::find(site.piles, pile) != site.piles.end())
			{
				building = entity;
				keeper = &site;
			}
		}
	});
	return {building, keeper};
}

/// A point as a map position, as the site takes it: x and z in whole map units
std::optional<map_coords::MapCoords> MapPlaceOf(std::optional<glm::vec3> point)
{
	return point.has_value() ? std::optional(map_coords::FromMetres({point->x, point->z})) : std::nullopt;
}

/// Of the piles of a temple's site that are still there, the pile nearest a map position (building_site::NearestPile).
/// The distance is in whole map units to the map position of each pile.
entt::entity NearestSitePile(const BuildingSite& site, const map_coords::MapCoords& from)
{
	const auto& registry = Entities();
	std::vector<std::optional<int32_t>> distances;
	distances.reserve(site.piles.size());
	for (const auto pile : site.piles)
	{
		distances.push_back(registry.Valid(pile) && registry.AllOf<Pot>(pile)
		                        ? std::optional(gutils::GetDistance(from, ecs::thing_map_place::Of(registry, pile)))
		                        : std::nullopt);
	}
	const auto nearest = building_site::NearestPile(distances);
	return nearest.has_value() ? site.piles[*nearest] : entt::null;
}
} // namespace

uint32_t ResourceStoreSystem::TakeFromPile(entt::entity pile, ResourceType type, uint32_t amount,
                                           std::optional<PlayerNames> taker, std::optional<glm::vec3> handPoint)
{
	auto& registry = Entities();
	auto* pot = registry.TryGet<Pot>(pile);
	if (pot == nullptr)
	{
		return 0;
	}
	const auto store = StoreOf(pile);
	if (!store.has_value())
	{
		// A pile that a building's site keeps gives its wood as the site gives it. The pile stays when it is empty.
		if (const auto [building, site] = SiteThatKeeps(pile); site != nullptr)
		{
			return TakeFromSite(building, *site, type, amount, handPoint);
		}
		// A pile on its own goes once it has nothing left. A pot first takes its size from what is left.
		const auto taken = std::min(amount, pot->amount);
		pot->amount -= taken;
		ResizeAfterChange(pile, *pot);
		if (piles::GoesWhenEmptied(pot->amount, false))
		{
			ecs::world_objects::Remove(pile);
		}
		return taken;
	}
	// A workshop's pile gives what it holds, and the workshop counts that much less
	if (registry.AllOf<Workshop>(*store))
	{
		return TakeFromWorkshop(*store, type, amount, taker);
	}
	// What is over what the store's piles can hold isn't this pile's to give
	const auto* abode = registry.TryGet<const Abode>(*store);
	const bool wood = type == ResourceType::Wood;
	const auto held = abode != nullptr ? (wood ? abode->woodAmount : abode->foodAmount) : 0u;
	const auto over =
	    ecs::store_rules::AmountOverMaximum(wood, held, PotInfoOf(wood ? k_PitWoodPile : k_PitFoodPile).maxAmountInPot);
	const auto asked = ecs::store_rules::AskedOfPile(amount, over);
	uint32_t taken = 0;
	if (asked != 0)
	{
		taken = std::min(asked, pot->amount);
		pot->amount -= taken;
		if (taken != 0 && pot->amount == 0)
		{
			PileEmptied(pile, *pot);
		}
	}
	if (taken != 0)
	{
		RemovedFromStore(*store, type, taken, taker);
	}
	// What is still wanted comes from the store's other piles
	if (taken < amount)
	{
		taken += TakeFromPit(*store, type, amount - taken, taker);
	}
	return taken;
}

void ResourceStoreSystem::AnswerDrop(entt::entity store, PlayerNames giver)
{
	auto& registry = Entities();
	const auto* pot = registry.Valid(store) ? registry.TryGet<const Pot>(store) : nullptr;
	const auto* transform = registry.Valid(store) ? registry.TryGet<const Transform>(store) : nullptr;
	const auto gift = guidance::DropGift(pot != nullptr ? std::optional(PotInfoOf(pot->type).resourceType) : std::nullopt);
	if (!gift.has_value() || transform == nullptr || !Locator::guidanceSystem::has_value())
	{
		return;
	}
	Locator::guidanceSystem::value().ResourceDropped(giver, transform->position, *gift);
}

void ResourceStoreSystem::ReportGift(entt::entity store, ResourceType type, PlayerNames giver)
{
	auto& registry = Entities();
	if (const auto structure = registry.AllOf<Pot>(store) ? StoreOf(store) : std::nullopt)
	{
		store = *structure;
	}
	if (!registry.Valid(store) || !Locator::creatureMindSystem::has_value())
	{
		return;
	}
	auto receiver = creature_deeds::Receiver::Other;
	if (registry.AllOf<StoragePit>(store))
	{
		receiver = creature_deeds::Receiver::StoragePit;
	}
	else if (registry.AllOf<Workshop>(store))
	{
		receiver = creature_deeds::Receiver::Workshop;
	}
	else if (IsWorshipSite(store))
	{
		receiver = creature_deeds::Receiver::WorshipSite;
	}
	// The gift is of the giver's own resource when the giver's hand last took it where the giver had the most influence
	bool own = false;
	registry.Each<const Player>([giver, &own](entt::entity, const Player& player) {
		if (player.name == giver)
		{
			own = player.handTookFrom == giver;
		}
	});
	const auto deed = creature_deeds::GiftDeed(
	    {.receiver = receiver, .goingUp = ecs::construction::IsBeingBuilt(store), .resource = type, .ownResource = own},
	    [](uint32_t range) { return Locator::gameRandom::has_value() ? Locator::gameRandom::value().GameRand(range) : 0u; });
	if (deed.has_value())
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Stores: a gift to #{} by player {} shows deed {}", entt::to_integral(store),
		                    static_cast<int>(giver), *deed);
		const auto* transform = registry.TryGet<const Transform>(store);
		Locator::creatureMindSystem::value().PlayerDid(*deed, transform != nullptr ? transform->position : glm::vec3(0.0f),
		                                               store, giver);
	}
}

bool ResourceStoreSystem::TakeObject(entt::entity store, entt::entity object, std::optional<PlayerNames> giver)
{
	auto& registry = Entities();
	if (!registry.Valid(store) || !registry.Valid(object))
	{
		return false;
	}
	return TakeObjectAs(store, object, ResourceOf(object), giver);
}

bool ResourceStoreSystem::TakeObjectAs(entt::entity store, entt::entity object, ObjectResource resource,
                                       std::optional<PlayerNames> giver)
{
	auto& registry = Entities();
	if (!registry.Valid(store) || !registry.Valid(object))
	{
		return false;
	}
	if (resource.type == ResourceType::None || !IsStore(store, resource.type))
	{
		return false;
	}
	const auto* transform = registry.TryGet<const Transform>(object);
	const auto at = transform != nullptr ? transform->position : glm::vec3(0.0f);
	const auto added = AddToStore(store, resource.type, resource.amount, giver, resource.poisoned, at);
	// The giver's creature may see the gift again, as the store took the thing whole
	if (added != 0 && giver.has_value())
	{
		ReportGift(store, resource.type, *giver);
	}
	// The town near a pile that takes the drop can answer the gift to the player here
	if (added != 0 && giver.has_value())
	{
		AnswerDrop(store, *giver);
	}
	// Wood that isn't a pot mulches as it goes in
	if (resource.type == ResourceType::Wood && !registry.AllOf<Pot>(object))
	{
		_mulch = (_mulch + 1) % k_MulchSamples;
		PlayInGame(k_MulchSample + _mulch, at, object);
	}
	ecs::world_objects::LeaveGhost(object);
	ecs::world_objects::Remove(object);
	// A storage pit calls its people to what was put in it. The time of this reaction starts at once, so it ends also
	// when no living thing takes it up.
	if (registry.AllOf<StoragePit>(store) && Locator::reactionSystem::has_value())
	{
		const auto& position = registry.Get<const Transform>(store).position;
		Locator::reactionSystem::value().Create({.initiator = store,
		                                         .type = Reaction::ReactToHandPuttingStuffInStoragePit,
		                                         .player = giver.value_or(PlayerNames::NEUTRAL),
		                                         .position = position,
		                                         .onCast = true});
	}
	return true;
}

bool ResourceStoreSystem::PourAt(ResourceType type, glm::vec3 point, uint32_t amount, bool speedUp, PlayerNames player,
                                 bool poisoned)
{
	if (amount == 0 || (type != ResourceType::Food && type != ResourceType::Wood) || !InMap(point))
	{
		return false;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const glm::vec2 at {point.x, point.z};
	const auto near = [&](entt::entity entity, float multiplier) {
		const auto& transform = registry.Get<const Transform>(entity);
		float radius = piles::RadiusOnGround(HalfExtentOf(registry.Get<const Mesh>(entity)), transform.scale.x);
		// A pile of food reaches as far as it is raised. A pot that is not a pile does not rise.
		if (const auto* pot = registry.TryGet<const Pot>(entity);
		    pot != nullptr && piles::ReachFollowsRise(type, registry.AllOf<ResourcePile>(entity)))
		{
			radius *= piles::ProportionRaised(type, pot->amount, PotInfoOf(pot->type).maxAmountInPot);
		}
		// A worship site is measured from its middle, which stands well out from where the site is set down; everything
		// else from where it stands
		const auto from = IsWorshipSite(entity)
		                      ? ecs::worship_site::CentreOnLand(transform.position, transform.rotation, transform.scale.x)
		                      : glm::vec2(transform.position.x, transform.position.z);
		return piles::WithinReach(at, from, radius, multiplier);
	};

	const auto giver = player != PlayerNames::NEUTRAL ? std::optional(player) : std::nullopt;
	uint32_t left = amount;
	const auto origin = map_coords::CellOf(at);
	for (const auto& step : piles::k_SearchCells)
	{
		if (left == 0)
		{
			break;
		}
		// Everything in the cell, as the cell keeps it: whatever stores this, or is a pile of it, takes what it will
		for (const auto entity : Locator::entitiesMap::value().GetAllInCell(origin + step))
		{
			if (left == 0)
			{
				break;
			}
			// What a hand holds isn't on the land
			if (!registry.Valid(entity) || registry.AllOf<InHand>(entity))
			{
				continue;
			}
			// Anything that stores it (a storage pit, a worship site's food, a building going up's wood, a workshop's
			// wood, a scaffold on a site), but not a store's own piles, which take it as piles do. A pile or a pot of the same
			// resource takes it too, as a handful that the hand put down.
			const auto* pot = registry.TryGet<const Pot>(entity);
			const auto potResource = pot != nullptr ? std::optional(PotInfoOf(pot->type).resourceType) : std::nullopt;
			switch (piles::TakerOfPour(type, potResource, pot == nullptr && IsStore(entity, type)))
			{
			case piles::PourTaker::Store:
				if (near(entity, piles::k_StoreReachMultiplier))
				{
					left -= AddToStore(entity, type, left, giver, poisoned, point);
					// The creature of the giver can see each gift to a store, also when the store takes none of it. A gift
					// to a storage pit thus shows again after the report of the store itself.
					if (giver.has_value())
					{
						ReportGift(entity, type, *giver);
					}
				}
				break;
			case piles::PourTaker::Pot:
				if (near(entity, piles::k_PotReachMultiplier))
				{
					left -= AddToPile(entity, type, left, poisoned);
				}
				break;
			case piles::PourTaker::None:
				break;
			}
		}
	}
	if (left == 0 || IsWater(point))
	{
		return left != amount;
	}

	// What is left makes a new pile, which thuds as it lands
	point.y = LandHeight(at);
	if (NewPile(type, point, left, speedUp, player, poisoned) == entt::null)
	{
		return left != amount;
	}
	// The town near a new pile can answer the gift to the player here
	if (Locator::guidanceSystem::has_value())
	{
		Locator::guidanceSystem::value().ResourceDropped(
		    player, point, type == ResourceType::Food ? guidance::Gift::Food : guidance::Gift::Wood);
	}
	return true;
}

entt::entity ResourceStoreSystem::NewPile(ResourceType type, glm::vec3 point, uint32_t amount, bool speedUp, PlayerNames player,
                                          bool poisoned)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto potType = type == ResourceType::Food ? PotInfo::MagicFood : PotInfo::MagicWood;
	const auto created = ecs::archetypes::PotArchetype::Create(point, 0.0f, potType, static_cast<int32_t>(amount));
	if (created == entt::null)
	{
		return entt::null;
	}
	registry.Get<Transform>(created).scale =
	    glm::vec3(type == ResourceType::Food ? piles::k_MagicFoodScale : piles::k_MagicWoodScale);
	registry.Assign<MagicPile>(created, type, player);
	registry.Get<Pot>(created).poisoned = poisoned;
	Thud(created, type, amount, point);
	// A power-up's food speeds up the people who take from the new pile, and sparkles over it for as long as it lasts
	auto& pile = registry.Get<ResourcePile>(created);
	if (speedUp && type == ResourceType::Food)
	{
		pile.speedUp = true;
		if (Locator::effectRequestSystem::has_value())
		{
			pile.speedUpVisual = Locator::effectRequestSystem::value().Start(
			    {.type = SpotVisualType::PilefoodSpeedup, .position = point, .turns = -1, .owner = created});
		}
	}
	// The people come to look at it: a new free pile always asks for the reaction of its kind
	const auto reaction = PotInfoOf(potType).associatedReaction;
	if (piles::ReactsWhenMade(PotInfoOf(potType).potType, reaction, true) && Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().Create({.initiator = created,
		                                         .type = reaction,
		                                         .player = player,
		                                         .position = point,
		                                         .impressiveValue = PotInfoOf(potType).impressiveValue,
		                                         .power = 1.0f,
		                                         .magicType = MagicType::None,
		                                         .casterCreature = entt::null});
	}
	return created;
}

entt::entity ResourceStoreSystem::MakePile(ResourceType type, glm::vec3 point, uint32_t amount)
{
	if ((type != ResourceType::Food && type != ResourceType::Wood) || amount == 0)
	{
		return entt::null;
	}
	// The pile stands on the land under the point, and belongs to nobody
	point.y = LandHeight(glm::vec2(point.x, point.z));
	return NewPile(type, point, amount, false, PlayerNames::NEUTRAL, false);
}

namespace
{
uint32_t PileHolds(const Pot& pot, ResourceType type)
{
	return PotInfoOf(pot.type).resourceType == type ? pot.amount : 0u;
}

/// A pile of a building site that is still there
Pot* LivePile(entt::entity pile)
{
	auto& registry = Entities();
	return registry.Valid(pile) ? registry.TryGet<Pot>(pile) : nullptr;
}

/// A building going up whose site keeps its wood in six piles: a temple's site taking brought wood
BuildingSite* PiledSite(entt::entity object)
{
	return Entities().AllOf<Temple>(object) ? ecs::construction::BroughtWoodSite(object) : nullptr;
}

/// Any other thing with the fixed mark and a site, going up or being mended, keeps its wood in the site's one pile: its
/// site taking brought wood. A building, a miracle dispenser, a field, a feature, flowers and an animated static are
/// such things. A workshop is not: it keeps all its wood itself, also while it has a site. A rock and a dead tree keep
/// wood in their own way.
BuildingSite* StandardSite(entt::entity object)
{
	auto& registry = Entities();
	const bool fixed = registry.AnyOf<Abode, SpellDispenser>(object) || ecs::fixed_kinds::IsFixedKind(registry, object);
	const bool ownWay = registry.AnyOf<Workshop, DeadTree>(object) || ecs::object_physics::IsRock(object);
	return fixed && !ownWay ? ecs::construction::BroughtWoodSite(object) : nullptr;
}

/// The site that gives or takes a resource for a thing, if the site does it and not the thing:
/// - An abode with a site uses the site only for wood or for any resource. It keeps food itself.
/// - A storage pit never gives through its site. It gives from its own piles.
/// - Any other thing with a site uses the site for all resources.
BuildingSite* UsesSiteFor(entt::entity object, ResourceType type, bool take)
{
	auto* site = StandardSite(object);
	const auto& registry = Entities();
	if (site == nullptr || !registry.AllOf<Abode>(object))
	{
		return site;
	}
	if (take && registry.AllOf<StoragePit>(object))
	{
		return nullptr;
	}
	return type == ResourceType::Wood || type == ResourceType::Any ? site : nullptr;
}

/// The kind of a building's site, for the resources that the site takes and gives
building_site::SiteWoodKind SiteKindOf(entt::entity building)
{
	const auto& registry = Entities();
	if (registry.AllOf<Workshop>(building))
	{
		return building_site::SiteWoodKind::Workshop;
	}
	if (IsWorshipSite(building))
	{
		return building_site::SiteWoodKind::WorshipSite;
	}
	return registry.AllOf<Temple>(building) ? building_site::SiteWoodKind::Temple : building_site::SiteWoodKind::Other;
}

TownResourceTally* TallyOf(entt::entity town)
{
	auto& registry = Entities();
	return town != entt::null && registry.Valid(town) ? registry.TryGet<TownResourceTally>(town) : nullptr;
}

/// The table row of a rock, or of a bonfire, which keeps its wood as a rock does
const GMobileStaticInfo* RockRow(entt::entity object)
{
	const auto* still = Entities().TryGet<const MobileStatic>(object);
	if (still == nullptr || !Locator::infoConstants::has_value() || !ecs::object_physics::IsRock(object))
	{
		return nullptr;
	}
	return &Locator::infoConstants::value().mobileStatic.at(static_cast<size_t>(still->type));
}

float ScaleOf(entt::entity object)
{
	const auto* transform = Entities().TryGet<const Transform>(object);
	return transform != nullptr ? transform->scale.x : 1.0f;
}

/// A rock or a fallen trunk takes a size. One in the map's cells that changes its size comes out of them at its old size
/// and goes in again at its new size.
void SetScale(entt::entity object, float scale)
{
	auto& registry = Entities();
	ecs::thing_map_place::Resize(registry, object, scale);
	registry.SetDirty();
}
} // namespace

uint32_t ResourceStoreSystem::GetResource(entt::entity object, ResourceType type) const
{
	auto& registry = Entities();
	if (!registry.Valid(object))
	{
		return 0;
	}
	if (IsWorshipSite(object))
	{
		const auto* pot = WorshipSitePot(object);
		return pot != nullptr && type == ResourceType::Food ? pot->amount : 0u;
	}
	if (auto* abode = registry.TryGet<Abode>(object))
	{
		// A building keeps a count of each, and nothing of anything else
		return type == ResourceType::Food || type == ResourceType::Wood ? CountOf(*abode, type) : 0u;
	}
	if (const auto* pot = registry.TryGet<const Pot>(object))
	{
		// A pile of a store answers for its store
		if (const auto store = StoreOf(object))
		{
			return GetResource(*store, type);
		}
		return PileHolds(*pot, type);
	}
	if (registry.AllOf<Villager>(object))
	{
		return 0;
	}
	// A temple, built or going up, holds nothing itself
	if (registry.AllOf<Temple>(object))
	{
		return 0;
	}
	// A scaffold holds wood by its value, as much as a store gets for it
	if (registry.AllOf<Scaffold>(object))
	{
		return type == ResourceType::Wood && Locator::infoConstants::has_value()
		           ? ecs::workshop::WoodOfScaffold(ecs::workshop::ValueOfScale(ScaleOf(object)),
		                                           Locator::infoConstants::value().scaffold.woodValue)
		           : 0u;
	}
	// A rock holds wood by its size. No store takes a rock as wood.
	if (const auto* row = RockRow(object))
	{
		return type == ResourceType::Wood ? ecs::store_rules::RockWood(ScaleOf(object), row->woodValue) : 0u;
	}
	const auto resource = ResourceOf(object);
	return resource.type == type ? resource.amount : 0u;
}

uint32_t ResourceStoreSystem::AddResource(entt::entity object, ResourceType type, uint32_t amount, std::optional<glm::vec3> at)
{
	auto& registry = Entities();
	if (!registry.Valid(object))
	{
		return 0;
	}
	if (auto* villager = registry.TryGet<Villager>(object))
	{
		// Food or wood goes into its load, the wood showing as the plain log; it says it took none
		if (type == ResourceType::Food || type == ResourceType::Wood)
		{
			const auto picked = ecs::villager_carry::PickUp(*villager, type, static_cast<int16_t>(amount), 0);
			if (auto* tally = TallyOf(villager->town))
			{
				auto& carried = type == ResourceType::Food ? tally->foodCarried : tally->woodCarried;
				carried += static_cast<float>(picked);
			}
		}
		return 0;
	}
	if (IsWorshipSite(object))
	{
		return AddToWorshipSite(*this, object, type, amount, false);
	}
	if (auto* site = PiledSite(object))
	{
		return AddToSite(object, *site, type, amount, MapPlaceOf(at));
	}
	if (registry.AllOf<Temple>(object))
	{
		return 0;
	}
	// A scaffold gives wood to its site. The site takes only wood. A scaffold with no site takes nothing.
	if (const auto* scaffold = registry.TryGet<const Scaffold>(object))
	{
		return ecs::store_rules::ScaffoldStores(type, registry.Valid(scaffold->site))
		           ? AddResource(scaffold->site, ResourceType::Wood, amount, at)
		           : 0u;
	}
	// A building with a site takes wood, and only wood, into the site's one pile, made for the first wood. An abode
	// with a site keeps the food that it gets, as it does with no site.
	if (auto* site = UsesSiteFor(object, type, false))
	{
		return AddToSite(object, *site, type, amount, MapPlaceOf(at));
	}
	if (auto* abode = registry.TryGet<Abode>(object))
	{
		// A storage pit and a workshop keep what they get in their piles
		if (registry.AnyOf<StoragePit, Workshop>(object))
		{
			return AddToStore(object, type, amount, std::nullopt, false, at);
		}
		if (type != ResourceType::Food && type != ResourceType::Wood)
		{
			return 0;
		}
		CountOf(*abode, type) += amount;
		return amount;
	}
	if (registry.AllOf<Pot>(object))
	{
		if (const auto store = StoreOf(object))
		{
			return AddResource(*store, type, amount, at);
		}
		return AddToPile(object, type, amount, false);
	}
	// A rock or a dead tree that gets wood becomes larger to hold it, up to the largest scale of its table. It gives
	// back the wood it holds now minus the wood it held before. A dead tree uses the wood value of the dead tree row,
	// not the wood value of its tree.
	if (type == ResourceType::Wood && Locator::infoConstants::has_value())
	{
		const auto& info = Locator::infoConstants::value();
		if (const auto* row = RockRow(object))
		{
			const auto held = ecs::store_rules::RockWood(ScaleOf(object), row->woodValue);
			const float scale = ecs::store_rules::ScaleAfterAddingWood(held, amount, row->woodValue, row->maxScale);
			SetScale(object, scale);
			return ecs::store_rules::RockWood(scale, row->woodValue) - held;
		}
		if (const auto* dead = registry.TryGet<const DeadTree>(object))
		{
			const auto treeWood = info.tree.at(static_cast<size_t>(dead->type)).woodValue;
			const auto& row = info.mobileStatic.at(static_cast<size_t>(MobileStaticInfo::DeadTree));
			const auto held = ecs::store_rules::DeadTreeWood(ScaleOf(object), treeWood, dead->woodMultiplier);
			const float scale = ecs::store_rules::ScaleAfterAddingWood(held, amount, row.woodValue, row.maxScale);
			SetScale(object, scale);
			return ecs::store_rules::DeadTreeWood(scale, treeWood, dead->woodMultiplier) - held;
		}
	}
	return 0;
}

uint32_t ResourceStoreSystem::RemoveResource(entt::entity object, ResourceType type, uint32_t amount)
{
	auto& registry = Entities();
	if (!registry.Valid(object))
	{
		return 0;
	}
	if (IsWorshipSite(object))
	{
		return TakeFromWorshipSite(object, type, amount);
	}
	if (auto* site = PiledSite(object))
	{
		return TakeFromSite(object, *site, type, amount, std::nullopt);
	}
	if (registry.AllOf<Temple>(object))
	{
		return 0;
	}
	// A building with a site gives wood from the site's one pile. An abode with a site gives food from its own count. A
	// storage pit gives food and wood from its own piles, also when it has a site.
	if (auto* site = UsesSiteFor(object, type, true))
	{
		return TakeFromSite(object, *site, type, amount, std::nullopt);
	}
	if (auto* abode = registry.TryGet<Abode>(object))
	{
		if (registry.AllOf<StoragePit>(object))
		{
			return type == ResourceType::Food || type == ResourceType::Wood ? TakeFromPit(object, type, amount, std::nullopt)
			                                                                : 0u;
		}
		if (registry.AllOf<Workshop>(object))
		{
			return type == ResourceType::Food || type == ResourceType::Wood
			           ? TakeFromWorkshop(object, type, amount, std::nullopt)
			           : 0u;
		}
		if (type != ResourceType::Food && type != ResourceType::Wood)
		{
			return 0;
		}
		auto& count = CountOf(*abode, type);
		const auto removed = std::min(count, amount);
		count -= removed;
		return removed;
	}
	if (registry.AllOf<Pot>(object))
	{
		// A pile a building's site keeps its wood in gives it up as the site gives wood
		return TakeFromPile(object, type, amount, std::nullopt, std::nullopt);
	}
	if (auto* dead = registry.TryGet<DeadTree>(object))
	{
		// A fallen trunk gives its wood: used up it goes, else it shrinks to what is left. Asked for anything else, it
		// holds none, so it goes and gives nothing.
		const auto woodValue = Locator::infoConstants::value().tree.at(static_cast<size_t>(dead->type)).woodValue;
		const auto take =
		    ecs::villager_work::TakeFromFallenTree(GetResource(object, type), amount, woodValue, dead->woodMultiplier);
		if (!take.scale.has_value())
		{
			ecs::world_objects::Remove(object);
			registry.SetLayoutDirty();
			return take.taken;
		}
		SetScale(object, *take.scale);
		return take.taken;
	}
	if (registry.AllOf<BigForest>(object))
	{
		return type == ResourceType::Wood && Locator::forestSystem::has_value()
		           ? Locator::forestSystem::value().TakeBigForestWood(object, amount)
		           : 0u;
	}
	// A rock gives wood as a fallen trunk does, and its life goes down with its scale. Asked for anything else, it holds
	// none, so it goes and gives nothing.
	if (const auto* row = RockRow(object))
	{
		const auto take = ecs::store_rules::TakeFromRock(GetResource(object, type), amount, row->woodValue,
		                                                 ecs::world_objects::LifeOf(object), ScaleOf(object));
		if (!take.scale.has_value())
		{
			ecs::world_objects::Remove(object);
			registry.SetLayoutDirty();
			return take.taken;
		}
		ecs::world_objects::SetLife(object, take.life);
		SetScale(object, *take.scale);
		return take.taken;
	}
	// A fish farm gives food from its fish, all that is asked while it has that much, else the whole fish left. It gives
	// no wood.
	if (registry.AllOf<FishFarm>(object))
	{
		return type == ResourceType::Food && Locator::fishFarmSystem::has_value()
		           ? Locator::fishFarmSystem::value().TakeFish(object, amount)
		           : 0u;
	}
	return 0;
}

uint32_t ResourceStoreSystem::AddToSite(entt::entity building, BuildingSite& site, ResourceType type, uint32_t amount,
                                        std::optional<map_coords::MapCoords> at)
{
	auto& registry = Entities();
	const auto kind = SiteKindOf(building);
	if (!building_site::SiteTakesIn(kind, type, at.has_value()))
	{
		return 0;
	}
	// A workshop's site gives the resource to the workshop, which keeps wood on its wood pile. The town does not count
	// it.
	if (kind == building_site::SiteWoodKind::Workshop)
	{
		return AddToStore(building, type, amount, std::nullopt, false, std::nullopt);
	}
	// A worship site's site keeps the wood in its one pile, made for the first wood brought
	if (kind == building_site::SiteWoodKind::WorshipSite)
	{
		ecs::construction::MakeSitePiles(building, site);
		const auto pile = site.piles.front();
		return registry.Valid(pile) ? AddToPile(pile, type, amount, false) : 0u;
	}
	uint32_t added = 0;
	if (kind == building_site::SiteWoodKind::Temple)
	{
		// A temple's site puts it on its pile nearest where it is brought, making its piles again if none is left. The
		// pile takes all resources as wood.
		auto pile = NearestSitePile(site, *at);
		if (pile == entt::null)
		{
			ecs::construction::MakeSitePiles(building, site);
			pile = NearestSitePile(site, *at);
		}
		if (pile != entt::null)
		{
			added = AddToPile(pile, type, amount, false);
		}
	}
	else
	{
		// All other sites take wood into the one pile, made for the first wood
		ecs::construction::MakeSitePiles(building, site);
		if (LivePile(site.piles.front()) != nullptr)
		{
			added = AddToPile(site.piles.front(), type, amount, false);
		}
	}
	if (auto* tally = TallyOf(ecs::construction::TownOfSite(building)))
	{
		tally->woodAtSites = building_site::WoodAtSitesAfter(tally->woodAtSites, kind, added, 0);
	}
	return added;
}

uint32_t ResourceStoreSystem::TakeFromSite(entt::entity building, BuildingSite& site, ResourceType type, uint32_t amount,
                                           std::optional<glm::vec3> handPoint)
{
	const auto kind = SiteKindOf(building);
	if (!building_site::SiteGivesOut(kind, type, handPoint.has_value()))
	{
		return 0;
	}
	// A workshop's site takes the resource from the workshop
	if (kind == building_site::SiteWoodKind::Workshop)
	{
		return TakeFromWorkshop(building, type, amount, std::nullopt);
	}
	// A worship site's site gives from its one pile
	if (kind == building_site::SiteWoodKind::WorshipSite)
	{
		auto* pot = LivePile(site.piles.front());
		if (pot == nullptr)
		{
			return 0;
		}
		const auto taken = std::min(amount, pot->amount);
		pot->amount -= taken;
		return taken;
	}
	if (kind == building_site::SiteWoodKind::Temple && handPoint.has_value())
	{
		// A hand takes only wood, from the pile nearest the point of the hand. The town counts that much less wood at its
		// sites. An emptied pile stays where it is.
		uint32_t removed = 0;
		const auto pile = NearestSitePile(site, map_coords::FromMetres({handPoint->x, handPoint->z}));
		if (auto* pot = LivePile(pile))
		{
			removed = std::min(amount, pot->amount);
			pot->amount -= removed;
			if (pot->amount == 0)
			{
				PileEmptied(pile, *pot);
			}
		}
		if (auto* tally = TallyOf(ecs::construction::TownOfSite(building)))
		{
			tally->woodAtSites =
			    building_site::WoodAtSitesAfter(tally->woodAtSites, building_site::SiteWoodKind::Other, 0, removed);
		}
		return removed;
	}
	if (kind == building_site::SiteWoodKind::Temple)
	{
		// Its piles in turn, each giving what it has, whatever resource is asked for. An emptied pile stays where it is.
		uint32_t removed = 0;
		for (const auto pile : site.piles)
		{
			if (amount == 0)
			{
				break;
			}
			if (auto* pot = LivePile(pile))
			{
				const auto taken = std::min(amount, pot->amount);
				pot->amount -= taken;
				if (pot->amount == 0)
				{
					PileEmptied(pile, *pot);
				}
				removed += taken;
				amount -= taken;
			}
		}
		return removed;
	}
	// All other sites give wood from the one pile, and the town counts that much less wood at its sites
	uint32_t removed = 0;
	if (auto* pot = LivePile(site.piles.front()))
	{
		removed = std::min(amount, pot->amount);
		pot->amount -= removed;
		if (pot->amount == 0)
		{
			PileEmptied(site.piles.front(), *pot);
		}
	}
	if (auto* tally = TallyOf(ecs::construction::TownOfSite(building)))
	{
		tally->woodAtSites =
		    building_site::WoodAtSitesAfter(tally->woodAtSites, building_site::SiteWoodKind::Other, 0, removed);
	}
	return removed;
}

uint32_t ResourceStoreSystem::AddToTownsSite(entt::entity building, entt::entity town, ResourceType type, uint32_t amount,
                                             std::optional<map_coords::MapCoords> at)
{
	auto* site = ecs::construction::SiteOf(town, building);
	return site != nullptr ? AddToSite(building, *site, type, amount, at) : 0u;
}

uint32_t ResourceStoreSystem::RemoveFromTownsSite(entt::entity building, entt::entity town, ResourceType type, uint32_t amount)
{
	auto* site = ecs::construction::SiteOf(town, building);
	return site != nullptr ? TakeFromSite(building, *site, type, amount, std::nullopt) : 0u;
}

void ResourceStoreSystem::StoreStopsWorking(entt::entity store)
{
	auto& registry = Entities();
	const auto* pit = registry.TryGet<const StoragePit>(store);
	if (pit == nullptr || !Locator::reactionSystem::has_value())
	{
		return;
	}
	auto& reactions = Locator::reactionSystem::value();
	const auto player = ecs::world_objects::PlayerOf(store).value_or(PlayerNames::NEUTRAL);
	for (const auto pile : PitPiles(*pit))
	{
		const auto& pot = registry.Get<const Pot>(pile);
		const auto reaction = PotInfoOf(pot.type).associatedReaction;
		const auto* transform = registry.TryGet<const Transform>(pile);
		if (transform != nullptr && piles::CallsWhenStoreStops(pot.amount, reaction) && !reactions.HasReaction(pile))
		{
			reactions.Create({.initiator = pile, .type = reaction, .player = player, .position = transform->position});
		}
	}
}

void ResourceStoreSystem::StoreWorksAgain(entt::entity store)
{
	auto& registry = Entities();
	const auto* pit = registry.TryGet<const StoragePit>(store);
	if (pit == nullptr || !Locator::reactionSystem::has_value())
	{
		return;
	}
	for (const auto pile : PitPiles(*pit))
	{
		const auto reaction = PotInfoOf(registry.Get<const Pot>(pile).type).associatedReaction;
		if (reaction != Reaction::None)
		{
			Locator::reactionSystem::value().RemoveFrom(pile, reaction);
		}
	}
}
