/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "InfluenceSystem.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <chrono>
#include <iterator>
#include <optional>
#include <unordered_map>
#include <utility>
#include <vector>

#include <PackFile.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Camera/CameraZones.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/ComputerPlayer.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/Influence.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/PlayerRelations.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownInfluenceMultiplier.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/GamePlayers.h"
#include "ECS/InfluenceRules.h"
#include "ECS/OwnTemple.h"
#include "ECS/PlayerColour.h"
#include "ECS/PlayerRelations.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/CameraZoneSystemInterface.h"
#include "ECS/Systems/DebugCheatSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PlaygroundTripSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "PlayerSlots.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{
/// The border is drawn again only on every tenth turn, and only once a reach has moved by more than this
constexpr uint32_t k_RedrawTurns = 10;
constexpr float k_RedrawReach = 0.01f;

const MapScriptGlobals& Globals()
{
	return Locator::entitiesRegistry::value().Context().mapScriptGlobals;
}

/// A building's own info, by its number and its mesh, else the first of its tribe
const GAbodeInfo* AbodeInfoOf(const Abode& abode, entt::id_type mesh, Tribe tribe)
{
	const GAbodeInfo* byTribe = nullptr;
	for (const auto& info : Locator::infoConstants::value().abode)
	{
		if (info.abodeNumber != abode.type)
		{
			continue;
		}
		if (resources::HashIdentifier(info.meshId) == mesh)
		{
			return &info;
		}
		if (byTribe == nullptr && info.tribeType == tribe)
		{
			byTribe = &info;
		}
	}
	return byTribe;
}

/// The row of a building in the buildings' table: its own row, else the row that its number, mesh and tribe find
const GAbodeInfo* BuildingInfoOf(entt::entity entity, AbodeInfo row, const Abode* abode, Tribe tribe)
{
	const auto& table = Locator::infoConstants::value().abode;
	if (row != AbodeInfo::None && static_cast<size_t>(row) < table.size())
	{
		return &table.at(static_cast<size_t>(row));
	}
	if (abode == nullptr)
	{
		return nullptr;
	}
	const auto* mesh = Locator::entitiesRegistry::value().TryGet<const Mesh>(entity);
	return AbodeInfoOf(*abode, mesh != nullptr ? mesh->id : 0, tribe);
}

/// The influence that a building of a town adds: a building with people or a miracle dispenser, which has no people
float InfluenceOfBuilding(entt::entity entity, Tribe tribe)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* abode = registry.TryGet<const Abode>(entity);
	const auto* dispenser = registry.TryGet<const SpellDispenser>(entity);
	const auto row = dispenser != nullptr ? dispenser->building : (abode != nullptr ? abode->info : AbodeInfo::None);
	const auto* info = BuildingInfoOf(entity, row, abode, tribe);
	if (info == nullptr)
	{
		return 0.0f;
	}
	const auto* transform = registry.TryGet<const Transform>(entity);
	const auto* progress = registry.TryGet<const BuildProgress>(entity);
	const auto people =
	    abode != nullptr
	        ? std::ranges::count_if(abode->inhabitants,
	                                [&registry](entt::entity villager) { return registry.AnyOf<Villager>(villager); })
	        : 0;
	return openblack::influence_rules::OfBuilding({
	    .built = progress != nullptr ? progress->built : 1.0f,
	    .scale = transform != nullptr ? transform->scale.x : 1.0f,
	    .life = ecs::world_objects::LifeOf(entity),
	    .influence = info->influence,
	    .people = static_cast<uint32_t>(people),
	});
}

/// What a town reaches with no buildings, by the land that is played now and the multiplier of the town
float TownBaseInfluence(float townMultiplier, openblack::influence_rules::TownBaseRule rule)
{
	const auto& info = Locator::infoConstants::value().town;
	return openblack::influence_rules::TownBase(
	    {.story = info.storyInfluence, .after = info.maxForTimeWillWorkUntil, .usual = info.influence}, Globals().landNumber,
	    townMultiplier, rule);
}

/// The multiplier that a land script gave the town, else 1
float TownMultiplierOf(const openblack::ecs::Registry& registry, entt::entity town)
{
	const auto* multiplier = registry.TryGet<const TownInfluenceMultiplier>(town);
	return multiplier != nullptr ? multiplier->multiplier : 1.0f;
}

/// The citadel of each player: the own temple of the player, none for a player with no own temple
std::array<entt::entity, player_slots::k_PlayerNumbers> Citadels()
{
	std::array<entt::entity, player_slots::k_PlayerNumbers> citadels {};
	const auto own = ecs::own_temple::OfPlayers(Locator::entitiesRegistry::value(), citadels.size());
	std::ranges::copy(own, citadels.begin());
	return citadels;
}

/// The citadel of one player: the own temple of the player, or none
entt::entity CitadelOf(PlayerNames player)
{
	if (static_cast<size_t>(player) >= player_slots::k_PlayerNumbers)
	{
		return entt::null;
	}
	return ecs::own_temple::Of(Locator::entitiesRegistry::value(), player);
}

/// Whether the sum of a player's influence includes this source. A ring on a thing does not count while the hand of a
/// player holds the thing. It counts again when the hand lets go.
bool CountsInSum(const ecs::Registry& registry, const InfluenceSource& source)
{
	return source.follows == entt::null || !registry.Valid(source.follows) || !registry.AllOf<InHand>(source.follows);
}

/// The reach of a citadel's heart for the land that is played now: the size of the heart times the influence of a heart
/// for the land
float HeartReachForLand(entt::entity temple, openblack::influence_rules::HeartLandRule rule)
{
	const auto& heart = Locator::infoConstants::value().citadelHeart;
	const float influence = openblack::influence_rules::HeartLandInfluence(
	    {.story = heart.storyInfluence, .after = heart.transferedDamageMultiplier, .usual = heart.influence},
	    Globals().landNumber, rule);
	const auto* data = Locator::entitiesRegistry::value().TryGet<const Temple>(temple);
	return openblack::influence_rules::HeartReach(data != nullptr ? data->heartScale : 1.0f, influence);
}

/// The game turn fixes the reach of a citadel's heart the first time and keeps it on the citadel. Only the turn calls
/// this, because the order in which the citadels get their reach is part of the synced world.
CitadelInfluence& FixCitadelReach(entt::entity temple, openblack::influence_rules::HeartLandRule rule)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (auto* stored = registry.TryGet<CitadelInfluence>(temple); stored != nullptr)
	{
		return *stored;
	}
	return registry.Assign<CitadelInfluence>(temple, HeartReachForLand(temple, rule));
}

/// How far a citadel reaches: its heart's reach for the land, as the turn fixed it, times the land's multiplier. Before
/// the turn fixes it, the answer is the reach that the turn will fix. A question changes nothing in the world.
float CitadelReach(entt::entity temple, openblack::influence_rules::HeartLandRule rule)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* stored = registry.TryGet<const CitadelInfluence>(temple);
	const float reach = stored != nullptr ? stored->reach : HeartReachForLand(temple, rule);
	return Globals().playerInfluenceMultiplier * reach;
}

/// This computer's hand where the frames draw it, if it is in the world. Only the frames of this computer measure from
/// here.
std::optional<glm::vec3> HandPosition()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetDrawnHandPosition() : std::nullopt;
}

/// The point under the cursor that the last hand report of a player picked, none before the first report or for a
/// player with no hands
std::optional<glm::vec3> ReportedPickOf(PlayerNames player)
{
	if (!Locator::handSystem::has_value())
	{
		return std::nullopt;
	}
	const auto hands = Locator::handSystem::value().GetHandsOf(player);
	if (!hands.has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto hand = (*hands)[static_cast<size_t>(HandSystemInterface::Side::Left)];
	const auto* reported = registry.Valid(hand) ? registry.TryGet<const ReportedHand>(hand) : nullptr;
	return reported != nullptr && reported->collidePoint != glm::vec3(0.0f) ? std::optional(reported->collidePoint)
	                                                                        : std::nullopt;
}

/// The player whose hand this computer moves and draws. Only the frames of this computer ask.
PlayerNames OwnPlayer()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
}

/// A player's entity on this land, if they are on it
std::optional<entt::entity> PlayerEntityOf(PlayerNames player)
{
	std::optional<entt::entity> found;
	Locator::entitiesRegistry::value().Each<const Player>([&found, player](entt::entity entity, const Player& each) {
		if (each.name == player)
		{
			found = entity;
		}
	});
	return found;
}

/// The reach of each source of influence of a player that is neither a town nor a citadel, anti-influence too
std::vector<float> SourceReaches(PlayerNames player)
{
	std::vector<float> reaches;
	Locator::entitiesRegistry::value().Each<const InfluenceSource>([&](const InfluenceSource& source) {
		if (source.player == player)
		{
			reaches.push_back(source.radius);
		}
	});
	return reaches;
}

influence::Ground LandHeight()
{
	return [](glm::vec2 point) {
		return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
	};
}
} // namespace

void InfluenceSystem::SaveState(reflection::BinaryWriter& out) const
{
	// Keep the old place of a removed field, so the saved layout does not change.
	reflection::Save(out, uint32_t {0});
	// Each circle of the borders keeps its place, its size and its hidden columns. Its curtain is made again from the land.
	reflection::Save(out, _circles.size());
	for (const auto& circle : _circles)
	{
		reflection::Save(out, circle.player);
		reflection::Save(out, circle.centre);
		reflection::Save(out, circle.radius);
		reflection::Save(out, circle.hidden);
		reflection::Save(out, circle.dead);
	}
	reflection::Save(out, _borderShown);
	reflection::Save(out, _bordersDirty);
	reflection::SavePresentation(out, _scrollClock);
	reflection::SavePresentation(out, _scrollRemainder);
	reflection::SavePresentation(out, _ripples);
	reflection::SavePresentation(out, _handWasInside);
	reflection::SavePresentation(out, _handSeen);
	reflection::SavePresentation(out, _handBefore);
}

bool InfluenceSystem::LoadState(reflection::BinaryReader& in)
{
	// Keep the old place of a removed field, so the saved layout does not change.
	uint32_t removedField = 0;
	reflection::Load(in, removedField);
	size_t count = 0;
	reflection::Load(in, count);
	_circles.clear();
	const auto ground = LandHeight();
	for (size_t i = 0; i < count && !in.Failed(); ++i)
	{
		influence::Circle circle {};
		reflection::Load(in, circle.player);
		reflection::Load(in, circle.centre);
		reflection::Load(in, circle.radius);
		reflection::Load(in, circle.hidden);
		reflection::Load(in, circle.dead);
		circle.curtain = influence::MakeCurtain(ground, circle.centre, circle.radius);
		_circles.push_back(std::move(circle));
	}
	reflection::Load(in, _borderShown);
	reflection::Load(in, _bordersDirty);
	reflection::Load(in, _scrollClock);
	reflection::Load(in, _scrollRemainder);
	reflection::Load(in, _ripples);
	reflection::Load(in, _handWasInside);
	reflection::Load(in, _handSeen);
	reflection::Load(in, _handBefore);
	if (_heartLandRule == openblack::influence_rules::HeartLandRule::Usual)
	{
		// An old save of Creature Isle keeps a reach that is too small. No rule changes the reach after the first turn, so
		// the heart gives the same reach again to a save that is right.
		auto& registry = Locator::entitiesRegistry::value();
		registry.Each<CitadelInfluence>([this](entt::entity temple, CitadelInfluence& influence) {
			influence.reach = HeartReachForLand(temple, _heartLandRule);
		});
	}
	return !in.Failed();
}

void InfluenceSystem::Reset()
{
	_circles.clear();
	_ripples.clear();
	_borderShown.fill(false);
	_bordersDirty = true;
}

void InfluenceSystem::NoteReach(float reach, float drawn)
{
	if (std::fabs(reach - drawn) > k_RedrawReach)
	{
		_bordersDirty = true;
	}
}

void InfluenceSystem::StartTownInfluence(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity) || !registry.AllOf<Town>(entity))
	{
		return;
	}
	// A town that a scaffold founded has no base influence
	const float base = registry.Get<const Town>(entity).zeroBaseInfluence
	                       ? 0.0f
	                       : TownBaseInfluence(TownMultiplierOf(registry, entity), _townBaseRule);
	auto& influence =
	    registry.AnyOf<TownInfluence>(entity) ? registry.Get<TownInfluence>(entity) : registry.Assign<TownInfluence>(entity);
	influence.radius = base;
}

void InfluenceSystem::AddBuildingInfluence(entt::entity entity, entt::entity building)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity) || !registry.AllOf<Town, TownInfluence>(entity) || !registry.Valid(building))
	{
		return;
	}
	// The buildings of a town that a scaffold founded add nothing either
	if (registry.Get<const Town>(entity).zeroBaseInfluence)
	{
		return;
	}
	const auto* tribe = registry.TryGet<const Tribe>(entity);
	auto& influence = registry.Get<TownInfluence>(entity);
	influence.radius = openblack::influence_rules::AddBuilding(
	    influence.radius, InfluenceOfBuilding(building, tribe != nullptr ? *tribe : Tribe::NONE));
}

void InfluenceSystem::FinishTownInfluence(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity) || !registry.AllOf<Town, TownInfluence>(entity))
	{
		return;
	}
	// Every town has a player, also a town of the neutral player, thus the multiplier always applies
	auto& influence = registry.Get<TownInfluence>(entity);
	influence.radius = openblack::influence_rules::TimesMultiplier(influence.radius, Globals().townInfluenceMultiplier);
}

void InfluenceSystem::MarkTownInfluence(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity) || !registry.AllOf<Town, TownInfluence>(entity) ||
	    registry.Get<const Town>(entity).owner == PlayerNames::NEUTRAL)
	{
		return;
	}
	const auto& influence = registry.Get<const TownInfluence>(entity);
	NoteReach(influence.radius, influence.drawnRadius);
}

void InfluenceSystem::FixCitadelReaches()
{
	for (const auto citadel : Citadels())
	{
		if (citadel != entt::null)
		{
			FixCitadelReach(citadel, _heartLandRule);
		}
	}
}

void InfluenceSystem::ProcessRings()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	registry.Each<const InfluenceSource, Transform>(
	    [&registry, &gone](entt::entity ring, const InfluenceSource& source, Transform& transform) {
		    const auto* thing = source.follows != entt::null && registry.Valid(source.follows)
		                            ? registry.TryGet<const Transform>(source.follows)
		                            : nullptr;
		    switch (openblack::influence_rules::TurnOfRing(source.follows != entt::null, thing != nullptr))
		    {
		    case openblack::influence_rules::RingTurn::Stays:
			    break;
		    case openblack::influence_rules::RingTurn::Follows:
		    {
			    // The ring goes to the map position of the thing: a creature is where its last turn put it
			    const auto place = ecs::thing_map_place::Of(registry, source.follows);
			    transform.position = {map_coords::ToMetres(place.x), thing->position.y, map_coords::ToMetres(place.z)};
			    break;
		    }
		    case openblack::influence_rules::RingTurn::Goes:
			    gone.push_back(ring);
			    break;
		    }
	    });
	for (const auto ring : gone)
	{
		registry.Destroy(ring);
	}
}

void InfluenceSystem::LandLaidOut()
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto citadels = Citadels();
	registry.Each<const Player, PlayerInfluencePower>([&](const Player& player, PlayerInfluencePower& power) {
		const auto index = static_cast<size_t>(player.name);
		if (index >= citadels.size() || citadels.at(index) == entt::null)
		{
			return;
		}
		// No town has had a turn yet, so each reaches as far as when it was made: with no buildings, and without the
		// multipliers of the land and of the town. In Creature Isle, a land script gives the multiplier of a town after
		// the town is made.
		std::vector<float> towns;
		registry.Each<const Town>([&](const Town& town) {
			if (town.owner == player.name)
			{
				towns.push_back(TownBaseInfluence(1.0f, _townBaseRule));
			}
		});
		const float total = influence_rules::InfluencePowerOf(CitadelReach(citadels.at(index), _heartLandRule), towns,
		                                                      SourceReaches(player.name));
		power.power = total;
		power.average = player_relations::NextAverageInfluence(power.average, total);
		player_statistics::CountInfluence(registry, player.name, total);
	});
}

void InfluenceSystem::ProcessCitadels()
{
	const auto citadels = Citadels();
	auto& registry = Locator::entitiesRegistry::value();
	for (size_t player = 0; player < citadels.size(); ++player)
	{
		const auto citadel = citadels.at(player);
		if (citadel == entt::null)
		{
			continue;
		}
		// A player's border shows once their temple stands wholly built, and stays for the rest of the land
		if (player < _borderShown.size())
		{
			const auto* progress = registry.TryGet<const BuildProgress>(citadel);
			_borderShown.at(player) =
			    influence::BorderShows(_borderShown.at(player), progress != nullptr ? progress->built : 1.0f);
		}
		const auto& fixed = FixCitadelReach(citadel, _heartLandRule);
		NoteReach(CitadelReach(citadel, _heartLandRule), fixed.drawnRadius);
	}
}

void InfluenceSystem::DrawBorders()
{
	_circles.clear();
	auto& registry = Locator::entitiesRegistry::value();
	const auto citadels = Citadels();
	const auto ground = LandHeight();
	// Every player's but the neutral one's: a circle about their citadel, then one about each of their towns. A ring of
	// influence that a script makes gives influence, but it has no circle on the border.
	for (const auto name : ecs::game_players::Gods())
	{
		if (const auto citadel = citadels.at(static_cast<size_t>(name)); citadel != entt::null)
		{
			auto& fixed = FixCitadelReach(citadel, _heartLandRule);
			const float reach = CitadelReach(citadel, _heartLandRule);
			if (const auto* transform = registry.TryGet<const Transform>(citadel); transform != nullptr && reach != 0.0f)
			{
				influence::AddCircle(_circles, name, transform->position, reach, ground);
			}
			fixed.drawnRadius = reach;
		}
		registry.Each<const Town, TownInfluence, const Transform>(
		    [&](const Town& town, TownInfluence& influence, const Transform& transform) {
			    if (town.owner != name)
			    {
				    return;
			    }
			    if (influence.radius != 0.0f)
			    {
				    influence::AddCircle(_circles, name, transform.position, influence.radius, ground);
			    }
			    influence.drawnRadius = influence.radius;
		    });
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		// The testbed has no citadel, so its source of influence keeps a border for the scenarios to show
		registry.Each<const InfluenceSource, const Transform>(
		    [&](entt::entity entity, const InfluenceSource& source, const Transform& transform) {
			    if (source.player == name && source.radius > 0.0f && registry.AllOf<TestbedBorder>(entity))
			    {
				    influence::AddCircle(_circles, name, transform.position, source.radius, ground);
			    }
		    });
#endif
	}
	_bordersDirty = false;
}

void InfluenceSystem::ProcessTurn(uint32_t turn)
{
	ProcessCitadels();
	if (_bordersDirty && turn % k_RedrawTurns == 0)
	{
		DrawBorders();
	}
}

bool InfluenceSystem::Shielded(PlayerNames player, const glm::vec3& point)
{
	return Shielded(player, map_coords::FromMetres({point.x, point.z}));
}

bool InfluenceSystem::Shielded(PlayerNames player, const map_coords::MapCoords& position)
{
	// A place at the edge of the shield is in the shield
	bool shielded = false;
	Locator::entitiesRegistry::value().Each<const AntiInfluence, const Transform>(
	    [&](const AntiInfluence& ring, const Transform& transform) {
		    shielded =
		        shielded || (ring.owner != player &&
		                     gutils::GetDistanceInMetres(map_coords::FromMetres({transform.position.x, transform.position.z}),
		                                                 position) <= ring.radius);
	    });
	return shielded;
}

bool InfluenceSystem::InAntiInfluence(PlayerNames player, const glm::vec3& point)
{
	return InAntiInfluence(player, map_coords::FromMetres({point.x, point.z}));
}

bool InfluenceSystem::InAntiInfluence(PlayerNames player, const map_coords::MapCoords& position)
{
	return Shielded(player, position) || InScriptAntiInfluence(player, position);
}

bool InfluenceSystem::InScriptAntiInfluence(PlayerNames player, const map_coords::MapCoords& position)
{
	// An anti-influence that a script made for the player keeps the player out, up to and at its edge
	const auto& registry = Locator::entitiesRegistry::value();
	bool anti = false;
	registry.Each<const InfluenceSource, const Transform>([&](const InfluenceSource& source, const Transform& transform) {
		const auto& at = transform.position;
		anti = anti || (source.anti && source.player == player &&
		                gutils::GetDistanceInMetres(map_coords::FromMetres({at.x, at.z}), position) <= source.radius);
	});
	return anti;
}

float InfluenceSystem::CitadelReachOf(PlayerNames player) const
{
	const auto index = static_cast<size_t>(player);
	const auto citadels = Citadels();
	if (index >= citadels.size() || citadels.at(index) == entt::null)
	{
		return 0.0f;
	}
	return CitadelReach(citadels.at(index), _heartLandRule);
}

float InfluenceSystem::InfluencePower(PlayerNames player) const
{
	const auto entity = PlayerEntityOf(player);
	if (!entity.has_value())
	{
		return 0.0f;
	}
	const auto* noted = Locator::entitiesRegistry::value().TryGet<const PlayerInfluencePower>(*entity);
	return noted != nullptr ? noted->power : 0.0f;
}

std::optional<float> InfluenceSystem::RelativeInfluencePower(PlayerNames player) const
{
	// All the players add their noted powers in the order of their numbers
	std::vector<std::pair<PlayerNames, float>> players;
	Locator::entitiesRegistry::value().Each<const Player, const PlayerInfluencePower>(
	    [&players](const Player& each, const PlayerInfluencePower& noted) { players.emplace_back(each.name, noted.power); });
	std::ranges::sort(players, {}, &std::pair<PlayerNames, float>::first);
	std::vector<float> powers;
	powers.reserve(players.size());
	std::ranges::transform(players, std::back_inserter(powers), &std::pair<PlayerNames, float>::second);
	return influence_rules::RelativeInfluencePower(InfluencePower(player), powers);
}

void InfluenceSystem::NoteInfluencePower(PlayerNames player)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = PlayerEntityOf(player);
	auto* noted = entity.has_value() ? registry.TryGet<PlayerInfluencePower>(*entity) : nullptr;
	if (noted == nullptr)
	{
		return;
	}
	float citadelReach = 0.0f;
	if (const auto citadel = CitadelOf(player); citadel != entt::null)
	{
		citadelReach = CitadelReach(citadel, _heartLandRule);
	}
	// The towns add their reaches in the order of the player's town list
	std::vector<float> towns;
	for (const auto town : player_towns::InOrder(registry, player))
	{
		if (const auto* influence = registry.TryGet<const TownInfluence>(town))
		{
			towns.push_back(influence->radius);
		}
	}
	noted->power = influence_rules::InfluencePowerOf(citadelReach, towns, SourceReaches(player));
	noted->average = player_relations::NextAverageInfluence(noted->average, noted->power);
	player_statistics::CountInfluence(registry, player, noted->power);
}

void InfluenceSystem::ProcessVirtualInfluence(PlayerNames player, uint32_t turn)
{
	if (player == PlayerNames::NEUTRAL || !Locator::playerSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto entity = PlayerEntityOf(player);
	if (!entity.has_value())
	{
		return;
	}
	// The hand of every god keeps a share of the god's influence past the border, also the hand of a god that no person
	// plays. A person's share measures from the point that the hand reports picked. The share of a god that no person
	// plays measures from the hand that its computer mind reported.
	const auto* mind = Locator::entitiesRegistry::value().TryGet<const ComputerPlayer>(*entity);
	const auto hand =
	    virtual_influence::TurnHandPoint(Locator::playerSystem::value().IsHumanPlayer(player), ReportedPickOf(player),
	                                     mind != nullptr ? mind->hand.reported : std::nullopt);
	ProcessVirtualInfluence(*entity, player, hand, turn);
}

void InfluenceSystem::HeldThingUsedOnLand(PlayerNames player)
{
	if (!Locator::infoConstants::has_value() || !Locator::time::has_value())
	{
		return;
	}
	// Measured from where the hand was at the last turn, at the game turn now
	const auto* state = VirtualStateOf(player);
	const auto entity = PlayerEntityOf(player);
	if (state == nullptr || !state->turnHand.has_value() || !entity.has_value())
	{
		return;
	}
	const auto hand = *state->turnHand;
	ProcessVirtualInfluence(*entity, player, hand, Locator::time::value().GetTurn());
}

void InfluenceSystem::ProcessVirtualInfluence(entt::entity entity, PlayerNames player, glm::vec3 hand, uint32_t turn)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& virtualInfluence = registry.AnyOf<VirtualInfluence>(entity) ? registry.Get<VirtualInfluence>(entity)
	                                                                  : registry.Assign<VirtualInfluence>(entity);
	const auto& citadel = Locator::infoConstants::value().citadel;
	const bool shielded = InAntiInfluence(player, hand);
	// Only the player's own influence counts here, not what the hand keeps
	const bool inInfluence = !shielded && PlayerRawInfluence(player, hand) > 0.0f;
	const auto before = virtualInfluence.state;
	// Out of its influence, the hand uses the chants of the player's worship sites. They slow the waning. The player has
	// one hand, so the hand gets all of the chants.
	const float chants =
	    virtual_influence::UsesChants(virtualInfluence.state, shielded, inInfluence) && Locator::worshipSiteSystem::has_value()
	        ? Locator::worshipSiteSystem::value().TakeChantsForVirtualInfluence(player, 1)
	        : 0.0f;
	const virtual_influence::TurnInputs inputs {
	    .hand = hand,
	    .turn = turn,
	    .handShielded = shielded,
	    .handInInfluence = inInfluence,
	    .influencePower = InfluencePower(player),
	    .chants = chants,
	};
	// Back in influence, the next trip out has a new mana path
	if (virtual_influence::ManaPathEnds(virtualInfluence.state, inputs))
	{
		virtualInfluence.shown.manaPathStart.reset();
	}
	virtual_influence::ProcessTurn(virtualInfluence.state, inputs,
	                               {
	                                   .maxDistance = citadel.virtualInfluenceMaxDistance,
	                                   .maxTurns = citadel.virtualInfluenceMaxGameTicks,
	                                   .chantsToDouble = citadel.virtualInfluenceChantsToDouble,
	                               });
	// The log follows the strength the hand keeps past the border, a tenth at a time
	const auto& after = virtualInfluence.state;
	if (static_cast<int>(before.fraction * 10.0f) != static_cast<int>(after.fraction * 10.0f) ||
	    before.anchor.has_value() != after.anchor.has_value())
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Player {}'s hand {} their influence at ({:.1f}, {:.1f}), strength {:.2f}",
		                    static_cast<int>(player), inInfluence ? "is in" : (shielded ? "is shielded from" : "is out of"),
		                    hand.x, hand.z, after.fraction);
	}
}

const virtual_influence::State* InfluenceSystem::VirtualStateOf(PlayerNames player)
{
	const auto entity = PlayerEntityOf(player);
	if (!entity.has_value())
	{
		return nullptr;
	}
	const auto* virtualInfluence = Locator::entitiesRegistry::value().TryGet<const VirtualInfluence>(*entity);
	return virtualInfluence != nullptr ? &virtualInfluence->state : nullptr;
}

namespace
{
/// Stops the hum of the player's hand if it plays. A land change takes the sound with it.
void StopHum(audio::SoundRequestInterface& audio, VirtualInfluence& virtualInfluence)
{
	if (!virtualInfluence.shown.soundStarted)
	{
		return;
	}
	if (audio.EmitterExists(virtualInfluence.hum))
	{
		audio.DestroyEmitter(virtualInfluence.hum);
	}
	virtualInfluence.hum = entt::null;
	virtualInfluence.shown.soundStarted = false;
}
} // namespace

void InfluenceSystem::StopHandHum()
{
	if (!Locator::playerSystem::has_value() || !Locator::sounds::has_value())
	{
		return;
	}
	const auto entity = Locator::playerSystem::value().FindPlayer(OwnPlayer());
	auto& registry = Locator::entitiesRegistry::value();
	if (!entity.has_value() || !registry.Valid(*entity) || !registry.AnyOf<VirtualInfluence>(*entity))
	{
		return;
	}
	StopHum(Locator::sounds::value(), registry.Get<VirtualInfluence>(*entity));
}

void InfluenceSystem::ShowHandInfluence(std::chrono::duration<float, std::milli> gameTime)
{
	if (!Locator::playerSystem::has_value() || !Locator::sounds::has_value())
	{
		return;
	}
	const auto player = OwnPlayer();
	const auto entity = Locator::playerSystem::value().FindPlayer(player);
	auto& registry = Locator::entitiesRegistry::value();
	if (!entity.has_value() || !registry.Valid(*entity) || !registry.AnyOf<VirtualInfluence>(*entity))
	{
		return;
	}
	auto& virtualInfluence = registry.Get<VirtualInfluence>(*entity);
	const auto& state = virtualInfluence.state;
	auto& shown = virtualInfluence.shown;
	auto& audio = Locator::sounds::value();
	const auto hand = HandPosition();
	const auto inInfluence = [this, player](const glm::vec3& point) { return PlayerRawInfluence(player, point) > 0.0f; };
	const bool plays = hand.has_value() && state.anchor.has_value() &&
	                   virtual_influence::HumPlays(state, InAntiInfluence(player, *hand), inInfluence(*hand),
	                                               InAntiInfluence(player, *state.anchor), inInfluence(*state.anchor));
	if (!plays)
	{
		StopHum(audio, virtualInfluence);
		return;
	}
	// Past the border the hand hums, heard alike from both sides, lower the less of its strength is left; it is started
	// again whenever it has played out
	if (!shown.soundStarted)
	{
		shown.soundFraction = state.fraction;
		shown.soundStarted = true;
	}
	// The mana path runs from the hand back to halfway to where it last was in influence, worked out once for each trip
	// out, its sparks in the player's colour dimmed by the strength left
	const auto handCoords = map_coords::FromMetres({hand->x, hand->z});
	if (!shown.manaPathStart.has_value())
	{
		shown.manaPathStart =
		    virtual_influence::ManaPathStart(handCoords, map_coords::FromMetres({state.anchor->x, state.anchor->z}));
	}
	if (const auto scale = virtual_influence::EmitManaPath(shown, state, gameTime.count());
	    scale.has_value() && Locator::effectRequestSystem::has_value() && Locator::terrainSystem::has_value())
	{
		const auto& land = Locator::terrainSystem::value();
		const auto colour = ecs::game_players::Colour(player);
		Locator::effectRequestSystem::value().AddHandManaPathSpark({
		    .from = map_coords::ToWorld(land, handCoords),
		    .to = map_coords::ToWorld(land, *shown.manaPathStart),
		    .rgb = virtual_influence::ScaleColour(colour, *scale) & 0xFFFFFFu,
		});
	}
	const auto pitch = virtual_influence::HumPitchPercent(state, shown);
	if (!audio.EmitterExists(virtualInfluence.hum))
	{
		virtualInfluence.hum = audio::StartGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_VirtualInfluence_04),
		                                                   {.pitchPercent = pitch, .voicePlayType = pack::AudioBankLoop::Once});
	}
	audio.SetEmitterPitch(virtualInfluence.hum, pitch);
}

void InfluenceSystem::Update(std::chrono::duration<float, std::milli> gameTime)
{
	// The border's texture scrolls only in the frames the border is drawn
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool mapShowsInfluence = inTemple && Locator::temple::value().GetMapInfluence().has_value();
	const float cameraHeight = Locator::camera::has_value() ? Locator::camera::value().GetOrigin().y : 0.0f;
	if (influence::CurtainScrolls(inTemple, mapShowsInfluence, cameraHeight))
	{
		_scrollRemainder += gameTime.count();
		const auto step = static_cast<int32_t>(_scrollRemainder);
		_scrollRemainder -= static_cast<float>(step);
		_scrollClock = (_scrollClock + step) % influence::k_ScrollWrap;
	}

	std::erase_if(_ripples,
	              [&gameTime](influence::Ripple& ripple) { return !influence::AdvanceRipple(ripple, gameTime.count()); });

	// While the game runs, the hand crossing a border sounds once, at the hand
	if (Locator::time::value().IsPaused())
	{
		return;
	}
	// A hand whose place is not made of numbers is over no border
	if (const auto hand = HandPosition(); hand.has_value() && std::isfinite(hand->x) && std::isfinite(hand->z) &&
	                                      CrossBorders(*hand) && Locator::soundTagSystem::has_value())
	{
		Locator::soundTagSystem::value().CreatePointSound(static_cast<entt::id_type>(audio::SoundId::G_HandThroughInfluence_01),
		                                                  *hand, false);
	}
}

bool InfluenceSystem::CrossBorders(const glm::vec3& hand)
{
	std::array<bool, k_Players> inside {};
	for (const auto& circle : _circles)
	{
		if (influence::Inside(circle.centre, circle.radius, hand))
		{
			inside.at(static_cast<size_t>(circle.player)) = true;
		}
	}
	bool crossed = false;
	if (!_handSeen)
	{
		// The first time, only where it is
		_handWasInside = inside;
		_handSeen = true;
	}
	else
	{
		for (size_t player = 0; player < k_Players; ++player)
		{
			if (inside.at(player) == _handWasInside.at(player))
			{
				continue;
			}
			_handWasInside.at(player) = inside.at(player);
			// The circle whose edge the hand went over: none if the border moved under a still hand
			const auto circle = std::ranges::find_if(_circles, [&](const influence::Circle& c) {
				return static_cast<size_t>(c.player) == player &&
				       influence::Inside(c.centre, c.radius, _handBefore) != influence::Inside(c.centre, c.radius, hand);
			});
			if (circle == _circles.end() || !IsBorderShown(circle->player))
			{
				continue;
			}
			_ripples.insert(_ripples.begin(), influence::MakeRipple(
			                                      *circle, _handBefore, hand, LandHeight(),
			                                      [](float a, float b) { return Locator::gameRandom::value().CrtRandom(a, b); },
			                                      ecs::game_players::LandNumber()));
			crossed = true;
		}
	}
	_handBefore = {hand.x, 0.0f, hand.z};
	return crossed;
}

bool InfluenceSystem::InfluenceEverywhere()
{
	// On the trip to the Gods' Playground, every player's influence covers the whole land, under a shield too
	return Locator::playgroundTripSystem::has_value() && Locator::playgroundTripSystem::value().InfluenceEverywhere();
}

bool InfluenceSystem::CheatEverywhere(PlayerNames player)
{
	// The debug cheat of a player gives the player full influence at each point. A script's anti-influence still keeps
	// the player out, see CheatInfluence
	return Locator::debugCheatSystem::has_value() &&
	       Locator::debugCheatSystem::value().Has(player, debug_cheats::Cheat::InfiniteInfluence);
}

namespace
{

/// The alliances of a player: those of the first entity of the player that has alliances, or none
const PlayerAllies* AlliesOf(PlayerNames player)
{
	const PlayerAllies* allies = nullptr;
	Locator::entitiesRegistry::value().Each<const Player, const PlayerAllies>(
	    [player, &allies](const Player& owner, const PlayerAllies& found) {
		    if (owner.name == player && allies == nullptr)
		    {
			    allies = &found;
		    }
	    });
	return allies;
}

/// The influence that the allies of a player lend at a place. The first ally, in the order of the numbers, that lends
/// its influence and has some of its own there lends it. Without one the answer is none. `players` are the players of
/// the game, in the order of their numbers.
template <typename Players, typename RawOf>
float LentByAllies(const PlayerAllies* allies, const Players& players, const RawOf& rawOf)
{
	if (allies == nullptr)
	{
		return 0.0f;
	}
	for (const auto ally : players)
	{
		const auto index = static_cast<size_t>(ally);
		if (index >= allies->strength.size() || !player_relations::LendsInfluence(allies->strength.at(index)))
		{
			continue;
		}
		if (const float lent = rawOf(ally); lent > 0.0f)
		{
			return lent;
		}
	}
	return 0.0f;
}

} // namespace

float InfluenceSystem::PlayerInfluence(PlayerNames player, const map_coords::MapCoords& position) const
{
	return WithAllies(player, position, PlayerOwnInfluence(player, position));
}

std::array<float, player_slots::k_PlayerNumbers> InfluenceSystem::PlayerInfluences(const map_coords::MapCoords& position) const
{
	// One pass over the sources of all players gives the same values as a question for each player
	const auto near = RawInfluences(position);
	const bool everywhere = InfluenceEverywhere();
	// The entity of each player (the last one, as VirtualStateOf finds it) and its alliances (the first, as AlliesOf
	// finds them), each from one pass over the players
	const auto& registry = Locator::entitiesRegistry::value();
	std::array<std::optional<entt::entity>, k_Players> entities {};
	registry.Each<const Player>([&entities](entt::entity entity, const Player& each) {
		if (const auto index = static_cast<size_t>(each.name); index < k_Players)
		{
			entities.at(index) = entity;
		}
	});
	std::array<const PlayerAllies*, k_Players> allies {};
	registry.Each<const Player, const PlayerAllies>([&allies](const Player& owner, const PlayerAllies& found) {
		if (const auto index = static_cast<size_t>(owner.name); index < k_Players && allies.at(index) == nullptr)
		{
			allies.at(index) = &found;
		}
	});
	const auto rawOf = [&](PlayerNames ally) {
		const auto allyIndex = static_cast<size_t>(ally);
		return allyIndex < k_Players ? near.raw.at(allyIndex) : PlayerRawInfluence(ally, position);
	};
	std::array<float, k_Players> influences {};
	// The players of the game do not change while the function runs
	const auto players = game_players::All();
	for (const auto player : players)
	{
		const auto index = static_cast<size_t>(player);
		if (index >= k_Players)
		{
			continue;
		}
		float own = 1.0f;
		if (!everywhere && CheatEverywhere(player))
		{
			own = openblack::influence_rules::CheatInfluence(near.scriptAnti.at(index));
		}
		else if (!everywhere)
		{
			const auto* virtualInfluence =
			    entities.at(index).has_value() ? registry.TryGet<const VirtualInfluence>(*entities.at(index)) : nullptr;
			const auto* state = virtualInfluence != nullptr ? &virtualInfluence->state : nullptr;
			own = HandGrant(player, position, state, near.keptOut.at(index)).value_or(near.raw.at(index));
		}
		influences.at(index) = own > 0.0f ? own : LentByAllies(allies.at(index), players, rawOf);
	}
	return influences;
}

float InfluenceSystem::WithAllies(PlayerNames player, const map_coords::MapCoords& position, float own) const
{
	// Where the player's own influence is none or less, an ally can lend its influence
	if (own > 0.0f)
	{
		return own;
	}
	return LentByAllies(AlliesOf(player), game_players::All(),
	                    [this, &position](PlayerNames ally) { return PlayerRawInfluence(ally, position); });
}

std::optional<float> InfluenceSystem::HandGrant(PlayerNames player, const map_coords::MapCoords& position,
                                                const virtual_influence::State* state, std::optional<bool> keptOut) const
{
	if (state == nullptr)
	{
		return std::nullopt;
	}
	// The questions of a game turn measure from where the hand was at the turn; between turns this computer's player's
	// are measured from where their hand is now
	auto hand = state->turnHand;
	if (!_inGameTurn && player == OwnPlayer())
	{
		if (const auto live = HandPosition(); live.has_value())
		{
			hand = live;
		}
	}
	if (!hand.has_value())
	{
		return std::nullopt;
	}
	if (keptOut.has_value() ? *keptOut : InAntiInfluence(player, position))
	{
		return std::nullopt;
	}
	return virtual_influence::Grant(*state, map_coords::FromMetres({hand->x, hand->z}), position);
}

float InfluenceSystem::PlayerOwnInfluence(PlayerNames player, const map_coords::MapCoords& position) const
{
	if (InfluenceEverywhere())
	{
		return 1.0f;
	}
	if (CheatEverywhere(player))
	{
		return openblack::influence_rules::CheatInfluence(InScriptAntiInfluence(player, position));
	}
	if (const auto granted = HandGrant(player, position, VirtualStateOf(player), std::nullopt); granted.has_value())
	{
		return *granted;
	}
	return PlayerRawInfluence(player, position);
}

InfluenceSystem::NearInfluence InfluenceSystem::RawInfluences(const map_coords::MapCoords& position) const
{
	// The same rules as PlayerRawInfluence, with each source measured once for all players
	auto& registry = Locator::entitiesRegistry::value();
	const auto distanceTo = [&position](const glm::vec3& point) {
		return gutils::GetDistanceInMetres(map_coords::FromMetres({point.x, point.z}), position);
	};
	NearInfluence near {};
	const auto players = game_players::All();
	const auto citadels = Citadels();
	const bool network = Locator::time::has_value() && Locator::time::value().IsNetworkGame() &&
	                     !(Locator::landSystem::has_value() && Locator::landSystem::value().OnTestbed());
	const bool everywhere = InfluenceEverywhere();
	const bool insideFence = !Locator::cameraZoneSystem::has_value() || [&position]() {
		const auto& zones = Locator::cameraZoneSystem::value().GetZones();
		const auto metres = map_coords::ToMetres(position);
		return camera_zones::ScriptInfluenceCounts(zones.fence, zones.fenceOn, glm::vec3(metres.x, 0.0f, metres.y));
	}();

	// The shields that the place is in, by their owners. A place at the edge of a shield is in it.
	std::vector<PlayerNames> shieldOwners;
	registry.Each<const AntiInfluence, const Transform>([&](const AntiInfluence& ring, const Transform& transform) {
		if (distanceTo(transform.position) <= ring.radius)
		{
			shieldOwners.push_back(ring.owner);
		}
	});
	// The anti-influences that a script made, which keep their player out up to and at their edge, and the influence of
	// each other source, in the order of the sources. The anti-influence of a held thing keeps the share of the hand out,
	// but it does not change the sum.
	std::array<bool, k_Players> anti {};
	std::array<bool, k_Players> antiInSum {};
	std::vector<std::pair<size_t, float>> sourceInfluence;
	const auto range = Locator::infoConstants::has_value() ? Locator::infoConstants::value().influence : GInfluenceInfo {};
	registry.Each<const InfluenceSource, const Transform>([&](const InfluenceSource& source, const Transform& transform) {
		const auto index = static_cast<size_t>(source.player);
		if (index >= k_Players)
		{
			return;
		}
		const float distance = distanceTo(transform.position);
		if (source.anti)
		{
			const bool inside = distance <= source.radius;
			anti.at(index) = anti.at(index) || inside;
			antiInSum.at(index) = antiInSum.at(index) || (inside && CountsInSum(registry, source));
			return;
		}
		if (!CountsInSum(registry, source))
		{
			return;
		}
		sourceInfluence.emplace_back(index,
		                             influence::OnRange(distance, source.radius, range.percentageFullInfluence,
		                                                range.percentageDistanceForDecreasingGradient, range.valueOfSmall));
	});
	// The towns that reach the place, in the order of each player's town list
	std::array<std::vector<openblack::influence_rules::ReachingTown>, k_Players> reaching;
	registry.Each<const Town, const TownInfluence, const Transform>(
	    [&](const Town& town, const TownInfluence& influence, const Transform& transform) {
		    const auto index = static_cast<size_t>(town.owner);
		    if (index < k_Players && distanceTo(transform.position) < influence.radius)
		    {
			    reaching.at(index).push_back({.gained = town.gained, .radius = influence.radius});
		    }
	    });

	for (const auto player : players)
	{
		const auto index = static_cast<size_t>(player);
		if (index >= k_Players)
		{
			continue;
		}
		const bool shielded = std::ranges::any_of(shieldOwners, [player](PlayerNames owner) { return owner != player; });
		near.keptOut.at(index) = shielded || anti.at(index);
		near.scriptAnti.at(index) = anti.at(index);
		if (CheatEverywhere(player))
		{
			near.raw.at(index) = openblack::influence_rules::CheatInfluence(anti.at(index));
			continue;
		}
		const auto citadel = citadels.at(index);
		const bool hasTemple = citadel != entt::null;
		if (!openblack::influence_rules::CanHaveInfluence(network, hasTemple))
		{
			continue;
		}
		if (everywhere)
		{
			near.raw.at(index) = 1.0f;
			continue;
		}
		if (shielded || !insideFence || antiInSum.at(index))
		{
			continue;
		}
		float sum = 0.0f;
		if (hasTemple)
		{
			const float reach = CitadelReach(citadel, _heartLandRule);
			if (const auto* transform = registry.TryGet<const Transform>(citadel);
			    transform != nullptr && distanceTo(transform->position) < reach)
			{
				sum = reach;
			}
		}
		sum = openblack::influence_rules::AddReachingTowns(sum, reaching.at(index));
		for (const auto& [owner, value] : sourceInfluence)
		{
			if (owner == index)
			{
				sum += value;
			}
		}
		near.raw.at(index) = std::clamp(sum, -1.0f, 1.0f);
	}
	return near;
}

float InfluenceSystem::HandPointInfluence(PlayerNames player, const map_coords::MapCoords& hand) const
{
	if (InfluenceEverywhere())
	{
		return 1.0f;
	}
	if (CheatEverywhere(player))
	{
		return WithAllies(player, hand, openblack::influence_rules::CheatInfluence(InScriptAntiInfluence(player, hand)));
	}
	// The place asked is the hand's own, so the hand is inside while it keeps anything
	if (const auto* state = VirtualStateOf(player); state != nullptr && !InAntiInfluence(player, hand))
	{
		if (const auto granted = virtual_influence::Grant(*state, hand, hand); granted.has_value())
		{
			return WithAllies(player, hand, *granted);
		}
	}
	return WithAllies(player, hand, PlayerRawInfluence(player, hand));
}

float InfluenceSystem::PlayerRawInfluence(PlayerNames player, const map_coords::MapCoords& position) const
{
	if (CheatEverywhere(player))
	{
		return openblack::influence_rules::CheatInfluence(InScriptAntiInfluence(player, position));
	}
	auto& registry = Locator::entitiesRegistry::value();
	// Each is measured from its map position, in the game's map units
	const auto distanceTo = [&position](const glm::vec3& point) {
		return gutils::GetDistanceInMetres(map_coords::FromMetres({point.x, point.z}), position);
	};
	// In a network game a player with no temple has no influence at all. A developer tool's network game on the testbed,
	// which has no temples, is the exception: its hands could do nothing else.
	const auto citadel = CitadelOf(player);
	const bool hasTemple = citadel != entt::null;
	const bool testbed = Locator::landSystem::has_value() && Locator::landSystem::value().OnTestbed();
	if (!openblack::influence_rules::CanHaveInfluence(
	        Locator::time::has_value() && Locator::time::value().IsNetworkGame() && !testbed, hasTemple))
	{
		return 0.0f;
	}
	// On the trip to the Gods' Playground the player has full influence at each point
	if (InfluenceEverywhere())
	{
		return 1.0f;
	}
	// Under another player's shield a player has no influence at all, nor within an anti-influence a script made for them
	if (Shielded(player, position))
	{
		return 0.0f;
	}
	// Outside the camera's fence the player has no influence at all, also from the citadel and the towns
	const bool insideFence = !Locator::cameraZoneSystem::has_value() || [&position]() {
		const auto& zones = Locator::cameraZoneSystem::value().GetZones();
		const auto metres = map_coords::ToMetres(position);
		return camera_zones::ScriptInfluenceCounts(zones.fence, zones.fenceOn, glm::vec3(metres.x, 0.0f, metres.y));
	}();
	if (!insideFence)
	{
		return 0.0f;
	}
	bool anti = false;
	registry.Each<const InfluenceSource, const Transform>([&](const InfluenceSource& source, const Transform& transform) {
		anti = anti || (source.anti && source.player == player && CountsInSum(registry, source) &&
		                distanceTo(transform.position) <= source.radius);
	});
	if (anti)
	{
		return 0.0f;
	}
	float sum = 0.0f;
	// The citadel's reach, where it reaches
	if (hasTemple)
	{
		const float reach = CitadelReach(citadel, _heartLandRule);
		if (const auto* transform = registry.TryGet<const Transform>(citadel);
		    transform != nullptr && distanceTo(transform->position) < reach)
		{
			sum = reach;
		}
	}
	// And each of the player's towns', where it reaches, in the order of the player's town list. Only the towns that
	// reach go into the list, so most questions make no list.
	std::vector<openblack::influence_rules::ReachingTown> reaching;
	registry.Each<const Town, const TownInfluence, const Transform>(
	    [&](const Town& town, const TownInfluence& influence, const Transform& transform) {
		    if (town.owner == player && distanceTo(transform.position) < influence.radius)
		    {
			    reaching.push_back({.gained = town.gained, .radius = influence.radius});
		    }
	    });
	sum = openblack::influence_rules::AddReachingTowns(sum, reaching);
	// And each other source of the player's, by how far into it the place is. The influence table sets the parts of
	// the radius where the influence is whole and where it falls.
	const auto range = Locator::infoConstants::has_value() ? Locator::infoConstants::value().influence : GInfluenceInfo {};
	registry.Each<const InfluenceSource, const Transform>([&](const InfluenceSource& source, const Transform& transform) {
		if (source.player == player && !source.anti && CountsInSum(registry, source))
		{
			sum += influence::OnRange(distanceTo(transform.position), source.radius, range.percentageFullInfluence,
			                          range.percentageDistanceForDecreasingGradient, range.valueOfSmall);
		}
	});
	return std::clamp(sum, -1.0f, 1.0f);
}

bool InfluenceSystem::IsBorderShown(PlayerNames player) const
{
	const auto index = static_cast<size_t>(player);
	return index < _borderShown.size() && _borderShown.at(index);
}
