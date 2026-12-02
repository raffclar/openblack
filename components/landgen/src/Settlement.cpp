/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Settlement.h"

#include <cmath>
#include <cstddef>
#include <cstdlib>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <map>
#include <numbers>
#include <numeric>
#include <optional>
#include <span>
#include <tuple>
#include <utility>

#include "landgen/Random.h"
#include "landgen/Stages.h"
#include "landgen/Turn.h"

using namespace openblack::landgen;
using namespace openblack::landgen::settlement;

namespace
{
constexpr float k_MetresPerCorner = 10.0f;
/// The side of a field, in metres. The lands of the story put the middle of each field 5 metres past a line of 10 metres.
constexpr float k_FieldSide = 10.0f;
/// The highest turn, in thousandths of a radian
constexpr uint32_t k_FullTurn = 6283;
/// The most distance between a person and the house of the person, along each axis, in metres
constexpr float k_PersonShift = 4.0f;

/// A direction along an axis of the map
struct Axis
{
	float x;
	float z;
};
constexpr std::array<Axis, 4> k_Axes {{{1.0f, 0.0f}, {0.0f, 1.0f}, {-1.0f, 0.0f}, {0.0f, -1.0f}}};

/// A place for a building, in steps across the line of the start and along it from the town centre
struct Slot
{
	int across;
	int along;
};
/// The places round the town centre: four beside it, and five in the row after it, away from the temple
constexpr std::array<Slot, 9> k_Slots {
    {{-2, 0}, {-1, 0}, {1, 0}, {2, 0}, {-2, 1}, {-1, 1}, {0, 1}, {1, 1}, {2, 1}},
};
/// The places of the town of a player with more buildings than `k_Slots` holds: the slots of `k_Slots`, and five more in
/// a third row away from the temple. The skirmish towns have up to 14 buildings and planned buildings in these places.
constexpr std::array<Slot, 14> k_StartSlots {
    {{-2, 0}, {-1, 0}, {1, 0}, {2, 0}, {-2, 1}, {-1, 1}, {0, 1}, {1, 1}, {2, 1}, {-2, 2}, {-1, 2}, {0, 2}, {1, 2}, {2, 2}},
};
/// The places for a workshop and for a graveyard, at the two ends of the rows of houses.
/// The towns of the story put the workshop 65 m from the centre and the graveyard 109 m (the medians).
constexpr std::array<Slot, 2> k_WorkshopSlots {{{-3, 1}, {3, 1}}};
constexpr std::array<Slot, 2> k_GraveyardSlots {{{-3, 0}, {3, 0}}};
/// The places for a wonder, behind the town centre on the side away from the fields. The towns of the story put a wonder
/// 66 m from the centre (the median).
constexpr std::array<Slot, 2> k_WonderSlots {{{-1, -3}, {1, -3}}};

/// Whether a slot is the centre or a slot of a building that is not a planned house
bool IsReserved(Slot slot)
{
	const auto same = [slot](Slot other) { return other.across == slot.across && other.along == slot.along; };
	return (slot.across == 0 && slot.along == 0) || std::ranges::any_of(k_Slots, same) ||
	       std::ranges::any_of(k_WorkshopSlots, same) || std::ranges::any_of(k_GraveyardSlots, same) ||
	       std::ranges::any_of(k_WonderSlots, same);
}

/// Whether a place in metres is free of what the land keeps clear
bool IsFree(const Grid<uint8_t>& keepClear, float x, float z)
{
	const int side = keepClear.side;
	if (side == 0)
	{
		return true;
	}
	// NOLINTBEGIN(bugprone-incorrect-roundings): A change gives a different land.
	const auto cx = std::clamp(static_cast<int>((x / k_MetresPerCorner) + 0.5f), 0, side - 1);
	const auto cz = std::clamp(static_cast<int>((z / k_MetresPerCorner) + 0.5f), 0, side - 1);
	// NOLINTEND(bugprone-incorrect-roundings)
	return keepClear.At(cx, cz) == 0;
}

/// A whole number from the first value to the second value
uint32_t Between(Random& random, uint32_t fewest, uint32_t most)
{
	return most > fewest ? fewest + random.NextBelow(most - fewest + 1) : fewest;
}

/// The middle of the 10 metre square that holds a value, as the fields of the lands of the story are
float OnFieldLine(float value)
{
	return (std::floor(value / k_FieldSide) * k_FieldSide) + (k_FieldSide * 0.5f);
}

float Distance(float ax, float az, float bx, float bz)
{
	return std::sqrt(((ax - bx) * (ax - bx)) + ((az - bz) * (az - bz)));
}

/// The place in metres of a slot of a town, moved by a random amount
std::pair<float, float> PlaceOf(const Town& town, Axis along, Axis across, Slot slot, Random& random, const Settings& settings)
{
	const float stepAcross = static_cast<float>(slot.across) * settings.buildingSpacing;
	const float stepAlong = static_cast<float>(slot.along) * settings.buildingSpacing;
	const float x = town.x + (across.x * stepAcross) + (along.x * stepAlong) +
	                random.NextRange(-settings.buildingShift, settings.buildingShift);
	const float z = town.z + (across.z * stepAcross) + (along.z * stepAlong) +
	                random.NextRange(-settings.buildingShift, settings.buildingShift);
	return {x, z};
}

/// A building that the town puts in a slot, and whether it is a planned building
struct Wanted
{
	Building building;
	bool planned;
};

/// The count of the buildings before the houses: the storage pit and the creche
constexpr size_t k_FixedBuildings = 2;
/// The fewest places in the ring of a ring village
constexpr size_t k_SmallestRing = 3;
/// The doors of the houses of each tribe, in the order of k_Tribes, and for each tribe in the order of k_AllHouses, from
/// the door points of the models of the houses. A house of kind F of some tribes uses the model of kind A.
constexpr std::array<std::array<float, 6>, 8> k_HouseDoors {{
    {-1.5708f, -1.5708f, -1.5708f, -1.5708f, -1.5620f, -1.5684f},
    {-0.9811f, -1.7602f, -1.1836f, -1.6975f, -1.6577f, -0.9811f},
    {-1.5713f, -1.5790f, -1.6268f, -1.5777f, -1.4760f, -1.5713f},
    {-1.5935f, -1.5646f, -1.8588f, -1.5840f, -1.0435f, -1.5935f},
    {-2.0970f, -2.2539f, -2.2551f, 0.2620f, -2.3902f, -2.1124f},
    {-1.1747f, -1.0960f, -1.1792f, 0.0000f, 0.8288f, -1.5708f},
    {1.5348f, 1.5441f, 1.5682f, 0.8541f, -1.5752f, 1.5441f},
    {-1.5708f, -1.6613f, -1.5747f, -1.5907f, -1.5768f, 2.5840f},
}};
/// The front of a building without a door
constexpr float k_Front = -std::numbers::pi_v<float> * 0.5f;
/// The count of the bands of distance from the centre of a town for its planned houses
constexpr size_t k_PlannedBands = std::tuple_size_v<decltype(TownMix::plannedHouseBands)>;

/// Adds the town centre with a random turn
void AddCentre(Town& town, Random& random)
{
	town.buildings.push_back({.building = Building::TownCentre,
	                          .x = town.x,
	                          .z = town.z,
	                          .rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn))});
}

/// Puts each building in a slot round the centre. The seed puts the slots in a random order. Returns the index in
/// `buildings` of each building that the town gets, in the order of the town.
std::vector<size_t> AddInSlots(Town& town, std::span<const Wanted> buildings, std::span<const Slot> places, Axis along,
                               Axis across, const Grid<uint8_t>& keepClear, Random& random, const Settings& settings)
{
	std::vector<Slot> slots(places.begin(), places.end());
	for (auto i = static_cast<uint32_t>(slots.size()) - 1; i > 0; --i)
	{
		std::swap(slots.at(i), slots.at(random.NextBelow(i + 1)));
	}
	const auto count = std::min(buildings.size(), slots.size());
	std::vector<size_t> added;
	added.reserve(count);
	for (size_t i = 0; i < count; ++i)
	{
		const auto [x, z] = PlaceOf(town, along, across, slots.at(i), random, settings);
		const auto rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
		if (!IsFree(keepClear, x, z))
		{
			continue;
		}
		town.buildings.push_back(
		    {.building = buildings[i].building, .x = x, .z = z, .rotation = rotation, .planned = buildings[i].planned});
		added.push_back(i);
	}
	return added;
}

/// Adds the adults of each house that stands: a housewife first, then a forester, then each kind in turn. Each adult
/// lives in its house.
void AddPeople(Town& town, Random& random, const Settings& settings)
{
	for (size_t home = 0; home < town.buildings.size(); ++home)
	{
		const auto& placed = town.buildings[home];
		if (placed.planned || std::ranges::find(k_AllHouses, placed.building) == k_AllHouses.end())
		{
			continue;
		}
		const auto people = Between(random, settings.fewestPeople, settings.mostPeople);
		for (uint32_t i = 0; i < people; ++i)
		{
			const auto age = static_cast<int32_t>(
			    Between(random, static_cast<uint32_t>(settings.youngest), static_cast<uint32_t>(settings.oldest)));
			town.villagers.push_back({.kind = i % 2 == 0 ? Villager::Housewife : Villager::Forester,
			                          .x = placed.x + random.NextRange(-k_PersonShift, k_PersonShift),
			                          .z = placed.z + random.NextRange(-k_PersonShift, k_PersonShift),
			                          .age = age,
			                          .home = home});
		}
	}
}

/// Adds `count` fields past the last row of buildings, with the middle column on the line of the town. The fields fill
/// the rows in turn, each row with the columns of the settings. The last row of buildings is `reach` metres from the
/// middle of the town. A field whose square is not free is not added. Returns the count of fields that the town gets.
size_t AddFields(Town& town, Axis along, Axis across, float reach, size_t count, const Grid<uint8_t>& keepClear,
                 const Settings& settings)
{
	size_t added = 0;
	const float fieldDistance = reach + settings.fieldGap + (k_FieldSide * 0.5f);
	const float firstX = OnFieldLine(town.x + (along.x * fieldDistance));
	const float firstZ = OnFieldLine(town.z + (along.z * fieldDistance));
	const int half = (settings.fieldColumns - 1) / 2;
	const auto columns = static_cast<size_t>(std::max(settings.fieldColumns, 1));
	for (size_t i = 0; i < count; ++i)
	{
		const auto row = static_cast<int>(i / columns);
		const auto column = static_cast<int>(i % columns);
		const float stepAlong = static_cast<float>(row) * k_FieldSide;
		const float stepAcross = static_cast<float>(column - half) * k_FieldSide;
		const float x = firstX + (along.x * stepAlong) + (across.x * stepAcross);
		const float z = firstZ + (along.z * stepAlong) + (across.z * stepAcross);
		if (IsFree(keepClear, x, z))
		{
			town.fields.push_back({.x = x, .z = z});
			++added;
		}
	}
	return added;
}

/// The count of fields of the full block of the settings
size_t BlockOfFields(const Settings& settings)
{
	return static_cast<size_t>(std::max(settings.fieldRows, 0) * std::max(settings.fieldColumns, 0));
}

/// Adds a building at one of its two slots. `planned` is empty when the town does not have the building, but the slot,
/// the place and the turn always take their random numbers. A building that stands holds `wood` at the start. Returns
/// false when the town has the building but its slot is not free.
bool AddExtra(Town& town, Building building, std::optional<bool> planned, const std::array<Slot, 2>& slots, Axis along,
              Axis across, const Grid<uint8_t>& keepClear, Random& random, const Settings& settings, int32_t wood = 0)
{
	const auto& slot = slots.at(random.NextBelow(static_cast<uint32_t>(slots.size())));
	const auto [x, z] = PlaceOf(town, along, across, slot, random, settings);
	const auto rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
	if (!planned.has_value())
	{
		return true;
	}
	if (!IsFree(keepClear, x, z))
	{
		return false;
	}
	town.buildings.push_back(
	    {.building = building, .x = x, .z = z, .rotation = rotation, .planned = *planned, .wood = *planned ? 0 : wood});
	return true;
}

/// The places of the town of a player for the buildings and the fields whose places are not free, nearest to the centre
/// first. A spare place is on the grid of the slots, no farther from the centre than the houses of a town of the story.
/// It is not nearer to the temple than the slots of a wonder, and not on the fields past the last row of buildings. It
/// is not the centre, a slot of the town, or a slot of a workshop, a graveyard or a wonder.
class SpareSlots
{
public:
	SpareSlots(std::span<const Slot> places, int lastRow, const Settings& settings)
	{
		const auto reach = static_cast<int>(std::floor(settings.farthestHouse / settings.buildingSpacing));
		const int nearestTemple = k_WonderSlots.front().along;
		const auto inPlaces = [places](Slot slot) {
			return std::ranges::any_of(places,
			                           [slot](Slot other) { return other.across == slot.across && other.along == slot.along; });
		};
		// The fields are in the columns next to the line of the town, past the last row
		const auto onFields = [lastRow](Slot slot) { return slot.along > lastRow && std::abs(slot.across) <= 1; };
		for (int along = std::max(-reach, nearestTemple); along <= reach; ++along)
		{
			for (int across = -reach; across <= reach; ++across)
			{
				const Slot slot {.across = across, .along = along};
				if ((across * across) + (along * along) <= reach * reach && !IsReserved(slot) && !inPlaces(slot) &&
				    !onFields(slot))
				{
					_slots.push_back(slot);
				}
			}
		}
		std::ranges::stable_sort(_slots, {}, [](Slot slot) { return (slot.across * slot.across) + (slot.along * slot.along); });
	}

	/// Puts a field on the square of the nearest spare place that is free. The square is the 10 metre square of the
	/// fields that holds the middle of the place. A place that is not free stays unused. Returns false when no spare
	/// place is free.
	bool AddField(Town& town, Axis along, Axis across, const Grid<uint8_t>& keepClear, const Settings& settings)
	{
		while (_next < _slots.size())
		{
			const auto slot = _slots[_next++];
			const float stepAcross = static_cast<float>(slot.across) * settings.buildingSpacing;
			const float stepAlong = static_cast<float>(slot.along) * settings.buildingSpacing;
			const float x = OnFieldLine(town.x + (across.x * stepAcross) + (along.x * stepAlong));
			const float z = OnFieldLine(town.z + (across.z * stepAcross) + (along.z * stepAlong));
			if (IsFree(keepClear, x, z))
			{
				town.fields.push_back({.x = x, .z = z});
				return true;
			}
		}
		return false;
	}

	/// Puts the building at the nearest spare place that is free. A place that is not free stays unused. Returns false
	/// when no spare place is free.
	bool Add(Town& town, Placed building, Axis along, Axis across, const Grid<uint8_t>& keepClear, Random& random,
	         const Settings& settings)
	{
		while (_next < _slots.size())
		{
			const auto [x, z] = PlaceOf(town, along, across, _slots[_next++], random, settings);
			if (IsFree(keepClear, x, z))
			{
				building.x = x;
				building.z = z;
				town.buildings.push_back(building);
				return true;
			}
		}
		return false;
	}

private:
	std::vector<Slot> _slots;
	size_t _next {0};
};

/// Adds the people of each house of the town of a player that stands. Each house gets the people of its house of the
/// start town, near the house, and these people live in the house. `added` gives the index in `buildings` of each building of
/// the town after the centre.
void AddStartPeople(Town& town, const StartTown& start, std::span<const size_t> added, Random& random)
{
	for (size_t i = 0; i < added.size(); ++i)
	{
		const auto wanted = added[i];
		if (wanted < k_FixedBuildings || wanted - k_FixedBuildings >= start.houses.size())
		{
			continue;
		}
		// The town centre is the first building of the town
		const auto home = 1 + i;
		const auto& placed = town.buildings.at(home);
		for (const auto& person : start.houses[wanted - k_FixedBuildings].people)
		{
			const float x = placed.x + random.NextRange(-k_PersonShift, k_PersonShift);
			const float z = placed.z + random.NextRange(-k_PersonShift, k_PersonShift);
			town.villagers.push_back({.kind = person.kind, .x = x, .z = z, .age = person.age, .home = home});
		}
	}
}

/// Adds the buildings, the people and the fields of the town of a player about its centre. The town reaches along the
/// direction: its fields are past the houses on that side.
void Lay(Town& town, Axis along, const StartTown& start, const Grid<uint8_t>& keepClear, Random& random,
         const Settings& settings)
{
	// Across the line, a quarter turn from it
	const Axis across {.x = -along.z, .z = along.x};
	AddCentre(town, random);

	// The storage pit and the creche, then the houses that stand, then the planned houses, each at a slot that the seed
	// picks. The vector gets its full size before the fill, because GCC 13 gives a false overflow warning when the vector
	// grows.
	const auto houses = start.houses.size();
	std::vector<Wanted> buildings(k_FixedBuildings + houses + start.plannedHouses.size());
	buildings[0] = {.building = Building::StoragePit, .planned = false};
	buildings[1] = {.building = Building::Creche, .planned = false};
	for (size_t i = 0; i < houses; ++i)
	{
		buildings[k_FixedBuildings + i] = {.building = start.houses[i].building, .planned = false};
	}
	for (size_t i = 0; i < start.plannedHouses.size(); ++i)
	{
		buildings[k_FixedBuildings + houses + i] = {.building = start.plannedHouses[i], .planned = true};
	}
	// A small town keeps to the two rows of `k_Slots`. A larger town also takes the third row, and its fields are past
	// that row.
	const bool large = buildings.size() > k_Slots.size();
	const auto places = large ? std::span<const Slot>(k_StartSlots) : std::span<const Slot>(k_Slots);
	auto added = AddInSlots(town, buildings, places, along, across, keepClear, random, settings);
	// The town has all the buildings of its skirmish town. A building whose slot is near the water or on a river takes a
	// spare place of the town.
	const int lastRow = large ? 2 : 1;
	SpareSlots spare(places, lastRow, settings);
	for (size_t i = 0; i < std::min(buildings.size(), places.size()); ++i)
	{
		if (std::ranges::find(added, i) != added.end())
		{
			continue;
		}
		const auto rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
		if (spare.Add(town,
		              {.building = buildings[i].building,
		               .x = 0.0f,
		               .z = 0.0f,
		               .rotation = rotation,
		               .planned = buildings[i].planned},
		              along, across, keepClear, random, settings))
		{
			added.push_back(i);
		}
	}
	AddStartPeople(town, start, added, random);
	// The town has all the fields of its skirmish town. A field whose square is near the water or on a river takes a
	// spare place of the town, as the towns of the story put some fields apart from the block.
	const auto fields = AddFields(town, along, across, static_cast<float>(lastRow) * settings.buildingSpacing, start.fields,
	                              keepClear, settings);
	for (size_t i = fields; i < start.fields; ++i)
	{
		if (!spare.AddField(town, along, across, keepClear, settings))
		{
			break;
		}
	}

	// The workshop and the graveyard come last
	const std::optional<bool> workshop = start.workshopWood.has_value() ? std::optional(false) : std::nullopt;
	const int32_t wood = start.workshopWood.value_or(0);
	if (!AddExtra(town, Building::Workshop, workshop, k_WorkshopSlots, along, across, keepClear, random, settings, wood))
	{
		const auto rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
		spare.Add(town, {.building = Building::Workshop, .x = 0.0f, .z = 0.0f, .rotation = rotation, .wood = wood}, along,
		          across, keepClear, random, settings);
	}
	if (!AddExtra(town, Building::Graveyard, start.graveyard, k_GraveyardSlots, along, across, keepClear, random, settings))
	{
		const auto rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
		spare.Add(town,
		          {.building = Building::Graveyard,
		           .x = 0.0f,
		           .z = 0.0f,
		           .rotation = rotation,
		           .planned = start.graveyard.value_or(false)},
		          along, across, keepClear, random, settings);
	}
}

/// A number from 0 to below the count of the weights, picked with the weight of each number
size_t Weighted(Random& random, std::span<const uint32_t> weights)
{
	uint32_t total = 0;
	for (const auto weight : weights)
	{
		total += weight;
	}
	if (total == 0)
	{
		return 0;
	}
	auto pick = random.NextBelow(total);
	for (size_t i = 0; i < weights.size(); ++i)
	{
		if (pick < weights[i])
		{
			return i;
		}
		pick -= weights[i];
	}
	return weights.size() - 1;
}

/// Whether the town has a building that stands (false), a planned building (true), or no building (empty)
std::optional<bool> Draw(Random& random, Share share)
{
	const float pick = random.NextUnit();
	if (pick < share.built)
	{
		return false;
	}
	if (pick < share.built + share.planned)
	{
		return true;
	}
	return std::nullopt;
}

/// A building that a neutral town can have, with its share of the towns of the story and its two slots
struct MixExtra
{
	Building building;
	Share share;
	std::array<Slot, 2> slots;
};

/// Whether a building is a house
bool IsHouse(Building building)
{
	return std::ranges::find(k_AllHouses, building) != k_AllHouses.end();
}

/// The gradient of the ground at the corner nearest a place in metres, as the rise in metres for each metre. The
/// gradient comes from the corners on the two sides of that corner, as the houses of the story measure it. A place at
/// the edge of the map has no gradient.
std::optional<float> RiseAt(const Grid<float>& metres, float x, float z)
{
	const int side = metres.side;
	const auto cx = static_cast<int>(std::floor((x / k_MetresPerCorner) + 0.5f));
	const auto cz = static_cast<int>(std::floor((z / k_MetresPerCorner) + 0.5f));
	if (cx < 1 || cz < 1 || cx > side - 2 || cz > side - 2)
	{
		return std::nullopt;
	}
	const float alongX = (metres.At(cx + 1, cz) - metres.At(cx - 1, cz)) / (2.0f * k_MetresPerCorner);
	const float alongZ = (metres.At(cx, cz + 1) - metres.At(cx, cz - 1)) / (2.0f * k_MetresPerCorner);
	return std::sqrt((alongX * alongX) + (alongZ * alongZ));
}

/// The ground of a town for the houses out of the slots: what the land keeps clear, and the heights in metres if the
/// land gives them
struct HouseGround
{
	const Grid<uint8_t>& keepClear;
	const Grid<float>* metres;
};

/// Whether a house can go at a place in metres. The place is on the map, free of what the land keeps clear, not steeper
/// than the gradient `steepest`, and not near a building or a field of the town.
bool CanStand(const Town& town, const HouseGround& ground, float x, float z, float steepest, const Settings& settings)
{
	const int side = ground.keepClear.side;
	const float last = static_cast<float>(side - 1) * k_MetresPerCorner;
	if (side > 0 && (x < 0.0f || z < 0.0f || x > last || z > last))
	{
		return false;
	}
	if (!IsFree(ground.keepClear, x, z))
	{
		return false;
	}
	if (ground.metres != nullptr)
	{
		const auto rise = RiseAt(*ground.metres, x, z);
		if (!rise.has_value() || *rise > steepest)
		{
			return false;
		}
	}
	// Two buildings in slots next to each other are at least this far apart
	const float nearestBuilding = settings.buildingSpacing - (2.0f * settings.buildingShift);
	const float nearestField = (settings.buildingSpacing + k_FieldSide) * 0.5f;
	const auto nearBuilding = [&](const Placed& placed) { return Distance(x, z, placed.x, placed.z) < nearestBuilding; };
	const auto nearField = [&](const Field& field) { return Distance(x, z, field.x, field.z) < nearestField; };
	return std::ranges::none_of(town.buildings, nearBuilding) && std::ranges::none_of(town.fields, nearField);
}

/// The gradient of a slope in degrees. The sine and the cosine of the generator give it, so that each platform gets the
/// same value.
float GradientOf(float degrees)
{
	const auto [cosine, sine] = CosineAndSine(degrees * std::numbers::pi_v<float> / 180.0f);
	return sine / cosine;
}

/// Moves one or two houses that stand to places far out from the centre, as some towns of the story have. The last
/// houses move first. A house without a free place in its tries stays in its slot.
void MoveFarHouses(Town& town, const HouseGround& ground, Random& random, const Settings& settings, const TownMix& mix)
{
	const bool has = random.NextUnit() < mix.farHouseShare;
	const auto count = 1 + Weighted(random, mix.farHouseWeights);
	if (!has)
	{
		return;
	}
	const float steepest = GradientOf(mix.steepestBuilt);
	size_t moved = 0;
	for (auto placed = town.buildings.rbegin(); placed != town.buildings.rend() && moved < count; ++placed)
	{
		if (placed->planned || !IsHouse(placed->building))
		{
			continue;
		}
		++moved;
		for (uint32_t i = 0; i < mix.farHouseTries; ++i)
		{
			// A random direction: a point in the circle of radius 1, not too near its middle
			float dx = 0.0f;
			float dz = 0.0f;
			float length = 0.0f;
			while (length < 0.01f || length > 1.0f)
			{
				dx = random.NextRange(-1.0f, 1.0f);
				dz = random.NextRange(-1.0f, 1.0f);
				length = (dx * dx) + (dz * dz);
			}
			length = std::sqrt(length);
			const float distance =
			    mix.farHouseDistances.at(random.NextBelow(static_cast<uint32_t>(mix.farHouseDistances.size())));
			const float x = town.x + (dx / length * distance);
			const float z = town.z + (dz / length * distance);
			if (CanStand(town, ground, x, z, steepest, settings))
			{
				placed->x = x;
				placed->z = z;
				break;
			}
		}
	}
}

/// A slot for a planned house: its place in metres and its band of distance from the centre
struct PlannedSpot
{
	float x;
	float z;
	size_t band;
};

/// Adds the planned houses of the town in free slots round its buildings. Each band of distance from the centre gets
/// its share of the planned houses of the towns of the story. No slot nearer than `nearest` metres to the centre gets a
/// planned house. Returns the count of planned houses that the town draws.
uint32_t AddPlannedHouses(Town& town, Axis along, Axis across, const HouseGround& ground, std::span<const uint32_t> kinds,
                          float nearest, Random& random, const Settings& settings, const TownMix& mix)
{
	const bool has = random.NextUnit() < mix.plannedHouseShare;
	const auto count = mix.fewestPlannedHouses + static_cast<uint32_t>(Weighted(random, mix.plannedHouseWeights));
	if (!has)
	{
		return 0;
	}
	const auto& bands = mix.plannedHouseBands;
	const float farthest = mix.plannedBandWidth * static_cast<float>(bands.size());
	const auto reach = static_cast<int>(std::ceil(farthest / settings.buildingSpacing));
	const float steepest = GradientOf(mix.steepestPlanned);
	std::vector<PlannedSpot> spots;
	std::array<uint32_t, k_PlannedBands> available {};
	for (int stepAcross = -reach; stepAcross <= reach; ++stepAcross)
	{
		for (int stepAlong = -reach; stepAlong <= reach; ++stepAlong)
		{
			const Slot slot {.across = stepAcross, .along = stepAlong};
			if (IsReserved(slot))
			{
				continue;
			}
			const float steps = std::sqrt(static_cast<float>((stepAcross * stepAcross) + (stepAlong * stepAlong)));
			const auto band = static_cast<size_t>(std::floor(steps * settings.buildingSpacing / mix.plannedBandWidth));
			if (band >= bands.size() || steps * settings.buildingSpacing < nearest)
			{
				continue;
			}
			const auto [x, z] = PlaceOf(town, along, across, slot, random, settings);
			if (!CanStand(town, ground, x, z, steepest, settings))
			{
				continue;
			}
			spots.push_back({.x = x, .z = z, .band = band});
			++available.at(band);
		}
	}
	// The weight of a slot is the share of its band divided by the free slots of the band, so that the planned houses
	// spread over the distances as on the towns of the story
	std::vector<float> weights;
	weights.reserve(spots.size());
	for (const auto& spot : spots)
	{
		weights.push_back(static_cast<float>(bands.at(spot.band)) / static_cast<float>(available.at(spot.band)));
	}
	for (uint32_t i = 0; i < count && !spots.empty(); ++i)
	{
		const float total = std::accumulate(weights.begin(), weights.end(), 0.0f);
		if (total <= 0.0f)
		{
			break;
		}
		float pick = random.NextUnit() * total;
		size_t chosen = spots.size() - 1;
		for (size_t j = 0; j < weights.size(); ++j)
		{
			if (pick < weights[j])
			{
				chosen = j;
				break;
			}
			pick -= weights[j];
		}
		const auto building = k_AllHouses.at(Weighted(random, kinds));
		const auto rotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
		town.buildings.push_back(
		    {.building = building, .x = spots[chosen].x, .z = spots[chosen].z, .rotation = rotation, .planned = true});
		spots.erase(spots.begin() + static_cast<std::ptrdiff_t>(chosen));
		weights.erase(weights.begin() + static_cast<std::ptrdiff_t>(chosen));
	}
	return count;
}

/// The turn in thousandths of a radian that turns the door of a building of the tribe in the direction in radians
int32_t TurnToward(Tribe tribe, Building building, float direction)
{
	constexpr float k_TwoPi = 2.0f * std::numbers::pi_v<float>;
	float turn = direction - DoorDirection(tribe, building);
	turn -= k_TwoPi * std::floor(turn / k_TwoPi);
	return static_cast<int32_t>(std::lround(turn * 1000.0f));
}

/// The radius in metres of the ring of a ring village with a count of buildings. Two buildings next to each other are
/// the distance between two places for buildings apart. A small ring keeps its buildings at least that distance from
/// the idol in the middle, thus its buildings are farther apart.
float RingRadius(size_t count, const Settings& settings)
{
	const float step = 2.0f * std::numbers::pi_v<float> / static_cast<float>(std::max(count, k_SmallestRing));
	return std::max(settings.buildingSpacing / (2.0f * CosineAndSine(step * 0.5f).second), settings.buildingSpacing);
}

/// Adds the town centre of a ring village outside the ring, on the far side from the fields, with its front to the
/// middle. The town centre is a large building, thus it keeps one more place for buildings from the ring. When that
/// place is not free, the town centre tries the places at a quarter turn on each side, then the side of the fields. The
/// storage pit, which is also large, stands next to the town centre with the same turn, if the town has one.
void AddRingCentre(Town& town, Axis along, Axis across, float radius, std::optional<Wanted> storagePit,
                   const Grid<uint8_t>& keepClear, const Settings& settings)
{
	const float distance = radius + settings.buildingSpacing;
	const std::array<Axis, 4> directions {{{.x = -along.x, .z = -along.z}, across, {.x = -across.x, .z = -across.z}, along}};
	const auto free = std::ranges::find_if(directions, [&](Axis direction) {
		return IsFree(keepClear, town.x + (direction.x * distance), town.z + (direction.z * distance));
	});
	const auto& direction = free != directions.end() ? *free : directions.front();
	// The middle is in the opposite direction to the place from the middle
	const float toMiddle = direction.x != 0.0f
	                           ? (direction.x > 0.0f ? std::numbers::pi_v<float> : 0.0f)
	                           : (direction.z > 0.0f ? -std::numbers::pi_v<float> * 0.5f : std::numbers::pi_v<float> * 0.5f);
	const float x = town.x + (direction.x * distance);
	const float z = town.z + (direction.z * distance);
	town.buildings.push_back(
	    {.building = Building::TownCentre, .x = x, .z = z, .rotation = TurnToward(town.tribe, Building::TownCentre, toMiddle)});
	if (!storagePit)
	{
		return;
	}
	// The storage pit takes the first free place at a quarter turn from the town centre, one place for buildings away
	const Axis side {.x = -direction.z, .z = direction.x};
	for (const float sign : {1.0f, -1.0f})
	{
		const float pitX = x + (sign * side.x * settings.buildingSpacing);
		const float pitZ = z + (sign * side.z * settings.buildingSpacing);
		if (IsFree(keepClear, pitX, pitZ))
		{
			town.buildings.push_back({.building = Building::StoragePit,
			                          .x = pitX,
			                          .z = pitZ,
			                          .rotation = TurnToward(town.tribe, Building::StoragePit, toMiddle),
			                          .planned = storagePit->planned});
			return;
		}
	}
}

/// Puts the buildings in a ring of the radius round the middle of the town, in their order from an angle that the seed
/// picks. Each building turns its door to the middle. A place in the ring that is not free stays empty, and the next
/// building takes the next free place.
void AddInRing(Town& town, std::span<const Wanted> buildings, float radius, const Grid<uint8_t>& keepClear, Random& random)
{
	constexpr float k_TwoPi = 2.0f * std::numbers::pi_v<float>;
	const auto count = std::max(buildings.size(), k_SmallestRing);
	const float step = k_TwoPi / static_cast<float>(count);
	const float first = random.NextUnit() * k_TwoPi;
	size_t next = 0;
	for (size_t i = 0; i < count && next < buildings.size(); ++i)
	{
		const float angle = first + (static_cast<float>(i) * step);
		const auto [cosine, sine] = CosineAndSine(angle);
		const float x = town.x + (radius * cosine);
		const float z = town.z + (radius * sine);
		if (!IsFree(keepClear, x, z))
		{
			continue;
		}
		const auto& wanted = buildings[next];
		// The middle is in the opposite direction to the place from the middle
		const auto rotation = TurnToward(town.tribe, wanted.building, angle + std::numbers::pi_v<float>);
		town.buildings.push_back(
		    {.building = wanted.building, .x = x, .z = z, .rotation = rotation, .planned = wanted.planned});
		++next;
	}
}

/// Adds the buildings, the people and the fields of a neutral town with the mix of buildings of the towns of the story.
/// A ring village puts the creche and the houses in a ring round the middle, and the town centre and the storage pit
/// outside the ring.
void LayNeutral(Town& town, Axis along, const HouseGround& ground, Random& random, const Settings& settings, const TownMix& mix,
                bool ring)
{
	const auto& keepClear = ground.keepClear;
	const Axis across {.x = -along.z, .z = along.x};
	if (!ring)
	{
		AddCentre(town, random);
	}

	// The town can have a storage pit and a creche. The vector gets its full size before the fill, because GCC 13
	// gives a false overflow warning when the vector grows.
	std::array<Wanted, k_FixedBuildings> fixed {};
	size_t fixedCount = 0;
	for (const auto& [building, share] :
	     std::array {std::pair {Building::StoragePit, mix.storagePit}, std::pair {Building::Creche, mix.creche}})
	{
		if (const auto planned = Draw(random, share); planned.has_value())
		{
			fixed.at(fixedCount) = {.building = building, .planned = *planned};
			++fixedCount;
		}
	}
	// The kinds of house of the tribe, with the weights of the towns of the story of the tribe
	const auto tribe = static_cast<size_t>(std::ranges::find(k_Tribes, town.tribe) - k_Tribes.begin());
	const auto& weights = mix.houseWeights.at(std::min(tribe, mix.houseWeights.size() - 1));
	const auto houses = Between(random, settings.fewestHouses, settings.mostHouses);
	std::vector<Wanted> buildings(fixedCount + houses);
	std::ranges::copy_n(fixed.begin(), static_cast<std::ptrdiff_t>(fixedCount), buildings.begin());
	for (uint32_t i = 0; i < houses; ++i)
	{
		buildings[fixedCount + i] = {.building = k_AllHouses.at(Weighted(random, weights)), .planned = false};
	}
	// The last row of buildings, and the nearest distance of a planned house to the middle
	float reach = settings.buildingSpacing;
	float nearest = 0.0f;
	if (ring)
	{
		// The storage pit stands outside the ring next to the town centre. The creche and the houses make the ring.
		const auto pit = std::ranges::find(buildings, Building::StoragePit, &Wanted::building);
		const auto storagePit = pit != buildings.end() ? std::optional(*pit) : std::nullopt;
		std::vector<Wanted> inRing(buildings.size() - (storagePit ? 1 : 0));
		std::ranges::copy_if(buildings, inRing.begin(),
		                     [](const Wanted& wanted) { return wanted.building != Building::StoragePit; });
		const float radius = RingRadius(inRing.size(), settings);
		AddRingCentre(town, along, across, radius, storagePit, keepClear, settings);
		AddInRing(town, inRing, radius, keepClear, random);
		// The town centre is the last row of buildings on the far side, and the fields are on the near side
		reach = radius;
		nearest = radius + settings.buildingSpacing;
	}
	else
	{
		AddInSlots(town, buildings, k_Slots, along, across, keepClear, random, settings);
		MoveFarHouses(town, ground, random, settings, mix);
	}
	AddPeople(town, random, settings);
	AddFields(town, along, across, reach, BlockOfFields(settings), keepClear, settings);
	// The planned houses come before the workshop, the graveyard and the wonder, because the planned houses count for
	// the rule of the wonder. Their slots are not the slots of these buildings.
	const auto planned = AddPlannedHouses(town, along, across, ground, weights, nearest, random, settings, mix);

	const std::array extras {
	    MixExtra {.building = Building::Workshop, .share = mix.workshop, .slots = k_WorkshopSlots},
	    MixExtra {.building = Building::Graveyard, .share = mix.graveyard, .slots = k_GraveyardSlots},
	    MixExtra {.building = Building::Wonder,
	              .share = houses + planned >= mix.largeTown ? mix.largeWonder : mix.wonder,
	              .slots = k_WonderSlots},
	};
	for (const auto& extra : extras)
	{
		const auto plannedExtra = Draw(random, extra.share);
		AddExtra(town, extra.building, plannedExtra, extra.slots, along, across, keepClear, random, settings);
	}
}

/// The tribe and the direction of the town of the start, which are the first numbers of the seed of the start
struct StartDraw
{
	Tribe tribe;
	Axis along;
};

/// The seed draws the first direction of the town. Each grid of `townGrounds` in turn gives the corners that can hold the
/// town centre: the first direction from the seed, round the axes, that puts the centre on a corner that is not 0 in a
/// grid is the direction of the town. When no grid has such a direction, the first direction stays. The choice uses no
/// more numbers of the seed.
StartDraw DrawStart(Random& random, float startX, float startZ, const Settings& settings,
                    std::span<const Grid<uint8_t>> townGrounds)
{
	const auto tribe = k_Tribes.at(random.NextBelow(static_cast<uint32_t>(k_Tribes.size())));
	const auto first = random.NextBelow(static_cast<uint32_t>(k_Axes.size()));
	const float distance = settings.townDistance / k_MetresPerCorner;
	for (const auto& ground : townGrounds)
	{
		for (size_t turn = 0; turn < k_Axes.size(); ++turn)
		{
			const auto& along = k_Axes.at((first + turn) % k_Axes.size());
			const auto x = static_cast<int>(std::lround(startX + (along.x * distance)));
			const auto z = static_cast<int>(std::lround(startZ + (along.z * distance)));
			if (ground.Contains(x, z) && ground.At(x, z) != 0)
			{
				return {.tribe = tribe, .along = along};
			}
		}
	}
	// When no town ground holds the town, the town still stays on the map
	if (!townGrounds.empty())
	{
		for (size_t turn = 0; turn < k_Axes.size(); ++turn)
		{
			const auto& along = k_Axes.at((first + turn) % k_Axes.size());
			const auto x = static_cast<int>(std::lround(startX + (along.x * distance)));
			const auto z = static_cast<int>(std::lround(startZ + (along.z * distance)));
			if (townGrounds.front().Contains(x, z))
			{
				return {.tribe = tribe, .along = along};
			}
		}
	}
	return {.tribe = tribe, .along = k_Axes.at(first)};
}

} // namespace

Site settlement::TownOfStart(float startX, float startZ, uint64_t seed, const Settings& settings,
                             std::span<const Grid<uint8_t>> townGrounds)
{
	Random random(StageSeed(seed, Stage::StartTown));
	const auto start = DrawStart(random, startX, startZ, settings, townGrounds);
	const float distance = settings.townDistance / k_MetresPerCorner;
	return {.x = startX + (start.along.x * distance), .z = startZ + (start.along.z * distance)};
}

std::array<Site, 4> settlement::TownPlaces(float startX, float startZ, const Settings& settings)
{
	const float distance = settings.townDistance / k_MetresPerCorner;
	std::array<Site, 4> places {};
	std::ranges::transform(k_Axes, places.begin(), [&](const Axis& along) {
		return Site {.x = startX + (along.x * distance), .z = startZ + (along.z * distance)};
	});
	return places;
}

bool settlement::HasRoom(Site start, Site town, const StartTown& wanted, const Grid<uint8_t>& keepClear, uint64_t seed,
                         const Settings& settings)
{
	const float dx = town.x - start.x;
	const float dz = town.z - start.z;
	const float length = std::sqrt((dx * dx) + (dz * dz));
	if (length <= 0.0f)
	{
		return true;
	}
	// The direction of the town takes no random numbers, so the lay gets the same numbers as in Make: the tribe, the first
	// direction and the turn of the temple come first
	Random random(StageSeed(seed, Stage::StartTown));
	static_cast<void>(DrawStart(random, start.x, start.z, settings, {}));
	static_cast<void>(random.NextBelow(k_FullTurn));
	Town plan;
	plan.x = town.x * k_MetresPerCorner;
	plan.z = town.z * k_MetresPerCorner;
	Lay(plan, {.x = dx / length, .z = dz / length}, wanted, keepClear, random, settings);
	const size_t extras = (wanted.workshopWood.has_value() ? 1U : 0U) + (wanted.graveyard.has_value() ? 1U : 0U);
	// The town centre, the storage pit and the creche come before the houses
	const size_t buildings = 1 + k_FixedBuildings + wanted.houses.size() + wanted.plannedHouses.size() + extras;
	return plan.buildings.size() == buildings && plan.fields.size() == wanted.fields;
}

Site settlement::TempleOfStart(float startX, float startZ, uint64_t seed, const Settings& settings)
{
	Random random(StageSeed(seed, Stage::StartTown));
	const auto start = DrawStart(random, startX, startZ, settings, {});
	const float distance = settings.citadelDistance / k_MetresPerCorner;
	return {.x = startX - (start.along.x * distance), .z = startZ - (start.along.z * distance)};
}

Plan settlement::Make(float startX, float startZ, const Grid<uint8_t>& keepClear, uint64_t seed, const Settings& settings,
                      const StartTown& town, std::span<const Grid<uint8_t>> townGrounds)
{
	Random random(StageSeed(seed, Stage::StartTown));
	Plan plan;
	const auto start = DrawStart(random, startX, startZ, settings, townGrounds);
	plan.town.tribe = start.tribe;
	const auto along = start.along;
	const float middleX = startX * k_MetresPerCorner;
	const float middleZ = startZ * k_MetresPerCorner;

	plan.citadelX = middleX - (along.x * settings.citadelDistance);
	plan.citadelZ = middleZ - (along.z * settings.citadelDistance);
	plan.citadelRotation = static_cast<int32_t>(random.NextBelow(k_FullTurn));
	plan.town.x = middleX + (along.x * settings.townDistance);
	plan.town.z = middleZ + (along.z * settings.townDistance);
	Lay(plan.town, along, town, keepClear, random, settings);
	return plan;
}

StartTown settlement::SkirmishTown(size_t players, size_t player)
{
	using enum Building;
	using enum Villager;
	// The town of each player on the skirmish land, from its land script: the houses and their people in the order of
	// the script, the planned houses, the wood in the workshop, the graveyard and the count of fields
	std::vector<StartTown> towns;
	if (players <= 2)
	{
		// Two Gods
		towns = {
		    StartTown {
		        .houses = {{.building = AbodeF,
		                    .people = {{Forester, 13}, {Forester, 1}, {Forester, 1}, {Forester, 1}, {Housewife, 37}}},
		                   {.building = AbodeF,
		                    .people = {{Housewife, 8}, {Forester, 45}, {Forester, 10}, {Forester, 1}, {Housewife, 30}}},
		                   {.building = AbodeF,
		                    .people =
		                        {{Forester, 1}, {Housewife, 36}, {Forester, 35}, {Forester, 1}, {Forester, 1}, {Housewife, 6}}},
		                   {.building = AbodeD, .people = {{Housewife, 6}, {Forester, 22}, {Housewife, 6}, {Forester, 26}}},
		                   {.building = AbodeA, .people = {{Housewife, 8}, {Forester, 34}, {Forester, 13}}},
		                   {.building = AbodeA, .people = {{Farmer, 13}, {Housewife, 1}}},
		                   {.building = AbodeB, .people = {{Housewife, 30}, {Housewife, 1}, {Farmer, 21}}},
		                   {.building = AbodeE,
		                    .people = {{Forester, 1},
		                               {Housewife, 30},
		                               {Housewife, 1},
		                               {Housewife, 8},
		                               {Leader, 21},
		                               {Housewife, 21}}}},
		        .plannedHouses = {},
		        .workshopWood = 0,
		        .graveyard = std::nullopt,
		        .fields = 6},
		    StartTown {
		        .houses = {{.building = AbodeF, .people = {{Housewife, 36}, {Forester, 1}, {Forester, 1}, {Housewife, 1}}},
		                   {.building = AbodeF,
		                    .people = {{Forester, 40}, {Housewife, 30}, {Forester, 1}, {Housewife, 1}, {Housewife, 1}}},
		                   {.building = AbodeF,
		                    .people = {{Forester, 13}, {Housewife, 37}, {Forester, 1}, {Forester, 1}, {Housewife, 1}}},
		                   {.building = AbodeF,
		                    .people = {{Forester, 26}, {Forester, 29}, {Housewife, 8}, {Housewife, 3}, {Forester, 1}}},
		                   {.building = AbodeF,
		                    .people = {{Forester, 32},
		                               {Housewife, 30},
		                               {Housewife, 28},
		                               {Housewife, 6},
		                               {Forester, 1},
		                               {Housewife, 1},
		                               {Housewife, 1}}},
		                   {.building = AbodeA, .people = {{Forester, 27}, {Forester, 27}, {Housewife, 1}}},
		                   {.building = AbodeB, .people = {{Forester, 1}, {Leader, 28}, {Housewife, 24}}},
		                   {.building = AbodeA, .people = {{Housewife, 1}, {Farmer, 15}, {Shepherd, 23}}}},
		        .plannedHouses = {},
		        .workshopWood = 0,
		        .graveyard = std::nullopt,
		        .fields = 6}};
	}
	else if (players == 3)
	{
		// Three Gods
		towns = {
		    StartTown {
		        .houses = {{.building = AbodeA, .people = {{Housewife, 25}, {Forester, 1}}},
		                   {.building = AbodeA, .people = {{Housewife, 21}, {Housewife, 6}}},
		                   {.building = AbodeE,
		                    .people = {{Housewife, 36}, {Forester, 1}, {Forester, 1}, {Forester, 1}, {Forester, 1}}},
		                   {.building = AbodeB, .people = {{Forester, 35}, {Housewife, 1}}},
		                   {.building = AbodeF, .people = {{Housewife, 8}, {Forester, 35}, {Housewife, 1}}},
		                   {.building = AbodeB, .people = {{Farmer, 13}, {Housewife, 8}}},
		                   {.building = AbodeD, .people = {{Forester, 1}, {Farmer, 30}, {Housewife, 1}, {Housewife, 1}}}},
		        .plannedHouses = {AbodeB, AbodeA, AbodeA},
		        .workshopWood = 0,
		        .graveyard = true,
		        .fields = 6},
		    StartTown {
		        .houses = {{.building = AbodeF, .people = {{Housewife, 30}, {Forester, 1}}},
		                   {.building = AbodeD, .people = {{Farmer, 35}, {Housewife, 3}, {Housewife, 37}, {Forester, 1}}},
		                   {.building = AbodeE, .people = {{Farmer, 21}, {Fisherman, 28}, {Housewife, 8}, {Housewife, 33}}},
		                   {.building = AbodeC, .people = {{Forester, 5}, {Housewife, 37}, {Housewife, 1}}},
		                   {.building = AbodeF, .people = {{Forester, 27}, {Housewife, 24}, {Housewife, 1}}},
		                   {.building = AbodeB, .people = {{Housewife, 30}, {Forester, 1}}},
		                   {.building = AbodeE, .people = {{Forester, 1}}}},
		        .plannedHouses = {AbodeD, AbodeF, AbodeE, AbodeF, AbodeC},
		        .workshopWood = 0,
		        .graveyard = true,
		        .fields = 6},
		    StartTown {
		        .houses = {{.building = AbodeF, .people = {{Farmer, 23}, {Housewife, 3}, {Housewife, 30}, {Forester, 1}}},
		                   {.building = AbodeE, .people = {{Fisherman, 23}, {Housewife, 8}, {Housewife, 30}, {Forester, 1}}},
		                   {.building = AbodeB, .people = {{Housewife, 36}, {Housewife, 3}}},
		                   {.building = AbodeB, .people = {{Forester, 22}, {Housewife, 3}}},
		                   {.building = AbodeE,
		                    .people = {{Farmer, 31}, {Housewife, 8}, {Housewife, 36}, {Housewife, 3}, {Forester, 1}}},
		                   {.building = AbodeD, .people = {{Forester, 13}, {Forester, 1}}}},
		        .plannedHouses = {AbodeC, AbodeF, AbodeA, AbodeE},
		        .workshopWood = 0,
		        .graveyard = true,
		        .fields = 8}};
	}
	else
	{
		// Four Gods
		towns = {StartTown {.houses = {{.building = AbodeC, .people = {{Housewife, 21}, {Farmer, 21}}},
		                               {.building = AbodeB, .people = {{Forester, 24}}},
		                               {.building = AbodeE, .people = {{Forester, 21}, {Forester, 31}}},
		                               {.building = AbodeA, .people = {{Shepherd, 40}, {Farmer, 5}}},
		                               {.building = AbodeB, .people = {{Farmer, 21}}},
		                               {.building = AbodeF, .people = {{Housewife, 21}}},
		                               {.building = AbodeF, .people = {{Housewife, 8}, {Leader, 21}}},
		                               {.building = AbodeA, .people = {{Forester, 24}}},
		                               {.building = AbodeD, .people = {{Housewife, 21}, {Farmer, 29}}}},
		                    .plannedHouses = {},
		                    .workshopWood = 12750,
		                    .graveyard = false,
		                    .fields = 2},
		         StartTown {.houses = {{.building = AbodeE, .people = {{Housewife, 6}, {Forester, 27}}},
		                               {.building = AbodeC, .people = {{Housewife, 6}, {Farmer, 13}}},
		                               {.building = AbodeF, .people = {{Housewife, 21}, {Trader, 13}}},
		                               {.building = AbodeB, .people = {{Shepherd, 34}}},
		                               {.building = AbodeA, .people = {{Forester, 21}}},
		                               {.building = AbodeF, .people = {{Farmer, 22}}},
		                               {.building = AbodeB, .people = {{Housewife, 8}, {Farmer, 21}}},
		                               {.building = AbodeB, .people = {{Forester, 35}}},
		                               {.building = AbodeA, .people = {}},
		                               {.building = AbodeA, .people = {{Farmer, 21}, {Forester, 35}}}},
		                    .plannedHouses = {},
		                    .workshopWood = 0,
		                    .graveyard = false,
		                    .fields = 2},
		         StartTown {.houses = {{.building = AbodeE, .people = {{Housewife, 30}, {Farmer, 21}}},
		                               {.building = AbodeB, .people = {{Farmer, 21}}},
		                               {.building = AbodeC, .people = {{Shepherd, 21}, {Forester, 27}}},
		                               {.building = AbodeA, .people = {{Housewife, 37}}},
		                               {.building = AbodeF, .people = {{Housewife, 48}, {Farmer, 21}}},
		                               {.building = AbodeB, .people = {{Farmer, 45}}},
		                               {.building = AbodeA, .people = {{Forester, 21}}},
		                               {.building = AbodeA, .people = {{Forester, 21}, {Forester, 23}}},
		                               {.building = AbodeE, .people = {{Housewife, 21}, {Leader, 21}}}},
		                    .plannedHouses = {},
		                    .workshopWood = 0,
		                    .graveyard = false,
		                    .fields = 2},
		         StartTown {.houses = {{.building = AbodeE, .people = {{Housewife, 8}, {Leader, 27}}},
		                               {.building = AbodeD, .people = {{Housewife, 21}, {Farmer, 5}}},
		                               {.building = AbodeA, .people = {{Forester, 22}}},
		                               {.building = AbodeA, .people = {{Forester, 21}}},
		                               {.building = AbodeF, .people = {{Housewife, 21}, {Farmer, 21}}},
		                               {.building = AbodeB, .people = {{Farmer, 13}, {Forester, 21}}},
		                               {.building = AbodeC, .people = {{Housewife, 21}, {Shepherd, 21}}},
		                               {.building = AbodeB, .people = {{Farmer, 26}}},
		                               {.building = AbodeA, .people = {{Forester, 21}}}},
		                    .plannedHouses = {},
		                    .workshopWood = 0,
		                    .graveyard = false,
		                    .fields = 2}};
	}
	return towns.at(std::min(player, towns.size() - 1));
}

float settlement::DoorDirection(Tribe tribe, Building building)
{
	const auto house = std::ranges::find(k_AllHouses, building);
	const auto row = std::ranges::find(k_Tribes, tribe);
	if (house == k_AllHouses.end() || row == k_Tribes.end())
	{
		return k_Front;
	}
	return k_HouseDoors.at(static_cast<size_t>(row - k_Tribes.begin())).at(static_cast<size_t>(house - k_AllHouses.begin()));
}

bool settlement::IsRingVillage(Tribe tribe, uint64_t seed, uint32_t number, const RingSettings& settings)
{
	const auto share = std::ranges::find(settings.shares, tribe, &RingShare::tribe);
	if (share == settings.shares.end())
	{
		return false;
	}
	Random random(PartSeed(StageSeed(seed, Stage::RingVillages), number));
	return random.NextUnit() < share->share;
}

Town settlement::MakeTown(Site site, Tribe tribe, const Grid<uint8_t>& keepClear, uint64_t seed, uint32_t number,
                          const Settings& settings, const TownMix& mix, const Grid<float>* metres, bool ring)
{
	Random random(PartSeed(StageSeed(seed, Stage::Towns), number));
	Town town;
	town.tribe = tribe;
	town.x = site.x * k_MetresPerCorner;
	town.z = site.z * k_MetresPerCorner;
	const auto along = k_Axes.at(random.NextBelow(static_cast<uint32_t>(k_Axes.size())));
	town.ring = ring;
	LayNeutral(town, along, {.keepClear = keepClear, .metres = metres}, random, settings, mix, ring);
	return town;
}

std::vector<Tribe> settlement::TribesOf(Tribe first, uint64_t seed, const SiteSettings& settings)
{
	Random random(StageSeed(seed, Stage::LandTribes));
	const auto count = settings.tribeCounts.at(random.NextBelow(static_cast<uint32_t>(settings.tribeCounts.size())));
	std::vector<Tribe> tribes {first};
	auto weights = settings.tribeWeights;
	while (tribes.size() < count)
	{
		// A tribe that the land has already takes no more turns
		for (size_t i = 0; i < k_Tribes.size(); ++i)
		{
			if (std::ranges::find(tribes, k_Tribes.at(i)) != tribes.end())
			{
				weights.at(i) = 0;
			}
		}
		if (std::ranges::all_of(weights, [](uint32_t weight) { return weight == 0; }))
		{
			break;
		}
		tribes.push_back(k_Tribes.at(Weighted(random, weights)));
	}
	return tribes;
}

std::vector<Tribe> settlement::TribesOfTowns(std::span<const Tribe> landTribes, size_t towns, uint64_t seed)
{
	std::vector<Tribe> result;
	if (landTribes.empty())
	{
		return result;
	}
	Random random(StageSeed(seed, Stage::TownTribes));
	for (size_t i = 1; i < landTribes.size() && result.size() < towns; ++i)
	{
		result.push_back(landTribes[i]);
	}
	while (result.size() < towns)
	{
		result.push_back(landTribes[random.NextBelow(static_cast<uint32_t>(landTribes.size()))]);
	}
	for (auto i = static_cast<uint32_t>(result.size()); i > 1; --i)
	{
		std::swap(result.at(i - 1), result.at(random.NextBelow(i)));
	}
	return result;
}

namespace
{
/// The count of neutral towns from the first number of the random sequence of the town sites
[[nodiscard]] uint32_t NeutralCountOf(Random& random, const SiteSettings& settings)
{
	const auto towns = settings.townCounts.at(random.NextBelow(static_cast<uint32_t>(settings.townCounts.size())));
	return std::min(towns, settings.mostNeutral + 1) - 1;
}
} // namespace

uint32_t settlement::NeutralTownCount(uint64_t seed, const SiteSettings& settings)
{
	Random random(StageSeed(seed, Stage::TownSites));
	return NeutralCountOf(random, settings);
}

uint32_t settlement::PartOfFlatGround(const Grid<uint32_t>& parts, Site site, float flatRadius)
{
	const auto middleX = static_cast<int>(std::floor(site.x + 0.5f));
	const auto middleZ = static_cast<int>(std::floor(site.z + 0.5f));
	const auto flat = static_cast<int>(flatRadius);
	std::map<uint32_t, int> cornersOfPart;
	for (int dx = -flat; dx <= flat; ++dx)
	{
		for (int dz = -flat; dz <= flat; ++dz)
		{
			if ((dx * dx) + (dz * dz) <= flat * flat && parts.Contains(middleX + dx, middleZ + dz) &&
			    parts.At(middleX + dx, middleZ + dz) != 0)
			{
				++cornersOfPart[parts.At(middleX + dx, middleZ + dz)];
			}
		}
	}
	const auto most = std::ranges::max_element(cornersOfPart, {}, [](const auto& part) { return part.second; });
	return most == cornersOfPart.end() ? 0U : most->first;
}

std::vector<Site> settlement::FindSites(const Grid<float>& heights, const HeightCurve& curve, const Grid<float>& seaDistance,
                                        const Grid<float>& riverDistance, Site first, std::span<const Area> keepOut,
                                        uint64_t seed, const SiteSettings& settings)
{
	return FindSites(heights, curve, seaDistance, riverDistance, std::span<const Site>(&first, 1), keepOut, seed, settings);
}

std::vector<Site> settlement::FindSites(const Grid<float>& heights, const HeightCurve& curve, const Grid<float>& seaDistance,
                                        const Grid<float>& riverDistance, std::span<const Site> firsts,
                                        std::span<const Area> keepOut, uint64_t seed, const SiteSettings& settings,
                                        const Grid<uint8_t>* keepOff, const Grid<uint32_t>* parts, std::span<const Site> skip)
{
	const int side = heights.side;
	const auto reach = static_cast<int>(settings.blendRadius);
	const auto flat = static_cast<int>(settings.flatRadius);
	const int step = std::max(settings.step, 1);
	// The part of the land of the towns of the players. The generator makes the ground of each town flat later, so the
	// part is the part that has the most corners of the flat ground of these towns. The middle of a town on steep ground
	// can be on a small part of its own before the ground becomes flat. A town of a player next to a stream can also be
	// on a small part, because the banks of the stream stay steep. The paths join the town of each player, so the
	// neutral towns go on the part of most of these towns. Towns in the water or off the map give no part, and then the
	// towns can be on any part.
	uint32_t firstPart = 0;
	if (parts != nullptr && !firsts.empty())
	{
		std::map<uint32_t, int> cornersOfPart;
		for (const auto& town : firsts)
		{
			const auto townX = static_cast<int>(std::floor(town.x + 0.5f));
			const auto townZ = static_cast<int>(std::floor(town.z + 0.5f));
			for (int dx = -flat; dx <= flat; ++dx)
			{
				for (int dz = -flat; dz <= flat; ++dz)
				{
					if ((dx * dx) + (dz * dz) <= flat * flat && parts->Contains(townX + dx, townZ + dz) &&
					    parts->At(townX + dx, townZ + dz) != 0)
					{
						++cornersOfPart[parts->At(townX + dx, townZ + dz)];
					}
				}
			}
		}
		const auto most = std::ranges::max_element(cornersOfPart, {}, [](const auto& part) { return part.second; });
		if (most != cornersOfPart.end())
		{
			firstPart = most->first;
		}
	}

	// Each place that meets the rules of a town centre, and its height in metres
	const float lowest = settings.heightTenths.front();
	const float highest = settings.heightTenths.back();
	std::vector<Site> candidates;
	std::vector<float> candidateHeights;
	for (int x = reach; x < side - reach; x += step)
	{
		for (int z = reach; z < side - reach; z += step)
		{
			const float metres = curve.MetresOf(heights.At(x, z));
			const float sea = seaDistance.At(x, z) * k_MetresPerCorner;
			if (metres < lowest || metres > highest || sea < settings.nearestSea || sea > settings.farthestSea ||
			    riverDistance.At(x, z) < settings.riverDistance || (firstPart != 0 && parts->At(x, z) != firstPart))
			{
				continue;
			}
			const auto fx = static_cast<float>(x);
			const auto fz = static_cast<float>(z);
			if (std::ranges::any_of(skip, [&](const Site& site) { return site.x == fx && site.z == fz; }))
			{
				continue;
			}
			if (std::ranges::any_of(keepOut, [&](const Area& area) {
				    return Distance(fx, fz, area.x, area.z) < area.radius + settings.blendRadius;
			    }))
			{
				continue;
			}
			float rough = 0.0f;
			for (int dx = -flat; dx <= flat; dx += 3)
			{
				for (int dz = -flat; dz <= flat; dz += 3)
				{
					if ((dx * dx) + (dz * dz) <= flat * flat)
					{
						rough = std::max(rough, std::fabs(curve.MetresOf(heights.At(x + dx, z + dz)) - metres));
					}
				}
			}
			if (rough > settings.roughest)
			{
				continue;
			}
			// The town gets the height that the generator gives to its flat ground: the mean height in the flat circle. No
			// corner of keepOff, such as a lake or a deep shore step, is in the circle where the town ground blends into the
			// land. Thus the shore steps of a lake near a town are shallow, and the lake keeps a flat shore for its sand.
			float sum = 0.0f;
			int count = 0;
			bool wet = false;
			for (int dx = -reach; dx <= reach; ++dx)
			{
				for (int dz = -reach; dz <= reach; ++dz)
				{
					const int square = (dx * dx) + (dz * dz);
					if (square <= flat * flat)
					{
						sum += heights.At(x + dx, z + dz);
						++count;
					}
					if (square <= reach * reach)
					{
						wet = wet || (keepOff != nullptr && keepOff->At(x + dx, z + dz) != 0);
					}
				}
			}
			if (wet)
			{
				continue;
			}
			const float level = curve.MetresOf(sum / static_cast<float>(count));
			if (level < lowest || level > highest)
			{
				continue;
			}
			candidates.push_back({.x = fx, .z = fz});
			candidateHeights.push_back(level);
		}
	}

	Random random(StageSeed(seed, Stage::TownSites));
	// The towns of the other players come in addition to the neutral towns
	const auto towns = NeutralCountOf(random, settings) + firsts.size();
	std::vector<Site> placed(firsts.begin(), firsts.end());
	constexpr int k_Tenths = 10;
	// The tenths in a random order. Each tenth comes once before a tenth comes again, so that the heights of the towns of
	// a land spread over all the tenths, as on a land of the story.
	std::array<int, k_Tenths> tenths {};
	size_t nextTenth = tenths.size();
	const float nearest = settings.nearestTown / k_MetresPerCorner;
	const float farthest = settings.farthestTown / k_MetresPerCorner;
	const size_t playerTowns = firsts.size() > 1 ? firsts.size() : 0;
	const float nearestPlayer = settings.nearestPlayerTown / k_MetresPerCorner;
	while (placed.size() < towns && !candidates.empty())
	{
		// A place in the reach of a town of the land, and not too near any town
		std::vector<size_t> usable;
		// When no place is in the reach, as for a start far from the sea, the nearest place that is not too near goes on
		// the chain
		std::optional<size_t> nearestPlace;
		float nearestPlaceDistance = std::numeric_limits<float>::max();
		std::vector<float> closests(candidates.size());
		for (size_t i = 0; i < candidates.size(); ++i)
		{
			// The towns of the players of a land for more than one player have the nearest distance of the skirmish lands.
			// A place nearer to one of them is never usable.
			float closest = std::numeric_limits<float>::max();
			for (size_t town = 0; town < placed.size(); ++town)
			{
				const float distance = Distance(candidates[i].x, candidates[i].z, placed[town].x, placed[town].z);
				if (town < playerTowns && distance < nearestPlayer)
				{
					closest = -1.0f;
					break;
				}
				closest = std::min(closest, town < playerTowns ? std::max(distance, nearest) : distance);
			}
			closests[i] = closest;
			if (closest >= nearest && closest <= farthest)
			{
				usable.push_back(i);
			}
			if (closest >= nearest && closest < nearestPlaceDistance)
			{
				nearestPlace = i;
				nearestPlaceDistance = closest;
			}
		}
		if (usable.empty())
		{
			if (!nearestPlace.has_value())
			{
				break;
			}
			usable.push_back(*nearestPlace);
		}
		// The seed picks a tenth of the heights of the towns of the story. Without a place of that tenth in the reach, the
		// nearest place of that tenth goes on the chain, if it is not farther from the towns than the farthest town of the
		// story from its nearest town. Without such a place, the nearest tenth with a place in the reach gives it. The
		// higher tenth comes first, because the low ground near the sea is usually nearer than the high ground.
		if (nextTenth == tenths.size())
		{
			std::iota(tenths.begin(), tenths.end(), 0);
			for (auto i = static_cast<uint32_t>(tenths.size()) - 1; i > 0; --i)
			{
				std::swap(tenths.at(i), tenths.at(random.NextBelow(i + 1)));
			}
			nextTenth = 0;
		}
		const int tenth = tenths.at(nextTenth++);
		const auto inBand = [&](size_t i, int band) {
			return candidateHeights[i] >= settings.heightTenths.at(static_cast<size_t>(band)) &&
			       candidateHeights[i] <= settings.heightTenths.at(static_cast<size_t>(band) + 1);
		};
		std::vector<size_t> inTenth;
		std::ranges::copy_if(usable, std::back_inserter(inTenth), [&](size_t i) { return inBand(i, tenth); });
		if (inTenth.empty())
		{
			std::optional<size_t> outOfReach;
			float outOfReachDistance = settings.farthestNearest / k_MetresPerCorner;
			for (size_t i = 0; i < candidates.size(); ++i)
			{
				if (inBand(i, tenth) && closests[i] >= nearest && closests[i] <= outOfReachDistance)
				{
					outOfReach = i;
					outOfReachDistance = closests[i];
				}
			}
			if (outOfReach.has_value())
			{
				inTenth.push_back(*outOfReach);
			}
		}
		for (int away = 1; away < k_Tenths && inTenth.empty(); ++away)
		{
			for (const int band : {tenth + away, tenth - away})
			{
				if (band < 0 || band >= k_Tenths || !inTenth.empty())
				{
					continue;
				}
				std::ranges::copy_if(usable, std::back_inserter(inTenth), [&](size_t i) { return inBand(i, band); });
			}
		}
		const auto pick = inTenth.at(random.NextBelow(static_cast<uint32_t>(inTenth.size())));
		placed.push_back(candidates.at(pick));
		candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(pick));
		candidateHeights.erase(candidateHeights.begin() + static_cast<std::ptrdiff_t>(pick));
	}
	return {placed.begin() + static_cast<std::ptrdiff_t>(firsts.size()), placed.end()};
}

float settlement::FishFarmShare(const Town& town, const Grid<float>& seaDistance, const FarmSettings& settings)
{
	const int side = seaDistance.side;
	if (side < 1)
	{
		return 0.0f;
	}
	// NOLINTBEGIN(bugprone-incorrect-roundings): A change gives a different land.
	const auto centreX = std::clamp(static_cast<int>((town.x / k_MetresPerCorner) + 0.5f), 0, side - 1);
	const auto centreZ = std::clamp(static_cast<int>((town.z / k_MetresPerCorner) + 0.5f), 0, side - 1);
	// NOLINTEND(bugprone-incorrect-roundings)
	const float sea = seaDistance.At(centreX, centreZ) * k_MetresPerCorner;
	const auto band = static_cast<size_t>(std::ranges::find_if(settings.seaBands, [sea](float upper) { return sea < upper; }) -
	                                      settings.seaBands.begin());
	return settings.shares.at(band);
}

std::vector<bool> settlement::FishFarmTowns(std::span<const float> shares, uint64_t seed)
{
	// The shares of the towns are lengths on a line, one after the other. Marks stand at one random place in the first
	// unit and at each whole unit after it. A town with a mark in its length has fish farms.
	Random random(StageSeed(seed, Stage::FishFarmTowns));
	const float first = random.NextUnit();
	std::vector<bool> result;
	result.reserve(shares.size());
	float start = 0.0f;
	for (const auto share : shares)
	{
		const float end = start + std::clamp(share, 0.0f, 1.0f);
		result.push_back(std::ceil(end - first) > std::ceil(start - first));
		start = end;
	}
	return result;
}

std::vector<Field> settlement::FishFarms(const Town& town, const Grid<float>& metres, const Grid<float>& seaDistance,
                                         const Grid<uint8_t>& keepClear, std::span<const Field> taken, uint64_t seed,
                                         uint32_t number, const FarmSettings& settings, std::optional<bool> has)
{
	std::vector<Field> farms;
	const int side = metres.side;
	if (side < 2)
	{
		return farms;
	}
	Random random(PartSeed(StageSeed(seed, Stage::FishFarms), number));
	// NOLINTBEGIN(bugprone-incorrect-roundings): A change gives a different land.
	const auto centreX = std::clamp(static_cast<int>((town.x / k_MetresPerCorner) + 0.5f), 0, side - 1);
	const auto centreZ = std::clamp(static_cast<int>((town.z / k_MetresPerCorner) + 0.5f), 0, side - 1);
	// NOLINTEND(bugprone-incorrect-roundings)
	// The draw always takes its random number, so that the count is the same when the land decides
	const bool drawn = random.NextUnit() < FishFarmShare(town, seaDistance, settings);
	const auto count = settings.fewest + static_cast<uint32_t>(Weighted(random, settings.countWeights));
	if (!has.value_or(drawn))
	{
		return farms;
	}

	// Each square of 10 metres in the reach of the town that is on low, flat and dry ground of the shore. The square
	// with the corner (x, z) has its middle 5 metres past the corner on each axis.
	// The steepest gradient of the ground, as the rise in metres for each metre
	const float steepest = GradientOf(settings.steepest);
	const auto reach = static_cast<int>(std::ceil(settings.farthest / k_MetresPerCorner));
	std::vector<Field> squares;
	for (int x = std::max(centreX - reach, 0); x < std::min(centreX + reach, side - 1); ++x)
	{
		for (int z = std::max(centreZ - reach, 0); z < std::min(centreZ + reach, side - 1); ++z)
		{
			const Field square {.x = (static_cast<float>(x) * k_MetresPerCorner) + (k_FieldSide * 0.5f),
			                    .z = (static_cast<float>(z) * k_MetresPerCorner) + (k_FieldSide * 0.5f)};
			const float distance = Distance(square.x, square.z, town.x, town.z);
			if (distance < settings.nearest || distance > settings.farthest)
			{
				continue;
			}
			const std::array corners {metres.At(x, z), metres.At(x + 1, z), metres.At(x, z + 1), metres.At(x + 1, z + 1)};
			const float height = (corners[0] + corners[1] + corners[2] + corners[3]) * 0.25f;
			// The gradient of the plane through the four corners, as the towns of the story measure it
			const float alongX = ((corners[1] + corners[3]) - (corners[0] + corners[2])) / (2.0f * k_MetresPerCorner);
			const float alongZ = ((corners[2] + corners[3]) - (corners[0] + corners[1])) / (2.0f * k_MetresPerCorner);
			const float rise = std::sqrt((alongX * alongX) + (alongZ * alongZ));
			const bool clear = keepClear.side == 0 || (keepClear.At(x, z) == 0 && keepClear.At(x + 1, z) == 0 &&
			                                           keepClear.At(x, z + 1) == 0 && keepClear.At(x + 1, z + 1) == 0);
			if (height < settings.lowest || height > settings.highest || rise > steepest || !clear)
			{
				continue;
			}
			const auto same = [&square](const Field& other) {
				return Distance(square.x, square.z, other.x, other.z) < k_FieldSide * 0.5f;
			};
			// The fields of the town and the fish farms of other towns keep their squares
			if (std::ranges::any_of(taken, same) || std::ranges::any_of(town.fields, same))
			{
				continue;
			}
			squares.push_back(square);
		}
	}

	// The chain starts at the square nearest the centre. Each next fish farm is the nearest square that touches a fish
	// farm of the chain, at a side or at a corner.
	const auto nearestOf = [&](const auto& usable) {
		std::optional<size_t> best;
		float bestDistance = std::numeric_limits<float>::max();
		for (size_t i = 0; i < squares.size(); ++i)
		{
			const float distance = Distance(squares[i].x, squares[i].z, town.x, town.z);
			if (usable(squares[i]) && distance < bestDistance)
			{
				best = i;
				bestDistance = distance;
			}
		}
		return best;
	};
	const float touch = (k_FieldSide * std::numbers::sqrt2_v<float>)+0.01f;
	auto next = nearestOf([](const Field&) { return true; });
	while (next.has_value() && farms.size() < count)
	{
		farms.push_back(squares[*next]);
		squares.erase(squares.begin() + static_cast<std::ptrdiff_t>(*next));
		next = nearestOf([&](const Field& square) {
			return std::ranges::any_of(
			    farms, [&](const Field& farm) { return Distance(square.x, square.z, farm.x, farm.z) <= touch; });
		});
	}
	// A town of the story with fish farms has two or more
	if (farms.size() < settings.fewest)
	{
		farms.clear();
	}
	return farms;
}
