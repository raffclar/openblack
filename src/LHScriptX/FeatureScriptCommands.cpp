/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FeatureScriptCommands.h"

#include <algorithm>
#include <iterator>
#include <limits>
#include <tuple>
#include <utility>
#include <vector>

#include <glm/gtx/polar_coordinates.hpp>
#include <glm/gtx/string_cast.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/DayNightClock.h"
#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "Animals/GrazerRules.h"
#include "Animals/HunterRules.h"
#include "Camera/StartCamera.h"
#include "Camera/ZoomToPlaces.h"
#include "Common/StringUtils.h"
#include "Common/X87Angle.h"
#include "ECS/Archetypes/AbodeArchetype.h"
#include "ECS/Archetypes/AnimatedStaticArchetype.h"
#include "ECS/Archetypes/ArenaArchetype.h"
#include "ECS/Archetypes/BigForestArchetype.h"
#include "ECS/Archetypes/CitadelArchetype.h"
#include "ECS/Archetypes/DeadTreeArchetype.h"
#include "ECS/Archetypes/DrinkWaypointArchetype.h"
#include "ECS/Archetypes/FeatureArchetype.h"
#include "ECS/Archetypes/FieldArchetype.h"
#include "ECS/Archetypes/FishFarmArchetype.h"
#include "ECS/Archetypes/FlowersArchetype.h"
#include "ECS/Archetypes/MistArchetype.h"
#include "ECS/Archetypes/MobileObjectArchetype.h"
#include "ECS/Archetypes/MobileStaticArchetype.h"
#include "ECS/Archetypes/PlayerArchetype.h"
#include "ECS/Archetypes/PotArchetype.h"
#include "ECS/Archetypes/StreamSegmentArchetype.h"
#include "ECS/Archetypes/StreetLanternArchetype.h"
#include "ECS/Archetypes/TownArchetype.h"
#include "ECS/Archetypes/TreeArchetype.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/Archetypes/VillagerArchetype.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/BaseOnly.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Footpath.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/GroundPrint.h"
#include "ECS/Components/HiddenByState.h"
#include "ECS/Components/Influence.h"
#include "ECS/Components/LandForest.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Stream.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownInfluenceMultiplier.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/ComputerPlayerStart.h"
#include "ECS/CreatureFromFile.h"
#include "ECS/FootpathRules.h"
#include "ECS/GamePlayers.h"
#include "ECS/MobileObjectRecord.h"
#include "ECS/PlacedTurn.h"
#include "ECS/PlayerTowns.h"
#include "ECS/PotCall.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/ArtefactSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#if defined(OPENBLACK_DEVELOPER_TOOLS)
#include "ECS/Systems/EditorSystemInterface.h"
#endif
#include "ECS/Systems/FireflySystemInterface.h"
#include "ECS/Systems/FootpathSystemInterface.h"
#include "ECS/Systems/ForestSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/ResourceStoreSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "ECS/TemporaryStoreRules.h"
#include "ECS/TownAreaRules.h"
#include "ECS/TownDesire.h"
#include "ECS/TownPlanning.h"
#include "ECS/VillageTotem.h"
#include "ECS/WorldObjects.h"
#include "FileSystem/FileSystemInterface.h"
#include "Hand/HandStart.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/ResourcePiles.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptingBindingUtils.h"

using namespace openblack;
using namespace openblack::lhscriptx;
using namespace openblack::ecs::archetypes;
using namespace openblack::ecs::components;

namespace
{
template <class C, size_t size>
constexpr std::unordered_map<std::string_view, C> makeLookup(std::array<std::string_view, size> strings)
{
	std::unordered_map<std::string_view, C> table;
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; const auto& str : strings)
	{
		table.insert(std::make_pair(str, static_cast<C>(i)));
		++i;
	}
	return table;
}

const auto k_PlayerLookup = makeLookup<PlayerNames>(k_PlayerNamesStrs);
const auto k_TribeLookup = makeLookup<Tribe>(k_TribeStrs);
const auto k_VillagerNumberLookup = makeLookup<VillagerNumber>(k_VillagerNumberStrs);

std::tuple<Tribe, VillagerNumber> GetVillagerTribeAndNumber(const std::string& villagerTribeWithType)
{
	const auto pos = villagerTribeWithType.find_first_of('_');
	const auto tribeStr = villagerTribeWithType.substr(0, pos);
	const auto roleStr = villagerTribeWithType.substr(pos + 1);

	try
	{
		const auto tribe = k_TribeLookup.at(tribeStr);
		const auto role = k_VillagerNumberLookup.at(roleStr);
		return std::make_tuple(tribe, role);
	}
	catch (...)
	{
		std::throw_with_nested(std::runtime_error("Could not recognize either villager tribe or role"));
	}
}

/// The player a land's script names, in any case; a name that is no player's is the neutral player. A god after the
/// seventh is PLAYER_ and its number.
PlayerNames GetPlayerName(const std::string& name)
{
	const auto upper = string_utils::UpperCase(name);
	if (const auto player = k_PlayerLookup.find(upper); player != k_PlayerLookup.end())
	{
		return player->second;
	}
	return player_slots::PlayerOfScriptName(upper).value_or(PlayerNames::NEUTRAL);
}

/// The hands and the camera of the owner of a citadel start at the citadel when the script makes it. The citadel is at
/// the exact map position that the script gives, at the height of the land there.
void StartHandsAtCitadel(const ScriptCommandParameters& parameters)
{
	if (parameters.size() < 3 || !Locator::handSystem::has_value() || !Locator::terrainSystem::has_value())
	{
		return;
	}
	auto place = parameters[0].GetMapPlace();
	if (!place.has_value())
	{
		float x = 0.0f;
		float y = 0.0f;
		float z = 0.0f;
		parameters[0].GetVector(x, y, z);
		place = map_coords::MapCoords {.x = map_coords::ToFixed(x), .z = map_coords::ToFixed(z), .altitude = 0.0f};
	}
	const float ground = Locator::terrainSystem::value().GetAltitude(place->x, place->z);
	Locator::handSystem::value().StartAtCitadel(GetPlayerName(parameters[2].GetString()),
	                                            hand_start::AtCitadel(*place, ground));
}

/// The object the land's script made last
entt::entity& LastObject()
{
	return Locator::entitiesRegistry::value().Context().mapScriptGlobals.lastObject;
}

/// Whether a thing can keep the footpaths that a footpath link command gives it: the buildings, the fields and fish
/// farms, the worship sites, the features and statics, and the forests
bool KeepsFootpaths(const ecs::Registry& registry, entt::entity thing)
{
	return registry.AnyOf<Abode, Field, FishFarm, WorshipSite, Feature, Flowers, AnimatedStatic, MobileStatic, LandForest,
	                      BigForest, DeadTree, Temple>(thing);
}

/// The town a land script numbers, none for none
entt::entity TownWithId(int32_t townId)
{
	if (townId < 0)
	{
		return entt::null;
	}
	const auto& towns = Locator::entitiesRegistry::value().Context().towns;
	const auto town = towns.find(static_cast<uint32_t>(townId));
	return town != towns.end() ? town->second : entt::null;
}

/// The nearest town to a place however far, by the game's measure of distance across the land. The towns go in the
/// order of the game's list of all the towns, and the first met wins a tie.
entt::entity NearestTownAnywhere(const glm::vec3& position)
{
	return ecs::player_towns::NearestOfAll(Locator::entitiesRegistry::value(), {position.x, position.z});
}
} // namespace

const std::array<const ScriptCommandSignature, 105> FeatureScriptCommands::k_Signatures = {{
    CREATE_COMMAND_BINDING("CREATE_MIST", CreateMist),
    CREATE_COMMAND_BINDING("CREATE_PATH", CreatePath),
    CREATE_COMMAND_BINDING("CREATE_TOWN", CreateTown),
    CREATE_COMMAND_BINDING("SET_TOWN_BELIEF", SetTownBelief),
    CREATE_COMMAND_BINDING("SET_TOWN_BELIEF_CAP", SetTownBeliefCap),
    CREATE_COMMAND_BINDING("SET_TOWN_UNINHABITABLE", SetTownUninhabitable),
    CREATE_COMMAND_BINDING("SET_TOWN_CONGREGATION_POS", SetTownCongregationPos),
    CREATE_COMMAND_BINDING("CREATE_ABODE", CreateAbode),
    CREATE_COMMAND_BINDING("CREATE_PLANNED_ABODE", CreatePlannedAbode),
    CREATE_COMMAND_BINDING("CREATE_TOWN_CENTRE", CreateTownCentre),
    CREATE_COMMAND_BINDING("CREATE_TOWN_SPELL", CreateTownSpell),
    CREATE_COMMAND_BINDING("CREATE_NEW_TOWN_SPELL", CreateNewTownSpell),
    CREATE_COMMAND_BINDING("CREATE_TOWN_CENTRE_SPELL_ICON", CreateTownCentreSpellIcon),
    CREATE_COMMAND_BINDING("CREATE_SPELL_ICON", CreateSpellIcon),
    CREATE_COMMAND_BINDING("CREATE_PLANNED_SPELL_ICON", CreatePlannedSpellIcon),
    CREATE_COMMAND_BINDING("CREATE_VILLAGER", CreateVillager),
    CREATE_COMMAND_BINDING("CREATE_TOWN_VILLAGER", CreateTownVillager),
    CREATE_COMMAND_BINDING("CREATE_SPECIAL_TOWN_VILLAGER", CreateSpecialTownVillager),
    {{"CREATE_VILLAGER_POS"},
     [](const ScriptCommandParameters& ctx) {
	     // The home place is the exact map position that the game reads from the text
	     if (ctx.size() >= 4 && ctx[0].GetMapPlace().has_value())
	     {
		     float x = 0.0f;
		     float y = 0.0f;
		     float z = 0.0f;
		     ctx[1].GetVector(x, y, z);
		     CreateVillagerAtHome(*ctx[0].GetMapPlace(), {x, y, z}, ctx[2].GetString(), ctx[3].GetNumber());
		     return;
	     }
	     InvokeCallableFromContext(ctx, std::function(CreateVillagerPos));
     },
     GetScriptCommandParameters(CreateVillagerPos)},
    {{"CREATE_CITADEL"},
     [](const ScriptCommandParameters& ctx) {
	     InvokeCallableFromContext(ctx, std::function(CreateCitadel));
	     StartHandsAtCitadel(ctx);
     },
     GetScriptCommandParameters(CreateCitadel)},
    CREATE_COMMAND_BINDING("CREATE_PLANNED_CITADEL", CreatePlannedCitadel),
    CREATE_COMMAND_BINDING("CREATE_CREATURE_PEN", CreateCreaturePen),
    CREATE_COMMAND_BINDING("CREATE_WORSHIP_SITE", CreateWorshipSite),
    CREATE_COMMAND_BINDING("CREATE_PLANNED_WORSHIP_SITE", CreatePlannedWorshipSite),
    CREATE_COMMAND_BINDING("CREATE_ANIMAL", CreateAnimal),
    CREATE_COMMAND_BINDING("CREATE_NEW_ANIMAL", CreateNewAnimal),
    CREATE_COMMAND_BINDING("CREATE_FOREST", CreateForest),
    CREATE_COMMAND_BINDING("CREATE_TREE", CreateTree),
    CREATE_COMMAND_BINDING("CREATE_NEW_TREE", CreateNewTree),
    CREATE_COMMAND_BINDING("CREATE_FIELD", CreateField),
    CREATE_COMMAND_BINDING("CREATE_TOWN_FIELD", CreateTownField),
    CREATE_COMMAND_BINDING("CREATE_FISH_FARM", CreateFishFarm),
    CREATE_COMMAND_BINDING("CREATE_TOWN_FISH_FARM", CreateTownFishFarm),
    CREATE_COMMAND_BINDING("CREATE_FEATURE", CreateFeature),
    CREATE_COMMAND_BINDING("CREATE_FLOWERS", CreateFlowers),
    CREATE_COMMAND_BINDING("CREATE_WALL_SECTION", CreateWallSection),
    CREATE_COMMAND_BINDING("CREATE_PLANNED_WALL_SECTION", CreatePlannedWallSection),
    CREATE_COMMAND_BINDING("CREATE_PITCH", CreatePitch),
    CREATE_COMMAND_BINDING("CREATE_POT", CreatePot),
    CREATE_COMMAND_BINDING("CREATE_TOWN_TEMPORARY_POTS", CreateTownTemporaryPots),
    CREATE_COMMAND_BINDING("CREATE_MOBILEOBJECT", CreateMobileObject),
    CREATE_COMMAND_BINDING("CREATE_MOBILESTATIC", CreateMobileStatic),
    CREATE_COMMAND_BINDING("CREATE_MOBILE_STATIC", CreateMobileUStatic),
    CREATE_COMMAND_BINDING("CREATE_DEAD_TREE", CreateDeadTree),
    CREATE_COMMAND_BINDING("CREATE_SCAFFOLD", CreateScaffold),
    CREATE_COMMAND_BINDING("COUNTRY_CHANGE", CountryChange),
    CREATE_COMMAND_BINDING("HEIGHT_CHANGE", HeightChange),
    CREATE_COMMAND_BINDING("CREATE_CREATURE", CreateCreature),
    CREATE_COMMAND_BINDING("CREATE_CREATURE_FROM_FILE", CreateCreatureFromFile),
    CREATE_COMMAND_BINDING("CREATE_FLOCK", CreateFlock),
    CREATE_COMMAND_BINDING("LOAD_LANDSCAPE", LoadLandscape),
    CREATE_COMMAND_BINDING("VERSION", Version),
    CREATE_COMMAND_BINDING("CREATE_AREA", CreateArea),
    {{"START_CAMERA_POS"},
     [](const ScriptCommandParameters& ctx) {
	     // The camera looks at the exact map position that the game reads from the text, at its height above the land
	     if (!ctx.empty() && ctx[0].GetMapPlace().has_value())
	     {
		     float x = 0.0f;
		     float y = 0.0f;
		     float z = 0.0f;
		     ctx[0].GetVector(x, y, z);
		     Locator::landSystem::value().SetStartCameraPlace({x, z}, *ctx[0].GetMapPlace());
		     return;
	     }
	     InvokeCallableFromContext(ctx, std::function(StartCameraPos));
     },
     GetScriptCommandParameters(StartCameraPos)},
    CREATE_COMMAND_BINDING("FLY_BY_FILE", FlyByFile),
    CREATE_COMMAND_BINDING("TOWN_NEEDS_POS", TownNeedsPos),
    CREATE_COMMAND_BINDING("CREATE_FURNITURE", CreateFurniture),
    CREATE_COMMAND_BINDING("CREATE_BIG_FOREST", CreateBigForest),
    CREATE_COMMAND_BINDING("CREATE_NEW_BIG_FOREST", CreateNewBigForest),
    CREATE_COMMAND_BINDING("CREATE_INFLUENCE_RING", CreateInfluenceRing),
    {{"CREATE_WEATHER_CLIMATE"},
     [](const ScriptCommandParameters& ctx) {
	     // The climate keeps the exact map position that the game reads from the text as its middle
	     if (ctx.size() >= 5 && ctx[2].GetMapPlace().has_value())
	     {
		     CreateWeatherClimateAt(ctx[0].GetNumber(), ctx[1].GetNumber(), *ctx[2].GetMapPlace(), ctx[3].GetFloat(),
		                            ctx[4].GetFloat());
		     return;
	     }
	     InvokeCallableFromContext(ctx, std::function(CreateWeatherClimate));
     },
     GetScriptCommandParameters(CreateWeatherClimate)},
    CREATE_COMMAND_BINDING("CREATE_WEATHER_CLIMATE_RAIN", CreateWeatherClimateRain),
    CREATE_COMMAND_BINDING("CREATE_WEATHER_CLIMATE_TEMP", CreateWeatherClimateTemp),
    CREATE_COMMAND_BINDING("CREATE_WEATHER_CLIMATE_WIND", CreateWeatherClimateWind),
    CREATE_COMMAND_BINDING("CREATE_WEATHER_STORM", CreateWeatherStorm),
    CREATE_COMMAND_BINDING("BRUSH_SIZE", BrushSize),
    CREATE_COMMAND_BINDING("CREATE_STREAM", CreateStream),
    CREATE_COMMAND_BINDING("CREATE_STREAM_POINT", CreateStreamPoint),
    CREATE_COMMAND_BINDING("CREATE_WATERFALL", CreateWaterfall),
    CREATE_COMMAND_BINDING("CREATE_ARENA", CreateArena),
    CREATE_COMMAND_BINDING("CREATE_FOOTPATH", CreateFootpath),
    {{"CREATE_FOOTPATH_NODE"},
     [](const ScriptCommandParameters& ctx) {
	     // The node takes the exact map position that the game reads from the text, with its height
	     if (ctx.size() >= 2 && ctx[1].GetMapPlace().has_value())
	     {
		     AddFootpathNode(ctx[0].GetNumber(), *ctx[1].GetMapPlace());
		     return;
	     }
	     InvokeCallableFromContext(ctx, std::function(CreateFootpathNode));
     },
     GetScriptCommandParameters(CreateFootpathNode)},
    CREATE_COMMAND_BINDING("LINK_FOOTPATH", LinkFootpath),
    CREATE_COMMAND_BINDING("CREATE_BONFIRE", CreateBonfire),
    CREATE_COMMAND_BINDING("CREATE_BASE", CreateBase),
    CREATE_COMMAND_BINDING("CREATE_NEW_FEATURE", CreateNewFeature),
    CREATE_COMMAND_BINDING("SET_INTERACT_DESIRE", SetInteractDesire),
    CREATE_COMMAND_BINDING("TOGGLE_COMPUTER_PLAYER", ToggleComputerPlayer),
    CREATE_COMMAND_BINDING("SET_COMPUTER_PLAYER_CREATURE_LIKE", SetComputerPlayerCreatureLike),
    CREATE_COMMAND_BINDING("MULTIPLAYER_DEBUG", MultiplayerDebug),
    CREATE_COMMAND_BINDING("CREATE_STREET_LANTERN", CreateStreetLantern),
    CREATE_COMMAND_BINDING("CREATE_STREET_LIGHT", CreateStreetLight),
    CREATE_COMMAND_BINDING("SET_LAND_NUMBER", SetLandNumber),
    CREATE_COMMAND_BINDING("CREATE_ONE_SHOT_SPELL", CreateOneShotSpell),
    CREATE_COMMAND_BINDING("CREATE_ONE_SHOT_SPELL_PU", CreateOneShotSpellPu),
    CREATE_COMMAND_BINDING("CREATE_FIRE_FLY", CreateFireFly),
    CREATE_COMMAND_BINDING("TOWN_DESIRE_BOOST", TownDesireBoost),
    CREATE_COMMAND_BINDING("CREATE_ANIMATED_STATIC", CreateAnimatedStatic),
    CREATE_COMMAND_BINDING("FIRE_FLY_SPELL_REWARD_PROB", FireFlySpellRewardProb),
    CREATE_COMMAND_BINDING("CREATE_NEW_TOWN_FIELD", CreateNewTownField),
    CREATE_COMMAND_BINDING("CREATE_SPELL_DISPENSER", CreateSpellDispenser),
    CREATE_COMMAND_BINDING("LOAD_COMPUTER_PLAYER_PERSONALLTY", LoadComputerPlayerPersonality),
    CREATE_COMMAND_BINDING("SET_COMPUTER_PLAYER_PERSONALLTY", SetComputerPlayerPersonality),
    CREATE_COMMAND_BINDING("SET_GLOBAL_LAND_BALANCE", SetGlobalLandBalance),
    CREATE_COMMAND_BINDING("SET_LAND_BALANCE", SetLandBalance),
    CREATE_COMMAND_BINDING("CREATE_DRINK_WAYPOINT", CreateDrinkWaypoint),
    CREATE_COMMAND_BINDING("SET_TOWN_INFLUENCE_MULTIPLIER", SetTownInfluenceMultiplier),
    CREATE_COMMAND_BINDING("SET_PLAYER_INFLUENCE_MULTIPLIER", SetPlayerInfluenceMultiplier),
    CREATE_COMMAND_BINDING("SET_TOWN_BALANCE_BELIEF_SCALE", SetTownBalanceBeliefScale),
    CREATE_COMMAND_BINDING("START_GAME_MESSAGE", StartGameMessage),
    CREATE_COMMAND_BINDING("ADD_GAME_MESSAGE_LINE", AddGameMessageLine),
    CREATE_COMMAND_BINDING("EDIT_LEVEL", EditLevel),
    CREATE_COMMAND_BINDING("SET_NIGHTTIME", SetNighttime),
    CREATE_COMMAND_BINDING("MAKE_LAST_OBJECT_ARTIFACT", MakeLastObjectArtifact),
    CREATE_COMMAND_BINDING("SET_LOST_TOWN_SCALE", SetLostTownScale),
}};

const std::array<const ScriptCommandSignature, 3> FeatureScriptCommands::k_CreatureIsleSignatures = {{
    CREATE_COMMAND_BINDING("CREATE_BASE_WITH_ANGLE", CreateBaseWithAngle),
    CREATE_COMMAND_BINDING("CREATE_CREATURE_ISLES_BUILDING", CreateCreatureIslesBuilding),
    CREATE_COMMAND_BINDING("SET_A_TOWNS_INFLUENCE_MULTIPLIER", SetATownInfluenceMultiplier),
}};

const ScriptCommandSignature* FeatureScriptCommands::Find(std::string_view name, edition::Edition edition)
{
	const auto named = [name](const ScriptCommandSignature& signature) { return signature.name.data() == name; };
	// NOLINTNEXTLINE(readability-qualified-auto): the result is an iterator in some standard libraries
	if (const auto found = std::ranges::find_if(k_Signatures, named); found != k_Signatures.end())
	{
		return &*found;
	}
	switch (edition)
	{
	case edition::Edition::Base:
		return nullptr;
	case edition::Edition::CreatureIsle:
	{
		// NOLINTNEXTLINE(readability-qualified-auto): the result is an iterator in some standard libraries
		const auto found = std::ranges::find_if(k_CreatureIsleSignatures, named);
		return found != k_CreatureIsleSignatures.end() ? &*found : nullptr;
	}
	}
	return nullptr;
}

/// A script's turn in thousandths of a radian, as the game reads it
inline float GetYAngle(int rotation)
{
	return static_cast<float>(rotation) * 0.001f;
}

inline glm::vec3 GetSize(int size)
{
	return glm::vec3(size, size, size) * 0.001f;
}

void FeatureScriptCommands::SetATownInfluenceMultiplier(int32_t townId, float multiplier)
{
	// In Creature Isle, the town with the number gets its own multiplier of its base influence. Nothing occurs when no
	// town has the number.
	const auto town = TownWithId(townId);
	if (town == entt::null)
	{
		return;
	}
	Locator::entitiesRegistry::value().AssignOrReplace<TownInfluenceMultiplier>(town, multiplier);
}

void FeatureScriptCommands::CreateMist(glm::vec3 position, float altitude, int32_t colour, float size, float edgeShrink)
{
	LastObject() = MistArchetype::Create(position, altitude, static_cast<uint32_t>(colour), size, edgeShrink);
}

void FeatureScriptCommands::CreatePath(int32_t param1, int32_t param2, int32_t param3, int32_t param4)
{
	SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {}({}, {}, {}, {}) not implemented.", __FILE__,
	                    __LINE__, __func__, param1, param2, param3, param4);
}

void FeatureScriptCommands::CreateTown(int32_t townId, glm::vec3 position, const std::string& playerOwner,
                                       [[maybe_unused]] int32_t, const std::string& tribeType)
{
	SPDLOG_LOGGER_DEBUG(spdlog::get("scripting"), R"(LHScriptX: Creating town {} for "{}" with tribe type "{}".)", townId,
	                    playerOwner, tribeType);

	Tribe tribe;
	try
	{
		tribe = k_TribeLookup.at(tribeType);
	}
	catch (...)
	{
		std::throw_with_nested(std::runtime_error("Could not recognize village tribe"));
	}

	LastObject() = TownArchetype::Create(townId, position, GetPlayerName(playerOwner), tribe);
}

void FeatureScriptCommands::SetTownBelief(int32_t townId, const std::string& playerOwner, float belief)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& registryContext = registry.Context();

	// A town the land never made has no belief to set
	const auto found = registryContext.towns.find(townId);
	if (found == registryContext.towns.end())
	{
		return;
	}
	const auto town = found->second;
	auto& impression =
	    registry.AnyOf<TownImpression>(town) ? registry.Get<TownImpression>(town) : registry.Assign<TownImpression>(town);
	magic::town_belief::SetInPlayer(impression.belief, GetPlayerName(playerOwner), belief);
}

void FeatureScriptCommands::SetTownBeliefCap(int32_t townId, const std::string& playerOwner, float belief)
{
	auto& registry = Locator::entitiesRegistry::value();
	// A town the land never made has no cap to set
	const auto& towns = registry.Context().towns;
	const auto found = towns.find(townId);
	if (found == towns.end())
	{
		return;
	}
	const auto town = found->second;
	auto& impression =
	    registry.AnyOf<TownImpression>(town) ? registry.Get<TownImpression>(town) : registry.Assign<TownImpression>(town);
	const auto playerName = GetPlayerName(playerOwner);
	const auto player = static_cast<size_t>(playerName);
	if (player >= impression.belief.cap.size())
	{
		return;
	}
	// In a network game, the map for three gods gives a higher cap in its town with the number 3
	const bool networkGame = Locator::landSystem::has_value() && Locator::landSystem::value().RunsNetworkMapScript();
	const auto landName =
	    Locator::landSystem::has_value() ? Locator::landSystem::value().GetLandPath().stem().string() : std::string {};
	impression.belief.cap.at(player) =
	    magic::town_belief::CapFromLandScript(belief, networkGame, landName, static_cast<uint32_t>(townId), playerName);
}

void FeatureScriptCommands::SetTownUninhabitable(int32_t townId)
{
	// Nobody comes to live in the town: a ruin or an empty village
	auto& registry = Locator::entitiesRegistry::value();
	const auto& towns = registry.Context().towns;
	if (const auto town = towns.find(townId); town != towns.end())
	{
		registry.Get<Town>(town->second).uninhabitable = true;
	}
}

void FeatureScriptCommands::SetTownCongregationPos(int32_t townId, glm::vec3 position)
{
	// The town with the number gets its gathering place at the map position of the text
	const auto town = TownWithId(townId);
	if (town == entt::null)
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	registry.Get<Town>(town).congregationPos =
	    ecs::town_area::GatheringPlaceFromScript(map_coords::ScriptPlace(position.x, position.z));
}

void FeatureScriptCommands::CreateAbode(int32_t townId, glm::vec3 position, const std::string& abodeInfo, int32_t rotation,
                                        int32_t size, int32_t foodAmount, int32_t woodAmount)
{
	// Does not use 3d angle to game angle
	const auto type = GAbodeInfo::Find(abodeInfo);
	if (type == AbodeInfo::None)
	{
		return; // the game has no check (see GAbodeInfo::Find)
	}
	LastObject() = AbodeArchetype::Create(townId, position, type, rotation * 0.001f, size * 0.001f,
	                                      static_cast<uint32_t>(foodAmount), static_cast<uint32_t>(woodAmount));
}

void FeatureScriptCommands::CreatePlannedAbode(int32_t townId, glm::vec3 position, const std::string& abodeInfo,
                                               int32_t rotation, int32_t size, int32_t /*foodAmount*/, int32_t /*woodAmount*/)
{
	// A building the town is to build later: nothing of it stands yet, and it holds no food or wood
	const auto type = GAbodeInfo::Find(abodeInfo);
	if (type == AbodeInfo::None)
	{
		return;
	}
	LastObject() = AbodeArchetype::CreatePlan(townId, position, type, rotation * 0.001f, size * 0.001f);
}

void FeatureScriptCommands::CreateTownCentre(int32_t townId, glm::vec3 position, const std::string& abodeInfo, int32_t rotation,
                                             int32_t size, int32_t worshipPercentage)
{
	const auto type = GAbodeInfo::Find(abodeInfo);
	if (type == AbodeInfo::None)
	{
		return; // the game has no check (see GAbodeInfo::Find)
	}
	// The centre goes to the town with the number, or else to the nearest town. It goes up only where it fits in that
	// town, as a new house does. Where it does not fit, the script makes nothing and keeps the last thing made.
	auto town = TownWithId(townId);
	if (town == entt::null)
	{
		town = NearestTownAnywhere(position);
	}
	if (town == entt::null)
	{
		return;
	}
	if (!ecs::town_planning::FitsInTown(town, type, position, rotation * 0.001f, size * 0.001f))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "LHScriptX: CREATE_TOWN_CENTRE: no room for the centre at {}",
		                   glm::to_string(position));
		return;
	}
	const auto townNumber = Locator::entitiesRegistry::value().Get<const Town>(town).id;
	const auto centre = AbodeArchetype::Create(townNumber, position, type, rotation * 0.001f, size * 0.001f,
	                                           static_cast<uint32_t>(0), static_cast<uint32_t>(0));
	LastObject() = centre;
	if (centre == entt::null || !Locator::villageTotemSystem::has_value())
	{
		return;
	}
	// The script then sets the town's worship share, in thousandths. A town with no worship site keeps a share of 0.
	Locator::villageTotemSystem::value().SetTownShare(town, ecs::village_totem::ShareFromScript(worshipPercentage));
}

void FeatureScriptCommands::CreateTownSpell(int32_t townId, const std::string& spellName)
{
	// The old form names a seed: the town holds the seed's plain miracle, which its centre shows
	auto& registry = Locator::entitiesRegistry::value();
	const auto& towns = registry.Context().towns;
	const auto town = towns.find(static_cast<uint32_t>(townId));
	if (town == towns.end() || !Locator::infoConstants::has_value() || !Locator::spellIconSystem::has_value())
	{
		return;
	}
	const auto& info = Locator::infoConstants::value();
	const auto seed = magic::FindSpellSeedByName(info, spellName);
	if (!seed.has_value())
	{
		return;
	}
	Locator::spellIconSystem::value().TownHolds(town->second, magic::GetSpellSeedInfo(info, *seed).magicTypes[0]);
}

void FeatureScriptCommands::CreateNewTownSpell(int32_t townId, const std::string& spellName)
{
	// The town holds the named miracle, and the plain miracle of its seed too when the name is a power-up of it
	auto& registry = Locator::entitiesRegistry::value();
	const auto& towns = registry.Context().towns;
	const auto town = towns.find(static_cast<uint32_t>(townId));
	if (town == towns.end() || !Locator::infoConstants::has_value() || !Locator::spellIconSystem::has_value())
	{
		return;
	}
	const auto& info = Locator::infoConstants::value();
	const auto type = magic::FindMagicTypeByName(info, spellName);
	if (!type.has_value() || *type == MagicType::None)
	{
		return;
	}
	const auto seed = magic::FindFirstSpellSeedForMagicType(info, *type);
	if (!seed.has_value())
	{
		return;
	}
	auto& icons = Locator::spellIconSystem::value();
	icons.TownHolds(town->second, *type);
	icons.TownHolds(town->second,
	                magic::GetMagicTypeFromPowerUpLevel(magic::GetSpellSeedInfo(info, *seed), magic::k_BasePowerUpLevel));
}

void FeatureScriptCommands::CreateTownCentreSpellIcon(int32_t param1, const std::string& param2)
{
	SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {}({}, {}) not implemented.", __FILE__, __LINE__,
	                    __func__, param1, param2);
}

void FeatureScriptCommands::CreateSpellIcon(glm::vec3 position, const std::string& param2, int32_t param3, int32_t param4,
                                            int32_t param5)
{
	SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {}({}, {}, {}, {}, {}) not implemented.",
	                    __FILE__, __LINE__, __func__, glm::to_string(position), param2, param3, param4, param5);
}

void FeatureScriptCommands::CreatePlannedSpellIcon(int32_t param1, glm::vec3 position, const std::string& param3,
                                                   int32_t param4, int32_t param5, int32_t param6)
{
	SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {}({}, {}, {}, {}, {}, {}) not implemented.",
	                    __FILE__, __LINE__, __func__, param1, glm::to_string(position), param3, param4, param5, param6);
}

void FeatureScriptCommands::CreateVillager(glm::vec3 param1, glm::vec3 param2, const std::string& param3)
{
	SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {}({}, {}, {}) not implemented.", __FILE__,
	                    __LINE__, __func__, glm::to_string(param1), glm::to_string(param2), param3);
	// The game makes a villager here that openblack does not make, so the script has no last object
	LastObject() = entt::null;
}

void FeatureScriptCommands::CreateTownVillager(int32_t townId, glm::vec3 position, const std::string& villagerType, int32_t age)
{
	const auto [tribe, number] = GetVillagerTribeAndNumber(villagerType);
	CreateSpecialTownVillager(townId, position, static_cast<int32_t>(GVillagerInfo::Find(tribe, number)), age);
}

void FeatureScriptCommands::CreateSpecialTownVillager(int32_t townId, glm::vec3 position, int32_t row, int32_t age)
{
	// A villager by its row of the villagers' table, at an age, joining the town with the number, or the nearest town
	// however far when there is none with it
	if (row < 0 || std::cmp_greater_equal(row, Locator::infoConstants::value().villager.size()))
	{
		return;
	}
	const auto villager = VillagerArchetype::Create(position, position, static_cast<VillagerInfo>(row),
	                                                static_cast<uint32_t>(age), VillagerArchetype::Joins::Nobody);
	LastObject() = villager;
	auto town = TownWithId(townId);
	if (town == entt::null)
	{
		town = NearestTownAnywhere(position);
	}
	if (town != entt::null && Locator::townSystem::has_value())
	{
		Locator::townSystem::value().AddVillagerToTown(town, villager);
	}
}

void FeatureScriptCommands::CreateVillagerPos(glm::vec3 abodePosition, glm::vec3 position, const std::string& tribeAndNumber,
                                              int32_t age)
{
	CreateVillagerAtHome(map_coords::FromMetres({abodePosition.x, abodePosition.z}), position, tribeAndNumber, age);
}

void FeatureScriptCommands::CreateVillagerAtHome(const map_coords::MapCoords& homePlace, glm::vec3 position,
                                                 const std::string& tribeAndNumber, int32_t age)
{
	// The villager comes into the world with no town. Then it moves into the building with its door in the cell of the
	// home place, or into the town of that building. A town that gets its first person this way can get its worship site.
	auto [tribe, number] = GetVillagerTribeAndNumber(tribeAndNumber);
	const auto villager = VillagerArchetype::Create(position, position, GVillagerInfo::Find(tribe, number),
	                                                static_cast<uint32_t>(age), VillagerArchetype::Joins::Nobody);
	LastObject() = villager;
	if (!Locator::townSystem::has_value())
	{
		return;
	}
	std::ignore = Locator::townSystem::value().SettleScriptVillager(map_coords::Cell(homePlace), villager);
}

void FeatureScriptCommands::CreateCitadel(glm::vec3 position, int32_t, const std::string& playerOwner, int32_t rotation,
                                          int32_t /*size*/)
{
	// The temple goes up only where the model of its heart fits, not turned and at its full size. Where it does not fit,
	// the script makes nothing. The temple always has its full size: the game does not use the size of the line.
	if (!ecs::town_planning::FitsAsFixed(position, Locator::infoConstants::value().citadelHeart.meshType, 0.0f, 1.0f))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "LHScriptX: CREATE_CITADEL: no room for the temple at {}",
		                   glm::to_string(position));
		return;
	}
	LastObject() = CitadelArchetype::Create(position, GetPlayerName(playerOwner), GetYAngle(rotation), glm::vec3(1.0f));
}

void FeatureScriptCommands::CreatePlannedCitadel(int32_t townId, glm::vec3 position, int32_t, const std::string& playerOwner,
                                                 int32_t rotation, int32_t size)
{
	// A temple is planned only for the town with the number. With no such town, the script makes nothing.
	if (TownWithId(townId) == entt::null)
	{
		return;
	}
	LastObject() =
	    CitadelArchetype::CreatePlan(townId, position, GetPlayerName(playerOwner), GetYAngle(rotation), GetSize(size));
}

void FeatureScriptCommands::CreateCreaturePen([[maybe_unused]] glm::vec3 position, int32_t, int32_t, int32_t, int32_t, int32_t)
{
	// The game makes a thing here that openblack does not have, so the script has no last object
	LastObject() = entt::null;
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateWorshipSite(glm::vec3 /*position*/, int32_t /*siteType*/, const std::string& playerOwner,
                                              const std::string& tribeType, int32_t /*rotation*/, int32_t /*size*/)
{
	// The site goes in its tribe's place round the player's temple, whatever spot, kind, facing and size the line gives
	const auto tribe = k_TribeLookup.find(tribeType);
	if (tribe == k_TribeLookup.end())
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: CREATE_WORSHIP_SITE: unknown tribe {}", tribeType);
		return;
	}
	if (Locator::worshipSiteSystem::has_value())
	{
		LastObject() = Locator::worshipSiteSystem::value().MakeBuiltSite(GetPlayerName(playerOwner), tribe->second);
	}
}

void FeatureScriptCommands::CreatePlannedWorshipSite(glm::vec3 /*position*/, int32_t, const std::string&, const std::string&,
                                                     int32_t, int32_t)
{
	// The game reads the line and does nothing with it: a worship site to come is only ever asked for by a town of its
	// tribe once the temple stands
}

void FeatureScriptCommands::CreateAnimal(glm::vec3 position, int32_t type, int32_t flockId, int32_t townId)
{
	// As a new animal at no age, which takes a random one
	CreateNewAnimal(position, type, flockId, townId, 0);
}

void FeatureScriptCommands::CreateNewAnimal(glm::vec3 position, int32_t type, int32_t flockId, int32_t townId, int32_t age)
{
	if (!Locator::animalSystem::has_value() || type < 0 || type >= static_cast<int32_t>(AnimalInfo::_COUNT))
	{
		return;
	}
	// The type is the row of the animals' table; the animal joins the latest flock made with the number, or is a flock
	// of its own when there is none. A grazer belongs to the town with the number, if any; a bird or a hunter never
	// belongs to one.
	auto& animals = Locator::animalSystem::value();
	const auto kind = static_cast<AnimalInfo>(type);
	const auto xz = glm::vec2(position.x, position.z);
	const auto flock = animals.FindScriptFlock(flockId);
	const auto years = static_cast<uint32_t>(std::max(age, 0));
	if (animals::grazers::IsGrazer(kind))
	{
		LastObject() = animals.CreateGrazer(kind, xz, years, flock, TownWithId(townId));
		return;
	}
	if (animals::hunters::IsWildHunter(kind))
	{
		if (const auto hunter = animals.CreateHunter(kind, xz, years, flock); hunter != entt::null)
		{
			LastObject() = hunter;
		}
		return;
	}
	const auto bird = animals.CreateBird(kind, xz, years, flock);
	if (bird != entt::null)
	{
		LastObject() = bird;
	}
	else
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("scripting"), "LHScriptX: animal kind {} isn't made yet", type);
	}
}

void FeatureScriptCommands::CreateForest(int32_t forestId, glm::vec3 position)
{
	if (Locator::forestSystem::has_value())
	{
		auto& forests = Locator::forestSystem::value();
		const auto id = forests.MakeLandForest(static_cast<uint32_t>(forestId), position, entt::null, false);
		LastObject() = forests.LandForestOf(id).value_or(entt::null);
	}
}

void FeatureScriptCommands::CreateTree(int32_t forestId, glm::vec3 position, TreeInfo treeType, int32_t rotation, int32_t scale)
{
	CreateNewTree(forestId, position, treeType, 1, rotation * 0.001f, scale * 0.001f, scale * 0.001f);
}

void FeatureScriptCommands::CreateDeadTree(glm::vec3 position, [[maybe_unused]] const std::string& player, TreeInfo treeType,
                                           float life, float xAngle, float yAngle, float zAngle)
{
	// The fourth number is the life of the dead tree. The game always makes it at the size of its model. It turns the tree
	// about y, then leans it about x and z.
	const auto deadTree = DeadTreeArchetype::Create(position, treeType, xAngle, yAngle, zAngle, 1.0f);
	ecs::world_objects::SetLife(deadTree, life);
	LastObject() = deadTree;
}

void FeatureScriptCommands::CreateNewTree(int32_t forestId, glm::vec3 position, TreeInfo treeType, int32_t isNonScenic,
                                          float rotation, float currentSize, float maxSize)
{
	// A tree joins the first of the land's forests with its forest's number, or none when there is none
	uint32_t forest = 0;
	if (forestId != 0 && Locator::forestSystem::has_value() &&
	    Locator::forestSystem::value().LandForestOf(static_cast<uint32_t>(forestId)).has_value())
	{
		forest = static_cast<uint32_t>(forestId);
	}
	LastObject() =
	    TreeArchetype::Create(forest, position, treeType, static_cast<bool>(isNonScenic), rotation, maxSize, currentSize);
}

void FeatureScriptCommands::CreateField(glm::vec3 position, FieldTypeInfo type)
{
	// A field with no town
	LastObject() = FieldArchetype::Create(-1, position, type, 0.0f);
}

void FeatureScriptCommands::CreateTownField(int32_t townId, glm::vec3 position, FieldTypeInfo type)
{
	CreateNewTownField(townId, position, type, 0.0f);
}

void FeatureScriptCommands::CreateFishFarm(glm::vec3 position, [[maybe_unused]] int32_t type)
{
	// The fish farms' table has a single row
	LastObject() = FishFarmArchetype::Create(position);
}

void FeatureScriptCommands::CreateTownFishFarm(int32_t townId, glm::vec3 position, [[maybe_unused]] int32_t type)
{
	// Only for a town there is, though the farm then joins whichever town is nearest
	const auto& towns = Locator::entitiesRegistry::value().Context().towns;
	if (townId < 0 || !towns.contains(static_cast<uint32_t>(townId)))
	{
		return;
	}
	LastObject() = FishFarmArchetype::Create(position);
}

void FeatureScriptCommands::CreateFeature(glm::vec3 position, FeatureInfo type, int32_t rotation, int32_t scale, int32_t)
{
	LastObject() = FeatureArchetype::Create(position, type, rotation * 0.001f, scale * 0.001f);
}

void FeatureScriptCommands::CreateFlowers(glm::vec3 position, FlowersInfo type, float rotation, float scale)
{
	LastObject() = FlowersArchetype::Create(position, type, rotation, scale);
}

void FeatureScriptCommands::CreateWallSection([[maybe_unused]] glm::vec3 position, int32_t, int32_t, int32_t, int32_t)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreatePlannedWallSection([[maybe_unused]] glm::vec3 position, int32_t, int32_t, int32_t, int32_t)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreatePitch([[maybe_unused]] glm::vec3 position, int32_t, int32_t, int32_t, int32_t, int32_t)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreatePot(glm::vec3 position, PotInfo type, int32_t /*resource*/, int32_t amount)
{
	// A pot that would hold nothing is never made
	if (amount <= 0)
	{
		return;
	}
	const auto pot = PotArchetype::Create(position, 0.0f, type, amount);
	LastObject() = pot;
	// A pile that the land's script makes calls those about to come for it, as a pile of nobody's
	if (pot == entt::null || !Locator::infoConstants::has_value() || !Locator::reactionSystem::has_value())
	{
		return;
	}
	const auto& info = Locator::infoConstants::value().pot.at(static_cast<size_t>(type));
	if (magic::piles::ReactsWhenMade(info.potType, info.associatedReaction, true))
	{
		auto& data = Locator::entitiesRegistry::value().Get<ecs::components::Pot>(pot);
		ecs::pot_call::Make(
		    pot, data, Locator::reactionSystem::value(),
		    {.initiator = pot, .type = info.associatedReaction, .player = PlayerNames::NEUTRAL, .position = position});
	}
}

void FeatureScriptCommands::CreateTownTemporaryPots(int32_t townId, int32_t food, int32_t wood)
{
	const auto town = TownWithId(townId);
	if (town == entt::null || !Locator::townSystem::has_value() || !Locator::resourceStoreSystem::has_value())
	{
		return;
	}
	// The command finds or makes the two piles first. Then it fills them with the amounts of the line.
	const auto gifts = ecs::temporary_store::LandScriptGifts(food, wood);
	std::array<entt::entity, ecs::temporary_store::k_Kinds> piles {};
	std::ranges::transform(gifts, piles.begin(), [town](const auto& gift) {
		const auto store = Locator::townSystem::value().TemporaryStorePile(town, {}, gift.type);
		return store.has_value() ? store->pile : entt::null;
	});
	for (size_t i = 0; i < gifts.size(); ++i)
	{
		if (piles.at(i) != entt::null)
		{
			std::ignore = Locator::resourceStoreSystem::value().AddResource(piles.at(i), gifts.at(i).type, gifts.at(i).amount,
			                                                                std::nullopt);
		}
	}
}

void FeatureScriptCommands::CreateMobileObject(glm::vec3 position, MobileObjectInfo type, int32_t rotation, int32_t scale)
{
	// The row of the football's record makes a loose object of that record, not a football
	const auto kind = ecs::mobile_object_record::FromRow(Locator::infoConstants::value(), static_cast<int32_t>(type))
	                      .value_or(ecs::components::MobileObject {.type = type});
	LastObject() = MobileObjectArchetype::Create(position, kind, rotation * 0.001f, scale * 0.001f);
}

void FeatureScriptCommands::CreateMobileStatic(glm::vec3 position, MobileStaticInfo type, float yRotation, float scale)
{
	CreateMobileUStatic(position, type, 0.0f, 0.0f, yRotation, 0.0f, scale);
}

void FeatureScriptCommands::CreateMobileUStatic(glm::vec3 position, MobileStaticInfo type, float verticalOffset,
                                                float xRotation, float yRotation, float zRotation, float scale)
{
	// Its height above the land is the line's own: a script read about a raised place (the crossing file, about the
	// vortex) doesn't raise it
	glm::vec3 onLand = position;
	if (Locator::terrainSystem::has_value())
	{
		onLand.y = Locator::terrainSystem::value().GetHeightAt({position.x, position.z});
	}
	LastObject() = MobileStaticArchetype::Create(onLand, type, verticalOffset, xRotation, yRotation, zRotation, scale);
}

void FeatureScriptCommands::CreateScaffold(int32_t townId, glm::vec3 position, [[maybe_unused]] int32_t type, int32_t rotation,
                                           int32_t size)
{
	// The scaffolds have one row in the info table. A scaffold that a script makes has no workshop.
	if (!Locator::workshopSystem::has_value())
	{
		return;
	}
	glm::vec3 onLand = position;
	if (Locator::terrainSystem::has_value())
	{
		onLand.y = Locator::terrainSystem::value().GetHeightAt({position.x, position.z});
	}
	LastObject() = Locator::workshopSystem::value().CreateScaffold(
	    onLand, TownWithId(townId), entt::null, static_cast<float>(rotation) * 0.001f, static_cast<float>(size) * 0.001f);
}

void FeatureScriptCommands::CountryChange([[maybe_unused]] glm::vec3 position, [[maybe_unused]] int32_t country)
{
	// The game reads this command and does not change the land. Only the editor's brush takes the country.
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	if (Locator::editorSystem::has_value())
	{
		editor::land_brush::TakeCountryChange(Locator::editorSystem::value().GetLandBrush(), country);
	}
#endif
}

void FeatureScriptCommands::HeightChange([[maybe_unused]] glm::vec3 position, [[maybe_unused]] int32_t change)
{
	// The game reads this command and does not change the land. Only the editor's brush takes the change.
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	if (Locator::editorSystem::has_value())
	{
		editor::land_brush::TakeHeightChange(Locator::editorSystem::value().GetLandBrush(), change);
	}
#endif
}

void FeatureScriptCommands::CreateCreature(glm::vec3 position, int32_t row, int32_t playerNumber)
{
	// The script makes a creature of the row for the player of the number. The last thing that the script made is the
	// new creature, or none when the script made none.
	const auto creature = ecs::creature_from_file::MakePlain(row, playerNumber, glm::vec2(position.x, position.z));
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.lastObject = creature.value_or(entt::null);
}

void FeatureScriptCommands::CreateCreatureFromFile(const std::string& playerName, CreatureType creatureType,
                                                   const std::string& creatureMind, glm::vec3 position)
{
	// Every god slot has a player from the start of the game, so the creature belongs to the god that the script names.
	// This is also true in a network game, where the humans join after the land loads. A name that is no slot's gives
	// the neutral player.
	const auto player = GetPlayerName(playerName);
	if (player != PlayerNames::NEUTRAL && Locator::playerSystem::has_value())
	{
		Locator::playerSystem::value().EnsurePlayer(player);
	}
	ecs::creature_from_file::Make({.owner = player,
	                               .speciesRow = static_cast<uint32_t>(creatureType),
	                               .fileName = creatureMind,
	                               .place = glm::vec2(position.x, position.z)});
}

void FeatureScriptCommands::CreateFlock(int32_t id, glm::vec3 position, glm::vec3 home, int32_t reach, int32_t flockDistance,
                                        int32_t townId)
{
	// A flock of the land's, numbered for its animals to join, made where the script says with its home where it says,
	// belonging to the town with the number, if any. Every land of the game's is of a version that gives the flock
	// distance and then the town. A flock a bird joins loses its town.
	if (Locator::animalSystem::has_value())
	{
		auto& animals = Locator::animalSystem::value();
		const auto flock = animals.CreateScriptFlock(id, glm::vec2(position.x, position.z), glm::vec2(home.x, home.z),
		                                             static_cast<float>(reach), static_cast<float>(flockDistance));
		animals.SetFlockTown(flock, TownWithId(townId));
		LastObject() = flock;
	}
}

void FeatureScriptCommands::LoadLandscape(const std::string& path)
{
	Locator::landSystem::value().LoadLandscape(path);
}

void FeatureScriptCommands::Version([[maybe_unused]] float version)
{
	SPDLOG_LOGGER_DEBUG(spdlog::get("scripting"), "LHScriptX: Land version set to: {}", version);
}

void FeatureScriptCommands::CreateArea([[maybe_unused]] glm::vec3 position, float)
{
	// The game clears the last object of the script after it makes an area
	LastObject() = entt::null;
}

void FeatureScriptCommands::StartCameraPos(glm::vec3 focus)
{
	// The line only keeps the place, so it can come before the line that loads the landscape. The camera goes there when
	// the whole script has run. A game that starts at the origin of the map starts at the player's temple.
	Locator::landSystem::value().SetStartCameraPlace(
	    {focus.x, focus.z}, map_coords::MapCoords {.x = zoom_to::MapCoordOf(focus.x), .z = zoom_to::MapCoordOf(focus.z)});
}

void FeatureScriptCommands::FlyByFile(const std::string& path)
{
	// The game keeps only the name, for a map save. Nothing reads the file.
	Locator::landSystem::value().SetFlyByFile(path);
}

void FeatureScriptCommands::TownNeedsPos([[maybe_unused]] int32_t townId, [[maybe_unused]] glm::vec3 position)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateFurniture([[maybe_unused]] glm::vec3 position, int32_t, float)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateBigForest(glm::vec3 position, BigForestInfo type, float rotation, float scale)
{
	CreateNewBigForest(position, type, 0, rotation, scale);
}

void FeatureScriptCommands::CreateNewBigForest(glm::vec3 position, BigForestInfo type, int32_t unknown, float rotation,
                                               float scale)
{
	LastObject() = BigForestArchetype::Create(position, type, unknown, rotation, scale);
}

void FeatureScriptCommands::CreateInfluenceRing(glm::vec3 position, int32_t player, float radius, int32_t anti)
{
	// A ring of influence that stays at the place, for the player of the number, as a script makes one. A last value
	// other than 0 makes it an anti-influence: the player then has no influence at all within it.
	if (player < 0 || static_cast<size_t>(player) >= ecs::game_players::Count())
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto ring = registry.Create();
	registry.Assign<Transform>(ring, position, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<InfluenceSource>(ring, static_cast<PlayerNames>(player), radius, anti != 0, entt::null);
	LastObject() = ring;
}

void FeatureScriptCommands::CreateWeatherClimate(int32_t index, int32_t type, glm::vec3 position, float radius1, float radius2)
{
	CreateWeatherClimateAt(index, type, map_coords::ScriptPlace(position.x, position.z), radius1, radius2);
}

void FeatureScriptCommands::CreateWeatherClimateAt(int32_t index, int32_t type, const map_coords::MapCoords& centre,
                                                   float radius1, float radius2)
{
	Locator::weatherSystem::value().CreateClimate(index, static_cast<uint32_t>(type), centre, radius1, radius2);
	// The game clears the last object of the script after it makes a climate
	LastObject() = entt::null;
}

void FeatureScriptCommands::CreateWeatherClimateRain(int32_t index, float desire, int32_t dryDays, int32_t rainingDays,
                                                     int32_t raining)
{
	Locator::weatherSystem::value().SetClimateRain(index, desire, dryDays, rainingDays, raining);
}

void FeatureScriptCommands::CreateWeatherClimateTemp(int32_t index, float temperature, float targetTemperature)
{
	Locator::weatherSystem::value().SetClimateTemperature(index, temperature, targetTemperature);
}

void FeatureScriptCommands::CreateWeatherClimateWind(int32_t index, float windX, float windZ, float angle)
{
	Locator::weatherSystem::value().SetClimateWind(index, windX, windZ, angle);
}

void FeatureScriptCommands::CreateWeatherStorm(int32_t climateIndex, glm::vec3 position, float age, int32_t cloudCount,
                                               const std::string& shape, const std::string& clouds, const std::string& weather,
                                               float speed, glm::vec3 destination)
{
	// A storm placed in a climate, on the ground at its place and part way through its life, heading for its destination
	auto storm = ecs::script_weather::ParseLandStorm(shape, clouds, weather);
	storm.position = position;
	storm.destination = destination;
	storm.age = age;
	storm.speed = speed;
	storm.cloudCount = cloudCount;
	Locator::weatherSystem::value().AddLandStorm(climateIndex, storm);
	// The game clears the last object of the script after it makes a storm
	LastObject() = entt::null;
}

void FeatureScriptCommands::BrushSize([[maybe_unused]] float inner, [[maybe_unused]] float outer)
{
	// The game reads this command and does nothing with it. Only the editor's brush takes the sizes.
#if defined(OPENBLACK_DEVELOPER_TOOLS)
	if (Locator::editorSystem::has_value())
	{
		editor::land_brush::TakeBrushSize(Locator::editorSystem::value().GetLandBrush(), inner, outer);
	}
#endif
}

void FeatureScriptCommands::CreateStream(int32_t streamId)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& registryContext = registry.Context();
	const auto entity = registry.Create();

	registry.Assign<Stream>(entity, streamId);
	registryContext.streams.insert({streamId, entity});
}

void FeatureScriptCommands::CreateStreamPoint(int32_t streamId, glm::vec3 position)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& registryContext = registry.Context();

	Stream& stream = registry.Get<Stream>(registryContext.streams.at(streamId));
	stream.points.push_back(position);
	if (stream.points.size() >= 2)
	{
		StreamSegmentArchetype::Create(stream.points[stream.points.size() - 2], stream.points.back());
	}
}

void FeatureScriptCommands::CreateWaterfall([[maybe_unused]] glm::vec3 position)
{
	// The game makes a thing here that openblack does not have, so the script has no last object
	LastObject() = entt::null;
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateArena(glm::vec3 position, float radius)
{
	// The land's own arenas stay for good
	LastObject() = ArenaArchetype::Create({map_coords::ToFixed(position.x), map_coords::ToFixed(position.z)}, radius, false);
}

void FeatureScriptCommands::CreateFootpath(int32_t)
{
	// The command does not use the number on the line. The new footpath becomes the script's number 0. The number
	// of each older footpath increases by one. The things that the script made before do not send the path round them.
	if (Locator::footpathSystem::has_value())
	{
		Locator::footpathSystem::value().CatchUpWithMap();
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	registry.Assign<Footpath>(entity);
	auto& footpaths = registry.Context().scriptFootpaths;
	footpaths.insert(footpaths.begin(), entity);
}

void FeatureScriptCommands::CreateFootpathNode(int footpathId, glm::vec3 position)
{
	AddFootpathNode(footpathId,
	                map_coords::MapCoords {.x = map_coords::ToFixed(position.x), .z = map_coords::ToFixed(position.z)});
}

void FeatureScriptCommands::AddFootpathNode(int footpathId, const map_coords::MapCoords& place)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& footpaths = registry.Context().scriptFootpaths;
	const auto index = ecs::footpath_rules::ScriptFootpathIndex(footpaths.size(), footpathId);
	if (!index)
	{
		return;
	}
	// The node goes at the given place, raised by the place's height above the land, as the land's footpath file puts its
	// nodes. Each new node becomes the first node of the path, so the last node line of the script gives the first node.
	const auto ground = map_coords::ToMetres(place);
	const glm::vec3 position {ground.x, Locator::terrainSystem::value().GetHeightAt(ground) + place.altitude, ground.y};
	auto& nodes = registry.Get<Footpath>(footpaths[*index]).nodes;
	nodes.insert(nodes.begin(), {.position = position, .place = {place.x, place.z}, .altitude = place.altitude});
}

void FeatureScriptCommands::LinkFootpath(int32_t footpathId)
{
	// The footpath goes to the last object of the script, if that thing can keep footpaths. The newest link comes first,
	// and a footpath linked twice is kept twice.
	auto& registry = Locator::entitiesRegistry::value();
	const auto& context = registry.Context();
	const auto thing = LastObject();
	const auto index = ecs::footpath_rules::ScriptFootpathIndex(context.scriptFootpaths.size(), footpathId);
	if (thing == entt::null || !registry.Valid(thing) || !KeepsFootpaths(registry, thing) || !index)
	{
		return;
	}
	const auto footpath = static_cast<Footpath::Id>(context.scriptFootpaths[*index]);
	if (auto* link = registry.TryGet<FootpathLink>(thing))
	{
		link->footpaths.insert(link->footpaths.begin(), footpath);
		return;
	}
	const auto& transform = registry.Get<const Transform>(thing);
	registry.Assign<FootpathLink>(thing, transform.position, std::vector<Footpath::Id> {footpath});
}

void FeatureScriptCommands::CreateBonfire(glm::vec3 position, [[maybe_unused]] float unused, float yRotation, float scale)
{
	// The game takes the bonfire's turn from the third number and does not use the second
	CreateMobileStatic(position, MobileStaticInfo::Bonfire, yRotation, scale);
}

void FeatureScriptCommands::CreateBase([[maybe_unused]] glm::vec3 position, int32_t)
{
	// The game makes a thing here that openblack does not have, so the script has no last object
	LastObject() = entt::null;
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateNewFeature(glm::vec3 position, const std::string& type, int32_t rotation, int32_t scale,
                                             [[maybe_unused]] int32_t param5)
{
	const auto info = GFeatureInfo::Find(type);
	if (info == FeatureInfo::None)
	{
		return; // the game has no check (see GFeatureInfo::Find)
	}
	LastObject() = FeatureArchetype::Create(position, info, rotation * 0.001f, scale * 0.001f);
}

void FeatureScriptCommands::SetInteractDesire(float desire)
{
	// The value goes to the interest of each villager in the food and the wood that it sees
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.interactDesire = desire;
}

void FeatureScriptCommands::ToggleComputerPlayer(const std::string& affiliation, int32_t toggle)
{
	// Any value but 0 switches the computer mind of the player on, and 0 switches it off. The map script of a network
	// game does not do this, so that a human's god gets no computer mind.
	const bool networkMapScript = Locator::landSystem::has_value() && Locator::landSystem::value().RunsNetworkMapScript();
	if (Locator::computerPlayerSystem::has_value() && computer_player::LandScriptSwitchesMind(networkMapScript))
	{
		Locator::computerPlayerSystem::value().SwitchOn(GetPlayerName(affiliation), toggle != 0);
	}
}

void FeatureScriptCommands::SetComputerPlayerCreatureLike(const std::string& affiliation, const std::string& like)
{
	// The computer mind keeps the name, which starts the size change of its creature at the start of the mind
	if (Locator::computerPlayerSystem::has_value())
	{
		Locator::computerPlayerSystem::value().SetCreatureLike(GetPlayerName(affiliation), GetPlayerName(like));
	}
}

void FeatureScriptCommands::MultiplayerDebug(int32_t, int32_t)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateStreetLantern(glm::vec3 position, int32_t type)
{
	// Any kind other than the street lantern makes a country lantern on a campfire, not a bonfire
	LastObject() = StreetLanternArchetype::Create(position, static_cast<MobileStaticInfo>(type));
}

void FeatureScriptCommands::CreateStreetLight(glm::vec3 position)
{
	// The street light is not a lantern. It has no model, light or sound, and it is not on the map.
	LastObject() = StreetLanternArchetype::CreateStreetLight(position);
}

void FeatureScriptCommands::SetLandNumber(int32_t number)
{
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.landNumber = number;
}

void FeatureScriptCommands::CreateOneShotSpell(glm::vec3 position, const std::string& seedName)
{
	// A globe of the seed of that name, at its plain miracle, on the ground; nothing for a name no seed has
	const auto seed = magic::FindSpellSeedByName(Locator::infoConstants::value(), seedName);
	if (!seed.has_value() || !Locator::magicSystem::has_value())
	{
		return;
	}
	LastObject() = Locator::magicSystem::value().CreateOneOffSeed(position, *seed, magic::k_BasePowerUpLevel, 1.0f);
}

void FeatureScriptCommands::CreateOneShotSpellPu(glm::vec3 position, const std::string& magicName)
{
	// A globe of the miracle of that name, held by the first seed that casts it at the power-up that casts it
	const auto& info = Locator::infoConstants::value();
	const auto type = magic::FindMagicTypeByName(info, magicName);
	if (!type.has_value() || *type == MagicType::None || !Locator::magicSystem::has_value())
	{
		return;
	}
	const auto seed = magic::FindFirstSpellSeedForMagicType(info, *type);
	if (!seed.has_value())
	{
		return;
	}
	const auto powerUp = magic::GetPowerUpFromMagicType(magic::GetSpellSeedInfo(info, *seed), *type);
	LastObject() = Locator::magicSystem::value().CreateOneOffSeed(position, *seed, powerUp, 1.0f);
}

void FeatureScriptCommands::CreateFireFly(glm::vec3 position)
{
	// A firefly hiding at the spot, as the land's tree or rock there stands
	if (Locator::fireflySystem::has_value() && Locator::terrainSystem::has_value())
	{
		Locator::fireflySystem::value().Create(map_coords::FromWorld(Locator::terrainSystem::value(), position));
	}
	// The game then also does a town desire boost with the values that earlier lines left. openblack does not do
	// this step (vanilla-bugs 954, deviation 231).
}

void FeatureScriptCommands::TownDesireBoost(int32_t townId, const std::string& desire, float boost)
{
	// The town of that number wants the named desire that much more, or less. Its order of desires stays as it is until
	// its next turn. A town or a desire that is not there does nothing.
	const auto& towns = Locator::entitiesRegistry::value().Context().towns;
	const auto town = townId < 0 ? towns.end() : towns.find(static_cast<uint32_t>(townId));
	const auto index = ecs::town_desire::DesireByName(desire);
	if (town == towns.end() || !index.has_value() || !Locator::townDesireSystem::has_value())
	{
		return;
	}
	Locator::townDesireSystem::value().SetBoost(town->second, static_cast<TownDesireInfo>(*index), boost, false);
}

void FeatureScriptCommands::CreateAnimatedStatic(glm::vec3 position, const std::string& type, int32_t rotation, int32_t scale)
{
	const auto animatedStaticType = GAnimatedStaticInfo::Find(type);
	if (animatedStaticType == AnimatedStaticInfo::None)
	{
		return; // the game has no check (see GAnimatedStaticInfo::Find)
	}
	LastObject() = AnimatedStaticArchetype::Create(position, animatedStaticType, rotation * 0.001f, scale * 0.001f);
}

void FeatureScriptCommands::FireFlySpellRewardProb(const std::string& spell, float probability)
{
	// The weight of a miracle, by its name, in what a caught firefly gives on this land
	if (Locator::fireflySystem::has_value())
	{
		Locator::fireflySystem::value().SetRewardWeight(spell, probability);
	}
}

void FeatureScriptCommands::CreateNewTownField(int32_t townId, glm::vec3 position, FieldTypeInfo townFieldType, float rotation)
{
	// The command makes nothing for a town that is not there, and the last object stays as it was. The rotation is in
	// radians and not scaled.
	if (TownWithId(townId) == entt::null)
	{
		return;
	}
	LastObject() = FieldArchetype::Create(townId, position, townFieldType, rotation);
}

void FeatureScriptCommands::CreateSpellDispenser(int32_t townId, glm::vec3 position, const std::string& building,
                                                 const std::string& magicName, float rotation, float scale, float turns)
{
	// A dispenser building of that name holding the miracle of that name, turned on at once so it floats its first
	// bubble now, then one every so many turns after each is taken; with no turns it floats only the first. It belongs
	// to the town of the number, or else the nearest town.
	const auto type = GAbodeInfo::Find(building);
	if (type == AbodeInfo::None || !Locator::magicSystem::has_value())
	{
		return;
	}
	auto& magicSystem = Locator::magicSystem::value();
	auto town = TownWithId(townId);
	if (town == entt::null)
	{
		town = NearestTownAnywhere(position);
	}
	const auto dispenser = magicSystem.CreateScriptDispenser(position, type, rotation, scale, town);
	LastObject() = dispenser;
	if (dispenser == entt::null)
	{
		return;
	}
	const auto magicType = magic::FindMagicTypeByName(Locator::infoConstants::value(), magicName).value_or(MagicType::None);
	magicSystem.SetDispenserMagic(dispenser, magicType, static_cast<uint32_t>(turns));
	magicSystem.SetDispenserActive(dispenser, true);
	if (static_cast<uint32_t>(turns) == 0)
	{
		magicSystem.SetDispenserActive(dispenser, false);
	}
}

void FeatureScriptCommands::LoadComputerPlayerPersonality(int32_t, glm::vec3)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::SetComputerPlayerPersonality(const std::string&, glm::vec3, float)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::SetGlobalLandBalance(int32_t index, float value)
{
	auto& balances = Locator::entitiesRegistry::value().Context().mapScriptGlobals.landBalance;
	if (index >= 0 && static_cast<size_t>(index) < balances.size())
	{
		balances.at(static_cast<size_t>(index)) = value;
	}
	// The land's balances of how impressive things in the world, miracles and missionaries are go to the reactions
	using Balance = ecs::systems::ReactionSystemInterface::Balance;
	constexpr int32_t k_ThingsBalance = 1;
	constexpr int32_t k_MiraclesBalance = 2;
	constexpr int32_t k_MissionariesBalance = 3;
	if (!Locator::reactionSystem::has_value())
	{
		return;
	}
	switch (index)
	{
	case k_ThingsBalance:
		Locator::reactionSystem::value().SetLandBalance(Balance::Things, value);
		break;
	case k_MiraclesBalance:
		Locator::reactionSystem::value().SetLandBalance(Balance::Miracles, value);
		break;
	case k_MissionariesBalance:
		Locator::reactionSystem::value().SetLandBalance(Balance::Missionaries, value);
		break;
	default:
		break;
	}
}

void FeatureScriptCommands::SetLandBalance(const std::string&, int32_t, float)
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::CreateDrinkWaypoint(glm::vec3 position)
{
	LastObject() = DrinkWaypointArchetype::Create(position);
}

void FeatureScriptCommands::SetTownInfluenceMultiplier(float multiplier)
{
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.townInfluenceMultiplier = multiplier;
}

void FeatureScriptCommands::SetPlayerInfluenceMultiplier(float multiplier)
{
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.playerInfluenceMultiplier = multiplier;
}

void FeatureScriptCommands::SetTownBalanceBeliefScale(int32_t townId, float scale)
{
	// The town with the number scales the belief that it gives to each player at its turn. A number with no town does
	// nothing.
	const auto town = TownWithId(townId);
	if (town == entt::null)
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& impression =
	    registry.AnyOf<TownImpression>(town) ? registry.Get<TownImpression>(town) : registry.Assign<TownImpression>(town);
	impression.belief.scale = scale;
}

void FeatureScriptCommands::StartGameMessage(const std::string& message, int32_t landNumber)
{
	// The land information box shows with this title and an empty list
	Locator::landSystem::value().ShowLandMessage(
	    {.kind = land_message::Message::Kind::Start, .text = message, .number = landNumber});
}

void FeatureScriptCommands::AddGameMessageLine(const std::string& message, int32_t landNumber)
{
	// The list of the land information box gets the line at its end
	Locator::landSystem::value().ShowLandMessage(
	    {.kind = land_message::Message::Kind::AddLine, .text = message, .number = landNumber});
}

void FeatureScriptCommands::EditLevel()
{
	// SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "LHScriptX: {}:{}: Function {} not implemented.", __FILE__, __LINE__,
	// __func__);
}

void FeatureScriptCommands::SetNighttime(float duration, float night, float change)
{
	Locator::skyClockSystem::value().SetCycle(
	    DayNightClock::LandCycle({.duration = duration, .night = night, .change = change}));
}

void FeatureScriptCommands::MakeLastObjectArtifact(int32_t townId, const std::string& player, float worth)
{
	// The object made last becomes an artefact of a player, worth so much, in the town with the number (-1 for none)
	auto& registry = Locator::entitiesRegistry::value();
	const auto object = LastObject();
	if (object == entt::null || !registry.Valid(object) || !Locator::artefactSystem::has_value())
	{
		return;
	}
	const auto& towns = registry.Context().towns;
	const auto town = townId >= 0 ? towns.find(static_cast<uint32_t>(townId)) : towns.end();
	Locator::artefactSystem::value().MakeArtefact(object, town != towns.end() ? std::optional(town->second) : std::nullopt,
	                                              GetPlayerName(player), worth);
}

void FeatureScriptCommands::SetLostTownScale(float scale)
{
	// TODO(raffclar): the game also scales the belief a town keeps in the player who lost it by this
	Locator::entitiesRegistry::value().Context().mapScriptGlobals.lostTownScale = scale;
}

void FeatureScriptCommands::CreateBaseWithAngle(glm::vec3 position, int32_t type, float yAngleRadians)
{
	// The number is a row of the movable objects' table. The rows of the bases are after the rows of the base game.
	const auto& rows = Locator::infoConstants::value().mobileStatic;
	const auto row =
	    type < 0 || !Locator::infoExtras::has_value()
	        ? std::nullopt
	        : info::RowOf(rows, Locator::infoExtras::value(), info::Table::MobileStatic, static_cast<size_t>(type));
	if (!row.has_value())
	{
		// The original Creature Isle uses the number with no check
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "No movable object row {} for a base; the command is skipped", type);
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto base = registry.Create();
	// It takes its place in the order of the things made
	TakeThingMadePlace();
	// The base keeps the height of the script and does not fall onto the land. It has the size 1.
	registry.Assign<Transform>(base, position, x87::GameTurnMatrix(0.0f, yAngleRadians, 0.0f), glm::vec3(1.0f));
	registry.Assign<Mesh>(base, resources::HashIdentifier(row->meshId), static_cast<int8_t>(0), static_cast<int8_t>(1));
	registry.Assign<BaseOnly>(base, static_cast<uint32_t>(type));
	// The base shows only as a print of its model on the land, with its turn. The game draws an empty model at the place
	// of the base. The print is the newest of the prints.
	registry.Assign<HiddenByState>(base);
	uint32_t made = 0;
	registry.Each<const GroundPrint>([&made](const GroundPrint& print) { made = std::max(made, print.made + 1); });
	registry.Assign<GroundPrint>(base, GroundPrint {.made = made});
	ecs::placed_turn::KeepAngles(registry, base, glm::vec3(0.0f, yAngleRadians, 0.0f));
	LastObject() = base;
}

void FeatureScriptCommands::CreateCreatureIslesBuilding(glm::vec3 position, const std::string& name, int32_t rotation,
                                                        int32_t scale)
{
	// The name of the row, in any letter case
	const auto& extras = Locator::infoExtras::value();
	const auto index = extras.FindExtraRow(info::Table::CreatureIslesBuildings, name);
	const auto row = index.has_value()
	                     ? extras.ExtraRow<GCreatureIslesBuildingInfo>(info::Table::CreatureIslesBuildings, *index)
	                     : std::nullopt;
	if (!row.has_value())
	{
		// The original Creature Isle then reads the row after the end of the table
		SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "No Creature Isle building named \"{}\"; the command is skipped", name);
		return;
	}
	const auto building =
	    FeatureArchetype::CreateFixed(position, *row, GetYAngle(rotation), static_cast<float>(scale) * 0.001f);
	Locator::entitiesRegistry::value().Assign<CreatureIslesBuilding>(building, static_cast<uint32_t>(*index));
	LastObject() = building;
}
