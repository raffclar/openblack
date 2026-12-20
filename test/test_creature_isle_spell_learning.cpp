/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>
#include <cstring>

#include <array>
#include <memory>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "Creature/CreatureGiving.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureWatching.h"
#include "Gestures/MiracleSelection.h"
#include "InfoConstants.h"

using namespace openblack;

namespace
{
constexpr uint32_t k_Compassion = 1;
/// The cast actions of Thirsty and Itchy. The rows of Anti-Spell and Fast in the info file of Creature Isle name them.
constexpr uint32_t k_CastThirsty = 119;
constexpr uint32_t k_CastItchy = 120;

/// The rows of the two added miracles, as the info file of Creature Isle has them
void AddTheMiraclesOfTheIsle(InfoConstants& info)
{
	const auto fill = [](CreatureMagicActionKnownAboutEntry& row, std::string_view name, uint32_t action) {
		std::memcpy(row.name.data(), name.data(), name.size());
		row.desire = k_Compassion;
		row.timesToSee = 15;
		row.minPhase = 8;
		row.teachable = 0;
		row.action = action;
		row.energyShare = 0.3f;
	};
	fill(info.moreCreatureMagicActionKnownAboutEntry.at(0), "CreatureSpell17", k_CastThirsty);
	fill(info.moreCreatureMagicActionKnownAboutEntry.at(1), "CreatureSpell18", k_CastItchy);
	info.moreMagicTypes = 2;
}

bool AllValid(SpellSeedType /*seed*/)
{
	return true;
}
} // namespace

TEST(CreatureIsleSpellLearning, TheBaseGameKeepsItsFortyTwoMiracles)
{
	auto info = std::make_unique<InfoConstants>();
	const auto tables = creature_mind_tables::Build(*info);
	EXPECT_EQ(tables.miracles.size(), 42u);
	EXPECT_EQ(creature_watching::StartKnowledge(tables.skills, tables.miracles).miraclesSeen.size(), 42u);
}

TEST(CreatureIsleSpellLearning, TheCreatureCanLearnTheTwoAddedMiracles)
{
	auto info = std::make_unique<InfoConstants>();
	AddTheMiraclesOfTheIsle(*info);
	const auto tables = creature_mind_tables::Build(*info);
	ASSERT_EQ(tables.miracles.size(), 44u);
	const auto& antiSpell = tables.miracles.at(static_cast<size_t>(MagicType::CreatureSpellAntiSpell));
	const auto& fast = tables.miracles.at(static_cast<size_t>(MagicType::CreatureSpellFast));
	EXPECT_EQ(antiSpell.name, "CreatureSpell17");
	EXPECT_EQ(fast.name, "CreatureSpell18");
	EXPECT_EQ(fast.timesToSee, 15u);
	EXPECT_EQ(fast.minPhase, 8u);
	EXPECT_EQ(fast.desire, k_Compassion);
	// No computer player teaches them
	EXPECT_FALSE(antiSpell.teachable);
	EXPECT_FALSE(fast.teachable);

	// The creature counts its sightings of all 44 miracles, as the original Creature Isle does
	const auto knowledge = creature_watching::StartKnowledge(tables.skills, tables.miracles);
	EXPECT_EQ(knowledge.miraclesSeen.size(), 44u);
	EXPECT_EQ(knowledge.miraclesKnown.size(), 44u);
}

TEST(CreatureIsleSpellLearning, AGlobeOfAnAddedMiracleIsCastOnTheCreatureItself)
{
	auto info = std::make_unique<InfoConstants>();
	AddTheMiraclesOfTheIsle(*info);
	const auto tables = creature_mind_tables::Build(*info);
	for (const auto type : {MagicType::CreatureSpellAntiSpell, MagicType::CreatureSpellFast})
	{
		const auto desire = tables.miracles.at(static_cast<size_t>(type)).desire;
		// A young creature does not cast a globe
		EXPECT_FALSE(creature_giving::CastGlobe(creature_giving::k_GlobeCastPhase - 1, type, desire).has_value());
		const auto cast = creature_giving::CastGlobe(creature_giving::k_GlobeCastPhase, type, desire);
		ASSERT_TRUE(cast.has_value());
		EXPECT_EQ(cast->desire, k_Compassion);
		EXPECT_EQ(cast->action, creature_giving::k_CastGlobeCompassionate);
		EXPECT_EQ(cast->target, creature_giving::GlobeTarget::Itself);
	}
}

TEST(CreatureIsleSpellLearning, ACopyOfAnAddedMiracleTakesTheActionOfItsRow)
{
	// The rows of the info file of Creature Isle name the cast actions of Thirsty and Itchy. The copy keeps them.
	auto info = std::make_unique<InfoConstants>();
	AddTheMiraclesOfTheIsle(*info);
	const auto tables = creature_mind_tables::Build(*info);
	const creature_watching::MimicRule rule {};
	const auto antiSpell =
	    creature_watching::CopyActionsOf(rule, creature_watching::k_DamageWithMagicDeed,
	                                     static_cast<uint32_t>(MagicType::CreatureSpellAntiSpell), tables.miracles);
	const auto fast = creature_watching::CopyActionsOf(rule, creature_watching::k_DamageWithMagicDeed,
	                                                   static_cast<uint32_t>(MagicType::CreatureSpellFast), tables.miracles);
	EXPECT_EQ(antiSpell, std::vector<uint32_t>(creature_watching::k_CopySlots, k_CastThirsty));
	EXPECT_EQ(fast, std::vector<uint32_t>(creature_watching::k_CopySlots, k_CastItchy));
}

TEST(CreatureIsleSpellLearning, TheSelectionOffersTheTwoAddedSeeds)
{
	// Anti-Spell has the chain of Compassion, and Fast has the chain of Angry
	const std::array<gesture::SelectionOffer, 2> offers {
	    gesture::SelectionOffer {.seed = SpellSeedType::CreatureSpellAntiSpell,
	                             .chain = {GestureType::InverseSpiral, GestureType::Heart, GestureType::None}},
	    gesture::SelectionOffer {.seed = SpellSeedType::CreatureSpellFast,
	                             .chain = {GestureType::InverseSpiral, GestureType::VerticalScribble, GestureType::None}},
	};
	gesture::MiracleSelection selection;
	ASSERT_TRUE(selection.Open(GestureType::InverseSpiral, offers));
	const auto outcome = selection.Recognised(GestureType::VerticalScribble, AllValid);
	EXPECT_EQ(outcome.kind, gesture::MiracleSelection::Outcome::Kind::Chosen);
	EXPECT_EQ(outcome.seed, SpellSeedType::CreatureSpellFast);
}

TEST(CreatureIsleSpellLearning, TheOlderSeedWinsWhenTwoSeedsHaveTheSameChain)
{
	// The original Creature Isle reads the seeds in their order and takes the first seed that matches. With the icons of
	// Compassion and Anti-Spell, the heart gives Compassion. With the icons of Angry and Fast, the scribble gives Angry.
	const std::array<gesture::SelectionOffer, 4> offers {
	    gesture::SelectionOffer {.seed = SpellSeedType::CreatureSpellAntiSpell,
	                             .chain = {GestureType::InverseSpiral, GestureType::Heart, GestureType::None}},
	    gesture::SelectionOffer {.seed = SpellSeedType::CreatureSpellFast,
	                             .chain = {GestureType::InverseSpiral, GestureType::VerticalScribble, GestureType::None}},
	    gesture::SelectionOffer {.seed = SpellSeedType::CreatureSpellCompassion,
	                             .chain = {GestureType::InverseSpiral, GestureType::Heart, GestureType::None}},
	    gesture::SelectionOffer {.seed = SpellSeedType::CreatureSpellAngry,
	                             .chain = {GestureType::InverseSpiral, GestureType::VerticalScribble, GestureType::None}},
	};
	gesture::MiracleSelection selection;
	ASSERT_TRUE(selection.Open(GestureType::InverseSpiral, offers));
	EXPECT_EQ(selection.Recognised(GestureType::Heart, AllValid).seed, SpellSeedType::CreatureSpellCompassion);
	ASSERT_TRUE(selection.Open(GestureType::InverseSpiral, offers));
	EXPECT_EQ(selection.Recognised(GestureType::VerticalScribble, AllValid).seed, SpellSeedType::CreatureSpellAngry);
}
