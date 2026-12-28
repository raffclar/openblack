/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HandToolTips.h"

#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>

#include "3D/LandIslandInterface.h"
#include "Camera/Camera.h"
#include "Camera/CameraDrag.h"
#include "Camera/ScriptCameraModel.h"
#include "ECS/AltarOffering.h"
#include "ECS/BuildingSites.h"
#include "ECS/Components/Abode.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Feature.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/Reward.h"
#include "ECS/Components/Scaffold.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/SpellDispenser.h"
#include "ECS/Components/SpellIcon.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Tree.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/DyingVillager.h"
#include "ECS/ObjectPhysics.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CameraHelpSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/ResourceStoreSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/TempleConstruction.h"
#include "ECS/TownHomes.h"
#include "ECS/WorkshopRules.h"
#include "ECS/WorldObjects.h"
#include "Gui/WorldToolTipRules.h"
#include "Gui/WorldToolTips.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Locator.h"
#include "Magic/MagicTables.h"

namespace openblack::gui::hand_tooltip
{

namespace
{
using namespace ecs::components;

/// The text of the first tooltip in the text file of the edition. The info file of the edition gives its tooltips by
/// the numbers of that file.
uint32_t FirstToolTipText()
{
	return Locator::helpTextSystem::has_value() ? Locator::helpTextSystem::value().FromBase(world_tooltip::k_FirstToolTipText)
	                                            : world_tooltip::k_FirstToolTipText;
}

/// The player of this computer, whose buildings the tool tips tell of
PlayerNames OwnPlayer()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
}

/// Whether a building of the world belongs to the local player or to no player, none for a thing that is not a
/// building that the player can build or repair
std::optional<bool> OwnOrNoPlayer(const ecs::Registry& registry, entt::entity object)
{
	if (registry.AllOf<Abode>(object))
	{
		// A building belongs to the player of its town. A neutral town has the neutral player.
		const auto town = ecs::town_homes::TownOfAbode(registry, object);
		const auto* data = town != entt::null && registry.Valid(town) ? registry.TryGet<const Town>(town) : nullptr;
		return data == nullptr || data->owner == OwnPlayer();
	}
	// A miracle dispenser is a building of its town in the same way
	if (const auto* dispenser = registry.TryGet<const SpellDispenser>(object))
	{
		const auto* data = registry.Valid(dispenser->town) ? registry.TryGet<const Town>(dispenser->town) : nullptr;
		return data == nullptr || data->owner == OwnPlayer();
	}
	if (const auto* temple = registry.TryGet<const Temple>(object))
	{
		return temple->owner == OwnPlayer();
	}
	if (const auto* site = registry.TryGet<const WorshipSite>(object))
	{
		return site->player == OwnPlayer();
	}
	return std::nullopt;
}
} // namespace

uint32_t CameraFeatures()
{
	return Locator::cameraHelpSystem::has_value() ? Locator::cameraHelpSystem::value().Get().features
	                                              : camera_drag::k_DefaultFeatures;
}

CameraFacts CameraNow()
{
	CameraFacts facts {.features = CameraFeatures()};
	if (!Locator::camera::has_value())
	{
		return facts;
	}
	const auto& camera = Locator::camera::value();
	facts.tricons = camera.GetModel().GetHandCues().tricons;
	const auto origin = camera.GetOrigin();
	// The land at the middle of the screen
	if (const auto hit = camera.RaycastScreenCoordToLand({0.5f, 0.5f}, true); hit.has_value())
	{
		facts.centreDistance = glm::distance(origin, hit->position);
	}
	facts.pitch = script_camera::HeadingAndPitchFromPoints(origin, camera.GetFocus()).pitch;
	return facts;
}

std::optional<BuildingToolTips> BuildingOf(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object) || registry.AllOf<Feature>(object))
	{
		return std::nullopt;
	}
	const auto own = OwnOrNoPlayer(registry, object);
	if (!own.has_value())
	{
		return std::nullopt;
	}
	const bool built = ecs::construction::IsBuilt(object);
	const float life = ecs::world_objects::LifeOf(object);
	const bool whole = built && life >= 1.0f;
	if (!OffersBuildingToolTips(whole, *own, CameraFeatures()))
	{
		return std::nullopt;
	}
	const float completed = BuildingCompleted(built, ecs::construction::BuiltOf(object), life);
	// The wood that the site wants, which takes the wood that a hand brings
	const auto* site = ecs::construction::BroughtWoodSite(object);
	const auto wood = site != nullptr ? std::optional(ecs::construction::WoodNeededToBuild(site->town, object)) : std::nullopt;
	return BuildingToolTips {.wood = WoodRequired(wood, completed), .completed = completed};
}

bool IsInteractable(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object))
	{
		return false;
	}
	// A villager on its way to die
	if (ecs::IsDyingVillager(registry, object))
	{
		return false;
	}
	// A building with no part built yet
	return !registry.AllOf<Abode>(object) || ecs::construction::BuiltOf(object) != 0.0f;
}

bool IsMoving(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* transform = registry.Valid(object) ? registry.TryGet<const Transform>(object) : nullptr;
	if (transform == nullptr || !registry.AllOf<InPhysics>(object))
	{
		return false;
	}
	const float ground =
	    Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(glm::xz(transform->position)) : 0.0f;
	return transform->position.y >= ground;
}

std::optional<Offer> TapOf(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object) || registry.AllOf<CannotBePickedUp>(object))
	{
		return std::nullopt;
	}
	// A town's building, but not its village centre, is knocked on
	if (const auto* abode = registry.TryGet<const Abode>(object))
	{
		return abode->type != AbodeNumber::TownCentre
		           ? std::optional(TapOffer(TapKind::Knock, world_tooltip::NamesOfBuildings().Of(abode->type)))
		           : std::nullopt;
	}
	if (registry.AllOf<SpellDispenser>(object))
	{
		return TapOffer(TapKind::Knock);
	}
	if (ecs::object_physics::CanTapRock(object))
	{
		return TapOffer(TapKind::Break);
	}
	// The player's own reward chest opens once
	if (const auto* reward = registry.TryGet<const Reward>(object);
	    reward != nullptr && reward->player == OwnPlayer() && reward->state != Reward::State::Opened)
	{
		return TapOffer(TapKind::Open);
	}
	return std::nullopt;
}

std::optional<uint32_t> TakeableTapOf(entt::entity object)
{
	// Of the things that the hand can take, a big rock breaks when tapped. A tap also breaks one scaffold off a
	// scaffold, and the hand then shows "Tap".
	if (ecs::object_physics::CanTapRock(object))
	{
		return k_TapToBreak;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	if (registry.Valid(object) && registry.AllOf<Scaffold>(object) && Locator::workshopSystem::has_value() &&
	    Locator::workshopSystem::value().ValidToTap(object))
	{
		return k_Tap;
	}
	return std::nullopt;
}

std::optional<uint32_t> ScaffoldValueOf(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object) || !registry.AllOf<Scaffold, Transform>(object))
	{
		return std::nullopt;
	}
	return ecs::workshop::ValueOfScale(registry.Get<const Transform>(object).scale.x);
}

std::optional<uint32_t> DropOf(entt::entity held)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(held))
	{
		return k_Drop;
	}
	if (registry.AllOf<Tree>(held))
	{
		return k_Plant;
	}
	const auto* scaffold = registry.TryGet<const Scaffold>(held);
	if (scaffold == nullptr)
	{
		return k_Drop;
	}
	std::optional<uint32_t> buildText;
	if (scaffold->phantom.shown.has_value() && Locator::infoConstants::has_value())
	{
		const auto& abodes = Locator::infoConstants::value().abode;
		const auto row = static_cast<size_t>(scaffold->phantom.shown->info);
		if (row < abodes.size())
		{
			buildText = static_cast<uint32_t>(abodes.at(row).toolTipsForBuild);
		}
	}
	return world_tooltip::ScaffoldDrop(buildText, FirstToolTipText());
}

std::optional<Offer> ScrollOf(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* highlight = registry.Valid(object) ? registry.TryGet<const ScriptHighlight>(object) : nullptr;
	if (highlight == nullptr)
	{
		return std::nullopt;
	}
	const auto kindText =
	    Locator::infoExtras::has_value()
	        ? Locator::infoExtras::value().Cell(info::Table::ScriptHighlight, static_cast<size_t>(highlight->kind),
	                                            info::ColumnKind::ScrollToolTip)
	        : std::nullopt;
	return ScrollOffer(highlight->active, kindText, FirstToolTipText());
}

std::optional<Offer> SpellIconOf(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!registry.Valid(object) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	auto seed = SpellSeedType::None;
	if (const auto* hand = registry.TryGet<const TownCentreIcon>(object))
	{
		seed = hand->seed;
	}
	else if (const auto* icon = registry.TryGet<const WorshipIcon>(object))
	{
		seed = icon->seed;
	}
	else
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value();
	if (!magic::HasSpellSeed(info, seed))
	{
		return std::nullopt;
	}
	return SpellIconOffer(static_cast<uint32_t>(magic::GetSpellSeedInfo(info, seed).tooltip), FirstToolTipText());
}

std::optional<Offer> GlobeOf(entt::entity object)
{
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* globe = registry.Valid(object) ? registry.TryGet<const OneOffSpellSeed>(object) : nullptr;
	if (globe == nullptr || registry.AllOf<CannotBePickedUp>(object) || !Locator::infoConstants::has_value())
	{
		return std::nullopt;
	}
	const auto& info = Locator::infoConstants::value();
	if (!magic::HasSpellSeed(info, globe->seedType))
	{
		return std::nullopt;
	}
	const auto& seed = magic::GetSpellSeedInfo(info, globe->seedType);
	const auto type = magic::GetMagicTypeFromPowerUpLevel(seed, globe->powerUp);
	return GlobeOffer(type != MagicType::None,
	                  type != MagicType::None ? magic::GetHeldToolTipText(info, seed, globe->powerUp) : 0,
	                  static_cast<uint32_t>(seed.tooltip), FirstToolTipText());
}

HeldUse UseAt(entt::entity held, std::optional<entt::entity> target)
{
	const auto& registry = Locator::entitiesRegistry::value();
	if (!target.has_value() || *target == held || !registry.Valid(*target) || !registry.Valid(held))
	{
		return HeldUse::None;
	}
	// A held scaffold joins the scaffold under it
	if (Locator::workshopSystem::has_value() && Locator::workshopSystem::value().CanJoin(held, *target))
	{
		return HeldUse::Combine;
	}
	if (Locator::handGrabSystem::has_value() && Locator::handGrabSystem::value().CreatureTakesHeld(*target))
	{
		return HeldUse::Give;
	}
	// A worship site altar takes a villager, an animal, a tree or a dead tree, though it can refuse it when given
	if (ecs::altar_offering::Takes(*target, held))
	{
		return HeldUse::Sacrifice;
	}
	if (!Locator::resourceStoreSystem::has_value())
	{
		return HeldUse::None;
	}
	// A store of its resource takes it. A pot also goes onto a pot or pile of the same resource.
	// Only a built storage pit takes a scaffold, as wood
	if (registry.AllOf<Scaffold>(held))
	{
		const bool store =
		    Locator::workshopSystem::has_value() && Locator::workshopSystem::value().GoesIntoStore(held, *target);
		return store ? HeldUse::Supply : HeldUse::None;
	}
	const auto& stores = Locator::resourceStoreSystem::value();
	const auto resource = stores.ResourceOf(held).type;
	if (resource == ResourceType::None)
	{
		return HeldUse::None;
	}
	if (stores.IsStore(*target, resource))
	{
		return HeldUse::Supply;
	}
	const bool potOnPot =
	    registry.AllOf<Pot>(held) && registry.AllOf<Pot>(*target) && stores.ResourceOf(*target).type == resource;
	return potOnPot ? HeldUse::Supply : HeldUse::None;
}

} // namespace openblack::gui::hand_tooltip
