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

#include <filesystem>
#include <memory>
#include <optional>
#include <span>

#include "InfoConstants.h"
#include "InfoExtras.h"
#include "InfoLayout.h"

namespace openblack
{

/// What the game reads from the info file: the info struct of the base game, and the rows and columns that only the
/// file of the edition has
struct InfoData
{
	std::unique_ptr<InfoConstants> constants;
	std::unique_ptr<info::InfoExtras> extras;
};

class InfoFile
{
public:
	/// Reads the info block of the file with the layout of the edition
	std::optional<InfoData> LoadFromFile(const std::filesystem::path& path, const info::FileLayout& layout) noexcept;

	/// Reads an info block with a layout. Nothing when the size of the block does not agree with the layout.
	[[nodiscard]] static std::optional<InfoData> ReadBlock(std::span<const uint8_t> block,
	                                                       const info::FileLayout& layout) noexcept;
};

} // namespace openblack
