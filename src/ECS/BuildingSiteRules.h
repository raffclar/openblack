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

#include <array>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include <glm/mat3x3.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Enums.h"

/// The rules of a building site and its builders: how many builders it wants, how much it wants them, where they stand
/// round the building, whether one should fetch wood first, how much wood a stroke uses and how far it raises the
/// building. Free of the game's state so they can be tested on their own.
namespace openblack::building_site
{

/// A site keeps this many places round its building for its builders to stand at
inline constexpr size_t k_Places = 128;
using Places = std::array<glm::vec3, k_Places>;

/// The builders a site still wants: the most its building takes less those working at it, none once the building is
/// built and either whole or not wanted repaired. It goes below none when more work at it than it takes.
struct BuildersNeededInputs
{
	int32_t maxBuilders;
	int32_t workers;
	bool built;
	bool repaired;
	float repairDesire;
};
[[nodiscard]] int32_t BuildersNeeded(const BuildersNeededInputs& in);

/// A villager is counted once among its site's workers while it works at the site, whatever building work it does in
/// turn (fetching wood, walking up, building). It joins when it goes into building work from anything else it was
/// working towards: the state it was heading for before the change counts, not one it passed through on the way, such
/// as walking or pausing.
[[nodiscard]] bool JoinsWorkers(bool wasWorkingTowardsBuilding);

/// It leaves its site's workers when it goes on to something else to work towards (a final state) that isn't building
/// work. Passing through a state on the way, such as walking or pausing, keeps it counted.
[[nodiscard]] bool LeavesWorkers(bool nextIsBuilding, bool nextIsFinal);

/// How much a site wants villagers: the share of its builders it still wants plus the desire a script forced on it,
/// never below none nor above all
[[nodiscard]] float DesireForVillagers(int32_t needed, int32_t maxBuilders, float forcedDesire);

/// How much wood a building's site counts it worth: its size times its kind's wood, over the power that the Egyptian
/// tribe gives the player of the site
[[nodiscard]] float WoodValue(float scale, uint32_t woodValue, float tribalPower);

/// The wood still wanted to build a building: what isn't built yet of it (or for a built one, what isn't whole) of its
/// worth, less what lies at its site
[[nodiscard]] float WoodNeededToBuild(float builtOrLife, float woodValue, uint32_t woodAtSite);

/// Whether a villager about to build should fetch wood first. Near the building it fetches only when none lies at the
/// site. Farther off, while what lies at the site and what its builders carry falls short of what is still wanted, it
/// fetches when the way to its drop-off point scores better than the way to the building, the building's score weighed
/// by how well the site is stocked for one more builder and what the villager itself carries. The rule asks for the
/// distance to the drop-off point only at that last step, because the drop-off point can make a temporary pile.
struct ShouldFetchInputs
{
	uint32_t woodAtSite;
	/// The wood carried by each builder working at the site
	std::span<const int16_t> workersWood;
	float woodNeeded;
	/// The villager's distance to the building, and to where it would take or leave wood
	float distanceToBuilding;
	std::function<float()> distanceToDropOff;
	int16_t woodHeld;
	int32_t maxWoodCarried;
	int32_t woodPerBuilderWanted;
};
inline constexpr float k_NearBuilding = 50.0f;
inline constexpr float k_FetchDistanceScale = 5000.0f;
[[nodiscard]] bool ShouldFetchWood(const ShouldFetchInputs& in);

/// The wood a builder uses in a stroke: its kind's wood a stroke, a little more where the land leans evil (up to a
/// fifth more), truncated
[[nodiscard]] int32_t WoodPerStroke(float woodUsedPerBuildCycle, float landAlignment);

/// Which of a site's places lies in a direction from the building, an angle in radians: an angle beyond three turns
/// either way gives the first (or, beyond three turns forward, half a turn's)
[[nodiscard]] uint32_t PlaceAt(float angle);

/// A builder's place after a stroke: some places on round the building, about the places in two metres of its outline
/// and up to half as many again, one way or the other. The draws are taken in the game's order, the float first.
using FloatRandom = std::function<float(float)>;
using IntRandom = std::function<uint32_t(uint32_t)>;
[[nodiscard]] uint32_t NextPlace(uint32_t place, float buildingRadius, const FloatRandom& floatRandom,
                                 const IntRandom& intRandom);

/// The angle a builder makes for round the building first: towards itself, give or take an eighth of a turn
[[nodiscard]] float FirstPlaceAngle(float angleToBuilder, const FloatRandom& floatRandom);

/// The places round a building, found from its model: for each triangle whose two lowest corners stand within 2.5 of
/// the model's foot, every direction from the middle of the model's box is followed out to the line through those
/// corners, and the farthest crossing on the ground within the model's reach is kept. A direction that crosses nothing
/// keeps the building's place. Every place is then put a metre farther out from the box's middle.
struct Triangle
{
	std::array<glm::vec3, 3> corners;
};
inline constexpr float k_FootHeight = 2.5f;
[[nodiscard]] Places OutlinePlaces(std::span<const Triangle> modelTriangles, const glm::mat4& model, glm::vec3 boxCentre,
                                   float reach);

/// The places round a round building: a circle of its reach about the middle of its box, each at the land's height
[[nodiscard]] Places CirclePlaces(glm::vec3 centre, float reach, const std::function<float(glm::vec2)>& landHeight);

inline constexpr float k_TemplePileDistance = 22.0f;
[[nodiscard]] float TemplePileAngle(float heartYAngle, size_t pile);

/// What a builder does at the end of each stroke at its site
enum class AfterStroke
{
	/// The site has wood: the builder walks to its next place round the building and builds again
	BuildOn,
	/// The site has no wood: the builder gets wood from its store or a forest. When it has nowhere to get wood, it stays
	/// in its building state at its place and tries again to get wood at the end of each building clip, with no wood
	/// used, until wood comes or the site closes.
	GetWood,
	/// The site closed (the building is built or repaired, or the site went): the builder leaves it and decides again
	Leave,
};

[[nodiscard]] constexpr AfterStroke AfterStrokeOf(bool siteOpen, uint32_t woodAtSite)
{
	if (!siteOpen)
	{
		return AfterStroke::Leave;
	}
	return woodAtSite == 0 ? AfterStroke::GetWood : AfterStroke::BuildOn;
}

/// The piles of wood that a site keeps, by the kind of thing it is at
enum class SitePiles
{
	/// The site keeps no pile, and wood brought to it is lost: the thing has no fixed mark
	None,
	/// A workshop's site keeps its wood on the workshop's own wood pile
	Workshop,
	/// A worship site's one pile stands at a point of its model
	WorshipSite,
	/// A temple's six piles stand round its heart
	Temple,
	/// A wonder's one pile stands at a fixed point of the wonder
	Wonder,
	/// Each other thing with the fixed mark has one pile beyond it, away from its door: a building of the abodes, a
	/// miracle dispenser, a field, a feature, flowers, an animated static, a rock or the altar of a worship site
	Beyond,
};

/// What a site needs to know of its thing to choose its piles
struct SiteThing
{
	bool workshop {false};
	bool worshipSite {false};
	bool temple {false};
	bool wonder {false};
	bool fixedKind {false};
};

[[nodiscard]] constexpr SitePiles PilesOf(const SiteThing& thing)
{
	if (thing.workshop)
	{
		return SitePiles::Workshop;
	}
	if (thing.worshipSite)
	{
		return SitePiles::WorshipSite;
	}
	if (thing.temple)
	{
		return SitePiles::Temple;
	}
	if (!thing.fixedKind)
	{
		return SitePiles::None;
	}
	return thing.wonder ? SitePiles::Wonder : SitePiles::Beyond;
}

/// Which of a temple site's piles, met in order, gets or gives the wood at a place: the nearest by the whole map distance
/// from the place. An empty slot (no distance) does not count. The nearest distance so far is kept as a float. Only a
/// whole distance that is strictly less than that float replaces it, so the first of equals stays.
[[nodiscard]] std::optional<size_t> NearestPile(std::span<const std::optional<int32_t>> distances);

/// Where any other building's site puts its one pile of wood, made for the first wood brought: beyond the building on
/// the side away from its door, as far out from the building as the door is plus four metres, turned an eighth of a
/// turn either way at random, and facing back towards the building. The building and its door are map positions, and
/// the step is added to the map position of the building in whole map units.
struct PilePlace
{
	map_coords::MapCoords position;
	float yAngle;
};
inline constexpr float k_PileBeyondDoor = 4.0f;
[[nodiscard]] PilePlace StandardPilePlace(const map_coords::MapCoords& building, const map_coords::MapCoords& door,
                                          const FloatRandom& floatRandom);

/// A wonder's site puts its one pile at a fixed point of the wonder: nine metres along its x axis and fifty metres back
/// along its z axis, turned and sized with the wonder. The pile has the wonder's turn. The sums are made in this order,
/// each one rounded to a float. The game makes a map position from this world point, so the height of the point gives
/// the altitude of the pile above the land.
inline constexpr float k_WonderPileSide = 9.0f;
inline constexpr float k_WonderPileBack = 50.0f;
[[nodiscard]] glm::vec3 WonderPilePoint(glm::vec3 position, const glm::mat3& rotation, glm::vec3 scale);

/// The order of a town's sites in its list: the newest first. Each site has the number that its town gave it when the
/// town added it, and a newer site has a higher number. Sites with the same number keep their order. The result holds
/// the places of the sites in the given numbers.
[[nodiscard]] std::vector<size_t> NewestFirst(std::span<const uint32_t> numbers);

/// Of a town's sites opened to mend its buildings, the one wanting its builders most, none when none wants them at all.
/// The earlier one on a tie.
struct RepairCandidate
{
	bool repair;
	float desireToBeRepaired;
};
[[nodiscard]] std::optional<size_t> BestRepairSite(std::span<const RepairCandidate> sites);

/// What becomes of one of a site's piles when the site closes:
/// - The pile of a workshop stays the pile of the workshop, with all its wood.
/// - Another empty pile goes.
/// - Another pile with wood in it stays as a pile of its own and calls the villagers to come for its wood.
enum class LeftoverPile : uint8_t
{
	Remove,
	CallForWood,
	Keep,
};
[[nodiscard]] LeftoverPile WhenSiteCloses(uint32_t woodInPile, bool workshopPile);

/// The kinds of site, as the wood its town counts at its sites sees them
enum class SiteWoodKind : uint8_t
{
	WorshipSite,
	Temple,
	/// A workshop keeps the wood of its site in the workshop, on the wood pile of the workshop
	Workshop,
	Other,
};
/// The wood a town counts at its building sites, after one of its sites takes in some wood and gives out some. The
/// town never counts the wood at the site of a worship site or a workshop. The temple site's wood is counted when it
/// comes in, but not taken off when builders take it away, as in the original game.
[[nodiscard]] constexpr float WoodAtSitesAfter(float counted, SiteWoodKind kind, uint32_t added, uint32_t removed)
{
	if (kind == SiteWoodKind::WorshipSite || kind == SiteWoodKind::Workshop)
	{
		return counted;
	}
	counted += static_cast<float>(added);
	if (kind == SiteWoodKind::Other)
	{
		counted -= static_cast<float>(removed);
	}
	return counted;
}

/// Whether a building site takes a resource that it gets:
/// - A temple's site takes all resources that come to a point. It takes nothing that comes to no point.
/// - A workshop's site gives all resources to its workshop. The workshop keeps only wood.
/// - All other sites take only wood. A script's "any" resource gets nothing.
[[nodiscard]] constexpr bool SiteTakesIn(SiteWoodKind kind, ResourceType type, bool atPoint)
{
	switch (kind)
	{
	case SiteWoodKind::Temple:
		return atPoint;
	case SiteWoodKind::Workshop:
		return true;
	case SiteWoodKind::WorshipSite:
	case SiteWoodKind::Other:
		break;
	}
	return type == ResourceType::Wood;
}

/// Whether a building site gives a resource that something asks of it:
/// - A temple's site gives only wood to a hand. To all other askers it gives from its piles, for all resources.
/// - A workshop's site asks its workshop, which gives food and wood.
/// - All other sites give only wood. A script's "any" resource gets nothing.
[[nodiscard]] constexpr bool SiteGivesOut(SiteWoodKind kind, ResourceType type, bool toHand)
{
	switch (kind)
	{
	case SiteWoodKind::Temple:
		return !toHand || type == ResourceType::Wood;
	case SiteWoodKind::Workshop:
		return type == ResourceType::Food || type == ResourceType::Wood;
	case SiteWoodKind::WorshipSite:
	case SiteWoodKind::Other:
		break;
	}
	return type == ResourceType::Wood;
}

/// Whether a town removes its site at a building on its turn: the site has no use once the building has gone, or once
/// the building is built and has its full life again
[[nodiscard]] constexpr bool HasNoUse(bool buildingThere, bool built, bool whole)
{
	return !buildingThere || (built && whole);
}

/// Of the sites wanting builders (or all of them for a builder disciple), the one whose building's nearest edge is
/// nearest, each distance weighed by how much the site wants villagers. The earlier one on a tie.
struct SiteCandidate
{
	bool wantsBuilders;
	float distanceToEdge;
	float desireForVillagers;
};
[[nodiscard]] std::optional<size_t> BestSite(std::span<const SiteCandidate> sites, bool anyway);

/// The map position out from a building towards a place by a distance: the map position of the building plus a step of
/// the distance at the angle from the building to the place, added in whole map units. The altitude of the building
/// stays. With the building's radius as the distance, this is the edge of the building nearest the place. A closed
/// site's workers step back to it with the radius and two metres.
[[nodiscard]] map_coords::MapCoords OutFrom(const map_coords::MapCoords& building, const map_coords::MapCoords& place,
                                            float distance);

/// A builder's place round a building as a walk goal: the whole map units of the place's x and z, at altitude 0
[[nodiscard]] map_coords::MapCoords PlaceGoal(glm::vec3 place);

/// Where a villager gets wood from: its store, a big forest or a forest, by how far each is and what it already
/// carries. For a building, the store counts only when it holds more than the villager has room for, and a forest
/// counts half.
enum class WoodSource : uint8_t
{
	None,
	Store,
	BigForest,
	Forest,
};
struct WoodSourceInputs
{
	bool forBuilding;
	float distanceToStore;
	uint32_t storeWood;
	int32_t room;
	int32_t maxWoodCarried;
	std::optional<float> distanceToForest;
	bool forestHasBigForest;
	float maxDistance;
};
[[nodiscard]] WoodSource DecideWoodSource(const WoodSourceInputs& in);

} // namespace openblack::building_site
