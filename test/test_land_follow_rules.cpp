/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "ECS/LandFollowRules.h"

using namespace openblack;
using namespace openblack::ecs::land_follow;

TEST(LandFollowRules, TheCivicBuildingsOfTheirOwnKindFollowTheLand)
{
	for (const auto type : {AbodeType::StoragePit, AbodeType::Creche, AbodeType::Workshop, AbodeType::Graveyard,
	                        AbodeType::TownCentre, AbodeType::Citadel, AbodeType::FootballPitch, AbodeType::Field})
	{
		EXPECT_TRUE(AbodeFollowsLand(type, Tribe::NORSE)) << static_cast<uint32_t>(type);
		EXPECT_TRUE(AbodeFollowsLand(type, Tribe::GREEK)) << static_cast<uint32_t>(type);
	}
}

TEST(LandFollowRules, HousesAndTheOtherAbodesStayRigid)
{
	for (const auto type : {AbodeType::General, AbodeType::LivingQuarters, AbodeType::Civic, AbodeType::Windmill,
	                        AbodeType::Totem, AbodeType::SpellDispenser})
	{
		EXPECT_FALSE(AbodeFollowsLand(type, Tribe::CELTIC)) << static_cast<uint32_t>(type);
	}
}

TEST(LandFollowRules, FourTribesHaveARigidWonder)
{
	for (const auto tribe : {Tribe::AFRICAN, Tribe::AZTEC, Tribe::EGYPTIAN, Tribe::GREEK})
	{
		EXPECT_FALSE(AbodeFollowsLand(AbodeType::Wonder, tribe)) << static_cast<int32_t>(tribe);
	}
	for (const auto tribe : {Tribe::CELTIC, Tribe::JAPANESE, Tribe::INDIAN, Tribe::NORSE, Tribe::TIBETAN})
	{
		EXPECT_TRUE(AbodeFollowsLand(AbodeType::Wonder, tribe)) << static_cast<int32_t>(tribe);
	}
}

TEST(LandFollowRules, AWonderWithNoTribeFollowsTheLand)
{
	EXPECT_TRUE(WonderFollowsLand(Tribe::NONE));
	EXPECT_TRUE(WonderFollowsLand(Tribe::_COUNT));
}

TEST(LandFollowRules, AWorshipSiteFollowsTheLand)
{
	EXPECT_TRUE(k_WorshipSiteFollowsLand);
}
