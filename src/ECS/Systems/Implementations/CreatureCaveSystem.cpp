/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CreatureCaveSystem.h"

#include <cmath>

#include <algorithm>
#include <chrono>
#include <span>
#include <vector>

#include <glm/gtx/euler_angles.hpp>

#include "3D/CreatureBody.h"
#include "3D/CreatureCaveTrophies.h"
#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/ScreenPick.h"
#include "3D/TempleInteriorInterface.h"
#include "3D/TempleScreenInterface.h"
#include "Camera/Camera.h"
#include "Common/PortableRotations.h"
#include "Creature/CaveCreature.h"
#include "Creature/CreatureDecisionTree.h"
#include "Creature/CreatureLearning.h"
#include "Creature/CreatureLocomotion.h"
#include "Creature/CreatureMindTables.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureWatching.h"
#include "Creature/TattooEditor.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCopy.h"
#include "ECS/Components/CreatureFight.h"
#include "ECS/Components/CreatureHair.h"
#include "ECS/Components/CreatureMind.h"
#include "ECS/Components/CreatureNeeds.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/CreatureSpells.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Transform.h"
#include "ECS/PosedModel.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/CreatureAnimationSystemInterface.h"
#include "ECS/Systems/CreatureHairSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/CreatureModeSystemInterface.h"
#include "ECS/Systems/CreatureSkinSystemInterface.h"
#include "ECS/Systems/TattooEditorSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/TattooSites.h"
#include "Graphics/MeshDetail.h"
#include "Gui/GameFont.h"
#include "Gui/TextDatabase.h"
#include "InfoConstants.h"
#include "InfoExtras.h"
#include "Input/GameActionMapInterface.h"
#include "Locator.h"
#include "Magic/MagicTables.h"
#include "Resources/ResourcesInterface.h"
#include "Windowing/WindowingInterface.h"

namespace openblack::ecs::systems
{

using namespace components;

namespace
{
/// Whether the game has a text for a creature having learnt a miracle, by the miracle's place in its table; the creature
/// room's scroll and plinths leave out those it has none for
/// The number of the game's help text for a creature having learnt a miracle, 0 for none
uint32_t LearntText(size_t miracle)
{
	if (!Locator::infoConstants::has_value())
	{
		return 0;
	}
	const auto& info = Locator::infoConstants::value();
	return magic::HasMagicType(info, static_cast<MagicType>(miracle))
	           ? static_cast<uint32_t>(magic::GetMagicEffectInfo(info, static_cast<MagicType>(miracle)).creatureLearntEnum)
	           : 0;
}

/// In Creature Isle, the number of the game's help text for a tyke having learnt a miracle, 0 for none. The info file
/// keeps it in a column of the magic effect table that the base game does not have.
uint32_t TykeLearntText(size_t miracle)
{
	if (!Locator::infoExtras::has_value())
	{
		return 0;
	}
	return Locator::infoExtras::value().Cell(info::Table::MagicEffect, miracle, info::ColumnKind::TykeLearntText).value_or(0);
}

/// The ordinary skills of the tables, and whether a creature knows each of them
std::vector<creature_cave::Snapshot::Skill> SkillsOf(const creature_mind_tables::Tables& tables,
                                                     const std::vector<bool>& skillsKnown)
{
	std::vector<creature_cave::Snapshot::Skill> skills;
	for (size_t i = 0; i < tables.skills.size(); ++i)
	{
		skills.push_back({.name = tables.skills[i].name, .known = i < skillsKnown.size() && skillsKnown[i]});
	}
	return skills;
}

/// Another creature's own name, as its scroll shows it; nothing for one without a name or that is gone
std::u16string NameOf(const Registry& registry, entt::entity creature)
{
	const auto* body = registry.Valid(creature) ? registry.TryGet<const Creature>(creature) : nullptr;
	return body != nullptr ? body->name : std::u16string();
}

/// The places the temple's walk mesh marks in the creature room: the seat by the fire, the fire, and a place further back
std::optional<cave_creature::Places> CavePlaces()
{
	const entt::id_type movement = entt::hashed_string("temple/interior/movement_l3d").value();
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (!meshes.Contains(movement))
	{
		return std::nullopt;
	}
	const auto& marks = meshes.Handle(movement)->GetExtraMetrics();
	if (marks.size() < 3)
	{
		return std::nullopt;
	}
	return cave_creature::Places {
	    .seat = glm::vec3(marks[0][3]), .fire = glm::vec3(marks[1][3]), .back = glm::vec3(marks[2][3])};
}

/// The registry of the copy of the creature: the temple's rooms. Only the computer of the player in the temple makes
/// the copy, so the copy must not take a number from the land's things, which every computer keeps the same.
Registry* Copies()
{
	return Locator::temple::has_value() ? &Locator::temple::value().GetRooms() : nullptr;
}

/// The shape that a copy is drawn with, or none to use the shape of its creature
const creature_morph::Morph* ShapeOfDrawnCopy(const Registry& copies, entt::entity copy, const Registry& bodies)
{
	const auto* shape = ShapeOfCopy(copies, copy, bodies);
	return shape != nullptr ? &shape->vertices : nullptr;
}
} // namespace

bool CreatureCaveSystem::InTemple() const
{
	return Locator::temple::has_value();
}

void CreatureCaveSystem::Update(std::chrono::duration<float, std::milli> frameTime)
{
	// A game turn in this frame comes before the draw, and the interface pass of the turn reads the mouse's buttons
	if (Locator::time::has_value())
	{
		const auto turn = Locator::time::value().GetTurn();
		_turnBeforeDraw = _lastTurn.has_value() && *_lastTurn != turn;
		_lastTurn = turn;
	}
	if (InTemple())
	{
		// The temple's creature room is the cave: F5 takes the player there, and Escape back out
		const auto& temple = Locator::temple::value();
		_screen.open = temple.Active() && temple.GetCurrentRoom() == TempleRoom::CreatureCave;
		KeepCaveCreature();
		UpdateCaveCreature(frameTime.count());
		return;
	}
	DropCaveCreature();
	// Without a temple to go into, F5 shows the cave on its own and hides it again
	if (Locator::gameActionSystem::has_value())
	{
		using input::BindableActionMap;
		const auto& actions = Locator::gameActionSystem::value();
		if (actions.Get(BindableActionMap::ZOOM_TO_CREATURE_ROOM) &&
		    actions.GetChanged(BindableActionMap::ZOOM_TO_CREATURE_ROOM))
		{
			if (_screen.open)
			{
				Close();
			}
			else
			{
				Open();
			}
		}
	}
}

void CreatureCaveSystem::Open()
{
	if (InTemple())
	{
		auto& temple = Locator::temple::value();
		if (temple.Active())
		{
			temple.GoToRoom(TempleRoom::CreatureCave);
		}
		else
		{
			temple.Activate(TempleRoom::CreatureCave);
		}
		return;
	}
	// Going into the cave lets go of the creature the camera followed
	if (Locator::creatureModeSystem::has_value())
	{
		Locator::creatureModeSystem::value().Leave();
	}
	_screen.open = true;
}

void CreatureCaveSystem::Close()
{
	if (InTemple())
	{
		if (Locator::temple::value().Active())
		{
			Locator::temple::value().RequestLeave();
		}
		return;
	}
	_screen.open = false;
}

bool CreatureCaveSystem::Escape()
{
	// In the temple, its own Escape leads the way out
	if (InTemple() || !_screen.open)
	{
		return false;
	}
	Close();
	return true;
}

std::optional<entt::entity> CreatureCaveSystem::GetCreature() const
{
	// The cave is the player's own creature's, whichever creature the camera follows
	return Locator::creatureModeSystem::has_value() ? Locator::creatureModeSystem::value().PlayersCreature() : std::nullopt;
}

std::optional<creature_cave::Snapshot> CreatureCaveSystem::Snapshot() const
{
	const auto creature = GetCreature();
	return creature.has_value() ? SnapshotOf(*creature, false) : std::nullopt;
}

std::optional<creature_cave::Snapshot> CreatureCaveSystem::TykeSnapshot() const
{
	const auto creature = GetCreature();
	if (!creature.has_value() || !Locator::creatureMindSystem::has_value())
	{
		return std::nullopt;
	}
	const auto tyke = Locator::creatureMindSystem::value().FirstTyke(*creature);
	return tyke.has_value() ? SnapshotOf(*tyke, true) : std::nullopt;
}

std::optional<creature_cave::Snapshot> CreatureCaveSystem::SnapshotOf(entt::entity creature, bool tyke) const
{
	if (!Locator::entitiesRegistry::has_value())
	{
		return std::nullopt;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* body = registry.Valid(creature) ? registry.TryGet<const Creature>(creature) : nullptr;
	if (body == nullptr)
	{
		return std::nullopt;
	}
	creature_cave::Snapshot snapshot;
	snapshot.firstScrollSkill = _scrollRules.firstSkill;
	snapshot.scrollTellsOpinionsOfCreatures = _scrollRules.opinionsOfCreatures;
	snapshot.name = body->name;
	snapshot.strength = body->strength;
	snapshot.fatness = body->fatness;
	snapshot.alignment = body->alignment;
	if (const auto* needs = registry.TryGet<const CreatureNeeds>(creature))
	{
		snapshot.needs = needs->needs;
	}
	if (const auto* record = registry.TryGet<const CreatureFightRecord>(creature))
	{
		snapshot.fightBalance = record->tendency;
	}
	if (const auto* spells = registry.TryGet<const CreatureSpells>(creature))
	{
		const auto& slots = spells->spells.slots;
		const auto on = std::ranges::find_if(slots, [](const auto& slot) { return slot.phase != creature_spells::Phase::Off; });
		if (on != slots.end())
		{
			snapshot.spellOn = static_cast<uint32_t>(std::distance(slots.begin(), on));
		}
	}
	// What it counts of its life
	const auto tallies = player_statistics::CreatureTalliesOf(creature);
	snapshot.tallies = {
	    static_cast<int32_t>(tallies.peopleKilled),    static_cast<int32_t>(tallies.animalsKilled),
	    static_cast<int32_t>(tallies.creaturesKilled), static_cast<int32_t>(tallies.battlesFought),
	    static_cast<int32_t>(tallies.battlesWon),      static_cast<int32_t>(tallies.poos),
	    static_cast<int32_t>(tallies.mushroomsEaten),
	};
	const auto* mind = registry.TryGet<const CreatureMindState>(creature);
	if (mind == nullptr)
	{
		return snapshot;
	}
	snapshot.attitudeToPlayer = mind->attitudeToPlayer;
	// Whether it thinks it knows what its god wants most
	// TODO(raffclar): the game forgets what it found each time it writes the scroll's text; this is looked at every frame,
	// so it only looks
	auto perceived = mind->perceivedDesires;
	snapshot.knowsGodsDesire =
	    creature_perceived_desires::TakeDominant(perceived, [mind](size_t desire) {
		    return mind->desires.has_value() && desire < mind->desires->desires.size() && mind->desires->IsActivated(desire);
	    }).has_value();
	snapshot.turnsLookedAt = mind->turnsLookedAt;
	// The temples, flocks and forests it believes in
	snapshot.templesKnown = static_cast<uint32_t>(mind->beliefs.Count(creature_tree::belief_types::k_Citadel));
	snapshot.flocksKnown = static_cast<uint32_t>(mind->beliefs.Count(creature_tree::belief_types::k_Flock));
	snapshot.forestsKnown = static_cast<uint32_t>(mind->beliefs.Count(creature_tree::belief_types::k_Forest));
	const auto* tables = Locator::creatureMindSystem::has_value() ? Locator::creatureMindSystem::value().GetTables() : nullptr;
	if (mind->learnt.has_value())
	{
		const auto& learnt = *mind->learnt;
		for (const auto& attitude : learnt.creatures)
		{
			snapshot.creaturesKnown.push_back({.name = NameOf(registry, static_cast<entt::entity>(attitude.creature)),
			                                   .howNice = attitude.howNice,
			                                   .attention = attitude.attention});
		}
		if (mind->desires.has_value())
		{
			const auto& desires = mind->desires->desires;
			snapshot.anger = desires.at(static_cast<size_t>(creature_desires::Desire::Anger)).value;
			snapshot.compassion = desires.at(static_cast<size_t>(creature_desires::Desire::Compassion)).value;
			for (size_t d = 0; d < creature_desires::k_DesireCount; ++d)
			{
				if (mind->desires->IsActivated(d))
				{
					const auto& state = desires.at(d);
					const auto desire = static_cast<creature_desires::Desire>(d);
					snapshot.likes.push_back(
					    {.desire = desire,
					     .level = creature_learning::LikesLevel(desire, state, learnt.initialThresholds.at(d))});
				}
			}
		}
		for (size_t a = 0; a < learnt.opinions.size(); ++a)
		{
			const auto name = tables != nullptr && a < tables->actions.size() ? tables->actions[a].name : std::to_string(a);
			snapshot.opinions.push_back({.action = name, .opinion = learnt.opinions[a]});
		}
		if (tables != nullptr)
		{
			const auto& knowledge = learnt.knowledge;
			snapshot.skills = SkillsOf(*tables, knowledge.skillsKnown);
			auto& minds = Locator::creatureMindSystem::value();
			for (size_t i = 0; i < tables->miracles.size(); ++i)
			{
				const auto& rule = tables->miracles[i];
				// How far it has learnt a miracle is the times it has seen it over the times it must, whether it
				// has learnt it or not. The rule of the edition gives the times that it must see it.
				const auto needed = minds.MiracleSightingsNeeded(creature, i);
				const auto seen = i < knowledge.miraclesSeen.size() ? knowledge.miraclesSeen[i].count : 0u;
				snapshot.miracles.push_back({
				    .name = rule.name,
				    .knownAbout = i < knowledge.miraclesKnown.size() && knowledge.miraclesKnown[i],
				    .learntText = tyke ? TykeLearntText(i) : LearntText(i),
				    .learnt = CreatureCaveTrophies::PercentLearnt(seen, needed),
				});
			}
		}
	}
	return snapshot;
}

bool CreatureCaveSystem::ApplyTattoo(uint8_t site, uint8_t design, glm::u8vec3 colour)
{
	const auto creature = GetCreature();
	if (!creature.has_value() || !Locator::creatureSkinSystem::has_value())
	{
		return false;
	}
	const auto* tattoos = Locator::entitiesRegistry::value().TryGet<const CreatureTattoos>(*creature);
	if (tattoos == nullptr)
	{
		return false;
	}
	const auto edit = creature_cave::Apply(tattoos->slots, site, design, colour);
	if (!edit.has_value())
	{
		return false;
	}
	// The tattoo goes on as the end of a drag in the tattoo editor puts it on
	auto slots = tattoos->slots;
	slots.at(edit->slot) = edit->tattoo;
	const auto pictures = Locator::tattooEditorSystem::has_value() ? Locator::tattooEditorSystem::value().GetPictures()
	                                                               : creature_tattoo::Pictures {};
	Locator::creatureSkinSystem::value().PutOnTattoos(*creature, slots, pictures);
	return true;
}

bool CreatureCaveSystem::RemoveTattoo(uint8_t site)
{
	const auto creature = GetCreature();
	if (!creature.has_value() || !Locator::creatureSkinSystem::has_value())
	{
		return false;
	}
	const auto* tattoos = Locator::entitiesRegistry::value().TryGet<const CreatureTattoos>(*creature);
	if (tattoos == nullptr)
	{
		return false;
	}
	const auto edit = creature_cave::Remove(tattoos->slots, site);
	if (!edit.has_value())
	{
		return false;
	}
	// The tattoo goes on as the end of a drag in the tattoo editor puts it on
	auto slots = tattoos->slots;
	slots.at(edit->slot) = edit->tattoo;
	const auto pictures = Locator::tattooEditorSystem::has_value() ? Locator::tattooEditorSystem::value().GetPictures()
	                                                               : creature_tattoo::Pictures {};
	Locator::creatureSkinSystem::value().PutOnTattoos(*creature, slots, pictures);
	return true;
}

void CreatureCaveSystem::KeepCaveCreature()
{
	const auto& land = Locator::entitiesRegistry::value();
	if (!Locator::temple::value().Active())
	{
		DropCaveCreature();
		_caveMade = false;
		return;
	}
	if (_caveCreature.has_value())
	{
		// The copy goes when the creature does
		const auto& copies = *Copies();
		const auto* copy = copies.Valid(*_caveCreature) ? copies.TryGet<const CreatureCopy>(*_caveCreature) : nullptr;
		if (copy == nullptr || !land.Valid(copy->creature))
		{
			DropCaveCreature();
		}
		return;
	}
	// The room is made once a visit, as it is first drawn: with the creature by the fire if the player has one then and
	// the scripts haven't said not to show it
	if (_caveMade || !Locator::temple::value().IsRoomDrawn(TempleRoom::CreatureCave))
	{
		return;
	}
	_caveMade = true;
	if (const auto creature = GetCreature(); creature.has_value() && _creatureShown)
	{
		MakeCaveCreature(*creature);
	}
}

void CreatureCaveSystem::MakeCaveCreature(entt::entity creature)
{
	const auto& land = Locator::entitiesRegistry::value();
	auto* copies = Copies();
	const auto places = CavePlaces();
	const auto* body = land.TryGet<const Creature>(creature);
	if (copies == nullptr || !places.has_value() || body == nullptr || !land.AllOf<Mesh, CreatureMorph>(creature))
	{
		return;
	}
	auto& registry = *copies;
	const auto size = cave_creature::SizeOf(body->size);
	const auto coin = _random.LocalRand(2) != 0;
	const auto rest = cave_creature::RestFor(size, coin);
	const auto position = cave_creature::StandsAt(*places, size, rest);
	// It is put down facing the fire
	const auto heading = cave_creature::HeadingTowards(position, places->fire);

	const auto copy = registry.Create();
	registry.Assign<Transform>(copy, position, glm::mat3(portable_math::EulerAngleY(heading.Yaw())),
	                           glm::vec3(archetypes::CreatureArchetype::DrawnScale(body->species, size)));
	// It keeps the looks that the creature was to show now. Its first update draws them from the middle of each axis, and
	// then its skin is painted with its evil to good target.
	const auto looks = creature_morph::FirstLooksOfCopy(
	    archetypes::CreatureArchetype::Targets(*body, land.Get<const CreatureMorph>(creature)));
	registry.Assign<CreatureCopy>(
	    copy, CreatureCopy {
	              .creature = creature, .size = size, .targets = looks.targets, .paintedAlignment = looks.targets.evilGood});
	registry.Assign<CreatureMorph>(copy, CreatureMorph {.drawn = looks.drawn, .vertices = looks.vertices});
	const cave_creature::State state {.rest = rest, .heading = heading};
	registry.Assign<CaveCreature>(copy, state, places->fire);
	registry.Assign<CreatureAnimation>(copy);
	registry.Assign<CreatureEyes>(copy);
	// It has hair of its own, which starts straight out from the roots
	registry.Assign<CreatureHair>(copy);
	// It has a skin of its own, painted when it is made and at the times that the tattoo editor paints it. The skin
	// shows the wounds and the blood that the creature has now.
	registry.Assign<CreatureTattoos>(copy);
	if (const auto* marks = land.TryGet<const CreatureMarks>(creature))
	{
		registry.Assign<CreatureMarks>(copy, *marks);
	}
	else
	{
		registry.Assign<CreatureMarks>(copy);
	}
	registry.Assign<CreatureSkin>(copy);
	_caveCreature = copy;

	// As the cave makes the copy, it brings the copy up to date two times by 1 ms. The copy starts to rest between the
	// two updates, so the second update makes motes from the pose of the first.
	UpdateCopyBy(registry, copy, cave_creature::k_MadeUpdateMs);
	auto& animation = registry.Get<CreatureAnimation>(copy);
	cave_creature::Body settled {.body = animation.body, .gesture = animation.gesture, .lookAt = animation.lookAt};
	cave_creature::Settle(registry.Get<CaveCreature>(copy).state, settled, places->fire,
	                      [this](uint32_t range) { return _random.LocalRand(static_cast<int32_t>(range)); });
	animation.body = settled.body;
	animation.gesture = settled.gesture;
	animation.lookAt = settled.lookAt;
	UpdateCopyBy(registry, copy, cave_creature::k_MadeUpdateMs);
}

void CreatureCaveSystem::UpdateCopyBy(Registry& copies, entt::entity copy, float milliseconds)
{
	if (Locator::creatureAnimationSystem::has_value())
	{
		auto& animations = Locator::creatureAnimationSystem::value();
		animations.AddAlignmentMotesOf(copies, copy);
		animations.PoseCopy(copies, copy, milliseconds, Locator::entitiesRegistry::value());
	}
}

void CreatureCaveSystem::DropCaveCreature()
{
	if (auto* copies = Copies(); _caveCreature.has_value() && copies != nullptr)
	{
		if (copies->Valid(*_caveCreature))
		{
			copies->Destroy(*_caveCreature);
		}
	}
	_caveCreature.reset();
}

void CreatureCaveSystem::UpdateCaveCreature(float milliseconds)
{
	auto* copies = Copies();
	if (!_caveCreature.has_value() || copies == nullptr || !copies->Valid(*_caveCreature))
	{
		return;
	}
	auto& registry = *copies;
	auto* copy = registry.TryGet<CreatureCopy>(*_caveCreature);
	auto* cave = registry.TryGet<CaveCreature>(*_caveCreature);
	auto* animation = registry.TryGet<CreatureAnimation>(*_caveCreature);
	auto* transform = registry.TryGet<Transform>(*_caveCreature);
	if (copy == nullptr || cave == nullptr || animation == nullptr || transform == nullptr)
	{
		return;
	}
	const auto frameMs = std::min(milliseconds, cave_creature::k_MaxFrameMs);
	// The copy has no creature of its own, so it draws on the local seed
	const cave_creature::Random random = [this](uint32_t range) { return _random.LocalRand(static_cast<int32_t>(range)); };

	// The camera is zoomed onto it while the tattoo editor is open on its creature, looking where the editor turns it
	cave_creature::Frame frame {.fire = cave->light, .position = transform->position, .milliseconds = frameMs};
	std::optional<glm::ivec2> mouse;
	if (Locator::tattooEditorSystem::has_value())
	{
		const auto& editor = Locator::tattooEditorSystem::value();
		frame.zoomed = editor.IsOpen() && !editor.IsFromMenu() && editor.GetCreature() == std::optional(copy->creature);
		frame.eye = editor.GetView().eye;
		frame.focus = editor.GetView().focus;
	}
	// The tattoo editor takes the mouse's buttons while it is open. The look reads the flag of the editor's box, which
	// follows the mouse's own buttons and not the actions that they are bound to.
	if (frame.zoomed && _interface != nullptr)
	{
		frame.buttonHeld = _interface->IsTattooEditorButtonHeld(_turnBeforeDraw);
		frame.leftHeld = _interface->IsTattooEditorLeftHeld();
	}
	if (Locator::gameActionSystem::has_value())
	{
		const auto& actions = Locator::gameActionSystem::value();
		mouse = glm::ivec2(actions.GetMousePosition());
		if (Locator::camera::has_value() && Locator::windowing::has_value())
		{
			// The point under the pointer a little way into the screen
			const auto size = glm::vec2(Locator::windowing::value().GetSize());
			const auto& camera = Locator::camera::value();
			if (size.x > 0.0f && size.y > 0.0f && camera.GetNearClip() > 0.0f)
			{
				const auto [eye, near] = camera.OnNearPlane(glm::vec2(actions.GetMousePosition()) / size);
				frame.pointer = cave_creature::PointerPoint(eye, near, camera.GetNearClip());
			}
		}
	}

	// In the editor the creature smiles when a tattoo goes on and is sad when a tattoo comes off
	if (frame.zoomed)
	{
		if (const auto face = Locator::tattooEditorSystem::value().TakeFace(); face.has_value())
		{
			animation->face =
			    creature_layers::PullFace(animation->face, creature_face::AnimationOf(*face),
			                              creature_tattoo_editor::k_FaceMilliseconds, creature_face::Cue::Tattooed);
		}
	}

	cave_creature::Body body {.body = animation->body, .gesture = animation->gesture, .lookAt = animation->lookAt};
	auto& state = cave->state;
	if (const auto turnTo = cave_creature::Step(state, body, frame, random); turnTo.has_value())
	{
		StartCaveTurn(*copy, state, *turnTo);
	}
	cave_creature::AdvanceTurn(state, frameMs * creature_layers::PlaybackRate(copy->size));
	animation->body = body.body;
	animation->gesture = body.gesture;
	animation->lookAt = body.lookAt;
	// While it turns its spin's own root turns the body; it faces the new way once the turn is over
	animation->slots.clear();
	if (state.turn.has_value())
	{
		const auto& turn = *state.turn;
		animation->slots.push_back({.animation = turn.spin,
		                            .timeMs = std::clamp(turn.timeMs, 0.0f, std::max(turn.durationMs - 1.0f, 0.0f)),
		                            .weight = 1.0f,
		                            .mirrored = false,
		                            .blendedWith = turn.blendedWith,
		                            .blendWeight = turn.blendWeight});
	}
	transform->rotation = glm::mat3(portable_math::EulerAngleY(state.heading.Yaw()));
	// Each frame it makes its motes or its smoke from its last pose, then it takes its new pose
	UpdateCopyBy(registry, *_caveCreature, frameMs);
	if (Locator::creatureAnimationSystem::has_value())
	{
		Locator::creatureAnimationSystem::value().PlaceCopyEyes(registry, *_caveCreature, Locator::entitiesRegistry::value(),
		                                                        frameMs);
	}
	// Its hair swings from the new pose, by the whole time of the frame
	if (Locator::creatureHairSystem::has_value())
	{
		Locator::creatureHairSystem::value().StepCopy(registry, *_caveCreature,
		                                              std::chrono::duration<float, std::milli>(milliseconds),
		                                              Locator::entitiesRegistry::value());
	}
	if (frame.zoomed && mouse.has_value())
	{
		HoverTattooSites(*_caveCreature, *mouse);
	}
}

void CreatureCaveSystem::HoverTattooSites(entt::entity copyEntity, glm::ivec2 pointer)
{
	const auto& registry = Locator::entitiesRegistry::value();
	auto& copies = *Copies();
	auto& editor = Locator::tattooEditorSystem::value();
	const auto* copy = copies.TryGet<const CreatureCopy>(copyEntity);
	auto* cave = copies.TryGet<CaveCreature>(copyEntity);
	const auto* animation = copies.TryGet<const CreatureAnimation>(copyEntity);
	const auto* transform = copies.TryGet<const Transform>(copyEntity);
	const bool hasCreature = copy != nullptr && registry.Valid(copy->creature);
	const auto* meshComponent = hasCreature ? registry.TryGet<const Mesh>(copy->creature) : nullptr;
	const auto* body = hasCreature ? registry.TryGet<const Creature>(copy->creature) : nullptr;
	const auto& meshes = Locator::resources::value().GetMeshes();
	const auto size = Locator::windowing::has_value() ? glm::vec2(Locator::windowing::value().GetSize()) : glm::vec2(0.0f);
	if (cave == nullptr || animation == nullptr || transform == nullptr || meshComponent == nullptr || body == nullptr ||
	    !meshes.Contains(meshComponent->id) || !Locator::camera::has_value() || size.x <= 0.0f || size.y <= 0.0f)
	{
		_tattooSitesOnScreen.clear();
		editor.Hover({}, pointer);
		return;
	}
	const auto mesh = meshes.Handle(meshComponent->id);
	// The editor finds the places on the skin one time, when it first shows the creature
	if (!cave->tattooSites.has_value())
	{
		cave->tattooSites = tattoo_sites::Find(*mesh, body->species);
	}

	const auto& camera = Locator::camera::value();
	const screen_pick::View view {
	    .worldToClip = camera.GetViewProjectionMatrix(),
	    .resolution = size,
	    .near = camera.GetNearClip(),
	    .xScale = camera.GetProjectionMatrix()[0][0],
	    .camera = glm::vec3(glm::inverse(camera.GetViewMatrix(Camera::Interpolation::Current))[3]),
	};
	const auto model = cave_creature::Placement(transform->position, transform->rotation, transform->scale);
	const auto& rest = mesh->GetBoneMatrices();
	const auto bones = animation->boneMatrices.size() == rest.size() ? std::span<const glm::mat4>(animation->boneMatrices)
	                                                                 : std::span<const glm::mat4>(rest);
	// Each place as the posed copy shows it. Only a place in front of the camera has a pixel.
	_tattooSitesOnScreen = tattoo_sites::OnScreen(registry, copy->creature, *mesh, model, bones, *cave->tattooSites, view,
	                                              glm::ivec2(0), ShapeOfDrawnCopy(copies, copyEntity, registry));
	editor.Hover(_tattooSitesOnScreen, pointer);
}

void CreatureCaveSystem::StartCaveTurn(const CreatureCopy& copy, cave_creature::State& state, GameHeading heading)
{
	// It turns on the spot by two of its 0, 90 and 180 degree spins to the side it turns to, blended for the angle
	namespace locomotion = creature_locomotion;
	const auto angle = heading.TurnFrom(state.heading);
	const auto first = locomotion::SpinSideOf(angle) == locomotion::Side::Right ? locomotion::animations::k_RightSpin
	                                                                            : locomotion::animations::k_LeftSpin;
	const auto pair = locomotion::SpinPairFor(first, angle);
	std::optional<float> from;
	std::optional<float> to;
	if (Locator::creatureAnimationSystem::has_value())
	{
		auto& animations = Locator::creatureAnimationSystem::value();
		from = animations.AnimationDuration(copy.creature, pair.from);
		to = animations.AnimationDuration(copy.creature, pair.to);
	}
	if (!from.has_value() || !to.has_value())
	{
		// TODO(raffclar): a species without its spins; the game plays no turn then, and how it comes round is not known.
		//                 It faces the new way at once.
		state.heading = heading;
		return;
	}
	// The blend lasts between the two spins' lengths, to the nearest millisecond
	state.turn = cave_creature::State::Turn {.from = state.heading,
	                                         .to = heading,
	                                         .timeMs = 0.0f,
	                                         .durationMs = std::nearbyint(*from + ((*to - *from) * pair.weight)),
	                                         .spin = pair.from,
	                                         .blendedWith = pair.to,
	                                         .blendWeight = pair.weight};
}

std::optional<creature_tattoo_editor::Orbit> CreatureCaveSystem::GetCaveCreatureView() const
{
	const auto* copies = Copies();
	if (!_caveCreature.has_value() || copies == nullptr || !copies->Valid(*_caveCreature))
	{
		return std::nullopt;
	}
	const auto* copy = copies->TryGet<const CreatureCopy>(*_caveCreature);
	const auto* transform = copies->TryGet<const Transform>(*_caveCreature);
	if (copy == nullptr || transform == nullptr)
	{
		return std::nullopt;
	}
	return creature_tattoo_editor::CaveView(transform->position, copy->size);
}

bool CreatureCaveSystem::CursorOverCaveCreature(const screen_pick::View& view) const
{
	const auto* copies = Copies();
	if (!_caveCreature.has_value() || copies == nullptr || !copies->Valid(*_caveCreature))
	{
		return false;
	}
	const auto& registry = Locator::entitiesRegistry::value();
	const auto* copy = copies->TryGet<const CreatureCopy>(*_caveCreature);
	const auto* animation = copies->TryGet<const CreatureAnimation>(*_caveCreature);
	const auto* transform = copies->TryGet<const Transform>(*_caveCreature);
	if (copy == nullptr || animation == nullptr || transform == nullptr || !registry.Valid(copy->creature))
	{
		return false;
	}
	const auto* meshComponent = registry.TryGet<const Mesh>(copy->creature);
	const auto& meshes = Locator::resources::value().GetMeshes();
	if (meshComponent == nullptr || !meshes.Contains(meshComponent->id))
	{
		return false;
	}
	const auto mesh = meshes.Handle(meshComponent->id);
	const auto model = cave_creature::Placement(transform->position, transform->rotation, transform->scale);
	// As the game finds what is under the cursor: by the body's bounding sphere, then its triangles as they are drawn
	const auto box = mesh->GetBoundingBox();
	const float scale = glm::length(glm::vec3(model[0]));
	if (!screen_pick::CursorOverSphere(view, glm::vec3(model * glm::vec4(box.Center(), 1.0f)),
	                                   openblack::graphics::mesh_detail::HalfDiagonal(box.Size()) * scale, glm::vec3(model[3])))
	{
		return false;
	}
	const auto& rest = mesh->GetBoneMatrices();
	const auto bones = animation->boneMatrices.size() == rest.size() ? std::span<const glm::mat4>(animation->boneMatrices)
	                                                                 : std::span<const glm::mat4>(rest);
	std::vector<glm::vec3> placed;
	std::vector<screen_pick::ClipCorner> corners;
	for (size_t s = 0; s < mesh->GetSubMeshes().size(); ++s)
	{
		const auto& subMesh = *mesh->GetSubMeshes()[s];
		if (!posed_model::IsDrawn(subMesh))
		{
			continue;
		}
		posed_model::Place(registry, copy->creature, *mesh, s, model, bones, placed,
		                   ShapeOfDrawnCopy(*copies, *_caveCreature, registry));
		const auto& geometry = subMesh.GetBodyGeometry();
		corners.clear();
		for (size_t c = 0; c < placed.size(); ++c)
		{
			corners.push_back(
			    screen_pick::ToClip(view, placed[c], c < geometry.uvs.size() ? geometry.uvs[c] : glm::vec2(0.0f)));
		}
		const std::span<const uint16_t> indices = geometry.indices;
		for (const auto& primitive : subMesh.GetPrimitives())
		{
			if (primitive.indicesOffset + primitive.indicesCount > indices.size())
			{
				continue;
			}
			const screen_pick::Primitive triangles {.corners = corners,
			                                        .indices = indices.subspan(primitive.indicesOffset, primitive.indicesCount),
			                                        .twoSided = primitive.twoSided};
			if (screen_pick::FirstHit(view, triangles).has_value())
			{
				return true;
			}
		}
	}
	return false;
}

void CreatureCaveSystem::SaveState(reflection::BinaryWriter& out) const
{
	// Only the player at this computer sees the creature room, so the switch is a presentation value
	reflection::SavePresentation(out, _creatureShown);
}

bool CreatureCaveSystem::LoadState(reflection::BinaryReader& in)
{
	bool shown = true;
	reflection::Load(in, shown);
	if (in.Failed())
	{
		return false;
	}
	_creatureShown = shown;
	return true;
}

} // namespace openblack::ecs::systems
