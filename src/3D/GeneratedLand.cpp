/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GeneratedLand.h"

#include <charconv>

#include <algorithm>
#include <exception>
#include <map>
#include <optional>

#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "3D/MapCoords.h"
#include "Common/IntegerSteps.h"
#include "ECS/AbodeDoor.h"
#include "Enums.h"
#include "FileSystem/FileSystemInterface.h"
#include "LHScriptX/ScriptPlaceText.h"

using namespace openblack;

namespace
{
constexpr int k_CellsPerBlock = 16;
constexpr int k_BlockCornersPerSide = k_CellsPerBlock + 1;
constexpr float k_BlockSize = 160.0f;

/// The materials of the story for the surfaces. Each one is the material of its kind that the lands of the story show
/// most: the sand of the beaches of Land 1, the snow and the ice of the mountains of Land 2, the jungle floor of Land 5.
constexpr std::array<generated_land::MaterialSource, landgen::countries::k_SurfaceCount> k_Sources {{
    {"Land2.lnd", 11}, // wet sand
    {"Land1.lnd", 6},  // sand
    {"Land4.lnd", 1},  // desert sand, the sand of the dry country of Land 4
    {"Land1.lnd", 1},  // grass
    {"Land2.lnd", 13}, // lush grass
    {"Land4.lnd", 12}, // dry grass
    {"Land1.lnd", 0},  // earth
    {"Land4.lnd", 21}, // river mud
    {"Land4.lnd", 20}, // wet grass
    {"Land5.lnd", 16}, // forest undergrowth, the jungle floor
    {"Land1.lnd", 5},  // heather
    {"Land4.lnd", 9},  // scrub
    {"Land4.lnd", 2},  // gravel
    {"Land1.lnd", 4},  // solid rock
    {"Land4.lnd", 3},  // dark solid rock
    {"Land2.lnd", 5},  // snow
    {"Land2.lnd", 3},  // snowy mountain tops
    {"Land2.lnd", 0},  // solid ice
    {"Land1.lnd", 7},  // hard earth, the trodden earth of the paths (Land 4 has the same texture as pavement)
    {"Land4.lnd", 9},  // dark scrub, the edge of a cursed place
    {"Land4.lnd", 10}, // black large rocks, the middle of a cursed place
}};

using generated_land::ChoiceRange;
using generated_land::Choices;

/// The ranges keep the land inside the limits of the map. Above the highest altitude, the crests of the land are flat.
constexpr std::array<ChoiceRange, 18> k_ChoiceRanges {{
    {"land", "land amount", &Choices::landAmount, -30, 30},
    {"ranges", "mountain ranges", &Choices::ranges, 0, 6},
    {"mountains", "mountain height", &Choices::mountainHeight, 100, 450},
    {"plains", "plain height", &Choices::plainHeight, 20, 120},
    {"hills", "hill height", &Choices::hillHeight, 0, 200},
    {"hollows", "lake hollows", &Choices::hollows, 0, 16},
    {"rain", "rain drops (thousands)", &Choices::rain, 0, 1000},
    {"rivers", "river source flow", &Choices::riverFlow, 300, 3000},
    {"north", "north temperature", &Choices::northTemperature, 0, 100},
    {"south", "south temperature", &Choices::southTemperature, 0, 100},
    {"wind", "wind", &Choices::wind, -1, 7},
    {"massifs", "mountain massifs", &Choices::massifs, -1, 20},
    {"top", "highest ground (m)", &Choices::topHeight, 171, 2700},
    {"trees", "tree stands (percent)", &Choices::trees, 100, 10000},
    {"players", "players", &Choices::players, 1, static_cast<int32_t>(landgen::players::k_MostPlayers)},
    {"type", "land type (-1 seed)", &Choices::landType, -1, static_cast<int32_t>(landgen::landtypes::k_TypeCount) - 1},
    {"archipelago", "archipelago (1 on)", &Choices::archipelago, 0, 1},
    {"apart", "stands apart (1 on)", &Choices::standsApart, 0, 1},
}};

/// Reads a whole number that fills all of the text, or gives false
template <typename Number>
bool ReadWhole(std::string_view text, Number& number)
{
	const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
	return !text.empty() && error == std::errc() && end == text.data() + text.size();
}

/// True when each corner of the block is on the sea bed, so that the block is all open sea
bool AllOpenSea(const landgen::Grid<lnd::LNDCell>& cells, int blockX, int blockZ)
{
	for (int cx = 0; cx < k_BlockCornersPerSide; ++cx)
	{
		for (int cz = 0; cz < k_BlockCornersPerSide; ++cz)
		{
			if (cells.At((blockX * k_CellsPerBlock) + cx, (blockZ * k_CellsPerBlock) + cz).altitude != 0)
			{
				return false;
			}
		}
	}
	return true;
}

static_assert(generated_land::k_ArchipelagoType == static_cast<int32_t>(landgen::landtypes::Type::Archipelago));

// The plan gives the game's numbers of the tribes
static_assert(static_cast<int>(landgen::settlement::Tribe::Celtic) == static_cast<int>(Tribe::CELTIC));
static_assert(static_cast<int>(landgen::settlement::Tribe::Norse) == static_cast<int>(Tribe::NORSE));
static_assert(static_cast<int>(landgen::settlement::Tribe::Tibetan) == static_cast<int>(Tribe::TIBETAN));

/// The town of the player in the land script. The towns of the other players and the neutral towns have the numbers
/// after it.
constexpr int k_Town = 0;
/// The names of the players of a generated land in a land script, player one first
constexpr std::array<std::string_view, landgen::players::k_MostPlayers> k_PlayerNames {"PLAYER_ONE", "PLAYER_TWO",
                                                                                       "PLAYER_THREE", "PLAYER_FOUR"};
/// The miracles of the town of each player on the skirmish lands, in the order of the land script. On each land, the
/// first town of each player has the same miracles.
constexpr std::array<std::string_view, 4> k_TwoGodsSpells {"HEAL", "TELEPORT", "WATER", "WATER_PU1"};
constexpr std::array<std::string_view, 3> k_ThreeGodsSpells {"HEAL", "TELEPORT", "WATER"};
constexpr std::array<std::string_view, 5> k_FourGodsSpells {"HEAL", "TELEPORT", "FOOD", "WATER", "CREATURE_SPELL_FREEZE"};
/// The start values of one town: the belief in its player, the food and wood in its storage pit, and the names of the
/// miracles that the town has
struct TownStart
{
	float belief;
	int food;
	int wood;
	std::span<const std::string_view> spells;
};
/// The start values of the town of each player, player one first. Each value comes from the skirmish land with the same
/// count of players: Two Gods, Three Gods or Four Gods. A land with only the player takes the values of player one on
/// Two Gods, the skirmish land with the fewest players.
using PlayerStarts = std::array<TownStart, landgen::players::k_MostPlayers>;
constexpr std::array<PlayerStarts, landgen::players::k_MostPlayers> k_PlayerStarts {{
    {{{.belief = 1.0f, .food = 8000, .wood = 3000, .spells = k_TwoGodsSpells}}},
    {{{.belief = 1.0f, .food = 8000, .wood = 3000, .spells = k_TwoGodsSpells},
      {.belief = 1.0f, .food = 8000, .wood = 3000, .spells = k_TwoGodsSpells}}},
    {{{.belief = 1.5f, .food = 3838, .wood = 3838, .spells = k_ThreeGodsSpells},
      {.belief = 1.5f, .food = 4040, .wood = 3232, .spells = k_ThreeGodsSpells},
      {.belief = 1.5f, .food = 3636, .wood = 3838, .spells = k_ThreeGodsSpells}}},
    {{{.belief = 1.0f, .food = 500, .wood = 500, .spells = k_FourGodsSpells},
      {.belief = 1.0f, .food = 500, .wood = 500, .spells = k_FourGodsSpells},
      {.belief = 1.0f, .food = 500, .wood = 500, .spells = k_FourGodsSpells},
      {.belief = 1.0f, .food = 500, .wood = 500, .spells = k_FourGodsSpells}}},
}};
/// A neutral town has the start values of the neutral towns on the skirmish lands. The miracles of each neutral town of
/// the skirmish and story lands are set by hand, with no rule for a new town, so a neutral town has no miracles.
constexpr TownStart k_NeutralStart {.belief = 0.5f, .food = 500, .wood = 500, .spells = {}};
/// The full size of a building, in thousandths
constexpr int k_FullSize = 1000;

/// The computer gods of a land with more than one player. Each value comes from the skirmish land with the same count of
/// players: Two Gods, Three Gods or Four Gods.
struct ComputerGods
{
	/// The species of the creature of each computer god, player two first
	std::array<CreatureType, landgen::players::k_MostPlayers - 1> species;
	/// The cap of the belief of a computer god in its own start town
	float ownTownCap;
};
constexpr std::array<ComputerGods, landgen::players::k_MostPlayers - 1> k_ComputerGods {{
    {.species = {CreatureType::Leopard}, .ownTownCap = 2.0f},
    {.species = {CreatureType::Lion, CreatureType::Horse}, .ownTownCap = 1.0f},
    {.species = {CreatureType::Horse, CreatureType::Tortoise, CreatureType::Zebra}, .ownTownCap = 1.0f},
}};
/// The cap of the belief of each computer god in each town other than its own start town
constexpr float k_ComputerTownCap = 1.0f;
/// The mind file of the creature of a computer god on the skirmish lands
constexpr std::string_view k_ComputerMind = "ComputerControlledCreature";

/// The global climate that a land script makes. It covers the whole map with the first climate type.
struct GlobalClimate
{
	float centre;
	float radius;
	float rainDesire;
	int dryDays;
	int rainingDays;
	int raining;
	float temperature;
	float targetTemperature;
	float windX;
	float windZ;
	float windAngle;
};
/// The global climate of Four Gods. Land 2, Land 3, Land 5 and Death Comes To Those That Wait have the same values.
constexpr GlobalClimate k_GlobalClimate {.centre = 2560.0f,
                                         .radius = 5120.0f,
                                         .rainDesire = 0.0f,
                                         .dryDays = 0,
                                         .rainingDays = 0,
                                         .raining = 0,
                                         .temperature = 12.0f,
                                         .targetTemperature = 12.0f,
                                         .windX = 0.0f,
                                         .windZ = 0.0f,
                                         .windAngle = 0.0f};

/// The end of the name of a kind of building, after the tribe
std::string_view BuildingName(landgen::settlement::Building building)
{
	using landgen::settlement::Building;
	switch (building)
	{
	case Building::TownCentre:
		return "TOWN_CENTRE";
	case Building::StoragePit:
		return "STORAGE_PIT";
	case Building::Creche:
		return "CRECHE";
	case Building::AbodeA:
		return "A";
	case Building::AbodeC:
		return "C";
	case Building::AbodeD:
		return "D";
	case Building::AbodeE:
		return "E";
	case Building::AbodeF:
		return "F";
	case Building::Workshop:
		return "WORKSHOP";
	case Building::Graveyard:
		return "GRAVEYARD";
	case Building::Wonder:
		return "WONDER";
	case Building::AbodeB:
		return "B";
	}
	return "A";
}

/// The end of the name of a kind of villager, after the tribe
std::string_view VillagerName(landgen::settlement::Villager villager)
{
	using landgen::settlement::Villager;
	switch (villager)
	{
	case Villager::Forester:
		return "FORESTER";
	case Villager::Housewife:
		return "HOUSEWIFE";
	case Villager::Farmer:
		return "FARMER";
	case Villager::Fisherman:
		return "FISHERMAN";
	case Villager::Shepherd:
		return "SHEPHERD";
	case Villager::Leader:
		return "LEADER";
	case Villager::Trader:
		return "TRADER";
	}
	return "HOUSEWIFE";
}

std::string Place(float x, float z)
{
	return fmt::format("\"{:.2f},{:.2f}\"", x, z);
}

/// The home place of a person of a town, as a line that makes the person with its home gives it: the middle of the map
/// cell of the door of the house. The game finds the house by the cell of its door, so the middle of the cell gives the
/// same house as the door. No value for a person with no home, or with a home that does not stand.
std::optional<std::string> HomePlace(const landgen::settlement::Town& town, const landgen::settlement::Person& person,
                                     std::string_view tribe, const generated_land::DoorOf& doorOf)
{
	if (!person.home.has_value() || *person.home >= town.buildings.size())
	{
		return std::nullopt;
	}
	const auto& house = town.buildings[*person.home];
	if (house.planned)
	{
		return std::nullopt;
	}
	// The game reads the place of the house from the text of its line
	const auto read = lhscriptx::ReadScriptPlace(fmt::format("{:.2f},{:.2f}", house.x, house.z));
	if (!read.has_value())
	{
		return std::nullopt;
	}
	std::optional<glm::vec2> door;
	if (doorOf)
	{
		door = doorOf(fmt::format("{}_ABODE_{}", tribe, BuildingName(house.building)), read->metres, house.rotation);
	}
	const auto place = ecs::abode_door::DoorPlace(ecs::abode_door::Door::Model, door, map_coords::FromMetres(read->metres));
	const auto cell = map_coords::Cell(place);
	constexpr float k_HalfCell = map_coords::k_CellSize * 0.5f;
	return Place((static_cast<float>(cell.x) * map_coords::k_CellSize) + k_HalfCell,
	             (static_cast<float>(cell.y) * map_coords::k_CellSize) + k_HalfCell);
}
} // namespace

std::span<const generated_land::ChoiceRange> generated_land::ChoiceRanges()
{
	return k_ChoiceRanges;
}

generated_land::Choices generated_land::Clamped(Choices choices)
{
	for (const auto& range : k_ChoiceRanges)
	{
		choices.*range.member = std::clamp(choices.*range.member, range.lowest, range.highest);
	}
	return choices;
}

landgen::Settings generated_land::SettingsOf(const Choices& choices)
{
	constexpr float k_Hundredths = 100.0f;
	constexpr int32_t k_DropsPerThousand = 1000;
	const auto clamped = Clamped(choices);
	landgen::Settings settings {.seed = clamped.seed};
	settings.base.landAmount = static_cast<float>(clamped.landAmount) / k_Hundredths;
	settings.base.ranges = clamped.ranges;
	settings.base.mountainHeight = static_cast<float>(clamped.mountainHeight);
	settings.base.plainHeight = static_cast<float>(clamped.plainHeight);
	settings.base.hillHeight = static_cast<float>(clamped.hillHeight);
	settings.base.hollows = clamped.hollows;
	settings.hydraulic.drops = clamped.rain * k_DropsPerThousand;
	settings.rivers.sourceFlow = static_cast<float>(clamped.riverFlow);
	settings.climate.northTemperature = static_cast<float>(clamped.northTemperature) / k_Hundredths;
	settings.climate.southTemperature = static_cast<float>(clamped.southTemperature) / k_Hundredths;
	if (clamped.wind >= 0)
	{
		settings.wind = static_cast<landgen::climate::Wind>(clamped.wind);
	}
	settings.topHeight = static_cast<float>(clamped.topHeight);
	if (clamped.massifs >= 0)
	{
		settings.massifs.countLow = clamped.massifs;
		settings.massifs.countHigh = clamped.massifs;
	}
	settings.landType.archipelago = clamped.archipelago != 0;
	if (clamped.landType >= 0 && (clamped.landType != generated_land::k_ArchipelagoType || settings.landType.archipelago))
	{
		settings.landType.type = static_cast<landgen::landtypes::Type>(clamped.landType);
	}
	// More stands of trees also let the land keep more features
	const float density = static_cast<float>(clamped.trees) / k_Hundredths;
	settings.features.treeDensity = density;
	settings.features.keepStandsApart = clamped.standsApart != 0;
	settings.features.most = static_cast<size_t>(static_cast<float>(settings.features.most) * density);
	settings.players.count = static_cast<uint32_t>(clamped.players);
	return settings;
}

std::string generated_land::PathOf(const Choices& choices)
{
	const Choices first {};
	auto path = std::string(k_PathPrefix) + std::to_string(choices.seed);
	for (const auto& range : k_ChoiceRanges)
	{
		if (choices.*range.member != first.*range.member)
		{
			path += fmt::format(";{}={}", range.key, choices.*range.member);
		}
	}
	return path;
}

std::string generated_land::PathOf(uint64_t seed)
{
	return PathOf(Choices {.seed = seed});
}

std::optional<generated_land::Choices> generated_land::ChoicesOf(std::string_view path)
{
	if (!path.starts_with(k_PathPrefix))
	{
		return std::nullopt;
	}
	path.remove_prefix(k_PathPrefix.size());
	const auto seedEnd = std::min(path.find(';'), path.size());
	Choices choices;
	if (!ReadWhole(path.substr(0, seedEnd), choices.seed))
	{
		return std::nullopt;
	}
	path.remove_prefix(seedEnd);
	// Each part after the seed is ";key=value"
	while (!path.empty())
	{
		path.remove_prefix(1);
		const auto partEnd = std::min(path.find(';'), path.size());
		const auto part = path.substr(0, partEnd);
		path.remove_prefix(partEnd);
		const auto equals = part.find('=');
		if (equals == std::string_view::npos)
		{
			return std::nullopt;
		}
		const auto range = std::ranges::find(k_ChoiceRanges, part.substr(0, equals), &ChoiceRange::key);
		int32_t value = 0;
		if (range == k_ChoiceRanges.end() || !ReadWhole(part.substr(equals + 1), value) || value < range->lowest ||
		    value > range->highest)
		{
			return std::nullopt;
		}
		choices.*range->member = value;
	}
	return choices;
}

std::optional<uint64_t> generated_land::SeedOf(std::string_view path)
{
	const auto choices = ChoicesOf(path);
	return choices.has_value() ? std::optional(choices->seed) : std::nullopt;
}

std::string generated_land::HashText(uint64_t hash)
{
	return fmt::format("{:016x}", hash);
}

std::optional<std::string> generated_land::HashRefusal(std::optional<uint64_t> own, std::string_view server)
{
	if (server.empty())
	{
		return std::nullopt;
	}
	if (!own.has_value())
	{
		return fmt::format("this computer made no generated land, and the land of the game server has the hash {}", server);
	}
	if (HashText(*own) != server)
	{
		return fmt::format("the generated land of this computer has the hash {}, and the land of the game server has the "
		                   "hash {}",
		                   HashText(*own), server);
	}
	return std::nullopt;
}

const std::array<generated_land::MaterialSource, landgen::countries::k_SurfaceCount>& generated_land::MaterialSources()
{
	return k_Sources;
}

std::optional<generated_land::StoryParts> generated_land::ReadStoryParts(filesystem::FileSystemInterface& files)
{
	std::map<std::string_view, lnd::LNDFile> landscapes;
	const auto open = [&files, &landscapes](std::string_view name) -> const lnd::LNDFile* {
		if (const auto it = landscapes.find(name); it != landscapes.end())
		{
			return &it->second;
		}
		const auto path = files.GetPath<filesystem::Path::Landscape>() / name;
		try
		{
			if (!files.Exists(path))
			{
				SPDLOG_LOGGER_ERROR(spdlog::get("game"), "A generated land needs the landscape {}", path.generic_string());
				return nullptr;
			}
			auto& file = landscapes[name];
			if (file.Open(files.ReadAll(path)) != lnd::LNDResult::Success)
			{
				SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The landscape {} does not read", path.generic_string());
				landscapes.erase(name);
				return nullptr;
			}
			return &file;
		}
		catch (const std::exception& e)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The landscape {} does not read: {}", path.generic_string(), e.what());
			landscapes.erase(name);
			return nullptr;
		}
	};

	StoryParts parts;
	for (const auto& source : k_Sources)
	{
		const auto* file = open(source.landscape);
		if (file == nullptr || source.material >= file->GetMaterials().size())
		{
			return std::nullopt;
		}
		parts.surfaces.push_back(file->GetMaterials()[source.material]);
	}
	const auto* noiseFile = open(k_NoiseLandscape);
	if (noiseFile == nullptr)
	{
		return std::nullopt;
	}
	const auto& extra = noiseFile->GetExtra();
	parts.noise.assign(extra.noise.texels.begin(), extra.noise.texels.end());
	parts.bump.assign(extra.bump.texels.begin(), extra.bump.texels.end());
	return parts;
}

float generated_land::LevelOf(const landgen::lakes::Lake& lake)
{
	return lake.level * landgen::k_MetresPerUnit;
}

LandData generated_land::Build(const landgen::GeneratedLand& land, const StoryParts& parts)
{
	LandData data;
	for (int x = 0; x < LandData::k_BlocksPerSide; ++x)
	{
		for (int z = 0; z < LandData::k_BlocksPerSide; ++z)
		{
			if (AllOpenSea(land.cells, x, z))
			{
				continue;
			}
			auto& block = data.blocks.emplace_back();
			for (int cx = 0; cx < k_BlockCornersPerSide; ++cx)
			{
				for (int cz = 0; cz < k_BlockCornersPerSide; ++cz)
				{
					block.cells.at(ToIndex((cx * k_BlockCornersPerSide) + cz)) =
					    land.cells.At((x * k_CellsPerBlock) + cx, (z * k_CellsPerBlock) + cz);
				}
			}
			block.index = static_cast<uint32_t>(data.blocks.size());
			block.mapX = static_cast<float>(x) * k_BlockSize;
			block.mapZ = static_cast<float>(z) * k_BlockSize;
			block.blockX = static_cast<uint32_t>(x);
			block.blockZ = static_cast<uint32_t>(z);
			data.blockIndexLookup.at(ToIndex(x * LandData::k_BlocksPerSide + z)) = static_cast<uint16_t>(block.index);
		}
	}
	data.countries = land.countries;
	data.heightCurve = land.heightCurve;
	if (!land.heightCurve.IsLinear() && land.heightUnits.side == landgen::k_MapCorners)
	{
		data.heightUnits = land.heightUnits.values;
	}
	for (const auto surface : land.materials)
	{
		data.materials.push_back(parts.surfaces.at(static_cast<size_t>(surface)));
	}
	data.noise = parts.noise;
	data.bump = parts.bump;
	// The lakes above the sea, with their levels in the heights of the world
	for (const auto& lake : land.highLakes)
	{
		data.lakes.push_back({.level = LevelOf(lake), .corners = lake.corners});
	}
	return data;
}

landgen::Settings generated_land::SettingsFor(uint64_t seed)
{
	return SettingsOf({.seed = seed});
}

std::string_view generated_land::TribeName(landgen::settlement::Tribe tribe)
{
	return k_TribeStrs.at(static_cast<size_t>(tribe));
}

std::string generated_land::SettlementScript(const landgen::settlement::Plan& plan,
                                             std::span<const landgen::settlement::Plan> otherPlayers, const DoorOf& doorOf)
{
	using landgen::settlement::Building;
	std::string script;
	const auto line = [&script](const std::string& text) {
		script += text;
		script += '\n';
	};
	const auto others = std::min(otherPlayers.size(), k_PlayerNames.size() - 1);
	// On a land with more than one player, each other player is a computer god, as on the skirmish lands
	const auto* gods = others > 0 ? &k_ComputerGods.at(others - 1) : nullptr;
	// The lines of one town, as a land of the story gives them. The centre of each town comes before its other
	// buildings, as in many towns of the story: the centre goes up only where it has room, but a house always goes up.
	// The owner is the number of the player from 0, or no value for a neutral town.
	const auto town = [&line, others, gods, &doorOf](const landgen::settlement::Town& entry, int number,
	                                                 std::string_view player, const TownStart& start,
	                                                 std::optional<size_t> owner) {
		const auto tribe = TribeName(entry.tribe);
		line(fmt::format(R"(CREATE_TOWN({}, {}, "{}", {}, "{}"))", number, Place(entry.x, entry.z), player,
		                 static_cast<int>(entry.tribe), tribe));
		// Each town limits the belief in each computer god, as on the skirmish lands
		for (size_t god = 1; god <= others; ++god)
		{
			const float cap = owner == god ? gods->ownTownCap : k_ComputerTownCap;
			line(fmt::format(R"(SET_TOWN_BELIEF_CAP({}, "{}", {:.6f}))", number, k_PlayerNames.at(god), cap));
		}
		// The miracles of the town come after the limits of belief, as on the skirmish lands
		for (const auto spell : start.spells)
		{
			line(fmt::format(R"(CREATE_NEW_TOWN_SPELL({}, "{}"))", number, spell));
		}
		line(fmt::format(R"(SET_TOWN_BELIEF({}, "{}", {:.6f}))", number, player, start.belief));
		for (const auto& field : entry.fields)
		{
			line(fmt::format("CREATE_NEW_TOWN_FIELD({}, {}, 0, 0.000000)", number, Place(field.x, field.z)));
		}
		for (const auto& placed : entry.buildings)
		{
			if (placed.building == Building::TownCentre)
			{
				line(fmt::format(R"(CREATE_TOWN_CENTRE({}, {}, "{}_ABODE_TOWN_CENTRE", {}, {}, 0))", number,
				                 Place(placed.x, placed.z), tribe, placed.rotation, k_FullSize));
			}
		}
		// The planned buildings come before the buildings that stand, as on the lands of the story. They hold no food or
		// wood.
		for (const auto& placed : entry.buildings)
		{
			if (placed.planned)
			{
				line(fmt::format(R"(CREATE_PLANNED_ABODE({}, {}, "{}_ABODE_{}", {}, {}, 0, 0))", number,
				                 Place(placed.x, placed.z), tribe, BuildingName(placed.building), placed.rotation, k_FullSize));
			}
		}
		for (const auto& placed : entry.buildings)
		{
			if (placed.building == Building::TownCentre || placed.planned)
			{
				continue;
			}
			// The storage pit holds the food and the wood of the start values. A workshop can hold wood of its own.
			const bool store = placed.building == Building::StoragePit;
			line(fmt::format(R"(CREATE_ABODE({}, {}, "{}_ABODE_{}", {}, {}, {}, {}))", number, Place(placed.x, placed.z), tribe,
			                 BuildingName(placed.building), placed.rotation, k_FullSize, store ? start.food : 0,
			                 store ? start.wood : placed.wood));
		}
		// A person with a home comes into the world with the place of its house, as on the lands of the story. The person
		// lives in the house and joins the town of the house. A person with no home joins the town with the number.
		for (const auto& person : entry.villagers)
		{
			if (const auto home = HomePlace(entry, person, tribe, doorOf); home.has_value())
			{
				line(fmt::format(R"(CREATE_VILLAGER_POS({}, {}, "{}_{}", {}))", *home, Place(person.x, person.z), tribe,
				                 VillagerName(person.kind), person.age));
				continue;
			}
			line(fmt::format(R"(CREATE_TOWN_VILLAGER({}, {}, "{}_{}", {}))", number, Place(person.x, person.z), tribe,
			                 VillagerName(person.kind), person.age));
		}
		for (const auto& farm : entry.fishFarms)
		{
			line(fmt::format("CREATE_TOWN_FISH_FARM({}, {}, 0)", number, Place(farm.x, farm.z)));
		}
	};
	// The town, the temple and the worship site of a player. Each player gets the start values of the same player on the
	// skirmish land with the same count of players.
	const auto& starts = k_PlayerStarts.at(others);
	const auto start = [&line, &town, &starts, others](const landgen::settlement::Plan& entry, size_t owner) {
		const auto number = k_Town + static_cast<int>(owner);
		const auto player = k_PlayerNames.at(owner);
		town(entry.town, number, player, starts.at(owner), owner);
		line(fmt::format(R"(CREATE_CITADEL({}, 0, "{}", {}, {}))", Place(entry.citadelX, entry.citadelZ), player,
		                 entry.citadelRotation, k_FullSize));
		if (!generated_land::StartsWithBuiltWorshipSite(others))
		{
			// The temple asks for the worship site of its town when the land is ready. The villagers then build it.
			return;
		}
		// The worship site goes to the place of its tribe round the temple, whatever place the line gives
		line(fmt::format(R"(CREATE_WORSHIP_SITE({}, 0, "{}", "{}", 0, {}))", Place(entry.citadelX, entry.citadelZ), player,
		                 TribeName(entry.town.tribe), k_FullSize));
	};
	start(plan, 0);
	for (size_t i = 0; i < others; ++i)
	{
		// The mind of the computer god starts, and the god gets its creature before its town, as on the skirmish lands.
		// The creature starts at the place of its temple. Its size changes as the size of the creature of player one.
		const auto& entry = otherPlayers[i];
		const auto player = k_PlayerNames.at(i + 1);
		line(fmt::format(R"(TOGGLE_COMPUTER_PLAYER("{}", 1))", player));
		line(fmt::format(R"(CREATE_CREATURE_FROM_FILE("{}", {}, "{}", {}))", player, static_cast<int>(gods->species.at(i)),
		                 k_ComputerMind, Place(entry.citadelX, entry.citadelZ)));
		line(fmt::format(R"(SET_COMPUTER_PLAYER_CREATURE_LIKE("{}", "{}"))", player, k_PlayerNames.front()));
		start(entry, i + 1);
	}
	// The neutral towns have no worship site at the start, as on the lands of the story
	for (size_t i = 0; i < plan.neutral.size(); ++i)
	{
		town(plan.neutral[i], k_Town + 1 + static_cast<int>(others + i), "NEUTRAL", k_NeutralStart, std::nullopt);
	}
	// The global climate comes last, as on the lands of the story
	const auto& climate = k_GlobalClimate;
	line(fmt::format("CREATE_WEATHER_CLIMATE(0, 0, {}, {:.6f}, {:.6f})", Place(climate.centre, climate.centre), climate.radius,
	                 climate.radius));
	line(fmt::format("CREATE_WEATHER_CLIMATE_RAIN(0, {:.6f}, {}, {}, {})", climate.rainDesire, climate.dryDays,
	                 climate.rainingDays, climate.raining));
	line(fmt::format("CREATE_WEATHER_CLIMATE_TEMP(0, {:.6f}, {:.6f})", climate.temperature, climate.targetTemperature));
	line(
	    fmt::format("CREATE_WEATHER_CLIMATE_WIND(0, {:.6f}, {:.6f}, {:.6f})", climate.windX, climate.windZ, climate.windAngle));
	return script;
}

bool generated_land::KeepsProfileAlignment(std::string_view landPath)
{
	const auto choices = ChoicesOf(landPath);
	return !choices.has_value() || PlayerStartOf(choices->players, false, false).change != land_change::Kind::Testbed;
}
