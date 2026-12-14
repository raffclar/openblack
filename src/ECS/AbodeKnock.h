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

#include <vector>

#include "Enums.h"

/// The rules of the hand knocking on a town's building: which buildings take a knock, which of them knock back with a
/// sound and the hand's tap, the knocking sounds in turn, and the read-out of how many people live in each of the
/// town's houses that a knock brings up for a few seconds. Pure, for the abode knock system and its tests.
namespace openblack::ecs::abode_knock
{

/// A building of a town can be knocked on once something of it is built, unless it is the village centre
[[nodiscard]] constexpr bool IsTappable(AbodeType type, float built)
{
	return built > 0.0f && type != AbodeType::TownCentre;
}

/// Only houses (and the windmill, which counts as one) answer a knock with the knocking sound and the hand's tap
[[nodiscard]] constexpr bool KnocksBack(AbodeType type)
{
	return (static_cast<uint32_t>(type) & static_cast<uint32_t>(AbodeType::LivingQuarters)) != 0;
}

/// The knocking sounds, played one after another in this order by every knock in the game
constexpr uint32_t k_KnockSounds = 9;
/// The sound after the one just played
[[nodiscard]] constexpr uint32_t NextKnockSound(uint32_t sound)
{
	return (sound + 1) % k_KnockSounds;
}

/// The read-out shows for this long, in milliseconds: a second growing in, six held, a second shrinking away
constexpr uint32_t k_ReadoutMs = 8000;
constexpr uint32_t k_ReadoutGrowMs = 1000;
constexpr uint32_t k_ReadoutShrinkMs = 1000;
/// Knocking starts the read-out, or, once it has grown in, holds it for its full time again; while it shrinks away it
/// turns round and grows back from the size it has reached. `remaining` counts down to 0, where nothing shows.
[[nodiscard]] uint32_t Knock(uint32_t remaining);
/// The time left once a frame has gone by
[[nodiscard]] constexpr uint32_t Tick(uint32_t remaining, uint32_t frameMs)
{
	return remaining > frameMs ? remaining - frameMs : 0;
}
/// How big the read-out's markers are, from nothing to full, with this much time left: they grow in over the first
/// second and shrink away over the last, in steps of a 255th
[[nodiscard]] float ReadoutScale(uint32_t remaining);

/// A marker's colour, 0xAARRGGBB: gold for each adult living there, green for each free place, and teal for a house
/// with one of its people in a hand
constexpr uint32_t k_LivedInColour = 0xFFF8D235u;
constexpr uint32_t k_FreePlaceColour = 0xFF5C822Fu;
constexpr uint32_t k_HeldResidentColour = 0xFF4995A9u;
/// The markers stand this far apart along the screen's sideways line, and are this big at full size
constexpr float k_MarkerSpacing = 1.0f / 1.3f;
/// They are never drawn smaller than this
constexpr float k_SmallestMarker = 0.0001f;
/// Over a building, the row is raised past twice its model's height by this much
constexpr float k_RaisedAbove = 1.5f;
/// A row of markers over a house: one per place in it. The row starts half a place to the left of the house's middle
/// for each place, so it sits a little left of centre.
struct Marker
{
	/// How far along the screen's sideways line from the house's middle
	float offset;
	uint32_t colour;
	float size;
};
/// The markers over a house with `places` places and `adults` adults living there, at a scale
[[nodiscard]] std::vector<Marker> Readout(uint32_t places, uint32_t adults, float scale);
/// While a hand holds one of the people of a house, the house shows one teal marker at full size in place of its
/// read-out. It shows for every town, also when no read-out shows.
[[nodiscard]] Marker HeldResidentMarker();

/// A house near a villager that a player holds in the hand
struct HouseNearHeld
{
	/// How many places the house has for its people
	uint32_t places;
	/// The distance across the land from the house to the held villager, and the radius of the house on the land
	float distance;
	float radius;
	/// The house has a town, the town is not uninhabitable, and the player of the town holds the villager
	bool hasTown;
	bool uninhabitable;
	bool townOfHolder;
};
/// A villager that a player holds over a house with places, of a town of that player, starts or holds the read-out of
/// the town, as a knock does
[[nodiscard]] constexpr bool HeldVillagerShowsReadout(const HouseNearHeld& house)
{
	return house.places != 0 && house.distance < house.radius && house.hasTown && !house.uninhabitable && house.townOfHolder;
}

/// Damage to a building brings everyone inside out, as a knock does, when the building has less than its full life
/// after it
[[nodiscard]] constexpr bool HurtBringsPeopleOut(float lifeAfter)
{
	return lifeAfter < 1.0f;
}

/// Damage calls an emergency in the building's town when it takes the life of the town's storage pit or village
/// centre from above the level where the building stops working to that level or below
[[nodiscard]] constexpr bool HurtCallsEmergency(AbodeType type, float lifeBefore, float lifeAfter, float stopsWorkingAt)
{
	const bool causesEmergency = type == AbodeType::StoragePit || type == AbodeType::TownCentre;
	return causesEmergency && lifeBefore > stopsWorkingAt && lifeAfter <= stopsWorkingAt;
}

/// Damage stops the worship of the building's town when it takes the life of the village centre from above the level
/// where the building stops working to that level or below. The town then has no share of worship. The emergency that
/// follows keeps no share, so the end of the emergency does not give the share back.
[[nodiscard]] constexpr bool HurtStopsWorship(AbodeType type, float lifeBefore, float lifeAfter, float stopsWorkingAt)
{
	return type == AbodeType::TownCentre && lifeBefore > stopsWorkingAt && lifeAfter <= stopsWorkingAt;
}

} // namespace openblack::ecs::abode_knock
