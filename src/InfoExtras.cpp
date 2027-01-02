/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "InfoExtras.h"

#include <cstddef>
#include <cstring>

#include <algorithm>
#include <bit>

#include "Common/StringUtils.h"

namespace openblack::info
{

InfoExtras::InfoExtras()
    : InfoExtras(info::LayoutOf(edition::Edition::Base))
{
}

InfoExtras::InfoExtras(const FileLayout& layout)
    : _layout(&layout)
{
}

const TableLayout* InfoExtras::LayoutOf(Table table) const noexcept
{
	// In the layout of a game, the place of a table is its number. Look through a shorter list.
	const auto index = static_cast<size_t>(table);
	const auto& tables = _layout->tables;
	if (index < tables.size() && tables[index].table == table)
	{
		return &tables[index];
	}
	const auto found = std::ranges::find(tables, table, &TableLayout::table);
	return found != tables.end() ? &*found : nullptr;
}

void InfoExtras::KeepVillagerRows()
{
	_villagerRows = ExtraRowsAs<GVillagerInfo>(Table::Villager);
}

void InfoExtras::KeepMobileStaticRows()
{
	_mobileStaticRows = ExtraRowsAs<GMobileStaticInfo>(Table::MobileStatic);
}

void InfoExtras::KeepMobileObjectRows()
{
	_mobileObjectRows = ExtraRowsAs<GMobileObjectInfo>(Table::MobileObject);
}

void InfoExtras::KeepFeatureRows()
{
	_featureRows = ExtraRowsAs<GFeatureInfo>(Table::Feature);
}

void InfoExtras::KeepFlowersRows()
{
	_flowersRows = ExtraRowsAs<GFlowersInfo>(Table::Flowers);
}

void InfoExtras::KeepAnimatedStaticRows()
{
	_animatedStaticRows = ExtraRowsAs<GAnimatedStaticInfo>(Table::AnimatedStatic);
}

void InfoExtras::KeepCreatureActionRows()
{
	_creatureActionRows = ExtraRowsAs<CreatureActionInfo>(Table::CreatureAction);
}

void InfoExtras::KeepCreatureRows()
{
	_creatureRows = ExtraRowsAs<GCreatureInfo>(Table::Creature);
	const auto balances = ExtraRowsAs<DifferentCreatureInfo>(Table::DifferentCreature);
	_creatureRows.resize(std::min(_creatureRows.size(), balances.size()));
	for (size_t i = 0; i < _creatureRows.size(); ++i)
	{
		ApplyCreatureBalance(_creatureRows[i], balances[i]);
	}
}

void InfoExtras::AddVisitingCreatureRows(std::span<const GCreatureInfo> rows)
{
	_creatureRows.insert(_creatureRows.end(), rows.begin(), rows.end());
}

void InfoExtras::KeepFieldTypeRows()
{
	_fieldTypeRows = ExtraRowsAs<GFieldTypeInfo>(Table::FieldType);
}

void InfoExtras::KeepSpecialVillagerRows()
{
	_specialVillagerRows = ExtraRowsAs<GSpecialVillagerInfo>(Table::SpecialVillager);
}

void InfoExtras::KeepScriptOpposingCreatureRows()
{
	_scriptOpposingCreatureRows = ExtraRowsAs<GScriptOpposingCreature>(Table::ScriptOpposingCreature);
}

namespace
{
/// Copy the extra rows of a table into the places that the info of the game has for them. The count of rows that it
/// copied.
template <typename Row, size_t Count>
uint8_t CopyExtraRows(const InfoExtras& extras, Table table, std::array<Row, Count>& places)
{
	size_t copied = 0;
	for (; copied < std::min(Count, extras.ExtraRowCount(table)); ++copied)
	{
		const auto row = extras.ExtraRow<Row>(table, copied);
		if (!row.has_value())
		{
			break;
		}
		places.at(copied) = *row;
	}
	return static_cast<uint8_t>(copied);
}
} // namespace

void InfoExtras::KeepMagicRows(InfoConstants& constants) const
{
	const auto spells = CopyExtraRows(*this, Table::MagicCreatureSpell, constants.moreMagicCreatureSpell);
	const auto effects = CopyExtraRows(*this, Table::MagicEffect, constants.moreMagicEffect);
	static_cast<void>(
	    CopyExtraRows(*this, Table::CreatureMagicActionKnownAboutEntry, constants.moreCreatureMagicActionKnownAboutEntry));
	// A magic type needs its effect row and its creature spell row: each added magic type is a creature spell
	constants.moreMagicTypes = std::min(spells, effects);
	constants.moreSpellSeeds = CopyExtraRows(*this, Table::SpellSeed, constants.moreSpellSeed);
}

namespace
{
/// A row of the info struct, or a kept extra row after them. Null when neither has the row.
template <typename Row, size_t Count>
const Row* KeptRowIn(const std::array<Row, Count>& rows, std::span<const Row> extraRows, size_t row)
{
	if (row < rows.size())
	{
		return &rows.at(row);
	}
	const auto extra = row - rows.size();
	return extra < extraRows.size() ? &extraRows[extra] : nullptr;
}
} // namespace

const GVillagerInfo* VillagerRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.villager, extras != nullptr ? extras->ExtraVillagerRows() : std::span<const GVillagerInfo> {},
	                 row);
}

const GMobileStaticInfo* MobileStaticRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.mobileStatic,
	                 extras != nullptr ? extras->ExtraMobileStaticRows() : std::span<const GMobileStaticInfo> {}, row);
}

const GMobileObjectInfo* MobileObjectRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.mobileObject,
	                 extras != nullptr ? extras->ExtraMobileObjectRows() : std::span<const GMobileObjectInfo> {}, row);
}

const GFeatureInfo* FeatureRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.feature, extras != nullptr ? extras->ExtraFeatureRows() : std::span<const GFeatureInfo> {}, row);
}

const GFlowersInfo* FlowersRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.flowers, extras != nullptr ? extras->ExtraFlowersRows() : std::span<const GFlowersInfo> {}, row);
}

const GAnimatedStaticInfo* AnimatedStaticRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.animatedStatic,
	                 extras != nullptr ? extras->ExtraAnimatedStaticRows() : std::span<const GAnimatedStaticInfo> {}, row);
}

const GCreatureInfo* CreatureRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.creature, extras != nullptr ? extras->ExtraCreatureRows() : std::span<const GCreatureInfo> {},
	                 row);
}

const CreatureActionInfo* CreatureActionRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.creatureAction,
	                 extras != nullptr ? extras->ExtraCreatureActionRows() : std::span<const CreatureActionInfo> {}, row);
}

const GFieldTypeInfo* FieldTypeRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.fieldType, extras != nullptr ? extras->ExtraFieldTypeRows() : std::span<const GFieldTypeInfo> {},
	                 row);
}

const GSpecialVillagerInfo* SpecialVillagerRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(constants.specialVillager,
	                 extras != nullptr ? extras->ExtraSpecialVillagerRows() : std::span<const GSpecialVillagerInfo> {}, row);
}

size_t SpecialVillagerRowCount(const InfoConstants& constants, const InfoExtras* extras)
{
	return constants.specialVillager.size() + (extras != nullptr ? extras->ExtraSpecialVillagerRows().size() : 0);
}

const GScriptOpposingCreature* ScriptOpposingCreatureRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row)
{
	return KeptRowIn(
	    constants.scriptOpposingCreature,
	    extras != nullptr ? extras->ExtraScriptOpposingCreatureRows() : std::span<const GScriptOpposingCreature> {}, row);
}

const CreatureActionInfo* CreatureActionRowNamed(const InfoConstants& constants, const InfoExtras* extras,
                                                 std::string_view name)
{
	const auto named = [name](const CreatureActionInfo& row) {
		return std::string_view(row.name.data(), strnlen(row.name.data(), row.name.size())) == name;
	};
	const std::span<const CreatureActionInfo> baseRows {constants.creatureAction};
	if (const auto found = std::ranges::find_if(baseRows, named); found != baseRows.end())
	{
		return &*found;
	}
	if (extras == nullptr)
	{
		return nullptr;
	}
	const auto rows = extras->ExtraCreatureActionRows();
	const auto found = std::ranges::find_if(rows, named);
	return found != rows.end() ? &*found : nullptr;
}

size_t InfoExtras::ExtraRowCount(Table table) const
{
	const auto* layout = LayoutOf(table);
	return layout != nullptr ? static_cast<size_t>(layout->rows - layout->viewRows) : 0;
}

std::span<const std::byte> InfoExtras::ExtraRowBytes(Table table, size_t index) const
{
	const auto* layout = LayoutOf(table);
	if (layout == nullptr || index >= ExtraRowCount(table))
	{
		return {};
	}
	const auto& rows = Of(table).rows;
	const auto offset = index * layout->rowSize;
	if (offset + layout->rowSize > rows.size())
	{
		return {};
	}
	return std::span(rows).subspan(offset, layout->rowSize);
}

std::optional<size_t> InfoExtras::FindExtraRow(Table table, std::string_view name) const
{
	const auto* layout = LayoutOf(table);
	if (layout == nullptr || layout->rowSize < sizeof(GObjectInfo))
	{
		return std::nullopt;
	}
	constexpr auto k_NameAt = offsetof(GObjectInfo, debugString);
	for (size_t i = 0; i < ExtraRowCount(table); ++i)
	{
		const auto bytes = ExtraRowBytes(table, i);
		if (bytes.empty())
		{
			break;
		}
		decltype(GObjectInfo::debugString) rowName {};
		std::memcpy(rowName.data(), bytes.data() + k_NameAt, rowName.size());
		if (string_utils::EqualsIgnoringCase(name, rowName))
		{
			return i;
		}
	}
	return std::nullopt;
}

std::span<const uint32_t> InfoExtras::Cells(Table table, size_t row) const
{
	const auto* layout = LayoutOf(table);
	if (layout == nullptr || row >= layout->rows)
	{
		return {};
	}
	const size_t perRow = layout->CellsPerRow();
	const auto& cells = Of(table).cells;
	if ((row + 1) * perRow > cells.size())
	{
		return {};
	}
	return std::span(cells).subspan(row * perRow, perRow);
}

std::optional<uint32_t> InfoExtras::Cell(Table table, size_t row, ColumnKind kind, size_t index) const
{
	const auto* layout = LayoutOf(table);
	const auto cells = Cells(table, row);
	if (layout == nullptr || cells.empty())
	{
		return std::nullopt;
	}
	size_t first = 0;
	for (const auto& column : layout->Columns())
	{
		const size_t count = column.size / k_CellSize;
		if (column.kind == kind)
		{
			if (index >= count)
			{
				return std::nullopt;
			}
			return cells[first + index];
		}
		first += count;
	}
	return std::nullopt;
}

float InfoExtras::AtRestMultiplier(Table table, size_t row) const
{
	const auto cell = Cell(table, row, ColumnKind::AtRestMultiplier);
	return cell.has_value() ? std::bit_cast<float>(*cell) : 1.0f;
}

std::optional<MeshId> InfoExtras::CropModel(size_t row) const
{
	const auto cell = Cell(Table::FieldType, row, ColumnKind::CropModel);
	return cell.has_value() ? std::optional(static_cast<MeshId>(*cell)) : std::nullopt;
}

} // namespace openblack::info
