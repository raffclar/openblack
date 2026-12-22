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

#include <array>
#include <limits>
#include <optional>
#include <string>

#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

#include "3D/CreatureBody.h"
#include "CHLApi.h"
#include "ScriptHeaders/ScriptEnums.h"
#include "ScriptHeaders/ScriptPropertyRules.h"

using namespace openblack;
using namespace openblack::script::property_rules;

namespace
{
constexpr auto k_Thing = static_cast<entt::entity>(7);
constexpr auto k_Other = static_cast<entt::entity>(9);
} // namespace

TEST(ScriptProperties, ATownIsDestroyedWhenNoneOfItsBuildingsStands)
{
	EXPECT_TRUE(TownCompletelyDestroyed({}));
	const std::array standing {TownBuilding {.life = 0.5f, .field = false, .built = 1.0f}};
	EXPECT_FALSE(TownCompletelyDestroyed(standing));
	// Dead, a field, or no more than a tenth built
	const std::array fallen {TownBuilding {.life = 0.0f, .field = false, .built = 1.0f},
	                         TownBuilding {.life = 1.0f, .field = true, .built = 1.0f},
	                         TownBuilding {.life = 1.0f, .field = false, .built = 0.1f}};
	EXPECT_TRUE(TownCompletelyDestroyed(fallen));
	const std::array begun {TownBuilding {.life = 1.0f, .field = false, .built = 0.11f}};
	EXPECT_FALSE(TownCompletelyDestroyed(begun));
}

TEST(ScriptProperties, PlayersAreNumberedFromOne)
{
	EXPECT_EQ(PlayerProperty(PlayerNames::PLAYER_ONE, false), 1.0f);
	EXPECT_EQ(PlayerProperty(PlayerNames::PLAYER_THREE, false), 3.0f);
	EXPECT_EQ(PlayerProperty(PlayerNames::NEUTRAL, false), 0.0f);
	EXPECT_EQ(PlayerProperty(std::nullopt, false), 0.0f);
	// A wholly destroyed town answers 1 whoever it belonged to
	EXPECT_EQ(PlayerProperty(PlayerNames::PLAYER_TWO, true), 1.0f);
	EXPECT_EQ(PlayerProperty(PlayerNames::NEUTRAL, true), 1.0f);
}

TEST(ScriptProperties, ACreatureHasInItsHandWhatItCarriesOrEats)
{
	EXPECT_TRUE(InCreatureHand(k_Thing, k_Thing, std::nullopt));
	EXPECT_TRUE(InCreatureHand(k_Thing, entt::null, k_Thing));
	EXPECT_FALSE(InCreatureHand(k_Thing, k_Other, k_Other));
	EXPECT_FALSE(InCreatureHand(k_Thing, entt::null, std::nullopt));
	EXPECT_FALSE(InCreatureHand(entt::null, entt::null, std::nullopt));
}

TEST(ScriptProperties, TheFightPowerIsTheStaminaOfTheFight)
{
	// In a fight, the stamina of the fight, also when a script set another value before
	EXPECT_EQ(FightPower(0.25f, 0.5f), 0.25f);
	EXPECT_EQ(FightPower(0.0f, std::nullopt), 0.0f);
	// Out of a fight, the value that a script set last, else full
	EXPECT_EQ(FightPower(std::nullopt, 0.5f), 0.5f);
	EXPECT_EQ(FightPower(std::nullopt, std::nullopt), 1.0f);
}

TEST(ScriptProperties, WarmthAndEnergyAreKeptInTheirRanges)
{
	EXPECT_EQ(SetNeed(CreatureNeed::Warmth, -3.0f), -1.0f);
	EXPECT_EQ(SetNeed(CreatureNeed::Warmth, 2.0f), 1.0f);
	EXPECT_EQ(SetNeed(CreatureNeed::Warmth, -0.5f), -0.5f);
	EXPECT_EQ(SetNeed(CreatureNeed::Energy, -0.5f), 0.0f);
	EXPECT_EQ(SetNeed(CreatureNeed::Energy, 1.5f), 1.0f);
	// Not a number becomes the top of the range
	EXPECT_EQ(SetNeed(CreatureNeed::Energy, std::numeric_limits<float>::quiet_NaN()), 1.0f);
	EXPECT_EQ(SetNeed(CreatureNeed::Exhaustion, 3.0f), 3.0f);
	EXPECT_EQ(SetNeed(CreatureNeed::Poo, -2.0f), -2.0f);
}

TEST(ScriptProperties, PropertyNumbersMatchTheScripts)
{
	using script::ObjectPropertyType;
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::InHand), 9);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::Speed), 11);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::Player), 21);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::BuiltPercentage), 22);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::YPos), 24);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::CreatureWarmth), 26);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::CreatureExhaustion), 31);
	EXPECT_EQ(static_cast<int>(ObjectPropertyType::CreatureDehydration), 32);
}

TEST(ScriptProperties, NativesTakeAndGiveWhatTheGameDoes)
{
	chlapi::CHLApi api;
	const auto& table = api.GetFunctionsTable();
	struct Expected
	{
		size_t index;
		const char* name;
		int32_t in;
		uint32_t out;
	};
	// Each native's place in the table, and how many values it takes from the stack and gives back
	for (const auto& [index, name, in, out] :
	     {Expected {11, "GAME_THING_FIELD_OF_VIEW", 1, 1}, Expected {12, "POS_FIELD_OF_VIEW", 3, 1},
	      Expected {21, "GET_PROPERTY", 2, 1}, Expected {22, "SET_PROPERTY", 3, 0}, Expected {26, "CALL", 6, 1},
	      Expected {51, "CALL_NEAR", 7, 1}, Expected {76, "IN_CREATURE_HAND", 2, 1}})
	{
		ASSERT_LT(index, table.size());
		EXPECT_EQ(table[index].name, std::string(name));
		EXPECT_EQ(table[index].stackIn, in) << name;
		EXPECT_EQ(table[index].stackOut, out) << name;
	}
}

TEST(ScriptProperties, AnglesAreGivenAndTakenInDegrees)
{
	EXPECT_NEAR(AngleToScript(glm::pi<float>()), 180.0f, 1e-3f);
	EXPECT_NEAR(AngleFromScript(90.0f), glm::half_pi<float>(), 1e-6f);
	EXPECT_NEAR(AngleToScript(AngleFromScript(-45.0f)), -45.0f, 1e-3f);
}

TEST(ScriptProperties, AnUprightThingKeepsItsWholeTurn)
{
	for (const float y : {0.3f, 2.5f, -2.9f})
	{
		const auto angles = PlacedAngles(PlacedRotation({.x = 0.0f, .y = y, .z = 0.0f}));
		EXPECT_NEAR(angles.y, y, 1e-5f);
		EXPECT_FLOAT_EQ(angles.x, 0.0f);
		EXPECT_FLOAT_EQ(angles.z, 0.0f);
	}
}

TEST(ScriptProperties, ALeaningThingKeepsItsLeans)
{
	const Angles placed {.x = 0.2f, .y = 0.7f, .z = -0.4f};
	const auto angles = PlacedAngles(PlacedRotation(placed));
	EXPECT_NEAR(angles.x, placed.x, 1e-5f);
	EXPECT_NEAR(angles.y, placed.y, 1e-5f);
	EXPECT_NEAR(angles.z, placed.z, 1e-5f);
}

TEST(ScriptProperties, NearlyNoLifeIsKeptFromProtectedThings)
{
	EXPECT_TRUE(CanSetLife(0.0f, false, false));
	EXPECT_FALSE(CanSetLife(0.0f, true, false));
	EXPECT_FALSE(CanSetLife(0.01f, false, true));
	// More than a hundredth may always be set
	EXPECT_TRUE(CanSetLife(0.02f, true, true));
}

TEST(ScriptProperties, ACreatureStandsFifteenTimesItsSize)
{
	EXPECT_FLOAT_EQ(CreatureHeight(1.0f), 15.0f);
	EXPECT_FLOAT_EQ(CreatureHeight(0.5f), 7.5f);
	EXPECT_NEAR(CreatureSizeForHeight(30.0f), 2.0f, 1e-6f);
}

TEST(ScriptProperties, BeliefForAPlayer)
{
	// A town answers its belief, none when it was given none
	EXPECT_FLOAT_EQ(BeliefForPlayer(true, 0.5f, PlayerNames::NEUTRAL, PlayerNames::PLAYER_ONE), 0.5f);
	EXPECT_FLOAT_EQ(BeliefForPlayer(true, std::nullopt, PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_ONE), 0.0f);
	// Anything else believes wholly in its own player
	EXPECT_FLOAT_EQ(BeliefForPlayer(false, std::nullopt, PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_ONE), 1.0f);
	EXPECT_FLOAT_EQ(BeliefForPlayer(false, std::nullopt, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_ONE), 0.0f);
	EXPECT_FLOAT_EQ(BeliefForPlayer(false, std::nullopt, std::nullopt, PlayerNames::PLAYER_ONE), 0.0f);
}

TEST(ScriptProperties, ATargetPointLiesPastTheSecondPointTurnedByTheAngle)
{
	// Straight on, the point is the distance past the second point, away from the first point
	const auto straight = TargetRelativePosition({0.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 4.0f}, 10.0f, 0.0f);
	EXPECT_NEAR(straight.x, 9.0f, 1e-5f);
	EXPECT_NEAR(straight.y, 0.0f, 1e-5f);
	EXPECT_NEAR(straight.z, 12.0f, 1e-5f);
	// A quarter turn turns the x axis towards the z axis; the height of the line does not turn
	const auto turned = TargetRelativePosition({0.0f, 0.0f, 0.0f}, {3.0f, 0.0f, 4.0f}, 10.0f, 90.0f);
	EXPECT_NEAR(turned.x, -5.0f, 1e-4f);
	EXPECT_NEAR(turned.z, 10.0f, 1e-4f);
	const auto upright = TargetRelativePosition({1.0f, 2.0f, 3.0f}, {1.0f, 5.0f, 3.0f}, 2.0f, 45.0f);
	EXPECT_NEAR(upright.x, 1.0f, 1e-6f);
	EXPECT_NEAR(upright.y, 7.0f, 1e-6f);
	EXPECT_NEAR(upright.z, 3.0f, 1e-6f);
	// Two points that are the same give the second point
	const auto same = TargetRelativePosition({2.0f, 1.0f, 2.0f}, {2.0f, 1.0f, 2.0f}, 10.0f, 30.0f);
	EXPECT_EQ(same, glm::vec3(2.0f, 1.0f, 2.0f));
}

TEST(ScriptProperties, ACreaturesHeadingIsTheWayItFacesAcrossTheLand)
{
	// A creature with a heading walks towards (sin, -cos); a living thing at an angle faces (cos, sin)
	for (const float heading : {0.0f, 0.5f, 1.5707964f, 2.0f, 3.1415927f, -1.0f, 5.5f})
	{
		const float angle = CreatureHeadingToLivingAngle(openblack::GameHeading(heading));
		EXPECT_GE(angle, 0.0f);
		EXPECT_LT(angle, 2.0f * glm::pi<float>());
		EXPECT_NEAR(std::cos(angle), std::sin(heading), 1e-5f);
		EXPECT_NEAR(std::sin(angle), -std::cos(heading), 1e-5f);
		const float back = LivingAngleToCreatureHeading(angle).Radians();
		EXPECT_NEAR(std::sin(back), std::sin(heading), 1e-5f);
		EXPECT_NEAR(std::cos(back), std::cos(heading), 1e-5f);
	}
	// Facing +x is no angle at all
	EXPECT_NEAR(CreatureHeadingToLivingAngle(openblack::GameHeading(glm::half_pi<float>())), 0.0f, 1e-6f);
}

TEST(ScriptProperties, MovingIsAcrossTheLandInWholeMapUnits)
{
	EXPECT_FALSE(MovedAcross({10.0f, 0.0f, 20.0f}, {10.0f, 5.0f, 20.0f}));
	EXPECT_TRUE(MovedAcross({10.0f, 0.0f, 20.0f}, {10.01f, 0.0f, 20.0f}));
	EXPECT_TRUE(MovedAcross({10.0f, 0.0f, 20.0f}, {10.0f, 0.0f, 19.99f}));
	// Less than a map unit (a 65536th of ten metres) is no move
	EXPECT_FALSE(MovedAcross({10.0f, 0.0f, 20.0f}, {10.00001f, 0.0f, 20.0f}));
}

TEST(ScriptProperties, ScriptsNumberTheSpeciesFromTheGiantApe)
{
	constexpr size_t k_Base = 17;
	EXPECT_EQ(CreatureTypeFromScript(0, k_Base), CreatureType::GiantApe);
	EXPECT_EQ(CreatureTypeFromScript(1, k_Base), CreatureType::Cow);
	EXPECT_EQ(CreatureTypeFromScript(2, k_Base), CreatureType::Tiger);
	EXPECT_EQ(CreatureTypeFromScript(16, k_Base), CreatureType::Gorilla);
	EXPECT_FALSE(CreatureTypeFromScript(17, k_Base).has_value());
	EXPECT_EQ(ScriptCreatureType(CreatureType::GiantApe), 0u);
	EXPECT_EQ(ScriptCreatureType(CreatureType::Lion), 5u);
	for (uint32_t type = 0; type < k_Base; ++type)
	{
		EXPECT_EQ(ScriptCreatureType(*CreatureTypeFromScript(type, k_Base)), type);
	}
}

TEST(ScriptProperties, TheTablesOfCreatureIsleNumberItsTwoSpeciesAfterTheGorilla)
{
	// The creature table of Creature Isle has 19 rows: the chicken is row 17 and the crocodile row 18
	constexpr size_t k_Isle = 19;
	EXPECT_EQ(CreatureTypeFromScript(16, k_Isle), CreatureType::Gorilla);
	EXPECT_EQ(CreatureTypeFromScript(17, k_Isle), CreatureType::Chicken);
	EXPECT_EQ(CreatureTypeFromScript(18, k_Isle), CreatureType::Crocodile);
	EXPECT_FALSE(CreatureTypeFromScript(19, k_Isle).has_value());
	// A table with more rows than openblack has species gives no species past the crocodile
	EXPECT_FALSE(CreatureTypeFromScript(19, 40).has_value());
	EXPECT_EQ(ScriptCreatureType(CreatureType::Chicken), 17u);
	EXPECT_EQ(ScriptCreatureType(CreatureType::Crocodile), 18u);
	for (uint32_t type = 0; type < k_Isle; ++type)
	{
		EXPECT_EQ(ScriptCreatureType(*CreatureTypeFromScript(type, k_Isle)), type);
	}
	EXPECT_EQ(creature::InfoRow(CreatureType::Chicken), 17u);
	EXPECT_EQ(creature::InfoRow(CreatureType::Crocodile), 18u);
	EXPECT_EQ(creature::InfoRow(CreatureType::GiantApe), 0u);
	EXPECT_EQ(creature::InfoRow(CreatureType::Gorilla), 16u);
}

TEST(ScriptProperties, AThingFacesAPointByTheWayAcrossTheGroundFromTheXAxis)
{
	constexpr float k_Quarter = k_WholeTurnRadians / 4.0f;
	EXPECT_FLOAT_EQ(FacingAngle({10.0f, 10.0f}, {20.0f, 10.0f}), 0.0f);
	EXPECT_FLOAT_EQ(FacingAngle({10.0f, 10.0f}, {10.0f, 20.0f}), k_Quarter);
	EXPECT_FLOAT_EQ(FacingAngle({10.0f, 10.0f}, {0.0f, 10.0f}), 2.0f * k_Quarter);
	// The ways below the x axis are counted on round the turn, never below 0
	EXPECT_FLOAT_EQ(FacingAngle({10.0f, 10.0f}, {10.0f, 0.0f}), 3.0f * k_Quarter);
	EXPECT_GE(FacingAngle({0.0f, 0.0f}, {1.0f, -0.0001f}), 0.0f);
	EXPECT_LT(FacingAngle({0.0f, 0.0f}, {1.0f, -0.0001f}), k_WholeTurnRadians);
}

TEST(ScriptProperties, AHeightPutsTheThingThatHighAboveTheLandUnderIt)
{
	// The scripts give the ally's gifts on the second land a height of 75 and the guide's globe on the first land 50.
	// The globes are in the physics, which puts them back on the land in the next turn.
	EXPECT_EQ(HeightAboveLand(48.6902f, 75.0f), 48.6902f + 75.0f);
	EXPECT_EQ(HeightAboveLand(41.469f, 50.0f), 41.469f + 50.0f);
	// A height of 0 puts the thing back on the land
	EXPECT_EQ(HeightAboveLand(48.6902f, 0.0f), 48.6902f);
	// A negative height puts the thing below the land, as for the sunk statues
	EXPECT_EQ(HeightAboveLand(10.0f, -20.0f), -10.0f);
}
