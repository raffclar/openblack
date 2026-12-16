/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <ECS/HighDetailRules.h>
#include <ECS/VillagerScriptRules.h>
#include <gtest/gtest.h>

using namespace openblack;
namespace rules = openblack::ecs::villager_script_rules;
using openblack::map_coords::MapCoords;

TEST(VillagerScriptRules, DistanceIsAlongTheGround)
{
	// The game's own hypotenuse, a close approximation
	EXPECT_NEAR(rules::ScriptDistance({0.0f, 0.0f, 0.0f}, {3.0f, 50.0f, 4.0f}), 5.0f, 0.01f);
}

TEST(VillagerScriptRules, UnderHalfAMetreIsNoDistance)
{
	EXPECT_EQ(rules::ScriptDistance({10.0f, 2.0f, 10.0f}, {10.4f, 0.0f, 10.0f}), 0.0f);
	EXPECT_EQ(rules::ScriptDistance({10.0f, 2.0f, 10.0f}, {10.0f, 0.0f, 10.0f}), 0.0f);
	EXPECT_NEAR(rules::ScriptDistance({10.0f, 0.0f, 10.0f}, {10.5f, 0.0f, 10.0f}), 0.5f, 0.01f);
}

TEST(VillagerScriptRules, ScriptSpeedIsKeptInWholeMapUnits)
{
	// A fifth of a metre a turn is 1310 map units a turn, two metres a second
	EXPECT_NEAR(rules::ScriptSpeedToWalkSpeed(0.2f), 1310.0f / 655.36f, 1e-4f);
	EXPECT_EQ(rules::ScriptSpeedToWalkSpeed(-1.0f), 0.0f);
	// No faster than the walk can hold
	EXPECT_NEAR(rules::ScriptSpeedToWalkSpeed(100.0f), 65535.0f / 655.36f, 1e-3f);
	EXPECT_NEAR(rules::WalkSpeedToScriptSpeed(rules::ScriptSpeedToWalkSpeed(0.5f)), 0.5f, 1e-3f);
}

TEST(VillagerScriptRules, WithinAStepOfTheGoalIsThere)
{
	// Two metres a second is a fifth of a metre a turn
	const auto walkSpeed = rules::ScriptSpeedToWalkSpeed(0.2f);
	EXPECT_TRUE(rules::WithinAStepOfGoal({100.0f, 100.0f}, {100.0f, 100.0f}, walkSpeed));
	EXPECT_TRUE(rules::WithinAStepOfGoal({100.15f, 100.0f}, {100.0f, 100.0f}, walkSpeed));
	EXPECT_TRUE(rules::WithinAStepOfGoal({100.1f, 100.1f}, {100.0f, 100.0f}, walkSpeed));
	// A whole step away is not there yet
	EXPECT_FALSE(rules::WithinAStepOfGoal({100.25f, 100.0f}, {100.0f, 100.0f}, walkSpeed));
	EXPECT_FALSE(rules::WithinAStepOfGoal({100.0f, 99.7f}, {100.0f, 100.0f}, walkSpeed));
	// Standing still, it is only there on the goal itself
	EXPECT_FALSE(rules::WithinAStepOfGoal({100.0f, 100.01f}, {100.0f, 100.0f}, 0.0f));
}

TEST(VillagerScriptRules, ScriptsSeeAWalkerAtItsGoalOnceAStepAway)
{
	const auto walkSpeed = rules::ScriptSpeedToWalkSpeed(0.4f);
	const glm::vec2 goal {1880.0f, 2520.0f};
	// Short of the goal by less than a step, the script sees it on the goal: within half a metre of it
	const auto seen = rules::ScriptSeenPlace({1880.3f, 2520.0f}, goal, walkSpeed);
	EXPECT_EQ(seen, goal);
	EXPECT_EQ(rules::ScriptDistance({seen.x, 0.0f, seen.y}, {goal.x, 0.0f, goal.y}), 0.0f);
	// Further off it is seen where it is
	EXPECT_EQ(rules::ScriptSeenPlace({1881.0f, 2520.0f}, goal, walkSpeed), glm::vec2(1881.0f, 2520.0f));
}

TEST(VillagerScriptRules, ClipPlaysCountDownThenWait)
{
	auto step = rules::StepScriptClip(2);
	EXPECT_EQ(step.playsLeft, 1u);
	EXPECT_EQ(step.then, VillagerStates::ScriptPlayAnim);
	step = rules::StepScriptClip(step.playsLeft);
	EXPECT_EQ(step.playsLeft, 0u);
	EXPECT_EQ(step.then, VillagerStates::InScript);
	step = rules::StepScriptClip(0);
	EXPECT_EQ(step.playsLeft, 0u);
	EXPECT_FALSE(step.then.has_value());
}

TEST(VillagerScriptRules, EndlessPlaysNeverRunOut)
{
	const auto step = rules::StepScriptClip(0xffffffffu);
	EXPECT_EQ(step.then, VillagerStates::ScriptPlayAnim);
	EXPECT_EQ(step.playsLeft, 0xfffffffeu);
}

TEST(VillagerScriptRules, PlayedOnceTheLastPlayEnds)
{
	EXPECT_FALSE(rules::HasPlayedScriptClip(VillagerStates::WaitForAnimation, 0));
	EXPECT_FALSE(rules::HasPlayedScriptClip(VillagerStates::ScriptPlayAnim, 1));
	EXPECT_TRUE(rules::HasPlayedScriptClip(VillagerStates::ScriptPlayAnim, 0));
	EXPECT_TRUE(rules::HasPlayedScriptClip(VillagerStates::InScript, 3));
	EXPECT_TRUE(rules::HasPlayedScriptClip(VillagerStates::MoveToPos, 3));
}

TEST(VillagerScriptRules, OnlyTheWalkingStatesCarryOnWithAWalk)
{
	EXPECT_TRUE(rules::KeepsWalking(VillagerStates::MoveToPos));
	EXPECT_TRUE(rules::KeepsWalking(VillagerStates::MoveToObject));
	EXPECT_TRUE(rules::KeepsWalking(VillagerStates::MoveOnStructure));
	// The opening's boy is set swimming, put in the script's hands and set playing clips: each stops his walk
	EXPECT_FALSE(rules::KeepsWalking(VillagerStates::InScript));
	EXPECT_FALSE(rules::KeepsWalking(VillagerStates::ScriptPlayAnim));
	EXPECT_FALSE(rules::KeepsWalking(VillagerStates::WaitForAnimation));
}

TEST(VillagerScriptRules, AScriptTakesADrowningVillagerButItsNativesDoNot)
{
	// The Saviour's drowning men are made over the sea, drowning, and taken into the script's hands at once
	EXPECT_TRUE(rules::CanTakeScriptState(true, false));
	EXPECT_FALSE(rules::CanTakeScriptState(false, false));
	EXPECT_FALSE(rules::CanTakeScriptState(true, true));
	// Setting a state or sending one walking leaves a drowning villager alone
	EXPECT_TRUE(rules::CanBeDirected(true, false, false));
	EXPECT_FALSE(rules::CanBeDirected(true, false, true));
	EXPECT_FALSE(rules::CanBeDirected(false, false, false));
	EXPECT_FALSE(rules::CanBeDirected(true, true, false));
}

TEST(VillagerScriptRules, OnlyAFlyingVillagerInTheScriptsHandsKeepsAWalkOrder)
{
	// A son of The Sea knocked into the air keeps the walk home that his script gives him
	EXPECT_TRUE(rules::KeepsMoveUntilLanding(true, true, false, false));
	// A villager that no script controls, or that is not in the physics, does not keep it
	EXPECT_FALSE(rules::KeepsMoveUntilLanding(false, true, false, false));
	EXPECT_FALSE(rules::KeepsMoveUntilLanding(true, false, false, false));
	// A villager in a hand or in a tornado does not keep it, and a dead one does not keep it
	EXPECT_FALSE(rules::KeepsMoveUntilLanding(true, true, true, false));
	EXPECT_FALSE(rules::KeepsMoveUntilLanding(true, true, false, true));
}

TEST(VillagerScriptRules, AWalkOrderPutsBackAPersonLostFromACreaturesHand)
{
	// The Pied Piper, lost when the creature ate other food, comes back on the map to walk to the cave
	EXPECT_TRUE(rules::PutsBackForWalk(true, false));
	// A villager that is not lost walks as usual, and a dead one stays where it is
	EXPECT_FALSE(rules::PutsBackForWalk(false, false));
	EXPECT_FALSE(rules::PutsBackForWalk(true, true));
}

TEST(VillagerScriptRules, ScriptLetsGoOnlyForItsOwnStates)
{
	constexpr rules::StateRules k_Plain {.isScriptState = false, .isScriptInterruptable = false};
	EXPECT_FALSE(rules::ScriptLetsGo(VillagerStates::InScript, VillagerStates::DecideWhatToDo, k_Plain));
	EXPECT_TRUE(rules::ScriptLetsGo(VillagerStates::InScript, VillagerStates::InHand, k_Plain));
	EXPECT_TRUE(rules::ScriptLetsGo(VillagerStates::InScript, VillagerStates::DecideWhatToDo,
	                                {.isScriptState = true, .isScriptInterruptable = false}));
	EXPECT_TRUE(rules::ScriptLetsGo(VillagerStates::InScript, VillagerStates::DecideWhatToDo,
	                                {.isScriptState = false, .isScriptInterruptable = true}));
	EXPECT_TRUE(rules::ScriptLetsGo(VillagerStates::InScript, VillagerStates::MoveAlongPath, k_Plain));
	EXPECT_TRUE(rules::ScriptLetsGo(VillagerStates::ScriptPlayAnim, VillagerStates::ScriptPlayAnim, k_Plain));
	EXPECT_FALSE(rules::ScriptLetsGo(VillagerStates::ScriptPlayAnim, VillagerStates::InScript, k_Plain));
}

TEST(HighDetail, OnlyTheOpeningsFamilyAndTheTrainerHaveDetailedModels)
{
	namespace hd = openblack::ecs::high_detail_rules;
	const auto man = hd::DetailedModelFor(openblack::MeshId::PersonNorseMaleA1);
	ASSERT_TRUE(man.has_value());
	EXPECT_EQ(man->file, "Intro/nors_man.l3d");
	EXPECT_EQ(man->face, hd::Face::Man);
	EXPECT_EQ(hd::DetailedModelFor(openblack::MeshId::PersonNorseFemaleA1)->face, hd::Face::Woman);
	EXPECT_EQ(hd::DetailedModelFor(openblack::MeshId::PersonBoyWhite1)->file, "Intro/nors_boy.l3d");
	// The trainer wears the woman's face
	EXPECT_EQ(hd::DetailedModelFor(openblack::MeshId::PersonAnimalTrainer)->face, hd::Face::Woman);
	EXPECT_FALSE(hd::DetailedModelFor(openblack::MeshId::PersonNorseMaleA2).has_value());
}

TEST(HighDetail, TheOpeningsOrdersTurnTheBoyAndEaseHisTurning)
{
	namespace hd = openblack::ecs::high_detail_rules;
	const hd::DrawOrders none;
	// Easing switched off, then on again
	auto result = hd::ApplyThingSpecial(hd::ThingSpecial::EaseTurning, false, none, 1.0f);
	EXPECT_TRUE(result.orders.turnAtOnce);
	EXPECT_FALSE(result.yAngle.has_value());
	result = hd::ApplyThingSpecial(hd::ThingSpecial::EaseTurning, true, result.orders, 1.0f);
	EXPECT_FALSE(result.orders.turnAtOnce);
	// Mirrored, he faces the other way round and turns at once
	result = hd::ApplyThingSpecial(hd::ThingSpecial::FaceMirrored, true, none, 1.0f);
	ASSERT_TRUE(result.yAngle.has_value());
	EXPECT_FLOAT_EQ(*result.yAngle, -1.0f);
	EXPECT_TRUE(result.orders.turnAtOnce);
	// Following the hand doesn't look at on
	result = hd::ApplyThingSpecial(hd::ThingSpecial::FollowIntroHand, false, none, 1.0f);
	EXPECT_TRUE(result.orders.followIntroHand);
	result = hd::ApplyThingSpecial(hd::ThingSpecial::TakeQuarterTurn, true, none, 1.0f);
	EXPECT_FLOAT_EQ(*result.yAngle, 1.0f - hd::k_QuarterTurn);
}

TEST(HighDetail, KeptOnlyWhileAScriptHoldsTheBars)
{
	namespace hd = openblack::ecs::high_detail_rules;
	EXPECT_TRUE(hd::KeepsHighDetail(true, 12));
	EXPECT_FALSE(hd::KeepsHighDetail(true, 0));
	EXPECT_FALSE(hd::KeepsHighDetail(false, 12));
}

TEST(HighDetail, CastsAProjectedShadowInPlaceOfFootBlobsUntilTheScriptLetsGo)
{
	namespace hd = openblack::ecs::high_detail_rules;
	// A villager that a script draws in high detail keeps its high mesh at every distance
	EXPECT_TRUE(hd::DrawsHighMeshAtAnyDistance(true, true, false));
	EXPECT_FALSE(hd::DrawsHighMeshAtAnyDistance(true, false, false));
	EXPECT_FALSE(hd::DrawsHighMeshAtAnyDistance(false, true, false));
	EXPECT_FALSE(hd::DrawsHighMeshAtAnyDistance(true, true, true));
	EXPECT_EQ(hd::ShadowOf(true), hd::Shadow::Projected);
	EXPECT_EQ(hd::ShadowOf(false), hd::Shadow::FootBlobs);
	// While the cinema bars are held the family keeps its projected shadow; when control comes back it has blobs again
	EXPECT_EQ(hd::ShadowOf(hd::KeepsHighDetail(true, 12)), hd::Shadow::Projected);
	EXPECT_EQ(hd::ShadowOf(hd::KeepsHighDetail(false, 12)), hd::Shadow::FootBlobs);
}

TEST(HighDetail, DrawnAndItsEyesPlacedInTheHandsGripWhileHeld)
{
	namespace hd = openblack::ecs::high_detail_rules;
	const glm::vec3 standsAt {1494.895f, 0.0f, 2092.996f};
	const glm::vec3 grip {1416.0f, 1.2f, 2053.0f};
	EXPECT_EQ(hd::DrawnAt(std::nullopt, standsAt), standsAt);
	EXPECT_EQ(hd::DrawnAt(grip, standsAt), grip);
}

TEST(VillagerScriptRules, AWandererSetsOffOnceItsTurnsAtAStopHaveRunOut)
{
	namespace rules = openblack::ecs::villager_script_rules;
	// Put into the wandering state it has no turns to stand, so it sets off on its first turn
	EXPECT_TRUE(rules::StepWander(0).setsOff);
	// With turns left it stands, one fewer each turn, and sets off on the turn after the last
	auto step = rules::StepWander(2);
	EXPECT_FALSE(step.setsOff);
	EXPECT_EQ(step.turnsLeft, 1);
	step = rules::StepWander(step.turnsLeft);
	EXPECT_FALSE(step.setsOff);
	EXPECT_EQ(step.turnsLeft, 0);
	EXPECT_TRUE(rules::StepWander(step.turnsLeft).setsOff);
}

TEST(VillagerScriptRules, AWandererStandsFromTheFewestToOneUnderTheMostTurns)
{
	namespace rules = openblack::ecs::villager_script_rules;
	uint32_t asked = 99;
	const auto lowest = [&asked](uint32_t limit) {
		asked = limit;
		return 0u;
	};
	const auto highest = [](uint32_t limit) { return limit - 1; };
	// The Lost Brother's sister stands 4 to 19 turns at each stop round her soapbox
	EXPECT_EQ(rules::WanderPause(4, 20, lowest), 4);
	EXPECT_EQ(asked, 16u);
	EXPECT_EQ(rules::WanderPause(4, 20, highest), 19);
}

TEST(VillagerScriptRules, AReleasedVillagerWithLifeGoesBackToItsTown)
{
	EXPECT_EQ(rules::ReleaseOutcomeOf({.life = 0.5f, .hasTown = true}), rules::ReleaseOutcome::DecidesInTown);
}

TEST(VillagerScriptRules, AReleasedVillagerWithoutATownBecomesAVagrant)
{
	EXPECT_EQ(rules::ReleaseOutcomeOf({.life = 0.5f, .hasTown = false}), rules::ReleaseOutcome::BecomesVagrant);
}

TEST(VillagerScriptRules, AReleasedVillagerWithNoLifeDies)
{
	// The limit is zero: a small life above zero keeps the villager alive
	EXPECT_EQ(rules::ReleaseOutcomeOf({.life = 0.0f, .hasTown = true}), rules::ReleaseOutcome::Dies);
	EXPECT_EQ(rules::ReleaseOutcomeOf({.life = -1.0f, .hasTown = false}), rules::ReleaseOutcome::Dies);
	EXPECT_EQ(rules::ReleaseOutcomeOf({.life = 4.0f, .hasTown = true}), rules::ReleaseOutcome::DecidesInTown);
	EXPECT_EQ(rules::ReleaseOutcomeOf({.life = 1.0e-6f, .hasTown = true}), rules::ReleaseOutcome::DecidesInTown);
}

TEST(VillagerScriptRules, AReleasedVillagerInThePhysicsOrAtHomeStays)
{
	EXPECT_EQ(rules::ReleaseOutcomeOf({.inPhysics = true, .life = 0.0f, .hasTown = false}), rules::ReleaseOutcome::Stays);
	EXPECT_EQ(rules::ReleaseOutcomeOf({.atHome = true, .life = 0.5f, .hasTown = true}), rules::ReleaseOutcome::Stays);
}

TEST(VillagerScriptRules, StatesHeldByAScriptAreGoneIntoTheSameWay)
{
	EXPECT_TRUE(rules::EnterTheSameWay(VillagerStates::InScript, VillagerStates::MoveAlongPath));
	EXPECT_TRUE(rules::EnterTheSameWay(VillagerStates::ScriptGoAndMoveAlongPath, VillagerStates::InScript));
	EXPECT_TRUE(rules::EnterTheSameWay(VillagerStates::ScriptPlayAnim, VillagerStates::ScriptPlayAnim));
	EXPECT_TRUE(rules::EnterTheSameWay(VillagerStates::ScriptWanderAroundPosition, VillagerStates::ScriptWanderAroundPosition));
	EXPECT_TRUE(rules::EnterTheSameWay(VillagerStates::InDance, VillagerStates::InDance));
	EXPECT_FALSE(rules::EnterTheSameWay(VillagerStates::InDance, VillagerStates::InScript));
	// The wander and the clip have entries of their own
	EXPECT_FALSE(rules::EnterTheSameWay(VillagerStates::ScriptWanderAroundPosition, VillagerStates::InScript));
	EXPECT_FALSE(rules::EnterTheSameWay(VillagerStates::ScriptPlayAnim, VillagerStates::InScript));
	EXPECT_FALSE(rules::EnterTheSameWay(VillagerStates::FleeingFromObjectReaction, VillagerStates::InScript));
}

TEST(VillagerScriptRules, AVillagerGoesBackToItsKeptWorkOnlyInTheKeptState)
{
	// Back from a reaction into the kept state
	EXPECT_TRUE(rules::GoesBackToKeptWork(VillagerStates::FleeingFromObjectReaction, VillagerStates::InScript,
	                                      VillagerStates::InScript));
	// Another state than the kept one
	EXPECT_FALSE(rules::GoesBackToKeptWork(VillagerStates::FleeingFromObjectReaction, VillagerStates::ScriptPlayAnim,
	                                       VillagerStates::InScript));
	// Nothing kept
	EXPECT_FALSE(rules::GoesBackToKeptWork(VillagerStates::FleeingFromObjectReaction, VillagerStates::InScript,
	                                       VillagerStates::InvalidState));
	// From a state held by the script the same way: no walk back
	EXPECT_FALSE(rules::GoesBackToKeptWork(VillagerStates::MoveAlongPath, VillagerStates::InScript, VillagerStates::InScript));
}

TEST(VillagerScriptRules, WithNoGoalAVillagerKeepsWhereItStandsUnlessItPlaysAClip)
{
	const MapCoords standing {.x = 786432, .z = 2228224};
	const MapCoords goal {.x = 524289, .z = 589823};
	EXPECT_EQ(rules::KeptGoal(goal, standing, VillagerStates::InScript), goal);
	EXPECT_EQ(rules::KeptGoal({}, standing, VillagerStates::InScript), standing);
	EXPECT_EQ(rules::KeptGoal({}, standing, VillagerStates::InvalidState), standing);
	EXPECT_EQ(rules::KeptGoal({}, standing, VillagerStates::ScriptPlayAnim), MapCoords {});
	// One map unit from the corner of the map is a goal
	EXPECT_EQ(rules::KeptGoal({.x = 1}, standing, VillagerStates::InScript), (MapCoords {.x = 1}));
	EXPECT_TRUE(rules::HasKeptGoal({.z = 1}));
	EXPECT_FALSE(rules::HasKeptGoal({}));
}

TEST(VillagerScriptRules, AGoalWithAHeightIsAGoalToKeep)
{
	// A goal at the corner of the map with a height above the land is still a goal
	EXPECT_TRUE(rules::HasKeptGoal({.altitude = 1.5f}));
	EXPECT_TRUE(rules::HasKeptGoal({.x = 524289, .z = 589823}));
	EXPECT_FALSE(rules::KeepsOwnPlace({.altitude = -3.0f}, VillagerStates::InScript));
	EXPECT_TRUE(rules::KeepsOwnPlace({}, VillagerStates::InScript));
	EXPECT_FALSE(rules::KeepsOwnPlace({}, VillagerStates::ScriptPlayAnim));
	EXPECT_FALSE(rules::KeepsOwnPlace({.x = 524289, .z = 589823}, VillagerStates::InScript));
}

TEST(VillagerScriptRules, AKeptClipThatIsNotOneOfTheGamesPlaysTheFirstClip)
{
	EXPECT_EQ(rules::KeptClipToPlay(53, 441), 53);
	EXPECT_EQ(rules::KeptClipToPlay(-2, 441), 0);
	EXPECT_EQ(rules::KeptClipToPlay(441, 441), 0);
	EXPECT_EQ(rules::KeptClipToPlay(440, 441), 440);
}
