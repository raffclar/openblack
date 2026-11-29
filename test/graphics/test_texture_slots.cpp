/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <array>
#include <chrono>
#include <tuple>
#include <vector>

#include <gtest/gtest.h>

#include "Graphics/TextureSlots.h"

using namespace std::chrono_literals;
using openblack::graphics::texture_slots::k_DefaultMostVideoBytes;
using openblack::graphics::texture_slots::k_LandBlockLead;
using openblack::graphics::texture_slots::PageSlots;
using openblack::graphics::texture_slots::Pool;
using openblack::graphics::texture_slots::Settings;
using openblack::graphics::texture_slots::SizeClass;
using openblack::graphics::texture_slots::TextureId;
using openblack::graphics::texture_slots::WaitingPaints;

namespace
{
constexpr uint64_t k_MegaByte = uint64_t {1} << 20U;
constexpr uint64_t k_PageBytes = 256 * 256 * 2;

/// A pool with `pages` page slots: the small slots go into the shared memory, thus only the 3 film slots come first
Settings SmallPool(uint32_t pages)
{
	return {.mostVideoBytes = (3 + pages) * k_PageBytes, .sharedMemory = true};
}

/// Draws each texture in `textures` one time, one millisecond after the last. Gives the textures that lost their slots.
std::vector<TextureId> DrawAll(Pool& pool, const std::vector<TextureId>& textures, std::chrono::milliseconds& now,
                               bool landBlocks = false)
{
	std::vector<TextureId> lost;
	for (const auto texture : textures)
	{
		if (const auto loser = pool.Use(texture, SizeClass::Page, now, landBlocks); loser.has_value())
		{
			lost.push_back(*loser);
		}
		now += 1ms;
	}
	return lost;
}

std::vector<TextureId> Range(TextureId first, TextureId count)
{
	std::vector<TextureId> textures(count);
	for (TextureId i = 0; i < count; ++i)
	{
		textures[i] = first + i;
	}
	return textures;
}
} // namespace

TEST(TextureSlots, TheDefaultMemoryGives2045PageSlots)
{
	EXPECT_EQ(PageSlots({}), 2045U);
	EXPECT_EQ(PageSlots({.sharedMemory = true}), 2045U);
	EXPECT_EQ(Pool().SlotsOf(SizeClass::Page), 2045U);
	EXPECT_EQ(Pool().SlotsOf(SizeClass::Small), 16U);
	EXPECT_EQ(Pool().SlotsOf(SizeClass::Film), 3U);
	EXPECT_EQ(Pool().SlotsOf(SizeClass::FullPage), 0U);
}

TEST(TextureSlots, ThePageSlotsFollowTheMostMemory)
{
	EXPECT_EQ(PageSlots({.mostVideoBytes = 64 * k_MegaByte}), 509U);
	EXPECT_EQ(PageSlots({.mostVideoBytes = 32 * k_MegaByte}), 253U);
	EXPECT_EQ(PageSlots({.mostVideoBytes = 16 * k_MegaByte}), 125U);
	// The game always makes one page slot
	EXPECT_EQ(PageSlots({.mostVideoBytes = k_MegaByte / 4}), 1U);
	// With little memory the pages have 128 by 128 texels, and 6 full pages come before them
	EXPECT_EQ(PageSlots({.lowMemory = true}), 8164U);
	EXPECT_EQ(Pool({.lowMemory = true}).SlotsOf(SizeClass::FullPage), 6U);
	// A display mode change while a film plays makes the slots with the 8 film slots
	EXPECT_EQ(PageSlots({}, 8), 2040U);
}

TEST(TextureSlots, ATextureTakesAFreeSlotAndKeepsIt)
{
	Pool pool(SmallPool(2));
	auto now = 0ms;
	EXPECT_EQ(DrawAll(pool, {1, 2, 1, 2}, now), std::vector<TextureId> {});
	EXPECT_TRUE(pool.Holds(1));
	EXPECT_TRUE(pool.Holds(2));
	EXPECT_EQ(pool.FreeSlotsOf(SizeClass::Page), 0U);
}

TEST(TextureSlots, WhenTheSlotsAreFullTheEarliestDrawLoses)
{
	Pool pool(SmallPool(3));
	auto now = 0ms;
	EXPECT_EQ(DrawAll(pool, {1, 2, 3, 1}, now), std::vector<TextureId> {});
	EXPECT_EQ(DrawAll(pool, {4}, now), std::vector<TextureId> {2});
	EXPECT_FALSE(pool.Holds(2));
	EXPECT_EQ(DrawAll(pool, {2}, now), std::vector<TextureId> {3});
}

TEST(TextureSlots, OnEqualTimesTheSlotNearerToTheFrontLoses)
{
	Pool pool(SmallPool(2));
	EXPECT_FALSE(pool.Use(1, SizeClass::Page, 5ms, false).has_value());
	EXPECT_FALSE(pool.Use(2, SizeClass::Page, 5ms, false).has_value());
	EXPECT_EQ(pool.Use(3, SizeClass::Page, 6ms, false), TextureId {1});
}

TEST(TextureSlots, ALandBlockCountsAsDrawnTwoSecondsLater)
{
	Pool pool(SmallPool(2));
	EXPECT_FALSE(pool.Use(1, SizeClass::Page, 0ms, true).has_value());
	EXPECT_FALSE(pool.Use(2, SizeClass::Page, 1999ms, false).has_value());
	// The block counts as drawn at 2000 ms, after the other texture
	EXPECT_EQ(pool.Use(3, SizeClass::Page, 2500ms, false), TextureId {2});
	EXPECT_EQ(pool.Use(4, SizeClass::Page, 2600ms, false), TextureId {1});
	EXPECT_EQ(k_LandBlockLead, 2000ms);
}

TEST(TextureSlots, ATextureOfAnotherSizeTakesNoPageSlot)
{
	Pool pool(SmallPool(1));
	EXPECT_FALSE(pool.Use(1, SizeClass::Page, 0ms, false).has_value());
	EXPECT_FALSE(pool.Use(2, SizeClass::Small, 1ms, false).has_value());
	EXPECT_TRUE(pool.Holds(1));
	EXPECT_TRUE(pool.Holds(2));
	// No full pages without little memory, thus the texture gets no slot
	EXPECT_FALSE(pool.Use(3, SizeClass::FullPage, 2ms, false).has_value());
	EXPECT_FALSE(pool.Holds(3));
}

TEST(TextureSlots, ADeletedTextureFreesItsSlotAndNoTextureLoses)
{
	Pool pool(SmallPool(1));
	auto now = 0ms;
	EXPECT_EQ(DrawAll(pool, {1}, now), std::vector<TextureId> {});
	pool.Release(1);
	EXPECT_EQ(pool.FreeSlotsOf(SizeClass::Page), 1U);
	EXPECT_EQ(DrawAll(pool, {2}, now), std::vector<TextureId> {});
}

TEST(TextureSlots, ReleaseAllGivesEachOwner)
{
	Pool pool(SmallPool(4));
	auto now = 0ms;
	std::ignore = DrawAll(pool, {1, 2}, now);
	const auto lost = pool.ReleaseAll();
	EXPECT_EQ(lost, (std::vector<TextureId> {1, 2}));
	EXPECT_EQ(pool.SlotsOf(SizeClass::Page), 0U);
	pool.Build();
	EXPECT_EQ(pool.SlotsOf(SizeClass::Page), 4U);
	EXPECT_EQ(DrawAll(pool, {1, 2}, now), std::vector<TextureId> {});
}

TEST(TextureSlots, AFilmTakesFreePageSlotsFirst)
{
	Pool pool;
	auto now = 0ms;
	std::ignore = DrawAll(pool, Range(1, 100), now);
	EXPECT_EQ(pool.StartFilm(), std::vector<TextureId> {});
	EXPECT_EQ(pool.SlotsOf(SizeClass::Film), 8U);
	EXPECT_EQ(pool.SlotsOf(SizeClass::Page), 2040U);
	// A second film while the first plays asks for nothing
	EXPECT_EQ(pool.StartFilm(), std::vector<TextureId> {});
	EXPECT_EQ(pool.EndFilm(), std::vector<TextureId> {});
	EXPECT_EQ(pool.SlotsOf(SizeClass::Film), 3U);
	EXPECT_EQ(pool.SlotsOf(SizeClass::Page), 2045U);
	EXPECT_EQ(pool.FreeSlotsOf(SizeClass::Page), 1945U);
}

TEST(TextureSlots, AFilmOnFullSlotsReleasesEachSecondSlotFromTheFront)
{
	Pool pool(SmallPool(6));
	auto now = 0ms;
	// The textures take the slots in the order of the list
	std::ignore = DrawAll(pool, {1, 2, 3, 4, 5, 6}, now);
	// The film asks for 5 slots. It does not look at the times of the draws: the game steps over the slot after each
	// release, thus it releases the first, the third and the fifth.
	EXPECT_EQ(pool.StartFilm(), (std::vector<TextureId> {1, 3, 5}));
	EXPECT_EQ(pool.SlotsOf(SizeClass::Film), 8U);
	EXPECT_EQ(pool.SlotsOf(SizeClass::Page), 3U);
	EXPECT_TRUE(pool.Holds(2));
	EXPECT_TRUE(pool.Holds(4));
	EXPECT_TRUE(pool.Holds(6));
}

TEST(TextureSlots, AFilmOnSomeFreeSlotsReleasesTheFreeOnesFirst)
{
	Pool pool(SmallPool(7));
	auto now = 0ms;
	std::ignore = DrawAll(pool, {1, 2, 3, 4, 5}, now);
	// Two free slots, then three of the slots that textures hold
	EXPECT_EQ(pool.StartFilm(), (std::vector<TextureId> {1, 3, 5}));
	EXPECT_EQ(pool.SlotsOf(SizeClass::Page), 2U);
}

TEST(TextureSlots, TheGameTexturesAndTheLargestStoryLandFitTheDefaultSlots)
{
	// The counts of page textures that the game can hold, from the game's files:
	// - the blocks of the largest story land (Land 5);
	// - the skins of the models in the main model file, and their copies for little memory;
	// - the skins of the other model files, which include the creatures;
	// - the picture files;
	// - the coarse pages of the blocks, 16 blocks to a page.
	// Each land frees the textures of its blocks when the next land starts.
	constexpr TextureId k_Blocks = 188;
	constexpr TextureId k_MainModelSkins = 220;
	constexpr TextureId k_OtherModelSkins = 219;
	constexpr TextureId k_PictureFiles = 199;
	constexpr TextureId k_CoarsePages = (k_Blocks + 15) / 16;
	constexpr TextureId k_Others = k_MainModelSkins + k_OtherModelSkins + k_PictureFiles + k_CoarsePages;
	static_assert(k_Blocks + k_Others + 8 - 3 <= 2045, "a film must also find free slots");

	Pool pool;
	auto now = 0ms;
	const auto blocks = Range(0, k_Blocks);
	const auto others = Range(10000, k_Others);
	for (int frame = 0; frame < 3; ++frame)
	{
		EXPECT_EQ(DrawAll(pool, others, now), std::vector<TextureId> {});
		EXPECT_EQ(DrawAll(pool, blocks, now, true), std::vector<TextureId> {});
	}
	EXPECT_EQ(pool.StartFilm(), std::vector<TextureId> {});
	EXPECT_EQ(pool.EndFilm(), std::vector<TextureId> {});
	EXPECT_EQ(DrawAll(pool, blocks, now, true), std::vector<TextureId> {});
	EXPECT_EQ(pool.FreeSlotsOf(SizeClass::Page), 2045U - k_Blocks - k_Others);
}

TEST(TextureSlots, TheDefaultSlotsHold2045PagesAndNoMore)
{
	Pool pool;
	auto now = 0ms;
	EXPECT_EQ(DrawAll(pool, Range(0, 2045), now), std::vector<TextureId> {});
	EXPECT_EQ(DrawAll(pool, {5000}, now), std::vector<TextureId> {0});
	EXPECT_EQ(k_DefaultMostVideoBytes, 256 * k_MegaByte);
}

TEST(TextureSlots, ALostBlockPaintsAtItsNextDraw)
{
	WaitingPaints waiting;
	waiting.Lose(4);
	waiting.Lose(7);
	const std::array<TextureId, 2> first {1, 4};
	EXPECT_EQ(waiting.Drawn(first), std::vector<TextureId> {4});
	EXPECT_EQ(waiting.Drawn(first), std::vector<TextureId> {});
	const std::array<TextureId, 1> second {7};
	EXPECT_EQ(waiting.Drawn(second), std::vector<TextureId> {7});
	EXPECT_TRUE(waiting.Empty());
}
