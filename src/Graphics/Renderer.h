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
#include <bitset>
#include <chrono>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <SDL.h>
#include <entt/core/fwd.hpp>
#include <entt/entity/entity.hpp>
#include <entt/entity/fwd.hpp>
#include <glm/fwd.hpp>
#include <glm/mat4x4.hpp>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>

#include "3D/SkyDome.h"
#include "3D/SnowCover.h"
#include "Creature/CreatureHairLight.h"
#include "Enums.h"
#include "Graphics/AtmosphereView.h"
#include "Graphics/DeviceRestore.h"
#include "Graphics/DrawEncoder.h"
#include "Graphics/DrawnCreatures.h"
#include "Graphics/GroundShadow.h"
#include "Graphics/HandReflection.h"
#include "Graphics/HandShadow.h"
#include "Graphics/LakeMirrors.h"
#include "Graphics/LandTextureLoss.h"
#include "Graphics/LightProbesView.h"
#include "Graphics/ListedDrawOrder.h"
#include "Graphics/ObjectDrawWay.h"
#include "Graphics/PaintedSkinStamp.h"
#include "Graphics/PartialBuildCap.h"
#include "Graphics/RendererInterface.h"
#include "Graphics/SeaRows.h"
#include "Graphics/SunShadowView.h"
#include "Graphics/TempleRoomOrder.h"
#include "Graphics/TextureSlots.h"
#include "Graphics/UnderwaterStreamView.h"
#include "Graphics/UnderwaterView.h"
#include "Graphics/UnderwaterWakeField.h"
#include "Graphics/VolumeGlowShell.h"
#include "Graphics/VolumetricCloudsView.h"
#include "Graphics/VolumetricFog.h"
#include "Graphics/VolumetricFogView.h"
#include "Particles/ParticleDrawFrame.h"
#include "Particles/ParticleSymbolLayout.h"
#include "Visual/CoarseEdges.h"
#include "Visual/LandDetail.h"
#include "Visual/RenderPass.h"

#if !defined(LOCATOR_IMPLEMENTATIONS)
#error "Locator interface implementations should only be included in Locator.cpp, use interface instead."
#endif

namespace bgfx
{
struct Encoder;
struct OcclusionQueryHandle;
} // namespace bgfx

namespace openblack
{
class Camera;
class LandIslandInterface;
class LandLightTable;
struct BgfxCallback;
class Game;
class SideThread;
class WorkerPool;

namespace ecs
{
class Registry;
namespace systems
{
struct RenderContext;
}
namespace components
{
struct Abode;
struct CreatureEyes;
struct CreatureHair;
struct CreatureHandGlows;
} // namespace components
} // namespace ecs

namespace graphics
{
class FrameBuffer;
class LandFootprints;
class InfluenceCurtains;
class QuadIndices;
class LandShadowBake;
class L3DSubMesh;
class OffscreenScreenshots;
class RenderThread;
class ScreenGlowPass;
class MorphStreamLayouts;
class ShaderProgram;
class Mesh;
namespace view_frustum
{
struct Frustum;
}

class Renderer final: public RendererInterface
{
public:
	Renderer(uint32_t bgfxReset, std::unique_ptr<BgfxCallback>&& bgfxCallback,
	         std::unique_ptr<RenderThread>&& renderThread) noexcept;
	~Renderer() noexcept final;

	[[nodiscard]] ShaderManager* GetShaderManager() const noexcept final;

	void ConfigureView(RenderPass viewId, glm::u16vec2 resolution, uint32_t clearColor) const noexcept final;

	void FillDrawnEffects(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const noexcept final;
	/// Copies what the draws of the weather, of the water's rings and of the magic shields read
	void CollectWeatherAndWater(DrawnEffects& effects, float turnFraction) const;
	/// Takes the blocks of rain and the quarters of snow that the main view shows, and copies their streaks and flakes.
	/// The systems count what the fill takes as drawn.
	void CollectRainAndSnow(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// Copies the smokes of the chimneys, the mists, the clouds of the sky, the borders of influence, the flashes of
	/// lightning, the walls under the vortices and the eyes of the villagers in high detail
	void CollectMistsAndSmoke(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// Copies the mesh of the object of each glow shell of the particles' frames
	static void CollectShellMeshes(DrawnEffects& effects, const ecs::Registry& registry);
	/// Copies the mesh of the object of each glow shell of a particles' frame
	static void NameShellMeshes(particles::draw::Frame& frame, const ecs::Registry& registry);
	/// Copies the shoals of the fish farms and of the fish puzzles, and the floats of the puzzles' nets
	void CollectFish(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// Copies the globes of the miracles, the new miracles over the chests and the seeds of the icons
	void CollectSeeds(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// The words over the land, the light of the game's start and the advisors, as the steps of the frame made them
	void CollectWordsAndAdvisors(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// The depths of the snow and the requests of the snow for paints of the blocks, for the draw
	void CollectSnowCover() const;
	/// The row of the hints of the gestures and the effects of the holders of its seeds
	void CollectGestureHints(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// Copies the columns of light over the village centres and the temples, the beams of the scrolls and the pulses of
	/// the icons
	void CollectLightColumns(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	/// Makes the read-outs over the houses of a knocked town for the main view
	void CollectKnockReadout(DrawnEffects& effects, const DrawSceneDesc& drawDesc) const;
	void DrawScene(const DrawSceneDesc& drawDesc) const noexcept final;
	void DrawSceneBeside(const DrawSceneDesc& drawDesc, std::function<void()> after,
	                     std::function<void()> finishFrame) noexcept final;
	void WaitForDrawBeside() noexcept final;
	void FinishDrawBeside() noexcept final;
	[[nodiscard]] bool DrawsBeside() const noexcept final { return _drawsBeside; }
	void BakeLandShadows(bool drawVegetation) const noexcept final;
	[[nodiscard]] bool WarmUpScene(DrawnFrame& frame, const DrawSceneDesc& drawDesc, uint32_t part) const noexcept final;
	void PrepareCreatureSkins(size_t count) const noexcept final;
	bool SetPipelinePrefetch(bool enabled) noexcept final;
	[[nodiscard]] uint32_t GetPipelinePrefetchPending() const noexcept final;
	void LinkProgramsAhead(uint16_t count, bool wait) noexcept final;
	[[nodiscard]] uint32_t GetProgramsNotLinked() const noexcept final;
	void ReleaseGpuWorkMemory() noexcept final;
	void DrawMesh(const L3DMesh& mesh, const L3DMeshSubmitDesc& desc, uint8_t subMeshIndex) const noexcept final;
	void ShowInterfaceCreatures(interface_creatures::Request request) noexcept final;
	void ShowMenuCreature(interface_creatures::MenuCreature creature) noexcept final;
	void FillFilmCreature(DrawnFrame& frame, const interface_creatures::FilmCreature& shown) const final;
	void DrawFilmCreature(const DrawSceneDesc& desc, const interface_creatures::FilmCreature& shown) const final;
	void Frame() noexcept final;
	void RequestScreenshot(const std::filesystem::path& filepath) noexcept final;
	[[nodiscard]] std::optional<std::string> TakeScreenshotFailure(const std::filesystem::path& filepath) noexcept final;
	void RequestScreenPicture(const std::string& name, graphics::ScreenPicturer picturer) noexcept final;
	[[nodiscard]] bool ReleasePicturesForFrame() noexcept final;
	[[nodiscard]] std::optional<std::vector<uint8_t>> TakeScreenPicture(const std::string& name) noexcept final;
	[[nodiscard]] bool GetDebug() const noexcept final { return _bgfxDebug; }
	void SetDebug(bool value) noexcept final { _bgfxDebug = value; }
	[[nodiscard]] uint32_t GetPipelinesMade() const noexcept final;
	void RequestDeviceRestore(device_restore::Request request) noexcept final;
	[[nodiscard]] uint32_t GetDeviceRestores() const noexcept final;
	[[nodiscard]] device_restore::Kept GetDeviceRestoreKept() const noexcept final;
	[[nodiscard]] bool DeviceRecoveryFailed() const noexcept final { return _deviceRecoveryFailed; }
	[[nodiscard]] uint32_t GetDrawsOfLastFrame() const noexcept final;
	[[nodiscard]] bool GetProfile() const noexcept final { return _bgfxProfile; }
	void SetProfile(bool value) noexcept final { _bgfxProfile = value; }
	void SetCountDraws(bool value) noexcept final;
	[[nodiscard]] DrawCounts TakeDrawCounts() noexcept final;

	void Reset(glm::u16vec2 resolution) const noexcept final;
	void FollowWindow(glm::ivec2 size, bool minimised) noexcept final;

private:
	/// Paints the footprints into the blocks of the land where they changed
	void PaintLandFootprints(const DrawSceneDesc& drawDesc) const;
	/// Paints the snow again into the blocks in `drawn` that wait for a paint, and gives the snow that each block's texture
	/// shows; none without snow
	const Texture2D* PaintLandSnow(std::span<const glm::ivec2> drawn) const;
	/// Paints the coarse textures of the blocks that the land, the snow and the shadow bake asked to paint, in the game's
	/// order from the camera at `camera`. A block paints again only when the land draws it with its own texture: `drawn`
	/// gives these blocks by their index, in the order of the draws. A pass on the GPU mixes the edges that each painted
	/// block shares with its neighbours (see coarse_edges), and a second pass keeps the coarse textures that the paints
	/// made. paintedSnow is the snow that the blocks' textures show, none without snow.
	void PaintCoarseEdges(glm::vec3 camera, std::span<const size_t> drawn, const Texture2D* paintedSnow) const;
	/// The texture that keeps the blocks' coarse textures as their last paints made them, none before the first paint
	[[nodiscard]] const Texture2D* GetCoarseTextures() const;
	/// Whether the block at a place of the map got a paint of its coarse texture
	[[nodiscard]] bool CoarseEdgesPainted(glm::ivec2 block) const;
	/// The rivers' beds or channels, a footprint for each stretch of river
	/// The land's luminosity this frame: as it was laid, shaded by the clouds and lit by the lights at night
	void DrawLandLuminosityPass(const DrawSceneDesc& drawDesc) const;
	[[nodiscard]] const Texture2D& GetLandLuminosity() const;
	/// The land cells' colours this frame: as they were laid, with the frame's colour stamps (see land_colour_stamps)
	void DrawLandColourPass(const DrawSceneDesc& drawDesc) const;
	/// The sky's dome blended again where the sky has moved on, a band of rows a frame
	void DrawSkyDomePass(const DrawSceneDesc& drawDesc) const;
	/// Gives the program of the sky of the pack its blue noise. With no dither, the noise has no effect.
	void SetSkyDither(const ShaderProgram& program, bool dither) const;
	[[nodiscard]] const Texture2D& GetLandColour() const;
	/// The sun in the sky, after the sky's dome
	void DrawSun(RenderPass viewId, const DrawnFrame& frame) const;
	/// The sun's glare over the finished view, dimmed by what hides the sun from the camera
	/// Tests which samples of the sun's glare the land or the sea hides from the camera, for the draw of the glare
	void CollectSunGlare(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const;
	void DrawSunGlare(const Camera& camera, const DrawnFrame& frame) const;
	/// EXPERIMENT (not for merge): the share of the sun sprite and its glare that shows in an eclipse of the sun
	[[nodiscard]] float EclipseSunShare() const;
	/// Asks the drawing of a glare sample's pixel, between two corners of the screen (0 to 1 from the top left), whether
	/// anything is drawn there nearer than a depth
	void AskGlareSampleDrawn(const Camera& camera, bgfx::OcclusionQueryHandle query, glm::vec2 topLeft, glm::vec2 bottomRight,
	                         float depth) const;
	/// Each vortex's walls, from the sea down under its middle, leaving only their depth: what is drawn after them is
	/// hidden beyond them, which keeps its funnel to the shaft under its hole in the land
	void DrawVortexDepthWalls(const DrawSceneDesc& desc, graphics::RenderPass viewId) const;
	/// The puffs of mist, blended over the scene, the farthest first
	void DrawMists(const DrawSceneDesc& desc) const;
	/// The moon and its glow in the sky, after the sky's dome
	void DrawMoon(RenderPass viewId, const DrawnFrame& frame) const;
	/// EXPERIMENT (not for merge): the moon that looks like the real moon, with the water experiment on. It does not
	/// write its depth, so the clouds and the haze draw over it.
	void DrawRealMoon(RenderPass viewId) const;
	/// The creatures' footprints laid over the land, blended before the rest of what blends, in the main view and the
	/// sea's reflection
	void DrawCreatureFootprints(const DrawSceneDesc& desc) const;
	/// The fish farms' shoals, drawn into what lies under the sea for the sea to be blended over them
	void DrawFishShoals(const DrawSceneDesc& desc) const;
	/// The floats of the ring of the fish puzzle, their parts under the sea's level
	void DrawFishPuzzleFloats(const DrawSceneDesc& desc) const;
	/// The villagers' ground blobs, in the main view
	void DrawGroundBlobs(const DrawSceneDesc& desc) const;
	/// The advisors: those out in the world with the scene, their rainbow trails after all else that blends, and those
	/// near the screen in a view of their own over everything, in the main view
	void DrawAdvisors(const DrawSceneDesc& desc) const;
	/// The villagers too far away to be drawn, each a dark smudge facing the view
	void DrawFarVillagerSmudges(const DrawSceneDesc& desc) const;
	/// The eyes of the villagers a script draws in high detail, over their faces, in the main view
	void DrawVillagerEyes(const DrawSceneDesc& desc) const;
	/// The rain about the camera, each block's in its place among what blends, in the main view
	void DrawRain(const DrawSceneDesc& desc) const;
	/// The rings on the water where things splashed, added over the land and the sea
	void DrawWaterRings(const DrawSceneDesc& desc) const;
	/// The snow falling about the camera where it snows, each quarter of a land block in its place among what blends
	void DrawSnowfall(const DrawSceneDesc& desc) const;
	/// After a knock, a row of little people over each house of the knocked town: one for each adult living there and
	/// one for each free place
	void DrawKnockReadout(const DrawSceneDesc& desc) const;
	/// The smoke from the homes' chimneys, each in its place among what blends, in the main view
	void DrawChimneySmoke(const DrawSceneDesc& desc) const;
	/// Gathers what the particle effects draw this frame, once for every pass
	void CollectParticles(DrawnEffects& effects) const;
	/// Gathers the symbols of belief of each village centre into a frame of its own, as the game draws them after the
	/// centre's column and not with the other effects
	void CollectTownBeliefParticles(DrawnEffects& effects) const;
	/// Makes the corners of the ground blobs that the main view draws
	void CollectGroundBlobs(DrawnEffects& effects, const DrawSceneDesc& desc) const;
	/// Makes the corners of the creatures' footprints that the main view draws
	void CollectCreatureFootprints(DrawnEffects& effects, const DrawSceneDesc& desc) const;
	/// Keeps the ropes of the leashes that the frame shows
	void CollectLeashes(DrawnEffects& effects, const DrawSceneDesc& desc) const;
	/// Keeps the glow shells over the temples' hearts and the collars of the leash posts
	void CollectTempleLooks(DrawnEffects& effects, const DrawSceneDesc& desc) const;
	/// The symbols of belief of one village centre, among the other things that blend. When a view is given, the symbols
	/// are not drawn when all of them are out of it: then they put no pixel on the screen.
	void DrawTownBeliefParticles(const DrawSceneDesc& desc, entt::entity centre,
	                             const view_frustum::Frustum* seenBy = nullptr) const;
	/// For each village centre in turn, calls the draw of its column, then draws its symbols of belief. When a view is
	/// given, the symbols of a centre are not drawn when all of them are out of it. The sprites of all the symbols in
	/// the layout of the symbols go to the GPU in one buffer.
	void DrawTownBeliefCentres(const DrawSceneDesc& desc, std::span<const entt::entity> centres,
	                           const view_frustum::Frustum* seenBy, const std::function<void(size_t)>& drawColumn) const;
	/// The particle effects of one step of the game's frame, in the order the camera of the pass draws them, among the
	/// other things that blend: runs of sprites that share a sheet as one instanced draw, ribbons, models and mists
	void DrawParticles(const DrawSceneDesc& desc, particles::draw::DrawStage stage) const;
	/// Draws the light bulbs of the learning marks at once, after the solid models and before everything that is sorted
	void DrawLearningBulbs(const DrawSceneDesc& desc) const;
	/// Draws what a frame of particles holds, in the order of its commands, seen from a point
	void SubmitParticleFrame(const DrawSceneDesc& desc, const particles::draw::Frame& frame,
	                         std::span<const particles::draw::Command> commands, std::span<const uint32_t> spriteOrder,
	                         std::span<const particles::draw::Command> beforeLand, const glm::vec3& origin,
	                         std::span<const uint32_t> turns = {}) const;
	/// For a warm-up, a sprite of no size for each way that sprites blend, into the pass's blended view
	void WarmUpParticles(const DrawSceneDesc& desc) const;
	/// The opening's light falling from the sky, and its flash where it lands
	void DrawIntroLight(const DrawSceneDesc& desc) const;
	/// The ghosts of the buildings effects destroyed, each laying its depth through a scrolling pattern and then added
	/// over itself where it did, the farthest first
	void DrawDestructionGhosts(const DrawSceneDesc& desc) const;
	/// The explorers' boat mirrored in the sea, in its own flat colour
	void DrawFilmReflections(const DrawSceneDesc& desc) const;
	/// The physical shields' domes
	void DrawShieldDomes(const DrawSceneDesc& desc) const;
	/// A particle's mist, in the translucent pass at a place among what blends
	void DrawParticleMist(const DrawSceneDesc& desc, const particles::draw::MistDraw& mist, uint32_t depth) const;
	/// A particle's model, in the translucent pass at a place among what blends
	void DrawParticleMesh(const DrawSceneDesc& desc, const particles::draw::MeshDraw& draw, uint32_t depth,
	                      const view_frustum::Frustum* seenBy = nullptr) const;
	/// The one-shot globes, the miracles in them and the rings round the extreme ones, in the main and reflected views
	void DrawGlobes(const DrawSceneDesc& desc) const;
	/// The miracles' seeds spinning above the village centres' stone hands and the worship sites' icons, with a ring round
	/// each for every power-up level shown
	void DrawIconSeeds(const DrawSceneDesc& desc) const;
	/// The miracle a chest's town has learnt, spinning above the opened chest
	void DrawRewardSeeds(const DrawSceneDesc& desc) const;
	/// A miracle's seed shown as a model, as a globe holds it or the creature's room shows it
	struct SeedModelDraw
	{
		SpellSeedType seed;
		/// The point its model stands its mesh height above, at its scale
		glm::vec3 middle;
		float scale;
		/// Its turn about the up axis, in radians
		float spin;
		/// A phial's pulse and its texture's frame
		float phialPhase;
		float phialFrame;
		/// How faint a phial is drawn, of 255. A seed drawn at once is drawn at this alpha too.
		uint8_t phialAlpha;
		/// The alignment of the player it is shown for, which makes the flying flock's seed a bat or a dove
		float ownerAlignment;
		/// The seed is lit in white, with no light from the land, as the seeds over the gestures' hints are
		bool unlitWhite {false};
		/// How the game draws it: the object draw over an icon, in a globe and over a chest; at once in the temple, on the
		/// temple's map and over a gesture's hint
		object_draw::Way way {object_draw::Way::Banded};
	};
	/// The programs and the maps that each seed model can use. A draw of many seeds finds them one time.
	struct SeedModelLooks
	{
		const ShaderProgram* object;
		const ShaderProgram* environment;
		const Texture2D* environmentMap;
		const Texture2D* iceMap;
		/// The forward direction of the camera of the pass, or none for the function to ask the camera
		std::optional<glm::vec3> forward;
	};
	[[nodiscard]] SeedModelLooks FindSeedModelLooks() const;
	/// With `seenBy`, the function does not send a draw of the model that is out of that view. The draws go into the
	/// encoder given, or into the game thread's encoder without one. Without `looks`, the function finds them.
	void DrawSeedModel(const DrawSceneDesc& desc, const SeedModelDraw& shown, const view_frustum::Frustum* seenBy = nullptr,
	                   DrawEncoder* encoder = nullptr, const SeedModelLooks* looks = nullptr) const;
	/// The rings round a miracle of a power-up level, as its seed draws them
	struct PowerUpRingsDraw
	{
		const L3DMesh* mesh;
		int rings;
		float spin;
		/// The point of the seed, which is the place of each ring
		glm::vec3 middle;
		float scale;
		glm::vec3 colour;
		/// The alpha of the rings, of 255
		uint8_t alpha;
		/// How the seed is drawn. Each ring draws two times at once. When the object draw draws the seed, the object draw
		/// does the second draw of the last ring.
		object_draw::Way way;
		bool mirrored;
	};
	void DrawPowerUpRings(const DrawSceneDesc& desc, const PowerUpRingsDraw& shown,
	                      const view_frustum::Frustum* seenBy = nullptr, DrawEncoder* encoder = nullptr) const;
	/// The pass what blends in a scene goes to: its own pass after the scene's, but in the temple the scene's own
	[[nodiscard]] RenderPass TranslucentView(RenderPass scene) const;
	/// Whether the frame that the renderer draws shows the inside of the temple
	[[nodiscard]] bool DrawsTemple() const noexcept;
	/// EXPERIMENT (not for merge): whether what blends in the main scene is drawn after the new water, as the eye is above it
	[[nodiscard]] bool BlendAfterWater() const;
	/// The seeds of the creature's best-learnt miracles hovering by the plinths in the creature's room
	void DrawCaveSeeds(const DrawSceneDesc& desc) const;
	/// The seeds of the miracles that the players cast, over the main room's map
	void DrawMapSpellSeeds(const DrawSceneDesc& desc) const;
	/// How the glow over a hand holding a miracle looks this frame: the flow's sheet, the cell of it shown and the
	/// colour it is drawn in
	struct HandGlowLook
	{
		const Texture2D* flow;
		glm::vec2 uvOffset;
		float uvScale;
		/// Of 255
		glm::vec3 colour;
		float alpha;
	};
	/// The glow while the hand holds a miracle, none otherwise
	[[nodiscard]] std::optional<HandGlowLook> HandGlowOf(const DrawSceneDesc& desc) const;
	/// The texture of the flow over the glowing hand from the texture cache, null when it is not there
	[[nodiscard]] const Texture2D* HandFlowTexture() const;
	/// The bands flying onto and off the hand that holds a miracle and the bracelets it wears, in the main view. They
	/// take the place of the hand among what blends.
	void DrawHandMiracleBands(const DrawSceneDesc& desc, uint32_t handDepth) const;
	/// A tribe's power behind a miracle: its name's letters spinning round the hand or rising where it was cast
	void DrawTribalPower(const DrawSceneDesc& desc) const;
	/// The words of the game's pause and speed, after the rest of the scene
	void DrawPauseText(const DrawSceneDesc& desc) const;
	/// A piece of a broken model: its triangles placed by its atom, a draw for each skin
	void DrawParticleFragment(const DrawSceneDesc& desc, const particles::draw::FragmentDraw& fragment, uint32_t depth) const;
	/// A glowing shell over an object's model, by the object as it is drawn this frame
	void DrawParticleShell(const DrawSceneDesc& desc, const particles::draw::ShellDraw& shell, uint32_t depth) const;
	/// A glowing shell over a model at a placement, in a view (a bgfx view id), seen through a projection
	void SubmitGlowShell(uint16_t viewId, entt::id_type meshId, const glm::mat4& model, const particles::draw::ShellDraw& shell,
	                     const glm::mat4& projection, bool reflection, uint32_t depth) const;
	/// The copy of the creature in the falling spell's film, in the film's view
	void DrawFilmCopy(const DrawSceneDesc& desc, const interface_creatures::FilmCreature& shown,
	                  const DrawnCreatures::Film& copy) const;
	/// The motes, the stars, the glows of the copy and the burst of light of the falling spell's film, in the film's view
	void DrawFilmEffects(const interface_creatures::FilmCreature& film) const;
	/// The glows on a creature's body where its pose put them, in a view (a bgfx view id). The draw sorts each glow at its
	/// own place, and the far cull can cut it.
	void DrawCreatureHandGlows(uint16_t viewId, const ecs::components::CreatureHandGlows& glows, const glm::mat4& projection,
	                           bool reflection, const glm::vec3& cameraOrigin) const;
	/// The half diagonal of the box of the creed model, which the far cull of a glow uses
	[[nodiscard]] float GlowShellHalfDiagonal() const;
	/// The glows of the creed objects, each sorted by the distance of its object from the camera, in a view (a bgfx view id)
	void DrawCreedGlows(uint16_t viewId, const ecs::systems::RenderContext& context, const glm::mat4& projection,
	                    bool reflection, const glm::vec3& cameraOrigin) const;
	/// The band of a glowing shell over a part of a model, made when first drawn; nullptr for a part without one
	[[nodiscard]] const VolumeGlowShell* GlowShellOf(entt::id_type mesh, uint32_t subMesh) const;
	/// A frame of a particle light map as a texture of its colours, made when first stamped
	[[nodiscard]] const Texture2D* ParticleLightMap(entt::id_type bitmap, int frame) const;
	/// The texels of a frame of a particle light map, of grey or colour; none for a light map that cannot stamp
	[[nodiscard]] std::span<const uint8_t> ParticleLightMapTexels(entt::id_type bitmap, int frame) const;
	/// The border of the players' influence, in the main view. Outside the temple the game draws it at once after
	/// everything else that it draws at once, before everything that it sorts.
	void DrawInfluenceBorder(const DrawSceneDesc& desc) const;
	/// The ripples the hand makes crossing a border, each in its place among what blends, in the main view
	void DrawInfluenceRipples(const DrawSceneDesc& desc) const;
	/// A mesh of the sky's, in a colour, with a texture and that texture's alpha
	struct CelestialDraw
	{
		entt::id_type meshId;
		entt::id_type textureId;
		entt::id_type alphaTextureId;
		glm::mat4 model;
		glm::vec4 colour;
		/// See vs_celestial
		glm::vec4 celestial;
		uint64_t state;
	};
	void DrawCelestialMesh(RenderPass viewId, const CelestialDraw& draw) const;
	/// The hand's glow on the water at night, under the sea
	void DrawHandWaterGlow(const DrawSceneDesc& desc) const;
	/// The sea's rows, ripple, period and colour for the camera
	void SetSeaUniforms(const ShaderProgram& waterShader, const Camera& camera) const;
	/// The sea's uniforms of this frame, as SetSeaUniforms gave them to the sea, for the lakes' water
	void SetLakeUniforms(const ShaderProgram& lakeShader) const;
	/// Bakes the shadows of the island's trees, rocks and buildings into its land (see LandShadowBake), and draws the trees'
	/// moving shadows when they are asked for (see ObjectShadows)
	void DrawObjectShadowPass(const DrawSceneDesc& drawDesc) const;
	/// Finds the casters of the moving shadows and starts the workers on their shadows. The draw continues while the
	/// workers make them, and DrawGroundShadowPass takes them.
	void StartGroundShadows(const DrawSceneDesc& drawDesc) const;
	/// Draws the coverage of the flattened silhouettes of the creatures, the hand and the villagers a script draws in
	/// high detail, for their moving shadows on the land (see GroundShadow)
	void DrawGroundShadowPass(const DrawSceneDesc& drawDesc) const;
	/// One body of a moving shadow: a mesh in its pose, blended towards morph targets when given them
	struct GroundShadowBody
	{
		const L3DMesh* mesh;
		glm::mat4 model;
		std::span<const glm::mat4> pose;
		const L3DMeshSubmitDesc::MorphTargets* morph;
		/// It covers only the second row of each texel's pair of sample rows, as the hand itself does
		bool secondRowsOnly;
		/// It fills the shadow through its textures' alpha and the fill is softened, as a tree, a pot or a crop does
		bool throughAlpha {false};
	};
	/// The memory in which one lane of the workers makes a shadow (see GroundShadowScratch below)
	struct GroundShadowScratch;
	/// Adds a body's points in the world, its counted parts and what it writes, to those of the shadow being made
	static void AddGroundShadowBody(const GroundShadowBody& body, GroundShadowScratch& scratch);
	/// The levels of the texture of the shadow being made, from the coverage of its counted parts
	[[nodiscard]] static std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels>
	GroundShadowLevels(const GroundShadow::Footprint& footprint, uint8_t alpha, GroundShadowScratch& scratch);
	/// The levels of the part of a shadow that its bodies fill through their textures' alpha (see shadow_texture)
	[[nodiscard]] std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels>
	ShadowTextureLevels(std::span<const GroundShadowBody> bodies, const GroundShadow::Footprint& footprint,
	                    const GroundShadow::Cast& cast, uint8_t alpha) const;
	/// Hands the moving shadows to the land's program, or none where it isn't to receive them. Each block sets its own
	/// u_groundShadowBlock, because bgfx accepts a uniform only once for each draw.
	void SetGroundShadowUniforms(const ShaderProgram& program, bool receives) const;
	/// The objects' shadows on the land: those drawn each frame and the trees' baked ones
	void SetObjectShadowUniforms(const ShaderProgram& program) const;
	/// Hands the moving shadows that fall on objects to an object's program, or none where it isn't to receive them
	void SetObjectGroundShadowUniforms(DrawEncoder& to, const ShaderProgram& program, bool receives) const;
	/// The uniforms the draws of meshes set, in the order of their names in the renderer
	enum class MeshUniform : uint8_t
	{
		DepthBias,
		Tint,
		Glow,
		Darkening,
		MorphWeights,
		VertexBlend,
		UvOffset,
		SeaClip,
		Snow,
		SnowDepth,
		SnowTexture,
		SnowAlpha,
		Window,
		Diffuse,
		Lightmap,
		Environment,
		Heightmap,
		LandLight,
		LandLuminosity,
		LandLightTexture,
		LandColour,
		Haze,
		HazeColour,
		ModelLight,
		GroundShadowInfo,
		GroundShadowData,
		SkyAlphaThreshold,
		ObjectLook,
		KeepBelow,
		Inset,
		BonePalette,
		CreatureSpellLook,
		ShadeAt,
		FogAt,
		EnvironmentStage,
		LightRule,
		Shine,
		SkinAlpha,
		ReflectionCover,

		_count
	};
	static constexpr std::array<std::string_view, static_cast<size_t>(MeshUniform::_count)> k_MeshUniformNames {
	    "u_depthBias",         //
	    "u_tint",              //
	    "u_glow",              //
	    "u_darkening",         //
	    "u_morphWeights",      //
	    "u_vertexBlend",       //
	    "u_uvOffset",          //
	    "u_seaClip",           //
	    "u_snow",              //
	    "s_snowDepth",         //
	    "s_snow",              //
	    "s_snowAlpha",         //
	    "u_window",            //
	    "s_diffuse",           //
	    "s_lightmap",          //
	    "s_environment",       //
	    "s_heightmap",         //
	    "u_landLight",         //
	    "s_landLuminosity",    //
	    "s_landLight",         //
	    "s_landColour",        //
	    "u_haze",              //
	    "u_hazeColour",        //
	    "u_modelLight",        //
	    "u_groundShadowInfo",  //
	    "s_groundShadowData",  //
	    "u_skyAlphaThreshold", //
	    "u_objectLook",        //
	    "u_keepBelow",         //
	    "u_inset",             //
	    "s_bonePalette",       //
	    "u_creatureSpellLook", //
	    "u_shadeAt",           //
	    "u_fogAt",             //
	    "u_environmentStage",  //
	    "u_lightRule",         //
	    "u_shine",             //
	    "s_skinAlpha",         //
	    "u_reflectionCover",   //
	};
	using MeshUniforms = std::array<std::optional<UniformHandle>, static_cast<size_t>(MeshUniform::_count)>;
	/// A program's handles of the mesh uniforms it has, looked up by name the first time it draws a mesh
	[[nodiscard]] const MeshUniforms& MeshUniformsOf(const ShaderProgram& program) const;
	/// Draws a submesh, with a texture in place of its skins when given one. The offset moves the submesh in its mesh.
	void DrawSubMesh(const L3DMesh& mesh, const L3DSubMesh& subMesh, const L3DMeshSubmitDesc& desc, bool preserveState,
	                 const TextureHandle* texture = nullptr, glm::vec3 glow = glm::vec3(0.0f),
	                 glm::vec3 offset = glm::vec3(0.0f), bool picture = false, bool control = false) const;
	/// What a primitive cut at a height in its model's own space shows: whether anything of it is drawn below the cut,
	/// and the cap over its cut walls. Made once for each cut.
	struct Cap
	{
		bool drawsBelow {false};
		std::vector<partial_build_cap::CapVertex> vertices;
	};
	struct CapPrimitive
	{
		const void* key;
		uint32_t indicesOffset;
		uint32_t indicesCount;
		bool twoSided;
	};
	[[nodiscard]] const Cap& CapOf(const L3DSubMesh& subMesh, const CapPrimitive& primitive, float height,
	                               const std::optional<glm::mat4>& landPlacement) const;
	/// The same for a model that follows the land, placed in the world: each corner rises with the land under it
	[[nodiscard]] const Cap& LandCapOf(const L3DSubMesh& subMesh, const CapPrimitive& primitive, float height,
	                                   const glm::mat4& placement) const;
	/// Binds a cap's corners as the vertices of the next draw; false when there is no room for them this frame
	[[nodiscard]] static bool BindCap(bgfx::Encoder& encoder, const std::vector<partial_build_cap::CapVertex>& cap);
	/// The views of a scene pass, and what its parts read that DrawPass finds before them
	struct ScenePass;
	/// The pose that the draw helper of the entities gives to one draw
	struct EntityPose;
	/// The flat colour of a thing that the game mirrors in the sea by itself
	struct FlatLook;
	void DrawPass(const DrawSceneDesc& desc) const;
	/// Draws the sky dome, the sun and the moon into the sky's view
	void DrawPassSky(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Draws the sea into the sky's view, then the depth walls of a vortex
	void DrawPassWater(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Draws the land in its own view, then the creature footprints on it
	void DrawPassLand(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Draws the water of the lakes above the sea of a generated land in the view itself, after the land
	void DrawPassLakes(const DrawSceneDesc& desc) const;
	/// Makes the mesh of the lakes' water again when the lakes change. False when the land has no lakes. The fill of the
	/// frame calls it, because it reads the cells of the land.
	bool PrepareLakeMesh() const;
	/// Draws the mirror of each level of the lakes' water in view, as the sea's reflection is drawn at the sea's level
	void DrawLakeMirrors(const DrawSceneDesc& drawDesc) const;
	/// Copies the sky of the sea's reflection, before the land that the sea mirrors, for each level of the lakes that has
	/// no mirror in this frame. The copy happens only when such a level is in view.
	void CopyLakeSky(const FrameBuffer& reflection) const;
	/// Releases the lakes' mesh, the layers of their mirrors, the copy of the sky and the questions of their water
	void ReleaseLakes() const;
	/// The height of the water that a pass mirrors: a lake's level in its mirror, else the sea's level
	[[nodiscard]] float MirrorLevelOf(RenderPass viewId) const;
	/// The pass that draws what is under water at a height: the pass of a lake's mirror when a lake with a mirror has its
	/// level there, else the pass under the sea. None when the lake's mirror of the frame before stays, because that
	/// mirror holds what was under its water then.
	[[nodiscard]] std::optional<RenderPass> UnderWaterPassAt(float waterLevel) const;
	/// The view of a pass that draws into a mirror, with the floor of a lake's mirror at the lake's level
	[[nodiscard]] view_frustum::Frustum SceneFrustum(const DrawSceneDesc& desc) const;
	/// The size in pixels of the view that a scene's pass draws: the rectangle of a lake's mirror, else its target
	[[nodiscard]] glm::vec2 SceneTargetOf(const DrawSceneDesc& desc) const;
	/// Draws the models: the entities, the vegetation, the lights of the temple and the sprites
	void DrawPassModels(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Draws the solid models placed this frame of one step of the temple's room order. The threads that encode draws can
	/// draw them at the same time.
	void DrawPassPlacedModels(const DrawSceneDesc& desc, auto& draws, temple_room_order::Step step) const;
	/// Draws the creatures, the creatures of the interface and of the menu, and the creatures of the warm-up
	void DrawPassCreatures(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const;
	/// Draws the animals by model, then each thing that is posed by itself
	void DrawPassAnimals(const DrawSceneDesc& desc, auto& draws) const;
	/// Draws what the hand holds, mirrored in the sea
	void DrawPassMirroredHeld(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const;
	/// Draws the villagers that are posed from the bone palette
	void DrawPassPaletteVillagers(const DrawSceneDesc& desc, auto& draws) const;
	/// Draws the things that blend over the solid models
	void DrawPassTranslucent(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const;
	/// Draws all the placed things of the meshes of only blended primitives, of one step of the temple's room order
	void DrawPassBlendedPlaced(const DrawSceneDesc& desc, auto& draws, temple_room_order::Step step,
	                           const auto& sortDepthOf) const;
	/// In the temple, draws the meshes of the rooms that the player is not in, after the room that the player is in
	void DrawPassOtherTempleRooms(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const;
	/// Draws the temple's pool and map, the seeds, the learning words, the mists, the leashes and the other effects that
	/// the game adds before the hand
	void DrawPassEffects(const DrawSceneDesc& desc) const;
	/// Gives the turns of the draws of the land's draw in this pass: the columns over the temples, then the ghosts, then
	/// each draw of the objects of the list in the order of the list, then the steps after the list. The game thread's
	/// encoder then takes the turn of the steps after the list.
	void GiveListedTurns(const DrawSceneDesc& desc) const;
	/// Sets the turn of the next submits of an encoder, of the game thread's encoder when there is none. At an equal key
	/// a draw of a lower turn comes first.
	void TakeTurn(uint32_t turn, bgfx::Encoder* encoder = nullptr) const;
	/// Sets the turn of the next submits to the turn of a draw of the listed objects
	void TakeListedTurn(listed_draw_order::Source source, uint32_t index, bgfx::Encoder* encoder = nullptr) const;
	/// The game thread's encoder takes the next turn of the frame, after the turns of the listed draws
	void EndListedTurns() const;
	/// Ends the listed turns when it goes out of scope
	class ListedTurnsEnd
	{
	public:
		explicit ListedTurnsEnd(const Renderer& renderer)
		    : _renderer(renderer)
		{
		}
		ListedTurnsEnd(const ListedTurnsEnd&) = delete;
		ListedTurnsEnd& operator=(const ListedTurnsEnd&) = delete;
		~ListedTurnsEnd() { _renderer.EndListedTurns(); }

	private:
		const Renderer& _renderer;
	};
	/// Submits a group of the labels in the world at this point of the main pass. The other passes do not show the labels.
	void SubmitWorldLabels(const DrawSceneDesc& desc, WorldLabelGroup group) const;
	/// Draws the effects that the game adds after the hand and its particles: the shields' domes, the columns over the
	/// village centres with their symbols of belief, the floating numbers, the rain and the snowfall, the villagers'
	/// names and the tip bubble
	void DrawPassEffectsAfterParticles(const DrawSceneDesc& desc) const;
	/// Draws the hand mirrored in the sea, then the hand
	void DrawPassHand(const DrawSceneDesc& desc, const ScenePass& pass, auto& draws) const;
	/// Draws the debug lines of the main view: the bounding boxes, the footpaths and the streams
	void DrawPassDebugLines(const DrawSceneDesc& desc, auto& draws) const;
	/// Draws the entities part by part. It gives the parts above `draws`: its state and the draw helpers that they share.
	void DrawPassEntities(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Draws the trees and the other vegetation
	void DrawPassVegetation(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Draws the sprites
	void DrawPassSprites(const DrawSceneDesc& desc, const ScenePass& pass) const;
	/// Sets the debug mode of bgfx: the stats, the debug text and the wireframe
	void SetPassDebugMode(const DrawSceneDesc& desc) const;
	/// Draws `count` things that do not depend on each other, `draw(index, encoder)` drawing the thing at the index into
	/// the encoder. Each thing starts from an encoder with nothing bound and no state, also when the game's thread draws
	/// them all, and the encoder is clean again after the last. When the switch to encode on many threads is on, the
	/// worker threads draw some of the things at the same time, each run of things into an encoder of its thread. Their
	/// draws then still come in the order that one thread gives them, so the picture is the same. `draw` must only read
	/// the frame's state, and only the resources that are loaded.
	using EncodeDraw = std::function<void(size_t index, DrawEncoder& encoder)>;
	void EncodeInOrder(size_t count, const EncodeDraw& draw) const;
	/// How many threads encode draws together now: 1 when only the game's thread does
	[[nodiscard]] size_t EncodeLanes() const;
	/// EXPERIMENT (not for merge): the island is out of sight over the horizon, or the camera is far round the planet
	[[nodiscard]] static bool IslandHidden(const Camera& camera);
	/// EXPERIMENT (not for merge): whether the view is under the sea this frame. When it is, the main scene is drawn into
	/// the underwater target, with no sea, and the frame's underwater uniforms are kept.
	bool BeginUnderwater(DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): the scene drawn through the water into the window, and the motes in the water
	void EndUnderwater(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): one face of the cube of the far scene round the eye, which the water reflects. Each
	/// frame draws the next face, with the sky, the land and what stands on it.
	void DrawUnderwaterEnvironment(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): the land's uniforms for the view under the sea, off unless `active`
	void SetTerrainUnderwater(const ShaderProgram& program, bool active) const;
	/// EXPERIMENT (not for merge): one step of the foam that builds up on the water and decays, when the foam field
	/// moves on this frame (see underwater::FoamClock)
	void StepUnderwaterFoam(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): the foam field and the silt for one of the water's programs. The foam field goes in
	/// sampler stage `foamStage`, and the silt's noise in `noiseStage` when it is given.
	void BindUnderwaterDepth(const ShaderProgram& program, uint8_t foamStage, std::optional<uint8_t> noiseStage) const;
	/// EXPERIMENT (not for merge): the volumetric clouds of this frame: their weather eases, and their uniforms are kept.
	/// None while the clouds are off; the original game's clouds show then.
	void BeginClouds(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): whether the volumetric clouds take the place of the original clouds this frame
	[[nodiscard]] bool VolumetricCloudsShown() const { return _cloudsFrame.has_value(); }
	/// EXPERIMENT (not for merge): the map of the clouds' shadow, the rays through the clouds and their blend with the
	/// frames before, then the clouds over the scene: into the scene's target under the water, else over the water
	void DrawClouds(const DrawSceneDesc& desc, const FrameBuffer& sceneTarget) const;
	/// EXPERIMENT (not for merge): the clouds in one face of the cube of the far scene, seen from its middle
	void DrawCloudsInEnvironment(const glm::vec3& centre) const;
	/// EXPERIMENT (not for merge): the clouds' uniforms and their textures for one program
	void SetCloudUniforms(const ShaderProgram& program, const volumetric_clouds::CloudUniforms& uniforms) const;
	/// EXPERIMENT (not for merge): sets the curve of the world far away for a program that uses it, a flat world without
	/// the experiment's air
	void SetWorldCurve(const ShaderProgram& program) const;
	/// EXPERIMENT (not for merge): sets the sky above the air and the aurora for a program that draws the air's sky
	void BindAirSky(const ShaderProgram& program) const;
	/// EXPERIMENT (not for merge): the planets, the meteors, the satellites, the zodiacal light and the moon's halo of
	/// the night sky (night_sky.sh)
	void BindNightSky(const ShaderProgram& program) const;
	/// EXPERIMENT (not for merge): the map of the clouds' shadow for the water, in a sampler stage; none when the
	/// clouds are off
	void BindCloudShadow(const ShaderProgram& program, uint8_t stage) const;
	/// EXPERIMENT (not for merge): the shadows of the sun and the moon this frame: whether the maps of the environment
	/// are made again, and the light. None while the shadows are off.
	void BeginShadows(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): the map of the sun's visibility, the light's maps and the things' shadows over the
	/// scene's colour
	void DrawSunShadows(const DrawSceneDesc& desc, const FrameBuffer& sceneTarget) const;
	/// EXPERIMENT (not for merge): the map of the sun's visibility for one program, in a sampler stage; off while the
	/// shadows are off
	void BindSunVisibility(const ShaderProgram& program, uint8_t stage) const;
	/// EXPERIMENT (not for merge): the volumetric fog of this frame: its layers for the time of day, the wetness and
	/// the storm, and its light. None while the fog is off.
	void BeginFog(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): the fog's grid, its sum from the eye, then the fog over the scene and the water
	void DrawFog(const DrawSceneDesc& desc, const FrameBuffer& sceneTarget) const;
	/// EXPERIMENT (not for merge): the air's light of this frame (the haze, the sky near the horizon and the sky's light
	/// for the shade), and the textures of the air that the sky reads. None while the experiment is off.
	void BeginAtmosphere(const DrawSceneDesc& desc) const;
	/// EXPERIMENT (not for merge): the haze's grid, then the haze over the scene and the water
	void DrawHaze(const DrawSceneDesc& desc, const FrameBuffer& sceneTarget) const;
	/// EXPERIMENT (not for merge): the air's uniforms and textures for one program; `skyShare` is how much of the air's
	/// sky the sky's dome shows near the horizon
	void BindAtmosphere(const ShaderProgram& program, float skyShare, bool screenAurora = false) const;
	/// EXPERIMENT (not for merge): binds the haze's grid that follows the view at a sampler stage, when the grid is drawn
	/// this frame; true when it is bound
	[[nodiscard]] bool BindHazeGrid(const ShaderProgram& program, uint8_t stage) const;
	/// EXPERIMENT (not for merge): the sun's light through the leaves and round their edges, for the trees' program; off
	/// while the experiment or the light in the shade is off
	void BindFoliageLight(const ShaderProgram& program) const;
	/// EXPERIMENT (not for merge): the light probes, a band of rows a frame after each new set of shadows, and the blend
	/// of the old grid into the new
	void DrawLightProbes(const DrawSceneDesc& desc, bool newShadows) const;
	/// EXPERIMENT (not for merge): starts the effects that keep the frames before again, after a jump of the time of
	/// day or of the eye
	void RestartAfterJump() const;
	/// EXPERIMENT (not for merge): the shade from the scene's depth, at half the screen's size
	void DrawAmbientOcclusion(const DrawSceneDesc& desc, const FrameBuffer& sceneTarget) const;
	/// EXPERIMENT (not for merge): the light in the shade for one program: the grid of light probes in a sampler stage,
	/// and the sky's light as uniforms
	void BindLighting(const ShaderProgram& program, uint8_t stage) const;
	/// EXPERIMENT (not for merge): the sea bed past the land's blocks, in the land's pass of the main view
	void DrawFarSeabed(RenderPass landViewId) const;
	/// EXPERIMENT (not for merge): the reef's coral and plants, in the land's pass of the main view
	void DrawReef(RenderPass landViewId) const;
	/// EXPERIMENT (not for merge): the jellyfish in the deep water: their bodies and the far water behind them, in the
	/// scene
	void DrawJellyfish() const;
	/// EXPERIMENT (not for merge): the light of the jellyfish, added over the water after the water's pass
	void DrawJellyfishGlow(bgfx::ViewId viewId, const FrameBuffer& target) const;
	/// EXPERIMENT (not for merge): binds the jellyfish round the eye this frame for a draw; false when there are none
	[[nodiscard]] bool BindJellyfish() const;
	/// EXPERIMENT (not for merge): finds the jellyfish round the eye this frame, steps their flashes and finds the
	/// lights of the nearest
	void PrepareJellyfish() const;
	/// EXPERIMENT (not for merge): sets the lights of the jellyfish on a program that reads them (jelly_light.sh)
	void SetJellyLights(const ShaderProgram& program) const;
	/// EXPERIMENT (not for merge): the steps of the water's field of small waves this frame, before the water reads it
	void StepWakeField() const;
	/// EXPERIMENT (not for merge): the field of small waves and the hulls, for the water's pass
	void BindWakeField(const ShaderProgram& program) const;
	/// EXPERIMENT (not for merge): the splashes where things fall into the water, over the water
	void DrawSplashes(const FrameBuffer& target) const;
	/// EXPERIMENT (not for merge): the rivers' flow map and its place, for one of the water's programs, in sampler stage
	/// `stage`; `fallback` is bound in its place while the land has no rivers
	void BindStreamMap(const ShaderProgram& program, uint8_t stage, const Texture2D& fallback) const;
	/// EXPERIMENT (not for merge): the water in the rivers, over the scene after the sea
	void DrawStreams(const FrameBuffer& target, const Camera& camera) const;
	/// EXPERIMENT (not for merge): the leaves and twigs that drift on the rivers and out to sea
	void DrawDrifters() const;
	/// EXPERIMENT (not for merge): the splashes where the hand taps the water
	void DrawTaps(const FrameBuffer& target) const;
	/// The beams of the temple's spot lights and the light its windows shed, which the game draws in its
	/// rooms but not in the reflection of the main room
	void DrawLightBeams(const DrawSceneDesc& desc) const;
	/// The sheet of white light at the main room's way out, while the camera walks through that door
	void DrawTempleExitGlow(const DrawSceneDesc& desc) const;
	/// The shell of the creed's light over each temple's heart late in its destruction
	void DrawTempleCreedShells(const DrawSceneDesc& desc) const;
	/// The temple's domes of mist, which the game draws facing the camera with a frame of the smoke texture
	void DrawMistDomes(const DrawSceneDesc& desc) const;
	/// The text the temple's rooms write in the world this frame: the signs' labels and the scroll the camera is close to
	void DrawTempleText(const DrawSceneDesc& desc) const;
	/// The temple's map: the land seen from above, unlit, once a visit to the temple
	void DrawTempleMapPass() const;
	/// Makes the temple's map at half size from the map: each texel is the texel at twice its column and twice its row
	void HalveTempleMap() const;
	/// The main room's pool: its water twice, turned an eighth apart, each shimmering as the other fades
	void DrawTemplePool(const DrawSceneDesc& desc) const;
	/// The temple's map: the island in relief over the main room's pool
	void DrawTempleMap(const DrawSceneDesc& desc) const;
	/// A black floor under the whole temple, which the cracks the rooms are modelled with show instead of the sky
	void DrawTempleUnderside(const DrawSceneDesc& desc) const;
	/// The markers on the temple's map, on soft glows that show through anything
	void DrawTempleMapMarkers(const DrawSceneDesc& desc) const;
	/// The creature's room's belts and medals
	void DrawCaveTrophies(const DrawSceneDesc& desc) const;
	/// A creature's eyes and eyelids, after its body: frozen with it, or else fizzing with it, drawn through the static
	/// after its body's passes, from that sort depth on
	void DrawCreatureEyes(const DrawSceneDesc& desc, const ecs::components::CreatureEyes& eyes,
	                      const L3DMeshSubmitDesc& bodyDesc, float fizz, float freeze, uint32_t fizzSortDepth) const;
	/// A creature's strands of hair, as ribbons facing the camera blended over the scene, lit from where the creature is
	void DrawCreatureHair(const DrawSceneDesc& desc, const ecs::components::CreatureHair& hair, glm::vec3 origin) const;
	/// The same, in the given pass, with the ribbons turned to the given eye, for a creature in a view of its own. A
	/// creature with a look of its own gives its hair its light and added colour (0 to 255) in place of the land's.
	/// With `keptColours`, the hair takes the colours that the last hair of an earlier frame kept.
	void DrawCreatureHair(const DrawSceneDesc& desc, const ecs::components::CreatureHair& hair, glm::vec3 origin,
	                      RenderPass pass, glm::vec3 eye, std::optional<glm::vec3> ownLight = std::nullopt,
	                      std::optional<glm::vec3> ownAdded = std::nullopt, bool keptColours = false) const;
	/// The hair of a creature body with the environment map, lit with the colours of the last usual hair draw before it
	/// (see creature_hair_light)
	void DrawEnvironmentHair(const DrawSceneDesc& desc, entt::entity creature, const ecs::components::CreatureHair& hair,
	                         glm::vec3 origin) const;
	/// Find how the hair of each body with the environment map takes its colours, from this frame's bodies in the game's
	/// order
	void PlanCreatureHairLight(const DrawSceneDesc& drawDesc) const;
	/// Keep the colours of this frame's last usual hair draw for the next frame
	void KeepCreatureHairLight() const;
	/// Keep the colours that the world gave the bodies of the players' creatures in this frame, which the statistics box
	/// uses in the frames that do not draw the land
	void KeepWorldBodyColours() const;
	struct HairLightSource;
	/// Write the light and the added colour of a hair into a row of a target's two texels, in the pass of the target. With
	/// no hair, the start colours.
	void SubmitHairLightTexels(bgfx::ViewId viewId, float row, const HairLightSource* source, bool landLit,
	                           const std::array<glm::vec4, 2>& haze) const;
	/// Draws the body of a creature that the interface shows: its mesh, its instance among those of the interface's
	/// creatures, its pose, where its bones start in the texture of the posed bones, its shape and its eyes
	using InterfaceCreatureBody = std::function<void(
	    entt::id_type mesh, uint32_t instance, std::span<const glm::mat4> bones, std::optional<uint32_t> firstBone,
	    const L3DMeshSubmitDesc::MorphTargets* targets, const ecs::components::CreatureEyes* eyes)>;
	/// The creatures that the interface asked to show last, each moved to its place before the interface's camera
	void DrawInterfaceCreatures(const DrawnCreatures::Interface& shown, const InterfaceCreatureBody& drawBody) const;
	/// The creature that the main menu's tattoo editor asked to show last, in its view of its own
	void DrawMenuCreature(const DrawSceneDesc& desc, const DrawnCreatures::Menu& shown,
	                      const InterfaceCreatureBody& drawBody) const;
	/// The columns of light over the village centres of the players whose borders show. Each centre's symbols of belief
	/// come just after its column, also in the reflection.
	void DrawTownColumns(const DrawSceneDesc& desc) const;
	/// The columns of light over the temples of the players whose borders show
	void DrawTempleColumns(const DrawSceneDesc& desc) const;
	/// The beams of light the started scrolls stand in
	void DrawScrollBeams(const DrawSceneDesc& desc) const;
	/// The pulse models that shrink into the charging icons at the worship sites, added over the scene in their players'
	/// colours
	void DrawIconPulses(const DrawSceneDesc& desc) const;
	/// A tall shaft of light standing at a point and turned to face the eye, added over the scene in a colour: the
	/// columns over villages and temples, and the scrolls' beams. With a view, a shaft out of that view is not drawn. The
	/// game draws each shaft through the object draw, and its mesh is sorted whole, so the shaft takes the key of a
	/// placed model at its point among the sorted things. A shaft that `fades` does not draw after its distance bands
	/// end, and it keeps its own strength in the fade band. The other shafts draw at any distance.
	void DrawLightShaft(const DrawSceneDesc& desc, const L3DMesh& mesh, const glm::vec3& position, const glm::vec4& tint,
	                    const view_frustum::Frustum* seenBy = nullptr, bool fades = false) const;
	/// The leashes' ropes, each a ribbon lit by the land beneath it, and their shadows on the land
	void DrawLeashes(const DrawSceneDesc& desc) const;
	/// The collars of the leashes the gestures' hints offer, each over its hint's square, seen through a camera of its
	/// own
	void DrawGestureHintCollars(const DrawSceneDesc& desc) const;
	/// The seeds and the globe that the gestures' hints picture, each over its hint's square, seen through the collars'
	/// camera: a seed spins with the effect of its holder over it and its rings round it
	void DrawGestureHintSeeds(const DrawSceneDesc& desc) const;
	/// The leashes hanging on the temples, and the one carried in the hand, each drawn just after its glow
	void DrawTempleLeashes(const DrawSceneDesc& desc) const;
	/// A texture of side by side texels for a painted skin: a spare one, else a new one. None if bgfx has no more textures.
	[[nodiscard]] std::unique_ptr<Texture2D> TakeCreatureSkinTexture(uint16_t side) const;
	/// A new texture of side by side texels for a painted skin. None if bgfx has no more textures.
	[[nodiscard]] static std::unique_ptr<Texture2D> MakeCreatureSkinTexture(uint16_t side);
	/// The hand's skins as blended for its player's alignment (see components::HandMorph), taken up when they change
	void UploadHandSkins() const;
	/// Every animal's bones as posed this frame, in one texture, so that all the animals of a model, a flock's birds, are
	/// drawn at once, each instance finding its own bones by its place among them. A model some of whose animals fade is
	/// drawn an animal at a time as before. The bones of every creature drawn this frame follow them. Thus a creature's
	/// draws upload no bones, and every creature in view is drawn on every backend.
	void UploadPosedBones(const DrawSceneDesc& drawDesc) const;
	/// What the hand's base mesh is pulled towards for its player's alignment, none while it shows the base
	[[nodiscard]] std::optional<L3DMeshSubmitDesc::MorphTargets> HandMorphTargets() const;

	std::unique_ptr<ShaderManager> _shaderManager;
	std::unique_ptr<BgfxCallback> _bgfxCallback;
	/// The thread that draws the frames of bgfx, when the game owns it. It reads the callback, thus it stops first.
	std::unique_ptr<RenderThread> _renderThread;
	uint32_t _bgfxReset;
	/// Pictures of frames drawn aside, while the window has no buffers to read
	std::unique_ptr<OffscreenScreenshots> _offscreenShots;
	/// The soft glow of the whole screen under a good sky
	std::unique_ptr<ScreenGlowPass> _screenGlow;
	bool _bgfxDebug = false;
	bool _bgfxProfile = false;
	/// While the scene is drawn only to make the renderer's pipelines and targets: nothing that later frames use changes
	mutable bool _warmingUp {false};
	/// The steps of the frame filled the effects for the next draw of the scene
	mutable bool _effectsFilled {false};
	/// The drawn copy of the frame that the renderer draws, for the passes that do not get it with their description.
	/// The game keeps the copy for all of its frames.
	mutable const DrawnFrame* _drawnFrame {nullptr};
	/// EXPERIMENT (not for merge): a warm-up frame that draws the experiment's water as well
	mutable bool _warmingUpWater {false};
	/// The next frame holds a warm-up's draws, after which its views are set back
	mutable bool _warmUpInFrame {false};
	/// The colour that the main view clears the window to
	mutable uint32_t _mainClearColour {0x000000ff};
	/// One instance that a warm-up draws its creatures with: at no size, so that it covers no pixel
	mutable std::optional<DynamicVertexBufferHandle> _warmUpInstances;

	/// How a creature's variant meshes are read to blend its body
	std::unique_ptr<MorphStreamLayouts> _morphStreamLayouts;
	/// Where the trees' moving shadows cover the island, when they are asked for, laid out as its footprints are and made
	/// for the island's size
	mutable std::unique_ptr<FrameBuffer> _objectShadowFrameBuffer;
	/// Whether this frame's trees cast their moving shadows
	mutable bool _movingTreeShadows {false};
	/// The shadows baked into the land, as the game bakes them: the buildings', rocks' and other things', and the trees'
	/// and big forests' unless they are drawn moving
	mutable std::unique_ptr<LandShadowBake> _landShadowBake;
	mutable std::unique_ptr<LandFootprints> _landFootprints;
	/// Finds the times at which the game loses the pictures of the land's block textures. Each block then paints again
	/// all of its texture that keeps an old picture.
	land_texture_loss::Watch _landTextureLoss;
	/// The game lost the pictures of the land's block textures since the last fill that painted the land
	mutable bool _landTexturesLost {false};
	/// The slots of the video memory that the land's block textures take as the game draws the blocks
	mutable texture_slots::Pool _landTextureSlots;
	/// The blocks that lost their slots. Each one paints again at its next draw.
	mutable texture_slots::WaitingPaints _blocksToPaint;
	/// The land whose blocks hold the slots, and the count of its blocks
	mutable const LandIslandInterface* _slotLand {nullptr};
	mutable size_t _slotLandBlocks {0};
	/// The shared indices of the quads of the ground blobs and of the creatures' footprints, made at their first draw
	mutable std::unique_ptr<QuadIndices> _groundBlobQuads;
	mutable std::unique_ptr<QuadIndices> _footprintQuads;
	/// The shared indices of the segments of the particles' ribbons, made at their first draw
	mutable std::unique_ptr<QuadIndices> _ribbonQuads;
	/// The curtains of the influence circles in static buffers, made at the first draw of the border
	mutable std::unique_ptr<InfluenceCurtains> _influenceCurtains;
	/// Whether this frame's land takes the baked shadows
	mutable bool _landShadowsBaked {false};
	/// The land seen from above for the temple's map, and the visit to the temple it was drawn for
	mutable std::unique_ptr<FrameBuffer> _templeMapFrameBuffer;
	mutable std::optional<uint32_t> _templeMapVisit;
	/// The temple's map at half size, which the room shows at the low detail levels in place of the map
	mutable std::unique_ptr<FrameBuffer> _templeMapHalfFrameBuffer;
	mutable bool _templeMapHalved {false};
	/// What the land and the objects read the shadows by, GroundShadow::k_DataTexels texels a shadow (see
	/// ground_shadow.sh), then each land block's list of the shadows reaching it; grown by rows as needed
	mutable std::unique_ptr<Texture2D> _groundShadowData;
	mutable std::vector<glm::vec4> _groundShadowTexels;
	/// The shadows of the frame being drawn, of which the first fall on objects too
	mutable uint32_t _groundShadowCount {0};
	mutable uint32_t _groundShadowsOnObjects {0};
	/// Each land block's first entry in the lists, and how many shadows reach it, by the block's index
	mutable std::vector<glm::vec2> _groundShadowBlocks;
	/// The memory of the lists of the shadows that reach each block (see GroundShadow::ShadowsOfBlocks)
	mutable std::vector<glm::vec2> _groundShadowBlockPlaces;
	mutable std::vector<uint32_t> _groundShadowBlockFirsts;
	mutable std::vector<uint32_t> _groundShadowBlockShadows;
	/// The land's level of detail this frame, from the camera of the view: the lines across the ground, and how each
	/// block is drawn and which of its sides are stitched to coarser neighbours, by the block's index. The land
	/// mirrored under the sea is drawn with the same. The draw list tests the triangles of the blocks with the same
	/// classification (see LandDetailSystemInterface).
	struct LandDetailFrame
	{
		land_detail::FrameDetail detail;
		/// The indices of the blocks at x - 1, z - 1, z + 1 and x + 1, -1 where there is none
		std::vector<glm::vec4> neighbours;
		/// Whether a part of the box over the block can be seen from the view's camera. Only those blocks are drawn,
		/// on the land and mirrored under the sea.
		std::vector<bool> inView;
		/// The texels of the corner texture (see GetLandCorners), two 16-bit values each
		std::vector<uint16_t> corners;
		/// For each block, the values from which its texels in corners came. A block with the same values keeps them.
		std::vector<std::optional<land_detail::BlockCornerInputs>> cornersFrom;
	};
	mutable LandDetailFrame _landDetail;
	mutable std::unique_ptr<Texture2D> _landCorners;
	/// A counted part of a shadow's bodies: a submesh, its first point and whether it covers only every second row of
	/// samples
	struct GroundShadowPart
	{
		const L3DSubMesh* subMesh;
		uint32_t first;
		bool secondRowsOnly;
	};
	/// The memory for the bodies of one shadow: their points in the world, their counted parts, their points on the grid
	/// of samples and the samples that they cover. Each shadow starts it again. Each lane of the workers has its own,
	/// and keeps it from frame to frame, thus a frame does not allocate it again.
	struct GroundShadowScratch
	{
		std::vector<GroundShadow::Point> points;
		std::vector<GroundShadowPart> parts;
		std::vector<glm::vec2> flattened;
		std::vector<glm::vec2> samples;
		GroundShadow::Coverage coverage;
		/// The bones of the body being added, in the world
		std::vector<glm::mat4> bones;
	};
	mutable std::vector<GroundShadowScratch> _groundShadowScratch;
	/// A shadow that the workers made for a caster: where it lies, if anywhere, its texture's levels and, when its levels
	/// are complete, its data as the land and the objects read it
	struct GroundShadowMade
	{
		std::optional<GroundShadow::Footprint> footprint;
		std::array<uint8_t, GroundShadow::k_Texels * GroundShadow::k_Texels> levels;
		std::array<glm::vec4, GroundShadow::k_DataTexels> data;
		bool dataMade {false};
	};
	mutable std::vector<GroundShadowMade> _groundShadowMade;
	/// A shadow to cast: its bodies, where it stands, where it is cast from and laid, its opacity and whether it falls on
	/// objects too
	struct GroundShadowCaster
	{
		std::array<GroundShadowBody, 2> bodies;
		uint8_t bodyCount;
		glm::vec3 standsAt;
		GroundShadow::Cast cast;
		uint8_t alpha;
		bool onObjects;
		/// The thing that the physics moves, whose shadow stays as it is while the thing is under the sea
		entt::entity kept {entt::null};
	};
	/// The casters of the shadows that the workers make for this frame, the things under the sea, and the blends of
	/// the bodies that the casters point to
	mutable std::vector<GroundShadowCaster> _groundShadowCasters;
	mutable std::vector<entt::entity> _groundShadowUnderSea;
	mutable std::vector<L3DMeshSubmitDesc::MorphTargets> _groundShadowMorphs;
	/// The copies of the poses that the casters of the moving shadows point to (see StartGroundShadows)
	mutable std::vector<std::vector<glm::mat4>> _groundShadowPoses;
	/// The land blocks of this frame as the moving shadows see them (see GroundShadow::NearBlockShows)
	mutable GroundShadow::BlockSights _groundShadowSights {};
	/// The workers make the shadows of this frame, and DrawGroundShadowPass did not take them yet
	mutable bool _groundShadowsStarted {false};
	/// The threads that make the shadows of a frame side by side, and that encode draws with the game's thread
	std::unique_ptr<WorkerPool> _workers;
	/// The thread that encodes the scene while the game's thread prepares the next frame (see DrawSceneBeside). The
	/// renderer makes it the first time that it uses it.
	std::unique_ptr<SideThread> _encodeThread;
	/// Waits until the encode on the encode thread ends, with no other change. The frame call that follows gives the
	/// resource commands of the game's thread to the frame again.
	void JoinEncodeThread() noexcept;
	/// The game's end of the frame of the encode (see DrawSceneBeside)
	std::function<void()> _finishFrame;
	/// An encode started on the encode thread, and the game's thread did not wait for its end
	bool _encodeRuns {false};
	/// The game's thread keeps its resource commands for the next frame, until FinishDrawBeside
	bool _drawsBeside {false};
	/// The submit order of the game thread's encoder in this frame. Each run of draws on many threads takes the orders
	/// after it, and the game thread's encoder goes on after those.
	mutable uint32_t _submitOrder {0};
	/// The turns of the draws of the land's draw in the pass that draws now
	mutable listed_draw_order::Turns _listedTurns;
	mutable uint32_t _templeColumnsTurn {0};
	mutable uint32_t _waterRingsTurn {0};
	mutable uint32_t _ghostsTurn {0};
	mutable uint32_t _afterListTurn {0};
	/// The turn of each command of the particles of the listed objects in the pass that draws now
	mutable std::vector<uint32_t> _particleTurns;
	/// The shadows of the things that the physics moves, as the last frame made them: their data for the land, and
	/// where they lie. A thing under the sea keeps its shadow from when it went under.
	struct KeptGroundShadow
	{
		std::vector<glm::vec4> texels;
		GroundShadow::Footprint footprint;
	};
	mutable std::unordered_map<entt::entity, KeptGroundShadow> _keptGroundShadows;
	/// The thing that the hand held on the frame before, and where that frame drew it, for the hand's shadow on the lead
	/// of a throw (see graphics::throw_lead_shadow::HandShadowModel)
	mutable std::optional<std::pair<entt::entity, glm::mat4>> _handHeldDrawnBefore;
	/// The caps over the broken buildings' cut walls, by primitive and cut height; made afresh when a cut moves
	mutable std::map<std::pair<const void*, float>, Cap> _caps;
	/// The caps of the models that follow the land, made again each frame
	mutable std::map<std::tuple<const void*, float, float, float, float>, Cap> _landCaps;
	/// The land's light this frame, and the 256 by 1 texture the terrain reads it from
	mutable std::unique_ptr<LandLightTable> _landLightTable;
	/// The sea's ripple, moving on with the frames the sea's rows are drawn in while the game's time goes on
	mutable sea_rows::Ripple _seaRipple;
	/// How far the sea's texture drifted with the ambient wind, moving on with the frames the sea is drawn in
	mutable sea_rows::Drift _seaDrift;
	/// The water surface of the lakes above the sea (see lake_surface), and the digest of the lakes that it is made from
	mutable std::unique_ptr<Mesh> _lakeMesh;
	/// The uniforms that SetSeaUniforms gave to the sea this frame: params, rows, mode, colour, camera and drift
	mutable std::array<glm::vec4, 6> _seaUniforms {};
	mutable uint64_t _lakeMeshDigest {0};
	/// The copy of the land's heights that the lakes' mesh is made from (see LandHeights::Copies)
	mutable uint64_t _lakeMeshHeights {0};
	/// Whether the fill of the frame made the lakes' mesh ready, and the frame draws the lakes
	mutable bool _lakesReady {false};
	/// The water of each level of the lakes, in the order of the mesh's triangles
	mutable std::vector<lake_mirrors::Level> _lakeLevels;
	/// The mirrors of this frame, and the level and rectangle of each slot's mirror
	mutable std::vector<lake_mirrors::Pass> _lakePasses;
	mutable std::array<float, k_LakeMirrorSlots> _lakeMirrorLevels {};
	mutable std::array<lake_mirrors::PixelRect, k_LakeMirrorSlots> _lakeMirrorRects {};
	/// The slot of the mirror of each level this frame, or k_LakeMirrorSlots when the level has none
	mutable std::vector<uint8_t> _lakeSlotOfLevel;
	/// The blocks of the land in view of each slot's mirror
	mutable std::array<std::vector<uint8_t>, k_LakeMirrorSlots> _lakeBlocksInView;
	/// The layers of the target of the lakes' mirrors, each the size of the sea's reflection. The mirrors whose
	/// rectangles do not overlap share a layer.
	mutable std::vector<std::unique_ptr<FrameBuffer>> _lakeLayers;
	/// The question to the drawing of each level's water: whether any of it showed. And whether none of it showed in the
	/// last answer.
	mutable std::vector<bgfx::OcclusionQueryHandle> _lakeQueries;
	mutable std::vector<uint8_t> _lakeHidden;
	/// The frames that drew the lakes' mirrors, for the mirrors that draw every second frame
	mutable uint32_t _lakeMirrorFrames {0};
	/// The sky of the sea's reflection with no land, which a level of the lakes with no mirror shows. The sea mirrors the
	/// land at the sea's level, which is wrong at the level of a lake. The sky has no height, so it is right at all levels.
	mutable std::optional<TextureHandle> _lakeSky;
	mutable glm::u16vec2 _lakeSkySize {0};
	/// Whether this frame copied the sky into _lakeSky
	mutable bool _lakeSkyCopied {false};
	/// The land's luminosity of this frame and of the frame before, a copy of the shaded land (see land_shade) sized to
	/// the land's. Each frame changes the other one and keeps the rows it changed: the next frame changes those too.
	mutable std::array<std::unique_ptr<Texture2D>, 2> _landLuminosity;
	mutable size_t _landLuminosityNow {0};
	mutable glm::u16vec2 _landLuminosityRowsBefore {0};
	/// The land's luminosity of the frame before
	[[nodiscard]] const Texture2D& GetLandLuminosityBefore() const;
	/// The land cells' colours this frame, sized to the land's
	mutable std::unique_ptr<FrameBuffer> _landColourFrameBuffer;
	/// The sky's dome for each alignment, one above the other, kept from frame to frame
	mutable std::unique_ptr<FrameBuffer> _skyDomeFrameBuffer;
	/// The rows of each alignment's dome in the frame buffer above
	mutable uint16_t _skyDomeRows {sky_dome::k_Rows};
	/// The frame buffer above keeps the larger pictures of the debug menu's sky pack
	mutable bool _skyDomeFromPack {false};
	/// The blue noise that the sky of the pack adds before the screen cuts its colours to 8 bits. The renderer makes it
	/// when it first draws the sky of the pack.
	mutable std::unique_ptr<Texture2D> _skyDither;
	/// The dome's picture is gone because the renderer made the graphics device again, thus the next draw of the dome
	/// draws all of it again
	mutable bool _skyDomeLost {false};
	/// The sky type of each row in the dome's frame buffer, to blend the rows again when the picture is gone
	mutable sky_dome::Picture _skyDomePicture;
	/// Finds each new restore of the graphics device
	device_restore::Watch _deviceRestores;
	/// Finds a recovery from lost devices that does not succeed (web build only)
	device_restore::RecoveryWatch _deviceRecovery;
	/// The renderer that the graphics library started with
	bgfx::RendererType::Enum _rendererType {bgfx::getRendererType()};
	bool _deviceRecoveryFailed {false};
	/// The glow lightning stamps on the land, made the first time it is drawn
	mutable std::optional<TextureHandle> _lightningGlowTexture;
	/// How strongly the sun glares, 0 to 255, easing towards how much of the sun shows
	mutable float _sunGlare {0.0f};
	/// The question asked of each glare sample's pixel as the scene is drawn: whether anything nearer than the depth that
	/// hides it is there. Made the first time it is asked.
	mutable std::array<bgfx::OcclusionQueryHandle, 5> _glareQueries {
	    {BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE, BGFX_INVALID_HANDLE}};
	mutable std::optional<TextureHandle> _landLightTexture;
	/// The mesh uniforms of each program that has drawn a mesh; the programs live as long as the renderer
	mutable std::unordered_map<const ShaderProgram*, MeshUniforms> _meshUniforms;
	/// The snow's textures, looked up once a frame, null until they are loaded
	mutable const Texture2D* _snowTexture {nullptr};
	mutable const Texture2D* _snowAlphaTexture {nullptr};
	/// How deep the snow lies over the island, refreshed when it changes
	mutable std::unique_ptr<Texture2D> _snowDepth;
	mutable std::optional<uint32_t> _snowRevision;
	/// The texture of the depths of the snow that the fill refreshed for the draw, none without snow
	mutable const Texture2D* _snowDepthShown {nullptr};
	/// The copy of the depths of the snow that the fill made for the draw, at the revision of the snow
	mutable std::vector<float> _snowDepthsShown;
	mutable std::optional<uint32_t> _snowDepthsRevision;
	/// The blocks (by snow_cover::BlockIndex) whose snow the snow asked to paint again, which the fill took for the draw
	mutable std::bitset<snow_cover::k_Blocks> _snowPaintRequests;
	/// The game had snow when the fill took the requests and the depths of the snow
	mutable bool _snowShown {false};
	/// The snow that each land block's texture shows, as it lay when the texture was last painted, and its texture
	mutable snow_cover::PaintedBlocks _paintedSnow;
	mutable std::unique_ptr<Texture2D> _paintedSnowTexture;
	/// The blocks (by snow_cover::BlockIndex) that wait for a paint for a change of the snow, and the places of the blocks
	/// that PaintLandSnow painted for it since the coarse textures last caught up
	mutable std::bitset<snow_cover::k_Blocks> _snowRepaints;
	mutable std::vector<glm::ivec2> _snowPaintedBlocks;
	/// The edges of the blocks' coarse textures, which a pass on the GPU makes again at each frame with paints, and the
	/// coarse textures that the paints made
	struct CoarseEdges
	{
		/// The views that the passes of a frame draw in
		static constexpr std::array<RenderPass, 2> k_Views {RenderPass::LandCoarseEdges0, RenderPass::LandCoarseEdges1};
		/// The views that write the coarse textures after the pass of the edges with the same index
		static constexpr std::array<RenderPass, 2> k_TextureViews {RenderPass::LandCoarseTextures0,
		                                                           RenderPass::LandCoarseTextures1};
		/// Two textures of the edges: each pass reads the edges from one and writes them to the other
		std::array<std::unique_ptr<FrameBuffer>, 2> targets;
		/// The texture that keeps the edges now
		size_t current {0};
		/// The paints of each pass of a frame (see coarse_edges::FramePaintTexels)
		std::array<std::unique_ptr<Texture2D>, k_Views.size()> paints;
		/// The passes of this frame
		size_t passes {0};
		/// The blocks' coarse textures as their last paints made them (see coarse_edges::CoarseTexel)
		std::unique_ptr<FrameBuffer> textures;
		/// The places whose blocks got a paint
		std::bitset<coarse_edges::k_Blocks> painted;
		/// The places whose blocks have only the paint of the load (see coarse_edges::CountsAsPainted)
		std::bitset<coarse_edges::k_Blocks> loadPaintOnly;
		/// The next paint is the paint of the load
		bool loadPaint {false};
		/// The blocks, by their index, with a request for a paint. A block that got a paint before waits until the land
		/// draws it with its own texture.
		std::vector<bool> waiting;
		/// The coarse samples along a side of a block when the edges were made
		int32_t samples {0};
		/// The edges are lost (no land yet, or a restore of the graphics device) and every block paints again
		bool lost {true};
		/// The count of changes to the casters of the baked shadows at the last paint (see
		/// LandShadowBake::GetCastersChanges)
		uint32_t bakeCastersChanges {0};
		/// The land's requests for paints that the fill took and no paint took yet: a new land, and the painted blocks
		/// in the order of their paints (see LandIslandInterface::TakeCoarseRepaints)
		bool repaintNewLand {false};
		std::vector<size_t> repaintBlocks;
	};
	mutable CoarseEdges _coarseEdges;
	/// u_haze and u_hazeColour of the frame's distance haze, off until the land's light is built
	mutable std::array<glm::vec4, 2> _haze {};
	/// EXPERIMENT (not for merge): the view under the sea, its target, sea bed and motes, made when it first shows
	mutable std::unique_ptr<UnderwaterView> _underwater;
	/// EXPERIMENT (not for merge): the water's field of small waves and the splashes' mesh, made when they first show
	mutable std::unique_ptr<UnderwaterWakeField> _wakeField;
	/// EXPERIMENT (not for merge): the rivers' flow map and the squares of the taps and the drifters
	mutable std::unique_ptr<UnderwaterStreamView> _streamView;
	/// EXPERIMENT (not for merge): the underwater uniforms of this frame, while the view is under the sea
	mutable std::optional<UnderwaterUniforms> _underwaterFrame;
	/// EXPERIMENT (not for merge): the volumetric clouds' textures, targets and weather, made when they first show
	mutable std::unique_ptr<VolumetricCloudsView> _clouds;
	/// EXPERIMENT (not for merge): the clouds' uniforms of this frame, while the volumetric clouds show
	mutable std::optional<volumetric_clouds::CloudUniforms> _cloudsFrame;
	/// EXPERIMENT (not for merge): the shadows' maps and targets, made when they first show
	mutable std::unique_ptr<SunShadowView> _sunShadows;
	/// EXPERIMENT (not for merge): the shadows of this frame, while they show
	struct SunShadowFrame
	{
		sun_shadows::ShadowClock::Frame clock;
		glm::vec3 light;
		glm::vec3 focus;
		/// How dark a full shadow of a thing makes the scene, 0 to 1
		float darkness;
	};
	mutable std::optional<SunShadowFrame> _shadowsFrame;
	/// EXPERIMENT (not for merge): whether the blend of the maps of the sun's visibility has been drawn once
	mutable bool _sunVisibilityReady {false};
	/// EXPERIMENT (not for merge): the fog's grids and its state, made when it first shows
	mutable std::unique_ptr<VolumetricFogView> _fog;
	/// EXPERIMENT (not for merge): the fog's uniforms of this frame, while the fog shows
	mutable std::optional<volumetric_fog::FogUniforms> _fogFrame;
	/// EXPERIMENT (not for merge): the air's textures and the light probes, made when they first show
	mutable std::unique_ptr<AtmosphereView> _atmosphere;
	mutable std::unique_ptr<LightProbesView> _lightProbes;
	/// EXPERIMENT (not for merge): the air's light of this frame, while the experiment shows
	mutable std::optional<AtmosphereFrame> _atmosphereFrame;
	/// EXPERIMENT (not for merge): whether the scene's views are bound to the underwater target
	mutable bool _underwaterBound {false};
	/// The colours the sky's dome is drawn in this frame
	mutable sky_dome::Tint _skyTint;
	/// The strength of the good sky's glow over the screen this frame, of 255: 0 for no glow
	mutable uint8_t _screenGlowStrength {0};
	/// icons.raw with iconsa.raw's alpha, which the creature's room's belts and medals are drawn with, once loaded
	mutable std::optional<TextureHandle> _iconsTexture;
	mutable bool _iconsLoaded {false};
	/// A creature's skins as painted (see components::CreatureSkin), one texture each
	struct CreatureSkins
	{
		/// The painting the textures hold, none before the first upload
		std::optional<painted_skin::Stamp> stamp;
		std::vector<std::unique_ptr<Texture2D>> textures;
		/// The painting that each texture holds, none when the texture holds no skin yet
		std::vector<std::optional<painted_skin::Stamp>> textureStamps;
		/// The painted skins the body is drawn with in place of its base mesh's, by skin id
		std::vector<std::pair<uint32_t, const Texture2D*>> drawn;
	};
	mutable std::unordered_map<entt::entity, CreatureSkins> _creatureSkins;
	/// Takes up the skins of the things of a registry where they have been painted again, before their bodies are drawn
	/// with them; drops those of things that are no longer in the registry
	void UploadCreatureSkins(const ecs::Registry& entities, std::unordered_map<entt::entity, CreatureSkins>& skins) const;
	/// The painted skins of the copies of creatures in the temple's rooms, as the copy in the creature room has
	mutable std::unordered_map<entt::entity, CreatureSkins> _roomCreatureSkins;
	/// The painted skins of the things of the drawn registry, as the creature of the tattoo menu has
	mutable std::unordered_map<entt::entity, CreatureSkins> _drawnCreatureSkins;
	/// Textures for painted skins that no creature uses now. The game makes them behind the loading screen, so that the
	/// first frame of a creature does not make them.
	mutable std::vector<std::unique_ptr<Texture2D>> _spareCreatureSkins;
	/// The animals of a model drawn at once this frame: where their bones start in the texture, how many each has, and
	/// whether they take the brightest of the land's light, are white, or take the land's light where each stands
	struct AnimalBoneGroup
	{
		uint32_t firstMatrix {0};
		uint32_t bones {0};
		bool brightestLand {true};
		bool landWhereItStands {false};
	};
	mutable std::unordered_map<entt::id_type, AnimalBoneGroup> _animalBoneGroups;
	/// The bones' matrices, four texels each, a row of the texture after another
	mutable std::vector<glm::mat4> _posedBones;
	mutable std::unique_ptr<Texture2D> _posedBoneTexture;
	/// Whether running out of textures for the creatures' skins has been logged
	mutable bool _warnedOutOfSkins {false};
	/// The hand's skins as blended for its player's alignment, one texture each, and the blending they hold
	mutable std::vector<std::unique_ptr<Texture2D>> _handSkinTextures;
	mutable std::vector<std::pair<uint32_t, const Texture2D*>> _handSkins;
	mutable std::optional<painted_skin::Stamp> _handSkinStamp;
	/// The creatures that the fill of this frame selects: all of them, or the nearest the camera when there are more than
	/// the backend can upload the bones of. The fill then gives them to the drawn copy.
	using DrawnCreature = DrawnCreatures::Creature;
	mutable std::vector<DrawnCreature> _drawnCreatures;
	/// The hair copies of the creatures of an earlier frame. The next copies use their memory again.
	mutable std::vector<ecs::components::CreatureHair> _spareCreatureHairs;
	/// A usual hair draw of the frame: the place of its creature, the camera that draws it and how much of the land's
	/// light it takes. A hair with colours of its own does not use the place.
	struct HairLightSource
	{
		glm::vec3 origin {0.0f};
		glm::mat4 view {1.0f};
		float landLightScale {1.0f};
		std::optional<creature_hair_light::Colours> own;
		/// The row of the target that keeps the colours that the world gave the body in the last frame that drew the
		/// land. A hair with this row does not use the place.
		std::optional<uint16_t> worldRow;
	};
	/// The usual hair draws of this frame in the game's order, and how the hair of each body with the environment map
	/// takes its colours
	mutable std::vector<std::optional<HairLightSource>> _hairLightSources;
	mutable std::unordered_map<entt::entity, creature_hair_light::Look> _environmentHairLooks;
	mutable std::optional<size_t> _hairLightLast;
	/// What the last frame kept for this frame, and the target that keeps the colours on the GPU: the light in the first
	/// texel and the added colour in the second
	mutable creature_hair_light::Carried _hairLightCarried {creature_hair_light::k_Start};
	mutable std::unique_ptr<FrameBuffer> _hairLightKept;
	/// The hair that gave the kept colours, to keep them again after a restore of the graphics device
	mutable std::optional<HairLightSource> _hairLightKeptSource;
	/// The colours that the world gave the bodies of the players' creatures in the last frame that drew the land. A
	/// frame that does not draw the land, as in the temple, does not change them. A body that is not here has a white
	/// light and no added colour.
	struct WorldBodyColours
	{
		/// The row of each body in the target, which keeps the light in the first texel and the added colour in the
		/// second
		std::unordered_map<entt::entity, uint16_t> rows;
		/// The place and the camera of each row, and the haze of that frame, to write the rows again after a restore of
		/// the graphics device
		std::vector<HairLightSource> sources;
		std::array<glm::vec4, 2> haze {};
		bool landLit {false};
	};
	mutable WorldBodyColours _worldBodyColours;
	mutable std::unique_ptr<FrameBuffer> _worldBodyColoursKept;
	/// The creatures that the interface asked to show, which the next frame of the scene draws, and the instances that
	/// place them
	mutable std::optional<interface_creatures::Request> _interfaceCreatures;
	mutable std::optional<DynamicVertexBufferHandle> _interfaceCreatureInstances;
	mutable std::optional<interface_creatures::MenuCreature> _menuCreature;
	mutable std::optional<DynamicVertexBufferHandle> _menuCreatureInstance;
	mutable std::optional<DynamicVertexBufferHandle> _filmCreatureInstance;
	void SelectDrawnCreatures(const DrawSceneDesc& drawDesc) const;
	/// Where the bones start in the texture of the posed bones, when they are the bones of a creature drawn this frame
	[[nodiscard]] std::optional<uint32_t> FirstBoneOf(std::span<const glm::mat4> bones) const;
	/// Copies what the creatures' pass reads of the creatures, of the interface's creatures and of the tattoo editor's
	/// creature into the drawn copy. Call it after the upload of the posed bones.
	void CollectDrawnCreatures(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const;
	/// Copies the creatures that the interface asked to show into the drawn copy
	void CollectInterfaceCreatures(DrawnCreatures& creatures, const DrawSceneDesc& drawDesc) const;
	/// Copies the creature that the tattoo editor asked to show into the drawn copy
	void CollectMenuCreature(DrawnCreatures& creatures) const;
	/// The meshes that blend the body of a species to a shape, with no skins
	[[nodiscard]] static DrawnCreatures::Shape ShapeOf(CreatureType species, const creature_morph::Morph& morph);
	/// Copies the sprites that the frame shows into the drawn copy
	void CollectSprites(DrawnFrame& frame, const DrawSceneDesc& drawDesc) const;
	/// Sampled by the primitives without a skin, as Direct3D's texture stages read white with no texture set
	std::optional<TextureHandle> _whiteTexture;
	/// The lowest and the highest corners of the land, which every draw of a frame reads with the same value. It goes
	/// to the GPU one time for each frame, not with each draw.
	std::optional<UniformHandle> _islandExtentUniform;
	/// Gives the GPU the values that every draw of the frame reads with the same value
	void SetFrameUniforms() const noexcept;
	/// A texel that the renderer reads back to make a frame wait for the GPU; none if the backend cannot read textures
	std::optional<TextureHandle> _readBackTexture;
	/// Where the read-back texel goes
	std::array<uint8_t, 4> _readBackTexel {};
	/// u_modelLight: where the game's model light is this frame, and its ambient
	mutable glm::vec4 _modelLight {0.0f};
	/// What the land's light is scaled by for the trees this frame, of 1, once a frame has worked it out
	mutable float _treeBrightness {1.0f};
	mutable bool _treeBrightnessMade {false};
	/// The land's light of the frame before. The sea mirrors a held thing in it, as the draw of the thing in the hand
	/// took it on that frame.
	struct LightOfFrameBefore
	{
		/// Copies of the land light table and the land cells' colours of the frame before
		std::optional<TextureHandle> landLight;
		std::optional<TextureHandle> colour;
		glm::u16vec2 colourSize {0};
		/// The colours were copied at the start of this frame
		bool texturesKept {false};
		hand_reflection::FrameBefore<std::array<glm::vec4, 2>> haze;
		hand_reflection::FrameBefore<float> treeBrightness;
	};
	mutable LightOfFrameBefore _before;
	/// At the start of a frame, before the frame makes its own land light, keeps the land's light of the frame that ended
	void KeepLightOfFrameBefore() const;
	void ReleaseLightOfFrameBefore() const;
	/// u_modelLight: the game's model light this frame
	[[nodiscard]] glm::vec4 GetModelLight() const;
	/// Copies what the passes read of the drawn hand: the colour that the flash of a known gesture adds to it, and the
	/// place of its glow on the water
	void CollectHands(DrawnFrame& frame) const;
	/// Rebuilds the land's light for this frame from the palette; the texture of it
	TextureHandle UpdateLandLight(const DrawnFrame& frame) const;
	/// Works out the land's level of detail for this frame from the view's camera (see land_detail)
	void UpdateLandDetail(const DrawSceneDesc& drawDesc) const;
	/// The blocks in view take the slots of the video memory for their textures. Gives the blocks that paint again now
	/// because they lost their slots. `allLost` gives that the game lost the pictures of all the blocks.
	[[nodiscard]] std::vector<glm::ivec2> TakeLandBlockSlots(const DrawSceneDesc& drawDesc, std::chrono::milliseconds now,
	                                                         bool allLost) const;
	/// The blocks' corners as they are drawn this frame (see land_detail::k_CornerTextureSide): the altitude of each
	/// corner of a block that morphs, and how opaque the coarse texture is at each corner of a block that cross-fades.
	/// The texture is made, with no corners, the first time it is needed.
	[[nodiscard]] const Texture2D& GetLandCorners() const;
	/// The land's light, or a texture to bind in its place before it is first built
	[[nodiscard]] TextureHandle GetLandLightTexture() const;
	std::unique_ptr<Mesh> _plane;
	/// The light maps and shadows that the particles drew in the frame before: the game stamps them on the land at the
	/// start of the next frame
	mutable std::vector<particles::draw::LightStamp> _landStamps;
	/// The order of the particles of the pass being drawn, kept for their room
	mutable std::vector<particles::draw::Command> _particleCommands;
	mutable std::vector<uint32_t> _particleSpriteOrder;
	/// The camera the gestures' hints picture their seeds through, made the first time a hint pictures one
	mutable std::unique_ptr<Camera> _hintCamera;
	/// The order of what the effect over a seed of the gestures' hints draws
	mutable std::vector<particles::draw::Command> _hintParticleCommands;
	mutable std::vector<uint32_t> _hintParticleSpriteOrder;
	/// The order of the symbols of belief of one village centre in the pass being drawn
	mutable std::vector<particles::draw::Command> _townBeliefCommands;
	mutable std::vector<uint32_t> _townBeliefSpriteOrder;
	/// What one pass draws of the layout of the symbols for a centre: its commands, and its sprites in the sprite order
	struct TownBeliefSymbolDraw
	{
		/// The symbols of the centre are in the layout
		bool laid {false};
		uint32_t firstCommand {0};
		uint32_t commandCount {0};
		uint32_t firstSprite {0};
		uint32_t spriteCount {0};
		uint32_t run {0};
	};
	mutable std::vector<TownBeliefSymbolDraw> _townBeliefSymbolDraws;
	/// The village centres of the pass, in the order of their columns, and their abodes, kept for their memory
	/// The commands of the symbols of the pass. Each counts from the start of the sprite order of the pass.
	mutable std::vector<particles::draw::Command> _townBeliefSymbolCommands;
	/// The places of the sprites of the symbols of the pass in the layout, in the order drawn
	mutable std::vector<uint32_t> _townBeliefSymbolSprites;
	/// Where the sprites of a command of a particle frame are: in the buffer of the symbol sprites or of the full
	/// sprites, from this first instance
	struct ParticleSpritePlace
	{
		bool symbol {false};
		uint32_t first {0};
	};
	/// The place of the sprites of each command of the particle frame that the pass draws. It keeps its memory.
	mutable std::vector<ParticleSpritePlace> _particleSpritePlaces;
	mutable particles::draw::SymbolOrderLists _townBeliefSymbolLists;
	/// The lists that the orders of the particles use, kept from frame to frame for their memory
	mutable particles::draw::OrderLists _townBeliefOrderLists;
	mutable particles::draw::OrderLists _particleOrderLists;
	mutable std::vector<particles::draw::Command> _particleBeforeLandCommands;
	mutable std::vector<uint32_t> _particleBeforeLandSprites;
	mutable std::vector<uint32_t> _learningBulbMeshes;
	/// What the falling spell's film draws of the particles this frame, and their order
	mutable particles::draw::Frame _filmParticleFrame;
	mutable std::vector<particles::draw::Command> _filmParticleCommands;
	mutable std::vector<uint32_t> _filmSpriteOrder;
	/// The matrix of each glow of the film's copy, by the index of its shell in the film's frame
	mutable std::vector<std::optional<glm::mat4>> _filmGlowModels;
	/// The particle light maps' frames stamped so far, by light map and frame
	mutable std::unordered_map<uint64_t, std::unique_ptr<Texture2D>> _particleLightMaps;
	/// The glowing shells' bands made so far, by model and part; none for a part that has no triangles to glow
	mutable std::unordered_map<uint64_t, std::unique_ptr<VolumeGlowShell>> _glowShells;
};
} // namespace graphics
} // namespace openblack
