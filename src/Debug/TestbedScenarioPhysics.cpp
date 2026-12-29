/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's physics scenarios: things lying still, one thing thrown, a crowd of things thrown and dropped together,
// buildings broken by thrown rocks, rocks split by hard landings, a creature struck, things dropped into the sea and a
// pause while things fly. Each throw is the player's hand's, so the same rules run as in a game; run with --frame-stats to
// see what a frame costs while they fly and once they have come to rest.

#include <cmath>

#include <array>
#include <numbers>
#include <optional>
#include <utility>
#include <vector>

#include "3D/FlatLand.h"
#include "Common/IntegerSteps.h"
#include "Common/PortableMath.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
/// Where the physics happens: south of the middle, in front of the camera and clear of the lake
constexpr glm::vec2 k_Field {0.0f, -40.0f};
/// How much closer than its overview a scenario is framed for the sounds of its field to be heard
constexpr float k_WithinEarshot = 0.75f;
/// A throw towards the field's middle from this far away lands near it
constexpr float k_ThrowFrom = 30.0f;
/// The hand's speed for a throw across the field, up and along
constexpr float k_ThrowUp = 9.0f;
constexpr float k_ThrowAlong = 16.0f;

/// The things thrown in the crowd, in turn: the kinds whose bodies the physics builds differently
const std::array<ObjectSetup, 10> k_Kinds {
    ObjectSetup {.type = MobileStaticInfo::RockChalk},
    ObjectSetup {.type = MobileStaticInfo::Boulder1Lime},
    ObjectSetup {.type = MobileObjectInfo::EgyptPotA},
    ObjectSetup {.type = PotInfo::HandFood, .amount = 200},
    ObjectSetup {.type = PotInfo::WoodPile_1, .amount = 200},
    ObjectSetup {.type = MobileObjectInfo::EgyptBarrel},
    ObjectSetup {.type = VillagerInfo::CelticFarmerMale},
    ObjectSetup {.type = TreeInfo::Birch, .scale = 0.6f},
    ObjectSetup {.type = MobileObjectInfo::Ball},
    ObjectSetup {.type = MobileStaticInfo::SharprockSandstone},
};

/// A throw from a point on a ring round the field's middle, towards it
ThrowSetup Inward(size_t object, float angle, float delay, std::optional<float> repeat)
{
	const glm::vec2 out {portable_math::Cos(angle), portable_math::Sin(angle)};
	return {
	    .object = object,
	    .from = k_Field + (out * k_ThrowFrom),
	    .height = 4.0f,
	    .velocity = {-out.x * k_ThrowAlong, k_ThrowUp, -out.y * k_ThrowAlong},
	    .delaySeconds = delay,
	    .repeatSeconds = repeat,
	};
}

void AddIdleField(std::vector<Scenario>& all)
{
	std::vector<ObjectSetup> objects;
	for (size_t i = 0; i < 40; ++i)
	{
		auto object = k_Kinds.at(i % k_Kinds.size());
		object.offset = k_Field + glm::vec2 {(static_cast<float>(i % 8) - 3.5f) * 9.0f,
		                                     (static_cast<float>(WholeQuotient(i, 8)) - 2.0f) * 9.0f};
		objects.push_back(object);
	}
	all.push_back({
	    .id = "physics.idle",
	    .name = "Things lying still",
	    .facet = Facet::Physics,
	    .description = "Forty rocks, boulders, pots, piles, barrels, villagers, trees and balls lie on the land in a grid, "
	                   "and nothing throws them.",
	    .expected = "Nothing is in the physics: a frame costs what the land, the things and the villagers cost, and the "
	                "physics adds nothing to it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .objects = objects,
	});
}

void AddOneThrow(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "physics.throw_one",
	    .name = "One rock thrown",
	    .facet = Facet::Physics,
	    .description = "A rock is thrown across the field every eight seconds, from the west towards the middle.",
	    .expected = "It flies in an arc, lands with a thump and dust, rolls and comes to rest, after which it costs nothing "
	                "until it is thrown again.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .objects = {{.type = MobileStaticInfo::RockChalk, .offset = k_Field}},
	    .throws = {Inward(0, std::numbers::pi_v<float>, 1.0f, 8.0f)},
	});
}

void AddThrownAngles(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "physics.thrown_rock_angles",
	    .name = "A thrown rock takes the angles of its body",
	    .facet = Facet::Physics,
	    .description = "A rock is thrown across the field every eight seconds, from the west towards the middle. North of "
	                   "the middle a boulder leans 120 degrees about x and turns 250 degrees about the vertical. Thus the "
	                   "boulder is upside "
	                   "down, and most of it is under the land.",
	    .expected = "The rock flies, lands, rolls and comes to rest as before. Each turn the rock takes the angles of its "
	                "body and gets its turn again from them. The boulder keeps the angles that it got: the inspector "
	                "shows 120 and 250 degrees in its turn angles, not other angles of the same turn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .objects = {{.type = MobileStaticInfo::RockChalk, .offset = k_Field},
	                {.type = MobileStaticInfo::Boulder1Chalk,
	                 .offset = k_Field + glm::vec2 {0.0f, 15.0f},
	                 .yawDegrees = 250.0f,
	                 .leanDegrees = {120.0f, 0.0f}}},
	    .throws = {Inward(0, std::numbers::pi_v<float>, 1.0f, 8.0f)},
	});
}

void AddVillagersSeeAThrow(std::vector<Scenario>& all)
{
	// The rock leaves the hand at about 18 m/s, so a villager nearer than about 37 m runs
	const glm::vec2 release = k_Field + glm::vec2 {-k_ThrowFrom, 0.0f};
	all.push_back({
	    .id = "physics.villagers_see_a_throw",
	    .name = "Villagers near a throw run",
	    .facet = Facet::Physics,
	    .description = "A rock is thrown across the field every eight seconds, from the west towards the middle. Three "
	                   "villagers stand 12 m to 20 m north of the place where the hand lets go of the rock.",
	    .expected = "At the throw, each villager runs from the rock, because the rock is nearer than the distance that it "
	                "flies in two seconds. The villagers do not stand and point at the rock.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {release - glm::vec2 {25.0f}, k_Field + glm::vec2 {25.0f}}},
	    .objects = {{.type = MobileStaticInfo::RockChalk, .offset = k_Field},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = release + glm::vec2 {0.0f, 12.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = release + glm::vec2 {0.0f, 20.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = release + glm::vec2 {8.0f, 15.0f}}},
	    .throws = {Inward(0, std::numbers::pi_v<float>, 1.0f, 8.0f)},
	});
}

void AddCrowdThrow(std::vector<Scenario>& all)
{
	constexpr size_t k_Count = 60;
	std::vector<ObjectSetup> objects;
	std::vector<ThrowSetup> throws;
	for (size_t i = 0; i < k_Count; ++i)
	{
		const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / static_cast<float>(k_Count);
		auto object = k_Kinds.at(i % k_Kinds.size());
		object.offset = k_Field + glm::vec2 {portable_math::Cos(angle), portable_math::Sin(angle)} * k_ThrowFrom;
		objects.push_back(object);
		throws.push_back(Inward(i, angle, 1.0f, 12.0f));
	}
	all.push_back({
	    .id = "physics.throw_many",
	    .name = "Sixty things thrown together",
	    .facet = Facet::Physics,
	    .description = "Sixty rocks, boulders, pots, piles, barrels, villagers, trees and balls on a ring are all thrown "
	                   "at once towards its middle, and again every twelve seconds.",
	    .expected = "They fly in, strike one another and pile up in the middle, then come to rest one by one; once they "
	                "have, the physics costs nothing until the next throw.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .objects = objects,
	    .throws = throws,
	});
}

void AddBuildingBreak(std::vector<Scenario>& all)
{
	std::vector<ObjectSetup> objects;
	std::vector<ThrowSetup> throws;
	constexpr std::array<float, 3> k_Huts {-20.0f, 0.0f, 20.0f};
	objects.reserve(k_Huts.size());
	for (const float x : k_Huts)
	{
		objects.push_back({.type = AbodeInfo::CelticHut, .offset = k_Field + glm::vec2 {x, 10.0f}});
	}
	for (size_t i = 0; i < k_Huts.size() * 2; ++i)
	{
		const float x = k_Huts.at(i % k_Huts.size()) + (i < k_Huts.size() ? -2.0f : 2.0f);
		objects.push_back({.type = MobileStaticInfo::Boulder2Chalk, .offset = k_Field + glm::vec2 {x, -20.0f}});
		throws.push_back({
		    .object = objects.size() - 1,
		    .from = k_Field + glm::vec2 {x, -20.0f},
		    .height = 4.0f,
		    .velocity = {0.0f, 4.0f, 20.0f},
		    .delaySeconds = 1.0f + static_cast<float>(i) * 0.5f,
		    .repeatSeconds = 6.0f,
		});
	}
	all.push_back({
	    .id = "physics.building_breaks",
	    .name = "Huts broken by thrown boulders",
	    .facet = Facet::Physics,
	    .description = "Three huts in a row, and two boulders thrown at each from the south, again and again.",
	    .expected = "A boulder knocks holes in a hut with a knock or a crash, pieces of it fly off and come to rest, and they "
	                "fade away in time.",
	    .environment = {.dispenserGrid = false},
	    // Closer than the overview of the field: the knocks and crashes don't start further than 150 m from the camera
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}},
	                .distance = k_WithinEarshot},
	    .objects = objects,
	    .throws = throws,
	});

	// The same huts in deep snow, struck once the snow has settled on them
	auto snowThrows = throws;
	for (auto& thrown : snowThrows)
	{
		thrown.delaySeconds += 6.0f;
		thrown.repeatSeconds.reset();
	}
	all.push_back({
	    .id = "light.snow_on_broken_huts",
	    .name = "Snow on huts broken by thrown boulders",
	    .facet = Facet::Light,
	    .description = "Deep snow lies over the whole island. Three huts stand in a row. After the snow settles on them, "
	                   "two boulders hit each hut from the south, one time.",
	    .expected = "The snow shows on the huts in about four seconds. When a boulder breaks a hut, the broken hut keeps "
	                "its snow. Each piece that flies off shows the snow that the hut had, and keeps it where it lands.",
	    .environment = {.dispenserGrid = false, .snowDepth = 200.0f},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}},
	                .distance = k_WithinEarshot},
	    .objects = objects,
	    .throws = snowThrows,
	});

	// One hut in snow, seen from close by after two boulders break it: its faces, back faces and broken edges
	const glm::vec2 hut = objects.at(1).offset;
	all.push_back({
	    .id = "light.snow_on_broken_faces",
	    .name = "Snow on the faces of a broken hut, from close by",
	    .facet = Facet::Light,
	    .description = "Snow lies over the whole island. Three huts stand in a row. After the snow settles on them, two "
	                   "boulders hit each hut from the south, one time. The camera looks at the middle hut from the "
	                   "south east, from close by.",
	    .expected = "The broken hut shows white snow on the faces that point up, in the light and colour of the faces. "
	                "The snow lies in patches that do not move with the camera. The back faces and the broken edges "
	                "show snow only where the snow is deep. The pieces that fly off keep their snow.",
	    .environment = {.dispenserGrid = false, .snowDepth = 120.0f},
	    .framing = {.shot = Shot::Placed,
	                .eye = glm::vec3(hut.x + 14.0f, 9.0f, hut.y - 14.0f),
	                .look = glm::vec3(hut.x, 3.0f, hut.y)},
	    .objects = objects,
	    .throws = snowThrows,
	});
}

// Buildings that follow the land, half built on the steep bank of the lake, seen from the side
void AddUnbuiltOnBank(std::vector<Scenario>& all)
{
	constexpr glm::vec2 k_Lake = flat_land::k_LakeCentre - flat_land::k_MapMiddle;
	constexpr float k_Bank = k_Lake.y - flat_land::k_LakeHalfExtent.y - 26.0f;
	all.push_back({
	    .id = "physics.unbuilt_on_bank",
	    .name = "Buildings that follow the land, half built on a slope",
	    .facet = Facet::Physics,
	    .description = "A Celtic hut, a Celtic storage pit and a Celtic graveyard stand half built on the steep bank of "
	                   "the lake. The camera looks at them from the side.",
	    .expected = "Each building shows only its lower half. The flat top of each wall stays at the same height above "
	                "the land under it, so the top goes down the slope with the land. No wall shows a gap or a spike "
	                "at its top.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {k_Lake.x + 20.0f, 30.0f, k_Bank - 60.0f}, .look = {k_Lake.x, 2.0f, k_Bank}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {k_Lake.x - 40.0f, k_Bank}, .built = 0.5f},
	                {.type = AbodeInfo::CelticStoragePit, .offset = {k_Lake.x, k_Bank}, .built = 0.5f},
	                {.type = AbodeInfo::CelticGraveyard, .offset = {k_Lake.x + 40.0f, k_Bank}, .built = 0.5f}},
	});
}

void AddRockSplit(std::vector<Scenario>& all)
{
	std::vector<ObjectSetup> objects;
	std::vector<ThrowSetup> throws;
	for (size_t i = 0; i < 6; ++i)
	{
		const glm::vec2 offset = k_Field + glm::vec2 {(static_cast<float>(i) - 2.5f) * 12.0f, 0.0f};
		objects.push_back({.type = MobileStaticInfo::RockVolcanic, .offset = offset, .scale = 2.0f});
		throws.push_back({
		    .object = i,
		    .from = offset,
		    .height = 30.0f,
		    .velocity = {0.0f, -60.0f, 0.0f},
		    .delaySeconds = 1.0f + static_cast<float>(i) * 0.3f,
		    .repeatSeconds = 5.0f,
		});
	}
	all.push_back({
	    .id = "physics.rock_split",
	    .name = "Rocks hurled at the ground",
	    .facet = Facet::Physics,
	    .description = "Six big rocks hurled down at the ground from high up, again and again.",
	    .expected = "Each hard landing wears a rock down, and a worn rock splits into halves that fly apart and come to "
	                "rest.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .objects = objects,
	    .throws = throws,
	});
}

void AddCreatureHit(std::vector<Scenario>& all)
{
	std::vector<ObjectSetup> objects;
	std::vector<ThrowSetup> throws;
	for (size_t i = 0; i < 8; ++i)
	{
		const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / 8.0f;
		objects.push_back({.type = MobileStaticInfo::RockChalk,
		                   .offset = k_Field + glm::vec2 {portable_math::Cos(angle), portable_math::Sin(angle)} * k_ThrowFrom});
		throws.push_back(Inward(i, angle, 2.0f + static_cast<float>(i), 10.0f));
	}
	all.push_back({
	    .id = "physics.creature_hit",
	    .name = "A creature struck by thrown rocks",
	    .facet = Facet::Physics,
	    .description = "A cow stands in the middle of a ring of rocks, which are thrown at it one after another.",
	    .expected = "A rock that strikes it hurts it and it sways from the blow; the rocks bounce off and come to rest.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .creatures = {{.species = CreatureType::Cow, .offset = k_Field}},
	    .objects = objects,
	    .throws = throws,
	});

	// The rocks are slow, so the creature is in the physics for some turns before a rock gets to it
	std::vector<ObjectSetup> high;
	std::vector<ThrowSetup> highThrows;
	for (size_t i = 0; i < 4; ++i)
	{
		const glm::vec2 from = k_Field + glm::vec2 {-k_ThrowFrom, 0.0f};
		high.push_back(
		    {.type = MobileStaticInfo::RockChalk, .offset = from - glm::vec2 {10.0f, 12.0f * static_cast<float>(i)}});
		highThrows.push_back({.object = i,
		                      .from = from,
		                      .height = 13.0f,
		                      .velocity = {k_ThrowAlong, k_ThrowUp, 0.0f},
		                      .delaySeconds = 2.0f + static_cast<float>(i) * 1.5f});
	}
	all.push_back({
	    .id = "physics.creature_hit_high",
	    .name = "A creature struck high on its body",
	    .facet = Facet::Physics,
	    .description = "Four rocks are thrown one after another at the upper body of a cow, about 13 metres over the land. The "
	                   "cow does not think, so it does not step aside.",
	    .expected = "Each rock strikes the cow and falls down before it. No rock comes out behind the cow.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .creatures = {{.species = CreatureType::Cow, .offset = k_Field, .pauseMind = true}},
	    .objects = high,
	    .throws = highThrows,
	});
}

void AddCreatureCatch(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "physics.creature_catches",
	    .name = "A creature catching thrown villagers",
	    .facet = Facet::Physics,
	    .description = "Villagers are thrown at a tiger, one straight at it and one passing nine metres to "
	                   "its side, every ten seconds.",
	    .expected = "As each villager flies the tiger stops what it is doing and turns to it, waits breathing, steps across "
	                "to where the wide one will pass (moving as it steps), and catches each in its hand as it arrives, "
	                "or gives up when one has gone past it or landed short.",
	    .environment = {.dispenserGrid = false},
	    // From its side, its face and hands in view with the villagers as they come
	    .framing = {.shot = Shot::Placed,
	                .eye = glm::vec3(k_Field.x + 45.0f, 18.0f, k_Field.y + 4.0f),
	                .look = glm::vec3(k_Field.x, 10.0f, k_Field.y + 12.0f)},
	    .creatures = {{.species = CreatureType::Tiger, .offset = k_Field, .facingDegrees = 180.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + glm::vec2 {-10.0f, 34.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + glm::vec2 {10.0f, 34.0f}}},
	    .throws = {{.object = 0,
	                .from = k_Field + glm::vec2 {0.0f, 20.0f},
	                .height = 14.0f,
	                .velocity = {0.0f, 4.0f, -22.0f},
	                .delaySeconds = 3.0f,
	                .repeatSeconds = 10.0f},
	               {.object = 1,
	                .from = k_Field + glm::vec2 {8.8f, 40.0f},
	                .height = 14.0f,
	                .velocity = {0.0f, 8.0f, -24.0f},
	                .delaySeconds = 8.0f,
	                .repeatSeconds = 10.0f}},
	});
}

/// A villager passes beside a tiger that stands, so that the tiger steps across to catch it
void AddCreatureCatchSideStep(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "physics.creature_side_step_keeps_map_place",
	    .name = "Other things see a creature where its turn put it during a side step",
	    .facet = Facet::Physics,
	    .description = "One villager is thrown from in front of a tiger that stands, to pass beside it. The checks compare "
	                   "the body of the tiger with the map position that other things see of it.",
	    .expected = "Before the throw, its map position is at its body. While it steps across to the villager, its body "
	                "moves but its map position stays where its last turn put it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = glm::vec3(k_Field.x + 45.0f, 18.0f, k_Field.y + 4.0f),
	                .look = glm::vec3(k_Field.x, 10.0f, k_Field.y + 12.0f)},
	    .creatures = {{.species = CreatureType::Tiger, .offset = k_Field, .facingDegrees = 180.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + glm::vec2 {0.0f, 34.0f}}},
	    .throws = {{.object = 0,
	                .from = k_Field + glm::vec2 {0.0f, 40.0f},
	                .height = 14.0f,
	                .velocity = {-6.0f, 8.0f, -24.0f},
	                .delaySeconds = 8.0f}},
	    .checks = {{.label = "the map position is at the body before the throw",
	                .quantity = checks::Quantity::CreatureMapPlaceLag,
	                .afterTurns = 70,
	                .atMost = 0.01},
	               {.label = "the map position stays behind the body while it steps",
	                .quantity = checks::Quantity::CreatureMapPlaceLag,
	                .afterTurns = 80,
	                .byTurn = 130,
	                .atLeast = 0.05}},
	});
}

/// Boulders from the south break a creche, and the pieces fly north towards a tiger near the creche
Scenario CatchBuildingPieceStage()
{
	constexpr glm::vec2 k_Creche = k_Field + glm::vec2 {0.0f, 10.0f};
	std::vector<ObjectSetup> objects {{.type = AbodeInfo::CelticCreche, .offset = k_Creche}};
	std::vector<ThrowSetup> throws;
	for (size_t i = 0; i < 2; ++i)
	{
		const float x = i == 0 ? -2.0f : 2.0f;
		// Big boulders, too heavy for the tiger to catch
		objects.push_back({.type = MobileStaticInfo::Boulder2Chalk, .offset = k_Field + glm::vec2 {x, -20.0f}, .scale = 4.0f});
		throws.push_back({
		    .object = objects.size() - 1,
		    .from = k_Field + glm::vec2 {x, -20.0f},
		    .height = 4.0f,
		    .velocity = {0.0f, 4.0f, 20.0f},
		    .delaySeconds = 2.0f + static_cast<float>(i) * 0.5f,
		    .repeatSeconds = 6.0f,
		});
	}
	return {
	    .facet = Facet::Physics,
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = glm::vec3(k_Field.x + 45.0f, 18.0f, k_Field.y + 20.0f),
	                .look = glm::vec3(k_Field.x, 6.0f, k_Field.y + 20.0f)},
	    .creatures = {{.species = CreatureType::Tiger, .offset = k_Field + glm::vec2 {14.0f, 18.0f}, .facingDegrees = 0.0f}},
	    .objects = objects,
	    .throws = throws,
	};
}

void AddCreatureCatchesBuildingPiece(std::vector<Scenario>& all)
{
	auto busy = CatchBuildingPieceStage();
	busy.id = "physics.creature_catches_building_piece";
	busy.name = "A busy creature that tries to catch a piece of a building";
	busy.description = "Big boulders thrown from the south break a creche again and again. A tiger stands north east of "
	                   "the creche and does what it likes.";
	busy.expected = "The tiger does not try to catch the boulders, because they are too heavy. Pieces of the creche fly "
	                "north. The game log shows that the tiger is made to catch a piece. It stops its point or its dance "
	                "at double speed, but a turn or an action plays to its end. The catch starts only when the body is "
	                "free, so a piece that lands first is not caught.";
	all.push_back(std::move(busy));

	// The mind of the tiger starts just after the first boulder breaks the creche, so its body is free for the catch
	constexpr float k_ThinksAfterTheBreak = 3.5f;
	auto still = CatchBuildingPieceStage();
	still.id = "physics.creature_catches_building_piece_still";
	still.name = "A still creature that catches a piece of a building";
	still.description = "Big boulders thrown from the south break a creche. A tiger stands still north east of the creche "
	                    "until the first boulder hits.";
	still.expected = "The tiger does not try to catch the boulders, because they are too heavy. Pieces of the creche fly "
	                 "north. The game log shows that the tiger is made to catch a piece. Its body is free, so its catch "
	                 "starts on the next turn: it steps or turns to the piece and catches it in its hand, or gives up "
	                 "when the piece has gone past or landed.";
	still.creatures.front().pauseMind = true;
	still.creatures.front().thinksAfterSeconds = k_ThinksAfterTheBreak;
	auto pointing = still;
	all.push_back(std::move(still));

	// The tiger faces north and points north for five seconds from before the break
	pointing.creatures.front().facingDegrees = 180.0f;
	pointing.id = "physics.creature_catches_building_piece_pointing";
	pointing.name = "A pointing creature that is made to catch a piece of a building";
	pointing.description = "Big boulders thrown from the south break a creche. A tiger north east of the creche points "
	                       "north when the first boulder flies.";
	pointing.expected = "The game log shows that the tiger is made to catch a piece. The tiger stops its point at once: "
	                    "its arm comes down at double speed. The catch starts when the arm is down, so a piece that "
	                    "lands first is not caught.";
	pointing.commands = {{.kind = Command::Kind::PointAt,
	                      .creature = 0,
	                      .delaySeconds = 1.0f,
	                      .waitUntilFree = false,
	                      .point = k_Field + glm::vec2 {14.0f, 80.0f}}};
	all.push_back(std::move(pointing));

	// The tiger stomps on the piece nearest to it once the pieces lie still
	constexpr float k_StompAfterTheBreak = 6.0f;
	auto stomp = CatchBuildingPieceStage();
	stomp.id = "physics.creature_smashes_building_piece";
	stomp.name = "A creature that smashes a piece of a building in two";
	stomp.description = "A big boulder thrown from the south breaks a creche once. A tiger north east of the creche stands "
	                    "still. When the pieces lie still, a script tells it to smash the nearest piece in two.";
	stomp.expected = "The tiger walks to the piece and stomps on it. The piece breaks in two as a rock does: two rocks of "
	                 "the game's rock model lie either side of where the piece was, and the piece goes.";
	stomp.objects.resize(2);
	stomp.throws.resize(1);
	stomp.throws.front().repeatSeconds = 600.0f;
	stomp.creatures.front().pauseMind = true;
	stomp.creatures.front().thinksAfterSeconds = k_StompAfterTheBreak - 0.5f;
	stomp.commands = {{.kind = Command::Kind::DoAction,
	                   .creature = 0,
	                   .delaySeconds = k_StompAfterTheBreak,
	                   .action = "SmashStoneInHalf",
	                   .onPiece = true}};
	all.push_back(std::move(stomp));

	// The pieces lie still in the cells of the map, and the tiger walks across them
	auto cells = CatchBuildingPieceStage();
	cells.id = "physics.building_pieces_lie_in_the_map_cells";
	cells.name = "Pieces of a building that lie in the cells of the map";
	cells.description = "A big boulder thrown from the south breaks a creche once. A tiger north east of the creche stands "
	                    "still. When the pieces lie still, the tiger walks west across them.";
	cells.expected = "Each piece that stays goes into the cells of the map when it comes to rest, as a rock does. The "
	                 "inspector's map cell query shows the pieces in the cells. The tiger does not walk round the pieces, "
	                 "because a piece is an obstacle only while it burns. The footpaths do not change.";
	cells.objects.resize(2);
	cells.throws.resize(1);
	cells.throws.front().repeatSeconds = 600.0f;
	// The mind stays paused, so that only the command moves the tiger
	cells.creatures.front().pauseMind = true;
	cells.commands = {{.kind = Command::Kind::WalkTo,
	                   .creature = 0,
	                   .delaySeconds = k_StompAfterTheBreak,
	                   .point = k_Field + glm::vec2 {-16.0f, 22.0f}}};
	all.push_back(std::move(cells));
}

void AddCreatureCatchWhileWalking(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "physics.creature_catch_while_walking",
	    .name = "A walking creature that catches",
	    .facet = Facet::Physics,
	    .description = "A tiger walks north across the field. A villager is thrown high towards it from ahead while it "
	                   "walks.",
	    .expected = "The tiger does not stop dead. It walks on a short distance and slows to a stand. Only then does "
	                "its catch start: it turns to the villager and catches it, or gives up when the villager has gone "
	                "past or landed.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Field + glm::vec2 {-30.0f, -50.0f}, k_Field + glm::vec2 {30.0f, 70.0f}}},
	    .creatures = {{.species = CreatureType::Tiger, .offset = k_Field + glm::vec2 {0.0f, -45.0f}, .facingDegrees = 180.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + glm::vec2 {-10.0f, 60.0f}}},
	    .commands = {{.kind = Command::Kind::WalkTo,
	                  .creature = 0,
	                  .delaySeconds = 0.5f,
	                  .waitUntilFree = false,
	                  .point = k_Field + glm::vec2 {0.0f, 90.0f}}},
	    .throws = {{.object = 0,
	                .from = k_Field + glm::vec2 {0.0f, 45.0f},
	                .height = 20.0f,
	                .velocity = {0.0f, 9.0f, -14.0f},
	                .delaySeconds = 3.0f}},
	});
}

void AddCreatureIgnoringReactions(std::vector<Scenario>& all)
{
	// The second tiger stands 40 units east of the first
	constexpr glm::vec2 k_Apart {40.0f, 0.0f};
	all.push_back({
	    .id = "physics.creature_ignoring_reactions_catches_nothing",
	    .name = "A creature that takes no notice of reactions",
	    .facet = Facet::Physics,
	    .description = "Two tigers stand side by side. A script tells the east tiger to take no notice of reactions, as "
	                   "every creature that a script makes starts. This includes the creature that the player picks in "
	                   "the glade on the first land. A villager is thrown straight at each tiger every ten seconds.",
	    .expected = "The west tiger turns to each villager and catches it in its hand. The east tiger does not turn to "
	                "its villagers and does not catch them: they fly past it or land at its feet.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = glm::vec3(k_Field.x + 20.0f, 22.0f, k_Field.y - 62.0f),
	                .look = glm::vec3(k_Field.x + 20.0f, 9.0f, k_Field.y + 6.0f)},
	    .creatures = {{.species = CreatureType::Tiger, .offset = k_Field, .facingDegrees = 180.0f},
	                  {.species = CreatureType::Tiger, .offset = k_Field + k_Apart, .facingDegrees = 180.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + glm::vec2 {-10.0f, 34.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + k_Apart + glm::vec2 {-10.0f, 34.0f}}},
	    .commands = {{.kind = Command::Kind::ScriptReaction, .creature = 1, .delaySeconds = 0.0f, .value = 0}},
	    .throws = {{.object = 0,
	                .from = k_Field + glm::vec2 {0.0f, 20.0f},
	                .height = 14.0f,
	                .velocity = {0.0f, 4.0f, -22.0f},
	                .delaySeconds = 3.0f,
	                .repeatSeconds = 10.0f},
	               {.object = 1,
	                .from = k_Field + k_Apart + glm::vec2 {0.0f, 20.0f},
	                .height = 14.0f,
	                .velocity = {0.0f, 4.0f, -22.0f},
	                .delaySeconds = 3.0f,
	                .repeatSeconds = 10.0f}},
	});
}

void AddCreatureWithForcedPlan(std::vector<Scenario>& all)
{
	// The second tiger stands 40 units east of the first
	constexpr glm::vec2 k_Apart {40.0f, 0.0f};
	all.push_back({
	    .id = "physics.creature_with_forced_plan_catches_nothing",
	    .name = "A creature with a forced plan",
	    .facet = Facet::Physics,
	    .description = "Two tigers stand side by side, and a villager is thrown straight at each tiger every ten seconds. "
	                   "Half a second before each throw, the east tiger is made to fart. The fart is a forced plan. A "
	                   "creature with a forced plan takes up no reaction and catches nothing, unless the leash leads the "
	                   "plan.",
	    .expected = "The west tiger turns to its villager and catches it in its hand. The east tiger farts, does not turn "
	                "to its villagers and does not catch them: they fly past it or land at its feet.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed,
	                .eye = glm::vec3(k_Field.x + 20.0f, 22.0f, k_Field.y - 62.0f),
	                .look = glm::vec3(k_Field.x + 20.0f, 9.0f, k_Field.y + 6.0f)},
	    .creatures = {{.species = CreatureType::Tiger, .offset = k_Field, .facingDegrees = 180.0f},
	                  {.species = CreatureType::Tiger, .offset = k_Field + k_Apart, .facingDegrees = 180.0f}},
	    .objects = {{.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + glm::vec2 {-10.0f, 34.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = k_Field + k_Apart + glm::vec2 {-10.0f, 34.0f}}},
	    .commands = {{.kind = Command::Kind::Fart, .creature = 1, .delaySeconds = 2.5f},
	                 {.kind = Command::Kind::Fart, .creature = 1, .delaySeconds = 10.0f}},
	    .repeatFrom = 1,
	    .throws = {{.object = 0,
	                .from = k_Field + glm::vec2 {0.0f, 20.0f},
	                .height = 14.0f,
	                .velocity = {0.0f, 4.0f, -22.0f},
	                .delaySeconds = 3.0f,
	                .repeatSeconds = 10.0f},
	               {.object = 1,
	                .from = k_Field + k_Apart + glm::vec2 {0.0f, 20.0f},
	                .height = 14.0f,
	                .velocity = {0.0f, 4.0f, -22.0f},
	                .delaySeconds = 3.0f,
	                .repeatSeconds = 10.0f}},
	});
}

void AddSinking(std::vector<Scenario>& all)
{
	// One of each kind the physics treats differently in the water, dropped side by side into the lake's open water
	const glm::vec2 lake = flat_land::k_LakeCentre - flat_land::k_MapMiddle;
	const std::array<ObjectSetup, 12> kinds {
	    ObjectSetup {.type = MobileStaticInfo::RockChalk},
	    ObjectSetup {.type = MobileStaticInfo::Boulder1Lime},
	    ObjectSetup {.type = MobileStaticInfo::RockVolcanic, .scale = 2.0f},
	    ObjectSetup {.type = MobileObjectInfo::EgyptPotA},
	    ObjectSetup {.type = MobileObjectInfo::WaterJug},
	    ObjectSetup {.type = MobileObjectInfo::Champi},
	    ObjectSetup {.type = MobileObjectInfo::EgyptBarrel},
	    ObjectSetup {.type = TreeInfo::Birch, .scale = 0.6f},
	    ObjectSetup {.type = MobileObjectInfo::Ball},
	    ObjectSetup {.type = MobileStaticInfo::SharprockSandstone},
	    ObjectSetup {.type = VillagerInfo::CelticFarmerMale},
	    ObjectSetup {.type = AnimalInfo::Sheep},
	};
	std::vector<ObjectSetup> objects;
	std::vector<ThrowSetup> throws;
	for (size_t i = 0; i < kinds.size(); ++i)
	{
		const glm::vec2 at = lake + glm::vec2 {(static_cast<float>(i % 6) - 2.5f) * 12.0f, i < 6 ? -10.0f : 10.0f};
		auto object = kinds.at(i);
		// They wait on the bank south of the lake until they are dropped
		object.offset = lake + glm::vec2 {(static_cast<float>(i) - 5.5f) * 6.0f, -flat_land::k_LakeHalfExtent.y - 40.0f};
		objects.push_back(object);
		throws.push_back({
		    .object = i,
		    .from = at,
		    .height = 8.0f,
		    .velocity = {0.0f, -2.0f, 0.0f},
		    .delaySeconds = 1.0f + static_cast<float>(i) * 0.2f,
		});
	}
	all.push_back({
	    .id = "physics.sinking",
	    .name = "Things dropped into the sea",
	    .facet = Facet::Physics,
	    .description = "Rocks, boulders, a pot, a water jug, a mushroom, a barrel, a tree, a ball, a villager and a sheep are "
	                   "dropped side by side into the lake's open water.",
	    .expected = "Each splashes in; light things float and bob until they soak up enough water, heavy ones sink. A thing "
	                "that sinks is hidden by the water as it goes under and is gone once it is deep below; the villager "
	                "drowns and the sheep dies.",
	    .environment = {.dispenserGrid = false},
	    // Low over the lake's south shore, looking across the water at where they go in
	    .framing = {.shot = Shot::Placed, .eye = {lake.x - 10.0f, 9.0f, lake.y - 45.0f}, .look = {lake.x + 4.0f, 0.0f, lake.y}},
	    .objects = objects,
	    .throws = throws,
	});
}

void AddTempleStruck(std::vector<Scenario>& all)
{
	std::vector<ObjectSetup> objects;
	std::vector<ThrowSetup> throws;
	for (size_t i = 0; i < 6; ++i)
	{
		const float angle = 2.0f * std::numbers::pi_v<float> * static_cast<float>(i) / 6.0f;
		objects.push_back({.type = MobileStaticInfo::Boulder2Chalk,
		                   .offset = k_Field + glm::vec2 {portable_math::Cos(angle), portable_math::Sin(angle)} * k_ThrowFrom});
		throws.push_back(Inward(i, angle, 2.0f + static_cast<float>(i) * 1.5f, 9.0f));
	}
	all.push_back({
	    .id = "physics.temple_struck",
	    .name = "A temple struck by thrown boulders",
	    .facet = Facet::Physics,
	    .description = "Another player's temple, with no town to pass its blows on to, stands in a ring of boulders thrown at "
	                   "it one after another.",
	    .expected =
	        "Every two seconds at most, a boulder striking it makes its heart fire a plasma beam from its top down onto "
	        "a point of its own surface, and the heart loses life; at none left, beams leap across it for fourteen "
	        "seconds, it glows, fades and explodes, and is gone in smoke 22 seconds on.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview,
	                .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}},
	                .distance = k_WithinEarshot},
	    .objects = objects,
	    .temples = {{.offset = k_Field, .owner = PlayerNames::PLAYER_TWO}},
	    .throws = throws,
	});
}

void AddPauseInFlight(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "physics.pause_in_flight",
	    .name = "A pause while things fly",
	    .facet = Facet::Physics,
	    .description = "A rock is thrown across the field and a ball is thrown up. Half a second later, while both "
	                   "fly, the game pauses, as the pause key does. Press P to continue the game.",
	    .expected = "While the game is paused, the rock and the ball stay where they are in the air, and their shadows "
	                "stay with them. The camera, the hand and the pause words still move. When the game continues, both "
	                "continue to fly from where they stopped, as if no time passed, and land as they do with no pause.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Field - glm::vec2 {40.0f}, k_Field + glm::vec2 {40.0f}}},
	    .objects = {{.type = MobileStaticInfo::RockChalk, .offset = k_Field},
	                {.type = MobileObjectInfo::Ball, .offset = k_Field + glm::vec2 {10.0f, 0.0f}}},
	    .commands = {{.kind = Command::Kind::PauseGame, .delaySeconds = 1.5f, .value = 1}},
	    .throws = {Inward(0, std::numbers::pi_v<float>, 1.0f, std::nullopt),
	               {.object = 1, .height = 2.0f, .velocity = {0.0f, 20.0f, 0.0f}, .delaySeconds = 1.0f}},
	});
}

void AddScriptMadeThingsOverRocks(std::vector<Scenario>& all)
{
	// A script makes things of six kinds, each on a rock. The physics lifts each thing that starts in it clear of the
	// rock. The pile and the champignon do not start in the physics.
	using Kind = Command::Kind;
	using Argument = ScriptArgument;
	constexpr float k_Gap = 8.0f;
	const auto place = [](size_t index) { return k_Field + glm::vec2 {(static_cast<float>(index) - 2.5f) * k_Gap, 0.0f}; };
	const auto create = [&place](float delay, int32_t type, int32_t subtype, size_t index) {
		return Command {.kind = Kind::CallNative,
		                .delaySeconds = delay,
		                .script = "CREATE",
		                .scriptArguments = {{.kind = Argument::Kind::Integer, .number = static_cast<float>(type)},
		                                    {.kind = Argument::Kind::Integer, .number = static_cast<float>(subtype)},
		                                    {.kind = Argument::Kind::Position, .point = place(index)}}};
	};
	// The script types and rows: a mobile object (an Egyptian barrel), a lump of poo, a ball, a pile of wood, a
	// scaffold and a mobile object of the champignon row
	constexpr int32_t k_MobileObject = 20;
	constexpr int32_t k_Poo = 25;
	constexpr int32_t k_Ball = 28;
	constexpr int32_t k_Store = 16;
	constexpr int32_t k_Scaffold = 39;
	constexpr int32_t k_Wood = 1;
	constexpr auto k_Champi = static_cast<int32_t>(MobileObjectInfo::Champi);
	std::vector<ObjectSetup> rocks;
	for (size_t index = 0; index < 6; ++index)
	{
		rocks.push_back({.type = MobileStaticInfo::RockChalk, .offset = place(index)});
	}
	all.push_back({
	    .id = "physics.script_made_things_over_rocks",
	    .name = "Things that a script makes on rocks",
	    .facet = Facet::Physics,
	    .description = "Six rocks stand in a row 8 metres apart. One second in, a script makes one thing at the middle "
	                   "of each rock, from west to east: an Egyptian barrel, a lump of poo, a ball, a pile of wood, a "
	                   "scaffold and a champignon.",
	    .expected = "The barrel, the poo, the ball and the scaffold each appear on top of their rock, not in it. The "
	                "barrel stays on its rock. The poo, the ball and the scaffold can then slide or roll off the rock. The "
	                "pile and the champignon appear at the height of the land, inside their rocks: the row of the pile "
	                "keeps it out of the physics, and a champignon only stands on the land. The inspector query "
	                "physics_bodies gives a body to the first four only.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {k_Field.x, 10.0f, k_Field.y + 30.0f}, .look = {k_Field.x, 0.0f, k_Field.y}},
	    .objects = std::move(rocks),
	    .commands = {create(1.0f, k_MobileObject, 0, 0), create(0.0f, k_Poo, 0, 1), create(0.0f, k_Ball, 0, 2),
	                 create(0.0f, k_Store, k_Wood, 3), create(0.0f, k_Scaffold, 0, 4),
	                 create(0.0f, k_MobileObject, k_Champi, 5)},
	});
}

void AddScriptMadeDeadTreeAndEyes(std::vector<Scenario>& all)
{
	// A script makes a dead tree on a rock and a pair of eyes next to it. The physics lifts the dead tree clear of the
	// rock. The eyes are a creed, which never flies, so the throw of the eyes does nothing.
	using Kind = Command::Kind;
	using Argument = ScriptArgument;
	constexpr int32_t k_DeadTree = 13;
	constexpr int32_t k_MobileObject = 20;
	constexpr auto k_Oak = static_cast<int32_t>(TreeInfo::Oak);
	constexpr auto k_Eyes = static_cast<int32_t>(MobileObjectInfo::Eyes);
	const glm::vec2 tree = k_Field + glm::vec2 {-6.0f, 0.0f};
	const glm::vec2 eyes = k_Field + glm::vec2 {6.0f, 0.0f};
	const glm::vec2 madeEyes = k_Field + glm::vec2 {10.0f, 0.0f};
	const auto create = [](float delay, int32_t type, int32_t subtype, glm::vec2 point) {
		return Command {.kind = Kind::CallNative,
		                .delaySeconds = delay,
		                .script = "CREATE",
		                .scriptArguments = {{.kind = Argument::Kind::Integer, .number = static_cast<float>(type)},
		                                    {.kind = Argument::Kind::Integer, .number = static_cast<float>(subtype)},
		                                    {.kind = Argument::Kind::Position, .point = point}}};
	};
	all.push_back({
	    .id = "physics.script_made_dead_tree_and_eyes",
	    .name = "A dead tree and eyes that a script makes",
	    .facet = Facet::Physics,
	    .description = "A rock stands 6 metres west of the middle of the field, and a pair of eyes stands 6 metres east "
	                   "of it. One second in, a script makes a dead oak at the middle of the rock and a second pair of "
	                   "eyes 4 metres east of the first pair. At two seconds, the first pair of eyes is thrown up from "
	                   "where it stands.",
	    .expected = "The dead oak appears upright on top of the rock, not in it, and it can then fall or roll off. Both "
	                "pairs of eyes stay where they are on the land: the throw does not move the first pair, and the "
	                "second pair does not start in the physics. The inspector query physics_bodies gives a body to the "
	                "dead tree and to the rock only, and to no pair of eyes.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {k_Field.x, 10.0f, k_Field.y + 30.0f}, .look = {k_Field.x, 0.0f, k_Field.y}},
	    .objects = {{.type = MobileStaticInfo::RockChalk, .offset = tree}, {.type = MobileObjectInfo::Eyes, .offset = eyes}},
	    .commands = {create(1.0f, k_DeadTree, k_Oak, tree), create(0.0f, k_MobileObject, k_Eyes, madeEyes)},
	    .throws = {{.object = 1, .height = 0.0f, .velocity = {0.0f, 20.0f, 0.0f}, .delaySeconds = 2.0f}},
	});
}

void AddCropFliesAsATree(std::vector<Scenario>& all)
{
	// A crop flies with the body of a standing tree, and shows roots while it moves. A barrel beside it flies as a plain
	// thing, with no roots.
	const glm::vec2 crop = k_Field + glm::vec2 {-4.0f, 0.0f};
	const glm::vec2 barrel = k_Field + glm::vec2 {4.0f, 0.0f};
	all.push_back({
	    .id = "physics.crop_flies_as_a_tree",
	    .name = "A crop flies as a rooted tree",
	    .facet = Facet::Physics,
	    .description = "A crop lies 4 metres west of the middle of the field, and a barrel lies 4 metres east of it. At "
	                   "two seconds, and again every eight seconds, each is thrown up and to the east from 2 metres above "
	                   "where it lies.",
	    .expected = "While the crop moves, a small clump of roots shows at its base, and turns with it. The crop has the "
	                "body of a standing tree: a spindle of the tree material, with its centre of mass low in it. It "
	                "comes to rest on the land, and then it shows no roots. The barrel shows no roots at any time.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {k_Field.x, 6.0f, k_Field.y + 18.0f}, .look = {k_Field.x, 2.0f, k_Field.y}},
	    .objects = {{.type = MobileObjectInfo::Crop, .offset = crop},
	                {.type = MobileObjectInfo::EgyptBarrel, .offset = barrel}},
	    .throws = {{.object = 0, .height = 2.0f, .velocity = {3.0f, 9.0f, 0.0f}, .delaySeconds = 2.0f, .repeatSeconds = 8.0f},
	               {.object = 1, .height = 2.0f, .velocity = {3.0f, 9.0f, 0.0f}, .delaySeconds = 2.0f, .repeatSeconds = 8.0f}},
	});
}

void AddLandedAnimalAndAThrow(std::vector<Scenario>& all)
{
	// The thrown tiger comes to rest and lies in its landing at turn 27. The rock leaves the hand before the next turn,
	// as a throw of the player's hand does. The reaction to the rock spreads at the throw, and thus reaches the tiger
	// while it lies in its landing. At its next turn the tiger waits for its landing clip, and it can take up a reaction
	// again.
	const glm::vec2 tigerFrom = k_Field + glm::vec2 {-8.0f, 0.0f};
	const glm::vec2 rockFrom = k_Field + glm::vec2 {-16.0f, 3.0f};
	all.push_back({
	    .id = "physics.landed_animal_and_a_throw",
	    .name = "A landed tiger and a second throw",
	    .facet = Facet::Physics,
	    .description = "A tiger is thrown a short distance onto the field. Right after it comes to rest, a rock flies past "
	                   "it from the west, 3 m to the north. A second tiger stands 4 m to the north of the path of the rock.",
	    .expected = "The thrown tiger takes no notice of the rock while it flies and while it lies in its landing. After "
	                "that, it can run from the rock while its landing clip plays, as in the game. The tiger that stands "
	                "runs from the rock.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {rockFrom - glm::vec2 {5.0f}, k_Field + glm::vec2 {15.0f}}},
	    .objects = {{.type = AnimalInfo::Tiger, .offset = tigerFrom, .living = true},
	                {.type = MobileStaticInfo::RockChalk, .offset = rockFrom},
	                {.type = AnimalInfo::Tiger, .offset = k_Field + glm::vec2 {-2.0f, 7.0f}, .living = true}},
	    .throws = {{.object = 0, .from = tigerFrom, .height = 3.0f, .velocity = {3.0f, 2.0f, 0.0f}, .delaySeconds = 1.0f},
	               {.object = 1,
	                .from = rockFrom,
	                .height = 2.0f,
	                .velocity = {k_ThrowAlong, 3.0f, 0.0f},
	                .delaySeconds = 2.0f,
	                .afterLandingOf = 0}},
	    .checks = {{.label = "the thrown tiger comes to rest and lies in its landing",
	                .quantity = checks::Quantity::AnimalTopState,
	                .index = 0,
	                .afterTurns = 11,
	                .byTurn = 27,
	                .atLeast = 11.0,
	                .atMost = 11.0},
	               {.label = "the thrown tiger does not run from the rock while it flies and lies in its landing",
	                .quantity = checks::Quantity::AnimalTopState,
	                .index = 0,
	                .afterTurns = 11,
	                .byTurn = 28,
	                .throughout = true,
	                .atLeast = 10.0},
	               {.label = "the tiger that stands runs from the rock",
	                .quantity = checks::Quantity::AnimalTopState,
	                .index = 2,
	                .afterTurns = 28,
	                .byTurn = 80,
	                .atLeast = 6.0,
	                .atMost = 6.0}},
	});
}
} // namespace

void testbed_scenarios::AddPhysicsScenarios(std::vector<Scenario>& all)
{
	AddIdleField(all);
	AddOneThrow(all);
	AddThrownAngles(all);
	AddVillagersSeeAThrow(all);
	AddCrowdThrow(all);
	AddBuildingBreak(all);
	AddUnbuiltOnBank(all);
	AddRockSplit(all);
	AddCreatureHit(all);
	AddCreatureCatch(all);
	AddCreatureCatchSideStep(all);
	AddCreatureCatchWhileWalking(all);
	AddCreatureCatchesBuildingPiece(all);
	AddCreatureIgnoringReactions(all);
	AddCreatureWithForcedPlan(all);
	AddSinking(all);
	AddTempleStruck(all);
	AddPauseInFlight(all);
	AddScriptMadeThingsOverRocks(all);
	AddScriptMadeDeadTreeAndEyes(all);
	AddCropFliesAsATree(all);
	AddLandedAnimalAndAThrow(all);
}
