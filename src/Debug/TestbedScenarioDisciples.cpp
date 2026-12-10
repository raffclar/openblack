/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed scenarios for disciples. One shows the symbol of the work. One shows that a disciple in the hand of another
// god shows no symbol. One shows the work that a villager keeps when the hand releases it. One shows the villagers that
// follow a disciple to its work, and one that a disciple calls no followers after a wait. One shows the object that a
// script gives a villager to hold. One shows the read-out of a town's houses over which the hand holds a villager.
// One shows the walk of a new disciple to a thing that is more than 5 m away, and one that it stays for a thing that is
// 5 m away or less.

#include <utility>
#include <vector>

#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

void testbed_scenarios::AddDiscipleScenarios(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "villagers.disciple_symbol",
	    .name = "A disciple's symbol under the hand",
	    .facet = Facet::Hand,
	    .description = "A grown villager of the player's town, made a farming disciple and held still by a script, stands "
	                   "in the middle of the screen with the player's hand over it.",
	    .expected = "The villager glows orange, its puffs turning, and the yellow wheat symbol of a farmer stands over the "
	                "glow, the same size on the screen wherever the camera is. On every screen it takes the same share "
	                "of the screen's height (of its 4:3 middle) as on the game's default 800x600 screen.",
	    .environment = {.dispenserGrid = false, .cursor = glm::vec2 {0.5f, 0.5f}},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 8.0f, -14.0f}, .look = {0.0f, 1.0f, 0.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale,
	                 .offset = {0.0f, 0.0f},
	                 .joinTown = true,
	                 .inScript = true,
	                 .disciple = VillagerDisciple::Farmer}},
	});

	using Kind = Command::Kind;
	all.push_back({
	    .id = "villagers.disciple_symbol_other_god",
	    .name = "A disciple in the hand of another god",
	    .facet = Facet::Hand,
	    .description = "The testbed acts as a network game in which the second player is another god. Two grown villagers of "
	                   "the player's town are farming disciples and a script holds them still. One stands in the middle of "
	                   "the screen with the player's hand over it. After a second, the hand of the second player takes the "
	                   "other villager and holds it 3 m above the land, 5 m to the side of the first villager. This "
	                   "computer does not draw the hand of the other god.",
	    .expected = "Both villagers glow orange, their puffs turning. Only the villager under the player's hand shows the "
	                "yellow wheat symbol of a farmer over its glow. The villager in the hand of the other god shows no "
	                "symbol.",
	    .environment = {.clockRuns = false, .dispenserGrid = false, .cursor = glm::vec2 {0.5f, 0.5f}},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 8.0f, -14.0f}, .look = {0.0f, 1.0f, 0.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale,
	                 .offset = {0.0f, 0.0f},
	                 .joinTown = true,
	                 .inScript = true,
	                 .disciple = VillagerDisciple::Farmer},
	                {.type = VillagerInfo::CelticFarmerMale,
	                 .offset = {20.0f, 0.0f},
	                 .joinTown = true,
	                 .inScript = true,
	                 .disciple = VillagerDisciple::Farmer}},
	    .commands = {{.kind = Kind::OtherGodHand,
	                  .player = PlayerNames::PLAYER_TWO,
	                  .delaySeconds = 1.0f,
	                  .point = {-5.0f, 0.0f},
	                  .object = 1,
	                  .radius = 3.0f}},
	});

	all.push_back({
	    .id = "villagers.disciple_letgo",
	    .name = "What a villager keeps of the work the hand showed it",
	    .facet = Facet::Hand,
	    .description = "A wheat field of the player's town (which believes in the player from the start) lies in the middle of "
	                   "the screen under the hand, with three "
	                   "grown villagers of the town about it, none a disciple; a script has made the third immovable. The "
	                   "hand takes each in turn over the field: the first is put down, the second thrown to the east, the "
	                   "third (which the physics won't move) let go.",
	    .expected = "Over the field each glows and shows the farmer's wheat symbol. The first, put down, stays a farmer: "
	                "the farming disciple's line plays and it goes to work the field. The second flies, and from the "
	                "moment it leaves the hand it is an ordinary villager again: no glow or symbol, and it decides for "
	                "itself what to do once it is up. The third is set straight down on the land under the hand and is "
	                "an ordinary villager again too.",
	    .environment = {.dispenserGrid = false, .cursor = glm::vec2 {0.5f, 0.5f}},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 22.0f, -30.0f}, .look = {0.0f, 0.0f, 0.0f}},
	    .objects =
	        {{.type = FieldTypeInfo::Wheat, .offset = {0.0f, 0.0f}},
	         {.type = VillagerInfo::CelticFarmerMale, .offset = {-10.0f, -8.0f}, .joinTown = true},
	         {.type = VillagerInfo::CelticFarmerMale, .offset = {-12.0f, -8.0f}, .joinTown = true},
	         {.type = VillagerInfo::CelticHousewifeFemale, .offset = {10.0f, -8.0f}, .joinTown = true, .immovable = true}},
	    .commands = {{.kind = Kind::HandTake, .delaySeconds = 1.0f, .object = 1},
	                 {.kind = Kind::HandRelease, .delaySeconds = 3.0f},
	                 {.kind = Kind::HandTake, .delaySeconds = 3.0f, .object = 2},
	                 {.kind = Kind::HandRelease, .delaySeconds = 3.0f, .velocity = {12.0f, 6.0f, 0.0f}},
	                 {.kind = Kind::HandTake, .delaySeconds = 6.0f, .object = 3},
	                 {.kind = Kind::HandRelease, .delaySeconds = 3.0f}},
	    // The town belongs to the player at the start. Thus the field gives its work to the villagers of the player.
	    .townBeliefInPlayer = 1000.0f,
	});

	// A farming disciple starts its work. The villagers of its town near it follow it to the field one time.
	all.push_back({
	    .id = "villagers.disciple_followers",
	    .name = "Villagers that follow a disciple to its work",
	    .facet = Facet::Objects,
	    .description = "A wheat field of the player's town lies in the middle of the screen. The town has a storage pit "
	                   "full of food and wood to the west, thus it does not want more food. A farming disciple stands "
	                   "south of the field. Four grown villagers of the town stand within 10 metres of the disciple, and "
	                   "a fifth stands 20 metres from it. Best watched at game speed 4.",
	    .expected = "The disciple glows and walks to the field to farm it. Each time the disciple starts its work, the "
	                "villagers within 10 metres of it that are free to change what they do follow it. They decide again "
	                "and walk to the field to farm it one time, without a glow. A villager that has not decided since "
	                "it was made cannot follow. The fifth villager does not follow. When a follower has farmed, it "
	                "decides for itself again.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 26.0f, -40.0f}, .look = {0.0f, 0.0f, -8.0f}},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = {0.0f, 0.0f}},
	                {.type = AbodeInfo::CelticStoragePit, .offset = {-30.0f, -20.0f}, .storedFood = 5000, .storedWood = 5000},
	                {.type = VillagerInfo::CelticFarmerMale,
	                 .offset = {0.0f, -16.0f},
	                 .joinTown = true,
	                 .disciple = VillagerDisciple::Farmer},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, -18.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {4.0f, -18.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {-3.0f, -22.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {3.0f, -22.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {20.0f, -16.0f}, .joinTown = true}},
	    .townBeliefInPlayer = 1000.0f,
	});

	// A farming disciple waits, then finds its field. At the end of a wait it calls no followers.
	all.push_back({
	    .id = "villagers.disciple_no_followers_after_wait",
	    .name = "A disciple that finds work after a wait calls no followers",
	    .facet = Facet::Objects,
	    .description = "The field, the storage pit and the villagers of villagers.disciple_followers. The farming "
	                   "disciple first walks one metre south and waits there, as a disciple with no work waits by its "
	                   "town centre. Its wait comes to an end at once. Best watched at game speed 4.",
	    .expected = "The disciple glows and walks to the field to farm it. When it starts this first work at the end of "
	                "its wait, no villager follows it. Later, each time the disciple decides what to do and starts its "
	                "work again, the villagers within 10 metres of it that are free to change what they do can follow "
	                "it one time. Before, the villagers near it also followed it at the end of its wait.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 26.0f, -40.0f}, .look = {0.0f, 0.0f, -8.0f}},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = {0.0f, 0.0f}},
	                {.type = AbodeInfo::CelticStoragePit, .offset = {-30.0f, -20.0f}, .storedFood = 5000, .storedWood = 5000},
	                {.type = VillagerInfo::CelticFarmerMale,
	                 .offset = {0.0f, -16.0f},
	                 .walkTo = glm::vec2 {0.0f, -17.0f},
	                 .walkFinal = VillagerStates::DiscipleNothingToDo,
	                 .joinTown = true,
	                 .disciple = VillagerDisciple::Farmer},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, -18.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {4.0f, -18.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {-3.0f, -22.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {3.0f, -22.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {20.0f, -16.0f}, .joinTown = true}},
	    .townBeliefInPlayer = 1000.0f,
	});

	// A disciple that the hand makes by a field walks to it only when it was put more than 5 m from the field's edge. The
	// field is 5 m wide from its middle. The hand puts the villager down where the cursor points, at the middle of the
	// screen, so the field stands at the offset and the villager is put at the middle of the map.
	const auto addInspectScenario = [&all](const char* id, const char* name, float fieldOffset, const char* description,
	                                       const char* expected, std::vector<checks::Check> checkList) {
		all.push_back({
		    .id = id,
		    .name = name,
		    .facet = Facet::Objects,
		    .description = description,
		    .expected = expected,
		    .environment = {.dispenserGrid = false, .cursor = glm::vec2 {0.5f, 0.5f}},
		    .framing = {.shot = Shot::Placed, .eye = {0.0f, 18.0f, -26.0f}, .look = {0.0f, 0.0f, 0.0f}},
		    .objects = {{.type = FieldTypeInfo::Wheat, .offset = {fieldOffset, 0.0f}},
		                {.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 0.0f}, .joinTown = true}},
		    .commands = {{.kind = Kind::HandTake, .delaySeconds = 1.0f, .object = 1},
		                 {.kind = Kind::HandRelease, .delaySeconds = 2.0f}},
		    .townBeliefInPlayer = 1000.0f,
		    .checks = std::move(checkList),
		});
	};
	addInspectScenario(
	    "villagers.disciple_inspect_walk", "A new disciple walks to a thing that is more than 5 m away", -10.2f,
	    "A wheat field of the player's town lies 10.2 m west of the middle of the screen, thus a little more than 5 m from "
	    "its edge (the field is 5 m wide from its middle). A grown villager of the town stands at the middle of the "
	    "screen under the hand. After a second, the hand takes the villager and puts it down where it stands.",
	    "The villager glows and shows the farmer's wheat symbol while the hand holds it. After the hand puts it down, the "
	    "villager walks a short way west, until it is 5 m from the edge of the field, and looks at the field. Then it "
	    "goes to farm the field. The report of the checks passes.",
	    {{.label = "the villager is put down 10.2 m from the middle of the field",
	      .quantity = checks::Quantity::ObjectDistance,
	      .index = 1,
	      .point = {-10.2f, 0.0f},
	      .afterTurns = 40,
	      .atLeast = 10.1,
	      .atMost = 10.3},
	     {.label = "the villager walks to 5 m from the edge of the field",
	      .quantity = checks::Quantity::ObjectDistance,
	      .index = 1,
	      .point = {-10.2f, 0.0f},
	      .afterTurns = 40,
	      .byTurn = 70,
	      .atMost = 10.05}});
	addInspectScenario(
	    "villagers.disciple_inspect_stay", "A new disciple stays when its thing is 5 m away or less", -9.5f,
	    "A wheat field of the player's town lies 9.5 m west of the middle of the screen, thus less than 5 m from its "
	    "edge (the field is 5 m wide from its middle). A grown villager of the town stands at the middle of the screen "
	    "under the hand. After a second, the hand takes the villager and puts it down where it stands.",
	    "The villager glows and shows the farmer's wheat symbol while the hand holds it. After the hand puts it down, the "
	    "villager stays where it was put and looks at the field. Then it goes to farm the field. The report of the "
	    "checks passes.",
	    {{.label = "the villager stays 9.5 m from the middle of the field when the other villager would have walked",
	      .quantity = checks::Quantity::ObjectDistance,
	      .index = 1,
	      .point = {-9.5f, 0.0f},
	      .afterTurns = 50,
	      .atLeast = 9.4,
	      .atMost = 9.6},
	     {.label = "the villager is still 9.5 m from the middle of the field just before it goes to farm",
	      .quantity = checks::Quantity::ObjectDistance,
	      .index = 1,
	      .point = {-9.5f, 0.0f},
	      .afterTurns = 58,
	      .atLeast = 9.4,
	      .atMost = 9.6}});

	// A script gives a villager that it holds an object to hold, as the Land 2 lessons give a builder its heavy mallet
	all.push_back({
	    .id = "villagers.script_carried_mallet",
	    .name = "A villager holds the heavy mallet that a script gives it",
	    .facet = Facet::Objects,
	    .description = "A grown villager of the player's town, held still by a script, stands in the middle of the "
	                   "screen. After a second, the script gives the villager the heavy mallet to hold.",
	    .expected = "The villager stands with empty hands. After a second, the villager holds the heavy mallet in its "
	                "hand, and it keeps the mallet while the script holds it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 4.0f, -7.0f}, .look = {0.0f, 1.0f, 0.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 0.0f}, .joinTown = true, .inScript = true}},
	    .commands = {{.kind = Kind::CallNative,
	                  .delaySeconds = 1.0f,
	                  .script = "SET_OBJECT_CARRYING",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Object, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Integer, .number = 9.0f}}}},
	});

	// The glow of a walking disciple stays on its body, because the frame draws both between the last two turns
	all.push_back({
	    .id = "villagers.disciple_glow_walk",
	    .name = "The glow of a walking disciple",
	    .facet = Facet::Movement,
	    .description = "A grown villager, a trading disciple, stands 15 m to the left of the middle of the screen. After "
	                   "a second, it walks 30 m to the right across the screen, and it walks the same path again every "
	                   "20 seconds. The camera is near the path.",
	    .expected = "The villager glows orange, its puffs turning. While the villager walks, the glow stays on its head "
	                "and moves smoothly with its body. The glow does not go in front of the body or fall behind it, and "
	                "it does not move in small jumps.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 6.0f, -12.0f}, .look = {0.0f, 1.0f, 0.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale,
	                 .offset = {-15.0f, 0.0f},
	                 .yawDegrees = 90.0f,
	                 .walkTo = glm::vec2 {15.0f, 0.0f},
	                 .walkAfterSeconds = 1.0f,
	                 .walkRepeatSeconds = 20.0f,
	                 .disciple = VillagerDisciple::Trader}},
	});

	// A breeder calls the women of its town. Only one woman at a time takes the call.
	all.push_back({
	    .id = "villagers.breeder_call_one_taker",
	    .name = "Only one villager at a time takes the call of a breeder",
	    .facet = Facet::Objects,
	    .description = "Two Celtic huts of the player's town stand in the middle of the screen. A grown man of the town "
	                   "is a breeding disciple and stands between the huts. Three grown women of the town stand within "
	                   "8 metres of him. Best watched at game speed 4.",
	    .expected = "The breeder glows and walks to a spot near a hut, then walks about there and calls. One woman "
	                "goes to him to make love. The two other women do not go to him while the first woman is in the "
	                "call. Before, all three women went to him at the same time.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 26.0f, -40.0f}, .look = {0.0f, 0.0f, 0.0f}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-10.0f, 6.0f}, .yawDegrees = 180.0f},
	                {.type = AbodeInfo::CelticHut, .offset = {10.0f, 6.0f}, .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticForesterMale,
	                 .offset = {0.0f, 0.0f},
	                 .joinTown = true,
	                 .disciple = VillagerDisciple::Breeder},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, -4.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {6.0f, -4.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, -7.0f}, .joinTown = true}},
	    .townBeliefInPlayer = 1000.0f,
	});

	// A villager in the hand over a house of its town shows the town's read-out, and its own home shows that the hand
	// holds it
	all.push_back({
	    .id = "villagers.held_over_house",
	    .name = "A villager held over a house of its town",
	    .facet = Facet::Hand,
	    .description = "Two Celtic huts of the player's town. The first hut stands 20 m to the left, and a grown villager "
	                   "of the town that lives in it stands near it. The second hut stands in the middle of the screen "
	                   "under the hand. After a second, the hand takes the villager and holds it over the second hut for "
	                   "five seconds. Then the hand puts the villager down.",
	    .expected = "While the hand holds the villager over the second hut, the second hut shows the row of little people "
	                "that a knock shows: a gold one for each adult that lives there and a green one for each free place. "
	                "The row grows in and stays while the villager is over the hut. The first hut shows one teal person "
	                "at full size in place of its row, while the hand holds the villager. When the hand puts the "
	                "villager down, the teal person goes at once and the row of the second hut shrinks away after six "
	                "seconds. No knock sound plays and nobody comes out of a hut.",
	    .environment = {.dispenserGrid = false, .cursor = glm::vec2 {0.5f, 0.5f}},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 26.0f, -40.0f}, .look = {0.0f, 0.0f, 0.0f}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-20.0f, 0.0f}, .yawDegrees = 180.0f},
	                {.type = AbodeInfo::CelticHut, .offset = {0.0f, 0.0f}, .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-20.0f, -8.0f}, .joinTown = true, .homeIn = 0}},
	    .commands = {{.kind = Kind::HandTake, .delaySeconds = 1.0f, .object = 2},
	                 {.kind = Kind::HandRelease, .delaySeconds = 5.0f}},
	    .townBeliefInPlayer = 1000.0f,
	});
}
