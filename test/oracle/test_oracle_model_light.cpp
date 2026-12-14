/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <gtest/gtest.h>

#include "Graphics/ModelLight.h"
#include "OracleData.h"

using namespace openblack;

TEST(OracleModelLight, FactorAsTheGameWorksItOut)
{
	const auto table = oracle::Table::Load("model_light_factor.txt");
	ASSERT_TRUE(table.has_value());
	ASSERT_GT(table->Rows(), 6000U);
	const auto normalX = table->Column("normal_x");
	const auto normalY = table->Column("normal_y");
	const auto normalZ = table->Column("normal_z");
	const auto lightX = table->Column("light_x");
	const auto lightY = table->Column("light_y");
	const auto lightZ = table->Column("light_z");
	const auto factor = table->Column("factor");
	ASSERT_TRUE(normalX && normalY && normalZ && lightX && lightY && lightZ && factor);
	size_t different = 0;
	for (size_t row = 0; row < table->Rows(); ++row)
	{
		const glm::vec3 normal {table->Float(row, *normalX), table->Float(row, *normalY), table->Float(row, *normalZ)};
		const glm::vec3 light {table->Float(row, *lightX), table->Float(row, *lightY), table->Float(row, *lightZ)};
		const auto ours = static_cast<int32_t>(model_light::Factor(normal, light, model_light::k_Ambient));
		const auto game = static_cast<int32_t>(table->Bits(row, *factor));
		if (ours != game && different++ < 10)
		{
			ADD_FAILURE() << "row " << row << ": ours " << ours << " game " << game;
		}
	}
	EXPECT_EQ(different, 0U);
}
