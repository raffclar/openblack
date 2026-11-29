/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "MindCheck.h"

#include <algorithm>
#include <ranges>
#include <utility>
#include <vector>

using namespace openblack::creaturemind;

namespace
{
void AppendNumber(std::string& out, uint64_t value)
{
	out += std::to_string(value);
}

void AppendSigned(std::string& out, int64_t value)
{
	out += std::to_string(value);
}

template <typename Range, typename Number>
void AppendArray(std::string& out, const Range& range, Number number)
{
	out += '[';
	bool first = true;
	for (const auto& item : range)
	{
		if (!first)
		{
			out += ',';
		}
		first = false;
		AppendNumber(out, number(item));
	}
	out += ']';
}

template <typename Optional, typename Count>
void AppendOptionalCount(std::string& out, const Optional& optional, Count count)
{
	if (optional.has_value())
	{
		AppendNumber(out, count(*optional));
	}
	else
	{
		out += "null";
	}
}

void AppendKey(std::string& out, std::string_view key)
{
	out += ",\"";
	out += key;
	out += "\":";
}

void AppendShape(std::string& out, const MindFileData& mind)
{
	AppendKey(out, "version");
	AppendNumber(out, mind.version);
	AppendKey(out, "species_row");
	AppendNumber(out, mind.speciesRow);
	// The name goes out as its UTF-16 units, so that the JSON needs no escape and the service compares each unit
	AppendKey(out, "name");
	AppendArray(out, mind.name, [](char16_t unit) { return static_cast<uint64_t>(unit); });
	AppendKey(out, "counters");
	AppendArray(out, mind.counters, [](uint32_t counter) { return static_cast<uint64_t>(counter); });
	AppendKey(out, "desires");
	AppendNumber(out, mind.desires.size());
	AppendKey(out, "tree_desires");
	AppendSigned(out, mind.treeDesireCount);
	AppendKey(out, "trees");
	AppendArray(out, mind.trees, [](const MindTree& tree) { return static_cast<uint64_t>(tree.episodes.size()); });
	AppendKey(out, "opinions");
	AppendOptionalCount(out, mind.opinions, [](const std::vector<float>& opinions) { return opinions.size(); });
	AppendKey(out, "actions_seen");
	AppendNumber(out, mind.actionsSeen.size());
	AppendKey(out, "miracles_seen");
	AppendNumber(out, mind.miraclesSeen.size());
	AppendKey(out, "known");
	AppendArray(out, mind.known, [](const std::vector<MindKnownAction>& known) { return static_cast<uint64_t>(known.size()); });
	AppendKey(out, "development_phase");
	AppendSigned(out, mind.developmentPhase);
	AppendKey(out, "tunes");
	AppendOptionalCount(out, mind.database, [](const std::vector<MindDatabaseEntry>& entries) { return entries.size(); });
	AppendKey(out, "tattoo");
	AppendOptionalCount(out, mind.tattoo, [](const std::vector<uint8_t>& tattoo) { return tattoo.size(); });
	AppendKey(out, "trailing_bytes");
	AppendNumber(out, mind.trailing.size());
}
} // namespace

MindVerdict openblack::creaturemind::CheckMind(std::span<const uint8_t> bytes)
{
	MindVerdict verdict;
	verdict.bytes = bytes.size();
	if (bytes.size() > k_MaxCheckBytes)
	{
		verdict.result = CheckResult::TooLarge;
		return verdict;
	}
	MindFileData mind;
	verdict.read = Read(bytes, mind);
	if (verdict.read != MindResult::Success)
	{
		verdict.result = CheckResult::Refused;
		return verdict;
	}
	if (!std::ranges::equal(Write(mind), bytes))
	{
		verdict.result = CheckResult::DifferentWriteBack;
		return verdict;
	}
	verdict.result = CheckResult::Accepted;
	verdict.mind = std::move(mind);
	return verdict;
}

std::string_view openblack::creaturemind::CheckResultToken(CheckResult result)
{
	switch (result)
	{
	case CheckResult::Accepted:
		return "accepted";
	case CheckResult::Refused:
		return "refused";
	case CheckResult::DifferentWriteBack:
		return "different_write_back";
	case CheckResult::TooLarge:
		return "too_large";
	}
	return "unknown";
}

std::string_view openblack::creaturemind::ReadResultToken(MindResult result)
{
	switch (result)
	{
	case MindResult::Success:
		return "success";
	case MindResult::ErrCantOpen:
		return "cant_open";
	case MindResult::ErrTruncated:
		return "truncated";
	case MindResult::ErrUnsupportedVersion:
		return "unsupported_version";
	case MindResult::ErrBadCount:
		return "bad_count";
	case MindResult::ErrNotAMindFile:
		return "not_a_mind_file";
	case MindResult::ErrCantWrite:
		return "cant_write";
	}
	return "unknown";
}

std::string openblack::creaturemind::VerdictToJson(const MindVerdict& verdict, bool sandboxed)
{
	std::string out = "{\"format\":";
	AppendNumber(out, k_VerdictFormat);
	AppendKey(out, "sandboxed");
	out += sandboxed ? "true" : "false";
	AppendKey(out, "bytes");
	AppendNumber(out, verdict.bytes);
	AppendKey(out, "result");
	out += '"';
	out += CheckResultToken(verdict.result);
	out += '"';
	AppendKey(out, "read");
	if (verdict.read.has_value())
	{
		out += '"';
		out += ReadResultToken(*verdict.read);
		out += '"';
	}
	else
	{
		out += "null";
	}
	if (verdict.result == CheckResult::Accepted && verdict.mind.has_value())
	{
		AppendShape(out, *verdict.mind);
	}
	out += "}\n";
	return out;
}
