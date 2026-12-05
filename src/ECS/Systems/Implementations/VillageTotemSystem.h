/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <memory>
#include <optional>
#include <string_view>
#include <unordered_map>

#include "ECS/Components/VillageTotem.h"
#include "ECS/Systems/VillageTotemSystemInterface.h"
#include "ECS/VillageTotem.h"
#include "ECS/VillageTotemWorld.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "ECS System implementations should only be included in Locator.cpp"
#endif

namespace openblack::ecs::systems
{

class VillageTotemSystem final: public VillageTotemSystemInterface
{
public:
	/// On the game's world
	VillageTotemSystem();
	explicit VillageTotemSystem(std::unique_ptr<village_totem::WorldInterface> world);
	~VillageTotemSystem() override;

	void AddToPlayer(entt::entity totem) override;
	void RefreshIcons(PlayerNames player) override;
	void SetTownShare(entt::entity town, float share) override;
	void Restore(entt::entity totem, float heading, float share) override;
	void Update(uint32_t realMs) override;
	void ProcessTurn(uint32_t realMs) override;
	void CentreRemoved(entt::entity centre) override;

	[[nodiscard]] std::optional<entt::entity> TotemOf(entt::entity picked) const override;
	bool Grip(entt::entity totem, PlayerNames player) override;
	[[nodiscard]] std::string_view WhyNotGrip(entt::entity totem, PlayerNames player) const override;
	[[nodiscard]] std::optional<PlayerNames> TownOwnerOf(entt::entity totem) const override;
	void Slide(float upPixels, float screenHeight) override;
	void LetGo() override;
	void DoGrip(PlayerNames player, entt::entity totem) override;
	void DoShare(PlayerNames player, entt::entity totem, float share) override;
	void RaiseByGod(PlayerNames player, entt::entity totem, float share) override;
	[[nodiscard]] std::optional<entt::entity> GetGripped() const override;
	void DoLockTurn(PlayerNames player, entt::entity totem, bool lock) override;
	[[nodiscard]] bool WaitsForLockTurn() const override;
	[[nodiscard]] std::optional<HandHold> GetHandHold() const override;
	[[nodiscard]] std::optional<ShareToolTip> TakeShareToolTip(PlayerNames player) override;

private:
	/// Both of a totem's icons wear a mesh
	void ShowIcon(const ecs::components::VillageTotem& totem, entt::id_type iconMesh);
	/// The totem's own share is set: it eases there, its moving sound starting
	void SetTotemShare(entt::entity totem, float share);
	/// The town a totem's town centre belongs to, none without one
	[[nodiscard]] entt::entity TownOf(entt::entity totem) const;
	/// The plinth and its icon are put where the share stands them
	void Place(entt::entity totem);
	/// The totem shows the share of its town, unless the hand of this computer holds it
	void KeepShareShown(entt::entity totem);
	/// At the turn: the totem's see-through second plinth and icon are made, hidden, if it has none, and its icon is
	/// marked as its icon
	void MakeParts(entt::entity totem);
	/// The see-through second totem is put at the other share and shown as the two come apart, and hidden as they meet
	void PlaceGhost(entt::entity totem, std::optional<float> share);
	/// The totem's player sees the share it is drawn at by the hand's tooltip as it moves
	void NoteToolTip(entt::entity totem, const village_totem::Shown& shown);
	/// Takes the totem, its icon and its second totem away
	void Remove(entt::entity totem);
	/// Where the totem stands, its rise aside: where the living react to it and its numbers float from
	[[nodiscard]] glm::vec3 StandingAt(entt::entity totem) const;
	/// Where the hand holds the gripped totem
	[[nodiscard]] float GripY(entt::entity totem) const;

	std::unique_ptr<village_totem::WorldInterface> _world;
	entt::entity _gripped {entt::null};
	/// The player whose hand holds the totem
	PlayerNames _grippedBy {PlayerNames::NEUTRAL};
	/// A lock or the end of a lock that the hand sent on a totem, until a turn does it
	struct SentLock
	{
		PlayerNames player {PlayerNames::NEUTRAL};
		entt::entity totem {entt::null};
	};
	std::optional<SentLock> _lockSent;
	std::optional<SentLock> _unlockSent;
	/// The latest tooltip of each player's totems, until asked
	std::unordered_map<PlayerNames, ShareToolTip> _toolTips;
};

} // namespace openblack::ecs::systems
