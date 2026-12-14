/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "LandGenerator.h"

#include <algorithm>
#include <iterator>
#include <random>
#include <vector>

#include <SaveSlots.h>
#include <fmt/format.h>
#include <spdlog/spdlog.h>

#include "Common/DeveloperToolsGate.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/NetworkGameSystemInterface.h"
#include "ECS/Systems/SaveGameSystemInterface.h"
#include "Locator.h"
#include "Online/NetworkSession.h"

using namespace openblack;
using namespace openblack::editor;

namespace
{
/// What the generator does now: it loads a land on this computer, or it asks the game server of a network game. Nothing
/// when the player cannot open the editor (see developer_tools::LandGeneratorTabOf).
[[nodiscard]] std::optional<developer_tools::LandGeneratorTab> CurrentAct()
{
	const auto tab = developer_tools::CurrentLandGeneratorTab();
	if (tab == developer_tools::LandGeneratorTab::Hidden)
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The game refuses the land generator: the tab is {}",
		                   developer_tools::NameOf(tab));
		return std::nullopt;
	}
	return tab;
}

/// Sends a land request to the game server. Gives false when the request did not go.
bool AskServer(land_generator::Session& session, const game_socket::EditorLand& land, std::string_view name)
{
	const bool sent = Locator::networkGame::has_value() && Locator::networkGame::value().SendEditorLand(land);
	// The test tools find the words "The land generator asks the game server"
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The land generator asks the game server for {}: {}", name,
	                   sent ? "the request went" : "the request did not go");
	session.status = sent ? fmt::format("The game server starts the room again on {}", name)
	                      : std::string("The request did not go to the game server");
	return sent;
}
} // namespace

std::optional<uint32_t> land_generator::FreeSlot(std::span<const uint32_t> usedSlots)
{
	for (uint32_t slot = 0; slot <= gamesave::k_LastPlayerSlot; ++slot)
	{
		if (std::ranges::find(usedSlots, slot) == usedSlots.end())
		{
			return slot;
		}
	}
	return std::nullopt;
}

bool land_generator::IsOn(const Session& session, std::string_view landPath, bool asksServer)
{
	return (asksServer || session.returnSlot.has_value()) && generated_land::ChoicesOf(landPath).has_value();
}

int32_t land_generator::NetworkPlayers(int32_t chosen, std::span<const uint8_t> humanSlots, int32_t most)
{
	int32_t needed = chosen;
	for (const auto slot : humanSlots)
	{
		needed = std::max(needed, static_cast<int32_t>(slot) + 1);
	}
	return std::min(needed, std::max(chosen, most));
}

uint64_t land_generator::RandomSeed()
{
	std::random_device device;
	std::uniform_int_distribution<uint64_t> seeds;
	return seeds(device);
}

bool land_generator::Start(Session& session, uint64_t seed)
{
	const auto act = CurrentAct();
	// A network game keeps no save slot: the game server keeps the land from before the generator
	if (act == developer_tools::LandGeneratorTab::AsksServer)
	{
		session.returnSlot.reset();
		session.choices = {.seed = seed};
		return Generate(session);
	}
	if (!act.has_value() || !Locator::saveGameSystem::has_value() || !Locator::landSystem::has_value())
	{
		session.status = "The land generator is not available in this game";
		return false;
	}
	auto& saves = Locator::saveGameSystem::value();
	// The generator never writes over a save: it takes the first slot of the player's own saves that is empty
	std::vector<uint32_t> used;
	for (const auto& slot : saves.Slots())
	{
		used.push_back(slot.slot);
	}
	const auto slot = FreeSlot(used);
	if (!slot.has_value())
	{
		session.status = "Each save slot has a save. Delete a save in the save game room, then try again.";
		return false;
	}
	if (!saves.Save(*slot, k_SaveName))
	{
		session.status = fmt::format("The game did not save into slot {}, so the land generator did not start", *slot);
		return false;
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The land generator saved the game into slot {}", *slot);
	session.returnSlot = slot;
	session.choices = {.seed = seed};
	return Generate(session);
}

bool land_generator::Generate(Session& session)
{
	const auto act = CurrentAct();
	if (!act.has_value() || !Locator::landSystem::has_value())
	{
		session.status = "The land generator is not available in this game";
		return false;
	}
	session.choices = generated_land::Clamped(session.choices);
	if (act == developer_tools::LandGeneratorTab::AsksServer)
	{
		// Each human of the room gets a start area with a temple and a town
		const auto* network = Locator::networkGame::has_value() ? Locator::networkGame::value().Session() : nullptr;
		if (network != nullptr && network->GetStart().has_value())
		{
			std::vector<uint8_t> slots;
			std::ranges::transform(network->GetStart()->gods, std::back_inserter(slots), &game_socket::God::slot);
			const auto players = std::ranges::find(generated_land::ChoiceRanges(), &generated_land::Choices::players,
			                                       &generated_land::ChoiceRange::member);
			session.choices.players = NetworkPlayers(session.choices.players, slots, players->highest);
		}
		return AskServer(session, {.land = generated_land::PathOf(session.choices)},
		                 fmt::format("the land of seed {}", session.choices.seed));
	}
	if (!Locator::landSystem::value().LoadGeneratedLand(session.choices))
	{
		session.status = "The land did not load. The game folder must have the landscapes of the story.";
		return false;
	}
	session.status = fmt::format("The land of seed {} loaded", session.choices.seed);
	return true;
}

bool land_generator::Exit(Session& session)
{
	if (CurrentAct() == developer_tools::LandGeneratorTab::AsksServer)
	{
		return AskServer(session, {.landBefore = true}, "the land from before the land generator");
	}
	const auto slot = session.returnSlot;
	if (!slot.has_value() || !Locator::saveGameSystem::has_value())
	{
		return false;
	}
	// The generator stays on after a failed load, so that the player can try again
	if (!Locator::saveGameSystem::value().Load(*slot))
	{
		session.status = fmt::format("The save in slot {} did not load. It stays in the save game room.", *slot);
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The land generator did not load the save of slot {}", *slot);
		return false;
	}
	session.returnSlot.reset();
	session.status.clear();
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The land generator stopped and loaded the save of slot {}", *slot);
	return true;
}
