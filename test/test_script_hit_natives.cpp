/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <string_view>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <gtest/gtest.h>

#include "CHLApi.h"
#include "ECS/Components/Die.h"
#include "ECS/Components/MagicShield.h"
#include "ECS/Components/StreetLantern.h"
#include "ECS/Components/VillageLight.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "Locator.h"

using namespace openblack;

namespace
{
/// Keeps only the thing last hit and what hit it, as the physics records them for the scripts
class FakeHitDynamics final: public ecs::systems::DynamicsSystemInterface
{
public:
	void RecordHit(entt::entity hit, entt::entity hitter) override
	{
		_hit = hit;
		_hitter = hitter;
	}
	[[nodiscard]] entt::entity GetHitObject() const override { return _hit; }
	[[nodiscard]] entt::entity GetObjectWhichHit() const override { return _hitter; }
	[[nodiscard]] entt::entity GetLastObjectWhichHitLand() const override { return _landed; }
	void ClearHitLandObject() override { _landed = entt::null; }
	/// A body of the thing touched the land in a step
	void Land(entt::entity thing) { _landed = thing; }

private:
	entt::entity _hit {entt::null};
	entt::entity _hitter {entt::null};
	entt::entity _landed {entt::null};
};

/// Every object a script names is itself, as the scripts' table gives back what it holds
class PassThroughScriptObjects final: public ecs::systems::ScriptObjectsSystemInterface
{
public:
	bool Register(entt::entity, bool) override { return true; }
	void EnterNative(bool) override {}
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

class ScriptHitNatives: public ::testing::Test
{
protected:
	ScriptHitNatives() = default;
	explicit ScriptHitNatives(edition::Edition edition)
	    : _api(edition)
	{
	}

	void SetUp() override
	{
		Locator::entitiesRegistry::emplace();
		Locator::dynamicsSystem::emplace<FakeHitDynamics>();
		Locator::scriptObjects::emplace<PassThroughScriptObjects>();
		Locator::vm::emplace();
		Locator::vm::value().Initialise(&_api.GetFunctionsTable(), nullptr, nullptr, nullptr, nullptr, nullptr, nullptr);
	}

	void TearDown() override
	{
		Locator::vm::reset();
		Locator::scriptObjects::reset();
		Locator::dynamicsSystem::reset();
		Locator::entitiesRegistry::reset();
	}

	/// The native's number in the scripts' table
	[[nodiscard]] uint32_t Native(std::string_view name)
	{
		const auto& table = _api.GetFunctionsTable();
		const auto found = std::ranges::find_if(table, [name](const auto& function) { return function.name == name; });
		return static_cast<uint32_t>(std::distance(table.begin(), found));
	}

	/// Asks a script's question of an object: whether it is the thing hit
	[[nodiscard]] bool IsHit(entt::entity object)
	{
		const std::vector<lhvm::NativeArgument> arguments {
		    std::pair(lhvm::VMValue(static_cast<uint32_t>(object)), lhvm::DataType::Object)};
		std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> results;
		EXPECT_TRUE(Locator::vm::value().CallNative(Native("GAME_THING_HIT"), arguments, results));
		EXPECT_EQ(results.size(), 1u);
		return !results.empty() && results.front().first.floatVal != 0.0f;
	}

	void ClearHit()
	{
		std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> results;
		EXPECT_TRUE(Locator::vm::value().CallNative(Native("CLEAR_HIT_OBJECT"), {}, results));
	}

	/// Calls a native that takes nothing, and gives its results
	[[nodiscard]] std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> Call(std::string_view name)
	{
		std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> results;
		EXPECT_TRUE(Locator::vm::value().CallNative(Native(name), {}, results));
		return results;
	}

	chlapi::CHLApi _api;
};

/// The same natives in the table of Creature Isle
class IsleHitLandNatives: public ScriptHitNatives
{
protected:
	IsleHitLandNatives()
	    : ScriptHitNatives(edition::Edition::CreatureIsle)
	{
	}
};
} // namespace

// The creature gates: a script asks every turn whether the gates were hit, so the advisor can say battering them won't
// work. Only the thing the physics last saw hit counts, until a script clears it
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(ScriptHitNatives, AThingIsHitOnlyUntilAScriptClearsIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	// A script's object 0 is none, so nothing the scripts are given is the registry's first entity
	[[maybe_unused]] const auto none = registry.Create();
	const auto gates = registry.Create();
	const auto stone = registry.Create();
	EXPECT_FALSE(IsHit(gates));

	Locator::dynamicsSystem::value().RecordHit(gates, stone);
	EXPECT_TRUE(IsHit(gates));
	EXPECT_FALSE(IsHit(stone));
	// Asking doesn't clear it
	EXPECT_TRUE(IsHit(gates));

	ClearHit();
	EXPECT_FALSE(IsHit(gates));
}

// The shield challenge asks whether the shield miracle at the hut was hit. The physics sees only the dome of the
// miracle, so a hit on the dome is also a hit on the miracle
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(ScriptHitNatives, AHitOnTheDomeIsAHitOnItsShieldMiracle)
{
	auto& registry = Locator::entitiesRegistry::value();
	[[maybe_unused]] const auto none = registry.Create();
	const auto miracle = registry.Create();
	const auto otherMiracle = registry.Create();
	const auto dome = registry.Create();
	registry.Assign<ecs::components::MagicShield>(
	    dome, ecs::components::MagicShield {.kind = ecs::components::MagicShield::Kind::Physical, .spell = miracle});
	const auto rock = registry.Create();
	EXPECT_FALSE(IsHit(miracle));

	Locator::dynamicsSystem::value().RecordHit(dome, rock);
	EXPECT_TRUE(IsHit(dome));
	EXPECT_TRUE(IsHit(miracle));
	EXPECT_FALSE(IsHit(otherMiracle));
	EXPECT_FALSE(IsHit(rock));

	ClearHit();
	EXPECT_FALSE(IsHit(miracle));
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(ScriptHitNatives, TakeAndGiveWhatTheGameDoes)
{
	const auto& table = _api.GetFunctionsTable();
	ASSERT_LT(Native("GAME_THING_HIT"), table.size());
	EXPECT_EQ(Native("GAME_THING_HIT"), 194u);
	EXPECT_EQ(table[194].stackIn, 1);
	EXPECT_EQ(table[194].stackOut, 1u);
	EXPECT_EQ(Native("CLEAR_HIT_OBJECT"), 193u);
}

// In Creature Isle, the bowling trial waits until the marker that the player throws touches the land. The physics keeps
// only the last thing that touched the land, until a script clears it.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IsleHitLandNatives, TheLastThingOnTheLandStaysUntilAScriptClearsIt)
{
	auto& registry = Locator::entitiesRegistry::value();
	[[maybe_unused]] const auto none = registry.Create();
	const auto marker = registry.Create();
	auto& dynamics = static_cast<FakeHitDynamics&>(Locator::dynamicsSystem::value());

	auto results = Call("GET_LAST_OBJECT_WHICH_HIT_LAND");
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results.front().first.uintVal, 0u);

	dynamics.Land(marker);
	results = Call("GET_LAST_OBJECT_WHICH_HIT_LAND");
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results.front().first.uintVal, static_cast<uint32_t>(marker));
	EXPECT_EQ(results.front().second, lhvm::DataType::Object);

	EXPECT_TRUE(Call("CLEAR_HIT_LAND_OBJECT").empty());
	results = Call("GET_LAST_OBJECT_WHICH_HIT_LAND");
	ASSERT_EQ(results.size(), 1u);
	EXPECT_EQ(results.front().first.uintVal, 0u);
}

// In Creature Isle, the witch of the King of the Castle trial rolls with no check of the half turns
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IsleHitLandNatives, AScriptStopsTheRollCheckOfADie)
{
	auto& registry = Locator::entitiesRegistry::value();
	[[maybe_unused]] const auto none = registry.Create();
	const auto die = registry.Create();
	registry.Assign<ecs::components::Die>(die);

	const std::vector<lhvm::NativeArgument> arguments {
	    std::pair(lhvm::VMValue(0u), lhvm::DataType::Boolean),
	    std::pair(lhvm::VMValue(static_cast<uint32_t>(die)), lhvm::DataType::Object)};
	std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> results;
	EXPECT_TRUE(Locator::vm::value().CallNative(475, arguments, results));
	EXPECT_TRUE(results.empty());
	EXPECT_FALSE(registry.Get<ecs::components::Die>(die).rollCheck);
}

// In Creature Isle, a script lights the camp fires of the giants by day
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IsleHitLandNatives, AScriptMakesALanternBurnByDay)
{
	auto& registry = Locator::entitiesRegistry::value();
	[[maybe_unused]] const auto none = registry.Create();
	const auto lantern = registry.Create();
	registry.Assign<ecs::components::StreetLantern>(lantern, ecs::components::StreetLantern {.country = true});
	const auto other = registry.Create();
	registry.Assign<ecs::components::StreetLantern>(other, ecs::components::StreetLantern {.country = true});
	const auto light = registry.Create();
	registry.Assign<ecs::components::VillageLight>(light, ecs::components::VillageLight {.owner = lantern});
	const auto otherLight = registry.Create();
	registry.Assign<ecs::components::VillageLight>(otherLight, ecs::components::VillageLight {.owner = other});

	for (const bool active : {true, false})
	{
		const std::vector<lhvm::NativeArgument> arguments {
		    std::pair(lhvm::VMValue(active ? 1u : 0u), lhvm::DataType::Boolean),
		    std::pair(lhvm::VMValue(static_cast<uint32_t>(lantern)), lhvm::DataType::Object)};
		std::vector<std::pair<lhvm::VMValue, lhvm::DataType>> results;
		EXPECT_TRUE(Locator::vm::value().CallNative(248, arguments, results));
		EXPECT_EQ(registry.Get<ecs::components::VillageLight>(light).burnsByDay, active);
		EXPECT_FALSE(registry.Get<ecs::components::VillageLight>(otherLight).burnsByDay);
	}
}
