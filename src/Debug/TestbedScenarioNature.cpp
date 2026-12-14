/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the land's nature: a tree pulled up by the hand leaving its roots behind and showing its
// own until it is planted again or falls dead, and the fireflies coming out of the trees and rocks at nightfall

#include <array>
#include <string_view>
#include <utility>
#include <vector>

#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
using Kind = Command::Kind;

/// The buttons: the left taps a one-shot globe into the hand; the right, the action, pulls up trees and casts the
/// miracle held
constexpr size_t k_Tap = 1;
constexpr size_t k_Action = 3;

/// The tree pulled up stands here, from the middle of the map
constexpr glm::vec2 k_Tree {0.0f, 30.0f};
/// The village the fireflies come to
constexpr glm::vec2 k_Village {0.0f, 60.0f};
/// The storage pit that carries the apple barrel, and the barrel at the pit's edge on the side the pit faces (east)
constexpr glm::vec2 k_Store {0.0f, 40.0f};
constexpr glm::vec2 k_Barrel = k_Store + glm::vec2(15.45f, 0.0f);
/// The evening, once the sky has darkened past dusk, and the morning, once it has brightened past dawn
constexpr float k_Evening = 18.0f;
constexpr float k_Morning = 10.0f;

/// Three huts with trees round them, near and far
std::vector<ObjectSetup> Village()
{
	std::vector<ObjectSetup> things {
	    {.type = AbodeInfo::NorseHut, .offset = k_Village + glm::vec2(-12.0f, 0.0f), .yawDegrees = 160.0f},
	    {.type = AbodeInfo::NorseHut, .offset = k_Village + glm::vec2(10.0f, 6.0f), .yawDegrees = 200.0f},
	    {.type = AbodeInfo::NorseHut, .offset = k_Village + glm::vec2(2.0f, -14.0f), .yawDegrees = 20.0f},
	};
	constexpr std::array k_Kinds {TreeInfo::Oak, TreeInfo::Beech, TreeInfo::Birch, TreeInfo::Pine};
	constexpr std::array<glm::vec2, 12> k_Trees {{{-20.0f, 6.0f},
	                                              {-18.0f, -8.0f},
	                                              {18.0f, 12.0f},
	                                              {16.0f, -2.0f},
	                                              {-4.0f, -22.0f},
	                                              {8.0f, -20.0f},
	                                              {-30.0f, 25.0f},
	                                              {32.0f, 30.0f},
	                                              {0.0f, 35.0f},
	                                              {-40.0f, -30.0f},
	                                              {45.0f, -25.0f},
	                                              {0.0f, 12.0f}}};
	for (size_t i = 0; i < k_Trees.size(); ++i)
	{
		things.push_back({.type = k_Kinds.at(i % k_Kinds.size()), .offset = k_Village + k_Trees.at(i)});
	}
	return things;
}

/// What a caught firefly gives on Land 1, as its script sets it
std::vector<std::pair<std::string_view, float>> Land1Rewards()
{
	return {{"HEAL", 20.0f}, {"FIRE", 1.0f}, {"LIGHTNING_BOLT", 1.0f}, {"NATURE", 1.0f},
	        {"FOOD", 1.0f},  {"WOOD", 1.0f}, {"WATER", 1.0f}};
}
} // namespace

void testbed_scenarios::AddNatureScenarios(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "nature.temple_levels_land",
	    .name = "A new temple levels the land round it",
	    .facet = Facet::Nature,
	    .description = "A temple is made on the flat land 50 m south of the lake. The camera looks north over the temple "
	                   "at the south half of the lake.",
	    .expected = "In 35 m of the temple the land is flat. From 35 m to 70 m the land goes back to its own height in a "
	                "straight line. The south shore of the lake moves north: the bed of the lake rises in a slope out of the "
	                "water towards the temple, to about 65 m from it. The north part of the lake does not change.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {90.0f, 70.0f, 70.0f}, .look = {0.0f, 0.0f, 185.0f}},
	    .temples = {{.offset = {0.0f, 120.0f}}},
	});

	// A script puts two leaning things at a new place. The game makes their turn again from the angle about y only.
	all.push_back({
	    .id = "nature.script_moved_rock_stands_upright",
	    .name = "A script move stands a leaning rock upright",
	    .facet = Facet::Nature,
	    .description = "A long rock and a tall fence each lean 30 degrees about x and 20 degrees about z, turned 45 "
	                   "degrees. After two seconds, SET_POSITION puts each thing 12 to the north.",
	    .expected = "Before the move, both things lean. After the move, both things stand upright at the new place, with "
	                "the same turn about the vertical. Nothing stays at the old place.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-14.0f, -6.0f}, {14.0f, 18.0f}}},
	    .objects = {{.type = MobileStaticInfo::LongrockSandstone,
	                 .offset = {-6.0f, 0.0f},
	                 .yawDegrees = 45.0f,
	                 .leanDegrees = {30.0f, 20.0f}},
	                {.type = MobileStaticInfo::CeltFenceTall,
	                 .offset = {6.0f, 0.0f},
	                 .yawDegrees = 45.0f,
	                 .leanDegrees = {30.0f, 20.0f}}},
	    .commands = {{.kind = Kind::CallNative,
	                  .delaySeconds = 2.0f,
	                  .script = "SET_POSITION",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Object, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Position, .point = {-6.0f, 12.0f}}}},
	                 {.kind = Kind::CallNative,
	                  .script = "SET_POSITION",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Object, .index = 1},
	                                      {.kind = ScriptArgument::Kind::Position, .point = {6.0f, 12.0f}}}}},
	});

	// A villager walks past a leaning rock. The walkers meet the circles that the game gives the rock when it goes into
	// the map's cells: the middle of the box goes through the leaning turn, and the row turns by the angle about y only.
	all.push_back({
	    .id = "nature.leaning_rock_walker",
	    .name = "A villager walks round a leaning rock",
	    .facet = Facet::Nature,
	    .description = "A long rock lies across the way of a villager, 25 m north of the villager. The rock leans 60 "
	                   "degrees about x and 40 degrees about z. After two seconds, the villager walks to a point 25 m "
	                   "north of the rock.",
	    .expected = "The villager walks to the rock and goes round the rock at the circles of the leaning rock. The "
	                "villager does not walk through the rock, and it gets to the point.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, -30.0f}, {20.0f, 30.0f}}},
	    .objects = {{.type = MobileStaticInfo::LongrockSandstone, .offset = {0.0f, 0.0f}, .leanDegrees = {60.0f, 40.0f}},
	                {.type = VillagerInfo::CelticForesterMale,
	                 .offset = {0.0f, -25.0f},
	                 .walkTo = glm::vec2(0.0f, 25.0f),
	                 .walkAfterSeconds = 2.0f,
	                 .walkRepeatSeconds = 300.0f}},
	    .checks = {{.label = "the villager gets to the point north of the leaning rock",
	                .quantity = checks::Quantity::ObjectDistance,
	                .index = 1,
	                .point = {0.0f, 25.0f},
	                .afterTurns = 20,
	                .byTurn = 900,
	                .atMost = 2.0}},
	});

	// Two long rocks with the same turn about y, 40 m apart: one leans, one stands upright. The game finds the map cells
	// of a thing from its model with the angle about y only, thus both rocks are in the same number of cells, before and
	// after a script moves them.
	all.push_back({
	    .id = "nature.leaning_rock_map_cells",
	    .name = "A leaning rock is in the map cells of the same rock upright",
	    .facet = Facet::Nature,
	    .description = "Two long rocks are turned 30 degrees, 40 m apart. The west rock leans 60 degrees about x and 40 "
	                   "degrees about z. The east rock stands upright. After two seconds, SET_POSITION puts each rock 12 "
	                   "to the north.",
	    .expected = "Before the move, the west rock leans and the east rock stands upright. After the move, both rocks "
	                "stand upright at the new place, with the same turn about the vertical. In the inspector, both rocks "
	                "are in the same number of map cells, before and after the move.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-35.0f, -10.0f}, {35.0f, 25.0f}}},
	    .objects = {{.type = MobileStaticInfo::LongrockSandstone,
	                 .offset = {-20.0f, 0.0f},
	                 .yawDegrees = 30.0f,
	                 .leanDegrees = {60.0f, 40.0f}},
	                {.type = MobileStaticInfo::LongrockSandstone, .offset = {20.0f, 0.0f}, .yawDegrees = 30.0f}},
	    .commands = {{.kind = Kind::CallNative,
	                  .delaySeconds = 2.0f,
	                  .script = "SET_POSITION",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Object, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Position, .point = {-20.0f, 12.0f}}}},
	                 {.kind = Kind::CallNative,
	                  .script = "SET_POSITION",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Object, .index = 1},
	                                      {.kind = ScriptArgument::Kind::Position, .point = {20.0f, 12.0f}}}}},
	    .checks = {{.label = "before the move, the leaning rock is in 4 map cells",
	                .quantity = checks::Quantity::ObjectMapCells,
	                .index = 0,
	                .afterTurns = 10,
	                .atLeast = 4.0,
	                .atMost = 4.0},
	               {.label = "before the move, the upright rock is in 4 map cells",
	                .quantity = checks::Quantity::ObjectMapCells,
	                .index = 1,
	                .afterTurns = 10,
	                .atLeast = 4.0,
	                .atMost = 4.0},
	               {.label = "after the move, the rock that leaned is in 4 map cells",
	                .quantity = checks::Quantity::ObjectMapCells,
	                .index = 0,
	                .afterTurns = 60,
	                .atLeast = 4.0,
	                .atMost = 4.0},
	               {.label = "after the move, the upright rock is in 4 map cells",
	                .quantity = checks::Quantity::ObjectMapCells,
	                .index = 1,
	                .afterTurns = 60,
	                .atLeast = 4.0,
	                .atMost = 4.0}},
	});

	// Ripe fields on the south bank of the lake: one on the slope, one turned on the slope, one over the edge at the top
	// of the bank and one over the corner of the bank
	all.push_back({
	    .id = "nature.fields_follow_land",
	    .name = "Fields follow the land under them",
	    .facet = Facet::Nature,
	    .description = "Four ripe wheat fields stand on the south bank of the lake. One is on the slope and one is on "
	                   "the slope, turned 45 degrees. One is over the edge at the top of the bank, half on the flat land. "
	                   "One is over the south-west corner of the bank. The camera looks west along the bank.",
	    .expected = "Each field follows the land under it. Each corner of a field is at the same height over the land, "
	                "and no edge of a field floats over the land or goes into it. The field over the top edge bends "
	                "there: half of it is flat and half of it goes down the slope. The fields sway and do not turn when "
	                "the camera turns.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {45.0f, 18.0f, 120.0f}, .look = {-35.0f, 2.0f, 138.0f}},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = {-15.0f, 140.0f}, .ripeCrop = true},
	                {.type = FieldTypeInfo::Wheat, .offset = {5.0f, 145.0f}, .yawDegrees = 45.0f, .ripeCrop = true},
	                {.type = FieldTypeInfo::Wheat, .offset = {-35.0f, 120.0f}, .ripeCrop = true},
	                {.type = FieldTypeInfo::Wheat, .offset = {-65.0f, 140.0f}, .ripeCrop = true}},
	});

	// A wheat field half way to ripe, out of the view of the camera. After three seconds the camera looks at the field.
	all.push_back({
	    .id = "nature.crop_rises_only_while_drawn",
	    .name = "A crop rises only while the frames draw its field",
	    .facet = Facet::Nature,
	    .description = "A wheat field half way to ripe stands 400 m west of the camera, out of its view. After three "
	                   "seconds the camera looks at the field.",
	    .expected = "When the camera comes to the field, the crop is low in the ground. Then it rises smoothly to half of "
	                "its full height in about one second.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {400.0f, 15.0f, -15.0f}, .look = {400.0f, 0.0f, 0.0f}},
	    .objects = {{.type = FieldTypeInfo::Wheat, .offset = {0.0f, 0.0f}, .unripeCrop = true}},
	    .commands = {{.kind = Kind::CameraLooksAt, .delaySeconds = 3.0f, .point = {0.0f, 0.0f}}},
	});

	all.push_back({
	    .id = "nature.roots_hole",
	    .name = "A tree pulled up leaves its roots",
	    .facet = Facet::Nature,
	    .description =
	        "An oak stands in the middle of the screen. The pointer is put on its trunk, the action (right) button held, "
	        "and the mouse pulled up a third of the screen over a second and kept there until the tree comes "
	        "free into the hand, which carries it away up the screen.",
	    .expected = "The oak leans and stretches towards the hand, then comes out of the ground. Where it stood lies a "
	                "heap of roots as wide as a third of the tree's width and depth together, turned as the tree was, over "
	                "the land's shape, with one white puff of smoke. The heap lies 15 seconds of game time and fades out "
	                "over its last second; nothing else is left, and a tree let go gently on the spot takes root again.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 9.0f, 12.0f}, .look = {k_Tree.x, 3.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree}},
	    .commands = {{.kind = Kind::PointerTo, .delaySeconds = 1.0f, .point = {0.5f, 0.5f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerSweep, .delaySeconds = 0.3f, .point = {0.0f, -0.35f}, .amount = 1.0f}},
	});

	all.push_back({
	    .id = "nature.chroma_tree_edges",
	    .name = "The edges of a near tree's leaves blend over the sky",
	    .facet = Facet::Nature,
	    .description = "An oak stands close to the camera, and a beech and a hut stand behind it. The camera is low and "
	                   "looks up, so that the oak's leaves are against the sky and the beech's leaves are against the hut.",
	    .expected = "At the edges of the leaves, the texels that are almost solid let a little of the sky (or of the land "
	                "behind) show through: they blend by the texture's alpha. The texels under the material's reference "
	                "are cut. The beech behind the oak does not show through the oak's leaves where the oak is in front.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 3.0f, 16.0f}, .look = {k_Tree.x, 9.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree},
	                {.type = TreeInfo::Beech, .offset = k_Tree + glm::vec2(6.0f, 12.0f)},
	                {.type = AbodeInfo::NorseHut, .offset = k_Tree + glm::vec2(-8.0f, 20.0f), .yawDegrees = 180.0f}},
	});

	all.push_back({
	    .id = "nature.model_faces_and_texels",
	    .name = "Standing models show the front faces of one-sided materials and all opaque texels",
	    .facet = Facet::Nature,
	    .description = "A Celtic creche, a Celtic graveyard and a Celtic football pitch stand near the camera, with an "
	                   "oak and a beech beside them. The camera looks down at them from the side.",
	    .expected = "The back faces of a one-sided material do not show: the inner faces of the walls and the back of "
	                "the leaf cards. A two-sided material shows both faces. The opaque textured parts show every texel "
	                "of their texture, also the texels with no alpha, which are dark: they make no holes.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {-6.0f, 14.0f, 6.0f}, .look = {k_Tree.x, 2.0f, k_Tree.y}},
	    .objects = {{.type = AbodeInfo::CelticCreche, .offset = k_Tree + glm::vec2(-14.0f, 4.0f)},
	                {.type = AbodeInfo::CelticGraveyard, .offset = k_Tree + glm::vec2(12.0f, 6.0f)},
	                {.type = AbodeInfo::CelticFootballPitch, .offset = k_Tree + glm::vec2(0.0f, 30.0f)},
	                {.type = TreeInfo::Oak, .offset = k_Tree + glm::vec2(-2.0f, -6.0f)},
	                {.type = TreeInfo::Beech, .offset = k_Tree + glm::vec2(4.0f, -4.0f)}},
	});

	all.push_back({
	    .id = "nature.tree_roots",
	    .name = "A tree pulled up shows its roots until it is planted again",
	    .facet = Facet::Nature,
	    .description = "An oak stands in the middle of the screen, close by. The pointer is put on its trunk, the action "
	                   "(right) button held and the mouse pulled up a little until the tree comes free into the hand, "
	                   "which holds it in view; then the hand puts it down gently to the lower left.",
	    .expected = "The oak shows no roots while it stands. From the moment the hand takes hold and pulls, a clump of "
	                "roots shows at its base, leaning and stretching with it; they stay under it while it is held. Put "
	                "down, it takes root again and its roots are hidden in the ground once more. The heap of roots "
	                "lies in the hole it came out of.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 4.0f}, .look = {k_Tree.x, 2.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree}},
	    .commands = {{.kind = Kind::PointerTo, .delaySeconds = 1.0f, .point = {0.5f, 0.55f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerSweep, .delaySeconds = 0.3f, .point = {0.0f, 0.2f}, .amount = 1.0f},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 2.0f, .value = k_Action},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.3f, 0.8f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 2.0f, .value = k_Action},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 0.15f, .value = k_Action}},
	});

	all.push_back({
	    .id = "light.snow_on_replanted_tree",
	    .name = "A tree that the hand pulls up carries less snow",
	    .facet = Facet::Light,
	    .description = "Deep snow lies over the whole island. Two oaks stand close by. After the snow settles on them, "
	                   "the hand pulls up the oak in the middle, holds it, and puts it down to the lower left.",
	    .expected = "The snow shows on the two oaks in about four seconds. The oak that the hand held takes root again. "
	                "Then it shows less snow than the other oak, in about two seconds, and keeps less snow from then on.",
	    .environment = {.dispenserGrid = false, .snowDepth = 200.0f},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 4.0f}, .look = {k_Tree.x, 2.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree},
	                {.type = TreeInfo::Oak, .offset = k_Tree + glm::vec2(8.0f, 4.0f)}},
	    .commands = {{.kind = Kind::PointerTo, .delaySeconds = 6.0f, .point = {0.5f, 0.55f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerSweep, .delaySeconds = 0.3f, .point = {0.0f, 0.2f}, .amount = 1.0f},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 2.0f, .value = k_Action},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.3f, 0.8f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 2.0f, .value = k_Action},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 0.15f, .value = k_Action}},
	});

	all.push_back({
	    .id = "nature.tree_roots_thrown",
	    .name = "A thrown tree shows its roots as it flies",
	    .facet = Facet::Nature,
	    .description = "An oak is lifted from the left of the screen and thrown across it, up and to the right, every ten "
	                   "seconds.",
	    .expected = "As it flies, a clump of roots shows at its base, turning with it; it comes down hard and falls dead, "
	                "and its roots drop out of it to the land, lie there and fade away. The dead tree shows no roots of "
	                "its own.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 8.0f, 2.0f}, .look = {k_Tree.x, 4.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree + glm::vec2(-15.0f, 0.0f)}},
	    .throws = {{.object = 0,
	                .from = k_Tree + glm::vec2(-15.0f, 0.0f),
	                .height = 4.0f,
	                .velocity = {8.0f, 6.0f, 0.0f},
	                .delaySeconds = 2.0f}},
	});

	all.push_back({
	    .id = "nature.fireflies_nightfall",
	    .name = "Fireflies come out at nightfall",
	    .facet = Facet::Nature,
	    .description = "Three huts with a dozen trees round them, the clock held in the evening once the sky has darkened "
	                   "past dusk.",
	    .expected = "At the first turn the land is topped up: 50 coin tosses, each tails hiding a firefly in a random tree "
	                "and heads looking for a rock, of which there are none, so about 25 are made. Then one a turn comes out of "
	                "the tree it hides in, also when others hide in the same tree: every firefly comes out. Each flies, "
	                "easing in and out, to roughly "
	                "the nearest hut and hovers 2 m above its roof, drifting on a slow loop 8 m across and a quick one "
	                "1 m across, its drift growing over the first fifth of its flight. Each is a small white glow 0.6 m "
	                "across, at three quarters brightness within 100 m and fading out by 300 m.",
	    .environment = {.hour = k_Evening, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 14.0f, 25.0f}, .look = {k_Village.x, 4.0f, k_Village.y}},
	    .objects = Village(),
	    .fireflyRewards = Land1Rewards(),
	});

	all.push_back({
	    .id = "nature.fireflies_dawn",
	    .name = "Fireflies go home at dawn",
	    .facet = Facet::Nature,
	    .description = "The village of the nightfall scenario: the fireflies come out in the evening, and after 20 "
	                   "seconds the clock jumps to the morning, once the sky has brightened past dawn.",
	    .expected = "In the morning one firefly a turn leaves its hut for the tree or rock roughly nearest it, not "
	                "necessarily the one it came from, its drift dying away over the last fifth of its flight; once there "
	                "it rests, hidden and not drawn. By day none is seen.",
	    .environment = {.hour = k_Evening, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Village - glm::vec2(45.0f), k_Village + glm::vec2(45.0f)}},
	    .objects = Village(),
	    .commands = {{.kind = Kind::SetHour, .delaySeconds = 20.0f, .hour = k_Morning}},
	    .fireflyRewards = Land1Rewards(),
	});

	all.push_back({
	    .id = "nature.fireflies_catch",
	    .name = "A firefly caught in its tree",
	    .facet = Facet::Nature,
	    .description = "A hut with one oak beside it, and the heal miracle as the only reward. Evening for 8 seconds, so "
	                   "the fireflies come out to the hut, then morning, so they hide again in the oak; at 16 seconds the "
	                   "hand pulls the oak out of the ground.",
	    .expected = "The evening makes about half of 50 fireflies in the only tree (the coin's other side looks for a "
	                "rock, and there is none); all but one are gone, a turn each, sharing their spot; that one hovers over the "
	                "hut and in the morning goes back into the oak. Pulled up, the oak "
	                "leaves its heap of roots and, where it stood, a one-shot heal globe: the firefly is caught.",
	    .environment = {.hour = k_Evening, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 9.0f, 12.0f}, .look = {k_Tree.x, 3.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree},
	                {.type = AbodeInfo::NorseHut, .offset = k_Tree + glm::vec2(14.0f, 6.0f), .yawDegrees = 200.0f}},
	    .commands = {{.kind = Kind::SetHour, .delaySeconds = 8.0f, .hour = k_Morning},
	                 {.kind = Kind::PointerTo, .delaySeconds = 8.0f, .point = {0.5f, 0.5f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerSweep, .delaySeconds = 0.3f, .point = {0.0f, -0.35f}, .amount = 1.0f}},
	    .fireflyRewards = {{"HEAL", 1.0f}},
	});

	all.push_back({
	    .id = "nature.firefly_seed_by_day",
	    .name = "A firefly's one-shot miracle, by day",
	    .facet = Facet::Nature,
	    .description = "Noon: a firefly hides in an oak by a hut, as a land's script places one, and heal is the only "
	                   "reward. The hand pulls the oak out of the ground and puts it down to the left, taps the globe "
	                   "left where the oak stood, then casts the miracle on a hurt villager in front.",
	    .expected = "Pulled up, the oak leaves its heap of roots and, at the very spot it stood, a one-shot heal globe on "
	                "the ground: the firefly is caught, with no sound or effect of its own. Tapped, the globe pops into the "
	                "hand as a fully charged heal, which is then cast on the villager, healing him. One firefly gives one "
	                "globe; none comes out at night, as none is left.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 9.0f, 12.0f}, .look = {k_Tree.x, 3.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree, .firefly = true},
	                {.type = AbodeInfo::NorseHut, .offset = k_Tree + glm::vec2(14.0f, 6.0f), .yawDegrees = 200.0f},
	                {.type = VillagerInfo::NorseFarmerMale, .offset = k_Tree + glm::vec2(4.0f, -7.0f), .life = 0.3f}},
	    .commands = {{.kind = Kind::PointerTo, .delaySeconds = 1.0f, .point = {0.5f, 0.5f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 0.5f, .value = k_Action},
	                 {.kind = Kind::PointerSweep, .delaySeconds = 0.3f, .point = {0.0f, -0.35f}, .amount = 1.0f},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 1.3f, .value = k_Action},
	                 {.kind = Kind::PointerTo, .delaySeconds = 1.5f, .point = {0.15f, 0.8f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 1.0f, .value = k_Action},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 0.15f, .value = k_Action},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.5f, 0.54f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 1.0f, .value = k_Tap},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 0.15f, .value = k_Tap},
	                 {.kind = Kind::PointerTo, .delaySeconds = 2.0f, .point = {0.75f, 0.85f}},
	                 {.kind = Kind::PointerPress, .delaySeconds = 1.5f, .value = k_Action},
	                 {.kind = Kind::PointerRelease, .delaySeconds = 1.0f, .value = k_Action}},
	    .fireflyRewards = {{"HEAL", 1.0f}},
	});
	all.push_back({
	    .id = "nature.firefly_burns",
	    .name = "A firefly burns in its burning tree",
	    .facet = Facet::Nature,
	    .description = "Noon, with the clock held: a firefly hides in an oak, as a land's script places one, and the oak "
	                   "is set alight as it is made.",
	    .expected = "The oak burns. Its fire heats the firefly that hides in it as hot as the oak. After about two "
	                "minutes the firefly catches at its low combustion temperature of 140 and burns. The firefly shows no "
	                "flames of its own. In about a minute its fire takes its one unit of life, and the firefly is gone. The "
	                "log shows the firefly catch and burn down, and the inspector "
	                "finds no firefly after that.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 9.0f, 12.0f}, .look = {k_Tree.x, 3.0f, k_Tree.y}},
	    .objects = {{.type = TreeInfo::Oak, .offset = k_Tree, .firefly = true, .alight = true},
	                {.type = AbodeInfo::NorseHut, .offset = k_Tree + glm::vec2(30.0f, 6.0f), .yawDegrees = 200.0f}},
	});
	all.push_back({
	    .id = "nature.apple_barrel_worm",
	    .name = "The worm on the apple barrel",
	    .facet = Facet::Nature,
	    .description = "The player's town of two villagers and its Norse storage pit, the camera near the apple barrel at "
	                   "the pit's eastern edge, looking at the apple on the barrel.",
	    .expected = "A small worm comes out of the apple on the barrel and wriggles without a stop. The worm is very "
	                "small, 3 cm high. At the highest model detail, it fades out from 3.1 m into the view and it is gone "
	                "from 6.2 m. A thing of its size with no importance is gone from 3.1 m. The barrel and the apple stay "
	                "in view to a much larger distance.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {k_Barrel.x, 1.5f, k_Barrel.y - 1.2f}, .look = {k_Barrel.x, 1.0f, k_Barrel.y}},
	    .objects = {{.type = AbodeInfo::NorseStoragePit, .offset = k_Store},
	                {.type = VillagerInfo::NorseFarmerMale, .offset = k_Store + glm::vec2(-12.0f, -6.0f), .joinTown = true},
	                {.type = VillagerInfo::NorseHousewifeFemale,
	                 .offset = k_Store + glm::vec2(-10.0f, 8.0f),
	                 .joinTown = true}},
	    // The town belongs to the player at the start, so its pit carries the barrel
	    .townBeliefInPlayer = 1000.0f,
	});
	all.push_back({
	    .id = "nature.dead_tree_fade",
	    .name = "A dead tree stays in view further than a live tree",
	    .facet = Facet::Nature,
	    .description = "A live conifer on the left and a dead conifer of the same model on the right, 20 m apart. The "
	                   "camera is about 400 m from them.",
	    .expected = "At the highest model detail, the live tree fades out from about 320 m into the view and it is gone "
	                "from about 640 m: a live tree changes its detail a tenth nearer than a thing with no importance. At "
	                "400 m it is partly see-through. The dead tree fades out from 433 m and it is gone from 867 m. At "
	                "400 m it is solid. Move the camera away: the live tree goes first.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 150.0f, -380.0f}, .look = {0.0f, 8.0f, 0.0f}},
	    .objects = {{.type = TreeInfo::ConiferA, .offset = {-10.0f, 0.0f}},
	                {.type = TreeInfo::ConiferA, .offset = {10.0f, 0.0f}, .dead = true}},
	});

	// The first land's forest north of the middle, where the trees stand past cell 256 along z. The places are the
	// script's, from the middle of the first land's extent.
	constexpr glm::vec2 k_LandOneMiddle {2240.0f, 2640.0f};
	constexpr glm::vec2 k_NorthForest = glm::vec2(2200.0f, 3150.0f) - k_LandOneMiddle;
	all.push_back({
	    .id = "nature.tree_light_on_the_map",
	    .name = "Trees take the land's light at their place on the map",
	    .facet = Facet::Nature,
	    .description = "The first land at noon with the clock stopped. The camera is 350 m south of the forest north of "
	                   "the middle of the land and 150 m above it. The trees of the forest stand past cell 256 along z.",
	    .expected = "Each tree takes the land's light of its cell. A channel is one step darker where the next cell to "
	                "the north is darker. The trees take the haze of their place at the height of the sea, so trees on "
	                "high ground show a little more haze. The trees' brightness comes after the haze. Move the camera "
	                "slowly: the trees do not flicker.",
	    .environment =
	        {.land = Land::Story, .storyLand = "Land1.txt", .hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_NorthForest.x, 150.0f, k_NorthForest.y - 350.0f},
	                .look = {k_NorthForest.x, 10.0f, k_NorthForest.y}},
	});

	all.push_back({
	    .id = "nature.young_trees_keep_their_footprints",
	    .name = "Young trees that grow keep the footprints and shadows of the size that they had",
	    .facet = Facet::Nature,
	    .description = "Three young oaks of one forest stand close by, at a fifth of their full size. A rock stands "
	                   "beside them. The game runs at eight times its speed. After 30 seconds the rock goes from the "
	                   "world.",
	    .expected = "The young oaks grow, but the land under them keeps their small footprints and their small baked "
	                "shadows. The rock comes out of the cells of the land, and the game paints again the blocks under "
	                "it. Then the land shows the footprints and the shadows of the young oaks in these blocks at their "
	                "new size.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 12.0f}, .look = {k_Tree.x, 0.0f, k_Tree.y}},
	    .objects =
	        {{.type = TreeInfo::Oak, .offset = k_Tree + glm::vec2(-5.0f, 0.0f), .scale = 0.2f, .forest = 1, .fullSize = 1.0f},
	         {.type = TreeInfo::Oak, .offset = k_Tree + glm::vec2(0.0f, 4.0f), .scale = 0.2f, .forest = 1, .fullSize = 1.0f},
	         {.type = TreeInfo::Oak, .offset = k_Tree + glm::vec2(5.0f, 0.0f), .scale = 0.2f, .forest = 1, .fullSize = 1.0f},
	         {.type = MobileStaticInfo::Rock, .offset = k_Tree + glm::vec2(0.0f, 14.0f)}},
	    .commands = {{.kind = Kind::SetGameSpeed, .delaySeconds = 0.5f, .amount = 8.0f},
	                 {.kind = Kind::RemoveObject, .delaySeconds = 30.0f, .object = 3}},
	});

	// Away from the edges of a land block, so that one block takes all of the shadows
	constexpr glm::vec2 k_Moved {40.0f, 50.0f};
	all.push_back({
	    .id = "nature.moved_things_keep_their_baked_shadows",
	    .name = "Things that move or go keep their baked shadows until the game paints the land again",
	    .facet = Facet::Nature,
	    .description =
	        "A cart, a rock and an oak stand in a row, 8 m apart, at noon with the clock stopped. After 2 seconds the hand "
	        "throws the cart about 10 m to the north. After 6 seconds it throws the rock about 10 m to the north. After 10 "
	        "seconds the oak goes from the world.",
	    .expected = "The cart lands, but its baked shadow stays where it stood, and the land under it shows no shadow. "
	                "The rock comes out of the cells of the land and goes into them again, and the game paints the blocks "
	                "under it again. Then the shadow of the rock follows it, and the shadow of the cart moves to where the "
	                "cart lies. The oak goes, but its baked shadow and its footprint stay on the land.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_Moved.x, 22.0f, k_Moved.y - 14.0f},
	                .look = {k_Moved.x, 0.0f, k_Moved.y + 6.0f}},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = k_Moved + glm::vec2(-8.0f, 0.0f)},
	                {.type = MobileStaticInfo::Rock, .offset = k_Moved},
	                {.type = TreeInfo::Oak, .offset = k_Moved + glm::vec2(8.0f, 0.0f)}},
	    .commands = {{.kind = Kind::RemoveObject, .delaySeconds = 10.0f, .object = 2}},
	    .throws = {{.object = 0,
	                .from = k_Moved + glm::vec2(-8.0f, 0.0f),
	                .height = 3.0f,
	                .velocity = {0.0f, 3.0f, 9.0f},
	                .delaySeconds = 2.0f},
	               {.object = 1, .from = k_Moved, .height = 3.0f, .velocity = {0.0f, 3.0f, 9.0f}, .delaySeconds = 6.0f}},
	});

	all.push_back({
	    .id = "nature.built_field_paints_the_land_again",
	    .name = "A field whose building ends paints the land under it again",
	    .facet = Facet::Nature,
	    .description = "A cart stands beside a field that is half built, at noon with the clock stopped. After 2 seconds "
	                   "the hand throws the cart about 10 m to the north. After 6 seconds the building of the field ends.",
	    .expected = "The cart lands, but its baked shadow stays where it stood. A change of the look of the field paints "
	                "nothing, but the end of its building paints the blocks under it again. Then the shadow of the cart "
	                "moves to where the cart lies.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_Moved.x, 30.0f, k_Moved.y - 22.0f},
	                .look = {k_Moved.x, 0.0f, k_Moved.y + 6.0f}},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = k_Moved + glm::vec2(-8.0f, 0.0f)},
	                {.type = AbodeInfo::NorseField, .offset = k_Moved + glm::vec2(10.0f, 0.0f), .built = 0.5f}},
	    .commands = {{.kind = Kind::FinishBuilding, .delaySeconds = 6.0f, .object = 1}},
	    .throws = {{.object = 0,
	                .from = k_Moved + glm::vec2(-8.0f, 0.0f),
	                .height = 3.0f,
	                .velocity = {0.0f, 3.0f, 9.0f},
	                .delaySeconds = 2.0f}},
	});
}
