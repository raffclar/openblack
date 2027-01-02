/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cmath>
#include <cstdlib>

#include <algorithm>
#include <chrono>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

#include <glm/geometric.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#define LOCATOR_IMPLEMENTATIONS 1
#include <Audio/AudioManagerNoOp.h>
#include <Camera/Camera.h>
#include <Camera/CameraLimits.h>
#include <Camera/DefaultWorldCameraModel.h>
#include <Camera/FightCameraModel.h>
#include <ECS/Registry.h>
#include <ECS/Systems/CameraZoneSystemInterface.h>
#include <Locator.h>

#include "scenarios/Mock.h"

using namespace openblack;
using namespace std::chrono_literals;

namespace
{
constexpr glm::vec3 k_Middle {1000.0f, 0.0f, 1060.0f};
constexpr glm::vec3 k_StartOrigin {1000.0f, 60.0f, 1000.0f};
constexpr auto k_Frame = 20ms;

class NoLandPicking final: public MockPickingSystem
{
public:
	[[nodiscard]] std::optional<glm::vec2> LandAtPixel(glm::u16vec2 /*screenCoord*/) const override { return std::nullopt; }
	[[nodiscard]] std::optional<glm::vec3> LandUnderPixel(glm::vec3 /*camera*/, glm::vec3 /*nearPoint*/,
	                                                      Sea /*sea*/) const override
	{
		return std::nullopt;
	}
};

/// Zones that the test sets, and a count of the hits on the fence
class FakeZones final: public ecs::systems::CameraZoneSystemInterface
{
public:
	bool SetZones(std::string_view /*fileName*/) override { return false; }
	[[nodiscard]] const camera_zones::Zones& GetZones() const override { return zones; }
	void ClearZones() override {}
	void Reset() override {}
	[[nodiscard]] const std::string& GetFileName() const override { return _name; }
	void FenceHit(const glm::vec3& /*origin*/, const glm::vec3& /*listener*/) override { ++hits; }
	[[nodiscard]] const particles::LightSheet& GetForceField() const override { std::abort(); }
	[[nodiscard]] uint32_t GetFenceHits() const override { return hits; }
	void SetInclusionDistance(float distance) override { _distance = distance; }
	[[nodiscard]] float GetInclusionDistance() const override { return _distance; }

	camera_zones::Zones zones;
	uint32_t hits {0};

private:
	std::string _name;
	float _distance {0.0f};
};

/// The land goes up on each side of the fight, where the eye of the view is
float Walls(glm::vec2 point)
{
	return std::abs(point.y - k_Middle.z) > 8.0f ? 40.0f : 0.0f;
}

class FightCameraLimits: public testing::Test
{
protected:
	void SetUp() override
	{
		if (spdlog::get("game") == nullptr)
		{
			spdlog::create<spdlog::sinks::null_sink_st>("game");
		}
		Locator::entitiesRegistry::emplace<ecs::Registry>();
		Locator::audio::emplace<audio::AudioManagerNoOp>();
		auto land = std::make_unique<MockTerrain>();
		_land = land.get();
		Locator::terrainSystem::reset(land.release());
		auto zones = std::make_unique<FakeZones>();
		_zones = zones.get();
		Locator::cameraZoneSystem::reset(zones.release());
		Locator::windowing::emplace<MockWindowingSystem>();
		Locator::pickingSystem::reset<MockPickingSystem>(new NoLandPicking());
		Locator::gameActionSystem::emplace<MockAction>();
		StartFight();
	}

	void TearDown() override
	{
		_fight.reset();
		_camera.reset();
		Locator::gameActionSystem::reset();
		Locator::pickingSystem::reset();
		Locator::windowing::reset();
		Locator::cameraZoneSystem::reset();
		Locator::terrainSystem::reset();
		Locator::audio::reset();
		Locator::entitiesRegistry::reset();
	}

	void StartFight()
	{
		_camera = std::make_unique<Camera>();
		_camera->SetOrigin(k_StartOrigin).SetFocus(k_Middle);
		_fight = std::make_unique<FightCameraModel>(std::make_unique<DefaultWorldCameraModel>(k_StartOrigin, k_Middle),
		                                            fight_view::View {.origin = k_StartOrigin, .focus = k_Middle});
		_elapsed = 0.0f;
		_largestStep = 0.0f;
	}

	/// Steps the view while both fighters breathe and walk a little
	void Run(std::chrono::milliseconds time)
	{
		for (auto elapsed = 0ms; elapsed < time; elapsed += k_Frame)
		{
			_elapsed += 0.02f;
			const auto sway = std::sin(_elapsed) * 0.5f;
			_fight->SetFighters({.position = k_Middle + glm::vec3(-5.0f + sway, 0.0f, 0.0f), .radius = 2.0f, .height = 6.0f},
			                    {.position = k_Middle + glm::vec3(5.0f, 0.0f, sway), .radius = 2.0f, .height = 6.0f});
			const auto before = _camera->GetOrigin();
			const auto shown = _fight->Update(k_Frame, *_camera);
			ASSERT_TRUE(shown.has_value());
			_camera->SetOrigin(shown->origin).SetFocus(shown->focus);
			_camera->SetModelSeconds(_camera->GetModelSeconds() + 0.02f);
			_largestStep = std::max(_largestStep, glm::distance(before, shown->origin));
		}
	}

	MockTerrain* _land {nullptr};
	FakeZones* _zones {nullptr};
	std::unique_ptr<Camera> _camera;
	std::unique_ptr<FightCameraModel> _fight;
	float _elapsed {0.0f};
	float _largestStep {0.0f};
};
} // namespace

TEST_F(FightCameraLimits, TheEyeStaysAboveTheLand)
{
	Run(12000ms);
	ASSERT_LT(_camera->GetOrigin().y, 40.0f);
	_land->height = Walls;
	Run(12000ms);
	EXPECT_GT(_camera->GetOrigin().y, 40.0f + camera_limits::k_Clearance - 0.1f);
	// The curves of the fight do not get shorter from a push
	EXPECT_LT(_largestStep, 2.5f);
}

TEST_F(FightCameraLimits, AMinuteOfPushesDoesNotChangeTheViewOfTheFight)
{
	// The same fight with no push
	Run(84000ms);
	const auto freeOrigin = _camera->GetOrigin();
	const auto freeFocus = _camera->GetFocus();

	StartFight();
	Run(12000ms);
	_land->height = Walls;
	Run(6000ms);
	_largestStep = 0.0f;
	Run(54000ms);
	EXPECT_GT(_camera->GetOrigin().y, 40.0f);
	EXPECT_LT(_largestStep, 0.05f);
	// The push ends, and the heading, the tilt and the distance are those of the fight with no push
	_land->height = nullptr;
	Run(12000ms);
	EXPECT_LT(glm::distance(_camera->GetOrigin(), freeOrigin), 0.02f);
	EXPECT_LT(glm::distance(_camera->GetFocus(), freeFocus), 0.02f);
}

TEST_F(FightCameraLimits, ADomeAtTheEyeMovesTheEye)
{
	Run(12000ms);
	const auto wanted = _camera->GetOrigin();
	_zones->zones.exclusionsOn = true;
	_zones->zones.exclusions.push_back({.position = {wanted.x, 0.0f, wanted.z},
	                                    .radius = 6.0f,
	                                    .height = wanted.y + 5.0f,
	                                    .kind = camera_zones::Exclusion::Kind::Dome});
	Run(12000ms);
	EXPECT_GT(_camera->GetOrigin().y, wanted.y + 3.0f);
	_zones->zones.exclusionsOn = false;
	Run(12000ms);
	EXPECT_LT(glm::distance(_camera->GetOrigin(), wanted), 1.0f);
}

TEST_F(FightCameraLimits, TheFenceKeepsTheEyeInsideAndIsHitInEachStep)
{
	Run(12000ms);
	const auto wanted = _camera->GetOrigin();
	// The fence goes between the fight and the eye
	const float side = wanted.z < k_Middle.z ? -1.0f : 1.0f;
	const float edge = k_Middle.z + side * 6.0f;
	const float far = k_Middle.z - side * 500.0f;
	_zones->zones.fenceOn = true;
	_zones->zones.fence = {{500.0f, 0.0f, edge}, {1500.0f, 0.0f, edge}, {1500.0f, 0.0f, far}, {500.0f, 0.0f, far}};
	Run(12000ms);
	EXPECT_LE((_camera->GetOrigin().z - edge) * side, 0.0f);
	const auto before = _zones->hits;
	Run(1000ms);
	EXPECT_EQ(_zones->hits - before, 50u);
}
