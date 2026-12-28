/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LandMask.h"

#include <entt/core/hashed_string.hpp>

#include "3D/LandData.h"
#include "FileSystem/FileSystemInterface.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

namespace openblack::land_mask
{

namespace
{
constexpr size_t k_CellsPerBlock = 16;
/// A block keeps a row and a column of the cells of the next blocks
constexpr size_t k_BlockStride = 17;
} // namespace

std::optional<LandMask> Parse(std::span<const uint8_t> bytes)
{
	if (bytes.size() != k_CellsPerSide * k_CellsPerSide)
	{
		return std::nullopt;
	}
	return LandMask {.cells = {bytes.begin(), bytes.end()}};
}

std::optional<std::filesystem::path> FileOf(edition::Edition edition, const std::filesystem::path& landscape)
{
	switch (edition)
	{
	case edition::Edition::Base:
		return std::nullopt;
	case edition::Edition::CreatureIsle:
		return std::filesystem::path(landscape).replace_extension(".raw");
	}
	return std::nullopt;
}

std::shared_ptr<const LandMask> Load(const std::optional<std::filesystem::path>& file)
{
	if (!file.has_value() || !Locator::resources::has_value() || !Locator::filesystem::has_value() ||
	    !Locator::filesystem::value().Exists(*file))
	{
		return nullptr;
	}
	auto& cache = Locator::resources::value().GetLandMasks();
	const auto id = entt::hashed_string(file->generic_string().c_str()).value();
	if (!cache.Contains(id))
	{
		cache.Load(id, resources::LandMaskLoader::FromDiskTag {}, *file);
	}
	return cache.Contains(id) ? cache.Handle(id).handle() : nullptr;
}

size_t Apply(const LandMask& mask, LandData& land)
{
	size_t marked = 0;
	for (size_t place = 0; place < mask.cells.size(); ++place)
	{
		if (mask.cells[place] <= k_HighestFree)
		{
			continue;
		}
		const auto x = place / k_CellsPerSide;
		const auto z = place % k_CellsPerSide;
		const auto block =
		    land.blockIndexLookup.at(((x / k_CellsPerBlock) * LandData::k_BlocksPerSide) + (z / k_CellsPerBlock));
		if (block == 0 || block > land.blocks.size())
		{
			continue;
		}
		auto& cell = land.blocks[block - 1u].cells.at(((x % k_CellsPerBlock) * k_BlockStride) + (z % k_CellsPerBlock));
		if ((cell.flags & lnd::LNDCell::k_NoBuildingFlag) == 0)
		{
			cell.flags |= lnd::LNDCell::k_NoBuildingFlag;
			++marked;
		}
	}
	return marked;
}

} // namespace openblack::land_mask
