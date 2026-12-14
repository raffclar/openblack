/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstddef>
#include <cstdint>
#include <cstring>

#include <array>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <PackFile.h>
#include <gtest/gtest.h>

using openblack::pack::AudioBankSampleHeader;
using openblack::pack::PackFile;
using openblack::pack::PackResult;

namespace
{

void Append(std::string& bytes, const void* data, size_t size)
{
	bytes.append(static_cast<const char*>(data), size);
}

/// Appends a block. A claimed size larger than the body makes a block that is not complete.
void AppendBlock(std::string& bytes, std::string_view name, const std::string& body, std::optional<uint32_t> claimed = {})
{
	std::array<char, 0x20> blockName {};
	std::memcpy(blockName.data(), name.data(), name.size());
	const auto size = claimed.value_or(static_cast<uint32_t>(body.size()));
	Append(bytes, blockName.data(), blockName.size());
	Append(bytes, &size, sizeof(size));
	bytes += body;
}

std::string Table(uint16_t count, size_t headers)
{
	std::string table;
	const std::array<uint16_t, 2> counts = {count, 0};
	Append(table, counts.data(), sizeof(counts));
	for (size_t i = 0; i < headers; ++i)
	{
		AudioBankSampleHeader header {};
		header.size = 4;
		Append(table, &header, sizeof(header));
	}
	return table;
}

/// The three blocks of a bank, each left out when its flag is false
std::string Bank(bool info, bool wave, bool table, uint32_t infoClaim = 0)
{
	std::string bytes = "LiOnHeAd";
	if (info)
	{
		AppendBlock(bytes, "LHFileSegmentBankInfo", std::string(532, '\0'),
		            infoClaim != 0 ? std::optional(infoClaim) : std::nullopt);
	}
	if (wave)
	{
		AppendBlock(bytes, "LHAudioWaveData", std::string("\1\2\3\4", 4));
	}
	if (table)
	{
		AppendBlock(bytes, "LHAudioBankSampleTable", Table(1, 1));
	}
	return bytes;
}

PackResult Whole(PackFile& pack, const std::string& bytes)
{
	std::istringstream stream(bytes, std::ios::binary);
	return pack.ReadFile(stream);
}

PackResult Headers(PackFile& pack, const std::string& bytes)
{
	std::istringstream stream(bytes, std::ios::binary);
	return pack.ReadAudioHeaders(stream);
}

} // namespace

TEST(PackSoundBankDrop, ABankWithTheThreeBlocksLoads)
{
	PackFile pack;
	ASSERT_EQ(Whole(pack, Bank(true, true, true)), PackResult::Success);
	EXPECT_EQ(pack.GetAudioSampleHeaders().size(), 1);
}

TEST(PackSoundBankDrop, ABankWithNoBankInfoBlockIsDropped)
{
	PackFile whole;
	EXPECT_EQ(Whole(whole, Bank(false, true, true)), PackResult::ErrMissingFileSegmentBankInfoBlock);
	PackFile headers;
	EXPECT_EQ(Headers(headers, Bank(false, true, true)), PackResult::ErrMissingFileSegmentBankInfoBlock);
}

TEST(PackSoundBankDrop, ABankWithNoSampleTableBlockIsDropped)
{
	PackFile whole;
	EXPECT_EQ(Whole(whole, Bank(true, true, false)), PackResult::ErrMissingAudioBankSampleTableBlock);
	PackFile headers;
	EXPECT_EQ(Headers(headers, Bank(true, true, false)), PackResult::ErrMissingAudioBankSampleTableBlock);
}

TEST(PackSoundBankDrop, ABankWithNoSampleDataBlockIsDropped)
{
	PackFile whole;
	EXPECT_EQ(Whole(whole, Bank(true, false, true)), PackResult::ErrMissingAudioWaveDataBlock);
	PackFile headers;
	EXPECT_EQ(Headers(headers, Bank(true, false, true)), PackResult::ErrMissingAudioWaveDataBlock);
}

TEST(PackSoundBankDrop, ABankInfoBlockThatIsNotCompleteIsDropped)
{
	// It is the last block, so the file ends inside the block
	std::string bytes = "LiOnHeAd";
	AppendBlock(bytes, "LHAudioWaveData", std::string("\1\2\3\4", 4));
	AppendBlock(bytes, "LHAudioBankSampleTable", Table(1, 1));
	AppendBlock(bytes, "LHFileSegmentBankInfo", std::string(100, '\0'), 532);
	PackFile whole;
	EXPECT_EQ(Whole(whole, bytes), PackResult::ErrMissingFileSegmentBankInfoBlock);
}

TEST(PackSoundBankDrop, ASampleTableThatIsNotCompleteIsDropped)
{
	std::string bytes = "LiOnHeAd";
	AppendBlock(bytes, "LHFileSegmentBankInfo", std::string(532, '\0'));
	AppendBlock(bytes, "LHAudioWaveData", std::string("\1\2\3\4", 4));
	const auto table = Table(1, 1);
	AppendBlock(bytes, "LHAudioBankSampleTable", table.substr(0, table.size() / 2), static_cast<uint32_t>(table.size()));
	PackFile whole;
	EXPECT_EQ(Whole(whole, bytes), PackResult::ErrMissingAudioBankSampleTableBlock);
	EXPECT_TRUE(whole.GetAudioSampleHeaders().empty());
	PackFile headers;
	EXPECT_EQ(Headers(headers, bytes), PackResult::ErrMissingAudioBankSampleTableBlock);
}

TEST(PackSoundBankDrop, ASampleTableWithTooFewHeadersForItsCountIsDropped)
{
	std::string bytes = "LiOnHeAd";
	AppendBlock(bytes, "LHFileSegmentBankInfo", std::string(532, '\0'));
	AppendBlock(bytes, "LHAudioWaveData", std::string("\1\2\3\4", 4));
	// The count says 2 but the block holds 1 header
	AppendBlock(bytes, "LHAudioBankSampleTable", Table(2, 1));
	PackFile whole;
	EXPECT_EQ(Whole(whole, bytes), PackResult::ErrFileTooSmall);
	EXPECT_TRUE(whole.GetAudioSampleHeaders().empty());
}

TEST(PackSoundBankDrop, ASampleTableWithBytesAfterItsHeadersLoads)
{
	std::string bytes = "LiOnHeAd";
	AppendBlock(bytes, "LHFileSegmentBankInfo", std::string(532, '\0'));
	AppendBlock(bytes, "LHAudioWaveData", std::string("\1\2\3\4", 4));
	AppendBlock(bytes, "LHAudioBankSampleTable", Table(1, 1) + std::string(10, '\0'));
	PackFile whole;
	ASSERT_EQ(Whole(whole, bytes), PackResult::Success);
	EXPECT_EQ(whole.GetAudioSampleHeaders().size(), 1);
}

TEST(PackSoundBankDrop, ASampleTableWithNoSamplesLoadsAsABankWithNoSamples)
{
	std::string bytes = "LiOnHeAd";
	AppendBlock(bytes, "LHFileSegmentBankInfo", std::string(532, '\0'));
	AppendBlock(bytes, "LHAudioWaveData", std::string("\1\2\3\4", 4));
	AppendBlock(bytes, "LHAudioBankSampleTable", Table(0, 0));
	PackFile whole;
	ASSERT_EQ(Whole(whole, bytes), PackResult::Success);
	EXPECT_TRUE(whole.GetAudioSampleHeaders().empty());
}

TEST(PackSoundBankDrop, APackWithNoBlockOfABankIsNotASoundPack)
{
	std::string bytes = "LiOnHeAd";
	AppendBlock(bytes, "Other", std::string("\1\2\3\4", 4));
	PackFile pack;
	EXPECT_EQ(Whole(pack, bytes), PackResult::Success);
}
