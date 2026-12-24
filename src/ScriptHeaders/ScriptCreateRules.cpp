/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptCreateRules.h"

#include <cmath>

#include "InfoConstants.h"
#include "ScriptHeaders/ScriptTimers.h"

namespace openblack::script::create_rules
{

namespace
{

/// Degrees to radians, as the game's single-precision constant
constexpr float k_RadiansPerDegree = 0.0174532924f;
/// One turn, and its inverse, in radians
constexpr float k_Turn = 6.28318548f;
constexpr float k_TurnsPerRadian = 0.159154937f;

// A scripted weather thing's storm: its size, how long it takes to come in and to clear, how long it lasts, how strong
// it is, how high its clouds are and how fast its rain falls
constexpr float k_WeatherInnerRadius = 100.0f;
constexpr float k_WeatherOuterRadius = 300.0f;
constexpr float k_WeatherFadeSeconds = 10.0f;
constexpr float k_WeatherLastsFor = 100.0f;
constexpr float k_WeatherStrength = 1.0f;
constexpr float k_WeatherCloudHeight = 500.0f;
constexpr float k_WeatherRainSpeed = 1.0f;

} // namespace

bool IsCreatableType(int32_t type)
{
	return type >= k_FirstCreateType && type <= k_LastCreateType;
}

std::optional<ResourceType> StoreResource(uint32_t subtype)
{
	if (subtype > static_cast<uint32_t>(ResourceType::Wood))
	{
		return std::nullopt;
	}
	return static_cast<ResourceType>(subtype);
}

float AngleFromDegrees(float degrees)
{
	return degrees * k_RadiansPerDegree;
}

float TreeAngle(float radians)
{
	const auto turns = static_cast<int32_t>(radians * k_TurnsPerRadian);
	return radians - static_cast<float>(turns) * k_Turn;
}

bool IsRow(uint32_t subtype, std::size_t rows)
{
	return static_cast<std::size_t>(subtype) < rows;
}

std::optional<uint32_t> TribeVillagerRow(int32_t tribe, uint32_t draw, std::size_t rows)
{
	if (tribe < 0 || draw >= k_VillagersPerTribe)
	{
		return std::nullopt;
	}
	const auto row = static_cast<std::size_t>(tribe) * k_VillagersPerTribe + draw;
	if (row >= rows)
	{
		return std::nullopt;
	}
	return static_cast<uint32_t>(row);
}

namespace
{
/// The rows that make a thing that can not move in the physics: the holder of a singing stone, the lanterns and the
/// bonfire
bool IsFixedInPhysics(uint32_t subtype)
{
	const auto row = static_cast<MobileStaticInfo>(subtype);
	return row == MobileStaticInfo::SingingStoneBase || row == MobileStaticInfo::StreetLantern ||
	       row == MobileStaticInfo::CountryLantern || row == MobileStaticInfo::Bonfire;
}
} // namespace

bool KeepsScriptHeight(ObjectType type, uint32_t subtype, bool rockKind)
{
	if (type == ObjectType::Marker)
	{
		return true;
	}
	if (type != ObjectType::MobileStatic)
	{
		return false;
	}
	return IsFixedInPhysics(subtype) || rockKind;
}

std::optional<ScriptPhysicsStart> PhysicsStartOf(ObjectType type, uint32_t subtype, const ScriptRowKind& row)
{
	constexpr ScriptPhysicsStart k_OnTheLand {.settlesOnLand = true};
	// The game asks the class first. A thing that can not become a physics object stays where it is, in the map.
	if (!row.canBecomePhysicsObject)
	{
		return std::nullopt;
	}
	switch (type)
	{
	case ObjectType::MobileStatic:
	case ObjectType::Rock:
		if (!row.rock || IsFixedInPhysics(subtype))
		{
			return std::nullopt;
		}
		// A mobile static is not put on the land first
		return ScriptPhysicsStart {.settlesOnLand = type == ObjectType::Rock};
	case ObjectType::MobileObject:
	case ObjectType::Poo:
	case ObjectType::Ark:
	{
		const auto made = MobileObjectRowOf(type, subtype, row.mobileObjectRows);
		if (!made.has_value())
		{
			return std::nullopt;
		}
		// The row of the lump of poo always makes poo, whatever kind the table gives the row
		if (*made == MobileObjectInfo::LumpOfPoo)
		{
			return k_OnTheLand;
		}
		// A crop does nothing at the start, and a creed can never become a physics object
		if (row.mobileObject == MobileObjectInfo::Crop || row.mobileObject == MobileObjectInfo::Creed)
		{
			return std::nullopt;
		}
		// The mushrooms only stand on the land
		if (*made == MobileObjectInfo::Champi || *made == MobileObjectInfo::MagicMushroom ||
		    *made == MobileObjectInfo::Toadstool)
		{
			return std::nullopt;
		}
		return k_OnTheLand;
	}
	case ObjectType::OneShotSpell:
	case ObjectType::Ball:
	case ObjectType::Store:
	case ObjectType::Scaffold:
	case ObjectType::DeadTree:
		return k_OnTheLand;
	default:
		return std::nullopt;
	}
}

bool IgnoresReactions(ObjectType type)
{
	return type == ObjectType::Creature || type == ObjectType::DumbCreature || type == ObjectType::FemaleCreature;
}

std::optional<MobileObjectInfo> MobileObjectRowOf(ObjectType type, uint32_t subtype, std::size_t rows)
{
	switch (type)
	{
	case ObjectType::MobileObject:
		if (!IsRow(subtype, rows))
		{
			return std::nullopt;
		}
		return static_cast<MobileObjectInfo>(subtype);
	case ObjectType::Poo:
		return MobileObjectInfo::LumpOfPoo;
	case ObjectType::Ark:
		return MobileObjectInfo::Ark;
	default:
		return std::nullopt;
	}
}

ScriptVillager ScriptVillagerOf(bool child, uint32_t grownUpAge)
{
	constexpr uint32_t k_ChildAge = 10;
	return {.age = child ? k_ChildAge : grownUpAge + 1, .joinsTown = false};
}

std::optional<MagicType> MagicTypeFromScript(int32_t number, int32_t last)
{
	if (number < 0 || number > last)
	{
		return std::nullopt;
	}
	return static_cast<MagicType>(number);
}

uint32_t DispenserTurns(float seconds, float buildingPeriodTurns)
{
	if (seconds > 0.0f)
	{
		const auto turns = timers::TurnsFor(seconds);
		return turns > 0 ? static_cast<uint32_t>(turns) : 0;
	}
	return static_cast<uint32_t>(buildingPeriodTurns);
}

ecs::systems::ScriptStorm WeatherThingStorm(const GWeatherInfo& info, const glm::vec3& centre)
{
	// Only the kind's weather is taken from its row; its own fading time, life and strength are not used
	return {
	    .centre = centre,
	    .innerRadius = k_WeatherInnerRadius,
	    .outerRadius = k_WeatherOuterRadius,
	    .fadeSeconds = k_WeatherFadeSeconds,
	    .lastsFor = k_WeatherLastsFor,
	    .strength = k_WeatherStrength,
	    .cloudHeight = k_WeatherCloudHeight,
	    .rainSpeed = k_WeatherRainSpeed,
	    .effect =
	        {
	            .temperature = static_cast<int8_t>(info.temperature),
	            .rain = static_cast<int8_t>(info.wetness),
	            .snow = static_cast<int8_t>(info.snowFall),
	            .overcast = static_cast<int8_t>(info.overCast),
	            .windX = static_cast<int8_t>(info.wind.x),
	            .windZ = static_cast<int8_t>(info.wind.y),
	        },
	};
}

} // namespace openblack::script::create_rules
