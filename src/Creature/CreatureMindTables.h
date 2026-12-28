/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureTownCompassion.h"
#include "Creature/CreatureWatching.h"

namespace openblack
{
namespace v120
{
struct CreatureActionInfo;
} // namespace v120
using CreatureActionInfo = v120::CreatureActionInfo;
struct InfoConstants;
} // namespace openblack

/// The game's tables for a creature's mind, taken from info.dat into plain values: the actions and what they do to
/// desires, which actions satisfy each desire, how feedback changes each desire, how desires depend on one another,
/// what each desire's decision trees may test, and the skills, miracles and player's deeds a creature can learn from.
namespace openblack::creature_mind_tables
{
using creature_desires::k_DesireCount;

struct ActionInfo
{
	std::string name;
	/// The desire the action serves, and what the desire is multiplied by once it is done
	uint32_t desire {0};
	float desireMultiplier {1.0f};
	/// Whether that applies however the action came about
	bool alwaysApplies {false};
	/// How many seconds after it finishes the action can still be learnt from, and whether it can be at all
	float learningWindowSeconds {0.0f};
	bool learnable {false};
	/// Stroked while holding something during it, the creature learns to eat what it holds
	bool eatWhenStroked {false};
	/// The action acts on a thing, and it never acts on the thing that the creature holds
	bool actsOnThing {false};
	bool notOnWhatItHolds {false};
	/// While the creature does the action, each new sweep of its eyes can tell its beliefs where the things of its plan
	/// are now (see creature_object_beliefs::TellsWhereNow)
	bool refreshesTargetsInSight {false};
	/// The desire that another creature takes the action to show
	uint32_t shownDesire {0};
	/// When the action ends well on another creature, how much nicer the creature finds the other creature
	float creatureNicenessChange {0.0f};
	/// The opinion of the action that a new creature starts with
	float startingOpinion {0.0f};
	/// Done to its end, the action gives the creature full life and the temperature of the climate where it is
	bool fullRecovery {false};
	/// In Creature Isle, the deed that a tyke copies when its master completes the action, by its row in the list of
	/// deeds. The value after the last row means no deed. The base game has the value but does not use it.
	uint32_t deed {46};
	/// What the creature must know to choose it
	creature_watching::ActionNeeds needs;
};

struct DesireTexts
{
	/// As in "desire to impress", "am trying to impress", "am impressing"
	std::string desire;
	std::string trying;
	std::string doing;
};

struct Tables
{
	std::vector<ActionInfo> actions;
	/// The actions that satisfy each desire, in the order of the list of the desire. An action can be in a list more than
	/// once.
	std::array<std::vector<uint32_t>, k_DesireCount> desireActions {};
	/// The actions a creature's compassion for a town may take for each of the town's desires
	creature_town_compassion::DesireActions townActions {};
	creature_learning::AllDesireRules rules {};
	creature_learning::Dependencies dependencies {};
	/// How a desire lesson moves each kind of source's threshold
	creature_learning::AllThresholdBounds thresholdBounds {};
	std::array<std::vector<creature_tree::Attribute>, k_DesireCount> attributes {};
	/// The ranges of the attributes and the meaning of the fifth attribute, by the game that runs
	creature_tree::AttributeRules attributeRules {};
	/// What the creature learns from the work of a villager, by the game that runs
	creature_watching::VillagerLessonRules villagerLessons {};
	std::array<DesireTexts, k_DesireCount> texts {};
	std::vector<creature_watching::SkillRule> skills;
	std::vector<creature_watching::MiracleRule> miracles;
	std::vector<creature_watching::MimicRule> mimics;
};

/// The tables of the info. The extra actions come after the actions of the info struct, in the order of the file. Creature
/// Isle has extra actions, and its town table names some of them. The base game has none.
[[nodiscard]] Tables Build(const InfoConstants& info, std::span<const CreatureActionInfo> extraActions = {});
/// An action's row by its name
[[nodiscard]] std::optional<uint32_t> FindAction(const Tables& tables, std::string_view name);
/// The opinion of each action that a new creature starts with
[[nodiscard]] std::vector<float> StartingOpinions(const Tables& tables);

/// How many more times than usual each species must see a miracle to learn it, by its row in the creature tables
[[nodiscard]] float MiracleMultiplier(size_t speciesRow);

} // namespace openblack::creature_mind_tables
