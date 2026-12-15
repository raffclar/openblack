/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <limits>
#include <string>
#include <string_view>
#include <vector>

#include <gtest/gtest.h>

#include "LHScriptX/ScriptLineWords.h"
#include "LHScriptX/ScriptNumber.h"

using openblack::lhscriptx::ScriptLineWords;
namespace script_number = openblack::lhscriptx::script_number;

namespace
{
std::vector<std::string> WordsOf(std::string_view line)
{
	std::vector<std::string> words;
	ScriptLineWords reader(line);
	while (!reader.AtEnd())
	{
		words.push_back(reader.Next().text);
	}
	return words;
}
} // namespace

TEST(ScriptLineWords, TheMarksDivideTheWords)
{
	EXPECT_EQ(WordsOf("create_town(0, \"10.0,20.0\", \"Norse\")"),
	          (std::vector<std::string> {"CREATE_TOWN", "0", "10.0,20.0", "Norse"}));
	EXPECT_EQ(WordsOf("VERSION 2.3"), (std::vector<std::string> {"VERSION", "2.3"}));
}

TEST(ScriptLineWords, AQuotedTextIsNotACapitalWord)
{
	ScriptLineWords reader("\"rem\" rem");
	const auto quoted = reader.Next();
	EXPECT_TRUE(quoted.quoted);
	EXPECT_EQ(quoted.text, "rem");
	const auto word = reader.Next();
	EXPECT_FALSE(word.quoted);
	EXPECT_EQ(word.text, "REM");
	EXPECT_TRUE(reader.AtEnd());
}

TEST(ScriptLineWords, WhiteSpaceAtTheEndGivesOneEmptyWord)
{
	// A line of a file with Windows line ends has this form
	EXPECT_EQ(WordsOf("A(1)\r"), (std::vector<std::string> {"A", "1", ""}));
}

TEST(ScriptLineWords, AMarkAfterASpaceGivesAnEmptyWord)
{
	EXPECT_EQ(WordsOf("A(1 ,2)"), (std::vector<std::string> {"A", "1", "", "2"}));
}

TEST(ScriptLineWords, ATextWithNoLastQuoteEndsWithTheLine)
{
	EXPECT_EQ(WordsOf("A(\"b c"), (std::vector<std::string> {"A", "b c"}));
	EXPECT_EQ(WordsOf("A(\""), (std::vector<std::string> {"A", ""}));
}

TEST(ScriptLineWords, ACompareMarkIsAWord)
{
	EXPECT_EQ(WordsOf("a>=b!c"), (std::vector<std::string> {"A", ">=", "B", "!", "C"}));
}

TEST(ScriptLineWords, AnEmptyLineHasOneEmptyWord)
{
	EXPECT_EQ(WordsOf(""), (std::vector<std::string> {""}));
	EXPECT_EQ(WordsOf(std::string_view("\0A", 2)), (std::vector<std::string> {""}));
}

TEST(ScriptNumber, ANumberReadsOnlyTheWholeDigits)
{
	EXPECT_EQ(script_number::ReadInteger("12"), 12);
	EXPECT_EQ(script_number::ReadInteger(" -7.9"), -7);
	EXPECT_EQ(script_number::ReadInteger("+3x"), 3);
	EXPECT_EQ(script_number::ReadInteger("NAME"), 0);
	EXPECT_EQ(script_number::ReadInteger(""), 0);
	EXPECT_EQ(script_number::ReadInteger("-2147483648"), std::numeric_limits<int32_t>::min());
	EXPECT_EQ(script_number::ReadInteger("4294967297"), 1);
}

TEST(ScriptNumber, AFloatReadsADecimalNumberAtTheStart)
{
	EXPECT_EQ(script_number::ReadFloat("1"), 1.0f);
	EXPECT_EQ(script_number::ReadFloat("-0.5)"), -0.5f);
	EXPECT_EQ(script_number::ReadFloat(".25"), 0.25f);
	EXPECT_EQ(script_number::ReadFloat("1.5E2"), 150.0f);
	EXPECT_EQ(script_number::ReadFloat("2E"), 2.0f);
	EXPECT_EQ(script_number::ReadFloat("0.1"), static_cast<float>(0.1));
}

TEST(ScriptNumber, AFormThatTheGameDoesNotKnowIsNotANumber)
{
	EXPECT_EQ(script_number::ReadFloat("0x10"), 0.0f);
	EXPECT_EQ(script_number::ReadFloat("INFINITY"), 0.0f);
	EXPECT_EQ(script_number::ReadFloat("NAN"), 0.0f);
	EXPECT_EQ(script_number::ReadFloat("-"), 0.0f);
}
