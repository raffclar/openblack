/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "MapScript.h"

#include <algorithm>
#include <array>
#include <optional>

#include "Lexer.h"

namespace openblack::lhscriptx::map_script
{

namespace
{
/// The text argument of each command with this name in the source, in the order of the source
std::vector<std::string> TextArguments(const std::string& source, std::string_view command)
{
	std::vector<std::string> arguments;
	Lexer lexer(source);
	// The last three tokens: the command name, the "(" and the text
	Token name = Token::MakeInvalidToken();
	Token open = Token::MakeInvalidToken();
	for (Token token = lexer.GetToken(); !token.IsEOF(); token = lexer.GetToken())
	{
		if (token.IsString() && open.IsOP(Operator::LeftParentheses) && name.IsIdentifier() && name.Identifier() == command)
		{
			arguments.push_back(token.StringValue());
		}
		name = open;
		open = token;
	}
	return arguments;
}

/// The mode that a word of SET_STARTUP selects, in any letter case. Nothing for another word.
std::optional<StartupMode> StartupWord(std::string_view word)
{
	struct Word
	{
		std::string_view text;
		StartupMode mode;
	};
	constexpr std::array<Word, 3> k_Words {{
	    {.text = "Default", .mode = StartupMode::Default},
	    {.text = "AllowSkip", .mode = StartupMode::AllowSkip},
	    {.text = "ForceIntro", .mode = StartupMode::ForceIntro},
	}};
	const auto sameLetters = [](std::string_view a, std::string_view b) {
		return std::ranges::equal(a, b, [](char x, char y) {
			const auto lower = [](char c) { return (c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c; };
			return lower(x) == lower(y);
		});
	};
	const auto* const found = std::ranges::find_if(k_Words, [&](const Word& known) { return sameLetters(known.text, word); });
	return found != k_Words.end() ? std::optional(found->mode) : std::nullopt;
}
} // namespace

std::vector<std::string> FeatureScripts(const std::string& source)
{
	return TextArguments(source, k_LoadFeatureScript);
}

StartupMode Startup(const std::string& source)
{
	auto mode = StartupMode::Default;
	for (const auto& word : TextArguments(source, k_SetStartup))
	{
		mode = StartupWord(word).value_or(mode);
	}
	return mode;
}

} // namespace openblack::lhscriptx::map_script
