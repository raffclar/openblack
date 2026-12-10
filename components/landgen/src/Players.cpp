/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Players.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <optional>
#include <tuple>
#include <utility>

#include "landgen/Random.h"
#include "landgen/Stages.h"
#include "landgen/Terrain.h"

using namespace openblack::landgen;
using namespace openblack::landgen::players;

namespace
{
constexpr float k_MetresPerCorner = 10.0f;
constexpr float k_MetresPerAltitude = 0.67f;
/// A corner whose altitude rounds to this value or lower is under the water of the sea, as on the lands of the story
constexpr float k_WaterAltitude = 1.0f;

[[nodiscard]] float Distance(float ax, float az, float bx, float bz)
{
	const float dx = ax - bx;
	const float dz = az - bz;
	return std::sqrt((dx * dx) + (dz * dz));
}

/// True when the start at `place` is nearer than settings.templeGap to one of `others`
[[nodiscard]] bool NearATemple(Start place, std::span<const Start> others, const Settings& settings)
{
	const float gap = settings.templeGap / k_MetresPerCorner;
	return std::ranges::any_of(others, [&](const Start& other) { return Distance(place.x, place.z, other.x, other.z) < gap; });
}

/// The most rise or fall from the middle to the ground of the flat circle, in height units of 0.67 m
[[nodiscard]] float RoughnessAt(const Grid<float>& heights, const HeightCurve& curve, int x, int z, int reach)
{
	const float height = curve.UnitsOf(heights.At(x, z));
	float rough = 0.0f;
	for (int dx = -reach; dx <= reach; dx += 3)
	{
		for (int dz = -reach; dz <= reach; dz += 3)
		{
			rough = std::max(rough, std::fabs(curve.UnitsOf(heights.At(x + dx, z + dz)) - height));
		}
	}
	return rough;
}

/// True when the ground in `reach` corners of the corner x, z is on the flank of a mountain: a corner of the circle is
/// more than the limits of the settings higher or lower than the level in metres
[[nodiscard]] bool FlankIn(const Grid<float>& heights, const HeightCurve& curve, float level, int x, int z, int reach,
                           const Settings& settings)
{
	for (int dx = -reach; dx <= reach; ++dx)
	{
		for (int dz = -reach; dz <= reach; ++dz)
		{
			if ((dx * dx) + (dz * dz) > reach * reach || !heights.Contains(x + dx, z + dz))
			{
				continue;
			}
			const float metres = curve.MetresOf(heights.At(x + dx, z + dz));
			if (metres - level > settings.mostRiseMetres || level - metres > settings.mostFallMetres)
			{
				return true;
			}
		}
	}
	return false;
}

/// The corner of the temple of a start at the corner x, z
[[nodiscard]] std::pair<int, int> TempleCorner(int x, int z, Start templeOffset)
{
	return {static_cast<int>(std::lround(static_cast<float>(x) + templeOffset.x)),
	        static_cast<int>(std::lround(static_cast<float>(z) + templeOffset.z))};
}

/// The corners in this distance on each side of a corner give the scale of LowerNearGround at the corner
constexpr int k_SmoothReach = 8;

/// The most rise in metres over the level of a temple at a distance in metres from the temple. Between two distances of
/// settings.nearRises, the most rise goes up in a straight line. Past the last distance, it goes up by `farRise` metres
/// for each metre.
[[nodiscard]] float MostRiseAt(const Settings& settings, float farRise, float distance)
{
	const auto& rises = settings.nearRises;
	if (distance <= rises.front().radiusMetres)
	{
		return rises.front().mostMetres;
	}
	for (size_t i = 1; i < rises.size(); ++i)
	{
		if (distance <= rises[i].radiusMetres)
		{
			const float part = (distance - rises[i - 1].radiusMetres) / (rises[i].radiusMetres - rises[i - 1].radiusMetres);
			return rises[i - 1].mostMetres + (part * (rises[i].mostMetres - rises[i - 1].mostMetres));
		}
	}
	return rises.back().mostMetres + ((distance - rises.back().radiusMetres) * farRise);
}

/// The level of a temple in metres: the median height of the ground above the sea in the first distance of
/// settings.nearRises from the corner of the temple. The value is empty when no such ground is on the map.
[[nodiscard]] std::optional<float> TempleLevelAt(const Grid<float>& heights, const HeightCurve& curve, int templeX, int templeZ,
                                                 const Settings& settings)
{
	const auto inner = static_cast<int>(settings.nearRises.front().radiusMetres / k_MetresPerCorner);
	std::vector<float> ground;
	for (int dx = -inner; dx <= inner; ++dx)
	{
		for (int dz = -inner; dz <= inner; ++dz)
		{
			if ((dx * dx) + (dz * dz) <= inner * inner && heights.Contains(templeX + dx, templeZ + dz) &&
			    std::round(heights.At(templeX + dx, templeZ + dz)) > k_WaterAltitude)
			{
				ground.push_back(curve.MetresOf(heights.At(templeX + dx, templeZ + dz)));
			}
		}
	}
	if (ground.empty())
	{
		return std::nullopt;
	}
	const auto middle = ground.begin() + static_cast<std::ptrdiff_t>(ground.size() / 2);
	std::ranges::nth_element(ground, middle);
	return *middle;
}

/// The distance in corners from a temple at a level in metres that LowerNearGround can change. Past this distance, the
/// most height is above the highest ground of the curve.
[[nodiscard]] int LowerReach(const HeightCurve& curve, float level, float farRise, const Settings& settings)
{
	const auto& last = settings.nearRises.back();
	const float farthest = last.radiusMetres + (std::max(curve.HighestMetres() - level - last.mostMetres, 0.0f) / farRise);
	return static_cast<int>(farthest / k_MetresPerCorner) + 1;
}

/// The scale that puts a corner at its most height or lower: the most rise over the level, divided by the rise of the
/// corner. The value is 1 when the corner is not above its most height.
[[nodiscard]] float NeededScale(float metres, float level, float mostHeight)
{
	const float rise = metres - level;
	const float mostRise = mostHeight - level;
	return rise > mostRise && rise > 0.0f ? mostRise / rise : 1.0f;
}

/// The altitude of a corner at `metres` after LowerNearGround makes its height over the level smaller by `scale`
[[nodiscard]] float LoweredAltitude(const HeightCurve& curve, float metres, float level, float scale)
{
	return curve.AltitudeOf((level + ((metres - level) * scale)) / k_MetresPerUnit);
}

/// The rise over the run along one axis at the corner x, z, as Rises gives it. `at` gives the height in altitudes of a
/// corner of the map.
template <typename At>
[[nodiscard]] float RiseAlong(const At& at, int side, int x, int z, int dx, int dz)
{
	const int lowX = std::max(x - dx, 0);
	const int lowZ = std::max(z - dz, 0);
	const int highX = std::min(x + dx, side - 1);
	const int highZ = std::min(z + dz, side - 1);
	const int run = (highX - lowX) + (highZ - lowZ);
	if (run == 0)
	{
		return 0.0f;
	}
	return (at(highX, highZ) - at(lowX, lowZ)) * k_MetresPerAltitude / (static_cast<float>(run) * k_MetresPerCorner);
}

/// The ground of a start after LowerNearGround with this start alone, and the corners of the count whose test for flat
/// ground changed. A corner in the list is flat after the step and not flat before it, or the opposite. The list holds
/// only the corners outside the flat circle of the start, and it is in the order of the indices of the corners.
struct LoweredGround
{
	StartGround ground;
	std::vector<uint32_t> flips;
};

/// The ground of a start after LowerNearGround with this start alone (see players::GroundAfterLowering). `plain` is the
/// ground that GroundAt gives without the step. The step changes only the ground near the temple, so the function works
/// in a window round the start.
[[nodiscard]] LoweredGround LowerLocally(const Grid<float>& heights, const Grid<float>& rises, const Grid<float>& drawnHeights,
                                         const HeightCurve& curve, Start start, Start templeOffset, float keepRadius,
                                         float farRise, const Settings& settings, const Grid<uint8_t>* lakes, float flatRadius,
                                         StartGround plain)
{
	LoweredGround result {.ground = plain, .flips = {}};
	const int side = drawnHeights.side;
	const auto cx = static_cast<int>(start.x);
	const auto cz = static_cast<int>(start.z);
	const auto [templeX, templeZ] = TempleCorner(cx, cz, templeOffset);
	const auto level = TempleLevelAt(drawnHeights, curve, templeX, templeZ, settings);
	if (!level.has_value())
	{
		return result;
	}
	// The box of the corners that the count reads: the corners of the count and the corners next to them
	const float groundReach = settings.groundRadius / k_MetresPerCorner;
	const int whole = static_cast<int>(groundReach);
	const int readLowX = std::max(cx - whole - 1, 0);
	const int readHighX = std::min(cx + whole + 1, side - 1);
	const int readLowZ = std::max(cz - whole - 1, 0);
	const int readHighZ = std::min(cz + whole + 1, side - 1);
	// The scale of a corner comes from the needed scales in two smooth reaches on each side
	constexpr int k_ScaleReach = 2 * k_SmoothReach;
	const int boxLowX = std::max(readLowX - k_ScaleReach, 0);
	const int boxHighX = std::min(readHighX + k_ScaleReach, side - 1);
	const int boxLowZ = std::max(readLowZ - k_ScaleReach, 0);
	const int boxHighZ = std::min(readHighZ + k_ScaleReach, side - 1);
	const int reach = LowerReach(curve, *level, farRise, settings);
	const int nearLowX = std::max({templeX - reach, 0, boxLowX});
	const int nearHighX = std::min({templeX + reach, side - 1, boxHighX});
	const int nearLowZ = std::max({templeZ - reach, 0, boxLowZ});
	const int nearHighZ = std::min({templeZ + reach, side - 1, boxHighZ});
	if (nearLowX > nearHighX || nearLowZ > nearHighZ)
	{
		return result;
	}
	const int width = boxHighZ - boxLowZ + 1;
	const auto local = [boxLowX, boxLowZ, width](int x, int z) {
		return (static_cast<size_t>(x - boxLowX) * static_cast<size_t>(width)) + static_cast<size_t>(z - boxLowZ);
	};
	const size_t boxSize = static_cast<size_t>(boxHighX - boxLowX + 1) * static_cast<size_t>(width);
	// The needed scale of each corner in the box, and the box of the corners whose needed scale is below 1
	std::vector<float> needed(boxSize, 1.0f);
	int lowX = side;
	int highX = -1;
	int lowZ = side;
	int highZ = -1;
	for (int x = nearLowX; x <= nearHighX; ++x)
	{
		for (int z = nearLowZ; z <= nearHighZ; ++z)
		{
			const float distance = Distance(static_cast<float>(x), static_cast<float>(z), static_cast<float>(templeX),
			                                static_cast<float>(templeZ));
			const float mostHeight = *level + MostRiseAt(settings, farRise, distance * k_MetresPerCorner);
			const float scale = NeededScale(curve.MetresOf(drawnHeights.At(x, z)), *level, mostHeight);
			needed[local(x, z)] = scale;
			if (scale < 1.0f)
			{
				lowX = std::min(lowX, x);
				highX = std::max(highX, x);
				lowZ = std::min(lowZ, z);
				highZ = std::max(highZ, z);
			}
		}
	}
	if (highX < 0)
	{
		return result;
	}
	// The four sweeps of LowerNearGround: the least value along x, then along z, then the mean along x, then along z. A
	// value can be below 1 only within the smooth reaches of a needed scale below 1, so each sweep works only there. The
	// sweep reads the corners of the box, and the edges of the box are the edges of the map or too far to change the
	// corners that the count reads.
	const auto sweep = [&](const std::vector<float>& from, bool alongX, bool mean, int spreadX, int spreadZ) {
		std::vector<float> to(boxSize, 1.0f);
		for (int x = std::max(lowX - spreadX, boxLowX); x <= std::min(highX + spreadX, boxHighX); ++x)
		{
			for (int z = std::max(lowZ - spreadZ, boxLowZ); z <= std::min(highZ + spreadZ, boxHighZ); ++z)
			{
				float value = mean ? 0.0f : 1.0f;
				for (int k = -k_SmoothReach; k <= k_SmoothReach; ++k)
				{
					const int i = std::clamp(alongX ? x + k : x, boxLowX, boxHighX);
					const int j = std::clamp(alongX ? z : z + k, boxLowZ, boxHighZ);
					value = mean ? value + from[local(i, j)] : std::min(value, from[local(i, j)]);
				}
				to[local(x, z)] = mean ? value / static_cast<float>((2 * k_SmoothReach) + 1) : value;
			}
		}
		return to;
	};
	const auto leastX = sweep(needed, true, false, k_SmoothReach, 0);
	const auto leastZ = sweep(leastX, false, false, k_SmoothReach, k_SmoothReach);
	const auto meanX = sweep(leastZ, true, true, k_ScaleReach, k_SmoothReach);
	const auto scales = sweep(meanX, false, true, k_ScaleReach, k_ScaleReach);
	// The lowered altitudes of the corners that the count reads
	const int readWidth = readHighZ - readLowZ + 1;
	const auto readIndex = [readLowX, readLowZ, readWidth](int x, int z) {
		return (static_cast<size_t>(x - readLowX) * static_cast<size_t>(readWidth)) + static_cast<size_t>(z - readLowZ);
	};
	std::vector<float> units(static_cast<size_t>(readHighX - readLowX + 1) * static_cast<size_t>(readWidth));
	bool changed = false;
	for (int x = readLowX; x <= readHighX; ++x)
	{
		for (int z = readLowZ; z <= readHighZ; ++z)
		{
			float height = drawnHeights.At(x, z);
			const float scale = scales[local(x, z)];
			if (scale < 1.0f)
			{
				const float metres = curve.MetresOf(height);
				if (metres > *level && Distance(static_cast<float>(x), static_cast<float>(z), start.x, start.z) > keepRadius)
				{
					height = LoweredAltitude(curve, metres, *level, scale);
					changed = true;
				}
			}
			units[readIndex(x, z)] = static_cast<float>(curve.WholeUnitsOf(std::clamp(height, 0.0f, k_TopAltitude)));
		}
	}
	if (!changed)
	{
		return result;
	}
	// The count of GroundAt, with the slope of the lowered ground
	const auto unitsAt = [&units, &readIndex](int x, int z) { return units[readIndex(x, z)]; };
	const int step = std::max(settings.countStep, 1);
	const auto cell = static_cast<float>(step * step);
	result.ground = {.land = 0.0f, .flat = 0.0f};
	for (int dx = -whole; dx <= whole; dx += step)
	{
		for (int dz = -whole; dz <= whole; dz += step)
		{
			const int px = cx + dx;
			const int pz = cz + dz;
			const auto square = static_cast<float>((dx * dx) + (dz * dz));
			const bool flattened = square <= flatRadius * flatRadius;
			if (!heights.Contains(px, pz) || square > groundReach * groundReach ||
			    std::floor(heights.At(px, pz) + 0.5f) <= k_WaterAltitude ||
			    (!flattened && lakes != nullptr && lakes->At(px, pz) != 0))
			{
				continue;
			}
			result.ground.land += cell;
			const float rx = RiseAlong(unitsAt, side, px, pz, 1, 0);
			const float rz = RiseAlong(unitsAt, side, px, pz, 0, 1);
			const bool flat = std::sqrt((rx * rx) + (rz * rz)) < settings.flatRise;
			if (flattened || flat)
			{
				result.ground.flat += cell;
			}
			if (!flattened && flat != (rises.At(px, pz) < settings.flatRise))
			{
				result.flips.push_back(static_cast<uint32_t>(rises.Index(px, pz)));
			}
		}
	}
	std::ranges::sort(result.flips);
	return result;
}

/// True when a start at the corner x, z is on the flank of a mountain: the ground in its flat circle, or in the same
/// distance from its temple, is more than the limits of the settings higher or lower than the level of the flat circle.
/// The skirmish lands give the limits from the ground in 90 m of each temple.
[[nodiscard]] bool OnAFlank(const Grid<float>& heights, const HeightCurve& curve, int x, int z, int reach, Start templeOffset,
                            const Settings& settings)
{
	const float level = curve.MetresOf(LevelOf(heights, x, z, reach));
	const auto [templeX, templeZ] = TempleCorner(x, z, templeOffset);
	return FlankIn(heights, curve, level, x, z, reach, settings) ||
	       FlankIn(heights, curve, level, templeX, templeZ, reach, settings);
}

/// A place that the search can use, with what the search compares
struct Candidate
{
	Start place;
	/// The roughness and the height of the middle, in height units of 0.67 m
	float rough;
	float height;
	/// The ground of the start for each player, as GroundAt gives it. When the search sees the step that lowers the
	/// ground near the temples, the ground of a player comes from the land after this step with the temple of that player.
	std::array<StartGround, k_MostPlayers> grounds {};
	/// For each player, the corners whose test for flat ground the step changed (see LoweredGround::flips)
	std::array<std::vector<uint32_t>, k_MostPlayers> flips {};
	/// One bit for each player whose temple is at the distance from the sea that the ground needs, player one in the
	/// lowest bit
	uint32_t seaPlayers {0};
	/// One bit for each place of the town round the start that passes the test of the ground, in the order of
	/// Ground::townPlaces
	uint32_t townFits {0};
};

/// Sets the ground of each player in `players` (one bit for each player) for the candidate. When the ground has the
/// heights of the step that lowers the ground near the temples, the ground of each player comes after that step.
/// Players with the same place of the temple get the same ground.
void SetGrounds(Candidate& candidate, const Grid<float>& heights, const Grid<float>& rises, const Ground& ground,
                const Settings& settings, uint32_t players)
{
	const auto plain =
	    GroundAt(heights, rises, candidate.place.x, candidate.place.z, settings, ground.lakes, ground.flatRadius);
	candidate.grounds.fill(plain);
	if (ground.drawnHeights == nullptr || ground.lowerFarRise <= 0.0f)
	{
		return;
	}
	const auto offsetOf = [&ground](size_t player) {
		return player < ground.templeOffsets.size() ? ground.templeOffsets[player] : Start {.x = 0.0f, .z = 0.0f};
	};
	for (size_t player = 0; player < k_MostPlayers; ++player)
	{
		if ((players & (1u << player)) == 0)
		{
			continue;
		}
		const Start offset = offsetOf(player);
		size_t same = 0;
		while (same < player && ((players & (1u << same)) == 0 || offsetOf(same).x != offset.x || offsetOf(same).z != offset.z))
		{
			++same;
		}
		if (same != player)
		{
			candidate.grounds.at(player) = candidate.grounds.at(same);
			candidate.flips.at(player) = candidate.flips.at(same);
			continue;
		}
		auto lowered = LowerLocally(heights, rises, *ground.drawnHeights, ground.curve, candidate.place, offset,
		                            ground.flatRadius, ground.lowerFarRise, settings, ground.lakes, ground.flatRadius, plain);
		candidate.grounds.at(player) = lowered.ground;
		candidate.flips.at(player) = std::move(lowered.flips);
	}
}

/// True when the search tests the ground of the town of each start
[[nodiscard]] bool HasTownRule(const Ground& ground)
{
	return ground.townFits != nullptr && !ground.townPlaces.empty();
}

/// The places of the town round the start at the corner x, z that pass the test of the ground, one bit for each place
/// in the order of Ground::townPlaces. The value is 0 when the ground has no test.
[[nodiscard]] uint32_t TownFitsAt(const Ground& ground, float x, float z, float level)
{
	uint32_t fits = 0;
	if (!HasTownRule(ground))
	{
		return fits;
	}
	for (size_t i = 0; i < ground.townPlaces.size(); ++i)
	{
		const auto& place = ground.townPlaces[i];
		if ((*ground.townFits)({.x = x + place.x, .z = z + place.z}, {.x = x, .z = z}, level))
		{
			fits |= 1u << i;
		}
	}
	return fits;
}

/// True when a town is on the part `part` of the land, so that a path can join it to the start of player one. A town
/// off the map is on no part. The water has the number 0 and is not a part. Without the parts, each town on the map is on
/// the part.
[[nodiscard]] bool TownOnPart(const Ground& ground, Start town, uint32_t part)
{
	const auto x = static_cast<int>(town.x);
	const auto z = static_cast<int>(town.z);
	if (ground.parts == nullptr)
	{
		return true;
	}
	return part != 0 && ground.parts->Contains(x, z) && ground.parts->At(x, z) == part;
}

/// The place of the town of a start, and whether the place passed the test of the ground
struct TownChoice
{
	Start place;
	bool fits;
};

/// The town of a player at a start. The first place of the town of the player is `firstOffset` from the start. The
/// town takes the first place, from that place round the places of Ground::townPlaces, that is in `fits` and for which
/// `apart` is true. This is the order in which the plan of the start turns the town. Without the test of the ground,
/// each place is in `fits`, but the place that the town takes does not fit, because it passed no test. Then the
/// finished land tries the rules of the town in turn, as for a town that did not pass the test. When no place in `fits`
/// obeys `apart`, the town takes the first place for which `apart` is true, and that place does not fit. Without the
/// places, the town takes its first place when `apart` is true for it. The value is empty when no place obeys `apart`.
template <typename Apart>
[[nodiscard]] std::optional<TownChoice> TownAt(const Ground& ground, Start start, uint32_t fits, Start firstOffset,
                                               const Apart& apart)
{
	const auto places = ground.townPlaces;
	if (places.empty())
	{
		const Start town {.x = start.x + firstOffset.x, .z = start.z + firstOffset.z};
		return apart(town) ? std::optional<TownChoice> {{.place = town, .fits = true}} : std::nullopt;
	}
	if (!HasTownRule(ground))
	{
		fits = ~0u;
	}
	// The place of the list that is the first place of the player
	const auto squaredGap = [&firstOffset](const Start& place) {
		return ((place.x - firstOffset.x) * (place.x - firstOffset.x)) +
		       ((place.z - firstOffset.z) * (place.z - firstOffset.z));
	};
	const auto first = static_cast<size_t>(std::ranges::min_element(places, {}, squaredGap) - places.begin());
	// The places that pass the test of the ground come first. When no such place obeys `apart`, the town takes the first
	// place that obeys it, so that the town stays on the part when the start has such a place.
	for (const uint32_t needed : {fits, ~0u})
	{
		for (size_t turn = 0; turn < places.size(); ++turn)
		{
			const size_t index = (first + turn) % places.size();
			const Start town {.x = start.x + places[index].x, .z = start.z + places[index].z};
			if ((needed & (1u << index)) != 0 && apart(town))
			{
				return TownChoice {.place = town, .fits = HasTownRule(ground) && (fits & (1u << index)) != 0};
			}
		}
	}
	return std::nullopt;
}

/// True when the corner of a town is above the sea level. No town of the story or of the skirmish lands stands in the sea.
[[nodiscard]] bool TownOnLand(const Grid<float>& heights, Start town)
{
	const auto x = static_cast<int>(std::lround(town.x));
	const auto z = static_cast<int>(std::lround(town.z));
	return heights.Contains(x, z) && heights.At(x, z) > terrain::k_SeaLevel;
}

/// The place of a town that is off the part of player one. The town takes its first place when that place is on land.
/// When the first place is in the sea, the town takes the next place round the start that is on land and for which
/// `apart` is true. When no such place is round the start, the value is the first place when `seaTowns` is true, and
/// empty when it is false.
template <typename Apart>
[[nodiscard]] std::optional<Start> TownOffPart(const Grid<float>& heights, const Ground& ground, Start start, Start firstOffset,
                                               bool seaTowns, const Apart& apart)
{
	const Start first {.x = start.x + firstOffset.x, .z = start.z + firstOffset.z};
	if (TownOnLand(heights, first))
	{
		return first;
	}
	const auto onLand =
	    TownAt(ground, start, 0u, firstOffset, [&](const Start& town) { return TownOnLand(heights, town) && apart(town); });
	if (onLand.has_value())
	{
		return onLand->place;
	}
	return seaTowns ? std::optional<Start> {first} : std::nullopt;
}

/// The part of the difference from the reference value, or 0 when the reference is 0
[[nodiscard]] float ShareOff(float value, float reference)
{
	return reference > 0.0f ? std::fabs(value - reference) / reference : 0.0f;
}
} // namespace

float players::Fairness(std::span<const float> values)
{
	if (values.empty())
	{
		return 0.0f;
	}
	const auto [fewest, most] = std::ranges::minmax(values);
	return most > 0.0f ? fewest / most : 0.0f;
}

float players::DistanceToRanges(std::span<const StartGround> grounds, const Settings& settings)
{
	std::vector<float> lands;
	std::vector<float> flats;
	lands.reserve(grounds.size());
	flats.reserve(grounds.size());
	for (const auto& ground : grounds)
	{
		lands.push_back(ground.land);
		flats.push_back(ground.flat);
	}
	const auto off = [](float share, const ShareRange& range) {
		return std::max({range.least - share, share - range.most, 0.0f});
	};
	return off(Fairness(lands), settings.landShare) + off(Fairness(flats), settings.flatShare);
}

float players::DistanceAtTemple(const Grid<float>& distance, int x, int z, Start templeOffset)
{
	const int last = distance.side - 1;
	const int templeX = std::clamp(static_cast<int>(std::lround(static_cast<float>(x) + templeOffset.x)), 0, last);
	const int templeZ = std::clamp(static_cast<int>(std::lround(static_cast<float>(z) + templeOffset.z)), 0, last);
	return distance.At(templeX, templeZ);
}

float players::LevelOf(const Grid<float>& heights, int x, int z, int radius)
{
	float sum = 0.0f;
	int count = 0;
	for (int dx = -radius; dx <= radius; ++dx)
	{
		for (int dz = -radius; dz <= radius; ++dz)
		{
			if (heights.Contains(x + dx, z + dz) && (dx * dx) + (dz * dz) <= radius * radius)
			{
				sum += heights.At(x + dx, z + dz);
				++count;
			}
		}
	}
	return count == 0 ? 0.0f : sum / static_cast<float>(count);
}

Grid<float> players::Rises(const Grid<float>& heights)
{
	const int side = heights.side;
	Grid<float> rises(side, 0.0f);
	const auto at = [&heights](int x, int z) { return heights.At(x, z); };
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float rx = RiseAlong(at, side, x, z, 1, 0);
			const float rz = RiseAlong(at, side, x, z, 0, 1);
			rises.At(x, z) = std::sqrt((rx * rx) + (rz * rz));
		}
	}
	return rises;
}

StartGround players::GroundAt(const Grid<float>& heights, const Grid<float>& rises, float x, float z, const Settings& settings,
                              const Grid<uint8_t>* lakes, float flatRadius)
{
	const float reach = settings.groundRadius / k_MetresPerCorner;
	const int whole = static_cast<int>(reach);
	const int step = std::max(settings.countStep, 1);
	const auto cx = static_cast<int>(x);
	const auto cz = static_cast<int>(z);
	const auto cell = static_cast<float>(step * step);
	StartGround ground {.land = 0.0f, .flat = 0.0f};
	for (int dx = -whole; dx <= whole; dx += step)
	{
		for (int dz = -whole; dz <= whole; dz += step)
		{
			const int px = cx + dx;
			const int pz = cz + dz;
			const auto square = static_cast<float>((dx * dx) + (dz * dz));
			const bool flattened = square <= flatRadius * flatRadius;
			if (!heights.Contains(px, pz) || square > reach * reach ||
			    std::floor(heights.At(px, pz) + 0.5f) <= k_WaterAltitude ||
			    (!flattened && lakes != nullptr && lakes->At(px, pz) != 0))
			{
				continue;
			}
			ground.land += cell;
			if (flattened || rises.At(px, pz) < settings.flatRise)
			{
				ground.flat += cell;
			}
		}
	}
	return ground;
}

namespace
{
/// A flat circle of the finished land: the start area or the town of a player
struct FlatCircle
{
	Start middle;
	float radius;
};

/// The ground of the start at `place` when the flat circles also are flat ground. The finished land makes the start
/// area and the town of each player flat, so the ground of a start can hold a part of the flat circle of another start
/// or of a town. `ground` is the ground that GroundAt gives with its own flat circle of `flatRadius` corners. A corner
/// in a flat circle is flat land, and no lake covers it. `flips` holds the corners whose test for flat ground is the
/// opposite of the test with `rises` (see LoweredGround::flips).
[[nodiscard]] StartGround WithFlatCircles(const Grid<float>& heights, const Grid<float>& rises, Start place, StartGround ground,
                                          std::span<const FlatCircle> circles, const Settings& settings,
                                          const Grid<uint8_t>* lakes, float flatRadius,
                                          const std::vector<uint32_t>* flips = nullptr)
{
	const float reach = settings.groundRadius / k_MetresPerCorner;
	const int whole = static_cast<int>(reach);
	const int step = std::max(settings.countStep, 1);
	const auto cx = static_cast<int>(place.x);
	const auto cz = static_cast<int>(place.z);
	const auto cell = static_cast<float>(step * step);
	// The corners that GroundAt counts are on the steps from the middle. Only the steps in the box round the circles
	// can change.
	int lowX = whole;
	int highX = -whole;
	int lowZ = whole;
	int highZ = -whole;
	for (const auto& circle : circles)
	{
		const float dx = circle.middle.x - static_cast<float>(cx);
		const float dz = circle.middle.z - static_cast<float>(cz);
		lowX = std::min(lowX, static_cast<int>(std::floor(dx - circle.radius)));
		highX = std::max(highX, static_cast<int>(std::ceil(dx + circle.radius)));
		lowZ = std::min(lowZ, static_cast<int>(std::floor(dz - circle.radius)));
		highZ = std::max(highZ, static_cast<int>(std::ceil(dz + circle.radius)));
	}
	const auto firstStep = [step, whole](int low) {
		const int clamped = std::max(low, -whole);
		// The first step at or after the low edge, on the steps from -whole
		return -whole + (((clamped + whole + step - 1) / step) * step);
	};
	for (int dx = firstStep(lowX); dx <= std::min(highX, whole); dx += step)
	{
		for (int dz = firstStep(lowZ); dz <= std::min(highZ, whole); dz += step)
		{
			const int px = cx + dx;
			const int pz = cz + dz;
			const auto square = static_cast<float>((dx * dx) + (dz * dz));
			if (square <= flatRadius * flatRadius || square > reach * reach || !heights.Contains(px, pz) ||
			    std::floor(heights.At(px, pz) + 0.5f) <= k_WaterAltitude)
			{
				continue;
			}
			const bool inCircle = std::ranges::any_of(circles, [px, pz](const FlatCircle& circle) {
				const float x = static_cast<float>(px) - circle.middle.x;
				const float z = static_cast<float>(pz) - circle.middle.z;
				return (x * x) + (z * z) <= circle.radius * circle.radius;
			});
			if (!inCircle)
			{
				continue;
			}
			// GroundAt did not count a corner under a lake. A flat circle keeps the lakes off.
			if (lakes != nullptr && lakes->At(px, pz) != 0)
			{
				ground.land += cell;
				ground.flat += cell;
			}
			else if ((rises.At(px, pz) >= settings.flatRise) !=
			         (flips != nullptr && std::ranges::binary_search(*flips, static_cast<uint32_t>(rises.Index(px, pz)))))
			{
				ground.flat += cell;
			}
		}
	}
	return ground;
}

/// The places that meet the rules of a start, as for the start of player one, on any part of the land
std::vector<Candidate> PlacesOf(const Grid<float>& heights, const Grid<float>& seaDistance, const Grid<float>& riverDistance,
                                const Grid<float>& rises, const Ground& ground, const Settings& settings)
{
	const int side = heights.side;
	const auto reach = static_cast<int>(ground.flatRadius);
	const int step = std::max(settings.step, 1);
	// The players whose temple is at the distance from the sea that the ground needs, and far enough from a river that
	// no stream crosses the top of the temple. Without the places of the temples, the middle of the start is the place
	// of the temple of each player.
	const auto seaPlayersAt = [&](int x, int z) {
		const auto fits = [&ground](float sea) { return sea >= ground.nearestSea && sea <= ground.farthestSea; };
		if (ground.templeOffsets.empty())
		{
			return fits(seaDistance.At(x, z)) ? ~0u : 0u;
		}
		uint32_t fitting = 0;
		for (size_t player = 0; player < ground.templeOffsets.size(); ++player)
		{
			const auto& offset = ground.templeOffsets[player];
			if (fits(DistanceAtTemple(seaDistance, x, z, offset)) &&
			    DistanceAtTemple(riverDistance, x, z, offset) >= ground.riverDistance)
			{
				fitting |= 1u << player;
			}
		}
		return fitting;
	};
	std::vector<Candidate> candidates;
	for (int x = reach; x < side - reach; x += step)
	{
		for (int z = reach; z < side - reach; z += step)
		{
			const float height = heights.At(x, z);
			auto seaPlayers = seaPlayersAt(x, z);
			if (seaPlayers == 0 || riverDistance.At(x, z) < ground.riverDistance)
			{
				continue;
			}
			// The temple stands at the height of the start area after it becomes flat, not at its middle
			const float level = LevelOf(heights, x, z, reach);
			if (level < ground.lowest || level > ground.highest)
			{
				continue;
			}
			// No start goes onto the flank of a mountain: not the flat circle, and not the ground round the temple of
			// each player
			const float levelMetres = ground.curve.MetresOf(level);
			if (FlankIn(heights, ground.curve, levelMetres, x, z, reach, settings))
			{
				continue;
			}
			for (size_t player = 0; player < ground.templeOffsets.size(); ++player)
			{
				const auto [templeX, templeZ] = TempleCorner(x, z, ground.templeOffsets[player]);
				if ((seaPlayers & (1u << player)) != 0 &&
				    FlankIn(heights, ground.curve, levelMetres, templeX, templeZ, reach, settings))
				{
					seaPlayers &= ~(1u << player);
				}
			}
			if (seaPlayers == 0)
			{
				continue;
			}
			if (ground.templeShare && !ground.templeShare(x, z))
			{
				continue;
			}
			if (ground.templeSea)
			{
				for (size_t player = 0; player < ground.templeOffsets.size(); ++player)
				{
					if ((seaPlayers & (1u << player)) != 0 && !ground.templeSea(x, z, player))
					{
						seaPlayers &= ~(1u << player);
					}
				}
				if (seaPlayers == 0)
				{
					continue;
				}
			}
			const auto fx = static_cast<float>(x);
			const auto fz = static_cast<float>(z);
			// The town of the player needs a place round the start
			const auto townFits = TownFitsAt(ground, fx, fz, level);
			if (HasTownRule(ground) && townFits == 0)
			{
				continue;
			}
			candidates.push_back({.place = {.x = fx, .z = fz},
			                      .rough = RoughnessAt(heights, ground.curve, x, z, reach),
			                      .height = ground.curve.UnitsOf(height),
			                      .seaPlayers = seaPlayers,
			                      .townFits = townFits});
			SetGrounds(candidates.back(), heights, rises, ground, settings, seaPlayers);
		}
	}
	return candidates;
}

/// The least and the most value of the ground of the starts, so that the fairness of one more start is quick to find
struct GroundSpan
{
	float leastLand;
	float mostLand;
	float leastFlat;
	float mostFlat;

	[[nodiscard]] static GroundSpan Of(const StartGround& ground)
	{
		return {.leastLand = ground.land, .mostLand = ground.land, .leastFlat = ground.flat, .mostFlat = ground.flat};
	}

	[[nodiscard]] GroundSpan With(const StartGround& ground) const
	{
		return {.leastLand = std::min(leastLand, ground.land),
		        .mostLand = std::max(mostLand, ground.land),
		        .leastFlat = std::min(leastFlat, ground.flat),
		        .mostFlat = std::max(mostFlat, ground.flat)};
	}

	/// The same value as DistanceToRanges gives for the ground of these starts
	[[nodiscard]] float Off(const Settings& settings) const
	{
		const auto off = [](float least, float most, const ShareRange& range) {
			const float share = most > 0.0f ? least / most : 0.0f;
			return std::max({range.least - share, share - range.most, 0.0f});
		};
		return off(leastLand, mostLand, settings.landShare) + off(leastFlat, mostFlat, settings.flatShare);
	}

	/// How far the fairness of the dry land and of the flat ground is inside their ranges: the smallest distance to a
	/// limit of the ranges. A least value of 0 and a most value of 1 are not limits, because each fairness is in them.
	[[nodiscard]] float Margin(const Settings& settings) const
	{
		const auto inside = [](float least, float most, const ShareRange& range) {
			const float share = most > 0.0f ? least / most : 0.0f;
			float margin = std::numeric_limits<float>::infinity();
			if (range.least > 0.0f)
			{
				margin = std::min(margin, share - range.least);
			}
			if (range.most < 1.0f)
			{
				margin = std::min(margin, range.most - share);
			}
			return margin;
		};
		return std::min(inside(leastLand, mostLand, settings.landShare), inside(leastFlat, mostFlat, settings.flatShare));
	}

	/// The smallest distance to the ranges that the starts can have when more starts come. A start more can only lower
	/// the fairness, so only the least limit of each range counts.
	[[nodiscard]] float OffWithMore(const Settings& settings) const
	{
		const auto off = [](float least, float most, const ShareRange& range) {
			const float share = most > 0.0f ? least / most : 0.0f;
			return std::max(range.least - share, 0.0f);
		};
		return off(leastLand, mostLand, settings.landShare) + off(leastFlat, mostFlat, settings.flatShare);
	}

	/// The largest margin that the starts can have when more starts come, for the same cause as OffWithMore
	[[nodiscard]] float MarginWithMore(const Settings& settings) const
	{
		const auto inside = [](float least, float most, const ShareRange& range) {
			const float share = most > 0.0f ? least / most : 0.0f;
			return range.least > 0.0f ? share - range.least : std::numeric_limits<float>::infinity();
		};
		return std::min(inside(leastLand, mostLand, settings.landShare), inside(leastFlat, mostFlat, settings.flatShare));
	}
};

/// The span of the ground of a list of starts
[[nodiscard]] GroundSpan SpanOf(std::span<const StartGround> grounds)
{
	if (grounds.empty())
	{
		return {.leastLand = 0.0f, .mostLand = 0.0f, .leastFlat = 0.0f, .mostFlat = 0.0f};
	}
	auto span = GroundSpan::Of(grounds.front());
	for (const auto& ground : grounds.subspan(1))
	{
		span = span.With(ground);
	}
	return span;
}

/// The search values of a start of player one
Candidate ReferenceAt(const Grid<float>& heights, const Grid<float>& rises, Start first, const Ground& ground,
                      const Settings& settings)
{
	const auto firstX = static_cast<int>(first.x);
	const auto firstZ = static_cast<int>(first.z);
	const auto reach = static_cast<int>(ground.flatRadius);
	Candidate reference {
	    .place = first,
	    .rough = RoughnessAt(heights, ground.curve, firstX, firstZ, reach),
	    .height = ground.curve.UnitsOf(heights.At(firstX, firstZ)),
	    .townFits = TownFitsAt(ground, first.x, first.z, LevelOf(heights, firstX, firstZ, reach)),
	};
	SetGrounds(reference, heights, rises, ground, settings, 1u);
	return reference;
}

/// The cost of a place: its roughness, and how far its height, its climate and its ground are from those of player one.
/// `last` is the last corner of the map on each axis.
[[nodiscard]] float CostOf(const Candidate& candidate, uint32_t player, const Candidate& reference, const Settings& settings,
                           float last)
{
	const auto& ground = candidate.grounds.at(player);
	const auto& first = reference.grounds.front();
	return candidate.rough + (settings.heightCost * std::fabs(candidate.height - reference.height)) +
	       (settings.climateCost * std::fabs((candidate.place.z / last) - (reference.place.z / last))) +
	       (settings.landCost * ShareOff(ground.land, first.land)) + (settings.flatCost * ShareOff(ground.flat, first.flat));
}

/// The starts of the first players of an arrangement, and how good they are
struct Partial
{
	std::array<Start, k_MostPlayers> starts;
	std::array<Start, k_MostPlayers> towns;
	/// The ground of each start as GroundAt gives it, without the flat circles of the other starts and the towns
	std::array<StartGround, k_MostPlayers> grounds {};
	uint32_t count;
	/// The place of player one in the list of the places of player one
	size_t first;
	GroundSpan span;
	bool inReach;
	float cost;
	/// The distance to the ranges and the margin, which the order of the arrangements uses. Before the last player,
	/// they are the best values that the starts can have when more starts come.
	float off;
	float margin;
	/// True when the arrangement comes from its start of player one alone: each start is the best start for the starts
	/// before it
	bool line;
	/// The count of the towns that are not on the part of player one
	uint32_t offPart;
	/// One bit for each start whose town passed the test of the ground
	uint32_t fitting;
	/// The corners of each start whose test for flat ground the step that lowers the ground near the temples changed (see
	/// Candidate::flips). Without a list, the step changed no test.
	std::array<const std::vector<uint32_t>*, k_MostPlayers> flips {};
};

/// True when the arrangement `a` comes before the arrangement `b`. An arrangement with fewer towns off the part of player
/// one comes first. Then an arrangement that keeps each town in reach comes first. Of these, an arrangement nearer to
/// the ranges comes first. In the two ranges, the arrangement that keeps the fairness farthest from the limits comes
/// first, and then the cost decides.
[[nodiscard]] bool ComesBefore(const Partial& a, const Partial& b)
{
	if (a.offPart != b.offPart)
	{
		return a.offPart < b.offPart;
	}
	if (a.inReach != b.inReach)
	{
		return a.inReach;
	}
	if (a.off != b.off)
	{
		return a.off < b.off;
	}
	if (a.margin != b.margin)
	{
		return a.margin > b.margin;
	}
	return a.cost < b.cost;
}

/// The span of the ground of the starts of an arrangement. When the ground has a flat radius for the towns, the ground
/// of each start also counts the flat circles of the other starts and of all the towns.
[[nodiscard]] GroundSpan SpanOf(const Partial& partial, const Grid<float>& heights, const Grid<float>& rises,
                                const Ground& ground, const Settings& settings)
{
	const std::span<const StartGround> grounds(partial.grounds.data(), partial.count);
	if (ground.townFlatRadius <= 0.0f)
	{
		return SpanOf(grounds);
	}
	std::vector<FlatCircle> circles;
	circles.reserve(static_cast<size_t>(partial.count) * 2);
	std::optional<GroundSpan> span;
	for (uint32_t i = 0; i < partial.count; ++i)
	{
		circles.clear();
		for (uint32_t j = 0; j < partial.count; ++j)
		{
			if (j != i)
			{
				circles.push_back({.middle = partial.starts[j], .radius = ground.flatRadius});
			}
			circles.push_back({.middle = partial.towns[j], .radius = ground.townFlatRadius});
		}
		const auto withCircles = WithFlatCircles(heights, rises, partial.starts[i], grounds[i], circles, settings, ground.lakes,
		                                         ground.flatRadius, partial.flips.at(i));
		span = span.has_value() ? span->With(withCircles) : GroundSpan::Of(withCircles);
	}
	return span.value_or(SpanOf(grounds));
}

/// Sets the distance to the ranges and the margin that the order of the arrangements uses
void Rate(Partial& partial, const Settings& settings, bool complete)
{
	if (complete)
	{
		partial.off = partial.span.Off(settings);
		partial.margin = partial.off == 0.0f ? partial.span.Margin(settings) : 0.0f;
	}
	else
	{
		partial.off = partial.span.OffWithMore(settings);
		partial.margin = partial.off == 0.0f ? partial.span.MarginWithMore(settings) : 0.0f;
	}
}

/// The best arrangements of a list, at most `cap`, in their order. Of equal arrangements, the first that came stays first.
class Kept
{
public:
	explicit Kept(size_t cap)
	    : _cap(cap)
	{
		_items.reserve(cap);
	}

	/// True when an arrangement with these values can get into the list
	[[nodiscard]] bool Takes(const Partial& partial) const
	{
		return _items.size() < _cap || ComesBefore(partial, _items.back());
	}

	void Offer(const Partial& partial)
	{
		if (!Takes(partial))
		{
			return;
		}
		const auto place = std::ranges::upper_bound(_items, partial, ComesBefore) - _items.begin();
		if (_items.size() == _cap)
		{
			_items.pop_back();
		}
		_items.insert(_items.begin() + place, partial);
	}

	[[nodiscard]] std::vector<Partial>& Items() { return _items; }

private:
	size_t _cap;
	std::vector<Partial> _items;
};

/// The search over whole arrangements of the starts. It puts the starts in the order of the players. After each player,
/// it keeps two groups of partial arrangements:
/// - The beam: the partial arrangements that can give the best whole arrangements, a few from each partial arrangement
///   before, so that the beam holds starts of player one in many places.
/// - The lines: for each start of player one, the partial arrangement whose last start is the best start for the starts
///   before it.
/// At the end, the search compares all the whole arrangements of the two groups. A town off the part of player one goes
/// into the sea only when `seaTowns` is true (see TownOffPart). When it is false and a start is not kept because its town
/// has no place on land, `seaRefused` becomes true.
std::vector<Partial> SearchArrangements(const Grid<float>& heights, const Grid<float>& rises,
                                        std::span<const Candidate> candidates, std::span<const Start> firsts,
                                        std::span<const Start> townOffsets, const Ground& ground, const Settings& settings,
                                        uint32_t count, TownRoom room, bool seaTowns = false, bool* seaRefused = nullptr)
{
	const bool offPart = room == TownRoom::OffPart;
	const bool fittingOnly = room == TownRoom::Fitting;
	const float last = static_cast<float>(std::max(heights.side - 1, 1));
	const auto partOf = [&ground](float x, float z) {
		return ground.parts == nullptr ? 0u : ground.parts->At(static_cast<int>(x), static_cast<int>(z));
	};
	const float nearest = settings.nearestRival / k_MetresPerCorner;
	const float farthest = settings.farthestRival / k_MetresPerCorner;

	std::vector<Candidate> references;
	references.reserve(firsts.size());
	std::vector<Partial> parents;
	parents.reserve(firsts.size());
	for (size_t i = 0; i < firsts.size(); ++i)
	{
		references.push_back(ReferenceAt(heights, rises, firsts[i], ground, settings));
		Partial partial {.starts = {},
		                 .towns = {},
		                 .count = 1,
		                 .first = i,
		                 .span = GroundSpan::Of(references.back().grounds.front()),
		                 .inReach = true,
		                 .cost = 0.0f,
		                 .off = 0.0f,
		                 .margin = 0.0f,
		                 .line = true,
		                 .offPart = 0,
		                 .fitting = 0};
		partial.starts[0] = firsts[i];
		partial.grounds[0] = references.back().grounds.front();
		partial.flips[0] = &references.back().flips.front();
		// When no place of the town of player one passes the test of the ground and is on the part of its start, the
		// town takes the first place on that part. When no place is on that part, the town is off the part and takes its
		// first place on land (see TownOffPart).
		const auto firstPart = partOf(firsts[i].x, firsts[i].z);
		const auto onFirstPart = [&](const Start& town) { return TownOnPart(ground, town, firstPart); };
		const auto firstTown = TownAt(ground, firsts[i], references.back().townFits, townOffsets[0], onFirstPart);
		if (fittingOnly && (!firstTown.has_value() || !firstTown->fits))
		{
			continue;
		}
		if (firstTown.has_value())
		{
			partial.towns[0] = firstTown->place;
			partial.fitting = firstTown->fits ? 1u : 0u;
		}
		else
		{
			const auto offTown =
			    TownOffPart(heights, ground, firsts[i], townOffsets[0], seaTowns, [](const Start&) { return true; });
			if (!offTown.has_value())
			{
				if (seaRefused != nullptr)
				{
					*seaRefused = true;
				}
				continue;
			}
			partial.towns[0] = *offTown;
			partial.offPart = offPart ? 1 : 0;
		}
		parents.push_back(partial);
	}

	const auto cost = [&](const Candidate& candidate, uint32_t player, const Candidate& reference) {
		return CostOf(candidate, player, reference, settings, last);
	};

	const size_t beam = std::max<size_t>(settings.beamWidth, 1);
	for (uint32_t player = 1; player < count; ++player)
	{
		const bool complete = player + 1 == count;
		const auto& offset = townOffsets[player];
		const size_t branch = std::max<size_t>(settings.branchWidth, beam / std::max<size_t>(parents.size(), 1));
		std::vector<Partial> lineChildren;
		std::vector<Partial> beamChildren;
		for (const auto& parent : parents)
		{
			const auto& reference = references[parent.first];
			const auto firstPart = partOf(parent.starts[0].x, parent.starts[0].z);
			Kept kept(branch);
			std::optional<Partial> lineChild;
			for (const auto& candidate : candidates)
			{
				if (partOf(candidate.place.x, candidate.place.z) != firstPart || (candidate.seaPlayers & (1u << player)) == 0 ||
				    NearATemple(candidate.place, std::span(parent.starts).first(parent.count), settings))
				{
					continue;
				}
				// The town takes the first place that passes the test of the ground, keeps its distance from the towns before
				// it and is on the part of player one. When no place passes the test, the town takes the first place that
				// obeys the other two rules. When no place obeys these two rules, the search does not keep the start. When
				// `offPart` is true, the town then takes its first place on land (see TownOffPart) if that place keeps its
				// distance. Then the town is off the part, and the arrangement comes after the arrangements with fewer towns
				// off the part. When only the fitting towns count, the search does not keep a start whose town does not pass
				// the test.
				const auto closestTo = [&parent](const Start& town) {
					float closest = std::numeric_limits<float>::max();
					for (uint32_t i = 0; i < parent.count; ++i)
					{
						closest = std::min(closest, Distance(town.x, town.z, parent.towns[i].x, parent.towns[i].z));
					}
					return closest;
				};
				const auto chosen = TownAt(ground, candidate.place, candidate.townFits, offset, [&](const Start& town) {
					return closestTo(town) >= nearest && TownOnPart(ground, town, firstPart);
				});
				std::optional<Start> offTown;
				if (!chosen.has_value() && offPart)
				{
					offTown = TownOffPart(heights, ground, candidate.place, offset, seaTowns,
					                      [&](const Start& town) { return closestTo(town) >= nearest; });
					if (!offTown.has_value() && seaRefused != nullptr)
					{
						*seaRefused = true;
					}
				}
				if ((!chosen.has_value() && (!offTown.has_value() || closestTo(*offTown) < nearest)) ||
				    (fittingOnly && (!chosen.has_value() || !chosen->fits)))
				{
					continue;
				}
				const Start town = chosen.has_value() ? chosen->place : *offTown;
				const float closest = closestTo(town);
				Partial child = parent;
				child.span = parent.span.With(candidate.grounds.at(player));
				child.inReach = parent.inReach && closest <= farthest;
				child.cost = parent.cost + cost(candidate, player, reference);
				child.starts[player] = candidate.place;
				child.grounds[player] = candidate.grounds.at(player);
				child.flips[player] = &candidate.flips.at(player);
				child.towns[player] = town;
				child.count = player + 1;
				child.line = false;
				child.offPart = parent.offPart + (chosen.has_value() ? 0u : 1u);
				child.fitting = parent.fitting | (chosen.has_value() && chosen->fits ? 1u << player : 0u);
				// The line takes the start that is best for the starts up to this player, as with the real values of the
				// whole arrangement
				if (parent.line && !complete)
				{
					Partial real = child;
					Rate(real, settings, true);
					if (!lineChild.has_value() || ComesBefore(real, *lineChild))
					{
						real.line = true;
						lineChild = real;
					}
				}
				if (complete)
				{
					child.span = SpanOf(child, heights, rises, ground, settings);
				}
				Rate(child, settings, complete);
				kept.Offer(child);
			}
			if (lineChild.has_value())
			{
				lineChildren.push_back(*lineChild);
			}
			auto& items = kept.Items();
			beamChildren.insert(beamChildren.end(), items.begin(), items.end());
		}
		if (lineChildren.empty() && beamChildren.empty())
		{
			break;
		}
		std::ranges::stable_sort(beamChildren, ComesBefore);
		if (!complete && beamChildren.size() > beam)
		{
			beamChildren.resize(beam);
		}
		parents = std::move(lineChildren);
		parents.insert(parents.end(), beamChildren.begin(), beamChildren.end());
	}
	// The order of the whole arrangements uses the real distance to the ranges and the real margin
	for (auto& partial : parents)
	{
		Rate(partial, settings, true);
	}
	std::ranges::stable_sort(parents, ComesBefore);
	return parents;
}

/// True when the arrangement has all the starts, each town on the part of player one and in reach, and the fairness in
/// the ranges
[[nodiscard]] bool IsComplete(const Partial& partial, uint32_t count)
{
	return partial.count == count && partial.offPart == 0 && partial.inReach && partial.off == 0.0f;
}

/// Each complete arrangement (see IsComplete) of the candidates, in the order of ComesBefore.
/// The search tries each start for each player, in the order of the players. It stops a branch when the starts so far
/// cannot be in the ranges of the fairness, or when a town is out of reach. The search over whole arrangements keeps
/// only a few arrangements after each player, so it can miss a complete arrangement on a land with few of them.
std::vector<Partial> CompleteArrangements(const Grid<float>& heights, const Grid<float>& rises,
                                          std::span<const Candidate> candidates, std::span<const Start> firsts,
                                          std::span<const Start> townOffsets, const Ground& ground, const Settings& settings,
                                          uint32_t count)
{
	const float last = static_cast<float>(std::max(heights.side - 1, 1));
	const float nearest = settings.nearestRival / k_MetresPerCorner;
	const float farthest = settings.farthestRival / k_MetresPerCorner;
	const auto partOf = [&ground](float x, float z) {
		return ground.parts == nullptr ? 0u : ground.parts->At(static_cast<int>(x), static_cast<int>(z));
	};
	std::vector<Partial> complete;
	Candidate reference {};
	uint32_t part = 0;
	const std::function<void(const Partial&)> extend = [&](const Partial& parent) {
		const uint32_t player = parent.count;
		if (player == count)
		{
			Partial whole = parent;
			whole.span = SpanOf(whole, heights, rises, ground, settings);
			Rate(whole, settings, true);
			if (IsComplete(whole, count))
			{
				complete.push_back(whole);
			}
			return;
		}
		for (const auto& candidate : candidates)
		{
			if (partOf(candidate.place.x, candidate.place.z) != part || (candidate.seaPlayers & (1u << player)) == 0 ||
			    NearATemple(candidate.place, std::span(parent.starts).first(parent.count), settings))
			{
				continue;
			}
			const auto closestTo = [&parent](const Start& town) {
				float closest = std::numeric_limits<float>::max();
				for (uint32_t i = 0; i < parent.count; ++i)
				{
					closest = std::min(closest, Distance(town.x, town.z, parent.towns[i].x, parent.towns[i].z));
				}
				return closest;
			};
			const auto chosen =
			    TownAt(ground, candidate.place, candidate.townFits, townOffsets[player],
			           [&](const Start& town) { return closestTo(town) >= nearest && TownOnPart(ground, town, part); });
			if (!chosen.has_value() || closestTo(chosen->place) > farthest)
			{
				continue;
			}
			Partial child = parent;
			// The test of a branch uses the ground of each start without the flat circles. Only a whole arrangement
			// counts them.
			child.span = parent.span.With(candidate.grounds.at(player));
			if (child.span.OffWithMore(settings) > 0.0f)
			{
				continue;
			}
			child.cost = parent.cost + CostOf(candidate, player, reference, settings, last);
			child.starts[player] = candidate.place;
			child.towns[player] = chosen->place;
			child.grounds[player] = candidate.grounds.at(player);
			child.flips[player] = &candidate.flips.at(player);
			child.count = player + 1;
			child.fitting = parent.fitting | (chosen->fits ? 1u << player : 0u);
			extend(child);
		}
	};
	for (size_t i = 0; i < firsts.size(); ++i)
	{
		reference = ReferenceAt(heights, rises, firsts[i], ground, settings);
		part = partOf(firsts[i].x, firsts[i].z);
		const auto firstTown = TownAt(ground, firsts[i], reference.townFits, townOffsets[0],
		                              [&](const Start& town) { return TownOnPart(ground, town, part); });
		if (!firstTown.has_value())
		{
			continue;
		}
		Partial first {.starts = {},
		               .towns = {},
		               .count = 1,
		               .first = i,
		               .span = GroundSpan::Of(reference.grounds.front()),
		               .inReach = true,
		               .cost = 0.0f,
		               .off = 0.0f,
		               .margin = 0.0f,
		               .line = false,
		               .offPart = 0,
		               .fitting = firstTown->fits ? 1u : 0u};
		first.starts[0] = firsts[i];
		first.grounds[0] = reference.grounds.front();
		first.flips[0] = &reference.flips.front();
		first.towns[0] = firstTown->place;
		extend(first);
	}
	std::ranges::stable_sort(complete, ComesBefore);
	return complete;
}

[[nodiscard]] uint32_t PlayersOf(const Settings& settings, std::span<const Start> townOffsets)
{
	return std::min({settings.count, k_MostPlayers, static_cast<uint32_t>(townOffsets.size())});
}
} // namespace

float players::MarginInRanges(std::span<const StartGround> grounds, const Settings& settings)
{
	return SpanOf(grounds).Margin(settings);
}

std::vector<Arrangement> players::FindArrangements(const Grid<float>& heights, const Grid<float>& seaDistance,
                                                   const Grid<float>& riverDistance, std::span<const Start> firsts,
                                                   std::span<const Start> townOffsets, const Ground& ground,
                                                   const Settings& settings, size_t most, TownRoom room)
{
	const uint32_t count = PlayersOf(settings, townOffsets);
	if (firsts.empty() || most == 0)
	{
		return {};
	}
	if (count <= 1)
	{
		return {Arrangement {
		    .starts = {firsts.front()},
		    .inReach = true,
		    .off = 0.0f,
		    .margin = 0.0f,
		    .cost = 0.0f,
		    .towns = {{.x = firsts.front().x + townOffsets.front().x, .z = firsts.front().z + townOffsets.front().z}}}};
	}
	const auto rises = Rises(ground.drawnUnits != nullptr ? *ground.drawnUnits : heights);
	const auto candidates = PlacesOf(heights, seaDistance, riverDistance, rises, ground, settings);
	// Player one does not go onto the flank of a mountain either, when another place is free of flanks
	std::vector<Start> offFlanks;
	std::ranges::copy_if(firsts, std::back_inserter(offFlanks), [&](const Start& first) {
		return !OnAFlank(heights, ground.curve, static_cast<int>(first.x), static_cast<int>(first.z),
		                 static_cast<int>(ground.flatRadius),
		                 ground.templeOffsets.empty() ? Start {.x = 0.0f, .z = 0.0f} : ground.templeOffsets.front(), settings);
	});
	// The search first keeps only the towns on the part of player one. When this gives no arrangement with all the
	// starts, the search also takes towns off the part. Thus a land with no room on the part still gets all its starts,
	// as each skirmish land has a start for each player. The search for fitting towns only does not take towns off the
	// part. A town off the part first takes a place on land, because no town of the story or of the skirmish lands
	// stands in the sea. Only when the towns on land give no arrangement with all the starts can a town go into the sea.
	const auto playerOnes = offFlanks.empty() ? firsts : std::span<const Start>(offFlanks);
	const auto lacking = [count](const std::vector<Partial>& partials) {
		return partials.empty() || partials.front().count < count;
	};
	// When the search refuses no start because its town has no place on land, the search with the towns in the sea gives
	// the same arrangements. Thus that search runs only after such a refusal.
	bool seaRefused = false;
	auto found = SearchArrangements(heights, rises, candidates, playerOnes, townOffsets, ground, settings, count, room, false,
	                                room == TownRoom::OffPart ? &seaRefused : nullptr);
	if (room == TownRoom::OnPart && lacking(found))
	{
		found = SearchArrangements(heights, rises, candidates, playerOnes, townOffsets, ground, settings, count,
		                           TownRoom::OffPart, false, &seaRefused);
	}
	if (room != TownRoom::Fitting && seaRefused && lacking(found))
	{
		found = SearchArrangements(heights, rises, candidates, playerOnes, townOffsets, ground, settings, count,
		                           TownRoom::OffPart, true);
	}
	// When the search found no complete arrangement, a full search of the candidates looks for one. Each complete
	// arrangement comes before all the arrangements of the first search.
	if (ground.fullSearch &&
	    std::ranges::none_of(found, [count](const Partial& partial) { return IsComplete(partial, count); }))
	{
		auto complete = CompleteArrangements(heights, rises, candidates, playerOnes, townOffsets, ground, settings, count);
		found.insert(found.begin(), complete.begin(), complete.end());
	}
	// Each arrangement that the list keeps has the start of one player far from the start of that player in each
	// arrangement before it
	const float gap = settings.arrangementGap / k_MetresPerCorner;
	const auto apart = [gap](const Partial& partial, const Arrangement& other) {
		for (uint32_t i = 0; i < partial.count && i < other.starts.size(); ++i)
		{
			if (Distance(partial.starts[i].x, partial.starts[i].z, other.starts[i].x, other.starts[i].z) >= gap)
			{
				return true;
			}
		}
		return false;
	};
	std::vector<Arrangement> arrangements;
	for (const auto& partial : found)
	{
		if (arrangements.size() == most)
		{
			break;
		}
		if (!std::ranges::all_of(arrangements, [&](const Arrangement& other) { return apart(partial, other); }))
		{
			continue;
		}
		arrangements.push_back({.starts = {partial.starts.begin(), partial.starts.begin() + partial.count},
		                        .inReach = partial.inReach,
		                        .off = partial.off,
		                        .margin = partial.margin,
		                        .cost = partial.cost,
		                        .towns = {partial.towns.begin(), partial.towns.begin() + partial.count},
		                        .fittingTowns = partial.fitting,
		                        .townsOffPart = partial.offPart});
	}
	return arrangements;
}

std::vector<Arrangement> players::MovesOfOneStart(const Grid<float>& heights, const Grid<float>& seaDistance,
                                                  const Grid<float>& riverDistance, std::span<const Start> starts,
                                                  std::span<const Start> townOffsets, const Ground& ground,
                                                  const FinishedGround& finished, const Settings& settings, size_t most,
                                                  std::span<const Start> towns, uint32_t fittingTowns)
{
	const auto count = static_cast<uint32_t>(std::min(starts.size(), townOffsets.size()));
	if (count < 2 || count > k_MostPlayers || most == 0)
	{
		return {};
	}
	// The places of the search, with their ground on the finished land
	auto onFinished = ground;
	onFinished.lakes = &finished.lakes;
	onFinished.drawnHeights = nullptr;
	auto candidates = PlacesOf(heights, seaDistance, riverDistance, finished.rises, onFinished, settings);
	// The water of the finished land, as for the starts that it has
	for (auto& candidate : candidates)
	{
		candidate.grounds.fill(GroundAt(finished.water, finished.rises, candidate.place.x, candidate.place.z, settings,
		                                &finished.lakes, ground.flatRadius));
	}
	const auto partOf = [&ground](float x, float z) {
		return ground.parts == nullptr ? 0u : ground.parts->At(static_cast<int>(x), static_cast<int>(z));
	};
	const float nearest = settings.nearestRival / k_MetresPerCorner;
	const float farthest = settings.farthestRival / k_MetresPerCorner;
	const auto firstPart = partOf(starts.front().x, starts.front().z);

	std::array<StartGround, k_MostPlayers> grounds {};
	std::array<Start, k_MostPlayers> current {};
	for (uint32_t i = 0; i < count; ++i)
	{
		grounds.at(i) = GroundAt(finished.water, finished.rises, starts[i].x, starts[i].z, settings, &finished.lakes);
		current.at(i) =
		    towns.size() >= count ? towns[i] : Start {.x = starts[i].x + townOffsets[i].x, .z = starts[i].z + townOffsets[i].z};
	}

	Kept kept(most);
	for (uint32_t player = 0; player < count; ++player)
	{
		const auto& offset = townOffsets[player];
		for (const auto& candidate : candidates)
		{
			if (partOf(candidate.place.x, candidate.place.z) != firstPart ||
			    (candidate.place.x == starts[player].x && candidate.place.z == starts[player].z) ||
			    NearATemple(candidate.place, starts.first(player), settings) ||
			    NearATemple(candidate.place, starts.subspan(player + 1, count - player - 1), settings))
			{
				continue;
			}
			// The town of the moved start takes the first place that passes the test of the ground, keeps its distance
			// from each other town and is on the part of player one. When no place obeys these rules, the town takes its
			// first place on land (see TownOffPart), and that place does not fit. When no place round the start is on
			// land, the start does not move there.
			const auto farFromOthers = [&](const Start& town) {
				if (!TownOnPart(ground, town, firstPart))
				{
					return false;
				}
				for (uint32_t i = 0; i < count; ++i)
				{
					if (i != player && Distance(town.x, town.z, current.at(i).x, current.at(i).z) < nearest)
					{
						return false;
					}
				}
				return true;
			};
			const auto chosen = TownAt(onFinished, candidate.place, candidate.townFits, offset, farFromOthers);
			const auto keepsDistance = [&](const Start& place) {
				for (uint32_t i = 0; i < count; ++i)
				{
					if (i != player && Distance(place.x, place.z, current.at(i).x, current.at(i).z) < nearest)
					{
						return false;
					}
				}
				return true;
			};
			const auto town = chosen.has_value()
			                      ? std::optional<Start> {chosen->place}
			                      : TownOffPart(heights, onFinished, candidate.place, offset, false, keepsDistance);
			if (!town.has_value())
			{
				continue;
			}
			auto moved = current;
			moved.at(player) = *town;
			const uint32_t fitting = ((towns.size() >= count ? fittingTowns : ~0u) & ~(1u << player)) |
			                         (chosen.has_value() && chosen->fits ? 1u << player : 0u);
			// As in the search, each town keeps its distance from the towns before it, and the nearest of them is in reach
			bool apart = true;
			bool inReach = true;
			for (uint32_t i = 1; i < count && apart; ++i)
			{
				float closest = std::numeric_limits<float>::max();
				for (uint32_t j = 0; j < i; ++j)
				{
					closest = std::min(closest, Distance(moved.at(i).x, moved.at(i).z, moved.at(j).x, moved.at(j).z));
				}
				apart = closest >= nearest;
				inReach = inReach && closest <= farthest;
			}
			if (!apart)
			{
				continue;
			}
			auto span = GroundSpan::Of(player == 0 ? candidate.grounds.at(player) : grounds.at(0));
			for (uint32_t i = 1; i < count; ++i)
			{
				span = span.With(i == player ? candidate.grounds.at(player) : grounds.at(i));
			}
			Partial partial {.starts = {},
			                 .towns = moved,
			                 .count = count,
			                 .first = 0,
			                 .span = span,
			                 .inReach = inReach,
			                 .cost = Distance(candidate.place.x, candidate.place.z, starts[player].x, starts[player].z),
			                 .off = 0.0f,
			                 .margin = 0.0f,
			                 .line = false,
			                 .offPart = 0,
			                 .fitting = fitting};
			std::copy_n(starts.begin(), count, partial.starts.begin());
			partial.starts.at(player) = candidate.place;
			Rate(partial, settings, true);
			kept.Offer(partial);
		}
	}
	std::vector<Arrangement> moves;
	moves.reserve(kept.Items().size());
	for (const auto& partial : kept.Items())
	{
		moves.push_back({.starts = {partial.starts.begin(), partial.starts.begin() + partial.count},
		                 .inReach = partial.inReach,
		                 .off = partial.off,
		                 .margin = partial.margin,
		                 .cost = partial.cost,
		                 .towns = {partial.towns.begin(), partial.towns.begin() + partial.count},
		                 .fittingTowns = partial.fitting});
	}
	return moves;
}

bool players::MoveBestToFront(std::vector<Arrangement>& arrangements, uint32_t players,
                              const std::function<bool(const Arrangement&)>& joined)
{
	// More starts come first, then fewer towns off the part of player one, then a joined arrangement
	const auto rankOf = [](const Arrangement& a, bool isJoined) {
		return std::tuple {a.starts.size(), -static_cast<int64_t>(a.townsOffPart), isJoined, a.inReach, -a.off, a.margin};
	};
	size_t bestIndex = 0;
	bool bestJoined = false;
	for (size_t i = 0; i < arrangements.size(); ++i)
	{
		const bool isJoined = joined(arrangements[i]);
		if (i == 0 || rankOf(arrangements[i], isJoined) > rankOf(arrangements[bestIndex], bestJoined))
		{
			bestIndex = i;
			bestJoined = isJoined;
		}
		if (isJoined && arrangements[i].starts.size() == players)
		{
			break;
		}
	}
	if (bestIndex > 0)
	{
		const auto best = arrangements.begin() + static_cast<std::ptrdiff_t>(bestIndex);
		std::rotate(arrangements.begin(), best, best + 1);
	}
	return bestJoined;
}

std::vector<Start> players::FindStarts(const Grid<float>& heights, const Grid<float>& seaDistance,
                                       const Grid<float>& riverDistance, Start first, std::span<const Start> townOffsets,
                                       const Ground& ground, const Settings& settings)
{
	if (PlayersOf(settings, townOffsets) <= 1)
	{
		return {};
	}
	const auto arrangements =
	    FindArrangements(heights, seaDistance, riverDistance, std::span(&first, 1), townOffsets, ground, settings, 1);
	if (arrangements.empty())
	{
		return {};
	}
	const auto& starts = arrangements.front().starts;
	return {starts.begin() + 1, starts.end()};
}

Start players::ChooseFirst(const Grid<float>& heights, const Grid<float>& seaDistance, const Grid<float>& riverDistance,
                           std::span<const Start> firsts, std::span<const Start> townOffsets, const Ground& ground,
                           const Settings& settings)
{
	if (firsts.empty())
	{
		return {.x = 0.0f, .z = 0.0f};
	}
	const auto arrangements = FindArrangements(heights, seaDistance, riverDistance, firsts, townOffsets, ground, settings, 1);
	return arrangements.empty() ? firsts.front() : arrangements.front().starts.front();
}

size_t players::TreesNear(std::span<const features::Feature> features, float townX, float townZ, float radius)
{
	return static_cast<size_t>(std::ranges::count_if(features, [&](const features::Feature& feature) {
		return feature.kind == features::Kind::Tree && feature.type != static_cast<uint8_t>(features::Tree::Burnt) &&
		       Distance(feature.x, feature.z, townX, townZ) <= radius;
	}));
}

StartGround players::GroundAfterLowering(const Grid<float>& heights, const Grid<float>& rises, const Grid<float>& drawnHeights,
                                         const HeightCurve& curve, Start start, Start templeOffset, float keepRadius,
                                         float farRise, const Settings& settings, const Grid<uint8_t>* lakes, float flatRadius)
{
	const auto plain = GroundAt(heights, rises, start.x, start.z, settings, lakes, flatRadius);
	return LowerLocally(heights, rises, drawnHeights, curve, start, templeOffset, keepRadius, farRise, settings, lakes,
	                    flatRadius, plain)
	    .ground;
}

void players::LowerNearGround(Grid<float>& heights, const HeightCurve& curve, std::span<const Start> starts,
                              std::span<const Start> templeOffsets, float keepRadius, float farRise, const Settings& settings)
{
	const int side = heights.side;
	// The most height in metres of each corner, and the level of the lowest temple near it
	Grid<float> mostHeights(side, std::numeric_limits<float>::max());
	Grid<float> levels(side, std::numeric_limits<float>::max());
	for (size_t player = 0; player < starts.size(); ++player)
	{
		const Start offset = player < templeOffsets.size() ? templeOffsets[player] : Start {.x = 0.0f, .z = 0.0f};
		const auto [templeX, templeZ] =
		    TempleCorner(static_cast<int>(starts[player].x), static_cast<int>(starts[player].z), offset);
		const auto level = TempleLevelAt(heights, curve, templeX, templeZ, settings);
		if (!level.has_value())
		{
			continue;
		}
		const int reach = LowerReach(curve, *level, farRise, settings);
		for (int x = std::max(templeX - reach, 0); x <= std::min(templeX + reach, side - 1); ++x)
		{
			for (int z = std::max(templeZ - reach, 0); z <= std::min(templeZ + reach, side - 1); ++z)
			{
				const float distance = Distance(static_cast<float>(x), static_cast<float>(z), static_cast<float>(templeX),
				                                static_cast<float>(templeZ));
				mostHeights.At(x, z) =
				    std::min(mostHeights.At(x, z), *level + MostRiseAt(settings, farRise, distance * k_MetresPerCorner));
				levels.At(x, z) = std::min(levels.At(x, z), *level);
			}
		}
	}
	// The height of each corner over the level becomes smaller by a smooth scale, so that the ridges and the valleys of a
	// mountain stay. The scale of a corner is the mean of the least needed scale round each corner in `k_SmoothReach`, so
	// it is never more than the needed scale.
	Grid<float> needed(side, 1.0f);
	for (size_t i = 0; i < needed.values.size(); ++i)
	{
		needed.values[i] = NeededScale(curve.MetresOf(heights.values[i]), levels.values[i], mostHeights.values[i]);
	}
	const auto sweep = [side](const Grid<float>& from, bool alongX, auto&& combine) {
		Grid<float> to(side, 1.0f);
		for (int x = 0; x < side; ++x)
		{
			for (int z = 0; z < side; ++z)
			{
				to.At(x, z) = combine(from, x, z, alongX);
			}
		}
		return to;
	};
	const auto least = [side](const Grid<float>& from, int x, int z, bool alongX) {
		float value = 1.0f;
		for (int k = -k_SmoothReach; k <= k_SmoothReach; ++k)
		{
			const int i = std::clamp(alongX ? x + k : x, 0, side - 1);
			const int j = std::clamp(alongX ? z : z + k, 0, side - 1);
			value = std::min(value, from.At(i, j));
		}
		return value;
	};
	const auto mean = [side](const Grid<float>& from, int x, int z, bool alongX) {
		float sum = 0.0f;
		for (int k = -k_SmoothReach; k <= k_SmoothReach; ++k)
		{
			const int i = std::clamp(alongX ? x + k : x, 0, side - 1);
			const int j = std::clamp(alongX ? z : z + k, 0, side - 1);
			sum += from.At(i, j);
		}
		return sum / static_cast<float>((2 * k_SmoothReach) + 1);
	};
	const auto scales = sweep(sweep(sweep(sweep(needed, true, least), false, least), true, mean), false, mean);
	const auto inKeptGround = [&](float x, float z) {
		return std::ranges::any_of(starts, [&](const Start& start) { return Distance(x, z, start.x, start.z) <= keepRadius; });
	};
	for (int x = 0; x < side; ++x)
	{
		for (int z = 0; z < side; ++z)
		{
			const float scale = scales.At(x, z);
			auto& height = heights.At(x, z);
			const float metres = curve.MetresOf(height);
			const float level = levels.At(x, z);
			if (scale >= 1.0f || metres <= level || inKeptGround(static_cast<float>(x), static_cast<float>(z)))
			{
				continue;
			}
			height = LoweredAltitude(curve, metres, level, scale);
		}
	}
}

void players::EvenTheWoods(std::vector<features::Feature>& features, const features::Ground& ground,
                           std::span<const Start> towns, const Settings& settings)
{
	if (towns.size() < 2)
	{
		return;
	}
	const auto metresOf = [](const Start& town) {
		return Start {.x = town.x * k_MetresPerCorner, .z = town.z * k_MetresPerCorner};
	};
	const auto near = [&](float x, float z) {
		return std::ranges::any_of(features, [&](const features::Feature& other) {
			if (other.kind == features::Kind::BigForest)
			{
				return features::UnderBigForest(other, x, z);
			}
			return Distance(x, z, other.x, other.z) < settings.treeGap;
		});
	};
	// The far woods first, then the near woods, so that the near woods keep their share
	for (const float radius : settings.woodRadii)
	{
		std::vector<size_t> counts;
		for (const auto& town : towns)
		{
			const auto place = metresOf(town);
			counts.push_back(TreesNear(features, place.x, place.z, radius));
		}
		const auto richest = static_cast<size_t>(std::distance(counts.begin(), std::ranges::max_element(counts)));
		const auto source = metresOf(towns[richest]);
		// The trees of the richest woods, in their order on the land
		std::vector<features::Feature> woods;
		std::ranges::copy_if(features, std::back_inserter(woods), [&](const features::Feature& feature) {
			return feature.kind == features::Kind::Tree && feature.type != static_cast<uint8_t>(features::Tree::Burnt) &&
			       Distance(feature.x, feature.z, source.x, source.z) <= radius;
		});
		const auto target = static_cast<size_t>(std::ceil(static_cast<float>(counts[richest]) * settings.woodShare));
		for (size_t start = 0; start < towns.size(); ++start)
		{
			const auto place = metresOf(towns[start]);
			// The copies keep the place of each tree from the town. When the ground does not take enough copies, the
			// places turn about the town by a quarter turn, then by a half turn and by three quarter turns.
			for (int turn = 0; turn < 4 && counts[start] < target; ++turn)
			{
				for (const auto& tree : woods)
				{
					if (counts[start] >= target)
					{
						break;
					}
					float dx = tree.x - source.x;
					float dz = tree.z - source.z;
					for (int quarter = 0; quarter < turn; ++quarter)
					{
						const float along = dx;
						dx = -dz;
						dz = along;
					}
					const float x = place.x + dx;
					const float z = place.z + dz;
					const float cornerX = x / k_MetresPerCorner;
					const float cornerZ = z / k_MetresPerCorner;
					if (!features::IsFree(ground, cornerX, cornerZ) ||
					    !features::Suits(static_cast<features::Tree>(tree.type), features::SpotAt(ground, cornerX, cornerZ)) ||
					    near(x, z))
					{
						continue;
					}
					auto copy = tree;
					copy.x = x;
					copy.z = z;
					copy.forest = 0;
					features.push_back(copy);
					++counts[start];
				}
			}
		}
	}
}

uint64_t players::SeedOfPlayer(uint64_t seed, uint32_t player)
{
	return PartSeed(StageSeed(seed, Stage::Players), player);
}
