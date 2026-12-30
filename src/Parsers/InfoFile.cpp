/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "InfoFile.h"

#include <cstring>

#include <algorithm>

#include <PackFile.h>
#include <spdlog/spdlog.h>

#include "3D/PackNumbers.h"
#include "FileSystem/FileSystemInterface.h"
#include "Locator.h"
#include "Magic/MagicTables.h"

namespace openblack
{
namespace
{

/// Copies one row of the file to a row of the base layout, and adds the cells of the added columns to the list
void ReadRow(std::span<const uint8_t> fileRow, const info::TableLayout& table, std::byte* baseRow, std::vector<uint32_t>& cells)
{
	size_t basePosition = 0;
	size_t filePosition = 0;
	for (const auto& column : table.Columns())
	{
		const size_t before = column.at - basePosition;
		std::memcpy(baseRow + basePosition, fileRow.data() + filePosition, before);
		basePosition += before;
		filePosition += before;
		for (size_t cell = 0; cell < column.size / info::k_CellSize; ++cell)
		{
			uint32_t value = 0;
			std::memcpy(&value, fileRow.data() + filePosition, sizeof(value));
			cells.push_back(value);
			filePosition += sizeof(value);
		}
	}
	std::memcpy(baseRow + basePosition, fileRow.data() + filePosition, table.rowSize - basePosition);
}

/// Changes each number of a model or an animation in a row of the base layout from the number of the pack to the game
/// number
void ToGameNumbers(const info::TableLayout& table, const pack_numbers::PackNumbers& numbers, std::byte* baseRow)
{
	for (const auto& cell : table.NumberCells())
	{
		int32_t value = 0;
		std::memcpy(&value, baseRow + cell.at, sizeof(value));
		switch (cell.kind)
		{
		case info::NumberKind::Model:
			// A negative number names no model in either game, and it stays as it is
			if (value >= 0)
			{
				value = static_cast<int32_t>(pack_numbers::GameModel(numbers, static_cast<uint32_t>(value)));
			}
			break;
		case info::NumberKind::Animation:
			value = pack_numbers::GameAnimation(numbers, value);
			break;
		}
		std::memcpy(baseRow + cell.at, &value, sizeof(value));
	}
}

/// Changes each added column of a row that names a model from the number of the pack to the game number
void ColumnsToGameNumbers(const info::TableLayout& table, const pack_numbers::PackNumbers& numbers, std::span<uint32_t> cells)
{
	size_t first = 0;
	for (const auto& column : table.Columns())
	{
		if (column.kind == info::ColumnKind::CropModel)
		{
			cells[first] = pack_numbers::GameModel(numbers, cells[first]);
		}
		first += column.size / info::k_CellSize;
	}
}

/// The tables of the view stay in the info struct
bool FitsView(const info::FileLayout& layout)
{
	return std::ranges::all_of(layout.tables, [](const info::TableLayout& table) {
		return table.viewOffset == info::k_NotInView ||
		       static_cast<size_t>(table.viewOffset) + static_cast<size_t>(table.rowSize) * table.viewRows <=
		           sizeof(v120::InfoConstants);
	});
}

} // namespace

std::optional<InfoData> InfoFile::ReadBlock(std::span<const uint8_t> block, const info::FileLayout& layout) noexcept
{
	InfoData data {.constants = std::make_unique<InfoConstants>(), .extras = std::make_unique<info::InfoExtras>(layout)};
	if (layout.takesVersion100 && block.size() == sizeof(v100::InfoConstants))
	{
		auto oldInfos = std::make_unique<v100::InfoConstants>();
		std::memcpy(oldInfos.get(), block.data(), sizeof(v100::InfoConstants));
		// Only 4 bytes in CreatureActionInfo needs to be filled
		UpdateInfo(*data.constants, *oldInfos);
		return data;
	}
	if (block.size() != layout.BlockSize() || !FitsView(layout))
	{
		// A test that reads a block has no game log
		const auto logger = spdlog::get("game");
		if (logger == nullptr)
		{
			return std::nullopt;
		}
		if (layout.takesVersion100)
		{
			SPDLOG_LOGGER_CRITICAL(logger, "Info block size does not match that of GInfo of version 1.0 or 1.2: {} != {} or {}",
			                       block.size(), sizeof(v100::InfoConstants), layout.BlockSize());
		}
		else
		{
			SPDLOG_LOGGER_CRITICAL(logger, "Info block size does not match that of {}: {} != {}", layout.name, block.size(),
			                       layout.BlockSize());
		}
		return std::nullopt;
	}

	auto* view = reinterpret_cast<std::byte*>(data.constants.get());
	size_t offset = 0;
	for (const auto& table : layout.tables)
	{
		auto& extras = data.extras->Of(table.table);
		extras.rows.resize(static_cast<size_t>(table.rows - table.viewRows) * table.rowSize);
		extras.cells.reserve(static_cast<size_t>(table.rows) * table.CellsPerRow());
		for (size_t row = 0; row < table.rows; ++row)
		{
			auto* baseRow = row < table.viewRows ? view + table.viewOffset + row * table.rowSize
			                                     : extras.rows.data() + (row - table.viewRows) * table.rowSize;
			ReadRow(block.subspan(offset + row * table.FileRowSize(), table.FileRowSize()), table, baseRow, extras.cells);
			if (layout.numbers != nullptr)
			{
				ToGameNumbers(table, *layout.numbers, baseRow);
				ColumnsToGameNumbers(table, *layout.numbers, std::span(extras.cells).last(table.CellsPerRow()));
			}
		}
		offset += table.FileSize();
	}
	data.extras->KeepVillagerRows();
	data.extras->KeepMobileStaticRows();
	data.extras->KeepMobileObjectRows();
	data.extras->KeepFeatureRows();
	data.extras->KeepFlowersRows();
	data.extras->KeepAnimatedStaticRows();
	data.extras->KeepMagicRows(*data.constants);
	data.extras->KeepCreatureActionRows();
	data.extras->KeepCreatureRows();
	data.extras->KeepFieldTypeRows();
	data.extras->KeepSpecialVillagerRows();
	data.extras->KeepScriptOpposingCreatureRows();
	if (layout.hasInfoIds)
	{
		auto& ids = data.extras->InfoIds();
		ids.resize(layout.RowCount());
		std::memcpy(ids.data(), block.data() + offset, ids.size() * sizeof(uint32_t));
	}
	return data;
}

std::optional<InfoData> InfoFile::LoadFromFile(const std::filesystem::path& path, const info::FileLayout& layout) noexcept
{
	SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading Info Pack from file: {}", path.generic_string());

	pack::PackFile pack;
	const auto result = pack.ReadFile(*Locator::filesystem::value().GetData(path));
	if (result != pack::PackResult::Success)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to open {}: {}", path.generic_string(), pack::ResultToStr(result));
		return std::nullopt;
	}

	auto data = ReadBlock(pack.GetBlock("Info"), layout);
	if (!data)
	{
		return std::nullopt;
	}
	// Each species' balance row overrides its creature row
	ApplyCreatureBalance(*data->constants);
	// Each magic record takes its seed, its gesture and its power-up from the seeds
	magic::FillMagicRecordsFromSeeds(*data->constants);

	return data;
}

} // namespace openblack
