/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "Creature/CreatureCarryOver.h"
#include "ECS/Systems/CreatureCarryOverSystemInterface.h"

namespace openblack::creaturemind
{
struct PhysiqueFileData;
}

namespace openblack::ecs::save_files
{
class BackgroundWriter;
}

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class CreatureCarryOverSystem final: public CreatureCarryOverSystemInterface
{
public:
	/// The file of the current player's profile the creature is kept in, none when there is none
	using ProfileFile = std::function<std::optional<std::string>()>;
	/// Gets the name of the profile's mind file and the mind each time that the system writes the file. The desktop
	/// game sends the file to the account's files on the lobby from here.
	using MindWritten = std::function<void(std::string fileName, std::shared_ptr<const creaturemind::MindFileData> mind)>;

	/// The creature kept is written to and read from the profile's file in the folder, when there are both. A skirmish
	/// takes the tyke of the profile only when the last argument is true.
	explicit CreatureCarryOverSystem(std::optional<std::filesystem::path> folder = std::nullopt, ProfileFile profileFile = {},
	                                 MindWritten mindWritten = {}, bool skirmishTakesTyke = false);
	/// Writes every file that waits, then stops the thread of the writer
	~CreatureCarryOverSystem() override;
	CreatureCarryOverSystem(const CreatureCarryOverSystem&) = delete;
	CreatureCarryOverSystem& operator=(const CreatureCarryOverSystem&) = delete;
	CreatureCarryOverSystem(CreatureCarryOverSystem&&) = delete;
	CreatureCarryOverSystem& operator=(CreatureCarryOverSystem&&) = delete;

	void KeepPlayersCreature() override;
	void KeepCreature(entt::entity creature) override;
	[[nodiscard]] std::optional<std::vector<uint8_t>> CreatureFile(entt::entity creature) const override;
	void Keep(std::shared_ptr<const creaturemind::MindFileData> file) override;
	[[nodiscard]] std::shared_ptr<const creaturemind::MindFileData> Kept() const override;
	[[nodiscard]] std::shared_ptr<const creaturemind::MindFileData> KeptOrRead() override;
	[[nodiscard]] std::optional<std::filesystem::path> ProfilePhysique() const override;
	[[nodiscard]] std::optional<std::filesystem::path> ProfileMind() const override;
	[[nodiscard]] bool HasTykeFile() const override;
	[[nodiscard]] std::shared_ptr<const creaturemind::MindFileData> ReadTyke() const override;
	void AskForTyke(bool asked) override { _tykeAsked = asked; }
	[[nodiscard]] bool TakeTykeAsked() override { return std::exchange(_tykeAsked, false); }
	std::optional<entt::entity> LoadPlayersCreature(glm::vec2 place, KeptCreatureSource source) override;
	void ProcessTurn() override;
	void CreatureTurn(entt::entity creature) override;
	void SetLandKeepsCreatures(bool keeps) override;
	void EndGame() override;
	void Reset() override;
	void StartGame() override;
	void FinishWrites() const override;
	void SetBroughtCreature(entt::entity creature) override;

private:
	/// The creature kept goes to its files on the thread of the writer. The system reads the files when it kept no
	/// creature since the game started.
	void Write(std::shared_ptr<const creaturemind::MindFileData> mind, creaturemind::PhysiqueFileData physique) const;
	/// In Creature Isle, writes the mind of a tyke of the player's creature to the tyke file of the player
	void WriteTyke(entt::entity tyke) const;
	void ReadIfNoneKept();
	/// In Creature Isle, the tyke file of the profile picked now, when it is on the disk
	[[nodiscard]] std::optional<std::filesystem::path> TykeFile() const;
	/// The player's creatures that have lived another 600 turns are written to the player's files
	void SaveAsTheyLive();
	/// The player's creature is written to its files each time it has lived 600 more turns
	void SaveAsItLives(entt::entity creature);

	/// The kept creature's two files, when there is a folder and a profile to keep them for
	[[nodiscard]] std::optional<creature_carry_over::KeptFiles> Files() const;
	/// Whether this land is a network game. The land stays a network game until it clears, also after this computer
	/// left the network game: the save at the land clear follows the rules of a network game.
	[[nodiscard]] bool NetworkLand();

	std::optional<std::filesystem::path> _folder;
	ProfileFile _profileFile;
	MindWritten _mindWritten;
	bool _skirmishTakesTyke {false};
	/// The player asked in the skirmish box for the tyke
	bool _tykeAsked {false};
	/// The profile's file the game being played keeps its creature in, taken when it started; none before the first game
	std::optional<std::string> _gameFile;
	std::shared_ptr<const creaturemind::MindFileData> _kept;
	bool _landKeepsCreatures {true};
	/// The creature that the god of this computer brought into the network game, and the turns that it lived when this
	/// computer last looked at it. This is not world state: only this computer writes the player's files.
	std::optional<entt::entity> _brought;
	std::optional<uint32_t> _broughtTurnsSeen;
	/// This land was a network game at a time that the system looked
	bool _networkLand {false};
	/// The writer starts with the first file to write. It is the last member, so that it stops first.
	mutable std::unique_ptr<save_files::BackgroundWriter> _writer;
};

} // namespace openblack::ecs::systems
