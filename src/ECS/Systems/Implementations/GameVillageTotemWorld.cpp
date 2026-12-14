/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "GameVillageTotemWorld.h"

#include <optional>

#include "3D/AllMeshes.h"
#include "3D/CreatureBody.h"
#include "3D/LandIslandInterface.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Temple.h"
#include "ECS/CreatureSight.h"
#include "ECS/Map.h"
#include "ECS/OwnTemple.h"
#include "ECS/Registry.h"
#include "ECS/Systems/FloatingNumberSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/ObjectDrawListSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SoundTagSystemInterface.h"
#include "ECS/VillageTotem.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"
#include "VillagerWorship.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The player's creature: their first, the one they lead
std::optional<entt::entity> PrimaryCreature(PlayerNames player)
{
	if (!Locator::leashSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::leashSystem::value().PlayersCreature(player);
}
} // namespace

ecs::Registry& GameVillageTotemWorld::Entities()
{
	return Locator::entitiesRegistry::value();
}

entt::id_type GameVillageTotemWorld::IconMeshFor(PlayerNames player) const
{
	std::optional<MeshId> creatureIcon;
	const auto& registry = Locator::entitiesRegistry::value();
	if (const auto creature = PrimaryCreature(player); creature.has_value())
	{
		const auto* body = registry.TryGet<const Creature>(*creature);
		const auto& info = Locator::infoConstants::value();
		if (body != nullptr && creature::InfoRow(body->species) < info.creature.size())
		{
			creatureIcon = info.creature.at(creature::InfoRow(body->species)).totemIcon;
		}
	}
	const auto icon = village_totem::IconMesh(creatureIcon);
	return resources::HashIdentifier(icon);
}

ecs::village_totem::WorldInterface::Size GameVillageTotemWorld::SizeOf(entt::entity object) const
{
	const auto size = world_objects::SizeOf(object);
	return {.radius = size.radius, .height = size.height};
}

float GameVillageTotemWorld::LandHeightAt(glm::vec2 point) const
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(point) : 0.0f;
}

bool GameVillageTotemWorld::HeartBuilt(PlayerNames player) const
{
	// The heart of the own temple of the player stands built
	const auto heart = ecs::own_temple::Of(Locator::entitiesRegistry::value(), player);
	return heart != entt::null && Built(heart);
}

float GameVillageTotemWorld::LifeOf(entt::entity object) const
{
	return world_objects::LifeOf(object);
}

bool GameVillageTotemWorld::DrawnThisFrame(entt::entity totem) const
{
	if (!Locator::objectDrawListSystem::has_value() || !Locator::entitiesRegistry::has_value())
	{
		return true;
	}
	return Locator::objectDrawListSystem::value().Drawn(Locator::entitiesRegistry::value(), totem);
}

bool GameVillageTotemWorld::Built(entt::entity building) const
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(building))
	{
		return false;
	}
	const auto* progress = registry.TryGet<const BuildProgress>(building);
	return progress == nullptr || progress->built >= 1.0f;
}

void GameVillageTotemWorld::SetMovingSound(entt::entity totem, bool on)
{
	if (Locator::soundTagSystem::has_value())
	{
		Locator::soundTagSystem::value().SetActive(totem, on);
	}
}

void GameVillageTotemWorld::RingBell(entt::entity totem, glm::vec3 position)
{
	if (!Locator::sounds::has_value())
	{
		return;
	}
	// The bell is the sound of the totem. Its bank plays it once for an owner, so a bell that rings already continues
	// and the new bell does not start. The bell stays at its point.
	const auto bell = audio::StartGameSoundEffect(static_cast<entt::id_type>(audio::SoundId::G_VillageBell),
	                                              {.position = position, .owner = totem, .follows = audio::Follows::Place});
	if (bell != entt::null)
	{
		_bells.insert_or_assign(totem, bell);
	}
}

void GameVillageTotemWorld::EndBell(entt::entity totem)
{
	const auto bell = _bells.find(totem);
	if (bell == _bells.end())
	{
		return;
	}
	if (Locator::sounds::has_value() && Locator::sounds::value().EmitterExists(bell->second))
	{
		Locator::sounds::value().ReleaseEmitterLoop(bell->second);
	}
	_bells.erase(bell);
}

void GameVillageTotemWorld::ReactToHandUsingTotem(entt::entity totem, PlayerNames player, glm::vec3 position)
{
	if (Locator::reactionSystem::has_value())
	{
		// Its time starts as it is made
		Locator::reactionSystem::value().Create({.initiator = totem,
		                                         .type = Reaction::ReactToHandUsingTotem,
		                                         .player = player,
		                                         .position = position,
		                                         .onCast = true});
	}
}

void GameVillageTotemWorld::EmpathiseWithPlayer(PlayerNames player, glm::vec3 position)
{
	creature_sight::EmpathiseWithPlayer(player, CreatureDesires::ToImpress, 0.5f, position);
}

void GameVillageTotemWorld::SeeHandTakeTotem(PlayerNames player)
{
	creature_sight::SeePlayerAction(player, creature_desires::Desire::Impress);
}

void GameVillageTotemWorld::FloatNumber(glm::vec3 position, float value, uint32_t colour)
{
	if (Locator::floatingNumberSystem::has_value())
	{
		Locator::floatingNumberSystem::value().Add(position, value, colour);
	}
}

bool GameVillageTotemWorld::SendCommand(const player_commands::Action& action)
{
	if (!Locator::playerCommandSystem::has_value())
	{
		return false;
	}
	Locator::playerCommandSystem::value().Submit(action);
	return true;
}

void GameVillageTotemWorld::ShareSet(entt::entity town)
{
	ecs::villager_worship::ShareSet(town);
}

void GameVillageTotemWorld::Reinsert(entt::entity totem)
{
	if (Locator::entitiesMap::has_value())
	{
		Locator::entitiesMap::value().Reinsert(totem);
	}
}
