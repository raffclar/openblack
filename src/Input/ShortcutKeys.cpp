/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ShortcutKeys.h"

#include <algorithm>
#include <optional>
#include <stdexcept>

#include <SDL_mouse.h>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Camera/CameraModel.h"
#include "Camera/DefaultWorldCameraModel.h"
#include "Camera/ScriptCameraModel.h"
#include "Camera/StartCamera.h"
#include "Camera/WorldCamera.h"
#include "Commands/PlayerCommands.h"
#include "Common/MachineClock.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerLabel.h"
#include "ECS/OwnTemple.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/GatheringBoxSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/PickingSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "GameActionMapInterface.h"
#include "Gui/ChatControlsRules.h"
#include "Gui/VillagerLabels.h"
#include "Help/HelpProfile.h"
#include "Help/HelpQuery.h"
#include "LocalPlayer.h"
#include "Locator.h"

namespace openblack::input
{
namespace
{
/// Where the temple of a player stands, if the player has one
[[nodiscard]] std::optional<glm::vec3> PlayerTemplePosition(PlayerNames player)
{
	// The own temple of the player
	const auto& registry = Locator::entitiesRegistry::value();
	const auto temple = ecs::own_temple::Of(registry, player);
	const auto* transform = temple != entt::null ? registry.TryGet<const ecs::components::Transform>(temple) : nullptr;
	return transform != nullptr ? std::optional(transform->position) : std::nullopt;
}

/// The Show Villager Names key puts the named villagers' names up or down; the Show Villager Details key the details
/// of the living thing under the hand, or else every villager's
void ToggleVillagerLabels(bool names, bool details)
{
	using namespace ecs::components;
	if (!names && !details)
	{
		return;
	}
	// The caller removed the keyboard presses that the temple takes
	if (!gui::villager_labels::KeysAct(!Locator::cinematicDirectorSystem::value().IsInterfaceActive(), false))
	{
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	auto& context = registry.Context();
	if (names)
	{
		context.villagerNamesShown = !context.villagerNamesShown;
	}
	if (!details)
	{
		return;
	}
	std::optional<entt::entity> pointed;
	if (Locator::pickingSystem::has_value())
	{
		pointed = Locator::pickingSystem::value().GetPick().object;
	}
	const bool overLiving =
	    pointed.has_value() && registry.Valid(*pointed) && registry.AnyOf<Villager, Animal, Creature>(*pointed);
	if (gui::villager_labels::DetailsKeyToggles(overLiving) == gui::villager_labels::DetailsToggle::Pointed)
	{
		if (registry.AllOf<DetailsShown>(*pointed))
		{
			registry.Remove<DetailsShown>(*pointed);
		}
		else
		{
			registry.Assign<DetailsShown>(*pointed);
		}
		return;
	}
	context.villagerDetailsShown = !context.villagerDetailsShown;
}
} // namespace

bool PressedByMouse(const GameActionInterface& actions, BindableActionMap action)
{
	// A mouse press that waited for Alt acts also when its button is up
	if (actions.WaitedMousePress(action))
	{
		return true;
	}
	const auto bindings = actions.GetKeyBindings();
	const auto binding = std::ranges::find(bindings, action, &KeyBinding::action);
	if (binding == bindings.end())
	{
		return false;
	}
	const uint32_t buttons = actions.GetPointerButtons();
	switch (binding->mouse)
	{
	case MouseInput::LeftButton:
		return (buttons & SDL_BUTTON_LMASK) != 0;
	case MouseInput::MiddleButton:
		return (buttons & SDL_BUTTON_MMASK) != 0;
	case MouseInput::RightButton:
		return (buttons & SDL_BUTTON_RMASK) != 0;
	case MouseInput::WheelUp:
		return actions.GetMouseWheelDelta() > 0.0f;
	case MouseInput::WheelDown:
		return actions.GetMouseWheelDelta() < 0.0f;
	case MouseInput::None:
		break;
	}
	return false;
}

void ShortcutKeys::Update()
{
	if (!Locator::gameActionSystem::has_value())
	{
		return;
	}
	const auto& actions = Locator::gameActionSystem::value();
	const auto pressed = [&actions](BindableActionMap action) { return actions.GetChanged(action) && actions.Get(action); };

	// Pressing the key of an action whose feature isn't built yet says so, so the press is seen to be taken
	for (const auto& binding : actions.GetKeyBindings())
	{
		if (binding.status == BindStatus::NotYetImplemented && pressed(binding.action))
		{
			SPDLOG_LOGGER_INFO(spdlog::get("input"), "{} ({}) is not implemented yet", binding.name,
			                   binding.key.has_value() ? KeyChordName(*binding.key)
			                                           : std::string(MouseInputName(binding.mouse)));
		}
	}

	// TODO(raffclar): Zoom To Creature and the creature's room key belong to the creature mode work, and the leash keys
	// to the leash work, which read them themselves.

	// Inside the temple, only the presses of a mouse button do the work of the actions below
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const auto acts = [&actions, &pressed, inTemple](BindableActionMap action) {
		return pressed(action) && PressDoesAction(inTemple, PressedByMouse(actions, action));
	};

	// The Help key asks the advisors about what is in the hand or under it
	if (pressed(BindableActionMap::HELP) && Locator::helpMessageSystem::has_value() &&
	    help_query::HelpPressAsks(inTemple, PressedByMouse(actions, BindableActionMap::HELP)))
	{
		Locator::helpMessageSystem::value().HelpQuery();
	}

	// The Talk key opens the chat line, with the typed queue empty
	if (acts(BindableActionMap::TALK) && Locator::gatheringBoxSystem::has_value())
	{
		const auto& director = Locator::cinematicDirectorSystem::value();
		if (gui::chat_controls::TalkOpensChat(director.IsWideScreenOn() && director.GetWideScreenOwner() != 0))
		{
			Locator::gatheringBoxSystem::value().Talk();
		}
	}

	// The quick save and the quick load keys check their rules now. Their commands save or load at a later turn.
	if (Locator::saveGameSystem::has_value() && Locator::playerCommandSystem::has_value())
	{
		auto& saves = Locator::saveGameSystem::value();
		auto& commands = Locator::playerCommandSystem::value();
		if (acts(BindableActionMap::QUICK_SAVE) && saves.PressQuickSave())
		{
			commands.Submit(player_commands::QuickSave {});
		}
		if (acts(BindableActionMap::QUICK_LOAD) && saves.PressQuickLoad())
		{
			commands.Submit(player_commands::QuickLoad {});
		}
	}

	// The villagers' names and details are toggled, as the game does
	ToggleVillagerLabels(acts(BindableActionMap::SHOW_VILLAGER_NAMES), acts(BindableActionMap::SHOW_VILLAGER_DETAILS));

	// Inside the temple a mouse button of these actions flies the world's camera behind the temple
	// While a script of Creature Isle holds the player in the fight view, the temple key does nothing
	const bool keysAct = !Locator::creatureFightSystem::has_value() || Locator::creatureFightSystem::value().ZoomKeysAct();
	const bool temple = keysAct && acts(BindableActionMap::ZOOM_TO_TEMPLE);
	const bool realm = acts(BindableActionMap::ZOOM_TO_REALM);
	if (!temple && !realm)
	{
		return;
	}
	// The camera isn't the player's while a script has the cinema bars in
	if (!Locator::cinematicDirectorSystem::value().IsInterfaceActive())
	{
		return;
	}
	// A script that holds the camera does not let it go: the keys do nothing, and no tap counts
	auto& camera = world_camera::Get();
	if (!zoom_to::KeysTakeCamera(dynamic_cast<const ScriptCameraModel*>(&camera.GetModel()) != nullptr
	                                 ? zoom_to::Holder::Script
	                                 : zoom_to::Holder::World))
	{
		return;
	}
	// The keys fly the world camera: the creature's follow camera and a miracle's camera path first give the camera
	// back
	if (Locator::creatureModeSystem::has_value() && Locator::creatureModeSystem::value().IsActive())
	{
		Locator::creatureModeSystem::value().Leave();
	}
	if (Locator::cameraPathSystem::has_value() && Locator::cameraPathSystem::value().HoldsCamera())
	{
		Locator::cameraPathSystem::value().Stop();
	}
	const auto& land = Locator::terrainSystem::value();
	glm::vec2 islandCentre;
	try
	{
		// Half way between the first and the last block of land
		const auto blocks = land.GetIndexExtent();
		islandCentre = zoom_to::IslandCentre(blocks.minimum, blocks.maximum);
	}
	catch (const std::runtime_error&)
	{
		// No land is loaded
		return;
	}
	const zoom_to::CameraView current {.origin = camera.GetOrigin(), .focus = camera.GetFocus()};
	const auto now = machine_clock::Ticks();
	zoom_to::Press press;
	if (temple)
	{
		// The world camera finds how far ahead the land is for a single tap. Another camera, such as the fight view,
		// gives no single tap view.
		std::optional<float> clickDistance;
		auto* world = dynamic_cast<DefaultWorldCameraModel*>(&camera.GetModel());
		if (world != nullptr && _zoomTo.IsSingleTap(now))
		{
			clickDistance = world->RefreshClickDistance(camera);
		}
		// The key flies to the temple of the player of this computer
		const auto templePosition =
		    PlayerTemplePosition(LocalPlayer(Locator::handSystem::has_value() ? &Locator::handSystem::value() : nullptr));
		press = zoom_to::TempleKey(now, current,
		                           templePosition.has_value() ? std::optional(glm::vec2(templePosition->x, templePosition->z))
		                                                      : std::nullopt,
		                           islandCentre, clickDistance);
	}
	else
	{
		press = zoom_to::RealmKey(now, current, islandCentre);
	}
	const auto flight = _zoomTo.Act(press, [&land](int32_t mapX, int32_t mapZ) { return land.GetAltitude(mapX, mapZ); });
	if (!flight.has_value())
	{
		return;
	}
	camera.GetModel().SetFlight(flight->view.origin, flight->view.focus, flight->rise);
	// The help's profile counts every flight to the temple or over the realm, and back, but not a single tap's view
	if (flight->toPlace && Locator::helpProfileSystem::has_value())
	{
		Locator::helpProfileSystem::value().Report(help::profile::k_CameraFlyToTemple);
	}
}

void ShortcutKeys::StartAtTemple(PlayerNames player)
{
	// The start makes a new camera, which has no flight to fly back from and no last tap
	_zoomTo = zoom_to::ZoomToPlaces {};
	const auto temple = PlayerTemplePosition(player);
	if (!temple.has_value())
	{
		return;
	}
	// The camera starts over the temple, as over the start place that a land's script gives
	auto& camera = Locator::camera::value();
	const auto& land = Locator::terrainSystem::value();
	const glm::vec3 focus {temple->x, land.GetHeightAt(glm::vec2(temple->x, temple->z)), temple->z};
	camera.Place(start_camera::OriginOver(focus), focus);
	// Then it flies to the temple as a double tap of the temple key makes it fly
	const zoom_to::Press press {.now = machine_clock::Ticks(),
	                            .current = {.origin = camera.GetOrigin(), .focus = camera.GetFocus()},
	                            .place = glm::vec2(temple->x, temple->z),
	                            .distance = zoom_to::k_TempleDistance,
	                            .pitch = zoom_to::k_TemplePitch,
	                            .tapAllowed = false,
	                            .clickDistance = std::nullopt};
	const auto flight = _zoomTo.Act(press, [&land](int32_t mapX, int32_t mapZ) { return land.GetAltitude(mapX, mapZ); });
	if (!flight.has_value())
	{
		return;
	}
	camera.GetModel().SetFlight(flight->view.origin, flight->view.focus, flight->rise);
	// The help's profile counts this flight to the temple as it counts the flights of the temple key
	if (Locator::helpProfileSystem::has_value())
	{
		Locator::helpProfileSystem::value().Trigger(help::profile::k_CameraFlyToTemple);
	}
}

} // namespace openblack::input
