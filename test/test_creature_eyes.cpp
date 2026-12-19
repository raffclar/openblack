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

#include <numbers>

#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureEyes.h"

using namespace openblack;
using namespace openblack::creature_eyes;

namespace
{
constexpr float k_Tolerance = 1e-4f;
constexpr auto k_Pi = std::numbers::pi_v<float>;
constexpr LidAngles k_Lids {.open = 0.45f, .closed = -0.5f, .calm = 0.25f};

/// Always the top of the range, so the wait between blinks is the longest
uint32_t Highest(uint32_t range)
{
	return range - 1;
}
} // namespace

TEST(CreatureEyes, BlinksCloseAndOpenOverTwoHundredMillisecondsEach)
{
	Blink blink;
	blink = AdvanceBlink(blink, 999, Highest);
	EXPECT_EQ(blink.state, Blink::State::Open);
	blink = AdvanceBlink(blink, 1, Highest);
	EXPECT_EQ(blink.state, Blink::State::Closing);
	EXPECT_EQ(blink.timerMs, 200);
	blink = AdvanceBlink(blink, 200, Highest);
	EXPECT_EQ(blink.state, Blink::State::Opening);
	blink = AdvanceBlink(blink, 250, Highest);
	EXPECT_EQ(blink.state, Blink::State::Open);
	// Up to one and a half times the interval until the next
	EXPECT_EQ(blink.timerMs, 4999 + 2500);
}

TEST(CreatureEyes, ABlinkMovesTheLidsInStepsOfTheTurn)
{
	// The blink moves on only with the turns of 100 milliseconds. The lids are half shut after one turn, fully shut after
	// two, half open after three, and open after four.
	constexpr float k_Calm = k_Lids.calm * k_Pi;
	constexpr float k_Shut = k_Lids.closed * k_Pi;
	Blink blink;
	blink = AdvanceBlink(blink, 1000, Highest);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, blink), k_Calm, k_Tolerance);
	blink = AdvanceBlink(blink, 100, Highest);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, blink), (k_Calm + k_Shut) / 2.0f, k_Tolerance);
	blink = AdvanceBlink(blink, 100, Highest);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, blink), k_Shut, k_Tolerance);
	blink = AdvanceBlink(blink, 100, Highest);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, blink), (k_Calm + k_Shut) / 2.0f, k_Tolerance);
	blink = AdvanceBlink(blink, 100, Highest);
	EXPECT_EQ(blink.state, Blink::State::Open);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, blink), k_Calm, k_Tolerance);
}

TEST(CreatureEyes, ThePointIsOnTheTriangleAndItsNormalPointsIn)
{
	const auto point = PointOnTriangle({0, 0, 0}, {2, 0, 0}, {0, 2, 0}, 0.25f, 0.5f);
	EXPECT_NEAR(point.position.x, 0.5f, k_Tolerance);
	EXPECT_NEAR(point.position.y, 1.0f, k_Tolerance);
	// The third edge crossed with the second
	EXPECT_NEAR(point.normal.z, -4.0f, k_Tolerance);
}

TEST(CreatureEyes, SmallCreaturesHaveBiggerEyesForTheirSize)
{
	// At size 1: a tenth, by 1.3 for the head and 1.0 for the eyes
	EXPECT_NEAR(EyeSize(1.0f, 1.0f, 0.0f, Mode::Calm), 0.13f, k_Tolerance);
	EXPECT_NEAR(EyeSize(2.0f, 1.0f, 0.0f, Mode::Calm), 0.2f * 0.8f * 0.9f, k_Tolerance);
	EXPECT_NEAR(EyeSize(1.0f, 1.0f, 1.0f, Mode::Calm), 0.13f * 1.05f, k_Tolerance);
	EXPECT_NEAR(EyeSize(1.0f, 1.0f, 0.0f, Mode::Stoned), 0.13f * 1.1f, k_Tolerance);
}

TEST(CreatureEyes, OpenEyesTurnFaster)
{
	EXPECT_NEAR(LookSeconds(0.0f, Mode::Calm), 0.15f, k_Tolerance);
	EXPECT_NEAR(LookSeconds(1.0f, Mode::Calm), 0.1f, k_Tolerance);
	EXPECT_NEAR(LookSeconds(0.0f, Mode::Stoned), 0.75f, k_Tolerance);
}

TEST(CreatureEyes, EyesNeverLookBackIntoTheHead)
{
	const glm::vec3 inward {0.0f, 0.0f, 1.0f};
	// Looking along the surface is pulled a little inwards
	const auto clamped = ClampLook({1.0f, 0.0f, 0.0f}, inward);
	EXPECT_NEAR(glm::length(clamped), 1.0f, k_Tolerance);
	EXPECT_NEAR(clamped.z, 0.1f / std::sqrt(1.01f), k_Tolerance);
	// Looking well inwards is left alone
	const auto ahead = ClampLook({0.0f, 0.6f, 0.8f}, inward);
	EXPECT_NEAR(ahead.y, 0.6f, k_Tolerance);
	EXPECT_NEAR(ahead.z, 0.8f, k_Tolerance);
}

TEST(CreatureEyes, TheEyeballFacesAwayFromWhereItLooks)
{
	const auto frame = EyeballFrame({1, 2, 3}, {0.0f, 0.0f, 1.0f});
	// Turned half round about z
	EXPECT_NEAR(frame.x.x, -1.0f, k_Tolerance);
	EXPECT_NEAR(frame.y.y, -1.0f, k_Tolerance);
	EXPECT_NEAR(frame.z.z, 1.0f, k_Tolerance);
	const auto matrix = ToMatrix(Sized(frame, 0.5f));
	// The pupil, at -2 along z of the mesh, ends up half that far along -z from the centre
	const auto pupil = matrix * glm::vec4(0.0f, 0.0f, -2.0f, 1.0f);
	EXPECT_NEAR(pupil.z, 2.0f, k_Tolerance);
	EXPECT_NEAR(pupil.x, 1.0f, k_Tolerance);
}

TEST(CreatureEyes, TheLeftAndRightLidsTurnTowardsTheirAnchors)
{
	const glm::vec3 inward {0.0f, 0.0f, 1.0f};
	const auto left = EyelidFrame({0, 0, 0}, inward, {1, 0, 0}, false);
	const auto right = EyelidFrame({0, 0, 0}, inward, {1, 0, 0}, true);
	EXPECT_NEAR(left.z.z, -1.0f, k_Tolerance);
	// Squared up through the lid's y, which leaves its x pointing away from the anchor on the left
	EXPECT_NEAR(left.x.x, -1.0f, k_Tolerance);
	EXPECT_NEAR(right.x.x, 1.0f, k_Tolerance);
	EXPECT_NEAR(glm::dot(left.x, left.y), 0.0f, k_Tolerance);
}

TEST(CreatureEyes, LidAnglesByMode)
{
	const Blink open;
	EXPECT_NEAR(EyelidAngle(Mode::Wide, k_Lids, 0.0f, 0.0f, open), 0.45f * k_Pi, k_Tolerance);
	EXPECT_NEAR(EyelidAngle(Mode::Closed, k_Lids, 0.0f, 0.0f, open), -0.5f * k_Pi, k_Tolerance);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, open), 0.25f * k_Pi, k_Tolerance);
	// A calm lid follows the pupil and opens with the eyes
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.5f, 0.5f, open), (0.25f * k_Pi) - std::asin(0.5f) + 0.15f, k_Tolerance);
}

TEST(CreatureEyes, CalmLidsSwingShutOverABlink)
{
	const auto calm = 0.25f * k_Pi;
	const auto closed = -0.5f * k_Pi;
	const Blink starting {.state = Blink::State::Closing, .timerMs = 200, .intervalMs = 5000};
	const Blink halfShut {.state = Blink::State::Closing, .timerMs = 100, .intervalMs = 5000};
	const Blink shut {.state = Blink::State::Opening, .timerMs = 200, .intervalMs = 5000};
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, starting), calm, k_Tolerance);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, halfShut), (calm + closed) / 2.0f, k_Tolerance);
	EXPECT_NEAR(EyelidAngle(Mode::Calm, k_Lids, 0.0f, 0.0f, shut), closed, k_Tolerance);
	// Wide open eyes don't blink
	EXPECT_NEAR(EyelidAngle(Mode::Wide, k_Lids, 0.0f, 0.0f, halfShut), 0.45f * k_Pi, k_Tolerance);
}

TEST(CreatureEyes, TurningALidKeepsItsAxesSquare)
{
	const auto lid = Turned(EyelidFrame({0, 0, 0}, {0, 0, 1}, {1, 0, 0}, false), 0.7f);
	EXPECT_NEAR(glm::dot(lid.y, lid.z), 0.0f, k_Tolerance);
	EXPECT_NEAR(glm::length(lid.y), 1.0f, k_Tolerance);
	EXPECT_NEAR(LidPitch(lid, Sized(EyeballFrame({0, 0, 0}, lid.y), 0.5f), 0.5f), 1.0f, k_Tolerance);
}

TEST(CreatureEyes, StoppingWhatItDoesTheLidsOpenByHowRestedItIs)
{
	// Fresh, the lids open nearly wide; at half its exhaustion they are as they start; worn out they are fully down
	EXPECT_FLOAT_EQ(RestedOpenness(0.0f), k_RestedOpennessMost);
	EXPECT_FLOAT_EQ(RestedOpenness(0.2f), 0.6f);
	EXPECT_FLOAT_EQ(RestedOpenness(0.5f), 0.0f);
	EXPECT_FLOAT_EQ(RestedOpenness(0.9f), -0.8f);
	EXPECT_FLOAT_EQ(RestedOpenness(1.0f), -1.0f);
	EXPECT_FLOAT_EQ(RestedOpenness(1.5f), k_RestedOpennessLeast);
}

TEST(CreatureEyes, TheLookTimeKeepsThePartOfAMillisecondForTheNextFrame)
{
	const auto first = TakeLookTime(0.0f, 6.5f);
	EXPECT_EQ(first.milliseconds, 6);
	EXPECT_FLOAT_EQ(first.carryMs, 0.5f);
	const auto second = TakeLookTime(first.carryMs, 6.5f);
	EXPECT_EQ(second.milliseconds, 7);
	EXPECT_FLOAT_EQ(second.carryMs, 0.0f);
}

TEST(CreatureEyes, APausedFrameAddsNoLookTimeAndALongFrameIsCut)
{
	EXPECT_EQ(TakeLookTime(0.25f, 0.0f).milliseconds, 0);
	EXPECT_FLOAT_EQ(TakeLookTime(0.25f, 0.0f).carryMs, 0.25f);
	EXPECT_EQ(TakeLookTime(0.25f, -5.0f).milliseconds, 0);
	EXPECT_EQ(TakeLookTime(0.25f, std::nanf("")).milliseconds, 0);
	EXPECT_EQ(TakeLookTime(0.0f, 5000.0f).milliseconds, static_cast<int32_t>(k_MaxLookFrameMs));
	EXPECT_FLOAT_EQ(TakeLookTime(0.0f, 5000.0f).carryMs, 0.0f);
}

namespace
{
/// An eye that looked ahead and then looks at a point to its side, drawn at a frame rate for some seconds
struct TurnedEye
{
	glm::mat4 eyeball;
	int32_t milliseconds;
};

TurnedEye TurnAtFrameRate(float framesPerSecond, float seconds)
{
	const auto point = PointOnTriangle({0, 0, 0}, {2, 0, 0}, {0, 2, 0}, 0.25f, 0.5f);
	Look look {
	    .mode = Mode::Calm,
	    .openness = 0.0f,
	    .blink = {},
	    .lookAt = std::nullopt,
	    .ahead = {0.0f, 0.0f, 1.0f},
	    .darts = {},
	};
	Zoomer3 turn;
	turn.Reset(LookDestination(point, look));
	look.lookAt = glm::vec3(5.0f, 1.0f, -3.0f);
	const auto frameMs = 1000.0f / framesPerSecond;
	const auto frames = static_cast<int32_t>(std::lround(seconds * framesPerSecond));
	TurnedEye turned {.eyeball = glm::mat4(1.0f), .milliseconds = 0};
	float carryMs = 0.0f;
	for (int32_t i = 0; i < frames; ++i)
	{
		const auto time = TakeLookTime(carryMs, frameMs);
		carryMs = time.carryMs;
		turned.milliseconds += time.milliseconds;
		turned.eyeball =
		    PlaceEyeOverTime(point, std::nullopt, 0.1f, false, look, k_Lids, 0.5f, turn, time.milliseconds).eyeball;
	}
	return turned;
}
} // namespace

TEST(CreatureEyes, TheEyesTurnAtTheSameSpeedAtEachFrameRate)
{
	// A sixth and a third of a second are whole numbers of frames at 30, 60 and 144 frames a second
	for (const auto seconds : {1.0f / 6.0f, 1.0f / 3.0f})
	{
		const auto slow = TurnAtFrameRate(30.0f, seconds);
		// The same whole milliseconds in frames of one millisecond each
		const auto reference = TurnAtFrameRate(1000.0f, static_cast<float>(slow.milliseconds) / 1000.0f);
		EXPECT_EQ(reference.milliseconds, slow.milliseconds);
		EXPECT_EQ(reference.eyeball, slow.eyeball);
		for (const auto framesPerSecond : {60.0f, 144.0f})
		{
			const auto turned = TurnAtFrameRate(framesPerSecond, seconds);
			EXPECT_EQ(turned.milliseconds, slow.milliseconds) << framesPerSecond << " frames a second";
			EXPECT_EQ(turned.eyeball, slow.eyeball) << framesPerSecond << " frames a second";
		}
	}
}

TEST(CreatureEyes, TheEyesTakeTheirLookTimeToTurn)
{
	// The calm look of open eyes takes 0.15 s. After a tenth of a second the eye is on its way, and after half a second
	// it is very near to where it looks.
	const auto early = TurnAtFrameRate(60.0f, 0.1f).eyeball;
	const auto late = TurnAtFrameRate(60.0f, 0.5f).eyeball;
	const auto end = TurnAtFrameRate(60.0f, 1.0f).eyeball;
	const auto pupil = [](const glm::mat4& eyeball) { return glm::vec3(eyeball[2]); };
	EXPECT_GT(glm::length(pupil(early) - pupil(end)), 0.01f);
	EXPECT_LT(glm::length(pupil(late) - pupil(end)), glm::length(pupil(early) - pupil(end)));
	EXPECT_LT(glm::length(pupil(late) - pupil(end)), 0.01f);
}

TEST(CreatureEyes, NoLookTimeDoesNotTurnTheEye)
{
	const auto point = PointOnTriangle({0, 0, 0}, {2, 0, 0}, {0, 2, 0}, 0.25f, 0.5f);
	const Look look {.mode = Mode::Calm,
	                 .openness = 0.0f,
	                 .blink = {},
	                 .lookAt = glm::vec3(5.0f, 1.0f, -3.0f),
	                 .ahead = {0, 0, 1},
	                 .darts = {}};
	Zoomer3 turn(glm::vec3(0.0f, 0.0f, 1.0f));
	const auto placed = PlaceEyeOverTime(point, std::nullopt, 0.1f, false, look, k_Lids, 0.5f, turn, 0);
	EXPECT_EQ(turn.GetValue(), glm::vec3(0.0f, 0.0f, 1.0f));
	EXPECT_NEAR(placed.eyeball[2].z, 0.5f, k_Tolerance);
}

namespace
{
/// The dart offsets that a stoned creature's eyes pick at a frame rate for some seconds. The count starts half a step
/// in, so that the end of the time is not at the moment of a pick.
int32_t DartPicksAtFrameRate(float framesPerSecond, float seconds)
{
	const auto frameMs = 1000.0f / framesPerSecond;
	const auto frames = static_cast<int32_t>(std::lround(seconds * framesPerSecond));
	float carryMs = k_DartStepMs * 0.5f;
	int32_t picks = 0;
	for (int32_t i = 0; i < frames; ++i)
	{
		const auto time = TakeDartTime(carryMs, frameMs);
		carryMs = time.carryMs;
		picks += time.picks;
	}
	return picks;
}
} // namespace

TEST(CreatureEyes, StonedEyesPickTheSameDartsInTheSameTimeAtEachFrameRate)
{
	for (const auto seconds : {1.0f / 6.0f, 1.0f, 5.0f})
	{
		const auto expected = static_cast<int32_t>(std::lround(seconds * 60.0f));
		for (const auto framesPerSecond : {30.0f, 60.0f, 144.0f})
		{
			EXPECT_EQ(DartPicksAtFrameRate(framesPerSecond, seconds), expected)
			    << framesPerSecond << " frames a second for " << seconds << " s";
		}
	}
}

TEST(CreatureEyes, APausedFramePicksNoDartAndTheTimeStays)
{
	const auto paused = TakeDartTime(5.0f, 0.0f);
	EXPECT_EQ(paused.picks, 0);
	EXPECT_FLOAT_EQ(paused.carryMs, 5.0f);
	EXPECT_EQ(TakeDartTime(5.0f, std::nanf("")).picks, 0);
	EXPECT_EQ(TakeDartTime(5.0f, -20.0f).picks, 0);
	// A frame of 144 frames a second picks no dart until the time adds up to a step
	EXPECT_EQ(TakeDartTime(0.0f, 1000.0f / 144.0f).picks, 0);
	EXPECT_EQ(TakeDartTime(0.0f, 1000.0f / 30.0f).picks, 2);
}
