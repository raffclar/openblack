/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the storm miracles: the plain storm raining on a village, its fields and a fire, and the
// powered up storm's lightning over a wood, both cast by hand at a circle drawn on the land and thrown north; the clouds
// seen from under them, the drift logged over the lake's banks, and the flashes of a powered up seed held in the hand

#include <vector>

#include "ScriptHeaders/ScriptEnums.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
using Kind = Command::Kind;

/// The storms are cast here, north of the middle, at a circle this wide, and thrown north from a hand to the south
constexpr glm::vec2 k_StormCentre {0.0f, 60.0f};
constexpr float k_StormRadius = 60.0f;
constexpr glm::vec2 k_StormHand {0.0f, 30.0f};
constexpr glm::vec3 k_ThrowNorth {0.0f, 0.0f, 20.0f};

/// A village of three huts with two fields beside them and a few of its people about
std::vector<ObjectSetup> Village()
{
	return {
	    {.type = AbodeInfo::CelticHut, .offset = {-25.0f, 55.0f}, .yawDegrees = 20.0f},
	    {.type = AbodeInfo::CelticHut, .offset = {-5.0f, 70.0f}, .yawDegrees = 160.0f},
	    {.type = AbodeInfo::CelticShackX, .offset = {15.0f, 52.0f}, .yawDegrees = 90.0f},
	    {.type = FieldTypeInfo::Wheat, .offset = {-30.0f, 85.0f}},
	    {.type = FieldTypeInfo::Corn, .offset = {10.0f, 90.0f}},
	    {.type = VillagerInfo::CelticFarmerMale, .offset = {-12.0f, 60.0f}},
	    {.type = VillagerInfo::CelticHousewifeFemale, .offset = {0.0f, 58.0f}},
	    {.type = VillagerInfo::CelticForesterMale, .offset = {8.0f, 65.0f}},
	    // The trees a fireball sets alight before the storm comes
	    {.type = TreeInfo::Oak, .offset = {30.0f, 75.0f}},
	    {.type = TreeInfo::Beech, .offset = {36.0f, 80.0f}},
	};
}
} // namespace

void testbed_scenarios::AddStormScenarios(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "miracles.storm_village",
	    .name = "Storm over a village, its fields and a fire",
	    .facet = Facet::Miracles,
	    .description = "A fireball sets two trees by a village alight; then a storm seed is let go by hand after a circle "
	                   "of 60 is drawn over the village, the hand moving north as it lets go.",
	    .expected = "A swirl of dark sprites tightens at the circle's middle and drifts off north, spreading and fading "
	                "after a few seconds. Five gatherings of grey clouds form 90 above the village, starting out twice as "
	                "far and closing in over ten seconds, each cloud thickening and thinning as it circles, their shadows "
	                "darkening the land. The land under them darkens and rain falls in streaks over the village, coming in "
	                "over four seconds, with the rain and wind of the weather heard; the fields grow at their wet rate and "
	                "the burning trees go out sooner. After five seconds the storm drifts north the way it was thrown, the "
	                "rain with it, no slower over slopes than over flat land. There is no lightning. The seed comes from a "
	                "bubble, so no worship tops the storm up: its charge of 5000 pays 45 a turn, and about 11 seconds "
	                "after the cast it runs out, well before its 40 seconds. Then the rain stops at once and the clouds "
	                "fade.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 20.0f}, {60.0f, 140.0f}}, .distance = 1.8f},
	    .objects = Village(),
	    .miracles = {{.type = MagicType::Fireball,
	                  .point = {33.0f, 78.0f},
	                  .handOffset = {33.0f, 28.0f},
	                  .handHeight = 10.0f,
	                  .throwVelocity = {0.0f, 4.0f, 40.0f}},
	                 {.type = MagicType::StormWindRain,
	                  .point = k_StormCentre,
	                  .handOffset = k_StormHand,
	                  .handHeight = 20.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .delaySeconds = 4.0f,
	                  .byHand = true,
	                  .circleRadius = k_StormRadius}},
	});

	all.push_back({
	    .id = "miracles.storm_script",
	    .name = "Storm cast by a script stays put",
	    .facet = Facet::Miracles,
	    .description = "A script casts the storm over the village, as a challenge's script would, from a point to its "
	                   "south, so that it is cast heading north.",
	    .expected = "The same swirl, clouds and rain as the storm cast by hand, but the storm never drifts: a storm a "
	                "script casts feels no wind, its own or the island's, and stays over the village until it ends.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 20.0f}, {60.0f, 140.0f}}, .distance = 1.8f},
	    .objects = Village(),
	    .miracles = {{.type = MagicType::StormWindRain,
	                  .point = k_StormCentre,
	                  .handOffset = k_StormHand,
	                  .handHeight = 20.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .delaySeconds = 2.0f,
	                  .player = PlayerNames::NEUTRAL}},
	});

	all.push_back({
	    .id = "miracles.storm_powerup",
	    .name = "Powered up storm's lightning over a wood",
	    .facet = Facet::Miracles,
	    .description = "A powered up storm seed (storm with lightning) let go by hand after a circle of 60 is drawn over a "
	                   "wood and a hut, the hand moving north as it lets go.",
	    .expected = "The same clouds, rain and drift as the plain storm. From about ten seconds on, every one to three "
	                "seconds a cloud of each gathering flashes white blue and lets fly a forked bolt at the trees and the "
	                "hut within its radius, or at the ground, with a flash of light on the land; the cloud's flash lasts half "
	                "a second. The thunder comes from the land under that cloud, later the further that is, small, medium "
	                "or large. The trees struck catch light, the rain "
	                "cooling them. Each bolt costs the miracle two of its prayer power, and its upkeep each turn is its "
	                "plain 25 times the square of 60 over 40, about 56.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 20.0f}, {60.0f, 140.0f}}, .distance = 1.8f},
	    .objects = {{.type = TreeInfo::Oak, .offset = {-20.0f, 50.0f}},
	                {.type = TreeInfo::Beech, .offset = {-10.0f, 65.0f}},
	                {.type = TreeInfo::Conifer, .offset = {0.0f, 55.0f}},
	                {.type = TreeInfo::Oak, .offset = {12.0f, 70.0f}},
	                {.type = TreeInfo::Beech, .offset = {22.0f, 58.0f}},
	                {.type = TreeInfo::Conifer, .offset = {-25.0f, 75.0f}},
	                {.type = AbodeInfo::CelticHut, .offset = {5.0f, 85.0f}, .yawDegrees = 200.0f}},
	    .miracles = {{.type = MagicType::StormWindRainLightning,
	                  .point = k_StormCentre,
	                  .handOffset = k_StormHand,
	                  .handHeight = 20.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .byHand = true,
	                  .circleRadius = k_StormRadius}},
	});

	all.push_back({
	    .id = "miracles.storm_clouds_below",
	    .name = "Powered up storm's clouds seen from under them",
	    .facet = Facet::Miracles,
	    .description = "The powered up storm cast by hand over a wood, as in the lightning scenario, with the camera low on "
	                   "the land south of the circle looking up at where its clouds gather, 90 above the land.",
	    .expected = "The five gatherings of grey clouds fill the sky ahead, each cloud a soft billboard facing the camera, "
	                "closing in over ten seconds and thickening and thinning as it circles. From about ten seconds on a "
	                "cloud flashes white blue for half a second as it lets fly a bolt down to the trees or the ground.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 6.0f, -10.0f}, .look = {0.0f, 90.0f, 60.0f}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {-20.0f, 50.0f}},
	                {.type = TreeInfo::Beech, .offset = {-10.0f, 65.0f}},
	                {.type = TreeInfo::Conifer, .offset = {0.0f, 55.0f}},
	                {.type = TreeInfo::Oak, .offset = {12.0f, 70.0f}}},
	    .miracles = {{.type = MagicType::StormWindRainLightning,
	                  .point = k_StormCentre,
	                  .handOffset = k_StormHand,
	                  .handHeight = 20.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .byHand = true,
	                  .circleRadius = k_StormRadius}},
	});

	all.push_back({
	    .id = "miracles.storm_drift_slope",
	    .name = "Storm drifting over the lake's banks, logged",
	    .facet = Facet::Miracles,
	    .description = "The plain storm cast by hand over the village and thrown north, across the dip of the lake and up "
	                   "its banks; the storm's position and the land's height under it are logged every second.",
	    .expected = "After five seconds the storm drifts north. In the log, each second's step follows only the wind: it "
	                "eases towards the wind's pace and keeps it whether the land under it falls into the lake's dip, rises "
	                "up its banks or lies flat. It is not slowed on the slopes.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 20.0f}, {60.0f, 260.0f}}, .distance = 1.8f},
	    .objects = Village(),
	    .miracles = {{.type = MagicType::StormWindRain,
	                  .point = k_StormCentre,
	                  .handOffset = k_StormHand,
	                  .handHeight = 20.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .byHand = true,
	                  .circleRadius = k_StormRadius}},
	    .logMiraclesEvery = 1.0f,
	});

	all.push_back({
	    .id = "miracles.storm_inhand_flash",
	    .name = "Powered up storm seed held in the hand",
	    .facet = Facet::Miracles,
	    .description = "A powered up storm seed is held in the hand for eight seconds before it is cast, the camera close "
	                   "to the hand.",
	    .expected = "The little storm cloud in the hand flashes white blue now and then, each flash fading out over half "
	                "a second, the flashes a quarter to a whole of their gap apart rather than evenly spaced.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 24.0f, 10.0f}, .look = {0.0f, 20.0f, 30.0f}},
	    .miracles = {{.type = MagicType::StormWindRainLightning,
	                  .point = k_StormCentre,
	                  .handOffset = k_StormHand,
	                  .handHeight = 20.0f,
	                  .throwVelocity = k_ThrowNorth,
	                  .byHand = true,
	                  .circleRadius = k_StormRadius,
	                  .holdBeforePress = 8.0f}},
	});

	// The guide's death in the storm challenge: its script strikes the guide with the lightning bolt's second power up
	// six times, from points about the guide 60 above the land (radius 5, 3 seconds, curl 1), then with the first
	// explosion from its storm (radius 50, 5 seconds, no curl). The points and the storm keep their places about the guide
	// from the challenge; the storm is the challenge's (inner 150, outer 500, rain at 15 degrees, 150 clouds of shade 1.5
	// 250 up), placed as a land's script would, with the forks of lightning it has once the guide is struck.
	static constexpr glm::vec2 k_Guide {0.0f, 40.0f};
	const auto strike = [](glm::vec2 from, float delay) {
		return MiracleCast {.type = MagicType::LightningBoltPowerUpTwo,
		                    .target = MiracleCast::Target::Creature,
		                    .handOffset = k_Guide + from,
		                    .handHeight = 60.0f,
		                    .delaySeconds = delay,
		                    .player = PlayerNames::NEUTRAL,
		                    .script = ScriptSpell {.radius = 5.0f, .seconds = 3.0f, .curl = 1.0f}};
	};
	constexpr glm::vec2 k_StormFromGuide {-19.1f, -213.5f};
	all.push_back({
	    .id = "miracles.guide_death_lightning",
	    .name = "The guide struck down by a script's lightning in a storm",
	    .facet = Facet::Miracles,
	    .description = "As the storm challenge kills the guide: a creature stands under a storm; a script strikes it with "
	                   "the lightning bolt's second power up six times from points around it 60 above the land, then with "
	                   "the first explosion from the storm to its south.",
	    .expected = "The storm's grey clouds hang over the creature and rain falls. From two seconds in a bolt of lightning "
	                "lashes down at the creature from a point above it, twisting as it goes, lasting three seconds, then "
	                "another half a second later, then two more two seconds apart, then two at once three seconds later. "
	                "Three seconds after those an explosion rushes in from the storm to the south and bursts at the "
	                "creature. Forks of lightning strike from the storm every one to three seconds.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-60.0f, 0.0f}, {60.0f, 80.0f}}, .distance = 1.6f},
	    .creatures = {{.label = "guide",
	                   .species = CreatureType::GiantApe,
	                   .offset = k_Guide,
	                   .facingDegrees = 180.0f,
	                   .owner = PlayerNames::NEUTRAL,
	                   .hold = true,
	                   .pauseMind = true}},
	    .miracles = {strike({20.0f, -11.1f}, 2.0f),
	                 strike({-13.8f, -22.0f}, 2.5f),
	                 strike({-30.6f, 6.2f}, 4.5f),
	                 strike({50.6f, -62.3f}, 6.5f),
	                 strike({9.5f, 7.2f}, 9.5f),
	                 strike({-2.5f, -15.9f}, 9.5f),
	                 {.type = MagicType::ExplosionOne,
	                  .target = MiracleCast::Target::Creature,
	                  .handOffset = k_Guide + k_StormFromGuide,
	                  .handHeight = 0.0f,
	                  .delaySeconds = 12.5f,
	                  .player = PlayerNames::NEUTRAL,
	                  .script = ScriptSpell {.radius = 50.0f, .seconds = 5.0f, .curl = 0.0f}}},
	    .landStorms = {{.offset = k_Guide + k_StormFromGuide,
	                    .destination = k_Guide + k_StormFromGuide,
	                    .age = 20.0f,
	                    .cloudCount = 150,
	                    .shape = "150,500,10,2000000,1,0",
	                    .clouds = "1.5,250,1,3,5,25",
	                    .weather = "80,0,15,100,0,0"}},
	});

	// The first storm of the Three Gods playground, placed by its land script in one of its climates
	all.push_back({
	    .id = "sky.land_storm",
	    .name = "A storm a land's script places in a climate",
	    .facet = Facet::Sky,
	    .description = "The first storm the Three Gods playground's land script places: 70.8 seconds into its 460, 8 "
	                   "clouds of shade 0.12 500 above the land, inner radius 160 and outer 176, rain at 8 degrees, the "
	                   "wind (-3, 39), speed 0, no lightning. The script first makes climate 3 round it, and the storm goes "
	                   "in that climate.",
	    .expected = "The storm is already in full: rain falls in streaks over a circle about 350 across north of the "
	                "camera, the land under it darkened, and eight pale clouds gather high above it one a frame and wander. "
	                "It has no lightning. Its speed is 0, but its wind moves it north about 4 metres a second. After about "
	                "42 seconds it is out of its climate. At the next new day of the climate it clears: it fades out over "
	                "ten seconds, about 75 seconds after the start.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-180.0f, -100.0f}, {180.0f, 260.0f}}, .distance = 1.4f},
	    .landStorms = {{.offset = {0.0f, 80.0f},
	                    .destination = {20.3f, -175.6f},
	                    .age = 70.799492f,
	                    .cloudCount = 8,
	                    .shape = "160.00,176.00,10.00,460.00,1.00,1.10",
	                    .clouds = "0.12,500.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,-3,39",
	                    .climate = LandClimateSetup {.index = 3,
	                                                 .type = 5,
	                                                 .offset = {14.7f, -137.82f},
	                                                 .innerRadius = 330.294128f,
	                                                 .outerRadius = 388.529419f}}},
	});

	// The eye in the clouds of a storm, where the domes of its clouds pass over the eye as they wander
	all.push_back({
	    .id = "sky.storm_cloud_eye_inside",
	    .name = "The eye among a storm's clouds",
	    .facet = Facet::Sky,
	    .description = "A storm of 16 clouds of shade 0.5, 40 above the land, inner radius 160 and outer 176, that does "
	                   "not move. The eye is 45 above the land at the middle of the storm, among its clouds, and looks "
	                   "north over the land. The storm is in a climate of its own round it, so the first new day does not "
	                   "clear it.",
	    .expected = "Soft grey clouds wander around the eye and drift past it. Each cloud shows only its outside. A cloud "
	                "close in front of the eye can put a grey veil on the view for a moment as the eye goes into it. "
	                "When the eye is in a cloud, no pale sheet with a straight lower edge covers the screen.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 45.0f, 80.0f}, .look = {0.0f, 30.0f, 300.0f}},
	    .landStorms = {{.offset = {0.0f, 80.0f},
	                    .destination = {0.0f, 80.0f},
	                    .age = 70.0f,
	                    .cloudCount = 16,
	                    .shape = "160.00,176.00,10.00,460.00,1.00,1.10",
	                    .clouds = "0.50,40.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,0,0",
	                    .climate = LandClimateSetup {.index = 1,
	                                                 .type = 5,
	                                                 .offset = {0.0f, 80.0f},
	                                                 .innerRadius = 330.294128f,
	                                                 .outerRadius = 388.529419f}}},
	});

	// The black storm cloud of the death of Khazar on the second land, which the script deletes at the end of its film
	all.push_back({
	    .id = "sky.script_deletes_storm",
	    .name = "A script deletes its storm cloud",
	    .facet = Facet::Sky,
	    .description = "After one second, CREATE makes a weather thing 60 metres north of the middle. The script lines of "
	                   "the death of Khazar give it a life of 6000 seconds, a fade of 10 seconds, rain, 20 dark clouds 80 "
	                   "metres high, sheet lightning and forks. Twenty seconds later, OBJECT_DELETE deletes the weather "
	                   "thing at once.",
	    .expected = "A black storm comes in over ten seconds: rain falls under it, its clouds gather and the lightning "
	                "flashes. When the script deletes the weather thing, the storm ends at once: the rain, the clouds, "
	                "the lightning and the shadow of the storm go, and the inspector lists no storm.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-150.0f, -90.0f}, {150.0f, 210.0f}}, .distance = 1.4f},
	    .commands = {{.kind = Kind::CallNative,
	                  .delaySeconds = 1.0f,
	                  .script = "CREATE",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Integer,
	                                       .number = static_cast<float>(script::ObjectType::WeatherThing)},
	                                      {.kind = ScriptArgument::Kind::Integer, .number = 0.0f},
	                                      {.kind = ScriptArgument::Kind::Position, .point = k_StormCentre}}},
	                 {.kind = Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "CHANGE_TIME_FADE_PROPERTIES",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Made, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 6000.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 10.0f}}},
	                 {.kind = Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "CHANGE_WEATHER_PROPERTIES",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Made, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 25.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 0.5f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 0.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 0.8f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 0.5f}}},
	                 {.kind = Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "CHANGE_CLOUD_PROPERTIES",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Made, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 20.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 1.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 80.0f}}},
	                 {.kind = Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "CHANGE_LIGHTNING_PROPERTIES",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Made, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 5.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 10.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 2.0f},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 3.0f}}},
	                 {.kind = Kind::CallNative,
	                  .delaySeconds = 20.0f,
	                  .script = "OBJECT_DELETE",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Made, .index = 0},
	                                      {.kind = ScriptArgument::Kind::Integer, .number = 0.0f}}}},
	});

	// The weather commands of the arrival on the third land: stop the climates, then end the storms in a circle
	all.push_back({
	    .id = "sky.script_kills_storms_in_area",
	    .name = "A script stops the climates and ends the storms in a circle",
	    .facet = Facet::Sky,
	    .description = "Two storms of outer radius 80 stand 280 metres apart, the west one 80 metres east of a marked "
	                   "point. After three seconds, PAUSE_UNPAUSE_CLIMATE_SYSTEM stops the weather of the climates, as the "
	                   "set-up script of the third land does. Then KILL_STORMS_IN_AREA ends every storm whose edge is in "
	                   "a circle of radius 50 round the point.",
	    .expected =
	        "Both storms rain under their clouds. At three seconds the west storm ends: its rain goes at once. Its "
	        "clouds and its shadow stay for two more turns (0.2 seconds), then they go. The east storm is 360 metres "
	        "from the point, so its edge is not in the circle and it continues to rain. The testbed's clear weather "
	        "over the whole land also has its edge in the circle, so it ends too; it has no rain and no clouds, so this "
	        "does not show. The inspector shows the climates stopped and one storm.",
	    .environment = {.dispenserGrid = false},
	    .framing = {.shot = Shot::Overview, .include = {{-260.0f, -60.0f}, {260.0f, 200.0f}}, .distance = 1.4f},
	    .landStorms = {{.offset = {-120.0f, 60.0f},
	                    .destination = {-120.0f, 60.0f},
	                    .age = 30.0f,
	                    .shape = "60.00,80.00,10.00,2000.00,1.00,1.10",
	                    .clouds = "0.30,200.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,0,0"},
	                   {.offset = {160.0f, 60.0f},
	                    .destination = {160.0f, 60.0f},
	                    .age = 30.0f,
	                    .shape = "60.00,80.00,10.00,2000.00,1.00,1.10",
	                    .clouds = "0.30,200.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,0,0"}},
	    .commands = {{.kind = Kind::CallNative,
	                  .delaySeconds = 3.0f,
	                  .script = "PAUSE_UNPAUSE_CLIMATE_SYSTEM",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Integer, .number = 0.0f}}},
	                 {.kind = Kind::CallNative,
	                  .delaySeconds = 0.0f,
	                  .script = "KILL_STORMS_IN_AREA",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Position, .point = {-200.0f, 60.0f}},
	                                      {.kind = ScriptArgument::Kind::Number, .number = 50.0f}}}},
	});
}
