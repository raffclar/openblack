/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "ScriptObjectsSystem.h"

#include <cstring>

#include <type_traits>

#include <spdlog/spdlog.h>

#include "ECS/Components/Animal.h"
#include "ECS/Components/AtHome.h"
#include "ECS/Components/CarriedByTornado.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureRightHandOnly.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/HandGrab.h"
#include "ECS/Components/LivingAction.h"
#include "ECS/Components/NeverFades.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/ScriptHighlight.h"
#include "ECS/Components/ScriptTimer.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/VillagerLabel.h"
#include "ECS/Dances.h"
#include "ECS/Map.h"
#include "ECS/Reflection/PlainImage.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlocks.h"
#include "ECS/Systems/AnimalSystemInterface.h"
#include "ECS/Systems/CreatureMindSystemInterface.h"
#include "ECS/Systems/DanceSystemInterface.h"
#include "ECS/Systems/Implementations/VillagerFire.h"
#include "ECS/Systems/Implementations/VillagerHome.h"
#include "ECS/Systems/LivingActionSystemInterface.h"
#include "ECS/Systems/PuzzleGameSystemInterface.h"
#include "ECS/VillagerMemory.h"
#include "ECS/WorldObjects.h"
#include "Locator.h"

using namespace openblack;
using namespace openblack::ecs::components;
using namespace openblack::ecs::systems;
using openblack::ecs::script_objects::Kind;

namespace
{
uint32_t Key(entt::entity object)
{
	return static_cast<uint32_t>(object);
}

template <typename Tag>
void SetTag(openblack::ecs::Registry& registry, entt::entity object, bool on)
{
	if (on)
	{
		registry.AssignOrReplace<Tag>(object);
	}
	else if (registry.AllOf<Tag>(object))
	{
		registry.Remove<Tag>(object);
	}
}

/// The game's own entities, as the scripts' object table sees them
class GameWorld final: public ecs::script_objects::World
{
public:
	[[nodiscard]] bool Exists(entt::entity object) const override { return Registry().Valid(object); }

	[[nodiscard]] bool IsAvailable(entt::entity object) const override
	{
		auto& registry = Registry();
		if (!registry.Valid(object))
		{
			return false;
		}
		// A villager on its way to dying is no longer to be dealt with. Its final state is its top state when the top state
		// is a final state, as the state of a death is. Else it is the state in the final slot.
		const auto* action = registry.AllOf<Villager>(object) ? registry.TryGet<const LivingAction>(object) : nullptr;
		return action == nullptr || !Locator::livingActionSystem::has_value() ||
		       Locator::livingActionSystem::value().VillagerGetFinalState(*action) != VillagerStates::Dying;
	}

	[[nodiscard]] Kind KindOf(entt::entity object) const override
	{
		const auto& registry = Registry();
		if (registry.AllOf<Villager>(object))
		{
			return Kind::Villager;
		}
		if (registry.AllOf<Animal>(object))
		{
			return Kind::Animal;
		}
		if (registry.AllOf<Creature>(object))
		{
			return Kind::Creature;
		}
		return Kind::Other;
	}

	[[nodiscard]] bool IsInScript(entt::entity object) const override { return Registry().AllOf<InScript>(object); }
	void SetInScript(entt::entity object, bool inScript) override { SetTag<InScript>(Registry(), object, inScript); }
	void HideName(entt::entity object) override { SetTag<NameHidden>(Registry(), object, true); }
	void KeepInView(entt::entity object) override { SetTag<NeverFades>(Registry(), object, true); }
	[[nodiscard]] bool IsControlled(entt::entity object) const override { return Registry().AllOf<ScriptControlled>(object); }
	void SetControlled(entt::entity object, bool controlled) override
	{
		SetTag<ScriptControlled>(Registry(), object, controlled);
	}
	[[nodiscard]] bool IsInPhysics(entt::entity object) const override { return Registry().AllOf<InPhysics>(object); }
	[[nodiscard]] bool IsInMap(entt::entity object) const override
	{
		const auto& registry = Registry();
		return ecs::InMapCells(registry, object) && !registry.AnyOf<InHand, InPhysics, CarriedByTornado>(object);
	}

	void SetVillagerDecideWhatToDo(entt::entity villager) override
	{
		auto* action = Registry().TryGet<LivingAction>(villager);
		if (action == nullptr || !Locator::livingActionSystem::has_value())
		{
			return;
		}
		auto& living = Locator::livingActionSystem::value();
		ecs::villager_memory::StorePreviousState(*action);
		// What it was doing, and where it was heading if that differs, is left whatever they say; deciding what to do has
		// nothing to do on entry, so it is simply taken up
		constexpr auto k_Next = VillagerStates::DecideWhatToDo;
		living.VillagerCallExitState(*action, LivingAction::Index::Top, k_Next);
		if (living.VillagerGetState(*action, LivingAction::Index::Final) !=
		    living.VillagerGetState(*action, LivingAction::Index::Top))
		{
			living.VillagerCallExitState(*action, LivingAction::Index::Final, k_Next);
		}
		living.VillagerSetState(*action, LivingAction::Index::Top, k_Next, true);
		// The new state's clip is chosen afresh by its state, and it waits no turns before acting
		action->turnsUntilStateChange = 0;
	}

	void SetVillagerPreviousDecideWhatToDo(entt::entity villager) override
	{
		auto* action = Registry().TryGet<LivingAction>(villager);
		if (action == nullptr || !Locator::livingActionSystem::has_value())
		{
			return;
		}
		Locator::livingActionSystem::value().VillagerSetState(*action, LivingAction::Index::Previous,
		                                                      VillagerStates::DecideWhatToDo, true);
	}

	void LeaveFlock(entt::entity living) override
	{
		auto& registry = Registry();
		const auto flock = ecs::script_flocks::FlockOf(registry, living);
		if (flock == entt::null)
		{
			return;
		}
		if (auto& data = registry.Get<Flock>(flock); data.shepherd == living)
		{
			data.shepherd = entt::null;
		}
		ecs::script_flocks::Remove(registry, living, false);
	}

	[[nodiscard]] ecs::villager_script_rules::ReleaseFacts VillagerReleaseFacts(entt::entity villager) const override
	{
		const auto& registry = Registry();
		const auto* person = registry.TryGet<const Villager>(villager);
		return {
		    .inPhysics = registry.AllOf<InPhysics>(villager),
		    .atHome = registry.AllOf<AtHome>(villager),
		    .life = ecs::world_objects::LifeOf(villager),
		    .hasTown = person != nullptr && person->town != entt::null && registry.Valid(person->town),
		};
	}

	void VillagerDecideNow(entt::entity villager) override
	{
		if (auto* action = Registry().TryGet<LivingAction>(villager); action != nullptr)
		{
			ecs::villager_home::DecideWhatToDo(*action);
		}
	}

	void VillagerStartVagrant(entt::entity villager) override
	{
		auto* action = Registry().TryGet<LivingAction>(villager);
		if (action == nullptr || !Locator::livingActionSystem::has_value())
		{
			return;
		}
		Locator::livingActionSystem::value().VillagerSetState(*action, LivingAction::Index::Top, VillagerStates::VagrantStart,
		                                                      false);
		ecs::villager_home::VagrantStart(*action);
	}

	void VillagerDie(entt::entity villager) override
	{
		ecs::villager_fire::DieByEffect(villager, ecs::villager_fire::DeathCause {});
		auto* action = Registry().TryGet<LivingAction>(villager);
		if (action == nullptr || !Locator::livingActionSystem::has_value())
		{
			return;
		}
		// A villager that the death did not put in a death state lies dead at once
		auto& living = Locator::livingActionSystem::value();
		const auto top = living.VillagerGetState(*action, LivingAction::Index::Top);
		if (top < VillagerStates::SetDying || top > VillagerStates::Downed)
		{
			living.VillagerSetState(*action, LivingAction::Index::Top, VillagerStates::Dead, false);
		}
	}

	void AbandonCreatureAction(entt::entity creature) override
	{
		// In Creature Isle, the creature also reaches with either hand again
		SetTag<CreatureRightHandOnly>(Registry(), creature, false);
		if (Locator::creatureMindSystem::has_value())
		{
			Locator::creatureMindSystem::value().GiveUpAction(creature);
		}
	}

	void SetAnimalWanderBeforeReaction(entt::entity animal) override
	{
		if (Locator::animalSystem::has_value())
		{
			Locator::animalSystem::value().SetWanderBeforeReaction(animal);
		}
	}

	void ReleaseAnimal(entt::entity animal) override
	{
		if (Locator::animalSystem::has_value())
		{
			Locator::animalSystem::value().ReleaseFromScript(animal);
		}
	}

	void Delete(entt::entity object) override
	{
		// A dance's dancers are told they have finished dancing, a flock's members are in no flock any more
		auto& registry = Registry();
		if (ecs::dances::IsDance(registry, object) && Locator::danceSystem::has_value())
		{
			Locator::danceSystem::value().Destroy(object);
		}
		else if (ecs::script_flocks::IsFlock(registry, object))
		{
			ecs::script_flocks::Destroy(registry, object);
		}
		else
		{
			ecs::world_objects::Remove(object);
		}
	}

	bool DeletePuzzlePieces(entt::entity object) override
	{
		return Locator::puzzleGameSystem::has_value() && Locator::puzzleGameSystem::value().DeletePieces(object);
	}

	[[nodiscard]] bool IsContainer(entt::entity object) const override
	{
		const auto& registry = Registry();
		return ecs::script_flocks::IsFlock(registry, object) || ecs::dances::IsDance(registry, object) ||
		       registry.AllOf<Town>(object);
	}

	std::optional<std::vector<entt::entity>> Disband(entt::entity container) override
	{
		auto& registry = Registry();
		std::vector<entt::entity> left;
		if (ecs::script_flocks::IsFlock(registry, container))
		{
			// Every member leaves, and the flock stays, empty
			const auto members = registry.Get<const Flock>(container).members;
			for (const auto member : members)
			{
				// An animal goes into a new flock of its own
				if (registry.AllOf<Animal>(member))
				{
					ecs::script_flocks::SeparateIntoNewFlock(registry, member);
				}
				else
				{
					ecs::script_flocks::Remove(registry, member, false);
				}
				WaitForScript(member);
				left.push_back(member);
			}
			return left;
		}
		if (ecs::dances::IsDance(registry, container))
		{
			// Every dancer leaves, and the dance stays, empty
			while (ecs::dances::Size(registry, container) > 0)
			{
				const auto dancer = ecs::dances::FirstDancer(registry, container, entt::null);
				if (dancer == entt::null)
				{
					SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Should never happen");
					break;
				}
				ecs::dances::RemoveDancer(registry, dancer);
				WaitForScript(dancer);
				left.push_back(dancer);
			}
			return left;
		}
		if (registry.AllOf<Town>(container))
		{
			// A town keeps its villagers
			return left;
		}
		return std::nullopt;
	}

	[[nodiscard]] std::vector<entt::entity> FlockMembers(entt::entity object) const override
	{
		const auto& registry = Registry();
		if (!ecs::script_flocks::IsFlock(registry, object))
		{
			return {};
		}
		return registry.Get<const Flock>(object).members;
	}

	[[nodiscard]] bool IsDeletedWhenReleased(entt::entity object) const override
	{
		return Registry().AnyOf<ScriptMarker, ScriptTimer>(object);
	}

	[[nodiscard]] bool IsHighlight(entt::entity object) const override { return Registry().AllOf<ScriptHighlight>(object); }

private:
	static ecs::Registry& Registry() { return Locator::entitiesRegistry::value(); }

	/// A villager a script controls, let out of a flock or dance, waits for the script to say what it does next
	static void WaitForScript(entt::entity living)
	{
		auto& registry = Registry();
		if (registry.Valid(living) && registry.AllOf<ScriptControlled, Villager, LivingAction>(living) &&
		    Locator::livingActionSystem::has_value())
		{
			Locator::livingActionSystem::value().VillagerSetScriptState(living, VillagerStates::InScript);
		}
	}
};

/// The size of a saved table: its places, then the next place and two spare bytes
constexpr size_t SavedBytes(uint16_t places)
{
	static_assert(std::is_trivially_copyable_v<openblack::ecs::script_objects::Place>);
	return places * sizeof(openblack::ecs::script_objects::Place) + sizeof(uint32_t);
}
} // namespace

ScriptObjectsSystem::ScriptObjectsSystem(edition::Edition edition)
    : ScriptObjectsSystem(std::make_unique<GameWorld>(), edition)
{
}

ScriptObjectsSystem::ScriptObjectsSystem(std::unique_ptr<script_objects::World> world, edition::Edition edition)
    : _world(std::move(world))
    , _table(script_objects::PlacesOf(edition))
{
}

bool ScriptObjectsSystem::Register(entt::entity object, bool createdByScript)
{
	if (!_world->Exists(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Adding null script thing");
		return false;
	}
	// What a script makes keeps its name hidden and never fades out of sight in the distance, even when there is no room
	// left for it
	if (createdByScript)
	{
		_world->HideName(object);
		_world->KeepInView(object);
	}
	if (!_table.Register(Key(object), createdByScript))
	{
		++_timesFull;
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Script offsets exceeded");
		return false;
	}
	return true;
}

void ScriptObjectsSystem::EnterNative(bool takesControl)
{
	_takesControl = takesControl;
}

entt::entity ScriptObjectsSystem::Fetch(entt::entity object)
{
	// An object that has gone, or is no longer to be dealt with, is no object: the native is given nothing
	if (!_world->Exists(object) || !_world->IsAvailable(object))
	{
		return entt::null;
	}
	// A native that takes control takes it of an object not yet controlled; any other native leaves it as it is
	if (_takesControl && !_world->IsControlled(object))
	{
		_world->SetControlled(object, true);
	}
	return object;
}

void ScriptObjectsSystem::AddReference(entt::entity object)
{
	if (!_world->Exists(object))
	{
		return;
	}
	// openblack's natives hand objects to the scripts without placing them, as the game's finding natives do, so the
	// place is taken at the first reference
	auto place = _table.Find(Key(object));
	if (!place && Register(object, false))
	{
		place = _table.Find(Key(object));
	}
	if (!place)
	{
		return;
	}
	const auto referenced = _table.AddReference(*place);
	if (referenced == script_objects::Referenced::First)
	{
		_world->SetInScript(object, true);
		_world->SetControlled(object, _world->IsControlled(object) || _table.At(*place).createdByScript);
	}
	else if (referenced == script_objects::Referenced::Again)
	{
		_world->SetInScript(object, true);
	}
}

void ScriptObjectsSystem::RemoveReference(entt::entity object)
{
	if (const auto place = _table.Find(Key(object)))
	{
		_table.RemoveReference(*place);
	}
}

void ScriptObjectsSystem::ReleaseFromScript(entt::entity object)
{
	if (!_world->Exists(object))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Thing not valid");
		return;
	}
	if (!_world->IsControlled(object))
	{
		return;
	}
	// A flock first lets each member that a script controls go back into the game. Each member keeps its reference.
	// The release of the members stops at the first controlled member that has no place in the table.
	for (const auto member : _world->FlockMembers(object))
	{
		if (!_world->Exists(member) || !_world->IsControlled(member))
		{
			continue;
		}
		if (!_table.Find(Key(member)))
		{
			break;
		}
		ReleaseIntoGame(member);
	}
	ReleaseIntoGame(object);
}

void ScriptObjectsSystem::ReleaseIntoGame(entt::entity object)
{
	_world->SetControlled(object, false);
	switch (_world->KindOf(object))
	{
	case Kind::Villager:
		if (!_world->IsInMap(object) && !_world->IsInPhysics(object))
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Releasing object not in map");
		}
		if (_world->IsInPhysics(object))
		{
			// It decides what to do once it is out of the physics
			_world->SetVillagerPreviousDecideWhatToDo(object);
		}
		else if (_world->IsAvailable(object) && _world->IsInMap(object))
		{
			// Only a villager standing in the map is set to decide what to do at once
			_world->SetVillagerDecideWhatToDo(object);
		}
		// It leaves the flock that it was in. Then it goes back to its town, wanders as a vagrant or dies.
		_world->LeaveFlock(object);
		switch (ecs::villager_script_rules::ReleaseOutcomeOf(_world->VillagerReleaseFacts(object)))
		{
		case ecs::villager_script_rules::ReleaseOutcome::Stays:
			// A villager with no town counts as a vagrant, so a villager in the physics or at home needs no change
			break;
		case ecs::villager_script_rules::ReleaseOutcome::DecidesInTown:
			_world->VillagerDecideNow(object);
			break;
		case ecs::villager_script_rules::ReleaseOutcome::BecomesVagrant:
			_world->VillagerStartVagrant(object);
			break;
		case ecs::villager_script_rules::ReleaseOutcome::Dies:
			_world->VillagerDie(object);
			break;
		}
		break;
	case Kind::Creature:
		// It gives up whatever the script had it doing
		_world->AbandonCreatureAction(object);
		break;
	case Kind::Animal:
		// An animal in the physics gets wandering as its state before a reaction. Its own life starts after it lands.
		if (_world->IsInPhysics(object))
		{
			_world->SetAnimalWanderBeforeReaction(object);
		}
		_world->ReleaseAnimal(object);
		break;
	case Kind::Other:
		break;
	}
}

void ScriptObjectsSystem::Replace(entt::entity from, entt::entity to)
{
	if (!_table.Find(Key(from)))
	{
		SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Script thing without slot");
		return;
	}
	_table.Replace(Key(from), Key(to));
}

void ScriptObjectsSystem::Reset()
{
	for (uint16_t index = 1; index < _table.Size(); ++index)
	{
		const auto& place = _table.At(index);
		const auto object = static_cast<entt::entity>(place.object);
		if ((place.object == 0 && place.count == 0) || !_world->IsAvailable(object))
		{
			continue;
		}
		if (!_world->IsInScript(object))
		{
			SPDLOG_LOGGER_WARN(spdlog::get("scripting"), "Releasing reference to script thing not in script");
		}
		if (place.createdByScript)
		{
			// What a script made goes with its scripts. A puzzle game stays, but its pieces go.
			if (!_world->DeletePuzzlePieces(object))
			{
				_world->Delete(object);
			}
			continue;
		}
		// Anything else a script held goes back into the game, no longer in a script
		if (_world->IsControlled(object))
		{
			ReleaseIntoGame(object);
		}
		_world->SetInScript(object, false);
	}
	_table.Clear();
	_takesControl = false;
	_timesFull = 0;
}

void ScriptObjectsSystem::ClearForNewLand()
{
	_table.ClearObjects();
	_takesControl = false;
}

void ScriptObjectsSystem::ReleaseUnreferenced()
{
	// The places are gone through in order, each as it then stands: a member a disbanded flock lets go of is freed in the
	// same pass when its place comes later, and at the next turn when it came earlier
	for (uint16_t index = 1; index < _table.Size(); ++index)
	{
		const auto place = _table.At(index);
		if (!place.used || place.count != 0)
		{
			continue;
		}
		const auto object = static_cast<entt::entity>(place.object);
		if (_world->Exists(object) && _world->IsAvailable(object))
		{
			if (!_world->IsInScript(object))
			{
				// Every object a native found for a script that the script never kept comes here
				SPDLOG_LOGGER_DEBUG(spdlog::get("scripting"), "Releasing reference to script thing not in script");
			}
			ReleaseControl(object, place.createdByScript);
			if (_world->Exists(object))
			{
				_world->SetInScript(object, false);
			}
		}
		_table.Free(index);
	}
}

void ScriptObjectsSystem::ReleaseControl(entt::entity object, bool createdByScript)
{
	if (!_world->IsControlled(object))
	{
		// A flock no script controls lets go of the references its members kept
		for (const auto member : _world->FlockMembers(object))
		{
			RemoveReference(member);
		}
		return;
	}
	if (_world->IsContainer(object))
	{
		Disband(object);
		if (createdByScript)
		{
			// A flock or dance a script made goes with the script's hold on it
			_world->SetControlled(object, false);
			_world->Delete(object);
			return;
		}
	}
	ReleaseThing(object, createdByScript);
}

void ScriptObjectsSystem::ReleaseThing(entt::entity object, bool createdByScript)
{
	if (_world->IsDeletedWhenReleased(object))
	{
		if (!createdByScript)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("scripting"), "Deleting thing not created by script");
		}
		_world->SetControlled(object, false);
		_world->Delete(object);
		return;
	}
	if (_world->IsHighlight(object) && createdByScript)
	{
		_world->SetControlled(object, false);
		_world->Delete(object);
		return;
	}
	ReleaseIntoGame(object);
}

bool ScriptObjectsSystem::Disband(entt::entity container)
{
	const auto left = _world->Disband(container);
	if (!left.has_value())
	{
		return false;
	}
	// Each member kept a reference while it was in the flock or dance
	for (const auto member : *left)
	{
		RemoveReference(member);
	}
	return true;
}

std::vector<uint8_t> ScriptObjectsSystem::SaveTable() const
{
	// Each place is plain data: its bytes keep it whole. The gaps between the fields are zero, so that the same table
	// always gives the same bytes. The next place comes after the places, with zero after it.
	std::vector<uint8_t> bytes(SavedBytes(_table.Size()));
	for (uint16_t index = 0; index < _table.Size(); ++index)
	{
		const auto image = ecs::reflection::PlainImage(_table.At(index));
		std::memcpy(&bytes.at(index * sizeof(script_objects::Place)), image.bytes.data(), sizeof(script_objects::Place));
	}
	const auto next = _table.Next();
	std::memcpy(&bytes.at(_table.Size() * sizeof(script_objects::Place)), &next, sizeof(next));
	return bytes;
}

bool ScriptObjectsSystem::LoadTable(std::span<const uint8_t> bytes)
{
	// A Creature Isle save of an older build has only the places of the base game
	const auto places = bytes.size() == SavedBytes(script_objects::k_Places) ? script_objects::k_Places : _table.Size();
	if (bytes.size() != SavedBytes(places))
	{
		return false;
	}
	script_objects::Table saved(places);
	for (uint16_t index = 0; index < places; ++index)
	{
		script_objects::Place place;
		std::memcpy(&place, &bytes[index * sizeof(place)], sizeof(place));
		saved.Put(index, place);
	}
	uint16_t next = 0;
	std::memcpy(&next, &bytes[places * sizeof(script_objects::Place)], sizeof(next));
	saved.SetNext(next);
	_table.TakeFrom(saved);
	return true;
}

void ScriptObjectsSystem::PutSavedTable(const script_objects::Table& table, std::span<const ScriptHold> holds,
                                        const std::function<bool(entt::entity)>& kept)
{
	for (uint16_t index = 1; index < _table.Size(); ++index)
	{
		const auto& place = _table.At(index);
		const auto object = static_cast<entt::entity>(place.object);
		if (place.object == 0 || !_world->Exists(object) || table.Find(place.object).has_value() || kept(object))
		{
			continue;
		}
		// The saved game has no such thing: what a script made goes, and anything else is no longer held
		if (place.createdByScript)
		{
			_world->Delete(object);
			continue;
		}
		_world->SetControlled(object, false);
		_world->SetInScript(object, false);
	}
	_table.TakeFrom(table);
	_takesControl = false;
	_timesFull = 0;
	for (const auto& hold : holds)
	{
		if (_world->Exists(hold.object))
		{
			_world->SetInScript(hold.object, hold.inScript);
			_world->SetControlled(hold.object, hold.controlled);
		}
	}
}

std::vector<ScriptObjectPlace> ScriptObjectsSystem::Places() const
{
	std::vector<ScriptObjectPlace> places;
	for (uint16_t index = 1; index < _table.Size(); ++index)
	{
		const auto& place = _table.At(index);
		if (place.used || place.count != 0)
		{
			places.push_back({.place = index,
			                  .object = place.used ? static_cast<entt::entity>(place.object) : entt::null,
			                  .createdByScript = place.createdByScript,
			                  .references = place.count});
		}
	}
	return places;
}
