/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/LandHash.h"

#include <bit>
#include <type_traits>

using namespace openblack::landgen;

namespace
{
/// A 64 bit FNV-1a hash. It adds each value as its bytes in little-endian order, so that the hash does not depend on
/// the order of the bytes of the platform.
class Hasher
{
public:
	void Byte(uint8_t byte)
	{
		_hash ^= byte;
		_hash *= 0x100000001B3ull;
	}

	template <typename T>
	void Add(T value)
	{
		if constexpr (std::is_enum_v<T>)
		{
			Add(static_cast<std::underlying_type_t<T>>(value));
		}
		else if constexpr (std::is_same_v<T, bool>)
		{
			Byte(value ? 1 : 0);
		}
		else if constexpr (std::is_same_v<T, float>)
		{
			Add(std::bit_cast<uint32_t>(value));
		}
		else
		{
			static_assert(std::is_integral_v<T>);
			const auto bits = static_cast<std::make_unsigned_t<T>>(value);
			for (size_t i = 0; i < sizeof(T); ++i)
			{
				Byte(static_cast<uint8_t>(bits >> (8u * i)));
			}
		}
	}

	/// Adds the count of a list, so that two lists with the same values in other groups give different hashes
	void Count(size_t count) { Add(static_cast<uint64_t>(count)); }

	[[nodiscard]] uint64_t Value() const { return _hash; }

private:
	uint64_t _hash {0xCBF29CE484222325ull};
};

void AddTown(Hasher& hasher, const settlement::Town& town)
{
	hasher.Add(town.tribe);
	hasher.Add(town.x);
	hasher.Add(town.z);
	hasher.Add(town.ring);
	hasher.Count(town.buildings.size());
	for (const auto& building : town.buildings)
	{
		hasher.Add(building.building);
		hasher.Add(building.x);
		hasher.Add(building.z);
		hasher.Add(building.rotation);
		hasher.Add(building.planned);
		hasher.Add(building.wood);
	}
	hasher.Count(town.villagers.size());
	for (const auto& person : town.villagers)
	{
		hasher.Add(person.kind);
		hasher.Add(person.x);
		hasher.Add(person.z);
		hasher.Add(person.age);
	}
	for (const auto* fields : {&town.fields, &town.fishFarms})
	{
		hasher.Count(fields->size());
		for (const auto& field : *fields)
		{
			hasher.Add(field.x);
			hasher.Add(field.z);
		}
	}
}

void AddPlan(Hasher& hasher, const settlement::Plan& plan)
{
	hasher.Add(plan.citadelX);
	hasher.Add(plan.citadelZ);
	hasher.Add(plan.citadelRotation);
	AddTown(hasher, plan.town);
	hasher.Count(plan.neutral.size());
	for (const auto& town : plan.neutral)
	{
		AddTown(hasher, town);
	}
}

void AddStart(Hasher& hasher, const StartArea& start)
{
	hasher.Add(start.x);
	hasher.Add(start.z);
	hasher.Add(start.radius);
}

void AddMist(Hasher& hasher, const cursed::Mist& mist)
{
	hasher.Add(mist.x);
	hasher.Add(mist.z);
	hasher.Add(mist.altitude);
	hasher.Add(mist.colour);
	hasher.Add(mist.size);
	hasher.Add(mist.edgeShrink);
}

uint64_t HeightsOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Add(land.heightUnits.side);
	for (const auto units : land.heightUnits.values)
	{
		hasher.Add(units);
	}
	return hasher.Value();
}

uint64_t CellsOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Add(land.cells.side);
	for (const auto& cell : land.cells.values)
	{
		hasher.Add(cell.r);
		hasher.Add(cell.g);
		hasher.Add(cell.b);
		hasher.Add(cell.luminosity);
		hasher.Add(cell.altitude);
		hasher.Add(cell.flags);
		hasher.Add(static_cast<uint8_t>(cell.properties.country | (cell.properties.hasWater << 4u) |
		                                (cell.properties.coastLine << 5u) | (cell.properties.fullWater << 6u) |
		                                (cell.properties.split << 7u)));
	}
	return hasher.Value();
}

uint64_t WaterOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Count(land.rivers.size());
	for (const auto& river : land.rivers)
	{
		hasher.Count(river.corners.size());
		for (const auto corner : river.corners)
		{
			hasher.Add(corner);
		}
		hasher.Count(river.points.size());
		for (const auto& point : river.points)
		{
			hasher.Add(point.x);
			hasher.Add(point.z);
		}
	}
	hasher.Count(land.lakes);
	hasher.Count(land.highLakes.size());
	for (const auto& lake : land.highLakes)
	{
		hasher.Add(lake.level);
		hasher.Count(lake.corners.size());
		for (const auto corner : lake.corners)
		{
			hasher.Add(corner);
		}
	}
	return hasher.Value();
}

uint64_t FeaturesOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Count(land.features.size());
	for (const auto& feature : land.features)
	{
		hasher.Add(feature.kind);
		hasher.Add(feature.type);
		hasher.Add(feature.x);
		hasher.Add(feature.z);
		hasher.Add(feature.angle);
		hasher.Add(feature.size);
		hasher.Add(feature.maxSize);
		hasher.Add(feature.forest);
		hasher.Add(feature.xAngle);
		hasher.Add(feature.zAngle);
		hasher.Add(feature.altitude);
		hasher.Add(feature.indestructible);
	}
	hasher.Count(land.forests.size());
	for (const auto& forest : land.forests)
	{
		hasher.Add(forest.id);
		hasher.Add(forest.x);
		hasher.Add(forest.z);
	}
	hasher.Add(land.formations.land);
	for (const auto* group : {&land.formations.rings, &land.formations.pillarGroups, &land.formations.clumps})
	{
		hasher.Count(group->size());
		for (const auto& placed : *group)
		{
			hasher.Add(placed.x);
			hasher.Add(placed.z);
			hasher.Add(placed.stamp);
		}
	}
	hasher.Count(land.shrines.stamps.size());
	for (const auto& placed : land.shrines.stamps)
	{
		hasher.Add(placed.stamp);
		hasher.Add(placed.x);
		hasher.Add(placed.z);
	}
	return hasher.Value();
}

uint64_t CursedOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Count(land.cursedPatches.size());
	for (const auto& patch : land.cursedPatches)
	{
		hasher.Add(patch.x);
		hasher.Add(patch.z);
		hasher.Add(patch.radius);
		hasher.Add(patch.stack);
		hasher.Add(patch.burntTrees);
		hasher.Add(patch.deadTrees);
		hasher.Add(patch.stacks);
		hasher.Add(patch.craters);
	}
	hasher.Count(land.swampSheets.size());
	for (const auto& sheet : land.swampSheets)
	{
		hasher.Add(sheet.x);
		hasher.Add(sheet.z);
	}
	hasher.Count(land.mists.size());
	for (const auto& mist : land.mists)
	{
		AddMist(hasher, mist);
	}
	return hasher.Value();
}

uint64_t TownsOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Add(land.type);
	AddStart(hasher, land.start);
	AddPlan(hasher, land.settlement);
	hasher.Count(land.otherStarts.size());
	for (const auto& start : land.otherStarts)
	{
		AddStart(hasher, start);
	}
	hasher.Count(land.otherPlayers.size());
	for (const auto& plan : land.otherPlayers)
	{
		AddPlan(hasher, plan);
	}
	return hasher.Value();
}

uint64_t PathsOf(const GeneratedLand& land)
{
	Hasher hasher;
	hasher.Count(land.paths.size());
	for (const auto& path : land.paths)
	{
		hasher.Add(path.link.from);
		hasher.Add(path.link.to);
		hasher.Add(path.lit);
		hasher.Count(path.points.size());
		for (const auto& point : path.points)
		{
			hasher.Add(point.x);
			hasher.Add(point.z);
		}
	}
	hasher.Count(land.lanterns.size());
	for (const auto& lantern : land.lanterns)
	{
		hasher.Add(lantern.kind);
		hasher.Add(lantern.x);
		hasher.Add(lantern.z);
	}
	return hasher.Value();
}
} // namespace

uint64_t LandHashes::All() const
{
	Hasher hasher;
	for (const auto part : {heights, cells, water, features, cursed, towns, paths})
	{
		hasher.Add(part);
	}
	return hasher.Value();
}

Settings openblack::landgen::SmallHashSettings(uint64_t seed, uint32_t players)
{
	Settings settings;
	settings.seed = seed;
	settings.side = 129;
	settings.base.seaMargin = 12;
	settings.base.hollows = 2;
	settings.base.hollowRadius = 6.0f;
	settings.hydraulic.drops = 8000;
	settings.thermal.passes = 10;
	settings.rivers.sourceFlow = 150.0f;
	settings.features.most = 100000;
	// The small land is 1.3 km across, so the starts of the players are nearer than on the skirmish lands
	settings.players.count = players;
	settings.players.nearestRival = 300.0f;
	settings.players.farthestRival = 700.0f;
	settings.players.groundRadius = 250.0f;
	return settings;
}

LandHashes openblack::landgen::HashesOf(const GeneratedLand& land)
{
	return {.heights = HeightsOf(land),
	        .cells = CellsOf(land),
	        .water = WaterOf(land),
	        .features = FeaturesOf(land),
	        .cursed = CursedOf(land),
	        .towns = TownsOf(land),
	        .paths = PathsOf(land)};
}
