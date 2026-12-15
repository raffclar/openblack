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

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/TempleFog.h"
#include "3D/TempleLight.h"
#include "3D/TempleMap.h"
#include "3D/TempleMapSpells.h"
#include "3D/TempleRoom.h"
#include "Camera/TemplePress.h"
#include "ECS/Systems/SavedStateInterface.h"
#include "Enums.h"
#include "Temple/ScrollPictureLine.h"
#include "Temple/TempleFrameWrites.h"

namespace openblack
{
class Camera;
namespace ecs
{
class Registry;
namespace systems
{
class RenderingSystemInterface;
}
} // namespace ecs
namespace graphics
{
class Texture2D;
}
namespace temple_help
{
struct HeldDialogue;
}
class TempleScreenInterface;
struct OrientedTextVertex;
struct TempleSubMeshTexture;
class TempleDoors;
class TemplePeople;
struct TemplePerson;

/// A belt or medal of the creature's room: its icon's mesh, where it is, and its colour
struct TempleCaveTrophy
{
	uint32_t mesh;
	glm::mat4 model;
	uint32_t colour;
	/// Whether it is drawn with an environment map added
	bool environmentMapped;
};

/// The seed of one of the creature's best-learnt miracles, hovering by the creature's room's magic plinths
struct TempleCaveSeed
{
	SpellSeedType seed;
	/// The room's point it hovers at, in the temple; its model stands its mesh height above it
	glm::vec3 point;
	/// Its turn about the up axis, in radians
	float spin;
	/// A phial's pulse and its texture's frame
	float phialPhase;
	float phialFrame;
};

/// Where the cursor meets the temple's room, and the way the surface there faces
struct TempleCursorHit
{
	glm::vec3 point;
	glm::vec3 normal;
	/// The room whose mesh the cursor is over, and the submesh of it, when it is over one
	TempleRoom room {TempleRoom::Unknown};
	std::optional<uint32_t> subMesh;
};

/// A distance and direction that one of a room's submeshes moves in its mesh, as a held button moves into the wall
struct TempleSubMeshOffset
{
	uint32_t subMesh;
	glm::vec3 offset;
};

/// A colour added to one of a room's submeshes, from 0 to 1, as a control glows under the cursor
struct TempleSubMeshGlow
{
	uint32_t subMesh;
	glm::vec3 colour;
};

/// Where the camera of the world is and where it looks
struct OutsideCamera
{
	glm::vec3 origin {0.0f};
	glm::vec3 focus {0.0f};
};

/// A save keeps the dialogue of the world that the temple keeps while the player is inside (see SaveState)
class TempleInteriorInterface: public ecs::systems::SavedStateInterface
{
public:
	~TempleInteriorInterface() override = default;

	[[nodiscard]] virtual bool Active() const = 0;
	/// The camera of the world, which continues behind the temple while the player is inside. A save keeps this camera.
	/// None while the player is outside.
	[[nodiscard]] virtual std::optional<OutsideCamera> GetOutsideCamera() const = 0;
	/// The world's camera, with its model, which continues behind the temple while the player is inside: a flight goes on.
	/// None while the player is outside.
	[[nodiscard]] virtual Camera* GetWorldCamera() = 0;
	/// One turn of the tooltip that the hand shows in the temple. In a game with one player, the temple's own turn does
	/// it. In a network game, the turns of the world do it.
	virtual void ProcessToolTipTurn() = 0;
	[[nodiscard]] virtual glm::vec3 GetPosition() const = 0;
	/// The room the player is in. The temple draws it, and the main room when it is another.
	[[nodiscard]] virtual TempleRoom GetCurrentRoom() const = 0;
	virtual void SetCurrentRoom(TempleRoom room) = 0;
	/// The room the camera is on its way into through a door, drawn as well while it is
	[[nodiscard]] virtual std::optional<TempleRoom> GetTransitionRoom() const = 0;
	virtual void SetTransitionRoom(std::optional<TempleRoom> room) = 0;
	/// Cuts to a room
	virtual void GoToRoom(TempleRoom room) = 0;
	/// Walks through the main room's door to a room, or cuts to it from elsewhere
	virtual void EnterRoom(TempleRoom room) = 0;
	/// The camera looks at a scroll of the current room, by its place among the room's scrolls, as a press on it does
	virtual void LookAtScroll(size_t place) = 0;
	/// The camera looks at the picture of a slot in the save game room, as a press on the picture does
	virtual void LookAtSaveGamePicture(uint32_t slot) = 0;
	/// In the creature's room, the camera zooms to one of the room's targets, as when the player clicks the target
	virtual void ZoomToCaveTarget(size_t target) = 0;
	/// Whether the player can go into a room. The player cannot go to a closed room. Its door tells the player.
	[[nodiscard]] virtual bool IsRoomAvailable(TempleRoom room) const = 0;
	/// The player clicked the door of a room that is not open to them: the help that tells them so starts
	virtual void TellRoomNotAvailable() = 0;
	/// The player clicked the door of a room of pictures once the game is over: the box asks about a new game
	virtual void AskNewGame() = 0;
	/// Whether a room is drawn whole: the room the player is in, the room the camera is on its way into, and the main
	/// room from the others while one of its doors is open
	[[nodiscard]] virtual bool IsRoomDrawn(TempleRoom room) const = 0;
	/// How long the camera has walked to and through the main room's door out of the temple, while it does
	[[nodiscard]] virtual std::optional<float> GetWayOutSeconds() const = 0;
	/// The main room's doors, which swing open as the camera walks through them
	[[nodiscard]] virtual TempleDoors& GetDoors() = 0;
	[[nodiscard]] virtual const TempleDoors& GetDoors() const = 0;
	/// Where the cursor last met the room, which the hand is put by in the temple
	[[nodiscard]] virtual std::optional<TempleCursorHit> GetCursorHit() const = 0;
	/// The last press that went down for the camera in this visit, and the rule that kept it from the camera, if one
	/// did; none while the temple has no camera
	[[nodiscard]] virtual std::optional<temple_press::PressTrace> GetLastCameraPress() const = 0;
	/// The game's interface, whose text and font the rooms write their scrolls and signs with, whose options the options
	/// room opens and over which the future room shows its words, or null without one
	virtual void SetInterface(TempleScreenInterface* interface) = 0;
	/// The functions that put the draw of the rooms or the draw of the island in the locator. Only the game draws, so
	/// only the game gives them. With no functions, the temple makes no draw.
	struct DrawMakers
	{
		std::function<void()> temple;
		std::function<void()> island;
	};
	virtual void SetDrawMakers(DrawMakers makers) = 0;
	/// A press on one of the rooms' controls takes the mouse: on a scroll, dragging the mouse up
	/// and down turns it, and letting go over a button presses it. True while a control has the press, which the camera
	/// then leaves alone.
	virtual bool HoldControl(bool pressed, float mouseY) = 0;
	/// The scrolls' textures for a room's mesh
	[[nodiscard]] virtual std::vector<TempleSubMeshTexture> GetScrollTextures(TempleRoom room) const = 0;
	/// The submeshes of a room's mesh its controls leave undrawn, as each of the main room's buttons draws only one of
	/// its pair
	[[nodiscard]] virtual std::vector<uint32_t> GetHiddenSubMeshes(TempleRoom room) const = 0;
	/// The submeshes of a room that are its controls, which the game draws with the white colour of their control
	[[nodiscard]] virtual std::span<const uint32_t> GetControlSubMeshes(TempleRoom room) const = 0;
	/// The glow of the control the cursor is over in a room's mesh, if it glows
	[[nodiscard]] virtual std::vector<TempleSubMeshGlow> GetControlGlows(TempleRoom room) const = 0;
	/// The submeshes of a room's mesh that its held controls move, with the movement in the mesh
	[[nodiscard]] virtual std::vector<TempleSubMeshOffset> GetControlOffsets(TempleRoom room) const = 0;
	/// The text written in the rooms this frame, the signs' labels and the text of the scroll the camera is close to, in
	/// triangles of the font's texture, in the temple
	[[nodiscard]] virtual const std::vector<OrientedTextVertex>& GetText() const = 0;
	/// The lines of the scroll the camera is close to that hold a gesture's or a control's picture this frame, in the
	/// world
	[[nodiscard]] virtual const std::vector<temple::scroll_pictures::WorldPicture>& GetScrollPictures() const = 0;
	/// The font's texture the text is drawn from, null without the game's interface
	[[nodiscard]] virtual const graphics::Texture2D* GetTextTexture() const = 0;
	/// The island over the main room's pool this frame, in triangles in the room, textured with the land seen from above
	/// as a map. Empty while the main room isn't drawn.
	[[nodiscard]] virtual const std::vector<OrientedTextVertex>& GetMap() const = 0;
	/// Counts the visits to the temple, on each of which the map's texture of the land is drawn afresh
	[[nodiscard]] virtual uint32_t GetVisits() const = 0;
	/// The markers on the map this frame, in the main room, of the kinds its buttons show
	[[nodiscard]] virtual const std::vector<TempleMapMarker>& GetMapMarkers() const = 0;
	/// The seeds of the miracles that the players cast, over the map this frame, while the button for miracles shows
	/// them
	[[nodiscard]] virtual const std::vector<TempleMapSpellSeed>& GetMapSpellSeeds() const = 0;
	/// How the main room shows the influence of the players this frame. None when the player is not in the main room,
	/// or when the influence button is off.
	[[nodiscard]] virtual std::optional<TempleMapInfluence> GetMapInfluence() const = 0;
	/// The temple's light this frame, which its rooms and what is in them are drawn in
	[[nodiscard]] virtual const TempleLight& GetLight() const = 0;
	/// The depth fog of the room the player is in this frame, in the temple's light
	[[nodiscard]] virtual const TempleFog& GetFog() const = 0;
	/// The belts and medals the creature's room shows, while it is drawn
	[[nodiscard]] virtual const std::vector<TempleCaveTrophy>& GetCaveTrophies() const = 0;
	/// The seeds of the creature's best-learnt miracles hovering in the creature's room, drawn while it is drawn
	[[nodiscard]] virtual const std::vector<TempleCaveSeed>& GetCaveSeeds() const = 0;
	/// The player's worshippers walking about the temple drawn this frame, which came in with the player
	[[nodiscard]] virtual const std::vector<TemplePerson>& GetPeople() const = 0;
	/// How many of the player's worshippers came in with the player, seen or not
	[[nodiscard]] virtual size_t GetPeopleInside() const = 0;
	/// The player's worshippers walking about the temple and the floors they walk, while the player is inside; null
	/// when nobody came in
	[[nodiscard]] virtual const TemplePeople* GetWalkingPeople() const = 0;
	/// The things of the rooms: their meshes, glows, light beams and mists. They are not a part of the land, and only the
	/// computer of the player in the temple has them, so they are kept out of the land's entities.
	[[nodiscard]] virtual ecs::Registry& GetRooms() = 0;
	[[nodiscard]] virtual const ecs::Registry& GetRooms() const = 0;
	/// Where the temple's rooms stand in the world: their place and turn, which carry a point in the temple out to it
	[[nodiscard]] virtual glm::mat4 GetPlacement() const = 0;
	/// How far the markers have turned, in radians
	[[nodiscard]] virtual float GetMapMarkerTurn() const = 0;
	/// How long the main room's pool has shimmered, in seconds, which its two layers' alpha and texture follow
	[[nodiscard]] virtual float GetPoolTime() const = 0;
	/// Escape takes the player back to the main room, and out of the temple from there, as the temple's keys do
	virtual void Escape() = 0;
	/// A script's camera the player came into the temple from gives way to a camera of the player's own, which the
	/// player goes back out to, as the script ends its control of the camera while the player is inside. True when
	/// there was one.
	virtual bool ReleaseOutsideScriptCamera() = 0;
	/// Leaves the temple once the frame is done with it
	virtual void RequestLeave() = 0;
	/// As a double click on the main room's map at a place of the land (x east and y north, in the units of the land):
	/// the player leaves the temple for that place
	virtual void PickMapPlace(glm::vec2 place) = 0;
	/// Fades the screen to white over a second, as the temple does before the player leaves it for the island
	virtual void FadeToWhite() = 0;
	/// A fade of the temple that goes up to a whole and did not turn yet fades down again from its amount
	virtual void TurnBackRisingFade() = 0;
	/// Covers the screen again as the player cuts a room's flight in short, fading away over a second
	virtual void CoverSkippedFlight() = 0;
	/// How much the temple's fade covers the screen: above 1 it is wholly covered for that much longer
	[[nodiscard]] virtual float GetFadeAmount() const = 0;
	/// Carries out what the frame asked of the temple, and moves on what goes on in its rooms by themselves
	virtual void Update(std::chrono::microseconds dt) = 0;
	/// How far the creature's room's waterfall has slid down it, the offset of its texture
	[[nodiscard]] virtual glm::vec2 GetWaterfallSlide() const = 0;
	virtual void Activate() = 0;
	virtual void Activate(TempleRoom room) = 0;
	/// The player asks with the mouse or a key to go into the temple at the room. The game takes a picture of the next
	/// frame whose draw starts, for the pictures of the saved games. The player goes in after that frame.
	virtual void ActivateAfterFrame(TempleRoom room) = 0;
	/// The hand of the player taps the entrance of their temple in a game turn. The world part of the entry occurs in
	/// that turn: the help stops, the advisors go home, the temple keeps the dialogue of a script, and the world stops,
	/// so that no more turns play. The player goes into the temple at the room after the next frame whose draw starts.
	virtual void TapIntoTemple(TempleRoom room) = 0;
	/// The draw of a frame starts. The game calls this before a turn can play beside the draw.
	virtual void FrameStarts() = 0;
	/// The frame is drawn: the player goes into the temple if they asked to before the draw of the frame started
	virtual void FrameDrawn() = 0;
	/// The player asked to go into the temple, and waits for the end of the frame of the picture
	[[nodiscard]] virtual bool GoesInAfterFrame() const = 0;
	/// Records a write of the synced world that the temple does in a frame step, as the original game does
	virtual void NoteFrameWrite(temple::FrameWrite write) = 0;
	/// The frame writes since the last call. The frame write guard knows them as allowed writers.
	[[nodiscard]] virtual temple::FrameWrites TakeFrameWrites() = 0;
	/// Takes the player to a room of the temple, from outside or from another room, and keeps them there, as the game
	/// does with the save game room once the game is over: going to another room or out of the temple ends the game
	virtual void EnterLockedRoom(TempleRoom room) = 0;
	/// Whether the player left the room they were kept in since this was last asked, so that the game is over
	[[nodiscard]] virtual bool TakeGameEnded() = 0;
	virtual void Deactivate() = 0;
	/// Closes the temple at once as its land goes, before the land's entities do: everything its rooms made goes with
	/// it, and the island's camera and drawing come back, without the walk out to the island. A new temple, at the start
	/// of each game and at each load, also puts every scroll of the rooms back to its top.
	virtual void CloseForNewLand(bool newTemple) = 0;
	/// The multiplayer front end starts: the player goes straight into the future room, open or not, with the camera
	/// past the room's path. While the front end is up, the room shows no words and turns slowly by itself behind the
	/// boxes.
	virtual void EnterMultiplayerFrontEnd() = 0;
	/// The multiplayer front end ends: the player leaves the temple at once
	virtual void LeaveMultiplayerFrontEnd() = 0;
	[[nodiscard]] virtual bool IsMultiplayerFrontEnd() const = 0;
	/// After a load of a saved game: the temple gives back the dialogue that the save kept for it, if nobody has the
	/// dialogue now. Then, kept or not, the box shows its texts again and the newest starts its reading time again.
	virtual void ShowHelpAfterLoad() = 0;
	/// The dialogue that the temple keeps and that its owner gets back at a load (see temple_help::ComesBack). None when
	/// the temple keeps no dialogue, or when the load drops it. A save writes the dialogue as the load gives it back.
	[[nodiscard]] virtual std::optional<temple_help::HeldDialogue> GetDialogueBackAtLoad() const = 0;
	/// The warm-up of a load calls draw while the temple shows a visit: all the rooms are there and the temple draws all of
	/// them. After the draw, the rooms go and the island draws again. Nothing that the game keeps or saves changes. When
	/// the player is in the temple, this does nothing.
	virtual void WarmUpVisit(const std::function<void()>& draw) = 0;
	/// The editor's cheat of the free camera in the temple, for this computer only. While it is on, the player flies the
	/// camera through the rooms. The cheat stays on between visits to the temple.
	virtual void SetFreeCamera(bool on) = 0;
	[[nodiscard]] virtual bool IsFreeCameraOn() const = 0;
};
} // namespace openblack
