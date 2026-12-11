/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the shield and forest miracles: what each shield stops, how the circle sizes it, what keeping
// it up costs, the people sheltering under it and the creatures walking round it; the forest planted on grass, sand and
// snow, growing and withering away, and its flocks

#include <cstdint>

#include <array>
#include <string_view>

#include "3D/FlatLand.h"
#include "Input/BindableActions.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
using Target = MiracleCast::Target;
using Kind = Command::Kind;

/// Where the shields go, north of the dispenser grid
constexpr glm::vec2 k_ShieldSpot {0.0f, 40.0f};
/// On the second land, from the middle of the land: a hut east of the player's first town, and open land south east
constexpr glm::vec2 k_LandTwoHut {1045.0f, 675.0f};
constexpr glm::vec2 k_LandTwoDome {1100.0f, 640.0f};
/// A slope of the second land west of the hut that rises about one metre in six
constexpr glm::vec2 k_LandTwoSlope {885.0f, 670.0f};
/// The first town of the player on the second land. The hut is east of it.
constexpr uint32_t k_LandTwoFirstTown = 0;
/// The patches of sand and snow, from the middle of the map
const glm::vec2 k_Sand = flat_land::k_SandPatch.Centre() - flat_land::k_MapMiddle;
const glm::vec2 k_Snow = flat_land::k_SnowPatch.Centre() - flat_land::k_MapMiddle;

CreatureSetup Thrower(glm::vec2 offset, float facing, PlayerNames owner = PlayerNames::PLAYER_ONE)
{
	return {.label = "thrower",
	        .species = CreatureType::Tiger,
	        .offset = offset,
	        .facingDegrees = facing,
	        .owner = owner,
	        .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	        .hold = true,
	        .pauseMind = true};
}

/// A town's people under the player's spiritual shield when it breaks, twenty seconds after it is cast; the town's huts
/// where given
Scenario ShieldFall(std::string_view id, std::string_view name, std::string_view description, std::string_view expected,
                    const std::vector<glm::vec2>& huts)
{
	std::vector<ObjectSetup> objects;
	objects.reserve(huts.size());
	for (const auto& hut : huts)
	{
		objects.push_back({.type = AbodeInfo::CelticHut, .offset = hut});
	}
	objects.push_back({.type = VillagerInfo::CelticFarmerMale, .offset = {-15.0f, 35.0f}, .joinTown = true});
	objects.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {12.0f, 48.0f}, .joinTown = true});
	objects.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {-4.0f, 55.0f}, .joinTown = true});
	objects.push_back({.type = VillagerInfo::CelticFishermanMale, .offset = {18.0f, 28.0f}, .joinTown = true});
	return {
	    .id = id,
	    .name = name,
	    .facet = Facet::Miracles,
	    .description = description,
	    .expected = expected,
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-70.0f, 0.0f}, {70.0f, 90.0f}}},
	    .objects = objects,
	    .miracles = {{.type = MagicType::Shield, .point = k_ShieldSpot, .delaySeconds = 1.0f, .breakSeconds = 20.0f}},
	};
}

void AddShields(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.shield_physical_throw",
	    .name = "Physical shield: a thrown ball bounces off",
	    .facet = Facet::Miracles,
	    .description = "A physical shield of radius 30 cast north of the middle; a tiger to its west picks up a ball and "
	                   "throws it at the shield's middle, again and again.",
	    .expected = "Nothing shows for half a second, then the solid dome grows over a second and a half, spinning slowly "
	                "and bobbing, sunk a little into the land, with sparkles trailing round it and its hum. Its solid shape "
	                "stands at its full size from the moment it is cast. Each ball bounces off its faces; a ball costs the "
	                "shield nothing, as only a thrown rock does. The dome is drawn lit and whole; only its sparkles fade "
	                "with the shield's strength, never below 40 of 255.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 10.0f}, {40.0f, 80.0f}}},
	    .creatures = {Thrower({-60.0f, 40.0f}, 270.0f)},
	    .objects = {{.type = MobileObjectInfo::Ball, .offset = {-60.0f, 30.0f}}},
	    .miracles = {{.type = MagicType::PhysicalShield, .point = k_ShieldSpot, .delaySeconds = 0.5f}},
	    .commands =
	        {{.kind = Kind::PickUp, .creature = 0, .delaySeconds = 3.0f, .waitUntilFree = true, .object = 0},
	         {.kind = Kind::ThrowAt, .creature = 0, .delaySeconds = 0.5f, .waitUntilFree = true, .point = k_ShieldSpot}},
	    .repeatFrom = 0,
	});

	all.push_back({
	    .id = "miracles.shield_physical_fade",
	    .name = "Physical shield: raised and let go",
	    .facet = Facet::Miracles,
	    .description = "A physical shield of radius 30 cast north of the middle and closed down after eight seconds, "
	                   "every twelve.",
	    .expected = "The dome is hidden for half a second, grows over a second and a half on its ease, spins down to a "
	                "slow turn over six seconds and bobs gently. Closed down, it shrinks away over a second and a half and "
	                "is gone at two and a quarter; its sparkles stop at a second and a half, and its hum is let go as the "
	                "dome goes, playing on to the end of its pass.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-40.0f, 10.0f}, {40.0f, 80.0f}}},
	    .miracles = {{.type = MagicType::PhysicalShield,
	                  .point = k_ShieldSpot,
	                  .delaySeconds = 0.5f,
	                  .holdSeconds = 8.0f,
	                  .repeatSeconds = 12.0f}},
	});

	all.push_back({
	    .id = "miracles.shield_physical_close_down",
	    .name = "A closed-down physical shield keeps its people while its dome fades",
	    .facet = Facet::Miracles,
	    .description = "Five villagers of the player's town stand about a hut north of the middle. Another player's lightning "
	                   "strikes by the hut, then the player casts a physical shield of radius 30 over it. Twelve seconds "
	                   "later the shield closes down.",
	    .expected = "The town's people shelter under the dome. When the shield closes down, the dome shrinks away over a "
	                "second and a half and is gone at two and a quarter. Until the dome has gone, the closed-down "
	                "miracle stays: the people keep to their reaction to the shield and no other player has influence "
	                "under it. The miracle and the reaction go in the turn that the dome goes.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-80.0f, -10.0f}, {80.0f, 90.0f}}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {0.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-45.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {45.0f, 45.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 82.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {20.0f, 2.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticLeaderMale, .offset = {12.0f, 45.0f}, .joinTown = true}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {12.0f, 45.0f},
	                  .handOffset = {12.0f, 30.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 0.5f,
	                  .holdSeconds = 2.0f,
	                  .player = PlayerNames::PLAYER_TWO},
	                 {.type = MagicType::PhysicalShield, .point = k_ShieldSpot, .delaySeconds = 4.0f, .holdSeconds = 12.0f}},
	    .checks = {{.label = "the dome stands before the close-down",
	                .quantity = checks::Quantity::PhysicalShields,
	                .afterTurns = 150,
	                .atLeast = 1.0},
	               {.label = "the shield miracle runs before the close-down",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 150,
	                .atLeast = 1.0,
	                .atMost = 1.0},
	               {.label = "the people take up the reaction to the standing shield",
	                .quantity = checks::Quantity::Entities,
	                .kind = "standing shield reactions",
	                .afterTurns = 150,
	                .atLeast = 1.0},
	               {.label = "just after the close-down the closed-down miracle stays",
	                .quantity = checks::Quantity::Entities,
	                .kind = "closed shield miracles",
	                .afterTurns = 163,
	                .atLeast = 1.0},
	               {.label = "just after the close-down the dome fades",
	                .quantity = checks::Quantity::Entities,
	                .kind = "fading domes",
	                .afterTurns = 163,
	                .atLeast = 1.0},
	               {.label = "just after the close-down the reaction stays",
	                .quantity = checks::Quantity::Entities,
	                .kind = "standing shield reactions",
	                .afterTurns = 163,
	                .atLeast = 1.0},
	               {.label = "at the end of the fade the closed-down miracle stays",
	                .quantity = checks::Quantity::Entities,
	                .kind = "closed shield miracles",
	                .afterTurns = 182,
	                .atLeast = 1.0},
	               {.label = "at the end of the fade the reaction stays",
	                .quantity = checks::Quantity::Entities,
	                .kind = "standing shield reactions",
	                .afterTurns = 182,
	                .atLeast = 1.0},
	               {.label = "the dome goes", .quantity = checks::Quantity::PhysicalShields, .afterTurns = 183, .atMost = 0.0},
	               {.label = "the miracle goes with the dome",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 183,
	                .atMost = 0.0},
	               {.label = "the reaction goes with the miracle",
	                .quantity = checks::Quantity::Entities,
	                .kind = "standing shield reactions",
	                .afterTurns = 183,
	                .atMost = 0.0}},
	});

	all.push_back({
	    .id = "miracles.shield_sizes",
	    .name = "Shields sized by the circle drawn",
	    .facet = Facet::Miracles,
	    .description = "Three spiritual shields cast through the hand, each at a circle drawn for it: radius 10 on the "
	                   "left, 30 in the middle and 60 on the right.",
	    .expected = "Each shield rises where its circle was drawn, its sphere a little bigger than its circle (11, 33 and "
	                "67). The biggest costs 4 times the middle one to keep and the smallest a ninth (the debug window's "
	                "running miracles). A circle smaller than 5 or bigger than 1000 would be held to those.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 0.0f}, {170.0f, 110.0f}}},
	    .miracles = {{.type = MagicType::Shield,
	                  .point = {-40.0f, 40.0f},
	                  .handOffset = {-40.0f, 20.0f},
	                  .delaySeconds = 1.0f,
	                  .byHand = true,
	                  .circleRadius = 10.0f},
	                 {.type = MagicType::Shield,
	                  .point = {20.0f, 40.0f},
	                  .handOffset = {20.0f, 20.0f},
	                  .delaySeconds = 4.0f,
	                  .byHand = true,
	                  .circleRadius = 30.0f},
	                 {.type = MagicType::Shield,
	                  .point = {120.0f, 50.0f},
	                  .handOffset = {120.0f, 20.0f},
	                  .delaySeconds = 7.0f,
	                  .byHand = true,
	                  .circleRadius = 60.0f}},
	});

	all.push_back({
	    .id = "miracles.shield_runs_out",
	    .name = "A shield runs out of prayer power",
	    .facet = Facet::Miracles,
	    .description = "A spiritual shield of radius 60 cast through the hand by a player with only 2000 prayer power.",
	    .expected = "The shield costs 80 a turn to keep, four times a radius 30 one. The player's worship tops it up "
	                "while it lasts, about two and a half seconds; then the shield weakens, its patches dimming to their "
	                "faintest, and after about six seconds more it closes down: its sphere shrinks away over two seconds "
	                "and its hum stops dead as the sphere goes, without fading.",
	    .environment = {.dispenserGrid = false, .prayer = 2000.0f},
	    .framing = {.shot = Shot::Overview, .include = {{-70.0f, -30.0f}, {70.0f, 110.0f}}},
	    .miracles = {{.type = MagicType::Shield,
	                  .point = k_ShieldSpot,
	                  .handOffset = {0.0f, 10.0f},
	                  .delaySeconds = 1.0f,
	                  .byHand = true,
	                  .circleRadius = 60.0f}},
	});

	all.push_back({
	    .id = "miracles.shield_people",
	    .name = "A town's people shelter under a shield after an attack",
	    .facet = Facet::Miracles,
	    .description = "Five villagers of the player's town stand about a hut north of the middle. Another player's lightning "
	                   "strikes by the hut, then the player casts a spiritual shield of radius 30 over it. An enemy player's "
	                   "tiger walks from the shield's west to its east and back.",
	    .expected =
	        "The lightning's harm to the town's people is an attack on the town, which now wants protection. Once the shield "
	        "rises its people take it up, the nearer the sooner (one of the land's reactions is spread each turn): "
	        "those outside four fifths of its radius walk in under it on their own side and face out, turning to "
	        "look about through its wall. They stay while the attack is fresh, then go back to what they were doing. "
	        "The enemy tiger walks round the shield's edge rather than through it, and under the shield no other "
	        "player has any influence.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-80.0f, -10.0f}, {80.0f, 90.0f}}},
	    .creatures = {Thrower({-80.0f, 40.0f}, 270.0f, PlayerNames::PLAYER_TWO)},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {0.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-45.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {45.0f, 45.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 82.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {20.0f, 2.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticLeaderMale, .offset = {12.0f, 45.0f}, .joinTown = true}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {12.0f, 45.0f},
	                  .handOffset = {12.0f, 30.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 0.5f,
	                  .holdSeconds = 2.0f,
	                  .player = PlayerNames::PLAYER_TWO},
	                 {.type = MagicType::Shield, .point = k_ShieldSpot, .delaySeconds = 4.0f}},
	    .commands =
	        {{.kind = Kind::WalkTo, .creature = 0, .delaySeconds = 6.0f, .waitUntilFree = true, .point = {80.0f, 40.0f}},
	         {.kind = Kind::WalkTo, .creature = 0, .delaySeconds = 1.0f, .waitUntilFree = true, .point = {-80.0f, 40.0f}}},
	    .repeatFrom = 0,
	});

	all.push_back({
	    .id = "miracles.shield_people_change_reaction",
	    .name = "A town's people under a shield change to a more urgent reaction",
	    .facet = Facet::Miracles,
	    .description = "As the scenario of the people that shelter under a shield, without the tiger: another player's "
	                   "lightning strikes by the hut, then the player casts a spiritual shield of radius 30 over it. "
	                   "At one minute the other player's lightning strikes again, inside the shield.",
	    .expected = "Once the shield rises the town's people walk in under it and face out. The second lightning kills "
	                "the town's leader under the shield. Each villager under the shield weighs the death's reaction "
	                "against its shield reaction, as against any other reaction. The death is the more urgent, and each "
	                "villager has held the shield reaction for more than ten seconds, so each one leaves the shield and "
	                "reacts to the death. Before, the villagers under a shield took no notice of it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-80.0f, -10.0f}, {80.0f, 90.0f}}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {0.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-45.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {45.0f, 45.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 82.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {20.0f, 2.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticLeaderMale, .offset = {12.0f, 45.0f}, .joinTown = true}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {12.0f, 45.0f},
	                  .handOffset = {12.0f, 30.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 0.5f,
	                  .holdSeconds = 2.0f,
	                  .player = PlayerNames::PLAYER_TWO},
	                 {.type = MagicType::Shield, .point = k_ShieldSpot, .delaySeconds = 4.0f},
	                 {.type = MagicType::LightningBolt,
	                  .point = {-10.0f, 30.0f},
	                  .handOffset = {-10.0f, 15.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 60.0f,
	                  .holdSeconds = 2.0f,
	                  .player = PlayerNames::PLAYER_TWO}},
	});

	all.push_back({
	    .id = "miracles.reaction_flags",
	    .name = "Villagers at home or in the hand do not take up a miracle",
	    .facet = Facet::Miracles,
	    .description = "A Celtic hut of the player's town at night, with two villagers of the town that go in to sleep. A "
	                   "third villager of the town stands 25 south of the hut, and a villager of no town stands 25 east "
	                   "of it. At 135 seconds the player's hand takes the third villager. At 137 seconds a lightning bolt "
	                   "of the player strikes between the hut and the villager of no town. At 147 seconds the hand puts "
	                   "the third villager down.",
	    .expected = "The town celebrates for the first 120 seconds. Then the two villagers of the hut go in to sleep. The two "
	                "villagers in the hut and the villager in the hand do not take up the reaction to the "
	                "lightning: the two stay in the hut, and the third villager does not react when the hand puts it "
	                "down. A villager in the hut is impressed by the miracle all the same: its memory of reactions keeps the "
	                "lightning. The villager of no "
	                "town is free to react, and it takes up the reaction to the lightning.",
	    .environment = {.hour = 23.0f, .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-10.0f, 0.0f}, {35.0f, 45.0f}}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {0.0f, 30.0f}, .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-6.0f, 22.0f}, .joinTown = true, .homeIn = 0},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {6.0f, 22.0f}, .joinTown = true, .homeIn = 0},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {0.0f, 5.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {25.0f, 30.0f}}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {14.0f, 30.0f},
	                  .handOffset = {14.0f, 15.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 137.0f,
	                  .holdSeconds = 2.0f}},
	    .commands = {{.kind = Kind::HandTake, .delaySeconds = 135.0f, .object = 3},
	                 {.kind = Kind::HandRelease, .delaySeconds = 12.0f}},
	});

	all.push_back(ShieldFall(
	    "miracles.shield_fall_hide", "A town's people hide when their shield falls",
	    "Four villagers of the player's town about a spiritual shield of radius 30, between two huts, one 50 to the "
	    "west and one 55 to the east; the shield breaks twenty seconds after it is cast (a testbed set-up step standing "
	    "for a blow its caster can't pay for).",
	    "When the shield breaks its people take up its fall: each walks along the paths to the hut of its town nearest "
	    "to it by the hut's door (within 100), vanishes inside, stays 15 to 30 seconds, then steps out a metre and a half "
	    "to three from the door and looks about for 2.5 to 5 seconds. Then, as in the original game, it stands "
	    "idle (the empty state) until a need moves it on: hiding remembered nothing to go back to.",
	    {{-50.0f, 45.0f}, {55.0f, 40.0f}}));

	all.push_back(ShieldFall(
	    "miracles.shield_fall_panic", "A town's people with nowhere to hide when their shield falls",
	    "As the hiding scenario, but the town's only hut stands 150 east of the shield, too far to hide in.",
	    "When the shield breaks its people take up its fall but have nowhere within 100 to hide: each is set to run off "
	    "away from where the shield stood, give or take an eighth of a turn, and then to look back there in panic. As in "
	    "the original game, nothing keeps them at it: on the next turn they give the reaction up and go back to what they "
	    "were doing, so no one runs or looks back.",
	    {{170.0f, 40.0f}}));
}

void AddForests(std::vector<Scenario>& all)
{
	struct Ground
	{
		std::string_view id;
		std::string_view name;
		glm::vec2 spot;
		std::string_view description;
		std::string_view expected;
	};
	const std::array k_Grounds {
	    Ground {"miracles.forest_grass",
	            "Forest on grass",
	            {0.0f, 40.0f},
	            "A forest cast on the testbed's grass north of the middle.",
	            "The red seed falls spinning under a trail of glowing blobs in the player's colour and vanishes as it "
	            "lands in a white burst; 18 trees are planted at once on a spiral from 2 to "
	            "11 out, of beech, birch and cedar, and grow from nothing each turn, those further out to a smaller size, "
	            "the middle ones over about nine seconds. Sparkles burst and vortices spin at three and a half seconds; "
	            "at five and a half, 5 flocks of 10 butterflies circle up over the trees and fade away by 16 seconds. "
	            "No seed is drawn over the forest: this seed wasn't made at a worship icon. The camera glides onto the "
	            "forest's path over four seconds and follows it for eleven more, the "
	            "player's camera controls doing nothing meanwhile; then the player has the camera back where it is "
	            "(the debug log says the path ended after 15.0 s)."},
	    Ground {"miracles.forest_sand", "Forest on sand", k_Sand, "A forest cast on the patch of sand west of the middle.",
	            "As on grass, but its trees are palms."},
	    Ground {"miracles.forest_snow", "Forest on snow", k_Snow, "A forest cast on the patch of snow east of the middle.",
	            "As on grass, but its trees are conifers."},
	};
	for (const auto& ground : k_Grounds)
	{
		all.push_back({
		    .id = ground.id,
		    .name = ground.name,
		    .facet = Facet::Miracles,
		    .description = ground.description,
		    .expected = ground.expected,
		    .environment = {.dispenserGrid = false},
		    .framing = {.shot = Shot::Overview,
		                .include = {ground.spot + glm::vec2(-20.0f, -20.0f), ground.spot + glm::vec2(20.0f, 20.0f)}},
		    .miracles = {{.type = MagicType::Forest,
		                  .point = ground.spot,
		                  .handOffset = ground.spot,
		                  .delaySeconds = 0.5f,
		                  .byHand = true}},
		});
	}

	all.push_back({
	    .id = "miracles.forest_seed",
	    .name = "Forest: its seed rides over the trees",
	    .facet = Facet::Miracles,
	    .description = "A forest seed summoned from the player's worship and cast by hand on grass north of the middle "
	                   "once it is ready.",
	    .expected = "The seed falls and lands; until its trees are planted it is out of sight under the land. Once they "
	                "are, the seed's own model, at its own size and unturned, sits over the forest's middle at the height "
	                "of its tallest tree, rising as the trees grow, for as long as the miracle lasts.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 2.0f}},
	});

	all.push_back({
	    .id = "miracles.forest_camera_paused",
	    .name = "Forest: a pause while the camera follows the miracle",
	    .facet = Facet::Miracles,
	    .description = "A forest seed summoned from the player's worship and cast by hand on grass north of the middle, "
	                   "as in the forest seed scenario. Six seconds in, while the camera follows the miracle, the game "
	                   "pauses, as the pause key does. Press P to continue the game.",
	    .expected = "While the game is paused, the camera comes to rest in a moment where the miracle's path stopped "
	                "and stays there; the trees and the seed stand still. When the game continues, the camera follows "
	                "the rest of the path from there.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 2.0f}},
	    .commands = {{.kind = Command::Kind::PauseGame, .delaySeconds = 6.0f, .value = 1}},
	});

	all.push_back({
	    .id = "miracles.seed_out_of_influence",
	    .name = "Forest: its miracle closes when its seed is outside the influence",
	    .facet = Facet::Miracles,
	    .description = "A forest seed summoned from the player's worship and cast by hand on grass north of the middle, "
	                   "as in the forest seed scenario. Twelve seconds in, a script puts an anti-influence of the player "
	                   "over the forest. Thus the seed over the forest is outside the player's influence.",
	    .expected = "Before the anti-influence, the seed sits over the forest. At the next turn after the anti-influence, "
	                "the forest miracle closes and its seed goes. Its trees then wither away within about two seconds, as "
	                "when the miracle ends. The inspector (magic.spells) shows no forest miracle after it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 2.0f}},
	    .commands = {{.kind = Command::Kind::CallNative,
	                  .delaySeconds = 12.0f,
	                  .script = "INFLUENCE_POSITION",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Position, .point = {0.0f, 40.0f}},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 30.0f},
	                                      {.kind = ScriptArgument::Kind::Integer, .number = 0.0f},
	                                      {.kind = ScriptArgument::Kind::Integer, .number = 1.0f}}}},
	});

	// The forest's outermost tree on its east, and where the hand puts it down, south east of the forest
	constexpr glm::vec2 k_EastTree {10.75f, 40.0f};
	constexpr size_t k_Action = 3;
	all.push_back({
	    .id = "miracles.forest_tree_put_down",
	    .name = "Forest: a magic tree pulled up and put down",
	    .facet = Facet::Miracles,
	    .description = "A forest seed summoned from the player's worship and cast by hand on grass north of the middle. "
	                   "Once the camera's flight round it is over the camera looks at the forest's east edge; the hand "
	                   "pulls up the outermost tree there and puts it down gently on the grass to the lower right.",
	    .expected = "The seed rides over the forest's tallest tree as before. The tree comes free with its roots and is "
	                "held upright. Put down, it stands upright on the land at its foot, as in the original game, with no "
	                "puff of smoke and no new forest: a magic tree stays the forest's and is not planted again.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {26.0f, 6.0f, 40.0f}, .look = {k_EastTree.x, 1.5f, k_EastTree.y}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 2.0f}},
	    .commands = {{.kind = Kind::Reframe, .delaySeconds = 22.0f},
	                 {.kind = Kind::PointerTo, .delaySeconds = 1.0f, .point = {0.5f, 0.5f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerSweep, .delaySeconds = 0.3f, .point = {0.0f, 0.2f}, .amount = 1.0f},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 2.0f, .value = k_Action},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.6f, 0.62f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 2.0f, .value = k_Action},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 0.15f, .value = k_Action}},
	});

	all.push_back({
	    .id = "miracles.forest_recast_keeps_its_trees",
	    .name = "Forest: a cast again from its seed makes only the trees that are left",
	    .facet = Facet::Miracles,
	    .description = "A forest seed summoned from the player's worship and cast by hand on grass north of the middle, as "
	                   "in the forest seed scenario. A storage pit with no wood stands east of the forest. At 25 seconds "
	                   "the hand puts seventeen of the eighteen trees into the pit, one at a time. Two seconds later the "
	                   "hand takes back the seed over the forest. Three seconds later the hand casts the seed again on "
	                   "the grass south of the old forest.",
	    .expected = "The pit gets the wood of seventeen magic trees (the log gives the amount). At the take, the forest "
	                "miracle closes down and its last tree withers away. The seed keeps one tree (the inspector shows "
	                "storedMaxObjects 1 on the held seed). The cast again plants one magic tree, not eighteen. Thus each "
	                "cast gives the wood of its eighteen trees one time only, as in the original game.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 0.0f}, {40.0f, 60.0f}}},
	    .objects = {{.type = AbodeInfo::CelticStoragePit, .offset = {30.0f, 40.0f}, .storedFood = 0, .storedWood = 0}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 2.0f}},
	    .commands = {{.kind = Kind::GiveMagicTreesToStore, .delaySeconds = 25.0f, .value = 1, .object = 0},
	                 {.kind = Kind::HandTakeShownSeed, .delaySeconds = 2.0f},
	                 {.kind = Kind::HandCastAtPoint, .delaySeconds = 3.0f, .point = {0.0f, 15.0f}}},
	});

	all.push_back({
	    .id = "miracles.forest_emptied",
	    .name = "Forest: the forest goes with its last tree",
	    .facet = Facet::Miracles,
	    .description = "A forest seed summoned from the player's worship and cast by hand on grass north of the middle, as "
	                   "in the forest seed scenario. A storage pit with no wood stands east of the forest. At 25 seconds "
	                   "the hand puts seventeen of the eighteen trees into the pit, one at a time. Three seconds later it "
	                   "puts the last tree into the pit. Two seconds later the hand presses where the seed sat.",
	    .expected = "While one tree stands, the seed sits on top of it. When the last tree goes into the pit, the forest "
	                "goes from the land at once. At the next turn the forest miracle closes down, and its seed sinks out "
	                "of sight under the land, as in the original game. The press finds no seed: the hand grips the land. "
	                "The inspector (objects.find) shows no MagicForest and no forest of the land there.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 14.0f, 18.0f}, .look = {0.0f, 1.0f, 40.0f}},
	    .objects = {{.type = AbodeInfo::CelticStoragePit, .offset = {30.0f, 40.0f}, .storedFood = 0, .storedWood = 0}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true,
	                  .fromWorship = true,
	                  .holdBeforePress = 2.0f}},
	    .commands = {{.kind = Kind::Reframe, .delaySeconds = 22.0f},
	                 {.kind = Kind::GiveMagicTreesToStore, .delaySeconds = 3.0f, .value = 1, .object = 0},
	                 {.kind = Kind::GiveMagicTreesToStore, .delaySeconds = 3.0f, .value = 0, .object = 0},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.5f, 0.5f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 0.5f, .value = k_Action}},
	});

	all.push_back({
	    .id = "miracles.forest_camera_path",
	    .name = "Forest: the camera follows the miracle's path",
	    .facet = Facet::Miracles,
	    .description = "A forest cast by hand on grass north of the middle, as in the forest seed scenario. The player does "
	                   "not touch the camera.",
	    .expected = "At the cast the camera glides from where it is onto the start of the forest's path, which is put at "
	                "the forest, and arrives about four seconds later. Then it follows the path a little behind, at the "
	                "speed of the forest's animation sped up. When the animation comes to its last frame, the camera is "
	                "the player's again at the end of the next turn, from where it is, and flies back to where it was "
	                "going (the debug log says that the path came to its last frame and let go of the camera).",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.forest_camera_taken_back",
	    .name = "Forest: the camera taken back from its path",
	    .facet = Facet::Miracles,
	    .description = "A forest cast by hand on grass north of the middle; eight seconds after the cast the player "
	                   "presses the key that moves the camera forwards.",
	    .expected = "The camera glides onto the forest's path and follows it until the key is pressed; then it is the "
	                "player's again at once, from where it was, and moves forwards (the debug log says the player took "
	                "the camera back). Rotating, tilting or zooming would not have taken it back.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true}},
	    .commands = {{.kind = Kind::PressKey,
	                  .delaySeconds = 8.5f,
	                  .value = static_cast<size_t>(input::BindableActionMap::MOVE_FORWARDS)}},
	});

	all.push_back({
	    .id = "miracles.forest_camera_bookmark_jump",
	    .name = "Forest: a bookmark jump takes the camera from its path",
	    .facet = Facet::Miracles,
	    .description = "A forest cast by hand on grass north of the middle. Eight seconds after the cast, the player "
	                   "puts bookmark 1 on the land 150 metres east and north of the middle and presses its key.",
	    .expected = "The camera glides onto the forest's path and follows it until the key. Then the path stops at once, "
	                "and the camera flies to the bookmark and stays there, as in the original game. The end of the "
	                "forest's animation does not move the camera.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true}},
	    .commands = {{.kind = Kind::FlyToBookmark, .delaySeconds = 8.5f, .point = {150.0f, 150.0f}, .value = 0}},
	});

	all.push_back({
	    .id = "miracles.forest_withers",
	    .name = "Forest grows, then withers once let go",
	    .facet = Facet::Miracles,
	    .description = "A forest cast on grass north of the middle and closed down after 15 seconds, every 30.",
	    .expected = "Its trees grow for 15 seconds, costing 5 and 1 for each tree a turn. Closed down, every tree "
	                "shrinks by a twentieth of its size a turn and is gone within two seconds, the forest with its last "
	                "tree; then the miracle goes.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .holdSeconds = 15.0f,
	                  .repeatSeconds = 30.0f}},
	});

	all.push_back({
	    .id = "miracles.forest_beside_hut",
	    .name = "Forest beside a hut",
	    .facet = Facet::Miracles,
	    .description = "A forest cast on grass 16 units west of a hut, in the cell west of the one the hut stands in.",
	    .expected = "The trees whose places on the spiral fall in a cell the hut stands in are not planted, the others "
	                "are, however close to each other. (A forest cast in a cell the hut stands in is refused.)",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-28.0f, 20.0f}, {20.0f, 60.0f}}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {8.0f, 40.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {-8.0f, 40.0f},
	                  .handOffset = {-8.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.forest_bats",
	    .name = "An evil player's forest has bats",
	    .facet = Facet::Miracles,
	    .description = "A forest cast on grass by a player of alignment -0.8.",
	    .expected = "As any forest, but the 5 flocks over it are of bats rather than butterflies.",
	    .environment = {.dispenserGrid = false, .playerAlignment = -0.8f},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 20.0f}, {20.0f, 60.0f}}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 0.5f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.villagers_look_at_magic_trees",
	    .name = "Villagers look at the trees of a forest miracle",
	    .facet = Facet::Miracles,
	    .description = "Four villagers of the player's town stand near grass. A forest is cast by hand on the grass.",
	    .expected = "Villagers that take up the forest's call walk to a tree, turn to the next tree and look up at it, then "
	                "look about, for 2 to 5 seconds. They go from tree to tree in the forest's order, and stop after about "
	                "half to all of the trees. Then they go back to what they did before.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-40.0f, 10.0f}, {40.0f, 75.0f}}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {-25.0f, 30.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {25.0f, 45.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-20.0f, 60.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {20.0f, 20.0f}, .joinTown = true}},
	    .miracles = {{.type = MagicType::Forest,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 40.0f},
	                  .delaySeconds = 1.0f,
	                  .byHand = true}},
	});
}

void AddLandTwoShields(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.l2_shields_village",
	    .name = "Both shields at a village of the second land",
	    .facet = Facet::Miracles,
	    .description = "The second land of the story. Five villagers of the player's first town stand about a hut east "
	                   "of the town. Another player's lightning strikes by the hut, then a spiritual shield of radius 30 "
	                   "rises over it, and a physical shield rises on open land to the south east. After 20 seconds "
	                   "the hand holds a spiritual shield seed over the hut.",
	    .expected = "The town's people walk in under the spiritual shield on their own side and face out, and point, look "
	                "at the hand or stand as they shelter. A villager under the shield takes no notice of a reaction "
	                "from outside it. The solid shape of the physical dome stays at its full size, and the hand never "
	                "picks the dome: a press over it goes to the land. The held seed shows its patches that orbit it.",
	    .environment = {.land = Land::Story, .storyLand = "Land2.txt", .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_LandTwoHut + glm::vec2(-50.0f, -50.0f), k_LandTwoDome + glm::vec2(30.0f, 30.0f)}},
	    .objects = {{.type = AbodeInfo::NorseHut, .offset = k_LandTwoHut, .landTown = k_LandTwoFirstTown},
	                {.type = VillagerInfo::NorseFarmerMale,
	                 .offset = k_LandTwoHut + glm::vec2(-45.0f, 0.0f),
	                 .landTown = k_LandTwoFirstTown},
	                {.type = VillagerInfo::NorseForesterMale,
	                 .offset = k_LandTwoHut + glm::vec2(25.0f, 5.0f),
	                 .landTown = k_LandTwoFirstTown},
	                {.type = VillagerInfo::NorseHousewifeFemale,
	                 .offset = k_LandTwoHut + glm::vec2(0.0f, 28.0f),
	                 .landTown = k_LandTwoFirstTown},
	                {.type = VillagerInfo::NorseFishermanMale,
	                 .offset = k_LandTwoHut + glm::vec2(10.0f, -25.0f),
	                 .landTown = k_LandTwoFirstTown},
	                {.type = VillagerInfo::NorseLeaderMale,
	                 .offset = k_LandTwoHut + glm::vec2(12.0f, 5.0f),
	                 .landTown = k_LandTwoFirstTown}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = k_LandTwoHut + glm::vec2(12.0f, 5.0f),
	                  .handOffset = k_LandTwoHut + glm::vec2(12.0f, -10.0f),
	                  .handHeight = 15.0f,
	                  .delaySeconds = 0.5f,
	                  .holdSeconds = 2.0f,
	                  .player = PlayerNames::PLAYER_TWO},
	                 {.type = MagicType::Shield, .point = k_LandTwoHut, .delaySeconds = 4.0f},
	                 {.type = MagicType::PhysicalShield, .point = k_LandTwoDome, .delaySeconds = 5.0f}},
	    .commands = {{.kind = Kind::HoldSeed, .delaySeconds = 20.0f, .value = static_cast<size_t>(SpellSeedType::Shield)}},
	    .hand = HandHold {.offset = k_LandTwoHut + glm::vec2(0.0f, -10.0f), .height = 8.0f},
	});
}

void AddShieldOnSlope(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.l2_physical_shield_on_slope",
	    .name = "A physical shield on a slope of the second land",
	    .facet = Facet::Miracles,
	    .description = "The second land of the story. A physical shield rises on a slope west of the first town's hut.",
	    .expected = "The dome takes the shape of the land under it while it grows, spins and bobs. Its edge stays at the "
	                "same depth in the land all around: up the slope and down the slope. Its solid shape follows the land "
	                "in the same way.",
	    .environment = {.land = Land::Story, .storyLand = "Land2.txt", .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_LandTwoSlope + glm::vec2(-45.0f, -45.0f), k_LandTwoSlope + glm::vec2(45.0f, 45.0f)}},
	    .miracles = {{.type = MagicType::PhysicalShield, .point = k_LandTwoSlope, .delaySeconds = 1.0f}},
	    .checks =
	        {{.label = "the dome stands", .quantity = checks::Quantity::PhysicalShields, .afterTurns = 60, .atLeast = 1.0},
	         {.label = "the land under the edge of the dome slopes",
	          .quantity = checks::Quantity::DomeBaseLandSpread,
	          .afterTurns = 60,
	          .atLeast = 3.0},
	         {.label = "the edge of the solid shape stays at one depth in the land",
	          .quantity = checks::Quantity::DomeBaseSpread,
	          .afterTurns = 60,
	          .atMost = 0.05}},
	});
}
} // namespace

void testbed_scenarios::AddShieldForestScenarios(std::vector<Scenario>& all)
{
	AddShields(all);
	AddForests(all);
	AddLandTwoShields(all);
	AddShieldOnSlope(all);
}
