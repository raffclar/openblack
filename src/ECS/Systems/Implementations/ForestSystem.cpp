/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ForestSystem.h"

#include <cmath>

#include <algorithm>
#include <functional>
#include <iterator>
#include <numbers>
#include <optional>
#include <unordered_map>
#include <vector>

#include <LNDFile.h>
#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsAngle.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureAudio.h"
#include "ECS/Archetypes/TreeArchetype.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Fixed.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/ForestMember.h"
#include "ECS/Components/LandForest.h"
#include "ECS/Components/MagicForest.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/DrinkingWater.h"
#include "ECS/FixedKinds.h"
#include "ECS/GameEndConditions.h"
#include "ECS/GamePlayers.h"
#include "ECS/LandForests.h"
#include "ECS/Map.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ScenicForest.h"
#include "ECS/StoreRules.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/FixedOutlineSystemInterface.h"
#include "ECS/Systems/GameEndSystemInterface.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/ResourceStoreSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/TownAreaRules.h"
#include "ECS/VillagerWorkRules.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/ForestRules.h"
#include "Magic/MagicTables.h"
#include "Nature/BigForestRules.h"
#include "Nature/ForestGrowth.h"
#include "ObjectMeasures.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace fixed_kinds = openblack::ecs::fixed_kinds;
namespace forest = openblack::magic::forest;

namespace
{
/// A full turn, in radians
constexpr float k_TwoPi = 2.0f * std::numbers::pi_v<float>;
/// A tree is added beside another no sooner than this many turns after the last; trying so many turns round it, a
/// sixteenth of a half turn apart, and so many distances at each, from 5 m
constexpr uint32_t k_TreeAddingGapTurns = 40;
constexpr uint32_t k_TreeAddingTurns = 32;
constexpr uint32_t k_TreeAddingTries = 5;
constexpr float k_TreeAddingStepAngle = std::numbers::pi_v<float> / 16.0f;
constexpr uint32_t k_TreeAddingNearest = 5;
constexpr uint32_t k_TreeAddingDistances = 5;
/// It grows to a full size of this much, up to this much more, from this small
constexpr float k_AddedTreeFullSize = 0.8f;
constexpr float k_AddedTreeFullSizeMore = 0.4f;
constexpr float k_AddedTreeStartSize = 0.1f;
/// A forest's spreading roll is drawn below this (and 2000 added)
constexpr float k_SpreadRoll = 1000.0f;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

/// The cell of the land that a map position is in, none off the map. The cell comes from the map position. Metres near
/// the edge of a cell can give the cell next to it.
std::optional<glm::u16vec2> CellOf(const map_coords::MapCoords& place)
{
	const auto cell = map_coords::Cell(place);
	if (cell.x >= LandIslandInterface::k_MapCellsPerSide || cell.y >= LandIslandInterface::k_MapCellsPerSide)
	{
		return std::nullopt;
	}
	return glm::u16vec2(static_cast<uint16_t>(cell.x), static_cast<uint16_t>(cell.y));
}

/// The point of the world where the forest miracle was cast first: the land at its map position
glm::vec3 OriginalCastPoint(const Spell& miracle)
{
	const auto& place = miracle.originalCastPlace;
	return Locator::terrainSystem::has_value()
	           ? map_coords::ToWorld(Locator::terrainSystem::value(), place)
	           : glm::vec3(map_coords::ToMetres(place.x), place.altitude, map_coords::ToMetres(place.z));
}

/// Land a tree may stand on: on the map and not under water
bool IsLand(const map_coords::MapCoords& place)
{
	if (!Locator::terrainSystem::has_value())
	{
		return false;
	}
	const auto cell = CellOf(place);
	if (!cell.has_value())
	{
		return false;
	}
	const auto* land = Locator::terrainSystem::value().FindCell(*cell);
	return land != nullptr && land->properties.hasWater == 0;
}

/// Where a tree may be planted: on land, in a cell whose first thing that stays put has no fixed mark. The game does not
/// look at the other things of the cell, so a building behind a tree or a pile in the list does not stop a tree.
bool ValidPlaceForTree(const map_coords::MapCoords& place)
{
	const auto cell = CellOf(place);
	if (!IsLand(place) || !cell.has_value() || !Locator::entitiesMap::has_value())
	{
		return false;
	}
	const auto& registry = EntityRegistry();
	return !fixed_kinds::CellIsFixed(Locator::entitiesMap::value().GetFixedInGridCell(*cell),
	                                 [&registry](entt::entity thing) { return fixed_kinds::IsFixedKind(registry, thing); });
}

/// Where a tree may be added beside another: anywhere but on land where a small circle round the spot touches the
/// outline of a fixed thing in the spot's cell. In the water, and off the map, is no hindrance.
bool FreeForAddedTree(const map_coords::MapCoords& spot)
{
	return !Locator::fixedOutlineSystem::has_value() || Locator::fixedOutlineSystem::value().IsOkToCreateAt(spot);
}

/// The ground's material at a map position, as the trees see it: deep snow is snow whatever lies under it. Else it is
/// the material of the cell's country at the cell's altitude, also on a cell with water.
uint16_t MaterialAt(const map_coords::MapCoords& place)
{
	std::optional<uint16_t> type;
	const auto cell = CellOf(place);
	if (cell.has_value() && Locator::terrainSystem::has_value())
	{
		const auto& land = Locator::terrainSystem::value();
		if (const auto* found = land.FindCell(*cell); found != nullptr)
		{
			const auto& countries = land.GetCountries();
			const auto types = land.GetMaterialTypes();
			if (found->properties.country < countries.size())
			{
				const auto index = countries[found->properties.country].materials.at(found->altitude).indices[1];
				if (index < types.size())
				{
					type = types[index];
				}
			}
		}
	}
	// The ground is snow by the lying snow in the weather of the cell, which is half of the snow depth
	const auto point = map_coords::ToMetres(place);
	const float snow = Locator::weatherSystem::has_value()
	                       ? static_cast<float>(Locator::weatherSystem::value().GetWeather({point.x, 0.0f, point.y}).snowCover)
	                       : 0.0f;
	return creature_audio::TerrainMaterial(type, snow);
}

const GTreeInfo& TreeInfoOf(TreeInfo type)
{
	return Locator::infoConstants::value().tree.at(static_cast<size_t>(type));
}

/// A tree's size changed: it is drawn so, and walked round at its new size
void Resize(entt::entity entity, float scale)
{
	auto& registry = EntityRegistry();
	auto& transform = registry.Get<Transform>(entity);
	transform.scale = glm::vec3(scale);
	if (auto* fixed = registry.TryGet<Fixed>(entity))
	{
		const auto [centre, radius] = ecs::archetypes::GetFixedObstacleBoundingCircle(
		    TreeInfoOf(registry.Get<const Tree>(entity).type).normal, transform);
		fixed->boundingCenter = centre;
		fixed->boundingRadius = radius;
	}
}

/// The trees of each forest, by its number, in the order of a walk of the trees with a forest and a place
using TreesByForest = ForestTreeLists;

/// Puts each tree of a forest into the list of its forest, in the order of the walk that ListedTrees does
TreesByForest SortTreesByForest(const ecs::Registry& registry)
{
	TreesByForest trees;
	registry.Each<const Tree, const ForestMember, const Transform>(
	    [&trees](entt::entity tree, const Tree& /*unused*/, const ForestMember& member, const Transform& /*unused*/) {
		    trees[member.forest].push_back(tree);
	    });
	return trees;
}

/// A forest's growing or grown trees, the nearest its place first and, of those as near, the one listed first. The
/// distances go from the map position of each tree to the map position of the forest. With the trees of each forest,
/// the search looks only at the trees of this forest. These lists must be in the order of the walk, and no tree can
/// join the forest or go after they were made.
std::vector<entt::entity> ListedTrees(const ecs::Registry& registry, uint32_t forest, bool growing,
                                      const map_coords::MapCoords& centre, const TreesByForest* byForest = nullptr)
{
	struct Listed
	{
		float distance;
		uint32_t listed;
		entt::entity tree;
	};
	std::vector<Listed> trees;
	const auto look = [&](entt::entity tree, const ForestMember& member) {
		if (member.forest == forest && member.growing == growing)
		{
			trees.push_back({.distance = gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, tree), centre),
			                 .listed = member.listed,
			                 .tree = tree});
		}
	};
	if (byForest != nullptr)
	{
		if (const auto found = byForest->find(forest); found != byForest->end())
		{
			for (const auto tree : found->second)
			{
				look(tree, registry.Get<const ForestMember>(tree));
			}
		}
	}
	else
	{
		registry.Each<const Tree, const ForestMember, const Transform>(
		    [&look](entt::entity tree, const Tree& /*unused*/, const ForestMember& member, const Transform& /*unused*/) {
			    look(tree, member);
		    });
	}
	std::ranges::sort(trees, [](const Listed& a, const Listed& b) {
		return a.distance != b.distance ? a.distance < b.distance : a.listed < b.listed;
	});
	std::vector<entt::entity> sorted;
	sorted.reserve(trees.size());
	std::ranges::transform(trees, std::back_inserter(sorted), &Listed::tree);
	return sorted;
}

/// The land's alignment at a map position: each player's influence there times their alignment, no more than wholly
/// good or evil
float LandAlignmentAt(const map_coords::MapCoords& place)
{
	if (!Locator::influenceSystem::has_value() || !Locator::alignmentSystem::has_value())
	{
		return 0.0f;
	}
	const auto& influence = Locator::influenceSystem::value();
	const auto& alignment = Locator::alignmentSystem::value();
	// The influence of all players at the place comes from one pass over their sources
	const auto influences = influence.PlayerInfluences(place);
	float sum = 0.0f;
	for (const auto player : ecs::game_players::All())
	{
		// A player with no influence at the place adds nothing to the sum
		if (const float influenceHere = influences.at(static_cast<size_t>(player)); influenceHere != 0.0f)
		{
			sum += alignment.GetPlayerAlignment(player) * influenceHere;
		}
	}
	return std::clamp(sum, -1.0f, 1.0f);
}

/// How wet the ground is under a tree for its growing. The weather comes from the point of the map position of the tree,
/// at the given height.
int WetnessAt(const map_coords::MapCoords& place, float height)
{
	if (!Locator::weatherSystem::has_value())
	{
		return 0;
	}
	const auto metres = map_coords::ToMetres(place);
	const auto here = Locator::weatherSystem::value().GetWeather({metres.x, height, metres.y});
	return forest_growth::Wetness(here.rain, here.snowCover);
}

void RemoveTree(entt::entity tree)
{
	if (Locator::fireSystem::has_value())
	{
		Locator::fireSystem::value().Forget(tree);
	}
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().RemoveFrom(tree);
	}
	EntityRegistry().Destroy(tree);
}

/// The player of most influence at a place, as the hand finds the player it takes a thing from
PlayerNames MostInfluentialPlayerAt(const ecs::Registry& registry, glm::vec3 point)
{
	std::vector<influence_rules::PlayerInfluenceAt> players;
	registry.Each<const Player>([&players, point](entt::entity, const Player& player) {
		// The neutral player is not asked: it is the answer when no player has influence there
		if (player.name == PlayerNames::NEUTRAL)
		{
			return;
		}
		const float influence = Locator::influenceSystem::has_value()
		                            ? Locator::influenceSystem::value().PlayerInfluence(player.name, point)
		                            : 0.0f;
		players.push_back({.player = player.name, .influence = influence});
	});
	// The players are asked in the order of their numbers
	std::ranges::sort(players, {}, &influence_rules::PlayerInfluenceAt::player);
	return influence_rules::MostInfluentialPlayer(players);
}
/// The point of a forest nearest a map position, in whole map units: on its big forest's edge towards the position, or
/// else the forest's place
map_coords::MapCoords NearestMapPointOf(entt::entity forest, const map_coords::MapCoords& to)
{
	const auto& registry = EntityRegistry();
	const auto& record = registry.Get<const LandForest>(forest);
	if (record.bigForest != entt::null && registry.Valid(record.bigForest))
	{
		const auto& at = registry.Get<const Transform>(record.bigForest).position;
		return ecs::land_forests::EdgeTowards(map_coords::FromMetres(glm::xz(at)),
		                                      object_measures::TwoDRadius(registry, record.bigForest), to);
	}
	return map_coords::FromMetres(glm::xz(registry.Get<const Transform>(forest).position));
}

} // namespace

ForestSystem::ForestSystem(big_forest::PineSpotRule pineSpotRule)
    : _pineSpotRule(pineSpotRule)
{
	if (Locator::entitiesRegistry::has_value())
	{
		_magicTreeGone = EntityRegistry().OnDestroy<MagicTree>().connect<&ForestSystem::OnMagicTreeGone>(*this);
	}
}

void ForestSystem::SaveState(reflection::BinaryWriter& out) const
{
	reflection::Save(out, _lastTreeAddedTurn);
	reflection::Save(out, _nextLandForestId);
	reflection::Save(out, _forestsMade);
	reflection::Save(out, _treesListed);
}

bool ForestSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _lastTreeAddedTurn);
	reflection::Load(in, _nextLandForestId);
	reflection::Load(in, _forestsMade);
	reflection::Load(in, _treesListed);
	return !in.Failed();
}

uint32_t ForestSystem::Plant(entt::entity spell, Spell& miracle, float tribalPower)
{
	if (!Locator::infoConstants::has_value() || HasTrees(spell))
	{
		return 0;
	}
	const auto& info = Locator::infoConstants::value();
	const auto* trees = magic::GetMagicInfoAs<GMagicForestInfo>(info, miracle.magicType);
	if (trees == nullptr)
	{
		return 0;
	}
	auto& registry = EntityRegistry();
	auto& random = Locator::gameRandom::value();
	// The event that plants it has just been paid for, so it has strength
	const auto count = forest::TreesWeCanAfford(miracle.maxObjectsToCreate, trees->finalNoTrees, 1.0f);
	// The trees go round the map position where the miracle was cast first, and take their kinds and sizes from it
	const auto& castPlace = miracle.originalCastPlace;
	const auto centre = OriginalCastPoint(miracle);
	const auto castMetres = map_coords::ToMetres(castPlace);
	const auto& kinds = info.terrainMaterial.at(forest::MaterialRow(MaterialAt(castPlace), info.terrainMaterial.size()));
	const auto& effect = magic::GetMagicEffectInfo(info, miracle.magicType);

	entt::entity forestEntity = entt::null;
	uint32_t forestId = 0;
	std::vector<entt::entity> planted;
	for (uint32_t i = 0; i < count; ++i)
	{
		const auto offset = forest::SpiralOffset(i, count);
		const auto spot = forest::TreeSpot(castMetres, offset);
		const auto xz = map_coords::ToMetres(spot);
		glm::vec3 point(xz.x, 0.0f, xz.y);
		// A slot with no room is passed over, never tried again
		if (!ValidPlaceForTree(spot) || planted.size() >= count)
		{
			continue;
		}
		const auto type = forest::SpeciesFor(kinds.magicTreeTypes, random.GameRand(4));
		const float yaw = random.GameFloatRand(k_TwoPi);
		point.y = Locator::terrainSystem::value().GetHeightAt({point.x, point.z});
		const float target = forest::TargetScaleAt(castPlace, spot);
		// The miracle's trees make a forest of their own, one of the land's forests with the land's next number, made
		// where its first tree stands
		if (forestEntity == entt::null)
		{
			forestId = MakeLandForest(std::nullopt, point, entt::null, false);
		}
		const auto tree = ecs::archetypes::TreeArchetype::Create(forestId, point, type, true, yaw, target, 0.0f);
		// The tree keeps the exact map position that it was made at
		ecs::thing_map_place::Keep(registry, tree, spot);
		if (forestEntity == entt::null)
		{
			// The forest stands where its first tree does
			forestEntity = registry.Create();
			registry.Assign<Transform>(forestEntity, point, glm::mat3(1.0f), glm::vec3(1.0f));
			registry.Assign<MagicForest>(
			    forestEntity, MagicForest {.spell = spell, .player = miracle.caster.player, .centre = centre, .trees = {}});
		}
		registry.Assign<MagicTree>(tree,
		                           MagicTree {.forest = forestEntity,
		                                      .woodMultiplier = forest::WoodMultiplier(trees->woodValueMultiplier, tribalPower),
		                                      .impressiveValue = effect.impressiveValue});
		// The caster's people come to look at it
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().Create({.initiator = tree,
			                                         .type = Reaction::ReactToMagicTree,
			                                         .player = miracle.caster.player,
			                                         .position = point,
			                                         .impressiveValue = effect.impressiveValue,
			                                         .power = 1.0f,
			                                         .magicType = MagicType::None,
			                                         .casterCreature = entt::null});
		}
		planted.push_back(tree);
	}
	if (forestEntity != entt::null)
	{
		auto& forest = registry.Get<MagicForest>(forestEntity);
		forest.trees = planted;
		forest.landForest = LandForestOf(forestId).value_or(entt::null);
	}
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Magic: a forest planted {} of {} trees on material {}", planted.size(), count,
	                    MaterialAt(castPlace));
	miracle.forestPlanted = true;
	miracle.objectCount = static_cast<uint32_t>(planted.size());
	registry.SetLayoutDirty();
	return miracle.objectCount;
}

uint32_t ForestSystem::RestoreForest(entt::entity spell, Spell& miracle, entt::entity landForest)
{
	auto& registry = EntityRegistry();
	const auto* land =
	    landForest != entt::null && registry.Valid(landForest) ? registry.TryGet<const LandForest>(landForest) : nullptr;
	if (land == nullptr)
	{
		return 0;
	}
	// The trees of the spell in its forest, the grown trees first, then the trees that grow, in the order of the forest
	std::vector<entt::entity> trees;
	for (const bool growing : {false, true})
	{
		std::ranges::copy_if(TreesOf(landForest, growing), std::back_inserter(trees),
		                     [&registry](entt::entity tree) { return registry.AllOf<MagicTree>(tree); });
	}
	// The forest stands where its forest of the land stands
	const auto* place = registry.TryGet<const Transform>(landForest);
	const auto forestEntity = registry.Create();
	const auto centre = OriginalCastPoint(miracle);
	registry.Assign<Transform>(forestEntity, place != nullptr ? place->position : centre, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MagicForest>(
	    forestEntity,
	    MagicForest {
	        .spell = spell, .player = miracle.caster.player, .centre = centre, .trees = trees, .landForest = landForest});
	for (const auto tree : trees)
	{
		registry.Get<MagicTree>(tree).forest = forestEntity;
	}
	miracle.objectCount = static_cast<uint32_t>(trees.size());
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: a forest miracle takes its forest {} again with {} trees", land->id,
	                    trees.size());
	return miracle.objectCount;
}

bool ForestSystem::CanGrowAt(const map_coords::MapCoords& place) const
{
	if (!Locator::entitiesMap::has_value())
	{
		return false;
	}
	// No building's fire would be inside the forest: no abode in the cell (fields are not abodes here) whose fire, at the
	// abode's map position and as wide as its model on the ground, takes in the point. The distance is between the two
	// map positions.
	const map_coords::MapCoords at {.x = place.x, .z = place.z, .altitude = 0.0f};
	const auto cell = CellOf(at);
	if (!cell.has_value())
	{
		return false;
	}
	const auto& registry = EntityRegistry();
	const auto& fixed = Locator::entitiesMap::value().GetFixedInGridCell(*cell);
	const bool clear = std::ranges::none_of(fixed, [&registry, at](entt::entity entity) {
		if (!registry.AnyOf<Abode>(entity) || registry.AnyOf<Field>(entity) || !registry.AllOf<Transform>(entity))
		{
			return false;
		}
		const auto fireCentre = ecs::thing_map_place::Of(registry, entity);
		return gutils::GetDistanceInMetres(at, fireCentre) < object_measures::TwoDRadius(registry, entity);
	});
	return clear && ValidPlaceForTree(at);
}

bool ForestSystem::HasTrees(entt::entity spell) const
{
	bool found = false;
	EntityRegistry().Each<const MagicForest>(
	    [&found, spell](const MagicForest& forest) { found = found || (forest.spell == spell && !forest.trees.empty()); });
	return found;
}

magic::forest::MiracleForest ForestSystem::ForestOf(entt::entity spell) const
{
	auto state = magic::forest::MiracleForest::None;
	EntityRegistry().Each<const MagicForest>([&state, spell](const MagicForest& forest) {
		if (forest.spell == spell && state == magic::forest::MiracleForest::None)
		{
			state = forest.gone ? magic::forest::MiracleForest::Gone : magic::forest::MiracleForest::Standing;
		}
	});
	return state;
}

void ForestSystem::LetGoOfGoneForest(entt::entity spell)
{
	auto& registry = EntityRegistry();
	std::vector<entt::entity> gone;
	registry.Each<const MagicForest>([&gone, spell](entt::entity entity, const MagicForest& forest) {
		if (forest.spell == spell && forest.gone)
		{
			gone.push_back(entity);
		}
	});
	for (const auto entity : gone)
	{
		const auto land = registry.Get<const MagicForest>(entity).landForest;
		if (land != entt::null && registry.Valid(land))
		{
			registry.Destroy(land);
		}
		registry.Destroy(entity);
	}
}

void ForestSystem::OnMagicTreeGone(entt::registry& registry, entt::entity tree)
{
	const auto* magic = registry.try_get<const MagicTree>(tree);
	if (magic == nullptr || magic->forest == entt::null || !registry.valid(magic->forest))
	{
		return;
	}
	auto* forest = registry.try_get<MagicForest>(magic->forest);
	if (forest == nullptr || forest->gone)
	{
		return;
	}
	// The trees that are left in the forest of the land, a tree in the hand among them, or else in the miracle's list
	size_t left = 0;
	const auto* land = forest->landForest != entt::null && registry.valid(forest->landForest)
	                       ? registry.try_get<const LandForest>(forest->landForest)
	                       : nullptr;
	if (land != nullptr)
	{
		const auto id = land->id;
		EntityRegistry().Each<const Tree, const ForestMember>(
		    [&left, id, tree](entt::entity other, const Tree& /*unused*/, const ForestMember& member) {
			    if (other != tree && member.forest == id)
			    {
				    ++left;
			    }
		    });
	}
	else
	{
		left = static_cast<size_t>(std::ranges::count_if(
		    forest->trees, [&registry, tree](entt::entity other) { return other != tree && registry.valid(other); }));
	}
	if (!magic::forest::GoesWithTree(true, left))
	{
		return;
	}
	// The forest goes with its last tree. Its miracle sees this at its next turn and closes down.
	forest->gone = true;
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: the last tree #{} of a forest miracle went, and its forest goes",
	                    entt::to_integral(tree));
}

void ForestSystem::RemoveGoneLandForests()
{
	auto& registry = EntityRegistry();
	std::vector<entt::entity> lands;
	registry.Each<MagicForest>([&lands, &registry](MagicForest& forest) {
		if (forest.gone && forest.landForest != entt::null)
		{
			if (registry.Valid(forest.landForest))
			{
				lands.push_back(forest.landForest);
			}
			forest.landForest = entt::null;
		}
	});
	for (const auto land : lands)
	{
		registry.Destroy(land);
	}
}

uint32_t ForestSystem::StandingTrees(entt::entity spell) const
{
	const auto& registry = EntityRegistry();
	uint32_t standing = 0;
	registry.Each<const MagicForest>([&standing, &registry, spell](const MagicForest& forest) {
		if (forest.spell == spell)
		{
			standing += forest::StandingTrees(forest.trees, [&registry](entt::entity tree) { return registry.Valid(tree); });
		}
	});
	return standing;
}

std::optional<float> ForestSystem::TallestTreeOf(entt::entity spell) const
{
	auto& registry = EntityRegistry();
	std::optional<float> tallest;
	registry.Each<const MagicForest>([&tallest, &registry, spell](const MagicForest& forest) {
		if (forest.spell != spell || tallest.has_value())
		{
			return;
		}
		float height = 0.0f;
		for (const auto tree : forest.trees)
		{
			if (registry.Valid(tree))
			{
				height = std::max(height, object_measures::Height(registry, tree));
			}
		}
		tallest = height;
	});
	return tallest;
}

std::optional<entt::entity> ForestSystem::AddTreeNear(entt::entity tree)
{
	// The water miracle's planting waits a while after any forest last gained a tree
	if (!Locator::time::has_value() || !(Locator::time::value().GetTurn() - _lastTreeAddedTurn > k_TreeAddingGapTurns))
	{
		return std::nullopt;
	}
	return PlantBeside(tree);
}

std::optional<entt::entity> ForestSystem::PlantBeside(entt::entity tree)
{
	auto& registry = EntityRegistry();
	const auto* member = registry.Valid(tree) ? registry.TryGet<const ForestMember>(tree) : nullptr;
	const auto* kind = registry.Valid(tree) ? registry.TryGet<const Tree>(tree) : nullptr;
	const auto* transform = registry.Valid(tree) ? registry.TryGet<const Transform>(tree) : nullptr;
	if (member == nullptr || kind == nullptr || transform == nullptr || !Locator::gameRandom::has_value() ||
	    !Locator::time::has_value() || !Locator::terrainSystem::has_value())
	{
		return std::nullopt;
	}
	const uint32_t turn = Locator::time::value().GetTurn();
	// Copied, as making the new tree may move the registry's storage
	const uint32_t forestId = member->forest;
	const TreeInfo type = kind->type;
	const glm::vec3 from = transform->position;
	auto& random = Locator::gameRandom::value();
	const auto& land = Locator::terrainSystem::value();
	// From the tree's own map position, keeping its height above the land
	auto base = ecs::thing_map_place::Of(registry, tree);
	base.altitude = from.y - land.GetHeightAt({from.x, from.z});
	float angle = random.GameFloatRand(k_TwoPi);
	// Round the tree at a step of a sixteenth of a half turn, each time at a whole number of metres from 5 to 9 and four
	// more, two apart and wrapping round 10: 5, 7, 9, 1 and 3, say
	for (uint32_t outer = 0; outer < k_TreeAddingTurns; ++outer)
	{
		auto distance = random.GameRand(k_TreeAddingDistances) + k_TreeAddingNearest;
		for (uint32_t inner = 0; inner < k_TreeAddingTries; ++inner)
		{
			const auto spot = base + gutils::GetPosFromAngle(angle, static_cast<float>(distance));
			const glm::vec2 xz = map_coords::ToMetres(spot);
			const glm::vec3 point(xz.x, land.GetHeightAt(xz) + spot.altitude, xz.y);
			if (FreeForAddedTree(spot))
			{
				_lastTreeAddedTurn = turn;
				// The way it faces is drawn before its full size
				const float yaw = random.GameFloatRand(k_TwoPi);
				const float fullSize = k_AddedTreeFullSize + random.GameFloatRand(k_AddedTreeFullSizeMore);
				const auto added =
				    ecs::archetypes::TreeArchetype::Create(forestId, point, type, false, yaw, fullSize, k_AddedTreeStartSize);
				// The tree keeps the exact map position that it was made at
				ecs::thing_map_place::Keep(registry, added, spot);
				// Beside a forest miracle's tree it is the miracle's forest's, and goes with it
				if (const auto* magic = registry.TryGet<const MagicTree>(tree);
				    magic != nullptr && registry.Valid(magic->forest))
				{
					if (auto* forest = registry.TryGet<MagicForest>(magic->forest))
					{
						forest->trees.push_back(added);
					}
				}
				registry.SetLayoutDirty();
				SPDLOG_LOGGER_DEBUG(spdlog::get("game"),
				                    "Forest: a young tree #{} planted {} m from #{} at ({:.1f}, {:.1f}) on turn {}",
				                    entt::to_integral(added), distance, entt::to_integral(tree), point.x, point.z, turn);
				return added;
			}
			distance = (distance + 2) % 10;
		}
		angle += k_TreeAddingStepAngle;
	}
	return std::nullopt;
}

void ForestSystem::JoinForest(entt::entity tree, uint32_t forest)
{
	auto& registry = EntityRegistry();
	const auto* kind = registry.TryGet<const Tree>(tree);
	const auto* transform = registry.TryGet<const Transform>(tree);
	const bool growing = kind != nullptr && transform != nullptr && kind->madeToGrow && transform->scale.x < kind->maxSize;
	registry.AssignOrReplace<ForestMember>(tree, ForestMember {.forest = forest, .growing = growing, .listed = _treesListed++});
}

void ForestSystem::ListInForest(entt::entity tree, uint32_t forest, bool growing)
{
	EntityRegistry().AssignOrReplace<ForestMember>(
	    tree, ForestMember {.forest = forest, .growing = growing, .listed = _treesListed++});
}

void ForestSystem::ResumeCounts(uint32_t lastTreeAddedTurn, uint32_t nextLandForestId)
{
	_lastTreeAddedTurn = lastTreeAddedTurn;
	_nextLandForestId = nextLandForestId;
}

void ForestSystem::GrowForests()
{
	if (!Locator::infoConstants::has_value() || !Locator::entitiesRegistry::has_value() || !Locator::time::has_value() ||
	    !Locator::gameRandom::has_value())
	{
		return;
	}
	// A forest that went with the last tree of its forest miracle is no longer on the land
	RemoveGoneLandForests();
	auto& registry = EntityRegistry();
	auto& random = Locator::gameRandom::value();
	const auto& kinds = Locator::infoConstants::value().tree;
	const uint32_t turn = Locator::time::value().GetTurn();

	// Each forest's growing trees and how many grown ones it has, by its number
	struct Members
	{
		bool anyGrowing {false};
		size_t grown {0};
	};
	std::unordered_map<uint32_t, Members> members;
	registry.Each<const Tree, const ForestMember>([&members](const Tree& /*unused*/, const ForestMember& member) {
		auto& forest = members[member.forest];
		if (member.growing)
		{
			forest.anyGrowing = true;
		}
		else
		{
			++forest.grown;
		}
	});

	// Each forest looks only at its own trees below. The trees that it plants join it after it looked at them.
	const auto byForest = SortTreesByForest(registry);

	// The newest forest first
	std::vector<std::pair<uint32_t, entt::entity>> forests;
	registry.Each<const ForestTurns>(
	    [&forests](entt::entity forest, const ForestTurns& turns) { forests.emplace_back(turns.made, forest); });
	std::ranges::sort(forests, std::greater {});

	std::vector<entt::entity> gone;
	for (const auto& [made, forest] : forests)
	{
		auto& turns = registry.Get<ForestTurns>(forest);
		const auto* land = registry.TryGet<const LandForest>(forest);
		const auto found = members.find(turns.id);
		Members trees = found != members.end() ? found->second : Members {};
		const bool bigForest = land != nullptr && land->bigForest != entt::null && registry.Valid(land->bigForest);
		if (!trees.anyGrowing && trees.grown == 0 && !bigForest)
		{
			if (forest_growth::EmptyForestGoes(turns.emptyCountdown))
			{
				gone.push_back(forest);
			}
			continue;
		}
		// A town's forest of the lone trees about it never grows or spreads
		if (land != nullptr && land->scenic)
		{
			continue;
		}
		const auto centre = ecs::thing_map_place::Of(registry, forest);

		// Its growing trees grow, the nearest its place first; a tree that leaves them is listed among the grown ones
		if (trees.anyGrowing)
		{
			for (const auto tree : ListedTrees(registry, turns.id, true, centre, &byForest))
			{
				auto& kind = registry.Get<Tree>(tree);
				auto& transform = registry.Get<Transform>(tree);
				const auto& info = kinds.at(static_cast<size_t>(kind.type));
				const forest_growth::Kind growth {.turnsBetween = info.growsAfterNumGameTurns,
				                                  .amount = info.growthAmount,
				                                  .rainAccelerator = info.rainingAcceleratorMultiplier};
				const auto step = forest_growth::TreeStep(
				    kind.growthCountdown, kind.madeToGrow, transform.scale.x, kind.maxSize, info.growsAfterNumGameTurns, [&] {
					    // The weather and the alignment come from the map position of the tree, not from where it is drawn
					    const auto place = ecs::thing_map_place::Of(registry, tree);
					    return forest_growth::Growth(growth, WetnessAt(place, transform.position.y), LandAlignmentAt(place));
				    });
				// Only its size: what it stands in the way of stays as it was
				if (step.size.has_value())
				{
					transform.scale = glm::vec3(*step.size);
				}
				if (!step.staysGrowing)
				{
					auto& member = registry.Get<ForestMember>(tree);
					member.growing = false;
					member.listed = _treesListed++;
					++trees.grown;
				}
			}
		}

		// Now and then it spreads, a young tree growing beside one of its nearer grown trees
		const float roll = random.GameFloatRand(k_SpreadRoll);
		if (!forest_growth::Spreads(roll, turns.spreadCounter, turn - _lastTreeAddedTurn, trees.grown))
		{
			continue;
		}
		const auto grown = ListedTrees(registry, turns.id, false, centre, &byForest);
		const auto pick = random.GameRand(forest_growth::ParentDraws(grown.size()));
		if (pick < grown.size())
		{
			const auto parent = grown[pick];
			const auto added = PlantBeside(parent);
			// In a network game the player of most influence at the new tree counts a tree grown, for the winning
			// condition. The neutral player counts nothing.
			if (added.has_value() && Locator::gameEndSystem::has_value())
			{
				const auto most = MostInfluentialPlayerAt(registry, registry.Get<const Transform>(*added).position);
				if (most != PlayerNames::NEUTRAL)
				{
					Locator::gameEndSystem::value().AddToCondition(most, game_end::Condition::TreesGrown, 1);
				}
			}
			SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: forest {} spread from tree #{} on turn {}: {}", turns.id,
			                    entt::to_integral(parent), turn, added.has_value() ? "planted" : "no room");
		}
	}
	for (const auto forest : gone)
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: forest {} long empty, gone on turn {}",
		                    registry.Get<const ForestTurns>(forest).id, turn);
		registry.Destroy(forest);
	}
}

void ForestSystem::ProcessTurn()
{
	if (!Locator::infoConstants::has_value() || !Locator::entitiesRegistry::has_value())
	{
		return;
	}
	ProcessForests();
}

void ForestSystem::ProcessForests()
{
	auto& registry = EntityRegistry();
	const auto& info = Locator::infoConstants::value();
	bool resized = false;
	registry.Each<MagicForest>([&](MagicForest& forest) {
		auto* spell =
		    forest.spell != entt::null && registry.Valid(forest.spell) ? registry.TryGet<Spell>(forest.spell) : nullptr;
		const auto* trees = spell != nullptr ? magic::GetMagicInfoAs<GMagicForestInfo>(info, spell->magicType) : nullptr;
		const auto& rules = trees != nullptr ? *trees : info.magicForest.at(0);
		// Once its miracle has gone or closed down it has no strength, and may keep none of its trees
		const float strength = spell != nullptr && !spell->closedDown ? spell->processInfo.power : 0.0f;
		const auto afford =
		    forest::TreesWeCanAfford(spell != nullptr ? spell->maxObjectsToCreate : -1, rules.finalNoTrees, strength);
		std::erase_if(forest.trees, [&registry](entt::entity tree) { return !registry.Valid(tree); });
		if (afford < forest.trees.size())
		{
			// Every tree withers, and goes once it has withered away
			std::erase_if(forest.trees, [&](entt::entity tree) {
				const auto after = forest::Wither(registry.Get<const Transform>(tree).scale.y, rules.decaySpeed);
				if (!after.has_value())
				{
					RemoveTree(tree);
					return true;
				}
				// A tree that withers to a new size comes out of the map's cells at its old size and goes in again at its
				// new size. A tree that grows does not.
				if (*after != registry.Get<const Transform>(tree).scale.y)
				{
					ecs::thing_map_place::ReinsertWith(tree, [tree, size = *after]() { Resize(tree, size); });
				}
				return false;
			});
		}
		else
		{
			for (const auto tree : forest.trees)
			{
				const float scale = registry.Get<const Transform>(tree).scale.y;
				Resize(tree, forest::Grow(scale, rules.growSpeed, registry.Get<const Tree>(tree).maxSize));
			}
		}
		resized = resized || !forest.trees.empty();
		if (spell != nullptr)
		{
			spell->objectCount = static_cast<uint32_t>(forest.trees.size());
		}
	});
	// A forest that went with its last tree goes from the land at once. With no miracle left to see this, its record
	// goes too. A miracle that is still there lets go of the record at its next turn.
	std::vector<entt::entity> records;
	registry.Each<const MagicForest>([&records, &registry](entt::entity entity, const MagicForest& forest) {
		if (forest.gone &&
		    (forest.spell == entt::null || !registry.Valid(forest.spell) || !registry.AllOf<Spell>(forest.spell)))
		{
			records.push_back(entity);
		}
	});
	RemoveGoneLandForests();
	for (const auto record : records)
	{
		registry.Destroy(record);
	}
	if (resized)
	{
		registry.SetDirty();
	}
}

uint32_t ForestSystem::MakeLandForest(std::optional<uint32_t> id, glm::vec3 position, entt::entity bigForest, bool scenic)
{
	// A number given is kept, and moves the count past it when it is beyond the count (one equal to the count leaves it,
	// so the next forest without a number shares it); none takes the next
	uint32_t number = _nextLandForestId;
	if (id.has_value() && *id != 0)
	{
		number = *id;
		_nextLandForestId = land_forests::CountAfter(_nextLandForestId, number);
	}
	else
	{
		++_nextLandForestId;
	}
	auto& registry = EntityRegistry();
	const auto forest = registry.Create();
	registry.Assign<Transform>(forest, position, glm::mat3(1.0f), glm::vec3(1.0f));
	const uint32_t made = _forestsMade++;
	registry.Assign<LandForest>(forest, LandForest {.id = number, .bigForest = bigForest, .scenic = scenic, .made = made});
	registry.Assign<ForestTurns>(forest, ForestTurns {.id = number, .made = made});
	return number;
}

std::vector<entt::entity> ForestSystem::LandForests() const
{
	std::vector<std::pair<uint32_t, entt::entity>> made;
	EntityRegistry().Each<const LandForest>(
	    [&made](entt::entity forest, const LandForest& record) { made.emplace_back(record.made, forest); });
	std::ranges::sort(made, std::greater {});
	std::vector<entt::entity> forests;
	forests.reserve(made.size());
	std::ranges::transform(made, std::back_inserter(forests), [](const auto& pair) { return pair.second; });
	return forests;
}

std::optional<entt::entity> ForestSystem::LandForestOf(uint32_t id) const
{
	// Two forests can have the same number. The answer is the first in the order of LandForests, which is the newest. A
	// single walk finds it with no list and no sort.
	std::optional<std::pair<uint32_t, entt::entity>> newest;
	EntityRegistry().Each<const LandForest>([id, &newest](entt::entity forest, const LandForest& record) {
		const std::pair made {record.made, forest};
		if (record.id == id && (!newest.has_value() || made > *newest))
		{
			newest = made;
		}
	});
	if (!newest.has_value())
	{
		return std::nullopt;
	}
	return newest->second;
}

std::vector<entt::entity> ForestSystem::TreesOf(entt::entity forest, bool growing) const
{
	return TreesOfForest(forest, growing, nullptr);
}

size_t ForestSystem::TreeCountOf(entt::entity forest) const
{
	const auto& registry = EntityRegistry();
	const auto* record = registry.Valid(forest) ? registry.TryGet<const LandForest>(forest) : nullptr;
	if (record == nullptr)
	{
		return 0;
	}
	size_t count = 0;
	registry.Each<const Tree, const ForestMember, const Transform>(
	    [&count, id = record->id](entt::entity /*tree*/, const Tree& /*unused*/, const ForestMember& member,
	                              const Transform& /*unused*/) {
		    if (member.forest == id)
		    {
			    ++count;
		    }
	    });
	return count;
}

ForestTreeLists ForestSystem::ListTreesOfForests(std::span<const entt::entity> forests) const
{
	const auto& registry = EntityRegistry();
	ForestTreeLists lists;
	for (const auto forest : forests)
	{
		if (const auto* record = registry.Valid(forest) ? registry.TryGet<const LandForest>(forest) : nullptr)
		{
			lists.try_emplace(record->id);
		}
	}
	if (lists.empty())
	{
		return lists;
	}
	// The trees go into their lists in the order of the walk that ListedTrees does
	registry.Each<const Tree, const ForestMember, const Transform>(
	    [&lists](entt::entity tree, const Tree& /*unused*/, const ForestMember& member, const Transform& /*unused*/) {
		    if (const auto found = lists.find(member.forest); found != lists.end())
		    {
			    found->second.push_back(tree);
		    }
	    });
	return lists;
}

std::vector<entt::entity> ForestSystem::ListedTreesOf(entt::entity forest, bool growing, const ForestTreeLists& lists) const
{
	return TreesOfForest(forest, growing, &lists);
}

std::vector<entt::entity> ForestSystem::TreesOfForest(entt::entity forest, bool growing, const ForestTreeLists* lists) const
{
	const auto& registry = EntityRegistry();
	const auto* record = registry.Valid(forest) ? registry.TryGet<const LandForest>(forest) : nullptr;
	if (record == nullptr)
	{
		return {};
	}
	// For a forest that is not in the lists, the search walks all the trees
	const auto* listed = lists != nullptr && lists->contains(record->id) ? lists : nullptr;
	return ListedTrees(registry, record->id, growing, ecs::thing_map_place::Of(registry, forest), listed);
}

float ForestSystem::WoodOf(entt::entity forest) const
{
	const auto& registry = EntityRegistry();
	const auto* record = registry.Valid(forest) ? registry.TryGet<const LandForest>(forest) : nullptr;
	if (record == nullptr || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	// The big forest's wood, then its growing trees', then its grown trees', none of it truncated
	float wood = 0.0f;
	if (record->bigForest != entt::null && registry.Valid(record->bigForest))
	{
		if (const auto* big = registry.TryGet<const BigForest>(record->bigForest))
		{
			wood += big_forest::WoodValue(ecs::world_objects::LifeOf(record->bigForest), big->wood);
		}
	}
	for (const bool growing : {true, false})
	{
		for (const auto tree : TreesOf(forest, growing))
		{
			wood += TreeWoodOf(tree);
		}
	}
	return wood;
}

float ForestSystem::TreeWoodOf(entt::entity tree) const
{
	const auto& registry = EntityRegistry();
	const auto* kind = registry.Valid(tree) ? registry.TryGet<const Tree>(tree) : nullptr;
	const auto* transform = kind != nullptr ? registry.TryGet<const Transform>(tree) : nullptr;
	if (transform == nullptr || !Locator::infoConstants::has_value())
	{
		return 0.0f;
	}
	const auto& info = Locator::infoConstants::value();
	const auto* magic = registry.TryGet<const MagicTree>(tree);
	return ecs::store_rules::TreeWoodValue(ecs::world_objects::LifeOf(tree), magic != nullptr ? magic->woodMultiplier : 1.0f,
	                                       info.tree.at(static_cast<size_t>(kind->type)).woodValue, transform->scale.x,
	                                       registry.Context().mapScriptGlobals.landBalance.at(5));
}

glm::vec3 ForestSystem::NearestPointOf(entt::entity forest, glm::vec3 to) const
{
	const auto& registry = EntityRegistry();
	const auto& record = registry.Get<const LandForest>(forest);
	if (record.bigForest != entt::null && registry.Valid(record.bigForest))
	{
		// On the big forest's edge towards the point, in whole map units
		const auto edge = NearestMapPointOf(forest, map_coords::FromMetres(glm::xz(to)));
		return {map_coords::ToMetres(edge.x), registry.Get<const Transform>(record.bigForest).position.y,
		        map_coords::ToMetres(edge.z)};
	}
	return registry.Get<const Transform>(forest).position;
}

uint32_t ForestSystem::ForestNumberOf(entt::entity bigForest) const
{
	uint32_t number = 0;
	EntityRegistry().Each<const LandForest>([&number, bigForest](const LandForest& record) {
		if (number == 0 && record.bigForest == bigForest)
		{
			number = record.id;
		}
	});
	return number;
}

uint32_t ForestSystem::TakeBigForestWood(entt::entity bigForest, uint32_t amount)
{
	auto& registry = EntityRegistry();
	auto* big = registry.Valid(bigForest) ? registry.TryGet<BigForest>(bigForest) : nullptr;
	if (big == nullptr || !Locator::infoConstants::has_value())
	{
		return 0;
	}
	const auto& kind = Locator::infoConstants::value().bigForest.at(static_cast<size_t>(big->type));
	auto& transform = registry.Get<Transform>(bigForest);
	const auto taken =
	    big_forest::TakeWood(ecs::world_objects::LifeOf(bigForest), big->wood, transform.scale.x, kind.woodValue, amount);
	big->wood = taken.woodLeft;
	if (taken.usedUp)
	{
		// Used up, it goes from the land and leaves nothing behind. Its forest stays, an ordinary forest now, with the
		// trees it planted; empty, it goes some while later.
		registry.Each<LandForest>([bigForest](LandForest& record) {
			if (record.bigForest == bigForest)
			{
				record.bigForest = entt::null;
			}
		});
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: big forest #{} used up", entt::to_integral(bigForest));
		ecs::world_objects::Remove(bigForest);
		registry.SetLayoutDirty();
		return taken.taken;
	}
	if (taken.shrinksTo.has_value())
	{
		// Drawn and walked round at its new size, then a young pine is planted round its new edge. The size changes
		// only when it is a new size. The big forest leaves the map's cells at its old size and goes in at its new size.
		if (transform.scale.x != *taken.shrinksTo)
		{
			ecs::thing_map_place::ReinsertWith(bigForest, [&registry, &transform, &kind, bigForest, &taken]() {
				transform.scale = glm::vec3(*taken.shrinksTo);
				const auto [centre, radius] = ecs::archetypes::GetFixedObstacleBoundingCircle(kind.meshId, transform);
				registry.AssignOrReplace<Fixed>(bigForest, centre, radius);
			});
		}
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: big forest #{} shrinks to {:.3f} with {:.1f} wood left",
		                    entt::to_integral(bigForest), *taken.shrinksTo, taken.woodLeft);
		PlantPineAround(bigForest);
		registry.SetLayoutDirty();
	}
	registry.SetDirty();
	return taken.taken;
}

std::optional<entt::entity> ForestSystem::PlantPineAround(entt::entity bigForest)
{
	auto& registry = EntityRegistry();
	if (!Locator::gameRandom::has_value() || !Locator::terrainSystem::has_value() || !Locator::entitiesMap::has_value())
	{
		return std::nullopt;
	}
	auto& random = Locator::gameRandom::value();
	const auto& land = Locator::terrainSystem::value();
	const auto& map = Locator::entitiesMap::value();
	// Its edge at its size now, about its own place
	const float edge = object_measures::TwoDRadius(registry, bigForest);
	const glm::vec3 from = registry.Get<const Transform>(bigForest).position;
	auto base = ecs::thing_map_place::Of(registry, bigForest);
	base.altitude = from.y - land.GetHeightAt({from.x, from.z});
	for (uint32_t attempt = 0; attempt < big_forest::k_PineTries; ++attempt)
	{
		const auto spot = base + gutils::GetPosFromAngle(random.GameFloatRand(k_TwoPi), edge);
		const glm::vec2 xz = map_coords::ToMetres(spot);
		const glm::vec3 point(xz.x, land.GetHeightAt(xz) + spot.altitude, xz.y);
		if (!IsLand(spot))
		{
			continue;
		}
		// In the base game, a thing in the spot's cell that stands near enough keeps the pine away. The distance is between
		// the two map positions, in the map's units. In Creature Isle, the test for each new tree decides.
		const auto blockedByClearance = [&registry, &map, &spot] {
			const auto inCell = map.GetAllInCell(map_coords::Cell(spot));
			return std::ranges::any_of(inCell, [&registry, &spot](entt::entity thing) {
				return registry.AllOf<Transform>(thing) &&
				       big_forest::BlocksPine(spot, ecs::thing_map_place::Of(registry, thing),
				                              object_measures::TwoDRadius(registry, thing));
			});
		};
		const bool blocked =
		    _pineSpotRule == big_forest::PineSpotRule::FixedOutline ? !FreeForAddedTree(spot) : blockedByClearance();
		if (blocked)
		{
			continue;
		}
		// Its full size is drawn before the way it faces
		const float fullSize = big_forest::k_PineFullSize + random.GameFloatRand(big_forest::k_PineFullSizeMore);
		const float yaw = random.GameFloatRand(k_TwoPi);
		const auto pine = ecs::archetypes::TreeArchetype::Create(ForestNumberOf(bigForest), point, TreeInfo::Pine, false, yaw,
		                                                         fullSize, big_forest::k_PineStartSize);
		ecs::thing_map_place::Keep(registry, pine, spot);
		registry.SetLayoutDirty();
		return pine;
	}
	return std::nullopt;
}

std::optional<entt::entity> ForestSystem::TreeFromBigForest(entt::entity bigForest)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(bigForest) || !registry.AllOf<BigForest>(bigForest) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	// Known before the wood is taken, which may use the big forest up
	const uint32_t forest = ForestNumberOf(bigForest);
	const glm::vec3 place = registry.Get<const Transform>(bigForest).position;
	TakeBigForestWood(bigForest, TreeInfoOf(TreeInfo::Conifer).woodValue);
	const auto tree =
	    ecs::archetypes::TreeArchetype::Create(forest, place, TreeInfo::Conifer, false, big_forest::k_GivenTreeFacing,
	                                           big_forest::k_GivenTreeSize, big_forest::k_GivenTreeSize);
	registry.SetLayoutDirty();
	return tree;
}

void ForestSystem::AssignForestsToTowns()
{
	auto& registry = EntityRegistry();
	std::vector<entt::entity> towns;
	registry.Each<const Town>([&towns](entt::entity town, const Town&) { towns.push_back(town); });
	for (const auto town : towns)
	{
		AssignForestsToTown(town);
	}
}

void ForestSystem::AssignForestsToTown(entt::entity townEntity)
{
	auto& registry = EntityRegistry();
	if (!Locator::infoConstants::has_value() || !registry.Valid(townEntity) || !registry.AllOf<Town>(townEntity))
	{
		return;
	}
	const float reach = Locator::infoConstants::value().town.maxDistanceForTownForest;
	// The distance starts at the main storage pit of the town. A town with no main storage pit gets its temporary pile
	// for wood beside its gathering place, and the distance starts at the edge of that pile nearest the town.
	// All places are map positions: the place of the pit, or the edge of the pile nearest the place of the town.
	std::optional<map_coords::MapCoords> from;
	if (const auto pit = ecs::construction::StoragePitOf(townEntity); pit.has_value())
	{
		from = ecs::thing_map_place::Of(registry, *pit);
	}
	if (!from.has_value() && Locator::townSystem::has_value())
	{
		if (const auto store = Locator::townSystem::value().TemporaryStorePile(
		        townEntity, ecs::thing_map_place::Of(registry, townEntity), ResourceType::Wood);
		    store.has_value())
		{
			from = store->edge;
		}
	}
	auto& listed = registry.AssignOrReplace<TownForests>(townEntity);
	if (!from.has_value())
	{
		return;
	}
	// The distances are in whole map units. The land's forests are met newest first, and the town puts each forest that
	// is near enough at the front of its list.
	const auto forests = LandForests();
	const auto& fromCoords = *from;
	std::vector<ecs::land_forests::TownMeasure> measures;
	measures.reserve(forests.size());
	for (const auto forest : forests)
	{
		measures.push_back({.distance = gutils::GetDistanceInMetres(NearestMapPointOf(forest, fromCoords), fromCoords),
		                    .wood = WoodOf(forest)});
	}
	for (const auto i : ecs::land_forests::TownList(measures, reach))
	{
		listed.forests.push_back(forests.at(i));
	}
}

std::optional<entt::entity> ForestSystem::NearestTownForest(entt::entity town, const map_coords::MapCoords& place) const
{
	const auto& registry = EntityRegistry();
	const auto* listed = town != entt::null && registry.Valid(town) ? registry.TryGet<const TownForests>(town) : nullptr;
	if (listed == nullptr || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& here = place;
	std::vector<entt::entity> forests;
	std::vector<ecs::villager_work::ForestCandidate> candidates;
	for (const auto forest : listed->forests)
	{
		const auto* record = registry.Valid(forest) ? registry.TryGet<const LandForest>(forest) : nullptr;
		if (record == nullptr)
		{
			continue;
		}
		// Inside a big forest the forest is right there; outside it, at its edge. The distances are in whole map units.
		float distance = 0.0f;
		if (record->bigForest != entt::null && registry.Valid(record->bigForest))
		{
			const auto& at = registry.Get<const Transform>(record->bigForest).position;
			if (gutils::GetDistanceInMetres(map_coords::FromMetres(glm::xz(at)), here) >
			    object_measures::TwoDRadius(registry, record->bigForest))
			{
				distance = gutils::GetDistanceInMetres(NearestMapPointOf(forest, here), here);
			}
		}
		else
		{
			distance = gutils::GetDistanceInMetres(NearestMapPointOf(forest, here), here);
		}
		forests.push_back(forest);
		candidates.push_back({.distance = distance, .scenic = record->scenic});
	}
	const auto best = ecs::villager_work::NearestTownForest(
	    candidates, static_cast<float>(Locator::infoConstants::value().town.maxDistanceForTownForest));
	return best.has_value() ? std::optional(forests.at(*best)) : std::nullopt;
}

std::optional<entt::entity> ForestSystem::NearestForestWithTrees(const map_coords::MapCoords& place, float reach) const
{
	const auto& registry = EntityRegistry();
	const auto forests = LandForests();
	std::vector<ecs::land_forests::ReachMeasure> measures;
	measures.reserve(forests.size());
	for (const auto forest : forests)
	{
		measures.push_back({.distance = gutils::GetDistanceInMetres(place, ecs::thing_map_place::Of(registry, forest)),
		                    .fits = !TreesOf(forest, false).empty() || !TreesOf(forest, true).empty()});
	}
	const auto nearest = ecs::land_forests::NearestWithin(measures, reach);
	return nearest.has_value() ? std::optional(forests.at(*nearest)) : std::nullopt;
}

bool ForestSystem::RemoveEmptyForestNear(const map_coords::MapCoords& place, float reach)
{
	auto& registry = EntityRegistry();
	const auto forests = LandForests();
	std::vector<ecs::land_forests::ReachMeasure> measures;
	measures.reserve(forests.size());
	for (const auto forest : forests)
	{
		const auto& record = registry.Get<const LandForest>(forest);
		const bool hasBigForest = record.bigForest != entt::null && registry.Valid(record.bigForest);
		measures.push_back({.distance = gutils::GetDistanceInMetres(place, ecs::thing_map_place::Of(registry, forest)),
		                    .fits = !hasBigForest && TreesOf(forest, false).empty() && TreesOf(forest, true).empty()});
	}
	const auto found = ecs::land_forests::NearestWithin(measures, reach);
	if (!found.has_value())
	{
		return false;
	}
	const auto nearest = forests.at(*found);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Forest: empty forest {} removed by a forester",
	                    registry.Get<const LandForest>(nearest).id);
	registry.Destroy(nearest);
	return true;
}

std::optional<entt::entity> ForestSystem::CentreTreeOf(entt::entity forest) const
{
	return CentreTreeOfForest(forest, nullptr);
}

std::optional<entt::entity> ForestSystem::ListedCentreTreeOf(entt::entity forest, const ForestTreeLists& lists) const
{
	return CentreTreeOfForest(forest, &lists);
}

std::optional<entt::entity> ForestSystem::CentreTreeOfForest(entt::entity forest, const ForestTreeLists* lists) const
{
	const auto& registry = EntityRegistry();
	if (!registry.Valid(forest) || !registry.AllOf<LandForest>(forest))
	{
		return std::nullopt;
	}
	const auto grown = TreesOfForest(forest, false, lists);
	const auto growing = TreesOfForest(forest, true, lists);
	// The distances go through the map positions, as the lists of the forest measure them
	const auto centre = ecs::thing_map_place::Of(registry, forest);
	const auto distanceTo = [&](const std::vector<entt::entity>& trees) -> std::optional<float> {
		if (trees.empty())
		{
			return std::nullopt;
		}
		return gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, trees.front()), centre);
	};
	const auto pick = ecs::villager_work::CentreTree(distanceTo(grown), distanceTo(growing));
	if (!pick.has_value())
	{
		return std::nullopt;
	}
	return *pick == 0 ? grown.front() : growing.front();
}

std::optional<map_coords::MapCoords> ForestSystem::ForestLair(AnimalInfo kind, const map_coords::MapCoords& from) const
{
	// The distances and the lair are map positions: the animal's own, and those of the forests and the trees
	const auto& registry = EntityRegistry();
	const auto placeOf = [&registry](entt::entity thing) { return ecs::thing_map_place::Of(registry, thing); };
	const auto distanceTo = [&from, &placeOf](entt::entity thing) { return gutils::GetDistance(from, placeOf(thing)); };
	if (kind == AnimalInfo::Wolf)
	{
		// A wolf's flock goes to the nearest big forest first
		std::vector<entt::entity> bigForests;
		std::vector<int32_t> distances;
		registry.Each<const BigForest, const Transform>([&](entt::entity big, const BigForest&, const Transform&) {
			bigForests.push_back(big);
			distances.push_back(distanceTo(big));
		});
		if (const auto nearest = ecs::land_forests::Nearest(distances))
		{
			return placeOf(bigForests[*nearest]);
		}
	}
	// Then the forest the flock's rule chooses, at its grown tree nearest its place
	const auto forests = LandForests();
	std::vector<float> scores;
	std::ranges::transform(forests, std::back_inserter(scores),
	                       [&](entt::entity forest) { return ecs::land_forests::LairScore(distanceTo(forest)); });
	// A tiger with no drinking water near it stops the search at the first forest that replaces another. Only a third
	// forest can make a difference.
	const bool onlyOneChange = kind == AnimalInfo::Tiger && forests.size() > 2 &&
	                           !ecs::drinking_water::Find(from, ecs::land_forests::k_TigerWaterReach).has_value();
	if (const auto chosen = ecs::land_forests::LairForest(scores, onlyOneChange))
	{
		const auto grown = TreesOf(forests[*chosen], false);
		if (!grown.empty())
		{
			return placeOf(grown.front());
		}
	}
	if (kind == AnimalInfo::Wolf)
	{
		// Else the nearest tree of all
		std::vector<entt::entity> trees;
		std::vector<int32_t> distances;
		registry.Each<const Tree, const Transform>([&](entt::entity tree, const Tree&, const Transform&) {
			trees.push_back(tree);
			distances.push_back(distanceTo(tree));
		});
		if (const auto nearest = ecs::land_forests::Nearest(distances))
		{
			return placeOf(trees[*nearest]);
		}
	}
	// Else where the animal is
	return from;
}

void ForestSystem::MakeScenicForests()
{
	if (!Locator::infoConstants::has_value() || !Locator::entitiesMap::has_value())
	{
		return;
	}
	auto& registry = EntityRegistry();
	const auto& map = Locator::entitiesMap::value();
	const float reach = Locator::infoConstants::value().town.maxDistanceForTownForest + ecs::scenic_forest::k_Beyond;
	// Where each scenic forest was made, by its number
	std::unordered_map<uint32_t, glm::vec2> centres;
	registry.Each<const Town>([&centres](entt::entity, const Town& town) {
		if (town.scenicForest.has_value())
		{
			centres[*town.scenicForest] = town.scenicForestCentre;
		}
	});
	// The towns go in the order of the game's list of all the towns, the town made last first. A tree goes to the first
	// town that takes it.
	for (const auto townEntity : ecs::player_towns::AllMadeNewestFirst(registry))
	{
		auto& town = registry.Get<Town>(townEntity);
		// The town's centre is the middle of the ground that it keeps as covered by its buildings and fields
		const auto middle = ecs::town_area::Centre(town.area);
		const auto centre = map_coords::ToMetres(middle);
		std::optional<uint32_t> forest = town.scenicForest;
		for (const auto& coords : ecs::scenic_forest::Walk(middle, reach))
		{
			const glm::ivec2 cell = map_coords::Cell(coords);
			if (!map_coords::InBounds(cell))
			{
				continue;
			}
			for (const auto tree : map.GetAllInCell(cell))
			{
				if (!registry.AllOf<Tree, Transform>(tree))
				{
					continue;
				}
				const auto& position = registry.Get<const Transform>(tree).position;
				ecs::scenic_forest::Tree seen {.at = {position.x, position.z}};
				if (const auto* member = registry.TryGet<const ForestMember>(tree))
				{
					seen.inForest = true;
					if (const auto other = centres.find(member->forest); other != centres.end())
					{
						seen.scenicCentre = other->second;
					}
				}
				if (!ecs::scenic_forest::Takes(seen, centre))
				{
					continue;
				}
				// The forest is made, about the town's centre, at the first tree it takes
				if (!forest.has_value())
				{
					const float height =
					    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(centre) : 0.0f;
					forest = MakeLandForest(std::nullopt, {centre.x, height, centre.y}, entt::null, true);
					centres[*forest] = centre;
					town.scenicForestCentre = centre;
				}
				JoinForest(tree, *forest);
			}
		}
		town.scenicForest = forest;
	}
}

void ForestSystem::Reset()
{
	_lastTreeAddedTurn = 0;
	_nextLandForestId = 1;
	_forestsMade = 0;
	_treesListed = 0;
}
