/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

/*
 *
 * The layout of a Pack File is as follows:
 *
 * - 8 byte magic header, containing the chars "LiOnHeAd"
 * - A number of blocks, one having the name MESHES, INFO,
 *   LHAudioBankSampleTable and the rest containing textures. The blocks are
 *   concatenated one after the other. (see below)
 *
 * ------------------------- start of block ------------------------------------
 *
 * - 36 byte header containing:
 *         32 char name
 *         4 byte size of the block
 * - arbitrary size body based on size in head
 *
 * ------------------------- end of file ---------------------------------------
 *
 * The layout of a MESHES block is as follows:
 *
 * - 4 byte magic header, containing the chars "MKJC"
 * - 4 byte int, containing the number of L3D meshes contained. The meshes are
 *   concatenated one after the other within the block (see below).
 *
 * -----------------------------------------------------------------------------
 *
 * The layout of a Body block is as follows:
 *
 * - 4 byte magic header, containing the chars "MKJC"
 * - 4 byte int, containing the number of ANM animations contained. The
 *   animation matadata are concatenated one after the other within the block
 *   (see below).
 *
 * ------------------------- start of animation metadata -----------------------
 *
 * - 4 bytes offset into the block
 * - 4 bytes of unknown data
 *
 * ------------------------- end of Body block ---------------------------------
 *
 * - 4 bytes offset into the block
 * - arbitrary size of body based on the size of an L3DMesh
 *
 * ------------------------- end of MESHES block -------------------------------
 *
 * The layout of a INFO block is as follows:
 *
 * - 4 byte int, containing the number of textures in the block.
 * - 8 byte look-up table * number of textures, containing
 *         block id - integer whose hexadecimal string corresponds of a block in
 *                    the file.
 *         unknown - TODO: Maybe type? Maybe layers?
 *
 * ------------------------- end of INFO block ---------------------------------
 *
 * The layout of a LHAudioBankSampleTable block is as follows:
 *
 * - 2 byte int, containing the number of sound samples in the block.
 * - 2 byte int, non-zero for atmosphere banks
 * - 640 byte audio metadata * number of sound samples, containing
 *         name - 256 characters
 *         unknown - TODO: 4 bytes
 *         id - 4 bytes
 *         if the sample is a bank - 4 bytes
 *         the size of the sample - 4 bytes
 *         the offset of the sample - 4 bytes
 *         if the sample is a clone - 4 bytes
 *         group - 2 bytes
 *         atmospheric group - 2 bytes
 *         4 unknowns - TODO: 4 bytes, 4 bytes, 2 bytes, 2 bytes
 *         sample rate - 4 bytes
 *         5 unknowns - TODO: 2 bytes, 2 bytes, 2 bytes, 2 bytes, 4 bytes
 *         start - 4 bytes
 *         end - 4 bytes
 *         description - 256 characters
 *         priority - 2 bytes
 *         3 unknowns - TODO: 2 bytes, 2 bytes, 2 bytes
 *         loop - 2 bytes
 *         start - 2 bytes
 *         pan - 1 byte
 *         unknowns - TODO: 2 bytes
 *         position - 3 * 32 bit floats
 *         volume - 1 byte
 *         user parameters - 2 bytes
 *         pitch - 2 bytes
 *         unknown - 2 bytes
 *         pitchDeviation - 2 bytes
 *         unknown - 2 bytes
 *         minimum distance - 32 bit float
 *         maximum distance - 32 bit float
 *         scale - 32 bit float
 *         loop type - 16 bit enumeration where: 0 is None, 1 is Restart, 2 is Once and 3 is Overlap
 *         3 unknowns - TODO: 2 bytes, 2 bytes, 2 bytes
 *         atmosphere - 2 bytes
 *
 * ------------------------- end of LHAudioBankSampleTable block ---------------
 *
 * The layout of a texture block is as follows:
 *
 * - 16 byte header containing 4 ints
 *         size - size of the block
 *         block id - integer whose hexadecimal string corresponds of a block in
 *                    the file.
 *         type - TODO: unknown, maybe it corresponds to the unknown in lookup
 *         dds file size - size of the dds file minus magic number
 * - variable size dds file without the first 4 byte magic number
 *
 * The base game uses DXT1 and DXT3 textures
 * The Creature Isle also uses DXT5 textures
 *
 * ------------------------- end of texture block ------------------------------
 *
 */

#include "PackFile.h"

#include <cassert>
#include <cstdio>
#include <cstring>

#include <algorithm>
#include <fstream>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

using namespace openblack::pack;

namespace
{
// Adapted from https://stackoverflow.com/a/13059195/10604387
//          and https://stackoverflow.com/a/46069245/10604387
struct membuf: std::streambuf
{
	membuf(char const* base, size_t size)
	{
		char* p(const_cast<char*>(base));
		this->setg(p, p, p + size);
	}
	std::streampos seekoff(off_type off, std::ios_base::seekdir way, [[maybe_unused]] std::ios_base::openmode which) override
	{
		if (way == std::ios_base::cur)
		{
			gbump(static_cast<int>(off));
		}
		else if (way == std::ios_base::end)
		{
			setg(eback(), egptr() + off, egptr());
		}
		else if (way == std::ios_base::beg)
		{
			setg(eback(), eback() + off, egptr());
		}
		return gptr() - eback();
	}

	std::streampos seekpos([[maybe_unused]] pos_type pos, [[maybe_unused]] std::ios_base::openmode which) override
	{
		return seekoff(pos - pos_type(static_cast<off_type>(0)), std::ios_base::beg, which);
	}
};
struct imemstream: virtual membuf, public std::istream
{
	imemstream(char const* base, size_t size)
	    : membuf(base, size)
	    , std::istream(dynamic_cast<std::streambuf*>(this))
	{
	}
};

struct PackBlockHeader
{
	static constexpr uint32_t k_BlockNameSize = 0x20;
	std::array<char, k_BlockNameSize> blockName;
	uint32_t blockSize;
};

/// Magic Key Jean-Claude Cottier
constexpr const std::array<char, 4> k_BlockMagic = {'M', 'K', 'J', 'C'};
} // namespace

std::string_view openblack::pack::ResultToStr(PackResult result)
{
	switch (result)
	{
	case PackResult::Success:
		return "Success";
	case PackResult::ErrCantOpen:
		return "Could not open file.";
	case PackResult::ErrFileTooSmall:
		return "File too small to be a valid Pack file.";
	case PackResult::ErrNoEntries:
		return "There are no sound entries in block.";
	case PackResult::ErrUnrecognizedHeader:
		return "Unrecognized Pack header.";
	case PackResult::ErrUnrecognizedBlockHeader:
		return "Unrecognized Pack Block header.";
	case PackResult::ErrFileNotEvenlySplit:
		return "File not evenly split into whole blocks.";
	case PackResult::ErrDuplicateBlockName:
		return "Duplicate block name.";
	case PackResult::ErrMissingInfoBlock:
		return "No INFO block in pack.";
	case PackResult::ErrMissingBodyBlock:
		return "No Body block in pack.";
	case PackResult::ErrMissingAudioBankSampleTableBlock:
		return "No LHAudioBankSampleTable block in pack.";
	case PackResult::ErrMissingAudioWaveDataBlock:
		return "No LHAudioWaveData block in sad pack.";
	case PackResult::ErrMissingTextureBlock:
		return "Required texture block missing.";
	case PackResult::ErrTextureBlockIdMismatch:
		return "Texture block id is not the same as block id.";
	case PackResult::ErrTextureDuplicate:
		return "Duplicate texture extracted.";
	case PackResult::ErrTextureInvalidDDSHeaderSize:
		return "Invalid DDS header sizes.";
	case PackResult::ErrMissingMeshBlock:
		return "No MESHES block in pack.";
	case PackResult::ErrMeshBlockHeaderMalformed:
		return "Unrecognized Mesh Block header.";
	case PackResult::ErrNotImplemented:
		return "Function is not yet implemented.";
	}
	std::unreachable();
}

PackResult PackFile::ReadBlocks(std::istream& stream, const std::set<std::string>& unread) noexcept
{
	assert(!_isLoaded);

	// Total file size
	std::size_t fsize = 0;
	if (stream.seekg(0, std::ios_base::end))
	{
		fsize = static_cast<std::size_t>(stream.tellg());
		stream.seekg(0);
	}

	std::array<char, k_Magic.size()> magic;
	if (fsize < magic.size() + sizeof(PackBlockHeader))
	{
		return PackResult::ErrFileTooSmall;
	}

	// First 8 bytes
	stream.read(magic.data(), magic.size());
	if (std::memcmp(magic.data(), k_Magic.data(), magic.size()) != 0)
	{
		return PackResult::ErrUnrecognizedHeader;
	}

	if (fsize < static_cast<std::size_t>(stream.tellg()) + sizeof(PackBlockHeader))
	{
		return PackResult::ErrFileTooSmall;
	}

	PackBlockHeader header;
	while (fsize - sizeof(PackBlockHeader) > static_cast<std::size_t>(stream.tellg()))
	{
		stream.read(reinterpret_cast<char*>(&header), sizeof(PackBlockHeader));

		const std::string name(header.blockName.data());
		if (_blocks.contains(name) || _unreadBlocks.contains(name))
		{
			return PackResult::ErrDuplicateBlockName;
		}

		if (unread.contains(name))
		{
			const auto offset = static_cast<uint64_t>(stream.tellg());
			if (fsize < offset + header.blockSize)
			{
				return PackResult::ErrFileTooSmall;
			}
			_unreadBlocks[name] = UnreadBlock {.offset = offset, .size = header.blockSize};
			stream.seekg(static_cast<std::streamoff>(offset + header.blockSize));
			continue;
		}

		_blocks[name] = std::vector<uint8_t>(header.blockSize);
		stream.read(reinterpret_cast<char*>(_blocks[name].data()), header.blockSize);
	}

	if (fsize < static_cast<std::size_t>(stream.tellg()))
	{
		return PackResult::ErrFileNotEvenlySplit;
	}

	return PackResult::Success;
}

PackResult PackFile::ResolveInfoBlock() noexcept
{
	if (!HasBlock("INFO"))
	{
		return PackResult::ErrMissingInfoBlock;
	}

	auto data = GetBlock("INFO");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());

	uint32_t totalTextures;
	stream.read(reinterpret_cast<char*>(&totalTextures), sizeof(uint32_t));

	// Read lookup
	_infoBlockLookup.resize(totalTextures);
	stream.read(reinterpret_cast<char*>(_infoBlockLookup.data()), _infoBlockLookup.size() * sizeof(_infoBlockLookup[0]));

	return PackResult::Success;
}

PackResult PackFile::ResolveBodyBlock() noexcept
{
	if (!HasBlock("Body"))
	{
		return PackResult::ErrMissingBodyBlock;
	}

	auto data = GetBlock("Body");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());

	// Greetings Jean-Claude Cottier
	std::array<char, k_BlockMagic.size()> magic;
	stream.read(magic.data(), magic.size());
	if (std::memcmp(magic.data(), k_BlockMagic.data(), magic.size()) != 0)
	{
		return PackResult::ErrUnrecognizedBlockHeader;
	}

	uint32_t totalAnimations;
	stream.read(reinterpret_cast<char*>(&totalAnimations), sizeof(uint32_t));

	// Read lookup offsets
	_bodyBlockLookup.resize(totalAnimations);
	stream.read(reinterpret_cast<char*>(_bodyBlockLookup.data()), _bodyBlockLookup.size() * sizeof(_bodyBlockLookup[0]));

	return PackResult::Success;
}

PackResult PackFile::ResolveAudioBankSampleTableBlock() noexcept
{
	if (!HasBlock("LHAudioBankSampleTable"))
	{
		return PackResult::ErrMissingAudioBankSampleTableBlock;
	}

	auto data = GetBlock("LHAudioBankSampleTable");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());
	std::size_t fsize = 0;
	if (stream.seekg(0, std::ios_base::end))
	{
		fsize = static_cast<std::size_t>(stream.tellg());
		stream.seekg(0);
	}

	if (fsize < sizeof(uint32_t))
	{
		return PackResult::ErrFileTooSmall;
	}

	uint16_t sampleCount;
	stream.read(reinterpret_cast<char*>(&sampleCount), sizeof(sampleCount));

	stream.read(reinterpret_cast<char*>(&_audioBankAtmosCount), sizeof(_audioBankAtmosCount));

	if (sampleCount == 0)
	{
		return PackResult::ErrNoEntries;
	}

	_audioSampleHeaders.resize(sampleCount);

	if (fsize != sizeof(uint32_t) + _audioSampleHeaders.size() * sizeof(_audioSampleHeaders[0]))
	{
		return PackResult::ErrFileTooSmall;
	}

	stream.read(reinterpret_cast<char*>(_audioSampleHeaders.data()),
	            _audioSampleHeaders.size() * sizeof(_audioSampleHeaders[0]));

	return PackResult::Success;
}

namespace
{
/// Reads a DDS file of a pack's texture block: its header, then its texels. Some files give no size of their texels,
/// so the size comes from the format and the texture's size.
std::optional<std::pair<DdsHeader, std::vector<uint8_t>>> ReadDds(std::span<const uint8_t> dds)
{
	imemstream ddsStream(reinterpret_cast<const char*>(dds.data()), dds.size());

	DdsHeader ddsHeader;
	ddsStream.read(reinterpret_cast<char*>(&ddsHeader), sizeof(DdsHeader));

	// Verify the header to validate the DDS file
	if (ddsHeader.size != sizeof(DdsHeader) || ddsHeader.format.size != sizeof(DdsPixelFormat))
	{
		return std::nullopt;
	}

	// Handle cases where this field is not provided
	// https://docs.microsoft.com/en-us/windows/win32/direct3ddds/dx-graphics-dds-pguide
	// Some Creature Isle DXT5 textures lack this field
	if (ddsHeader.pitchOrLinearSize == 0)
	{
		// The block-size is 8 bytes for DXT1, BC1, and BC4 formats, and 16 bytes for other block-compressed formats
		int blockSize;
		auto format = std::string(ddsHeader.format.fourCC.data(), ddsHeader.format.fourCC.size());
		if (format == "DXT1" || format == "BC1" || format == "BC4")
		{
			blockSize = 8;
		}
		else
		{
			blockSize = 16;
		}

		ddsHeader.pitchOrLinearSize = ((ddsHeader.width + 3) / 4) * ((ddsHeader.height + 3) / 4) * blockSize;
	}

	std::vector<uint8_t> dssTexels(ddsHeader.pitchOrLinearSize);
	ddsStream.read(reinterpret_cast<char*>(dssTexels.data()), dssTexels.size());
	return std::make_pair(ddsHeader, std::move(dssTexels));
}
} // namespace

PackResult PackFile::ExtractTexturesFromBlock() noexcept
{
	G3DTextureHeader header;
	constexpr uint32_t k_BlockNameSize = 0x20;
	std::array<char, k_BlockNameSize> blockName;
	for (const auto& item : _infoBlockLookup)
	{
		// Convert int id to string representation as hexadecimal key
		std::snprintf(blockName.data(), blockName.size(), "%x", item.blockId);

		if (!HasBlock(blockName.data()))
		{
			return PackResult::ErrMissingTextureBlock;
		}

		auto stream = GetBlockAsStream(blockName.data());

		stream->read(reinterpret_cast<char*>(&header), sizeof(header));
		std::vector<uint8_t> dds(header.size);
		stream->read(reinterpret_cast<char*>(dds.data()), dds.size() * sizeof(dds[0]));

		if (header.id != item.blockId)
		{
			return PackResult::ErrTextureBlockIdMismatch;
		}

		if (_textures.contains(blockName.data()))
		{
			return PackResult::ErrTextureDuplicate;
		}

		auto read = ReadDds(dds);
		if (!read)
		{
			return PackResult::ErrTextureInvalidDDSHeaderSize;
		}
		_textures[blockName.data()] = {header, read->first, std::move(read->second)};

		// The low resolution texture of the lowest detail levels, in the block named LOW and the same number. Its own
		// header is empty, and its DDS file takes the rest of the block.
		const auto lowName = std::string("LOW") + blockName.data();
		if (HasBlock(lowName))
		{
			const auto& block = GetBlock(lowName);
			if (block.size() > sizeof(G3DTextureHeader))
			{
				auto low = ReadDds(std::span(block).subspan(sizeof(G3DTextureHeader)));
				if (low)
				{
					_lowTextures[blockName.data()] = {header, low->first, std::move(low->second)};
				}
			}
		}
	}

	return PackResult::Success;
}

PackResult PackFile::ExtractAnimationsFromBlock() noexcept
{
	auto data = GetBlock("Body");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());

	// Read lookup
	constexpr uint32_t k_BlockNameSize = 0x20;
	constexpr uint32_t k_AnimationHeaderSize = 0x54;

	std::array<char, k_BlockNameSize> blockName;
	_animations.resize(_bodyBlockLookup.size());
	for (uint32_t i = 0; i < _bodyBlockLookup.size(); ++i)
	{
		snprintf(blockName.data(), k_BlockNameSize, "Julien%d", i);
		if (!HasBlock(blockName.data()))
		{
			return PackResult::ErrMissingTextureBlock;
		}

		auto animationData = GetBlock(blockName.data());
		_animations[i].resize(k_AnimationHeaderSize + animationData.size());

		stream.seekg(_bodyBlockLookup[i].offset);
		stream.read(reinterpret_cast<char*>(_animations[i].data()), k_AnimationHeaderSize);
		memcpy(_animations[i].data() + k_AnimationHeaderSize, animationData.data(), animationData.size());
	}

	return PackResult::Success;
}

PackResult PackFile::ResolveFileSegmentBankInfoBlock() noexcept
{
	// The game won't load a sound bank without this block; here it stays optional so that the packs that only have a
	// sample table keep loading.
	_audioBankInfo = {};
	if (!HasBlock("LHFileSegmentBankInfo"))
	{
		return PackResult::Success;
	}

	const auto& data = GetBlock("LHFileSegmentBankInfo");
	// The game doesn't check the block is long enough; every .sad of the game has 532 bytes
	if (data.size() < sizeof(_audioBankInfo))
	{
		return PackResult::ErrFileTooSmall;
	}

	std::memcpy(&_audioBankInfo, data.data(), sizeof(_audioBankInfo));

	return PackResult::Success;
}

PackResult PackFile::ExtractSoundsFromBlock() noexcept
{
	if (!HasBlock("LHAudioWaveData"))
	{
		return PackResult::ErrMissingAudioWaveDataBlock;
	}

	auto data = GetBlock("LHAudioWaveData");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());
	//	auto isSector = false;
	//	auto isPrevSector = false;

	_audioSampleData.resize(_audioSampleHeaders.size());
	for (int i = 0; const auto& sample : _audioSampleHeaders)
	{
		if (sample.offset > data.size())
		{
			return PackResult::ErrFileTooSmall;
		}
		if (sample.offset + sample.size > data.size())
		{
			return PackResult::ErrFileTooSmall;
		}

		_audioSampleData[i].resize(sample.size);

		stream.seekg(sample.offset);
		stream.read(reinterpret_cast<char*>(_audioSampleData[i].data()), sample.size);

		++i;
	}

	return PackResult::Success;
}

PackResult PackFile::ResolveMeshBlock() noexcept
{
	if (!HasBlock("MESHES"))
	{
		return PackResult::ErrMissingMeshBlock;
	}
	auto data = GetBlock("MESHES");

	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());
	// Greetings Jean-Claude Cottier
	std::array<char, k_BlockMagic.size()> magic;
	stream.read(magic.data(), magic.size());
	if (std::memcmp(magic.data(), k_BlockMagic.data(), magic.size()) != 0)
	{
		return PackResult::ErrMeshBlockHeaderMalformed;
	}

	uint32_t meshCount;
	stream.read(reinterpret_cast<char*>(&meshCount), sizeof(meshCount));
	std::vector<uint32_t> meshOffsets(meshCount);
	stream.read(reinterpret_cast<char*>(meshOffsets.data()), meshOffsets.size() * sizeof(meshOffsets[0]));

	_meshes.resize(meshOffsets.size());
	for (std::size_t i = 0; i < _meshes.size(); i++)
	{
		auto size = (i == _meshes.size() - 1 ? data.size() : meshOffsets[i + 1]) - meshOffsets[i];
		_meshes[i].resize(size);
		stream.read(reinterpret_cast<char*>(_meshes[i].data()), _meshes[i].size() * sizeof(_meshes[i][0]));
	}

	return PackResult::Success;
}

PackResult PackFile::WriteBlocks(std::ostream& stream) const noexcept
{
	assert(!_isLoaded);

	// Magic number
	stream.write(k_Magic.data(), k_Magic.size());

	PackBlockHeader header;

	for (const auto& [name, contents] : _blocks)
	{
		std::snprintf(header.blockName.data(), header.blockName.size(), "%s", name.c_str());
		header.blockSize = static_cast<uint32_t>(contents.size() * sizeof(contents[0]));

		stream.write(reinterpret_cast<const char*>(&header), sizeof(header));
		stream.write(reinterpret_cast<const char*>(contents.data()), header.blockSize);
	}

	return PackResult::Success;
}

PackResult PackFile::CreateRawBlock(const std::string& name, std::vector<uint8_t>&& data) noexcept
{
	if (HasBlock(name))
	{
		return PackResult::ErrDuplicateBlockName;
	}

	_blocks[name] = std::move(data);

	return PackResult::Success;
}

PackResult PackFile::CreateMeshBlock() noexcept
{
	if (HasBlock("MESHES"))
	{
		return PackResult::ErrDuplicateBlockName;
	}

	size_t offset = 0;
	std::vector<uint8_t> contents;

	auto meshCount = static_cast<uint32_t>(_meshes.size());
	contents.resize(k_BlockMagic.size() + sizeof(meshCount));

	std::memcpy(contents.data() + offset, k_BlockMagic.data(), k_BlockMagic.size());
	offset += k_BlockMagic.size();
	std::memcpy(contents.data() + offset, &meshCount, sizeof(meshCount));
	offset += sizeof(meshCount);

	contents.resize(offset + sizeof(uint32_t) * meshCount);
	if (meshCount > 0)
	{
		const auto previousOffset = offset;
		offset += sizeof(uint32_t) * meshCount;
		for (size_t i = 0; i < _meshes.size(); ++i)
		{
			auto* meshOffsets = reinterpret_cast<uint32_t*>(&contents[previousOffset]);
			meshOffsets[i] = static_cast<uint32_t>(offset);
			offset += _meshes[i].size();
		}
		contents.resize(offset);
		for (size_t i = 0; i < _meshes.size(); ++i)
		{
			if (!_meshes[i].empty())
			{
				auto meshOffset = reinterpret_cast<uint32_t*>(&contents[previousOffset])[i];
				std::memcpy(&contents[meshOffset], _meshes[i].data(), _meshes[i].size() * sizeof(_meshes[i][0]));
			}
		}
	}

	_blocks["MESHES"] = std::move(contents);

	return PackResult::Success;
}

PackResult PackFile::InsertMesh(std::vector<uint8_t> data) noexcept
{
	_meshes.emplace_back(std::move(data));

	return PackResult::Success;
}

PackResult PackFile::CreateInfoBlock() noexcept
{
	if (HasBlock("INFO"))
	{
		return PackResult::ErrDuplicateBlockName;
	}

	uint32_t offset = 0;
	std::vector<uint8_t> contents;

	auto totalTextures = static_cast<uint32_t>(_infoBlockLookup.size());
	contents.resize(sizeof(totalTextures) + _infoBlockLookup.size() * sizeof(_infoBlockLookup[0]));

	std::memcpy(contents.data() + offset, &totalTextures, sizeof(totalTextures));
	offset += static_cast<uint32_t>(sizeof(totalTextures));

	std::memcpy(contents.data() + offset, _infoBlockLookup.data(), _infoBlockLookup.size() * sizeof(_infoBlockLookup[0]));

	_blocks["INFO"] = std::move(contents);

	return PackResult::Success;
}

PackResult PackFile::CreateBodyBlock() noexcept
{
	if (HasBlock("Body"))
	{
		return PackResult::ErrDuplicateBlockName;
	}

	std::vector<uint8_t> contents;

	_blocks["Body"] = std::move(contents);

	return PackResult::Success;
}

PackFile::PackFile() noexcept = default;
PackFile::~PackFile() noexcept = default;

PackResult PackFile::ReadFile(std::istream& stream) noexcept
{
	return ReadFile(stream, {});
}

PackResult PackFile::ReadFile(std::istream& stream, const std::set<std::string>& unreadBlocks) noexcept
{
	PackResult result;

	result = ReadBlocks(stream, unreadBlocks);
	if (result != PackResult::Success)
	{
		return result;
	}

	// Mesh pack
	if (HasBlock("INFO"))
	{
		result = ResolveInfoBlock();
		if (result != PackResult::Success)
		{
			return result;
		}

		result = ExtractTexturesFromBlock();
		if (result != PackResult::Success)
		{
			return result;
		}

		result = ResolveMeshBlock();
		if (result != PackResult::Success)
		{
			return result;
		}
	}

	// Anim pack
	if (HasBlock("Body"))
	{
		result = ResolveBodyBlock();
		if (result != PackResult::Success)
		{
			return result;
		}

		result = ExtractAnimationsFromBlock();
		if (result != PackResult::Success)
		{
			return result;
		}
	}

	// Sound pack
	if (HasBlock("LHAudioBankSampleTable"))
	{
		result = ResolveAudioBankSampleTableBlock();
		if (result != PackResult::Success)
		{
			return result;
		}

		result = ResolveFileSegmentBankInfoBlock();
		if (result != PackResult::Success)
		{
			return result;
		}
		// Samples left unread are read from the file by their headers' offsets when wanted
		if (!_unreadBlocks.contains("LHAudioWaveData"))
		{
			result = ExtractSoundsFromBlock();
			if (result != PackResult::Success)
			{
				return result;
			}
		}
	}

	_isLoaded = true;

	return PackResult::Success;
}

PackResult PackFile::ReadAudioHeaders(std::istream& stream) noexcept
{
	const auto result = ReadFile(stream, {"LHAudioWaveData"});
	const auto waveData = GetUnreadBlock("LHAudioWaveData");
	if (result != PackResult::Success || !waveData.has_value() || !HasBlock("LHAudioBankSampleTable"))
	{
		return result;
	}
	// The same checks as a read of the sample data: each sample lies within the sample data
	for (const auto& sample : _audioSampleHeaders)
	{
		if (sample.offset > waveData->size || static_cast<uint32_t>(sample.offset + sample.size) > waveData->size)
		{
			_isLoaded = false;
			return PackResult::ErrFileTooSmall;
		}
	}
	return PackResult::Success;
}

namespace
{
static_assert(sizeof(PackBlockHeader) == k_BlockHeaderSize);

/// The name of the block of a texture: its number in hexadecimal
std::string TextureBlockName(uint32_t blockId)
{
	std::array<char, PackBlockHeader::k_BlockNameSize> name {};
	std::snprintf(name.data(), name.size(), "%x", blockId);
	return name.data();
}

/// The first count bytes of the body of a block that starts at bodyOffset in the file, when the header before the body
/// has the name and the size. No value when the header is not the same or the file is too short.
std::optional<std::vector<uint8_t>> ReadBlockAt(std::istream& stream, std::string_view name, uint64_t bodyOffset, uint32_t size,
                                                size_t count)
{
	if (bodyOffset < k_BlockHeaderSize || count > size)
	{
		return std::nullopt;
	}
	PackBlockHeader header {};
	stream.clear();
	stream.seekg(static_cast<std::streamoff>(bodyOffset - k_BlockHeaderSize));
	stream.read(reinterpret_cast<char*>(&header), sizeof(header));
	const auto nameEnd = std::find(header.blockName.begin(), header.blockName.end(), '\0');
	const std::string_view headerName(header.blockName.data(), static_cast<size_t>(nameEnd - header.blockName.begin()));
	if (!stream || header.blockSize != size || headerName != name)
	{
		return std::nullopt;
	}
	std::vector<uint8_t> body(count);
	stream.read(reinterpret_cast<char*>(body.data()), static_cast<std::streamsize>(body.size()));
	if (!stream)
	{
		return std::nullopt;
	}
	return body;
}
} // namespace

PackResult PackFile::ReadMeshPackIndex(std::istream& stream, std::span<const BlockPlace> places) noexcept
{
	assert(!_isLoaded);

	// Total file size
	std::size_t fsize = 0;
	if (stream.seekg(0, std::ios_base::end))
	{
		fsize = static_cast<std::size_t>(stream.tellg());
	}

	for (const auto& place : places)
	{
		if (place.offset + k_BlockHeaderSize + place.size > fsize)
		{
			return PackResult::ErrFileTooSmall;
		}
		if (_blocks.contains(place.name) || _unreadBlocks.contains(place.name))
		{
			return PackResult::ErrDuplicateBlockName;
		}
		const auto bodyOffset = place.offset + k_BlockHeaderSize;
		// Only the index is read now. The other blocks stay in the file.
		if (place.name != "INFO" && place.name != "MESHES")
		{
			_unreadBlocks[place.name] = UnreadBlock {.offset = bodyOffset, .size = place.size};
			continue;
		}
		auto body = ReadBlockAt(stream, place.name, bodyOffset, place.size, place.size);
		if (!body)
		{
			return PackResult::ErrUnrecognizedBlockHeader;
		}
		_blocks[place.name] = std::move(*body);
	}

	auto result = ResolveInfoBlock();
	if (result != PackResult::Success)
	{
		return result;
	}

	// Each texture of the lookup has its own block in the file
	std::set<uint32_t> textures;
	for (const auto& item : _infoBlockLookup)
	{
		if (!textures.insert(item.blockId).second)
		{
			return PackResult::ErrTextureDuplicate;
		}
		if (!_unreadBlocks.contains(TextureBlockName(item.blockId)))
		{
			return PackResult::ErrMissingTextureBlock;
		}
	}

	result = ResolveMeshBlock();
	if (result != PackResult::Success)
	{
		return result;
	}

	_isLoaded = true;
	return PackResult::Success;
}

std::optional<G3DTexture> PackFile::ReadTexture(std::istream& stream, uint32_t blockId, bool low) const noexcept
{
	const auto name = TextureBlockName(blockId);
	const auto place = GetUnreadBlock(name);
	if (!place || place->size < sizeof(G3DTextureHeader))
	{
		return std::nullopt;
	}
	// A low resolution texture needs only the header of its texture
	const auto block = ReadBlockAt(stream, name, place->offset, place->size, low ? sizeof(G3DTextureHeader) : place->size);
	if (!block)
	{
		return std::nullopt;
	}
	G3DTextureHeader header {};
	std::memcpy(&header, block->data(), sizeof(header));
	if (header.id != blockId)
	{
		return std::nullopt;
	}

	if (!low)
	{
		// The same read as ExtractTexturesFromBlock: the DDS file has the size that the header gives
		std::vector<uint8_t> dds(header.size);
		const auto available = std::min<size_t>(dds.size(), block->size() - sizeof(header));
		std::copy_n(block->begin() + sizeof(header), available, dds.begin());
		auto read = ReadDds(dds);
		if (!read)
		{
			return std::nullopt;
		}
		return G3DTexture {header, read->first, std::move(read->second)};
	}

	// The low resolution texture is in the block named LOW and the same number. Its own header is empty, and its DDS
	// file takes the rest of the block.
	const auto lowName = "LOW" + name;
	const auto lowPlace = GetUnreadBlock(lowName);
	if (!lowPlace || lowPlace->size <= sizeof(G3DTextureHeader))
	{
		return std::nullopt;
	}
	const auto lowBlock = ReadBlockAt(stream, lowName, lowPlace->offset, lowPlace->size, lowPlace->size);
	if (!lowBlock)
	{
		return std::nullopt;
	}
	auto read = ReadDds(std::span(*lowBlock).subspan(sizeof(G3DTextureHeader)));
	if (!read)
	{
		return std::nullopt;
	}
	return G3DTexture {header, read->first, std::move(read->second)};
}

PackResult PackFile::Open(const std::filesystem::path& filepath) noexcept
{
	std::ifstream stream(filepath, std::ios::binary);

	if (!stream.is_open())
	{
		return PackResult::ErrCantOpen;
	}

	return ReadFile(stream);
}

PackResult PackFile::Open(const std::vector<uint8_t>& buffer) noexcept
{
	assert(!_isLoaded);

	imemstream stream(reinterpret_cast<const char*>(buffer.data()), buffer.size() * sizeof(buffer[0]));

	return ReadFile(stream);
}

PackResult PackFile::OpenAudioIndex(const std::filesystem::path& filepath) noexcept
{
	assert(!_isLoaded);

	std::ifstream stream(filepath, std::ios::binary);
	if (!stream.is_open())
	{
		return PackResult::ErrCantOpen;
	}

	auto result = ReadBlocks(stream, {"LHAudioWaveData"});
	if (result != PackResult::Success)
	{
		return result;
	}
	const auto waveData = GetUnreadBlock("LHAudioWaveData");
	if (!waveData)
	{
		return PackResult::ErrMissingAudioWaveDataBlock;
	}
	result = ResolveAudioBankSampleTableBlock();
	if (result != PackResult::Success)
	{
		return result;
	}
	result = ResolveFileSegmentBankInfoBlock();
	if (result != PackResult::Success)
	{
		return result;
	}
	// Every sample lies within the sample data
	for (const auto& sample : _audioSampleHeaders)
	{
		if (static_cast<uint64_t>(sample.offset) + sample.size > waveData->size)
		{
			return PackResult::ErrFileTooSmall;
		}
	}

	_isLoaded = true;
	return PackResult::Success;
}

std::optional<std::pair<uint64_t, uint32_t>> PackFile::GetAudioSampleFileSpan(uint32_t index) const noexcept
{
	const auto waveData = GetUnreadBlock("LHAudioWaveData");
	if (!waveData || index >= _audioSampleHeaders.size())
	{
		return std::nullopt;
	}
	const auto& sample = _audioSampleHeaders[index];
	return std::pair {waveData->offset + sample.offset, sample.size};
}

PackResult PackFile::Write(const std::filesystem::path& filepath) noexcept
{
	assert(!_isLoaded);

	std::ofstream stream(filepath, std::ios::binary);

	if (!stream.is_open())
	{
		return PackResult::ErrCantOpen;
	}

	return WriteBlocks(stream);
}

std::unique_ptr<std::istream> PackFile::GetBlockAsStream(const std::string& name) const noexcept
{
	const auto& data = GetBlock(name);
	return std::make_unique<imemstream>(reinterpret_cast<const char*>(data.data()), data.size());
}
