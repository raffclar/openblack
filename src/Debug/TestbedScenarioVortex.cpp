/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the vortices between the lands: a way out of a land opening on the lake's bank, levelling
// the bank and the water's edge towards their average, and closing again; and the volcano's mouth, which leaves the land
// as it is

#include <string_view>

#include "3D/FlatLand.h"
#include "3D/TempleRoom.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
/// On the lake's south bank: the levelled square takes in the plane, the bank and the shallows
constexpr glm::vec2 k_Lake = flat_land::k_LakeCentre - flat_land::k_MapMiddle;
constexpr glm::vec2 k_OnTheBank = k_Lake - glm::vec2(0.0f, flat_land::k_LakeHalfExtent.y + 5.0f);
/// At the top of the lake's south bank, where the slope begins, in the middle of its land block: the volcano's mouth is
/// only ever opened high above the water (its rock under the land would show through the shallows' clear land as it
/// would in the game), and its hole and ring are only on the block under its middle
constexpr glm::vec2 k_AboveTheBank = k_OnTheBank + glm::vec2(80.0f, -80.0f);
/// Out on the plane, where the land is already flat
constexpr glm::vec2 k_OnThePlane {-120.0f, 60.0f};
/// Pots and trees on a hut 40 m east of the plane's place, and clear of it. The last tree is half a metre from the tree
/// before it, in the same cell.
constexpr std::string_view k_PotPlaceScript = R"(CREATE_POT("-80.00,60.00", 12, 0, 1000)
CREATE_POT("-80.00,40.00", 12, 0, 1000)
CREATE_NEW_TREE(-1, "-80.00,60.00", 5, 1, 0.000000, 1.000000, 1.000000)
CREATE_NEW_TREE(-1, "-84.00,84.00", 5, 1, 0.000000, 1.000000, 1.000000)
CREATE_NEW_TREE(-1, "-84.50,84.00", 5, 1, 0.000000, 1.000000, 1.000000))";

/// Lines of a land's script that make a town far from the testbed's town, and two town centres at the same place.
/// Then they make a temple at that place and a temple 120 m to the north.
constexpr std::string_view k_CentrePlaceScript = R"(CREATE_TOWN(950, "-120.00,-300.00", "NEUTRAL", 7, "NORSE")
CREATE_TOWN_CENTRE(950, "-120.00,-270.00", "NORSE_ABODE_TOWN_CENTRE", 0, 1000, 0)
CREATE_TOWN_CENTRE(950, "-120.00,-270.00", "NORSE_ABODE_TOWN_CENTRE", 0, 1000, 0)
CREATE_CITADEL("-120.00,-270.00", 0, "PLAYER_TWO", 0, 1000)
CREATE_CITADEL("-120.00,-150.00", 0, "PLAYER_TWO", 0, 1000))";

/// Lines of a land's script that make a pot in the middle of the field below and a pot 12 m to one side of it
constexpr std::string_view k_PotOnFieldScript = R"(CREATE_POT("-120.00,20.00", 12, 0, 1000)
CREATE_POT("-120.00,8.00", 12, 0, 1000))";

/// A thing thrown east from where it lies, 6 m up, at 25 m a second and 6 m a second upwards: from 60 m west of a
/// vortex it reaches the vortex's cylinder in about 1.6 seconds, about 3 m above the land
ThrowSetup ThrownIn(size_t object, glm::vec2 from, float delaySeconds)
{
	return {.object = object, .from = from, .height = 6.0f, .velocity = {25.0f, 6.0f, 0.0f}, .delaySeconds = delaySeconds};
}
} // namespace

void testbed_scenarios::AddVortexScenarios(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "story.vortex_levels_the_bank",
	    .name = "A vortex out of the land levels the lake's bank",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the lake's south bank after a second, as a land's script opens one, "
	                   "and another out on the flat plane; both are told to fade out 20 seconds after they open.",
	    .expected =
	        "For 2 seconds after each opens nothing happens; then over 5 seconds the bank and the water's edge in "
	        "an 11 by 11 cell square round the first are pulled towards the square's average height, the slope "
	        "easing out as it goes, wholly within 50 of the middle and less towards 56; the plane's stays flat. "
	        "Fading out does not undo it: the levelled bank stays after the vortices have gone, 7 seconds after "
	        "they were told to fade out. Each opens a hole in its land block under its middle, the swirl showing through it, "
	        "with its ring of light and glow on the ground.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_OnTheBank, k_OnThePlane, k_Lake}, .distance = 0.8f},
	    .vortices = {{.type = VortexType::In, .offset = k_OnTheBank, .delaySeconds = 1.0f, .fadeOutAfterSeconds = 20.0f},
	                 {.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f, .fadeOutAfterSeconds = 20.0f}},
	});

	all.push_back({
	    .id = "story.vortex_levels_under_the_living",
	    .name = "The living go down with the land a vortex levels",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the lake's south bank after a second, as Land 1's opens beside the "
	                   "fisherman's wife waiting on the cliff. On the slope above it, within the square it levels, a "
	                   "villager stands still held by a script, a cow grazes, and an oak and a hut stand.",
	    .expected = "As the bank is levelled over 5 seconds, the villager and the cow go down (or up) with the land under "
	                "them, their feet and shadows on the ground the whole time, never floating. The oak and the hut keep "
	                "the height they were put at, as in the game, which draws them where they were made.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnTheBank.x - 30.0f, 13.0f, k_OnTheBank.y - 22.0f},
	                .look = {k_OnTheBank.x - 8.0f, 3.0f, k_OnTheBank.y - 22.0f}},
	    .objects = {{.type = VillagerInfo::NorseHousewifeFemale,
	                 .offset = k_OnTheBank + glm::vec2(-8.0f, -18.0f),
	                 .indestructible = true,
	                 .inScript = true},
	                {.type = AnimalInfo::Cow, .offset = k_OnTheBank + glm::vec2(-8.0f, -25.0f), .living = true},
	                {.type = TreeInfo::Oak, .offset = k_OnTheBank + glm::vec2(-8.0f, -11.0f)},
	                {.type = AbodeInfo::NorseHut, .offset = k_OnTheBank + glm::vec2(-8.0f, -34.0f), .yawDegrees = 90.0f}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnTheBank, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "story.creature_puts_down_actor",
	    .name = "A creature puts a villager down on land a vortex levelled",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the lake's south bank after a second, as Land 1's opens beside the "
	                   "fisherman's wife on the cliff. On the slope above, within the square it levels but beyond its "
	                   "pull, two villagers stand still held by a script: on the right one the script has said can't be "
	                   "picked up or moved, as the wife is while she waits for the player; on the left one it has let "
	                   "be picked up, as the wife is after the rescue's first cinema. When the land is level the tiger "
	                   "tries to pick up the right one, then picks up the left one and puts her down; a while later it "
	                   "picks her up again and throws her a little way along the slope.",
	    .expected = "Both go down with the land as it is levelled. The tiger can't pick up the right one: it gives up at "
	                "once and she stays where she stands. Each time the left one is put down or thrown she falls to the "
	                "levelled land and stands on it, her feet and shadow on the ground, never floating at the height the "
	                "land had before.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnTheBank.x - 30.0f, 14.0f, k_OnTheBank.y - 52.0f},
	                .look = {k_OnTheBank.x - 8.0f, 6.0f, k_OnTheBank.y - 44.0f}},
	    .creatures = {{.species = CreatureType::Tiger,
	                   .offset = k_OnTheBank + glm::vec2(-8.0f, -60.0f),
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true,
	                   .pauseMind = true}},
	    .objects = {{.type = VillagerInfo::NorseHousewifeFemale,
	                 .offset = k_OnTheBank + glm::vec2(-8.0f, -44.0f),
	                 .indestructible = true,
	                 .inScript = true},
	                {.type = VillagerInfo::NorseHousewifeFemale,
	                 .offset = k_OnTheBank + glm::vec2(-8.0f, -38.0f),
	                 .indestructible = true,
	                 .inScript = true,
	                 .cannotBePickedUp = true,
	                 .immovable = true}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnTheBank, .delaySeconds = 1.0f}},
	    .commands = {{.kind = Command::Kind::PickUp, .creature = 0, .delaySeconds = 9.0f, .waitUntilFree = true, .object = 1},
	                 {.kind = Command::Kind::PutDown, .creature = 0, .delaySeconds = 1.0f, .waitUntilFree = true},
	                 {.kind = Command::Kind::PickUp, .creature = 0, .delaySeconds = 2.0f, .waitUntilFree = true, .object = 0},
	                 {.kind = Command::Kind::PutDown, .creature = 0, .delaySeconds = 1.0f, .waitUntilFree = true},
	                 {.kind = Command::Kind::PickUp, .creature = 0, .delaySeconds = 4.0f, .waitUntilFree = true, .object = 0},
	                 {.kind = Command::Kind::ThrowAt,
	                  .creature = 0,
	                  .delaySeconds = 1.0f,
	                  .waitUntilFree = true,
	                  .point = k_OnTheBank + glm::vec2(-14.0f, -58.0f)}},
	});

	all.push_back({
	    .id = "story.vortex_under_the_hand",
	    .name = "The hand held over an open vortex",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane after a second, with nothing near it. The camera looks "
	                   "down on its middle, and the cursor stays in the middle of the window, so the hand is over the "
	                   "vortex the whole time.",
	    .expected = "The pointer picks the vortex, but the hand does not take it and holds nothing. The hand stays at its "
	                "height over the land and does not rest on the funnel. A click with the hand there does not pick the "
	                "vortex up.",
	    .environment = {.dispenserGrid = false, .cursor = glm::vec2(0.5f, 0.5f)},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x, 40.0f, k_OnThePlane.y - 30.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "story.vortex_pulls_things_in",
	    .name = "A vortex out of the land pulls things in",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane after a second, as Land 1's opens for the player to "
	                   "leave by. Within 25 m of it stand a villager held by a script, a cow, an oak, a rock, a pile of "
	                   "food and a hut; a second cow grazes 45 m to the east.",
	    .expected = "Nothing is taken while the vortex fades in (7 seconds). Once it is fully open, the villager, the cow, "
	                "the oak and the rock leave the land at once and are drawn round the middle, slowly at first, faster "
	                "and faster as they come nearer, rising or sinking onto the funnel, tumbling, and gone into the "
	                "middle about 8 seconds after each was taken. The pile gives up pots of food, a smaller pot every few "
	                "turns, that go the same way, until it is empty. The hut stays, and so does the far cow: the vortex "
	                "only reaches 30 m along its sides (42 m to its corners). The crossing file vortex.txt in the "
	                "profile's saved games gets one line for each thing taken.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 30.0f, 45.0f, k_OnThePlane.y - 60.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = VillagerInfo::NorseHousewifeFemale,
	                 .offset = k_OnThePlane + glm::vec2(-10.0f, 8.0f),
	                 .inScript = true},
	                {.type = AnimalInfo::Cow, .offset = k_OnThePlane + glm::vec2(12.0f, -6.0f)},
	                {.type = TreeInfo::Oak, .offset = k_OnThePlane + glm::vec2(6.0f, 14.0f)},
	                {.type = MobileStaticInfo::Rock, .offset = k_OnThePlane + glm::vec2(-14.0f, -10.0f)},
	                {.type = PotInfo::MagicFood, .offset = k_OnThePlane + glm::vec2(0.0f, -18.0f), .amount = 1000},
	                {.type = AbodeInfo::NorseHut, .offset = k_OnThePlane + glm::vec2(20.0f, 18.0f), .yawDegrees = 90.0f},
	                {.type = AnimalInfo::Cow, .offset = k_OnThePlane + glm::vec2(45.0f, 0.0f), .living = true}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "story.vortex_throws_things_out",
	    .name = "A vortex into the land throws out what crossed",
	    .facet = Facet::Miracles,
	    .description = "A vortex into a land opens on the flat plane after a second, as Land 2's opens when the player "
	                   "arrives, with a crossing file written as Land 1's vortex would have left it: a villager, two "
	                   "cows, a sheep and a crow, an oak, a rock, a pot of food and a dead tree. A hut stands 40 m off; "
	                   "the animals gather 30 m to the south, kept within 27 m and 48 m as Land 2's script says. It is "
	                   "told to fade out 3 seconds after it opens, long before all are out.",
	    .expected = "Every fifth of a second, in a random direction, something is thrown out of the vortex about 16 m from "
	                "its middle, flying 8 to 13 m a second outwards and 10 to 15 upwards, tumbling: first the file's "
	                "things, each where it lay about the old vortex (the dead tree is whole, at its model's size), then "
	                "new villagers until 30 have come out, every fifth a child. The villagers join the hut's town; the "
	                "two cows gather as one flock, the sheep in a new one. The crow joins a new flock too, but the "
	                "vortex does not throw it: it flies off on its own, as each bird does. Nothing thrown out can be "
	                "destroyed while the vortex lasts. Though told to fade out, the vortex stays open until the last "
	                "villager is out, then fades over 5 seconds and goes 7 seconds after the last.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 40.0f, 50.0f, k_OnThePlane.y - 70.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = AbodeInfo::NorseHut, .offset = k_OnThePlane + glm::vec2(40.0f, 0.0f), .yawDegrees = 90.0f}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_OnThePlane,
	                  .delaySeconds = 1.0f,
	                  .fadeOutAfterSeconds = 3.0f,
	                  .crossingLines = {"CREATE_TOWN_VILLAGER(-1, \"-10.00,8.00\", NORSE_FARMER, 30)",
	                                    "CREATE_NEW_ANIMAL(\"12.00,-6.00\", 8, -1, -1, 6)",
	                                    "CREATE_NEW_ANIMAL(\"10.00,-9.00\", 8, -1, -1, 3)",
	                                    "CREATE_NEW_ANIMAL(\"-4.00,12.00\", 4, -1, -1, 2)",
	                                    "CREATE_NEW_ANIMAL(\"-8.00,-14.00\", 11, -1, -1, 2)",
	                                    "CREATE_NEW_TREE(-1, \"6.00,14.00\", 5, 1, 0.000000, 0.800000, 1.000000)",
	                                    // NOLINTNEXTLINE(bugprone-suspicious-missing-comma): the parts make one line
	                                    "CREATE_MOBILE_STATIC(\"-14.00,-10.00\", 2, 0.000000, 0.000000, 0.500000, 0.000000, "
	                                    "1.000000)",
	                                    "CREATE_POT(\"0.00,-18.00\", 12, 0, 1000)",
	                                    "CREATE_DEAD_TREE(\"8.00,-12.00\", \"NEUTRAL\", 5, 1.000000, 0.000000, 1.000000, "
	                                    "0.000000)"},
	                  .gatheringOffset = k_OnThePlane + glm::vec2(0.0f, -30.0f),
	                  .flockDistance = 27.0f,
	                  .flockRadius = 48.0f}},
	});

	all.push_back({
	    .id = "story.vortex_newcomers_wait_in_a_crowd",
	    .name = "Newcomers from a vortex wait in a crowd",
	    .facet = Facet::Miracles,
	    .description = "A vortex into a land opens on the flat plane after a second, as on the Land 2 arrival. A script "
	                   "holds an empty flock at the vortex and gives it to the vortex. A hut stands 40 m off. The vortex "
	                   "is told to fade out 15 seconds after it opens, and the script breaks up the crowd after 70 "
	                   "seconds.",
	    .expected = "The vortex throws out the farmer of the file and 29 new villagers. Each one joins the hut's town as a "
	                "disciple from the vortex and goes into the crowd. When a villager lands, it stands still where it "
	                "came down. It stands for up to 50 seconds as a new villager, then it stands in the crowd and plays "
	                "the crowd animations. None walks away while the crowd lasts. After 70 seconds the crowd breaks up: "
	                "each villager stops as a disciple and goes back to the life of its town.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 40.0f, 50.0f, k_OnThePlane.y - 70.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = AbodeInfo::NorseHut, .offset = k_OnThePlane + glm::vec2(40.0f, 0.0f), .yawDegrees = 90.0f}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_OnThePlane,
	                  .delaySeconds = 1.0f,
	                  .fadeOutAfterSeconds = 15.0f,
	                  .crossingLines = {"CREATE_TOWN_VILLAGER(-1, \"-10.00,8.00\", NORSE_FARMER, 30)"},
	                  .crowdForSeconds = 70.0f}},
	});

	// On the third land, 40 m west of the player's first town, from the middle of the land
	static constexpr glm::vec2 k_LandThreeVortex {508.0f, 557.0f};
	all.push_back({
	    .id = "story.l3_vortex_town_villagers",
	    .name = "Story: villagers that crossed from the second land come out into the towns of the third land",
	    .facet = Facet::Story,
	    .description = "The third land loads with its own scripts. A vortex into the land opens 40 m west of the player's "
	                   "first town after a second, with a crossing file as the vortex out of the second land writes it: "
	                   "a Norse farmer of town 0 by its tribe and job, and a shepherd of no tribe by its row of the "
	                   "villagers' table and of no town. The vortex is told to fade out 3 seconds after it opens.",
	    .expected = "The vortex throws out the farmer and the shepherd first, each where it was about the old vortex. The "
	                "farmer joins the town with the number 0, the player's first town. The shepherd joins the town "
	                "nearest to it, which is also the player's first town. Then new villagers come out until 30 have come "
	                "out.",
	    .environment = {.land = Land::Story, .storyLand = "Land3.txt", .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_LandThreeVortex - glm::vec2(30.0f), k_LandThreeVortex + glm::vec2(50.0f, 30.0f)}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_LandThreeVortex,
	                  .delaySeconds = 1.0f,
	                  .fadeOutAfterSeconds = 3.0f,
	                  .crossingLines = {"CREATE_TOWN_VILLAGER(0, \"-10.00,8.00\", NORSE_FARMER, 30)",
	                                    "CREATE_SPECIAL_TOWN_VILLAGER(-1, \"8.00,-10.00\", 74, 40)"}}},
	});

	// The third land's arrival vortex in the player's valley, from the middle of the land
	static constexpr glm::vec2 k_LandThreeArrival {690.39f, 590.5f};
	all.push_back({
	    .id = "story.l3_arrival_vortex_spread",
	    .name = "Story: the third land's arrival vortex spreads the animals and lets the villagers join the town",
	    .facet = Facet::Story,
	    .description = "The third land loads with its own scripts. A vortex into the land opens in the player's valley, "
	                   "where the arrival opens it, after a second, with the arrival's values: the gathering place is the "
	                   "vortex, the distance 20, the radius 80, and no flock for the people. Its crossing file is as the "
	                   "vortex out of the second land writes it when two cows and two villagers go in. The vortex is told "
	                   "to fade out 15 seconds after it opens, as the arrival does.",
	    .expected = "The vortex throws out the two cows and the two villagers first, then new villagers until 30 have "
	                "come out. The two cows gather as one flock at the vortex, kept within 20 and 80. The villagers go "
	                "in no flock: each one joins the player's first town, the nearest town, and then walks about as a "
	                "villager of that town.",
	    .environment = {.land = Land::Story, .storyLand = "Land3.txt", .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_LandThreeArrival - glm::vec2(60.0f), k_LandThreeArrival + glm::vec2(60.0f)}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_LandThreeArrival,
	                  .delaySeconds = 1.0f,
	                  .fadeOutAfterSeconds = 15.0f,
	                  .crossingLines = {"CREATE_NEW_ANIMAL(\"3.00,3.00\", 8, -1, -1, 22)",
	                                    "CREATE_NEW_ANIMAL(\"3.00,3.00\", 8, -1, -1, 25)",
	                                    "CREATE_TOWN_VILLAGER(-1, \"18.78,1.98\", NORSE_FARMER, 37)",
	                                    "CREATE_TOWN_VILLAGER(-1, \"3.33,2.98\", NORSE_HOUSEWIFE, 20)"},
	                  .gatheringOffset = k_LandThreeArrival,
	                  .flockDistance = 20.0f,
	                  .flockRadius = 80.0f}},
	});

	all.push_back({
	    .id = "story.vortex_throws_out_the_last_crossing",
	    .name = "A vortex into the land throws out the last crossing",
	    .facet = Facet::Miracles,
	    .description = "A vortex into a land opens on the flat plane after a second, as Land 2's opens when the player "
	                   "arrives, reading the crossing file as the last vortex out of a land left it in this profile's "
	                   "saved games (play Land 1 to its vortex first, or any scenario whose vortex takes things). A hut "
	                   "stands 40 m off; the animals gather 30 m to the south.",
	    .expected = "Everything the last vortex out of a land took comes out, a thing every fifth of a second, each where it "
	                "lay about that vortex, thrown out about 16 m from the middle: villagers, animals of every kind at "
	                "their ages, trees, rocks and other statics at the height they were put down at (one for a pile of "
	                "identical ones), a rock that was a player's artefact still that player's artefact of the same worth, "
	                "and miracle globes holding the same miracle. Then new villagers until 30 have come out.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 40.0f, 50.0f, k_OnThePlane.y - 70.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = AbodeInfo::NorseHut, .offset = k_OnThePlane + glm::vec2(40.0f, 0.0f), .yawDegrees = 90.0f}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_OnThePlane,
	                  .delaySeconds = 1.0f,
	                  .gatheringOffset = k_OnThePlane + glm::vec2(0.0f, -30.0f),
	                  .flockDistance = 27.0f,
	                  .flockRadius = 48.0f}},
	});

	all.push_back({
	    .id = "story.vortex_opens_a_hole",
	    .name = "A vortex out of the land opens a hole in it",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane after a second, seen from close above, and is told "
	                   "to fade out 40 seconds after it opens.",
	    .expected = "For 2 seconds nothing shows; then over 5 seconds a hole opens in the land from the swirl's darkest "
	                "strokes outwards until the whole disc, 45 across, is open, the spinning funnel showing down through "
	                "it over the sea's colour, with a ring of light laid on the land around it, the glow on the ground "
	                "and the stars spinning over it. The hole ends at the edge of its land block. Fading out closes it "
	                "again over 5 seconds.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 25.0f, 60.0f, k_OnThePlane.y - 70.0f},
	                .look = {k_OnThePlane.x - 25.0f, 0.0f, k_OnThePlane.y + 10.0f}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f, .fadeOutAfterSeconds = 40.0f}},
	});

	all.push_back({
	    .id = "story.vortex_effects_frames",
	    .name = "An open vortex close up, its swirl and stars stepped in the drawn frames",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane after a second, seen from close above with the camera "
	                   "still, and stays open. Its swirl and the stars over it step no more often than 60 times a second, "
	                   "each step by all the game time since the last.",
	    .expected = "The funnel spins and the stars over the hole turn as they do at 60 frames a second, also at hundreds "
	                "of frames a second. They do not flicker more at a high frame rate. Their random numbers are only "
	                "this computer's, so the world stays the same.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x, 45.0f, k_OnThePlane.y - 45.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "audio.vortex_hum_comes_back_near",
	    .name = "The hum of a vortex comes back when the camera comes back near",
	    .facet = Facet::Audio,
	    .description = "A way out of a land opens on the flat plane after a second, seen from 370 m away, and hums. After 6 "
	                   "seconds the camera goes 900 m away, and after 6 more seconds it comes back near the vortex.",
	    .expected = "The hum starts as the vortex opens. Far away the audio stops it. When the camera comes back near, "
	                "the hum plays again from its start, as the game does: its particle asks for the hum in each turn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x, 120.0f, k_OnThePlane.y - 355.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	    .commands = {{.kind = Command::Kind::CameraLooksAt,
	                  .delaySeconds = 6.0f,
	                  .point = k_OnThePlane + glm::vec2(0.0f, -900.0f)},
	                 {.kind = Command::Kind::CameraLooksAt, .delaySeconds = 6.0f, .point = k_OnThePlane}},
	});

	all.push_back({
	    .id = "audio.vortex_hum_after_the_temple",
	    .name = "The hum of a vortex comes back after the temple",
	    .facet = Facet::Audio,
	    .description =
	        "A way out of a land opens on the flat plane after a second, near the player's temple, and hums. After 5 "
	        "seconds the player goes into the temple's main room, and after 10 more seconds the player leaves "
	        "the temple.",
	    .expected =
	        "The hum starts as the vortex opens. In the temple the first turn of the temple's music stops every "
	        "sound effect, and the hum too. When the player is out of the temple and the camera is near the "
	        "vortex again, the hum plays again from its start, as the game does: its particle asks for the hum in each turn.",
	    .environment = {.dispenserGrid = false, .temple = glm::vec2(0.0f)},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x, 120.0f, k_OnThePlane.y - 355.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	    .commands = {{.kind = Command::Kind::EnterTemple, .delaySeconds = 5.0f, .value = static_cast<size_t>(TempleRoom::Main)},
	                 {.kind = Command::Kind::EnterTemple,
	                  .delaySeconds = 10.0f,
	                  .value = static_cast<size_t>(TempleRoom::Unknown)}},
	});

	all.push_back({
	    .id = "audio.vortex_hum_stops_far_away",
	    .name = "The hum of a vortex stops far away",
	    .facet = Facet::Audio,
	    .description = "A way out of a land opens on the flat plane after a second, seen from 370 m away. Its hum has full "
	                   "volume up to 200 m. From 200 m to 400 m it is 200 / (200 + 2 * (distance - 200)) of full volume. "
	                   "Past 400 m it is silent.",
	    .expected =
	        "The hum starts at 0.37 of its full volume as the vortex opens, and is louder as the camera comes "
	        "nearer: full volume at 200 m and nearer, half at 300 m. Move the camera back past 400 m from the "
	        "vortex: the hum stops at once and the debug log (audio) says why. When the camera comes back nearer "
	        "than 400 m, the hum plays again from its start, as the game does: its particle asks for the hum in each turn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x, 120.0f, k_OnThePlane.y - 355.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "story.vortex_effects_go_far_away",
	    .name = "The stars and the glow of a vortex go when the camera is far away",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane after a second, seen from 900 m away. After 6 seconds "
	                   "the camera comes near the vortex, and after 6 more seconds it goes back to 900 m. The land draws "
	                   "the things on its blocks within 700 m of the camera only, and only the draw of a vortex shows the "
	                   "stars over it and the glow on the ground.",
	    .expected = "From 900 m the stars and the glow do not show. The land draws the vortex's block with its coarse "
	                "texture alone, so the hole moves as the game's does (vanilla-bugs row 2230): the land covers the "
	                "swirl and the flat ring shows. Near the vortex the swirl turns in the hole, the stars rise and turn "
	                "over it and the glow lights the ground. Back at 900 m the stars and the glow go: they do not stay in "
	                "the picture without movement.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x, 300.0f, k_OnThePlane.y - 850.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	    .commands = {{.kind = Command::Kind::CameraLooksAt, .delaySeconds = 6.0f, .point = k_OnThePlane},
	                 {.kind = Command::Kind::Reframe, .delaySeconds = 6.0f}},
	});

	// The first land's way out, where its script opens it, from the middle of the land
	static constexpr glm::vec2 k_LandOneVortex = glm::vec2(1700.2f, 2520.2f) - glm::vec2(2240.0f, 2640.0f);
	all.push_back({
	    .id = "story.vortex_far_flat_ring",
	    .name = "Story: far from the camera, the first land's vortex shows as a flat ring",
	    .facet = Facet::Miracles,
	    .description = "The first land loads with its own scripts. Its way out opens where the land's script opens it, "
	                   "after a second, seen from 1000 m away. After 10 seconds the camera comes near the vortex, and "
	                   "after 8 more seconds it goes back to 1000 m. Past the land's texture line, the game draws the "
	                   "vortex's block with its coarse texture alone, and finds the hole from that texture's coordinates.",
	    .expected = "Near the vortex, the funnel spins down through the hole in the land, under the ring and the stars. "
	                "From 1000 m the hole is not under the vortex: the land covers the funnel and the flat ring of the "
	                "vortex shows on it. Where the coarse page puts it, a part of a larger hole can show elsewhere on "
	                "the block. The game does the same (vanilla-bugs row 2230, kept).",
	    .environment = {.land = Land::Story, .storyLand = "Land1.txt", .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_LandOneVortex.x, 350.0f, k_LandOneVortex.y - 950.0f},
	                .look = {k_LandOneVortex.x, 0.0f, k_LandOneVortex.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_LandOneVortex, .delaySeconds = 1.0f}},
	    .commands = {{.kind = Command::Kind::CameraLooksAt, .delaySeconds = 10.0f, .point = k_LandOneVortex},
	                 {.kind = Command::Kind::Reframe, .delaySeconds = 8.0f}},
	});

	all.push_back({
	    .id = "story.volcano_vortex_keeps_the_land",
	    .name = "The volcano's mouth leaves the land as it is",
	    .facet = Facet::Miracles,
	    .description = "The glowing mouth of a volcano is opened at the top of the lake's south bank, out of the water, "
	                   "as the last land's script opens one on its mountain.",
	    .expected = "It starts fully open and the slope of the bank under it is kept: the volcano's mouth never levels "
	                "the land. Its fiery hole, ring and glow show on the ground and it rumbles.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_AboveTheBank, k_Lake}, .distance = 0.8f},
	    .vortices = {{.type = VortexType::Volcano, .offset = k_AboveTheBank, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "story.vortex_takes_what_is_thrown_in",
	    .name = "A vortex out of the land takes what is thrown into it",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane at once, as Land 1's opens for the player to leave by, "
	                   "with two rocks, a villager and a cow lying 60 m to its west, out of its reach. The player's hand "
	                   "throws the first rock at it from where it lies 3 seconds in, while it still fades in; then, once "
	                   "it is fully open, the second rock at 9 seconds and the villager at 10, and the cow at 11 from "
	                   "40 m off.",
	    .expected = "The vortex's unseen cylinder (20 m round its middle, 60 m high) is in the way of what flies from the "
	                "moment it is made: the first rock strikes it and is slowed in it, but nothing is taken while the vortex "
	                "fades in; the rock is still rolling inside the cylinder when the vortex opens fully, about 7 seconds "
	                "in, and is taken at once. The second rock, the villager and the cow are each taken as they strike "
	                "the cylinder, still flying: they leave the physics there and are drawn round the middle from that "
	                "place at the speed they flew with, curving into the swirl rather than falling, and are gone into "
	                "the middle some seconds later. Each gets its line in the crossing file.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 30.0f, 40.0f, k_OnThePlane.y - 75.0f},
	                .look = {k_OnThePlane.x - 20.0f, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = MobileStaticInfo::Rock, .offset = k_OnThePlane + glm::vec2(-60.0f, 6.0f)},
	                {.type = MobileStaticInfo::Rock, .offset = k_OnThePlane + glm::vec2(-60.0f, 2.0f)},
	                {.type = VillagerInfo::NorseHousewifeFemale, .offset = k_OnThePlane + glm::vec2(-60.0f, -2.0f)},
	                {.type = AnimalInfo::Cow, .offset = k_OnThePlane + glm::vec2(-60.0f, -6.0f)}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane}},
	    .throws = {ThrownIn(0, k_OnThePlane + glm::vec2(-60.0f, 6.0f), 3.0f),
	               ThrownIn(1, k_OnThePlane + glm::vec2(-60.0f, 2.0f), 9.0f),
	               ThrownIn(2, k_OnThePlane + glm::vec2(-60.0f, -2.0f), 10.0f),
	               ThrownIn(3, k_OnThePlane + glm::vec2(-40.0f, -6.0f), 11.0f)},
	});

	all.push_back({
	    .id = "story.vortex_throws_back_the_indestructible",
	    .name = "A vortex out of the land throws back a thing that a script made indestructible",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane after a second, as Land 1's opens for the player to "
	                   "leave by. Within 15 m of it lie two rocks: a script made the first one indestructible, the "
	                   "second one is a plain rock.",
	    .expected = "Once the vortex is fully open, both rocks are drawn round and in. The plain rock goes into the "
	                "middle and is gone. The indestructible rock does not cross: at the middle it is thrown back out at "
	                "a random angle, at two times the speeds of the things that the vortex lets out, and it lands some "
	                "hundreds of metres away.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 30.0f, 45.0f, k_OnThePlane.y - 60.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = MobileStaticInfo::Rock, .offset = k_OnThePlane + glm::vec2(-12.0f, 6.0f), .indestructible = true},
	                {.type = MobileStaticInfo::Rock, .offset = k_OnThePlane + glm::vec2(10.0f, -8.0f)}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane, .delaySeconds = 1.0f}},
	});

	all.push_back({
	    .id = "story.vortex_takes_a_reward_chest",
	    .name = "A vortex out of the land takes a reward chest",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane at once, as Land 1's opens for the player to leave by. "
	                   "A closed reward chest of food for the player stands on the land 60 m to its west, out of its "
	                   "reach. The player's hand throws the chest at the vortex 9 seconds in, once the vortex is fully "
	                   "open.",
	    .expected = "The chest strikes the vortex's cylinder as it flies and the vortex takes it. The chest is drawn round "
	                "the middle and goes into the middle some seconds later. The crossing file vortex.txt in the "
	                "profile's saved games gets one line for the chest: CREATE_REWARD_CHEST with its place, its kind (4), "
	                "its player (0) and its angle. This line is openblack's own (deviation: the game writes a line that "
	                "the next land cannot read). Play the scenario that throws out the last crossing after it: the same "
	                "chest comes out, closed, for the same player, and opens when the player taps it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 30.0f, 40.0f, k_OnThePlane.y - 75.0f},
	                .look = {k_OnThePlane.x - 20.0f, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane}},
	    .rewards = {{.type = RewardObjectInfo::MediumFood, .offset = k_OnThePlane + glm::vec2(-60.0f, 0.0f), .fromSky = false}},
	    .throws = {{.object = 0,
	                .reward = true,
	                .from = k_OnThePlane + glm::vec2(-60.0f, 0.0f),
	                .height = 6.0f,
	                .velocity = {25.0f, 6.0f, 0.0f},
	                .delaySeconds = 9.0f}},
	});

	all.push_back({
	    .id = "story.vortex_throws_out_a_reward_chest",
	    .name = "A vortex into the land throws out a reward chest that crossed",
	    .facet = Facet::Miracles,
	    .description = "A vortex into a land opens on the flat plane after a second, as Land 2's opens when the player "
	                   "arrives, with a crossing file that holds a closed reward chest of food for the player and a cow. A "
	                   "hut stands 40 m off.",
	    .expected =
	        "The chest comes out first, thrown out of the vortex about 16 m from its middle, tumbling, and lands "
	        "closed. It is the same chest that the old land's vortex took: the same kind, for the same player, "
	        "in the hut's town, the vortex's town (deviation: the game makes a thing of other data). The player taps it "
	        "and it opens and gives its food. Then the cow comes out, then new villagers until 30 have come out.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 40.0f, 50.0f, k_OnThePlane.y - 70.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = AbodeInfo::NorseHut, .offset = k_OnThePlane + glm::vec2(40.0f, 0.0f), .yawDegrees = 90.0f}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_OnThePlane,
	                  .delaySeconds = 1.0f,
	                  .crossingLines = {"CREATE_REWARD_CHEST(\"-20.46,0.00\", 4, 0, 0.500000)",
	                                    "CREATE_NEW_ANIMAL(\"12.00,-6.00\", 8, -1, -1, 6)"},
	                  .gatheringOffset = k_OnThePlane + glm::vec2(0.0f, -30.0f),
	                  .flockDistance = 27.0f,
	                  .flockRadius = 48.0f}},
	    .checks = {{.label = "the chest comes out in the town of the vortex",
	                .quantity = checks::Quantity::RewardChestsInATown,
	                .afterTurns = 10,
	                .byTurn = 100,
	                .atLeast = 1.0}},
	});

	all.push_back({
	    .id = "story.vortex_throws_out_a_football",
	    .name = "A vortex into the land throws out a football that crossed",
	    .facet = Facet::Miracles,
	    .description = "A vortex into a land opens on the flat plane after a second, as Land 2's opens when the player "
	                   "arrives, with a crossing file that holds the line of a football that the old land's vortex took: "
	                   "a plain loose object line with the row of the football's record (-3324), and a cow.",
	    .expected = "A thing with the football's model comes out first, thrown out of the vortex about 16 m from its "
	                "middle, tumbling, and lands. It has the size and the weight of the football, but it is a plain loose "
	                "object, not a football: no town plays with it and the inspector calls it a MobileObject of the "
	                "football record. This is the game's own result (vanilla-bugs 925, kept). Then the cow comes out, "
	                "then new villagers until 30 have come out.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 40.0f, 50.0f, k_OnThePlane.y - 70.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .vortices = {{.type = VortexType::Out,
	                  .offset = k_OnThePlane,
	                  .delaySeconds = 1.0f,
	                  .crossingLines = {"CREATE_MOBILEOBJECT(\"-20.46,0.00\", -3324, 500, 1000)",
	                                    "CREATE_NEW_ANIMAL(\"12.00,-6.00\", 8, -1, -1, 6)"},
	                  .gatheringOffset = k_OnThePlane + glm::vec2(0.0f, -30.0f),
	                  .flockDistance = 27.0f,
	                  .flockRadius = 48.0f}},
	});

	all.push_back({
	    .id = "story.vortex_creature_keeps_clear",
	    .name = "The creature walks round a vortex out of the land",
	    .facet = Facet::Miracles,
	    .description = "A way out of a land opens on the flat plane, as Land 1's opens for the player to leave by. The "
	                   "player's creature, off the leash and not let through by a script, stands 70 m south of it and "
	                   "after 2 seconds walks to a point 70 m north of it, straight through the vortex's middle, and "
	                   "then back.",
	    .expected = "Both ways the creature walks round the vortex, keeping about 20 m (the vortex's unseen cylinder) "
	                "plus part of its own reach from the middle, and is never taken in. A creature on the leash that a "
	                "script has let through, or one a script controls, would walk straight in instead.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 90.0f, 80.0f, k_OnThePlane.y - 40.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y}},
	    .creatures = {{.offset = k_OnThePlane + glm::vec2(0.0f, -70.0f), .facingDegrees = 180.0f, .pauseMind = true}},
	    .vortices = {{.type = VortexType::In, .offset = k_OnThePlane}},
	    .commands = {{.kind = Command::Kind::WalkTo, .delaySeconds = 2.0f, .point = k_OnThePlane + glm::vec2(0.0f, 70.0f)},
	                 {.kind = Command::Kind::WalkTo,
	                  .delaySeconds = 1.0f,
	                  .waitUntilFree = true,
	                  .point = k_OnThePlane + glm::vec2(0.0f, -70.0f)}},
	});

	all.push_back({
	    .id = "story.pot_place_free_of_buildings",
	    .name = "A land's script makes pots and trees only clear of buildings",
	    .facet = Facet::Miracles,
	    .description =
	        "A hut stands on the flat plane. Lines of a land's script then make a pot in the middle of the hut "
	        "and a pot 20 m to one side of it, a tree in the middle of the hut and a tree 24 m to the other "
	        "side, and a second tree half a metre from that tree in the same cell. A crossing pot that a vortex writes "
	        "comes back through the same lines.",
	    .expected =
	        "Only the pot to the side of the hut and the first tree away from it are made. The game makes a tree, a pot "
	        "or an object from a land's script only where a circle of half a unit touches no outline of a fixed "
	        "thing in its cell (or on water): the hut's outline stops the pot and the tree on it, and the first "
	        "tree's small trunk circle stops the second tree. map.free tells the same for each place.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x + 10.0f, 40.0f, k_OnThePlane.y - 50.0f},
	                .look = {k_OnThePlane.x + 40.0f, 0.0f, k_OnThePlane.y}},
	    .objects = {{.type = AbodeInfo::NorseHut, .offset = k_OnThePlane + glm::vec2(40.0f, 0.0f), .yawDegrees = 90.0f}},
	    .landScript = k_PotPlaceScript,
	});

	all.push_back({
	    .id = "story.pot_refused_on_field",
	    .name = "A land's script makes no pot on a field",
	    .facet = Facet::Miracles,
	    .description = "A field of wheat lies on the flat plane. Lines of a land's script then make a pot in the middle "
	                   "of the field and a pot 12 m to one side of it.",
	    .expected = "Only the pot to the side of the field is made. A field stands in each map cell that its outline "
	                "covers, as the other buildings do, so map.cell at the field gives the field, and the place test "
	                "finds the outline of the field's model under the first pot. map.free tells the same for each place.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_OnThePlane.x - 20.0f, 30.0f, k_OnThePlane.y - 80.0f},
	                .look = {k_OnThePlane.x, 0.0f, k_OnThePlane.y - 46.0f}},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = k_OnThePlane + glm::vec2(0.0f, -40.0f)}},
	    .landScript = k_PotOnFieldScript,
	});

	all.push_back({
	    .id = "story.centre_and_temple_need_room",
	    .name = "A land's script makes a town centre or a temple only where no building is in its way",
	    .facet = Facet::Story,
	    .description = "Lines of a land's script make a town on the flat plane, far from the testbed's town. Then they "
	                   "make two town centres at the same place, a temple at that place and a temple 120 m to the north.",
	    .expected = "The game makes the first town centre and the temple to the north. The first centre is in the way "
	                "of the second centre and of the first temple, so the game does not make them. The log has a "
	                "line for each one that the script does not make.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {-260.0f, 150.0f, -400.0f}, .look = {-170.0f, 0.0f, -210.0f}},
	    .landScript = k_CentrePlaceScript,
	});

	// The story's top script ends each land with two calls: all other scripts stop, then the next land loads
	const auto crossing = [&all](std::string_view id, std::string_view name, std::string_view from, std::string_view to) {
		all.push_back({
		    .id = id,
		    .name = name,
		    .facet = Facet::Story,
		    .description = "The land loads with its own scripts. After 3 seconds, every script stops and the next land "
		                   "loads, with the two calls that the story's top script makes at the end of a land.",
		    .expected = "The next land loads through the story's land change and draws. The log has the load of the land.",
		    .environment = {.land = Land::Story, .storyLand = from, .dispenserGrid = false},
		    .commands = {{.kind = Command::Kind::CallNative,
		                  .delaySeconds = 3.0f,
		                  .script = "STOP_ALL_SCRIPTS_EXCLUDING",
		                  .scriptArguments = {{.kind = ScriptArgument::Kind::Text, .text = "NoScriptHasThisName.txt"}}},
		                 {.kind = Command::Kind::CallNative,
		                  .delaySeconds = 0.0f,
		                  .script = "LOAD_MAP",
		                  .scriptArguments = {{.kind = ScriptArgument::Kind::Text, .text = to}}}},
		});
	};
	crossing("story.crossing_to_the_second_land", "Story: the first land's end loads the second land", "Land1.txt",
	         "scripts/land2.txt");
	crossing("story.crossing_to_the_third_land", "Story: the second land's end loads the third land", "Land2.txt",
	         "scripts/land3.txt");
	crossing("story.crossing_to_the_fourth_land", "Story: the third land's end loads the fourth land", "Land3.txt",
	         "scripts/land4.txt");
	crossing("story.crossing_to_the_fifth_land", "Story: the fourth land's end loads the fifth land", "Land4.txt",
	         "scripts/land5.txt");
}
