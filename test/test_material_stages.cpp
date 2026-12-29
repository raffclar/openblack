/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Graphics/MaterialStages.h"

using namespace openblack::graphics::material_stages;

TEST(MaterialStages, TheHighestThreeBitsChooseHowTheEnvironmentMapIsCombined)
{
	EXPECT_EQ(EnvironmentStageOf(0x00), EnvironmentStage::Off);
	EXPECT_EQ(EnvironmentStageOf(0x14), EnvironmentStage::Off);
	EXPECT_EQ(EnvironmentStageOf(0x20), EnvironmentStage::Kept);
	EXPECT_EQ(EnvironmentStageOf(0x54), EnvironmentStage::Added);
	EXPECT_EQ(EnvironmentStageOf(0x60), EnvironmentStage::Modulated);
	EXPECT_EQ(EnvironmentStageOf(0x80), EnvironmentStage::Modulated2);
	EXPECT_EQ(EnvironmentStageOf(0xA0), EnvironmentStage::Map);
	EXPECT_EQ(EnvironmentStageOf(0xC0), EnvironmentStage::Off);
	EXPECT_EQ(EnvironmentStageOf(0xFF), EnvironmentStage::Off);
}

TEST(MaterialStages, ASkinSlidesWhereTheMaterialLetsItAndNeverWithTheEnvironmentMap)
{
	// The phials' four materials: stopper 0x14, liquid 0x04, glass 0x54, label 0x14. Drawn with the environment map, as
	// the phials always are, none of them slides.
	EXPECT_FALSE(TextureSlides(0x14, true));
	EXPECT_FALSE(TextureSlides(0x04, true));
	EXPECT_FALSE(TextureSlides(0x54, true));
	// Without the map only the materials without the keep-still bit slide
	EXPECT_FALSE(TextureSlides(0x14, false));
	EXPECT_FALSE(TextureSlides(0x54, false));
	EXPECT_TRUE(TextureSlides(0x04, false));
	EXPECT_TRUE(TextureSlides(0x00, false));
}

TEST(MaterialStages, ATextureRepeatsWhereTheMaterialTellsItOrTheModelRepeatsAll)
{
	// A lion's body (0x04) and mane (0x05) repeat their skins. Parts of the horse and the cow (0x00) do not.
	EXPECT_TRUE(TextureRepeats(0x04, false));
	EXPECT_TRUE(TextureRepeats(0x05, false));
	EXPECT_FALSE(TextureRepeats(0x00, false));
	EXPECT_FALSE(TextureRepeats(0x01, false));
	// A model set to repeat all its textures repeats them whatever the material tells
	EXPECT_TRUE(TextureRepeats(0x00, true));
}

TEST(MaterialStages, OnlyAMaterialWithNoTextureGivesItsColourToTheLight)
{
	constexpr uint32_t k_ZebraColour = 0xFFDCD6B2;
	EXPECT_EQ(ColourInLight(k_NoTexture, k_ZebraColour, {}), 0xDCD6B2u);
	// Many materials with a texture have a black colour, which the game does not use
	EXPECT_EQ(ColourInLight(5, 0xFF000000, {}), std::nullopt);
	EXPECT_EQ(ColourInLight(0, k_ZebraColour, {}), std::nullopt);
}

TEST(MaterialStages, ADrawWithItsOwnLightRuleDoesNotUseTheColourOfTheMaterial)
{
	constexpr uint32_t k_Grey = 0xFF7F7F7F;
	EXPECT_EQ(ColourInLight(k_NoTexture, k_Grey, {.followsLand = true}), std::nullopt);
	EXPECT_EQ(ColourInLight(k_NoTexture, k_Grey, {.posedLight = true}), std::nullopt);
	EXPECT_EQ(ColourInLight(k_NoTexture, k_Grey, {.made = true}), std::nullopt);
}
