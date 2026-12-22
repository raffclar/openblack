/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "FieldSystem.h"

#include <algorithm>
#include <stdexcept>
#include <vector>

#include "Common/FramePace.h"
#include "Common/GUtilsDistance.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/SpecialField.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/FieldOrder.h"
#include "ECS/GamePlayers.h"
#include "ECS/Registry.h"
#include "ECS/StatisticsRules.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/FireSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/WeatherSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/VillagerWorkRules.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;

namespace
{

/// How near a field is to a farmer counts for less the further it is, out to this many metres
constexpr float k_FieldReach = 300.0f;

ecs::Registry& Entities()
{
	return Locator::entitiesRegistry::value();
}

/// The row of a crop field type: a row of the info struct, or in Creature Isle a row after them
const GFieldTypeInfo& RowOf(FieldTypeInfo type)
{
	const auto* extras = Locator::infoExtras::has_value() ? &Locator::infoExtras::value() : nullptr;
	const auto* row = info::FieldTypeRowIn(Locator::infoConstants::value(), extras, static_cast<size_t>(type));
	if (row == nullptr)
	{
		throw std::out_of_range("no row of the crop field type table");
	}
	return *row;
}

field_crop::Type TypeOf(FieldTypeInfo type)
{
	const auto& info = RowOf(type);
	return {
	    .ageGrowth = info.ageGrowth,
	    .ageRipe = info.ageRecolt,
	    .timesToSow = info.timesToSow,
	    .totalFood = info.totalFoodInField,
	    .sunWhenGrowing = info.effectSunWhenGrowing,
	    .sunWhenRipening = info.effectSunWhenRipening,
	    .rainWhenGrowing = info.effectRainWhenGrowing,
	    .rainWhenRipening = info.effectRainWhenRipening,
	};
}

/// The land's alignment at a map position: each player's influence there times their alignment
float LandAlignment(const map_coords::MapCoords& place)
{
	if (!Locator::influenceSystem::has_value() || !Locator::alignmentSystem::has_value())
	{
		return 0.0f;
	}
	const auto& influence = Locator::influenceSystem::value();
	const auto& alignment = Locator::alignmentSystem::value();
	// The influence of all players at the place comes from one pass over their sources
	const auto influences = influence.PlayerInfluences(place);
	float sum = 0.0f;
	for (const auto player : ecs::game_players::All())
	{
		// A player with no influence at the place adds nothing to the sum
		if (const float influenceHere = influences.at(static_cast<size_t>(player)); influenceHere != 0.0f)
		{
			sum += alignment.GetPlayerAlignment(player) * influenceHere;
		}
	}
	return field_crop::ClampAlignment(sum);
}

/// Whether it rains at the point of a map position, at the given height
bool IsRaining(const map_coords::MapCoords& place, float height)
{
	const auto metres = map_coords::ToMetres(place);
	return Locator::weatherSystem::has_value() &&
	       Locator::weatherSystem::value().GetWeather({metres.x, height, metres.y}).rain > 0;
}

} // namespace

void FieldSystem::ProcessTurn(uint32_t turn)
{
	auto& registry = Entities();
	// The pass takes the fields in the order of the game's list, the newest first
	for (const auto field : ecs::field_order::AllFields(registry))
	{
		// In Creature Isle, a special field does not age and its crop does not grow with the turns
		if (registry.AllOf<SpecialField>(field))
		{
			continue;
		}
		// The pass over all fields ages each field as the pass of a town ages its buildings
		if (auto* abode = registry.TryGet<Abode>(field))
		{
			abode->age = statistics::AgedOnePass(abode->age);
		}
		ProcessField(field, turn);
	}
}

void FieldSystem::ProcessField(entt::entity field, uint32_t turn)
{
	auto& registry = Entities();
	auto* data = registry.Valid(field) ? registry.TryGet<Field>(field) : nullptr;
	const auto* transform = data != nullptr ? registry.TryGet<const Transform>(field) : nullptr;
	if (transform == nullptr)
	{
		return;
	}
	// A field that burns does not grow
	if (Locator::fireSystem::has_value() && Locator::fireSystem::value().IsOnFire(field))
	{
		return;
	}
	// In Creature Isle, a field that does not work does not grow
	if (field_crop::MustWork(_workRule) && !(registry.AllOf<Abode>(field) && ecs::villager_home::IsFunctional(field)))
	{
		return;
	}
	// The weather is asked in each pass, because its cells fill when a question first reads them. The alignment of the
	// land is a sum over each player's influence and changes nothing, thus only a pass that grows the crop measures it.
	const auto type = TypeOf(data->type);
	// The weather and the alignment come from the map position of the field, not from where it is drawn.
	const auto place = ecs::thing_map_place::Of(registry, field);
	const bool raining = IsRaining(place, transform->position.y);
	if (field_crop::GrowsInPass(data->crop, type, turn, data->growthTurn))
	{
		field_crop::Pass(data->crop, type, turn, data->growthTurn, LandAlignment(place), raining);
	}
}

void FieldSystem::Update(std::chrono::duration<float, std::milli> gameTime)
{
	const float seconds = frame_pace::Seconds(gameTime);
	auto& registry = Locator::entitiesRegistry::value();
	const auto* drawList = Locator::objectDrawListSystem::has_value() ? &Locator::objectDrawListSystem::value() : nullptr;
	registry.Each<Field>([this, seconds, &registry, drawList](entt::entity entity, Field& field) {
		// The crop moves to its height only in a frame that draws its field. A field out of the land's draw list keeps
		// its height until the frames draw it again.
		if (drawList != nullptr && !drawList->Drawn(registry, entity))
		{
			return;
		}
		if (const auto look = GetLook(field); look.has_value())
		{
			field.height = field_crop::Advance(field.height, look->height, seconds);
		}
	});
}

std::optional<field_crop::Look> FieldSystem::GetLook(const Field& field) const
{
	const auto leastFood =
	    Locator::infoConstants::value().pot.at(static_cast<size_t>(PotInfo::HandFood)).amountPickedUpInitially;
	return field_crop::LookOf(field.crop, TypeOf(field.type), leastFood);
}

field_crop::Activity FieldSystem::GetActivity(entt::entity field) const
{
	const auto& data = Entities().Get<const Field>(field);
	return field_crop::ActivityOf(data.crop, TypeOf(data.type));
}

bool FieldSystem::IsRipe(entt::entity field) const
{
	const auto& data = Entities().Get<const Field>(field);
	return field_crop::IsRipe(data.crop, TypeOf(data.type));
}

std::optional<FieldSystemInterface::FieldChoice> FieldSystem::BestFieldFor(entt::entity town,
                                                                           const map_coords::MapCoords& place) const
{
	const auto* record = Entities().TryGet<const Town>(town);
	if (record == nullptr)
	{
		return std::nullopt;
	}
	const auto& types = Locator::infoConstants::value().fieldType;
	// The newest of equals wins, as fields are weighed newest first
	std::optional<FieldChoice> best;
	float bestScore = 0.0f;
	auto& registry = Entities();
	for (const auto entity : ecs::field_order::FieldsOfTown(registry, static_cast<int>(record->id)))
	{
		if (!registry.AllOf<Transform>(entity))
		{
			continue;
		}
		const auto& field = registry.Get<const Field>(entity);
		const auto& type = types.at(static_cast<size_t>(field.type));
		const float desire = ecs::villager_work::DesireToBeFarmed({.timesSown = field.crop.timesSown,
		                                                           .timesToSow = type.timesToSow,
		                                                           .age = field.crop.age,
		                                                           .ageGrowth = type.ageGrowth,
		                                                           .ageRecolt = type.ageRecolt,
		                                                           .farmers = static_cast<uint32_t>(field.farmers.size()),
		                                                           .maxFarmers = type.maxFarmerInFarm});
		const float score = gutils::GetDistanceModifier(
		                        gutils::GetDistanceInMetres(thing_map_place::Of(registry, entity), place), k_FieldReach) *
		                    desire;
		if (score > bestScore)
		{
			bestScore = score;
			best = FieldChoice {.field = entity, .score = score};
		}
	}
	return best;
}

void FieldSystem::AddFarmer(entt::entity field, entt::entity villager)
{
	auto& farmers = Entities().Get<Field>(field).farmers;
	if (std::ranges::find(farmers, villager) == farmers.end())
	{
		farmers.push_back(villager);
	}
}

void FieldSystem::RemoveFarmer(entt::entity field, entt::entity villager)
{
	std::erase(Entities().Get<Field>(field).farmers, villager);
}

bool FieldSystem::PlantCrop(entt::entity field)
{
	auto& data = Entities().Get<Field>(field);
	return field_crop::PlantCrop(data.crop, TypeOf(data.type));
}

uint32_t FieldSystem::RemoveFood(entt::entity field, float amount)
{
	auto& data = Entities().Get<Field>(field);
	const auto& info = RowOf(data.type);
	const auto harvest = field_crop::RemoveFood(data.crop, TypeOf(data.type), info.ratioBeforeRipe, amount);
	if (harvest.emptied)
	{
		// An emptied field's fire goes out, and its town looks again at what it wants
		if (Locator::fireSystem::has_value())
		{
			Locator::fireSystem::value().SetTemperature(field, 0.0f, entt::null);
		}
		const auto& towns = Entities().Context().towns;
		if (const auto town = towns.find(static_cast<uint32_t>(data.town));
		    data.town >= 0 && town != towns.end() && Locator::townSystem::has_value())
		{
			Locator::townSystem::value().MarkDesiresChanged(town->second);
		}
	}
	return harvest.given;
}

float FieldSystem::BurnFood(entt::entity field, float damage)
{
	const auto& data = Entities().Get<const Field>(field);
	const auto& info = RowOf(data.type);
	// The fire takes the food by the same rules as a farmer or the hand, but nobody gets the food
	static_cast<void>(RemoveFood(field, damage * info.totalFoodInField));
	return data.crop.food / info.totalFoodInField;
}
