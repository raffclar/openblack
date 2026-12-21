/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <cstddef>
#include <cstdint>

#include <array>
#include <bitset>
#include <optional>

#include <entt/entity/entity.hpp>
#include <entt/fwd.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/MapCoords.h"
#include "Enums.h"
#include "Hand/HandSendWait.h"

namespace openblack::player_commands
{
struct HandReport;
struct ViewReport;
} // namespace openblack::player_commands

namespace openblack::hand_trace
{
class HandTrace;
} // namespace openblack::hand_trace

namespace openblack::hand_report
{
class OwnReporter;
} // namespace openblack::hand_report

namespace openblack::ecs::systems
{
class HandSystemInterface
{
public:
	virtual ~HandSystemInterface() = default;

	enum class Side : uint8_t
	{
		Left,
		Right,
		_Count
	};
	virtual bool Initialize() noexcept = 0;
	/// After the load of a saved world: the system finds the hands among the loaded entities
	virtual void FindAfterLoad() {}
	[[nodiscard]] virtual std::array<entt::entity, static_cast<size_t>(Side::_Count)> GetPlayerHands() const noexcept = 0;
	/// Where the world has the player's hands: the left hand from the last report that a turn did, none before the first
	/// report or off the land. The frames draw the hand from its Transform, which the world never reads.
	[[nodiscard]] virtual std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetPlayerHandPositions() const noexcept = 0;
	/// Where the world has the hands of a player, as GetPlayerHandPositions gives them for the first player. A player with
	/// no hands has none.
	[[nodiscard]] virtual std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetHandPositionsOf(PlayerNames player) const noexcept
	{
		return player == PlayerNames::PLAYER_ONE ? GetPlayerHandPositions()
		                                         : std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)> {};
	}
	/// Where the world has the hands that this computer moves and draws (see GetOwnHands). Only the frames, the input and
	/// the inspector of this computer read it.
	[[nodiscard]] virtual std::array<std::optional<glm::vec3>, static_cast<size_t>(Side::_Count)>
	GetOwnHandPositions() const noexcept
	{
		return GetPlayerHandPositions();
	}
	/// This computer's left hand where the frames draw it, none off the land. Only the frames and the input of this computer
	/// read it.
	[[nodiscard]] virtual std::optional<glm::vec3> GetDrawnHandPosition() const noexcept { return std::nullopt; }
	/// Where the world has a player's camera, and the point that it looks at
	struct ReportedCamera
	{
		glm::vec3 origin;
		glm::vec3 focus;
	};
	/// Where the world has the camera of a player: from the last report of the player that a turn did, none before the
	/// first report or for a player with no hands. The world never reads the camera that the frames draw from.
	[[nodiscard]] virtual std::optional<ReportedCamera> GetReportedCamera([[maybe_unused]] PlayerNames player) const noexcept
	{
		return std::nullopt;
	}
	/// The point under the cursor of a player (on the land, the sea or a thing), from the last report of the player that a
	/// turn did. Zero before the first report. None for a player with no hands.
	[[nodiscard]] virtual std::optional<glm::vec3>
	GetReportedPointUnderCursor([[maybe_unused]] PlayerNames player) const noexcept
	{
		return std::nullopt;
	}
	/// What the world has of the view of a player, from the last view report of the player that a turn did (see
	/// player_commands::ViewReport)
	struct ReportedView
	{
		/// The eye and the point that the camera looks at, as the frame draws them
		glm::vec3 eye;
		glm::vec3 focus;
		/// The lens across a 4:3 screen, in radians, and the distance of the near plane
		float lens;
		float nearClip;
		/// The size of the window of the player in pixels, and the shape of the camera's picture (width over height)
		glm::ivec2 screen;
		float aspect;
		/// How far the camera is from the fence of the camera zones
		float inclusionDistance;
		/// How many camera orders of the scripts the camera has got, and whether it has arrived where it goes
		uint32_t cameraOrders;
		bool cameraArrived;
		/// The hand grips the land with the select button, and the other button is held too
		bool gripsLand;
		bool otherButton;
		/// The mouse has a wheel, the camera icons by the hand of the world camera's last frame, and the keys held by
		/// the game's key number
		bool mouseWheel;
		uint16_t cameraIcons;
		/// The controls of the world camera asked for a turn of more than a hundredth in the turn of the report
		bool cameraTurned;
		std::bitset<255> keysHeld;
		/// How many buttons the computer's system says the mouse has
		uint32_t mouseButtons {0};
		/// The player is inside their temple
		bool insideTemple {false};
	};
	/// The cursor of a player in the window, as the last view report that carried it tells it
	struct ReportedPointer
	{
		/// The place of the cursor in pixels from the top left of the window
		glm::ivec2 place;
		/// The buttons of the mouse that are down, as the masks of the game
		uint32_t buttons;
	};
	/// The view of a player: from the last view report of the player that a turn did, none before the first view
	/// report or for a player with no hands. The world never reads the camera or the input of the frames.
	[[nodiscard]] virtual std::optional<ReportedView> GetReportedView([[maybe_unused]] PlayerNames player) const noexcept
	{
		return std::nullopt;
	}
	/// The hands of a player: the first player's are the hands above. The god of another player of a network game has
	/// hands from the first turn, which the game server's command makes; none before.
	[[nodiscard]] virtual std::optional<std::array<entt::entity, static_cast<size_t>(Side::_Count)>>
	GetHandsOf(PlayerNames player) const noexcept
	{
		return player == PlayerNames::PLAYER_ONE ? std::optional(GetPlayerHands()) : std::nullopt;
	}
	/// At the turn: makes the hands of a player that has none, and gives the hands of the player
	virtual std::array<entt::entity, static_cast<size_t>(Side::_Count)> MakeHandsOf([[maybe_unused]] PlayerNames player)
	{
		return GetPlayerHands();
	}
	/// The hands of a player go from the world, and the player has no hands again. The first player always keeps its
	/// hands. Gives true when hands went.
	virtual bool RemoveHandsOf([[maybe_unused]] PlayerNames player) { return false; }
	/// The game made the entity of a player. The entity gets the link to the hands of its player, if they are there.
	virtual void LinkHandsOf([[maybe_unused]] entt::entity playerEntity) {}
	/// A land script made the citadel of a player at a point. The reported hand, the camera and the computer mind of
	/// the player start at the citadel. The hands and the mind that the game makes later start there too.
	virtual void StartAtCitadel([[maybe_unused]] PlayerNames owner, [[maybe_unused]] const glm::vec3& point) {}
	/// The player whose hand this computer moves with its pointer: the first player, unless a network game gave this
	/// computer another god. Only the frames and the input of this computer read it.
	virtual void SetOwnPlayer([[maybe_unused]] PlayerNames player) {}
	/// The game server and an observer have no player of their own: no tap or turn takes them into a state that only
	/// the player at a computer has, for example the temple
	virtual void ClearOwnPlayer() {}
	/// The own player, or the first player for the frames of a computer with no player of its own
	[[nodiscard]] virtual PlayerNames GetOwnPlayer() const noexcept { return PlayerNames::PLAYER_ONE; }
	/// True only for the player of this computer. Always false on a computer with no player of its own.
	[[nodiscard]] virtual bool IsOwnPlayer(PlayerNames player) const noexcept { return player == GetOwnPlayer(); }
	/// The hands that this computer moves and draws: the hands of its own player, or the first player's while that
	/// player has none yet
	[[nodiscard]] virtual std::array<entt::entity, static_cast<size_t>(Side::_Count)> GetOwnHands() const noexcept
	{
		return GetHandsOf(GetOwnPlayer()).value_or(GetPlayerHands());
	}
	/// At the turn: a player reports where the hand and the camera are (see player_commands::HandReport)
	virtual void Report([[maybe_unused]] PlayerNames player, [[maybe_unused]] const player_commands::HandReport& report) {}
	/// At the turn: the computer mind of a player reports where its hand and its camera are. After a step, the report
	/// also gives the place of the hand before the step. The frames then move what the hand holds from that place (see
	/// HeldDrawTrack). The other reports of the mind do not change that movement.
	virtual void ReportMind([[maybe_unused]] PlayerNames player, [[maybe_unused]] const player_commands::HandReport& report,
	                        [[maybe_unused]] std::optional<glm::vec3> stepStart)
	{
	}
	/// The pass of this computer's hand at each turn: it keeps what the computer last sent of its hand (see
	/// hand_report::OwnReporter). None where the hands send no reports.
	[[nodiscard]] virtual hand_report::OwnReporter* GetOwnReporter() noexcept { return nullptr; }
	/// This computer sends a report of its hand (see throw_lead::ReportLatency)
	virtual void ReportSent([[maybe_unused]] const player_commands::HandReport& report) {}
	/// The milliseconds from the send of a report of this computer's hand to the turn that did it, from the last report
	/// that a turn did. A throw moves its start along the flight by this latency.
	[[nodiscard]] virtual uint32_t GetReportLatencyMs() const noexcept { return 0; }
	/// A tool run gives a fixed report latency, so that its throws are the same each run. None measures it again.
	virtual void FixReportLatency([[maybe_unused]] std::optional<uint32_t> latencyMs) {}
	/// In Creature Isle, a script asks for the cursor of a player. From then on, the view reports of the player carry the
	/// cursor. The cursor is none until the first view report that carries it.
	[[nodiscard]] virtual std::optional<ReportedPointer> AskForPointer([[maybe_unused]] PlayerNames player)
	{
		return std::nullopt;
	}
	/// Whether a script asked for the cursor of a player (see AskForPointer)
	[[nodiscard]] virtual bool PointerAsked([[maybe_unused]] PlayerNames player) const noexcept { return false; }
	/// At the turn: a player reports its view (see player_commands::ViewReport)
	virtual void ReportView([[maybe_unused]] PlayerNames player, [[maybe_unused]] const player_commands::ViewReport& report) {}
	/// At the turn: a player reports the thing under the cursor (see player_commands::HandPick)
	virtual void ReportPick([[maybe_unused]] PlayerNames player, [[maybe_unused]] entt::entity object) {}
	/// The thing under the cursor of the hand of a player, from the last pick of the player that a turn did. None before
	/// the first pick, or for a player with no hands.
	[[nodiscard]] virtual entt::entity GetReportedPickOf([[maybe_unused]] PlayerNames player) const noexcept
	{
		return entt::null;
	}
	/// Each frame the hands of the player at this computer catch up with the alignment of that player once it has moved
	/// far enough, and blend their skin again as they go into or out of the influence of that player, tested at the point
	/// picked under the cursor (see hand_morph::Pick and NextPoint). The hands of the other players have no model on the
	/// screen, so they do not change.
	virtual void UpdateAlignmentMorph(std::optional<map_coords::MapCoords> picked, bool holdPoint) = 0;
	/// Before the land goes with its entities: the system keeps the look of the hands of this computer. The next land's
	/// hands start with that look, as the game keeps its one hand from land to land (see hand_morph::KeptForNextLand).
	virtual void KeepLooksForNextLand() {}
	/// Before the land of a new game or a load goes: the system keeps no look. The new hands start neutral, as the new
	/// hand of a new game does.
	virtual void ForgetKeptLooks() {}
	/// Once a game turn, before the creatures think: counts the turns that the player's hand stays in one place. First,
	/// the hand of this computer ends its wait for a send that a turn did (see hand_send_wait::TurnPass).
	virtual void ProcessTurn() {}
	/// The hand of this computer sent a command that the wait covers, at the game turn of now (see hand_send_wait)
	virtual void MarkOwnSend() {}
	/// At the turn: the world does a command of a player that the wait covers. Only the hand of this computer keeps it.
	virtual void MarkSendDone([[maybe_unused]] PlayerNames player, [[maybe_unused]] uint32_t turn) {}
	/// The hand of this computer waits for its last send (see hand_send_wait::Waits)
	[[nodiscard]] virtual bool OwnSendWaits() const noexcept { return false; }
	/// The interface lock of the hand of a player ends (see hand_send_wait::LockEnd). Only the interface of this computer
	/// has a lock, so the call does nothing for the hand of another player.
	virtual void EndInterfaceLock([[maybe_unused]] PlayerNames player) {}
	/// The interface lock of the hand of this computer ends (see hand_send_wait::LockEnd). The action of the hand stops
	/// at once in the miracles, the grab, the fight and the creature hand. Then the wait for the last send ends.
	virtual void EndOwnInterfaceLock() {}
	/// The action of the hand of this computer now, from the miracles, the grab, the creature hand, the tip bubble, the
	/// leash and the totems. The action is free when the hand does no action.
	[[nodiscard]] virtual hand_send_wait::OwnAction GetOwnAction() const { return {}; }
	/// The game turns since the hand of a player last moved (see hand_stillness::Step). Zero for a player with no
	/// hands.
	[[nodiscard]] virtual uint32_t GetHandStillTurnsOf([[maybe_unused]] PlayerNames player) const noexcept { return 0; }
	/// The debugging trace of the player's hand frame by frame (see hand_trace::HandTrace), off unless asked for; none
	/// where the hands keep no trace
	[[nodiscard]] virtual hand_trace::HandTrace* GetTrace() noexcept { return nullptr; }
};
} // namespace openblack::ecs::systems
