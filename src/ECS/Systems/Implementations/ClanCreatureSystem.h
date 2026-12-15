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

#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <LobbyApi.h>

#include "ECS/Systems/ClanCreatureSystemInterface.h"
#include "ECS/Systems/LobbyClientSystemInterface.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class ClanCreatureSystem final: public ClanCreatureSystemInterface
{
public:
	/// Gives the client of the lobby, or null when the game has none
	using LobbyOf = std::function<LobbyClientSystemInterface*()>;

	/// Gives the user data of the player, empty when the player has no profile
	using UserDataOf = std::function<std::vector<uint8_t>()>;

	ClanCreatureSystem(LobbyOf lobby, UserDataOf userData);

	void UseClan(std::optional<int64_t> clan) override;
	[[nodiscard]] std::optional<int64_t> UsedClan() const override { return _clan; }
	[[nodiscard]] std::optional<ClanStartCreature> StartCreature() const override;
	void KeepCreatureFile(std::vector<uint8_t> file) override;
	[[nodiscard]] std::span<const uint8_t> KeptCreatureFile() const override { return _keptFile; }
	ClanUpload SendAtGameEnd(float godAlignment) override;

private:
	/// The clan creature on its way to the lobby. The lobby takes it only after the game server told the lobby the result
	/// of the game, and the end box can open before that.
	struct Upload
	{
		int64_t clan {0};
		lobby_api::ClanCreature creature;
		/// Each call has a number, so that the answer of an earlier upload changes nothing
		uint32_t call {0};
		bool inFlight {false};
		/// The result came while the call was in flight
		bool resultCame {false};
	};

	void SendUpload();
	void UploadAnswered(uint32_t call, const LobbyResult<LobbyDone>& result);
	/// The lobby has a new result of a game of the player
	void ResultCame();
	void FollowResults(LobbyClientSystemInterface& lobby);
	void EndUpload();

	LobbyOf _lobby;
	UserDataOf _userData;
	std::optional<int64_t> _clan;
	/// The answer of the lobby for the clan that the player uses
	std::optional<lobby_api::ClanCreatureReply> _reply;
	/// Each new choice of a clan makes the answers of the earlier choices old
	uint32_t _generation {0};
	/// The creature file of the creature of this computer's god, which stays from game to game in one run
	std::vector<uint8_t> _keptFile;
	std::optional<Upload> _upload;
	uint32_t _calls {0};
	/// The listener for the results, while an upload is on its way
	std::optional<uint32_t> _listener;
	/// The callbacks of the lobby keep a weak pointer to this, so a late callback after the end of the system does nothing
	std::shared_ptr<ClanCreatureSystem*> _self {std::make_shared<ClanCreatureSystem*>(this)};
};

} // namespace openblack::ecs::systems
