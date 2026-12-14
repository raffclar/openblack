/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <limits>
#include <span>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "Common/IntegerSteps.h"
#include "landgen/Chamfer.h"
#include "landgen/Generator.h"
#include "landgen/RoadBed.h"

using namespace openblack::landgen;
using openblack::landgen::roads::BedOf;
using openblack::landgen::roads::CutThinWalls;
using openblack::landgen::roads::Grade;
using openblack::landgen::roads::Ground;
using openblack::landgen::roads::Profile;

namespace
{
constexpr int k_Side = 48;
constexpr float k_Corner = 10.0f;

/// The largest grade between two samples next to each other
float SteepestOf(const std::vector<float>& profile, float step)
{
	float steepest = 0.0f;
	for (size_t i = 1; i < profile.size(); ++i)
	{
		steepest = std::max(steepest, std::fabs(profile[i] - profile[i - 1]) / step);
	}
	return steepest;
}

/// The largest change of grade from one sample to the next
float LargestBendOf(const std::vector<float>& profile, float step)
{
	float largest = 0.0f;
	for (size_t i = 2; i < profile.size(); ++i)
	{
		const float before = (profile[i - 1] - profile[i - 2]) / step;
		const float after = (profile[i] - profile[i - 1]) / step;
		largest = std::max(largest, std::fabs(after - before));
	}
	return largest;
}

/// A land that slopes across the z axis: the height grows with z by the rise over the run
struct SideSlope
{
	Grid<float> metres {k_Side, 0.0f};
	Grid<uint8_t> fixed {k_Side, 0};
	Grid<float> lowest {k_Side, -1000.0f};

	explicit SideSlope(float slope)
	{
		for (int x = 0; x < k_Side; ++x)
		{
			for (int z = 0; z < k_Side; ++z)
			{
				metres.At(x, z) = 100.0f + (slope * k_Corner * static_cast<float>(z - (openblack::WholeQuotient(k_Side, 2))));
			}
		}
	}

	[[nodiscard]] Ground GroundOf() const { return {.metres = metres, .fixed = fixed, .lowest = lowest}; }
};

/// A straight path along the x axis, with its drawn middle on the row z = k_Side / 2
paths::Path StraightPath()
{
	paths::Path path {.link = {.from = 0, .to = 1}, .points = {}};
	for (int x = 2; x < k_Side - 2; ++x)
	{
		path.points.push_back(
		    {.x = static_cast<float>(x) - 0.5f, .z = static_cast<float>(openblack::WholeQuotient(k_Side, 2)) - 0.5f});
	}
	return path;
}

/// The largest slope between two corners next to each other along an axis
float SteepestCornerOf(const Grid<float>& metres)
{
	float steepest = 0.0f;
	for (int x = 0; x + 1 < metres.side; ++x)
	{
		for (int z = 0; z + 1 < metres.side; ++z)
		{
			steepest = std::max(steepest, std::fabs(metres.At(x + 1, z) - metres.At(x, z)) / k_Corner);
			steepest = std::max(steepest, std::fabs(metres.At(x, z + 1) - metres.At(x, z)) / k_Corner);
		}
	}
	return steepest;
}
} // namespace

TEST(LandgenRoadBed, TheProfileKeepsAnEvenClimb)
{
	const roads::Settings settings;
	std::vector<float> land;
	land.reserve(200);
	for (int i = 0; i < 200; ++i)
	{
		land.push_back(0.1f * settings.step * static_cast<float>(i));
	}
	const auto bed = Profile(land, {}, settings);
	ASSERT_EQ(bed.size(), land.size());
	for (size_t i = 0; i < land.size(); ++i)
	{
		EXPECT_NEAR(bed[i], land[i], 0.01f) << i;
	}
}

TEST(LandgenRoadBed, TheProfileSmoothsAStepAndKeepsTheEnds)
{
	const roads::Settings settings;
	// Flat ground, a rise of 12 m over one sample, then flat ground
	std::vector<float> land(120, 0.0f);
	std::fill(land.begin() + 60, land.end(), 12.0f);
	const auto bed = Profile(land, {}, settings);
	EXPECT_EQ(bed.front(), land.front());
	EXPECT_EQ(bed.back(), land.back());
	const float landSteepest = SteepestOf(land, settings.step);
	const float bedSteepest = SteepestOf(bed, settings.step);
	EXPECT_LE(bedSteepest, settings.steepestGrade + 0.001f);
	EXPECT_LT(bedSteepest, landSteepest / 5.0f);
	EXPECT_LT(LargestBendOf(bed, settings.step), LargestBendOf(land, settings.step) / 10.0f);
	// The bed climbs as the land does
	EXPECT_NEAR(bed[20], 0.0f, 0.01f);
	EXPECT_NEAR(bed[100], 12.0f, 0.01f);
}

TEST(LandgenRoadBed, TheProfileRemovesBumpsButFollowsTheLand)
{
	const roads::Settings settings;
	std::vector<float> land;
	land.reserve(200);
	for (int i = 0; i < 200; ++i)
	{
		// A slow climb with a bump of 2 m up and down on every fourth sample
		land.push_back((0.05f * settings.step * static_cast<float>(i)) + ((i % 4) == 0 ? 2.0f : 0.0f));
	}
	const auto bed = Profile(land, {}, settings);
	EXPECT_LT(LargestBendOf(bed, settings.step), LargestBendOf(land, settings.step) / 4.0f);
	for (size_t i = 0; i < land.size(); ++i)
	{
		EXPECT_LE(std::fabs(bed[i] - land[i]), 2.5f) << i;
	}
}

TEST(LandgenRoadBed, TheProfileStaysAtTheLandAtAFixedSample)
{
	const roads::Settings settings;
	std::vector<float> land(100, 10.0f);
	std::vector<uint8_t> fixed(100, 0);
	// A river bed 4 m below the land in the middle of the path
	land[50] = 6.0f;
	fixed[50] = 1;
	const auto bed = Profile(land, fixed, settings);
	EXPECT_EQ(bed[50], 6.0f);
	// The bed goes down to the river and comes back up with no step steeper than the fixed grade
	EXPECT_LE(SteepestOf(bed, settings.step), settings.fixedGrade + 0.001f);
	EXPECT_NEAR(bed[10], 10.0f, 0.01f);
}

TEST(LandgenRoadBed, TheProfileOfASteepClimbStaysNearTheLand)
{
	const roads::Settings settings;
	std::vector<float> land;
	land.reserve(200);
	for (int i = 0; i < 200; ++i)
	{
		land.push_back(0.6f * settings.step * static_cast<float>(i));
	}
	const auto bed = Profile(land, {}, settings);
	for (size_t i = 0; i < land.size(); ++i)
	{
		EXPECT_LE(std::fabs(bed[i] - land[i]), settings.deepest + 0.001f) << i;
	}
}

TEST(LandgenRoadBed, TheBedIsLevelAcrossThePathAndTheBanksHaveTheFixedSlope)
{
	const roads::Settings settings;
	// The land slopes across the path less steeply than the bank
	const SideSlope land(0.3f);
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto bed = BedOf(std::span(&path, 1), ground, settings);
	const auto graded = Grade(bed, ground, settings);
	const int middle = k_Side / 2;
	const int x = k_Side / 2;
	// The corners on each side of the middle are level with it
	EXPECT_TRUE(bed.covered.At(x, middle) != 0);
	EXPECT_TRUE(bed.covered.At(x, middle - 1) != 0);
	EXPECT_TRUE(bed.covered.At(x, middle + 1) != 0);
	EXPECT_NEAR(graded.At(x, middle - 1), graded.At(x, middle), 0.01f);
	EXPECT_NEAR(graded.At(x, middle + 1), graded.At(x, middle), 0.01f);
	EXPECT_NEAR(graded.At(x, middle), land.metres.At(x, middle), 0.01f);
	// The bank cuts into the land on the high side and fills on the low side, at the slope of the bank
	EXPECT_LT(graded.At(x, middle + 2), land.metres.At(x, middle + 2));
	EXPECT_GT(graded.At(x, middle - 2), land.metres.At(x, middle - 2));
	EXPECT_NEAR(graded.At(x, middle + 2) - graded.At(x, middle + 1), settings.cutSlope * k_Corner, 0.01f);
	EXPECT_NEAR(graded.At(x, middle - 1) - graded.At(x, middle - 2), settings.cutSlope * k_Corner, 0.01f);
	// The bank meets the land, and the land beyond it does not change
	for (int z = 0; z < k_Side; ++z)
	{
		if (std::abs(z - middle) >= 6)
		{
			EXPECT_EQ(graded.At(x, z), land.metres.At(x, z)) << z;
		}
	}
	EXPECT_LE(SteepestCornerOf(graded), settings.cutSlope + 0.001f);
}

TEST(LandgenRoadBed, ABankOnACliffIsNoSteeperThanTheSteepestFaceAndStopsNearTheBed)
{
	const roads::Settings settings;
	// The land slopes across the path more steeply than the bank, as a cliff does
	constexpr float k_Slope = 1.2f;
	const SideSlope land(k_Slope);
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto graded = Grade(BedOf(std::span(&path, 1), ground, settings), ground, settings);
	const int middle = k_Side / 2;
	const int x = k_Side / 2;
	EXPECT_NEAR(graded.At(x, middle + 1), graded.At(x, middle), 0.01f);
	// The bank cuts and fills the cliff next to the bed
	EXPECT_LT(graded.At(x, middle + 2), land.metres.At(x, middle + 2));
	EXPECT_GT(graded.At(x, middle - 2), land.metres.At(x, middle - 2));
	// On a cliff, the change to the land becomes less as fast as the steepest face lets it, so that it stops soon
	const float edge = std::fabs(graded.At(x, middle + 1) - land.metres.At(x, middle + 1));
	const int farthest = 1 + static_cast<int>(std::ceil(edge / ((settings.steepestFace - k_Slope) * k_Corner)));
	for (int z = 0; z < k_Side; ++z)
	{
		if (std::abs(z - middle) > farthest)
		{
			EXPECT_EQ(graded.At(x, z), land.metres.At(x, z)) << z;
		}
	}
	// No step between two corners is vertical: the ground is never steeper than the steepest face
	EXPECT_LE(SteepestCornerOf(graded), settings.steepestFace + 0.001f);
}

TEST(LandgenRoadBed, ABankOnACliffSteeperThanTheSteepestFaceStopsAtTheTaper)
{
	const roads::Settings settings;
	constexpr float k_Slope = 2.5f;
	const SideSlope land(k_Slope);
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto graded = Grade(BedOf(std::span(&path, 1), ground, settings), ground, settings);
	// The ground is never steeper than the land by more than the taper
	EXPECT_LE(SteepestCornerOf(graded), k_Slope + settings.taper + 0.001f);
}

TEST(LandgenRoadBed, NoChangeIsFartherFromTheBedThanTheFarthestChange)
{
	// A side slope a little less steep than a cliff, where the change to the land becomes less slowly
	const SideSlope land(0.6f);
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const int middle = k_Side / 2;
	const auto farthestOf = [&](const roads::Settings& settings) {
		const auto graded = Grade(BedOf(std::span(&path, 1), ground, settings), ground, settings);
		int farthest = 0;
		for (int z = 0; z < k_Side; ++z)
		{
			if (graded.At(middle, z) != land.metres.At(middle, z))
			{
				farthest = std::max(farthest, std::abs(z - middle));
			}
		}
		return farthest;
	};
	roads::Settings near;
	near.farthestChange = 20.0f;
	// The bed is one corner on each side of the middle of the path, and the change stops two corners from the bed
	EXPECT_LE(farthestOf(near), 1 + 2);
	EXPECT_GT(farthestOf(roads::Settings {}), 1 + 2);
}

TEST(LandgenRoadBed, APathAtTheFootOfACliffDoesNotCutTheCliff)
{
	const roads::Settings settings;
	SideSlope land(0.0f);
	const int middle = k_Side / 2;
	// A cliff of 80 m starts on the row next to the middle of the path
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = middle + 1; z < k_Side; ++z)
		{
			land.metres.At(x, z) = 180.0f;
		}
	}
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto bed = BedOf(std::span(&path, 1), ground, settings);
	const auto graded = Grade(bed, ground, settings);
	EXPECT_EQ(bed.covered.At(middle, middle + 1), 0);
	EXPECT_EQ(graded.values, land.metres.values);
}

TEST(LandgenRoadBed, TheLandOfAThinHumpIsCutAndAWideHillStays)
{
	const roads::Settings settings;
	// Flat land at 100 m with a hump of 3 samples (15 m) at 140 m and a hill of 20 samples (100 m) at 110 m
	std::vector<float> land(60, 100.0f);
	for (size_t i = 10; i < 13; ++i)
	{
		land[i] = 140.0f;
	}
	for (size_t i = 30; i < 50; ++i)
	{
		land[i] = 110.0f;
	}
	const std::vector<uint8_t> fixed(land.size(), 0);
	const auto cut = CutThinWalls(land, fixed, settings);
	// The cut goes no deeper than the deepest cut of a wall
	EXPECT_FLOAT_EQ(cut[11], 140.0f - settings.deepestWallCut);
	EXPECT_FLOAT_EQ(cut[5], 100.0f);
	EXPECT_FLOAT_EQ(cut[40], 110.0f);
	// A fixed sample keeps its land
	auto ring = fixed;
	ring[11] = roads::k_Ring;
	EXPECT_FLOAT_EQ(CutThinWalls(land, ring, settings)[11], 140.0f);
}

TEST(LandgenRoadBed, ThePathCutsThroughAThinWallOfRockAndDoesNotFillTheLandNearIt)
{
	const roads::Settings settings;
	SideSlope land(0.0f);
	const int middle = k_Side / 2;
	// A wall of rock two corners thick and 15 m high across the path
	for (int z = 0; z < k_Side; ++z)
	{
		land.metres.At(20, z) = 115.0f;
		land.metres.At(21, z) = 115.0f;
	}
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto graded = Grade(BedOf(std::span(&path, 1), ground, settings), ground, settings);
	// The bed goes through the wall at the height of the land on each side
	EXPECT_NEAR(graded.At(20, middle), 100.0f, 0.5f);
	EXPECT_NEAR(graded.At(21, middle), 100.0f, 0.5f);
	// No corner is filled above the land
	for (size_t i = 0; i < graded.values.size(); ++i)
	{
		EXPECT_LE(graded.values[i], land.metres.values[i] + 0.01f);
	}
}

TEST(LandgenRoadBed, FixedCornersAndTheLowestHeightStayAsTheyAre)
{
	const roads::Settings settings;
	SideSlope land(0.3f);
	const int middle = k_Side / 2;
	// A river across the path, and a sea floor that no cut goes below on the low side
	for (int z = 0; z < k_Side; ++z)
	{
		land.fixed.At(20, z) = 1;
		land.fixed.At(21, z) = 1;
	}
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			land.lowest.At(x, z) = land.metres.At(x, middle + 2) + 1.0f;
		}
	}
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto bed = BedOf(std::span(&path, 1), ground, settings);
	const auto graded = Grade(bed, ground, settings);
	for (int z = 0; z < k_Side; ++z)
	{
		EXPECT_EQ(graded.At(20, z), land.metres.At(20, z));
		EXPECT_EQ(graded.At(21, z), land.metres.At(21, z));
		EXPECT_EQ(bed.covered.At(20, z), 0);
	}
	for (int x = 0; x < k_Side; ++x)
	{
		// The cut on the high side stops at the lowest height
		EXPECT_GE(graded.At(x, middle + 3), std::min(land.metres.At(x, middle + 3), land.lowest.At(x, middle + 3)));
	}
}

TEST(LandgenRoadBed, NoPathChangesNothing)
{
	const roads::Settings settings;
	const SideSlope land(0.5f);
	const auto ground = land.GroundOf();
	const auto graded = Grade(BedOf({}, ground, settings), ground, settings);
	EXPECT_EQ(graded.values, land.metres.values);
}

TEST(LandgenRoadBed, AGeneratedLandCutsAndFillsTheBedsOfItsPathsAndMakesNoNewCliff)
{
	openblack::landgen::Settings settings;
	settings.seed = 7;
	const auto graded = Generate(settings);
	settings.roads.grade = false;
	const auto flat = Generate(settings);
	ASSERT_EQ(graded.paths.size(), flat.paths.size());
	ASSERT_EQ(graded.cells.values.size(), flat.cells.values.size());
	const int side = graded.cells.side;

	// Each change is near a path, and no water changes. No change is farther from the bed than the farthest change.
	constexpr int k_Reach = 15;
	Grid<uint8_t> nearPath(side, 0);
	for (const auto& path : graded.paths)
	{
		for (const auto& point : path.points)
		{
			const int px = static_cast<int>(point.x);
			const int pz = static_cast<int>(point.z);
			for (int x = px - k_Reach; x <= px + k_Reach; ++x)
			{
				for (int z = pz - k_Reach; z <= pz + k_Reach; ++z)
				{
					if (nearPath.Contains(x, z))
					{
						nearPath.At(x, z) = 1;
					}
				}
			}
		}
	}
	size_t changed = 0;
	const auto metres = [&](const GeneratedLand& land, int x, int z) {
		return static_cast<float>(land.heightUnits.At(x, z)) * k_MetresPerUnit;
	};
	const auto slope = [&](const GeneratedLand& land, int x, int z) {
		const float gx = (metres(land, x + 1, z) - metres(land, x - 1, z)) / (2.0f * k_Corner);
		const float gz = (metres(land, x, z + 1) - metres(land, x, z - 1)) / (2.0f * k_Corner);
		return std::sqrt((gx * gx) + (gz * gz));
	};
	size_t newCliffs = 0;
	for (int x = 1; x + 1 < side; ++x)
	{
		for (int z = 1; z + 1 < side; ++z)
		{
			const auto& after = graded.cells.At(x, z);
			const auto& before = flat.cells.At(x, z);
			EXPECT_EQ(after.properties.hasWater, before.properties.hasWater);
			if (graded.heightUnits.At(x, z) != flat.heightUnits.At(x, z))
			{
				++changed;
				EXPECT_NE(nearPath.At(x, z), 0) << x << " " << z;
			}
			if (slope(graded, x, z) >= 0.8391f && slope(flat, x, z) < 0.8391f)
			{
				++newCliffs;
			}
		}
	}
	EXPECT_GT(changed, 100u);
	EXPECT_EQ(newCliffs, 0u);
}

TEST(LandgenRoadBed, ABedBesideAShoreIsLevel)
{
	const roads::Settings settings;
	SideSlope land(0.5f);
	const int middle = k_Side / 2;
	// The water of a lake starts two corners from the middle of the path, on the low side
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z <= middle - 2; ++z)
		{
			land.fixed.At(x, z) = roads::k_Fixed;
		}
	}
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto bed = BedOf(std::span(&path, 1), ground, settings);
	const auto graded = Grade(bed, ground, settings);
	for (int x = 12; x < k_Side - 12; ++x)
	{
		ASSERT_NE(bed.covered.At(x, middle - 1), 0);
		EXPECT_FLOAT_EQ(graded.At(x, middle - 1), bed.height.At(x, middle - 1));
		EXPECT_NEAR(graded.At(x, middle - 1), graded.At(x, middle), 0.01f);
		EXPECT_EQ(graded.At(x, middle - 2), land.metres.At(x, middle - 2));
	}
}

TEST(LandgenRoadBed, ASecondPathKeepsTheBedOfTheFirstPathWhereTheyMeet)
{
	const roads::Settings settings;
	const SideSlope land(0.1f);
	const int middle = k_Side / 2;
	// The second path climbs the slope and meets the first path at its middle
	paths::Path second {.link = {.from = 1, .to = 2}, .points = {}};
	for (int z = 4; z <= middle; ++z)
	{
		second.points.push_back({.x = static_cast<float>(middle) - 0.5f, .z = static_cast<float>(z) - 0.5f});
	}
	const std::array<paths::Path, 1> first {StraightPath()};
	const std::array<paths::Path, 2> both {StraightPath(), second};
	const auto ground = land.GroundOf();
	const auto alone = BedOf(first, ground, settings);
	const auto joined = BedOf(both, ground, settings);
	for (size_t i = 0; i < alone.covered.values.size(); ++i)
	{
		if (alone.covered.values[i] != 0)
		{
			EXPECT_EQ(joined.height.values[i], alone.height.values[i]);
		}
	}
	// The second bed comes to the first bed with no step
	EXPECT_NEAR(joined.height.At(middle, middle - 3), alone.height.At(middle, middle - 1), 0.2f * k_Corner * 2.0f + 0.01f);
}

TEST(LandgenRoadBed, TheBedLeavesARingWithTheGradeOfTheBed)
{
	// The bed can go deep enough to keep the grade of the bed for the first 40 m of the climb
	roads::Settings settings;
	settings.deepest = 10.0f;
	std::vector<float> land(100, 10.0f);
	std::vector<uint8_t> fixed(100, 0);
	// The ring of a town on flat ground, then a climb of 2 in 5 away from the town to a flat top
	for (size_t i = 0; i < land.size(); ++i)
	{
		fixed[i] = i < 20 ? roads::k_Ring : 0;
		const auto climb = static_cast<float>(std::clamp<size_t>(i, 19, 60) - 19);
		land[i] = 10.0f + (0.4f * settings.step * climb);
	}
	const auto bed = Profile(land, fixed, settings);
	EXPECT_EQ(bed[19], land[19]);
	// For the first 40 m out of the ring, no step of the bed is steeper than the grade of the bed
	const std::vector<float> first(bed.begin() + 19, bed.begin() + 28);
	EXPECT_LE(SteepestOf(first, settings.step), settings.ringGrade + 0.001f);
	// A fixed sample of another kind lets the bed come back more steeply
	auto river = fixed;
	std::ranges::replace(river, roads::k_Ring, roads::k_Fixed);
	const auto other = Profile(land, river, settings);
	const std::vector<float> otherFirst(other.begin() + 19, other.begin() + 28);
	EXPECT_GT(SteepestOf(otherFirst, settings.step), settings.ringGrade + 0.01f);
}

TEST(LandgenRoadBed, TheChangeNextToARingIsAShortBlend)
{
	// A climb of 1 in 2 along the path, from the ring of a town at the low end to a flat top
	Grid<float> metres(k_Side, 0.0f);
	Grid<uint8_t> fixed(k_Side, 0);
	const Grid<float> lowest(k_Side, -1000.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			metres.At(x, z) = 0.5f * k_Corner * static_cast<float>(std::min(x, 22));
			fixed.At(x, z) = x <= 10 ? roads::k_Ring : 0;
		}
	}
	const Ground ground {.metres = metres, .fixed = fixed, .lowest = lowest};
	const std::array<paths::Path, 1> paths {StraightPath()};
	roads::Settings settings;
	const auto graded = Grade(BedOf(paths, ground, settings), ground, settings);
	const int middle = k_Side / 2;
	// Two corners from the ring, the cut is deeper than the taper lets it be, and no deeper than the ring taper
	const float cut = metres.At(12, middle) - graded.At(12, middle);
	EXPECT_GT(cut, (settings.taper * k_Corner * 2.0f) + 0.5f);
	EXPECT_LE(cut, (settings.ringTaper * k_Corner * 2.0f) + 0.001f);
	EXPECT_EQ(graded.At(10, middle), metres.At(10, middle));
	settings.ringTaper = settings.taper;
	const auto tapered = Grade(BedOf(paths, ground, settings), ground, settings);
	EXPECT_LE(metres.At(12, middle) - tapered.At(12, middle), (settings.taper * k_Corner * 2.0f) + 0.001f);
}

TEST(LandgenRoadBed, TheBedIsLevelOverTheFullWidthOfAPathOnTheCornerLines)
{
	const roads::Settings settings;
	const SideSlope land(0.25f);
	// A generated path has its points on the corners. Its drawn middle is then half a corner from the corners.
	paths::Path path {.link = {.from = 0, .to = 1}, .points = {}};
	const int middle = k_Side / 2;
	for (int x = 2; x < k_Side - 2; ++x)
	{
		path.points.push_back({.x = static_cast<float>(x), .z = static_cast<float>(middle)});
	}
	const auto ground = land.GroundOf();
	const auto bed = BedOf(std::span(&path, 1), ground, settings);
	const auto graded = Grade(bed, ground, settings);
	const int x = k_Side / 2;
	// Four corners across the path are level: the two corners of the drawn path and one more corner on each side
	for (int z = middle - 1; z <= middle + 2; ++z)
	{
		EXPECT_NE(bed.covered.At(x, z), 0) << z;
		EXPECT_NEAR(graded.At(x, z), graded.At(x, middle), 0.01f) << z;
	}
	// The banks have the fixed slope next to the bed
	EXPECT_NEAR(graded.At(x, middle + 3) - graded.At(x, middle + 2), settings.cutSlope * k_Corner, 0.01f);
	EXPECT_NEAR(graded.At(x, middle - 1) - graded.At(x, middle - 2), settings.fillSlope * k_Corner, 0.01f);
}

TEST(LandgenRoadBed, InAValleyTheBedMovesAwayFromTheSteepSide)
{
	roads::Settings settings;
	const int middle = k_Side / 2;
	// A valley: a gentle side at 1 in 10 and a steep side at 7 in 10, which is too steep for the bank
	Grid<float> metres(k_Side, 0.0f);
	const Grid<uint8_t> fixed(k_Side, 0);
	const Grid<float> lowest(k_Side, -1000.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			const float run = static_cast<float>(z - middle) * k_Corner;
			metres.At(x, z) = 100.0f + (z < middle ? -0.1f * run : 0.7f * run);
		}
	}
	const Ground ground {.metres = metres, .fixed = fixed, .lowest = lowest};
	const auto path = StraightPath();
	const auto bed = BedOf(std::span(&path, 1), ground, settings);
	const auto graded = Grade(bed, ground, settings);
	const int x = k_Side / 2;
	// The bed covers the gentle side and is level there. The steep side keeps nearly its height.
	EXPECT_EQ(bed.covered.At(x, middle + 1), 0);
	EXPECT_NE(bed.covered.At(x, middle - 2), 0);
	EXPECT_NEAR(graded.At(x, middle - 2), graded.At(x, middle), 0.01f);
	EXPECT_NEAR(graded.At(x, middle - 1), graded.At(x, middle), 0.01f);
	EXPECT_LE(std::fabs(graded.At(x, middle + 1) - metres.At(x, middle + 1)), 1.5f);

	// When the bed does not move, it cuts deeply into the steep side
	settings.narrowSide = 10.0f;
	settings.cliffSlope = 10.0f;
	const auto still = BedOf(std::span(&path, 1), ground, settings);
	EXPECT_NE(still.covered.At(x, middle + 1), 0);
	EXPECT_GT(metres.At(x, middle + 1) - Grade(still, ground, settings).At(x, middle + 1), 4.0f);
}

TEST(LandgenRoadBed, TheBanksOnASideSteeperThanTheBankMakeNoNewCliff)
{
	const roads::Settings settings;
	// The land is steeper than the bank, but less steep than a cliff
	const SideSlope land(0.6f);
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto graded = Grade(BedOf(std::span(&path, 1), ground, settings), ground, settings);
	const int middle = k_Side / 2;
	const int x = k_Side / 2;
	EXPECT_NEAR(graded.At(x, middle + 1), graded.At(x, middle), 0.01f);
	EXPECT_NEAR(graded.At(x, middle - 1), graded.At(x, middle), 0.01f);
	// The cut and the fill go on until they meet the land
	EXPECT_LT(graded.At(x, middle + 3), land.metres.At(x, middle + 3));
	EXPECT_GT(graded.At(x, middle - 3), land.metres.At(x, middle - 3));
	EXPECT_EQ(graded.At(x, 2), land.metres.At(x, 2));
	EXPECT_EQ(graded.At(x, k_Side - 3), land.metres.At(x, k_Side - 3));
	// No slope between two corners next to each other is as steep as a cliff
	EXPECT_LT(SteepestCornerOf(graded), settings.cliffSlope);
}

TEST(LandgenRoadBed, ALowCliffNextToThePathGetsABankOfTheFixedSlope)
{
	const roads::Settings settings;
	SideSlope land(0.0f);
	const int middle = k_Side / 2;
	// A cliff of 15 m starts two rows from the middle of the path, with flat ground on its top
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = middle + 2; z < k_Side; ++z)
		{
			land.metres.At(x, z) = 115.0f;
		}
	}
	const auto path = StraightPath();
	const auto ground = land.GroundOf();
	const auto graded = Grade(BedOf(std::span(&path, 1), ground, settings), ground, settings);
	const int x = k_Side / 2;
	// The bank rises from the foot of the cliff with the fixed slope until it meets the top of the cliff
	EXPECT_NEAR(graded.At(x, middle + 1), 100.0f, 0.01f);
	for (int z = middle + 2; z <= middle + 4; ++z)
	{
		EXPECT_NEAR(graded.At(x, z) - graded.At(x, z - 1), settings.cutSlope * k_Corner, 0.01f) << z;
	}
	EXPECT_EQ(graded.At(x, middle + 5), 115.0f);
	EXPECT_LE(SteepestCornerOf(graded), settings.cutSlope + 0.001f);

	// A cliff higher than the deepest bank keeps its face
	SideSlope high(0.0f);
	for (int gx = 0; gx < k_Side; ++gx)
	{
		for (int z = middle + 2; z < k_Side; ++z)
		{
			high.metres.At(gx, z) = 160.0f;
		}
	}
	const auto highGround = high.GroundOf();
	const auto kept = Grade(BedOf(std::span(&path, 1), highGround, settings), highGround, settings);
	EXPECT_EQ(kept.At(x, middle + 3), 160.0f);
}

TEST(LandgenRoadBed, AFillAcrossAValleyKeepsTheWayOfTheWaterOpen)
{
	// A valley along x falls to the edge at x = 0. A fill across the valley at x = 20 holds the water behind it.
	Grid<float> before(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			before.At(x, z) = 20.0f + static_cast<float>(x) * 0.2f + std::fabs(static_cast<float>(z - 24)) * 2.0f;
		}
	}
	EXPECT_TRUE(roads::Dams(before, before).empty());
	auto after = before;
	for (int z = 20; z <= 28; ++z)
	{
		after.At(20, z) = 40.0f;
	}
	const auto dams = roads::Dams(before, after);
	ASSERT_FALSE(dams.empty());
	// The spill of the land before the change, found one time, gives the same corners
	EXPECT_EQ(roads::Dams(before, roads::SpillOf(before), after), dams);
	// The corners are on the fill, and the floor of the valley is one of them
	EXPECT_TRUE(std::ranges::all_of(dams, [&](size_t corner) { return before.XOf(corner) == 20; }));
	EXPECT_TRUE(std::ranges::any_of(dams, [&](size_t corner) { return before.ZOf(corner) == 24; }));
	// With those corners at the land, the fill holds no water
	for (const auto corner : dams)
	{
		after.values[corner] = before.values[corner];
	}
	EXPECT_TRUE(roads::Dams(before, after).empty());
}

TEST(LandgenRoadBed, ACutThatMakesAHollowKeepsTheLand)
{
	// A slope that falls to the edge at x = 0. A cut makes a hollow in the middle of it.
	Grid<float> before(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			before.At(x, z) = 20.0f + static_cast<float>(x);
		}
	}
	auto after = before;
	for (int x = 22; x <= 26; ++x)
	{
		for (int z = 22; z <= 26; ++z)
		{
			after.At(x, z) = 10.0f;
		}
	}
	const auto dams = roads::Dams(before, after);
	EXPECT_EQ(dams.size(), 25u);
}

TEST(LandgenRoadBed, ACutIntoAPitKeepsTheLandWhenALowFillIsOnTheWayOut)
{
	// A slope that falls to the edge at x = 0, with a pit of one corner at x = 30. The water of the pit spills over the
	// corner next to it at 49 m and flows along the slope to the edge.
	Grid<float> before(k_Side, 0.0f);
	for (int x = 0; x < k_Side; ++x)
	{
		for (int z = 0; z < k_Side; ++z)
		{
			before.At(x, z) = 20.0f + static_cast<float>(x);
		}
	}
	before.At(30, 24) = 40.0f;
	auto after = before;
	// A cut makes the pit deeper
	after.At(30, 24) = 35.0f;
	// A low fill across the slope, far below the water of the pit, on the way of the water to the edge
	for (int z = 0; z < k_Side; ++z)
	{
		after.At(10, z) += 0.5f;
	}
	// The low fill does not hold the water of the pit back. The cut makes the pit deeper, so the cut keeps the land.
	const auto dams = roads::Dams(before, after);
	ASSERT_EQ(dams.size(), 1u);
	EXPECT_EQ(dams.front(), before.Index(30, 24));
	for (const auto corner : dams)
	{
		after.values[corner] = before.values[corner];
	}
	EXPECT_TRUE(roads::Dams(before, after).empty());
}

namespace
{
/// A grid of values from a fixed sequence of numbers, with whole steps so that many corners have the same value
Grid<float> SteppedGrid(int side, uint32_t seed, float step, int steps)
{
	Grid<float> grid(side, 0.0f);
	uint32_t state = seed;
	for (auto& value : grid.values)
	{
		state = (state * 1664525U) + 1013904223U;
		value = static_cast<float>((state >> 8U) % static_cast<uint32_t>(steps)) * step;
	}
	return grid;
}
} // namespace

TEST(LandgenRoadBed, TheChamferPassesGiveTheValuesOfAPassCornerByCorner)
{
	// The passes of the grade before, corner by corner with a check of the map edge for each neighbour
	const auto cornerByCorner = [](int side, auto&& visit) {
		constexpr float k_Diagonal = 1.41421356f;
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				visit(x, z, x - 1, z - 1, k_Diagonal);
				visit(x, z, x - 1, z, 1.0f);
				visit(x, z, x - 1, z + 1, k_Diagonal);
				visit(x, z, x, z - 1, 1.0f);
			}
		}
		for (int x = side - 1; x >= 0; --x)
		{
			for (int z = side - 1; z >= 0; --z)
			{
				visit(x, z, x + 1, z + 1, k_Diagonal);
				visit(x, z, x + 1, z, 1.0f);
				visit(x, z, x + 1, z - 1, k_Diagonal);
				visit(x, z, x, z + 1, 1.0f);
			}
		}
	};
	for (const int side : {1, 2, 3, 37})
	{
		// A change that becomes less by a rate of each corner, and a distance that grows by a rate of each corner
		const auto rate = SteppedGrid(side, 7U, 0.37f, 9);
		const auto startChange = SteppedGrid(side, 11U, 1.3f, 5);
		auto startDistance = SteppedGrid(side, 13U, 1.0f, 4);
		for (auto& value : startDistance.values)
		{
			value = value == 0.0f ? 0.0f : std::numeric_limits<float>::infinity();
		}
		auto change = startChange;
		auto distance = startDistance;
		const auto relax = [&](size_t here, size_t there, float length) {
			change.values[here] = std::max(change.values[here], change.values[there] - (rate.values[here] * length));
			distance.values[here] = std::min(distance.values[here], distance.values[there] + (rate.values[here] * length));
		};
		ChamferPasses(side, relax);
		auto oldChange = startChange;
		auto oldDistance = startDistance;
		cornerByCorner(side, [&](int x, int z, int nx, int nz, float length) {
			if (!rate.Contains(nx, nz))
			{
				return;
			}
			const auto here = rate.Index(x, z);
			const auto there = rate.Index(nx, nz);
			oldChange.values[here] = std::max(oldChange.values[here], oldChange.values[there] - (rate.values[here] * length));
			oldDistance.values[here] =
			    std::min(oldDistance.values[here], oldDistance.values[there] + (rate.values[here] * length));
		});
		EXPECT_EQ(change.values, oldChange.values) << "side " << side;
		EXPECT_EQ(distance.values, oldDistance.values) << "side " << side;
	}
}

TEST(LandgenRoadBed, TheSlopesOfTheGridAreTheSlopesOfEachCorner)
{
	// The slope of one corner, with the corner itself in place of a neighbour that is not on the map
	const auto slopeAt = [](const Grid<float>& metres, int x, int z) {
		const int side = metres.side;
		const auto along = [&](int x0, int z0, int x1, int z1) {
			const float run = static_cast<float>((x1 - x0) + (z1 - z0)) * k_Corner;
			return (metres.At(x1, z1) - metres.At(x0, z0)) / run;
		};
		const float gx = along(std::max(x - 1, 0), z, std::min(x + 1, side - 1), z);
		const float gz = along(x, std::max(z - 1, 0), x, std::min(z + 1, side - 1));
		return std::sqrt((gx * gx) + (gz * gz));
	};
	for (const int side : {2, 3, 4, 37})
	{
		const auto metres = SteppedGrid(side, 17U, 0.73f, 50);
		const auto slopes = roads::SlopesOf(metres);
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				EXPECT_EQ(slopes.At(x, z), slopeAt(metres, x, z)) << "side " << side << " corner " << x << ", " << z;
			}
		}
	}
}

TEST(LandgenRoadBed, TheSpillLevelsAreTheLevelsOfTheSpill)
{
	for (const int side : {1, 2, 3, 37, 64})
	{
		for (const uint32_t seed : {3U, 5U, 19U})
		{
			// Few different heights, so that the basins have flat floors and the flood reaches many corners of one level
			const auto heights = SteppedGrid(side, seed, 2.5f, 6);
			EXPECT_EQ(roads::SpillLevelsOf(heights).values, roads::SpillOf(heights).level.values)
			    << "side " << side << " seed " << seed;
		}
	}
}

TEST(LandgenRoadBed, AChamferPassAgainGivesTheValuesOfAFullPassAfterAChange)
{
	for (const int side : {2, 3, 37})
	{
		for (const uint32_t seed : {5U, 23U, 41U})
		{
			const auto count = static_cast<size_t>(side);
			// A change that becomes less by a rate of each corner, and a distance that grows by a rate of each corner
			auto rate = SteppedGrid(side, seed, 0.37f, 9);
			auto startChange = SteppedGrid(side, seed + 1U, 1.3f, 5);
			auto startDistance = SteppedGrid(side, seed + 2U, 1.0f, 4);
			for (auto& value : startDistance.values)
			{
				value = value == 0.0f ? 0.0f : std::numeric_limits<float>::infinity();
			}
			// The two values of each corner after a pass
			struct Values
			{
				Grid<float> change;
				Grid<float> distance;
			};
			const auto relaxOf = [&rate](Values& values) {
				return [&values, &rate](size_t here, size_t there, float length) {
					auto& change = values.change.values;
					auto& distance = values.distance.values;
					change[here] = std::max(change[here], change[there] - (rate.values[here] * length));
					distance[here] = std::min(distance[here], distance[there] + (rate.values[here] * length));
				};
			};
			const auto fullPasses = [&]() {
				Values up {.change = startChange, .distance = startDistance};
				ChamferUp(side, relaxOf(up));
				Values down = up;
				ChamferDown(side, relaxOf(down));
				return std::pair {up, down};
			};
			auto [up, down] = fullPasses();

			// Change the start values and the rates of a few corners in a band of rows
			const auto changes = SteppedGrid(side, seed + 3U, 1.0f, 7);
			const ChamferRows starts {.first = count / 3, .end = std::max(count / 3 + 1, (2 * count) / 3)};
			std::vector<uint8_t> startChanged(count * count, 0);
			for (size_t x = starts.first; x < starts.end; ++x)
			{
				for (size_t z = 0; z < count; ++z)
				{
					const size_t i = (x * count) + z;
					if (changes.values[i] == 0.0f)
					{
						startChange.values[i] += 2.6f;
						startChanged[i] = 1;
					}
					else if (changes.values[i] == 1.0f)
					{
						startDistance.values[i] =
						    startDistance.values[i] == 0.0f ? std::numeric_limits<float>::infinity() : 0.0f;
						startChanged[i] = 1;
					}
					else if (changes.values[i] == 2.0f)
					{
						rate.values[i] += 0.37f;
						startChanged[i] = 1;
					}
				}
			}

			const auto same = [](const Values& values) {
				return [&values](size_t i, const std::pair<float, float>& before) {
					return values.change.values[i] == before.first && values.distance.values[i] == before.second;
				};
			};
			std::vector<uint8_t> changedUp(count * count, 0);
			const auto upRows = ChamferPassAgain(
			    ChamferPass::Up, side, startChanged, starts, changedUp,
			    [&](size_t i) {
				    const std::pair before {up.change.values[i], up.distance.values[i]};
				    up.change.values[i] = startChange.values[i];
				    up.distance.values[i] = startDistance.values[i];
				    return before;
			    },
			    relaxOf(up), same(up));
			// The second pass starts from the values of the first pass, so a changed corner of the first pass is a changed
			// start of the second pass. A changed rate is a change of the relax data of the second pass too.
			std::vector<uint8_t> downStarts(count * count, 0);
			ChamferRows downStartRows {.first = std::min(starts.first, upRows.first), .end = std::max(starts.end, upRows.end)};
			if (upRows.first >= upRows.end)
			{
				downStartRows = starts;
			}
			for (size_t i = 0; i < downStarts.size(); ++i)
			{
				downStarts[i] = static_cast<uint8_t>(startChanged[i] | changedUp[i]);
			}
			std::vector<uint8_t> changedDown(count * count, 0);
			ChamferPassAgain(
			    ChamferPass::Down, side, downStarts, downStartRows, changedDown,
			    [&](size_t i) {
				    const std::pair before {down.change.values[i], down.distance.values[i]};
				    down.change.values[i] = up.change.values[i];
				    down.distance.values[i] = up.distance.values[i];
				    return before;
			    },
			    relaxOf(down), same(down));

			const auto [freshUp, freshDown] = fullPasses();
			EXPECT_EQ(up.change.values, freshUp.change.values) << "side " << side << " seed " << seed;
			EXPECT_EQ(up.distance.values, freshUp.distance.values) << "side " << side << " seed " << seed;
			EXPECT_EQ(down.change.values, freshDown.change.values) << "side " << side << " seed " << seed;
			EXPECT_EQ(down.distance.values, freshDown.distance.values) << "side " << side << " seed " << seed;
		}
	}
}

TEST(LandgenRoadBed, AGraderGivesTheGradeOfAFreshCallAfterTheFixedCornersChange)
{
	const roads::Settings settings;
	SideSlope land(0.25f);
	// Bumps on the slope, so that the banks meet the land at many heights
	const auto bumps = SteppedGrid(k_Side, 29U, 1.7f, 6);
	for (size_t i = 0; i < land.metres.values.size(); ++i)
	{
		land.metres.values[i] += bumps.values[i];
	}
	const int middle = k_Side / 2;
	paths::Path second {.link = {.from = 1, .to = 2}, .points = {}};
	for (int z = 4; z <= middle; ++z)
	{
		second.points.push_back({.x = static_cast<float>(middle) - 0.5f, .z = static_cast<float>(z) - 0.5f});
	}
	const std::array<paths::Path, 2> both {StraightPath(), second};
	const auto ground = land.GroundOf();
	roads::Grader grader(ground, settings);
	const auto first = grader.Grade(BedOf(both, ground, settings));
	EXPECT_EQ(first.values, Grade(BedOf(both, ground, settings), ground, settings).values);
	// Each step fixes a few more corners near the beds, as the passes that remove the dams do, then a ring
	const std::array<std::array<int, 3>, 4> steps {{{10, middle - 1, roads::k_Fixed},
	                                                {30, middle + 1, roads::k_Fixed},
	                                                {middle, 8, roads::k_Fixed},
	                                                {40, middle + 3, roads::k_Ring}}};
	for (const auto& [x, z, value] : steps)
	{
		land.fixed.At(x, z) = static_cast<uint8_t>(value);
		land.fixed.At(x + 1, z) = static_cast<uint8_t>(value);
		const auto bed = BedOf(both, ground, settings);
		const auto again = grader.Grade(bed);
		EXPECT_EQ(again.values, Grade(bed, ground, settings).values) << "corner " << x << ", " << z;
		// The new fixed corners change the grade, so the grader works again on a part of the land
		EXPECT_NE(again.values, first.values) << "corner " << x << ", " << z;
	}
}

TEST(LandgenRoadBed, TheSpillLevelsAfterAChangeAreTheLevelsOfAFreshSpill)
{
	for (const int side : {1, 2, 3, 37, 64})
	{
		for (const uint32_t seed : {3U, 5U, 19U})
		{
			// Few different heights, so that the basins have flat floors and many ways out have the same height
			auto heights = SteppedGrid(side, seed, 2.5f, 6);
			roads::SpillLevels levels(heights, roads::SpillOf(heights));
			// Each step makes some corners higher and some corners lower, on the edge too
			for (uint32_t step = 0; step < 6; ++step)
			{
				const auto changes = SteppedGrid(side, seed + (7U * step) + 1U, 1.0f, 9);
				for (size_t i = 0; i < heights.values.size(); ++i)
				{
					if (changes.values[i] == 0.0f)
					{
						heights.values[i] += 2.5f * static_cast<float>(1U + (step % 3U));
					}
					else if (changes.values[i] == 1.0f)
					{
						heights.values[i] -= 2.5f * static_cast<float>(1U + (step % 2U));
					}
				}
				EXPECT_EQ(levels.Of(heights).values, roads::SpillLevelsOf(heights).values)
				    << "side " << side << " seed " << seed << " step " << step;
			}
		}
	}
}

TEST(LandgenRoadBed, AGraderGivesTheGradeOfAFreshCallOnSteepLandAndANewGround)
{
	const roads::Settings settings;
	// Steep land with bumps, so that the banks make new cliffs and the passes that remove them run
	const auto roughLand = [](float slope, uint32_t seed) {
		SideSlope land(slope);
		const auto bumps = SteppedGrid(k_Side, seed, 3.1f, 7);
		for (size_t i = 0; i < land.metres.values.size(); ++i)
		{
			land.metres.values[i] += bumps.values[i];
		}
		return land;
	};
	auto first = roughLand(0.55f, 31U);
	auto second = roughLand(0.7f, 37U);
	const int middle = k_Side / 2;
	paths::Path across {.link = {.from = 1, .to = 2}, .points = {}};
	for (int z = 4; z <= middle; ++z)
	{
		across.points.push_back({.x = static_cast<float>(middle) - 0.5f, .z = static_cast<float>(z) - 0.5f});
	}
	const std::array<paths::Path, 2> both {StraightPath(), across};
	const auto firstGround = first.GroundOf();
	roads::Grader grader(firstGround, settings);
	for (auto* land : {&first, &second})
	{
		const auto ground = land->GroundOf();
		if (land == &second)
		{
			grader.Use(ground);
		}
		// One path, then both paths, then more fixed corners near the beds and a ring
		const auto onePath = BedOf(std::span(both.data(), 1), ground, settings);
		EXPECT_EQ(grader.Grade(onePath).values, Grade(onePath, ground, settings).values);
		const auto bothPaths = BedOf(both, ground, settings);
		const auto graded = grader.Grade(bothPaths);
		EXPECT_EQ(graded.values, Grade(bothPaths, ground, settings).values);
		// The rule of the new cliffs changes this grade
		roads::Settings noCliffs = settings;
		noCliffs.cliffSlope = 100.0f;
		EXPECT_NE(graded.values, Grade(bothPaths, ground, noCliffs).values);
		const std::array<std::array<int, 3>, 4> steps {{{10, middle - 1, roads::k_Fixed},
		                                                {30, middle + 1, roads::k_Fixed},
		                                                {middle, 8, roads::k_Fixed},
		                                                {40, middle + 3, roads::k_Ring}}};
		for (const auto& [x, z, value] : steps)
		{
			land->fixed.At(x, z) = static_cast<uint8_t>(value);
			land->fixed.At(x, z + 1) = static_cast<uint8_t>(value);
			const auto bed = BedOf(both, ground, settings);
			EXPECT_EQ(grader.Grade(bed).values, Grade(bed, ground, settings).values) << "corner " << x << ", " << z;
		}
	}
}

TEST(LandgenRoadBed, AGraderGivesTheGradeOfAFreshCallOnManyRoughLands)
{
	const roads::Settings settings;
	const int middle = k_Side / 2;
	paths::Path across {.link = {.from = 1, .to = 2}, .points = {}};
	for (int z = 4; z <= middle; ++z)
	{
		across.points.push_back({.x = static_cast<float>(middle) - 0.5f, .z = static_cast<float>(z) - 0.5f});
	}
	const std::array<paths::Path, 2> both {StraightPath(), across};
	// Low bumps on gentle land: on some of these lands, the passes that put the land back run only after a change
	for (const float slope : {0.3f, 0.45f, 0.75f})
	{
		for (uint32_t seed = 1; seed <= 12; ++seed)
		{
			SideSlope land(slope);
			const auto bumps = SteppedGrid(k_Side, seed * 101U, slope < 0.5f ? 1.1f : 3.7f, 9);
			for (size_t i = 0; i < land.metres.values.size(); ++i)
			{
				land.metres.values[i] += bumps.values[i];
			}
			const auto ground = land.GroundOf();
			roads::Grader grader(ground, settings);
			const auto bed = BedOf(both, ground, settings);
			EXPECT_EQ(grader.Grade(bed).values, Grade(bed, ground, settings).values) << "slope " << slope << " seed " << seed;
			// Each step fixes a few corners near the beds, as the passes that remove the dams do
			for (uint32_t step = 0; step < 6; ++step)
			{
				const auto picks = SteppedGrid(k_Side, (seed * 13U) + step, 1.0f, 40);
				for (int x = 0; x < k_Side; ++x)
				{
					for (int z = middle - 4; z <= middle + 4; ++z)
					{
						if (picks.At(x, z) == 0.0f)
						{
							land.fixed.At(x, z) = roads::k_Fixed;
						}
					}
				}
				const auto again = BedOf(both, ground, settings);
				EXPECT_EQ(grader.Grade(again).values, Grade(again, ground, settings).values)
				    << "slope " << slope << " seed " << seed << " step " << step;
			}
		}
	}
}
