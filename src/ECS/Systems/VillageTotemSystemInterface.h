/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstdint>

#include <optional>
#include <string_view>

#include <entt/entity/entity.hpp>
#include <glm/vec3.hpp>

#include "Enums.h"

namespace openblack::ecs::systems
{

/// The totems on the town centres (components::VillageTotem): they rise with the share of their town's people who
/// worship, which the player sets by taking hold of one with the hand and sliding it up or down
class VillageTotemSystemInterface
{
public:
	virtual ~VillageTotemSystemInterface() = default;

	/// A totem joins its town's player, when it is made and when the town changes hands: the player's icon goes on
	/// top, it turns to face the town's worship site, and the town's worship share is set to none. A totem with no
	/// see-through second plinth and icon gets them here, hidden.
	virtual void AddToPlayer(entt::entity totem) = 0;
	/// A totem of a saved game, after the load made it with its town centre. It faces the heading of the file and
	/// stands still at the share of the file, and the hand holds it at that share. It makes no sound.
	virtual void Restore(entt::entity totem, float heading, float share) = 0;
	/// The player's primary creature changed: the player's own totems put the new icon on top, leaving their shares as
	/// they are
	virtual void RefreshIcons(PlayerNames player) = 0;
	/// A town's share of its people at worship is set: always none without a worship site; otherwise its totem eases
	/// there
	virtual void SetTownShare(entt::entity town, float share) = 0;
	/// Each frame, after the land's draw list: the totems that the list draws move to their shares by the real clock, in
	/// whole milliseconds. Each totem stands at its share, or at the share that the hand holds it at. The totems also move
	/// while the game is paused. The frame shows or hides the second totem, and makes or removes no entity. A totem that
	/// the list does not draw stays as it is.
	virtual void Update(uint32_t realMs) = 0;
	/// Each game turn: the totems move by the real clock. A totem that arrives at its share stops the sound of its
	/// movement and rings the village bell. A totem whose town centre went goes, with its icon and its second totem.
	virtual void ProcessTurn(uint32_t realMs) = 0;
	/// A town centre goes from the world: each totem on it goes at once, with its icon and its second totem. This
	/// occurs also while the game is paused, as when the editor removes the centre.
	virtual void CentreRemoved(entt::entity /*centre*/) {}

	/// The totem a picked plinth or icon belongs to
	[[nodiscard]] virtual std::optional<entt::entity> TotemOf(entt::entity picked) const = 0;
	/// The hand takes hold of a totem: only one of the player's own towns, standing built, with the player's temple and
	/// the town's worship site built. Whether it took hold.
	virtual bool Grip(entt::entity totem, PlayerNames player) = 0;
	/// Why the hand of the player cannot take hold of a totem, in the order the game asks. Empty when it can.
	[[nodiscard]] virtual std::string_view WhyNotGrip(entt::entity totem, PlayerNames player) const = 0;
	/// The player of the town of a totem, or none for a thing that is not a totem or a totem with no town
	[[nodiscard]] virtual std::optional<PlayerNames> TownOwnerOf(entt::entity /*totem*/) const { return std::nullopt; }
	/// The mouse moved up the screen by some pixels this frame while the hand holds a totem: the hand slides it
	virtual void Slide(float upPixels, float screenHeight) = 0;
	/// The hand lets go: the town's share is set to where it was left
	virtual void LetGo() = 0;
	/// At the turn: the hand took hold of a town's totem, which the player's creature and the living near it see
	/// (player_commands::HandLock)
	virtual void DoGrip(PlayerNames /*player*/, entt::entity /*totem*/) {}
	/// At the turn: the town of the totem takes the share that the hand let go of it at (player_commands::TotemShare)
	virtual void DoShare(PlayerNames /*player*/, entt::entity /*totem*/, float /*share*/) {}
	/// At the turn: a lock or the end of a lock that the hand of a player sent on a totem arrives, also when the turn
	/// refuses it (player_commands::HandLock and HandUnlock)
	virtual void DoLockTurn(PlayerNames /*player*/, entt::entity /*totem*/, bool /*lock*/) {}
	/// Whether the hand of this computer waits for a turn to do the lock on a totem that it sent, or the end of the lock
	[[nodiscard]] virtual bool WaitsForLockTurn() const { return false; }
	/// In the turn of a computer god: the hand of the god takes the totem, which the creature of the god and the living near
	/// it see. Then the town of the totem takes the share, and the creature of the town's player takes it that the player
	/// wants to impress, by half. The god does not slide the totem, and no number floats up.
	virtual void RaiseByGod(PlayerNames /*player*/, entt::entity /*totem*/, float /*share*/) {}
	/// The totem the hand holds, if any
	[[nodiscard]] virtual std::optional<entt::entity> GetGripped() const = 0;
	/// How the hand holds a totem: where it is, how far it tips, and how far it closes round the icon
	struct HandHold
	{
		glm::vec3 position {0.0f};
		float tilt {0.0f};
		float closure {0.0f};
	};
	[[nodiscard]] virtual std::optional<HandHold> GetHandHold() const = 0;
	/// The share a player's own totem shows by the hand as it moves, as a percentage, since this was last asked: the
	/// latest of the player's totems drawn standing somewhere new or with its second totem showing
	struct ShareToolTip
	{
		entt::entity totem {entt::null};
		float percent {0.0f};
	};
	[[nodiscard]] virtual std::optional<ShareToolTip> TakeShareToolTip(PlayerNames player) = 0;
};

} // namespace openblack::ecs::systems
