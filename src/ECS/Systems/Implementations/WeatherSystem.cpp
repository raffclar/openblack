/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "WeatherSystem.h"

#include <cmath>

#include <algorithm>
#include <functional>
#include <iterator>
#include <numbers>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/Lightning.h"
#include "3D/MapCoords.h"
#include "Camera/Camera.h"
#include "Common/GUtilsDistance.h"
#include "Common/GameRandom.h"
#include "Common/MachineClock.h"
#include "Common/RandomNumberManager.h"
#include "Common/X87.h"
#include "ECS/ClimateRules.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/ScriptWeatherRules.h"
#include "ECS/StormFade.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "InfoConstants.h"
#include "Locator.h"

namespace openblack::ecs::systems
{

using components::Climate;
using components::Storm;
using components::Transform;
using components::WeatherInfo;
using components::WeatherThing;

namespace
{
// The calendar: a game year is 36000 turns and the calendar starts on 5 May 1998 at 18:05:30
constexpr float k_DaysInYear = 365.25f;
using climate_rules::k_MonthEnds;
/// First day of the year after winter, spring, summer and autumn
constexpr std::array<uint16_t, 4> k_SeasonStarts = {79, 171, 263, 354};

// How much of the day's temperature range is reached at each relative hour and in each month
constexpr std::array<float, 24> k_TemperatureByHour = {0.5f, 0.4f, 0.3f, 0.2f, 0.3f, 0.4f, 0.5f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f,
                                                       1.0f, 1.1f, 1.2f, 1.3f, 1.5f, 1.2f, 1.1f, 1.0f, 0.9f, 0.8f, 0.7f, 0.6f};
constexpr std::array<float, 13> k_TemperatureByMonth = {0.0f, 0.1f, 0.0f, 0.3f, 0.4f, 0.5f, 0.6f,
                                                        0.8f, 1.0f, 0.7f, 0.4f, 0.3f, 0.2f};
/// Hours of the morning the temperature table is laid out for: full night, dusk start and end, full day
constexpr std::array<float, 4> k_CanonicalDayTimes = {3.5f, 7.5f, 8.0f, 8.5f};

// The atmosphere: how the weather changes with height above the ground
constexpr float k_HighAltitude = 200.0f;
constexpr float k_LowAltitude = 50.0f;
constexpr float k_HighAltitudeBlend = 0.25f;
constexpr float k_TemperatureLapse = -0.075f;
constexpr int8_t k_HighAltitudeCooling = 11;

// Climates and the storms they create
constexpr float k_GlobalRadius = 5120.0f;
constexpr int32_t k_GlobalCentreCell = 256;
constexpr uint32_t k_GlobalMaxStorms = 10;
constexpr float k_MaxStormsPerUnit = 0.001f;
constexpr uint32_t k_StormCloudHeight = 500;
constexpr std::array<float, 5> k_StormLightning = {1.0f, 5.0f, 60.0f, 5.0f, 60.0f};
/// The game keeps this factor as a double
constexpr double k_RainDesireRandom = 0.02;
constexpr float k_TemperatureStep = 0.1f;
constexpr float k_StormDrift = 0.01f;
constexpr uint32_t k_MinStormRadius = 160;
constexpr uint32_t k_MaxStormRadius = 900;
constexpr uint32_t k_GlobalStormRadiusRange = 1000;
constexpr double k_StormOuterRadius = 1.1;
constexpr float k_StormHeight = 300.0f;
constexpr float k_StormFadeTime = 10.0f;
constexpr float k_MinStormLife = 20.0f;
constexpr float k_ShortStormLife = 8.0f;
constexpr int k_StormPlacementTries = 20;

// Storms as they live, move and fade
constexpr float k_TurnDuration = 0.1f;
/// How far from the camera a storm forced over the island strikes, along x and z: within the thunder's full volume
constexpr float k_StrikeNearCamera = 300.0f;
constexpr float k_EffectScale = 256.0f;

int8_t ClampByte(int32_t value)
{
	return static_cast<int8_t>(std::clamp(value, -128, 127));
}

/// a + (b - a) * weight / 256 in the wrapping byte arithmetic of the original
int8_t LerpByte(int8_t a, int8_t b, int32_t weight)
{
	return static_cast<int8_t>(a + static_cast<int8_t>(((static_cast<int32_t>(b) - a) * weight) >> 8));
}

WeatherInfo Lerp(const WeatherInfo& a, const WeatherInfo& b, int32_t weight)
{
	WeatherInfo result = a;
	result.temperature = LerpByte(a.temperature, b.temperature, weight);
	result.rain = LerpByte(a.rain, b.rain, weight);
	result.snow = LerpByte(a.snow, b.snow, weight);
	result.overcast = LerpByte(a.overcast, b.overcast, weight);
	result.windX = LerpByte(a.windX, b.windX, weight);
	result.windZ = LerpByte(a.windZ, b.windZ, weight);
	result.snowCover = LerpByte(a.snowCover, b.snowCover, weight);
	return result;
}

std::array<float, 4> Seasons(float spring, float summer, float autumn, float winter)
{
	return {spring, summer, autumn, winter};
}

float RainMin(const GClimateInfo& info, uint32_t season)
{
	return Seasons(info.rainMinSpring, info.rainMinSummer, info.rainMinAutumn, info.rainMinWinter).at(season);
}

float RainMax(const GClimateInfo& info, uint32_t season)
{
	return Seasons(info.rainMaxSpring, info.rainMaxSummer, info.rainMaxAutumn, info.rainMaxWinter).at(season);
}

float TempMin(const GClimateInfo& info, uint32_t season)
{
	return Seasons(info.tempMinSpring, info.tempMinSummer, info.tempMinAutumn, info.tempMinWinter).at(season);
}

float TempMax(const GClimateInfo& info, uint32_t season)
{
	return Seasons(info.tempMaxSpring, info.tempMaxSummer, info.tempMaxAutumn, info.tempMaxWinter).at(season);
}

float WindMin(const GClimateInfo& info, uint32_t season)
{
	return Seasons(info.windMinSpring, info.windMinSummer, info.windMinAutumn, info.windMinWinter).at(season);
}

float WindMax(const GClimateInfo& info, uint32_t season)
{
	return Seasons(info.windMaxSpring, info.windMaxSummer, info.windMaxAutumn, info.windMaxWinter).at(season);
}

/// Maps an hour onto the sky's day so the temperature table follows dusk and dawn
float RelativeHour(float hour, const DayNightTimes& sky)
{
	const std::array<float, 4> actual = {sky.nightFull, sky.duskStart, sky.duskEnd, sky.dayFull};
	const bool afternoon = hour > 12.0f;
	if (afternoon)
	{
		hour = 24.0f - hour;
	}

	float result;
	if (hour < k_CanonicalDayTimes[0])
	{
		result = (hour / k_CanonicalDayTimes[0]) * actual[0];
	}
	else if (hour >= k_CanonicalDayTimes[3])
	{
		const auto fraction = (hour - k_CanonicalDayTimes[3]) / (12.0f - k_CanonicalDayTimes[3]);
		result = (fraction * (12.0f - actual[3])) + actual[3];
	}
	else
	{
		size_t phase = 0;
		while (hour >= k_CanonicalDayTimes.at(phase + 1))
		{
			++phase;
		}
		const auto fraction =
		    (hour - k_CanonicalDayTimes.at(phase)) / (k_CanonicalDayTimes.at(phase + 1) - k_CanonicalDayTimes.at(phase));
		result = (fraction * (actual.at(phase + 1) - actual.at(phase))) + actual.at(phase);
	}
	return afternoon ? 24.0f - result : result;
}

/// Adds a storm's effect to the weather at a point
void ApplyStorm(const Storm& storm, const glm::vec3& point, WeatherInfo& info)
{
	const auto& centre = storm.currentPosition;
	const auto outer = storm.outerRadius;
	if (centre.x - outer > point.x || centre.x + outer < point.x || centre.z - outer > point.z || centre.z + outer < point.z)
	{
		return;
	}
	const auto dx = point.x - centre.x;
	const auto dz = point.z - centre.z;
	const auto distanceSquared = (dx * dx) + (dz * dz);
	if (distanceSquared > outer * outer)
	{
		return;
	}

	const auto inner = storm.currentInnerRadius;
	const auto falloff =
	    distanceSquared <= inner * inner ? 1.0f : 1.0f - ((std::sqrt(distanceSquared) - inner) / (outer - inner));
	const auto weight = x87::ToInteger(falloff * storm.currentStrength * k_EffectScale);
	if (weight == 0)
	{
		return;
	}

	const auto add = [weight](int8_t value, int8_t effect) {
		return ClampByte(((static_cast<int32_t>(effect) * weight) >> 8) + value);
	};
	info.temperature = LerpByte(info.temperature, storm.effect.temperature, weight);
	info.rain = add(info.rain, storm.effect.rain);
	info.snow = add(info.snow, storm.effect.snow);
	info.overcast = add(info.overcast, storm.effect.overcast);
	info.windX = add(info.windX, storm.effect.windX);
	info.windZ = add(info.windZ, storm.effect.windZ);
}

/// The distance along the ground from a to b, as every climate measures it: the heights are not part of it
float Distance(const glm::vec3& a, const glm::vec3& b)
{
	return gutils::GetDistance(a, b);
}

/// The corner of the cell that holds the middle of the climate, on the ground
glm::vec3 CellCentre(const Climate& climate)
{
	return {static_cast<float>(map_coords::CellOf(climate.centre.x)) * 10.0f, 0.0f,
	        static_cast<float>(map_coords::CellOf(climate.centre.z)) * 10.0f};
}

/// The exact middle of the climate, with the fraction of its cell, on the ground
glm::vec3 ExactCentre(const Climate& climate)
{
	return {map_coords::ToMetres(climate.centre.x), 0.0f, map_coords::ToMetres(climate.centre.z)};
}
} // namespace

WeatherSystem::WeatherSystem()
{
	_grid.resize(k_GridSize * k_GridSize);
}

void WeatherSystem::SaveState(reflection::BinaryWriter& out) const
{
	// The grid of the atmosphere is worked out again from the storms and the climates when it is next needed. A saved game
	// keeps the two switches of the scripts on, because its load sets them on.
	reflection::Save(out, _savedGameForm || _climateSystemEnabled);
	reflection::Save(out, _savedGameForm || _stormCreationEnabled);
	reflection::Save(out, _turn);
	reflection::Save(out, _day);
	reflection::Save(out, _season);
	// The live storms are copies of the storms of the registry. No reader of these copies uses the last flash. A storm
	// that strikes round the camera puts its flash near the camera of this computer. Thus the save keeps the copies
	// without their flashes, and the copies are the same on each computer.
	auto storms = _activeStorms;
	for (auto& storm : storms)
	{
		storm.flash = {};
	}
	reflection::Save(out, storms);
	reflection::Save(out, _nextStormSerial);
	reflection::Save(out, _forcedStorm);
}

bool WeatherSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _climateSystemEnabled);
	reflection::Load(in, _stormCreationEnabled);
	reflection::Load(in, _turn);
	reflection::Load(in, _day);
	reflection::Load(in, _season);
	reflection::Load(in, _activeStorms);
	reflection::Load(in, _nextStormSerial);
	reflection::Load(in, _forcedStorm);
	// The load of a saved game sets the two switches of the scripts on, because the game clears the land before it loads.
	// Thus a load stops a pause of the climate that a script started.
	if (_savedGameForm)
	{
		_climateSystemEnabled = true;
		_stormCreationEnabled = true;
	}
	// A game that the player loads starts with calm background weather. The original game also writes the background weather in
	// its save, but sets it to calm again after the load reads it.
	_background = {};
	// Every cell of the atmosphere is stale
	for (auto& cell : _grid)
	{
		cell.stamp = 0;
	}
	_stamp = 1;
	return !in.Failed();
}

void WeatherSystem::Reset()
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Each<Storm>([&registry](entt::entity entity, Storm&) { registry.Destroy(entity); });
	registry.Each<Climate>([&registry](entt::entity entity, Climate&) { registry.Destroy(entity); });
	registry.Each<WeatherThing>([&registry](entt::entity entity, WeatherThing&) { registry.Destroy(entity); });
	_climateSystemEnabled = true;
	_stormCreationEnabled = true;
	_forcedStorm = entt::null;
	// The turns of a new land start at 0. The climates that the land's script makes before the first turn thus take the
	// month of turn 0, not the month of the last turn of the land before.
	_turn = 0;
	// A new land starts on day 0 of the month in spring. The first turn that has another day of the month is a new day.
	_day = 0;
	_season = 0;
	_activeStorms.clear();
	_steppedStorms.clear();
	// A new land starts with calm background weather
	_background = {};
	++_stamp;
}

float WeatherSystem::GetDaysFromStart(uint32_t turn) const
{
	return climate_rules::DaysFromStart(_calendar, turn);
}

float WeatherSystem::GetDayOfYear(uint32_t turn) const
{
	return std::fmod(GetDaysFromStart(turn), k_DaysInYear);
}

uint32_t WeatherSystem::GetSeason(uint32_t turn) const
{
	const auto day = GetDayOfYear(turn);
	const auto next = std::ranges::find_if(k_SeasonStarts, [day](uint16_t start) { return day < static_cast<float>(start); });
	const auto index = static_cast<uint32_t>(next - k_SeasonStarts.begin());
	return index != 0 ? index - 1 : 3;
}

uint32_t WeatherSystem::GetMonth(uint32_t turn) const
{
	const auto day = GetDayOfYear(turn);
	for (uint32_t i = 0; i < k_MonthEnds.size(); ++i)
	{
		if (day < static_cast<float>(k_MonthEnds.at(i)))
		{
			return i + 1;
		}
	}
	return 12;
}

float WeatherSystem::GetDayOfMonth(uint32_t turn) const
{
	return climate_rules::DayOfMonth(GetDayOfYear(turn));
}

float WeatherSystem::RandomFloat(float max) const
{
	// The weather draws on the synced numbers of the game, so that each computer gets the same weather
	return Locator::gameRandom::value().GameFloatRand(max);
}

const GClimateInfo& WeatherSystem::GetInfo(const Climate& climate) const
{
	const auto& infos = Locator::infoConstants::value().climate;
	return infos.at(std::min<size_t>(climate.info, infos.size() - 1));
}

entt::entity WeatherSystem::FindClimate(int32_t index)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const std::span<const std::pair<uint32_t, entt::entity>> climates = ClimatesNewestFirst();
	return climate_rules::FindNewestWithIndex(
	           climates, index, [&registry](entt::entity entity) { return registry.Get<const Climate>(entity).index; })
	    .value_or(entt::null);
}

uint32_t WeatherSystem::NextClimateSerial() const
{
	std::vector<uint32_t> serials;
	Locator::entitiesRegistry::value().Each<const Climate>(
	    [&serials](entt::entity, const Climate& climate) { serials.push_back(climate.serial); });
	return climate_rules::NextClimateSerial(serials);
}

const std::vector<std::pair<uint32_t, entt::entity>>& WeatherSystem::ClimatesNewestFirst()
{
	// The store walks from its newest climate, but the removal of a climate can move another one. The serials keep the
	// order of the game's list.
	_climateOrder.clear();
	Locator::entitiesRegistry::value().Each<const Climate>(
	    [this](entt::entity entity, const Climate& climate) { _climateOrder.emplace_back(climate.serial, entity); });
	climate_rules::SortClimatesNewestFirst(_climateOrder);
	return _climateOrder;
}

void WeatherSystem::InitialiseClimate(Climate& climate) const
{
	const auto& info = GetInfo(climate);

	// The rain budget and desire start from the season's values
	climate.rainingDays = x87::ToInteger(RainMin(info, _season) * 100.0f);
	climate.rainDesire = RainMax(info, _season);

	// The temperature starts at the time of day's target
	const auto& sky = Locator::skyClockSystem::value();
	const auto hour = RelativeHour(static_cast<float>(x87::ToInteger(sky.GetTime())), sky.GetDayNightTimes());
	const auto hourFactor = k_TemperatureByHour.at(std::clamp(x87::ToInteger(hour), 0, 23));
	const auto monthFactor = k_TemperatureByMonth.at(GetMonth(_turn));
	const auto minimum = TempMin(info, _season);
	climate.targetTemperature = climate_rules::TargetTemperature(minimum, TempMax(info, _season), hourFactor, monthFactor);
	climate.temperature = climate.targetTemperature;

	SPDLOG_LOGGER_DEBUG(spdlog::get("game"),
	                    "Climate {} (type {}): season {} rain {}-{} temperature {}-{} wind {}-{}, desire {} raining days {}",
	                    climate.index, climate.info, _season, RainMin(info, _season), RainMax(info, _season),
	                    TempMin(info, _season), TempMax(info, _season), WindMin(info, _season), WindMax(info, _season),
	                    climate.rainDesire, climate.rainingDays);

	climate.stormCloudHeight = static_cast<float>(k_StormCloudHeight);
	climate.stormSpeed = climate_rules::StormSpeed(WindMax(info, _season));
	climate.stormLightning = k_StormLightning;
	climate.stormOvercast = 0;
}

entt::entity WeatherSystem::GetGlobalClimate()
{
	auto entity = FindClimate(0);
	if (entity != entt::null)
	{
		return entity;
	}

	// The global climate covers the whole map with the first climate type. It goes first in the list of climates.
	auto& registry = Locator::entitiesRegistry::value();
	const auto serial = NextClimateSerial();
	entity = registry.Create();
	auto& climate = registry.Assign<Climate>(entity);
	climate.serial = serial;
	climate.index = 0;
	climate.global = true;
	climate.info = 0;
	climate.centre = map_coords::MapCoords {.x = k_GlobalCentreCell * map_coords::k_FixedPerCell,
	                                        .z = k_GlobalCentreCell * map_coords::k_FixedPerCell,
	                                        .altitude = 0.0f};
	climate.innerRadius = k_GlobalRadius;
	climate.outerRadius = k_GlobalRadius;
	climate.maxStorms = k_GlobalMaxStorms;
	InitialiseClimate(climate);
	return entity;
}

void WeatherSystem::CreateClimate(int32_t index, uint32_t info, const map_coords::MapCoords& centre, float radius1,
                                  float radius2)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (const auto existing = climate_rules::NewClimateRemovesOld(index) ? FindClimate(index) : entt::null;
	    existing != entt::null)
	{
		for (const auto storm : registry.Get<Climate>(existing).storms)
		{
			if (registry.Valid(storm))
			{
				registry.Destroy(storm);
			}
		}
		registry.Destroy(existing);
	}

	if (index == 0)
	{
		// The global climate ignores the script's type, position and radii
		GetGlobalClimate();
		return;
	}

	// A local climate around a point, between two radii. It goes first in the list of climates.
	const auto serial = NextClimateSerial();
	const auto entity = registry.Create();
	auto& climate = registry.Assign<Climate>(entity);
	climate.serial = serial;
	climate.index = index;
	climate.global = false;
	climate.info = info;
	climate.centre = centre;
	climate.innerRadius = std::min(radius1, radius2);
	climate.outerRadius = std::max(radius1, radius2);
	// The game counts the storms from the second radius that the script gives, also when it is the smaller one
	climate.maxStorms = static_cast<uint32_t>(x87::ToInteger((radius2 * k_MaxStormsPerUnit) + 1.0f));
	InitialiseClimate(climate);
}

void WeatherSystem::SetClimateRain(int32_t index, float desire, int32_t dryDays, int32_t rainingDays, int32_t raining)
{
	const auto entity = index == 0 ? GetGlobalClimate() : FindClimate(index);
	if (entity == entt::null)
	{
		return;
	}
	auto& climate = Locator::entitiesRegistry::value().Get<Climate>(entity);
	climate.rainDesire = desire;
	climate.dryDays = dryDays;
	climate.rainingDays = rainingDays;
	climate.raining = (raining & 1) != 0;
}

entt::entity WeatherSystem::GlobalClimateForSetter(std::string_view command)
{
	// The game writes the values of these commands into its global climate with no test. When the land has no global
	// climate yet, the game writes through a null pointer and stops. openblack makes the global climate and continues.
	if (FindClimate(0) == entt::null)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "{} for the global climate before the land made one: the game stops here",
		                   command);
	}
	return GetGlobalClimate();
}

void WeatherSystem::SetClimateTemperature(int32_t index, float temperature, float targetTemperature)
{
	const auto entity = index == 0 ? GlobalClimateForSetter("CREATE_WEATHER_CLIMATE_TEMP") : FindClimate(index);
	if (entity == entt::null)
	{
		return;
	}
	auto& climate = Locator::entitiesRegistry::value().Get<Climate>(entity);
	climate.temperature = temperature;
	climate.targetTemperature = targetTemperature;
}

void WeatherSystem::SetClimateWind(int32_t index, float windX, float windZ, float angle)
{
	const auto entity = index == 0 ? GlobalClimateForSetter("CREATE_WEATHER_CLIMATE_WIND") : FindClimate(index);
	if (entity == entt::null)
	{
		return;
	}
	auto& climate = Locator::entitiesRegistry::value().Get<Climate>(entity);
	climate.windX = windX;
	climate.windZ = windZ;
	climate.windAngle = angle;
}

void WeatherSystem::AddLandStorm(int32_t climateIndex, const script_weather::LandStorm& land)
{
	// The game finds the climate by its index, also the global climate. It does not make a global climate here. Thus it
	// adds no storm to the global climate before the land made one.
	const auto climateEntity = FindClimate(climateIndex);
	if (climateEntity == entt::null)
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	const auto stormEntity = registry.Create();
	auto& storm = registry.Assign<Storm>(stormEntity);
	storm.position = land.position;
	storm.currentPosition = land.position;
	storm.destination = land.destination;
	storm.speed = land.speed;
	storm.arrived = true;
	storm.age = land.age;
	storm.innerRadius = land.innerRadius;
	storm.outerRadius = land.outerRadius;
	storm.fadeTime = land.fadeSeconds;
	storm.lastsFor = land.lastsFor;
	storm.strength = land.strength;
	storm.cloudHeight = land.cloudHeight;
	storm.cloudCount = land.cloudCount;
	storm.cloudShade = land.cloudShade;
	storm.rainSpeed = land.rainSpeed;
	storm.effect = land.effect;
	storm.thunderWait = land.thunderWait;
	storm.boltWait = land.boltWait;
	storm.climate = climateEntity;
	storm.serial = _nextStormSerial++;
	// It joins the climate's storms without making the climate rain
	auto& storms = registry.Get<Climate>(climateEntity).storms;
	storms.insert(storms.begin(), stormEntity);
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Climate {} was given a storm at ({}, {}): radius {}, {}s of {}s gone",
	                    climateIndex, land.position.x, land.position.z, land.outerRadius, land.age, land.lastsFor);
}

void WeatherSystem::ProcessStorms(uint32_t turn)
{
	_turn = turn;

	// Storms move on, then every cell of the atmosphere is stale
	UpdateStorms();
	_activeStorms.clear();
	Locator::entitiesRegistry::value().Each<const Storm>([this](entt::entity, const Storm& storm) {
		if (!storm.dead)
		{
			_activeStorms.push_back(storm);
		}
	});
	std::ranges::sort(_activeStorms, [](const Storm& a, const Storm& b) { return a.serial > b.serial; });
	++_stamp;
	if (_stamp == 0)
	{
		for (auto& cell : _grid)
		{
			cell.stamp = 0;
		}
		_stamp = 1;
	}
	// The ambient wind follows the background weather of the start of the turn. The real-world weather changes the
	// background weather after the turn, so the next turn sees that change.
	_ambientWind = ambient_wind::FromBackground(_background.windX, _background.windZ);
}

void WeatherSystem::ProcessClimates(uint32_t turn)
{
	_turn = turn;
	// Every climate, with the season changing on a new day
	GetGlobalClimate();
	const auto day = x87::ToInteger(GetDayOfMonth(turn));
	const auto newDay = !_day.has_value() || *_day != day;
	if (newDay)
	{
		_day = day;
		_season = GetSeason(turn);
	}

	// The newest climate first. A climate turn makes no climate and removes no climate.
	std::vector<entt::entity> climates;
	std::ranges::transform(ClimatesNewestFirst(), std::back_inserter(climates), [](const auto& entry) { return entry.second; });
	for (const auto entity : climates)
	{
		ProcessClimate(entity, newDay);
	}
}

// A weather thing stands on the land under its storm, which the wind blows along a turn's worth if it may. Once the
// storm has ended it has none, and it goes unless a script still holds it.
void WeatherSystem::ProcessWeatherThings()
{
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> gone;
	registry.Each<WeatherThing, Transform>([this, &registry, &gone](entt::entity entity, WeatherThing& thing,
	                                                                Transform& transform) {
		auto* storm = thing.storm != entt::null && registry.Valid(thing.storm) ? registry.TryGet<Storm>(thing.storm) : nullptr;
		const bool stormLives = storm != nullptr && !storm->dead;
		switch (script_weather::AfterTurn(stormLives, registry.AllOf<components::InScript>(entity)))
		{
		case script_weather::ThingAfterTurn::FollowsItsStorm:
			if (thing.affectedByWind)
			{
				storm->position = script_weather::Drift(storm->position, DriftWindAt(storm->position));
			}
			transform.position = WeatherThingPlace(script_weather::ThingPlace(storm->position));
			thing.lastStorm = *storm;
			break;
		case script_weather::ThingAfterTurn::StaysWithoutStorm:
			thing.storm = entt::null;
			break;
		case script_weather::ThingAfterTurn::Goes:
			thing.storm = entt::null;
			gone.push_back(entity);
			break;
		}
	});
	for (const auto entity : gone)
	{
		registry.Destroy(entity);
	}
}

glm::vec3 WeatherSystem::WeatherThingPlace(const map_coords::MapCoords& place)
{
	if (!Locator::terrainSystem::has_value())
	{
		return {map_coords::ToMetres(place.x), place.altitude, map_coords::ToMetres(place.z)};
	}
	return map_coords::ToWorld(Locator::terrainSystem::value(), place);
}

script_weather::Wind WeatherSystem::DriftWindAt(const glm::vec3& position)
{
	const auto weather = AddClimates(GetWeather(position), position);
	return {.x = weather.windX, .z = weather.windZ};
}

WeatherInfo WeatherSystem::GetClimateWeather(const glm::vec3& position, bool smooth)
{
	return AddClimates(smooth ? GetWeatherSmooth(position) : GetWeather(position), position);
}

WeatherInfo WeatherSystem::AddClimates(WeatherInfo air, const glm::vec3& position)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto toWind = [](const Climate& climate) {
		const auto centre = ExactCentre(climate);
		return script_weather::ClimateWind {
		    .centre = {centre.x, centre.z},
		    .innerRadius = climate.innerRadius,
		    .outerRadius = climate.outerRadius,
		    .windX = climate.windX,
		    .windZ = climate.windZ,
		    .temperature = climate.temperature,
		};
	};
	const auto global = toWind(registry.Get<const Climate>(GetGlobalClimate()));
	// The newest climate first. The list keeps its memory from call to call, because the particles ask for each atom.
	auto& climates = _climateParts;
	climates.clear();
	for (const auto& [serial, entity] : ClimatesNewestFirst())
	{
		climates.push_back(toWind(registry.Get<const Climate>(entity)));
	}
	return script_weather::ClimateWeather(air, global, climates, {position.x, position.z});
}

// Storms age, fade in and out and travel towards their destination. A dead storm also takes its step, and it goes
// after a turn or two.
void WeatherSystem::UpdateStorms()
{
	auto& registry = Locator::entitiesRegistry::value();
	// The storms take their steps in the order of the game's list, the newest first
	std::vector<std::pair<uint32_t, entt::entity>> order;
	registry.Each<const Storm>([&order](entt::entity entity, const Storm& storm) { order.emplace_back(storm.serial, entity); });
	std::ranges::sort(order, std::greater {});
	_steppedStorms.clear();
	std::vector<entt::entity> expired;
	for (const auto& [serial, entity] : order)
	{
		auto& storm = registry.Get<Storm>(entity);
		if (StepStorm(storm))
		{
			_steppedStorms.push_back(storm);
		}
		if (storm.dead && storm_fade::DeadStormGoes(storm.deadTurns))
		{
			expired.push_back(entity);
		}
	}
	for (const auto entity : expired)
	{
		registry.Destroy(entity);
	}
}

// A storm's step in a turn. A storm at the end of its life ends and takes no more of the step. A storm that a script
// or a miracle ended takes the full step.
bool WeatherSystem::StepStorm(Storm& storm)
{
	storm.age += k_TurnDuration;
	if (!(storm.age < storm.lastsFor))
	{
		storm.dead = true;
		return false;
	}

	const auto faded = storm_fade::Fade(storm.age, storm.lastsFor, storm.fadeTime, storm.strength, storm.innerRadius);
	storm.currentStrength = faded.strength;
	storm.currentInnerRadius = faded.innerRadius;

	script_weather::TravelStorm(storm, k_TurnDuration);

	// Once faded in, it flashes now and then, at waits drawn from the game's numbers
	if (storm.fadeTime < storm.age)
	{
		auto& random = Locator::gameRandom::value();
		auto strikeAt = storm.position;
		// Each computer of a network game has its own camera, so there the storm strikes at its middle on each computer
		const bool networkGame = Locator::time::has_value() && Locator::time::value().IsNetworkGame();
		if (storm.strikesNearCamera && !networkGame && Locator::camera::has_value())
		{
			const auto camera = Locator::camera::value().GetOrigin();
			auto& local = Locator::rng::value();
			strikeAt.x = camera.x + local.NextValue(-k_StrikeNearCamera, k_StrikeNearCamera);
			strikeAt.z = camera.z + local.NextValue(-k_StrikeNearCamera, k_StrikeNearCamera);
		}
		// EXPERIMENT (not for merge): with the underwater view on, the strike comes down from under the core of a
		// thunderstorm cell of the volumetric clouds, and the bolt starts at the bottom of that cell
		std::optional<float> boltTop;
		const auto strikeFromCell = [&storm, &strikeAt, &boltTop]() {
			if (!Locator::underwaterSystem::has_value())
			{
				return;
			}
			const auto cell = Locator::underwaterSystem::value().StormStrikePlace(storm.serial, {strikeAt.x, strikeAt.z});
			if (cell.has_value())
			{
				strikeAt.x = cell->x;
				strikeAt.z = cell->z;
				boltTop = cell->y;
			}
		};
		if (storm.boltWait.y != 0.0f)
		{
			storm.boltTimer -= k_TurnDuration;
			if (storm.boltTimer <= 0.0f)
			{
				storm.boltTimer = random.GameFloatRange(storm.boltWait.x, storm.boltWait.y);
				strikeFromCell();
				storm.flash = lightning::Strike(strikeAt, storm.outerRadius, lightning::k_BoltStrength);
				// Its forked bolt comes down from under the cloud
				if (Locator::effectRequestSystem::has_value())
				{
					const auto ground = Locator::terrainSystem::value().GetHeightAt({strikeAt.x, strikeAt.z});
					Locator::effectRequestSystem::value().AddStormBolt(
					    {strikeAt.x, boltTop.value_or(ground + storm.cloudHeight), strikeAt.z});
				}
			}
		}
		if (storm.thunderWait.y != 0.0f)
		{
			storm.thunderTimer -= k_TurnDuration;
			if (storm.thunderTimer <= 0.0f)
			{
				storm.thunderTimer = random.GameFloatRange(storm.thunderWait.x, storm.thunderWait.y);
				strikeFromCell();
				storm.flash = lightning::Strike(strikeAt, storm.outerRadius, lightning::k_ThunderStrength);
				// Its thunder rolls from the cloud, one of eleven claps that the clock picks, heard once the sound has
				// travelled to the camera
				const auto clap = lightning::ThunderClap(machine_clock::Ticks());
				const auto ground = Locator::terrainSystem::value().GetHeightAt({strikeAt.x, strikeAt.z});
				Locator::soundTagSystem::value().CreatePointSound(lightning::ThunderSound(clap),
				                                                  {strikeAt.x, ground + storm.cloudHeight, strikeAt.z}, true);
			}
		}
	}
	storm.flash = lightning::Advance(storm.flash, k_TurnDuration);
	return true;
}

// A climate's turn: its temperature, its storms drifting and clearing, and once a day its rain and wind
void WeatherSystem::ProcessClimate(entt::entity entity, bool newDay)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& climate = registry.Get<Climate>(entity);
	const auto& info = GetInfo(climate);

	if (_climateSystemEnabled)
	{
		ProcessTemperature(climate);
	}

	// A storm that ended goes off the list, and the game then starts the walk again at the second storm of the list
	const auto alive = [&registry](entt::entity entity) {
		const auto* storm = registry.Valid(entity) ? registry.TryGet<Storm>(entity) : nullptr;
		return storm != nullptr && !storm->dead;
	};
	const auto visit = [&](entt::entity entity) {
		auto* storm = &registry.Get<Storm>(entity);

		// Storms drift with the wind where they are, which includes their own
		const auto wind = GetWeather(storm->position);
		storm->position.x += static_cast<float>(wind.windX) * k_StormDrift;
		storm->position.z += static_cast<float>(wind.windZ) * k_StormDrift;

		if (newDay)
		{
			// A storm leaving its climate, or (for the global climate) entering any climate, starts to clear and the
			// climate wants a new one
			const auto clearing = storm->lastsFor - (storm->fadeTime + storm->fadeTime);
			bool leave = false;
			if (!climate.global)
			{
				leave = Distance(CellCentre(climate), storm->position) > climate.outerRadius;
			}
			else
			{
				registry.Each<const Climate>([&leave, storm](entt::entity, const Climate& other) {
					leave = leave || Distance(CellCentre(other), storm->position) < other.outerRadius;
				});
			}
			if (leave && storm->age < clearing)
			{
				storm->age = clearing;
				climate.rainDesire = 1.0f;
			}

			// Out of raining days
			if (RainMax(info, _season) < climate_rules::RainedFor(climate.rainingDays) && storm->age < clearing)
			{
				storm->age = clearing;
			}
		}
	};
	if (climate_rules::WalkClimateStorms(climate.storms, alive, visit))
	{
		climate.raining = false;
	}

	if (newDay && _climateSystemEnabled)
	{
		ProcessRain(climate);
		ProcessWind(climate);
		if (climate.rainDesire == 1.0f && _stormCreationEnabled)
		{
			CreateStorm(entity);
		}
	}
}

// The temperature steps towards the time of day's
void WeatherSystem::ProcessTemperature(Climate& climate) const
{
	const auto& info = GetInfo(climate);
	const auto& sky = Locator::skyClockSystem::value();
	const auto hour = RelativeHour(static_cast<float>(x87::ToInteger(sky.GetTime())), sky.GetDayNightTimes());
	const auto hourFactor = k_TemperatureByHour.at(std::clamp(x87::ToInteger(hour), 0, 23));
	const auto monthFactor = k_TemperatureByMonth.at(GetMonth(_turn));
	const auto minimum = TempMin(info, _season);
	const auto target = climate_rules::TargetTemperature(minimum, TempMax(info, _season), hourFactor, monthFactor);
	climate.targetTemperature = target;

	// The original game always moves by the full step and does not stop at the target. Thus the temperature goes
	// back and forth across the target ten times a second. That is a bug of the original game (see the list of its
	// bugs), so here the temperature stops at the target when the target is one step or less away.
	const auto step = static_cast<float>(std::abs(x87::ToInteger(target))) * k_TemperatureStep;
	if (std::abs(target - climate.temperature) <= step)
	{
		climate.temperature = target;
	}
	else
	{
		climate.temperature += climate.temperature < target ? step : -step;
	}
}

// Once a game day
void WeatherSystem::ProcessRain(Climate& climate)
{
	if (climate.raining)
	{
		++climate.rainingDays;
		return;
	}

	++climate.dryDays;
	climate.rainingDays = std::max(climate.rainingDays - 1, 0);

	// The monthly and hourly terms come from a table of rain figures that the game never loads, so they are 0
	const auto& info = GetInfo(climate);
	const auto fromMin = RandomFloat(x87::Mul(RainMin(info, _season), k_RainDesireRandom));
	const auto fromMax = RandomFloat(x87::Mul(RainMax(info, _season), k_RainDesireRandom));
	// The game adds the two draws first, then the desire
	climate.rainDesire = std::min((fromMax + fromMin) + climate.rainDesire, 1.0f);
}

// The wind, between the season's extremes by how close the climate is to rain
void WeatherSystem::ProcessWind(Climate& climate) const
{
	const auto& info = GetInfo(climate);
	const auto wind =
	    climate_rules::Wind(WindMin(info, _season), WindMax(info, _season), climate.windAngle, climate.rainDesire);
	climate.windX = wind.x;
	climate.windZ = wind.y;
}

// A cell for a new storm: near the middle of a local climate, anywhere for the global one
glm::ivec2 WeatherSystem::FindWhereToCreateStorm(const Climate& climate)
{
	auto& island = Locator::terrainSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	glm::ivec2 cell {0, 0};
	for (int tries = 0; tries < k_StormPlacementTries; ++tries)
	{
		bool searching = true;
		if (!climate.global)
		{
			const auto angle = RandomFloat(2.0f * std::numbers::pi_v<float>);
			const auto random = RandomFloat(1.0f);
			const auto distance = random * random * climate.innerRadius * 0.1f;
			const auto near = climate_rules::CellNearMiddle(angle, distance, map_coords::CellOf(climate.centre.x),
			                                                map_coords::CellOf(climate.centre.z));
			cell = {static_cast<int16_t>(near.x), static_cast<int16_t>(near.y)};
		}
		else
		{
			auto& random = Locator::gameRandom::value();
			cell.x = static_cast<int16_t>(random.GameRand(static_cast<uint32_t>(LandIslandInterface::k_MapCellsPerSide)));
			cell.y = static_cast<int16_t>(random.GameRand(static_cast<uint32_t>(LandIslandInterface::k_MapCellsPerSide)));

			// The global climate keeps the spot when the middle of a climate is within its reach. Its own middle always
			// is, so the spot of a global storm does not get the water test.
			const glm::vec3 point {static_cast<float>(cell.x) * 10.0f, 0.0f, static_cast<float>(cell.y) * 10.0f};
			registry.Each<const Climate>([&searching, &point, &climate](const Climate& other) {
				searching = searching && !(Distance(point, ExactCentre(other)) < climate.outerRadius);
			});
		}
		if (!searching)
		{
			break;
		}

		// The game's water test reads the cell's water bit, which is never 1: only points off the island retry
		if (cell.x >= 0 && cell.y >= 0 && cell.x < 512 && cell.y < 512 &&
		    island.FindCell({static_cast<uint16_t>(cell.x), static_cast<uint16_t>(cell.y)}) != nullptr)
		{
			break;
		}
	}
	return cell;
}

// A new storm, if the climate still has rain left and room for another
void WeatherSystem::CreateStorm(entt::entity climateEntity)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& climate = registry.Get<Climate>(climateEntity);
	const auto& info = GetInfo(climate);
	const auto rainMin = RainMin(info, _season);
	const auto rainMax = RainMax(info, _season);
	const auto rainedFor = climate_rules::RainedFor(climate.rainingDays);

	const auto resetDesire = [&climate] {
		climate.rainDesire = 0.0f;
		climate.dryDays = 0;
	};
	if (!(rainMax > rainedFor))
	{
		resetDesire();
		return;
	}
	if (climate.storms.size() >= climate.maxStorms)
	{
		return;
	}

	const auto cell = FindWhereToCreateStorm(climate);
	uint32_t radius;
	if (!climate.global)
	{
		radius = climate_rules::LocalStormRadius(cell, climate.centre);
	}
	else
	{
		radius = Locator::gameRandom::value().GameRand(k_GlobalStormRadiusRange);
	}
	radius = std::clamp(radius, k_MinStormRadius, k_MaxStormRadius);

	auto lastsFor = rainMax * 10.0f * 10.0f;
	if (!(rainMin < rainedFor))
	{
		lastsFor = (rainMax * 100.0f - static_cast<float>(climate.rainingDays)) * 10.0f;
	}
	lastsFor = std::max(lastsFor, k_MinStormLife);

	const auto temperature = static_cast<int8_t>(x87::ToInteger(climate.temperature));
	auto cloud = climate_rules::StormCloud(temperature);
	// Hot or overcast storms bring lightning
	glm::vec2 thunderWait {0.0f};
	glm::vec2 boltWait {0.0f};
	if (temperature > 30 || climate.stormOvercast != 0)
	{
		cloud = static_cast<float>(climate.stormOvercast);
		thunderWait = {climate.stormLightning[1], climate.stormLightning[2]};
		boltWait = {climate.stormLightning[3], climate.stormLightning[4]};
	}

	WeatherInfo effect;
	effect.temperature = temperature;
	effect.overcast = climate_rules::Percent(cloud);
	if (temperature < 0)
	{
		effect.snow = 100;
		effect.rain = 0;
	}
	else
	{
		// Cold storms snow: the snow share falls away above freezing
		effect.snow = climate_rules::StormSnow(temperature);
		effect.rain = static_cast<int8_t>(100 - effect.snow);
	}
	effect.windX = static_cast<int8_t>(x87::ToInteger(climate.windX));
	effect.windZ = static_cast<int8_t>(x87::ToInteger(climate.windZ));

	if (lastsFor > 0.0f)
	{
		if (lastsFor < k_ShortStormLife)
		{
			lastsFor = k_MinStormLife;
		}

		const glm::vec3 position {cell.x * 10.0f, k_StormHeight, cell.y * 10.0f};
		const auto stormEntity = registry.Create();
		auto& storm = registry.Assign<Storm>(stormEntity);
		storm.position = position;
		storm.destination = position;
		storm.currentPosition = position;
		storm.speed = 1.0f;
		storm.arrived = true;
		storm.innerRadius = static_cast<float>(radius);
		storm.outerRadius = static_cast<float>(x87::ToInteger(static_cast<double>(radius) * k_StormOuterRadius));
		storm.fadeTime = k_StormFadeTime;
		storm.lastsFor = lastsFor;
		storm.strength = 1.0f;
		storm.cloudHeight = climate.stormCloudHeight;
		// Its clouds are as dark as it is cloudy
		storm.cloudShade = cloud;
		storm.rainSpeed = climate.stormSpeed;
		storm.effect = effect;
		storm.thunderWait = thunderWait;
		storm.boltWait = boltWait;
		storm.climate = climateEntity;
		storm.serial = _nextStormSerial++;

		climate.storms.insert(climate.storms.begin(), stormEntity);
		climate.raining = true;
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"),
		                    "Climate {} formed a storm at ({}, {}): radius {}, {}s, rain {} snow {} wind ({}, {})",
		                    climate.index, position.x, position.z, storm.outerRadius, lastsFor, effect.rain, effect.snow,
		                    effect.windX, effect.windZ);
	}
	resetDesire();
}

void WeatherSystem::ForceStorm(const ForcedStorm& forced)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The storm forced before clears as the new one comes in
	if (_forcedStorm != entt::null && registry.Valid(_forcedStorm))
	{
		EndStorm(_forcedStorm);
	}

	// Over the middle of the land, reaching every corner of it at full strength
	const auto extent = Locator::terrainSystem::value().GetExtent();
	const auto middle = (extent.minimum + extent.maximum) * 0.5f;
	const auto reach = glm::length(extent.maximum - extent.minimum) * 0.5f;
	const glm::vec3 position {middle.x, k_StormHeight, middle.y};

	auto cloudHeight = forced.cloudHeight;
	auto rainSpeed = forced.rainSpeed;
	if (cloudHeight <= 0.0f || rainSpeed <= 0.0f)
	{
		const auto& climate = registry.Get<const Climate>(GetGlobalClimate());
		cloudHeight = cloudHeight > 0.0f ? cloudHeight : climate.stormCloudHeight;
		rainSpeed = rainSpeed > 0.0f ? rainSpeed : climate.stormSpeed;
	}

	_forcedStorm = registry.Create();
	auto& storm = registry.Assign<Storm>(_forcedStorm);
	storm.position = position;
	storm.destination = position;
	storm.currentPosition = position;
	storm.speed = 0.0f;
	storm.arrived = true;
	storm.innerRadius = reach;
	storm.outerRadius = static_cast<float>(reach * k_StormOuterRadius);
	storm.fadeTime = std::max(forced.fadeSeconds, k_TurnDuration);
	storm.lastsFor = std::max(forced.seconds, 2.0f * storm.fadeTime);
	storm.strength = 1.0f;
	storm.cloudHeight = cloudHeight;
	storm.cloudCount = forced.cloudCount;
	storm.rainSpeed = rainSpeed;
	storm.effect = forced.effect;
	storm.thunderWait = forced.thunderWait;
	storm.boltWait = forced.boltWait;
	storm.strikesNearCamera = true;
	storm.climate = entt::null;
	storm.serial = _nextStormSerial++;
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Forced a storm over the island: {}s, rain {} snow {} cloud {} wind ({}, {})",
	                   storm.lastsFor, forced.effect.rain, forced.effect.snow, forced.effect.overcast, forced.effect.windX,
	                   forced.effect.windZ);
}

entt::entity WeatherSystem::AddMiracleStorm(const MiracleStorm& miracle)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	// It lasts as long as its miracle, which takes it away
	auto& storm = registry.Assign<Storm>(entity, script_weather::StormOfAMiracle(miracle.innerRadius, miracle.outerRadius,
	                                                                             std::max(miracle.fadeSeconds, k_TurnDuration),
	                                                                             miracle.cloudHeight, miracle.effect));
	// The miracle puts it under its clouds in the same step
	script_weather::MoveStormOfAMiracle(storm, miracle.centre);
	storm.serial = _nextStormSerial++;
	return entity;
}

bool WeatherSystem::MoveMiracleStorm(entt::entity entity, glm::vec3 centre)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* storm = registry.Valid(entity) ? registry.TryGet<Storm>(entity) : nullptr;
	if (storm == nullptr || storm->dead)
	{
		return false;
	}
	// The storm goes from the new point at its next step
	script_weather::MoveStormOfAMiracle(*storm, centre);
	return true;
}

// A storm ends. The cells that the turn works out from now do not get its weather. A cell that the turn worked out
// before keeps the weather of the storm until the next turn.
void WeatherSystem::KillStorm(Storm& storm)
{
	if (storm.dead)
	{
		return;
	}
	storm.dead = true;
	std::erase_if(_activeStorms, [serial = storm.serial](const Storm& active) { return active.serial == serial; });
}

void WeatherSystem::KillStormsInArea(glm::vec3 position, float radius)
{
	Locator::entitiesRegistry::value().Each<Storm>([this, position, radius](entt::entity, Storm& storm) {
		if (script_weather::InKillArea(storm.currentPosition, storm.outerRadius, position, radius))
		{
			KillStorm(storm);
		}
	});
}

void WeatherSystem::RemoveMiracleStorm(entt::entity entity)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* storm = registry.Valid(entity) ? registry.TryGet<Storm>(entity) : nullptr;
	if (storm == nullptr)
	{
		return;
	}
	// The miracle ends its storm, as a script ends a storm
	KillStorm(*storm);
}

entt::entity WeatherSystem::CreateWeatherThing(const ScriptStorm& script)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto stormEntity = registry.Create();
	auto& storm = registry.Assign<Storm>(stormEntity);
	storm.position = script.centre;
	storm.destination = script.centre;
	storm.currentPosition = script.centre;
	storm.speed = 1.0f;
	storm.arrived = true;
	storm.innerRadius = script.innerRadius;
	storm.outerRadius = script.outerRadius;
	storm.fadeTime = script.fadeSeconds;
	storm.lastsFor = script.lastsFor;
	storm.strength = script.strength;
	storm.cloudHeight = script.cloudHeight;
	storm.rainSpeed = script.rainSpeed;
	storm.effect = script.effect;
	storm.climate = entt::null;
	storm.serial = _nextStormSerial++;

	// Until its first turn, the weather thing has the map position 0, 0. A script finds it at the corner of the map.
	const auto entity = registry.Create();
	registry.Assign<Transform>(entity, WeatherThingPlace({}), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<WeatherThing>(entity, WeatherThing {.storm = stormEntity, .lastStorm = storm});
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "A script made a weather thing at ({}, {}): rain {} snow {} cloud {}",
	                    script.centre.x, script.centre.z, script.effect.rain, script.effect.snow, script.effect.overcast);
	return entity;
}

bool WeatherSystem::ChangeWeatherThing(entt::entity thing, const std::function<void(Storm&)>& change)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* weatherThing = registry.Valid(thing) ? registry.TryGet<WeatherThing>(thing) : nullptr;
	if (weatherThing == nullptr)
	{
		return false;
	}
	// A storm that ended in this turn stays with the weather thing until the weather things take their turn. A change
	// before then goes to the storm that ended, and the storm does not come back.
	auto* storm = registry.Valid(weatherThing->storm) ? registry.TryGet<Storm>(weatherThing->storm) : nullptr;
	if (storm == nullptr)
	{
		// The weather thing has no storm: a new storm comes from the settings of the last storm. It stands still at
		// the place of the last storm, at the speed of a new weather thing.
		const auto stormEntity = registry.Create();
		storm = &registry.Assign<Storm>(stormEntity, script_weather::StormFromSettings(weatherThing->lastStorm));
		storm->serial = _nextStormSerial++;
		weatherThing->storm = stormEntity;
	}
	change(*storm);
	auto& random = Locator::gameRandom::value();
	script_weather::DrawLightningWaits(*storm, [&random](float range) { return random.GameFloatRand(range); });
	weatherThing->lastStorm = *storm;
	return true;
}

bool WeatherSystem::MoveWeatherThing(entt::entity thing, glm::vec3 destination)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* weatherThing = registry.Valid(thing) ? registry.TryGet<WeatherThing>(thing) : nullptr;
	if (weatherThing == nullptr)
	{
		return false;
	}
	// A storm that ended in this turn also takes the destination, as it moves on until it goes
	if (auto* storm = registry.Valid(weatherThing->storm) ? registry.TryGet<Storm>(weatherThing->storm) : nullptr;
	    storm != nullptr)
	{
		storm->destination = destination;
	}
	return true;
}

bool WeatherSystem::SetWeatherThingSpeed(entt::entity thing, float speed)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* weatherThing = registry.Valid(thing) ? registry.TryGet<WeatherThing>(thing) : nullptr;
	if (weatherThing == nullptr)
	{
		return false;
	}
	// A storm that ended in this turn also takes the speed, as it moves on until it goes
	if (auto* storm = registry.Valid(weatherThing->storm) ? registry.TryGet<Storm>(weatherThing->storm) : nullptr;
	    storm != nullptr)
	{
		storm->speed = speed;
	}
	return true;
}

std::optional<float> WeatherSystem::WeatherThingSpeed(entt::entity thing) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* weatherThing = registry.Valid(thing) ? registry.TryGet<const WeatherThing>(thing) : nullptr;
	if (weatherThing == nullptr)
	{
		return std::nullopt;
	}
	const auto* storm = registry.Valid(weatherThing->storm) ? registry.TryGet<const Storm>(weatherThing->storm) : nullptr;
	return script_weather::ThingSpeed(storm);
}

void WeatherSystem::EndWeatherThing(entt::entity thing)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto* weatherThing = registry.Valid(thing) ? registry.TryGet<const WeatherThing>(thing) : nullptr;
	if (weatherThing == nullptr)
	{
		return;
	}
	if (auto* storm = registry.Valid(weatherThing->storm) ? registry.TryGet<Storm>(weatherThing->storm) : nullptr;
	    storm != nullptr)
	{
		KillStorm(*storm);
	}
}

bool WeatherSystem::SetWeatherThingAffectedByWind(entt::entity thing, bool affected)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto* weatherThing = registry.Valid(thing) ? registry.TryGet<WeatherThing>(thing) : nullptr;
	if (weatherThing == nullptr)
	{
		return false;
	}
	// The wind blows its storm along each turn while this is set
	weatherThing->affectedByWind = affected;
	return true;
}

bool WeatherSystem::StormLives(entt::entity entity) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(entity))
	{
		return false;
	}
	const auto* storm = registry.TryGet<const Storm>(entity);
	return storm != nullptr && !storm->dead;
}

entt::entity WeatherSystem::AddStandingStorm(const script_weather::LandStorm& land)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto entity = registry.Create();
	auto& storm = registry.Assign<Storm>(entity);
	storm.position = land.position;
	storm.currentPosition = land.position;
	storm.destination = land.position;
	storm.speed = 0.0f;
	storm.arrived = true;
	storm.age = land.age;
	storm.innerRadius = land.innerRadius;
	storm.outerRadius = land.outerRadius;
	storm.fadeTime = land.fadeSeconds;
	storm.lastsFor = land.lastsFor;
	storm.strength = land.strength;
	storm.cloudHeight = land.cloudHeight;
	storm.cloudCount = land.cloudCount;
	storm.cloudShade = land.cloudShade;
	storm.rainSpeed = land.rainSpeed;
	storm.effect = land.effect;
	storm.thunderWait = land.thunderWait;
	storm.boltWait = land.boltWait;
	storm.climate = entt::null;
	storm.serial = _nextStormSerial++;
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "A standing storm at ({}, {}): radius {}, {}s", land.position.x, land.position.z,
	                    land.outerRadius, land.lastsFor);
	return entity;
}

void WeatherSystem::SetBackgroundWeather(const components::WeatherInfo& weather)
{
	// The cells of the atmosphere that the game worked out in this turn keep the old background weather. The next turn
	// makes all the cells stale, thus the change shows everywhere from the next turn.
	_background = weather;
}

void WeatherSystem::EndStorm(entt::entity entity)
{
	auto* storm = Locator::entitiesRegistry::value().TryGet<Storm>(entity);
	if (storm == nullptr || storm->dead || storm->fadeTime <= 0.0f)
	{
		return;
	}
	// Past its fading in, with as much of its fading out left as its strength now: it clears smoothly from here
	const auto fade = std::clamp(storm->currentStrength / storm->strength, 0.0f, 1.0f);
	storm->age = std::max(storm->age, storm->fadeTime);
	storm->lastsFor = std::min(storm->lastsFor, storm->age + (fade * storm->fadeTime));
}

void WeatherSystem::ClearStorms()
{
	std::vector<entt::entity> storms;
	Locator::entitiesRegistry::value().Each<const Storm>(
	    [&storms](entt::entity entity, const Storm&) { storms.push_back(entity); });
	for (const auto entity : storms)
	{
		EndStorm(entity);
	}
}

void WeatherSystem::StrikeLightning(bool bolt)
{
	Locator::entitiesRegistry::value().Each<Storm>([bolt](entt::entity, Storm& storm) {
		if (bolt && storm.boltWait.y != 0.0f)
		{
			storm.boltTimer = 0.0f;
		}
		if (!bolt && storm.thunderWait.y != 0.0f)
		{
			storm.thunderTimer = 0.0f;
		}
	});
}

void WeatherSystem::ComputeCell(WeatherInfo& cell, int x, int z)
{
	// The background weather, then every live storm, newest first
	cell = _background;
	const glm::vec3 point {static_cast<float>(x) * k_CellSize, 0.0f, static_cast<float>(z) * k_CellSize};
	for (const auto& storm : _activeStorms)
	{
		ApplyStorm(storm, point, cell);
	}
	// The snow lying there, as half of its depth
	if (Locator::snowSystem::has_value())
	{
		cell.snowCover = storm_fade::SnowCover(Locator::snowSystem::value().GetDepth({point.x, point.z}));
	}
	cell.stamp = _stamp;
}

const WeatherInfo& WeatherSystem::GetCell(int x, int z)
{
	// Each place off the land has the background weather
	if (x < 0 || z < 0 || x >= k_GridSize || z >= k_GridSize)
	{
		return _background;
	}
	auto& cell = _grid[(z * k_GridSize) + x];
	if (cell.stamp != _stamp)
	{
		ComputeCell(cell, x, z);
	}
	return cell;
}

// The weather of the atmosphere's cell at a point
WeatherInfo WeatherSystem::GetWeather(const glm::vec3& position)
{
	auto info = GetCell(x87::ToInteger(position.x * 0.025f), x87::ToInteger(position.z * 0.025f));
	if (position.y > k_LowAltitude)
	{
		info.temperature =
		    position.y > k_HighAltitude
		        ? static_cast<int8_t>(info.temperature - k_HighAltitudeCooling)
		        : static_cast<int8_t>(info.temperature + x87::ToInteger((position.y - k_LowAltitude) * k_TemperatureLapse));
	}
	return info;
}

// The weather at a point, blended between the four nearest cells
uint8_t WeatherSystem::GetLightningFlash(const glm::vec3& camera) const
{
	// The nearest storm along the ground, among those still alive; the camera is inside when within the middle of the
	// storm's radii of a storm nearer than any before
	const lightning::Flash* nearest = nullptr;
	float nearestDistance = 0.0f;
	bool inside = false;
	Locator::entitiesRegistry::value().Each<const Storm>([&](const Storm& storm) {
		if (storm.dead)
		{
			return;
		}
		const auto offset = glm::vec2(storm.position.x - camera.x, storm.position.z - camera.z);
		const float distance = glm::dot(offset, offset);
		if (nearest != nullptr && !(distance < nearestDistance))
		{
			return;
		}
		nearestDistance = distance;
		const float radius = (storm.outerRadius + storm.innerRadius) * 0.5f;
		if (distance < radius * radius)
		{
			inside = true;
		}
		nearest = &storm.flash;
	});
	if (nearest == nullptr || !inside)
	{
		return 0;
	}
	return lightning::LandLightFlash(lightning::Brightness(*nearest));
}

float WeatherSystem::GetOvercast(const glm::vec3& position)
{
	return static_cast<float>(GetWeatherSmooth(position).overcast) * 0.01f;
}

WeatherInfo WeatherSystem::GetWeatherSmooth(const glm::vec3& position)
{
	const auto fx = position.x * 0.025f;
	const auto fz = position.z * 0.025f;
	const auto x = x87::ToInteger(fx);
	const auto z = x87::ToInteger(fz);
	const auto& c00 = GetCell(x, z);
	const auto& c10 = GetCell(x + 1, z);
	const auto& c01 = GetCell(x, z + 1);
	const auto& c11 = GetCell(x + 1, z + 1);

	const auto wx = x87::ToInteger((fx - static_cast<float>(x)) * k_EffectScale);
	const auto wz = x87::ToInteger((fz - static_cast<float>(z)) * k_EffectScale);
	auto info = Lerp(Lerp(c00, c10, wx), Lerp(c01, c11, wx), wz);
	info.stamp = c00.stamp;

	// High above the ground the weather gives way to the background weather
	if (position.y > k_HighAltitude)
	{
		const auto weight = std::min(x87::ToInteger((position.y - k_HighAltitude) * k_HighAltitudeBlend), 256);
		const auto temperature = info.temperature;
		info = Lerp(info, _background, weight);
		info.stamp = c00.stamp;
		info.temperature = static_cast<int8_t>(LerpByte(temperature, _background.temperature, weight) - k_HighAltitudeCooling);
	}
	else if (position.y > k_LowAltitude)
	{
		info.temperature =
		    static_cast<int8_t>(info.temperature + x87::ToInteger((position.y - k_LowAltitude) * k_TemperatureLapse));
	}
	return info;
}

} // namespace openblack::ecs::systems
