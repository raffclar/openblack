/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <algorithm>
#include <array>
#include <string>

#include <gtest/gtest.h>

#include "FakeGameFont.h"
#include "Gui/TextDatabase.h"
#include "Gui/TextSpelling.h"

namespace spelling = openblack::gui::spelling;
using openblack::edition::Edition;

namespace
{
constexpr std::array<spelling::WordChange, 2> k_Changes {{
    {.from = u"center", .to = u"centre"},
    {.from = u"honor", .to = u"honour"},
}};

} // namespace

TEST(TextSpelling, TheBaseGameChangesNoWords)
{
	EXPECT_TRUE(spelling::WordChangesOf(Edition::Base).empty());
	EXPECT_EQ(spelling::WordChangesOf(Edition::CreatureIsle).data(), spelling::k_IsleBritishWords.data());
}

TEST(TextSpelling, TheListIsInLowerCaseWithNoWordTwice)
{
	for (const auto& change : spelling::k_IsleBritishWords)
	{
		for (const auto c : change.from)
		{
			EXPECT_FALSE(c >= u'A' && c <= u'Z');
		}
		EXPECT_EQ(std::ranges::count(spelling::k_IsleBritishWords, change.from, &spelling::WordChange::from), 1);
	}
}

TEST(TextSpelling, AWordKeepsItsLetterCase)
{
	EXPECT_EQ(spelling::ChangeWords(u"The center", k_Changes), u"The centre");
	EXPECT_EQ(spelling::ChangeWords(u"Center of it", k_Changes), u"Centre of it");
	EXPECT_EQ(spelling::ChangeWords(u"THE CENTER", k_Changes), u"THE CENTRE");
	EXPECT_EQ(spelling::ChangeWords(u"in your honor.", k_Changes), u"in your honour.");
}

TEST(TextSpelling, OnlyWholeWordsChange)
{
	EXPECT_EQ(spelling::ChangeWords(u"centered honorable", k_Changes), u"centered honorable");
	EXPECT_EQ(spelling::ChangeWords(u"the honor.\\ncenter $m2", k_Changes), u"the honour.\\ncentre $m2");
	EXPECT_EQ(spelling::ChangeWords(u"", k_Changes), u"");
}

TEST(TextSpelling, AnEmptyListChangesNothing)
{
	EXPECT_EQ(spelling::ChangeWords(u"The center", {}), u"The center");
}

TEST(TextSpelling, TheDatabaseChangesTheHelpTextsAndTheNamedTexts)
{
	openblack::gui::TextDatabase texts;
	ASSERT_EQ(texts.AddHelpScript(openblack::gui::test::Utf16Script(u"ADD_TEXT(1, 2, \"FIRST\", \"The center of honor\")\n")),
	          1u);
	texts.ChangeWords({});
	EXPECT_EQ(texts.GetHelpText(0).text, u"The center of honor");
	texts.ChangeWords(k_Changes);
	EXPECT_EQ(texts.GetHelpText(0).text, u"The centre of honour");
	EXPECT_EQ(texts.Get("FIRST"), u"The centre of honour");
}
