/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>

#include <algorithm>

#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include "Graphics/NightSky.h"
#include "Graphics/SkyCalendar.h"
#include "TestbedScenarioRegistry.h"

using namespace openblack;
using namespace openblack::testbed_scenarios;
namespace calendar = openblack::graphics::sky_calendar;
namespace night = openblack::graphics::night_sky;

namespace
{
/// The days of the nights of the scenarios, as Unix times of their starts
constexpr int64_t k_VenusEvening = 1786752000;      // 2026-08-15: Venus at its greatest angle from the sun
constexpr int64_t k_TotalLunarEclipse = 1892419200; // 2029-12-20: a total eclipse of the moon, high over the island
constexpr int64_t k_FullMoonApril = 1775088000;     // 2026-04-02: a full moon
constexpr int64_t k_Perseids = 1786492800;          // 2026-08-12: the peak of the Perseids, with a new moon
constexpr int64_t k_HuntersMoon = 1792972800;       // 2026-10-26: the hunter's moon
constexpr int64_t k_SpringNewMoon = 1773878400;     // 2026-03-19: a new moon near the March equinox
constexpr int64_t k_Midsummer = 1782000000;         // 2026-06-21: the June solstice

constexpr glm::vec3 k_Eye {0.0f, 10.0f, 0.0f};

/// A camera low on the land that looks at a point. Each point is 1000 from the camera, in the direction of an event
/// in the sky. The world's north is along +x and +z, and the world's east is along +x and -z.
Framing LookAt(glm::vec3 look)
{
	return {.shot = Shot::Placed, .eye = k_Eye, .look = look};
}

/// The moment of a scenario's clock on a date
calendar::SkyTime At(int64_t date, float hour)
{
	return {.julianDay = calendar::JulianDay(date, 0, hour)};
}

/// A camera that looks in a direction of the world
Framing LookTowards(glm::vec3 direction)
{
	return LookAt(k_Eye + glm::normalize(direction) * 1000.0f);
}

/// A camera that looks along the compass direction of a thing in the sky, a number of degrees over the horizon
Framing LookAbove(glm::vec3 direction, float degrees)
{
	const glm::vec3 flat = glm::normalize(glm::vec3(direction.x, 0.0f, direction.z));
	const float angle = glm::radians(degrees);
	return LookTowards(flat * std::cos(angle) + glm::vec3(0.0f, std::sin(angle), 0.0f));
}

/// A camera that looks a number of degrees under a thing in the sky, so that the thing shows over the hand in the
/// middle of the screen
Framing LookUnder(glm::vec3 direction, float degrees)
{
	const glm::vec3 towards = glm::normalize(direction);
	const float height = std::asin(std::clamp(towards.y, -1.0f, 1.0f));
	return LookAbove(towards, glm::degrees(height) - degrees);
}

/// The direction in the world of Venus at a moment
glm::vec3 VenusTowards(const calendar::SkyTime& time)
{
	const auto planets = night::PlanetsAt(time.julianDay);
	const glm::mat3 catalogueToWorld = glm::transpose(calendar::WorldToCatalogue(time));
	return catalogueToWorld * glm::vec3(planets.at(static_cast<size_t>(night::Planet::Venus)).direction);
}

Environment Night(float hour, int64_t date)
{
	// The sky is the subject: the player is neutral, and the land has no things that hide the sky. The cursor, and so
	// the hand, stays in the corner of the window.
	return {.hour = hour,
	        .clockRuns = false,
	        .dispenserGrid = false,
	        .playerAlignment = 0.0f,
	        .cursor = glm::vec2(0.99f, 0.99f),
	        .cloudCover = static_cast<uint8_t>(1),
	        .auroraStrength = 0.0f,
	        .moonDate = date};
}
} // namespace

void testbed_scenarios::AddNightSkyScenarios(std::vector<Scenario>& all)
{
	// EXPERIMENT (not for merge): the planets at their real places
	all.push_back({
	    .id = "sky.planets",
	    .name = "Venus at dusk",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 20:00 on 15 August 2026, when Venus is at its greatest angle east of the sun. "
	                   "The sun is about 10 degrees under the horizon. The camera is low on the land and looks a "
	                   "little under Venus.",
	    .expected = "Venus is a bright, steady, white-yellow point low in the west, brighter than every star. It does "
	                "not twinkle as the low stars do.",
	    .environment = Night(20.0f, k_VenusEvening),
	    .framing = LookUnder(VenusTowards(At(k_VenusEvening, 20.0f)), 8.0f),
	});

	// EXPERIMENT (not for merge): a real eclipse of the moon on its real date
	all.push_back({
	    .id = "sky.lunar_eclipse_total",
	    .name = "The total eclipse of the moon of 20 December 2029",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 22:42 on 20 December 2029, the greatest eclipse. The camera "
	                   "looks a little under the moon.",
	    .expected = "The moon is deep in the earth's shadow: a dim copper-red disc, darker on one side and orange near the "
	                "edge of the shadow. The night is darker than on a full moon, and many more stars and the Milky Way "
	                "show round the moon.",
	    .environment = Night(22.7f, k_TotalLunarEclipse),
	    .framing = LookUnder(calendar::MoonTowards(At(k_TotalLunarEclipse, 22.7f)), 12.0f),
	});

	all.push_back({
	    .id = "sky.lunar_eclipse_now",
	    .name = "An eclipse of the moon that the debug key starts",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 23:30 on the full moon of 2 April 2026, and the debug eclipse starts (as Shift "
	                   "and F12 start it). The earth's shadow crosses the moon in two minutes. The camera looks a little "
	                   "under the moon.",
	    .expected = "The penumbra first dims the east edge of the moon a little. Then the dark umbra moves across the "
	                "face, with a thin turquoise band at its edge. At the middle the whole moon is a dim copper red and "
	                "the stars come out. Then the shadow leaves on the other side.",
	    .environment =
	        [] {
		        auto environment = Night(23.5f, k_FullMoonApril);
		        environment.lunarEclipse = true;
		        return environment;
	        }(),
	    .framing = LookUnder(calendar::MoonTowards(At(k_FullMoonApril, 23.5f)), 12.0f),
	});

	// EXPERIMENT (not for merge): the shooting stars
	all.push_back({
	    .id = "sky.meteor_perseids",
	    .name = "The Perseids at their peak",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 23:30 on 12 August 2026, the peak of the Perseids, with a new moon. The "
	                   "camera looks north east, 45 degrees up, towards the radiant in Perseus.",
	    .expected = "Every minute or two a shooting star crosses the view, away from a point low in the north east. Most "
	                "are faint and fast and white-green. A bright one leaves a green glow on its path for a second or "
	                "two.",
	    .environment = Night(23.5f, k_Perseids),
	    .framing = LookAt({707.1f, 707.1f, 0.0f}),
	});

	all.push_back({
	    .id = "sky.meteor_storm",
	    .name = "A storm of meteors that the debug key starts",
	    .facet = Facet::Sky,
	    .description = "As sky.meteor_perseids, and a storm of meteors at a rate of 20000 an hour starts for a minute (as "
	                   "Control and F12 start it).",
	    .expected = "Many shooting stars cross the view each second, all away from the same point. The bright ones have "
	                "an orange to white-green head and a streak behind it, and some leave a green train.",
	    .environment =
	        [] {
		        auto environment = Night(23.5f, k_Perseids);
		        environment.meteorBurst = true;
		        return environment;
	        }(),
	    .framing = LookAt({707.1f, 707.1f, 0.0f}),
	});

	// EXPERIMENT (not for merge): the hunter's moon
	all.push_back({
	    .id = "sky.lunar_hunters_moon",
	    .name = "The hunter's moon as it rises",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 17:54 on 26 October 2026, the hunter's moon. The full moon comes up in the "
	                   "east soon after sunset. The camera looks towards the moon, 4 degrees over the horizon.",
	    .expected = "A big orange full moon stands just over the horizon. It looks larger than the moon high in the sky "
	                "(the moon illusion) and it is dimmer and redder through the thick air near the horizon.",
	    .environment = Night(17.9f, k_HuntersMoon),
	    .framing = LookAbove(calendar::MoonTowards(At(k_HuntersMoon, 17.9f)), 4.0f),
	});

	// EXPERIMENT (not for merge): the faint lights
	all.push_back({
	    .id = "sky.night_zodiacal",
	    .name = "The zodiacal light on a spring evening",
	    .facet = Facet::Sky,
	    .description =
	        "The clock stands at 20:30 on 19 March 2026, a new moon near the equinox, when the ecliptic "
	        "stands steep over the west after dusk. The camera looks towards the sun under the west horizon, 20 degrees up.",
	    .expected = "A faint cone of warm white light rises from the west horizon and leans to the left along the "
	                "ecliptic, through Taurus towards the Pleiades. It is brightest and widest near the horizon.",
	    .environment = Night(20.5f, k_SpringNewMoon),
	    .framing = LookAbove(calendar::SunTowards(At(k_SpringNewMoon, 20.5f)), 20.0f),
	});

	all.push_back({
	    .id = "sky.night_halo",
	    .name = "The 22 degree halo round the full moon",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 23:30 on the full moon of 2 April 2026, and the debug choice shows the halo "
	                   "of thin high cloud at full strength. The camera looks a little under the moon.",
	    .expected = "A large faint ring of light goes round the moon at 22 degrees, a sharp red inside edge and a soft "
	                "white outside. The sky inside the ring is a little darker than outside it.",
	    .environment =
	        [] {
		        auto environment = Night(23.5f, k_FullMoonApril);
		        environment.moonOptics = static_cast<uint8_t>(1);
		        return environment;
	        }(),
	    .framing = LookUnder(calendar::MoonTowards(At(k_FullMoonApril, 23.5f)), 12.0f),
	});

	all.push_back({
	    .id = "sky.night_corona",
	    .name = "The coronae round the full moon in mist",
	    .facet = Facet::Sky,
	    .description = "As sky.night_halo, with the coronae of the drops of mist in place of the halo.",
	    .expected = "Small rings of colour close round the moon, a few degrees across: a bright blue-white glow next to "
	                "the moon, then a red-brown ring, then a fainter blue and red ring.",
	    .environment =
	        [] {
		        auto environment = Night(23.5f, k_FullMoonApril);
		        environment.moonOptics = static_cast<uint8_t>(2);
		        return environment;
	        }(),
	    .framing = LookUnder(calendar::MoonTowards(At(k_FullMoonApril, 23.5f)), 12.0f),
	});

	all.push_back({
	    .id = "sky.night_satellites",
	    .name = "Satellites on a summer night",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 22:30 on 21 June 2026, when the sun is not far under the horizon, so the "
	                   "satellites high up stay in the sunlight. The debug choice gives ten times more satellites. The "
	                   "camera looks high up in the south.",
	    .expected = "Steady points of light move slowly across the stars, each in a straight line for some minutes. They "
	                "do not twinkle or blink.",
	    .environment =
	        [] {
		        auto environment = Night(22.5f, k_Midsummer);
		        environment.manySatellites = true;
		        return environment;
	        }(),
	    .framing = LookAt({-234.6f, 965.9f, -109.4f}),
	});

	all.push_back({
	    .id = "sky.night_town_glow",
	    .name = "The glow of the villages on a moonless night",
	    .facet = Facet::Sky,
	    .description = "The clock stands at 23:00 on 19 March 2026, a new moon, and the debug choice gives the glow of "
	                   "the villages at full strength. The camera looks north, 20 degrees up.",
	    .expected = "A warm orange glow lies on the low sky. Near the horizon fewer faint stars show through it; high up "
	                "the sky is as dark as before.",
	    .environment =
	        [] {
		        auto environment = Night(23.0f, k_SpringNewMoon);
		        environment.townGlow = 1.0f;
		        return environment;
	        }(),
	    .framing = LookAt({664.5f, 342.0f, 664.5f}),
	});
}
