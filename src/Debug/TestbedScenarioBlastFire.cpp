/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the beam explosion at each of its levels, on land and on the water, of fire spreading, of
// the water putting it out and growing trees, and of fireballs setting a building alight

#include "Common/IntegerSteps.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
/// The middle of the testbed's lake, from the middle of the map
constexpr glm::vec2 k_Lake {0.0f, 220.0f};
/// Where the blasts land on dry land
constexpr glm::vec2 k_Ground {0.0f, 40.0f};

/// A hut with a few of its people about it, some trees and a statue round a point
std::vector<ObjectSetup> Village(glm::vec2 at)
{
	return {
	    {.type = AbodeInfo::NorseHut, .offset = at + glm::vec2(6.0f, 4.0f), .yawDegrees = 200.0f},
	    {.type = TreeInfo::Oak, .offset = at + glm::vec2(-7.0f, 3.0f)},
	    {.type = TreeInfo::Beech, .offset = at + glm::vec2(-3.0f, -8.0f)},
	    {.type = TreeInfo::Conifer, .offset = at + glm::vec2(10.0f, -6.0f)},
	    {.type = TreeInfo::Pine, .offset = at + glm::vec2(-12.0f, 9.0f)},
	    {.type = FeatureInfo::AztcStatue, .offset = at + glm::vec2(2.0f, 10.0f)},
	    {.type = VillagerInfo::NorseFarmerMale, .offset = at + glm::vec2(3.0f, -3.0f), .joinTown = true},
	    {.type = VillagerInfo::NorseHousewifeFemale, .offset = at + glm::vec2(-4.0f, 2.0f), .joinTown = true},
	    {.type = VillagerInfo::NorseForesterMale, .offset = at + glm::vec2(14.0f, 12.0f), .joinTown = true},
	};
}

/// The village with more of its people about, a little way from its trees, to watch going back after reacting
std::vector<ObjectSetup> ReactionsVillage()
{
	auto objects = Village({0.0f, 40.0f});
	for (const auto offset :
	     {glm::vec2(18.0f, 28.0f), glm::vec2(22.0f, 31.0f), glm::vec2(15.0f, 24.0f), glm::vec2(25.0f, 26.0f)})
	{
		objects.push_back({.type = VillagerInfo::NorseFarmerMale, .offset = offset, .joinTown = true});
	}
	return objects;
}

/// A forest of a few rows of trees, a few metres apart
std::vector<ObjectSetup> Forest(glm::vec2 at, int rows, int columns, float spacing)
{
	constexpr std::array k_Kinds {TreeInfo::Oak, TreeInfo::Beech, TreeInfo::Conifer, TreeInfo::Birch, TreeInfo::Pine};
	std::vector<ObjectSetup> trees;
	for (int z = 0; z < rows; ++z)
	{
		for (int x = 0; x < columns; ++x)
		{
			const auto kind = k_Kinds.at(static_cast<size_t>(x + z) % k_Kinds.size());
			trees.push_back({.type = kind,
			                 .offset = at + glm::vec2(static_cast<float>(x) - static_cast<float>(columns - 1) * 0.5f,
			                                          static_cast<float>(z)) *
			                                    spacing,
			                 .yawDegrees = static_cast<float>((x * 37 + z * 71) % 360)});
		}
	}
	return trees;
}

void AddBlasts(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.blast",
	    .name = "Blast in a village",
	    .facet = Facet::Miracles,
	    .description = "A blast cast by hand at the land by a hut, trees, a statue and three villagers, every 20 seconds.",
	    .expected =
	        "A white beam drops from high above onto the point in 0.4 s; it lands with a bang, the camera shakes "
	        "for 0.7 s and three cones spread across the land while a soft light flashes on it. Rubble (a heap of "
	        "roots) lies at the centre with a puff of brown dust, rock pieces fly out, and the wave spreading at "
	        "20 m/s shatters the trees, the statue and the hut one a step: the trees and the statue break into pieces and "
	        "go; the hut breaks into pieces too but stays, with no life left. The villagers are not shattered, but "
	        "the heat sets the nearest alight and they run burning. Smoke rises from 1.2 s for 4 s. The effect "
	        "closes at 6 s.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Ground - glm::vec2(25.0f), k_Ground + glm::vec2(25.0f)}},
	    .objects = Village(k_Ground),
	    .miracles = {{.type = MagicType::ExplosionOne,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 2.0f,
	                  .repeatSeconds = 20.0f,
	                  .byHand = true}},
	});

	all.push_back({
	    .id = "miracles.blast_pu1",
	    .name = "Blast, first power-up",
	    .facet = Facet::Miracles,
	    .description = "The first power-up's blast at the land by a village: the centre and six more round it.",
	    .expected = "The centre blast as the plain one does, then six more, one every third of a second from 0.9 s, each "
	                "30 to 50 m out at random, each with its own beam, bang, shake, cones, rubble, smoke and wave. All "
	                "stop at 6 s, cutting the later ones' heat short.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(55.0f), k_Ground + glm::vec2(55.0f)},
	                .distance = 1.2f},
	    .objects = Village(k_Ground),
	    .miracles = {{.type = MagicType::ExplosionOnePuOne,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 2.0f,
	                  .repeatSeconds = 20.0f}},
	});

	all.push_back({
	    .id = "miracles.blast_pu2",
	    .name = "Blast, extreme",
	    .facet = Facet::Miracles,
	    .description = "The extreme blast by a village: the centre with twice the reach, six more at 25 to 40 m, then a "
	                   "barrage of about 28 at 20 to 60 m from 6.9 s.",
	    .expected = "The centre blast, heat 800 over 10 m; six more at random intervals of half a second to a second from "
	                "0.9 s; then from 6.9 s blasts every quarter second on average all round, until the effect closes at "
	                "13.9 s. The late ones show only their beams.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(65.0f), k_Ground + glm::vec2(65.0f)},
	                .distance = 1.3f},
	    .objects = Village(k_Ground),
	    .miracles = {{.type = MagicType::ExplosionOnePuTwo,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 2.0f,
	                  .repeatSeconds = 25.0f}},
	});

	all.push_back({
	    .id = "miracles.blast_pu2_fixed_receivers",
	    .name = "Extreme blast over things that take no effect",
	    .facet = Facet::Miracles,
	    .description = "An extreme blast at bare land. Round its point stand four script scrolls, two street lanterns and "
	                   "two statues.",
	    .expected = "The wave shatters the statues and the lanterns. The scrolls take no effect, so the wave goes past "
	                "them and they stay.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(40.0f), k_Ground + glm::vec2(40.0f)},
	                .distance = 1.0f},
	    .objects = {{.type = MobileStaticInfo::StreetLantern, .offset = k_Ground + glm::vec2(-4.0f, 3.0f)},
	                {.type = MobileStaticInfo::StreetLantern, .offset = k_Ground + glm::vec2(3.0f, -4.0f)},
	                {.type = FeatureInfo::AztcStatue, .offset = k_Ground + glm::vec2(-6.0f, -6.0f)},
	                {.type = FeatureInfo::AztcStatue, .offset = k_Ground + glm::vec2(6.0f, 6.0f)}},
	    .miracles = {{.type = MagicType::ExplosionOnePuTwo,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 2.0f}},
	    .highlights = {{.kind = 0, .offset = k_Ground + glm::vec2(-8.0f, 0.0f)},
	                   {.kind = 0, .offset = k_Ground + glm::vec2(8.0f, 0.0f)},
	                   {.kind = 2, .offset = k_Ground + glm::vec2(0.0f, 8.0f)},
	                   {.kind = 3, .offset = k_Ground + glm::vec2(0.0f, -8.0f)}},
	    .checks = {{.label = "the four scrolls stand before the blast",
	                .quantity = checks::Quantity::Entities,
	                .kind = "highlights",
	                .afterTurns = 10,
	                .atLeast = 4.0},
	               {.label = "the wave shatters a statue",
	                .quantity = checks::Quantity::Entities,
	                .kind = "features",
	                .afterTurns = 200,
	                .atMost = 1.0},
	               {.label = "the wave shatters a street lantern",
	                .quantity = checks::Quantity::Entities,
	                .kind = "street lanterns",
	                .afterTurns = 200,
	                .atMost = 1.0},
	               {.label = "the four scrolls stay after the blast",
	                .quantity = checks::Quantity::Entities,
	                .kind = "highlights",
	                .afterTurns = 200,
	                .atLeast = 4.0}},
	});

	all.push_back({
	    .id = "miracles.blast_pu2_physical_shield",
	    .name = "Extreme blast on a physical shield",
	    .facet = Facet::Miracles,
	    .description = "The player casts a physical shield at bare land with no prayer power to spare. Another player casts "
	                   "an extreme blast at the middle of the shield four seconds later.",
	    .expected = "The wave does not strike the shield: only a spiritual shield stops the wave. The wave breaks the "
	                "dome into pieces and destroys it at once: the dome, its sparkles and its hum go without a fade. No "
	                "new dome rises, and the shield miracle goes in the same turn.",
	    .environment = {.dispenserGrid = false, .prayer = 0.0f},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(40.0f), k_Ground + glm::vec2(40.0f)},
	                .distance = 1.0f},
	    .miracles = {{.type = MagicType::PhysicalShield, .point = k_Ground, .delaySeconds = 0.5f},
	                 {.type = MagicType::ExplosionOnePuTwo,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 4.0f,
	                  .player = PlayerNames::PLAYER_TWO}},
	    .checks =
	        {{.label = "the dome stands before the blast",
	          .quantity = checks::Quantity::PhysicalShields,
	          .afterTurns = 35,
	          .atLeast = 1.0},
	         {.label = "the shield miracle runs before the blast",
	          .quantity = checks::Quantity::Entities,
	          .kind = "shield miracles",
	          .afterTurns = 35,
	          .atLeast = 1.0},
	         {.label = "the wave destroys the dome",
	          .quantity = checks::Quantity::PhysicalShields,
	          .afterTurns = 41,
	          .byTurn = 200,
	          .atMost = 0.0},
	         {.label = "the shield miracle goes",
	          .quantity = checks::Quantity::Entities,
	          .kind = "shield miracles",
	          .afterTurns = 41,
	          .byTurn = 200,
	          .atMost = 0.0},
	         {.label = "no new dome rises", .quantity = checks::Quantity::PhysicalShields, .afterTurns = 210, .atMost = 0.0}},
	});

	all.push_back({
	    .id = "miracles.blast_pu2_paid_physical_shield",
	    .name = "Extreme blast on a physical shield with prayer power",
	    .facet = Facet::Miracles,
	    .description = "The player casts a physical shield at bare land and has much prayer power. Another player casts an "
	                   "extreme blast at the middle of the shield four seconds later.",
	    .expected = "The prayer power does not keep the dome. The wave does not strike the shield. It breaks the dome into "
	                "pieces and destroys it at once. The shield miracle goes in the same turn as the dome.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(40.0f), k_Ground + glm::vec2(40.0f)},
	                .distance = 1.0f},
	    .miracles = {{.type = MagicType::PhysicalShield, .point = k_Ground, .delaySeconds = 0.5f},
	                 {.type = MagicType::ExplosionOnePuTwo,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 4.0f,
	                  .player = PlayerNames::PLAYER_TWO}},
	    .checks = {{.label = "the dome stands in the turn before the blast destroys it",
	                .quantity = checks::Quantity::PhysicalShields,
	                .afterTurns = 44,
	                .atLeast = 1.0},
	               {.label = "the shield miracle runs in the turn before the blast",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 44,
	                .atLeast = 1.0},
	               {.label = "the wave destroys the dome",
	                .quantity = checks::Quantity::PhysicalShields,
	                .afterTurns = 45,
	                .atMost = 0.0},
	               {.label = "the older shield miracle goes in the same turn",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 45,
	                .atMost = 0.0}},
	});

	all.push_back({
	    .id = "miracles.physical_shield_after_blast_cast",
	    .name = "Physical shield cast after a blast",
	    .facet = Facet::Miracles,
	    .description = "Another player casts an extreme blast at bare land. Before the beam lands, the player casts a "
	                   "physical shield at the same point.",
	    .expected = "The wave breaks the dome into pieces and destroys it at once. The shield miracle is newer than the "
	                "blast, so it takes its turn before the blast. Thus it goes one turn after its dome.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(40.0f), k_Ground + glm::vec2(40.0f)},
	                .distance = 1.0f},
	    .miracles = {{.type = MagicType::ExplosionOnePuTwo,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 0.5f,
	                  .player = PlayerNames::PLAYER_TWO},
	                 {.type = MagicType::PhysicalShield, .point = k_Ground, .delaySeconds = 0.6f}},
	    .checks = {{.label = "the dome stands in the turn before the blast destroys it",
	                .quantity = checks::Quantity::Entities,
	                .kind = "domes",
	                .afterTurns = 9,
	                .atLeast = 1.0},
	               {.label = "the wave destroys the dome",
	                .quantity = checks::Quantity::Entities,
	                .kind = "domes",
	                .afterTurns = 10,
	                .atMost = 0.0},
	               {.label = "the newer shield miracle stays in the turn of the blast",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 10,
	                .atLeast = 1.0},
	               {.label = "the shield miracle goes in the next turn",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 11,
	                .atMost = 0.0}},
	});

	all.push_back({
	    .id = "miracles.blast_pu2_broken_physical_shield",
	    .name = "Extreme blast on a broken physical shield",
	    .facet = Facet::Miracles,
	    .description = "The player casts a physical shield at bare land. The shield breaks after 3.3 seconds, and its people "
	                   "react to its fall. Another player casts an extreme blast at the middle of the shield four seconds "
	                   "after the start.",
	    .expected = "The broken shield closes down and its dome starts to fade. The wave destroys the fading dome at "
	                "once. The reaction to the fall stays while the dome fades. It stays with the miracle after the dome "
	                "has gone, and it goes with the miracle.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Ground - glm::vec2(40.0f), k_Ground + glm::vec2(40.0f)},
	                .distance = 1.0f},
	    .miracles = {{.type = MagicType::PhysicalShield, .point = k_Ground, .delaySeconds = 0.5f, .breakSeconds = 3.3f},
	                 {.type = MagicType::ExplosionOnePuTwo,
	                  .point = k_Ground,
	                  .handOffset = k_Ground,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 4.0f,
	                  .player = PlayerNames::PLAYER_TWO}},
	    .checks = {{.label = "the dome stands before the blast",
	                .quantity = checks::Quantity::PhysicalShields,
	                .afterTurns = 35,
	                .atLeast = 1.0},
	               {.label = "the wave destroys the dome",
	                .quantity = checks::Quantity::PhysicalShields,
	                .afterTurns = 41,
	                .byTurn = 200,
	                .atMost = 0.0},
	               {.label = "the reaction to the fall stays while the dome fades",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield fall reactions",
	                .afterTurns = 42,
	                .atLeast = 1.0},
	               {.label = "the shield miracle goes",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield miracles",
	                .afterTurns = 41,
	                .byTurn = 200,
	                .atMost = 0.0},
	               {.label = "the reaction to the fall goes with the miracle",
	                .quantity = checks::Quantity::Entities,
	                .kind = "shield fall reactions",
	                .afterTurns = 43,
	                .byTurn = 200,
	                .atMost = 0.0}},
	});

	all.push_back({
	    .id = "miracles.blast_water",
	    .name = "Blast on the water",
	    .facet = Facet::Miracles,
	    .description = "A blast at the middle of the testbed's lake, every 15 seconds.",
	    .expected = "The beam drops onto the water; instead of rubble three rings spread on the water to 5, 7 and 10 m "
	                "in 0.7 s, rock pieces fly up and fall into the water without rings or sounds, and white steam rises "
	                "from 1.2 s for 4 s.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Lake - glm::vec2(25.0f), k_Lake + glm::vec2(25.0f)}},
	    .miracles = {{.type = MagicType::ExplosionOne,
	                  .point = k_Lake,
	                  .handOffset = k_Lake,
	                  .handHeight = 15.0f,
	                  .delaySeconds = 2.0f,
	                  .repeatSeconds = 15.0f}},
	});
}

void AddFire(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.forest_fire",
	    .name = "Fire spreading through a forest",
	    .facet = Facet::Miracles,
	    .description = "A fireball thrown into the front row of a forest of 35 trees, 6 m apart.",
	    .expected = "The trees the ball passes catch; flames lick at their lower branches, and over the next minutes the "
	                "fire spreads tree to tree through the forest as one blaze, the land lit and crackling. Trees that "
	                "burn down char grey and go; the fire dies out where nothing is left to burn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 25.0f}, {20.0f, 70.0f}}},
	    .objects = Forest({0.0f, 30.0f}, 7, 5, 6.0f),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 30.0f},
	                  .handOffset = {0.0f, -5.0f},
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 4.0f, 30.0f},
	                  .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "nature.burning_trees_by_distance",
	    .name = "Burning trees near and far",
	    .facet = Facet::Nature,
	    .description =
	        "Four oaks catch fire in a line east of the lake that goes away from the camera, about 50, 120, 195 and 275 m "
	        "from it. The camera looks along the line from one side, so the near oak does not hide the far ones.",
	    .expected = "Each tree takes its new flames from the model that it is drawn as: the near tree from its full model, "
	                "the far trees from their less detailed models, the farthest from its flat far card. The flames stay "
	                "on the parts that are drawn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {40.0f, 14.0f, -90.0f}, .look = {80.0f, 6.0f, 60.0f}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {80.0f, -60.0f}, .alight = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 20.0f}, .alight = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 100.0f}, .alight = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 180.0f}, .alight = true}},
	});

	all.push_back({
	    .id = "nature.burning_dead_trees_by_distance",
	    .name = "Burning dead trees near and far",
	    .facet = Facet::Nature,
	    .description =
	        "Four dead oaks catch fire in a line east of the lake that goes away from the camera, about 50, 120, 195 "
	        "and 275 m from it. The camera looks along the line from one side.",
	    .expected = "Each dead tree takes its new flames from the model that it is drawn as, as a living tree does: the near "
	                "dead tree from its full model, a far dead tree from the less detailed model that it is drawn as. A "
	                "dead tree keeps its detail twice as far as a living tree. The flames stay on the parts that are drawn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {40.0f, 14.0f, -90.0f}, .look = {80.0f, 6.0f, 60.0f}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {80.0f, -60.0f}, .alight = true, .dead = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 20.0f}, .alight = true, .dead = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 100.0f}, .alight = true, .dead = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 180.0f}, .alight = true, .dead = true}},
	});

	all.push_back({
	    .id = "nature.burning_felled_trees_by_distance",
	    .name = "Burning felled trees near and far",
	    .facet = Facet::Nature,
	    .description = "Four oaks lie felled as a forester fells them and catch fire, in the line of "
	                   "nature.burning_dead_trees_by_distance, about 50, 120, 195 and 275 m from the camera. Beside each "
	                   "one, 12 m to the west, a felled oak that does not burn. The camera looks along the line from one "
	                   "side.",
	    .expected = "The game draws a felled tree two times in each frame: first charred and with the glow of its fire "
	                "when it burns, then with the usual look over it at the same depth. Thus a near burning felled tree "
	                "shows the usual look of a felled tree with its flames on it, not charred and with no glow. Where a "
	                "felled tree fades out in the distance, both draws blend, so it fades less than a dead tree, and a "
	                "burning one shows a little of its charred look through the second draw.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {40.0f, 14.0f, -90.0f}, .look = {80.0f, 6.0f, 60.0f}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {80.0f, -60.0f}, .alight = true, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 20.0f}, .alight = true, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 100.0f}, .alight = true, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {80.0f, 180.0f}, .alight = true, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {68.0f, -60.0f}, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {68.0f, 20.0f}, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {68.0f, 100.0f}, .dead = true, .felled = true},
	                {.type = TreeInfo::Oak, .offset = {68.0f, 180.0f}, .dead = true, .felled = true}},
	});

	all.push_back({
	    .id = "nature.felled_trees_burn_into_the_lake",
	    .name = "Burning felled trees that lie into the lake",
	    .facet = Facet::Nature,
	    .description = "Two dead oaks lie on the land south of the lake and catch fire. Their roots are on dry land, 5 m "
	                   "from the coast. The west oak lies to the north, with its crown over the coast and the shallow water. "
	                   "The east oak lies to the south, on dry land only. A third burning oak lies to the north, far from "
	                   "the lake.",
	    .expected = "The game cools a fire by the land at the middle of the burning thing, not at its roots. The middle of the "
	                "oak that lies into the lake is over the coast, so its fire cools as in the water and goes out in a few "
	                "seconds. The oak that lies to the south and the oak far from the lake burn on.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 14.0f, 112.0f}, .look = {0.0f, 1.0f, 138.0f}},
	    .objects =
	        {{.type = TreeInfo::Oak, .offset = {-12.0f, 135.0f}, .alight = true, .dead = true, .leanDegrees = {-90.0f, 0.0f}},
	         {.type = TreeInfo::Oak, .offset = {12.0f, 135.0f}, .alight = true, .dead = true, .leanDegrees = {90.0f, 0.0f}},
	         {.type = TreeInfo::Oak, .offset = {40.0f, 110.0f}, .alight = true, .dead = true, .leanDegrees = {-90.0f, 0.0f}}},
	});

	all.push_back({
	    .id = "miracles.burnt_buildings",
	    .name = "Huts burnt down, two of them held by a script",
	    .facet = Facet::Miracles,
	    .description = "Three huts in a row, each with little life left, catch fire. A script holds the middle hut and "
	                   "the east hut. Only a twentieth of the east hut stands built.",
	    .expected = "When the fire takes the last of its life, a ghost of each hut flickers out where it stands. The west "
	                "hut goes from the land. The middle hut and the east hut stay, and their fires stop. Nothing of the "
	                "east hut stays built, but it gets all of its life again and stays a building site.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Ground - glm::vec2(20.0f), k_Ground + glm::vec2(20.0f)}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Ground + glm::vec2(-12.0f, 0.0f), .life = 0.02f, .alight = true},
	                {.type = AbodeInfo::CelticHut, .offset = k_Ground, .life = 0.02f, .inScript = true, .alight = true},
	                {.type = AbodeInfo::CelticHut,
	                 .offset = k_Ground + glm::vec2(12.0f, 0.0f),
	                 .inScript = true,
	                 .built = 0.05f,
	                 .alight = true}},
	});

	all.push_back({
	    .id = "miracles.broken_shack_burns",
	    .name = "A burning shack broken by thrown boulders",
	    .facet = Facet::Miracles,
	    .description = "A shack catches fire. One second later, two small boulders thrown from the south break holes in it.",
	    .expected = "After the boulders break the shack, the new flames start on the broken model only. As in the game, "
	                "they start on one part of the model that stands, not in a hole and not on the whole model.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Ground - glm::vec2(15.0f), k_Ground + glm::vec2(15.0f)}},
	    .objects = {{.type = AbodeInfo::CelticShackX, .offset = k_Ground + glm::vec2(0.0f, 10.0f), .alight = true},
	                {.type = MobileStaticInfo::Boulder1Chalk, .offset = k_Ground + glm::vec2(-1.0f, -20.0f)},
	                {.type = MobileStaticInfo::Boulder1Chalk, .offset = k_Ground + glm::vec2(1.0f, -20.0f)}},
	    .throws = {{.object = 1,
	                .from = k_Ground + glm::vec2(-1.0f, -20.0f),
	                .height = 4.0f,
	                .velocity = {0.0f, 4.0f, 20.0f},
	                .delaySeconds = 1.0f},
	               {.object = 2,
	                .from = k_Ground + glm::vec2(1.0f, -20.0f),
	                .height = 4.0f,
	                .velocity = {0.0f, 4.0f, 20.0f},
	                .delaySeconds = 1.5f}},
	});

	all.push_back({
	    .id = "miracles.half_built_hut_burns",
	    .name = "A hut half built catches fire",
	    .facet = Facet::Miracles,
	    .description = "A hut stands half built. It catches fire. A whole hut beside it catches fire too.",
	    .expected = "The part of the half built hut that stands becomes grey and glows with the heat as the whole hut "
	                "does.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Ground - glm::vec2(12.0f), k_Ground + glm::vec2(12.0f)}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Ground + glm::vec2(-6.0f, 0.0f), .built = 0.5f, .alight = true},
	                {.type = AbodeInfo::CelticHut, .offset = k_Ground + glm::vec2(6.0f, 0.0f), .alight = true}},
	});

	// The footprint of a burnt building, when its town plans it again and when it does not
	all.push_back({
	    .id = "miracles.burnt_hut_footprint",
	    .name = "The footprints of two huts that burn down",
	    .facet = Facet::Miracles,
	    .description = "Two finished huts of the town, 12 metres apart, catch fire with little life left. The town does "
	                   "not plan the west hut again when it goes, as a hut that a scaffold made. It plans the east hut "
	                   "again, as any finished hut of a town.",
	    .expected = "When the fire takes the last of its life, each hut goes from the land and a ghost of it flickers "
	                "out. The footprint of the west hut goes from the land at once and does not come back. At the next "
	                "turns of the town, a new site of the east hut with nothing built comes at the same place. As in the "
	                "game, the site paints the same footprint, and the footprint stays until the builders finish the hut. "
	                "A far block shows the old footprint until the camera comes near, as in the game.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Ground - glm::vec2(15.0f), k_Ground + glm::vec2(15.0f)}},
	    .objects = {{.type = AbodeInfo::CelticHut,
	                 .offset = k_Ground + glm::vec2(-6.0f, 0.0f),
	                 .life = 0.02f,
	                 .notPlannedAgain = true,
	                 .alight = true},
	                {.type = AbodeInfo::CelticHut, .offset = k_Ground + glm::vec2(6.0f, 0.0f), .life = 0.02f, .alight = true}},
	    .checks = {{.label = "the footprint of the west hut goes when the hut burns down",
	                .quantity = checks::Quantity::FootprintsNear,
	                .point = k_Ground + glm::vec2(-6.0f, 0.0f),
	                .radius = 3.0f,
	                .afterTurns = 20,
	                .byTurn = 900,
	                .atMost = 0.0},
	               {.label = "the footprint of the west hut does not come back",
	                .quantity = checks::Quantity::FootprintsNear,
	                .point = k_Ground + glm::vec2(-6.0f, 0.0f),
	                .radius = 3.0f,
	                .afterTurns = 1200,
	                .atMost = 0.0},
	               {.label = "the new site of the east hut paints its footprint",
	                .quantity = checks::Quantity::FootprintsNear,
	                .point = k_Ground + glm::vec2(6.0f, 0.0f),
	                .radius = 3.0f,
	                .afterTurns = 1200,
	                .atLeast = 1.0}},
	});

	// A field of a town that an effect destroys keeps its place and its footprint
	all.push_back({
	    .id = "miracles.field_destroyed_by_effect",
	    .name = "A field of the town destroyed by an effect",
	    .facet = Facet::Miracles,
	    .description = "A hut of the town and a ripe wheat field beside it. After three seconds an effect destroys the "
	                   "field, as a lightning bolt or a meteor does.",
	    .expected = "As in the game, the effect takes only the crop of the field. The field stays where it is, with its "
	                "footprint, and no ghost flickers out. The town does not plan the field again and makes no new site "
	                "there. The hut does not change.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Ground - glm::vec2(20.0f), k_Ground + glm::vec2(20.0f)}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Ground + glm::vec2(-12.0f, 0.0f)},
	                {.type = FieldTypeInfo::Wheat, .offset = k_Ground + glm::vec2(6.0f, 0.0f), .ripeCrop = true}},
	    .commands = {{.kind = Command::Kind::DestroyObjectByEffect, .delaySeconds = 3.0f, .object = 1}},
	    .checks = {{.label = "the hut and the field stay after the effect",
	                .quantity = checks::Quantity::ObjectsAlive,
	                .afterTurns = 200,
	                .atLeast = 2.0}},
	});

	// The smoke of a fire in clear weather, where only the wind of the climates blows
	all.push_back({
	    .id = "sky.climate_wind_smoke",
	    .name = "The wind of the climate blows the smoke of a fire",
	    .facet = Facet::Sky,
	    .description = "A hut burns in clear weather with no storm. The air has no wind of its own, so only the wind of "
	                   "the island's climate blows. The game counts the wind of the global climate two times.",
	    .expected = "The smoke and the steam of the hut lean and drift along the wind of the climate as they rise. They "
	                "do not go straight up.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 14.0f, 14.0f}, .look = {0.0f, 7.0f, 40.0f}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Ground, .alight = true}},
	});

	// A burning hut in a mist: the game sorts all the flames of a fire as one thing at the place of the hut
	all.push_back({
	    .id = "miracles.fire_flames_in_mist",
	    .name = "The flames of a burning hut in a mist",
	    .facet = Facet::Miracles,
	    .description = "A hut burns on bare land. A script makes a white mist, mostly opaque, 3 above the land and 1.5 in "
	                   "front of the middle of the hut. The camera is still, before the hut and a little above it.",
	    .expected = "The mist takes the light of the land, thus it shows little against the land, but it dims the flames "
	                "behind it. The game sorts the flames of the fire as one thing at the place of the hut on the land. "
	                "The mist is nearer to the camera than that place, thus all the flames show dimmed, also a flame on "
	                "the front of the roof. No flame shows bright.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 7.0f, 27.0f}, .look = {0.0f, 3.0f, 40.0f}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Ground, .alight = true}},
	    .commands = {{.kind = Command::Kind::CallNative,
	                  .delaySeconds = 0.5f,
	                  .script = "CREATE_MIST",
	                  .scriptArguments =
	                      {{.kind = ScriptArgument::Kind::Position, .point = k_Ground - glm::vec2 {0.0f, 1.5f}, .height = 3.0f},
	                       {.kind = ScriptArgument::Kind::Number, .number = 3.0f},
	                       {.kind = ScriptArgument::Kind::Number, .number = 255.0f},
	                       {.kind = ScriptArgument::Kind::Number, .number = 255.0f},
	                       {.kind = ScriptArgument::Kind::Number, .number = 255.0f},
	                       {.kind = ScriptArgument::Kind::Number, .number = 0.7f},
	                       {.kind = ScriptArgument::Kind::Number, .number = 0.6f}}}},
	});

	all.push_back({
	    .id = "miracles.fire_paused",
	    .name = "A pause while a forest burns and the hand holds fire",
	    .facet = Facet::Miracles,
	    .description = "A fireball thrown into the front row of a forest, as in the forest fire scenario. Six seconds in, "
	                   "the hand holds a fireball, and two seconds later the game pauses, as the pause key does. Press P "
	                   "to continue the game.",
	    .expected = "While the game is paused, the flames, the steam and the smoke of the burning trees stand still, "
	                "and the light of the fire on the land holds. Only the fireball in the hand moves on, very slowly, a "
	                "small step each frame. When the game continues, the fire burns on from where it stopped.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 25.0f}, {20.0f, 70.0f}}},
	    .objects = Forest({0.0f, 30.0f}, 7, 5, 6.0f),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 30.0f},
	                  .handOffset = {0.0f, -5.0f},
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 4.0f, 30.0f},
	                  .delaySeconds = 2.0f}},
	    .commands = {{.kind = Command::Kind::HoldSeed, .delaySeconds = 6.0f, .value = static_cast<size_t>(SpellSeedType::Fire)},
	                 {.kind = Command::Kind::PauseGame, .delaySeconds = 2.0f, .value = 1}},
	});

	// Six cows close together. A fireball rolls into them.
	std::vector<ObjectSetup> cows;
	cows.reserve(6);
	for (int i = 0; i < 6; ++i)
	{
		cows.push_back(
		    {.type = AnimalInfo::Cow,
		     .offset = {static_cast<float>(i % 3) * 3.0f - 3.0f, 40.0f + static_cast<float>(WholeQuotient(i, 3)) * 3.0f}});
	}
	all.push_back({
	    .id = "animals.fireball_cows",
	    .name = "Fireball at a herd of cows",
	    .facet = Facet::Miracles,
	    .description = "A fireball thrown low into six cows that stand close together.",
	    .expected = "The cows that the fire reaches catch and burn. The others run from the fire. A cow that burns until "
	                "it has no life left falls, plays its dying clip and lies dead. After a time its body goes in a puff "
	                "of grey smoke.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {15.0f, 55.0f}}},
	    .objects = cows,
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 41.5f},
	                  .handOffset = {0.0f, 32.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	});

	// One cow alone. A fireball rolls into it, so that it flees the fire while it burns to death.
	all.push_back({
	    .id = "animals.burnt_cow_stays_dead",
	    .name = "A cow that burns to death while it flees stays dead",
	    .facet = Facet::Animals,
	    .description = "A fireball thrown low into one cow. The cow catches fire and runs from the fire while it burns.",
	    .expected = "The cow burns until it has no life left. It falls, plays its dying clip and lies dead. It does not "
	                "get up again or walk when its fright ends. After a time its body goes in a puff of grey smoke.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {15.0f, 55.0f}}},
	    .objects = {{.type = AnimalInfo::Cow, .offset = {0.0f, 40.0f}}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 40.0f},
	                  .handOffset = {0.0f, 32.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "miracles.fireball_building",
	    .name = "Fireball at a hut",
	    .facet = Facet::Miracles,
	    .description = "A fireball thrown at a hut with its people round it.",
	    .expected = "The ball rolls into the hut, which catches and burns with flames over its walls, lighting the land; "
	                "its people come out. The villagers nearby react: those of its town come to beat the fire out, the "
	                "rest keep their distance; a villager the fire reaches runs about burning. The hut chars as its life "
	                "runs down.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {25.0f, 55.0f}}},
	    .objects = Village({0.0f, 40.0f}),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {6.0f, 44.0f},
	                  .handOffset = {6.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "miracles.burning_resources",
	    .name = "Burning food, wood and a storage pit",
	    .facet = Facet::Miracles,
	    .description = "Three fireballs, one each at a pile of food, a pile of wood and a storage pit stocked with both, "
	                   "with nobody about to beat the fires out.",
	    .expected = "Each catches and burns. A burning pile loses what it holds every turn while it burns (its share of its "
	                "fill for the fire's damage, at least one), sinking into the ground as it goes; the flames shrink with "
	                "what is left. A pile on its own burnt to nothing goes. The storage pit's own piles catch from the "
	                "pit and the town's store of food and wood runs down with them (the inspector's Pot amounts and the "
	                "pit's Abode food and wood).",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-30.0f, 30.0f}, {35.0f, 60.0f}}},
	    .objects =
	        {
	            {.type = AbodeInfo::CelticStoragePit,
	             .offset = {20.0f, 46.0f},
	             .yawDegrees = 180.0f,
	             .storedFood = 2000,
	             .storedWood = 1000},
	            {.type = PotInfo::MagicFood, .offset = {-20.0f, 44.0f}, .amount = 1000},
	            {.type = PotInfo::WoodPile_1, .offset = {0.0f, 44.0f}, .amount = 300},
	        },
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {-20.0f, 44.0f},
	                  .handOffset = {-20.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f},
	                 {.type = MagicType::Fireball,
	                  .point = {0.0f, 44.0f},
	                  .handOffset = {0.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f},
	                 {.type = MagicType::Fireball,
	                  .point = {20.0f, 46.0f},
	                  .handOffset = {20.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "miracles.firemen_blaze",
	    .name = "Firemen at two burning huts",
	    .facet = Facet::Miracles,
	    .description = "A fireball thrown at the first of two huts side by side, with eight of their town's people about "
	                   "them. The fire spreads to the second hut, so both burn as one blaze.",
	    .expected = "The town's people come to beat the fire out and the rest go round it. Once the first hut is beaten "
	                "below the heat the living react to, the second hut leads the blaze; those who were on their way to "
	                "beat the first go on there and, finding it no longer hot enough, decide afresh, and none is left counted "
	                "among the blaze's firemen while doing "
	                "something else (the inspector's FireGroup firemen against each one's state).",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 25.0f}, {30.0f, 60.0f}}},
	    .objects =
	        {
	            {.type = AbodeInfo::NorseHut, .offset = {0.0f, 44.0f}, .yawDegrees = 180.0f},
	            {.type = AbodeInfo::NorseHut, .offset = {9.0f, 44.0f}, .yawDegrees = 180.0f},
	            {.type = VillagerInfo::NorseFarmerMale, .offset = {-8.0f, 32.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseHousewifeFemale, .offset = {-4.0f, 30.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseForesterMale, .offset = {0.0f, 30.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseFarmerMale, .offset = {4.0f, 30.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseHousewifeFemale, .offset = {8.0f, 30.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseForesterMale, .offset = {12.0f, 30.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseFarmerMale, .offset = {16.0f, 32.0f}, .joinTown = true},
	            {.type = VillagerInfo::NorseHousewifeFemale, .offset = {-12.0f, 34.0f}, .joinTown = true},
	        },
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {0.0f, 44.0f},
	                  .handOffset = {0.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "villagers.reactions_reset",
	    .name = "Villagers going back after reacting",
	    .facet = Facet::Miracles,
	    .description = "A village's people at their work, then food poured beside them, a lightning bolt a little "
	                   "way off and a fireball thrown at one of their trees, one after another.",
	    .expected = "Each time the villagers break off to react (going for the food, running from the bolt, watching or "
	                "fighting the fire) and, once each reaction is over, go back to what they were doing before it "
	                "(the inspector's LivingAction: the state each remembered, then the state that resumes it), never "
	                "keeping a reaction they have left nor standing in no state.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-30.0f, 25.0f}, {25.0f, 60.0f}}},
	    .objects = ReactionsVillage(),
	    .miracles = {{.type = MagicType::Food,
	                  .point = {-10.0f, 30.0f},
	                  .handOffset = {-10.0f, 30.0f},
	                  .handHeight = 12.0f,
	                  .delaySeconds = 2.0f,
	                  .holdSeconds = 3.0f},
	                 {.type = MagicType::LightningBolt,
	                  .point = {-40.0f, 75.0f},
	                  .handOffset = {-40.0f, 75.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 25.0f},
	                 {.type = MagicType::Fireball,
	                  .point = {-12.0f, 49.0f},
	                  .handOffset = {-12.0f, 39.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 45.0f}},
	});

	all.push_back({
	    .id = "miracles.creature_puts_out_fire",
	    .name = "Creature putting out a fire",
	    .facet = Facet::Miracles,
	    .description = "A fireball sets alight a hut beside a caring tiger that knows the water miracle.",
	    .expected =
	        "The fire spreads from the hut to the tiger. A creature heeds only a fire it touches, so a few "
	        "seconds on it takes up its own: it leaves what it was doing, turns, holds still a moment and raises "
	        "its arms into the casting pose; the rain of the water miracle falls on it and cools its fire until it goes "
	        "out. Three seconds later it lowers its arms. Nothing it would choose for itself takes over "
	        "while it does so.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {25.0f, 60.0f}}},
	    .creatures = {{.label = "carer",
	                   .species = CreatureType::Tiger,
	                   .offset = {13.0f, 49.0f},
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .desires = {{.desire = creature_desires::Desire::Compassion}}}},
	    .objects = Village({0.0f, 40.0f}),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {6.0f, 44.0f},
	                  .handOffset = {6.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	    .commands =
	        {
	            {.kind = Command::Kind::KnowMiracle, .delaySeconds = 0.5f, .value = static_cast<size_t>(MagicType::Water)},
	        },
	});

	all.push_back({
	    .id = "miracles.creature_runs_from_fire",
	    .name = "Creature running from a fire",
	    .facet = Facet::Miracles,
	    .description = "A fireball sets alight a hut beside a tiger that has never seen the water miracle.",
	    .expected = "The fire spreads from the hut to the tiger, which can't put it out: a few seconds on it runs away "
	                "from the fire.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {45.0f, 85.0f}}},
	    .creatures = {{.label = "runner",
	                   .species = CreatureType::Tiger,
	                   .offset = {13.0f, 49.0f},
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f}}},
	    .objects = Village({0.0f, 40.0f}),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {6.0f, 44.0f},
	                  .handOffset = {6.0f, 34.0f},
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "miracles.creature_casts_on_leash",
	    .name = "Leashed creature casts a nasty miracle",
	    .facet = Facet::Miracles,
	    .description =
	        "A tiger on the learning leash, tied to a tree, knows the lightning miracle. The hand casts "
	        "lightning 45 m in front of the tiger. A villager stands 10 m past the place where the bolts strike, under "
	        "the cursor.",
	    .expected =
	        "The tiger goes to look at the place where the lightning strikes. When it finishes, it casts the "
	        "lightning miracle at the first thing near the point under the cursor, the villager here. While it casts, it "
	        "takes up no "
	        "reaction.",
	    .environment = {.dispenserGrid = false, .cursor = glm::vec2(0.5f, 0.5f)},
	    .framing = {.shot = Shot::Placed, .eye = glm::vec3(45.0f, 35.0f, 20.0f), .look = glm::vec3(0.0f, 0.0f, 95.0f)},
	    .creatures = {{.label = "caster",
	                   .species = CreatureType::Tiger,
	                   .offset = {0.0f, 40.0f},
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f}}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 95.0f}},
	                // The leash is tied to the tree, so that the hand can leave the tiger
	                {.type = TreeInfo::Oak, .offset = {-10.0f, 35.0f}}},
	    .miracles = {{.type = MagicType::LightningBolt,
	                  .point = {0.0f, 85.0f},
	                  .handOffset = {0.0f, 85.0f},
	                  .handHeight = 15.0f,
	                  .delaySeconds = 4.0f,
	                  .holdSeconds = 3.0f,
	                  .byHand = true}},
	    .commands =
	        {
	            {.kind = Command::Kind::PutOnLeash, .delaySeconds = 1.0f, .leash = LeashType::Rope},
	            {.kind = Command::Kind::TieLeash, .delaySeconds = 0.3f, .waitUntilFree = false, .object = 1},
	            {.kind = Command::Kind::KnowMiracle,
	             .delaySeconds = 0.5f,
	             .value = static_cast<size_t>(MagicType::LightningBolt)},
	        },
	});

	all.push_back({
	    .id = "miracles.fireball_water",
	    .name = "Fireballs onto the lake",
	    .facet = Facet::Miracles,
	    .description = "The fireball and its two power-ups thrown onto the testbed's lake, one after the other.",
	    .expected = "Each ball makes its splash sound as it meets the bed of the water, leaves a ring and dies at once; "
	                "no cloud of steam rises, and its own fire, quenched below steam's heat in one turn, doesn't sizzle. "
	                "The first power-up throws three balls, the second eight.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Lake - glm::vec2(30.0f, 60.0f), k_Lake + glm::vec2(30.0f)}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = k_Lake,
	                  .handOffset = k_Lake - glm::vec2(0.0f, 40.0f),
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 2.0f, 40.0f},
	                  .delaySeconds = 1.0f},
	                 {.type = MagicType::FireballPowerUpOne,
	                  .point = k_Lake,
	                  .handOffset = k_Lake - glm::vec2(0.0f, 40.0f),
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 2.0f, 40.0f},
	                  .delaySeconds = 5.0f},
	                 {.type = MagicType::FireballPowerUpTwo,
	                  .point = k_Lake,
	                  .handOffset = k_Lake - glm::vec2(0.0f, 40.0f),
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 2.0f, 40.0f},
	                  .delaySeconds = 9.0f}},
	});
}

void AddWater(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.water_trees",
	    .name = "Water on young and full grown trees",
	    .facet = Facet::Miracles,
	    .description = "The water held over three young trees on the left, then the extreme water over three full grown "
	                   "ones on the right, each for eight seconds.",
	    .expected = "The rain cloud hangs over each group with its cone of rain for 6 s, the water's time, and its rain "
	                "loop plays while it pours and fades away after. Its drops leave coloured rings. The young trees, still "
	                "growing to their full size, grow a little with each drop near them, "
	                "rustling; the extreme water grows even the full grown trees, past their full size, ever more slowly.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-25.0f, 30.0f}, {25.0f, 50.0f}}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {-18.0f, 38.0f}, .scale = 0.3f, .fullSize = 1.0f},
	                {.type = TreeInfo::Beech, .offset = {-15.0f, 42.0f}, .scale = 0.3f, .fullSize = 1.0f},
	                {.type = TreeInfo::Birch, .offset = {-12.0f, 38.0f}, .scale = 0.3f, .fullSize = 1.0f},
	                {.type = TreeInfo::Oak, .offset = {12.0f, 38.0f}},
	                {.type = TreeInfo::Beech, .offset = {15.0f, 42.0f}},
	                {.type = TreeInfo::Birch, .offset = {18.0f, 38.0f}}},
	    .miracles = {{.type = MagicType::Water,
	                  .point = {-15.0f, 40.0f},
	                  .handOffset = {-15.0f, 40.0f},
	                  .handHeight = 14.0f,
	                  .delaySeconds = 1.0f,
	                  .holdSeconds = 8.0f},
	                 {.type = MagicType::WaterPowerUpOne,
	                  .point = {15.0f, 40.0f},
	                  .handOffset = {15.0f, 40.0f},
	                  .handHeight = 14.0f,
	                  .delaySeconds = 11.0f,
	                  .holdSeconds = 8.0f}},
	});
}
void AddFieldFires(std::vector<Scenario>& all)
{
	// The groups stand far enough apart that the fire of one group does not reach the next
	constexpr glm::vec2 k_LoneRipe {-90.0f, 40.0f};
	constexpr glm::vec2 k_LoneUnripe {-45.0f, 40.0f};
	constexpr glm::vec2 k_Unsown {0.0f, 40.0f};
	constexpr glm::vec2 k_Hut {60.0f, 40.0f};
	constexpr glm::vec2 k_HutGap {7.0f, 0.0f};
	all.push_back({
	    .id = "nature.field_fire_ends",
	    .name = "The fire of a field goes out when the fire has burnt all its food",
	    .facet = Facet::Nature,
	    .description = "Four groups are set alight as they are made. From the west: a ripe wheat field, a half grown wheat "
	                   "field, an unsown wheat field, and a Norse hut with a ripe wheat field 7 metres to the west and to "
	                   "the east of it. The two fields by the hut catch fire from the hut.",
	    .expected =
	        "The ripe field and the half grown field burn their food, and each fire goes out when the food is gone. The "
	        "half grown field then grows again. The unsown field does not catch fire. At the start a field fire burns no "
	        "food, and it burns more food as it gets hotter, so these fires take about two minutes. The two fields by the "
	        "hut burn their food more quickly. The hut heats each of them again before its fire goes out, so both burn on "
	        "with no food and never go out, as in the game, also after the hut has burnt down. Their flames are not "
	        "drawn, because a field with no food is not drawn. The inspector's fires show them.",
	    .framing = {.shot = Shot::Overview, .include = {k_LoneRipe, k_Hut + k_HutGap}, .distance = 0.45f},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = k_LoneRipe, .ripeCrop = true, .alight = true},
	                {.type = FieldTypeInfo::Wheat, .offset = k_LoneUnripe, .unripeCrop = true, .alight = true},
	                {.type = FieldTypeInfo::Wheat, .offset = k_Unsown, .alight = true},
	                {.type = AbodeInfo::NorseHut, .offset = k_Hut, .yawDegrees = 180.0f, .alight = true},
	                {.type = FieldTypeInfo::Wheat, .offset = k_Hut - k_HutGap, .ripeCrop = true},
	                {.type = FieldTypeInfo::Wheat, .offset = k_Hut + k_HutGap, .ripeCrop = true}},
	});
}
} // namespace

void testbed_scenarios::AddBlastFireScenarios(std::vector<Scenario>& all)
{
	AddBlasts(all);
	AddFire(all);
	AddWater(all);
	AddFieldFires(all);
}
