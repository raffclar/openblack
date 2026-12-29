/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <vector>

#include <LNDFile.h>
#include <glm/gtx/vec_swizzle.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/MapCoords.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/Breeding.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureDance.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Football.h"
#include "ECS/Components/Footpath.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/LivingReaction.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptRemind.h"
#include "ECS/Components/TeleportStone.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Components/VillagerWork.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/DanceRules.h"
#include "ECS/Dances.h"
#include "ECS/Registry.h"
#include "ECS/Systems/PathfindingSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "ECS/WallHugRules.h"
#include "ECS/WorshipSites.h"
#include "InfoConstants.h"
#include "Locator.h"

#define LOCATOR_IMPLEMENTATIONS 1

#include "ECS/HelpQueryFacts.h"
#include "ECS/MapProduction.h"
#include "ECS/Systems/Implementations/FootballSystem.h"
#include "ECS/Systems/Implementations/LivingActionSystem.h"
#include "ECS/Systems/Implementations/TeleportSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"
#include "ECS/Systems/Implementations/VillagerArtefactDance.h"
#include "ECS/Systems/Implementations/VillagerCreatureDance.h"
#include "ECS/Systems/Implementations/VillagerCreatureReactions.h"
#include "ECS/Systems/Implementations/VillagerDance.h"
#include "ECS/Systems/Implementations/VillagerFire.h"
#include "ECS/Systems/Implementations/VillagerFootpath.h"
#include "ECS/Systems/Implementations/VillagerForester.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/Systems/Implementations/VillagerMoveToObject.h"
#include "ECS/Systems/Implementations/VillagerPhysics.h"
#include "ECS/Systems/Implementations/VillagerReactions.h"
#include "ECS/Systems/Implementations/VillagerScript.h"
#include "ECS/Systems/Implementations/VillagerTeleport.h"
#include "ECS/Systems/Implementations/VillagerWorship.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;

namespace
{
constexpr glm::vec3 k_Here {1000.0f, 0.0f, 1000.0f};
/// The state that the walks of the tests go into when they end
constexpr auto k_Next = VillagerStates::WaitForAnimation;

/// Land of one cell kept everywhere
class FlatIsland final: public LandIslandInterface
{
public:
	[[nodiscard]] float GetHeightAt(glm::vec2) const override { return 0.0f; }
	[[nodiscard]] glm::vec3 GetNormalAt(glm::vec2) const override { return {0.0f, 1.0f, 0.0f}; }
	[[nodiscard]] const lnd::LNDCell& GetCell(const glm::u16vec2&) const override { return _cells[0]; }
	[[nodiscard]] const lnd::LNDCell* FindCell(const glm::u16vec2&) const override { return _cells.data(); }
	void DumpTextures() const override {}
	void DumpMaps() const override {}
	[[nodiscard]] std::vector<LandBlock>& GetBlocks() override { throw std::logic_error("no blocks"); }
	[[nodiscard]] const std::vector<LandBlock>& GetBlocks() const override { throw std::logic_error("no blocks"); }
	[[nodiscard]] const std::vector<lnd::LNDCountry>& GetCountries() const override { throw std::logic_error("no countries"); }
	[[nodiscard]] const graphics::Texture2D& GetHeightMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetLuminosityMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetCellColourMap() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] const graphics::Texture2D& GetBlockTextures() const override { throw std::logic_error("no maps"); }
	[[nodiscard]] U16Extent2 GetIndexExtent() const override { return {}; }
	[[nodiscard]] glm::mat4 GetOrthoView() const override { return {1.0f}; }
	[[nodiscard]] glm::mat4 GetOrthoProj() const override { return {1.0f}; }
	[[nodiscard]] Extent2 GetExtent() const override { return {}; }
	uint8_t GetNoise(glm::u8vec2) override { return 0; }

private:
	// The height of a point reads the cell and its three neighbours in the block's 17 by 17 array, so keep that many
	std::array<lnd::LNDCell, 19> _cells {};
};

/// One step of a walk: the villager, its top state at the step, and the goal of the walk at the step, in metres and in
/// whole map units
struct Step
{
	entt::entity villager;
	VillagerStates top;
	glm::vec2 goal;
	glm::ivec2 goalPlace;
};

/// Records each step of a walk and does no other work. When `arrives` is true, a step puts the walker on its goal.
class StepRecorder final: public systems::PathfindingSystemInterface
{
public:
	void Update() override {}
	void FaceWalkGoal(entt::entity walker) override
	{
		faced.push_back(Locator::entitiesRegistry::value().Get<const WallHug>(walker).goalPlace);
	}
	void WalkInOwnTurn(entt::entity walker) override
	{
		auto& registry = Locator::entitiesRegistry::value();
		auto& wallHug = registry.Get<WallHug>(walker);
		const auto& action = registry.Get<const LivingAction>(walker);
		steps.push_back({
		    .villager = walker,
		    .top = static_cast<VillagerStates>(action.states.at(static_cast<size_t>(LivingAction::Index::Top))),
		    .goal = wall_hug::ToPoint(wallHug.goalPlace),
		    .goalPlace = wallHug.goalPlace,
		});
		if (!arrives)
		{
			return;
		}
		const auto goal = wall_hug::ToPoint(wallHug.goalPlace);
		registry.Get<Transform>(walker).position = glm::vec3(goal.x, 0.0f, goal.y);
		wallHug.position = wallHug.goalPlace;
		wallHug.placedAt = goal;
		registry.Remove<MoveStateLinearTag, MoveStateOrbitTag, MoveStateExitCircleTag, MoveStateStepThroughTag,
		                MoveStateFinalStepTag>(walker);
		registry.AssignOrReplace<MoveStateArrivedTag>(walker, MoveStateClockwise::Undefined,
		                                              wall_hug::ToPoint(wallHug.position));
	}
	void ProcessLookahead() override {}
	void LookAgain(entt::entity) override {}
	void WalkTo(entt::entity, glm::ivec2, float) override {}
	void SetupWalkRound(entt::entity, glm::ivec2) override {}
	bool WalkOne(entt::entity) override { return false; }

	std::vector<Step> steps;
	/// The goal of the walk each time that a walker turned to it
	std::vector<glm::ivec2> faced;
	bool arrives {false};
};

/// One reaction, of one creature, that every living thing finds. It does no other work.
class OneCreatureReaction final: public systems::ReactionSystemInterface
{
public:
	explicit OneCreatureReaction(entt::entity creature)
	    : _creature(creature)
	{
	}
	uint32_t Create(const Source& /*source*/) override { return k_Id; }
	void Move(uint32_t /*id*/, const glm::vec3& /*position*/, const glm::vec3& /*velocity*/, float /*strength*/) override {}
	[[nodiscard]] std::optional<Active> Find(uint32_t id) const override
	{
		if (id != k_Id)
		{
			return std::nullopt;
		}
		return Active {.id = k_Id, .source = {.initiator = _creature, .type = Reaction::ReactToCreature}};
	}
	void RemoveFrom(entt::entity /*initiator*/) override {}
	void RemoveFrom(entt::entity /*initiator*/, Reaction /*type*/) override {}
	void Remove(uint32_t /*id*/) override {}
	void SetInitiator(uint32_t /*id*/, entt::entity /*initiator*/) override {}
	[[nodiscard]] bool IsActive(uint32_t id) const override { return id == k_Id; }
	void StopReacting(entt::entity /*living*/) override {}
	[[nodiscard]] bool HasReaction(entt::entity initiator) const override { return initiator == _creature; }
	void ProcessTurn() override {}
	void Reset() override {}
	void SetLandBalance(Balance /*balance*/, float /*value*/) override {}
	[[nodiscard]] float GetLandBalance(Balance /*balance*/) const override { return 1.0f; }
	[[nodiscard]] std::span<const Active> GetReactions() const override { return {}; }
	[[nodiscard]] std::vector<Active> ReactionsAt(const glm::vec3& /*position*/) const override { return {}; }

	static constexpr uint32_t k_Id = 1;

private:
	entt::entity _creature;
};
} // namespace

/// One villager with a walk under way, and a recorder in the place of the walk
class VillagerWalkStates: public ::testing::Test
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
		Locator::livingActionSystem::emplace<systems::LivingActionSystem>();
		_steps = &static_cast<StepRecorder&>(Locator::pathfindingSystem::emplace<StepRecorder>());
		_info = std::make_unique<InfoConstants>();
		for (auto& villager : _info->villager)
		{
			// The speed divides by these: zero is not a value of the game's data
			villager.divisorForTownNeedsSpeedMod = 1.0f;
			villager.maxFoodCarried = villager.maxTraderFoodCarried = 10;
			villager.maxWoodCarried = villager.maxTraderWoodCarried = 10;
			villager.moveState = LivingStates::LivingMoveToPos;
		}
		// The walk to a teleport stone ends in the state of the stone, as in the game's data
		_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::GoTowardsTeleportReaction)).isFinalState = 1;
		_info->villagerStateTable.at(static_cast<size_t>(k_Next)).isFinalState = 1;
		// The final states of the way to the worship site, as in the game's data
		for (const auto state :
		     {VillagerStates::GotoWorshipSiteForWorship, VillagerStates::ArrivesAtWorshipSiteForWorship,
		      VillagerStates::WorshippingAtWorshipSite, VillagerStates::TeleportReaction,
		      VillagerStates::ArrivesAtWorshipSiteWithSupplies, VillagerStates::GotoStoragePitForWorshipSupplies})
		{
			_info->villagerStateTable.at(static_cast<size_t>(state)).isFinalState = 1;
		}
		// The states of a creature's dance are final, as in the game's data
		for (const auto state : {VillagerStates::ControlledByCreature, VillagerStates::WorshippingCreature})
		{
			_info->villagerStateTable.at(static_cast<size_t>(state)).isFinalState = 1;
		}
		// The dance of a script is a state of the scripts, so that its dancer stays in the dance
		_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::InDance)).isScriptState = 1;
		Locator::infoConstants::emplace(*_info);

		auto& registry = Locator::entitiesRegistry::value();
		_villager = registry.Create();
		registry.Assign<Transform>(_villager, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Villager>(_villager).life = 1.0f;
		registry.Assign<WallHug>(
		    _villager, WallHug {.goalPlace = wall_hug::ToWhole(glm::xz(k_Here) + glm::vec2(30.0f, 0.0f)), .speed = 1.0f});
		registry.Assign<MoveStateLinearTag>(_villager, MoveStateClockwise::Undefined, glm::xz(k_Here));
		registry.Assign<LivingAction>(_villager, VillagerStates::MoveToPos, static_cast<uint16_t>(0));
		SetStates(VillagerStates::MoveToPos, k_Next);
	}
	void TearDown() override
	{
		Locator::reactionSystem::reset();
		Locator::terrainSystem::reset();
		Locator::infoConstants::reset();
		Locator::pathfindingSystem::reset();
		Locator::livingActionSystem::reset();
		Locator::entitiesMap::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] LivingAction& Action() const { return Locator::entitiesRegistry::value().Get<LivingAction>(_villager); }
	[[nodiscard]] VillagerStates Top() const
	{
		return static_cast<VillagerStates>(Action().states.at(static_cast<size_t>(LivingAction::Index::Top)));
	}
	[[nodiscard]] VillagerStates Final() const
	{
		return static_cast<VillagerStates>(Action().states.at(static_cast<size_t>(LivingAction::Index::Final)));
	}
	void SetStates(VillagerStates top, VillagerStates final) const
	{
		Action().states.at(static_cast<size_t>(LivingAction::Index::Top)) = static_cast<uint8_t>(top);
		Action().states.at(static_cast<size_t>(LivingAction::Index::Final)) = static_cast<uint8_t>(final);
	}

	/// A dance about a place 20 m from the villager, with the villager as the one dancer of its one group
	// NOLINTNEXTLINE(modernize-use-nodiscard): Some tests do not use the dance that it gives.
	entt::entity JoinDance(Dance::State state = Dance::State::Dancing) const
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto dance = registry.Create();
		auto& data = registry.Assign<Dance>(dance);
		data.place = map_coords::FromMetres(glm::xz(k_Here) + glm::vec2(20.0f, 0.0f));
		data.state = state;
		data.groups.all.emplace_back().dancers.push_back(_villager);
		registry.Assign<Dancer>(_villager, Dancer {.dance = dance, .group = 0});
		return dance;
	}
	/// Puts the villager exactly on the map position of its place in its dance
	void StandOnSlot() const
	{
		const auto slot = villager_dance::SlotOf(_villager);
		ASSERT_TRUE(slot.has_value());
		auto& registry = Locator::entitiesRegistry::value();
		const auto metres = map_coords::ToMetres(*slot);
		registry.Get<Transform>(_villager).position = glm::vec3(metres.x, 0.0f, metres.y);
		auto& wallHug = registry.Get<WallHug>(_villager);
		wallHug.position = map_coords::WholeXZ(*slot);
		wallHug.placedAt = metres;
	}

	std::unique_ptr<InfoConstants> _info;
	StepRecorder* _steps {nullptr};
	entt::entity _villager {entt::null};
};

// The plain walk takes its step first. A step that ends the walk takes the villager into its next state in the same turn.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ThePlainWalkStepsAndThenArrivesInTheSameTurn)
{
	_steps->arrives = true;
	Locator::livingActionSystem::value().VillagerCallState(Action(), LivingAction::Index::Top);
	ASSERT_EQ(_steps->steps.size(), 1u);
	EXPECT_EQ(_steps->steps.front().top, VillagerStates::MoveToPos);
	EXPECT_EQ(Top(), k_Next);
}

// A football player that walks to its place goes into the wait for the kick-off when the walk ends
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFootballPlayerArrivesInTheWaitForTheKickOff)
{
	_steps->arrives = true;
	SetStates(VillagerStates::MoveToPos, VillagerStates::FootballWaitForKickOff);
	Locator::livingActionSystem::value().VillagerCallState(Action(), LivingAction::Index::Top);
	EXPECT_EQ(Top(), VillagerStates::FootballWaitForKickOff);
}

// A villager that the hand holds takes no step and does not arrive
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerInTheHandTakesNoStep)
{
	_steps->arrives = true;
	Locator::entitiesRegistry::value().Assign<InHand>(_villager);
	villager_home::MoveToPos(Action());
	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), VillagerStates::MoveToPos);
}

// The time of the magic food of a villager that flies decreases on every tenth turn. The flying state keeps the villager.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, TheMagicFoodOfAFlyingVillagerWearsOff)
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<InPhysics>(_villager);
	SetStates(VillagerStates::Flying, VillagerStates::Flying);
	registry.Get<Villager>(_villager).foodSpeedUp = 5;
	const auto turns = Action().turnsSinceStateChange;

	// With no clock the turn is 0, a tenth turn
	Locator::livingActionSystem::value().VillagerTurn(_villager);

	EXPECT_EQ(registry.Get<const Villager>(_villager).foodSpeedUp, 4);
	EXPECT_EQ(Action().turnsSinceStateChange, turns + 1);
	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), VillagerStates::Flying);
}

// A villager that flies makes its checks of every turn: it loses the life that the flying state costs
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFlyingVillagerLosesTheLifeOfTheFlyingState)
{
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Flying)).isFinalState = 1;
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Flying)).lifeDrain = 0.25f;
	Locator::infoConstants::reset();
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<InPhysics>(_villager);
	SetStates(VillagerStates::Flying, VillagerStates::Flying);

	Locator::livingActionSystem::value().VillagerTurn(_villager);

	EXPECT_FLOAT_EQ(registry.Get<const Villager>(_villager).life, 0.75f);
	EXPECT_EQ(Top(), VillagerStates::Flying);
}

// A villager that flies in a clip into or out of a state waits for the clip. It makes no checks in that turn.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFlyingVillagerInAnIntoClipMakesNoChecks)
{
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Flying)).isFinalState = 1;
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Flying)).lifeDrain = 0.25f;
	Locator::infoConstants::reset();
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	registry.Assign<InPhysics>(_villager);
	SetStates(VillagerStates::Flying, VillagerStates::Flying);
	registry.Get<Villager>(_villager).transitionPlaying = true;

	Locator::livingActionSystem::value().VillagerTurn(_villager);

	EXPECT_FLOAT_EQ(registry.Get<const Villager>(_villager).life, 1.0f);
	EXPECT_EQ(Top(), VillagerStates::Flying);
}

// The flying state refuses each state that the checks of a villager in the air can give, as the decision of what to do
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFlyingVillagerStaysInTheAirForADecision)
{
	Locator::entitiesRegistry::value().Assign<InPhysics>(_villager);
	SetStates(VillagerStates::Flying, VillagerStates::Flying);

	const auto& living = Locator::livingActionSystem::value();
	living.VillagerSetState(Action(), LivingAction::Index::Top, VillagerStates::DecideWhatToDo, false);
	living.VillagerSetState(Action(), LivingAction::Index::Top, VillagerStates::GoHome, false);

	EXPECT_EQ(Top(), VillagerStates::Flying);
}

// A forester that goes to a forest walks as the plain walk does: one step, first
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AForesterStepsAsThePlainWalk)
{
	SetStates(VillagerStates::ForesterMoveToForest, k_Next);
	Locator::livingActionSystem::value().VillagerCallState(Action(), LivingAction::Index::Top);
	ASSERT_EQ(_steps->steps.size(), 1u);
	EXPECT_EQ(_steps->steps.front().top, VillagerStates::ForesterMoveToForest);
}

// A walk to a thing that has gone takes no step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWalkToAThingThatIsGoneTakesNoStep)
{
	SetStates(VillagerStates::MoveToObject, k_Next);
	Locator::entitiesRegistry::value().Assign<MoveTarget>(_villager, MoveTarget {.thing = entt::null});
	villager_move_to_object::MoveToObject(Action());
	EXPECT_TRUE(_steps->steps.empty());
}

// A villager within a step of the thing arrives with no step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerNearTheThingArrivesWithNoStep)
{
	auto& registry = Locator::entitiesRegistry::value();
	SetStates(VillagerStates::MoveToObject, k_Next);
	const auto thing = registry.Create();
	registry.Assign<Transform>(thing, k_Here + glm::vec3(0.01f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MoveTarget>(_villager, MoveTarget {.thing = thing});
	villager_move_to_object::MoveToObject(Action());
	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), k_Next);
}

// The walk to a thing aims at where the thing is now, then takes its step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWalkToAThingStepsTowardsWhereTheThingIsNow)
{
	auto& registry = Locator::entitiesRegistry::value();
	SetStates(VillagerStates::MoveToObject, k_Next);
	const auto thing = registry.Create();
	const glm::vec3 there = k_Here + glm::vec3(0.0f, 0.0f, 12.0f);
	registry.Assign<Transform>(thing, there, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MoveTarget>(_villager, MoveTarget {.thing = thing});
	villager_move_to_object::MoveToObject(Action());
	ASSERT_EQ(_steps->steps.size(), 1u);
	EXPECT_EQ(_steps->steps.front().goal, glm::xz(there));
}

// A villager in a match turns to the ball on each turn of its walk, so a ball that rolls does not make it walk past
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFootballPlayerTurnsToTheBallOnEachTurnOfItsWalk)
{
	auto& registry = Locator::entitiesRegistry::value();
	SetStates(VillagerStates::MoveToObject, VillagerStates::ArrivedAtPickUpBallForDeadBall);
	const auto ball = registry.Create();
	registry.Assign<Transform>(ball, k_Here + glm::vec3(0.0f, 0.0f, 12.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<MoveTarget>(_villager, MoveTarget {.thing = ball});
	registry.Assign<Footballer>(_villager);
	villager_move_to_object::MoveToObject(Action());
	ASSERT_EQ(_steps->faced.size(), 1u);
	EXPECT_EQ(_steps->faced.back(), _steps->steps.back().goalPlace);

	registry.Get<Transform>(ball).position += glm::vec3(5.0f, 0.0f, 0.0f);
	villager_move_to_object::MoveToObject(Action());
	ASSERT_EQ(_steps->faced.size(), 2u);
	EXPECT_EQ(_steps->faced.back(), _steps->steps.back().goalPlace);
	EXPECT_NE(_steps->faced.back(), _steps->faced.front());

	// One that left the match turns only now and then, as all other villagers
	registry.Get<Footballer>(_villager).inMatch = false;
	villager_move_to_object::MoveToObject(Action());
	EXPECT_EQ(_steps->steps.size(), 3u);
	EXPECT_EQ(_steps->faced.size(), 2u);
}

// A walk on a footpath takes its step before it looks at the footpath
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFootpathWalkStepsFirst)
{
	SetStates(VillagerStates::MoveOnPath, k_Next);
	villager_footpath::MoveOnPath(Action());
	ASSERT_EQ(_steps->steps.size(), 1u);
	EXPECT_EQ(_steps->steps.front().top, VillagerStates::MoveOnPath);
	// With no footpath to walk on, it then goes on into its next state
	EXPECT_EQ(Top(), k_Next);
}

// A walk on a footpath continues to the next node at the height of that node above the land
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AFootpathWalkGoesToTheNextNodeAtItsHeight)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto here = wall_hug::ToWhole(glm::xz(k_Here));
	const auto next = wall_hug::ToWhole(glm::xz(k_Here) + glm::vec2(20.0f, 0.0f));
	const auto path = registry.Create();
	auto& footpath = registry.Assign<Footpath>(path);
	footpath.nodes.push_back({.position = k_Here, .place = here, .altitude = 0.5f});
	footpath.nodes.push_back({.position = k_Here, .place = next, .altitude = 1.5f});
	registry.Assign<FootpathWalk>(_villager, path, false, std::optional<uint32_t>(0), entt::null);
	registry.Get<WallHug>(_villager).goalPlace = here;
	_steps->arrives = true;
	SetStates(VillagerStates::MoveOnPath, k_Next);
	villager_footpath::MoveOnPath(Action());
	const auto& wallHug = registry.Get<const WallHug>(_villager);
	EXPECT_EQ(Top(), VillagerStates::MoveOnPath);
	EXPECT_EQ(wallHug.goalPlace, next);
	EXPECT_EQ(wallHug.goalHeight, 1.5f);
}

// A walk that can use footpaths but goes straight to its goal keeps the height of the goal above the land
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AStraightWalkForAFootpathKeepsTheHeightOfItsGoal)
{
	const auto goal = glm::xz(k_Here) + glm::vec2(40.0f, 10.0f);
	EXPECT_TRUE(villager_footpath::SetupMoveToOnFootpath(Action(), entt::null, goal, -1.25f, k_Next));
	const auto& wallHug = Locator::entitiesRegistry::value().Get<const WallHug>(_villager);
	EXPECT_EQ(wallHug.goalPlace, wall_hug::ToWhole(goal));
	EXPECT_EQ(wallHug.goalHeight, -1.25f);
	EXPECT_EQ(Final(), k_Next);
	// With no height given, the goal is on the land
	EXPECT_TRUE(villager_footpath::SetupMoveToOnFootpath(Action(), entt::null, goal, k_Next));
	EXPECT_EQ(Locator::entitiesRegistry::value().Get<const WallHug>(_villager).goalHeight, 0.0f);
}

// A walk for a footpath to a map position keeps each unit of the goal, also far out on the map where metres cannot
// hold it
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AStraightWalkForAFootpathKeepsTheMapPositionOfItsGoal)
{
	const map_coords::MapCoords goal {.x = 0x1FB5355 + 9175, .z = 0x1F00005, .altitude = 0.75f};
	EXPECT_TRUE(villager_footpath::SetupMoveToOnFootpath(Action(), entt::null, goal, k_Next));
	const auto& wallHug = Locator::entitiesRegistry::value().Get<const WallHug>(_villager);
	EXPECT_EQ(wallHug.goalPlace, glm::ivec2(goal.x, goal.z));
	EXPECT_EQ(wallHug.goalHeight, 0.75f);
	EXPECT_EQ(Final(), k_Next);
}

// A villager with food for its worship site that is away from the site's food place walks there first, with the
// height of the site's place above the land there, and keeps its food. The walk takes it back into the same state.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerWithFoodForTheSiteWalksToTheFoodPlaceFirst)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& island = Locator::terrainSystem::emplace<FlatIsland>();
	const auto site = registry.Create();
	constexpr glm::vec3 k_SiteAt {k_Here.x + 100.0f, 4.0f, k_Here.z};
	registry.Assign<Transform>(site, k_SiteAt, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<WorshipSite>(site).facing = 0.5f;
	const auto town = registry.Create();
	registry.Assign<Town>(town).worshipSite = site;
	auto& person = registry.Get<Villager>(_villager);
	person.town = town;
	person.foodHeld = 5;
	SetStates(VillagerStates::ArrivesAtWorshipSiteWithSupplies, VillagerStates::ArrivesAtWorshipSiteWithSupplies);

	EXPECT_EQ(villager_worship::ArrivesAtWorshipSiteWithSupplies(Action()), 1u);
	const auto food = worship_site::TurnedPoint(glm::xz(k_SiteAt), 0.5f, worship_site::k_FoodPotPoint);
	const auto expected = map_coords::FromWorld(island, glm::vec3(food.x, k_SiteAt.y, food.y));
	const auto& wallHug = registry.Get<const WallHug>(_villager);
	EXPECT_EQ(wallHug.goalPlace, glm::ivec2(expected.x, expected.z));
	// The height of the site's place less the land at the food place
	EXPECT_EQ(wallHug.goalHeight, k_SiteAt.y - island.GetAltitude(expected.x, expected.z));
	EXPECT_EQ(wallHug.goalHeight, expected.altitude);
	EXPECT_EQ(Final(), VillagerStates::ArrivesAtWorshipSiteWithSupplies);
	EXPECT_EQ(registry.Get<const Villager>(_villager).foodHeld, 5);
}

// A hungry worshipper away from its site's pot walks to the edge of the pot nearest to it, where it touches the pot, with
// the height of the pot. The walk takes it back into the same state.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWorshipperThatGetsFoodWalksToTheEdgeOfThePot)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& island = Locator::terrainSystem::emplace<FlatIsland>();
	const auto site = registry.Create();
	constexpr glm::vec3 k_SiteAt {k_Here.x + 100.0f, 4.0f, k_Here.z};
	registry.Assign<Transform>(site, k_SiteAt, glm::mat3(1.0f), glm::vec3(1.0f));
	const auto pot = registry.Create();
	constexpr glm::vec3 k_PotAt {k_Here.x + 90.0f, 4.0f, k_Here.z + 30.0f};
	registry.Assign<Transform>(pot, k_PotAt, glm::mat3(1.0f), glm::vec3(0.7f));
	registry.Assign<WorshipSite>(site, WorshipSite {.facing = 0.5f, .foodPot = pot});
	const auto town = registry.Create();
	registry.Assign<Town>(town).worshipSite = site;
	registry.Get<Villager>(_villager).town = town;
	SetStates(VillagerStates::GetFoodAtWorshipSite, VillagerStates::GetFoodAtWorshipSite);

	EXPECT_EQ(villager_worship::GetFoodAtWorshipSite(Action()), 1u);
	// Neither the pot nor the villager has a model here, so the edge is the place of the pot
	const auto expected = map_coords::FromWorld(island, map_coords::ToWorld(island, map_coords::FromMetres(glm::xz(k_PotAt))));
	const auto& wallHug = registry.Get<const WallHug>(_villager);
	EXPECT_EQ(wallHug.goalPlace, glm::ivec2(expected.x, expected.z));
	EXPECT_EQ(Final(), VillagerStates::GetFoodAtWorshipSite);
}

// A hungry worshipper at a site that has no pot walks to the site's food place, not to the middle of the site
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWorshipperThatGetsFoodAtASiteWithNoPotWalksToTheFoodPlace)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& island = Locator::terrainSystem::emplace<FlatIsland>();
	const auto site = registry.Create();
	constexpr glm::vec3 k_SiteAt {k_Here.x + 100.0f, 4.0f, k_Here.z};
	registry.Assign<Transform>(site, k_SiteAt, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<WorshipSite>(site).facing = 0.5f;
	const auto town = registry.Create();
	registry.Assign<Town>(town).worshipSite = site;
	registry.Get<Villager>(_villager).town = town;
	SetStates(VillagerStates::GetFoodAtWorshipSite, VillagerStates::GetFoodAtWorshipSite);

	EXPECT_EQ(villager_worship::GetFoodAtWorshipSite(Action()), 1u);
	const auto food = worship_site::TurnedPoint(glm::xz(k_SiteAt), 0.5f, worship_site::k_FoodPotPoint);
	const auto expected = map_coords::FromWorld(island, glm::vec3(food.x, k_SiteAt.y, food.y));
	const auto& wallHug = registry.Get<const WallHug>(_villager);
	EXPECT_EQ(wallHug.goalPlace, glm::ivec2(expected.x, expected.z));
	EXPECT_EQ(Final(), VillagerStates::GetFoodAtWorshipSite);
}

// A dancer that leaves a script's dance for a state of its own keeps the dance in mind and leaves the dance. Into another
// script state it stays in the dance and keeps nothing.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ADancerThatLeavesTheDanceKeepsItInMind)
{
	auto& registry = Locator::entitiesRegistry::value();
	JoinDance();
	// The state of a script that holds the villager, as in the game's data
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::InScript)).isScriptState = 1;
	Locator::infoConstants::emplace(*_info);
	SetStates(VillagerStates::InDance, VillagerStates::InDance);
	villager_dance::ExitInDance(Action(), VillagerStates::InScript);
	EXPECT_FALSE(registry.AllOf<ScriptRemind>(_villager));
	EXPECT_TRUE(registry.AllOf<Dancer>(_villager));
	villager_dance::ExitInDance(Action(), VillagerStates::FleeingFromObjectReaction);
	ASSERT_TRUE(registry.AllOf<ScriptRemind>(_villager));
	EXPECT_EQ(registry.Get<const ScriptRemind>(_villager).returnTo, VillagerStates::InDance);
	EXPECT_FALSE(registry.AllOf<Dancer>(_villager));
}

// A villager that a script takes back walks to the goal it kept in mind in whole map units, with the height of the goal.
// A trip through metres would move this goal by one map unit.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerThatAScriptTakesBackWalksToItsKeptGoalInWholeMapUnits)
{
	auto& registry = Locator::entitiesRegistry::value();
	constexpr glm::ivec2 k_Goal {31457283, 25165827};
	auto& wallHug = registry.Get<WallHug>(_villager);
	wallHug.goalPlace = k_Goal;
	wallHug.goalHeight = 1.5f;
	villager_script::KeepScriptWorkInMind(_villager, VillagerStates::InScript);
	const auto& remind = registry.Get<const ScriptRemind>(_villager);
	EXPECT_EQ(remind.goal, (map_coords::MapCoords {.x = k_Goal.x, .z = k_Goal.y, .altitude = 1.5f}));
	wallHug.goalPlace = {0, 0};
	wallHug.goalHeight = 0.0f;
	const auto entry =
	    villager_script::EnterInScript(Action(), VillagerStates::FleeingFromObjectReaction, VillagerStates::InScript);
	EXPECT_TRUE(entry.SentOn());
	EXPECT_EQ(registry.Get<const WallHug>(_villager).goalPlace, k_Goal);
	EXPECT_EQ(registry.Get<const WallHug>(_villager).goalHeight, 1.5f);
	EXPECT_EQ(Final(), VillagerStates::InScript);
}

// A villager with no goal keeps the map position where it stands
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerWithNoGoalKeepsItsMapPositionInMind)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& wallHug = registry.Get<WallHug>(_villager);
	wallHug.goalPlace = {0, 0};
	wallHug.goalHeight = 0.0f;
	villager_script::KeepScriptWorkInMind(_villager, VillagerStates::InScript);
	EXPECT_EQ(registry.Get<const ScriptRemind>(_villager).goal, thing_map_place::Of(registry, _villager));
}

// A dancer that goes back to the dance it kept in mind walks to the goal its walk has now, with that goal's height, and
// the walk takes it on into the dance. From the dance itself it does not walk.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ADancerBackToItsKeptDanceWalksToItsGoalWithItsHeight)
{
	auto& registry = Locator::entitiesRegistry::value();
	auto& wallHug = registry.Get<WallHug>(_villager);
	const auto goal = wallHug.goalPlace;
	wallHug.goalHeight = 2.5f;
	registry.Assign<ScriptRemind>(_villager).returnTo = VillagerStates::InDance;
	// From the dance state: the same entry, so no walk
	EXPECT_FALSE(villager_dance::EnterInDance(Action(), VillagerStates::InDance, VillagerStates::InDance).SentOn());
	EXPECT_EQ(registry.Get<const ScriptRemind>(_villager).returnTo, VillagerStates::InDance);
	// Back from a reaction: the walk to its goal
	const auto entry =
	    villager_dance::EnterInDance(Action(), VillagerStates::FleeingFromObjectReaction, VillagerStates::InDance);
	EXPECT_TRUE(entry.SentOn());
	EXPECT_EQ(registry.Get<const ScriptRemind>(_villager).returnTo, VillagerStates::InvalidState);
	EXPECT_EQ(registry.Get<const WallHug>(_villager).goalPlace, goal);
	EXPECT_EQ(registry.Get<const WallHug>(_villager).goalHeight, 2.5f);
	EXPECT_EQ(Final(), VillagerStates::InDance);
	// Nothing kept: the state takes it with no walk
	const auto again =
	    villager_dance::EnterInDance(Action(), VillagerStates::FleeingFromObjectReaction, VillagerStates::InDance);
	EXPECT_FALSE(again.SentOn());
	EXPECT_FALSE(again.Refused());
}

// A dancer away from its place starts its walk to the place and takes the first step in the same turn
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ADancerAwayFromItsPlaceStepsInTheTurnItSetsOff)
{
	JoinDance();
	SetStates(VillagerStates::InDance, VillagerStates::InvalidState);
	villager_dance::InDance(Action());
	ASSERT_EQ(_steps->steps.size(), 1u);
	EXPECT_EQ(_steps->steps.front().top, VillagerStates::MoveToDancePos);
	// The goal is the map position of the place, exactly
	const auto slot = villager_dance::SlotOf(_villager);
	ASSERT_TRUE(slot.has_value());
	EXPECT_EQ(_steps->steps.front().goalPlace, map_coords::WholeXZ(*slot));
	EXPECT_EQ(Final(), VillagerStates::InDance);
}

// A dancer on its place takes no step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ADancerOnItsPlaceTakesNoStep)
{
	JoinDance();
	StandOnSlot();
	SetStates(VillagerStates::InDance, VillagerStates::InvalidState);
	villager_dance::InDance(Action());
	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), VillagerStates::InDance);
}

// The other dances walk as a dance does: a worshipper of a creature, and a dancer that reacts
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, TheOtherDancesStepAfterTheyStartTheWalk)
{
	JoinDance();
	for (const auto state : {VillagerStates::WorshippingCreature, VillagerStates::DanceWhileReacting})
	{
		_steps->steps.clear();
		SetStates(state, VillagerStates::InvalidState);
		Locator::livingActionSystem::value().VillagerCallState(Action(), LivingAction::Index::Top);
		ASSERT_EQ(_steps->steps.size(), 1u);
		EXPECT_EQ(_steps->steps.front().top, VillagerStates::MoveToDancePos);
		EXPECT_EQ(Final(), state);
	}
}

// A dancer that walks to its place takes no step when it has no dance, and steps to the new place of a moved group
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWalkToAPlaceInADanceStepsToThePlaceOfAMovedGroup)
{
	SetStates(VillagerStates::MoveToDancePos, VillagerStates::InDance);
	EXPECT_EQ(villager_dance::MoveToDancePos(Action()), 0u);
	EXPECT_TRUE(_steps->steps.empty());

	const auto dance = JoinDance();
	Locator::entitiesRegistry::value().Get<Dance>(dance).groups.all.front().moved = true;
	villager_dance::MoveToDancePos(Action());
	ASSERT_EQ(_steps->steps.size(), 1u);
	// The goal is the map position of the place, exactly
	const auto slot = villager_dance::SlotOf(_villager);
	ASSERT_TRUE(slot.has_value());
	EXPECT_EQ(_steps->steps.front().goalPlace, map_coords::WholeXZ(*slot));
}

// A dancer of an artefact dance that stands where a walk to the dance ends starts its walk to its place, with no step yet
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AnArtefactDancerWhereTheWalkEndsStartsItsWalkWithNoStep)
{
	const auto dance = JoinDance();
	const auto arrive =
	    map_coords::ToMetres(ecs::dance_rules::ArrivePlace(Locator::entitiesRegistry::value().Get<const Dance>(dance).place));
	Locator::entitiesRegistry::value().Get<Transform>(_villager).position = glm::vec3(arrive.x, 0.0f, arrive.y);
	SetStates(VillagerStates::ArtifactDance, VillagerStates::InvalidState);
	villager_artefact_dance::ArtefactDance(Action());
	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), VillagerStates::MoveToPos);
	EXPECT_EQ(Final(), VillagerStates::ArtifactDance);
}

// The states that openblack does not make yet take no step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, TheStatesNotMadeYetTakeNoStep)
{
	for (const auto state : {VillagerStates::MoveOnStructure, VillagerStates::MoveTowardsObjectToLookAt,
	                         VillagerStates::DanceForEditingPurposes, VillagerStates::DanceButNotWorship})
	{
		SetStates(state, k_Next);
		Locator::livingActionSystem::value().VillagerCallState(Action(), LivingAction::Index::Top);
	}
	EXPECT_TRUE(_steps->steps.empty());
}

// A villager that heads for a teleport stone takes no step in that state. It starts a plain walk round things to the
// stone, and the walk ends in the state of the stone again.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWalkToATeleportStoneTakesNoStepAndStartsThePlainWalk)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto stone = registry.Create();
	const auto stoneAt = k_Here + glm::vec3(30.0f, 0.0f, 0.0f);
	registry.Assign<Transform>(stone, stoneAt, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<TeleportTraveller>(_villager, TeleportTraveller {.stone = stone});
	SetStates(VillagerStates::GoTowardsTeleportReaction, VillagerStates::InvalidState);

	villager_teleport::GoTowardsTeleportReaction(Action());

	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), VillagerStates::MoveToPos);
	EXPECT_NE(Top(), VillagerStates::GoTowardsTeleportReaction);
	EXPECT_EQ(Final(), VillagerStates::GoTowardsTeleportReaction);
	EXPECT_EQ(registry.Get<const WallHug>(_villager).goalPlace, wall_hug::ToWhole(glm::xz(stoneAt)));
	EXPECT_TRUE(registry.AllOf<MoveStateLinearTag>(_villager));
}

// A villager nearer to its stone than one step of its walk goes into the jump, with no step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerAtItsTeleportStoneGoesIntoTheJumpWithNoStep)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto stone = registry.Create();
	registry.Assign<Transform>(stone, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<TeleportTraveller>(_villager, TeleportTraveller {.stone = stone});
	SetStates(VillagerStates::GoTowardsTeleportReaction, VillagerStates::InvalidState);

	villager_teleport::GoTowardsTeleportReaction(Action());

	EXPECT_TRUE(_steps->steps.empty());
	EXPECT_EQ(Top(), VillagerStates::TeleportReaction);
}

// A villager that leaves the stone for a state that it works towards, and that is not a state of the stone, stops on
// its way to worship
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST(VillagerTeleportRules, OnlyAFinalStateOutsideTheStoneEndsTheWayToWorship)
{
	EXPECT_TRUE(villager_teleport::LeavesTheWayToWorship(VillagerStates::DecideWhatToDo, true));
	EXPECT_FALSE(villager_teleport::LeavesTheWayToWorship(VillagerStates::DecideWhatToDo, false));
	for (const auto state : villager_teleport::k_TeleportStates)
	{
		EXPECT_FALSE(villager_teleport::LeavesTheWayToWorship(state, true));
	}
}

// The exit of the stone's states takes the villager off its town's list of those on their way to worship when the
// villager goes to another state that it works towards. The walk to the stone keeps the villager on the list.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, LeavingTheStoneForAnotherTaskEndsTheWayToWorship)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = registry.Create();
	registry.Assign<Town>(town).onWayToWorship.push_back(_villager);
	registry.Get<Villager>(_villager).town = town;
	registry.Assign<Worshipper>(_villager).onTheWay = true;
	SetStates(VillagerStates::GoTowardsTeleportReaction, VillagerStates::InvalidState);

	villager_teleport::ExitReactToTeleport(Action(), VillagerStates::TeleportReaction);
	villager_teleport::ExitReactToTeleport(Action(), VillagerStates::MoveToPos);
	EXPECT_EQ(registry.Get<const Town>(town).onWayToWorship.size(), 1u);
	EXPECT_TRUE(registry.AllOf<Worshipper>(_villager));

	villager_teleport::ExitReactToTeleport(Action(), k_Next);
	EXPECT_TRUE(registry.Get<const Town>(town).onWayToWorship.empty());
	EXPECT_FALSE(registry.AllOf<Worshipper>(_villager));
}

// A villager that walks to a creature that is not there takes no step
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWalkToACreatureThatIsNotThereTakesNoStep)
{
	SetStates(VillagerStates::MoveTowardsCreatureReaction, k_Next);
	villager_creature::MoveTowardsCreatureReaction(Action());
	EXPECT_TRUE(_steps->steps.empty());
}

// A villager that walks to its place near a creature goes into the state it walked to when the walk ends on the place
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWalkToACreatureEndsOnItsPlace)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = registry.Create();
	registry.Assign<Transform>(creature, k_Here + glm::vec3(40.0f, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Creature>(creature);
	Locator::reactionSystem::emplace<OneCreatureReaction>(creature);
	registry.Assign<LivingReaction>(_villager).reaction = OneCreatureReaction::k_Id;
	_steps->arrives = true;
	SetStates(VillagerStates::MoveTowardsCreatureReaction, k_Next);
	villager_creature::MoveTowardsCreatureReaction(Action());
	ASSERT_EQ(_steps->steps.size(), 1u);
	EXPECT_EQ(Top(), k_Next);
}

// The two states of the way to the worship site have one exit. The states of a food run for the site have one other exit.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, TheStatesOfTheWayToTheSiteShareTheirExit)
{
	const auto& living = Locator::livingActionSystem::value();
	SetStates(VillagerStates::MoveToPos, VillagerStates::GotoWorshipSiteForWorship);
	EXPECT_TRUE(living.VillagerHasSameExitAsFinal(Action(), VillagerStates::ArrivesAtWorshipSiteForWorship));
	EXPECT_TRUE(living.VillagerHasSameExitAsFinal(Action(), VillagerStates::GotoWorshipSiteForWorship));
	EXPECT_FALSE(living.VillagerHasSameExitAsFinal(Action(), VillagerStates::WorshippingAtWorshipSite));
	EXPECT_FALSE(living.VillagerHasSameExitAsFinal(Action(), VillagerStates::MoveToWorshipSiteWithSupplies));
	// The walk of a food run is not a final state: the state that it works towards gives the exit
	SetStates(VillagerStates::MoveToWorshipSiteWithSupplies, VillagerStates::ArrivesAtWorshipSiteWithSupplies);
	EXPECT_TRUE(living.VillagerHasSameExitAsFinal(Action(), VillagerStates::GotoStoragePitForWorshipSupplies));
	EXPECT_FALSE(living.VillagerHasSameExitAsFinal(Action(), VillagerStates::ArrivesAtWorshipSiteForWorship));
}

// A villager on its way to the worship site stops its way only for a final state with another exit. A pause, a walk, a
// teleport stone and the next state of the way keep it on its way.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerOnItsWayToTheSiteStopsOnlyForAStateThatItWorksTowards)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = registry.Create();
	registry.Assign<Town>(town).onWayToWorship.push_back(_villager);
	registry.Get<Villager>(_villager).town = town;
	registry.Assign<Worshipper>(_villager, Worshipper {.onTheWay = true});
	SetStates(VillagerStates::MoveToPos, VillagerStates::GotoWorshipSiteForWorship);
	const auto onTheWay = [&] {
		return registry.AllOf<Worshipper>(_villager) && registry.Get<const Worshipper>(_villager).onTheWay &&
		       registry.Get<const Town>(town).onWayToWorship.size() == 1;
	};
	for (const auto next :
	     {VillagerStates::MoveToPos, VillagerStates::ArrivesAtWorshipSiteForWorship, VillagerStates::TeleportReaction})
	{
		EXPECT_FALSE(villager_worship::ExitMoveToWorshipSite(Action(), next));
		EXPECT_TRUE(onTheWay()) << static_cast<int>(next);
	}
	EXPECT_FALSE(villager_worship::ExitMoveToWorshipSite(Action(), VillagerStates::WorshippingAtWorshipSite));
	EXPECT_FALSE(registry.AllOf<Worshipper>(_villager));
	EXPECT_TRUE(registry.Get<const Town>(town).onWayToWorship.empty());
}

// A villager that goes back on its way to the worship site is counted once by its town; one with no town does not change
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerBackOnItsWayToTheSiteIsCountedOnceByItsTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	villager_worship::BackOnTheWayToWorshipSite(_villager);
	EXPECT_FALSE(registry.AllOf<Worshipper>(_villager));

	const auto town = registry.Create();
	registry.Assign<Town>(town);
	registry.Get<Villager>(_villager).town = town;
	villager_worship::BackOnTheWayToWorshipSite(_villager);
	villager_worship::BackOnTheWayToWorshipSite(_villager);
	ASSERT_TRUE(registry.AllOf<Worshipper>(_villager));
	EXPECT_TRUE(registry.Get<const Worshipper>(_villager).onTheWay);
	EXPECT_EQ(registry.Get<const Town>(town).onWayToWorship.size(), 1u);
}

// A villager with no fire that leaves the fire states for a final state with another exit is no longer on its town's list
// of the way to worship. It keeps its own mark of the way. A change to another state that fights the fire keeps the list.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerThatLeavesTheFireIsNoLongerOnItsTownsWayToWorship)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = registry.Create();
	registry.Assign<Town>(town).onWayToWorship.push_back(_villager);
	registry.Get<Villager>(_villager).town = town;
	registry.Assign<Worshipper>(_villager, Worshipper {.onTheWay = true});
	registry.Assign<VillagerFireState>(_villager);
	SetStates(VillagerStates::MoveAroundFire, VillagerStates::InvalidState);

	EXPECT_FALSE(villager_fire::ExitPutOutFire(Action(), VillagerStates::PutOutFireByBeating));
	EXPECT_EQ(registry.Get<const Town>(town).onWayToWorship.size(), 1u);

	EXPECT_FALSE(villager_fire::ExitPutOutFire(Action(), VillagerStates::GotoWorshipSiteForWorship));
	EXPECT_TRUE(registry.Get<const Town>(town).onWayToWorship.empty());
	EXPECT_TRUE(registry.Get<const Worshipper>(_villager).onTheWay);
}

// A worshipper that reacts to something is still counted at worship by its town. When it dies, its town counts it no
// longer, neither at the site nor on the way to it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ADyingWorshipperIsNoLongerCountedByItsTown)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = registry.Create();
	auto& data = registry.Assign<Town>(town);
	data.worshippers.push_back(_villager);
	data.onWayToWorship.push_back(_villager);
	registry.Get<Villager>(_villager).town = town;
	registry.Assign<Worshipper>(_villager, Worshipper {.atWorship = true, .onTheWay = true});
	SetStates(VillagerStates::LookAtFlyingObjectReaction, VillagerStates::LookAtFlyingObjectReaction);

	villager_fire::DieByEffect(_villager, std::nullopt);

	EXPECT_TRUE(registry.Get<const Town>(town).worshippers.empty());
	EXPECT_TRUE(registry.Get<const Town>(town).onWayToWorship.empty());
	const auto* worshipper = registry.TryGet<const Worshipper>(_villager);
	EXPECT_TRUE(worshipper == nullptr || !worshipper->atWorship);
}

namespace
{
/// A dance with one shared group that takes any villager
entt::entity OpenDance()
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto dance = registry.Create();
	auto& data = registry.Assign<Dance>(dance);
	data.place = map_coords::FromMetres(glm::xz(k_Here) + glm::vec2(20.0f, 0.0f));
	data.groups.all.emplace_back();
	data.groups.shared.push_back(0);
	data.groups.roundLength = data.groups.all.front().weight;
	return dance;
}
} // namespace

// A villager called to a creature's dance comes under the creature's control and stays in the dance
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerCalledToTheCreaturesDanceJoinsIt)
{
	const auto dance = OpenDance();

	EXPECT_TRUE(villager_creature_dance::StartWorshippingCreature(_villager, dance));
	EXPECT_EQ(dances::DanceOf(Locator::entitiesRegistry::value(), _villager), dance);
	EXPECT_EQ(Top(), VillagerStates::ControlledByCreature);
}

// A worshipper that eats at its site leaves its worship when it changes state, and so it leaves the creature's dance
// that it joined. It goes into the creature's control, but it does not come to the dance.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AWorshipperThatLeavesTheCreaturesDanceAsItStopsEatingDoesNotCome)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto town = registry.Create();
	registry.Assign<Town>(town).worshippers.push_back(_villager);
	registry.Get<Villager>(_villager).town = town;
	registry.Assign<Worshipper>(_villager, Worshipper {.atWorship = true});
	SetStates(VillagerStates::GetFoodAtWorshipSite, VillagerStates::GetFoodAtWorshipSite);
	const auto dance = OpenDance();

	EXPECT_FALSE(villager_creature_dance::StartWorshippingCreature(_villager, dance));
	EXPECT_EQ(dances::DanceOf(registry, _villager), static_cast<entt::entity>(entt::null));
	EXPECT_EQ(registry.Get<const Dance>(dance).dancers, 0u);
	EXPECT_EQ(Top(), VillagerStates::ControlledByCreature);
}

// The creature stops its dance while a called villager still walks to its place. The villager leaves the dance and the
// creature's list, and it decides what to do.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AReleasedVillagerThatStillWalksToTheCreaturesDanceDecidesWhatToDo)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto dance = OpenDance();
	ASSERT_TRUE(villager_creature_dance::StartWorshippingCreature(_villager, dance));
	ASSERT_TRUE(villager_creature_dance::SendToPlace(_villager, dance));
	ASSERT_EQ(Top(), VillagerStates::MoveToPos);
	ASSERT_EQ(Final(), VillagerStates::ControlledByCreature);
	CreatureDance record {.dance = dance, .dancers = {_villager}, .calledBy = 1u};

	villager_creature_dance::ReleaseDancers(record);

	EXPECT_EQ(Top(), VillagerStates::DecideWhatToDo);
	EXPECT_NE(Final(), VillagerStates::ControlledByCreature);
	EXPECT_EQ(dances::DanceOf(registry, _villager), static_cast<entt::entity>(entt::null));
	EXPECT_EQ(registry.Get<const Dance>(dance).dancers, 0u);
	EXPECT_TRUE(record.dancers.empty());
	EXPECT_FALSE(record.calledBy.has_value());
}

// A villager that waits at its place is free too. A walk that ends in another state only leaves the creature's list.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, TheReleaseFreesAWaitingVillagerAndLeavesAnotherWalkAlone)
{
	const auto dance = OpenDance();
	ASSERT_TRUE(villager_creature_dance::StartWorshippingCreature(_villager, dance));
	ASSERT_EQ(Top(), VillagerStates::ControlledByCreature);
	CreatureDance waits {.dance = dance, .dancers = {_villager}};
	villager_creature_dance::ReleaseDancers(waits);
	EXPECT_EQ(Top(), VillagerStates::DecideWhatToDo);

	SetStates(VillagerStates::MoveToPos, k_Next);
	CreatureDance other {.dance = dance, .dancers = {_villager}};
	villager_creature_dance::ReleaseDancers(other);
	EXPECT_EQ(Top(), VillagerStates::MoveToPos);
	EXPECT_EQ(Final(), k_Next);
	EXPECT_TRUE(other.dancers.empty());
}

namespace
{
/// A match that starts in its next turn: two teams of three on one pitch. Each player walks in its role.
class FootballRoles: public VillagerWalkStates
{
protected:
	void SetUp() override
	{
		VillagerWalkStates::SetUp();
		Locator::terrainSystem::emplace<FlatIsland>();
		Locator::time::emplace<systems::TimeSystem>([] { return uint32_t {0}; });
		for (const auto state :
		     {VillagerStates::FootballAttacker, VillagerStates::FootballDefender, VillagerStates::FootballGoalie})
		{
			_info->villagerStateTable.at(static_cast<size_t>(state)).isFinalState = 1;
		}
		Locator::infoConstants::emplace(*_info);
		auto& registry = Locator::entitiesRegistry::value();
		_pitch = registry.Create();
		registry.Assign<Transform>(_pitch, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		const auto ball = registry.Create();
		registry.Assign<Transform>(ball, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Ball>(ball);
		auto& football = registry.Assign<FootballPitch>(_pitch);
		football.functional = true;
		football.ball = ball;
		football.match.kickOffReady = true;
		_town = registry.Create();
		registry.Assign<Town>(_town);
		registry.Assign<TownFootballPitch>(_town, TownFootballPitch {.pitch = _pitch});
		// The nearest player of a team of three attacks, the next defends, and the last keeps the goal
		_attacker = Player(5.0f, VillagerStates::FootballAttacker);
		const auto defender = Player(10.0f, VillagerStates::FootballDefender);
		const auto goalkeeper = Player(20.0f, VillagerStates::FootballGoalie);
		const auto otherAttacker = Player(6.0f, VillagerStates::FootballAttacker);
		const auto otherDefender = Player(11.0f, VillagerStates::FootballDefender);
		const auto otherGoalkeeper = Player(21.0f, VillagerStates::FootballGoalie);
		auto& made = registry.Get<FootballPitch>(_pitch);
		made.home = {_attacker, defender, goalkeeper};
		made.away = {otherAttacker, otherDefender, otherGoalkeeper};
		_football.StartGame(true, false);
	}
	void TearDown() override
	{
		Locator::time::reset();
		VillagerWalkStates::TearDown();
	}

	/// A player at a distance from the centre spot that walks to a place in its role
	static entt::entity Player(float distance, VillagerStates role)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto player = registry.Create();
		registry.Assign<Transform>(player, k_Here + glm::vec3(distance, 0.0f, 0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Villager>(player).life = 1.0f;
		registry.Assign<WallHug>(player);
		registry.Assign<MoveStateLinearTag>(player, MoveStateClockwise::Undefined, glm::xz(k_Here));
		registry.Assign<Footballer>(player);
		auto& action = registry.Assign<LivingAction>(player, VillagerStates::MoveToPos, static_cast<uint16_t>(0));
		action.states.at(static_cast<size_t>(LivingAction::Index::Final)) = static_cast<uint8_t>(role);
		return player;
	}

	systems::FootballSystem _football;
	entt::entity _pitch {entt::null};
	entt::entity _town {entt::null};
	entt::entity _attacker {entt::null};
};
} // namespace

// A player that walks in the role that it gets again continues its walk, and it keeps its task
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FootballRoles, APlayerThatWalksInItsRoleContinuesItsWalk)
{
	auto& registry = Locator::entitiesRegistry::value();

	_football.ProcessTown(_town);

	ASSERT_EQ(_football.PlayStateOf(_pitch), football_rules::PlayState::Playing);
	const auto& action = registry.Get<const LivingAction>(_attacker);
	EXPECT_EQ(Locator::livingActionSystem::value().VillagerGetState(action, LivingAction::Index::Top),
	          VillagerStates::MoveToPos);
	EXPECT_EQ(Locator::livingActionSystem::value().VillagerGetFinalState(action), VillagerStates::FootballAttacker);
	EXPECT_EQ(action.turnsUntilStateChange, 0);
	EXPECT_FALSE(registry.Get<const Footballer>(_attacker).chooseTask);
}

// The other team marks the attacker nearest to the ball, also while that attacker walks
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(FootballRoles, AnAttackerThatWalksIsTheMarkOfTheOtherTeam)
{
	_football.ProcessTown(_town);

	EXPECT_EQ(Locator::entitiesRegistry::value().Get<const FootballPitch>(_pitch).attackerMarks.at(0), _attacker);
}

// The hand takes a villager that kisses. The kiss ends for its partner in the state that stops the love, and the partner
// does not decide what to do at once.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, ThePartnerOfAVillagerTakenFromAKissStopsTheLove)
{
	for (const auto state : {VillagerStates::HavingSex, VillagerStates::StopHavingSex, VillagerStates::InHand})
	{
		_info->villagerStateTable.at(static_cast<size_t>(state)).isFinalState = 1;
	}
	Locator::infoConstants::emplace(*_info);
	auto& registry = Locator::entitiesRegistry::value();
	const auto partner = registry.Create();
	registry.Assign<Transform>(partner, k_Here, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Villager>(partner).life = 1.0f;
	registry.Assign<WallHug>(partner);
	registry.Assign<LivingAction>(partner, VillagerStates::HavingSex, static_cast<uint16_t>(0));
	registry.Assign<Lover>(_villager, partner);
	registry.Assign<Lover>(partner, _villager);
	// A villager that kisses has no state that it goes to
	SetStates(VillagerStates::HavingSex, VillagerStates::InvalidState);

	EXPECT_TRUE(villager_physics::IntoHand(_villager));

	EXPECT_EQ(Top(), VillagerStates::InHand);
	EXPECT_EQ(Locator::livingActionSystem::value().VillagerGetState(registry.Get<const LivingAction>(partner),
	                                                                LivingAction::Index::Top),
	          VillagerStates::StopHavingSex);
	EXPECT_FALSE(registry.AllOf<Lover>(_villager));
	EXPECT_FALSE(registry.AllOf<Lover>(partner));
}

// The help tells that a villager is dead when its state goes to the dying state
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, TheHelpTellsThatAVillagerThatGoesToDyingIsDead)
{
	const auto dead = [this] { return help_query_facts::ThingOf(_villager).person.value().dead; };
	EXPECT_FALSE(dead());
	_info->villagerStateTable.at(static_cast<size_t>(VillagerStates::Dying)).isFinalState = 1;
	Locator::infoConstants::emplace(*_info);
	SetStates(VillagerStates::MoveToPos, VillagerStates::Dying);
	EXPECT_TRUE(dead());
}

// A script gives a state to a dead body on the land. The body takes no walk order, because the dead state does not let it
// go. A villager in its fall to death takes no state.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AScriptGivesAStateToADeadBodyButNotToADyingVillager)
{
	for (const auto state : {VillagerStates::Dying, VillagerStates::Dead, VillagerStates::InScript})
	{
		_info->villagerStateTable.at(static_cast<size_t>(state)).isFinalState = 1;
	}
	Locator::infoConstants::emplace(*_info);
	const auto& living = Locator::livingActionSystem::value();
	const auto farGoal = map_coords::FromMetres(glm::xz(k_Here) + glm::vec2(50.0f, 0.0f));

	SetStates(VillagerStates::Dying, VillagerStates::Dying);
	living.VillagerSetScriptState(_villager, VillagerStates::InScript);
	EXPECT_EQ(Top(), VillagerStates::Dying);

	SetStates(VillagerStates::Dead, VillagerStates::Dead);
	living.VillagerScriptMoveTo(_villager, farGoal);
	EXPECT_EQ(Top(), VillagerStates::Dead);
	living.VillagerSetScriptState(_villager, VillagerStates::InScript);
	EXPECT_EQ(Top(), VillagerStates::InScript);

	// A body that a hand holds is not on the land
	SetStates(VillagerStates::Dead, VillagerStates::Dead);
	Locator::entitiesRegistry::value().Assign<InHand>(_villager);
	living.VillagerSetScriptState(_villager, VillagerStates::InScript);
	EXPECT_EQ(Top(), VillagerStates::Dead);
}

namespace
{
/// Two stones of one player: one beside the villager, and one 400 m away
struct Stones
{
	entt::entity near;
	glm::vec3 far;
};

Stones PlaceStones()
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto place = [&registry](glm::vec3 position) {
		const auto stone = registry.Create();
		registry.Assign<Transform>(stone, position, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<TeleportStone>(stone);
		return stone;
	};
	const auto far = k_Here + glm::vec3(400.0f, 0.0f, 0.0f);
	place(far);
	return {.near = place(k_Here + glm::vec3(2.0f, 0.0f, 0.0f)), .far = far};
}
} // namespace

// A villager that moved in the last turn takes the stone in any state. A villager that stands does not take it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerThatMovedTakesTheStoneInAnyState)
{
	Locator::terrainSystem::emplace<FlatIsland>();
	auto& registry = Locator::entitiesRegistry::value();
	const auto stones = PlaceStones();
	registry.Get<WallHug>(_villager).goalPlace = wall_hug::ToWhole(glm::xz(stones.far));
	auto& pose = registry.Assign<VillagerPose>(_villager);
	const systems::TeleportSystem teleport;

	pose.movedLastTurn = true;
	for (const auto state : {VillagerStates::MoveToPos, VillagerStates::MoveToObject, VillagerStates::InDance})
	{
		SetStates(state, k_Next);
		EXPECT_TRUE(teleport.ShouldReact(stones.near, _villager));
	}
	SetStates(VillagerStates::MoveToPos, k_Next);
	pose.movedLastTurn = false;
	EXPECT_FALSE(teleport.ShouldReact(stones.near, _villager));
}

// On a footpath, the villager goes to the last node that walkers do not pass by, not only to its next node
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(VillagerWalkStates, AVillagerOnAFootpathTakesTheStoneForTheEndOfThePath)
{
	Locator::terrainSystem::emplace<FlatIsland>();
	auto& registry = Locator::entitiesRegistry::value();
	const auto stones = PlaceStones();
	const auto here = wall_hug::ToWhole(glm::xz(k_Here));
	const auto next = wall_hug::ToWhole(glm::xz(k_Here) + glm::vec2(10.0f, 0.0f));
	const auto end = wall_hug::ToWhole(glm::xz(stones.far));
	const auto path = registry.Create();
	registry.Assign<Footpath>(path).nodes = {{.place = here}, {.place = next}, {.place = end}, {.place = here, .hidden = true}};
	registry.Assign<FootpathWalk>(_villager, FootpathWalk {.footpath = path, .towardsStart = false, .node = 1});
	registry.Get<WallHug>(_villager).goalPlace = next;
	registry.Assign<VillagerPose>(_villager).movedLastTurn = true;
	SetStates(VillagerStates::MoveOnPath, k_Next);

	EXPECT_EQ(villager_footpath::WalkEnd(_villager), end);
	EXPECT_TRUE(systems::TeleportSystem().ShouldReact(stones.near, _villager));

	registry.Get<FootpathWalk>(_villager).towardsStart = true;
	EXPECT_EQ(villager_footpath::WalkEnd(_villager), here);
	EXPECT_FALSE(systems::TeleportSystem().ShouldReact(stones.near, _villager));
}
