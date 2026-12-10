/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <memory>
#include <optional>

#include <glm/mat4x4.hpp>
#include <glm/matrix.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <gtest/gtest.h>

#include "3D/AllMeshes.h"
#include "3D/MapCoords.h"
#include "3D/ScreenPick.h"
#include "Camera/Camera.h"
#include "Camera/ScriptCameraModel.h"
#include "ECS/Components/FishFarm.h"
#include "ECS/Components/MapPlace.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Registry.h"
#include "ECS/ThingOnScreen.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"

using namespace openblack;

namespace
{

constexpr glm::vec2 k_WideScreen {1920.0f, 1080.0f};

std::unique_ptr<Camera> CameraAt(glm::vec3 eye, glm::vec3 focus)
{
	auto camera = std::make_unique<Camera>();
	camera->SetProjectionMatrixPerspective(70.0f, k_WideScreen.x / k_WideScreen.y, 2.0f);
	camera->SetOrigin(eye);
	camera->SetFocus(focus);
	return camera;
}

ecs::thing_on_screen::ViewInputs InputsOf(const Camera& camera)
{
	const auto pose = camera.DrawnPose(Camera::Interpolation::Current);
	return {
	    .eye = pose.eye,
	    .focus = pose.focus,
	    .lens = camera.GetLens(),
	    .nearClip = camera.GetNearClip(),
	    .aspect = camera.GetAspect(),
	    .resolution = k_WideScreen,
	};
}

} // namespace

// The view that the turns make from a view report is the view of the camera that the report came from, to the bit
TEST(ReportedView, TheViewFromTheReportIsTheViewOfTheCamera)
{
	const auto owned = CameraAt({1000.0f, 120.0f, 900.0f}, {1100.0f, 10.0f, 1050.0f});
	const auto& camera = *owned;
	const auto fromCamera = screen_pick::FourByThreeMiddle({
	    .worldToClip = camera.GetViewProjectionMatrix(Camera::Projection::Normal),
	    .resolution = k_WideScreen,
	    .near = camera.GetNearClip(),
	    .xScale = camera.GetProjectionMatrix(Camera::Projection::Normal)[0][0],
	    .camera = glm::vec3(glm::inverse(camera.GetViewMatrix(Camera::Interpolation::Current))[3]),
	});
	const auto fromReport = ecs::thing_on_screen::ViewOf(InputsOf(camera));
	EXPECT_EQ(fromReport.worldToClip, fromCamera.worldToClip);
	EXPECT_EQ(fromReport.resolution, fromCamera.resolution);
	EXPECT_EQ(fromReport.near, fromCamera.near);
	EXPECT_EQ(fromReport.xScale, fromCamera.xScale);
	EXPECT_EQ(fromReport.camera, fromCamera.camera);
}

// A point that the camera looks at is on the screen; a point behind the camera and a point far to the side are not
TEST(ReportedView, OnlyWhatTheReportedCameraSeesIsOnTheScreen)
{
	const glm::vec3 eye {1000.0f, 120.0f, 900.0f};
	const glm::vec3 focus {1100.0f, 10.0f, 1050.0f};
	const auto view = ecs::thing_on_screen::ViewOf(InputsOf(*CameraAt(eye, focus)));
	EXPECT_TRUE(screen_pick::PointOnScreen(view, focus));
	EXPECT_FALSE(screen_pick::PointOnScreen(view, eye - (focus - eye)));
	// Across the line of sight, more than the 4:3 middle's half width away at that depth
	const glm::vec3 across {-(focus - eye).z, 0.0f, (focus - eye).x};
	EXPECT_FALSE(screen_pick::PointOnScreen(view, focus + across * 2.0f));
}

// The place of a thing is on the screen by its map position, not by the metres where its body shows
TEST(ReportedView, ThePlaceOfAThingIsOnTheScreenByItsMapPosition)
{
	const glm::vec3 eye {1000.0f, 120.0f, 900.0f};
	const glm::vec3 focus {1100.0f, 10.0f, 1050.0f};
	const auto view = ecs::thing_on_screen::ViewOf(InputsOf(*CameraAt(eye, focus)));
	const glm::vec3 across {-(focus - eye).z, 0.0f, (focus - eye).x};
	const glm::vec3 body = focus + across * 2.0f;
	Locator::entitiesRegistry::emplace();
	auto& registry = Locator::entitiesRegistry::value();
	const auto thing = registry.Create();
	registry.Assign<ecs::components::Transform>(thing, body, glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::MapPlace>(
	    thing, ecs::components::MapPlace {.place = {.x = map_coords::ToFixed(focus.x), .z = map_coords::ToFixed(focus.z)},
	                                      .placedAt = {body.x, body.z}});
	EXPECT_FALSE(screen_pick::PointOnScreen(view, body));
	EXPECT_TRUE(ecs::thing_on_screen::PlaceOnScreen(view, thing));
	Locator::entitiesRegistry::reset();
}

// A thing that the game makes as an object has the model of the object in the game, also when it shows no model here.
// A thing that is not an object in the game has no model.
TEST(ReportedView, AnObjectOfTheGameHasTheModelOfTheGameForTheScreen)
{
	Locator::entitiesRegistry::emplace();
	auto& registry = Locator::entitiesRegistry::value();
	const auto make = [&registry]() {
		const auto thing = registry.Create();
		registry.Assign<ecs::components::Transform>(thing, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		return thing;
	};
	const auto shown = make();
	registry.Assign<ecs::components::Mesh>(shown, resources::HashIdentifier(MeshId::BuildingDummyCitadel),
	                                       static_cast<int8_t>(0), static_cast<int8_t>(0));
	const auto vortex = make();
	registry.Assign<ecs::components::Vortex>(vortex);
	const auto globe = make();
	registry.Assign<ecs::components::OneOffSpellSeed>(globe);
	const auto farm = make();
	registry.Assign<ecs::components::FishFarm>(farm);
	const auto marker = make();

	EXPECT_EQ(ecs::thing_on_screen::ScreenModelOf(registry, shown), resources::HashIdentifier(MeshId::BuildingDummyCitadel));
	EXPECT_EQ(ecs::thing_on_screen::ScreenModelOf(registry, vortex), resources::HashIdentifier(MeshId::SpellVortexCylinder));
	EXPECT_EQ(ecs::thing_on_screen::ScreenModelOf(registry, globe), resources::HashIdentifier(MeshId::Dummy));
	EXPECT_EQ(ecs::thing_on_screen::ScreenModelOf(registry, farm), resources::HashIdentifier(MeshId::Dummy));
	EXPECT_EQ(ecs::thing_on_screen::ScreenModelOf(registry, marker), std::nullopt);
	Locator::entitiesRegistry::reset();
}

// A miracle seed has the model of its seed's record
TEST(ReportedView, AMiracleSeedHasTheModelOfItsSeedForTheScreen)
{
	// The tables are large: made on the heap
	auto info = std::make_unique<InfoConstants>();
	info->spellSeed.at(static_cast<size_t>(SpellSeedType::Heal)).mesh = MeshId::SpellVortexCylinder;
	Locator::infoConstants::emplace(*info);
	Locator::entitiesRegistry::emplace();
	auto& registry = Locator::entitiesRegistry::value();
	const auto seed = registry.Create();
	registry.Assign<ecs::components::Transform>(seed, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
	registry.Assign<ecs::components::SpellSeed>(seed, ecs::components::SpellSeed {.seedType = SpellSeedType::Heal});
	EXPECT_EQ(ecs::thing_on_screen::ScreenModelOf(registry, seed), resources::HashIdentifier(MeshId::SpellVortexCylinder));
	Locator::entitiesRegistry::reset();
	Locator::infoConstants::reset();
}

// An object of the game with no model to measure does not show on the screen, also when its place is in view. A thing
// that is not an object shows by its place.
TEST(ReportedView, AnObjectOfTheGameDoesNotShowByItsPlace)
{
	const glm::vec3 eye {1000.0f, 120.0f, 900.0f};
	const glm::vec3 focus {1100.0f, 10.0f, 1050.0f};
	const auto view = ecs::thing_on_screen::ViewOf(InputsOf(*CameraAt(eye, focus)));
	Locator::entitiesRegistry::emplace();
	auto& registry = Locator::entitiesRegistry::value();
	const auto make = [&registry, focus]() {
		const auto thing = registry.Create();
		registry.Assign<ecs::components::Transform>(thing, focus, glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<ecs::components::MapPlace>(
		    thing, ecs::components::MapPlace {.place = {.x = map_coords::ToFixed(focus.x), .z = map_coords::ToFixed(focus.z)},
		                                      .placedAt = {focus.x, focus.z}});
		return thing;
	};
	const auto marker = make();
	const auto vortex = make();
	registry.Assign<ecs::components::Vortex>(vortex);
	EXPECT_TRUE(ecs::thing_on_screen::OnScreen(view, marker));
	EXPECT_FALSE(ecs::thing_on_screen::OnScreen(view, vortex));
	Locator::entitiesRegistry::reset();
}

// The camera has arrived only when a report after the last camera order of the scripts says so
TEST(ReportedView, TheCameraArrivesByAReportAfterTheLastOrder)
{
	EXPECT_TRUE(script_camera::ArrivedByReport(true, 4, 4));
	// The report came before the last order: the camera may not have moved yet
	EXPECT_FALSE(script_camera::ArrivedByReport(true, 3, 4));
	EXPECT_FALSE(script_camera::ArrivedByReport(false, 4, 4));
}

// A refused take of the camera is no camera order, so a script that retries it does not stop the arrival
TEST(ReportedView, ARefusedTakeOfTheCameraKeepsTheArrival)
{
	constexpr uint32_t k_Orders = 7;
	const auto ordersAfter = [](bool taken, bool insideTemple) {
		return k_Orders + (script_camera::TakeIsCameraOrder(taken, insideTemple) ? 1U : 0U);
	};
	// A report after the last order says that the camera has arrived. After a refused take, it still has.
	EXPECT_TRUE(script_camera::ArrivedByReport(true, k_Orders, ordersAfter(false, false)));
	// A take that changes the camera is an order: the old report no longer tells the arrival
	EXPECT_FALSE(script_camera::ArrivedByReport(true, k_Orders, ordersAfter(true, false)));
	// Inside the temple, a take keeps the temple's camera
	EXPECT_TRUE(script_camera::ArrivedByReport(true, k_Orders, ordersAfter(true, true)));
}

// The point in front of the camera is on the line from the eye to the focus
TEST(ReportedView, ThePointInFrontOfTheCameraIsAlongItsView)
{
	EXPECT_EQ(script_camera::FacingPoint({0.0f, 10.0f, 0.0f}, {0.0f, 10.0f, 5.0f}, 10.0f), glm::vec3(0.0f, 10.0f, 10.0f));
	EXPECT_EQ(script_camera::FacingPoint({4.0f, 0.0f, 0.0f}, {1.0f, 0.0f, 0.0f}, 2.5f), glm::vec3(1.5f, 0.0f, 0.0f));
	// A camera that looks straight down moves the direction a little to the side
	const auto down = script_camera::FacingPoint({100.0f, 50.0f, 100.0f}, {100.0f, 0.0f, 100.0f}, 10.0f);
	EXPECT_LT(down.x, 100.0f);
	EXPECT_NEAR(down.x, 100.0f, 1e-3f);
	EXPECT_FLOAT_EQ(down.y, 40.0f);
	EXPECT_EQ(down.z, 100.0f);
}

// The player's camera has arrived once its eye and focus are where they go
TEST(ReportedView, ThePlayersCameraArrivesAtItsTarget)
{
	const glm::vec3 eye {10.0f, 20.0f, 30.0f};
	const glm::vec3 focus {40.0f, 0.0f, 60.0f};
	EXPECT_TRUE(script_camera::PlayerCameraArrived(eye, eye, focus, focus));
	EXPECT_TRUE(script_camera::PlayerCameraArrived(eye, eye + glm::vec3(0.01f, 0.0f, 0.0f), focus, focus));
	EXPECT_FALSE(script_camera::PlayerCameraArrived(eye, eye + glm::vec3(0.1f, 0.0f, 0.0f), focus, focus));
	EXPECT_FALSE(script_camera::PlayerCameraArrived(eye, eye, focus, focus + glm::vec3(0.0f, 0.0f, 0.1f)));
}

// While the player is inside the temple, a script reads the camera as one point far out of the world
TEST(ReportedView, AScriptReadsTheCameraFarOutOfTheWorldInsideTheTemple)
{
	const glm::vec3 reported {1200.0f, 40.0f, 2200.0f};
	EXPECT_EQ(script_camera::ScriptCameraRead(reported, false), reported);
	EXPECT_EQ(script_camera::ScriptCameraRead(reported, true), glm::vec3(50000.0f, 50000.0f, 50000.0f));
	// Before the first report the camera is at the middle of the axes of the world, but not inside the temple
	EXPECT_EQ(script_camera::ScriptCameraRead(std::nullopt, false), glm::vec3(0.0f));
	EXPECT_EQ(script_camera::ScriptCameraRead(std::nullopt, true), glm::vec3(50000.0f));
}

// In a network game, the scripts' answers that depend on the temple use the report of the player, not the temple of
// this computer. The game server has no temple.
TEST(ReportedView, TheScriptsReadTheTempleFromTheReportInANetworkGame)
{
	constexpr bool k_Network = true;
	EXPECT_TRUE(script_camera::InsideTempleByReport(true, k_Network, false));
	EXPECT_FALSE(script_camera::InsideTempleByReport(false, k_Network, true));
	// Before the first report the player is outside the temple
	EXPECT_FALSE(script_camera::InsideTempleByReport(std::nullopt, k_Network, true));
	// Inside the temple, a take of the camera by a temple script keeps the temple's camera
	EXPECT_FALSE(script_camera::TakeIsCameraOrder(true, script_camera::InsideTempleByReport(true, k_Network, false)));
	EXPECT_TRUE(script_camera::TakeIsCameraOrder(true, script_camera::InsideTempleByReport(false, k_Network, true)));
}

// In a game alone, the temple's own turns run the scripts while the world's turns stop. No report comes from the
// temple, so the temple of this computer tells the scripts that the player is inside.
TEST(ReportedView, TheTemplesOwnTurnsReadTheTempleOfThisComputerInAGameAlone)
{
	constexpr bool k_Network = false;
	EXPECT_TRUE(script_camera::InsideTempleByReport(false, k_Network, true));
	EXPECT_TRUE(script_camera::InsideTempleByReport(std::nullopt, k_Network, true));
	EXPECT_TRUE(script_camera::InsideTempleByReport(true, k_Network, false));
	EXPECT_FALSE(script_camera::InsideTempleByReport(false, k_Network, false));
	EXPECT_FALSE(script_camera::InsideTempleByReport(std::nullopt, k_Network, false));
}

// SET_CAMERA_POSITION does not change the script's camera while a two-thing camera has control
TEST(ReportedView, ATwoThingCameraIgnoresTheScriptsSetPosition)
{
	EXPECT_TRUE(script_camera::SetPositionReachesScriptCamera(false));
	EXPECT_FALSE(script_camera::SetPositionReachesScriptCamera(true));
}
