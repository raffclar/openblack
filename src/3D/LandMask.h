/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include "Common/Edition.h"

namespace openblack
{
struct LandData;
}

/// The mask of a land: a picture beside the landscape file that marks the cells where no new building can stand. Only the
/// lands of Creature Isle have one.
namespace openblack::land_mask
{

/// The mask has one byte for each cell of the map
inline constexpr size_t k_CellsPerSide = 512;
/// A byte of more than this marks its cell. The edges of the marked areas are soft, and this cuts them.
inline constexpr uint8_t k_HighestFree = 70;

struct LandMask
{
	/// The byte of the cell at [x * 512 + z]
	std::vector<uint8_t> cells;
};

/// The mask in the bytes of a file. None when the file does not have one byte for each cell: the game ignores such a file.
[[nodiscard]] std::optional<LandMask> Parse(std::span<const uint8_t> bytes);

/// The mask file of a landscape file: the same name with the extension ".raw". None in the base game, which reads no mask.
[[nodiscard]] std::optional<std::filesystem::path> FileOf(edition::Edition edition, const std::filesystem::path& landscape);

/// The mask of a file from the resource cache, read the first time. Null with no file, and for a file that is no mask.
[[nodiscard]] std::shared_ptr<const LandMask> Load(const std::optional<std::filesystem::path>& file);

/// Marks the cells of the land that the mask marks. It leaves the marks of the land, and it passes over a cell that is on
/// no block. Returns how many cells got a mark that they did not have.
size_t Apply(const LandMask& mask, LandData& land);

} // namespace openblack::land_mask
