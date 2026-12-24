/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

#include <memory>

#include "ECS/ScriptObjectTable.h"
#include "ECS/ScriptObjectsWorld.h"
#include "ECS/Systems/ScriptObjectsSystemInterface.h"

namespace openblack::ecs::systems
{

class ScriptObjectsSystem final: public ScriptObjectsSystemInterface
{
public:
	/// Works on the game's own entities
	/// The number of places is that of the table of the objects that the scripts hold
	/// A creature that a script lets go of takes notice of reactions again when the rule says so (see
	/// script_objects::ReleaseRestoresNotice)
	explicit ScriptObjectsSystem(uint16_t places = script_objects::k_Places, bool releaseRestoresNotice = false);
	explicit ScriptObjectsSystem(std::unique_ptr<script_objects::World> world, uint16_t places = script_objects::k_Places,
	                             bool releaseRestoresNotice = false);

	bool Register(entt::entity object, bool createdByScript) override;
	void EnterNative(bool takesControl) override;
	entt::entity Fetch(entt::entity object) override;
	void AddReference(entt::entity object) override;
	void RemoveReference(entt::entity object) override;
	void ReleaseFromScript(entt::entity object) override;
	void Replace(entt::entity from, entt::entity to) override;
	void Reset() override;
	void ClearForNewLand() override;
	void ReleaseUnreferenced() override;
	bool Disband(entt::entity container) override;
	[[nodiscard]] std::vector<ScriptObjectPlace> Places() const override;
	[[nodiscard]] uint32_t TimesFull() const override { return _timesFull; }
	[[nodiscard]] std::vector<uint8_t> SaveTable() const override;
	[[nodiscard]] bool TableFits(std::span<const uint8_t> bytes) const override;
	bool LoadTable(std::span<const uint8_t> bytes) override;
	void PutSavedTable(const script_objects::Table& table, std::span<const ScriptHold> holds,
	                   const std::function<bool(entt::entity)>& kept) override;

private:
	/// An object no script reference holds any more is let go of: a flock or dance a script controls is disbanded, and
	/// goes when a script made it; anything else a script controls is let go by ReleaseThing; a flock no script
	/// controls lets go of its members' references
	void ReleaseControl(entt::entity object, bool createdByScript);
	/// A controlled object that is no container is let go of: a marker or timer goes, and so does a highlight a script
	/// made; anything else goes back into the game
	void ReleaseThing(entt::entity object, bool createdByScript);
	/// A controlled object goes back into the game: control is cleared, and a living thing takes up what it does when
	/// no script holds it
	void ReleaseIntoGame(entt::entity object);

	std::unique_ptr<script_objects::World> _world;
	script_objects::Table _table;
	/// Whether the native running takes control of what it is given
	bool _takesControl {false};
	/// A creature that a script lets go of takes notice of reactions again
	bool _releaseRestoresNotice;
	uint32_t _timesFull {0};
};

} // namespace openblack::ecs::systems
