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

#include <array>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <glm/vec4.hpp>

#include "DrawCounts.h"
#include "HandReflection.h"
#include "InstanceDesc.h"
#include "InterfaceCreatures.h"
#include "MaterialStages.h"
#include "ObjectLandLight.h"
#include "ScreenshotCapture.h"
#include "Visual/RenderModes.h"
#include "Visual/RenderPass.h"
#include "Visual/RendererRequestsInterface.h"
#include "WorldLabelGroup.h"

#include "../EngineConfig.h"

namespace openblack
{
class Camera;
class Profiler;
class Sky;
class Ocean;
} // namespace openblack

namespace openblack::ecs
{
class Registry;
}

namespace openblack::graphics
{
struct DrawnEffects;
struct DrawnFrame;
class L3DMesh;
class Texture2D;
class FrameBuffer;
class ShaderManager;
class ShaderProgram;
struct DrawEncoder;

/// The renderer of the game. The requests of the world to the renderer are in the base class.
class RendererInterface: public RendererRequestsInterface
{
public:
	struct DrawSceneDesc
	{
		const Camera* camera;
		const graphics::FrameBuffer* frameBuffer;
		const ecs::Registry& entities;
		uint32_t time;
		float timeOfDay;
		float smallBumpMapStrength;
		graphics::RenderPass viewId;
		bool drawSky;
		bool drawWater;
		bool drawIsland;
		bool drawEntities;
		bool drawSprites;
		bool drawVegetation;
		bool drawBoundingBoxes;
		bool cullBack;
		bool wireframe;
		/// The hand and its shadow, hidden while a dialog shows its own pointer
		bool drawHand = true;
		/// The glow, the bands and the bracelets of the miracle in the hand. The hand does not show them inside the temple.
		bool drawHandEffects = true;
		/// Submits a group of the labels in the world. The main pass calls it at the point where the game adds or draws the
		/// group. With no function, the caller submits the labels.
		std::function<void(WorldLabelGroup)> submitWorldLabels;
		/// Submits the words of the learning marks up to and with a mark, by the place of the mark in the order that the
		/// game draws the marks in. The main pass calls it before the bulb of each mark.
		std::function<void(uint32_t)> submitLearningWords;
		/// Runs once in the frame, after the frame shades the land and before it collects what the particle effects draw
		std::function<void()> landShaded;
		/// What the frame draws, as the steps of the frame left it. The passes of the land and of the models read only
		/// this. The game gives it to every draw of the scene.
		const DrawnFrame* frame {nullptr};
	};

	// NOLINTNEXTLINE(clang-analyzer-optin.performance.Padding): the fields stay in the order of their meaning
	struct L3DMeshSubmitDesc
	{
		graphics::RenderPass viewId;
		/// Where the draws go: the game thread's encoder when null, or the encoder of a thread that encodes at the same
		/// time
		graphics::DrawEncoder* encoder {nullptr};
		/// Every primitive is added over what is behind it by this share, whatever its material says
		std::optional<float> additiveShare;
		/// Every primitive is blended over what is behind it by each instance's own alpha, whatever its material says
		bool instanceAlpha {false};
		/// With `instanceAlpha`, every primitive draws in its mode of the game's second table, as a see-through object
		/// does: that mode sets the blending, the depth write and the alpha test (see render_modes::SeeThrough)
		bool seeThrough {false};
		/// The alpha reference that every see-through primitive uses in place of the reference of its material, when given
		std::optional<uint8_t> seeThroughRef;
		/// Every primitive is drawn as its material is after the game changes the material to these properties. The
		/// instance's alpha then multiplies the alpha of the texture before the alpha test, as in the game's materials.
		std::optional<graphics::render_modes::Properties> changedMaterials;
		/// Every primitive drops its fragments at or under this alpha, of 1, whatever its material says, when given
		std::optional<float> alphaThreshold;
		/// Every primitive drops its fragments under its material's alpha threshold, even where its material doesn't
		bool materialAlphaTest {false};
		/// Every primitive whose mode has an alpha test uses this reference, of 255, in place of its material's, when given
		std::optional<uint8_t> alphaTestRef;
		const graphics::ShaderProgram* program;
		/// Draws the submeshes that have a lightmap, with it bound to s_lightmap, when set
		const graphics::ShaderProgram* lightmapProgram;
		uint64_t state;
		uint32_t rgba;
		const glm::mat4* modelMatrices;
		uint8_t matrixCount;
		/// Each instance's own bones, for a program that takes them from a texture (s_bones), with where the draw's
		/// first are, how many each instance has and the texture's size (u_bones)
		const graphics::Texture2D* boneTexture {nullptr};
		glm::vec4 bones {0.0f};
		std::unique_ptr<const graphics::InstanceDesc> instanceDesc;
		uint32_t instanceStart;
		uint32_t instanceCount;
		bool isSky;
		bool drawAll; ///< For use in the mesh viewer
		bool morphWithTerrain;
		/// Blend and write depth as each primitive's material says, instead of drawing it opaque
		bool useMaterialBlending;
		/// The table of joints the submeshes with joints turn by, about their pivots (the temple's doors)
		std::span<const glm::mat4> joints;
		/// Draws only the submeshes with joints
		bool onlyJoints;
		/// Leaves out the submeshes with joints while their joints don't turn them
		bool hideShutJoints;
		/// Culls the back faces of the primitives whose materials aren't two-sided, which the mirrored reflection pass
		/// sees from the other side
		bool useMaterialCulling;
		/// Repeats each primitive's texture past its edges only when the primitive's material tells it to, and stops
		/// the texture at its edge texels for the other primitives. Otherwise every texture repeats.
		bool useMaterialAddressing {false};
		bool mirrored;
		/// The fraction of its depth the mesh is pushed back by
		float depthBias;
		/// Where the mesh comes in a pass sorted by depth, the greatest first
		uint32_t sortDepth;
		/// How far the mesh's texture has slid across it, after being scaled by uvScale
		glm::vec2 uvOffset;
		float uvScale {1.0f};
		/// The texture slides only on the primitives whose materials let it, as the game slides a model's skin (the
		/// creature spells' phials); otherwise on every primitive
		bool uvOffsetByMaterial {false};
		/// A texture every primitive with a skin is drawn with in place of it, when set, as the game gives the creature
		/// room's icons
		const TextureHandle* skinTexture;
		/// The alpha of the texture in place of the skins, for a program that reads it apart (s_skinAlpha)
		const Texture2D* skinAlpha {nullptr};
		/// The environment map the mesh is drawn with where its program takes one (s_environment), each primitive taking
		/// it as its material says
		const Texture2D* environment;
		/// When set, every primitive takes the environment map in this way, whatever its material says, as a creature's
		/// body with the environment map does
		std::optional<material_stages::EnvironmentStage> environmentStageForAll;
		/// The villagers' bones, read by the instances of a program that takes them (s_bonePalette)
		const Texture2D* bonePalette {nullptr};
		/// Above 0, the mesh is drawn as its environment map alone in its light, at this alpha, where its program takes
		/// one: a frozen thing's ice shining over it
		float environmentOnlyAlpha {0.0f};
		/// In Creature Isle, a layer of a creature spell over a creature's body: the body again, with this map in place of
		/// its environment map, alone by the map's alpha times environmentOnlyAlpha. Each vertex moves out along its normal
		/// in the world by the push. Then each triangle moves out along its own normal in the world by the spread.
		struct SpellLayer
		{
			const Texture2D* map {nullptr};
			float push {0.0f};
			float spread {0.0f};
		};
		std::optional<SpellLayer> spellLayer;
		/// The alpha that a floor that shows the reflection covers it by, times the alpha of its texture, where its program
		/// shows the reflection (u_reflectionCover)
		float reflectionCoverAlpha {1.0f};
		/// Textures some of the submeshes are drawn with in place of their skins, by submesh
		std::span<const std::pair<uint32_t, TextureHandle>> subMeshTextures;
		/// The submeshes of subMeshTextures that are the temple's pictures: each is drawn in one colour, fogged once at
		/// its first vertex, with no lightmap and no light
		std::span<const uint32_t> pictureSubMeshes;
		/// The submeshes that are the temple's controls: the game multiplies their colour by their control's white, in
		/// whole steps, so 255 becomes 254
		std::span<const uint32_t> controlSubMeshes;
		/// Colours added to some of the submeshes, by submesh, after everything else
		std::span<const std::pair<uint32_t, glm::vec3>> subMeshGlows;
		/// Movements of some of the submeshes in the mesh, by submesh, before the mesh's own matrix
		std::span<const std::pair<uint32_t, glm::vec3>> subMeshOffsets;
		/// Submeshes left undrawn
		std::span<const uint32_t> hiddenSubMeshes;
		/// The primitives of the alpha textured materials (4 and 5) are drawn added over what is behind without writing
		/// depth (13), as the physical shield's dome is made
		bool alphaTexturedAdditive {false};
		/// The colour, 0 to 255, that those added primitives shine in, in place of the land's light (see
		/// graphics::light_shine); none for the land's light
		std::optional<glm::vec3> shineColour;
		/// A colour the mesh is drawn in, where its program takes one: lit when w is 0, otherwise unlit with its alpha by w
		glm::vec4 tint {1.0f, 1.0f, 1.0f, 0.0f};
		/// A piece drawn on another object, as a detailed villager's eyes are, where its program takes it: xyz the point
		/// whose land light, land colour and haze it takes, w its shade of 255 in place of the sun's on each vertex. w 0 for
		/// none.
		glm::vec4 shadeAt {0.0f};
		/// A held thing mirrored in the sea, flat in the light that its draw in the hand took on the frame before: the land's
		/// light and colour at the kept point, the haze of the kept distance, and the kept colours of a fire or poison. The
		/// land's light, the haze and the trees' brightness are those of the frame before.
		std::optional<hand_reflection::HeldLook> heldMirror;
		/// For a held tree mirrored in the sea, the factor that brings the width of its matrix back to the mirrored
		/// width (see hand_reflection::MirroredWidthFactor)
		float heldTreeWidth {1.0f};
		/// Inside the temple, the mesh fades with the temple's depth fog: a model once where it stands, the lightmapped
		/// walls at each vertex. Off for the hand, which the game leaves unfogged.
		bool templeFog {false};
		/// The temple's origin, for a room's mesh: its walls without a lightmap are fogged once each at their first
		/// vertex, placed from here as the game reads it in the temple's own space
		std::optional<glm::vec3> fogFromFirstVertex;
		/// The temple's light, which the lightmapped submeshes are multiplied by, and which is added to every submesh
		/// that doesn't glow, as the game adds the vertices' specular
		glm::vec3 lightMultiply {1.0f};
		/// How much brighter than the land's light where it stands the mesh is, at most white: the god hand is half as
		/// bright again
		float landLightScale {1.0f};
		/// The mesh isn't shaded by the sun, only coloured by the land's light where it stands
		bool unlit {false};
		/// The sun lights the mesh at every detail level, as it does the creatures and the hand
		bool alwaysLit {false};
		/// The mesh is shaded as the game shades the models it lights as it poses them, the glow over a hand holding a
		/// miracle among them: 1.3 n.l + 0.4, from 0.4 to 1, in place of the usual model light
		bool posedModelLight {false};
		/// The mesh takes the land's light of its place on the map with the weights of whole cells, and no distance haze,
		/// as the game lights the phantom building of a scaffold (see graphics::object_land_light)
		graphics::object_land_light::Rule landLightRule {graphics::object_land_light::Rule::AtPoint};
		/// Where the model light is for this mesh in place of where it is this frame, as the creature in the temple's
		/// creature room is lit from the room's fire
		std::optional<glm::vec3> modelLight;
		/// The land's light and colour where the mesh stands and the world's distance haze reach it. Off for a mesh drawn
		/// in a colour of its own alone, with nothing added over it, as the columns of light over the temples and the
		/// village centres are
		bool landLightAndHaze {true};
		/// The land's colour where the mesh stands is added over it after its light. Off for a mesh lit in a colour of its
		/// own that the land's colour never reaches, as the shrinking and growing phials are
		bool landColourAdded {true};
		/// The land's colour that is added is the one of the frame before: the explorers' boat in the sea, which is
		/// mirrored before the frame finds the land's colour at its place
		bool landColourBefore {false};
		/// The world's distance haze fades it and adds its colour. Off for the explorers' boat in the sea, which is mirrored
		/// in its own colour and the land's alone, however far off
		bool hazed {true};
		/// Nothing of the mesh is drawn below this height, when given, where its program takes it
		std::optional<float> cutBelow;
		/// Nothing of the mesh is drawn above this height, when given, where its program takes it: a building drawn as far
		/// as it is built
		std::optional<float> cutAbove;
		/// Every primitive is drawn from both sides
		bool twoSided {false};
		/// The building's inner walls: each vertex moved in across the ground along its normal, by less for a two-sided
		/// material than for another
		bool innerWalls {false};
		/// How far the inner walls stand in whatever the material, when given: a temple's
		std::optional<float> innerWallInset;
		/// The detail the mesh is drawn in, as the bit its parts name it by (see graphics::mesh_detail::LevelBit): only its
		/// parts of that detail are drawn. Its most detailed by default.
		uint8_t detailLevel {1};
		/// Only the submeshes of this status are drawn, in place of those of status 0: a building's scaffold
		std::optional<uint32_t> onlyStatus;
		/// Only the submeshes of status one up to this are drawn, in place of those of status 0: a graveyard's graves
		std::optional<uint32_t> statusesUpTo;
		/// Where a building's model is cut, in its own space: its inner walls and the cap over them are drawn only for a
		/// primitive with a whole triangle below it
		std::optional<float> modelCutHeight;
		/// Where a cut model that follows the land is placed in the world. Its cut and the cap over it then rise with the
		/// land under each corner, as its walls rise when it is drawn.
		std::optional<glm::mat4> landPlacement;
		/// In place of its triangles, each primitive draws the cap over its walls where they are cut, unlit in three
		/// quarters of the object's colour
		bool cap {false};
		/// An object's own colour and alpha, as the game gives some objects: the sun shades the colour (0 to 255) in place
		/// of the land's light where it stands, and every primitive's alpha is its texture's times the alpha (0 to 1).
		/// Less than whole, the primitives that would be drawn opaque blend by it.
		struct ObjectLook
		{
			glm::vec3 colour {255.0f};
			float alpha {1.0f};
		};
		std::optional<ObjectLook> objectLook;
		/// The snow lying where the mesh stands shows on it
		bool snow {false};
		/// The mesh reads the snow by each face, as a fence does (see snow_faces). Its submeshes keep the up part of the
		/// normal of each face in their corners (L3DSubMesh::SplitFacesForSnow).
		bool snowByFace {false};
		/// The creatures' and the hand's moving shadows fall on the mesh, where its program takes them: not on the
		/// creatures themselves, the hand or the villagers a script draws in high detail
		bool groundShadows {true};
		glm::vec3 lightAdd {0.0f};
		/// A creature's body, blended from its base mesh, which is drawn, towards other meshes of the same shape: the
		/// mesh each of the evil to good, thin to fat and weak to strong axes pulls towards, and how far
		struct MorphTargets
		{
			std::array<const L3DMesh*, 3> meshes;
			glm::vec3 weights;
			/// The skins the body is drawn with in place of its base mesh's, by skin id: blended towards how evil or
			/// good it is
			std::span<const std::pair<uint32_t, const Texture2D*>> skins;
			/// Draws the vertices at the seams blended towards their partners (see vertex_blend)
			bool blendSeams {true};
		};
		const MorphTargets* morphTargets {nullptr};
		/// A creature fizzing out of sight, drawn twice through the static scrolling over its skin (creature_fizz_look):
		/// first its depth alone where the static is strong enough, then its body blended over that depth. Frozen, the
		/// ice is then added over all of its mesh.
		struct Fizz
		{
			enum class Pass : uint8_t
			{
				Depth,
				Body,
				Ice,
			};
			Pass pass;
			/// How far it has fizzed, as a byte
			uint8_t level;
			/// How far the static has slid across its skin
			glm::vec2 scroll;
		};
		std::optional<Fizz> fizz;
		/// How frozen the mesh is drawn, 0 to 1, as a piece of a frozen creature that isn't instanced: sheened with ice by
		/// it, where it isn't fizzing
		float freeze {0.0f};
		/// False to show no ice at all, also where the instance says that the creature is frozen. The game's mirrored
		/// body has no ice.
		bool iceShown {true};
	};

	static std::unique_ptr<RendererInterface> Create(GraphicsBackend backend, bool vsync) noexcept;

	~RendererInterface() noexcept override = default;

	virtual void ConfigureView(graphics::RenderPass viewId, glm::u16vec2 resolution, uint32_t clearColor) const noexcept = 0;
	virtual void Reset(glm::u16vec2 resolution) const noexcept = 0;
	/// Gives the state of the window at each frame, also at a frame that draws nothing. The land's block textures lose
	/// their pictures when the window becomes an icon or when the size of the window changes.
	/// - size: the size of the window, in pixels
	/// - minimised: the window is an icon
	virtual void FollowWindow(glm::ivec2 size, bool minimised) noexcept = 0;
	/// Fills the effects of the drawn copy for the next DrawScene, on the game's thread. It runs the steps that read the
	/// world before the land's colour: the skins, the bones, the land's light, the particles' walks, and the corners and
	/// the values that the effects draw. Call it once before each DrawScene, with the same description.
	virtual void FillDrawnEffects(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const noexcept = 0;
	virtual void DrawScene(const DrawSceneDesc& drawDesc) const noexcept = 0;
	/// Encodes the scene on the encode thread, and then does `after` on that thread. Meanwhile the game's thread prepares
	/// the next frame. Until the encode ends, the game's thread must not encode draws, and its resource commands go into
	/// the next frame. The drawn copy of the description must stay the same until then. `finishFrame` ends the frame of
	/// the encode: it calls WaitForDrawBeside, then Frame. A renderer with no encode thread encodes the scene and does
	/// `after` at once.
	virtual void DrawSceneBeside(const DrawSceneDesc& drawDesc, std::function<void()> after,
	                             [[maybe_unused]] std::function<void()> finishFrame) noexcept
	{
		DrawScene(drawDesc);
		if (after)
		{
			after();
		}
	}
	/// Waits until the encode on the encode thread ends. The resource commands of the game's thread then go into the frame
	/// again. The game calls it in `finishFrame`, before Frame.
	virtual void WaitForDrawBeside() noexcept {}
	/// Ends the frame of an encode on the encode thread with its `finishFrame`, thus the frame goes to the graphics. Then
	/// the resource commands of the game's thread go into the frame again in their order. Call it before a change of
	/// what the encode reads, such as the load of a land.
	virtual void FinishDrawBeside() noexcept {}
	/// An encode on the encode thread started, and FinishDrawBeside did not end it
	[[nodiscard]] virtual bool DrawsBeside() const noexcept { return false; }
	/// Bakes the shadows of the things on the land into the land, as the next scene draw does. Call it behind the
	/// loading screen, so that the first frame of a land does not do the bake of the whole island.
	virtual void BakeLandShadows(bool drawVegetation) const noexcept = 0;
	/// Makes textures for the painted skins of count skins. Call it behind the loading screen, so that the first frame
	/// of a creature does not make them.
	virtual void PrepareCreatureSkins(size_t count) const noexcept = 0;
	/// Draws a scene as DrawScene does, but only so that the renderer makes its pipelines and render targets: the next
	/// frame shows none of it, and nothing that later frames draw changes. Call it behind the loading screen, before
	/// the draws of the loading frame, so that the first frames of the game do not make them. Some renderers divide the
	/// draws between some frames: call it with part 0, then with the next part in each frame while it gives true.
	/// The warm-up fills the effects of `frame`, which `drawDesc` draws.
	[[nodiscard]] virtual bool WarmUpScene(DrawnFrame& frame, const DrawSceneDesc& drawDesc, uint32_t part) const noexcept = 0;
	/// Starts or stops a pipeline prefetch. During a prefetch, the frames start each new pipeline of their draws in the
	/// background, where the renderer makes many pipelines at the same time. The frames do not draw the draws whose
	/// pipeline is not ready. Then a warm-up after it gets the ready pipelines without a wait. Gives false when the
	/// renderer cannot make pipelines in the background: then the frames draw as usual.
	virtual bool SetPipelinePrefetch(bool enabled) noexcept = 0;
	/// The number of pipelines that a prefetch started and that are not ready
	[[nodiscard]] virtual uint32_t GetPipelinePrefetchPending() const noexcept = 0;
	/// Makes the next frame link, after its draws, a maximum of `count` programs that no frame used yet. Only a renderer
	/// that links each program at its first draw has such programs. A browser without parallel links does this. With
	/// `wait`, the frame also waits for these links. Then the first draw of the program does not wait for its link.
	virtual void LinkProgramsAhead(uint16_t count, bool wait) noexcept = 0;
	/// The number of programs of the link order that wait for their first draw to link. The shader manager gives the
	/// link order.
	[[nodiscard]] virtual uint32_t GetProgramsNotLinked() const noexcept = 0;
	/// Makes the next frame wait until the GPU did all the work that the renderer sent before it. Then the renderer
	/// releases all the memory that it kept for that work. Without this, some backends keep that memory for hundreds of
	/// command lists and then release all of it in one frame of the game. Call it behind the loading screen.
	virtual void ReleaseGpuWorkMemory() noexcept = 0;
	/// Asks for the frame being made to be written to a PNG once drawn; the file appears whole once written
	virtual void RequestScreenshot(const std::filesystem::path& filepath) noexcept = 0;
	/// How many pipelines the renderer made since it started. The renderer makes a pipeline the first time that a draw
	/// uses a new set of program, state, vertex layouts and target formats, and that frame is slower.
	[[nodiscard]] virtual uint32_t GetPipelinesMade() const noexcept = 0;
	/// How many times the renderer made its graphics device again, after a lost device or a request
	[[nodiscard]] virtual uint32_t GetDeviceRestores() const noexcept = 0;
	/// The bytes of data of the textures, buffers and shaders that the renderer keeps to make its device again
	[[nodiscard]] virtual graphics::device_restore::Kept GetDeviceRestoreKept() const noexcept = 0;
	/// True when the recovery from a lost device failed and the game cannot draw again. Only the web build stops for
	/// this: the desktop renderer tries again until it gets a device.
	[[nodiscard]] virtual bool DeviceRecoveryFailed() const noexcept = 0;
	virtual void SetDebug(bool value) noexcept = 0;
	virtual void SetProfile(bool value) noexcept = 0;
	/// Starts or stops the count of the draws that the renderer encodes, by group and by view. Off by default: a draw
	/// then costs no more than a test.
	virtual void SetCountDraws(bool value) noexcept = 0;
	/// The draws counted since the last call, which start again from zero. Empty while the count is off.
	[[nodiscard]] virtual graphics::DrawCounts TakeDrawCounts() noexcept = 0;

	// TODO(renderer): Remove this function. All renderables should be drawn through RenderingSystem with Components
	virtual void DrawMesh(const L3DMesh& mesh, const L3DMeshSubmitDesc& desc, uint8_t subMeshIndex) const noexcept = 0;
	// TODO(renderer): Should shader manager be available through Locator as a service?
	/// Null when the renderer has no shaders, as on the dedicated server
	[[nodiscard]] virtual graphics::ShaderManager* GetShaderManager() const noexcept = 0;

	/// The creatures that the interface shows over itself. The interface asks for them each frame that it shows them,
	/// as it draws itself, and the next frame of the scene draws them.
	virtual void ShowInterfaceCreatures(interface_creatures::Request request) noexcept = 0;
	/// The creature that the main menu's tattoo editor shows. The game asks for it each frame that the editor shows it,
	/// and the next frame of the scene draws it.
	virtual void ShowMenuCreature(interface_creatures::MenuCreature creature) noexcept = 0;
	/// Copies what the falling spell's film shows into the drawn frame: the copy of the player's creature and the film's
	/// motes. The game calls this before each DrawFilmCreature, before the draw.
	virtual void FillFilmCreature(DrawnFrame& frame, const interface_creatures::FilmCreature& creature) const = 0;
	/// Draws the player's creature in the falling spell's film over the film's picture, in place of the scene, which the
	/// film hides. The game calls this each frame that the film shows the creature. It reads only the drawn frame.
	virtual void DrawFilmCreature(const DrawSceneDesc& desc, const interface_creatures::FilmCreature& creature) const = 0;
};

} // namespace openblack::graphics
