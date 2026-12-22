/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The help page of Creature Isle: when F2 shows it, its paragraphs, and what closes it

#include <string>
#include <vector>

#include <Gui/Controls.h>
#include <Gui/HelpPageBox.h>
#include <Gui/HelpPageRules.h>
#include <Gui/TextDatabase.h>
#include <SDL_keycode.h>
#include <gtest/gtest.h>

#include "FakeGameFont.h"

using namespace openblack;
using namespace openblack::gui;
using namespace openblack::gui::test;

namespace
{
/// Ten short paragraphs, or ten long ones that do not fit the box
TextDatabase Texts(edition::Edition edition, bool isLong = false)
{
	std::u16string script = u"ADD_TEXT(1, N, \"HELP_TEXT_REQUESTER_BOXES_04\", \"AW\")\n";
	for (int i = 1; i <= 10; ++i)
	{
		std::u16string number;
		for (const char digit : std::to_string(i * 10))
		{
			number.push_back(static_cast<char16_t>(digit));
		}
		std::u16string text(static_cast<size_t>(i), u'A');
		for (int word = 0; isLong && word < 60; ++word)
		{
			text.append(u" WWWW");
		}
		script.append(u"ADD_TEXT(1, N, \"HELP_TEXT_F2_SCREEN_").append(number).append(u"\", \"").append(text).append(u"\")\n");
	}
	TextDatabase database;
	database.AddScript(Utf16Script(script));
	database.SetInterfaceNames(interface_texts::NamesOf(edition));
	return database;
}

struct BoxFixture
{
	explicit BoxFixture(bool isLong = false)
	    : texts(Texts(edition::Edition::CreatureIsle, isLong))
	{
		box.Show();
		// The box is now fully in view
		box.Update(1.0f);
	}

	TextDatabase texts;
	GameFont font = LoadFont();
	HelpPageBox box {texts, font};
};
} // namespace

TEST(HelpPage, F2ShowsThePageOnlyInFreePlay)
{
	using help_page::MayShow;
	EXPECT_TRUE(MayShow({}));
	EXPECT_FALSE(MayShow({.skirmish = true}));
	EXPECT_FALSE(MayShow({.networkGame = true}));
	EXPECT_FALSE(MayShow({.inTemple = true}));
	EXPECT_FALSE(MayShow({.boxTakesKeys = true}));
	EXPECT_FALSE(MayShow({.scriptHoldsCinemaBars = true}));
}

TEST(HelpPage, TheBaseGameHasNoPage)
{
	const auto texts = Texts(edition::Edition::Base);
	const auto font = LoadFont();
	const HelpPageBox box {texts, font};
	EXPECT_FALSE(box.HasPage());
}

TEST(HelpPage, TheParagraphsAreInTheOrderOfTheTexts)
{
	const BoxFixture fixture;
	EXPECT_TRUE(fixture.box.HasPage());
	const auto& items = fixture.box.GetList().GetItems();
	ASSERT_EQ(items.size(), 10u);
	for (size_t i = 0; i < items.size(); ++i)
	{
		EXPECT_EQ(items[i].text, std::u16string(i + 1, u'A'));
	}
}

TEST(HelpPage, TheScrollBarShowsWhenTheParagraphsDoNotFit)
{
	const BoxFixture fixture {true};
	EXPECT_TRUE(fixture.box.GetList().ShowsScrollBar());
	EXPECT_GT(fixture.box.GetList().GetContentHeight(), HelpPageBox::k_List.max.y - HelpPageBox::k_List.min.y);
}

TEST(HelpPage, OkClosesTheBox)
{
	BoxFixture fixture;
	const auto ok = HelpPageBox::k_Ok.Centre();
	fixture.box.MouseMove(ok);
	fixture.box.MouseDown(ok);
	EXPECT_TRUE(fixture.box.MouseUp(ok));
	EXPECT_FALSE(fixture.box.IsActive());
	EXPECT_TRUE(fixture.box.IsVisible());
	fixture.box.Update(1.0f);
	EXPECT_FALSE(fixture.box.IsVisible());
}

TEST(HelpPage, ReturnAndEscapeCloseTheBox)
{
	BoxFixture fixture;
	fixture.box.KeyDown(SDLK_ESCAPE, KMOD_CTRL);
	EXPECT_TRUE(fixture.box.IsActive());
	fixture.box.KeyDown(SDLK_ESCAPE, KMOD_NONE);
	EXPECT_FALSE(fixture.box.IsActive());
	fixture.box.Show();
	EXPECT_TRUE(fixture.box.IsActive());
	fixture.box.KeyDown(SDLK_RETURN, KMOD_NONE);
	EXPECT_FALSE(fixture.box.IsActive());
}
