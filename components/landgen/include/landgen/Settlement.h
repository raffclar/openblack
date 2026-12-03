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
#include <vector>

#include "landgen/Grid.h"
#include "landgen/HeightCurve.h"

/// The player's first town and temple on the start area, and the neutral towns of the land: the kinds of building,
/// people and field that the lands of the story use
namespace openblack::landgen::settlement
{
/// The tribes whose towns have each building of the plan, with the game's numbers
enum class Tribe : uint8_t
{
	Celtic = 0,
	Aztec = 2,
	Japanese = 3,
	Indian = 4,
	Egyptian = 5,
	Greek = 6,
	Norse = 7,
	Tibetan = 8,
};
constexpr std::array<Tribe, 8> k_Tribes {Tribe::Celtic,   Tribe::Aztec, Tribe::Japanese, Tribe::Indian,
                                         Tribe::Egyptian, Tribe::Greek, Tribe::Norse,    Tribe::Tibetan};

enum class Building : uint8_t
{
	TownCentre,
	StoragePit,
	Creche,
	AbodeA,
	AbodeC,
	AbodeD,
	AbodeE,
	AbodeF,
	Workshop,
	Graveyard,
	Wonder,
	AbodeB,
};

/// All the kinds of house of the towns of the story, in the order of the weights of `TownMix::houseWeights`
constexpr std::array<Building, 6> k_AllHouses {Building::AbodeA, Building::AbodeB, Building::AbodeC,
                                               Building::AbodeD, Building::AbodeE, Building::AbodeF};

enum class Villager : uint8_t
{
	Forester,
	Housewife,
	Farmer,
	Fisherman,
	Shepherd,
	Leader,
	Trader,
};

/// A building of the town. The place is in metres, and the turn is in thousandths of a radian, as a land script gives it.
/// A planned building is a place where the town can build later: nothing of it stands at the start. A workshop can hold
/// wood at the start.
struct Placed
{
	Building building;
	float x;
	float z;
	int32_t rotation;
	bool planned {false};
	int32_t wood {0};
};

/// A person of the town, at the place in metres where the person starts. The home is the index in the buildings of the
/// town of the house where the person lives, or no value for a person with no home.
struct Person
{
	Villager kind;
	float x;
	float z;
	int32_t age;
	std::optional<size_t> home;
};

/// A field of the town: a square of 10 metres about the place in metres
struct Field
{
	float x;
	float z;
};

/// A town: its tribe, its centre in metres, and its buildings, people and fields
struct Town
{
	Tribe tribe {Tribe::Celtic};
	float x {0.0f};
	float z {0.0f};
	/// The town centre first, then the storage pit, the creche, the houses, the planned houses, and
	/// the workshop, the graveyard and the wonder if the town has them
	std::vector<Placed> buildings;
	std::vector<Person> villagers;
	std::vector<Field> fields;
	/// The fish farms of the town: squares of 10 metres on the shore, about the place in metres
	std::vector<Field> fishFarms;
	/// True for a ring village: the houses stand in a ring round the middle of the town and face it. The idol of the
	/// tribe stands at the middle.
	bool ring {false};
};

struct Plan
{
	/// The temple of the player, in metres, and its turn in thousandths of a radian
	float citadelX {0.0f};
	float citadelZ {0.0f};
	int32_t citadelRotation {0};
	/// The first town of the player
	Town town;
	/// The towns that belong to no player
	std::vector<Town> neutral;
};

/// A person of a house of the town of a player at the start: the kind of villager and the age in years
struct StartPerson
{
	Villager kind;
	int32_t age;
};

/// A house of the town of a player at the start, and the people of the house
struct StartHouse
{
	Building building;
	std::vector<StartPerson> people;
};

/// The houses, the people and the other buildings of the town of a player at the start
struct StartTown
{
	/// The houses that stand, in the order of the land script
	std::vector<StartHouse> houses;
	/// The planned houses: nothing of them stands at the start
	std::vector<Building> plannedHouses;
	/// The wood in the workshop, or no value when the town has no workshop
	std::optional<int32_t> workshopWood;
	/// A graveyard that stands (false), a planned graveyard (true), or no graveyard (no value)
	std::optional<bool> graveyard;
	/// The count of fields
	uint32_t fields {0};
};

/// The town of a player at the start on the skirmish land with the same count of players, from 1 to 4. The player is a
/// number from 0. Two players get the towns of Two Gods, three players the towns of Three Gods, and four players the
/// towns of Four Gods. A land with only the player gets the town of player one on Two Gods, the skirmish land with the
/// fewest players.
[[nodiscard]] StartTown SkirmishTown(size_t players, size_t player);

struct Settings
{
	/// The distances from the middle of the start area to the temple and to the town centre, in metres. They are on one
	/// line through the middle, on the two sides of it. The temple of a player on the lands of the story and the skirmish
	/// stands in the middle of its flat top, and its town stands off the top: the median distance from the temple to the
	/// town is 141.84 m (57.37 to 302.85 m).
	float citadelDistance {0.0f};
	float townDistance {141.84f};
	/// The town of a player on the lands of the story and the skirmish is from 46.9 m lower than its temple to 8.0 m
	/// higher
	float townLowest {46.9f};
	float townHighest {8.0f};
	/// The centre of the town of a player is this far from the water in metres or farther: the 5th percentile of the
	/// towns of the players with five buildings or more on the lands of the story and the skirmish (85 to 250 m). The
	/// measure is the straight distance to the nearest corner that is not land, thus the sea and the lakes. The neutral
	/// towns can be nearer to the sea (see SiteSettings::nearestSea).
	float townNearestSea {90.3f};
	/// The distance between two places for buildings, in metres. Each building moves by a random amount up to the second
	/// value from its place.
	float buildingSpacing {22.0f};
	float buildingShift {3.0f};
	/// The houses of the towns of the story stand no farther than 120 m from the centre, apart from a few far houses (see
	/// `TownMix::farHouseDistances`). A building of the town of a player whose slot is not free goes to a free place in
	/// this distance.
	float farthestHouse {120.0f};
	/// The count of houses of a neutral town is from the first value to the second value. The town of a player gets its
	/// houses from `StartTown`.
	uint32_t fewestHouses {5};
	uint32_t mostHouses {7};
	/// The count of adults in a house of a neutral town is from the first value to the second value
	uint32_t fewestPeople {2};
	uint32_t mostPeople {4};
	/// The ages of the adults of a neutral town
	int32_t youngest {18};
	int32_t oldest {45};
	/// The fields are in a block of rows and columns of 10 metre squares, past the houses on the far side from the temple.
	/// A neutral town fills the block. The town of a player fills the rows in turn with the count of fields of its
	/// `StartTown`. A field of the town of a player whose square is not free goes to a free place in `farthestHouse`.
	int fieldRows {2};
	int fieldColumns {3};
	float fieldGap {20.0f};
};

/// The shares of the towns of the story that have a kind of building, as a building that stands and as a planned
/// building. A town that has neither does not have the building.
struct Share
{
	float built;
	float planned;
};

/// The buildings of a neutral town, from the 60 towns of the story with five buildings or more
struct TownMix
{
	Share storagePit {.built = 53.0f / 60.0f, .planned = 2.0f / 60.0f};
	Share creche {.built = 43.0f / 60.0f, .planned = 9.0f / 60.0f};
	Share workshop {.built = 19.0f / 60.0f, .planned = 16.0f / 60.0f};
	Share graveyard {.built = 12.0f / 60.0f, .planned = 19.0f / 60.0f};
	/// A wonder stands only in a town with many houses: 3 of the 14 towns with 15 houses or more. The other towns have a
	/// planned wonder at most.
	Share wonder {.built = 0.0f, .planned = 14.0f / 60.0f};
	Share largeWonder {.built = 3.0f / 14.0f, .planned = 14.0f / 60.0f};
	uint32_t largeTown {15};
	/// The houses of the towns of the story of each tribe, in the order of k_Tribes, and for each tribe in the order of
	/// k_AllHouses. The Indian towns have no house of kind B.
	std::array<std::array<uint32_t, 6>, 8> houseWeights {{
	    {40, 22, 17, 13, 20, 27},
	    {16, 8, 16, 12, 4, 3},
	    {18, 24, 21, 27, 20, 21},
	    {49, 0, 7, 6, 9, 50},
	    {7, 3, 6, 8, 1, 5},
	    {13, 10, 12, 5, 4, 7},
	    {36, 23, 12, 9, 9, 13},
	    {12, 24, 17, 8, 9, 13},
	}};
	/// The towns of the story that have planned houses (38 of 60), and the towns with 2, 3 and so on to 18 planned houses
	float plannedHouseShare {38.0f / 60.0f};
	uint32_t fewestPlannedHouses {2};
	std::array<uint32_t, 17> plannedHouseWeights {1, 5, 7, 4, 3, 6, 3, 0, 0, 1, 3, 1, 2, 0, 1, 0, 1};
	/// The planned houses of the towns of the story in each band of 20 m of distance from the centre, from 0 m to 200 m
	std::array<uint32_t, 10> plannedHouseBands {5, 61, 55, 59, 47, 20, 10, 10, 1, 3};
	float plannedBandWidth {20.0f};
	/// The steepest ground in degrees for a planned house and for a house that stands (the 95th percentiles of the
	/// houses of the story)
	float steepestPlanned {20.4f};
	float steepestBuilt {16.3f};
	/// A town of the story with 4 to 9 houses that stand sometimes has one or two of them far out: 4 of 47 towns. These
	/// towns have 1 far house (3 towns) or 2 far houses (1 town).
	float farHouseShare {4.0f / 47.0f};
	std::array<uint32_t, 2> farHouseWeights {3, 1};
	/// The distances in metres from the centre of the houses of the story that stand more than 120 m from the centre
	std::array<float, 10> farHouseDistances {120.0f, 121.0f, 122.0f, 128.0f, 129.0f, 130.0f, 159.0f, 167.0f, 213.0f, 328.0f};
	/// The tries to find a free place for a house that stands far out
	uint32_t farHouseTries {8};
};

/// The rules for the fish farms of a neutral town, from the 84 fish farms of the towns of the story
struct FarmSettings
{
	/// The share of the towns with fish farms for the distance from the centre to the sea. The distances are the upper
	/// limits in metres of the first three bands: 8 of 13 towns nearer than 100 m, 8 of 20, 4 of 15, and 2 of 12 towns
	/// at 200 m or more.
	std::array<float, 3> seaBands {100.0f, 150.0f, 200.0f};
	std::array<float, 4> shares {8.0f / 13.0f, 8.0f / 20.0f, 4.0f / 15.0f, 2.0f / 12.0f};
	/// The towns with fish farms that have 2, 3, 4, 5 and 6 fish farms
	std::array<uint32_t, 5> countWeights {3, 7, 7, 1, 4};
	uint32_t fewest {2};
	/// The distance from the town centre to a fish farm in metres (the 5th and the 95th percentiles)
	float nearest {51.0f};
	float farthest {199.0f};
	/// The height of the ground under a fish farm in metres (the 5th and the 95th percentiles), and the steepest slope in
	/// degrees (the 95th percentile). These heights are the low steps of the shore, just above the water.
	float lowest {0.7f};
	float highest {2.7f};
	float steepest {3.8f};
};

/// The chance that a neutral town of a tribe is a ring village
struct RingShare
{
	Tribe tribe;
	float share;
};

/// The rules for the ring villages. No land of the story has a ring village, so they are a feature of the generator.
struct RingSettings
{
	/// The tribes that have an idol. The Aztec statue and the large Tibetan pillar stand in the towns of the story. The
	/// Egyptian needle is a model of the game that no town of the story uses. A town of such a tribe is a ring village
	/// with the same chance as each town of the story of its tribe: the ring is one more plan next to the 4 Aztec, the
	/// 2 Egyptian and the 5 Tibetan towns of the story.
	///
	/// An idol must fit in the ring. The largest idol in a ring is the large Tibetan pillar, which goes 14 m from its
	/// middle. The rules for the other models are:
	/// - The Egyptian needle goes 2.6 m from its middle, thus it fits. The Egyptian pyramid goes 34 m from its middle,
	///   thus it does not fit.
	/// - The Greek acropolis is 34 m long and 18 m wide. It goes 19 m or more from its middle, thus the houses of a ring
	///   of 22 m stand on it. The Greek towns are not ring villages.
	/// - The Celtic, Japanese, Indian and Norse tribes have no idol model.
	std::array<RingShare, 3> shares {{
	    {.tribe = Tribe::Aztec, .share = 1.0f / 5.0f},
	    {.tribe = Tribe::Egyptian, .share = 1.0f / 3.0f},
	    {.tribe = Tribe::Tibetan, .share = 1.0f / 6.0f},
	}};
};

/// The direction of the door of a kind of building of a tribe, from the middle of the building in its own frame, in
/// radians from the x axis to the z axis. A house turns by its turn in the same way. A building without a door, such
/// as the town centre, faces along the negative z axis.
[[nodiscard]] float DoorDirection(Tribe tribe, Building building);

/// Whether the neutral town with the number is a ring village. Only the seed, the number and the tribe decide it, so
/// that the other towns do not change.
[[nodiscard]] bool IsRingVillage(Tribe tribe, uint64_t seed, uint32_t number, const RingSettings& settings);

/// A place for a town, in corners
struct Site
{
	float x;
	float z;
};

/// A circle of ground in corners where no town goes, such as the start area
struct Area
{
	float x;
	float z;
	float radius;
};

/// The rules for the places of the towns, from the towns of the story with five buildings or more
struct SiteSettings
{
	/// The towns of each land of the story. The seed picks one of these counts, and the land has that many towns with
	/// the player's town.
	std::array<uint32_t, 8> townCounts {6, 6, 8, 8, 10, 13, 13, 15};
	/// The most neutral towns of a land of the story. A land of the story with more towns gives some of them to other
	/// players, so a land with only the player keeps this many neutral towns at most.
	uint32_t mostNeutral {10};
	/// The tribes of each land of the story. The seed picks one of these counts for the land.
	std::array<uint32_t, 8> tribeCounts {4, 4, 5, 5, 6, 6, 4, 4};
	/// The towns of the story of each tribe, in the order of k_Tribes. The tribes of a land come from these weights.
	std::array<uint32_t, 8> tribeWeights {22, 4, 13, 13, 2, 4, 18, 5};
	/// The heights in metres of the centres of the towns of the story at each tenth: the lowest, the 10th percentile and
	/// so on to the highest. Each town takes a height from one tenth that the seed picks, so that the heights of the towns
	/// spread as the towns of the story do.
	std::array<float, 11> heightTenths {6.0f, 11.4f, 21.1f, 28.6f, 32.3f, 34.8f, 40.5f, 50.4f, 75.7f, 89.9f, 146.7f};
	/// The centre of a town is between these distances from the sea in metres (the 5th and the 95th percentiles of the
	/// towns of the story)
	float nearestSea {71.9f};
	float farthestSea {272.1f};
	/// The centre keeps this far from a river, in corners, so that the buildings keep off its banks. It is more than the
	/// flat radius, as for the start area, so that no stream goes through the flat ground of a town.
	float riverDistance {7.0f};
	/// The most rise or fall of the ground in metres from the centre to the corners of the flat ground, before the
	/// generator makes it flat (the median of the towns of the story at 60 m)
	float roughest {32.5f};
	/// The distance from a town to the nearest other town, in metres: the 5th and the 95th percentiles of the towns of the
	/// story. Each new town is at most the second distance from a town that the land has, so that the towns make a chain
	/// from the player's town.
	float nearestTown {221.8f};
	float farthestTown {592.4f};
	/// The farthest town of the story from its nearest town, in metres. A town can go this far from the chain to stand at
	/// the height that the seed picks.
	float farthestNearest {841.0f};
	/// On a land for more than one player, the centre of a neutral town keeps these distances in metres from each player
	/// town and from each temple: the 5th percentiles of the neutral towns of the skirmish lands. Thus the flat ground of
	/// a neutral town does not touch the flat ground of a player town or of a start.
	float nearestPlayerTown {136.6f};
	float nearestTemple {185.8f};
	/// The flat ground of a town, and the ground beyond it that slopes back to the land, in corners
	float flatRadius {6.0f};
	float blendRadius {10.0f};
	/// The step between two places that the search tries, in corners
	int step {4};
	/// When true, the generator keeps only the towns whose flat ground is on the walk part of the town of player one,
	/// after the towns become flat. This is the rule of the story lands: the towns of a story land stand on one walk part,
	/// so that the people of each town can walk to the other towns. The ramps join the walk parts of a generated land, as
	/// on the lands of the story, so the rule keeps the count of towns.
	bool oneWalkPart {true};
};

/// The tribes of a land: the tribe of the player's town first, then the other tribes that the seed picks with the
/// weights of the settings
[[nodiscard]] std::vector<Tribe> TribesOf(Tribe first, uint64_t seed, const SiteSettings& settings);

/// The count of neutral towns that the seed asks for a land: the count of towns of a land of the story that the seed
/// picks, less the town of the player, and at most `mostNeutral`. A land for more than one player asks for the same
/// count. FindSites gives fewer towns only when the land has no more places.
[[nodiscard]] uint32_t NeutralTownCount(uint64_t seed, const SiteSettings& settings);

/// The places for the neutral towns: dry, flat ground in the limits of the settings, with each town in the reach of a
/// town before it. The first town is the player's town at `first`. The ground that a town makes flat stays out of each
/// area of `keepOut`. The count comes from the seed. The heights are altitudes, the curve gives their metres, and the
/// distances are in corners.
[[nodiscard]] std::vector<Site> FindSites(const Grid<float>& heights, const HeightCurve& curve, const Grid<float>& seaDistance,
                                          const Grid<float>& riverDistance, Site first, std::span<const Area> keepOut,
                                          uint64_t seed, const SiteSettings& settings);
/// The places for the neutral towns of a land for more than one player. The towns of the players at `firsts` start the
/// chain. The land gets the neutral towns of a land for one player. With two or more towns at `firsts`, a neutral town
/// keeps settings.nearestPlayerTown from each of them, and they count only for the reach of the chain. When `keepOff`
/// is given, the ground of a town (the circle where it blends into the land) covers no corner that it marks, such as a
/// lake or ground that a later stage lowers. When `parts` is given, each town is on the part of the land that holds the
/// most of the flat ground of the towns at `firsts`, so that a path can join the towns.
/// The search does not try a place of `skip`.
[[nodiscard]] std::vector<Site> FindSites(const Grid<float>& heights, const HeightCurve& curve, const Grid<float>& seaDistance,
                                          const Grid<float>& riverDistance, std::span<const Site> firsts,
                                          std::span<const Area> keepOut, uint64_t seed, const SiteSettings& settings,
                                          const Grid<uint8_t>* keepOff = nullptr, const Grid<uint32_t>* parts = nullptr,
                                          std::span<const Site> skip = {});

/// The part of `parts` that holds the most corners of the flat ground of a town at `site`, or 0 when no corner of the
/// flat ground is on a part. Of two parts with the same count, the part with the lower number wins.
[[nodiscard]] uint32_t PartOfFlatGround(const Grid<uint32_t>& parts, Site site, float flatRadius);
/// The part of `parts` that holds the most corners of the flat ground of all the towns at `sites` together, or 0 when
/// no such corner is on a part. Of two parts with the same count, the part with the lower number wins.
[[nodiscard]] uint32_t PartOfFlatGround(const Grid<uint32_t>& parts, std::span<const Site> sites, float flatRadius);

/// The tribe of each neutral town: each other tribe of the land once, then tribes of the land that the seed picks
[[nodiscard]] std::vector<Tribe> TribesOfTowns(std::span<const Tribe> landTribes, size_t towns, uint64_t seed);

/// The plan of the start: the temple at `citadelDistance` from the middle of the start area, and the town at
/// `townDistance` on the other side. The town has the houses, the people and the other buildings of `town`. The seed
/// picks the tribe, the direction of the line, the slot of each building and each turn. A building or a field does not
/// go where `keepClear` is not 0, such as water and the banks of rivers. The start area is in corners. Each grid of
/// `townGrounds` in turn gives the corners that can hold the town centre. The town goes in the first direction from the
/// seed that puts its centre on such a corner. When no grid has such a direction, the town goes in the first direction.
[[nodiscard]] Plan Make(float startX, float startZ, const Grid<uint8_t>& keepClear, uint64_t seed, const Settings& settings,
                        const StartTown& town, std::span<const Grid<uint8_t>> townGrounds = {});

/// The place in corners of the centre of the player's town that Make gives for the same start, seed, settings and
/// `townGrounds`
[[nodiscard]] Site TownOfStart(float startX, float startZ, uint64_t seed, const Settings& settings,
                               std::span<const Grid<uint8_t>> townGrounds = {});

/// The places in corners that the centre of the player's town can take round a start, one in each direction along the
/// axes of the map
[[nodiscard]] std::array<Site, 4> TownPlaces(float startX, float startZ, const Settings& settings);

/// True when Make, with the same seed, settings and `keepClear`, gives the town of a player at `town` all the buildings
/// and the fields of `wanted`. The town reaches away from the start at `start`. Both places are in corners.
[[nodiscard]] bool HasRoom(Site start, Site town, const StartTown& wanted, const Grid<uint8_t>& keepClear, uint64_t seed,
                           const Settings& settings);

/// The place in corners of the temple of the player that Make gives for the same start, seed and settings
[[nodiscard]] Site TempleOfStart(float startX, float startZ, uint64_t seed, const Settings& settings);

/// A neutral town at a place in corners, with the buildings, people and fields of a town of the start. The seed and the
/// number of the town pick the direction of the town, the houses, the people and each turn. The town can also have
/// planned houses round its buildings and a house that stands far out, as the towns of the story have. When `metres`
/// gives the height of each corner in metres, no planned house and no far house goes on ground that is too steep.
/// When `ring` is true, the town is a ring village: the creche and the houses stand in a ring round the place, and each
/// building turns its door to the middle. Two buildings next to each other in the ring are the distance between two
/// places for buildings apart, or farther apart in a small ring, which keeps that distance from the middle. The town centre
/// stands outside the ring on the far side from the fields and faces the middle, with the storage pit next to it. The fields,
/// the workshop, the graveyard, the wonder and the planned houses are outside the ring.
[[nodiscard]] Town MakeTown(Site site, Tribe tribe, const Grid<uint8_t>& keepClear, uint64_t seed, uint32_t number,
                            const Settings& settings, const TownMix& mix, const Grid<float>* metres = nullptr,
                            bool ring = false);

/// The share of the towns of the story with fish farms for the distance of a town from the sea. `seaDistance` gives the
/// distance to the sea in corners.
[[nodiscard]] float FishFarmShare(const Town& town, const Grid<float>& seaDistance, const FarmSettings& settings);

/// Which towns of a land have fish farms, from the share of each town. Each town has fish farms as often as its share
/// gives, but the land gets a count of towns with fish farms near the sum of the shares, as each land of the story does.
[[nodiscard]] std::vector<bool> FishFarmTowns(std::span<const float> shares, uint64_t seed);

/// The fish farms of a neutral town: a chain of 10 metre squares on the shore near the town. The seed and the number of
/// the town decide how many. When `has` is empty, they also decide if the town has fish farms: a town far from the sea
/// has fish farms less often. `metres` gives the height of each corner in metres, and `seaDistance` the distance to the
/// sea in corners. A fish farm does not go where `keepClear` is not 0, or on a square of `taken`.
[[nodiscard]] std::vector<Field> FishFarms(const Town& town, const Grid<float>& metres, const Grid<float>& seaDistance,
                                           const Grid<uint8_t>& keepClear, std::span<const Field> taken, uint64_t seed,
                                           uint32_t number, const FarmSettings& settings,
                                           std::optional<bool> has = std::nullopt);
} // namespace openblack::landgen::settlement
