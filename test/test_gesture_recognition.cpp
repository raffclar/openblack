/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <bit>
#include <filesystem>
#include <numbers>
#include <vector>

#include <GestureFile.h>
#include <gtest/gtest.h>

#include "Common/X87.h"
#include "Gestures/GestureMatcher.h"
#include "Gestures/GesturePaths.h"
#include "Gestures/GestureRecorder.h"
#include "Gestures/GestureRequests.h"
#include "Help/HelpProfile.h"

using namespace openblack;
using namespace openblack::gesture;

namespace
{
constexpr float k_Pi = std::numbers::pi_v<float>;
constexpr float k_ScreenAspect = 4.0f / 3.0f;

GestureRecorder Record(std::span<const glm::vec2> path)
{
	GestureRecorder recorder;
	for (const auto& point : path)
	{
		recorder.AddPoint(point, glm::vec3(point.x, 0.0f, point.y));
	}
	return recorder;
}

/// Templates made the way the game's were: by recording a drawing and keeping its key points
std::vector<gestures::GestureTemplate> FakeTemplates()
{
	std::vector<gestures::GestureTemplate> templates;
	const auto circle = Record(TraceCircle({300.0f, 300.0f}, 120.0f, true));
	templates.push_back(MakeTemplate(GestureType::Circle, circle.KeyPoints(), false, true, false, k_ScreenAspect));
	const auto scribble = Record(TraceScribble({300.0f, 300.0f}, 300.0f, 5));
	templates.push_back(MakeTemplate(GestureType::Scribble, scribble.KeyPoints(), true, false, true, k_ScreenAspect));
	const std::array<glm::vec2, 4> fork {glm::vec2 {100.0f, 400.0f}, {100.0f, 100.0f}, {300.0f, 100.0f}, {300.0f, 400.0f}};
	templates.push_back(
	    MakeTemplate(GestureType::ForkDown, Record(Trace(fork)).KeyPoints(), true, false, true, k_ScreenAspect));
	return templates;
}

std::optional<gestures::GestureFile> GameTemplates()
{
	const char* gamePath = std::getenv("OPENBLACK_GAME_PATH");
	if (gamePath == nullptr)
	{
		return std::nullopt;
	}
	gestures::GestureFile file;
	if (file.Open(std::filesystem::path(gamePath) / "Data" / "Gestures.jty") != gestures::GestureFileResult::Success)
	{
		return std::nullopt;
	}
	return file;
}
} // namespace

TEST(GestureAngles, HeadingsTurnsAndDirections)
{
	EXPECT_FLOAT_EQ(HeadingOf({1.0f, 0.0f}), 0.0f);
	EXPECT_NEAR(HeadingOf({0.0f, -1.0f}), 1.5f * k_Pi, 1e-5f);
	EXPECT_NEAR(TurnBetween(0.1f, 2.0f * k_Pi - 0.1f), -0.2f, 1e-5f);
	EXPECT_NEAR(TurnBetween(2.0f * k_Pi - 0.1f, 0.1f), 0.2f, 1e-5f);
	// Up the screen is 0, right 2, down 4, left 6
	EXPECT_EQ(DirectionOf(HeadingOf({0.0f, -1.0f})), 0);
	EXPECT_EQ(DirectionOf(HeadingOf({1.0f, 0.0f})), 2);
	EXPECT_EQ(DirectionOf(HeadingOf({0.0f, 1.0f})), 4);
	EXPECT_EQ(DirectionOf(HeadingOf({-1.0f, 0.0f})), 6);
	EXPECT_EQ(DirectionOf(HeadingOf({1.0f, -1.0f})), 1);
}

TEST(GestureAngles, AHalfTurnBackIsAHalfTurnOn)
{
	// Exactly half a turn either way is half a turn on, as in the game
	EXPECT_EQ(TurnBetween(k_Pi, 0.0f), k_Pi);
	EXPECT_EQ(TurnBetween(0.0f, k_Pi), k_Pi);
	EXPECT_NEAR(TurnBetween(k_Pi, 0.01f), -k_Pi + 0.01f, 1e-5f);
}

TEST(GestureAngles, ADirectionMultipliesByTheGamesInverseOfTwoPi)
{
	// The game multiplies by its float one over two pi. Dividing by two pi gives 6 for this heading, near the line
	// between the directions 5 and 6
	EXPECT_EQ(DirectionOf(std::bit_cast<float>(0x402FEDE0u)), 5);
}

TEST(GestureAngles, AHeadingRoundsToAFloatOneTime)
{
	// Going left, the heading is the float of pi; up the screen it is the float of the wide arctangent plus two pi
	EXPECT_EQ(HeadingOf({-1.0f, 0.0f}), k_Pi);
	EXPECT_EQ(HeadingOf({0.0f, -3.0f}), openblack::x87::Add(-std::numbers::pi / 2.0, 2.0f * k_Pi));
}

TEST(GestureRecorder, ThePathIsMeasuredInThePixelsOfTheDefaultScreen)
{
	using namespace openblack::gesture;
	// The default screen of 800x600 keeps its pixels
	EXPECT_FLOAT_EQ(ReferencePerPixel({800.0f, 600.0f}), 1.0f);
	EXPECT_FLOAT_EQ(ReferencePerPixel({1600.0f, 1200.0f}), 0.5f);
	// A wide screen is measured by its height, as its 4:3 middle fills it from top to bottom
	EXPECT_FLOAT_EQ(ReferencePerPixel({1920.0f, 1080.0f}), 600.0f / 1080.0f);
	// A screen narrower than 4:3 is measured by its width, as the pointer measures it
	EXPECT_FLOAT_EQ(ReferencePerPixel({1280.0f, 1024.0f}), 600.0f / 960.0f);
	// A screen with no size keeps its pixels
	EXPECT_FLOAT_EQ(ReferencePerPixel({0.0f, 0.0f}), 1.0f);
	// The size of a screen in those pixels
	EXPECT_EQ(ReferenceScreen(4.0f / 3.0f), glm::vec2(800.0f, 600.0f));
	EXPECT_FLOAT_EQ(ReferenceScreen(16.0f / 9.0f).y, 600.0f);
	EXPECT_FLOAT_EQ(ReferenceScreen(1280.0f / 1024.0f).x, 800.0f);
	EXPECT_FLOAT_EQ(ReferenceScreen(1280.0f / 1024.0f).y, 640.0f);
}

TEST(GestureRecorder, AStraightStrokeHasNoCorners)
{
	const std::array<glm::vec2, 2> stroke {glm::vec2 {100.0f, 100.0f}, {500.0f, 100.0f}};
	const auto recorder = Record(Trace(stroke));
	const auto keys = recorder.KeyPoints();
	ASSERT_EQ(keys.size(), 2u);
	EXPECT_EQ(keys.front().screen, glm::vec2(100.0f, 100.0f));
	EXPECT_EQ(keys.front().direction, 2);
}

TEST(GestureRecorder, ARightAngleIsACorner)
{
	const std::array<glm::vec2, 3> stroke {glm::vec2 {100.0f, 100.0f}, {400.0f, 100.0f}, {400.0f, 400.0f}};
	const auto recorder = Record(Trace(stroke));
	const auto keys = recorder.KeyPoints();
	ASSERT_EQ(keys.size(), 3u);
	EXPECT_NEAR(keys[1].screen.x, 400.0f, 1.0f);
	EXPECT_NEAR(keys[1].screen.y, 100.0f, 1.0f);
	// Turning right on the screen, y down, is a positive turn
	EXPECT_NEAR(keys[1].turn, k_Pi / 2.0f, 0.05f);
	EXPECT_EQ(keys[1].direction, 4);
}

TEST(GestureRecorder, KeepsTheLastEightyPoints)
{
	GestureRecorder recorder;
	for (int i = 0; i < 200; ++i)
	{
		recorder.AddPoint({static_cast<float>(i * 5), 100.0f}, glm::vec3(0.0f));
	}
	EXPECT_EQ(recorder.Count(), k_Capacity);
	EXPECT_EQ(recorder.At(0).screen.x, 600.0f);
	EXPECT_EQ(recorder.At(0).key, KeyType::Start);
	EXPECT_EQ(recorder.At(k_Capacity - 1).key, KeyType::End);
}

TEST(GestureRecorder, HeldStillItForgetsThePath)
{
	GestureRecorder recorder;
	recorder.AddPoint({10.0f, 10.0f}, glm::vec3(0.0f));
	recorder.AddPoint({50.0f, 10.0f}, glm::vec3(0.0f));
	for (uint32_t i = 0; i < k_StillSamples + 2; ++i)
	{
		recorder.AddPoint({90.0f, 10.0f}, glm::vec3(0.0f));
	}
	EXPECT_LT(recorder.Count(), 5u);
	EXPECT_EQ(recorder.At(0).screen, glm::vec2(90.0f, 10.0f));
}

TEST(GestureRecorder, OverNothingTheLastLandPointStandsIn)
{
	GestureRecorder recorder;
	recorder.AddPoint({10.0f, 10.0f});
	EXPECT_TRUE(recorder.Empty());
	recorder.AddPoint({10.0f, 10.0f}, {1.0f, 2.0f, 3.0f});
	recorder.AddPoint({40.0f, 10.0f});
	EXPECT_EQ(recorder.At(1).world, glm::vec3(1.0f, 2.0f, 3.0f));
}

TEST(GestureMatcher, AspectBands)
{
	EXPECT_TRUE(AspectFits(0.1f, 0.05f));
	EXPECT_FALSE(AspectFits(0.1f, 0.8f));
	EXPECT_TRUE(AspectFits(1.0f, 0.8f));
	EXPECT_FALSE(AspectFits(1.0f, 9.0f));
	EXPECT_TRUE(AspectFits(9.0f, 0.8f));
	EXPECT_FALSE(AspectFits(9.0f, 0.05f));
	// A square on a 4:3 screen is three quarters wide against tall, as the game measures it
	EXPECT_NEAR(AspectOf({.min = {0.0f, 0.0f}, .max = {99.0f, 99.0f}}, k_ScreenAspect), 0.75f, 1e-5f);
	// A screen narrower than 4:3 scales the height by its own shape
	EXPECT_NEAR(AspectOf({.min = {0.0f, 0.0f}, .max = {99.0f, 99.0f}}, 1.25f), 0.8f, 1e-5f);
}

TEST(GestureMatcher, AShapeHasTheSameAspectOnAWideScreenAsOnA4By3Screen)
{
	const ScreenBox box {.min = {10.0f, 20.0f}, .max = {109.0f, 69.0f}};
	const auto fourByThree = AspectOf(box, k_ScreenAspect);
	EXPECT_EQ(AspectOf(box, 16.0f / 9.0f), fourByThree);
	EXPECT_EQ(AspectOf(box, 5120.0f / 1190.0f), fourByThree);
}

TEST(GestureMatcher, RecognisesACircleAnywhereAtAnySize)
{
	const auto templates = FakeTemplates();
	const auto drawn = Record(TraceCircle({700.0f, 400.0f}, 200.0f, true));
	const auto match = Recognise(templates, GestureType::Circle, drawn.KeyPoints(), k_ScreenAspect);
	ASSERT_TRUE(match.has_value());
	EXPECT_EQ(match->templateIndex, 0u);
	EXPECT_FALSE(match->mirrored);
	EXPECT_LE(match->largestDifference, k_TurnTolerance);
	EXPECT_FALSE(Recognise(templates, GestureType::Scribble, drawn.KeyPoints(), k_ScreenAspect).has_value());
}

TEST(GestureMatcher, ACircleTheOtherWayRoundIsItsMirrorImage)
{
	auto templates = FakeTemplates();
	const auto drawn = Record(TraceCircle({500.0f, 400.0f}, 150.0f, false));
	const auto match = Recognise(templates, GestureType::Circle, drawn.KeyPoints(), k_ScreenAspect);
	ASSERT_TRUE(match.has_value());
	EXPECT_TRUE(match->mirrored);
	templates.front().allowMirror = 0;
	EXPECT_FALSE(Recognise(templates, GestureType::Circle, drawn.KeyPoints(), k_ScreenAspect).has_value());
}

TEST(GestureMatcher, RecognisesAScribbleButNotATallOne)
{
	const auto templates = FakeTemplates();
	const auto wide = Record(TraceScribble({400.0f, 300.0f}, 250.0f, 5));
	EXPECT_TRUE(Recognise(templates, GestureType::Scribble, wide.KeyPoints(), k_ScreenAspect).has_value());
	// The same strokes up and down set off another way and are too tall
	std::vector<glm::vec2> corners;
	for (int i = 0; i <= 5; ++i)
	{
		corners.emplace_back(400.0f + static_cast<float>(i) * 2.0f, i % 2 == 0 ? 200.0f : 450.0f);
	}
	const auto tall = Record(Trace(corners));
	EXPECT_FALSE(Recognise(templates, GestureType::Scribble, tall.KeyPoints(), k_ScreenAspect).has_value());
}

TEST(GestureMatcher, ADifferentShapeIsntRecognised)
{
	const auto templates = FakeTemplates();
	const auto scribble = Record(TraceScribble({400.0f, 300.0f}, 250.0f, 5));
	EXPECT_FALSE(Recognise(templates, GestureType::ForkDown, scribble.KeyPoints(), k_ScreenAspect).has_value());
	const std::array<glm::vec2, 4> fork {glm::vec2 {500.0f, 500.0f}, {500.0f, 300.0f}, {650.0f, 300.0f}, {650.0f, 500.0f}};
	EXPECT_TRUE(Recognise(templates, GestureType::ForkDown, Record(Trace(fork)).KeyPoints(), k_ScreenAspect).has_value());
	const auto closest = ClosestMatch(templates, Record(Trace(fork)).KeyPoints(), k_ScreenAspect);
	ASSERT_TRUE(closest.has_value());
	EXPECT_EQ(closest->templateIndex, 2u);
}

TEST(GestureMatcher, ACirclesPlaceAndSize)
{
	const auto templates = FakeTemplates();
	const auto drawn = Record(TraceCircle({400.0f, 300.0f}, 100.0f, true));
	const auto match = Recognise(templates, GestureType::Circle, drawn.KeyPoints(), k_ScreenAspect);
	ASSERT_TRUE(match.has_value());
	const auto box = GestureBox(drawn, *match);
	EXPECT_NEAR(BoxMiddle(box).x, 400.0f, 15.0f);
	EXPECT_NEAR(BoxMiddle(box).y, 300.0f, 15.0f);
	const auto edge = CircleEdgePixel(box);
	EXPECT_NEAR(static_cast<float>(edge.x) - BoxMiddle(box).x, 100.0f, 15.0f);
	EXPECT_EQ(edge.y, CircleMiddlePixel(box).y);
}

TEST(GestureMatcher, TheMiddleOfABoxCountsThePixelsAtBothEnds)
{
	const ScreenBox box {.min = {10.0f, 20.0f}, .max = {19.0f, 29.0f}};
	EXPECT_EQ(BoxMiddle(box), glm::vec2(15.0f, 25.0f));
}

TEST(GestureMatcher, TheCirclesPixelsAreCutToWholePixels)
{
	// 201.7 pixels wide and 70.4 tall: the middle is at 201.05, 85.9
	const ScreenBox box {.min = {100.2f, 50.7f}, .max = {300.9f, 120.1f}};
	EXPECT_EQ(CircleMiddlePixel(box), glm::ivec2(201, 85));
	// Half the larger side out from the middle: 100.85 + 201.05
	EXPECT_EQ(CircleEdgePixel(box), glm::ivec2(301, 85));
	// A tall box: half its height out to the right
	const ScreenBox tall {.min = {0.0f, 0.0f}, .max = {9.0f, 99.0f}};
	EXPECT_EQ(CircleEdgePixel(tall), glm::ivec2(55, 50));
}

TEST(GestureMatcher, ADistanceFromTheEye)
{
	EXPECT_FLOAT_EQ(DistanceFromEye({1.0f, 2.0f, 3.0f}, {4.0f, 2.0f, 7.0f}), 5.0f);
}

TEST(GestureMatcher, ACirclesRadiusIsMeasuredAcrossTheHeadingOfTheCamera)
{
	const glm::vec3 eye {0.0f, 50.0f, 0.0f};
	// Heading 0: across the view is along x. The height and the depth do not count, and the radius is a little more.
	EXPECT_FLOAT_EQ(CircleRadius(eye, {10.0f, 0.0f, 7.0f}, {30.0f, 3.0f, 2.0f}, 0.0f), 21.0f);
	// A quarter turn: across the view is along z
	EXPECT_NEAR(CircleRadius(eye, {10.0f, 0.0f, 7.0f}, {30.0f, 3.0f, 2.0f}, std::numbers::pi_v<float> * 0.5f), 5.25f, 1e-4f);
	// The edge may be on either side
	EXPECT_FLOAT_EQ(CircleRadius(eye, {30.0f, 0.0f, 7.0f}, {10.0f, 3.0f, 2.0f}, 0.0f), 21.0f);
}

TEST(GestureRequests, NothingToDoNothingWaitedFor)
{
	EXPECT_TRUE(Requests({}).empty());
}

TEST(GestureRequests, AStormSeedWaitsForACircleThenPowersUp)
{
	HandContext context;
	context.seed = HandContext::Seed {.sizingGesture = GestureType::Circle,
	                                  .powerUpGestures = {GestureType::InverseSpiral, GestureType::Spiral, GestureType::None}};
	// Without the Action button held, the storm isn't readied to be sized
	EXPECT_EQ(Requests(context).size(), 3u);
	context.actionHeld = true;
	const auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 4u);
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Circle, .purpose = Purpose::SizeCircle}));
	EXPECT_EQ(requests[1], (Request {.gesture = GestureType::Scribble, .purpose = Purpose::DropSeed}));
	EXPECT_EQ(requests[2], (Request {.gesture = GestureType::InverseSpiral, .purpose = Purpose::PowerUp, .powerUpLevel = 0}));
	EXPECT_EQ(requests[3], (Request {.gesture = GestureType::Spiral, .purpose = Purpose::PowerUp, .powerUpLevel = 1}));

	// With a circle remembered and level 0 asked for, only the other level and the scribble that calls it off
	context.circleRemembered = true;
	context.seed->askedPowerUp = GestureType::InverseSpiral;
	const auto later = Requests(context);
	ASSERT_EQ(later.size(), 2u);
	EXPECT_TRUE(later[0].callsOff);
	EXPECT_EQ(later[1].powerUpLevel, 1);
}

// The level asked for is not waited for again, though the seed still casts at its old level until its icon charged it
TEST(GestureRequests, ThePowerUpAskedForIsNotWaitedForAgain)
{
	HandContext context;
	context.seed = HandContext::Seed {.powerUpGestures = {GestureType::InverseSpiral, GestureType::Spiral, GestureType::None},
	                                  .powerUp = -1,
	                                  .askedPowerUp = GestureType::Spiral};
	const auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 2u);
	EXPECT_EQ(requests[0].purpose, Purpose::DropSeed);
	EXPECT_TRUE(requests[0].callsOff);
	EXPECT_EQ(requests[1], (Request {.gesture = GestureType::InverseSpiral, .purpose = Purpose::PowerUp, .powerUpLevel = 0}));
	// A seed at level 1 with no power-up asked for waits for both levels, and its scribble drops it
	context.seed->powerUp = 1;
	context.seed->askedPowerUp = GestureType::None;
	const auto unasked = Requests(context);
	ASSERT_EQ(unasked.size(), 3u);
	EXPECT_FALSE(unasked[0].callsOff);
	EXPECT_EQ(unasked[2].powerUpLevel, 1);
}

// The hand offers only the levels that the icon can charge for the player
TEST(GestureRequests, TheHandOffersOnlyTheLevelsTheIconCanCharge)
{
	const std::array<GestureType, 3> gestures {GestureType::InverseSpiral, GestureType::Spiral, GestureType::None};
	EXPECT_EQ(OfferedPowerUps(gestures, {true, false, true}),
	          (std::array<GestureType, 3> {GestureType::InverseSpiral, GestureType::None, GestureType::None}));
	EXPECT_EQ(OfferedPowerUps(gestures, {false, false, false}),
	          (std::array<GestureType, 3> {GestureType::None, GestureType::None, GestureType::None}));
	EXPECT_EQ(OfferedPowerUps(gestures, {true, true, true}), gestures);
}

TEST(GestureRequests, ASeedThatCantPowerUpIsStillDroppedByAScribble)
{
	HandContext context;
	context.seed = HandContext::Seed {.ready = false, .powerUpGestures = {GestureType::Spiral}};
	const auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0].purpose, Purpose::DropSeed);
}

// The help counts a power-up, the special move and a scribble about a miracle that the hand can power up
TEST(GestureRequests, TheHelpCountsSomeGestures)
{
	HandContext context;
	context.seed = HandContext::Seed {.powerUpGestures = {GestureType::Spiral}};
	const Request scribble {.gesture = GestureType::Scribble, .purpose = Purpose::DropSeed};
	EXPECT_EQ(HelpEventOf(scribble, context), help::profile::k_GestureDropMiracle);
	// A seed powered up already with no power-up asked for is dropped
	context.seed->powerUp = 0;
	EXPECT_EQ(HelpEventOf(scribble, context), help::profile::k_GestureDropMiracle);
	context.seed->askedPowerUp = GestureType::Spiral;
	EXPECT_EQ(HelpEventOf(scribble, context), help::profile::k_GestureStopPowerUp);
	EXPECT_EQ(HelpEventOf({.gesture = GestureType::Spiral, .purpose = Purpose::PowerUp, .powerUpLevel = 0}, context),
	          help::profile::k_GesturePowerUp);
	EXPECT_EQ(HelpEventOf({.gesture = GestureType::Star, .purpose = Purpose::FightSpecialMove}, context),
	          help::profile::k_GestureSpecialMove);
	// A miracle that is not ready, or not from an icon, falls out of the hand without a count
	context.seed->ready = false;
	EXPECT_FALSE(HelpEventOf(scribble, context).has_value());
	context.seed->ready = true;
	context.seed->canPowerUp = false;
	EXPECT_FALSE(HelpEventOf(scribble, context).has_value());
	// The circle, the leash and a fight miracle do not count
	EXPECT_FALSE(HelpEventOf({.gesture = GestureType::Circle, .purpose = Purpose::SizeCircle}, context).has_value());
	EXPECT_FALSE(HelpEventOf({.gesture = GestureType::SquareSpirial, .purpose = Purpose::LeashGesture}, context).has_value());
	EXPECT_FALSE(HelpEventOf({.gesture = GestureType::Spiral, .purpose = Purpose::FightMiracle}, context).has_value());
}

// The help counts a cast with a power-up. A miracle that a circle sizes counts only when the circle was the last gesture.
TEST(GestureRequests, TheHelpCountsACastWithAPowerUp)
{
	HandContext::Seed seed {.powerUpGestures = {GestureType::Spiral}};
	EXPECT_FALSE(CountsPoweredUpCast(seed, GestureType::None));
	// The level of the seed does not count, only the power-up asked for
	seed.powerUp = 0;
	EXPECT_FALSE(CountsPoweredUpCast(seed, GestureType::None));
	seed.askedPowerUp = GestureType::Spiral;
	EXPECT_TRUE(CountsPoweredUpCast(seed, GestureType::None));
	seed.cast = true;
	EXPECT_FALSE(CountsPoweredUpCast(seed, GestureType::None));
	seed.cast = false;
	seed.canPowerUp = false;
	EXPECT_FALSE(CountsPoweredUpCast(seed, GestureType::None));
	seed.canPowerUp = true;
	seed.sizingGesture = GestureType::Circle;
	EXPECT_FALSE(CountsPoweredUpCast(seed, GestureType::Spiral));
	EXPECT_TRUE(CountsPoweredUpCast(seed, GestureType::Circle));
}

// A cast passes the check of its sizing gesture when no gesture sizes the miracle, or when the gesture kept for the cast
// is the sizing gesture. Only a cast that passes starts the path of the gesture again.
TEST(GestureRequests, ACastPassesTheSizingCheckWithTheGestureThatSizesIt)
{
	static_assert(PassesSizingCheck(GestureType::None, GestureType::None));
	static_assert(PassesSizingCheck(GestureType::None, GestureType::Spiral));
	static_assert(PassesSizingCheck(GestureType::Circle, GestureType::Circle));
	static_assert(!PassesSizingCheck(GestureType::Circle, GestureType::None));
	static_assert(!PassesSizingCheck(GestureType::Circle, GestureType::Spiral));
	EXPECT_TRUE(PassesSizingCheck(GestureType::Circle, GestureType::Circle));
}

// The hand keeps the circle and the power-up gestures for the check of a cast. Only the gestures of the selection, the
// R, the leash and the scribbles of a seed or a picker clear it. The other gestures do not change it.
TEST(GestureRequests, TheKeptGestureIsTheLastCircleOrPowerUp)
{
	EXPECT_EQ(KeptAfter(Purpose::SizeCircle, GestureType::Circle, GestureType::None), GestureType::Circle);
	EXPECT_EQ(KeptAfter(Purpose::PowerUp, GestureType::Infinity, GestureType::Circle), GestureType::Infinity);
	for (const auto purpose : {Purpose::DropSeed, Purpose::LeashGesture, Purpose::PickLeash, Purpose::ClosePicker,
	                           Purpose::OpenSelection, Purpose::SelectMiracle, Purpose::CloseSelection, Purpose::RepeatMiracle})
	{
		EXPECT_EQ(KeptAfter(purpose, GestureType::Spiral, GestureType::Circle), GestureType::None) << Name(purpose);
	}
	for (const auto purpose : {Purpose::ShakeOffLeash, Purpose::ShakeOffHeld, Purpose::FightSpecialMove, Purpose::FightMiracle,
	                           Purpose::HiddenScript, Purpose::CancelCharge})
	{
		EXPECT_EQ(KeptAfter(purpose, GestureType::Scribble, GestureType::Circle), GestureType::Circle) << Name(purpose);
	}
}

// The kept gesture has no time limit: a circle stays kept after any number of gestures that do not change it, and a
// cast at a thing still passes its check with it
TEST(GestureRequests, TheKeptGestureDoesNotGoOutOfDate)
{
	auto kept = KeptAfter(Purpose::SizeCircle, GestureType::Circle, GestureType::None);
	for (int i = 0; i < 1000; ++i)
	{
		kept = KeptAfter(Purpose::ShakeOffHeld, GestureType::Scribble, kept);
	}
	EXPECT_TRUE(PassesSizingCheck(GestureType::Circle, kept));
	// A spiral that opens the selection clears it, and the check then fails
	kept = KeptAfter(Purpose::OpenSelection, GestureType::Spiral, kept);
	EXPECT_FALSE(PassesSizingCheck(GestureType::Circle, kept));
}

// A cast at the land keeps the remembered circle or none before its check. A cast with a power-up asked for keeps the
// power-up after its check. Another cast keeps what it had.
TEST(GestureRequests, ACastChangesTheKeptGesture)
{
	static_assert(KeptForLandCast(true, GestureType::Circle) == GestureType::Circle);
	static_assert(KeptForLandCast(false, GestureType::Circle) == GestureType::None);
	static_assert(KeptAfterCast(GestureType::Circle, true, GestureType::Infinity) == GestureType::Infinity);
	static_assert(KeptAfterCast(GestureType::Circle, false, GestureType::Infinity) == GestureType::Circle);
	EXPECT_EQ(KeptForLandCast(false, GestureType::Circle), GestureType::None);
}

TEST(GestureRequests, OutOfInfluenceOnlyASeedBeingPoweredUpIsScribbledAway)
{
	HandContext context;
	context.inInfluence = false;
	// A seed from a globe can't be powered up, and outside the player's influence it can't be dropped either
	context.seed = HandContext::Seed {.powerUpGestures = {GestureType::Spiral}, .canPowerUp = false};
	EXPECT_TRUE(Requests(context).empty());
	// A seed being powered up is scribbled away wherever the hand is
	context.seed->canPowerUp = true;
	const auto requests = Requests(context);
	ASSERT_FALSE(requests.empty());
	EXPECT_EQ(requests[0].purpose, Purpose::DropSeed);
}

TEST(GestureRequests, InCreatureIsleASeedIsScribbledAwayOutOfInfluenceToo)
{
	HandContext context;
	context.inInfluence = false;
	context.seedShake = SeedShakeRuleOf(edition::Edition::CreatureIsle);
	context.seed = HandContext::Seed {.powerUpGestures = {GestureType::Spiral}, .canPowerUp = false};
	const auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Scribble, .purpose = Purpose::DropSeed}));
	// A thing that is not a seed stays in the hand there
	context.seed.reset();
	context.holdingObject = true;
	EXPECT_TRUE(Requests(context).empty());
	EXPECT_EQ(SeedShakeRuleOf(edition::Edition::Base), SeedShakeRule::InInfluence);
}

TEST(GestureRequests, AThingInTheHandIsShakenOutOnlyInInfluence)
{
	HandContext context;
	context.holdingObject = true;
	// A leash in the hand isn't shaken off while the hand holds a thing: the thing is
	context.creature = HandContext::Creature {.leashed = true};
	auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Scribble, .purpose = Purpose::ShakeOffHeld}));
	EXPECT_FALSE(ShowsRecognition(Purpose::ShakeOffHeld));
	context.inInfluence = false;
	EXPECT_TRUE(Requests(context).empty());
}

TEST(GestureRequests, ACircleIsWaitedForWhetherOrNotTheSeedIsReadyOrCast)
{
	HandContext context;
	context.actionHeld = true;
	context.seed = HandContext::Seed {.ready = false, .cast = true, .sizingGesture = GestureType::Circle};
	const auto requests = Requests(context);
	ASSERT_FALSE(requests.empty());
	EXPECT_EQ(requests[0].purpose, Purpose::SizeCircle);
}

TEST(GestureRequests, EveryGestureButAScribbleIsShownRecognised)
{
	EXPECT_TRUE(ShowsRecognition(Purpose::SizeCircle));
	EXPECT_TRUE(ShowsRecognition(Purpose::PowerUp));
	EXPECT_TRUE(ShowsRecognition(Purpose::LeashGesture));
	EXPECT_TRUE(ShowsRecognition(Purpose::PickLeash));
	EXPECT_FALSE(ShowsRecognition(Purpose::DropSeed));
	EXPECT_FALSE(ShowsRecognition(Purpose::ShakeOffLeash));
	EXPECT_FALSE(ShowsRecognition(Purpose::ClosePicker));
}

TEST(GestureRequests, TheChainFollowsAMiracleOnceAMiracleTurnedInTheHand)
{
	// No miracle in the hand: no chain
	EXPECT_FALSE(ChainFollows(std::nullopt, true));
	// A miracle from a globe can not be powered up and no circle sizes it
	const HandContext::Seed globe {.canPowerUp = false};
	EXPECT_FALSE(ChainFollows(globe, false));
	// After the first turn of a miracle in the hand on the land, the chain follows every miracle in the hand
	EXPECT_TRUE(ChainFollows(globe, true));
	// A miracle that the hand can power up, and one that a circle sizes, always have the chain
	EXPECT_TRUE(ChainFollows(HandContext::Seed {}, false));
	EXPECT_TRUE(ChainFollows(HandContext::Seed {.sizingGesture = GestureType::Circle, .canPowerUp = false}, false));
}

TEST(GestureRequests, TheLeash)
{
	HandContext context;
	context.creature = HandContext::Creature {.knows = {false, true, false}};
	// Unleashed, knowing a leash: the leash gesture puts it on, the leash picked to put on next
	auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0],
	          (Request {.gesture = GestureType::SquareSpirial, .purpose = Purpose::LeashGesture, .leash = LeashType::Rope}));

	// Held in the hand, knowing one leash: a scribble shakes it off; the leash gesture has nothing to pick
	context.creature->leashed = true;
	context.creature->worn = LeashType::Rope;
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0].purpose, Purpose::ShakeOffLeash);

	// Tied to something, it stays on
	context.creature->tied = true;
	EXPECT_TRUE(Requests(context).empty());

	// Knowing all three: the leash gesture opens the picker, which offers the other two
	context.creature->tied = false;
	context.creature->knows = {true, true, true};
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 2u);
	EXPECT_EQ(requests[1].purpose, Purpose::LeashGesture);
	context.pickerOpen = true;
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 4u);
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Scribble, .purpose = Purpose::ClosePicker}));
	EXPECT_EQ(requests[1],
	          (Request {.gesture = GestureType::VerticalScribble, .purpose = Purpose::PickLeash, .leash = LeashType::Evil}));
	EXPECT_EQ(requests[2], (Request {.gesture = GestureType::Heart, .purpose = Purpose::PickLeash, .leash = LeashType::Good}));
	// The scribble closes the picker before it could shake the leash off
	EXPECT_EQ(requests[3].purpose, Purpose::ShakeOffLeash);

	// A fighting creature can't be leashed by gesture
	context = {};
	context.creature = HandContext::Creature {.fighting = true, .knows = {false, true, false}};
	EXPECT_TRUE(Requests(context).empty());
}

// A scribble of the empty hand stops the charge of an icon for the hand, unless it shakes off the leash first
TEST(GestureRequests, AScribbleOfTheEmptyHandStopsTheChargeOfAnIcon)
{
	const Request cancel {.gesture = GestureType::Scribble, .purpose = Purpose::CancelCharge};
	HandContext context;
	EXPECT_TRUE(Requests(context).empty());

	context.iconCharging = true;
	auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0], cancel);
	EXPECT_FALSE(ShowsRecognition(Purpose::CancelCharge));
	EXPECT_TRUE(RestsAfter(Purpose::CancelCharge));
	EXPECT_FALSE(HelpEventOf(cancel, context).has_value());

	// The leash in the hand comes off first; a leash tied to something lets the scribble stop the charge
	context.creature = HandContext::Creature {.leashed = true, .knows = {false, true, false}, .worn = LeashType::Rope};
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0].purpose, Purpose::ShakeOffLeash);
	context.creature->tied = true;
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0], cancel);

	// A thing or a seed in the hand: the scribble does not stop a charge
	context.holdingObject = true;
	EXPECT_EQ(std::ranges::count(Requests(context), cancel), 0);
	context.holdingObject = false;
	context.seed = HandContext::Seed {};
	EXPECT_EQ(std::ranges::count(Requests(context), cancel), 0);
}

TEST(GestureRequests, OnLandOneTheLeashPickerAlsoWaitsForTheSquareWave)
{
	HandContext context;
	context.creature = HandContext::Creature {.leashed = true, .knows = {true, false, true}, .worn = LeashType::Rope};
	context.pickerOpen = true;
	const auto hidden = Request {.gesture = GestureType::SquareWave, .purpose = Purpose::HiddenScript};

	// Not on Land 1: the picker does not wait for the square wave
	EXPECT_EQ(std::ranges::count(Requests(context), hidden), 0);

	// On Land 1: the square wave comes after the scribble and before the leashes
	context.hiddenScriptLand = true;
	const auto requests = Requests(context);
	ASSERT_GE(requests.size(), 3u);
	EXPECT_EQ(requests[0].purpose, Purpose::ClosePicker);
	EXPECT_EQ(requests[1], hidden);
	EXPECT_EQ(requests[2].purpose, Purpose::PickLeash);

	// Without the open picker, or with the leash off, the hand does not wait for it
	context.pickerOpen = false;
	EXPECT_EQ(std::ranges::count(Requests(context), hidden), 0);
	context.pickerOpen = true;
	context.creature->leashed = false;
	EXPECT_EQ(std::ranges::count(Requests(context), hidden), 0);
}

TEST(GestureRequests, OnlyASinglePlayerGameOnLandOneWaitsForTheSquareWave)
{
	EXPECT_TRUE(HiddenScriptLand(1, false, false));
	EXPECT_FALSE(HiddenScriptLand(2, false, false));
	EXPECT_FALSE(HiddenScriptLand(0, false, false));
	// A skirmish or a network game on Land 1 does not wait for it
	EXPECT_FALSE(HiddenScriptLand(1, true, false));
	EXPECT_FALSE(HiddenScriptLand(1, false, true));
}

TEST(GestureRequests, TheSquareWaveShowsNothingAndTheHandDoesNotStop)
{
	EXPECT_FALSE(ShowsRecognition(Purpose::HiddenScript));
	EXPECT_FALSE(RestsAfter(Purpose::HiddenScript));
	EXPECT_TRUE(RestsAfter(Purpose::ClosePicker));
	EXPECT_TRUE(RestsAfter(Purpose::PickLeash));
	EXPECT_TRUE(RestsAfter(Purpose::ShakeOffLeash));
	EXPECT_EQ(Name(GestureType::SquareWave), "square wave");
}

TEST(GestureMatcher, RecognisesASquareWave)
{
	const std::array<glm::vec2, 9> wave {glm::vec2 {100.0f, 220.0f}, {100.0f, 100.0f}, {200.0f, 100.0f},
	                                     {200.0f, 220.0f},           {300.0f, 220.0f}, {300.0f, 100.0f},
	                                     {400.0f, 100.0f},           {400.0f, 220.0f}, {500.0f, 220.0f}};
	const std::vector templates {
	    MakeTemplate(GestureType::SquareWave, Record(Trace(wave)).KeyPoints(), true, false, false, k_ScreenAspect)};
	// The same wave, drawn smaller in another place
	std::array<glm::vec2, 9> drawn {};
	std::ranges::transform(wave, drawn.begin(), [](glm::vec2 point) { return (point * 0.6f) + glm::vec2(250.0f, 300.0f); });
	EXPECT_TRUE(Recognise(templates, GestureType::SquareWave, Record(Trace(drawn)).KeyPoints(), k_ScreenAspect).has_value());
	// A scribble is not a square wave
	const auto scribble = Record(TraceScribble({300.0f, 300.0f}, 300.0f, 5));
	EXPECT_FALSE(Recognise(templates, GestureType::SquareWave, scribble.KeyPoints(), k_ScreenAspect).has_value());
}

TEST(GestureRequests, TheLeashPickerClosesByItself)
{
	LeashPicker picker;
	picker.Open();
	EXPECT_TRUE(picker.Update(20.0f, 25.0f, true));
	EXPECT_TRUE(picker.open);
	// In the frame that its time runs out, it still waits for its gestures, and then it is closed
	EXPECT_TRUE(picker.Update(6.0f, 25.0f, true));
	EXPECT_FALSE(picker.open);
	EXPECT_FALSE(picker.Update(0.1f, 25.0f, true));
	// When it may not stay open, it closes at once and waits for nothing
	picker.Open();
	EXPECT_FALSE(picker.Update(0.1f, 25.0f, false));
	EXPECT_FALSE(picker.open);
}

TEST(GestureMatcher, TheGamesTemplatesRecogniseTheirOwnShapes)
{
	const auto file = GameTemplates();
	if (!file.has_value())
	{
		GTEST_SKIP() << "No gesture templates in the game folder";
	}
	const auto& templates = file->GetTemplates();
	// Every gesture the game uses can be drawn from its own templates, and the shapes the game acts on aren't taken for
	// one another
	for (uint8_t gesture = 1; gesture <= 23; ++gesture)
	{
		const auto path = TraceGesture(templates, static_cast<GestureType>(gesture), {512.0f, 384.0f}, 300.0f, k_ScreenAspect);
		EXPECT_TRUE(path.has_value()) << "gesture " << static_cast<int>(gesture);
	}
	const auto scribble = TraceGesture(templates, GestureType::Scribble, {512.0f, 384.0f}, 300.0f, k_ScreenAspect);
	ASSERT_TRUE(scribble.has_value());
	const auto keys = Record(*scribble).KeyPoints();
	for (const auto other : {GestureType::Circle, GestureType::SquareSpirial, GestureType::Heart, GestureType::EShape,
	                         GestureType::VerticalScribble, GestureType::Spiral, GestureType::InverseSpiral})
	{
		EXPECT_FALSE(Recognise(templates, other, keys, k_ScreenAspect).has_value());
	}
	// A hand-drawn circle, either way round, is the game's circle
	for (const bool clockwise : {true, false})
	{
		const auto circle = Record(TraceCircle({500.0f, 400.0f}, 150.0f, clockwise));
		EXPECT_TRUE(Recognise(templates, GestureType::Circle, circle.KeyPoints(), k_ScreenAspect).has_value());
		EXPECT_FALSE(Recognise(templates, GestureType::Scribble, circle.KeyPoints(), k_ScreenAspect).has_value());
	}
	// And a hand-drawn scribble is the game's scribble
	const auto drawn = Record(TraceScribble({500.0f, 400.0f}, 300.0f, 5));
	EXPECT_TRUE(Recognise(templates, GestureType::Scribble, drawn.KeyPoints(), k_ScreenAspect).has_value());
}

TEST(GestureRequests, WhileTheHandDirectsADuelItWaitsForTheFightGesturesThenTheScribbleOfTheEmptyHand)
{
	HandContext context;
	context.iconCharging = true;
	// The picker stays without gestures while the hand directs the fight
	context.pickerOpen = true;
	context.creature = HandContext::Creature {
	    .fighting = true,
	    .leashed = true,
	    .tied = true,
	    .knows = {false, true, true},
	    .worn = LeashType::Good,
	    .directsFight = true,
	    .takesFightMoves = true,
	    .fightMiracles = {{.gesture = GestureType::Heart, .magic = MagicType::Fireball},
	                      {.gesture = GestureType::None, .magic = MagicType::LightningBolt},
	                      {.gesture = GestureType::EShape, .magic = MagicType::Heal}},
	};
	const Request cancel {.gesture = GestureType::Scribble, .purpose = Purpose::CancelCharge};
	auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 4u);
	// The star calls the special move first, then each miracle it knows that has a gesture, in their order, then the
	// scribble of the empty hand
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Star, .purpose = Purpose::FightSpecialMove}));
	EXPECT_EQ(requests[1],
	          (Request {.gesture = GestureType::Heart, .purpose = Purpose::FightMiracle, .magic = MagicType::Fireball}));
	EXPECT_EQ(requests[2],
	          (Request {.gesture = GestureType::EShape, .purpose = Purpose::FightMiracle, .magic = MagicType::Heal}));
	EXPECT_EQ(requests[3], cancel);
	// Its queue full, it takes no more moves: only the scribble is waited for
	context.creature->takesFightMoves = false;
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 1u);
	EXPECT_EQ(requests[0], cancel);
}

TEST(GestureRequests, ASeedInTheHandOfAFightingPlayerWaitsForItsOwnGestures)
{
	HandContext context;
	context.seed = HandContext::Seed {.type = SpellSeedType::Storm,
	                                  .sizingGesture = GestureType::Circle,
	                                  .powerUpGestures = {GestureType::InverseSpiral, GestureType::None, GestureType::None}};
	context.actionHeld = true;
	context.creature = HandContext::Creature {.fighting = true, .knows = {false, true, false}, .takesFightMoves = true};
	// The hand holds a seed, so it does not direct the fight: the circle, the scribble and the power-up are waited for
	auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 3u);
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Circle, .purpose = Purpose::SizeCircle}));
	EXPECT_EQ(requests[1].purpose, Purpose::DropSeed);
	EXPECT_EQ(requests[2].purpose, Purpose::PowerUp);
	// The circle comes before the fight's gestures
	context.creature->directsFight = true;
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 2u);
	EXPECT_EQ(requests[0].purpose, Purpose::SizeCircle);
	EXPECT_EQ(requests[1].purpose, Purpose::FightSpecialMove);
}

TEST(GestureRequests, ThePowerUpsAndTheCancelCarryTheSeedForTheirHints)
{
	HandContext context;
	context.seed = HandContext::Seed {.type = SpellSeedType::Storm,
	                                  .powerUpGestures = {GestureType::InverseSpiral, GestureType::Spiral, GestureType::None}};
	auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 3u);
	EXPECT_EQ(requests[0],
	          (Request {.gesture = GestureType::Scribble, .purpose = Purpose::DropSeed, .seed = SpellSeedType::Storm}));
	EXPECT_EQ(requests[1].seed, SpellSeedType::Storm);
	EXPECT_EQ(requests[2].seed, SpellSeedType::Storm);
	// Once a level is asked for, the scribble calls it off
	context.seed->askedPowerUp = GestureType::Spiral;
	requests = Requests(context);
	ASSERT_EQ(requests.size(), 2u);
	EXPECT_TRUE(requests[0].callsOff);
}

TEST(GestureRequests, TheSpiralsSayWhoseMiraclesTheyOpen)
{
	HandContext context;
	context.handReady = true;
	context.ownSelectionOffered = true;
	context.creatureSelectionOffered = true;
	const auto requests = Requests(context);
	ASSERT_EQ(requests.size(), 2u);
	EXPECT_EQ(requests[0], (Request {.gesture = GestureType::Spiral, .purpose = Purpose::OpenSelection}));
	EXPECT_EQ(requests[1],
	          (Request {.gesture = GestureType::InverseSpiral, .purpose = Purpose::OpenSelection, .forCreature = true}));
}

// The help counts each step of the miracle selection and the R: a choice counts as a step of the chain first. A gesture
// that does nothing counts nothing.
TEST(GestureRequests, TheHelpCountsTheStepsOfTheMiracleSelection)
{
	namespace profile = help::profile;
	using Events = std::vector<uint32_t>;
	EXPECT_EQ(HelpEventsOf(SelectionStep::Opened), Events {profile::k_GestureOpenSelection});
	EXPECT_EQ(HelpEventsOf(SelectionStep::Advanced), Events {profile::k_GestureSelectionStep});
	EXPECT_EQ(HelpEventsOf(SelectionStep::Chosen),
	          (Events {profile::k_GestureSelectionStep, profile::k_GestureSelectionChosen}));
	EXPECT_EQ(HelpEventsOf(SelectionStep::Closed), Events {profile::k_GestureCloseSelection});
	EXPECT_EQ(HelpEventsOf(SelectionStep::Repeated), Events {profile::k_GestureRepeatMiracle});
	EXPECT_TRUE(HelpEventsOf(SelectionStep::Nothing).empty());
	// The game's numbers for these events
	EXPECT_EQ(profile::k_GestureRepeatMiracle, 14u);
	EXPECT_EQ(profile::k_GestureOpenSelection, 15u);
	EXPECT_EQ(profile::k_GestureSelectionStep, 16u);
	EXPECT_EQ(profile::k_GestureSelectionChosen, 17u);
	EXPECT_EQ(profile::k_GestureCloseSelection, 21u);
}

// Each step of the selection also counts as a gesture and as an action of the player, once a turn
TEST(GestureRequests, AStepOfTheSelectionAlsoCountsAsAGesture)
{
	help::profile::HelpProfile profile;
	for (const auto event : HelpEventsOf(SelectionStep::Chosen))
	{
		profile.Trigger(event);
	}
	EXPECT_EQ(profile.Count(help::profile::k_GestureSelectionStep).Total(), 1u);
	EXPECT_EQ(profile.Count(help::profile::k_GestureSelectionChosen).Total(), 1u);
	EXPECT_EQ(profile.Count(24).Total(), 1u);
	EXPECT_EQ(profile.Count(help::profile::k_AnyEvent).Total(), 1u);
}

TEST(GestureRequests, AFightMiracleThatMissesTheOpponentLeavesTheFightGesturesForTheScribble)
{
	HandContext context;
	context.iconCharging = true;
	context.creature = HandContext::Creature {
	    .fighting = true,
	    .directsFight = true,
	    .takesFightMoves = true,
	    .fightMiracles = {{.gesture = GestureType::Heart, .magic = MagicType::Fireball},
	                      {.gesture = GestureType::EShape, .magic = MagicType::Heal}},
	};
	const auto requests = Requests(context);
	ASSERT_GE(requests.size(), 4u);
	ASSERT_EQ(requests[1].purpose, Purpose::FightMiracle);
	// The first miracle missed: the second miracle is not tried, the scribble of the empty hand is next
	const auto next = AfterFightMiss(requests, 2);
	ASSERT_LT(next, requests.size());
	EXPECT_EQ(requests[next].gesture, GestureType::Scribble);
	// After the last request, nothing is left
	EXPECT_EQ(AfterFightMiss(requests, requests.size()), requests.size());
}

TEST(GestureRequests, EachMessageOfTheButtonsDoesAStepOfTheFramePass)
{
	EXPECT_EQ(StepsOfFramePass(0), 1u);
	EXPECT_EQ(StepsOfFramePass(1), 1u);
	EXPECT_EQ(StepsOfFramePass(3), 3u);
}
