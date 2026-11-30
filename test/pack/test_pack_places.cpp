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
#include <PackPlaces.h>
#include <gtest/gtest.h>

using openblack::pack::BlockPlace;
using openblack::pack::DdsHeader;
using openblack::pack::G3DTextureHeader;
using openblack::pack::k_BlockHeaderSize;
using openblack::pack::PackFile;
using openblack::pack::PackResult;
using openblack::pack::ParseBlockPlaces;

namespace
{

void Append(std::vector<uint8_t>& bytes, const void* data, size_t size)
{
	const auto* begin = static_cast<const uint8_t*>(data);
	bytes.insert(bytes.end(), begin, begin + size);
}

/// A texture block: the texture's header, then a DDS file of the side and the format, every texel byte the fill. The
/// game keeps an empty header for a low resolution texture.
std::vector<uint8_t> TextureBlock(uint32_t id, uint32_t side, uint8_t fill, std::array<char, 4> format, bool emptyHeader)
{
	DdsHeader dds {};
	dds.size = sizeof(DdsHeader);
	dds.height = side;
	dds.width = side;
	dds.pitchOrLinearSize = side * side / 2;
	dds.format.size = sizeof(dds.format);
	dds.format.fourCC = format;
	const std::vector<uint8_t> texels(dds.pitchOrLinearSize, fill);
	const auto ddsSize = static_cast<uint32_t>(sizeof(DdsHeader) + texels.size());
	G3DTextureHeader header {};
	if (!emptyHeader)
	{
		header = {.size = ddsSize, .id = id, .type = 2, .ddsSize = ddsSize};
	}
	else
	{
		header.ddsSize = ddsSize;
	}
	std::vector<uint8_t> block;
	Append(block, &header, sizeof(header));
	Append(block, &dds, sizeof(dds));
	Append(block, texels.data(), texels.size());
	return block;
}

/// A mesh pack in the order of the game's own pack: two textures, INFO, MESHES with one mesh, and the low resolution
/// texture of the first texture. It keeps the list of the places of its blocks as the site writes it.
struct MeshPack
{
	std::vector<uint8_t> bytes;
	std::string places {openblack::pack::k_PlacesHeader};
	/// Where the body of each block starts, by its name
	std::vector<std::pair<std::string, size_t>> bodies;

	MeshPack()
	{
		Append(bytes, "LiOnHeAd", 8);
		AddBlock("6e", TextureBlock(0x6e, 8, 0x11, {'D', 'X', 'T', '3'}, false), "DXT3");
		AddBlock("6f", TextureBlock(0x6f, 8, 0x22, {'D', 'X', 'T', '1'}, false), "DXT1");
		std::vector<uint8_t> info;
		const std::array<uint32_t, 5> lookup = {2, 0x6e, 0, 0x6f, 0};
		Append(info, lookup.data(), sizeof(lookup));
		AddBlock("INFO", info, "-");
		std::vector<uint8_t> meshes;
		const std::array<char, 4> magic = {'M', 'K', 'J', 'C'};
		const std::array<uint32_t, 2> table = {1, 12};
		const std::array<char, 6> mesh = {'a', 'm', 'e', 's', 'h', '!'};
		Append(meshes, magic.data(), magic.size());
		Append(meshes, table.data(), sizeof(table));
		Append(meshes, mesh.data(), mesh.size());
		AddBlock("MESHES", meshes, "-");
		AddBlock("LOW6e", TextureBlock(0, 4, 0x33, {'D', 'X', 'T', '1'}, true), "DXT1");
	}

	void AddBlock(std::string_view name, const std::vector<uint8_t>& body, std::string_view format)
	{
		places += "\n" + std::to_string(bytes.size()) + " " + std::to_string(body.size()) + " " + std::string(name) + " " +
		          std::string(format);
		std::array<char, 0x20> blockName {};
		std::memcpy(blockName.data(), name.data(), name.size());
		const auto size = static_cast<uint32_t>(body.size());
		Append(bytes, blockName.data(), blockName.size());
		Append(bytes, &size, sizeof(size));
		bodies.emplace_back(name, bytes.size());
		Append(bytes, body.data(), body.size());
	}

	/// The bytes with each texture block's body (not its header) spoilt, as a read must not use them
	[[nodiscard]] std::string WithSpoiltTextures() const
	{
		auto spoilt = bytes;
		for (const auto& [name, start] : bodies)
		{
			if (name != "INFO" && name != "MESHES")
			{
				spoilt.at(start + sizeof(G3DTextureHeader)) ^= 0xFFu;
				spoilt.at(start) ^= 0xFFu;
			}
		}
		return {spoilt.begin(), spoilt.end()};
	}

	[[nodiscard]] std::string Text() const { return {bytes.begin(), bytes.end()}; }
};

std::vector<BlockPlace> PlacesOf(const MeshPack& pack)
{
	auto places = ParseBlockPlaces(pack.places + "\n");
	EXPECT_TRUE(places.has_value());
	return places.value_or(std::vector<BlockPlace> {});
}

} // namespace

TEST(PackPlaces, TheListGivesEachBlockWithItsPlaceSizeNameAndFormat)
{
	const auto places = ParseBlockPlaces("LiOnHeAd places 1\n8 100 6e DXT3\r\n144 20 INFO -\n");
	ASSERT_TRUE(places.has_value());
	ASSERT_EQ(places->size(), 2u);
	EXPECT_EQ(places->at(0).offset, 8u);
	EXPECT_EQ(places->at(0).size, 100u);
	EXPECT_EQ(places->at(0).name, "6e");
	EXPECT_EQ(places->at(0).pictureFormat, (std::array<char, 4> {'D', 'X', 'T', '3'}));
	EXPECT_EQ(places->at(1).offset, 8u + k_BlockHeaderSize + 100u);
	EXPECT_EQ(places->at(1).name, "INFO");
	EXPECT_FALSE(places->at(1).pictureFormat.has_value());
	// A list with no blocks is a list
	EXPECT_TRUE(ParseBlockPlaces("LiOnHeAd places 1\n").has_value());
}

TEST(PackPlaces, AListThatIsNotCorrectGivesNoPlaces)
{
	for (const std::string_view text : {
	         "",
	         "LiOnHeAd places 2\n8 100 6e DXT3\n",
	         "LiOnHeAd places 1\n8 100 6e\n",
	         "LiOnHeAd places 1\n8 100 6e DXT3 more\n",
	         "LiOnHeAd places 1\n8  100 6e DXT3\n",
	         "LiOnHeAd places 1\n0 100 6e DXT3\n",
	         "LiOnHeAd places 1\n8 100 6e DXT3\n100 20 INFO -\n",
	         "LiOnHeAd places 1\n8 1 6e DXT3\n200 1 6e DXT3\n",
	         "LiOnHeAd places 1\n8 100 6e DXT\n",
	         "LiOnHeAd places 1\n8 100 6e DX-3\n",
	         "LiOnHeAd places 1\n8 100 6.e DXT3\n",
	         "LiOnHeAd places 1\n8 100 a2345678901234567890123456789012 -\n",
	         "LiOnHeAd places 1\n8 -100 6e DXT3\n",
	         "LiOnHeAd places 1\n8 4294967296 6e DXT3\n",
	         "LiOnHeAd places 1\n\n",
	     })
	{
		EXPECT_FALSE(ParseBlockPlaces(text).has_value()) << text;
	}
}

TEST(PackPlaces, TheIndexOfAMeshPackIsReadWithoutItsPictures)
{
	const MeshPack made;
	PackFile whole;
	std::istringstream wholeStream(made.Text(), std::ios::binary);
	ASSERT_EQ(whole.ReadFile(wholeStream), PackResult::Success);

	// The pictures are spoilt, but the read of the index does not read them
	PackFile index;
	std::istringstream stream(made.WithSpoiltTextures(), std::ios::binary);
	ASSERT_EQ(index.ReadMeshPackIndex(stream, PlacesOf(made)), PackResult::Success);
	EXPECT_EQ(index.GetMeshes(), whole.GetMeshes());
	ASSERT_EQ(index.GetMeshes().size(), 1u);
	EXPECT_EQ(index.GetInfoBlockLookup().size(), 2u);
	EXPECT_TRUE(index.GetTextures().empty());
	EXPECT_TRUE(index.GetLowTextures().empty());
	ASSERT_TRUE(index.GetUnreadBlock("6e").has_value());
	EXPECT_EQ(index.GetUnreadBlock("6e")->offset, made.bodies.at(0).second);
	EXPECT_TRUE(index.GetUnreadBlock("LOW6e").has_value());
}

TEST(PackPlaces, ATextureReadFromItsBlockIsTheTextureOfAWholeRead)
{
	const MeshPack made;
	PackFile whole;
	std::istringstream wholeStream(made.Text(), std::ios::binary);
	ASSERT_EQ(whole.ReadFile(wholeStream), PackResult::Success);
	PackFile index;
	std::istringstream stream(made.Text(), std::ios::binary);
	ASSERT_EQ(index.ReadMeshPackIndex(stream, PlacesOf(made)), PackResult::Success);

	for (const auto& [id, name] : {std::pair {0x6eu, "6e"}, std::pair {0x6fu, "6f"}})
	{
		const auto texture = index.ReadTexture(stream, id, false);
		ASSERT_TRUE(texture.has_value()) << name;
		const auto& want = whole.GetTexture(name);
		EXPECT_EQ(texture->header.id, want.header.id);
		EXPECT_EQ(texture->header.size, want.header.size);
		EXPECT_EQ(texture->ddsHeader.width, want.ddsHeader.width);
		EXPECT_EQ(texture->ddsHeader.format.fourCC, want.ddsHeader.format.fourCC);
		EXPECT_EQ(texture->ddsData, want.ddsData);
	}
	// The low resolution texture takes the header of its texture, as in a whole read
	const auto low = index.ReadTexture(stream, 0x6e, true);
	ASSERT_TRUE(low.has_value());
	const auto& wantLow = whole.GetLowTextures().at("6e");
	EXPECT_EQ(low->header.id, wantLow.header.id);
	EXPECT_EQ(low->header.size, wantLow.header.size);
	EXPECT_EQ(low->ddsHeader.width, 4u);
	EXPECT_EQ(low->ddsData, wantLow.ddsData);
	// The second texture has no low resolution texture, and the pack has no texture 0x70
	EXPECT_FALSE(index.ReadTexture(stream, 0x6f, true).has_value());
	EXPECT_FALSE(index.ReadTexture(stream, 0x70, false).has_value());
}

TEST(PackPlaces, TheReadChecksTheHeaderOfEachBlockThatItReads)
{
	const MeshPack made;
	// The place of INFO is one byte off
	{
		auto places = PlacesOf(made);
		places.at(2).offset += 1;
		PackFile pack;
		std::istringstream stream(made.Text(), std::ios::binary);
		EXPECT_EQ(pack.ReadMeshPackIndex(stream, places), PackResult::ErrUnrecognizedBlockHeader);
	}
	// A block goes past the end of the file
	{
		auto places = PlacesOf(made);
		places.back().size += 1;
		PackFile pack;
		std::istringstream stream(made.Text(), std::ios::binary);
		EXPECT_EQ(pack.ReadMeshPackIndex(stream, places), PackResult::ErrFileTooSmall);
	}
	// The list does not give a texture of the lookup
	{
		auto places = PlacesOf(made);
		places.erase(places.begin() + 1);
		PackFile pack;
		std::istringstream stream(made.Text(), std::ios::binary);
		EXPECT_EQ(pack.ReadMeshPackIndex(stream, places), PackResult::ErrMissingTextureBlock);
	}
	// The place of a texture is wrong: the index reads, but the texture does not
	{
		auto places = PlacesOf(made);
		places.at(0).size -= 1;
		PackFile pack;
		std::istringstream stream(made.Text(), std::ios::binary);
		ASSERT_EQ(pack.ReadMeshPackIndex(stream, places), PackResult::Success);
		EXPECT_FALSE(pack.ReadTexture(stream, 0x6e, false).has_value());
		EXPECT_TRUE(pack.ReadTexture(stream, 0x6f, false).has_value());
	}
}
