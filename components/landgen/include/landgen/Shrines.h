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
#include <span>
#include <vector>

#include "landgen/Features.h"
#include "landgen/Formations.h"
#include "landgen/Settlement.h"

/// The shrines of the lands of the story: the statues and the trees that stand in some towns of a tribe, the shrine of
/// pillars on a summit of the third land and the sun temple with its grove on a hill of the fourth land
namespace openblack::landgen::shrines
{
/// The game's numbers of the features of the shrines
constexpr uint8_t k_AztecStatueFeature = 1;
constexpr uint8_t k_AztecSunTempleFeature = 2;
constexpr uint8_t k_EgyptianNeedleFeature = 4;
constexpr uint8_t k_TibetanLargePillarFeature = 8;

/// The shrines of the lands of the story that the generator copies
enum class Stamp : uint8_t
{
	/// The shrine on a summit of the third land: the large Tibetan pillar, four pillars of limestone, an avenue of
	/// copses with rocks, rows of bushes, cypresses, cedars, palms and boulders
	SummitShrine,
	/// The sun temple on a hill of the fourth land, with two large statues and a grove of bushes and oaks
	SunTempleGrove,
	/// The ring of six statues in front of the town centre of an Aztec town of the first land
	AztecCentreRing,
	/// The two statues in front of the creche of the same town
	AztecCrechePair,
	/// The large statue on the graveyard of the same town
	AztecGraveyardStatue,
	/// The two large statues next to a house of an Aztec town of the fourth land
	AztecHousePair,
	/// The two rows of three cypresses in the Tibetan town of the land of three gods
	TibetanCypressRows,
	/// The idol in the middle of an Aztec ring village: the large statue of the graveyard of the Aztec town of the first
	/// land
	AztecRingIdol,
	/// The idol in the middle of a Tibetan ring village: the large Tibetan pillar of the shrine on the summit of the third
	/// land
	TibetanRingIdol,
	/// The idol in the middle of an Egyptian ring village: the Egyptian needle, which no land of the story uses at this
	/// size
	EgyptianRingIdol,
};

/// A shrine on the land: its stamp, and its middle or the building that it stands at, in metres
struct Placed
{
	Stamp stamp;
	float x;
	float z;
};

/// A town of the land, with its buildings and fields
using TownList = std::span<const settlement::Town* const>;

struct Settings
{
	/// The shrines on a summit and the sun temples for each square kilometre of land. Without a value, the land gets
	/// the density of its land of the story.
	std::optional<float> summitShrinesPerKm2;
	std::optional<float> sunTemplesPerKm2;
	/// The distance between the points where a shrine on a summit or a sun temple can start, in corners
	float spacing {3.0f};
	/// When false, no town gets the statues or the trees of a town of the story
	bool towns {true};
};

struct Result
{
	std::vector<Placed> stamps;
};

/// The town of the story that a town copies its shrines from, for its tribe and a random number from 0 to below 1.
/// The four Aztec towns of the story and the five Tibetan towns of the story have an equal chance. Gives the index in
/// the list of the towns of the story of the tribe, or no value for a tribe with no shrines in its towns.
[[nodiscard]] std::optional<uint8_t> StoryTownOf(settlement::Tribe tribe, float unit);

/// The stamps of a town of the story, from its tribe and its index of StoryTownOf:
/// - the first Aztec town of the first land has the ring at its town centre, the pair at its creche and the statue on
///   its graveyard;
/// - the large Aztec town of the fourth land has the pair next to a house;
/// - the Tibetan town of the land of three gods has the rows of cypresses;
/// - the other Aztec and Tibetan towns of the story have no shrine.
[[nodiscard]] std::span<const Stamp> StampsOfStoryTown(settlement::Tribe tribe, uint8_t index);

/// The height in metres that the given share of the land corners is below. Only the corners at or below the highest
/// height of the lands of the story count, so that a high mountain does not lift the summits of the land out of the
/// heights where the shrines of the story stand.
[[nodiscard]] float HeightBelowShare(const features::Ground& ground, float share);

/// The circles that the shrines on the land cover, so that the fairy rings, the clumps and the lone pillars keep out of
/// them
[[nodiscard]] std::vector<formations::Circle> CirclesOf(const Result& result);

/// Puts the shrines on the land:
/// - Each Aztec town and each Tibetan town copies the shrines of one town of the story of its tribe. A statue or a
///   tree keeps its place and its turn next to the building of the copy, such as the town centre, so it turns with
///   the building. A copy goes only where each thing keeps the distance of the story from the other buildings and
///   fields, and out of the water and the paths. The rows of cypresses stand at the distance of the story from a
///   building of the town.
/// - A ring village gets the idol of its tribe at its middle, turned with its town centre, and no shrine of a town of
///   the story.
/// - A land like the third land of the story gets the shrine on a summit, and a land like the fourth land gets the sun
///   temple, with the density of its land of the story. The middle stands at least as high as the share of the land
///   that the shrine of the story stands above, on ground no steeper than under the shrine of the story, at least as
///   far from the sea and from the buildings as the shrine of the story. A copy removes the trees and rocks under it.
///
/// The towns must not change after this, because the shrines keep to their buildings. The same seed gives the same
/// shrines.
[[nodiscard]] Result Place(const features::Ground& ground, TownList towns, uint8_t storyLand,
                           std::vector<features::Feature>& placed, std::span<const formations::Circle> avoid, uint64_t seed,
                           const Settings& settings);
} // namespace openblack::landgen::shrines
