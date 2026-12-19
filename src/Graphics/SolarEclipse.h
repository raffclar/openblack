/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>
#include <string_view>

#include <glm/vec3.hpp>

/// EXPERIMENT (not for merge): the solar eclipses. The dates come from the method of Meeus ("Astronomical Algorithms",
/// chapter 54), so that each eclipse comes on its real date. What the eye on the island sees comes from the places of
/// the sun and the moon on the sky: how much of the sun the moon covers, how dark the sky gets, and the corona at
/// totality. A debug control can start an eclipse now.
namespace openblack::graphics::solar_eclipse
{

/// The kind of a solar eclipse
enum class Kind : uint8_t
{
	/// The shadow of the moon misses the Earth: the moon covers only a part of the sun
	Partial,
	/// The moon is too small to cover the sun: a ring of the sun stays
	Annular,
	/// The moon covers all of the sun on a narrow path
	Total,
	/// Annular on a part of the path and total on the other part
	Hybrid,
};

[[nodiscard]] std::string_view KindName(Kind kind);

/// Gives the kind for a name ("partial", "annular", "total", "hybrid"), or nothing
[[nodiscard]] std::optional<Kind> ParseKind(std::string_view name);

/// A solar eclipse on the Earth
struct Eclipse
{
	/// The number of the new moon, 0 for the new moon of 2000 January 6
	int64_t lunation {0};
	/// The Julian day of the greatest eclipse, in the time of the Earth's turn (UT)
	double greatest {0.0};
	Kind kind {Kind::Partial};
	/// The least distance of the axis of the moon's shadow from the middle of the Earth, in radii of the Earth.
	/// It is positive when the axis goes north of the middle.
	double gamma {0.0};
	/// The part of the sun's diameter that the moon covers at the greatest eclipse
	double magnitude {0.0};
};

/// Gives the solar eclipse at a new moon, or nothing when that new moon has no solar eclipse
[[nodiscard]] std::optional<Eclipse> AtLunation(int64_t lunation);

/// Gives the first solar eclipse after a Julian day (UT), and the last one at or before it
[[nodiscard]] Eclipse Next(double julianDay);
[[nodiscard]] Eclipse Previous(double julianDay);

/// The area that two discs share, for their radii and the distance between their middles
[[nodiscard]] double DiscOverlap(double r1, double r2, double distance);

/// The light at the edge of the sun's disc is 1 - k_LimbDarkening of the light at its middle
inline constexpr double k_LimbDarkening = 0.6;

/// The eclipse as the eye sees it
struct Local
{
	/// The part of the sun's diameter that the moon covers, 0 when they do not touch
	double magnitude {0.0};
	/// The part of the sun's disc that the moon covers
	double obscuration {0.0};
	/// The part of the sun's light that stays, with the dark edge of the sun
	double light {1.0};
	bool total {false};
	bool annular {false};
	/// The corona, 0 to 1. It shows in the last moments before totality.
	double corona {0.0};
	/// How dark the sky is, 0 for no change to 1 at totality. With a high value the stars show.
	double darkness {0.0};
};

/// The eclipse that the eye sees, for the angle between the middles of the sun and the moon and their radii (all in the
/// same unit)
[[nodiscard]] Local LocalFor(double separation, double sunRadius, double moonRadius);

/// An eclipse that a debug control starts now. The moon goes across the sun in `seconds`.
struct Trigger
{
	Kind kind {Kind::Total};
	/// For a partial eclipse: the magnitude at the greatest eclipse, 0 to 1
	double magnitude {0.75};
	double seconds {120.0};
	/// The eclipse stands still at this time of it (0 to 1, see TriggerAt), for a picture; none to let it run
	std::optional<double> hold;
};

/// A triggered eclipse and the seconds of the game when it started
struct Started
{
	Trigger trigger;
	float startSeconds {0.0f};
};

/// The place of the moon in a triggered eclipse, in radii of the sun from the middle of the sun
struct TriggerPlace
{
	/// Along the moon's path and across it
	double along {0.0};
	double across {0.0};
	/// The radius of the moon divided by the radius of the sun
	double moonRatio {1.0};
};

/// Gives the place of the moon at a time of a triggered eclipse: at 0 the moon touches the sun, at 0.5 the eclipse is
/// greatest, and at 1 it ends
[[nodiscard]] TriggerPlace TriggerAt(const Trigger& trigger, double progress);

/// The angular radius of the sun, in radians, at its mean distance
inline constexpr double k_SunRadius = 0.004652;

/// The direction to the moon's middle in a triggered eclipse, for the direction to the sun and a place of the moon.
/// The moon moves from the west to the east of the sun, a little up.
[[nodiscard]] glm::vec3 TriggerMoonTowards(glm::vec3 sunTowards, const TriggerPlace& place);

} // namespace openblack::graphics::solar_eclipse
