/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// NOLINTNEXTLINE(modernize-macro-to-enum): The headers test this macro with ifdef.
#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <utility>
#include <vector>

#include <LHVM.h>
#include <gtest/gtest.h>

#include "CHLApi.h"
#include "Creature/CreatureObjectActions.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureObjectAction.h"
#include "ECS/CreatureCarried.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "Locator.h"

using namespace openblack;
using ecs::components::CreatureHeldObject;
using ecs::components::CreatureObjectAction;
using openblack::creature_object_actions::Kind;
using openblack::creature_object_actions::Status;

namespace
{
/// Each object that a script names is itself
class InHandPassThroughScriptObjects final: public ecs::systems::ScriptObjectsSystemInterface
{
public:
	bool Register(entt::entity, bool) override { return true; }
	void EnterNative(uint32_t) override {}
	entt::entity Fetch(entt::entity object) override { return object; }
	void AddReference(entt::entity) override {}
	void RemoveReference(entt::entity) override {}
	void ReleaseFromScript(entt::entity) override {}
	void Replace(entt::entity, entt::entity) override {}
	void Reset() override {}
	void ReleaseUnreferenced() override {}
	bool Disband(entt::entity) override { return false; }
	[[nodiscard]] std::vector<ecs::systems::ScriptObjectPlace> Places() const override { return {}; }
	[[nodiscard]] uint32_t TimesFull() const override { return 0; }
	void ClearForNewLand() override {}
};

constexpr uint32_t k_InCreatureHand = 76;

/// A creature, a person that it held and an animal that it eats
class ScriptInCreatureHand: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto& registry = Locator::entitiesRegistry::emplace();
		Locator::scriptObjects::emplace<InHandPassThroughScriptObjects>();
		Locator::vm::emplace();
		Locator::vm::value().Initialise(&_api.GetFunctionsTable(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
		// Object 0 of a script is no object. Thus the first entity of the registry is not for the test.
		[[maybe_unused]] const auto none = registry.Create();
		_creature = registry.Create();
		registry.Assign<ecs::components::Creature>(_creature);
		_person = registry.Create();
		_animal = registry.Create();
	}

	void TearDown() override
	{
		Locator::vm::reset();
		Locator::scriptObjects::reset();
		Locator::entitiesRegistry::reset();
	}

	void Act(CreatureObjectAction action) const
	{
		Locator::entitiesRegistry::value().AssignOrReplace<CreatureObjectAction>(_creature, std::move(action));
	}

	void Hold(entt::entity thing) const
	{
		Locator::entitiesRegistry::value().AssignOrReplace<CreatureHeldObject>(_creature, CreatureHeldObject {.object = thing});
	}

	[[nodiscard]] bool InHand(entt::entity thing) const
	{
		std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> results;
		const std::vector<lhvm::NativeArgument> arguments {
		    std::pair(lhvm::VMValue(static_cast<uint32_t>(thing)), lhvm::DataType::Object),
		    std::pair(lhvm::VMValue(static_cast<uint32_t>(_creature)), lhvm::DataType::Object)};
		EXPECT_TRUE(Locator::vm::value().CallNative(k_InCreatureHand, arguments, results));
		EXPECT_EQ(results.size(), 1u);
		return !results.empty() && results.front().first.uintVal != 0;
	}

	[[nodiscard]] std::vector<entt::entity> UsedUp() const
	{
		return ecs::creature_carried::UsedUpByEating(Locator::entitiesRegistry::value(), _creature);
	}

	chlapi::CHLApi _api;
	entt::entity _creature {entt::null};
	entt::entity _person {entt::null};
	entt::entity _animal {entt::null};
};

// The creature holds the person and eats the animal. At the bite the person leaves the hand. From then, only the animal
// is in the hand for the scripts, until the creature swallows it.
TEST_F(ScriptInCreatureHand, APersonLostAtAnotherMealIsNotInTheHand)
{
	Hold(_person);
	Act({.kind = Kind::Eat, .target = _person, .swallowed = _animal});
	EXPECT_TRUE(InHand(_person));
	EXPECT_TRUE(InHand(_animal));

	Locator::entitiesRegistry::value().Remove<CreatureHeldObject>(_creature);
	EXPECT_FALSE(InHand(_person));
	EXPECT_TRUE(InHand(_animal));
}

// The action stays on the creature after its end. The scripts see nothing in the hand then.
TEST_F(ScriptInCreatureHand, AnEatThatEndedHasNothingInTheHand)
{
	for (const auto status : {Status::Done, Status::Failed})
	{
		Act({.kind = Kind::Eat, .status = status, .target = _person});
		EXPECT_FALSE(InHand(_person));
		Act({.kind = Kind::Eat, .status = status, .target = _person, .swallowed = _animal});
		EXPECT_FALSE(InHand(_person));
		EXPECT_FALSE(InHand(_animal));
	}
}

TEST_F(ScriptInCreatureHand, TheMealIsInTheHandUntilTheEatEnds)
{
	Act({.kind = Kind::Eat, .target = _animal});
	EXPECT_TRUE(InHand(_animal));
	EXPECT_FALSE(InHand(_person));
	Act({.kind = Kind::Eat, .status = Status::Contact, .target = _animal});
	EXPECT_TRUE(InHand(_animal));
}

TEST_F(ScriptInCreatureHand, AnEatWithNoThingGivenOrAStoppedPlanNamesNoMeal)
{
	Act({.kind = Kind::Eat, .target = _animal, .swallows = false});
	EXPECT_FALSE(InHand(_animal));
	Act({.kind = Kind::Eat, .target = _animal, .planStopped = true});
	EXPECT_FALSE(InHand(_animal));
}

TEST_F(ScriptInCreatureHand, OtherActionsNameNoMeal)
{
	Act({.kind = Kind::PickUp, .target = _animal});
	EXPECT_FALSE(InHand(_animal));
	EXPECT_TRUE(UsedUp().empty());
}

// A creature does not lose a thing that it swallowed. Before the swallow, a removal of that thing is a loss.
TEST_F(ScriptInCreatureHand, TheOtherMealIsUsedUpAfterTheSwallow)
{
	Act({.kind = Kind::Eat, .target = _person, .swallowed = _animal});
	EXPECT_EQ(UsedUp(), std::vector {_person});
	Act({.kind = Kind::Eat, .status = Status::Done, .target = _person, .swallowed = _animal});
	EXPECT_EQ(UsedUp(), (std::vector {_person, _animal}));
}
} // namespace
