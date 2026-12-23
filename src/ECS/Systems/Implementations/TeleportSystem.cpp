/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "TeleportSystem.h"

#include <algorithm>
#include <chrono>
#include <limits>
#include <ranges>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/vec2.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Common/GUtilsDistance.h"
#include "Creature/CreatureRoute.h"
#include "Creature/CreatureTeleportAgendas.h"
#include "Creature/LeashRules.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerDeath.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/Wonder.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/DrawnLocalWalk.h"
#include "ECS/Map.h"
#include "ECS/ReactionGroups.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WallHugRules.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/TeleportRules.h"
#include "Particles/DrawnEffectSteps.h"
#include "ScriptHeaders/ScriptDeadLiving.h"
#include "Sound/SoundId.h"
#include "VillagerFootpath.h"
#include "VillagerReactions.h"
#include "VillagerTeleport.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace teleport = openblack::magic::teleport;

namespace
{
/// A game turn's milliseconds
constexpr float k_TurnMilliseconds =
    std::chrono::duration<float, std::milli>(ecs::systems::TimeSystemInterface::k_TurnDuration).count();

ecs::Registry& EntityRegistry()
{
	return Locator::entitiesRegistry::value();
}

/// A villager is dead with the death mark, in the states of a death, and when its state goes to the dying state
bool VillagerIsDead(const ecs::Registry& registry, entt::entity villager)
{
	script::dead_living::LivingFacts facts {
	    .kind = script::dead_living::LivingFacts::Kind::Villager,
	    .deathMark = registry.AllOf<VillagerDeath>(villager),
	};
	if (const auto* action = registry.TryGet<const LivingAction>(villager);
	    action != nullptr && Locator::livingActionSystem::has_value())
	{
		const auto& living = Locator::livingActionSystem::value();
		facts.topState = static_cast<uint8_t>(living.VillagerGetState(*action, LivingAction::Index::Top));
		facts.finalState = static_cast<uint8_t>(living.VillagerGetFinalState(*action));
	}
	return script::dead_living::IsDead(facts);
}

float LandHeight(glm::vec2 xz)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
}

glm::vec3 OnLand(glm::vec2 xz)
{
	return {xz.x, LandHeight(xz), xz.y};
}

/// The player a villager or creature belongs to
std::optional<PlayerNames> PlayerOf(entt::entity living)
{
	const auto& registry = EntityRegistry();
	if (const auto* creature = registry.TryGet<const Creature>(living))
	{
		return creature->owner;
	}
	if (const auto* villager = registry.TryGet<const Villager>(living))
	{
		if (villager->town != entt::null && registry.Valid(villager->town))
		{
			if (const auto* town = registry.TryGet<const Town>(villager->town))
			{
				return town->owner;
			}
		}
	}
	return std::nullopt;
}

/// Whether a villager moved in the last turn, in any state
bool VillagerMoved(entt::entity villager)
{
	const auto* pose = EntityRegistry().TryGet<const VillagerPose>(villager);
	return pose != nullptr && pose->movedLastTurn;
}

/// Where a villager walks: the end of its footpath, or the goal of its walk when it is on no footpath
std::optional<glm::vec3> VillagerDestination(entt::entity villager)
{
	const auto& registry = EntityRegistry();
	const auto* wallHug = registry.TryGet<const WallHug>(villager);
	if (wallHug == nullptr || !registry.AllOf<LivingAction>(villager))
	{
		return std::nullopt;
	}
	return OnLand(ecs::wall_hug::ToPoint(ecs::villager_footpath::WalkEnd(villager).value_or(wallHug->goalPlace)));
}

/// A creature walking somewhere, and where
std::optional<glm::vec3> CreatureWalkingTo(entt::entity creature)
{
	const auto* locomotion = EntityRegistry().TryGet<const CreatureLocomotion>(creature);
	if (locomotion == nullptr || !locomotion->destination.has_value() || !Locator::creatureLocomotionSystem::has_value() ||
	    !Locator::creatureLocomotionSystem::value().IsMoving(creature))
	{
		return std::nullopt;
	}
	return OnLand(*locomotion->destination);
}

/// Whether a stone still controls a creature: the rest of the creature's agenda has a step of the teleport
bool UnderStoneControl(const ecs::Registry& registry, entt::entity creature)
{
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	return mind != nullptr && creature_mind::StoneControls(mind->idle);
}

/// Where a creature walks after the jump, as its map position in metres. The area that holds the creature refuses a
/// walk out of the area: then there is no walk. The plan after the jump is not the walk to the stone, so the area does
/// not let the walk through as it does the walk to the stone.
std::optional<glm::vec2> WalkAfterJump(const ecs::Registry& registry, entt::entity creature, glm::vec3 destination)
{
	const glm::vec2 point {map_coords::Quantise(destination.x), map_coords::Quantise(destination.z)};
	const auto* leashes = registry.TryGet<const CreatureLeash>(creature);
	if (leashes == nullptr)
	{
		return point;
	}
	const bool leashed = leashes->worn.has_value();
	const creature_leash::AgendaArea area {
	    .radius = leashes->confinementRadius,
	    .leashed = leashed,
	    .leashWorks = !leashed || leashes->worn->works,
	    .centre = {leashes->confinementCentre.x, leashes->confinementCentre.z},
	    .walkingBack = leashes->returnTo.has_value(),
	    .scriptControlled = registry.AllOf<ScriptControlled>(creature),
	};
	return creature_leash::RefusesWalk(area, point) ? std::nullopt : std::optional(point);
}

/// A villager whose stone went stops reacting to it, taking up again what it was doing
void ResumeVillager(entt::entity villager, const TeleportTraveller& traveller)
{
	auto& registry = EntityRegistry();
	if (auto* action = registry.TryGet<LivingAction>(villager))
	{
		registry.AssignOrReplace<TeleportTraveller>(villager, traveller);
		ecs::villager_teleport::StopReacting(*action, villager);
	}
}
} // namespace

void TeleportSystem::SaveState(reflection::BinaryWriter& out) const
{
	reflection::Save(out, _nextSerial);
}

bool TeleportSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _nextSerial);
	return !in.Failed();
}

entt::entity TeleportSystem::CreateStone(const map_coords::MapCoords& place, PlayerNames player, entt::entity spell)
{
	if (!CanPlaceStone(place))
	{
		return entt::null;
	}
	// The stone stands on the land at the map position
	const auto xz = map_coords::ToMetres(place);
	return RestoreStone({xz.x, 0.0f, xz.y}, player, spell);
}

entt::entity TeleportSystem::RestoreStone(glm::vec3 point, PlayerNames player, entt::entity spell)
{
	auto& registry = EntityRegistry();
	const auto position = OnLand({point.x, point.z});
	const auto stone = registry.Create();
	// It takes its place in the order of the things made
	openblack::ecs::archetypes::TakeThingMadePlace();
	registry.Assign<Transform>(stone, position, glm::mat3(1.0f), glm::vec3(1.0f));
	auto& component = registry.Assign<TeleportStone>(stone);
	component.player = player;
	component.spell = spell;
	component.serial = _nextSerial++;
	// The passers-by react to it
	if (Locator::reactionSystem::has_value())
	{
		component.reaction = Locator::reactionSystem::value().Create(
		    {.initiator = stone, .type = Reaction::ReactToTeleport, .player = player, .position = position});
	}
	// It goes into the map's cells at once, at its full size
	auto* map = Locator::entitiesMap::has_value() ? &Locator::entitiesMap::value() : nullptr;
	if (map != nullptr)
	{
		map->Refile(stone);
	}
	// Its swirling pool, with its hum. Its random numbers are only this computer's: the pool does not change the world.
	// The pool moves on in the frames that draw the stone, not in the turns.
	if (Locator::effectRequestSystem::has_value())
	{
		component.pool = Locator::effectRequestSystem::value().Start({
		    .type = ParticleType::TeleportVortex,
		    .position = position,
		    .synced = false,
		    .step = EffectStep::Frame,
		    .player = static_cast<int>(player),
		    .drawnBy = particles::draw::ObjectEffect(stone),
		});
	}
	// Then it shrinks to the size it keeps, which takes it out of the map's cells and puts it back in them
	registry.Get<Transform>(stone).scale = glm::vec3(teleport::k_StoneScale);
	if (map != nullptr)
	{
		map->Refile(stone);
	}
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: stone of player {} at ({}, {})", static_cast<int>(player), position.x,
	                    position.z);
	return stone;
}

void TeleportSystem::OrderStones(PlayerNames player, std::span<const entt::entity> headFirst)
{
	auto& registry = EntityRegistry();
	// The newest stone is the head of the list, so the tail takes the new numbers first
	for (const auto stone : headFirst | std::views::reverse)
	{
		auto* component = registry.Valid(stone) ? registry.TryGet<TeleportStone>(stone) : nullptr;
		if (component != nullptr && component->player == player)
		{
			component->serial = _nextSerial++;
		}
	}
}

void TeleportSystem::RemoveStone(entt::entity stone)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(stone))
	{
		return;
	}
	if (const auto* component = registry.TryGet<const TeleportStone>(stone))
	{
		if (Locator::reactionSystem::has_value())
		{
			Locator::reactionSystem::value().RemoveFrom(stone);
		}
		// The pool goes and its hum fades away
		if (component->pool != k_NoEffectHandle && Locator::effectRequestSystem::has_value())
		{
			Locator::effectRequestSystem::value().Remove(component->pool);
		}
	}
	// Whoever was on the way to it carries on where they were going
	std::vector<std::pair<entt::entity, TeleportTraveller>> stranded;
	registry.Each<const TeleportTraveller>([&](entt::entity living, const TeleportTraveller& traveller) {
		if (traveller.stone == stone)
		{
			stranded.emplace_back(living, traveller);
		}
	});
	for (const auto& [living, traveller] : stranded)
	{
		registry.Remove<TeleportTraveller>(living);
		if (registry.AllOf<Villager>(living) && !traveller.jumped)
		{
			ResumeVillager(living, traveller);
		}
	}
	registry.Destroy(stone);
}

void TeleportSystem::RemoveStonesOf(entt::entity spell)
{
	if (!Locator::entitiesRegistry::has_value() || spell == entt::null)
	{
		return;
	}
	auto& registry = EntityRegistry();
	std::vector<entt::entity> stones;
	registry.Each<const TeleportStone>([&](entt::entity entity, const TeleportStone& stone) {
		if (stone.spell == spell)
		{
			stones.push_back(entity);
		}
	});
	for (const auto stone : stones)
	{
		RemoveStone(stone);
	}
}

bool TeleportSystem::CanPlaceStone(const map_coords::MapCoords& place) const
{
	// Anything that stands fixed over several of the map's cells: buildings and fields, wonders, features, the things that
	// stand still and dead trees, big forests, the temple, its worship sites, the miracle dispensers, the village
	// totems and their icons, the miracle icons on the village centres, fish farms, football pitches and other stones.
	// Trees stand in one cell only and do not count.
	std::vector<glm::vec3> fixed;
	const auto& registry = EntityRegistry();
	const auto add = [&fixed](entt::entity, const Transform& transform) { fixed.push_back(transform.position); };
	registry.Each<const Abode, const Transform>([&](entt::entity e, const Abode&, const Transform& t) { add(e, t); });
	registry.Each<const Field, const Transform>([&](entt::entity e, const Field&, const Transform& t) { add(e, t); });
	registry.Each<const Feature, const Transform>([&](entt::entity e, const Feature&, const Transform& t) { add(e, t); });
	registry.Each<const AnimatedStatic, const Transform>(
	    [&](entt::entity e, const AnimatedStatic&, const Transform& t) { add(e, t); });
	registry.Each<const Flowers, const Transform>([&](entt::entity e, const Flowers&, const Transform& t) { add(e, t); });
	registry.Each<const MobileStatic, const Transform>(
	    [&](entt::entity e, const MobileStatic&, const Transform& t) { add(e, t); });
	registry.Each<const DeadTree, const Transform>([&](entt::entity e, const DeadTree&, const Transform& t) { add(e, t); });
	registry.Each<const BigForest, const Transform>([&](entt::entity e, const BigForest&, const Transform& t) { add(e, t); });
	registry.Each<const Temple, const Transform>([&](entt::entity e, const Temple&, const Transform& t) { add(e, t); });
	registry.Each<const SpellDispenser, const Transform>(
	    [&](entt::entity e, const SpellDispenser&, const Transform& t) { add(e, t); });
	registry.Each<const TeleportStone, const Transform>(
	    [&](entt::entity e, const TeleportStone&, const Transform& t) { add(e, t); });
	registry.Each<const Wonder, const Transform>([&](entt::entity e, const Wonder&, const Transform& t) { add(e, t); });
	registry.Each<const WorshipSite, const Transform>(
	    [&](entt::entity e, const WorshipSite&, const Transform& t) { add(e, t); });
	registry.Each<const VillageTotem, const Transform>(
	    [&](entt::entity e, const VillageTotem&, const Transform& t) { add(e, t); });
	// The icon is a mark with no data, so the view does not pass it
	registry.Each<const VillageTotemIcon, const Transform>([&](entt::entity e, const Transform& t) { add(e, t); });
	registry.Each<const TownCentreIcon, const Transform>(
	    [&](entt::entity e, const TownCentreIcon&, const Transform& t) { add(e, t); });
	registry.Each<const FishFarm, const Transform>([&](entt::entity e, const FishFarm&, const Transform& t) { add(e, t); });
	registry.Each<const FootballPitch, const Transform>(
	    [&](entt::entity e, const FootballPitch&, const Transform& t) { add(e, t); });
	if (!teleport::CanPlaceStoneAt(place, fixed))
	{
		return false;
	}
	// In Creature Isle, a creature must be able to stand at the place, with a wide clearance
	const auto clearance = teleport::StandingClearance(_placeRule);
	if (!clearance.has_value() || !Locator::creatureLocomotionSystem::has_value())
	{
		return true;
	}
	return Locator::creatureLocomotionSystem::value().GetWalkableLand().IsValid(map_coords::ToMetres(place), *clearance);
}

std::vector<entt::entity> TeleportSystem::GetStones(PlayerNames player) const
{
	std::vector<std::pair<uint32_t, entt::entity>> found;
	EntityRegistry().Each<const TeleportStone>([&](entt::entity entity, const TeleportStone& stone) {
		if (stone.player == player)
		{
			found.emplace_back(stone.serial, entity);
		}
	});
	std::ranges::sort(found, std::greater<> {}, &std::pair<uint32_t, entt::entity>::first);
	std::vector<entt::entity> stones;
	stones.reserve(found.size());
	std::ranges::transform(found, std::back_inserter(stones), &std::pair<uint32_t, entt::entity>::second);
	return stones;
}

std::optional<entt::entity> TeleportSystem::StoneOf(entt::entity spell) const
{
	std::optional<entt::entity> found;
	EntityRegistry().Each<const TeleportStone>([&](entt::entity entity, const TeleportStone& stone) {
		if (stone.spell == spell)
		{
			found = entity;
		}
	});
	return found;
}

void TeleportSystem::SetupReact(entt::entity stone, entt::entity living)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(stone) || !registry.Valid(living) || !registry.AllOf<TeleportStone>(stone))
	{
		return;
	}
	const bool isVillager = registry.AllOf<Villager>(living);
	const auto destination = isVillager ? VillagerDestination(living) : CreatureWalkingTo(living);
	if (!destination.has_value())
	{
		return;
	}
	ReactTo(stone, living, *destination);
}

void TeleportSystem::SetupReactTowards(entt::entity stone, entt::entity living, glm::vec3 destination)
{
	const auto& registry = EntityRegistry();
	if (!registry.Valid(stone) || !registry.Valid(living) || !registry.AllOf<TeleportStone>(stone))
	{
		return;
	}
	ReactTo(stone, living, destination);
}

void TeleportSystem::ReactTo(entt::entity stone, entt::entity living, glm::vec3 destination)
{
	auto& registry = EntityRegistry();
	auto& component = registry.Get<TeleportStone>(stone);
	const bool isVillager = registry.AllOf<Villager>(living);
	TeleportTraveller traveller {.stone = stone, .destination = destination};
	if (isVillager)
	{
		auto& action = registry.Get<LivingAction>(living);
		const auto final = Locator::livingActionSystem::value().VillagerGetState(action, LivingAction::Index::Final);
		traveller.finalState = final == VillagerStates::InvalidState ? VillagerStates::DecideWhatToDo : final;
		// What it comes back to once it is through, as any villager taking up a reaction remembers it
		if (const auto* reacting = registry.TryGet<const LivingReaction>(living);
		    reacting == nullptr || reacting->reaction == 0)
		{
			ecs::systems::villager_reactions::RememberStateToGoBackTo(action);
		}
	}
	// Listed afresh at the head of the stone's travellers
	std::erase_if(component.travellers, [living](const auto& entry) { return entry.living == living; });
	component.travellers.insert(component.travellers.begin(),
	                            {.living = living, .destination = destination, .finalState = traveller.finalState});
	registry.AssignOrReplace<TeleportTraveller>(living, traveller);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: #{} turns aside into the stone at ({}, {})",
	                    static_cast<uint32_t>(living), destination.x, destination.z);
	// A creature must go to the stone, curious, with a plan of its mind. That plan stops the reaction that it had.
	if (!isVillager)
	{
		const bool planned =
		    Locator::creatureMindSystem::has_value() &&
		    Locator::creatureMindSystem::value().ForceActivity(living, {.desire = creature_desires::Desire::Curiosity,
		                                                                .action = creature_mind::k_GoToTeleportAction,
		                                                                .actionObject = stone,
		                                                                .comeAcross = true,
		                                                                .fightBodyEndsAgain = true});
		if (!planned)
		{
			std::erase_if(component.travellers, [living](const auto& entry) { return entry.living == living; });
			registry.Remove<TeleportTraveller>(living);
			return;
		}
	}
	// It holds the stone's reaction while it is on its way, however it came to turn aside
	if (!registry.AllOf<LivingReaction>(living))
	{
		registry.Assign<LivingReaction>(living);
	}
	auto& reacting = registry.Get<LivingReaction>(living);
	if (reacting.reaction != component.reaction)
	{
		reacting.reaction = component.reaction;
		ecs::reaction_groups::Changed(registry, living);
		reacting.type = Reaction::ReactToTeleport;
	}
	if (isVillager)
	{
		// It walks to the stone, or runs when it was already going faster than its walk
		auto& action = registry.Get<LivingAction>(living);
		const auto& villager = registry.Get<const Villager>(living);
		bool quickly = false;
		if (Locator::infoConstants::has_value())
		{
			if (const auto* info = GVillagerInfo::FindRow(RowOf(villager, GVillagerInfo::Find)); info != nullptr)
			{
				// Against the third of its kind's speeds
				quickly = registry.Get<const WallHug>(living).speed > GetSpeedStateSpeed(info->speedGroup.speed2);
			}
		}
		Locator::livingActionSystem::value().VillagerSetState(
		    action, LivingAction::Index::Top,
		    quickly ? VillagerStates::GoTowardsTeleportReactionQuickly : VillagerStates::GoTowardsTeleportReaction, false);
	}
}

bool TeleportSystem::DoTeleport(entt::entity stone, entt::entity living, bool forced)
{
	auto& registry = EntityRegistry();
	if (!registry.Valid(stone) || !registry.Valid(living) || !registry.AllOf<TeleportStone, Transform>(stone) ||
	    !registry.AllOf<Transform>(living))
	{
		return false;
	}
	auto& component = registry.Get<TeleportStone>(stone);
	const auto node = std::ranges::find(component.travellers, living, &TeleportStone::Traveller::living);
	if (node == component.travellers.end())
	{
		return false;
	}
	const auto destination = node->destination;
	// The player's other stones, the newest first
	const auto stones = GetStones(component.player);
	std::vector<glm::vec3> positions;
	positions.reserve(stones.size());
	for (const auto entity : stones)
	{
		positions.push_back(registry.Get<const Transform>(entity).position);
	}
	const auto from = static_cast<size_t>(std::ranges::find(stones, stone) - stones.begin());
	const auto departure = registry.Get<const Transform>(living).position;
	const auto jump = teleport::ChooseTarget(departure, destination, positions, from, forced);
	component.travellers.erase(node);
	if (!jump.has_value())
	{
		return false;
	}
	const auto arrival = positions.at(jump->stone);
	// It comes out at the exact map position of the far stone
	const auto arrivalOnMap = ecs::thing_map_place::Of(registry, stones.at(jump->stone));
	const auto stonePosition = registry.Get<const Transform>(stone).position;
	// The miracle acts at the stone, then is paid back for the way saved, or pays for a backwards jump
	if (Locator::magicSystem::has_value() && component.spell != entt::null && registry.Valid(component.spell))
	{
		auto& magic = Locator::magicSystem::value();
		magic.SpellEvent(component.spell, {.type = particles::SpellEventInfo::Type::Point,
		                                   .position = stonePosition,
		                                   .velocity = glm::vec3(0.0f),
		                                   .strength = 1.0f,
		                                   .checkShields = false,
		                                   .target = entt::null});
		const float costPerKilometre =
		    Locator::infoConstants::has_value() ? Locator::infoConstants::value().magicTeleport.at(0).costPerKilometer : 0.0f;
		// Paid as the game forces it: a recharging caster is asked for the whole shortfall, so a refund tops it up
		magic.ForcePayForSpell(component.spell, teleport::JumpCost(jump->saving, costPerKilometre));
	}
	// A flash and a sound where it leaves and where it comes out
	if (Locator::effectRequestSystem::has_value())
	{
		auto& effects = Locator::effectRequestSystem::value();
		effects.Show({.type = SpotVisualType::VillagerTeleport, .position = departure});
		effects.Show({.type = SpotVisualType::VillagerTeleport, .position = arrival});
	}
	if (registry.AllOf<Creature>(living))
	{
		// A creature is carried: it fades out where it stands, comes out with a sound and fades back in. A plan that it
		// must do takes it through that, then on to where it was going. That plan stops what it did.
		if (auto* traveller = registry.TryGet<TeleportTraveller>(living))
		{
			traveller->arrival = arrival;
			traveller->arrivalOnMap = teleport::CreatureArrival(arrivalOnMap);
			traveller->transported = true;
			traveller->fadingIn = false;
			traveller->transportTurns = 0;
			const auto walk = WalkAfterJump(registry, living, destination);
			SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: creature {} then walks to ({}, {}): {}",
			                    entt::to_integral(living), destination.x, destination.z,
			                    walk.has_value() ? "yes" : "its area refuses the walk");
			if (Locator::creatureMindSystem::has_value())
			{
				static_cast<void>(
				    Locator::creatureMindSystem::value().ForcePlan(living, {.desire = creature_desires::Desire::ObeyPlayer,
				                                                            .action = creature_mind::k_AfterTeleportAction,
				                                                            .object = living,
				                                                            .agenda = creature_mind::AfterTeleport(walk),
				                                                            .activity = creature_mind::Activity::Told,
				                                                            .ordered = true,
				                                                            .fightBodyEndsAgain = true}));
			}
		}
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: carrying creature {} m closer from ({}, {}) to ({}, {})",
		                    jump->saving, departure.x, departure.z, arrival.x, arrival.z);
		return true;
	}
	if (Locator::soundTagSystem::has_value())
	{
		auto& sounds = Locator::soundTagSystem::value();
		sounds.CreatePointSound(static_cast<entt::id_type>(audio::SoundId::G_SpellTeleportEnergiseGo), departure, false);
		sounds.CreatePointSound(static_cast<entt::id_type>(audio::SoundId::G_SpellTeleportEnergiseArrive), arrival, false);
	}
	// At once, without a step between, to the exact map position of the far stone
	ecs::thing_map_place::Put(registry, living, arrivalOnMap, arrival.y);
	registry.SetDirty();
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: jumped {} m closer from ({}, {}) to ({}, {})", jump->saving,
	                    departure.x, departure.z, arrival.x, arrival.z);
	return true;
}

bool TeleportSystem::TakesDrop(entt::entity villager, entt::entity stone, PlayerNames dropper) const
{
	const auto& registry = EntityRegistry();
	if (!registry.Valid(villager) || !registry.Valid(stone) || !registry.AllOf<Villager, LivingAction, WallHug>(villager) ||
	    !registry.AllOf<TeleportStone>(stone))
	{
		return false;
	}
	// The hand that drops it must be the hand of the stone's player, whoever the villager belongs to
	const auto& component = registry.Get<const TeleportStone>(stone);
	return teleport::CanDropOnStone(dropper == component.player, GetStones(component.player).size()) &&
	       teleport::TakesVillager(_dropRule, VillagerIsDead(registry, villager));
}

bool TeleportSystem::DropOnStone(entt::entity villager, entt::entity stone, PlayerNames dropper)
{
	if (!TakesDrop(villager, stone, dropper))
	{
		return false;
	}
	auto& registry = EntityRegistry();
	auto& action = registry.Get<LivingAction>(villager);
	auto& living = Locator::livingActionSystem::value();
	// The villager flies from the hand and lands on the stone. Then it decides what to do, and jumps towards the place
	// that this decision gives, whatever the way. After the jump it decides again.
	living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::Flying, false);
	ecs::thing_map_place::Put(registry, villager, ecs::thing_map_place::Of(registry, stone),
	                          registry.Get<const Transform>(stone).position.y);
	living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::Landed, false);
	const auto decide = [&] {
		living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::DecideWhatToDo, true);
		living.VillagerCallState(action, LivingAction::Index::Top);
	};
	decide();
	const auto& wallHug = registry.Get<const WallHug>(villager);
	auto& listed = registry.Get<TeleportStone>(stone);
	std::erase_if(listed.travellers, [villager](const auto& entry) { return entry.living == villager; });
	listed.travellers.insert(listed.travellers.begin(),
	                         {.living = villager, .destination = OnLand(ecs::wall_hug::ToPoint(wallHug.goalPlace))});
	if (!DoTeleport(stone, villager, true))
	{
		return false;
	}
	decide();
	return true;
}

std::optional<entt::entity> TeleportSystem::StoneAlong(glm::vec3 origin, glm::vec3 direction) const
{
	std::optional<entt::entity> nearest;
	float best = std::numeric_limits<float>::max();
	EntityRegistry().Each<const TeleportStone, const Transform>(
	    [&](entt::entity entity, const TeleportStone&, const Transform& transform) {
		    const float along = glm::dot(transform.position - origin, direction);
		    if (along <= 0.0f)
		    {
			    return;
		    }
		    const auto closest = origin + direction * along;
		    if (glm::distance(closest, transform.position) < teleport::k_HandTouchRadius && along < best)
		    {
			    best = along;
			    nearest = entity;
		    }
	    });
	return nearest;
}

bool TeleportSystem::RouteWorshipper(entt::entity villager, glm::vec3 site)
{
	auto& registry = EntityRegistry();
	const auto player = PlayerOf(villager);
	auto* action = registry.TryGet<LivingAction>(villager);
	auto* wallHug = registry.TryGet<WallHug>(villager);
	if (!player.has_value() || action == nullptr || wallHug == nullptr || !Locator::infoConstants::has_value())
	{
		return false;
	}
	// A site within the distance villagers go to worship is walked to; a further one through the stones, if that is
	// shorter than the distance
	const float maxDistance = Locator::infoConstants::value().town.maxDistanceThatVillagersWillGoToWorship;
	const auto position = ecs::thing_map_place::Of(registry, villager);
	const auto sitePosition = map_coords::FromMetres({site.x, site.z});
	if (gutils::GetDistanceInMetres(position, sitePosition) <= maxDistance)
	{
		return false;
	}
	const auto stone = RouteStoneFor(*player, position, sitePosition, maxDistance);
	if (!stone.has_value())
	{
		return false;
	}
	// On its way to worship, arriving at the site at the end, it turns aside into the stone
	wallHug->goalPlace = ecs::wall_hug::ToWhole({site.x, site.z});
	wallHug->goalHeight = 0.0f;
	auto& living = Locator::livingActionSystem::value();
	living.VillagerSetState(*action, LivingAction::Index::Final, VillagerStates::ArrivesAtWorshipSiteForWorship, false);
	living.VillagerSetState(*action, LivingAction::Index::Top, VillagerStates::GotoWorshipSiteForWorship, false);
	ReactTo(*stone, villager, site);
	return true;
}

std::optional<entt::entity> TeleportSystem::RouteStoneFor(PlayerNames player, const map_coords::MapCoords& worshipper,
                                                          const map_coords::MapCoords& site, float maxDistance) const
{
	const auto& registry = EntityRegistry();
	const auto stones = GetStones(player);
	std::vector<map_coords::MapCoords> positions;
	positions.reserve(stones.size());
	std::ranges::transform(stones, std::back_inserter(positions),
	                       [&registry](entt::entity stone) { return ecs::thing_map_place::Of(registry, stone); });
	if (const auto found = teleport::FindRouteStone(worshipper, site, positions, maxDistance))
	{
		return stones.at(*found);
	}
	return std::nullopt;
}

void TeleportSystem::ProcessTurn()
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return;
	}
	RemoveOrphans();
	DropCreatures();
}

void TeleportSystem::PlayerTurn(PlayerNames player)
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return;
	}
	auto& registry = EntityRegistry();
	for (const auto stone : GetStones(player))
	{
		// The stone of a miracle that closed down is not there for the player, so it drops no one
		const auto& component = registry.Get<const TeleportStone>(stone);
		const auto* spell = component.spell != entt::null && registry.Valid(component.spell)
		                        ? registry.TryGet<const Spell>(component.spell)
		                        : nullptr;
		if (spell != nullptr && !spell->closedDown)
		{
			PruneTravellers(stone);
		}
	}
}

void TeleportSystem::RemoveOrphans()
{
	auto& registry = EntityRegistry();
	std::vector<entt::entity> orphans;
	registry.Each<const TeleportStone>([&](entt::entity entity, const TeleportStone& stone) {
		const auto* spell =
		    stone.spell != entt::null && registry.Valid(stone.spell) ? registry.TryGet<const Spell>(stone.spell) : nullptr;
		if (spell == nullptr || spell->closedDown)
		{
			orphans.push_back(entity);
		}
	});
	for (const auto stone : orphans)
	{
		RemoveStone(stone);
	}
}

void TeleportSystem::PruneTravellers(entt::entity entity)
{
	auto& registry = EntityRegistry();
	std::vector<entt::entity> dropped;
	auto& stone = registry.Get<TeleportStone>(entity);
	std::erase_if(stone.travellers, [&](const TeleportStone::Traveller& traveller) {
		if (!registry.Valid(traveller.living))
		{
			return true;
		}
		const auto* heading = registry.TryGet<const TeleportTraveller>(traveller.living);
		if (heading == nullptr || heading->stone != entity || heading->jumped)
		{
			return true;
		}
		// One that took up another reaction since is no longer on its way to the stone
		const auto* reacting = registry.TryGet<const LivingReaction>(traveller.living);
		if (reacting != nullptr && reacting->reaction != stone.reaction && !heading->transported)
		{
			dropped.push_back(traveller.living);
			return true;
		}
		return false;
	});
	for (const auto living : dropped)
	{
		registry.Remove<TeleportTraveller>(living);
	}
}

bool TeleportSystem::ShouldReact(entt::entity stone, entt::entity living) const
{
	const auto& registry = EntityRegistry();
	if (!registry.Valid(stone) || !registry.Valid(living) || !registry.AllOf<TeleportStone, Transform>(stone) ||
	    !registry.AllOf<Transform>(living))
	{
		return false;
	}
	// Only a living thing on its way to a place takes a stone. A villager is on its way when it moved in the last turn.
	const bool isVillager = registry.AllOf<Villager>(living);
	if (isVillager && !VillagerMoved(living))
	{
		return false;
	}
	const auto destination = isVillager ? VillagerDestination(living) : CreatureWalkingTo(living);
	if (!destination.has_value())
	{
		return false;
	}
	// Through the stone and any other of its player's stones
	const auto& component = registry.Get<const TeleportStone>(stone);
	std::vector<glm::vec3> network {registry.Get<const Transform>(stone).position};
	registry.Each<const TeleportStone, const Transform>(
	    [&](entt::entity other, const TeleportStone& otherStone, const Transform& transform) {
		    if (other != stone && otherStone.player == component.player)
		    {
			    network.push_back(transform.position);
		    }
	    });
	return teleport::ShouldReact(registry.Get<const Transform>(living).position, *destination, network, 0);
}

void TeleportSystem::DropCreatures()
{
	auto& registry = EntityRegistry();
	std::vector<entt::entity> dropped;
	registry.Each<const Creature, const TeleportTraveller>(
	    [&](entt::entity creature, const Creature&, const TeleportTraveller&) {
		    if (!UnderStoneControl(registry, creature))
		    {
			    dropped.push_back(creature);
		    }
	    });
	for (const auto creature : dropped)
	{
		StopControl(creature);
	}
}

bool TeleportSystem::StartCarry(entt::entity creature)
{
	auto* traveller = EntityRegistry().TryGet<TeleportTraveller>(creature);
	if (traveller == nullptr || !traveller->transported)
	{
		return false;
	}
	// The fade out lasts this many turns, counted from the next turn
	traveller->fadingIn = false;
	traveller->transportTurns = teleport::CreatureFadeTurns(k_TurnMilliseconds);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: the stone starts to carry creature {} for {} turns",
	                    entt::to_integral(creature), traveller->transportTurns);
	return true;
}

TeleportSystemInterface::Carry TeleportSystem::CarryTurn(entt::entity creature)
{
	auto& registry = EntityRegistry();
	auto* traveller = registry.TryGet<TeleportTraveller>(creature);
	if (traveller == nullptr || !traveller->transported)
	{
		return Carry::Done;
	}
	auto* spells = registry.TryGet<CreatureSpells>(creature);
	const auto turns = teleport::CreatureFadeTurns(k_TurnMilliseconds);
	--traveller->transportTurns;
	switch (teleport::NextCarryStep(traveller->fadingIn, traveller->transportTurns))
	{
	case teleport::CarryStep::FadeOut:
		if (spells != nullptr)
		{
			spells->fizz = teleport::CreatureFadeOut(traveller->transportTurns, turns);
		}
		return Carry::Carried;
	case teleport::CarryStep::Arrive:
	{
		// Faded out, it comes out of the far stone with the sound of arriving, still faded
		if (Locator::soundTagSystem::has_value())
		{
			Locator::soundTagSystem::value().CreatePointSound(
			    static_cast<entt::id_type>(audio::SoundId::G_SpellTeleportEnergiseArrive), traveller->arrival, false);
		}
		const auto at = OnLand(map_coords::ToMetres(traveller->arrivalOnMap));
		ecs::thing_map_place::Put(registry, creature, traveller->arrivalOnMap, at.y);
		if (auto* moving = registry.TryGet<CreatureLocomotion>(creature))
		{
			moving->fromPosition = at;
			moving->toPosition = at;
		}
		// The body shows its own size at once at the far stone
		ecs::archetypes::CreatureArchetype::ShowOwnSize(registry, creature);
		registry.SetDirty();
		traveller->fadingIn = true;
		traveller->transportTurns = turns;
		return Carry::Arrived;
	}
	case teleport::CarryStep::FadeIn:
		if (spells != nullptr)
		{
			spells->fizz = teleport::CreatureFadeIn(traveller->transportTurns, turns);
		}
		return Carry::Carried;
	case teleport::CarryStep::BackInSight:
		break;
	}
	// Back in sight: its plan takes it on to where it was going
	if (spells != nullptr)
	{
		spells->fizz = 0.0f;
	}
	traveller->transported = false;
	traveller->jumped = true;
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: creature {} is back in sight", entt::to_integral(creature));
	return Carry::Done;
}

void TeleportSystem::StopControl(entt::entity creature)
{
	auto& registry = EntityRegistry();
	const auto* traveller = registry.TryGet<const TeleportTraveller>(creature);
	if (traveller == nullptr)
	{
		return;
	}
	if (registry.Valid(traveller->stone))
	{
		if (auto* stone = registry.TryGet<TeleportStone>(traveller->stone))
		{
			std::erase_if(stone->travellers, [creature](const auto& entry) { return entry.living == creature; });
		}
	}
	registry.Remove<TeleportTraveller>(creature);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Teleport: the stone no longer controls creature {}", entt::to_integral(creature));
	// It no longer reacts to the stone
	if (auto* reacting = registry.TryGet<LivingReaction>(creature);
	    reacting != nullptr && reacting->type == Reaction::ReactToTeleport)
	{
		reacting->reaction = 0;
		ecs::reaction_groups::Changed(registry, creature);
		reacting->type = Reaction::None;
	}
}

void TeleportSystem::UpdateFrame(ObjectDrawListSystemInterface& drawList, std::chrono::milliseconds frameRealTime,
                                 std::chrono::milliseconds frameGameTime, bool landDrawn, local_draw_walk::Walk& walk)
{
	const auto seconds = particles::drawn_steps::StepSeconds(_poolPace, frameRealTime, frameGameTime, landDrawn);
	if (!Locator::particleRuleSystem::has_value())
	{
		return;
	}
	std::vector<entt::entity> stones;
	EntityRegistry().Each<const TeleportStone>(
	    [&stones](entt::entity stone, const TeleportStone&) { stones.push_back(stone); });
	const auto stepPool = [&drawList, seconds](entt::entity stone, local_draw_walk::Part /*part*/) {
		auto& registry = Locator::entitiesRegistry::value();
		auto& particles = Locator::particleRuleSystem::value();
		const auto* component = registry.TryGet<const TeleportStone>(stone);
		if (component == nullptr || component->pool == ParticleRuleSystemInterface::k_NoEffect)
		{
			return;
		}
		// The pool shows and moves on only in the frames that draw its stone
		const bool drawn = drawList.Drawn(registry, stone);
		particles.SetShown(component->pool, drawn);
		if (!drawn)
		{
			return;
		}
		// The draw of a stone does not test the screen, so the stone stays drawn on the next frames of a still camera
		if (drawList.GetFrame().drawAll)
		{
			drawList.NoteFullFrame(stone, true);
		}
		if (seconds.has_value())
		{
			particles.ProcessByFrame(component->pool, *seconds);
		}
	};
	// A stone that is not on the land's list is not drawn, so its pool does not show with its last step
	const auto hidePools = [](std::span<const entt::entity> leftOut) {
		const auto& registry = Locator::entitiesRegistry::value();
		for (const auto stone : leftOut)
		{
			const auto* component = registry.TryGet<const TeleportStone>(stone);
			if (component != nullptr && component->pool != ParticleRuleSystemInterface::k_NoEffect)
			{
				Locator::particleRuleSystem::value().SetShown(component->pool, false);
			}
		}
	};
	walk.Add(local_draw_walk::Slot::AfterModel, std::move(stones), stepPool, hidePools);
}

void TeleportSystem::Reset()
{
	_nextSerial = 0;
	_poolPace = {};
}
