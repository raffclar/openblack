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

#include <algorithm>
#include <array>
#include <limits>
#include <optional>
#include <span>
#include <string_view>

#include "Common/Edition.h"
#include "Enums.h"

namespace openblack::pack_numbers
{
struct PackNumbers;
} // namespace openblack::pack_numbers

/// The layout of the info file of each edition. The base game and Creature Isle put the same tables in the same order.
/// Creature Isle adds rows at the end of some tables, adds columns to some rows, and adds one table and a list of info
/// IDs at the end. The game reads each file into the info struct of the base game, and keeps the rest in the extras.
namespace openblack::info
{

/// The tables of the info file, in the order of the file. Each base table has the name of its member in InfoConstants.
enum class Table : uint8_t
{
	MagicGeneral,
	MagicHeal,
	MagicTeleport,
	MagicForest,
	MagicFood,
	MagicStormAndTornado,
	MagicShield,
	MagicWood,
	MagicWater,
	MagicFlockFlying,
	MagicFlockGround,
	MagicCreatureSpell,
	MagicEffect,
	SpellSeed,
	Animal,
	Creature,
	DifferentCreature,
	CreatureDesireForType,
	CreatureDevelopmentPhaseEntry,
	CreatureDevelopmentDurationEntry,
	Citadel,
	CitadelHeart,
	CreaturePen,
	WorshipSite,
	SpellIcon,
	Abode,
	Villager,
	SpecialVillager,
	Tree,
	SingleMapFixed,
	ScriptHighlight,
	MapShield,
	Ball,
	Town,
	Job,
	Feature,
	Flowers,
	AnimatedStatic,
	MobileObject,
	Scaffold,
	MobileStatic,
	Pot,
	PrayerIcon,
	PrayerSite,
	ShowNeeds,
	TownDesire,
	WorshipSiteUpgrade,
	HelpSpirit,
	Arrow,
	SpotVisual,
	Effect,
	Field,
	FieldType,
	FishFarm,
	FootballPosition,
	Playtime,
	Player,
	Sound,
	Belief,
	HelpSpritesGuidance,
	Influence,
	HelpSystem,
	Alignment,
	Reaction,
	CreatureAction,
	CreatureDesireAction1,
	CreatureDesireAction2,
	CreatureDesireAction3,
	CreatureDesireDependency,
	CreatureInitialDesire,
	DesireSourceTable,
	CreatureInitialSource1,
	CreatureInitialSource2,
	CreatureSourceBounds,
	CreatureDesireAttributeEntry,
	CreatureActionKnownAboutEntry,
	CreatureMagicActionKnownAboutEntry,
	CreatureMimic,
	TerrainMaterial,
	Tribe,
	SpeedThreshold,
	PBall,
	PFootball,
	PFootballPosition,
	Dance,
	VillagerStateTable,
	AnimalStateTable,
	TotemStatue,
	BigForest,
	Furniture,
	Weather,
	Climate,
	SpellSystem,
	Vortex,
	MagicFireBall,
	Reward,
	LeashSelector,
	RewardProgressGood,
	RewardProgressEvil,
	SpookyVoice,
	ScriptOpposingCreature,
	ToolTips,
	/// Only Creature Isle has this table: the Creature Dojo and the Creature Stadium
	CreatureIslesBuildings,

	_Count
};

inline constexpr size_t k_TableCount = static_cast<size_t>(Table::_Count);

/// What a column holds that the file of an edition adds to each row of a table
enum class ColumnKind : uint8_t
{
	/// A float after the object part of the row. Creature Isle multiplies the speed limit of a body at rest by it.
	AtRestMultiplier,
	/// A number that only Creature Isle has. Its meaning is not known yet.
	Unknown,
	/// The model of a field of the row. The base game gives each field the model of the field row of its tribe.
	CropModel,
	/// The help text of a tyke that has learnt the miracle of the row. In Creature Isle, the creature room's scroll of
	/// miracles shows it for the first tyke.
	TykeLearntText,
	/// One float for each species that only Creature Isle has: the chicken, then the crocodile
	NewSpecies,
	/// The help text of the tooltip over a scroll that is not started. In Creature Isle, each kind of scroll has its own.
	ScrollToolTip,
};

/// A column that the file adds to each row of a table
struct Column
{
	/// The offset in the base row. The file puts the column before the base bytes at this offset.
	uint16_t at;
	/// The size in bytes. Each four bytes are one cell.
	uint16_t size;
	ColumnKind kind;

	bool operator==(const Column&) const = default;
};

/// What a number in a row names
enum class NumberKind : uint8_t
{
	/// A model of the model pack
	Model,
	/// An animation of the animation pack
	Animation,
};

/// A cell of a row that holds the number of a model or an animation. The file of each edition holds the number of its
/// own pack. The reader changes it to the game number.
struct NumberCell
{
	/// The offset in the base row
	uint16_t at;
	NumberKind kind;

	bool operator==(const NumberCell&) const = default;
};

inline constexpr size_t k_MaxColumns = 2;
/// The villager table has the most number cells: seven models and six animations
inline constexpr size_t k_MaxNumberCells = 13;
inline constexpr size_t k_CellSize = 4;
/// The view offset of a table that the info struct of the base game does not have
inline constexpr uint32_t k_NotInView = std::numeric_limits<uint32_t>::max();

/// The layout of one table in the file of one edition
struct TableLayout
{
	Table table;
	std::string_view name;
	/// The offset of the table in the info struct of the base game, or k_NotInView
	uint32_t viewOffset;
	/// The size of a row in the layout of the base game
	uint32_t rowSize;
	/// The rows that the info struct of the base game has. The reader puts the rows after these in the extras.
	uint16_t viewRows;
	/// The rows of the table in the file
	uint16_t rows;
	std::array<Column, k_MaxColumns> columns;
	uint8_t columnCount;
	/// The cells that name a model or an animation
	std::array<NumberCell, k_MaxNumberCells> numberCells;
	uint8_t numberCellCount;

	[[nodiscard]] constexpr std::span<const Column> Columns() const noexcept { return {columns.data(), columnCount}; }
	[[nodiscard]] constexpr std::span<const NumberCell> NumberCells() const noexcept
	{
		return {numberCells.data(), numberCellCount};
	}
	[[nodiscard]] constexpr uint32_t ColumnBytes() const noexcept
	{
		uint32_t bytes = 0;
		for (const auto& column : Columns())
		{
			bytes += column.size;
		}
		return bytes;
	}
	/// The size of a row in the file
	[[nodiscard]] constexpr uint32_t FileRowSize() const noexcept { return rowSize + ColumnBytes(); }
	[[nodiscard]] constexpr uint32_t FileSize() const noexcept { return FileRowSize() * rows; }
	[[nodiscard]] constexpr uint32_t CellsPerRow() const noexcept { return ColumnBytes() / k_CellSize; }
};

/// A run of rows of a table, from the first row to the last row, both included
struct RowRun
{
	size_t first;
	size_t last;

	/// Whether the row is in the run
	[[nodiscard]] constexpr bool Contains(size_t row) const noexcept { return row >= first && row <= last; }
};

/// The layout of the info block of one edition
struct FileLayout
{
	/// The name of the file for the log
	std::string_view name;
	std::span<const TableLayout> tables;
	/// The block ends with a list of info IDs, one for each row of each table
	bool hasInfoIds;
	/// The reader also takes the block of the first release of the base game (version 1.00)
	bool takesVersion100;
	/// The numbers of the packs of the edition. The reader changes each number cell to the game number with them.
	/// Nothing when the file holds the game numbers.
	const pack_numbers::PackNumbers* numbers;
	/// The rows of the mobile static table that the program of the edition draws with its first environment map. Nothing
	/// when the program draws no row of the table with it.
	std::optional<RowRun> environmentMappedMobileStatics {};
	/// The rows of the mobile static table that the program of the edition gives the physics row of the marble. Nothing
	/// when the program gives no row of the table this physics row.
	std::optional<RowRun> marbleMobileStatics {};
	/// The rows of the mobile static table that the program of the edition gives the physics row of the football of the
	/// edition. Nothing when the program gives no row of the table this physics row.
	std::optional<RowRun> footballMobileStatics {};
	/// The kinds of the statics that are toys. Empty when the program knows a toy by its model, as in the base game.
	std::span<const RowRun> toyMobileStatics {};
	/// The rows of the mobile static table that a creature may pick up, unless a script said that it cannot. Nothing when
	/// the program lets a creature pick up only the statics with the model of a toy, as the base game does.
	std::span<const RowRun> creaturePickUpMobileStatics {};
	/// The program lets a creature that a script controls pick up a person or an animal that a script locked against a
	/// pick-up. In the base game, the lock refuses each creature.
	bool scriptedCreatureTakesLockedLiving {false};
	/// The kinds of mobile object that a creature can always pick up, whatever else holds. Nothing when the program has no
	/// such kind, as in the base game.
	std::optional<RowRun> creatureAlwaysPicksUpMobileObjects {};
	/// What the program of the edition does with each row of the script highlight table. Empty when each row is the kind
	/// of its number, as in the base game.
	std::span<const HighlightInfo> highlightKinds {};
	/// The program of the edition puts a new sign or score board on the land, at the height that a script can change.
	/// Otherwise each new highlight stands on the highest thing under it, as in the base game.
	bool signsAndScoreboardsMadeOnLand {false};

	/// The bytes of all the tables
	[[nodiscard]] size_t TablesSize() const noexcept;
	/// The rows of all the tables
	[[nodiscard]] size_t RowCount() const noexcept;
	/// The size of the whole block: the tables, then the list of info IDs
	[[nodiscard]] size_t BlockSize() const noexcept;
};

/// The layout of the info file of the edition. The game selects it one time, when it reads the file.
[[nodiscard]] const FileLayout& LayoutOf(edition::Edition edition) noexcept;

/// Whether the program of the layout draws a mobile static of this row with its first environment map
[[nodiscard]] constexpr bool DrawsMobileStaticWithEnvironmentMap(const FileLayout& layout, size_t row) noexcept
{
	return layout.environmentMappedMobileStatics.has_value() && layout.environmentMappedMobileStatics->Contains(row);
}

/// Whether the program of the layout gives a mobile static of this row the physics row of the marble
[[nodiscard]] constexpr bool GivesMobileStaticMarblePhysics(const FileLayout& layout, size_t row) noexcept
{
	return layout.marbleMobileStatics.has_value() && layout.marbleMobileStatics->Contains(row);
}

/// Whether the program of the layout gives a mobile static of this row the physics row of the football of the edition
[[nodiscard]] constexpr bool GivesMobileStaticFootballPhysics(const FileLayout& layout, size_t row) noexcept
{
	return layout.footballMobileStatics.has_value() && layout.footballMobileStatics->Contains(row);
}

/// Whether the program of the layout chooses the statics that a creature picks up by their rows. If not, it chooses
/// them by their models.
[[nodiscard]] constexpr bool ChoosesCreaturePickUpByRow(const FileLayout& layout) noexcept
{
	return !layout.creaturePickUpMobileStatics.empty();
}

/// Whether the program of the layout knows a static toy by its kind. If not, it knows the toy by its model.
[[nodiscard]] constexpr bool KnowsToysByKind(const FileLayout& layout) noexcept
{
	return !layout.toyMobileStatics.empty();
}

/// Whether a static of this kind is a toy by the kinds of the layout
[[nodiscard]] constexpr bool IsToyMobileStatic(const FileLayout& layout, size_t kind) noexcept
{
	return std::ranges::any_of(layout.toyMobileStatics, [kind](const RowRun& run) { return run.Contains(kind); });
}

/// Whether the program of the layout lets a creature always pick up a mobile object of this kind
[[nodiscard]] constexpr bool CreatureAlwaysPicksUpMobileObject(const FileLayout& layout, size_t kind) noexcept
{
	return layout.creatureAlwaysPicksUpMobileObjects.has_value() && layout.creatureAlwaysPicksUpMobileObjects->Contains(kind);
}

/// Whether a creature may pick up a mobile static of this row by the rows of the layout
[[nodiscard]] constexpr bool CreatureMayPickUpMobileStatic(const FileLayout& layout, size_t row) noexcept
{
	return std::ranges::any_of(layout.creaturePickUpMobileStatics, [row](const RowRun& run) { return run.Contains(row); });
}

} // namespace openblack::info
