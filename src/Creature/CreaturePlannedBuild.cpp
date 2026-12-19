/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreaturePlannedBuild.h"

#include <cmath>
#include <cstdlib>

#include <algorithm>

using namespace openblack;
using namespace openblack::creature_planned_build;
using creature_mind::Step;

namespace
{
/// The clips of the static action that casts up: the start, the loop and the end
constexpr std::array<size_t, 3> k_CastUpSequence {k_CastUpStatic - 1, k_CastUpStatic, k_CastUpStatic + 1};

/// A distance in metres as map units, as the game makes the corners of the square of ground: times 65536, times the
/// float 0.1, truncated. The product is exact in a double, as it is in the game.
int32_t CornerUnits(double metres)
{
	return static_cast<int32_t>(metres * 65536.0 * static_cast<double>(0.1f));
}
} // namespace

std::optional<std::vector<Step>> creature_planned_build::Steps(Agenda agenda, Building building, uint32_t town)
{
	switch (agenda)
	{
	case Agenda::None:
		return std::nullopt;
	case Agenda::PlanThenBuild:
	{
		// The abode is cast up with a beam to the plan. The civic building only takes the static action that casts up.
		const bool abode = building == Building::Abode;
		const Step cast = abode ? Step {.kind = Step::Kind::CastPlan,
		                                .seconds = k_CastUpSeconds,
		                                .animation = k_CastUpStatic,
		                                .sequence = k_CastUpSequence}
		                        : Step {.kind = Step::Kind::Static,
		                                .seconds = k_CastUpSeconds,
		                                .animation = k_CastUpStatic,
		                                .sequence = k_CastUpSequence};
		return std::vector<Step> {
		    {.kind = abode ? Step::Kind::PlanAbode : Step::Kind::PlanCivicBuilding, .object = town},
		    {.kind = Step::Kind::GoNearPlan},
		    {.kind = Step::Kind::FacePlan},
		    cast,
		    {.kind = Step::Kind::StartPlan, .object = town},
		};
	}
	}
	return std::nullopt;
}

int32_t creature_planned_build::SearchPlaces(glm::ivec2 areaMin, glm::ivec2 areaMax)
{
	const auto across =
	    std::abs(static_cast<int32_t>(map_coords::CellOf(areaMin.x)) - static_cast<int32_t>(map_coords::CellOf(areaMax.x)));
	const auto down =
	    std::abs(static_cast<int32_t>(map_coords::CellOf(areaMin.y)) - static_cast<int32_t>(map_coords::CellOf(areaMax.y)));
	const auto side = std::max(across, down) + 2;
	return side * side;
}

double creature_planned_build::VariationInAltitude(const map_coords::MapCoords& coords, const GroundAt& groundAt)
{
	const auto metres = map_coords::ToMetres(coords);
	const auto corner = [&metres, &groundAt](double alongX, double alongZ) {
		return groundAt(map_coords::MapCoords {.x = CornerUnits(static_cast<double>(metres.x) + alongX),
		                                       .z = CornerUnits(static_cast<double>(metres.y) + alongZ),
		                                       .altitude = 0.0f});
	};
	constexpr auto k_Side = static_cast<double>(k_CornerMetres);
	const std::array heights {corner(0.0, 0.0), corner(k_Side, 0.0), corner(0.0, k_Side), corner(k_Side, k_Side)};
	const auto [lowest, highest] = std::ranges::minmax(heights);
	// The difference of two floats is exact in a double, as it is in the game
	return static_cast<double>(highest) - static_cast<double>(lowest);
}

std::optional<map_coords::MapCoords> creature_planned_build::FindPlace(map_coords::MapCoords centre, int32_t places,
                                                                       const GroundAt& groundAt, const FitsAt& fits)
{
	map_coords::Spiral spiral;
	auto at = centre;
	for (auto left = places; left > 0; --left)
	{
		if (VariationInAltitude(at, groundAt) < k_SteepestVariation)
		{
			float angle = 0.0f;
			for (uint32_t tried = 0; tried < k_TriedAngles; ++tried)
			{
				if (fits(at, angle))
				{
					return at;
				}
				angle += k_AngleStep;
			}
		}
		map_coords::AddCells(at, spiral.Next());
	}
	return std::nullopt;
}

bool creature_planned_build::WantsCivic(const CivicTown& town, size_t number, int32_t populationWhenNeeded)
{
	if (number >= town.built.size() || town.built.at(number) != 0 || populationWhenNeeded < 0)
	{
		return false;
	}
	if (populationWhenNeeded != 0)
	{
		// A town with no people and no homeless gives no share, and the test passes, as in the game
		const auto share = static_cast<double>(town.homeless) / static_cast<double>(static_cast<int32_t>(town.people));
		if (!std::isnan(share) && !(share < static_cast<double>(k_MostHomelessShare)))
		{
			return false;
		}
	}
	return populationWhenNeeded <= static_cast<int32_t>(town.people);
}

std::optional<size_t>
creature_planned_build::ChooseCivic(const CivicTown& town,
                                    const std::function<std::optional<int32_t>(size_t)>& populationWhenNeeded,
                                    const std::function<bool(size_t)>& hasSite)
{
	for (size_t number = 0; number < k_CivicNumbers; ++number)
	{
		if (town.built.at(number) != 0)
		{
			continue;
		}
		const auto population = populationWhenNeeded(number);
		if (population.has_value() && WantsCivic(town, number, *population) && !hasSite(number))
		{
			return number;
		}
	}
	return std::nullopt;
}
