/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <chrono>
#include <optional>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

/// The slots of the video memory that hold the game's textures. Pure rules, tested on their own.
///
/// The game makes a fixed list of slots when it opens the graphics device. A texture takes a slot of its size when it is
/// drawn and has no slot. When no slot of that size is free, the texture takes the slot of the texture that it drew the
/// longest time ago, and that texture loses its picture. A land block that loses its picture paints all of its texture
/// again when the game next draws the block.
///
/// The slots of full size continue to the most video memory that the game uses: 256 MB by default, which gives 2045
/// slots. The textures of the game and the blocks of the largest story land do not fill these slots.
namespace openblack::graphics::texture_slots
{

/// The size of a slot, from the size class of the texture that it holds
enum class SizeClass : uint8_t
{
	/// A page of 256 by 256 texels, or 128 by 128 texels when the computer has little memory. Each land block, model skin
	/// and picture file takes one.
	Page = 0,
	/// A page of 256 by 256 texels with 5 bits for each colour, for the frames of a film
	Film = 1,
	/// A page of 32 by 32 texels, for the shadows of the things that move
	Small = 2,
	/// A page of 256 by 256 texels, also when the computer has little memory
	FullPage = 3,
};

/// The most video memory that the game uses for its slots by default, in bytes
inline constexpr uint64_t k_DefaultMostVideoBytes = uint64_t {256} << 20U;
/// The count of small slots
inline constexpr uint32_t k_SmallSlots = 16;
/// The count of full pages that the game makes when the computer has little memory
inline constexpr uint32_t k_FullPageSlots = 6;
/// The count of film slots when no film plays
inline constexpr uint32_t k_FilmSlots = 3;
/// The count of film slots that the first film asks for
inline constexpr uint32_t k_FilmSlotsWhileFilm = 8;
/// A land block counts as drawn this long after its draw, thus it keeps its slot longer than other textures
inline constexpr std::chrono::milliseconds k_LandBlockLead {2000};
/// Each texel of a slot has 2 bytes
inline constexpr uint32_t k_BytesPerTexel = 2;

/// How the game makes its slots
struct Settings
{
	/// The most video memory for the slots, in bytes
	uint64_t mostVideoBytes {k_DefaultMostVideoBytes};
	/// The computer has little memory: the pages become 128 by 128 texels
	bool lowMemory {false};
	/// The graphics card has memory that it shares with the computer. The small slots go into it, thus they do not count
	/// in the video memory.
	bool sharedMemory {false};
};

/// The width and the height of a slot, in texels
[[nodiscard]] constexpr uint32_t SideOf(SizeClass size, bool lowMemory)
{
	switch (size)
	{
	case SizeClass::Small:
		return 32;
	case SizeClass::FullPage:
		return 256;
	case SizeClass::Page:
	case SizeClass::Film:
		break;
	}
	return lowMemory ? 128 : 256;
}

/// The video memory of a slot, in bytes
[[nodiscard]] constexpr uint64_t BytesOf(SizeClass size, bool lowMemory)
{
	const uint64_t side = SideOf(size, lowMemory);
	return side * side * k_BytesPerTexel;
}

/// The count of page slots. The game makes the small slots, the full pages and the film slots first. Then it makes one
/// page slot, and more page slots until the video memory of all the slots is the most video memory or more.
[[nodiscard]] constexpr uint32_t PageSlots(const Settings& settings, uint32_t filmSlots = k_FilmSlots)
{
	uint64_t before = filmSlots * BytesOf(SizeClass::Film, settings.lowMemory);
	if (!settings.sharedMemory)
	{
		before += k_SmallSlots * BytesOf(SizeClass::Small, settings.lowMemory);
	}
	if (settings.lowMemory)
	{
		before += k_FullPageSlots * BytesOf(SizeClass::FullPage, settings.lowMemory);
	}
	const uint64_t page = BytesOf(SizeClass::Page, settings.lowMemory);
	if (before + page >= settings.mostVideoBytes)
	{
		return 1;
	}
	return static_cast<uint32_t>((settings.mostVideoBytes - before + page - 1) / page);
}

/// The name of a texture in the pool
using TextureId = uint32_t;

/// The list of slots and the textures that hold them
class Pool
{
public:
	explicit Pool(Settings settings = {});

	/// Makes the slots, as when the game opens the graphics device or shows its window again. Use ReleaseAll first.
	void Build();
	/// Releases all the slots, as when the window becomes an icon or the display mode changes. Gives the textures that
	/// lost their pictures. Use Build to make the slots again.
	[[nodiscard]] std::vector<TextureId> ReleaseAll();
	/// A texture is drawn at the time `now`. A texture with no slot takes one. Gives the texture that lost its slot to it.
	[[nodiscard]] std::optional<TextureId> Use(TextureId texture, SizeClass size, std::chrono::milliseconds now,
	                                           bool landBlock);
	/// The texture is deleted. Its slot becomes free, and no texture loses its picture.
	void Release(TextureId texture);
	/// The first film starts. Gives the textures that lost their pictures to the film slots.
	[[nodiscard]] std::vector<TextureId> StartFilm();
	/// The last film ends. Gives the textures that lost their pictures, which are frames of the film.
	[[nodiscard]] std::vector<TextureId> EndFilm();

	[[nodiscard]] uint32_t SlotsOf(SizeClass size) const;
	[[nodiscard]] uint32_t FreeSlotsOf(SizeClass size) const;
	[[nodiscard]] bool Holds(TextureId texture) const;

private:
	struct Slot
	{
		SizeClass size {SizeClass::Page};
		bool shared {false};
		std::optional<TextureId> owner;
	};
	struct Holder
	{
		/// The time of the last draw, with the lead of a land block
		std::chrono::milliseconds drawn {0};
		bool holdsSlot {false};
	};

	/// Makes a slot at the front of the list
	void Make(SizeClass size, bool shared);
	/// Releases the slot at `index`. Gives its owner, which loses its picture.
	std::optional<TextureId> ReleaseAt(size_t index);

	Settings _settings;
	uint32_t _filmSlots {k_FilmSlots};
	/// The slots in the order of the game's list
	std::vector<Slot> _slots;
	std::unordered_map<TextureId, Holder> _holders;
};

/// The land blocks that lost their pictures. Each one paints all of its texture again when the game next draws it.
class WaitingPaints
{
public:
	void Lose(TextureId block);
	/// The blocks that the game draws now. Gives those that paint now.
	[[nodiscard]] std::vector<TextureId> Drawn(std::span<const TextureId> blocks);
	void Clear() { _waiting.clear(); }
	[[nodiscard]] bool Empty() const { return _waiting.empty(); }

private:
	std::unordered_set<TextureId> _waiting;
};

} // namespace openblack::graphics::texture_slots
