/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <iterator>
#include <memory>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include <LHVM.h>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "CHLApi.h"
#include "Creature/CreatureSpells.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureHeldScale.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/DumbCreature.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Transform.h"
#include "ECS/PhysicsEntry.h"
#include "ECS/Registry.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"
#include "Locator.h"
#include "Physics/Body.h"
#include "ScriptHeaders/ScriptEnums.h"
#include "ScriptHeaders/ScriptPropertyNumbers.h"

namespace property_numbers = openblack::script::property_numbers;
namespace creature_spells = openblack::creature_spells;
using openblack::edition::Edition;
using openblack::script::ObjectPropertyType;

TEST(ScriptPropertyNumbers, EachEditionHasItsOwnTable)
{
	EXPECT_EQ(property_numbers::TableOf(Edition::Base), property_numbers::k_BaseTable);
	EXPECT_EQ(property_numbers::TableOf(Edition::CreatureIsle), property_numbers::k_IsleTable);
}

TEST(ScriptPropertyNumbers, TheBaseGameNumbersFromHealthToTheVortex)
{
	const auto& table = property_numbers::k_BaseTable;
	EXPECT_EQ(property_numbers::PropertyOf(table, 0), std::nullopt);
	EXPECT_EQ(property_numbers::PropertyOf(table, -1), std::nullopt);
	// Each number of the base game is the property of the same value
	for (int32_t number = 1; number <= static_cast<int32_t>(ObjectPropertyType::CreatureCanGoThroughVortex); ++number)
	{
		EXPECT_EQ(property_numbers::PropertyOf(table, number), static_cast<ObjectPropertyType>(number)) << number;
	}
	EXPECT_EQ(property_numbers::PropertyOf(table, 9), ObjectPropertyType::InHand);
	EXPECT_EQ(property_numbers::PropertyOf(table, 21), ObjectPropertyType::Player);
	EXPECT_EQ(property_numbers::PropertyOf(table, 35), ObjectPropertyType::CreatureMaxSize);
	EXPECT_EQ(property_numbers::PropertyOf(table, 36), ObjectPropertyType::CreatureCanGoThroughVortex);
	// The base game stops at the vortex
	EXPECT_EQ(property_numbers::PropertyOf(table, 37), std::nullopt);
	EXPECT_EQ(property_numbers::NumberOf(table, ObjectPropertyType::ActualHeight), std::nullopt);
	EXPECT_EQ(property_numbers::NumberOf(table, ObjectPropertyType::CreatureFightPower), std::nullopt);
}

TEST(ScriptPropertyNumbers, CreatureIsleAddsFiveProperties)
{
	const auto& table = property_numbers::k_IsleTable;
	EXPECT_EQ(property_numbers::PropertyOf(table, 0), std::nullopt);
	// The numbers up to 9 are the same as in the base game
	for (int32_t number = 1; number <= 9; ++number)
	{
		EXPECT_EQ(property_numbers::PropertyOf(table, number), static_cast<ObjectPropertyType>(number)) << number;
	}
	EXPECT_EQ(property_numbers::PropertyOf(table, 10), ObjectPropertyType::InHandAny);
	EXPECT_EQ(property_numbers::PropertyOf(table, 11), ObjectPropertyType::InHandGrabType);
	EXPECT_EQ(property_numbers::PropertyOf(table, 12), ObjectPropertyType::Speed);
	EXPECT_EQ(property_numbers::PropertyOf(table, 17), ObjectPropertyType::Age);
	EXPECT_EQ(property_numbers::PropertyOf(table, 19), ObjectPropertyType::Alignment);
	EXPECT_EQ(property_numbers::PropertyOf(table, 20), ObjectPropertyType::ActualHeight);
	EXPECT_EQ(property_numbers::PropertyOf(table, 21), ObjectPropertyType::Height);
	EXPECT_EQ(property_numbers::PropertyOf(table, 23), ObjectPropertyType::Player);
	EXPECT_EQ(property_numbers::PropertyOf(table, 26), ObjectPropertyType::YPos);
	EXPECT_EQ(property_numbers::PropertyOf(table, 27), ObjectPropertyType::ZPos);
	EXPECT_EQ(property_numbers::PropertyOf(table, 28), ObjectPropertyType::Radius);
	EXPECT_EQ(property_numbers::PropertyOf(table, 29), ObjectPropertyType::Density);
	EXPECT_EQ(property_numbers::PropertyOf(table, 30), ObjectPropertyType::CreatureWarmth);
	EXPECT_EQ(property_numbers::PropertyOf(table, 32), ObjectPropertyType::CreatureEnergy);
	EXPECT_EQ(property_numbers::PropertyOf(table, 35), ObjectPropertyType::CreatureExhaustion);
	EXPECT_EQ(property_numbers::PropertyOf(table, 37), ObjectPropertyType::CreatureFightHealth);
	EXPECT_EQ(property_numbers::PropertyOf(table, 40), ObjectPropertyType::CreatureCanGoThroughVortex);
	EXPECT_EQ(property_numbers::PropertyOf(table, 41), ObjectPropertyType::CreatureFightPower);
	EXPECT_EQ(property_numbers::PropertyOf(table, 42), std::nullopt);
}

TEST(ScriptPropertyNumbers, EachPropertyOfCreatureIsleHasOneNumber)
{
	const auto& table = property_numbers::k_IsleTable;
	for (int32_t number = 1; number <= 41; ++number)
	{
		const auto property = property_numbers::PropertyOf(table, number);
		ASSERT_TRUE(property.has_value()) << number;
		EXPECT_EQ(property_numbers::NumberOf(table, *property), number);
	}
}

TEST(ScriptPropertyNumbers, TheActualSizeIsTheSizeNowWithNoSpell)
{
	creature_spells::Spells spells;
	EXPECT_EQ(creature_spells::ActualSize(spells, 0.23f), 0.23f);
	float now = 0.23f;
	creature_spells::SetActualSize(spells, now, 1.0f);
	EXPECT_EQ(now, 1.0f);
}

TEST(ScriptPropertyNumbers, AStartedSizeSpellKeepsTheActualSize)
{
	creature_spells::Spells spells;
	spells[creature_spells::Spell::Small] = {.phase = creature_spells::Phase::Holding, .before = 1.2f};
	EXPECT_EQ(creature_spells::ActualSize(spells, 0.4f), 1.2f);
	float now = 0.4f;
	creature_spells::SetActualSize(spells, now, 2.0f);
	EXPECT_EQ(now, 0.4f);
	EXPECT_EQ(spells[creature_spells::Spell::Small].before, 2.0f);
	// Big comes before small
	spells[creature_spells::Spell::Big] = {.phase = creature_spells::Phase::Starting, .before = 0.9f};
	EXPECT_EQ(creature_spells::ActualSize(spells, 0.4f), 0.9f);
}

TEST(ScriptPropertyNumbers, ASizeSpellThatWaitsKeepsNoSize)
{
	creature_spells::Spells spells;
	spells[creature_spells::Spell::Big] = {.phase = creature_spells::Phase::Waiting, .before = 0.0f};
	EXPECT_EQ(creature_spells::ActualSize(spells, 0.6f), 0.6f);
	float now = 0.6f;
	creature_spells::SetActualSize(spells, now, 1.5f);
	EXPECT_EQ(now, 1.5f);
	EXPECT_EQ(spells[creature_spells::Spell::Big].before, 0.0f);
}

namespace
{
using namespace openblack;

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

/// Keeps each call that takes a thing out of the physics, and takes the thing out as the physics does
class RemoveRecordingDynamics final: public ecs::systems::DynamicsSystemInterface
{
public:
	struct Removal
	{
		entt::entity object;
		bool insert;
		bool endPhysics;
	};

	entt::entity RemoveObject(entt::entity object, bool insert, bool endPhysics) override
	{
		removals.push_back({.object = object, .insert = insert, .endPhysics = endPhysics});
		Locator::entitiesRegistry::value().Remove<ecs::components::InPhysics>(object);
		return object;
	}

	[[nodiscard]] ecs::PhysicsEntry* Find(entt::entity object) override { return object == entry.entity ? &entry : nullptr; }

	std::vector<Removal> removals;
	/// The one thing with a body
	ecs::PhysicsEntry entry;
};

using Results = std::vector<std::pair<lhvm::VMValue, lhvm::DataType>>;

/// The property natives of Creature Isle, with the numbers that its scripts use
class IslePropertyNatives: public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (spdlog::get("scripting") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("scripting");
		}
		Locator::entitiesRegistry::emplace();
		Locator::scriptObjects::emplace<PassThroughScriptObjects>();
		Locator::dynamicsSystem::emplace<RemoveRecordingDynamics>();
		Locator::chlapi::emplace(edition::Edition::CreatureIsle);
		Locator::vm::emplace();
		Locator::vm::value().Initialise(&Locator::chlapi::value().GetFunctionsTable(), nullptr, nullptr, nullptr, nullptr,
		                                nullptr, nullptr);
		// A script's object 0 is none, so nothing the scripts are given is the registry's first entity
		[[maybe_unused]] const auto none = Locator::entitiesRegistry::value().Create();
	}

	void TearDown() override
	{
		Locator::vm::reset();
		Locator::chlapi::reset();
		Locator::dynamicsSystem::reset();
		Locator::scriptObjects::reset();
		Locator::entitiesRegistry::reset();
	}

	[[nodiscard]] static uint32_t Native(std::string_view name)
	{
		const auto& table = Locator::chlapi::value().GetFunctionsTable();
		const auto found = std::ranges::find_if(table, [name](const auto& function) { return function.name == name; });
		return static_cast<uint32_t>(std::distance(table.begin(), found));
	}

	static Results Call(std::string_view name, const std::vector<lhvm::NativeArgument>& arguments)
	{
		Results results;
		EXPECT_TRUE(Locator::vm::value().CallNative(Native(name), arguments, results)) << name;
		return results;
	}

	[[nodiscard]] static float GetProperty(int32_t number, entt::entity object)
	{
		const auto results = Call("GET_PROPERTY", {Int(number), Object(object)});
		EXPECT_EQ(results.size(), 1u);
		return results.empty() ? -1.0f : results.front().first.floatVal;
	}

	static void SetProperty(int32_t number, entt::entity object, float value)
	{
		Call("SET_PROPERTY", {Int(number), Object(object), Float(value)});
	}

	static lhvm::NativeArgument Object(entt::entity object)
	{
		return std::pair(lhvm::VMValue(static_cast<uint32_t>(object)), lhvm::DataType::Object);
	}
	static lhvm::NativeArgument Float(float value) { return std::pair(lhvm::VMValue(value), lhvm::DataType::Float); }
	static lhvm::NativeArgument Int(int32_t value) { return std::pair(lhvm::VMValue(value), lhvm::DataType::Int); }

	static entt::entity MakeCreature(float size)
	{
		auto& registry = Locator::entitiesRegistry::value();
		const auto creature = registry.Create();
		registry.Assign<ecs::components::Creature>(creature, ecs::components::Creature {.size = size});
		return creature;
	}
};

constexpr int32_t k_IsleHealth = 1;
constexpr int32_t k_IsleScale = 8;
constexpr int32_t k_IsleActualHeight = 20;
constexpr int32_t k_IsleHeight = 21;
constexpr int32_t k_IsleXPosition = 25;
constexpr int32_t k_IsleYPosition = 26;
constexpr int32_t k_IsleZPosition = 27;
constexpr int32_t k_IsleCanGoThroughVortex = 40;
} // namespace

// The start of the story of Creature Isle gives the ape the size 1
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, TheActualHeightOfACreatureIsItsSize)
{
	const auto ape = MakeCreature(0.23f);
	EXPECT_FLOAT_EQ(GetProperty(k_IsleActualHeight, ape), 0.23f);
	SetProperty(k_IsleActualHeight, ape, 1.0f);
	EXPECT_FLOAT_EQ(Locator::entitiesRegistry::value().Get<ecs::components::Creature>(ape).size, 1.0f);
	EXPECT_FLOAT_EQ(GetProperty(k_IsleActualHeight, ape), 1.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, AStartedSizeSpellKeepsTheActualHeight)
{
	const auto ape = MakeCreature(0.5f);
	auto& registry = Locator::entitiesRegistry::value();
	auto& spells = registry.Assign<ecs::components::CreatureSpells>(ape);
	spells.spells[creature_spells::Spell::Big] = {.phase = creature_spells::Phase::Holding, .before = 0.5f};
	registry.Get<ecs::components::Creature>(ape).size = 1.8f;
	EXPECT_FLOAT_EQ(GetProperty(k_IsleActualHeight, ape), 0.5f);
	SetProperty(k_IsleActualHeight, ape, 1.0f);
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::Creature>(ape).size, 1.8f);
	EXPECT_FLOAT_EQ(spells.spells[creature_spells::Spell::Big].before, 1.0f);
}

// In Creature Isle, a script that sets the scale of a creature holds the creature at that scale. The body shows the
// scale, the own size stays, and a height does not change the creature.
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, AScaleHoldsTheCreatureAtThatScale)
{
	const auto ape = MakeCreature(1.0f);
	auto& registry = Locator::entitiesRegistry::value();
	SetProperty(k_IsleScale, ape, 0.6f);
	const auto& body = registry.Get<ecs::components::Creature>(ape);
	ASSERT_TRUE(registry.AllOf<ecs::components::CreatureHeldScale>(ape));
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::CreatureHeldScale>(ape).scale, 0.6f);
	EXPECT_FLOAT_EQ(body.size, 1.0f);
	EXPECT_FLOAT_EQ(ecs::components::ShownSize(body), 0.6f);
	EXPECT_FLOAT_EQ(GetProperty(k_IsleScale, ape), 0.6f);
	SetProperty(k_IsleHeight, ape, 30.0f);
	EXPECT_FLOAT_EQ(body.size, 1.0f);
	EXPECT_FLOAT_EQ(ecs::components::ShownSize(body), 0.6f);
	// A scale of 0 holds nothing, and the creature takes it as a height
	SetProperty(k_IsleScale, ape, 0.0f);
	EXPECT_FALSE(registry.AllOf<ecs::components::CreatureHeldScale>(ape));
	EXPECT_FLOAT_EQ(body.size, 0.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, TheScriptsUseTheNumbersOfCreatureIsle)
{
	const auto ape = MakeCreature(1.0f);
	auto& registry = Locator::entitiesRegistry::value();
	// 40 is the vortex in Creature Isle, where the base game has no property
	SetProperty(k_IsleCanGoThroughVortex, ape, 1.0f);
	EXPECT_TRUE(registry.Get<ecs::components::Creature>(ape).mayGoThroughVortex);
	EXPECT_FLOAT_EQ(GetProperty(k_IsleCanGoThroughVortex, ape), 1.0f);
	// A number out of the range gives 0
	EXPECT_FLOAT_EQ(GetProperty(42, ape), 0.0f);
}

// The boat of the missionaries' trial keeps its motion in the x and z of a mark
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, AMarkGoesToTheXAndZThatAScriptSets)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto mark = registry.Create();
	registry.Assign<ecs::components::Transform>(
	    mark, ecs::components::Transform {.position = glm::vec3(0.0f), .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)});
	SetProperty(k_IsleXPosition, mark, -0.05f);
	SetProperty(k_IsleZPosition, mark, 0.75f);
	EXPECT_NEAR(GetProperty(k_IsleXPosition, mark), -0.05f, 1e-3f);
	EXPECT_NEAR(GetProperty(k_IsleZPosition, mark), 0.75f, 1e-3f);
	const auto& at = registry.Get<ecs::components::Transform>(mark).position;
	EXPECT_NEAR(at.x, -0.05f, 1e-3f);
	EXPECT_NEAR(at.z, 0.75f, 1e-3f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, AnObjectOfTheWorldStaysDrawnWhereItIs)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto creature = MakeCreature(1.0f);
	registry.Assign<ecs::components::Transform>(
	    creature,
	    ecs::components::Transform {.position = {100.0f, 0.0f, 200.0f}, .rotation = glm::mat3(1.0f), .scale = glm::vec3(1.0f)});
	registry.Assign<ecs::components::Mesh>(creature, ecs::components::Mesh {});
	SetProperty(k_IsleXPosition, creature, 150.0f);
	EXPECT_NEAR(GetProperty(k_IsleXPosition, creature), 150.0f, 1e-3f);
	EXPECT_NEAR(GetProperty(k_IsleZPosition, creature), 200.0f, 1e-3f);
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::Transform>(creature).position.x, 100.0f);
}

// In Creature Isle, the health of a building that is not built is how much of it is built
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, TheHealthOfABuildingThatIsNotBuiltIsHowMuchOfItIsBuilt)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto abode = registry.Create();
	registry.Assign<ecs::components::Abode>(abode, ecs::components::Abode {});
	registry.Assign<ecs::components::BuildProgress>(abode, ecs::components::BuildProgress {.built = 0.3f});
	EXPECT_FLOAT_EQ(GetProperty(k_IsleHealth, abode), 0.3f);
	SetProperty(k_IsleHealth, abode, 0.6f);
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::BuildProgress>(abode).built, 0.6f);
	EXPECT_FLOAT_EQ(GetProperty(k_IsleHealth, abode), 0.6f);
	// A set below none builds none of it
	SetProperty(k_IsleHealth, abode, -1.0f);
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::BuildProgress>(abode).built, 0.0f);
}

TEST(ScriptPropertyNumbers, OnlyCreatureIsleEndsTheFlightOfAThingThatGetsAHeight)
{
	EXPECT_FALSE(property_numbers::k_BaseTable.yPositionEndsFlight);
	EXPECT_TRUE(property_numbers::k_IsleTable.yPositionEndsFlight);
	EXPECT_FALSE(property_numbers::k_BaseTable.flyingSetLands);
	EXPECT_TRUE(property_numbers::k_IsleTable.flyingSetLands);
	EXPECT_FALSE(property_numbers::k_BaseTable.scaleHoldsCreature);
	EXPECT_TRUE(property_numbers::k_IsleTable.scaleHoldsCreature);
	EXPECT_FALSE(property_numbers::k_BaseTable.healthOfUnbuiltIsBuilt);
	EXPECT_TRUE(property_numbers::k_IsleTable.healthOfUnbuiltIsBuilt);
	EXPECT_FALSE(property_numbers::k_BaseTable.yPositionFromFlight);
	EXPECT_TRUE(property_numbers::k_IsleTable.yPositionFromFlight);
}

// The intro of Creature Isle throws a missionary from the ark, then gives him the height 0 before it moves him
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, AHeightTakesAFlyingThingOutOfThePhysics)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto thing = registry.Create();
	registry.Assign<ecs::components::Transform>(thing, ecs::components::Transform {.position = {678.0f, 9.0f, 1044.0f},
	                                                                               .rotation = glm::mat3(1.0f),
	                                                                               .scale = glm::vec3(1.0f)});
	registry.Assign<ecs::components::InPhysics>(thing);
	SetProperty(k_IsleYPosition, thing, 0.0f);
	const auto& removals = dynamic_cast<RemoveRecordingDynamics&>(Locator::dynamicsSystem::value()).removals;
	ASSERT_EQ(removals.size(), 1u);
	EXPECT_EQ(removals.front().object, thing);
	EXPECT_TRUE(removals.front().insert);
	EXPECT_TRUE(removals.front().endPhysics);
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::Transform>(thing).position.y, 0.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, AHeightLeavesAThingOnTheLandWhereItIs)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto thing = registry.Create();
	registry.Assign<ecs::components::Transform>(thing, ecs::components::Transform {.position = {678.0f, 9.0f, 1044.0f},
	                                                                               .rotation = glm::mat3(1.0f),
	                                                                               .scale = glm::vec3(1.0f)});
	SetProperty(k_IsleYPosition, thing, 2.0f);
	EXPECT_TRUE(dynamic_cast<RemoveRecordingDynamics&>(Locator::dynamicsSystem::value()).removals.empty());
	EXPECT_FLOAT_EQ(registry.Get<ecs::components::Transform>(thing).position.y, 2.0f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, TheHeightOfAFlyingThingIsTheHeightOfItsBody)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto thing = registry.Create();
	registry.Assign<ecs::components::Transform>(thing, ecs::components::Transform {.position = {678.0f, 9.0f, 1044.0f},
	                                                                               .rotation = glm::mat3(1.0f),
	                                                                               .scale = glm::vec3(1.0f)});
	auto& entry = dynamic_cast<RemoveRecordingDynamics&>(Locator::dynamicsSystem::value()).entry;
	entry.entity = thing;
	entry.body = std::make_unique<physics::Body>(physics::BodySetup {}, physics::Shape {});
	entry.body->SetPoseDirect(glm::mat3(1.0f), {678.0f, 12.5f, 1044.0f});
	// Out of flight, it gives its own height
	EXPECT_FLOAT_EQ(GetProperty(k_IsleYPosition, thing), 9.0f);
	registry.Assign<ecs::components::InPhysics>(thing);
	EXPECT_FLOAT_EQ(GetProperty(k_IsleYPosition, thing), 12.5f);
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(IslePropertyNatives, TheTypeTestAcceptsTheTypesOfCreatureIsle)
{
	const auto creature = MakeCreature(1.0f);
	Locator::entitiesRegistry::value().Assign<ecs::components::DumbCreature>(creature);
	const auto isOfType = [creature](int32_t type) {
		const auto results = Call("IS_OF_TYPE", {Object(creature), Int(type), Int(5000)});
		return !results.empty() && results.front().first.floatVal != 0.0f;
	};
	EXPECT_TRUE(isOfType(static_cast<int32_t>(script::ObjectType::DumbCreature)));
	EXPECT_FALSE(isOfType(static_cast<int32_t>(script::ObjectType::Creature)));
	EXPECT_FALSE(isOfType(static_cast<int32_t>(script::ObjectType::Last)));
}
