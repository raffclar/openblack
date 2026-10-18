/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <map>
#include <optional>
#include <ranges>
#include <set>
#include <string>
#include <string_view>
#include <tuple>
#include <utility>
#include <variant>
#include <vector>

#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <gtest/gtest.h>

#include "3D/FlatLand.h"
#include "Creature/CreatureFeedback.h"
#include "Creature/CreatureFight.h"
#include "Creature/CreatureLayers.h"
#include "Debug/TestbedDispenserGrid.h"
#include "Debug/TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
constexpr float k_Epsilon = 1e-4f;

Command Wait(size_t creature, float delay, bool untilFree)
{
	return {.kind = Command::Kind::Stop, .creature = creature, .delaySeconds = delay, .waitUntilFree = untilFree};
}

const auto k_AlwaysFree = [](const Command& /*command*/) { return true; };
} // namespace

TEST(TestbedScenarios, IdsAreUniqueAndFindable)
{
	std::set<std::string_view> ids;
	for (const auto& scenario : All())
	{
		EXPECT_TRUE(ids.insert(scenario.id).second) << "Duplicate id " << scenario.id;
		EXPECT_EQ(Find(scenario.id), &scenario);
	}
	EXPECT_EQ(Find("no.such.scenario"), nullptr);
}

TEST(TestbedScenarios, AServerGivesTheCommandsThatTheGameGaveBeforeATurn)
{
	GivesFollower gives(
	    {{.turn = 5, .command = 2}, {.turn = 5, .command = 3}, {.turn = 9, .command = 0}, {.turn = 9, .command = 12}});
	EXPECT_TRUE(gives.DueAt(4, 4).empty());
	EXPECT_EQ(gives.DueAt(5, 4), (std::vector<size_t> {2, 3}));
	EXPECT_TRUE(gives.DueAt(6, 4).empty());
	// A place that the scenario does not have is left out
	EXPECT_EQ(gives.DueAt(9, 4), (std::vector<size_t> {0}));
	EXPECT_EQ(gives.Left(), 0);
}

TEST(TestbedScenarios, AServerGivesTheCommandOfALandLoadOneTime)
{
	// The command at turn 10 loads a land, and the turn count starts again. The game gave a command at turn 10 of the
	// next land too.
	GivesFollower gives({{.turn = 10, .command = 0}, {.turn = 10, .command = 1, .land = 1}});
	for (uint32_t turn = 1; turn <= 10; ++turn)
	{
		EXPECT_EQ(gives.DueAt(turn, 2), turn == 10 ? std::vector<size_t> {0} : std::vector<size_t> {});
	}
	std::vector<size_t> afterLoad;
	for (uint32_t loads = 0; loads < 3; ++loads)
	{
		for (uint32_t turn = 1; turn <= 20; ++turn)
		{
			std::ranges::copy(gives.DueAt(turn, 2), std::back_inserter(afterLoad));
		}
	}
	EXPECT_EQ(afterLoad, (std::vector<size_t> {1}));
	EXPECT_EQ(gives.Left(), 0);
}

TEST(TestbedScenarios, AServerGivesNoCommandOfATurnThatWent)
{
	// The server gave no commands before turn 5, so the command of turn 5 does not stop the command of turn 7
	GivesFollower gives({{.turn = 5, .command = 0}, {.turn = 7, .command = 1}});
	EXPECT_TRUE(gives.DueAt(6, 2).empty());
	EXPECT_EQ(gives.DueAt(7, 2), (std::vector<size_t> {1}));
	EXPECT_EQ(gives.Left(), 0);
}

TEST(TestbedScenarios, AServerThatDoesNotLoadGivesNoCommandOfALaterLand)
{
	// The game loaded a saved world at turn 6. The server keeps no saves, so it plays on with no load.
	GivesFollower gives({{.turn = 6, .command = 0}, {.turn = 8, .command = 1, .land = 1}});
	std::vector<size_t> given;
	for (uint32_t turn = 1; turn <= 20; ++turn)
	{
		std::ranges::copy(gives.DueAt(turn, 2), std::back_inserter(given));
	}
	EXPECT_EQ(given, (std::vector<size_t> {0}));
	EXPECT_EQ(gives.Left(), 1);
}

TEST(TestbedScenarios, EveryFacetHasScenarios)
{
	std::array<size_t, k_FacetCount> counts {};
	for (const auto& scenario : All())
	{
		++counts.at(static_cast<size_t>(scenario.facet));
	}
	for (size_t i = 0; i < k_FacetCount; ++i)
	{
		EXPECT_GT(counts.at(i), 0u) << "No scenario shows " << Name(static_cast<Facet>(i));
		EXPECT_FALSE(Name(static_cast<Facet>(i)).empty());
	}
}

TEST(TestbedScenarios, ACheckThatACreatureGetsToAPointStopsItsMind)
{
	// A mind that thinks starts its own plans and sends the creature to other places. Thus a check of where a command
	// sends a creature is correct only when the mind of that creature does not think.
	size_t found = 0;
	for (const auto& scenario : All())
	{
		for (const auto& check : scenario.checks)
		{
			if (check.quantity != checks::Quantity::CreatureDistance)
			{
				continue;
			}
			++found;
			ASSERT_LT(check.index, scenario.creatures.size()) << scenario.id;
			EXPECT_TRUE(scenario.creatures[check.index].pauseMind) << scenario.id << ": " << check.label;
		}
	}
	EXPECT_GE(found, 1U);
}

TEST(TestbedScenarios, EveryScenarioIsWellFormed)
{
	for (const auto& scenario : All())
	{
		const auto problems = Problems(scenario);
		std::string all;
		for (const auto& problem : problems)
		{
			all += problem + "\n";
		}
		EXPECT_TRUE(problems.empty()) << scenario.id << ":\n" << all;
		// Ids name their facet, so the list and the command line agree
		EXPECT_EQ(scenario.id.find('.'), scenario.id.find_first_of('.'));
		EXPECT_NE(scenario.id.find('.'), std::string_view::npos) << scenario.id;
	}
}

TEST(TestbedScenarios, CoversTheCreatureFeatures)
{
	// The scenarios asked for by name, which later work must keep
	for (const auto* id : {"idle.fidget",
	                       "idle.hang_around",
	                       "expressions.desire_emotes",
	                       "expressions.faces_gestures",
	                       "senses.watch_walker",
	                       "needs.thirst",
	                       "needs.hunger",
	                       "needs.starving",
	                       "needs.sleep_day",
	                       "needs.sleep_night",
	                       "needs.sleep_night_length",
	                       "needs.poo",
	                       "needs.puke",
	                       "needs.exhaustion",
	                       "needs.cold",
	                       "growth.timelapse",
	                       "growth.morph_lineup",
	                       "appearance.alignment_skins",
	                       "growth.species_parade",
	                       "appearance.tattoos_wounds",
	                       "appearance.eyes",
	                       "light.shadows",
	                       "light.reflections",
	                       "light.rain_splashes",
	                       "light.rain_splashes_night",
	                       "light.sky_dawn",
	                       "light.snow_close",
	                       "light.snow_repaint_lay",
	                       "light.snow_repaint_melt",
	                       "light.coarse_edges_snow",
	                       "light.coarse_first_paint",
	                       "light.coarse_far_ring",
	                       "light.coarse_repaint_on_use",
	                       "light.moving_tree_shadow_over_baked",
	                       "movement.course",
	                       "movement.route_obstacles",
	                       "movement.footstep_dust",
	                       "movement.footstep_dust_snow",
	                       "movement.trampling",
	                       "footprints.trail",
	                       "footprints.april_fools",
	                       "audio.surfaces",
	                       "audio.voices"})
	{
		EXPECT_NE(Find(id), nullptr) << id;
	}
	// Every species of the base game in the parade
	const auto* parade = Find("growth.species_parade");
	ASSERT_NE(parade, nullptr);
	std::set<CreatureType> species;
	for (const auto& creature : parade->creatures)
	{
		species.insert(creature.species);
	}
	EXPECT_EQ(species.size(), openblack::k_BaseCreatureSpeciesCount);
	// Thirst needs water to find: the testbed's lake within the creature's search for it, 30 cells round it
	const auto lake = flat_land::k_LakeCentre - flat_land::k_MapMiddle;
	const auto* thirst = Find("needs.thirst");
	ASSERT_NE(thirst, nullptr);
	ASSERT_FALSE(thirst->creatures.empty());
	EXPECT_LT(glm::distance(thirst->creatures.front().offset, lake) - flat_land::k_LakeHalfExtent.y, 300.0f);
	EXPECT_NE(Find("light.reflections"), nullptr);
	EXPECT_NE(Find("movement.lake"), nullptr);
}

TEST(TestbedScenarios, NothingStartsOnTheLakesOpenWater)
{
	const auto lake = flat_land::k_LakeCentre - flat_land::k_MapMiddle;
	const auto onOpenWater = [lake](glm::vec2 offset) {
		const auto from = glm::abs(offset - lake);
		return from.x < flat_land::k_LakeHalfExtent.x && from.y < flat_land::k_LakeHalfExtent.y;
	};
	for (const auto& scenario : All())
	{
		for (const auto& creature : scenario.creatures)
		{
			EXPECT_FALSE(onOpenWater(creature.offset)) << scenario.id;
		}
		for (const auto& object : scenario.objects)
		{
			EXPECT_FALSE(onOpenWater(object.offset)) << scenario.id;
		}
		for (const auto& command : scenario.commands)
		{
			if (command.kind == Command::Kind::WalkTo || command.kind == Command::Kind::RunTo)
			{
				EXPECT_FALSE(onOpenWater(command.point)) << scenario.id;
			}
		}
	}
}

TEST(TestbedScenarios, NoVillagerStartsInTheWaterByChance)
{
	// A villager that the game makes on a cell of water starts to drown and soon dies. Only these scenarios put one in
	// the water on purpose.
	const std::set<std::string_view> inTheWater {"leash.rescue_from_water", "appearance.villager_made_on_water"};
	const auto inWater = [](glm::vec2 offset) {
		const auto at = glm::floor((flat_land::k_MapMiddle + offset) / flat_land::k_CellSize);
		const auto kind = flat_land::KindOf(static_cast<int>(at.x), static_cast<int>(at.y));
		return kind == flat_land::CellKind::OpenWater || kind == flat_land::CellKind::Shallows;
	};
	for (const auto& scenario : All())
	{
		if (scenario.environment.land != Land::Testbed || inTheWater.contains(scenario.id))
		{
			continue;
		}
		for (const auto& object : scenario.objects)
		{
			if (std::holds_alternative<VillagerInfo>(object.type))
			{
				EXPECT_FALSE(inWater(object.offset)) << scenario.id;
			}
		}
	}
}

TEST(TestbedScenarios, AVillagerOnTheLakeShallowsIsInTheWater)
{
	// The shallows run round the open water of the lake
	const auto shallows = flat_land::k_LakeCentre - flat_land::k_MapMiddle -
	                      glm::vec2(0.0f, flat_land::k_LakeHalfExtent.y + flat_land::k_CellSize * 0.5f);
	const auto at = glm::floor((flat_land::k_MapMiddle + shallows) / flat_land::k_CellSize);
	EXPECT_EQ(flat_land::KindOf(static_cast<int>(at.x), static_cast<int>(at.y)), flat_land::CellKind::Shallows);
}

TEST(TestbedScenarios, CoversObjectsTheHandAndLeashes)
{
	for (const auto* id :
	     {"objects.reach", "objects.examine", "objects.throw_put_down_toss", "objects.eat_held", "objects.knock_down_trees",
	      "objects.point", "objects.curious", "objects.playful", "objects.angry", "hand.stroke", "hand.slap",
	      "hand.status_panel", "leash.types", "leash.pull_to_hand", "leash.tied", "leash.home"})
	{
		EXPECT_NE(Find(id), nullptr) << id;
	}
	const auto commandsOf = [](std::string_view id) {
		std::set<Command::Kind> kinds;
		for (const auto& command : Find(id)->commands)
		{
			kinds.insert(command.kind);
		}
		return kinds;
	};

	// Reaching in every direction round the creature: in front, both sides and behind
	const auto* reach = Find("objects.reach");
	bool front = false;
	bool behind = false;
	bool left = false;
	bool right = false;
	for (const auto& object : reach->objects)
	{
		front = front || object.offset.y < 0.0f;
		behind = behind || object.offset.y > 0.0f;
		left = left || object.offset.x < 0.0f;
		right = right || object.offset.x > 0.0f;
	}
	EXPECT_TRUE(front && behind && left && right);
	EXPECT_TRUE(commandsOf("objects.reach").contains(Command::Kind::PutDown));

	// Every way of looking a thing over
	std::set<size_t> ways;
	for (const auto& command : Find("objects.examine")->commands)
	{
		if (command.kind == Command::Kind::Examine)
		{
			ways.insert(command.value);
		}
	}
	EXPECT_EQ(ways.size(), 4u);
	for (const auto kind : {Command::Kind::ThrowAt, Command::Kind::PutDown, Command::Kind::Discard})
	{
		EXPECT_TRUE(commandsOf("objects.throw_put_down_toss").contains(kind));
	}
	EXPECT_TRUE(commandsOf("objects.eat_held").contains(Command::Kind::EatHeld));
	EXPECT_TRUE(commandsOf("objects.knock_down_trees").contains(Command::Kind::KnockDown));
	EXPECT_TRUE(commandsOf("objects.point").contains(Command::Kind::PointAt));
	// The moods are the mind's own, with nothing told
	EXPECT_TRUE(Find("objects.curious")->commands.empty());
	EXPECT_FALSE(Find("objects.angry")->creatures.front().desires.empty());

	// Every part of the body stroked; slaps high and low, gentle and hard
	std::set<size_t> parts;
	for (const auto& command : Find("hand.stroke")->commands)
	{
		if (command.kind == Command::Kind::HandStroke)
		{
			parts.insert(command.bodyPart);
		}
	}
	EXPECT_EQ(parts.size(), creature_feedback::k_BodyPartCount);
	std::set<std::pair<bool, bool>> slaps;
	for (const auto& command : Find("hand.slap")->commands)
	{
		if (command.kind == Command::Kind::HandSlap)
		{
			slaps.insert({command.gentle, command.slapHeight < creature_feedback::k_FeetBelow});
		}
	}
	EXPECT_EQ(slaps.size(), 4u);
	EXPECT_TRUE(commandsOf("hand.slap").contains(Command::Kind::HandLetGo));

	// The status panel's creature has needs held to read off it
	const auto& worn = Find("hand.status_panel")->creatures.front();
	EXPECT_TRUE(worn.hold);
	EXPECT_TRUE(worn.needs.life.has_value() && worn.needs.energy.has_value() && worn.needs.exhaustion.has_value());

	// Every leash, tied up and kept at home
	std::set<LeashType> leashes;
	for (const auto& command : Find("leash.types")->commands)
	{
		if (command.kind == Command::Kind::PutOnLeash)
		{
			leashes.insert(command.leash);
		}
	}
	EXPECT_EQ(leashes, (std::set<LeashType> {LeashType::Evil, LeashType::Rope, LeashType::Good}));
	EXPECT_TRUE(commandsOf("leash.tied").contains(Command::Kind::TieLeash));
	EXPECT_TRUE(commandsOf("leash.tied").contains(Command::Kind::UntieLeash));
	EXPECT_TRUE(commandsOf("leash.home").contains(Command::Kind::ConfineToHome));
}

TEST(TestbedScenarios, CoversFights)
{
	const auto commandsOf = [](std::string_view id) {
		std::set<Command::Kind> kinds;
		const auto* scenario = Find(id);
		EXPECT_NE(scenario, nullptr) << id;
		if (scenario != nullptr)
		{
			for (const auto& command : scenario->commands)
			{
				kinds.insert(command.kind);
			}
		}
		return kinds;
	};
	EXPECT_TRUE(commandsOf("combat.ai_duel").contains(Command::Kind::FightAuto));
	EXPECT_TRUE(commandsOf("combat.player").contains(Command::Kind::FightBlow));
	EXPECT_TRUE(commandsOf("combat.player").contains(Command::Kind::FightStep));
	EXPECT_TRUE(commandsOf("combat.blocking").contains(Command::Kind::FightBlock));
	EXPECT_TRUE(commandsOf("combat.faint_recovery").contains(Command::Kind::KnockOut));
	EXPECT_TRUE(commandsOf("combat.leash").contains(Command::Kind::TieLeashToCreature));

	// Blows let go at once and held the full charge
	std::set<float> charges;
	for (const auto& command : Find("combat.charged")->commands)
	{
		if (command.kind == Command::Kind::FightBlow)
		{
			charges.insert(command.chargeMs);
		}
	}
	EXPECT_EQ(charges, (std::set<float> {0.0f, creature_fight::k_MaxChargeMs}));
	// The worn creature is left to rest
	EXPECT_FALSE(Find("combat.faint_recovery")->creatures.front().hold);
}

TEST(TestbedScenarios, FightCommandsAreChecked)
{
	using Kind = Command::Kind;
	Scenario scenario {
	    .id = "test.fight",
	    .name = "Fight",
	    .description = "A fight",
	    .expected = "Blows",
	    .creatures = {{.species = CreatureType::Tiger}, {.species = CreatureType::Tiger, .offset = {40.0f, 0.0f}}},
	    .commands = {{.kind = Kind::StartFight, .value = 1},
	                 {.kind = Kind::FightBlow, .value = 2, .chargeMs = 1200.0f},
	                 {.kind = Kind::FightStep, .value = 3},
	                 {.kind = Kind::TieLeashToCreature, .value = 1}},
	};
	EXPECT_TRUE(Problems(scenario).empty());
	scenario.commands = {{.kind = Kind::StartFight, .value = 0},
	                     {.kind = Kind::FightBlow, .value = 3},
	                     {.kind = Kind::FightBlow, .chargeMs = 2000.0f},
	                     {.kind = Kind::FightStep, .value = 4},
	                     {.kind = Kind::TieLeashToCreature, .value = 2}};
	EXPECT_EQ(Problems(scenario).size(), 5u);
}

TEST(TestbedScenarios, MakingFriendsNeedsAnotherCreature)
{
	using Kind = Command::Kind;
	Scenario scenario {
	    .id = "test.friends",
	    .name = "Friends",
	    .description = "Two creatures become friends",
	    .expected = "Friends",
	    .creatures = {{.species = CreatureType::Tiger}, {.species = CreatureType::Tiger, .offset = {40.0f, 0.0f}}},
	    .commands = {{.kind = Kind::MakeFriends, .value = 1}},
	};
	EXPECT_TRUE(Problems(scenario).empty());
	scenario.commands = {{.kind = Kind::MakeFriends, .value = 0}, {.kind = Kind::MakeFriends, .value = 2}};
	EXPECT_EQ(Problems(scenario).size(), 2u);
	EXPECT_EQ(Name(Kind::MakeFriends), "make friends");
	EXPECT_TRUE(Find("mind.friends_and_dead") != nullptr);
	EXPECT_TRUE(Find("mind.hand_free_action") != nullptr);
	EXPECT_TRUE(Find("mind.hand_free_pick_up") != nullptr);
}

TEST(TestbedScenarios, EveryCommandHasAName)
{
	for (size_t i = 0; i <= static_cast<size_t>(Command::Kind::LoadGeneratedLand); ++i)
	{
		EXPECT_FALSE(Name(static_cast<Command::Kind>(i)).empty()) << i;
	}
}

TEST(TestbedScenarios, CommandsOnThingsAreChecked)
{
	using Kind = Command::Kind;
	Scenario broken {
	    .id = "broken.things",
	    .name = "Broken",
	    .description = "Broken on purpose",
	    .expected = "Every problem found",
	    .creatures = {CreatureSetup {}},
	    .objects = {{.type = FeatureInfo::FatPilarChalk}, {.type = MobileObjectInfo::Ball}},
	    .commands = {{.kind = Kind::PickUp, .object = 0},
	                 {.kind = Kind::KnockDown, .object = 0},
	                 {.kind = Kind::TieLeash, .object = 2},
	                 {.kind = Kind::Examine, .value = 4},
	                 {.kind = Kind::HandStroke, .bodyPart = creature_feedback::k_BodyPartCount},
	                 {.kind = Kind::HandSlap, .slapHeight = 2.0f},
	                 {.kind = Kind::PutOnLeash, .leash = LeashType::None},
	                 {.kind = Kind::ConfineToHome, .radius = 0.0f}},
	};
	EXPECT_EQ(Problems(broken).size(), 8u);

	// Picking up a thing, knocking it down and tying to anything are fine
	broken.commands = {{.kind = Kind::PickUp, .object = 1},
	                   {.kind = Kind::KnockDown, .object = 1},
	                   {.kind = Kind::TieLeash, .object = 0},
	                   {.kind = Kind::PutOnLeash, .leash = LeashType::Good},
	                   {.kind = Kind::ConfineToHome, .radius = 10.0f}};
	EXPECT_TRUE(Problems(broken).empty());
}

TEST(TestbedScenarios, PointerCommandsAreChecked)
{
	using Kind = Command::Kind;
	// The mouse needs no creature, but its points are on the screen and its buttons are the mouse's three
	Scenario mouse {
	    .id = "broken.mouse",
	    .name = "Broken",
	    .description = "Broken on purpose",
	    .expected = "Every problem found",
	    .commands = {{.kind = Kind::PointerTo, .point = {1.5f, 0.5f}},
	                 {.kind = Kind::PointerPress, .value = 0},
	                 {.kind = Kind::PointerRelease, .value = 4},
	                 {.kind = Kind::PointerSweep, .point = {0.1f, 0.0f}, .amount = 0.0f}},
	};
	EXPECT_EQ(Problems(mouse).size(), 4u);

	mouse.commands = {{.kind = Kind::PointerTo, .point = {0.75f, 0.5f}},
	                  {.kind = Kind::PointerPress, .value = 2},
	                  {.kind = Kind::PointerSweep, .point = {-0.3f, 0.0f}, .amount = 1.5f},
	                  {.kind = Kind::PointerRelease, .value = 2},
	                  {.kind = Kind::WheelTurn, .value = 3}};
	EXPECT_TRUE(Problems(mouse).empty());
	EXPECT_TRUE(IsPointerCommand(Kind::WheelTurn));
	EXPECT_FALSE(IsPointerCommand(Kind::WalkTo));

	// The pointer on the tip bubble and on a totem need no creature, and the totem needs its town centre
	mouse.commands = {{.kind = Kind::PointerOnTipBubble}, {.kind = Kind::PointerOnTotem, .object = 0}};
	EXPECT_EQ(Problems(mouse).size(), 1u);
	mouse.objects = {{.type = AbodeInfo::NorseTownCentre}};
	EXPECT_TRUE(Problems(mouse).empty());
	EXPECT_TRUE(IsPointerCommand(Kind::PointerOnTipBubble));
	EXPECT_TRUE(IsPointerCommand(Kind::PointerOnTotem));
}

TEST(TestbedScenarios, TheBothButtonsScenariosCheckThatTheHoldStartsAndEnds)
{
	// Each scenario that stages the end of a hold by both buttons checks that the hand takes hold first, and that the
	// hold ends after the press of the select button
	const std::array<std::pair<std::string_view, checks::Quantity>, 3> staged {{
	    {"hand.rope_hold_both_buttons", checks::Quantity::RopeHeld},
	    {"hand.bubble_grip_both_buttons", checks::Quantity::TipBubbleGripped},
	    {"hand.totem_hold_both_buttons", checks::Quantity::TotemGripped},
	}};
	for (const auto& [id, quantity] : staged)
	{
		const auto* scenario = Find(id);
		ASSERT_NE(scenario, nullptr) << id;
		ASSERT_EQ(scenario->checks.size(), 2u) << id;
		const auto& holds = scenario->checks.at(0);
		const auto& ends = scenario->checks.at(1);
		EXPECT_EQ(holds.quantity, quantity) << id;
		EXPECT_EQ(ends.quantity, quantity) << id;
		EXPECT_EQ(holds.atLeast, 1.0) << id;
		EXPECT_EQ(ends.atMost, 0.0) << id;
		ASSERT_TRUE(holds.byTurn.has_value()) << id;
		EXPECT_LT(*holds.byTurn, ends.afterTurns) << id;
		EXPECT_FALSE(checks::Name(quantity).empty()) << id;
	}
}

TEST(TestbedScenarios, TheShieldFallScenarioChecksThatTheSphereGoes)
{
	// The scenario checks that the sphere of the spiritual shield is up first, and that no sphere stays after the hand
	// takes the three stones off their spots
	const auto* scenario = Find("story.l5_spiritual_shield_falls");
	ASSERT_NE(scenario, nullptr);
	ASSERT_EQ(scenario->checks.size(), 2u);
	const auto& up = scenario->checks.at(0);
	const auto& gone = scenario->checks.at(1);
	EXPECT_EQ(up.quantity, checks::Quantity::ShieldSphereAt);
	EXPECT_EQ(gone.quantity, checks::Quantity::ShieldSphereAt);
	EXPECT_EQ(up.atLeast, 1.0);
	EXPECT_EQ(gone.atMost, 0.0);
	ASSERT_TRUE(up.byTurn.has_value());
	EXPECT_LT(*up.byTurn, gone.afterTurns);
	EXPECT_EQ(std::ranges::count(scenario->commands, Command::Kind::HandTakeNear, &Command::kind), 3);
	EXPECT_FALSE(checks::Name(checks::Quantity::ShieldSphereAt).empty());
}

TEST(TestbedScenarios, TheFrontEndHandScenariosCheckTheTooltipAndThePick)
{
	// Each scenario checks its quantity first one way and then the other way
	const std::array<std::pair<std::string_view, checks::Quantity>, 2> staged {{
	    {"hand.tooltip_goes_over_incoming_message", checks::Quantity::HandToolTipShown},
	    {"hand.empty_handful_not_picked", checks::Quantity::ObjectPicked},
	}};
	for (const auto& [id, quantity] : staged)
	{
		const auto* scenario = Find(id);
		ASSERT_NE(scenario, nullptr) << id;
		ASSERT_GE(scenario->checks.size(), 2u) << id;
		EXPECT_TRUE(std::ranges::all_of(scenario->checks, [quantity](const checks::Check& check) {
			return check.quantity == quantity;
		})) << id;
		EXPECT_NE(scenario->checks.at(0).atLeast, scenario->checks.at(1).atLeast) << id;
		EXPECT_FALSE(checks::Name(quantity).empty()) << id;
		EXPECT_TRUE(Problems(*scenario).empty()) << id;
	}
}

TEST(TestbedScenarios, CoversTheHandFindingItsWay)
{
	for (const auto* id : {"hand.rotate_release", "hand.two_buttons", "hand.drag", "hand.zoom", "hand.click", "hand.edge_hover",
	                       "hand.edge_rotate", "hand.edge_pan", "hand.top_pitch", "hand.fast_pan"})
	{
		const auto* scenario = Find(id);
		ASSERT_NE(scenario, nullptr) << id;
		EXPECT_EQ(scenario->facet, Facet::Hand) << id;
		EXPECT_TRUE(scenario->creatures.empty()) << id;
		EXPECT_TRUE(std::ranges::all_of(scenario->commands, [](const Command& command) {
			return IsPointerCommand(command.kind);
		})) << id;
	}
}

TEST(TestbedScenarios, StagesTheFenceAndTheForestPath)
{
	const auto* fence = Find("hand.fence_force_field");
	ASSERT_NE(fence, nullptr);
	EXPECT_EQ(fence->environment.cameraZone, "Land1Choose.exc");
	EXPECT_TRUE(std::ranges::any_of(fence->commands,
	                                [](const Command& command) { return command.kind == Command::Kind::PlainKeyDown; }));
	EXPECT_TRUE(
	    std::ranges::any_of(fence->commands, [](const Command& command) { return command.kind == Command::Kind::WheelTurn; }));
	const auto* forest = Find("miracles.forest_camera_path");
	ASSERT_NE(forest, nullptr);
	ASSERT_EQ(forest->miracles.size(), 1);
	EXPECT_TRUE(forest->miracles.front().byHand);
	EXPECT_TRUE(forest->commands.empty());
}

TEST(TestbedScenarios, ProblemsAreFound)
{
	const Scenario broken {
	    .id = "broken",
	    .name = "Broken",
	    .description = "Broken on purpose",
	    .expected = "Every problem found",
	    .framing = {.shot = Shot::Follow, .creature = 3},
	    .creatures = {CreatureSetup {.species = CreatureType::Unknown, .desires = {{.fraction = 2.0f}}}},
	    .objects = {{.type = TreeInfo::_COUNT}},
	    .commands = {{.kind = Command::Kind::PlayAction, .creature = 1, .value = creature_layers::animations::k_FirstFace},
	                 {.kind = Command::Kind::Follow, .creature = 0, .value = 0}},
	    .repeatFrom = 5,
	};
	// The framing, species, desire, object, command creature, animation, follow and repeat
	EXPECT_GE(Problems(broken).size(), 8u);
}

TEST(TestbedScenarios, OnALandOfTheStoryAnObjectNamesTheTownOfTheLand)
{
	Scenario village {
	    .id = "miracles.village",
	    .name = "Village",
	    .facet = Facet::Miracles,
	    .description = "A villager of the first town of the land",
	    .expected = "The villager is in the town of the land",
	    .environment = {.land = Land::Story, .storyLand = "Land2.txt", .dispenserGrid = false},
	    .objects = {{.type = VillagerInfo::NorseFarmerMale, .landTown = 0}},
	};
	EXPECT_TRUE(Problems(village).empty());
	// The scenario's town is a town of the testbed, not a town of the land
	village.objects.push_back({.type = VillagerInfo::NorseFarmerMale, .joinTown = true});
	EXPECT_EQ(Problems(village).size(), 1u);
	// Only a land of the story has towns of its own
	village.objects.pop_back();
	village.environment = {};
	EXPECT_EQ(Problems(village).size(), 1u);
}

TEST(TestbedScenarios, AFoodPileWhoseModelIsFarFromItsPointIsAProblem)
{
	Scenario piles {
	    .id = "objects.piles",
	    .name = "Piles",
	    .facet = Facet::Objects,
	    .description = "Two food piles",
	    .expected = "Both are seen at their points",
	    .objects = {{.type = PotInfo::MagicFood}},
	};
	EXPECT_TRUE(Problems(piles).empty());
	piles.objects.push_back({.type = PotInfo::FoodPile});
	EXPECT_EQ(Problems(piles).size(), 1u);
}

// In a network game a scenario steps by the turns. It is laid out before its first turn and gives no commands before
// that turn, as a game that lays it out in the frame of its first turn does. From the next turn it steps on before each
// turn. The frames do not change when it steps, so each computer gives the commands before the same turn.
TEST(TestbedScenarios, AScenarioOfANetworkGameStepsByTheTurnsFromTheSecondTurnAfterItsLayout)
{
	EXPECT_EQ(TurnStepOf(std::nullopt, 0), TurnStep::None);
	EXPECT_EQ(TurnStepOf(std::nullopt, 7), TurnStep::None);
	EXPECT_EQ(TurnStepOf(0u, 0), TurnStep::Wait);
	EXPECT_EQ(TurnStepOf(0u, 1), TurnStep::Update);
	EXPECT_EQ(TurnStepOf(40u, 40), TurnStep::Wait);
	EXPECT_EQ(TurnStepOf(40u, 41), TurnStep::Update);
	EXPECT_EQ(TurnStepOf(40u, 2000), TurnStep::Update);
}

// A game that plays its turns fast, or ten turns in one frame, gives a frame time that is less than the time of its turns.
// The scenario still counts the time of the turns, so that each command comes at its turn.
TEST(TestbedScenarios, AScenarioCountsAtLeastTheTimeOfTheTurnsThatPassed)
{
	constexpr float k_Turn = 0.1f;
	TurnClock clock;
	EXPECT_NEAR(clock.Advance(0.0f, 5, k_Turn), 0.0f, k_Epsilon);
	// Ten turns in a frame that took 20 milliseconds
	EXPECT_NEAR(clock.Advance(0.02f, 15, k_Turn), 1.0f, k_Epsilon);
	// A paused game plays no turn and the frame gives no time
	EXPECT_NEAR(clock.Advance(0.0f, 15, k_Turn), 0.0f, k_Epsilon);
}

TEST(TestbedScenarios, AScenarioCountsTheTimeOfTheFramesWhenTheyGiveMoreThanTheTurns)
{
	constexpr float k_Turn = 0.1f;
	TurnClock clock;
	std::ignore = clock.Advance(0.0f, 0, k_Turn);
	// A game that plays one turn in each five frames of 20 milliseconds, for 50 turns
	float total = 0.0f;
	for (uint32_t turn = 1; turn <= 50; ++turn)
	{
		for (int frame = 0; frame < 5; ++frame)
		{
			total += clock.Advance(0.02f, turn, k_Turn);
		}
	}
	// The clock counts the time of the frames, with at most one turn more
	EXPECT_GE(total, 5.0f - k_Epsilon);
	EXPECT_LE(total, 5.1f + k_Epsilon);
}

TEST(TestbedScenarios, AScenarioClockStartsAgainWhenTheTurnCountGoesBack)
{
	constexpr float k_Turn = 0.1f;
	TurnClock clock;
	std::ignore = clock.Advance(0.0f, 100, k_Turn);
	std::ignore = clock.Advance(0.0f, 110, k_Turn);
	std::ignore = clock.Advance(0.0f, 2, k_Turn);
	EXPECT_NEAR(clock.Advance(0.0f, 4, k_Turn), 0.2f, k_Epsilon);
}

TEST(TestbedScenarios, BoundsTakeInEveryPoint)
{
	const std::array<glm::vec2, 3> points {glm::vec2 {-10.0f, 0.0f}, glm::vec2 {30.0f, 20.0f}, glm::vec2 {10.0f, -40.0f}};
	const auto bounds = BoundsOf(points, glm::vec2(5.0f));
	EXPECT_NEAR(bounds.centre.x, 10.0f, k_Epsilon);
	EXPECT_NEAR(bounds.centre.y, -10.0f, k_Epsilon);
	EXPECT_NEAR(bounds.halfSize.x, 20.0f, k_Epsilon);
	EXPECT_NEAR(bounds.halfSize.y, 30.0f, k_Epsilon);
	// A single point, or none, still gets the least size
	const std::array<glm::vec2, 1> one {glm::vec2 {3.0f, 4.0f}};
	EXPECT_EQ(BoundsOf(one, glm::vec2(30.0f)).halfSize, glm::vec2(30.0f));
	EXPECT_EQ(BoundsOf(one, glm::vec2(30.0f)).centre, one.front());
	EXPECT_EQ(BoundsOf({}, glm::vec2(12.0f)).halfSize, glm::vec2(12.0f));
}

TEST(TestbedScenarios, OverviewSeesTheWholeBox)
{
	const glm::vec3 centre {100.0f, 5.0f, 200.0f};
	const glm::vec2 halfSize {120.0f, 30.0f};
	const glm::vec2 fieldOfView {1.2f, 0.7f};
	const auto placement = Overview(centre, halfSize, fieldOfView, 1.0f);
	EXPECT_EQ(placement.focus, centre);
	// From the south, above
	EXPECT_LT(placement.origin.z, centre.z);
	EXPECT_GT(placement.origin.y, centre.y);
	// Far enough back that the box's ends are within half the field of view across either side
	const auto distance = glm::distance(placement.origin, centre);
	EXPECT_LE(std::atan(halfSize.x / distance), (fieldOfView.x * 0.5f) + k_Epsilon);
	// A deep box is framed by the view up and down instead
	const auto deep = Overview(centre, {10.0f, 300.0f}, fieldOfView, 1.0f);
	EXPECT_GT(glm::distance(deep.origin, centre), distance);
	// Further for more
	EXPECT_GT(glm::distance(Overview(centre, halfSize, fieldOfView, 2.0f).origin, centre), distance * 1.9f);
}

TEST(TestbedScenarios, FollowAndHeadShotsScaleWithTheCreature)
{
	const glm::vec3 at {10.0f, 0.0f, 10.0f};
	const auto small = Follow(at, CreatureHeight(0.5f), 1.0f);
	const auto big = Follow(at, CreatureHeight(2.0f), 1.0f);
	EXPECT_GT(glm::distance(big.origin, big.focus), glm::distance(small.origin, small.focus));
	EXPECT_LT(small.origin.z, at.z);

	// In front of the face, looking back at it, at head height
	const glm::vec2 ahead {1.0f, 0.0f};
	const auto height = CreatureHeight(1.0f);
	const auto head = Head(at, ahead, height, 1.0f);
	EXPECT_GT(head.origin.x, head.focus.x);
	EXPECT_GT(head.focus.y, at.y + (height * 0.5f));
	EXPECT_NEAR(head.origin.z, at.z, k_Epsilon);
	// An unnormalised or missing facing still works
	EXPECT_NEAR(Head(at, {4.0f, 0.0f}, height, 1.0f).origin.x, head.origin.x, k_Epsilon);
	EXPECT_LT(Head(at, {0.0f, 0.0f}, height, 1.0f).origin.z, at.z);
}

TEST(TestbedScenarios, NeedOverridesApplyOnlyWhatIsGiven)
{
	creature_physiology::Needs needs {};
	needs.energy = 0.5f;
	needs.life = 0.7f;
	Apply(NeedOverrides {.dehydration = 0.9f, .warmth = -3.0f, .age = 12}, needs, 1.0f);
	EXPECT_FLOAT_EQ(needs.dehydration, 0.9f);
	EXPECT_FLOAT_EQ(needs.warmth, -1.0f);
	EXPECT_EQ(needs.age, 12u);
	EXPECT_FLOAT_EQ(needs.energy, 0.5f);
	EXPECT_FLOAT_EQ(needs.life, 0.7f);

	// Energy fills up to the creature's size, as a meal does
	Apply(NeedOverrides {.energy = 1.8f}, needs, 1.0f);
	EXPECT_FLOAT_EQ(needs.energy, 1.0f);
	Apply(NeedOverrides {.energy = 1.8f}, needs, 2.0f);
	EXPECT_FLOAT_EQ(needs.energy, 1.8f);
	EXPECT_TRUE(NeedOverrides {}.Empty());
	EXPECT_FALSE(NeedOverrides {.poo = 0.0f}.Empty());
}

TEST(TestbedScenarios, DesireOverridesAreFractionsOfTheirMaxima)
{
	creature_desires::Desires desires {};
	auto& water = desires[creature_desires::Desire::Water];
	water.max = 4.0f;
	water.activated = false;
	desires[creature_desires::Desire::Hunger].max = 2.0f;
	const std::array<DesireOverride, 2> overrides {{
	    {.desire = creature_desires::Desire::Water, .fraction = 0.5f},
	    {.desire = creature_desires::Desire::Hunger, .fraction = 1.5f},
	}};
	Apply(overrides, desires);
	EXPECT_TRUE(water.activated);
	EXPECT_FLOAT_EQ(water.value, 2.0f);
	EXPECT_FLOAT_EQ(desires[creature_desires::Desire::Hunger].value, 2.0f);
	EXPECT_FLOAT_EQ(desires[creature_desires::Desire::Fear].value, 0.0f);
}

TEST(TestbedScenarios, TimelineGivesCommandsAsTheirDelaysPass)
{
	const std::vector<Command> commands {Wait(0, 1.0f, false), Wait(0, 0.0f, false), Wait(0, 2.0f, false)};
	Timeline timeline;
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 0.5f, k_AlwaysFree).empty());
	// The second follows the first at once
	EXPECT_EQ(Advance(timeline, commands, std::nullopt, 0.5f, k_AlwaysFree), (std::vector<size_t> {0, 1}));
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 1.9f, k_AlwaysFree).empty());
	EXPECT_EQ(Advance(timeline, commands, std::nullopt, 0.1f, k_AlwaysFree), (std::vector<size_t> {2}));
	EXPECT_TRUE(timeline.done);
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 10.0f, k_AlwaysFree).empty());
}

TEST(TestbedScenarios, TimelineWaitsForTheCreatureToBeFree)
{
	const std::vector<Command> commands {Wait(0, 0.0f, false), Wait(1, 1.0f, true)};
	Timeline timeline;
	bool free = false;
	const auto isFree = [&free](const Command& command) {
		EXPECT_EQ(command.creature, 1u);
		return free;
	};
	EXPECT_EQ(Advance(timeline, commands, std::nullopt, 0.1f, isFree), (std::vector<size_t> {0}));
	// Busy for a long time: the delay only counts once it is free
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 5.0f, isFree).empty());
	free = true;
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 0.5f, isFree).empty());
	// Once it has been free, being busy again (an idle fidget) doesn't hold the command up
	free = false;
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 0.4f, isFree).empty());
	EXPECT_EQ(Advance(timeline, commands, std::nullopt, 0.2f, isFree), (std::vector<size_t> {1}));
}

TEST(TestbedScenarios, TimelineGivesTheLastCommandTimeToStart)
{
	// A creature just told to walk hasn't started yet; the next command doesn't take it as free at once
	const std::vector<Command> commands {Wait(0, 0.0f, false), Wait(0, 0.0f, true)};
	Timeline timeline;
	EXPECT_EQ(Advance(timeline, commands, std::nullopt, 0.0f, k_AlwaysFree), (std::vector<size_t> {0}));
	EXPECT_TRUE(Advance(timeline, commands, std::nullopt, 0.1f, k_AlwaysFree).empty());
	EXPECT_EQ(Advance(timeline, commands, std::nullopt, 1.0f, k_AlwaysFree), (std::vector<size_t> {1}));
}

TEST(TestbedScenarios, TimelineGoesRoundAgain)
{
	const std::vector<Command> commands {Wait(0, 1.0f, false), Wait(0, 1.0f, false), Wait(0, 1.0f, false)};
	Timeline timeline;
	std::vector<size_t> given;
	for (int i = 0; i < 7; ++i)
	{
		const auto due = Advance(timeline, commands, 1, 1.0f, k_AlwaysFree);
		given.insert(given.end(), due.begin(), due.end());
	}
	EXPECT_EQ(given, (std::vector<size_t> {0, 1, 2, 1, 2, 1, 2}));
	EXPECT_FALSE(timeline.done);

	// Commands without delays that go round again don't run away within one frame
	const std::vector<Command> instant {Wait(0, 0.0f, false), Wait(0, 0.0f, false)};
	Timeline spinning;
	EXPECT_EQ(Advance(spinning, instant, 0, 0.1f, k_AlwaysFree).size(), instant.size());
}

TEST(TestbedScenarios, MapPointsAreFromTheMiddle)
{
	EXPECT_EQ(MapPoint({2560.0f, 2560.0f}, {10.0f, -20.0f}), glm::vec2(2570.0f, 2540.0f));
	EXPECT_FLOAT_EQ(CreatureHeight(1.0f), 15.0f);
	EXPECT_FLOAT_EQ(CreatureHeight(2.0f), 30.0f);
}

TEST(TestbedDispenserGrid, HasOneDispenserOfEveryMiracleTheCreatureSpellsAmongThem)
{
	const auto types = testbed_dispensers::GridMagicTypes();
	const std::set<MagicType> unique(types.begin(), types.end());
	EXPECT_EQ(unique.size(), types.size());
	for (const auto spell : {MagicType::CreatureSpellFreeze, MagicType::CreatureSpellSmall, MagicType::CreatureSpellBig,
	                         MagicType::CreatureSpellWeak, MagicType::CreatureSpellStrong, MagicType::CreatureSpellInvisible,
	                         MagicType::CreatureSpellCompassion, MagicType::CreatureSpellAngry, MagicType::CreatureSpellItchy})
	{
		EXPECT_TRUE(unique.contains(spell));
	}
	for (const auto miracle : {MagicType::Fireball, MagicType::LightningBolt, MagicType::Heal, MagicType::Food, MagicType::Wood,
	                           MagicType::Water, MagicType::Shield})
	{
		EXPECT_TRUE(unique.contains(miracle));
	}
}

TEST(TestbedDispenserGrid, LaysOutRowsSouthOfTheMiddleClearOfTheLake)
{
	// The testbed's lake lies north of the middle, its shore reaching out round its open water
	const float lakeSouthEdge =
	    static_cast<float>(flat_land::k_LakeMinZ - flat_land::k_ShoreCells) * flat_land::k_CellSize - flat_land::k_MapMiddle.y;
	// The testbed's camera starts south of the middle
	constexpr float k_CameraBack = 120.0f;
	using testbed_dispensers::k_GridColumns;
	using testbed_dispensers::k_GridOrigin;
	using testbed_dispensers::k_GridSpacing;
	const auto count = testbed_dispensers::GridMagicTypes().size();
	const auto offsets = testbed_dispensers::GridOffsets(count);
	ASSERT_EQ(offsets.size(), count);
	EXPECT_EQ(offsets.front(), k_GridOrigin);
	// Along a row eastwards, then the next row a step south
	EXPECT_EQ(offsets.at(1), k_GridOrigin + glm::vec2(k_GridSpacing.x, 0.0f));
	EXPECT_EQ(offsets.at(k_GridColumns), k_GridOrigin + glm::vec2(0.0f, k_GridSpacing.y));
	for (size_t i = 0; i < offsets.size(); ++i)
	{
		EXPECT_LT(offsets[i].y, 0.0f) << i;
		EXPECT_LT(offsets[i].y, lakeSouthEdge) << i;
		EXPECT_GT(offsets[i].y, -k_CameraBack + testbed_dispensers::k_GridClearance) << i;
		EXPECT_TRUE(testbed_dispensers::InGridArea(offsets[i])) << i;
		for (size_t j = i + 1; j < offsets.size(); ++j)
		{
			// Far enough apart for the hand to tap each bubble
			EXPECT_GE(glm::distance(offsets[i], offsets[j]),
			          std::min(std::abs(k_GridSpacing.x), std::abs(k_GridSpacing.y)) - k_Epsilon);
		}
	}
	// Centred east to west on the middle
	EXPECT_NEAR(k_GridOrigin.x + k_GridSpacing.x * static_cast<float>(k_GridColumns - 1) * 0.5f, 0.0f, k_Epsilon);
}

TEST(TestbedScenarios, CoversTheMiracles)
{
	std::set<MagicType> cast;
	bool dispensers = false;
	for (const auto& scenario : All())
	{
		if (scenario.facet != Facet::Miracles)
		{
			continue;
		}
		dispensers = dispensers || scenario.id == "miracles.dispensers";
		for (const auto& miracle : scenario.miracles)
		{
			cast.insert(miracle.type);
		}
	}
	EXPECT_TRUE(dispensers);
	for (const auto miracle :
	     {MagicType::Fireball, MagicType::LightningBolt, MagicType::Heal, MagicType::Food, MagicType::Wood, MagicType::Water,
	      MagicType::Shield, MagicType::CreatureSpellFreeze, MagicType::CreatureSpellSmall, MagicType::CreatureSpellBig,
	      MagicType::CreatureSpellWeak, MagicType::CreatureSpellStrong, MagicType::CreatureSpellInvisible,
	      MagicType::CreatureSpellCompassion, MagicType::CreatureSpellAngry, MagicType::CreatureSpellItchy})
	{
		EXPECT_TRUE(cast.contains(miracle)) << static_cast<int>(miracle);
	}
}

TEST(TestbedDispenserGrid, StaysUnlessAScenarioAsksForNoneOrStandsOnIt)
{
	Scenario scenario;
	EXPECT_TRUE(KeepsDispenserGrid(scenario));
	EXPECT_FALSE(testbed_dispensers::InGridArea({0.0f, 0.0f}));
	scenario.creatures.push_back({.offset = {0.0f, 30.0f}});
	EXPECT_TRUE(KeepsDispenserGrid(scenario));
	scenario.objects.push_back({.offset = testbed_dispensers::k_GridOrigin});
	EXPECT_FALSE(KeepsDispenserGrid(scenario));
	scenario.objects.clear();
	scenario.environment.dispenserGrid = false;
	EXPECT_FALSE(KeepsDispenserGrid(scenario));
	// The scenario of the dispensers keeps them
	const auto* dispensers = Find("miracles.dispensers");
	ASSERT_NE(dispensers, nullptr);
	EXPECT_TRUE(KeepsDispenserGrid(*dispensers));
}

TEST(TestbedScenarios, BenchmarksMeasureCrowdsOfEachSize)
{
	const std::array<std::pair<const char*, size_t>, 14> benchmarks {{
	    {"benchmark.creatures_1", 1},
	    {"benchmark.creatures_4", 4},
	    {"benchmark.creatures_8", 8},
	    {"benchmark.creatures_10", 10},
	    {"benchmark.creatures_16", 16},
	    {"benchmark.creatures_25", 25},
	    {"benchmark.creatures_32", 32},
	    {"benchmark.creatures_50", 50},
	    {"benchmark.creatures_64", 64},
	    {"benchmark.creatures_100", 100},
	    {"benchmark.villagers_100", 100},
	    {"benchmark.villagers_250", 250},
	    {"benchmark.villagers_500", 500},
	    {"benchmark.villagers_1000", 1'000},
	}};
	for (const auto& [id, count] : benchmarks)
	{
		const auto* scenario = Find(id);
		ASSERT_NE(scenario, nullptr) << id;
		EXPECT_EQ(scenario->facet, Facet::Benchmark);
		ASSERT_TRUE(scenario->crowd.has_value()) << id;
		EXPECT_EQ(scenario->crowd->count, count);
		EXPECT_GT(scenario->crowd->perFrame, 0u);
		EXPECT_EQ(scenario->crowd->kind, std::string_view(id).find("creatures") != std::string_view::npos
		                                     ? Crowd::Kind::Creatures
		                                     : Crowd::Kind::Villagers);
		EXPECT_TRUE(Problems(*scenario).empty()) << id;
		// Nothing else on the land, so that only the crowd's size changes between them, and the same layout each run
		EXPECT_TRUE(scenario->creatures.empty());
		EXPECT_TRUE(scenario->objects.empty());
		EXPECT_TRUE(scenario->commands.empty());
		EXPECT_FALSE(scenario->environment.dispenserGrid);
		EXPECT_EQ(scenario->crowd->seed, Find("benchmark.creatures_100")->crowd->seed);
	}
	EXPECT_EQ(Name(Facet::Benchmark), "Benchmark");
	// No more than 100 creatures or 1,000 villagers
	size_t crowds = 0;
	for (const auto& scenario : All())
	{
		if (scenario.crowd.has_value())
		{
			++crowds;
			EXPECT_LE(scenario.crowd->count, scenario.crowd->kind == Crowd::Kind::Creatures ? 100u : 1'000u) << scenario.id;
		}
	}
	// The creatures among towns too: 100, and 8, 16, 32 and 64, and the editor over 100 creatures
	EXPECT_EQ(crowds, benchmarks.size() + 6);
	// Only benchmarks have crowds, and the editor's scenario of many creatures
	for (const auto& scenario : All())
	{
		const bool editorCrowd = scenario.id == "editor.many_creatures";
		EXPECT_EQ(scenario.crowd.has_value(), scenario.facet == Facet::Benchmark || editorCrowd) << scenario.id;
	}
}

TEST(TestbedScenarios, TheDeathWaveKillsVillagersInTurnsThatFollowAndGoesRound)
{
	const auto* scenario = Find("multiplayer.gods_ring_death_wave");
	ASSERT_NE(scenario, nullptr);
	EXPECT_EQ(scenario->environment.land, Land::GodsRingMap);
	EXPECT_TRUE(Problems(*scenario).empty());
	ASSERT_FALSE(scenario->commands.empty());
	EXPECT_TRUE(std::ranges::all_of(scenario->commands, [](const Command& command) {
		return command.kind == Command::Kind::KillVillagers && command.value > 0 && NeedsNoCreature(command.kind);
	}));
	// After a long wait, the deaths of one wave come one turn after the other, and the waves go round
	EXPECT_GE(scenario->commands.front().delaySeconds, 10.0f);
	EXPECT_TRUE(std::ranges::all_of(scenario->commands | std::views::drop(1),
	                                [](const Command& command) { return command.delaySeconds <= 0.1f; }));
	EXPECT_EQ(scenario->repeatFrom, std::optional<size_t> {0});
	EXPECT_EQ(Name(Command::Kind::KillVillagers), "kill villagers");
}

TEST(TestbedScenarios, TheCreaturesAtWorkLiveAmongTowns)
{
	const auto* scenario = Find("benchmark.creatures_at_work");
	ASSERT_NE(scenario, nullptr);
	EXPECT_EQ(scenario->facet, Facet::Benchmark);
	ASSERT_TRUE(scenario->crowd.has_value());
	EXPECT_EQ(scenario->crowd->kind, Crowd::Kind::Creatures);
	EXPECT_EQ(scenario->crowd->count, 100u);
	EXPECT_EQ(scenario->crowd->villagers, 4 * k_VillagersPerTown);
	EXPECT_TRUE(Problems(*scenario).empty());
	// No digit in its id, so that tools that name files after it take it
	EXPECT_FALSE(std::ranges::any_of(scenario->id, [](char c) { return c >= '0' && c <= '9'; }));
	// The smaller crowds among towns are the same but for their count
	for (const auto& [id, count] : std::array<std::pair<const char*, size_t>, 4> {{{"benchmark.town_creatures_8", 8},
	                                                                               {"benchmark.town_creatures_16", 16},
	                                                                               {"benchmark.town_creatures_32", 32},
	                                                                               {"benchmark.town_creatures_64", 64}}})
	{
		const auto* smaller = Find(id);
		ASSERT_NE(smaller, nullptr) << id;
		ASSERT_TRUE(smaller->crowd.has_value()) << id;
		EXPECT_EQ(smaller->crowd->count, count);
		EXPECT_EQ(smaller->crowd->villagers, scenario->crowd->villagers);
		EXPECT_EQ(smaller->crowd->seed, scenario->crowd->seed);
		EXPECT_TRUE(Problems(*smaller).empty()) << id;
	}
}

TEST(TestbedScenarios, CrowdsAreChecked)
{
	Scenario scenario {.id = "benchmark.bad", .name = "Bad", .description = "-", .expected = "-"};
	scenario.environment.dispenserGrid = false;
	EXPECT_FALSE(Problems(scenario).empty());
	scenario.crowd = Crowd {.count = 10, .perFrame = 5};
	EXPECT_TRUE(Problems(scenario).empty());
	scenario.crowd->perFrame = 0;
	EXPECT_FALSE(Problems(scenario).empty());
	scenario.crowd = Crowd {.count = 0, .perFrame = 5};
	EXPECT_FALSE(Problems(scenario).empty());
}

TEST(TestbedScenarios, CoversCastingThroughTheHand)
{
	// Every way the hand casts is tried through the action button: thrown, at a circle, held, placed, on a creature,
	// and from a seed summoned from worship
	bool thrown = false;
	bool circle = false;
	bool held = false;
	bool onCreature = false;
	bool worship = false;
	std::set<MagicType> withoutEffects;
	for (const auto& scenario : All())
	{
		for (const auto& miracle : scenario.miracles)
		{
			thrown =
			    thrown || (miracle.byHand && miracle.type == MagicType::Fireball && glm::length(miracle.throwVelocity) > 0.0f);
			circle = circle || (miracle.byHand && miracle.circleRadius.has_value());
			held = held || (miracle.byHand && miracle.holdSeconds.has_value());
			onCreature = onCreature || (miracle.byHand && miracle.target == MiracleCast::Target::Creature);
			worship = worship || (miracle.byHand && miracle.fromWorship);
			withoutEffects.insert(miracle.type);
		}
	}
	EXPECT_TRUE(thrown);
	EXPECT_TRUE(circle);
	EXPECT_TRUE(held);
	EXPECT_TRUE(onCreature);
	EXPECT_TRUE(worship);
	// The miracles with no particle effect of their own, which used to go on their first turn
	for (const auto type : {MagicType::Teleport, MagicType::FlockFlying, MagicType::FlockGround, MagicType::PhysicalShield})
	{
		EXPECT_TRUE(withoutEffects.contains(type)) << static_cast<int>(type);
	}
}

TEST(TestbedScenarios, TheMapForThirtyTwoGodsHasScenariosThatLoadIt)
{
	for (const auto* const id : {"multiplayer.gods_ring_map", "multiplayer.gods_ring_slot"})
	{
		const auto* scenario = Find(id);
		ASSERT_NE(scenario, nullptr) << id;
		EXPECT_EQ(scenario->environment.land, Land::GodsRingMap) << id;
		EXPECT_EQ(scenario->facet, Facet::Multiplayer) << id;
		EXPECT_FALSE(scenario->environment.dispenserGrid) << id;
	}
	EXPECT_EQ(Name(Facet::Multiplayer), "Multiplayer");
}

TEST(TestbedScenarios, AChallengeTitleIsTheNumberOfTheHelpTextWithItsName)
{
	const std::vector<std::string> names {"HELP_TEXT_DIALOG_CONTINUEGAME", "HELP_TEXT_TITLE_01", "HELP_TEXT_TITLE_03"};
	EXPECT_EQ(HelpTextNumber(names, "HELP_TEXT_TITLE_01"), 1U);
	EXPECT_EQ(HelpTextNumber(names, "HELP_TEXT_TITLE_03"), 2U);
	EXPECT_EQ(HelpTextNumber(names, "HELP_TEXT_DIALOG_CONTINUEGAME"), 0U);
	EXPECT_EQ(HelpTextNumber(names, "HELP_TEXT_TITLE_15"), std::nullopt);
	EXPECT_EQ(HelpTextNumber({}, "HELP_TEXT_TITLE_01"), std::nullopt);
}

TEST(TestbedScenarios, ANativeCallTakesATextAndAnEmptyTextIsAProblem)
{
	Scenario withText {
	    .id = "story.text",
	    .name = "Text",
	    .description = "A native call with a text",
	    .expected = "No problem",
	    .commands = {{.kind = Command::Kind::CallNative,
	                  .script = "LOAD_MAP",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Text, .text = "scripts/land2.txt"}}}},
	};
	EXPECT_TRUE(Problems(withText).empty());
	withText.commands.front().scriptArguments.front().text = {};
	EXPECT_FALSE(Problems(withText).empty());
}

TEST(TestbedScenarios, EachLandChangeOfTheStoryHasAScenario)
{
	const std::array<std::array<std::string_view, 3>, 4> crossings {{
	    {"story.crossing_to_the_second_land", "Land1.txt", "scripts/land2.txt"},
	    {"story.crossing_to_the_third_land", "Land2.txt", "scripts/land3.txt"},
	    {"story.crossing_to_the_fourth_land", "Land3.txt", "scripts/land4.txt"},
	    {"story.crossing_to_the_fifth_land", "Land4.txt", "scripts/land5.txt"},
	}};
	for (const auto& [id, from, to] : crossings)
	{
		const auto* scenario = Find(id);
		ASSERT_NE(scenario, nullptr) << id;
		EXPECT_EQ(scenario->environment.land, Land::Story) << id;
		EXPECT_EQ(scenario->environment.storyLand, from) << id;
		ASSERT_EQ(scenario->commands.size(), 2U) << id;
		EXPECT_EQ(scenario->commands.front().script, "STOP_ALL_SCRIPTS_EXCLUDING") << id;
		const auto& load = scenario->commands.back();
		EXPECT_EQ(load.script, "LOAD_MAP") << id;
		ASSERT_EQ(load.scriptArguments.size(), 1U) << id;
		EXPECT_EQ(load.scriptArguments.front().kind, ScriptArgument::Kind::Text) << id;
		EXPECT_EQ(load.scriptArguments.front().text, to) << id;
	}
}

TEST(TestbedScenarios, OnlyANativeCallTakesAText)
{
	const Scenario script {
	    .id = "story.text_to_a_script",
	    .name = "Text to a script",
	    .description = "A script with a text",
	    .expected = "A problem",
	    .commands = {{.kind = Command::Kind::RunScript,
	                  .script = "LandControlAll",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Text, .text = "scripts/land2.txt"}}}},
	};
	EXPECT_FALSE(Problems(script).empty());
}

TEST(TestbedScenarios, AClimbGoesUpToItsTopAndKeepsItsLook)
{
	const CameraPlacement start {.origin = {100.0f, 50.0f, -200.0f}, .focus = {0.0f, 10.0f, 0.0f}};
	const Climb climb {.top = 1.0e6f, .seconds = 20.0f};
	EXPECT_NEAR(Climbing(start, climb, 10.0f, 0.0f).origin.y, 50.0f, 1e-3f);
	EXPECT_NEAR(Climbing(start, climb, 10.0f, 20.0f).origin.y, 10.0f + 1.0e6f, 1.0f);
	EXPECT_NEAR(Climbing(start, climb, 10.0f, 99.0f).origin.y, 10.0f + 1.0e6f, 1.0f);
	// Halfway up the height over the sea is the middle of the two by ratio
	EXPECT_NEAR(Climbing(start, climb, 10.0f, 10.0f).origin.y - 10.0f, std::sqrt(40.0f * 1.0e6f), 1.0f);
	float last = 0.0f;
	for (float t = 0.0f; t <= 20.0f; t += 0.5f)
	{
		const auto placement = Climbing(start, climb, 10.0f, t);
		EXPECT_GE(placement.origin.y, last);
		last = placement.origin.y;
		EXPECT_EQ(placement.origin.x, start.origin.x);
		EXPECT_EQ(placement.origin.z, start.origin.z);
		EXPECT_EQ(placement.focus, start.focus);
	}
}

// EXPERIMENT (not for merge): the scenario plays the drags and the wheel of the camera's way from space by itself
TEST(TestbedScenarios, TheOrbitScenarioPlaysItsDragsAndWheel)
{
	using Kind = openblack::testbed_scenarios::Command::Kind;
	const auto* orbit = Find("space.orbit_navigation");
	ASSERT_NE(orbit, nullptr);
	int presses = 0;
	int releases = 0;
	int sweepsDown = 0;
	int notchesIn = 0;
	bool held = false;
	for (const auto& command : orbit->commands)
	{
		switch (command.kind)
		{
		case Kind::PointerPress:
			EXPECT_FALSE(held);
			held = true;
			++presses;
			break;
		case Kind::PointerRelease:
			EXPECT_TRUE(held);
			held = false;
			++releases;
			break;
		case Kind::PointerSweep:
			// Each sweep is a drag: the button is down, and it ends before the button comes up
			EXPECT_TRUE(held);
			EXPECT_GT(command.point.y, 0.0f);
			EXPECT_GT(command.amount, 0.0f);
			++sweepsDown;
			break;
		case Kind::WheelTurn:
			// The wheel turns only after the drags, towards the screen
			EXPECT_FALSE(held);
			EXPECT_FALSE(command.ctrl);
			notchesIn += static_cast<int>(command.value);
			break;
		default:
			break;
		}
		EXPECT_TRUE(openblack::testbed_scenarios::IsPointerCommand(command.kind));
	}
	EXPECT_EQ(presses, 4);
	EXPECT_EQ(releases, 4);
	EXPECT_EQ(sweepsDown, 4);
	// Each notch takes the camera a fifth nearer: 26 notches take it from 15000 km to under 200 km
	EXPECT_GE(notchesIn, 20);
}
