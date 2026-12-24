/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include "Common/DebugMagicWeatherActs.h"
#include "Debug/TempleVillagersSurvey.h"
#include "Debug/TownMiracles.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/FloatingNumberSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TeleportSystemInterface.h"
#include "ECS/Systems/TornadoSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "Editor/EditorEntities.h"
#include "GameProviderShared.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Magic/SpellRules.h"
#include "Particles/ParticleSpellLink.h"
#include "Sound/GameMusic.h"
#include "WorldProviders.h"

using namespace openblack;
using namespace openblack::inspector;
using namespace openblack::ecs::components;
using namespace openblack::inspector::game_providers;

// Miracles, fire and what reacts to them

namespace
{

/// The magic type that a request names, by number or by its info name
std::optional<MagicType> MagicParam(const Json& params)
{
	const auto magic = params.find("magic");
	if (magic == params.end())
	{
		return std::nullopt;
	}
	if (magic->is_number_integer() && Locator::infoConstants::has_value())
	{
		// A number past the rows of the tables names no magic type, and the query refuses it
		return magic::MagicTypeOfNumber(Locator::infoConstants::value(), magic->get<int64_t>());
	}
	if (magic->is_string() && Locator::infoConstants::has_value())
	{
		return magic::FindMagicTypeByName(Locator::infoConstants::value(), magic->get<std::string>());
	}
	return std::nullopt;
}

/// The cast of the first seed of the miracle at the plain strength, with the radius of the normal cost
magic::SpellCastData PlainCast(const InfoConstants& info, MagicType type)
{
	const auto seed = magic::FindFirstSpellSeedForMagicType(info, type).value_or(SpellSeedType::None);
	float size = 1.0f;
	if (const auto* radius = magic::GetMagicInfoAs<GMagicRadiusSpellInfo>(info, type))
	{
		size = radius->radiusForNormalCost;
	}
	return magic::SeedCastData(info, type, seed, 1.0f, size);
}

/// A miracle cast by a player at a point on the land or on a thing, as the hand casts it. The test of the hand comes
/// first: a cast that the hand cannot make does not start, unless the request asks to skip the test.
QueryResult CastMiracle(const QueryContext& context)
{
	if (!Locator::magicSystem::has_value() || !Locator::infoConstants::has_value() || Registry() == nullptr)
	{
		return QueryResult::Error("no land is loaded");
	}
	const auto& params = context.params;
	const auto type = MagicParam(params);
	if (!type.has_value())
	{
		return QueryResult::Error("give magic as a magic type number of the tables or an info name");
	}
	const auto target = params.contains("id") ? EntityParam(params) : std::nullopt;
	if (params.contains("id") && !target.has_value())
	{
		return QueryResult::Error("no entity with that id");
	}
	auto point = PositionParam(params);
	if (target.has_value())
	{
		if (const auto* transform = Registry()->TryGet<const Transform>(*target); transform != nullptr)
		{
			point = transform->position;
		}
	}
	if (!point.has_value())
	{
		return QueryResult::Error("give a position or the id of a thing to cast on");
	}
	// The miracle goes on the land under the point
	point->y = editor::LandHeight({point->x, point->z});
	const auto player = PlayerParam(params);
	const auto test = params.find("test");
	const bool tested = test == params.end() || !test->is_boolean() || test->get<bool>();
	auto& magic = Locator::magicSystem::value();
	const auto place = map_coords::FromMetres({point->x, point->z});
	const bool canCast = magic.CanCastAt(*type, player, *point);
	const bool kindRule = magic.MeetsKindRule(*type, place, target.has_value());
	Json answer = {{"can_cast", canCast}, {"meets_kind_rule", kindRule}, {"position", Point(*point)}};
	if (tested && !canCast)
	{
		answer["spell"] = nullptr;
		return QueryResult::Value(std::move(answer));
	}
	const auto& info = Locator::infoConstants::value();
	const particles::ProcessInfo process {.handPosition = *point + glm::vec3(0.0f, 20.0f, 0.0f),
	                                      .cameraForward = glm::vec3(0.0f, -1.0f, 0.0f),
	                                      .direction = glm::vec3(0.0f, -debug_acts::k_CastDownSpeed, 0.0f)};
	const auto spell = target.has_value() ? magic.CastOnObject(*type, player, *target, PlainCast(info, *type), process)
	                                      : magic.CastAtPoint(*type, player, *point, PlainCast(info, *type), process);
	answer["spell"] = spell == entt::null ? Json(nullptr) : Id(spell);
	return QueryResult::Value(std::move(answer));
}

/// A thing catches fire: at its combustion temperature and a share more, or at an exact temperature
QueryResult LightFire(const QueryContext& context)
{
	if (!Locator::fireSystem::has_value() || Registry() == nullptr)
	{
		return QueryResult::Error("no land is loaded");
	}
	const auto object = EntityParam(context.params);
	if (!object.has_value())
	{
		return QueryResult::Error("give the id of a thing");
	}
	auto& fires = Locator::fireSystem::value();
	const auto& params = context.params;
	if (const auto temperature = params.find("temperature"); temperature != params.end() && temperature->is_number())
	{
		fires.SetTemperature(*object, temperature->get<float>(), entt::null);
	}
	else
	{
		const auto speed = params.find("speed");
		fires.SetOnFire(*object, speed != params.end() && speed->is_number() ? speed->get<float>() : 0.0f);
	}
	Json answer = {{"id", Id(*object)}, {"temperature", fires.GetTemperature(*object)}, {"on_fire", fires.IsOnFire(*object)}};
	for (const auto& fire : fires.GetFires())
	{
		if (fire.object == *object)
		{
			answer["combustion"] = fire.combustion;
			answer["life"] = fire.life;
		}
	}
	return QueryResult::Value(std::move(answer));
}

} // namespace

namespace openblack::inspector::game_providers
{

std::unique_ptr<ProviderInterface> MagicProvider()
{
	auto provider = std::make_unique<FunctionProvider>("magic");
	auto townMiracle =
	    Query("town_miracle",
	          "Debug only: gives a town a miracle or takes it away, through the same steps as the land's scripts. A town given "
	          "one without a worship site can have its site, which goes up for its builders.",
	          {IdParameter("The town (town.list)"),
	           {.name = "magic",
	            .type = "integer|string",
	            .description = "The magic type, by number or by its info name",
	            .required = true},
	           {.name = "enable", .type = "boolean", .description = "Give it (default) or take it away", .required = false},
	           {.name = "with_plain",
	            .type = "boolean",
	            .description = "Give a power-up level's plain miracle too, as a land file line does (default true)",
	            .required = false},
	           {.name = "all_levels",
	            .type = "boolean",
	            .description = "Take the plain miracle and every level, as a creature that steals it does (default false)",
	            .required = false},
	           {.name = "open_site",
	            .type = "boolean",
	            .description = "Let a town without a worship site have one, as the scripts do (default true)",
	            .required = false},
	           {.name = "any_land",
	            .type = "boolean",
	            .description = "Also on the first land, which never has worship sites (default true)",
	            .required = false}});
	townMiracle.writes = true;
	provider->Add(std::move(townMiracle), [](const QueryContext& context) {
		const auto* registry = Registry();
		if (registry == nullptr)
		{
			return QueryResult::Error("there are no towns without a land");
		}
		const auto town = EntityParam(context.params);
		if (!town.has_value() || !registry->AllOf<Town>(*town))
		{
			return QueryResult::Error("give a town's id (town.list)");
		}
		const auto& params = context.params;
		const auto type = MagicParam(params);
		if (!type.has_value())
		{
			return QueryResult::Error("give magic as a magic type number of the tables or an info name");
		}
		const auto flag = [&params](const char* name, bool fallback) {
			const auto found = params.find(name);
			return found != params.end() && found->is_boolean() ? found->get<bool>() : fallback;
		};
		const auto outcome = debug::town_miracles::Apply({.town = *town,
		                                                  .type = *type,
		                                                  .give = flag("enable", true),
		                                                  .withPlain = flag("with_plain", true),
		                                                  .allLevels = flag("all_levels", false),
		                                                  .openSite = flag("open_site", true),
		                                                  .anyLand = flag("any_land", true)});
		if (!outcome.error.empty())
		{
			return QueryResult::Error(outcome.error);
		}
		Json changed = Json::array();
		for (const auto changedType : outcome.changed)
		{
			changed.push_back(static_cast<int>(changedType));
		}
		Json held = Json::array();
		for (const auto heldType : debug::town_miracles::HeldBy(*town))
		{
			held.push_back(static_cast<int>(heldType));
		}
		return QueryResult::Value(
		    {{"changed", std::move(changed)},
		     {"magic_held", std::move(held)},
		     {"worship_site", Id(outcome.site)},
		     {"site_is_new", outcome.siteIsNew},
		     {"no_site",
		      outcome.noSite.has_value() ? Json(std::string(town_miracle_tool::Describe(*outcome.noSite))) : Json(nullptr)}});
	});
	auto cast = Query(
	    "cast",
	    "Debug only: a player casts a miracle at a point or on a thing, as the hand casts it. The hand's test comes first: "
	    "can_cast is the whole test, meets_kind_rule the test of the miracle's kind with no influence.",
	    {{.name = "magic",
	      .type = "integer|string",
	      .description = "The magic type, by number or by its info name",
	      .required = true},
	     {.name = "position", .type = "point", .description = "[x, z] or [x, y, z]: where to cast", .required = false},
	     {.name = "id", .type = "integer", .description = "A thing to cast on, in place of a position", .required = false},
	     {.name = "player", .type = "integer", .description = "The player's number, 0 by default", .required = false},
	     {.name = "test",
	      .type = "boolean",
	      .description = "Cast only when the hand could cast there (default true)",
	      .required = false}});
	cast.writes = true;
	provider->Add(std::move(cast), CastMiracle);
	auto light = Query("light_fire",
	                   "Debug only: a thing catches fire, at its combustion temperature and a share more, or at an exact "
	                   "temperature. A temperature under the combustion temperature makes a fire that does not burn.",
	                   {IdParameter("The thing"),
	                    {.name = "speed",
	                     .type = "number",
	                     .description = "The share of twice the combustion temperature to add (default 0)",
	                     .required = false},
	                    {.name = "temperature",
	                     .type = "number",
	                     .description = "An exact temperature, in place of the speed",
	                     .required = false}});
	light.writes = true;
	provider->Add(std::move(light), LightFire);
	provider->Add(
	    Query("state", "The hand's miracle, the spells and dispensers there are, and the other miracles' "
	                   "systems: shields, tornadoes, explosions, the camera shakes and the piles of roots"),
	    Serve<Locator::magicSystem>("magic", [](const ecs::systems::MagicSystemInterface& magic, const QueryContext& /*c*/) {
		    Json result = {{"spells", magic.GetSpells().size()},
		                   {"dispensers", magic.GetDispensers().size()},
		                   {"hand_busy", magic.IsHandBusy()},
		                   {"held_seed", Id(magic.GetHeldSeed())},
		                   {"last_hand_result", static_cast<int>(magic.GetLastHandResult())},
		                   {"ignoring_influence", magic.IsIgnoringInfluence()}};
		    if (Locator::magicShieldSystem::has_value())
		    {
			    result["shields"] = Locator::magicShieldSystem::value().GetDomes(0.0f).size();
		    }
		    if (Locator::tornadoSystem::has_value())
		    {
			    result["carried_by_tornadoes"] = Locator::tornadoSystem::value().CarriedCount();
		    }
		    if (Locator::explosionSystem::has_value())
		    {
			    result["shaking"] = Locator::explosionSystem::value().IsShaking();
			    result["shakes"] = ShakeItems(Locator::explosionSystem::value().Shakes());
			    result["ghosts"] = Locator::explosionSystem::value().Ghosts().size();
			    // The piles of roots that this computer draws, with the milliseconds that stay for each
			    auto piles = Json::array();
			    for (const auto& pile : Locator::explosionSystem::value().RootsPiles())
			    {
				    piles.push_back({{"position", {pile.position.x, pile.position.y, pile.position.z}},
				                     {"scale", pile.scale},
				                     {"ms_left", pile.millisecondsLeft},
				                     {"alpha", pile.alpha.has_value() ? Json(*pile.alpha) : Json(nullptr)}});
			    }
			    result["roots_piles"] = std::move(piles);
		    }
		    if (Locator::floatingNumberSystem::has_value())
		    {
			    result["floating_numbers"] = Locator::floatingNumberSystem::value().Numbers().size();
		    }
		    result["miracle_fx"] = Locator::miracleFxSystem::has_value();
		    return result;
	    }));
	provider->Add(
	    Query("spells", "The spells cast, nearest first when searched about a point", {}, ResultKind::List),
	    Serve<Locator::magicSystem>("magic", [](const ecs::systems::MagicSystemInterface& magic, const QueryContext& /*c*/) {
		    Json items = Json::array();
		    for (const auto& spell : magic.GetSpells())
		    {
			    items.push_back({{"id", Id(spell.entity)},
			                     {"type", static_cast<int>(spell.magicType)},
			                     {"player", static_cast<int>(spell.player)},
			                     {"position", Point(spell.position)},
			                     {"age", spell.age},
			                     {"duration", spell.duration},
			                     {"strength", spell.strength},
			                     {"closing", spell.closing}});
		    }
		    return items;
	    }));
	provider->Add(
	    Query("dispensers", "The miracle dispensers", {}, ResultKind::List),
	    Serve<Locator::magicSystem>("magic", [](const ecs::systems::MagicSystemInterface& magic, const QueryContext& /*c*/) {
		    Json items = Json::array();
		    for (const auto& dispenser : magic.GetDispensers())
		    {
			    items.push_back({{"id", Id(dispenser.entity)},
			                     {"type", static_cast<int>(dispenser.magicType)},
			                     {"position", Point(dispenser.position)},
			                     {"has_orb", dispenser.hasOrb},
			                     {"active", dispenser.active},
			                     {"tick", dispenser.tick},
			                     {"period", dispenser.period}});
		    }
		    return items;
	    }));
	provider->Add(
	    Query("teleport", "A player's teleport stones",
	          {{.name = "player", .type = "integer", .description = "The player's number, 0 by default", .required = false}},
	          ResultKind::List),
	    Serve<Locator::teleportSystem>(
	        "the teleports", [](const ecs::systems::TeleportSystemInterface& teleports, const QueryContext& context) {
		        const auto* registry = Registry();
		        Json items = Json::array();
		        for (const auto stone : teleports.GetStones(PlayerParam(context.params)))
		        {
			        items.push_back(registry != nullptr ? Listed(*registry, stone) : Json {{"id", ToId(stone)}});
		        }
		        return items;
	        }));
	provider->Add(Query("vortices",
	                    "The vortices between the lands: their kind, state, openness and how far they levelled the ground", {},
	                    ResultKind::List),
	              Serve<Locator::vortexSystem>(
	                  "the vortices", [](const ecs::systems::VortexSystemInterface& vortices, const QueryContext& /*c*/) {
		                  Json items = Json::array();
		                  if (const auto* registry = Registry(); registry != nullptr)
		                  {
			                  registry->Each<const ecs::components::Vortex>(
			                      [&items, &vortices](entt::entity entity, const ecs::components::Vortex& vortex) {
				                      items.push_back({{"id", Id(entity)},
				                                       {"type", static_cast<int>(vortex.type)},
				                                       {"state", static_cast<int>(vortex.state)},
				                                       {"state_start_turn", vortex.stateStartTurn},
				                                       {"centre", Point(vortex.centre)},
				                                       {"openness", vortices.GetOpenness(entity)},
				                                       {"level_applied", vortex.levelApplied},
				                                       {"before_land_effect", vortex.beforeLandEffect},
				                                       {"after_land_effect", vortex.afterLandEffect},
				                                       {"object_mover_effect", vortex.objectMoverEffect},
				                                       {"light_map_effect", vortex.lightMapEffect}});
			                      });
		                  }
		                  return items;
	                  }));
	provider->Add(Query("reactions", "The reactions going on, nearest first when searched about a point", {}, ResultKind::List),
	              Serve<Locator::reactionSystem>(
	                  "the reactions", [](const ecs::systems::ReactionSystemInterface& reactions, const QueryContext& /*c*/) {
		                  Json items = Json::array();
		                  const auto next = reactions.NextToSpread();
		                  for (const auto& reaction : reactions.GetReactions())
		                  {
			                  items.push_back({{"id", reaction.id},
			                                   {"spreads_next", next == reaction.id},
			                                   {"type", static_cast<int>(reaction.source.type)},
			                                   {"initiator", Id(reaction.source.initiator)},
			                                   {"player", static_cast<int>(reaction.source.player)},
			                                   {"position", Point(reaction.source.position)},
			                                   {"age", reaction.age},
			                                   {"reach", reaction.reach}});
		                  }
		                  return items;
	                  }));
	provider->Add(
	    Query("fires", "The fires burning, nearest first when searched about a point", {}, ResultKind::List),
	    Serve<Locator::fireSystem>("the fires", [](const ecs::systems::FireSystemInterface& fires, const QueryContext& /*c*/) {
		    Json items = Json::array();
		    for (const auto& fire : fires.GetFires())
		    {
			    items.push_back({{"id", Id(fire.object)},
			                     {"position", Point(fire.position)},
			                     {"temperature", fire.temperature},
			                     {"burning", fire.burning},
			                     {"charring", fire.charring},
			                     {"life", fire.life},
			                     {"root", Id(fire.root)},
			                     {"blaze_size", fire.blazeSize},
			                     {"firemen", fire.firemen}});
		    }
		    return items;
	    }));
	return provider;
}

} // namespace openblack::inspector::game_providers
