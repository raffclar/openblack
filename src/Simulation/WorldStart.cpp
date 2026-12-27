/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "WorldStart.h"

#include <cstdlib>

#include <algorithm>
#include <array>
#include <chrono>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <queue>
#include <string>
#include <string_view>
#include <system_error>
#include <tuple>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <MorphFile.h>
#include <PackFile.h>
#include <fmt/format.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>

#include "Simulation/ProfileMenu.h"
#ifdef __ANDROID__
#include <spdlog/sinks/android_sink.h>
#endif

#include "3D/AllMeshes.h"
#include "3D/CameraEdits.h"
#include "3D/CreatureBody.h"
#include "3D/CreatureCaveTrophies.h"
#include "3D/L3DMesh.h"
#include "3D/LandLightTable.h"
#include "3D/LowResolutionTextures.h"
#include "3D/PackNumbers.h"
#include "3D/SeaTexture.h"
#include "3D/SkyDome.h"
#include "3D/SkyPicturePack.h"
#include "3D/SnowCover.h"
#include "3D/TempleRoomMeshes.h"
#include "CHLApi.h"
#include "Camera/CameraZones.h"
#include "Common/BufferedLogSink.h"
#include "Common/ErrorReportsInterface.h"
#include "Common/GameRandom.h"
#include "Common/Platform.h"
#include "Common/PlayerProfiles.h"
#include "Common/RandomNumberManager.h"
#include "Common/StringUtils.h"
#include "Creature/CreatureArt.h"
#include "Creature/CreatureAudio.h"
#include "Creature/CreatureMarkLooks.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureSkin.h"
#include "Creature/CreatureSpellLooks.h"
#include "Creature/TattooPictures.h"
#include "ECS/Archetypes/SkyArchetype.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/Hand.h"
#include "ECS/Components/Mist.h"
#include "ECS/Components/OneOffSpellSeed.h"
#include "ECS/Components/Vortex.h"
#include "ECS/Map.h"
#include "ECS/Registry.h"
#include "ECS/Systems/AdvisorSystemInterface.h"
#include "ECS/Systems/ComputerPlayerSystemInterface.h"
#include "ECS/Systems/CreatureArtSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureHelpSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/DialogueControlSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/FireflySystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpSpeechSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/LandSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerProfileSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/PlaygroundTripSystemInterface.h"
#include "ECS/Systems/ProfileFolderSystemInterface.h"
#include "ECS/Systems/ReactionSystemInterface.h"
#include "ECS/Systems/SkyClockSystemInterface.h"
#include "ECS/Systems/TattooEditorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "EngineConfig.h"
#include "Enums.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gestures/GestureHints.h"
#include "Graphics/Texture2D.h"
#include "Gui/TextDatabase.h"
#include "Level.h"
#include "Locator.h"
#include "Parsers/InfoFile.h"
#include "Physics/Materials.h"
#include "Resources/Loaders.h"
#include "Resources/Rereads.h"
#include "Resources/ResourcesInterface.h"
#include "Resources/StreamedArt.h"
#include "Sound/AnimEffectTable.h"
#include "Sound/ClipSounds.h"
#include "Sound/HelpSpeech.h"
#include "Sound/SoundRequestInterface.h"
#include "Visual/DetailLevel.h"
#include "Visual/RendererRequestsInterface.h"
#include "Visual/TexelDepth.h"
#include "Windowing/WindowingInterface.h"

namespace openblack::simulation
{
namespace
{

/// How many bytes a game file has, for the loading budget, or none when it isn't there
std::optional<size_t> GameFileBytes(const std::filesystem::path& path)
{
	try
	{
		std::error_code error;
		const auto size = std::filesystem::file_size(Locator::filesystem::value().FindPath(path), error);
		if (!error)
		{
			return static_cast<size_t>(size);
		}
	}
	// NOLINTNEXTLINE(bugprone-empty-catch): a file that the code cannot find gives nothing to load
	catch (const std::exception&)
	{
		// Not found: there is nothing to load
	}
	return std::nullopt;
}

/// Whether the lowest detail levels load the raw picture file at half its size
bool HalvedAtThisDetail(const std::filesystem::path& path)
{
	return Locator::config::value().detail.lowResTextures && low_resolution_textures::HalvedAtLowDetail(path.stem().string());
}

/// Loads a raw picture file into the texture cache, at half its size when the lowest detail levels load it so
template <typename Id>
void LoadRawTexture(resources::TextureManager& textures, Id id, const std::filesystem::path& path,
                    graphics::texel_depth::Depth depth)
{
	if (HalvedAtThisDetail(path))
	{
		textures.Load(id, resources::Texture2DLoader::FromDiskHalvedTag {}, path, depth);
		return;
	}
	textures.Load(id, resources::Texture2DLoader::FromDiskTag {}, path, depth);
}

/// The stand-ins that the web game draws until a streamed texture arrives. All the textures of one kind share one
/// stand-in. The desktop game streams nothing and has no stand-ins.
struct TextureStandIns
{
	std::shared_ptr<graphics::Texture2D> colour;
	std::shared_ptr<graphics::Texture2D> alpha;
};

/// Registers a texture of Data/Textures, made of a colour file and its alpha file "<name>a.raw", 256 texels a side.
/// Only the draw uses the texture. Thus the web game streams it with the stand-in of an alpha, and the texture is not on
/// the screen until it arrives. A texture whose files are not there is left out.
void RegisterDrawnTextureWithAlpha(resources::TextureManager& textures, entt::id_type id, std::string_view name,
                                   graphics::Wrapping wrapping, const TextureStandIns& standIns)
{
	auto& fileSystem = Locator::filesystem::value();
	const auto colours = fileSystem.GetPath<filesystem::Path::Textures>() / fmt::format("{}.raw", name);
	const auto alpha = fileSystem.GetPath<filesystem::Path::Textures>() / fmt::format("{}a.raw", name);
	const auto colourBytes = GameFileBytes(colours);
	const auto alphaBytes = GameFileBytes(alpha);
	if (!colourBytes || !alphaBytes)
	{
		return;
	}
	constexpr uint16_t k_Side = 256;
	textures.RegisterLoad(id, *colourBytes + *alphaBytes, resources::Texture2DLoader::FromDiskWithAlphaTag {}, colours, alpha,
	                      k_Side, false, wrapping);
	if constexpr (streamed_art::k_StreamsRawTextures)
	{
		textures.Stream(id, standIns.alpha);
	}
}

/// Registers a resource read from a game file, to be loaded by its cache's loader with these arguments when it is first
/// needed or prefetched. One whose file isn't there is left out, as loading it would fail.
template <typename Manager, typename Id, typename... Args>
void RegisterFile(Manager& manager, Id id, const std::filesystem::path& path, Args... args)
{
	if (const auto bytes = GameFileBytes(path))
	{
		manager.RegisterLoad(id, *bytes, std::move(args)...);
	}
	else
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Can't find {}", path.generic_string());
	}
}

/// The sound banks whose samples are decoded as soon as they are read, as they are wanted at once and often: the hand's,
/// the miracles' and the interface's
constexpr std::array<std::string_view, 1> k_DecodedAheadBanks = {"InGame.sad"};

/// The web game gets each file from the site when the game first reads it. Thus it does not read the voice banks of
/// the species at the start: a bank loads when a creature of its species is in the world (see
/// CreatureAudioSystemInterface::AskForVoiceBanks). The desktop game reads all the banks at the start.
constexpr bool k_HoldsSpeciesVoiceBanks = k_Platform == Platform::Web;

/// For the same reason, the web game does not read the art of the creature species at the start: the animations, the
/// meshes and the files that the creatures paint their skins from. The art of a species loads when the game knows the
/// species (see CreatureArtSystemInterface). The desktop game reads all the art at the start.
constexpr bool k_HoldsCreatureArt = k_Platform == Platform::Web;

/// The bytes of the Creature block of a file of creature animations
std::vector<uint8_t> ReadCreatureBlock(const std::filesystem::path& path, const pack::UnreadBlock& block)
{
	const auto file = Locator::filesystem::value().GetData(path);
	std::vector<uint8_t> bytes(block.size);
	file->seekg(static_cast<std::streamoff>(block.offset));
	file->read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
	if (!*file)
	{
		throw std::runtime_error("Unable to read the Creature block of " + path.string());
	}
	return bytes;
}

/// The header of the Creature block of a body file of a species. Nothing when the file has no such block.
std::optional<morph::MorphHeader> ReadBodyFileHeader(const std::filesystem::path& path)
{
	auto& fileSystem = Locator::filesystem::value();
	pack::PackFile pack;
	const auto stream = fileSystem.GetData(path);
	const auto block =
	    pack.ReadFile(*stream, {"Creature"}) == pack::PackResult::Success ? pack.GetUnreadBlock("Creature") : std::nullopt;
	if (!block.has_value() || block->size < sizeof(morph::MorphHeader))
	{
		return std::nullopt;
	}
	morph::MorphHeader header {};
	stream->clear();
	stream->seekg(static_cast<std::streamoff>(block->offset));
	stream->read(reinterpret_cast<char*>(&header), sizeof(header));
	if (!*stream)
	{
		return std::nullopt;
	}
	return header;
}

/// A name of a mesh of a body file, to the first null character
std::string MeshNameOf(const std::array<char, 0x20>& field)
{
	const std::string_view raw(field.data(), field.size());
	return std::string(raw.substr(0, raw.find(char {})));
}

/// The species of a body file. The name of the file gives it, as in the original game. A file with an unknown name gets
/// the species of the base mesh that it names.
CreatureType SpeciesOfBodyFile(const std::filesystem::path& path, const morph::MorphHeader& header)
{
	const auto species = creature_art::SpeciesOfAnimationFile(path.stem().string());
	return species != CreatureType::Unknown ? species : creature::GetSpeciesFromMeshName(MeshNameOf(header.baseMeshName));
}

/// The seven meshes that each body file of the folder Data/CTR names. The game finds the mesh of each look of a species
/// by these names.
std::vector<creature_art::BodyFileMeshes> ReadBodyFileMeshes(const std::filesystem::path& folder)
{
	auto& fileSystem = Locator::filesystem::value();
	std::vector<creature_art::BodyFileMeshes> files;
	if (!fileSystem.Exists(folder))
	{
		return files;
	}
	fileSystem.Iterate(folder, false, [&files](const std::filesystem::path& path) {
		if (string_utils::LowerCase(path.extension().string()) != ".cbn")
		{
			return;
		}
		const auto header = ReadBodyFileHeader(path);
		if (!header.has_value())
		{
			return;
		}
		auto& file = files.emplace_back();
		file.species = SpeciesOfBodyFile(path, *header);
		file.names.front() = MeshNameOf(header->baseMeshName);
		for (size_t i = 0; i < header->variantMeshNames.size(); ++i)
		{
			file.names.at(i + 1) = MeshNameOf(header->variantMeshNames.at(i));
		}
	});
	return files;
}

/// Holds a creature mesh back from the start. A mesh that the species paints its skins from also registers its file
/// for the skins, which the game holds back too.
void HoldCreatureMesh(const std::string& name, entt::id_type meshId, const std::filesystem::path& path)
{
	auto& resources = Locator::resources::value();
	resources.GetMeshes().Hold(meshId);
	const auto species = creature::GetSpeciesFromMeshName(name);
	if (species == CreatureType::Unknown || !Locator::creatureArtSystem::has_value())
	{
		return;
	}
	auto& art = Locator::creatureArtSystem::value();
	art.HoldSpecies(species);
	const auto look = std::ranges::find_if(creature_art::k_MeshLooks, [species, meshId](auto meshLook) {
		return creature::GetIdFromType(species, meshLook) == meshId;
	});
	if (look == creature_art::k_MeshLooks.end() || !creature_art::PaintsSkinsFrom(*look))
	{
		return;
	}
	auto& files = resources.GetL3DFiles();
	const auto fileId = creature_skin::MeshFileId(name);
	RegisterFile(files, fileId, path, resources::L3DFileLoader::FromDiskTag {}, path);
	if (files.Hold(fileId))
	{
		art.HoldSkinFile(species, *look, fileId);
	}
}

/// In Creature Isle, the file of the mesh of a female creature with the bones of a species. The path is empty for each
/// other species, and in the base game, which has no such file.
std::filesystem::path FemaleMeshOf(CreatureType species)
{
	if (species != creature::k_FemaleSpecies)
	{
		return {};
	}
	auto& fileSystem = Locator::filesystem::value();
	auto path = fileSystem.GetPath<filesystem::Path::Misc>() / fmt::format("{}.l3d", creature::k_FemaleMeshName);
	return fileSystem.Exists(path) ? path : std::filesystem::path {};
}

/// Registers the animations of a species and holds them back from the start. The species comes from the name of the
/// file, thus the game does not read the file until it asks for the species.
void HoldCreatureRig(const std::filesystem::path& path, const std::filesystem::path& specDirectory,
                     const std::filesystem::path& meshDirectory)
{
	const auto species = creature_art::SpeciesOfAnimationFile(path.stem().string());
	const auto bytes = GameFileBytes(path);
	if (species == CreatureType::Unknown || !bytes.has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "No creature species has the animations of {}", path.string());
		return;
	}
	auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto rigId = creature::GetRigId(species);
	rigs.Register(
	    rigId,
	    [path, species, specDirectory, meshDirectory] {
		    pack::PackFile pack;
		    const auto stream = Locator::filesystem::value().GetData(path);
		    const auto block = pack.ReadFile(*stream, {"Creature"}) == pack::PackResult::Success
		                           ? pack.GetUnreadBlock("Creature")
		                           : std::nullopt;
		    if (!block.has_value())
		    {
			    throw std::runtime_error("Unable to read the Creature block of " + path.string());
		    }
		    auto rig =
		        resources::CreatureRigLoader {}(resources::CreatureRigLoader::FromBufferTag {}, ReadCreatureBlock(path, *block),
		                                        specDirectory, meshDirectory, FemaleMeshOf(species));
		    // The name of the file gives the species. A base mesh of a known species must be of the same species.
		    if (const auto named = creature::GetSpeciesFromMeshName(rig->baseMeshName);
		        named != CreatureType::Unknown && named != species)
		    {
			    throw std::runtime_error("The animations of " + path.string() + " are not of the species of the file name");
		    }
		    return rig;
	    },
	    *bytes);
	rigs.Hold(rigId);
	if (Locator::creatureArtSystem::has_value())
	{
		Locator::creatureArtSystem::value().HoldSpecies(species);
	}
}

/// For the base game only, the folder of Creature Isle that it reads the Chicken and the Crocodile from
std::optional<std::filesystem::path> SpeciesFolder()
{
	return Locator::edition::has_value() ? Locator::edition::value().GetSpeciesFolder() : std::nullopt;
}

/// Whether the species is a species of Creature Isle that the base game reads from the folder of Creature Isle: the
/// Chicken or the Crocodile
constexpr bool IsVisitingSpecies(CreatureType species)
{
	return species != CreatureType::Unknown && creature::InfoRow(species) >= k_BaseCreatureSpeciesCount;
}

/// A sub-folder of the folder of Creature Isle, in any letter case
std::filesystem::path IsleSubFolder(const std::filesystem::path& folder, const std::filesystem::path& sub)
{
	return filesystem::FileSystemInterface::PathInAnyCase(folder, sub);
}

/// Registers the creature meshes of the folder. The body files give the ids of the mesh of each look. With no body
/// files, the name of the mesh file gives its species and its look.
void RegisterCreatureMeshes(const std::filesystem::path& folder,
                            const std::unordered_map<std::string, std::vector<entt::id_type>>& meshIdsOfNames)
{
	auto& meshManager = Locator::resources::value().GetMeshes();
	Locator::filesystem::value().Iterate(folder, false, [&meshManager, &meshIdsOfNames](const std::filesystem::path& f) {
		const auto& fileName = f.stem().string();
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading creature mesh: {}", fileName);
		try
		{
			if (string_utils::BeginsWith(fileName, "Hand"))
			{
				return;
			}

			std::vector<entt::id_type> meshIds;
			if (meshIdsOfNames.empty())
			{
				meshIds.push_back(creature::GetIdFromMeshName(fileName));
			}
			else if (const auto found = meshIdsOfNames.find(string_utils::LowerCase(fileName)); found != meshIdsOfNames.end())
			{
				meshIds = found->second;
			}
			else
			{
				SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "No body file names the creature mesh {}", fileName);
			}
			for (const auto meshId : meshIds)
			{
				RegisterFile(meshManager, meshId, f, resources::L3DLoader::FromDiskTag {}, f);
				if constexpr (k_HoldsCreatureArt)
				{
					HoldCreatureMesh(fileName, meshId, f);
				}
			}
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	});
}

/// Registers the meshes of the Chicken and the Crocodile from the folder of Creature Isle. The base game has no files
/// of these species.
void RegisterVisitingSpeciesMeshes(const std::filesystem::path& folder)
{
	const auto bodyFolder = IsleSubFolder(folder, std::filesystem::path("Data") / "CTR");
	const auto meshFolder = IsleSubFolder(folder, std::filesystem::path("Data") / "CreatureMesh");
	std::error_code error;
	if (!std::filesystem::is_directory(bodyFolder, error) || !std::filesystem::is_directory(meshFolder, error))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The folder of Creature Isle has no creature art in \"{}\"",
		                   player_profiles::PathForLog(folder));
		return;
	}
	auto bodies = ReadBodyFileMeshes(bodyFolder);
	std::erase_if(bodies, [](const auto& file) { return !IsVisitingSpecies(file.species); });
	if (bodies.empty())
	{
		return;
	}
	RegisterCreatureMeshes(meshFolder, creature_art::MeshIdsOfNames(bodies));
}

/// The base game adds the creature rows of the Chicken and the Crocodile from the info file of Creature Isle, so that it
/// can load a creature that Creature Isle saved. Without the file, the game refuses a mind file of these species.
void AddVisitingCreatureRows(const std::filesystem::path& folder, info::InfoExtras& extras)
{
	const auto path = IsleSubFolder(folder, std::filesystem::path("Scripts") / "info.dat");
	std::error_code error;
	if (!std::filesystem::is_regular_file(path, error))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"),
		                   "The folder of Creature Isle has no info file. The game refuses a creature file of a Chicken or a "
		                   "Crocodile: {}",
		                   player_profiles::PathForLog(path));
		return;
	}
	InfoFile infoFile;
	const auto isle = infoFile.LoadFromFile(path, info::LayoutOf(edition::Edition::CreatureIsle));
	if (!isle.has_value())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"),
		                   "The game cannot read the info file of Creature Isle. It refuses a creature file of a Chicken or a "
		                   "Crocodile: {}",
		                   player_profiles::PathForLog(path));
		return;
	}
	const auto rows = isle->extras->ExtraCreatureRows();
	extras.AddVisitingCreatureRows(rows);
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "The game read {} creature rows of Creature Isle from {}", rows.size(),
	                   player_profiles::PathForLog(path));
}

/// The folder of the creature voice banks, in the folder of the files of a game
const std::filesystem::path k_CreatureVoiceFolder = std::filesystem::path("Audio") / "SFX" / "Creature";

/// The base game reads each voice bank of a species from the folder of Creature Isle when the base game has no bank of
/// this name. Only the Chicken has such a bank. The other banks, and the bank that all creatures share, stay those of
/// the base game.
void LoadVisitingVoiceBanks(const std::filesystem::path& folder, audio::SoundRequestInterface& audioManager,
                            const std::function<void(const std::filesystem::path&)>& loadSoundPack)
{
	const auto voiceFolder = IsleSubFolder(folder, k_CreatureVoiceFolder);
	std::error_code error;
	if (!std::filesystem::is_directory(voiceFolder, error))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("audio"),
		                   "The folder of Creature Isle has no creature voices. A Chicken from Creature Isle has no voice: {}",
		                   player_profiles::PathForLog(voiceFolder));
		return;
	}
	Locator::filesystem::value().Iterate(voiceFolder, false, [&audioManager, &loadSoundPack](const std::filesystem::path& f) {
		const auto name = string_utils::LowerCase(f.filename().string());
		if (!creature_audio::IsSpeciesVoiceBank(name) || audioManager.GetSoundGroups().contains(name))
		{
			return;
		}
		SPDLOG_LOGGER_INFO(spdlog::get("audio"), "The game reads the voice bank {} of Creature Isle",
		                   player_profiles::PathForLog(f));
		loadSoundPack(f);
	});
}

/// The edition that the game plays. A program with no edition service plays the base game.
edition::Edition GameEdition()
{
	return Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base;
}

/// What the game does to the seam of the pictures of the sky dome. The original Creature Isle joins it, and the base
/// game keeps the files as they are.
sky_dome::Seam SkySeamOf(edition::Edition game)
{
	switch (game)
	{
	case edition::Edition::Base:
		return sky_dome::Seam::AsFile;
	case edition::Edition::CreatureIsle:
		return sky_dome::Seam::Joined;
	}
	return sky_dome::Seam::AsFile;
}

/// Write a warning for each block of a pack that the game cannot read. The game makes the same message and does not
/// show it. The load continues without the blocks.
void LogSegmentsNotRead(const pack::PackFile& pack, std::initializer_list<std::string_view> mainBlocks)
{
	for (const auto name : mainBlocks)
	{
		if (!pack.HasBlock(std::string(name)))
		{
			SPDLOG_LOGGER_WARN(spdlog::get("game"), "Cannot load segment {}", name);
		}
	}
	for (const auto& name : pack.GetSegmentsNotRead())
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "Cannot load segment {}", name);
	}
}
} // namespace

void StartLogs(const std::string& logFile, const LogLevels& levels)
{
	std::function<std::shared_ptr<spdlog::logger>(const std::string&)> createLogger;
	bool fileLog = false;
#ifdef __ANDROID__
	if (!logFile.empty() && logFile == "logcat")
	{
		createLogger = [](const std::string& name) { return spdlog::android_logger_mt(name, "spdlog-android"); };
	}
	else
#endif // __ANDROID__
	{
		if (!logFile.empty() && logFile != "stdout")
		{
			// Every subsystem's logger writes through the one file: each opening the file for itself, their writes
			// overwrote each other's and lines went missing. The sink writes the file on its own thread each second, so
			// that a thread that logs a line does not wait for the disk.
			fileLog = true;
			auto fileSink = logging::BufferedLogSink::ToFile(logFile, std::chrono::seconds(1));
			std::vector<spdlog::sink_ptr> sinks {fileSink};
			// The error reports attach a copy of the log with the names of the players hidden. Their sink writes it.
			if (Locator::errorReports::has_value())
			{
				if (auto reportSink = Locator::errorReports::value().ReportLogSink(); reportSink != nullptr)
				{
					sinks.push_back(std::move(reportSink));
				}
			}
			createLogger = [sinks](const std::string& name) {
				auto logger = std::make_shared<spdlog::logger>(name, sinks.begin(), sinks.end());
				spdlog::register_logger(logger);
				return logger;
			};
		}
		else
		{
			createLogger = [](const std::string& name) { return spdlog::stdout_color_mt(name); };
		}
	}
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; const auto& subsystem : k_LoggingSubsystemStrs)
	{
		// A logger of this name that an earlier user left in the registry would make the new one fail. A test program
		// that runs many tests in one process leaves such loggers.
		spdlog::drop(subsystem.data());
		auto logger = createLogger(subsystem.data());
		logger->set_level(levels.at(i));
		// An error is written out at once, so it is in the file even if the process is then ended from outside, where no
		// crash report can be written
		logger->flush_on(spdlog::level::err);
		++i;
	}
	// Everything else is written out within a second. The file sink does this itself.
	if (!fileLog)
	{
		spdlog::flush_every(std::chrono::seconds(1));
	}
}

bool RegisterWorldData(WorldDataViewInterface& view)
{
	using filesystem::Path;
	auto& fileSystem = Locator::filesystem::value();
	const auto& config = Locator::config::value();
	auto& resources = Locator::resources::value();
	auto& meshManager = resources.GetMeshes();
	auto& textureManager = resources.GetTextures();
	auto& animationManager = resources.GetAnimations();
	auto& levelManager = resources.GetLevels();
	auto& soundManager = resources.GetSounds();
	auto& glowManager = resources.GetGlows();
	auto& camPathManager = resources.GetCameraPaths();

	// The main room's markers of the temples, creatures and challenges on the map, and the creature's room's belts and
	// medals
	std::vector<std::string> icons {"I_citadel_on_map", "I_creature_on_map", "I_challenge_on_map"};
	for (uint32_t i = 0; i < CreatureCaveTrophies::k_IconCount; ++i)
	{
		icons.push_back(CreatureCaveTrophies::IconName(i));
	}
	for (const auto& icon : icons)
	{
		const auto path = fileSystem.GetPath<Path::Citadel>() / "icons" / fmt::format("{}.l3d", icon);
		try
		{
			RegisterFile(meshManager, fmt::format("temple/icons/{}", icon), path, resources::L3DLoader::FromDiskTag {}, path);
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	}

	fileSystem.Iterate(fileSystem.GetPath<Path::Citadel>() / "OutsideMeshes", false,
	                   [&meshManager, &resources](const std::filesystem::path& f) {
		                   const auto extension = string_utils::LowerCase(f.extension().string());
		                   const auto name = fmt::format("temple/{}", string_utils::LowerCase(f.stem().string()));
		                   try
		                   {
			                   if (extension == ".zzz")
			                   {
				                   SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading temple mesh: {}", f.stem().string());
				                   RegisterFile(meshManager, name, f, resources::L3DLoader::FromDiskTag {}, f);
				                   // The temple's outside is blended from the temple meshes, into the first temple's,
				                   // and its worship sites wear its skin
				                   if (name.starts_with("temple/b_temple") || name.starts_with("temple/b_first_temple") ||
				                       name == "temple/b_worship_l3d")
				                   {
					                   RegisterFile(resources.GetL3DFiles(), name, f, resources::L3DFileLoader::FromDiskTag {},
					                                f);
				                   }
			                   }
			                   else if (extension == ".16b")
			                   {
				                   // And its texture from these, from evil to neutral to good
				                   RegisterFile(resources.GetBitmaps(), name, f, resources::Bitmap16BLoader::FromDiskTag {}, f);
			                   }
		                   }
		                   catch (std::runtime_error& err)
		                   {
			                   SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		                   }
	                   });

	view.StartupStep("temple outside meshes");

	// What things are made of, for the physics; without the file every material is zero, as in the game
	if (const auto constants = fileSystem.GetPath<filesystem::Path::Data>() / "PhysicsConstants.txt";
	    fileSystem.Exists(constants))
	{
		resources.GetPhysicsMaterials().Load(physics::k_MaterialsId.value(), resources::PhysicsMaterialsLoader::FromDiskTag {},
		                                     constants);
	}
	else
	{
		resources.GetPhysicsMaterials().Load(physics::k_MaterialsId.value(), resources::PhysicsMaterialsLoader::EmptyTag {});
	}
	// The sheet the physics' dust puffs are drawn from
	for (const auto* name : {"blobs", "blobsa"})
	{
		if (const auto sheet = fileSystem.GetPath<filesystem::Path::Data>() / fmt::format("{}.raw", name);
		    fileSystem.Exists(sheet))
		{
			// Loaded with its alpha by the game, so both keep four bits a channel
			LoadRawTexture(textureManager, fmt::format("raw/{}", name), sheet, graphics::texel_depth::Depth::FourBits);
		}
	}

	// The land's light is built from this every frame
	if (const auto palette = fileSystem.GetPath<filesystem::Path::WeatherSystem>() / "palette.raw"; fileSystem.Exists(palette))
	{
		resources.GetLandLightPalettes().Load(LandLightPalette::k_Id.value(), resources::LandLightPaletteLoader::FromDiskTag {},
		                                      palette);
	}

	view.StartupStep("physics materials, dust sheets and land palette");
	fileSystem.Iterate( //
	    fileSystem.GetPath<filesystem::Path::Citadel>() / "engine", false,
	    [&meshManager, &glowManager, &fileSystem, &config](const std::filesystem::path& f) {
		    if (f.extension() == ".zzz")
		    {
			    // At the lowest detail the rooms are built from their low meshes, which have no light maps. Only one of
			    // the two is loaded: both together are more meshes than the renderer holds.
			    const auto stem = f.stem().string();
			    const bool lightmaps = config.detail.templeLightmaps;
			    const auto lowMesh = f.parent_path() / (temple_room_meshes::LowName(stem) + f.extension().string());
			    const auto name = temple_room_meshes::LoadedName(stem, lightmaps, fileSystem.Exists(lowMesh));
			    if (!name.has_value())
			    {
				    return;
			    }
			    SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading interior temple mesh: {} as {}", stem, *name);
			    try
			    {
				    RegisterFile(meshManager, fmt::format("temple/interior/{}", *name), f, resources::L3DLoader::FromDiskTag {},
				                 f);
			    }
			    catch (std::runtime_error& err)
			    {
				    SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
			    }
		    }
		    else if (f.extension() == ".glw")
		    {
			    SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading interior temple glows: {}", f.stem().string());
			    try
			    {
				    RegisterFile(glowManager, fmt::format("temple/interior/glow/{}", f.stem().string()), f,
				                 resources::LightLoader::FromDiskTag {}, f);
			    }
			    catch (std::runtime_error& err)
			    {
				    SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
			    }
		    }
	    });

	view.StartupStep("temple interior meshes and glows");
	// The pack is kept by the loads of its meshes and textures until the last of them has run
	const auto pack = std::make_shared<pack::PackFile>();

	const auto packPath = fileSystem.GetPath<Path::Data>() / "AllMeshes.g3d";
	auto packResult = pack->ReadFile(*fileSystem.GetData(packPath));
	if (packResult != pack::PackResult::Success)
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("game"), "Unable to load AllMeshes.g3d: {}", pack::ResultToStr(packResult));
		return false;
	}
	LogSegmentsNotRead(*pack, {"INFO", "MESHES"});

	view.StartupStep("mesh pack read");
	// The packs of the edition give each model and animation its game number
	const auto& numbers = pack_numbers::PackNumbersOf(GameEdition());
	const auto& meshes = pack->GetMeshes();
	for (uint32_t i = 0; i < meshes.size(); ++i)
	{
		// A mesh with an offset outside the MESHES block stays out of the cache
		if (meshes[i].empty())
		{
			continue;
		}
		const auto model = pack_numbers::GameModel(numbers, i);
		meshManager.Register(
		    static_cast<MeshId>(model),
		    [pack, i, packPath, name = std::string(pack_numbers::ModelName(numbers, model))] {
			    auto mesh = resources::L3DLoader {}(resources::L3DLoader::FromBufferTag {}, name, pack->GetMesh(i));
			    // After a restore of the graphics device the mesh reads the pack again
			    mesh->SetFileSource([packPath, i](resources::Rereads& rereads) {
				    const auto* again = rereads.Pack(packPath);
				    return again != nullptr && i < again->GetMeshes().size() ? again->GetMesh(i) : std::vector<uint8_t> {};
			    });
			    return mesh;
		    },
		    meshes[i].size());
	}

	view.StartupStep("mesh pack meshes");
	// The lowest detail levels draw each texture's own low resolution picture, where the pack has one
	const bool lowTextures = Locator::config::value().detail.lowResTextures;
	for (const auto& [name, g3dTexture] : pack->GetTextures())
	{
		const auto low = pack->GetLowTextures().find(name);
		const bool lowPicture = lowTextures && low != pack->GetLowTextures().end();
		const auto* picture = lowPicture ? &low->second : &g3dTexture;
		textureManager.Register(
		    g3dTexture.header.id,
		    [pack, name, picture, packPath, lowPicture] {
			    auto texture = resources::Texture2DLoader {}(resources::Texture2DLoader::FromPackTag {}, name, *picture);
			    // After a restore of the graphics device the texture reads the pack again
			    texture->SetTexelSource([packPath, name, lowPicture](resources::Rereads& rereads) {
				    const auto* again = rereads.Pack(packPath);
				    if (again == nullptr)
				    {
					    return std::vector<uint8_t> {};
				    }
				    const auto& pictures = lowPicture ? again->GetLowTextures() : again->GetTextures();
				    const auto it = pictures.find(name);
				    return it != pictures.end() ? it->second.ddsData : std::vector<uint8_t> {};
			    });
			    return texture;
		    },
		    picture->ddsData.size());
	}

	view.StartupStep("mesh pack textures");
	pack::PackFile animationPack;
	packResult = animationPack.ReadFile(*fileSystem.GetData(fileSystem.GetPath<Path::Data>() / "AllAnims.anm"));
	if (packResult != pack::PackResult::Success)
	{
		SPDLOG_LOGGER_CRITICAL(spdlog::get("game"), "Unable to load AllAnims.anm: {}", pack::ResultToStr(packResult));
		return false;
	}
	LogSegmentsNotRead(animationPack, {"Body"});

	const auto& animations = animationPack.GetAnimations();
	// TODO (#749) use std::views::enumerate
	for (size_t i = 0; i < animations.size(); i++)
	{
		// An animation with no keyframes block stays out of the cache
		if (!animations[i].empty())
		{
			const auto clip = pack_numbers::GameAnimation(numbers, static_cast<int32_t>(i));
			animationManager.Load(resources::HashIdentifier(static_cast<uint32_t>(clip)),
			                      resources::L3DAnimLoader::FromBufferTag {}, animations[i]);
		}
	}
	view.StartupStep("animation pack");
	// The game stops one of the packed clips playing round and round as it loads them
	if (constexpr uint32_t k_HeldOnceClip = 323; animationManager.Contains(resources::HashIdentifier(k_HeldOnceClip)))
	{
		animationManager.Handle(resources::HashIdentifier(k_HeldOnceClip))->StopLooping();
	}
	// The sounds placed on the frames of the people's, animals' and birds' clips
	if (const auto sounds = fileSystem.GetPath<Path::Data>() / "SmallSounds.SAS"; fileSystem.Exists(sounds))
	{
		resources.GetClipSounds().Load(audio::clip_sounds::k_TableId.value(), resources::ClipSoundsLoader::FromDiskTag {},
		                               sounds);
	}
	else
	{
		resources.GetClipSounds().Load(audio::clip_sounds::k_TableId.value(), resources::ClipSoundsLoader::EmptyTag {});
	}
	{
		// Each name's sounds go to the first packed clip bearing it
		// The list goes in the order of the game numbers of the clips
		const auto clipCount = std::max(static_cast<uint32_t>(animations.size()), pack_numbers::GameAnimationCount(numbers));
		std::vector<std::string_view> packNames;
		packNames.reserve(clipCount);
		for (uint32_t i = 0; i < clipCount; ++i)
		{
			const auto clip = animationManager.Handle(resources::HashIdentifier(i));
			// NOLINTNEXTLINE(readability-redundant-string-cstr): The name can hold a null character, and the view stops there.
			packNames.emplace_back(clip ? std::string_view(clip->GetName().c_str()) : std::string_view {});
		}
		resources.GetClipSounds().Handle(audio::clip_sounds::k_TableId.value())->Attach(packNames);
	}

	view.StartupStep("clip sounds");
	// The body files of the species name the mesh of each look. A mesh that no body file names is not a mesh of a
	// species. With no body files, the name of the mesh file gives its species and its look.
	const auto meshIdsOfNames = creature_art::MeshIdsOfNames(ReadBodyFileMeshes(fileSystem.GetPath<Path::Data>() / "CTR"));
	RegisterCreatureMeshes(fileSystem.GetPath<Path::CreatureMesh>(), meshIdsOfNames);
	// The base game also registers the meshes of the Chicken and the Crocodile of Creature Isle, when it found them
	if (const auto folder = SpeciesFolder(); folder.has_value())
	{
		RegisterVisitingSpeciesMeshes(*folder);
	}

	// In Creature Isle, a female creature has a mesh of its own and the skins of the file of that mesh
	if (const auto path = FemaleMeshOf(creature::k_FemaleSpecies); !path.empty())
	{
		RegisterFile(meshManager, creature::k_FemaleMeshId, path, resources::L3DLoader::FromDiskTag {}, path);
		RegisterFile(Locator::resources::value().GetL3DFiles(), creature_skin::MeshFileId(creature::k_FemaleMeshName), path,
		             resources::L3DFileLoader::FromDiskTag {}, path);
	}

	view.StartupStep("creature meshes");
	fileSystem.Iterate(fileSystem.GetPath<Path::Symbols>(), false, [&camPathManager](const std::filesystem::path& f) {
		if (f.extension() != ".cam")
		{
			return;
		}
		const auto& fileName = f.stem().string();
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading symbol cam: {}", fileName);
		const auto pathId = fmt::format("symbol/{}", fileName);
		try
		{
			camPathManager.Load(pathId, resources::CameraPathLoader::FromDiskTag {}, f);
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	});

	fileSystem.Iterate(fileSystem.GetPath<Path::CitadelEngine>(), false, [&camPathManager](const std::filesystem::path& f) {
		if (f.extension() != ".cam")
		{
			return;
		}
		const auto& fileName = f.stem().string();
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading interior temple cam: {}", fileName);
		const auto pathId = fmt::format("temple/{}", fileName);
		try
		{
			camPathManager.Load(pathId, resources::CameraPathLoader::FromDiskTag {}, f);
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	});

	// The scripts' cameras and the camera zone files are read with the other resources, not in the turn of the script
	// that first asks for them
	if (const auto edits = fileSystem.GetPath<Path::Data>() / "camera.edt"; fileSystem.Exists(edits))
	{
		resources.GetCameraEdits().RegisterLoad(camera_edits::k_FileId.value(), 0, resources::CameraEditLoader::FromDiskTag {},
		                                        edits);
	}
	if (const auto zones = fileSystem.GetPath<Path::Data>() / "Zones"; fileSystem.Exists(zones))
	{
		auto& zoneManager = resources.GetCameraZones();
		fileSystem.Iterate(zones, false, [&zoneManager](const std::filesystem::path& f) {
			if (string_utils::LowerCase(f.extension().string()) == ".exc")
			{
				zoneManager.RegisterLoad(camera_zones::FileId(f.filename().string()), 0,
				                         resources::CameraZoneLoader::FromDiskTag {}, f);
			}
		});
	}

	// The films that the scripts start are read with the other resources too
	if (Locator::videoSystem::has_value())
	{
		Locator::videoSystem::value().RegisterScriptFilms();
	}

	view.StartupStep("camera paths");
	// Load loose one-off assets
	{
		using AFromDiskTag = resources::L3DAnimLoader::FromDiskTag;
		animationManager.Load("coffre", AFromDiskTag {}, fileSystem.GetPath<Path::Misc>() / "coffre.anm");

		using LFromDiskTag = resources::L3DLoader::FromDiskTag;
		meshManager.Load("hand", LFromDiskTag {}, fileSystem.GetPath<Path::CreatureMesh>() / "Hand_Boned_Base2.l3d");
		view.StartupStep("hand mesh");
		view.LoadHandAnimation();
		view.StartupStep("hand animations");
		LoadCreatureRigs();
		view.StartupStep("creature rigs");
		Locator::advisorSystem::value().Load();
		const auto registerMesh = [&meshManager](auto id, const std::filesystem::path& path) {
			RegisterFile(meshManager, id, path, LFromDiskTag {}, path);
		};
		registerMesh("coffre", fileSystem.GetPath<Path::Misc>() / "coffre.l3d");
		// The closed reward chest
		if (const auto path = fileSystem.GetPath<Path::Misc>() / "chest0.l3d"; fileSystem.Exists(path))
		{
			registerMesh("misc/chest0", path);
		}
		// The collar the citadel's leash posts are drawn with
		if (const auto path = fileSystem.GetPath<Path::Misc>() / "leash.l3d"; fileSystem.Exists(path))
		{
			registerMesh("misc/leash", path);
		}
		// The eyes every creature is drawn with
		for (const auto& [id, file] : {std::pair {ecs::components::CreatureEyes::k_EyeballMeshId, "Eyeball.l3d"},
		                               std::pair {ecs::components::CreatureEyes::k_EyelidMeshId, "Eyelid.l3d"}})
		{
			if (const auto path = fileSystem.GetPath<Path::Data>() / file; fileSystem.Exists(path))
			{
				registerMesh(id, path);
			}
		}
		// In Creature Isle, the gold band that a creature of the Brotherhood wears. The base game does not have the file.
		if (const auto path = fileSystem.GetPath<Path::Misc>() / "fille.l3d"; fileSystem.Exists(path))
		{
			registerMesh(creature_mark_looks::k_BandMeshId, path);
		}
		registerMesh("cone", fileSystem.GetPath<Path::Data>() / "cone.l3d");
		registerMesh("marker", fileSystem.GetPath<Path::Data>() / "marker.l3d");
		registerMesh("river", fileSystem.GetPath<Path::Data>() / "river.l3d");
		registerMesh("river2", fileSystem.GetPath<Path::Data>() / "river2.l3d");
		registerMesh("metre_sphere", fileSystem.GetPath<Path::Data>() / "metre_sphere.l3d");
		// The sky: its dome, with the dome's pictures, the sun and the moon
		using SkyArchetype = ecs::archetypes::SkyArchetype;
		registerMesh(SkyArchetype::k_DomeMeshId.value(), fileSystem.GetPath<Path::WeatherSystem>() / "sky.l3d");
		{
			std::vector<std::filesystem::path> pictures;
			for (const auto& file : sky_dome::PictureFiles())
			{
				pictures.push_back(fileSystem.GetPath<Path::WeatherSystem>() / file);
			}
			const auto seamStep = SkySeamOf(GameEdition()) == sky_dome::Seam::Joined
			                          ? resources::Texture2DLoader::BitmapStep(&sky_dome::JoinSeam)
			                          : resources::Texture2DLoader::BitmapStep {};
			textureManager.Load(SkyArchetype::k_DomeTextureId.value(), resources::Texture2DLoader::FromBitmapLayersTag {},
			                    "Sky", pictures, sky_dome::k_Rows, seamStep);
		}
		// The optional pack of larger sky pictures in the profile folder, which only the debug menu shows. With no
		// folder, the game loads nothing more.
		if (Locator::profileFolderSystem::has_value() && !textureManager.Contains(SkyArchetype::k_PackDomeTextureId.value()))
		{
			const auto profile = Locator::profileFolderSystem::value().GetFolder();
			const auto skyPack =
			    profile.has_value() ? *profile / sky_picture_pack::FolderOf(GameEdition()) : std::filesystem::path {};
			if (profile.has_value() && std::filesystem::is_directory(skyPack))
			{
				try
				{
					textureManager.Load(SkyArchetype::k_PackDomeTextureId.value(),
					                    resources::Texture2DLoader::FromSkyPackTag {}, "SkyPack", skyPack);
					SPDLOG_LOGGER_INFO(spdlog::get("game"), "The sky pack in {} loaded", skyPack.string());
				}
				catch (const std::exception& error)
				{
					SPDLOG_LOGGER_WARN(spdlog::get("game"), "The sky pack in {} did not load: {}", skyPack.string(),
					                   error.what());
				}
			}
		}
		registerMesh(SkyArchetype::k_SunMeshId.value(), fileSystem.GetPath<Path::WeatherSystem>() / "sun.l3d");
		registerMesh(SkyArchetype::k_MoonMeshId.value(), fileSystem.GetPath<Path::WeatherSystem>() / "moon.l3d");
		registerMesh(ecs::components::Mist::k_MeshId, fileSystem.GetPath<Path::Landscape>() / "mist.l3d");
		// The globe of a one-shot miracle and its band. The world measures the globe from its model, for the paths and the
		// physics, so each computer reads the models with the world, also a computer that draws no frame.
		using OneOffSpellSeed = ecs::components::OneOffSpellSeed;
		registerMesh(OneOffSpellSeed::k_MeshId.value(), fileSystem.GetPath<Path::Data>() / OneOffSpellSeed::k_MeshFile);
		registerMesh(OneOffSpellSeed::k_RingMeshId.value(), fileSystem.GetPath<Path::Data>() / OneOffSpellSeed::k_RingMeshFile);

		using CFromDiskTag = resources::CameraPathLoader::FromDiskTag;
		camPathManager.Load("cam", CFromDiskTag {}, fileSystem.GetPath<Path::Data>() / "cam.cam");
		camPathManager.Load("flying", CFromDiskTag {}, fileSystem.GetPath<Path::Data>() / "flying.cam");
	}

	view.StartupStep("one-off meshes");
	// The info tables come before the game's interface, whose tooltips take their priorities and times from them
	{
		// The edition selects the layout of the file one time. The systems then read the info struct and its extras.
		const auto gameEdition = GameEdition();
		InfoFile infoFile;
		auto result = infoFile.LoadFromFile(Locator::filesystem::value().GetPath<filesystem::Path::Scripts>() / "info.dat",
		                                    info::LayoutOf(gameEdition));
		if (!result)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Failed to load game info data.");
			return false;
		}
		// The base game also keeps the creature rows of the Chicken and the Crocodile, when it found the files of Creature
		// Isle. The count of the species of the game does not change.
		if (const auto folder = SpeciesFolder(); folder.has_value())
		{
			AddVisitingCreatureRows(*folder, *result->extras);
		}
		Locator::infoConstants::reset(result->constants.release());
		Locator::infoExtras::reset(result->extras.release());
	}
	// The tables of the creatures' minds come only from the info tables. The game makes them here, so that the first
	// creature of the first turn of a land does not make them.
	if (Locator::creatureMindSystem::has_value())
	{
		std::ignore = Locator::creatureMindSystem::value().GetTables();
	}

	view.StartupStep("info tables");
	// The current profile's own pictures take the places of their designs from the start
	std::ignore = ReadTattooPictures();
	// The game's menu, made by the view, which gives the texts of the game; none with no view
	const auto* texts = view.MakeInterface();

	view.StartupStep("game interface");
	// TODO(raffclar): #400: Parse level files within the resource loader
	// TODO(raffclar): #405: Determine campaign levels from the challenge script file
	// Load the campaign levels
	fileSystem.Iterate(fileSystem.GetPath<Path::Scripts>(), false, [&levelManager](const std::filesystem::path& f) {
		const auto& name = f.stem().string();
		if (f.extension() != ".txt" || name.rfind("InfoScript", 0) != std::string::npos)
		{
			return;
		}
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading campaign level: {}", f.stem().string());
		try
		{
			if (Level::IsLevelFile(f))
			{
				levelManager.Load(fmt::format("campaign/{}", name), resources::LevelLoader::FromDiskTag {}, f,
				                  Level::LandType::Campaign);
			}
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	});
	// Load Playgrounds
	// Attempt to load additional levels as playgrounds
	fileSystem.Iterate(fileSystem.GetPath<Path::Playgrounds>(), false, [&levelManager](const std::filesystem::path& f) {
		if (f.extension() != ".txt")
		{
			return;
		}
		const auto& name = f.stem().string();
		if (levelManager.Contains(fmt::format("playgrounds/{}", name)))
		{
			// Already added
			return;
		}

		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading custom level: {}", f.stem().string());
		try
		{
			if (Level::IsLevelFile(f))
			{
				levelManager.Load(fmt::format("playgrounds/{}", name), resources::LevelLoader::FromDiskTag {}, f,
				                  Level::LandType::Skirmish);
			}
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	});

	view.StartupStep("level list");
	// Load all sound packs in the Audio directory
	auto& audioManager = Locator::sounds::value();
	const bool playsSamples = view.PlaysSoundSamples();
	const auto loadSoundPack = [&audioManager, &soundManager, &fileSystem, playsSamples](const std::filesystem::path& f) {
		if (f.extension() != ".sad")
		{
			return;
		}

		// Only the samples' headers are read now: each sample is read from the file when it is wanted
		pack::PackFile soundPack;
		SPDLOG_LOGGER_DEBUG(spdlog::get("audio"), "Opening sound pack {}", f.filename().string());
		auto result = soundPack.ReadFile(*fileSystem.GetData(f), {"LHAudioWaveData"});
		const auto waveData = soundPack.GetUnreadBlock("LHAudioWaveData");
		if (result == pack::PackResult::Success && soundPack.HasBlock("LHAudioBankSampleTable") && !waveData.has_value())
		{
			result = pack::PackResult::ErrMissingAudioWaveDataBlock;
		}
		const auto& audioHeaders = soundPack.GetAudioSampleHeaders();
		// As when the whole pack is read, a sample beyond the wave data spoils the pack
		if (result == pack::PackResult::Success && waveData.has_value() &&
		    std::ranges::any_of(audioHeaders, [&waveData](const pack::AudioBankSampleHeader& header) {
			    return static_cast<uint64_t>(header.offset) + header.size > waveData->size;
		    }))
		{
			result = pack::PackResult::ErrFileTooSmall;
		}
		if (result != pack::PackResult::Success)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Unable to load sound pack {}: {}", f.filename().string(),
			                    pack::ResultToStr(result));
			return;
		}

		if (audioHeaders.empty())
		{
			SPDLOG_LOGGER_WARN(spdlog::get("audio"), "Empty sound pack found for {}. Skipping", f.filename().string());
			return;
		}
		auto soundName = std::filesystem::path(audioHeaders[0].name.data());

		auto groupName = f.filename().string();

		// A hacky way of detecting if the sound is music as all music sounds end with "mpg"
		if (soundName.extension() == ".mpg")
		{
			auto buffers = std::queue<std::vector<uint8_t>>();
			auto packName = f.string();
			audioManager.AddMusicEntry(packName);
		}
		else
		{
			audioManager.CreateSoundGroup(groupName);
			const bool decodeAhead = std::ranges::find(k_DecodedAheadBanks, groupName) != k_DecodedAheadBanks.end();
			using BankSample = resources::SoundLoader::BankSample;
			const auto keep = !playsSamples ? BankSample::Length : (decodeAhead ? BankSample::Decoded : BankSample::Bytes);
			const bool held = k_HoldsSpeciesVoiceBanks && creature_audio::IsSpeciesVoiceBank(groupName);
			for (const auto& audioHeader : audioHeaders)
			{
				soundName = std::filesystem::path(audioHeader.name.data());
				// Banks have gaps between their samples, which are skipped without skipping the samples after them
				if (audioHeader.size == 0)
				{
					SPDLOG_LOGGER_DEBUG(spdlog::get("audio"), "Empty sound buffer found for {}/{}. Skipping", groupName,
					                    audioHeader.id);
					continue;
				}

				const auto stringId = fmt::format("{}/{}", groupName, audioHeader.id);
				const entt::id_type id = entt::hashed_string(stringId.c_str());
				SPDLOG_LOGGER_DEBUG(spdlog::get("audio"), "Registering sound {}: {}", stringId, audioHeader.name.data());
				soundManager.RegisterLoad(id, audioHeader.size, resources::SoundLoader::FromBankFileTag {}, f, waveData->offset,
				                          audioHeader, keep);
				if (held)
				{
					soundManager.Hold(id);
				}
				audioManager.AddToSoundGroup(groupName, id);
			}

			// What the bank plays for things happening in the game, such as trees rustling
			if (soundPack.HasBlock("LHAudioAnimArrayTable") && soundPack.HasBlock("LHAudioWaveNumTable"))
			{
				if (auto effects = audio::AnimEffectTable::Parse(soundPack.GetBlock("LHAudioAnimArrayTable"),
				                                                 soundPack.GetBlock("LHAudioWaveNumTable")))
				{
					audioManager.AddAnimEffects(groupName, std::move(*effects));
				}
				else
				{
					SPDLOG_LOGGER_WARN(spdlog::get("audio"), "Malformed animation effects in sound pack {}",
					                   f.filename().string());
				}
			}
		}
	};
	fileSystem.Iterate(fileSystem.GetPath<Path::Audio>(), true, loadSoundPack);
	// The base game also reads the voice bank of the Chicken from the folder of Creature Isle. The Crocodile uses the
	// bank of the tortoise, which the base game has.
	if (const auto folder = SpeciesFolder(); folder.has_value())
	{
		LoadVisitingVoiceBanks(*folder, audioManager, loadSoundPack);
	}

	// Which sample of the speech banks says each help text, for the lines the scripts have spoken
	if (texts != nullptr)
	{
		auto& sounds = Locator::resources::value().GetSounds();
		std::array<std::vector<audio::SpeechBankSample>, audio::k_SpeechBankFiles.size()> banks;
		for (const auto& [groupName, group] : audioManager.GetSoundGroups())
		{
			const auto bank = std::ranges::find_if(audio::k_SpeechBankFiles, [&groupName](std::string_view file) {
				return string_utils::LowerCase(std::string(file)) == string_utils::LowerCase(groupName);
			});
			if (bank == audio::k_SpeechBankFiles.end())
			{
				continue;
			}
			auto& samples = banks.at(static_cast<size_t>(std::distance(audio::k_SpeechBankFiles.begin(), bank)));
			for (const auto id : group.sounds)
			{
				const auto& sound = *sounds.Handle(id);
				samples.push_back({.sample = static_cast<uint32_t>(sound.id), .file = sound.name, .sound = id});
			}
		}
		Locator::helpSpeechSystem::value().SetTable(audio::HelpSpeechTable(texts->GetHelpNames(), banks));
		// The scripts' dialogue, its text sized for the screen it starts on
		const int screenHeight = Locator::windowing::has_value() ? Locator::windowing::value().GetSize().y : 0;
		Locator::helpTextSystem::value().Start(*texts, screenHeight);
		// What the dialogue changing hands does to the advisors and the texts
		Locator::dialogueControlSystem::value().SetHooks({
		    .sendSpiritsHome = [](bool helpScript) { ecs::systems::SendAdvisorsHome(helpScript); },
		    .taken = []() { Locator::helpTextSystem::value().ClearAllText(); },
		    .released =
		        [](bool helpScript) {
			        // They fly home, are cut short in what they say, are sent home as the script would, and the texts go
			        ecs::systems::SendAdvisorsHome(false);
			        Locator::helpTextSystem::value().InterruptAdvisors();
			        ecs::systems::SendAdvisorsHome(helpScript);
			        Locator::helpTextSystem::value().ClearAllText();
		        },
		});
	}

	view.StartupStep("sound and music banks");
	// The web game draws a stand-in until a streamed texture arrives
	TextureStandIns standIns;
	if constexpr (streamed_art::k_StreamsRawTextures)
	{
		standIns.colour =
		    resources::Texture2DLoader {}(resources::Texture2DLoader::StandInTag {}, streamed_art::TextureKind::Colour);
		standIns.alpha =
		    resources::Texture2DLoader {}(resources::Texture2DLoader::StandInTag {}, streamed_art::TextureKind::Alpha);
	}
	// The textures with an alpha that only the draw uses: the leashes of the temple, the marks that the vortices leave
	// on the ground, the flow over the glowing hand, and the sheets of the gestures' pictures and of the dots
	RegisterDrawnTextureWithAlpha(textureManager, ecs::components::LeashPost::k_TextureId, "leash", graphics::Wrapping::Repeat,
	                              standIns);
	for (const auto& textures : ecs::components::Vortex::k_GroundTextures)
	{
		RegisterDrawnTextureWithAlpha(textureManager, textures.hole, textures.holeFile, graphics::Wrapping::Repeat, standIns);
		RegisterDrawnTextureWithAlpha(textureManager, textures.ring, textures.ringFile, graphics::Wrapping::Repeat, standIns);
	}
	RegisterDrawnTextureWithAlpha(textureManager, ecs::components::Hand::k_FlowTextureId, "S_Hand_Flow",
	                              graphics::Wrapping::Repeat, standIns);
	for (size_t i = 0; i < gesture_hints::k_GestureSheetIds.size(); ++i)
	{
		RegisterDrawnTextureWithAlpha(textureManager, gesture_hints::k_GestureSheetIds.at(i),
		                              gesture_hints::k_GestureSheetFiles.at(i), graphics::Wrapping::ClampEdge, standIns);
	}
	RegisterDrawnTextureWithAlpha(textureManager, gesture_hints::k_DotSheetId, gesture_hints::k_DotSheetFile,
	                              graphics::Wrapping::ClampEdge, standIns);
	// In Creature Isle, the textures of the creature spells' layers. Only the data of Creature Isle has them.
	for (const auto& map :
	     {creature_spell_looks::k_TrailMap, creature_spell_looks::k_FlashMap, creature_spell_looks::k_PulseMap})
	{
		RegisterDrawnTextureWithAlpha(textureManager, map.id, map.file, graphics::Wrapping::ClampEdge, standIns);
	}
	// The sea's texture, its colours and alpha together
	try
	{
		// The lowest detail levels load the sea's picture at half its size
		textureManager.Load(sea_texture::k_Id.value(), resources::Texture2DLoader::FromDiskWithAlphaTag {},
		                    fileSystem.GetPath<Path::Textures>() / sea_texture::k_ColourFile,
		                    fileSystem.GetPath<Path::Textures>() / sea_texture::k_AlphaFile, sea_texture::k_Side,
		                    Locator::config::value().detail.lowResTextures);
	}
	catch (std::runtime_error& err)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
	}
	// Each texture is kept at the depth the game keeps it: colours with an alpha file and the alphas four bits a channel,
	// colours without one five bits a channel, and the small pictures the game reads as numbers as they are
	std::vector<std::filesystem::path> rawFiles;
	std::unordered_set<std::string> rawStems;
	fileSystem.Iterate(fileSystem.GetPath<Path::Textures>(), false, [&rawFiles, &rawStems](const std::filesystem::path& f) {
		// The game ships a grey ice map it never loads, cut short of a whole texture
		constexpr std::string_view k_UnusedTexture = "s_iceenvmapgrey.raw";
		if (string_utils::LowerCase(f.extension().string()) == ".raw" &&
		    string_utils::LowerCase(f.filename().string()) != k_UnusedTexture)
		{
			rawFiles.push_back(f);
			rawStems.insert(string_utils::LowerCase(f.stem().string()));
		}
	});
	for (const auto& f : rawFiles)
	{
		// The people's shadow is a grey picture the game draws as an alpha
		constexpr std::string_view k_GreyAlpha = "human_shadow";
		const auto stem = string_utils::LowerCase(f.stem().string());
		const bool isAlpha = stem == k_GreyAlpha || (stem.ends_with('a') && rawStems.contains(stem.substr(0, stem.size() - 1)));
		const auto bytes = GameFileBytes(f);
		if (!bytes)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Can't find {}", f.generic_string());
			continue;
		}
		const auto kind = graphics::texel_depth::Classify(*bytes, rawStems.contains(stem + "a"), isAlpha);
		SPDLOG_LOGGER_DEBUG(spdlog::get("game"), "Loading raw texture: {}", f.stem().string());
		try
		{
			const auto name = fmt::format("raw/{}", f.stem().string());
			const auto depth = graphics::texel_depth::DepthOf(kind);
			if (HalvedAtThisDetail(f))
			{
				// At half its size along each side the texture has a quarter of the bytes of the file
				textureManager.RegisterLoad(name, *bytes / 4, resources::Texture2DLoader::FromDiskHalvedTag {}, f, depth);
			}
			else
			{
				textureManager.RegisterLoad(name, *bytes, resources::Texture2DLoader::FromDiskTag {}, f, depth);
			}
			if constexpr (streamed_art::k_StreamsRawTextures)
			{
				if (streamed_art::Streams(*bytes))
				{
					textureManager.Stream(resources::HashIdentifier(name), isAlpha ? standIns.alpha : standIns.colour);
				}
			}
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	}

	view.StartupStep("raw textures");
	// The texture every creature's hair is drawn with, and its alpha beside it
	for (const auto& [id, name] : {std::pair {ecs::components::CreatureHair::k_TextureId, "C_Ape_Hair.raw"},
	                               std::pair {ecs::components::CreatureHair::k_AlphaTextureId, "C_Ape_Haira.raw"}})
	{
		const auto path = fileSystem.GetPath<Path::Data>() / name;
		if (!fileSystem.Exists(path))
		{
			continue;
		}
		try
		{
			// The game loads the hair with its alpha, so both keep four bits a channel
			LoadRawTexture(textureManager, id, path, graphics::texel_depth::Depth::FourBits);
		}
		catch (std::runtime_error& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
		}
	}

	// What creatures' tattoos and marks are painted with
	LoadCreatureSkinArt();

	// The noise that makes the snow's edges on the land ragged
	try
	{
		textureManager.Load(snow_cover::k_NoiseTextureId.value(), resources::Texture2DLoader::FromDiskTag {},
		                    fileSystem.GetPath<Path::WeatherSystem>() / "snowmap.raw");
	}
	catch (std::runtime_error& err)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
	}
	view.StartupStep("hair, skin art and snow textures");

	// Everything registered is loaded on the loading threads from now on, while the first land is made: what the land
	// needs before its turn comes is loaded there and then
	resources.PrefetchAll();
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "{} resources registered to be loaded", resources.PendingCount());

	return true;
}

void LoadCreatureRigs()
{
	auto& fileSystem = Locator::filesystem::value();
	const auto directory = fileSystem.GetPath<filesystem::Path::Data>() / "CTR";
	const auto specPath = fileSystem.GetPath<filesystem::Path::Data>() / "ctrspec27.txt";
	if (!fileSystem.Exists(specPath))
	{
		SPDLOG_LOGGER_WARN(spdlog::get("game"), "The creatures are not animated: {} is missing", specPath.string());
		return;
	}
	const auto specDirectory = fileSystem.FindPath(specPath).parent_path();
	auto& rigs = Locator::resources::value().GetCreatureRigs();
	// The rigs of a folder. For the folder of Creature Isle, the base game takes only the species that it has no files of.
	const auto registerFrom = [&](const std::filesystem::path& rigFolder, const std::filesystem::path& specFolder,
	                              const std::filesystem::path& meshDirectory, bool onlyVisiting) {
		fileSystem.Iterate(rigFolder, false, [&](const std::filesystem::path& path) {
			if (string_utils::LowerCase(path.extension().string()) != ".cbn")
			{
				return;
			}
			if (onlyVisiting && !IsVisitingSpecies(creature_art::SpeciesOfAnimationFile(path.stem().string())))
			{
				return;
			}
			if constexpr (k_HoldsCreatureArt)
			{
				HoldCreatureRig(path, specFolder, meshDirectory);
				return;
			}
			// Only the header of the species' animations is read now, for which species they are; the rest when the species
			// is first wanted
			pack::PackFile pack;
			const auto stream = fileSystem.GetData(path);
			const auto block = pack.ReadFile(*stream, {"Creature"}) == pack::PackResult::Success
			                       ? pack.GetUnreadBlock("Creature")
			                       : std::nullopt;
			if (!block.has_value())
			{
				SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Unable to read the Creature block of {}", path.string());
				return;
			}
			if (block->size < sizeof(morph::MorphHeader))
			{
				return;
			}
			morph::MorphHeader header {};
			stream->clear();
			stream->seekg(static_cast<std::streamoff>(block->offset));
			stream->read(reinterpret_cast<char*>(&header), sizeof(header));
			const auto species = SpeciesOfBodyFile(path, header);
			if (!*stream || species == CreatureType::Unknown)
			{
				return;
			}
			// The creature paints its skins from the files of its base, evil and good meshes when it first shows.
			// Register them, so that the game loads them behind the loading screen.
			auto& files = Locator::resources::value().GetL3DFiles();
			const auto registerSkins = [&files, &meshDirectory](const std::array<char, 0x20>& field) {
				const std::string_view raw(field.data(), field.size());
				const std::string name(raw.substr(0, raw.find(char {})));
				if (!name.empty())
				{
					const auto skinPath = filesystem::FileSystemInterface::PathInAnyCase(meshDirectory, name + ".l3d");
					RegisterFile(files, creature_skin::MeshFileId(name), skinPath, resources::L3DFileLoader::FromDiskTag {},
					             skinPath);
				}
			};
			registerSkins(header.baseMeshName);
			registerSkins(header.variantMeshNames.at(static_cast<size_t>(creature::CreatureRig::Mesh::Evil) - 1));
			registerSkins(header.variantMeshNames.at(static_cast<size_t>(creature::CreatureRig::Mesh::Good) - 1));
			rigs.Register(
			    creature::GetRigId(species),
			    [path, block = *block, specFolder, meshDirectory, species] {
				    return resources::CreatureRigLoader {}(resources::CreatureRigLoader::FromBufferTag {},
				                                           ReadCreatureBlock(path, block), specFolder, meshDirectory,
				                                           FemaleMeshOf(species));
			    },
			    block->size);
		});
	};
	registerFrom(directory, specDirectory, fileSystem.GetPath<filesystem::Path::CreatureMesh>(), false);
	// The base game also reads the rigs of the Chicken and the Crocodile of Creature Isle, when it found them
	if (const auto folder = SpeciesFolder(); folder.has_value())
	{
		const auto isleDirectory = IsleSubFolder(*folder, std::filesystem::path("Data") / "CTR");
		std::error_code error;
		if (std::filesystem::is_directory(isleDirectory, error))
		{
			// The body files of Creature Isle name the creature spec file of Creature Isle, which is in its folder
			registerFrom(isleDirectory, IsleSubFolder(*folder, "Data"),
			             IsleSubFolder(*folder, std::filesystem::path("Data") / "CreatureMesh"), true);
		}
	}
}

void LoadCreatureSkinArt()
{
	using filesystem::Path;
	auto& fileSystem = Locator::filesystem::value();
	try
	{
		const auto data = fileSystem.GetPath<Path::Data>();
		auto& arts = Locator::resources::value().GetCreatureSkinArt();
		arts.Erase(creature_skin::k_ArtId);
		arts.Load(creature_skin::k_ArtId, resources::CreatureSkinArtLoader::FromDiskTag {},
		          resources::CreatureSkinArtLoader::Paths {
		              .symbols = fileSystem.GetPath<Path::Textures>() / "OriginalChooseSymbol.raw",
		              .freshDamage = data / "damage_new256.raw",
		              .freshDamageAlpha = data / "damage_new256A.raw",
		              .oldDamage = data / "damage_old256.raw",
		              .oldDamageAlpha = data / "damage_old256A.raw",
		              .palette = data / "tattoocols.raw",
		              .pictures = Locator::tattooEditorSystem::value().GetPictures(),
		              .lowDetail = Locator::config::value().detail.lowResTextures,
		          });
	}
	catch (std::runtime_error& err)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "{}", err.what());
	}
}

std::optional<creature_tattoo::Pictures> ReadTattooPictures()
{
	if (!Locator::tattooEditorSystem::has_value() || !Locator::profileFolderSystem::has_value() ||
	    !Locator::playerProfileSystem::has_value())
	{
		return std::nullopt;
	}
	const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile();
	if (!profile.has_value())
	{
		return std::nullopt;
	}
	auto& editor = Locator::tattooEditorSystem::value();
	auto pictures = editor.GetPictures();
	const auto player = gui::ToUtf16(profile->name);
	const auto& folder = Locator::profileFolderSystem::value();
	tattoo_pictures::Read(pictures,
	                      [&folder, &player](const std::string& file) { return folder.ReadPlayerFile(player, file); });
	if (pictures == editor.GetPictures())
	{
		return std::nullopt;
	}
	editor.SetPictures(pictures);
	if (Locator::resources::value().GetCreatureSkinArt().Contains(creature_skin::k_ArtId))
	{
		LoadCreatureSkinArt();
		// The masks of the creature of the player at this computer take the new pictures, and every creature is painted
		// again
		const auto own =
		    Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
		if (const auto creature = Locator::playerSystem::value().GetPrimaryCreature(own))
		{
			Locator::creatureSkinSystem::value().RemakeTattooMasks(*creature, creature_tattoo::Sheet::OwnPictures);
		}
		Locator::entitiesRegistry::value().Each<ecs::components::CreatureTattoos>(
		    [](ecs::components::CreatureTattoos& tattoos) { ++tattoos.revision; });
	}
	return pictures;
}

ProfileMenu ProfileMenuSettings()
{
	const auto* user = std::getenv("USERNAME");
	user = user != nullptr ? user : std::getenv("USER");
	auto playerName = gui::ToUtf16(user != nullptr ? user : "Player");
	// The settings the menu starts with are the game's
	gui::MenuSettings settings;
	settings.leftHandedHand = !Locator::config::value().rightHandedHand;
	// The crash reports box shows only when this program can send the reports
	settings.crashReportsAvailable = Locator::errorReports::has_value() && Locator::errorReports::value().HasDestination();
	// The options the player keeps with their profile, the game's own without one
	if (const auto profile = Locator::playerProfileSystem::value().GetCurrentProfile(); profile.has_value())
	{
		playerName = gui::ToUtf16(profile->name);
		settings.creatureName = gui::ToUtf16(profile->creatureName);
		settings.symbol = profile->symbol;
		gui::TakeProfileSettings(settings, profile->settings);
	}
	auto& audio = Locator::sounds::value();
	settings.sfxVolume = audio.GetSfxVolume();
	settings.musicVolume = audio.GetMusicVolume();
	const auto& config = Locator::config::value();
	settings.detailLevels = config.maxDetailLevel;
	settings.detail = graphics::detail_level::MenuLevel(config.detailLevel, config.maxDetailLevel);
	return {.playerName = std::move(playerName), .settings = std::move(settings)};
}

void ApplyPlayerSettings(const player_profiles::Settings& settings)
{
	Locator::config::value().rightHandedHand = !settings.leftHanded;
	Locator::config::value().pushScrolling = settings.pushScrolling;
	if (Locator::creatureHelpSystem::has_value())
	{
		Locator::creatureHelpSystem::value().SetHelpOn(settings.creatureHelp);
	}
	if (Locator::chlapi::has_value())
	{
		Locator::chlapi::value().SetPlayerHelpLevel(static_cast<uint32_t>(std::max(settings.helpLevel, 0)));
	}
	if (Locator::helpTextSystem::has_value())
	{
		Locator::helpTextSystem::value().SetTextChoices(
		    {.textDraw = settings.storyText, .topToBottom = settings.textFromBottom, .readSpeed = settings.readSpeed});
	}
}

void PrepareLandMaps()
{
	if (Locator::creatureLocomotionSystem::has_value())
	{
		[[maybe_unused]] const auto& land = Locator::creatureLocomotionSystem::value().GetWalkableLand();
	}
	if (Locator::creatureFightSystem::has_value())
	{
		Locator::creatureFightSystem::value().PrepareLand();
	}
}

void PrepareNetworkLand(uint32_t seed)
{
	Locator::entitiesRegistry::value().SetFreshIdsAtNextReset();
	if (Locator::particleRuleSystem::has_value())
	{
		Locator::particleRuleSystem::value().SetFreshIdsAtNextReset();
	}
	if (Locator::reactionSystem::has_value())
	{
		Locator::reactionSystem::value().SetFreshIdsAtNextReset();
	}
	if (Locator::gameRandom::has_value())
	{
		Locator::gameRandom::value().Restart();
	}
	// The clock of the sky starts at noon on every computer, as the game does after the multiplayer front end
	if (Locator::skyClockSystem::has_value())
	{
		Locator::skyClockSystem::value().ForgetLandClock();
	}
	if (Locator::playgroundTripSystem::has_value())
	{
		Locator::playgroundTripSystem::value().NetworkGameStarts();
	}
	// The running totals of the firefly rewards stay from land to land until a line of a land script sets a reward. A
	// custom map can have no such line, and all the computers of the game must draw the same rewards.
	if (Locator::fireflySystem::has_value())
	{
		Locator::fireflySystem::value().ForgetRewards();
	}
	Locator::rng::value().SetRunSeed(seed);
}

std::optional<std::string_view> ApplySoakTools(const developer_tools::SoakTools& tools)
{
	if (const auto refusal = developer_tools::SoakRefusalOf(developer_tools::k_Built, tools); refusal.has_value())
	{
		return refusal;
	}
	if (Locator::landSystem::has_value())
	{
		Locator::landSystem::value().SetAllComputerGods(tools.allComputerGods);
	}
	if (Locator::computerPlayerSystem::has_value())
	{
		Locator::computerPlayerSystem::value().SetAiSeed(tools.aiSeed);
	}
	return std::nullopt;
}

void LoadEveryResource()
{
	auto& loading = Locator::resources::value();
	const auto loadStart = std::chrono::steady_clock::now();
	// A held resource loads only when the game asks for it, so the loop does not wait for it
	while (loading.PendingCount() > loading.HeldCount())
	{
		loading.UpdateLoading(k_LoadingScreenLoadBudget, k_FrameUploads);
		// The graphics card takes what the loading made, as on the loading screen
		Locator::rendererRequests::value().Frame();
	}
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Every resource loaded in {:.0f} ms",
	                   std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - loadStart).count());
}

void BeginPlay(bool continued, bool loadAllFirst, PlayStartViewInterface& view)
{
	// Everything the map made goes into the map's cells, in the order it was made
	Locator::entitiesMap::value().Sync();

	view.SizeSceneToWindow();

	// A saved game keeps its own time of day
	if (!continued)
	{
		Locator::skyClockSystem::value().SetTime(Locator::config::value().timeOfDay);
	}
	Locator::time::value().Start();

	view.StartPlayView();

	// A simulation run with a fixed frame time loads every resource before its first frame. A thing that waits for its
	// picture or its model then starts after the same frames each run, at any speed.
	if (loadAllFirst)
	{
		LoadEveryResource();
	}
	view.BeforeFirstFrame(continued);
	// Just before its first frame, the game puts the turn timer back to the start of the current turn. Thus the time of
	// the load, the logo and the menu is not game time. A game that continued from a save keeps the time of the save.
	if (!continued)
	{
		Locator::time::value().ResetTimerToTurn();
	}
}

} // namespace openblack::simulation
