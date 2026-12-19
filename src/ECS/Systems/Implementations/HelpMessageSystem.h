/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <array>

#include <entt/entity/entity.hpp>

#include "Common/GameRandom.h"
#include "ECS/Systems/HelpMessageSystemInterface.h"
#include "Help/HelpMessages.h"
#include "Help/HelpNumbers.h"
#include "Help/HelpQuery.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class HelpMessageSystem final: public HelpMessageSystemInterface
{
public:
	/// The sets and the help texts of the game that the edition selected
	explicit HelpMessageSystem(help_messages::Sets sets = help_messages::SetsOf(edition::Edition::Base),
	                           help_numbers::Numbers numbers = {})
	    : _sets(sets)
	    , _numbers(numbers)
	{
	}

	void SaveState(reflection::BinaryWriter& out) const override;
	bool LoadState(reflection::BinaryReader& in) override;
	// NOLINTNEXTLINE(google-default-arguments): each override keeps the default of the interface
	bool RunMessage(uint32_t first, uint32_t last, help_messages::Script script,
	                std::optional<std::pair<uint32_t, float>> townNeed = std::nullopt) override;
	// NOLINTNEXTLINE(google-default-arguments): each override keeps the default of the interface
	bool RunMessageSet(size_t set, std::optional<help_messages::Texts> thing = std::nullopt) override;
	void TriggerCategory(uint32_t category) override;
	void HelpQuery() override;
	void DoHelpQuery(const player_commands::HelpQuery& query) override;
	void ProcessTurn() override;
	void ClearRecord() override;
	uint32_t HelpRand(int32_t n) override;
	float HelpFloatRand(float x) override;

	[[nodiscard]] const help_messages::SetCounts& GetSentCounts() const override { return _sent; }
	[[nodiscard]] const std::vector<Started>& GetStarted() const override { return _started; }

private:
	/// Says the Help key's answer; a set that says a thing's texts says these
	void Say(const help_query::Answer& answer, std::optional<help_messages::Texts> thing);
	void Remember(Started started);

	help_messages::Sets _sets;
	help_numbers::Numbers _numbers;
	/// Each set's count of being said, and the turn it last was; each category's turn
	help_messages::SetCounts _sent {};
	help_messages::SetCounts _sentTurn {};
	std::array<uint32_t, 16> _categoryTurn {};
	/// The banter sets used since they were last all cleared
	uint16_t _banterUsed {0};
	/// The last set said, and the turn the last message started
	std::optional<size_t> _lastSet;
	uint32_t _messageTurn {0};
	std::vector<Started> _started;
	/// The seed of the random numbers of the help
	uint32_t _randomSeed {game_random::k_InitialSeed};
};

} // namespace openblack::ecs::systems
