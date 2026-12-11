/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <map>
#include <vector>

#include <LNDFile.h>
#include <glm/common.hpp>
#include <gtest/gtest.h>

#include "3D/TempleMap.h"

using namespace openblack;

namespace
{
/// Land of a few blocks, each of its cells at an altitude and brightness, with the blocks from (2, 3) to (5, 7)
struct FakeLand
{
	uint8_t altitude {100};
	uint8_t luminosity {128};
	std::map<std::pair<int, int>, lnd::LNDCell> cells;

	[[nodiscard]] TempleMap::FindCell Finder()
	{
		return [this](glm::u16vec2 cell) -> const lnd::LNDCell* {
			const int blockX = cell.x / 16;
			const int blockZ = cell.y / 16;
			if (blockX < 2 || blockX > 5 || blockZ < 3 || blockZ > 7)
			{
				return nullptr;
			}
			auto& found = cells[{cell.x, cell.y}];
			found.altitude = altitude;
			found.luminosity = luminosity;
			return &found;
		};
	}
};
} // namespace

TEST(TempleMap, FramesTheIslandWithAnElevenUnitDiagonal)
{
	FakeLand land;
	TempleMap map;
	ASSERT_TRUE(map.Frame(land.Finder()));
	// 3 by 4 blocks between the first and last, so a scale of 11 / 5 a vertex
	EXPECT_FLOAT_EQ(map.GetWorldScale(), (11.0f / 5.0f) / 80.0f);
	// The middle of the blocks there are is at the room's centre
	const auto middle = map.ToMap(glm::vec2(4.0f, 5.5f) * 160.0f);
	EXPECT_NEAR(middle.x, 0.0f, 1e-4f);
	EXPECT_NEAR(middle.z, 0.0f, 1e-4f);
}

TEST(TempleMap, HasNoFrameWithoutLand)
{
	TempleMap map;
	EXPECT_FALSE(map.Frame([](glm::u16vec2) -> const lnd::LNDCell* { return nullptr; }));
	std::vector<OrientedTextVertex> triangles;
	map.Build([](glm::u16vec2) -> const lnd::LNDCell* { return nullptr; }, triangles);
	EXPECT_TRUE(triangles.empty());
}

TEST(TempleMap, DrawsTwoTrianglesAQuadOfEachBlock)
{
	FakeLand land;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	map.Build(land.Finder(), triangles);
	// 4 by 5 blocks of 2 by 2 quads
	EXPECT_EQ(triangles.size(), 4 * 5 * 4 * 2 * 3);

	// Land is grey by its brightness, opaque above the coast, and as high as the world scaled
	const auto& vertex = triangles[1];
	EXPECT_EQ(vertex.colour, 0xFF7F7F7Fu);
	EXPECT_NEAR(vertex.position.y, 100.0f * 0.67f * map.GetWorldScale(), 1e-5f);
	// Its texture spans the 32 blocks there can be
	EXPECT_EQ(vertex.uv * 64.0f, glm::round(vertex.uv * 64.0f));
}

TEST(TempleMap, FadesAtTheCoast)
{
	FakeLand land;
	land.altitude = 2;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	map.Build(land.Finder(), triangles);
	EXPECT_EQ(triangles[1].colour >> 24, 0xAAu);
}

TEST(TempleMap, MapsTheWorldBackAndForth)
{
	FakeLand land;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	map.Build(land.Finder(), triangles);
	const glm::vec2 world(700.0f, 900.0f);
	const auto onMap = map.ToMap(world);
	EXPECT_NEAR(onMap.y, 100.0f * 0.67f * map.GetWorldScale(), 1e-4f);
	const auto back = map.ToWorld(onMap);
	EXPECT_NEAR(back.x, world.x, 1e-2f);
	EXPECT_NEAR(back.y, world.y, 1e-2f);
}

TEST(TempleMap, ColoursMarkersByTheirPlayersLightened)
{
	// Player one's red, a quarter of the way to white
	EXPECT_EQ(TempleMap::MarkerColour(PlayerNames::PLAYER_ONE, 0), glm::u8vec3(0xFF, 0x46 + 0x2E, 0x46 + 0x2E));
	// The neutral player's black is white, as are the things of no player
	EXPECT_EQ(TempleMap::MarkerColour(PlayerNames::NEUTRAL, 0), glm::u8vec3(0xFF));
	EXPECT_EQ(TempleMap::MarkerColour(std::nullopt, 0), glm::u8vec3(0xFF));
}

TEST(TempleMap, SomeLandsGiveTheirComputerPlayersTheColoursOfOthers)
{
	// On the first land the second player takes the seventh colour, orange
	EXPECT_EQ(TempleMap::MarkerColour(PlayerNames::PLAYER_TWO, 1), glm::u8vec3(0xFF, 0xA2 + 0x17, 0x47 + 0x2E));
	EXPECT_EQ(TempleMap::MarkerColour(PlayerNames::PLAYER_TWO, 0), glm::u8vec3(0x47 + 0x2E, 0xFF, 0x54 + 0x2A));
	// The first player keeps its colour
	EXPECT_EQ(TempleMap::MarkerColour(PlayerNames::PLAYER_ONE, 1), glm::u8vec3(0xFF, 0x46 + 0x2E, 0x46 + 0x2E));
}

TEST(TempleMap, StandsMarkersOnTheCellOfTheirThings)
{
	FakeLand land;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	map.Build(land.Finder(), triangles);
	EXPECT_EQ(map.MarkerPosition(glm::vec2(705.0f, 909.9f)), map.ToMap(glm::vec2(700.0f, 900.0f)));
}

TEST(TempleMap, PutsTheInfluenceOnTheMapAtItsScale)
{
	FakeLand land;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	map.Build(land.Finder(), triangles);
	const auto placement = map.GetInfluencePlacement();
	// The world's origin goes to the map's point above it, which is off the land at sea level
	EXPECT_EQ(placement.offset, map.ToMap(glm::vec2(0.0f)));
	EXPECT_FLOAT_EQ(placement.scale, map.GetWorldScale());
	// A point of the land goes across the map as the map's own points do, and its height takes the same scale
	const glm::vec3 world(700.0f, 40.0f, 900.0f);
	const auto inRoom = placement.ToRoom(world);
	const auto onMap = map.ToMap(glm::vec2(world.x, world.z));
	EXPECT_NEAR(inRoom.x, onMap.x, 1e-4f);
	EXPECT_NEAR(inRoom.z, onMap.z, 1e-4f);
	EXPECT_NEAR(inRoom.y, placement.offset.y + (40.0f * map.GetWorldScale()), 1e-5f);
}

TEST(TempleMap, TakesItsHeightsFromTheHeightField)
{
	// A high land: each corner has 1800 units of height, more than its altitude byte can hold
	FakeLand land;
	land.altitude = 2;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	const TempleMap::HeightUnits field = [](const lnd::LNDCell&, glm::u16vec2) -> uint16_t { return 1800; };
	map.Build(land.Finder(), triangles, field);
	EXPECT_NEAR(triangles[1].position.y, 1800.0f * 0.67f * map.GetWorldScale(), 1e-4f);
	// The coast still fades by the altitude of the cell
	EXPECT_EQ(triangles[1].colour >> 24, 0xAAu);
	// A point of the world stands on the map at the height of the field
	EXPECT_NEAR(map.ToMap(glm::vec2(700.0f, 900.0f)).y, 1800.0f * 0.67f * map.GetWorldScale(), 1e-4f);
}

TEST(TempleMap, GivesTheHeightFieldTheCellAndCornerOfEachVertex)
{
	FakeLand land;
	TempleMap map;
	map.Frame(land.Finder());
	std::vector<OrientedTextVertex> triangles;
	// Each corner is as high as its x cell coordinate, to find which corner the map asks for
	const TempleMap::HeightUnits field = [](const lnd::LNDCell& cell, glm::u16vec2 corner) -> uint16_t {
		EXPECT_EQ(cell.altitude, 100);
		return corner.x;
	};
	map.Build(land.Finder(), triangles, field);
	const auto scale = 0.67f * map.GetWorldScale();
	EXPECT_NEAR(map.ToMap(glm::vec2(640.0f, 900.0f)).y, 64.0f * scale, 1e-4f);
	EXPECT_NEAR(map.ToMap(glm::vec2(720.0f, 900.0f)).y, 72.0f * scale, 1e-4f);
}

TEST(TempleMap, AStoryLandGivesTheSameMapThroughTheHeightField)
{
	// A land of the story has no height field: the height of each corner is the altitude of its cell
	FakeLand land;
	TempleMap byAltitude;
	TempleMap byField;
	byAltitude.Frame(land.Finder());
	byField.Frame(land.Finder());
	std::vector<OrientedTextVertex> fromAltitude;
	std::vector<OrientedTextVertex> fromField;
	byAltitude.Build(land.Finder(), fromAltitude);
	byField.Build(land.Finder(), fromField, [](const lnd::LNDCell& cell, glm::u16vec2) -> uint16_t { return cell.altitude; });
	ASSERT_EQ(fromAltitude.size(), fromField.size());
	for (size_t i = 0; i < fromAltitude.size(); ++i)
	{
		EXPECT_EQ(fromAltitude[i].position, fromField[i].position);
		EXPECT_EQ(fromAltitude[i].colour, fromField[i].colour);
		EXPECT_EQ(fromAltitude[i].uv, fromField[i].uv);
	}
}

TEST(TempleMap, TheGlowUnderAMarkerIsAWarmGrey)
{
	// The game keeps the colour of the glow in the order blue, green, red. Thus its red is the largest part.
	EXPECT_EQ(TempleMap::k_MarkerGlowColour, glm::u8vec3(0x7C, 0x6E, 0x61));
	EXPECT_GT(TempleMap::k_MarkerGlowColour.r, TempleMap::k_MarkerGlowColour.b);
}
