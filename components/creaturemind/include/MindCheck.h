/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "MindFile.h"

/// The verdict of openblack's mind file reader on one file, for a second check by a service that has its own reader.
/// The service accepts a file only when both readers accept it and agree on the shape of the file.
namespace openblack::creaturemind
{

/// The largest file that the check reads. It is above the largest mind file that the game can write.
constexpr size_t k_MaxCheckBytes = 1024 * 1024;

/// The version of the verdict's JSON layout. Increase it when a field changes its meaning.
constexpr int k_VerdictFormat = 1;

enum class CheckResult : uint8_t
{
	Accepted,
	/// The reader refused the file
	Refused,
	/// The reader accepted the file, but the values do not write back the same bytes
	DifferentWriteBack,
	/// The file has more bytes than k_MaxCheckBytes
	TooLarge,
};

struct MindVerdict
{
	size_t bytes {0};
	CheckResult result {CheckResult::Refused};
	/// The answer of the reader. Only a file that the reader read has a value here.
	std::optional<MindResult> read;
	/// The values that the reader read, when the result is Accepted
	std::optional<MindFileData> mind;
};

/// Read the bytes as a mind file, and write the values again to compare them with the bytes
[[nodiscard]] MindVerdict CheckMind(std::span<const uint8_t> bytes);

/// A short word for the result, for the JSON
[[nodiscard]] std::string_view CheckResultToken(CheckResult result);

/// A short word for the answer of the reader, for the JSON
[[nodiscard]] std::string_view ReadResultToken(MindResult result);

/// The verdict as one line of JSON. The line has the size, the result and, for an accepted file, the shape of each
/// section: the version, the species row, the name, the counters and the count of each list.
/// The sandboxed flag tells the service that the program read the file with no network and with its limits.
[[nodiscard]] std::string VerdictToJson(const MindVerdict& verdict, bool sandboxed);

} // namespace openblack::creaturemind
