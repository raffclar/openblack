/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ClanCreatureSystem.h"

#include <utility>

#include <spdlog/spdlog.h>

#include "Online/CreatureUpload.h"

namespace openblack::ecs::systems
{

namespace
{
/// The code of the lobby's refusal when it has no new result of a game that the player played for the clan
constexpr std::string_view k_NoResultYet = "no_clan_result";

void Log(spdlog::level::level_enum level, std::string_view text)
{
	if (const auto logger = spdlog::get("game"))
	{
		logger->log(level, text);
	}
}
} // namespace

ClanCreatureSystem::ClanCreatureSystem(LobbyOf lobby, UserDataOf userData)
    : _lobby(std::move(lobby))
    , _userData(std::move(userData))
{
}

void ClanCreatureSystem::UseClan(std::optional<int64_t> clan)
{
	// The same clan again keeps the answer that the lobby gave for it
	if (clan == _clan)
	{
		return;
	}
	++_generation;
	_clan = clan;
	_reply.reset();
	auto* lobby = _lobby ? _lobby() : nullptr;
	if (!clan.has_value() || lobby == nullptr)
	{
		return;
	}
	lobby->GetClanCreature(*clan, [this, generation = _generation](LobbyResult<lobby_api::ClanCreatureReply>&& result) {
		if (generation != _generation)
		{
			return;
		}
		if (!result.Ok())
		{
			// With no answer, the god brings the creature of the player's profile
			Log(spdlog::level::warn, "The lobby did not give the clan creature");
			return;
		}
		_reply = std::move(*result.value);
		Log(spdlog::level::info, _reply->kind == lobby_api::ClanCreatureKind::Stored ? "The lobby gave the stored clan creature"
		                         : _reply->kind == lobby_api::ClanCreatureKind::Create
		                             ? "The lobby gave the order for a new clan creature"
		                             : "The clan has no creature");
	});
}

std::optional<ClanStartCreature> ClanCreatureSystem::StartCreature() const
{
	if (!_clan.has_value() || !_reply.has_value())
	{
		return std::nullopt;
	}
	auto file = creature_upload::StartData(*_reply);
	if (!file.has_value())
	{
		return std::nullopt;
	}
	// The stored clan creature starts at the alignment kept with it. The order for a new creature has an alignment of 0.
	const float alignment = _reply->kind == lobby_api::ClanCreatureKind::Stored && _reply->creature.has_value()
	                            ? _reply->creature->alignment
	                            : 0.0f;
	return ClanStartCreature {.file = std::move(*file), .alignment = alignment};
}

void ClanCreatureSystem::KeepCreatureFile(std::vector<uint8_t> file)
{
	_keptFile = std::move(file);
}

ClanUpload ClanCreatureSystem::SendAtGameEnd(float godAlignment)
{
	if (!_clan.has_value())
	{
		return ClanUpload::NoClan;
	}
	if (_keptFile.empty())
	{
		return ClanUpload::NoCreatureFile;
	}
	// With no answer, the stored creature of the clan is not known. The game does not put a different creature in its place.
	if (!_reply.has_value())
	{
		Log(spdlog::level::warn, "The clan creature does not go to the lobby: the lobby did not give the clan creature before");
		return ClanUpload::NoAnswer;
	}
	// The second buffer is the second buffer of the stored clan creature, or else the user data of the player
	const bool storedUserData = _reply->creature.has_value() && !_reply->creature->physique.empty();
	const auto userData = storedUserData ? _reply->creature->physique : _userData ? _userData() : std::vector<uint8_t> {};
	if (userData.empty())
	{
		Log(spdlog::level::warn, "The clan creature does not go to the lobby: the player has no profile");
		return ClanUpload::NoUserData;
	}
	auto creature = creature_upload::PackClanCreature(godAlignment, _keptFile, userData);
	if (!creature.has_value())
	{
		Log(spdlog::level::warn, "The clan creature does not go to the lobby: the kept file is not a creature file");
		return ClanUpload::BadCreatureFile;
	}
	auto* lobby = _lobby ? _lobby() : nullptr;
	if (lobby == nullptr)
	{
		return ClanUpload::NoLobby;
	}
	// A later end box replaces the upload that still waits for the result
	_upload = Upload {.clan = *_clan, .creature = std::move(*creature)};
	FollowResults(*lobby);
	SendUpload();
	return ClanUpload::Sent;
}

void ClanCreatureSystem::SendUpload()
{
	auto* lobby = _lobby ? _lobby() : nullptr;
	if (lobby == nullptr || !_upload.has_value())
	{
		_upload.reset();
		return;
	}
	_upload->call = ++_calls;
	_upload->inFlight = true;
	_upload->resultCame = false;
	Log(spdlog::level::info, "The clan creature goes to the lobby");
	lobby->PutClanCreature(_upload->clan, _upload->creature,
	                       [self = std::weak_ptr(_self), call = _upload->call](LobbyResult<LobbyDone>&& result) {
		                       if (const auto system = self.lock(); system != nullptr)
		                       {
			                       (*system)->UploadAnswered(call, result);
		                       }
	                       });
}

void ClanCreatureSystem::UploadAnswered(uint32_t call, const LobbyResult<LobbyDone>& result)
{
	if (!_upload.has_value() || _upload->call != call)
	{
		return;
	}
	_upload->inFlight = false;
	if (result.Ok())
	{
		Log(spdlog::level::info, "The lobby took the clan creature");
		EndUpload();
		return;
	}
	if (result.error.code != k_NoResultYet)
	{
		Log(spdlog::level::warn, "The lobby did not take the clan creature");
		EndUpload();
		return;
	}
	if (_upload->resultCame)
	{
		SendUpload();
		return;
	}
	Log(spdlog::level::info, "The clan creature waits for the result of the game");
}

void ClanCreatureSystem::ResultCame()
{
	if (!_upload.has_value())
	{
		return;
	}
	if (_upload->inFlight)
	{
		_upload->resultCame = true;
		return;
	}
	SendUpload();
}

void ClanCreatureSystem::FollowResults(LobbyClientSystemInterface& lobby)
{
	if (_listener.has_value())
	{
		return;
	}
	_listener = lobby.AddEventListener([self = std::weak_ptr(_self)](const lobby_api::PushEvent& event) {
		// After a "resync", events are lost, and the event of the result can be one of them
		const bool canBeResult = event.type == lobby_api::events::k_PointsChanged || event.type == lobby_api::events::k_Resync;
		if (const auto system = self.lock(); system != nullptr && canBeResult)
		{
			(*system)->ResultCame();
		}
	});
}

void ClanCreatureSystem::EndUpload()
{
	_upload.reset();
	auto* lobby = _lobby ? _lobby() : nullptr;
	if (lobby != nullptr && _listener.has_value())
	{
		lobby->RemoveEventListener(*_listener);
	}
	_listener.reset();
}

} // namespace openblack::ecs::systems
