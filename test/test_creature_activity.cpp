/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstddef>
#include <cstdint>

#include <array>
#include <optional>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureActivity.h"
#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreaturePlanner.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/Town.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CreatureMindSystemDetail.h"
#include "Enums.h"

using namespace openblack;
using namespace openblack::creature_activity;
using creature_desires::Desire;

// Only towns, forests, temples, creatures and flocks are whole things
TEST(CreatureActivity, TheWholeThingsAreTownsForestsTemplesCreaturesAndFlocks)
{
	namespace types = creature_tree::belief_types;
	EXPECT_EQ(WholeOf(types::k_Town), Whole::Town);
	EXPECT_EQ(WholeOf(types::k_Forest), Whole::Forest);
	EXPECT_EQ(WholeOf(types::k_Citadel), Whole::Citadel);
	EXPECT_EQ(WholeOf(types::k_Creature), Whole::Creature);
	EXPECT_EQ(WholeOf(types::k_Flock), Whole::Flock);
	EXPECT_EQ(WholeOf(types::k_Villager), std::nullopt);
	EXPECT_EQ(WholeOf(types::k_Abode), std::nullopt);
}

// The desire to impress is about a town, but not a town of its own player that is loyal to that player
TEST(CreatureActivity, ItImpressesTownsThatAreNotLoyalToItsPlayer)
{
	EXPECT_TRUE(CanBeAbout(Desire::Impress, {.kind = Whole::Town}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Impress, {.kind = Whole::Town, .samePlayer = true}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Impress, {.kind = Whole::Town, .believesInPlayer = true}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Impress, {.kind = Whole::Town, .samePlayer = true, .believesInPlayer = true}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Impress, {.kind = Whole::Creature}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Impress, {.kind = Whole::Forest}, false));
}

// Anger is about the things of other players, the town of its own player only while the player looks at it
TEST(CreatureActivity, AngerIsAboutTheThingsOfOtherPlayers)
{
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Town}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Forest}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Flock}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Citadel}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Anger, {.kind = Whole::Creature}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Creature, .attackable = true}, false));
	// Its own player's things: never until it may attack them
	EXPECT_FALSE(CanBeAbout(Desire::Anger, {.kind = Whole::Town, .samePlayer = true, .lookedAt = true}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Anger, {.kind = Whole::Forest, .samePlayer = true}, false));
	// Then a town only while the player looks, and never its player's temple
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Town, .samePlayer = true, .lookedAt = true}, true));
	EXPECT_FALSE(CanBeAbout(Desire::Anger, {.kind = Whole::Town, .samePlayer = true}, true));
	EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Forest, .samePlayer = true}, true));
	EXPECT_FALSE(CanBeAbout(Desire::Anger, {.kind = Whole::Citadel, .samePlayer = true}, true));
}

// Compassion is about towns and creatures; the desires about creatures only about creatures
TEST(CreatureActivity, CompassionAndTheDesiresAboutCreatures)
{
	EXPECT_TRUE(CanBeAbout(Desire::Compassion, {.kind = Whole::Town}, false));
	EXPECT_TRUE(CanBeAbout(Desire::Compassion, {.kind = Whole::Creature}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Compassion, {.kind = Whole::Flock}, false));
	EXPECT_TRUE(CanBeAbout(Desire::BeFriends, {.kind = Whole::Creature}, false));
	EXPECT_FALSE(CanBeAbout(Desire::BeFriends, {.kind = Whole::Town}, false));
	EXPECT_FALSE(CanBeAbout(Desire::Hunger, {.kind = Whole::Creature}, false));
}

// In the base game, compassion is about each town. In Creature Isle, it is not about a town where nobody can live.
TEST(CreatureActivity, CompassionIsAboutAnUninhabitableTownOnlyInTheBaseGame)
{
	const auto base = CompassionTownsOf(edition::Edition::Base);
	const auto isle = CompassionTownsOf(edition::Edition::CreatureIsle);
	const WholeFacts empty {.kind = Whole::Town, .uninhabitable = true};
	EXPECT_TRUE(CanBeAbout(Desire::Compassion, empty, false, base));
	EXPECT_FALSE(CanBeAbout(Desire::Compassion, empty, false, isle));
	// The other towns and the creatures count in both games
	for (const auto towns : {base, isle})
	{
		EXPECT_TRUE(CanBeAbout(Desire::Compassion, {.kind = Whole::Town}, false, towns));
		EXPECT_TRUE(CanBeAbout(Desire::Compassion, {.kind = Whole::Creature}, false, towns));
		EXPECT_FALSE(CanBeAbout(Desire::Compassion, {.kind = Whole::Flock}, false, towns));
	}
}

// In Creature Isle, a creature with a problem of the body makes no friend. This rule is only for the desire to be friends.
TEST(CreatureActivity, WhenFriendsMustBeWellOnlyTheDesireToBeFriendsReadsAProblemOfTheBody)
{
	const WholeFacts well {.kind = Whole::Creature};
	const WholeFacts unwell {.kind = Whole::Creature, .bodyProblem = true};
	const auto about = [](Desire desire, const WholeFacts& whole, bool friendsMustBeWell) {
		return CanBeAbout(desire, whole, false, CompassionTowns::Each, friendsMustBeWell);
	};
	EXPECT_TRUE(about(Desire::BeFriends, unwell, false));
	EXPECT_TRUE(about(Desire::BeFriends, well, true));
	EXPECT_FALSE(about(Desire::BeFriends, unwell, true));
	for (const auto desire : {Desire::TellCreature, Desire::EducateFriend, Desire::MissFriend, Desire::ObeyCreature})
	{
		EXPECT_TRUE(about(desire, unwell, true)) << static_cast<int>(desire);
	}
}

// A problem of one of the two creatures is enough
TEST(CreatureActivity, TheFactsOfACreatureTellWhetherOneOfTheTwoHasAProblemOfTheBody)
{
	namespace components = ecs::components;
	ecs::Registry registry;
	const auto make = [&registry] {
		const auto entity = registry.Create();
		registry.Assign<components::Creature>(entity);
		registry.Assign<components::CreatureNeeds>(entity);
		return entity;
	};
	const auto creature = make();
	const auto other = make();
	const creature_mind_tables::Tables tables;
	const auto problem = [&] {
		return ecs::systems::mind_detail::WholeFactsOf(registry, creature, other, Whole::Creature, tables, false).bodyProblem;
	};
	const auto setLife = [&registry](entt::entity entity, float life) {
		auto& needs = registry.Get<components::CreatureNeeds>(entity).needs;
		needs.life = life;
		needs.energy = 1.0f;
		needs.exhaustion = 0.0f;
	};
	setLife(creature, 1.0f);
	setLife(other, 1.0f);
	EXPECT_FALSE(problem());
	setLife(other, 0.0f);
	EXPECT_TRUE(problem());
	setLife(other, 1.0f);
	setLife(creature, 0.0f);
	EXPECT_TRUE(problem());
}

// The rule of Creature Isle is only for compassion. The other desires about a town also take an uninhabitable town.
TEST(CreatureActivity, TheOtherDesiresTakeAnUninhabitableTownInBothGames)
{
	for (const auto game : {edition::Edition::Base, edition::Edition::CreatureIsle})
	{
		const auto towns = CompassionTownsOf(game);
		EXPECT_TRUE(CanBeAbout(Desire::Impress, {.kind = Whole::Town, .uninhabitable = true}, false, towns));
		EXPECT_TRUE(CanBeAbout(Desire::Anger, {.kind = Whole::Town, .uninhabitable = true}, false, towns));
	}
}

// The creature reads from the town whether people can live there
TEST(CreatureActivity, TheFactsOfATownTellWhetherPeopleCanLiveThere)
{
	namespace components = ecs::components;
	ecs::Registry registry;
	const auto creature = registry.Create();
	registry.Assign<components::Creature>(creature);
	const auto town = registry.Create();
	registry.Assign<components::Town>(town);
	const creature_mind_tables::Tables tables;
	for (const bool uninhabitable : {false, true})
	{
		registry.Get<components::Town>(town).uninhabitable = uninhabitable;
		const auto facts = ecs::systems::mind_detail::WholeFactsOf(registry, creature, town, Whole::Town, tables, false);
		EXPECT_EQ(facts.uninhabitable, uninhabitable);
	}
}

// Compassion for a town gives actions; compassion for a creature gives none
TEST(CreatureActivity, OnlyCompassionForATownGivesActions)
{
	EXPECT_TRUE(CompassionHasActions(Whole::Town));
	EXPECT_FALSE(CompassionHasActions(Whole::Creature));
}

// To impress, it acts on a villager that does not dance
TEST(CreatureActivity, ToImpressItActsOnAVillagerThatDoesNotDance)
{
	EXPECT_TRUE(ThingSuits(Desire::Impress, {.kind = Thing::Villager}));
	EXPECT_FALSE(ThingSuits(Desire::Impress, {.kind = Thing::Villager, .dancing = true}));
	EXPECT_FALSE(ThingSuits(Desire::Impress, {.kind = Thing::Building}));
	EXPECT_FALSE(ThingSuits(Desire::Impress, {.kind = Thing::Villager, .canActOn = false}));
	// A totem statue can be impressed, while its data lets a creature act on it
	EXPECT_TRUE(ThingSuits(Desire::Impress, {.kind = Thing::TotemStatue}));
	EXPECT_FALSE(ThingSuits(Desire::Impress, {.kind = Thing::TotemStatue, .canActOn = false}));
	EXPECT_TRUE(ThingSuits(Desire::Compassion, {.kind = Thing::TotemStatue}));
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::TotemStatue, .attackable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::TotemStatue}));
}

// For anger, it acts on what its data lets a creature attack, and on every tree
TEST(CreatureActivity, ForAngerItActsOnWhatItCanAttack)
{
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::Villager, .attackable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Villager}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Villager, .attackable = true, .dead = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Animal, .attackable = true, .dead = true}));
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::Tree}));
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::Building, .attackable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Building}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Tree, .canActOn = false}));
}

// For compassion, it acts on a villager that a hand can pick up, or on any other object
TEST(CreatureActivity, ForCompassionItActsOnVillagersAndBuildings)
{
	EXPECT_TRUE(ThingSuits(Desire::Compassion, {.kind = Thing::Villager}));
	EXPECT_FALSE(ThingSuits(Desire::Compassion, {.kind = Thing::Villager, .pickable = false}));
	EXPECT_TRUE(ThingSuits(Desire::Compassion, {.kind = Thing::Building}));
	EXPECT_TRUE(ThingSuits(Desire::Compassion, {.kind = Thing::Animal}));
	EXPECT_FALSE(ThingSuits(Desire::Compassion, {.kind = Thing::Spell}));
}

// A plain object, such as a town's desire flag, suits a desire as any object does: by the data of the object, and never
// for rest, fear or friends
TEST(CreatureActivity, APlainObjectSuitsTheDesiresThatAnyObjectSuits)
{
	// The data of the prayer site: a creature can act on it and examine it, but not attack it or play with it
	const ThingFacts flag {.kind = Thing::PlainObject, .inspectable = true};
	EXPECT_TRUE(ThingSuits(Desire::Compassion, flag));
	EXPECT_TRUE(ThingSuits(Desire::Hunger, flag));
	EXPECT_TRUE(ThingSuits(Desire::Curiosity, flag));
	EXPECT_FALSE(ThingSuits(Desire::Anger, flag));
	EXPECT_FALSE(ThingSuits(Desire::Play, flag));
	EXPECT_FALSE(ThingSuits(Desire::Impress, flag));
	EXPECT_FALSE(ThingSuits(Desire::Fear, flag));
	EXPECT_FALSE(ThingSuits(Desire::Tiredness, flag));
	EXPECT_FALSE(ThingSuits(Desire::Rest, flag));
	EXPECT_FALSE(ThingSuits(Desire::BringStuffHome, flag));
	EXPECT_FALSE(ThingSuits(Desire::BeFriends, flag));
	EXPECT_FALSE(ThingSuits(Desire::GetHigh, flag));
	// It takes poo only when it is taller than the tallest thing a creature does not poo on
	EXPECT_FALSE(ThingSuits(Desire::Poo, flag));
	EXPECT_TRUE(ThingSuits(Desire::Poo, {.kind = Thing::PlainObject, .height = k_TallestThingNotToPooOn + 0.5f}));
	// Other data can let a creature attack it or play with it
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::PlainObject, .attackable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::PlainObject, .attackable = true, .itself = true}));
	EXPECT_TRUE(ThingSuits(Desire::Play, {.kind = Thing::PlainObject, .playable = true}));
	// Data that does not let a creature act on it refuses every desire
	EXPECT_FALSE(ThingSuits(Desire::Compassion, {.kind = Thing::PlainObject, .canActOn = false}));
	EXPECT_FALSE(ThingSuits(Desire::Hunger, {.kind = Thing::PlainObject, .canActOn = false}));
	// Anything else that is not an object suits none of the desires that need an object
	EXPECT_FALSE(ThingSuits(Desire::Compassion, {.kind = Thing::Other}));
	EXPECT_FALSE(ThingSuits(Desire::Curiosity, {.kind = Thing::Other, .inspectable = true}));
}

// To get high, it acts only on a magic mushroom
TEST(CreatureActivity, ToGetHighItActsOnlyOnAMagicMushroom)
{
	EXPECT_TRUE(ThingSuits(Desire::GetHigh, {.kind = Thing::Building, .mushroom = true}));
	EXPECT_TRUE(ThingSuits(Desire::GetHigh, {.kind = Thing::MobileObject, .mushroom = true}));
	EXPECT_FALSE(ThingSuits(Desire::GetHigh, {.kind = Thing::Villager}));
	EXPECT_FALSE(ThingSuits(Desire::GetHigh, {.kind = Thing::Animal}));
	EXPECT_FALSE(ThingSuits(Desire::GetHigh, {.kind = Thing::Rock}));
	EXPECT_FALSE(ThingSuits(Desire::GetHigh, {.kind = Thing::MobileObject}));
	EXPECT_FALSE(ThingSuits(Desire::GetHigh, {.kind = Thing::Building, .canActOn = false, .mushroom = true}));
}

// For anger, a rock always suits, a creature that is itself or a friend does not
TEST(CreatureActivity, ForAngerARockSuitsAndAFriendDoesNot)
{
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::Rock}));
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::Creature, .attackable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Creature, .attackable = true, .itself = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Creature, .attackable = true, .friendOfCreature = true}));
	EXPECT_TRUE(ThingSuits(Desire::Anger, {.kind = Thing::MobileObject, .attackable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Anger, {.kind = Thing::Spell, .attackable = true}));
}

// It plays with what lies about, statics, rocks, trees and creatures, and with living things whose data allows it
TEST(CreatureActivity, ItPlaysWithThingsThatLieAboutAndWithLivingThingsWhoseDataAllowsIt)
{
	EXPECT_TRUE(ThingSuits(Desire::Play, {.kind = Thing::MobileObject}));
	EXPECT_TRUE(ThingSuits(Desire::Play, {.kind = Thing::MobileStatic}));
	EXPECT_TRUE(ThingSuits(Desire::Play, {.kind = Thing::Creature}));
	EXPECT_TRUE(ThingSuits(Desire::Play, {.kind = Thing::Villager, .playable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Play, {.kind = Thing::Villager}));
	EXPECT_FALSE(ThingSuits(Desire::Play, {.kind = Thing::Animal, .playable = true, .dead = true}));
	EXPECT_FALSE(ThingSuits(Desire::Play, {.kind = Thing::Building}));
	EXPECT_FALSE(ThingSuits(Desire::Play, {.kind = Thing::Other}));
}

// Fear is of creatures, miracles and the animals that frighten
TEST(CreatureActivity, FearIsOfCreaturesMiraclesAndAnimalsThatFrighten)
{
	EXPECT_TRUE(ThingSuits(Desire::Fear, {.kind = Thing::Creature}));
	EXPECT_TRUE(ThingSuits(Desire::Fear, {.kind = Thing::Spell}));
	EXPECT_TRUE(ThingSuits(Desire::Fear, {.kind = Thing::Animal, .frightening = true}));
	EXPECT_FALSE(ThingSuits(Desire::Fear, {.kind = Thing::Animal}));
	EXPECT_FALSE(ThingSuits(Desire::Fear, {.kind = Thing::Villager}));
}

// It looks over what its data allows and is not dead
TEST(CreatureActivity, ItLooksOverWhatItsDataAllows)
{
	EXPECT_TRUE(ThingSuits(Desire::Curiosity, {.kind = Thing::Building, .inspectable = true}));
	EXPECT_FALSE(ThingSuits(Desire::Curiosity, {.kind = Thing::Building}));
	EXPECT_FALSE(ThingSuits(Desire::Curiosity, {.kind = Thing::Villager, .inspectable = true, .dead = true}));
	EXPECT_FALSE(ThingSuits(Desire::Curiosity, {.kind = Thing::Spell, .inspectable = true}));
}

// It poos only on a tall thing that does not live
TEST(CreatureActivity, ItPoosOnlyOnATallThingThatDoesNotLive)
{
	EXPECT_TRUE(ThingSuits(Desire::Poo, {.kind = Thing::Building, .height = 1.6f}));
	EXPECT_FALSE(ThingSuits(Desire::Poo, {.kind = Thing::Building, .height = k_TallestThingNotToPooOn}));
	EXPECT_FALSE(ThingSuits(Desire::Poo, {.kind = Thing::Villager, .height = 2.0f}));
}

// It rests by a creature or by a thing set into the land, but not by a field or a fish farm
TEST(CreatureActivity, ItRestsByACreatureOrAThingSetIntoTheLand)
{
	for (const auto desire : {Desire::Tiredness, Desire::Rest})
	{
		EXPECT_TRUE(ThingSuits(desire, {.kind = Thing::Creature}));
		EXPECT_TRUE(ThingSuits(desire, {.kind = Thing::Building}));
		EXPECT_TRUE(ThingSuits(desire, {.kind = Thing::Tree}));
		EXPECT_FALSE(ThingSuits(desire, {.kind = Thing::Field}));
		EXPECT_FALSE(ThingSuits(desire, {.kind = Thing::FishFarm}));
		EXPECT_FALSE(ThingSuits(desire, {.kind = Thing::MobileObject}));
		EXPECT_FALSE(ThingSuits(desire, {.kind = Thing::Villager}));
	}
}

// It brings home what it can pick up, and the desires about other creatures act only on creatures
TEST(CreatureActivity, ItBringsHomeWhatItCanPickUpAndBefriendsOnlyCreatures)
{
	EXPECT_TRUE(ThingSuits(Desire::BringStuffHome, {.kind = Thing::MobileObject, .creatureCanPickUp = true}));
	EXPECT_FALSE(ThingSuits(Desire::BringStuffHome, {.kind = Thing::MobileObject}));
	EXPECT_TRUE(ThingSuits(Desire::BeFriends, {.kind = Thing::Creature}));
	EXPECT_FALSE(ThingSuits(Desire::MissFriend, {.kind = Thing::Villager}));
	// A desire without a rule of its own acts on any thing that lets a creature act on it
	EXPECT_TRUE(ThingSuits(Desire::Hunger, {.kind = Thing::Villager}));
	EXPECT_FALSE(ThingSuits(Desire::Hunger, {.kind = Thing::Villager, .canActOn = false}));
}

// The first of the most useful wins, and nothing that is worth nothing
TEST(CreatureActivity, TheFirstOfTheMostUsefulWins)
{
	EXPECT_EQ(MostUseful(std::array {0.2f, 0.5f, 0.5f, 0.1f}), 1u);
	EXPECT_EQ(MostUseful(std::array {0.0f, 0.0f}), std::nullopt);
	EXPECT_EQ(MostUseful(std::array<float, 0> {}), std::nullopt);
}

// Anger counts what it acts on; every other desire counts the default
TEST(CreatureActivity, OnlyAngerCountsThePartItActsOn)
{
	EXPECT_FLOAT_EQ(ActedOnUsefulness(Desire::Anger, 0.4f), 0.4f);
	EXPECT_FLOAT_EQ(ActedOnUsefulness(Desire::Impress, 0.4f), creature_planner::k_DefaultUsefulness);
	EXPECT_FLOAT_EQ(ActedOnUsefulness(Desire::BeFriends, 0.4f), creature_planner::k_DefaultUsefulness);
}

// "CREATURE_FORCE_FRIENDS true Gremlin Ogre": each creature goes in the list of the other, once
TEST(CreatureActivity, AScriptMakesTwoCreaturesFriendsBothWays)
{
	std::vector<uint32_t> ofGremlin;
	std::vector<uint32_t> ofOgre;
	EXPECT_FALSE(creature_activity::AreFriends(ofGremlin, 3, ofOgre, 7));
	creature_activity::MakeFriends(ofGremlin, 3, ofOgre, 7);
	creature_activity::MakeFriends(ofOgre, 7, ofGremlin, 3);
	EXPECT_EQ(ofGremlin, std::vector<uint32_t> {7});
	EXPECT_EQ(ofOgre, std::vector<uint32_t> {3});
	EXPECT_TRUE(creature_activity::AreFriends(ofGremlin, 3, ofOgre, 7));
	EXPECT_TRUE(creature_activity::AreFriends(ofOgre, 7, ofGremlin, 3));
	// Either list is enough
	EXPECT_TRUE(creature_activity::AreFriends({}, 3, ofOgre, 7));
	EXPECT_FALSE(creature_activity::AreFriends(ofGremlin, 3, {}, 9));
}

TEST(CreatureActivity, InCreatureIsleATykeWithNoScriptCannotAttackACreatureThatAScriptControls)
{
	EXPECT_FALSE(creature_activity::TykeMayAttack(true, false, true));
	EXPECT_TRUE(creature_activity::TykeMayAttack(true, true, true));
	EXPECT_TRUE(creature_activity::TykeMayAttack(true, false, false));
	// A creature that is not a tyke, as each creature of the base game
	EXPECT_TRUE(creature_activity::TykeMayAttack(false, false, true));
}

// In Creature Isle, a tyke that stops following its master leaves the list of the master, and the master leaves its list
TEST(CreatureActivity, TwoCreaturesStopBeingFriendsBothWays)
{
	std::vector<uint32_t> ofTyke {4, 9};
	std::vector<uint32_t> ofMaster {5, 2};
	creature_activity::EndFriends(ofTyke, 2, ofMaster, 9);
	EXPECT_EQ(ofTyke, std::vector<uint32_t> {4});
	EXPECT_EQ(ofMaster, std::vector<uint32_t> {5});
	EXPECT_FALSE(creature_activity::AreFriends(ofTyke, 2, ofMaster, 9));
	// The other friends stay, and two creatures that are not friends do not change
	creature_activity::EndFriends(ofTyke, 2, ofMaster, 9);
	EXPECT_EQ(ofTyke, std::vector<uint32_t> {4});
	EXPECT_EQ(ofMaster, std::vector<uint32_t> {5});
}

TEST(CreatureActivity, TheKindAndTheFactsThatADesireReadsGiveTheSameAnswer)
{
	for (size_t d = 0; d < creature_desires::k_DesireCount; ++d)
	{
		const auto desire = static_cast<Desire>(d);
		const auto read = FactsReadBy(desire);
		for (auto k = static_cast<uint8_t>(Thing::Villager); k <= static_cast<uint8_t>(Thing::Other); ++k)
		{
			const auto kind = static_cast<Thing>(k);
			const bool maySuit = KindMaySuit(desire, kind);
			// Each set of the twelve flags, with a low height and with a tall height
			for (uint32_t bits = 0; bits < (1u << 13); ++bits)
			{
				const auto bit = [bits](uint32_t n) { return (bits & (1u << n)) != 0; };
				const ThingFacts facts {
				    .kind = kind,
				    .canActOn = bit(0),
				    .attackable = bit(1),
				    .playable = bit(2),
				    .inspectable = bit(3),
				    .dead = bit(4),
				    .dancing = bit(5),
				    .pickable = bit(6),
				    .itself = bit(7),
				    .friendOfCreature = bit(8),
				    .frightening = bit(9),
				    .mushroom = bit(10),
				    .height = bit(11) ? 2.0f : 0.0f,
				    .creatureCanPickUp = bit(12),
				};
				const bool suits = ThingSuits(desire, facts);
				if (!maySuit)
				{
					ASSERT_FALSE(suits) << d << " " << static_cast<int>(k) << " " << bits;
				}
				auto readOnly = facts;
				if (!read.living)
				{
					readOnly.dead = false;
					readOnly.dancing = false;
					readOnly.pickable = true;
					readOnly.friendOfCreature = false;
					readOnly.frightening = false;
				}
				if (!read.mushroom)
				{
					readOnly.mushroom = false;
				}
				ASSERT_EQ(ThingSuits(desire, readOnly), suits) << d << " " << static_cast<int>(k) << " " << bits;
			}
		}
	}
}

TEST(CreatureActivity, ScriptsSeeTheActionOfThePlanCarriedOutElseOfTheLastPlan)
{
	creature_planner::PlannerState state;
	EXPECT_EQ(creature_planner::ActionInView(state), 0U);
	state.lastAction = 12;
	EXPECT_EQ(creature_planner::ActionInView(state), 12U);
	state.current = creature_planner::Plan {.action = 40};
	EXPECT_EQ(creature_planner::ActionInView(state), 40U);
}
