/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdlib>

#include <string_view>

#include <glm/vec2.hpp>

#include "3D/MapCoords.h"
#include "ScriptNumber.h"

namespace openblack::lhscriptx
{

/// A place that a land script gives as text: "x,z", or "x,z,height"
struct ScriptPlaceText
{
	/// The place in metres along the two map axes
	glm::vec2 metres {0.0f};
	/// The exact map position that the game reads from the text. Its altitude is the height above the land.
	map_coords::MapCoords onMap {};
};

/// Reads a place of a land script. The text is the place on x, a comma and the place on z, all in metres. The game
/// reads an optional third number as the height of the place above the land, rounded to a float, and reads no number
/// after it. A number that is empty or not there is 0, as in the game. Each text is a place, so call this only for an
/// argument that the command takes as a place.
[[nodiscard]] inline ScriptPlaceText ReadScriptPlace(std::string_view text)
{
	const auto takeNumber = [&text]() {
		const auto comma = text.find(',');
		const auto number = script_number::DecimalText(text.substr(0, comma));
		text = comma == std::string_view::npos ? std::string_view {} : text.substr(comma + 1);
		return number;
	};
	const auto x = takeNumber();
	const auto z = takeNumber();
	auto onMap = map_coords::ScriptPlace(std::strtod(x.c_str(), nullptr), std::strtod(z.c_str(), nullptr));
	onMap.altitude = script_number::ReadFloat(takeNumber());
	return {.metres = {std::strtof(x.c_str(), nullptr), std::strtof(z.c_str(), nullptr)}, .onMap = onMap};
}

} // namespace openblack::lhscriptx
