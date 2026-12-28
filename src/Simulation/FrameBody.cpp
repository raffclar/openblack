/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "FrameBody.h"

#include <chrono>
#include <optional>

#include "3D/TempleInteriorInterface.h"
#include "Camera/Camera.h"
#include "Common/FramePace.h"
#include "Common/VirtualInfluence.h"
#include "ECS/MobileObjectClassRules.h"
#include "ECS/OtherPlayerSparkles.h"
#include "ECS/Systems/AdvisorVoiceSystemInterface.h"
#include "ECS/Systems/AlignmentSystemInterface.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/AppleBarrelSystemInterface.h"
#include "ECS/Systems/ArtefactSystemInterface.h"
#include "ECS/Systems/BoatLaunchSystemInterface.h"
#include "ECS/Systems/CameraPathSystemInterface.h"
#include "ECS/Systems/ChatSystemInterface.h"
#include "ECS/Systems/ChimneySmokeSystemInterface.h"
#include "ECS/Systems/CinematicDirectorSystemInterface.h"
#include "ECS/Systems/CloudSystemInterface.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureAudioSystemInterface.h"
#include "ECS/Systems/CreatureFightSystemInterface.h"
#include "ECS/Systems/CreatureFizzSystemInterface.h"
#include "ECS/Systems/CreatureHairSystemInterface.h"
#include "ECS/Systems/CreatureLocomotionSystemInterface.h"
#include "ECS/Systems/CreatureObjectActionSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/DojoPlinthSystemInterface.h"
#include "ECS/Systems/DolphinSystemInterface.h"
#include "ECS/Systems/DynamicsSystemInterface.h"
#include "ECS/Systems/EditionSystemInterface.h"
#include "ECS/Systems/ExplosionSystemInterface.h"
#include "ECS/Systems/FieldSystemInterface.h"
#include "ECS/Systems/FireflySystemInterface.h"
#include "ECS/Systems/FishFarmSystemInterface.h"
#include "ECS/Systems/FootprintSystemInterface.h"
#include "ECS/Systems/GestureSystemInterface.h"
#include "ECS/Systems/HelpTextSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerDisciples.h"
#include "ECS/Systems/InfluenceSystemInterface.h"
#include "ECS/Systems/IntroSystemInterface.h"
#include "ECS/Systems/LiquidParticleSystemInterface.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/ParticleRuleSystemInterface.h"
#include "ECS/Systems/RainSystemInterface.h"
#include "ECS/Systems/RewardSystemInterface.h"
#include "ECS/Systems/SharkSystemInterface.h"
#include "ECS/Systems/SnowfallSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/Systems/TipBubbleSystemInterface.h"
#include "ECS/Systems/TornadoSystemInterface.h"
#include "ECS/Systems/TownDesireSystemInterface.h"
#include "ECS/Systems/TownSystemInterface.h"
#include "ECS/Systems/VegetationInterface.h"
#include "ECS/Systems/VideoSystemInterface.h"
#include "ECS/Systems/VillageLightSystemInterface.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/Systems/VortexSystemInterface.h"
#include "ECS/Systems/WaterCannonSystemInterface.h"
#include "ECS/Systems/WaterRingSystemInterface.h"
#include "ECS/Systems/WorkshopSystemInterface.h"
#include "ECS/Systems/WorshipSiteSystemInterface.h"
#include "EngineConfig.h"
#include "Gestures/GestureHints.h"
#include "Gui/CinemaBars.h"
#include "Locator.h"
#include "Particles/LiquidParticles.h"
#include "Profiler.h"
#include "Simulation/FrameRandomOrder.h"

namespace openblack::simulation
{

bool LandDrawn()
{
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	const bool landHidden = Locator::videoSystem::has_value() &&
	                        (Locator::videoSystem::value().CoversScreen() || Locator::videoSystem::value().HidesWorld());
	return !inTemple && !landHidden;
}

namespace
{
/// The time by which the rain and the snow move on in this frame. Under a video that covers the screen they do not
/// change. In the temple and behind the falling spell's film they move on by the real time, and on the land by the game
/// time.
std::optional<float> WeatherStepSeconds()
{
	const auto* videos = Locator::videoSystem::has_value() ? &Locator::videoSystem::value() : nullptr;
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	auto scene = rain::Scene::Land;
	if (videos != nullptr && videos->CoversScreen())
	{
		scene = rain::Scene::CoveringVideo;
	}
	else if (inTemple || (videos != nullptr && videos->HidesWorld()))
	{
		scene = rain::Scene::TempleOrFilm;
	}
	const auto& clock = Locator::time::value();
	return rain::StepSeconds(scene, clock.GetFrameGameTime(), clock.GetFrameRealTime());
}
} // namespace

void PlayCreaturePoses()
{
	auto& profiler = Locator::profiler::value();
	auto& clock = Locator::time::value();
	const auto gameTime = std::chrono::duration<float, std::milli>(clock.GetFrameGameTime());
	// The static that the eyes of all the creatures fizz through continues to slide as the draw starts
	Locator::creatureFizzSystem::value().UpdateFrame(frame_pace::Seconds(gameTime));
	{
		// The fight's camera follows the fighters. The fights themselves move on only in the game turns.
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFightSystem::value().Update(gameTime);
	}
	{
		// The walking creatures are drawn between the places of their last two turns. The frame changes only their drawn
		// places.
		auto creatureLocomotion = profiler.BeginScoped(Profiler::Stage::CreatureLocomotionUpdate);
		Locator::creatureLocomotionSystem::value().Update(clock.GetTurnFraction());
	}
	{
		// The bodies are drawn between the poses of their last two turns, and their eyes blink and look about
		auto creatureAnimation = profiler.BeginScoped(Profiler::Stage::CreatureAnimationUpdate);
		Locator::creatureAnimationSystem::value().Update(gameTime);
	}
	// Their hair swings from the posed bodies. Only a computer that draws the world has the hair.
	if (Locator::creatureHairSystem::has_value())
	{
		auto creatureHair = profiler.BeginScoped(Profiler::Stage::CreatureHairUpdate);
		Locator::creatureHairSystem::value().Update(gameTime);
	}
	{
		// They make the sounds of the moments their animations have played past
		auto creatureAudio = profiler.BeginScoped(Profiler::Stage::CreatureAudioUpdate);
		Locator::creatureAudioSystem::value().Update(gameTime);
	}
}

void PlayFrameEffects(FrameViewInterface& view)
{
	auto& profiler = Locator::profiler::value();
	auto& camera = Locator::camera::value();
	auto& clock = Locator::time::value();
	const auto gameTime = std::chrono::duration<float, std::milli>(clock.GetFrameGameTime());
	Locator::alignmentSystem::value().Update(gameTime);
	// The glows of the creed objects slide with the real time, as the glows of the creatures do
	ecs::mobile_object_class::SlideCreedGlows(Locator::entitiesRegistry::value(), clock.GetFramePaceTime());
	// The clouds drift with the wind. Only a computer that draws the world moves them. The mists and clouds animate
	// later in the frame, after the land's draw list (see MistSystemInterface::UpdateDrawnFrame).
	if (Locator::cloudSystem::has_value())
	{
		// The sky's clouds move only in a frame that draws the land with its clouds
		const bool skyClouds = !Locator::config::has_value() || Locator::config::value().detail.clouds;
		if (skyClouds && LandDrawn())
		{
			Locator::cloudSystem::value().Update(gameTime);
		}
	}
	// These effects take their random numbers from the same stream, in the order of the list
	for (const auto effect : frame_random_order::k_Effects)
	{
		switch (effect)
		{
		case frame_random_order::Effect::Rain:
			// The rain falls as the storm nearest the camera has it. Only a computer that draws the world has rain.
			if (Locator::rainSystem::has_value())
			{
				Locator::rainSystem::value().Update(WeatherStepSeconds(), clock.GetFramePaceTime(), camera.GetOrigin());
			}
			break;
		case frame_random_order::Effect::Snow:
			// The snow falls as the rain does, at once after the rain
			if (Locator::snowfallSystem::has_value() && Locator::rainSystem::has_value())
			{
				if (const auto seconds = WeatherStepSeconds())
				{
					Locator::snowfallSystem::value().Update(*seconds, Locator::rainSystem::value().GetFall());
				}
			}
			break;
		case frame_random_order::Effect::TreeSway:
			// The draw of the land moves the sways of the trees. A frame that does not draw the land does not move them.
			if (LandDrawn())
			{
				auto vegetation = profiler.BeginScoped(Profiler::Stage::VegetationUpdate);
				Locator::vegetation::value().Update(gameTime);
			}
			break;
		case frame_random_order::Effect::StormClouds:
			// The storms' own clouds gather and wander over them at the screen refresh's pace. Only a frame that draws
			// the land moves them.
			if (Locator::cloudSystem::has_value())
			{
				Locator::cloudSystem::value().UpdateStormClouds(clock.GetFramePaceTime(), LandDrawn());
			}
			break;
		case frame_random_order::Effect::VillageLightFlicker:
			// The stamps of the land flicker the village lights after the storms' clouds. A frame that does not draw the
			// land does not flicker them.
			if (Locator::villageLightSystem::has_value() && LandDrawn())
			{
				Locator::villageLightSystem::value().Flicker(gameTime);
			}
			break;
		}
	}
	// The rings on the water grow and fade
	if (Locator::waterRingSystem::has_value())
	{
		Locator::waterRingSystem::value().Update(clock.GetFramePaceTime(), clock.GetFrameGameTime());
	}
	// The ribbons' textures slide on the frames that draw them
	if (Locator::particleRuleSystem::has_value())
	{
		Locator::particleRuleSystem::value().ScrollChains(clock.GetFramePaceTime(), clock.GetFrameGameTime());
	}
	// The draw shows the frame of a miracle's camera atom, which gives the time on its camera path in the next frame
	if (Locator::cameraPathSystem::has_value())
	{
		Locator::cameraPathSystem::value().ShowPlaced(clock.GetTurnFraction());
	}
	// The vortices' swirls and effects step with the frame, and their marks on the ground follow their openness
	if (Locator::vortexSystem::has_value())
	{
		Locator::vortexSystem::value().UpdateFrame(clock.GetFramePaceTime(), clock.GetFrameGameTime(), LandDrawn());
	}
	// The frame draws the reward chests from the sky between their turns, and their dust fades
	if (Locator::rewardSystem::has_value())
	{
		Locator::rewardSystem::value().Update(std::chrono::duration<float, std::milli>(gameTime).count(),
		                                      clock.GetTurnFraction());
	}
	// The fireflies out drift about where they are between their last two turns
	if (Locator::fireflySystem::has_value())
	{
		Locator::fireflySystem::value().Update(std::chrono::duration<float, std::milli>(gameTime).count(),
		                                       clock.GetTurnFraction());
	}
	// The frame draws the moving bodies between their last two turns. Only the draw reads the drawn poses, thus only a
	// computer that shows the world finds them.
	if (Locator::dynamicsSystem::has_value() && view.ShowsWorld())
	{
		Locator::dynamicsSystem::value().UpdateFrame(clock.GetTurnFraction());
	}
	// The drops, the dust, the smoke and the motes move on and fade by the frame's game time, and in the temple, where the
	// world stops, by its real time
	if (Locator::liquidParticleSystem::has_value())
	{
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		const auto milliseconds = inTemple ? clock.GetFrameRealTime() : clock.GetFrameGameTime();
		Locator::liquidParticleSystem::value().UpdateFrame(liquid_particles::FrameSeconds(milliseconds.count()), true);
		// The symbols of the gods over the sparkles of the other players turn by the frame's game time, in the order that
		// they draw in
		ecs::other_player_sparkles::TurnSymbols(static_cast<int32_t>(clock.GetFrameGameTime().count()), camera.GetOrigin());
	}
	{
		// The sparkles that mark the player's queued fight moves. The hand goes to a sparkle in the next frame.
		auto creatureCombat = profiler.BeginScoped(Profiler::Stage::CreatureCombatUpdate);
		Locator::creatureFightSystem::value().DrawMarks(
		    std::chrono::duration<float, std::milli>(clock.GetFramePaceTime()).count(), camera.GetOrigin());
	}
	{
		// What the creatures hold is drawn in their drawn hands. The turns place it in the world.
		auto creatureObjectActions = profiler.BeginScoped(Profiler::Stage::CreatureObjectActionUpdate);
		Locator::creatureObjectActionSystem::value().UpdateHeld();
	}
	{
		// The frame draws the animals between their last two turns, in the poses of their clips. The clips of the villagers
		// play on, and the sounds of their frames play. No turn reads the clips, the tilts or the drawn places. Thus only a
		// computer that shows the world plays them. A computer that loads a world state of a game server starts each clip
		// from its start.
		auto animals = profiler.BeginScoped(Profiler::Stage::AnimalsUpdate);
		if (view.ShowsWorld())
		{
			Locator::animalSystem::value().Update(clock.GetFrameGameTime(), clock.GetTurnFraction());
			Locator::livingActionSystem::value().UpdatePoses(clock.GetFrameGameTime(), clock.GetTurnFraction());
		}
		// The sharks swim between their last two turns and leave their wakes
		Locator::sharkSystem::value().Update(gameTime, clock.GetTurnFraction());
		// In Creature Isle, the dolphins swim between their last two turns and play their clips
		Locator::dolphinSystem::value().Update(gameTime, clock.GetTurnFraction());
		// In Creature Isle, the shots of the water cannons leave drops of water, and a mark shows where a shot lands
		if (view.ShowsWorld())
		{
			Locator::waterCannonSystem::value().Update(clock.GetFramePaceTime(), gameTime);
		}
		// The opening's light falls and its hand lifts the boy and sets him down, by the frame's game time
		Locator::introSystem::value().Update(static_cast<uint32_t>(clock.GetFrameGameTime().count()));
		// The explorers' boat is pushed into the sea and sails away, by the frame's game time
		Locator::boatLaunchSystem::value().Update(static_cast<uint32_t>(clock.GetFrameGameTime().count()));
		// The apple barrel goes to the local player's storage pit nearest their temple and its worm wriggles on. The
		// barrel and its worm are things of the drawn registry, which no save keeps, so only a computer that shows the
		// world has them.
		if (view.ShowsWorld())
		{
			Locator::appleBarrelSystem::value().Update(clock.GetFrameGameTime());
		}
		// In Creature Isle, the heads of the raised plinths of the Dojo come up out of the land by the frame's game time.
		// They are things of the drawn registry.
		if (view.ShowsWorld() && Locator::dojoPlinthSystem::has_value())
		{
			Locator::dojoPlinthSystem::value().Update(static_cast<uint32_t>(clock.GetFrameGameTime().count()));
		}
	}
	{
		// Their footprints fade away, only on a frame that draws the land. The prints are effects of each computer that no
		// save keeps. A computer that does not show the world does not fade them and does not keep the drawn feet.
		auto creatureFootprints = profiler.BeginScoped(Profiler::Stage::CreatureFootprintsUpdate);
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		const bool landHidden = Locator::videoSystem::has_value() &&
		                        (Locator::videoSystem::value().CoversScreen() || Locator::videoSystem::value().HidesWorld());
		Locator::footprintSystem::value().Update(gameTime, view.ShowsWorld() && !inTemple && !landHidden);
		// The piles of roots fade and go only on a frame that draws the land, before the draw
		if (!inTemple && !landHidden)
		{
			Locator::explosionSystem::value().AgeRootsPiles(clock.GetFrameGameTime());
		}
	}
	{
		// Their skins are painted again where their alignment, tattoos or marks have changed. Only the draw reads the
		// skins. A computer that loads a world paints the skins again in its next frame, thus only a computer that shows
		// the world paints them.
		auto creatureSkin = profiler.BeginScoped(Profiler::Stage::CreatureSkinUpdate);
		if (view.ShowsWorld())
		{
			Locator::creatureSkinSystem::value().Update();
		}
	}
	{
		// What a tornado carries is drawn where it whirls, between the last two turns
		auto tornado = profiler.BeginScoped(Profiler::Stage::TornadoUpdate);
		Locator::tornadoSystem::value().Update(clock.GetTurnFraction());
	}
	// The smoke of the homes rises while someone is in. No turn reads the puffs, thus only a computer that shows the world
	// moves them.
	if (view.ShowsWorld())
	{
		Locator::chimneySmokeSystem::value().Update(clock.GetFramePaceTime(), clock.GetFrameGameTime());
	}
	Locator::influenceSystem::value().Update(gameTime);
	// What the hand shows past the border is shown with the hand
	if (view.IsHandDrawn())
	{
		Locator::influenceSystem::value().ShowHandInfluence(gameTime);
	}
	if (const auto& director = Locator::cinematicDirectorSystem::value(); virtual_influence::ScriptBarsStopHum(
	        Locator::edition::has_value() ? Locator::edition::value().GetEdition() : edition::Edition::Base,
	        director.IsWideScreenOn() && director.GetWideScreenOwner() != 0))
	{
		Locator::influenceSystem::value().StopHandHum();
	}
	// The lights show their flames where the computer draws the world. The turns remove the lights of the lanterns that
	// went.
	if (Locator::villageLightSystem::has_value())
	{
		Locator::villageLightSystem::value().Update(gameTime);
	}
	// The disciples glow, and the one in or under the hand shows the symbol of its work. The marks are things of the
	// drawn registry, which no save keeps, so only a computer that shows the world has them.
	if (view.ShowsWorld())
	{
		ecs::villager_disciple::UpdateMarks();
	}
	// The owners' symbols float over their worthiest artefacts
	Locator::artefactSystem::value().UpdateFrame(static_cast<float>(gameTime.count()));
	// The flags over the stores of the towns ease to their desires and turn to the camera. The wood flags of the workshops
	// ease to the wood that their workshops need. No turn reads the flags, thus only a computer that shows the world moves
	// them. A computer that loads a world state of a game server starts each flag from the values that it had when the
	// game made it.
	if (view.ShowsWorld())
	{
		Locator::townDesireSystem::value().UpdateFlags(frame_pace::Seconds(gameTime));
		if (Locator::workshopSystem::has_value())
		{
			Locator::workshopSystem::value().UpdateFlagsForFrame(frame_pace::Seconds(gameTime));
		}
	}
	// The need flags of the worship sites ease to their needs, the rings round their dances show how full they are, and
	// the sites that strain throb. Only a computer that shows the world does this.
	if (Locator::worshipSiteSystem::has_value())
	{
		Locator::worshipSiteSystem::value().UpdateFrame(clock.GetFrameGameTime(), clock.GetFrameRealTime(), LandDrawn(),
		                                                view.ShowsWorld());
	}
	// The icons at the worship sites show their charge: a ring of light, a shine and, while they charge, a pulse. Only a
	// computer that shows the world shows the charge. No turn and no world state reads it.
	if (Locator::spellIconSystem::has_value())
	{
		if (view.ShowsWorld())
		{
			Locator::spellIconSystem::value().UpdateChargeLooks(static_cast<int32_t>(clock.GetFrameGameTime().count()),
			                                                    LandDrawn());
		}
		// The seeds over the stone hands of the village centres show the effects of their holders
		Locator::spellIconSystem::value().UpdateHolderEffects(clock.GetFramePaceTime(), clock.GetFrameGameTime(), LandDrawn(),
		                                                      view.ShowsWorld());
	}
	// The players' symbols of belief over the village centres move on. Only a computer that shows the world has the
	// symbols. They are effects of each computer, and the world state of a server does not keep these effects.
	if (view.ShowsWorld())
	{
		Locator::townSystem::value().UpdateFrame(clock.GetFramePaceTime(), LandDrawn());
	}
	Locator::fieldSystem::value().Update(gameTime);
	// The shoals near the camera swim, and dart from what scared them
	Locator::fishFarmSystem::value().Update(frame_pace::Seconds(gameTime), Locator::camera::value().GetOrigin());
	// In the temple, where the world stops, the drawn bars slide by the real time of the frame
	{
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		const bool worldStopped = clock.IsPaused() || clock.IsHeld();
		const auto realTime = std::chrono::duration<float, std::milli>(clock.GetFrameRealTime());
		Locator::cinematicDirectorSystem::value().Update(std::chrono::duration<float, std::milli>(
		    gui::CinemaBars::FrameMilliseconds(inTemple && worldStopped, gameTime.count(), realTime.count())));
	}
	// The scripts' words on the screen fade by the game's time, and stand still while a video plays
	if (!Locator::videoSystem::has_value() || !Locator::videoSystem::value().IsPlaying())
	{
		Locator::cinematicDirectorSystem::value().UpdateTexts(static_cast<int32_t>(clock.GetFrameGameTime().count()));
	}
	// The advisors move and act once a frame, by the real time inside the temple and the game's otherwise. They act on
	// the screen, so a world with no view has none.
	view.UpdateAdvisors();
	// The advisors' voices that this computer plays: a line whose delay is over starts
	if (Locator::advisorVoiceSystem::has_value())
	{
		Locator::advisorVoiceSystem::value().Update();
	}
	// The scripts' dialogue: the newest text slides in. The player's click goes to the turn as a command.
	{
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		Locator::helpTextSystem::value().Update({
		    .gameMs = static_cast<uint32_t>(clock.GetFrameGameTime().count()),
		    .realMs = static_cast<uint32_t>(clock.GetFrameRealTime().count()),
		    .inTemple = inTemple,
		    .videoPlaying = Locator::videoSystem::has_value() && Locator::videoSystem::value().IsPlaying(),
		});
		// While a script plays a sung verse, the newest text's word that the song has reached gets the glow
		view.UpdateSingAlong(inTemple);
	}
	// The gestures' hints fade while the advisors' words were drawn, and while shown their dots run and their collars
	// turn, by the game's time. In the temple, the hints do not show and do not change.
	if (Locator::gestureSystem::has_value() && !(Locator::temple::has_value() && Locator::temple::value().Active()))
	{
		const auto seconds = gesture_hints::FrameSeconds(clock.GetFrameGameTime().count());
		const auto& director = Locator::cinematicDirectorSystem::value();
		Locator::gestureSystem::value().StepHints(seconds, view.DialogueWordsDrawn(),
		                                          director.IsWideScreenOn() && director.GetWideScreenOwner() != 0);
	}
	// The tip bubble's time to show runs down by the game's time while it is up
	Locator::tipBubbleSystem::value().UpdateFrame(static_cast<float>(clock.GetFrameGameTime().count()));
	// The speech bubbles of the creatures in the chat run down by the game's time
	if (Locator::chatSystem::has_value())
	{
		Locator::chatSystem::value().UpdateFrame(static_cast<float>(clock.GetFrameGameTime().count()));
	}
	// The names display grows in and out by the game's time
	view.UpdateVillagerLabels(static_cast<float>(clock.GetFrameGameTime().count()));
	// The cinema bars coming in hide the game's dialogs
	if (Locator::cinematicDirectorSystem::value().TakeHideDialogs())
	{
		view.CloseMenuForCinema();
	}
}

} // namespace openblack::simulation
