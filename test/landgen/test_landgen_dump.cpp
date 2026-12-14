/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The developer dump of the land generator for tools/landgen/measure.py. It does nothing unless the environment names
// the folder to write to, so a normal run of the tests skips it. It writes only JSON, never a landscape file.

#include <cstdint>
#include <cstdlib>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <set>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

#include <gtest/gtest.h>
#include <landgen/Generator.h>

#include "3D/GeneratedLand.h"

using namespace openblack;

namespace
{
/// The text of an environment variable, or nothing
std::string EnvironmentOf(const char* name)
{
	// The test reads the variable before it starts any thread
	const char* value = std::getenv(name); // NOLINT(concurrency-mt-unsafe)
	return value == nullptr ? std::string() : std::string(value);
}

/// The seeds in a list that commas divide
std::vector<uint64_t> SeedsOf(const std::string& list)
{
	std::vector<uint64_t> seeds;
	std::stringstream stream(list);
	std::string item;
	while (std::getline(stream, item, ','))
	{
		if (!item.empty())
		{
			seeds.push_back(std::stoull(item));
		}
	}
	return seeds;
}

template <typename Container, typename Value>
void WriteList(std::ofstream& out, const Container& values, Value&& value)
{
	out << '[';
	bool first = true;
	for (const auto& entry : values)
	{
		out << (first ? "" : ",") << value(entry);
		first = false;
	}
	out << ']';
}

void WriteLand(const std::filesystem::path& path, uint64_t seed, const landgen::GeneratedLand& land)
{
	std::ofstream out(path);
	out << "{\"seed\":" << seed << ",\"type\":" << static_cast<int>(land.type) << ",\"side\":" << land.cells.side;
	out << ",\"altitude\":";
	WriteList(out, land.cells.values, [](const lnd::LNDCell& cell) { return static_cast<int>(cell.altitude); });
	out << ",\"metres\":[";
	for (int altitude = 0; altitude <= 255; ++altitude)
	{
		out << (altitude == 0 ? "" : ",") << land.heightCurve.MetresOf(static_cast<float>(altitude));
	}
	out << ']';
	out << ",\"units\":";
	WriteList(out, land.heightUnits.values, [](uint16_t units) { return static_cast<int>(units); });
	out << ",\"water\":";
	WriteList(out, land.cells.values, [](const lnd::LNDCell& cell) { return static_cast<int>(cell.properties.hasWater); });
	// The cells with the sound of still fresh water, and the level of the high lake at each corner (-1 where none is)
	out << ",\"fresh\":";
	WriteList(out, land.cells.values, [](const lnd::LNDCell& cell) { return ((cell.flags >> 2) & 0xF) == 2 ? 1 : 0; });
	std::vector<float> lakeLevels(land.cells.values.size(), -1.0f);
	for (const auto& lake : land.highLakes)
	{
		for (const auto corner : lake.corners)
		{
			lakeLevels[corner] = lake.level;
		}
	}
	out << ",\"lake_level\":";
	WriteList(out, lakeLevels, [](float level) { return level; });
	out << ",\"country\":";
	WriteList(out, land.cells.values, [](const lnd::LNDCell& cell) { return static_cast<int>(cell.properties.country); });
	out << ",\"countries\":[";
	for (size_t i = 0; i < land.countries.size(); ++i)
	{
		out << (i == 0 ? "" : ",");
		WriteList(out, land.countries[i].materials, [](const lnd::LNDMapMaterial& material) {
			return std::to_string(material.indices[0]) + ',' + std::to_string(material.indices[1]) + ',' +
			       std::to_string(material.coefficient);
		});
	}
	out << "],\"surfaces\":";
	WriteList(out, land.materials, [](landgen::countries::Surface surface) { return static_cast<int>(surface); });
	out << ",\"features\":";
	WriteList(out, land.features, [](const landgen::features::Feature& feature) {
		std::ostringstream text;
		text << '[' << static_cast<int>(feature.kind) << ',' << static_cast<int>(feature.type) << ',' << feature.x << ','
		     << feature.z << ',' << feature.angle << ',' << feature.size << ',' << feature.maxSize << ',' << feature.forest
		     << ',' << feature.xAngle << ',' << feature.zAngle << ',' << feature.altitude << ']';
		return text.str();
	});
	out << ",\"forests\":";
	WriteList(out, land.forests, [](const landgen::features::Forest& forest) {
		std::ostringstream text;
		text << '[' << forest.id << ',' << forest.x << ',' << forest.z << ']';
		return text.str();
	});
	out << ",\"rivers\":" << land.rivers.size() << ",\"lakes\":" << land.lakes;
	// Each stream: its points in metres, from the source down
	out << ",\"streams\":";
	WriteList(out, land.rivers, [](const landgen::hydrology::River& river) {
		std::ostringstream text;
		text << '[';
		for (size_t i = 0; i < river.points.size(); ++i)
		{
			text << (i == 0 ? "" : ",") << '[' << river.points[i].x * 10.0f << ',' << river.points[i].z * 10.0f << ']';
		}
		text << ']';
		return text.str();
	});
	out << ",\"highLakes\":";
	WriteList(out, land.highLakes, [&land](const landgen::lakes::Lake& lake) {
		const auto first = lake.corners.front();
		return "[" + std::to_string(lake.level) + "," + std::to_string(lake.corners.size()) + "," +
		       std::to_string(land.cells.XOf(first)) + "," + std::to_string(land.cells.ZOf(first)) + "]";
	});
	out << ",\"start\":[" << land.start.x << ',' << land.start.z << ',' << land.start.radius << ']';
	// The start area of each other player, in corners, player two first
	out << ",\"otherStarts\":";
	WriteList(out, land.otherStarts, [](const landgen::StartArea& start) {
		std::ostringstream text;
		text << '[' << start.x << ',' << start.z << ',' << start.radius << ']';
		return text.str();
	});
	// Each start of a player: the temple and the town centre, x and z in metres, player one first
	out << ",\"starts\":[[" << land.settlement.citadelX << ',' << land.settlement.citadelZ << ',' << land.settlement.town.x
	    << ',' << land.settlement.town.z << ']';
	for (const auto& other : land.otherPlayers)
	{
		out << ",[" << other.citadelX << ',' << other.citadelZ << ',' << other.town.x << ',' << other.town.z << ']';
	}
	out << ']';
	out << ",\"towns\":"
	    << (land.settlement.town.buildings.empty() ? 0 : 1) + land.otherPlayers.size() + land.settlement.neutral.size();
	// Each town: x and z in metres, the tribe, 1 for a neutral town, the buildings, the houses, the fields, the people,
	// the fish farms, the wonders, the creches, the storage pits, the kinds of house, and 1 for a ring village. Planned
	// buildings count too.
	const auto isHouse = [](landgen::settlement::Building building) {
		return std::ranges::find(landgen::settlement::k_AllHouses, building) != landgen::settlement::k_AllHouses.end();
	};
	const auto countOf = [](const landgen::settlement::Town& town, landgen::settlement::Building building) {
		return std::ranges::count_if(town.buildings, [building](const auto& placed) { return placed.building == building; });
	};
	const auto town = [&isHouse, &countOf](const landgen::settlement::Town& entry, int neutral) {
		using landgen::settlement::Building;
		std::set<Building> kinds;
		for (const auto& placed : entry.buildings)
		{
			if (isHouse(placed.building))
			{
				kinds.insert(placed.building);
			}
		}
		const auto houses =
		    std::ranges::count_if(entry.buildings, [&isHouse](const auto& placed) { return isHouse(placed.building); });
		std::ostringstream text;
		text << '[' << entry.x << ',' << entry.z << ',' << static_cast<int>(entry.tribe) << ',' << neutral << ','
		     << entry.buildings.size() << ',' << houses << ',' << entry.fields.size() << ',' << entry.villagers.size() << ','
		     << entry.fishFarms.size() << ',' << countOf(entry, Building::Wonder) << ',' << countOf(entry, Building::Creche)
		     << ',' << countOf(entry, Building::StoragePit) << ',' << kinds.size() << ',' << (entry.ring ? 1 : 0) << ']';
		return text.str();
	};
	out << ",\"town_list\":[" << town(land.settlement.town, 0);
	for (const auto& other : land.otherPlayers)
	{
		out << ',' << town(other.town, 0);
	}
	for (const auto& entry : land.settlement.neutral)
	{
		out << ',' << town(entry, 1);
	}
	out << ']';
	// The circles of each town where no path is drawn, in the order of the town list: x, z and the radius in metres of
	// each building (15 m) and each field (12 m)
	const auto clear = [](const landgen::settlement::Town& entry) {
		std::ostringstream text;
		text << '[';
		bool first = true;
		for (const auto& building : entry.buildings)
		{
			text << (first ? "" : ",") << building.x << ',' << building.z << ",15";
			first = false;
		}
		for (const auto& field : entry.fields)
		{
			text << (first ? "" : ",") << field.x << ',' << field.z << ",12";
			first = false;
		}
		text << ']';
		return text.str();
	};
	// The buildings of each town, in the order of the town list: the kind, 1 for a planned building, x and z in metres,
	// and the turn in thousandths of a radian
	const auto buildings = [](const landgen::settlement::Town& entry) {
		std::ostringstream text;
		text << '[';
		bool first = true;
		for (const auto& building : entry.buildings)
		{
			text << (first ? "" : ",") << '[' << static_cast<int>(building.building) << ',' << (building.planned ? 1 : 0) << ','
			     << building.x << ',' << building.z << ',' << building.rotation << ']';
			first = false;
		}
		text << ']';
		return text.str();
	};
	out << ",\"town_buildings\":[" << buildings(land.settlement.town);
	for (const auto& other : land.otherPlayers)
	{
		out << ',' << buildings(other.town);
	}
	for (const auto& entry : land.settlement.neutral)
	{
		out << ',' << buildings(entry);
	}
	out << ']';
	out << ",\"town_clear\":[" << clear(land.settlement.town);
	for (const auto& other : land.otherPlayers)
	{
		out << ',' << clear(other.town);
	}
	for (const auto& entry : land.settlement.neutral)
	{
		out << ',' << clear(entry);
	}
	out << ']';
	// The time of each stage of the generator, in milliseconds
	out << ",\"times\":";
	WriteList(out, land.times, [](const landgen::StageTime& time) {
		std::ostringstream text;
		text << "[\"" << time.stage << "\"," << time.milliseconds << ']';
		return text.str();
	});
	out << ",\"mists\":";
	WriteList(out, land.mists, [](const landgen::cursed::Mist& mist) {
		std::ostringstream text;
		text << '[' << mist.x << ',' << mist.z << ',' << mist.altitude << ',' << mist.colour << ',' << mist.size << ','
		     << mist.edgeShrink << ']';
		return text.str();
	});
	// Each path: 1 when it has lanterns, then x and z in metres of each of its points
	out << ",\"footpaths\":" << land.paths.size() << ",\"path_list\":";
	WriteList(out, land.paths, [](const landgen::paths::Path& path) {
		std::ostringstream text;
		text << '[' << (path.lit ? 1 : 0);
		for (const auto& point : path.points)
		{
			text << ',' << point.x * 10.0f << ',' << point.z * 10.0f;
		}
		text << ']';
		return text.str();
	});
	// Each lantern: 0 for a street lantern or 1 for a country lantern, then x and z in metres
	out << ",\"lanterns\":";
	WriteList(out, land.lanterns, [](const landgen::paths::Lantern& lantern) {
		std::ostringstream text;
		text << '[' << static_cast<int>(lantern.kind) << ',' << lantern.x << ',' << lantern.z << ']';
		return text.str();
	});
	// The land of the story that the land is like (0 to 7), and each shrine: its stamp, then x and z in metres
	out << ",\"story_land\":" << static_cast<int>(land.formations.land) << ",\"shrines\":";
	WriteList(out, land.shrines.stamps, [](const landgen::shrines::Placed& shrine) {
		std::ostringstream text;
		text << '[' << static_cast<int>(shrine.stamp) << ',' << shrine.x << ',' << shrine.z << ']';
		return text.str();
	});
	out << "}\n";
}
} // namespace

TEST(LandgenDump, WritesTheLandOfEachSeedWhenTheEnvironmentAsksForIt)
{
	const auto folder = EnvironmentOf("OPENBLACK_LANDGEN_DUMP_DIR");
	if (folder.empty())
	{
		GTEST_SKIP() << "OPENBLACK_LANDGEN_DUMP_DIR is not set";
	}
	std::filesystem::create_directories(folder);
	// The stands of trees in hundredths of the usual stands, for the tree benchmarks
	const auto trees = EnvironmentOf("OPENBLACK_LANDGEN_TREES");
	const auto players = EnvironmentOf("OPENBLACK_LANDGEN_PLAYERS");
	// The type of the land in the order of landgen::landtypes::Type. Without it, the seed picks the type.
	const auto type = EnvironmentOf("OPENBLACK_LANDGEN_TYPE");
	for (const auto seed :
	     SeedsOf(EnvironmentOf("OPENBLACK_LANDGEN_SEEDS").empty() ? "1,7,42" : EnvironmentOf("OPENBLACK_LANDGEN_SEEDS")))
	{
		auto settings = generated_land::SettingsOf({.seed = seed,
		                                            .trees = trees.empty() ? 100 : static_cast<int32_t>(std::stoi(trees)),
		                                            .players = players.empty() ? 1 : static_cast<int32_t>(std::stoi(players)),
		                                            .landType = type.empty() ? -1 : static_cast<int32_t>(std::stoi(type)),
		                                            .archipelago = type.empty() ? 0 : 1});
		// A land with no bed under the paths, for a comparison with the land before the cut and the fill
		if (EnvironmentOf("OPENBLACK_LANDGEN_ROADS") == "0")
		{
			settings.roads.grade = false;
		}
		// Other values for the bed of the paths, for a comparison of the values: "name=value;name=value"
		std::stringstream roads(EnvironmentOf("OPENBLACK_LANDGEN_ROAD_VALUES"));
		std::string pair;
		while (std::getline(roads, pair, ';'))
		{
			const auto equals = pair.find('=');
			if (equals == std::string::npos)
			{
				continue;
			}
			const auto name = pair.substr(0, equals);
			const float value = std::stof(pair.substr(equals + 1));
			for (const auto& [key, field] : std::initializer_list<std::pair<const char*, float*>> {
			         {"halfWidth", &settings.roads.halfWidth},
			         {"cutSlope", &settings.roads.cutSlope},
			         {"fillSlope", &settings.roads.fillSlope},
			         {"taper", &settings.roads.taper},
			         {"steepestFace", &settings.roads.steepestFace},
			         {"farthestChange", &settings.roads.farthestChange},
			         {"pathSideWeight", &settings.paths.sideWeight},
			         {"pathSteepestSide", &settings.paths.steepestSide},
			         {"fixedTaper", &settings.roads.fixedTaper},
			         {"ringTaper", &settings.roads.ringTaper},
			         {"narrowSide", &settings.roads.narrowSide},
			         {"narrowEdge", &settings.roads.narrowEdge},
			         {"deepest", &settings.roads.deepest},
			         {"deepestBank", &settings.roads.deepestBank},
			         {"deepestCorner", &settings.roads.deepestCorner},
			         {"thinWall", &settings.roads.thinWall},
			         {"deepestWallCut", &settings.roads.deepestWallCut},
			         {"ringGrade", &settings.roads.ringGrade},
			         {"fixedGrade", &settings.roads.fixedGrade},
			         {"steepestGrade", &settings.roads.steepestGrade},
			         {"pathAvoidRadius", &settings.paths.avoidRadius},
			         {"pathSteepestCellRise", &settings.paths.steepestCellRise},
			         {"massifProfile", &settings.massifs.profile},
			         {"massifGullyDepth", &settings.massifs.gullyDepth},
			         {"massifBandLow", &settings.massifs.bandLow},
			         {"massifBandHigh", &settings.massifs.bandHigh},
			         {"massifFaceWidth", &settings.massifs.faceWidth},
			         {"massifFaceRise", &settings.massifs.faceRise},
			         {"massifSeaClearance", &settings.massifs.seaClearance},
			         {"massifMainShareLow", &settings.massifs.mainShareLow},
			         {"massifMainShareHigh", &settings.massifs.mainShareHigh},
			         {"massifSummitLow", &settings.massifs.summitLow},
			         {"massifSummitHigh", &settings.massifs.summitHigh},
			         {"massifSideShareLow", &settings.massifs.sideShareLow},
			         {"massifSideShareHigh", &settings.massifs.sideShareHigh},
			         {"massifPlateauGap", &settings.massifs.plateauGap},
			         {"massifPlateauLine", &settings.massifs.plateauLine},
			         {"massifBandNoise", &settings.massifs.bandNoise},
			         {"massifOutline", &settings.massifs.outline},
			         {"massifSpurWaves", &settings.massifs.spurWaves},
			         {"topHeight", &settings.topHeight},
			         {"faceSteepestLow", &settings.faces.steepestLow},
			         {"faceSteepestHigh", &settings.faces.steepestHigh},
			         {"heightKnee", &settings.heightKnee},
			         {"outlineNoise", &settings.base.outlineNoise},
			         {"coastLow", &settings.base.coastLow},
			         {"coastHigh", &settings.base.coastHigh},
			         {"deepestCove", &settings.base.deepestCove},
			         {"coveReach", &settings.base.coveReach},
			         {"strayLand", &settings.base.strayLand},
			         {"coveFrequency", &settings.base.coveFrequency},
			         {"cliffStart", &settings.shelf.cliffStart},
			         {"cliffFull", &settings.shelf.cliffFull},
			         {"bankLow", &settings.shelf.bankLow},
			         {"stripFrequency", &settings.shelf.stripFrequency},
			         {"beachAltitude", &settings.thresholds.beachAltitude},
			         {"bankHigh", &settings.shelf.bankHigh},
			         {"cliffRise", &settings.shelf.cliffRise},
			         {"cliffTopLow", &settings.shelf.cliffTopLow},
			         {"cliffTopHigh", &settings.shelf.cliffTopHigh},
			         {"cliffDepth", &settings.shelf.cliffDepth},
			         {"cliffBack", &settings.shelf.cliffBack},
			         {"cliffBasinReach", &settings.shelf.cliffBasinReach},
			         {"rollCalmAmount", &settings.roll.calmAmount},
			         {"rollRoughAmount", &settings.roll.roughAmount},
			         {"rollSeaStart", &settings.roll.seaStart},
			         {"rollSeaFull", &settings.roll.seaFull},
			         {"rollHighStart", &settings.roll.highStart},
			         {"rollHighEnd", &settings.roll.highEnd},
			         {"rollStepRise", &settings.roll.stepRise},
			         {"rollStepFace", &settings.roll.stepFace},
			         {"rollStepFaceRise", &settings.roll.stepFaceRise},
			         {"terraceFirstLow", &settings.terraces.firstLevelLow},
			         {"terraceFirstHigh", &settings.terraces.firstLevelHigh},
			         {"terraceSpacingLow", &settings.terraces.spacingLow},
			         {"terraceSpacingHigh", &settings.terraces.spacingHigh},
			         {"terraceLowKnee", &settings.terraces.lowKnee},
			         {"terraceKeepLow", &settings.terraces.keepLow}})
			{
				if (name == key)
				{
					*field = value;
				}
			}
			for (const auto& [key, field] :
			     std::initializer_list<std::pair<const char*, int*>> {{"massifCountLow", &settings.massifs.countLow},
			                                                          {"massifCountHigh", &settings.massifs.countHigh},
			                                                          {"massifSidePeaksLow", &settings.massifs.sidePeaksLow},
			                                                          {"massifSidePeaksHigh", &settings.massifs.sidePeaksHigh},
			                                                          {"massifTries", &settings.massifs.tries}})
			{
				if (name == key)
				{
					*field = static_cast<int>(value);
				}
			}
			if (name == "sinkThinLand")
			{
				settings.shelf.sinkThinLand = value != 0.0f;
			}
		}
		// A land with no fairy rings and no lone pillars, for a comparison with the land before them
		if (EnvironmentOf("OPENBLACK_LANDGEN_FORMATIONS") == "0")
		{
			settings.formations.ringsPerKm2 = 0.0f;
			settings.formations.pillarGroupsPerKm2 = 0.0f;
		}
		const auto land = landgen::Generate(settings);
		WriteLand(std::filesystem::path(folder) / ("seed" + std::to_string(seed) + ".json"), seed, land);
	}
}
