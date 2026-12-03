/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <gtest/gtest.h>

#include "Graphics/DrawCounts.h"
#include "Graphics/DrawEncoder.h"

using namespace openblack::graphics;

namespace
{
constexpr auto k_Main = static_cast<uint16_t>(RenderPass::Main);
constexpr auto k_Reflection = static_cast<uint16_t>(RenderPass::Reflection);
} // namespace

TEST(DrawCounts, ViewsAreSortedIntoKinds)
{
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::Sky)), DrawPassKind::Main);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::Land)), DrawPassKind::Main);
	EXPECT_EQ(PassKindOf(k_Main), DrawPassKind::Main);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::Translucent)), DrawPassKind::Main);
	EXPECT_EQ(PassKindOf(k_Reflection), DrawPassKind::Reflection);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::ReflectionTranslucent)), DrawPassKind::Reflection);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::LakeMirror3)), DrawPassKind::Lake);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::LakeUnder15)), DrawPassKind::Lake);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::ObjectShadow)), DrawPassKind::Shadow);
	EXPECT_EQ(PassKindOf(static_cast<uint16_t>(RenderPass::Interface)), DrawPassKind::Other);
	EXPECT_EQ(PassKindOf(60000), DrawPassKind::Other);
}

TEST(DrawCounts, TotalsAddUpByGroupAndByPass)
{
	DrawCounts counts;
	counts.Add(DrawGroup::Placed, DrawPassKind::Main, 5);
	counts.Add(DrawGroup::Placed, DrawPassKind::Reflection, 2);
	counts.Add(DrawGroup::Particles, DrawPassKind::Main);
	EXPECT_EQ(counts.Count(DrawGroup::Placed, DrawPassKind::Main), 5u);
	EXPECT_EQ(counts.OfGroup(DrawGroup::Placed), 7u);
	EXPECT_EQ(counts.OfPass(DrawPassKind::Main), 6u);
	EXPECT_EQ(counts.OfPass(DrawPassKind::Reflection), 2u);
	EXPECT_EQ(counts.Total(), 8u);
}

TEST(DrawCounts, FormatLeavesOutEmptyCounts)
{
	DrawCounts counts;
	EXPECT_EQ(counts.Format(), "; ");
	counts.Add(DrawGroup::Land, DrawPassKind::Main, 3);
	counts.Add(DrawGroup::Fading, DrawPassKind::Reflection, 4);
	EXPECT_EQ(counts.Format(), "land 3, fading 4; main 3, reflection 4");
}

TEST(DrawCounter, CountsByTheGroupAndTheViewAndStartsAgainOnTake)
{
	DrawCounter counter;
	counter.Add(DrawGroup::Posed, k_Main);
	counter.Add(DrawGroup::Posed, k_Main);
	counter.Add(DrawGroup::Sprites, k_Reflection);
	const auto taken = counter.Take();
	EXPECT_EQ(taken.Count(DrawGroup::Posed, DrawPassKind::Main), 2u);
	EXPECT_EQ(taken.Count(DrawGroup::Sprites, DrawPassKind::Reflection), 1u);
	EXPECT_EQ(taken.Total(), 3u);
	EXPECT_EQ(counter.Take().Total(), 0u);
}

TEST(DrawCounter, AnEncoderCountsInItsGroupOnlyWhileItHasACounter)
{
	DrawCounter counter;
	DrawEncoder encoder;
	encoder.Count(k_Main);
	EXPECT_EQ(counter.Take().Total(), 0u);
	encoder.counter = &counter;
	{
		const DrawGroupScope scope(encoder, DrawGroup::Effects);
		encoder.Count(k_Main);
		{
			const DrawGroupScope inner(encoder, DrawGroup::Particles);
			encoder.Count(k_Main);
		}
		encoder.Count(k_Main);
	}
	encoder.Count(k_Main);
	const auto taken = counter.Take();
	EXPECT_EQ(taken.Count(DrawGroup::Effects, DrawPassKind::Main), 2u);
	EXPECT_EQ(taken.Count(DrawGroup::Particles, DrawPassKind::Main), 1u);
	EXPECT_EQ(taken.Count(DrawGroup::Other, DrawPassKind::Main), 1u);
}
