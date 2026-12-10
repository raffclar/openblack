/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The villagers' reactions to the shields: a shield standing, being struck and being destroyed. Each reaction is spread
// to the villagers in its reach as it is made and then whenever its turn comes round among all the land's reactions;
// a villager takes one up by its priority and cooldown, and keeps it for as long as its kind says.

#define LOCATOR_IMPLEMENTATIONS 1

#include <cmath>

#include <algorithm>
#include <bit>
#include <numbers>

#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/PortableMath.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownAggression.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerHiding.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WallHugRules.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/ReactionRules.h"
#include "Magic/ReactionTimingRules.h"
#include "Magic/ShieldRules.h"
#include "Magic/VillagerReactionRules.h"
#include "MagicShieldSystem.h"
#include "VillagerCover.h"
#include "VillagerHome.h"
#include "VillagerReactions.h"
#include "VillagerShieldShelter.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace shield = openblack::magic::shield;
namespace villager_reaction = openblack::magic::villager_reaction;

namespace
{
/// A villager switches to a more urgent reaction once it has been at its last kind this many seconds
constexpr uint32_t k_SwitchSeconds = 10;
constexpr uint32_t k_TurnsPerSecond = 10;

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

const InfoConstants& Info()
{
	return Locator::infoConstants::value();
}

uint32_t GameTurn()
{
	return Locator::time::has_value() ? static_cast<uint32_t>(Locator::time::value().GetTurn()) : 0;
}

const ReactionInfo& RowOf(Reaction type)
{
	return Info().reaction.at(static_cast<size_t>(type));
}

villager_reaction::Distance DistanceOf(Reaction type)
{
	const auto& row = RowOf(type);
	return {.maxDistance = row.maxReactionDistance, .importance = row.howImportantIsDistance};
}

const GVillagerInfo& VillagerInfoOf(const Villager& villager)
{
	return Info().villager.at(static_cast<size_t>(RowOf(villager, GVillagerInfo::Find)));
}

/// Whether a villager's kind takes up a kind of reaction at all
bool KindReacts(const Villager& villager, Reaction type)
{
	constexpr size_t k_Kinds = sizeof(IsReacting) / sizeof(uint32_t);
	const auto flags = std::bit_cast<std::array<uint32_t, k_Kinds>>(VillagerInfoOf(villager).isReacting);
	const auto index = static_cast<size_t>(type);
	return index < flags.size() && flags.at(index) != 0;
}

/// A villager's town, its significance of protection and the turns since it was last attacked
struct TownState
{
	bool hasTown {false};
	float protection {0.0f};
	uint32_t sinceAttacked {0};
};
TownState TownStateOf(const Villager& villager)
{
	auto& registry = EntityRegistry();
	TownState state;
	if (villager.town == entt::null || !registry.Valid(villager.town))
	{
		return state;
	}
	state.hasTown = true;
	state.protection = ecs::villager_shield::ProtectionSignificance(villager.town);
	const auto* aggression = registry.TryGet<const TownAggression>(villager.town);
	state.sinceAttacked = GameTurn() - (aggression != nullptr ? aggression->record.lastTurn : 0u);
	return state;
}

/// The shield a reaction is to, while a miracle keeps it: also while its dome fades after its miracle closed down
const MagicShield* StandingShield(const MagicShieldSystemInterface& shields, entt::entity object)
{
	auto& registry = EntityRegistry();
	if (object == entt::null || !registry.Valid(object))
	{
		return nullptr;
	}
	const auto* found = registry.TryGet<const MagicShield>(object);
	return found != nullptr && (found->spell != entt::null || shields.KeeperOf(object) != entt::null) ? found : nullptr;
}

glm::vec2 PositionOf(entt::entity entity)
{
	return glm::xz(EntityRegistry().Get<const Transform>(entity).position);
}
} // namespace

void MagicShieldSystem::RestoreReaction(entt::entity object, uint32_t id, Reaction type, float reach, uint32_t firstReacted,
                                        std::span<const RestoredTaker> villagers)
{
	auto& registry = EntityRegistry();
	auto* shieldObject = id != 0 && registry.Valid(object) ? registry.TryGet<MagicShield>(object) : nullptr;
	if (shieldObject == nullptr)
	{
		return;
	}
	_reactions.insert_or_assign(
	    id, ShieldReaction {.object = object, .type = type, .radius = reach, .firstReacted = firstReacted, .reacting = {}});
	if (type == Reaction::ReactToMagicShield)
	{
		shieldObject->reaction = id;
	}
	else if (type == Reaction::ReactToMagicShieldStruck)
	{
		shieldObject->struckReaction = id;
	}
	const auto centre = map_coords::WholeXZ(map_coords::FromMetres(PositionOf(object)));
	for (const auto& [villager, lookAt] : villagers)
	{
		if (!registry.Valid(villager) || !registry.AllOf<LivingAction>(villager) ||
		    registry.AllOf<VillagerShieldReaction>(villager))
		{
			continue;
		}
		// A villager that takes up the strikes on a shield keeps to the reaction to the shield standing, as when it takes
		// the strikes up. A villager that takes up the fall of a shield watches no shield.
		auto held = id;
		auto heldType = type;
		if (type == Reaction::ReactToMagicShieldStruck)
		{
			if (!_reactions.contains(shieldObject->reaction))
			{
				continue;
			}
			held = shieldObject->reaction;
			heldType = Reaction::ReactToMagicShield;
		}
		// It looks at the point of the file. A villager that the file gives no point looks at the centre of the shield.
		registry.Assign<VillagerShieldReaction>(
		    villager, VillagerShieldReaction {.reaction = held,
		                                      .type = heldType,
		                                      .shield = heldType == Reaction::ReactToMagicShieldDestroyed ? entt::null : object,
		                                      .lookAt = lookAt.value_or(centre)});
		_reactions.at(held).reacting.push_back(villager);
	}
}

entt::entity MagicShieldSystem::MiracleOf(const ShieldReaction& reaction) const
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(reaction.object))
	{
		return entt::null;
	}
	if (registry.AllOf<Spell>(reaction.object))
	{
		return reaction.object;
	}
	const auto* shieldObject = registry.TryGet<const MagicShield>(reaction.object);
	if (shieldObject == nullptr)
	{
		return entt::null;
	}
	return shieldObject->spell != entt::null ? shieldObject->spell : KeeperOf(reaction.object);
}

std::optional<glm::vec3> MagicShieldSystem::CentreOf(const ShieldReaction& reaction) const
{
	auto& registry = EntityRegistry();
	// The reactions to the strikes and to the fall are at the place of the miracle: where it was cast, or where its
	// last event was, such as the last strike on its dome
	if (reaction.type != Reaction::ReactToMagicShield)
	{
		const auto miracle = MiracleOf(reaction);
		if (const auto* spell = registry.Valid(miracle) ? registry.TryGet<const Spell>(miracle) : nullptr; spell != nullptr)
		{
			const auto& place = spell->place;
			return Locator::terrainSystem::has_value()
			           ? map_coords::ToWorld(Locator::terrainSystem::value(), place)
			           : glm::vec3(map_coords::ToMetres(place.x), place.altitude, map_coords::ToMetres(place.z));
		}
	}
	if (!registry.Valid(reaction.object) || registry.AllOf<Spell>(reaction.object))
	{
		return std::nullopt;
	}
	const auto* transform = registry.TryGet<const Transform>(reaction.object);
	return transform != nullptr ? std::optional(transform->position) : std::nullopt;
}

std::optional<map_coords::MapCoords> MagicShieldSystem::CentreMapPlaceOf(const ShieldReaction& reaction) const
{
	auto& registry = EntityRegistry();
	if (reaction.type != Reaction::ReactToMagicShield)
	{
		const auto miracle = MiracleOf(reaction);
		if (const auto* spell = registry.Valid(miracle) ? registry.TryGet<const Spell>(miracle) : nullptr; spell != nullptr)
		{
			return map_coords::MapCoords {.x = spell->place.x, .z = spell->place.z};
		}
	}
	if (!registry.Valid(reaction.object) || registry.AllOf<Spell>(reaction.object) ||
	    !registry.AllOf<Transform>(reaction.object))
	{
		return std::nullopt;
	}
	return ecs::thing_map_place::Of(registry, reaction.object);
}

void MagicShieldSystem::PassToMiracle(entt::entity object, entt::entity miracle)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(miracle) || !registry.AllOf<Spell>(miracle))
	{
		return;
	}
	std::vector<uint32_t> ids;
	for (const auto& [id, reaction] : _reactions)
	{
		if (reaction.object == object && reaction.type != Reaction::ReactToMagicShield)
		{
			ids.push_back(id);
		}
	}
	// In the order of their numbers: the order of the map is different on each C++ library
	std::ranges::sort(ids);
	for (const auto id : ids)
	{
		_reactions.at(id).object = miracle;
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().SetInitiator(id, miracle);
		}
	}
}

void MagicShieldSystem::RemoveReactionsOfGoneMiracles()
{
	auto& registry = EntityRegistry();
	std::vector<uint32_t> ids;
	for (const auto& [id, reaction] : _reactions)
	{
		if (!registry.Valid(reaction.object))
		{
			ids.push_back(id);
		}
	}
	// In the order of their numbers: the order of the map is different on each C++ library
	std::ranges::sort(ids);
	for (const auto id : ids)
	{
		RemoveReaction(id, true);
	}
}

uint32_t MagicShieldSystem::CreateReaction(entt::entity object, Reaction type, glm::vec3 position, float multiplier)
{
	auto& registry = EntityRegistry();
	const auto& shieldObject = registry.Get<const MagicShield>(object);
	const auto magicType = shieldObject.kind == MagicShield::Kind::Physical ? MagicType::PhysicalShield : MagicType::Shield;
	uint32_t id = 0;
	if (Locator::reactionSystem::has_value())
	{
		id = Locator::reactionSystem::value().Create(
		    {.initiator = object,
		     .type = type,
		     .player = shieldObject.player,
		     .position = position,
		     .impressiveValue = magic::GetMagicEffectInfo(Info(), magicType).impressiveValue * multiplier,
		     .power = 1.0f,
		     .magicType = MagicType::None,
		     .casterCreature = entt::null,
		     .reach = std::nullopt,
		     // The two kinds of shield are the same miracle, and each kind impresses as a miracle does
		     .balance = ReactionSystemInterface::Balance::Miracles});
	}
	_reactions.insert_or_assign(
	    id, ShieldReaction {
	            .object = object, .type = type, .radius = RowOf(type).maxReactionDistance, .firstReacted = 0, .reacting = {}});
	// Spread once at once
	SpreadReaction(id);
	return id;
}

void MagicShieldSystem::RemoveReaction(uint32_t id, bool setState)
{
	const auto found = _reactions.find(id);
	if (found == _reactions.end())
	{
		return;
	}
	const auto reacting = found->second.reacting;
	for (const auto villager : reacting)
	{
		StopReacting(villager, setState);
	}
	_reactions.erase(id);
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().Remove(id);
	}
}

void MagicShieldSystem::RemoveReactions(entt::entity object, Reaction type)
{
	std::vector<uint32_t> ids;
	for (const auto& [id, reaction] : _reactions)
	{
		if (reaction.object == object && reaction.type == type)
		{
			ids.push_back(id);
		}
	}
	// In the order of their numbers: the order of the map is different on each C++ library
	std::ranges::sort(ids);
	for (const auto id : ids)
	{
		RemoveReaction(id, true);
	}
}

void MagicShieldSystem::ProcessReactions()
{
	if (!Locator::reactionSystem::has_value())
	{
		return;
	}
	// One of the land's reactions a turn, in turn. A reaction out of the list does not get a turn.
	std::vector<uint32_t> all;
	for (const auto& reaction : Locator::reactionSystem::value().GetReactions())
	{
		if (reaction.listed)
		{
			all.push_back(reaction.id);
		}
	}
	if (all.empty())
	{
		return;
	}
	_cursor %= all.size();
	const auto id = all[_cursor];
	++_cursor;
	const auto found = _reactions.find(id);
	if (found == _reactions.end())
	{
		return;
	}
	auto& reaction = found->second;
	// Being struck runs out once its people have had their turns since the first of them took it up
	if (reaction.type == Reaction::ReactToMagicShieldStruck && reaction.firstReacted != 0 &&
	    GameTurn() - reaction.firstReacted > RowOf(reaction.type).numGameTurnsForNormalThingsToReact)
	{
		RemoveReaction(id, true);
		return;
	}
	SpreadReaction(id);
}

void MagicShieldSystem::SpreadReaction(uint32_t id)
{
	if (!Locator::entitiesMap::has_value())
	{
		return;
	}
	auto& registry = EntityRegistry();
	const auto& reaction = _reactions.at(id);
	const auto at = CentreOf(reaction);
	if (!at.has_value())
	{
		return;
	}
	const auto centre = glm::xz(*at);
	const auto& map = Locator::entitiesMap::value();
	const auto cells = map_coords::CellSpiralSize(reaction.radius);
	map_coords::Spiral spiral;
	glm::ivec2 offset(0);
	std::vector<entt::entity> reached;
	for (int32_t i = 0; i < cells; ++i)
	{
		if (i > 0)
		{
			const auto& step = spiral.Next();
			offset += glm::ivec2(step.x, step.z);
		}
		const auto point = centre + glm::vec2(offset) * map_coords::k_CellSize;
		const float extent = static_cast<float>(map_coords::k_MapCells) * map_coords::k_CellSize;
		if (point.x < 0.0f || point.y < 0.0f || point.x >= extent || point.y >= extent ||
		    glm::length(glm::vec2(offset) * map_coords::k_CellSize) > reaction.radius)
		{
			continue;
		}
		for (const auto mobile : map.GetMobileInGridCell(ecs::MapInterface::GetGridCell(point)))
		{
			if (registry.AllOf<Villager>(mobile))
			{
				reached.push_back(mobile);
			}
		}
	}
	for (const auto villager : reached)
	{
		if (_reactions.contains(id))
		{
			ApplyToVillager(villager, id);
		}
	}
}

bool MagicShieldSystem::Blocked(glm::vec3 living, glm::vec3 source) const
{
	auto& registry = EntityRegistry();
	bool blocked = false;
	registry.Each<const ShieldDome, const Transform>([&](const ShieldDome& dome, const Transform& transform) {
		const auto volume = shield::VolumeOf(dome.halfExtent, dome.solidScale);
		const auto centre = glm::xz(transform.position);
		const float land =
		    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(glm::xz(source)) : 0.0f;
		const bool livingInside = glm::distance(glm::xz(living), centre) < volume.radius;
		const bool sourceInside = shield::InsideDome(volume, glm::distance(glm::xz(source), centre), source.y - land);
		blocked = blocked || (livingInside && !sourceInside);
	});
	return blocked;
}

uint8_t MagicShieldSystem::PriorityFor(entt::entity villager, const ShieldReaction& reaction, float distance) const
{
	auto& registry = EntityRegistry();
	const auto& person = registry.Get<const Villager>(villager);
	auto priority = static_cast<uint8_t>(RowOf(reaction.type).priority);
	switch (reaction.type)
	{
	case Reaction::ReactToMagicShield:
	{
		if (StandingShield(*this, reaction.object) == nullptr)
		{
			return 0;
		}
		const auto town = TownStateOf(person);
		priority = shield::VillagerPriority(priority, town.hasTown, town.protection, town.sinceAttacked,
		                                    VillagerInfoOf(person).numGameTurnsAfterAggressionInterestedInShield);
		break;
	}
	case Reaction::ReactToMagicShieldStruck:
	{
		// Only those sheltering under it, and not yet looking at where it was struck
		const auto* current = registry.TryGet<const VillagerShieldReaction>(villager);
		const auto* action = registry.TryGet<const LivingAction>(villager);
		const bool amazed =
		    action != nullptr && Locator::livingActionSystem::value().VillagerGetState(*action, LivingAction::Index::Top) ==
		                             VillagerStates::AmazedByMagicShieldReaction;
		const auto centre = CentreOf(reaction);
		if (current == nullptr || !amazed || !centre.has_value() ||
		    current->lookAt == map_coords::WholeXZ(map_coords::FromMetres(glm::xz(*centre))))
		{
			return 0;
		}
		break;
	}
	default:
		break;
	}
	return villager_reaction::Priority(priority, KindReacts(person, reaction.type), DistanceOf(reaction.type), distance);
}

uint32_t MagicShieldSystem::AgainTurnsFor(entt::entity villager, const ShieldReaction& reaction, float distance) const
{
	auto& registry = EntityRegistry();
	// The row's turns, longer the nearer the villager is to the shield as the reaction spreads
	const auto standard = static_cast<uint32_t>(magic::reaction_timing::StandardTurnsBeforeReactingAgain(
	    magic::reaction_timing::RowOf(RowOf(reaction.type)), magic::reaction_timing::Reacting::Villager, distance));
	if (reaction.type != Reaction::ReactToMagicShield)
	{
		return standard;
	}
	const auto& person = registry.Get<const Villager>(villager);
	const auto town = TownStateOf(person);
	bool goalUnder = false;
	if (const auto* found = StandingShield(*this, reaction.object); found != nullptr)
	{
		if (const auto* hug = registry.TryGet<const WallHug>(villager))
		{
			goalUnder = shield::IsUnder(wall_hug::ToPoint(hug->goalPlace), PositionOf(reaction.object), found->radius, 0.0f);
		}
	}
	return shield::VillagerAgainTurns(town.hasTown, town.sinceAttacked,
	                                  VillagerInfoOf(person).numGameTurnsAfterAggressionInterestedInShield, goalUnder,
	                                  standard);
}

int32_t MagicShieldSystem::ReactTurnsFor(entt::entity villager, const ShieldReaction& reaction) const
{
	auto& registry = EntityRegistry();
	// The row's turns, longer the nearer the villager now is to the shield
	const auto centre = CentreMapPlaceOf(reaction);
	const auto distance =
	    centre.has_value() ? gutils::GetDistanceInMetres(ecs::thing_map_place::Of(registry, villager), *centre) : 0.0f;
	const auto standard = magic::reaction_timing::StandardTurnsToReact(magic::reaction_timing::RowOf(RowOf(reaction.type)),
	                                                                   magic::reaction_timing::Reacting::Villager, distance);
	if (reaction.type != Reaction::ReactToMagicShield)
	{
		return standard;
	}
	const auto& person = registry.Get<const Villager>(villager);
	const auto town = TownStateOf(person);
	auto& random = Locator::gameRandom::value();
	uint32_t roll4 = 0;
	uint32_t roll50 = 0;
	if (town.hasTown)
	{
		roll4 = random.GameRand(4);
		if (roll4 != 0)
		{
			roll50 = random.GameRand(50);
		}
	}
	return static_cast<int32_t>(shield::VillagerReactTurns(town.hasTown, roll4, roll50, town.sinceAttacked,
	                                                       VillagerInfoOf(person).numGameTurnsAfterAggressionInterestedInShield,
	                                                       static_cast<uint32_t>(standard)));
}

void MagicShieldSystem::ApplyToVillager(entt::entity villager, uint32_t id)
{
	auto& registry = EntityRegistry();
	if (!registry.AllOf<LivingAction, Transform>(villager) || registry.AnyOf<AtHome>(villager))
	{
		return;
	}
	auto& reaction = _reactions.at(id);
	// As with every reaction, only one whose state lets it react, and that isn't dying, takes it up
	if (!villager_reactions::Available(villager, reaction.type))
	{
		return;
	}
	const auto at = registry.Get<const Transform>(villager).position;
	const auto centre = CentreOf(reaction);
	if (!centre.has_value() || Blocked(at, *centre))
	{
		return;
	}
	// The spread measures from the map positions of the villager and of the shield reaction
	const auto centreMapPlace = CentreMapPlaceOf(reaction);
	if (!centreMapPlace.has_value())
	{
		return;
	}
	const float distance = villager_reaction::SpreadDistance(ecs::thing_map_place::Of(registry, villager), *centreMapPlace);
	// One reacting through the reaction system weighs the shield reaction against what it reacts to
	if (const auto* other = registry.TryGet<const LivingReaction>(villager); other != nullptr && other->reaction != 0)
	{
		ChangeFromOtherReaction(villager, id, distance);
		return;
	}
	const auto again = AgainTurnsFor(villager, reaction, distance);
	auto* memory = registry.TryGet<VillagerReactionMemory>(villager);
	if (memory == nullptr)
	{
		memory = &registry.Assign<VillagerReactionMemory>(villager);
	}
	const auto turn = GameTurn();
	const auto* current = registry.TryGet<const VillagerShieldReaction>(villager);
	if (current == nullptr)
	{
		if (PriorityFor(villager, reaction, distance) > 0 &&
		    memory->memory.MayReactAgain(static_cast<uint32_t>(reaction.type), turn, again))
		{
			if (reaction.firstReacted == 0)
			{
				reaction.firstReacted = turn;
			}
			SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Magic: a villager takes up reaction {} to a shield",
			                    static_cast<int>(reaction.type));
			StartReacting(villager, id);
		}
		return;
	}
	const auto currentId = current->reaction;
	const auto found = _reactions.find(currentId);
	if (found == _reactions.end())
	{
		return;
	}
	const auto& was = found->second;
	const float a = HeldPriorityFor(villager, was);
	const float b = PriorityFor(villager, reaction, distance);
	const bool reconsiderSame = reaction.type == Reaction::ReactToMagicShieldStruck;
	if ((reaction.type != was.type || (reconsiderSame && currentId != id)) && a < b)
	{
		const auto seconds = (turn - memory->memory.LastReacted(static_cast<uint32_t>(was.type))) / k_TurnsPerSecond;
		if (seconds >= k_SwitchSeconds)
		{
			memory->memory.Record(static_cast<uint32_t>(reaction.type), turn);
			std::erase(found->second.reacting, villager);
			StartReacting(villager, id);
		}
	}
}

uint8_t MagicShieldSystem::HeldPriorityFor(entt::entity villager, const ShieldReaction& held) const
{
	// The reaction it has is weighed by the distance to the middle of that reaction's cell
	const auto centre = CentreMapPlaceOf(held);
	if (!centre.has_value())
	{
		return 0;
	}
	const auto cell = map_coords::Cell(*centre);
	return PriorityFor(villager, held,
	                   gutils::GetDistanceInMetresToCell(ecs::thing_map_place::Of(EntityRegistry(), villager),
	                                                     {static_cast<int16_t>(cell.x), static_cast<int16_t>(cell.y)}));
}

void MagicShieldSystem::ChangeFromOtherReaction(entt::entity villager, uint32_t id, float distance)
{
	// TODO(raffclar): the game also weighs the fall of a shield against another reaction. A villager that changes to
	// the fall keeps the thing of its old reaction as its target. This code does not keep that target yet.
	const auto& reaction = _reactions.at(id);
	if (reaction.type == Reaction::ReactToMagicShieldDestroyed || !Locator::reactionSystem::has_value())
	{
		return;
	}
	auto& reactions = Locator::reactionSystem::value();
	const auto held = reactions.HeldReactionOf(villager);
	if (!held.has_value())
	{
		return;
	}
	auto& registry = EntityRegistry();
	auto* memory = registry.TryGet<VillagerReactionMemory>(villager);
	if (memory == nullptr)
	{
		memory = &registry.Assign<VillagerReactionMemory>(villager);
	}
	const auto turn = GameTurn();
	const auto seconds = (turn - memory->memory.LastReacted(static_cast<uint32_t>(held->type))) / k_TurnsPerSecond;
	if (!magic::ChangesReaction(held->type, held->priority, PriorityFor(villager, reaction, distance), seconds))
	{
		return;
	}
	memory->memory.Record(static_cast<uint32_t>(reaction.type), turn);
	reactions.LeaveForOtherReaction(villager);
	StartReacting(villager, id, true);
}

std::optional<MagicShieldSystemInterface::HeldReaction> MagicShieldSystem::HeldReactionOf(entt::entity villager) const
{
	const auto& registry = EntityRegistry();
	const auto* current = registry.Valid(villager) ? registry.TryGet<const VillagerShieldReaction>(villager) : nullptr;
	if (current == nullptr || !registry.AllOf<Villager, Transform>(villager))
	{
		return std::nullopt;
	}
	const auto found = _reactions.find(current->reaction);
	if (found == _reactions.end() || !CentreOf(found->second).has_value())
	{
		return std::nullopt;
	}
	return HeldReaction {.type = found->second.type, .priority = HeldPriorityFor(villager, found->second)};
}

void MagicShieldSystem::LeaveForOtherReaction(entt::entity villager)
{
	auto& registry = EntityRegistry();
	const auto* current = registry.TryGet<const VillagerShieldReaction>(villager);
	if (current == nullptr)
	{
		return;
	}
	if (const auto found = _reactions.find(current->reaction); found != _reactions.end())
	{
		std::erase(found->second.reacting, villager);
	}
	// What it did before it reacted stays remembered, and its memory of the kind stays as it is
	registry.Remove<VillagerShieldReaction, VillagerPanic>(villager);
}

void MagicShieldSystem::StartReacting(entt::entity villager, uint32_t id, bool wasReacting)
{
	auto& registry = EntityRegistry();
	auto& random = Locator::gameRandom::value();
	auto& action = registry.Get<LivingAction>(villager);
	auto& living = Locator::livingActionSystem::value();
	auto& reaction = _reactions.at(id);
	const auto at = PositionOf(villager);
	const auto reactionAt = CentreOf(reaction);
	if (!reactionAt.has_value())
	{
		return;
	}
	const auto centre = glm::xz(*reactionAt);
	auto* current = registry.TryGet<VillagerShieldReaction>(villager);

	if (reaction.type == Reaction::ReactToMagicShieldStruck)
	{
		// Struck: one already sheltering turns to look at the place of the strike and keeps to the standing reaction
		const auto* shieldObject = registry.TryGet<const MagicShield>(reaction.object);
		if (current == nullptr || shieldObject == nullptr || !_reactions.contains(shieldObject->reaction))
		{
			return;
		}
		current->reaction = shieldObject->reaction;
		current->type = Reaction::ReactToMagicShield;
		current->lookAt = map_coords::WholeXZ(map_coords::FromMetres(centre));
		_reactions.at(shieldObject->reaction).reacting.push_back(villager);
		return;
	}

	// Its fall: first it runs to hide in a building of its town nearby. It is not held by the reaction while it hides;
	// one leaving another shield's reaction for it still keeps to that one, and to that shield as what it hides from.
	if (reaction.type == Reaction::ReactToMagicShieldDestroyed &&
	    ecs::villager_cover::SetupGoAndHideInNearbyBuilding(action, current != nullptr ? current->shield : entt::null,
	                                                        current != nullptr ? current->type : Reaction::None))
	{
		return;
	}

	// Not reacting yet, it remembers what it was doing to go back to
	if (current == nullptr && !wasReacting)
	{
		ecs::systems::villager_reactions::RememberStateToGoBackTo(action);
	}
	// What it watches while it reacts: a standing shield; for a fall, nothing, unless it was watching another shield
	// before, which it goes on watching (it stops reacting as soon as it watches nothing)
	auto watched = reaction.type == Reaction::ReactToMagicShield ? reaction.object : entt::null;
	if (reaction.type == Reaction::ReactToMagicShieldDestroyed && current != nullptr)
	{
		watched = current->shield;
	}
	auto& reacting = registry.AssignOrReplace<VillagerShieldReaction>(
	    villager, VillagerShieldReaction {.reaction = id,
	                                      .type = reaction.type,
	                                      .shield = watched,
	                                      .lookAt = map_coords::WholeXZ(map_coords::FromMetres(at))});
	reaction.reacting.push_back(villager);

	if (reaction.type == Reaction::ReactToMagicShieldDestroyed)
	{
		// With nowhere to hide it runs from where the shield stood, then looks back there in panic
		const auto& row = RowOf(reaction.type);
		const float turn = random.GameFloatRand(shield::k_ShelterTurnRange);
		const float distance = random.GameFloatRand(row.maxDistanceToRunAwayFromObject - row.minDistanceToRunAwayFromObject) +
		                       row.minDistanceToRunAwayFromObject;
		ecs::villager_home::SetupMoveTo(action, shield::AwayFrom(centre, at, turn, distance), VillagerStates::PanicReaction);
		ecs::villager_cover::SetPanicPoint(villager, centre);
		return;
	}

	// Standing: it shelters under the shield, on its own side, unless it is well inside already
	living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::AmazedByMagicShieldReaction, false);
	const auto& shieldObject = registry.Get<const MagicShield>(reaction.object);
	if (!shield::IsUnder(at, centre, shieldObject.radius, shield::ShelterMargin(shieldObject.radius)))
	{
		const float turn = random.GameFloatRand(shield::k_ShelterTurnRange);
		const float u = random.GameFloatRand(1.0f);
		const auto place = shield::ShelterAt(centre, at, shieldObject.radius, turn, u);
		ecs::villager_home::SetupMoveTo(action, place, VillagerStates::AmazedByMagicShieldReaction);
	}
	reacting.lookAt = shield::LookOut(centre, at, random.GameFloatRand(shield::k_ShelterTurnRange));
}

void MagicShieldSystem::StopReacting(entt::entity villager, bool setState)
{
	auto& registry = EntityRegistry();
	auto* current = registry.TryGet<VillagerShieldReaction>(villager);
	if (current == nullptr)
	{
		return;
	}
	if (const auto found = _reactions.find(current->reaction); found != _reactions.end())
	{
		std::erase(found->second.reacting, villager);
	}
	// Its memory of the kind is brought up to now, so it waits its time before taking that kind up again
	if (auto* memory = registry.TryGet<VillagerReactionMemory>(villager))
	{
		memory->memory.Refresh(static_cast<uint32_t>(current->type), GameTurn());
	}
	registry.Remove<VillagerShieldReaction, VillagerPanic>(villager);
	if (setState)
	{
		if (auto* action = registry.TryGet<LivingAction>(villager))
		{
			// Back to what it was doing, as every reaction ends
			ecs::systems::villager_reactions::GoBackAfterReacting(*action);
		}
	}
}

void MagicShieldSystem::ProcessVillagers()
{
	auto& registry = EntityRegistry();
	if (!Locator::livingActionSystem::has_value())
	{
		return;
	}
	const auto& living = Locator::livingActionSystem::value();
	const auto turn = GameTurn();
	std::vector<std::pair<entt::entity, bool>> stops;
	registry.Each<const VillagerShieldReaction, const LivingAction>([&](entt::entity villager,
	                                                                    const VillagerShieldReaction& current,
	                                                                    const LivingAction& action) {
		const auto top = living.VillagerGetState(action, LivingAction::Index::Top);
		const auto final = living.VillagerGetState(action, LivingAction::Index::Final);
		// Leaving the reaction's state for another ends the reaction
		// Hiding from a shield's fall, one that left another shield's reaction for it keeps to that reaction
		const bool hiding = final == VillagerStates::GoAndHideInNearbyBuilding || final == VillagerStates::LookToSeeIfItIsSafe;
		const bool fleeing = current.type == Reaction::ReactToMagicShieldDestroyed &&
		                     (top == VillagerStates::MoveToPos || top == VillagerStates::PanicReaction);
		const bool reactionState = top == VillagerStates::AmazedByMagicShieldReaction || hiding || fleeing ||
		                           (top == VillagerStates::MoveToPos && final == VillagerStates::AmazedByMagicShieldReaction);
		const auto found = _reactions.find(current.reaction);
		if (!reactionState || found == _reactions.end())
		{
			stops.emplace_back(villager, false);
			return;
		}
		// It reacts to the shield while it stands, for as long as its reaction lasts
		if (StandingShield(*this, current.shield) != nullptr)
		{
			const auto* memory = registry.TryGet<const VillagerReactionMemory>(villager);
			const auto elapsed =
			    turn - (memory != nullptr ? memory->memory.LastReacted(static_cast<uint32_t>(current.type)) : 0);
			if (static_cast<int32_t>(elapsed) <= ReactTurnsFor(villager, found->second))
			{
				return;
			}
		}
		stops.emplace_back(villager, true);
	});
	for (const auto& [villager, setState] : stops)
	{
		StopReacting(villager, setState);
	}
}
