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

#include <functional>
#include <optional>
#include <span>

#include <entt/entity/fwd.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "ECS/Components/Weather.h"
#include "ECS/ScriptWeatherRules.h"
#include "ECS/Systems/SavedStateInterface.h"

namespace openblack::ecs::systems
{

/// A storm laid over the whole island from the debug tools
struct ForcedStorm
{
	/// What it brings: the temperature it pulls towards, and the rain, snow, cloud and wind it adds, in percent
	components::WeatherInfo effect;
	/// How long it lasts, and how long it takes to come in and to clear, in seconds
	float seconds {600.0f};
	float fadeSeconds {5.0f};
	/// The least and most seconds between its flashes of lightning with thunder, and between those with a bolt; none
	/// for a most of 0
	glm::vec2 thunderWait {0.0f};
	glm::vec2 boltWait {0.0f};
	/// How high its clouds are and how fast its rain falls; the global climate's when 0
	float cloudHeight {0.0f};
	float rainSpeed {0.0f};
	/// How many clouds it draws. A storm with no clouds also casts no shadow.
	int32_t cloudCount {8};
};

/// A storm a miracle lays over the land around a point. It comes in over its fading time, then stays at full strength
/// until the miracle takes it away. It has no lightning of its own. Each step, the miracle moves it under its clouds.
struct MiracleStorm
{
	glm::vec3 centre {0.0f};
	float innerRadius {0.0f};
	float outerRadius {0.0f};
	float fadeSeconds {0.0f};
	float cloudHeight {0.0f};
	/// What it brings: the temperature it pulls towards, and the rain, snow, cloud and wind it adds, in percent
	components::WeatherInfo effect;
};

/// A storm a script lays over the land where it makes a weather thing. Like the climates' storms it fades in and out
/// over its fading time and ends once its life is over, but it stands where it was made and has no lightning.
struct ScriptStorm
{
	glm::vec3 centre {0.0f};
	float innerRadius {0.0f};
	float outerRadius {0.0f};
	float fadeSeconds {0.0f};
	float lastsFor {0.0f};
	float strength {0.0f};
	float cloudHeight {0.0f};
	float rainSpeed {0.0f};
	/// What it brings: the temperature it pulls towards, and the rain, snow, cloud and wind it adds, in percent
	components::WeatherInfo effect;
};

/// The island's weather: climates breed storms that drift with the wind and bring rain, snow and wind
class WeatherSystemInterface: public SavedStateInterface
{
public:
	~WeatherSystemInterface() override = default;

	/// Removes every climate and storm, ready for a new island
	virtual void Reset() = 0;

	// Land script commands (CREATE_WEATHER_CLIMATE*). Index 0 is the global climate. A climate keeps the exact map
	// position that the script gives as its middle. A new global climate removes the old one. A new local climate
	// stays next to an old one with the same index, and the commands that name the index change the newest one.
	virtual void CreateClimate(int32_t index, uint32_t info, const map_coords::MapCoords& centre, float radius1,
	                           float radius2) = 0;
	virtual void SetClimateRain(int32_t index, float desire, int32_t dryDays, int32_t rainingDays, int32_t raining) = 0;
	virtual void SetClimateTemperature(int32_t index, float temperature, float targetTemperature) = 0;
	virtual void SetClimateWind(int32_t index, float windX, float windZ, float angle) = 0;
	/// A storm a land's setup script places in one of its climates (CREATE_WEATHER_STORM). It counts among that climate's
	/// storms, beyond its usual limit; nothing happens without such a climate.
	virtual void AddLandStorm(int32_t climateIndex, const script_weather::LandStorm& storm) = 0;

	// Game script commands
	virtual void SetClimateSystemEnabled(bool enabled) = 0;
	virtual void SetStormCreationEnabled(bool enabled) = 0;
	[[nodiscard]] virtual bool IsClimateSystemEnabled() const = 0;
	[[nodiscard]] virtual bool IsStormCreationEnabled() const = 0;
	/// While it is on, the state saves and loads in the form of a saved game. The game keeps the two switches of the
	/// scripts in no save, and the clear of the land before a load sets them on. Thus a saved game keeps them on, and its
	/// load sets them on. A world state keeps them as they are.
	virtual void SetSavedGameForm(bool /*on*/) {}

	// Debug tools
	/// Lays a storm over the whole island, in place of any forced before it
	virtual void ForceStorm(const ForcedStorm& storm) = 0;
	/// A storm clears from the strength it has now over its fading time, as though at the end of its life
	virtual void EndStorm(entt::entity storm) = 0;
	/// Whether a storm still lives
	[[nodiscard]] virtual bool StormLives(entt::entity /*storm*/) const { return false; }
	/// Makes a storm that stands where it is made, at full strength after its fading time, and belongs to no climate.
	/// The real-world weather makes one.
	virtual entt::entity AddStandingStorm(const script_weather::LandStorm& /*storm*/) { return entt::null; }
	/// The background weather: the weather of each place before the storms add to it, and of each place off the land.
	/// It is calm air unless the real-world weather changes it.
	virtual void SetBackgroundWeather(const components::WeatherInfo& /*weather*/) {}
	[[nodiscard]] virtual components::WeatherInfo GetBackgroundWeather() const { return {}; }
	/// The ambient wind: the direction of the background weather's wind along the ground, one unit long, or calm.
	/// The start of each turn sets it from the background weather (see ambient_wind). The sea's texture drifts with it.
	[[nodiscard]] virtual glm::vec2 GetAmbientWind() const { return {}; }
	/// Every storm clears
	virtual void ClearStorms() = 0;
	/// Every storm with lightning flashes on its next turn, with a bolt or with thunder
	virtual void StrikeLightning(bool bolt) = 0;

	// Scripts
	/// Every storm whose middle is nearer a point across the land than the radius and its own outer radius ends at once.
	/// The cells that the turn works out from now do not get the weather of a storm that ended.
	virtual void KillStormsInArea(glm::vec3 position, float radius) = 0;

	// Miracles
	/// A miracle's storm is laid over the land
	virtual entt::entity AddMiracleStorm(const MiracleStorm& storm) = 0;
	/// The miracle's storm moved; false once the storm has ended, which a script can do
	virtual bool MoveMiracleStorm(entt::entity storm, glm::vec3 centre) = 0;
	/// The miracle's storm ends at once, as a storm that a script ends
	virtual void RemoveMiracleStorm(entt::entity storm) = 0;

	// Scripts' weather things
	/// A weather thing a script makes at a point, with the storm it brings there: the thing, which stands on the land
	/// under its storm each turn and goes once the storm has ended, unless a script still holds it
	virtual entt::entity CreateWeatherThing(const ScriptStorm& storm) = 0;
	/// A script changes the storm a weather thing brought: the change is made to the storm as it is, keeping its age, or to
	/// the storm as it last was, brought back new, once it has ended. Its waits to its next lightning are drawn afresh.
	/// False when the thing is not a weather thing.
	virtual bool ChangeWeatherThing(entt::entity thing, const std::function<void(components::Storm&)>& change) = 0;
	/// Whether the wind blows a weather thing's storm along. False when the thing is not a weather thing.
	virtual bool SetWeatherThingAffectedByWind(entt::entity thing, bool affected) = 0;
	/// A weather thing's storm sets off for a place, at its speed; false for a thing that is no weather thing. A storm that
	/// ended in this turn also takes the place. A thing that lost its storm takes no notice.
	virtual bool MoveWeatherThing(entt::entity thing, glm::vec3 destination) = 0;
	/// How fast a weather thing's storm travels to where it is going, metres a second; false for a thing that is no
	/// weather thing. A storm that ended in this turn also takes the speed. A thing that lost its storm takes no notice.
	virtual bool SetWeatherThingSpeed(entt::entity thing, float speed) = 0;
	/// The speed that a script reads of a weather thing, metres a second: the speed of its storm, or 0 once the thing has
	/// lost its storm. None for a thing that is no weather thing.
	[[nodiscard]] virtual std::optional<float> WeatherThingSpeed(entt::entity thing) const = 0;
	/// A weather thing goes: its storm ends at once. A thing that is no weather thing does not change.
	virtual void EndWeatherThing(entt::entity thing) = 0;

	/// At the start of a game turn: the storms move on, then every cell of the atmosphere is stale. Then the ambient wind
	/// follows the background weather.
	virtual void ProcessStorms(uint32_t turn) = 0;
	/// Later in the turn, after the time of day: the weather things follow their storms
	virtual void ProcessWeatherThings() = 0;
	/// Later in the turn, after the weather things: every climate takes its turn, and a new day can change the season
	virtual void ProcessClimates(uint32_t turn) = 0;
	/// The storms alive after the last turn, newest first
	[[nodiscard]] virtual std::span<const components::Storm> GetActiveStorms() const = 0;
	/// The storms that took a full step in the last turn, newest first. A storm that a script or a miracle ended takes
	/// full steps for two more turns, thus it also lays snow in these turns.
	[[nodiscard]] virtual std::span<const components::Storm> GetSteppedStorms() const = 0;

	/// Weather in the atmosphere cell containing a point
	[[nodiscard]] virtual components::WeatherInfo GetWeather(const glm::vec3& position) = 0;
	/// Weather interpolated between the four nearest cells, as heard and seen at the camera. High above the
	/// ground it blends back towards calm air.
	[[nodiscard]] virtual components::WeatherInfo GetWeatherSmooth(const glm::vec3& position) = 0;
	/// The weather of the air at a point (one cell, or blended when smooth), plus the temperature and wind of the
	/// climates there. The creature feels this temperature, and the smoke and the particles drift with this wind.
	[[nodiscard]] virtual components::WeatherInfo GetClimateWeather(const glm::vec3& position, bool smooth)
	{
		return smooth ? GetWeatherSmooth(position) : GetWeather(position);
	}
	/// The cloud cover seen from a point, 0 for a clear sky and 1 for a full one, a little over in a storm
	[[nodiscard]] virtual float GetOvercast(const glm::vec3& position) = 0;
	/// How brightly lightning lights the land at the camera, 0 to 255: the last flash of the nearest storm, while the
	/// camera is inside a storm
	[[nodiscard]] virtual uint8_t GetLightningFlash(const glm::vec3& camera) const = 0;

	// Calendar the climates follow: a game year lasts 36000 turns from 5 May 1998
	[[nodiscard]] virtual float GetDaysFromStart(uint32_t turn) const = 0;
	/// 0 spring, 1 summer, 2 autumn, 3 winter
	[[nodiscard]] virtual uint32_t GetSeason(uint32_t turn) const = 0;
};

} // namespace openblack::ecs::systems
