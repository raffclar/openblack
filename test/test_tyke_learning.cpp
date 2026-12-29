/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <iterator>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureMindModel.h"
#include "Creature/CreatureWatching.h"
#include "Creature/TykeFollow.h"
#include "Creature/TykeLearning.h"

using namespace openblack;
using namespace openblack::creature_tyke;
using creature_desires::Desire;

TEST(TykeLearning, OnlyCreatureIsleHasItsOwnRuleForTheSightings)
{
	EXPECT_EQ(SightingRuleOf(edition::Edition::Base),
	          (SightingRule {.wholeSightings = false, .lastSightingCanCopy = true, .showsLearntOnce = false}));
	EXPECT_EQ(SightingRuleOf(edition::Edition::CreatureIsle),
	          (SightingRule {.wholeSightings = true, .lastSightingCanCopy = false, .showsLearntOnce = true}));
}

TEST(TykeLearning, TheLastSightingDoesNotCopyInCreatureIsle)
{
	using creature_watching::CastDeedGate;
	using creature_watching::CastDeedStep;
	EXPECT_EQ(CastDeedGate(2, {.count = 3.0f}, false), CastDeedStep::CountAndStop);
	EXPECT_EQ(CastDeedGate(2, {.count = 3.0f}, true), CastDeedStep::CountThenRoll);
	EXPECT_EQ(CastDeedGate(3, {.count = 3.0f}, false), CastDeedStep::Copy);
}

TEST(TykeLearning, TheTykeWatchesWithinAQuarterOfATurn)
{
	EXPECT_TRUE(Watches(0x000, 0x200, false));
	EXPECT_FALSE(Watches(0x000, 0x201, false));
	EXPECT_TRUE(Watches(0x7F0, 0x1F0, false));
	EXPECT_FALSE(Watches(0x000, 0x400, false));
	EXPECT_TRUE(Watches(0x000, 0x400, true));
}

TEST(TykeLearning, TheTykeLearnsWhenItSeesItsMasterAndIsFree)
{
	const Witness sees {.action = "EatFromContainer", .watches = true, .distance = 299.0f};
	EXPECT_TRUE(LearnsFromAction(sees));
	const auto with = [&](auto&& change) {
		auto witness = sees;
		change(witness);
		return LearnsFromAction(witness);
	};
	EXPECT_FALSE(with([](Witness& w) { w.distance = 300.0f; }));
	EXPECT_FALSE(with([](Witness& w) { w.watches = false; }));
	EXPECT_FALSE(with([](Witness& w) { w.scriptControlled = true; }));
	EXPECT_FALSE(with([](Witness& w) { w.bodyProblem = true; }));
	EXPECT_FALSE(with([](Witness& w) { w.planForced = true; }));
	EXPECT_FALSE(with([](Witness& w) { w.action = "NoticeHelpfulAction"; }));
	EXPECT_FALSE(with([](Witness& w) { w.action = "ShowCreatureYouHateHim"; }));
	EXPECT_FALSE(with([](Witness& w) { w.action = "Puke"; }));
}

TEST(TykeLearning, TheRandomNumberChoosesTheDesireOrThePlan)
{
	EXPECT_EQ(LessonOf("Stomp", Desire::Anger, 0), Lesson::Desire);
	EXPECT_EQ(LessonOf("Stomp", Desire::Anger, 50), Lesson::Desire);
	EXPECT_EQ(LessonOf("Stomp", Desire::Anger, 51), Lesson::Plan);
	EXPECT_EQ(LessonOf("GoToTeleport", Desire::ObeyPlayer, 99), Lesson::Teleport);
	for (const auto desire : {Desire::IdleWithPlayer, Desire::AttractAttention, Desire::ObeyPlayer, Desire::ObeyCreature,
	                          Desire::TellPlayer, Desire::PlayWithPlayer, Desire::FollowPlayerDesire})
	{
		EXPECT_EQ(LessonOf("Stomp", desire, 10), Lesson::None);
		EXPECT_EQ(LessonOf("Stomp", desire, 60), Lesson::Plan);
	}
}

TEST(TykeLearning, ANewDeedReplacesALessLikelyDeed)
{
	EXPECT_TRUE(CopiesDeed({.chance = 0.1f}));
	EXPECT_FALSE(CopiesDeed({.chance = 0.0f}));
	EXPECT_TRUE(CopiesDeed({.chance = 0.5f, .copying = true, .currentChance = 0.5f}));
	EXPECT_FALSE(CopiesDeed({.chance = 0.4f, .copying = true, .currentChance = 0.5f}));
	EXPECT_FALSE(CopiesDeed({.chance = 0.5f, .copying = true, .currentChance = 0.5f, .sameDeed = true}));
	EXPECT_TRUE(CopiesDeed({.chance = 0.0f, .copying = true, .currentChance = 0.5f, .copiesDesire = true, .sameDeed = true}));
}

TEST(TykeLearning, TheMasterSeesToOneProblemAtATime)
{
	const Body hurt {.life = 0.3f, .energy = 0.3f, .exhaustion = 0.7f};
	EXPECT_EQ(CareFor({.body = hurt, .healDue = true, .feedDue = true, .restDue = true}), Care::Heal);
	EXPECT_EQ(CareFor({.body = hurt, .feedDue = true, .restDue = true}), Care::Feed);
	EXPECT_EQ(CareFor({.body = hurt, .restDue = true}), Care::Rest);
	EXPECT_EQ(CareFor({.body = hurt}), Care::None);
	EXPECT_EQ(CareFor({.body = {}, .healDue = true, .feedDue = true, .restDue = true}), Care::None);
	EXPECT_TRUE(CareIsDue(5, std::nullopt));
	EXPECT_FALSE(CareIsDue(305, 5));
	EXPECT_TRUE(CareIsDue(306, 5));
}

TEST(TykeLearning, ATykeThatIsHungryEnoughForFoodIsNotWellEnoughToBeAFriend)
{
	// A gift starts with the request to be friends, and a tyke with a problem of the body refuses it. So the master
	// that gives food by hand does not feed its tyke.
	for (const float energy : {0.0f, 0.1f, 0.2f, 0.3f, 0.39f})
	{
		const Body hungry {.energy = energy};
		EXPECT_EQ(CareFor({.body = hungry, .feedDue = true}), Care::Feed) << energy;
		EXPECT_TRUE(HasBodyProblem(hungry)) << energy;
	}
}

TEST(TykeLearning, TheMasterPraisesATykeThatCopiesIt)
{
	const Praise good {
	    .tykeCopies = true, .masterAction = "ExploreTowns", .masterDesire = Desire::Wanderlust, .tykeDesire = Desire::Hunger};
	EXPECT_TRUE(PraisesTyke(good));
	const auto with = [&](auto&& change) {
		auto praise = good;
		change(praise);
		return PraisesTyke(praise);
	};
	EXPECT_FALSE(with([](Praise& p) { p.tykeCopies = false; }));
	EXPECT_FALSE(with([](Praise& p) { p.masterCopiesPlayer = true; }));
	EXPECT_FALSE(with([](Praise& p) { p.masterPlanForced = true; }));
	EXPECT_FALSE(with([](Praise& p) { p.masterAction = "NoticeHelpfulAction"; }));
	EXPECT_FALSE(with([](Praise& p) { p.masterDesire = Desire::Compassion; }));
	EXPECT_FALSE(with([](Praise& p) { p.masterDesire = Desire::Anger; }));
	EXPECT_FALSE(with([](Praise& p) { p.tykeDesire = Desire::Impress; }));
	EXPECT_TRUE(with([](Praise& p) { p.tykeDesire = Desire::Tiredness; }));
	EXPECT_FALSE(with([](Praise& p) { p.tykeDesire = Desire::IdleWithPlayer; }));
	EXPECT_FALSE(with([](Praise& p) { p.tykeDesire = Desire::BringStuffHome; }));
	EXPECT_TRUE(with([](Praise& p) { p.tykeDesire = Desire::Water; }));
	EXPECT_TRUE(with([](Praise& p) { p.tykeDesire = Desire::RestoreHealth; }));
	EXPECT_FALSE(with([](Praise& p) { p.tykeDesire = Desire::BeFriends; }));
}

TEST(TykeLearning, TheMasterScoldsATykeThatUsesAnotherSortOfThing)
{
	const Scold bad {.masterSees = true, .tykeSort = 3, .masterSort = 4, .desire = Desire::Anger};
	EXPECT_TRUE(ScoldsTyke(bad));
	const auto with = [&](auto&& change) {
		auto scold = bad;
		change(scold);
		return ScoldsTyke(scold);
	};
	EXPECT_FALSE(with([](Scold& s) { s.masterSort = 3; }));
	EXPECT_FALSE(with([](Scold& s) { s.masterSort.reset(); }));
	EXPECT_FALSE(with([](Scold& s) { s.tykeSort.reset(); }));
	EXPECT_FALSE(with([](Scold& s) { s.masterSees = false; }));
	EXPECT_FALSE(with([](Scold& s) { s.tykeTied = true; }));
	EXPECT_FALSE(with([](Scold& s) { s.tykeFights = true; }));
	EXPECT_FALSE(with([](Scold& s) { s.masterScriptControlled = true; }));
	EXPECT_FALSE(with([](Scold& s) { s.masterCopiesPlayer = true; }));
	EXPECT_FALSE(with([](Scold& s) { s.desire = Desire::Hunger; }));
}

TEST(TykeLearning, TheTykeTakesTheLessonsOfItsMasterIntoItsTreesForWholeThings)
{
	const auto fresh = creature_mind_model::Fresh(creature_desires::Desires {}, {}, {});
	auto master = fresh;
	auto tyke = fresh;
	const auto hunger = static_cast<size_t>(Desire::Hunger);
	const auto whole = static_cast<size_t>(creature_mind_model::TreeKind::Activity);
	const auto actOn = static_cast<size_t>(creature_mind_model::TreeKind::ActOn);
	creature_tree::Episode first;
	first.feedback = 0.25f;
	creature_tree::Episode second;
	second.feedback = -0.5f;
	master.episodes.at(whole).at(hunger).push_back(first);
	master.episodes.at(actOn).at(hunger).push_back(second);
	const std::array<std::vector<creature_tree::Attribute>, creature_mind_model::k_DesireCount> allowed {};
	creature_mind_model::TakeLessonsOf(tyke, master, allowed);
	EXPECT_EQ(tyke.episodes.at(whole).at(hunger).size(), 2);
	EXPECT_TRUE(tyke.episodes.at(actOn).at(hunger).empty());
}

TEST(TykeLearning, TheTykeHearsTheNewestLessonFirstAndItsTreeComesOnlyFromTheThingsToActOn)
{
	const auto fresh = creature_mind_model::Fresh(creature_desires::Desires {}, {}, {});
	auto master = fresh;
	auto tyke = fresh;
	const auto hunger = static_cast<size_t>(Desire::Hunger);
	const auto whole = static_cast<size_t>(creature_mind_model::TreeKind::Activity);
	const auto actOn = static_cast<size_t>(creature_mind_model::TreeKind::ActOn);
	const auto lesson = [](float feedback) {
		creature_tree::Episode episode;
		episode.feedback = feedback;
		return episode;
	};
	master.episodes.at(whole).at(hunger) = {lesson(-0.75f), lesson(-0.5f)};
	master.episodes.at(actOn).at(hunger) = {lesson(0.25f), lesson(0.5f)};
	const std::array<std::vector<creature_tree::Attribute>, creature_mind_model::k_DesireCount> allowed {};
	creature_mind_model::TakeLessonsOf(tyke, master, allowed);
	std::vector<float> heard;
	std::ranges::transform(tyke.episodes.at(whole).at(hunger), std::back_inserter(heard), &creature_tree::Episode::feedback);
	EXPECT_EQ(heard, (std::vector {-0.5f, -0.75f, 0.5f, 0.25f}));
	// The two bad lessons about whole things are not in the tree
	const auto stepOf = [](const creature_tree::Tree& tree) { return tree.nodes.at(0).bucket; };
	EXPECT_EQ(stepOf(tyke.trees.at(whole).at(hunger)), creature_tree::BucketOf(0.375f));
	EXPECT_NE(stepOf(tyke.trees.at(whole).at(hunger)), stepOf(creature_tree::Build(tyke.episodes.at(whole).at(hunger), {})));
}
