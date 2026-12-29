/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Edition.h"

#include <cctype>

#include <algorithm>
#include <system_error>

#include "FileSystem/FileSystemInterface.h"

namespace openblack::edition
{
namespace
{
bool SameIgnoringCase(std::string_view a, std::string_view b) noexcept
{
	return std::ranges::equal(a, b, [](char x, char y) {
		return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
	});
}
} // namespace

std::optional<Edition> Parse(std::string_view text) noexcept
{
	for (const auto edition : {Edition::Base, Edition::CreatureIsle})
	{
		if (SameIgnoringCase(text, Id(edition)))
		{
			return edition;
		}
	}
	return std::nullopt;
}

std::string_view Id(Edition edition) noexcept
{
	switch (edition)
	{
	case Edition::Base:
		return "base";
	case Edition::CreatureIsle:
		return "creature-isle";
	}
	return "base";
}

std::string_view Name(Edition edition) noexcept
{
	switch (edition)
	{
	case Edition::Base:
		return "Black & White";
	case Edition::CreatureIsle:
		return "Creature Isle";
	}
	return "Black & White";
}

std::string_view Label(Edition edition) noexcept
{
	switch (edition)
	{
	case Edition::Base:
		return "BW";
	case Edition::CreatureIsle:
		return "CI";
	}
	return "BW";
}

StartFiles StartFilesOf(Edition edition) noexcept
{
	switch (edition)
	{
	case Edition::Base:
		return {.mapScript = "map.txt", .questFolder = "Quests"};
	case Edition::CreatureIsle:
		return {.mapScript = "CreatureIsles/IsleMap.txt",
		        .questFolder = "CreatureIsles",
		        .startupCommand = true,
		        .startQuestion = false,
		        .shownVersion = 100,
		        .settingsMapFile = true,
		        .settingsFilesInOwnFolder = true,
		        .playsWithNoChallengeFile = true,
		        .savesStartFiles = true};
	}
	return {.mapScript = "map.txt", .questFolder = "Quests"};
}

std::filesystem::path NamedStartFile(const std::filesystem::path& named, const StartFiles& files,
                                     const std::optional<std::filesystem::path>& editionFolder)
{
	if (!files.settingsFilesInOwnFolder || !editionFolder.has_value() || named.is_absolute())
	{
		return named;
	}
	return filesystem::FileSystemInterface::PathInAnyCase(*editionFolder, named);
}

std::string_view ProfileFolderOf(Edition edition) noexcept
{
	switch (edition)
	{
	case Edition::Base:
		return {};
	case Edition::CreatureIsle:
		return k_IsleFolderName;
	}
	return {};
}

std::string WindowTitle(std::string_view title, Edition edition)
{
	switch (edition)
	{
	case Edition::Base:
		return std::string(title);
	case Edition::CreatureIsle:
		return std::string(title) + " - " + std::string(Name(edition));
	}
	return std::string(title);
}

Choice Choose(const Facts& facts) noexcept
{
	switch (facts.asked)
	{
	case Edition::Base:
		return {};
	case Edition::CreatureIsle:
		if (!facts.developerTools)
		{
			return {.edition = Edition::Base, .refusal = Refusal::PlayerBuild};
		}
		if (!facts.folderFound)
		{
			return {.edition = Edition::Base, .refusal = Refusal::FolderMissing};
		}
		if (!facts.folderHasStory)
		{
			return {.edition = Edition::Base, .refusal = Refusal::FolderWrong};
		}
		return {.edition = Edition::CreatureIsle, .refusal = std::nullopt};
	}
	return {};
}

std::string_view RefusalText(Refusal refusal) noexcept
{
	switch (refusal)
	{
	case Refusal::PlayerBuild:
		return "this build has no developer tools, and Creature Isle is not ready for players";
	case Refusal::FolderMissing:
		return "the folder of Creature Isle is not there (give it with --creature-isle-path)";
	case Refusal::FolderWrong:
		return "the folder of Creature Isle has no story of the island (Scripts/CreatureIsles/Challenge.chl)";
	}
	return "";
}

std::string RefusalMessage(Refusal refusal, const std::optional<std::filesystem::path>& folder)
{
	// Each sentence is on a line of its own, because a message box can be as wide as its longest line
	auto message = "Creature Isle cannot start: " + std::string(RefusalText(refusal)) + ".";
	if (refusal != Refusal::PlayerBuild && folder.has_value())
	{
		// The generic form of a path has no backslashes and no quotation marks
		message += "\nThe program looked in: " + folder->generic_string() + ".";
	}
	return message + "\nThe base game starts.";
}

std::optional<std::filesystem::path> IsleFolderOf(const std::optional<std::filesystem::path>& given,
                                                  const std::filesystem::path& gamePath)
{
	if (given.has_value())
	{
		return given;
	}
	if (gamePath.empty())
	{
		return std::nullopt;
	}
	if (auto found = filesystem::FileSystemInterface::FindIgnoringCase(gamePath, std::filesystem::path(k_IsleFolderName)))
	{
		return found;
	}
	return gamePath / k_IsleFolderName;
}

Start StartOf(Edition asked, const std::optional<std::filesystem::path>& given, const std::filesystem::path& gamePath,
              bool developerTools)
{
	Facts facts {.asked = asked, .developerTools = developerTools};
	const auto folder = IsleFolderOf(given, gamePath);
	std::error_code error;
	const auto found = folder.has_value() && std::filesystem::is_directory(*folder, error);
	if (asked == Edition::CreatureIsle)
	{
		facts.folderFound = found;
		facts.folderHasStory =
		    facts.folderFound &&
		    filesystem::FileSystemInterface::FindIgnoringCase(*folder, std::filesystem::path(k_IsleStoryFile)).has_value();
	}
	const auto choice = Choose(facts);
	const auto isle = choice.edition == Edition::CreatureIsle;
	return {.choice = choice,
	        .folder = isle ? folder : std::nullopt,
	        .refusedFolder = choice.refusal.has_value() ? folder : std::nullopt,
	        .speciesFolder = !isle && found ? folder : std::nullopt};
}

} // namespace openblack::edition
