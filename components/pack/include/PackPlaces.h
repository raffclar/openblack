/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

/// The list of the places of the blocks of a pack. The site that streams the game files makes this list from a mesh
/// pack and puts it next to the pack, with the name of the pack and ".places". With it, a reader goes to each block
/// that it needs, and does not read the header of each block before it. The first line is k_PlacesHeader. Each next
/// line gives one block, in the order of the file: the place of its header from the start of the file, the size of its
/// body, its name, and the four letters of the format of its picture or "-".
namespace openblack::pack
{

/// The first line of a list of places
inline constexpr std::string_view k_PlacesHeader = "LiOnHeAd places 1";

/// The bytes of the header of a block: its name and the size of its body
inline constexpr uint32_t k_BlockHeaderSize = 0x20 + sizeof(uint32_t);

/// The place of one block of a pack
struct BlockPlace
{
	/// From the start of the file to the first byte of the header of the block
	uint64_t offset;
	/// The bytes of the body of the block, after its header
	uint32_t size;
	std::string name;
	/// The four letters of the format of the picture of a picture block, if the list gives them
	std::optional<std::array<char, 4>> pictureFormat;
};

/// The places in the text of a list of places, or no value when the text is not a correct list: a wrong first line, a
/// line without four parts, a name that a block cannot have, two blocks of the same name, or a block that starts
/// before the end of the block before it.
[[nodiscard]] std::optional<std::vector<BlockPlace>> ParseBlockPlaces(std::string_view text) noexcept;

} // namespace openblack::pack
