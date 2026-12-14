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

#include "ECS/MobileStaticRules.h"
#include "EditorPalette.h"
#include "Enums.h"

namespace openblack::editor
{

/// The archetype that makes an item of the palette. The editor and the inspector make each thing through the archetype
/// that the game uses for a thing of that kind and type.
enum class PlaceArchetype : uint8_t
{
	Creature,
	Villager,
	Abode,
	Field,
	/// A miracle dispenser of a building row, with no miracle
	BuildingDispenser,
	Tree,
	Feature,
	MobileObject,
	MobileStatic,
	/// A street lantern or a country lantern, with its light, as the scripts make a mobile static of a lantern row
	StreetLantern,
	/// A mobile static that shows only as a print of its model on the land, as the scripts make the singing stone base
	GroundPrint,
	Dispenser,
	MiracleBubble,
	ScriptMarker,
	Highlight,
	Animal,
};

/// The archetype for an item of the palette. For a building, the second value is the kind of building of the row.
[[nodiscard]] constexpr PlaceArchetype ArchetypeOf(const PlaceItem& item, AbodeType buildingType = AbodeType::General)
{
	switch (item.kind)
	{
	case PlaceKind::Creature:
		return PlaceArchetype::Creature;
	case PlaceKind::Villager:
		return PlaceArchetype::Villager;
	case PlaceKind::Building:
		if (buildingType == AbodeType::Field)
		{
			return PlaceArchetype::Field;
		}
		return buildingType == AbodeType::SpellDispenser ? PlaceArchetype::BuildingDispenser : PlaceArchetype::Abode;
	case PlaceKind::Tree:
		return PlaceArchetype::Tree;
	case PlaceKind::Feature:
		return PlaceArchetype::Feature;
	case PlaceKind::MobileObject:
		return PlaceArchetype::MobileObject;
	case PlaceKind::MobileStatic:
	{
		const auto type = static_cast<MobileStaticInfo>(item.type);
		if (ecs::mobile_static_rules::IsStreetLantern(type))
		{
			return PlaceArchetype::StreetLantern;
		}
		return type == MobileStaticInfo::SingingStoneBase ? PlaceArchetype::GroundPrint : PlaceArchetype::MobileStatic;
	}
	case PlaceKind::Dispenser:
		return PlaceArchetype::Dispenser;
	case PlaceKind::MiracleBubble:
		return PlaceArchetype::MiracleBubble;
	case PlaceKind::ScriptMarker:
		return PlaceArchetype::ScriptMarker;
	case PlaceKind::Highlight:
		return PlaceArchetype::Highlight;
	case PlaceKind::Animal:
		return PlaceArchetype::Animal;
	}
	return PlaceArchetype::MobileStatic;
}

} // namespace openblack::editor
