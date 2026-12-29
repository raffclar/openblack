/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenario of a town growing from the buildings it planned

#include <array>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;
using creature_desires::Desire;

namespace
{
/// Where the town's village centre, storage pit and one built hut stand
constexpr glm::vec2 k_Centre {0.0f, 50.0f};
constexpr glm::vec2 k_Pit {-30.0f, 30.0f};
constexpr glm::vec2 k_Hut {25.0f, 30.0f};
/// Where the town plans three more huts, and a crèche
constexpr std::array<glm::vec2, 3> k_PlannedHuts {{{-15.0f, 5.0f}, {5.0f, 5.0f}, {25.0f, 5.0f}}};
constexpr glm::vec2 k_PlannedCreche {-40.0f, 60.0f};
/// A crèche standing nearly built, for its town's builders to finish
constexpr glm::vec2 k_NearlyBuiltCreche {-5.0f, -20.0f};
constexpr float k_CrecheBuilt = 0.95f;
/// Plenty of wood and food in the pit, so that building is never held up for either
constexpr uint32_t k_PitStock = 5000;
/// More wood than a dispenser takes to build, which is more than the usual stock
constexpr uint32_t k_DispenserPitWood = 12000;
/// The town's grown villagers, too many for its one hut
constexpr size_t k_Couples = 6;
constexpr float k_VillagerSpacing = 3.0f;
/// Four couples, room enough in three huts
constexpr size_t k_MendingCouples = 4;
/// The emergency town: one couple in each of its three huts, the first of which is the third object
constexpr size_t k_EmergencyCouples = 3;
constexpr size_t k_FirstEmergencyHut = 2;
/// The front huts start near the end of their neglect time, thus an empty one loses life after a few turns
constexpr float k_NearlyNeglected = 0.995f;
/// Two fields east of the town
constexpr std::array<glm::vec2, 2> k_Fields {{{55.0f, 40.0f}, {55.0f, 15.0f}}};
/// A hut that is only a tenth built, and the foresters that build it
constexpr float k_HutGoingUp = 0.1f;
constexpr size_t k_SiteBuilders = 3;
/// A hut that is half built, which then gets all of its built amount without the finish
constexpr float k_HutHalfBuilt = 0.5f;
/// The number of the scenario's town
constexpr size_t k_ScenarioTown = 900;
/// Where the crèche and the graveyard stand, which a storage pit then replaces
constexpr glm::vec2 k_LostCreche {-40.0f, 60.0f};
constexpr glm::vec2 k_LostGraveyard {20.0f, 60.0f};
} // namespace

void openblack::testbed_scenarios::AddTownGrowthScenarios(std::vector<Scenario>& all)
{
	std::vector<ObjectSetup> objects {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	};
	for (const auto& place : k_PlannedHuts)
	{
		objects.push_back({.type = AbodeInfo::CelticHut, .offset = place, .yawDegrees = 180.0f, .planned = true});
	}
	objects.push_back({.type = AbodeInfo::CelticCreche, .offset = k_PlannedCreche, .planned = true});
	for (size_t i = 0; i < k_Couples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_Couples) * 0.5f)) * k_VillagerSpacing;
		objects.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
		objects.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "town.growth_plans",
	    .name = "A town growing from its plans",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre, a storage pit full of wood and food and one "
	                   "built hut, and twelve grown villagers, too many for the hut. The town plans three more huts in a "
	                   "row in front and a crèche to the west; none of them stands. Best watched at game speed 4.",
	    .expected = "The town wants homes, so its villagers ask it, at most once a game turn, to start the hut it wants "
	                "most: the first planned hut appears with nothing built and a site, builders fetch wood from the pit "
	                "and raise it stroke by stroke. Each further hut starts only once no site wants more builders, and "
	                "huts stop being started once there is room for a tenth more than the town's people. The crèche is "
	                "started only once the town wants a civic building. A hut destroyed by the inspector "
	                "(edit.destroy) is planned again by the town where it stood, and built again when the town wants it.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_PlannedCreche, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = std::move(objects),
	});

	// A town that rebuilds a finished building it lost, unasked, as a repair
	std::vector<ObjectSetup> mending {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[2], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[1], .yawDegrees = 180.0f, .planned = true, .wasBuilt = true},
	};
	for (size_t i = 0; i < k_MendingCouples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_MendingCouples) * 0.5f)) * k_VillagerSpacing;
		mending.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
		mending.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "town.mending",
	    .name = "A town rebuilding a building it lost",
	    .facet = Facet::Objects,
	    .description = "A Celtic town with a village centre, a full storage pit and three built huts for its four "
	                   "couples. Where the middle hut of the front row stood is the town's plan "
	                   "of it, a hut that had been finished and went from the land. Best watched at game speed 4.",
	    .expected = "At its first turn the town puts the lost hut up for mending before any villager asks it to (its "
	                "askedToBuildTurn stays empty): it appears at "
	                "once with nothing built and a site, and builders fetch wood from the pit and raise it again. A "
	                "built hut hurt with the inspector gets a site at once, as before; the town puts up no more than "
	                "one building a turn of its own accord.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = std::move(mending),
	});

	// A town that mends its hurt village centre: the site's wood pile stands beyond the centre from its door
	std::vector<ObjectSetup> centreMending {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre, .life = 0.3f},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	};
	for (size_t i = 0; i < k_MendingCouples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_MendingCouples) * 0.5f)) * k_VillagerSpacing;
		centreMending.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
		centreMending.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "town.centre_mending_pile",
	    .name = "The wood pile of a village centre that its town mends",
	    .facet = Facet::Objects,
	    .description = "A Celtic town with a full storage pit and a village centre at three tenths of its life. Four "
	                   "couples of the town stand between them. Best watched at game speed 4.",
	    .expected = "The town opens a site to mend its village centre. When the first builder brings wood, the site's "
	                "one pile comes out beyond the centre, on the side away from its door. The door is a fixed point two "
	                "metres along the centre's x axis and twelve metres back along its z axis, so the pile stands about "
	                "sixteen metres from the middle of the centre, give or take an eighth of a turn. The builders build "
	                "the centre back to its full life.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Centre, {0.0f, 75.0f}}, .distance = 0.6f},
	    .objects = std::move(centreMending),
	});

	// A hut that goes while its builders work at it
	std::vector<ObjectSetup> siteGoes {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[1], .yawDegrees = 180.0f, .built = k_HutGoingUp},
	};
	for (size_t i = 0; i < k_SiteBuilders; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_SiteBuilders) * 0.5f)) * k_VillagerSpacing;
		siteGoes.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "town.site_goes_with_builders",
	    .name = "A hut that goes while its builders work at it",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre, a full storage pit, one built hut and a "
	                   "second hut in front that is only a tenth built, with a site open. Three foresters of the town "
	                   "stand near. Best watched at game speed 4.",
	    .expected = "The foresters go to the site, fetch wood from the pit and build the hut. Destroy the hut with the "
	                "inspector (edit.destroy) while they build: at once no builder keeps the site (the inspector's "
	                "Villager buildingSite is empty). Each builder near the hut walks two metres clear of where it "
	                "stood, and a builder away from it stops its trip. Then each one decides what to do again. The town "
	                "plans the hut again where it stood and starts it again with nothing built, so the builders come "
	                "back to the new site.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_PlannedHuts[1]}, .distance = 0.5f},
	    .objects = std::move(siteGoes),
	    .townBeliefInPlayer = 1.0f,
	});

	// A town with one hut that a couple lives in and two empty huts
	std::vector<ObjectSetup> neglect {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f, .neglect = k_NearlyNeglected},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[2], .yawDegrees = 180.0f, .neglect = k_NearlyNeglected},
	    {.type = VillagerInfo::CelticForesterMale, .offset = {20.0f, 20.0f}, .joinTown = true},
	    {.type = VillagerInfo::CelticHousewifeFemale, .offset = {22.0f, 20.0f}, .joinTown = true},
	};
	all.push_back({
	    .id = "town.empty_hut_neglect",
	    .name = "Empty huts falling into ruin",
	    .facet = Facet::Objects,
	    .description = "A Celtic town with a village centre, a full storage pit, three built huts and one couple that "
	                   "joins it. The two huts in the front row start with their neglect time nearly gone. Best watched "
	                   "at game speed 4.",
	    .expected = "The couple takes homes in two of the huts. Within a few turns the hut that stays empty loses the "
	                "life its row of the buildings' table gives for an empty building, and gets a site for its "
	                "builders. It then loses that life again each 1001 turns. A hut with a person in it never loses "
	                "life, and no player counts the loss as a building that it destroyed.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = std::move(neglect),
	});

	// A sown field of the town, which grows in the turn of its town and again in the turn of all fields
	all.push_back({
	    .id = "town.field_crop_grows",
	    .name = "A town's crop that grows twice in its turn",
	    .facet = Facet::Objects,
	    .description = "A Celtic town with a village centre and one wheat field, sown at the start with no crop. Nobody "
	                   "farms it. Best watched at game speed 4.",
	    .expected = "The crop grows on one turn in ten. On that turn it grows two times: one time in the turn of its "
	                "town and one time in the turn of all the fields. Thus it shows and ripens in half the turns of one "
	                "growth a turn.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Centre, k_Hut}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = FieldTypeInfo::Wheat, .offset = k_Hut, .sownCrop = true}},
	});

	// A town finishing a crèche its people then dance round
	std::vector<ObjectSetup> finishing {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[2], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticCreche, .offset = k_NearlyBuiltCreche, .built = k_CrecheBuilt},
	};
	for (size_t i = 0; i < k_MendingCouples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_MendingCouples) * 0.5f)) * k_VillagerSpacing;
		finishing.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
		finishing.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "villagers.new_building_dance",
	    .name = "Villagers dancing round a new building",
	    .facet = Facet::Objects,
	    .description = "A Celtic town with a village centre, a full storage pit, three huts for its four couples and a "
	                   "crèche just south of the middle nearly built, its site open. Best watched at game speed 4.",
	    .expected = "Builders fetch wood and finish the crèche. As it is finished the town's people within the reaction's "
	                "reach come to dance round it in the small or large building dance by how wide it is, "
	                "not impressed by it; one the dance has no room for stands looking at it, impressed. Once the "
	                "reaction's time is over the dancers go back to what they were doing and the dance goes.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_NearlyBuiltCreche}, .distance = 0.6f},
	    .objects = std::move(finishing),
	});

	// Two couples sent to make love, one side by side and one face to face, as a breeder sends a villager
	all.push_back({
	    .id = "villagers.kissing",
	    .name = "Villagers meeting to kiss",
	    .facet = Facet::Objects,
	    .description = "Two grown couples on open land: the man of each is sent to make love with his woman a second in, "
	                   "as a breeder sends one. The first couple stand eight metres apart side by side, the second "
	                   "twelve metres apart facing each other.",
	    .expected = "Each pair walk towards each other to meet halfway, stopping a little apart, turn to face each "
	                "other and kiss, each in their own kiss, then go about their business when their time together is "
	                "up.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-6.0f, -2.0f}, {6.0f, 10.0f}}, .distance = 0.6f},
	    .objects = {{.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, 0.0f}, .mateWith = 1},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {4.0f, 0.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {0.0f, 2.0f}, .yawDegrees = 0.0f, .mateWith = 3},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 14.0f}, .yawDegrees = 180.0f}},
	});

	// Five couples sent to make love from different starts, to see that each pair stands face to face to kiss
	all.push_back({
	    .id = "villagers.kissing_couples",
	    .name = "Couples lining up to kiss",
	    .facet = Facet::Objects,
	    .description = "Five grown couples on open land, twenty metres between couples. The man of each is sent to make love "
	                   "with his woman a second in. Couple 1 stands eight metres apart. In couple 2 the woman carries food. "
	                   "Couple 3 stands one metre apart. In couple 4 the woman walks away before the man calls her. Couple 5 "
	                   "stands six metres apart, the man with his back to the woman.",
	    .expected = "Each pair walk to points a little apart, turn to face each other, and kiss face to face, the woman's "
	                "lean reaching the man, whoever gets there first.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-44.0f, -4.0f}, {44.0f, 16.0f}}, .distance = 0.6f},
	    .objects = {{.type = VillagerInfo::CelticForesterMale, .offset = {-44.0f, 0.0f}, .mateWith = 1},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-36.0f, 0.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-24.0f, 0.0f}, .mateWith = 3},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-16.0f, 0.0f}, .foodHeld = 300},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-4.0f, 0.0f}, .mateWith = 5},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-3.0f, 0.0f}},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {16.0f, 0.0f}, .mateWith = 7},
	                {.type = VillagerInfo::CelticHousewifeFemale,
	                 .offset = {20.0f, 0.0f},
	                 .walkTo = {{20.0f, 14.0f}},
	                 .walkAfterSeconds = 0.2f},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {36.0f, 0.0f}, .yawDegrees = 180.0f, .mateWith = 9},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {36.0f, 6.0f}}},
	});

	// A fed town with a working crèche at night: each couple goes home, and the woman of each falls pregnant at bed time
	std::vector<ObjectSetup> breeding {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticCreche, .offset = k_NearlyBuiltCreche},
	};
	constexpr size_t k_FirstBreedingHut = 3;
	for (const auto& place : k_PlannedHuts)
	{
		breeding.push_back({.type = AbodeInfo::CelticHut, .offset = place, .yawDegrees = 180.0f});
	}
	for (size_t i = 0; i < k_PlannedHuts.size(); ++i)
	{
		const auto hut = k_FirstBreedingHut + i;
		const auto place = k_PlannedHuts.at(i);
		breeding.push_back({.type = VillagerInfo::CelticForesterMale,
		                    .offset = place + glm::vec2 {-2.0f, 15.0f},
		                    .joinTown = true,
		                    .homeIn = hut});
		breeding.push_back({.type = VillagerInfo::CelticHousewifeFemale,
		                    .offset = place + glm::vec2 {2.0f, 15.0f},
		                    .joinTown = true,
		                    .homeIn = hut});
	}
	all.push_back({
	    .id = "villagers.bedtime_breeding",
	    .name = "Couples making children at bed time",
	    .facet = Facet::Objects,
	    .description = "A Celtic town at night with a village centre, a full storage pit, a working crèche and three "
	                   "huts. A couple of the town stands outside each hut, which is their home. The town has food and "
	                   "room for children, so it wants children past the point that makes its villagers act. The clock "
	                   "runs. Best watched at game speed 4 with the villagers' state labels on.",
	    .expected = "The town wants sleep most, so each couple goes into its hut. At the first bed time of the stay, with "
	                "the man at home, the woman falls pregnant (the P: marker shows). A pregnant woman stays in, and her "
	                "pregnancy runs out about five times faster at home. Then she comes out and gives birth beside the "
	                "hut, with a baby's cry. The child, a year old, follows her and lives in her hut.",
	    .environment = {.hour = 22.0f, .dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_PlannedHuts.front(), k_PlannedHuts.back(), k_Pit}, .distance = 0.6f},
	    .objects = std::move(breeding),
	    .checks = {{.label = "the first woman sleeps at home",
	                .quantity = checks::Quantity::VillagerAsleepAtHome,
	                .index = k_FirstBreedingHut + k_PlannedHuts.size() + 1,
	                .byTurn = 1000,
	                .atLeast = 1.0},
	               {.label = "the first woman is pregnant",
	                .quantity = checks::Quantity::VillagerPregnant,
	                .index = k_FirstBreedingHut + k_PlannedHuts.size() + 1,
	                .byTurn = 1000,
	                .atLeast = 1.0},
	               {.label = "a child shows",
	                .quantity = checks::Quantity::Entities,
	                .kind = "villagers",
	                .byTurn = 2500,
	                .atLeast = 7.0}},
	});

	// A town's people come across a creature standing still on the edge of their village
	all.push_back({
	    .id = "villagers.creature_curious",
	    .name = "Villagers inspecting a creature",
	    .facet = Facet::Objects,
	    .description = "A hut of the player's town north of the middle with six of its people about it, and the player's "
	                   "tiger standing still, its mind paused, thirty metres to the east.",
	    .expected = "The town has never seen the creature, so it is curious: the villagers within reach take up its "
	                "reaction, each giving the town belief in the player (the town's one-off belief for seeing a creature, "
	                "by the tiger's size and distance, less each time as the town tires of it), and stand looking at it from "
	                "where they are for a second and a half to four and a half, "
	                "then walk to twenty metres from it and look again for one and a half to eight and a half seconds, "
	                "and if there is time step to twelve metres, then four. Fifteen seconds after the town first noticed it, "
	                "with the creature doing "
	                "nothing, the town grows indifferent and they all go back to what they were doing.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {35.0f, 55.0f}}, .distance = 0.7f},
	    .creatures = {{.label = "watched",
	                   .species = CreatureType::Tiger,
	                   .offset = {30.0f, 40.0f},
	                   .facingDegrees = 270.0f,
	                   .owner = PlayerNames::PLAYER_ONE,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true,
	                   .pauseMind = true}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-10.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-2.0f, 34.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, 46.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 30.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {-14.0f, 50.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-18.0f, 34.0f}, .joinTown = true}},
	});

	// An evil creature does a fart in a village. The villagers that are very near to it faint
	all.push_back({
	    .id = "villagers.creature_fart",
	    .name = "Villagers fainting from a creature's stink",
	    .facet = Facet::Objects,
	    .description = "A hut of the player's town with six of its people about it, three of them standing right at an "
	                   "evil tiger's feet, and the tiger, facing west, told to break wind every so often.",
	    .expected = "The tiger squats as for a poo. All through the squat's loop, every fifth game turn, a cloud of "
	                "grey dust blows out behind it and a white smoke starts afresh at its groin, at the base of its tail. "
	                "When the fart stops, the smoke stops at once. No lump is dropped. The tiger looking evil, each burst "
	                "makes a fainting "
	                "reaction, which starts a metre wide and grows only slowly, so only the villagers right at its feet "
	                "faint: they stop where they are (no clip of their own shows it) until the reaction's time is up, "
	                "then go back to what they were doing. Those further off don't faint.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 25.0f}, {15.0f, 55.0f}}, .distance = 0.7f},
	    .creatures = {{.label = "evil",
	                   .species = CreatureType::Tiger,
	                   .offset = {0.0f, 40.0f},
	                   .facingDegrees = 270.0f,
	                   .owner = PlayerNames::PLAYER_ONE,
	                   .alignment = -1.0f,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.9f, .life = 1.0f},
	                   .hold = true}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-10.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {0.4f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-0.4f, 40.3f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 39.6f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 30.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {-14.0f, 50.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-18.0f, 34.0f}, .joinTown = true}},
	    .commands = {{.kind = Command::Kind::Fart, .creature = 0, .delaySeconds = 1.0f},
	                 {.kind = Command::Kind::Fart, .creature = 0, .delaySeconds = 20.0f, .waitUntilFree = true}},
	    .repeatFrom = 1,
	});

	// A creature that needs to poo, near a village. It chooses a thing to poo by
	all.push_back({
	    .id = "needs.poo_by_village",
	    .name = "Pooing by a village",
	    .facet = Facet::Needs,
	    .description = "A tiger full of poo, its desire to go as strong as it gets, 30 m east of a hut of the player's "
	                   "town with four of its people, two trees and a rock about it.",
	    .expected = "The tiger squats for a poo or for a fart. A third of the time it shows it needs a poo first. For a "
	                "fart it does the steps of a poo by itself, so it does not walk and does not turn. In a poo, all "
	                "through the squat's loop, every fifth game turn, a lump of poo comes out at its rear and is thrown "
	                "back along the ground, and its desire to poo is held back for a minute.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 25.0f}, {35.0f, 55.0f}}, .distance = 0.7f},
	    .creatures = {{.species = CreatureType::Tiger,
	                   .offset = {30.0f, 40.0f},
	                   .facingDegrees = 90.0f,
	                   .owner = PlayerNames::PLAYER_ONE,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.95f, .life = 1.0f},
	                   .desires = {{.desire = Desire::Poo, .fraction = 1.0f}}}},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-10.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-2.0f, 34.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, 46.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 30.0f}, .joinTown = true},
	                {.type = TreeInfo::Oak, .offset = {10.0f, 60.0f}},
	                {.type = TreeInfo::Beech, .offset = {14.0f, 22.0f}},
	                {.type = MobileStaticInfo::Rock, .offset = {20.0f, 48.0f}}},
	});

	// A small and a large creature told to poo. The lumps come out during the squat
	all.push_back({
	    .id = "needs.poo_lumps",
	    .name = "Lumps of poo",
	    .facet = Facet::Needs,
	    .description = "Two tigers facing east, 60 m apart: a small one (size 0.5) and a large one (size 2). Their bowels "
	                   "stay empty, so they do not choose to poo or fart. Each is told to poo every so often. The distance "
	                   "keeps the lumps of one tiger away from the other tiger.",
	    .expected = "A third of the time a tiger shows it needs a poo first. Then it squats for 4 seconds of game time. "
	                "All through the squat's loop, every fifth game turn (each half second at normal speed), a lump of "
	                "poo comes out at its rear and is thrown back along the ground, so a short row of lumps lies behind "
	                "it. The frame rate has no effect on the count. The large tiger plays its clips more slowly, so its "
	                "loop starts later and it drops fewer lumps. Each lump is 1.5 times the tiger's size.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 20.0f}, {25.0f, 110.0f}}, .distance = 0.7f},
	    .creatures = {{.label = "small",
	                   .species = CreatureType::Tiger,
	                   .offset = {0.0f, 30.0f},
	                   .facingDegrees = 90.0f,
	                   .size = 0.5f,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true},
	                  {.label = "large",
	                   .species = CreatureType::Tiger,
	                   .offset = {0.0f, 90.0f},
	                   .facingDegrees = 90.0f,
	                   .size = 2.0f,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true}},
	    .commands = {{.kind = Command::Kind::Poo, .creature = 0, .delaySeconds = 1.0f},
	                 {.kind = Command::Kind::Poo, .creature = 1, .delaySeconds = 0.0f},
	                 {.kind = Command::Kind::Poo, .creature = 0, .delaySeconds = 20.0f, .waitUntilFree = true},
	                 {.kind = Command::Kind::Poo, .creature = 1, .delaySeconds = 0.0f, .waitUntilFree = true}},
	    .repeatFrom = 2,
	});

	// A creature catches the lump of poo of another creature. The catch stops its own squat
	all.push_back({
	    .id = "needs.poo_lump_caught",
	    .name = "Catching a lump of poo",
	    .facet = Facet::Needs,
	    .description = "A small tiger (size 0.5) and a large tiger (size 2) 8 m behind it. Their bowels stay empty. Each is "
	                   "told to poo every so often, the small tiger first.",
	    .expected = "The small tiger squats for its poo, and the large tiger squats a moment later. The lumps of poo of the "
	                "small tiger fly back at the large tiger. When a lump comes near enough, the large tiger stops its squat "
	                "to catch the lump. The end of its squat plays at two times the usual speed, and it drops no more lumps. "
	                "Then it turns to the lump and catches it if the lump is still in the air. A told poo is not safe from a "
	                "catch.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {25.0f, 55.0f}}, .distance = 0.6f},
	    .creatures = {{.label = "small",
	                   .species = CreatureType::Tiger,
	                   .offset = {0.0f, 40.0f},
	                   .facingDegrees = 90.0f,
	                   .size = 0.5f,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true},
	                  {.label = "large",
	                   .species = CreatureType::Tiger,
	                   .offset = {8.0f, 40.0f},
	                   .facingDegrees = 90.0f,
	                   .size = 2.0f,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true}},
	    .commands = {{.kind = Command::Kind::Poo, .creature = 0, .delaySeconds = 1.0f},
	                 {.kind = Command::Kind::Poo, .creature = 1, .delaySeconds = 0.5f},
	                 {.kind = Command::Kind::Poo, .creature = 0, .delaySeconds = 20.0f, .waitUntilFree = true},
	                 {.kind = Command::Kind::Poo, .creature = 1, .delaySeconds = 0.5f, .waitUntilFree = true}},
	    .repeatFrom = 2,
	});

	// The same village, set to respect or to fear a creature standing near it
	const auto creatureFeeling = [&all](std::string_view id, std::string_view name, PlayerNames owner,
	                                    ecs::creature_attitude::Attitude feeling, bool thinks, std::string_view description,
	                                    std::string_view expected) {
		all.push_back({
		    .id = id,
		    .name = name,
		    .facet = Facet::Objects,
		    .description = description,
		    .expected = expected,
		    .environment = {.dispenserGrid = false},
		    .framing = {.shot = Shot::Overview, .include = {{-15.0f, 25.0f}, {35.0f, 55.0f}}, .distance = 0.7f},
		    .creatures = {{.label = "watched",
		                   .species = CreatureType::Tiger,
		                   .offset = {30.0f, 40.0f},
		                   .facingDegrees = 270.0f,
		                   .owner = owner,
		                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
		                   .hold = true,
		                   .pauseMind = !thinks}},
		    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-10.0f, 40.0f}},
		                {.type = VillagerInfo::CelticFarmerMale, .offset = {-2.0f, 34.0f}, .joinTown = true},
		                {.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, 46.0f}, .joinTown = true},
		                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 40.0f}, .joinTown = true},
		                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 30.0f}, .joinTown = true},
		                {.type = VillagerInfo::CelticFishermanMale, .offset = {-14.0f, 50.0f}, .joinTown = true},
		                {.type = VillagerInfo::CelticFarmerMale, .offset = {-18.0f, 34.0f}, .joinTown = true}},
		    .townFeelingAboutCreatures = feeling,
		});
	};
	creatureFeeling(
	    "villagers.creature_respect", "Villagers bowing to a creature", PlayerNames::PLAYER_TWO,
	    ecs::creature_attitude::Attitude::Respect, false,
	    "The village of six by its hut, with another player's tiger standing still thirty metres to the east. The town "
	    "respects the tiger from the start, as if it had just done something kind.",
	    "The villagers within reach take up the tiger's reaction and, respecting it, walk towards it, turn quickly to face "
	    "it and bow for four seconds, turning to face it again if it moves round them, then go back to what they were "
	    "doing. Ten seconds after the start the town's respect lapses into indifference and no one takes the reaction "
	    "up again.");
	creatureFeeling("villagers.creature_fear", "Villagers running from a creature", PlayerNames::PLAYER_ONE,
	                ecs::creature_attitude::Attitude::Fear, true,
	                "The village of six by its hut, with the player's tiger thirty metres to the east, left to its own "
	                "mind. The town fears the tiger from the start, as if it had just thrown something.",
	                "The villagers within reach take up the tiger's reaction and, frightened, run from it: while the tiger "
	                "means to act on something each sets off now and then (one turn in ten) at half its fleeing speed "
	                "to a point straight away from it, 1.2 times the reaction's reach off; with the tiger meaning nothing "
	                "they stand. Thirty seconds after the tiger last frightened the town its fear lapses into "
	                "indifference and they go back to what they were doing.");
	creatureFeeling("villagers.creature_curious_look", "Villagers looking at a creature", PlayerNames::PLAYER_TWO,
	                ecs::creature_attitude::Attitude::Curious, false,
	                "The village of six by its hut, with another player's tiger standing still thirty metres to the east. "
	                "The town is curious about the tiger.",
	                "The villagers within reach take up the tiger's reaction and, curious, look at it for a short time. "
	                "Then each walks closer to it, stops and looks again, and does this again until it is near the tiger. "
	                "A villager walks only while it moves, and stands while it looks. Then it goes back to what it was "
	                "doing.");

	// A town with no centre won over by the player
	all.push_back({
	    .id = "villagers.town_celebration",
	    .name = "Villagers of a town with no centre won over",
	    .facet = Facet::Objects,
	    .description = "A neutral village of six by its hut, with no village centre. The town believes in the player so "
	                   "much from the start that the player wins it at its first turn of belief.",
	    .expected = "As the player wins the town, fireworks and the player's symbols rise from the town, and the town makes "
	                "its celebration. The villagers within reach take it up and turn to look at the town until their time "
	                "with it ends, then go back to what they were doing. The town's dance is made about the town (the "
	                "inspector's game entities show one Dance with no owner), but no villager joins it, as in the game.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-25.0f, 25.0f}, {10.0f, 55.0f}}, .distance = 0.7f},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = {-10.0f, 40.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-2.0f, 34.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-4.0f, 46.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 30.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {-14.0f, 50.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-18.0f, 34.0f}, .joinTown = true}},
	    .townBeliefInPlayer = 1000.0f,
	    .townOwner = PlayerNames::NEUTRAL,
	});

	// Animals near a creature
	all.push_back({
	    .id = "animals.flee_creature",
	    .name = "Animals running from a creature",
	    .facet = Facet::Objects,
	    .description = "Four sheep and two cows grazing round the middle, and the player's tiger standing still, its mind "
	                   "paused, twenty metres to the east.",
	    .expected = "The animals within the creature's reaction reach take it up as their table says and run from the "
	                "tiger, as they run from a thing to flee, then go back to grazing once they are far enough away and "
	                "their time with it is up.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-25.0f, 25.0f}, {35.0f, 55.0f}}, .distance = 0.7f},
	    .creatures = {{.label = "watched",
	                   .species = CreatureType::Tiger,
	                   .offset = {20.0f, 40.0f},
	                   .facingDegrees = 270.0f,
	                   .owner = PlayerNames::PLAYER_ONE,
	                   .needs = {.energy = 1.0f, .exhaustion = 0.0f, .dehydration = 0.0f, .poo = 0.0f, .life = 1.0f},
	                   .hold = true,
	                   .pauseMind = true}},
	    .objects = {{.type = AnimalInfo::Sheep, .offset = {-2.0f, 36.0f}},
	                {.type = AnimalInfo::Sheep, .offset = {-4.0f, 44.0f}},
	                {.type = AnimalInfo::Sheep, .offset = {2.0f, 40.0f}},
	                {.type = AnimalInfo::Sheep, .offset = {-8.0f, 38.0f}},
	                {.type = AnimalInfo::Cow, .offset = {-12.0f, 46.0f}},
	                {.type = AnimalInfo::Cow, .offset = {-14.0f, 34.0f}}},
	});

	// A burning cart near a town's people, taken up in the hand
	all.push_back({
	    .id = "villagers.burning_in_hand",
	    .name = "Villagers running from a burning thing in the hand",
	    .facet = Facet::Objects,
	    .description = "A hut of the player's town north of the middle with six of its people about it, and a cart burning "
	                   "a hundred metres south of them, too far off for its fire to alarm them. A second in, the hand, held "
	                   "still over the village, takes the burning cart up.",
	    .expected = "Taken into the hand, the cart's fire stops making its fire reaction and makes a burning thing in "
	                "the hand's reaction instead: the villagers no further from it than the "
	                "reaction's least running distance (or any in reach while it moves at 3 metres a second or more) run "
	                "straight away from it, then turn to watch it from a safe distance, giving up once it is out of reach.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-20.0f, 25.0f}, {20.0f, 55.0f}}, .distance = 0.7f},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = {-4.0f, -60.0f}, .alight = true},
	                {.type = AbodeInfo::CelticHut, .offset = {-10.0f, 46.0f}},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-2.0f, 34.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {-8.0f, 36.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 40.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 30.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {4.0f, 44.0f}, .joinTown = true},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {-12.0f, 32.0f}, .joinTown = true}},
	    .commands = {{.kind = Command::Kind::HandTake, .delaySeconds = 1.0f, .object = 0}},
	    .hand = HandHold {.offset = {-4.0f, 38.0f}, .height = 6.0f},
	});

	// Villagers near and far from a thing that came to rest, each watching it for its own time
	all.push_back({
	    .id = "villagers.reaction_by_distance",
	    .name = "Villagers watching a thing near and far",
	    .facet = Facet::Objects,
	    .description = "A cart in the middle of open land makes a reaction to look at it, of the kind a miracle makes to "
	                   "be looked at (one that never runs out by itself). Six villagers stand in a line east of it, 2, "
	                   "12, 22, 32, 42 and 52 metres away.",
	    .expected = "Each villager takes the reaction up and turns to watch the cart. How long each keeps watching goes by "
	                "its distance, as the reaction table's row says: the furthest gives up first, about nine seconds in, "
	                "and each nearer one a little later, the nearest last, about twelve seconds in; each soon takes it "
	                "up again and watches for as long again.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-4.0f, -6.0f}, {56.0f, 6.0f}}, .distance = 0.6f},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = {0.0f, 0.0f}, .reaction = Reaction::LookAtSpell},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {2.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {12.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {22.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {32.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {42.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {52.0f, 0.0f}, .yawDegrees = 0.0f}},
	});

	// Villagers that watch a thing which goes from the world
	all.push_back({
	    .id = "villagers.reaction_thing_removed",
	    .name = "Villagers watching a thing that goes",
	    .facet = Facet::Objects,
	    .description = "A cart in the middle of open land makes a reaction to look at it, of the kind a miracle makes. "
	                   "Three villagers stand in a line east of it, 4, 10 and 16 metres away. Six seconds in, the cart "
	                   "goes from the world.",
	    .expected = "Each villager takes the reaction up and turns to watch the cart. When the cart goes, each villager "
	                "does not watch it any more, at once. The villagers have no town, so each starts as a vagrant.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-4.0f, -6.0f}, {20.0f, 6.0f}}, .distance = 0.5f},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = {0.0f, 0.0f}, .reaction = Reaction::LookAtSpell},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {4.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {10.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {16.0f, 0.0f}, .yawDegrees = 0.0f}},
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 6.0f, .object = 0}},
	});

	// Villagers that a pot calls, and the removal of the call as the hand takes the pot
	all.push_back({
	    .id = "villagers.pot_call_removed",
	    .name = "Villagers called by a pot that the hand takes",
	    .facet = Facet::Objects,
	    .description = "A pot of food in the middle of open land calls the living to it, as a pile that the game makes. "
	                   "Three villagers stand in a line east of it, 6, 12 and 18 metres away. Six seconds in, the hand "
	                   "takes the pot.",
	    .expected = "Each villager takes up the call and goes to the pot. When the hand takes the pot, the call is removed "
	                "and all the reactions of the pot end: each villager stops at once and goes back to what it did. The "
	                "inspector shows no reaction of the pot after the take. The villagers have no town, so each starts as "
	                "a vagrant.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-4.0f, -6.0f}, {22.0f, 6.0f}}, .distance = 0.5f},
	    .objects = {{.type = PotInfo::FoodPot, .offset = {0.0f, 0.0f}, .amount = 500, .potCall = true},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {6.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {12.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {18.0f, 0.0f}, .yawDegrees = 0.0f}},
	    .commands = {{.kind = Command::Kind::HandTake, .delaySeconds = 6.0f, .object = 0}},
	});

	// A villager under the control of a script takes up no reaction until the script releases it
	all.push_back({
	    .id = "villagers.script_release_reacts",
	    .name = "A villager that a script releases reacts again",
	    .facet = Facet::Objects,
	    .description = "A cart in the middle of open land makes a reaction to look at it, of the kind a miracle makes. Two "
	                   "villagers stand 6 metres east of it. A script controls the north one. Eight seconds in, the "
	                   "script releases it, as RELEASE_FROM_SCRIPT does.",
	    .expected = "The south villager takes the reaction up and turns to watch the cart. The north villager does not "
	                "watch the cart while the script controls it. When the script releases it, it has no town, so it "
	                "starts as a vagrant. Then it takes the reaction up and turns to watch the cart too.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-4.0f, -8.0f}, {10.0f, 8.0f}}, .distance = 0.5f},
	    .objects =
	        {{.type = MobileObjectInfo::Cart, .offset = {0.0f, 0.0f}, .reaction = Reaction::LookAtSpell},
	         {.type = VillagerInfo::CelticFarmerMale, .offset = {6.0f, -3.0f}, .yawDegrees = 0.0f},
	         {.type = VillagerInfo::CelticForesterMale, .offset = {6.0f, 3.0f}, .yawDegrees = 0.0f, .scriptControlled = true}},
	    .commands = {{.kind = Command::Kind::ScriptRelease, .delaySeconds = 8.0f, .object = 2}},
	});

	// The three things that a villager does when a script releases it
	all.push_back({
	    .id = "villagers.script_release_outcomes",
	    .name = "What a villager does when a script releases it",
	    .facet = Facet::Objects,
	    .description = "A town has a town centre and a hut. A script controls three villagers that stand in a line east of "
	                   "the hut. The north villager belongs to the town. The middle villager has no town. The south "
	                   "villager belongs to the town and has no life. Four seconds in, the script releases all three.",
	    .expected = "Before the release, the three villagers stand still. After the release, the north villager decides "
	                "at once what to do in its town, and goes to sit in the town. The middle villager starts as a vagrant. "
	                "The town is near, so the vagrant joins the town and also goes to sit there. The south villager "
	                "dies, falls and lies dead.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-14.0f, -10.0f}, {14.0f, 10.0f}}, .distance = 0.6f},
	    .objects =
	        {{.type = AbodeInfo::CelticTownCentre, .offset = {-10.0f, 0.0f}},
	         {.type = AbodeInfo::CelticHut, .offset = {0.0f, 0.0f}, .yawDegrees = 90.0f},
	         {.type = VillagerInfo::CelticFarmerMale,
	          .offset = {8.0f, -4.0f},
	          .yawDegrees = 0.0f,
	          .joinTown = true,
	          .scriptControlled = true},
	         {.type = VillagerInfo::CelticForesterMale, .offset = {8.0f, 0.0f}, .yawDegrees = 0.0f, .scriptControlled = true},
	         {.type = VillagerInfo::CelticHousewifeFemale,
	          .offset = {8.0f, 4.0f},
	          .yawDegrees = 0.0f,
	          .joinTown = true,
	          .life = 0.0f,
	          .scriptControlled = true}},
	    .commands = {{.kind = Command::Kind::ScriptRelease, .delaySeconds = 4.0f, .object = 2},
	                 {.kind = Command::Kind::ScriptRelease, .delaySeconds = 0.0f, .object = 3},
	                 {.kind = Command::Kind::ScriptRelease, .delaySeconds = 0.0f, .object = 4}},
	});

	// Villagers watching a thing that the hand then takes up
	all.push_back({
	    .id = "villagers.look_until_taken",
	    .name = "Villagers watching a thing until the hand takes it",
	    .facet = Facet::Objects,
	    .description = "A cart in the middle of open land makes a reaction to look at it, of the kind a thing that came "
	                   "to rest makes. Six villagers stand in a line east of it, 4 to 24 metres away. Three seconds in, "
	                   "the hand, held still above the cart, takes the cart up.",
	    .expected = "Each villager takes the reaction up and turns to watch the cart. When the hand takes the cart up, "
	                "the villagers stop watching it at once and go back to what they were doing, because the table "
	                "says that this kind of reaction ends when the hand holds its thing.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-4.0f, -6.0f}, {28.0f, 6.0f}}, .distance = 0.6f},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = {0.0f, 0.0f}, .reaction = Reaction::LookAtObject},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {4.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {8.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {12.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticFishermanMale, .offset = {16.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticFarmerMale, .offset = {20.0f, 0.0f}, .yawDegrees = 0.0f},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {24.0f, 0.0f}, .yawDegrees = 0.0f}},
	    .commands = {{.kind = Command::Kind::HandTake, .delaySeconds = 3.0f, .object = 0}},
	    .hand = HandHold {.offset = {0.0f, 0.0f}, .height = 6.0f},
	});

	// A town called to gather when its storage pit burns
	std::vector<ObjectSetup> emergency {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[2], .yawDegrees = 180.0f},
	};
	for (size_t i = 0; i < k_EmergencyCouples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_EmergencyCouples) * 0.5f)) * k_VillagerSpacing;
		const size_t hut = k_FirstEmergencyHut + i;
		emergency.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true, .homeIn = hut});
		emergency.push_back(
		    {.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true, .homeIn = hut});
	}
	all.push_back({
	    .id = "town.emergency",
	    .name = "A town called to gather when its storage pit burns",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre, a full storage pit and three huts, one "
	                   "couple in each hut. Four seconds in, a fireball hits the storage pit.",
	    .expected = "As the pit catches fire, the town is in an emergency. Each villager that is about runs to a ring "
	                "round the gathering place of the town and stands there with the clip of the emergency. One time in "
	                "twelve a villager goes home, and the others go to a new place on the ring. The worship share of "
	                "the town is 0 while the emergency lasts (the inspector's Town worshipShare). The emergency lasts "
	                "for the table's number of turns after the fire stops, then the villagers go back to what they did.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Centre, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = std::move(emergency),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = k_Pit,
	                  .handOffset = k_Pit - glm::vec2(0.0f, 10.0f),
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 4.0f}},
	});

	// A creature seeing a thing crushed in front of it and another behind it
	all.push_back({
	    .id = "creatures.reaction_examine",
	    .name = "A creature looking at a thing crushed",
	    .facet = Facet::Objects,
	    .description = "A creature stands facing south, towards the camera. A cart 20 metres in front of it makes the "
	                   "reaction of a thing crushed by the player; a second cart 20 metres behind it makes the same "
	                   "reaction.",
	    .expected = "The creature drops what it was doing and goes to look at the cart in front of it, which it sees; the "
	                "one behind it, out of its sight, it takes no notice of. For a minute after it takes no notice of "
	                "another thing crushed.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {35.0f, 12.0f, -10.0f}, .look = {0.0f, 6.0f, -10.0f}},
	    .creatures = {{.offset = {0.0f, 0.0f}, .facingDegrees = 0.0f}},
	    .objects = {{.type = MobileObjectInfo::Cart, .offset = {0.0f, -20.0f}, .reaction = Reaction::ReactToObjectCrushed},
	                {.type = MobileObjectInfo::Cart, .offset = {0.0f, 20.0f}, .reaction = Reaction::ReactToObjectCrushed}},
	});

	// Two creatures meeting
	all.push_back({
	    .id = "creatures.inspect_creature",
	    .name = "A creature meeting another creature",
	    .facet = Facet::Objects,
	    .description = "The player's tiger stands facing south, towards the camera; another player's cow stands 40 metres "
	                   "south of it, facing north.",
	    .expected = "Each creature, as curious about the other as it has learnt to be, drops what it was doing and goes "
	                "up to the other to four times its own height, turns to face it with a curious look and watches it "
	                "for 5 to 15 seconds. For a minute after it takes no further notice of the same creature.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {60.0f, 25.0f, -20.0f}, .look = {0.0f, 6.0f, -20.0f}},
	    .creatures = {{.offset = {0.0f, 0.0f}, .facingDegrees = 0.0f},
	                  {.species = CreatureType::Cow,
	                   .offset = {0.0f, -40.0f},
	                   .facingDegrees = 180.0f,
	                   .owner = PlayerNames::PLAYER_TWO}},
	});

	// A barrel thrown past a creature
	all.push_back({
	    .id = "creatures.look_at_flying",
	    .name = "A creature watching a thing thrown past it",
	    .facet = Facet::Objects,
	    .description = "The player's tiger stands facing south, towards the camera. Three seconds in, the player's hand "
	                   "throws a barrel from 20 metres to its left, 12 metres in front of it, across its view.",
	    .expected = "As the barrel flies, the tiger drops what it was doing; half the time it points at it two seconds, "
	                "amazed, its head following the barrel; then it watches it, amazed, while it is still in the air, "
	                "for no more than four seconds. It takes no notice of another thing thrown for a minute and a half.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 18.0f, -55.0f}, .look = {0.0f, 6.0f, -6.0f}},
	    .creatures = {{.offset = {0.0f, 0.0f}, .facingDegrees = 0.0f}},
	    .objects = {{.type = MobileObjectInfo::EgyptBarrel, .offset = {-20.0f, -12.0f}}},
	    .throws = {{.object = 0, .height = 4.0f, .velocity = {10.0f, 10.0f, 0.0f}, .delaySeconds = 3.0f}},
	});

	// A tiger and a barrel thrown past it, with a row of villagers behind
	all.push_back({
	    .id = "villagers.watch_flying_turns",
	    .name = "Villagers that turn to look at a tiger and a thrown thing",
	    .facet = Facet::Objects,
	    .description = "The player's tiger stands still, facing south, with its mind paused. Six villagers with no town stand "
	                   "in a row 20 metres north "
	                   "of it. Three seconds in, the player's hand throws a barrel from 20 metres to the "
	                   "tiger's left, 12 metres in front of it, across its view.",
	    .expected = "The villagers turn to look at the tiger and at the barrel. Each turn is a step of one sixteenth of "
	                "a circle or less, and a villager stops when it faces the thing it looks at. No villager turns the "
	                "wrong way or spins.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 9.0f, 36.0f}, .look = {0.0f, 1.0f, 12.0f}},
	    .creatures = {{.offset = {0.0f, 0.0f}, .facingDegrees = 0.0f, .pauseMind = true}},
	    .objects = {{.type = MobileObjectInfo::EgyptBarrel, .offset = {-20.0f, -12.0f}},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-10.0f, 20.0f}},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-6.0f, 20.0f}},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {-2.0f, 20.0f}},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {2.0f, 20.0f}},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {6.0f, 20.0f}},
	                {.type = VillagerInfo::CelticHousewifeFemale, .offset = {10.0f, 20.0f}}},
	    .throws = {{.object = 0, .height = 4.0f, .velocity = {10.0f, 10.0f, 0.0f}, .delaySeconds = 3.0f}},
	});

	// A town whose store has run out of food, with fields to farm
	std::vector<ObjectSetup> hungry {
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = 0, .storedWood = k_PitStock},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[2], .yawDegrees = 180.0f},
	};
	for (const auto& place : k_Fields)
	{
		hungry.push_back({.type = FieldTypeInfo::Wheat, .offset = place});
	}
	for (size_t i = 0; i < k_MendingCouples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_MendingCouples) * 0.5f)) * k_VillagerSpacing;
		hungry.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
		hungry.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "town.food_jobs",
	    .name = "A town out of food, with fields",
	    .facet = Facet::Objects,
	    .description = "A Celtic town with a village centre, three huts for its four couples, a storage "
	                   "pit with no food in it (wood plenty) and two bare wheat fields to the east. Best watched at game "
	                   "speed 4.",
	    .expected = "The town wants food. Its villagers deciding what to do are offered to its desires, the most wanted "
	                "first, and take up farming the fields, sowing them, then harvesting and carrying the food to the "
	                "pit.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_Fields[1]}, .distance = 0.6f},
	    .objects = hungry,
	});
	// The same town with ripe fields, so that its farmers dig up the crop at once
	std::vector<ObjectSetup> ripe = hungry;
	for (auto& object : ripe)
	{
		if (std::holds_alternative<FieldTypeInfo>(object.type))
		{
			object.ripeCrop = true;
		}
	}
	all.push_back({
	    .id = "town.food_jobs_ripe",
	    .name = "A town out of food, with ripe fields",
	    .facet = Facet::Objects,
	    .description = "The town of town.food_jobs, but its two wheat fields to the east are ripe.",
	    .expected = "The town wants food. Its villagers take up farming the fields. A farmer at a ripe field digs up the "
	                "crop: it bends and swings its arms in the dig clip, then carries the food to the pit.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_Fields[1]}, .distance = 0.6f},
	    .objects = std::move(ripe),
	});
	// A town whose one person dies
	all.push_back({
	    .id = "town.empty_after_last_death",
	    .name = "A town that its last person leaves",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's, believing 1 in the player, with a village centre, a storage "
	                   "pit and one hut, and one villager of the town, nearly dead, in front of the hut. Three "
	                   "seconds in, a fireball hits the villager.",
	    .expected = "The villager dies, and the town has nobody left: its emptyTownTimer in the inspector's Town is 50. "
	                "It goes down by one each town turn. At 0 the town becomes empty: it believes in every player what "
	                "it keeps for the neutral player, and it goes back to the neutral player (owner NEUTRAL), so it is "
	                "no longer the player's town.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Centre, k_Hut}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit},
	                {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticForesterMale,
	                 .offset = k_Hut - glm::vec2(0.0f, 10.0f),
	                 .joinTown = true,
	                 .homeIn = 2,
	                 .life = 0.02f}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = k_Hut - glm::vec2(0.0f, 10.0f),
	                  .handOffset = k_Hut - glm::vec2(0.0f, 20.0f),
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 3.0f}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A town whose last person dies, with an empty hut and a house site
	all.push_back({
	    .id = "town.empty_houses_and_site",
	    .name = "The houses and the house site of a town that dies out",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's, believing 1 in the player, with a village centre, a storage "
	                   "pit, a built hut with its neglect time nearly gone, a hut site three tenths built and one "
	                   "villager of the town, nearly dead. Three seconds in, a fireball hits the villager. Best watched "
	                   "at game speed 4.",
	    .expected = "The villager dies and the town becomes empty 50 town turns later. Its buildings stay. The empty hut "
	                "loses the small life of an empty building after a few turns, gets a site for repair and then loses "
	                "that life again each 1001 turns. The hut site stays as it is, because no builder comes and nothing "
	                "makes it lose life.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Centre, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit},
	                {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f, .neglect = k_NearlyNeglected},
	                {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f, .built = 0.3f},
	                {.type = VillagerInfo::CelticForesterMale,
	                 .offset = k_Hut - glm::vec2(0.0f, 10.0f),
	                 .joinTown = true,
	                 .life = 0.02f}},
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = k_Hut - glm::vec2(0.0f, 10.0f),
	                  .handOffset = k_Hut - glm::vec2(0.0f, 20.0f),
	                  .handHeight = 6.0f,
	                  .throwVelocity = {0.0f, 0.0f, 8.0f},
	                  .delaySeconds = 3.0f}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A town whose only building goes, with no plan to build it again
	all.push_back({
	    .id = "town.removed_with_last_building",
	    .name = "A town that goes with its last building",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's, believing 1 in the player, with one hut that a scaffold made, so "
	                   "the town does not plan it again. The town has no other building, no plan and nobody. Three "
	                   "seconds in, the hut goes from the world.",
	    .expected = "The hut goes and the town goes from the game at the same moment: the inspector lists no Town, and "
	                "the player's influence ring round the town goes. Compare town.stays_with_planned_building.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Hut, k_Centre, k_Pit}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f, .notPlannedAgain = true}},
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 0}},
	    .townBeliefInPlayer = 1.0f,
	});
	// The same town, whose hut its town plans again
	all.push_back({
	    .id = "town.stays_with_planned_building",
	    .name = "A town that plans its last building again",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's, believing 1 in the player, with one hut and nothing else: no "
	                   "other building, no plan and nobody. Three seconds in, the hut goes from the world.",
	    .expected = "The hut goes and the town plans it again where it stood, so the town stays: the inspector lists "
	                "the Town with one entry in planned, and the player's influence ring round the town stays.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Hut, k_Centre, k_Pit}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f}},
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 0}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A town that plans its lost miracle dispenser again and rebuilds it, as it does a house
	std::vector<ObjectSetup> dispenserTown {
	    {.type = AbodeInfo::CelticSpellDispenser, .offset = k_PlannedHuts[1], .yawDegrees = 180.0f},
	    {.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	    {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = k_PitStock, .storedWood = k_DispenserPitWood},
	    {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	};
	for (size_t i = 0; i < k_MendingCouples; ++i)
	{
		const float x = (static_cast<float>(i) - (static_cast<float>(k_MendingCouples) * 0.5f)) * k_VillagerSpacing;
		dispenserTown.push_back({.type = VillagerInfo::CelticForesterMale, .offset = {x, 20.0f}, .joinTown = true});
		dispenserTown.push_back({.type = VillagerInfo::CelticHousewifeFemale, .offset = {x, 17.0f}, .joinTown = true});
	}
	all.push_back({
	    .id = "town.dispenser_planned_again",
	    .name = "A town that rebuilds the miracle dispenser it lost",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre, a full storage pit, a hut, four couples and "
	                   "a miracle dispenser that holds no miracle. Three seconds in, the dispenser goes from the world. "
	                   "Best watched at game speed 4.",
	    .expected = "The town plans the dispenser again where it stood: the inspector lists the Town with one entry in "
	                "planned. At a later town turn the town puts it up for mending: a site appears there with nothing "
	                "built and no swirl. Builders fetch wood from the pit and raise it. The swirl shows when the "
	                "first part of the dispenser stands. The new dispenser holds no miracle and floats no globe.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_PlannedHuts[1]}, .distance = 0.6f},
	    .objects = dispenserTown,
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 0}},
	    .townBeliefInPlayer = 1.0f,
	});
	// The same town, with a dispenser that holds a miracle and is on
	auto miracleTown = dispenserTown;
	miracleTown.front().dispenserMiracle = MagicType::Heal;
	all.push_back({
	    .id = "town.dispenser_with_miracle_planned_again",
	    .name = "A town that rebuilds the dispenser of a miracle",
	    .facet = Facet::Objects,
	    .description = "The town of town.dispenser_planned_again, with a dispenser that holds the heal miracle and floats "
	                   "its globe. Three seconds in, the dispenser goes from the world. Best watched at game speed 4.",
	    .expected = "The dispenser goes and its globe stays. In the base game, the new dispenser holds no miracle and "
	                "never makes a globe. In Creature Isle, the new dispenser holds the heal miracle: a new globe comes "
	                "at the moment that its site appears, with nothing built.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_PlannedHuts[1]}, .distance = 0.6f},
	    .objects = std::move(miracleTown),
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 0}},
	    .townBeliefInPlayer = 1.0f,
	});
	all.push_back({
	    .id = "editor.delete_town_dispenser",
	    .name = "The editor deletes the miracle dispenser of a town",
	    .facet = Facet::Editor,
	    .description = "The town of town.dispenser_planned_again. Open the editor (F10), pick the miracle dispenser and "
	                   "push Delete. Best watched at game speed 4.",
	    .expected = "The dispenser goes with its swirl, and the town plans it again where it stood: the inspector lists "
	                "the Town with one entry in planned. Later the town builds a new dispenser there. Before, the town "
	                "did not plan the dispenser again, and the things round it stayed.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Pit, k_Hut, k_PlannedHuts[1]}, .distance = 0.6f},
	    .objects = std::move(dispenserTown),
	    .townBeliefInPlayer = 1.0f,
	});
	// A town whose only building is a dispenser that a scaffold made, so that the town does not plan it again
	all.push_back({
	    .id = "town.removed_with_last_dispenser",
	    .name = "A town that goes with its last dispenser",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's, believing 1 in the player, with one miracle dispenser that a "
	                   "scaffold made, so the town does not plan it again. The town has no other building, no plan and "
	                   "nobody. Three seconds in, the dispenser goes from the world.",
	    .expected = "The dispenser goes and the town goes from the game at the same moment: the inspector lists no "
	                "Town. Compare town.removed_with_last_building.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Hut, k_Centre, k_Pit}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticSpellDispenser, .offset = k_Hut, .yawDegrees = 180.0f, .notPlannedAgain = true}},
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 0}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A child of the town about to grow up
	all.push_back({
	    .id = "villagers.grow_up_dust",
	    .name = "A child growing up in a puff of dust",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre and a storage pit, and one girl of the town "
	                   "aged 12, with no home, in front of the pit. Best watched at game speed 4.",
	    .expected = "About 1500 turns in (150 seconds at game speed 1), the girl grows up. She takes on the grown up "
	                "housewife's model as she goes on from the change, and a small puff of brown dust goes up half her "
	                "height out in front of her. It fades in about a second and a half.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {-30.0f, 8.0f, 12.0f}, .look = {-30.0f, 1.0f, 22.0f}},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit},
	                {.type = VillagerInfo::CelticHousewifeFemale,
	                 .offset = k_Pit - glm::vec2(0.0f, 8.0f),
	                 .joinTown = true,
	                 .villagerAge = 12u}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A town with no storage pit and two villagers with homes carrying wood
	all.push_back({
	    .id = "town.home_is_the_store",
	    .name = "Villagers of a town without a storage pit keeping their wood at home",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre and two huts but no storage pit, and two "
	                   "foresters of the town, each with a home in one of the huts and each carrying 300 wood, in "
	                   "front of the huts. Best watched at game speed 4.",
	    .expected = "Each forester decides to take its wood to the store. With no storage pit in the town, the store "
	                "of each forester is its home. Each forester walks to the door of its own hut and leaves all its "
	                "wood there (the inspector's Abode woodAmount rises by 300). The town makes no temporary pile.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Centre, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	                {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticForesterMale,
	                 .offset = {0.0f, 20.0f},
	                 .joinTown = true,
	                 .homeIn = 1,
	                 .woodHeld = 300},
	                {.type = VillagerInfo::CelticForesterMale,
	                 .offset = {4.0f, 20.0f},
	                 .joinTown = true,
	                 .homeIn = 2,
	                 .woodHeld = 300}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A town with no storage pit and two villagers carrying wood
	all.push_back({
	    .id = "town.temporary_wood_pile",
	    .name = "A town without a storage pit keeping its wood in a temporary pile",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre and three huts but no storage pit, and two "
	                   "foresters of the town, each carrying 300 wood, in front of the huts. Best watched at game speed 4.",
	    .expected = "Each forester decides to take its wood to the town's store. With no storage pit the town makes an "
	                "empty pile of magic wood five metres from its gathering place, at a place clear of fixed things "
	                "(the inspector's Town temporaryStores). Each forester walks to the edge of the pile nearest it and "
	                "leaves all its wood there; the pile rises as it fills to 600 wood.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Centre, k_Hut, k_PlannedHuts[0]}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	                {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[0], .yawDegrees = 180.0f},
	                {.type = AbodeInfo::CelticHut, .offset = k_PlannedHuts[2], .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {0.0f, 20.0f}, .joinTown = true, .woodHeld = 300},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {4.0f, 20.0f}, .joinTown = true, .woodHeld = 300}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A town with two storage pits: the newer pit is the main store, and the older pit gets the place when it goes
	all.push_back({
	    .id = "town.main_storage_pit",
	    .name = "A town with two storage pits that uses only its main pit",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre, a hut and two built storage pits, the "
	                   "older one at the left. Two foresters of the town each carry 300 wood. After 20 seconds the "
	                   "newer pit is removed. Best watched at game speed 4.",
	    .expected = "The newer pit is the main store (the inspector's Town storagePit), as it started to work last. "
	                "Both foresters take their wood to the newer pit, and the desire flags stand at it. When the newer "
	                "pit goes, the older pit becomes the main store, as no newer civic building of the town works. "
	                "The town makes no temporary pile.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Centre, k_Pit, k_Hut}, .distance = 0.6f},
	    .objects = {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	                {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit},
	                {.type = AbodeInfo::CelticStoragePit, .offset = k_PlannedHuts[2]},
	                {.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {0.0f, 20.0f}, .joinTown = true, .woodHeld = 300},
	                {.type = VillagerInfo::CelticForesterMale, .offset = {4.0f, 20.0f}, .joinTown = true, .woodHeld = 300}},
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 20.0f, .object = 2}},
	    .townBeliefInPlayer = 1.0f,
	});
	// A hut that gets all of its built amount but is not finished
	all.push_back({
	    .id = "town.hut_all_built_not_finished",
	    .name = "A hut with all of its built amount that is not finished",
	    .facet = Facet::Objects,
	    .description = "A Celtic hut of no town that is half built stands alone, with no builders. After three seconds "
	                   "the hut gets all of its built amount, but it is not finished. The inspector makes the same "
	                   "state when it sets the built amount (BuildProgress built).",
	    .expected = "At first the hut shows only up to half of its height. After three seconds the whole hut shows, as "
	                "the game draws a building going up with all of it built. The hut keeps its built amount "
	                "(the inspector's BuildProgress built is 1).",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Hut}, .distance = 0.12f},
	    .objects = {{.type = AbodeInfo::CelticHut, .offset = k_Hut, .yawDegrees = 180.0f, .built = k_HutHalfBuilt}},
	    .commands = {{.kind = Command::Kind::FillBuiltAmount, .delaySeconds = 3.0f, .object = 0}},
	});
	// The hand gives food and wood to a storage pit that goes up
	all.push_back({
	    .id = "town.storage_pit_going_up_takes_food",
	    .name = "The hand gives food and wood to a storage pit that goes up",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a village centre and a storage pit that is half built, with "
	                   "no builders. Two piles lie beside the pit: 5000 food and 300 wood. The hand takes the food "
	                   "and uses it on the pit. Then the hand takes the wood and uses it on the pit.",
	    .expected = "The pit takes the 5000 food into its food pile, which comes up from the ground. Its store holds "
	                "5000 food. The 300 wood goes onto the wood pile of the site, for the builders, and not into the store "
	                "of the pit. Both piles in the hand go.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_Centre, k_Pit}, .distance = 0.4f},
	    .objects =
	        {{.type = AbodeInfo::CelticTownCentre, .offset = k_Centre},
	         {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = 0, .storedWood = 0, .built = k_HutHalfBuilt},
	         {.type = PotInfo::HandFood, .offset = k_Pit + glm::vec2(20.0f, -10.0f), .amount = 5000},
	         {.type = PotInfo::HandWood, .offset = k_Pit + glm::vec2(25.0f, -10.0f), .amount = 300}},
	    .commands = {{.kind = Command::Kind::HandTake, .delaySeconds = 2.0f, .object = 2},
	                 {.kind = Command::Kind::HandApply, .delaySeconds = 3.0f, .object = 1},
	                 {.kind = Command::Kind::HandTake, .delaySeconds = 5.0f, .object = 3},
	                 {.kind = Command::Kind::HandApply, .delaySeconds = 6.0f, .object = 1}},
	    .hand = HandHold {.offset = k_Pit, .height = 8.0f},
	    .townBeliefInPlayer = 1.0f,
	    .checks = {{.label = "the pit holds the 5000 food of the hand and none of the wood",
	                .quantity = checks::Quantity::ObjectResource,
	                .index = 1,
	                .afterTurns = 80,
	                .atLeast = 5000.0,
	                .atMost = 5000.0}},
	});
	// The storage pit that replaces the town's crèche and graveyard goes: the town continues to hold it
	all.push_back({
	    .id = "town.creche_stand_in_goes",
	    .name = "The building that replaces the crèche and the graveyard goes",
	    .facet = Facet::Objects,
	    .description = "A Celtic town of the player's with a crèche, a graveyard and a storage pit. At three seconds the "
	                   "crèche and the graveyard go, and the storage pit works as the town's crèche and graveyard. At six "
	                   "seconds the storage pit goes.",
	    .expected = "As in the original game, the storage pit that works as the town's crèche counts as a working crèche "
	                "for the town's desire for children. The town continues to hold the storage pit that went as its "
	                "crèche and its graveyard. Thus the town wants no new crèche or graveyard, and it does not plan one.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {k_LostCreche, k_LostGraveyard, k_Pit}, .distance = 0.4f},
	    .objects = {{.type = AbodeInfo::CelticCreche, .offset = k_LostCreche},
	                {.type = AbodeInfo::CelticGraveyard, .offset = k_LostGraveyard},
	                {.type = AbodeInfo::CelticStoragePit, .offset = k_Pit, .storedFood = 0, .storedWood = 0}},
	    .commands = {{.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 0},
	                 {.kind = Command::Kind::RemoveObject, .delaySeconds = 0.0f, .object = 1},
	                 {.kind = Command::Kind::RemoveObject, .delaySeconds = 3.0f, .object = 2}},
	    .checks = {{.label = "the town holds the crèche that works",
	                .quantity = checks::Quantity::TownCrecheHold,
	                .index = k_ScenarioTown,
	                .afterTurns = 20,
	                .atLeast = 1.0,
	                .atMost = 1.0},
	               {.label = "the storage pit works as the crèche of the town",
	                .quantity = checks::Quantity::TownCrecheHold,
	                .index = k_ScenarioTown,
	                .afterTurns = 45,
	                .atLeast = 1.0,
	                .atMost = 1.0},
	               {.label = "the storage pit works as a crèche for the desire for children",
	                .quantity = checks::Quantity::TownCrecheWorks,
	                .index = k_ScenarioTown,
	                .afterTurns = 45,
	                .atLeast = 1.0,
	                .atMost = 1.0},
	               {.label = "the storage pit works as the graveyard of the town",
	                .quantity = checks::Quantity::TownGraveyardHold,
	                .index = k_ScenarioTown,
	                .afterTurns = 45,
	                .atLeast = 1.0,
	                .atMost = 1.0},
	               {.label = "the town holds the storage pit that went as its crèche",
	                .quantity = checks::Quantity::TownCrecheHold,
	                .index = k_ScenarioTown,
	                .afterTurns = 90,
	                .atLeast = 2.0,
	                .atMost = 2.0},
	               {.label = "the storage pit that went does not work as a crèche",
	                .quantity = checks::Quantity::TownCrecheWorks,
	                .index = k_ScenarioTown,
	                .afterTurns = 90,
	                .atLeast = 0.0,
	                .atMost = 0.0},
	               {.label = "the town holds the storage pit that went as its graveyard",
	                .quantity = checks::Quantity::TownGraveyardHold,
	                .index = k_ScenarioTown,
	                .afterTurns = 90,
	                .atLeast = 2.0,
	                .atMost = 2.0}},
	});
}
