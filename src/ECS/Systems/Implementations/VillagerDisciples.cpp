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

#include "VillagerDisciples.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <PackFile.h>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/L3DMesh.h"
#include "3D/MapCoords.h"
#include "Camera/Camera.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/IntegerSteps.h"
#include "Creature/CreatureDeeds.h"
#include "ECS/AbodeKnock.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/Components/DetailMeshes.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/Graveyard.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/HiddenByState.h"
#include "ECS/Components/HighDetail.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Sprite.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerDeath.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/CreatureCarried.h"
#include "ECS/DiscipleGlowDraw.h"
#include "ECS/DiscipleRules.h"
#include "ECS/DiscipleSymbol.h"
#include "ECS/DiscipleWorkRules.h"
#include "ECS/DrawnPlace.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/FixedKinds.h"
#include "ECS/GameEndConditions.h"
#include "ECS/HandPlayer.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/AbodeKnockSystemInterface.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/FieldSystemInterface.h"
#include "ECS/Systems/GameEndSystemInterface.h"
#include "ECS/Systems/GuidanceSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpSpeechSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownCensus.h"
#include "ECS/VillagerAge.h"
#include "ECS/WorldObjects.h"
#include "Graphics/MeshDetail.h"
#include "Graphics/Texture2D.h"
#include "Graphics/ZSort.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MapSpiral.h"
#include "Magic/VillagerReactionRules.h"
#include "ObjectMeasures.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/HelpSpeech.h"
#include "Sound/SoundRequestInterface.h"
#include "VillagerAnimate.h"
#include "VillagerBreeding.h"
#include "VillagerBuild.h"
#include "VillagerDiscipleWork.h"
#include "VillagerFarmer.h"
#include "VillagerFisherman.h"
#include "VillagerForester.h"
#include "VillagerHome.h"
#include "VillagerPhysics.h"
#include "VillagerReactions.h"
#include "Windowing/WindowingInterface.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
namespace villager_disciple = openblack::ecs::villager_disciple;

namespace
{
using enum VillagerDisciple;

/// The guidance's line for a new disciple is played at this volume, at its own pitch
constexpr uint32_t k_MadeVolume = 85;
constexpr uint32_t k_MadePitch = 100;
/// The glow is drawn from the smoke sheet, its puffs eight to a row, the first fifteen played through in half a second
constexpr auto k_GlowSheet = entt::hashed_string("raw/smoke");
constexpr auto k_GlowSheetAlpha = entt::hashed_string("raw/smokea");
constexpr uint32_t k_GlowFrames = 15;
constexpr uint32_t k_GlowCycleMs = 500;
/// Half-bright orange, added to what is behind
constexpr glm::vec4 k_GlowTint {193.0f / 255.0f, 129.0f / 255.0f, 25.0f / 255.0f, 128.0f / 255.0f};
/// The symbol is drawn in yellow (0xFFFFFF00), whatever the player
constexpr glm::vec4 k_SymbolTint {1.0f, 1.0f, 0.0f, 1.0f};
/// The symbols are drawn from the leash sheet, eight to a row, as they are
constexpr auto k_SymbolSheet = entt::hashed_string("raw/leash");
constexpr auto k_SymbolSheetAlpha = entt::hashed_string("raw/leasha");
constexpr float k_SheetCells = 8.0f;
/// The symbol stands two and a half of the villager's sizes over its glow, as wide on the screen wherever it is
constexpr float k_SymbolRise = 2.5f;
/// No sprite is drawn smaller than this
constexpr float k_LeastSpriteSize = 0.0001f;

ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

entt::entity EntityOf(LivingAction& action)
{
	return Entities().ToEntity(action);
}

void SetTopState(LivingAction& action, VillagerStates state)
{
	Locator::livingActionSystem::value().VillagerSetState(action, LivingAction::Index::Top, state, false);
}

std::optional<entt::entity> ValidTown(entt::entity town)
{
	const auto& registry = Entities();
	if (town != entt::null && registry.Valid(town) && registry.AllOf<Town>(town))
	{
		return town;
	}
	return std::nullopt;
}

std::optional<entt::entity> TownById(uint32_t id)
{
	const auto town = ecs::town_census::TownByNumber(Entities(), id);
	return town != entt::null ? std::optional(town) : std::nullopt;
}

std::optional<entt::entity> TownOfVillager(entt::entity villager)
{
	const auto* person = Entities().TryGet<const Villager>(villager);
	return person != nullptr ? ValidTown(person->town) : std::nullopt;
}

/// The town a thing belongs to, if it belongs to one. A worship site, the temple and the other things with the fixed
/// mark that are not buildings of a town belong to no town.
std::optional<entt::entity> TownOfThing(entt::entity thing)
{
	const auto& registry = Entities();
	if (const auto* field = registry.TryGet<const Field>(thing))
	{
		return field->town >= 0 ? TownById(static_cast<uint32_t>(field->town)) : std::nullopt;
	}
	if (const auto* abode = registry.TryGet<const Abode>(thing))
	{
		return TownById(abode->townId);
	}
	if (const auto* farm = registry.TryGet<const FishFarm>(thing))
	{
		return ValidTown(farm->town);
	}
	if (const auto* dispenser = registry.TryGet<const SpellDispenser>(thing))
	{
		return ValidTown(dispenser->town);
	}
	if (registry.AllOf<Villager>(thing))
	{
		return TownOfVillager(thing);
	}
	return std::nullopt;
}

glm::vec3 PositionOf(entt::entity entity)
{
	return Entities().Get<const Transform>(entity).position;
}

/// Where a thing is, as the map keeps it, with no height above the land
map_coords::MapCoords MapPlaceOf(entt::entity entity)
{
	return ecs::thing_map_place::Of(Entities(), entity);
}

const GVillagerInfo* VillagerInfoOf(const Villager& villager)
{
	if (!Locator::infoConstants::has_value())
	{
		return nullptr;
	}
	const auto& infos = Locator::infoConstants::value().villager;
	const auto row = static_cast<size_t>(RowOf(villager, GVillagerInfo::Find));
	return row < infos.size() ? &infos.at(row) : nullptr;
}

bool IsSexuallyActive(const Villager& villager)
{
	const auto* info = VillagerInfoOf(villager);
	if (info == nullptr)
	{
		return false;
	}
	const auto age = villager_age::AgeNow(villager);
	return info->startHavingSexAge <= age && age < info->stopHavingSexAge;
}

/// About its life: neither dead nor dying
bool IsFunctionalVillager(entt::entity villager)
{
	const auto& registry = Entities();
	const auto* person = registry.TryGet<const Villager>(villager);
	return person != nullptr && person->life > 0.0f && !registry.AllOf<VillagerDeath>(villager);
}

bool IsBuilt(entt::entity thing)
{
	const auto* progress = Entities().TryGet<const BuildProgress>(thing);
	return progress == nullptr || progress->built >= 1.0f;
}

bool IsRepaired(entt::entity thing)
{
	return world_objects::LifeOf(thing) >= 1.0f;
}

/// The table row of a thing that sets how much it draws a held villager
const GObjectInfo* InteractRowOf(entt::entity thing)
{
	const auto& registry = Entities();
	const auto& info = Locator::infoConstants::value();
	// An altar has the row of its worship site
	if (const auto* altar = registry.TryGet<const WorshipAltar>(thing))
	{
		const auto* site = registry.Valid(altar->site) ? registry.TryGet<const WorshipSite>(altar->site) : nullptr;
		const auto row = site != nullptr ? static_cast<size_t>(site->tribe) : info.worshipSite.size();
		return row < info.worshipSite.size() ? &info.worshipSite.at(row) : nullptr;
	}
	// A teleport stone has its row in the table of static things, and a town's flag has the row of the prayer site
	if (registry.AllOf<TeleportStone>(thing))
	{
		return &info.mobileStatic.at(static_cast<size_t>(MobileStaticInfo::Teleport));
	}
	if (registry.AllOf<TownDesireFlag>(thing))
	{
		return &info.prayerSite;
	}
	return world_objects::EffectInfoOf(thing);
}

/// How much a kind of thing draws villagers: the value of its row, also for a kind that offers no work. None for a thing
/// with no row.
std::optional<float> KindDesire(entt::entity thing)
{
	if (!Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto* row = InteractRowOf(thing);
	return row != nullptr ? std::optional(float {row->villagerInteractDesire}) : std::nullopt;
}

/// The player of a thing with the fixed mark: an altar is its worship site's, a teleport stone its miracle's
std::optional<PlayerNames> FixedOwnerOf(entt::entity thing)
{
	const auto& registry = Entities();
	if (const auto* altar = registry.TryGet<const WorshipAltar>(thing))
	{
		const auto* site = registry.Valid(altar->site) ? registry.TryGet<const WorshipSite>(altar->site) : nullptr;
		return site != nullptr ? site->player : PlayerNames::NEUTRAL;
	}
	if (const auto* stone = registry.TryGet<const TeleportStone>(thing))
	{
		return stone->player;
	}
	return world_objects::PlayerOf(thing);
}

/// The adults living in a home
int64_t AdultsIn(entt::entity abode)
{
	int64_t adults = 0;
	for (const auto person : Entities().Get<const Abode>(abode).inhabitants)
	{
		const auto* villager = Entities().TryGet<const Villager>(person);
		if (villager != nullptr && villager->lifeStage == Villager::LifeStage::Adult)
		{
			++adults;
		}
	}
	return adults;
}

/// A house's room for another adult, as its people over its places for adults
bool HasRoomForAdults(entt::entity abode)
{
	const auto* info = world_objects::AbodeInfoOf(abode);
	if (info == nullptr || info->maxVillagersInAbode == 0)
	{
		return false;
	}
	return static_cast<float>(AdultsIn(abode)) / static_cast<float>(info->maxVillagersInAbode) < 1.0f;
}

/// Room in a town for another villager: room for adults left in its built homes, or below the size a town without
/// homes is allowed when it has none
bool TownHasRoom(entt::entity town)
{
	return Locator::townSystem::has_value() && Locator::townSystem::value().HasRoomForNewcomer(town);
}

/// What the choice reads of a thing held near
disciple::NearFacts NearFactsOf(entt::entity thing, entt::entity held)
{
	const auto& registry = Entities();
	disciple::NearFacts facts;
	const auto town = TownOfThing(thing);
	const auto heldTown = TownOfVillager(held);
	facts.hasTown = town.has_value();
	facts.townHabitable = !town.has_value() || !registry.Get<const Town>(*town).uninhabitable;
	facts.heldVillagersTown = town == heldTown;
	facts.owner = town.has_value() ? std::optional(registry.Get<const Town>(*town).owner) : std::nullopt;
	// A field is a building of its town too, but farmed rather than lived in
	if (registry.AllOf<Field>(thing))
	{
		facts.kind = disciple::NearKind::Field;
		facts.built = IsBuilt(thing);
		return facts;
	}
	if (const auto* abode = registry.TryGet<const Abode>(thing))
	{
		facts.built = IsBuilt(thing);
		facts.repaired = IsRepaired(thing);
		facts.functional = villager_home::IsFunctional(thing);
		switch (abode->type)
		{
		case AbodeNumber::StoragePit:
			facts.kind = disciple::NearKind::StoragePit;
			break;
		case AbodeNumber::TownCentre:
			facts.kind = disciple::NearKind::TownCentre;
			facts.townHasRoom = town.has_value() && TownHasRoom(*town);
			break;
		case AbodeNumber::Workshop:
			facts.kind = disciple::NearKind::Workshop;
			break;
		default:
		{
			const auto* info = world_objects::AbodeInfoOf(thing);
			const bool house = info != nullptr && info->maxVillagersInAbode > 0;
			facts.kind = house ? disciple::NearKind::House : disciple::NearKind::Building;
			facts.roomForAdults = house && HasRoomForAdults(thing);
			const auto* person = registry.TryGet<const Villager>(held);
			facts.heldVillagersHome = person != nullptr && person->abode == thing;
			break;
		}
		}
		return facts;
	}
	// A miracle dispenser is a building of its town with no room for people
	if (registry.AllOf<SpellDispenser>(thing))
	{
		facts.kind = disciple::NearKind::Building;
		facts.built = IsBuilt(thing);
		facts.repaired = IsRepaired(thing);
		facts.functional = villager_home::IsFunctional(thing);
		return facts;
	}
	if (const auto* site = registry.TryGet<const WorshipSite>(thing))
	{
		facts.kind = disciple::NearKind::WorshipSite;
		facts.owner = site->player;
		facts.built = IsBuilt(thing);
		facts.repaired = IsRepaired(thing);
		facts.heldVillagersWorshipSite = heldTown.has_value() && registry.Get<const Town>(*heldTown).worshipSite == thing;
		return facts;
	}
	if (registry.AllOf<FishFarm>(thing))
	{
		facts.kind = disciple::NearKind::FishFarm;
		return facts;
	}
	if (registry.AllOf<BigForest>(thing))
	{
		facts.kind = disciple::NearKind::Forest;
		return facts;
	}
	if (registry.AllOf<Tree>(thing))
	{
		facts.kind = disciple::NearKind::Tree;
		return facts;
	}
	if (const auto* other = registry.TryGet<const Villager>(thing))
	{
		facts.kind = disciple::NearKind::Villager;
		facts.villagerFunctional = IsFunctionalVillager(thing);
		facts.villagerSexuallyActive = IsSexuallyActive(*other);
		facts.villagerMale = other->sex == Villager::Sex::MALE;
		return facts;
	}
	// Another thing with the fixed mark has no town. Its player's villager builds it up or mends it.
	if (fixed_kinds::IsFixedKind(registry, thing))
	{
		facts.kind = disciple::NearKind::Building;
		facts.hasTown = false;
		facts.townHabitable = true;
		facts.owner = FixedOwnerOf(thing);
		facts.built = true;
		facts.repaired = construction::IsBuiltAndRepaired(thing);
		return facts;
	}
	facts.kind = disciple::NearKind::Other;
	return facts;
}

/// What the choice reads of the held villager and the hand
disciple::HeldFacts HeldFactsOf(entt::entity villager, std::optional<PlayerNames> hand)
{
	const auto& registry = Entities();
	const auto& person = registry.Get<const Villager>(villager);
	const auto town = TownOfVillager(villager);
	const auto* footballer = registry.TryGet<const Footballer>(villager);
	return {
	    .hand = hand,
	    .villager = town.has_value() ? std::optional(registry.Get<const Town>(*town).owner) : std::nullopt,
	    .sexuallyActive = IsSexuallyActive(person),
	    .male = person.sex == Villager::Sex::MALE,
	    .child = person.lifeStage == Villager::LifeStage::Child,
	    .otherwiseRefused = disciple::RefusesWork({
	        .scriptControlled = registry.AllOf<ScriptControlled>(villager),
	        .notAlive = !IsFunctionalVillager(villager),
	        .skeleton = registry.AllOf<WalkingSkeleton>(villager),
	        .inFootballMatch = footballer != nullptr && footballer->inMatch,
	    }),
	};
}

/// The things about a villager worth looking at, the most interesting first: those of its kinds that offer work, in the
/// nine map cells round it
std::vector<entt::entity> ThingsNear(entt::entity villager)
{
	std::vector<entt::entity> found;
	std::vector<float> interests;
	if (!Locator::entitiesMap::has_value())
	{
		return found;
	}
	const auto& registry = Entities();
	const auto position = PositionOf(villager);
	// The map's cells don't keep the fish farms, which are few: each is looked at with the things of its cell
	std::vector<std::pair<glm::ivec2, entt::entity>> farms;
	registry.Each<const FishFarm, const Transform>([&farms](entt::entity farm, const FishFarm&, const Transform& transform) {
		farms.emplace_back(map_coords::CellOf(transform.position), farm);
	});
	for (const auto& cell : magic::SpiralCells(map_coords::CellOf(position), disciple::k_CellsSearched))
	{
		auto inCell = Locator::entitiesMap::value().GetAllInCell(cell);
		for (const auto& [farmCell, farm] : farms)
		{
			if (farmCell == cell)
			{
				inCell.insert(inCell.begin(), farm);
			}
		}
		for (const auto thing : inCell)
		{
			if (thing == villager || !registry.Valid(thing) || std::ranges::find(found, thing) != found.end())
			{
				continue;
			}
			// Only things that are about count
			if (registry.AllOf<Villager>(thing) && !IsFunctionalVillager(thing))
			{
				continue;
			}
			const auto desire = KindDesire(thing);
			const auto* transform = registry.TryGet<const Transform>(thing);
			if (!desire.has_value() || transform == nullptr)
			{
				continue;
			}
			// The thing measures the gap: a worship site measures from its middle, not from where it stands
			const float gap = systems::object_measures::DistanceFromObject(registry, thing, villager);
			found.push_back(thing);
			interests.push_back(disciple::Interest(gap, *desire));
		}
	}
	std::vector<entt::entity> ordered;
	for (const auto index : disciple::OrderByInterest(interests))
	{
		ordered.push_back(found.at(index));
	}
	return ordered;
}

/// A villager that a player holds over a house of a town of that player shows the town's read-out of its people
void ShowReadoutIfOverHouse(entt::entity thing, entt::entity villager, PlayerNames holder)
{
	const auto& registry = Entities();
	const auto* abode = registry.TryGet<const Abode>(thing);
	const auto* info = abode != nullptr ? world_objects::AbodeInfoOf(thing) : nullptr;
	if (info == nullptr || !Locator::abodeKnockSystem::has_value())
	{
		return;
	}
	const auto town = TownById(abode->townId);
	const auto* townData = town.has_value() ? &registry.Get<const Town>(*town) : nullptr;
	const auto house = ecs::abode_knock::HouseNearHeld {
	    .places = info->maxVillagersInAbode,
	    .distance = gutils::GetDistanceInMetres(MapPlaceOf(thing), MapPlaceOf(villager)),
	    .radius = systems::object_measures::TwoDRadius(registry, thing),
	    .hasTown = townData != nullptr,
	    .uninhabitable = townData != nullptr && townData->uninhabitable,
	    .townOfHolder = townData != nullptr && townData->owner == holder,
	};
	if (ecs::abode_knock::HeldVillagerShowsReadout(house))
	{
		Locator::abodeKnockSystem::value().ShowReadout(*town);
	}
}

/// The player of this computer, who hears the guidance about the disciples that its hand makes
std::optional<PlayerNames> OwnPlayer()
{
	if (!Locator::playerSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
}

/// The player whose hand holds a villager, none when no hand holds it
std::optional<PlayerNames> HolderOf(entt::entity villager)
{
	const auto& registry = Entities();
	const auto* held = registry.TryGet<const InHand>(villager);
	return held != nullptr ? std::optional(ecs::HandPlayer(registry, held->hand)) : std::nullopt;
}

/// Making a disciple moves the player's alignment by what its town wants of the work
/// The player's creature may see the disciple that the player made as a deed to copy
void ShowDiscipleToCreature(entt::entity villager, PlayerNames player, VillagerDisciple type)
{
	const auto deed = creature_deeds::DiscipleDeed(type);
	const auto* transform = Entities().TryGet<const Transform>(villager);
	if (deed.has_value() && transform != nullptr && Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().PlayerDid(*deed, transform->position, villager, player);
	}
}

void ConsiderAlignment(entt::entity villager, PlayerNames player, VillagerDisciple type)
{
	const auto town = TownOfVillager(villager);
	const auto kind = disciple::KindOf(type);
	if (!town.has_value() || !Locator::infoConstants::has_value() || !Locator::alignmentSystem::has_value())
	{
		return;
	}
	std::optional<float> desire;
	if (kind.desire.has_value() && Locator::townDesireSystem::has_value())
	{
		desire = Locator::townDesireSystem::value().GetDesire(*town, *kind.desire);
	}
	const auto& info = Locator::infoConstants::value().town;
	const float change = disciple::AlignmentForMaking(desire, info.consideredEvilIfMakingDisciplesAndDesireIsLessThan,
	                                                  info.consideredGoodIfMakingDisciplesAndDesireIsGreaterThan,
	                                                  info.alignmentChangePerDisciple);
	auto& alignment = Locator::alignmentSystem::value();
	const float damped = disciple::DampedAlignment(alignment.GetPlayerAlignment(player), change);
	alignment.AddToHistory(player, AlignmentCause::Villager, damped);
	alignment.AddPendingAlignment(player, damped);
}

/// Walks up to a thing, unless already near its edge, and looks at it
void SetupInspectObject(LivingAction& action, entt::entity thing)
{
	const auto villager = EntityOf(action);
	auto& registry = Entities();
	registry.AssignOrReplace<DiscipleInspect>(villager, DiscipleInspect {.thing = thing});
	// The villager looks at a worship site from its middle, but with the radius of its model. The distance is between
	// the map positions of the villager and the point.
	const auto there = systems::object_measures::InspectPlace(registry, thing);
	const auto here = ecs::thing_map_place::Of(registry, villager);
	const float radius = systems::object_measures::TwoDRadius(registry, thing);
	if (gutils::GetDistanceInMetres(here, there) - radius > disciple::k_InspectReach)
	{
		const auto goal =
		    disciple::InspectGoal(there, here, radius + disciple::k_InspectReach, [](const map_coords::MapCoords& at) {
			    return Locator::terrainSystem::has_value() ? map_coords::GroundAt(Locator::terrainSystem::value(), at) : 0.0f;
		    });
		villager_home::SetupMoveTo(action, goal, VillagerStates::InspectObject);
		return;
	}
	SetTopState(action, VillagerStates::InspectObject);
}

/// Where an idle disciple waits by a town, none for no town: a step from the map position of the village centre, on the
/// side of the disciple, or the map position of the town when it has no village centre
std::optional<map_coords::MapCoords> WaitPosition(entt::entity villager, std::optional<entt::entity> town)
{
	if (!town.has_value())
	{
		return std::nullopt;
	}
	auto& registry = Entities();
	for (const auto abode : registry.Get<const Town>(*town).abodes)
	{
		const auto* building = registry.Valid(abode) ? registry.TryGet<const Abode>(abode) : nullptr;
		if (building == nullptr || building->type != AbodeNumber::TownCentre)
		{
			continue;
		}
		const auto centre = ecs::thing_map_place::Of(registry, abode);
		const auto step =
		    disciple::WaitStepFromCentre(gutils::Get3DAngleFromXZ(centre, ecs::thing_map_place::Of(registry, villager)),
		                                 systems::object_measures::TwoDRadius(registry, abode),
		                                 [](float limit) { return Locator::gameRandom::value().GameFloatRand(limit); });
		return centre + gutils::GetPosFromAngle(step.radians, step.metres);
	}
	return ecs::thing_map_place::Of(registry, *town);
}

/// A farmer goes to its town's best field; if that field has grown and it still carries a load of food, it takes the
/// load to the store first
bool FarmerSetsAboutWork(LivingAction& action)
{
	const auto best = villager_farmer::FindBestField(action);
	if (!best.has_value())
	{
		return false;
	}
	const auto& person = Entities().Get<const Villager>(EntityOf(action));
	const auto& info = Locator::infoConstants::value().villager.at(static_cast<size_t>(RowOf(person, GVillagerInfo::Find)));
	if (Locator::fieldSystem::value().GetActivity(best->field) == field_crop::Activity::Grown &&
	    static_cast<int32_t>(person.foodHeld) > static_cast<int32_t>(static_cast<int16_t>(info.minFoodToShowGraphic)))
	{
		SetTopState(action, VillagerStates::GotoStoragePitForDropOff);
		return true;
	}
	return villager_farmer::VillagerBecomesFarmer(action, best->field) == 1;
}

/// The disciple's own work, when there is some to be had now
bool SetAboutWork(LivingAction& action, VillagerDisciple type)
{
	switch (type)
	{
	case Builder:
		return villager_build::CheckNeededForBuilding(action) == 1;
	case ChangeHouse:
	{
		// It stops being a disciple as it sets about moving into the building nearest it, or failing that the
		// building's town, then goes to its new home
		const auto villager = EntityOf(action);
		const auto before = world_objects::PlayerOf(villager);
		villager_disciple::SetType(villager, None);
		auto& towns = Locator::townSystem::value();
		if (!towns.MoveInByBuilding(towns.NearestBuilding(MapPlaceOf(villager)), villager))
		{
			return false;
		}
		SetTopState(action, VillagerStates::GoHomeAndChange);
		// In a network game, a villager that moved to the town of another player counts as converted by the new player
		if (const auto after = world_objects::PlayerOf(villager); after != before && Locator::gameEndSystem::has_value())
		{
			Locator::gameEndSystem::value().AddToCondition(after, game_end::Condition::VillagersConverted, 1);
		}
		return true;
	}
	case FromVortex:
		SetTopState(action, VillagerStates::ScriptInCrowd);
		villager_disciple::SetType(EntityOf(action), None);
		return true;
	case Forester:
		return villager_forester::CheckSatisfyWoodDesire(action) == 1;
	case Fisherman:
		return villager_fisherman::FishermanLookForWater(action) == 1;
	case Farmer:
		return FarmerSetsAboutWork(action);
	case Breeder:
		return villager_breeding::SetupBreederDisciple(action);
	case Craftsman:
		return villager_disciple_work::CheckSupplyWorkshop(action) == 1;
	case Trader:
		return villager_disciple_work::CheckTrader(action) == 1;
	case Worship:
		SetTopState(action, VillagerStates::GotoWorshipSiteForWorship);
		return true;
	// A missionary has no work of its own once preaching: it lives as a villager of its new town.
	default:
		return false;
	}
}

/// A disciple decides by its work: it starts its work, or with no work it waits by the town centre. 1 when it did one.
uint32_t DecideByWork(LivingAction& action)
{
	const auto villager = EntityOf(action);
	const auto type = villager_disciple::TypeOf(villager);
	if (type == None)
	{
		return 0;
	}
	if (SetAboutWork(action, type))
	{
		return 1;
	}
	if (type == Missionary)
	{
		return 0;
	}
	const auto final = Locator::livingActionSystem::value().VillagerGetFinalState(action);
	if (final != VillagerStates::DiscipleNothingToDo && villager_disciple::TypeOf(villager) != None &&
	    disciple::KindOf(type).waitsWhenIdle && villager_disciple::SetDiscipleNothingToDo(action, TownOfVillager(villager)))
	{
		return 1;
	}
	return 0;
}

/// A disciple starts its work as DecideByWork does. 1 when it did. When the rules let it, the villagers of its town near
/// it can follow it to its work.
uint32_t StartWork(LivingAction& action, disciple::Decision from)
{
	if (DecideByWork(action) != 1)
	{
		return 0;
	}
	const auto villager = EntityOf(action);
	if (disciple::CallsFollowers(villager_disciple::TypeOf(villager), from) && Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().Create({.initiator = villager,
		                                         .type = Reaction::ReactToDroppedByHand,
		                                         .player = world_objects::PlayerOf(villager).value_or(PlayerNames::NEUTRAL),
		                                         .position = Entities().Get<const Transform>(villager).position,
		                                         .onCast = true});
	}
	return 1;
}

/// A villager that is about: one that is not dying. A villager in the hand is about too.
bool IsAvailableVillager(entt::entity villager)
{
	auto& registry = Entities();
	if (!registry.Valid(villager) || !registry.AllOf<Villager, LivingAction>(villager))
	{
		return false;
	}
	return Locator::livingActionSystem::value().VillagerGetFinalState(registry.Get<const LivingAction>(villager)) !=
	       VillagerStates::Dying;
}

/// Whether the living action system has a state's work: the states a disciple lands into that aren't yet there are
/// left for deciding afresh
bool LandingStateIsThere(VillagerStates state)
{
	switch (state)
	{
	case VillagerStates::DecideWhatToDo:
	case VillagerStates::ScriptInCrowd:
	case VillagerStates::ForesterArrivesAtForest:
	case VillagerStates::BreederJustLanded:
	case VillagerStates::MissionaryDisciple:
	case VillagerStates::GotoWorshipSiteForWorship:
		return true;
	default:
		return false;
	}
}

/// The disciple in the hand of the player at this computer, or the disciple under the pointer of this computer (see
/// disciple_symbol::Shown)
std::optional<entt::entity> PersonShown()
{
	if (!Locator::handSystem::has_value())
	{
		return std::nullopt;
	}
	const auto hands = Locator::handSystem::value().GetOwnHands();
	const auto underPointer =
	    Locator::pickingSystem::has_value() ? Locator::pickingSystem::value().GetPick().object : std::nullopt;
	return disciple_symbol::Shown(Entities(), hands, underPointer);
}

/// A mark is a thing of the drawn registry, over a villager of the land
entt::entity MakeMark(ecs::Registry& registry, entt::entity villager, bool symbol)
{
	const auto sheet = symbol ? k_SymbolSheet : k_GlowSheet;
	const auto alpha = symbol ? k_SymbolSheetAlpha : k_GlowSheetAlpha;
	const auto entity = registry.Create();
	registry.Assign<Sprite>(entity, Sprite {.texture = sheet.value(),
	                                        .uvMin = glm::vec2(0.0f),
	                                        .uvExtent = glm::vec2(1.0f / k_SheetCells),
	                                        .tint = symbol ? k_SymbolTint : k_GlowTint,
	                                        .additive = !symbol,
	                                        .facesCamera = true,
	                                        .alpha = alpha.value()});
	registry.Assign<Transform>(entity, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(0.0f));
	registry.Assign<DiscipleMark>(entity, DiscipleMark {.villager = villager, .symbol = symbol});
	return entity;
}

glm::vec2 CellUv(uint32_t cell)
{
	return {static_cast<float>(cell % 8) / k_SheetCells, static_cast<float>(WholeQuotient(cell, 8)) / k_SheetCells};
}
} // namespace

VillagerDisciple villager_disciple::TypeOf(entt::entity villager)
{
	const auto* disciple = Entities().TryGet<const Disciple>(villager);
	return disciple != nullptr ? disciple->type : None;
}

void villager_disciple::SetType(entt::entity villager, VillagerDisciple type)
{
	auto& registry = Entities();
	// A new work or the end of the work also ends a follower. The glow then comes from the work alone.
	registry.Remove<DiscipleFollower>(villager);
	registry.Remove<DiscipleGlowAfterLoad>(villager);
	if (type == None)
	{
		registry.Remove<Disciple>(villager);
		return;
	}
	// The trade stays as it is, also when the work stops
	registry.AssignOrReplace<Disciple>(villager, Disciple {.type = type});
}

void villager_disciple::PickedUp(entt::entity villager)
{
	Entities().AssignOrReplace<DiscipleHeld>(
	    villager, DiscipleHeld {.atPickUp = disciple::AtPickUp(TypeOf(villager), FollowerTypeOf(villager))});
}

void villager_disciple::NotPutDown(entt::entity villager)
{
	const auto* held = Entities().TryGet<const DiscipleHeld>(villager);
	if (held == nullptr)
	{
		return;
	}
	SetType(villager, held->atPickUp);
}

void villager_disciple::LetGo(entt::entity villager, std::optional<PlayerNames> player, bool forced)
{
	if (!forced || !Entities().AllOf<Villager>(villager))
	{
		return;
	}
	const auto town = TownOfVillager(villager);
	const auto owner = town.has_value() ? std::optional(Entities().Get<const Town>(*town).owner) : std::nullopt;
	if (!owner.has_value() || owner == player)
	{
		SetType(villager, None);
	}
}

void villager_disciple::PutDown(entt::entity villager, std::optional<PlayerNames> player)
{
	const auto* held = Entities().TryGet<const DiscipleHeld>(villager);
	const auto local = OwnPlayer();
	if (held == nullptr || !player.has_value() || player != local || held->atPickUp == TypeOf(villager))
	{
		return;
	}
	if (!Locator::helpSpeechSystem::has_value() || !Locator::sounds::has_value() || !Locator::alignmentSystem::has_value())
	{
		return;
	}
	// The line waits for the wait of its guidance kind. At most one line plays in a turn.
	auto* advisors = Locator::guidanceSystem::has_value() ? &Locator::guidanceSystem::value() : nullptr;
	if (advisors != nullptr && !advisors->PlayNow(guidance::Kind::NewDiscipleSound))
	{
		return;
	}
	const auto type = TypeOf(villager);
	const float alignment = Locator::alignmentSystem::value().GetPlayerAlignment(*player);
	const float chance = disciple::MadeSampleNeedsChance(type) ? Locator::gameRandom::value().LocalFloatRand(1.0f) : 0.0f;
	const auto sample = disciple::MadeSample(type, alignment, chance);
	const auto sound = sample.has_value()
	                       ? Locator::helpSpeechSystem::value().GetTable().FindSound(audio::SpeechBank::Guidance, *sample)
	                       : std::nullopt;
	SPDLOG_LOGGER_DEBUG(spdlog::get("ai"), "Villager #{}: made a disciple, guidance line {} ({})", entt::to_integral(villager),
	                    sample.value_or(0), sound.has_value() ? "found" : "missing");
	if (sound.has_value() && Locator::resources::value().GetSounds().Contains(*sound))
	{
		Locator::sounds::value().StartSoundEffect(
		    *sound, {.pitchPercent = k_MadePitch, .volume = k_MadeVolume, .voicePlayType = pack::AudioBankLoop::Once});
	}
	// The kind counts as heard also for a kind with no line, such as a worshipper
	if (advisors != nullptr)
	{
		advisors->MarkHeard(guidance::Kind::NewDiscipleSound);
	}
}

uint32_t villager_disciple::InHand(LivingAction& action)
{
	const auto villager = EntityOf(action);
	auto& registry = Entities();
	// Its home shows that a hand holds it, also the hand of a creature
	if (const auto home = registry.Get<const Villager>(villager).abode; registry.Valid(home) && registry.AllOf<Abode>(home))
	{
		registry.Get<Abode>(home).residentInHand = true;
	}
	auto* held = registry.TryGet<DiscipleHeld>(villager);
	if (held == nullptr || !disciple::LooksForWorkWhileHeld(ecs::creature_carried::CarrierOf(registry, villager).has_value()))
	{
		return 1;
	}
	const auto things = ThingsNear(villager);
	std::vector<disciple::NearFacts> facts;
	facts.reserve(things.size());
	for (const auto thing : things)
	{
		facts.push_back(NearFactsOf(thing, villager));
	}
	const auto holder = HolderOf(villager);
	const auto choice = disciple::ChooseWhileHeld(facts, HeldFactsOf(villager, holder), held->atPickUp);
	// Each thing that the villager looked at, up to the one whose work it takes, can show a read-out
	if (holder.has_value() && !things.empty())
	{
		const auto last = choice.from.value_or(things.size() - 1);
		for (size_t i = 0; i <= last; ++i)
		{
			ShowReadoutIfOverHouse(things.at(i), villager, *holder);
		}
	}
	// When the hand shows a trader a thing of a town, the trader trades with that town. Other work keeps the trade town.
	if (choice.type == Trader && choice.from.has_value())
	{
		const auto town = TownOfThing(things.at(*choice.from)).value_or(entt::null);
		if (auto* trade = registry.TryGet<DiscipleTrade>(villager); trade != nullptr)
		{
			trade->town = town;
		}
		else
		{
			registry.Assign<DiscipleTrade>(villager, DiscipleTrade {.town = town});
		}
	}
	SetType(villager, choice.type);
	return 1;
}

void villager_disciple::TouchDown(LivingAction& action)
{
	const auto villager = EntityOf(action);
	auto& registry = Entities();
	auto* held = registry.TryGet<DiscipleHeld>(villager);
	if (held == nullptr)
	{
		return;
	}
	const auto type = TypeOf(villager);
	const auto atPickUp = held->atPickUp;
	// Its first turn down: the player who put it down shows the player's creature the disciple made, and is judged for
	// a new disciple
	if (!held->touchedDown)
	{
		held->touchedDown = true;
		const auto player = villager_physics::DropperOf(villager);
		if (player.has_value() && type != None)
		{
			ShowDiscipleToCreature(villager, *player, type);
		}
		if (player.has_value() && type != None && type != atPickUp)
		{
			ConsiderAlignment(villager, *player, type);
		}
	}
}

bool villager_disciple::SetAboutWorkOnLanding(LivingAction& action)
{
	const auto villager = EntityOf(action);
	auto& registry = Entities();
	if (!registry.AllOf<DiscipleHeld>(villager))
	{
		return false;
	}
	const auto atPickUp = registry.Get<const DiscipleHeld>(villager).atPickUp;
	registry.Remove<DiscipleHeld>(villager);
	const auto type = TypeOf(villager);
	if (type == None)
	{
		return false;
	}
	const auto things = ThingsNear(villager);
	if (things.empty())
	{
		return false;
	}
	// Its town's player counts a disciple made of a new kind
	if (const auto town = TownOfVillager(villager); town.has_value() && type != atPickUp)
	{
		player_statistics::CountDiscipleMade(registry, registry.Get<const Town>(*town).owner, type);
	}
	const auto kind = disciple::KindOf(type);
	// A farmer, builder, breeder or craftsman put by a thing of another town moves into that town, taking on its tribe
	if (kind.movesIntoTown)
	{
		const auto town = TownOfThing(things.front());
		if (town.has_value() && town != TownOfVillager(villager) && Locator::townSystem::value().MoveIntoTown(*town, villager))
		{
			const auto* tribe = registry.TryGet<const Tribe>(*town);
			villager_home::TakeOnTribe(villager, tribe != nullptr ? *tribe : registry.Get<const Villager>(villager).tribe,
			                           true);
		}
	}
	if (kind.landingState == VillagerStates::InvalidState)
	{
		SetupInspectObject(action, things.front());
	}
	else if (LandingStateIsThere(kind.landingState))
	{
		SetTopState(action, kind.landingState);
	}
	else
	{
		SetTopState(action, VillagerStates::DecideWhatToDo);
	}
	return true;
}

uint32_t villager_disciple::DecideAsDisciple(LivingAction& action)
{
	const auto villager = EntityOf(action);
	// A follower tries the work of the disciple one time. At the decision after that, it is an ordinary villager again.
	if (const auto follows = FollowerTypeOf(villager); Entities().AllOf<DiscipleFollower>(villager))
	{
		if (SetAboutWork(action, follows))
		{
			// The move to a house and the arrival from a vortex end the follower at once. After the other works, the
			// follower has no work until its next decision.
			if (auto* follower = Entities().TryGet<DiscipleFollower>(villager); follower != nullptr)
			{
				follower->type = None;
			}
			return 1;
		}
		Entities().Remove<DiscipleFollower>(villager);
		return 0;
	}
	return StartWork(action, disciple::Decision::WhatToDo);
}

uint8_t villager_disciple::FollowPriority(entt::entity villager, entt::entity disciple, uint32_t tablePriority)
{
	auto& registry = Entities();
	auto* action = registry.TryGet<LivingAction>(villager);
	const auto* watcher = registry.TryGet<const Villager>(villager);
	const auto* leader = registry.Valid(disciple) ? registry.TryGet<const Villager>(disciple) : nullptr;
	if (action == nullptr || watcher == nullptr || leader == nullptr || !registry.AllOf<Transform>(disciple))
	{
		return 0;
	}
	const auto* death = registry.TryGet<const VillagerDeath>(villager);
	return magic::villager_reaction::DroppedByHandPriority(
	    {
	        .leaderAvailable = IsAvailableVillager(disciple),
	        .watcherDisciple = TypeOf(villager) != None,
	        .sameTown = watcher->town == leader->town,
	        .distance = gutils::GetDistanceInMetres(MapPlaceOf(villager), MapPlaceOf(disciple)),
	        .watcherFree = systems::villager_reactions::FreeForNewTask(villager),
	        .watcherAvailable = IsAvailableVillager(villager),
	        .watcherChild = watcher->lifeStage == Villager::LifeStage::Child,
	        .watcherSkeleton = registry.AllOf<WalkingSkeleton>(villager),
	        .watcherDead = death != nullptr,
	    },
	    tablePriority);
}

void villager_disciple::Follow(LivingAction& action, entt::entity disciple)
{
	auto& registry = Entities();
	const auto villager = EntityOf(action);
	if (!IsAvailableVillager(disciple) || registry.AllOf<DiscipleFollower>(villager))
	{
		return;
	}
	registry.Assign<DiscipleFollower>(villager, DiscipleFollower {.type = TypeOf(disciple)});
	SetTopState(action, VillagerStates::DecideWhatToDo);
}

VillagerDisciple villager_disciple::FollowerTypeOf(entt::entity villager)
{
	const auto* follower = Entities().TryGet<const DiscipleFollower>(villager);
	return follower != nullptr ? follower->type : None;
}

uint32_t villager_disciple::InspectObject(LivingAction& action)
{
	const auto villager = EntityOf(action);
	auto& registry = Entities();
	const auto* inspect = registry.TryGet<const DiscipleInspect>(villager);
	const auto thing = inspect != nullptr && registry.Valid(inspect->thing) ? inspect->thing : entt::null;
	if (thing != entt::null && !villager_build::FaceTowards(villager, glm::xz(PositionOf(thing)), 0x80))
	{
		return 1;
	}
	if (villager_animate::IsReadyForNewAnimation(action))
	{
		registry.Remove<DiscipleInspect>(villager);
		// A builder tries to build or repair any thing with the fixed mark that it looks at. Its town opens a site there
		// first, also at a thing that is whole.
		if (TypeOf(villager) == Builder && thing != entt::null && fixed_kinds::IsFixedKind(registry, thing) &&
		    villager_build::TakeUpSite(action, thing) == 1)
		{
			return 1;
		}
		SetTopState(action, VillagerStates::DecideWhatToDo);
	}
	return 1;
}

uint32_t villager_disciple::DiscipleNothingToDo(LivingAction& action)
{
	// When its own town's wants have just changed it looks again soon
	const auto town = TownOfVillager(EntityOf(action));
	const bool changed = town.has_value() && Locator::townSystem::value().DesiresChanged(*town);
	// The count is a signed one: it may run below nothing
	const auto left = disciple_work::IdleTurnsLeft(static_cast<int16_t>(action.turnsUntilStateChange), changed,
	                                               [](uint32_t limit) { return Locator::gameRandom::value().GameRand(limit); });
	action.turnsUntilStateChange = static_cast<uint16_t>(static_cast<int16_t>(left));
	if (left >= 1)
	{
		return 1;
	}
	if (!villager_animate::IsReadyForNewAnimation(action))
	{
		action.turnsUntilStateChange = 1;
		return 1;
	}
	// It looks for its own work only: it does not decide what to do as a villager does
	if (StartWork(action, disciple::Decision::AfterWait) == 0)
	{
		action.turnsUntilStateChange = static_cast<uint16_t>(disciple::k_IdleRetryTurns);
	}
	return 1;
}

bool villager_disciple::EnterDiscipleNothingToDo(LivingAction& action, VillagerStates, VillagerStates)
{
	// It faces the town centre
	const auto villager = EntityOf(action);
	const auto town = TownOfVillager(villager);
	if (!town.has_value())
	{
		return true;
	}
	auto& registry = Entities();
	for (const auto abode : registry.Get<const Town>(*town).abodes)
	{
		const auto* building = registry.Valid(abode) ? registry.TryGet<const Abode>(abode) : nullptr;
		if (building != nullptr && building->type == AbodeNumber::TownCentre)
		{
			villager_build::FaceTowards(villager, glm::xz(PositionOf(abode)), 0x100);
			break;
		}
	}
	return true;
}

void villager_disciple::TownClaimed(entt::entity town)
{
	auto& registry = Entities();
	if (!registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return;
	}
	for (const auto abode : registry.Get<const Town>(town).abodes)
	{
		const auto* building = registry.Valid(abode) ? registry.TryGet<const Abode>(abode) : nullptr;
		if (building == nullptr)
		{
			continue;
		}
		for (const auto person : building->inhabitants)
		{
			if (registry.Valid(person) && disciple::KindOf(TypeOf(person)).waitsWhenIdle)
			{
				SetType(person, None);
			}
		}
	}
	// The missionaries preaching in it stop and are freed
	villager_disciple_work::StopMissionariesIn(town);
}

void villager_disciple::GlowFollowersAfterLoad()
{
	auto& registry = Entities();
	// Each load gives the glow again from the followers alone. A saved world can hold old marks, which go first.
	std::vector<entt::entity> marked;
	registry.Each<const DiscipleGlowAfterLoad>([&marked](entt::entity villager) { marked.push_back(villager); });
	for (const auto villager : marked)
	{
		registry.Remove<DiscipleGlowAfterLoad>(villager);
	}
	std::vector<entt::entity> glowing;
	registry.Each<const DiscipleFollower>([&glowing](entt::entity villager, const DiscipleFollower& follower) {
		if (disciple::FollowerGlowsAfterLoad(follower.type))
		{
			glowing.push_back(villager);
		}
	});
	for (const auto villager : glowing)
	{
		registry.AssignOrReplace<DiscipleGlowAfterLoad>(villager);
	}
}

bool villager_disciple::SetDiscipleNothingToDo(LivingAction& action, std::optional<entt::entity> town)
{
	const auto place = WaitPosition(EntityOf(action), town.has_value() ? ValidTown(*town) : std::nullopt);
	if (!place.has_value())
	{
		return false;
	}
	action.turnsUntilStateChange = 0;
	villager_home::SetupMoveTo(action, *place, VillagerStates::DiscipleNothingToDo);
	return true;
}

uint32_t villager_disciple::GlowFrame(uint64_t gameMilliseconds)
{
	// The game milliseconds into the cycle, times the frames over the cycle. The share rounds to a float. The game's
	// count goes back into the cycle only when it is more than the cycle, so a count of a whole cycle shows the frame
	// after the last
	auto intoCycle = static_cast<int32_t>(gameMilliseconds % k_GlowCycleMs);
	if (intoCycle == 0 && gameMilliseconds > 0)
	{
		intoCycle = static_cast<int32_t>(k_GlowCycleMs);
	}
	const float framesPerMillisecond = static_cast<float>(k_GlowFrames) / static_cast<float>(k_GlowCycleMs);
	return static_cast<uint32_t>(framesPerMillisecond * static_cast<float>(intoCycle));
}

void villager_disciple::UpdateMarks()
{
	if (!Locator::entitiesRegistry::has_value() || !Locator::drawnRegistry::has_value() || !Locator::resources::has_value())
	{
		return;
	}
	auto& registry = Entities();
	auto& marks = Locator::drawnRegistry::value();
	const auto& textures = Locator::resources::value().GetTextures();
	if (!textures.Contains(k_GlowSheet.value()) || !textures.Contains(k_GlowSheetAlpha.value()) ||
	    !textures.Contains(k_SymbolSheet.value()) || !textures.Contains(k_SymbolSheetAlpha.value()))
	{
		return;
	}
	// The puffs turn with the game's time
	uint64_t gameMs = 0;
	if (Locator::time::has_value())
	{
		const auto& time = Locator::time::value();
		constexpr auto k_TurnMs = static_cast<uint64_t>(systems::TimeSystemInterface::k_TurnDuration.count());
		const auto intoTurn = static_cast<uint64_t>(time.GetTurnFraction() * static_cast<float>(k_TurnMs));
		gameMs = static_cast<uint64_t>(time.GetTurn()) * k_TurnMs + intoTurn;
	}
	const auto frame = GlowFrame(gameMs);

	// Marks of villagers gone or no longer glowing go
	std::vector<entt::entity> gone;
	std::optional<entt::entity> symbolMark;
	marks.Each<const DiscipleMark>([&](entt::entity mark, const DiscipleMark& of) {
		if (of.symbol)
		{
			symbolMark = mark;
			return;
		}
		if (!registry.Valid(of.villager) ||
		    (!disciple::KindOf(TypeOf(of.villager)).glows && !registry.AllOf<DiscipleGlowAfterLoad>(of.villager)))
		{
			gone.push_back(mark);
		}
	});
	for (const auto mark : gone)
	{
		marks.Destroy(mark);
	}
	std::vector<entt::entity> glowing;
	registry.Each<const Disciple>([&glowing](entt::entity villager, const Disciple& disciple) {
		if (disciple::KindOf(disciple.type).glows)
		{
			glowing.push_back(villager);
		}
	});
	// A follower that a load found keeps the glow of the work that it followed
	registry.Each<const DiscipleGlowAfterLoad>([&glowing](entt::entity villager) {
		if (std::ranges::find(glowing, villager) == glowing.end())
		{
			glowing.push_back(villager);
		}
	});
	std::vector<entt::entity> marked;
	marks.Each<const DiscipleMark>([&marked](const DiscipleMark& of) {
		if (!of.symbol)
		{
			marked.push_back(of.villager);
		}
	});
	for (const auto villager : glowing)
	{
		if (std::ranges::find(marked, villager) == marked.end())
		{
			MakeMark(marks, villager, false);
		}
	}

	// Each glow over its villager's head, the size of the villager, its puffs turning; none while the villager is out of
	// sight. The glow is where the frame draws the body, thus it stays on the body while the villager walks between the
	// turns.
	const ecs::drawn_place::DrawnPlaces drawnPlaces(registry);
	marks.Each<const DiscipleMark, Sprite, Transform>([&registry, &drawnPlaces, frame](const DiscipleMark& of, Sprite& sprite,
	                                                                                   Transform& transform) {
		if (of.symbol)
		{
			return;
		}
		const auto& body = registry.Get<const Transform>(of.villager);
		const auto origin = drawnPlaces.ModelOriginOf(of.villager, body);
		const float size = std::max(body.scale.x, k_LeastSpriteSize);
		const bool hidden = registry.AnyOf<HiddenByState>(of.villager) || ecs::drawn_place::SunkFromView(registry, of.villager);
		transform.position = origin + glm::vec3(0.0f, body.scale.x, 0.0f);
		transform.scale = hidden ? glm::vec3(0.0f) : glm::vec3(size, size, 1.0f);
		sprite.uvMin = CellUv(frame);
	});

	// The symbol of the disciple in the hand or under it, over its glow. It stays on the drawn body as the glow does. The
	// frame does not draw it on a body that the frame does not draw.
	const auto shown = PersonShown();
	const auto cell =
	    shown.has_value() && disciple::KindOf(TypeOf(*shown)).glows ? disciple::SymbolCell(TypeOf(*shown)) : std::nullopt;
	if (!cell.has_value() || ecs::drawn_place::SunkFromView(registry, *shown))
	{
		if (symbolMark.has_value())
		{
			marks.Get<Transform>(*symbolMark).scale = glm::vec3(0.0f);
		}
		return;
	}
	const auto& body = registry.Get<const Transform>(*shown);
	const auto origin = drawnPlaces.ModelOriginOf(*shown, body);
	const auto mark = symbolMark.value_or(entt::null) != entt::null ? *symbolMark : MakeMark(marks, *shown, true);
	auto& transform = marks.Get<Transform>(mark);
	const auto glow = origin + glm::vec3(0.0f, body.scale.x, 0.0f);
	transform.position = glow + glm::vec3(0.0f, body.scale.x * k_SymbolRise, 0.0f);
	float size = k_LeastSpriteSize;
	if (Locator::camera::has_value() && Locator::windowing::has_value())
	{
		// The size comes from the distance to the glow, not to the symbol
		const auto screen = Locator::windowing::value().GetSize();
		const float distance = disciple_symbol::SymbolDistance(Locator::camera::value().GetOrigin(), glow);
		size = disciple::SymbolSize(distance, screen.x, screen.y);
	}
	transform.scale = glm::vec3(size, size, 1.0f);
	marks.Get<Sprite>(mark).uvMin = CellUv(*cell);
	marks.Get<DiscipleMark>(mark).villager = *shown;
}

void villager_disciple::KeepDrawnGlows()
{
	if (!Locator::entitiesRegistry::has_value() || !Locator::drawnRegistry::has_value() ||
	    !Locator::objectDrawListSystem::has_value())
	{
		return;
	}
	const auto& registry = Entities();
	auto& marks = Locator::drawnRegistry::value();
	const auto& drawList = Locator::objectDrawListSystem::value();

	// The frame draws the glow of a villager only when it draws the body. A creature draws the thing in its hand.
	std::vector<std::pair<entt::entity, entt::entity>> shown;
	std::optional<entt::entity> symbolMark;
	marks.Each<const DiscipleMark, Transform>([&](entt::entity mark, const DiscipleMark& of, Transform& transform) {
		if (of.symbol)
		{
			symbolMark = mark;
			return;
		}
		if (transform.scale == glm::vec3(0.0f) || !registry.Valid(of.villager))
		{
			return;
		}
		const auto* holder = registry.TryGet<const HeldByCreature>(of.villager);
		const auto drawer = holder != nullptr && registry.Valid(holder->creature) ? holder->creature : of.villager;
		if (!disciple_glow_draw::Shown({
		        .highDetail = registry.AllOf<HighDetail>(of.villager),
		        .drawn = drawList.Drawn(registry, drawer),
		    }))
		{
			transform.scale = glm::vec3(0.0f);
			return;
		}
		shown.emplace_back(mark, of.villager);
	});

	std::vector<entt::entity> kept;
	const auto& view = drawList.GetView();
	if (shown.size() > disciple_glow_draw::k_MostGlows && view.has_value() && Locator::resources::has_value())
	{
		// More glows than the frame draws. The frame draws them in its order, and only the glows on the screen count.
		const auto list = drawList.GetList();
		std::unordered_map<entt::entity, uint32_t> places;
		places.reserve(list.size());
		for (uint32_t i = 0; i < list.size(); ++i)
		{
			places.emplace(list[i], i);
		}
		std::unordered_map<entt::entity, uint32_t> bodies;
		if (Locator::dynamicsSystem::has_value())
		{
			const auto drawnBodies = Locator::dynamicsSystem::value().DrawnBodies();
			bodies.reserve(drawnBodies.size());
			for (uint32_t i = 0; i < drawnBodies.size(); ++i)
			{
				bodies.emplace(drawnBodies[i], i);
			}
		}
		const auto& meshes = Locator::resources::value().GetMeshes();
		const drawn_place::DrawnPlaces drawnPlaces(registry);
		std::vector<disciple_glow_draw::Glow> glows;
		glows.reserve(shown.size());
		for (const auto& [mark, villager] : shown)
		{
			const auto& transform = registry.Get<const Transform>(villager);
			const auto model = drawnPlaces.ModelMatrixOf(villager, transform);
			const auto origin = glm::vec3(model[3]);
			disciple_glow_draw::Glow glow {.villager = villager};
			const auto* holder = registry.TryGet<const HeldByCreature>(villager);
			const auto listed = places.find(holder != nullptr ? holder->creature : villager);
			if (registry.AllOf<components::InHand>(villager))
			{
				glow.draw = disciple_glow_draw::Draw::Hand;
				glow.key = graphics::zsort::ModelKey(origin, view->eye);
			}
			else if (listed != places.end())
			{
				glow.place = listed->second;
			}
			else
			{
				// The moving bodies come in the order of the list of bodies, and other things after them
				glow.draw = disciple_glow_draw::Draw::Physics;
				const auto body = bodies.find(villager);
				glow.place = body != bodies.end() ? body->second : std::numeric_limits<uint32_t>::max();
			}
			// The sphere about the box of the standard model, as the frame tests the body
			const auto* detail = registry.TryGet<const DetailMeshes>(villager);
			const auto* mesh = registry.TryGet<const Mesh>(villager);
			const auto boxMesh =
			    detail != nullptr ? std::optional(detail->meshes.at(static_cast<size_t>(graphics::mesh_detail::Mesh::Standard)))
			                      : (mesh != nullptr ? std::optional(mesh->id) : std::nullopt);
			if (boxMesh.has_value() && meshes.Contains(*boxMesh))
			{
				const auto box = meshes.Handle(*boxMesh)->GetBoundingBox();
				const auto centre = glm::vec3(model * glm::vec4(box.Center(), 1.0f));
				const float radius = std::abs(transform.scale.x) * graphics::mesh_detail::HalfDiagonal(box.Size());
				glow.onScreen = object_draw_list::SphereOnScreen(*view, origin, centre, radius);
			}
			glows.push_back(glow);
		}
		kept = disciple_glow_draw::Kept(std::move(glows));
		std::ranges::sort(kept);
		for (const auto& [mark, villager] : shown)
		{
			if (!std::ranges::binary_search(kept, villager))
			{
				marks.Get<Transform>(mark).scale = glm::vec3(0.0f);
			}
		}
	}
	else
	{
		for (const auto& [mark, villager] : shown)
		{
			kept.push_back(villager);
		}
		std::ranges::sort(kept);
	}

	// The frame draws the symbol only with the glow of its villager
	if (symbolMark.has_value())
	{
		const auto& of = marks.Get<const DiscipleMark>(*symbolMark);
		if (!std::ranges::binary_search(kept, of.villager))
		{
			marks.Get<Transform>(*symbolMark).scale = glm::vec3(0.0f);
		}
	}
}
