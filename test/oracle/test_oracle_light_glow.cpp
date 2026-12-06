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
#include <bit>

#include <GLWFile.h>
#include <gtest/gtest.h>

#include "3D/Light.h"
#include "OracleData.h"

using namespace openblack;

TEST(OracleLightGlow, SizesAndColoursAsTheGameWorksThemOut)
{
	const auto table = oracle::Table::Load("light_glow.txt");
	ASSERT_TRUE(table.has_value());
	ASSERT_GT(table->Rows(), 3000U);
	const auto red = table->Column("red");
	const auto green = table->Column("green");
	const auto blue = table->Column("blue");
	const auto size = table->Column("size");
	const auto base = table->Column("base");
	const auto redByte = table->Column("red_byte");
	const auto greenByte = table->Column("green_byte");
	const auto blueByte = table->Column("blue_byte");
	ASSERT_TRUE(red && green && blue && size && base && redByte && greenByte && blueByte);
	size_t different = 0;
	for (size_t row = 0; row < table->Rows(); ++row)
	{
		glw::Glow light {};
		light.red = table->Float(row, *red);
		light.green = table->Float(row, *green);
		light.blue = table->Float(row, *blue);
		light.emitterSize = table->Float(row, *size);
		const float ours = GlowSize({light.red, light.green, light.blue}, light.emitterSize);
		const float game = table->Float(row, *base);

		// The halo is two times the base size and the centre 1.2 times it, never below a ten-thousandth
		const auto emitter = MakeLightEmitter(light);
		const float halo = std::max(game + game, 0.0001f);
		const float centre = std::max(game * 1.2f, 0.0001f);
		const auto colourByte = [](float channel) { return static_cast<uint32_t>(std::lround(channel * 255.0f)); };
		const bool same = std::bit_cast<uint32_t>(ours) == table->Bits(row, *base) &&
		                  std::bit_cast<uint32_t>(emitter.glow.haloSize) == std::bit_cast<uint32_t>(halo) &&
		                  std::bit_cast<uint32_t>(emitter.glow.centreSize) == std::bit_cast<uint32_t>(centre) &&
		                  colourByte(emitter.glow.haloColour.r) == table->Bits(row, *redByte) &&
		                  colourByte(emitter.glow.haloColour.g) == table->Bits(row, *greenByte) &&
		                  colourByte(emitter.glow.haloColour.b) == table->Bits(row, *blueByte);
		if (!same && different++ < 10)
		{
			ADD_FAILURE() << "row " << row << ": ours " << oracle::Hex(ours) << " game " << oracle::Hex(game) << " halo "
			              << oracle::Hex(emitter.glow.haloSize) << " centre " << oracle::Hex(emitter.glow.centreSize);
		}
	}
	EXPECT_EQ(different, 0U);
}
