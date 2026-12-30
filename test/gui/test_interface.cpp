/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The game's interface against a made up script and font: its texts, its font and the Escape menu

#include <cmath>
#include <cstring>

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <Gui/Controls.h>
#include <Gui/Dialog.h>
#include <Gui/GameFont.h>
#include <Gui/GameMenu.h>
#include <Gui/ListScrollRules.h>
#include <Gui/StatisticsBox.h>
#include <Gui/TextDatabase.h>
#include <SDL_keycode.h>
#include <gtest/gtest.h>

#include "FakeGameFont.h"

using namespace openblack::gui;

using namespace openblack::gui::test;

namespace
{
std::u16string ToString(const std::vector<std::u16string_view>& lines)
{
	std::u16string result;
	for (const auto& line : lines)
	{
		result += u"[";
		result += line;
		result += u"]";
	}
	return result;
}
} // namespace

TEST(TextDatabase, ReadsTheAddTextLines)
{
	TextDatabase texts;
	const auto added = texts.AddScript(Utf16Script(u"// A comment ADD_TEXT\r\n"
	                                               u"ADD_TEXT( 1, HELP_TEXT_NARRATOR_NONE, \"FIRST\", \"Continue Game\")\r\n"
	                                               u"ADD_TEXT(1,HELP_TEXT_NARRATOR_NONE,\"SECOND\",\"Line one\\nline two\")\r\n"
	                                               u"ADD_TEXT( 1, HELP_TEXT_NARRATOR_NONE, \"BROKEN\")\r\n"
	                                               u"MY_ADD_TEXT( 1, NONE, \"NOT\", \"read\")\r\n"));
	EXPECT_EQ(added, 2);
	EXPECT_EQ(texts.Get("FIRST"), u"Continue Game");
	EXPECT_EQ(texts.Get("SECOND"), u"Line one\nline two");
	EXPECT_TRUE(texts.Get("BROKEN").empty());
	EXPECT_TRUE(texts.Get("NOT").empty());
	EXPECT_TRUE(texts.Get("MISSING").empty());

	// A later script, with no byte order mark, replaces a text of the same name
	texts.AddScript(Utf16Script(u"ADD_TEXT(1, NONE, \"FIRST\", \"Patched\")", false));
	EXPECT_EQ(texts.Get("FIRST"), u"Patched");
	EXPECT_EQ(texts.GetCount(), 2);
}

TEST(TextDatabase, NumbersTheHelpTextsInTheirOrder)
{
	TextDatabase texts;
	texts.AddHelpScript(Utf16Script(u"ADD_TEXT( 0, HELP_TEXT_NARRATOR_NONE, \"NONE\", \"Invalid\")\r\n"
	                                u"ADD_TEXT( 1, HELP_TEXT_NARRATOR_MAN, \"FIRST\", \"Hello\")\r\n"
	                                u"ADD_TEXT( 1, HELP_TEXT_NARRATOR_MAN, \"SECOND\", \"Over a line\nbreak\")\r\n"
	                                u"ADD_TEXT( 1, HELP_TEXT_NARRATOR_MAN, \"THIRD\", \"Third\")\r\n"));
	texts.AddScript(Utf16Script(u"ADD_TEXT(1, NONE, \"PATCH\", \"Not numbered\")", false));
	const auto names = texts.GetHelpNames();
	ASSERT_EQ(names.size(), 4);
	EXPECT_EQ(names[0], "NONE");
	EXPECT_EQ(names[1], "FIRST");
	EXPECT_EQ(names[2], "SECOND");
	EXPECT_EQ(names[3], "THIRD");
	// A string whose closing quote is on the next line ends at the line break, which is not part of it, as two of the
	// game's info sign texts do
	EXPECT_EQ(texts.Get("SECOND"), u"Over a line");
	EXPECT_EQ(texts.Get("THIRD"), u"Third");
	EXPECT_EQ(texts.Get("PATCH"), u"Not numbered");
}

TEST(TextDatabase, KeepsTheHelpTextsNarratorsAndCodes)
{
	TextDatabase texts;
	texts.AddHelpScript(Utf16Script(u"SLONG    HELP_TEXT_NARRATOR_NONE\r\n"
	                                u"HELP_TEXT_NARRATOR_NONE =  0\r\n"
	                                u"HELP_TEXT_NARRATOR_EVIL_SPIRIT =  3\r\n"
	                                u"ADD_TEXT( 0, HELP_TEXT_NARRATOR_NONE, \"NONE\", \"Invalid\")\r\n"
	                                u"ADD_TEXT( 1, HELP_TEXT_NARRATOR_EVIL_SPIRIT, \"EVIL\", \"Click. $m2\")\r\n"
	                                u"ADD_TEXT( 0, 7, \"BREAK\", \"One\\nTwo\")\r\n"));
	ASSERT_EQ(texts.GetHelpTextCount(), 3);
	EXPECT_EQ(texts.GetHelpText(1).narrator, 3);
	EXPECT_TRUE(texts.GetHelpText(1).important);
	EXPECT_EQ(texts.GetHelpText(1).text, u"Click. $m2");
	EXPECT_EQ(texts.GetHelpText(2).narrator, 7);
	EXPECT_FALSE(texts.GetHelpText(2).important);
	// A backslash and n is a line feed once loaded, by number and by name alike
	EXPECT_EQ(texts.GetHelpText(2).text, u"One\nTwo");
	EXPECT_EQ(texts.Get("BREAK"), u"One\nTwo");
	// Past the last, the first
	EXPECT_EQ(texts.GetHelpText(3).text, u"Invalid");
	EXPECT_EQ(texts.GetHelpText(0).narrator, 0);
}

TEST(TextDatabase, ConvertsTheScriptsCodesAsTheGameLoadsThem)
{
	// Only a backslash and n is a line break; other backslashes stay, as the game's texts use them for slashes
	EXPECT_EQ(ConvertScriptText(u"Tip.\\nNext"), u"Tip.\nNext");
	EXPECT_EQ(ConvertScriptText(u"hand \\ cross \\destroyed"), u"hand \\ cross \\destroyed");
	EXPECT_EQ(ConvertScriptText(u"a\\Nb"), u"a\\Nb");
	// No carriage return comes from a backslash code
	EXPECT_EQ(ConvertScriptText(u"\\n\\n"), u"\n\n");
	// A tilde is the hidden blank, swallowing one space beside it
	const std::u16string hidden(1, k_HiddenBlank);
	EXPECT_EQ(ConvertScriptText(u"a~b"), u"a" + hidden + u"b");
	EXPECT_EQ(ConvertScriptText(u"a ~b"), u"a" + hidden + u"b");
	EXPECT_EQ(ConvertScriptText(u"a~ b"), u"a" + hidden + u"b");
	EXPECT_EQ(ConvertScriptText(u"a ~ b"), u"a" + hidden + u" b");
	// The display codes are left for the displays
	EXPECT_EQ(ConvertScriptText(u"Press $m26"), u"Press $m26");
}

TEST(TextDatabase, ConvertsBetweenUtf8AndUtf16)
{
	const std::u16string text = u"Bläck & Wh€te \U0001F600";
	EXPECT_EQ(ToUtf16(ToUtf8(text)), text);
	EXPECT_EQ(ToUtf8(u"Black & White"), "Black & White");
}

TEST(GameFont, DecodesTheGlyphsAtHalfSize)
{
	const auto font = LoadFont();
	EXPECT_EQ(font.GetName(), "Fake Sans");
	EXPECT_EQ(font.GetHeight(), 4);
	ASSERT_EQ(font.GetGlyphs().size(), 6);

	const auto coverage = [&font](char16_t c) {
		const auto* glyph = font.Find(c);
		std::vector<int> result;
		for (auto y = glyph->atlasMin.y; y < glyph->atlasMax.y; ++y)
		{
			for (auto x = glyph->atlasMin.x; x < glyph->atlasMax.x; ++x)
			{
				result.push_back(font.GetAtlas()[(static_cast<size_t>(y) * font.GetAtlasSize().x) + x]);
			}
		}
		return result;
	};
	// Each pixel of the atlas is how many of four of the glyph are set, kept in four bits as the game does: 0, 4, 8, 12
	// or 15 fifteenths
	EXPECT_EQ(coverage(u'A'), (std::vector<int> {255, 255}));
	EXPECT_EQ(coverage(u'B'), (std::vector<int> {136, 136}));
	EXPECT_EQ(coverage(u'?'), (std::vector<int> {136, 68}));
	EXPECT_EQ(coverage(u'W'), (std::vector<int> {255, 255, 255, 255}));
	EXPECT_TRUE(coverage(u' ').empty());
}

TEST(GameFont, KeepsTheGlyphsAtFullHeightForScaledUpText)
{
	const auto font = LoadFont();
	const auto bitmap = [&font](char16_t c) {
		const auto* glyph = font.Find(c);
		std::vector<std::string> rows;
		for (auto y = glyph->fullMin.y; y < glyph->fullMax.y; ++y)
		{
			std::string row;
			for (auto x = glyph->fullMin.x; x < glyph->fullMax.x; ++x)
			{
				const auto pixel = font.GetFullAtlas()[(static_cast<size_t>(y) * font.GetFullAtlasSize().x) + x];
				row.push_back(pixel == 0xFF ? '#' : (pixel == 0 ? '.' : '?'));
			}
			rows.push_back(row);
		}
		return rows;
	};
	// A pixel of the bitmap a pixel of the atlas, each set pixel opaque
	EXPECT_EQ(bitmap(u'B'), (std::vector<std::string> {"#.", ".#", "#.", ".#"}));
	EXPECT_EQ(bitmap(u'?'), (std::vector<std::string> {"##", "..", "#.", ".."}));
	EXPECT_EQ(bitmap(u'W'), (std::vector<std::string> {"####", "####", "####", "####"}));
	EXPECT_EQ(bitmap(u' '), (std::vector<std::string> {"", "", "", ""}));
	EXPECT_EQ(font.GetFullAtlasSize().x, 2048);
}

TEST(GameFont, FallsBackToTheQuestionMark)
{
	const auto font = LoadFont();
	EXPECT_EQ(font.Find(u'Z'), font.Find(u'?'));
	EXPECT_EQ(font.Find(u'A')->character, u'A');
}

TEST(GameFont, MeasuresInLinesOfASize)
{
	const auto font = LoadFont();
	// The pen moves left + ink + right, scaled from the font's height to the size
	EXPECT_FLOAT_EQ(font.GetWidth(u"A", 4.0f), 4.0f);
	EXPECT_FLOAT_EQ(font.GetWidth(u"AB", 8.0f), 12.0f);
	EXPECT_FLOAT_EQ(font.GetWidth(u"A A", 4.0f), 10.0f);
	// A line break is measured as a glyph too, '?' when the font has none
	EXPECT_FLOAT_EQ(font.GetWidth(u"A\nA", 4.0f), 8.0f + font.GetWidth(u"?", 4.0f));
	// The hidden blank takes no room
	EXPECT_FLOAT_EQ(font.GetWidth(u"A\xF8FE"
	                              u"A",
	                              4.0f),
	                8.0f);
}

TEST(GameFont, WrapsAtSpacesHyphensAndLineBreaks)
{
	const auto font = LoadFont();
	// At size 4: A and B 4 and 2 wide, a space 2, a hyphen 2, W 8
	EXPECT_EQ(ToString(font.Wrap(u"AA AA", 4.0f, 10.0f)), u"[AA][AA]");
	EXPECT_EQ(ToString(font.Wrap(u"AA AA", 4.0f, 18.0f)), u"[AA AA]");
	EXPECT_EQ(ToString(font.Wrap(u"AA-BB", 4.0f, 11.0f)), u"[AA-][BB]");
	EXPECT_EQ(ToString(font.Wrap(u"A\nB", 4.0f, 100.0f)), u"[A][B]");
	// Each of a CR LF ends a line
	EXPECT_EQ(ToString(font.Wrap(u"A\r\nB", 4.0f, 100.0f)), u"[A][][B]");
	// A word too long for a line breaks where it reaches the end
	EXPECT_EQ(ToString(font.Wrap(u"WWW", 4.0f, 17.0f)), u"[WW][W]");
}

TEST(GameFont, MeasuresWithTheFloatOfAnEightieth)
{
	// A font 80 rows high, as all the game's fonts are, with one glyph of no pixels that moves the pen by 4
	FakeFont fake {.height = 80, .glyphs = {}, .met = {}, .fnt = {}};
	fake.glyphs = {
	    {.character = u'?', .width = 0, .left = 1.0f, .ink = 2.0f, .right = 1.0f, .rows = std::vector<std::string>(80)}};
	fake.Build();
	const auto font = GameFont::Load(fake.met, fake.fnt);
	ASSERT_TRUE(font.has_value());
	// The sum of the advances times the size, then times the float of an eightieth. A division by 80 gives another
	// last bit for this size.
	const float size = 9.0f;
	const float sum = 4.0f;
	EXPECT_EQ(font->WidthUnit(), 0.0125f);
	EXPECT_EQ(font->GetWidth(u"?", size), (sum * size) * 0.0125f);
	EXPECT_NE(font->GetWidth(u"?", size), (sum * size) / 80.0f);
}

TEST(GameFont, TextUnder26PixelsReadsTheSmallGlyphs)
{
	using Level = GameFont::GlyphLevel;
	EXPECT_EQ(GameFont::ScreenGlyphLevel(25.9f, false), Level::Quarter);
	EXPECT_EQ(GameFont::ScreenGlyphLevel(26.0f, false), Level::Half);
	EXPECT_EQ(GameFont::ScreenGlyphLevel(10.0f, true), Level::Full);
}

TEST(GameFont, AScreenGlyphIsItsBitmapAndTwoUnitsWideFromTheClearColumnBeforeIt)
{
	const auto font = LoadFont();
	const auto* glyph = font.Find(u'A');
	// Eight pixels high on a font four high: two pixels a unit
	const auto placed = font.PlaceOnScreen(u'A', 10.0f, 1.0f, 8.0f, GameFont::GlyphLevel::Half);
	ASSERT_TRUE(placed.has_value());
	EXPECT_TRUE(placed->drawn);
	// The left bearing from the pen, then the width of the bitmap and two units
	EXPECT_FLOAT_EQ(placed->left, 13.0f);
	EXPECT_FLOAT_EQ(placed->right, 21.0f);
	// The pen moves on by the ink and the right bearing
	EXPECT_FLOAT_EQ(placed->pen, 9.0f);
	// From the middle of the clear column before the glyph and the middle of its first row, across half the width and
	// one texel, and down 39 rows
	EXPECT_EQ(placed->texelMin, glm::vec2(glyph->atlasMin.x - 0.5f, glyph->atlasMin.y + 0.5f));
	EXPECT_EQ(placed->texelMax, placed->texelMin + glm::vec2(2.0f, 39.0f));
}

TEST(GameFont, AScreenGlyphOfTheSmallLevelReadsHalfAsFarFromItsOwnClearColumn)
{
	const auto font = LoadFont();
	const auto* glyph = font.Find(u'A');
	const auto placed = font.PlaceOnScreen(u'A', 0.0f, 0.0f, 8.0f, GameFont::GlyphLevel::Quarter);
	ASSERT_TRUE(placed.has_value());
	EXPECT_FLOAT_EQ(placed->right - placed->left, 8.0f);
	EXPECT_EQ(placed->texelMin, glm::vec2(glyph->smallMin) + 0.5f);
	EXPECT_EQ(placed->texelMax, placed->texelMin + glm::vec2(1.0f, 19.5f));

	// The atlas holds the small glyph with a clear column first, its alpha in four bits
	const auto at = [&font](int x, int y) {
		return font.GetAtlas()[(static_cast<size_t>(y) * font.GetAtlasSize().x) + static_cast<size_t>(x)];
	};
	const auto& small = font.GetSmallGlyph(*glyph);
	EXPECT_EQ(at(glyph->smallMin.x, glyph->smallMin.y), 0);
	EXPECT_EQ(at(glyph->smallMin.x + 1, glyph->smallMin.y), small.At(1, 0) * 17);
	EXPECT_GT(small.At(1, 0), 0);
}

TEST(GameFont, AScreenGlyphAtFullHeightReadsTheSamePartAtTwiceTheTexels)
{
	const auto font = LoadFont();
	const auto* glyph = font.Find(u'W');
	const auto placed = font.PlaceOnScreen(u'W', 0.0f, 0.0f, 80.0f, GameFont::GlyphLevel::Full);
	ASSERT_TRUE(placed.has_value());
	EXPECT_EQ(placed->texelMin, glm::vec2(glyph->fullMin.x - 1.0f, glyph->fullMin.y + 1.0f));
	EXPECT_EQ(placed->texelMax, placed->texelMin + glm::vec2(6.0f, 78.0f));
}

TEST(GameFont, ASpaceOnTheScreenOnlyMovesThePenAndTheBlankAndLineBreaksDoNot)
{
	const auto font = LoadFont();
	const auto space = font.PlaceOnScreen(u' ', 5.0f, 1.0f, 8.0f, GameFont::GlyphLevel::Half);
	ASSERT_TRUE(space.has_value());
	EXPECT_FALSE(space->drawn);
	EXPECT_FLOAT_EQ(space->pen, 5.0f);
	for (const auto c : {u'\n', u'\r', u'\xF8FE'})
	{
		const auto placed = font.PlaceOnScreen(c, 5.0f, 1.0f, 8.0f, GameFont::GlyphLevel::Half);
		ASSERT_TRUE(placed.has_value());
		EXPECT_FALSE(placed->drawn);
		EXPECT_FLOAT_EQ(placed->pen, 1.0f);
	}
}

TEST(GameFont, RejectsFilesThatDontFit)
{
	auto fake = MakeFont();
	EXPECT_FALSE(GameFont::Load(std::span(fake.met).first(100), fake.fnt).has_value());
	EXPECT_FALSE(GameFont::Load(fake.met, std::span(fake.fnt).first(3)).has_value());
}

namespace
{
TextDatabase MenuTexts()
{
	std::u16string script;
	const std::vector<std::pair<std::u16string, std::u16string>> texts = {
	    {u"HELP_TEXT_DIALOG_WELCOME", u"Welcome %s"},
	    {u"HELP_TEXT_DIALOG_CONTINUEGAME", u"Continue"},
	    {u"HELP_TEXT_DIALOG_ADDITION_169", u"Skirmish"},
	    {u"HELP_TEXT_DIALOG_JOINGONLINE", u"Online"},
	    {u"HELP_TEXT_DIALOG_OPTIONS", u"Options"},
	    {u"HELP_TEXT_DIALOG_QUIT", u"Quit"},
	    {u"HELP_TEXT_DIALOG_ADDITION_88", u"Main"},
	    {u"HELP_TEXT_ROOM_WORLD_TITLE", u"World Room"},
	    {u"HELP_TEXT_PAUSE_STATS_151", u"Stats"},
	    {u"HELP_TEXT_DIALOG_PLAYERLIST", u"Players"},
	    {u"HELP_TEXT_FRONT_END_06", u"Advanced"},
	    {u"HELP_TEXT_DIALOG_CONTROLOPTIONS", u"Controls"},
	    {u"HELP_TEXT_DIALOG_QUIT_QUESTION", u"Sure?"},
	    {u"HELP_TEXT_DIALOG_AREYOUSUREQUIT", u"Quit game?"},
	    {u"HELP_TEXT_REQUESTER_BOXES_01", u"Yes."},
	    {u"HELP_TEXT_REQUESTER_BOXES_02", u"No."},
	    {u"HELP_TEXT_DIALOG_BACK", u"Back"},
	    {u"HELP_TEXT_DIALOG_DETAIL_00", u"Minimum"},
	    {u"HELP_TEXT_DIALOG_DETAIL_04", u"Maximum"},
	    {u"HELP_TEXT_ACTIONS_HELP", u"Help"},
	    {u"HELP_TEXT_ACTIONS_SELECT", u"Move"},
	    {u"HELP_TEXT_ACTIONS_LEFTMOUSEBUTTON", u"LMB"},
	    {u"HELP_TEXT_ACTIONS_ZOOMON", u"Zoom On"},
	    {u"HELP_TEXT_REQUESTER_BOXES_04", u"OK"},
	    {u"HELP_TEXT_FRONT_END_12", u"Restart"},
	    {u"HELP_TEXT_DIALOG_RESTART_WARNING", u"Restart?"},
	    {u"HELP_TEXT_DIALOG_RESTART", u"Restarting now."},
	    {u"HELP_TEXT_DIALOG_AERYOUSUREDELETE", u"Delete player %s?"},
	    {u"HELP_TEXT_DIALOG_ADDITION_20", u"New game?"},
	    {u"HELP_TEXT_SYMBOL_EXTRA_02", u"Next game."},
	    {u"HELP_TEXT_DIALOG_KEYREMINDER", u"Define a key for "},
	    {u"HELP_TEXT_DIALOG_VIDEOCHANGE", u"Next time."},
	    {u"HELP_TEXT_DIALOG_LOADDEFAULTS", u"Load Defaults"},
	    {u"HELP_TEXT_REQUESTER_BOXES_03", u"Cancel"},
	    {u"HELP_TEXT_ACTIONS_RIGHTMOUSEBUTTON", u"RMB "},
	    {u"HELP_TEXT_PAUSE_STATS_145", u"YES"},
	    {u"HELP_TEXT_PAUSE_STATS_144", u"NO"},
	};
	for (const auto& [name, text] : texts)
	{
		script.append(u"ADD_TEXT(1, N, \"").append(name).append(u"\", \"").append(text).append(u"\")\n");
	}
	TextDatabase database;
	database.AddScript(Utf16Script(script));
	return database;
}

using Action = GameMenu::Action;
using Page = GameMenu::Page;

/// Presses and lets go of the mouse button at a point
Action Click(GameMenu& menu, glm::ivec2 point)
{
	menu.MouseMove(point);
	menu.MouseDown(point);
	return menu.MouseUp(point);
}

glm::ivec2 ButtonCentre(size_t index)
{
	return GameMenu::GetButtonRect(index).Centre();
}

glm::ivec2 TabCentre(size_t index)
{
	return Dialog::GetTabRect(index).Centre();
}

struct MenuFixture
{
	TextDatabase texts = MenuTexts();
	GameFont font = LoadFont();
	GameMenu menu {texts, font, u"aaa", MenuSettings {}, {}};

	MenuFixture() { menu.Open(); }
};

// The arrows and squares are hit in their middle
constexpr glm::ivec2 k_Back {50, 550};
constexpr glm::ivec2 k_OptionsQuit {750, 550};
} // namespace

TEST(GameMenu, IsLaidOutAsTheOriginal)
{
	// The main menu's 440 by 70 buttons 80 apart, from 145 down
	EXPECT_EQ(GameMenu::GetButtonRect(0).min, glm::ivec2(180, 145));
	EXPECT_EQ(GameMenu::GetButtonRect(0).max, glm::ivec2(620, 215));
	EXPECT_EQ(GameMenu::GetButtonRect(4).min, glm::ivec2(180, 465));
	// The main menu's tabs: a fifth of the box's width each, along its top
	EXPECT_EQ(Dialog::GetTabRect(0).min, glm::ivec2(10, 10));
	EXPECT_EQ(Dialog::GetTabRect(0).max, glm::ivec2(166, 50));
	EXPECT_EQ(Dialog::GetTabRect(4).max, glm::ivec2(790, 50));
}

TEST(GameMenu, GreetsThePlayer)
{
	const MenuFixture f;
	EXPECT_EQ(f.menu.GetWelcome(), u"Welcome aaa");
	EXPECT_EQ(f.menu.GetButtonLabel(0), u"Continue");
	EXPECT_EQ(f.menu.GetButtonLabel(4), u"Quit");
	// The player's creature takes their name until they give it another
	EXPECT_EQ(f.menu.GetSettings().creatureName, u"aaa");
}

TEST(GameMenu, CreatureIsleNamesItselfInTheGreetingAndTheQuitBoxes)
{
	// In Creature Isle, the menu reads the texts of the edition that give the name of the game
	auto texts = MenuTexts();
	std::u16string script;
	const std::vector<std::pair<std::u16string, std::u16string>> isleTexts = {
	    {u"HELP_TEXT_DIALOG_CI_WELCOME", u"Isle welcome %s"},
	    {u"HELP_TEXT_CI_QUIT", u"Isle quit"},
	    {u"HELP_TEXT_QUIT_CI_FULL", u"Quit the isle"},
	    {u"HELP_TEXT_DIALOG_CI_QUIT_QUESTION", u"Quit the isle?"},
	};
	for (const auto& [name, text] : isleTexts)
	{
		script.append(u"ADD_TEXT(1, N, \"").append(name).append(u"\", \"").append(text).append(u"\")\n");
	}
	texts.AddScript(Utf16Script(script));
	texts.SetInterfaceNames(openblack::gui::interface_texts::NamesOf(openblack::edition::Edition::CreatureIsle));
	const auto font = LoadFont();
	GameMenu menu {texts, font, u"aaa", MenuSettings {}, {}};
	menu.Open();
	EXPECT_EQ(menu.GetWelcome(), u"Isle welcome aaa");
	EXPECT_EQ(menu.GetButtonLabel(4), u"Isle quit");
	Click(menu, ButtonCentre(4));
	ASSERT_TRUE(menu.IsAskingToQuit());
	EXPECT_EQ(menu.GetQuestionText(), u"Quit the isle?");
}

TEST(GameMenu, EachEditionHasTheNamesOfItsInterfaceTexts)
{
	using namespace openblack::gui::interface_texts;
	EXPECT_EQ(NamesOf(openblack::edition::Edition::Base), k_BaseNames);
	EXPECT_EQ(NamesOf(openblack::edition::Edition::CreatureIsle), k_IsleNames);
	// The base game shows the same text on the Quit button and on the Quit arrow of the Options page
	EXPECT_EQ(k_BaseNames.quitButton, k_BaseNames.optionsQuit);
	EXPECT_NE(k_IsleNames.quitButton, k_IsleNames.optionsQuit);
	// Creature Isle has no tab for the winning conditions, and it does not read their script
	EXPECT_FALSE(k_BaseNames.endBoxConditionsTab.empty());
	EXPECT_TRUE(k_IsleNames.endBoxConditionsTab.empty());
	const auto baseScripts = ScriptsOf(openblack::edition::Edition::Base);
	const auto isleScripts = ScriptsOf(openblack::edition::Edition::CreatureIsle);
	EXPECT_EQ(std::ranges::count(baseScripts, "InfoScriptMultiplayer2.txt"), 1);
	EXPECT_EQ(std::ranges::count(isleScripts, "InfoScriptMultiplayer2.txt"), 0);
	EXPECT_EQ(baseScripts.front(), isleScripts.front());
	// A text database that the load did not change gives the base names
	const TextDatabase texts;
	EXPECT_EQ(texts.GetInterfaceNames(), k_BaseNames);
}

TEST(GameMenu, FadesInAndOut)
{
	const auto texts = MenuTexts();
	const auto font = LoadFont();
	GameMenu menu(texts, font, u"aaa", MenuSettings {}, {});
	EXPECT_FALSE(menu.IsVisible());
	menu.Open();
	EXPECT_TRUE(menu.IsOpen());
	menu.Update(0.6f);
	menu.Close();
	EXPECT_FALSE(menu.IsOpen());
	EXPECT_TRUE(menu.IsVisible());
	menu.Update(0.1f);
	EXPECT_TRUE(menu.IsVisible());
	menu.Update(0.11f);
	EXPECT_FALSE(menu.IsVisible());
}

TEST(StatisticsBoxLayout, ABoxWithTabsIsFortyDeeperBelowTheMiddle)
{
	// 780 by 500: from 250 above the middle of the dialog space to 290 below it
	EXPECT_EQ(TabbedBox({780, 500}).min, glm::ivec2(10, 50));
	EXPECT_EQ(TabbedBox({780, 500}).max, glm::ivec2(790, 590));
	EXPECT_EQ(StatisticsBox::k_Box.min, Dialog::k_Box.min);
	EXPECT_EQ(StatisticsBox::k_Box.max, Dialog::k_Box.max);
}

TEST(StatisticsBoxLayout, EveryControlIsInsideTheBoxAndTheTabsOnItsTop)
{
	MenuFixture f;
	f.menu.OpenStatistics();
	ASSERT_EQ(f.menu.GetPage(), Page::Statistics);
	const auto box = StatisticsBox::k_Box;
	const auto controls = f.menu.GetNamedControls();
	ASSERT_FALSE(controls.empty());
	for (const auto& control : controls)
	{
		if (control.kind == "tab")
		{
			EXPECT_EQ(control.rect.max.y, box.min.y);
			EXPECT_GE(control.rect.min.x, box.min.x);
			EXPECT_LE(control.rect.max.x, box.max.x);
			continue;
		}
		EXPECT_GE(control.rect.min.x, box.min.x) << control.kind;
		EXPECT_GE(control.rect.min.y, box.min.y) << control.kind;
		EXPECT_LE(control.rect.max.x, box.max.x) << control.kind;
		EXPECT_LE(control.rect.max.y, box.max.y) << control.kind;
	}
}

TEST(GameMenu, ButtonsActWhenLetGoOverTheOneTheyWentDownOn)
{
	MenuFixture f;
	EXPECT_EQ(Click(f.menu, ButtonCentre(0)), Action::Continue);
	EXPECT_EQ(Click(f.menu, ButtonCentre(1)), Action::StartSkirmish);
	EXPECT_EQ(Click(f.menu, ButtonCentre(2)), Action::JoinOnline);
	// The Statistics tab opens the Game Statistics box over the menu, and its first tab returns to the menu
	EXPECT_EQ(Click(f.menu, TabCentre(1)), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Statistics);
	EXPECT_EQ(Click(f.menu, {75, 30}), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	// Tabs without a label take no clicks
	EXPECT_EQ(Click(f.menu, TabCentre(3)), Action::None);
	// Between the buttons
	EXPECT_EQ(Click(f.menu, {400, 220}), Action::None);

	// Let go over another button
	f.menu.MouseDown(ButtonCentre(0));
	f.menu.MouseMove(ButtonCentre(2));
	EXPECT_EQ(f.menu.MouseUp(ButtonCentre(2)), Action::None);

	// Closed, it takes no clicks
	f.menu.Close();
	EXPECT_EQ(Click(f.menu, ButtonCentre(0)), Action::None);
}

TEST(GameMenu, WhileTheLandGeneratorIsOnTheThirdButtonIsExitEditor)
{
	MenuFixture f;
	const auto hasButton = [&f](std::u16string_view name) {
		const auto controls = f.menu.GetNamedControls();
		return std::ranges::any_of(controls,
		                           [name](const auto& control) { return control.kind == "button" && control.name == name; });
	};
	f.menu.SetLandGenerator(true);
	EXPECT_TRUE(hasButton(u"Exit Editor"));
	EXPECT_EQ(Click(f.menu, ButtonCentre(2)), Action::ExitEditor);
	// The button shows in a skirmish too, at the place of Join Online Game
	f.menu.SetSkirmish(true);
	EXPECT_TRUE(hasButton(u"Exit Editor"));
	f.menu.SetSkirmish(false);
	f.menu.SetLandGenerator(false);
	EXPECT_FALSE(hasButton(u"Exit Editor"));
	EXPECT_EQ(Click(f.menu, ButtonCentre(2)), Action::JoinOnline);
}

TEST(GameMenu, AClickOnATabClosesAllTheBoxesBeforeItsPageShows)
{
	MenuFixture f;
	int closes = 0;
	f.menu.SetAllBoxesClosedHandler([&closes] { ++closes; });
	// The buttons and Back close only their own box
	Click(f.menu, ButtonCentre(3));
	EXPECT_EQ(f.menu.GetPage(), Page::Options);
	EXPECT_EQ(closes, 0);
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	EXPECT_EQ(closes, 0);
	// The Statistics tab closes all the boxes. The first tab of the statistics box closes only that box.
	Click(f.menu, TabCentre(1));
	EXPECT_EQ(f.menu.GetPage(), Page::Statistics);
	EXPECT_EQ(closes, 1);
	Click(f.menu, {75, 30});
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	EXPECT_EQ(closes, 1);
	// Each tab of the options closes all the boxes, also the Main Menu tab
	Click(f.menu, ButtonCentre(3));
	Click(f.menu, TabCentre(2));
	EXPECT_EQ(f.menu.GetPage(), Page::Players);
	EXPECT_EQ(closes, 2);
	Click(f.menu, TabCentre(0));
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	EXPECT_EQ(closes, 3);
	// The Main Menu tab of the main menu, which shows already, closes all the boxes and shows the main menu again
	Click(f.menu, TabCentre(0));
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	EXPECT_TRUE(f.menu.IsOpen());
	EXPECT_TRUE(f.menu.IsMainMenuActive());
	EXPECT_EQ(closes, 4);
	EXPECT_TRUE(f.menu.TakeMainMenuShownAgain());
	EXPECT_FALSE(f.menu.TakeMainMenuShownAgain());
	// A tab with no label takes no click
	Click(f.menu, TabCentre(3));
	EXPECT_EQ(closes, 4);
}

TEST(GameMenu, OptionsOpenTheOptionsTabs)
{
	MenuFixture f;
	EXPECT_EQ(Click(f.menu, ButtonCentre(3)), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Options);
	Click(f.menu, TabCentre(2));
	EXPECT_EQ(f.menu.GetPage(), Page::Players);
	Click(f.menu, TabCentre(3));
	EXPECT_EQ(f.menu.GetPage(), Page::Advanced);
	Click(f.menu, TabCentre(4));
	EXPECT_EQ(f.menu.GetPage(), Page::Controls);
	Click(f.menu, TabCentre(1));
	EXPECT_EQ(f.menu.GetPage(), Page::Options);
	// Back, or the Main Menu tab, goes back to the first page
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	Click(f.menu, ButtonCentre(3));
	Click(f.menu, TabCentre(0));
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	// Opening the menu again starts on the first page
	Click(f.menu, ButtonCentre(3));
	f.menu.Close();
	f.menu.Open();
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, QuittingAsksFirst)
{
	MenuFixture f;
	EXPECT_EQ(Click(f.menu, ButtonCentre(4)), Action::None);
	EXPECT_TRUE(f.menu.IsAskingToQuit());
	// The menu's buttons are behind the question
	EXPECT_EQ(Click(f.menu, ButtonCentre(0)), Action::None);

	// A question with a Yes and a No takes neither Escape nor Return
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_EQ(f.menu.KeyDown(SDLK_RETURN), Action::None);
	EXPECT_TRUE(f.menu.IsAskingToQuit());
	EXPECT_TRUE(f.menu.IsOpen());

	// No backs out, on the arrow or its label to its left
	EXPECT_EQ(Click(f.menu, {584, 354}), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	Click(f.menu, ButtonCentre(4));
	EXPECT_EQ(Click(f.menu, {560, 354}), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());

	// Yes quits, on its label to its right too
	Click(f.menu, ButtonCentre(4));
	EXPECT_EQ(Click(f.menu, {240, 354}), Action::Quit);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	Click(f.menu, ButtonCentre(4));
	EXPECT_EQ(Click(f.menu, {216, 354}), Action::Quit);

	// The options' Quit asks too
	Click(f.menu, ButtonCentre(3));
	EXPECT_EQ(Click(f.menu, k_OptionsQuit), Action::None);
	EXPECT_TRUE(f.menu.IsAskingToQuit());
	EXPECT_EQ(Click(f.menu, {216, 354}), Action::Quit);
}

TEST(GameMenu, EscapeBacksOut)
{
	MenuFixture f;
	Click(f.menu, ButtonCentre(3));
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	EXPECT_EQ(f.menu.Escape(), Action::Continue);
	f.menu.Close();
	EXPECT_EQ(f.menu.Escape(), Action::None);
}

TEST(GameMenu, ClicksOnEveryControlThatActs)
{
	MenuFixture f;
	EXPECT_FALSE(f.menu.TakeClicked());
	Click(f.menu, ButtonCentre(2));
	EXPECT_TRUE(f.menu.TakeClicked());
	EXPECT_FALSE(f.menu.TakeClicked());
	// Opening the question and answering it click too
	Click(f.menu, ButtonCentre(4));
	EXPECT_TRUE(f.menu.TakeClicked());
	Click(f.menu, {584, 354});
	EXPECT_TRUE(f.menu.TakeClicked());
	Click(f.menu, TabCentre(1));
	EXPECT_TRUE(f.menu.TakeClicked());
	// Missing, or letting go elsewhere, doesn't
	Click(f.menu, {400, 220});
	EXPECT_FALSE(f.menu.TakeClicked());
	f.menu.MouseDown(ButtonCentre(0));
	f.menu.MouseUp(ButtonCentre(2));
	EXPECT_FALSE(f.menu.TakeClicked());
	// Nor does Escape
	f.menu.Escape();
	EXPECT_FALSE(f.menu.TakeClicked());
}

TEST(GameMenu, SlidersStepOrFollowTheKnob)
{
	MenuFixture f;
	Click(f.menu, ButtonCentre(3));
	f.menu.TakeSettingsChanged();
	// The SFX slider is 300 by 30 at 250, 140: at full volume its knob is at its right end
	EXPECT_FLOAT_EQ(f.menu.GetSettings().sfxVolume, 1.0f);
	Click(f.menu, {300, 155});
	EXPECT_NEAR(f.menu.GetSettings().sfxVolume, 0.9f, 1e-5f);
	EXPECT_TRUE(f.menu.TakeSettingsChanged());

	// Dragging the knob, at 250 + 270 * 0.9 = 493, 27 pixels left takes a tenth off
	f.menu.MouseDown({500, 155});
	f.menu.MouseMove({473, 155});
	f.menu.Update(0.0f);
	f.menu.MouseUp({473, 155});
	EXPECT_NEAR(f.menu.GetSettings().sfxVolume, 0.8f, 1e-5f);

	// The music slider below
	Click(f.menu, {300, 215});
	EXPECT_NEAR(f.menu.GetSettings().musicVolume, 0.9f, 1e-5f);
}

TEST(GameMenu, SelectorsAndCheckBoxesChangeTheSettings)
{
	MenuFixture f;
	Click(f.menu, ButtonCentre(3));
	// The detail: the right arrow steps on and wraps round, the left steps back, the button steps on
	EXPECT_EQ(f.menu.GetSettings().detail, 4);
	Click(f.menu, {524, 365});
	EXPECT_EQ(f.menu.GetSettings().detail, 0);
	Click(f.menu, {276, 365});
	EXPECT_EQ(f.menu.GetSettings().detail, 4);
	Click(f.menu, {400, 365});
	EXPECT_EQ(f.menu.GetSettings().detail, 0);

	// AutoSave's square at 285, 450
	EXPECT_TRUE(f.menu.GetSettings().autoSave);
	Click(f.menu, {297, 462});
	EXPECT_FALSE(f.menu.GetSettings().autoSave);

	// Advanced: the left handed hand at 185, 450 and the help level. The changed detail is told first.
	Click(f.menu, TabCentre(3));
	Click(f.menu, {400, 354});
	Click(f.menu, {197, 462});
	EXPECT_TRUE(f.menu.GetSettings().leftHandedHand);
	EXPECT_EQ(f.menu.GetSettings().helpLevel, 3);
	Click(f.menu, {524, 165});
	EXPECT_EQ(f.menu.GetSettings().helpLevel, 4);
	EXPECT_TRUE(f.menu.TakeSettingsChanged());
}

TEST(GameMenu, TheOptionsShowThePlayersPushScrolling)
{
	// Deviation 228: the Push Scrolling box shows the player's value. The game shows the box clear at each start, so its
	// first click turns push scrolling on. Here the box shows that push scrolling is on, and the first click turns it off.
	const TextDatabase texts = MenuTexts();
	const GameFont font = LoadFont();
	GameMenu menu {texts, font, u"aaa", MenuSettings {.pushScrolling = true}, {}};
	menu.Open();
	Click(menu, ButtonCentre(3));
	// Push Scrolling's square at 485, 450
	Click(menu, {497, 462});
	EXPECT_FALSE(menu.GetSettings().pushScrolling);
	Click(menu, {497, 462});
	EXPECT_TRUE(menu.GetSettings().pushScrolling);
}

TEST(GameMenu, TheOptionsHaveACrashReportsBoxOnlyWhenTheGameCanSendReports)
{
	// Deviation 261: the Send Crash Reports box is set for a new profile, and a click turns the reports off and on.
	// Deviation 262: the three boxes are centred as on the Advanced page, at 185, 385 and 585.
	const TextDatabase texts = MenuTexts();
	const GameFont font = LoadFont();
	GameMenu menu {texts, font, u"aaa", MenuSettings {.crashReportsAvailable = true}, {}};
	menu.Open();
	Click(menu, ButtonCentre(3));
	EXPECT_TRUE(menu.GetSettings().crashReports);
	// The square at 585, 450
	Click(menu, {597, 462});
	EXPECT_FALSE(menu.GetSettings().crashReports);
	Click(menu, {597, 462});
	EXPECT_TRUE(menu.GetSettings().crashReports);
	// AutoSave at 185 and Push Scrolling at 385
	EXPECT_TRUE(menu.GetSettings().autoSave);
	Click(menu, {197, 462});
	EXPECT_FALSE(menu.GetSettings().autoSave);
	Click(menu, {397, 462});
	EXPECT_TRUE(menu.GetSettings().pushScrolling);

	// With no reports in the build or no DSN, the box does not show and a click there does nothing. The two vanilla
	// boxes stay at their vanilla places, 285 and 485.
	GameMenu without {texts, font, u"aaa", MenuSettings {}, {}};
	without.Open();
	Click(without, ButtonCentre(3));
	Click(without, {597, 462});
	EXPECT_TRUE(without.GetSettings().crashReports);
	Click(without, {497, 462});
	EXPECT_TRUE(without.GetSettings().pushScrolling);
}

TEST(GameMenu, InANetworkGameTheCreaturesNameCannotBeChanged)
{
	MenuFixture f;
	Click(f.menu, ButtonCentre(3));
	Click(f.menu, TabCentre(2));
	f.menu.SetNetworkGame(true);
	f.menu.TakeSettingsChanged();
	Click(f.menu, {400, 390});
	f.menu.TextInput(u"AB");
	EXPECT_NE(f.menu.GetSettings().creatureName, u"AB");
	EXPECT_FALSE(f.menu.TakeSettingsChanged());

	// Out of the network game the name can be typed again
	f.menu.SetNetworkGame(false);
	const auto before = f.menu.GetSettings().creatureName;
	f.menu.TextInput(u"AB");
	EXPECT_NE(f.menu.GetSettings().creatureName, before);
	EXPECT_TRUE(f.menu.TakeSettingsChanged());
}

TEST(GameMenu, PlayersNameTheirCreatureAndPickASymbol)
{
	MenuFixture f;
	Click(f.menu, ButtonCentre(3));
	Click(f.menu, TabCentre(2));

	// The creature's name box takes the focus and the keyboard; the first click into it selects the whole name, which
	// typing replaces
	Click(f.menu, {400, 390});
	f.menu.TextInput(u"AB");
	EXPECT_EQ(f.menu.GetSettings().creatureName, u"AB");
	f.menu.KeyDown(SDLK_BACKSPACE);
	EXPECT_EQ(f.menu.GetSettings().creatureName, u"A");

	// Holding the button down on the symbol brings up the others to pick from, once they are all the way up
	const SymbolPicture picture({.min = {368, 295}, .max = {432, 359}}, 15);
	const auto three = picture.GetRingRect(3).Centre();
	f.menu.MouseDown({400, 327});
	f.menu.MouseMove(three);
	f.menu.Update(0.1f);
	f.menu.MouseUp(three);
	EXPECT_EQ(f.menu.GetSettings().symbol, 15);
	f.menu.MouseDown({400, 327});
	f.menu.MouseMove(three);
	f.menu.Update(0.6f);
	f.menu.MouseUp(three);
	EXPECT_EQ(f.menu.GetSettings().symbol, 3);
}

namespace
{
/// A point on a row of the Players page's list
glm::ivec2 PlayerRow(const GameMenu& menu, size_t row)
{
	for (int y = 120; y < 280; ++y)
	{
		if (menu.GetPlayers().ItemAt(y) == row)
		{
			return {400, y};
		}
	}
	return {400, 0};
}

/// The menu on the Players page, Ann, Bob and Matt kept and Matt played
struct PlayersFixture: MenuFixture
{
	PlayersFixture()
	{
		menu.SetPlayers({u"Ann", u"Bob", u"Matt"}, 2);
		Click(menu, ButtonCentre(3));
		Click(menu, TabCentre(2));
	}
};

constexpr glm::ivec2 k_Yes {216, 354};
constexpr glm::ivec2 k_No {584, 354};
constexpr glm::ivec2 k_Ok {400, 354};
} // namespace

TEST(GameMenu, PlayersPickAProfileAndLeavingStartsTheGameAgain)
{
	PlayersFixture f;
	EXPECT_EQ(f.menu.GetPlayers().GetSelection(), 2u);
	EXPECT_EQ(f.menu.GetPlayersBackLabel(), u"Back");
	EXPECT_FALSE(f.menu.IsRestartPending());

	// Picking another plays as it at once; leaving the page then starts the game again
	EXPECT_EQ(Click(f.menu, PlayerRow(f.menu, 0)), Action::PickPlayer);
	EXPECT_EQ(f.menu.GetPickedPlayer(), 0u);
	EXPECT_TRUE(f.menu.IsRestartPending());
	EXPECT_EQ(f.menu.GetPlayersBackLabel(), u"Restart");
	// The one picked again is no change
	EXPECT_EQ(Click(f.menu, PlayerRow(f.menu, 0)), Action::None);

	// Escape can't leave the page
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Players);
	// Restart asks first; No stays
	EXPECT_EQ(Click(f.menu, k_Back), Action::None);
	EXPECT_EQ(f.menu.GetQuestionText(), u"Restart?");
	EXPECT_EQ(Click(f.menu, k_No), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Players);
	// So does another tab, but not the page's own
	Click(f.menu, TabCentre(2));
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	Click(f.menu, TabCentre(1));
	EXPECT_EQ(f.menu.GetQuestionText(), u"Restart?");
	EXPECT_EQ(Click(f.menu, k_Yes), Action::Restart);

	// Picking the one the game was started as again is Back once more
	EXPECT_EQ(Click(f.menu, PlayerRow(f.menu, 2)), Action::PickPlayer);
	EXPECT_FALSE(f.menu.IsRestartPending());
	EXPECT_EQ(f.menu.GetPlayersBackLabel(), u"Back");
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, PlayersAreDeletedAfterAskingByName)
{
	PlayersFixture f;
	// Deleting another than the one the game was started as plays the one it was started as
	Click(f.menu, PlayerRow(f.menu, 0));
	Click(f.menu, f.menu.GetPlayerButtonRect(1).Centre());
	EXPECT_EQ(f.menu.GetQuestionText(), u"Delete player Ann?");
	EXPECT_EQ(Click(f.menu, k_No), Action::None);
	Click(f.menu, f.menu.GetPlayerButtonRect(1).Centre());
	EXPECT_EQ(Click(f.menu, k_Yes), Action::DeletePlayer);
	EXPECT_EQ(f.menu.GetPlayerToDelete(), u"Ann");
	EXPECT_EQ(f.menu.GetPickedPlayer(), 1u);
	f.menu.SetPlayers({u"Bob", u"Matt"}, 1);
	EXPECT_FALSE(f.menu.IsRestartPending());

	// Deleting the one it was started as plays the first left, and leaving the page must start the game again
	Click(f.menu, f.menu.GetPlayerButtonRect(1).Centre());
	EXPECT_EQ(Click(f.menu, k_Yes), Action::DeletePlayer);
	EXPECT_EQ(f.menu.GetPlayerToDelete(), u"Matt");
	EXPECT_EQ(f.menu.GetPickedPlayer(), 0u);
	f.menu.SetPlayers({u"Bob"}, 0);
	EXPECT_TRUE(f.menu.IsRestartPending());
	EXPECT_EQ(f.menu.GetPlayersBackLabel(), u"Restart");
	// It tells the player, with an OK
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetQuestionText(), u"Restarting now.");
	EXPECT_EQ(Click(f.menu, k_Ok), Action::Restart);

	// Deleting the last leaves none to play
	Click(f.menu, f.menu.GetPlayerButtonRect(1).Centre());
	EXPECT_EQ(Click(f.menu, k_Yes), Action::DeletePlayer);
	EXPECT_FALSE(f.menu.GetPickedPlayer().has_value());
}

TEST(GameMenu, PlayersStartANewGameOrMakeAPlayerAfterAsking)
{
	PlayersFixture f;
	Click(f.menu, f.menu.GetPlayerButtonRect(3).Centre());
	EXPECT_EQ(f.menu.GetQuestionText(), u"New game?");
	EXPECT_EQ(Click(f.menu, k_Yes), Action::StartNewGame);
	EXPECT_EQ(Click(f.menu, f.menu.GetPlayerButtonRect(0).Centre()), Action::CreatePlayer);
	// A profile made is played: the game must start again
	f.menu.SetPlayers({u"Ann", u"Bob", u"Matt", u"Zed"}, 3);
	EXPECT_TRUE(f.menu.IsRestartPending());
}

TEST(GameMenu, InANetworkGameBackTellsOnceThatANewSymbolStartsInTheNextGame)
{
	PlayersFixture f;
	f.menu.SetNetworkGame(true);
	// The symbol picked from the ring of the others
	const SymbolPicture picture({.min = {368, 295}, .max = {432, 359}}, 0);
	const auto three = picture.GetRingRect(3).Centre();
	f.menu.MouseDown({400, 327});
	f.menu.MouseMove(three);
	f.menu.Update(0.6f);
	f.menu.MouseUp(three);
	ASSERT_EQ(f.menu.GetSettings().symbol, 3);

	// Back tells the player with an OK, and the page stays
	EXPECT_EQ(Click(f.menu, k_Back), Action::None);
	EXPECT_EQ(f.menu.GetQuestionText(), u"Next game.");
	EXPECT_EQ(Click(f.menu, k_Ok), Action::None);
	f.menu.Update(1.0f);
	EXPECT_EQ(f.menu.GetPage(), Page::Players);
	// The next Back leaves
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, OutOfANetworkGameBackLeavesAfterAChangeOfTheSymbol)
{
	PlayersFixture f;
	const SymbolPicture picture({.min = {368, 295}, .max = {432, 359}}, 0);
	const auto three = picture.GetRingRect(3).Centre();
	f.menu.MouseDown({400, 327});
	f.menu.MouseMove(three);
	f.menu.Update(0.6f);
	f.menu.MouseUp(three);
	ASSERT_EQ(f.menu.GetSettings().symbol, 3);
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, PlayersSquareButtonsSpreadOutWithEditTattooOrWithout)
{
	PlayersFixture f;
	// Without Edit Tattoo, three
	EXPECT_FALSE(f.menu.IsPlayerButtonVisible(2));
	EXPECT_EQ(f.menu.GetPlayerButtonRect(0).min, glm::ivec2(188, 450));
	EXPECT_EQ(f.menu.GetPlayerButtonRect(1).min, glm::ivec2(388, 450));
	EXPECT_EQ(f.menu.GetPlayerButtonRect(3).min, glm::ivec2(588, 450));
	EXPECT_EQ(f.menu.GetPlayerButtonRect(3).max, glm::ivec2(613, 475));
	// With it, four
	f.menu.SetTattooAvailable(true);
	EXPECT_TRUE(f.menu.IsPlayerButtonVisible(2));
	EXPECT_EQ(f.menu.GetPlayerButtonRect(0).min.x, 138);
	EXPECT_EQ(f.menu.GetPlayerButtonRect(1).min.x, 305);
	EXPECT_EQ(f.menu.GetPlayerButtonRect(2).min.x, 471);
	EXPECT_EQ(f.menu.GetPlayerButtonRect(3).min.x, 638);
	// Not while leaving the page starts the game again
	Click(f.menu, PlayerRow(f.menu, 0));
	EXPECT_FALSE(f.menu.IsPlayerButtonVisible(2));
	EXPECT_EQ(f.menu.GetPlayerButtonRect(0).min.x, 188);
}

TEST(GameMenu, PlayersEditsAreKeptAsThePageIsLeft)
{
	PlayersFixture f;
	EXPECT_FALSE(f.menu.TakePlayerEdits().has_value());
	Click(f.menu, {400, 390});
	f.menu.TextInput(u"Rex");
	EXPECT_FALSE(f.menu.TakePlayerEdits().has_value());
	f.menu.KeyDown(SDLK_RETURN);
	auto edits = f.menu.TakePlayerEdits();
	ASSERT_TRUE(edits.has_value());
	EXPECT_EQ(edits->creatureName, u"Rex");
	Click(f.menu, TabCentre(3));
	EXPECT_TRUE(f.menu.TakePlayerEdits().has_value());
	EXPECT_FALSE(f.menu.TakePlayerEdits().has_value());

	// Another profile shows its own creature's name, symbol and options
	openblack::player_profiles::Settings kept;
	kept.helpLevel = 0;
	f.menu.ShowPlayer(u"Spot", 7, kept);
	EXPECT_EQ(f.menu.GetSettings().creatureName, u"Spot");
	EXPECT_EQ(f.menu.GetSettings().symbol, 7);
	EXPECT_EQ(f.menu.GetSettings().helpLevel, 0);
}

TEST(GameMenu, OptionsAreKeptWithTheProfileAsTheyAre)
{
	MenuSettings settings;
	settings.toolTips = 0;
	settings.storyText = 2;
	settings.helpLevel = 1;
	settings.creatureHelp = false;
	settings.readSpeed = 0.75f;
	settings.textFromBottom = true;
	settings.leftHandedHand = true;
	settings.pushScrolling = true;
	settings.autoSave = false;
	const auto kept = ToProfileSettings(settings);
	MenuSettings back;
	TakeProfileSettings(back, kept);
	EXPECT_EQ(ToProfileSettings(back), kept);
	EXPECT_EQ(kept.helpLevel, 1);
	EXPECT_FALSE(kept.autoSave);
	EXPECT_TRUE(kept.leftHanded);
}

TEST(SymbolPicture, RingComesUpAndGoes)
{
	SymbolPicture picture({.min = {368, 295}, .max = {432, 359}}, 15);
	EXPECT_FLOAT_EQ(picture.GetRingOpening(), 0.0f);
	// The symbol picture's ring opens up over half a second, down over a second
	picture.MouseDown({400, 327});
	picture.Update(0.25f);
	EXPECT_GT(picture.GetRingOpening(), 0.0f);
	EXPECT_LT(picture.GetRingOpening(), 1.0f);
	picture.Update(0.3f);
	EXPECT_FLOAT_EQ(picture.GetRingOpening(), 1.0f);
	picture.CloseRing();
	EXPECT_FALSE(picture.IsRingOpen());
	picture.Update(0.5f);
	EXPECT_GT(picture.GetRingOpening(), 0.0f);
	picture.Update(0.6f);
	EXPECT_FLOAT_EQ(picture.GetRingOpening(), 0.0f);

	// Six symbols on the inner ring 56 out from the centre, the first at the top, ten on the outer 104 out, each 23 either way
	// of its centre (24 at an opacity of 255 over 256)
	EXPECT_EQ(picture.GetRingRect(0).Centre(), glm::ivec2(400, 327 - 56));
	EXPECT_EQ(picture.GetRingRect(0).Width(), 46);
	EXPECT_EQ(picture.GetRingRect(3).Centre(), glm::ivec2(400, 327 + 56));
	EXPECT_EQ(picture.GetRingRect(6).Centre(), glm::ivec2(400, 327 - 104));
}

namespace
{
std::vector<std::u16string> Names(const GameMenu& menu)
{
	std::vector<std::u16string> names;
	for (const auto& control : menu.GetNamedControls())
	{
		names.push_back(control.name);
	}
	return names;
}

/// Clicks the first control of that name in its middle, as tools press a control by name
Action Press(GameMenu& menu, std::u16string_view name)
{
	for (const auto& control : menu.GetNamedControls())
	{
		if (control.name == name)
		{
			return Click(menu, (control.rect.min + control.rect.max) / 2);
		}
	}
	ADD_FAILURE() << "no control of that name";
	return Action::None;
}

bool Has(const std::vector<std::u16string>& names, std::u16string_view name)
{
	return std::ranges::find(names, name) != names.end();
}
} // namespace

// Every page's controls that act have their names, so that tools press them by name as the player clicks them: the
// main page's buttons and tabs, the options' pages and tabs, and the question's answers while it is asked
TEST(GameMenu, EveryPagesControlsArePressedByName)
{
	MenuFixture f;
	const auto main = Names(f.menu);
	for (const auto* name : {u"Continue", u"Options", u"Quit", u"Main", u"Stats"})
	{
		EXPECT_TRUE(Has(main, name)) << ToUtf8(name);
	}
	EXPECT_EQ(Press(f.menu, u"Options"), Action::None);
	EXPECT_EQ(f.menu.GetPage(), Page::Options);
	const auto options = Names(f.menu);
	EXPECT_TRUE(Has(options, u"Players"));
	EXPECT_TRUE(Has(options, u"Back"));
	EXPECT_FALSE(Has(options, u"Continue"));
	for (const auto& control : f.menu.GetNamedControls())
	{
		EXPECT_FALSE(control.kind.empty());
	}

	Press(f.menu, u"Advanced");
	EXPECT_EQ(f.menu.GetPage(), Page::Advanced);
	Press(f.menu, u"Controls");
	EXPECT_EQ(f.menu.GetPage(), Page::Controls);
	Press(f.menu, u"Back");
	EXPECT_EQ(f.menu.GetPage(), Page::Main);

	// The question's answers, and nothing behind it
	Press(f.menu, u"Quit");
	ASSERT_TRUE(f.menu.IsAskingToQuit());
	const auto question = Names(f.menu);
	EXPECT_TRUE(Has(question, u"Yes."));
	EXPECT_TRUE(Has(question, u"No."));
	EXPECT_FALSE(Has(question, u"Continue"));
	EXPECT_EQ(Press(f.menu, u"No."), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	Press(f.menu, u"Quit");
	EXPECT_EQ(Press(f.menu, u"Yes."), Action::Quit);
}

// Inside the temple the options room shows the options on their own: going back from any of their pages, by Back,
// the World Room tab or Escape, closes them (and the room goes back to the main hall), and there is no Quit arrow
TEST(GameMenu, InsideTheTempleGoingBackClosesTheOptions)
{
	const auto openOn = [](GameMenu& menu, Page page) {
		menu.Open();
		menu.ShowPage(page);
	};
	for (const auto page : {Page::Options, Page::Players, Page::Advanced, Page::Controls})
	{
		MenuFixture f;
		f.menu.SetInsideTemple(true);

		openOn(f.menu, page);
		EXPECT_EQ(Click(f.menu, k_Back), Action::None);
		EXPECT_FALSE(f.menu.IsOpen());
		// Back clicks as any control does
		EXPECT_TRUE(f.menu.TakeClicked());

		openOn(f.menu, page);
		Click(f.menu, TabCentre(0));
		EXPECT_FALSE(f.menu.IsOpen());

		openOn(f.menu, page);
		EXPECT_EQ(f.menu.Escape(), Action::Continue);
	}

	MenuFixture f;
	f.menu.SetInsideTemple(true);
	openOn(f.menu, Page::Options);
	EXPECT_FALSE(Has(Names(f.menu), u"Quit"));
	EXPECT_EQ(Click(f.menu, k_OptionsQuit), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	EXPECT_TRUE(f.menu.IsOpen());
	// The other tabs still move between the pages
	Click(f.menu, TabCentre(3));
	EXPECT_EQ(f.menu.GetPage(), Page::Advanced);

	// Out of the temple again, the options go back to the main menu and have their Quit arrow
	f.menu.SetInsideTemple(false);
	Click(f.menu, TabCentre(1));
	EXPECT_TRUE(Has(Names(f.menu), u"Quit"));
	Click(f.menu, k_Back);
	EXPECT_TRUE(f.menu.IsOpen());
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, ListsTheControls)
{
	const MenuFixture f;
	const auto& items = f.menu.GetControls().GetItems();
	ASSERT_EQ(items.size(), 33);
	// A control's text: the action, its key and its mouse button after a gap for the mouse's picture
	EXPECT_EQ(items[0].text, u"Help : F1 ");
	EXPECT_FALSE(items[0].mouseCell.has_value());
	EXPECT_EQ(items[1].text, u"Move :       (LMB)");
	EXPECT_EQ(items[1].mouseCell, 9);
	EXPECT_TRUE(items[1].mouseMirrored);
	EXPECT_EQ(items[6].text, u"Zoom On : Ctrl ");
	EXPECT_EQ(items[6].mouseCell, 10);
	EXPECT_EQ(items[29].text, u" : Ctrl + S ");
}

TEST(GameMenu, ShowsTheControlsMiceInTheRowOfThePlayersMouse)
{
	MenuFixture f;
	// A two-button mouse: the first row of the mice picture
	f.menu.SetMouseRow(0);
	const auto& items = f.menu.GetControls().GetItems();
	EXPECT_EQ(items[1].mouseCell, 1);
	EXPECT_TRUE(items[1].mouseMirrored);
	EXPECT_EQ(items[6].mouseCell, 2);
	// A mouse with more buttons: the second row
	f.menu.SetMouseRow(1);
	EXPECT_EQ(f.menu.GetControls().GetItems()[1].mouseCell, 5);
}

namespace
{
/// The middle of a row of the Controls page, as the list shows it
glm::ivec2 ControlRow(const GameMenu& menu, size_t row)
{
	const auto& list = menu.GetControls();
	for (int y = list.rect.min.y; y < list.rect.max.y; ++y)
	{
		if (list.ItemAt(y) == row)
		{
			return {list.rect.Centre().x, y + 4};
		}
	}
	return {-1, -1};
}

/// Picks a row with a click, then double clicks it
void DoubleClickRow(GameMenu& menu, size_t row)
{
	const auto point = ControlRow(menu, row);
	Click(menu, point);
	menu.DoubleClick(point);
	menu.MouseDown(point);
	menu.MouseUp(point);
}

// The Cancel and the OK of a box: arrows at the left and at the right of its bottom
constexpr glm::ivec2 k_BoxCancel {216, 354};
constexpr glm::ivec2 k_BoxOk {584, 354};
} // namespace

TEST(GameMenu, ADoubleClickOnTheRowPickedAsksForItsKey)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	DoubleClickRow(f.menu, 0);
	ASSERT_TRUE(f.menu.IsCapturing());
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  Help:");

	// The box shows the key that a press gives, and OK binds it
	EXPECT_TRUE(f.menu.CaptureKey(SDL_SCANCODE_N, {}));
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  Help:\nN");
	Click(f.menu, k_BoxOk);
	f.menu.Update(0.0f);
	EXPECT_FALSE(f.menu.IsCapturing());
	EXPECT_TRUE(f.menu.TakeControlsChanged());
	const auto& bindings = f.menu.GetControlBindings();
	EXPECT_EQ(bindings.at(0).key, (openblack::input::KeyChord {.key = SDL_SCANCODE_N}));
	// Show Villager Names lost the N key
	EXPECT_FALSE(bindings.at(27).key.has_value());
	EXPECT_EQ(f.menu.GetControls().GetItems().at(0).text, u"Help : N ");
}

TEST(GameMenu, TheKeysThatTheGameKeepsAreIgnored)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	DoubleClickRow(f.menu, 0);
	ASSERT_TRUE(f.menu.IsCapturing());
	EXPECT_TRUE(f.menu.CaptureKey(SDL_SCANCODE_TAB, {}));
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  Help:");
	// Cancel keeps the binding
	Click(f.menu, k_BoxCancel);
	f.menu.Update(0.0f);
	EXPECT_FALSE(f.menu.IsCapturing());
	EXPECT_FALSE(f.menu.TakeControlsChanged());
	EXPECT_EQ(f.menu.GetControlBindings().at(0).key, (openblack::input::KeyChord {.key = SDL_SCANCODE_F1}));
}

TEST(GameMenu, ADoubleClickOnAnotherRowAsksNothing)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	// The first click picked row 1; the second click of the double click is on row 2
	Click(f.menu, ControlRow(f.menu, 1));
	f.menu.DoubleClick(ControlRow(f.menu, 2));
	EXPECT_FALSE(f.menu.IsCapturing());
	// Off the list, keys go to the page as before
	EXPECT_FALSE(f.menu.CaptureKey(SDL_SCANCODE_N, {}));
}

TEST(GameMenu, AMouseButtonHeldOffTheBoxsButtonsGivesTheMouseInput)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	DoubleClickRow(f.menu, 0);
	// Over the OK, the button held is the OK's click
	f.menu.PollCapture(true, false, false, k_BoxOk);
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  Help:");
	f.menu.PollCapture(false, true, false, {400, 250});
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  Help:\n     (RMB )");
	// A key after the mouse input takes its place
	f.menu.CaptureKey(SDL_SCANCODE_X, {.shift = false, .ctrl = true, .alt = false});
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  Help:\nCtrl + X");
	f.menu.PollCapture(true, false, false, {400, 250});
	Click(f.menu, k_BoxOk);
	f.menu.Update(0.0f);
	const auto& bindings = f.menu.GetControlBindings();
	EXPECT_EQ(bindings.at(0).mouse, openblack::input::MouseInput::LeftButton);
	EXPECT_EQ(bindings.at(0).key, (openblack::input::KeyChord {.key = SDL_SCANCODE_F1}));
	// Move lost the left button
	EXPECT_EQ(bindings.at(1).mouse, openblack::input::MouseInput::None);
}

TEST(GameMenu, AMouseInputGivenBeforeACancelStaysForTheNextBox)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	DoubleClickRow(f.menu, 0);
	f.menu.PollCapture(false, false, true, {400, 250});
	Click(f.menu, k_BoxCancel);
	f.menu.Update(0.0f);
	// The next box shows the middle button again with nothing pressed, and OK binds it
	DoubleClickRow(f.menu, 5);
	f.menu.PollCapture(false, false, false, {400, 250});
	EXPECT_EQ(f.menu.GetQuestionText(), u"Define a key for  :\n     ()");
	Click(f.menu, k_BoxOk);
	f.menu.Update(0.0f);
	EXPECT_EQ(f.menu.GetControlBindings().at(5).mouse, openblack::input::MouseInput::MiddleButton);
	EXPECT_EQ(f.menu.GetControlBindings().at(16).mouse, openblack::input::MouseInput::None);
}

TEST(GameMenu, OkWithNothingPressedUnbindsTheKey)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	DoubleClickRow(f.menu, 0);
	Click(f.menu, k_BoxOk);
	f.menu.Update(0.0f);
	EXPECT_FALSE(f.menu.GetControlBindings().at(0).key.has_value());
	EXPECT_EQ(f.menu.GetControls().GetItems().at(0).text, u"Help :  ");
}

TEST(GameMenu, LoadDefaultsAsksThenPutsEveryBindingBack)
{
	MenuFixture f;
	auto bindings = openblack::input::k_DefaultKeyBindings;
	bindings.at(0).key.reset();
	f.menu.SetControls(bindings);
	f.menu.ShowPage(Page::Controls);
	Click(f.menu, {400, 550});
	EXPECT_EQ(f.menu.GetQuestionText(), u"Load Defaults");
	Click(f.menu, k_BoxOk);
	f.menu.Update(0.0f);
	EXPECT_TRUE(f.menu.TakeControlsChanged());
	EXPECT_EQ(f.menu.GetControlBindings(), openblack::input::k_DefaultKeyBindings);
}

namespace
{
/// Counts each use of the things that the game gives the menu one time
struct CountedSources
{
	int statistics {0};
	int conditions {0};
	int closes {0};
	openblack::input::KeyBindingTable defaults = [] {
		auto table = openblack::input::k_DefaultKeyBindings;
		std::swap(table.at(0), table.at(1));
		return table;
	}();

	[[nodiscard]] GameMenu::Sources Make(bool soundInstalled)
	{
		return {
		    .statistics =
		        [this] {
			        ++statistics;
			        return std::pair {openblack::statistics::BoxFigures {}, openblack::PlayerNames::PLAYER_ONE};
		        },
		    .defaultControls = [this] { return defaults; },
		    .conditions =
		        [this] {
			        ++conditions;
			        return conditions_box::Figures {};
		        },
		    .allBoxesClosed = [this] { ++closes; },
		    .soundInstalled = soundInstalled,
		};
	}
};

/// Opens each box and presses each control that uses a source, and checks that each source answers one time
void ExpectTheMenuUsesEverySource(GameMenu& menu, CountedSources& counted, bool soundInstalled)
{
	counted.statistics = 0;
	counted.conditions = 0;
	counted.closes = 0;
	menu.Open();
	// The statistics tab closes all the boxes and then takes the figures
	Click(menu, TabCentre(1));
	EXPECT_EQ(menu.GetPage(), Page::Statistics);
	EXPECT_EQ(counted.statistics, 1);
	EXPECT_EQ(counted.closes, 1);
	// The box of the winning conditions opens only in a network game, which the game tells the menu as it opens
	menu.SetNetworkGame(true);
	menu.OpenConditions();
	EXPECT_EQ(counted.conditions, 1);
	menu.SetNetworkGame(false);
	// Load Defaults gives the defaults of the mouse of the player
	menu.SetControls(openblack::input::k_DefaultKeyBindings);
	menu.ShowPage(Page::Controls);
	Click(menu, {400, 550});
	Click(menu, k_BoxOk);
	menu.Update(0.0f);
	EXPECT_NE(counted.defaults, openblack::input::k_DefaultKeyBindings);
	EXPECT_EQ(menu.GetControlBindings(), counted.defaults);
	// The slider of the text speed shows only with no sound device. The volume slider takes a click only with one.
	EXPECT_EQ(menu.GetReadSpeedSlider().visible, !soundInstalled);
	menu.ShowPage(Page::Options);
	const float volume = menu.GetSettings().sfxVolume;
	Click(menu, {300, 155});
	EXPECT_EQ(menu.GetSettings().sfxVolume != volume, soundInstalled);
}
} // namespace

TEST(GameMenu, TheMenuOfAnotherProfileKeepsEverySource)
{
	const auto texts = MenuTexts();
	const auto font = LoadFont();
	for (const bool soundInstalled : {true, false})
	{
		CountedSources counted;
		auto menu = std::make_unique<GameMenu>(texts, font, u"aaa", MenuSettings {}, counted.Make(soundInstalled));
		ExpectTheMenuUsesEverySource(*menu, counted, soundInstalled);
		// The new player, then the skirmish, then the story again: each game makes the menu again
		for (const auto* name : {u"bbb", u"bbb", u"ccc"})
		{
			menu = menu->MakeForProfile(name, u"Rex", 3, {});
			ExpectTheMenuUsesEverySource(*menu, counted, soundInstalled);
		}
	}
}

TEST(GameMenu, TheMenuOfAnotherProfileKeepsASourceGivenAfterTheMenuWasMade)
{
	MenuFixture f;
	CountedSources counted;
	auto sources = counted.Make(false);
	f.menu.SetStatisticsSource(sources.statistics);
	f.menu.SetDefaultControlsSource(sources.defaultControls);
	f.menu.SetConditionsSource(sources.conditions);
	f.menu.SetAllBoxesClosedHandler(sources.allBoxesClosed);
	f.menu.SetSoundInstalled(false);
	const auto next = f.menu.MakeForProfile(u"bbb", u"Rex", 3, {});
	ExpectTheMenuUsesEverySource(*next, counted, false);
}

TEST(GameMenu, TheMenuOfAnotherProfileIsClosedAndShowsTheProfile)
{
	MenuFixture f;
	f.menu.SetInsideTemple(true);
	const auto next = f.menu.MakeForProfile(u"bbb", u"Rex", 3, openblack::player_profiles::Settings {.pushScrolling = true});
	EXPECT_FALSE(next->IsVisible());
	EXPECT_EQ(next->GetWelcome(), u"Welcome bbb");
	EXPECT_EQ(next->GetSettings().creatureName, u"Rex");
	EXPECT_EQ(next->GetSettings().symbol, 3);
	EXPECT_TRUE(next->GetSettings().pushScrolling);
	EXPECT_TRUE(next->IsInsideTemple());
}

TEST(GameMenu, BackFromTheControlsKeepsTheBindings)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	EXPECT_FALSE(f.menu.TakeControlsToKeep());
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
	EXPECT_TRUE(f.menu.TakeControlsToKeep());
}

TEST(GameMenu, AChangedDetailIsToldAsTheOptionsPageCloses)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Options);
	// Back with the detail as it was goes straight back
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);

	f.menu.ShowPage(Page::Options);
	// The detail's button steps the detail on
	Click(f.menu, {400, 365});
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetQuestionText(), u"Next time.");
	EXPECT_EQ(f.menu.GetPage(), Page::Options);
	// OK goes back, as Back does
	Click(f.menu, {400, 354});
	EXPECT_EQ(f.menu.GetPage(), Page::Main);

	// Told once for each change: the page shown again with the new detail goes straight back
	f.menu.ShowPage(Page::Options);
	Click(f.menu, k_Back);
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, AChangedDetailIsToldBeforeATabOrEscape)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Options);
	Click(f.menu, {400, 365});
	// The Players tab: told first, then OK picks the tab
	Click(f.menu, TabCentre(2));
	EXPECT_EQ(f.menu.GetQuestionText(), u"Next time.");
	Click(f.menu, {400, 354});
	EXPECT_EQ(f.menu.GetPage(), Page::Players);

	f.menu.ShowPage(Page::Options);
	Click(f.menu, {400, 365});
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_EQ(f.menu.GetQuestionText(), u"Next time.");
	Click(f.menu, {400, 354});
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, TheFirstLettersOfYesAndNoAnswerAQuestion)
{
	MenuFixture f;
	Click(f.menu, ButtonCentre(4));
	EXPECT_EQ(f.menu.TextInput(u"x"), Action::None);
	EXPECT_TRUE(f.menu.IsAskingToQuit());
	EXPECT_EQ(f.menu.TextInput(u"n"), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	Click(f.menu, ButtonCentre(4));
	EXPECT_EQ(f.menu.TextInput(u"y"), Action::Quit);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
}

TEST(GameMenu, ReturnAndEscapePressTheOkOfAMessage)
{
	MenuFixture f;
	// A changed detail is told as the page closes; Escape on the message presses its OK, which goes back
	Click(f.menu, ButtonCentre(3));
	Click(f.menu, {400, 365});
	EXPECT_EQ(f.menu.Escape(), Action::None);
	ASSERT_TRUE(f.menu.IsAskingToQuit());
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	EXPECT_EQ(f.menu.GetPage(), Page::Main);

	// Return presses it too
	Click(f.menu, ButtonCentre(3));
	Click(f.menu, {400, 365});
	f.menu.Escape();
	ASSERT_TRUE(f.menu.IsAskingToQuit());
	EXPECT_EQ(f.menu.KeyDown(SDLK_KP_ENTER), Action::None);
	EXPECT_FALSE(f.menu.IsAskingToQuit());
	EXPECT_EQ(f.menu.GetPage(), Page::Main);
}

TEST(GameMenu, EscapeLeavesTheFirstPageOpenWhileAControlHasTheFocus)
{
	MenuFixture f;
	f.menu.KeyDown(SDLK_TAB);
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_TRUE(f.menu.IsOpen());
	// A click on no control takes the focus away
	Click(f.menu, {20, 300});
	EXPECT_EQ(f.menu.Escape(), Action::Continue);
}

TEST(GameMenu, ReturnInTheKeyBoxBindsReturnAndEscapeCancels)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	DoubleClickRow(f.menu, 0);
	ASSERT_TRUE(f.menu.IsCapturing());
	// Escape presses Cancel: the binding stays
	EXPECT_EQ(f.menu.Escape(), Action::None);
	EXPECT_FALSE(f.menu.IsCapturing());
	EXPECT_FALSE(f.menu.TakeControlsChanged());
	// Return is taken as the key, then it presses OK
	DoubleClickRow(f.menu, 0);
	ASSERT_TRUE(f.menu.IsCapturing());
	EXPECT_TRUE(f.menu.CaptureKey(SDL_SCANCODE_RETURN, {}));
	f.menu.KeyDown(SDLK_RETURN);
	EXPECT_FALSE(f.menu.IsCapturing());
	EXPECT_TRUE(f.menu.TakeControlsChanged());
	EXPECT_EQ(f.menu.GetControlBindings().at(0).key, (openblack::input::KeyChord {.key = SDL_SCANCODE_RETURN}));
}

TEST(GameMenu, TheHelpTextSpeedSliderShowsOnlyWithoutSound)
{
	MenuFixture f;
	EXPECT_FALSE(f.menu.GetReadSpeedSlider().visible);
	f.menu.SetSoundInstalled(false);
	f.menu.ShowPage(Page::Advanced);
	EXPECT_TRUE(f.menu.GetReadSpeedSlider().visible);
	EXPECT_FLOAT_EQ(f.menu.GetReadSpeedSlider().GetValue(), 0.5f);
	// The slider follows a click and keeps the speed in the settings
	Click(f.menu, {540, 380});
	EXPECT_GT(f.menu.GetSettings().readSpeed, 0.5f);
	EXPECT_TRUE(f.menu.TakeSettingsChanged());
}

TEST(GameMenu, WithoutSoundTheOptionsPageHasNoSlidersAndItsVideoRowsGoToTheTop)
{
	MenuFixture f;
	f.menu.SetSoundInstalled(false);
	Click(f.menu, ButtonCentre(3));
	f.menu.TakeSettingsChanged();
	// The SFX slider at 250, 140 is not there
	Click(f.menu, {300, 155});
	EXPECT_FLOAT_EQ(f.menu.GetSettings().sfxVolume, 1.0f);
	EXPECT_FALSE(f.menu.TakeSettingsChanged());
	// The detail's button is at 300, 120 and its arrows a pixel above it
	EXPECT_EQ(f.menu.GetSettings().detail, 4);
	Click(f.menu, {400, 135});
	EXPECT_EQ(f.menu.GetSettings().detail, 0);
	Click(f.menu, {276, 135});
	EXPECT_EQ(f.menu.GetSettings().detail, 4);
	Click(f.menu, {400, 365});
	EXPECT_EQ(f.menu.GetSettings().detail, 4);

	// With sound again, the rows go back
	f.menu.SetSoundInstalled(true);
	Click(f.menu, {400, 365});
	EXPECT_EQ(f.menu.GetSettings().detail, 0);
	Click(f.menu, {300, 155});
	EXPECT_NEAR(f.menu.GetSettings().sfxVolume, 0.9f, 1e-5f);
}

TEST(ListControl, APressUnderTheLastItemRemovesTheSelectionAndADragPicksTheItemUnderThePointer)
{
	const auto font = LoadFont();
	List list(font, DialogRect {.min = {0, 0}, .max = {200, 200}}, 8, false, true);
	list.SetItems({List::Item {.text = u"AB"}, List::Item {.text = u"BA"}});
	const auto first = list.ItemAt(1);
	ASSERT_TRUE(first.has_value());
	list.MouseDown({10, 1});
	list.Drag({10, 1});
	EXPECT_EQ(list.GetSelection(), first);
	// Held down and moved under the last item, the list picks none
	list.Drag({10, 190});
	EXPECT_FALSE(list.GetSelection().has_value());
	list.Release({10, 190});
	list.MouseDown({10, 1});
	list.Release({10, 1});
	EXPECT_EQ(list.GetSelection(), first);
	list.MouseDown({10, 190});
	EXPECT_FALSE(list.GetSelection().has_value());
}

TEST(ListControl, TheScrollBarShowsOnlyWhileTheItemsDoNotFit)
{
	const auto font = LoadFont();
	// An item of one line is 14 high: 8 of text and 6 of gap. The items fit up to 8 less than the height of the box.
	constexpr int k_ItemHeight = 14;
	constexpr int k_Items = 5;
	List list(font, DialogRect {.min = {0, 0}, .max = {200, (k_Items * k_ItemHeight) + 8}}, 8, false, true);
	EXPECT_FALSE(list.ShowsScrollBar());
	list.SetItems(std::vector<List::Item>(k_Items, List::Item {.text = u"AB"}));
	EXPECT_EQ(list.GetContentHeight(), k_Items * k_ItemHeight);
	EXPECT_FALSE(list.ShowsScrollBar());
	// Without the bar, the box of the items goes to the right edge of the list, and a press there picks an item
	EXPECT_EQ(list.GetBoxRight(), 200);
	list.MouseDown({198, 1});
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {0});
	list.Release({198, 1});
	// One more item does not fit. The bar is 24 wide and 2 from the box of the items.
	list.SetItems(std::vector<List::Item>(k_Items + 1, List::Item {.text = u"AB"}));
	EXPECT_TRUE(list.ShowsScrollBar());
	EXPECT_EQ(list.GetBoxRight(), 200 - 2 - List::k_ScrollBarWidth);
	// The bar goes when the items fit again. It shows when the box is one unit less than the items need.
	list.SetItems({});
	EXPECT_FALSE(list.ShowsScrollBar());
	list.rect.max.y -= 1;
	list.SetItems(std::vector<List::Item>(k_Items, List::Item {.text = u"AB"}));
	EXPECT_TRUE(list.ShowsScrollBar());
}

TEST(ListControl, TheItemsUseTheWidthOfTheBarWhileTheBarIsHidden)
{
	const auto font = LoadFont();
	const std::u16string words = u"AB AB AB AB AB AB AB AB AB AB AB AB";
	// The width at which the words are just on one line: the box of the items is 8 less than the list
	const auto width = static_cast<int>(std::ceil(font.GetWidth(words, 8.0f))) + 8;
	List list(font, DialogRect {.min = {0, 0}, .max = {width, 50}}, 8, false, true);
	list.SetItems({List::Item {.text = words}});
	const auto oneLine = list.GetContentHeight();
	EXPECT_EQ(oneLine, 14);
	EXPECT_FALSE(list.ShowsScrollBar());
	// With the bar, the same words take more lines
	list.SetItems(std::vector<List::Item>(4, List::Item {.text = words}));
	EXPECT_TRUE(list.ShowsScrollBar());
	EXPECT_GT(list.GetContentHeight(), 4 * oneLine);
}

TEST(ListControl, AListCanAlwaysShowItsScrollBar)
{
	const auto font = LoadFont();
	List list(font, DialogRect {.min = {0, 0}, .max = {200, 200}}, 8, false, true);
	list.AlwaysShowScrollBar();
	EXPECT_TRUE(list.ShowsScrollBar());
	list.SetItems({List::Item {.text = u"AB"}});
	EXPECT_TRUE(list.ShowsScrollBar());
	EXPECT_EQ(list.GetBoxRight(), 200 - 2 - List::k_ScrollBarWidth);
}

TEST(ListControl, APressOnTheScrollBarHidesTheSelectionUntilTheButtonComesUp)
{
	const auto font = LoadFont();
	List list(font, DialogRect {.min = {0, 0}, .max = {200, 200}}, 8, false, true);
	list.SetItems(std::vector<List::Item>(14, List::Item {.text = u"AB"}));
	list.SetSelection(1);
	ASSERT_TRUE(list.ShowsScrollBar());
	// The bar takes a press right of its left edge
	const glm::ivec2 bar {list.GetBoxRight() + 3, 100};
	list.MouseDown(bar);
	list.Drag(bar);
	EXPECT_FALSE(list.GetSelection().has_value());
	list.Release(bar);
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {1});
	// A press on the left edge of the bar picks the item under the pointer, as a press in the box does
	list.MouseDown({list.GetBoxRight() + 2, 1});
	EXPECT_EQ(list.GetSelection(), list.ItemAt(1));
}

TEST(ListControl, ThePointerOffTheListBringsBackTheSelectionOfThePress)
{
	const auto font = LoadFont();
	List list(font, DialogRect {.min = {0, 0}, .max = {200, 200}}, 8, false, true);
	list.SetItems({List::Item {.text = u"AB"}, List::Item {.text = u"BA"}});
	list.SetSelection(1);
	list.MouseDown({10, 1});
	ASSERT_EQ(list.GetSelection(), std::optional<size_t> {0});
	list.PointerLeft();
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {1});
	// Back over the list, the drag picks the item under the pointer again
	list.PointerBack();
	list.Drag({10, 1});
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {0});
	list.Release({10, 1});
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {0});
}

TEST(ListControl, ThePointerOffTheListLetsGoOfTheBarAndKeepsNoSelection)
{
	const auto font = LoadFont();
	List list(font, DialogRect {.min = {0, 0}, .max = {200, 200}}, 8, false, true);
	list.SetItems(std::vector<List::Item>(14, List::Item {.text = u"AB"}));
	list.SetSelection(1);
	list.MouseDown({198, 100});
	ASSERT_FALSE(list.GetSelection().has_value());
	// A vanilla fault that openblack keeps: the selection does not come back
	list.PointerLeft();
	list.Release({250, 100});
	EXPECT_FALSE(list.GetSelection().has_value());
}

TEST(ListControl, TheDialogTellsThePressedControlWhenThePointerLeavesAndComesBack)
{
	const auto font = LoadFont();
	Dialog dialog;
	auto& list = dialog.Add<List>(font, DialogRect {.min = {0, 0}, .max = {200, 200}}, 8, false, true);
	list.SetItems({List::Item {.text = u"AB"}, List::Item {.text = u"BA"}});
	list.SetSelection(1);
	dialog.MouseDown({10, 1});
	ASSERT_EQ(list.GetSelection(), std::optional<size_t> {0});
	dialog.MouseMove({300, 1});
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {1});
	dialog.MouseMove({10, 1});
	list.Drag({10, 1});
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {0});
	// The button that comes up off the list does not tell of the pointer: the item of the last drag stays
	dialog.MouseUp({300, 1});
	EXPECT_EQ(list.GetSelection(), std::optional<size_t> {0});
}

TEST(ListScrollRules, TheBarFollowsTheItemsAsTheGameMeasuresThem)
{
	using namespace openblack::gui::list_scroll;
	// A box 150 high: the bar shows for items of more than 142, and the last item stops 8 above the bottom
	EXPECT_FALSE(NeedsBar(142, 150));
	EXPECT_TRUE(NeedsBar(143, 150));
	EXPECT_EQ(MostScroll(300, 150), 158);
	EXPECT_EQ(MostScroll(100, 150), 0);
	EXPECT_EQ(Held(-3, 300, 150), 0);
	EXPECT_EQ(Held(400, 300, 150), 158);
	// The drawn thumb: 3 in from the bar's ends, over the height less 6, and to the scroll and the height less 8
	const auto drawn = DrawnThumb(365, 150, 300, 50);
	EXPECT_EQ(drawn.top, 365 + 3 + 24);
	EXPECT_EQ(drawn.bottom, 365 + 3 + 92);
	// The thumb that a press hits is measured over the whole height with no insets
	const auto pressed = PressedThumb(365, 150, 300, 50);
	EXPECT_EQ(pressed.top, 365 + 25);
	EXPECT_EQ(pressed.bottom, 365 + 96);
	// The thumb moves the items by the items' height over the box's height for each unit of the pointer
	EXPECT_EQ(DraggedScroll(50, 30, 300, 150), 110);
	EXPECT_EQ(DraggedScroll(50, -40, 300, 150), 0);
	// A page is the width of the list less 20, from the scroll at the press
	EXPECT_EQ(PagedScroll(50, false, 100, 300, 150), 130);
	EXPECT_EQ(PagedScroll(130, true, 100, 300, 150), 50);
	EXPECT_EQ(PagedScroll(50, false, 720, 300, 150), 158);
	EXPECT_EQ(PagedScroll(50, true, 10, 300, 150), 50);
}

TEST(GameMenu, TheTabOfThePageThatShowsClosesAllTheBoxesAndShowsThePageAgain)
{
	MenuFixture f;
	int closes = 0;
	f.menu.SetAllBoxesClosedHandler([&closes] { ++closes; });
	Click(f.menu, ButtonCentre(3));
	ASSERT_EQ(f.menu.GetPage(), Page::Options);
	(void)f.menu.TakeMainMenuShownAgain();
	// Each page of the options: the main menu shows again under the page, and the page shows again from the start
	for (const auto [tab, page] :
	     {std::pair {1u, Page::Options}, std::pair {3u, Page::Advanced}, std::pair {4u, Page::Controls}})
	{
		f.menu.ShowPage(page);
		(void)f.menu.TakeControlsToKeep();
		const int before = closes;
		Click(f.menu, TabCentre(tab));
		EXPECT_EQ(f.menu.GetPage(), page);
		EXPECT_EQ(closes, before + 1);
		EXPECT_TRUE(f.menu.TakeMainMenuShownAgain());
		// The Controls page keeps the bindings as it closes
		EXPECT_EQ(f.menu.TakeControlsToKeep(), page == Page::Controls);
	}

	// After a change of the detail, the tab of the Options page does nothing, and the change stays untold
	f.menu.ShowPage(Page::Options);
	Click(f.menu, {400, 365});
	ASSERT_TRUE(f.menu.IsDetailUntold());
	Click(f.menu, TabCentre(1));
	EXPECT_EQ(closes, 3);
	EXPECT_TRUE(f.menu.GetQuestionText().empty());
	EXPECT_TRUE(f.menu.IsDetailUntold());
	EXPECT_FALSE(f.menu.TakeMainMenuShownAgain());

	// Inside the temple the tab shows the page again, with no main menu under it
	MenuFixture temple;
	temple.menu.SetInsideTemple(true);
	temple.menu.SetAllBoxesClosedHandler([&closes] { ++closes; });
	temple.menu.ShowPage(Page::Advanced);
	Click(temple.menu, TabCentre(3));
	EXPECT_EQ(temple.menu.GetPage(), Page::Advanced);
	EXPECT_EQ(closes, 4);
	EXPECT_FALSE(temple.menu.TakeMainMenuShownAgain());
}

TEST(GameMenu, TheTabOfThePlayersPageShowsItAgainOnlyWithNoRestartPending)
{
	PlayersFixture f;
	int closes = 0;
	f.menu.SetAllBoxesClosedHandler([&closes] { ++closes; });
	(void)f.menu.TakePlayerEdits();
	// The page closes, which keeps the edits, and shows again
	Click(f.menu, TabCentre(2));
	EXPECT_EQ(f.menu.GetPage(), Page::Players);
	EXPECT_EQ(closes, 1);
	EXPECT_TRUE(f.menu.TakePlayerEdits().has_value());

	// With a restart pending, the tab does nothing: no question, and the boxes stay
	EXPECT_EQ(Click(f.menu, PlayerRow(f.menu, 0)), Action::PickPlayer);
	ASSERT_TRUE(f.menu.IsRestartPending());
	Click(f.menu, TabCentre(2));
	EXPECT_EQ(closes, 1);
	EXPECT_TRUE(f.menu.GetQuestionText().empty());
	EXPECT_TRUE(f.menu.IsRestartPending());
	EXPECT_EQ(f.menu.GetPlayersBackLabel(), u"Restart");
	// Another tab asks first, and closes the boxes only when it acts
	Click(f.menu, TabCentre(3));
	EXPECT_EQ(f.menu.GetQuestionText(), u"Restart?");
	EXPECT_EQ(closes, 1);
}

TEST(GameMenu, TheControlsListKeepsItsSelectionEachTimeThePageShows)
{
	MenuFixture f;
	f.menu.ShowPage(Page::Controls);
	EXPECT_FALSE(f.menu.GetControls().GetSelection().has_value());
	Click(f.menu, ControlRow(f.menu, 3));
	EXPECT_EQ(f.menu.GetControls().GetSelection(), std::optional<size_t> {3});
	// Another page, then the Controls page again
	Click(f.menu, TabCentre(1));
	Click(f.menu, TabCentre(4));
	EXPECT_EQ(f.menu.GetControls().GetSelection(), std::optional<size_t> {3});
	// The tab of the Controls page shows it again, with the same selection
	Click(f.menu, TabCentre(4));
	EXPECT_EQ(f.menu.GetControls().GetSelection(), std::optional<size_t> {3});
}
