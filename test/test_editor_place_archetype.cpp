/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <gtest/gtest.h>

#include "Editor/EditorPlaceArchetype.h"

using namespace openblack;
using namespace openblack::editor;

namespace
{
PlaceItem Static(MobileStaticInfo type)
{
	return {.kind = PlaceKind::MobileStatic, .type = static_cast<int32_t>(type)};
}
} // namespace

TEST(EditorPlaceArchetype, AStreetLanternIsMadeAsALanternWithItsLight)
{
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::StreetLantern)), PlaceArchetype::StreetLantern);
}

TEST(EditorPlaceArchetype, ACountryLanternIsMadeAsALanternWithItsLight)
{
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::CountryLantern)), PlaceArchetype::StreetLantern);
}

TEST(EditorPlaceArchetype, TheSingingStoneBaseShowsOnlyAsAPrintOnTheLand)
{
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::SingingStoneBase)), PlaceArchetype::GroundPrint);
}

TEST(EditorPlaceArchetype, TheOtherMobileStaticsArePlainMobileStatics)
{
	// The plain archetype gives a rock row its rock and a bonfire its flames
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::Rock)), PlaceArchetype::MobileStatic);
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::Bonfire)), PlaceArchetype::MobileStatic);
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::CeltFenceShort)), PlaceArchetype::MobileStatic);
	EXPECT_EQ(ArchetypeOf(Static(MobileStaticInfo::SingingStone_1)), PlaceArchetype::MobileStatic);
}

TEST(EditorPlaceArchetype, ABuildingRowIsMadeByTheArchetypeOfItsKind)
{
	const PlaceItem building {.kind = PlaceKind::Building, .type = 3};
	EXPECT_EQ(ArchetypeOf(building, AbodeType::Field), PlaceArchetype::Field);
	EXPECT_EQ(ArchetypeOf(building, AbodeType::SpellDispenser), PlaceArchetype::BuildingDispenser);
	EXPECT_EQ(ArchetypeOf(building, AbodeType::Citadel), PlaceArchetype::Abode);
	EXPECT_EQ(ArchetypeOf(building, AbodeType::TownCentre), PlaceArchetype::Abode);
	EXPECT_EQ(ArchetypeOf(building, AbodeType::General), PlaceArchetype::Abode);
}

TEST(EditorPlaceArchetype, EachOtherKindHasTheArchetypeOfItsKind)
{
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Creature}), PlaceArchetype::Creature);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Villager}), PlaceArchetype::Villager);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Tree}), PlaceArchetype::Tree);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Feature}), PlaceArchetype::Feature);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::MobileObject}), PlaceArchetype::MobileObject);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Dispenser}), PlaceArchetype::Dispenser);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::MiracleBubble}), PlaceArchetype::MiracleBubble);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::ScriptMarker}), PlaceArchetype::ScriptMarker);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Highlight}), PlaceArchetype::Highlight);
	EXPECT_EQ(ArchetypeOf({.kind = PlaceKind::Animal}), PlaceArchetype::Animal);
}
