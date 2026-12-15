/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdlib>

#include <functional>
#include <optional>
#include <string_view>
#include <vector>

#include <Camera/Camera.h>
#include <ECS/Registry.h>
#include <ECS/Systems/LoadingScreenSystemInterface.h>
#include <ECS/Systems/RenderingSystemInterface.h>
#include <EngineConfig.h>
#include <Graphics/HeadlessRenderer.h>
#include <gtest/gtest.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include <ECS/Systems/Implementations/LoadFinishSystem.h>

#include "Locator.h"
#include "camera/scenarios/FakeTemple.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{

/// A rendering system that only counts its new draw lists
class CountingRenderer final: public RenderingSystemInterface
{
public:
	void SetDirty() override {}
	void SetLayoutDirty() override { ++layouts; }
	void PrepareDraw(bool /*drawBoundingBox*/, bool /*drawFootpaths*/, bool /*drawStreams*/, DrawUse /*use*/) override
	{
		++prepared;
	}
	const RenderContext& GetContext() override { return _context; }

	int prepared {0};
	int layouts {0};

private:
	RenderContext _context;
};

/// A loading screen that never draws
class FakeLoadingScreen final: public LoadingScreenSystemInterface
{
public:
	void StartStartupTimer(LoadTimer::Clock::time_point /*launch*/) override {}
	void StartupStep(std::string_view /*step*/) override {}
	void FinishStartupTimer(std::string_view /*lastStep*/) override {}
	void StartPrefetchTimer() override {}
	[[nodiscard]] bool TimesPrefetch() const override { return false; }
	void FinishPrefetchTimer() override {}
	[[nodiscard]] bool TimesStartup() const override { return false; }
	void PlayStartupScreens(const StartupScreenOptions& /*options*/) override {}
	void PlayLogoEffect() override {}
	void PresentStartupFrame(const Draw& /*draw*/) override {}
	void BeginLoading(loading::LoadingClock::Mode /*look*/) override {}
	bool RenderLoadingFrame(bool /*drawNow*/, const std::function<void()>& /*drawUnder*/) override { return false; }
	[[nodiscard]] bool IsLoading() const override { return true; }
	void EndLoading() override {}
	void ShowSavingBox(const SavingBoxFrame& /*box*/) override {}
	void ReleaseScreen() override {}
	[[nodiscard]] bool HasScreen() const override { return false; }
	[[nodiscard]] std::optional<loading::LoadingClock::Mode> GetLoadingLook() const override { return std::nullopt; }
	[[nodiscard]] bool TipFadedIn() const override { return false; }
	[[nodiscard]] bool TipShowing() const override { return false; }
};

class LoadWarmUp: public ::testing::Test
{
protected:
	void SetUp() override
	{
		auto& config = Locator::config::emplace();
		config.warmUpFirstFrame = true;
		config.drawEntities = true;
		Locator::camera::emplace(glm::vec3(0.0f));
		Locator::rendererInterface::emplace<graphics::HeadlessRenderer>();
		Locator::loadingScreenSystem::emplace<FakeLoadingScreen>();
		_visit = &static_cast<CountingRenderer&>(Locator::rendereringSystem::emplace<CountingRenderer>());
		_visitDraw = Locator::rendereringSystem::handle();
		_island = &static_cast<CountingRenderer&>(Locator::rendereringSystem::emplace<CountingRenderer>());
		_islandDraw = Locator::rendereringSystem::handle();
		// The temple draws a visit with its own rendering system, and then gives the drawing back to the island
		auto& temple = static_cast<FakeTemple&>(Locator::temple::emplace<FakeTemple>());
		temple.warmUpVisit = [this](const std::function<void()>& draw) {
			Locator::rendereringSystem::reset(_visitDraw);
			draw();
			Locator::rendereringSystem::reset(_islandDraw);
		};
	}
	void TearDown() override
	{
		Locator::temple::reset();
		Locator::rendereringSystem::reset();
		Locator::loadingScreenSystem::reset();
		Locator::rendererInterface::reset();
		Locator::camera::reset();
		Locator::config::reset();
	}

	/// Warms up a first frame. Gives the rendering system that each draw of the scene took its models from.
	std::vector<const RenderingSystemInterface*> WarmUp()
	{
		std::vector<const RenderingSystemInterface*> drawn;
		LoadFinishSystem system({
		    .quitRequested = [] { return false; },
		    .sizeSceneToWindow = [] {},
		    .handDrawn = [] { return false; },
		    .sceneDrawDesc =
		        [this, &drawn](uint32_t /*time*/, bool /*drawHand*/) {
			        drawn.push_back(&Locator::rendereringSystem::value());
			        return graphics::RendererInterface::DrawSceneDesc {.entities = _entities};
		        },
		    .drawnFrame = []() -> graphics::DrawnFrame& { std::abort(); },
		});
		system.WarmUpFirstFrame();
		return drawn;
	}

	ecs::Registry _entities {ecs::Registry::Drawn::No};
	CountingRenderer* _island {nullptr};
	CountingRenderer* _visit {nullptr};
	Locator::rendereringSystem::node_type _islandDraw;
	Locator::rendereringSystem::node_type _visitDraw;
};

} // namespace

TEST_F(LoadWarmUp, EachDrawHasNewDrawListsOfItsOwnSystem)
{
	const auto drawn = WarmUp();
	EXPECT_EQ(drawn, (std::vector<const RenderingSystemInterface*> {_island, _visit}));
	// The lists of the last visit hold textures that are gone, so the visit of the warm-up makes its lists again
	EXPECT_EQ(_island->prepared, 1);
	EXPECT_EQ(_visit->prepared, 1);
}

TEST_F(LoadWarmUp, FirstFrameMakesTheListsOfTheIslandAgain)
{
	WarmUp();
	EXPECT_EQ(_island->layouts, 1);
	EXPECT_EQ(_visit->layouts, 0);
}
