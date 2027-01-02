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
#include <cstring>

#include <array>
#include <optional>
#include <span>
#include <string_view>
#include <type_traits>
#include <vector>

#include "InfoConstants.h"
#include "InfoLayout.h"

namespace openblack
{

#pragma pack(push, 1)
/// A row of the table of buildings that only Creature Isle has: the Creature Dojo and the Creature Stadium. The row is a
/// land feature row with one more number at the end.
struct GCreatureIslesBuildingInfo: GFeatureInfo
{
	/// 0 in both rows. Its meaning is not known yet.
	uint32_t unknown;
};
#pragma pack(pop)
static_assert(sizeof(GCreatureIslesBuildingInfo) == 280);

namespace info
{

/// The rows and columns of an info file that the info struct of the base game has no place for. The reader fills them
/// from the layout of the edition. The extras of the base game are empty, so code can read them with no test of the
/// edition: a table with no column gives the base value.
class InfoExtras
{
public:
	/// What the reader keeps of one table
	struct TableExtras
	{
		/// The rows after the rows of the info struct, in the layout of the base game: the added columns are removed
		std::vector<std::byte> rows;
		/// The cells of the added columns, for each row of the file, row after row
		std::vector<uint32_t> cells;
	};

	InfoExtras();
	explicit InfoExtras(const FileLayout& layout);

	[[nodiscard]] const FileLayout& Layout() const noexcept { return *_layout; }
	[[nodiscard]] TableExtras& Of(Table table) { return _tables.at(static_cast<size_t>(table)); }
	[[nodiscard]] const TableExtras& Of(Table table) const { return _tables.at(static_cast<size_t>(table)); }

	/// The rows of the table after the rows of the info struct
	[[nodiscard]] size_t ExtraRowCount(Table table) const;
	/// An extra row of the table, in the layout of the base game. Nothing when the table has no such row, or when the row
	/// type does not have the size of the rows of the table.
	template <typename Row>
	[[nodiscard]] std::optional<Row> ExtraRow(Table table, size_t index) const
	{
		static_assert(std::is_trivially_copyable_v<Row>);
		const auto bytes = ExtraRowBytes(table, index);
		if (bytes.size() != sizeof(Row))
		{
			return std::nullopt;
		}
		Row row;
		std::memcpy(&row, bytes.data(), sizeof(Row));
		return row;
	}

	/// The first extra row of an object table that has this name, in any letter case. The number counts from the first
	/// extra row. Nothing when no extra row has the name, or when the rows of the table are not object rows.
	[[nodiscard]] std::optional<size_t> FindExtraRow(Table table, std::string_view name) const;

	/// The cells that the file adds to a row of the table, for a row of the file. Empty when it adds none.
	[[nodiscard]] std::span<const uint32_t> Cells(Table table, size_t row) const;
	/// The first cell of the first added column of this kind in the row. Nothing when the table has no such column.
	[[nodiscard]] std::optional<uint32_t> Cell(Table table, size_t row, ColumnKind kind, size_t index = 0) const;
	/// The multiplier of the speed limit at rest of a thrown object of the row. 1 when the file has none, as in the base
	/// game, where the limit does not change.
	[[nodiscard]] float AtRestMultiplier(Table table, size_t row) const;
	/// The model of a field of a row of the crop field type table. Nothing when the file has no such column, as in the
	/// base game, where the field has the model of its building row.
	[[nodiscard]] std::optional<MeshId> CropModel(size_t row) const;

	/// The extra rows of the villager table, as villager rows. Many systems read the row of a villager on each turn, so
	/// the reader keeps these rows ready.
	[[nodiscard]] std::span<const GVillagerInfo> ExtraVillagerRows() const noexcept { return _villagerRows; }
	/// Keep the extra rows of the villager table as villager rows. The reader calls this after it fills the rows.
	void KeepVillagerRows();
	/// The extra rows of the mobile static table, as mobile static rows. Many systems read the row of a mobile static, so
	/// the reader keeps these rows ready.
	[[nodiscard]] std::span<const GMobileStaticInfo> ExtraMobileStaticRows() const noexcept { return _mobileStaticRows; }
	/// Keep the extra rows of the mobile static table as mobile static rows. The reader calls this after it fills the rows.
	void KeepMobileStaticRows();
	/// The extra rows of the mobile object table, as mobile object rows. In Creature Isle, these are the rows of the
	/// dolphin, the crocodiles, the Brotherhood rings, the basket and the puck.
	[[nodiscard]] std::span<const GMobileObjectInfo> ExtraMobileObjectRows() const noexcept { return _mobileObjectRows; }
	/// Keep the extra rows of the mobile object table as mobile object rows. The reader calls this after it fills the rows.
	void KeepMobileObjectRows();
	/// The extra rows of the land feature table, as feature rows. In Creature Isle the end of the bowling lane is such a row,
	/// and the physics reads its weight.
	[[nodiscard]] std::span<const GFeatureInfo> ExtraFeatureRows() const noexcept { return _featureRows; }
	/// Keep the extra rows of the land feature table as feature rows. The reader calls this after it fills the rows.
	void KeepFeatureRows();
	/// The extra rows of the flowers table, as flowers rows. In Creature Isle, the sunflower of a trial is such a row, and
	/// the fire reads its heat capacity.
	[[nodiscard]] std::span<const GFlowersInfo> ExtraFlowersRows() const noexcept { return _flowersRows; }
	/// Keep the extra rows of the flowers table as flowers rows. The reader calls this after it fills the rows.
	void KeepFlowersRows();
	/// The extra rows of the animated static table, as animated static rows. In Creature Isle, the ballista of a trial is
	/// such a row.
	[[nodiscard]] std::span<const GAnimatedStaticInfo> ExtraAnimatedStaticRows() const noexcept { return _animatedStaticRows; }
	/// Keep the extra rows of the animated static table as animated static rows. The reader calls this after it fills the
	/// rows.
	void KeepAnimatedStaticRows();
	/// Copy the extra rows of the magic tables into the info of the game: the creature spell, magic effect and spell seed
	/// tables, and the table of the miracles that a creature can know about. The reader calls this after it fills the
	/// rows. It copies the rows that the info of the game has a place for, and sets the counts of the rows.
	void KeepMagicRows(InfoConstants& constants) const;
	/// The extra rows of the creature action table, as creature action rows. Creature Isle adds actions after the actions
	/// of the base game, and the mind of a creature reads them as it reads the other actions.
	[[nodiscard]] std::span<const CreatureActionInfo> ExtraCreatureActionRows() const noexcept { return _creatureActionRows; }
	/// Keep the extra rows of the creature action table as creature action rows. The reader calls this after it fills the
	/// rows.
	void KeepCreatureActionRows();
	/// The extra rows of the creature table, as creature rows with the extra balance rows applied. In Creature Isle, these
	/// are the rows of the chicken and the crocodile.
	[[nodiscard]] std::span<const GCreatureInfo> ExtraCreatureRows() const noexcept { return _creatureRows; }
	/// Keep the extra rows of the creature table as creature rows. Each row gets the values of its extra balance row, as
	/// the rows of the info struct do. The rows stop at the first row that has no balance row. The reader calls this
	/// after it fills the rows.
	void KeepCreatureRows();
	/// Add creature rows from the info file of another game after the kept rows. The base game adds the rows of the
	/// Chicken and the Crocodile from the file of Creature Isle, so that it can load a creature that Creature Isle saved.
	/// The count of the species of the game does not change, so the scripts and the lands of the game see no new species.
	void AddVisitingCreatureRows(std::span<const GCreatureInfo> rows);
	/// The extra rows of the crop field type table, as field type rows. In Creature Isle the special crop of a trial is
	/// such a row.
	[[nodiscard]] std::span<const GFieldTypeInfo> ExtraFieldTypeRows() const noexcept { return _fieldTypeRows; }
	/// Keep the extra rows of the crop field type table as field type rows. The reader calls this after it fills the rows.
	void KeepFieldTypeRows();
	/// The extra rows of the table of named people. Creature Isle adds 20 named people after the 48 of the base game.
	[[nodiscard]] std::span<const GSpecialVillagerInfo> ExtraSpecialVillagerRows() const noexcept
	{
		return _specialVillagerRows;
	}
	/// Keep the extra rows of the table of named people. The reader calls this after it fills the rows.
	void KeepSpecialVillagerRows();
	/// The extra rows of the table of the opposing creatures of the scripts. Creature Isle adds a row for each of its two
	/// new species.
	[[nodiscard]] std::span<const GScriptOpposingCreature> ExtraScriptOpposingCreatureRows() const noexcept
	{
		return _scriptOpposingCreatureRows;
	}
	/// Keep the extra rows of the table of the opposing creatures of the scripts. The reader calls this after it fills
	/// the rows.
	void KeepScriptOpposingCreatureRows();

	/// The info ID of each row of each table, in the order of the file. Empty when the file has no list.
	[[nodiscard]] const std::vector<uint32_t>& InfoIds() const noexcept { return _infoIds; }
	[[nodiscard]] std::vector<uint32_t>& InfoIds() noexcept { return _infoIds; }

private:
	[[nodiscard]] std::span<const std::byte> ExtraRowBytes(Table table, size_t index) const;
	[[nodiscard]] const TableLayout* LayoutOf(Table table) const noexcept;
	/// The extra rows of the table, as rows of the type, until the first row that does not have the size of the type
	template <typename Row>
	[[nodiscard]] std::vector<Row> ExtraRowsAs(Table table) const
	{
		std::vector<Row> kept;
		for (size_t i = 0; i < ExtraRowCount(table); ++i)
		{
			const auto row = ExtraRow<Row>(table, i);
			if (!row.has_value())
			{
				break;
			}
			kept.push_back(*row);
		}
		return kept;
	}

	const FileLayout* _layout;
	std::array<TableExtras, k_TableCount> _tables {};
	std::vector<GVillagerInfo> _villagerRows;
	std::vector<GMobileStaticInfo> _mobileStaticRows;
	std::vector<GMobileObjectInfo> _mobileObjectRows;
	std::vector<GFeatureInfo> _featureRows;
	std::vector<GFlowersInfo> _flowersRows;
	std::vector<GAnimatedStaticInfo> _animatedStaticRows;
	std::vector<CreatureActionInfo> _creatureActionRows;
	std::vector<GCreatureInfo> _creatureRows;
	std::vector<GFieldTypeInfo> _fieldTypeRows;
	std::vector<GSpecialVillagerInfo> _specialVillagerRows;
	std::vector<GScriptOpposingCreature> _scriptOpposingCreatureRows;
	std::vector<uint32_t> _infoIds;
};

/// The rows of a table: the rows of the info struct, and the extra rows after them when there are extras
template <typename Row, size_t Count>
[[nodiscard]] size_t RowCountOf(const std::array<Row, Count>& rows, const InfoExtras* extras, Table table)
{
	return rows.size() + (extras != nullptr ? extras->ExtraRowCount(table) : 0);
}

/// A row of the villager table by its number in the file: a row of the info struct, or an extra row after them. The
/// row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GVillagerInfo* VillagerRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the mobile static table by its number in the file: a row of the info struct, or an extra row after them. The
/// row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GMobileStaticInfo* MobileStaticRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the mobile object table by its number in the file: a row of the info struct, or an extra row after them. The
/// row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GMobileObjectInfo* MobileObjectRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the land feature table by its number in the file: a row of the info struct, or an extra row after them. The row
/// stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GFeatureInfo* FeatureRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the flowers table by its number in the file: a row of the info struct, or an extra row after them. The row
/// stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GFlowersInfo* FlowersRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the animated static table by its number in the file: a row of the info struct, or an extra row after them. The
/// row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GAnimatedStaticInfo* AnimatedStaticRowIn(const InfoConstants& constants, const InfoExtras* extras,
                                                             size_t row);

/// A row of the creature table by its number in the file: a row of the info struct, or an extra row after them. The row
/// stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GCreatureInfo* CreatureRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the creature action table by its number in the file: a row of the info struct, or an extra row after them.
/// The row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const CreatureActionInfo* CreatureActionRowIn(const InfoConstants& constants, const InfoExtras* extras,
                                                            size_t row);

/// A row of the crop field type table by its number in the file: a row of the info struct, or an extra row after them.
/// The row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GFieldTypeInfo* FieldTypeRowIn(const InfoConstants& constants, const InfoExtras* extras, size_t row);

/// A row of the table of named people by its number in the file: a row of the info struct, or an extra row after them.
/// The row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GSpecialVillagerInfo* SpecialVillagerRowIn(const InfoConstants& constants, const InfoExtras* extras,
                                                               size_t row);
/// The number of rows of the table of named people: the rows of the info struct and the extra rows after them
[[nodiscard]] size_t SpecialVillagerRowCount(const InfoConstants& constants, const InfoExtras* extras);

/// A row of the table of the opposing creatures of the scripts by its number in the file: a row of the info struct, or
/// an extra row after them. The row stays valid while the info stays loaded. Null when the table has no such row.
[[nodiscard]] const GScriptOpposingCreature* ScriptOpposingCreatureRowIn(const InfoConstants& constants,
                                                                         const InfoExtras* extras, size_t row);

/// The first row of the creature action table that has this name, in the order of the file. Null when no row has the
/// name.
[[nodiscard]] const CreatureActionInfo* CreatureActionRowNamed(const InfoConstants& constants, const InfoExtras* extras,
                                                               std::string_view name);

/// A row of a table by its number in the file: a row of the info struct, or an extra row after them. Nothing when the
/// table has no such row.
template <typename Row, size_t Count>
[[nodiscard]] std::optional<Row> RowOf(const std::array<Row, Count>& rows, const InfoExtras& extras, Table table, size_t row)
{
	if (row < rows.size())
	{
		return rows[row];
	}
	return extras.ExtraRow<Row>(table, row - rows.size());
}

} // namespace info
} // namespace openblack
