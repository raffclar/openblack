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
#include <bit>
#include <numbers>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "3D/MapCoords.h"
#include "Camera/Camera.h"
#include "Camera/CreatureCameraModel.h"
#include "Camera/CreatureFollow.h"
#include "Camera/ScriptCameraModel.h"
#include "Creature/CreatureCave.h"
#include "Creature/CreatureMode.h"

using namespace openblack;

namespace
{
constexpr float k_Pi = std::numbers::pi_v<float>;

creature_follow::View View(float yaw, float pitch, float distance)
{
	return {.yaw = yaw, .pitch = pitch, .distance = distance};
}

camera_limits::Ground LevelGround()
{
	return {
	    .height = [](glm::vec2 /*point*/) { return 0.0f; },
	    .normal = [](glm::vec2 /*point*/) { return glm::vec3(0.0f, 1.0f, 0.0f); },
	};
}
} // namespace

// The follow camera

TEST(CreatureFollow, LooksAtTheMiddleOfTheCreature)
{
	const auto focus = creature_follow::Focus({10.0f, 5.0f, 20.0f}, 15.0f);
	EXPECT_FLOAT_EQ(focus.y, 12.5f);
	EXPECT_FLOAT_EQ(creature_follow::ViewingDistance(15.0f), 120.0f);
}

TEST(CreatureFollow, StartsAtTheViewingDistanceFromAfar)
{
	// The camera south of the creature, far away and looking north at it
	auto view = creature_follow::Start({0.0f, 300.0f, -500.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 15.0f);
	EXPECT_FLOAT_EQ(view.distance, 120.0f);
	// It keeps the way the camera was turned: from the south, heading half a turn round
	EXPECT_NEAR(std::abs(view.yaw), k_Pi, 1e-5f);
	EXPECT_NEAR(view.pitch, std::atan2(300.0f, 500.0f), 1e-5f);
	// But looks down at least as steeply as the follow does
	view = creature_follow::Start({0.0f, 50.0f, -500.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, 15.0f);
	EXPECT_FLOAT_EQ(view.pitch, creature_follow::k_MinPitch);
}

TEST(CreatureFollow, StaysAboutAsCloseWhenAlreadyClose)
{
	const glm::vec3 creature {0.0f, 0.0f, 0.0f};
	// 50 away, between twice the height (30) and the viewing distance (120)
	auto view = creature_follow::Start({0.0f, 30.0f, -40.0f}, creature, creature, 15.0f);
	EXPECT_NEAR(view.distance, 50.0f, 1e-4f);
	// Too close, no nearer than twice its height
	view = creature_follow::Start({0.0f, 5.0f, -5.0f}, creature, creature, 15.0f);
	EXPECT_FLOAT_EQ(view.distance, 30.0f);
}

TEST(CreatureFollow, AClickOnTheIncomingMessageAlwaysStartsAtTheViewingDistance)
{
	const glm::vec3 creature {0.0f, 0.0f, 0.0f};
	const auto view =
	    creature_follow::Start({0.0f, 30.0f, -40.0f}, creature, creature, 15.0f, creature_follow::StartDistance::Viewing);
	EXPECT_FLOAT_EQ(view.distance, 120.0f);
}

TEST(CreatureFollow, KeepsWithinItsBounds)
{
	auto view = creature_follow::Clamped(View(0.0f, -1.0f, 0.5f));
	EXPECT_FLOAT_EQ(view.distance, creature_follow::k_MinDistance);
	EXPECT_FLOAT_EQ(view.pitch, creature_follow::k_MinPitch);
	view = creature_follow::Clamped(View(0.0f, 1.0f, 5000.0f));
	EXPECT_FLOAT_EQ(view.distance, creature_follow::k_MaxDistance);
	EXPECT_FLOAT_EQ(view.pitch, 1.0f);
}

TEST(CreatureFollow, EasesInTwoSecondsAtFirstAndOneLater)
{
	EXPECT_FLOAT_EQ(creature_follow::EaseSeconds(0.0f), 2.0f);
	EXPECT_FLOAT_EQ(creature_follow::EaseSeconds(1.0f), 1.5f);
	EXPECT_FLOAT_EQ(creature_follow::EaseSeconds(2.0f), 1.0f);
	EXPECT_FLOAT_EQ(creature_follow::EaseSeconds(30.0f), 1.0f);
}

TEST(CreatureFollow, OriginIsWhereHeadingAndPitchSay)
{
	const glm::vec3 focus {100.0f, 10.0f, 200.0f};
	const auto view = View(0.7f, 0.4f, 80.0f);
	const auto origin = creature_follow::Origin(focus, view);
	EXPECT_NEAR(glm::distance(origin, focus), 80.0f, 1e-3f);
	const auto turned = creature_follow::HeadingPitchOf(origin, focus);
	EXPECT_NEAR(turned.heading, 0.7f, 1e-5f);
	EXPECT_NEAR(turned.pitch, 0.4f, 1e-5f);
	// Straight overhead has no heading, and the game's pitch a little short of a right angle
	const auto overhead = creature_follow::HeadingPitchOf(focus + glm::vec3(0.0f, 10.0f, 0.0f), focus);
	EXPECT_FLOAT_EQ(overhead.heading, 0.0f);
	EXPECT_FLOAT_EQ(overhead.pitch, 1.5393804f);
}

TEST(CreatureFollow, ShiftAndCursorKeysTurnAndTilt)
{
	auto view = View(0.0f, 0.5f, 100.0f);
	// A second of the left key on a 1000 pixel wide screen: 400 pixels, which turns it 0.4 of half a turn
	auto keys = creature_follow::KeysFor(-1, 0, 1.0f);
	keys.shift = true;
	ASSERT_EQ(creature_follow::Apply(view, keys, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_NEAR(view.yaw, 0.4f * k_Pi, 1e-5f);
	EXPECT_FLOAT_EQ(view.distance, 100.0f);
	// Up tilts it higher, a five-hundredth of a radian a pixel
	keys = creature_follow::KeysFor(0, -1, 0.25f);
	keys.shift = true;
	ASSERT_EQ(creature_follow::Apply(view, keys, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_NEAR(view.pitch, 0.7f, 1e-5f);
	// But no higher than the most
	keys = creature_follow::KeysFor(0, -1, 10.0f);
	keys.shift = true;
	ASSERT_EQ(creature_follow::Apply(view, keys, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_FLOAT_EQ(view.pitch, creature_follow::k_MaxKeyPitch);
}

TEST(CreatureFollow, CtrlAndCursorKeysTurnAndZoom)
{
	auto view = View(0.0f, 0.5f, 100.0f);
	// Up for a quarter second: 100 pixels, which brings it in to 0.8 of the way
	auto keys = creature_follow::KeysFor(0, -1, 0.25f);
	keys.ctrl = true;
	ASSERT_EQ(creature_follow::Apply(view, keys, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_NEAR(view.distance, 80.0f, 1e-3f);
	EXPECT_FLOAT_EQ(view.pitch, 0.5f);
	// Ctrl wins when both are held
	keys = creature_follow::KeysFor(0, 1, 0.25f);
	keys.ctrl = true;
	keys.shift = true;
	ASSERT_EQ(creature_follow::Apply(view, keys, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_NEAR(view.distance, 96.0f, 1e-3f);
	EXPECT_FLOAT_EQ(view.pitch, 0.5f);
}

TEST(CreatureFollow, CursorKeysAloneGiveTheCameraBack)
{
	auto view = View(0.0f, 0.5f, 100.0f);
	EXPECT_EQ(creature_follow::Apply(view, creature_follow::KeysFor(1, 0, 0.1f), 1000.0f), creature_follow::KeyOutcome::Leave);
	// Nothing held changes nothing
	view = View(0.0f, 0.5f, 100.0f);
	EXPECT_EQ(creature_follow::Apply(view, {}, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_FLOAT_EQ(view.distance, 100.0f);
}

TEST(CreatureFollow, TheWheelZoomsTwice)
{
	auto view = View(0.0f, 0.5f, 100.0f);
	// A notch out scales the distance by 1.036, applied before and after the cursor keys as the game does
	ASSERT_EQ(creature_follow::Apply(view, {.wheel = -creature_follow::k_WheelNotch}, 1000.0f),
	          creature_follow::KeyOutcome::Stay);
	EXPECT_NEAR(view.distance, 100.0f * 1.036f * 1.036f, 1e-3f);
	// The keys bring it no further out than a thousand
	view = View(0.0f, 0.5f, 990.0f);
	ASSERT_EQ(creature_follow::Apply(view, {.wheel = -creature_follow::k_WheelNotch}, 1000.0f),
	          creature_follow::KeyOutcome::Stay);
	EXPECT_FLOAT_EQ(view.distance, creature_follow::k_MaxKeyDistance);
}

TEST(CreatureFollow, ClearingDistanceIsDrawnTowardsFiftyToAHundred)
{
	EXPECT_FLOAT_EQ(creature_follow::ClearingDistance(10.0f), 42.0f);
	EXPECT_FLOAT_EQ(creature_follow::ClearingDistance(75.0f), 75.0f);
	EXPECT_FLOAT_EQ(creature_follow::ClearingDistance(200.0f), 190.0f);
}

TEST(CreatureFollow, ClearViewKeepsTheHeadingOnLevelLand)
{
	const glm::vec3 focus {0.0f, 7.5f, 0.0f};
	const auto view = creature_follow::ClearView(View(0.3f, 0.5f, 100.0f), focus, LevelGround());
	EXPECT_NEAR(view.yaw, 0.3f, 1e-5f);
}

TEST(CreatureFollow, ClearViewSwingsAwayFromAHill)
{
	// A hill rises to the north (+z) of the creature, and the camera is behind the creature to the north
	const camera_limits::Ground hill {
	    .height = [](glm::vec2 point) { return std::max(point.y, 0.0f) * 2.0f; },
	    .normal = [](glm::vec2 /*point*/) { return glm::vec3(0.0f, 1.0f, 0.0f); },
	};
	const glm::vec3 focus {0.0f, 7.5f, 0.0f};
	const auto heading = creature_follow::ClearView(View(0.0f, 0.5f, 100.0f), focus, hill).yaw;
	// The camera looks for the land that falls away: round to the south, away from the hill
	EXPECT_GT(std::abs(heading), k_Pi / 2.0f - 1e-4f);
	const auto origin = creature_follow::Origin(focus, View(heading, 0.4f, 100.0f));
	EXPECT_LE(origin.z, 1e-3f);
}

TEST(CreatureFollow, ClearViewDoesNotSeeTheLandNearTheCreature)
{
	// The camera measures the land from three eighths to seven eighths of the distance out. A bank that stops 30 out to
	// the north is nearer than that, so the camera keeps its heading.
	const camera_limits::Ground bank {
	    .height = [](glm::vec2 point) { return point.y > 0.0f && point.y < 30.0f ? 20.0f : 0.0f; },
	    .normal = [](glm::vec2 /*point*/) { return glm::vec3(0.0f, 1.0f, 0.0f); },
	};
	const auto view = creature_follow::ClearView(View(0.0f, 0.5f, 100.0f), {0.0f, 7.5f, 0.0f}, bank);
	EXPECT_NEAR(view.yaw, 0.0f, 1e-5f);
}

TEST(CreatureFollow, ClearViewTiltsTowardsAFifthOfItsPitchAndATenthOfTheSlope)
{
	// The normal of level land is straight up, and the game takes that as a little less than a right angle
	const auto view = creature_follow::ClearView(View(0.2f, 0.5f, 60.0f), {0.0f, 7.5f, 0.0f}, LevelGround());
	EXPECT_NEAR(view.pitch, (0.1f * 1.5393804f) + (0.2f * 0.5f) + 0.37699114f, 1e-5f);
	EXPECT_FLOAT_EQ(view.distance, 60.0f);
	EXPECT_NEAR(view.yaw, 0.2f, 1e-5f);
	// The pitch stays at 22.5 degrees or more. The search takes the old pitch from the eye, here far below the focus.
	const glm::vec3 below {10.0f, -50.0f, 0.0f};
	EXPECT_NEAR(creature_follow::ClearView(View(0.2f, 0.5f, 60.0f), below, {}, LevelGround()).pitch, k_Pi / 8.0f, 1e-6f);
}

TEST(CreatureFollow, TheFollowMeasuresAnglesWithTheGameMaths)
{
	// The angles and the eye come from the same maths as the script camera, to the bit
	const glm::vec3 focus {100.0f, 10.0f, 200.0f};
	const glm::vec3 eye {131.5f, 47.25f, 161.75f};
	const auto turned = creature_follow::HeadingPitchOf(eye, focus);
	const auto look = script_camera::HeadingAndPitchFromPoints(eye, focus);
	EXPECT_EQ(std::bit_cast<uint32_t>(turned.heading), std::bit_cast<uint32_t>(look.heading));
	EXPECT_EQ(std::bit_cast<uint32_t>(turned.pitch), std::bit_cast<uint32_t>(look.pitch));
	const auto view = View(2.3f, 0.6f, 75.0f);
	EXPECT_EQ(creature_follow::Origin(focus, view), script_camera::PointFromDistanceHeadingAndPitch(focus, 75.0f, 2.3f, 0.6f));
}

TEST(CreatureFollow, TheStartTakesTheAnglesFromWhereTheCameraGlidesTo)
{
	// The camera glides from the south of the creature to the north of it. The follow takes its heading and pitch from
	// the end of the glide, and its distance from the eye now.
	const glm::vec3 creature {0.0f, 0.0f, 0.0f};
	const creature_follow::StartPoints camera {
	    .origin = {0.0f, 20.0f, -30.0f},
	    .targetOrigin = {0.0f, 50.0f, 60.0f},
	    .targetFocus = {0.0f, 0.0f, 0.0f},
	};
	const auto view = creature_follow::Start(camera, creature, 15.0f);
	const auto turned = creature_follow::HeadingPitchOf(camera.targetOrigin, camera.targetFocus);
	EXPECT_EQ(view.yaw, turned.heading);
	EXPECT_EQ(view.pitch, turned.pitch);
	EXPECT_NEAR(view.distance, glm::distance(camera.origin, creature), 1e-4f);
}

TEST(CreatureFollow, TheCursorKeysMoveWholePixels)
{
	// A frame of a sixtieth of a second gives 6.67 pixels, and the camera keeps the 6 whole pixels each way
	EXPECT_FLOAT_EQ(creature_follow::KeysFor(1, -1, 1.0f / 60.0f).across, 6.0f);
	EXPECT_FLOAT_EQ(creature_follow::KeysFor(1, -1, 1.0f / 60.0f).along, -6.0f);
	// A very short frame gives no whole pixel, so the keys do not move the camera
	EXPECT_FALSE(creature_follow::KeysFor(1, 1, 0.002f).Moving());
}

TEST(CreatureFollow, TheKeysTurnTheHeadingPastAHalfTurn)
{
	// The heading keeps the turns of the keys and does not wrap round
	auto view = View(3.0f, 0.5f, 100.0f);
	auto keys = creature_follow::KeysFor(-1, 0, 1.0f);
	keys.shift = true;
	ASSERT_EQ(creature_follow::Apply(view, keys, 1000.0f), creature_follow::KeyOutcome::Stay);
	EXPECT_FLOAT_EQ(view.yaw, 3.0f + (400.0f * k_Pi / 1000.0f));
}

TEST(CreatureFollow, TheClearViewSwingTurnsTheEyeOneFrameLater)
{
	using namespace std::chrono_literals;
	// A hill rises to the north (+z) of the creature, and the camera is behind the creature to the north
	const camera_limits::Ground hill {
	    .height = [](glm::vec2 point) { return std::max(point.y, 0.0f) * 2.0f; },
	    .normal = [](glm::vec2 /*point*/) { return glm::vec3(0.0f, 1.0f, 0.0f); },
	};
	const Camera camera;
	CreatureCameraModel model({0.0f, 40.0f, 80.0f}, {0.0f, 0.0f, 0.0f}, glm::vec3(0.0f), 10.0f);
	const auto before = model.GetView();
	model.ClearView(hill);
	// The swing waits for the update
	EXPECT_EQ(model.GetView().yaw, before.yaw);
	const auto swing = model.Update(16'000us, camera);
	ASSERT_TRUE(swing.has_value());
	const auto after = model.GetView();
	EXPECT_GT(std::abs(after.yaw - before.yaw), 1.0f);
	// In the frame of the swing, the eye has the old heading and the new pitch
	EXPECT_EQ(swing->origin,
	          script_camera::PointFromDistanceHeadingAndPitch(swing->focus, after.distance, before.yaw, after.pitch));
	// From the next frame, the eye has the new heading
	const auto next = model.Update(16'000us, camera);
	ASSERT_TRUE(next.has_value());
	EXPECT_EQ(next->origin, creature_follow::Origin(next->focus, after));
}

// The mode's rules

TEST(CreatureMode, CreatureKeyLocksOntoYourCreatureAndLetsGo)
{
	using creature_mode::KeyAction;
	const auto yours = static_cast<entt::entity>(4);
	const auto theirs = static_cast<entt::entity>(9);
	EXPECT_EQ(creature_mode::OnCreatureKey(std::nullopt, std::nullopt), KeyAction::None);
	EXPECT_EQ(creature_mode::OnCreatureKey(std::nullopt, yours), KeyAction::Enter);
	EXPECT_EQ(creature_mode::OnCreatureKey(yours, yours), KeyAction::Leave);
	// On another god's creature, C moves over to yours
	EXPECT_EQ(creature_mode::OnCreatureKey(theirs, yours), KeyAction::Enter);
	// Without a creature of your own, C does nothing even while on theirs
	EXPECT_EQ(creature_mode::OnCreatureKey(theirs, std::nullopt), KeyAction::None);
}

TEST(CreatureMode, TheSecondPressOfADoubleClickLocksOntoTheCreatureUnderTheHand)
{
	const auto creature = static_cast<entt::entity>(3);
	EXPECT_EQ(creature_mode::DoubleClickedCreature({.doublePress = true, .creature = creature}), creature);
	// A plain press, or a double click on the land, locks onto nothing
	EXPECT_FALSE(creature_mode::DoubleClickedCreature({.doublePress = false, .creature = creature}).has_value());
	EXPECT_FALSE(creature_mode::DoubleClickedCreature({.doublePress = true}).has_value());
}

TEST(CreatureMode, PassesOutWhenAStatusReachesAHundredPercent)
{
	using creature_physiology::Faint;
	EXPECT_FALSE(creature_mode::PassOutFrom({.damage = 0.99f, .hunger = 0.995f, .tiredness = 0.999f}).has_value());
	EXPECT_EQ(creature_mode::PassOutFrom({.damage = 1.0f}), Faint::OutOfLife);
	EXPECT_EQ(creature_mode::PassOutFrom({.hunger = 1.0f}), Faint::Starving);
	EXPECT_EQ(creature_mode::PassOutFrom({.tiredness = 1.0f}), Faint::Exhausted);
}

TEST(CreatureMode, PassingOutAgreesWithTheBodysFainting)
{
	// At every step of life, energy and exhaustion, the panel at 100% and the body's own fainting agree
	for (int life = 0; life <= 4; ++life)
	{
		for (int energy = -1; energy <= 4; ++energy)
		{
			for (int exhaustion = 0; exhaustion <= 4; ++exhaustion)
			{
				creature_physiology::Needs needs;
				needs.life = static_cast<float>(life) * 0.25f;
				needs.energy = static_cast<float>(energy) * 0.25f;
				needs.exhaustion = static_cast<float>(exhaustion) * 0.25f;
				const auto panel = creature_panel::FromNeeds(needs, std::nullopt);
				EXPECT_EQ(creature_mode::PassOutFrom(panel), creature_physiology::ShouldFaint(needs, 13, true))
				    << "life " << needs.life << " energy " << needs.energy << " exhaustion " << needs.exhaustion;
			}
		}
	}
}

TEST(CreatureMode, PenIsTheTempleThenTheHomeThenTheFallback)
{
	const glm::vec3 home {1.0f, 0.0f, 1.0f};
	const glm::vec3 temple {2.0f, 0.0f, 2.0f};
	const glm::vec3 none {3.0f, 0.0f, 3.0f};
	EXPECT_EQ(creature_mode::PenOf(home, temple, none), temple);
	EXPECT_EQ(creature_mode::PenOf(std::nullopt, temple, none), temple);
	EXPECT_EQ(creature_mode::PenOf(home, std::nullopt, none), home);
	EXPECT_EQ(creature_mode::PenOf(std::nullopt, std::nullopt, none), none);
}

namespace
{
/// Marked places of a fake temple mesh, each at its own point, the pen's place among them
std::vector<glm::mat4> FakeMarkedPlaces(size_t count, glm::vec3 pen)
{
	std::vector<glm::mat4> places(count, glm::mat4(1.0f));
	for (size_t i = 0; i < count; ++i)
	{
		places[i][3] = glm::vec4(static_cast<float>(i), 0.0f, -static_cast<float>(i), 1.0f);
	}
	if (count > creature_mode::k_TemplePenPlace)
	{
		places[creature_mode::k_TemplePenPlace][3] = glm::vec4(pen, 1.0f);
	}
	return places;
}
} // namespace

TEST(CreatureMode, TemplePenIsTheMeshsSixteenthMarkedPlace)
{
	const auto places = FakeMarkedPlaces(20, {10.0f, 2.0f, 5.0f});
	const auto pen = creature_mode::TemplePen({100.0f, 0.0f, 200.0f}, 0.0f, 1.0f, places);
	ASSERT_TRUE(pen.has_value());
	EXPECT_FLOAT_EQ(pen->x, 110.0f);
	EXPECT_FLOAT_EQ(pen->y, 2.0f);
	EXPECT_FLOAT_EQ(pen->z, 205.0f);
}

TEST(CreatureMode, TemplePenTurnsAndScalesWithTheTemple)
{
	const auto places = FakeMarkedPlaces(16, {10.0f, 0.0f, 0.0f});
	// A quarter turn back about the vertical: the mesh's +x goes to the world's -z
	const auto pen = creature_mode::TemplePen({100.0f, 0.0f, 200.0f}, -std::numbers::pi_v<float> / 2.0f, 2.0f, places);
	ASSERT_TRUE(pen.has_value());
	EXPECT_NEAR(pen->x, 100.0f, 1e-3f);
	EXPECT_NEAR(pen->z, 180.0f, 1e-3f);
}

TEST(CreatureMode, TemplePenIsTruncatedToAMapPosition)
{
	const auto places = FakeMarkedPlaces(16, {0.0f, 0.0f, 0.0f});
	const auto pen = creature_mode::TemplePenOnMap({1.00001f, 0.0f, -1.00001f}, 0.0f, 1.0f, places);
	ASSERT_TRUE(pen.has_value());
	// Truncated to whole map units, towards zero on both sides
	EXPECT_EQ(pen->x, 6553);
	EXPECT_EQ(pen->z, -6553);
	EXPECT_EQ(pen->altitude, 0.0f);
}

TEST(CreatureMode, TemplePenTakesTheFloatProductBeforeItTruncates)
{
	// The float product rounds up to the next whole unit, which the exact product does not reach. The game keeps the
	// float product.
	const auto places = FakeMarkedPlaces(16, {0.0f, 0.0f, 0.0f});
	const auto metres = std::bit_cast<float>(0x44ECFF24u);
	const double exact = static_cast<double>(metres) * static_cast<double>(map_coords::k_FixedPerMetre);
	ASSERT_LT(exact, std::floor(exact) + 1.0);
	const auto pen = creature_mode::TemplePenOnMap({metres, 0.0f, metres}, 0.0f, 1.0f, places);
	ASSERT_TRUE(pen.has_value());
	EXPECT_EQ(pen->x, map_coords::FtoL(metres * map_coords::k_FixedPerMetre));
	EXPECT_EQ(pen->x, static_cast<int32_t>(std::floor(exact)) + 1);
}

TEST(CreatureMode, TemplePenAddsInTheGamesOrder)
{
	// A pen at the slot 20 save's temple: the turned offset is added before the temple's position
	const auto places = FakeMarkedPlaces(16, {-3.7f, 1.0f, 22.2f});
	const glm::vec3 temple {1890.4f, 50.0f, 2530.1f};
	const float angle = 2.3f;
	const float scale = 1.0f;
	const auto pen = creature_mode::TemplePenOnMap(temple, angle, scale, places);
	ASSERT_TRUE(pen.has_value());
	const auto c = static_cast<float>(std::cos(static_cast<double>(angle)));
	const auto s = static_cast<float>(std::sin(static_cast<double>(angle)));
	const float x = (22.2f * (scale * -s) + -3.7f * (scale * c)) + temple.x;
	const float z = (-3.7f * (scale * s) + 1.0f * (scale * 0.0f)) + 22.2f * (scale * c) + temple.z;
	EXPECT_EQ(pen->x, map_coords::ToFixed(x));
	EXPECT_EQ(pen->z, map_coords::ToFixed(z));
}

TEST(CreatureMode, TemplePenMapPositionIsAFloatProductTruncated)
{
	// The product rounds to a float before the truncation: the exact product is just below 26836758, the float product
	// is 26836758
	const auto places = FakeMarkedPlaces(16, {0.0f, 0.0f, 0.0f});
	const auto x = std::bit_cast<float>(0x457FEF6Du);
	const auto pen = creature_mode::TemplePen({x, 0.0f, 0.0f}, 0.0f, 1.0f, places);
	ASSERT_TRUE(pen.has_value());
	EXPECT_EQ(std::bit_cast<uint32_t>(pen->x), 0x457FEF6Eu);
}

TEST(CreatureMode, NoTemplePenWhenTheMeshMarksTooFewPlaces)
{
	const auto places = FakeMarkedPlaces(15, {});
	EXPECT_FALSE(creature_mode::TemplePen({}, 0.0f, 1.0f, places).has_value());
	EXPECT_FALSE(creature_mode::TemplePenOnMap({}, 0.0f, 1.0f, {}).has_value());
}

TEST(CreatureMode, CreatureHeightGrowsWithSize)
{
	EXPECT_FLOAT_EQ(creature_mode::CreatureHeight(1.0f), 15.0f);
	EXPECT_FLOAT_EQ(creature_mode::CreatureHeight(2.0f), 30.0f);
	EXPECT_GT(creature_mode::CreatureHeight(0.0f), 0.0f);
}

// The cave

TEST(CreatureCave, FactsCutPercentagesShort)
{
	creature_cave::Snapshot snapshot;
	snapshot.name = u"Bob";
	snapshot.needs.age = 42;
	snapshot.needs.life = 0.879f;
	snapshot.needs.energy = 0.0399f;
	snapshot.needs.exhaustion = 0.5f;
	snapshot.needs.dehydration = 0.25f;
	snapshot.needs.poo = 0.999f;
	snapshot.strength = 0.42f;
	snapshot.fatness = 0.35f;
	snapshot.alignment = -3.0f;
	const auto facts = creature_cave::FactsOf(snapshot);
	EXPECT_EQ(facts.name, u"Bob");
	EXPECT_EQ(facts.age, 42);
	EXPECT_EQ(facts.health, 87);
	EXPECT_EQ(facts.energy, 3);
	EXPECT_EQ(facts.exhaustion, 50);
	EXPECT_EQ(facts.dehydration, 25);
	EXPECT_EQ(facts.poo, 99);
	EXPECT_EQ(facts.strength, 42);
	EXPECT_EQ(facts.fatness, 35);
	EXPECT_FLOAT_EQ(facts.alignment, -1.0f);
	// The game never changes the illness of the body, so it stays 0
	EXPECT_EQ(facts.illness, 0.0f);
}

TEST(CreatureCave, FactsNameTheSpellOnTheCreature)
{
	creature_cave::Snapshot snapshot;
	EXPECT_FALSE(creature_cave::FactsOf(snapshot).miracleApplied.has_value());
	snapshot.spellOn = 4;
	EXPECT_EQ(creature_cave::FactsOf(snapshot).miracleApplied, 4);
}

TEST(CreatureCave, FactsTellOfTheMind)
{
	using creature_desires::Desire;
	creature_cave::Snapshot snapshot;
	snapshot.likes = {
	    {.desire = Desire::Play, .level = 4}, {.desire = Desire::Hunger, .level = 1}, {.desire = Desire::Poo, .level = 0}};
	snapshot.attitudeToPlayer = 0.5f;
	// Looked at for three fifths of its life
	snapshot.needs.turns = 500;
	snapshot.turnsLookedAt = 300;
	snapshot.creaturesKnown = {{.name = u"Ape", .howNice = -0.5f, .attention = 0.0f},
	                           {.name = u"Cow", .howNice = 0.9f, .attention = 0.45f}};
	snapshot.templesKnown = 1;
	snapshot.flocksKnown = 3;
	snapshot.forestsKnown = 2;
	const auto facts = creature_cave::FactsOf(snapshot);
	// The personality in the scroll's order, and only the desires it tells of
	ASSERT_EQ(facts.desires.size(), 2u);
	EXPECT_EQ(facts.desires[0].text, "HELP_TEXT_ROOM_PERSONALITY_GREEDY");
	EXPECT_EQ(facts.desires[0].attitude, 1);
	EXPECT_EQ(facts.desires[1].text, "HELP_TEXT_ROOM_PERSONALITY_PLAYFUL");
	EXPECT_EQ(facts.desires[1].attitude, 4);
	EXPECT_FLOAT_EQ(*facts.opinionOfGod, 0.5f);
	EXPECT_EQ(facts.attention, 3);
	// The creatures, temples, flocks and forests it knows
	EXPECT_EQ(facts.known, (std::array<int32_t, 4> {2, 1, 3, 2}));
	// Each creature it knows, and the attention it paid only once it has paid some
	ASSERT_EQ(facts.creatures.size(), 2u);
	EXPECT_EQ(facts.creatures[0].name, u"Ape");
	EXPECT_FLOAT_EQ(facts.creatures[0].opinion, -0.5f);
	EXPECT_FALSE(facts.creatures[0].attention.has_value());
	EXPECT_EQ(facts.creatures[1].attention, 2);
	EXPECT_FALSE(creature_cave::PersonalityText(Desire::Poo).has_value());
}

TEST(CreatureCave, ItSaysWhatItThinksOfItsGodOnlyOnceItsGodHasLookedAtIt)
{
	creature_cave::Snapshot snapshot;
	snapshot.attitudeToPlayer = 0.5f;
	snapshot.needs.turns = 100;
	auto facts = creature_cave::FactsOf(snapshot);
	EXPECT_FALSE(facts.opinionOfGod.has_value());
	EXPECT_EQ(facts.attention, 0);
	snapshot.turnsLookedAt = 1;
	facts = creature_cave::FactsOf(snapshot);
	EXPECT_FLOAT_EQ(*facts.opinionOfGod, 0.5f);
	// Before it has lived a turn, nothing was paid
	snapshot.needs.turns = 0;
	EXPECT_FALSE(creature_cave::FactsOf(snapshot).opinionOfGod.has_value());
}

TEST(CreatureCave, FactsTellOfTheStrongerOfAngerAndCompassion)
{
	using creature_desires::Desire;
	creature_cave::Snapshot snapshot;
	snapshot.likes = {{.desire = Desire::Anger, .level = 2}, {.desire = Desire::Compassion, .level = 3}};
	const auto told = [&snapshot](float anger, float compassion) {
		snapshot.anger = anger;
		snapshot.compassion = compassion;
		std::vector<std::string_view> texts;
		for (const auto& desire : creature_cave::FactsOf(snapshot).desires)
		{
			texts.push_back(desire.text);
		}
		return texts;
	};
	EXPECT_EQ(told(0.6f, 0.2f), std::vector<std::string_view> {"HELP_TEXT_ROOM_PERSONALITY_ANGRY"});
	EXPECT_EQ(told(0.2f, 0.6f), std::vector<std::string_view> {"HELP_TEXT_ROOM_PERSONALITY_COMPASSIONATE"});
	// Felt just as strongly, the scroll tells of neither
	EXPECT_TRUE(told(0.4f, 0.4f).empty());
}

TEST(CreatureCave, FactsTellOfSkillsAndMiracles)
{
	creature_cave::Snapshot snapshot;
	// The scroll tells of the skills after building
	snapshot.skills = {{"build", true}, {"field", true}, {"totem", false}, {"store", true}, {"fish", false}, {"dance", true}};
	// It tells of each miracle the creature knows about that the game has a text for, by that miracle's own text (two
	// miracles may share one), however little it has learnt it, its percentage cut short
	snapshot.miracles = {{.name = "none", .knownAbout = true, .learntText = 902},
	                     {.name = "fireball", .knownAbout = true, .learntText = 903, .learnt = 40.9f},
	                     {.name = "lightning", .knownAbout = false, .learntText = 904},
	                     {.name = "heal", .knownAbout = true, .learnt = 100.0f},
	                     {.name = "food", .knownAbout = true, .learntText = 903, .learnt = 0.0f}};
	const auto facts = creature_cave::FactsOf(snapshot);
	using Action = temple_scrolls::CreatureFacts::Action;
	EXPECT_EQ(facts.actions, (std::vector<Action> {{2, true}, {3, false}, {4, true}, {5, false}, {6, true}}));
	ASSERT_EQ(facts.miracles.size(), 2u);
	EXPECT_EQ(facts.miracles[0].text, 903u);
	EXPECT_EQ(facts.miracles[0].percent, 40);
	EXPECT_EQ(facts.miracles[0].miracle, 1u);
	EXPECT_FLOAT_EQ(facts.miracles[0].learnt, 40.9f);
	EXPECT_EQ(facts.miracles[1].text, 903u);
	EXPECT_EQ(facts.miracles[1].miracle, 4u);
	EXPECT_EQ(facts.miracles[1].percent, 0);
}

TEST(CreatureCave, InCreatureIsleTheActionsScrollTellsOfBuildingAndOfTheTyke)
{
	using Action = temple_scrolls::CreatureFacts::Action;
	creature_cave::Snapshot snapshot;
	snapshot.firstScrollSkill = creature_cave::ScrollRulesOf(edition::Edition::CreatureIsle).firstSkill;
	snapshot.skills = {{"build", true}, {"field", true}, {"totem", false}, {"store", true}, {"fish", false}, {"dance", true}};
	const auto facts = creature_cave::FactsOf(snapshot);
	EXPECT_EQ(facts.actions, (std::vector<Action> {{1, true}, {2, true}, {3, false}, {4, true}, {5, false}, {6, true}}));
	// The facts of the tyke come from its own snapshot: six actions with the same numbers, and its own counts. A skill
	// past the tyke's list is not known.
	creature_cave::Snapshot tyke;
	tyke.firstScrollSkill = snapshot.firstScrollSkill;
	tyke.skills = {{"build", false}, {"field", true}};
	tyke.tallies = {1, 2, 3, 4, 5, 6, 7};
	const auto tykeFacts = creature_cave::FactsOf(tyke);
	EXPECT_EQ(tykeFacts.actions, (std::vector<Action> {{1, false}, {2, true}, {3, false}, {4, false}, {5, false}, {6, false}}));
	EXPECT_EQ(tykeFacts.tallies, tyke.tallies);
	// The base game keeps its rule
	EXPECT_EQ(creature_cave::ScrollRulesOf(edition::Edition::Base).firstSkill, 1u);
	// Only the base game tells what the creature thinks of other creatures. The facts keep the count of them.
	EXPECT_TRUE(creature_cave::ScrollRulesOf(edition::Edition::Base).opinionsOfCreatures);
	EXPECT_TRUE(creature_cave::FactsOf(creature_cave::Snapshot {}).tellsOpinionsOfCreatures);
	snapshot.scrollTellsOpinionsOfCreatures = creature_cave::ScrollRulesOf(edition::Edition::CreatureIsle).opinionsOfCreatures;
	snapshot.creaturesKnown = {{.name = u"Ape", .howNice = -0.5f, .attention = 0.0f}};
	EXPECT_FALSE(creature_cave::FactsOf(snapshot).tellsOpinionsOfCreatures);
	EXPECT_EQ(creature_cave::FactsOf(snapshot).known[0], 1);
}
TEST(CreatureCave, PagesGoRound)
{
	using creature_cave::Page;
	EXPECT_EQ(creature_cave::Next(Page::Attributes), Page::ActionsLearnt);
	EXPECT_EQ(creature_cave::Next(Page::Tattoos), Page::Attributes);
	EXPECT_EQ(creature_cave::Previous(Page::Attributes), Page::Tattoos);
	EXPECT_EQ(creature_cave::ContentOf(Page::Attributes), temple_scrolls::Content::CreatureAttributes);
	EXPECT_EQ(creature_cave::ContentOf(Page::Mind), temple_scrolls::Content::CreatureMind);
	EXPECT_FALSE(creature_cave::ContentOf(Page::Tattoos).has_value());
	EXPECT_EQ(creature_cave::TitleName(Page::Tattoos), "HELP_TEXT_DIALOG_CREATURETATOO");
	for (size_t i = 0; i < creature_cave::k_PageCount; ++i)
	{
		EXPECT_FALSE(creature_cave::TitleName(static_cast<Page>(i)).empty());
	}
}

TEST(CreatureCave, LessonsAreTheStrongestOpinionsEachWay)
{
	const std::vector<creature_cave::Snapshot::Opinion> opinions {
	    {"eat villager", -0.8f}, {"dance", 0.3f}, {"sleep", 0.01f}, {"fish", 0.9f}, {"throw rock", -0.2f}, {"poo", 0.5f},
	};
	const auto lessons = creature_cave::LessonsOf(opinions, 2);
	ASSERT_EQ(lessons.toDo.size(), 2u);
	EXPECT_EQ(lessons.toDo[0].action, "fish");
	EXPECT_EQ(lessons.toDo[1].action, "poo");
	ASSERT_EQ(lessons.notToDo.size(), 2u);
	EXPECT_EQ(lessons.notToDo[0].action, "eat villager");
	EXPECT_EQ(lessons.notToDo[1].action, "throw rock");
}

TEST(CreatureCave, TattoosGoOnAndComeOff)
{
	creature_tattoo::Slots slots {};
	const glm::u8vec3 red {200, 0, 0};
	auto edit = creature_cave::Apply(slots, 2, 7, red);
	ASSERT_TRUE(edit.has_value());
	EXPECT_EQ(edit->slot, 0u);
	EXPECT_EQ(edit->tattoo.site, 2);
	EXPECT_EQ(edit->tattoo.design, 7);
	slots.at(edit->slot) = edit->tattoo;
	// The same symbol on the same place keeps its slot, recoloured
	edit = creature_cave::Apply(slots, 2, 7, glm::u8vec3 {0, 0, 200});
	ASSERT_TRUE(edit.has_value());
	EXPECT_EQ(edit->slot, 0u);
	// Another goes in the first empty slot
	edit = creature_cave::Apply(slots, 5, 3, red);
	ASSERT_TRUE(edit.has_value());
	EXPECT_EQ(edit->slot, 1u);
	// No such place or symbol
	EXPECT_FALSE(creature_cave::Apply(slots, 8, 3, red).has_value());
	EXPECT_FALSE(creature_cave::Apply(slots, 1, 16, red).has_value());
	// Taking it off empties its slot
	const auto removed = creature_cave::Remove(slots, 2);
	ASSERT_TRUE(removed.has_value());
	EXPECT_EQ(removed->slot, 0u);
	EXPECT_TRUE(removed->tattoo.Empty());
	EXPECT_FALSE(creature_cave::Remove(slots, 4).has_value());
}

TEST(CreatureMode, CitadelCreatureHomeIsTheFirstMarkedPlaceOnTheGround)
{
	auto places = FakeMarkedPlaces(16, {0.0f, 0.0f, 0.0f});
	places[0][3] = glm::vec4(10.0f, 5.0f, 0.0f, 1.0f);
	// A quarter turn back about the vertical: the mesh's +x goes to the world's -z
	const auto home =
	    creature_mode::CitadelCreatureHomeOnMap({100.0f, 3.0f, 200.0f}, -std::numbers::pi_v<float> / 2.0f, 2.0f, places);
	EXPECT_NEAR(map_coords::ToMetres(home.x), 100.0f, 1e-3f);
	EXPECT_NEAR(map_coords::ToMetres(home.z), 180.0f, 1e-3f);
	EXPECT_EQ(home.altitude, 0.0f);
}

TEST(CreatureMode, CitadelCreatureHomeWithNoMarkedPlaceIsTheTemplesPlace)
{
	const auto home = creature_mode::CitadelCreatureHomeOnMap({1.00001f, 7.0f, -1.00001f}, 1.0f, 1.0f, {});
	EXPECT_EQ(home.x, 6553);
	EXPECT_EQ(home.z, -6553);
	EXPECT_EQ(home.altitude, 0.0f);
}
