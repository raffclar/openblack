/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include <cstdint>

#include <memory>
#include <optional>

#include <gtest/gtest.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/FemaleCreature.h"
#include "ECS/Components/SpecialTattoos.h"
#include "ECS/Components/Transform.h"
#include "ECS/Registry.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "ScriptHeaders/IsleScriptMarkRules.h"

#define LOCATOR_IMPLEMENTATIONS 1
#include "ECS/Systems/Implementations/CreatureMindSystem.h"
#include "ECS/Systems/Implementations/EditionSystem.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
namespace marks = openblack::script::isle_marks;

namespace
{

/// The special tattoos of a creature and the byte that its mind file keeps for them
class CreatureTattooBits: public ::testing::Test
{
protected:
	void SetUp() override
	{
		for (const auto* name : {"ai", "game"})
		{
			if (spdlog::get(name) == nullptr)
			{
				spdlog::create<spdlog::sinks::null_sink_st>(name);
			}
		}
		_info = std::make_unique<InfoConstants>();
		Locator::infoConstants::emplace(*_info);
		Locator::entitiesRegistry::emplace<Registry>();
		Locator::edition::emplace<EditionSystem>(edition::Edition::CreatureIsle);
		auto& registry = Locator::entitiesRegistry::value();
		_creature = registry.Create();
		registry.Assign<Creature>(_creature);
		registry.Assign<Transform>(_creature);
		registry.Assign<CreatureMindState>(_creature);
		_minds.StartMind(_creature);
	}
	void TearDown() override
	{
		Locator::edition::reset();
		Locator::entitiesRegistry::reset();
		Locator::infoConstants::reset();
	}

	/// The mind file of the creature now, or of the creature with the byte in its file
	[[nodiscard]] std::shared_ptr<const creaturemind::MindFileData> File(std::optional<uint8_t> bits = std::nullopt)
	{
		auto file = _minds.SaveMind(_creature).value();
		if (bits.has_value())
		{
			file.tattooBits = bits;
			file.tattooBitsAgain = bits;
		}
		return std::make_shared<const creaturemind::MindFileData>(std::move(file));
	}
	/// The marks of the creature, none when it has no marks of its own
	[[nodiscard]] std::optional<uint8_t> Marks() const
	{
		const auto* tattoos = Locator::entitiesRegistry::value().TryGet<const SpecialTattoos>(_creature);
		return tattoos != nullptr ? std::optional(tattoos->marks) : std::nullopt;
	}
	void Mark(uint8_t bits) { Locator::entitiesRegistry::value().AssignOrReplace<SpecialTattoos>(_creature, bits); }

	std::unique_ptr<InfoConstants> _info;
	CreatureMindSystem _minds;
	entt::entity _creature {entt::null};
};

} // namespace

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTattooBits, TheFileKeepsTheMarksOfTheLiveCreature)
{
	EXPECT_EQ(File()->tattooBits, uint8_t {0});
	Mark(marks::k_BrotherhoodBit);
	EXPECT_EQ(File()->tattooBits, marks::k_BrotherhoodBit);
	EXPECT_EQ(File()->tattooBitsAgain, marks::k_BrotherhoodBit);
	// A script that hides the tattoo also clears the bit that an old file gave
	_minds.LoadMind(_creature, File());
	Mark(0);
	EXPECT_EQ(File()->tattooBits, uint8_t {0});
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTattooBits, TheFileOfAFemaleCreatureHasTheFemaleBit)
{
	Locator::entitiesRegistry::value().Assign<FemaleCreature>(_creature);
	EXPECT_EQ(File()->tattooBits, marks::k_FemaleBit);
	Mark(marks::k_FighterBit);
	EXPECT_EQ(File()->tattooBits, uint8_t {0x81});
}

// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTattooBits, TheCreatureTakesTheMarksOfItsFile)
{
	_minds.LoadMind(_creature, File(uint8_t {0}));
	EXPECT_FALSE(Marks().has_value());
	const auto marked = File(marks::k_BrotherhoodBit);
	_minds.LoadMind(_creature, marked);
	EXPECT_EQ(Marks(), marks::k_BrotherhoodBit);
	_minds.LoadMind(_creature, File(uint8_t {0}));
	EXPECT_EQ(Marks(), uint8_t {0});
}

// The world of a save of an older build has the marks, but the mind file of this save has none
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTattooBits, AnOldSaveKeepsTheMarksOfItsWorld)
{
	const auto old = File(uint8_t {0});
	Mark(marks::k_BrotherhoodBit);
	_minds.RestoreMind(_creature, old, std::nullopt);
	EXPECT_EQ(Marks(), marks::k_BrotherhoodBit);
}

// The base game never shows the marks, and it writes the byte of the file that it loaded again
// NOLINTNEXTLINE(cppcoreguidelines-avoid-non-const-global-variables): external macro
TEST_F(CreatureTattooBits, TheBaseGameKeepsTheByteOfTheFile)
{
	const auto marked = File(marks::k_BrotherhoodBit);
	Locator::edition::emplace<EditionSystem>(edition::Edition::Base);
	_minds.LoadMind(_creature, marked);
	EXPECT_FALSE(Marks().has_value());
	EXPECT_EQ(File()->tattooBits, marks::k_BrotherhoodBit);
}
