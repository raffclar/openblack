/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstring>

#include <algorithm>
#include <array>
#include <bit>
#include <chrono>
#include <functional>
#include <iterator>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/gtx/vec_swizzle.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/MapCoords.h"
#include "Common/GameRandom.h"
#include "Creature/CreatureTeleportAgendas.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureLocomotion.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Disciple.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/MagicFireBall.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/MiracleImpression.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/PuzzleGame.h"
#include "ECS/Components/ReportedHand.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesire.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Dances.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/PotCall.h"
#include "ECS/ReactionGroups.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Reflection/ComponentReflection.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/MagicShieldSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WallHugRules.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/Impressiveness.h"
#include "Magic/ReactionRules.h"
#include "Magic/ShieldRules.h"
#include "Magic/VillagerReactionRules.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/MapProduction.h"
#include "ECS/Systems/Implementations/FireSystem.h"
#include "ECS/Systems/Implementations/LivingActionSystem.h"
#include "ECS/Systems/Implementations/MagicShieldSystem.h"
#include "ECS/Systems/Implementations/ReactionSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"
#include "ECS/Systems/Implementations/TownSystem.h"
#include "ECS/Systems/Implementations/VillagerCreatureReactions.h"
#include "ECS/Systems/Implementations/VillagerDisciples.h"
#include "ECS/Systems/Implementations/VillagerFire.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/Systems/Implementations/VillagerReactions.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{
/// Every kind of living thing reacts to every kind of reaction
void ReactToEverything(GLivingInfo& info)
{
	std::memset(&info.isReacting, 1, sizeof(info.isReacting));
}

/// Where the miracles are cast, well inside the land's map
const glm::vec3 k_Here(500.0f, 0.0f, 500.0f);

/// One thing flying, its body a small cube, at a speed
class FlyingThing final: public ecs::systems::DynamicsSystemInterface
{
public:
	FlyingThing(entt::entity object, glm::vec3 velocity)
	{
		entry.entity = object;
		physics::Shape cube;
		for (int i = 0; i < 8; ++i)
		{
			cube.points.emplace_back((i & 1) != 0 ? 0.5f : -0.5f, (i & 2) != 0 ? 0.5f : -0.5f, (i & 4) != 0 ? 0.5f : -0.5f);
		}
		cube.faces = {{0, 1, 3}};
		cube.radius = glm::length(glm::vec3(0.5f));
		// A material that keeps part of its spin: a zero share is not a material of the game
		entry.body = std::make_unique<physics::Body>(
		    physics::BodySetup {.scale = 1.0f, .halfHeight = 0.5f, .mass = 1.0f, .material = {.spinKeptPerSecond = 0.5f}},
		    cube);
		entry.body->velocity = velocity;
	}
	[[nodiscard]] PhysicsEntry* Find(entt::entity object) override { return object == entry.entity ? &entry : nullptr; }

	PhysicsEntry entry;
};
/// Dances of one shared group that takes anyone, made without files; remembers the dances it was asked to end
class OneGroupDances final: public ecs::systems::DanceSystemInterface
{
public:
	entt::entity Create(DanceInfo type, const glm::vec3&, entt::entity owner, uint32_t, bool, entt::entity) override
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto dance = registry.Create();
		auto& data = registry.Assign<Dance>(dance);
		data.type = type;
		data.owner = owner;
		data.groups.all.emplace_back();
		data.groups.shared.push_back(0);
		data.groups.roundLength = 100;
		made.push_back(type);
		return dance;
	}
	void Destroy(entt::entity dance) override
	{
		ended.push_back(dance);
		Locator::entitiesRegistry::value().Destroy(dance);
	}
	void ProcessTurn() override {}

	std::vector<DanceInfo> made;
	std::vector<entt::entity> ended;
};
/// Every draw of the game's random numbers is as low as it can be
class AlwaysLowGameRandom final: public GameRandomInterface
{
public:
	uint32_t SyncedRand(uint32_t, DrawSite) override { return 0; }
	float SyncedFloatRand(float, DrawSite) override { return 0.0f; }
	uint32_t LocalRand(int32_t) override { return 0; }
	float LocalFloatRand(float) override { return 0.0f; }
	int32_t CrtRand() override { return 0; }
	void CrtSrand(uint32_t) override {}
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return {}; }
	void SetSeeds(GameRandomSeeds) override {}
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return ParticleRandomStream::None; }
	void SetParticleStream(ParticleRandomStream) override {}
};
/// Every draw of the game's random numbers is as low as it can be, and the synced draws are counted
class CountedGameRandom final: public GameRandomInterface
{
public:
	uint32_t SyncedRand(uint32_t, DrawSite) override
	{
		++draws;
		return 0;
	}
	float SyncedFloatRand(float, DrawSite) override
	{
		++draws;
		return 0.0f;
	}
	uint32_t LocalRand(int32_t) override { return 0; }
	float LocalFloatRand(float) override { return 0.0f; }
	int32_t CrtRand() override { return 0; }
	void CrtSrand(uint32_t) override {}
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return {}; }
	void SetSeeds(GameRandomSeeds) override {}
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return ParticleRandomStream::None; }
	void SetParticleStream(ParticleRandomStream) override {}

	uint32_t draws {0};
};
/// Players where the second player is an ally of the first player, with each alliance the same for the two players
class TwoAllies final: public ecs::systems::PlayerSystemInterface
{
public:
	void RegisterPlayers() override {}
	void AddPlayer(entt::entity /*playerEntity*/) override {}
	[[nodiscard]] std::optional<entt::entity> FindPlayer(PlayerNames /*name*/) const override { return std::nullopt; }
	entt::entity EnsurePlayer(PlayerNames /*name*/) override { return entt::null; }
	void AddCreature(entt::entity /*creature*/) override {}
	[[nodiscard]] std::optional<entt::entity> GetPrimaryCreature(PlayerNames /*name*/) const override { return std::nullopt; }
	void KeepForNextLand() override {}
	void ForgetKept() override {}
	[[nodiscard]] bool KeepAlignmentAt(uint32_t /*turn*/) override { return false; }
	void TakeUpKept(entt::entity /*playerEntity*/) override {}
	[[nodiscard]] float AllyStrength(PlayerNames player, PlayerNames other) const override
	{
		const bool pair = (player == PlayerNames::PLAYER_ONE && other == PlayerNames::PLAYER_TWO) ||
		                  (player == PlayerNames::PLAYER_TWO && other == PlayerNames::PLAYER_ONE);
		return pair ? 1.0f : 0.0f;
	}
};

/// The fights of the creatures: a creature in the fighting list is in a fight, one in the setting up list is not in its
/// duel yet, and one in the duelling list is in its duel
class ListedFights final: public ecs::systems::CreatureFightSystemInterface
{
public:
	void ProcessTurn() override {}
	void Update(std::chrono::duration<float, std::milli> /*gameTime*/) override {}
	StartResult StartFight(entt::entity /*creature*/, entt::entity /*opponent*/) override { return StartResult::Busy; }
	void AbortFight(entt::entity /*creature*/) override {}
	[[nodiscard]] bool IsFighting(entt::entity creature) const override
	{
		return std::ranges::find(fighting, creature) != fighting.end();
	}
	[[nodiscard]] bool IsSettingUpFight(entt::entity creature) const override
	{
		return std::ranges::find(settingUp, creature) != settingUp.end();
	}
	[[nodiscard]] bool IsDuelling(entt::entity creature) const override
	{
		return std::ranges::find(duelling, creature) != duelling.end();
	}
	[[nodiscard]] std::optional<entt::entity> OpponentOf(entt::entity /*creature*/) const override { return std::nullopt; }
	bool QueueMove(entt::entity /*creature*/, const creature_fight::Move& /*move*/, bool /*replace*/) override { return false; }
	void ReleaseCharge(entt::entity /*creature*/, float /*heldMs*/) override {}
	void SetAutoFighting(entt::entity /*creature*/, bool /*autoFight*/) override {}
	[[nodiscard]] bool IsAutoFighting(entt::entity /*creature*/) const override { return false; }
	void Reset() override {}
	[[nodiscard]] std::optional<entt::entity> PlayersFighter() const override { return std::nullopt; }
	bool Press(const glm::vec3& /*rayOrigin*/, const glm::vec3& /*rayDirection*/, creature_fight::Button /*button*/,
	           uint32_t /*milliseconds*/, uint32_t /*turn*/) override
	{
		return false;
	}
	void Release(uint32_t /*milliseconds*/, uint32_t /*turn*/) override {}
	[[nodiscard]] bool IsPressed() const override { return false; }
	[[nodiscard]] std::optional<creature_fight::Tip> HandTip(std::optional<entt::entity> /*under*/) const override
	{
		return std::nullopt;
	}
	bool GestureSpecialMove() override { return false; }
	bool GestureSpell(MagicType /*type*/) override { return false; }
	void KnockOut(entt::entity /*creature*/) override {}
	void ForceFaint(entt::entity /*creature*/) override {}
	void KillPermanently(entt::entity /*creature*/) override {}
	void Resurrect(entt::entity /*creature*/) override {}
	[[nodiscard]] bool IsKnockedOut(entt::entity /*creature*/) const override { return false; }
	[[nodiscard]] std::optional<creature_fight_hud::Values> GetPanel() const override { return std::nullopt; }
	void SetCameraWatches(bool /*enabled*/) override {}
	[[nodiscard]] bool GetCameraWatches() const override { return false; }
	[[nodiscard]] bool IsCameraOnFight() const override { return false; }

	std::vector<entt::entity> fighting;
	std::vector<entt::entity> settingUp;
	std::vector<entt::entity> duelling;
};
/// Records how the reaction system ends the reaction of an animal. It does nothing else.
class FakeAnimals final: public ecs::systems::AnimalSystemInterface
{
public:
	void ProcessTurn() override {}
	bool BeginTurn() override { return true; }
	void AnimalTurn(entt::entity) override {}
	void EndTurn() override {}
	void Update(std::chrono::milliseconds, float) override {}
	void ShowTurnEnd() override {}
	void Reset() override {}
	entt::entity CreateFlock(glm::vec2, float, float) override { return entt::null; }
	entt::entity CreateSpellAnimal(AnimalInfo, glm::vec2, float, uint16_t, PlayerNames, entt::entity, entt::entity) override
	{
		return entt::null;
	}
	entt::entity CreateScriptFlock(int32_t, glm::vec2, glm::vec2, float, float) override { return entt::null; }
	[[nodiscard]] entt::entity FindScriptFlock(int32_t) const override { return entt::null; }
	entt::entity CreateBird(AnimalInfo, glm::vec2, uint32_t, entt::entity) override { return entt::null; }
	void SetFlockTown(entt::entity, entt::entity) override {}
	entt::entity CreateGrazer(AnimalInfo, glm::vec2, uint32_t, entt::entity, entt::entity) override { return entt::null; }
	entt::entity CreateHunter(AnimalInfo, glm::vec2, uint32_t, entt::entity) override { return entt::null; }
	entt::entity CreateScriptAnimal(AnimalInfo, glm::vec2) override { return entt::null; }
	entt::entity CreateStillAnimal(AnimalInfo, glm::vec3, float, float) override { return entt::null; }
	void JoinFlock(entt::entity, entt::entity) override {}
	bool SetScriptState(entt::entity, LivingStates) override { return false; }
	void ScriptMoveTo(entt::entity, glm::vec2) override {}
	[[nodiscard]] std::optional<uint8_t> FinalGameStateOf(entt::entity) const override { return std::nullopt; }
	void SetScale(entt::entity, float) override {}
	[[nodiscard]] float RadiusOf(entt::entity) const override { return 0.0f; }
	[[nodiscard]] glm::vec3 MovementOf(entt::entity) const override { return glm::vec3(0.0f); }
	void SetFlockCentre(entt::entity, glm::vec2) override {}
	void MoveFlockPlace(entt::entity, glm::ivec2) override {}
	entt::entity SeparateIntoOwnFlock(entt::entity) override { return entt::null; }
	void SendToSlaughter(entt::entity, glm::vec2) override {}
	[[nodiscard]] uint16_t SpeedOf(entt::entity) const override { return 0; }
	[[nodiscard]] entt::entity LeaderOf(entt::entity) const override { return entt::null; }
	[[nodiscard]] std::vector<entt::entity> MembersOf(entt::entity) const override { return {}; }
	[[nodiscard]] glm::vec2 GoalOf(entt::entity) const override { return glm::vec2(0.0f); }
	[[nodiscard]] float GoalHeightOf(entt::entity) const override { return 0.0f; }
	void SendBird(entt::entity, glm::vec2, float, bool) override {}
	void SendWolf(entt::entity, glm::vec2, glm::vec2, float) override {}
	void StartFading(entt::entity) override {}
	void KillByEffect(entt::entity, glm::vec3) override {}
	void SetDying(entt::entity) override {}
	[[nodiscard]] bool IsFrighteningToCreature(entt::entity) const override { return false; }
	[[nodiscard]] bool CanPlayerPickUp(entt::entity) const override { return false; }
	[[nodiscard]] std::optional<bool> BirdCanBePickedUpByCreature(entt::entity) const override { return std::nullopt; }
	[[nodiscard]] bool CanBeStompedOnByCreature(entt::entity, float) const override { return false; }
	void StopReaction(entt::entity animal, bool resetState) override
	{
		stops.push_back(resetState);
		stopped.push_back(animal);
	}
	[[nodiscard]] bool IsAvailableForReaction(entt::entity) const override { return available; }
	bool SetupLookAtObject(entt::entity, entt::entity object) override
	{
		lookedAt.push_back(object);
		return true;
	}
	bool SetupGotoFood(entt::entity, entt::entity food) override
	{
		wentTo.push_back(food);
		if (onGotoFood)
		{
			onGotoFood();
		}
		return true;
	}
	[[nodiscard]] uint32_t ReactToFoodPriority(entt::entity, entt::entity, uint32_t tablePriority) const override
	{
		return foodInterests ? tablePriority : 0;
	}

	/// For each end of a reaction, whether the animal goes into the state after the reaction, and which animal stopped
	std::vector<bool> stops;
	std::vector<entt::entity> stopped;
	/// Whether the animal may take up a reaction, and whether food interests it
	bool available {false};
	bool foodInterests {false};
	/// The things that the animal looked at and the food that it went to
	std::vector<entt::entity> lookedAt;
	std::vector<entt::entity> wentTo;
	/// What else occurs when the animal goes to the food, none when it is empty
	std::function<void()> onGotoFood;
};

/// The shields, where one villager has a shield reaction of a priority, and which notes the villagers that leave it
class HeldShield final: public ecs::systems::MagicShieldSystemInterface
{
public:
	HeldShield(entt::entity villager, uint32_t priority)
	    : _villager(villager)
	    , _priority(priority)
	{
	}
	void ProcessTurn() override {}
	void Update(float /*seconds*/) override {}
	void Reset() override {}
	void ShieldStruck(entt::entity /*spell*/, bool /*destroyed*/) override {}
	[[nodiscard]] bool HasObject(entt::entity /*spell*/) const override { return false; }
	[[nodiscard]] std::vector<Avoid> CreatureAvoids(PlayerNames /*creaturePlayer*/, bool /*scripted*/) const override
	{
		return {};
	}
	[[nodiscard]] std::vector<DomeDraw> GetDomes(float /*fraction*/) const override { return {}; }
	[[nodiscard]] std::optional<HeldReaction> HeldReactionOf(entt::entity villager) const override
	{
		if (villager != _villager || std::ranges::find(left, villager) != left.end())
		{
			return std::nullopt;
		}
		return HeldReaction {.type = Reaction::ReactToMagicShield, .priority = _priority};
	}
	void LeaveForOtherReaction(entt::entity villager) override { left.push_back(villager); }

	std::vector<entt::entity> left;

private:
	entt::entity _villager;
	uint32_t _priority;
};
} // namespace

/// Villagers of a town and a creature about a miracle, with made-up reaction tables
class Reactions: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game", "scripting"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::entitiesMap::emplace<MapProduction>();
		Locator::livingActionSystem::emplace<ecs::systems::LivingActionSystem>();
		_info = std::make_unique<InfoConstants>();
		// The fire reaction has a reach, as every reaction of the game's data: a zero reach divides by zero
		auto& fireRow = _info->reaction.at(static_cast<size_t>(Reaction::ReactToFire));
		fireRow.maxReactionDistance = 60.0f;
		fireRow.howImportantIsDistance = 0.25f;
		for (const auto type : {Reaction::LookAtNiceSpell, Reaction::FleeFromSpell, Reaction::ReactToMagicShield,
		                        Reaction::FleeFromObject, Reaction::ReactToHandPickUp, Reaction::ReactToObjectCrushed,
		                        Reaction::ReactToNewBuilding, Reaction::LookAtObject, Reaction::ReactToFood})
		{
			auto& reaction = _info->reaction.at(static_cast<size_t>(type));
			reaction.priority = type == Reaction::FleeFromSpell ? 150 : 120;
			reaction.whetherItImpresses = 1;
			reaction.maxReactionDistance = 60.0f;
			reaction.howImportantIsDistance = 0.25f;
			reaction.numGameTurnsForNormalThingsToReact = 80;
			reaction.numGameTurnsForNormalThingsBeforeReactingAgain = 15;
			reaction.numGameTurnsForCreatureToReact = 80;
			reaction.numGameTurnsForCreatureBeforeReactingAgain = 0;
			reaction.defaultReactionImpressiveMultiplier = 1.0f;
			reaction.additionToTownBoredomMultipliers = 0.25f;
			reaction.minDistanceToRunAwayFromObject = 50.0f;
			reaction.maxDistanceToRunAwayFromObject = 100.0f;
		}
		for (auto& villager : _info->villager)
		{
			ReactToEverything(villager);
			// The town needs share divides by this: zero is not a value of the game's data
			villager.divisorForTownNeedsSpeedMod = 1.0f;
			// What a villager carries is a share of its most: a zero most divides by zero
			villager.maxFoodCarried = villager.maxTraderFoodCarried = 10;
			villager.maxWoodCarried = villager.maxTraderWoodCarried = 10;
			// As every kind of villager in the game's data, they walk in the plain walking state
			villager.moveState = LivingStates::LivingMoveToPos;
		}
		for (auto& creature : _info->creature)
		{
			ReactToEverything(creature);
		}
		// Idling villagers may react; reacting is a state of its own
		auto& idle = _info->villagerStateTable.at(static_cast<size_t>(VillagerStates::DecideWhatToDo));
		idle.availableForReaction = 1;
		idle.isFinalState = 1;
		idle.resumeState = static_cast<int>(VillagerStates::DecideWhatToDo);
		for (const auto state : {VillagerStates::FleeingFromObjectReaction, VillagerStates::LookingAtObjectReaction,
		                         VillagerStates::FleeingAndLookingAtObjectReaction})
		{
			_info->villagerStateTable.at(static_cast<size_t>(state)).availableForReaction = 1;
			_info->villagerStateTable.at(static_cast<size_t>(state)).isReactionState = 1;
		}
		_info->town.populationForUnmodifiedBelief = 30.0f;
		_info->belief.defaultBoredomOfMe = -0.02f;
		Locator::infoConstants::emplace(*_info);

		auto& registry = Locator::entitiesRegistry::value();
		_town = registry.Create();
		// The town's statistics count its three people: two adults and a child
		registry.Assign<TownStats>(_town, TownStats {.adults = 2, .children = 1});
		for (const float x : {0.0f, 5.0f, 200.0f})
		{
			const auto villager = registry.Create();
			registry.Assign<Transform>(villager, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
			registry.Assign<Mobile>(villager);
			auto& component = registry.Assign<Villager>(villager);
			component.town = _town;
			component.life = 1.0f;
			registry.Assign<WallHug>(villager, WallHug {.goalPlace = {0, 0}, .yAngle = 0.0f, .speed = 1.0f});
			registry.Assign<LivingAction>(villager, VillagerStates::DecideWhatToDo, static_cast<uint16_t>(0));
			_villagers.push_back(villager);
		}
		_creature = registry.Create();
		registry.Assign<Transform>(_creature, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Creature>(_creature).owner = PlayerNames::PLAYER_ONE;
		Locator::entitiesMap::value().Sync();
	}
	void TearDown() override
	{
		Locator::reactionSystem::reset();
		Locator::infoConstants::reset();
		Locator::livingActionSystem::reset();
		Locator::entitiesMap::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] static ecs::systems::ReactionSystemInterface::Source Miracle(Reaction type = Reaction::LookAtNiceSpell)
	{
		return {.initiator = static_cast<entt::entity>(1000),
		        .type = type,
		        .player = PlayerNames::PLAYER_ONE,
		        .position = k_Here,
		        .impressiveValue = 2.0f,
		        .power = 1.0f,
		        .balance = ecs::systems::ReactionSystemInterface::Balance::Miracles};
	}

	[[nodiscard]] static VillagerStates StateOf(entt::entity villager)
	{
		return static_cast<VillagerStates>(Locator::entitiesRegistry::value().Get<const LivingAction>(villager).states.at(0));
	}

	/// One game turn as the game plays it: the turn count moves on, each living thing lets go of a reaction that is over
	/// in its own turn, then the reactions take their turn
	void PlayTurn()
	{
		_reactions.StartTurn();
		std::vector<entt::entity> living;
		Locator::entitiesRegistry::value().Each<const LivingReaction>(
		    [&living](entt::entity entity, const LivingReaction&) { living.push_back(entity); });
		for (const auto entity : living)
		{
			_reactions.EndReactionIfOver(entity);
		}
		_reactions.ProcessTurn();
	}

	std::unique_ptr<InfoConstants> _info;
	entt::entity _town {entt::null};
	std::vector<entt::entity> _villagers;
	entt::entity _creature {entt::null};
	ecs::systems::ReactionSystem _reactions;
};

TEST(ReactionRules, MoreUrgentCloserAndToFleeingMore)
{
	using namespace openblack::magic;
	// The kind's priority, the caster taking no notice of its own nice miracle
	EXPECT_EQ(KindPriority(Reaction::LookAtNiceSpell, 120, 0.0f, false), 120u);
	EXPECT_EQ(KindPriority(Reaction::LookAtNiceSpell, 120, 0.0f, true), 0u);
	// Fleeing gains up to a hundred within the urgent reach, by whole steps
	EXPECT_EQ(KindPriority(Reaction::FleeFromSpell, 150, k_FleeUrgencyUnits / 2.0f, false), 200u);
	EXPECT_EQ(KindPriority(Reaction::FleeFromSpell, 150, k_FleeUrgencyUnits, false), 150u);
	EXPECT_EQ(KindPriority(Reaction::FleeFromSpell, 150, 0.0f, true), 0u);
	EXPECT_FLOAT_EQ(FastMapDistance({0.0f, 0.0f, 0.0f}, {10.0f, 0.0f, 4.0f}), 12.0f * k_MapUnitsPerMetre);
	// The distance then counts as for any reaction: close by up to an eighth more
	const villager_reaction::Distance reach {.maxDistance = 60.0f, .importance = 0.25f};
	EXPECT_EQ(villager_reaction::Priority(120, true, reach, 0.0f), 135u);
	EXPECT_EQ(villager_reaction::Priority(120, true, reach, 60.0f), 120u);
	EXPECT_EQ(villager_reaction::Priority(120, true, reach, 61.0f), 0u);
}

TEST(ReactionRules, ADifferentMoreUrgentKindTakesOverOnlyAfterAWhile)
{
	using namespace openblack::magic;
	EXPECT_FALSE(ChangesReaction(Reaction::LookAtNiceSpell, 120, 200, 9));
	EXPECT_TRUE(ChangesReaction(Reaction::LookAtNiceSpell, 120, 200, 10));
	EXPECT_FALSE(ChangesReaction(Reaction::LookAtNiceSpell, 200, 200, 20));
	// Reacting to the hand picking something up, a second is enough
	EXPECT_FALSE(ChangesReaction(Reaction::ReactToHandPickUp, 120, 200, 0));
	EXPECT_TRUE(ChangesReaction(Reaction::ReactToHandPickUp, 120, 200, 1));
	EXPECT_FALSE(ChangesReaction(Reaction::LookAtNiceSpell, 120, 200, 1));
}

TEST(ReactionRules, AFightWatcherGoesBackAtOnceWhenTheFightReactionEnds)
{
	// The end of the fight's reaction sends each watcher back to what it did before, as with the other kinds
	EXPECT_TRUE(ecs::systems::villager_reactions::ActsOut(Reaction::ReactToFight));
	// A reaction that a villager only holds is let go
	EXPECT_FALSE(ecs::systems::villager_reactions::ActsOut(Reaction::ReactToHandPickUp));
}

TEST(ReactionRules, VillagersFleeAwayOrAcrossTheWay)
{
	using namespace openblack::magic;
	using openblack::map_coords::MapCoords;
	const auto flat = [](const MapCoords&) { return 0.0f; };
	// 10 m east of a still thing: 10 m further east. 6553.6 map units are 1 m
	const auto still = FleePlaceFromStill({.x = 65536, .z = 0}, {.x = 0, .z = 0}, k_FleeStep, flat);
	EXPECT_EQ(still.x, 131072);
	EXPECT_EQ(still.z, 0);
	// At the same place as the thing, it stays where it is
	EXPECT_EQ(FleePlaceFromStill({.x = 65536, .z = 7}, {.x = 65536, .z = 7}, k_FleeStep, flat).x, 65536);
	// Something moving north past a villager 5 m to its east: the villager continues east
	const auto moving = FleePlaceFromMoving({.x = 32768, .z = 0, .altitude = 2.5f}, {.x = 0, .z = 0}, {0.0f, 0.0f, 1.0f},
	                                        k_FleeStep, {4.0f, 4.0f});
	EXPECT_EQ(moving.x, 98304);
	EXPECT_EQ(moving.z, 0);
	EXPECT_EQ(moving.altitude, 2.5f);
	EXPECT_TRUE(ComingTowards({0.0f, 0.0f, 10.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}));
	EXPECT_FALSE(ComingTowards({10.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f}));
}

// A thing moves when its velocity has a length, also a velocity only up or down
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, AThingMovesWhenItsVelocityHasALength)
{
	using openblack::magic::Moves;
	EXPECT_FALSE(Moves(glm::vec3(0.0f)));
	EXPECT_TRUE(Moves({0.0f, -1.0f, 0.0f}));
	EXPECT_TRUE(Moves({0.0f, 0.0f, 0.5f}));
}

// From a still thing the step is the run distance divided by the length, then times each axis. The step first made one
// over the length and then times the run distance puts this goal one map unit to the south
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, AFleePointFromAStillThingScalesAsTheGameDoes)
{
	using namespace openblack::magic;
	using openblack::map_coords::MapCoords;
	const MapCoords living {.x = 9625474, .z = 16270908, .altitude = 0.5f};
	const MapCoords thing {.x = 9761024, .z = 16312494};
	// The ground is 1 m high under the villager and 4 m high at the goal
	const auto ground = [&living](const MapCoords& place) { return place.x == living.x ? 1.0f : 4.0f; };
	const auto place = FleePlaceFromStill(living, thing, k_FleeStep, ground);
	EXPECT_EQ(place.x, 9562820);
	EXPECT_EQ(place.z, 16251688);
	// The goal keeps the height of the villager in the world: 1.5 m, which is 2.5 m below the ground there
	EXPECT_EQ(place.altitude, -2.5f);
}

// From a moving thing the goal goes back to map units by times 65536, then divided by 10. Times 6553.6 gives one unit
// more at this place
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, AFleePointFromAMovingThingGoesBackToMapUnitsAsTheGameDoes)
{
	using namespace openblack::magic;
	using openblack::map_coords::MapCoords;
	// A thing that moves only up has no way across the land. Random numbers of 4 add nothing
	const MapCoords living {.x = 8388614, .z = 8388622};
	const auto place = FleePlaceFromMoving(living, {.x = 0, .z = 0}, {0.0f, 1.0f, 0.0f}, k_FleeStep, {4.0f, 4.0f});
	EXPECT_EQ(place.x, 8388614);
	EXPECT_EQ(place.z, 8388622);
	EXPECT_EQ(openblack::map_coords::ToFixed(openblack::map_coords::ToMetres(living.x)), 8388615);
}

// A villager runs from a fire straight away from it by the fire's own distance. The goal keeps the height of the
// villager in the world. A villager that runs from its own fire goes to its map position plus a step, and the goal
// keeps the altitude of the villager above the land
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, AFireFleeGoalKeepsTheHeightOfTheVillager)
{
	using namespace openblack::magic;
	using openblack::map_coords::FromMetres;
	using openblack::map_coords::MapCoords;
	auto living = FromMetres({100.0f, 50.0f});
	living.altitude = 0.25f;
	const auto fire = FromMetres({90.0f, 50.0f});
	// The ground is 2 m high under the villager and 3 m high at the goal
	const auto ground = [&living](const MapCoords& place) { return place.x == living.x ? 2.0f : 3.0f; };
	const auto away = FleePlaceFromStill(living, fire, 7.5f, ground);
	EXPECT_EQ(away.x, openblack::map_coords::ToFixed(107.5f));
	EXPECT_EQ(away.z, living.z);
	// 2.25 m in the world is 0.75 m below the ground at the goal
	EXPECT_EQ(away.altitude, -0.75f);
	// From its own fire: the map units add with no change, far from the corner of the map too
	const MapCoords far {.x = 8090858, .z = 8090858, .altitude = 0.5f};
	const auto own = far + MapCoords {.x = 1000, .z = -2000, .altitude = 0.0f};
	EXPECT_EQ(own.x, 8091858);
	EXPECT_EQ(own.z, 8088858);
	EXPECT_EQ(own.altitude, 0.5f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, AFleeGoalOffTheMapIsNotUsed)
{
	using namespace openblack::magic;
	using openblack::map_coords::FromMetres;
	const auto flat = [](const openblack::map_coords::MapCoords&) { return 0.0f; };
	// Away from a thing that does not move, on the map
	const auto away =
	    FleePlace(FromMetres({100.0f, 50.0f}), FromMetres({90.0f, 50.0f}), glm::vec3(0.0f), std::nullopt, k_FleeStep, flat);
	ASSERT_TRUE(away.has_value());
	EXPECT_EQ(away->x, openblack::map_coords::ToFixed(110.0f));
	EXPECT_EQ(away->z, openblack::map_coords::ToFixed(50.0f));
	// At the west edge, a flight to the west goes off the map
	EXPECT_FALSE(
	    FleePlace(FromMetres({5.0f, 50.0f}), FromMetres({10.0f, 50.0f}), glm::vec3(0.0f), std::nullopt, k_FleeStep, flat)
	        .has_value());
	// Across the way of a moving thing, off the map past the east edge
	EXPECT_FALSE(FleePlace(FromMetres({5115.0f, 50.0f}), FromMetres({5110.0f, 50.0f}), {0.0f, 0.0f, 1.0f},
	                       glm::vec2(4.0f, 4.0f), k_FleeStep, flat)
	                 .has_value());
}

TEST_F(Reactions, VillagersInReachTakeUpANiceMiracleAndBelieveOnce)
{
	_reactions.Create(Miracle());
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* impression = registry.TryGet<const TownImpression>(_town);
	ASSERT_NE(impression, nullptr);
	// The two villagers in reach, the first right by it, the other a little away; the third is too far. Each impression
	// is shared by the town's three people against the thirty its belief is unchanged for.
	// It waits as the town's pending belief until the town's turn
	const float belief = impression->belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE));
	EXPECT_FLOAT_EQ(impression->belief.belief.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)), 0.0f);
	const float share = (30.0f + 0.001f) / (3.0f + 0.001f);
	EXPECT_GT(belief, 2.0f * share);
	EXPECT_LT(belief, 4.0f * share);
	// Each villager's impression tires the town by the belief table's boredom times its share of the town
	EXPECT_FLOAT_EQ(impression->boredom.at(Reaction::LookAtNiceSpell), 1.0f - (2.0f * 0.02f * share));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::LookingAtObjectReaction);
	EXPECT_EQ(StateOf(_villagers[2]), VillagerStates::DecideWhatToDo);
	// Spread again, those reacting already aren't impressed again
	PlayTurn();
	// The town's turn of belief comes in the turn of its player
	_reactions.BelieveInTown(_town);
	const auto& town = registry.Get<const TownImpression>(_town).belief;
	// Believed at the town's turn, no more than its cap
	EXPECT_FLOAT_EQ(town.belief.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)),
	                std::min(belief, openblack::magic::town_belief::k_DefaultCap));
	EXPECT_FLOAT_EQ(town.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)), 0.0f);
}

// The share of the town counts the people of the town at the time of the impression. The statistics of the town that
// its turn counts are not there yet during the land script, as when a new creature spreads its reaction at once.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, TheTownShareCountsItsPeopleBeforeTheTownTurnCountsThem)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.AssignOrReplace<TownStats>(_town, TownStats {});
	_reactions.Create(Miracle());
	const auto* impression = registry.TryGet<const TownImpression>(_town);
	ASSERT_NE(impression, nullptr);
	// Two villagers are in reach. Each impression is a share of the three people of the town, not of no people.
	const float belief = impression->belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE));
	const float share = (30.0f + 0.001f) / (3.0f + 0.001f);
	EXPECT_GT(belief, 2.0f * share);
	EXPECT_LT(belief, 4.0f * share);
	EXPECT_FLOAT_EQ(ecs::systems::villager_reactions::TownShare(_town), share);
}

// A hand that holds the thing stops the spread of its reactions whose kind a hand ends. The reaction stays. It spreads
// again when the hand lets go of the thing.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AReactionOfAThingInTheHandDoesNotSpreadUntilTheHandLetsGo)
{
	// The reactions read the copy of the table that the locator keeps
	_info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell)).whetherReactionFinishesIfInitiatorInHand = 1;
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	const auto id = _reactions.Create(miracle);
	// The far villager comes into the reach after the reaction spread once
	const auto late = _villagers[2];
	registry.Get<Transform>(late).position = k_Here + glm::vec3(3.0f, 0.0f, 0.0f);
	Locator::entitiesMap::value().Sync();
	_reactions.StopSpreadInHand(miracle.initiator);
	ASSERT_TRUE(_reactions.Find(id).has_value());
	EXPECT_FALSE(_reactions.Find(id)->spreads);
	// The reactions take their turns one after another: each one has had its turn after a few turns
	const auto reactsTo = [&registry, late]() {
		const auto* reaction = registry.TryGet<const LivingReaction>(late);
		return reaction != nullptr ? reaction->reaction : 0u;
	};
	for (int i = 0; i < 4; ++i)
	{
		PlayTurn();
	}
	EXPECT_NE(reactsTo(), id);
	// The reaction still ages while it does not spread
	ASSERT_TRUE(_reactions.IsActive(id));
	_reactions.SpreadAgain(miracle.initiator);
	EXPECT_TRUE(_reactions.Find(id)->spreads);
	for (int i = 0; i < 4 && reactsTo() != id; ++i)
	{
		PlayTurn();
	}
	EXPECT_EQ(reactsTo(), id);
}

// A reaction whose kind a hand does not end keeps its spread while the hand holds the thing
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AReactionThatAHandDoesNotEndSpreadsFromTheHand)
{
	// The reactions read the copy of the table that the locator keeps
	_info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell)).whetherReactionFinishesIfInitiatorInHand = 0;
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	const auto id = _reactions.Create(miracle);
	const auto late = _villagers[2];
	registry.Get<Transform>(late).position = k_Here + glm::vec3(3.0f, 0.0f, 0.0f);
	Locator::entitiesMap::value().Sync();
	_reactions.StopSpreadInHand(miracle.initiator);
	EXPECT_TRUE(_reactions.Find(id)->spreads);
	const auto reactsTo = [&registry, late]() {
		const auto* reaction = registry.TryGet<const LivingReaction>(late);
		return reaction != nullptr ? reaction->reaction : 0u;
	};
	for (int i = 0; i < 4 && reactsTo() != id; ++i)
	{
		PlayTurn();
	}
	EXPECT_EQ(reactsTo(), id);
}

TEST_F(Reactions, TheReactionsGoingOnComeBackFromASave)
{
	namespace reflection = openblack::ecs::reflection;
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	const auto id = _reactions.Create(Miracle());
	ASSERT_TRUE(_reactions.Find(id).has_value());
	reflection::BinaryWriter out(context);
	_reactions.SaveState(out);
	// Every value of the reactions goes in, with the things that react to each
	EXPECT_TRUE(out.Unsaved().empty());
	ecs::systems::ReactionSystem loaded;
	const reflection::EntityRemap identity;
	reflection::BinaryReader in(context, out.Bytes(), identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	reflection::BinaryWriter again(context);
	loaded.SaveState(again);
	EXPECT_EQ(again.Bytes(), out.Bytes());
	ASSERT_TRUE(loaded.Find(id).has_value());
	EXPECT_EQ(loaded.Find(id)->age, _reactions.Find(id)->age);
	EXPECT_EQ(loaded.Find(id)->source.type, _reactions.Find(id)->source.type);
}

// The game keeps the reactions in its saved game, but not the reaction that spread last. Its load starts the turns of the
// reactions again from the newest reaction. A world state keeps the reaction that spread last.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, TheLoadOfASavedGameStartsTheTurnsOfTheReactionsAgain)
{
	namespace reflection = openblack::ecs::reflection;
	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	auto& registry = Locator::entitiesRegistry::value();
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	const auto oldest = _reactions.Create(miracle);
	_reactions.Create(miracle);
	const auto newest = _reactions.Create(miracle);
	// The newest spreads in the first turn, the one before it next
	EXPECT_EQ(_reactions.NextToSpread(), std::optional(newest));
	PlayTurn();
	ASSERT_NE(_reactions.NextToSpread(), std::optional(newest));
	const auto next = _reactions.NextToSpread();
	const reflection::EntityRemap identity;

	reflection::BinaryWriter world(context);
	_reactions.SaveState(world);
	ecs::systems::ReactionSystem exact;
	reflection::BinaryReader worldIn(context, world.Bytes(), identity);
	ASSERT_TRUE(exact.LoadState(worldIn));
	EXPECT_EQ(exact.NextToSpread(), next);

	_reactions.SetSavedGameForm(true);
	reflection::BinaryWriter saved(context);
	_reactions.SaveState(saved);
	_reactions.SetSavedGameForm(false);
	// The form of the save changes nothing in the world that saves
	EXPECT_EQ(_reactions.NextToSpread(), next);
	ecs::systems::ReactionSystem loaded;
	loaded.SetSavedGameForm(true);
	reflection::BinaryReader savedIn(context, saved.Bytes(), identity);
	ASSERT_TRUE(loaded.LoadState(savedIn));
	EXPECT_EQ(savedIn.Remaining(), 0u);
	// The saved game keeps what its load gives
	reflection::BinaryWriter again(context);
	loaded.SaveState(again);
	EXPECT_EQ(again.Bytes(), saved.Bytes());
	loaded.SetSavedGameForm(false);
	// Every reaction comes back, and the newest spreads next
	EXPECT_TRUE(loaded.IsActive(oldest));
	EXPECT_EQ(loaded.GetReactions().size(), 3u);
	EXPECT_EQ(loaded.NextToSpread(), std::optional(newest));
}

TEST_F(Reactions, AVillagerTooWeakToWalkTakesUpNoMiracle)
{
	for (auto& villager : _info->villager)
	{
		villager.lifeWhenCrawlsWounded = 0.15f;
	}
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	// The one right by the miracle crawls, the next only limps
	registry.Get<Villager>(_villagers[0]).life = 0.15f;
	registry.Get<Villager>(_villagers[1]).life = 0.2f;
	_reactions.Create(Miracle());
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::LookingAtObjectReaction);
}

TEST_F(Reactions, AVillagerCountedAtWorshipTakesUpNoMiracle)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The one right by the miracle is counted at worship; the next is only on its way to the site
	registry.Assign<Worshipper>(_villagers[0], Worshipper {.atWorship = true});
	registry.Assign<Worshipper>(_villagers[1], Worshipper {.onTheWay = true});
	_reactions.Create(Miracle());
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	const auto* held = registry.TryGet<const LivingReaction>(_villagers[0]);
	EXPECT_TRUE(held == nullptr || held->reaction == 0u);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::LookingAtObjectReaction);
}

TEST_F(Reactions, AVillagerInAFootballMatchTakesUpNoMiracle)
{
	auto& registry = Locator::entitiesRegistry::value();
	// The one right by the miracle is in a match; the next left its match
	registry.Assign<Footballer>(_villagers[0], Footballer {});
	registry.Assign<Footballer>(_villagers[1], Footballer {.inMatch = false});
	_reactions.Create(Miracle());
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	const auto* held = registry.TryGet<const LivingReaction>(_villagers[0]);
	EXPECT_TRUE(held == nullptr || held->reaction == 0u);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::LookingAtObjectReaction);
}

TEST_F(Reactions, AVillagerAtHomeOrInAHandIsImpressedWithoutTakingUpAMiracle)
{
	auto& registry = Locator::entitiesRegistry::value();
	for (const bool home : {true, false})
	{
		const auto villager = _villagers[0];
		registry.Remove<LivingReaction, AtHome, InHand>(villager);
		if (home)
		{
			registry.Assign<AtHome>(villager);
		}
		else
		{
			registry.Assign<InHand>(villager);
		}
		_reactions.Create(Miracle());
		const auto* held = registry.TryGet<const LivingReaction>(villager);
		EXPECT_TRUE(held == nullptr || held->reaction == 0u);
		EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
	}
}

TEST_F(Reactions, VillagersStopAfterTheirTimeAndGoBack)
{
	_reactions.Create(Miracle());
	for (int turn = 0; turn < 100; ++turn)
	{
		PlayTurn();
	}
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(Locator::entitiesRegistry::value().Get<const LivingReaction>(_villagers[0]).reaction, 0u);
}

TEST_F(Reactions, AVillagerLettingGoOfAReactionKeepsWhatItDoesAndWaitsItsTimeFromThen)
{
	for (int turn = 0; turn < 5; ++turn)
	{
		PlayTurn();
	}
	_reactions.Create(Miracle());
	auto& registry = Locator::entitiesRegistry::value();
	ASSERT_NE(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	_reactions.StopReacting(_villagers[0]);
	const auto& state = registry.Get<const LivingReaction>(_villagers[0]);
	EXPECT_EQ(state.reaction, 0u);
	EXPECT_EQ(state.type, Reaction::None);
	// It goes on with what it was doing; only the reaction is let go
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::LookingAtObjectReaction);
	// Its wait before taking up the kind again counts from the fifth turn, when it let go
	const auto& memory = registry.Get<const VillagerReactionMemory>(_villagers[0]).memory;
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::LookAtNiceSpell)), 5u);
}

TEST_F(Reactions, ACreatureWaitsItsTimeFromTheEndOfItsReaction)
{
	for (int turn = 0; turn < 5; ++turn)
	{
		PlayTurn();
	}
	_reactions.Create(Miracle());
	auto& registry = Locator::entitiesRegistry::value();
	ASSERT_NE(registry.Get<const LivingReaction>(_creature).reaction, 0u);
	const auto takenUp = _reactions.CurrentTurn();
	for (int turn = 0; turn < 100 && registry.Get<const LivingReaction>(_creature).reaction != 0; ++turn)
	{
		PlayTurn();
	}
	ASSERT_EQ(registry.Get<const LivingReaction>(_creature).reaction, 0u);
	const auto& memory = registry.Get<const LivingReaction>(_creature).creatureMemory;
	const auto kind = static_cast<uint32_t>(Reaction::LookAtNiceSpell);
	// The memory of the kind comes up to the turn when the reaction ended, after the turn when the creature took it up
	EXPECT_GT(memory.LastReacted(kind), takenUp);
	EXPECT_EQ(memory.LastReacted(kind), _reactions.CurrentTurn());
}

TEST_F(Reactions, AVillagerWaitsItsTimeFromTheEndOfItsReaction)
{
	_reactions.Create(Miracle());
	auto& registry = Locator::entitiesRegistry::value();
	ASSERT_NE(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	uint32_t turns = 0;
	while (registry.Get<const LivingReaction>(_villagers[0]).reaction != 0 && turns < 200)
	{
		PlayTurn();
		++turns;
	}
	ASSERT_EQ(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	// The villager remembers the kind from the turn that the reaction stopped, not from the turn that it started
	const auto& memory = registry.Get<const VillagerReactionMemory>(_villagers[0]).memory;
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::LookAtNiceSpell)), turns);
}

TEST_F(Reactions, AnAnimalWaitsItsTimeFromTheEndOfAReactionThatIsGone)
{
	auto& registry = Locator::entitiesRegistry::value();
	for (int turn = 0; turn < 4; ++turn)
	{
		PlayTurn();
	}
	const auto animal = registry.Create();
	registry.Assign<Transform>(animal, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Animal>(animal);
	auto& state = registry.Assign<LivingReaction>(animal, LivingReaction {.reaction = 999, .type = Reaction::LookAtNiceSpell});
	state.creatureMemory.Record(static_cast<uint32_t>(Reaction::LookAtNiceSpell), 1);
	// The reaction does not exist, so the animal stops it on the next turn
	PlayTurn();
	const auto& after = registry.Get<const LivingReaction>(animal);
	EXPECT_EQ(after.reaction, 0u);
	EXPECT_EQ(after.creatureMemory.LastReacted(static_cast<uint32_t>(Reaction::LookAtNiceSpell)), 5u);
}

TEST_F(Reactions, AnAnimalWhoseReactionIsGoneStaysInItsState)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	const auto animal = registry.Create();
	registry.Assign<Transform>(animal, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Animal>(animal);
	registry.Assign<LivingReaction>(animal, LivingReaction {.reaction = 999, .type = Reaction::FleeFromObject});
	// The reaction does not exist, so the animal lets go of it and keeps its state
	PlayTurn();
	EXPECT_EQ(animals.stops, std::vector<bool> {false});
	Locator::animalSystem::reset();
}

TEST_F(Reactions, AnAnimalWhoseReactionShutsDownGoesIntoTheStateAfterTheReaction)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	const auto id = _reactions.Create(Miracle());
	const auto animal = registry.Create();
	registry.Assign<Transform>(animal, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Animal>(animal);
	registry.Assign<LivingReaction>(animal, LivingReaction {.reaction = id, .type = Reaction::LookAtNiceSpell});
	_reactions.Remove(id);
	EXPECT_EQ(animals.stops, std::vector<bool> {true});
	EXPECT_EQ(registry.Get<const LivingReaction>(animal).reaction, 0u);
	Locator::animalSystem::reset();
}

// Two cows go to the food of a pot. The stop of the food reaction lets both go, and the pot can go after it.
TEST_F(Reactions, TheStopOfAFoodReactionThatCowsHoldLetsThemGo)
{
	auto& registry = Locator::entitiesRegistry::value();
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	animals.foodInterests = true;
	std::vector<entt::entity> cows;
	for (const float x : {10.0f, 30.0f})
	{
		const auto cow = registry.Create();
		registry.Assign<Transform>(cow, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		auto& animal = registry.Assign<Animal>(cow);
		animal.type = AnimalInfo::Cow;
		animal.move.position = {map_coords::ToFixed(k_Here.x + x), map_coords::ToFixed(k_Here.z)};
		cows.push_back(cow);
	}
	const auto pot = registry.Create();
	registry.Assign<Transform>(pot, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Pot>(pot, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	Locator::entitiesMap::value().Sync();
	auto source = Miracle(Reaction::ReactToFood);
	source.initiator = pot;
	const auto id = _reactions.Create(source);
	for (const auto cow : cows)
	{
		ASSERT_EQ(registry.Get<const LivingReaction>(cow).reaction, id);
	}
	_reactions.ProcessTurn();
	_reactions.Remove(id);
	EXPECT_EQ(animals.stops, (std::vector<bool> {true, true}));
	for (const auto cow : cows)
	{
		EXPECT_EQ(registry.Get<const LivingReaction>(cow).reaction, 0u);
	}
	registry.Destroy(pot);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(id));
	Locator::animalSystem::reset();
}

TEST_F(Reactions, AVillagerKeepsTheFireReactionItTookUpAndLetsGoOfItLeavingTheFire)
{
	// The fire's reaction is spread as soon as it is made, before the fire knows it: the villager keeps the one it took
	auto& registry = Locator::entitiesRegistry::value();
	auto& stateTable = _info->villagerStateTable;
	stateTable.at(static_cast<size_t>(VillagerStates::ReactToFire)).isReactionState = 1;
	stateTable.at(static_cast<size_t>(VillagerStates::ReactToFire)).availableForReaction = 1;
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = 7, .type = Reaction::ReactToFire});
	villager_fire::SetupReactToFire(villager, burning, 7);
	EXPECT_EQ(registry.Get<const VillagerFireState>(villager).reaction, 7u);
	EXPECT_EQ(StateOf(villager), VillagerStates::ReactToFire);
	// Leaving the fire for something that isn't a reaction, it lets go of the reaction, so it can take up the fire
	// again in its time
	auto& action = registry.Get<LivingAction>(villager);
	villager_fire::ExitReaction(action, VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.Get<const VillagerFireState>(villager).reaction, 0u);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AVillagerGoingFromAFireToFightItKeepsTheReactionItNeeds)
{
	// Going on to fight the fire, or round it, is another reaction state, so it keeps the reaction those states need
	auto& registry = Locator::entitiesRegistry::value();
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::MoveAroundFire)).isReactionState = 1;
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = 7, .type = Reaction::ReactToFire});
	villager_fire::SetupReactToFire(villager, burning, 7);
	auto& action = registry.Get<LivingAction>(villager);
	EXPECT_FALSE(villager_fire::ExitReaction(action, VillagerStates::MoveAroundFire));
	EXPECT_EQ(registry.Get<const VillagerFireState>(villager).reaction, 7u);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 7u);
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, ADeadVillagerLeavesItsFlockAlsoWhenAScriptControlsIt)
{
	// A script counts the worshippers it lost by the size of their flock: a body that lies dead is no longer a member
	auto& registry = Locator::entitiesRegistry::value();
	const auto first = _villagers[0];
	const auto second = _villagers[1];
	const auto flock = ecs::script_flocks::Create(registry, ecs::script_flocks::PositionOf(registry, first));
	ecs::script_flocks::AddLiving(registry, flock, first);
	ecs::script_flocks::AddLiving(registry, flock, second);
	registry.AssignOrReplace<ScriptControlled>(first);
	villager_fire::Dead(registry.Get<LivingAction>(first));
	EXPECT_EQ(ecs::script_flocks::Size(registry, flock), 1u);
	EXPECT_FALSE(ecs::script_flocks::IsMember(registry, flock, first));
	// The flock goes with its last member
	villager_fire::Dead(registry.Get<LivingAction>(second));
	EXPECT_FALSE(registry.Valid(flock));
}

TEST(VillagerFireRules, AFiremanRememberingNothingDecidesWhatToDoRatherThanStandingStill)
{
	EXPECT_EQ(villager_fire::StateToGoBackTo(VillagerStates::InvalidState), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(villager_fire::StateToGoBackTo(VillagerStates::PutOutFireByBeating), VillagerStates::PutOutFireByBeating);
	EXPECT_EQ(villager_fire::StateToGoBackTo(VillagerStates::DecideWhatToDo), VillagerStates::DecideWhatToDo);
}

TEST_F(Reactions, AFiremanWhoseFiresObjectGoesWithNothingRememberedDecidesWhatToDo)
{
	// Beating a fire in its place, the earlier walk having used up what it remembered, when the object whose fire it
	// reacted to goes
	auto& registry = Locator::entitiesRegistry::value();
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	const auto villager = _villagers[0];
	const auto gone = registry.Create();
	registry.Destroy(gone);
	auto& action = registry.Get<LivingAction>(villager);
	action.states.at(static_cast<size_t>(LivingAction::Index::Top)) = static_cast<uint8_t>(VillagerStates::PutOutFireByBeating);
	action.states.at(static_cast<size_t>(LivingAction::Index::Previous)) = static_cast<uint8_t>(VillagerStates::InvalidState);
	registry.Assign<VillagerFireState>(villager, VillagerFireState {.fire = entt::null, .reactionTarget = gone, .reaction = 7});
	EXPECT_TRUE(villager_fire::ReactionValidate(action));
	EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AFiremanWalkingToAFireThatGoesLeavesTheBlazeAndLetsGoOfItsReaction)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& stateTable = _info->villagerStateTable;
	for (const auto state : {VillagerStates::PutOutFireByBeating, VillagerStates::MoveAroundFire})
	{
		auto& row = stateTable.at(static_cast<size_t>(state));
		row.isFinalState = 1;
		row.isReactionState = 1;
		row.resumeState = static_cast<int>(state);
	}
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Fire>(burning).root = burning;
	registry.Assign<FireGroup>(burning, FireGroup {.members = {burning}, .firemen = {villager}});
	// Walking round the fire to its place to beat it from
	auto& action = registry.Get<LivingAction>(villager);
	action.states = {static_cast<uint8_t>(VillagerStates::MoveToPos), static_cast<uint8_t>(VillagerStates::MoveAroundFire),
	                 static_cast<uint8_t>(VillagerStates::PutOutFireByBeating)};
	registry.Assign<VillagerFireState>(villager, VillagerFireState {.fire = burning, .reactionTarget = burning, .reaction = 7});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = 7, .type = Reaction::ReactToFire});
	villager_fire::StopFireFighting(villager);
	EXPECT_TRUE(registry.Get<const FireGroup>(burning).firemen.empty());
	// It walks on, then decides what to do; leaving the fire state it was heading for lets go of the reaction
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveToPos);
	EXPECT_EQ(static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Final))),
	          VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.Get<const VillagerFireState>(villager).reaction, 0u);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	Locator::fireSystem::reset();
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AFiremanWhoseFireCoolsOnTheWayIsNotLeftAmongTheBlazesFiremen)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& stateTable = _info->villagerStateTable;
	for (const auto state : {VillagerStates::PutOutFireByBeating, VillagerStates::MoveAroundFire})
	{
		auto& row = stateTable.at(static_cast<size_t>(state));
		row.isFinalState = 1;
		row.isReactionState = 1;
		row.resumeState = static_cast<int>(state);
	}
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Fire>(burning).root = burning;
	registry.Assign<FireGroup>(burning, FireGroup {.members = {burning}, .firemen = {villager}});
	const auto reaction = reactions.Create({.initiator = burning, .type = Reaction::ReactToFire, .position = k_Here});
	// Walking round the fire to its place to beat it from, one of the blaze's firemen
	auto& action = registry.Get<LivingAction>(villager);
	action.states = {static_cast<uint8_t>(VillagerStates::MoveToPos), static_cast<uint8_t>(VillagerStates::MoveAroundFire),
	                 static_cast<uint8_t>(VillagerStates::PutOutFireByBeating)};
	registry.Assign<VillagerFireState>(villager,
	                                   VillagerFireState {.fire = burning, .reactionTarget = burning, .reaction = reaction});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = reaction, .type = Reaction::ReactToFire});
	// The fire cools below where the living react to it, so its reaction ends
	reactions.RemoveFrom(burning, Reaction::ReactToFire);
	// The villager goes back the fire's way: the fire states it leaves take it off the firemen, rather than it being left
	// listed while it does something else
	EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
	EXPECT_TRUE(registry.Get<const FireGroup>(burning).firemen.empty());
	EXPECT_EQ(registry.Get<const VillagerFireState>(villager).reaction, 0u);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	Locator::fireSystem::reset();
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AFiremanWithinAStepOfItsPlaceByTheFireGoesOnToBeatIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& stateTable = _info->villagerStateTable;
	for (const auto state : {VillagerStates::PutOutFireByBeating, VillagerStates::MoveAroundFire})
	{
		auto& row = stateTable.at(static_cast<size_t>(state));
		row.isFinalState = 1;
		row.isReactionState = 1;
		row.resumeState = static_cast<int>(state);
	}
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here + glm::vec3(0.0f, 0.0f, 6.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Fire>(burning).root = burning;
	registry.Assign<FireGroup>(burning, FireGroup {.members = {burning}, .firemen = {villager}});
	const auto reaction = reactions.Create({.initiator = burning, .type = Reaction::ReactToFire, .position = k_Here});
	// It goes round the fire to its place to beat it from. The place is 3 and 327 map units from where it stands (500 m,
	// 500 m is 3276800 map units), much less than the 10 cm its walk makes in a turn
	auto& action = registry.Get<LivingAction>(villager);
	action.states = {static_cast<uint8_t>(VillagerStates::MoveAroundFire), static_cast<uint8_t>(VillagerStates::InvalidState),
	                 static_cast<uint8_t>(VillagerStates::PutOutFireByBeating)};
	registry.Assign<VillagerFireState>(
	    villager,
	    VillagerFireState {.fire = burning, .reactionTarget = burning, .reaction = reaction, .walkTarget = {3276803, 3277127}});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = reaction, .type = Reaction::ReactToFire});
	EXPECT_EQ(villager_fire::MoveAroundFire(action), 1u);
	// It is there: on to beating the fire, still one of the blaze's firemen, rather than setting off on a walk to where it
	// stands
	EXPECT_EQ(StateOf(villager), VillagerStates::PutOutFireByBeating);
	EXPECT_EQ(static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Previous))),
	          VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.Get<const FireGroup>(burning).firemen, std::vector<entt::entity> {villager});
	Locator::fireSystem::reset();
	Locator::reactionSystem::reset();
}

// A fireman out of reach finds its place to beat the fire from the map positions of the fire and itself. The place is on
// the line from the fire through the villager, and starts at the exact map position of the burning thing. A trip through
// the metres of the fire would move the place by one map unit.
TEST_F(Reactions, AFiremanFindsItsPlaceByTheFireFromTheMapPositionOfTheFire)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& stateTable = _info->villagerStateTable;
	for (const auto state : {VillagerStates::PutOutFireByBeating, VillagerStates::MoveAroundFire})
	{
		auto& row = stateTable.at(static_cast<size_t>(state));
		row.isFinalState = 1;
		row.isReactionState = 1;
		row.resumeState = static_cast<int>(state);
	}
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	constexpr map_coords::MapCoords k_FirePlace {.x = 25165827, .z = 31457283};
	const auto fireMetres = map_coords::ToMetres(k_FirePlace);
	registry.Assign<Transform>(burning, glm::vec3(fireMetres.x, 0.0f, fireMetres.y), glm::mat3(1.0f), glm::vec3(1.0f));
	ecs::thing_map_place::Keep(registry, burning, k_FirePlace);
	registry.Assign<Fire>(burning).root = burning;
	registry.Assign<MagicFireBall>(burning);
	registry.Assign<FireGroup>(burning, FireGroup {.members = {burning}, .firemen = {villager}});
	// The villager stands 30 m from the fire at higher x, at the same z
	const map_coords::MapCoords villagerPlace {.x = k_FirePlace.x + 30 * 6553 + 18, .z = k_FirePlace.z};
	const auto villagerMetres = map_coords::ToMetres(villagerPlace);
	registry.Get<Transform>(villager).position = glm::vec3(villagerMetres.x, 0.0f, villagerMetres.y);
	ecs::thing_map_place::Keep(registry, villager, villagerPlace);
	const auto reaction = reactions.Create({.initiator = burning, .type = Reaction::ReactToFire, .position = k_Here});
	auto& action = registry.Get<LivingAction>(villager);
	action.states = {static_cast<uint8_t>(VillagerStates::PutOutFireByBeating),
	                 static_cast<uint8_t>(VillagerStates::InvalidState), static_cast<uint8_t>(VillagerStates::InvalidState)};
	registry.Assign<VillagerFireState>(villager,
	                                   VillagerFireState {.fire = burning, .reactionTarget = burning, .reaction = reaction});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = reaction, .type = Reaction::ReactToFire});
	const auto reach = Locator::fireSystem::value().GetReach(burning);
	ASSERT_TRUE(reach.has_value());
	// With no game random numbers, the place is the wider radius and the villager's radius from the fire
	const float radius = std::max(reach->safeRadius, reach->objectRadius) + ecs::world_objects::SizeOf(villager).radius;
	EXPECT_EQ(villager_fire::PutOutFireByBeating(action), 1u);
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveAroundFire);
	const auto target = registry.Get<const VillagerFireState>(villager).walkTarget;
	EXPECT_EQ(target, glm::ivec2(k_FirePlace.x + map_coords::ToFixedGUtils(radius), k_FirePlace.z));
	Locator::fireSystem::reset();
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AVillagerGoesRoundAFireToTheExactMapPositionOfItsWalkTarget)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& stateTable = _info->villagerStateTable;
	for (const auto state : {VillagerStates::PutOutFireByBeating, VillagerStates::MoveAroundFire})
	{
		auto& row = stateTable.at(static_cast<size_t>(state));
		row.isFinalState = 1;
		row.isReactionState = 1;
		row.resumeState = static_cast<int>(state);
	}
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here + glm::vec3(0.0f, 0.0f, 6.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Fire>(burning).root = burning;
	// A fireball of 1 m burns by the fireball table, so the fire has a reach
	registry.Assign<MagicFireBall>(burning);
	registry.Assign<FireGroup>(burning, FireGroup {.members = {burning}, .firemen = {villager}});
	const auto reaction = reactions.Create({.initiator = burning, .type = Reaction::ReactToFire, .position = k_Here});
	// The walk target is 10 m and one map unit from the villager at lower x, and one unit at higher z. Nothing burns
	// on the way, so the walk goes to the target as it is, with no height.
	constexpr glm::ivec2 k_Target {3276800 - 65537, 3276801};
	auto& action = registry.Get<LivingAction>(villager);
	action.states = {static_cast<uint8_t>(VillagerStates::MoveAroundFire), static_cast<uint8_t>(VillagerStates::InvalidState),
	                 static_cast<uint8_t>(VillagerStates::PutOutFireByBeating)};
	registry.Assign<VillagerFireState>(
	    villager, VillagerFireState {.fire = burning, .reactionTarget = burning, .reaction = reaction, .walkTarget = k_Target});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = reaction, .type = Reaction::ReactToFire});
	EXPECT_EQ(villager_fire::MoveAroundFire(action), 1u);
	const auto& wallHug = registry.Get<const WallHug>(villager);
	EXPECT_EQ(wallHug.goalPlace, k_Target);
	EXPECT_FLOAT_EQ(wallHug.goalHeight, 0.0f);
	EXPECT_EQ(registry.Get<const VillagerFireState>(villager).walkTarget, k_Target);
	Locator::fireSystem::reset();
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, GoingIntoANewStateLetsGoOfTheStateItWasWalkingTo)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& living = Locator::livingActionSystem::value();
	auto& action = registry.Get<LivingAction>(_villagers[0]);
	const auto final = [&action] {
		return static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Final)));
	};
	// Setting off on a walk goes into the walk and where it is heading together
	ASSERT_TRUE(
	    living.VillagerSetCurrentAndDestinationState(action, VillagerStates::MoveToPos, VillagerStates::DecideWhatToDo));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::MoveToPos);
	EXPECT_EQ(final(), VillagerStates::DecideWhatToDo);
	// Arriving, it goes into that state and heads for nothing more
	living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::DecideWhatToDo, false);
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(final(), VillagerStates::InvalidState);
	// Any new state lets go of where it was heading, even one that isn't an end in itself
	ASSERT_TRUE(
	    living.VillagerSetCurrentAndDestinationState(action, VillagerStates::MoveToPos, VillagerStates::DecideWhatToDo));
	living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::WaitForCounter, false);
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::WaitForCounter);
	EXPECT_EQ(final(), VillagerStates::InvalidState);
}

TEST_F(Reactions, AFiremanWalkingAwayFromTheFireIsNoLongerOneOfItsFiremen)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& row = _info->villagerStateTable.at(static_cast<size_t>(VillagerStates::PutOutFireByBeating));
	row.isFinalState = 1;
	row.isReactionState = 1;
	row.resumeState = static_cast<int>(VillagerStates::PutOutFireByBeating);
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	Locator::fireSystem::emplace<ecs::systems::FireSystem>();
	const auto villager = _villagers[0];
	const auto burning = registry.Create();
	registry.Assign<Transform>(burning, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Fire>(burning).root = burning;
	registry.Assign<FireGroup>(burning, FireGroup {.members = {burning}, .firemen = {villager}});
	// Beating the fire, it is sent off to walk somewhere and then decide what to do
	auto& action = registry.Get<LivingAction>(villager);
	action.states = {static_cast<uint8_t>(VillagerStates::PutOutFireByBeating),
	                 static_cast<uint8_t>(VillagerStates::InvalidState), static_cast<uint8_t>(VillagerStates::InvalidState)};
	registry.Assign<VillagerFireState>(villager, VillagerFireState {.fire = burning, .reactionTarget = burning, .reaction = 7});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = 7, .type = Reaction::ReactToFire});
	ASSERT_TRUE(villager_home::SetupMoveTo(action, glm::vec2(600.0f, 600.0f), VillagerStates::DecideWhatToDo));
	// Its fire state hears where it is heading, not that it walks, so it leaves the blaze rather than staying listed
	EXPECT_TRUE(registry.Get<const FireGroup>(burning).firemen.empty());
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveToPos);
	EXPECT_EQ(static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Final))),
	          VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.Get<const WallHug>(villager).goalPlace, ecs::wall_hug::ToWhole({600.0f, 600.0f}));
	Locator::fireSystem::reset();
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AVillagerSettingOffOnAWalkNeverStopsForASecondFirst)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& living = Locator::livingActionSystem::value();
	// Every villager that may stop for a second does
	for (const auto state : {VillagerStates::MoveToPos, VillagerStates::DecideWhatToDo})
	{
		_info->villagerStateTable.at(static_cast<size_t>(state)).canPauseForASecond = 1;
	}
	for (auto& villager : _info->villager)
	{
		villager.pauseForASecondChance = 2.0f;
	}
	Locator::infoConstants::emplace(*_info);
	Locator::gameRandom::emplace<AlwaysLowGameRandom>();
	const auto villager = _villagers[0];
	auto& action = registry.Get<LivingAction>(villager);
	const auto final = [&action] {
		return static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Final)));
	};
	// Going into a state plainly, it stops for a second first, then goes on into that state
	action.states.at(static_cast<size_t>(LivingAction::Index::Top)) = static_cast<uint8_t>(VillagerStates::InvalidState);
	living.VillagerSetState(action, LivingAction::Index::Top, VillagerStates::DecideWhatToDo, false);
	EXPECT_EQ(StateOf(villager), VillagerStates::PauseForASecond);
	EXPECT_EQ(final(), VillagerStates::DecideWhatToDo);
	// Setting off on a walk from the pause, it walks at once and keeps where the walk is heading
	ASSERT_TRUE(villager_home::SetupMoveTo(action, glm::vec2(600.0f, 600.0f), VillagerStates::DecideWhatToDo));
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveToPos);
	EXPECT_EQ(final(), VillagerStates::DecideWhatToDo);
	Locator::gameRandom::reset();
}

TEST(ReactionRules, LettingGoOfAKindBringsItUpToNowOnlyWhenRemembered)
{
	openblack::magic::villager_reaction::Memory memory;
	ASSERT_TRUE(memory.MayReactAgain(1, 10, 0));
	memory.Refresh(1, 50);
	EXPECT_EQ(memory.LastReacted(1), 50u);
	// A kind it doesn't remember isn't remembered by letting go of it
	memory.Refresh(2, 60);
	EXPECT_EQ(memory.LastReacted(2), 0u);
}

TEST_F(Reactions, VillagersFleeAFrighteningMiracle)
{
	// A turn in, as a turn of 0 is remembered as not lately
	PlayTurn();
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::FleeingFromObjectReaction);
	// Remembered with the kinds the shields' reactions see
	const auto& memory = Locator::entitiesRegistry::value().Get<const VillagerReactionMemory>(_villagers[0]).memory;
	EXPECT_NE(memory.LastReacted(static_cast<uint32_t>(Reaction::FleeFromSpell)), 0u);
	// Its going takes everyone off it
	_reactions.RemoveFrom(static_cast<entt::entity>(1000));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
}

TEST_F(Reactions, TheCreatureIsImpressedByItsOwnPlayersMiracle)
{
	_reactions.Create(Miracle());
	const auto* impression = Locator::entitiesRegistry::value().TryGet<const CreatureImpression>(_creature);
	ASSERT_NE(impression, nullptr);
	EXPECT_FLOAT_EQ(impression->byOwnPlayer, 2.0f * 4.0f);
	EXPECT_FLOAT_EQ(impression->byOtherCreatures, 0.0f);
}

// A creature a script has told to take no notice, one a script controls, and one with a forced plan that the leash does
// not lead take up no reaction, so aren't impressed by one
TEST_F(Reactions, ACreatureToldToTakeNoNoticeOrBusyWithAForcedPlanIsNotImpressed)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto impressed = [&]() {
		const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
		return impression != nullptr && impression->byOwnPlayer > 0.0f;
	};
	registry.Assign<CreatureReactionsOff>(_creature);
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	registry.Remove<CreatureReactionsOff>(_creature);
	registry.Assign<CreatureMindState>(_creature).planForced = true;
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	// An order on the leash is forced, but the leash leads it
	registry.Get<CreatureMindState>(_creature).leashLead = creature_leash::Lead::Order;
	_reactions.Create(Miracle());
	EXPECT_TRUE(impressed());
	registry.Remove<CreatureMindState>(_creature);
}

// A creature that is asked to fight takes up reactions before its duel. The creature that started the fight takes up
// none in the whole fight.
TEST_F(Reactions, AnAskedCreatureTakesUpReactionsOutOfItsDuelButTheStarterNever)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fights = static_cast<ListedFights&>(Locator::creatureFightSystem::emplace<ListedFights>());
	const auto impressed = [&]() {
		const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
		const bool was = impression != nullptr && impression->byOwnPlayer > 0.0f;
		registry.Remove<CreatureImpression>(_creature);
		return was;
	};
	registry.Assign<CreatureFighting>(_creature, CreatureFighting {.part = CreatureFighting::Part::Asked});
	fights.fighting = {_creature};
	fights.settingUp = {_creature};
	_reactions.Create(Miracle());
	EXPECT_TRUE(impressed());
	// In the duel
	fights.settingUp.clear();
	fights.duelling = {_creature};
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	// The creature that started it, before the duel
	fights.settingUp = {_creature};
	registry.Get<CreatureFighting>(_creature).madeArena = true;
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	registry.Remove<CreatureFighting>(_creature);
	Locator::creatureFightSystem::reset();
}

// The creature that started a fight takes up reactions again after it stops what it did, while its fight continues
TEST_F(Reactions, TheStarterTakesUpReactionsAfterItStopsWhatItDid)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fights = static_cast<ListedFights&>(Locator::creatureFightSystem::emplace<ListedFights>());
	const auto impressed = [&]() {
		const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
		const bool was = impression != nullptr && impression->byOwnPlayer > 0.0f;
		registry.Remove<CreatureImpression>(_creature);
		return was;
	};
	registry.Assign<CreatureFighting>(_creature, CreatureFighting {.madeArena = true});
	fights.fighting = {_creature};
	fights.settingUp = {_creature};
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	registry.Get<CreatureFighting>(_creature).leadEnded = true;
	_reactions.Create(Miracle());
	EXPECT_TRUE(impressed());
	registry.Remove<CreatureFighting>(_creature);
	Locator::creatureFightSystem::reset();
}

// A creature that is asked to fight takes up reactions again after its duel, while its fight continues
TEST_F(Reactions, AnAskedCreatureTakesUpReactionsAfterItsDuel)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& fights = static_cast<ListedFights&>(Locator::creatureFightSystem::emplace<ListedFights>());
	registry.Assign<CreatureFighting>(_creature, CreatureFighting {.part = CreatureFighting::Part::Obeys});
	fights.fighting = {_creature};
	_reactions.Create(Miracle());
	const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
	EXPECT_TRUE(impression != nullptr && impression->byOwnPlayer > 0.0f);
	registry.Remove<CreatureFighting>(_creature);
	Locator::creatureFightSystem::reset();
}

TEST_F(Reactions, ACreatureWithNoLifeOrCarriedByATeleportIsNotImpressed)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto impressed = [&]() {
		const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
		return impression != nullptr && impression->byOwnPlayer > 0.0f;
	};
	registry.Assign<CreatureNeeds>(_creature).needs.life = 0.0f;
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	registry.Remove<CreatureNeeds>(_creature);
	// A stone controls the creature while its plan has a step of the teleport left
	registry.Assign<TeleportTraveller>(_creature);
	auto& mind = registry.Assign<CreatureMindState>(_creature);
	mind.idle.agenda = openblack::creature_mind::AfterTeleport(std::nullopt);
	_reactions.Create(Miracle());
	EXPECT_FALSE(impressed());
	// Once its plan has no step of the teleport left, the stone no longer controls it, at once
	registry.Get<CreatureMindState>(_creature).idle.step = 2;
	_reactions.Create(Miracle());
	EXPECT_TRUE(impressed());
	registry.Remove<TeleportTraveller>(_creature);
	registry.Remove<CreatureMindState>(_creature);
	_reactions.Create(Miracle());
	EXPECT_TRUE(impressed());
}

TEST_F(Reactions, AnotherPlayersMiracleImpressesACreatureNotAtAllWhoeverCastIt)
{
	// Another player's creature cast it: a miracle isn't a creature, so it impresses nothing
	auto& registry = Locator::entitiesRegistry::value();
	const auto other = registry.Create();
	registry.Assign<Creature>(other).owner = PlayerNames::PLAYER_TWO;
	auto source = Miracle(Reaction::FleeFromSpell);
	source.player = PlayerNames::PLAYER_TWO;
	source.casterCreature = other;
	_reactions.Create(source);
	const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
	ASSERT_NE(impression, nullptr);
	EXPECT_FLOAT_EQ(impression->byOwnPlayer, 0.0f);
	EXPECT_FLOAT_EQ(impression->byOtherCreatures, 0.0f);
}

TEST_F(Reactions, AnotherCreatureOfItsPlayerImpressesItAsItsPlayer)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto other = registry.Create();
	registry.Assign<Creature>(other).owner = PlayerNames::PLAYER_ONE;
	auto source = Miracle(Reaction::FleeFromSpell);
	source.casterCreature = other;
	_reactions.Create(source);
	const auto* impression = registry.TryGet<const CreatureImpression>(_creature);
	ASSERT_NE(impression, nullptr);
	EXPECT_GT(impression->byOwnPlayer, 0.0f);
	EXPECT_FLOAT_EQ(impression->byOtherCreatures, 0.0f);
}

TEST_F(Reactions, ACreatureIsNotImpressedByItsOwnMiracle)
{
	auto source = Miracle();
	source.casterCreature = _creature;
	_reactions.Create(source);
	PlayTurn();
	EXPECT_EQ(Locator::entitiesRegistry::value().TryGet<const CreatureImpression>(_creature), nullptr);
}

TEST_F(Reactions, AReactionGoesWithWhatMadeItAndIsFoundWhereItReaches)
{
	const auto id = _reactions.Create(Miracle());
	EXPECT_TRUE(_reactions.HasReaction(static_cast<entt::entity>(1000)));
	EXPECT_EQ(_reactions.ReactionsAt(k_Here + glm::vec3(30.0f, 0.0f, 0.0f)).size(), 1u);
	EXPECT_TRUE(_reactions.ReactionsAt(k_Here + glm::vec3(100.0f, 0.0f, 0.0f)).empty());
	_reactions.Move(id, k_Here + glm::vec3(100.0f, 0.0f, 0.0f), glm::vec3(0.0f), 1.0f);
	EXPECT_EQ(_reactions.ReactionsAt(k_Here + glm::vec3(100.0f, 0.0f, 0.0f)).size(), 1u);
	_reactions.RemoveFrom(static_cast<entt::entity>(1000));
	EXPECT_FALSE(_reactions.HasReaction(static_cast<entt::entity>(1000)));
	EXPECT_TRUE(_reactions.GetReactions().empty());
}

TEST_F(Reactions, TheLandsBalanceScalesHowImpressiveMiraclesAre)
{
	using Balance = ecs::systems::ReactionSystemInterface::Balance;
	_reactions.SetLandBalance(Balance::Miracles, 2.0f);
	_reactions.SetLandBalance(Balance::Things, 3.0f);
	_reactions.Create(Miracle());
	EXPECT_FLOAT_EQ(Locator::entitiesRegistry::value().Get<const CreatureImpression>(_creature).byOwnPlayer,
	                2.0f * 2.0f * 4.0f);
	_reactions.Reset();
	EXPECT_FLOAT_EQ(_reactions.GetLandBalance(Balance::Miracles), 1.0f);
	EXPECT_FLOAT_EQ(_reactions.GetLandBalance(Balance::Things), 1.0f);
}

TEST_F(Reactions, AThingInTheWorldIsScaledByTheThingsBalanceNotTheMiracles)
{
	using Balance = ecs::systems::ReactionSystemInterface::Balance;
	// Land 2 raises both; a thrown rock or a put-down artefact takes the things' balance
	_reactions.SetLandBalance(Balance::Miracles, 2.0f);
	_reactions.SetLandBalance(Balance::Things, 3.0f);
	auto thing = Miracle();
	thing.balance = Balance::Things;
	_reactions.Create(thing);
	EXPECT_FLOAT_EQ(Locator::entitiesRegistry::value().Get<const CreatureImpression>(_creature).byOwnPlayer,
	                3.0f * 2.0f * 4.0f);
}

// A thing in the world impresses by the value of its own table, measured from where the thing is now, in the order of
// the steps of a thing. The value that its reaction was made with is not used.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AThingImpressesByItsOwnTableFromWhereItIsNow)
{
	using Balance = ecs::systems::ReactionSystemInterface::Balance;
	auto& registry = Locator::entitiesRegistry::value();
	// Only the first villager is in reach
	registry.Get<Transform>(_villagers[1]).position = k_Here + glm::vec3(200.0f, 0.0f, 0.0f);
	Locator::entitiesMap::value().Sync();
	_info->pot.at(static_cast<size_t>(PotInfo::FoodPot)).impressiveValue = 0.375f;
	Locator::infoConstants::emplace(*_info);
	_reactions.SetLandBalance(Balance::Things, 3.0f);
	const auto pot = registry.Create();
	registry.Assign<Transform>(pot, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Pot>(pot, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	_reactions.Create({.initiator = pot,
	                   .type = Reaction::LookAtObject,
	                   .player = PlayerNames::PLAYER_ONE,
	                   .position = k_Here + glm::vec3(20.0f, 0.0f, 0.0f),
	                   .impressiveValue = 0.0f,
	                   .balance = Balance::Things});
	const float share = (30.0f + 0.001f) / (3.0f + 0.001f);
	const float value = openblack::magic::ObjectImpressiveValue({.landBalance = 3.0f,
	                                                             .impressiveValue = 0.375f,
	                                                             .reactionMultiplier = 1.0f,
	                                                             .distance = 0.0f,
	                                                             .maxDistance = 60.0f,
	                                                             .boredom = 1.0f,
	                                                             .artefact = 1.0f});
	ASSERT_GT(value, 0.0f);
	const auto& impression = registry.Get<const TownImpression>(_town);
	EXPECT_EQ(impression.belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)), value * share);
}

// An animal is a thing in the world too: it impresses by its row of the animals' table
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AnAnimalImpressesByItsRowOfTheAnimalsTable)
{
	using Balance = ecs::systems::ReactionSystemInterface::Balance;
	auto& registry = Locator::entitiesRegistry::value();
	registry.Get<Transform>(_villagers[1]).position = k_Here + glm::vec3(200.0f, 0.0f, 0.0f);
	Locator::entitiesMap::value().Sync();
	_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)).impressiveValue = 0.25f;
	Locator::infoConstants::emplace(*_info);
	const auto cow = registry.Create();
	registry.Assign<Transform>(cow, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Animal>(cow).type = AnimalInfo::Cow;
	// An animal is where its own map position is, as the turn of the animal keeps it
	ecs::thing_map_place::Keep(registry, cow, map_coords::FromMetres({k_Here.x, k_Here.z}));
	_reactions.Create({.initiator = cow,
	                   .type = Reaction::LookAtObject,
	                   .player = PlayerNames::PLAYER_ONE,
	                   .position = k_Here,
	                   .balance = Balance::Things});
	const float share = (30.0f + 0.001f) / (3.0f + 0.001f);
	const float value = openblack::magic::ObjectImpressiveValue(
	    {.impressiveValue = 0.25f, .distance = 0.0f, .maxDistance = 60.0f, .boredom = 1.0f, .artefact = 1.0f});
	const auto& impression = registry.Get<const TownImpression>(_town);
	EXPECT_EQ(impression.belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)), value * share);
}

// A creature that a reaction of any kind is about impresses by the creature's own value, not by the value of the
// reaction. Here the creature's table makes its value nothing.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, ACreatureImpressesByItsOwnValueInAnyKindOfReaction)
{
	using Balance = ecs::systems::ReactionSystemInterface::Balance;
	_reactions.Create({.initiator = _creature,
	                   .type = Reaction::LookAtObject,
	                   .player = PlayerNames::PLAYER_ONE,
	                   .position = k_Here,
	                   .impressiveValue = 2.0f,
	                   .balance = Balance::Things});
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* impression = registry.TryGet<const TownImpression>(_town);
	ASSERT_NE(impression, nullptr);
	EXPECT_EQ(impression->belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)), 0.0f);
	EXPECT_LT(impression->boredom.at(Reaction::LookAtObject), 1.0f);
}

TEST_F(Reactions, ADancingVillagerNoticesAFlyingThingOnlyWhenItComesAtIt)
{
	auto& reaction = _info->reaction.at(static_cast<size_t>(Reaction::ReactToFlyingObject));
	reaction.priority = 120;
	reaction.whetherItImpresses = 1;
	reaction.maxReactionDistance = 60.0f;
	reaction.numGameTurnsForNormalThingsToReact = 80;
	reaction.numGameTurnsForNormalThingsBeforeReactingAgain = 15;
	reaction.defaultReactionImpressiveMultiplier = 1.0f;
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::PointAtFlyingObjectReaction)).isReactionState = 1;
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	// Every villager dances; the thing flies away from the first and at the second
	for (auto* villager : {_villagers.data(), &_villagers[1], &_villagers[2]})
	{
		registry.Assign<Dancer>(*villager);
	}
	const auto rock = registry.Create();
	registry.Assign<Transform>(rock, k_Here + glm::vec3(2.5f, 3.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	Locator::dynamicsSystem::emplace<FlyingThing>(rock, glm::vec3(1.0f, -1.0f, 0.0f));
	_reactions.Create({.initiator = rock,
	                   .type = Reaction::ReactToFlyingObject,
	                   .player = PlayerNames::PLAYER_ONE,
	                   .position = k_Here + glm::vec3(2.5f, 3.0f, 0.0f),
	                   .impressiveValue = 1.0f});
	const auto reactingTo = [&registry](entt::entity villager) {
		const auto* state = registry.TryGet<const LivingReaction>(villager);
		return state != nullptr ? state->reaction : 0u;
	};
	PlayTurn();
	EXPECT_EQ(reactingTo(_villagers[0]), 0u);
	EXPECT_NE(reactingTo(_villagers[1]), 0u);
	Locator::dynamicsSystem::reset();
}

TEST_F(Reactions, AShieldIsLeftToTheShieldsForVillagersButACreatureTakesItUp)
{
	_reactions.Create(Miracle(Reaction::ReactToMagicShield));
	const auto& registry = Locator::entitiesRegistry::value();
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.TryGet<const LivingReaction>(_villagers[0]), nullptr);
	EXPECT_EQ(registry.Get<const LivingReaction>(_creature).type, Reaction::ReactToMagicShield);
}

TEST_F(Reactions, ACreatureIgnoresAnotherPlayersShield)
{
	auto source = Miracle(Reaction::ReactToMagicShield);
	source.player = PlayerNames::PLAYER_TWO;
	_reactions.Create(source);
	const auto* state = Locator::entitiesRegistry::value().TryGet<const LivingReaction>(_creature);
	EXPECT_TRUE(state == nullptr || state->reaction == 0);
}

// The nice miracle of an ally is as the nice miracle of the creature's own player: the creature keeps the reaction
TEST_F(Reactions, ACreatureTakesUpTheNiceMiracleOfAnAlly)
{
	Locator::playerSystem::emplace<TwoAllies>();
	auto source = Miracle();
	source.player = PlayerNames::PLAYER_TWO;
	_reactions.Create(source);
	const auto* state = Locator::entitiesRegistry::value().TryGet<const LivingReaction>(_creature);
	EXPECT_TRUE(state != nullptr && state->reaction != 0);
	Locator::playerSystem::reset();
}

// The nice miracle of a different player that is not an ally does not change the creature
TEST_F(Reactions, ACreatureIgnoresTheNiceMiracleOfAPlayerThatIsNotAnAlly)
{
	Locator::playerSystem::emplace<TwoAllies>();
	auto source = Miracle();
	source.player = PlayerNames::PLAYER_THREE;
	_reactions.Create(source);
	const auto* state = Locator::entitiesRegistry::value().TryGet<const LivingReaction>(_creature);
	EXPECT_TRUE(state == nullptr || state->reaction == 0);
	Locator::playerSystem::reset();
}

// A nice miracle that a script made with no player is not a miracle of a different player: the creature keeps it
TEST_F(Reactions, ACreatureTakesUpANiceMiracleWithNoPlayer)
{
	auto source = Miracle();
	source.player = PlayerNames::NEUTRAL;
	source.playerless = true;
	_reactions.Create(source);
	const auto* state = Locator::entitiesRegistry::value().TryGet<const LivingReaction>(_creature);
	EXPECT_TRUE(state != nullptr && state->reaction != 0);
}

TEST_F(Reactions, VillagersBusyWithAShieldAreLeftToIt)
{
	Locator::entitiesRegistry::value().Assign<VillagerShieldReaction>(_villagers[0]);
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::FleeingFromObjectReaction);
}

TEST_F(Reactions, AVillagerWithAShieldReactionChangesToAMoreUrgentOneAfterTenSeconds)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<VillagerShieldReaction>(_villagers[0]);
	// It took up the shield reaction at the first turn, ten seconds ago
	auto& memory = registry.Assign<VillagerReactionMemory>(_villagers[0]).memory;
	memory.Record(static_cast<uint32_t>(Reaction::ReactToMagicShield), 0);
	for (uint32_t i = 0; i < 100; ++i)
	{
		_reactions.StartTurn();
	}
	auto& shields = static_cast<HeldShield&>(Locator::magicShieldSystem::emplace<HeldShield>(_villagers[0], 10u));
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::FleeingFromObjectReaction);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).type, Reaction::FleeFromSpell);
	const std::vector<entt::entity> left {_villagers[0]};
	EXPECT_EQ(shields.left, left);
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::FleeFromSpell)), _reactions.CurrentTurn());
	Locator::magicShieldSystem::reset();
}

TEST_F(Reactions, AVillagerKeepsAShieldReactionForTenSecondsOrWhenItIsMoreUrgent)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<VillagerShieldReaction>(_villagers[0]);
	registry.Assign<VillagerShieldReaction>(_villagers[1]);
	for (uint32_t i = 0; i < 100; ++i)
	{
		_reactions.StartTurn();
	}
	// The first took up its shield reaction just now; the second long ago, but its reaction is the more urgent
	registry.Assign<VillagerReactionMemory>(_villagers[0])
	    .memory.Record(static_cast<uint32_t>(Reaction::ReactToMagicShield), _reactions.CurrentTurn());
	auto& shields = static_cast<HeldShield&>(Locator::magicShieldSystem::emplace<HeldShield>(_villagers[0], 10u));
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_TRUE(shields.left.empty());

	auto& urgent = static_cast<HeldShield&>(Locator::magicShieldSystem::emplace<HeldShield>(_villagers[1], 255u));
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::DecideWhatToDo);
	EXPECT_TRUE(urgent.left.empty());
	Locator::magicShieldSystem::reset();
}

TEST_F(Reactions, AVillagerChangesFromAMiracleToAMoreUrgentStandingShieldAfterTenSeconds)
{
	auto& registry = Locator::entitiesRegistry::value();
	// A villager with no town takes the shield's reaction by the table's priority, more urgent than the miracle
	registry.Get<Villager>(_villagers[0]).town = entt::null;
	_info->reaction.at(static_cast<size_t>(Reaction::ReactToMagicShield)).priority = 200;
	Locator::gameRandom::emplace<AlwaysLowGameRandom>();
	auto& reactions = Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& clock = Locator::time::emplace<ecs::systems::TimeSystem>([] { return uint32_t {1000}; });
	reactions.Create(Miracle(Reaction::LookAtNiceSpell));
	ASSERT_EQ(registry.Get<const LivingReaction>(_villagers[0]).type, Reaction::LookAtNiceSpell);
	const auto remembered =
	    registry.Get<const LivingAction>(_villagers[0]).states.at(static_cast<size_t>(LivingAction::Index::Previous));
	// The state it is to end up in lets it react
	registry.Get<LivingAction>(_villagers[0]).states.at(static_cast<size_t>(LivingAction::Index::Final)) =
	    static_cast<uint8_t>(VillagerStates::LookingAtObjectReaction);

	const auto raise = [&registry]() {
		const auto spell = registry.Create();
		auto& miracle = registry.Assign<Spell>(spell);
		miracle.magicType = MagicType::Shield;
		miracle.spellClass = magic::SpellClass::Shield;
		miracle.caster.player = PlayerNames::PLAYER_ONE;
		miracle.castPlace = map_coords::FromMetres({k_Here.x, k_Here.z});
		miracle.magnitude = 30.0f;
	};
	ecs::systems::MagicShieldSystem shields;
	// Less than ten seconds after it took up the miracle, it keeps the miracle
	clock.ResumeAtTurn(reactions.CurrentTurn() + 50, 0);
	raise();
	shields.ProcessTurn();
	EXPECT_EQ(registry.TryGet<const VillagerShieldReaction>(_villagers[0]), nullptr);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).type, Reaction::LookAtNiceSpell);

	// Ten seconds after, it changes to the shield and keeps what it did before the miracle to go back to
	clock.ResumeAtTurn(reactions.CurrentTurn() + 100, 0);
	raise();
	shields.ProcessTurn();
	EXPECT_NE(registry.TryGet<const VillagerShieldReaction>(_villagers[0]), nullptr);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	EXPECT_EQ(registry.Get<const LivingAction>(_villagers[0]).states.at(static_cast<size_t>(LivingAction::Index::Previous)),
	          remembered);

	Locator::time::reset();
	Locator::gameRandom::reset();
}

TEST_F(Reactions, AShieldWhoseObjectTheWorldDestroyedRaisesNoOther)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto spell = registry.Create();
	auto& miracle = registry.Assign<Spell>(spell);
	miracle.magicType = MagicType::Shield;
	miracle.spellClass = magic::SpellClass::Shield;
	miracle.caster.player = PlayerNames::PLAYER_ONE;
	miracle.castPlace = map_coords::FromMetres({k_Here.x, k_Here.z});
	miracle.magnitude = 30.0f;
	ecs::systems::MagicShieldSystem shields;
	shields.ProcessTurn();
	const auto object = shields.ObjectOf(spell);
	ASSERT_NE(object, static_cast<entt::entity>(entt::null));
	EXPECT_TRUE(shields.HasObject(spell));
	EXPECT_FALSE(shields.LostObject(spell));

	// The object goes at once, and the running miracle keeps none
	shields.ObjectDestroyed(object);
	EXPECT_FALSE(registry.Valid(object));
	EXPECT_FALSE(shields.HasObject(spell));
	EXPECT_TRUE(shields.LostObject(spell));
	EXPECT_EQ(shields.ObjectOf(spell), static_cast<entt::entity>(entt::null));
	// It raises no other, and a blow on it does nothing
	shields.ProcessTurn();
	EXPECT_FALSE(shields.HasObject(spell));
	EXPECT_TRUE(shields.LostObject(spell));
	shields.ShieldStruck(spell, true);
	EXPECT_EQ(registry.Size<MagicShield>(), 0u);

	// Once the miracle has gone, the shields forget it
	registry.Destroy(spell);
	shields.ProcessTurn();
	EXPECT_FALSE(shields.LostObject(spell));
}

TEST_F(Reactions, AShieldObjectWithNoMiracleThatTheWorldDestroysGoes)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto spell = registry.Create();
	auto& miracle = registry.Assign<Spell>(spell);
	miracle.magicType = MagicType::PhysicalShield;
	miracle.spellClass = magic::SpellClass::Shield;
	miracle.caster.player = PlayerNames::PLAYER_ONE;
	miracle.castPlace = map_coords::FromMetres({k_Here.x, k_Here.z});
	miracle.magnitude = 30.0f;
	ecs::systems::MagicShieldSystem shields;
	shields.ProcessTurn();
	const auto object = shields.ObjectOf(spell);
	ASSERT_NE(object, static_cast<entt::entity>(entt::null));
	// A dome that fades alone after a script deleted its miracle
	shields.RemoveWithSpell(spell);
	registry.Destroy(spell);
	ASSERT_TRUE(registry.Valid(object));
	shields.ObjectDestroyed(object);
	EXPECT_FALSE(registry.Valid(object));
	EXPECT_FALSE(shields.LostObject(spell));
}

TEST_F(Reactions, AVillagerTellsTheShieldsWhatItReactsToAndLeavesItKeepingWhatItDid)
{
	auto& registry = Locator::entitiesRegistry::value();
	EXPECT_FALSE(_reactions.HeldReactionOf(_villagers[0]).has_value());
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	ASSERT_EQ(StateOf(_villagers[0]), VillagerStates::FleeingFromObjectReaction);
	const auto held = _reactions.HeldReactionOf(_villagers[0]);
	ASSERT_TRUE(held.has_value());
	EXPECT_EQ(held->type, Reaction::FleeFromSpell);
	EXPECT_GT(held->priority, 0u);
	const auto& memory = registry.Get<const VillagerReactionMemory>(_villagers[0]).memory;
	const auto taken = memory.LastReacted(static_cast<uint32_t>(Reaction::FleeFromSpell));
	const auto remembered = registry.Get<const LivingAction>(_villagers[0]).states;
	for (uint32_t i = 0; i < 20; ++i)
	{
		_reactions.StartTurn();
	}
	_reactions.LeaveForOtherReaction(_villagers[0]);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	EXPECT_FALSE(_reactions.HeldReactionOf(_villagers[0]).has_value());
	// What it does and what it did before stay as they were, and so does its memory of the kind
	EXPECT_EQ(registry.Get<const LivingAction>(_villagers[0]).states, remembered);
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::FleeFromSpell)), taken);
}

TEST_F(Reactions, OnlyAMateToBeWaitsForAVillagerHeldInTheHandAndOnlyWhileItIsNear)
{
	auto& info = *_info;
	// Women are housewives and men foresters; both of an age to make love
	for (auto& row : info.villager)
	{
		row.villagerNumber = VillagerNumber::Trader;
	}
	info.villager.at(0).villagerNumber = VillagerNumber::Housewife;
	info.villager.at(0).sex = SexType::Female;
	info.villager.at(1).villagerNumber = VillagerNumber::Forester;
	info.villager.at(1).sex = SexType::Male;
	for (const size_t row : {0u, 1u})
	{
		info.villager.at(row).startHavingSexAge = 0;
		info.villager.at(row).stopHavingSexAge = 100;
	}
	// The game weighs this reaction by the breeder's row
	info.reaction.at(static_cast<size_t>(Reaction::ReactToBreeder)).priority = 140;
	auto& inHand = info.reaction.at(static_cast<size_t>(Reaction::ReactToVillagerInHand));
	inHand.maxReactionDistance = 20.0f;
	inHand.numGameTurnsForNormalThingsToReact = 1000;
	inHand.numGameTurnsForCreatureToReact = 1000;
	info.villagerStateTable.at(static_cast<size_t>(VillagerStates::InHand)).isFinalState = 1;
	info.villagerStateTable.at(static_cast<size_t>(VillagerStates::WaitForMate)).isReactionState = 1;
	Locator::infoConstants::emplace(info);

	auto& registry = Locator::entitiesRegistry::value();
	// A man of the town held in the hand right by the first two villagers; the second is a man too
	const auto held = registry.Create();
	registry.Assign<Transform>(held, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	auto& man = registry.Assign<Villager>(held);
	man.town = _town;
	man.number = VillagerNumber::Forester;
	registry.Assign<LivingAction>(held, VillagerStates::InHand, static_cast<uint16_t>(0));
	registry.Get<Villager>(_villagers[1]).number = VillagerNumber::Forester;

	const auto id = _reactions.Create(
	    {.initiator = held, .type = Reaction::ReactToVillagerInHand, .player = PlayerNames::PLAYER_ONE, .position = k_Here});
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::WaitForMate);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(StateOf(_villagers[2]), VillagerStates::DecideWhatToDo);
	// The creature takes no notice of it
	const auto* creature = registry.TryGet<const LivingReaction>(_creature);
	EXPECT_TRUE(creature == nullptr || creature->reaction != id);

	// Carried out of her reach, the reaction follows him and she stops waiting
	registry.Get<Transform>(held).position = k_Here + glm::vec3(0.0f, 0.0f, 30.0f);
	PlayTurn();
	ASSERT_TRUE(_reactions.Find(id).has_value());
	EXPECT_EQ(_reactions.Find(id)->source.position, k_Here + glm::vec3(0.0f, 0.0f, 30.0f));
	ecs::systems::villager_reactions::WaitForMate(registry.Get<LivingAction>(_villagers[0]));
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
}

TEST_F(Reactions, OnlyOneVillagerAtATimeTakesTheCallOfABreeder)
{
	auto& info = *_info;
	// Women are housewives and men foresters; both of an age to make love
	for (auto& row : info.villager)
	{
		row.villagerNumber = VillagerNumber::Trader;
	}
	info.villager.at(0).villagerNumber = VillagerNumber::Housewife;
	info.villager.at(0).sex = SexType::Female;
	info.villager.at(1).villagerNumber = VillagerNumber::Forester;
	info.villager.at(1).sex = SexType::Male;
	for (const size_t row : {0u, 1u})
	{
		info.villager.at(row).startHavingSexAge = 0;
		info.villager.at(row).stopHavingSexAge = 100;
	}
	auto& call = info.reaction.at(static_cast<size_t>(Reaction::ReactToBreeder));
	call.priority = 140;
	call.maxReactionDistance = 60.0f;
	call.numGameTurnsForNormalThingsToReact = 1000;
	call.numGameTurnsForCreatureToReact = 1000;
	auto& reacting = info.villagerStateTable.at(static_cast<size_t>(VillagerStates::ReactToBreeder));
	reacting.isReactionState = 1;
	reacting.availableForReaction = 1;
	Locator::infoConstants::emplace(info);

	auto& registry = Locator::entitiesRegistry::value();
	// A man of the town calls between the first two villagers, two women
	const auto breeder = registry.Create();
	registry.Assign<Transform>(breeder, k_Here + glm::vec3(2.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& man = registry.Assign<Villager>(breeder);
	man.town = _town;
	man.number = VillagerNumber::Forester;
	man.sex = Villager::Sex::MALE;
	registry.Assign<LivingAction>(breeder, VillagerStates::BreederDisciple, static_cast<uint16_t>(0));
	for (const auto woman : {_villagers[0], _villagers[1]})
	{
		registry.Get<Villager>(woman).sex = Villager::Sex::FEMALE;
	}

	const auto id = _reactions.Create(
	    {.initiator = breeder, .type = Reaction::ReactToBreeder, .player = PlayerNames::PLAYER_ONE, .position = k_Here});
	// Both women can take the call, but the first to take it keeps it from the other
	const auto inTheCall = std::ranges::count_if(std::array {_villagers[0], _villagers[1]}, [&](entt::entity villager) {
		const auto* state = registry.TryGet<const LivingReaction>(villager);
		return state != nullptr && state->reaction == id;
	});
	EXPECT_EQ(inTheCall, 1);
	EXPECT_EQ(ecs::reaction_groups::MembersOf(registry, id), 1u);
	// The next turns do not give the call to the other woman while the first is in it
	PlayTurn();
	PlayTurn();
	EXPECT_EQ(ecs::reaction_groups::MembersOf(registry, id), 1u);
	// The breeder does not heed its own call
	const auto* own = registry.TryGet<const LivingReaction>(breeder);
	EXPECT_TRUE(own == nullptr || own->reaction != id);
}

TEST_F(Reactions, AVillagerThatEndsItsOwnCallAsItTakesUpAReactionDoesNotChangeTheSpread)
{
	auto& breeding = _info->villagerStateTable.at(static_cast<size_t>(VillagerStates::BreederDisciple));
	breeding.availableForReaction = 1;
	breeding.isFinalState = 1;
	_info->reaction.at(static_cast<size_t>(Reaction::ReactToBreeder)).maxReactionDistance = 60.0f;
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();

	// Two villagers stand in one map cell. The first that the spread reaches is a breeder that calls.
	const auto& cell = Locator::entitiesMap::value().GetMobileInGridCell(MapInterface::GetGridCell(glm::xz(k_Here)));
	std::vector<entt::entity> inCell;
	std::ranges::copy_if(cell, std::back_inserter(inCell),
	                     [&registry](entt::entity entity) { return registry.AllOf<Villager>(entity); });
	ASSERT_EQ(inCell.size(), 2u);
	const auto breeder = inCell.at(0);
	const auto second = inCell.at(1);
	registry.Get<LivingAction>(breeder).states.at(0) = static_cast<uint8_t>(VillagerStates::BreederDisciple);

	// With no strength, a reaction reaches no cell when it starts
	const auto call =
	    reactions.Create({.initiator = breeder, .type = Reaction::ReactToBreeder, .position = k_Here, .strength = 0.0f});
	// The thing of the two other reactions stays, so that their turns come
	const auto thing = registry.Create();
	registry.Assign<Transform>(thing, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	auto source = Miracle();
	source.initiator = thing;
	source.strength = 0.0f;
	const auto miracle = reactions.Create(source);
	const auto newer = reactions.Create(source);
	reactions.Move(miracle, k_Here, glm::vec3(0.0f), 1.0f);
	// The newest reaction has the first turn and the miracle has the second turn
	reactions.ProcessTurn();
	reactions.ProcessTurn();

	// The breeder stopped its call, which is older in the list. Both villagers react to the miracle.
	EXPECT_FALSE(reactions.IsActive(call));
	EXPECT_TRUE(reactions.IsActive(newer));
	for (const auto villager : {breeder, second})
	{
		const auto* state = registry.TryGet<const LivingReaction>(villager);
		ASSERT_NE(state, nullptr);
		EXPECT_EQ(state->reaction, miracle);
	}
	EXPECT_TRUE(reactions.Find(miracle)->firstTaken.has_value());
	EXPECT_FALSE(reactions.Find(newer)->firstTaken.has_value());
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, NewReactionsDuringASpreadDoNotChangeTheSpread)
{
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	animals.foodInterests = true;
	auto& registry = Locator::entitiesRegistry::value();
	std::vector<entt::entity> herd;
	for (const float x : {1.0f, 2.0f, 3.0f})
	{
		const auto animal = registry.Create();
		registry.Assign<Transform>(animal, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		auto& cow = registry.Assign<Animal>(animal);
		cow.type = AnimalInfo::Cow;
		cow.move.position = {map_coords::ToFixed(k_Here.x + x), map_coords::ToFixed(k_Here.z)};
		herd.push_back(animal);
	}
	Locator::entitiesMap::value().Sync();
	// Each animal that goes to the food makes many reactions that reach no cell
	animals.onGotoFood = [this] {
		auto other = Miracle();
		other.strength = 0.0f;
		for (int i = 0; i < 100; ++i)
		{
			_reactions.Create(other);
		}
	};
	const auto food = _reactions.Create(Miracle(Reaction::ReactToFood));
	EXPECT_EQ(animals.wentTo.size(), herd.size());
	for (const auto animal : herd)
	{
		const auto* state = registry.TryGet<const LivingReaction>(animal);
		ASSERT_NE(state, nullptr);
		EXPECT_EQ(state->reaction, food);
		EXPECT_EQ(state->type, Reaction::ReactToFood);
	}
	Locator::animalSystem::reset();
}

TEST_F(Reactions, AReactionThatEndsDuringItsOwnSpreadStillReachesTheRest)
{
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	animals.foodInterests = true;
	auto& registry = Locator::entitiesRegistry::value();
	for (const float x : {1.0f, 2.0f})
	{
		const auto animal = registry.Create();
		registry.Assign<Transform>(animal, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		auto& cow = registry.Assign<Animal>(animal);
		cow.type = AnimalInfo::Cow;
		cow.move.position = {map_coords::ToFixed(k_Here.x + x), map_coords::ToFixed(k_Here.z)};
	}
	Locator::entitiesMap::value().Sync();
	const auto source = Miracle(Reaction::ReactToFood);
	animals.onGotoFood = [this, &source] { _reactions.RemoveFrom(source.initiator); };
	const auto food = _reactions.Create(source);
	// The spread continues after the first animal ends the reaction, thus the second animal also goes to the food
	EXPECT_FALSE(_reactions.IsActive(food));
	EXPECT_EQ(animals.wentTo.size(), 2u);
	Locator::animalSystem::reset();
}

TEST(ReactionRules, MostReactionsTimeOutButNotFleeingNorImpressedByMiracles)
{
	using namespace openblack::magic;
	EXPECT_TRUE(TimesOut(Reaction::LookAtNiceSpell));
	EXPECT_TRUE(TimesOut(Reaction::ReactToObjectCrushed));
	EXPECT_FALSE(TimesOut(Reaction::FleeFromSpell));
	EXPECT_FALSE(TimesOut(Reaction::ReactToImpressiveSpell));
	// Its time starts with its stamp: none, never
	EXPECT_FALSE(TimedOut(Reaction::LookAtNiceSpell, std::nullopt, 500, 80));
	EXPECT_FALSE(TimedOut(Reaction::LookAtNiceSpell, 10, 90, 80));
	EXPECT_TRUE(TimedOut(Reaction::LookAtNiceSpell, 10, 91, 80));
	EXPECT_FLOAT_EQ(StartingReach(true, 60.0f), 1.0f);
	EXPECT_FLOAT_EQ(StartingReach(false, 60.0f), 60.0f);
}

TEST(ShieldRules, WhatIsSurelyWithinAShield)
{
	using namespace openblack::magic::shield;
	EXPECT_TRUE(WithinSpiritualShield({0.0f, 0.0f, 0.0f}, 10.0f, {6.0f, 0.0f, 7.9f}));
	EXPECT_FALSE(WithinSpiritualShield({0.0f, 0.0f, 0.0f}, 10.0f, {6.0f, 0.0f, 8.0f}));
	const DomeVolume dome {.radius = 20.0f, .height = 10.0f};
	EXPECT_TRUE(WithinPhysicalShield(dome, {0.0f, 10.0f}, 4.9f));
	EXPECT_FALSE(WithinPhysicalShield(dome, {10.0f, 0.0f}, 5.0f));
	EXPECT_FALSE(WithinPhysicalShield(dome, {12.0f, 16.0f}, 0.0f));
	// The cone is the height less its share: at this point the height times one less the share is one float lower
	const glm::vec2 edge {std::bit_cast<float>(0x3FF0C7DEu), std::bit_cast<float>(0x413DD33Du)};
	EXPECT_TRUE(WithinPhysicalShield(dome, edge, std::bit_cast<float>(0x407F9B73u)));
}

// A script makes a thing for the living around it to run from: the villagers near it flee as from a frightening miracle
TEST_F(Reactions, VillagersFleeAThingToFlee)
{
	PlayTurn();
	_reactions.Create({.initiator = _creature,
	                   .type = Reaction::FleeFromObject,
	                   .player = PlayerNames::NEUTRAL,
	                   .position = k_Here,
	                   .playerless = true});
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::FleeingFromObjectReaction);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::FleeingFromObjectReaction);
	// Out of its reach
	EXPECT_EQ(StateOf(_villagers[2]), VillagerStates::DecideWhatToDo);
}

// A creature's reaction goes where the creature goes, moving the way it faces
TEST_F(Reactions, ACreaturesReactionFollowsIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& locomotion = registry.Assign<CreatureLocomotion>(_creature);
	locomotion.started = true;
	locomotion.heading = GameHeading(1.0f);
	const auto id = _reactions.Create({.initiator = _creature,
	                                   .type = Reaction::FleeFromObject,
	                                   .player = PlayerNames::NEUTRAL,
	                                   .position = k_Here,
	                                   .playerless = true});
	const glm::vec3 moved = k_Here + glm::vec3(20.0f, 0.0f, -10.0f);
	registry.Get<Transform>(_creature).position = moved;
	PlayTurn();
	const auto reaction = _reactions.Find(id);
	ASSERT_TRUE(reaction.has_value());
	EXPECT_EQ(reaction->source.position, moved);
	const auto facing = creature_locomotion::DirectionOf(GameHeading(1.0f)) * 10.0f;
	EXPECT_FLOAT_EQ(reaction->velocity.x, facing.x);
	EXPECT_FLOAT_EQ(reaction->velocity.y, 0.0f);
	EXPECT_FLOAT_EQ(reaction->velocity.z, facing.y);
}

namespace
{
/// Two map positions far from the corner of the map, 131072 map units (20 metres) apart along x. Metres cannot keep the
/// first: it becomes one map unit less in metres and back.
constexpr map_coords::MapCoords k_FarVillager {.x = 0x01000005, .z = 0x00800000};
constexpr map_coords::MapCoords k_FarReaction {.x = 0x00FE0005, .z = 0x00800000};

glm::vec3 MetresOf(const map_coords::MapCoords& place)
{
	return {map_coords::ToMetres(place.x), 0.0f, map_coords::ToMetres(place.z)};
}
} // namespace

// The spread distance is half the sum of the distances along each axis. The game measures it from the whole map units of
// the two map positions. A distance through metres is one map unit wrong here, and the reaction does not reach.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, TheSpreadDistanceTakesTheWholeMapUnitsOfBothPlaces)
{
	ASSERT_NE(map_coords::ToFixed(map_coords::ToMetres(k_FarVillager.x)), k_FarVillager.x);
	const float distance = magic::villager_reaction::SpreadDistance(k_FarVillager, k_FarReaction);
	EXPECT_EQ(distance, 10.0f);
	EXPECT_TRUE(magic::villager_reaction::PassesReachGate(true, 10.0f, distance));
	const float throughMetres =
	    magic::villager_reaction::SpreadDistance(map_coords::ToMetres(k_FarVillager), map_coords::ToMetres(k_FarReaction));
	EXPECT_GT(throughMetres, 10.0f);
	EXPECT_FALSE(magic::villager_reaction::PassesReachGate(true, 10.0f, throughMetres));
}

// A villager far from the corner of the map is at the edge of the reach of a miracle, by whole map units. It takes up the
// miracle, as in the game.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerFarFromTheCornerAtTheEdgeOfTheReachTakesUpTheMiracle)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[2];
	registry.Get<Transform>(villager).position = MetresOf(k_FarVillager);
	ecs::thing_map_place::Keep(registry, villager, k_FarVillager);
	Locator::entitiesMap::value().Sync();
	// The table lets the miracle reach 10 metres, and its spread goes over the cells to 60 metres
	_info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell)).maxReactionDistance = 10.0f;
	Locator::infoConstants::emplace(*_info);
	auto miracle = Miracle();
	miracle.position = MetresOf(k_FarReaction);
	miracle.reach = 60.0f;
	ASSERT_EQ(map_coords::FromMetres({miracle.position.x, miracle.position.z}), k_FarReaction);
	_reactions.Create(miracle);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
}

// A reaction that follows its thing keeps the map position of the thing, which metres cannot keep far from the corner.
// A save keeps this map position. A save from before the map positions still loads, and the reaction then measures from
// its metres.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AReactionThatFollowsItsThingKeepsItsMapPositionAlsoInASave)
{
	namespace reflection = openblack::ecs::reflection;
	auto& registry = Locator::entitiesRegistry::value();
	registry.Get<Transform>(_creature).position = MetresOf(k_FarVillager);
	ecs::thing_map_place::Keep(registry, _creature, k_FarVillager);
	const auto id = _reactions.Create({.initiator = _creature,
	                                   .type = Reaction::FleeFromObject,
	                                   .player = PlayerNames::NEUTRAL,
	                                   .position = k_Here,
	                                   .playerless = true});
	PlayTurn();
	const auto reaction = _reactions.Find(id);
	ASSERT_TRUE(reaction.has_value());
	EXPECT_EQ(reaction->mapPlace, std::optional(k_FarVillager));

	entt::meta_ctx context;
	reflection::RegisterComponents(context);
	reflection::BinaryWriter out(context);
	_reactions.SaveState(out);
	const reflection::EntityRemap identity;
	{
		ecs::systems::ReactionSystem loaded;
		reflection::BinaryReader in(context, out.Bytes(), identity);
		ASSERT_TRUE(loaded.LoadState(in));
		EXPECT_EQ(in.Remaining(), 0u);
		ASSERT_TRUE(loaded.Find(id).has_value());
		EXPECT_EQ(loaded.Find(id)->mapPlace, std::optional(k_FarVillager));
	}
	// The older save ends before the map positions
	reflection::BinaryWriter tail(context);
	std::vector<std::optional<map_coords::MapCoords>> places;
	std::ranges::transform(_reactions.GetReactions(), std::back_inserter(places),
	                       &ecs::systems::ReactionSystemInterface::Active::mapPlace);
	reflection::Save(tail, places);
	ASSERT_LT(tail.Bytes().size(), out.Bytes().size());
	const std::vector<uint8_t> older(out.Bytes().begin(), out.Bytes().end() - static_cast<std::ptrdiff_t>(tail.Bytes().size()));
	ecs::systems::ReactionSystem loaded;
	reflection::BinaryReader in(context, older, identity);
	ASSERT_TRUE(loaded.LoadState(in));
	EXPECT_EQ(in.Remaining(), 0u);
	ASSERT_TRUE(loaded.Find(id).has_value());
	EXPECT_FALSE(loaded.Find(id)->mapPlace.has_value());
}

namespace
{
/// A job a villager walks to, and the state it takes up again once a reaction is over
constexpr auto k_Job = VillagerStates::InspectObject;
constexpr auto k_JobAgain = VillagerStates::NothingToDo;

/// Makes the job a state villagers may react from, that resumes in another, plain state
void MakeJob(InfoConstants& info, VillagerStates resumesIn)
{
	auto& job = info.villagerStateTable.at(static_cast<size_t>(k_Job));
	job.isFinalState = 1;
	job.availableForReaction = 1;
	job.resumeState = static_cast<int>(resumesIn);
	// Reactions' states are ends in themselves
	info.villagerStateTable.at(static_cast<size_t>(VillagerStates::FleeingAndLookingAtObjectReaction)).isFinalState = 1;
	info.villagerStateTable.at(static_cast<size_t>(VillagerStates::LookingAtObjectReaction)).isFinalState = 1;
	info.villagerStateTable.at(static_cast<size_t>(k_JobAgain)).isFinalState = 1;
	Locator::infoConstants::emplace(info);
}

VillagerStates SlotOf(entt::entity villager, LivingAction::Index index)
{
	return static_cast<VillagerStates>(
	    Locator::entitiesRegistry::value().Get<const LivingAction>(villager).states.at(static_cast<size_t>(index)));
}

/// The villager walks to its job
void WalkToJob(entt::entity villager)
{
	auto& action = Locator::entitiesRegistry::value().Get<LivingAction>(villager);
	action.states.at(static_cast<size_t>(LivingAction::Index::Top)) = static_cast<uint8_t>(VillagerStates::MoveToPos);
	action.states.at(static_cast<size_t>(LivingAction::Index::Final)) = static_cast<uint8_t>(k_Job);
}
} // namespace

TEST_F(Reactions, AVillagerRemembersTheStateItWasHeadingForAndTakesUpWhereThatResumesOnceTheReactionIsOver)
{
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	// What made the miracle stays, so the reaction lasts until the villager's time is over
	auto miracle = Miracle();
	miracle.initiator = Locator::entitiesRegistry::value().Create();
	reactions.Create(miracle);
	ASSERT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	// It remembers its job, the state it was walking to, not the walk
	EXPECT_EQ(SlotOf(villager, LivingAction::Index::Previous), k_Job);
	for (int turn = 0; turn < 100; ++turn)
	{
		reactions.StartTurn();
		reactions.EndReactionIfOver(villager);
		reactions.ProcessTurn();
	}
	// Its time over, it takes up the state its job resumes in, remembers nothing, and waits its time from now before
	// taking the kind up again
	EXPECT_EQ(StateOf(villager), k_JobAgain);
	EXPECT_EQ(SlotOf(villager, LivingAction::Index::Previous), VillagerStates::InvalidState);
	const auto& registry = Locator::entitiesRegistry::value();
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	EXPECT_GT(registry.Get<const VillagerReactionMemory>(villager).memory.LastReacted(
	              static_cast<uint32_t>(Reaction::LookAtNiceSpell)),
	          80u);
	Locator::reactionSystem::reset();
}

// A reaction that a villager takes up before the turn of the reactions starts its time in that turn. It ends in the
// turn of the reactions when more turns than its row allows went by since then.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AReactionTakenUpBeforeTheReactionTurnEndsWhenMoreTurnsThanItsRowAllowsWentBy)
{
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto miracle = Miracle();
	miracle.initiator = Locator::entitiesRegistry::value().Create();
	// The turn starts, then a villager takes up the new reaction before the reactions take their turn
	reactions.StartTurn();
	const auto id = reactions.Create(miracle);
	ASSERT_EQ(StateOf(_villagers[0]), VillagerStates::LookingAtObjectReaction);
	ASSERT_TRUE(reactions.Find(id).has_value());
	EXPECT_EQ(reactions.Find(id)->firstTaken, reactions.Find(id)->age);
	reactions.ProcessTurn();
	// The row allows 80 turns. The reaction stays for these turns and ends in the next turn.
	for (int turn = 1; turn <= 80; ++turn)
	{
		reactions.StartTurn();
		reactions.ProcessTurn();
		ASSERT_TRUE(reactions.IsActive(id)) << "turn " << turn;
	}
	reactions.StartTurn();
	reactions.ProcessTurn();
	EXPECT_FALSE(reactions.IsActive(id));
	Locator::reactionSystem::reset();
}

// A villager lets go of its reaction at the start of its own turn, as soon as the thing that it reacts to is gone. The
// reactions' own turn is not necessary for this. A villager that holds no reaction stays as it is.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerLetsGoOfItsReactionInItsOwnTurnOnceWhatItReactsToIsGone)
{
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	const auto far = _villagers[2];
	WalkToJob(villager);
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	reactions.Create(miracle);
	ASSERT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	const auto farState = StateOf(far);

	reactions.StartTurn();
	reactions.EndReactionIfOver(villager);
	EXPECT_NE(registry.Get<const LivingReaction>(villager).reaction, 0u);

	registry.Destroy(miracle.initiator);
	reactions.EndReactionIfOver(villager);
	reactions.EndReactionIfOver(far);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	EXPECT_EQ(StateOf(villager), k_JobAgain);
	EXPECT_EQ(StateOf(far), farState);
	Locator::reactionSystem::reset();
}

// A villager reacting to a thing goes back to what it was doing once the hand holds the thing, when its kind of
// reaction ends then
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerStopsReactingToAThingTheHandHoldsWhenItsKindEndsThen)
{
	_info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell)).whetherReactionFinishesIfInitiatorInHand = 1;
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	reactions.Create(miracle);
	ASSERT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	auto& action = registry.Get<LivingAction>(villager);
	// Not yet in the hand: nothing changes
	ecs::systems::villager_reactions::ReactionValidate(action);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	registry.Assign<InHand>(miracle.initiator);
	ecs::systems::villager_reactions::ReactionValidate(action);
	EXPECT_EQ(StateOf(villager), k_JobAgain);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::reset();
}

// When its kind of reaction does not end then, the villager keeps reacting to the thing in the hand
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerKeepsReactingToAThingTheHandHoldsWhenItsKindDoesNotEndThen)
{
	_info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell)).whetherReactionFinishesIfInitiatorInHand = 0;
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	reactions.Create(miracle);
	ASSERT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	auto& action = registry.Get<LivingAction>(villager);
	// Not yet in the hand: nothing changes
	ecs::systems::villager_reactions::ReactionValidate(action);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	registry.Assign<InHand>(miracle.initiator);
	ecs::systems::villager_reactions::ReactionValidate(action);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	EXPECT_NE(registry.Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::reset();
}

// A villager that reacts to a thing goes back to what it did before once the thing is gone
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerStopsReactingWhenTheThingItReactsToIsGone)
{
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	auto miracle = Miracle();
	miracle.initiator = registry.Create();
	reactions.Create(miracle);
	ASSERT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	auto& action = registry.Get<LivingAction>(villager);
	// The thing is there: nothing changes
	ecs::systems::villager_reactions::ReactionValidate(action);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	registry.Destroy(miracle.initiator);
	ecs::systems::villager_reactions::ReactionValidate(action);
	EXPECT_EQ(StateOf(villager), k_JobAgain);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::reset();
}

// A villager is free for a new task only when no script and no hand holds it, and its state lets it go
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerIsFreeForANewTaskOnlyWhenNothingHoldsItAndItsStateLetsItGo)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	const auto state = Locator::livingActionSystem::value().VillagerGetFinalState(registry.Get<const LivingAction>(villager));
	// The locator holds its own copy of the tables: give it the changed tables each time
	const auto stateLetsGo = [this, state](int lets) {
		_info->villagerStateTable.at(static_cast<size_t>(state)).availableFlags = lets;
		Locator::infoConstants::emplace(*_info);
	};
	stateLetsGo(1);
	EXPECT_TRUE(ecs::systems::villager_reactions::FreeForNewTask(villager));
	stateLetsGo(0);
	EXPECT_FALSE(ecs::systems::villager_reactions::FreeForNewTask(villager));
	stateLetsGo(1);
	registry.Assign<InHand>(villager);
	EXPECT_FALSE(ecs::systems::villager_reactions::FreeForNewTask(villager));
	registry.Remove<InHand>(villager);
	registry.Assign<ScriptControlled>(villager);
	EXPECT_FALSE(ecs::systems::villager_reactions::FreeForNewTask(villager));
	registry.Remove<ScriptControlled>(villager);
	EXPECT_TRUE(ecs::systems::villager_reactions::FreeForNewTask(villager));
}

TEST_F(Reactions, AReactionsEndGoesBackTheSameWayWhenTheReactionIsShutDown)
{
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	const auto id = reactions.Create(Miracle());
	ASSERT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	reactions.Remove(id);
	EXPECT_EQ(StateOf(villager), k_JobAgain);
	EXPECT_EQ(Locator::entitiesRegistry::value().Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AVillagerWhoseRememberedStateResumesInAReactionDecidesWhatToDo)
{
	MakeJob(*_info, VillagerStates::FleeingAndLookingAtObjectReaction);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	const auto id = Locator::reactionSystem::value().Create(Miracle());
	Locator::reactionSystem::value().Remove(id);
	EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AVillagerLeavingAReactionsStateForAnotherKindLetsGoOfTheReaction)
{
	MakeJob(*_info, k_JobAgain);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	registry.Assign<WallHugObjectReference>(villager, WallHugObjectReference {.stepsAway = 3});
	const auto id = Locator::reactionSystem::value().Create(Miracle());
	ASSERT_NE(registry.Get<const LivingReaction>(villager).reaction, 0u);
	// Taken off to its job by something else, it lets go of the reaction and forgets the circle it was going round
	Locator::livingActionSystem::value().VillagerChangeTopState(registry.Get<LivingAction>(villager), k_Job);
	EXPECT_EQ(StateOf(villager), k_Job);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	EXPECT_FALSE(registry.AllOf<WallHugObjectReference>(villager));
	// So the reaction's end no longer moves it
	Locator::reactionSystem::value().Remove(id);
	EXPECT_EQ(StateOf(villager), k_Job);
	Locator::reactionSystem::reset();
}

TEST_F(Reactions, AVillagerWhoseStateWontLetItGoIsPutStraightIntoDecidingWhatToDo)
{
	MakeJob(*_info, k_JobAgain);
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	auto& action = registry.Get<LivingAction>(villager);
	// A body is let out of death only into the hand or the air
	action.states.at(static_cast<size_t>(LivingAction::Index::Top)) = static_cast<uint8_t>(VillagerStates::Dead);
	action.states.at(static_cast<size_t>(LivingAction::Index::Previous)) = static_cast<uint8_t>(k_Job);
	ecs::systems::villager_reactions::StopReacting(action);
	EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(SlotOf(villager, LivingAction::Index::Previous), VillagerStates::InvalidState);
}

TEST_F(Reactions, AReactionVillagersDontActOutYetEndsWithoutMovingThem)
{
	MakeJob(*_info, k_JobAgain);
	auto& unacted = _info->reaction.at(static_cast<size_t>(Reaction::Confused));
	unacted = _info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell));
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	const auto villager = _villagers[0];
	WalkToJob(villager);
	const auto id = Locator::reactionSystem::value().Create(Miracle(Reaction::Confused));
	ASSERT_NE(Locator::entitiesRegistry::value().Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::value().Remove(id);
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveToPos);
	EXPECT_EQ(SlotOf(villager, LivingAction::Index::Final), k_Job);
	EXPECT_EQ(Locator::entitiesRegistry::value().Get<const LivingReaction>(villager).reaction, 0u);
	Locator::reactionSystem::reset();
}

namespace
{
/// Gives every kind of villager the same made-up speeds: a walk, a run three times as fast, and loads that slow it
void GiveSpeeds(InfoConstants& info)
{
	for (auto& villager : info.villager)
	{
		villager.speedGroup = {.speedDefault = SpeedState {1000},
		                       .speedFleeing = SpeedState {3000},
		                       .speed2 = SpeedState {1000},
		                       .speed3 = SpeedState {1000},
		                       .speed4 = SpeedState {500},
		                       .speed5 = SpeedState {2500}};
		villager.maxWoodCarried = 100;
		villager.maxTraderWoodCarried = 200;
		villager.maxFoodCarried = 100;
		villager.maxTraderFoodCarried = 200;
		villager.speedModWhenFullLoadOfWood = 0.75f;
		villager.speedModWhenFullLoadOfFood = 0.85f;
		villager.foodPowerupIncrease = 1.0f;
	}
	info.villagerStateTable.at(static_cast<size_t>(VillagerStates::FleeingAndLookingAtObjectReaction)).speedIndex = 1;
}

[[nodiscard]] int32_t WholeSpeedOf(entt::entity villager)
{
	return ecs::wall_hug::WholeSpeed(Locator::entitiesRegistry::value().Get<const WallHug>(villager).speed);
}
} // namespace

TEST_F(Reactions, AVillagerWalksAtTheSpeedOfTheStateItIsWalkingTo)
{
	GiveSpeeds(*_info);
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	auto& action = registry.Get<LivingAction>(villager);
	// Walking to decide what to do it walks; walking to watch something it runs, three times as fast
	ASSERT_TRUE(villager_home::SetupMoveTo(action, glm::vec2(600.0f, 600.0f), VillagerStates::DecideWhatToDo));
	const auto walk = WholeSpeedOf(villager);
	ASSERT_GT(walk, 0);
	ASSERT_TRUE(
	    villager_home::SetupMoveTo(action, glm::vec2(600.0f, 600.0f), VillagerStates::FleeingAndLookingAtObjectReaction));
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveToPos);
	EXPECT_NEAR(static_cast<float>(WholeSpeedOf(villager)), static_cast<float>(walk) * 3.0f, 3.0f);
}

TEST_F(Reactions, ALoadSlowsAVillagerByHowFullItIsForItsKindOfWork)
{
	GiveSpeeds(*_info);
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	auto& action = registry.Get<LivingAction>(villager);
	const auto walk = [&] {
		villager_home::SetupMoveTo(action, glm::vec2(600.0f, 600.0f), VillagerStates::DecideWhatToDo);
		return static_cast<float>(WholeSpeedOf(villager));
	};
	const float unladen = walk();
	// A full load of wood slows it to three quarters, a full load of food to 85%
	registry.Get<Villager>(villager).woodHeld = 100;
	EXPECT_NEAR(walk(), unladen * 0.75f, 2.0f);
	registry.Get<Villager>(villager).woodHeld = 0;
	registry.Get<Villager>(villager).foodHeld = 100;
	EXPECT_NEAR(walk(), unladen * 0.85f, 2.0f);
	// A trader carries twice as much, so the same food is only half a load and doesn't slow it
	registry.Assign<Disciple>(villager).type = VillagerDisciple::Trader;
	EXPECT_NEAR(walk(), unladen, 1.0f);
}

TEST_F(Reactions, AVillagerLettingGoOfAReactionKeepsItsSpeed)
{
	GiveSpeeds(*_info);
	Locator::infoConstants::emplace(*_info);
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	auto& registry = Locator::entitiesRegistry::value();
	ASSERT_NE(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	auto& wallHug = registry.Get<WallHug>(_villagers[0]);
	wallHug.speed = GetSpeedStateSpeed(SpeedState {2000});
	const auto running = WholeSpeedOf(_villagers[0]);
	_reactions.StopReacting(_villagers[0]);
	// It runs on at the speed it had until its state next changes
	EXPECT_EQ(WholeSpeedOf(_villagers[0]), running);
}

TEST_F(Reactions, VillagersHeedTheHandPickingUpOrSomethingCrushedWithoutTakingItUpOrBelieving)
{
	auto& registry = Locator::entitiesRegistry::value();
	// A few turns in, so that what is remembered is later than nothing
	PlayTurn();
	PlayTurn();
	for (const auto type : {Reaction::ReactToHandPickUp, Reaction::ReactToObjectCrushed})
	{
		_reactions.Create(Miracle(type));
		const auto villager = _villagers[0];
		// Heeded: the kind is remembered, so it isn't heeded again straight away
		const auto* memory = registry.TryGet<const VillagerReactionMemory>(villager);
		ASSERT_NE(memory, nullptr);
		EXPECT_NE(memory->memory.LastReacted(static_cast<uint32_t>(type)), 0u);
		// But never held: it goes on with what it does and its town believes nothing
		const auto* state = registry.TryGet<const LivingReaction>(villager);
		EXPECT_TRUE(state == nullptr || state->reaction == 0);
		EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
		const auto* impression = registry.TryGet<const TownImpression>(_town);
		EXPECT_TRUE(impression == nullptr ||
		            impression->belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)) == 0.0f);
	}
}

// The turn finds the hand at the point under the cursor that the last report of its player gave. The drawn hand follows
// the pointer of one computer only, and the reported hand can be far from the point, so the turn uses neither.
TEST_F(Reactions, TheTurnFindsTheHandAtThePointUnderItsCursor)
{
	auto& registry = Locator::entitiesRegistry::value();
	PlayTurn();
	PlayTurn();
	const auto hand = registry.Create();
	registry.Assign<Transform>(hand, k_Here + glm::vec3(1000.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& reported = registry.Assign<ReportedHand>(hand);
	reported.collidePoint = k_Here;
	reported.handPoint = k_Here + glm::vec3(0.0f, 0.0f, 1000.0f);
	auto source = Miracle(Reaction::ReactToHandPickUp);
	source.initiator = hand;
	_reactions.Create(source);
	const auto* memory = registry.TryGet<const VillagerReactionMemory>(_villagers[0]);
	ASSERT_NE(memory, nullptr);
	EXPECT_NE(memory->memory.LastReacted(static_cast<uint32_t>(Reaction::ReactToHandPickUp)), 0u);
	const auto* far = registry.TryGet<const VillagerReactionMemory>(_villagers[2]);
	EXPECT_TRUE(far == nullptr || far->memory.LastReacted(static_cast<uint32_t>(Reaction::ReactToHandPickUp)) == 0u);
}

TEST(ReactionRules, OnlyATownsOwnBuildingsAreReactedToWhenBuilt)
{
	using magic::villager_reaction::ReactedToWhenBuilt;
	for (const auto type : {AbodeType::Totem, AbodeType::StoragePit, AbodeType::Creche, AbodeType::Workshop, AbodeType::Wonder,
	                        AbodeType::Graveyard, AbodeType::TownCentre, AbodeType::SpellDispenser})
	{
		EXPECT_TRUE(ReactedToWhenBuilt(type));
	}
	for (const auto type :
	     {AbodeType::Citadel, AbodeType::FootballPitch, AbodeType::LivingQuarters, AbodeType::Windmill, AbodeType::Field})
	{
		EXPECT_FALSE(ReactedToWhenBuilt(type));
	}
}

TEST_F(Reactions, VillagersDanceRoundANewBuildingUnimpressedAndGoBackWhenItsReactionEnds)
{
	auto& registry = Locator::entitiesRegistry::value();
	Locator::danceSystem::emplace<OneGroupDances>();
	auto& dances = static_cast<OneGroupDances&>(Locator::danceSystem::value());
	auto& table = _info->villagerStateTable.at(static_cast<size_t>(VillagerStates::DanceWhileReacting));
	table.availableForReaction = 1;
	table.isReactionState = 1;
	Locator::infoConstants::emplace(*_info);
	const auto building = registry.Create();
	registry.Assign<Transform>(building, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	auto source = Miracle(Reaction::ReactToNewBuilding);
	source.initiator = building;
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto id = reactions.Create(source);
	// One dance is made for the reaction, the small building's, and those in reach join it
	ASSERT_EQ(dances.made.size(), 1u);
	EXPECT_EQ(dances.made.front(), DanceInfo::BuildingSmall);
	const auto dance = reactions.Find(id)->dance;
	ASSERT_TRUE(dance != entt::null);
	for (const auto villager : {_villagers[0], _villagers[1]})
	{
		EXPECT_EQ(StateOf(villager), VillagerStates::DanceWhileReacting);
		EXPECT_EQ(ecs::dances::DanceOf(registry, villager), dance);
	}
	EXPECT_EQ(StateOf(_villagers[2]), VillagerStates::DecideWhatToDo);
	// Dancing, they aren't impressed
	const auto* impression = registry.TryGet<const TownImpression>(_town);
	EXPECT_TRUE(impression == nullptr || impression->belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)) == 0.0f);
	// The reaction over, they leave the dance and go back to what they did, and the dance goes
	reactions.Remove(id);
	for (const auto villager : {_villagers[0], _villagers[1]})
	{
		EXPECT_EQ(StateOf(villager), VillagerStates::DecideWhatToDo);
		EXPECT_FALSE(registry.AllOf<Dancer>(villager));
		EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	}
	ASSERT_EQ(dances.ended.size(), 1u);
	EXPECT_EQ(dances.ended.front(), dance);
	Locator::reactionSystem::reset();
	Locator::danceSystem::reset();
}

TEST_F(Reactions, ATownCelebratingWithoutACentreMakesOneEmptyDanceAndItsPeopleLook)
{
	auto& registry = Locator::entitiesRegistry::value();
	Locator::danceSystem::emplace<OneGroupDances>();
	auto& dances = static_cast<OneGroupDances&>(Locator::danceSystem::value());
	_info->reaction.at(static_cast<size_t>(Reaction::ReactToTownCelebration)) =
	    _info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell));
	Locator::infoConstants::emplace(*_info);
	registry.Assign<Transform>(_town, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	auto source = Miracle(Reaction::ReactToTownCelebration);
	source.initiator = _town;
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	const auto id = reactions.Create(source);
	// One dance about the town is made for the reaction, the dance about a person, with no owner
	ASSERT_EQ(dances.made.size(), 1u);
	EXPECT_EQ(dances.made.front(), DanceInfo::DanceAroundPerson);
	const auto dance = reactions.Find(id)->dance;
	ASSERT_TRUE(dance != entt::null);
	EXPECT_TRUE(registry.Get<const Dance>(dance).owner == entt::null);
	// The town's people in reach look at the town and do not join the dance
	for (const auto villager : {_villagers[0], _villagers[1]})
	{
		EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
		EXPECT_FALSE(registry.AllOf<Dancer>(villager));
	}
	// The dance goes with the reaction
	reactions.Remove(id);
	ASSERT_EQ(dances.ended.size(), 1u);
	EXPECT_EQ(dances.ended.front(), dance);
	Locator::reactionSystem::reset();
	Locator::danceSystem::reset();
}

TEST(ReactionRules, OnlyAnOrdinaryVillagerHeedsItsOwnTownCelebratingWithoutACentre)
{
	using magic::villager_reaction::CelebrationWatch;
	using magic::villager_reaction::TownCelebrationPriority;
	const CelebrationWatch heeds {.hasTown = true, .madeByOwnTown = true};
	EXPECT_EQ(TownCelebrationPriority(heeds, 90), 90u);
	// A town celebrating from its centre draws none of its people
	EXPECT_EQ(TownCelebrationPriority({.hasTown = true, .madeByOwnTown = false}, 90), 0u);
	EXPECT_EQ(TownCelebrationPriority({.disciple = true, .hasTown = true, .madeByOwnTown = true}, 90), 0u);
	EXPECT_EQ(TownCelebrationPriority({.dancing = true, .hasTown = true, .madeByOwnTown = true}, 90), 0u);
	EXPECT_EQ(TownCelebrationPriority({}, 90), 0u);
}

// A burning thing in the hand alarms a villager near it, or further off when it moves fast; one near it, or alarmed by a
// thing moving faster still, heeds it again at once
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, ABurningThingInTheHandAlarmsThoseNearOrWhenItMovesFast)
{
	using magic::villager_reaction::BurningInHandAgainTurns;
	using magic::villager_reaction::BurningInHandPriority;
	EXPECT_EQ(BurningInHandPriority(10.0f, 10.0f, 0.0f, 120), 120u);
	EXPECT_EQ(BurningInHandPriority(10.5f, 10.0f, 2.9f, 120), 0u);
	EXPECT_EQ(BurningInHandPriority(40.0f, 10.0f, 3.0f, 120), 120u);
	EXPECT_EQ(BurningInHandAgainTurns(9.0f, 10.0f, 0.0f, 50), 0u);
	EXPECT_EQ(BurningInHandAgainTurns(10.0f, 10.0f, 3.0f, 50), 50u);
	EXPECT_EQ(BurningInHandAgainTurns(20.0f, 10.0f, 3.5f, 50), 0u);
}

// A villager looks at a thing that came to rest, a miracle to look at or a scaffold put up for a building, as at a nice
// miracle
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, VillagersLookAtAThingThatCameToRestOrAScaffold)
{
	for (const auto type : {Reaction::LookAtObject, Reaction::LookAtSpell, Reaction::ReactToScaffold})
	{
		_info->reaction.at(static_cast<size_t>(type)) = _info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell));
	}
	Locator::infoConstants::emplace(*_info);
	for (const auto type : {Reaction::LookAtObject, Reaction::LookAtSpell, Reaction::ReactToScaffold})
	{
		const auto id = _reactions.Create(Miracle(type));
		EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::LookingAtObjectReaction);
		EXPECT_EQ(Locator::entitiesRegistry::value().Get<const LivingReaction>(_villagers[0]).type, type);
		_reactions.Remove(id);
	}
}

TEST_F(Reactions, VillagersFaintWhereTheyStandUntilTheStinkIsOver)
{
	_info->reaction.at(static_cast<size_t>(Reaction::Fainting)) =
	    _info->reaction.at(static_cast<size_t>(Reaction::LookAtNiceSpell));
	auto& fainting = _info->villagerStateTable.at(static_cast<size_t>(VillagerStates::FaintingReaction));
	fainting.availableForReaction = 1;
	fainting.isReactionState = 1;
	Locator::infoConstants::emplace(*_info);
	// The creature that did the fart
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = registry.Create();
	registry.Assign<Transform>(creature, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	auto source = Miracle(Reaction::Fainting);
	source.initiator = creature;
	const auto id = _reactions.Create(source);
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::FaintingReaction);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).type, Reaction::Fainting);
	// The villager stays in the faint state while the reaction continues
	PlayTurn();
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::FaintingReaction);
	// At the end of the reaction, the villager does its last task again
	_reactions.Remove(id);
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	EXPECT_EQ(registry.Get<const LivingReaction>(_villagers[0]).reaction, 0u);
	registry.Destroy(creature);
}

// Only an adult villager of the same town near a disciple, free to change what it does and not a disciple, follows it
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(ReactionRules, OnlyAFreeAdultOfTheTownNearADiscipleFollowsIt)
{
	using magic::villager_reaction::DroppedByHandPriority;
	using magic::villager_reaction::DroppedByHandWatch;
	const DroppedByHandWatch follows {
	    .leaderAvailable = true, .sameTown = true, .distance = 9.9f, .watcherFree = true, .watcherAvailable = true};
	EXPECT_EQ(DroppedByHandPriority(follows, 70), 70u);
	auto far = follows;
	far.distance = 10.0f;
	EXPECT_EQ(DroppedByHandPriority(far, 70), 0u);
	auto otherTown = follows;
	otherTown.sameTown = false;
	EXPECT_EQ(DroppedByHandPriority(otherTown, 70), 0u);
	auto disciple = follows;
	disciple.watcherDisciple = true;
	EXPECT_EQ(DroppedByHandPriority(disciple, 70), 0u);
	auto child = follows;
	child.watcherChild = true;
	EXPECT_EQ(DroppedByHandPriority(child, 70), 0u);
	auto held = follows;
	held.watcherFree = false;
	EXPECT_EQ(DroppedByHandPriority(held, 70), 0u);
	auto skeleton = follows;
	skeleton.watcherSkeleton = true;
	EXPECT_EQ(DroppedByHandPriority(skeleton, 70), 0u);
	auto leaderGone = follows;
	leaderGone.leaderAvailable = false;
	EXPECT_EQ(DroppedByHandPriority(leaderGone, 70), 0u);
}

// A disciple that starts its work makes a reaction. A villager of its town near it becomes a follower of the same
// work and decides again. It does not hold the reaction and the disciple does not impress it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerNearADiscipleFollowsItToItsWorkOneTime)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& row = _info->reaction.at(static_cast<size_t>(Reaction::ReactToDroppedByHand));
	row.priority = 70;
	row.maxReactionDistance = 60.0f;
	row.numGameTurnsForNormalThingsToReact = 80;
	row.numGameTurnsForNormalThingsBeforeReactingAgain = 15;
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::DecideWhatToDo)).availableFlags = 1;
	Locator::infoConstants::reset();
	Locator::infoConstants::emplace(*_info);
	for (const auto villager : _villagers)
	{
		registry.Get<Villager>(villager).lifeStage = Villager::LifeStage::Adult;
	}
	const auto disciple = _villagers[0];
	registry.Assign<Disciple>(disciple, Disciple {.type = VillagerDisciple::Farmer});
	// The villagers find the reaction that they take up through the locator
	auto& reactions = Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	reactions.Create({.initiator = disciple,
	                  .type = Reaction::ReactToDroppedByHand,
	                  .player = PlayerNames::PLAYER_ONE,
	                  .position = k_Here,
	                  .onCast = true});
	// The villager 5 metres away follows the farmer; the one 200 metres away does not
	const auto* follower = registry.TryGet<const DiscipleFollower>(_villagers[1]);
	ASSERT_NE(follower, nullptr);
	EXPECT_EQ(follower->type, VillagerDisciple::Farmer);
	EXPECT_EQ(StateOf(_villagers[1]), VillagerStates::DecideWhatToDo);
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(_villagers[2]));
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(disciple));
	// It holds no reaction and gives its town no belief
	const auto* state = registry.TryGet<const LivingReaction>(_villagers[1]);
	EXPECT_TRUE(state == nullptr || state->reaction == 0);
	EXPECT_EQ(registry.TryGet<const TownImpression>(_town), nullptr);
	// A follower already does not take a new work
	registry.Get<Disciple>(disciple).type = VillagerDisciple::Forester;
	ecs::villager_disciple::Follow(registry.Get<LivingAction>(_villagers[1]), disciple);
	EXPECT_EQ(registry.Get<const DiscipleFollower>(_villagers[1]).type, VillagerDisciple::Farmer);
	// A new work from the hand ends the follower
	ecs::villager_disciple::SetType(_villagers[1], VillagerDisciple::Builder);
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(_villagers[1]));
	Locator::reactionSystem::reset();
}

/// Villagers near a disciple that starts its work. The hand gives the disciple a different work while its reaction
/// continues, and then a villager comes near and follows it.
class FollowersOfAChangedDisciple: public Reactions
{
protected:
	void SetUp() override
	{
		Reactions::SetUp();
		auto& row = _info->reaction.at(static_cast<size_t>(Reaction::ReactToDroppedByHand));
		row.priority = 70;
		row.maxReactionDistance = 60.0f;
		row.numGameTurnsForNormalThingsToReact = 80;
		row.numGameTurnsForNormalThingsBeforeReactingAgain = 15;
		_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::DecideWhatToDo)).availableFlags = 1;
		// The table gives the house room for two adults
		for (auto& house : _info->abode)
		{
			house.maxVillagersInAbode = 2;
		}
		Locator::infoConstants::reset();
		Locator::infoConstants::emplace(*_info);
		Locator::time::emplace<ecs::systems::TimeSystem>();
		Locator::townSystem::emplace<ecs::systems::TownSystem>();
		auto& registry = Locator::entitiesRegistry::value();
		for (const auto villager : _villagers)
		{
			registry.Get<Villager>(villager).lifeStage = Villager::LifeStage::Adult;
		}
		registry.Assign<Town>(_town, Town {.id = 1, .owner = PlayerNames::PLAYER_ONE});
		registry.Context().towns.emplace(1, _town);
	}
	void TearDown() override
	{
		Locator::townSystem::reset();
		Locator::time::reset();
		Reactions::TearDown();
	}

	/// Makes the villager 200 metres away a follower of a disciple whose work changes from farmer to this work
	entt::entity FollowAfterChangeTo(VillagerDisciple work)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto disciple = _villagers[0];
		const auto follower = _villagers[2];
		ecs::villager_disciple::SetType(disciple, VillagerDisciple::Farmer);
		// The villagers find the reaction that they take up through the locator
		auto& reactions = Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
		reactions.Create({.initiator = disciple,
		                  .type = Reaction::ReactToDroppedByHand,
		                  .player = PlayerNames::PLAYER_ONE,
		                  .position = k_Here,
		                  .onCast = true});
		EXPECT_FALSE(registry.AllOf<DiscipleFollower>(follower));
		ecs::villager_disciple::SetType(disciple, work);
		registry.Get<Transform>(follower).position = k_Here + glm::vec3(3.0f, 0.0f, 0.0f);
		Locator::entitiesMap::value().Sync();
		reactions.ProcessTurn();
		EXPECT_EQ(ecs::villager_disciple::FollowerTypeOf(follower), work);
		return follower;
	}

	/// Puts a house of the town beside the villagers
	entt::entity MakeHouse()
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto house = registry.Create();
		registry.Assign<Transform>(house, k_Here + glm::vec3(8.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Abode>(house, Abode {.type = AbodeNumber::A, .townId = 1});
		registry.Get<Town>(_town).abodes.push_back(house);
		return house;
	}

	static uint32_t Decide(entt::entity villager)
	{
		return ecs::villager_disciple::DecideAsDisciple(Locator::entitiesRegistry::value().Get<LivingAction>(villager));
	}
};

// The move to a house ends the follower at once. The villager goes to its new home as an ordinary villager.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FollowersOfAChangedDisciple, AFollowerThatMovesHouseIsAnOrdinaryVillagerAtOnce)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto house = MakeHouse();
	const auto follower = FollowAfterChangeTo(VillagerDisciple::ChangeHouse);
	EXPECT_EQ(Decide(follower), 1u);
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(follower));
	EXPECT_FALSE(registry.AllOf<Disciple>(follower));
	EXPECT_EQ(registry.Get<const Villager>(follower).abode, house);
	EXPECT_EQ(StateOf(follower), VillagerStates::GoHomeAndChange);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FollowersOfAChangedDisciple, AFollowerThatFindsNoHouseIsAnOrdinaryVillagerAtOnce)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto follower = FollowAfterChangeTo(VillagerDisciple::ChangeHouse);
	EXPECT_EQ(Decide(follower), 0u);
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(follower));
	EXPECT_FALSE(registry.AllOf<Disciple>(follower));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FollowersOfAChangedDisciple, AFollowerOfAVillagerFromAVortexIsAnOrdinaryVillagerAtOnce)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto follower = FollowAfterChangeTo(VillagerDisciple::FromVortex);
	EXPECT_EQ(Decide(follower), 1u);
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(follower));
	EXPECT_FALSE(registry.AllOf<Disciple>(follower));
	EXPECT_EQ(StateOf(follower), VillagerStates::ScriptInCrowd);
}

// The other works keep the follower, with no work, until its next decision
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FollowersOfAChangedDisciple, AFollowerThatStartsToWorshipIsAFollowerUntilItDecidesAgain)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto follower = FollowAfterChangeTo(VillagerDisciple::Worship);
	EXPECT_EQ(Decide(follower), 1u);
	const auto* left = registry.TryGet<const DiscipleFollower>(follower);
	ASSERT_NE(left, nullptr);
	EXPECT_EQ(left->type, VillagerDisciple::None);
	EXPECT_EQ(StateOf(follower), VillagerStates::GotoWorshipSiteForWorship);
	EXPECT_EQ(Decide(follower), 0u);
	EXPECT_FALSE(registry.AllOf<DiscipleFollower>(follower));
}

// A villager keeps its trade town and its trade resource when its work changes, stops or goes back after the hand.
// Thus a script that makes it a trader again sends it to the same town.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerKeepsItsTradeWhenItsDiscipleWorkChangesOrStops)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	ecs::villager_disciple::SetType(villager, VillagerDisciple::Trader);
	registry.Assign<DiscipleTrade>(villager, DiscipleTrade {.town = _town, .resource = ResourceType::Wood});
	const auto keptTrade = [this, &registry, villager]() {
		const auto* trade = registry.TryGet<const DiscipleTrade>(villager);
		ASSERT_NE(trade, nullptr);
		EXPECT_EQ(trade->town, _town);
		EXPECT_EQ(trade->resource, ResourceType::Wood);
	};
	ecs::villager_disciple::SetType(villager, VillagerDisciple::Farmer);
	keptTrade();
	ecs::villager_disciple::SetType(villager, VillagerDisciple::None);
	EXPECT_FALSE(registry.AllOf<Disciple>(villager));
	keptTrade();
	// The hand picks it up and lets it go near nothing: it goes back to its work and keeps its trade
	ecs::villager_disciple::SetType(villager, VillagerDisciple::Trader);
	ecs::villager_disciple::PickedUp(villager);
	ecs::villager_disciple::SetType(villager, VillagerDisciple::Forester);
	ecs::villager_disciple::NotPutDown(villager);
	EXPECT_EQ(ecs::villager_disciple::TypeOf(villager), VillagerDisciple::Trader);
	keptTrade();
}

// A creature a script has told to take no notice may take up no kind of reaction, until a script tells it to again
TEST_F(Reactions, ACreatureToldToTakeNoNoticeIsAvailableForNoReaction)
{
	auto& registry = Locator::entitiesRegistry::value();
	EXPECT_TRUE(_reactions.IsAvailable(_creature, Reaction::FleeFromObject));
	registry.Assign<CreatureReactionsOff>(_creature);
	EXPECT_FALSE(_reactions.IsAvailable(_creature, Reaction::FleeFromObject));
	EXPECT_FALSE(_reactions.IsAvailable(_creature, Reaction::ReactToHandPickUp));
	registry.Remove<CreatureReactionsOff>(_creature);
	EXPECT_TRUE(_reactions.IsAvailable(_creature, Reaction::ReactToHandPickUp));
}

// A creature with a forced plan takes up no kind of reaction, unless the leash leads the plan. An order on the leash
// alone does not keep reactions off.
TEST_F(Reactions, ACreatureWithAForcedPlanIsAvailableOnlyWhenTheLeashLeadsIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& mind = registry.Assign<CreatureMindState>(_creature);
	EXPECT_TRUE(_reactions.IsAvailable(_creature, Reaction::FleeFromObject));
	mind.planForced = true;
	EXPECT_FALSE(_reactions.IsAvailable(_creature, Reaction::FleeFromObject));
	EXPECT_FALSE(_reactions.IsAvailable(_creature, Reaction::ReactToHandPickUp));
	mind.leashLead = creature_leash::Lead::Order;
	EXPECT_TRUE(_reactions.IsAvailable(_creature, Reaction::FleeFromObject));
	mind.planForced = false;
	mind.leashLead = creature_leash::Lead::None;
	registry.Assign<CreatureLeash>(_creature).order = CreatureLeash::Order {};
	EXPECT_TRUE(_reactions.IsAvailable(_creature, Reaction::FleeFromObject));
	registry.Remove<CreatureLeash>(_creature);
	registry.Remove<CreatureMindState>(_creature);
}

TEST(DiscipleGlow, TheFrameComesFromTheMillisecondsIntoTheHalfSecond)
{
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(0), 0u);
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(499), 14u);
	// A count of a whole half second shows the sixteenth puff, as the game's count does
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(500), 15u);
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(1000), 15u);
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(501), 0u);
	// The share a millisecond is a float a little less than 0.03, but each product rounds to a float, so 100 ms is 3
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(100), 3u);
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(1400), 12u);
	EXPECT_EQ(ecs::villager_disciple::GlowFrame(99), 2u);
}

TEST(VillagerAvailability, AVillagerThatAScriptControlsReactsAgainWhenTheScriptReleasesIt)
{
	magic::villager_reaction::Availability facts {.stateLetsItReact = true, .life = 0.8f, .crawlLife = 0.1f};
	ASSERT_TRUE(magic::villager_reaction::Available(facts, Reaction::FleeFromObject));
	// The script takes control: the villager takes up no reaction, also not food
	facts.scriptControlled = true;
	EXPECT_FALSE(magic::villager_reaction::Available(facts, Reaction::FleeFromObject));
	EXPECT_FALSE(magic::villager_reaction::Available(facts, Reaction::ReactToFood));
	// The script releases it: it reacts again
	facts.scriptControlled = false;
	EXPECT_TRUE(magic::villager_reaction::Available(facts, Reaction::FleeFromObject));
}

TEST(VillagerAvailability, AWeakVillagerReactsOnlyToFoodAndADyingOneToNothing)
{
	magic::villager_reaction::Availability facts {.stateLetsItReact = true, .life = 0.1f, .crawlLife = 0.1f};
	EXPECT_FALSE(magic::villager_reaction::Available(facts, Reaction::FleeFromObject));
	EXPECT_TRUE(magic::villager_reaction::Available(facts, Reaction::ReactToFood));
	facts.life = 0.5f;
	facts.dyingNow = true;
	EXPECT_FALSE(magic::villager_reaction::Available(facts, Reaction::ReactToFood));
	facts.dyingNow = false;
	facts.stateLetsItReact = false;
	EXPECT_FALSE(magic::villager_reaction::Available(facts, Reaction::ReactToFood));
}

TEST_F(Reactions, AnAnimalLooksAtAThingToLookAt)
{
	auto& registry = Locator::entitiesRegistry::value();
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	const auto cow = registry.Create();
	registry.Assign<Transform>(cow, k_Here + glm::vec3(10.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& cowAnimal = registry.Assign<Animal>(cow);
	cowAnimal.type = AnimalInfo::Cow;
	// The map puts an animal in the cell of its map position, which is where it stands
	cowAnimal.move.position = {map_coords::ToFixed(k_Here.x + 10.0f), map_coords::ToFixed(k_Here.z)};
	Locator::entitiesMap::value().Sync();
	_reactions.Create(Miracle(Reaction::LookAtObject));
	EXPECT_EQ(animals.lookedAt, std::vector<entt::entity> {static_cast<entt::entity>(1000)});
	EXPECT_EQ(registry.Get<const LivingReaction>(cow).type, Reaction::LookAtObject);
	Locator::animalSystem::reset();
}

TEST_F(Reactions, AnAnimalGoesOnlyToFoodThatInterestsIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	const auto cow = registry.Create();
	registry.Assign<Transform>(cow, k_Here + glm::vec3(10.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& cowAnimal = registry.Assign<Animal>(cow);
	cowAnimal.type = AnimalInfo::Cow;
	// The map puts an animal in the cell of its map position, which is where it stands
	cowAnimal.move.position = {map_coords::ToFixed(k_Here.x + 10.0f), map_coords::ToFixed(k_Here.z)};
	Locator::entitiesMap::value().Sync();
	_reactions.Create(Miracle(Reaction::ReactToFood));
	EXPECT_TRUE(animals.wentTo.empty());
	animals.foodInterests = true;
	_reactions.Create(Miracle(Reaction::ReactToFood));
	EXPECT_EQ(animals.wentTo, std::vector<entt::entity> {static_cast<entt::entity>(1000)});
	Locator::animalSystem::reset();
}

TEST_F(Reactions, ANetworkLandStartsTheIdsOfTheReactionsAgain)
{
	const auto first = _reactions.Create(Miracle());
	const auto second = _reactions.Create(Miracle());
	EXPECT_NE(first, second);
	// A plain new land keeps the count of the ids
	_reactions.Reset();
	EXPECT_NE(_reactions.Create(Miracle()), first);
	// A network land starts them again, so that each computer gives the same ids
	_reactions.SetFreshIdsAtNextReset();
	_reactions.Reset();
	EXPECT_EQ(_reactions.Create(Miracle()), first);
	// Only the next reset does it
	_reactions.Reset();
	EXPECT_NE(_reactions.Create(Miracle()), first);
}

namespace
{
/// The reaction to a scaffold reaches as far as a miracle's but no villager takes it up
void ScaffoldReactionTable(InfoConstants& info)
{
	auto& reaction = info.reaction.at(static_cast<size_t>(Reaction::ReactToScaffold));
	reaction.priority = 0;
	reaction.whetherItImpresses = 1;
	reaction.maxReactionDistance = 60.0f;
	reaction.defaultReactionImpressiveMultiplier = 1.0f;
	static_cast<GObjectInfo&>(info.scaffold).impressiveValue = 2.0f;
}

/// A scaffold of a scale of 1, which is worth 3 scaffolds, where the miracles are cast
entt::entity MakeScaffold()
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto scaffold = registry.Create();
	registry.Assign<Transform>(scaffold, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Scaffold>(scaffold);
	return scaffold;
}
} // namespace

TEST_F(Reactions, AScaffoldImpressesAVillagerByItsValueAndTiresTheTownByItsOwnAmount)
{
	ScaffoldReactionTable(*_info);
	Locator::infoConstants::emplace(*_info);
	const auto scaffold = MakeScaffold();
	const auto id = _reactions.Create({.initiator = scaffold,
	                                   .type = Reaction::ReactToScaffold,
	                                   .player = PlayerNames::PLAYER_ONE,
	                                   .position = k_Here,
	                                   .onCast = true});
	const auto& registry = Locator::entitiesRegistry::value();
	const auto pending = [&registry, this]() {
		const auto* impression = registry.TryGet<const TownImpression>(_town);
		return impression == nullptr ? 0.0f : impression->belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE));
	};
	// No villager takes the reaction up
	EXPECT_FLOAT_EQ(pending(), 0.0f);
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	_reactions.Impress(id, _villagers[0]);
	// Right by the scaffold: 3 scaffolds times 2, shared by the town's three people against thirty
	const float share = (30.0f + 0.001f) / (3.0f + 0.001f);
	EXPECT_FLOAT_EQ(pending(), 6.0f * share);
	// The villager does not take the reaction up
	EXPECT_EQ(StateOf(_villagers[0]), VillagerStates::DecideWhatToDo);
	// The scaffold tires the town by 1 times the share, not by the belief table's amount: the town is fully bored
	EXPECT_FLOAT_EQ(registry.Get<const TownImpression>(_town).boredom.at(Reaction::ReactToScaffold), 0.0f);
	_reactions.Impress(id, _villagers[1]);
	EXPECT_FLOAT_EQ(pending(), 6.0f * share);
	// A reaction that is gone impresses nobody
	_reactions.Impress(id + 100, _villagers[1]);
	EXPECT_FLOAT_EQ(pending(), 6.0f * share);
}

TEST_F(Reactions, AScaffoldOnASiteImpressesAsMuchAsTheTownWantsTheBuilding)
{
	ScaffoldReactionTable(*_info);
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	constexpr uint32_t k_TownId = 9;
	registry.Assign<Town>(_town, k_TownId, PlayerNames::PLAYER_ONE);
	registry.Context().towns[k_TownId] = _town;
	auto& wants = registry.Assign<TownDesire>(_town);
	wants.raw.at(static_cast<size_t>(TownDesireInfo::ForAbodes)) = 0.25f;
	wants.boost.at(static_cast<size_t>(TownDesireInfo::ForAbodes)) = 0.25f;
	wants.raw.at(static_cast<size_t>(TownDesireInfo::ForCivicBuilding)) = 2.0f;
	const auto site = registry.Create();
	registry.Assign<Abode>(site).townId = k_TownId;
	const auto scaffold = MakeScaffold();
	registry.Get<Scaffold>(scaffold).site = site;
	const auto id = _reactions.Create({.initiator = scaffold,
	                                   .type = Reaction::ReactToScaffold,
	                                   .player = PlayerNames::PLAYER_ONE,
	                                   .position = k_Here,
	                                   .onCast = true});
	_reactions.Impress(id, _villagers[0]);
	// The building is an abode: the town's want for abodes with its boosts, one half, multiplies the 6
	const float share = (30.0f + 0.001f) / (3.0f + 0.001f);
	EXPECT_FLOAT_EQ(registry.Get<const TownImpression>(_town).belief.pending.at(static_cast<size_t>(PlayerNames::PLAYER_ONE)),
	                3.0f * share);
}

// The reactions of a saved game of the original game replace the reactions of the land. They keep their order, the
// oldest first. Each taker holds its reaction again in the order that it joined, and the count of the turns continues
// from the turn of the saved game.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, TheReactionsOfASavedGameReplaceTheReactionsOfTheLand)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto old = _reactions.Create(Miracle());
	ASSERT_NE(registry.TryGet<const LivingReaction>(_villagers[0]), nullptr);
	ASSERT_EQ(registry.Get<const LivingReaction>(_villagers[0]).reaction, old);
	const auto thing = registry.Create();
	registry.Assign<Transform>(thing, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	using Restored = ecs::systems::ReactionSystemInterface::Restored;
	auto source = Miracle(Reaction::LookAtObject);
	source.initiator = thing;
	std::vector<Restored> restored {
	    {.reaction = {.source = source, .age = 30, .reach = 12.0f, .firstTaken = 0}, .takers = {_villagers[1], _villagers[0]}},
	    {.reaction = {.source = source, .reach = 20.0f, .spreads = false}, .takers = {}},
	};
	const auto ids = _reactions.Restore(restored, 5000);
	ASSERT_EQ(ids.size(), 2U);
	EXPECT_GT(ids[0], old);
	EXPECT_GT(ids[1], ids[0]);
	EXPECT_FALSE(_reactions.IsActive(old));
	EXPECT_EQ(_reactions.CurrentTurn(), 5000U);
	const auto reactions = _reactions.GetReactions();
	ASSERT_EQ(reactions.size(), 2U);
	EXPECT_EQ(reactions[0].id, ids[0]);
	EXPECT_EQ(reactions[0].age, 30U);
	EXPECT_FLOAT_EQ(reactions[0].reach, 12.0f);
	EXPECT_EQ(reactions[0].firstTaken, std::optional<uint32_t>(0));
	EXPECT_FALSE(reactions[1].spreads);
	// The first taker of the file joined first, so the last to join is first in the order of the takers
	const auto& first = registry.Get<const LivingReaction>(_villagers[1]);
	const auto& second = registry.Get<const LivingReaction>(_villagers[0]);
	EXPECT_EQ(first.reaction, ids[0]);
	EXPECT_EQ(second.reaction, ids[0]);
	EXPECT_EQ(first.type, Reaction::LookAtObject);
	EXPECT_LT(first.joined, second.joined);
	EXPECT_EQ(first.startTurn, 5000U);
	// The restore gives nothing a reaction that it does not name
	const auto* third = registry.TryGet<const LivingReaction>(_villagers[2]);
	EXPECT_TRUE(third == nullptr || third->reaction == 0);
}

// The time of a hand's pick-up reaction starts at once. The reaction ends when no living thing is near to take it up,
// for example when the hand of a rival god picks up a thing far from all people. A reaction that only times out after
// the first take stays.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AHandPickUpThatNobodyTakesUpEndsWhenItsTimeIsUp)
{
	auto& registry = Locator::entitiesRegistry::value();
	const glm::vec3 farAway(2500.0f, 0.0f, 2500.0f);
	const auto hand = registry.Create();
	registry.Assign<Transform>(hand, farAway, glm::mat3(1.0f), glm::vec3(1.0f));
	const auto timed = _reactions.Create({.initiator = hand,
	                                      .type = Reaction::ReactToHandPickUp,
	                                      .player = PlayerNames::PLAYER_TWO,
	                                      .position = farAway,
	                                      .onCast = true});
	const auto untimed = _reactions.Create(
	    {.initiator = hand, .type = Reaction::ReactToHandPickUp, .player = PlayerNames::PLAYER_TWO, .position = farAway});
	// The row gives 80 turns: the reaction stays until they are over
	for (int i = 0; i < 80; ++i)
	{
		PlayTurn();
	}
	EXPECT_TRUE(_reactions.IsActive(timed));
	// Each reaction has one turn in each few turns, so 120 more turns are sufficient
	for (int i = 0; i < 120; ++i)
	{
		PlayTurn();
	}
	EXPECT_FALSE(_reactions.IsActive(timed));
	EXPECT_TRUE(_reactions.IsActive(untimed));
	// Nobody took either of them up
	for (const auto villager : _villagers)
	{
		const auto* state = registry.TryGet<const LivingReaction>(villager);
		EXPECT_TRUE(state == nullptr || (state->reaction != timed && state->reaction != untimed));
	}
}

TEST(ReactionRules, TheReachComesBeforeTheRuleOfTheKind)
{
	using openblack::magic::villager_reaction::PassesReachGate;
	EXPECT_TRUE(PassesReachGate(true, 60.0f, 0.0f));
	// The reach itself is in reach
	EXPECT_TRUE(PassesReachGate(true, 60.0f, 60.0f));
	EXPECT_FALSE(PassesReachGate(true, 60.0f, 60.5f));
	// A living thing whose kind does not react to the reaction gets no priority
	EXPECT_FALSE(PassesReachGate(false, 60.0f, 0.0f));
}

TEST_F(Reactions, ACreatureMakesNoDrawForWhatItReactsToWhenThatIsOutOfReach)
{
	auto& registry = Locator::entitiesRegistry::value();
	for (const auto villager : _villagers)
	{
		registry.Destroy(villager);
	}
	Locator::entitiesMap::value().Sync();
	auto& random = static_cast<CountedGameRandom&>(Locator::gameRandom::emplace<CountedGameRandom>());
	// The creature reacts to a thing of another player that was crushed 100 m away, farther than the reach of 60 m
	auto crushed = Miracle(Reaction::ReactToObjectCrushed);
	crushed.initiator = static_cast<entt::entity>(1001);
	crushed.player = PlayerNames::PLAYER_TWO;
	crushed.position = k_Here + glm::vec3(100.0f, 0.0f, 0.0f);
	const auto held = _reactions.Create(crushed);
	registry.AssignOrReplace<LivingReaction>(_creature,
	                                         LivingReaction {.reaction = held, .type = Reaction::ReactToObjectCrushed});
	ASSERT_EQ(random.draws, 0u);
	// A new reaction reaches the creature. The creature weighs what it reacts to, but makes no draw for it
	_reactions.Create(Miracle());
	EXPECT_EQ(random.draws, 0u);
	// Near the crushed thing, the creature makes the draw for a thing of another player
	registry.Get<Transform>(_creature).position = crushed.position;
	Locator::entitiesMap::value().Sync();
	auto near = Miracle();
	near.position = crushed.position;
	_reactions.Create(near);
	EXPECT_EQ(random.draws, 1u);
	Locator::gameRandom::reset();
}

TEST_F(Reactions, ACreatureTakesUpTheFaintingOfItsOwnFart)
{
	auto& row = _info->reaction.at(static_cast<size_t>(Reaction::Fainting));
	row.priority = 200;
	row.maxReactionDistance = 50.0f;
	row.howImportantIsDistance = 0.4f;
	row.numGameTurnsForCreatureToReact = 600;
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	// The creature makes the reaction, and the reaction reaches the creature first
	const auto id = _reactions.Create(
	    {.initiator = _creature, .type = Reaction::Fainting, .player = PlayerNames::PLAYER_ONE, .position = k_Here});
	EXPECT_EQ(registry.Get<const LivingReaction>(_creature).reaction, id);
	// A villager does not take up a reaction that it made itself
	auto own = Miracle(Reaction::LookAtObject);
	own.initiator = _villagers[0];
	const auto villagerOwn = _reactions.Create(own);
	const auto* state = registry.TryGet<const LivingReaction>(_villagers[0]);
	EXPECT_TRUE(state == nullptr || state->reaction != villagerOwn);
}

TEST_F(Reactions, AReactionStopsItsGroupTheLastToJoinFirst)
{
	auto& registry = Locator::entitiesRegistry::value();
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	std::vector<entt::entity> cows;
	for (const float x : {10.0f, 30.0f})
	{
		const auto cow = registry.Create();
		registry.Assign<Transform>(cow, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		auto& animal = registry.Assign<Animal>(cow);
		animal.type = AnimalInfo::Cow;
		animal.move.position = {map_coords::ToFixed(k_Here.x + x), map_coords::ToFixed(k_Here.z)};
		cows.push_back(cow);
	}
	Locator::entitiesMap::value().Sync();
	const auto id = _reactions.Create(Miracle(Reaction::LookAtObject));
	const auto& first = registry.Get<const LivingReaction>(cows[0]);
	const auto& second = registry.Get<const LivingReaction>(cows[1]);
	ASSERT_EQ(first.reaction, id);
	ASSERT_EQ(second.reaction, id);
	ASSERT_NE(first.joined, second.joined);
	const auto lastToJoin = first.joined > second.joined ? cows[0] : cows[1];
	const auto firstToJoin = first.joined > second.joined ? cows[1] : cows[0];
	_reactions.Remove(id);
	EXPECT_EQ(animals.stopped, (std::vector<entt::entity> {lastToJoin, firstToJoin}));
	Locator::animalSystem::reset();
}

TEST_F(Reactions, ACreatureThatLeftTheGroupStopsWhenItNextFindsTheReactionGone)
{
	auto& registry = Locator::entitiesRegistry::value();
	for (int turn = 0; turn < 3; ++turn)
	{
		PlayTurn();
	}
	const auto kind = static_cast<uint32_t>(Reaction::ReactToObjectCrushed);
	auto crushed = Miracle(Reaction::ReactToObjectCrushed);
	crushed.position = k_Here + glm::vec3(500.0f, 0.0f, 0.0f);
	const auto id = _reactions.Create(crushed);
	// The creature holds the reaction, but it left the group for a reaction that it did not keep
	auto& state = registry.AssignOrReplace<LivingReaction>(
	    _creature, LivingReaction {.reaction = id, .type = Reaction::ReactToObjectCrushed, .left = id});
	state.creatureMemory.Record(kind, 1);
	_reactions.Remove(id);
	const auto ended = _reactions.CurrentTurn();
	// The end of the reaction does not stop it
	EXPECT_EQ(registry.Get<const LivingReaction>(_creature).reaction, id);
	// In its next turn it finds the reaction gone and stops. Its memory of the kind comes up to that turn
	PlayTurn();
	const auto& after = registry.Get<const LivingReaction>(_creature);
	EXPECT_EQ(after.reaction, 0u);
	EXPECT_EQ(after.left, 0u);
	EXPECT_EQ(after.creatureMemory.LastReacted(kind), ended + 1);
}

/// Two cows that look at a thing that made a reaction, the thing having a kind given by a component
class ReactionsOfAGoneThing: public Reactions
{
protected:
	void SetUp() override
	{
		Reactions::SetUp();
		ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
		_info->pot.at(static_cast<size_t>(PotInfo::FoodPot)).associatedReaction = Reaction::LookAtObject;
		Locator::infoConstants::emplace(*_info);
		_animals = &static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
		_animals->available = true;
		auto& registry = Locator::entitiesRegistry::value();
		for (const float x : {10.0f, 30.0f})
		{
			const auto cow = registry.Create();
			registry.Assign<Transform>(cow, k_Here + glm::vec3(x, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
			auto& animal = registry.Assign<Animal>(cow);
			animal.type = AnimalInfo::Cow;
			animal.move.position = {map_coords::ToFixed(k_Here.x + x), map_coords::ToFixed(k_Here.z)};
			_cows.push_back(cow);
		}
		_thing = registry.Create();
		registry.Assign<Transform>(_thing, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		Locator::entitiesMap::value().Sync();
	}
	void TearDown() override
	{
		Locator::animalSystem::reset();
		Reactions::TearDown();
	}

	/// The thing makes a reaction that both cows take up. Gives its id.
	uint32_t MakeReaction(Reaction type = Reaction::LookAtObject)
	{
		auto source = Miracle(type);
		source.initiator = _thing;
		const auto id = _reactions.Create(source);
		const auto& registry = Locator::entitiesRegistry::value();
		for (const auto cow : _cows)
		{
			EXPECT_EQ(registry.Get<const LivingReaction>(cow).reaction, id);
		}
		return id;
	}

	FakeAnimals* _animals {nullptr};
	std::vector<entt::entity> _cows;
	entt::entity _thing {entt::null};
};

TEST_F(ReactionsOfAGoneThing, AReactionOfADeletedThingGoesWithoutAStopOfItsGroup)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto id = MakeReaction();
	registry.Destroy(_thing);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(id));
	// No cow stops when the reaction goes
	EXPECT_TRUE(_animals->stopped.empty());
	EXPECT_EQ(registry.Get<const LivingReaction>(_cows[0]).reaction, id);
	// Each cow stops in its next turn, as it finds the reaction gone, and keeps what it does
	_reactions.StartTurn();
	for (const auto cow : _cows)
	{
		_reactions.EndReactionIfOver(cow);
		EXPECT_EQ(registry.Get<const LivingReaction>(cow).reaction, 0u);
	}
	EXPECT_EQ(_animals->stopped, _cows);
	EXPECT_EQ(_animals->stops, (std::vector<bool> {false, false}));
}

TEST_F(ReactionsOfAGoneThing, TheDeletionOfABuildingStopsTheGroupOfItsReactionAtOnce)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<Abode>(_thing);
	const auto id = MakeReaction();
	registry.Destroy(_thing);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(id));
	EXPECT_EQ(_animals->stopped.size(), 2u);
	EXPECT_EQ(_animals->stops, (std::vector<bool> {true, true}));
	for (const auto cow : _cows)
	{
		EXPECT_EQ(registry.Get<const LivingReaction>(cow).reaction, 0u);
	}
}

TEST_F(ReactionsOfAGoneThing, TheDeletionOfEachFixedThingStopsTheGroupOfItsReactionAtOnce)
{
	auto& registry = Locator::entitiesRegistry::value();
	const std::vector<std::pair<std::string_view, std::function<void(entt::entity)>>> kinds {
	    {"temple", [&registry](entt::entity thing) { registry.Assign<Temple>(thing); }},
	    {"temple heart", [&registry](entt::entity thing) { registry.Assign<TempleHeart>(thing, entt::entity {entt::null}); }},
	    {"worship altar", [&registry](entt::entity thing) { registry.Assign<WorshipAltar>(thing); }},
	    {"puzzle totem", [&registry](entt::entity thing) { registry.Assign<PuzzleTotem>(thing); }},
	    {"town centre icon", [&registry](entt::entity thing) { registry.Assign<TownCentreIcon>(thing); }},
	    {"worship icon", [&registry](entt::entity thing) { registry.Assign<WorshipIcon>(thing); }},
	    {"vortex", [&registry](entt::entity thing) { registry.Assign<Vortex>(thing); }},
	};
	for (const auto& [name, assign] : kinds)
	{
		SCOPED_TRACE(name);
		if (!registry.Valid(_thing))
		{
			_thing = registry.Create();
			registry.Assign<Transform>(_thing, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		}
		for (const auto cow : _cows)
		{
			registry.Remove<LivingReaction>(cow);
		}
		_animals->stops.clear();
		assign(_thing);
		const auto id = MakeReaction();
		registry.Destroy(_thing);
		_reactions.ProcessTurn();
		EXPECT_FALSE(_reactions.IsActive(id));
		EXPECT_EQ(_animals->stops, (std::vector<bool> {true, true}));
	}
}

TEST_F(ReactionsOfAGoneThing, APotStopsTheGroupsOfAllItsReactionsOnlyWhenItCalledTheLivingToIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<Pot>(_thing, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	// A pot that did not call: its reaction goes without a stop of its group, also when it has the kind of the call
	const auto other = MakeReaction(Reaction::LookAtObject);
	registry.Destroy(_thing);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(other));
	EXPECT_TRUE(_animals->stopped.empty());
	// A pot that called: the deletion stops the group of each of its reactions
	_thing = registry.Create();
	registry.Assign<Transform>(_thing, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	auto& pot = registry.Assign<Pot>(_thing, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	for (const auto cow : _cows)
	{
		registry.Remove<LivingReaction>(cow);
	}
	auto call = Miracle(Reaction::LookAtObject);
	call.initiator = _thing;
	const auto id = pot_call::Make(_thing, pot, _reactions, call);
	ASSERT_TRUE(id.has_value());
	for (const auto cow : _cows)
	{
		ASSERT_EQ(registry.Get<const LivingReaction>(cow).reaction, *id);
	}
	registry.Destroy(_thing);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(*id));
	EXPECT_EQ(_animals->stops, (std::vector<bool> {true, true}));
}

TEST_F(ReactionsOfAGoneThing, TheDeletionOfAPotWhoseCallEndedStopsTheGroupsOfItsOtherReactions)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& pot = registry.Assign<Pot>(_thing, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	// The pot calls, and its call ends. The pot keeps that it called.
	auto call = Miracle(Reaction::LookAtObject);
	call.initiator = _thing;
	const auto id = pot_call::Make(_thing, pot, _reactions, call);
	ASSERT_TRUE(id.has_value());
	_reactions.Remove(*id);
	ASSERT_TRUE(pot.calling);
	_animals->stopped.clear();
	_animals->stops.clear();
	for (const auto cow : _cows)
	{
		registry.Remove<LivingReaction>(cow);
	}
	// A later reaction of the pot of another kind, as when the pot flies
	const auto other = MakeReaction(Reaction::LookAtObject);
	registry.Destroy(_thing);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(other));
	EXPECT_EQ(_animals->stops, (std::vector<bool> {true, true}));
}

TEST_F(ReactionsOfAGoneThing, TheCallOfAPotMakesItsEarlierReactionsStopTheirGroupWhenThePotGoes)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& pot = registry.Assign<Pot>(_thing, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	const auto other = MakeReaction(Reaction::LookAtObject);
	const auto stopsOf = [this](uint32_t id) { return _reactions.Find(id).value().stopsGroupWhenGone; };
	EXPECT_FALSE(stopsOf(other));
	auto call = Miracle(Reaction::ReactToFood);
	call.initiator = _thing;
	ASSERT_TRUE(pot_call::Make(_thing, pot, _reactions, call).has_value());
	EXPECT_TRUE(stopsOf(other));
}

TEST_F(ReactionsOfAGoneThing, TheRemovalOfTheCallOfAPotEndsAllItsReactionsOnlyWhenItCalled)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& pot = registry.Assign<Pot>(_thing, Pot {.amount = 10, .maxAmount = 100, .type = PotInfo::FoodPot});
	const auto other = MakeReaction(Reaction::LookAtObject);
	// A pot that did not call keeps its reaction
	pot_call::Remove(_thing, pot, _reactions);
	EXPECT_TRUE(_reactions.IsActive(other));
	EXPECT_TRUE(_animals->stopped.empty());
	// A pot that called ends all its reactions, and their groups stop
	pot.calling = true;
	pot_call::Remove(_thing, pot, _reactions);
	EXPECT_FALSE(pot.calling);
	EXPECT_FALSE(_reactions.IsActive(other));
	EXPECT_EQ(_animals->stops, (std::vector<bool> {true, true}));
}

TEST_F(ReactionsOfAGoneThing, TheRemovalOfAllTheReactionsOfAThingEndsTheNewestFirst)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto older = MakeReaction(Reaction::LookAtObject);
	// Only the second cow takes the newer reaction
	registry.Remove<LivingReaction>(_cows[1]);
	auto source = Miracle(Reaction::LookAtObject);
	source.initiator = _thing;
	const auto newer = _reactions.Create(source);
	ASSERT_EQ(registry.Get<const LivingReaction>(_cows[0]).reaction, older);
	ASSERT_EQ(registry.Get<const LivingReaction>(_cows[1]).reaction, newer);
	_reactions.RemoveFrom(_thing);
	EXPECT_EQ(_animals->stopped, (std::vector<entt::entity> {_cows[1], _cows[0]}));
}

TEST_F(ReactionsOfAGoneThing, TheReactionOfAVillagerGoesWhenTheVillagerDies)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[2];
	auto source = Miracle(Reaction::LookAtObject);
	source.initiator = villager;
	const auto id = _reactions.Create(source);
	_reactions.ProcessTurn();
	ASSERT_TRUE(_reactions.IsActive(id));
	// The villager starts to die: its top state is the state of its death, which the table marks as final. Its final
	// slot keeps the state that it had before.
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Dying)).isFinalState = 1;
	Locator::infoConstants::emplace(*_info);
	auto& action = registry.Get<LivingAction>(villager);
	action.states.at(static_cast<size_t>(LivingAction::Index::Top)) = static_cast<uint8_t>(VillagerStates::Dying);
	_reactions.ProcessTurn();
	EXPECT_FALSE(_reactions.IsActive(id));
	EXPECT_TRUE(_animals->stopped.empty());
}

TEST_F(Reactions, ANewCreatureMakesItsReactionAtOnceAndTheSpreadDoesNotReachIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = registry.Create();
	registry.Assign<Transform>(creature, k_Here + glm::vec3(2.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Creature>(creature).owner = PlayerNames::PLAYER_TWO;
	_reactions.CreateForNewCreature(creature, PlayerNames::PLAYER_TWO, k_Here + glm::vec3(2.0f, 0.0f, 0.0f));
	const auto reactions = _reactions.GetReactions();
	ASSERT_EQ(reactions.size(), 1u);
	EXPECT_EQ(reactions[0].source.initiator, creature);
	EXPECT_EQ(reactions[0].source.type, Reaction::ReactToCreature);
	EXPECT_EQ(reactions[0].source.player, PlayerNames::PLAYER_TWO);
	EXPECT_TRUE(reactions[0].stopsGroupWhenGone);
	// The spread does not come to the new creature itself
	EXPECT_EQ(registry.TryGet<const LivingReaction>(creature), nullptr);
}

TEST_F(Reactions, AGameTurnMakesNoReactionForACreatureThatHasNone)
{
	// Only the creation of a creature makes its reaction, so a creature whose reaction went does not get it again
	PlayTurn();
	EXPECT_FALSE(std::ranges::any_of(_reactions.GetReactions(), [this](const auto& reaction) {
		return reaction.source.initiator == _creature && reaction.source.type == Reaction::ReactToCreature;
	}));
}

namespace
{
/// Game turns in ten seconds: a living thing changes to a more urgent reaction of another kind only after this time
constexpr int k_TenSeconds = 100;

/// Makes the states of a look and of a flight final states, as in the game's data. Thus a villager in them is free
/// for a reaction.
void MakeReactionStatesFinal(InfoConstants& info)
{
	for (const auto state : {VillagerStates::FleeingFromObjectReaction, VillagerStates::LookingAtObjectReaction})
	{
		info.villagerStateTable.at(static_cast<size_t>(state)).isFinalState = 1;
	}
	Locator::infoConstants::emplace(info);
}
} // namespace

// A villager weighs a reaction that it made, as it weighs every other reaction
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerWeighsAReactionThatItMadeItself)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	const auto id = _reactions.Create({.initiator = villager,
	                                   .type = Reaction::FleeFromObject,
	                                   .player = PlayerNames::NEUTRAL,
	                                   .position = k_Here,
	                                   .playerless = true});
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, id);
	EXPECT_EQ(StateOf(villager), VillagerStates::FleeingFromObjectReaction);
}

// A villager that changes to a more urgent reaction leaves the group of the old reaction with no stop. Its memory of the
// old kind stays as it was, and the end of the old reaction does not stop it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerThatChangesToAMoreUrgentReactionKeepsItsMemoryOfTheOldKind)
{
	MakeReactionStatesFinal(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	reactions.StartTurn();
	const auto old = reactions.Create(Miracle(Reaction::LookAtObject));
	ASSERT_EQ(registry.Get<const LivingReaction>(villager).reaction, old);
	const auto& memory = registry.Get<const VillagerReactionMemory>(villager).memory;
	const auto lookedAt = memory.LastReacted(static_cast<uint32_t>(Reaction::LookAtObject));
	for (int turn = 0; turn < k_TenSeconds; ++turn)
	{
		reactions.StartTurn();
	}
	const auto urgent = reactions.Create(Miracle(Reaction::FleeFromSpell));
	const auto& state = registry.Get<const LivingReaction>(villager);
	EXPECT_EQ(state.reaction, urgent);
	EXPECT_EQ(state.left, 0u);
	EXPECT_EQ(StateOf(villager), VillagerStates::FleeingFromObjectReaction);
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::LookAtObject)), lookedAt);
	reactions.Remove(old);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, urgent);
	EXPECT_EQ(StateOf(villager), VillagerStates::FleeingFromObjectReaction);
	Locator::reactionSystem::reset();
}

// When the state that the villager leaves for the new reaction stops the old reaction, the memory of the old kind comes
// up to now. The villager holds the new reaction.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerWhoseOldStateStopsTheOldReactionHoldsTheNewOne)
{
	MakeReactionStatesFinal(*_info);
	// The state of the flight is not a state of a reaction here. Thus the look leaves its reaction when it goes into it
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::FleeingFromObjectReaction)).isReactionState = 0;
	Locator::infoConstants::emplace(*_info);
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	reactions.StartTurn();
	const auto old = reactions.Create(Miracle(Reaction::LookAtObject));
	ASSERT_EQ(registry.Get<const LivingReaction>(villager).reaction, old);
	for (int turn = 0; turn < k_TenSeconds; ++turn)
	{
		reactions.StartTurn();
	}
	const auto urgent = reactions.Create(Miracle(Reaction::FleeFromSpell));
	const auto& state = registry.Get<const LivingReaction>(villager);
	EXPECT_EQ(state.reaction, urgent);
	EXPECT_EQ(state.type, Reaction::FleeFromSpell);
	EXPECT_EQ(StateOf(villager), VillagerStates::FleeingFromObjectReaction);
	const auto& memory = registry.Get<const VillagerReactionMemory>(villager).memory;
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::LookAtObject)), reactions.CurrentTurn());
	Locator::reactionSystem::reset();
}

// A villager that changes to a kind that it never takes up keeps its reaction, but leaves the group of that reaction.
// The end of the reaction does not stop it. It stops, with no change of state, when it next finds the reaction gone.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerThatChangesToAKindItNeverTakesUpLeavesTheGroupOfItsReaction)
{
	MakeReactionStatesFinal(*_info);
	_info->reaction.at(static_cast<size_t>(Reaction::ReactToHandPickUp)).priority = 200;
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	PlayTurn();
	const auto old = _reactions.Create(Miracle(Reaction::LookAtObject));
	ASSERT_EQ(registry.Get<const LivingReaction>(villager).reaction, old);
	for (int turn = 0; turn < k_TenSeconds; ++turn)
	{
		_reactions.StartTurn();
	}
	_reactions.Create(Miracle(Reaction::ReactToHandPickUp));
	const auto& state = registry.Get<const LivingReaction>(villager);
	EXPECT_EQ(state.reaction, old);
	EXPECT_EQ(state.left, old);
	const auto& memory = registry.Get<const VillagerReactionMemory>(villager).memory;
	EXPECT_EQ(memory.LastReacted(static_cast<uint32_t>(Reaction::ReactToHandPickUp)), _reactions.CurrentTurn());
	_reactions.Remove(old);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, old);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
	PlayTurn();
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).reaction, 0u);
	EXPECT_EQ(registry.Get<const LivingReaction>(villager).left, 0u);
	EXPECT_EQ(StateOf(villager), VillagerStates::LookingAtObjectReaction);
}

// An animal that changes to a more urgent reaction does not stop the old reaction. When it does not take up the new
// reaction, it keeps the old reaction out of its group.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AnAnimalThatDoesNotTakeUpAMoreUrgentReactionKeepsTheOldOneOutOfItsGroup)
{
	auto& registry = Locator::entitiesRegistry::value();
	ReactToEverything(_info->animal.at(static_cast<size_t>(AnimalInfo::Cow)));
	Locator::infoConstants::emplace(*_info);
	auto& animals = static_cast<FakeAnimals&>(Locator::animalSystem::emplace<FakeAnimals>());
	animals.available = true;
	const auto cow = registry.Create();
	registry.Assign<Transform>(cow, k_Here + glm::vec3(10.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& animal = registry.Assign<Animal>(cow);
	animal.type = AnimalInfo::Cow;
	animal.move.position = {map_coords::ToFixed(k_Here.x + 10.0f), map_coords::ToFixed(k_Here.z)};
	Locator::entitiesMap::value().Sync();
	_reactions.StartTurn();
	const auto old = _reactions.Create(Miracle(Reaction::LookAtObject));
	ASSERT_EQ(registry.Get<const LivingReaction>(cow).reaction, old);
	for (int turn = 0; turn < k_TenSeconds; ++turn)
	{
		_reactions.StartTurn();
	}
	// The fake animals take up no flight
	_reactions.Create(Miracle(Reaction::FleeFromSpell));
	const auto& state = registry.Get<const LivingReaction>(cow);
	EXPECT_EQ(state.reaction, old);
	EXPECT_EQ(state.left, old);
	EXPECT_TRUE(animals.stopped.empty());
	_reactions.Remove(old);
	EXPECT_TRUE(animals.stopped.empty());
	Locator::animalSystem::reset();
}

// A villager that goes to bow to a creature goes into the walk towards the creature also when its states refuse the
// walk. Then it keeps the state that it works towards.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(Reactions, AVillagerGoesIntoTheWalkTowardsTheCreatureAlsoWhenItsStatesRefuseTheWalk)
{
	Locator::reactionSystem::emplace<ecs::systems::ReactionSystem>();
	auto& reactions = Locator::reactionSystem::value();
	auto& registry = Locator::entitiesRegistry::value();
	const auto villager = _villagers[0];
	registry.Get<Villager>(villager).town = entt::null;
	// The creature's reaction is far from every villager, so that only the villager given it holds it
	const auto id = reactions.Create({.initiator = _creature,
	                                  .type = Reaction::ReactToCreature,
	                                  .player = PlayerNames::PLAYER_ONE,
	                                  .position = k_Here + glm::vec3(2000.0f, 0.0f, 0.0f)});
	registry.AssignOrReplace<LivingReaction>(villager, LivingReaction {.reaction = id, .type = Reaction::ReactToCreature});
	// In the air, the villager refuses every walk
	auto& action = registry.Get<LivingAction>(villager);
	action.states.at(static_cast<size_t>(LivingAction::Index::Top)) =
	    static_cast<uint8_t>(VillagerStates::InitialiseRespectCreatureReaction);
	action.states.at(static_cast<size_t>(LivingAction::Index::Final)) = static_cast<uint8_t>(VillagerStates::Flying);
	villager_creature::InitialiseRespectCreatureReaction(action);
	EXPECT_EQ(StateOf(villager), VillagerStates::MoveTowardsCreatureReaction);
	EXPECT_EQ(static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Final))),
	          VillagerStates::Flying);
	Locator::reactionSystem::reset();
}
