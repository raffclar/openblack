/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the miracles: the dispensers to take them from by hand, each miracle cast at what it acts
// on, and each creature spell cast on a creature

#include <array>
#include <string_view>

#include "3D/FlatLand.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
using Target = MiracleCast::Target;

/// Where the miracles land, north of the dispenser grid
constexpr glm::vec2 k_Spot {0.0f, 30.0f};
/// A hand a little south of the spot and above it, which throws north
constexpr glm::vec2 k_ThrowFrom {0.0f, -5.0f};
constexpr glm::vec3 k_ThrowNorth {0.0f, 4.0f, 40.0f};
/// Where the fireball thrown north from the hand comes down
constexpr glm::vec2 k_HotRock {0.0f, 45.0f};
/// A held miracle runs this long in a scenario, then the hand lets go
constexpr float k_HoldSeconds = 4.0f;
/// The creature spells hold for their tables' 25 seconds with a few seconds' easing either side
constexpr float k_CreatureSpellRepeat = 40.0f;

CreatureSetup Subject(glm::vec2 offset, std::string_view label, float life = 1.0f)
{
	return {.label = label,
	        .species = CreatureType::Tiger,
	        .offset = offset,
	        .facingDegrees = 0.0f,
	        .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = life}};
}

void AddCasting(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.dispensers",
	    .name = "Miracle dispensers",
	    .facet = Facet::Miracles,
	    .description = "The testbed's grid of a dispenser for every miracle, the creature spells among them, in front "
	                   "of the camera. No text shows over a dispenser, as in vanilla (the Magic window's \"Label "
	                   "dispensers\" box shows the names).",
	    .expected = "Each dispenser floats a bubble with its seed spinning inside over a swirl of sparks (the grid "
	                "starts charged, a testbed set-up step). Tapping a bubble "
	                "with the hand puts its miracle in the hand; pressing over the land casts it (heal, forest), letting "
	                "go throws it (fireball, flocks; storms and shields at a circle drawn) or holding runs it "
	                "(lightning, water, food, wood); a creature spell "
	                "is pressed onto a creature. The left button taps a bubble; the action button (the right) casts. A "
	                "scribble or shake drops the seed. A dispenser makes a new bubble 30 seconds after its last was "
	                "taken.",
	    .framing = {.shot = Shot::Testbed},
	    .creatures = {Subject({0.0f, 30.0f}, "for the creature spells")},
	});

	all.push_back({
	    .id = "miracles.fireball_trees",
	    .name = "Fireball at trees",
	    .facet = Facet::Miracles,
	    .description = "A fireball thrown from a hand south of three trees, every eight seconds.",
	    .expected = "The ball flies north in an arc trailing fire, bounces on the land among the trees and burns out; the "
	                "trees it passes catch, flames licking at their lower branches, and burn on, spreading to their "
	                "neighbours, charring as they burn down.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, -5.0f}, {0.0f, 55.0f}}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {-6.0f, 45.0f}},
	                {.type = TreeInfo::Beech, .offset = {0.0f, 50.0f}},
	                {.type = TreeInfo::Conifer, .offset = {6.0f, 45.0f}}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 45.0f},
	                  .handOffset = k_ThrowFrom,
	                  .handHeight = 10.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .repeatSeconds = 8.0f}},
	});

	all.push_back({
	    .id = "miracles.lightning_creature",
	    .name = "Lightning at a creature",
	    .facet = Facet::Miracles,
	    .description = "A lightning bolt held from a hand south of a creature, looking north at it, for four seconds in "
	                   "every eight.",
	    .expected = "Forked bolts crackle from the hand to the creature and the ground about it, lighting the land where "
	                "they strike; the creature is burnt by each strike. The crackle stops soon after the bolt does (there "
	                "is no thunder).",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, 0.0f}, k_Spot}},
	    .creatures = {Subject(k_Spot, "struck")},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 5.0f},
	                  .handHeight = 15.0f,
	                  .holdSeconds = k_HoldSeconds,
	                  .repeatSeconds = 8.0f}},
	});

	all.push_back({
	    .id = "miracles.unlock_closed_lightning",
	    .name = "Lightning: the hand lets go of a held bolt that closed down",
	    .facet = Facet::Miracles,
	    .description = "The player's hand holds a lightning bolt from a bubble and holds it on the land north of the "
	                   "camera. Two seconds into the hold, the bolt closes down. Then the hand lets go of it in the "
	                   "same step, as when the bolt stops just before the let go.",
	    .expected = "The bolt stops. The hand keeps the lightning seed, with the prayer power that the bolt had left, "
	                "because a lightning bolt always has enough for another cast. The log line of the step says that the "
	                "hand keeps the seed. The button is still down, so the hand casts the bolt again at once from the "
	                "kept seed, and the bolt continues until the let go at 6 seconds. If the hand did not keep the seed, "
	                "the bolt would stop and the hand would be empty.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 15.0f}, {15.0f, 45.0f}}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {0.0f, 30.0f},
	                  .handOffset = {0.0f, 30.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 2.0f,
	                  .holdSeconds = 6.0f,
	                  .byHand = true}},
	    .commands = {{.kind = Command::Kind::CloseHeldMiracle, .delaySeconds = 4.0f}},
	});

	all.push_back({
	    .id = "miracles.heal_creature",
	    .name = "Heal a hurt creature",
	    .facet = Facet::Miracles,
	    .description = "A creature with a third of its life left, healed by the miracle cast at its feet.",
	    .expected = "A chakra appears over the creature with sparks bursting under it, and the creature's life fills up.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Spot}, .distance = 0.6f},
	    .creatures = {Subject(k_Spot, "hurt", 0.3f)},
	    .miracles = {{.type = MagicType::Heal, .target = Target::Creature, .creature = 0, .repeatSeconds = 25.0f}},
	});

	all.push_back({
	    .id = "miracles.heal_again",
	    .name = "Heal the same creature again and again",
	    .facet = Facet::Miracles,
	    .description = "A hurt creature beside a heal that a script casts and casts again every ten seconds, as the beach "
	                   "temple of the second land heals what comes near it.",
	    .expected = "Each cast puts a chakra over the creature with sparks bursting under it, three and a half seconds "
	                "after the cast. The creature's light goes out when each miracle ends, and the next cast lights it "
	                "again: no cast leaves the creature out.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Spot}, .distance = 0.6f},
	    .creatures = {Subject(k_Spot, "hurt", 0.3f)},
	    .miracles = {{.type = MagicType::HealPowerUpOne,
	                  .point = k_Spot + glm::vec2(4.0f, 0.0f),
	                  .handOffset = k_Spot + glm::vec2(4.0f, 0.0f),
	                  .repeatSeconds = 10.0f,
	                  .script = ScriptSpell {.radius = 10.0f, .seconds = -1.0f, .curl = 0.0f}}},
	});

	all.push_back({
	    .id = "miracles.heal_skips_birds",
	    .name = "Heal: a bird is never healed",
	    .facet = Facet::Miracles,
	    .description = "A script casts a heal of 10 m between a hurt villager, a hurt cow and a hurt crow on the land, each "
	                   "with a third of its life.",
	    .expected = "A chakra lights over the villager and the cow, and their life goes up. The crow gets no chakra and "
	                "keeps its third of a life.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Spot}, .distance = 0.5f},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = k_Spot + glm::vec2(-3.0f, 0.0f), .life = 0.33f},
	                {.type = AnimalInfo::Cow, .offset = k_Spot + glm::vec2(3.0f, 0.0f), .life = 0.33f},
	                {.type = AnimalInfo::Crow, .offset = k_Spot + glm::vec2(0.0f, 3.0f), .life = 0.33f}},
	    .miracles = {{.type = MagicType::Heal,
	                  .point = k_Spot,
	                  .handOffset = k_Spot,
	                  .script = ScriptSpell {.radius = 10.0f, .seconds = -1.0f, .curl = 0.0f}}},
	    .checks = {{.label = "the life of the cow goes up",
	                .quantity = checks::Quantity::ObjectLife,
	                .index = 1,
	                .afterTurns = 10,
	                .byTurn = 300,
	                .atLeast = 0.4},
	               {.label = "the crow keeps its third of a life",
	                .quantity = checks::Quantity::ObjectLife,
	                .index = 2,
	                .afterTurns = 300,
	                .atMost = 0.34}},
	});

	all.push_back({
	    .id = "miracles.food_wood",
	    .name = "Food and wood piles",
	    .facet = Facet::Miracles,
	    .description = "Food poured from a hand on the left and wood on the right, each for four seconds.",
	    .expected = "Grains of food and logs tumble from the hands; where they land they make piles of food and wood, "
	                "which grow as more lands on them.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 30.0f}, {15.0f, 30.0f}}, .distance = 0.7f},
	    .miracles = {{.type = MagicType::Food,
	                  .point = {-15.0f, 30.0f},
	                  .handOffset = {-15.0f, 30.0f},
	                  .handHeight = 12.0f,
	                  .holdSeconds = k_HoldSeconds},
	                 {.type = MagicType::Wood,
	                  .point = {15.0f, 30.0f},
	                  .handOffset = {15.0f, 30.0f},
	                  .handHeight = 12.0f,
	                  .holdSeconds = k_HoldSeconds}},
	});

	all.push_back({
	    .id = "miracles.water_fire",
	    .name = "Water on burning trees",
	    .facet = Facet::Miracles,
	    .description = "Trees set alight by a fireball, then rained on by the water miracle held over them.",
	    .expected = "The fireball sets the trees burning; a rain cloud forms over them, its drops leave rings on the land "
	                "and cool the fires a little each, until the flames die down, steam hisses up and smoke rises as they "
	                "go out. Villagers would come to watch.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, -5.0f}, {0.0f, 55.0f}}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {-4.0f, 45.0f}}, {.type = TreeInfo::Beech, .offset = {4.0f, 45.0f}}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 45.0f},
	                  .handOffset = k_ThrowFrom,
	                  .handHeight = 10.0f,
	                  .throwVelocity = k_ThrowNorth},
	                 {.type = MagicType::Water,
	                  .point = {0.0f, 45.0f},
	                  .handOffset = {0.0f, 45.0f},
	                  .handHeight = 14.0f,
	                  .delaySeconds = 5.0f,
	                  .holdSeconds = 6.0f}},
	});

	all.push_back({
	    .id = "miracles.fireball_hot_rock",
	    .name = "Fireball heats a rock near a ring",
	    .facet = Facet::Miracles,
	    .description = "A hand lets a fireball go 3 m above a rock. The middle of a ring, as the ring of Land 2's riddle, "
	                   "is 6 m east of the rock.",
	    .expected = "The fireball falls on the rock and burns out on it in about 4 seconds. It heats the rock to about "
	                "760. The rock glows red-orange. From 500 the rock is on fire, and a script's test for a fire within "
	                "10 m of the ring finds it. The rock cools slowly. In about a minute it is below 500, and the test "
	                "finds no fire. The rock is never hurt.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-5.0f, 38.0f}, {11.0f, 52.0f}}, .distance = 0.6f},
	    .objects = {{.type = MobileStaticInfo::Rock, .offset = k_HotRock}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = k_HotRock,
	                  .handOffset = k_HotRock,
	                  .handHeight = 3.0f,
	                  .holdSeconds = 1.0f,
	                  .byHand = true}},
	    .checks = {{.label = "the rock is at 500 or more",
	                .quantity = checks::Quantity::ObjectTemperature,
	                .afterTurns = 10,
	                .byTurn = 300,
	                .atLeast = 500.0},
	               {.label = "the test finds a fire within 10 m of the ring",
	                .quantity = checks::Quantity::FireNear,
	                .point = k_HotRock + glm::vec2(6.0f, 0.0f),
	                .radius = 10.0f,
	                .afterTurns = 10,
	                .byTurn = 300,
	                .atLeast = 1.0},
	               {.label = "the rock cools below 500",
	                .quantity = checks::Quantity::ObjectTemperature,
	                .afterTurns = 300,
	                .byTurn = 2000,
	                .atMost = 499.999},
	               {.label = "then the test finds no fire within 10 m of the ring",
	                .quantity = checks::Quantity::FireNear,
	                .point = k_HotRock + glm::vec2(6.0f, 0.0f),
	                .radius = 10.0f,
	                .afterTurns = 300,
	                .byTurn = 2000,
	                .atMost = 0.0}},
	});

	all.push_back({
	    .id = "miracles.shield",
	    .name = "Shield blocking",
	    .facet = Facet::Miracles,
	    .description = "A creature under a shield; a fireball is thrown at it and then lightning held at it.",
	    .expected = "A dome of vapour rises over the creature. The fireball bounces off it with a spark; the lightning's "
	                "forks stop at its surface, sparking, and the creature is not struck. The shield weakens with each "
	                "blow and fades when its prayer power runs out.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, -5.0f}, {0.0f, 70.0f}}},
	    .creatures = {Subject({0.0f, 40.0f}, "sheltered")},
	    .miracles = {{.type = MagicType::Shield, .point = {0.0f, 40.0f}, .delaySeconds = 0.5f},
	                 {.type = MagicType::Fireball,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = k_ThrowFrom,
	                  .handHeight = 10.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .delaySeconds = 4.0f},
	                 {.type = MagicType::LightningBolt,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 0.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 8.0f,
	                  .holdSeconds = k_HoldSeconds}},
	});
}

void AddFoundation(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.hand_fireball_throws",
	    .name = "Fireballs thrown by hand: slow, medium, fast",
	    .facet = Facet::Miracles,
	    .description = "Three fireball seeds put in the hand one after another; each is armed with the action button, the "
	                   "hand swung north at 30, 200 and then 600 a second, and let go.",
	    .expected = "Each press starts the hand's hum, which stops on letting go. The slow ball drops just ahead of the "
	                "hand at 30, the medium one flies at 106 (the hand's 200 through the throw-speed table) with the medium "
	                "throw sample, the fast one at the top speed of 200 however fast the hand; all leave a little above "
	                "the hand's movement, their trails leaving the hand with them, and a bright core where the trail's "
	                "head sits on the ball. The fire seed is gone from the hand once thrown.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, -5.0f}, {0.0f, 90.0f}}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = k_ThrowFrom,
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 0.0f, 30.0f},
	                  .delaySeconds = 1.0f,
	                  .repeatSeconds = 12.0f,
	                  .byHand = true},
	                 {.type = MagicType::Fireball,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = k_ThrowFrom,
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 0.0f, 200.0f},
	                  .delaySeconds = 5.0f,
	                  .repeatSeconds = 12.0f,
	                  .byHand = true},
	                 {.type = MagicType::Fireball,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = k_ThrowFrom,
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 0.0f, 600.0f},
	                  .delaySeconds = 9.0f,
	                  .repeatSeconds = 12.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.hand_circle_casts",
	    .name = "Storm and shields cast at a circle by hand",
	    .facet = Facet::Miracles,
	    .description = "A storm seed let go after a circle of 40 is drawn on the left, then a storm seed let go with no "
	                   "circle, then a shield over the middle at a circle of 25 and a physical shield on the right at "
	                   "a circle of 15. The circles are put in as if drawn, until the gestures can be.",
	    .expected = "The storm starts at the left circle's middle, not at the hand. The one let go without a circle fails "
	                "with the failure's puff and sound and stays out of the running miracles. The shield rises over the "
	                "middle at radius 25; the physical shield, which has no particle effect, stays among the running "
	                "miracles (the debug window's list) instead of going on its first turn. The storm and shield seeds "
	                "leave the hand with their miracles.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-40.0f, 0.0f}, {40.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::StormWindRain,
	                  .point = {-30.0f, 40.0f},
	                  .handOffset = {-10.0f, 0.0f},
	                  .delaySeconds = 1.0f,
	                  .byHand = true,
	                  .circleRadius = 40.0f},
	                 {.type = MagicType::StormWindRain,
	                  .point = {-30.0f, 40.0f},
	                  .handOffset = {-10.0f, 0.0f},
	                  .delaySeconds = 4.0f,
	                  .byHand = true},
	                 {.type = MagicType::Shield,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 10.0f},
	                  .delaySeconds = 7.0f,
	                  .byHand = true,
	                  .circleRadius = 25.0f},
	                 {.type = MagicType::PhysicalShield,
	                  .point = {30.0f, 40.0f},
	                  .handOffset = {30.0f, 10.0f},
	                  .delaySeconds = 10.0f,
	                  .byHand = true,
	                  .circleRadius = 15.0f}},
	});

	all.push_back({
	    .id = "miracles.lifetime_without_effects",
	    .name = "Miracles without a particle effect live on",
	    .facet = Facet::Miracles,
	    .description = "Teleport, the flying and the ground flocks and the physical shield cast at points; teleport and "
	                   "the physical shield have no particle effect of their own, and the flocks' effects wait for their "
	                   "animals.",
	    .expected = "All four stay in the debug window's running miracles: the flocks for their 25 and 60 seconds and "
	                "while their animals fade, teleport and the physical shield while their prayer power lasts, paid from "
	                "the player's. Before, each was gone on its first turn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-30.0f, 20.0f}, {30.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Teleport, .point = {-30.0f, 40.0f}},
	                 {.type = MagicType::FlockFlying, .point = {-10.0f, 40.0f}},
	                 {.type = MagicType::FlockGround, .point = {10.0f, 40.0f}},
	                 {.type = MagicType::PhysicalShield, .point = {30.0f, 40.0f}}},
	});

	all.push_back({
	    .id = "miracles.hand_held_miracles",
	    .name = "Lightning, food and wood held by hand",
	    .facet = Facet::Miracles,
	    .description = "A lightning seed held over a creature for three seconds, then food poured for six on the left and "
	                   "wood for six on the right, each through the action button held down.",
	    .expected = "The bolt follows the hand while the button is down and stops when it comes up; its crackle fades and "
	                "stops within about a second of letting go, and a second bolt doesn't lose the first's sound. The "
	                "lightning is held in the hand's still rest pose, nothing in it but the bolt's sparks in its fingers. "
	                "The horn of plenty and the logs hang below the hand, held from the side, the hand raised by about "
	                "their height. They pour while held, the hand staying where the pour began and rising and rolling "
	                "over and over in a four second cycle, up to about 20 units and 121 degrees, rolling about the line "
	                "from the hand to the camera, swelling smoothly from rest and back, and raised once more by its hold "
	                "while it pours (the debug window shows the pour); letting go keeps what is left in the seed and the "
	                "hand eases down over a tenth of a second. Their sprinkle sounds stop too.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 50.0f}}},
	    .creatures = {Subject({0.0f, 40.0f}, "struck")},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 30.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 1.0f,
	                  .holdSeconds = 3.0f,
	                  .byHand = true},
	                 {.type = MagicType::Food,
	                  .point = {-15.0f, 30.0f},
	                  .handOffset = {-15.0f, 30.0f},
	                  .handHeight = 12.0f,
	                  .delaySeconds = 6.0f,
	                  .holdSeconds = 6.0f,
	                  .byHand = true},
	                 {.type = MagicType::Wood,
	                  .point = {15.0f, 30.0f},
	                  .handOffset = {15.0f, 30.0f},
	                  .handHeight = 12.0f,
	                  .delaySeconds = 14.0f,
	                  .holdSeconds = 6.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.hand_press_too_soon",
	    .name = "Pressing before a summoned seed is ready",
	    .facet = Facet::Miracles,
	    .description = "A heal seed summoned from the player's worship and pressed over a hurt creature half a second "
	                   "later, before it is ready.",
	    .expected = "The press fails: a puff where the hand points and the failure's sound, and the seed stays in the hand "
	                "(the log gives the press as not ready). For its first second and a half the hand holds it in its "
	                "rest pose with nothing in it; then the heal's model shows and the hand holds it as the heal is held.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Spot}, .distance = 0.6f},
	    .creatures = {Subject(k_Spot, "hurt", 0.3f)},
	    .miracles = {{.type = MagicType::Heal,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 25.0f},
	                  .delaySeconds = 1.0f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 0.5f}},
	});

	all.push_back({
	    .id = "miracles.hand_press_outside_influence",
	    .name = "Pressing outside the player's influence",
	    .facet = Facet::Miracles,
	    .description = "Another player's spiritual shield is cast on the land, which takes the player's influence away "
	                   "under it; then the player presses a food seed under it by hand.",
	    .expected = "Nothing at all happens when the button goes down: no food, and neither the failure's puff nor its "
	                "sound. The seed stays in the hand.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles =
	        {{.type = MagicType::Shield, .point = {0.0f, 40.0f}, .delaySeconds = 0.5f, .player = PlayerNames::PLAYER_TWO},
	         {.type = MagicType::Food,
	          .point = {0.0f, 40.0f},
	          .handOffset = {0.0f, 40.0f},
	          .handHeight = 12.0f,
	          .delaySeconds = 3.0f,
	          .holdSeconds = 2.0f,
	          .byHand = true}},
	});

	// The camera looks down on the north edge of the player's influence, 400 m from the middle: the bottom of the
	// screen is inside it, the rest beyond. The dedicated server and the game both play this scenario, and the game
	// makes the recorded input of tools/sim/hand_inputs/cast_edge.json.
	all.push_back({
	    .id = "miracles.cast_at_influence_edge",
	    .name = "A cast just past the influence border, and the hand moves away at once",
	    .facet = Facet::Miracles,
	    .description = "A water miracle comes into the hand. The hand stays inside the player's influence, then goes just "
	                   "past the border and casts there. Right after the press, the hand moves far out, before the next "
	                   "turn.",
	    .expected = "The turn after the press checks the cast from the hand that the last turn reported, which was at the "
	                "cast point, not from the hand now, which is far out. Thus the water rains there in a single player "
	                "game, and on the server and on each computer of a network game.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 30.0f, 375.0f}, .look = {0.0f, 0.0f, 415.0f}},
	    .commands = {{.kind = Command::Kind::HoldSeed,
	                  .delaySeconds = 1.0f,
	                  .value = static_cast<size_t>(SpellSeedType::Water)}},
	});

	all.push_back({
	    .id = "miracles.hand_worship_and_creature",
	    .name = "A seed from worship, and a creature spell by hand",
	    .facet = Facet::Miracles,
	    .description = "A heal seed summoned from the player's worship and pressed over a hurt creature once ready, then a "
	                   "freeze phial pressed onto the creature.",
	    .expected = "The heal seed is charged from the player's prayer power (the debug window's prayer power drops by "
	                "its cost) and is not ready for a second and a half; once ready the press casts the heal at once and "
	                "the seed is gone. The freeze phial casts on the creature when pressed on it and is gone from the "
	                "hand.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Spot}, .distance = 0.6f},
	    .creatures = {Subject(k_Spot, "hurt", 0.3f)},
	    .miracles = {{.type = MagicType::Heal,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 25.0f},
	                  .delaySeconds = 1.0f,
	                  .byHand = true,
	                  .fromWorship = true},
	                 {.type = MagicType::CreatureSpellFreeze,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 25.0f},
	                  .delaySeconds = 6.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.creature_phial_pour",
	    .name = "The hand pours a creature spell's phial onto the creature",
	    .facet = Facet::Miracles,
	    .description = "A strong phial pressed onto a creature by hand, the button held for eight seconds. The camera "
	                   "looks at the creature from near.",
	    .expected = "At the cast the hand goes to the head of the creature and stays there as the creature moves. For "
	                "four seconds the hand rises by four tenths of the height of the creature and tips the phial by up "
	                "to one radian, as the hand tips food from a food miracle. Then the phial leaves the hand and the "
	                "hand is free again. The creature plays no animation of its own for the phial.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {20.0f, 30.0f, -14.0f}, .look = {-10.0f, 16.0f, 30.0f}},
	    .creatures = {Subject(k_Spot, "drinker")},
	    .miracles = {{.type = MagicType::CreatureSpellStrong,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 25.0f},
	                  .delaySeconds = 1.0f,
	                  .holdSeconds = 8.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.creature_phial_in_hand",
	    .name = "A creature spell's phial after its cast",
	    .facet = Facet::Miracles,
	    .description = "A freeze phial pressed onto a creature by hand, the button held for eight seconds.",
	    .expected = "The phial casts on the creature and stays in the hand, linked to its spell, for four seconds; then "
	                "it leaves the hand, out of sight (the log tells when), and goes with the spell.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Follow, .distance = 1.5f},
	    .creatures = {Subject(k_Spot, "spellbound")},
	    .miracles = {{.type = MagicType::CreatureSpellFreeze,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = {0.0f, 25.0f},
	                  .delaySeconds = 1.0f,
	                  .holdSeconds = 8.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.area_effect",
	    .name = "A miracle's effect over everyone it reaches",
	    .facet = Facet::Miracles,
	    .description = "Lightning held by hand over five villagers huddled within a couple of metres, with two trees beside "
	                   "them, for four seconds.",
	    .expected = "The strikes hurt the villagers, a little at each strike by the bolt's table (a few thousandths of a "
	                "life each, too little to kill in four seconds), and the trees they reach catch light. An effect at a "
	                "point reaches "
	                "everyone near it, found in the land's cells round the point. One brought to no life falls dead. Hurting "
	                "villagers turns the player evil: at the next turn what waits, held to a whole one, scales the game's "
	                "change for a turn, and the rest is gone.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-6.0f, 34.0f}, {6.0f, 46.0f}}, .distance = 0.6f},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {-0.8f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {0.8f, 40.0f}},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {0.0f, 41.0f}},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {0.0f, 39.0f}},
	                {.type = VillagerInfo::CelticLeaderMale, .offset = {1.2f, 41.2f}},
	                {.type = TreeInfo::Oak, .offset = {-3.0f, 42.0f}},
	                {.type = TreeInfo::Beech, .offset = {3.0f, 42.0f}}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 32.0f},
	                  .handHeight = 12.0f,
	                  .holdSeconds = 4.0f,
	                  .repeatSeconds = 12.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.miracle_kills",
	    .name = "A miracle takes the last of their life",
	    .facet = Facet::Miracles,
	    .description = "Lightning held by hand over three villagers with almost no life left, and a tree, for two seconds.",
	    .expected = "Within a second the strikes, and the fire they light on them, take the last of the villagers' life: "
	                "each falls dead where it stands. The tree, hurt too, keeps standing and catches light.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-6.0f, 34.0f}, {6.0f, 46.0f}}, .distance = 0.6f},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {-0.8f, 40.0f}, .life = 0.01f},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {0.8f, 40.0f}, .life = 0.01f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {0.0f, 41.0f}, .life = 0.01f},
	                {.type = TreeInfo::Oak, .offset = {-3.0f, 42.0f}}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 32.0f},
	                  .handHeight = 12.0f,
	                  .holdSeconds = 2.0f,
	                  .byHand = true}},
	});
}

void AddCreatureSpells(std::vector<Scenario>& all)
{
	struct Spell
	{
		std::string_view id;
		std::string_view name;
		MagicType type;
		std::string_view expected;
	};
	constexpr std::array k_Spells {
	    Spell {"miracles.creature_freeze", "Creature spell: freeze", MagicType::CreatureSpellFreeze,
	           "Two seconds after the cast the freezing sound plays on it and, over two more, the creature slows to a stop, "
	           "darkening to an icy blue with a "
	           "sheen of ice; it gives up what it was doing and its mind stops, learning nothing. It stays frozen for 25 "
	           "seconds, then thaws over two."},
	    Spell {"miracles.creature_small", "Creature spell: small", MagicType::CreatureSpellSmall,
	           "Two seconds after the cast the shrinking sound plays on it and, over four, the creature shrinks to its "
	           "smallest (a fifth of a grown creature's "
	           "size), stays small for 25 seconds, then grows back over four."},
	    Spell {"miracles.creature_big", "Creature spell: big (miracle grow)", MagicType::CreatureSpellBig,
	           "Two seconds after the cast the growing sound plays on it and, over four, the creature grows to its largest "
	           "(2.4 times a grown creature's "
	           "size), stays big for 25 seconds, then shrinks back over four."},
	    Spell {"miracles.creature_weak", "Creature spell: weak", MagicType::CreatureSpellWeak,
	           "The shrinking sound plays on it as, over four seconds, the creature's body wastes to weak, stays so for 25 "
	           "seconds, then builds back up."},
	    Spell {"miracles.creature_strong", "Creature spell: strong", MagicType::CreatureSpellStrong,
	           "The growing sound plays on it as, over four seconds, the creature's body bulks up to fully strong, stays so "
	           "for 25 seconds, then goes back."},
	    Spell {"miracles.creature_invisible", "Creature spell: invisible", MagicType::CreatureSpellInvisible,
	           "With the vanishing sound, over five seconds the creature dissolves through scrolling static until only a "
	           "quarter of it shows, for 25 "
	           "seconds; then it comes back over five. Bolts no longer go to it, and villagers pay it no heed."},
	    Spell {"miracles.creature_nice", "Creature spell: nice", MagicType::CreatureSpellCompassion,
	           "The compassion sound plays on it; the creature gives up what it was doing and wants to be kind above all else, "
	           "every other want held down "
	           "but making friends; on a leash, it becomes the compassion leash. Its alignment eases to fully good over "
	           "three seconds; after 25 seconds it goes back, kindness is what it wants least and its other wants return."},
	    Spell {"miracles.creature_nasty", "Creature spell: nasty", MagicType::CreatureSpellAngry,
	           "The vanishing sound plays on it; the creature gives up what it was doing and wants to be cruel above all else, "
	           "every other want held down; "
	           "on a leash, it becomes the aggression leash. Its alignment swings to fully evil over a second; after 25 "
	           "seconds it goes back, anger is what it wants least and its other wants return."},
	    Spell {"miracles.creature_itchy", "Creature spell: itchy", MagicType::CreatureSpellItchy,
	           "The itching sound starts on it and goes on, stopping only once the camera is 80 or more away; the creature "
	           "gives up what it was doing and wants nothing but to scratch for 25 seconds; any leash on it "
	           "comes off, every turn, and stays off."},
	};
	for (const auto& spell : k_Spells)
	{
		all.push_back({
		    .id = spell.id,
		    .name = spell.name,
		    .facet = Facet::Miracles,
		    .description = "A creature in front of the dispenser grid, with the spell cast on it after a second, and again "
		                   "once it has worn off.",
		    .expected = spell.expected,
		    .framing = {.shot = Shot::Overview, .include = {{0.0f, 0.0f}, k_Spot}, .distance = 0.8f},
		    .creatures = {Subject(k_Spot, "spellbound")},
		    .miracles =
		        {{.type = spell.type, .target = Target::Creature, .creature = 0, .repeatSeconds = k_CreatureSpellRepeat}},
		});
	}
}
/// The two creature spells that only Creature Isle has. Start the game with the edition of Creature Isle: the base game
/// has no such magic types, and the casts do nothing.
void AddIsleCreatureSpells(std::vector<Scenario>& all)
{
	constexpr glm::vec2 k_Left {-15.0f, 0.0f};
	constexpr glm::vec2 k_Right {15.0f, 0.0f};
	constexpr glm::vec2 k_Ahead {0.0f, 140.0f};
	auto racer = [](glm::vec2 offset, std::string_view label) {
		auto setup = Subject(offset, label);
		setup.facingDegrees = 180.0f;
		setup.pauseMind = true;
		return setup;
	};
	all.push_back({
	    .id = "miracles.creature_fast",
	    .name = "Creature spell of Creature Isle: fast",
	    .facet = Facet::Miracles,
	    .description = "Creature Isle only. Two creatures of the same size side by side. A cast as a script does it puts "
	                   "Fast on the left creature. Then both creatures walk north to the same distance.",
	    .expected =
	        "The Fast spell takes hold two seconds after the cast and holds for 75 seconds. The left creature "
	        "walks at 16 units a second, and the right creature walks at 9. Thus the left creature arrives first. While Fast "
	        "holds, three copies of blue glass show the earlier poses of the left creature. They go after Fast ends.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Left, k_Right, k_Left + k_Ahead, k_Right + k_Ahead},
	                .distance = 0.9f},
	    .creatures = {racer(k_Left, "fast"), racer(k_Right, "usual")},
	    // The cast does not go through the hand. A cast of the hand takes the creature under the pointer, and thus it
	    // depends on the camera and the size of the window.
	    .miracles = {{.type = MagicType::CreatureSpellFast, .target = Target::Creature, .creature = 0, .delaySeconds = 1.0f}},
	    .commands = {Command {.kind = Command::Kind::WalkTo,
	                          .creature = 0,
	                          .delaySeconds = 6.0f,
	                          .waitUntilFree = false,
	                          .point = k_Left + k_Ahead},
	                 Command {.kind = Command::Kind::WalkTo,
	                          .creature = 1,
	                          .delaySeconds = 0.0f,
	                          .waitUntilFree = false,
	                          .point = k_Right + k_Ahead}},
	    // At 12 seconds the fast creature is at the end of its walk, and the usual creature is still far from it
	    .checks = {{.label = "the creature under Fast arrives first",
	                .quantity = checks::Quantity::CreatureDistance,
	                .index = 0,
	                .point = k_Left + k_Ahead,
	                .afterTurns = 120,
	                .atMost = 5.0},
	               {.label = "the usual creature is still on its way",
	                .quantity = checks::Quantity::CreatureDistance,
	                .index = 1,
	                .point = k_Right + k_Ahead,
	                .afterTurns = 120,
	                .atLeast = 20.0}},
	});
	all.push_back({
	    .id = "miracles.creature_anti_spell",
	    .name = "Creature spell of Creature Isle: Anti-Spell",
	    .facet = Facet::Miracles,
	    .description = "Creature Isle only. Big is cast on a creature. While it is big, the hand casts Anti-Spell on it. "
	                   "Then Small is cast on it while the Anti-Spell is on.",
	    .expected = "The creature grows. Two seconds after the Anti-Spell cast, Big ends early and the creature shrinks to "
	                "its size. The Anti-Spell also ends itself, so it is on for about two seconds only. The creature "
	                "refuses Small, so it stays at its size. When the Anti-Spell takes hold, a white shell flies out from the "
	                "creature and the camera shakes. A shell in changing colours then pulses over the creature and fades. "
	                "Each refusal shows the white shell again.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, 0.0f}, k_Spot}, .distance = 0.8f},
	    .creatures = {Subject(k_Spot, "spellbound")},
	    .miracles = {{.type = MagicType::CreatureSpellBig, .target = Target::Creature, .creature = 0, .delaySeconds = 1.0f},
	                 {.type = MagicType::CreatureSpellAntiSpell,
	                  .target = Target::Creature,
	                  .creature = 0,
	                  .handOffset = k_Spot + glm::vec2 {0.0f, -5.0f},
	                  .delaySeconds = 10.0f,
	                  .holdSeconds = 2.0f,
	                  .byHand = true},
	                 {.type = MagicType::CreatureSpellSmall, .target = Target::Creature, .creature = 0, .delaySeconds = 12.5f}},
	});
}

/// A script's food miracle, as SPELL_AT_POS casts it: the neutral player's, with no seed and no influence needed
void AddScriptFood(std::vector<Scenario>& all)
{
	constexpr glm::vec2 k_Lake = flat_land::k_LakeCentre - flat_land::k_MapMiddle;
	constexpr ScriptSpell k_Food {.radius = 5.0f, .seconds = 5.0f, .curl = 0.0f};
	all.push_back({
	    .id = "miracles.script_food_land_and_lake",
	    .name = "A script's food on the land and in the lake",
	    .facet = Facet::Miracles,
	    .description = "A script casts the food miracle twice, each from 20 units above its point: once on the land north "
	                   "of the middle, and once over the middle of the lake.",
	    .expected = "Grains fall from both points. On the land they make one pile of magic food at the point. The grains "
	                "that fall in the lake make no pile, because food lands only on dry land.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{0.0f, 30.0f}, k_Lake}},
	    .miracles = {{.type = MagicType::Food,
	                  .point = {0.0f, 30.0f},
	                  .handOffset = {0.0f, 30.0f},
	                  .handHeight = 20.0f,
	                  .delaySeconds = 1.0f,
	                  .script = k_Food},
	                 {.type = MagicType::Food,
	                  .point = k_Lake,
	                  .handOffset = k_Lake,
	                  .handHeight = 20.0f,
	                  .delaySeconds = 1.0f,
	                  .script = k_Food}},
	});
}
} // namespace

void testbed_scenarios::AddMiracleScenarios(std::vector<Scenario>& all)
{
	AddCasting(all);
	AddFoundation(all);
	AddCreatureSpells(all);
	AddIsleCreatureSpells(all);
	AddShieldForestScenarios(all);
	AddBlastFireScenarios(all);
	AddFirewaterScenarios(all);
	AddScriptFood(all);
}
