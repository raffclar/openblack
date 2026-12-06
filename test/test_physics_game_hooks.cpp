/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The game's kinds of thing in the physics, in a world of their own: shields pay for blows, creatures are hurt and
// angered by what strikes them, a temple's heart passes blows on to its towns and beams at what takes them, resources
// go into stores, an animal dropped in the sea teaches the dropper's creature, and the player's creature learns from
// what the hand threw.

#include <cmath>

#include <algorithm>
#include <bit>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <gtest/gtest.h>

#include "3D/ModelSurface.h"
#include "Common/GUtilsAngle.h"
#include "Common/GameRandom.h"
#include "Common/ModelInverseSquareRoot.h"
#include "Common/X87Vector.h"
#include "Creature/CreatureDeeds.h"
#include "Creature/CreatureDesires.h"
#include "Creature/CreaturePlanner.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/GodHand.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingPhysics.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/PhysicsGameHooks.h"
#include "ECS/PhysicsHooksWorld.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerFire.h"
#include "ECS/Systems/Implementations/VillagerPhysics.h"
#include "ECS/TempleHeartPassOn.h"
#include "Help/HelpProfile.h"
#include "Physics/Body.h"
#include "Physics/LivingRules.h"
#include "Physics/TempleHeart.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace living = openblack::physics::living;
namespace temple_heart = openblack::physics::temple_heart;

namespace
{
/// Things that break buildings are the ones given bodies here
class FakeDynamics final: public DynamicsSystemInterface
{
public:
	PhysicsEntry* Find(entt::entity object) override
	{
		const auto found = std::ranges::find(entries, object, [](const auto& entry) { return entry->entity; });
		return found != entries.end() ? found->get() : nullptr;
	}
	[[nodiscard]] bool PhysicallyDestroysAbodes(entt::entity object) const override
	{
		return std::ranges::find(rocks, object) != rocks.end();
	}
	PhysicsStarted InitialisePhysics(entt::entity object, const PhysicsStart& start) override
	{
		launched.emplace_back(object, start);
		return {};
	}

	/// A rock flying with a velocity, a cube two metres across weighing ten
	PhysicsEntry& AddRock(entt::entity rock, glm::vec3 velocity, std::optional<PlayerNames> player)
	{
		rocks.push_back(rock);
		auto& entry = *entries.emplace_back(std::make_unique<PhysicsEntry>());
		entry.entity = rock;
		entry.player = player;
		physics::Shape cube;
		for (int i = 0; i < 8; ++i)
		{
			cube.points.emplace_back((i & 1) != 0 ? 1.0f : -1.0f, (i & 2) != 0 ? 1.0f : -1.0f, (i & 4) != 0 ? 1.0f : -1.0f);
		}
		cube.faces = {{0, 1, 3}};
		cube.radius = glm::length(glm::vec3(1.0f));
		entry.body = std::make_unique<physics::Body>(
		    physics::BodySetup {.scale = 1.0f, .halfHeight = 1.0f, .mass = 10.0f, .material = {.spinKeptPerSecond = 0.5f}},
		    cube);
		entry.body->SetUpPose({.axes = glm::mat3(1.0f), .origin = glm::vec3(5.0f, 1.0f, 5.0f)});
		entry.body->velocity = velocity;
		return entry;
	}

	std::vector<std::unique_ptr<PhysicsEntry>> entries;
	std::vector<entt::entity> rocks;
	std::vector<std::pair<entt::entity, PhysicsStart>> launched;
};

class FakeWorld final: public physics_hooks::World
{
public:
	struct Effect
	{
		entt::entity object;
		magic::EffectValues values;
		magic::EffectSource source;
	};
	struct Deed
	{
		size_t deed;
		entt::entity object;
		PlayerNames player;
	};
	struct Shield
	{
		entt::entity shield;
		entt::entity hitter;
		float momentum;
		std::optional<PlayerNames> player;
	};

	[[nodiscard]] Registry& Entities() override { return registry; }
	[[nodiscard]] std::optional<float> LandHeight(glm::vec2 /*point*/) const override { return 0.0f; }
	[[nodiscard]] uint32_t Turn() const override { return turn; }
	[[nodiscard]] GameRandomInterface* Random() override { return random; }
	[[nodiscard]] bool PersonPlays(PlayerNames player) const override { return persons.contains(player); }
	[[nodiscard]] std::optional<PlayerNames> OwnPlayer() const override { return ownPlayer; }
	[[nodiscard]] bool IsAllied(PlayerNames player, PlayerNames other) const override
	{
		return alliances.contains({player, other});
	}
	[[nodiscard]] float LifeOf(entt::entity object) const override
	{
		const auto life = lives.find(object);
		return life != lives.end() ? life->second : 1.0f;
	}
	[[nodiscard]] float HeightOf(entt::entity /*object*/) const override { return 10.0f; }
	[[nodiscard]] const GAbodeInfo* AbodeInfoOf(entt::entity /*object*/) const override { return nullptr; }
	[[nodiscard]] bool IsToy(entt::entity object) const override { return std::ranges::find(toys, object) != toys.end(); }
	[[nodiscard]] bool IsRock(entt::entity /*object*/) const override { return false; }
	[[nodiscard]] float WeightOf(entt::entity /*object*/) const override { return 1.0f; }
	void LeaveGhost(entt::entity object) override { ghosts.push_back(object); }
	void Remove(entt::entity object) override { removed.push_back(object); }
	[[nodiscard]] std::optional<magic::EffectValues> Crush() const override
	{
		magic::EffectValues values;
		values[magic::EffectKind::Crush] = 1.0f;
		return values;
	}
	[[nodiscard]] bool HasMagic() const override { return true; }
	void ApplyEffect(entt::entity object, const magic::EffectValues& values, const magic::EffectSource& source) override
	{
		effects.push_back({.object = object, .values = values, .source = source});
	}
	void ShieldImpact(entt::entity shield, entt::entity hitter, float momentum, std::optional<PlayerNames> player) override
	{
		shields.push_back({.shield = shield, .hitter = hitter, .momentum = momentum, .player = player});
	}
	[[nodiscard]] std::optional<VillagerStates> VillagerStateOf(entt::entity villager, bool final) const override
	{
		const auto& states = final ? finalStates : topStates;
		const auto found = states.find(villager);
		return found != states.end() ? std::optional(found->second) : std::nullopt;
	}
	[[nodiscard]] std::optional<uint32_t> StartHeartBeamSource(glm::vec3 /*position*/, PlayerNames player) override
	{
		beamSourcePlayers.push_back(player);
		return 7U;
	}
	void AddPlasma(uint32_t source, const particles::PlasmaCommand& command) override { plasma.emplace_back(source, command); }
	[[nodiscard]] std::vector<model_surface::Triangle> DrawnTrianglesOf(entt::entity /*object*/) const override
	{
		return triangles;
	}
	[[nodiscard]] glm::mat4 PlacementOf(entt::entity /*object*/) const override { return placement; }
	void PlaySound(entt::id_type sound, glm::vec3 /*position*/, entt::entity /*owner*/) override { sounds.push_back(sound); }
	void PassOnBlowToBuilding(DynamicsSystemInterface& /*dynamics*/, entt::entity building, PhysicsEntry& /*struck*/,
	                          const ImpactInfo& /*impact*/) override
	{
		passedOn.push_back(building);
	}
	void StrikeBuilding(DynamicsSystemInterface& /*dynamics*/, PhysicsEntry& entry, const ImpactInfo& /*impact*/) override
	{
		struckBuildings.push_back(entry.entity);
	}
	void StrikeVortex(entt::entity vortex, entt::entity hitter, const components::DrawnIntoVortex::Flight& flight) override
	{
		struckVortices.push_back({vortex, hitter, flight});
	}
	[[nodiscard]] std::optional<entt::entity> PieceAtRest(DynamicsSystemInterface& /*dynamics*/, PhysicsEntry* /*entry*/,
	                                                      entt::entity /*piece*/, bool /*insert*/) override
	{
		return std::nullopt;
	}
	[[nodiscard]] ResourceStoreSystemInterface::ObjectResource ResourceOf(entt::entity object) const override
	{
		const auto found = resources.find(object);
		return found != resources.end() ? found->second : ResourceStoreSystemInterface::ObjectResource {};
	}
	[[nodiscard]] bool HasStores() const override { return true; }
	[[nodiscard]] bool IsStore(entt::entity store, ResourceType /*type*/) const override
	{
		return std::ranges::find(stores, store) != stores.end();
	}
	bool TakeObject(entt::entity store, entt::entity object, std::optional<PlayerNames> giver) override
	{
		taken.emplace_back(store, object);
		givers.push_back(giver);
		return true;
	}
	uint32_t AddToPile(entt::entity /*pile*/, ResourceType /*type*/, uint32_t amount, bool /*poisoned*/) override
	{
		return std::min(amount, pileRoom);
	}
	void AnswerDrop(entt::entity pile, PlayerNames giver) override { answeredDrops.emplace_back(pile, giver); }
	void CountHelpEvent(uint32_t event) override { helpEvents.push_back(event); }
	void SetDying(entt::entity /*animal*/) override {}
	[[nodiscard]] bool HasMinds() const override { return true; }
	[[nodiscard]] const creature_mind_tables::Tables* MindTables() const override { return nullptr; }
	void PlayerDid(size_t deed, glm::vec3 /*point*/, entt::entity object, PlayerNames player) override
	{
		deeds.push_back({.deed = deed, .object = object, .player = player});
	}
	void UpdateAttitudeFromFeedback(entt::entity /*creature*/, float feedback) override { feedbacks.push_back(feedback); }
	void ChangeDesireSource(entt::entity /*creature*/, uint32_t source, float amount) override
	{
		desireSources.emplace_back(source, amount);
	}
	bool ForceCatch(entt::entity creature, entt::entity object) override
	{
		catches.emplace_back(creature, object);
		return true;
	}
	[[nodiscard]] bool HasCreatureBodies() const override { return true; }
	void KickSway(entt::entity creature, glm::vec3 /*force*/, glm::vec3 point) override { sways.emplace_back(creature, point); }
	[[nodiscard]] std::optional<float> AnimationDuration(entt::entity /*creature*/, size_t /*animation*/) override
	{
		return stepMs;
	}
	[[nodiscard]] std::optional<glm::vec3> AnimationTravel(entt::entity /*creature*/, size_t /*animation*/) override
	{
		return stepTravel;
	}
	[[nodiscard]] std::optional<float> CatchMs(entt::entity /*creature*/) const override { return catchMs; }
	[[nodiscard]] bool HandHolds(entt::entity /*creature*/) const override { return false; }
	[[nodiscard]] bool HasCreatureActions() const override { return true; }
	[[nodiscard]] bool CanBeCaught(entt::entity /*object*/) const override { return true; }
	[[nodiscard]] bool FreeToCatch(entt::entity /*creature*/) const override { return freeToCatch; }
	void Catch(entt::entity /*creature*/, entt::entity /*object*/) override {}
	void StopCreature(entt::entity /*creature*/) override {}
	void DropCarriedLog(systems::DynamicsSystemInterface& /*dynamics*/, entt::entity villager,
	                    const systems::DroppedLogStart& start) override
	{
		droppedLogs.emplace_back(villager, start);
	}
	std::vector<std::pair<entt::entity, systems::DroppedLogStart>> droppedLogs;

	Registry registry;
	uint32_t turn {0};
	GameRandomInterface* random {nullptr};
	std::vector<model_surface::Triangle> triangles;
	glm::mat4 placement {1.0f};
	std::vector<entt::entity> toys;
	std::vector<entt::entity> stores;
	std::map<entt::entity, ResourceStoreSystemInterface::ObjectResource> resources;
	std::vector<entt::entity> ghosts;
	std::vector<entt::entity> removed;
	std::vector<Effect> effects;
	std::vector<Shield> shields;
	std::vector<PlayerNames> beamSourcePlayers;
	std::vector<std::pair<uint32_t, particles::PlasmaCommand>> plasma;
	std::vector<entt::id_type> sounds;
	std::vector<entt::entity> passedOn;
	std::map<entt::entity, float> lives;
	std::vector<entt::entity> struckBuildings;
	struct StruckVortex
	{
		entt::entity vortex;
		entt::entity hitter;
		components::DrawnIntoVortex::Flight flight;
	};
	std::vector<StruckVortex> struckVortices;
	std::vector<uint32_t> helpEvents;
	std::vector<std::pair<entt::entity, entt::entity>> taken;
	/// The player that each take gave the store
	std::vector<std::optional<PlayerNames>> givers;
	/// How much a pile takes of what it is given
	uint32_t pileRoom {1000};
	std::vector<std::pair<entt::entity, PlayerNames>> answeredDrops;
	std::vector<Deed> deeds;
	std::vector<float> feedbacks;
	std::vector<std::pair<uint32_t, float>> desireSources;
	std::vector<std::pair<entt::entity, glm::vec3>> sways;
	/// The state of each villager now, and the state that it goes to at the end of its state
	std::map<entt::entity, VillagerStates> topStates;
	std::map<entt::entity, VillagerStates> finalStates;
	/// How a creature's catch is timed; none until a test gives them
	std::optional<float> catchMs;
	std::optional<float> stepMs;
	std::optional<glm::vec3> stepTravel;
	bool freeToCatch {true};
	std::vector<std::pair<entt::entity, entt::entity>> catches;
	/// The players that a person plays: in a game alone, only the first player
	std::set<PlayerNames> persons {PlayerNames::PLAYER_ONE};
	/// The player of this computer
	PlayerNames ownPlayer {PlayerNames::PLAYER_ONE};
	/// Each pair is a player and the other player that it is the ally of
	std::set<std::pair<PlayerNames, PlayerNames>> alliances;
};

struct Fixture
{
	Fixture()
	{
		auto made = std::make_unique<FakeWorld>();
		world = made.get();
		hooks = std::make_unique<PhysicsGameHooks>(std::move(made));
	}

	/// Something struck by a rock of a momentum, thrown by a player
	ImpactInfo StrikeWithRock(entt::entity object, float momentum, std::optional<PlayerNames> player, float knock = 0.0f)
	{
		const auto rock = world->registry.Create();
		auto& rockEntry = dynamics.AddRock(rock, glm::vec3(0.0f, 0.0f, -1.0f), player);
		rockEntry.body->velocity *= momentum / rockEntry.body->Mass();
		struck.entity = object;
		const ImpactInfo impact {.impact = knock, .hitBy = rock, .player = player};
		hooks->ReactToImpact(dynamics, struck, impact);
		return impact;
	}

	FakeWorld* world {nullptr};
	std::unique_ptr<PhysicsGameHooks> hooks;
	FakeDynamics dynamics;
	PhysicsEntry struck;
};
} // namespace

TEST(PhysicsGameHooks, APhysicalShieldPaysForABlowByItsMomentum)
{
	Fixture f;
	const auto shield = f.world->registry.Create();
	f.world->registry.Assign<MagicShield>(shield, MagicShield {.kind = MagicShield::Kind::Physical});
	const auto impact = f.StrikeWithRock(shield, 1500.0f, PlayerNames::PLAYER_TWO);
	ASSERT_EQ(f.world->shields.size(), 1U);
	EXPECT_EQ(f.world->shields[0].shield, shield);
	EXPECT_EQ(f.world->shields[0].hitter, impact.hitBy);
	EXPECT_NEAR(f.world->shields[0].momentum, 1500.0f, 0.01f);
	EXPECT_EQ(f.world->shields[0].player, std::optional(PlayerNames::PLAYER_TWO));
}

TEST(PhysicsGameHooks, ACreatureStruckIsHurtAndItsOwnPlayersBlowMakesItThinkLessOfThePlayer)
{
	Fixture f;
	const auto creature = f.world->registry.Create();
	auto& body = f.world->registry.Assign<Creature>(creature);
	body.owner = PlayerNames::PLAYER_ONE;
	body.size = 1.0f;
	constexpr float k_Knock = 1.0e6f;
	const auto impact = f.StrikeWithRock(creature, 100.0f, PlayerNames::PLAYER_ONE, k_Knock);
	const auto crush = living::CreatureCrush(k_Knock, living::CreatureMass(1.0f, 0.0f, 0.0f));
	ASSERT_TRUE(crush.has_value());

	// It sways where the rock is, takes the rock's crush as the thrower's, applied by the rock
	ASSERT_EQ(f.world->sways.size(), 1U);
	EXPECT_EQ(f.world->sways[0].second, f.dynamics.Find(impact.hitBy)->body->Centre());
	ASSERT_EQ(f.world->effects.size(), 1U);
	EXPECT_FLOAT_EQ(f.world->effects[0].values[magic::EffectKind::Crush], *crush);
	EXPECT_EQ(f.world->effects[0].source.player, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->effects[0].source.appliedBy, std::optional(impact.hitBy));
	EXPECT_TRUE(f.world->effects[0].source.blow);
	EXPECT_EQ(f.world->effects[0].source.point, std::optional(f.dynamics.Find(impact.hitBy)->body->Centre()));
	// Its own player struck it, and every blow angers and frightens it
	EXPECT_EQ(f.world->feedbacks, std::vector<float> {-*crush});
	const std::vector<std::pair<uint32_t, float>> sources {{creature_desires::sources::k_FearFromDamage, *crush},
	                                                       {creature_desires::sources::k_AngerFromDamage, *crush}};
	EXPECT_EQ(f.world->desireSources, sources);
}

TEST(PhysicsGameHooks, AnotherPlayersBlowHurtsFrightensAndAngersACreatureButLeavesItsFeelingForItsOwnPlayer)
{
	Fixture f;
	const auto creature = f.world->registry.Create();
	auto& body = f.world->registry.Assign<Creature>(creature);
	body.owner = PlayerNames::PLAYER_ONE;
	body.size = 1.0f;
	constexpr float k_Knock = 1.0e6f;
	f.StrikeWithRock(creature, 100.0f, PlayerNames::PLAYER_TWO, k_Knock);
	const auto crush = living::CreatureCrush(k_Knock, living::CreatureMass(1.0f, 0.0f, 0.0f));
	ASSERT_TRUE(crush.has_value());

	// The crush is put down to the other player
	ASSERT_EQ(f.world->effects.size(), 1U);
	EXPECT_FLOAT_EQ(f.world->effects[0].values[magic::EffectKind::Crush], *crush);
	EXPECT_EQ(f.world->effects[0].source.player, PlayerNames::PLAYER_TWO);
	// No feedback for its own player, but the blow frightens and angers it
	EXPECT_TRUE(f.world->feedbacks.empty());
	const std::vector<std::pair<uint32_t, float>> sources {{creature_desires::sources::k_FearFromDamage, *crush},
	                                                       {creature_desires::sources::k_AngerFromDamage, *crush}};
	EXPECT_EQ(f.world->desireSources, sources);
}

TEST(PhysicsGameHooks, ABlowHurtsASleepingCreatureAsMuchAsAnAwakeOneAndDoesNotWakeIt)
{
	constexpr float k_Knock = 1.0e6f;
	const auto strike = [](CreatureNeeds::Rest rest) {
		Fixture f;
		const auto creature = f.world->registry.Create();
		auto& body = f.world->registry.Assign<Creature>(creature);
		body.owner = PlayerNames::PLAYER_TWO;
		body.size = 1.0f;
		f.world->registry.Assign<CreatureNeeds>(creature).rest = rest;
		f.StrikeWithRock(creature, 100.0f, PlayerNames::PLAYER_ONE, k_Knock);
		// The blow leaves the rest as it is: only the mind can make the creature get up
		EXPECT_EQ(f.world->registry.Get<const CreatureNeeds>(creature).rest, rest);
		return std::pair(f.world->effects, f.world->desireSources);
	};
	const auto [asleepEffects, asleepSources] = strike(CreatureNeeds::Rest::Asleep);
	const auto [awakeEffects, awakeSources] = strike(CreatureNeeds::Rest::Awake);
	ASSERT_EQ(asleepEffects.size(), 1U);
	ASSERT_EQ(awakeEffects.size(), 1U);
	EXPECT_FLOAT_EQ(asleepEffects[0].values[magic::EffectKind::Crush], awakeEffects[0].values[magic::EffectKind::Crush]);
	EXPECT_EQ(asleepEffects[0].source.player, awakeEffects[0].source.player);
	EXPECT_EQ(asleepSources, awakeSources);
}

TEST(PhysicsGameHooks, ABlowOfLessThanHalfTheWeightOfTheCreatureDoesNoHarm)
{
	// Below a crush of 0.005 the blow does nothing: half the creature's weight in force gives a crush of exactly 0.005
	const float mass = living::CreatureMass(1.0f, 0.0f, 0.0f);
	EXPECT_FALSE(living::CreatureCrush(0.4f * mass * 9.81f, mass).has_value());
	EXPECT_TRUE(living::CreatureCrush(0.6f * mass * 9.81f, mass).has_value());
}

TEST(CreatureSleepUnderBlows, ASleepGivesWayOnlyToAPlanMoreThanTwiceAsStrong)
{
	using creature_desires::Desire;
	creature_planner::PlannerState state;
	state.current = creature_planner::Plan {.desire = Desire::Tiredness, .action = 1, .object = 1, .priority = 2.0f};
	auto& anger = state.best.at(static_cast<size_t>(Desire::Anger));
	anger = creature_planner::Plan {.desire = Desire::Anger, .action = 2, .object = 2, .priority = 4.0f};
	EXPECT_FALSE(creature_planner::Choose(state).has_value());
	anger->priority = std::nextafter(4.0f, 5.0f);
	const auto chosen = creature_planner::Choose(state);
	ASSERT_TRUE(chosen.has_value());
	EXPECT_EQ(chosen->desire, Desire::Anger);
}

TEST(PhysicsGameHooks, AToyNeverHurtsACreatureNorDoesAnythingWhileAScriptControlsTheLocalOne)
{
	Fixture f;
	const auto creature = f.world->registry.Create();
	f.world->registry.Assign<Creature>(creature).owner = PlayerNames::PLAYER_ONE;
	const auto toy = f.world->registry.Create();
	f.world->toys.push_back(toy);
	f.struck.entity = creature;
	f.hooks->ReactToImpact(f.dynamics, f.struck, {.impact = 1.0e6f, .hitBy = toy});
	EXPECT_TRUE(f.world->effects.empty());
	EXPECT_TRUE(f.world->sways.empty());

	f.world->registry.Assign<ScriptControlled>(creature);
	f.StrikeWithRock(creature, 100.0f, PlayerNames::PLAYER_TWO, 1.0e6f);
	// Swayed, but not hurt
	EXPECT_EQ(f.world->sways.size(), 1U);
	EXPECT_TRUE(f.world->effects.empty());
	EXPECT_TRUE(f.world->desireSources.empty());
}

TEST(PhysicsGameHooks, InAGameAloneAScriptKeepsOnlyTheFirstPlayersCreatureFromHarm)
{
	Fixture f;
	// The computer plays the second player
	const auto creature = f.world->registry.Create();
	auto& body = f.world->registry.Assign<Creature>(creature);
	body.owner = PlayerNames::PLAYER_TWO;
	body.size = 1.0f;
	f.world->registry.Assign<ScriptControlled>(creature);
	f.StrikeWithRock(creature, 100.0f, PlayerNames::PLAYER_ONE, 1.0e6f);
	EXPECT_EQ(f.world->effects.size(), 1U);
	EXPECT_FALSE(f.world->desireSources.empty());
}

TEST(PhysicsGameHooks, InANetworkGameAScriptKeepsTheCreatureOfEachPersonFromHarmOnEveryComputer)
{
	// The two computers of a network game: a person plays the first and the second player, and a computer mind plays
	// the third
	for (const auto own : {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO})
	{
		Fixture f;
		f.world->persons = {PlayerNames::PLAYER_ONE, PlayerNames::PLAYER_TWO};
		f.world->ownPlayer = own;
		auto& registry = f.world->registry;
		const auto second = registry.Create();
		auto& secondBody = registry.Assign<Creature>(second);
		secondBody.owner = PlayerNames::PLAYER_TWO;
		secondBody.size = 1.0f;
		registry.Assign<ScriptControlled>(second);
		f.StrikeWithRock(second, 100.0f, PlayerNames::PLAYER_ONE, 1.0e6f);
		// The second player's creature is swayed, but not hurt, on both computers
		EXPECT_EQ(f.world->sways.size(), 1U);
		EXPECT_TRUE(f.world->effects.empty());
		EXPECT_TRUE(f.world->desireSources.empty());

		const auto third = registry.Create();
		auto& thirdBody = registry.Assign<Creature>(third);
		thirdBody.owner = PlayerNames::PLAYER_THREE;
		thirdBody.size = 1.0f;
		registry.Assign<ScriptControlled>(third);
		f.StrikeWithRock(third, 100.0f, PlayerNames::PLAYER_ONE, 1.0e6f);
		// The creature of the computer mind is hurt on both computers
		EXPECT_EQ(f.world->effects.size(), 1U);
	}
}

TEST(PhysicsGameHooks, ATemplesHeartPassesABlowOnToItsTownsBuildingAndBeamsAtItInTurn)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto heart = registry.Create();
	registry.Assign<Transform>(heart, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Temple>(heart, PlayerNames::PLAYER_TWO);
	const auto building = registry.Create();
	registry.Assign<Transform>(building, glm::vec3(50.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	const auto town = registry.Create();
	registry.Assign<Town>(town, 1U, PlayerNames::PLAYER_TWO).abodes.push_back(building);

	const auto interval = temple_heart::BeamInterval(100);
	f.world->turn = interval + 1;
	f.StrikeWithRock(heart, 2500.0f, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->passedOn, std::vector<entt::entity> {building});
	// The heart's beams come from a spot visual of its player's, ending over the building's top
	EXPECT_EQ(f.world->beamSourcePlayers, std::vector<PlayerNames> {PlayerNames::PLAYER_TWO});
	ASSERT_EQ(f.world->plasma.size(), 1U);
	EXPECT_EQ(f.world->plasma[0].first, 7U);
	EXPECT_EQ(f.world->plasma[0].second.start, glm::vec3(0.0f, 10.0f, 0.0f));
	EXPECT_EQ(f.world->plasma[0].second.end, glm::vec3(50.0f, 10.0f, 0.0f));

	// Not again until the interval has gone by; then with the next of its sounds
	f.world->turn += interval;
	f.StrikeWithRock(heart, 2500.0f, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->plasma.size(), 1U);
	f.world->turn += 1;
	f.StrikeWithRock(heart, 2500.0f, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->plasma.size(), 2U);
	const std::vector<entt::id_type> sounds {entt::hashed_string("InGame.sad/206").value(),
	                                         entt::hashed_string("InGame.sad/207").value()};
	EXPECT_EQ(f.world->sounds, sounds);
	// The heart itself took nothing
	EXPECT_TRUE(f.world->effects.empty());
	EXPECT_EQ(f.world->beamSourcePlayers.size(), 1U);
}

/// Whole-number draws give the next of a list, fractions the next of another
class ListedRandom final: public GameRandomInterface
{
public:
	ListedRandom(std::vector<uint32_t> wholes, std::vector<float> fractions)
	    : _wholes(std::move(wholes))
	    , _fractions(std::move(fractions))
	{
	}
	uint32_t SyncedRand(uint32_t /*n*/, DrawSite /*site*/) override { return 0; }
	float SyncedFloatRand(float /*x*/, DrawSite /*site*/) override { return 0.0f; }
	uint32_t LocalRand(int32_t /*n*/) override { return _wholes.at(_whole++); }
	float LocalFloatRand(float /*x*/) override { return _fractions.at(_fraction++); }
	int32_t CrtRand() override { return 0; }
	void CrtSrand(uint32_t /*seed*/) override {}
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return {}; }
	void SetSeeds(GameRandomSeeds /*seeds*/) override {}
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return ParticleRandomStream::None; }
	void SetParticleStream(ParticleRandomStream /*stream*/) override {}

private:
	std::vector<uint32_t> _wholes;
	std::vector<float> _fractions;
	size_t _whole {0};
	size_t _fraction {0};
};

TEST(PhysicsGameHooks, ATemplesHeartWithNothingToPassABlowToBeamsAtAPointOnItselfFacingUp)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto heart = registry.Create();
	registry.Assign<Transform>(heart, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Temple>(heart, PlayerNames::PLAYER_TWO);
	// A floor facing down, then a roof facing up; the first point drawn is under the floor, the second on the roof
	const glm::vec3 down {0.0f, -1.0f, 0.0f};
	const glm::vec3 up {0.0f, 1.0f, 0.0f};
	f.world->triangles = {
	    {{{{0.0f, 0.0f, 0.0f}, down}, {{1.0f, 0.0f, 0.0f}, down}, {{0.0f, 0.0f, 1.0f}, down}}},
	    {{{{0.0f, 4.0f, 0.0f}, up}, {{4.0f, 4.0f, 0.0f}, up}, {{0.0f, 4.0f, 4.0f}, up}}},
	};
	f.world->placement = glm::translate(glm::mat4(1.0f), glm::vec3(100.0f, 0.0f, 0.0f));
	ListedRandom random({0, 1}, {0.25f, 0.5f, 0.75f, 0.5f});
	f.world->random = &random;

	const auto interval = temple_heart::BeamInterval(100);
	f.world->turn = interval + 1;
	f.StrikeWithRock(heart, 2500.0f, PlayerNames::PLAYER_ONE);
	// The second point's fractions add up past one and are folded back to a quarter and a half
	ASSERT_EQ(f.world->plasma.size(), 1U);
	const auto& beam = f.world->plasma[0].second;
	EXPECT_EQ(f.world->plasma[0].first, 7U);
	EXPECT_EQ(beam.start, glm::vec3(0.0f, 10.0f, 0.0f));
	EXPECT_EQ(beam.end, glm::vec3(101.0f, 4.0f, 2.0f));
	EXPECT_EQ(beam.startTangent, up);
	// The 3D engine's inverse square root makes the unit normal a little shorter than one
	EXPECT_EQ(beam.endTangent, down * gutils::ModelInverseSquareRoot(1.0f));
	EXPECT_EQ(beam.life, particles::k_HeartPlasmaLife);
	EXPECT_EQ(beam.speed, particles::k_HeartPlasmaSpeed);
	EXPECT_EQ(beam.alpha, particles::k_HeartPlasmaAlpha);
	// No sound with a beam at itself, and it still takes the blow
	EXPECT_TRUE(f.world->sounds.empty());
	EXPECT_EQ(f.world->effects.size(), 1U);

	// Not again until the interval has gone by
	f.world->turn += interval;
	f.StrikeWithRock(heart, 2500.0f, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->plasma.size(), 1U);
}

TEST(PhysicsGameHooks, ATemplesHeartWithNothingToPassABlowToTakesItsHarm)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto heart = registry.Create();
	registry.Assign<Transform>(heart, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Temple>(heart, PlayerNames::PLAYER_TWO);
	f.world->turn = 5;
	const auto impact = f.StrikeWithRock(heart, 2500.0f, PlayerNames::PLAYER_ONE);
	EXPECT_TRUE(f.world->passedOn.empty());
	ASSERT_EQ(f.world->effects.size(), 1U);
	const auto& body = *f.dynamics.Find(impact.hitBy)->body;
	EXPECT_FLOAT_EQ(f.world->effects[0].values[magic::EffectKind::Hit], temple_heart::Harm(body.velocity, body.Mass()));
	EXPECT_EQ(f.world->effects[0].source.player, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->effects[0].source.appliedBy, std::optional(impact.hitBy));
	EXPECT_EQ(registry.Get<const Temple>(heart).lastHitTurn, 5U);
}

TEST(PhysicsGameHooks, AThingThatIsAResourceGoesIntoTheStoreItMeets)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto store = registry.Create();
	f.world->stores.push_back(store);
	const auto tree = registry.Create();
	f.world->resources[tree] = {.type = ResourceType::Wood, .amount = 100};
	f.struck.entity = tree;
	f.hooks->ReactToImpact(f.dynamics, f.struck, {.hitBy = store, .player = PlayerNames::PLAYER_ONE});
	const std::vector<std::pair<entt::entity, entt::entity>> taken {{store, tree}};
	EXPECT_EQ(f.world->taken, taken);
}

TEST(PhysicsGameHooks, AStoragePitOrAWorshipSiteThatTakesAThrowOfTheLocalPlayerCountsForTheHelp)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto pit = registry.Create();
	registry.Assign<StoragePit>(pit);
	const auto site = registry.Create();
	registry.Assign<WorshipSite>(site);
	const auto other = registry.Create();
	f.world->stores = {pit, site, other};
	const auto strike = [&f, &registry](entt::entity store, PlayerNames player) {
		const auto tree = registry.Create();
		f.world->resources[tree] = {.type = ResourceType::Wood, .amount = 100};
		f.struck.entity = tree;
		f.hooks->ReactToImpact(f.dynamics, f.struck, {.hitBy = store, .player = player});
	};
	strike(pit, PlayerNames::PLAYER_ONE);
	strike(site, PlayerNames::PLAYER_ONE);
	const std::vector<uint32_t> counted {help::profile::k_ThrownIntoStore, help::profile::k_ThrownIntoStore};
	EXPECT_EQ(f.world->helpEvents, counted);
	// Another player's throw, or a store that is not a storage pit or a worship site, counts nothing
	strike(pit, PlayerNames::PLAYER_TWO);
	strike(site, PlayerNames::PLAYER_TWO);
	strike(other, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->helpEvents.size(), 2u);
	EXPECT_EQ(f.world->taken.size(), 5u);
}

TEST(PhysicsGameHooks, AMushroomGivesTheStoreThePlayerOfTheStoresOwnBody)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto pit = registry.Create();
	registry.Assign<StoragePit>(pit);
	f.world->stores = {pit};
	const auto strike = [&f, &registry, pit](MobileObjectInfo type) {
		const auto thing = registry.Create();
		registry.Assign<MobileObject>(thing, type);
		f.world->resources[thing] = {.type = ResourceType::Food, .amount = 10};
		f.struck.entity = thing;
		f.hooks->ReactToImpact(f.dynamics, f.struck, {.hitBy = pit, .player = PlayerNames::PLAYER_ONE});
	};
	// The storage pit has no body in the physics: the mushroom gives the food to no player
	strike(MobileObjectInfo::Champi);
	// The body of the storage pit has a player: the mushrooms give the food to that player
	auto& pitEntry = f.dynamics.AddRock(pit, glm::vec3(0.0f), PlayerNames::PLAYER_TWO);
	strike(MobileObjectInfo::MagicMushroom);
	strike(MobileObjectInfo::Toadstool);
	pitEntry.player = std::nullopt;
	strike(MobileObjectInfo::Toadstool);
	const std::vector<std::optional<PlayerNames>> givers {std::nullopt, PlayerNames::PLAYER_TWO, PlayerNames::PLAYER_TWO,
	                                                      std::nullopt};
	EXPECT_EQ(f.world->givers, givers);
	// The help counts the player that threw the mushroom
	EXPECT_EQ(f.world->helpEvents.size(), 4u);
	// Other things give their own player
	strike(MobileObjectInfo::Ball);
	EXPECT_EQ(f.world->givers.back(), std::optional(PlayerNames::PLAYER_ONE));
}

TEST(PhysicsGameHooks, APileThatTakesAPartOfAPotLetsTheTownNearItAnswerTheThrower)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto pile = registry.Create();
	registry.Assign<Pot>(pile, Pot {.amount = 50, .maxAmount = 100, .type = PotInfo::FoodPile});
	f.world->resources[pile] = {.type = ResourceType::Food, .amount = 50};
	const auto strike = [&f, &registry, pile](std::optional<PlayerNames> player) {
		const auto pot = registry.Create();
		registry.Assign<Pot>(pot, Pot {.amount = 20, .maxAmount = 100, .type = PotInfo::FoodPot});
		f.world->resources[pot] = {.type = ResourceType::Food, .amount = 20};
		f.struck.entity = pot;
		f.hooks->ReactToImpact(f.dynamics, f.struck, {.hitBy = pile, .player = player});
	};
	strike(PlayerNames::PLAYER_ONE);
	// A pot of no player, or a pile with no room, gets no answer
	strike(std::nullopt);
	f.world->pileRoom = 0;
	strike(PlayerNames::PLAYER_ONE);
	const std::vector<std::pair<entt::entity, PlayerNames>> answered {{pile, PlayerNames::PLAYER_ONE}};
	EXPECT_EQ(f.world->answeredDrops, answered);
}

TEST(PhysicsGameHooks, AShieldTakesTheSpeedOfWhatStruckItWithTheSquaresAddedFromZToX)
{
	Fixture f;
	const auto shield = f.world->registry.Create();
	f.world->registry.Assign<MagicShield>(shield, MagicShield {.kind = MagicShield::Kind::Physical});
	// From z to x the squares of this speed give a length one step less than from x to z
	const glm::vec3 velocity(3.115586280822754f, 19.790283203125f, 13.4055757522583f);
	const auto rock = f.world->registry.Create();
	f.dynamics.AddRock(rock, velocity, PlayerNames::PLAYER_ONE);
	f.struck.entity = shield;
	f.hooks->ReactToImpact(f.dynamics, f.struck, {.hitBy = rock, .player = PlayerNames::PLAYER_ONE});
	ASSERT_EQ(f.world->shields.size(), 1U);
	EXPECT_EQ(f.world->shields[0].momentum, openblack::x87::LengthZyx(velocity) * 10.0f);
	EXPECT_NE(f.world->shields[0].momentum, glm::length(velocity) * 10.0f);
}

TEST(PhysicsGameHooks, RocksBreakBuildings)
{
	Fixture f;
	const auto building = f.world->registry.Create();
	f.world->registry.Assign<Abode>(building);
	f.StrikeWithRock(building, 2500.0f, std::nullopt);
	EXPECT_EQ(f.world->struckBuildings, std::vector<entt::entity> {building});
}

TEST(PhysicsGameHooks, AVortexIsHandedWhatStruckItAsItFlew)
{
	Fixture f;
	const auto vortex = f.world->registry.Create();
	f.world->registry.Assign<components::Vortex>(vortex);
	const auto impact = f.StrikeWithRock(vortex, 2500.0f, std::nullopt);
	ASSERT_EQ(f.world->struckVortices.size(), 1U);
	const auto& struck = f.world->struckVortices[0];
	const auto& body = *f.dynamics.Find(impact.hitBy)->body;
	EXPECT_EQ(struck.vortex, vortex);
	EXPECT_EQ(struck.hitter, impact.hitBy);
	EXPECT_EQ(struck.flight.velocity, body.velocity);
	EXPECT_EQ(struck.flight.position, body.ObjectPose().origin);
	EXPECT_EQ(struck.flight.rotation, body.Axes());
	// Nothing else reacts to the blow
	EXPECT_TRUE(f.world->effects.empty());
	EXPECT_TRUE(f.world->struckBuildings.empty());
}

TEST(PhysicsGameHooks, AVortexStruckByNothingIsHandedNothing)
{
	Fixture f;
	const auto vortex = f.world->registry.Create();
	f.world->registry.Assign<components::Vortex>(vortex);
	f.struck.entity = vortex;
	f.hooks->ReactToImpact(f.dynamics, f.struck, {});
	EXPECT_TRUE(f.world->struckVortices.empty());
}

TEST(PhysicsGameHooks, AnAnimalTheHandDroppedInTheSeaTeachesTheLocalPlayersCreature)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto animal = registry.Create();
	registry.Assign<Animal>(animal);
	registry.Assign<Transform>(animal, glm::vec3(1.0f, -2.0f, 3.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	const auto hand = registry.Create();
	registry.Assign<HandGrab>(hand).lastDropped = animal;
	PhysicsEntry entry {.entity = animal};
	EXPECT_TRUE(f.hooks->HasSunk(f.dynamics, entry));
	ASSERT_EQ(f.world->deeds.size(), 1U);
	EXPECT_EQ(f.world->deeds[0].deed, living::k_DeedThrowInTheSea);
	EXPECT_EQ(f.world->deeds[0].player, PlayerNames::PLAYER_ONE);
	EXPECT_EQ(f.world->removed, std::vector<entt::entity> {animal});
}

TEST(PhysicsGameHooks, ALandedAnimalKeepsTheLandingHeadingAsItIsAndItsWalkFacesTheSameWay)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto animal = registry.Create();
	registry.Assign<Animal>(animal).move.angle = 100;
	registry.Assign<Transform>(animal, glm::vec3(1.0f, 2.0f, 3.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	auto& walk = registry.Assign<WallHug>(animal);
	walk.yAngle = 0.0f;
	walk.gameAngle = 100;
	auto& entry = f.dynamics.AddRock(animal, glm::vec3(0.0f), std::nullopt);
	// The body comes down on its feet, turned by an angle that the way back from its matrix does not give exactly
	const auto axes = living::HeadingAxes(2.3f);
	entry.body->SetUpPose({.axes = axes, .origin = glm::vec3(1.0f, 2.0f, 3.0f)});
	const float heading = living::AnimalLandingHeading(entry.body->Axes());
	const auto steps = static_cast<uint16_t>(gutils::ConvertAngle3DToGame(heading));
	EXPECT_EQ(f.hooks->EndPhysics(f.dynamics, &entry, animal, false), animal);
	const auto& landed = registry.Get<const Animal>(animal);
	EXPECT_EQ(std::bit_cast<uint32_t>(landed.heading), std::bit_cast<uint32_t>(heading));
	EXPECT_EQ(std::bit_cast<uint32_t>(landed.previousHeading), std::bit_cast<uint32_t>(heading));
	EXPECT_EQ(landed.move.angle, steps);
	EXPECT_EQ(std::bit_cast<uint32_t>(walk.yAngle), std::bit_cast<uint32_t>(heading));
	EXPECT_EQ(walk.gameAngle, steps);
}

TEST(PhysicsGameHooks, AnAnimalThatTheHandOfAComputerGodDroppedInTheSeaIsTheDeedOfThatGod)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto animal = registry.Create();
	registry.Assign<Animal>(animal);
	registry.Assign<Transform>(animal, glm::vec3(1.0f, -2.0f, 3.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	const auto hand = registry.Create();
	registry.Assign<HandGrab>(hand).lastDropped = animal;
	registry.Assign<GodHand>(hand, PlayerNames::PLAYER_TWO);
	PhysicsEntry entry {.entity = animal};
	EXPECT_TRUE(f.hooks->HasSunk(f.dynamics, entry));
	ASSERT_EQ(f.world->deeds.size(), 1U);
	EXPECT_EQ(f.world->deeds[0].player, PlayerNames::PLAYER_TWO);
}

TEST(PhysicsGameHooks, AScaffoldThatStopsTellsTheScaffoldDropToTheNeutralPlayer)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto scaffold = registry.Create();
	registry.Assign<Scaffold>(scaffold);
	registry.Assign<Transform>(scaffold, glm::vec3(1.0f, 0.0f, 3.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	// With no physics record, nothing tells of the deed
	static_cast<void>(f.hooks->EndPhysics(f.dynamics, nullptr, scaffold, false));
	EXPECT_TRUE(f.world->deeds.empty());
	PhysicsEntry entry {.entity = scaffold, .player = PlayerNames::PLAYER_ONE};
	static_cast<void>(f.hooks->EndPhysics(f.dynamics, &entry, scaffold, false));
	ASSERT_EQ(f.world->deeds.size(), 1U);
	EXPECT_EQ(f.world->deeds[0].deed, creature_deeds::k_DropScaffold);
	EXPECT_EQ(f.world->deeds[0].object, scaffold);
	// The deed goes to the player of the scaffold, which is always the neutral player
	EXPECT_EQ(f.world->deeds[0].player, PlayerNames::NEUTRAL);
}

TEST(PhysicsGameHooks, TheDropperIsTheFirstPlayerOfTheHandsThatLetTheThingGoLast)
{
	Registry registry;
	const auto thing = registry.Create();
	EXPECT_FALSE(villager_physics::DropperOf(registry, thing).has_value());
	const auto third = registry.Create();
	registry.Assign<HandGrab>(third).lastDropped = thing;
	registry.Assign<GodHand>(third, PlayerNames::PLAYER_THREE);
	EXPECT_EQ(villager_physics::DropperOf(registry, thing), PlayerNames::PLAYER_THREE);
	const auto second = registry.Create();
	registry.Assign<HandGrab>(second).lastDropped = thing;
	registry.Assign<GodHand>(second, PlayerNames::PLAYER_TWO);
	EXPECT_EQ(villager_physics::DropperOf(registry, thing), PlayerNames::PLAYER_TWO);
	// A hand with no mark of a god is a hand of the first player
	const auto first = registry.Create();
	registry.Assign<HandGrab>(first).lastDropped = thing;
	EXPECT_EQ(villager_physics::DropperOf(registry, thing), PlayerNames::PLAYER_ONE);
}

TEST(PhysicsGameHooks, AVillagerThatGoesToDyingOrHidesOrIsHeldTakesNoBlow)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto villager = registry.Create();
	registry.Assign<Villager>(villager);
	f.struck.entity = villager;
	const ImpactInfo impact {.g = 50.0f, .player = PlayerNames::PLAYER_ONE};
	// A villager that stands takes the blow
	f.hooks->ReactToImpact(f.dynamics, f.struck, impact);
	EXPECT_EQ(f.world->effects.size(), 1U);
	// One that goes to the dying state takes none, also while it plays its dying clip
	f.world->finalStates[villager] = VillagerStates::Dying;
	f.hooks->ReactToImpact(f.dynamics, f.struck, impact);
	EXPECT_EQ(f.world->effects.size(), 1U);
	// Nor does one on its way to hide in a building, nor one in a hand
	f.world->finalStates.clear();
	f.world->topStates[villager] = VillagerStates::GoAndHideInNearbyBuilding;
	f.hooks->ReactToImpact(f.dynamics, f.struck, impact);
	EXPECT_EQ(f.world->effects.size(), 1U);
	f.world->topStates.clear();
	registry.Assign<InHand>(villager);
	f.hooks->ReactToImpact(f.dynamics, f.struck, impact);
	EXPECT_EQ(f.world->effects.size(), 1U);
}

TEST(PhysicsGameHooks, ADrowningGoesOnlyToThePlayerWhoseThrowPutTheVillagerOnAWaterCell)
{
	Registry registry;
	const auto villager = registry.Create();
	// A hand dropped it, but it floated and sank: its drowning goes to no player
	const auto hand = registry.Create();
	registry.Assign<HandGrab>(hand).lastDropped = villager;
	registry.Assign<GodHand>(hand, PlayerNames::PLAYER_TWO);
	EXPECT_FALSE(villager_physics::DrowningKillerOf(registry, villager).has_value());
	// It landed on a water cell from a throw: its drowning goes to the thrower, not to the hand that dropped it last
	registry.Assign<LastInteractingPlayer>(villager, LastInteractingPlayer {.player = PlayerNames::PLAYER_THREE});
	EXPECT_EQ(villager_physics::DrowningKillerOf(registry, villager), PlayerNames::PLAYER_THREE);
}

TEST(PhysicsGameHooks, AThrowsCreditPassesOnOnlyFromABodyThatIsInThePhysicsNow)
{
	FakeDynamics dynamics;
	auto& stone = dynamics.AddRock(static_cast<entt::entity>(1), glm::vec3(0.0f), PlayerNames::PLAYER_TWO);
	auto& pot = dynamics.AddRock(static_cast<entt::entity>(2), glm::vec3(0.0f), std::nullopt);
	auto& tree = dynamics.AddRock(static_cast<entt::entity>(3), glm::vec3(0.0f), std::nullopt);
	// The pot was hit by the stone: the stone hit it and its credit passes on
	TakeHitter(pot, stone.body.get(), dynamics.entries);
	EXPECT_EQ(pot.hitBy, &stone);
	EXPECT_EQ(pot.player, PlayerNames::PLAYER_TWO);
	// A body that has its own player keeps it
	TakeHitter(stone, pot.body.get(), dynamics.entries);
	EXPECT_EQ(stone.player, PlayerNames::PLAYER_TWO);
	// The tree was hit by the stone before. The body it hit last is gone: the stone stays as the hitter, with no credit
	tree.hitBy = &stone;
	FakeDynamics elsewhere;
	const auto& gone = elsewhere.AddRock(static_cast<entt::entity>(4), glm::vec3(0.0f), PlayerNames::PLAYER_THREE);
	TakeHitter(tree, gone.body.get(), dynamics.entries);
	EXPECT_EQ(tree.hitBy, &stone);
	EXPECT_FALSE(tree.player.has_value());
	// Hit by nothing, it was hit by nobody
	TakeHitter(tree, nullptr, dynamics.entries);
	EXPECT_EQ(tree.hitBy, nullptr);
}

TEST(PhysicsGameHooks, AVillagerKilledInTheAirThatComesDownInWaterWithNoBodyDiesForTheNeutralPlayer)
{
	// With a body, the death goes to the player of the throw, or to no player
	EXPECT_EQ(villager_physics::WaterDeathKillerOf(true, PlayerNames::PLAYER_TWO), PlayerNames::PLAYER_TWO);
	EXPECT_FALSE(villager_physics::WaterDeathKillerOf(true, std::nullopt).has_value());
	// With no body, it goes to the neutral player
	EXPECT_EQ(villager_physics::WaterDeathKillerOf(false, std::nullopt), PlayerNames::NEUTRAL);
}

TEST(PhysicsGameHooks, ThePlayersCreatureLearnsFromWhatTheHandThrewOnlyWhenItIsAliveOrARock)
{
	Fixture f;
	auto& registry = f.world->registry;
	const auto villager = registry.Create();
	registry.Assign<Villager>(villager);
	registry.Assign<Transform>(villager, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	PhysicsEntry entry {.entity = villager, .player = PlayerNames::PLAYER_ONE};
	f.hooks->ImpactFeedback(f.dynamics, entry, true);
	EXPECT_TRUE(f.world->deeds.empty());
	entry.flags = PhysicsEntry::k_FromHand;
	f.hooks->ImpactFeedback(f.dynamics, entry, true);
	f.hooks->ImpactFeedback(f.dynamics, entry, false);
	ASSERT_EQ(f.world->deeds.size(), 2U);
	EXPECT_EQ(f.world->deeds[0].deed, living::k_DeedDamageByThrowingAt);
	EXPECT_EQ(f.world->deeds[1].deed, living::k_DeedDamageByThrowing);

	// A thing neither alive nor a rock teaches nothing
	const auto pot = registry.Create();
	registry.Assign<Transform>(pot, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	PhysicsEntry potEntry {.entity = pot, .player = PlayerNames::PLAYER_ONE, .flags = PhysicsEntry::k_FromHand};
	f.hooks->ImpactFeedback(f.dynamics, potEntry, true);
	EXPECT_EQ(f.world->deeds.size(), 2U);
}

// A creature catches a rock that flies to it only when it may take up a reaction now. A creature that takes no notice of
// reactions, as one a script made does, lets the rock fly past.
TEST(PhysicsGameHooks, ACreatureThatTakesNoNoticeOfReactionsCatchesNothing)
{
	Fixture fixture;
	auto& world = *fixture.world;
	ListedRandom random({}, {});
	world.random = &random;
	world.catchMs = 0.0f;
	world.stepMs = 1000.0f;
	world.stepTravel = glm::vec3(-100.0f, 0.0f, 0.0f);
	const auto creature = world.registry.Create();
	world.registry.Assign<Creature>(creature);
	world.registry.Assign<Transform>(creature, glm::vec3(5.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	// The rock flies straight at the creature and passes it in half a second
	const auto rock = world.registry.Create();
	auto& entry = fixture.dynamics.AddRock(rock, glm::vec3(0.0f, 0.0f, -10.0f), std::nullopt);

	world.freeToCatch = false;
	fixture.hooks->OfferToCatchingCreatures(rock, entry);
	EXPECT_TRUE(world.catches.empty());

	world.freeToCatch = true;
	fixture.hooks->OfferToCatchingCreatures(rock, entry);
	ASSERT_EQ(world.catches.size(), 1U);
	EXPECT_EQ(world.catches.front(), std::make_pair(creature, rock));
}

/// Each synchronised draw gives the same number and is counted
class CountedRandom final: public GameRandomInterface
{
public:
	explicit CountedRandom(uint32_t draw)
	    : _draw(draw)
	{
	}
	uint32_t SyncedRand(uint32_t /*n*/, DrawSite /*site*/) override
	{
		++draws;
		return _draw;
	}
	float SyncedFloatRand(float /*x*/, DrawSite /*site*/) override { return 0.0f; }
	uint32_t LocalRand(int32_t /*n*/) override { return 0; }
	float LocalFloatRand(float /*x*/) override { return 0.0f; }
	int32_t CrtRand() override { return 0; }
	void CrtSrand(uint32_t /*seed*/) override {}
	[[nodiscard]] GameRandomSeeds GetSeeds() const override { return {}; }
	void SetSeeds(GameRandomSeeds /*seeds*/) override {}
	[[nodiscard]] ParticleRandomStream GetParticleStream() const override { return ParticleRandomStream::None; }
	void SetParticleStream(ParticleRandomStream /*stream*/) override {}

	uint32_t draws {0};

private:
	uint32_t _draw;
};

// The creature always tries to catch a throw of its own player, or of a player that is the ally of its player, with no
// draw. It tries to catch the throw of any other player only when a draw of a hundred is at most 2.
TEST(PhysicsGameHooks, ACreatureCatchesTheThrowOfAnAllyAsItsOwnPlayersThrow)
{
	const auto offer = [](std::optional<PlayerNames> thrower, bool allied, uint32_t draw) {
		Fixture fixture;
		auto& world = *fixture.world;
		CountedRandom random(draw);
		world.random = &random;
		world.catchMs = 0.0f;
		world.stepMs = 1000.0f;
		world.stepTravel = glm::vec3(-100.0f, 0.0f, 0.0f);
		if (allied && thrower.has_value())
		{
			world.alliances.insert({*thrower, PlayerNames::PLAYER_ONE});
		}
		const auto creature = world.registry.Create();
		world.registry.Assign<Creature>(creature).owner = PlayerNames::PLAYER_ONE;
		world.registry.Assign<Transform>(creature, glm::vec3(5.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		const auto rock = world.registry.Create();
		auto& entry = fixture.dynamics.AddRock(rock, glm::vec3(0.0f, 0.0f, -10.0f), thrower);
		fixture.hooks->OfferToCatchingCreatures(rock, entry);
		return std::make_pair(world.catches.size(), random.draws);
	};
	// The own player's throw and a throw of no player: always tried, no draw
	EXPECT_EQ(offer(PlayerNames::PLAYER_ONE, false, 99), std::make_pair(size_t {1}, 0U));
	EXPECT_EQ(offer(std::nullopt, false, 99), std::make_pair(size_t {1}, 0U));
	// An ally's throw: always tried, no draw
	EXPECT_EQ(offer(PlayerNames::PLAYER_TWO, true, 99), std::make_pair(size_t {1}, 0U));
	// Another player's throw: one draw, tried only at 2 or less
	EXPECT_EQ(offer(PlayerNames::PLAYER_TWO, false, 3), std::make_pair(size_t {0}, 1U));
	EXPECT_EQ(offer(PlayerNames::PLAYER_TWO, false, 2), std::make_pair(size_t {1}, 1U));
}

TEST(TempleHeartPassOn, AWorshipSiteTakesWhatItsHeartChoseOrItselfWhenTheHeartChoseItself)
{
	const auto heart = static_cast<entt::entity>(1);
	const auto site = static_cast<entt::entity>(2);
	const auto building = static_cast<entt::entity>(3);
	EXPECT_EQ(temple_heart_pass_on::SiteTaker(building, heart, site, 1.0f), building);
	EXPECT_EQ(temple_heart_pass_on::SiteTaker(heart, heart, site, 0.5f), site);
	// A site with no life left gives it to the heart
	EXPECT_EQ(temple_heart_pass_on::SiteTaker(heart, heart, site, 0.0f), heart);
}

TEST(TempleHeartPassOn, AnEffectOnAWorshipSiteGoesToItsHeartsBuildingWithABeamWhenItBreaksBuildings)
{
	FakeWorld world;
	auto& registry = world.registry;
	const auto heart = registry.Create();
	registry.Assign<Transform>(heart, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Temple>(heart, PlayerNames::PLAYER_TWO);
	const auto site = registry.Create();
	registry.Assign<WorshipSite>(site).temple = heart;
	const auto building = registry.Create();
	registry.Assign<Transform>(building, glm::vec3(50.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	const auto town = registry.Create();
	registry.Assign<Town>(town, 1U, PlayerNames::PLAYER_TWO).abodes.push_back(building);
	world.turn = temple_heart::BeamInterval(100) + 1;

	// An effect that does not break buildings goes on with no beam
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, site, false), building);
	EXPECT_TRUE(world.plasma.empty());
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, site, true), building);
	ASSERT_EQ(world.plasma.size(), 1U);
	EXPECT_EQ(world.plasma[0].second.end, glm::vec3(50.0f, 10.0f, 0.0f));
	// The heart gives what comes to it the same way, and anything else takes it itself
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, heart, true), building);
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, building, true), building);
}

TEST(TempleHeartPassOn, AVillagersBeatOfABurningWorshipSiteGoesToItsHeartsBuildingWithABeam)
{
	FakeWorld world;
	auto& registry = world.registry;
	const auto heart = registry.Create();
	registry.Assign<Transform>(heart, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Temple>(heart, PlayerNames::PLAYER_TWO);
	const auto site = registry.Create();
	registry.Assign<WorshipSite>(site).temple = heart;
	const auto building = registry.Create();
	registry.Assign<Transform>(building, glm::vec3(50.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	const auto town = registry.Create();
	registry.Assign<Town>(town, 1U, PlayerNames::PLAYER_TWO).abodes.push_back(building);
	world.turn = temple_heart::BeamInterval(100) + 1;

	// The beat goes as an effect that destroys: the heart chooses its building and fires a beam at it
	EXPECT_EQ(villager_fire::BeatTaker(world, site), building);
	ASSERT_EQ(world.plasma.size(), 1U);
	EXPECT_EQ(world.plasma[0].second.end, glm::vec3(50.0f, 10.0f, 0.0f));
	EXPECT_EQ(villager_fire::BeatTaker(world, heart), building);
	// Every other burning thing takes the beat itself
	EXPECT_EQ(villager_fire::BeatTaker(world, building), building);
}

TEST(TempleHeartPassOn, AWorshipSiteTakesAnEffectItselfWhileItHasLifeAndItsHeartHasNothingToGiveItTo)
{
	FakeWorld world;
	auto& registry = world.registry;
	const auto heart = registry.Create();
	registry.Assign<Transform>(heart, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Temple>(heart, PlayerNames::PLAYER_TWO);
	const auto site = registry.Create();
	registry.Assign<WorshipSite>(site).temple = heart;
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, site, false), site);
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, heart, false), heart);
	world.lives[site] = 0.0f;
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, site, false), heart);
	// A site with no temple takes it itself
	registry.Get<WorshipSite>(site).temple = entt::null;
	EXPECT_EQ(temple_heart_pass_on::TakerOf(world, site, false), site);
}
