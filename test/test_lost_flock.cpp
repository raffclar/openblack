/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <array>
#include <functional>
#include <optional>
#include <vector>

#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/Animal.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/LostFlock.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlocks.h"

using namespace openblack;
using namespace openblack::ecs;
using components::AnimalState;

namespace
{
/// The shepherd with his flock, and sheep about him. The quest here reads the count as the script does: it gives the food
/// only at exactly six members, and it ends only at exactly eleven, above the largest count that it knows.
class LostFlock: public ::testing::Test
{
protected:
	void SetUp() override
	{
		_flock = script_flocks::Create(_registry, map_coords::FromMetres({100.0f, 100.0f}));
		_registry.Assign<components::ScriptControlled>(_flock);
		_registry.Assign<components::InScript>(_flock);
		_shepherd = _registry.Create();
		_registry.Assign<components::Transform>(_shepherd).position = {100.0f, 0.0f, 100.0f};
		script_flocks::AddLeader(_registry, _flock, _shepherd);
		script_flocks::AddLiving(_registry, _flock, Sheep(1.0f));
	}

	/// A sheep this far from the shepherd, in a flock of its own
	entt::entity Sheep(float away, bool lost = true)
	{
		const auto sheep = _registry.Create();
		auto& animal = _registry.Assign<components::Animal>(sheep);
		animal.type = AnimalInfo::Sheep;
		animal.state = AnimalState::Wander;
		_registry.Assign<components::Transform>(sheep).position = {100.0f + away, 0.0f, 100.0f};
		if (lost)
		{
			_registry.Assign<components::InScript>(sheep);
			_registry.Assign<components::ScriptControlled>(sheep);
		}
		script_flocks::AddLiving(_registry, script_flocks::Create(_registry, {}), sheep);
		return sheep;
	}

	/// Sheep in one herd of their own
	std::vector<entt::entity> Herd(int count, float away)
	{
		std::vector<entt::entity> herd;
		for (int i = 0; i < count; ++i)
		{
			herd.push_back(Sheep(away));
			script_flocks::AddLiving(_registry, script_flocks::FlockOf(_registry, herd.front()), herd.back());
		}
		return herd;
	}

	/// A merge of flocks puts all of them in the shepherd's flock at once
	void Merge(const std::vector<entt::entity>& herd)
	{
		for (const auto sheep : herd)
		{
			script_flocks::AddLiving(_registry, _flock, sheep);
		}
	}

	/// The script reads the count some times
	void Play(int reads)
	{
		for (int i = 0; i < reads; ++i)
		{
			const auto count = lost_flock::ReadCount(_registry, _flock, _food);
			_counts.push_back(count);
			if (count == 6 && !_food)
			{
				_food = true;
				// The script reads the count again after the scene of the food
				_highest = lost_flock::ReadCount(_registry, _flock, _food);
			}
			else if (_food && count > _highest)
			{
				_ended = _ended || count == 11;
				_highest = count;
			}
		}
	}

	Registry _registry;
	entt::entity _flock {entt::null};
	entt::entity _shepherd {entt::null};
	std::vector<uint32_t> _counts;
	uint32_t _highest {0};
	bool _food {false};
	bool _ended {false};
};
} // namespace

TEST_F(LostFlock, TheCountGrowsByOneAtMost)
{
	EXPECT_EQ(lost_flock::NextCount(2, std::nullopt, false), 2u);
	EXPECT_EQ(lost_flock::NextCount(11, std::nullopt, false), 5u);
	EXPECT_EQ(lost_flock::NextCount(8, std::nullopt, true), 8u);
	EXPECT_EQ(lost_flock::NextCount(12, std::nullopt, true), 10u);
	EXPECT_EQ(lost_flock::NextCount(11, 5, false), 6u);
	EXPECT_EQ(lost_flock::NextCount(6, 6, true), 6u);
	EXPECT_EQ(lost_flock::NextCount(3, 9, true), 3u);
}

TEST_F(LostFlock, OneEarlySheepCountsAndTheOthersComeOneAtATime)
{
	const auto early = Herd(2, 10.0f);
	Play(1);
	EXPECT_EQ(script_flocks::Size(_registry, _flock), 3u);
	Play(3);
	EXPECT_EQ(_counts.back(), 4u);
	for (int i = 0; i < 7; ++i)
	{
		Sheep(5.0f);
		Play(3);
	}
	EXPECT_TRUE(_food);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, AllNineEarlySheepGiveTheFoodAndTheEnd)
{
	Herd(9, 16.0f);
	Play(12);
	EXPECT_TRUE(_food);
	EXPECT_TRUE(_ended);
	EXPECT_EQ(script_flocks::Size(_registry, _flock), 11u);
}

TEST_F(LostFlock, SheepThatTheMergesBringOneAtATimeCountAsBefore)
{
	for (uint32_t i = 3; i <= 11; ++i)
	{
		Merge({Sheep(5.0f)});
		Play(2);
		EXPECT_EQ(script_flocks::Size(_registry, _flock), i);
	}
	EXPECT_TRUE(_food);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, TwoSheepTogetherDoNotSkipTheFoodOrTheEnd)
{
	Play(2);
	Merge(Herd(3, 5.0f));
	Play(4);
	EXPECT_EQ(_counts.back(), 5u);
	Merge(Herd(2, 5.0f));
	Play(4);
	EXPECT_TRUE(_food);
	Merge(Herd(3, 5.0f));
	Play(4);
	EXPECT_EQ(_counts.back(), 10u);
	// The last lost sheep and a lamb come between two reads
	Merge({Sheep(5.0f), Sheep(5.0f, false)});
	Play(3);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, AHerdThatMergesInOneStepDoesNotSkipTheFood)
{
	Play(2);
	Merge(Herd(9, 5.0f));
	Play(1);
	EXPECT_EQ(_counts.back(), 3u);
	Play(10);
	EXPECT_TRUE(_food);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, SheepThatJoinInTheSceneOfTheFoodCountAfterIt)
{
	Merge(Herd(4, 5.0f));
	EXPECT_EQ(lost_flock::ReadCount(_registry, _flock, _food), 5u);
	EXPECT_EQ(lost_flock::ReadCount(_registry, _flock, _food), 6u);
	// The script reads the count at the end of the scene and keeps it
	Merge(Herd(5, 5.0f));
	EXPECT_EQ(lost_flock::ReadCount(_registry, _flock, _food), 7u);
	_food = true;
	_highest = 7;
	Play(5);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, AnOldSaveWithTooManySheepGetsTheFood)
{
	// The save has no last count
	Merge(Herd(9, 5.0f));
	ASSERT_FALSE(_registry.AllOf<components::LostFlockCount>(_flock));
	Play(8);
	EXPECT_TRUE(_food);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, AnOldSaveAfterTheFoodStartsAtItsTrueCount)
{
	// The script knows eight members, and the food scene is over
	Merge(Herd(6, 5.0f));
	_food = true;
	_highest = 8;
	Play(3);
	EXPECT_EQ(_counts, (std::vector<uint32_t> {8, 8, 8}));
	Merge(Herd(3, 5.0f));
	Play(3);
	EXPECT_EQ(_counts.back(), 11u);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, ADeadSheepLeavesTheCountAtOnceAndANewOneBringsItBack)
{
	const auto herd = Herd(5, 5.0f);
	Merge(herd);
	Play(6);
	EXPECT_EQ(_counts.back(), 7u);
	EXPECT_EQ(_highest, 7u);
	_registry.Get<components::Animal>(herd.front()).life = 0.0f;
	script_flocks::RemoveAtDeath(_registry, herd.front());
	Play(3);
	EXPECT_EQ(_counts.back(), 6u);
	EXPECT_EQ(_highest, 7u);
	Sheep(5.0f);
	Play(2);
	EXPECT_EQ(_counts.back(), 7u);
}

TEST_F(LostFlock, TheCountFallsAtOnceWhenASheepIsGone)
{
	const auto herd = Herd(7, 5.0f);
	Merge(herd);
	Play(6);
	EXPECT_EQ(_counts.back(), 9u);
	for (const auto index : {0, 1, 2})
	{
		script_flocks::Remove(_registry, herd.at(index), false);
		_registry.Destroy(herd.at(index));
	}
	Play(1);
	EXPECT_EQ(_counts.back(), 6u);
}

TEST_F(LostFlock, TheSheepThatALargerHerdTookComeBack)
{
	Merge(Herd(2, 5.0f));
	Play(4);
	EXPECT_EQ(_counts.back(), 4u);
	// The herd takes each sheep of the shepherd in one step, and only the shepherd stays
	const auto herd = script_flocks::FlockOf(_registry, Herd(7, 30.0f).front());
	std::vector<entt::entity> taken;
	_registry.Each<const components::Animal>([&](entt::entity entity, const components::Animal& animal) {
		if (animal.flock == _flock)
		{
			taken.push_back(entity);
		}
	});
	ASSERT_EQ(taken.size(), 3u);
	for (const auto sheep : taken)
	{
		script_flocks::AddLiving(_registry, herd, sheep);
	}
	EXPECT_EQ(lost_flock::ReadCount(_registry, _flock, _food), 1u);
	Play(12);
	EXPECT_TRUE(_food);
	EXPECT_TRUE(_ended);
}

TEST_F(LostFlock, TheNearestLostSheepJoinsFirst)
{
	Sheep(40.0f);
	const auto near = Sheep(20.0f);
	const auto sameDistance = Sheep(20.0f);
	Sheep(50.5f);
	ASSERT_LT(near, sameDistance);
	EXPECT_EQ(lost_flock::NextToJoin(_registry, _flock), near);
	Play(6);
	// The sheep out of the reach stays out
	EXPECT_EQ(_counts.back(), 5u);
}

TEST_F(LostFlock, TheReachGoesWithTheShepherd)
{
	Sheep(200.0f);
	Play(2);
	EXPECT_EQ(_counts.back(), 2u);
	_registry.Get<components::Transform>(_shepherd).position.x = 280.0f;
	Play(2);
	EXPECT_EQ(_counts.back(), 3u);
}

TEST_F(LostFlock, OtherSheepDoNotJoin)
{
	// A lamb or a wild sheep, that no script holds
	Sheep(5.0f, false);
	// A sheep in the herd of another script
	const auto hidden = Sheep(5.0f);
	_registry.Assign<components::ScriptControlled>(script_flocks::FlockOf(_registry, hidden));
	// An animal of another kind
	_registry.Get<components::Animal>(Sheep(5.0f)).type = AnimalInfo::Pig;
	// A sheep in the hand, and a dead sheep
	_registry.Assign<components::InHand>(Sheep(5.0f));
	_registry.Get<components::Animal>(Sheep(5.0f)).life = 0.0f;
	EXPECT_EQ(lost_flock::NextToJoin(_registry, _flock), entt::entity {entt::null});
}

TEST_F(LostFlock, ASheepThatLandedJoinsOnlyWhenItIsUp)
{
	components::Animal animal;
	animal.type = AnimalInfo::Sheep;
	animal.state = AnimalState::Landed;
	EXPECT_FALSE(lost_flock::CanJoin(animal));
	animal.state = AnimalState::WaitForClip;
	animal.afterClip = AnimalState::InteractDecideWhatToDo;
	EXPECT_FALSE(lost_flock::CanJoin(animal));
	animal.afterClip = AnimalState::StartWander;
	EXPECT_TRUE(lost_flock::CanJoin(animal));
	animal.state = AnimalState::InteractDecideWhatToDo;
	EXPECT_FALSE(lost_flock::CanJoin(animal));
	animal.state = AnimalState::Wander;
	EXPECT_TRUE(lost_flock::CanJoin(animal));
}
