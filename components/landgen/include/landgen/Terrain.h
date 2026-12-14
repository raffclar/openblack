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

#include <array>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "landgen/CornerCache.h"
#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"
#include "landgen/Random.h"

/// The shape of the land: the first heights and the erosion that wears them. Heights are in the altitude units of a
/// landscape (0.67 m each), with the sea bed below 0. The corners are 10 m apart.
namespace openblack::landgen::terrain
{
/// The highest altitude that a landscape can hold
constexpr float k_HighestAltitude = 255.0f;
/// The highest altitude that the game draws at sea level
constexpr float k_SeaLevel = 3.0f;

/// The outline of one island: its middle as a part of the map, and its size as a part of the usual island
struct Outline
{
	float centreU {0.5f};
	float centreV {0.5f};
	float size {1.0f};
};

struct BaseSettings
{
	/// The islands of the land. With no island in the list, the land is one island of the usual size in the middle of
	/// the map. The coast and the mountain ranges of a smaller island have the same shape at a smaller scale. The hills
	/// and the slope from the coast to the plains keep their size in metres.
	std::vector<Outline> islands;
	/// The corners next to each edge of the map that stay under the sea, so that the land is an island
	int seaMargin {40};
	/// How many mountain ranges cross the island
	int ranges {0};
	/// The height of a crest of a range, before the erosion wears it
	float mountainHeight {300.0f};
	/// The height of the inland plains, and the part of the land from the coast inwards where the ground rises to them
	float plainHeight {42.0f};
	float plainRise {0.1f};
	/// The height of the hills on the plains, up or down
	float hillHeight {100.0f};
	/// How much of the map the island takes, from about -0.3 (small) to 0.3 (large)
	float landAmount {0.0f};
	/// The largest change of the noise of the outline
	float outlineNoise {0.55f};
	/// The length of the coast for each square kilometre of land, after the erosion and the lakes. The seed picks it
	/// between the shortest and the longest coast of the lands of the story, 4.37 and 6.36 km. These lands have this
	/// length at all their sizes, from 1.1 to 3.9 km2.
	float coastLow {4.37f};
	float coastHigh {6.36f};
	/// How far the coast after the erosion and the lakes can be from the wanted length, as a part of it
	float coastTolerance {0.05f};
	/// The length of the coast of the outline before the erosion. Without it, the outline has the length that the seed
	/// picks. The erosion wears the small bays away, so the generator can ask for a longer outline.
	std::optional<float> outlineCoast;
	/// The bays of the coast: the deepest cut of the noise into the land, and its waves across the map. The waves have
	/// the same size in metres on each island. The outline takes the most shallow cut that gives the coast its length.
	float deepestCove {1.0f};
	float coveFrequency {22.0f};
	/// How far inland the cut of the bays goes, in units of the land value of the outline. The cut becomes less from
	/// the coast inwards and stops here. The land value rises by 0.1 over about 340 m. The deepest bay of each land of
	/// the story goes 316 to 816 m into the land. With this reach, the deepest bays of the generated islands of that size
	/// go 394 to 713 m.
	float coveReach {0.32f};
	/// The most land that the bays can put outside the largest piece of each island, after the erosion and the lakes.
	/// The main island of each land of the story holds 98.8% of its land or more. A piece smaller than the smallest
	/// piece goes under the sea later, so it does not count.
	float strayLand {0.012f};
	int smallestPiece {100};
	/// The half width of a neck of land in corners. When the bays put too much land outside the main pieces, the
	/// outline keeps a neck of land open to each piece that the bays cut off. Each side of a neck has the shore steps
	/// of the sea, which go up to 4 corners into the land on the lands of the story.
	int neckHalfWidth {4};
	/// How many hollows the low land has, each a radius in corners, to hold the lakes and lagoons
	int hollows {6};
	float hollowRadius {16.0f};
	/// The highest ground where a hollow can be, and the altitude of its floor
	float hollowGround {15.0f};
	float hollowFloor {-6.0f};
};

/// The coast of the dry corners of a map
struct OutlineCoast
{
	/// The length of the coast for each square kilometre of land, in km. A coast corner is a dry corner next to a wet
	/// corner along an axis, as the land measure counts it.
	float kmPerKm2 {0.0f};
	/// The part of the land that is outside the largest pieces
	float stray {0.0f};
	/// The count of the pieces with the smallest piece of corners or more
	size_t pieces {0};
};

/// The coast of the dry corners. The largest pieces (one for each island) are the main land. The pieces smaller than
/// the smallest piece do not count.
[[nodiscard]] OutlineCoast CoastOf(const Grid<uint8_t>& dry, size_t mainPieces, int smallestPiece);

/// Keeps a neck of land open from each piece of the dry corners outside the main pieces to a main piece. A neck goes
/// along the shortest line of corners that are dry in `uncut` (the outline before the bays) and wet in `dry`. The neck
/// has the neck half width of the settings on each side of the line. A piece smaller than the smallest piece, or with
/// no such line, gets no neck. The function makes the corners of the necks dry and gives them in order.
[[nodiscard]] std::vector<uint32_t> KeepNecks(Grid<uint8_t>& dry, const Grid<uint8_t>& uncut, size_t mainPieces,
                                              const BaseSettings& settings);

/// The length of the coast after the erosion that the seed picks, in km for each square kilometre of land
[[nodiscard]] float WantedCoast(uint64_t seed, const BaseSettings& settings);

/// The size in corners of each pond at the sea level on the eight lands of the story. A pond is water at altitude 1 or
/// lower that the land closes, with no join to the open sea along an axis.
inline constexpr std::array<int, 74> k_StoryPondCorners {
    1,  1,  1,  1,  1,  1,  1,  1,  1,  1,  1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   1,   2,   2,  2,
    3,  4,  4,  5,  5,  5,  5,  5,  6,  6,  7,   7,   7,   7,   8,   9,   10,  10,  10,  11,  13,  14,  16,  20, 21,
    22, 22, 28, 28, 31, 39, 40, 47, 86, 89, 118, 127, 128, 134, 177, 205, 310, 350, 457, 481, 507, 512, 562, 563};

/// The ponds at the sea level that a land with a short coast gets. The limits are the largest values of the lands of
/// the story.
struct PondSettings
{
	/// The farthest that a pond goes from the water of the shape, in corners. On the lands of the story, the open sea is
	/// 1.4 to 45.5 corners from the nearest corner of each pond.
	float farthestWater {45.5f};
	/// The highest ground that a pond can take: the height of the inland plains (see BaseSettings). A pond keeps out of
	/// the rings round the water, and little low land is out of these rings. On ground up to the plains, the ground round
	/// the ponds has the heights of the ground round the ponds of the story.
	float highestGround {42.0f};
	/// The altitude of the bed of a pond. This is the bed of a lake at the sea level.
	float bed {-3.0f};
	/// The most ponds for each square kilometre of land. Land 3 has 8.18.
	float mostPerKm2 {8.18f};
	/// The most water of the ponds as a part of the land. The ponds of the land for three players cover 15.2%.
	float mostWater {0.152f};
	/// The most coast of the ponds as a part of the coast. The ponds of the land for three players give 56%.
	float mostCoast {0.56f};
};

/// The ponds that DigPonds made, and the coast after them in km for each square kilometre of land
struct DugPonds
{
	int count {0};
	size_t corners {0};
	float kmPerKm2 {0.0f};
};

/// Digs ponds at the sea level into the plains near the water, until the coast has the wanted length or a limit
/// stops the ponds. The seed picks each place and each size from the sizes of the ponds of the story. A pond grows
/// from its first corner in a random order. A pond keeps out of the first k_PondWaterRings rings round the water of
/// the shape, so no thin bar of land forms between the pond and the sea. Each pond keeps at least one dry corner between
/// it and another pond, so it does not join other water and the land stays in its pieces. No pond takes a corner of
/// `keep`. The coast counts as CoastOf counts it.
[[nodiscard]] DugPonds DigPonds(Grid<float>& heights, uint64_t seed, float wanted, int smallestPiece,
                                std::span<const uint8_t> keep, const PondSettings& settings);

/// The first heights of the island: an outline of warped noise, plains and hills, and mountain ranges along random
/// lines, each with ridged noise for its crests and valleys. The bays cut into the outline until its coast has the
/// length of the outline coast. Hollows in the low land below the hollow ground hold the lakes.
[[nodiscard]] Grid<float> BaseHeights(int side, uint64_t seed, const BaseSettings& settings);

/// The first heights of one seed, as BaseHeights gives them, for more than one outline coast. The parts of each corner
/// that do not change with the depth of the bays are made one time. The coast of each depth that the outline tried is
/// kept. Thus a different outline coast only cuts the bays again.
class BaseShape
{
public:
	/// The settings give all the values except the outline coast
	BaseShape(int side, uint64_t seed, const BaseSettings& settings);

	/// The first heights for the outline coast of the settings. All the other values of the settings must be the values
	/// that the shape got when it was made.
	[[nodiscard]] Grid<float> Heights(const BaseSettings& settings);

	/// The parts of the first height of a corner that do not change with the depth of the bays
	struct Corner
	{
		/// The land value of the outline before the bays, above 0 on the land
		float land;
		/// The cut of the bays at the depth of 1, 0 or less
		float cove;
		/// From 0 at the edge of the map to 1 inside the sea margin
		float edge;
		/// The noise of the hills, from -1 to 1
		float hill;
		/// The height of the mountain ranges as a part of the mountain height
		float mountain;
	};

private:
	/// The dry corners of a depth of the bays, their coast, and the corners of the necks
	struct Cut
	{
		OutlineCoast coast;
		std::vector<uint32_t> necks;
	};

	/// Fills the dry corners of a depth of the bays. If the bays put too much land outside the main pieces, the outline
	/// keeps the necks of land open.
	[[nodiscard]] Cut CutAt(float depth, const BaseSettings& settings);

	/// The cut of the outline at a depth of the bays. The shape keeps the cut of each depth that it tried.
	[[nodiscard]] const Cut& CutOf(float depth, const BaseSettings& settings);

	/// The coast of the outline at a depth of the bays
	[[nodiscard]] float CoastAt(float depth, const BaseSettings& settings);

	int _side;
	uint64_t _seed;
	std::vector<Corner> _corners;
	/// The random numbers after the mountain ranges, which the hollows use
	Random _random;
	/// The depths of the bays that the outline tried, and the cut of each
	std::vector<std::pair<float, Cut>> _cuts;
	Grid<uint8_t> _dry;
	/// The dry corners of the outline before the bays
	Grid<uint8_t> _uncut;
};

struct HydraulicSettings
{
	/// How many drops of rain fall, each at a random corner
	int drops {400000};
	/// The most steps that a drop takes before it dries up
	int steps {80};
	/// How much a drop keeps its direction rather than flow down the slope, from 0 to 1
	float inertia {0.05f};
	/// How much sediment a drop can hold, for its speed, water and the drop of its height
	float capacity {4.0f};
	float minCapacity {0.01f};
	/// The part of the free capacity that a drop takes from the ground in a step
	float erosion {0.3f};
	/// The part of the sediment above the capacity that a drop puts down in a step
	float deposition {0.3f};
	/// The part of its water that a drop loses in a step
	float evaporation {0.012f};
	float gravity {4.0f};
	/// The radius in corners from which a drop takes ground
	int radius {3};
	/// The scale from altitude units to the units of the drop's slope. Lower values make the slopes gentler for the drops.
	float heightScale {0.067f};
};

/// Rain wears the land: drops run down the slopes, take ground where they speed up and put it down where they slow
/// down or go into the sea. Valleys cut into the slopes and the sediment fills the low ground.
void ErodeHydraulic(Grid<float>& heights, uint64_t seed, const HydraulicSettings& settings);

struct ThermalSettings
{
	int passes {30};
	/// The steepest difference of altitude to the next corner along an axis that the ground keeps on the plains and on
	/// the mountains. Between them the limit changes with the altitude.
	float plainTalus {9.0f};
	float mountainTalus {18.0f};
	/// The part of the ground above the limit that slides down in a pass
	float rate {0.4f};
};

/// The ground of the slopes that are too steep slides down to the corners below them, until no slope is steeper than
/// its limit. All the corners slide at the same time in a pass, so that the order of the corners has no effect. The
/// corners that have a value other than 0 in the fixed span do not move, and no ground slides to or from them.
void ErodeThermal(Grid<float>& heights, const ThermalSettings& settings, std::span<const uint8_t> fixed = {});

/// The heights of a land before the thermal erosion, and after each of its passes
struct ThermalPasses
{
	Grid<float> start;
	std::vector<Grid<float>> passes;
};

/// The heights of ErodeThermal after each pass, for `heights` and the same settings and fixed corners
[[nodiscard]] ThermalPasses ThermalPassesOf(const Grid<float>& heights, const ThermalSettings& settings,
                                            std::span<const uint8_t> fixed = {});

/// Gives `heights` the heights of ErodeThermal, with the passes of another land of the same size, settings and fixed
/// corners. In each pass, only the corners where the two lands differ and their neighbours get other heights than the
/// other land. Thus a land that differs from the other land at few corners erodes quickly.
void ErodeThermalNear(Grid<float>& heights, const ThermalPasses& passes, const ThermalSettings& settings,
                      std::span<const uint8_t> fixed = {});

struct TerraceSettings
{
	/// The altitude of the lowest edge of a terrace, from the lowest to the highest that the seed can pick
	float firstLevelLow {13.073f};
	float firstLevelHigh {30.53f};
	/// The difference of altitude between two edges, from the lowest to the highest that the seed can pick
	float spacingLow {51.999f};
	float spacingHigh {57.87f};
	/// No edge is higher than this altitude
	float highestLevel {235.0f};
	/// The part of the shape of the ground that a terrace keeps: less on the low land, more on the mountains
	float keepLow {1.6f};
	float keepHigh {0.84f};
	float keepLowAltitude {90.0f};
	float keepHighAltitude {190.0f};
	/// The noise that moves the edges of the terraces: its largest change of altitude, and its waves across the map
	float edgeNoise {310.0f};
	float edgeFrequency {16.0f};
	/// How far the warp moves the noise of the edges, in waves of the noise, and the part of the noise that is ridged
	float edgeWarp {2.0f};
	float edgeRidge {0.7f};
	/// The largest change of the edge noise on the calm parts of the land, and the waves of the calm and rough parts
	/// across the map. The edge noise is the change on the rough parts.
	float calmNoise {120.0f};
	float roughFrequency {3.0f};
	/// An area of a step with fewer corners than this goes down one step
	int smallestArea {17};
	/// The low land rises slower and slower above this part of the first edge, and stays below the first edge
	float lowKnee {0.6f};
	/// The rise of the face of a cliff in altitude units for each corner, from the lowest to the highest that the noise
	/// gives. 16 is about 47 degrees and 34 is about 66 degrees.
	float cliffRiseLow {28.744f};
	float cliffRiseHigh {36.749f};
	float cliffFrequency {11.0f};
};

/// The altitudes of the edges of the terraces for the seed, from the lowest up
[[nodiscard]] std::vector<float> TerraceLevels(uint64_t seed, const TerraceSettings& settings);

/// The step of a terrace for each corner: the index of the edge of the terrace that the corner is on (0 below the first
/// edge). The edge noise moves each corner up or down before the step is found. A corner that is higher or lower than
/// its four neighbours along the axes takes the nearest step of the neighbours, so that no step holds one corner only.
/// A corner that has a value in the highest edge span is on no step whose edge is above that altitude.
/// A cache of the edge noise lets a second call on new heights of the same seed and settings use the noise again.
[[nodiscard]] Grid<uint8_t> TerraceSteps(const Grid<float>& heights, std::span<const float> levels, uint64_t seed,
                                         const TerraceSettings& settings, std::span<const float> highestEdge = {},
                                         CornerCache* edgeNoise = nullptr);

/// The noise of the terraces at each corner. A second call of Terrace on new heights of the same seed and settings
/// uses it again.
struct TerraceNoise
{
	/// The change of the height by the edge noise
	CornerCache edges;
	/// The rise of a cliff for each corner of its width
	CornerCache cliffRises;
};

/// The gaps in the cliffs of the terraces. On the lands of the story, the lines of steep ground end in the open ground,
/// so that a walk can go round them. Each terrace gets a gap in its cliff, where the ground rises to the edge as a slope
/// that a way can climb.
struct TerraceGaps
{
	/// The curve that gives the metres of an altitude
	HeightCurve curve;
	/// The high ground goes down after the terraces (see LowerHighGround) with this knee and ceiling. The climb of a gap
	/// is the climb on the lowered ground.
	float lowKnee;
	float lowCeiling;
	/// The rise over run of the slope of a gap
	float climb;
};

/// Cuts the land above the first edge into flat terraces with sharp cliffs between them, as on the lands of the story.
/// Each terrace keeps a part of the shape of its ground. The cliff is on the low side of an edge: the ground rises to the
/// edge in the width of the cliff. The land below the first edge, and the sea, do not change. The result has 1 for each
/// corner of a cliff, so that the erosion after this stage can keep the cliffs.
/// The highest edge span limits the steps as TerraceSteps does.
/// With gaps, each area of one step gets one gap in the cliff down from its edge. The gap is at the corner below the edge
/// with the highest ground. In a circle round that corner, the ground rises to the edge at the climb of the gaps, and the
/// circle is large enough for this slope to come down to the step below. The corners of a gap are not cliff corners.
[[nodiscard]] Grid<uint8_t> Terrace(Grid<float>& heights, uint64_t seed, const TerraceSettings& settings,
                                    std::span<const float> highestEdge = {}, TerraceNoise* cache = nullptr,
                                    const std::optional<TerraceGaps>& gaps = std::nullopt);

struct MassifSettings
{
	/// How many massifs the land has, from the lowest to the highest that the seed can pick
	int countLow {9};
	int countHigh {13};
	/// The high ground of each massif is a plateau: the ground in its 50 m line. The first massif of the land is the
	/// largest plateau. The part of the land in its 50 m line is from the lowest to the highest that the seed can pick.
	/// On the lands of the story, the largest plateau takes 3.68% to 21.99% of the land.
	float mainShareLow {0.0368f};
	float mainShareHigh {0.2199f};
	/// The same part for each other plateau: the other massifs and the lower peaks. On the lands of the story, the
	/// other plateaus take 0.31% to 14.43% of the land.
	float sideShareLow {0.0031f};
	float sideShareHigh {0.1443f};
	/// The altitude of the 50 m line, where the high ground of a plateau starts
	float plateauLine {74.627f};
	/// The narrowest gap between the 50 m lines of two plateaus, in corners. On the lands of the story it is 20 m.
	float plateauGap {2.0f};
	/// The altitude of the summit of the largest plateau, from the lowest to the highest that the seed can pick. The
	/// summit of each other plateau rises above the 50 m line by the rise of the largest plateau, times the ratio of the
	/// two radii of the 50 m lines to the power below (as in the profile of a peak). The plateaus of the story give this
	/// power: a small plateau is steeper than a large plateau.
	float summitLow {240.0f};
	float summitHigh {254.0f};
	float risePower {0.649f};
	/// The power of the profile of a peak: 1 is a straight cone, more is steep at the summit and gentle at the foot, and
	/// less is gentle at the summit and steep at the foot. On the plateaus of the story, the part of each plateau above
	/// the 75 m and 100 m lines agrees with a power of 0.8 for the summit of the plateau.
	float profile {0.8f};
	/// How many lower peaks stand next to the main peak of a massif, from the lowest to the highest that the seed can pick.
	/// Each lower peak is a plateau of its own, out of the 50 m line of the main peak.
	int sidePeaksLow {1};
	int sidePeaksHigh {2};
	/// The main peak of a massif is at least this many of its radii from the sea
	float seaClearance {0.3f};
	/// How many places the seed tries for each massif. The place farthest from the sea takes the massif.
	int tries {12};
	/// The spurs: the waves of the spur noise round a peak, and the depth of the gullies between the spurs as a part of
	/// the height of the peak. The plateaus of the lands of the story have no gullies: the walls of a gully would join
	/// the cliff rings of a plateau into one band.
	float spurWaves {2.5f};
	float gullyDepth {0.0f};
	/// How much the spurs turn from the summit to the foot, in waves of the spur noise
	float spurBend {5.0f};
	/// How much the noise moves the outline of a peak, as a part of its radius, and the waves of that noise across the map
	float outline {0.2f};
	float outlineFrequency {6.0f};
	/// The cliff bands of the massifs: the rise of a band in altitude units, from the lowest to the highest that the seed
	/// can pick, the part of the width of a band that its cliff takes, and the part of the rise of the band that the cliff
	/// takes. The rest of the band is a slope. The cliff takes all the rise, so that the bench between two cliff rings is
	/// flat, as the tops of the plateaus of the story.
	float bandLow {44.184f};
	float bandHigh {55.541f};
	float faceWidth {0.1f};
	float faceRise {1.0f};
	/// How far the noise moves the cliff bands up or down in altitude units, and the waves of that noise across the map.
	/// The noise moves a band by half the bench at most, so that a cliff ring never touches the next ring.
	float bandNoise {35.0f};
	float bandFrequency {14.0f};
	/// Away from the massifs, the edge noise of the terraces lifts the ground by this many altitude units at most
	float lowlandRise {84.0f};
	/// The land away from the massifs rises slower and slower above the knee, and stays below the ceiling
	float lowlandKnee {60.572f};
	float lowlandCeiling {85.907f};
};

/// A peak of a massif, in corners, and the altitude of its summit
struct Peak
{
	float x;
	float z;
	float radius;
	float summit;
};

/// The peaks of the massifs of the land. Each peak is a plateau: the size of its 50 m line is a part of the land, and the
/// 50 m lines of two peaks never touch. The main peak of each massif is on the place farthest from the sea of the places
/// that the seed tries. The lower peaks stand next to it.
[[nodiscard]] std::vector<Peak> PlaceMassifs(const Grid<float>& heights, uint64_t seed, const MassifSettings& settings);

/// The height of the massifs at each corner, and 0 away from them. Each peak is a cone with the profile of the settings.
/// Spurs go out from the summit with gullies between them. The height always goes down from a summit
/// to the foot, so that the water can flow off a massif.
[[nodiscard]] Grid<float> MassifHeights(int side, std::span<const Peak> peaks, uint64_t seed, const MassifSettings& settings);

/// Puts the massifs on the land: each corner takes the height of the massifs where they are higher. A flood from the
/// sea and the edges of the map then fills the hollows that the massifs close. The corners that the massifs take are no
/// longer cliffs.
void RaiseMassifs(Grid<float>& heights, const Grid<float>& massifs, Grid<uint8_t>& cliffs);

/// The ground above the knee rises slower and slower, and stays below the ceiling. The ground below the knee does not
/// change. A ceiling that is not above the knee changes nothing.
void LowerHighGround(Grid<float>& heights, float knee, float ceiling);

struct RollSettings
{
	/// The largest change of altitude of the rolling ground, up or down, on the calm and on the rough parts of the land
	float calmAmount {10.015f};
	float roughAmount {21.934f};
	/// The waves of the noise of the rolling ground across the map, its octaves and the part of it that is ridged
	float frequency {18.0f};
	int octaves {3};
	float ridge {0.946f};
	/// The waves across the map of the noise that divides the calm and rough parts, and the part of the land that is calm
	float partFrequency {4.0f};
	float calmShare {0.302f};
	/// The rolling ground starts at this distance from the sea in corners, and gets its full change at the second distance
	float seaStart {4.0f};
	float seaFull {12.0f};
	/// The change is full below the first altitude and stops at the second, so that the high ground keeps its summits
	float highStart {57.302f};
	float highEnd {87.543f};
	/// The part of a fall of the ground that the high ground keeps, so that valleys cut into the high plateaus
	float highFall {0.984f};
	/// The rolling ground rises in steps: the rise of a step in altitude units (0 for no steps), the part of the width
	/// of a step that its face takes, and the part of the rise that the face takes
	float stepRise {23.961f};
	float stepFace {0.166f};
	float stepFaceRise {0.569f};
};

/// Makes the ground roll: noise of short waves moves the land up and down, more on the rough parts and on the high
/// ground. The shore and the sea do not change. A flood from the sea then fills the pits that the noise makes.
/// The noise of the rolling ground at each corner. A second call of RollGround on new heights of the same seed and
/// settings uses it again.
struct RollNoise
{
	/// The largest change of the ground, from the calm and rough parts
	CornerCache amounts;
	/// The noise of the waves, from -1 to 1
	CornerCache shapes;
};

void RollGround(Grid<float>& heights, uint64_t seed, const RollSettings& settings, RollNoise* cache = nullptr);

/// The altitudes of the first corners from the water, at distances 1 to 4, as on all the lands of the story. The game
/// draws the first three at the sea level, and the fourth is the first ground above the water.
constexpr std::array<float, 4> k_ShoreSteps {2.0f, 3.0f, 3.2f, 4.0f};

/// The first rings of corners round the water always hold the shore steps. A ring holds the corners that are the same
/// number of corners away from the water along the two axes, so the diagonal corner three corners away is in ring 3.
constexpr int k_StepRings = 3;

/// The rings round the water of the shape that a pond keeps out of (DigPonds): the step rings of the pond, the step
/// rings of the water and one corner more. Thus land out of the step rings of both is between them, and no bar of shore
/// steps forms between a pond and the sea. On the lands of the story, 98% of the corners of the ponds are 7 corners or
/// more from the sea, and each pond of more than 22 corners is 9 corners or more from the sea.
constexpr int k_PondWaterRings = (2 * k_StepRings) + 1;

/// A point of the spread of the end of the flat strip along a coast
struct StripEdge
{
	/// The distance from the water, in corners
	float distance;
	/// The part of the coast where the flat strip goes to this distance or farther
	float share;
};

/// The end of the flat strip on the lands of the story, on the coasts that have no beach. Out of the first k_StepRings
/// rings, the part of the ground at altitude 4 or lower at each distance from the sea, less the part of the land 12 to 40
/// corners from the sea at altitude 4 or lower (1.4%). The data is from the 8 lands of the story, with no change where
/// the part increases with the distance.
constexpr std::array k_StripEdges {
    StripEdge {.distance = 3.606f, .share = 1.0f},    StripEdge {.distance = 4.0f, .share = 0.507f},
    StripEdge {.distance = 4.123f, .share = 0.507f},  StripEdge {.distance = 4.472f, .share = 0.331f},
    StripEdge {.distance = 5.102f, .share = 0.163f},  StripEdge {.distance = 5.764f, .share = 0.094f},
    StripEdge {.distance = 6.193f, .share = 0.081f},  StripEdge {.distance = 6.708f, .share = 0.059f},
    StripEdge {.distance = 7.116f, .share = 0.054f},  StripEdge {.distance = 7.709f, .share = 0.04f},
    StripEdge {.distance = 8.138f, .share = 0.031f},  StripEdge {.distance = 8.708f, .share = 0.029f},
    StripEdge {.distance = 9.223f, .share = 0.02f},   StripEdge {.distance = 9.866f, .share = 0.012f},
    StripEdge {.distance = 10.156f, .share = 0.012f}, StripEdge {.distance = 10.732f, .share = 0.01f},
    StripEdge {.distance = 11.198f, .share = 0.005f}, StripEdge {.distance = 11.682f, .share = 0.005f},
    StripEdge {.distance = 12.0f, .share = 0.0f},
};

/// The end of the low ground behind a beach on the lands of the story. The ground of a beach goes up to the back of the
/// beach at this end, thus the data counts the ground at the altitude of the back. On the coast where the highest land
/// within 50 m is lower than 6 m, the data is the part of the ground at each distance from the sea at altitude 6 or
/// lower. It is less the part of the land 12 to 40 corners from the sea at altitude 6 or lower (1.45%). The data is
/// from the 8 lands of the story, with no change where the part increases with the distance. Past this end, the sand of
/// a beach goes up the dunes.
constexpr std::array k_BeachFlatEdges {
    StripEdge {.distance = 3.606f, .share = 1.0f},   StripEdge {.distance = 4.0f, .share = 0.976f},
    StripEdge {.distance = 4.123f, .share = 0.939f}, StripEdge {.distance = 5.0f, .share = 0.923f},
    StripEdge {.distance = 5.385f, .share = 0.865f}, StripEdge {.distance = 5.657f, .share = 0.846f},
    StripEdge {.distance = 5.831f, .share = 0.775f}, StripEdge {.distance = 6.325f, .share = 0.539f},
    StripEdge {.distance = 6.708f, .share = 0.493f}, StripEdge {.distance = 7.616f, .share = 0.239f},
    StripEdge {.distance = 8.0f, .share = 0.206f},   StripEdge {.distance = 8.062f, .share = 0.162f},
    StripEdge {.distance = 10.0f, .share = 0.0f},
};

/// The beach coast of the lands of the story has no land 6 m or higher within 50 m of the coast corner, and the beach
/// share counts this coast. Thus a beach keeps its ground at altitude 8 or lower (5.36 m, the highest altitude under
/// 6 m) up to 6 corners from the water. The coast corner is 1 corner from the water, and 50 m is 5 corners.
constexpr float k_BeachLowTop = 8.0f;
constexpr float k_BeachLowReach = 6.0f;

/// The distance where the flat strip ends on the given part of the coast. The edges go from the nearest to the farthest,
/// and the share of each edge is not more than the share of the edge before it. A share of 1 gives the nearest edge, a
/// share of 0 gives the farthest edge, and the distance between two edges is along the line between them.
[[nodiscard]] float StripEdgeAt(std::span<const StripEdge> edges, float share);

/// The beach sectors of a coast. The noise of the sectors divides the coast into beaches, banks and cliffs.
struct BeachSectors
{
	/// The noise where a corner is half beach. Plus infinity gives no beach, and minus infinity gives all beach.
	float middle;
	/// The width of the noise where a bank changes into a beach
	float blend;
	/// The beach weight of a corner with the given noise, from 0 (no beach) to 1 (all beach)
	[[nodiscard]] float Weight(float sector) const;
};

/// The beach sectors that put the given share of the coast above the middle. coast holds the noise of each corner of
/// the coast.
[[nodiscard]] BeachSectors FindBeachSectors(std::vector<float> coast, float share, float blend);

struct ShelfSettings
{
	/// The sea next to the land is this high or lower, so that each corner of the sea holds water. At the end, the sea
	/// that touches the land is at this height, and the open sea is at altitude 0 (EdgeTheSea).
	float seaFloor {1.0f};
	/// The waves across the map of the noise that divides the coast into beaches, banks and cliffs
	float sectorFrequency {7.0f};
	/// The part of the coast that can rise (RisingCoast) that is a beach. The corners of that coast with the highest
	/// noise are the beach. On the 8 lands of the story, 775 of the 10227 corners of the coast that can rise have no land
	/// 6 m or higher within 50 m. The other coast is low because it is only shore steps.
	float beachShare {0.0758f};
	/// The width of the noise where a bank changes into a beach. The middle of this width is at the noise that gives the
	/// beach share.
	float beachBlend {0.1f};
	/// The coast is a cliff where the noise is below the start, and all cliff below the full value
	float cliffStart {0.15f};
	float cliffFull {-0.05f};
	/// The width of a beach in corners from the water, from the lowest to the highest that the noise gives. The widest
	/// is the widest sand of the lands of the story (the 90th percentile of the distance of the sand from the sea is
	/// 60 to 125 m).
	float beachLow {6.0f};
	float beachHigh {12.5f};
	/// The altitude of the back of a beach. The front of the beach is at the fourth shore step.
	float beachBack {6.0f};
	/// The rise of the dunes behind a beach, in altitude units for each corner
	float duneRise {4.0f};
	/// The rise of the bank behind the strip, in altitude units for each corner, from the lowest to the highest that the
	/// noise gives. 10 is about 34 degrees and 22 is about 56 degrees.
	float bankLow {10.0f};
	float bankHigh {22.0f};
	float frequency {9.0f};
	/// The waves across the map of the noise that puts each part of the coast at its place in the spread of the end of
	/// the flat strip. Thus the low ground 5 to 6 corners from the sea changes along the coast as on the lands of the
	/// story. The value is the least-squares fit of the correlation of this low ground 1 to 8 corners apart, on 20 seeds
	/// against the 8 lands of the story. With the old 9 waves, a low part held for 20 corners or more along the coast.
	float stripFrequency {44.0f};
	/// The spread of the end of the flat strip along the coast, as on the lands of the story. The noise of the shore puts
	/// each part of the coast at its place in the spread. A beach can make the strip wider.
	std::span<const StripEdge> stripEdges {k_StripEdges};
	/// The spread of the end of the flat ground of a beach along the coast, as on the lands of the story. An empty span
	/// keeps the beach flat to its width.
	std::span<const StripEdge> beachFlatEdges {k_BeachFlatEdges};
	/// The cliffs: the rise of the face for each corner, and the altitude of the top, from the lowest to the highest
	/// that the noise gives
	float cliffRise {28.0f};
	float cliffTopLow {40.0f};
	float cliffTopHigh {70.0f};
	/// The top of a cliff stays level for this many corners, then falls by the back slope for each corner. On the lands
	/// of the story the top of a sea cliff is a ridge: 2 to 6 corners behind it, 11-18% of the ground is within 2 m of
	/// the top, the median fall is 7-18 m and 10-26% is flat (all lands but ThreeGods).
	float cliffDepth {2.0f};
	float cliffBack {14.0f};
	/// No lake covers a corner this near to the ground that a sea cliff lifts, in corners. On the lands of the story, 0 to
	/// 0.5% of the ground 1 to 8 corners behind a sea cliff is water.
	float cliffBasinReach {8.0f};
	/// A cliff does not rise within the first distance of a river, and rises fully from the second distance, in corners
	float riverStart {2.0f};
	float riverFull {8.0f};
	/// A piece of land with fewer corners than this, apart from the other land, goes under the sea. The lands of the story
	/// have one to four islands.
	int smallestIsland {100};
	/// The thin land that the story does not have goes under the sea (SinkingThinLand). Thin land is only shore steps, so
	/// its coast is low. On the 8 lands of the story, 98% of the coast has land out of the step rings within 50 m.
	bool sinkThinLand {true};
};

/// The noise of the shore at each corner of a land. It comes from the seed and the place of the corner, and not from the
/// heights. Thus each shore of the land can use the same noise. ShoreShelf makes the noise other than the edge noise the
/// first time that it needs the noise of a corner.
struct ShoreNoise
{
	/// The bits of `made` for the noise that a corner has
	static constexpr uint8_t k_Sector = 1;
	static constexpr uint8_t k_Bank = 2;
	static constexpr uint8_t k_BeachWidth = 4;
	static constexpr uint8_t k_CliffTop = 8;
	/// The noise that gives the place of the end of the flat strip in its spread
	Grid<float> edges;
	/// The rank of the edge noise of each corner in the edge noise of all the corners. Equal values have the same rank.
	std::vector<uint32_t> edgeRanks;
	uint32_t edgeRankCount {0};
	/// The noise that divides the coast into sectors
	Grid<float> sectors;
	/// The rise of a bank, the width of a beach and the height of the top of a cliff
	Grid<float> banks;
	Grid<float> beachWidths;
	Grid<float> cliffTops;
	/// The noise that each corner has, in the bits above
	Grid<uint8_t> made;
};

/// The noise of the shore of ShoreShelf for each corner of a land with `side` corners along each axis
[[nodiscard]] ShoreNoise ShoreNoiseOf(int side, uint64_t seed, const ShelfSettings& settings);

/// Makes the coast as on the lands of the story: the sea, the shore steps, then a beach, a bank or a cliff. The noise
/// divides the coast into sectors. A beach is a long flat strip of low ground with dunes behind it. A cliff rises
/// steeply from the shore steps, also where the land behind is low, but not at the rivers. On a bank, the ground near
/// the water goes down to the strip. The flat strip ends at a different distance on each part of the coast
/// (stripEdges). The result is the width of the flat strip at each corner, in corners from the water. riverDistance can be
/// null. When seaCliffs is not null, it gets 1 at each corner that a cliff lifts. A low corner with 1 in dry is land, not
/// water: the shore makes no steps round it. When dunes is not null, it gets 1 at each corner of a beach between the end
/// of its flat ground and its width, where the sand goes up the dunes. When shoreNoise is not null, it holds the noise of
/// ShoreNoiseOf for this land, so that the shore does not make the noise again. The shore adds the noise that it makes.
[[nodiscard]] Grid<float> ShoreShelf(Grid<float>& heights, const Grid<float>* riverDistance, uint64_t seed,
                                     const ShelfSettings& settings, Grid<uint8_t>* seaCliffs = nullptr,
                                     std::span<const uint8_t> dry = {}, Grid<uint8_t>* dunes = nullptr,
                                     ShoreNoise* shoreNoise = nullptr);

/// Puts each piece of land with fewer than smallest corners under the sea, at the sea floor. A piece is the corners above
/// the sea floor that join along the sides of the corners, so the low shore steps are a part of the land. Returns the
/// count of corners that went under the sea.
size_t SinkSmallIslands(Grid<float>& heights, int smallest, float seaFloor);

/// Gives the sea the bed of the lands of the story. A corner of water has an altitude of 1 or lower. A corner of water
/// that touches a corner of land (one of its eight neighbours) goes to the sea floor, one step below the first shore
/// step. All the other water goes to altitude 0. Thus the first corner of land is flat, as on the lands of the story.
void EdgeTheSea(Grid<float>& heights, float seaFloor);

/// Gives 1 at each corner of the open sea: the water that touches the edge of the map. The water joins along the sides of
/// the corners, and a corner lower than landFrom is water. A pond or a lake inland is not the open sea.
[[nodiscard]] Grid<uint8_t> OpenSea(const Grid<float>& heights, float landFrom);

/// A mask with 1 for each corner of the water and each corner in the first k_StepRings rings round it. The water is each
/// corner lower than landFrom.
[[nodiscard]] Grid<uint8_t> StepRings(const Grid<float>& heights, float landFrom);

/// A mask with 1 for each corner of the water and each corner in the first k_StepRings rings round it
[[nodiscard]] Grid<uint8_t> StepRings(const Grid<uint8_t>& water);

/// The reach of the coast that can rise, in corners (50 m)
constexpr int k_RiseReach = 5;

/// A mask with 1 for each corner of the coast that can rise. The coast is the land next to the water along the sides of
/// the corners. A corner of the coast can rise when a land corner out of the first k_StepRings rings round the water is
/// k_RiseReach corners or nearer. The other coast is only shore steps, so it stays low. water has 1 for each corner of
/// the water.
[[nodiscard]] Grid<uint8_t> RisingCoast(const Grid<uint8_t>& water);

/// The lowest altitude that is 6 m or higher (6.03 m)
constexpr float k_CoastHighFrom = 9.0f;

/// The beach weight from which a corner of the coast is in the beach class
constexpr float k_BeachClassFrom = 0.5f;

/// A mask with 1 for each corner within k_RiseReach corners of a corner of the beach coast. The beach coast is the
/// coast that can rise (rising) with a beach weight of k_BeachClassFrom or more. On the lands of the story, no land
/// within 50 m of the beach coast is 6 m or higher, by the definition of the beach class. Thus the shore keeps this
/// ground under k_CoastHighFrom.
[[nodiscard]] Grid<uint8_t> BeachGround(const Grid<uint8_t>& rising, const Grid<float>& beach);

/// Makes sure that each corner of the coast that can rise and that is not a beach has land of 6 m or higher within
/// 50 m. The spread of the strip edge (k_StripEdges) comes from the story coast outside the beach class. On the lands
/// of the story, each corner of that coast has land of 6 m or higher within 50 m, by the definition of the class.
/// Where the strip covers all the land within k_RiseReach corners of such a coast corner, the strip ends before one
/// land corner, and the bank rises there. That corner is the highest ground out of the step rings that has a beach
/// weight of 0 and that is not beach ground (BeachGround). Of two corners with the same height, the corner farther
/// from the water rises.
///
/// heights holds the ground before the shore caps it. sea and rings are the masks of the water and of the step rings.
/// rising is the mask of the coast that can rise, and reach is the exact distance of each corner to the water. beach is
/// the beach weight of each corner, and beachGround is the mask of BeachGround. edges holds the strip edge of each
/// corner. The edge of the corner that rises
/// changes to one corner less than its reach. The coast corners go in the order of their index.
void RaiseBankCoast(const Grid<float>& heights, const Grid<uint8_t>& sea, const Grid<uint8_t>& rings,
                    const Grid<uint8_t>& rising, const Grid<float>& reach, const Grid<float>& beach,
                    const Grid<uint8_t>& beachGround, Grid<float>& edges);

/// A mask with 1 for each corner of thin land. The wide land is each corner out of the first k_StepRings rings round
/// the water, and the step rings round these corners. The other land is only shore steps. A piece of this other land
/// that joins no two pieces of wide land is thin land. water has 1 for each corner of the water.
[[nodiscard]] Grid<uint8_t> ThinLand(const Grid<uint8_t>& water);

/// On the 8 lands of the story, the thin land is spurs and islets of shore steps. The coast of the other land has
/// k_StoryWideCoast corners. The coast of the thin land has k_StoryThinCoast corners, and k_StoryLowThinCoast of these
/// cannot rise (RisingCoast).
constexpr size_t k_StoryWideCoast = 9153;
constexpr size_t k_StoryThinCoast = 1278;
constexpr size_t k_StoryLowThinCoast = 204;
/// On the lands of the story, each piece of thin land has k_LargestThinPiece corners or fewer. Each spur with coast that
/// cannot rise is k_ThinFarthest corners or nearer to the land out of the step rings.
constexpr size_t k_LargestThinPiece = 46;
constexpr float k_ThinFarthest = 9.0f;

/// A mask with 1 for each corner of the thin land (ThinLand) that goes under the sea. A spur that touches the wide land
/// can stay when it has k_LargestThinPiece corners or fewer and each corner is k_ThinFarthest corners or nearer to the
/// land out of the step rings. The spurs with coast that cannot rise stay first. In each group, the seed gives the
/// order of the spurs. A spur stays only while the coast of the thin land and its coast that cannot rise keep the shares
/// of the story. The islets go under the sea. water has 1 for each corner of the water.
[[nodiscard]] Grid<uint8_t> SinkingThinLand(const Grid<uint8_t>& water, uint64_t seed);

/// The part of the seed (PartSeed) that gives the order of the spurs of thin land
constexpr uint64_t k_ThinSpurPart = 0x7468696E;

/// Makes each neck of the land as wide as the narrowest land of the lands of the story. A neck is a piece of the land
/// that is not wide land (see ThinLand) and that joins two or more pieces of wide land. The lands of the story have no
/// such piece. Where two parts of wide land join, a corner of the join is 4 corners or more from the nearest water,
/// thus out of the step rings. A line goes along each neck from one piece of wide land to each other piece that it
/// joins. The water in the step rings round each corner of the line becomes land at the height of that corner. The
/// water is each corner at the sea level or lower. Returns the count of the corners that became land.
size_t WidenNecks(Grid<float>& heights);

/// On the lands of the story, where two parts of the land both reach k_JoinPartReach corners from the water, the
/// narrowest place of the land between them is k_JoinWidth corners or more from the nearest water
constexpr int k_JoinPartReach = 5;
constexpr int k_JoinWidth = 4;

/// Makes each short join of two parts of the land as wide as the joins of the lands of the story. The land comes in
/// from the corners farthest from the water, by the exact distance to the water. Where two parts that both reach
/// k_JoinPartReach corners meet nearer than k_JoinWidth corners to the water, a line goes from the corner where they
/// meet to the nearest corner out of the step rings in each part. The water in the step rings round each corner of the
/// line becomes land at the height of that corner. These joins are not necks (see WidenNecks), because the wide land on
/// the two sides is one piece. A corner of dry (when it is not empty) is land. A corner of gone (when it is not empty)
/// is water, because a later step sinks it, and the line can lift it. Returns the count of the corners that became land.
size_t WidenJoins(Grid<float>& heights, std::span<const uint8_t> dry = {}, std::span<const uint8_t> gone = {});

/// Lowers the land in the first k_StepRings rings round the water to the shore steps, as on the lands of the story. The
/// water is each corner lower than landFrom. A stage after the shore shelf can move the coast, for example a channel
/// through a bar of the shore, and then leave high ground in these rings. Returns the count of corners that went down.
size_t KeepShoreSteps(Grid<float>& heights, float landFrom);

/// The corners that OpenOrDryClosedWater changes
struct ClosedWaterChange
{
	/// The corners of land that became a channel to the sea
	size_t opened {0};
	/// The corners of water that became dry land
	size_t dried {0};
};

/// Changes each body of water that does not touch the edge of the map and has a corner in the mask. The water of a
/// body joins along the sides of the corners, and a corner lower than landFrom is water. The lowest way from the body to
/// the open sea goes over a pass. When the pass is not higher than the last shore step, a bar of the shore closes the
/// water: the land along the way goes to the sea floor. Otherwise, each corner of the body goes to the first shore step
/// and becomes dry land. On the lands of the story, the low ground behind a sea cliff holds almost no closed water. A
/// channel that makes a join of the land narrower than the joins of the lands of the story (see WidenJoins) does not go
/// through a bar of the shore, so that water also becomes dry land. A channel that cuts a piece of smallestIsland
/// corners or more off the land is the same: the lands of the story have one to four islands, and their main island
/// holds 98.8% of the land or more.
ClosedWaterChange OpenOrDryClosedWater(Grid<float>& heights, std::span<const uint8_t> mask, float landFrom, float seaFloor,
                                       int smallestIsland);

/// Gives 1 at each corner of the bodies of water that OpenOrDryClosedWater makes dry land, with the same mask, landFrom
/// and smallestIsland
[[nodiscard]] Grid<uint8_t> ClosedWaterToDry(const Grid<float>& heights, std::span<const uint8_t> mask, float landFrom,
                                             int smallestIsland);

/// The largest difference of height to the next corner along an axis, at each corner
[[nodiscard]] Grid<float> Slopes(const Grid<float>& heights);
} // namespace openblack::landgen::terrain
