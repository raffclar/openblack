/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Script.h"

#include <cstddef>

#include <algorithm>
#include <array>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

#include <entt/signal/sigh.hpp>
#include <fmt/format.h>
#include <glm/vec2.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/FixedOutlineSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/ThingMapPlace.h"
#include "FeatureScriptCommands.h"
#include "Lexer.h"
#include "Locator.h"
#include "ScriptLineWords.h"
#include "ScriptNumber.h"
#include "ScriptPlaceText.h"

using namespace openblack;
using namespace openblack::lhscriptx;

Script::Script() = default;

Script::Script(glm::vec3 origin, const map_coords::MapCoords& originOnMap)
    : _origin(origin)
    , _originOnMap(originOnMap)
{
}

namespace
{
/// The game that the program plays. The commands of the land scripts depend on it.
[[nodiscard]] edition::Edition GameEdition()
{
	return Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
}

/// The types of the arguments that a command takes
[[nodiscard]] std::span<const ParameterType> ExpectedParameters(const ScriptCommandSignature& signature)
{
	const std::span<const ParameterType> all = signature.parameters;
	const auto count = std::ranges::find(all, ParameterType::None) - all.begin();
	return all.first(static_cast<size_t>(count));
}

/// Tells the log about a line that starts with a name that the game does not know, such as a misspelt command. A row of
/// marks, such as a heading of a script, is not a name.
void LogUnknownCommand(const ScriptLineWords::Word& word, int line)
{
	const auto isNameCharacter = [](char c) { return (c >= 'A' && c <= 'Z') || c == '_' || script_number::IsDigit(c); };
	const bool isName = !word.quoted && !word.text.empty() && !script_number::IsDigit(word.text.front()) &&
	                    std::ranges::all_of(word.text, isNameCharacter);
	if (const auto logger = spdlog::get("scripting"); isName && logger != nullptr)
	{
		SPDLOG_LOGGER_WARN(logger, "LHScriptX: skipping unknown command {} on line {}", word.text, line);
	}
}
} // namespace

void Script::ForEachCommand(const std::string& source, edition::Edition edition,
                            const std::function<void(Command&&)>& onCommand)
{
	int line = 0;
	for (const auto lineRange : std::views::split(source, '\n'))
	{
		++line;
		ScriptLineWords words(std::string_view(lineRange.begin(), lineRange.end()));
		for (bool first = true; !words.AtEnd(); first = false)
		{
			const auto word = words.Next();
			if (!word.quoted && word.text == "REM")
			{
				// The game reads no more of a line after this word
				break;
			}
			const auto* signature = word.quoted ? nullptr : FeatureScriptCommands::Find(word.text, edition);
			if (signature == nullptr)
			{
				// The game passes over a word that it does not know, and looks for a command in the next word of the line.
				// So a misspelt line does nothing and the rest of the land still loads.
				if (first)
				{
					LogUnknownCommand(word, line);
				}
				continue;
			}

			Command command {.name = word.text, .arguments = {}, .line = line};
			const auto expected = ExpectedParameters(*signature);
			while (command.arguments.size() < expected.size() && !words.AtEnd())
			{
				auto argument = words.Next();
				command.arguments.push_back(Token::MakeArgumentToken(std::move(argument.text), argument.quoted));
			}
			if (command.arguments.size() < expected.size())
			{
				// The game reads no more of the script after such a line
				throw std::runtime_error(fmt::format("too few arguments for {} on line {}", command.name, line));
			}
			onCommand(std::move(command));
		}
	}
}

void Script::Load(const std::string& source, const std::function<void()>& afterCommand)
{
	ForEachCommand(source, GameEdition(), [this, &afterCommand](Command&& command) {
		RunCommand(command.name, command.arguments);
		if (afterCommand)
		{
			afterCommand();
		}
	});
}

ReadCommands Script::Read(const std::string& source)
{
	return Read(source, GameEdition());
}

ReadCommands Script::Read(const std::string& source, edition::Edition edition)
{
	ReadCommands read;
	try
	{
		ForEachCommand(source, edition, [&read](Command&& command) { read.commands.push_back(std::move(command)); });
	}
	catch (const std::exception& e)
	{
		read.error = e.what();
	}
	return read;
}

bool lhscriptx::LoadsLandscape(const ReadCommands& read)
{
	return std::ranges::any_of(read.commands, [](const Command& command) { return command.name == "LOAD_LANDSCAPE"; });
}

void Script::Run(const Command& command)
{
	RunCommand(command.name, command.arguments);
}

namespace
{
/// Reads an argument as the type that the command expects, as the game does. The text of the argument does not change
/// the type: a command that expects a text can take a text that looks like a place.
ScriptCommandParameter GetParameter(const Token& argument, ParameterType expected, glm::vec3 origin,
                                    const map_coords::MapCoords& originOnMap)
{
	const auto& text = argument.Text();
	switch (expected)
	{
	case ParameterType::String:
		return ScriptCommandParameter(text);
	case ParameterType::Float:
		return ScriptCommandParameter(script_number::ReadFloat(text));
	case ParameterType::Number:
		return ScriptCommandParameter(script_number::ReadInteger(text));
	case ParameterType::Vector:
	{
		const auto read = ReadScriptPlace(text);
		const float x = read.metres.x + origin.x;
		const float z = read.metres.y + origin.z;
		// The game keeps a script place as a place on the map, and finds the height of the land there only when it
		// uses the place. A line before the line that loads the landscape has no land under it yet. The place is
		// above the land by the height of the origin plus the height that the text gives.
		const auto& island = Locator::terrainSystem::value();
		const float ground = island.IsLoaded() ? island.GetHeightAt(glm::vec2(x, z)) : 0.0f;
		ScriptCommandParameter place {x, ground + (origin.y + read.onMap.altitude), z};
		// The game moves the exact map position by the map position of the origin, and adds the two heights
		place.SetMapPlace(read.onMap + originOnMap);
		return place;
	}
	case ParameterType::None:
		break;
	}
	throw std::runtime_error("the command does not expect this argument");
}
} // namespace

namespace
{
/// Keeps every thing made while a command runs
struct ThingsMade
{
	std::vector<entt::entity> things;

	void Made(entt::registry&, entt::entity made) { things.push_back(made); }
};

/// Runs a command. Each thing that it makes at one of its places keeps the exact map position that the game reads from
/// that place, because the game makes the thing at that map position.
template <typename Run>
void RunAndKeepMapPlaces(const ScriptCommandParameters& parameters, Run&& run)
{
	const bool hasPlace = std::ranges::any_of(parameters, [](const auto& p) { return p.GetMapPlace().has_value(); });
	if (!hasPlace || !Locator::entitiesRegistry::has_value())
	{
		run();
		return;
	}
	auto& registry = Locator::entitiesRegistry::value();
	ThingsMade made;
	{
		const entt::scoped_connection connection {
		    registry.Underlying().on_construct<ecs::components::Transform>().connect<&ThingsMade::Made>(made)};
		run();
	}
	for (const auto thing : made.things)
	{
		const auto* at = registry.Valid(thing) ? registry.TryGet<const ecs::components::Transform>(thing) : nullptr;
		if (at == nullptr)
		{
			continue;
		}
		// The first place of the command that the thing stands at
		const auto place = std::ranges::find_if(parameters, [at](const ScriptCommandParameter& p) {
			if (!p.GetMapPlace().has_value())
			{
				return false;
			}
			float x = 0.0f;
			float y = 0.0f;
			float z = 0.0f;
			p.GetVector(x, y, z);
			return at->position.x == x && at->position.z == z;
		});
		if (place != parameters.end())
		{
			ecs::thing_map_place::Keep(registry, thing, *place->GetMapPlace());
		}
	}
}

/// The commands that make their thing only at a place free of the fixed things, or on water
constexpr std::array<std::string_view, 4> k_PlaceTestedCommands {"CREATE_TREE", "CREATE_NEW_TREE", "CREATE_POT",
                                                                 "CREATE_MOBILEOBJECT"};

/// Whether the game refuses to run a command because the command's place is not free of the fixed things. The test
/// comes before anything else that the command does, so a refused command makes nothing and keeps the last thing made.
bool PlaceRefused(std::string_view identifier, const ScriptCommandParameters& parameters)
{
	if (std::ranges::find(k_PlaceTestedCommands, identifier) == k_PlaceTestedCommands.end() ||
	    !Locator::fixedOutlineSystem::has_value())
	{
		return false;
	}
	const auto place = std::ranges::find_if(parameters, [](const auto& p) { return p.GetMapPlace().has_value(); });
	return place != parameters.end() && !Locator::fixedOutlineSystem::value().IsOkToCreateAt(*place->GetMapPlace());
}
} // namespace

void Script::RunCommand(const std::string& identifier, const std::vector<Token>& args)
{
	const auto* commandSignature = FeatureScriptCommands::Find(identifier, GameEdition());
	if (commandSignature == nullptr)
	{
		throw std::runtime_error("unknown command " + identifier);
	}

	const auto expectedParameters = ExpectedParameters(*commandSignature);
	if (args.size() < expectedParameters.size())
	{
		throw std::runtime_error("too few arguments for " + identifier);
	}

	// The command takes as many arguments as it expects. The game does not read the others.
	ScriptCommandParameters parameters;
	parameters.reserve(expectedParameters.size());
	for (size_t i = 0; i < expectedParameters.size(); ++i)
	{
		parameters.push_back(GetParameter(args[i], expectedParameters[i], _origin, _originOnMap));
	}

	// The reader keeps the arguments before the command runs, and also for a command that its place refuses
	if (Locator::landSystem::has_value())
	{
		Locator::landSystem::value().GetScriptLineValues().Keep(parameters);
	}

	if (PlaceRefused(identifier, parameters))
	{
		if (const auto logger = spdlog::get("scripting"); logger != nullptr)
		{
			[[maybe_unused]] const auto place =
			    std::ranges::find_if(parameters, [](const auto& p) { return p.GetMapPlace().has_value(); });
			SPDLOG_LOGGER_DEBUG(logger, "LHScriptX: {} at ({:.2f}, {:.2f}) refused: its place is not free of fixed things",
			                    identifier, map_coords::ToMetres(place->GetMapPlace()->x),
			                    map_coords::ToMetres(place->GetMapPlace()->z));
		}
		return;
	}

	RunAndKeepMapPlaces(parameters, [&]() { commandSignature->command(parameters); });
}
