/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Graphics/ModelLight.h"

using namespace openblack;

namespace
{
constexpr glm::vec3 k_Hand {100.0f, 50.0f, 100.0f};
constexpr glm::vec3 k_Camera {100.0f, 50.0f, 200.0f};
// The sky as the game counts it
constexpr float k_Night = 2.0f;
constexpr float k_Day = 0.0f;
} // namespace

TEST(ModelLight, TheSunByDay)
{
	EXPECT_EQ(model_light::FrameLight(k_Hand, 0.0f, k_Camera, k_Day, std::nullopt), model_light::k_Sun);
}

TEST(ModelLight, TheHandCarriesTheLightAtNight)
{
	const auto light = model_light::FrameLight(k_Hand, 0.0f, k_Camera, k_Night, std::nullopt);
	// A little before the hand, towards the camera
	EXPECT_NEAR(glm::distance(light, k_Hand), 3.0f, 1e-4f);
	EXPECT_GT(light.z, k_Hand.z);
	// Never lower than 10 over the ground under the hand
	const auto low = model_light::FrameLight({100.0f, 0.0f, 100.0f}, 5.0f, k_Camera, k_Night, std::nullopt);
	EXPECT_GE(low.y, 15.0f - 3.0f);
}

TEST(ModelLight, TheTemplesLightInsideTheTemple)
{
	// Inside the temple the light stands off the temple's origin, by day and by night, and the hand carries none
	const glm::vec3 temple {2000.0f, 10.0f, 1500.0f};
	EXPECT_EQ(model_light::FrameLight(k_Hand, 0.0f, k_Camera, k_Night, temple), glm::vec3(1000.0f, 1010.0f, 1000.0f));
	EXPECT_EQ(model_light::FrameLight(k_Hand, 0.0f, k_Camera, k_Day, glm::vec3(0.0f)), model_light::k_Temple);
}

TEST(ModelLight, PosedModelsAreLitFromTwoFifthsUp)
{
	const glm::vec3 light {0.0f, 1.0f, 0.0f};
	// Facing away or edge on, two fifths of the light, the fraction dropped
	EXPECT_EQ(model_light::PosedFactor({0.0f, -1.0f, 0.0f}, light), 102.0f);
	EXPECT_EQ(model_light::PosedFactor({1.0f, 0.0f, 0.0f}, light), 102.0f);
	// A fifth facing it: 1.3 times a fifth and two fifths, 0.66 of 255 is 168.3
	EXPECT_EQ(model_light::PosedFactor({0.0f, 0.2f, 0.0f}, light), 168.0f);
	// Full light from a little under half facing it on
	EXPECT_EQ(model_light::PosedFactor({0.0f, 0.47f, 0.0f}, light), 255.0f);
	EXPECT_EQ(model_light::PosedFactor({0.0f, 1.0f, 0.0f}, light), 255.0f);
}

TEST(ModelLight, PosedModelsAddTheZAndXPartsFirst)
{
	// The z and x parts cancel first, so the small y part stays. When the code adds x, y, then z, it loses the y part.
	const glm::vec3 normal {1.0f, 1.0e-8f, -1.0f};
	const glm::vec3 light {1.0f, 1.0f, 1.0f};
	EXPECT_EQ(model_light::PosedFacing(normal, light), 1.0e-8f);
	EXPECT_EQ((normal.x * light.x + normal.y * light.y) + normal.z * light.z, 0.0f);
}

TEST(ModelLight, TheHandCarriesTheLightOnlyAboveASkyTypeOfOneAndAHalf)
{
	EXPECT_EQ(model_light::FrameLight(k_Hand, 0.0f, k_Camera, 1.5f, std::nullopt), model_light::k_Sun);
	EXPECT_EQ(model_light::FrameLight(k_Hand, 0.0f, k_Camera, 1.0f, std::nullopt), model_light::k_Sun);
	EXPECT_NE(model_light::FrameLight(k_Hand, 0.0f, k_Camera, std::nextafter(1.5f, 2.0f), std::nullopt), model_light::k_Sun);
	// With the camera at the hand there is no direction: the light is at the hand
	EXPECT_EQ(model_light::FrameLight(k_Hand, 0.0f, k_Hand, k_Night, std::nullopt), k_Hand);
}

TEST(ModelLight, TheHandIsHalfAsBrightAgainAsTheLandsLight)
{
	// Each channel is half as bright again, with the fraction dropped
	EXPECT_EQ(model_light::HandColour({100.0f, 101.0f, 0.0f}), glm::vec3(150.0f, 151.0f, 0.0f));
	EXPECT_EQ(model_light::HandColour({1.0f, 3.0f, 33.0f}), glm::vec3(1.0f, 4.0f, 49.0f));
}

TEST(ModelLight, TheHandColourStopsAt255)
{
	EXPECT_EQ(model_light::HandColour({170.0f, 171.0f, 255.0f}), glm::vec3(255.0f, 255.0f, 255.0f));
	EXPECT_EQ(model_light::HandColour({169.0f, 0.0f, 0.0f}), glm::vec3(253.0f, 0.0f, 0.0f));
}

TEST(ModelLight, TheHandTakesItsLightAtAPointAndKeepsItsShade)
{
	// The shader reads a w below 0 as a point of light only; a w above 0 also gives a flat shade
	EXPECT_LT(model_light::k_LitAtPoint, 0.0f);
}
