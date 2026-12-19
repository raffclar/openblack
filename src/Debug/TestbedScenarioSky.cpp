/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The testbed's scenarios of the sky: the moon at night, looked at from low on the land towards the east, where it
// keeps its place beside the camera, for trying its phases and its path through the night with the moon debug window;
// a storm's forked bolts coming down round the camera; the sea drifting with the wind of the real-world weather; and,
// for the experiment, the lightning and the thunderstorm cells of the volumetric clouds, the planet and the aurora from
// the ground to space, the noctilucent clouds, the blue hour and the jellyfish in the deep sea

#include <cmath>
#include <cstddef>
#include <cstdint>

#include <algorithm>
#include <tuple>
#include <vector>

#include "3D/TempleRoom.h"
#include "Graphics/Atmosphere.h"
#include "TestbedScenarioBuilders.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;

namespace
{
/// A camera low on the land looking a little north of east and a little up, so the moon at midnight, 4000 east and 950
/// up, stands right of the middle of the screen, clear of the scenario window
const Framing k_LookingEast {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 0.0f}, .look = {400.0f, 105.0f, 90.0f}};

/// A few trees to the east, dark against the sky, which the moon shows behind
std::vector<ObjectSetup> TreesToTheEast()
{
	return {
	    {.type = TreeInfo::Conifer, .offset = {60.0f, -12.0f}},
	    {.type = TreeInfo::Oak, .offset = {75.0f, 10.0f}},
	    {.type = TreeInfo::Conifer, .offset = {90.0f, 30.0f}},
	};
}

/// EXPERIMENT (not for merge): the new moon next to the March equinox (19 March 2026). The real sky of the experiment
/// takes its stars from the date, so the scenarios of the stars use this date.
constexpr int64_t k_EquinoxNewMoonDate = 1773878400;

/// EXPERIMENT (not for merge): the player's mouse drags the land with the left button: the pointer goes to a point (a
/// share of the screen from its top left), the button goes down, the mouse moves by a share of the screen over some
/// seconds, and the button comes up. The drag starts some seconds after the command before it.
std::vector<Command> HandDrag(glm::vec2 from, glm::vec2 by, float seconds, float delay)
{
	using Kind = Command::Kind;
	constexpr size_t k_LeftButton = 1;
	constexpr float k_Settle = 0.2f;
	return {
	    {.kind = Kind::PointerTo, .delaySeconds = delay, .point = from},
	    {.kind = Kind::PointerPress, .delaySeconds = k_Settle, .value = k_LeftButton},
	    {.kind = Kind::PointerSweep, .delaySeconds = k_Settle, .point = by, .amount = seconds},
	    {.kind = Kind::PointerRelease, .delaySeconds = seconds + k_Settle, .value = k_LeftButton},
	};
}

/// EXPERIMENT (not for merge): the drags and the wheel of the camera's way from space down to the island. The hand
/// drags the planet down the screen four times, from the middle of the screen. Then the wheel turns away from the
/// player one notch at a time.
std::vector<Command> OrbitPath()
{
	constexpr int k_Drags = 4;
	// About 90 pixels of a screen 1024 high
	constexpr glm::vec2 k_DragBy {0.0f, 0.088f};
	constexpr int k_Notches = 26;
	constexpr float k_NotchSeconds = 0.5f;
	std::vector<Command> path;
	for (int drag = 0; drag < k_Drags; ++drag)
	{
		const auto commands = HandDrag({0.5f, 0.45f}, k_DragBy, 0.6f, drag == 0 ? 2.0f : 0.5f);
		path.insert(path.end(), commands.begin(), commands.end());
	}
	for (int notch = 0; notch < k_Notches; ++notch)
	{
		path.push_back(
		    {.kind = Command::Kind::WheelTurn, .delaySeconds = notch == 0 ? 1.0f : k_NotchSeconds, .value = 1, .ctrl = false});
	}
	return path;
}
} // namespace

CameraPlacement testbed_scenarios::Climbing(const CameraPlacement& start, const Climb& climb, float seaLevel, float elapsed)
{
	constexpr float k_LowestHeight = 1.0f;
	const float from = std::max(start.origin.y - seaLevel, k_LowestHeight);
	const float to = std::max(climb.top, from);
	const float share = std::clamp(elapsed / std::max(climb.seconds, 1e-3f), 0.0f, 1.0f);
	const float eased = share * share * (3.0f - (2.0f * share));
	CameraPlacement placement = start;
	placement.origin.y = seaLevel + (from * std::pow(to / from, eased));
	return placement;
}

void testbed_scenarios::AddSkyScenarios(std::vector<Scenario>& all)
{
	all.push_back({
	    .id = "sky.moon_midnight",
	    .name = "The moon at midnight",
	    .facet = Facet::Sky,
	    .description = "The clock stands at midnight under a clear sky, the camera low on the land looking east at the "
	                   "moon. Open the Moon debug window to step through its phases.",
	    .expected = "A half sphere of moon, about 270 across, hangs high in the east at its full strength, with a soft "
	                "glow about it, tinted the night's moon colour. Its lit part matches the real moon tonight; jumping the "
	                "date to a full, new or quarter moon in the Moon window turns its face, and scripts are told 0 at a "
	                "full moon and 1 at a new moon once it has shown with that phase. It stays the same size and place as "
	                "the camera moves, and its mirror image shows in the sea. The trees in front of it hide it where they "
	                "stand against it.",
	    .environment = {.hour = 0.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = k_LookingEast,
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.full_moon_real_night",
	    .name = "A full moon on a real night",
	    .facet = Facet::Sky,
	    .description = "The computer's clock is set to 23:30 on 2 April 2026, a night with a full moon. The game's clock "
	                   "stands at midnight under a clear sky, the camera low on the land looking east.",
	    .expected = "The moon in the east is full. As the computer's clock says it is night and the moon is full, the "
	                "advisors look at the moon one time, at the first game turn: with a chance of 1 in 20 an advisor says "
	                "\"There's a full moon tonight...\". Then they do not look at the moon again for 600000 game turns "
	                "(help.guidance shows moon_wait).",
	    .environment = {.hour = 0.0f,
	                    .clockRuns = false,
	                    .realDate = RealDate {.year = 2026, .month = 4, .day = 2, .hour = 23, .minute = 30},
	                    .dispenserGrid = false},
	    .framing = k_LookingEast,
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.night_whisper",
	    .name = "The night whisper of the player's name",
	    .facet = Facet::Audio,
	    .description = "The computer's clock is set to 23:30 on 2 April 2026, a real night, and the land counts as the "
	                   "third land. The night whisper checks the clock at once, after 1000 real-night checks. Use a "
	                   "profile whose name sounds like a recorded name, for example James.",
	    .expected = "At the first game turn a ghostly voice whispers the name of the player (James), from a random "
	                "direction between the left and the right, at a random rate. help.guidance shows the sample of "
	                "the name in night_whisper, the count 1 after the whisper and the next check in 99 turns. With no "
	                "name that sounds like a recorded name, the sample is null and nothing plays.",
	    .environment = {.hour = 0.0f,
	                    .clockRuns = false,
	                    .realDate = RealDate {.year = 2026, .month = 4, .day = 2, .hour = 23, .minute = 30},
	                    .nightWhisperChecks = 1000,
	                    .dispenserGrid = false,
	                    .landNumber = 3},
	    .framing = k_LookingEast,
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.moon_night",
	    .name = "The moon through a night",
	    .facet = Facet::Sky,
	    .description = "The clock runs from 19:00 under a clear sky, the camera low on the land looking east.",
	    .expected = "No moon until about 19:20 script time, when it fades in low in the south east; it is at its full "
	                "strength from about 21:00, highest at midnight due east, and fades out after 03:00, gone by about "
	                "04:40 low in the north east. Its phase does not change through the night.",
	    .environment = {.hour = 19.0f, .clockRuns = true, .dispenserGrid = false},
	    .framing = k_LookingEast,
	    .objects = TreesToTheEast(),
	});

	// Two storms that do not move, with pale clouds on the line from the camera to the moon at midnight: the near
	// storm is 900 east of the eye, nearer than the moon, and the far storm is 4500 east, farther than the moon.
	// Each storm's clouds are at the height of that line where the storm stands.
	// The fair-weather clouds of the land: the C runtime's numbers at the land's start give each one its place, the start
	// of its animation, its size and its edge shrink, in that order
	all.push_back({
	    .id = "sky.cloud_layout",
	    .name = "The fair-weather clouds over the land",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky, and the player is neutral. The eye is low on the land, "
	                   "1500 south-west of the middle, and looks up a little towards the middle, at the layer of clouds 300 "
	                   "to 500 up.",
	    .expected = "Pale grey puffs of cloud of many sizes drift slowly across the sky with the wind and change their shape. "
	                "Each puff is flat when seen from the side and round when seen from below. The puffs fade in and out "
	                "at the ends of their track.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = 0.0f},
	    .framing = {.shot = Shot::Placed, .eye = {-1500.0f, 30.0f, -1500.0f}, .look = {-1100.0f, 180.0f, -1100.0f}},
	});

	// The same clouds out of view: the frames draw no cloud, so no cloud animates until the eye turns up to them
	all.push_back({
	    .id = "sky.clouds_out_of_view",
	    .name = "The fair-weather clouds out of view",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky, and the player is neutral. The eye stands where it "
	                   "stands in sky.cloud_layout, but it looks down at the land, so no cloud is on the screen. Turn the "
	                   "eye up to the clouds after some seconds.",
	    .expected = "A puff animates only while it is on the screen. Thus when the eye turns up, each puff shows the "
	                "frame of its animation that it had at the start, and its animation then continues.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = 0.0f},
	    .framing = {.shot = Shot::Placed, .eye = {-1500.0f, 30.0f, -1500.0f}, .look = {-1450.0f, 0.0f, -1450.0f}},
	});

	// A storm's clouds over the land while the player is in the temple: only a frame that draws the land moves them
	all.push_back({
	    .id = "sky.storm_clouds_in_temple",
	    .name = "A storm's clouds while the player is in the temple",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon. A storm 300 north of the eye has 8 clouds at 225 up, and it does not move "
	                   "or rain. The player has a temple. After ten seconds the player goes into its main room, and ten "
	                   "seconds later the player comes out again.",
	    .expected = "Outside, the clouds wander about the storm. In the temple the frames do not draw the land, so the "
	                "clouds do not gather or move: the inspector query land.storm_clouds gives the same places on each "
	                "frame in the temple. When the player comes out, each cloud continues from the place where it stopped.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, -300.0f}, .look = {0.0f, 200.0f, 0.0f}},
	    .temples = {{.offset = {-300.0f, 100.0f}, .angle = 36.0f}},
	    .landStorms = {{.offset = {0.0f, 0.0f},
	                    .destination = {0.0f, 0.0f},
	                    .age = 70.0f,
	                    .cloudCount = 8,
	                    .shape = "160.00,176.00,10.00,2000000.00,1.00,1.10",
	                    .clouds = "0.00,225.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,0,0",
	                    .climate = LandClimateSetup {.index = 1,
	                                                 .type = 5,
	                                                 .offset = {0.0f, 0.0f},
	                                                 .innerRadius = 330.294128f,
	                                                 .outerRadius = 388.529419f}}},
	    .commands =
	        {{.kind = Command::Kind::EnterTemple, .delaySeconds = 10.0f, .value = static_cast<size_t>(TempleRoom::Main)},
	         {.kind = Command::Kind::EnterTemple, .delaySeconds = 10.0f, .value = static_cast<size_t>(TempleRoom::Unknown)}},
	});

	all.push_back({
	    .id = "sky.moon_clouds_cross",
	    .name = "Clouds in front of and behind the moon",
	    .facet = Facet::Sky,
	    .description = "The clock stands at midnight. The eye is low on the land, 2200 west of the middle, and looks east "
	                   "at the moon. A storm 900 east of the eye has 4 pale clouds at 225 up, on the line to the moon. A "
	                   "second storm 4500 east of the eye has 16 pale clouds at 1080 up, farther away than the moon. "
	                   "Neither storm moves or rains, and the clouds wander about each storm.",
	    .expected = "The moon is about 4100 from the eye. A near cloud that passes in front of the moon covers it and its "
	                "glow, and the moon shows dimly through it. A far cloud that passes behind the moon is hidden where "
	                "the moon's half sphere is, also its dark part, but it shows over the glow.",
	    .environment = {.hour = 0.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {-2200.0f, 10.0f, 0.0f}, .look = {-1800.0f, 105.0f, 0.0f}},
	    .landStorms = {{.offset = {-1300.0f, 0.0f},
	                    .destination = {-1300.0f, 0.0f},
	                    .age = 70.0f,
	                    .cloudCount = 4,
	                    .shape = "160.00,176.00,10.00,2000000.00,1.00,1.10",
	                    .clouds = "0.00,225.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,0,0",
	                    .climate = LandClimateSetup {.index = 1,
	                                                 .type = 5,
	                                                 .offset = {-1300.0f, 0.0f},
	                                                 .innerRadius = 330.294128f,
	                                                 .outerRadius = 388.529419f}},
	                   {.offset = {2300.0f, 0.0f},
	                    .destination = {2300.0f, 0.0f},
	                    .age = 70.0f,
	                    .cloudCount = 16,
	                    .shape = "160.00,176.00,10.00,2000000.00,1.00,1.10",
	                    .clouds = "0.00,1080.00,0.00,0.00,0.00,0.00",
	                    .weather = "0,0,8,93,0,0",
	                    .climate = LandClimateSetup {.index = 2,
	                                                 .type = 5,
	                                                 .offset = {2300.0f, 0.0f},
	                                                 .innerRadius = 330.294128f,
	                                                 .outerRadius = 388.529419f}}},
	});

	all.push_back({
	    .id = "sky.storm_bolts",
	    .name = "A storm's forked bolts",
	    .facet = Facet::Sky,
	    .description = "A thunderstorm over the whole island at noon, its forked bolts let down every one to two seconds "
	                   "somewhere within 300 of the camera (the weather window's storm strikes round the camera), which "
	                   "looks down on that ground from 700 up.",
	    .expected = "Each bolt starts as a point of light under the cloud and forks down to points on the ground round "
	                "it, its ribbons laid out again each step; a light flashes on the land where it lands, and the land and "
	                "sky flash dimly. The bolt is gone after 0.4 to 0.8 seconds. Its thunder, small, medium or large, "
	                "comes from the land under it, later the further it is. Bright flashes with thunder of their own come "
	                "every 3 to 15 seconds without a bolt.",
	    .environment = {.weather = Weather::Thunderstorm, .boltSeconds = glm::vec2(1.0f, 2.0f), .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 700.0f, -410.0f}, .look = {0.0f, 0.0f, -140.0f}},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.sun_glare_overcast",
	    .name = "The sun and its glare through an overcast",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under rain, the camera low on the land looking at the sun in the north "
	                   "west. The rain's clouds make an overcast over the camera.",
	    .expected = "The sun and the orange glare over it both show dimmer than under a clear sky: at a full overcast, "
	                "with the fog option of the default detail level, each shows at a ninth of its clear strength. The "
	                "glare grows and fades with the overcast, as the sun does. The glare shows over the rain's clouds.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .weather = Weather::Rain, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 65.0f, -100.0f}},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.temple_without_sun",
	    .name = "The temple's sky has no sun",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky. The player has a temple, and after ten seconds the "
	                   "player goes into its main room.",
	    .expected = "Outside, the sun and its orange glare show in the north west. The clouds over the island can hide "
	                "the sun itself, but the glare shows over them. Inside the temple, the sky shows no sun and no glare. "
	                "The moon still shows at night.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 65.0f, -100.0f}},
	    .temples = {{.offset = {-300.0f, 100.0f}, .angle = 36.0f}},
	    .commands = {{.kind = Command::Kind::EnterTemple, .delaySeconds = 10.0f, .value = 3}},
	});

	all.push_back({
	    .id = "sky.script_hides_sun",
	    .name = "A script hides the sun",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky, the camera low on the land looking at the sun in the north "
	                   "west. After five seconds a script calls SET_SUN_DRAW with 1.",
	    .expected = "For five seconds the sun and its orange glare show in the north west. Then both go at once, and the "
	                "sky shows no sun and no glare. The value 1 hides the sun, opposite to the name of the native.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 65.0f, -100.0f}},
	    .objects = TreesToTheEast(),
	    .commands = {{.kind = Command::Kind::CallNative,
	                  .delaySeconds = 5.0f,
	                  .script = "SET_SUN_DRAW",
	                  .scriptArguments = {{.kind = ScriptArgument::Kind::Integer, .number = 1.0f}}}},
	});

	all.push_back({
	    .id = "sky.sea_wind_drift",
	    .name = "The sea drifts with the background wind",
	    .facet = Facet::Sky,
	    .description = "The background weather's wind is 1 along x and 1 along z, as the real-world weather of type 10 "
	                   "sets it. The camera looks down on the lake from its southern shore at noon under a clear sky. Two "
	                   "trees stand on the far shore.",
	    .expected = "From the next game turn the sea's texture in the lake drifts towards the north east, with the "
	                "wind, about 6 units a second (4.1 along each of x and z). The ripple of the rows continues as "
	                "before. While the game is paused the texture stands still. The texture drifts at the same speed at "
	                "all frame rates. At the lowest detail level the still sea drifts towards the south east, about 8.5 units "
	                "a second.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .backgroundWind = glm::ivec2(1, 1)},
	    .framing = {.shot = Shot::Placed,
	                .eye = {k_Lake.x, 60.0f, k_NearShallows - 40.0f},
	                .look = {k_Lake.x, 0.0f, k_Lake.y + 10.0f}},
	    // Trees on the far shore stand still against the drift
	    .objects = {{.type = TreeInfo::Oak, .offset = {k_Lake.x - 30.0f, k_FarShallows + 25.0f}},
	                {.type = TreeInfo::Conifer, .offset = {k_Lake.x + 35.0f, k_FarShallows + 20.0f}}},
	});

	all.push_back({
	    .id = "sky.dome_under_sea",
	    .name = "The sea shows the lower half of the sky dome",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky. The camera stands high over the southern edge of the "
	                   "land and looks out over the sea to the horizon. An oak stands near the edge of the land.",
	    .expected = "Far out, the sea fades and the sky dome shows through it. Under the sea, the dome shows its own lower "
	                "half as the camera sees it, not the upper half turned over. The bands of the sky under the horizon "
	                "are a little nearer to the horizon than the same bands above it.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 2000.0f, -2400.0f}, .look = {0.0f, 1000.0f, -12000.0f}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {0.0f, -2380.0f}}},
	});

	all.push_back({
	    .id = "sky.good_sky_darkness",
	    .name = "A good sky is darker than an evil sky",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky. The player is fully good, and the camera looks up at "
	                   "the sky. After 15 seconds the player becomes fully evil, and the sky turns to the evil sky.",
	    .expected = "With the weather option of the default detail level, the good sky shows about a fifth darker than its "
	                "picture. As the sky turns to evil, this darkness goes, and the evil sky shows its picture at full "
	                "brightness.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = 1.0f},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 90.0f, 100.0f}},
	    .commands = {{.kind = Command::Kind::SetAlignment, .delaySeconds = 15.0f, .alignment = -1.0f}},
	});

	all.push_back({
	    .id = "sky.good_sky_screen_glow",
	    .name = "A good sky adds a soft glow over the screen",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky. The player is fully good, and the camera looks over "
	                   "the land and the trees towards the sky. After 20 seconds the player becomes fully evil, and the sky "
	                   "turns to the evil sky.",
	    .expected = "With the weather option of the default detail level, a soft glow covers the whole screen, the "
	                "interface too. It comes in over about a second and follows the picture slowly: move the camera, and the "
	                "glow of the last view fades into the glow of the new view. The glow is a little blue. As the sky turns "
	                "to evil, the glow goes. A neutral or evil sky has no glow.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = 1.0f},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 30.0f, 100.0f}},
	    .objects = {{.type = TreeInfo::Oak, .offset = {-40.0f, 45.0f}},
	                {.type = TreeInfo::Conifer, .offset = {-55.0f, 60.0f}},
	                {.type = TreeInfo::Oak, .offset = {-30.0f, 70.0f}}},
	    .commands = {{.kind = Command::Kind::SetAlignment, .delaySeconds = 20.0f, .alignment = -1.0f}},
	});

	all.push_back({
	    .id = "sky.low_detail_dome_tint",
	    .name = "At Low detail the sky darkens towards night",
	    .facet = Facet::Sky,
	    .description = "Start the game with --detail-level 1 (Low) or 0 (Minimum). The clock runs from 17:00 under a "
	                   "clear sky, the camera low on the land looking east.",
	    .expected = "The dome shows only the picture of the day. By day it has the colour of the land's light. Through "
	                "dusk it becomes darker, blue first, then green, and at night it shows at about half of the land's "
	                "colour. Start it again with --detail-level 4: the dome then blends the pictures of dusk and night.",
	    .environment = {.hour = 17.0f, .clockRuns = true, .dispenserGrid = false},
	    .framing = k_LookingEast,
	    .objects = TreesToTheEast(),
	});

	// The dome at four fixed hours, for a good and for an evil sky, with the same camera
	for (const auto& [id, name, alignment] : {std::tuple {"sky.dome_hours_good", "The good sky dome at four hours", 1.0f},
	                                          std::tuple {"sky.dome_hours_evil", "The evil sky dome at four hours", -1.0f}})
	{
		all.push_back({
		    .id = id,
		    .name = name,
		    .facet = Facet::Sky,
		    .description = "The clock stands at dawn (06:00) under a clear sky, and the camera looks up at the sky. "
		                   "Every 8 seconds the clock jumps: to noon, to dusk (16:45), then to midnight.",
		    .expected = "At each hour the dome shows the blend of its pictures for that hour. The bands and the blocks "
		                "of colour are the steps of the 5-bit pictures. The renderer adds no other step.",
		    .environment = {.hour = 6.0f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = alignment},
		    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 90.0f, 100.0f}},
		    .commands = {AtHour(12.0f, 8.0f), AtHour(16.75f, 8.0f), AtHour(0.0f, 8.0f)},
		});
	}

	// A film that covers the screen in the same frame as the clock jumps. The dome builds again after the film.
	all.push_back({
	    .id = "sky.dome_after_film",
	    .name = "The sky dome after a film",
	    .facet = Facet::Sky,
	    .description = "The clock stands at noon under a clear sky, and the camera looks up at the sky. After two seconds "
	                   "the clock jumps to midnight, and in the same frame the intro film starts. The film plays for 58 "
	                   "seconds and fades out for two seconds.",
	    .expected = "When the film fades out, the dome shows the dark sky of the night, as in the scenario of the dome at "
	                "four hours. No band of the dome keeps the blue sky of noon.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 90.0f, 100.0f}},
	    .commands = {AtHour(0.0f, 2.0f), {.kind = Command::Kind::PlayIntroFilm, .delaySeconds = 0.0f}},
	});

	// The two sets of pictures of the debug menu at dusk: the game's own pictures and the larger pictures of the sky pack
	const auto pictures = [](size_t upscaled, float delay) {
		return Command {.kind = Command::Kind::SetSkyPictures, .delaySeconds = delay, .value = upscaled};
	};
	all.push_back({
	    .id = "sky.pack_switch_dusk",
	    .name = "The sky pack at dusk",
	    .facet = Facet::Sky,
	    .description = "Put the nine pictures of a sky pack in the sky_pictures folder of the profile folder. The clock "
	                   "stands at dusk (16:45) under a clear good sky, and the camera looks up at the sky. Every 4 seconds "
	                   "the dome changes between the game's own pictures and the pictures of the pack.",
	    .expected = "The dome changes at once, with no load of the land. The game's own pictures show the steps of the "
	                "5-bit pictures. The pictures of the pack show smooth colours. With no pack, the dome does not change.",
	    .environment = {.hour = 16.75f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = 1.0f},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 90.0f, 100.0f}},
	    .commands = {pictures(1, 4.0f), pictures(0, 4.0f), pictures(1, 4.0f), pictures(0, 4.0f)},
	});

	// The sky pack at dusk and at night for each alignment, to compare the pack with the game's own pictures
	for (const auto& [id, name, alignment] :
	     {std::tuple {"sky.pack_dusk_night_good", "The good sky pack at dusk and at night", 1.0f},
	      std::tuple {"sky.pack_dusk_night_neutral", "The neutral sky pack at dusk and at night", 0.0f},
	      std::tuple {"sky.pack_dusk_night_evil", "The evil sky pack at dusk and at night", -1.0f}})
	{
		all.push_back({
		    .id = id,
		    .name = name,
		    .facet = Facet::Sky,
		    .description = "Put the nine pictures of a sky pack in the sky_pictures folder of the profile folder. The clock "
		                   "stands at dusk (16:45) and the camera looks up at the sky. Every 6 seconds a step occurs: the "
		                   "dome shows the pack, then the clock jumps to midnight, then the dome shows the game's own "
		                   "pictures again.",
		    .expected = "The game's own pictures show the steps of the 5-bit pictures. A pack of 16-bit pictures shows "
		                "smooth gradients with no bands, also in the dark sky of the night. A fine grain of less than one "
		                "step of 8 bits is on the pack's sky only.",
		    .environment = {.hour = 16.75f, .clockRuns = false, .dispenserGrid = false, .playerAlignment = alignment},
		    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, 0.0f}, .look = {-100.0f, 90.0f, 100.0f}},
		    .commands = {pictures(1, 6.0f), AtHour(0.0f, 6.0f), pictures(0, 6.0f)},
		});
	}

	// EXPERIMENT (not for merge): the lightning inside the volumetric clouds
	all.push_back({
	    .id = "weather.cloud_lightning",
	    .name = "Lightning inside the clouds at night",
	    .facet = Facet::Sky,
	    .description = "A thunderstorm over the whole island at midnight, the clock stopped, under an overcast layer of "
	                   "the experiment's volumetric clouds. The storm flashes every one to two seconds round the camera, "
	                   "which looks up at the bottom of the clouds from 40 up, past the south west corner of the land.",
	    .expected = "Each flash lights the cloud from inside round its channel: a bright blue white core, then less light "
	                "through the cloud farther away, with two to five quick pulses in less than a second. The bottom of "
	                "the cloud over the flash is lit and the clouds round it are lit less. The land under the flash takes "
	                "a little of its light. Seen from over the clouds, the flash shows as a glow through the tops round "
	                "it.",
	    .environment = {.hour = 0.0f,
	                    .clockRuns = false,
	                    .weather = Weather::Thunderstorm,
	                    .boltSeconds = glm::vec2(1.0f, 2.0f),
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(4)},
	    .framing = {.shot = Shot::Placed, .eye = {-2560.0f, 40.0f, -3460.0f}, .look = {-2560.0f, 600.0f, -2260.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the thunderstorm cells of the volumetric clouds
	all.push_back({
	    .id = "weather.cumulonimbus",
	    .name = "A thunderstorm cell from 8 km away",
	    .facet = Facet::Sky,
	    .description = "A thunderstorm over the island at 16:30, the clock stopped. The camera stands on the sea 8500 west "
	                   "of the middle of the land, under a clear sky (the experiment's clear cover), and looks up at the "
	                   "storm. The storm flashes every one to two seconds.",
	    .expected = "One or two tall towers stand over the island, from a dark flat bottom about 1 km up to the "
	                "tropopause, about 10 km up. A flat anvil spreads out downwind at the top, with a sharp edge upwind "
	                "and a soft plume downwind. A dome rises over the top of the tallest tower. A dark grey haze of rain "
	                "comes down under each tower. Each flash lights the tower from inside and the bolt comes down from "
	                "the bottom of a tower, never from the clear air.",
	    .environment = {.hour = 16.5f,
	                    .clockRuns = false,
	                    .weather = Weather::Thunderstorm,
	                    .boltSeconds = glm::vec2(1.0f, 2.0f),
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1)},
	    .framing = {.shot = Shot::Placed, .eye = {-8500.0f, 30.0f, 0.0f}, .look = {0.0f, 4500.0f, 0.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the planet, the air and the aurora from space and from the ground
	all.push_back({
	    .id = "space.planet",
	    .name = "The planet from space at night",
	    .facet = Facet::Sky,
	    .description = "The camera is 10000 km over the sea to the south west of the island at 22:30 on a night with a "
	                   "strong aurora, the clock stopped, under the experiment's clear sky. It looks at the middle of the "
	                   "planet and stays there.",
	    .expected = "One round planet against the stars. The night side is dark, with the thin blue limb of the air round "
	                "its edge and a faint green glow of the high air along the limb. The aurora is a green ring round the "
	                "magnetic pole, with red over it. There is no second, paler ball inside the planet.",
	    .environment = {.hour = 22.5f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .auroraStrength = graphics::atmosphere::k_StrongAurora},
	    .framing = {.shot = Shot::Placed, .eye = {-3.8e6f, 9.0e6f, -3.8e6f}, .look = {0.0f, -6.05e6f, 0.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "space.climb",
	    .name = "A climb from the sea to space",
	    .facet = Facet::Sky,
	    .description = "The camera starts 40 over the sea, 20 km to the south west of the island, at 17:30 with the "
	                   "clock stopped, under scattered clouds. It climbs straight up to 10000 km in 20 seconds, faster "
	                   "as it gets higher, keeps its look at the island, and stays at the top.",
	    .expected = "The horizon goes down and curves. The sky goes from blue to deep blue to black, the stars come out "
	                "and the thin blue limb of the air shows round the planet. The sea, the clouds and the air stay one "
	                "ball all the way up: no jump in the sea or the haze between 20 km and 200 km up, where the world's "
	                "flat cap moves to the island, and no second ball inside the planet from space.",
	    .environment = {.hour = 17.5f, .clockRuns = false, .dispenserGrid = false, .cloudCover = static_cast<uint8_t>(2)},
	    .framing = {.shot = Shot::Placed,
	                .eye = {-14000.0f, 40.0f, -14000.0f},
	                .look = {0.0f, 0.0f, 0.0f},
	                .climb = Climb {.top = 9.5e6f, .seconds = 20.0f},
	                .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.cloud_regions",
	    .name = "The regions of cloud from 100 km up",
	    .facet = Facet::Sky,
	    .description = "The camera is 100 km over the sea, 28 km to the south west of the island, at noon with the clock "
	                   "stopped, under scattered clouds. It looks down at the island and stays there.",
	    .expected = "The clouds are not one even carpet. There are clear areas, groups of thick cloud, streets of cells in "
	                "lines along the wind, open cells with rings of cloud, and areas of small cells and of large cells. "
	                "The edges of the far clouds are soft. Near the island the clouds are the same as before.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .cloudCover = static_cast<uint8_t>(2)},
	    .framing = {.shot = Shot::Placed, .eye = {-20000.0f, 94900.0f, -20000.0f}, .look = {0.0f, 0.0f, 0.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the thunderstorm cells and the far clouds of the volumetric clouds, close up
	all.push_back({
	    .id = "weather.storm_inside",
	    .name = "Inside the anvil of a thunderstorm cell",
	    .facet = Facet::Sky,
	    .description = "The thunderstorm of weather.cumulonimbus at 16:30, the clock stopped. The camera is 9800 up, in "
	                   "the anvil of the cell over the island, and looks along the anvil downwind.",
	    .expected = "A bright grey mist of cloud all round, lit from over the anvil. The mist has soft shapes and no "
	                "specks or stripes. The frame time stays under 14.3 ms.",
	    .environment = {.hour = 16.5f,
	                    .clockRuns = false,
	                    .weather = Weather::Thunderstorm,
	                    .boltSeconds = glm::vec2(1.0f, 2.0f),
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1)},
	    .framing =
	        {.shot = Shot::Placed, .eye = {3000.0f, 9800.0f, 3000.0f}, .look = {8000.0f, 9600.0f, 8000.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "weather.anvil_edge",
	    .name = "The plume of an anvil from 7 km",
	    .facet = Facet::Sky,
	    .description = "The thunderstorm of weather.cumulonimbus at 16:30, the clock stopped. The camera is 7000 up to the "
	                   "south of the cell and looks up at its anvil, where the plume spreads out downwind.",
	    .expected = "The anvil has a sharp edge upwind. Downwind its plume is a thin smooth veil that thins out to its "
	                "end. The edge of the plume has no specks, steps or stripes, also as the camera moves.",
	    .environment = {.hour = 16.5f,
	                    .clockRuns = false,
	                    .weather = Weather::Thunderstorm,
	                    .boltSeconds = glm::vec2(1.0f, 2.0f),
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1)},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 7000.0f, -9000.0f}, .look = {0.0f, 9500.0f, 0.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.cloud_streets_wind",
	    .name = "Streets of cloud that turn with the wind",
	    .facet = Facet::Sky,
	    .description = "The camera is 200 km over the sea to the south west of the island at noon, the clock stopped, "
	                   "under scattered clouds, and looks down to the north east. The wind is made to blow towards the "
	                   "east, so it turns from its calm direction over about 12 seconds.",
	    .expected = "Far from the island the streets of cells lie along the wind. As the wind turns, the streets turn "
	                "smoothly with it: no street jumps to a new direction and the far streets do not swing round.",
	    .environment = {.hour = 12.0f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(2),
	                    .windAngle = 0.0f},
	    .framing =
	        {.shot = Shot::Placed, .eye = {-60000.0f, 189829.0f, -60000.0f}, .look = {40000.0f, 0.0f, 40000.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.orbit_cells",
	    .name = "Small cells of cloud from 300 km up",
	    .facet = Facet::Sky,
	    .description = "The camera is 300 km over the sea to the south west of the island at noon, the clock stopped, "
	                   "under scattered clouds, and looks down to the north east.",
	    .expected = "The areas of small cells show as small white cells or fine white specks over the sea, with their "
	                "contrast. They do not turn into a flat grey haze.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .cloudCover = static_cast<uint8_t>(2)},
	    .framing =
	        {.shot = Shot::Placed, .eye = {-60000.0f, 284743.0f, -60000.0f}, .look = {40000.0f, 0.0f, 40000.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.orbit_sheet",
	    .name = "The cloud sheet from 1000 km up",
	    .facet = Facet::Sky,
	    .description = "The camera is 1000 km over the sea to the south west of the island at noon, the clock stopped, "
	                   "under scattered clouds, and looks at the island.",
	    .expected = "The clouds show groups and clear gaps down to a few kilometres across, not soft blobs about 20 km "
	                "wide. Nothing shimmers as the camera moves.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false, .cloudCover = static_cast<uint8_t>(2)},
	    .framing = {.shot = Shot::Placed, .eye = {-300000.0f, 949143.0f, -300000.0f}, .look = {0.0f, 0.0f, 0.0f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.aurora_night",
	    .name = "A strong aurora over the island",
	    .facet = Facet::Sky,
	    .description = "Midnight on a night with a strong aurora, the clock stopped, under the experiment's clear sky. "
	                   "The camera stands 40 up on the land and looks west and up, where the curtains hang at midnight.",
	    .expected = "Green curtains of the aurora fill the western sky and come up over the island, with thin upright "
	                "rays, slow folds and a fast flicker. Their bottom edge is sharp with a little purple in it, and high "
	                "up they go red.",
	    .environment = {.hour = 0.0f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .auroraStrength = graphics::atmosphere::k_StrongAurora},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 40.0f, -600.0f}, .look = {-1400.0f, 500.0f, -1000.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the Milky Way and the faint nebulae
	all.push_back({
	    .id = "sky.milky_way",
	    .name = "The Milky Way on a moonless night",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 03:30, with the sun 28 degrees under the horizon, under a clear sky with no "
	                   "aurora. The moon is new, so it gives no light. The camera is low on the land and looks south "
	                   "south east and a little up, where the middle of the galaxy is 14 degrees over the horizon.",
	    .expected = "The Milky Way goes up from the horizon in the south south east, through the east, to the north. "
	                "Low in the south south east, the bulge round Sagittarius is a warm yellow-orange glow with bright, "
	                "mottled star clouds. Dark lanes of dust cut the band: the Great Rift goes from Sagittarius through "
	                "Aquila to Cygnus. Farther from the middle the band is blue-white and fainter. It is dimmer and "
	                "redder near the horizon. Small, very faint pink patches show at the Lagoon Nebula and over it.",
	    .environment = {.hour = 3.5f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .auroraStrength = 0.0f,
	                    .moonDate = k_EquinoxNewMoonDate},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 0.0f}, .look = {-104.0f, 140.0f, -386.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the noctilucent clouds and the blue hour of the air model
	all.push_back({
	    .id = "sky.noctilucent",
	    .name = "Noctilucent clouds at dusk",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 18:45, with the sun 9 degrees under the horizon, under a clear sky. The "
	                   "noctilucent clouds show at full strength whatever the night. The camera is low on the land and "
	                   "looks west, towards the sun, a little up.",
	    .expected = "Thin silver-blue bands and small billows of cloud fill a low part of the western sky, over the last "
	                "glow of the sunset, and the darker sky round them. They are brightest near the horizon and towards "
	                "the sun. They drift slowly. They are gone overhead, where the earth's shadow covers them.",
	    .environment = {.hour = 18.75f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .noctilucent = 1.0f},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 0.0f}, .look = {-400.0f, 70.0f, 0.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the jellyfish in the deep sea
	all.push_back({
	    .id = "sea.jellyfish_deep",
	    .name = "Jellyfish in the deep sea at night",
	    .facet = Facet::Sky,
	    .description = "Midnight, the clock stopped, under a clear sky. The camera is 31 under the sea in the testbed's "
	                   "deep sea in the north-east corner of the map, where the sea bed is about 40 deep, and looks "
	                   "level at a place 4 units away where a jellyfish rises.",
	    .expected = "Dark water, with the soft blue-green glow of jellyfish round the camera. They beat their bells and "
	                "drift slowly up. One rises through the middle of the view 4 units away about once in 50 seconds; "
	                "others show farther away. Their glow keeps its colour and fades with distance.",
	    .environment = {.hour = 0.0f, .clockRuns = false, .dispenserGrid = false, .cloudCover = static_cast<uint8_t>(1)},
	    .framing =
	        {.shot = Shot::Placed, .eye = {1906.1f, -31.0f, 1907.85f}, .look = {1908.92f, -31.0f, 1910.65f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the pools of the jellyfish's light on the deep sea bed
	all.push_back({
	    .id = "sea.jellyfish_bed",
	    .name = "Pools of jellyfish light on the deep sea bed at night",
	    .facet = Facet::Sky,
	    .description = "Midnight, the clock stopped, under a clear sky. The camera is 35 under the sea in the testbed's "
	                   "deep sea in the north-east corner of the map, about 5 units over the sea bed, and looks down at "
	                   "the bed under a jellyfish 4 units away.",
	    .expected = "A dark sea bed with soft blue-green pools of light under the jellyfish near the camera. Each pool is a "
	                "few units across, brightest under its jellyfish, and fades smoothly at its edge. It pulses with the "
	                "beat of the bell and moves as the jellyfish rises. A jellyfish that rises far up leaves only a faint "
	                "pool.",
	    .environment = {.hour = 0.0f, .clockRuns = false, .dispenserGrid = false, .cloudCover = static_cast<uint8_t>(1)},
	    .framing =
	        {.shot = Shot::Placed, .eye = {1903.0f, -35.0f, 1904.0f}, .look = {1908.92f, -40.0f, 1910.65f}, .hold = true},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.ozone_twilight",
	    .name = "The blue hour",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 18:30, with the sun 6 degrees under the horizon, under a clear sky with no "
	                   "noctilucent clouds. The camera is low on the land and looks west, about 20 degrees up.",
	    .expected = "The upper sky is a deep blue, not grey or yellow: the ozone takes the red and the green "
	                "out of the sun's light that goes through the high air. Low in the west a band of warm glow stays "
	                "over the horizon. The east is darker, with the earth's shadow low over the horizon.",
	    .environment = {.hour = 18.5f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .noctilucent = 0.0f},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 0.0f}, .look = {-400.0f, 150.0f, 0.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the camera that goes round the planet
	all.push_back({
	    .id = "space.orbit_navigation",
	    .name = "The hand turns the planet from space",
	    .facet = Facet::Sky,
	    .description = "Noon with the clock stopped. The camera is 15000 km over the sea a little to the south west of "
	                   "the island and looks down at the planet's middle. The scenario plays the hand by itself. After "
	                   "2 seconds the hand drags the planet down the screen four times, from the middle of the screen "
	                   "about 90 pixels down, to go north over the pole. Then the wheel turns towards the screen one "
	                   "notch each half second, 26 notches, to go down to the island.",
	    .expected = "The planet stays in the middle of the screen. The point that the hand grips stays under the cursor, "
	                "and the camera goes round the planet past the pole with no flip and no roll. Each wheel notch takes "
	                "the camera a fifth nearer to the sea. From 400 km to 200 km up the view turns from the planet's middle "
	                "to the normal camera, with no jump, and the camera comes down at the point under the middle of the "
	                "screen.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {-300000.0f, 1.5e7f, -300000.0f}, .look = {0.0f, 0.0f, 0.0f}},
	    .objects = TreesToTheEast(),
	    .commands = OrbitPath(),
	});

	// EXPERIMENT (not for merge): the planet from far round it, where the eye is under the sea's level
	all.push_back({
	    .id = "space.far_side",
	    .name = "The planet from its far side",
	    .facet = Facet::Sky,
	    .description = "Noon with the clock stopped. The camera is 15000 km over the planet, 150 degrees round from the "
	                   "island over the north pole, and looks at the planet's middle. The eye is far under the sea's "
	                   "level. Drag the planet with the hand to turn it, and turn the wheel to go down to the point under "
	                   "the middle of the screen.",
	    .expected = "The whole planet shows: the sea ball, the clouds from the planet's weather map, the air's thin limb "
	                "and the night side, which is dark with faint clouds in the moon's light. The sun is behind the "
	                "planet, so its glare shows only past the limb. Under the water the view is not blue. The wheel "
	                "takes the camera down to the open sea at that point, where it is night, with no island in sight.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {7173000.0f, -2.361e7f, 7173000.0f}, .look = {2560.0f, -6046079.0f, 2560.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the far day side of the planet while the island has its night
	all.push_back({
	    .id = "space.day_night_line",
	    .name = "The far day side at the island's midnight",
	    .facet = Facet::Sky,
	    .description = "Midnight with the clock stopped. The camera is 15000 km over the planet, 150 degrees round from "
	                   "the island over the north pole, and looks at the planet's middle, where it is day.",
	    .expected = "The side of the planet under the camera is in full daylight: a blue-green sea with bright white clouds "
	                "and the sun's glint. It is not dim in the moon's light of the island. Where the sun is low, the "
	                "light goes warm, then the night side is dark.",
	    .environment = {.hour = 0.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {7173000.0f, -2.361e7f, 7173000.0f}, .look = {2560.0f, -6046079.0f, 2560.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the camera low over the open sea far from the island
	all.push_back({
	    .id = "space.far_sea",
	    .name = "The open sea 600 km from the island",
	    .facet = Facet::Sky,
	    .description = "Noon with the clock stopped. The camera is 300 units over the open sea, 600 km north of the island, "
	                   "and looks along the sea.",
	    .expected = "No island shows: it is far over the horizon. The sea curves away to its own horizon as round the "
	                "island, and the waves near the eye are sharp, with no noise.",
	    .environment = {.hour = 12.0f, .clockRuns = false, .dispenserGrid = false},
	    .framing = {.shot = Shot::Placed, .eye = {426824.0f, 300.0f, 426824.0f}, .look = {428238.0f, 0.0f, 428238.0f}},
	    .objects = TreesToTheEast(),
	});

	// EXPERIMENT (not for merge): the stars of the catalogue at their true places on a clear moonless night
	all.push_back({
	    .id = "sky.constellations",
	    .name = "The northern stars on a moonless night",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 21:00 at the equinox on a night with a new moon, under a clear sky. The "
	                   "camera stands 10 up on the land and looks north, 48 degrees up.",
	    .expected = "Many stars of different brightness and colour, crisp and small, with no grid and no blocks. Polaris "
	                "is 40 degrees over the north horizon. The Plough is high on the right of Polaris, Cassiopeia is low "
	                "on its left. The stars near the horizon are dimmer and redder and twinkle; the stars high up do not "
	                "twinkle.",
	    .environment = {.hour = 21.0f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .moonDate = k_EquinoxNewMoonDate},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 0.0f}, .look = {473.0f, 753.0f, 473.0f}},
	    .objects = TreesToTheEast(),
	});

	all.push_back({
	    .id = "sky.orion",
	    .name = "Orion in the south west on a moonless night",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 21:00 at the equinox on a night with a new moon, under a clear sky. The "
	                   "camera stands 10 up on the land and looks west south west, 28 degrees up.",
	    .expected = "Orion stands in the middle of the view: the orange Betelgeuse at about 38 degrees up, the blue-white "
	                "Rigel at about 19 degrees up, and the three stars of the belt between them. Sirius, the brightest "
	                "star, is low on the left. The low stars are dimmer, redder and twinkle.",
	    .environment = {.hour = 21.0f,
	                    .clockRuns = false,
	                    .dispenserGrid = false,
	                    .cloudCover = static_cast<uint8_t>(1),
	                    .moonDate = k_EquinoxNewMoonDate},
	    .framing = {.shot = Shot::Placed, .eye = {0.0f, 10.0f, 0.0f}, .look = {-853.0f, 479.0f, 229.0f}},
	    .objects = TreesToTheEast(),
	});

	// Day sky (experiment-sky-day-1). EXPERIMENT (not for merge): the day sky's scenarios. Each stands at the March
	// equinox, so that the sun has the same path for each date of the calendar.
	using graphics::day_sky::Controls;
	using graphics::solar_eclipse::Kind;
	using graphics::solar_eclipse::Trigger;
	static constexpr int64_t k_Equinox = 1773964800;
	static constexpr float k_NoFront = 80.0f;
	const auto dayScenario = [&all](std::string_view id, std::string_view name, std::string_view description,
	                                std::string_view expected, Environment environment, glm::vec3 eye, glm::vec3 look) {
		environment.clockRuns = false;
		environment.dispenserGrid = false;
		environment.moonDate = environment.moonDate.value_or(k_Equinox);
		// A scenario that does not ask for high clouds has no weather front near, so its sky stays clear high up
		auto controls = environment.daySky.value_or(graphics::day_sky::Controls {});
		controls.hoursToFront = controls.hoursToFront.value_or(k_NoFront);
		environment.daySky = controls;
		all.push_back({
		    .id = id,
		    .name = name,
		    .facet = Facet::Sky,
		    .description = description,
		    .expected = expected,
		    .environment = environment,
		    .framing = {.shot = Shot::Placed, .eye = eye, .look = look, .hold = true},
		    .objects = TreesToTheEast(),
		});
	};
	dayScenario("sky.sun_golden_morning", "The golden light of an early morning",
	            "The clock stands at 06:30 at the equinox, with the sun 6 degrees over the horizon in the east, under a "
	            "clear sky. The camera is low on the land and looks towards the sun.",
	            "The sun is a warm gold disc with a soft glow. The sky round it is gold and peach, and goes to a clear "
	            "blue overhead. The land and the trees take a warm, low light with long shadows.",
	            {.hour = 6.5f, .cloudCover = static_cast<uint8_t>(1)}, {0.0f, 10.0f, 0.0f}, {514.0f, 90.0f, -608.0f});
	dayScenario("sky.sun_pink_sunset", "A red and pink sunset",
	            "The clock stands at 17:50 at the equinox, with the sun 2 degrees over the horizon in the west, under "
	            "a clear sky. The camera is low on the land and looks towards the sun.",
	            "The sun is a deep orange-red disc low over the horizon. The sky over it is orange and red, and goes "
	            "through a pink band to a deep blue higher up.",
	            {.hour = 17.83f, .cloudCover = static_cast<uint8_t>(1)}, {0.0f, 10.0f, 0.0f}, {-584.0f, 60.0f, 544.0f});
	dayScenario("sky.day_belt_of_venus", "The Belt of Venus over the earth's shadow",
	            "The clock stands at 18:18 at the equinox, with the sun 4 degrees under the horizon in the west, under a "
	            "clear sky. The camera is low on the land and looks east, away from the sunset, 8 degrees up.",
	            "Low over the eastern horizon a dark blue-grey band is the earth's shadow. Over it, a pink band (the "
	            "Belt of Venus) goes along the horizon, and over that the sky is a deep blue.",
	            {.hour = 18.3f, .cloudCover = static_cast<uint8_t>(1)}, {0.0f, 10.0f, 0.0f}, {536.0f, 120.0f, -592.0f});
	dayScenario(
	    "sky.solar_eclipse_total", "The corona at a total eclipse of the sun",
	    "The clock stands at 13:00 under a clear sky. A total eclipse of the sun stands still at its greatest. "
	    "The camera is low on the land and looks at the sun, 48 degrees up.",
	    "The moon is a black disc in front of the sun. The pearl-white corona goes out round it, with long "
	    "streamers and small pink prominences at its edge. The sky is a dark blue, with an orange glow round "
	    "the whole horizon, and the brightest stars show.",
	    {.hour = 13.0f, .cloudCover = static_cast<uint8_t>(1), .solarEclipse = Trigger {.kind = Kind::Total, .hold = 0.5}},
	    {0.0f, 10.0f, 0.0f}, {-498.0f, 602.0f, -205.0f});
	// The total eclipse of 12 August 2026 crosses Spain near the island's place (40 degrees north, 0 degrees east). The
	// sky calendar places the sun and the moon, and the eclipse comes from their real places.
	constexpr int64_t k_EclipseDay = 1786492800;
	dayScenario("sky.solar_eclipse_real", "The real total eclipse of 12 August 2026",
	            "The date is 12 August 2026 and the clock stands at 18:32, the moment of the greatest eclipse at the "
	            "island. The sun is 4 degrees over the horizon in the west. No debug control starts this eclipse.",
	            "The moon covers all of the sun low in the west. The corona shows round the black moon, the sky goes "
	            "dark blue and the land goes dark as at dusk.",
	            {.hour = 18.5424f, .cloudCover = static_cast<uint8_t>(1), .moonDate = k_EclipseDay}, {0.0f, 10.0f, 0.0f},
	            {-390.0f, 70.0f, 696.0f});
	dayScenario("sky.solar_eclipse_real_partial", "The partial phase of the real eclipse of 12 August 2026",
	            "The date is 12 August 2026 and the clock stands at 18:18, 14 minutes before the greatest eclipse at "
	            "the island. The sun is 7 degrees over the horizon in the west.",
	            "The moon covers a part of the sun, and the sun shows as a thick crescent. The sky is a little dimmer "
	            "than on a usual evening.",
	            {.hour = 18.3f, .cloudCover = static_cast<uint8_t>(1), .moonDate = k_EclipseDay}, {0.0f, 10.0f, 0.0f},
	            {-415.0f, 108.0f, 677.0f});
	dayScenario("sky.solar_eclipse_partial", "A partial eclipse of the sun",
	            "The clock stands at 13:00 under a clear sky. A partial eclipse of the sun with a magnitude of 0.8 stands "
	            "still at its greatest. The camera looks at the sun, 48 degrees up.",
	            "The moon covers the upper part of the sun, which shows as a bright crescent. The sky is a little dimmer "
	            "than on a usual day and shows no corona.",
	            {.hour = 13.0f,
	             .cloudCover = static_cast<uint8_t>(1),
	             .solarEclipse = Trigger {.kind = Kind::Partial, .magnitude = 0.8, .hold = 0.5}},
	            {0.0f, 10.0f, 0.0f}, {-498.0f, 602.0f, -205.0f});
	dayScenario(
	    "sky.solar_eclipse_passage", "The moon goes across the sun",
	    "The clock stands at 13:00 under a clear sky. A total eclipse of the sun starts and ends in 90 seconds. "
	    "The camera looks at the sun, 48 degrees up.",
	    "The moon comes in from one side and covers more of the sun. The sky goes dark in the last seconds, the "
	    "corona and the stars show for some seconds, and then the sun comes back.",
	    {.hour = 13.0f, .cloudCover = static_cast<uint8_t>(1), .solarEclipse = Trigger {.kind = Kind::Total, .seconds = 90.0}},
	    {0.0f, 10.0f, 0.0f}, {-498.0f, 602.0f, -205.0f});
	dayScenario("sky.day_rainbow", "A rainbow opposite a low sun in a shower",
	            "The clock stands at 16:30 at the equinox, with the sun 17 degrees up in the west. A shower falls in the "
	            "east. The camera is low on the land and looks east, away from the sun, 20 degrees up.",
	            "A rainbow goes over the eastern sky, red on the outside and violet inside, its top about 25 degrees up. "
	            "The sky inside the bow is lighter. A faint secondary bow with its colours the other way round is "
	            "outside it, and the sky between the two bows is darker.",
	            {.hour = 16.5f, .cloudCover = static_cast<uint8_t>(2), .daySky = Controls {.showerRain = 0.8f}},
	            {0.0f, 10.0f, 0.0f}, {660.0f, 290.0f, -383.0f});
	dayScenario("sky.weather_cirrus", "Cirrus a day before a front",
	            "The clock stands at 10:30 at the equinox under a clear sky, 22 hours before the next front. The camera "
	            "is low on the land and looks south, 35 degrees up.",
	            "Thin white threads and hooks of cirrus go across the blue sky high up, drawn out by the high wind. "
	            "They move slowly.",
	            {.hour = 10.5f, .cloudCover = static_cast<uint8_t>(1), .daySky = Controls {.hoursToFront = 22.0f}},
	            {0.0f, 10.0f, 0.0f}, {-460.0f, 480.0f, -460.0f});
	dayScenario("sky.weather_mackerel", "A mackerel sky before a front",
	            "The clock stands at 15:00 at the equinox under a clear sky, 9 hours before the next front. The camera "
	            "is low on the land and looks south east, 35 degrees up.",
	            "Rows of small, round, white cloudlets cover a part of the sky high up, like the scales of a fish. Each "
	            "cloudlet is brighter on the side of the sun. Thin cirrus is over them.",
	            {.hour = 15.0f, .cloudCover = static_cast<uint8_t>(1), .daySky = Controls {.hoursToFront = 9.0f}},
	            {0.0f, 10.0f, 0.0f}, {0.0f, 480.0f, -650.0f});
	dayScenario("sky.weather_far_storm", "A far thunderstorm at dusk",
	            "The clock stands at 19:00 at the equinox, with the sun 10 degrees under the horizon, under a clear sky. "
	            "A far thunderstorm stands on the eastern horizon. The camera is low on the land and looks east.",
	            "A tall storm cloud with a flat anvil stands on the horizon. Its top keeps a little of the sunset's "
	            "light. Quick flashes light it from inside, some seconds apart, with no thunder.",
	            {.hour = 19.0f, .cloudCover = static_cast<uint8_t>(1), .daySky = Controls {.farStorm = 1.0f}},
	            {0.0f, 10.0f, 0.0f}, {640.0f, 70.0f, -760.0f});
	dayScenario("sky.weather_valley_fog", "The valley fog of a morning",
	            "The clock stands at 06:20 at the equinox, at sunrise, under a clear sky after a calm night. The camera "
	            "is 120 over the land and looks down across the low ground.",
	            "A white fog fills the low ground and lies over the water, with the hills and the trees out of it. The "
	            "low sun lights the top of the fog. The clock does not run, so the fog stays.",
	            {.hour = 6.33f, .cloudCover = static_cast<uint8_t>(1), .daySky = Controls {.valleyFog = 1.0f}},
	            {0.0f, 120.0f, 0.0f}, {600.0f, 0.0f, -300.0f});
	dayScenario(
	    "sky.weather_hot_haze", "The haze of a hot afternoon",
	    "The clock stands at 15:00 at the equinox on a hot, dry day under a clear sky. The camera is low on the "
	    "land and looks out to the far land and the sea.",
	    "A warm, pale haze softens the far land, and the horizon is white-blue, not deep blue.",
	    {.hour = 15.0f, .cloudCover = static_cast<uint8_t>(1), .daySky = Controls {.heat = 1.0f, .hoursSinceRain = 72.0f}},
	    {0.0f, 20.0f, 0.0f}, {-700.0f, 40.0f, -700.0f});
	dayScenario(
	    "sky.weather_after_rain", "Clear air and mist after rain",
	    "The clock stands at 15:00 at the equinox, 40 minutes after rain, under a clear sky. The camera is low "
	    "on the land and looks out to the far land and the sea, as in sky.weather_hot_haze.",
	    "The air is clear: the far land is sharp and the sky is a deep blue down to the horizon. A thin, low "
	    "mist rises from the wet land in the sun.",
	    {.hour = 15.0f, .cloudCover = static_cast<uint8_t>(1), .daySky = Controls {.heat = 0.0f, .hoursSinceRain = 0.66f}},
	    {0.0f, 20.0f, 0.0f}, {-700.0f, 40.0f, -700.0f});
	dayScenario("sky.day_god_rays", "God rays through the clouds at dawn",
	            "The clock stands at 07:00 at the equinox, with the sun 11 degrees up in the east, under broken clouds. "
	            "The camera is low on the land and looks towards the sun.",
	            "Shafts of sunlight come down through the gaps in the clouds and fan out from the sun. They are bright "
	            "in the morning haze.",
	            {.hour = 7.0f, .cloudCover = static_cast<uint8_t>(3)}, {0.0f, 10.0f, 0.0f}, {565.0f, 160.0f, -801.0f});

	AddNightSkyScenarios(all);
}
