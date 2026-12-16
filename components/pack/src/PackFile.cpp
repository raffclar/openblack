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
#include <cstring>

#include <algorithm>
#include <fstream>
#include <optional>
#include <span>
#include <string>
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
		const off_type size = egptr() - eback();
		off_type target = off;
		if (way == std::ios_base::cur)
		{
			target += gptr() - eback();
		}
		else if (way == std::ios_base::end)
		{
			target += size;
		}
		// A position outside the buffer fails and does not move the read position. The stream then stops, and the
		// next read gets no bytes. Without this check, a read after a seek past the end reads outside the buffer.
		if (target < 0 || target > size)
		{
			return {static_cast<off_type>(-1)};
		}
		setg(eback(), eback() + target, egptr());
		return target;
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
	case PackResult::ErrMissingFileSegmentBankInfoBlock:
		return "No LHFileSegmentBankInfo block in sad pack.";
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
	if (fsize < magic.size())
	{
		return PackResult::ErrFileTooSmall;
	}

	// First 8 bytes
	stream.read(magic.data(), magic.size());
	if (std::memcmp(magic.data(), k_Magic.data(), magic.size()) != 0)
	{
		return PackResult::ErrUnrecognizedHeader;
	}

	// The game reads block headers until the file has no space for one more. A file with no blocks is not an error.
	PackBlockHeader header;
	while (static_cast<std::size_t>(stream.tellg()) + sizeof(PackBlockHeader) <= fsize)
	{
		stream.read(reinterpret_cast<char*>(&header), sizeof(PackBlockHeader));

		const std::string name(header.blockName.begin(), std::ranges::find(header.blockName, '\0'));
		// The game finds the last block with a name, so a later block replaces an earlier block with the same name
		_blocks.erase(name);
		_unreadBlocks.erase(name);
		_incompleteBlocks.erase(name);

		const auto offset = static_cast<uint64_t>(stream.tellg());
		if (fsize < offset + header.blockSize)
		{
			// The sample data of a sound pack stays in the file. When this block is not complete, the read stops, as it
			// does when a sample is past the end of the data.
			if (unread.contains(name))
			{
				return PackResult::ErrFileTooSmall;
			}
			// The game cannot read a block that is not complete, and continues as if the block is not in the file. It still
			// knows the name: a sound pack with a block of the bank that is not complete is a bank that fails to load.
			_incompleteBlocks.insert(name);
			break;
		}

		if (unread.contains(name))
		{
			_unreadBlocks[name] = UnreadBlock {.offset = offset, .size = header.blockSize};
			stream.seekg(static_cast<std::streamoff>(offset + header.blockSize));
			continue;
		}

		_blocks[name] = std::vector<uint8_t>(header.blockSize);
		stream.read(reinterpret_cast<char*>(_blocks[name].data()), header.blockSize);
	}

	return PackResult::Success;
}

namespace
{
/// The number of entries of a table that the block holds after the count and `skip` bytes. A count larger than the
/// block reads past the block in the game. Only the entries in the block are kept.
template <typename Entry>
[[nodiscard]] std::size_t EntriesInBlock(uint32_t count, std::size_t blockSize, std::size_t skip) noexcept
{
	const auto start = skip + sizeof(uint32_t);
	return blockSize < start ? 0 : std::min<std::size_t>(count, (blockSize - start) / sizeof(Entry));
}
} // namespace

PackResult PackFile::ResolveInfoBlock() noexcept
{
	if (!HasBlock("INFO"))
	{
		return PackResult::ErrMissingInfoBlock;
	}

	const auto& data = GetBlock("INFO");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());

	uint32_t totalTextures = 0;
	stream.read(reinterpret_cast<char*>(&totalTextures), sizeof(uint32_t));

	// Read lookup
	_infoBlockLookup.resize(EntriesInBlock<InfoBlockLookup>(totalTextures, data.size(), 0));
	stream.read(reinterpret_cast<char*>(_infoBlockLookup.data()), _infoBlockLookup.size() * sizeof(_infoBlockLookup[0]));

	return PackResult::Success;
}

PackResult PackFile::ResolveBodyBlock() noexcept
{
	if (!HasBlock("Body"))
	{
		return PackResult::ErrMissingBodyBlock;
	}

	const auto& data = GetBlock("Body");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());

	// The game does not examine the four bytes before the count (MKJC in every pack of the game)
	stream.seekg(k_BlockMagic.size());

	uint32_t totalAnimations = 0;
	stream.read(reinterpret_cast<char*>(&totalAnimations), sizeof(uint32_t));

	// Read lookup offsets
	_bodyBlockLookup.resize(EntriesInBlock<BodyBlockLookup>(totalAnimations, data.size(), k_BlockMagic.size()));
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

	_audioSampleHeaders.resize(sampleCount);

	// The game reads the headers of all the samples after the count. A block with more bytes is not a fault, and a
	// block with no samples is a bank with no samples.
	if (fsize < sizeof(uint32_t) + _audioSampleHeaders.size() * sizeof(_audioSampleHeaders[0]))
	{
		_audioSampleHeaders.clear();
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
	constexpr uint32_t k_BlockNameSize = 0x20;
	std::array<char, k_BlockNameSize> blockName;
	for (const auto& item : _infoBlockLookup)
	{
		// Convert int id to string representation as hexadecimal key
		std::snprintf(blockName.data(), blockName.size(), "%x", item.blockId);

		// The INFO list can give a texture two times. The game reads the same block for the two entries.
		if (_textures.contains(blockName.data()))
		{
			continue;
		}

		// The game keeps a texture with no block and continues the load
		if (!HasBlock(blockName.data()) || GetBlock(blockName.data()).size() < sizeof(G3DTextureHeader))
		{
			_segmentsNotRead.emplace_back(blockName.data());
			continue;
		}

		auto stream = GetBlockAsStream(blockName.data());

		G3DTextureHeader header;
		stream->read(reinterpret_cast<char*>(&header), sizeof(header));
		std::vector<uint8_t> dds(header.size);
		stream->read(reinterpret_cast<char*>(dds.data()), dds.size() * sizeof(dds[0]));

		// The game gives the texture the number from the INFO list. It does not read the number in the block.
		header.id = item.blockId;

		auto read = ReadDds(dds);
		if (!read)
		{
			_segmentsNotRead.emplace_back(blockName.data());
			continue;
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
	const auto& data = GetBlock("Body");
	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());

	// Read lookup
	constexpr uint32_t k_BlockNameSize = 0x20;
	constexpr uint32_t k_AnimationHeaderSize = 0x54;

	std::array<char, k_BlockNameSize> blockName;
	_animations.resize(_bodyBlockLookup.size());
	for (uint32_t i = 0; i < _bodyBlockLookup.size(); ++i)
	{
		snprintf(blockName.data(), k_BlockNameSize, "Julien%d", i);
		// The game keeps the animation with no keyframes and continues the load. The animation stays empty here.
		if (!HasBlock(blockName.data()))
		{
			_segmentsNotRead.emplace_back(blockName.data());
			continue;
		}

		const auto& animationData = GetBlock(blockName.data());
		_animations[i].resize(k_AnimationHeaderSize + animationData.size());

		stream.clear();
		stream.seekg(_bodyBlockLookup[i].offset);
		stream.read(reinterpret_cast<char*>(_animations[i].data()), k_AnimationHeaderSize);
		memcpy(_animations[i].data() + k_AnimationHeaderSize, animationData.data(), animationData.size());
	}

	return PackResult::Success;
}

PackResult PackFile::ResolveFileSegmentBankInfoBlock() noexcept
{
	_audioBankInfo = {};
	if (!HasBlock("LHFileSegmentBankInfo"))
	{
		return PackResult::ErrMissingFileSegmentBankInfoBlock;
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
	const auto& data = GetBlock("MESHES");

	imemstream stream(reinterpret_cast<const char*>(data.data()), data.size());
	// The game does not examine the four bytes before the count (MKJC in every pack of the game)
	stream.seekg(k_BlockMagic.size());

	uint32_t meshCount = 0;
	stream.read(reinterpret_cast<char*>(&meshCount), sizeof(meshCount));
	std::vector<uint32_t> meshOffsets(EntriesInBlock<uint32_t>(meshCount, data.size(), k_BlockMagic.size()));
	stream.read(reinterpret_cast<char*>(meshOffsets.data()), meshOffsets.size() * sizeof(meshOffsets[0]));

	// Each mesh goes from its offset to the next offset, or to the end of the block. A mesh with an offset outside the
	// block, or after the next offset, stays empty.
	_meshes.resize(meshOffsets.size());
	for (std::size_t i = 0; i < _meshes.size(); i++)
	{
		const std::size_t start = meshOffsets[i];
		const std::size_t end = i == _meshes.size() - 1 ? data.size() : meshOffsets[i + 1];
		if (start >= end || end > data.size())
		{
			continue;
		}
		_meshes[i].assign(data.begin() + static_cast<std::ptrdiff_t>(start), data.begin() + static_cast<std::ptrdiff_t>(end));
	}

	return PackResult::Success;
}

PackResult PackFile::WriteBlocks(std::ostream& stream) const noexcept
{
	assert(!_isLoaded);

	// Magic number
	stream.write(k_Magic.data(), k_Magic.size());

	for (const auto& [name, contents] : _blocks)
	{
		// The bytes of the name after its end are zero, so that the file has no bytes that the program did not set
		PackBlockHeader header {};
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

	// An empty list can have no address
	if (!_infoBlockLookup.empty())
	{
		std::memcpy(contents.data() + offset, _infoBlockLookup.data(), _infoBlockLookup.size() * sizeof(_infoBlockLookup[0]));
	}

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

bool PackFile::HasSoundBankBlock() const noexcept
{
	return std::ranges::any_of(k_SoundBankBlocks, [this](const char* name) {
		return HasBlock(name) || _unreadBlocks.contains(name) || _incompleteBlocks.contains(name);
	});
}

PackResult PackFile::CheckSoundBankBlocks() const noexcept
{
	// The game checks the blocks in this order and drops the whole bank at the first one that it cannot read
	if (!HasBlock("LHFileSegmentBankInfo"))
	{
		return PackResult::ErrMissingFileSegmentBankInfoBlock;
	}
	if (!HasBlock("LHAudioWaveData") && !_unreadBlocks.contains("LHAudioWaveData"))
	{
		return PackResult::ErrMissingAudioWaveDataBlock;
	}
	if (!HasBlock("LHAudioBankSampleTable"))
	{
		return PackResult::ErrMissingAudioBankSampleTableBlock;
	}
	return PackResult::Success;
}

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

	// Mesh pack. The game loads the meshes when the pack has no INFO block, and the textures when it has no MESHES block.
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
	}
	if (HasBlock("MESHES"))
	{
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

	// Sound pack. The game drops the whole bank when the bank info, the sample data or the sample table is missing or
	// not complete, and logs an error.
	if (HasSoundBankBlock())
	{
		result = CheckSoundBankBlocks();
		if (result != PackResult::Success)
		{
			return result;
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
	if (result != PackResult::Success || !waveData.has_value())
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
	result = CheckSoundBankBlocks();
	if (result != PackResult::Success)
	{
		return result;
	}
	const auto waveData = GetUnreadBlock("LHAudioWaveData");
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
