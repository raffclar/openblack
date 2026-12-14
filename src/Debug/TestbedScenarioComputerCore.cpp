/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <string_view>
#include <vector>

#include "TestbedScenarioComputerPlayers.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{

/// The lines of a skirmish land that give player two a computer mind and a creature from the computer's mind file. The
/// size of that creature comes from the local player's creature.
constexpr std::string_view k_ComputerPlayerScript = R"(TOGGLE_COMPUTER_PLAYER("PLAYER_TWO", 1)
CREATE_CREATURE_FROM_FILE("PLAYER_TWO", 3, "ComputerControlledCreature", "25.0,0.0")
SET_COMPUTER_PLAYER_CREATURE_LIKE("PLAYER_TWO", "PLAYER_ONE")
)";

/// The lines of a land that give player two a computer mind and a temple 90 metres to the south, as the second land
/// gives Khazar a temple far from the player's village
constexpr std::string_view k_ComputerGodFarTempleScript = R"(TOGGLE_COMPUTER_PLAYER("PLAYER_TWO", 1)
CREATE_CITADEL("0.0,-90.0", 0, "PLAYER_TWO", 5690, 1000)
)";

} // namespace

void testbed_scenarios::AddComputerGodCoreScenarios(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "mind.computer_player_start",
	    .name = "A computer player's creature at the start of its mind",
	    .facet = Facet::Mind,
	    .description = "The player's tiger stands to the west at size 1. A temple of player two stands to the north. Lines "
	                   "of a skirmish land switch on the computer mind of player two. They make a leopard for it from the "
	                   "computer's mind file to the east, and name player one for the size of the leopard.",
	    .expected = "At the first turn the leopard grows at once to 0.9 to 1.2 times the size of the tiger. The leopard "
	                "knows heal, food, wood and water, and each miracle that player two can cast. The players.list query "
	                "shows the computer mind of player two as switched on, marked and started.",
	    .creatures = {{.label = "the player's", .species = CreatureType::Tiger, .offset = {-25.0f, 0.0f}, .size = 1.0f}},
	    .temples = {{.offset = {0.0f, 90.0f}, .owner = PlayerNames::PLAYER_TWO}},
	    .landScript = k_ComputerPlayerScript,
	});
	all.push_back({
	    .id = "mind.computer_god_help_hold",
	    .name = "A computer god that the cinema bars hold",
	    .facet = Facet::Mind,
	    .description = "The land of the food miracle scenario. The cinema bars slide in after half a second and slide out "
	                   "after 30 seconds, as the help and the land scripts do.",
	    .expected = "The god of player two starts its first action before the bars slide in. While the bars are in, "
	                "its mind does nothing and its hand stops where it is. When the bars slide out, the hand "
	                "continues as in the food miracle scenario.",
	    .framing = {.shot = Shot::Overview, .include = {glm::vec2(-80.0f, -110.0f), glm::vec2(80.0f, 100.0f)}},
	    .landScript = k_ComputerGodTownScript,
	    .commands = {{.kind = Command::Kind::WideScreen, .delaySeconds = 0.5f, .value = 1},
	                 {.kind = Command::Kind::WideScreen, .delaySeconds = 30.0f, .value = 0}},
	    .worshipShare = 0.5f,
	});
	all.push_back({
	    .id = "mind.computer_god_carries_outside_influence",
	    .name = "A computer god that carries a villager where it has no influence",
	    .facet = Facet::Mind,
	    .description = "Lines of a land switch on the computer mind of player two and give it a temple 90 metres to the "
	                   "south. A man stands 120 metres to the north, far outside the influence of player two. After 3 "
	                   "seconds, a testbed tool gives the god the action DIRECTPickupAndDropObject, with the man and a "
	                   "marker 20 metres to the east of him, as the second land's script makes Khazar carry the builder "
	                   "to the plot of the worship site.",
	    .expected = "The hand of player two flies to the man, picks him up and carries him to the marker. There it puts "
	                "him down. The players.list query shows the steps of the hand.",
	    .framing = {.shot = Shot::Overview, .include = {glm::vec2(-40.0f, -100.0f), glm::vec2(40.0f, 130.0f)}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 120.0f}}},
	    .landScript = k_ComputerGodFarTempleScript,
	    .computerActions = {{.afterTurns = 30,
	                         .node = "DIRECTPickupAndDropObject",
	                         .first = {.kind = ComputerActionThing::Kind::Object, .object = 0},
	                         .second = {.kind = ComputerActionThing::Kind::Marker, .point = {20.0f, 120.0f}}}},
	});
	all.push_back({
	    .id = "mind.computer_god_carry_camera_on_hand",
	    .name = "A computer god that carries a villager, seen by a camera on its hand",
	    .facet = Facet::Mind,
	    .description = "As the scenario of the far carry, but the marker is 30 metres east and 50 metres south of the "
	                   "middle, near the temple of player two. After 2.5 seconds a script takes the camera, tells it "
	                   "to look at the hand of player two and to follow that hand, and gives the camera a distance of "
	                   "60, a speed of 0.2 and a heading of 30 degrees. After 3 seconds, a testbed tool gives the god "
	                   "the action DIRECTPickupAndDropObject with the man and the marker.",
	    .expected = "The camera follows the hand of player two and looks at the land under the hand. The hand itself "
	                "does not show. Sparkles in the colour of player two stay where the hand was. The hand flies north "
	                "to the man and picks him up at about turn 58. The man then moves with the hand to the marker. In "
	                "each game turn he stays where the hand was at the start of the turn, as in the original game. The "
	                "hand puts him down at the marker at about turn 84.",
	    .framing = {.shot = Shot::Overview, .include = {glm::vec2(-40.0f, -100.0f), glm::vec2(40.0f, 130.0f)}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 120.0f}}},
	    .landScript = k_ComputerGodFarTempleScript,
	    .commands = {{.kind = Command::Kind::CallNative, .delaySeconds = 2.5f, .script = "START_CAMERA_CONTROL"},
	                 {.kind = Command::Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "SET_FOCUS_FOLLOW_COMPUTER_PLAYER",
	                  .scriptArguments = {{.number = 2.0f}}},
	                 {.kind = Command::Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "SET_POSITION_FOLLOW_COMPUTER_PLAYER",
	                  .scriptArguments = {{.number = 2.0f}}},
	                 {.kind = Command::Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "CAMERA_PROPERTIES",
	                  .scriptArguments = {{.number = 60.0f},
	                                      {.number = 0.2f},
	                                      {.number = 30.0f},
	                                      {.kind = ScriptArgument::Kind::Integer, .number = 0.0f}}}},
	    .computerActions = {{.afterTurns = 30,
	                         .node = "DIRECTPickupAndDropObject",
	                         .first = {.kind = ComputerActionThing::Kind::Object, .object = 0},
	                         .second = {.kind = ComputerActionThing::Kind::Marker, .point = {30.0f, -50.0f}}}},
	});
	{
		// The same carry, but the god stops for some turns with the man in its hand. A fixed camera looks at the place of
		// the stop, so the slow movement after the single step is clear.
		auto idle = all.back();
		idle.id = "mind.computer_god_carry_idle_then_step";
		idle.name = "A computer god that stops its carry for 10 turns, does one step, and stops again";
		idle.description = "As the carry with the camera on the hand, but a fixed camera looks at the place where the hand "
		                   "stops, about 90 metres north of the middle. At turn 64 a testbed tool switches the mind of "
		                   "player two off, as ENABLE_DISABLE_COMPUTER_PLAYER does, while its hand holds the man. At turn "
		                   "74 the tool switches it on for one turn, and at turn 75 off again. At turn 87 the tool "
		                   "switches it on, and the god completes the carry.";
		idle.expected = "The hand picks up the man at about turn 58 and carries him. The last step before the stop is at "
		                "turn 64. Then the hand stops for 10 turns, and the man stays at the hand. The single step is at "
		                "turn 75: in its frames the man stays where the hand was before the step. After it, the man "
		                "slides slowly to the hand after the step, until turn 86. The slide lasts as long as the time from "
		                "the step before the stop to the single step, 11 turns, as in the original game. From turn 88 the "
		                "carry continues, and the man stays where the hand was at the start of each turn.";
		idle.commands.clear();
		idle.framing = {.shot = Shot::Placed, .eye = {28.0f, 22.0f, 62.0f}, .look = {5.0f, 10.0f, 88.0f}};
		idle.computerActions.push_back({.afterTurns = 64, .switchOn = false});
		idle.computerActions.push_back({.afterTurns = 74, .switchOn = true});
		idle.computerActions.push_back({.afterTurns = 75, .switchOn = false});
		idle.computerActions.push_back({.afterTurns = 87, .switchOn = true});
		all.push_back(idle);
	}
	all.push_back({
	    .id = "mind.computer_god_carry_puts_down_held_thing",
	    .name = "A computer god that must carry a villager while its hand holds a pot",
	    .facet = Facet::Mind,
	    .description =
	        "As the scenario of the far carry, but a pot of wood lies 10 metres north of the temple of player "
	        "two. After 3 seconds, a testbed tool gives the god the action DIRECTPickupAndDropObject with the "
	        "pot and a marker far to the west. When the hand holds the pot, the tool forces the same action "
	        "at once with the man and a marker 20 metres to the east of him, as the second land's film forces Khazar "
	        "to carry the builder while his hand can hold a thing.",
	    .expected = "The hand takes the pot and flies west. At the second action it lets go of the pot at once where the "
	                "hand is, then flies to the man, picks him up and carries him to the marker. The game log shows "
	                "each deed of the hand.",
	    .framing = {.shot = Shot::Overview, .include = {glm::vec2(-200.0f, -100.0f), glm::vec2(40.0f, 130.0f)}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 120.0f}},
	                {.type = PotInfo::HandWood, .offset = {0.0f, -80.0f}, .amount = 300}},
	    .landScript = k_ComputerGodFarTempleScript,
	    .computerActions = {{.afterTurns = 30,
	                         .node = "DIRECTPickupAndDropObject",
	                         .first = {.kind = ComputerActionThing::Kind::Object, .object = 1},
	                         .second = {.kind = ComputerActionThing::Kind::Marker, .point = {-400.0f, -80.0f}}},
	                        {.afterTurns = 60,
	                         .node = "DIRECTPickupAndDropObject",
	                         .first = {.kind = ComputerActionThing::Kind::Object, .object = 0},
	                         .second = {.kind = ComputerActionThing::Kind::Marker, .point = {20.0f, 120.0f}},
	                         .forceAtOnce = true}},
	});
}
