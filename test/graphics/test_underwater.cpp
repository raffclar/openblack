/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// EXPERIMENT (not for merge): the rules of the view under the sea and of the sea bed

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <array>
#include <limits>
#include <numbers>
#include <optional>
#include <vector>

#include <LNDFile.h>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "3D/FlatLand.h"
#include "3D/Seabed.h"
#include "3D/SeabedTiles.h"
#include "Enums.h"
#include "Graphics/Underwater.h"
#include "Graphics/UnderwaterJellyfish.h"

namespace underwater = openblack::graphics::underwater;
namespace seabed = openblack::seabed;
namespace lnd = openblack::lnd;
using openblack::TerrainMaterialType;

TEST(Underwater, TheMoonIsBrightestWhenFull)
{
	EXPECT_NEAR(underwater::PhaseBrightness(0.0f), 0.0f, 1e-6f);
	EXPECT_NEAR(underwater::PhaseBrightness(std::numbers::pi_v<float>), 1.0f, 1e-6f);
	EXPECT_NEAR(underwater::PhaseBrightness(std::numbers::pi_v<float> * 0.5f), 0.5f, 1e-5f);
}

TEST(Underwater, LightBendsTowardsStraightDownInTheWater)
{
	// A low sun, 10 degrees over the horizon, comes in under the water at no more than the critical angle
	const glm::vec3 low {0.985f, 0.174f, 0.0f};
	const auto bent = underwater::RefractIntoWater(low);
	EXPECT_NEAR(glm::length(bent), 1.0f, 1e-5f);
	EXPECT_GT(bent.y, 0.66f);
	EXPECT_GT(bent.x, 0.0f);
	// A light straight up stays straight up
	const auto up = underwater::RefractIntoWater({0.0f, 1.0f, 0.0f});
	EXPECT_NEAR(up.y, 1.0f, 1e-6f);
}

TEST(Underwater, SunAndMoonBlendByStrength)
{
	const underwater::SkyLight sun {.towards = {1.0f, 1.0f, 0.0f}, .colour = {1.0f, 0.9f, 0.8f}, .strength = 1.0f};
	const underwater::SkyLight moon {.towards = {-1.0f, 1.0f, 0.0f}, .colour = {0.6f, 0.7f, 1.0f}, .strength = 1.0f};
	// The day: the sun alone
	const auto day = underwater::BlendLights(sun, std::nullopt);
	EXPECT_FLOAT_EQ(day.moonShare, 0.0f);
	EXPECT_GT(day.towards.x, 0.0f);
	// The night: the moon alone, dimmer
	const auto night = underwater::BlendLights(std::nullopt, moon);
	EXPECT_FLOAT_EQ(night.moonShare, 1.0f);
	EXPECT_LT(night.towards.x, 0.0f);
	EXPECT_LT(night.colour.b, 1.0f);
	// Dusk: both, the direction between them
	auto fading = sun;
	fading.strength = underwater::k_MoonLight;
	const auto dusk = underwater::BlendLights(fading, moon);
	EXPECT_NEAR(dusk.moonShare, 0.5f, 1e-5f);
	EXPECT_NEAR(dusk.towards.x, 0.0f, 1e-5f);
	EXPECT_NEAR(dusk.aboveTowards.x, 0.0f, 1e-5f);
	// No light: straight up and black
	const auto dark = underwater::BlendLights(std::nullopt, std::nullopt);
	EXPECT_FLOAT_EQ(glm::length(dark.colour), 0.0f);
	// A weak light: its direction moves towards straight up, so a change from the sun to the moon does not jump
	auto weak = sun;
	weak.strength = underwater::k_UpBlend * 0.5f;
	const auto faint = underwater::BlendLights(weak, std::nullopt);
	EXPECT_GT(faint.aboveTowards.y, glm::normalize(sun.towards).y);
	EXPECT_GT(faint.aboveTowards.x, 0.0f);
}

TEST(Underwater, RedIsLostFirstThenGreen)
{
	const auto left = underwater::Transmittance(20.0f);
	EXPECT_LT(left.r, left.g);
	EXPECT_LT(left.g, left.b);
	EXPECT_FLOAT_EQ(underwater::Transmittance(0.0f).r, 1.0f);
	EXPECT_FLOAT_EQ(underwater::Transmittance(-5.0f).b, 1.0f);
}

TEST(Underwater, AmbientIsDarkerAndBluerDeeper)
{
	const glm::vec3 white {1.0f};
	const auto shallow = underwater::AmbientAtDepth(white, 2.0f);
	const auto deep = underwater::AmbientAtDepth(white, 30.0f);
	EXPECT_LT(deep.r, shallow.r);
	EXPECT_LT(deep.b, shallow.b);
	EXPECT_LT(deep.r / deep.b, shallow.r / shallow.b);
}

TEST(Underwater, EyeDepthAndActiveBand)
{
	EXPECT_FLOAT_EQ(underwater::EyeDepth(5.0f), 0.0f);
	EXPECT_FLOAT_EQ(underwater::EyeDepth(-3.0f), 3.0f);
	EXPECT_TRUE(underwater::IsActive(-10.0f));
	EXPECT_TRUE(underwater::IsActive(1.0f));
	EXPECT_FALSE(underwater::IsActive(20.0f));
}

TEST(Seabed, GoesDownFromTheCoast)
{
	EXPECT_FLOAT_EQ(seabed::DepthForDistance(0.0f), 0.0f);
	EXPECT_LT(seabed::DepthForDistance(1.0f), seabed::DepthForDistance(5.0f));
	EXPECT_LT(seabed::DepthForDistance(1000.0f), seabed::k_MaxDepth);
	// A shelf first: the depth grows quickly near the coast, then slowly, then steeply again past the shelf's edge
	EXPECT_GT(seabed::DepthForDistance(5.0f) - seabed::DepthForDistance(1.0f),
	          seabed::DepthForDistance(25.0f) - seabed::DepthForDistance(21.0f));
	EXPECT_GT(seabed::DepthForDistance(75.0f) - seabed::DepthForDistance(71.0f),
	          seabed::DepthForDistance(25.0f) - seabed::DepthForDistance(21.0f));
}

TEST(Seabed, LandStaysAndTheSeaGoesDown)
{
	// A strip of land along x = 0, and sea beyond it
	constexpr glm::ivec2 k_Size {12, 4};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		altitudes[static_cast<size_t>(z * k_Size.x)] = 20;
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	ASSERT_EQ(bed.depth.size(), altitudes.size());
	EXPECT_FLOAT_EQ(bed.depth[0], 0.0f);
	EXPECT_GT(bed.depth[1], 0.0f);
	EXPECT_GT(bed.depth[11], bed.depth[2]);
	// Between corners the depth is blended; outside the grid it is the nearest edge's
	EXPECT_NEAR(bed.DepthAt({5.0f, 0.0f}), (bed.depth[0] + bed.depth[1]) * 0.5f, 1e-4f);
	EXPECT_FLOAT_EQ(bed.DepthAt({-100.0f, 0.0f}), bed.depth[0]);
	// The floor is the land where the land is above the sea, else the sea bed
	EXPECT_FLOAT_EQ(seabed::FloorHeight(bed, {0.0f, 0.0f}, 13.4f), 13.4f);
	EXPECT_FLOAT_EQ(seabed::FloorHeight(bed, {100.0f, 0.0f}, 0.0f), -bed.DepthAt({100.0f, 0.0f}));
}

TEST(Seabed, NearTheEdgeTheSeaBedEasesDownToTheFarFloor)
{
	// A small island in the middle of a sea, with and without the ring at the edge
	constexpr glm::ivec2 k_Size {48, 48};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 22; z < 26; ++z)
	{
		for (int x = 22; x < 26; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 40;
		}
	}
	const auto plain = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto ringed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f, {}, 8.0f);
	const auto at = [&k_Size](int x, int z) { return static_cast<size_t>(z * k_Size.x + x); };
	// At the edge the sea bed is at the far floor's depth, and past the edge it stays there
	EXPECT_FLOAT_EQ(ringed.depth[at(0, 24)], seabed::k_MaxDepth);
	EXPECT_FLOAT_EQ(ringed.depth[at(47, 10)], seabed::k_MaxDepth);
	EXPECT_FLOAT_EQ(ringed.DepthAt({-300.0f, 240.0f}), seabed::k_MaxDepth);
	// Further in than the ring, nothing changes; inside it, the sea bed is deeper, and the island stays
	EXPECT_FLOAT_EQ(ringed.depth[at(12, 24)], plain.depth[at(12, 24)]);
	EXPECT_GE(ringed.depth[at(4, 24)], plain.depth[at(4, 24)]);
	EXPECT_FLOAT_EQ(ringed.depth[at(23, 23)], 0.0f);
	// A point that is not a number reads no depth, and reads no memory out of the grid
	EXPECT_FLOAT_EQ(ringed.DepthAt({std::numeric_limits<float>::quiet_NaN(), 10.0f}), 0.0f);
	EXPECT_FLOAT_EQ(ringed.DepthAt({std::numeric_limits<float>::infinity(), 10.0f}), 0.0f);
}

TEST(Seabed, EmptyWithoutAltitudes)
{
	const auto bed = seabed::Build({}, {4, 4}, {0.0f, 0.0f}, 10.0f);
	EXPECT_EQ(bed.size, glm::ivec2(0));
	EXPECT_FLOAT_EQ(bed.DepthAt({1.0f, 1.0f}), 0.0f);
}

TEST(Underwater, TheTourGoesUnderAndComesBack)
{
	const auto start = underwater::TourAt(0.0f);
	const auto end = underwater::TourAt(underwater::k_TourSeconds);
	EXPECT_GT(start.eye.y, 0.0f);
	EXPECT_GT(end.eye.y, 0.0f);
	EXPECT_LT(underwater::TourAt(12.0f).eye.y, 0.0f);
	// Before the start and after the end it stays at its ends, and it moves smoothly between them
	EXPECT_EQ(underwater::TourAt(-1.0f).eye, start.eye);
	EXPECT_EQ(underwater::TourAt(100.0f).eye, end.eye);
	for (float t = 0.0f; t < underwater::k_TourSeconds; t += 0.05f)
	{
		EXPECT_LT(glm::length(underwater::TourAt(t + 0.05f).eye - underwater::TourAt(t).eye), 1.5f);
	}
}

TEST(Seabed, IsDeeperTowardsTheMapsEdge)
{
	// Land in the middle of a wide sea: the sea bed near the edge is deeper than on the shelf near the land
	constexpr glm::ivec2 k_Size {201, 201};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 95; z <= 105; ++z)
	{
		for (int x = 95; x <= 105; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 30;
		}
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto depth = [&bed](int x, int z) { return bed.depth[static_cast<size_t>(z * bed.size.x + x)]; };
	EXPECT_FLOAT_EQ(depth(100, 100), 0.0f);
	EXPECT_LT(depth(110, 100), depth(150, 100));
	EXPECT_LT(depth(150, 100), depth(200, 100));
	EXPECT_LE(depth(200, 100), seabed::k_MaxDepth);
}

TEST(Underwater, TheFullMoonsHighTideIsTheUsualHeight)
{
	constexpr float k_Full = std::numbers::pi_v<float>;
	// High tide at midnight and midday, at a full moon exactly at the usual height
	EXPECT_NEAR(underwater::TideLevel(0.0f, k_Full), 0.0f, 1e-5f);
	EXPECT_NEAR(underwater::TideLevel(12.0f, k_Full), 0.0f, 1e-5f);
	// The lowest low tide, at six, at a full moon
	EXPECT_NEAR(underwater::TideLevel(6.0f, k_Full), -underwater::k_LowestTide, 1e-4f);
	// Never above the usual height, at any hour or phase
	for (float phase = 0.0f; phase < 6.3f; phase += 0.1f)
	{
		for (float hour = 0.0f; hour < 24.0f; hour += 0.25f)
		{
			EXPECT_LE(underwater::TideLevel(hour, phase), 1e-5f);
			EXPECT_GE(underwater::TideLevel(hour, phase), -underwater::k_LowestTide - 1e-4f);
		}
	}
	// Away from a full moon the high tide is lower, and the low tide at a quarter moon is not as low
	constexpr float k_Quarter = std::numbers::pi_v<float> * 0.5f;
	EXPECT_LT(underwater::TideLevel(0.0f, k_Quarter), -0.1f);
	EXPECT_GT(underwater::TideLevel(6.0f, k_Quarter), -underwater::k_LowestTide + 0.5f);
}

TEST(Underwater, AStormMakesTheWavesHigher)
{
	const auto calm = underwater::WavesFor(0.0f, 0.0f);
	const auto storm = underwater::WavesFor(1.0f, 0.0f);
	EXPECT_GT(storm.scale, calm.scale * 3.0f);
	EXPECT_GT(storm.swash, calm.swash);
	float calmHighest = 0.0f;
	float stormHighest = 0.0f;
	for (float x = 0.0f; x < 200.0f; x += 1.0f)
	{
		calmHighest = std::max(calmHighest, std::abs(underwater::WavesAt({x, 0.0f}, 3.0f, calm).height));
		stormHighest = std::max(stormHighest, std::abs(underwater::WavesAt({x, 0.0f}, 3.0f, storm).height));
	}
	EXPECT_GT(stormHighest, calmHighest * 2.0f);
	// The open sea on a calm day: crests of some metres, not more than sixteen
	EXPECT_LT(calmHighest, underwater::Metres(16.0f));
	EXPECT_GT(calmHighest, underwater::Metres(0.8f));
	// The slope agrees with the height's change along x
	const auto here = underwater::WavesAt({10.0f, 5.0f}, 2.0f, calm);
	const auto next = underwater::WavesAt({10.01f, 5.0f}, 2.0f, calm);
	EXPECT_NEAR((next.height - here.height) / 0.01f, here.slope.x, 0.02f);
}

TEST(Underwater, StorminessAndEasing)
{
	EXPECT_FLOAT_EQ(underwater::Storminess(0.0f, 0.0f, {0.0f, 0.0f}), 0.0f);
	EXPECT_FLOAT_EQ(underwater::Storminess(100.0f, 100.0f, {100.0f, 0.0f}), 1.0f);
	EXPECT_FLOAT_EQ(underwater::EaseTowards(0.0f, 1.0f, 0.5f, 1.0f), 0.5f);
	EXPECT_FLOAT_EQ(underwater::EaseTowards(0.0f, 1.0f, 0.5f, 4.0f), 1.0f);
	EXPECT_FLOAT_EQ(underwater::EaseTowards(1.0f, 0.0f, 0.25f, 1.0f), 0.75f);
}

TEST(Seabed, GentleCoastsGoOnAsLongBeaches)
{
	// Two coasts on one sea: low land on the left (gentle), a high cliff on the right
	constexpr glm::ivec2 k_Size {61, 3};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		for (int x = 0; x < 5; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 4;
		}
		for (int x = 56; x < k_Size.x; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 120;
		}
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto depth = [&bed](int x) { return bed.depth[static_cast<size_t>(bed.size.x + x)]; };
	// Four cells out from the beach the water is still shallow, and it is under the lowest tide by nine cells
	EXPECT_LT(depth(4 + 4), underwater::k_LowestTide);
	EXPECT_GT(depth(4 + 9), underwater::k_LowestTide - 0.5f);
	// Five cells out from the cliff it is much deeper
	EXPECT_GT(depth(56 - 5), depth(4 + 4) * 2.0f);
}

TEST(Underwater, TheCurrentsSwirlsHaveNoSinks)
{
	// With no steady flow, no gust and no waves, what flows into a small square flows out of it
	const underwater::CurrentState current {.flow = {0.0f, 0.0f}, .swirl = 1.0f, .gust = 0.0f};
	auto still = underwater::WavesFor(0.0f, 0.0f);
	still.scale = 0.0f;
	for (float x = 0.0f; x < 400.0f; x += 37.0f)
	{
		const float h = 0.05f;
		const auto flow = [&](float px, float pz) {
			return underwater::CurrentAt({px, -20.0f, pz}, 5.0f, current, still, 0.0f);
		};
		const float divergence =
		    (flow(x + h, 10.0f).x - flow(x - h, 10.0f).x + flow(x, 10.0f + h).y - flow(x, 10.0f - h).y) / (2.0f * h);
		EXPECT_NEAR(divergence, 0.0f, 1e-3f);
	}
	// A storm makes the current stronger, and a rising tide adds a steady flow
	const auto calm = underwater::CurrentFor(0.0f, 0.0f, 0.0f);
	const auto storm = underwater::CurrentFor(0.0f, 0.0f, 1.0f);
	EXPECT_GT(storm.swirl, calm.swirl);
	EXPECT_GT(storm.gust, calm.gust);
	EXPECT_GT(glm::length(underwater::CurrentFor(0.01f, 0.0f, 0.0f).flow - calm.flow), 0.0f);
}

TEST(Seabed, TheReefStaysUnderTheLowestTide)
{
	// A wide sea round a small island: every coral and plant is deep enough and not too deep
	constexpr glm::ivec2 k_Size {161, 161};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 75; z <= 85; ++z)
	{
		for (int x = 75; x <= 85; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 6;
		}
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto reef = seabed::PlaceReef(bed, underwater::k_LowestTide, 500, 500);
	ASSERT_FALSE(reef.empty());
	for (const auto& plant : reef)
	{
		const float under = -plant.position.y - underwater::k_LowestTide;
		const bool coral = plant.kind == seabed::ReefPlant::Kind::Coral;
		EXPECT_GE(under, coral ? seabed::k_CoralTopUnderTide : seabed::k_PlantTopUnderTide);
		EXPECT_LE(under, coral ? seabed::k_CoralBottomUnderTide : seabed::k_PlantBottomUnderTide);
		// The top of each coral and plant stays under the water at the lowest tide
		EXPECT_LE(plant.scale, under - seabed::k_ReefClearance + 1e-4f);
	}
	EXPECT_LE(seabed::PlaceReef(bed, underwater::k_LowestTide, 3, 4).size(), 7u);
}

TEST(Seabed, TheCoralGrowsInSmallPocketsWithBareSeaBedBetween)
{
	// The same small island in a wide sea
	constexpr glm::ivec2 k_Size {161, 161};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 75; z <= 85; ++z)
	{
		for (int x = 75; x <= 85; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 6;
		}
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto reef = seabed::PlaceReef(bed, underwater::k_LowestTide, 7000, 5000);
	std::vector<glm::vec2> coral;
	for (const auto& plant : reef)
	{
		if (plant.kind == seabed::ReefPlant::Kind::Coral)
		{
			coral.emplace_back(plant.position.x, plant.position.z);
		}
	}
	ASSERT_GT(coral.size(), 50u);

	// Nearly all of the coral has a neighbour close to it
	const auto close = std::ranges::count_if(coral, [&coral](glm::vec2 a) {
		return std::ranges::any_of(coral, [a](glm::vec2 b) { return a != b && glm::distance(a, b) < 3.0f; });
	});
	EXPECT_GT(static_cast<float>(close), 0.9f * static_cast<float>(coral.size()));

	// Join the coral that is less than 4 units apart into groups. Each group is a pocket, at most about 15 units across.
	std::vector<int> group(coral.size(), -1);
	int groups = 0;
	for (size_t start = 0; start < coral.size(); ++start)
	{
		if (group[start] >= 0)
		{
			continue;
		}
		std::vector<size_t> open {start};
		group[start] = groups;
		glm::vec2 low = coral[start];
		glm::vec2 high = coral[start];
		while (!open.empty())
		{
			const size_t at = open.back();
			open.pop_back();
			low = glm::min(low, coral[at]);
			high = glm::max(high, coral[at]);
			for (size_t other = 0; other < coral.size(); ++other)
			{
				if (group[other] < 0 && glm::distance(coral[at], coral[other]) < 4.0f)
				{
					group[other] = groups;
					open.push_back(other);
				}
			}
		}
		EXPECT_LE(glm::length(high - low), 2.0f * seabed::k_CoralPocketMost * std::numbers::sqrt2_v<float> + 1e-3f);
		++groups;
	}
	EXPECT_GT(groups, 5);
	EXPECT_GT(static_cast<float>(coral.size()) / static_cast<float>(groups), 8.0f);

	// Most of the sea bed where coral can grow has no coral near it
	int growable = 0;
	int bare = 0;
	for (float z = 0.0f; z < 1600.0f; z += 5.0f)
	{
		for (float x = 0.0f; x < 1600.0f; x += 5.0f)
		{
			const glm::vec2 at {x, z};
			const float under = bed.DepthAt(at) - underwater::k_LowestTide;
			if (under < seabed::k_CoralTopUnderTide || under > seabed::k_CoralBottomUnderTide)
			{
				continue;
			}
			++growable;
			if (std::ranges::none_of(coral, [at](glm::vec2 c) { return glm::distance(at, c) < 8.0f; }))
			{
				++bare;
			}
		}
	}
	ASSERT_GT(growable, 0);
	EXPECT_GT(static_cast<float>(bare), 0.5f * static_cast<float>(growable));
}

TEST(Seabed, TheShoreMapPointsToTheCoastAndFindsTheCliffs)
{
	// Low land on the left, a cliff on the right, sea between
	constexpr glm::ivec2 k_Size {61, 9};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		for (int x = 0; x < 5; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 6;
		}
		for (int x = 56; x < k_Size.x; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 120;
		}
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	ASSERT_EQ(bed.shore.size(), altitudes.size());
	const auto at = [&bed](int x) { return static_cast<size_t>(4 * bed.size.x + x); };
	// Out to sea the distance grows, inland it is below zero, and the direction points to the nearer coast
	EXPECT_LT(bed.shore[at(2)].x, 0.0f);
	EXPECT_GT(bed.shore[at(10)].x, bed.shore[at(6)].x);
	EXPECT_LT(bed.shore[at(10)].y, -0.9f);
	EXPECT_GT(bed.shore[at(50)].y, 0.9f);
	// The ground: land up, the sea bed down
	EXPECT_GT(bed.shore[at(2)].w, 0.0f);
	EXPECT_LT(bed.shore[at(30)].w, 0.0f);
	// The cliff's foot is marked, and the beach is not
	EXPECT_GT(bed.cliff[at(54)], 0.5f);
	EXPECT_FLOAT_EQ(bed.cliff[at(6)], 0.0f);
	EXPECT_FALSE(bed.cliffFoot.empty());
	for (const auto& foot : bed.cliffFoot)
	{
		EXPECT_GT(foot.x, 400.0f);
		// Out to sea from the right-hand cliff is towards -x
		EXPECT_LT(foot.z, 0.0f);
	}
}

TEST(Seabed, TheOriginalCoastStaysAtTheWater)
{
	// Land, then the original game's sea-level band of altitudes 3, 2 and 1, then the open sea
	constexpr glm::ivec2 k_Size {40, 3};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		for (int x = 0; x < 10; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 8;
		}
		altitudes[static_cast<size_t>(z * k_Size.x + 10)] = 3;
		altitudes[static_cast<size_t>(z * k_Size.x + 11)] = 2;
		altitudes[static_cast<size_t>(z * k_Size.x + 12)] = 1;
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto depth = [&bed](int x) { return bed.depth[static_cast<size_t>(bed.size.x + x)]; };
	EXPECT_FLOAT_EQ(depth(9), 0.0f);
	// The water's edge at high tide is on the original coast, between altitudes 3 and 2, and the band goes down a little
	EXPECT_FLOAT_EQ(depth(10), 0.0f);
	EXPECT_GT(depth(11), 0.0f);
	EXPECT_LT(depth(10), depth(11));
	EXPECT_LT(depth(11), depth(12));
	// A creature can walk on the cell from altitude 1 to the open sea: there the water only covers its feet
	EXPECT_LE(depth(13), seabed::k_WadeDepth);
	// Past it the sea bed goes on down, with no ledge at the edge of the shallows
	EXPECT_LT(depth(14) - depth(13), 3.0f);
	EXPECT_GT(depth(30), 1.0f);
}

TEST(Seabed, OnlyWalkableCellsAreShallow)
{
	EXPECT_TRUE(seabed::Walkable(0, 0, 0, 1));
	// All four corners at the bottom are deep sea
	EXPECT_FALSE(seabed::Walkable(0, 0, 0, 0));
	// Too steep for a creature: more than ten units of rise across the cell
	EXPECT_FALSE(seabed::Walkable(0, 0, 0, 30));
	EXPECT_TRUE(seabed::Walkable(0, 0, 0, 14));
}

TEST(Seabed, ShallowSeaApartFromTheLandIsNotWalkable)
{
	// A land of altitude 6 and, apart from it across deep sea, a shallow patch of altitude 1
	constexpr glm::ivec2 k_Size {40, 20};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	const auto paint = [&](int x0, int x1, uint8_t altitude) {
		for (int z = 5; z <= 14; ++z)
		{
			for (int x = x0; x <= x1; ++x)
			{
				altitudes[static_cast<size_t>(z * k_Size.x + x)] = altitude;
			}
		}
	};
	paint(2, 15, 6);
	paint(25, 28, 1);
	const auto walkable = seabed::WalkableCells(altitudes, k_Size);
	ASSERT_EQ(walkable.size(), static_cast<size_t>((k_Size.x - 1) * (k_Size.y - 1)));
	const auto at = [&](int x, int z) { return walkable[static_cast<size_t>(z * (k_Size.x - 1) + x)]; };
	EXPECT_TRUE(at(8, 9));
	// The cells round the edge of the land, with one corner on it, are walkable too
	EXPECT_TRUE(at(1, 9));
	EXPECT_FALSE(at(26, 9));
	EXPECT_FALSE(at(20, 9));
	// The patch's sea bed is not kept as shallow as the water a creature walks in
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	EXPECT_LE(bed.DepthAt({85.0f, 95.0f}), 0.0f + 1e-4f);
	EXPECT_GT(bed.DepthAt({235.0f, 95.0f}), seabed::k_WadeDepth);
}

TEST(Seabed, ABeachGoesOnDownGentlyUnderTheWater)
{
	// The same low coast twice, one of them a beach of sand
	constexpr glm::ivec2 k_Size {120, 3};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		for (int x = 0; x < 5; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 12;
		}
	}
	std::vector<float> sand(altitudes.size(), 1.0f);
	const auto rock = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto beach = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f, sand);
	const auto depthOf = [](const seabed::Seabed& bed, int x) { return bed.depth[static_cast<size_t>(bed.size.x + x)]; };
	// Fifteen cells out the beach is still shallower than the other coast, at about its own grade
	EXPECT_LT(depthOf(beach, 4 + 15), depthOf(rock, 4 + 15));
	EXPECT_LT(depthOf(beach, 4 + 15), 150.0f * seabed::k_BeachSlope + 1.0f);
	// The grade does not step: each cell out is a little deeper
	for (int x = 6; x < 30; ++x)
	{
		EXPECT_GE(depthOf(beach, x + 1), depthOf(beach, x) - 0.05f) << x;
	}
}

TEST(Seabed, TheBeachIsTheShareOfSand)
{
	lnd::LNDCountry country {};
	country.materials.at(5) = {.indices = {0, 1}, .coefficient = 64};
	country.materials.at(9) = {.indices = {1, 1}, .coefficient = 128};
	const std::vector<uint16_t> types {static_cast<uint16_t>(TerrainMaterialType::Sand),
	                                   static_cast<uint16_t>(TerrainMaterialType::Grass)};
	// The first material weighs the coefficient out of 256
	EXPECT_FLOAT_EQ(seabed::BeachShare(country, 5, types), 0.25f);
	EXPECT_FLOAT_EQ(seabed::BeachShare(country, 9, types), 0.0f);
	// A material that the land does not have is not sand
	country.materials.at(2) = {.indices = {7, 7}, .coefficient = 256};
	EXPECT_FLOAT_EQ(seabed::BeachShare(country, 2, types), 0.0f);
}

TEST(Underwater, TheSprayNoiseTilesAndFillsItsRange)
{
	const auto texels = underwater::SprayNoiseVolume();
	constexpr int k_Side = underwater::k_SprayNoiseSide;
	ASSERT_EQ(texels.size(), static_cast<size_t>(k_Side) * k_Side * k_Side * 4);
	auto at = [&](int x, int y, int z, int channel) {
		return static_cast<int>(texels[(static_cast<size_t>((((z * k_Side) + y) * k_Side) + x) * 4) + channel]);
	};
	for (int channel = 0; channel < 4; ++channel)
	{
		int lowest = 255;
		int highest = 0;
		// The step from one texel to the next inside the cube, and across its edge from the last to the first
		double inside = 0.0;
		double across = 0.0;
		for (int z = 0; z < k_Side; ++z)
		{
			for (int y = 0; y < k_Side; ++y)
			{
				for (int x = 0; x < k_Side; ++x)
				{
					lowest = std::min(lowest, at(x, y, z, channel));
					highest = std::max(highest, at(x, y, z, channel));
				}
				inside += std::abs(at(k_Side / 2, y, z, channel) - at((k_Side / 2) - 1, y, z, channel));
				across += std::abs(at(0, y, z, channel) - at(k_Side - 1, y, z, channel));
			}
		}
		EXPECT_LT(lowest, 64) << channel;
		EXPECT_GT(highest, 160) << channel;
		// The edge is no harder a step than the middle: the volume repeats with no seam
		EXPECT_LT(across, inside * 2.0 + 1.0) << channel;
	}
}

TEST(Underwater, AFarTileNextToABlockIsFine)
{
	const auto blockAtOrigin = [](int x, int z) { return x == 0 && z == 0; };
	EXPECT_TRUE(seabed::FarTileIsFine(1, 0, blockAtOrigin));
	EXPECT_TRUE(seabed::FarTileIsFine(1, 1, blockAtOrigin));
	EXPECT_FALSE(seabed::FarTileIsFine(2, 0, blockAtOrigin));
}

TEST(Underwater, AFineTileSideOnACoarseTileLiesOnTheCoarseSide)
{
	const std::array<bool, 4> coarseAtXEnd {false, true, false, false};
	// Between the coarse tile's corners at z 4 and 8
	const auto [from, to] = seabed::FarCornerSpan({16, 5}, coarseAtXEnd);
	EXPECT_EQ(from, glm::ivec2(16, 4));
	EXPECT_EQ(to, glm::ivec2(16, 8));
	// On a coarse corner, or on a side next to a block or a fine tile, the corner is its own
	const auto [onFrom, onTo] = seabed::FarCornerSpan({16, 8}, coarseAtXEnd);
	EXPECT_EQ(onFrom, onTo);
	const auto [freeFrom, freeTo] = seabed::FarCornerSpan({0, 5}, coarseAtXEnd);
	EXPECT_EQ(freeFrom, glm::ivec2(0, 5));
	EXPECT_EQ(freeTo, glm::ivec2(0, 5));
}

TEST(Underwater, NoiseMatchesTheShaderAtItsCorners)
{
	// At a whole point the noise is the hash there; between points it stays inside 0 to 1
	EXPECT_FLOAT_EQ(underwater::Noise({3.0f, 7.0f}), underwater::Hash({3.0f, 7.0f}));
	for (float x = 0.0f; x < 20.0f; x += 0.37f)
	{
		const float value = underwater::Noise({x, x * 0.7f + 2.0f});
		EXPECT_GE(value, 0.0f);
		EXPECT_LE(value, 1.0f);
	}
}

TEST(Underwater, CliffCrashesComeOnceAWave)
{
	auto waves = underwater::WavesFor(0.0f, 0.0f);
	const glm::vec2 foot {3020.0f, 2110.0f};
	// A calm sea: a crash every 8 seconds
	int starts = 0;
	auto before = underwater::CliffCrashAt(foot, waves, 0.0f, 1.0f);
	for (float t = 0.01f; t <= 80.05f; t += 0.01f)
	{
		waves.shorePhase = underwater::AdvanceShorePhase(waves.shorePhase, 0.0f, 0.01f);
		const auto now = underwater::CliffCrashAt(foot, waves, 0.0f, 1.0f);
		EXPECT_GE(now.since, 0.0f);
		starts += underwater::CrashStarts(before, now) ? 1 : 0;
		before = now;
	}
	EXPECT_EQ(starts, 10);
}

TEST(Underwater, CliffCrashesAreStrongerAtHighTideAndAtCliffs)
{
	const auto waves = underwater::WavesFor(0.0f, 0.0f);
	const glm::vec2 foot {3020.0f, 2110.0f};
	const auto high = underwater::CliffCrashAt(foot, waves, 0.0f, 1.0f);
	const auto low = underwater::CliffCrashAt(foot, waves, -underwater::k_LowestTide, 1.0f);
	const auto flat = underwater::CliffCrashAt(foot, waves, 0.0f, 0.0f);
	EXPECT_GT(high.power, low.power);
	EXPECT_NEAR(low.power / high.power, 0.7f, 1e-4f);
	EXPECT_FLOAT_EQ(flat.power, 0.0f);
	EXPECT_GT(high.power, 0.0f);
}

TEST(Underwater, OnlyNearAndSpreadCliffFeetAreHeard)
{
	const std::vector<glm::vec4> feet {
	    {0.0f, 0.0f, 1.0f, 0.0f},   {10.0f, 0.0f, 1.0f, 0.0f},  {100.0f, 0.0f, 1.0f, 0.0f},
	    {200.0f, 0.0f, 1.0f, 0.0f}, {300.0f, 0.0f, 1.0f, 0.0f}, {900.0f, 0.0f, 1.0f, 0.0f},
	};
	const auto heard = underwater::HeardCliffFeet(feet, {0.0f, 0.0f}, 3, 60.0f, 400.0f);
	// The foot 10 away is too near the first; the foot 900 away is too far
	EXPECT_EQ(heard, (std::vector<size_t> {0, 2, 3}));
	EXPECT_TRUE(underwater::HeardCliffFeet(feet, {5000.0f, 0.0f}, 3, 60.0f, 400.0f).empty());
}

TEST(Underwater, ShoreIsBlendedBetweenCorners)
{
	const std::vector<glm::vec4> shore {
	    {0.0f, 1.0f, 0.0f, 0.0f}, {10.0f, 1.0f, 0.0f, 0.0f}, {20.0f, 0.0f, 0.0f, 0.0f}, {30.0f, 0.0f, 0.0f, 0.0f}};
	const std::vector<float> cliff {0.0f, 1.0f, 0.0f, 0.0f};
	const auto middle = underwater::ShoreAt(shore, cliff, {2, 2}, 10.0f, {5.0f, 5.0f});
	EXPECT_FLOAT_EQ(middle.x, 15.0f);
	// The second corner is at the foot of a cliff: its direction is half as long
	EXPECT_FLOAT_EQ(middle.y, 0.375f);
	// No direction to the coast is the foot of a cliff, a full one a beach
	EXPECT_FLOAT_EQ(underwater::ShoreCliff({0.0f, 0.0f, 0.0f, 0.0f}), 1.0f);
	EXPECT_FLOAT_EQ(underwater::ShoreCliff({0.0f, 1.0f, 0.0f, 0.0f}), 0.0f);
TEST(Seabed, TheOriginalCoastStaysAtTheWater)
{
	// Land, then the original game's sea-level band of altitudes 3, 2 and 1, then the open sea
	constexpr glm::ivec2 k_Size {40, 3};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		for (int x = 0; x < 10; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 8;
		}
		altitudes[static_cast<size_t>(z * k_Size.x + 10)] = 3;
		altitudes[static_cast<size_t>(z * k_Size.x + 11)] = 2;
		altitudes[static_cast<size_t>(z * k_Size.x + 12)] = 1;
	}
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto depth = [&bed](int x) { return bed.depth[static_cast<size_t>(bed.size.x + x)]; };
	EXPECT_FLOAT_EQ(depth(9), 0.0f);
	// The water's edge at high tide is at the corners of altitude 3, and the band goes down a little
	EXPECT_FLOAT_EQ(depth(10), seabed::ShallowDepth(3));
	EXPECT_FLOAT_EQ(depth(11), seabed::ShallowDepth(2));
	EXPECT_FLOAT_EQ(depth(12), seabed::ShallowDepth(1));
	EXPECT_LT(depth(10), depth(11));
	EXPECT_LT(depth(11), depth(12));
	// A creature can walk on the cell from altitude 1 to the open sea: there the water only covers its feet
	EXPECT_LE(depth(13), seabed::k_WadeDepth);
	// Past it the sea bed goes on down
	EXPECT_GT(depth(30), 1.0f);
}

TEST(Seabed, OnlyWalkableCellsAreShallow)
{
	EXPECT_TRUE(seabed::Walkable(0, 0, 0, 1));
	// All four corners at the bottom are deep sea
	EXPECT_FALSE(seabed::Walkable(0, 0, 0, 0));
	// Too steep for a creature: more than ten units of rise across the cell
	EXPECT_FALSE(seabed::Walkable(0, 0, 0, 30));
	EXPECT_TRUE(seabed::Walkable(0, 0, 0, 14));
}

TEST(Seabed, ABeachGoesOnDownGentlyUnderTheWater)
{
	// The same low coast twice, one of them a beach of sand
	constexpr glm::ivec2 k_Size {120, 3};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	for (int z = 0; z < k_Size.y; ++z)
	{
		for (int x = 0; x < 5; ++x)
		{
			altitudes[static_cast<size_t>(z * k_Size.x + x)] = 12;
		}
	}
	std::vector<float> sand(altitudes.size(), 1.0f);
	const auto rock = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	const auto beach = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f, sand);
	const auto depthOf = [](const seabed::Seabed& bed, int x) { return bed.depth[static_cast<size_t>(bed.size.x + x)]; };
	// Fifteen cells out the beach is still shallower than the other coast, at about its own grade
	EXPECT_LT(depthOf(beach, 4 + 15), depthOf(rock, 4 + 15));
	EXPECT_LT(depthOf(beach, 4 + 15), 150.0f * seabed::k_BeachSlope + 1.0f);
	// The grade does not step: each cell out is a little deeper
	for (int x = 6; x < 30; ++x)
	{
		EXPECT_GE(depthOf(beach, x + 1), depthOf(beach, x) - 0.05f) << x;
	}
}

TEST(Seabed, TheBeachIsTheShareOfSand)
{
	lnd::LNDCountry country {};
	country.materials.at(5) = {.indices = {0, 1}, .coefficient = 64};
	country.materials.at(9) = {.indices = {1, 1}, .coefficient = 128};
	const std::vector<uint16_t> types {static_cast<uint16_t>(TerrainMaterialType::Sand),
	                                   static_cast<uint16_t>(TerrainMaterialType::Grass)};
	// The first material weighs the coefficient out of 256
	EXPECT_FLOAT_EQ(seabed::BeachShare(country, 5, types), 0.25f);
	EXPECT_FLOAT_EQ(seabed::BeachShare(country, 9, types), 0.0f);
	// A material that the land does not have is not sand
	country.materials.at(2) = {.indices = {7, 7}, .coefficient = 256};
	EXPECT_FLOAT_EQ(seabed::BeachShare(country, 2, types), 0.0f);
}

TEST(Seabed, TheShelfFromTheCoastHasNoSteps)
{
	for (const float slope : {0.02f, 0.1f, 0.3f, 0.6f, 2.0f, 6.0f})
	{
		float last = seabed::ShelfFromCoastLine(0.0f, slope);
		EXPECT_FLOAT_EQ(last, 0.0f);
		for (float from = 0.5f; from < 200.0f; from += 0.5f)
		{
			const float depth = seabed::ShelfFromCoastLine(from, slope);
			EXPECT_GE(depth, last) << slope << " " << from;
			EXPECT_LT(depth - last, 0.5f * std::max(slope, 0.05f) + 0.01f) << slope << " " << from;
			last = depth;
		}
	}
	// A gentle coast only covers a creature's feet at the end of the shallows
	EXPECT_NEAR(seabed::ShelfFromCoastLine(seabed::k_ShallowsWidth, 0.1f), seabed::k_WadeDepth, 1e-4f);
	// A cliff is deep at once
	EXPECT_GT(seabed::ShelfFromCoastLine(5.0f, 6.0f), 20.0f);
}

TEST(Underwater, WaterspoutsComeOnlyInAStormAndStayAtSea)
{
	// The sea is everything past x = 0, the land the rest
	const auto seaDistance = [](glm::vec2 point) { return point.x; };
	EXPECT_TRUE(underwater::WaterspoutsAt(30.0f, 0.2f, {0.0f, 0.0f}, seaDistance).empty());
	size_t seen = 0;
	for (float seconds = 0.0f; seconds < 600.0f; seconds += 5.0f)
	{
		const auto spouts = underwater::WaterspoutsAt(seconds, 1.0f, {0.0f, 0.0f}, seaDistance);
		EXPECT_LE(spouts.size(), underwater::k_MostWaterspouts);
		for (const auto& spout : spouts)
		{
			EXPECT_GE(spout.position.x, underwater::k_WaterspoutSeaRoom);
			EXPECT_GE(spout.strength, 0.0f);
			EXPECT_LE(spout.strength, 1.0f);
		}
		seen += spouts.size();
	}
	EXPECT_GT(seen, 0u);
}

TEST(Underwater, AWaterspoutDriftsSlowly)
{
	const auto seaDistance = [](glm::vec2) { return 1000.0f; };
	const auto before = underwater::WaterspoutsAt(20.0f, 1.0f, {0.0f, 0.0f}, seaDistance);
	const auto after = underwater::WaterspoutsAt(20.5f, 1.0f, {0.0f, 0.0f}, seaDistance);
	ASSERT_EQ(before.size(), after.size());
	for (size_t i = 0; i < before.size(); ++i)
	{
		EXPECT_LT(glm::length(after[i].position - before[i].position), 2.0f);
	}
// The far sea: the cube of the far scene, the long waves and the waves that each pixel shows

TEST(UnderwaterFarSea, EnvironmentFacesSkipTheFaceThatLooksDown)
{
	std::array<int, underwater::k_EnvironmentFaces> drawn {};
	uint8_t face = 0;
	for (int i = 0; i < 50; ++i)
	{
		++drawn.at(face);
		face = underwater::NextEnvironmentFace(face);
	}
	EXPECT_EQ(drawn.at(underwater::k_EnvironmentFaceDown), 0);
	for (uint8_t i = 0; i < underwater::k_EnvironmentFaces; ++i)
	{
		if (i != underwater::k_EnvironmentFaceDown)
		{
			EXPECT_EQ(drawn.at(i), 10);
		}
	}
}

TEST(UnderwaterFarSea, OnlyAJumpRestartsTheFramesBefore)
{
	const underwater::FrameLight noon {
	    .towardsLight = {0.3f, 0.9f, 0.3f}, .skyColour = {0.5f, 0.7f, 0.9f}, .eye = {100.0f, 50.0f, 100.0f}};
	// One frame of the usual day: the sun turns a little, the sky changes a little, the eye moves a little
	auto next = noon;
	next.towardsLight = {0.31f, 0.9f, 0.3f};
	next.skyColour += glm::vec3(0.01f);
	next.eye += glm::vec3(20.0f, 0.0f, 0.0f);
	EXPECT_FALSE(underwater::LightJumped(noon, next));
	// A jump to dusk: the sun goes low and the sky goes red
	auto dusk = noon;
	dusk.towardsLight = {0.9f, 0.1f, 0.2f};
	EXPECT_TRUE(underwater::LightJumped(noon, dusk));
	auto red = noon;
	red.skyColour = {0.8f, 0.3f, 0.2f};
	EXPECT_TRUE(underwater::LightJumped(noon, red));
	// The camera jumps to the other side of the map
	auto far = noon;
	far.eye = {3000.0f, 50.0f, 2000.0f};
	EXPECT_TRUE(underwater::LightJumped(noon, far));
}

TEST(UnderwaterFarSea, EnvironmentFacesAreSquareToEachOther)
{
	for (uint8_t i = 0; i < underwater::k_EnvironmentFaces; ++i)
	{
		const auto axes = underwater::EnvironmentFaceAxesOf(i);
		EXPECT_NEAR(glm::dot(axes.forward, axes.up), 0.0f, 1e-6f);
		// Each face looks along its own axis, the positive one first
		const int axis = i / 2;
		EXPECT_NEAR(axes.forward[axis], i % 2 == 0 ? 1.0f : -1.0f, 1e-6f);
	}
	const auto centre = underwater::EnvironmentCentre({100.0f, 300.0f, 200.0f}, -1.8f);
	EXPECT_FLOAT_EQ(centre.x, 100.0f);
	EXPECT_FLOAT_EQ(centre.z, 200.0f);
	EXPECT_GT(centre.y, -1.8f);
	EXPECT_LT(centre.y, 2.0f);
}

TEST(UnderwaterFarSea, LongWavesAreGentleAndGrowInAStorm)
{
	const auto calm = underwater::FarWaveTable(underwater::WavesFor(0.0f, 0.5f));
	const auto storm = underwater::FarWaveTable(underwater::WavesFor(1.0f, 0.5f));
	const auto longestWind = underwater::WaveTable(underwater::WavesFor(0.0f, 0.5f)).at(2).y;
	for (size_t i = 0; i < calm.size(); ++i)
	{
		EXPECT_GT(calm.at(i).y, longestWind);
		// Gentle: the steepness of a calm long wave is under 0.02
		EXPECT_LT(calm.at(i).z * 2.0f * std::numbers::pi_v<float> / calm.at(i).y, 0.02f);
		EXPECT_GT(storm.at(i).z, calm.at(i).z * 3.0f);
		EXPECT_GE(storm.at(i).y, calm.at(i).y);
	}
}

TEST(UnderwaterFarSea, TheLongWavesAreInTheHeightOfTheSea)
{
	// The things that float ride the same surface as the shaders draw: the long waves add to the height
	const auto waves = underwater::WavesFor(0.5f, 0.3f);
	float lowest = 1e9f;
	float highest = -1e9f;
	for (int x = 0; x < 200; ++x)
	{
		const float height = underwater::WavesAt({static_cast<float>(x) * 7.0f, 40.0f}, 0.0f, waves).height;
		lowest = std::min(lowest, height);
		highest = std::max(highest, height);
	}
	float farOnly = 0.0f;
	for (const auto& wave : underwater::FarWaveTable(waves))
	{
		farOnly += wave.z;
	}
	EXPECT_GT(highest - lowest, farOnly * 0.5f);
}

TEST(UnderwaterFarSea, APixelKeepsTheWavesItCanShow)
{
	// A wave of many pixels keeps all of its height and slope, and adds no roughness
	const auto big = underwater::FilterWave(100.0f, 0.3f, 1.0f);
	EXPECT_FLOAT_EQ(big.height, 1.0f);
	EXPECT_FLOAT_EQ(big.slope, 1.0f);
	EXPECT_FLOAT_EQ(big.variance, 0.0f);
	// A wave under a pixel shows nothing, and all of its slope goes into the roughness
	const auto small = underwater::FilterWave(1.0f, 0.02f, 2.0f);
	EXPECT_FLOAT_EQ(small.height, 0.0f);
	EXPECT_FLOAT_EQ(small.slope, 0.0f);
	const float steepness = 0.02f * 2.0f * std::numbers::pi_v<float>;
	EXPECT_NEAR(small.variance, 0.5f * steepness * steepness, 1e-6f);
	// Between the two, the normal keeps the slope longer than the surface keeps the height
	const auto middle = underwater::FilterWave(5.0f, 0.1f, 2.0f);
	EXPECT_LT(middle.height, middle.slope);
	EXPECT_GT(middle.variance, 0.0f);
}

TEST(UnderwaterFarSea, TheRoughnessGrowsWithTheWavesAPixelCannotShow)
{
	const float calm = underwater::FilteredRoughness(0.0f);
	EXPECT_GT(calm, 0.0f);
	EXPECT_LT(calm, 0.1f);
	EXPECT_GT(underwater::FilteredRoughness(0.01f), calm);
	EXPECT_GT(underwater::FilteredRoughness(0.1f), underwater::FilteredRoughness(0.01f));
	EXPECT_LE(underwater::FilteredRoughness(10.0f), 1.0f);
}

// The storm on the sea: the rogue wave and the lightning

namespace
{
// The rogue waves over a long time in a storm, with the sea everywhere past x = 0
std::vector<underwater::RogueWave> RogueWavesOver(float seconds, float storm, bool firstCertain = false)
{
	const auto seaDistance = [](glm::vec2 point) { return point.x; };
	const auto waves = underwater::WavesFor(storm, 0.0f);
	std::vector<underwater::RogueWave> seen;
	for (float at = 0.0f; at < seconds; at += 1.0f)
	{
		if (const auto rogue = underwater::RogueWaveAt(at, waves, {1500.0f, 0.0f}, seaDistance, firstCertain))
		{
			seen.push_back(*rogue);
		}
	}
	return seen;
}
} // namespace

TEST(UnderwaterStorm, RogueWavesComeOnlyInAStrongStorm)
{
	EXPECT_TRUE(RogueWavesOver(3000.0f, 0.0f).empty());
	EXPECT_TRUE(RogueWavesOver(3000.0f, 0.5f).empty());
	const auto storm = RogueWavesOver(3000.0f, 1.0f);
	EXPECT_FALSE(storm.empty());
	// Now and then: never more than its life in each period
	EXPECT_LE(storm.size(), static_cast<size_t>(3000.0f / underwater::k_RoguePeriod * (underwater::k_RogueSeconds + 1.0f)));
}

TEST(UnderwaterStorm, TheDebugStormHasARogueWaveInItsFirstPeriod)
{
	const auto seaDistance = [](glm::vec2) { return 1000.0f; };
	const auto waves = underwater::WavesFor(1.0f, 0.0f);
	EXPECT_TRUE(underwater::RogueWaveAt(10.0f, waves, {0.0f, 0.0f}, seaDistance, true).has_value());
}

TEST(UnderwaterStorm, ARogueWaveIsTwoToThreeTimesTheStormsWaves)
{
	const auto waves = underwater::WavesFor(1.0f, 0.0f);
	const float significant = underwater::SignificantWaveHeight(waves);
	EXPECT_GT(significant, underwater::SignificantWaveHeight(underwater::WavesFor(0.0f, 0.0f)));
	for (const auto& rogue : RogueWavesOver(3000.0f, 1.0f))
	{
		if (rogue.strength < 0.05f)
		{
			continue;
		}
		// The height from its crest to the trough in front of it, at full strength
		const float height = rogue.crest * 1.5f / rogue.strength;
		EXPECT_GE(height, 2.0f * significant - 1e-3f);
		EXPECT_LE(height, 3.0f * significant + 1e-3f);
		EXPECT_LE(rogue.strength, 1.0f);
	}
}

TEST(UnderwaterStorm, ARogueWaveStaysOutAtSeaAndDiesBeforeTheCoast)
{
	for (const auto& rogue : RogueWavesOver(3000.0f, 1.0f))
	{
		const glm::vec2 across {-rogue.direction.y, rogue.direction.x};
		EXPECT_GE(rogue.position.x, underwater::k_RogueSeaRoom - 1.0f);
		EXPECT_GE((rogue.position + across * rogue.halfWidth).x, underwater::k_RogueSeaRoom - 1.0f);
		EXPECT_GE((rogue.position - across * rogue.halfWidth).x, underwater::k_RogueSeaRoom - 1.0f);
	}
	// Its height is nothing near the coast and in shallow water, whatever the wave
	const underwater::RogueWave rogue {.position = {0.0f, 0.0f}, .crest = 8.0f};
	EXPECT_FLOAT_EQ(underwater::RogueWaveHeight({0.0f, 0.0f}, rogue, underwater::k_RogueShoreNear - 1.0f, 50.0f).height, 0.0f);
	EXPECT_FLOAT_EQ(underwater::RogueWaveHeight({0.0f, 0.0f}, rogue, 1000.0f, 2.0f).height, 0.0f);
	// At its crest the troughs take off a little
	EXPECT_NEAR(underwater::RogueWaveHeight({0.0f, 0.0f}, rogue, 1000.0f, 50.0f).height, 8.0f, 0.1f);
}

TEST(UnderwaterStorm, ARogueWaveTravelsWithTheSpeedOfItsLength)
{
	const auto seaDistance = [](glm::vec2) { return 1000.0f; };
	const auto waves = underwater::WavesFor(1.0f, 0.0f);
	const auto before = underwater::RogueWaveAt(3.0f, waves, {0.0f, 0.0f}, seaDistance, true);
	const auto after = underwater::RogueWaveAt(4.0f, waves, {0.0f, 0.0f}, seaDistance, true);
	ASSERT_TRUE(before.has_value());
	ASSERT_TRUE(after.has_value());
	const float speed = 0.8f * std::sqrt(9.8f * before->length / (2.0f * std::numbers::pi_v<float>));
	EXPECT_NEAR(glm::dot(after->position - before->position, before->direction), speed, 1e-3f);
	EXPECT_GT(after->crest, before->crest);
}

TEST(UnderwaterStorm, TheRogueWavesSlopeIsTheRiseOfItsHeight)
{
	const underwater::RogueWave rogue {.position = {10.0f, -5.0f},
	                                   .direction = glm::normalize(glm::vec2(0.6f, 0.8f)),
	                                   .crest = 7.0f,
	                                   .length = 110.0f,
	                                   .halfWidth = 120.0f,
	                                   .bend = 0.2f};
	constexpr float k_Step = 0.01f;
	for (const glm::vec2 point : {glm::vec2(10.0f, -5.0f), glm::vec2(18.0f, 3.0f), glm::vec2(-30.0f, 40.0f),
	                              glm::vec2(60.0f, -90.0f), glm::vec2(4.0f, -14.0f)})
	{
		const auto sample = underwater::RogueWaveHeight(point, rogue, 1000.0f, 50.0f);
		const float east = underwater::RogueWaveHeight(point + glm::vec2(k_Step, 0.0f), rogue, 1000.0f, 50.0f).height;
		const float west = underwater::RogueWaveHeight(point - glm::vec2(k_Step, 0.0f), rogue, 1000.0f, 50.0f).height;
		const float north = underwater::RogueWaveHeight(point + glm::vec2(0.0f, k_Step), rogue, 1000.0f, 50.0f).height;
		const float south = underwater::RogueWaveHeight(point - glm::vec2(0.0f, k_Step), rogue, 1000.0f, 50.0f).height;
		EXPECT_NEAR(sample.slope.x, (east - west) / (2.0f * k_Step), 0.02f);
		EXPECT_NEAR(sample.slope.y, (north - south) / (2.0f * k_Step), 0.02f);
	}
	// The face in front of the crest is steeper than its back
	const auto face = underwater::RogueWaveHeight(rogue.position + rogue.direction * 6.0f, rogue, 1000.0f, 50.0f);
	const auto back = underwater::RogueWaveHeight(rogue.position - rogue.direction * 15.0f, rogue, 1000.0f, 50.0f);
	EXPECT_GT(-glm::dot(face.slope, rogue.direction), glm::dot(back.slope, rogue.direction));
}

TEST(UnderwaterStorm, FloatingThingsRideTheRogueWave)
{
	const auto waves = underwater::WavesFor(1.0f, 0.0f);
	const underwater::RogueWave rogue {.position = {0.0f, 0.0f}, .crest = 8.0f};
	const auto plain = underwater::WavesInDepth({0.0f, 0.0f}, 3.0f, waves, 1000.0f, 50.0f);
	const auto riding = underwater::WavesAt({0.0f, 0.0f}, 3.0f, waves, rogue, 1000.0f, 50.0f);
	EXPECT_FLOAT_EQ(riding.height - plain.height, underwater::RogueWaveHeight({0.0f, 0.0f}, rogue, 1000.0f, 50.0f).height);
	EXPECT_NEAR(riding.height - plain.height, 8.0f, 0.1f);
	const auto none = underwater::WavesAt({0.0f, 0.0f}, 3.0f, waves, std::nullopt, 1000.0f, 50.0f);
	EXPECT_FLOAT_EQ(none.height, plain.height);
	// The shaders take the wave as two vectors, all zero for none
	const auto uniform = underwater::RogueUniform(rogue);
	EXPECT_FLOAT_EQ(uniform.at(0).w, 8.0f);
	EXPECT_FLOAT_EQ(underwater::RogueUniform(std::nullopt).at(0).w, 0.0f);
}

TEST(UnderwaterStorm, ANewFlashStartsAStrikeOnTheSea)
{
	underwater::SeaStrike strike;
	strike = underwater::TrackStrike(strike, std::nullopt, 0.1f, 0.0f);
	EXPECT_GT(strike.since, underwater::k_StrikeSeconds);
	const underwater::StrikeFlash flash {.position = {100.0f, 50.0f}, .time = 0.0f, .strength = 1.0f, .active = true};
	strike = underwater::TrackStrike(strike, flash, 0.1f, 40.0f);
	EXPECT_FLOAT_EQ(strike.since, 0.0f);
	EXPECT_TRUE(strike.overSea);
	EXPECT_FLOAT_EQ(strike.position.x, 100.0f);
	// The same flash, older, does not start it again
	auto older = flash;
	older.time = 0.1f;
	strike = underwater::TrackStrike(strike, older, 0.1f, 40.0f);
	EXPECT_NEAR(strike.since, 0.1f, 1e-6f);
	// After the flash goes out, the strike gets older
	strike = underwater::TrackStrike(strike, std::nullopt, 1.0f, 0.0f);
	EXPECT_NEAR(strike.since, 1.1f, 1e-5f);
	// A flash on the land does not hit the sea
	strike = underwater::TrackStrike(strike, flash, 0.1f, -20.0f);
	EXPECT_FALSE(strike.overSea);
	EXPECT_FLOAT_EQ(strike.since, 0.0f);
}

TEST(UnderwaterStorm, TheRingOfAStrikeSpreads)
{
	EXPECT_GT(underwater::StrikeRingRadius(0.0f), 0.0f);
	EXPECT_GT(underwater::StrikeRingRadius(1.0f), underwater::StrikeRingRadius(0.5f));
	EXPECT_GT(underwater::StrikeRingRadius(3.0f), underwater::StrikeRingRadius(1.0f));
}

TEST(UnderwaterScale, TheVillagerSetsTheScale)
{
	// An adult man is 1.75 m tall, and the adult male villager is 1.661 units tall
	EXPECT_NEAR(underwater::Metres(1.75f), 1.661f, 1e-4f);
	EXPECT_NEAR(underwater::k_Gravity, 9.81f * underwater::k_UnitsPerMetre, 1e-5f);
}

TEST(UnderwaterWaves, TheWeatherChangesOnlyHowHighTheWavesAre)
{
	// A change of the weather must not move the crests: the lengths stay the same
	const auto calm = underwater::WaveTable(underwater::WavesFor(0.0f, 0.4f));
	const auto storm = underwater::WaveTable(underwater::WavesFor(1.0f, 0.4f));
	for (size_t i = 0; i < calm.size(); ++i)
	{
		EXPECT_FLOAT_EQ(calm.at(i).y, storm.at(i).y);
		EXPECT_GT(storm.at(i).z, calm.at(i).z);
	}
	const auto farCalm = underwater::FarWaveTable(underwater::WavesFor(0.0f, 0.4f));
	const auto farStorm = underwater::FarWaveTable(underwater::WavesFor(1.0f, 0.4f));
	for (size_t i = 0; i < farCalm.size(); ++i)
	{
		EXPECT_FLOAT_EQ(farCalm.at(i).y, farStorm.at(i).y);
	}
}

TEST(UnderwaterWaves, TheShorePhaseGrowsSmoothlyWhenTheWeatherChanges)
{
	// The phase grows at the wave's speed: a jump of the storm changes only how fast it grows from then on
	float phase = 0.0f;
	float storm = 0.0f;
	float most = 0.0f;
	for (int frame = 0; frame < 6000; ++frame)
	{
		storm = frame < 3000 ? std::min(storm + 0.001f, 1.0f) : 0.0f;
		const float next = underwater::AdvanceShorePhase(phase, storm, 0.01f);
		if (next > phase)
		{
			most = std::max(most, next - phase);
		}
		phase = next;
	}
	EXPECT_LE(most, underwater::ShoreOmega(0.0f) * 0.01f + 1e-5f);
	EXPECT_GT(underwater::ShoreOmega(0.0f), underwater::ShoreOmega(1.0f));
}

TEST(UnderwaterWaves, WavesGrowInShallowWaterAndBreak)
{
	const float k = 2.0f * std::numbers::pi_v<float> / underwater::Metres(100.0f);
	EXPECT_FLOAT_EQ(underwater::Shoaling(k, 1000.0f), 1.0f);
	// A little lower between deep and shallow water, then higher in shallow water, as one over the fourth root
	EXPECT_LT(underwater::Shoaling(k, underwater::Metres(15.0f)), 1.0f);
	const float shallow = underwater::Shoaling(k, underwater::Metres(1.0f));
	const float shallower = underwater::Shoaling(k, underwater::Metres(0.25f));
	EXPECT_GT(shallow, 1.0f);
	EXPECT_NEAR(shallower / shallow, std::pow(4.0f, 0.25f), 0.05f);
	EXPECT_FLOAT_EQ(underwater::Shoaling(k, 0.0f), 0.0f);
	// In shallow water no crest is higher than the depth lets it be
	const auto waves = underwater::WavesFor(1.0f, 0.0f);
	for (float x = 0.0f; x < 300.0f; x += 3.0f)
	{
		const auto sample = underwater::WavesInDepth({x, 20.0f}, 5.0f, waves, 20.0f, 1.0f);
		EXPECT_LE(std::abs(sample.height), underwater::BreakingCrest(1.0f) * 1.6f);
	}
}

TEST(UnderwaterWaves, TheWavesVaryMoreFarOut)
{
	float nearLow = 1e9f;
	float nearHigh = 0.0f;
	float farLow = 1e9f;
	float farHigh = 0.0f;
	for (float x = 0.0f; x < 6000.0f; x += 37.0f)
	{
		for (float z = 0.0f; z < 6000.0f; z += 41.0f)
		{
			const float near = underwater::OpenSeaSize({x, z}, 0.0f, 10.0f);
			const float far = underwater::OpenSeaSize({x, z}, 0.0f, 2000.0f);
			nearLow = std::min(nearLow, near);
			nearHigh = std::max(nearHigh, near);
			farLow = std::min(farLow, far);
			farHigh = std::max(farHigh, far);
		}
	}
	EXPECT_GT(farHigh - farLow, (nearHigh - nearLow) + 0.8f);
	EXPECT_GT(farHigh, nearHigh * 1.8f);
}

TEST(Seabed, WaterThatDoesNotJoinTheSeaIsAPond)
{
	// A ring of land with water inside, on a grid of water
	constexpr glm::ivec2 k_Size {12, 12};
	std::vector<bool> land(144, false);
	for (int z = 3; z <= 8; ++z)
	{
		for (int x = 3; x <= 8; ++x)
		{
			land[static_cast<size_t>(z * 12 + x)] = x == 3 || x == 8 || z == 3 || z == 8;
		}
	}
	const auto pond = seabed::Ponds(land, k_Size);
	EXPECT_GT(pond[static_cast<size_t>(5 * 12 + 5)], 0.9f);
	EXPECT_FLOAT_EQ(pond[0], 0.0f);
	EXPECT_FLOAT_EQ(pond[static_cast<size_t>(5 * 12 + 1)], 0.0f);
	// The texel keeps the pond and no cliff
	const glm::vec4 shore {3.0f, 1.0f, 0.0f, -1.0f};
	EXPECT_NEAR(underwater::ShorePond(underwater::ShoreTexel(shore, 0.0f, 1.0f)), 1.0f, 1e-5f);
	EXPECT_FLOAT_EQ(underwater::ShoreCliff(underwater::ShoreTexel(shore, 0.0f, 1.0f)), 0.0f);
	EXPECT_FLOAT_EQ(underwater::ShorePond(underwater::ShoreTexel(shore, 1.0f, 0.0f)), 0.0f);
}

TEST(UnderwaterQuality, LowerTiersDropOnlyThePartsWithAStandIn)
{
	using underwater::Effect;
	using underwater::Quality;
	for (uint8_t i = 0; i < static_cast<uint8_t>(Effect::_Count); ++i)
	{
		EXPECT_TRUE(underwater::InQuality(static_cast<Effect>(i), Quality::High));
	}
	EXPECT_FALSE(underwater::InQuality(Effect::Environment, Quality::Medium));
	EXPECT_TRUE(underwater::InQuality(Effect::Reflections, Quality::Medium));
	EXPECT_FALSE(underwater::InQuality(Effect::Reflections, Quality::Low));
	// The water itself, its waves and its foam stay in every tier
	EXPECT_TRUE(underwater::InQuality(Effect::Waves, Quality::Low));
	EXPECT_TRUE(underwater::InQuality(Effect::Foam, Quality::Low));
	EXPECT_EQ(underwater::NextQuality(Quality::Low), Quality::High);
	EXPECT_EQ(underwater::NextQuality(Quality::High), Quality::Medium);
}

TEST(UnderwaterQuality, AProfileGoesToTheShadersAsTwoVectors)
{
	const auto pond = underwater::ProfileUniform(underwater::k_PondProfile);
	EXPECT_FLOAT_EQ(pond.at(0).x, underwater::k_PondProfile.absorption.x);
	EXPECT_FLOAT_EQ(pond.at(1).w, underwater::k_PondProfile.roughness);
	// A pond takes the red first (green-teal water) and has no waves
	EXPECT_GT(underwater::k_PondProfile.absorption.x, underwater::k_PondProfile.absorption.y);
	EXPECT_FLOAT_EQ(underwater::k_PondProfile.waveScale, 0.0f);
}

TEST(Underwater, TheTiltOfTheWindSeaChangesItsLengthsAndHasItsSlope)
{
	using namespace openblack::graphics;
	// Over 0 the long waves are higher and the short waves lower; at the middle length nothing changes
	float rate = 0.0f;
	EXPECT_GT(underwater::TiltScale(1.0f, 30.0f, rate), 1.0f);
	EXPECT_LT(underwater::TiltScale(1.0f, 4.0f, rate), 1.0f);
	EXPECT_NEAR(underwater::TiltScale(-0.6f, 10.0f * underwater::k_UnitsPerMetre, rate), 1.0f, 1e-5f);
	// The slope agrees with the tilt's change
	constexpr float k_Step = 0.05f;
	for (const glm::vec2 point : {glm::vec2(100.0f, 200.0f), glm::vec2(3400.0f, 2250.0f), glm::vec2(-50.0f, 900.0f)})
	{
		const auto here = underwater::WaveTiltAt(point, 12.0f);
		EXPECT_LE(std::abs(here.tilt), 1.0f);
		const float east = underwater::WaveTiltAt(point + glm::vec2(k_Step, 0.0f), 12.0f).tilt;
		const float west = underwater::WaveTiltAt(point - glm::vec2(k_Step, 0.0f), 12.0f).tilt;
		const float north = underwater::WaveTiltAt(point + glm::vec2(0.0f, k_Step), 12.0f).tilt;
		const float south = underwater::WaveTiltAt(point - glm::vec2(0.0f, k_Step), 12.0f).tilt;
		EXPECT_NEAR(here.slope.x, (east - west) / (2.0f * k_Step), 1e-3f);
		EXPECT_NEAR(here.slope.y, (north - south) / (2.0f * k_Step), 1e-3f);
	}
}

TEST(UnderwaterWaves, NoWaveIsSteeperThanTheSeaHolds)
{
	// The cap keeps a low wave as it is, never goes over the limit, and its rate agrees with its change
	float rate = 0.0f;
	EXPECT_NEAR(underwater::CapSteepness(0.01f, 1.0f, rate), 0.01f, 1e-4f);
	EXPECT_LT(underwater::CapSteepness(50.0f, 1.0f, rate), 1.0f);
	const float low = underwater::CapSteepness(0.7f - 1e-3f, 1.0f, rate);
	const float high = underwater::CapSteepness(0.7f + 1e-3f, 1.0f, rate);
	[[maybe_unused]] const float middle = underwater::CapSteepness(0.7f, 1.0f, rate);
	EXPECT_NEAR(rate, (high - low) / 2e-3f, 1e-3f);
	// Over a wide patch of the open sea the surface stays gentle: no faces that are nearly upright
	for (const float storm : {0.0f, 1.0f})
	{
		const auto waves = underwater::WavesFor(storm, 0.3f);
		float steepest = 0.0f;
		for (float x = 3000.0f; x < 3200.0f; x += 1.3f)
		{
			for (float z = 2000.0f; z < 2200.0f; z += 1.7f)
			{
				const auto sample = underwater::WavesInDepth({x, z}, 47.0f, waves, 1000.0f, 200.0f);
				steepest = std::max(steepest, glm::length(sample.slope));
			}
		}
		EXPECT_LT(steepest, storm > 0.5f ? 2.2f : 1.3f) << "storm " << storm;
	}
	// The slope is the change of the height, with the cap. The slope leaves out the slow change of the sets and
	// patches, so a small difference stays.
	const auto waves = underwater::WavesFor(0.4f, 0.3f);
	constexpr float k_Step = 0.01f;
	for (const glm::vec2 point : {glm::vec2(3100.0f, 2050.0f), glm::vec2(812.0f, 4410.0f), glm::vec2(2500.0f, 2500.0f)})
	{
		const auto here = underwater::WavesInDepth(point, 9.0f, waves, 1000.0f, 200.0f);
		const auto east = underwater::WavesInDepth(point + glm::vec2(k_Step, 0.0f), 9.0f, waves, 1000.0f, 200.0f);
		const auto west = underwater::WavesInDepth(point - glm::vec2(k_Step, 0.0f), 9.0f, waves, 1000.0f, 200.0f);
		const auto north = underwater::WavesInDepth(point + glm::vec2(0.0f, k_Step), 9.0f, waves, 1000.0f, 200.0f);
		const auto south = underwater::WavesInDepth(point - glm::vec2(0.0f, k_Step), 9.0f, waves, 1000.0f, 200.0f);
		EXPECT_NEAR(here.slope.x, (east.height - west.height) / (2.0f * k_Step), 0.05f);
		EXPECT_NEAR(here.slope.y, (north.height - south.height) / (2.0f * k_Step), 0.05f);
	}
}

TEST(Seabed, TheDistanceToTheCoastIsRound)
{
	// One corner of land in the middle of the sea: at the same straight distance, all directions get the same
	// distance to the coast, so the crests of the shore wave are round and have no corners
	constexpr glm::ivec2 k_Size {81, 81};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Size.x * k_Size.y), 0);
	altitudes[static_cast<size_t>(40 * k_Size.x + 40)] = 20;
	const auto bed = seabed::Build(altitudes, k_Size, {0.0f, 0.0f}, 10.0f);
	ASSERT_EQ(bed.shore.size(), altitudes.size());
	const auto distanceAt = [&bed](float angle, float cells) {
		const int x = 40 + static_cast<int>(std::lround(std::cos(angle) * cells));
		const int z = 40 + static_cast<int>(std::lround(std::sin(angle) * cells));
		const float exact = std::hypot(static_cast<float>(x - 40), static_cast<float>(z - 40));
		return bed.shore[static_cast<size_t>(z * bed.size.x + x)].x - exact * bed.spacing;
	};
	// 0, 22.5 and 45 degrees: a distance that steps from corner to corner is about 8 % too long at 22.5 degrees
	const float straight = distanceAt(0.0f, 20.0f);
	EXPECT_NEAR(distanceAt(0.3927f, 20.0f), straight, 4.0f);
	EXPECT_NEAR(distanceAt(0.7854f, 20.0f), straight, 4.0f);
	// Near the coast the distance is not blurred
	EXPECT_NEAR(bed.shore[static_cast<size_t>(40 * bed.size.x + 42)].x, 15.0f, 2.5f);
}

TEST(UnderwaterWaves, WhiteHorsesGrowWithTheWind)
{
	// The share of the open sea under white horses: few on a calm day, more in a wind, many in a storm, near the
	// average cover that a far pixel shows
	std::array<float, 3> shares {};
	constexpr std::array<float, 3> k_Storms {0.0f, 0.35f, 1.0f};
	for (size_t i = 0; i < k_Storms.size(); ++i)
	{
		const auto waves = underwater::WavesFor(k_Storms.at(i), 0.3f);
		float sum = 0.0f;
		int count = 0;
		for (float x = 2000.0f; x < 2400.0f; x += 2.3f)
		{
			for (float z = 2000.0f; z < 2300.0f; z += 2.9f)
			{
				const auto sample = underwater::WavesInDepth({x, z}, 20.0f, waves, 1000.0f, 200.0f);
				sum += underwater::WhitecapShare(sample.whitecap, k_Storms.at(i));
				++count;
			}
		}
		shares.at(i) = sum / static_cast<float>(count);
		EXPECT_LT(shares.at(i), underwater::WhitecapCover(k_Storms.at(i)) * 2.0f + 0.005f) << "storm " << k_Storms.at(i);
		EXPECT_GT(shares.at(i), underwater::WhitecapCover(k_Storms.at(i)) / 2.0f) << "storm " << k_Storms.at(i);
	}
	EXPECT_LT(shares[0], 0.02f);
	EXPECT_LT(shares[0], shares[1]);
	EXPECT_LT(shares[1], shares[2]);
	EXPECT_GT(shares[2], 0.04f);
}

TEST(UnderwaterWaves, TheChopOfTheWindHasPointedCrestsAndGrowsInAStorm)
{
	// The chop stays about its mean, has narrow crests and broad troughs, and a storm makes it higher
	const auto range = [](float storm, float& mean, float& highShare) {
		const auto waves = underwater::WavesFor(storm, 0.3f);
		float low = 1e9f;
		float high = -1e9f;
		float sum = 0.0f;
		std::vector<float> heights;
		for (float x = 0.0f; x < 120.0f; x += 0.37f)
		{
			for (float z = 0.0f; z < 120.0f; z += 0.41f)
			{
				const float h = underwater::ChopAt({x, z}, 4.0f, waves, underwater::k_ChopGeometryOctaves);
				heights.push_back(h);
				low = std::min(low, h);
				high = std::max(high, h);
				sum += h;
			}
		}
		mean = sum / static_cast<float>(heights.size());
		// The share of the points in the top half of the range: small for narrow crests
		const float middle = 0.5f * (low + high);
		highShare = static_cast<float>(std::ranges::count_if(heights, [middle](float h) { return h > middle; })) /
		            static_cast<float>(heights.size());
		return high - low;
	};
	float calmMean = 0.0f;
	float calmHigh = 0.0f;
	float stormMean = 0.0f;
	float stormHigh = 0.0f;
	const float calm = range(0.0f, calmMean, calmHigh);
	const float storm = range(1.0f, stormMean, stormHigh);
	EXPECT_GT(calm, 0.0f);
	EXPECT_GT(storm, calm * 2.0f);
	EXPECT_LT(std::abs(calmMean), calm * 0.1f);
	EXPECT_LT(calmHigh, 0.4f);
	// No waves, no chop
	auto still = underwater::WavesFor(0.0f, 0.3f);
	still.scale = 0.0f;
	EXPECT_FLOAT_EQ(underwater::ChopAt({10.0f, 20.0f}, 3.0f, still, 5), 0.0f);
}

TEST(UnderwaterSeabed, TheTestbedsDeepSeaHasRoomForTheJellyfish)
{
	// The testbed's land as the experiment reads it, a corner a value
	constexpr int k_Corners = openblack::flat_land::k_CellsPerSide + 1;
	const glm::ivec2 size {k_Corners, k_Corners};
	std::vector<uint8_t> altitudes(static_cast<size_t>(k_Corners) * static_cast<size_t>(k_Corners));
	for (int z = 0; z < k_Corners; ++z)
	{
		for (int x = 0; x < k_Corners; ++x)
		{
			altitudes[static_cast<size_t>(z) * static_cast<size_t>(k_Corners) + static_cast<size_t>(x)] =
			    openblack::flat_land::Altitude(x, z);
		}
	}
	const auto bed =
	    seabed::Build(altitudes, size, {0.0f, 0.0f}, openblack::flat_land::k_CellSize, {}, seabed::k_EdgeRingCells);
	// The sea bed under the sea.jellyfish_deep scenario's camera, 1906 east and 1908 north of the middle of the map, is
	// deep enough for the jellyfish
	const glm::vec2 eye {4466.1f, 4467.85f};
	EXPECT_GT(bed.DepthAt(eye), underwater::jellyfish::k_LeastDepth + underwater::jellyfish::k_DepthFade);
	// Near the shore the sea is not as deep
	EXPECT_LT(bed.DepthAt({4100.0f, 4100.0f}), underwater::jellyfish::k_LeastDepth);
	// One rises 4 units from the camera, through the camera's depth of 31 units
	const auto found = underwater::jellyfish::Around(eye, 0.0f, 0.0f, [&bed](glm::vec2 point) { return bed.DepthAt(point); });
	ASSERT_FALSE(found.empty());
	const auto& nearest = found.front();
	EXPECT_NEAR(glm::distance(glm::vec2(nearest.position.x, nearest.position.z), eye), 4.0f, 0.2f);
	const float bedUnderIt = bed.DepthAt({nearest.position.x, nearest.position.z});
	EXPECT_LT(underwater::jellyfish::k_TopDepth, 31.0f);
	EXPECT_GT(bedUnderIt - underwater::jellyfish::k_BedGap, 31.0f);
}
