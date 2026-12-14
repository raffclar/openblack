/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/SyncedState.h"
#include "Locator.h"

// Enable this define because we use a custom locator
#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/SyncChecksumSystem.h"
#include "ECS/Systems/Implementations/TimeSystem.h"

using namespace openblack;
using openblack::ecs::systems::SyncChecksumSystem;

namespace
{
/// A world of a few things, and the clock of its turns
class SyncChecksumBesideDraw: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto& registry = Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::time::emplace<ecs::systems::TimeSystem>([] { return uint32_t {1000}; });
		for (int i = 0; i < 40; ++i)
		{
			const auto thing = registry.Create();
			registry.Assign<ecs::components::Transform>(thing, glm::vec3(static_cast<float>(i), 2.0f, 3.0f), glm::mat3(1.0f),
			                                            glm::vec3(1.0f));
		}
	}
	void TearDown() override
	{
		Locator::time::reset();
		Locator::entitiesRegistry::reset();
	}

	/// Moves the first thing, as a turn changes the world
	static void MoveFirstThing(float x)
	{
		auto& registry = Locator::entitiesRegistry::value();
		registry.Each<ecs::components::Transform>([x, done = false](ecs::components::Transform& transform) mutable {
			if (!done)
			{
				transform.position.x = x;
				done = true;
			}
		});
	}

	/// The checksum of the world as it is now, made in the turn as usual
	[[nodiscard]] static uint64_t ChecksumInTurn()
	{
		SyncChecksumSystem checksums;
		checksums.SetEnabled(true);
		checksums.ProcessTurn();
		// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.UndefReturn): the last checksum is set after the turn
		return checksums.GetLast().value().checksum;
	}
};
} // namespace

TEST(SyncChecksumNeeds, TheHashWaitsOnlyWhenTheFrameLetsItAndNoToolNeedsIt)
{
	EXPECT_TRUE(synced_state::HashCanWait({.besideDraw = true}));
	EXPECT_FALSE(synced_state::HashCanWait({}));
	EXPECT_FALSE(synced_state::HashCanWait({.besideDraw = true, .keepParts = true}));
	EXPECT_FALSE(synced_state::HashCanWait({.besideDraw = true, .dumpThisTurn = true}));
	EXPECT_FALSE(synced_state::HashCanWait({.besideDraw = true, .rowDump = true}));
	EXPECT_FALSE(synced_state::HashCanWait({.besideDraw = true, .worldStates = true}));
}

// The hash beside the draw gives the same checksum as the hash in the turn, and the listeners get it when it ends
TEST_F(SyncChecksumBesideDraw, TheChecksumIsTheSameAsInTheTurn)
{
	const auto expected = ChecksumInTurn();
	SyncChecksumSystem checksums;
	checksums.SetEnabled(true);
	checksums.SetHashBesideDraw(true);
	std::vector<uint64_t> heard;
	std::vector<uint32_t> hashed;
	checksums.SetTurnListener([&heard](const auto& turn) { heard.push_back(turn.checksum); });
	checksums.SetHashListener([&hashed](uint32_t turn, const synced_state::Hash&) { hashed.push_back(turn); });
	checksums.ProcessTurn();
	EXPECT_TRUE(checksums.HashWaits(0));
	EXPECT_FALSE(checksums.GetLast().has_value());
	EXPECT_TRUE(heard.empty());

	checksums.StartHashBesideDraw();
	checksums.FinishHash();
	EXPECT_FALSE(checksums.HashWaits(0));
	ASSERT_TRUE(checksums.GetLast().has_value());
	EXPECT_EQ(checksums.GetLast()->checksum, expected);
	EXPECT_EQ(heard, std::vector<uint64_t> {expected});
	EXPECT_EQ(hashed, std::vector<uint32_t> {0});
	EXPECT_NE(checksums.GetHashOfTurn(0, false), nullptr);

	// A second finish has nothing to do
	checksums.FinishHash();
	EXPECT_EQ(heard.size(), 1u);
}

// A hash that waits and that no draw started is made when the system finishes it, and the next turns use the memo of
// the hash before them with the same results
TEST_F(SyncChecksumBesideDraw, AHashThatDidNotStartIsMadeAtTheFinish)
{
	SyncChecksumSystem checksums;
	checksums.SetEnabled(true);
	checksums.SetHashBesideDraw(true);
	for (int turn = 0; turn < 4; ++turn)
	{
		MoveFirstThing(static_cast<float>(100 + turn));
		const auto expected = ChecksumInTurn();
		checksums.ProcessTurn();
		if (turn % 2 == 0)
		{
			checksums.StartHashBesideDraw();
		}
		checksums.FinishHash();
		ASSERT_TRUE(checksums.GetLast().has_value());
		EXPECT_EQ(checksums.GetLast()->checksum, expected) << turn;
	}
}

// A tool that keeps the parts needs the hash in the turn, so it does not wait
TEST_F(SyncChecksumBesideDraw, KeptPartsDoNotWait)
{
	SyncChecksumSystem checksums;
	checksums.SetEnabled(true);
	checksums.SetHashBesideDraw(true);
	checksums.SetKeepParts(true, false);
	checksums.ProcessTurn();
	EXPECT_FALSE(checksums.HashWaits(0));
	ASSERT_TRUE(checksums.GetLast().has_value());
	EXPECT_FALSE(checksums.GetLast()->parts.empty());
}

// The kept parts hold also the synced values that the checksum mixes, so that a tool that compares the parts of two runs
// sees a difference in the seed, the count of draws, the music or the land
TEST_F(SyncChecksumBesideDraw, KeptPartsHoldTheSyncedValuesThatTheChecksumMixes)
{
	SyncChecksumSystem checksums;
	checksums.SetEnabled(true);
	checksums.SetKeepParts(true, false);
	checksums.ProcessTurn();
	ASSERT_TRUE(checksums.GetLast().has_value());
	const auto parts = checksums.GetLast()->parts;
	const auto named = [&parts](std::string_view name) {
		return std::ranges::find(parts, name, &std::pair<std::string, uint64_t>::first) != parts.end();
	};
	EXPECT_TRUE(named("synced seed"));
	EXPECT_TRUE(named("synced draws"));
	// This world has no music system and no land
	EXPECT_FALSE(named("music"));
	EXPECT_FALSE(named("land"));
	// The history of the turn has the same parts
	EXPECT_EQ(checksums.PartsOfTurn(0), parts);
}

// With an interval, only the checked turns get a hash. The listener still gets each turn, and the checksum of a checked
// turn is the same as the checksum of a system that hashed each turn.
TEST_F(SyncChecksumBesideDraw, AnIntervalHashesOnlyTheCheckedTurns)
{
	SyncChecksumSystem checksums;
	checksums.SetEnabled(true);
	checksums.SetInterval(10);
	EXPECT_EQ(checksums.GetInterval(), 10u);
	std::vector<uint32_t> heard;
	std::vector<uint32_t> hashed;
	checksums.SetTurnListener([&heard, &hashed](const auto& turn) {
		heard.push_back(turn.turn);
		if (turn.hashed)
		{
			hashed.push_back(turn.turn);
		}
		else
		{
			EXPECT_EQ(turn.checksum, 0u);
			EXPECT_TRUE(turn.parts.empty());
		}
	});
	for (uint32_t turn = 1; turn <= 25; ++turn)
	{
		Locator::time::value().ResumeAtTurn(turn, 0);
		MoveFirstThing(static_cast<float>(200 + turn));
		checksums.ProcessTurn();
		if (turn % 10 == 0)
		{
			ASSERT_TRUE(checksums.GetLast().has_value());
			EXPECT_EQ(checksums.GetLast()->turn, turn);
			// The second checked hash uses the memo of the first, with the marks of the turns between them. A check at the
			// first checked turn would take the marks away from the system.
			if (turn == 20)
			{
				EXPECT_EQ(checksums.GetLast()->checksum, ChecksumInTurn());
			}
			EXPECT_FALSE(checksums.PartsOfTurn(turn).empty());
		}
		else
		{
			EXPECT_TRUE(checksums.PartsOfTurn(turn).empty()) << turn;
		}
	}
	EXPECT_EQ(heard.size(), 25u);
	EXPECT_EQ(hashed, (std::vector<uint32_t> {10, 20}));
	EXPECT_EQ(checksums.GetLast()->turn, 20u);
}

// A tool that keeps the parts needs the hash of each turn, so it gets a hash also between the checked turns
TEST_F(SyncChecksumBesideDraw, KeptPartsHashEachTurnWithAnInterval)
{
	SyncChecksumSystem checksums;
	checksums.SetEnabled(true);
	checksums.SetInterval(10);
	checksums.SetKeepParts(true, false);
	Locator::time::value().ResumeAtTurn(3, 0);
	checksums.ProcessTurn();
	ASSERT_TRUE(checksums.GetLast().has_value());
	EXPECT_EQ(checksums.GetLast()->turn, 3u);
	EXPECT_TRUE(checksums.GetLast()->hashed);
}

// An interval of 0 is a hash each turn
TEST_F(SyncChecksumBesideDraw, AnIntervalOfZeroIsEachTurn)
{
	SyncChecksumSystem checksums;
	checksums.SetInterval(0);
	EXPECT_EQ(checksums.GetInterval(), 1u);
}
