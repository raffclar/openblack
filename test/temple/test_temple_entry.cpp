/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <optional>

#include <gtest/gtest.h>

#include "3D/TempleRoom.h"
#include "Temple/TempleEntry.h"

using openblack::TempleRoom;
using openblack::temple::Entry;

TEST(TempleEntry, TheKeyBeforeTheDrawGoesInAfterThatFrame)
{
	Entry entry;
	entry.Ask(TempleRoom::SaveGame);
	entry.FrameStarts();
	EXPECT_EQ(entry.FrameEnds(), std::optional(TempleRoom::SaveGame));
	EXPECT_FALSE(entry.IsAsked());
	EXPECT_EQ(entry.FrameEnds(), std::nullopt);
}

TEST(TempleEntry, TheTapBesideTheDrawWaitsForTheNextFrame)
{
	Entry entry;
	entry.FrameStarts();
	entry.Ask(TempleRoom::Main);
	EXPECT_EQ(entry.FrameEnds(), std::nullopt);
	EXPECT_TRUE(entry.IsAsked());
	entry.FrameStarts();
	EXPECT_EQ(entry.FrameEnds(), std::optional(TempleRoom::Main));
}

TEST(TempleEntry, ANewLandForgetsTheEntry)
{
	Entry entry;
	EXPECT_FALSE(entry.Forget());
	entry.Ask(TempleRoom::Main);
	EXPECT_TRUE(entry.Forget());
	entry.FrameStarts();
	EXPECT_EQ(entry.FrameEnds(), std::nullopt);
}
