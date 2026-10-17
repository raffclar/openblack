/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GamePhysicsHooksWorld.h"

#include "3D/LandIslandInterface.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureRig.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/ObjectPhysics.h"
#include "ECS/PhysicsClasses.h"
#include "ECS/PlayerRelations.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/BuildingDamageSystemInterface.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureHandSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EffectRequestSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/UnderwaterSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/VillagerDroppedLog.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;

namespace
{
/// The game's crush, which hard knocks apply
constexpr size_t k_CrushPreset = 3;
} // namespace

Registry& GamePhysicsHooksWorld::Entities()
{
	return Locator::entitiesRegistry::value();
}

std::optional<float> GamePhysicsHooksWorld::LandHeight(glm::vec2 point) const
{
	if (!Locator::terrainSystem::has_value())
	{
		return std::nullopt;
	}
	// EXPERIMENT (not for merge): with the underwater view on, the sea bed under the sea
	const float land = Locator::terrainSystem::value().GetHeightAt(point);
	return Locator::underwaterSystem::has_value() ? Locator::underwaterSystem::value().FloorAt(point, land) : land;
}

uint32_t GamePhysicsHooksWorld::Turn() const
{
	return Locator::time::has_value() ? Locator::time::value().GetTurn() : 0;
}

GameRandomInterface* GamePhysicsHooksWorld::Random()
{
	return Locator::gameRandom::has_value() ? &Locator::gameRandom::value() : nullptr;
}

bool GamePhysicsHooksWorld::PersonPlays(PlayerNames player) const
{
	return Locator::playerSystem::has_value() && player != PlayerNames::NEUTRAL &&
	       Locator::playerSystem::value().IsHumanPlayer(player);
}

std::optional<PlayerNames> GamePhysicsHooksWorld::OwnPlayer() const
{
	if (!Locator::playerSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
}

bool GamePhysicsHooksWorld::IsAllied(PlayerNames player, PlayerNames other) const
{
	return Locator::playerSystem::has_value() && player != PlayerNames::NEUTRAL && other != PlayerNames::NEUTRAL &&
	       player_relations::IsAlly(Locator::playerSystem::value().AllyStrength(player, other));
}

float GamePhysicsHooksWorld::LifeOf(entt::entity object) const
{
	return world_objects::LifeOf(object);
}

float GamePhysicsHooksWorld::HeightOf(entt::entity object) const
{
	return world_objects::SizeOf(object).height;
}

const GAbodeInfo* GamePhysicsHooksWorld::AbodeInfoOf(entt::entity object) const
{
	return world_objects::AbodeInfoOf(object);
}

bool GamePhysicsHooksWorld::IsToy(entt::entity object) const
{
	return Locator::infoConstants::has_value() &&
	       physics_classes::IsToy(Locator::entitiesRegistry::value(), object, Locator::infoConstants::value());
}

bool GamePhysicsHooksWorld::IsRock(entt::entity object) const
{
	return object_physics::IsRock(object);
}

float GamePhysicsHooksWorld::WeightOf(entt::entity object) const
{
	return Locator::dynamicsSystem::has_value() ? Locator::dynamicsSystem::value().WeightOf(object) : 0.0f;
}

void GamePhysicsHooksWorld::LeaveGhost(entt::entity object)
{
	world_objects::LeaveGhost(object);
}

void GamePhysicsHooksWorld::Remove(entt::entity object)
{
	world_objects::Remove(object);
}

std::optional<magic::EffectValues> GamePhysicsHooksWorld::Crush() const
{
	if (!Locator::magicSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	return magic::EffectValues::From(Locator::infoConstants::value().effect.at(k_CrushPreset));
}

bool GamePhysicsHooksWorld::HasMagic() const
{
	return Locator::magicSystem::has_value();
}

void GamePhysicsHooksWorld::ApplyEffect(entt::entity object, const magic::EffectValues& values,
                                        const magic::EffectSource& source)
{
	if (Locator::magicSystem::has_value())
	{
		Locator::magicSystem::value().ApplyEffectToObject(object, values, source);
	}
}

void GamePhysicsHooksWorld::ShieldImpact(entt::entity shield, entt::entity hitter, float momentum,
                                         std::optional<PlayerNames> player)
{
	if (Locator::magicShieldSystem::has_value())
	{
		Locator::magicShieldSystem::value().Impact(shield, hitter, momentum, player);
	}
}

std::optional<VillagerStates> GamePhysicsHooksWorld::VillagerStateOf(entt::entity villager, bool final) const
{
	const auto* action = Locator::entitiesRegistry::value().TryGet<const LivingAction>(villager);
	if (action == nullptr || !Locator::livingActionSystem::has_value())
	{
		return std::nullopt;
	}
	const auto& living = Locator::livingActionSystem::value();
	return final ? living.VillagerGetFinalState(*action) : living.VillagerGetState(*action, LivingAction::Index::Top);
}

std::optional<uint32_t> GamePhysicsHooksWorld::StartHeartBeamSource(glm::vec3 position, PlayerNames player)
{
	if (!Locator::effectRequestSystem::has_value())
	{
		return std::nullopt;
	}
	auto& effects = Locator::effectRequestSystem::value();
	const auto handle = effects.Start({
	    .type = SpotVisualType::MagicBeamOnCitadel,
	    .position = position,
	    .turns = -1,
	    .player = static_cast<int>(player),
	});
	// The heart fires its beams only from a source that started
	if (!effects.IsRunning(handle))
	{
		return std::nullopt;
	}
	return handle;
}

void GamePhysicsHooksWorld::AddPlasma(uint32_t source, const particles::PlasmaCommand& command)
{
	if (Locator::effectRequestSystem::has_value())
	{
		Locator::effectRequestSystem::value().AddPlasma(source, command);
	}
}

std::vector<model_surface::Triangle> GamePhysicsHooksWorld::DrawnTrianglesOf(entt::entity object) const
{
	return world_objects::DrawnTrianglesOf(object);
}

glm::mat4 GamePhysicsHooksWorld::PlacementOf(entt::entity object) const
{
	return world_objects::PlacementOf(object);
}

void GamePhysicsHooksWorld::PlaySound(entt::id_type sound, glm::vec3 position, entt::entity owner)
{
	if (Locator::sounds::has_value())
	{
		audio::StartGameSoundEffect(sound, {.position = position, .owner = owner});
	}
}

void GamePhysicsHooksWorld::PassOnBlowToBuilding(DynamicsSystemInterface& dynamics, entt::entity building, PhysicsEntry& struck,
                                                 const ImpactInfo& impact)
{
	if (Locator::buildingDamageSystem::has_value())
	{
		Locator::buildingDamageSystem::value().ReactToPassedOnImpact(dynamics, building, struck, impact);
	}
}

void GamePhysicsHooksWorld::StrikeBuilding(DynamicsSystemInterface& dynamics, PhysicsEntry& entry, const ImpactInfo& impact)
{
	if (Locator::buildingDamageSystem::has_value())
	{
		Locator::buildingDamageSystem::value().ReactToImpact(dynamics, entry, impact);
	}
}

void GamePhysicsHooksWorld::StrikeVortex(entt::entity vortex, entt::entity hitter,
                                         const components::DrawnIntoVortex::Flight& flight)
{
	if (Locator::vortexSystem::has_value())
	{
		Locator::vortexSystem::value().StruckBy(vortex, hitter, flight);
	}
}

void GamePhysicsHooksWorld::ScaffoldLetGo(entt::entity scaffold, bool forced)
{
	if (Locator::workshopSystem::has_value())
	{
		Locator::workshopSystem::value().LetGoByHand(scaffold, forced);
	}
}

void GamePhysicsHooksWorld::ScaffoldNotPutDown(entt::entity scaffold)
{
	if (Locator::workshopSystem::has_value())
	{
		Locator::workshopSystem::value().NotPutDownByHand(scaffold);
	}
}

void GamePhysicsHooksWorld::ScaffoldAtRest(entt::entity scaffold, bool fromHand, bool insert)
{
	if (Locator::workshopSystem::has_value())
	{
		Locator::workshopSystem::value().CameToRest(scaffold, fromHand, insert);
	}
}

std::optional<entt::entity> GamePhysicsHooksWorld::PieceAtRest(DynamicsSystemInterface& dynamics, PhysicsEntry* entry,
                                                               entt::entity piece, bool insert)
{
	if (!Locator::buildingDamageSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::buildingDamageSystem::value().PieceAtRest(dynamics, entry, piece, insert);
}

ResourceStoreSystemInterface::ObjectResource GamePhysicsHooksWorld::ResourceOf(entt::entity object) const
{
	return Locator::resourceStoreSystem::has_value() ? Locator::resourceStoreSystem::value().ResourceOf(object)
	                                                 : ResourceStoreSystemInterface::ObjectResource {};
}

bool GamePhysicsHooksWorld::HasStores() const
{
	return Locator::resourceStoreSystem::has_value();
}

bool GamePhysicsHooksWorld::IsStore(entt::entity store, ResourceType type) const
{
	return Locator::resourceStoreSystem::has_value() && Locator::resourceStoreSystem::value().IsStore(store, type);
}

bool GamePhysicsHooksWorld::TakeObject(entt::entity store, entt::entity object, std::optional<PlayerNames> giver)
{
	return Locator::resourceStoreSystem::has_value() && Locator::resourceStoreSystem::value().TakeObject(store, object, giver);
}

uint32_t GamePhysicsHooksWorld::AddToPile(entt::entity pile, ResourceType type, uint32_t amount, bool poisoned)
{
	return Locator::resourceStoreSystem::has_value()
	           ? Locator::resourceStoreSystem::value().AddToPile(pile, type, amount, poisoned)
	           : 0u;
}

void GamePhysicsHooksWorld::AnswerDrop(entt::entity pile, PlayerNames giver)
{
	if (Locator::resourceStoreSystem::has_value())
	{
		Locator::resourceStoreSystem::value().AnswerDrop(pile, giver);
	}
}

void GamePhysicsHooksWorld::CountHelpEvent(uint32_t event)
{
	if (Locator::helpProfileSystem::has_value())
	{
		Locator::helpProfileSystem::value().Trigger(event);
	}
}

void GamePhysicsHooksWorld::SetDying(entt::entity animal)
{
	if (Locator::animalSystem::has_value())
	{
		Locator::animalSystem::value().SetDying(animal);
	}
}

void GamePhysicsHooksWorld::ExitFinalState(entt::entity animal)
{
	if (Locator::animalSystem::has_value())
	{
		Locator::animalSystem::value().ExitFinalState(animal);
	}
}

bool GamePhysicsHooksWorld::HasMinds() const
{
	return Locator::creatureMindSystem::has_value();
}

const creature_mind_tables::Tables* GamePhysicsHooksWorld::MindTables() const
{
	return Locator::creatureMindSystem::has_value() ? Locator::creatureMindSystem::value().GetTables() : nullptr;
}

void GamePhysicsHooksWorld::PlayerDid(size_t deed, glm::vec3 point, entt::entity object, PlayerNames player)
{
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().PlayerDid(deed, point, object, player);
	}
}

void GamePhysicsHooksWorld::UpdateAttitudeFromFeedback(entt::entity creature, float feedback)
{
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().UpdateAttitudeFromFeedback(creature, feedback);
	}
}

void GamePhysicsHooksWorld::ChangeDesireSource(entt::entity creature, uint32_t source, float amount)
{
	if (Locator::creatureMindSystem::has_value())
	{
		Locator::creatureMindSystem::value().ChangeDesireSource(creature, source, amount);
	}
}

bool GamePhysicsHooksWorld::ForceCatch(entt::entity creature, entt::entity object)
{
	if (!Locator::creatureMindSystem::has_value())
	{
		return false;
	}
	Locator::creatureMindSystem::value().ForceCatch(creature, object);
	return true;
}

bool GamePhysicsHooksWorld::HasCreatureBodies() const
{
	return Locator::creatureAnimationSystem::has_value();
}

void GamePhysicsHooksWorld::KickSway(entt::entity creature, glm::vec3 force, glm::vec3 point)
{
	if (Locator::creatureAnimationSystem::has_value())
	{
		Locator::creatureAnimationSystem::value().KickSway(creature, force, point);
	}
}

std::optional<float> GamePhysicsHooksWorld::AnimationDuration(entt::entity creature, size_t animation)
{
	if (!Locator::creatureAnimationSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::creatureAnimationSystem::value().AnimationDuration(creature, animation);
}

std::optional<glm::vec3> GamePhysicsHooksWorld::AnimationTravel(entt::entity creature, size_t animation)
{
	if (!Locator::creatureAnimationSystem::has_value())
	{
		return std::nullopt;
	}
	return Locator::creatureAnimationSystem::value().AnimationTravel(creature, animation);
}

std::optional<float> GamePhysicsHooksWorld::CatchMs(entt::entity creature) const
{
	const auto* body = Locator::entitiesRegistry::value().TryGet<const Creature>(creature);
	if (body == nullptr || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto id = creature::GetRigId(body->species);
	if (!rigs.Contains(id) || !rigs.Handle(id)->actionPoints.has_value())
	{
		return std::nullopt;
	}
	return rigs.Handle(id)->actionPoints->catchMs;
}

bool GamePhysicsHooksWorld::HandHolds(entt::entity creature) const
{
	return Locator::creatureHandSystem::has_value() && Locator::creatureHandSystem::value().IsLocked(creature);
}

bool GamePhysicsHooksWorld::HasCreatureActions() const
{
	return Locator::creatureObjectActionSystem::has_value();
}

bool GamePhysicsHooksWorld::CanBeCaught(entt::entity object) const
{
	return Locator::creatureObjectActionSystem::has_value() && Locator::creatureObjectActionSystem::value().CanBeCaught(object);
}

bool GamePhysicsHooksWorld::FreeToCatch(entt::entity creature) const
{
	// The test is for the first kind of reaction
	if (!Locator::reactionSystem::has_value() ||
	    Locator::reactionSystem::value().IsAvailable(creature, Reaction::FleeFromObject))
	{
		return true;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* spells = registry.TryGet<const CreatureSpells>(creature);
	return spells != nullptr && spells->cheat.has_value();
}

void GamePhysicsHooksWorld::Catch(entt::entity creature, entt::entity object)
{
	if (Locator::creatureObjectActionSystem::has_value())
	{
		Locator::creatureObjectActionSystem::value().Catch(creature, object);
	}
}

void GamePhysicsHooksWorld::StopCreature(entt::entity creature)
{
	if (Locator::creatureAnimationSystem::has_value())
	{
		Locator::creatureAnimationSystem::value().Hurry(creature);
	}
	if (Locator::creatureLocomotionSystem::has_value())
	{
		Locator::creatureLocomotionSystem::value().Stop(creature);
	}
}

void GamePhysicsHooksWorld::DropCarriedLog(DynamicsSystemInterface& dynamics, entt::entity villager,
                                           const DroppedLogStart& start)
{
	villager_dropped_log::Drop(dynamics, villager, start);
}
