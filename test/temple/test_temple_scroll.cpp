/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// The temple's scrolls against a made up font: TempleRoom's text, as SeeIfAnyCuttingUpOfTheTextNeedsDoing breaks it
// into lines, and FormatTextureForScroll's texture of it

#include <cstring>

#include <algorithm>
#include <string>
#include <vector>

#include <3D/OrientedText.h>
#include <3D/TempleScroll.h>
#include <3D/TempleScrolls.h>
#include <3D/TempleSigns.h>
#include <Gui/GameFont.h>
#include <Gui/TextDatabase.h>
#include <Help/StoryHistory.h>
#include <gtest/gtest.h>

using namespace openblack;

namespace
{
template <typename T>
void Append(std::vector<uint8_t>& data, T value)
{
	const auto offset = data.size();
	data.resize(offset + sizeof(T));
	std::memcpy(data.data() + offset, &value, sizeof(T));
}

/// A font in the format of data/j0.met and data/j0.fnt, 80 pixels high as j0 is: a solid A 16 pixels wide, its
/// metrics as wide, and a space as wide again
gui::GameFont LoadFont()
{
	constexpr uint32_t k_Height = 80;
	std::vector<uint8_t> met;
	std::vector<uint8_t> fnt;
	Append(met, k_Height);
	met.resize(met.size() + 0x100, 0);
	Append(met, uint32_t {2});
	struct Glyph
	{
		char16_t character;
		uint16_t width;
	};
	for (const auto& glyph : {Glyph {u'A', 16}, Glyph {u' ', 0}})
	{
		const auto offset = static_cast<uint32_t>(fnt.size());
		// Every pixel set: no clear pixels, then all of them
		const uint32_t pixels = glyph.width * k_Height;
		fnt.push_back(0);
		if (pixels > 0)
		{
			fnt.push_back(0xFF);
			Append(fnt, static_cast<uint16_t>(pixels));
		}
		Append(met, static_cast<uint16_t>(glyph.character));
		Append(met, glyph.width);
		Append(met, uint32_t {0});
		Append(met, 0.0f);
		Append(met, 16.0f);
		Append(met, 0.0f);
		Append(met, offset);
		Append(met, static_cast<uint32_t>(fnt.size() - offset));
	}
	auto font = gui::GameFont::Load(met, fnt);
	EXPECT_TRUE(font.has_value());
	return std::move(*font);
}

/// Each row of the parchment its own red
std::vector<uint8_t> Parchment()
{
	std::vector<uint8_t> parchment(256 * 256 * 3);
	for (size_t y = 0; y < 256; ++y)
	{
		for (size_t x = 0; x < 256; ++x)
		{
			parchment[((y * 256) + x) * 3] = static_cast<uint8_t>(y);
			parchment[(((y * 256) + x) * 3) + 1] = 0x80;
			parchment[(((y * 256) + x) * 3) + 2] = 0x40;
		}
	}
	return parchment;
}

uint16_t ParchmentAt(uint32_t row)
{
	return static_cast<uint16_t>(0xF000 | ((row & 0xF0) << 4) | 0x80 | 0x4);
}
} // namespace

TEST(TempleScrollText, EachTextIsALineThenABlankLine)
{
	const auto font = LoadFont();
	TempleScrollText text(font);
	text.Add(u"AA A");
	text.AddNewLine();
	text.Add(u"A");
	text.End();
	EXPECT_EQ(text.GetText(), u"AA A<N><N><N>A<N><N><E>");
}

TEST(TempleScrollText, LongTextBreaksAtTheLastSpaceThatFits)
{
	const auto font = LoadFont();
	// An A is 16 units of 80 across: 2 texels at a size of 10, 3.5 stretched. 230 texels take 65 and a bit.
	std::u16string words;
	for (int i = 0; i < 20; ++i)
	{
		words += u"AAAA ";
	}
	TempleScrollText text(font);
	text.Add(words);
	const auto& result = text.GetText();
	size_t start = 0;
	size_t lines = 0;
	while (true)
	{
		const auto end = result.find(u"<N>", start);
		if (end == std::u16string::npos)
		{
			break;
		}
		const auto line = std::u16string_view {result}.substr(start, end - start);
		EXPECT_LT(font.GetWidth(line, 10.0f) * 1.75f, 230.0f) << lines;
		if (!line.empty())
		{
			EXPECT_NE(line.front(), u' ');
		}
		start = end + 3;
		++lines;
	}
	// Two lines of words and the blank line after them
	EXPECT_EQ(lines, 3);
	EXPECT_EQ(result.substr(0, result.find(u"<N>")).size() % 5, 4);
}

TEST(TempleScrollText, WordsItCantShowAreHidden)
{
	const auto font = LoadFont();
	TempleScrollText text(font);
	text.Add(u"A $x A");
	EXPECT_EQ(text.GetText(), u"A \xF8FE\xF8FE A<N><N>");
}

TEST(TempleScrollText, AGestureEndsTheTextAndGoesOnALineOfItsOwn)
{
	const auto font = LoadFont();
	TempleScrollText text(font);
	text.Add(u"A $g3 A");
	const std::u16string gesture {TempleScrollText::k_Gesture, static_cast<char16_t>(TempleScrollText::k_Hidden + 3)};
	EXPECT_EQ(text.GetText(), u"A <N>" + gesture + u"<N><N><N>");
}

TEST(TempleScrollText, AControlEndsTheTextWithItsKeyAndMouseInput)
{
	const auto font = LoadFont();
	TempleScrollText text(font);
	text.SetControlWords({u"()", TempleScrollText::ControlWords(u"Ctrl + S", u"Left Mouse Button")});
	text.Add(u"Save $m1 now");
	const std::u16string control {TempleScrollText::k_Control, static_cast<char16_t>(TempleScrollText::k_Hidden + 1)};
	EXPECT_EQ(text.GetText(), u"Save (Ctrl + S Left Mouse Button)<N>" + control + u"<N><N><N>");
}

TEST(TempleScrollText, AControlOutsideTheGamesControlsHasNoWords)
{
	const auto font = LoadFont();
	TempleScrollText text(font);
	text.SetControlWords({u"()"});
	text.Add(u"A $m40 A");
	const std::u16string control {TempleScrollText::k_Control, static_cast<char16_t>(TempleScrollText::k_Hidden + 40)};
	EXPECT_EQ(text.GetText(), u"A <N>" + control + u"<N><N><N>");
}

TEST(TempleScrollText, AControlsWordsAreItsKeyAndMouseInputInBrackets)
{
	EXPECT_EQ(TempleScrollText::ControlWords(u"F5", u""), u"(F5)");
	EXPECT_EQ(TempleScrollText::ControlWords(u"", u"Right Mouse Button"), u"(Right Mouse Button)");
	EXPECT_EQ(TempleScrollText::ControlWords(u"Shift + A", u"Wheel Up"), u"(Shift + A Wheel Up)");
	EXPECT_EQ(TempleScrollText::ControlWords(u"", u""), u"()");
}

TEST(TempleScrollText, ValuesTakeThePlaceOfTheirMarks)
{
	EXPECT_EQ(TempleScrollText::WithNumber(u"Deaths: $I", 179), u"Deaths: 179");
	EXPECT_EQ(TempleScrollText::WithNumber(u"Health: $I%", -5), u"Health: -5%");
	EXPECT_EQ(TempleScrollText::WithString(u"I'm $s greedy.", u"slightly"), u"I'm slightly greedy.");
}

TEST(TempleScrollTexture, ClampsToTheText)
{
	EXPECT_EQ(TempleScrollTexture::ClampPosition(-4, 500), 0);
	EXPECT_EQ(TempleScrollTexture::ClampPosition(100, 500), 100);
	// 24 lines of 10 texels show at once
	EXPECT_EQ(TempleScrollTexture::ClampPosition(400, 500), 260);
	EXPECT_EQ(TempleScrollTexture::ClampPosition(50, 100), 0);
}

TEST(TempleScrollTexture, TheParchmentRollsWithThePosition)
{
	const auto font = LoadFont();
	std::vector<uint16_t> texels(256 * 256);
	EXPECT_EQ(TempleScrollTexture::Draw(texels, Parchment(), u"<E>", 0, font), 0);
	EXPECT_EQ(texels[0], ParchmentAt(0));
	EXPECT_EQ(texels[255 * 256], ParchmentAt(255));

	TempleScrollTexture::Draw(texels, Parchment(), u"<E>", 0x123, font);
	EXPECT_EQ(texels[0], ParchmentAt(0x23));
	EXPECT_EQ(texels[(0xFF - 0x23 + 1) * 256], ParchmentAt(0));
}

TEST(TempleScrollTexture, LinesAreCentredInYellowOverTheirShadows)
{
	const auto font = LoadFont();
	std::vector<uint16_t> texels(256 * 256);
	// The text is its lines' height: two lines here
	EXPECT_EQ(TempleScrollTexture::Draw(texels, Parchment(), u"A<N><N><E>", 0, font), 20);
	// The A is 3.5 texels across from 126.25: texels 126 to 128, 10 high. Where it covers the texel wholly, the
	// texel is the yellow's ramp at full coverage.
	EXPECT_EQ(texels[(5 * 256) + 127], 0xFEE0);
	// Its shadow shows below it
	EXPECT_EQ(texels[(10 * 256) + 128] & 0x0FFF, 0x0000);
	// Away from it the parchment is untouched
	EXPECT_EQ(texels[(5 * 256) + 100], ParchmentAt(5));
}

TEST(TempleScrollTexture, LinesBeforeThePositionArePassedOver)
{
	const auto font = LoadFont();
	std::vector<uint16_t> texels(256 * 256);
	// Turned on by a line and 5 texels, the second line is drawn 5 texels above the top
	EXPECT_EQ(TempleScrollTexture::Draw(texels, Parchment(), u"<N>A<N><E>", 15, font), 20);
	EXPECT_EQ(texels[(2 * 256) + 127], 0xFEE0);
	EXPECT_EQ(texels[(6 * 256) + 127] & 0x0FFF, ParchmentAt(6 + 15) & 0x0FFF);
}

TEST(TempleScrollTexture, ALineTooLongForItsBufferEndsTheText)
{
	const auto font = LoadFont();
	std::vector<uint16_t> texels(256 * 256);
	const std::u16string longLine(64, u' ');
	EXPECT_EQ(TempleScrollTexture::Draw(texels, Parchment(), u"A<N>" + longLine + u"<N>A<N><E>", 0, font), 10);
}

TEST(OrientedText, StandsOffThePageAlongTheAxisLeft)
{
	// The scrolls run along z and down y, off x; the main room's signs along y and down z, off x; the creature room's
	// along x and down z, off y
	EXPECT_EQ(OrientedTextDepthAxis(2, 1), 0);
	EXPECT_EQ(OrientedTextDepthAxis(1, 2), 0);
	EXPECT_EQ(OrientedTextDepthAxis(0, 2), 1);
}

TEST(OrientedText, EachGlyphIsAQuadDownItsLetters)
{
	const auto font = LoadFont();
	std::vector<OrientedTextVertex> vertices;
	// Two As and a space, 10 high: an A starts where the pen is, 16 units and one of 80 across, its height down
	AppendOrientedText(vertices, font, TextFrame {}, 0, 1, u"A A", glm::vec3(1.0f, 2.0f, 3.0f), 10.0f, 1.0f,
	                   {255, 255, 0, 255});
	ASSERT_EQ(vertices.size(), 12);
	EXPECT_FLOAT_EQ(vertices[0].position.x, 1.0f);
	EXPECT_FLOAT_EQ(vertices[0].position.y, 2.0f);
	EXPECT_FLOAT_EQ(vertices[0].position.z, 3.0f);
	EXPECT_FLOAT_EQ(vertices[1].position.y, 12.0f);
	EXPECT_FLOAT_EQ(vertices[2].position.x, 1.0f + (17.0f * 10.0f / 80.0f));
	// The second A comes after the first's 16 units and the space's 16
	EXPECT_FLOAT_EQ(vertices[6].position.x, 1.0f + (32.0f * 10.0f / 80.0f));
	EXPECT_EQ(vertices[0].colour, 0xFF00FFFFu);
}

TEST(OrientedText, AGlyphIsReadFromBeforeItsFirstColumnToTheMiddleOfItsLast)
{
	gui::GameFont::Glyph glyph {};
	glyph.width = 40;
	glyph.atlasMin = {100, 60};
	glyph.atlasMax = {120, 100};
	const auto texels = OrientedGlyphTexels(glyph);
	// One and a half texels left of the first column, then half the width of 40 and one texel more
	EXPECT_EQ(texels.min.x, 98.5f);
	EXPECT_EQ(texels.max.x, 119.5f);
	// From the middle of the first row to the middle of the last of 40 rows
	EXPECT_EQ(texels.min.y, 60.5f);
	EXPECT_EQ(texels.max.y, 99.5f);
}

TEST(TempleSigns, TheMainRoomLightsTheSignOfTheDoorUnderTheCursor)
{
	EXPECT_EQ(TempleSigns::MainRoomSignOfDoor(std::nullopt), std::nullopt);
	EXPECT_EQ(TempleSigns::MainRoomSignOfDoor(0), 0);
	EXPECT_EQ(TempleSigns::MainRoomSignOfDoor(5), 5);
	// The challenge room's door, past the wall of scrolls
	EXPECT_EQ(TempleSigns::MainRoomSignOfDoor(7), 6);
}

TEST(TempleScrollTexture, ATykeMarkTakesALineAndMakesTheLinesAfterItWhite)
{
	const auto font = LoadFont();
	struct Line
	{
		std::u16string words;
		float y;
		TempleScrollTexture::Ink ink;
	};
	std::vector<Line> lines;
	const auto height =
	    TempleScrollTexture::LayOut(u"A<N><TYKETEXTCOLOUR><N>B<N><E>", 0, font,
	                                [&lines](std::u16string_view words, float, float y, TempleScrollTexture::Ink ink) {
		                                lines.push_back({std::u16string(words), y, ink});
	                                });
	// The mark shows nothing, but it takes the place of a line
	EXPECT_EQ(height, 30);
	ASSERT_EQ(lines.size(), 2);
	EXPECT_EQ(lines[0].words, u"A");
	EXPECT_EQ(lines[0].ink, TempleScrollTexture::Ink::Creature);
	EXPECT_EQ(lines[1].words, u"B");
	EXPECT_FLOAT_EQ(lines[1].y, 20.0f);
	EXPECT_EQ(lines[1].ink, TempleScrollTexture::Ink::Tyke);

	// A mark that the scroll passes over still changes the colour
	lines.clear();
	TempleScrollTexture::LayOut(u"<TYKETEXTCOLOUR><N>B<N><E>", 10, font,
	                            [&lines](std::u16string_view words, float, float y, TempleScrollTexture::Ink ink) {
		                            lines.push_back({std::u16string(words), y, ink});
	                            });
	ASSERT_EQ(lines.size(), 1);
	EXPECT_EQ(lines[0].ink, TempleScrollTexture::Ink::Tyke);

	// The texture writes the tyke's line in white
	std::vector<uint16_t> texels(256 * 256);
	TempleScrollTexture::Draw(texels, Parchment(), u"<TYKETEXTCOLOUR><N>A<N><E>", 0, font);
	EXPECT_EQ(texels[(15 * 256) + 127], 0xFEEE);
}

TEST(TempleScrolls, TheActionsScrollTellsOfTheFirstTykeAfterTheTykeMark)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script =
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_ACTIONS_LEARNT_SCROLL_TITLE\", \"Actions\")\n"
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_CREATURE_LESSON_LEARN_NORMAL_ACTION_01\", \"Builds.\")\n"
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_CREATURE_LESSON_HASNT_LEARN_NORMAL_ACTION_02\", \"No field.\")\n"
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_TYKE_LESSON_HASNT_LEARN_NORMAL_ACTION_01\", \" No build.\")\n"
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_TYKE_LESSON_LEARN_NORMAL_ACTION_02\", \" Field.\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	facts.creature->actions = {{1, true}, {2, false}};
	facts.tyke = temple_scrolls::CreatureFacts {};
	facts.tyke->actions = {{1, false}, {2, true}};
	TempleScrollText expected(font);
	for (const std::u16string_view line : {u"Actions", u"Builds.", u"No field."})
	{
		expected.Add(line);
		expected.AddNewLine();
	}
	// The mark has no new line after it
	expected.Add(u"<TYKETEXTCOLOUR>");
	for (const std::u16string_view line : {u" No build.", u" Field."})
	{
		expected.Add(line);
		expected.AddNewLine();
	}
	expected.End();
	EXPECT_EQ(TempleScrolls::Write(TempleScrolls::Content::CreatureActions, texts, font, facts), expected.GetText());

	// Without a tyke the scroll has no mark
	facts.tyke.reset();
	const auto alone = TempleScrolls::Write(TempleScrolls::Content::CreatureActions, texts, font, facts);
	ASSERT_TRUE(alone.has_value());
	EXPECT_EQ(alone->find(u"<TYKETEXTCOLOUR>"), std::u16string::npos);
}

TEST(TempleScrolls, TheAttributesAndMiraclesScrollsTellOfTheFirstTykeAfterTheTykeMark)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_CREATURE_SCROLL_TITLE\", \"A\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_CREATURE_SCROLL_NAME\", \"Name: $s\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_MAGIC_SCROLL_TITLE\", \"AA\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	ASSERT_TRUE(facts.creature.has_value());
	const auto write = [&](TempleScrolls::Content content) {
		const auto text = TempleScrolls::Write(content, texts, font, facts);
		return text.value_or(std::u16string());
	};
	TempleScrollText mark(font);
	mark.Add(u"<TYKETEXTCOLOUR>");
	const auto withoutEnd = [](const std::u16string& text) {
		return text.substr(0, text.size() - std::u16string_view(u"<E>").size());
	};

	// Without a tyke, the scrolls have no mark
	const auto attributes = write(TempleScrolls::Content::CreatureAttributes);
	const auto miracles = write(TempleScrolls::Content::CreatureMiracles);
	EXPECT_EQ(attributes.find(u"<TYKETEXTCOLOUR>"), std::u16string::npos);
	EXPECT_EQ(miracles.find(u"<TYKETEXTCOLOUR>"), std::u16string::npos);

	// The tyke's attributes are the creature's lines with no title, after a blank line, the mark and a blank line
	facts.tyke = facts.creature;
	const std::u16string_view attributesTitle = u"A<N><N><N>";
	ASSERT_EQ(attributes.substr(0, attributesTitle.size()), attributesTitle);
	const auto attributeLines = withoutEnd(attributes).substr(attributesTitle.size());
	EXPECT_EQ(write(TempleScrolls::Content::CreatureAttributes),
	          withoutEnd(attributes) + u"<N>" + mark.GetText() + u"<N>" + attributeLines + u"<E>");
	// The tyke's lines tell of the tyke
	facts.tyke->name = u"Tyke";
	EXPECT_NE(write(TempleScrolls::Content::CreatureAttributes).find(u"<N>Name: Tyke<N>"), std::u16string::npos);

	// The tyke's miracles follow a blank line and the mark, with no blank line after the mark
	const std::u16string_view miraclesTitle = u"AA<N><N><N>";
	ASSERT_EQ(miracles.substr(0, miraclesTitle.size()), miraclesTitle);
	const auto miracleLines = withoutEnd(miracles).substr(miraclesTitle.size());
	ASSERT_FALSE(miracleLines.empty());
	EXPECT_EQ(write(TempleScrolls::Content::CreatureMiracles),
	          withoutEnd(miracles) + u"<N>" + mark.GetText() + miracleLines + u"<E>");

	// Without the player's creature, the scrolls tell nothing of a tyke
	facts.creature.reset();
	EXPECT_EQ(write(TempleScrolls::Content::CreatureAttributes).find(u"<TYKETEXTCOLOUR>"), std::u16string::npos);
	EXPECT_EQ(write(TempleScrolls::Content::CreatureMiracles).find(u"<TYKETEXTCOLOUR>"), std::u16string::npos);
}

TEST(TempleScrolls, TheCreaturesMindListsItsDesires)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_LIKES_SCROLL_TITLE\", \"Mind\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_PERSONALITY_GREEDY\", \"I'm $s greedy.\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_CREATURE_ATTITUDE_07\", \"slightly\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	const auto mind = TempleScrolls::Write(TempleScrolls::Content::CreatureMind, texts, font, facts);
	ASSERT_TRUE(mind.has_value());
	const std::u16string_view expected = u"Mind<N><N><N>I'm slightly greedy.<N><N>";
	EXPECT_EQ(mind->substr(0, expected.size()), expected);

	// Without the player's creature the room leaves the scroll unwritten
	facts.creature.reset();
	EXPECT_FALSE(TempleScrolls::Write(TempleScrolls::Content::CreatureMind, texts, font, facts).has_value());
}

TEST(TempleScrolls, InCreatureIsleTheMindDoesNotTellOfOtherCreatures)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script =
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_PERSONALITY_PERCEIVED_PLAYER_DESIRE\", \"Wish\")\n"
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_PERSONALITY_ATTITUDE_TO_CREATURE_START\", \"I met $s\")\n"
	    u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_PERSONALITY_BELIEFS_ABOUT_CREATURES\", \"Creatures\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	facts.creature->knowsGodsDesire = true;
	facts.creature->creatures = {{.name = u"Cow", .opinion = 0.5f, .attention = std::nullopt}};
	const auto base = TempleScrolls::Write(TempleScrolls::Content::CreatureMind, texts, font, facts);
	ASSERT_TRUE(base.has_value());
	EXPECT_NE(base->find(u"I met Cow"), std::u16string::npos);
	// Only one blank line stays between the wish of the god and the counts
	facts.creature->tellsOpinionsOfCreatures = false;
	const auto isle = TempleScrolls::Write(TempleScrolls::Content::CreatureMind, texts, font, facts);
	ASSERT_TRUE(isle.has_value());
	EXPECT_EQ(isle->find(u"I met"), std::u16string::npos);
	EXPECT_NE(isle->find(u"Wish<N><N><N>Creatures"), std::u16string::npos);
}

TEST(TempleScrolls, WithoutACreatureTheCreatureRoomWritesOnlyItsTitles)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_CREATURE_SCROLL_TITLE\", \"A\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_MAGIC_SCROLL_TITLE\", \"AA\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	facts.creature.reset();

	// The attributes scroll keeps its title, then it has only blank lines in the place of its facts
	std::u16string attributes = u"A<N><N>";
	for (int i = 0; i < 23; ++i)
	{
		attributes += u"<N>";
	}
	attributes += u"<E>";
	EXPECT_EQ(TempleScrolls::Write(TempleScrolls::Content::CreatureAttributes, texts, font, facts), attributes);

	// The actions scroll and the mind scroll stay as the bare parchment
	EXPECT_FALSE(TempleScrolls::Write(TempleScrolls::Content::CreatureActions, texts, font, facts).has_value());
	EXPECT_FALSE(TempleScrolls::Write(TempleScrolls::Content::CreatureMind, texts, font, facts).has_value());

	// The magic scroll keeps only its title
	EXPECT_EQ(TempleScrolls::Write(TempleScrolls::Content::CreatureMiracles, texts, font, facts),
	          std::u16string(u"AA<N><N><N><E>"));
}

TEST(TempleScrolls, TheAttributesScrollNamesTheSpellOnTheCreature)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_CREATURE_SCROLL_SPELLS_RECEIVED\", \"On: $s\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_CREATURE_RECEIVED_SPELL_03\", \"Heal\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_DIALOG_ADDITION_101\", \"None\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	ASSERT_TRUE(facts.creature.has_value());

	// With no spell on the creature, the line says that there is none
	facts.creature->miracleApplied.reset();
	const auto none = TempleScrolls::Write(TempleScrolls::Content::CreatureAttributes, texts, font, facts);
	ASSERT_TRUE(none.has_value());
	EXPECT_NE(none->find(u"On: None"), std::u16string::npos);

	// The third slot gives the third text of the spells
	facts.creature->miracleApplied = 2;
	const auto heal = TempleScrolls::Write(TempleScrolls::Content::CreatureAttributes, texts, font, facts);
	ASSERT_TRUE(heal.has_value());
	EXPECT_NE(heal->find(u"On: Heal"), std::u16string::npos);
}

TEST(TempleScrolls, TheIllnessTextIsTheIllnessTimesFiveWithTheFifthTextAtMost)
{
	using temple_scrolls::IllnessText;
	EXPECT_EQ(IllnessText(0.0f), 0u);
	EXPECT_EQ(IllnessText(0.19f), 0u);
	EXPECT_EQ(IllnessText(0.2f), 1u);
	EXPECT_EQ(IllnessText(0.5f), 2u);
	EXPECT_EQ(IllnessText(0.79f), 3u);
	EXPECT_EQ(IllnessText(0.99f), 4u);
	EXPECT_EQ(IllnessText(1.0f), 4u);
	EXPECT_EQ(IllnessText(3.0f), 4u);
	// The fraction goes towards 0, so a small value below 0 still gives the first text
	EXPECT_EQ(IllnessText(-0.1f), 0u);
	// The compare is unsigned, so a value of -1 or less after the multiplication gives the fifth text
	EXPECT_EQ(IllnessText(-0.2f), 4u);
	EXPECT_EQ(IllnessText(-1.0f), 4u);
}

TEST(TempleScrolls, TheAttributesScrollGivesTheIllnessText)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_ROOM_CREATURE_SCROLL_ILLNESS\", \"Ill: $s\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_HOW_ILL_01\", \"Healthy\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_HOW_ILL_05\", \"Very ill\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	ASSERT_TRUE(facts.creature.has_value());

	// The game keeps the illness at 0, so the line gives the first text
	facts.creature->illness = 0.0f;
	const auto healthy = TempleScrolls::Write(TempleScrolls::Content::CreatureAttributes, texts, font, facts);
	ASSERT_TRUE(healthy.has_value());
	EXPECT_NE(healthy->find(u"Ill: Healthy"), std::u16string::npos);

	// A value below 0 gives the fifth text, as the unsigned compare does
	facts.creature->illness = -0.5f;
	const auto below = TempleScrolls::Write(TempleScrolls::Content::CreatureAttributes, texts, font, facts);
	ASSERT_TRUE(below.has_value());
	EXPECT_NE(below->find(u"Ill: Very ill"), std::u16string::npos);
}

TEST(TempleScrolls, AChallengeWithNoTitleAddsNoLine)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_NONE\", \"Invalid\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_FIRST\", \"First\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddHelpScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	facts.challenges = {0, 1, 0};
	const auto challenges = TempleScrolls::Write(TempleScrolls::Content::Challenge, texts, font, facts);
	ASSERT_TRUE(challenges.has_value());
	EXPECT_EQ(challenges->find(u"Invalid"), std::u16string::npos);
	EXPECT_NE(challenges->find(u"First"), std::u16string::npos);
}

TEST(TempleScrolls, TheStoryHistoryShowsFiveLinesFromItsFirstLine)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_NONE\", \"None\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_LIBRARY_ROOM_07\", \"Story\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_DIALOG_ADDITION_06\", \"%d ago.\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_DIALOG_ADDITION_131\", \"Good:\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_DIALOG_ADDITION_135\", \"Said:\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_FIRST\", \"First\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_SECOND\", \"Second\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddHelpScript(bytes);
	help::StoryHistory history;
	history.Add({.text = 5, .interaction = 0, .number = 0.0f, .narrator = 1});
	history.Add({.text = 6, .interaction = 0, .number = 0.0f, .narrator = 2});
	auto facts = TempleScrolls::Facts::Mock();
	facts.history = &history;

	// The newest line first, with no count; the line before it tells how many lines ago it was said
	const auto newest = TempleScrolls::Write(TempleScrolls::Content::LibraryHistory, texts, font, facts);
	ASSERT_TRUE(newest.has_value());
	const std::u16string_view expected = u"Story<N><N><N>"
	                                     u"Good:<N><N><N>Second<N><N><N><N>"
	                                     u"1 ago.<N><N>Said:<N><N><N>First<N><N><N><N><E>";
	EXPECT_EQ(*newest, expected);

	// From the line before the newest line, the newest line is not shown
	const auto older = TempleScrolls::Write(TempleScrolls::Content::LibraryHistory, texts, font, facts, 1);
	ASSERT_TRUE(older.has_value());
	EXPECT_EQ(older->find(u"Second"), std::u16string::npos);
	EXPECT_NE(older->find(u"1 ago.<N><N>Said:"), std::u16string::npos);

	// Without a history only the title is written
	facts.history = nullptr;
	EXPECT_EQ(*TempleScrolls::Write(TempleScrolls::Content::LibraryHistory, texts, font, facts), u"Story<N><N><N><E>");
}

TEST(TempleScrolls, TheLibrarysHelpScrollsListTheTipsRead)
{
	const auto font = LoadFont();
	gui::TextDatabase texts;
	const std::u16string script = u"ADD_TEXT(1, NONE, \"HELP_TEXT_NONE\", \"None\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_LIBRARY_ROOM_03\", \"Creature\")\n"
	                              u"ADD_TEXT(1, NONE, \"HELP_TEXT_DYK_01\", \"Tip\")\n";
	std::vector<uint8_t> bytes;
	for (const auto c : script)
	{
		bytes.push_back(static_cast<uint8_t>(c & 0xFF));
		bytes.push_back(static_cast<uint8_t>(c >> 8));
	}
	texts.AddHelpScript(bytes);
	auto facts = TempleScrolls::Facts::Mock();
	facts.libraryHelp.at(1) = {2};
	const auto creature = TempleScrolls::Write(TempleScrolls::Content::LibraryCreature, texts, font, facts);
	ASSERT_TRUE(creature.has_value());
	EXPECT_EQ(*creature, u"Creature<N><N><N>Tip<N><N><N><E>");
}

TEST(TempleScrollTexture, APictureLineGivesItsCodeAndThePlaceOfTheWordsBefore)
{
	const auto font = LoadFont();
	const std::u16string gesture {TempleScrollText::k_Gesture, static_cast<char16_t>(TempleScrollText::k_Hidden + 3)};
	std::vector<TempleScrollTexture::PictureLine> pictures;
	int drawn = 0;
	// The scroll passes over the line of words, but the picture after it starts where those words start. Only the
	// blank line after the picture is a line of words.
	TempleScrollTexture::LayOut(
	    u"A<N>" + gesture + u"<N><N><E>", 10, font,
	    [&drawn](std::u16string_view, float, float, TempleScrollTexture::Ink) { ++drawn; },
	    [&pictures](const TempleScrollTexture::PictureLine& line) { pictures.push_back(line); });
	EXPECT_EQ(drawn, 1);
	ASSERT_EQ(pictures.size(), 1);
	EXPECT_EQ(pictures[0].marker, TempleScrollText::k_Gesture);
	EXPECT_EQ(pictures[0].number, 3);
	EXPECT_FLOAT_EQ(pictures[0].lastX, (256.0f - (font.GetWidth(u"A", 10.0f) * TempleScrollTexture::k_Stretch)) * 0.5f);
	EXPECT_FLOAT_EQ(pictures[0].y, 0.0f);
}

TEST(TempleScrolls, AHeldScrollSqueaksAgainAfterAFrameItDoesNotMove)
{
	bool squeaked = false;
	// It squeaks as it starts to move, and not again while it moves on
	EXPECT_TRUE(TempleScrolls::Squeaks(squeaked, true));
	EXPECT_FALSE(TempleScrolls::Squeaks(squeaked, true));
	// Pushed against the end of its text, it does not move, so it squeaks again as it moves back
	EXPECT_FALSE(TempleScrolls::Squeaks(squeaked, false));
	EXPECT_FALSE(squeaked);
	EXPECT_TRUE(TempleScrolls::Squeaks(squeaked, true));
	EXPECT_TRUE(squeaked);
}

TEST(TempleScrolls, OnlyANewTemplePutsEveryScrollBackToItsTop)
{
	using temple_scrolls::Content;
	using temple_scrolls::KeptScrolls;
	using temple_scrolls::ScrollsAfterLandChange;
	KeptScrolls turned;
	turned.SetPosition(Content::World, 40);
	turned.SetPosition(Content::CreatureMind, 75);
	turned.SetPosition(Content::Challenge, 12);
	turned.SetPosition(Content::SaveGame, 120);
	turned.SetPosition(Content::LibraryHistory, 30);
	turned.saveGameInFront = true;
	EXPECT_EQ(turned.PositionOf(Content::CreatureMind), 75);
	EXPECT_EQ(turned.PositionOf(Content::CreatureAttributes), 0);
	// A new temple, at the start of each game and at each load, has every scroll at its top with its text on the scroll
	const KeptScrolls fresh = ScrollsAfterLandChange(turned, true);
	EXPECT_EQ(fresh, KeptScrolls {});
	EXPECT_TRUE(std::ranges::all_of(fresh.positions, [](int32_t position) { return position == 0; }));
	EXPECT_FALSE(fresh.saveGameInFront);
	// A change of land in the same game keeps each scroll as the player left it
	EXPECT_EQ(ScrollsAfterLandChange(turned, false), turned);
}

TEST(TempleScrolls, ADragOfTheStoryHistoryTakesThePositionOfTheMiraclesScroll)
{
	using temple_scrolls::Content;
	using temple_scrolls::DragRule;
	using temple_scrolls::DragRuleOf;
	// The story history turns to the miracles scroll's position, and the mouse does not move it
	EXPECT_EQ(DragRuleOf(Content::LibraryHistory), (DragRule {.from = Content::LibraryMiracles, .followsMouse = false}));
	// Every other scroll turns by the movement of the mouse from its own position
	for (const auto content :
	     {Content::World, Content::CreatureAttributes, Content::CreatureActions, Content::CreatureMind,
	      Content::CreatureMiracles, Content::Challenge, Content::SaveGame, Content::LibraryStaff, Content::LibraryControl,
	      Content::LibraryCreature, Content::LibraryVillageLife, Content::LibraryMiracles, Content::LibraryDidYouKnow})
	{
		EXPECT_EQ(DragRuleOf(content), (DragRule {.from = content, .followsMouse = true}));
	}
}
