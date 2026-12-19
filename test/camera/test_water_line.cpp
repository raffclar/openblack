/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// EXPERIMENT (not for merge): the camera at the water line stays out of the band of the waves

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "Camera/WaterLine.h"

using namespace openblack;
using namespace openblack::water_line;

namespace
{
// A sea at the height 0, with crests 2 over it, troughs 1.5 under it and a near plane of 2: the band is -4.5 to 5
const Band k_Band = WaveBand(0.0f, 2.0f, 1.5f, 2.0f);
constexpr float k_DeepFloor = -40.0f;
} // namespace

TEST(WaterLine, BandKeepsTheNearPlaneClearOfTheWaves)
{
	EXPECT_FLOAT_EQ(k_Band.top, 5.0f);
	EXPECT_FLOAT_EQ(k_Band.bottom, -4.5f);
}

TEST(WaterLine, CameraOutOfTheBandStays)
{
	EXPECT_FALSE(KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, 20.0f, 0.0f}, {0.0f, 6.0f, 0.0f}, {0.0f, 0.0f, 30.0f}, 0.0f));
	EXPECT_FALSE(KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, -20.0f, 0.0f}, {0.0f, -6.0f, 0.0f}, {0.0f, -6.0f, 30.0f}, 0.0f));
	// Over land higher than the band, the band does not apply
	EXPECT_FALSE(KeepOutOfBand(k_Band, 8.0f, {0.0f, 9.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 30.0f}, 0.0f));
}

TEST(WaterLine, CameraThatComesDownStopsOverTheWaves)
{
	// A move down into the band with no zoom stops at the top of the band, and the view does not turn
	const auto kept = KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, 10.0f, 0.0f}, {0.0f, 0.3f, 0.0f}, {0.0f, 0.3f, 30.0f}, 0.0f);
	ASSERT_TRUE(kept.has_value());
	EXPECT_FLOAT_EQ(kept->origin.y, 5.0f);
	EXPECT_FLOAT_EQ(kept->focus.y, 5.0f);
	// A move past the band, with no zoom, also stops over it
	const auto past = KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, 10.0f, 0.0f}, {0.0f, -8.0f, 0.0f}, {0.0f, -8.0f, 30.0f}, 0.0f);
	ASSERT_TRUE(past.has_value());
	EXPECT_FLOAT_EQ(past->origin.y, 5.0f);
}

TEST(WaterLine, ZoomInDivesThroughTheBand)
{
	// A zoom in that goes into the band from above goes on under it. A steep line of sight takes the dive along it.
	const glm::vec3 eye {0.0f, 3.0f, 0.0f};
	const glm::vec3 focus {0.0f, -7.0f, 10.0f};
	const auto kept = KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, 7.0f, -4.0f}, eye, focus, -2.0f);
	ASSERT_TRUE(kept.has_value());
	EXPECT_FLOAT_EQ(kept->origin.y, -4.5f);
	EXPECT_NEAR(kept->origin.z, 7.5f, 1e-4f);
	EXPECT_NEAR(kept->focus.y - kept->origin.y, focus.y - eye.y, 1e-4f);
	EXPECT_NEAR(kept->focus.z - kept->origin.z, focus.z - eye.z, 1e-4f);
	// A zoom in that goes past the band is a dive too
	EXPECT_FALSE(KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, 7.0f, 0.0f}, {0.0f, -6.0f, 0.0f}, focus, -2.0f));
	// With no room under the band (shallow water), the camera stays over the waves
	const auto shallow = KeepOutOfBand(k_Band, -3.0f, {0.0f, 7.0f, -4.0f}, eye, focus, -2.0f);
	ASSERT_TRUE(shallow.has_value());
	EXPECT_FLOAT_EQ(shallow->origin.y, 5.0f);
}

TEST(WaterLine, ZoomOutComesBackUpThroughTheBand)
{
	// Under the water, a move up into the band stays under it, unless it is a zoom out
	const auto stays =
	    KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, -10.0f, 0.0f}, {0.0f, -2.0f, 0.0f}, {0.0f, -2.0f, 30.0f}, 0.0f);
	ASSERT_TRUE(stays.has_value());
	EXPECT_FLOAT_EQ(stays->origin.y, -4.5f);
	const auto up = KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, -10.0f, 0.0f}, {0.0f, -2.0f, 0.0f}, {0.0f, -2.0f, 30.0f}, 3.0f);
	ASSERT_TRUE(up.has_value());
	EXPECT_FLOAT_EQ(up->origin.y, 5.0f);
}

TEST(WaterLine, CameraPutInTheBandGoesToTheNearerSide)
{
	const auto above = KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 0.0f}, {0.0f, 1.0f, 30.0f}, 0.0f);
	ASSERT_TRUE(above.has_value());
	EXPECT_FLOAT_EQ(above->origin.y, 5.0f);
	const auto under = KeepOutOfBand(k_Band, k_DeepFloor, {0.0f, -2.0f, 0.0f}, {0.0f, -2.0f, 0.0f}, {0.0f, -2.0f, 30.0f}, 0.0f);
	ASSERT_TRUE(under.has_value());
	EXPECT_FLOAT_EQ(under->origin.y, -4.5f);
	// A floor in the band leaves no room under it
	const auto floor = KeepOutOfBand(k_Band, -3.0f, {0.0f, -2.0f, 0.0f}, {0.0f, -2.0f, 0.0f}, {0.0f, -2.0f, 30.0f}, 0.0f);
	ASSERT_TRUE(floor.has_value());
	EXPECT_FLOAT_EQ(floor->origin.y, 5.0f);
}
