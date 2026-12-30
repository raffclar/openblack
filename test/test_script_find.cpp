/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <map>
#include <memory>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/BuildingDamage.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureIslesBuilding.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/DumbCreature.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Influence.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/ScriptTimer.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/StreetLantern.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Weather.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFind.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "ScriptHeaders/ScriptObjectTypes.h"

using namespace openblack;
using namespace openblack::ecs;
using ScriptType = openblack::script::ObjectType;

namespace
{
/// Things laid in cells, as a fake of the map's cells
struct FakeCells
{
	std::map<std::pair<int, int>, std::vector<script_find::Candidate>> cells;
	mutable std::vector<glm::ivec2> visited;

	void Put(entt::entity entity, glm::vec2 metres)
	{
		const auto at = map_coords::FromMetres(metres);
		const auto cell = map_coords::Cell(at);
		cells[{cell.x, cell.y}].push_back({.entity = entity, .at = at});
	}

	[[nodiscard]] script_find::CellCandidates Lookup() const
	{
		return [this](glm::ivec2 cell) {
			visited.push_back(cell);
			const auto found = cells.find({cell.x, cell.y});
			return found != cells.end() ? found->second : std::vector<script_find::Candidate> {};
		};
	}
};

constexpr auto k_A = static_cast<entt::entity>(1);
constexpr auto k_B = static_cast<entt::entity>(2);
constexpr auto k_C = static_cast<entt::entity>(3);
} // namespace

TEST(ScriptFind, MatchesTypeAndSubtype)
{
	const script_find::Kind abode {.type = ScriptType::Abode, .subtype = 7};
	EXPECT_TRUE(script_find::Matches(abode, ScriptType::Abode, 7));
	EXPECT_TRUE(script_find::Matches(abode, ScriptType::Abode, script_find::k_AnySubtype));
	EXPECT_FALSE(script_find::Matches(abode, ScriptType::Abode, 8));
	EXPECT_FALSE(script_find::Matches(abode, ScriptType::Feature, script_find::k_AnySubtype));
}

TEST(ScriptFind, NoSubtypeMatchesOnlyAny)
{
	const script_find::Kind ball {.type = ScriptType::Ball};
	EXPECT_TRUE(script_find::Matches(ball, ScriptType::Ball, script_find::k_AnySubtype));
	EXPECT_FALSE(script_find::Matches(ball, ScriptType::Ball, 0));
}

TEST(ScriptFind, CellsAroundSpanTheReach)
{
	// 1 metre about (25, 25) stays in cell 2
	auto range = script_find::CellsAround(map_coords::FromMetres({25.0f, 25.0f}), 1.0f);
	EXPECT_EQ(range.low, glm::ivec2(2, 2));
	EXPECT_EQ(range.high, glm::ivec2(2, 2));
	// 1 metre about (20.5, 39.5) reaches cells 1 and 3
	range = script_find::CellsAround(map_coords::FromMetres({20.5f, 39.5f}), 1.0f);
	EXPECT_EQ(range.low, glm::ivec2(1, 3));
	EXPECT_EQ(range.high, glm::ivec2(2, 4));
	// 50 metres about (100, 100)
	range = script_find::CellsAround(map_coords::FromMetres({100.0f, 100.0f}), 50.0f);
	EXPECT_EQ(range.low, glm::ivec2(5, 5));
	EXPECT_EQ(range.high, glm::ivec2(15, 15));
}

TEST(ScriptFind, TheReachEdgeIsWorkedInFloat)
{
	// Far out, each float step rounds: here the edge one metre on reaches cell 234, where wider sums stay in cell 233
	const auto range = script_find::CellsAround({.x = 15328870, .z = 0, .altitude = 0.0f}, 1.0f);
	EXPECT_EQ(range.high.x, 234);
}

TEST(ScriptFind, CellsLookedAtXByXThenZ)
{
	const FakeCells cells;
	const auto found = script_find::FindNearest(map_coords::FromMetres({20.5f, 20.5f}), 1.0f, cells.Lookup());
	EXPECT_TRUE(found == entt::null);
	const std::vector<glm::ivec2> expected {{1, 1}, {1, 2}, {2, 1}, {2, 2}};
	EXPECT_EQ(cells.visited, expected);
}

TEST(ScriptFind, CellsOffTheMapPassedOver)
{
	const FakeCells cells;
	const auto found = script_find::FindNearest(map_coords::FromMetres({0.5f, 0.5f}), 1.0f, cells.Lookup());
	EXPECT_TRUE(found == entt::null);
	const std::vector<glm::ivec2> expected {{0, 0}};
	EXPECT_EQ(cells.visited, expected);
}

TEST(ScriptFind, NearestWinsAndFirstMetWinsATie)
{
	FakeCells cells;
	cells.Put(k_A, {26.0f, 25.0f});
	cells.Put(k_B, {24.0f, 25.0f});
	cells.Put(k_C, {25.5f, 25.0f});
	const auto from = map_coords::FromMetres({25.0f, 25.0f});
	EXPECT_TRUE(script_find::FindNearest(from, 1.0f, cells.Lookup()) == k_C);

	FakeCells tie;
	tie.Put(k_A, {26.0f, 25.0f});
	tie.Put(k_B, {24.0f, 25.0f});
	EXPECT_TRUE(script_find::FindNearest(from, 1.0f, tie.Lookup()) == k_A);
}

TEST(ScriptFind, AThingFartherThanTheReachInALookedAtCellCounts)
{
	// A plain "get ... at" looks through the cells within a metre, but anything in them counts
	FakeCells cells;
	cells.Put(k_A, {29.0f, 29.0f});
	EXPECT_TRUE(script_find::FindNearest(map_coords::FromMetres({21.0f, 21.0f}), 1.0f, cells.Lookup()) == k_A);
}

TEST(ScriptFind, TownStrictlyWithinTheReach)
{
	const auto from = map_coords::FromMetres({100.0f, 100.0f});
	const std::vector<script_find::Candidate> towns {
	    {.entity = k_A, .at = map_coords::FromMetres({110.0f, 100.0f})},
	    {.entity = k_B, .at = map_coords::FromMetres({95.0f, 100.0f})},
	};
	EXPECT_TRUE(script_find::FindNearestTown(from, 10.0f, towns) == k_B);
	EXPECT_TRUE(script_find::FindNearestTown(from, 5.0f, towns) == entt::null);
	EXPECT_TRUE(script_find::FindNearestTown(from, 5.5f, towns) == k_B);
}

TEST(ScriptFind, KindsOfThings)
{
	Registry registry;
	const auto abode = registry.Create();
	registry.Assign<components::Abode>(abode).info = AbodeInfo::CelticStoragePit;
	const auto feature = registry.Create();
	registry.Assign<components::Feature>(feature, FeatureInfo {3});
	const auto flowers = registry.Create();
	registry.Assign<components::Flowers>(flowers);
	const auto still = registry.Create();
	registry.Assign<components::MobileStatic>(still, MobileStaticInfo {5});
	const auto rock = registry.Create();
	registry.Assign<components::MobileStatic>(rock, MobileStaticInfo {25});
	registry.Assign<components::Rock>(rock);
	const auto sheep = registry.Create();
	registry.Assign<components::Animal>(sheep).type = AnimalInfo::Sheep;
	const auto crow = registry.Create();
	registry.Assign<components::Animal>(crow).type = AnimalInfo::Crow;
	const auto pot = registry.Create();
	registry.Assign<components::Pot>(pot).type = PotInfo {10};
	const auto ball = registry.Create();
	registry.Assign<components::Ball>(ball);
	const auto sign = registry.Create();
	registry.Assign<components::ScriptHighlight>(sign).kind = HighlightInfo::DidYouKnowSign;
	const auto nothing = registry.Create();

	const auto expect = [&registry](entt::entity entity, ScriptType type, std::optional<uint32_t> subtype) {
		const auto kind = script_find::KindOf(registry, entity);
		ASSERT_TRUE(kind.has_value());
		EXPECT_EQ(kind->type, type);
		EXPECT_EQ(kind->subtype, subtype);
	};
	expect(abode, ScriptType::Abode, static_cast<uint32_t>(AbodeInfo::CelticStoragePit));
	expect(feature, ScriptType::Feature, 3u);
	expect(flowers, ScriptType::Feature, std::nullopt);
	expect(still, ScriptType::MobileStatic, 5u);
	expect(rock, ScriptType::Rock, 25u);
	expect(sheep, ScriptType::Animal, static_cast<uint32_t>(AnimalInfo::Sheep));
	expect(crow, ScriptType::Bird, static_cast<uint32_t>(AnimalInfo::Crow));
	expect(pot, ScriptType::Store, 10u);
	expect(ball, ScriptType::Ball, std::nullopt);
	// A script's scroll or sign (script type 37), by its row of the highlights' table
	EXPECT_EQ(static_cast<int>(ScriptType::Highlight), 37);
	expect(sign, ScriptType::Highlight, 1u);
	EXPECT_FALSE(script_find::KindOf(registry, nothing).has_value());
}

// In Creature Isle, a building of the island and a dumb creature are things of their own types to the scripts
TEST(ScriptFind, KindsOfTheThingsOfCreatureIsle)
{
	Registry registry;
	const auto stadium = registry.Create();
	registry.Assign<components::CreatureIslesBuilding>(stadium, 1u);
	const auto lion = registry.Create();
	registry.Assign<components::Creature>(lion).species = CreatureType::Lion;
	registry.Assign<components::DumbCreature>(lion);
	const auto pet = registry.Create();
	registry.Assign<components::Creature>(pet).species = CreatureType::Lion;

	EXPECT_EQ(static_cast<int>(ScriptType::CreatureIsleBuilding), 44);
	EXPECT_EQ(static_cast<int>(ScriptType::DumbCreature), 47);
	const auto building = script_find::KindOf(registry, stadium);
	ASSERT_TRUE(building.has_value());
	EXPECT_EQ(building->type, ScriptType::CreatureIsleBuilding);
	EXPECT_EQ(building->subtype, 1u);
	const auto dumb = script_find::KindOf(registry, lion);
	ASSERT_TRUE(dumb.has_value());
	EXPECT_EQ(dumb->type, ScriptType::DumbCreature);
	const auto creature = script_find::KindOf(registry, pet);
	ASSERT_TRUE(creature.has_value());
	EXPECT_EQ(creature->type, ScriptType::Creature);
	// The subtype of both is the species
	EXPECT_EQ(dumb->subtype, creature->subtype);
}

// The scripts of Creature Isle search for a feature with any subtype. That search does not find flowers.
TEST(ScriptFind, FlowersHaveATypeOfTheirOwnOnlyInCreatureIsle)
{
	Registry registry;
	const auto flowers = registry.Create();
	registry.Assign<components::Flowers>(flowers, FlowersInfo::Pink);

	const auto base = script_find::KindOf(registry, flowers);
	ASSERT_TRUE(base.has_value());
	EXPECT_EQ(base->type, ScriptType::Feature);
	EXPECT_FALSE(base->subtype.has_value());

	const auto isle = script_find::KindOf(registry, flowers, openblack::script::object_types::k_IsleTable);
	ASSERT_TRUE(isle.has_value());
	EXPECT_EQ(static_cast<int>(isle->type), 48);
	EXPECT_EQ(isle->subtype, static_cast<uint32_t>(FlowersInfo::Pink));
	EXPECT_FALSE(script_find::Matches(*isle, ScriptType::Feature, script_find::k_AnySubtype));
}

// GAME_TYPE gives the type of a thing's kind, and also a type for things that a search does not find
TEST(ScriptFind, GameTypesOfThings)
{
	Registry registry;
	const auto cow = registry.Create();
	registry.Assign<components::Animal>(cow).type = AnimalInfo::Cow;
	const auto marker = registry.Create();
	registry.Assign<components::ScriptMarker>(marker);
	const auto flock = registry.Create();
	registry.Assign<components::Flock>(flock);
	const auto dance = registry.Create();
	registry.Assign<components::Dance>(dance);
	const auto ring = registry.Create();
	registry.Assign<components::InfluenceSource>(ring);
	const auto weather = registry.Create();
	registry.Assign<components::WeatherThing>(weather);
	const auto timer = registry.Create();
	registry.Assign<components::ScriptTimer>(timer);
	const auto mist = registry.Create();
	registry.Assign<components::Mist>(mist);
	const auto nothing = registry.Create();
	const auto gone = registry.Create();
	registry.Destroy(gone);

	EXPECT_EQ(script_find::GameTypeOf(registry, cow), ScriptType::Animal);
	EXPECT_EQ(script_find::GameTypeOf(registry, marker), ScriptType::Marker);
	EXPECT_EQ(script_find::GameTypeOf(registry, flock), ScriptType::Flock);
	EXPECT_EQ(script_find::GameTypeOf(registry, dance), ScriptType::Dance);
	EXPECT_EQ(script_find::GameTypeOf(registry, ring), ScriptType::InfluenceRing);
	EXPECT_EQ(script_find::GameTypeOf(registry, weather), ScriptType::WeatherThing);
	EXPECT_EQ(script_find::GameTypeOf(registry, timer), ScriptType::Timer);
	EXPECT_EQ(script_find::GameTypeOf(registry, mist), ScriptType::Mist);
	EXPECT_EQ(script_find::GameTypeOf(registry, nothing), ScriptType::None);
	EXPECT_EQ(script_find::GameTypeOf(registry, gone), ScriptType::None);
	// The game's numbers of these types
	EXPECT_EQ(static_cast<int>(ScriptType::Marker), 1);
	EXPECT_EQ(static_cast<int>(ScriptType::Dance), 10);
	EXPECT_EQ(static_cast<int>(ScriptType::Flock), 11);
	EXPECT_EQ(static_cast<int>(ScriptType::InfluenceRing), 14);
	EXPECT_EQ(static_cast<int>(ScriptType::WeatherThing), 15);
	EXPECT_EQ(static_cast<int>(ScriptType::Timer), 17);
	EXPECT_EQ(static_cast<int>(ScriptType::Mist), 29);
}

// The scripts find a worship site by its tribe, a scaffold of any subtype and a lump of poo as a thing of its own type
TEST(ScriptFind, WorshipSitesScaffoldsAndPoo)
{
	Registry registry;
	const auto site = registry.Create();
	registry.Assign<components::WorshipSite>(site).tribe = Tribe::NORSE;
	const auto scaffold = registry.Create();
	registry.Assign<components::Scaffold>(scaffold);
	const auto poo = registry.Create();
	registry.Assign<components::MobileObject>(poo, MobileObjectInfo::LumpOfPoo);
	const auto barrel = registry.Create();
	registry.Assign<components::MobileObject>(barrel, MobileObjectInfo::EgyptBarrel);

	EXPECT_EQ(static_cast<int>(ScriptType::WorshipSite), 19);
	EXPECT_EQ(static_cast<int>(ScriptType::Poo), 25);
	EXPECT_EQ(static_cast<int>(ScriptType::Scaffold), 39);
	const auto siteKind = script_find::KindOf(registry, site);
	ASSERT_TRUE(siteKind.has_value());
	EXPECT_TRUE(script_find::Matches(*siteKind, ScriptType::WorshipSite, 7));
	EXPECT_FALSE(script_find::Matches(*siteKind, ScriptType::WorshipSite, 6));
	EXPECT_TRUE(script_find::Matches(*siteKind, ScriptType::WorshipSite, script_find::k_AnySubtype));
	const auto scaffoldKind = script_find::KindOf(registry, scaffold);
	ASSERT_TRUE(scaffoldKind.has_value());
	EXPECT_TRUE(script_find::Matches(*scaffoldKind, ScriptType::Scaffold, script_find::k_AnySubtype));
	EXPECT_FALSE(scaffoldKind->subtype.has_value());
	const auto pooKind = script_find::KindOf(registry, poo);
	ASSERT_TRUE(pooKind.has_value());
	EXPECT_EQ(pooKind->type, ScriptType::Poo);
	EXPECT_EQ(pooKind->subtype, static_cast<uint32_t>(MobileObjectInfo::LumpOfPoo));
	EXPECT_FALSE(script_find::Matches(*pooKind, ScriptType::MobileObject, script_find::k_AnySubtype));
	const auto barrelKind = script_find::KindOf(registry, barrel);
	ASSERT_TRUE(barrelKind.has_value());
	EXPECT_EQ(barrelKind->type, ScriptType::MobileObject);
}

// A search for the lantern row of the mobile statics finds a street lantern, as the tree puzzle of the third land asks
TEST(ScriptFind, AStreetLanternIsAMobileStaticOfItsRow)
{
	Registry registry;
	const auto lantern = registry.Create();
	registry.Assign<components::StreetLantern>(lantern, false);
	const auto country = registry.Create();
	registry.Assign<components::StreetLantern>(country, true, MobileStaticInfo::Bonfire);

	const auto kind = script_find::KindOf(registry, lantern);
	ASSERT_TRUE(kind.has_value());
	EXPECT_EQ(kind->type, ScriptType::MobileStatic);
	EXPECT_EQ(kind->subtype, static_cast<uint32_t>(MobileStaticInfo::StreetLantern));
	EXPECT_TRUE(script_find::Matches(*kind, ScriptType::MobileStatic, static_cast<uint32_t>(MobileStaticInfo::StreetLantern)));
	EXPECT_FALSE(script_find::Matches(*kind, ScriptType::MobileStatic, static_cast<uint32_t>(MobileStaticInfo::Bonfire)));
	const auto countryKind = script_find::KindOf(registry, country);
	ASSERT_TRUE(countryKind.has_value());
	EXPECT_EQ(countryKind->subtype, static_cast<uint32_t>(MobileStaticInfo::Bonfire));
}

// A piece that broke off a building is a mobile static of the rock row, as a rock that the scripts made is not
TEST(ScriptFind, APieceOfABuildingIsAMobileStaticOfTheRockRow)
{
	Registry registry;
	const auto piece = registry.Create();
	registry.Assign<components::BuildingPiece>(piece);

	const auto kind = script_find::KindOf(registry, piece);
	ASSERT_TRUE(kind.has_value());
	EXPECT_EQ(kind->type, ScriptType::MobileStatic);
	EXPECT_TRUE(script_find::Matches(*kind, ScriptType::MobileStatic, static_cast<uint32_t>(MobileStaticInfo::Rock)));
	EXPECT_TRUE(script_find::Matches(*kind, ScriptType::MobileStatic, script_find::k_AnySubtype));
	EXPECT_FALSE(script_find::Matches(*kind, ScriptType::MobileStatic, static_cast<uint32_t>(MobileStaticInfo::DeadTree)));
	EXPECT_FALSE(script_find::Matches(*kind, ScriptType::Rock, script_find::k_AnySubtype));
	EXPECT_EQ(script_find::GameTypeOf(registry, piece), ScriptType::MobileStatic);
}

TEST(ScriptFind, AMiracleInTheHandFromAGlobeIsAOneShotMiracle)
{
	Registry registry;
	const auto globe = registry.Create();
	registry.Assign<components::OneOffSpellSeed>(globe).seedType = SpellSeedType::Food;
	const auto tapped = registry.Create();
	registry.Assign<components::SpellSeed>(tapped, components::SpellSeed {.seedType = SpellSeedType::Food, .fromGlobe = true});
	const auto summoned = registry.Create();
	registry.Assign<components::SpellSeed>(summoned, components::SpellSeed {.seedType = SpellSeedType::Food});

	// The globe itself is a mobile object (script type 20) of the globe row of the mobile objects' table
	const auto globeKind = script_find::KindOf(registry, globe);
	ASSERT_TRUE(globeKind.has_value());
	EXPECT_EQ(globeKind->type, ScriptType::MobileObject);
	EXPECT_EQ(globeKind->subtype, 25u);
	EXPECT_TRUE(script_find::Matches(*globeKind, ScriptType::MobileObject, 25));
	EXPECT_FALSE(script_find::Matches(*globeKind, ScriptType::MobileObject, 24));
	// In Creature Isle, the globe is a one-shot miracle of its seed
	const auto isleKind = script_find::KindOf(registry, globe, openblack::script::object_types::k_IsleTable);
	ASSERT_TRUE(isleKind.has_value());
	EXPECT_EQ(isleKind->type, ScriptType::OneShotSpell);
	EXPECT_EQ(isleKind->subtype, static_cast<uint32_t>(SpellSeedType::Food));
	EXPECT_EQ(script_find::GameTypeOf(registry, globe, openblack::script::object_types::k_IsleTable), ScriptType::OneShotSpell);
	EXPECT_EQ(openblack::script::object_types::k_BaseTable.globe, ScriptType::MobileObject);
	// The miracle tapped from it is a one-shot miracle (script type 30), and any other is a seed (script type 24)
	EXPECT_EQ(static_cast<int>(ScriptType::OneShotSpell), 30);
	EXPECT_EQ(static_cast<int>(ScriptType::SpellSeed), 24);
	const auto tappedKind = script_find::KindOf(registry, tapped);
	ASSERT_TRUE(tappedKind.has_value());
	EXPECT_EQ(tappedKind->type, ScriptType::OneShotSpell);
	EXPECT_EQ(tappedKind->subtype, static_cast<uint32_t>(SpellSeedType::Food));
	EXPECT_TRUE(script_find::Matches(*tappedKind, ScriptType::OneShotSpell, script_find::k_AnySubtype));
	const auto summonedKind = script_find::KindOf(registry, summoned);
	ASSERT_TRUE(summonedKind.has_value());
	EXPECT_EQ(summonedKind->type, ScriptType::SpellSeed);
	EXPECT_FALSE(script_find::Matches(*summonedKind, ScriptType::OneShotSpell, script_find::k_AnySubtype));
}

// A field is an abode to the scripts, of the field row of its tribe in the buildings' table
TEST(ScriptFind, AFieldIsAnAbodeOfItsFieldRow)
{
	Registry registry;
	const auto field = registry.Create();
	registry.Assign<components::Abode>(field).info = AbodeInfo::NorseField;
	registry.Assign<components::Field>(field);
	const auto bare = registry.Create();
	registry.Assign<components::Field>(bare);

	const auto kind = script_find::KindOf(registry, field);
	ASSERT_TRUE(kind.has_value());
	EXPECT_EQ(kind->type, ScriptType::Abode);
	EXPECT_EQ(kind->subtype, 127u);
	EXPECT_TRUE(script_find::Matches(*kind, ScriptType::Abode, 127));
	EXPECT_FALSE(script_find::Matches(*kind, ScriptType::Abode, 15));
	EXPECT_FALSE(script_find::Matches(*kind, ScriptType::Field, script_find::k_AnySubtype));
	EXPECT_EQ(script_find::GameTypeOf(registry, field), ScriptType::Abode);
	// A field with no abode has no row: it matches only any subtype
	const auto bareKind = script_find::KindOf(registry, bare);
	ASSERT_TRUE(bareKind.has_value());
	EXPECT_EQ(bareKind->type, ScriptType::Abode);
	EXPECT_FALSE(bareKind->subtype.has_value());
}

// A puzzle game has no type for the scripts: GAME_TYPE gives none, GAME_SUB_TYPE gives no subtype, and no search
// finds it
TEST(ScriptFind, APuzzleGameHasNoKind)
{
	Registry registry;
	const auto puzzle = registry.Create();
	registry.Assign<components::PuzzleGame>(puzzle).type = script::PuzzleGameType::Hanoi;

	EXPECT_FALSE(script_find::KindOf(registry, puzzle).has_value());
	EXPECT_EQ(script_find::GameTypeOf(registry, puzzle), ScriptType::None);
}

TEST(ScriptFind, ATownNumberIsCutTowardsNought)
{
	EXPECT_EQ(script_find::TownIdFromScript(0.0f), 0u);
	EXPECT_EQ(script_find::TownIdFromScript(4.9f), 4u);
	EXPECT_EQ(script_find::TownIdFromScript(12.0f), 12u);
	// A negative number below one is nought; below that it wraps round to a number no town has
	EXPECT_EQ(script_find::TownIdFromScript(-0.5f), 0u);
	EXPECT_EQ(script_find::TownIdFromScript(-1.0f), 0xFFFFFFFFu);
	// Out of range, the low 32 bits of the whole number, as the game's conversion gives it
	EXPECT_EQ(script_find::TownIdFromScript(3.0e9f), 0xB2D05E00u);
}

TEST(ScriptFind, AWorshipSiteIsMeasuredFromItsAltar)
{
	Registry registry;
	const auto altar = registry.Create();
	const auto site = registry.Create();
	registry.Assign<components::WorshipSite>(site).altar = altar;
	const auto lone = registry.Create();
	registry.Assign<components::WorshipSite>(lone);
	const auto tree = registry.Create();

	EXPECT_TRUE(script_find::MeasuredFrom(registry, site) == altar);
	// A site with no altar, and any other thing, is measured from itself
	EXPECT_TRUE(script_find::MeasuredFrom(registry, lone) == lone);
	EXPECT_TRUE(script_find::MeasuredFrom(registry, tree) == tree);
	registry.Destroy(altar);
	EXPECT_TRUE(script_find::MeasuredFrom(registry, site) == site);
}

// A town's totem is a totem statue to the scripts, with the tribe of its town centre as its subtype. A recorded click on
// the Norse totem names this type and subtype.
TEST(ScriptFind, ATownTotemIsATotemStatueOfItsCentresTribe)
{
	// The tables are large: made on the heap
	auto info = std::make_unique<InfoConstants>();
	info->abode.at(static_cast<size_t>(AbodeInfo::NorseTownCentre)).tribeType = Tribe::NORSE;
	Locator::infoConstants::emplace(*info);
	Registry registry;
	const auto centre = registry.Create();
	registry.Assign<components::Abode>(centre).info = AbodeInfo::NorseTownCentre;
	const auto totem = registry.Create();
	registry.Assign<components::VillageTotem>(totem, components::VillageTotem {.townCentre = centre});
	const auto lone = registry.Create();
	registry.Assign<components::VillageTotem>(lone);

	EXPECT_EQ(static_cast<int>(ScriptType::TotemStatue), 40);
	const auto kind = script_find::KindOf(registry, totem);
	ASSERT_TRUE(kind.has_value());
	EXPECT_TRUE(script_find::Matches(*kind, ScriptType::TotemStatue, 7));
	EXPECT_FALSE(script_find::Matches(*kind, ScriptType::TotemStatue, 6));
	// A totem with no town centre has no tribe: it matches only any subtype
	const auto loneKind = script_find::KindOf(registry, lone);
	ASSERT_TRUE(loneKind.has_value());
	EXPECT_EQ(loneKind->type, ScriptType::TotemStatue);
	EXPECT_FALSE(loneKind->subtype.has_value());
	Locator::infoConstants::reset();
}

// The search for a creature takes the first creature that is near enough, the newest first, not the nearest. A plain
// search takes any creature within a metre. A search with a radius takes only a creature of the subtype.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ScriptFind, ACreatureSearchTakesTheNewestNearEnoughCreature)
{
	using script_find::CreatureCandidate;
	const auto at = [](float x, float z) { return map_coords::FromMetres({x, z}); };
	const auto from = at(100.0f, 100.0f);
	const std::vector<CreatureCandidate> newestFirst {
	    {.entity = static_cast<entt::entity>(1), .at = at(100.9f, 100.0f), .subtype = 3},
	    {.entity = static_cast<entt::entity>(2), .at = at(100.1f, 100.0f), .subtype = 5},
	    {.entity = static_cast<entt::entity>(3), .at = at(130.0f, 100.0f), .subtype = 7},
	};
	EXPECT_EQ(script_find::FindCreature(from, std::nullopt, 7, newestFirst), static_cast<entt::entity>(1));
	EXPECT_EQ(script_find::FindCreature(at(102.0f, 100.0f), std::nullopt, 7, newestFirst), entt::entity {entt::null});
	EXPECT_EQ(script_find::FindCreature(from, 50.0f, 5, newestFirst), static_cast<entt::entity>(2));
	EXPECT_EQ(script_find::FindCreature(from, 50.0f, 7, newestFirst), static_cast<entt::entity>(3));
	EXPECT_EQ(script_find::FindCreature(from, 10.0f, 7, newestFirst), entt::entity {entt::null});
	// "Any subtype" does not match a creature in a search with a radius
	EXPECT_EQ(script_find::FindCreature(from, 50.0f, script_find::k_AnySubtype, newestFirst), entt::entity {entt::null});
}
