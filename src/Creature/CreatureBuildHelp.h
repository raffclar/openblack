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

#include <optional>
#include <vector>

#include "Common/Edition.h"
#include "Creature/CreatureIdleMind.h"

/// How a creature helps a town to build a house: the steps of the action, and the step that builds. The step that builds
/// uses all the wood at the site of the building, and the building goes up by the share of its worth that the wood gives.
namespace openblack::creature_build_help
{

/// The agenda of the action that helps to build a house
enum class Agenda : uint8_t
{
	/// openblack does not make the agenda. In the base game nothing starts the action, so openblack has no steps for it.
	None,
	/// The creature turns to the building, holds the static action that casts up, then builds
	FaceThenBuild,
};

/// The rules of an edition for the help to build
struct Rule
{
	Agenda agenda {Agenda::None};
	/// Each other creature that sees the building as the creature builds sees the skill that builds
	bool onlookersSeeSkill {false};

	bool operator==(const Rule&) const = default;
};

/// The rule of the edition. The base game has no agenda for the action. Creature Isle has its own agenda, and the
/// creatures that see the creature build learn the skill.
[[nodiscard]] constexpr Rule RuleOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return {.agenda = Agenda::None, .onlookersSeeSkill = false};
	case edition::Edition::CreatureIsle:
		return {.agenda = Agenda::FaceThenBuild, .onlookersSeeSkill = true};
	}
	return {};
}

/// The skill that builds, by its row in the list of skills
constexpr size_t k_BuildSkill = 0;
/// The creature turns to the building for this long
constexpr float k_FaceBuildingSeconds = 0.1f;
/// The static action that casts up, by its clip in the creature's list, and how long it holds the loop
constexpr size_t k_CastUpStatic = 44;
constexpr float k_CastUpSeconds = 3.0f;

/// The steps that help to build the building, by its entity's number. None when the rule has no agenda.
[[nodiscard]] std::optional<std::vector<creature_mind::Step>> HelpBuildHouse(Agenda agenda, uint32_t building);

/// How much the building goes up when the creature builds with the wood at its site: the wood divided by the worth of
/// the building in wood. No wood gives nothing. A building with no worth in wood does not go up.
[[nodiscard]] float ShareOfWood(uint32_t wood, float woodValue);

/// Whether another creature sees the skill that builds: it is not the creature that builds, it can see the building and
/// its place, and it does not know the skill
[[nodiscard]] constexpr bool OnlookerSeesSkill(bool isBuilder, bool seesBuilding, bool seesPlace, bool knowsSkill) noexcept
{
	return !isBuilder && seesBuilding && seesPlace && !knowsSkill;
}

} // namespace openblack::creature_build_help
