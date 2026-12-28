/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "HandToolTipRules.h"

#include <algorithm>

namespace openblack::gui::hand_tooltip
{

Offer OverNothing(const CameraFacts& camera, bool overFish)
{
	// The tilt comes before the turn
	if ((camera.tricons & k_PitchHint) != 0 && (camera.features & k_PitchFeature) != 0)
	{
		return {.index = k_Pitch, .action = ToolTipAction::Select, .arrows = ToolTipArrows::k_UpDown};
	}
	if ((camera.tricons & k_RotateHint) != 0 && (camera.features & k_RotateFeature) != 0)
	{
		return {.index = k_Rotate, .action = ToolTipAction::Select, .arrows = ToolTipArrows::k_All};
	}
	// Over the fish of a fish farm the hand offers to take them, with the Action button
	if (overFish)
	{
		return {.index = k_PickUp, .action = ToolTipAction::Apply, .arrows = ToolTipArrows::k_None};
	}
	// The zoom tooltip shows the mouse of the zoom in control and no arrows
	if (camera.centreDistance.has_value() && *camera.centreDistance < k_ZoomOutDistance && camera.pitch > k_ZoomOutPitch &&
	    (camera.features & k_ZoomFeature) != 0)
	{
		return {.index = k_ZoomOut, .action = ToolTipAction::ZoomIn, .arrows = ToolTipArrows::k_None};
	}
	return {.index = k_Move, .action = ToolTipAction::Select, .arrows = ToolTipArrows::k_All};
}

std::optional<uint32_t> OverNothingHelpEvent(const CameraFacts& camera, bool overFish)
{
	const auto offer = OverNothing(camera, overFish);
	if (offer.index == k_Pitch || offer.index == k_Rotate || offer.index == k_PickUp || !camera.centreDistance.has_value())
	{
		return std::nullopt;
	}
	return k_CameraOnLandEvent;
}

Offer GrippingLand(bool actionHeld, const CameraFacts& camera)
{
	if (actionHeld && (camera.features & k_ZoomFeature) != 0)
	{
		return {.index = k_Zoom, .action = ToolTipAction::ZoomOn, .arrows = ToolTipArrows::k_UpDown};
	}
	return OverNothing(camera);
}

std::vector<Offer> OverTakeable(bool moving, std::optional<uint32_t> tapToolTip)
{
	if (moving)
	{
		return {{.index = k_Catch, .action = ToolTipAction::Apply}};
	}
	std::vector<Offer> offers {{.index = k_PickUp, .action = ToolTipAction::Apply}};
	if (tapToolTip.has_value())
	{
		offers.push_back({.index = *tapToolTip, .action = ToolTipAction::Apply});
	}
	return offers;
}

Offer TapOffer(TapKind kind, std::optional<uint32_t> buildingName)
{
	switch (kind)
	{
	case TapKind::Break:
		return {.index = k_TapToBreak, .action = ToolTipAction::Apply};
	case TapKind::Open:
		return {.index = k_TapToOpen, .action = ToolTipAction::Apply};
	case TapKind::Knock:
		break;
	}
	return {.index = buildingName.value_or(k_Tap), .action = ToolTipAction::Apply};
}

Offer ScrollOffer(bool started, std::optional<uint32_t> kindToolTipText, uint32_t firstToolTipText)
{
	if (started)
	{
		return {.index = k_Reminder, .action = ToolTipAction::Apply};
	}
	const auto ofKind =
	    kindToolTipText.has_value() ? world_tooltip::ToolTipOfText(*kindToolTipText, firstToolTipText) : std::nullopt;
	return {.index = ofKind.value_or(k_Activate), .action = ToolTipAction::Apply};
}

std::optional<Offer> SpellIconOffer(uint32_t miracleToolTipText, uint32_t firstToolTipText)
{
	if (miracleToolTipText < firstToolTipText || miracleToolTipText - firstToolTipText >= ToolTips::k_Count)
	{
		return std::nullopt;
	}
	return Offer {.index = miracleToolTipText - firstToolTipText};
}

Offer BubbleOffer()
{
	return {.index = k_Scroll, .action = ToolTipAction::Apply, .arrows = ToolTipArrows::k_UpDown};
}

std::optional<Offer> GlobeOffer(bool givesAMiracle, uint32_t miracleToolTipText, uint32_t seedToolTipText,
                                uint32_t firstToolTipText)
{
	return SpellIconOffer(givesAMiracle ? miracleToolTipText : seedToolTipText, firstToolTipText);
}

std::optional<std::vector<Offer>> Holding(bool handInInfluence, HeldUse use, std::optional<uint32_t> drop)
{
	if (!handInInfluence)
	{
		return std::nullopt;
	}
	switch (use)
	{
	case HeldUse::Combine:
		return std::vector<Offer> {{.index = k_CombineScaffolds, .action = ToolTipAction::Apply}};
	case HeldUse::Give:
		return std::vector<Offer> {{.index = k_Give, .action = ToolTipAction::Apply}};
	case HeldUse::Supply:
		return std::vector<Offer> {{.index = k_Supply, .action = ToolTipAction::Apply}};
	case HeldUse::Sacrifice:
		return std::vector<Offer> {{.index = k_Sacrifice, .action = ToolTipAction::Apply}};
	case HeldUse::None:
		break;
	}
	std::vector<Offer> offers;
	if (drop.has_value())
	{
		offers.push_back({.index = *drop, .action = ToolTipAction::Apply});
	}
	offers.push_back({.index = k_Throw, .action = ToolTipAction::Apply, .arrows = ToolTipArrows::k_All});
	return offers;
}

bool OffersBuildingToolTips(bool whole, bool ownOrNoPlayer, uint32_t features)
{
	return !whole && ownOrNoPlayer && (features & k_PitchFeature) != 0;
}

BuildingWords WoodRequired(std::optional<float> woodNeeded, float completed)
{
	if (!woodNeeded.has_value())
	{
		return {.words = k_BuildingCompleted, .number = static_cast<double>(completed)};
	}
	return {.words = k_WoodRequired, .number = static_cast<double>(std::max(*woodNeeded, 0.0f))};
}

float BuildingCompleted(bool built, float builtShare, float life)
{
	constexpr float k_Percent = 100.0f;
	return (built ? life : builtShare) * k_Percent;
}

} // namespace openblack::gui::hand_tooltip
