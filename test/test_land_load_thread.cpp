/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <functional>
#include <memory>
#include <string_view>
#include <thread>
#include <utility>

#include <Game.h>
#include <gtest/gtest.h>

#include "Common/MainThreadQueue.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "Locator.h"
#include "TestTempFolder.h"

using namespace openblack;

namespace
{

/// A full game with no graphics. The load of a land from a turn on another thread must run on the main thread, because
/// the end of a load draws the first frame of the land.
class LandLoadThread: public ::testing::Test
{
protected:
	void SetUp() override
	{
		static const auto k_MockGamePath = std::filesystem::path(TEST_BINARY_DIR) / "mock";
		auto args = Arguments {
		    .graphicsBackend = GraphicsBackend::Noop,
		    .gamePath = k_MockGamePath.string(),
		    .numFramesToSimulate = 0,
		    .logFile = "stdout",
		    .background = true,
		};
		std::fill_n(args.logLevels.begin(), args.logLevels.size(), spdlog::level::off);
		args.profileFolder = _profileFolder.Path();
		_game = std::make_unique<Game>(std::move(args));
		ASSERT_TRUE(_game->Initialize());
		auto& queue = Locator::mainThreadQueue::value();
		queue.SetCheck(TurnApiCheck::Report);
		queue.ClearDirectCalls();
	}
	void TearDown() override { _game.reset(); }

	/// Does the load in a turn on another thread, while the main thread serves the queue as the frame loop does
	static void LoadFromTurnOnOtherThread(const std::function<void()>& load)
	{
		auto& queue = Locator::mainThreadQueue::value();
		std::atomic<bool> done {false};
		std::thread turn([&queue, &done, &load] {
			{
				const MainThreadQueue::TurnScope scope(queue);
				load();
			}
			done = true;
			queue.Wake();
		});
		queue.ServeUntil([&done] { return done.load(); });
		turn.join();
	}

	/// The check found the load in the code of the turn, not in the work of the main thread
	[[nodiscard]] static bool TurnLoadedDirectly(std::string_view load)
	{
		const auto calls = Locator::mainThreadQueue::value().GetDirectCalls();
		return std::ranges::any_of(calls, [load](const DirectCall& call) { return call.what == load; });
	}

	const openblack::test::TestTempFolder _profileFolder;
	std::unique_ptr<Game> _game;
};

} // namespace

TEST_F(LandLoadThread, AGeneratedLandFromATurnOnAnotherThreadLoadsOnTheMainThread)
{
#if !defined(OPENBLACK_DEVELOPER_TOOLS)
	GTEST_SKIP() << "The check is only in builds with the developer tools";
#endif
	LoadFromTurnOnOtherThread(
	    [] { static_cast<void>(Locator::landSystem::value().LoadGeneratedLand({.seed = 1, .players = 2})); });
	EXPECT_FALSE(TurnLoadedDirectly("LandSystem::LoadGeneratedLand"));
}

TEST_F(LandLoadThread, TheMapForGodsFromATurnOnAnotherThreadLoadsOnTheMainThread)
{
#if !defined(OPENBLACK_DEVELOPER_TOOLS)
	GTEST_SKIP() << "The check is only in builds with the developer tools";
#endif
	LoadFromTurnOnOtherThread([] { static_cast<void>(Locator::landSystem::value().LoadGodsRingMapFile({})); });
	EXPECT_FALSE(TurnLoadedDirectly("LandSystem::LoadGodsRingMapFile"));
}

TEST_F(LandLoadThread, TheCheckSeesALoadInTheCodeOfATurn)
{
#if !defined(OPENBLACK_DEVELOPER_TOOLS)
	GTEST_SKIP() << "The check is only in builds with the developer tools";
#endif
	// A turn on the main thread loads the land directly, and the check counts that as a load in the code of the turn
	{
		const MainThreadQueue::TurnScope scope(Locator::mainThreadQueue::value());
		static_cast<void>(Locator::landSystem::value().LoadGodsRingMapFile({}));
	}
	EXPECT_TRUE(TurnLoadedDirectly("LandSystem::LoadGodsRingMapFile"));
}
