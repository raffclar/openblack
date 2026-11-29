/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include <cstdint>

#include <functional>
#include <memory>
#include <random>
#include <type_traits>
#include <vector>

#include <entt/entity/entity.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "ECS/Components/Abode.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/Ball.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/DeadTree.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/Field.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/Flowers.h"
#include "ECS/Components/Forest.h"
#include "ECS/Components/LandForest.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Mobile.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/Spell.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/TownDesireFlag.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/VillageTotem.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/Registry.h"
#include "ECS/Systems/Implementations/CreatureMindSystemDetail.h"
#include "ECS/Systems/Implementations/CreatureMindThingStores.h"
#include "ECS/WorldObjectInfo.h"
#include "ECS/WorldObjects.h"
#include "InfoConstants.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::components;
namespace mind_detail = openblack::ecs::systems::mind_detail;

namespace
{
/// A registry and the game's tables, in the locator, for the rules that read them
class CreatureThingStores: public ::testing::Test
{
protected:
	void SetUp() override
	{
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
			_madeLogger = true;
		}
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		_info = std::make_unique<InfoConstants>();
		// Some rows let a creature act on their things, so that the answers are not all the same
		_info->citadelHeart.canCreatureInteractWithMe = 1;
		_info->prayerSite.canCreatureInteractWithMe = 1;
		_info->ball.canCreatureInteractWithMe = 1;
		_info->tree.at(1).canCreatureInteractWithMe = 1;
		_info->feature.at(0).canCreatureInteractWithMe = 1;
		Locator::infoConstants::emplace(*_info);
	}
	void TearDown() override
	{
		Locator::infoConstants::reset();
		Locator::entitiesRegistry::reset();
		if (_madeLogger)
		{
			spdlog::drop("game");
		}
	}

	std::unique_ptr<InfoConstants> _info;
	bool _madeLogger {false};
};

/// Ways to give a thing one component
using Adder = std::function<void(ecs::Registry&, entt::entity)>;

template <typename Component>
Adder Add(Component component = {})
{
	return [component](ecs::Registry& registry, entt::entity thing) {
		// A component with no values takes no value. Two adders can give the same component (the two trees), so the
		// second one replaces the first.
		if constexpr (std::is_empty_v<Component>)
		{
			registry.AssignOrReplace<Component>(thing);
		}
		else
		{
			registry.AssignOrReplace<Component>(thing, component);
		}
	};
}

std::vector<Adder> Adders()
{
	return {
	    Add<Villager>(),
	    Add<Creature>(),
	    [](ecs::Registry& registry, entt::entity thing) { registry.Assign<Animal>(thing).type = AnimalInfo::Cow; },
	    Add<Tree>(Tree {.type = static_cast<TreeInfo>(1)}),
	    Add<Tree>(),
	    Add<DeadTree>(),
	    Add<Abode>(),
	    Add<SpellDispenser>(),
	    Add<Mesh>(),
	    Add<BigForest>(),
	    Add<AnimatedStatic>(),
	    Add<Feature>(),
	    Add<Pot>(),
	    Add<MobileStatic>(),
	    Add<MobileObject>(),
	    Add<Ball>(),
	    Add<Scaffold>(),
	    Add<Temple>(),
	    Add<WorshipSite>(),
	    Add<Town>(),
	    Add<Flock>(),
	    Add<ForestTurns>(),
	    Add<Field>(),
	    Add<VillageTotem>(),
	    Add<TownDesireFlag>(),
	    Add<Flowers>(),
	    Add<Rock>(),
	    Add<FishFarm>(),
	    Add<Spell>(),
	};
}
} // namespace

// The stores of a walk give the same table row and the same answer to whether a creature can act on a thing as the
// registry, for things with one, two or three of the components that the answers read
TEST_F(CreatureThingStores, TheStoresGiveTheSameAnswersAsTheRegistry)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto adders = Adders();
	std::vector<entt::entity> things;
	const auto make = [&](std::initializer_list<size_t> parts) {
		const auto thing = registry.Create();
		registry.Assign<Transform>(thing);
		for (const auto part : parts)
		{
			adders.at(part)(registry, thing);
		}
		things.push_back(thing);
	};
	make({});
	for (size_t a = 0; a < adders.size(); ++a)
	{
		make({a});
		for (size_t b = a + 1; b < adders.size(); ++b)
		{
			make({a, b});
		}
	}
	std::mt19937 random(5);
	for (int i = 0; i < 500; ++i)
	{
		const auto a = random() % adders.size();
		const auto b = (a + 1 + random() % (adders.size() - 1)) % adders.size();
		auto c = random() % adders.size();
		if (c == a || c == b)
		{
			c = (std::max(a, b) + 1) % adders.size();
		}
		if (c == a || c == b)
		{
			continue;
		}
		make({a, b, c});
	}
	const mind_detail::ThingStores stores(registry);
	for (const auto thing : things)
	{
		EXPECT_EQ(ecs::world_objects::InfoOf(stores.Info(), thing), ecs::world_objects::InfoOf(thing));
		EXPECT_EQ(mind_detail::LetsCreatureAct(registry, stores, thing), mind_detail::LetsCreatureAct(registry, thing));
	}
}

// A store that no thing ever had gives no component, as the registry does
TEST_F(CreatureThingStores, AStoreThatIsNotThereHasNoComponent)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto thing = registry.Create();
	const mind_detail::ThingStores stores(registry);
	EXPECT_FALSE((stores.AnyOf<Villager, Temple, Town>(thing)));
	EXPECT_EQ(stores.TryGet<const Tree>(thing), nullptr);
	EXPECT_EQ(ecs::world_objects::InfoOf(stores.Info(), thing), nullptr);
	EXPECT_EQ(mind_detail::LetsCreatureAct(registry, stores, thing), mind_detail::LetsCreatureAct(registry, thing));
}
