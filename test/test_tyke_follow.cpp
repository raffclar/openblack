/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <limits>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/TykeFollow.h"

using namespace openblack;
using namespace openblack::creature_tyke;
using creature_desires::Desire;

TEST(TykeFollow, TheAreaGrowsWithTheAgeToTwoHundredMetres)
{
	EXPECT_EQ(AreaRadius(0), 50.0f);
	EXPECT_EQ(AreaRadius(1), 51.0f);
	EXPECT_EQ(AreaRadius(149), 199.0f);
	EXPECT_EQ(AreaRadius(150), 200.0f);
	EXPECT_EQ(AreaRadius(4000000000u), 200.0f);
}

TEST(TykeFollow, ABodyProblemStartsBelowFourTenths)
{
	EXPECT_FALSE(HasBodyProblem({}));
	// The game compares the life and the energy with the double value 0.4, which is less than the float value 0.4
	EXPECT_FALSE(HasBodyProblem({.life = 0.4f}));
	EXPECT_TRUE(HasBodyProblem({.life = std::nextafter(0.4f, 0.0f)}));
	EXPECT_FALSE(HasBodyProblem({.energy = 0.4f}));
	EXPECT_TRUE(HasBodyProblem({.energy = 0.39f}));
	EXPECT_FALSE(HasBodyProblem({.exhaustion = 0.6f}));
	EXPECT_TRUE(HasBodyProblem({.exhaustion = std::nextafter(0.6f, 1.0f)}));
}

TEST(TykeFollow, OnlyALargeProblemMakesADesireDominant)
{
	EXPECT_EQ(BodyDesire({.life = 0.3f}), std::nullopt);
	EXPECT_EQ(BodyDesire({.exhaustion = 0.7f}), std::nullopt);
	EXPECT_EQ(BodyDesire({.life = 0.1f, .energy = 0.1f, .exhaustion = 0.9f}), Desire::RestoreHealth);
	EXPECT_EQ(BodyDesire({.energy = 0.1f, .exhaustion = 0.9f}), Desire::Hunger);
	EXPECT_EQ(BodyDesire({.exhaustion = 0.9f}), Desire::Tiredness);
	// The limit of the exhaustion is 1 less the float value 0.2, with no round to a float. The float value 0.8 is more.
	EXPECT_EQ(BodyDesire({.exhaustion = 0.8f}), Desire::Tiredness);
	EXPECT_EQ(BodyDesire({.exhaustion = std::nextafter(0.8f, 0.0f)}), std::nullopt);
	EXPECT_EQ(BodyDesire({.life = 0.2f}), std::nullopt);
}

TEST(TykeFollow, TheEnergyStaysBetweenZeroAndOne)
{
	EXPECT_EQ(KeptEnergy(-0.5f), 0.0f);
	EXPECT_EQ(KeptEnergy(0.1f), 0.1f);
	EXPECT_EQ(KeptEnergy(1.5f), 1.0f);
}

TEST(TykeFollow, TheTykeFollowsOnlyWhenNothingStopsIt)
{
	const Follow free {.masterFromHome = 10.0f, .largestFromHome = std::numeric_limits<float>::max()};
	EXPECT_TRUE(Follows(free));
	auto off = free;
	off.follow = false;
	EXPECT_FALSE(Follows(off));
	auto copies = free;
	copies.mimicking = true;
	EXPECT_FALSE(Follows(copies));
	auto joint = free;
	joint.partner = true;
	EXPECT_FALSE(Follows(joint));
	auto forced = free;
	forced.planForced = true;
	EXPECT_FALSE(Follows(forced));
}

TEST(TykeFollow, TheMasterMustBeNearerThanTheLargestDistanceFromHome)
{
	EXPECT_TRUE(Follows({.masterFromHome = 349.9f, .largestFromHome = 350.0f}));
	EXPECT_FALSE(Follows({.masterFromHome = 350.0f, .largestFromHome = 350.0f}));
	EXPECT_FALSE(Follows({.masterFromHome = 500.0f, .largestFromHome = 350.0f}));
}

TEST(TykeFollow, TheTykeWalksHomeOnlyInTheRegionOfItsHome)
{
	const Home far {.fromHome = 120.0f, .largestFromHome = 100.0f, .region = 3, .homeRegion = 3};
	EXPECT_TRUE(WalksHome(far));
	auto other = far;
	other.homeRegion = 4;
	EXPECT_FALSE(WalksHome(other));
	auto near = far;
	near.fromHome = 100.0f;
	EXPECT_FALSE(WalksHome(near));
	auto walking = far;
	walking.walking = true;
	EXPECT_FALSE(WalksHome(walking));
	auto teleporting = far;
	teleporting.teleporting = true;
	EXPECT_FALSE(WalksHome(teleporting));
	EXPECT_EQ(k_HomeArrivalShare, 1.0f);
}

TEST(TykeFollow, TheTykeInAnotherRegionGoesToTheNearestStoneOfItsRegion)
{
	// The list of the player of the master: two stones in the region of the tyke, one in the region of the master
	const std::vector<Stone> stones {{.region = 2, .distance = 90.0f},
	                                 {.region = 5, .distance = 400.0f},
	                                 {.region = 2, .distance = 40.0f},
	                                 {.region = 7, .distance = 10.0f}};
	const RegionTeleport teleport {.region = 2, .masterRegion = 5, .stones = stones};
	EXPECT_EQ(TeleportStone(teleport), std::optional<size_t>(2));
	// In the same region, the tyke goes to no stone
	auto same = teleport;
	same.masterRegion = 2;
	EXPECT_EQ(TeleportStone(same), std::nullopt);
	// A stone that controls the tyke already stops a new one
	auto teleporting = teleport;
	teleporting.teleporting = true;
	EXPECT_EQ(TeleportStone(teleporting), std::nullopt);
}

TEST(TykeFollow, TheTykeNeedsAStoneInBothRegions)
{
	const std::vector<Stone> noneAtMaster {{.region = 2, .distance = 90.0f}, {.region = 7, .distance = 10.0f}};
	EXPECT_EQ(TeleportStone({.region = 2, .masterRegion = 5, .stones = noneAtMaster}), std::nullopt);
	const std::vector<Stone> noneAtTyke {{.region = 5, .distance = 90.0f}};
	EXPECT_EQ(TeleportStone({.region = 2, .masterRegion = 5, .stones = noneAtTyke}), std::nullopt);
	EXPECT_EQ(TeleportStone({.region = 2, .masterRegion = 5}), std::nullopt);
}

TEST(TykeFollow, TheFirstOfTwoStonesAtTheSameDistanceWins)
{
	const std::vector<Stone> stones {
	    {.region = 5, .distance = 1.0f}, {.region = 2, .distance = 40.0f}, {.region = 2, .distance = 40.0f}};
	EXPECT_EQ(TeleportStone({.region = 2, .masterRegion = 5, .stones = stones}), std::optional<size_t>(1));
}

TEST(TykeFollow, AProblemOfTheBodyStopsAForcedMoveToAPoint)
{
	EXPECT_TRUE(StopsForcedMove(true, true, "MoveToPos"));
	EXPECT_FALSE(StopsForcedMove(false, true, "MoveToPos"));
	EXPECT_FALSE(StopsForcedMove(true, false, "MoveToPos"));
	EXPECT_FALSE(StopsForcedMove(true, true, "GoToTeleport"));
}

TEST(TykeFollow, TheMovedTykesComeFirstInTheOppositeOrderAfterASwap)
{
	const std::vector<int> moved {1, 2, 3};
	const std::vector<int> kept {7, 8};
	EXPECT_EQ(TykesAfterSwap<int>(moved, kept), (std::vector<int> {3, 2, 1, 7, 8}));
	EXPECT_EQ(TykesAfterSwap<int>({}, kept), kept);
	EXPECT_EQ(TykesAfterSwap<int>(moved, {}), (std::vector<int> {3, 2, 1}));
}

// In Creature Isle, a tyke with no activated desire goes back to the stage of a tyke
TEST(TykeFollow, ATykeWithNoActivatedDesireGoesBackToItsStage)
{
	creature_desires::Desires desires;
	EXPECT_FALSE(ReturnsToTykeStage(desires));
	for (auto& desire : desires.desires)
	{
		desire.activated = false;
	}
	EXPECT_TRUE(ReturnsToTykeStage(desires));
	// One activated desire is enough to stay
	desires[Desire::Compassion].activated = true;
	EXPECT_FALSE(ReturnsToTykeStage(desires));
	// On the Gods' Playground every desire counts as activated
	desires[Desire::Compassion].activated = false;
	desires.everyDesireActivated = true;
	EXPECT_FALSE(ReturnsToTykeStage(desires));
}
