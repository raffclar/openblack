/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "GestureSystem.h"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

#include <GestureFile.h>
#include <LHVM.h>
#include <entt/core/hashed_string.hpp>
#include <glm/common.hpp>
#include <glm/vector_relational.hpp>
#include <spdlog/spdlog.h>

#include "3D/LandIslandInterface.h"
#include "Commands/PlayerCommands.h"
#include "Creature/LeashRules.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureLeash.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/SpellSeed.h"
#include "ECS/Registry.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/HandGrabSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/HelpProfileSystemInterface.h"
#include "ECS/Systems/LeashSystemInterface.h"
#include "ECS/Systems/MagicSystemInterface.h"
#include "ECS/Systems/MiracleFxSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/PlayerCommandSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "FileSystem/FileSystemInterface.h"
#include "Gestures/GestureTrailBuilder.h"
#include "Help/HelpProfile.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Resources/ResourcesInterface.h"
#include "ScriptHeaders/ScriptStart.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using openblack::gesture::Purpose;

namespace
{
/// The game's templates in the resource caches
constexpr auto k_TemplatesId = entt::hashed_string("gestures/templates");

/// How long a recognised gesture shows in the debug window
constexpr float k_RecognisedShownSeconds = 10.0f;

/// The help counts an event of the player's input at the turn of its next report, if the help is there
void Help(uint32_t event)
{
	if (Locator::helpProfileSystem::has_value())
	{
		Locator::helpProfileSystem::value().Report(event);
	}
}

/// A scribble shakes the hand: the shake sound plays and a band flies off the hand
void ShakeHand()
{
	if (Locator::miracleFxSystem::has_value())
	{
		Locator::miracleFxSystem::value().HandShaken();
	}
}

/// Whether a gesture may ask the player's icons for the miracle of a seed
bool Requestable(PlayerNames player, SpellSeedType seed)
{
	return Locator::spellIconSystem::has_value() && Locator::spellIconSystem::value().ValidForRequest(player, seed);
}

/// The seed of the last miracle that went into the player's hand
SpellSeedType LastSeedGained(PlayerNames player)
{
	return Locator::spellIconSystem::has_value() ? Locator::spellIconSystem::value().LastSeedGained(player)
	                                             : SpellSeedType::None;
}

/// The request for a miracle goes as a command: the icon gives the miracle at the start of a later turn
void SendRequest(player_commands::Action request)
{
	if (Locator::playerCommandSystem::has_value())
	{
		Locator::playerCommandSystem::value().Submit(std::move(request));
	}
}

} // namespace

std::optional<gesture::TrailSymbol> GestureSystem::TrailSymbolOf(GestureType gesture) const
{
	if (!Locator::resources::has_value())
	{
		return std::nullopt;
	}
	const auto& paths = Locator::resources::value().GetCameraPaths();
	for (const auto type : {gesture, GestureType::Circle})
	{
		const auto id = fmt::format("symbol/PathSymbol{}", static_cast<uint32_t>(type));
		if (!paths.Contains(entt::hashed_string(id.c_str()).value()))
		{
			continue;
		}
		const auto path = paths.Handle(entt::hashed_string(id.c_str()));
		// The symbol comes only from the points of the path, so a path that made a symbol before gives the same symbol.
		// The kept handle holds the path, so a new path never has the address of a kept one.
		const auto kept = std::ranges::find(_symbols, &*path, [](const KeptSymbol& each) { return &*each.path; });
		if (kept != _symbols.end())
		{
			return kept->symbol;
		}
		std::vector<glm::vec3> points;
		points.reserve(path->GetPoints().size());
		for (const auto& point : path->GetPoints())
		{
			points.push_back(point.position);
		}
		return _symbols.emplace_back(KeptSymbol {.path = path, .symbol = gesture::MakeTrailSymbol(points)}).symbol;
	}
	return std::nullopt;
}

GestureSystem::GestureSystem(gesture_hints::EditionRules rules, gesture::SeedShakeRule seedShake)
    : _rules(rules)
    , _seedShake(seedShake)
{
}

std::optional<gesture::TrailSymbol> GestureSystem::GetSymbol(GestureType gesture) const
{
	return TrailSymbolOf(gesture);
}
GestureSystem::~GestureSystem() = default;

std::vector<GestureEvent> GestureSystem::TakeEvents()
{
	return std::exchange(_events, {});
}

void GestureSystem::Inject(const GestureEvent& event)
{
	_events.push_back(event);
}

void GestureSystem::Reset()
{
	// The path being drawn is the hand's, not the land's: it is kept, and goes as usual once the camera has moved to
	// the new land
	_events.clear();
	_drawing.clear();
	_picker.Close();
	_leashPutOnByGesture = false;
	_seedTurnedOnLand = false;
	_selection.Close();
	_circleSeconds = 0.0f;
	_circleGesture = GestureType::None;
	_keptGesture = GestureType::None;
	_powerUpGestures = {GestureType::None, GestureType::None, GestureType::None};
	_askedPowerUp = GestureType::None;
	_lastRecognised.reset();
	_requests.clear();
	// A new land: no hints, and the collars start unturned; the row's fade carries on
	_hints.hints.clear();
	_hints.collars = {};
	// and the seeds pictured go, with their effects
	for (const auto& [magic, picture] : _hints.seeds)
	{
		if (picture.holderEffect.has_value() && Locator::particleRuleSystem::has_value())
		{
			Locator::particleRuleSystem::value().Delete(*picture.holderEffect);
		}
	}
	_hints.seeds.clear();
}

void GestureSystem::ForgetPath()
{
	_recorder.Reset();
	_sampleLastPlace = false;
}

void GestureSystem::SeedFirstTurnInHand()
{
	StartPowerUps();
	// The path starts again from the last place of the pointer
	ForgetPath();
	_sampleLastPlace = true;
	_seedTurnedOnLand = true;
	// The power-up that the seed has counts as the one asked for: the gesture of the first seed that casts its miracle,
	// none for a plain miracle
	if (!Locator::magicSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto held = Locator::magicSystem::value().GetHeldSeed();
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* seed =
	    held.has_value() && registry.Valid(*held) ? registry.TryGet<const ecs::components::SpellSeed>(*held) : nullptr;
	if (seed == nullptr)
	{
		return;
	}
	const auto& info = Locator::infoConstants::value();
	const auto type = magic::GetMagicTypeFromPowerUpLevel(magic::GetSpellSeedInfo(info, seed->seedType), seed->powerUp);
	_askedPowerUp = magic::GetPowerUpGestureForMagicType(info, type).gesture;
}

void GestureSystem::PoweredUpCast()
{
	// The hand starts its power-ups again, which forgets the power-up asked for. The hand keeps that power-up for the
	// check of its next cast.
	const auto asked = _askedPowerUp;
	StartPowerUps();
	_keptGesture = gesture::KeptAfterCast(_keptGesture, true, asked);
}

GestureType GestureSystem::KeepForLandCast()
{
	_keptGesture = gesture::KeptForLandCast(_circleSeconds > 0.0f, _circleGesture);
	return _keptGesture;
}

void GestureSystem::StartPowerUps()
{
	_circleSeconds = 0.0f;
	_askedPowerUp = GestureType::None;
	_powerUpGestures = {GestureType::None, GestureType::None, GestureType::None};
	if (!Locator::magicSystem::has_value() || !Locator::infoConstants::has_value())
	{
		return;
	}
	const auto held = Locator::magicSystem::value().GetHeldSeed();
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* seed =
	    held.has_value() && registry.Valid(*held) ? registry.TryGet<const ecs::components::SpellSeed>(*held) : nullptr;
	if (seed == nullptr)
	{
		return;
	}
	const auto& seedInfo = magic::GetSpellSeedInfo(Locator::infoConstants::value(), seed->seedType);
	// A level is offered when the seed has it, comes from an icon, and that icon can charge the level for the player
	std::array<bool, 3> offered {};
	if (seed->hasIcon && Locator::spellIconSystem::has_value())
	{
		const auto& icons = Locator::spellIconSystem::value();
		const auto icon = icons.IconOfSeed(*held);
		for (size_t level = 0; level < offered.size(); ++level)
		{
			offered.at(level) = seedInfo.magicTypes.at(level + 1) != MagicType::None &&
			                    icons.ValidForPowerUp(icon, seed->player, static_cast<int>(level));
		}
	}
	_powerUpGestures = gesture::OfferedPowerUps(seedInfo.powerUpGestures, offered);
}

void GestureSystem::DrawPath(std::vector<glm::vec2> path, bool holdingAction)
{
	_drawing.assign(path.begin(), path.end());
	_drawingHoldsAction = holdingAction;
	// A drawing starts afresh, as the game's hand does once it has rested
	ForgetPath();
	_pause = 0.0f;
}

std::span<const gestures::GestureTemplate> GestureSystem::GetTemplates() const
{
	if (_templates == nullptr)
	{
		return {};
	}
	return _templates->GetTemplates();
}

void GestureSystem::LoadTemplates()
{
	if (_templatesTried || !Locator::resources::has_value() || !Locator::filesystem::has_value())
	{
		return;
	}
	_templatesTried = true;
	auto& cache = Locator::resources::value().GetGestureTemplates();
	try
	{
		if (!cache.Contains(k_TemplatesId.value()))
		{
			const auto path = Locator::filesystem::value().GetPath<filesystem::Path::Data>() / "Gestures.jty";
			cache.Load(k_TemplatesId.value(), resources::GestureTemplatesLoader::FromDiskTag {}, path);
		}
		_templates = cache.Handle(k_TemplatesId.value()).handle();
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "Loaded {} gesture templates", _templates->GetTemplates().size());
	}
	catch (const std::runtime_error& error)
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("game"), "No gestures can be recognised: {}", error.what());
	}
}

gesture::HandContext GestureSystem::ContextOf(const Frame& frame)
{
	const auto player = frame.player;
	gesture::HandContext context;
	context.actionHeld = frame.actionHeld || (!_drawing.empty() && _drawingHoldsAction);
	const auto* info = Locator::infoConstants::has_value() ? &Locator::infoConstants::value() : nullptr;
	if (info != nullptr)
	{
		const auto& spellSystem = info->spellSystem;
		context.specialMoveGesture = spellSystem.creatureSpecialMoveGesture;
		context.leashGesture = spellSystem.leashSelectionStart;
		context.leashGestures = spellSystem.leashSelectionGestures;
	}

	// The seed in the hand
	std::optional<entt::entity> seedEntity;
	if (Locator::magicSystem::has_value())
	{
		seedEntity = Locator::magicSystem::value().GetHeldSeed();
	}
	if (seedEntity.has_value() && info != nullptr)
	{
		const auto& registry = Locator::entitiesRegistry::value();
		if (const auto* seed = registry.TryGet<ecs::components::SpellSeed>(*seedEntity); seed != nullptr)
		{
			const auto& seedInfo = magic::GetSpellSeedInfo(*info, seed->seedType);
			// Only a seed made at an icon of the player's worship can be powered up
			context.seed = gesture::HandContext::Seed {.type = seed->seedType,
			                                           .ready = seed->ready,
			                                           .cast = seed->lastCastType != MagicType::None,
			                                           .sizingGesture = seedInfo.sizingGesture,
			                                           .powerUpGestures = _powerUpGestures,
			                                           .powerUp = seed->powerUp,
			                                           .askedPowerUp = _askedPowerUp,
			                                           .canPowerUp = seed->hasIcon};
			context.inInfluence = Locator::magicSystem::value().IsHandInInfluence();
			context.seedShake = _seedShake;
		}
	}
	// A thing other than a seed in the hand, which a scribble in the player's influence shakes out
	if (!seedEntity.has_value() && Locator::handGrabSystem::has_value())
	{
		const auto& hand = Locator::handGrabSystem::value();
		context.holdingObject = hand.GetHeldOf(player).has_value();
		if (context.holdingObject)
		{
			context.inInfluence = hand.IsInInfluenceOf(player);
		}
	}
	// An icon at the sites of the player's temple that charges a miracle for the empty hand, which a scribble stops
	if (!seedEntity.has_value() && !context.holdingObject && Locator::spellIconSystem::has_value() &&
	    Locator::worshipSiteSystem::has_value())
	{
		const auto temple = Locator::worshipSiteSystem::value().TempleOf(player);
		context.iconCharging = Locator::spellIconSystem::value().ChargesFor(temple, player);
	}
	// A circle stays remembered until its time is up, the hand starts its power-ups again, or the land changes
	context.circleRemembered = _circleSeconds > 0.0f;

	// The player's creature and its leash
	if (Locator::leashSystem::has_value())
	{
		const auto& leashes = Locator::leashSystem::value();
		if (const auto creature = leashes.PlayersCreature(player))
		{
			gesture::HandContext::Creature state;
			state.fighting =
			    Locator::creatureFightSystem::has_value() && Locator::creatureFightSystem::value().IsFighting(*creature);
			state.leashed = leashes.IsLeashed(*creature);
			state.tied = leashes.TiedTo(*creature).has_value();
			for (size_t i = 0; i < creature_leash::k_Types.size(); ++i)
			{
				state.knows.at(i) = leashes.Knows(*creature, creature_leash::k_Types.at(i));
			}
			state.worn = state.leashed ? leashes.TypeOf(*creature) : LeashType::None;
			const auto* picked = Locator::entitiesRegistry::value().TryGet<const ecs::components::CreatureLeash>(*creature);
			state.current = state.leashed ? state.worn : (picked != nullptr ? picked->selected : LeashType::Rope);
			context.creature = state;
		}
	}
	// The player's creature in a duel waits for its special move and the fight miracles it knows, while it takes moves
	if (const auto fighter =
	        Locator::creatureFightSystem::has_value() ? Locator::creatureFightSystem::value().PlayersFighter() : std::nullopt)
	{
		auto& state = context.creature.has_value() ? *context.creature : context.creature.emplace();
		const auto& registry = Locator::entitiesRegistry::value();
		const auto* fighting = registry.TryGet<const ecs::components::CreatureFighting>(*fighter);
		state.fighting = true;
		state.directsFight = Locator::creatureFightSystem::value().DirectsFight();
		state.takesFightMoves = fighting != nullptr && fighting->fighter.queue.Size() < creature_fight::MoveQueue::k_Capacity;
		const auto* mind = registry.TryGet<const ecs::components::CreatureMindState>(*fighter);
		const auto* knowledge = mind != nullptr && mind->learnt.has_value() ? &mind->learnt->knowledge : nullptr;
		if (info != nullptr && knowledge != nullptr)
		{
			// The seeds marked for fights, by the miracle each casts unpowered, each with its seed for its hint. In
			// Creature Isle, the creature must also have seen the miracle often enough.
			for (const auto& miracle : magic::KnownFightMiracles(*info, knowledge->miraclesKnown))
			{
				if (Locator::creatureMindSystem::has_value() &&
				    !Locator::creatureMindSystem::value().WaitsForFightMiracle(*fighter, miracle.magic))
				{
					continue;
				}
				state.fightMiracles.push_back({.gesture = magic::GetSpellSeedInfo(*info, miracle.seed).gesture,
				                               .magic = miracle.magic,
				                               .seed = miracle.seed});
			}
		}
	}
	context.pickerOpen = _picker.open;
	if (Locator::entitiesRegistry::has_value())
	{
		const auto& globals = Locator::entitiesRegistry::value().Context();
		const bool networkGame = Locator::time::has_value() && Locator::time::value().IsNetworkGame();
		context.hiddenScriptLand =
		    gesture::HiddenScriptLand(globals.mapScriptGlobals.landNumber, globals.skirmish, networkGame);
	}

	// The miracle selection, and what the player's icons offer to the gestures that open it or call a miracle again
	if (info != nullptr)
	{
		context.ownSelectionGesture = info->spellSystem.selectionSystemGestureNonCreature;
		context.creatureSelectionGesture = info->spellSystem.selectionSystemGestureCreature;
		context.repeatGesture = info->spellSystem.selectionSystemGestureR;
	}
	if (Locator::spellIconSystem::has_value())
	{
		const auto& icons = Locator::spellIconSystem::value();
		context.handReady = icons.IsHandReady(player);
		context.ownSelectionOffered = !icons.SeedsForSelection(player, context.ownSelectionGesture).empty();
		context.creatureSelectionOffered = !icons.SeedsForSelection(player, context.creatureSelectionGesture).empty();
		context.lastSeed = LastSeedGained(player);
		context.repeatOffered = icons.ValidForRequest(player, context.lastSeed);
	}
	if (_selection.IsOpen())
	{
		context.selection =
		    gesture::HandContext::Selection {.openedWith = _selection.OpenedWith(), .waiting = _selection.Waiting()};
	}
	return context;
}

void GestureSystem::Update(const Frame& frame)
{
	// The camera moved in its update after the last frame's pass. The turn's pass that follows sees the same move.
	_cameraMoved = _lastCameraEye.has_value() && *_lastCameraEye != frame.view.cameraEye;
	_lastCameraEye = frame.view.cameraEye;
	// The messages of the buttons come in the frame's pass only, so the turn's pass does not start the path again
	_restartInThisPass = std::exchange(_restartAtArmedPress, false);
	_forgetInThisPass = std::exchange(_forgetAtPress, false);
	Pass(frame, gesture::StepsOfFramePass(frame.buttonMessages));
	_restartInThisPass = false;
	_forgetInThisPass = false;
}

void GestureSystem::InterfaceTurn(const Frame& frame)
{
	// The times of the gestures count only in the frame's pass
	auto turn = frame;
	turn.seconds = 0.0f;
	Pass(turn, 1);
}

void GestureSystem::Pass(const Frame& frame, uint32_t steps)
{
	LoadTemplates();
	// A path that a miracle's first turn in the hand started again takes the place that was the last before this pass
	const auto placeBefore = _lastPlace;
	// The interface keeps the last place of the pointer, also when the path takes no sample
	if (!frame.places.empty())
	{
		_lastPlace = frame.places.back();
	}
	if (frame.view.screenSize.x > 0.0f && frame.view.screenSize.y > 0.0f)
	{
		_screenAspect = frame.view.screenSize.x / frame.view.screenSize.y;
	}
	if (_lastRecognised.has_value())
	{
		_lastRecognised->age += frame.seconds;
		if (_lastRecognised->age > k_RecognisedShownSeconds)
		{
			_lastRecognised.reset();
		}
	}
	// The places of the pass come first. Then each message of a button does the gesture step, and its times count down
	// again each time.
	for (uint32_t step = 0; step < steps; ++step)
	{
		Step(frame, step == 0, placeBefore);
	}
}

void GestureSystem::Step(const Frame& frame, bool samples, std::optional<glm::vec2> placeBefore)
{
	// The step does nothing, and the hand forgets the path, while one of these is true:
	// - the hand does not draw over the world (a path drawn for the testbed continues),
	// - the hand holds a creature, or a field, fish farm or pile that it takes from,
	// - a front-end box shows.
	// Then no time of the gestures counts down.
	if ((!frame.overWorld && _drawing.empty()) || frame.handLocked || frame.frontEndBox)
	{
		ForgetPath();
		return;
	}

	_circleSeconds = std::max(_circleSeconds - frame.seconds, 0.0f);

	// The leash picker stays open while the player's leash is on the creature, or after the leash gesture put the leash
	// on. It closes after a while.
	auto context = ContextOf(frame);
	const bool staysOpen = context.creature.has_value() && (context.creature->leashed || _leashPutOnByGesture);
	const auto timeout =
	    Locator::infoConstants::has_value() ? Locator::infoConstants::value().spellSystem.leashSelectionSystemTimeOut : 25.0f;
	context.pickerOpen = _picker.Update(frame.seconds, timeout, staysOpen);
	// While the hand powers up the miracle in it, or directs the duel of the creature, the miracle selection and the
	// leash picker close
	const bool directsFight = context.creature.has_value() && context.creature->directsFight;
	const bool poweringUp = context.seed.has_value() && context.seed->ready && !context.seed->cast && context.seed->canPowerUp;
	if (directsFight || poweringUp)
	{
		_picker.Close();
		_selection.Close();
		context.pickerOpen = false;
		context.selection.reset();
	}
	StepSelection(context, frame);
	_requests = gesture::Requests(context);
	RefreshHints();
	// The chain follows the hand while it powers up the miracle in it, holds one that a circle sizes, or draws the
	// gestures of the open selection. Once a miracle did its first turn in the hand on this land, or the selection
	// opened on this land, the chain follows the hand while it holds any miracle.
	_gesturing = _selection.IsOpen() || gesture::ChainFollows(context.seed, _seedTurnedOnLand);

	if (samples)
	{
		// A path that a miracle's first turn in the hand started again gets the last place of the pointer first
		if (_sampleLastPlace && placeBefore.has_value())
		{
			RecordPoint(ToReference(*placeBefore, frame), frame);
		}
		_sampleLastPlace = false;
		// The path takes a sample at each place of the pointer that the interface got, not at the frames
		for (const auto place : frame.places)
		{
			SampleCursor(place, frame);
		}
		// A press that directed the fight came after the places: the hand forgets the path
		if (std::exchange(_forgetInThisPass, false))
		{
			ForgetPath();
		}
		// The press that armed a miracle came after the places: the path starts again from the last place of the pointer
		if (std::exchange(_restartInThisPass, false))
		{
			ForgetPath();
			if (_lastPlace.has_value())
			{
				RecordPoint(ToReference(*_lastPlace, frame), frame);
			}
		}
	}

	// After the places, a ready fire seed in the hand takes the fireball under the hand into it. The send
	// wipes the path.
	if (Locator::magicSystem::has_value())
	{
		Locator::magicSystem::value().TakeInFireBallUnderHand();
	}

	// After the places, the interface looks at the path. A move of the camera wipes the path that the hand draws, but
	// not while the camera shakes. The fight view that shows a fight in its arena, and the camera that follows the
	// creature, let the player draw while they move.
	if (_cameraMoved && !frame.cameraShaking && !frame.cameraLetsHandDraw)
	{
		_recorder.Reset();
	}
	// The rest after a recognised gesture counts down after the samples
	_pause = std::max(_pause - frame.seconds, 0.0f);

	// While the hand directs the fight, the held Move button wipes the path, and no gesture is recognised
	if (frame.moveHeldInFight)
	{
		ForgetPath();
		return;
	}

	// The first gesture waited for that the whole path draws is acted on
	Recognise(frame, context);
}

glm::vec2 GestureSystem::ToReference(glm::vec2 pixel, const Frame& frame)
{
	return pixel * gesture::ReferencePerPixel(frame.view.screenSize);
}

bool GestureSystem::RecordPoint(glm::vec2 point, const Frame& frame)
{
	// No sample while the game is paused, or for a short time after a gesture is recognised
	if (frame.paused || _pause > 0.0f)
	{
		return false;
	}
	const auto toReference = ToReference({1.0f, 1.0f}, frame).y;
	const auto land = frame.view.landAt ? frame.view.landAt(point / toReference) : std::nullopt;
	// A point of the land at the world's origin counts as no land: the land under the last point stands in
	if (land.has_value() && gesture::IsOnLand(*land))
	{
		_recorder.AddPoint(point, *land);
	}
	else
	{
		_recorder.AddPoint(point);
	}
	return true;
}

void GestureSystem::SampleCursor(glm::vec2 cursor, const Frame& frame)
{
	// A path drawn for the testbed keeps its next point until the game runs again
	if (frame.paused)
	{
		return;
	}
	glm::vec2 point = ToReference(cursor, frame);
	if (!_drawing.empty())
	{
		point = _drawing.front();
		_drawing.pop_front();
	}
	RecordPoint(point, frame);
}

void GestureSystem::Recognise(const Frame& frame, const gesture::HandContext& context)
{
	const auto templates = GetTemplates();
	if (templates.empty() || _requests.empty() || _recorder.Empty())
	{
		return;
	}
	const auto keys = _recorder.KeyPoints();
	auto requests = _requests;
	size_t next = 0;
	while (next < requests.size())
	{
		const auto request = requests.at(next++);
		const auto match = gesture::Recognise(templates, request.gesture, keys, _screenAspect);
		if (!match.has_value())
		{
			continue;
		}
		// The help counts some gestures, from what the hand held as the player drew them
		if (const auto event = gesture::HelpEventOf(request, context); event.has_value())
		{
			Help(*event);
		}
		if (Act(request, *match, frame))
		{
			break;
		}
		// A fight miracle that did not meet the opponent stops the fight's gestures. The hand tries the gestures that
		// follow them.
		if (request.purpose == Purpose::FightMiracle)
		{
			next = gesture::AfterFightMiss(requests, next);
			continue;
		}
		// A gesture of the selection that matched no miracle does nothing. The selection waits for no more of its
		// gestures this frame, and the hand tries the other gestures as it is now.
		std::vector<gesture::Request> rest;
		for (const auto& other : gesture::Requests(ContextOf(frame)))
		{
			if (other.purpose != Purpose::SelectMiracle && other.purpose != Purpose::CloseSelection)
			{
				rest.push_back(other);
			}
		}
		requests = std::move(rest);
		next = 0;
	}
}

void GestureSystem::StepSelection(gesture::HandContext& context, const Frame& frame)
{
	if (!_selection.IsOpen())
	{
		return;
	}
	// The selection does its step only while the hand draws over the world, and not while the creature takes fight
	// moves or the hand powers up its miracle
	if (frame.moveHeldInFight || (!frame.overWorld && _drawing.empty()))
	{
		return;
	}
	// Without space in the hand, the selection closes
	if (!context.handReady)
	{
		_selection.Close();
		context.selection.reset();
		return;
	}
	// Time passes. When the time is up, the selection still waits for its gestures this frame, but the other gestures
	// act as if it were closed.
	const float timeout =
	    Locator::infoConstants::has_value() ? Locator::infoConstants::value().spellSystem.selectionSystemTimeOut : 30.0f;
	_selection.Update(frame.seconds, timeout);
	if (context.selection.has_value())
	{
		context.selection->open = _selection.IsOpen();
		// With no gesture to wait for, the selection closes and does nothing more this frame
		if (context.selection->waiting.empty())
		{
			_selection.Close();
			context.selection.reset();
		}
	}
}

bool GestureSystem::OpenSelection(GestureType opening, PlayerNames player)
{
	if (!Locator::spellIconSystem::has_value() || !Locator::infoConstants::has_value() || opening == GestureType::None)
	{
		return false;
	}
	const auto& info = Locator::infoConstants::value();
	std::vector<gesture::SelectionOffer> offers;
	for (const auto seed : Locator::spellIconSystem::value().SeedsForSelection(player, opening))
	{
		const auto& seedInfo = magic::GetSpellSeedInfo(info, seed);
		offers.push_back({.seed = seed, .chain = {seedInfo.selectionGesture, seedInfo.gesture, seedInfo.gestureStage2}});
	}
	if (!_selection.Open(opening, offers))
	{
		return false;
	}
	for (const auto& offer : offers)
	{
		SPDLOG_LOGGER_INFO(spdlog::get("game"), "The miracle selection offers seed {} for gesture {}",
		                   static_cast<int>(offer.seed), gesture::Name(offer.chain.at(1)));
	}
	// The selection closes the leash picker. From now on this land, the chain also follows every miracle in the hand.
	_picker.Close();
	_seedTurnedOnLand = true;
	return true;
}

bool GestureSystem::OpenSelectionByKey(PlayerNames player)
{
	const bool handReady = Locator::spellIconSystem::has_value() && Locator::spellIconSystem::value().IsHandReady(player);
	if (_selection.IsOpen() && !handReady)
	{
		_selection.Close();
	}
	if (_selection.IsOpen() || !handReady || !Locator::infoConstants::has_value())
	{
		return false;
	}
	return OpenSelection(Locator::infoConstants::value().spellSystem.selectionSystemGestureNonCreature, player);
}

bool GestureSystem::RepeatMiracleByKey(PlayerNames player)
{
	const bool handReady = Locator::spellIconSystem::has_value() && Locator::spellIconSystem::value().IsHandReady(player);
	if (_selection.IsOpen() && !handReady)
	{
		_selection.Close();
	}
	if (_selection.IsOpen() || !handReady || !Requestable(player, LastSeedGained(player)))
	{
		return false;
	}
	// The key gives no help event and lays no trail, unlike the R gesture
	SendRequest(player_commands::MiracleRepeat {});
	return true;
}

void GestureSystem::LayTrail(GestureType gesture, const gesture::Match& match, const Frame& frame) const
{
	if (!Locator::particleRuleSystem::has_value() || !frame.view.trailPointUnder)
	{
		return;
	}
	const auto points = gesture::TrailLandPoints(_recorder);
	const auto symbol = TrailSymbolOf(gesture);
	if (points.size() < gesture::k_RecognitionShownPoints || !symbol.has_value())
	{
		return;
	}
	// The path's box in the screen's pixels
	const auto toPixels = 1.0f / gesture::ReferencePerPixel(frame.view.screenSize);
	auto box = gesture::GestureBox(_recorder, match);
	box.min *= toPixels;
	box.max *= toPixels;
	auto trail = gesture::BuildTrail(points, box, *symbol,
	                                 {.cameraForward = frame.view.cameraForward, .pointUnder = frame.view.trailPointUnder});
	if (trail.has_value())
	{
		Locator::particleRuleSystem::value().AddGestureTrail(std::make_shared<particles::GestureTrail>(std::move(*trail)));
	}
}

void GestureSystem::ShowGestureOnLand(GestureType gesture, glm::vec3 corner, float size, std::optional<glm::vec3> heardAt)
{
	if (gesture == GestureType::None || !Locator::particleRuleSystem::has_value())
	{
		return;
	}
	const auto symbol = TrailSymbolOf(gesture);
	if (!symbol.has_value())
	{
		return;
	}
	const auto landHeight = [](float x, float z) {
		return Locator::terrainSystem::has_value() ? Locator::terrainSystem::value().GetHeightAt({x, z}) : 0.0f;
	};
	auto trail = gesture::LandGestureTrail(*symbol, corner, size, landHeight);
	trail.heardAt = heardAt;
	Locator::particleRuleSystem::value().AddGestureTrail(std::make_shared<particles::GestureTrail>(std::move(trail)));
}

bool GestureSystem::Act(const gesture::Request& request, const gesture::Match& match, const Frame& frame)
{
	const auto box = gesture::GestureBox(_recorder, match);
	const auto handAt = _recorder.Empty() ? glm::vec3(0.0f) : _recorder.At(_recorder.Count() - 1).world;
	SPDLOG_LOGGER_INFO(spdlog::get("game"), "Gesture recognised: {} ({}), template {}{}", gesture::Name(request.gesture),
	                   gesture::Name(request.purpose), match.templateIndex, match.mirrored ? " mirrored" : "");
	_lastRecognised = Recognised {.request = request, .match = match, .box = box, .number = ++_recognisedCount};

	// The gestures of the selection act first: what they do decides whether the trail shows and the hand rests
	bool shown = gesture::ShowsRecognition(request.purpose);
	bool forgets = true;
	std::optional<player_commands::Action> requested;
	auto step = gesture::SelectionStep::Nothing;
	switch (request.purpose)
	{
	case Purpose::OpenSelection:
		// A selection that has nothing to offer stays closed, and the hand keeps its path
		if (OpenSelection(request.gesture, frame.player))
		{
			step = gesture::SelectionStep::Opened;
		}
		else
		{
			shown = false;
			forgets = false;
		}
		break;
	case Purpose::SelectMiracle:
	{
		const auto outcome =
		    _selection.Recognised(request.gesture, [&frame](SpellSeedType seed) { return Requestable(frame.player, seed); });
		if (outcome.kind == gesture::MiracleSelection::Outcome::Kind::Unmatched)
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Gesture {} matched no miracle of the selection",
			                   gesture::Name(request.gesture));
			_requests = gesture::Requests(ContextOf(frame));
			return false;
		}
		step = gesture::SelectionStep::Advanced;
		if (outcome.kind == gesture::MiracleSelection::Outcome::Kind::Chosen)
		{
			step = gesture::SelectionStep::Chosen;
			requested = player_commands::MiracleRequest {.seed = outcome.seed};
		}
		break;
	}
	case Purpose::CloseSelection:
		ShakeHand();
		_selection.Close();
		step = gesture::SelectionStep::Closed;
		break;
	case Purpose::RepeatMiracle:
		step = gesture::SelectionStep::Repeated;
		requested = player_commands::MiracleRepeat {};
		break;
	case Purpose::FightMiracle:
		// The miracle goes into the fight's queue only when the line from the creature to its opponent meets the
		// opponent's skin. If not, the gesture does nothing: it shows no trail, and the hand keeps its path.
		if (!Locator::creatureFightSystem::has_value() || !Locator::creatureFightSystem::value().GestureSpell(request.magic))
		{
			SPDLOG_LOGGER_INFO(spdlog::get("game"), "Gesture {} did not meet the opponent", gesture::Name(request.gesture));
			return false;
		}
		break;
	default:
		break;
	}
	for (const auto event : gesture::HelpEventsOf(step))
	{
		Help(event);
	}

	// Every gesture but a scribble leaves its trail on the land, heard as it appears, once enough of its path lies on
	// the land
	if (shown)
	{
		LayTrail(request.gesture, match, frame);
	}

	// The request goes as a command. At the turn, the icon of the miracle gives it, or starts to charge it, if it
	// still may.
	if (requested.has_value())
	{
		SendRequest(std::move(*requested));
	}

	auto* leashes = Locator::leashSystem::has_value() ? &Locator::leashSystem::value() : nullptr;
	// Set apart from its declaration: GCC on ARM otherwise takes the optional for possibly uninitialised
	std::optional<entt::entity> creature = std::nullopt;
	if (leashes != nullptr)
	{
		creature = leashes->PlayersCreature(frame.player);
	}
	const auto eventsBefore = _events.size();
	switch (request.purpose)
	{
	case Purpose::SizeCircle:
	{
		// The circle's middle on the land under the middle of its box, and its size across the land: its edge is as far
		// from the eye as its middle
		const auto toPixels = 1.0f / gesture::ReferencePerPixel(frame.view.screenSize);
		const gesture::ScreenBox boxInPixels {.min = box.min * toPixels, .max = box.max * toPixels};
		const auto middle =
		    frame.view.landAt ? frame.view.landAt(glm::vec2(gesture::CircleMiddlePixel(boxInPixels))) : std::nullopt;
		// Over the sky there is no middle on the land. Then the first point of the circle's path stands in.
		const auto centre = middle.value_or(_recorder.At(_recorder.PointsOfKeys(match.firstKey, match.lastKey).first).world);
		const auto distance = gesture::DistanceFromEye(frame.view.drawnEye, centre);
		const auto edge =
		    frame.view.atDistance ? frame.view.atDistance(gesture::CircleEdgePixel(boxInPixels), distance) : centre;
		_events.push_back({.kind = GestureEvent::Kind::Circle,
		                   .gesture = request.gesture,
		                   .centre = centre,
		                   .radius = gesture::CircleRadius(frame.view.drawnEye, centre, edge, frame.view.cameraHeading)});
		_circleSeconds = gesture::k_CircleSeconds;
		_circleGesture = request.gesture;
		break;
	}
	case Purpose::PowerUp:
		// The hand starts its power-ups again and keeps this one as asked for. The turn asks the icon of the seed to
		// charge the level; the seed takes the level only when the icon has charged it.
		StartPowerUps();
		_askedPowerUp = request.gesture;
		_events.push_back({.kind = GestureEvent::Kind::PowerUp,
		                   .gesture = request.gesture,
		                   .centre = handAt,
		                   .powerUpLevel = request.powerUpLevel});
		break;
	case Purpose::DropSeed:
		if (request.callsOff)
		{
			// The power-up asked for is called off: the icon charges the seed back to its plain miracle, and what the seed
			// holds past that goes back to the site
			StartPowerUps();
			_events.push_back({.kind = GestureEvent::Kind::PowerUp,
			                   .gesture = request.gesture,
			                   .centre = handAt,
			                   .powerUpLevel = magic::k_BasePowerUpLevel});
			break;
		}
		_events.push_back({.kind = GestureEvent::Kind::Scribble, .gesture = request.gesture, .centre = handAt});
		break;
	case Purpose::ShakeOffLeash:
		// The hand shakes, and the leash key command takes the held leash off at the turn
		ShakeHand();
		if (creature.has_value() && leashes->IsLeashed(*creature) && !leashes->TiedTo(*creature).has_value())
		{
			SendRequest(player_commands::LeashKey {.key = creature_leash::LeashKey::Leash});
		}
		break;
	case Purpose::ShakeOffHeld:
		// The hand shakes, and at the turn it lets go of the thing where it is, never planted again
		ShakeHand();
		SendRequest(player_commands::HandShakeOff {});
		break;
	case Purpose::CancelCharge:
		// The hand shakes, and at the turn the icon that started its charge for the hand last stops it
		ShakeHand();
		SendRequest(player_commands::IconChargeStop {});
		break;
	case Purpose::LeashGesture:
		if (creature.has_value())
		{
			// The leash key command puts the leash on an unleashed creature at the turn. A creature that knows more than one
			// leash opens the picker at once, so that the player can change the leash.
			const bool leashed = leashes->IsLeashed(*creature);
			if (!leashed)
			{
				SendRequest(player_commands::LeashKey {.key = creature_leash::LeashKey::Leash});
			}
			int known = 0;
			for (const auto type : creature_leash::k_Types)
			{
				known += leashes->Knows(*creature, type) ? 1 : 0;
			}
			if (known > 1)
			{
				// The picker stays open until the leash goes on at the turn. It keeps this until the leash gesture opens
				// the picker on a leashed creature, also when the leash comes off before then.
				_leashPutOnByGesture = !leashed;
				_picker.Open();
			}
		}
		break;
	case Purpose::PickLeash:
		// The command changes the leash at the turn
		if (creature.has_value())
		{
			SendRequest(player_commands::LeashPick {.type = request.leash});
		}
		_picker.Close();
		break;
	case Purpose::ClosePicker:
		ShakeHand();
		_picker.Close();
		break;
	case Purpose::FightSpecialMove:
		if (Locator::creatureFightSystem::has_value())
		{
			Locator::creatureFightSystem::value().GestureSpecialMove();
		}
		break;
	case Purpose::FightMiracle:
		// The miracle went into the fight's queue above
		break;
	case Purpose::HiddenScript:
		// Each square wave starts the script again. The script itself finds the phone box that it made before.
		if (Locator::vm::has_value())
		{
			Locator::vm::value().StartScript(std::string(gesture::k_HiddenScript), script::start::StartableScripts());
		}
		break;
	case Purpose::OpenSelection:
	case Purpose::SelectMiracle:
	case Purpose::CloseSelection:
	case Purpose::RepeatMiracle:
		break;
	}

	// The hand keeps the circle or the power-up for the check of its next cast, and some gestures clear it. A spiral
	// that opened no selection does not change it.
	if (request.purpose != Purpose::OpenSelection || step == gesture::SelectionStep::Opened)
	{
		_keptGesture = gesture::KeptAfter(request.purpose, request.gesture, _keptGesture);
	}

	if (_events.size() > eventsBefore)
	{
		_lastRecognised->event = _events.back();
		const auto& event = _events.back();
		SPDLOG_LOGGER_INFO(
		    spdlog::get("game"), "Gesture event for the miracles: kind {}, at {:.1f}, {:.1f}, {:.1f}, radius {:.1f}, level {}",
		    static_cast<int>(event.kind), event.centre.x, event.centre.y, event.centre.z, event.radius, event.powerUpLevel);
	}

	// The hand forgets the path. After most gestures, the hand also stops for a short time.
	if (forgets)
	{
		ForgetPath();
		if (gesture::RestsAfter(request.purpose))
		{
			_pause = gesture::k_RecognisedPauseSeconds;
		}
	}
	_requests = gesture::Requests(ContextOf(frame));
	return true;
}

void GestureSystem::RefreshHints()
{
	if (_hintsHidden)
	{
		return;
	}
	const auto* info = Locator::infoConstants::has_value() ? &Locator::infoConstants::value() : nullptr;
	const auto magicOf = [info](SpellSeedType seed, int powerUp) {
		return info != nullptr ? magic::GetMagicTypeFromPowerUpLevel(magic::GetSpellSeedInfo(*info, seed), powerUp)
		                       : MagicType::None;
	};
	if (!gesture_hints::Differs(_hints.hints, gesture_hints::HintsFor(_requests, nullptr, magicOf)))
	{
		return;
	}
	const auto shapeOf = [this](GestureType gesture) -> std::optional<gesture_hints::Shape> {
		const auto symbol = TrailSymbolOf(gesture);
		if (!symbol.has_value())
		{
			return std::nullopt;
		}
		return gesture_hints::Shape {.points = symbol->points, .length = symbol->length};
	};
	_hints.hints = gesture_hints::HintsFor(_requests, shapeOf, magicOf);
}

void GestureSystem::StepHints(float seconds, bool wordsShowing, bool scriptHoldsBars)
{
	// While the bars hide the hints, the row is empty and its fade does not move. The next refresh after the bars go
	// makes the row again.
	_hintsHidden = _rules.scriptBarsHideGestures && scriptHoldsBars;
	if (_hintsHidden)
	{
		_hints.hints.clear();
		return;
	}
	const auto* info = Locator::infoConstants::has_value() ? &Locator::infoConstants::value() : nullptr;
	auto* particles = Locator::particleRuleSystem::has_value() ? &Locator::particleRuleSystem::value() : nullptr;
	const bool shows = gesture_hints::Fade(_hints.alpha, seconds, wordsShowing) > 0.0f;
	// The first hint of a miracle makes its seed picture, unturned. The picture is the player's at this computer, and
	// its holder's effect starts at full size above the world's origin.
	if (shows && info != nullptr)
	{
		for (const auto& hint : _hints.hints)
		{
			if (hint.path.empty() || hint.seed == SpellSeedType::None || _hints.seeds.contains(hint.magic))
			{
				continue;
			}
			const auto& seedInfo = magic::GetSpellSeedInfo(*info, hint.seed);
			gesture_hints::SeedPicture picture {.seed = hint.seed, .powerUp = hint.powerUp};
			if (const auto* spell = magic::GetMagicInfoAs<GMagicCreatureSpellInfo>(*info, seedInfo.magicTypes[0]))
			{
				picture.phialReceiveType = static_cast<int>(spell->creatureReceiveSpellType);
			}
			if (particles != nullptr && seedInfo.holderParticle != ParticleType::None)
			{
				const auto effect =
				    particles->Start(seedInfo.holderParticle, glm::vec3(0.0f, seedInfo.holderHeight, 0.0f), 1.0f);
				if (effect != ParticleRuleSystemInterface::k_NoEffect)
				{
					particles->SetDrawnAlone(effect);
					// The hint draws the effect as its last frame step left it, with no blend
					particles->SetDrawnAtLastStep(effect);
					particles->SetPlayer(effect, static_cast<int>(Locator::handSystem::has_value()
					                                                  ? Locator::handSystem::value().GetOwnPlayer()
					                                                  : PlayerNames::PLAYER_ONE));
					picture.holderEffect = effect;
				}
			}
			_hints.seeds.emplace(hint.magic, picture);
		}
	}
	gesture_hints::Step(_hints, seconds, wordsShowing);
	if (!shows || info == nullptr || particles == nullptr)
	{
		return;
	}
	// Each hint that draws a seed moves the effect of its holder above it, at the seed's size, and steps it by the
	// frame's game time. The effect shows at the row's alpha.
	const auto alpha = static_cast<float>(gesture_hints::PictureAlpha(_hints.alpha));
	for (const auto& hint : _hints.hints)
	{
		if (hint.path.empty() || hint.seed == SpellSeedType::None)
		{
			continue;
		}
		const auto found = _hints.seeds.find(hint.magic);
		if (found == _hints.seeds.end() || !found->second.holderEffect.has_value())
		{
			continue;
		}
		const auto effect = *found->second.holderEffect;
		const auto& seedInfo = magic::GetSpellSeedInfo(*info, found->second.seed);
		auto* running = particles->Find(effect);
		if (running == nullptr)
		{
			found->second.holderEffect.reset();
			continue;
		}
		running->SetOrigin(gesture_hints::HolderPoint(seedInfo.holderHeight));
		running->SetMagnitude(gesture_hints::k_SeedScale);
		if (!particles->ProcessByFrame(effect, seconds))
		{
			found->second.holderEffect.reset();
			continue;
		}
		if (auto* stepped = particles->Find(effect))
		{
			stepped->SetGlobalAlpha(alpha);
		}
	}
}
