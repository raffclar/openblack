/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <array>
#include <filesystem>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <LNDFile.h>
#include <glm/vec2.hpp>
#include <landgen/Generator.h>

#include "3D/GeneratedLandChoices.h"
#include "3D/LandData.h"
#include "LandChange.h"

namespace openblack::filesystem
{
class FileSystemInterface;
}

/// A land from the land generator (components/landgen), made into what the game loads. The generator gives the cells,
/// the countries and the surface of each material. The materials, the noise and the bump map come from the landscapes
/// of the story, so the ground looks as it does on those lands.
namespace openblack::generated_land
{
/// The settings of the generator for the choices
[[nodiscard]] landgen::Settings SettingsOf(const Choices& choices);

/// A material of a landscape of the story: the file and the index of the material in it
struct MaterialSource
{
	std::string_view landscape;
	uint32_t material;
};

/// The material of the story that each surface of the generator takes, at the index of the surface
[[nodiscard]] const std::array<MaterialSource, landgen::countries::k_SurfaceCount>& MaterialSources();

/// The landscape whose noise and bump maps a generated land takes
constexpr std::string_view k_NoiseLandscape = "Land1.lnd";

/// What the land takes from the landscapes of the story
struct StoryParts
{
	/// The material of each surface, at the index of the surface
	std::vector<lnd::LNDMaterial> surfaces;
	std::vector<uint8_t> noise;
	std::vector<uint8_t> bump;
};

/// Reads the materials, the noise and the bump maps from the landscapes in the game folder. Gives nothing when a
/// landscape is not there or does not read.
[[nodiscard]] std::optional<StoryParts> ReadStoryParts(filesystem::FileSystemInterface& files);

/// The height of a lake's water in the world. The generator gives it in height units (landgen::k_MetresPerUnit).
[[nodiscard]] float LevelOf(const landgen::lakes::Lake& lake);

/// The land data of a generated land: a block for each block of the map that is not all open sea, in order along z then
/// x, and the land's countries and materials. surfaces holds the material of each surface.
[[nodiscard]] LandData Build(const landgen::GeneratedLand& land, const StoryParts& parts);

/// The name of a tribe of the plan, as a land script gives it
[[nodiscard]] std::string_view TribeName(landgen::settlement::Tribe tribe);

/// The door of a building that a land script makes at its full size, in metres. The building has the name that the
/// script gives it (for example CELTIC_ABODE_A), the place in metres that the game reads from the script, and the turn in
/// thousandths of a radian. No value when the model of the building has no door.
using DoorOf = std::function<std::optional<glm::vec2>(std::string_view building, glm::vec2 place, int32_t rotation)>;

/// The lines of a land script that make the temple and the towns of a generated land, with their people and fields, as
/// a land of the story makes them. The town of the start has the number 0 and belongs to player one. The start towns of
/// the other players (`otherPlayers`, player two first) have the next numbers, and each player also gets its temple. Each
/// other player is a computer god with a creature, and each town limits the belief in each computer god, with the values
/// of the skirmish land that has the same count of players. The neutral towns have the numbers after them. The last lines
/// make the global climate of Four Gods. The lines use only kinds of the game. A person with a home comes into the world
/// with the place of the door of its house, which `doorOf` gives. With no `doorOf`, or for a model with no door, the door
/// is the place of the house on the map.
[[nodiscard]] std::string SettlementScript(const landgen::settlement::Plan& plan,
                                           std::span<const landgen::settlement::Plan> otherPlayers = {},
                                           const DoorOf& doorOf = {});

/// The settings of the generator for the land of a seed, with each other choice at its first value
[[nodiscard]] landgen::Settings SettingsFor(uint64_t seed);

/// How the players of a generated land start, as the players of the skirmish land with the same count of players
struct PlayerStart
{
	/// How the land loads. A skirmish starts a new game, and in the first turn the god of player one brings the
	/// creature that the profile keeps. Then the creatures of the computer gods can take a size like the size of this
	/// creature. The land keeps the player's creature in the profile's files as it lives and when the game ends.
	land_change::Kind change;
	/// The land plays by the rules of a skirmish: the loss of a temple does not end the game, and the last god with a
	/// temple wins
	bool skirmish;
	/// When the land is laid out, the god slots with no human get a computer god
	bool slotsFilled;
};

/// How the players start on a generated land for a count of players:
/// - A land for more than one player is a skirmish, as a skirmish land is. A land for one player has no skirmish land
///   to copy, so it stays as the testbed: it keeps no creature in the profile.
/// - In a network game, a land for more than one player starts a new game, as a land of a network game does. The
///   network game brings the creatures of its players in its own way. It fills its slots with no human, as the
///   skirmish lands do in a network game. A game that only computer gods play also fills its slots.
[[nodiscard]] constexpr PlayerStart PlayerStartOf(int32_t players, bool networkGame, bool allComputerGods)
{
	const bool skirmish = players > 1;
	const auto change = !skirmish     ? land_change::Kind::Testbed
	                    : networkGame ? land_change::Kind::NewGame
	                                  : land_change::Kind::Skirmish;
	return {.change = change, .skirmish = skirmish, .slotsFilled = networkGame || allComputerGods};
}

/// Whether the temple of each player starts with a built worship site, for a land with this count of computer gods. The
/// land takes the start of the skirmish land with the same count of players. Two Gods makes a built site for each
/// player. Three Gods and Four Gods make none: there, each temple asks for the site of its town and the villagers build
/// it. A land with only the player takes the start of Two Gods.
[[nodiscard]] constexpr bool StartsWithBuiltWorshipSite(size_t computerGods)
{
	return computerGods <= 1;
}

/// Whether the land at a path keeps the alignment of the player in the profile as the player plays. A generated land for
/// one player loads as the testbed, so it keeps nothing in the profile: not the creature and not the alignment. A saved
/// game of that land keeps nothing too. Every other land keeps the alignment.
[[nodiscard]] bool KeepsProfileAlignment(std::string_view landPath);
} // namespace openblack::generated_land
