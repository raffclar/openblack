/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>

#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Common/IntegerSteps.h"
#include "ECS/Components/Player.h"
#include "ECS/GamePlayers.h"
#include "ECS/PlayerColour.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "GameInterface.h"
#include "Gestures/GestureHints.h"
#include "Graphics/Texture2D.h"
#include "Locator.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack::gui;
using openblack::Locator;

namespace
{
/// The player of this computer, whose colour the pictures of the gestures show
openblack::PlayerNames OwnPlayer()
{
	return Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : openblack::PlayerNames::PLAYER_ONE;
}

glm::vec4 Colour(const std::array<uint8_t, 4>& rgba)
{
	return glm::vec4(rgba.at(0), rgba.at(1), rgba.at(2), rgba.at(3)) / 255.0f;
}

/// A texture from the texture cache, null when it is not there. The web game can give the stand-in of a texture that
/// did not arrive.
const openblack::graphics::Texture2D* CachedTexture(entt::id_type id)
{
	if (!Locator::resources::has_value())
	{
		return nullptr;
	}
	const auto& textures = Locator::resources::value().GetTextures();
	if (!textures.Contains(id))
	{
		return nullptr;
	}
	return &*textures.Handle(id);
}
} // namespace

const openblack::graphics::Texture2D* GameInterface::GestureSheet(size_t sheet)
{
	const auto& ids = openblack::gesture_hints::k_GestureSheetIds;
	return sheet < ids.size() ? CachedTexture(ids.at(sheet)) : nullptr;
}

const openblack::graphics::Texture2D* GameInterface::DotSheet()
{
	return CachedTexture(openblack::gesture_hints::k_DotSheetId);
}

void GameInterface::DrawGestureHints(glm::u16vec2 resolution)
{
	namespace hints = openblack::gesture_hints;
	const auto* dotSheet = DotSheet();
	if (!Locator::gestureSystem::has_value() || !Locator::camera::has_value() || dotSheet == nullptr)
	{
		return;
	}
	const auto& row = Locator::gestureSystem::value().GetHints();
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	if (!hints::Shows(row, inTemple))
	{
		return;
	}
	const auto screen = glm::vec2(resolution);
	const float rowWidth = hints::RowWidth(screen);
	const float fov = Locator::camera::value().GetHorizontalFieldOfView();
	const float pictureSide = hints::SpriteSide(hints::k_PictureHalfSize, rowWidth, fov);
	const float dotSide = hints::SpriteSide(hints::k_DotHalfSize, rowWidth, fov);
	const auto playerRgb = openblack::ecs::game_players::Colour(OwnPlayer()) & 0xFFFFFFu;
	const auto pictureColour = Colour(hints::PictureColour(playerRgb, row.alpha));
	constexpr float k_DotCell = 1.0f / static_cast<float>(hints::k_DotSheetSide);
	const glm::vec2 dotUv {static_cast<float>(hints::k_DotPicture % hints::k_DotSheetSide) * k_DotCell,
	                       static_cast<float>(WholeQuotient(hints::k_DotPicture, hints::k_DotSheetSide)) * k_DotCell};
	constexpr float k_GestureCell = 1.0f / static_cast<float>(hints::k_GestureSheetSide);

	for (size_t slot = 0; slot < row.hints.size(); ++slot)
	{
		const auto& hint = row.hints.at(slot);
		if (hint.path.empty())
		{
			continue;
		}
		const auto square = hints::Square(slot, screen);

		// The gesture's picture in the middle of its square, blended over what is under it
		const auto gesture = static_cast<int>(hint.gesture);
		const auto sheet = static_cast<size_t>(gesture / hints::k_GesturesPerSheet);
		const int cell = gesture % hints::k_GesturesPerSheet;
		if (const auto* picture = GestureSheet(sheet); picture != nullptr)
		{
			const auto centre = hints::PixelOf(square, glm::vec2(0.5f));
			const glm::vec2 uv {static_cast<float>(cell % hints::k_GestureSheetSide) * k_GestureCell,
			                    static_cast<float>(WholeQuotient(cell, hints::k_GestureSheetSide)) * k_GestureCell};
			_canvas.SetBlend(Canvas::Blend::Alpha);
			_canvas.DrawQuad(centre - (pictureSide * 0.5f), centre + (pictureSide * 0.5f), uv, uv + k_GestureCell,
			                 pictureColour, picture);
		}

		// The dots running along the gesture's shape over it, added to what is under them
		_canvas.SetBlend(Canvas::Blend::Additive);
		for (const float at : hints::DotsAt(hint.dot))
		{
			const auto point = hints::PointAlong(hint.path, at);
			const auto centre = hints::PixelOf(square, {point.x, point.z});
			const auto shade = hints::DotShade(at, row.alpha);
			const auto colour = Colour({shade, shade, shade, hints::k_DotAlpha});
			_canvas.DrawQuad(centre - (dotSide * 0.5f), centre + (dotSide * 0.5f), dotUv, dotUv + k_DotCell, colour, dotSheet);
		}
	}
	_canvas.SetBlend(Canvas::Blend::Alpha);
}
