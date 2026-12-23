/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "BoatLaunchSystem.h"

#include <exception>
#include <string>

#include <PackFile.h>
#include <glm/gtx/euler_angles.hpp>
#include <spdlog/spdlog.h>

#include "3D/L3DAnim.h"
#include "3D/L3DMesh.h"
#include "3D/LandIslandInterface.h"
#include "3D/PlayersSymbols.h"
#include "Animals/AnimalAnimation.h"
#include "Blast/DustPuff.h"
#include "CHLApi.h"
#include "Common/GameRandom.h"
#include "Common/PortableRotations.h"
#include "ECS/Components/AnimatedStatic.h"
#include "ECS/Components/BoatFilm.h"
#include "ECS/Components/HiddenByState.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/GamePlayers.h"
#include "ECS/Registry.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Locator.h"
#include "Particles/ParticleDrawFrame.h"
#include "Particles/ParticleEffect.h"
#include "Resources/Loaders.h"
#include "Resources/ResourceManager.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/ScriptSoundEffect.h"
#include "Sound/SoundRequestInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
namespace rules = openblack::ecs::boat_launch;

namespace
{
constexpr entt::hashed_string k_SmokeSheet = entt::hashed_string("raw/smoke");
constexpr entt::hashed_string k_SmokeSheetAlpha = entt::hashed_string("raw/smokea");

/// The things of the film are in the registry of the things that only the frames make, move and remove
auto& Drawn()
{
	return Locator::drawnRegistry::value();
}

/// A clip of the misc folder, loaded into the animation cache the first time
std::optional<entt::id_type> LoadMiscClip(std::string_view file)
{
	if (!Locator::filesystem::has_value() || !Locator::resources::has_value())
	{
		return std::nullopt;
	}
	auto& cache = Locator::resources::value().GetAnimations();
	const auto id = resources::HashIdentifier("misc/" + std::string(file));
	if (cache.Contains(id))
	{
		return id;
	}
	const auto path = Locator::filesystem::value().GetPath<filesystem::Path::Misc>() / file;
	try
	{
		cache.Load(id, resources::L3DAnimLoader::FromDiskTag {}, path);
	}
	catch (const std::exception& e)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "The explorers' boat: cannot load {}: {}", path.generic_string(), e.what());
		return std::nullopt;
	}
	return id;
}

const L3DAnim* ClipOf(entt::id_type id)
{
	const auto& animations = Locator::resources::value().GetAnimations();
	return id != 0 && animations.Contains(id) ? &*animations.Handle(id) : nullptr;
}

entt::id_type ClipId(AnimId clip)
{
	return resources::HashIdentifier(clip);
}

/// The clip's root bone at a time of it, blended between the keyframes about it as the boat's clips are
std::optional<glm::mat4> RootAt(entt::id_type clipId, int32_t time)
{
	const auto* clip = ClipOf(clipId);
	if (clip == nullptr)
	{
		return std::nullopt;
	}
	const auto& frames = clip->GetFrames();
	const auto span =
	    animals::SpanAt({.playTime = clip->GetPlayTime(), .frameCount = frames.size(), .looping = clip->IsLooping()},
	                    static_cast<uint32_t>(std::max(time, 0)));
	if (frames.empty() || span.to >= frames.size() || frames[span.from].bones.empty() || frames[span.to].bones.empty())
	{
		return std::nullopt;
	}
	return rules::RootBetween(frames[span.from].bones.front(), frames[span.to].bones.front(), span.t);
}

/// In Creature Isle, the root bone of a clip of a film of Creature Isle. These clips do not come round: after their end
/// they hold their last keyframe.
std::optional<glm::mat4> HeldRootAt(entt::id_type clipId, int32_t time)
{
	const auto* clip = ClipOf(clipId);
	if (clip == nullptr)
	{
		return std::nullopt;
	}
	const auto& frames = clip->GetFrames();
	const auto span = rules::KeyframesAt(frames.size(), static_cast<int32_t>(clip->GetPlayTime()), false, time);
	if (!span.has_value() || frames[span->from].bones.empty() || frames[span->to].bones.empty())
	{
		return std::nullopt;
	}
	return rules::RootBetween(frames[span->from].bones.front(), frames[span->to].bones.front(), span->t);
}

/// Where a film of Creature Isle plays its boat, and how far it turns the boat before the clip
struct IslePlace
{
	glm::vec3 place;
	double turn;
};
IslePlace IslePlaceOf(rules::Film film)
{
	if (film == rules::Film::IsleLaunch)
	{
		return {.place = rules::k_IsleLaunchPlace, .turn = rules::k_IsleLaunchTurn};
	}
	return {.place = rules::k_CrashPlace, .turn = rules::k_CrashTurn};
}

/// A thing of the film posed in its clip at a time, which comes round at the clip's length
void Pose(entt::entity entity, AnimId clipName, int32_t time)
{
	auto& registry = Drawn();
	auto& pose = registry.Get<AnimatedStaticPose>(entity);
	auto& part = registry.Get<BoatFilmPart>(entity);
	const auto* clip = ClipOf(ClipId(clipName));
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto meshId = registry.Get<const Mesh>(entity).id;
	if (clip == nullptr || clip->GetPlayTime() == 0 || !meshes.Contains(meshId))
	{
		pose.bones.clear();
		return;
	}
	const auto model = meshes.Handle(meshId);
	const auto& frames = clip->GetFrames();
	const auto& parents = model->GetBoneParents();
	part.clipTime = std::max(time, 0) % static_cast<int32_t>(clip->GetPlayTime());
	const auto span =
	    animals::SpanAt({.playTime = clip->GetPlayTime(), .frameCount = frames.size(), .looping = clip->IsLooping()},
	                    static_cast<uint32_t>(part.clipTime));
	if (!model->IsBoned() || frames.empty() || span.to >= frames.size() || frames[span.from].bones.size() != parents.size() ||
	    frames[span.to].bones.size() != parents.size())
	{
		pose.bones.clear();
		return;
	}
	pose.bones.resize(parents.size());
	animals::PoseBetween(frames[span.from].bones, frames[span.to].bones, span.t, parents, pose.bones);
}

/// A thing of the film drawn by a matrix
void Place(entt::entity entity, const glm::mat4& model)
{
	auto& registry = Drawn();
	registry.Get<DrawnMatrix>(entity).model = model;
	auto& transform = registry.Get<Transform>(entity);
	transform.position = glm::vec3(model[3]);
	transform.rotation = glm::mat3(model);
}

float CrtRandom(float a, float b)
{
	return Locator::gameRandom::has_value() ? Locator::gameRandom::value().CrtRandom(a, b) : (a + b) * 0.5f;
}

float LandHeight(glm::vec2 xz)
{
	return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt(xz) : 0.0f;
}

/// The wake's sprites: the smoke sheet, eight cells a row, lying on the sea, blended over what is behind
const particles::Creator& WakeCreator()
{
	static const particles::Creator k_Creator = [] {
		particles::Creator wake;
		wake.kind = particles::Creator::Kind::Sprite;
		wake.className = "BoatWake";
		wake.texture = "smoke";
		wake.spritesPerRow = 8;
		wake.numFrames = 64;
		wake.horizontal = true;
		wake.additive = false;
		return wake;
	}();
	return k_Creator;
}
} // namespace

void BoatLaunchSystem::Play()
{
	Play(Places {});
}

void BoatLaunchSystem::Play(const Places& places)
{
	Start(places, rules::Stage::Launch);
}

void BoatLaunchSystem::PlayArrival(const glm::vec3& start)
{
	Start(Places {.sailingStart = start}, rules::Stage::Sailing);
}

void BoatLaunchSystem::PlayIsleFilm(rules::Film film)
{
	Start(Places {}, rules::Stage::Launch, film);
}

void BoatLaunchSystem::Start(const Places& places, rules::Stage stage, rules::Film film)
{
	// One plays at a time: a new film takes the place of one still playing
	Stop();
	if (!Locator::resources::has_value())
	{
		return;
	}
	_launchClip = LoadMiscClip(rules::k_LaunchClip).value_or(0);
	_sailingClip = LoadMiscClip(rules::k_SailingClip).value_or(0);
	// A film of Creature Isle draws its boat on a clip of its own. The launch clip still gives the end of the film.
	_isleClip = film != rules::Film::Launch ? LoadMiscClip(rules::ClipOf(film)).value_or(0) : 0;
	_places = places;
	_clocks = stage == rules::Stage::Launch ? rules::StartOf(film) : rules::Clocks {.stage = stage};
	_arrival = stage == rules::Stage::Sailing;
	_playing = true;
	// The next frame makes the things of both stages. The frames show those of the stage that plays, and remove all of
	// them at the end of the film.
	_partsWanted = true;
	_boat = BoatMatrix();
}

void BoatLaunchSystem::MakeWantedParts()
{
	if (!_partsWanted)
	{
		return;
	}
	_partsWanted = false;
	// An arrival has no launch
	if (!_arrival)
	{
		_launchParts = MakeParts(rules::Stage::Launch);
	}
	_sailingParts = MakeParts(rules::Stage::Sailing);
	Show(_sailingParts, _clocks.stage == rules::Stage::Sailing);
	PlaceParts();
}

void BoatLaunchSystem::Stop()
{
	FreeParts(_launchParts);
	FreeParts(_sailingParts);
	_partsWanted = false;
	_playing = false;
	_arrival = false;
	_boat.reset();
	_clocks = {};
}

void BoatLaunchSystem::EndInFrame()
{
	FreeParts(_launchParts);
	FreeParts(_sailingParts);
	_playing = false;
	_boat.reset();
	_clocks = {};
}

std::vector<entt::entity>& BoatLaunchSystem::StageParts()
{
	return _clocks.stage == rules::Stage::Launch ? _launchParts : _sailingParts;
}

const std::vector<entt::entity>& BoatLaunchSystem::StageParts() const
{
	return _clocks.stage == rules::Stage::Launch ? _launchParts : _sailingParts;
}

void BoatLaunchSystem::Show(const std::vector<entt::entity>& parts, bool shown)
{
	if (parts.empty() || !Locator::drawnRegistry::has_value())
	{
		return;
	}
	auto& registry = Drawn();
	for (const auto entity : parts)
	{
		if (!registry.Valid(entity) || registry.AllOf<HiddenByState>(entity) != shown)
		{
			continue;
		}
		if (shown)
		{
			registry.Remove<HiddenByState>(entity);
		}
		else
		{
			registry.Assign<HiddenByState>(entity);
		}
	}
	registry.SetDirty();
}

bool BoatLaunchSystem::Shown(const std::vector<entt::entity>& parts) const
{
	return !parts.empty() && Drawn().Valid(parts.front()) && !Drawn().AllOf<HiddenByState>(parts.front());
}

std::vector<entt::entity> BoatLaunchSystem::MakeParts(rules::Stage stage)
{
	auto& registry = Drawn();
	std::vector<entt::entity> parts;
	const auto film = _clocks.film;
	const auto make = [&registry, &parts, stage, film](MeshId mesh, BoatFilmPart::Role role, size_t index, bool animated) {
		const auto entity = registry.Create();
		registry.Assign<Transform>(entity, glm::vec3(0.0f), glm::mat3(1.0f), glm::vec3(1.0f));
		registry.Assign<Mesh>(entity, resources::HashIdentifier(mesh), static_cast<int8_t>(0), static_cast<int8_t>(0));
		registry.Assign<DrawnMatrix>(entity);
		// The boat casts its shadow only on the beach, in the launch of the explorers
		const bool castsShadow =
		    role == BoatFilmPart::Role::Boat && stage == rules::Stage::Launch && film == rules::Film::Launch;
		// In Creature Isle, the plane cuts the boat of the missionaries. A cut boat is drawn by itself, as a posed thing.
		const bool cutByPlane =
		    role == BoatFilmPart::Role::Boat && stage == rules::Stage::Launch && rules::BoatCutByPlane(film);
		const bool white = role == BoatFilmPart::Role::DeckPart && !rules::DeckTakesBoatLight(film);
		registry.Assign<BoatFilmPart>(entity, role, static_cast<uint8_t>(index), 0, castsShadow, cutByPlane, white);
		if (animated || cutByPlane)
		{
			registry.Assign<AnimatedStaticPose>(entity);
		}
		parts.push_back(entity);
	};
	make(MeshId::ObjectArk, BoatFilmPart::Role::Boat, 0, false);
	if (stage == rules::Stage::Launch && film == rules::Film::Launch)
	{
		for (size_t i = 0; i < rules::k_LaunchSailors; ++i)
		{
			make(MeshId::PersonNorseSailor, BoatFilmPart::Role::LaunchSailor, i, true);
		}
	}
	else if (stage == rules::Stage::Launch)
	{
		// In Creature Isle, one sailor stands on the deck of the missionaries' boat. The crashes have only the boat.
		if (film == rules::Film::IsleLaunch)
		{
			make(rules::IsleLaunchSailor().mesh, BoatFilmPart::Role::DeckPart, 0, true);
		}
	}
	else if (!_arrival)
	{
		const auto& deck = rules::DeckParts();
		for (size_t i = 0; i < deck.size(); ++i)
		{
			make(deck.at(i).mesh, BoatFilmPart::Role::DeckPart, i, deck.at(i).clip.has_value());
		}
	}
	registry.SetDirty();
	return parts;
}

void BoatLaunchSystem::FreeParts(std::vector<entt::entity>& parts)
{
	if (!parts.empty() && Locator::drawnRegistry::has_value())
	{
		auto& registry = Drawn();
		for (const auto entity : parts)
		{
			if (registry.Valid(entity) && registry.AllOf<BoatFilmPart>(entity))
			{
				registry.Destroy(entity);
			}
		}
		registry.SetDirty();
	}
	parts.clear();
}

std::optional<glm::mat4> BoatLaunchSystem::BoatMatrix() const
{
	if (_clocks.stage == rules::Stage::Launch && _clocks.film != rules::Film::Launch)
	{
		// In Creature Isle, the boat is turned at the place of its film. The land lifts it by the land's height under it
		// less that under the dry dock of the base game.
		const auto root = HeldRootAt(_isleClip, _clocks.boatTime);
		if (!root.has_value())
		{
			return std::nullopt;
		}
		const auto [place, turn] = IslePlaceOf(_clocks.film);
		const auto at = rules::TurnedLaunchPlace(*root, place, turn);
		const float lift = LandHeight({at.x, at.z}) - LandHeight({rules::k_LaunchPlace.x, rules::k_LaunchPlace.z});
		return rules::TurnedLaunchMatrix(*root, place, turn, lift);
	}
	if (_clocks.stage == rules::Stage::Launch)
	{
		const auto root = RootAt(_launchClip, _clocks.boatTime);
		if (!root.has_value())
		{
			return std::nullopt;
		}
		// The boat keeps to the land as it runs down the beach: lifted by the land under it less that under the dock
		const auto place = rules::LaunchPlace(*root, _places.dock);
		const float lift = LandHeight({place.x, place.z}) - LandHeight({_places.dock.x, _places.dock.z});
		return rules::LaunchMatrix(*root, _places.dock, lift);
	}
	const auto root = RootAt(_sailingClip, _clocks.boatTime);
	if (!root.has_value())
	{
		return std::nullopt;
	}
	return rules::SailingMatrix(*root, _places.sailingStart, _clocks.elapsed);
}

void BoatLaunchSystem::LaunchEffects()
{
	if (Locator::chlapi::has_value())
	{
		for (const auto sample : rules::SoundsPassed(_clocks.previousBoatTime, _clocks.boatTime))
		{
			// A launch sound does not start again while it plays
			Locator::chlapi::value().PlayBankSoundEffect(static_cast<int32_t>(audio::ScriptSoundBank::ScriptSfx), sample,
			                                             {.voicePlayType = pack::AudioBankLoop::Once});
		}
	}
	// In Creature Isle, each frame of a film of Creature Isle changes the times of the spray
	rules::MoveSprayTimes(_sprayTimes, _clocks.film);
	if (!rules::TakeSpray(_clocks) || !_boat.has_value())
	{
		return;
	}
	const auto spray = rules::SprayAt(_clocks.boatTime, _clocks.film, _sprayTimes);
	if (!spray.has_value() || !Locator::explosionSystem::has_value())
	{
		return;
	}
	const auto boat = glm::vec3((*_boat)[3]);
	for (int puff = 0; puff < 2; ++puff)
	{
		// Along the beach is drawn before across it
		const float along = CrtRandom(-spray->spreadAlong, spray->spreadAlong);
		const float across = CrtRandom(-spray->spreadAcross, spray->spreadAcross);
		if (!spray->shown)
		{
			continue;
		}
		const glm::vec3 place {(across + boat.x) + spray->offset.x, boat.y + spray->offset.y, boat.z + along};
		Locator::explosionSystem::value().AddSmoke(place, spray->size, dust_puff::Kind::Smoke, spray->colour);
	}
}

void BoatLaunchSystem::PlaceParts()
{
	const auto& parts = StageParts();
	if (parts.empty() || !_boat.has_value())
	{
		return;
	}
	auto& registry = Drawn();
	Place(parts.front(), *_boat);
	for (size_t i = 1; i < parts.size(); ++i)
	{
		const auto entity = parts.at(i);
		if (_clocks.stage == rules::Stage::Launch && _clocks.film == rules::Film::IsleLaunch)
		{
			// The sailor on the deck plays its clip on the film's time
			const auto& sailor = rules::IsleLaunchSailor();
			Place(entity, rules::OnDeck(sailor, *_boat));
			Pose(entity, *sailor.clip, _clocks.elapsed + sailor.clipOffset);
			continue;
		}
		if (_clocks.stage == rules::Stage::Launch)
		{
			const auto sailor = rules::LaunchSailor(i - 1, _clocks, _places.dock);
			const glm::vec3 at {sailor.xz.x, LandHeight(sailor.xz), sailor.xz.y};
			Place(entity, glm::translate(glm::mat4(1.0f), at) * portable_math::EulerAngleY(-sailor.heading));
			Pose(entity, sailor.clip, sailor.clipTime);
			continue;
		}
		const auto& part = rules::DeckParts().at(i - 1);
		Place(entity, rules::OnDeck(part, *_boat));
		if (part.clip.has_value())
		{
			Pose(entity, *part.clip, _clocks.elapsed + part.clipOffset);
		}
	}
	registry.SetDirty();
}

void BoatLaunchSystem::Update(uint32_t milliseconds)
{
	if (!_playing || !Locator::drawnRegistry::has_value() || !Locator::resources::has_value())
	{
		return;
	}
	MakeWantedParts();
	const auto* launch = ClipOf(_launchClip);
	const auto* sailing = ClipOf(_sailingClip);
	const rules::ClipLengths lengths {
	    .launch = launch != nullptr ? static_cast<int32_t>(launch->GetPlayTime()) : 0,
	    .sailing = sailing != nullptr ? static_cast<int32_t>(sailing->GetPlayTime()) : 0,
	    .sailingLoops = sailing == nullptr || sailing->IsLooping(),
	};
	switch (rules::Advance(_clocks, static_cast<int32_t>(milliseconds), lengths))
	{
	case rules::Step::Ended:
		// The film goes from view at once
		EndInFrame();
		return;
	case rules::Step::SailingBegan:
		// The boat at sea and its deck are drawn from the next frame. The things of the launch stay hidden until the film
		// ends, so that the things of the sailing keep their order in the draw.
		Show(_launchParts, false);
		_boat.reset();
		return;
	case rules::Step::Continues:
		break;
	}
	if (!Shown(StageParts()))
	{
		Show(StageParts(), true);
	}
	_boat = BoatMatrix();
	if (_clocks.stage == rules::Stage::Launch)
	{
		LaunchEffects();
	}
	PlaceParts();
}

void BoatLaunchSystem::CollectDrawFrame(particles::draw::Frame& frame) const
{
	if (!_playing || _clocks.stage != rules::Stage::Sailing || !_boat.has_value() || !Shown(_sailingParts))
	{
		return;
	}
	const particles::draw::Sources sources {
	    .textures = [](std::string_view /*texture*/) -> std::optional<std::pair<entt::id_type, entt::id_type>> {
		    return std::pair {k_SmokeSheet.value(), k_SmokeSheetAlpha.value()};
	    },
	    .playerColour = {},
	    .random = {},
	    .symbolsInARow = static_cast<int>(players_symbols::SquaresInARowFor(ecs::game_players::Count())),
	};
	particles::Effect::DrawWalk walk;
	for (const auto phase : _clocks.wakes)
	{
		const auto wake = rules::WakeAt(phase, *_boat);
		if (!wake.shown)
		{
			continue;
		}
		// Each is sorted by itself among what blends
		walk.Clear();
		walk.steps.push_back({.chain = false, .index = 0});
		walk.atoms.push_back({
		    .creator = &WakeCreator(),
		    .position = wake.position,
		    // The sprite's turn is read from the rotation about the vertical
		    .rotation = glm::mat3(portable_math::EulerAngleY(-wake.angle)),
		    .scale = wake.halfWidth,
		    .stretch = wake.aspect,
		    .alpha = static_cast<float>(wake.alpha),
		    .frame = static_cast<float>(wake.cell),
		    .rgb = {0xFF, 0xFF, 0xFF},
		});
		particles::draw::AddEffect(frame, walk, particles::draw::DrawPath::Sorted, wake.position,
		                           particles::draw::k_NeutralPlayer, sources);
	}
}

BoatLaunchSystemInterface::State BoatLaunchSystem::GetState() const
{
	return {.playing = _playing,
	        .clocks = _clocks,
	        .places = _places,
	        .boat = _boat,
	        .parts = _playing && Shown(StageParts()) ? static_cast<uint32_t>(StageParts().size()) : 0u,
	        .arrival = _playing && _arrival,
	        .sprayTimes = _sprayTimes};
}
