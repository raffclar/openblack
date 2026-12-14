/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>
#include <cstring>

#include <array>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

#include <PackFile.h>
#include <gtest/gtest.h>

using openblack::pack::DdsHeader;
using openblack::pack::G3DTextureHeader;
using openblack::pack::PackFile;
using openblack::pack::PackResult;

namespace
{

constexpr uint32_t k_AnimationHeaderSize = 0x54;

void Append(std::vector<uint8_t>& bytes, const void* data, size_t size)
{
	const auto* begin = static_cast<const uint8_t*>(data);
	bytes.insert(bytes.end(), begin, begin + size);
}

void AppendUint(std::vector<uint8_t>& bytes, uint32_t value)
{
	Append(bytes, &value, sizeof(value));
}

/// Add a block header that gives `size`, then the body. A size larger than the body makes a block that is not complete.
void AppendBlock(std::vector<uint8_t>& bytes, std::string_view name, const std::vector<uint8_t>& body, uint32_t size)
{
	std::array<char, 0x20> blockName {};
	std::memcpy(blockName.data(), name.data(), name.size());
	Append(bytes, blockName.data(), blockName.size());
	AppendUint(bytes, size);
	Append(bytes, body.data(), body.size());
}

void AppendBlock(std::vector<uint8_t>& bytes, std::string_view name, const std::vector<uint8_t>& body)
{
	AppendBlock(bytes, name, body, static_cast<uint32_t>(body.size()));
}

std::vector<uint8_t> Header()
{
	return {'L', 'i', 'O', 'n', 'H', 'e', 'A', 'd'};
}

/// A texture block: the header with the number `id`, then a DXT1 DDS file of 8 by 8 texels with the fill
std::vector<uint8_t> TextureBlock(uint32_t id, uint8_t fill)
{
	DdsHeader dds {};
	dds.size = sizeof(DdsHeader);
	dds.height = 8;
	dds.width = 8;
	dds.pitchOrLinearSize = 32;
	dds.format.size = sizeof(dds.format);
	dds.format.fourCC = {'D', 'X', 'T', '1'};
	const std::vector<uint8_t> texels(dds.pitchOrLinearSize, fill);
	const auto ddsSize = static_cast<uint32_t>(sizeof(DdsHeader) + texels.size());
	const G3DTextureHeader header {.size = ddsSize, .id = id, .type = 2, .ddsSize = ddsSize};
	std::vector<uint8_t> block;
	Append(block, &header, sizeof(header));
	Append(block, &dds, sizeof(dds));
	Append(block, texels.data(), texels.size());
	return block;
}

/// An INFO block that gives each texture number of the list
std::vector<uint8_t> InfoBlock(const std::vector<uint32_t>& ids)
{
	std::vector<uint8_t> info;
	AppendUint(info, static_cast<uint32_t>(ids.size()));
	for (const auto id : ids)
	{
		AppendUint(info, id);
		AppendUint(info, 0);
	}
	return info;
}

/// A MESHES block: four bytes, the count, the offsets, then each mesh body
std::vector<uint8_t> MeshesBlock(std::string_view magic, const std::vector<std::vector<uint8_t>>& meshes)
{
	std::vector<uint8_t> block;
	Append(block, magic.data(), 4);
	AppendUint(block, static_cast<uint32_t>(meshes.size()));
	auto offset = static_cast<uint32_t>(block.size() + meshes.size() * sizeof(uint32_t));
	for (const auto& mesh : meshes)
	{
		AppendUint(block, offset);
		offset += static_cast<uint32_t>(mesh.size());
	}
	for (const auto& mesh : meshes)
	{
		Append(block, mesh.data(), mesh.size());
	}
	return block;
}

/// A Body block: four bytes, the count, the offset of each animation header, then the headers. The first byte of each
/// header is the number of the animation.
std::vector<uint8_t> BodyBlock(std::string_view magic, uint32_t count, uint32_t headers)
{
	std::vector<uint8_t> block;
	Append(block, magic.data(), 4);
	AppendUint(block, count);
	const auto first = static_cast<uint32_t>(block.size() + headers * 8);
	for (uint32_t i = 0; i < headers; ++i)
	{
		AppendUint(block, first + i * k_AnimationHeaderSize);
		AppendUint(block, 0);
	}
	for (uint32_t i = 0; i < headers; ++i)
	{
		std::vector<uint8_t> header(k_AnimationHeaderSize, 0);
		header[0] = static_cast<uint8_t>(i + 1);
		Append(block, header.data(), header.size());
	}
	return block;
}

PackResult Read(PackFile& pack, const std::vector<uint8_t>& bytes)
{
	std::istringstream stream(std::string(bytes.begin(), bytes.end()), std::ios::binary);
	return pack.ReadFile(stream);
}

} // namespace

TEST(PackSegmentErrors, AMissingTextureBlockLeavesOnlyThatTextureOut)
{
	auto bytes = Header();
	AppendBlock(bytes, "INFO", InfoBlock({0x6e, 0x6f}));
	AppendBlock(bytes, "6f", TextureBlock(0x6f, 0x22));
	AppendBlock(bytes, "MESHES", MeshesBlock("MKJC", {{1, 2, 3}}));
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	EXPECT_EQ(pack.GetTextures().size(), 1u);
	EXPECT_TRUE(pack.GetTextures().contains("6f"));
	EXPECT_EQ(pack.GetMeshes().size(), 1u);
	EXPECT_EQ(pack.GetSegmentsNotRead(), std::vector<std::string> {"6e"});
}

TEST(PackSegmentErrors, ATextureTakesTheNumberOfTheInfoListNotOfItsBlock)
{
	auto bytes = Header();
	AppendBlock(bytes, "INFO", InfoBlock({0x6e, 0x6e}));
	AppendBlock(bytes, "6e", TextureBlock(0x99, 0x11));
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	ASSERT_EQ(pack.GetTextures().size(), 1u);
	EXPECT_EQ(pack.GetTexture("6e").header.id, 0x6eu);
	EXPECT_TRUE(pack.GetSegmentsNotRead().empty());
}

TEST(PackSegmentErrors, ATextureWithAPictureThatIsNotCorrectIsLeftOut)
{
	auto bytes = Header();
	AppendBlock(bytes, "INFO", InfoBlock({0x6e, 0x6f}));
	auto damaged = TextureBlock(0x6e, 0x11);
	damaged[sizeof(G3DTextureHeader)] = 0; // the size of the DDS header
	AppendBlock(bytes, "6e", damaged);
	AppendBlock(bytes, "6f", TextureBlock(0x6f, 0x22));
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	EXPECT_FALSE(pack.GetTextures().contains("6e"));
	EXPECT_TRUE(pack.GetTextures().contains("6f"));
	EXPECT_EQ(pack.GetSegmentsNotRead(), std::vector<std::string> {"6e"});
}

TEST(PackSegmentErrors, TheMeshesLoadWithNoInfoBlockAndTheTexturesWithNoMeshesBlock)
{
	auto meshesOnly = Header();
	AppendBlock(meshesOnly, "MESHES", MeshesBlock("MKJC", {{1, 2}, {3, 4, 5}}));
	PackFile meshPack;
	ASSERT_EQ(Read(meshPack, meshesOnly), PackResult::Success);
	ASSERT_EQ(meshPack.GetMeshes().size(), 2u);
	EXPECT_EQ(meshPack.GetMesh(1), (std::vector<uint8_t> {3, 4, 5}));
	EXPECT_TRUE(meshPack.GetTextures().empty());

	auto texturesOnly = Header();
	AppendBlock(texturesOnly, "INFO", InfoBlock({0x6e}));
	AppendBlock(texturesOnly, "6e", TextureBlock(0x6e, 0x11));
	PackFile texturePack;
	ASSERT_EQ(Read(texturePack, texturesOnly), PackResult::Success);
	EXPECT_EQ(texturePack.GetTextures().size(), 1u);
	EXPECT_TRUE(texturePack.GetMeshes().empty());
}

TEST(PackSegmentErrors, TheFourBytesBeforeACountAreNotExamined)
{
	auto bytes = Header();
	AppendBlock(bytes, "MESHES", MeshesBlock("XXXX", {{7, 8}}));
	AppendBlock(bytes, "Body", BodyBlock("XXXX", 1, 1));
	AppendBlock(bytes, "Julien0", {9, 9});
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	EXPECT_EQ(pack.GetMeshes().size(), 1u);
	ASSERT_EQ(pack.GetAnimations().size(), 1u);
	EXPECT_EQ(pack.GetAnimation(0).size(), k_AnimationHeaderSize + 2);
}

TEST(PackSegmentErrors, AMeshWithAnOffsetOutsideTheBlockStaysEmpty)
{
	auto block = MeshesBlock("MKJC", {{1, 2}, {3, 4}});
	const uint32_t outside = 0x1000;
	std::memcpy(block.data() + 8, &outside, sizeof(outside));
	auto bytes = Header();
	AppendBlock(bytes, "MESHES", block);
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	ASSERT_EQ(pack.GetMeshes().size(), 2u);
	EXPECT_TRUE(pack.GetMesh(0).empty());
	EXPECT_EQ(pack.GetMesh(1), (std::vector<uint8_t> {3, 4}));
}

TEST(PackSegmentErrors, AMissingKeyframesBlockLeavesThatAnimationEmpty)
{
	auto bytes = Header();
	AppendBlock(bytes, "Body", BodyBlock("MKJC", 3, 3));
	AppendBlock(bytes, "Julien0", {1});
	AppendBlock(bytes, "Julien2", {2, 2});
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	ASSERT_EQ(pack.GetAnimations().size(), 3u);
	EXPECT_EQ(pack.GetAnimation(0).size(), k_AnimationHeaderSize + 1);
	EXPECT_TRUE(pack.GetAnimation(1).empty());
	ASSERT_EQ(pack.GetAnimation(2).size(), k_AnimationHeaderSize + 2);
	EXPECT_EQ(pack.GetAnimation(2)[0], 3);
	EXPECT_EQ(pack.GetSegmentsNotRead(), std::vector<std::string> {"Julien1"});
}

TEST(PackSegmentErrors, ACountLargerThanTheBlockKeepsOnlyTheEntriesInTheBlock)
{
	auto bytes = Header();
	AppendBlock(bytes, "Body", BodyBlock("MKJC", 1000, 2));
	AppendBlock(bytes, "Julien0", {1});
	AppendBlock(bytes, "Julien1", {1});
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	// The block has 8 bytes before the entries, 2 entries of 8 bytes and 2 headers: space for 23 entries
	EXPECT_EQ(pack.GetBodyBlockLookup().size(), (2 * 8 + 2 * k_AnimationHeaderSize) / 8);
	EXPECT_EQ(pack.GetAnimations().size(), pack.GetBodyBlockLookup().size());
}

TEST(PackSegmentErrors, ABlockThatIsNotCompleteIsAsIfItIsNotInTheFile)
{
	auto bytes = Header();
	AppendBlock(bytes, "Body", BodyBlock("MKJC", 2, 2));
	AppendBlock(bytes, "Julien0", {1, 1});
	AppendBlock(bytes, "Julien1", {2, 2}, 100);
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	EXPECT_TRUE(pack.HasBlock("Julien0"));
	EXPECT_FALSE(pack.HasBlock("Julien1"));
	EXPECT_EQ(pack.GetSegmentsNotRead(), std::vector<std::string> {"Julien1"});
}

TEST(PackSegmentErrors, ALaterBlockReplacesAnEarlierBlockWithTheSameName)
{
	auto bytes = Header();
	AppendBlock(bytes, "Julien0", {1});
	AppendBlock(bytes, "Julien0", {2, 2});
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	EXPECT_EQ(pack.GetBlock("Julien0"), (std::vector<uint8_t> {2, 2}));
}

TEST(PackSegmentErrors, AnEmptyBlockAtTheEndAndAFileWithNoBlocksAreRead)
{
	auto bytes = Header();
	AppendBlock(bytes, "Julien0", {});
	PackFile pack;
	ASSERT_EQ(Read(pack, bytes), PackResult::Success);
	EXPECT_TRUE(pack.HasBlock("Julien0"));

	PackFile empty;
	EXPECT_EQ(Read(empty, Header()), PackResult::Success);
	EXPECT_TRUE(empty.GetBlocks().empty());
}

TEST(PackSegmentErrors, AFileWithNoCorrectHeaderStopsTheRead)
{
	PackFile shortFile;
	EXPECT_EQ(Read(shortFile, {'L', 'i', 'O'}), PackResult::ErrFileTooSmall);
	PackFile otherFile;
	EXPECT_EQ(Read(otherFile, {'N', 'o', 'P', 'a', 'c', 'k', '!', '!'}), PackResult::ErrUnrecognizedHeader);
}
