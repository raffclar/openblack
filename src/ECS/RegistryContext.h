/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <map>
#include <optional>
#include <unordered_map>
#include <vector>

#include <entt/entity/fwd.hpp>

#include "3D/LandAvoid.h"
#include "3D/VillageLights.h"
#include "Components/Footpath.h"
#include "Components/MapScriptGlobals.h"
#include "Components/Stream.h"
#include "Components/Town.h"
#include "Components/VillageLight.h"
#include "Creature/BonusCreatures.h"
#include "Creature/CreatureExplorationMap.h"
#include "ECS/GameEndRules.h"
#include "ECS/StatisticsRules.h"
#include "Enums.h"
#include "PlayerSlots.h"

namespace openblack::ecs
{
struct RegistryContext
{
	/// The footpaths that the land's script made, the newest first, as the script's footpath commands count them
	std::vector<entt::entity> scriptFootpaths;
	/// The things that the footpaths go round, put on the map or removed from it since the footpaths' last turn, in order
	std::vector<components::FootpathObstacleChange> footpathObstacleChanges;
	/// Each thing on the map that the footpaths go round, as it was when it was put there
	std::unordered_map<entt::entity, components::FootpathObstacleChange> footpathObstacles;
	/// The streams and the towns by their numbers. The turns go through them in the order of their numbers, which is
	/// the same with each C++ library, so that each build plays the same turns.
	std::map<components::Stream::Id, entt::entity> streams;
	std::map<uint32_t, entt::entity> towns;
	components::VillageLightFlames villageLightFlames {.clock = 0, .starts = village_lights::k_FlameStarts};
	components::MapScriptGlobals mapScriptGlobals;
	/// The rock-tapping sounds go round in turn: the next of the four a tap of the hand plays, and the next a creature's
	/// smash of a rock plays
	uint8_t nextHandRockTap {0};
	uint8_t nextCreatureRockSmash {0};
	/// The scripts let the player go into their temple by tapping its entrance. They allow it until they say otherwise, and
	/// every land starts allowing it again.
	bool scriptLetsTempleBeEntered {true};
	/// A script tells a builder that needs wood to first walk away from its site to wait for wood (SET_INTRO_BUILDING)
	bool scriptBuildersWaitForWood {false};
	/// How many orders the scripts gave the camera: each command that takes, moves, turns or gives back the camera adds
	/// one. The view report of a player tells how many of them its camera got, so that the turns know when the camera's
	/// arrival in the report comes after the last order.
	uint32_t scriptCameraOrders {0};
	/// Each player's temple entrances take the cursor from the first turn a temple of theirs stands fully built on this
	/// land, until the land is left
	std::array<bool, player_slots::k_PlayerNumbers> templeEntrancesTakeCursor {};
	/// The game is over: the local player's temple is being destroyed
	bool gameOver {false};
	/// A skirmish: a playground land, a land of a network game or a generated land for more than one player. The loss of
	/// a temple does not end it.
	bool skirmish {false};
	/// The land of a network game waits for the humans of the network session. At the turn that they join, each slot with
	/// no player gets a computer god.
	bool slotsWaitForHumans {false};
	/// The players of the god slots that the lobby of the network game closed, by player number. No god plays them.
	std::array<bool, player_slots::k_PlayerNumbers> closedSlots {};
	/// The end of a skirmish or a network game: whether it is decided, and the last place that a god took
	game_end::State gameEnd;
	/// Once a script or the hand has forced an action on a creature, a free creature always agrees to play, to be friends
	/// or to be shown something when another creature asks it, until the land changes
	bool partnersAlwaysAgree {false};
	/// The temple hearts' beam sounds go round in turn: the next of the five a beam plays
	uint32_t nextHeartBeamSound {0};
	/// The same five, for the beams of a hurt heart, which keep their own turn
	uint32_t nextDamageBeamSound {0};
	/// How many creatures the game made, which gives each creature its place in the order of creation
	uint64_t creaturesMade {0};
	/// The order towns are gained by their players in, the next to be given
	uint32_t nextTownGained {0};
	/// The order the game makes towns in, the next to be given
	uint32_t nextTownMade {0};
	/// The people of each player's towns as the players' turn counts them, by player number, the neutral player last:
	/// none at the start of a player's turn, and each town adds its people after its own turn
	std::array<uint32_t, player_slots::k_PlayerNumbers> peopleCountedInTurn {};
	/// Where creatures may go on the land, worked out once the land is there and first asked for
	std::optional<land_avoid::Map> landAvoid;
	/// How far the bones of each species reach from its middle. The first request measures it from the model, and later
	/// requests use the stored value. The value changes nothing in the game, thus it can change through a const context.
	mutable std::array<std::optional<float>, static_cast<size_t>(CreatureType::_COUNT)> creatureBoneReach {};
	/// The names of the game's table of named people already given to a villager on this land, one mark for each row. The
	/// list starts with a mark for each row of the base game, and grows when a later row of Creature Isle is given.
	std::vector<uint8_t> namedVillagersUsed = std::vector<uint8_t>(0x30, 0);
	/// How many things have been made so far, the next one's place in the order they were made
	uint32_t thingsMade {0};
	/// How many living things (creatures, villagers and animals) the game made, the next one's place in the list of the
	/// living
	uint64_t livingMade {0};
	/// How many listed things (as dances, forests, fireflies and rewards) the game made, the next one's place in the list
	/// of its kind
	uint64_t listedMade {0};
	/// The Show Villager Names key has the named villagers' names up, and the Show Villager Details key every villager's
	/// details; a new land starts with both down
	bool villagerNamesShown {false};
	bool villagerDetailsShown {false};
	/// The game turn on which any creature last cast each of the miracles that impress, in the order of
	/// creature_mind::k_ImpressiveMiracles. A new land starts with all at 0.
	std::array<uint32_t, 4> impressiveMiracleCastTurn {};
	/// The regions of the land that creatures find places in, made when the land and its towns are ready
	std::optional<creature_exploration::RegionMap> explorationMap;
	/// The statistics the game keeps once for everyone, which a new land starts again
	statistics::GlobalFigures globalStatistics;
	/// The bonus creatures that the scripts of a network game read, one bit for each (creature_swap::MaskOf). A network
	/// game starts with all five, as a game alone does. Only the turn command of the debug menu changes the set, thus
	/// each computer keeps the same set.
	uint8_t networkBonusCreatures {creature_swap::k_DefaultUnlockedMask};
	/// The villagers that the Temple villagers debug window of each player made, so that the window can take them away.
	/// In a network game each computer adds them at the turn of the act, thus the list is the same on each computer.
	std::array<std::vector<entt::entity>, player_slots::k_PlayerNumbers> debugMadeVillagers {};
};
} // namespace openblack::ecs
