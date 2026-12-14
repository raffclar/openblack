/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <vector>

#include <entt/entity/entity.hpp>
#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/AtHome.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/VillagerPose.h"
#include "ECS/Registry.h"
#include "ECS/ThingWrites.h"
#include "Graphics/InstanceWalk.h"

using openblack::ecs::Registry;
using openblack::ecs::ThingWrites;
using openblack::ecs::components::AtHome;
using openblack::ecs::components::Mesh;
using openblack::ecs::components::Pot;
using openblack::ecs::components::Transform;
using openblack::ecs::components::Tree;
using openblack::ecs::components::VillagerPose;
using openblack::graphics::instance_walk::Kind;
using openblack::graphics::instance_walk::Walk;

namespace
{

entt::entity Entity(uint32_t index, uint32_t version = 0)
{
	return entt::entt_traits<entt::entity>::construct(index, version);
}

constexpr auto k_Reader = ThingWrites::Reader::InstanceWalk;

struct Keys
{
	int registry {0};
	std::vector<entt::entity> list {Entity(3), Entity(5)};
	std::vector<entt::entity> parts {Entity(9)};

	[[nodiscard]] Walk::Key Of(uint64_t order) const
	{
		return {.registry = &registry, .order = order, .list = list, .parts = parts};
	}
};

void AddThing(Registry& registry, entt::entity entity)
{
	registry.Assign<Transform>(entity, glm::vec3(1.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<Mesh>(entity, 7u, static_cast<int8_t>(0), static_cast<int8_t>(1));
}

} // namespace

TEST(InstanceWalk, AStartedWalkKeepsTheVisitsInTheirOrderAndNotKnown)
{
	const Keys keys;
	Walk walk;
	EXPECT_FALSE(walk.For(keys.Of(1)));
	const std::vector visits {Entity(4), Entity(2), Entity(8)};
	walk.Start(keys.Of(1), visits);
	ASSERT_TRUE(walk.For(keys.Of(1)));
	ASSERT_EQ(walk.Entries().size(), 3u);
	for (size_t i = 0; i < visits.size(); ++i)
	{
		EXPECT_EQ(walk.Entries()[i].entity, visits[i]);
		EXPECT_EQ(walk.Entries()[i].kind, Kind::Unknown);
	}
}

TEST(InstanceWalk, AnotherKeyNeedsAnotherStart)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4)});
	EXPECT_FALSE(walk.For(keys.Of(2)));
	// The key of the same registry with another list or other parts
	auto key = keys.Of(1);
	const std::vector longerList {Entity(3), Entity(5), Entity(6)};
	key.list = longerList;
	EXPECT_FALSE(walk.For(key));
	key = keys.Of(1);
	key.parts = {};
	EXPECT_FALSE(walk.For(key));
	EXPECT_TRUE(walk.For(keys.Of(1)));
	const Keys otherRegistry;
	EXPECT_FALSE(walk.For(otherRegistry.Of(1)));
	walk.Forget();
	EXPECT_FALSE(walk.For(keys.Of(1)));
	EXPECT_TRUE(walk.Entries().empty());
}

TEST(InstanceWalk, AMarkMakesOnlyThatThingNotKnown)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4), Entity(2, 3), Entity(8)});
	for (auto& entry : walk.Entries())
	{
		entry.kind = Kind::Skipped;
	}
	// A mark has the number of the entity, with no version
	const std::vector<uint32_t> marks {2, 100};
	walk.Unknown(marks);
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Skipped);
	EXPECT_EQ(walk.Entries()[1].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[2].kind, Kind::Skipped);
	walk.AllUnknown();
	EXPECT_EQ(walk.CountOf(Kind::Unknown), 3u);
}

TEST(InstanceWalk, ASkippedThingThatTheTestAcceptsStaysSkipped)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4), Entity(2), Entity(8)});
	walk.Entries()[0].kind = Kind::Skipped;
	walk.Entries()[1].kind = Kind::Skipped;
	walk.SetGone(walk.Entries()[2], openblack::graphics::RigidList(11), glm::mat4(1.0f));
	const std::vector<uint32_t> marks {2, 4, 8};
	const auto gone = walk.Unknown(marks, [](entt::entity entity) { return entity == Entity(4); });
	EXPECT_EQ(gone, 1u);
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Skipped);
	EXPECT_EQ(walk.Entries()[1].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[2].kind, Kind::Unknown);
}

TEST(InstanceWalk, AFrameThatDrawsAllOfTheListMakesTheListedThingsNotKnown)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4), Entity(2)}, 5);
	walk.Entries()[0].kind = Kind::Skipped;
	walk.Entries()[0].listed = true;
	walk.Entries()[1].kind = Kind::Skipped;
	walk.NewEpoch(5);
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Skipped);
	walk.NewEpoch(6);
	EXPECT_EQ(walk.Epoch(), 6u);
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[1].kind, Kind::Skipped);
}

TEST(InstanceWalk, AThingTooFarOffKeepsItsSlot)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4), Entity(2)});
	auto& entry = walk.Entries()[1];
	const auto model = glm::mat4(2.0f);
	walk.SetGone(entry, openblack::graphics::RigidList(11), model);
	EXPECT_EQ(entry.kind, Kind::Gone);
	EXPECT_EQ(walk.SlotOf(entry).list.mesh, 11u);
	EXPECT_EQ(walk.SlotOf(entry).model, model);
	// A later visit that finds the thing again uses the same slot
	walk.SetGone(entry, openblack::graphics::RigidList(12), glm::mat4(3.0f));
	EXPECT_EQ(walk.SlotOf(entry).list.mesh, 12u);
	EXPECT_EQ(walk.CountOf(Kind::Gone), 1u);
}

TEST(InstanceWalk, AStartAfterAnotherForgetsTheOldVisits)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4), Entity(2)});
	walk.Start(keys.Of(2), std::vector {Entity(5)});
	const std::vector<uint32_t> marks {4};
	walk.Entries()[0].kind = Kind::Live;
	walk.Unknown(marks);
	ASSERT_EQ(walk.Entries().size(), 1u);
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Live);
}

TEST(InstanceWalk, ARestartKeepsWhatTheWalkFoundForTheThingsThatStay)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4), Entity(2), Entity(8), Entity(6)});
	walk.Entries()[0].kind = Kind::Skipped;
	walk.SetGone(walk.Entries()[1], openblack::graphics::RigidList(11), glm::mat4(2.0f));
	walk.Entries()[2].kind = Kind::Live;
	walk.SetGone(walk.Entries()[3], openblack::graphics::RigidList(12), glm::mat4(3.0f));
	// Thing 8 went, thing 7 came, and thing 6 has a new version: the entity number went to another thing
	const std::vector visits {Entity(7), Entity(6, 1), Entity(2), Entity(4)};
	walk.Restart(keys.Of(2), visits, [](entt::entity /*entity*/) { return false; });
	ASSERT_TRUE(walk.For(keys.Of(2)));
	ASSERT_EQ(walk.Entries().size(), 4u);
	for (size_t i = 0; i < visits.size(); ++i)
	{
		EXPECT_EQ(walk.Entries()[i].entity, visits[i]);
	}
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[1].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[2].kind, Kind::Gone);
	EXPECT_EQ(walk.SlotOf(walk.Entries()[2]).list.mesh, 11u);
	EXPECT_EQ(walk.SlotOf(walk.Entries()[2]).model, glm::mat4(2.0f));
	EXPECT_EQ(walk.Entries()[3].kind, Kind::Skipped);
	EXPECT_EQ(walk.CountOf(Kind::Gone), 1u);
	// The marks find the things at their new places
	const std::vector<uint32_t> marks {4};
	walk.Unknown(marks);
	EXPECT_EQ(walk.Entries()[3].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[2].kind, Kind::Gone);
}

TEST(InstanceWalk, ARestartWithAnotherListMakesTheThingsOfBothListsNotKnown)
{
	Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(3), Entity(5), Entity(6), Entity(7)});
	for (auto& entry : walk.Entries())
	{
		entry.kind = Kind::Skipped;
	}
	walk.Entries()[0].listed = true;
	// The same registry with another list
	keys.list = {Entity(3), Entity(6)};
	// The old list had thing 3, the new list has thing 6, thing 7 is in neither
	walk.Restart(keys.Of(1), std::vector {Entity(3), Entity(5), Entity(6), Entity(7)},
	             [](entt::entity entity) { return entity == Entity(3) || entity == Entity(6); });
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[1].kind, Kind::Skipped);
	EXPECT_EQ(walk.Entries()[2].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[3].kind, Kind::Skipped);
}

TEST(InstanceWalk, ARestartWithOtherPartsMakesThePartsOfBothNotKnown)
{
	Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(9), Entity(10), Entity(11)});
	for (auto& entry : walk.Entries())
	{
		entry.kind = Kind::Live;
	}
	keys.parts = {Entity(10)};
	walk.Restart(keys.Of(1), std::vector {Entity(9), Entity(10), Entity(11)}, [](entt::entity /*entity*/) { return false; });
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[1].kind, Kind::Unknown);
	EXPECT_EQ(walk.Entries()[2].kind, Kind::Live);
}

TEST(InstanceWalk, ARestartForAnotherRegistryForgetsTheOldVisits)
{
	const Keys keys;
	Walk walk;
	walk.Start(keys.Of(1), std::vector {Entity(4)});
	walk.Entries()[0].kind = Kind::Skipped;
	const Keys otherRegistry;
	walk.Restart(otherRegistry.Of(1), std::vector {Entity(4)}, [](entt::entity /*entity*/) { return false; });
	ASSERT_TRUE(walk.For(otherRegistry.Of(1)));
	EXPECT_EQ(walk.Entries()[0].kind, Kind::Unknown);
}

TEST(InstanceWalkRegistry, TheOrderChangesWhenAThingGainsOrLosesAModel)
{
	Registry registry;
	const auto thing = registry.Create();
	const auto start = registry.InstanceWalkOrderChanges();
	registry.Assign<Transform>(thing, glm::vec3(1.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	// A place on a thing with no model does not change the walk
	EXPECT_EQ(registry.InstanceWalkOrderChanges(), start);
	registry.Assign<Mesh>(thing, 7u, static_cast<int8_t>(0), static_cast<int8_t>(1));
	const auto withModel = registry.InstanceWalkOrderChanges();
	EXPECT_GT(withModel, start);
	registry.Assign<Tree>(thing);
	const auto asTree = registry.InstanceWalkOrderChanges();
	EXPECT_GT(asTree, withModel);
	registry.Remove<Tree>(thing);
	EXPECT_GT(registry.InstanceWalkOrderChanges(), asTree);
	const auto beforeDestroy = registry.InstanceWalkOrderChanges();
	registry.Destroy(thing);
	EXPECT_GT(registry.InstanceWalkOrderChanges(), beforeDestroy);
}

TEST(InstanceWalkRegistry, AThingThatGainsOrLosesAKindIsMarked)
{
	Registry registry;
	const auto thing = registry.Create();
	const auto other = registry.Create();
	AddThing(registry, thing);
	AddThing(registry, other);
	auto& marks = registry.InstanceWalkKindChanges();
	// The marks start at the first take
	EXPECT_FALSE(marks.Take(k_Reader).has_value());
	registry.Assign<Pot>(thing);
	auto taken = marks.Take(k_Reader);
	ASSERT_TRUE(taken.has_value());
	EXPECT_EQ(*taken, std::vector {static_cast<uint32_t>(entt::to_entity(thing))});
	registry.Remove<Pot>(thing);
	registry.Assign<VillagerPose>(other);
	registry.Assign<AtHome>(other);
	taken = marks.Take(k_Reader);
	ASSERT_TRUE(taken.has_value());
	EXPECT_EQ(*taken,
	          (std::vector {static_cast<uint32_t>(entt::to_entity(thing)), static_cast<uint32_t>(entt::to_entity(other))}));
	taken = marks.Take(k_Reader);
	ASSERT_TRUE(taken.has_value());
	EXPECT_TRUE(taken->empty());
}

TEST(InstanceWalkRegistry, AnEmptiedRegistryMarksAllThingsAndChangesTheOrder)
{
	Registry registry;
	AddThing(registry, registry.Create());
	auto& marks = registry.InstanceWalkKindChanges();
	static_cast<void>(marks.Take(k_Reader));
	static_cast<void>(registry.ThingChanges().Take(k_Reader));
	const auto order = registry.InstanceWalkOrderChanges();
	registry.Reset();
	EXPECT_GT(registry.InstanceWalkOrderChanges(), order);
	EXPECT_FALSE(marks.Take(k_Reader).has_value());
	EXPECT_FALSE(registry.ThingChanges().Take(k_Reader).has_value());
}

TEST(InstanceWalkRegistry, APlaceChangeMarksTheThingForTheWalk)
{
	Registry registry;
	const auto thing = registry.Create();
	AddThing(registry, thing);
	static_cast<void>(registry.ThingChanges().Take(k_Reader));
	static_cast<void>(registry.ThingChanges().Take(ThingWrites::Reader::LandShadowBake));
	registry.Get<Transform>(thing).position.x = 4.0f;
	// Each reader gets the mark, whichever takes first
	const auto other = registry.ThingChanges().Take(ThingWrites::Reader::LandShadowBake);
	const auto taken = registry.ThingChanges().Take(k_Reader);
	ASSERT_TRUE(other.has_value());
	ASSERT_TRUE(taken.has_value());
	EXPECT_EQ(*taken, std::vector {static_cast<uint32_t>(entt::to_entity(thing))});
	EXPECT_EQ(*other, *taken);
}
