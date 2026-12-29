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
#include <bit>
#include <numbers>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureCastMoves.h"
#include "Creature/CreatureObstacles.h"
#include "Creature/CreatureRoute.h"
#include "Creature/IsleObstacles.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/Transform.h"
#include "ECS/CreatureObstacleThings.h"
#include "ECS/Registry.h"

using namespace openblack;
using namespace openblack::creature_obstacles;

namespace
{
constexpr float k_Tolerance = 1e-3f;
constexpr float k_Pi = std::numbers::pi_v<float>;

/// A creature 15 units tall reaching 2 units round its middle
Walker AWalker()
{
	return {
	    .position = {0.0f, 0.0f}, .height = 15.0f, .radius = 2.0f, .scriptControlled = false, .owner = PlayerNames::PLAYER_ONE};
}

/// A thing of a kind, its box half sizes given, scale one, at the origin facing along x
Thing AThing(Avoidance avoidance, Shape shape, glm::vec3 halfSize)
{
	return {.avoidance = avoidance,
	        .shape = shape,
	        .position = {0.0f, 0.0f},
	        .yAngle = 0.0f,
	        .scale = 1.0f,
	        .boxCentre = glm::vec3(0.0f),
	        .boxHalfSize = halfSize,
	        .height = ModelHeight(halfSize, 1.0f),
	        .width = ModelWidth(halfSize, 1.0f),
	        .burning = false,
	        .hasFire = false,
	        .justBegun = false,
	        .walking = false,
	        .playerAlignment = 0.0f,
	        .worshipSites = {},
	        .owner = PlayerNames::NEUTRAL};
}

} // namespace

TEST(CreatureObstacles, BuildingsATenthOfTheCreaturesHeightAreWalkedRound)
{
	const auto walker = AWalker();
	auto house = AThing(Avoidance::Building, Shape::ModelBox, {5.0f, 0.75f, 5.0f});
	EXPECT_TRUE(MustAvoid(house, walker));
	house.height = 1.49f;
	EXPECT_FALSE(MustAvoid(house, walker));
	house.burning = true;
	EXPECT_TRUE(MustAvoid(house, walker));
	// Only just begun on its site, it is walked over until it burns
	auto site = AThing(Avoidance::Building, Shape::ModelBox, {5.0f, 4.0f, 5.0f});
	site.justBegun = true;
	EXPECT_FALSE(MustAvoid(site, walker));
	site.burning = true;
	EXPECT_TRUE(MustAvoid(site, walker));
}

TEST(CreatureObstacles, EachKindHasItsOwnRule)
{
	const auto walker = AWalker();
	// Trees one and a half times its height
	auto tree = AThing(Avoidance::Tree, Shape::Trunk, {2.0f, 11.0f, 2.0f});
	EXPECT_FALSE(MustAvoid(tree, walker));
	tree.height = 22.5f;
	EXPECT_TRUE(MustAvoid(tree, walker));
	// Forests, fields and fragments only burning; fields not for a creature a script moves
	auto forest = AThing(Avoidance::Forest, Shape::ModelBox, {50.0f, 50.0f, 50.0f});
	EXPECT_FALSE(MustAvoid(forest, walker));
	forest.burning = true;
	EXPECT_TRUE(MustAvoid(forest, walker));
	auto field = AThing(Avoidance::BurningUnlessScripted, Shape::ModelBox, {5.0f, 1.0f, 5.0f});
	field.burning = true;
	EXPECT_TRUE(MustAvoid(field, walker));
	auto scripted = walker;
	scripted.scriptControlled = true;
	EXPECT_FALSE(MustAvoid(field, scripted));
	// Scenery always, the people never
	EXPECT_TRUE(MustAvoid(AThing(Avoidance::Always, Shape::Scenery, {0.1f, 0.1f, 0.1f}), walker));
	EXPECT_FALSE(MustAvoid(AThing(Avoidance::Never, Shape::AtPlace, {50.0f, 50.0f, 50.0f}), walker));
	// Other creatures only while they aren't walking along routes of their own, however small
	auto other = AThing(Avoidance::Creature, Shape::Creature, {0.0f, 0.0f, 0.0f});
	EXPECT_TRUE(MustAvoid(other, walker));
	other.walking = true;
	EXPECT_FALSE(MustAvoid(other, walker));
	// A vortex out of the land is kept clear of, however low, unless it may take the creature
	const auto vortexOut = AThing(Avoidance::VortexOutOfTheLand, Shape::AtPlace, {0.1f, 0.1f, 0.1f});
	EXPECT_TRUE(MustAvoid(vortexOut, walker));
	auto taken = walker;
	taken.mayBeTakenByVortex = true;
	EXPECT_FALSE(MustAvoid(vortexOut, taken));
	// Shields only another player's, and not for a creature a script moves
	auto shield = AThing(Avoidance::Shield, Shape::ModelBox, {10.0f, 10.0f, 10.0f});
	shield.owner = PlayerNames::PLAYER_TWO;
	EXPECT_TRUE(MustAvoid(shield, walker));
	EXPECT_FALSE(MustAvoid(shield, scripted));
	shield.owner = walker.owner;
	EXPECT_FALSE(MustAvoid(shield, walker));
}

TEST(CreatureObstacles, ACreatureThatStandsKeepsAGiftAwayInTheBaseGameOnly)
{
	// Two creatures of size one. The route stops at the circle of the friend, which is too far for a gift at no distance.
	constexpr float k_Radius = 4.644f;
	constexpr float k_Height = openblack::creature_cast_moves::k_HeightOfSizeOne;
	auto friendly = AThing(Avoidance::Creature, Shape::Creature, {0.0f, 0.0f, 0.0f});
	friendly.width = k_Radius;
	friendly.height = k_Height;
	auto giver = AWalker();
	giver.position = {30.0f, 0.0f};
	giver.height = k_Height;
	giver.radius = k_Radius;
	const auto circles = CirclesOf(friendly, giver);
	ASSERT_EQ(circles.size(), 1u);
	const float route = openblack::creature_cast_moves::RoutePlanRadius(k_Radius, k_Height, false, k_Height, k_Radius);
	EXPECT_FALSE(openblack::creature_cast_moves::Arrived(circles.front().radius, k_Radius, route, 0.0f));
	EXPECT_TRUE(openblack::creature_cast_moves::Arrived(circles.front().radius, k_Radius, route, k_Height));
}

TEST(CreatureObstacles, LowThingsTakeMoreOfTheCreaturesRadius)
{
	EXPECT_NEAR(RadiusShare(13.0f, 15.0f), 0.4f, k_Tolerance);
	EXPECT_NEAR(RadiusShare(0.0f, 15.0f), 0.7f, k_Tolerance);
	EXPECT_NEAR(RadiusShare(6.0f, 15.0f), 0.55f, k_Tolerance);
}

TEST(CreatureObstacles, ASquareBuildingIsOneCircle)
{
	const auto walker = AWalker();
	// 14 tall: taller than four fifths of the creature, so it keeps clear by six tenths of its radius
	auto house = AThing(Avoidance::Building, Shape::ModelBox, {5.0f, 7.0f, 4.5f});
	house.position = {100.0f, 200.0f};
	house.boxCentre = {1.0f, 0.0f, 0.0f};
	house.yAngle = k_Pi / 2.0f;
	const auto circles = CirclesOf(house, walker);
	ASSERT_EQ(circles.size(), 1u);
	// The box's middle turned with the building
	EXPECT_NEAR(circles[0].centre.x, 100.0f, k_Tolerance);
	EXPECT_NEAR(circles[0].centre.y, 201.0f, k_Tolerance);
	EXPECT_NEAR(circles[0].radius, 5.0f + (2.0f * 0.6f), k_Tolerance);
	// Burning, five units further
	house.hasFire = true;
	EXPECT_NEAR(CirclesOf(house, walker)[0].radius, 5.0f + (2.0f * 0.6f) + 5.0f, k_Tolerance);
}

TEST(CreatureObstacles, ALongBuildingIsARowOfCircles)
{
	const auto walker = AWalker();
	auto hall = AThing(Avoidance::Building, Shape::ModelBox, {14.8f, 7.0f, 3.8f});
	// Half sizes with the margin: 16 by 5, so four circles 8 apart, each 5 x 1.15 wide
	auto circles = CirclesOf(hall, walker);
	ASSERT_EQ(circles.size(), 4u);
	EXPECT_NEAR(circles[0].centre.x, -12.0f, k_Tolerance);
	EXPECT_NEAR(circles[3].centre.x, 12.0f, k_Tolerance);
	EXPECT_NEAR(circles[1].centre.x - circles[0].centre.x, 8.0f, k_Tolerance);
	for (const auto& circle : circles)
	{
		EXPECT_NEAR(circle.centre.y, 0.0f, k_Tolerance);
		EXPECT_NEAR(circle.radius, 5.0f * 1.15f, k_Tolerance);
	}
	// Turned a quarter, the row runs along z
	hall.yAngle = k_Pi / 2.0f;
	circles = CirclesOf(hall, walker);
	EXPECT_NEAR(circles[0].centre.x, 0.0f, k_Tolerance);
	EXPECT_NEAR(std::abs(circles[0].centre.y), 12.0f, k_Tolerance);
	// A very long box is five circles, each a fifth of its length wide
	const auto wall = AThing(Avoidance::Object, Shape::ModelBox, {48.8f, 7.0f, 0.8f});
	circles = CirclesOf(wall, walker);
	ASSERT_EQ(circles.size(), 5u);
	EXPECT_NEAR(circles[0].radius, (50.0f / 5.0f) * 1.15f, k_Tolerance);
	EXPECT_NEAR(circles[4].centre.x - circles[0].centre.x, 80.0f, k_Tolerance);
}

TEST(CreatureObstacles, RocksAreOneCircleAtTheirPlaceAndTreesAThinTrunk)
{
	const auto walker = AWalker();
	// 2 tall: low, so the creature keeps clear by 0.7 - 2 / 12 x 0.3 = 0.65 of its radius past its width
	auto rock = AThing(Avoidance::Object, Shape::AtPlace, {3.0f, 1.0f, 2.0f});
	rock.position = {10.0f, 20.0f};
	rock.boxCentre = {5.0f, 0.0f, 0.0f};
	const auto circles = CirclesOf(rock, walker);
	ASSERT_EQ(circles.size(), 1u);
	EXPECT_NEAR(circles[0].centre.x, 10.0f, k_Tolerance);
	EXPECT_NEAR(circles[0].radius, 3.0f - (2.0f * 0.65f) + 2.0f, k_Tolerance);
	EXPECT_NEAR(ReachRadius(rock, walker), 3.0f - (2.0f * 0.65f), k_Tolerance);

	// A tree is a tenth of its width, a quarter at most, and the creature's whole radius
	auto tree = AThing(Avoidance::Tree, Shape::Trunk, {1.5f, 20.0f, 1.0f});
	EXPECT_NEAR(CirclesOf(tree, walker)[0].radius, 0.15f + 2.0f, k_Tolerance);
	tree.width = 6.0f;
	EXPECT_NEAR(CirclesOf(tree, walker)[0].radius, 0.25f + 2.0f, k_Tolerance);
}

// The draw turns a scroll and changes its size for the camera. A creature walks round the scroll at the size and the
// angle that the world keeps, so two cameras give the same walk.
TEST(CreatureObstacles, AHighlightIsWalkedRoundAtItsWorldSize)
{
	ecs::Registry registry;
	const auto scroll = registry.Create();
	registry.Assign<ecs::components::Transform>(scroll, glm::vec3(4.0f, 0.0f, 6.0f), glm::mat3(glm::eulerAngleY(1.0f)),
	                                            glm::vec3(0.7f));
	registry.Assign<ecs::components::ScriptHighlight>(scroll);
	const auto thing = ecs::creature_obstacle_things::ThingOf(registry, scroll);
	ASSERT_TRUE(thing.has_value());
	EXPECT_EQ(thing->shape, Shape::AtPlace);
	EXPECT_FLOAT_EQ(thing->scale, 1.0f);
	EXPECT_FLOAT_EQ(thing->yAngle, 0.0f);
}

// A piece that broke off a building lies on the map as a rock: one circle at its place. A creature walks round it only
// while it burns, and the footpaths never go round it.
TEST(CreatureObstacles, APieceOfABuildingIsWalkedRoundOnlyWhileItBurns)
{
	ecs::Registry registry;
	const auto piece = registry.Create();
	registry.Assign<ecs::components::Transform>(piece, glm::vec3(4.0f, 0.0f, 6.0f), glm::mat3(glm::eulerAngleY(1.0f)),
	                                            glm::vec3(1.0f));
	registry.Assign<ecs::components::BuildingPiece>(piece);
	auto thing = ecs::creature_obstacle_things::ThingOf(registry, piece);
	ASSERT_TRUE(thing.has_value());
	EXPECT_EQ(thing->avoidance, Avoidance::Burning);
	EXPECT_EQ(thing->shape, Shape::AtPlace);
	EXPECT_EQ(thing->placement, Placement::Leaning);
	EXPECT_NEAR(std::abs(thing->yAngle), 1.0f, k_Tolerance);
	// Taller than the creature, but it does not burn
	thing->height = 100.0f;
	const auto walker = AWalker();
	EXPECT_FALSE(MustAvoid(*thing, walker));
	EXPECT_FALSE(MustAvoidWithoutWalker(*thing));
	thing->burning = true;
	EXPECT_TRUE(MustAvoid(*thing, walker));
	EXPECT_FALSE(MustAvoidWithoutWalker(*thing));
}

// A building with nothing of it built yet and a site that takes wood is not walked round. A scaffold on its only site
// makes it solid at once. With a newer site that takes the wood, the scaffold stays on the older site.
TEST(CreatureObstacles, AScaffoldMakesABuildingJustBegunSolid)
{
	using namespace ecs::components;
	ecs::Registry registry;
	const auto hut = registry.Create();
	registry.Assign<Transform>(hut, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Abode>(hut, Abode {.type = AbodeNumber::A, .townId = 7});
	registry.Assign<BuildProgress>(hut, BuildProgress {.built = 0.0f});
	auto& sites = registry.Assign<BuildingSites>(hut);
	sites.sites.push_back(BuildingSite {.takesBroughtWood = true});
	auto thing = ecs::creature_obstacle_things::ThingOf(registry, hut);
	ASSERT_TRUE(thing.has_value());
	EXPECT_EQ(thing->avoidance, Avoidance::Building);
	EXPECT_TRUE(thing->justBegun);

	const auto scaffold = registry.Create();
	registry.Assign<Scaffold>(scaffold).site = hut;
	thing = ecs::creature_obstacle_things::ThingOf(registry, hut);
	ASSERT_TRUE(thing.has_value());
	EXPECT_FALSE(thing->justBegun);

	sites.sites.front().takesBroughtWood = false;
	sites.sites.insert(sites.sites.begin(), BuildingSite {.takesBroughtWood = true});
	thing = ecs::creature_obstacle_things::ThingOf(registry, hut);
	ASSERT_TRUE(thing.has_value());
	EXPECT_TRUE(thing->justBegun);
}

TEST(CreatureObstacles, OtherCreaturesAndSceneryHaveTheirOwnCircles)
{
	const auto walker = AWalker();
	auto other = AThing(Avoidance::Creature, Shape::Creature, {0.0f, 0.0f, 0.0f});
	other.width = 3.0f;
	EXPECT_NEAR(CirclesOf(other, walker)[0].radius, (3.0f + 2.0f) * 1.15f, k_Tolerance);
	// Scenery: seven tenths of its model's half diagonal, whatever its scale or the creature
	auto plinth = AThing(Avoidance::Always, Shape::Scenery, {3.0f, 4.0f, 12.0f});
	plinth.scale = 2.0f;
	EXPECT_NEAR(CirclesOf(plinth, walker)[0].radius, 13.0f * 0.7f, k_Tolerance);
}

TEST(CreatureObstacles, TheTempleIsAWideCircleAndSevenSpokes)
{
	const std::array<bool, 6> none {};
	const glm::vec2 centre {1000.0f, 2000.0f};
	// The good temple's other spokes have four circles, the middling three, the evil two
	EXPECT_EQ(TempleCircles(centre, 0.0f, 0.5f, none).size(), 1u + 12u + (5u * 4u));
	EXPECT_EQ(TempleCircles(centre, 0.0f, -0.5f, none).size(), 1u + 12u + (5u * 3u));
	EXPECT_EQ(TempleCircles(centre, 0.0f, -0.8f, none).size(), 1u + 12u + (5u * 2u));

	const auto circles = TempleCircles(centre, 0.0f, 0.0f, none);
	EXPECT_NEAR(circles[0].radius, 14.86f, k_Tolerance);
	EXPECT_EQ(circles[0].centre, centre);
	// The first spoke starts 15.91 out along 3.83 radians, its circles 4.3 apart, 2.365 wide
	const auto first = circles[1];
	EXPECT_NEAR(first.radius, 2.365f, k_Tolerance);
	EXPECT_NEAR(glm::distance(first.centre, centre), 15.91f, 1e-2f);
	EXPECT_NEAR(std::atan2(first.centre.y - centre.y, first.centre.x - centre.x), 3.83f - (2.0f * k_Pi), 1e-3f);
	EXPECT_NEAR(glm::distance(circles[2].centre, centre), 20.21f, 1e-2f);
	// Its last circle is bent a little round, 32.465 out
	EXPECT_NEAR(glm::distance(circles[6].centre, centre), 32.465f, 1e-2f);
	const auto bentAngle = std::atan2(circles[6].centre.y - centre.y, circles[6].centre.x - centre.x) + (2.0f * k_Pi);
	EXPECT_NEAR(bentAngle, 3.83f + 0.27f, 1e-3f);
	// The second spoke bends the other way
	const auto secondAngle = std::atan2(circles[12].centre.y - centre.y, circles[12].centre.x - centre.x);
	EXPECT_NEAR(std::remainder(secondAngle - (3.83f + 0.8975979f - 0.27f), 2.0f * k_Pi), 0.0f, 1e-3f);

	// A worship site in a place adds a wide circle beyond the spoke after it, half a radian round, 24 out
	std::array<bool, 6> sites {};
	sites[0] = true;
	const auto withSite = TempleCircles(centre, 0.0f, 0.0f, sites);
	ASSERT_EQ(withSite.size(), circles.size() + 1u);
	const auto site = withSite[13];
	EXPECT_NEAR(site.radius, 12.0f, k_Tolerance);
	EXPECT_NEAR(glm::distance(site.centre, centre), 24.0f, k_Tolerance);
	const auto siteAngle = std::atan2(site.centre.y - centre.y, site.centre.x - centre.x);
	EXPECT_NEAR(std::remainder(siteAngle - (3.83f + 0.8975979f + 0.5f), 2.0f * k_Pi), 0.0f, 1e-3f);
}

TEST(CreatureObstacles, ABodyReachesAsFarAsItsFurthestBone)
{
	const std::vector<glm::mat4> bones {glm::translate(glm::mat4(1.0f), glm::vec3(3.0f, 50.0f, 4.0f)),
	                                    glm::translate(glm::mat4(1.0f), glm::vec3(-1.0f, 0.0f, 0.0f))};
	EXPECT_NEAR(BodyRadius(bones), 5.0f, k_Tolerance);
}

TEST(CreatureObstacles, TurnsAreReadOffTheModelsAxis)
{
	const auto rotation = glm::mat3(glm::eulerAngleY(-0.6f));
	EXPECT_NEAR(YAngleOf(rotation), 0.6f, k_Tolerance);
}

TEST(CreatureObstacles, TempleCirclesRoundAsTheGameDoes)
{
	// The steps round to a float one at a time. The straight circles of a spoke use its sine and cosine kept as floats,
	// and the bent circles and the worship sites use them wide
	const std::array<bool, 6> sites {true, true, true, true, true, true};
	const auto circles = TempleCircles({1934.37f, 2571.81f}, 0.734f, 0.5f, sites);
	ASSERT_EQ(circles.size(), 39u);
	const auto expect = [&circles](size_t index, uint32_t x, uint32_t z, uint32_t radius) {
		EXPECT_EQ(std::bit_cast<uint32_t>(circles.at(index).centre.x), x) << index;
		EXPECT_EQ(std::bit_cast<uint32_t>(circles.at(index).centre.y), z) << index;
		EXPECT_EQ(std::bit_cast<uint32_t>(circles.at(index).radius), radius) << index;
	};
	expect(0, 0x44F1CBD7u, 0x4520BCF6u, 0x416DC28Fu);
	expect(1, 0x44F18092u, 0x451FC133u, 0x40175C29u);
	expect(4, 0x44F17A75u, 0x451EF1CDu, 0x40175C29u);
	expect(6, 0x44F249DEu, 0x451EB95Bu, 0x40175C29u);
	expect(7, 0x44F32695u, 0x45200291u, 0x40175C29u);
	expect(11, 0x44F3F263u, 0x451F2121u, 0x40175C29u);
	expect(13, 0x44F4A478u, 0x45204397u, 0x41400000u);
	expect(19, 0x44F2EA21u, 0x45218F76u, 0x40175C29u);
	expect(38, 0x44F03D0Cu, 0x451F74CAu, 0x41400000u);
}

TEST(CreatureObstacles, ACreatureGoesIntoTheDojoBetweenThePlinths)
{
	auto dojo = AThing(Avoidance::Building, Shape::Outline, {120.0f, 40.0f, 200.0f});
	dojo.position = {1253.29f, 1021.62f};
	dojo.yAngle = 2.237f;
	dojo.outline = openblack::isle_obstacles::DojoOutline();
	const auto circles = CirclesOf(dojo, AWalker());
	ASSERT_EQ(circles.size(), 23u);
	// No circle holds the floor, whatever the size of the creature
	EXPECT_TRUE(std::ranges::none_of(
	    circles, [&](const auto& circle) { return glm::distance(circle.centre, dojo.position) < circle.radius + 30.0f; }));
	// The plinths stand on a ring with a way through between each two
	for (size_t i = 0; i < 18; ++i)
	{
		EXPECT_NEAR(glm::distance(circles.at(i).centre, dojo.position), 65.0f, 1e-2f);
		EXPECT_EQ(circles.at(i).radius, 6.0f);
		EXPECT_GT(glm::distance(circles.at(i).centre, circles.at((i + 1) % 18).centre), 22.0f);
	}
	// The outline turns with the building: the first plinth stands along the x axis of the model
	EXPECT_NEAR(circles[0].centre.x, 1253.29f + (std::cos(2.237f) * 65.0f), 1e-2f);
	EXPECT_NEAR(circles[0].centre.y, 1021.62f + (std::sin(2.237f) * 65.0f), 1e-2f);
}

TEST(CreatureObstacles, AnOutlineTakesTheScaleOfItsThing)
{
	auto lane = AThing(Avoidance::Building, Shape::Outline, {20.0f, 5.0f, 20.0f});
	lane.scale = 0.8f;
	lane.outline = openblack::isle_obstacles::BowlingEndOutline();
	const auto circles = CirclesOf(lane, AWalker());
	ASSERT_EQ(circles.size(), 21u);
	EXPECT_NEAR(circles[0].centre.x, -14.5f * 0.8f, k_Tolerance);
	EXPECT_NEAR(circles[0].centre.y, 19.5f * 0.8f, k_Tolerance);
	EXPECT_NEAR(circles[0].radius, 5.6f, k_Tolerance);
	EXPECT_EQ(openblack::isle_obstacles::StadiumOutline().size(), 36u);
}

TEST(CreatureObstacles, ACreatureGoesUpToTheTrunkOfTheEggTree)
{
	ecs::Registry registry;
	const auto place = [&registry](uint32_t row) {
		const auto entity = registry.Create();
		registry.Assign<ecs::components::Transform>(entity, glm::vec3(10.0f, 0.0f, 20.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<ecs::components::Feature>(entity, static_cast<FeatureInfo>(row));
		return *ecs::creature_obstacle_things::ThingOf(registry, entity);
	};
	const auto tree = place(89);
	EXPECT_EQ(ReachRadius(tree, AWalker()), 1.0f);
	const auto circles = CirclesOf(tree, AWalker());
	ASSERT_EQ(circles.size(), 1u);
	EXPECT_EQ(circles[0].radius, 3.0f);
	EXPECT_EQ(place(95).shape, Shape::Outline);
	// The features of the base game keep the outline of their model
	EXPECT_EQ(place(static_cast<uint32_t>(FeatureInfo::Pier)).shape, Shape::ModelBox);
}
