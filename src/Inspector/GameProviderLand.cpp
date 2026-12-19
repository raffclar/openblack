/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <ranges>
#include <utility>

#include <LNDFile.h>

#include "3D/LandBlock.h"
#include "3D/LandIslandInterface.h"
#include "3D/OceanInterface.h"
#include "ECS/Components/Cloud.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/Tree.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CloudSystemInterface.h"
#include "ECS/Systems/MistSystemInterface.h"
#include "ECS/Systems/RainSystemInterface.h"
#include "ECS/Systems/RealWeatherSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/SnowSystemInterface.h"
#include "ECS/Systems/SnowfallSystemInterface.h"
#include "ECS/Systems/StreamWaterSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "ECS/Systems/VegetationInterface.h"
#include "ECS/Systems/WaterWakeSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/Systems/WindSystemInterface.h"
#include "GameProviderShared.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::inspector;
using namespace openblack::ecs::components;
using namespace openblack::inspector::game_providers;

// The land, the sea and the weather

namespace openblack::inspector::game_providers
{

std::unique_ptr<ProviderInterface> LandProvider()
{
	auto provider = std::make_unique<FunctionProvider>("land");
	provider->Add(Query("terrain", "The land: its extent, blocks and countries"),
	              Serve<Locator::terrainSystem>("the land", [](const LandIslandInterface& land, const QueryContext& /*c*/) {
		              const auto extent = land.GetExtent();
		              return Json {{"minimum", Point(extent.minimum)},
		                           {"maximum", Point(extent.maximum)},
		                           {"blocks", land.GetBlocks().size()},
		                           {"countries", land.GetCountries().size()}};
	              }));
	provider->Add(
	    Query("height", "The land's height and normal under a point", {PositionParameter()}),
	    Serve<Locator::terrainSystem>("the land", [](const LandIslandInterface& land, const QueryContext& context) {
		    const auto position = PositionParam(context.params);
		    if (!position.has_value())
		    {
			    return QueryResult::Error("position must be [x, z] or [x, y, z]");
		    }
		    const glm::vec2 point(position->x, position->z);
		    return QueryResult::Value({{"height", land.GetHeightAt(point)}, {"normal", Point(land.GetNormalAt(point))}});
	    }));
	provider->Add(Query("ocean", "The sea's textures"),
	              Serve<Locator::oceanSystem>("the sea", [](const OceanInterface& ocean, const QueryContext& /*c*/) {
		              return Json {{"texture", ocean.GetTexture()}};
	              }));
	provider->Add(
	    Query("underwater", "EXPERIMENT (not for merge): the view under the sea: whether it is on, how deep the camera is, "
	                        "the effect turned off to measure it, and the sea bed's grid"),
	    Serve<Locator::underwaterSystem>("the view under the sea", [](const ecs::systems::UnderwaterSystemInterface& underwater,
	                                                                  const QueryContext& /*c*/) {
		    const auto& bed = underwater.GetSeabed();
		    return Json {{"enabled", underwater.IsEnabled()},
		                 {"eye_depth", underwater.GetEyeDepth()},
		                 {"eye_under", underwater.IsEyeUnder()},
		                 {"effect_off", static_cast<int>(underwater.GetEffectOff())},
		                 {"seabed_size", {bed.size.x, bed.size.y}},
		                 {"seabed_revision", underwater.GetSeabedRevision()},
		                 {"sea_level", underwater.GetSeaLevel()},
		                 {"storm", underwater.GetWaves().storm},
		                 {"seconds", underwater.GetSeaSeconds()},
		                 {"sky_seconds", underwater.GetSeconds()},
		                 {"waves", {underwater.GetWaves().scale, underwater.GetWaves().windAngle, underwater.GetWaves().swash}},
		                 {"reef", underwater.GetReef().size()},
		                 {"cliff_feet", bed.cliffFoot.size()},
		                 {"waterspouts",
		                  [&underwater] {
			                  Json spouts = Json::array();
			                  for (const auto& spout : underwater.GetWaterspouts())
			                  {
				                  spouts.push_back({spout.position.x, spout.position.y, spout.strength});
			                  }
			                  return spouts;
		                  }()},
		                 {"rogue_wave",
		                  [&underwater] {
			                  const auto& rogue = underwater.GetRogueWave();
			                  if (!rogue.has_value())
			                  {
				                  return Json();
			                  }
			                  return Json {{"position", {rogue->position.x, rogue->position.y}},
			                               {"direction", {rogue->direction.x, rogue->direction.y}},
			                               {"crest", rogue->crest},
			                               {"length", rogue->length},
			                               {"half_width", rogue->halfWidth},
			                               {"breaking", rogue->breaking},
			                               {"strength", rogue->strength},
			                               {"age", rogue->age}};
		                  }()},
		                 {"lightning",
		                  [&underwater] {
			                  const auto& strike = underwater.GetSeaStrike();
			                  const auto flash = underwater.GetSeaFlash();
			                  return Json {{"strike", {strike.position.x, strike.position.y}},
			                               {"since", strike.since},
			                               {"strength", strike.strength},
			                               {"over_sea", strike.overSea},
			                               {"sky_flash", flash.x},
			                               {"bolt_light", flash.y}};
		                  }()},
		                 {"some_cliff_feet", [&bed] {
			                  Json feet = Json::array();
			                  for (size_t i = 0; i < bed.cliffFoot.size() && i < 400; i += 40)
			                  {
				                  feet.push_back({bed.cliffFoot[i].x, bed.cliffFoot[i].y});
			                  }
			                  return feet;
		                  }()}};
	    }));
	provider->Add(
	    Query("wind",
	          "EXPERIMENT (not for merge): the one wind of the experiment: the way it blows (radians, from +x towards "
	          "+z), its mean speed, how stormy it is, its clock, and its velocity with the gusts at a point (params "
	          "position [x, z])",
	          {{.name = "position", .type = "point", .description = "[x, z] or [x, y, z], optional", .required = false}}),
	    Serve<Locator::windSystem>("the wind", [](const ecs::systems::WindSystemInterface& wind, const QueryContext& c) {
		    const auto& now = wind.GetWind();
		    Json result {{"angle", now.angle}, {"speed", now.speed}, {"storm", now.storm}, {"seconds", wind.GetSeconds()}};
		    if (const auto position = PositionParam(c.params); position.has_value())
		    {
			    const auto velocity = wind.VelocityAt({position->x, position->z});
			    result["velocity"] = {velocity.x, velocity.y};
		    }
		    return result;
	    }));
	provider->Add(
	    Query("streams",
	          "EXPERIMENT (not for merge): the water in the rivers: how many river stretches and mouths, the "
	          "box they lie in, the flow map's revision, the leaves that drift, and the water at a point "
	          "(params position [x, z]): its surface, depth and flow",
	          {{.name = "position", .type = "point", .description = "[x, z] or [x, y, z], optional", .required = false}}),
	    Serve<Locator::streamWaterSystem>("the rivers' water", [](const ecs::systems::StreamWaterSystemInterface& streams,
	                                                              const QueryContext& c) {
		    const auto& network = streams.GetNetwork();
		    Json result {{"segments", network.segments.size()},   {"mouths", network.mouths.size()},
		                 {"low", {network.low.x, network.low.y}}, {"high", {network.high.x, network.high.y}},
		                 {"revision", streams.GetRevision()},     {"drifters", streams.GetDrifters().size()}};
		    if (const auto position = PositionParam(c.params); position.has_value())
		    {
			    const auto water = streams.WaterAt({position->x, position->z});
			    result["water"] =
			        water.has_value()
			            ? Json {{"surface", water->surface}, {"depth", water->depth}, {"flow", {water->flow.x, water->flow.y}}}
			            : Json(nullptr);
		    }
		    return result;
	    }));
	provider->Add(
	    Query("wake", "EXPERIMENT (not for merge): the water's field of small waves: whether it is flat, its steps this frame, "
	                  "where it is, and the movers, rings, hulls and splashes in it"),
	    Serve<Locator::waterWakeSystem>(
	        "the water's wakes", [](const ecs::systems::WaterWakeSystemInterface& wakes, const QueryContext& /*c*/) {
		        const auto frame = wakes.GetFrame();
		        Json movers = Json::array();
		        for (const auto& mover : frame.movers)
		        {
			        movers.push_back({{"at", {mover.position.x, mover.position.y}},
			                          {"velocity", {mover.velocity.x, mover.velocity.y}},
			                          {"radius", mover.radius},
			                          {"depth", mover.depth},
			                          {"foam", mover.foam}});
		        }
		        Json hulls = Json::array();
		        for (const auto& hull : frame.hulls)
		        {
			        hulls.push_back({{"at", {hull.centre.x, hull.centre.y}},
			                         {"forward", {hull.forward.x, hull.forward.y}},
			                         {"half", {hull.half.x, hull.half.y}},
			                         {"draft", hull.draft},
			                         {"speed", hull.speed},
			                         {"boat", hull.boat}});
		        }
		        Json splashes = Json::array();
		        for (const auto& active : frame.splashes)
		        {
			        splashes.push_back({{"at", Point(active.position)},
			                            {"start", active.start},
			                            {"crown_height", active.splash.crownHeight},
			                            {"crown_radius", active.splash.crownRadius},
			                            {"drops", active.splash.drops}});
		        }
		        return Json {{"flat", frame.flat},          {"steps", frame.plan.steps},
		                     {"reset", frame.plan.reset},   {"origin", {frame.origin.x, frame.origin.y}},
		                     {"movers", std::move(movers)}, {"rings", frame.rings.size()},
		                     {"hulls", std::move(hulls)},   {"splashes", std::move(splashes)}};
	        }));
	provider->Add(
	    Query("underwater_at",
	          "EXPERIMENT (not for merge): the sea bed under a point: the depth of the sea bed under the usual sea level, the "
	          "lowest the camera goes there, the distance to the coast (out to sea positive) and how much it is a cliff's foot",
	          {PositionParameter()}),
	    Serve<Locator::underwaterSystem>("the view under the sea", [](const ecs::systems::UnderwaterSystemInterface& underwater,
	                                                                  const QueryContext& context) {
		    const auto position = PositionParam(context.params);
		    if (!position.has_value())
		    {
			    return QueryResult::Error("position must be [x, z] or [x, y, z]");
		    }
		    const glm::vec2 point(position->x, position->z);
		    const auto& bed = underwater.GetSeabed();
		    const float land = Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
		    Json result {{"depth", bed.DepthAt(point)}, {"floor", underwater.FloorAt(point, land)}, {"land", land}};
		    if (bed.size.x > 0 && bed.size.y > 0 && !bed.shore.empty())
		    {
			    const auto corner =
			        glm::clamp(glm::ivec2(glm::round((point - bed.origin) / bed.spacing)), glm::ivec2(0), bed.size - 1);
			    const auto i = static_cast<size_t>(corner.y) * static_cast<size_t>(bed.size.x) + static_cast<size_t>(corner.x);
			    result["coast_distance"] = bed.shore[i].x;
			    result["cliff"] = i < bed.cliff.size() ? bed.cliff[i] : 0.0f;
		    }
		    return QueryResult::Value(std::move(result));
	    }));
	provider->Add(Query("weather", "The climate: whether it runs, its storms and the season"),
	              Serve<Locator::weatherSystem>(
	                  "the weather", [](const ecs::systems::WeatherSystemInterface& weather, const QueryContext& /*c*/) {
		                  const auto turn = Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
		                  Json storms = Json::array();
		                  for (const auto& storm : weather.GetActiveStorms())
		                  {
			                  if (storms.size() == 8)
			                  {
				                  break;
			                  }
			                  storms.push_back({{"position", Point(storm.currentPosition)},
			                                    {"radius", storm.currentInnerRadius},
			                                    {"strength", storm.currentStrength},
			                                    {"age", storm.age},
			                                    {"dead", storm.dead}});
		                  }
		                  return Json {{"climate", weather.IsClimateSystemEnabled()},
		                               {"storm_creation", weather.IsStormCreationEnabled()},
		                               {"storm_count", weather.GetActiveStorms().size()},
		                               {"storms", std::move(storms)},
		                               {"season", weather.GetSeason(turn)},
		                               {"days_from_start", weather.GetDaysFromStart(turn)}};
	                  }));
	provider->Add(Query("storm_clouds", "The clouds of the storms that the frames make and draw: for each, its storm, its "
	                                    "place in the order that its storm gathered them, where it is drawn, its size and "
	                                    "its alpha"),
	              Serve<Locator::cloudSystem>(
	                  "the clouds", [](const ecs::systems::CloudSystemInterface& clouds, const QueryContext& /*c*/) {
		                  Json list = Json::array();
		                  for (const auto& cloud : clouds.GetStormClouds())
		                  {
			                  list.push_back({{"storm", entt::to_integral(cloud.storm)},
			                                  {"index", cloud.index},
			                                  {"position", Point(cloud.position)},
			                                  {"size", cloud.mist.size},
			                                  {"alpha", cloud.mist.colour >> 24u}});
		                  }
		                  return Json {{"count", clouds.GetStormClouds().size()}, {"clouds", std::move(list)}};
	                  }));
	provider->Add(Query("real_weather", "The real-world weather: the weather that the lobby gave, whether it changes the land, "
	                                    "its storm, the place of its message and the background weather"),
	              Serve<Locator::realWeatherSystem>(
	                  "the real weather", [](const ecs::systems::RealWeatherSystemInterface& real, const QueryContext& /*c*/) {
		                  Json result {{"applied", real.IsApplied()}, {"storm", real.GetStorm() != entt::null}};
		                  if (const auto weather = real.GetWeather(); weather.has_value())
		                  {
			                  result["weather"] = Json {{"type", weather->type},
			                                            {"temperature", weather->temperature},
			                                            {"visibility", weather->visibility},
			                                            {"city", weather->city},
			                                            {"area", weather->area},
			                                            {"country", weather->country}};
			                  result["place"] = real.GetPlace().value_or("");
		                  }
		                  else
		                  {
			                  result["weather"] = nullptr;
		                  }
		                  if (Locator::weatherSystem::has_value())
		                  {
			                  const auto background = Locator::weatherSystem::value().GetBackgroundWeather();
			                  result["background"] = Json {{"temperature", background.temperature},
			                                               {"rain", background.rain},
			                                               {"snow", background.snow},
			                                               {"overcast", background.overcast},
			                                               {"wind", {background.windX, background.windZ}},
			                                               {"snow_cover", background.snowCover}};
		                  }
		                  return result;
	                  }));
	provider->Add(Query("weather_at", "The weather at a point: temperature, rain, snow, overcast, wind", {PositionParameter()}),
	              Serve<Locator::weatherSystem>("the weather",
	                                            [](ecs::systems::WeatherSystemInterface& weather, const QueryContext& context) {
		                                            const auto position = PositionParam(context.params);
		                                            if (!position.has_value())
		                                            {
			                                            return QueryResult::Error("position must be [x, z] or [x, y, z]");
		                                            }
		                                            const auto info = weather.GetWeather(*position);
		                                            return QueryResult::Value({{"temperature", info.temperature},
		                                                                       {"rain", info.rain},
		                                                                       {"snow", info.snow},
		                                                                       {"overcast", info.overcast},
		                                                                       {"wind", {info.windX, info.windZ}},
		                                                                       {"snow_cover", info.snowCover}});
	                                            }));
	provider->Add(
	    Query("snow", "The snow lying on the land: its cells, deepest and revision"),
	    Serve<Locator::snowSystem>("the snow", [](const ecs::systems::SnowSystemInterface& snow, const QueryContext& /*c*/) {
		    const auto depths = snow.GetDepths();
		    const auto deepest = depths.empty() ? 0.0f : *std::ranges::max_element(depths);
		    return Json {{"cells", depths.size()}, {"deepest", deepest}, {"revision", snow.GetRevision()}};
	    }));
	provider->Add(Query("precipitation", "The rain's streaks, fall and splashes, and the falling snow's flakes"),
	              [](const QueryContext& /*c*/) {
		              Json result = Json::object();
		              if (Locator::rainSystem::has_value())
		              {
			              const auto& rain = Locator::rainSystem::value();
			              result["rain"] = {{"streaks", rain.GetStreaks().size()},
			                                {"height", rain.GetHeight()},
			                                {"speed", rain.GetFall().speed},
			                                {"splashes", rain.GetSplashCount()}};
		              }
		              if (Locator::snowfallSystem::has_value())
		              {
			              result["snowflakes"] = Locator::snowfallSystem::value().GetFlakes().size();
		              }
		              return QueryResult::Value(std::move(result));
	              });
	provider->Add(Query("vegetation", "How many trees and fields sway with the wind"),
	              ServeRegistry([](const ecs::Registry& registry, const QueryContext& /*c*/) {
		              return Json {{"swaying", Locator::vegetation::has_value()},
		                           {"trees", CountOf<Tree>(registry)},
		                           {"fields", CountOf<Field>(registry)}};
	              }));
	provider->Add(Query("atmosphere", "The mists and clouds over the land"),
	              ServeRegistry([](const ecs::Registry& registry, const QueryContext& /*c*/) {
		              // The sky's clouds are things of the drawn registry
		              const auto* drawn = DrawnRegistry();
		              return Json {{"mists", CountOf<Mist>(registry)},
		                           {"mist_system", Locator::mistSystem::has_value()},
		                           {"clouds", drawn != nullptr ? CountOf<Cloud>(*drawn) : size_t {0}},
		                           {"cloud_system", Locator::cloudSystem::has_value()}};
	              }));
	return provider;
}

std::unique_ptr<ProviderInterface> SkyStateProvider(std::unique_ptr<ProviderInterface> sky)
{
	// The moon's provider, with the sky's own state beside it
	auto provider = std::make_unique<FunctionProvider>("sky");
	auto* moon = sky.release();
	const std::shared_ptr<ProviderInterface> shared(moon);
	for (const auto& description : shared->Describe())
	{
		provider->Add(description,
		              [shared, name = description.name](const QueryContext& context) { return shared->Run(name, context); });
	}
	provider->Add(Query("state", "The sky: its type, its time, the script clock's hour and the day and night's times"),
	              Serve<Locator::skyClockSystem>(
	                  "the sky", [](const ecs::systems::SkyClockSystemInterface& sky, const QueryContext& /*c*/) {
		                  const auto times = sky.GetDayNightTimes();
		                  return Json {{"sky_type", sky.GetCurrentSkyType()},
		                               {"time", sky.GetTime()},
		                               {"script_hour", sky.GetClock().GetScriptTime()},
		                               {"visual_hour", sky.GetClock().GetVisualTime()},
		                               {"night_full", times.nightFull},
		                               {"dusk_start", times.duskStart},
		                               {"dusk_end", times.duskEnd},
		                               {"day_full", times.dayFull}};
	                  }));
	return provider;
}

} // namespace openblack::inspector::game_providers
