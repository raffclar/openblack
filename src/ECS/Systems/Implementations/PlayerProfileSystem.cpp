/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "PlayerProfileSystem.h"

#include <cstdlib>

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <string>
#include <system_error>
#include <tuple>
#include <utility>

#include <spdlog/spdlog.h>

#include "Common/PlayerProfiles.h"
#include "Gui/TextDatabase.h"

using namespace openblack;
using namespace openblack::ecs::systems;

namespace
{
/// A developer's run plays as this profile, never kept
player_profiles::Profile DeveloperProfile()
{
	return {.name = std::string(player_profiles::k_DeveloperName),
	        .creatureFile = std::string(player_profiles::k_DeveloperCreatureFile),
	        .creatureName = std::string(player_profiles::k_DeveloperName),
	        .symbol = 0};
}

/// The profiles of the profiles' file in a folder, none when the file is not there
player_profiles::Profiles ReadProfilesIn(const std::filesystem::path& folder)
{
	std::ifstream stream(folder / PlayerProfileSystem::k_ProfilesFile, std::ios::binary);
	if (!stream)
	{
		return {};
	}
	const std::string text {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
	return player_profiles::Read(text);
}

/// Copies each creature file of the other game into the creature folder of this game, when this game has no creature
/// folder yet. The installer of the original Creature Isle makes its creature folder and copies the creatures of the
/// base game into it. Thus the creature folder of the base game at the first start of Creature Isle is the one copied.
void CopyCreaturesOnce(const std::filesystem::path& from, const std::filesystem::path& to)
{
	std::error_code error;
	if (std::filesystem::exists(to, error) || error)
	{
		return;
	}
	std::filesystem::create_directories(to, error);
	if (error || !std::filesystem::is_directory(from, error))
	{
		return;
	}
	size_t copied = 0;
	for (const auto& entry : std::filesystem::directory_iterator(from, error))
	{
		if (entry.is_regular_file(error) && std::filesystem::copy_file(entry.path(), to / entry.path().filename(),
		                                                               std::filesystem::copy_options::skip_existing, error))
		{
			++copied;
		}
	}
	if (const auto logger = spdlog::get("game"); logger != nullptr)
	{
		SPDLOG_LOGGER_INFO(logger, "Copied {} creature files of the base game into {}", copied,
		                   player_profiles::PathForLog(to));
	}
}
} // namespace

PlayerProfileSystem::Machine PlayerProfileSystem::ThisMachine()
{
	return {.accountName =
	            []() {
		            for (const char* variable : {"USERNAME", "USER"})
		            {
			            // NOLINTNEXTLINE(concurrency-mt-unsafe): read on the game's thread
			            if (const char* name = std::getenv(variable); name != nullptr && *name != '\0')
			            {
				            return gui::ToUtf16(name);
			            }
		            }
		            return std::u16string {};
	            },
	        .ticks =
	            []() {
		            const auto now = std::chrono::steady_clock::now().time_since_epoch();
		            return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(now).count());
	            }};
}

PlayerProfileSystem::PlayerProfileSystem(player_profiles::Store store)
    : PlayerProfileSystem(std::move(store), ThisMachine())
{
}

PlayerProfileSystem::PlayerProfileSystem(player_profiles::Store store, Machine machine)
    : _store(std::move(store))
    , _machine(std::move(machine))
{
	if (_store.takesFrom.has_value() && _store.creatureMinds.has_value())
	{
		CopyCreaturesOnce(_store.takesFrom->creatureMinds, *_store.creatureMinds);
	}
	if (_store.developer)
	{
		const auto profile = DeveloperProfile();
		_profiles = {.profiles = {profile}, .current = profile.name};
		return;
	}
	if (!_store.folder.has_value())
	{
		return;
	}
	_profiles = ReadProfilesIn(*_store.folder);
	if (_store.takesFrom.has_value())
	{
		auto joined = player_profiles::Join(_profiles, ReadProfilesIn(_store.takesFrom->folder));
		_profiles = std::move(joined.profiles);
		_notPlayed = std::move(joined.notPlayed);
		_otherNames = std::move(joined.otherNames);
	}
}

bool PlayerProfileSystem::CurrentProfileHasCreature() const
{
	const auto file = CreatureFile();
	if (!file.has_value() || !_store.creatureMinds.has_value())
	{
		return false;
	}
	std::error_code error;
	return std::filesystem::exists(*_store.creatureMinds / *file, error);
}

std::optional<player_profiles::Profile> PlayerProfileSystem::GetCurrentProfile() const
{
	if (const auto* profile = player_profiles::Current(_profiles); profile != nullptr)
	{
		return *profile;
	}
	return std::nullopt;
}

std::optional<std::string> PlayerProfileSystem::CreatureFile() const
{
	if (const auto* profile = player_profiles::Current(_profiles); profile != nullptr)
	{
		return profile->creatureFile;
	}
	return std::nullopt;
}

std::optional<std::filesystem::path> PlayerProfileSystem::SavedGamesFolder() const
{
	const auto* profile = player_profiles::Current(_profiles);
	if (profile == nullptr || !_store.folder.has_value())
	{
		return std::nullopt;
	}
	// Each player has a folder in the profile folder, with the name that the game makes from the name of the profile
	return *_store.folder / player_profiles::ProfileKey(gui::ToUtf16(profile->name)) / "Saved Games";
}

player_profiles::NameCheck PlayerProfileSystem::CheckNewName(std::u16string_view name) const
{
	return player_profiles::CheckNewName(_profiles, name);
}

void PlayerProfileSystem::CreateProfile(std::u16string_view name, int symbol)
{
	const auto accountName = _machine.accountName ? _machine.accountName() : std::u16string {};
	const auto ticks = _machine.ticks ? _machine.ticks() : 0u;
	const auto made = player_profiles::Add(_profiles, name, accountName, player_profiles::CreatureFileName(ticks), symbol);
	// The profile made is the one played from now on
	_profiles.current = made.name;
	if (_store.takesFrom.has_value())
	{
		player_profiles::ListOtherFirst(_profiles, _otherNames);
	}
	if (const auto logger = spdlog::get("game"); logger != nullptr)
	{
		SPDLOG_LOGGER_INFO(logger, "Made a player profile, its creature to be kept in {}", made.creatureFile);
	}
	Save();
}

player_profiles::Profile* PlayerProfileSystem::CurrentProfile()
{
	const auto found = std::ranges::find(_profiles.profiles, _profiles.current, &player_profiles::Profile::name);
	return found != _profiles.profiles.end() ? &*found : nullptr;
}

bool PlayerProfileSystem::SelectProfile(std::u16string_view name)
{
	if (!player_profiles::Select(_profiles, name))
	{
		return false;
	}
	// A profile of the other game becomes one of this game when the player plays it
	std::erase(_notPlayed, _profiles.current);
	if (const auto logger = spdlog::get("game"); logger != nullptr)
	{
		const auto* current = CurrentProfile();
		SPDLOG_LOGGER_INFO(logger, "Playing as the player profile of the creature file {}",
		                   current != nullptr ? current->creatureFile : std::string());
	}
	Save();
	return true;
}

bool PlayerProfileSystem::DeleteProfile(std::u16string_view name)
{
	const auto* profile = player_profiles::Find(_profiles, name);
	const auto creatureFile = profile != nullptr ? profile->creatureFile : std::string {};
	if (!player_profiles::Remove(_profiles, name))
	{
		return false;
	}
	std::erase_if(_notPlayed, [name](const std::string& kept) { return player_profiles::SameName(gui::ToUtf16(kept), name); });
	// The profile's creature goes with it: its mind file is deleted, but its physique file beside it stays, as in the
	// game
	if (_store.creatureMinds.has_value() && !creatureFile.empty())
	{
		std::error_code error;
		std::filesystem::remove(*_store.creatureMinds / creatureFile, error);
	}
	if (const auto logger = spdlog::get("game"); logger != nullptr)
	{
		SPDLOG_LOGGER_INFO(logger, "Deleted the player profile of the creature file {}", creatureFile);
	}
	Save();
	return true;
}

void PlayerProfileSystem::EditCurrentProfile(std::u16string_view creatureName, int symbol)
{
	auto* profile = CurrentProfile();
	if (profile == nullptr)
	{
		return;
	}
	const auto before = *profile;
	player_profiles::Edit(*profile, creatureName, symbol);
	if (*profile != before)
	{
		Save();
	}
}

void PlayerProfileSystem::SetCurrentSettings(const player_profiles::Settings& settings)
{
	auto* profile = CurrentProfile();
	if (profile == nullptr || profile->settings == settings)
	{
		return;
	}
	profile->settings = settings;
	Save();
}

void PlayerProfileSystem::SetCurrentKeys(const std::map<uint32_t, player_profiles::KeptKey>& keys)
{
	auto* profile = CurrentProfile();
	if (profile == nullptr || profile->keys == keys)
	{
		return;
	}
	profile->keys = keys;
	Save();
}

void PlayerProfileSystem::SetCurrentAlignment(double alignment)
{
	auto* profile = CurrentProfile();
	if (profile == nullptr || profile->alignment == alignment)
	{
		return;
	}
	profile->alignment = alignment;
	Save();
}

void PlayerProfileSystem::StartPlaying(int64_t now)
{
	_gameStarted = now;
}

void PlayerProfileSystem::StopPlaying(int64_t now)
{
	auto* profile = CurrentProfile();
	if (profile == nullptr)
	{
		return;
	}
	profile->statistics.secondsPlayed = player_profiles::TimePlayed(profile->statistics.secondsPlayed, _gameStarted, now);
	_gameStarted = now;
	Save();
}

uint32_t PlayerProfileSystem::TimePlayed(int64_t now) const
{
	const auto* profile = player_profiles::Current(_profiles);
	return player_profiles::TimePlayed(profile != nullptr ? profile->statistics.secondsPlayed : 0u, _gameStarted, now);
}

void PlayerProfileSystem::CountSave()
{
	if (auto* profile = CurrentProfile(); profile != nullptr)
	{
		++profile->statistics.saves;
	}
}

void PlayerProfileSystem::CountLoad()
{
	if (auto* profile = CurrentProfile(); profile != nullptr)
	{
		++profile->statistics.loads;
	}
}

uint32_t PlayerProfileSystem::TakeLandAutosave(uint32_t land)
{
	auto* profile = CurrentProfile();
	if (profile == nullptr)
	{
		return 0;
	}
	const auto count = profile->landAutosaves[land];
	profile->landAutosaves[land] = count + 1;
	return count;
}

std::function<bool()> PlayerProfileSystem::ProfilesFileJob() const
{
	if (_store.developer || !_store.folder.has_value())
	{
		return {};
	}
	// The job keeps a copy of the text, so the profiles can change before it runs
	return [folder = *_store.folder, text = player_profiles::Write(player_profiles::OwnProfiles(_profiles, _notPlayed))]() {
		std::error_code error;
		std::filesystem::create_directories(folder, error);
		const auto path = folder / k_ProfilesFile;
		std::ofstream stream(path, std::ios::binary | std::ios::trunc);
		stream << text;
		if (const auto logger = spdlog::get("game"); !stream && logger != nullptr)
		{
			SPDLOG_LOGGER_WARN(logger, "The player profiles could not be written to {}", player_profiles::PathForLog(path));
		}
		return static_cast<bool>(stream);
	};
}

void PlayerProfileSystem::Save() const
{
	if (const auto job = ProfilesFileJob(); job)
	{
		std::ignore = job();
	}
}
