/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "PackPlaces.h"

#include <charconv>

#include <algorithm>
#include <limits>
#include <set>
#include <system_error>
#include <utility>

using namespace openblack::pack;

namespace
{

/// The first block of a pack starts after the 8 letters at the start of the file
constexpr uint64_t k_FirstBlock = 8;

/// The longest name of a block: its name has 32 bytes with a zero at the end
constexpr size_t k_LongestName = 0x20 - 1;

/// The parts of a line of a list of places
constexpr size_t k_PartsOfLine = 4;

template <typename Number>
std::optional<Number> ParseNumber(std::string_view text)
{
	Number value {};
	const auto* end = text.data() + text.size();
	const auto [stop, error] = std::from_chars(text.data(), end, value);
	if (text.empty() || error != std::errc {} || stop != end)
	{
		return std::nullopt;
	}
	return value;
}

bool IsLetterOrDigit(char c)
{
	return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9');
}

bool IsBlockName(std::string_view name)
{
	return !name.empty() && name.size() <= k_LongestName &&
	       std::ranges::all_of(name, [](char c) { return IsLetterOrDigit(c) || c == '_'; });
}

/// The parts of a line between single spaces, or no value when the line does not have k_PartsOfLine parts
std::optional<std::array<std::string_view, k_PartsOfLine>> PartsOf(std::string_view line)
{
	std::array<std::string_view, k_PartsOfLine> parts;
	for (size_t i = 0; i < parts.size(); ++i)
	{
		const auto space = line.find(' ');
		const bool last = i + 1 == parts.size();
		if (last != (space == std::string_view::npos))
		{
			return std::nullopt;
		}
		parts.at(i) = line.substr(0, space);
		line = last ? std::string_view {} : line.substr(space + 1);
	}
	return parts;
}

} // namespace

std::optional<std::vector<BlockPlace>> openblack::pack::ParseBlockPlaces(std::string_view text) noexcept
{
	std::vector<BlockPlace> places;
	std::set<std::string, std::less<>> names;
	bool header = true;
	uint64_t end = k_FirstBlock;
	while (!text.empty())
	{
		const auto newline = text.find('\n');
		auto line = text.substr(0, newline);
		text = newline == std::string_view::npos ? std::string_view {} : text.substr(newline + 1);
		if (!line.empty() && line.back() == '\r')
		{
			line.remove_suffix(1);
		}
		if (header)
		{
			if (line != k_PlacesHeader)
			{
				return std::nullopt;
			}
			header = false;
			continue;
		}
		const auto parts = PartsOf(line);
		if (!parts)
		{
			return std::nullopt;
		}
		const auto offset = ParseNumber<uint64_t>(parts->at(0));
		const auto size = ParseNumber<uint32_t>(parts->at(1));
		const auto name = parts->at(2);
		const auto format = parts->at(3);
		// A block starts at or after the end of the block before it, and its end is a number that the file can have
		if (!offset || !size || *offset < end || *offset > std::numeric_limits<uint64_t>::max() / 2 || !IsBlockName(name) ||
		    names.contains(name))
		{
			return std::nullopt;
		}
		BlockPlace place {.offset = *offset, .size = *size, .name = std::string(name), .pictureFormat = std::nullopt};
		if (format != "-")
		{
			if (format.size() != 4 || !std::ranges::all_of(format, IsLetterOrDigit))
			{
				return std::nullopt;
			}
			place.pictureFormat = std::array<char, 4> {format[0], format[1], format[2], format[3]};
		}
		names.emplace(name);
		end = *offset + k_BlockHeaderSize + *size;
		places.push_back(std::move(place));
	}
	if (header)
	{
		return std::nullopt;
	}
	return places;
}
