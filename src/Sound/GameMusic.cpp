/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "GameMusic.h"

#include <algorithm>
#include <array>
#include <limits>
#include <string>

#include <glm/geometric.hpp>
#include <glm/gtx/vec_swizzle.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Common/GUtilsDistance.h"
#include "Common/X87Vector.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "Locator.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack::audio;

namespace
{
struct MusicTypeInfo
{
	std::string_view bank;
	std::string_view name;
};

// The game's table of music types: the bank of each and its name
constexpr std::array<MusicTypeInfo, static_cast<size_t>(MusicType::_COUNT)> k_MusicTypes = {{
    {.bank = "", .name = "MUSIC_TYPE_NONE"},
    {.bank = "audio/music/align/evil.sad", .name = "MUSIC_TYPE_GENERIC_EVIL"},
    {.bank = "audio/music/align/neutral.sad", .name = "MUSIC_TYPE_GENERIC_NEUTRAL"},
    {.bank = "audio/music/align/good.sad", .name = "MUSIC_TYPE_GENERIC_GOOD"},
    {.bank = "audio/music/align/celt_evil.sad", .name = "MUSIC_TYPE_CELTIC_TOWN_EVIL"},
    {.bank = "audio/music/align/celt_neutral.sad", .name = "MUSIC_TYPE_CELTIC_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/celt_good.sad", .name = "MUSIC_TYPE_CELTIC_TOWN_GOOD"},
    {.bank = "audio/music/align/aztc_evil.sad", .name = "MUSIC_TYPE_AZTEC_TOWN_EVIL"},
    {.bank = "audio/music/align/aztc_neutral.sad", .name = "MUSIC_TYPE_AZTEC_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/aztc_good.sad", .name = "MUSIC_TYPE_AZTEC_TOWN_GOOD"},
    {.bank = "audio/music/align/japn_evil.sad", .name = "MUSIC_TYPE_JAPANESE_TOWN_EVIL"},
    {.bank = "audio/music/align/japn_neutral.sad", .name = "MUSIC_TYPE_JAPANESE_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/japn_good.sad", .name = "MUSIC_TYPE_JAPANESE_TOWN_GOOD"},
    {.bank = "audio/music/align/indn_evil.sad", .name = "MUSIC_TYPE_INDIAN_TOWN_EVIL"},
    {.bank = "audio/music/align/indn_neutral.sad", .name = "MUSIC_TYPE_INDIAN_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/indn_good.sad", .name = "MUSIC_TYPE_INDIAN_TOWN_GOOD"},
    {.bank = "audio/music/align/egpt_evil.sad", .name = "MUSIC_TYPE_EGYPTIAN_TOWN_EVIL"},
    {.bank = "audio/music/align/egpt_neutral.sad", .name = "MUSIC_TYPE_EGYPTIAN_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/egpt_good.sad", .name = "MUSIC_TYPE_EGYPTIAN_TOWN_GOOD"},
    {.bank = "audio/music/align/grek_evil.sad", .name = "MUSIC_TYPE_GREEK_TOWN_EVIL"},
    {.bank = "audio/music/align/grek_neutral.sad", .name = "MUSIC_TYPE_GREEK_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/grek_good.sad", .name = "MUSIC_TYPE_GREEK_TOWN_GOOD"},
    // The norse towns have no music of their own
    {.bank = "audio/music/align/celt_evil.sad", .name = "MUSIC_TYPE_NORSE_TOWN_EVIL"},
    {.bank = "audio/music/align/celt_neutral.sad", .name = "MUSIC_TYPE_NORSE_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/celt_good.sad", .name = "MUSIC_TYPE_NORSE_TOWN_GOOD"},
    {.bank = "audio/music/align/tbtn_evil.sad", .name = "MUSIC_TYPE_TIBETAN_TOWN_EVIL"},
    {.bank = "audio/music/align/tbtn_neutral.sad", .name = "MUSIC_TYPE_TIBETAN_TOWN_NEUTRAL"},
    {.bank = "audio/music/align/tbtn_good.sad", .name = "MUSIC_TYPE_TIBETAN_TOWN_GOOD"},
    {.bank = "audio/music/chant/celt_chant.sad", .name = "MUSIC_TYPE_CELTIC_CHANT"},
    {.bank = "audio/music/chant/celt_chant_vox.sad", .name = "MUSIC_TYPE_CELTIC_CHANT_VOX"},
    {.bank = "audio/music/chant/aztc_chant.sad", .name = "MUSIC_TYPE_AZTEC_CHANT"},
    {.bank = "audio/music/chant/aztc_chant_vox.sad", .name = "MUSIC_TYPE_AZTEC_CHANT_VOX"},
    {.bank = "audio/music/chant/japn_chant.sad", .name = "MUSIC_TYPE_JAPANESE_CHANT"},
    {.bank = "audio/music/chant/japn_chant_vox.sad", .name = "MUSIC_TYPE_JAPANESE_CHANT_VOX"},
    {.bank = "audio/music/chant/indn_chant.sad", .name = "MUSIC_TYPE_INDIAN_CHANT"},
    {.bank = "audio/music/chant/indn_chant_vox.sad", .name = "MUSIC_TYPE_INDIAN_CHANT_VOX"},
    {.bank = "audio/music/chant/egpt_chant.sad", .name = "MUSIC_TYPE_EGYPTIAN_CHANT"},
    {.bank = "audio/music/chant/egpt_chant_vox.sad", .name = "MUSIC_TYPE_EGYPTIAN_CHANT_VOX"},
    {.bank = "audio/music/chant/grek_chant.sad", .name = "MUSIC_TYPE_GREEK_CHANT"},
    {.bank = "audio/music/chant/grek_chant_vox.sad", .name = "MUSIC_TYPE_GREEK_CHANT_VOX"},
    {.bank = "audio/music/chant/nrse_chant.sad", .name = "MUSIC_TYPE_NORSE_CHANT"},
    {.bank = "audio/music/chant/nrse_chant_vox.sad", .name = "MUSIC_TYPE_NORSE_CHANT_VOX"},
    {.bank = "audio/music/chant/tbtn_chant.sad", .name = "MUSIC_TYPE_TIBETAN_CHANT"},
    {.bank = "audio/music/chant/tbtn_chant_vox.sad", .name = "MUSIC_TYPE_TIBETAN_CHANT_VOX"},
    {.bank = "audio/music/citadel/citadel.sad", .name = "MUSIC_TYPE_CITADEL_EVIL"},
    {.bank = "audio/music/citadel/citadel.sad", .name = "MUSIC_TYPE_CITADEL_NEUTRAL"},
    {.bank = "audio/music/citadel/citadel.sad", .name = "MUSIC_TYPE_CITADEL_GOOD"},
    {.bank = "audio/music/script/pipertune_m.sad", .name = "MUSIC_TYPE_SCRIPT_PIPER_TUNE"},
    {.bank = "audio/music/script/pipercave_m.sad", .name = "MUSIC_TYPE_SCRIPT_PIPER_CAVE_TUNE"},
    {.bank = "audio/music/script/Hermit.sad", .name = "MUSIC_TYPE_SCRIPT_HERMIT"},
    {.bank = "audio/music/script/MissionariesBackground.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_BACKGROUND"},
    {.bank = "audio/dialogue/MissionariesVerse1.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_VERSE_1"},
    {.bank = "audio/dialogue/MissionariesVerse2.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_VERSE_2"},
    {.bank = "audio/dialogue/MissionariesVerse3.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_VERSE_3"},
    {.bank = "audio/music/intro/intro.sad", .name = "MUSIC_TYPE_SCRIPT_INTRO"},
    {.bank = "audio/music/script/singingstonesa.sad", .name = "MUSIC_TYPE_SCRIPT_SINGING_STONE_CIRCLE"},
    {.bank = "audio/music/script/FollowUsWelcome.sad", .name = "MUSIC_TYPE_SCRIPT_WELCOME_DANCE"},
    {.bank = "audio/music/script/Script01.sad", .name = "MUSIC_TYPE_SCRIPT_GENERIC_01"},
    {.bank = "audio/music/script/Script02.sad", .name = "MUSIC_TYPE_SCRIPT_GENERIC_02"},
    {.bank = "audio/music/script/Script03.sad", .name = "MUSIC_TYPE_SCRIPT_GENERIC_03"},
    {.bank = "audio/music/script/Script04.sad", .name = "MUSIC_TYPE_SCRIPT_GENERIC_04"},
    {.bank = "audio/music/script/Epic01.sad", .name = "MUSIC_TYPE_SCRIPT_EPIC_01"},
    {.bank = "audio/music/script/Epic02.sad", .name = "MUSIC_TYPE_SCRIPT_EPIC_02"},
    {.bank = "audio/music/script/Epic03.sad", .name = "MUSIC_TYPE_SCRIPT_EPIC_03"},
    {.bank = "audio/music/script/Epic04.sad", .name = "MUSIC_TYPE_SCRIPT_EPIC_04"},
    {.bank = "audio/music/script/CreatureChosen.sad", .name = "MUSIC_TYPE_SCRIPT_CREATURE_CHOSEN"},
    {.bank = "audio/music/script/Funeral.sad", .name = "MUSIC_TYPE_SCRIPT_FUNERAL"},
    {.bank = "audio/music/script/CreatureGuide.sad", .name = "MUSIC_TYPE_SCRIPT_CREATURE_GUIDE"},
    {.bank = "audio/music/script/Khazar.sad", .name = "MUSIC_TYPE_SCRIPT_KHAZAR"},
    {.bank = "audio/music/script/Nemesis.sad", .name = "MUSIC_TYPE_SCRIPT_NEMESIS"},
    {.bank = "audio/music/script/Twinkle.sad", .name = "MUSIC_TYPE_SCRIPT_TWINKLE"},
    {.bank = "audio/music/script/WhistleFuneral.sad", .name = "MUSIC_TYPE_SCRIPT_WHISTLE_FUNERAL"},
    {.bank = "audio/music/script/WhistleTwinkle.sad", .name = "MUSIC_TYPE_SCRIPT_WHISTLE_TWINKLE"},
    {.bank = "audio/music/script/Sleg.sad", .name = "MUSIC_TYPE_SCRIPT_SLEG"},
    {.bank = "audio/music/script/creaturefight.sad", .name = "MUSIC_TYPE_CREATURE_FIGHT"},
    {.bank = "audio/music/script/creatureBigfight.sad", .name = "MUSIC_TYPE_CREATURE_BIG_FIGHT"},
    {.bank = "audio/music/script/guardianstone.sad", .name = "MUSIC_TYPE_SCRIPT_GUARDIAN_STONE"},
    {.bank = "audio/music/outro/outro.sad", .name = "MUSIC_TYPE_OUTRO"},
    {.bank = "audio/music/script/failure.sad", .name = "MUSIC_TYPE_SCRIPT_FAILURE"},
    {.bank = "audio/music/script/gregorian.sad", .name = "MUSIC_TYPE_SCRIPT_GREGORIAN"},
    {.bank = "audio/music/script/christmas.sad", .name = "MUSIC_TYPE_SCRIPT_CHRISTMAS"},
    {.bank = "audio/music/script/gregorian3d.sad", .name = "MUSIC_TYPE_SCRIPT_GREGORIAN_3D"},
    {.bank = "audio/music/script/circus.sad", .name = "MUSIC_TYPE_SCRIPT_CIRCUS"},
    {.bank = "audio/music/script/circus3d.sad", .name = "MUSIC_TYPE_SCRIPT_CIRCUS_3D"},
    {.bank = "audio/music/script/creatureendsequence.sad", .name = "MUSIC_TYPE_SCRIPT_CREATURE_END_SEQUENCE"},
    // The pieces of Creature Isle. The Brotherhood's introduction plays the tune of the creature guide.
    {.bank = "audio/music/script/missionariesareback.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_INTRO"},
    {.bank = "audio/music/script/campfire.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_CAMP_FIRE"},
    {.bank = "audio/music/script/CreatureGuide.sad", .name = "MUSIC_TYPE_SCRIPT_BROTHERHOOD_INTRO"},
    {.bank = "audio/music/script/Chase.sad", .name = "MUSIC_TYPE_SCRIPT_RACE"},
    {.bank = "audio/music/script/Skeleton.sad", .name = "MUSIC_TYPE_SCRIPT_SKELETON_GRAB"},
    {.bank = "audio/music/chant/marauder_chant.sad", .name = "MUSIC_TYPE_SCRIPT_MARAUDER_CHANT"},
    {.bank = "audio/music/script/MissionariesBackgroundBlowScript.sad", .name = "MUSIC_TYPE_SCRIPT_MISSIONARIES_BLOW_SCRIPT"},
}};

// The alignment in seven steps, 0 (evil) to 6 (good), which the music tables group into evil, neutral
// and good
constexpr std::array<int32_t, 7> k_AlignmentIndex = {0, 0, 1, 1, 1, 2, 2};
constexpr float k_DiscreteAlignmentSteps = 6.9999995f;
constexpr int32_t k_MaxDiscreteAlignment = 6;
// The evil music of each tribe's towns. The african towns have the celtic music.
constexpr std::array<MusicType, 9> k_TribeTownMusic = {
    MusicType::CelticTownEvil,   MusicType::CelticTownEvil, MusicType::AztecTownEvil,
    MusicType::JapaneseTownEvil, MusicType::IndianTownEvil, MusicType::EgyptianTownEvil,
    MusicType::GreekTownEvil,    MusicType::NorseTownEvil,  MusicType::TibetanTownEvil,
};

// The land's music only starts once the game has been going a little while
constexpr uint32_t k_LandMusicFirstTurn = 20;
// The land's music that played to its end comes back on the turn that its count of turns away gets to this number
constexpr uint32_t k_BlockedTurns = 3500;

// Music attached to an object whose bank says nothing of how far it carries is heard within this of the camera
constexpr float k_AttachedMusicDefaultRange = 100.0f;

constexpr int32_t k_FullVolume = 127;
constexpr int32_t k_LandVolume = 80;
// A music group carries on two chunks past where it was when it stopped, beyond the fade
constexpr uint32_t k_ResumeAhead = 2;

MusicType Offset(MusicType type, int32_t offset)
{
	return static_cast<MusicType>(static_cast<int32_t>(type) + offset);
}
} // namespace

std::string_view openblack::audio::GetMusicBankPath(MusicType type)
{
	const auto index = static_cast<size_t>(type);
	return index < k_MusicTypes.size() ? k_MusicTypes.at(index).bank : std::string_view {};
}

std::string_view openblack::audio::GetMusicTypeName(MusicType type)
{
	const auto index = static_cast<size_t>(type);
	return index < k_MusicTypes.size() ? k_MusicTypes.at(index).name : std::string_view {};
}

std::string_view GameMusic::BankPath(MusicType type) const
{
	return _banksLoaded ? GetMusicBankPath(type) : std::string_view {};
}

int32_t GameMusic::GetAlignmentIndex(float alignment)
{
	const auto discrete = static_cast<int32_t>(
	    std::min((alignment + 1.0f) / 2.0f * k_DiscreteAlignmentSteps, static_cast<float>(k_MaxDiscreteAlignment)));
	return k_AlignmentIndex.at(static_cast<size_t>(std::clamp(discrete, 0, k_MaxDiscreteAlignment)));
}

GameMusic::~GameMusic()
{
	if (Locator::sounds::has_value())
	{
		Locator::sounds::value().MusicStop(false);
	}
}

void GameMusic::RegisterBanks()
{
	auto& audio = Locator::sounds::value();
	for (const auto& type : k_MusicTypes)
	{
		if (!type.bank.empty())
		{
			[[maybe_unused]] const auto info = audio.GetMusicBankInfo(std::string(type.bank));
		}
	}
}

void GameMusic::Reset()
{
	Locator::sounds::value().MusicStop(false);
	_playing = MusicType::None;
	_landType = MusicType::None;
	_blockedType = MusicType::None;
	_blockedTurns = 0;
	_scriptStarted = false;
	_alignmentMusicEnabled = true;
	_landMusicWasAllowed.reset();
	_rememberedTown.reset();
	_resumeChunks.clear();
	_attached.clear();
}

void GameMusic::SaveState(ecs::reflection::BinaryWriter& out) const
{
	using ecs::reflection::Save;
	// The game's music is the sound of this computer: a game server has none, and the town of the music follows the
	// camera of this computer. Thus the whole section is a presentation part.
	out.BeginPresentation();
	out.WriteSize(_attached.size());
	for (const auto& music : _attached)
	{
		Save(out, music.thing);
		Save(out, music.type);
		Save(out, music.active);
		Save(out, music.playPlace.has_value());
		const auto place = music.playPlace.value_or(map_coords::MapCoords {});
		Save(out, place.x);
		Save(out, place.z);
		Save(out, place.altitude);
	}
	Save(out, _rememberedTown);
	Save(out, _alignmentMusicEnabled);
	out.EndPresentation();
}

bool GameMusic::LoadState(ecs::reflection::BinaryReader& in)
{
	using ecs::reflection::Load;
	const auto count = in.ReadSize();
	if (!count.has_value())
	{
		return false;
	}
	std::vector<AttachedMusic> attached(*count);
	for (auto& music : attached)
	{
		Load(in, music.thing);
		Load(in, music.type);
		Load(in, music.active);
		bool hasPlace = false;
		map_coords::MapCoords place;
		Load(in, hasPlace);
		Load(in, place.x);
		Load(in, place.z);
		Load(in, place.altitude);
		music.playPlace = hasPlace ? std::optional(place) : std::nullopt;
	}
	std::optional<uint32_t> rememberedTown;
	bool alignmentMusicEnabled {true};
	Load(in, rememberedTown);
	Load(in, alignmentMusicEnabled);
	if (in.Failed())
	{
		return false;
	}
	// The order of the attached music stays: the most recently attached first
	_attached = std::move(attached);
	_rememberedTown = rememberedTown;
	_alignmentMusicEnabled = alignmentMusicEnabled;
	return true;
}

float GameMusic::AttachedMusicRange(float bankMaxDistance)
{
	return bankMaxDistance < 0.0f ? k_AttachedMusicDefaultRange : bankMaxDistance;
}

GameMusic::AttachedChoice GameMusic::SelectAttachedMusic(std::span<const AttachedMusicCandidate> candidates)
{
	AttachedChoice choice;
	for (size_t index = 0; index < candidates.size(); ++index)
	{
		const auto& candidate = candidates[index];
		const bool inRange = candidate.hasBank && candidate.distance < candidate.range;
		if (!candidate.active)
		{
			choice.held = choice.held || inRange;
			continue;
		}
		if (inRange)
		{
			choice.heard = index;
			return choice;
		}
	}
	return choice;
}

void GameMusic::SetAttachedMusicActive(uint32_t thing, bool active)
{
	const auto found = std::ranges::find(_attached, thing, &AttachedMusic::thing);
	if (found != _attached.end())
	{
		found->active = active;
	}
}

void GameMusic::SetAttachedMusicPlace(uint32_t thing, const map_coords::MapCoords& place)
{
	const auto found = std::ranges::find(_attached, thing, &AttachedMusic::thing);
	if (found != _attached.end())
	{
		found->playPlace = place;
	}
}

void GameMusic::AttachMusic(uint32_t thing, MusicType type)
{
	const auto found = std::ranges::find(_attached, thing, &AttachedMusic::thing);
	if (found != _attached.end())
	{
		found->type = type;
		return;
	}
	if (Locator::sounds::has_value())
	{
		if (const auto path = BankPath(type); !path.empty())
		{
			Locator::sounds::value().MusicStopBank(std::string(path), false);
		}
	}
	_attached.insert(_attached.begin(), AttachedMusic {.thing = thing, .type = type});
}

void GameMusic::DetachMusic(uint32_t thing)
{
	std::erase_if(_attached, [thing](const AttachedMusic& music) { return music.thing == thing; });
}

void GameMusic::MoveMusic(uint32_t from, uint32_t to)
{
	const auto found = std::ranges::find(_attached, from, &AttachedMusic::thing);
	if (found != _attached.end())
	{
		found->thing = to;
	}
}

bool GameMusic::IsAttachedMusicFinished(uint32_t thing) const
{
	return std::ranges::find(_attached, thing, &AttachedMusic::thing) == _attached.end();
}

void GameMusic::RestartAttachedMusic(uint32_t thing)
{
	const auto found = std::ranges::find(_attached, thing, &AttachedMusic::thing);
	if (found == _attached.end() || !Locator::sounds::has_value())
	{
		return;
	}
	if (const auto path = BankPath(found->type); !path.empty())
	{
		Locator::sounds::value().MusicStopBank(std::string(path), false);
	}
}

void GameMusic::ProcessTurn(const TurnInputs& inputs)
{
	const auto before = _playing;
	if (const auto allowed = LandMusicAllowed(inputs); allowed != _landMusicWasAllowed)
	{
		SPDLOG_LOGGER_DEBUG(spdlog::get("audio"), "Land music {} (turn {}, cinema {}, turned on {})",
		                    allowed ? "may play" : "waits", inputs.turn, inputs.cinema, _alignmentMusicEnabled);
		_landMusicWasAllowed = allowed;
	}
	ProcessMusic(inputs);
	// Music attached to an object that has gone goes with it
	if (inputs.thingPosition)
	{
		std::erase_if(_attached, [&inputs](const AttachedMusic& music) { return !inputs.thingPosition(music.thing); });
	}
	if (_playing != before)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("audio"), "Music Playing {} (alignment at the camera {:.2f}, the player's {:.2f})",
		                   GetMusicTypeName(_playing), inputs.alignment, inputs.playerAlignment);
	}
}

void GameMusic::ForgetPlaying()
{
	_playing = MusicType::None;
	_landType = MusicType::None;
}

void GameMusic::ProcessMusic(const TurnInputs& inputs)
{
	// While a film plays, the music continues as it is. The script's music stops to count as started.
	if (inputs.film)
	{
		_scriptStarted = false;
		ForgetPlaying();
		return;
	}
	if (inputs.landWithoutMusic)
	{
		return;
	}
	if (ProcessCitadel(inputs))
	{
		// The script's music stops counting as playing, so it starts again from its beginning after the citadel
		_scriptStarted = false;
		_landType = MusicType::None;
		return;
	}
	if (ProcessScript(inputs.script))
	{
		_landType = MusicType::None;
		return;
	}
	if (ProcessCreatureFight(inputs) || ProcessWorshipChant(inputs) || ProcessCreatureDance(inputs) || ProcessAttached(inputs))
	{
		_landType = MusicType::None;
		return;
	}
	if (ProcessLand(inputs))
	{
		return;
	}
	SaveResumeChunks();
	Locator::sounds::value().MusicStop(true);
	_playing = MusicType::None;
	_landType = MusicType::None;
}

MusicType GameMusic::SelectFightType(int32_t landNumber, bool skirmish, bool networkGame)
{
	// The land number is compared as an unsigned number, so a negative one counts as a later land
	constexpr uint32_t k_FirstBigFightLand = 4;
	return !skirmish && !networkGame && static_cast<uint32_t>(landNumber) < k_FirstBigFightLand ? MusicType::CreatureFight
	                                                                                            : MusicType::CreatureBigFight;
}

MusicType GameMusic::SelectCitadelType(const TurnInputs& inputs)
{
	return Offset(MusicType::CitadelEvil, GetAlignmentIndex(inputs.playerAlignment));
}

bool GameMusic::LandMusicAllowed(const TurnInputs& inputs) const
{
	return !inputs.cinema && _alignmentMusicEnabled && inputs.turn > k_LandMusicFirstTurn;
}

// Inside the citadel its music plays, of the player's alignment, and continues from the place where it stopped
bool GameMusic::ProcessCitadel(const TurnInputs& inputs)
{
	if (!inputs.inCitadel)
	{
		_citadelStoppedSounds = false;
		return false;
	}
	auto& audio = Locator::sounds::value();
	// The first turn of the music in the temple stops every sound effect that plays: the speech too, but not the
	// music and not the atmosphere. It does this also when the temple's music has no bank.
	if (!_citadelStoppedSounds)
	{
		audio.StopAllSoundEffects();
		_citadelStoppedSounds = true;
	}
	const auto type = SelectCitadelType(inputs);
	const auto path = std::string(BankPath(type));
	const auto info = audio.GetMusicBankInfo(path);
	if (!info)
	{
		return false;
	}
	SaveResumeChunks();
	audio.MusicPlay(path, MusicRequest {
	                          .volume = k_FullVolume,
	                          .startChunk = GetResumeChunk(info->groupId),
	                          .sync = true,
	                          .fadeIn = true,
	                      });
	_playing = type;
	return true;
}

// The music that the scripts start plays in step with the world's clock of the piece. The world times its cues and
// its end, so the music heard gives no calls back.
bool GameMusic::ProcessScript(const TurnInputs::ScriptPiece& script)
{
	auto& audio = Locator::sounds::value();
	if (script.type == MusicType::None)
	{
		if (_scriptStarted)
		{
			_scriptStarted = false;
			audio.MusicStop(true);
			_landType = MusicType::None;
		}
		return false;
	}
	// A piece without a bank does not play, and other music takes over
	if (!script.started)
	{
		return false;
	}
	if (_scriptStarted && _scriptPlayCount == script.playCount)
	{
		return true;
	}
	_scriptStarted = true;
	_scriptPlayCount = script.playCount;
	_playing = script.type;
	// A piece that played before a load has no channel in the world, so it plays no sound
	const auto path = std::string(BankPath(script.type));
	if (!script.place.has_value() || path.empty() || !audio.GetMusicBankInfo(path))
	{
		return true;
	}
	SaveResumeChunks();
	audio.MusicPlay(path, MusicRequest {
	                          .volume = k_FullVolume,
	                          .startChunk = script.place->chunk,
	                          .startFrame = script.place->frame,
	                      });
	return true;
}

// Music attached to an object plays, heard from the object, while the camera is in its range. Of several in range the
// one attached most recently plays. It joins its music group in time, fades in and loops; out of range, other music
// takes over.
// The fight music of the player's creature plays centred on the listener, fading in and carrying on from where its
// music group got to. It plays once through each time it starts. It is not in time with other music.
bool GameMusic::ProcessCreatureFight(const TurnInputs& inputs)
{
	if (!inputs.creatureFight.has_value())
	{
		return false;
	}
	const auto type = *inputs.creatureFight;
	const auto path = std::string(BankPath(type));
	auto& audio = Locator::sounds::value();
	const auto info = path.empty() ? std::nullopt : audio.GetMusicBankInfo(path);
	if (!info)
	{
		return false;
	}
	SaveResumeChunks();
	audio.MusicPlay(path, MusicRequest {
	                          .volume = k_FullVolume,
	                          .startChunk = GetResumeChunk(info->groupId),
	                          .fadeIn = true,
	                      });
	_playing = type;
	return true;
}

// The chant at a worship site plays from the middle of the site's dance, in time with its music group. It does not fade
// in. It counts as heard whenever its bank is there.
bool GameMusic::ProcessWorshipChant(const TurnInputs& inputs)
{
	if (!inputs.worshipChant.has_value())
	{
		return false;
	}
	const auto& chant = *inputs.worshipChant;
	const auto path = std::string(BankPath(chant.type));
	auto& audio = Locator::sounds::value();
	const auto info = path.empty() ? std::nullopt : audio.GetMusicBankInfo(path);
	if (!info)
	{
		return false;
	}
	SaveResumeChunks();
	audio.MusicPlay(path, MusicRequest {
	                          .volume = k_FullVolume,
	                          .startChunk = GetResumeChunk(info->groupId),
	                          .sync = true,
	                          .fadeIn = false,
	                          .position = chant.position,
	                      });
	_playing = chant.type;
	return true;
}

// The chant of a creature's dance with villagers plays from the creature, in time with its music group, fading in
bool GameMusic::ProcessCreatureDance(const TurnInputs& inputs)
{
	if (!inputs.creatureDance.has_value())
	{
		return false;
	}
	const auto& dance = *inputs.creatureDance;
	const auto path = std::string(BankPath(dance.type));
	auto& audio = Locator::sounds::value();
	const auto info = path.empty() ? std::nullopt : audio.GetMusicBankInfo(path);
	if (!info)
	{
		return false;
	}
	SaveResumeChunks();
	audio.MusicPlay(path, MusicRequest {
	                          .volume = k_FullVolume,
	                          .startChunk = GetResumeChunk(info->groupId),
	                          .sync = true,
	                          .fadeIn = true,
	                          .position = dance.position,
	                      });
	_playing = dance.type;
	return true;
}

bool GameMusic::ProcessAttached(const TurnInputs& inputs)
{
	if (_attached.empty() || !inputs.thingPosition)
	{
		return false;
	}
	auto& audio = Locator::sounds::value();
	struct Heard
	{
		std::string path;
		std::optional<MusicBankInfo> info;
		glm::vec3 position;
	};
	std::vector<Heard> heard;
	std::vector<AttachedMusicCandidate> candidates;
	heard.reserve(_attached.size());
	candidates.reserve(_attached.size());
	for (const auto& music : _attached)
	{
		auto path = std::string(BankPath(music.type));
		auto info = path.empty() ? std::nullopt : audio.GetMusicBankInfo(path);
		const auto position = inputs.thingPosition(music.thing);
		candidates.push_back({
		    .hasBank = info.has_value() && position.has_value(),
		    .distance = position ? x87::Distance<x87::SumOrder::Zyx>(inputs.camera, *position) : 0.0f,
		    .range = info ? AttachedMusicRange(info->maxDistance) : 0.0f,
		    .active = music.active,
		});
		// The sound comes from the place that a script gave, at the height of the ground there now, else from the object
		auto soundPosition = position.value_or(glm::vec3(0.0f));
		if (music.playPlace.has_value() && Locator::terrainSystem::has_value())
		{
			soundPosition = map_coords::ToWorld(Locator::terrainSystem::value(), *music.playPlace);
		}
		heard.push_back({.path = std::move(path), .info = info, .position = soundPosition});
	}
	const auto choice = SelectAttachedMusic(candidates);
	if (!choice.heard)
	{
		// Music that is off near the camera keeps the music of the land from a start. The music that plays continues.
		return choice.held;
	}
	const auto selected = choice.heard;
	const auto& music = heard.at(*selected);
	const auto groupId = music.info->groupId;
	SaveResumeChunks();
	audio.MusicPlay(music.path, MusicRequest {
	                                .volume = k_FullVolume,
	                                .startChunk = GetResumeChunk(groupId),
	                                .sync = groupId > 0,
	                                .fadeIn = groupId > 0,
	                                .position = music.position,
	                            });
	_playing = _attached.at(*selected).type;
	return true;
}

// The alignment music: the music of the land under the camera, in the version of the alignment of the place it is in.
// It waits while a script holds the cinema bars and while they slide. Changing to another version, or to another piece
// of the same music group, carries on in time and crossfades. A piece that plays to its end is left alone until the
// camera has been elsewhere for a while.
bool GameMusic::ProcessLand(const TurnInputs& inputs)
{
	if (!LandMusicAllowed(inputs))
	{
		return false;
	}
	const auto type = SelectLandType(inputs);
	if (type == MusicType::None)
	{
		return false;
	}
	if (type == _blockedType && ++_blockedTurns < k_BlockedTurns)
	{
		return false;
	}
	_blockedType = MusicType::None;

	auto& audio = Locator::sounds::value();
	const auto path = std::string(BankPath(type));
	const auto info = audio.GetMusicBankInfo(path);
	if (!info)
	{
		return false;
	}
	if (_landType != type)
	{
		SaveResumeChunks();
		const auto groupId = info->groupId;
		const auto start = GetResumeChunk(groupId);
		audio.MusicPlay(path, MusicRequest {
		                          .volume = k_LandVolume,
		                          .startChunk = start,
		                          // Starting past half way, the piece plays again from its start
		                          .loops = start >= info->chunkCount / 2 ? 1 : 0,
		                          .sync = true,
		                          .fadeIn = true,
		                          .onFinished =
		                              [this, groupId]() {
			                              // Played to its end: it starts from its beginning next time, but not for a while
			                              _resumeChunks[groupId] = 1;
			                              _blockedType = _landType;
			                              _blockedTurns = 0;
			                              _landType = MusicType::None;
		                              },
		                      });
		_landType = type;
	}
	_playing = type;
	return true;
}

// The music of the tribe of the nearest town with a town centre within 300 of the camera, or of the town last heard
// while still within 400, otherwise the player's alignment music. Too high above the land there are no towns to hear.
MusicType GameMusic::SelectLandType(const TurnInputs& inputs)
{
	const auto alignmentIndex = GetAlignmentIndex(inputs.alignment);
	// The game's map distance
	const auto distance = [&inputs](const Town& town) {
		return gutils::GetDistanceInMetres(glm::xz(inputs.camera), glm::xz(town.position));
	};
	const auto townMusic = [alignmentIndex](const Town& town) {
		if (town.tribe < 0 || static_cast<size_t>(town.tribe) >= k_TribeTownMusic.size())
		{
			return Offset(MusicType::GenericEvil, alignmentIndex);
		}
		return Offset(k_TribeTownMusic.at(static_cast<size_t>(town.tribe)), alignmentIndex);
	};

	const Town* nearest = nullptr;
	// The game takes the nearest town strictly nearer than the off distance
	auto nearestDistance = inputs.townTriggerOffDistance;
	const Town* remembered = nullptr;
	for (const auto& town : inputs.towns)
	{
		const auto d = distance(town);
		// A town without a town centre, built or planned, has no music
		if (town.hasTownCentre && d < nearestDistance)
		{
			nearest = &town;
			nearestDistance = d;
		}
		if (_rememberedTown && town.id == *_rememberedTown)
		{
			remembered = &town;
		}
	}
	if (remembered == nullptr)
	{
		_rememberedTown.reset();
	}

	if (nearest != nullptr && inputs.camera.y - inputs.groundHeight < inputs.townTriggerOffDistance)
	{
		if (nearestDistance <= inputs.townTriggerDistance)
		{
			_rememberedTown = nearest->id;
			return townMusic(*nearest);
		}
		if (remembered != nullptr && remembered != nearest && distance(*remembered) < inputs.townTriggerOffDistance)
		{
			return townMusic(*remembered);
		}
	}
	_rememberedTown.reset();
	return Offset(MusicType::GenericEvil, alignmentIndex);
}

void GameMusic::SaveResumeChunks()
{
	for (const auto& channel : Locator::sounds::value().GetPlayingMusicChannels())
	{
		if (channel.groupId > 0)
		{
			_resumeChunks[channel.groupId] = channel.playingChunk + k_ResumeAhead;
		}
	}
}

uint32_t GameMusic::GetResumeChunk(int32_t groupId) const
{
	const auto found = _resumeChunks.find(groupId);
	return found != _resumeChunks.end() ? found->second : 1;
}
