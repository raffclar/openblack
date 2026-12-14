/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <entt/entity/entity.hpp>

#include "ECS/AmbientWind.h"
#include "ECS/ClimateRules.h"
#include "ECS/ScriptWeatherRules.h"
#include "ECS/Systems/WeatherSystemInterface.h"

#ifndef LOCATOR_IMPLEMENTATIONS
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace openblack
{
struct GClimateInfo;
}

namespace openblack::ecs::systems
{

/// Port of Black & White's climate and atmosphere simulation.
///
/// Once a game day each climate's desire to rain grows at random; when it reaches 1 the climate creates a storm at a
/// random point in its area. Storms drift with the wind, fade in, last a while and fade out. The atmosphere is a grid
/// of 128x128 cells of 40 units whose weather is calm air plus every storm overlapping the cell.
class WeatherSystem final: public WeatherSystemInterface
{
public:
	WeatherSystem();

	void Reset() override;
	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;

	void CreateClimate(int32_t index, uint32_t info, const map_coords::MapCoords& centre, float radius1,
	                   float radius2) override;
	void SetClimateRain(int32_t index, float desire, int32_t dryDays, int32_t rainingDays, int32_t raining) override;
	void SetClimateTemperature(int32_t index, float temperature, float targetTemperature) override;
	void SetClimateWind(int32_t index, float windX, float windZ, float angle) override;
	void AddLandStorm(int32_t climateIndex, const script_weather::LandStorm& land) override;
	void SetClimateSystemEnabled(bool enabled) override { _climateSystemEnabled = enabled; }
	void SetStormCreationEnabled(bool enabled) override { _stormCreationEnabled = enabled; }
	[[nodiscard]] bool IsClimateSystemEnabled() const override { return _climateSystemEnabled; }
	[[nodiscard]] bool IsStormCreationEnabled() const override { return _stormCreationEnabled; }
	void SetSavedGameForm(bool on) override { _savedGameForm = on; }

	void ForceStorm(const ForcedStorm& forced) override;
	void EndStorm(entt::entity entity) override;
	[[nodiscard]] bool StormLives(entt::entity entity) const override;
	entt::entity AddStandingStorm(const script_weather::LandStorm& land) override;
	void SetBackgroundWeather(const components::WeatherInfo& weather) override;
	[[nodiscard]] components::WeatherInfo GetBackgroundWeather() const override { return _background; }
	[[nodiscard]] glm::vec2 GetAmbientWind() const override { return _ambientWind; }
	void ClearStorms() override;
	void StrikeLightning(bool bolt) override;

	entt::entity AddMiracleStorm(const MiracleStorm& miracle) override;
	bool MoveMiracleStorm(entt::entity entity, glm::vec3 centre) override;
	void KillStormsInArea(glm::vec3 position, float radius) override;
	void RemoveMiracleStorm(entt::entity entity) override;
	entt::entity CreateWeatherThing(const ScriptStorm& script) override;
	bool ChangeWeatherThing(entt::entity thing, const std::function<void(components::Storm&)>& change) override;
	bool MoveWeatherThing(entt::entity thing, glm::vec3 destination) override;
	bool SetWeatherThingSpeed(entt::entity thing, float speed) override;
	[[nodiscard]] std::optional<float> WeatherThingSpeed(entt::entity thing) const override;
	void EndWeatherThing(entt::entity thing) override;
	bool SetWeatherThingAffectedByWind(entt::entity thing, bool affected) override;

	void ProcessStorms(uint32_t turn) override;
	void ProcessWeatherThings() override;
	void ProcessClimates(uint32_t turn) override;
	[[nodiscard]] std::span<const components::Storm> GetActiveStorms() const override { return _activeStorms; }
	[[nodiscard]] std::span<const components::Storm> GetSteppedStorms() const override { return _steppedStorms; }

	[[nodiscard]] components::WeatherInfo GetWeather(const glm::vec3& position) override;
	[[nodiscard]] components::WeatherInfo GetWeatherSmooth(const glm::vec3& position) override;
	[[nodiscard]] components::WeatherInfo GetClimateWeather(const glm::vec3& position, bool smooth) override;
	[[nodiscard]] float GetOvercast(const glm::vec3& position) override;
	[[nodiscard]] uint8_t GetLightningFlash(const glm::vec3& camera) const override;

	[[nodiscard]] float GetDaysFromStart(uint32_t turn) const override;
	[[nodiscard]] uint32_t GetSeason(uint32_t turn) const override;

private:
	static constexpr int k_GridSize = 128;
	static constexpr float k_CellSize = 40.0f;

	/// The newest climate with the index, as the game finds it in its list
	[[nodiscard]] entt::entity FindClimate(int32_t index);
	entt::entity GetGlobalClimate();
	/// The global climate for the land commands that change it with no test. Makes it when there is none.
	entt::entity GlobalClimateForSetter(std::string_view command);
	[[nodiscard]] uint32_t NextClimateSerial() const;
	/// The climates with their serials, the newest first, as the game walks its list
	const std::vector<std::pair<uint32_t, entt::entity>>& ClimatesNewestFirst();
	void InitialiseClimate(components::Climate& climate) const;

	void UpdateStorms();
	bool StepStorm(components::Storm& storm);
	void KillStorm(components::Storm& storm);
	/// The world point of a weather thing at a map position: on the land there, as a script reads it
	[[nodiscard]] static glm::vec3 WeatherThingPlace(const map_coords::MapCoords& place);
	/// The wind that blows a weather thing's storm where it is: the air's and the climates'
	[[nodiscard]] script_weather::Wind DriftWindAt(const glm::vec3& position);
	/// The climates' parts in the weather at a point: the global climate, then every climate, the newest first
	[[nodiscard]] components::WeatherInfo AddClimates(components::WeatherInfo air, const glm::vec3& position);
	void ProcessClimate(entt::entity entity, bool newDay);
	void ProcessTemperature(components::Climate& climate) const;
	void ProcessRain(components::Climate& climate);
	void ProcessWind(components::Climate& climate) const;
	void CreateStorm(entt::entity climateEntity);
	[[nodiscard]] glm::ivec2 FindWhereToCreateStorm(const components::Climate& climate);

	[[nodiscard]] const components::WeatherInfo& GetCell(int x, int z);
	void ComputeCell(components::WeatherInfo& cell, int x, int z);

	[[nodiscard]] const GClimateInfo& GetInfo(const components::Climate& climate) const;
	[[nodiscard]] float GetDayOfYear(uint32_t turn) const;
	[[nodiscard]] uint32_t GetMonth(uint32_t turn) const;
	[[nodiscard]] float GetDayOfMonth(uint32_t turn) const;
	[[nodiscard]] float RandomFloat(float max) const;

	bool _climateSystemEnabled {true};
	bool _stormCreationEnabled {true};
	/// The state saves and loads in the form of a saved game (see SetSavedGameForm)
	bool _savedGameForm {false};

	uint32_t _turn {0};
	std::optional<int32_t> _day;
	/// Season the climates use, updated when the day changes
	uint32_t _season {0};

	/// The turn that the calendar starts on, and the seconds of one turn
	climate_rules::Calendar _calendar {climate_rules::MakeCalendar()};

	/// Live storms as they stood at the start of the turn, newest first
	std::vector<components::Storm> _activeStorms;
	std::vector<components::Storm> _steppedStorms;
	uint32_t _nextStormSerial {0};
	/// The storm forced over the island, if there is one
	entt::entity _forcedStorm {entt::null};
	/// The weather of each place before the storms add to it. It stays from one land to the next.
	components::WeatherInfo _background {};
	/// The climates' parts of the last weather that AddClimates found
	std::vector<script_weather::ClimateWind> _climateParts;
	/// The order of the climates that ClimatesNewestFirst found last
	std::vector<std::pair<uint32_t, entt::entity>> _climateOrder;
	/// The direction of the background weather's wind at the start of the last turn. A new land and a load keep it, so
	/// it changes only with the next turn.
	glm::vec2 _ambientWind {ambient_wind::Start()};
	std::vector<components::WeatherInfo> _grid;
	uint8_t _stamp {1};
};

} // namespace openblack::ecs::systems
