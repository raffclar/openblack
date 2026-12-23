/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <optional>

#include <glm/gtc/constants.hpp>
#include <gtest/gtest.h>

#include "Creature/CreatureActionAgendas.h"
#include "Creature/CreaturePlanActions.h"
#include "Creature/CreatureScriptAgendas.h"
#include "Creature/CreatureThrow.h"

using namespace openblack;
using namespace openblack::creature_mind;

namespace
{
uint32_t NoRandom(uint32_t /*range*/)
{
	return 0;
}

Senses Free()
{
	return {.seconds = 0.1f};
}
} // namespace

// "force CreatureCow CREATURE_LOOK_FOREVER CowLookPos": it turns to the thing, holding still two seconds, then watches it
// for a day
TEST(CreatureScriptAgendas, LookingForeverTurnsToTheThingAndWatchesItForADay)
{
	const auto agenda = LookForever(7);
	ASSERT_EQ(agenda.size(), 2);
	EXPECT_EQ(agenda[0].movement.kind, Movement::Kind::TurnToFaceObject);
	EXPECT_EQ(agenda[0].movement.object, 7u);
	EXPECT_FLOAT_EQ(agenda[0].seconds, 2.0f);
	EXPECT_EQ(agenda[1].kind, Step::Kind::Wait);
	EXPECT_FLOAT_EQ(agenda[1].seconds, 86400.0f);
	ASSERT_TRUE(agenda[1].gaze.has_value());
	EXPECT_EQ(agenda[1].gaze->object, 7u);
	EXPECT_FALSE(agenda[1].gaze->bottom);
}

// In Creature Isle, the ape examines its marble: it turns the held thing over once and looks at the thing to act on
TEST(CreatureScriptAgendas, ExaminingTheHeldThingTurnsItOverOnce)
{
	const auto agenda = ExamineHeld(5);
	ASSERT_EQ(agenda.size(), 1);
	EXPECT_EQ(agenda[0].kind, Step::Kind::Object);
	EXPECT_EQ(agenda[0].order.kind, ObjectOrder::Kind::Keep);
	EXPECT_EQ(agenda[0].order.animation, 103u);
	ASSERT_TRUE(agenda[0].gaze.has_value());
	EXPECT_EQ(agenda[0].gaze->object, 5u);
	EXPECT_FALSE(agenda[0].main);
}

// It strokes the held thing, heals the thing to act on, then puts the held thing down
TEST(CreatureScriptAgendas, StrokingTheHeldThingHealsThenPutsItDown)
{
	const auto agenda = StrokeHeld(5);
	ASSERT_EQ(agenda.size(), 3);
	EXPECT_EQ(agenda[0].order.kind, ObjectOrder::Kind::Keep);
	EXPECT_EQ(agenda[0].order.animation, 100u);
	EXPECT_TRUE(agenda[0].main);
	EXPECT_EQ(agenda[1].kind, Step::Kind::Heal);
	EXPECT_EQ(agenda[1].object, 5u);
	EXPECT_EQ(agenda[2].order.kind, ObjectOrder::Kind::Discard);
	EXPECT_EQ(agenda[2].order.animation, 97u);
}

// It throws the held thing at the thing to act on, with no walk first
TEST(CreatureScriptAgendas, HurlingTheHeldThingThrowsItAtTheThing)
{
	const auto agenda = HurlHeld(5, {10.0f, 20.0f});
	ASSERT_EQ(agenda.size(), 1);
	EXPECT_EQ(agenda[0].order.kind, ObjectOrder::Kind::Throw);
	EXPECT_EQ(agenda[0].order.object, 5u);
	EXPECT_EQ(agenda[0].order.point, glm::vec2(10.0f, 20.0f));
	EXPECT_TRUE(agenda[0].order.atObject);
	EXPECT_EQ(agenda[0].face, creature_face::Cue::Anger);
	EXPECT_TRUE(agenda[0].main);
}

// In Creature Isle, a creature bowls the thing that it holds: it lets go of it with the bowl animation, and does not
// walk or turn first
TEST(CreatureScriptAgendas, BowlingLetsGoOfTheHeldThingWithTheBowlAnimation)
{
	const auto agenda = Bowl();
	ASSERT_EQ(agenda.size(), 1);
	EXPECT_EQ(agenda[0].kind, Step::Kind::Object);
	EXPECT_EQ(agenda[0].order.kind, ObjectOrder::Kind::Discard);
	EXPECT_EQ(agenda[0].order.animation, creature_throw::k_Bowl);
	EXPECT_EQ(creature_throw::LetGoOf(agenda[0].order.animation), creature_throw::LetGo::Bowl);
}

// The bowled thing rolls ahead of the creature at 30 units a second, along the ground
TEST(CreatureScriptAgendas, ABowledThingRollsAheadAtAFixedSpeed)
{
	const auto ahead = creature_throw::BowlVelocity(GameHeading(0.0f));
	EXPECT_FLOAT_EQ(ahead.x, 0.0f);
	EXPECT_FLOAT_EQ(ahead.y, 0.0f);
	EXPECT_FLOAT_EQ(ahead.z, -30.0f);
	const auto turned = creature_throw::BowlVelocity(GameHeading(glm::half_pi<float>()));
	EXPECT_NEAR(turned.x, 30.0f, 1e-4f);
	EXPECT_NEAR(turned.z, 0.0f, 1e-4f);
}

// In Creature Isle, a creature that kicks a thing to a place runs first to the side of the thing away from the place. The
// walk up to the thing, the turn and the kick follow, as in each kick.
TEST(CreatureScriptAgendas, KickingToAPlaceStartsAtTheOtherSideOfTheThing)
{
	const auto agenda = KickThingTo(7, {10.0f, 20.0f});
	ASSERT_EQ(agenda.size(), 4);
	EXPECT_EQ(agenda[0].movement.kind, Movement::Kind::ToOtherSideOfObject);
	EXPECT_EQ(agenda[0].movement.object, 7u);
	EXPECT_EQ(agenda[0].movement.point, glm::vec2(10.0f, 20.0f));
	EXPECT_TRUE(agenda[0].movement.run);
	EXPECT_EQ(SubStateOf(agenda[0]), openblack::creature_sub_states::SubState::GoToOtherSideOfObject);
	EXPECT_EQ(agenda[1].movement.kind, Movement::Kind::GoNearObject);
	EXPECT_EQ(agenda[2].movement.kind, Movement::Kind::TurnToFaceObject);
	EXPECT_EQ(agenda[3].order.kind, ObjectOrder::Kind::Kick);
	EXPECT_EQ(agenda[3].order.object, 7u);
}

// In Creature Isle, the kick to a place of the game's table goes away from the place that a script last gave the creature
TEST(CreatureScriptAgendas, TheKickToAPlaceUsesThePlaceThatTheScriptGave)
{
	const auto* executor = creature_plan_actions::For("KickAtPos");
	ASSERT_NE(executor, nullptr);
	creature_plan_actions::Situation situation;
	situation.actionPlace = {2702.68f, 2663.2f};
	const auto agenda = creature_plan_actions::Agenda(*executor, 7, {0.0f, 0.0f}, situation, [](uint32_t) { return 0u; });
	ASSERT_TRUE(agenda.has_value());
	ASSERT_FALSE(agenda->empty());
	EXPECT_EQ((*agenda)[0].movement.kind, Movement::Kind::ToOtherSideOfObject);
	EXPECT_EQ((*agenda)[0].movement.point, glm::vec2(2702.68f, 2663.2f));
	EXPECT_EQ((*agenda)[0].movement.object, 7u);
}

// Looking without going up to it, it watches the thing's foot for 1.1 seconds and a draw of up to 1.2 more, cut to
// whole turns of a tenth of a second
TEST(CreatureScriptAgendas, LookingWithoutApproachingWatchesTheFootAWhile)
{
	const auto shortest = LookButDontApproach(3, 0.0f);
	const auto longest = LookButDontApproach(3, 1.19f);
	ASSERT_EQ(shortest.size(), 2);
	EXPECT_EQ(shortest[0].movement.kind, Movement::Kind::TurnToFaceObject);
	// 1.1 x 10 is 11 turns; 2.29 x 10 is 22.9, cut to 22 turns
	EXPECT_EQ(shortest[1].seconds, 11.0f / 10.0f);
	EXPECT_EQ(longest[1].seconds, 22.0f / 10.0f);
	EXPECT_EQ(LookButDontApproachSeconds(0.35f), 14.0f / 10.0f);
	ASSERT_TRUE(shortest[1].gaze.has_value());
	EXPECT_TRUE(shortest[1].gaze->bottom);
}

// The glade's creatures have no player: looking at the camera is over at once; a player's creature watches it five
// seconds
TEST(CreatureScriptAgendas, OnlyACreatureWithAPlayerLooksAtTheCamera)
{
	const auto none = LookAtCamera(false);
	ASSERT_EQ(none.size(), 1);
	EXPECT_FLOAT_EQ(none[0].seconds, 0.0f);
	EXPECT_FALSE(none[0].gaze.has_value());
	const auto owned = LookAtCamera(true);
	ASSERT_EQ(owned.size(), 1);
	EXPECT_FLOAT_EQ(owned[0].seconds, 5.0f);
	ASSERT_TRUE(owned[0].gaze.has_value());
	EXPECT_TRUE(owned[0].gaze->camera);
	EXPECT_EQ(owned[0].face, creature_face::Cue::Curiosity);
	EXPECT_EQ(owned[0].kind, Step::Kind::WatchCamera);
}

// A gesture action: with a player it turns to face the camera and looks at it, then draws the circle. The drawing is
// the main step, with no face and no look.
TEST(CreatureScriptAgendas, AGestureActionTurnsToTheCameraAndDrawsTheCircle)
{
	// The turn is the turn to the camera of its player, which reads the camera on each turn. Without a player it does not
	// turn.
	const auto agenda = DrawGestureForPlayer();
	ASSERT_EQ(agenda.size(), 2);
	EXPECT_EQ(agenda[0].kind, Step::Kind::Move);
	EXPECT_EQ(agenda[0].movement.kind, Movement::Kind::TurnToFaceCamera);
	ASSERT_TRUE(agenda[0].gaze.has_value());
	EXPECT_TRUE(agenda[0].gaze->camera);
	EXPECT_EQ(agenda[0].face, creature_face::Cue::None);
	EXPECT_FALSE(agenda[0].main);
	EXPECT_EQ(agenda[1].kind, Step::Kind::Gesture);
	EXPECT_EQ(agenda[1].animation, 4);
	EXPECT_TRUE(agenda[1].main);
	EXPECT_FALSE(agenda[1].gaze.has_value());
	EXPECT_EQ(agenda[1].face, creature_face::Cue::None);
}

namespace
{
Senses Watching(float distance, float turn)
{
	return {.seconds = 0.1f,
	        .camera =
	            Senses::CameraView {.distance = distance, .groundDistance = distance, .point = {5.0f, 6.0f}, .turn = turn}};
}
} // namespace

// "force MyCreature CREATURE_LOOK_AT_CAMERA MyCreature": it watches the camera until whole seconds of turns pass five,
// the turn it starts on counting as the first: sixty turns at ten a second
TEST(CreatureScriptAgendas, WatchingTheCameraLastsSixtyTurns)
{
	IdleMind mind;
	Plan(mind, Activity::Told, LookAtCamera(true));
	int turns = 0;
	while (mind.step < mind.agenda.size() && turns < 100)
	{
		static_cast<void>(Think(mind, Watching(20.0f, 0.0f), NoRandom));
		++turns;
	}
	EXPECT_EQ(turns, 60);
}

// More than a quarter turn away from the camera it turns to face it, every turn it is still that far round
TEST(CreatureScriptAgendas, WatchingTheCameraTurnsToItPastAQuarterTurn)
{
	IdleMind mind;
	Plan(mind, Activity::Told, LookAtCamera(true));
	EXPECT_FALSE(Think(mind, Watching(20.0f, 1.5f), NoRandom).move.has_value());
	const auto behind = Think(mind, Watching(20.0f, -2.0f), NoRandom);
	ASSERT_TRUE(behind.move.has_value());
	EXPECT_EQ(behind.move->kind, Movement::Kind::TurnToFace);
	EXPECT_EQ(behind.move->point, glm::vec2(5.0f, 6.0f));
	EXPECT_TRUE(Think(mind, Watching(20.0f, 3.0f), NoRandom).move.has_value());
}

// The camera more than 100 away or right overhead ends the look, as does the camera going away (no player)
TEST(CreatureScriptAgendas, WatchingTheCameraEndsWhenItIsOutOfReach)
{
	for (const auto& senses : {Watching(100.5f, 0.0f), Watching(0.05f, 0.0f), Senses {.seconds = 0.1f}})
	{
		IdleMind mind;
		Plan(mind, Activity::Told, LookAtCamera(true));
		static_cast<void>(Think(mind, senses, NoRandom));
		EXPECT_EQ(mind.step, 1u);
	}
	IdleMind mind;
	Plan(mind, Activity::Told, LookAtCamera(true));
	static_cast<void>(Think(mind, Watching(100.0f, 0.0f), NoRandom));
	EXPECT_EQ(mind.step, 0u);
}

// The player's hand still for more turns than five seconds give ends the look, also on its first turn: 50 turns at ten
// a second are not enough
TEST(CreatureScriptAgendas, WatchingTheCameraEndsWhenTheHandStaysStill)
{
	auto still = Watching(20.0f, 0.0f);
	still.camera->handStillTurns = 51;
	IdleMind mind;
	Plan(mind, Activity::Told, LookAtCamera(true));
	static_cast<void>(Think(mind, still, NoRandom));
	EXPECT_EQ(mind.step, 1u);

	still.camera->handStillTurns = 50;
	IdleMind longer;
	Plan(longer, Activity::Told, LookAtCamera(true));
	static_cast<void>(Think(longer, still, NoRandom));
	EXPECT_EQ(longer.step, 0u);
}

// The cut scene's look watches for its turns whatever the hand does
TEST(CreatureScriptAgendas, TheCutSceneWatchIgnoresAStillHand)
{
	auto still = Watching(20.0f, 0.0f);
	still.camera->handStillTurns = 1000;
	IdleMind mind;
	Plan(mind, Activity::Told, {Step {.kind = Step::Kind::WatchCamera, .seconds = 5.0f, .turns = 21}});
	static_cast<void>(Think(mind, still, NoRandom));
	EXPECT_EQ(mind.step, 0u);
}

// Pointing at a thing lasts five seconds and follows it; at the camera, a second at the camera's height, turning first
// only with a player
TEST(CreatureScriptAgendas, PointingAtAThingOrTheCamera)
{
	const auto thing = PointAtThing(9);
	ASSERT_EQ(thing.size(), 1);
	EXPECT_EQ(thing[0].order.kind, ObjectOrder::Kind::PointAt);
	EXPECT_EQ(thing[0].order.object, 9u);
	EXPECT_EQ(thing[0].order.seconds, 5.0f);
	EXPECT_EQ(thing[0].face, creature_face::Cue::Amazed);

	// The turn to the camera reads the camera of its player on each turn. A creature without a player does not turn.
	const glm::vec3 camera {10.0f, 40.0f, 20.0f};
	const auto point = PointAtCamera(camera);
	ASSERT_EQ(point.size(), 2);
	EXPECT_EQ(point[0].movement.kind, Movement::Kind::TurnToFaceCamera);
	EXPECT_EQ(point[1].order.kind, ObjectOrder::Kind::PointAt);
	EXPECT_EQ(point[1].order.point, glm::vec2(10.0f, 20.0f));
	EXPECT_EQ(point[1].order.pointHeight, 40.0f);
	EXPECT_EQ(point[1].order.seconds, 1.0f);
}

// "force CreatureTiger CREATURE_SIT TigerBasePos": walks there, faces the place, then down the slope, and sits
TEST(CreatureScriptAgendas, SittingWhereAScriptSays)
{
	const auto agenda = SitDownAt(4, {100.0f, 200.0f}, 3.0f, [](float /*most*/) { return 0.0f; });
	ASSERT_EQ(agenda.size(), 4);
	EXPECT_EQ(agenda[0].movement.kind, Movement::Kind::ToPoint);
	EXPECT_EQ(agenda[0].movement.point, glm::vec2(100.0f, 200.0f));
	EXPECT_FLOAT_EQ(agenda[0].movement.maxDistance, 3.0f);
	EXPECT_EQ(agenda[1].movement.kind, Movement::Kind::TurnToFaceObject);
	EXPECT_FLOAT_EQ(agenda[1].seconds, 0.1f);
	EXPECT_EQ(agenda[2].movement.kind, Movement::Kind::FaceDownSlope);
	EXPECT_EQ(agenda[3].kind, Step::Kind::Static);
	EXPECT_FLOAT_EQ(agenda[3].seconds, 10.0f);
}

// The sit goes to the place only for a creature a script controls and given a place
TEST(CreatureScriptAgendas, TheSitActionNeedsAClearPlaceUnlessAScriptSaysWhere)
{
	const auto* sit = creature_plan_actions::For("SitDown");
	ASSERT_NE(sit, nullptr);
	creature_plan_actions::Situation situation {.radius = 2.0f};
	// Left to itself it sits at a clear place about the thing, and gives up without one
	EXPECT_FALSE(creature_plan_actions::Agenda(*sit, 4u, {1.0f, 1.0f}, situation, NoRandom).has_value());
	situation.clearArea = glm::vec2(5.0f, 5.0f);
	const auto clear = creature_plan_actions::Agenda(*sit, 4u, {1.0f, 1.0f}, situation, NoRandom);
	ASSERT_TRUE(clear.has_value());
	ASSERT_EQ(clear->size(), 4);
	EXPECT_EQ(clear->front().movement.point, glm::vec2(5.0f, 5.0f));
	situation.clearArea.reset();
	situation.controlledByScript = true;
	EXPECT_EQ(creature_plan_actions::Agenda(*sit, 4u, {1.0f, 1.0f}, situation, NoRandom)->size(), 4);

	const auto* point = creature_plan_actions::For("PointAtCamera");
	ASSERT_NE(point, nullptr);
	EXPECT_FALSE(creature_plan_actions::Agenda(*point, std::nullopt, {}, situation, NoRandom).has_value());
	situation.eye = glm::vec3(0.0f, 30.0f, 0.0f);
	EXPECT_TRUE(creature_plan_actions::Agenda(*point, std::nullopt, {}, situation, NoRandom).has_value());
	for (const auto* name : {"LookForever", "LookButDontApproach", "LookAtCamera", "PointAtObject"})
	{
		EXPECT_NE(creature_plan_actions::For(name), nullptr) << name;
	}
}

// "move CreatureCow position to [CowBasePos]": a sixth of the way first (at least its height, at most 0.7 of it and
// 22), then within its height; with a distance, within it twice
TEST(CreatureScriptAgendas, AScriptSendsACreatureInTwoGoes)
{
	const glm::vec3 to {600.0f, 0.0f, 0.0f};
	const auto far = MoveForScript({0.0f, 0.0f}, to, 15.0f, 0.0f, {});
	ASSERT_EQ(far.size(), 2);
	EXPECT_FLOAT_EQ(far[0].movement.maxDistance, (0.7f * 15.0f) + 22.0f);
	EXPECT_FLOAT_EQ(far[1].movement.maxDistance, 15.0f);
	EXPECT_EQ(far[0].movement.point, glm::vec2(600.0f, 0.0f));
	ASSERT_TRUE(far[0].gaze.has_value());

	const auto middling = MoveForScript({0.0f, 0.0f}, {120.0f, 0.0f, 0.0f}, 15.0f, 0.0f, {});
	EXPECT_FLOAT_EQ(middling[0].movement.maxDistance, 20.0f);
	const auto near = MoveForScript({0.0f, 0.0f}, {30.0f, 0.0f, 0.0f}, 15.0f, 0.0f, {});
	EXPECT_FLOAT_EQ(near[0].movement.maxDistance, 15.0f);
	// A height equal to the sixth does not replace it: the cap of 0.7 of the height and 22 applies
	const auto equal = MoveForScript({0.0f, 0.0f}, to, 100.0f, 0.0f, {});
	EXPECT_FLOAT_EQ(equal[0].movement.maxDistance, (0.7f * 100.0f) + 22.0f);
	// Each leg looks at the ground below the point
	EXPECT_TRUE(far[0].gaze->pointOnGround);
	EXPECT_TRUE(far[1].gaze->pointOnGround);
	const auto given = MoveForScript({0.0f, 0.0f}, to, 15.0f, 4.0f, {});
	EXPECT_FLOAT_EQ(given[0].movement.maxDistance, 4.0f);
	EXPECT_FLOAT_EQ(given[1].movement.maxDistance, 4.0f);
}

// In Creature Isle, a third walk with the navigation off takes the creature onto a point that a thing stands on
TEST(CreatureScriptAgendas, OnTheIsleTheLastWalkGoesThroughThings)
{
	EXPECT_FALSE(ScriptWalkRulesOf(openblack::edition::Edition::Base).endsThroughThings);
	const auto rules = ScriptWalkRulesOf(openblack::edition::Edition::CreatureIsle);
	const auto agenda = MoveForScript({0.0f, 0.0f}, {600.0f, 0.0f, 0.0f}, 15.0f, 0.0f, rules);
	ASSERT_EQ(agenda.size(), 5);
	EXPECT_EQ(agenda[2].kind, Step::Kind::NavigationOff);
	EXPECT_EQ(agenda[3].kind, Step::Kind::Move);
	EXPECT_FLOAT_EQ(agenda[3].movement.maxDistance, 15.0f);
	EXPECT_EQ(agenda[4].kind, Step::Kind::NavigationOn);
	// A saved game keeps each of the steps
	for (const auto& step : agenda)
	{
		EXPECT_TRUE(step.saved.has_value());
	}
	// With a distance, each of the three walks uses it
	const auto given = MoveForScript({0.0f, 0.0f}, {600.0f, 0.0f, 0.0f}, 15.0f, 4.0f, rules);
	EXPECT_FLOAT_EQ(given[3].movement.maxDistance, 4.0f);
}

// A script's focus: it turns only when more than an eighth of a half turn off, and not on top of the point
TEST(CreatureScriptAgendas, FacingAScriptsPointTurnsOnlyWhenWellOff)
{
	EXPECT_FALSE(NeedsToTurnToFace(50.0f, 0.3f));
	EXPECT_FALSE(NeedsToTurnToFace(50.0f, -0.39f));
	EXPECT_TRUE(NeedsToTurnToFace(50.0f, 0.4f));
	EXPECT_TRUE(NeedsToTurnToFace(50.0f, -3.0f));
	EXPECT_FALSE(NeedsToTurnToFace(0.05f, 3.0f));
	const auto face = FaceForScript({1.0f, 2.0f, 3.0f});
	ASSERT_EQ(face.size(), 1);
	EXPECT_EQ(face[0].movement.kind, Movement::Kind::FacePoint);
	EXPECT_EQ(face[0].movement.point, glm::vec2(1.0f, 3.0f));
	// Facing a thing, it turns to it and holds still two seconds
	const auto faceThing = FaceThingForScript(7);
	ASSERT_EQ(faceThing.size(), 1);
	EXPECT_EQ(faceThing[0].movement.kind, Movement::Kind::TurnToFaceObject);
	EXPECT_EQ(faceThing[0].movement.object, 7u);
	EXPECT_FLOAT_EQ(faceThing[0].seconds, 2.0f);
}

// Down the slope: the lowest of eight points ten away, the first when several are as low, the map's corner when none
// is on the land
TEST(CreatureScriptAgendas, DownTheSlopeIsTheLowestGroundAbout)
{
	const auto lowest = DownSlope({100.0f, 100.0f}, [](glm::vec2 at) -> std::optional<float> { return at.x + at.y; });
	EXPECT_EQ(lowest, glm::vec2(90.0f, 90.0f));
	const auto flat = DownSlope({100.0f, 100.0f}, [](glm::vec2) -> std::optional<float> { return 5.0f; });
	EXPECT_EQ(flat, glm::vec2(110.0f, 100.0f));
	const auto off = DownSlope({100.0f, 100.0f}, [](glm::vec2) -> std::optional<float> { return std::nullopt; });
	EXPECT_EQ(off, glm::vec2(0.0f, 0.0f));
}

// The mind chooses nothing for itself when its agenda is done. A step with something to look at gives the point to look
// at.
TEST(CreatureScriptAgendas, TheMindChoosesNothingAndLooksWhereItIsTold)
{
	IdleMind mind;
	static_cast<void>(Think(mind, Free(), NoRandom));
	EXPECT_TRUE(mind.agenda.empty());

	IdleMind told;
	Plan(told, Activity::Told, LookForever(5));
	told.step = 1;
	const auto commands = Think(told, Free(), NoRandom);
	ASSERT_TRUE(commands.gaze.has_value());
	EXPECT_EQ(commands.gaze->object, 5u);
}
