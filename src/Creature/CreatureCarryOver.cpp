/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureCarryOver.h"

#include <algorithm>
#include <functional>
#include <string>

#include <MindFile.h>
#include <PhysiqueFile.h>

#include "Enums.h"
#include "LeashRules.h"

using namespace openblack;
using namespace openblack::creature_carry_over;

map_coords::MapCoords creature_carry_over::ArrivalCoords(glm::vec2 place)
{
	return map_coords::CellCentre(map_coords::CellOf(map_coords::ToFixed(place.x)),
	                              map_coords::CellOf(map_coords::ToFixed(place.y)));
}

map_coords::MapCoords creature_carry_over::TykeArrivalCoords(glm::vec2 master, glm::vec2 temple)
{
	return ArrivalCoords(master + (master - temple));
}

creature_carry_over::KeptFiles creature_carry_over::KeptFilesIn(const std::filesystem::path& folder,
                                                                std::string_view profileFile)
{
	return {.mind = folder / std::string(profileFile),
	        .physique = folder / creaturemind::PhysiqueFileName(profileFile),
	        .tyke = folder / ("T" + std::string(profileFile))};
}

bool creature_carry_over::SavesAsItLives(uint32_t turnsBefore, uint32_t turnsNow)
{
	if (turnsNow == 0)
	{
		return false;
	}
	const bool atMultiple = turnsNow % k_SaveEveryTurns == 0;
	const bool steppedPast = turnsNow > turnsBefore && turnsNow / k_SaveEveryTurns > turnsBefore / k_SaveEveryTurns;
	return atMultiple || steppedPast;
}

bool creature_carry_over::WritesToPlayersFiles(const WriteFacts& facts)
{
	return facts.networkGame ? facts.broughtHere : facts.localPlayers;
}

std::array<bool, 4> creature_carry_over::LeashesTaughtAtStage(int32_t stage)
{
	std::array<bool, 4> taught {};
	const auto teach = [&taught](LeashType type) { taught.at(static_cast<size_t>(type)) = true; };
	switch (stage)
	{
	case 6:
	case 8:
	case 9:
	case 10:
		teach(LeashType::Evil);
		teach(LeashType::Good);
		teach(LeashType::Rope);
		break;
	case 4:
	case 12:
		teach(LeashType::Rope);
		break;
	default:
		break;
	}
	return taught;
}

bool creature_carry_over::RestoreLostLeashes(creaturemind::MindFileData& mind)
{
	// A file of an old version keeps no leash words
	if (!mind.leashWords.has_value() || std::ranges::any_of(*mind.leashWords, [](uint32_t word) { return word != 0; }))
	{
		return false;
	}
	const auto taught = LeashesTaughtAtStage(mind.developmentPhase);
	if (std::ranges::none_of(taught, std::identity {}))
	{
		return false;
	}
	std::ranges::transform(taught, mind.leashWords->begin(), [](bool known) { return known ? 1u : 0u; });
	return true;
}
