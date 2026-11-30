/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ParticleDrawFrame.h"

#include <cmath>
#include <cstdint>

#include <algorithm>
#include <bit>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include <entt/core/hashed_string.hpp>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>

#include "Common/ExactRemainder.h"
#include "Common/ModelInverseSquareRoot.h"
#include "Common/RadixSort.h"
#include "Common/X87Matrix.h"
#include "Graphics/ZSort.h"
#include "ParticleCreators.h"
#include "ParticleSurfaces.h"
#include "VolumeGlow.h"

using namespace openblack;
using namespace openblack::particles;
using namespace openblack::particles::draw;
using openblack::graphics::render_modes::Mode;

namespace
{
/// The low bytes of a sort key of Order, which hold the place where the thing comes
constexpr size_t k_KeyPlaceBytes = sizeof(uint32_t);
/// The bit of an entry of the sort of Order that holds a whole group, not one thing. The other bits hold the index.
constexpr uint32_t k_WholeGroup = 1u << 31u;

/// A player's glows run through 32 frames of the sprite sheet backwards, one a little faster than the other, and the
/// second turns, each by so much a millisecond
constexpr float k_GlowFrames = 32.0f;
constexpr std::array<float, 2> k_GlowFrameRates {0.02f, 0.023f};
constexpr float k_GlowSpinRate = 0.002f;
constexpr float k_TwoPi = 2.0f * std::numbers::pi_v<float>;
/// The glows are this much bigger than the symbol, and this faint of its alpha, out of 256
constexpr float k_GlowScale = 1.5f;
constexpr uint32_t k_GlowAlpha = 100;
/// The glows' sheet and the players' symbols, four to a row
constexpr std::string_view k_GlowTexture = "S_SpriteSheet3";
constexpr std::string_view k_SymbolTexture = "PlayersSymbols";
constexpr int k_GlowCellsPerRow = 8;
/// A mist's animation counts so many a millisecond up to 900, then starts again
constexpr float k_MistCountRate = 0.255f;
constexpr int k_MistCountWrap = 900;
/// A light map lies this far across the land from its atom
constexpr glm::vec3 k_LightMapOffset {10.0f, 0.0f, 10.0f};
constexpr float k_MillisecondsPerSecond = 1000.0f;
constexpr float k_ByteMax = 255.0f;
/// A model's shape comes from its axes only when they are this long
constexpr float k_MinimumAxis = 1e-4f;

/// The game's float for 1 / 255, which a stamp's alpha is multiplied by
constexpr float k_InverseByte = std::bit_cast<float>(0x3B808081u);

uint32_t Abgr(const std::array<uint8_t, 3>& rgb, float alpha)
{
	const auto a = static_cast<uint32_t>(std::clamp(alpha, 0.0f, k_ByteMax));
	return (a << 24u) | (static_cast<uint32_t>(rgb[2]) << 16u) | (static_cast<uint32_t>(rgb[1]) << 8u) | rgb[0];
}

/// A glow's frame at an age: it starts at the first and runs backwards
int GlowCell(float milliseconds, float rate)
{
	const float run = exact_remainder::Fmod(milliseconds * rate, k_GlowFrames);
	const float phase = run > 0.0f ? k_GlowFrames - run : 0.0f;
	return static_cast<int>(phase);
}

/// Sprites added to what is behind without writing depth give the same picture in any order
bool Commutes(const Frame& frame, const Item& item)
{
	if (item.kind != ItemKind::Sprite)
	{
		return false;
	}
	const auto& mode = graphics::render_modes::Desc(frame.materials[frame.spriteMaterials[item.index]].mode);
	return mode.blend == graphics::render_modes::Blend::Additive && !mode.zWrite;
}

/// The lists that GatherCommutingRuns uses, made one time for all the runs of a frame's order. They use the memory of
/// the caller's lists.
struct Gathering
{
	Gathering(const Frame& frame, draw::OrderLists& lists)
	    : frame(frame)
	    , commutes(lists.commutes)
	    , order(lists.order)
	    , counts(lists.counts)
	    , ranked(lists.ranked)
	{
		// Whether each item commutes, found one time for each item
		commutes.clear();
		commutes.reserve(frame.items.size());
		std::ranges::transform(frame.items, std::back_inserter(commutes),
		                       [&frame](const Item& item) { return static_cast<uint8_t>(Commutes(frame, item) ? 1 : 0); });
	}

	const Frame& frame;
	std::vector<uint8_t>& commutes;
	std::vector<uint32_t>& order;
	std::vector<uint32_t>& counts;
	std::vector<std::pair<uint32_t, uint32_t>>& ranked;
};

/// Each run of items that commute is gathered by material, keeping their order otherwise, so that it takes a draw for
/// each material rather than one each time the material changes
void GatherCommutingRuns(Gathering& gathering, std::vector<uint32_t>& items)
{
	// NOLINTNEXTLINE(clang-analyzer-core.uninitialized.Assign): the constructor sets the reference
	const auto& frame = gathering.frame;
	const auto commutes = [&gathering](uint32_t index) { return gathering.commutes[index] != 0; };
	const auto materialOf = [&frame](uint32_t index) { return frame.spriteMaterials[frame.items[index].index]; };
	auto first = items.begin();
	while (first != items.end())
	{
		if (!commutes(*first))
		{
			++first;
			continue;
		}
		const auto last = std::find_if_not(first, items.end(), commutes);
		// By the material each first comes in, so the run starts with the material it started with. Each item gets the
		// place of its material in that order one time. Then each item goes after the items of the places before its own
		// place, and after the items of its own place that came before it.
		auto& order = gathering.order;
		auto& counts = gathering.counts;
		auto& ranked = gathering.ranked;
		order.clear();
		counts.clear();
		ranked.clear();
		for (auto it = first; it != last; ++it)
		{
			const auto material = materialOf(*it);
			auto place = std::ranges::find(order, material);
			if (place == order.end())
			{
				place = order.insert(order.end(), material);
				counts.push_back(0);
			}
			const auto rank = static_cast<uint32_t>(place - order.begin());
			++counts[rank];
			ranked.emplace_back(rank, *it);
		}
		uint32_t start = 0;
		for (auto& count : counts)
		{
			start += std::exchange(count, start);
		}
		for (const auto& [rank, item] : ranked)
		{
			first[counts[rank]++] = item;
		}
		first = last;
	}
}

sprites::SpriteInstance FacingSprite(const glm::vec3& position, float halfWidth, float angle, int cell, int cellsPerRow,
                                     const glm::vec4& colour)
{
	const auto uv = maths::SpriteCellUv(cell, cellsPerRow);
	return {
	    .positionHalfWidth = {position, halfWidth},
	    .shape = {halfWidth, angle, 0.0f, 0.0f},
	    .uv = {uv.corner, uv.size},
	    .colour = colour,
	    .flags = glm::vec4(0.0f),
	};
}

/// Adds one item of a group, as the frame builds it
class GroupBuilder
{
public:
	GroupBuilder(Frame& frame, const Sources& sources)
	    : _frame(frame)
	    , _sources(sources)
	{
	}

	/// Adds a sprite. It is sorted at its own place, or at `sortPoint` when it is one of a set that the game sorts as one
	/// thing.
	void Sprite(const sprites::SpriteInstance& instance, std::string_view texture, Mode mode,
	            std::optional<glm::vec3> sortPoint = std::nullopt)
	{
		const auto material = MaterialOf(texture, mode);
		if (!material.has_value())
		{
			return;
		}
		_frame.items.push_back({.kind = ItemKind::Sprite,
		                        .index = static_cast<uint32_t>(_frame.sprites.size()),
		                        .sortPoint = sortPoint.value_or(glm::vec3(instance.positionHalfWidth))});
		_frame.AddSprite(instance, *material);
	}

private:
	/// A material that the builder found, by the name of its texture and its mode
	struct Found
	{
		std::string_view texture;
		Mode mode;
		std::optional<uint32_t> material;
	};

	/// The material of a texture in a mode, none when the texture is not known. The builder keeps the last two that it
	/// found: the sprites of an atom often take turns between two materials.
	std::optional<uint32_t> MaterialOf(std::string_view texture, Mode mode)
	{
		for (const auto& found : _found)
		{
			if (found.has_value() && found->mode == mode && found->texture == texture)
			{
				return found->material;
			}
		}
		const auto ids = _sources.textures ? _sources.textures(texture) : std::nullopt;
		const auto material =
		    ids.has_value()
		        ? std::optional(_frame.MaterialIndex({.texture = ids->first, .alphaTexture = ids->second, .mode = mode}))
		        : std::nullopt;
		_found.at(_next) = Found {.texture = texture, .mode = mode, .material = material};
		_next = (_next + 1) % _found.size();
		return material;
	}

	Frame& _frame;
	const Sources& _sources;
	std::array<std::optional<Found>, 2> _found;
	size_t _next {0};
};

/// A colour as the shader takes it, from the lowest byte: red, green, blue, alpha
uint32_t AbgrOf(surface::Argb argb)
{
	return (argb & 0xFF00FF00u) | ((argb >> 16u) & 0xFFu) | ((argb & 0xFFu) << 16u);
}

/// A surface of revolution: the atom's own surface placed in the world by the atom's frame, laid over the land again
/// when asked, its colours tinted by the atom's, its texture slid on
void AddSurface(Frame& frame, const SurfaceCreator& creator, const Effect::DrawAtom& atom, const Sources& sources)
{
	const auto ids = sources.textures ? sources.textures(creator.texture) : std::nullopt;
	if (!ids.has_value() || atom.surface == nullptr || atom.surface->mesh.vertices.empty())
	{
		return;
	}
	const auto& mesh = atom.surface->mesh;
	glm::mat4 toWorld(atom.rotation);
	toWorld[0] *= atom.scale;
	toWorld[1] *= atom.scale * atom.stretch;
	toWorld[2] *= atom.scale;
	toWorld[3] = glm::vec4(atom.position, 1.0f);
	const auto land = [&sources](glm::vec3 point) {
		return sources.landHeight ? sources.landHeight({point.x, point.z}) : 0.0f;
	};
	const float landAtMiddle = creator.clampToLand ? land(atom.position) : 0.0f;
	// The atom's colour and its drawn alpha tint every point, unless it is plain white
	const auto alpha = static_cast<uint32_t>(std::clamp(atom.alpha, 0.0f, k_ByteMax));
	const surface::Argb tint =
	    (alpha << 24u) | (static_cast<uint32_t>(atom.rgb[0]) << 16u) | (static_cast<uint32_t>(atom.rgb[1]) << 8u) | atom.rgb[2];
	const auto uvOffset = SurfaceUvOffset(*atom.surface, creator, atom.fraction);
	const auto material =
	    frame.MaterialIndex({.texture = ids->first, .alphaTexture = ids->second, .mode = SurfaceMode(creator)});
	const auto firstVertex = static_cast<uint32_t>(frame.surfaceVertices.size());
	const bool lit = creator.lit && mesh.normals.size() == mesh.vertices.size();
	for (size_t i = 0; i < mesh.vertices.size(); ++i)
	{
		const auto& vertex = mesh.vertices[i];
		auto position = glm::vec3(toWorld * glm::vec4(vertex.position, 1.0f));
		if (creator.clampToLand)
		{
			position.y += land(position) - landAtMiddle;
		}
		const auto colour = tint != 0xFFFFFFFFu ? surface::Modulate(vertex.colour, tint) : vertex.colour;
		frame.surfaceVertices.push_back({
		    .position = position,
		    .uv = vertex.uv + uvOffset,
		    .abgr = AbgrOf(colour),
		    .specularAbgr = AbgrOf(vertex.specular),
		});
		frame.surfaceNormals.push_back(lit ? mesh.normals[i] : glm::vec3(0.0f));
	}
	const auto firstIndex = static_cast<uint32_t>(frame.surfaceIndices.size());
	frame.surfaceIndices.insert(frame.surfaceIndices.end(), mesh.indices.begin(), mesh.indices.end());
	frame.items.push_back(
	    {.kind = ItemKind::Surface, .index = static_cast<uint32_t>(frame.surfaces.size()), .sortPoint = atom.position});
	frame.surfaces.push_back({
	    .material = material,
	    .firstVertex = firstVertex,
	    .vertexCount = static_cast<uint32_t>(mesh.vertices.size()),
	    .firstIndex = firstIndex,
	    .indexCount = static_cast<uint32_t>(mesh.indices.size()),
	    .doubleSided = creator.doubleSided,
	    .lit = lit,
	    .worldToAtom = x87::Inverse(toWorld),
	});
}

/// The shell an atom lays over an object's model, its texture slid on by the game's time since it was made
void AddShell(Frame& frame, const Effect::DrawAtom& atom, const ObjectGlow& glow, const Sources& sources)
{
	const auto name = std::string("raw/") + std::string(volume_glow::k_Textures.at(static_cast<size_t>(glow.texture)));
	const auto position = sources.objectPosition ? sources.objectPosition(glow.object) : std::nullopt;
	frame.items.push_back({.kind = ItemKind::Shell,
	                       .index = static_cast<uint32_t>(frame.shells.size()),
	                       .sortPoint = position.value_or(atom.position)});
	frame.shells.push_back({
	    .object = glow.object,
	    .zoom = glow.zoom,
	    .argb = glow.argb,
	    .texture = entt::hashed_string(name.c_str()).value(),
	    .alphaTexture = entt::hashed_string((name + "a").c_str()).value(),
	    .uvOffset = volume_glow::UvOffset(glow.animSpeed, volume_glow::SinceStarted(sources.gameMilliseconds, glow.startedAt)),
	    .textureFraction = glow.textureFraction,
	    .specularRgb = (static_cast<uint32_t>(atom.specular[0]) << 16u) | (static_cast<uint32_t>(atom.specular[1]) << 8u) |
	                   atom.specular[2],
	});
}

/// The shower of sparks an atom sends up from its object, each spark as strong as the atom is seen; nothing once the object
/// has gone. The sparks rise from where the frame draws the object, so that they stay on a thing in the hand or in flight.
/// The game sorts the shower as one thing at that point, and draws its sparks in their order.
void AddShower(GroupBuilder& builder, const Effect::DrawAtom& atom, const ObjectShower& shower, const Sources& sources)
{
	const auto from = sources.objectDrawnOrigin ? sources.objectDrawnOrigin(shower.object) : std::nullopt;
	if (!shower.sparks.has_value() || !from.has_value())
	{
		return;
	}
	const auto strength = static_cast<uint8_t>(std::clamp(atom.alpha, 0.0f, k_ByteMax));
	for (size_t i = 0; i < rising_sparks::k_Sparks; ++i)
	{
		const auto look = rising_sparks::LookOf(*shower.sparks, i, *from, strength);
		if (!look.has_value())
		{
			continue;
		}
		builder.Sprite(FacingSprite(look->position, look->halfSize, look->angle, static_cast<int>(look->picture),
		                            static_cast<int>(rising_sparks::k_SparkSheetPictures),
		                            glm::vec4(1.0f, 1.0f, 1.0f, static_cast<float>(look->alpha) / k_ByteMax)),
		               rising_sparks::k_SparkSheet, Mode::AlphaTexturedAlphaAdditiveNz, *from);
	}
}

void AddAtom(Frame& frame, GroupBuilder& builder, const Effect::DrawAtom& atom, int player, const Sources& sources,
             const glm::vec3& origin)
{
	if (atom.objectGlow.has_value())
	{
		AddShell(frame, atom, *atom.objectGlow, sources);
		return;
	}
	if (atom.shower != nullptr)
	{
		AddShower(builder, atom, *atom.shower, sources);
		return;
	}
	const auto& creator = *atom.creator;
	switch (creator.kind)
	{
	case Creator::Kind::Sprite:
		builder.Sprite(sprites::InstanceOf(atom), creator.texture, sprites::RenderMode(creator));
		break;
	case Creator::Kind::Symbol:
	{
		// An atom may show a player of its own, as each of a village's symbols of belief does
		const int shown = SymbolPlayer(atom, player);
		const uint32_t rgb = sources.playerColour ? sources.playerColour(shown) : 0xFFFFFFu;
		const auto symbol = SymbolOf(atom, rgb, shown, sources.symbolsInARow);
		// Added to what is behind, writing no depth
		const auto additive = k_SymbolMode;
		builder.Sprite(symbol.instances[0], k_GlowTexture, additive);
		builder.Sprite(symbol.instances[1], k_GlowTexture, additive);
		builder.Sprite(symbol.instances[2], k_SymbolTexture, additive);
		break;
	}
	case Creator::Kind::Mesh:
	{
		const auto& mesh = static_cast<const MeshCreator&>(creator);
		if (!mesh.mesh.has_value())
		{
			break;
		}
		glm::mat3 axes = atom.rotation * atom.scale;
		axes[1] *= atom.stretch;
		glm::vec2 uv(0.0f);
		if (mesh.type == MeshCreator::Type::AnimTextured)
		{
			uv = mesh.UvOffset(maths::FrameIndex(atom.frame, mesh.FramesPerAtom(), mesh.loopAnim));
		}
		frame.items.push_back(
		    {.kind = ItemKind::Mesh, .index = static_cast<uint32_t>(frame.meshes.size()), .sortPoint = atom.position});
		frame.meshes.push_back({
		    .creator = &creator,
		    .mesh = *mesh.mesh,
		    .axes = axes,
		    .position = atom.position,
		    .scale = atom.scale,
		    .colour = glm::vec4(glm::vec3(atom.rgb[0], atom.rgb[1], atom.rgb[2]) / k_ByteMax,
		                        std::clamp(atom.alpha / k_ByteMax, 0.0f, 1.0f)),
		    .specular = glm::vec3(atom.specular[0], atom.specular[1], atom.specular[2]) / k_ByteMax,
		    .uvOffset = uv,
		    .cutBelow = mesh.drawCutByPlane ? std::optional<float>(origin.y) : std::nullopt,
		});
		break;
	}
	case Creator::Kind::Mist:
	{
		const auto& mist = static_cast<const MistCreator&>(creator);
		float shape = atom.creatorValue.x;
		// The shape may come from the atom's stretch, as a storm's clouds gather
		const glm::mat3 matrix =
		    atom.rotation * glm::mat3(atom.scale, 0.0f, 0.0f, 0.0f, atom.scale * atom.stretch, 0.0f, 0.0f, 0.0f, atom.scale);
		if (mist.ratioFromMatrix && std::abs(matrix[0][0]) > k_MinimumAxis)
		{
			shape = matrix[1][1] / matrix[0][0];
		}
		const auto counted = static_cast<int>(atom.age * k_MillisecondsPerSecond * k_MistCountRate);
		const auto alpha = static_cast<uint32_t>(std::clamp(atom.alpha, 0.0f, k_ByteMax));
		frame.items.push_back(
		    {.kind = ItemKind::Mist, .index = static_cast<uint32_t>(frame.mists.size()), .sortPoint = atom.position});
		frame.mists.push_back({
		    .position = atom.position,
		    .size = atom.scale,
		    .argb = (alpha << 24u) | (static_cast<uint32_t>(atom.rgb[0]) << 16u) | (static_cast<uint32_t>(atom.rgb[1]) << 8u) |
		            atom.rgb[2],
		    .specularRgb = (static_cast<uint32_t>(atom.specular[0]) << 16u) | (static_cast<uint32_t>(atom.specular[1]) << 8u) |
		                   atom.specular[2],
		    .shape = shape,
		    .counter = (static_cast<int>(atom.creatorValue.y) + counted) % k_MistCountWrap,
		});
		// A mist with a light map stamps its first frame on the land under it, as strongly as it is opaque. A grey map
		// is a shadow, as a storm's clouds cast.
		if (mist.lightMap.has_value())
		{
			frame.lightStamps.push_back({
			    .bitmap = *mist.lightMap,
			    .frame = 0,
			    .pitch = mist.lightMapPitch,
			    .centre = atom.position + k_LightMapOffset,
			    .strength = StampStrength(static_cast<uint8_t>(alpha)),
			    .shadow = mist.shadowMap,
			});
		}
		break;
	}
	case Creator::Kind::LightMap:
	{
		const auto& light = static_cast<const LightMapCreator&>(creator);
		if (!light.bitmap.has_value())
		{
			break;
		}
		glm::vec3 position = atom.position;
		// It moves about every frame when asked to: the first number across z, the next up, the last across x
		if (light.useJitter && sources.random)
		{
			const float first = sources.random(light.jitter);
			const float second = sources.random(light.jitter);
			const float third = sources.random(light.jitter);
			position += glm::vec3(third, second, first);
		}
		frame.lightStamps.push_back({
		    .bitmap = *light.bitmap,
		    .frame = maths::FrameIndex(atom.frame, light.numFrames, light.loopAnim) & 0xFF,
		    .pitch = light.pitch,
		    .centre = position + k_LightMapOffset,
		    .strength = StampStrength(static_cast<uint8_t>(std::clamp(atom.alpha, 0.0f, k_ByteMax))),
		});
		break;
	}
	case Creator::Kind::Surface:
		AddSurface(frame, static_cast<const SurfaceCreator&>(creator), atom, sources);
		break;
	case Creator::Kind::Fragment:
		if (atom.fragment != nullptr)
		{
			frame.items.push_back({.kind = ItemKind::Fragment,
			                       .index = static_cast<uint32_t>(frame.fragments.size()),
			                       .sortPoint = atom.position});
			frame.fragments.push_back({
			    .shape = atom.fragment,
			    .axes = atom.rotation * atom.scale,
			    .position = atom.position,
			    .rgb = atom.rgb,
			    .alpha = std::clamp(atom.alpha / k_ByteMax, 0.0f, 1.0f),
			});
		}
		break;
	case Creator::Kind::Point:
	case Creator::Kind::Chain:
	case Creator::Kind::Other:
		break;
	}
}
} // namespace

float openblack::particles::draw::StampStrength(uint8_t alpha)
{
	return static_cast<float>(alpha) * k_InverseByte;
}

void Frame::Clear()
{
	materials.clear();
	sprites.clear();
	spriteMaterials.clear();
	spriteSymbolShapes.clear();
	chainVertices.clear();
	chainJoints.clear();
	chains.clear();
	meshes.clear();
	mists.clear();
	surfaceVertices.clear();
	surfaceIndices.clear();
	surfaceNormals.clear();
	surfaces.clear();
	fragments.clear();
	shells.clear();
	lightStamps.clear();
	items.clear();
	groups.clear();
}

uint32_t Frame::MaterialIndex(const Material& material)
{
	const auto found = std::ranges::find(materials, material);
	if (found != materials.end())
	{
		return static_cast<uint32_t>(std::distance(materials.begin(), found));
	}
	materials.push_back(material);
	return static_cast<uint32_t>(materials.size() - 1);
}

void Frame::AddSprite(const sprites::SpriteInstance& sprite, uint32_t material)
{
	sprites.push_back(sprite);
	spriteMaterials.push_back(material);
	spriteSymbolShapes.push_back(particles::sprites::HasSymbolShape(sprite) ? 1 : 0);
}

SymbolAtom draw::SymbolAtomOf(const Effect::DrawAtom& atom)
{
	return {.position = atom.position, .scale = atom.scale, .alpha = atom.alpha, .age = atom.age, .rgb = atom.rgb};
}

SymbolSprites draw::SymbolOf(const Effect::DrawAtom& atom, uint32_t playerRgb, int player, int symbolsInARow)
{
	return SymbolOf(SymbolAtomOf(atom), playerRgb, player, symbolsInARow);
}

std::pair<float, float> draw::SymbolHalfWidths(float atomScale)
{
	const float scale = std::max(atomScale, sprites::k_MinimumHalfWidth);
	return {scale * k_GlowScale, scale};
}

std::pair<std::optional<Material>, std::optional<Material>> draw::SymbolMaterials(const Sources& sources)
{
	const auto materialOf = [&sources](std::string_view texture) -> std::optional<Material> {
		const auto ids = sources.textures ? sources.textures(texture) : std::nullopt;
		if (!ids.has_value())
		{
			return std::nullopt;
		}
		return Material {.texture = ids->first, .alphaTexture = ids->second, .mode = k_SymbolMode};
	};
	return {materialOf(k_GlowTexture), materialOf(k_SymbolTexture)};
}

bool draw::OnlySymbols(const Effect::DrawWalk& walk)
{
	return std::ranges::all_of(walk.steps, [&walk](const Effect::DrawWalk::Step& step) {
		if (step.chain)
		{
			return false;
		}
		return IsLaidSymbol(walk.atoms.at(step.index)) || DrawsNothing(walk.atoms.at(step.index));
	});
}

bool draw::IsLaidSymbol(const Effect::DrawAtom& atom)
{
	return !atom.objectGlow.has_value() && atom.shower == nullptr && atom.creator->kind == Creator::Kind::Symbol;
}

bool draw::DrawsNothing(const Effect::DrawAtom& atom)
{
	if (atom.objectGlow.has_value() || atom.shower != nullptr)
	{
		return false;
	}
	const auto kind = atom.creator->kind;
	return kind == Creator::Kind::Point || kind == Creator::Kind::Chain || kind == Creator::Kind::Other;
}

int draw::SymbolPlayer(const Effect::DrawAtom& atom, int effectPlayer)
{
	return atom.player >= 0 ? atom.player : effectPlayer;
}

SymbolSprites draw::SymbolOf(const SymbolAtom& atom, uint32_t playerRgb, int player, int symbolsInARow)
{
	// The symbol takes the player's colour times the atom's; the glows are a faint copy, the second white
	const auto channel = [&](int shift, uint8_t value) {
		return static_cast<float>((((playerRgb >> static_cast<uint32_t>(shift)) & 0xFFu) * value) >> 8u);
	};
	const auto atomAlpha = static_cast<uint32_t>(std::clamp(atom.alpha, 0.0f, k_ByteMax));
	const uint32_t symbolAlpha = (atomAlpha * 0xFFu) >> 8u;
	const uint32_t glowAlpha = (symbolAlpha * k_GlowAlpha) >> 8u;
	const glm::vec3 rgb = glm::vec3(channel(16, atom.rgb[0]), channel(8, atom.rgb[1]), channel(0, atom.rgb[2])) / k_ByteMax;
	const float milliseconds = atom.age * k_MillisecondsPerSecond;
	const float spin = exact_remainder::Fmod(milliseconds * k_GlowSpinRate, k_TwoPi);
	const float glow = static_cast<float>(glowAlpha) / k_ByteMax;
	const auto [glowHalfWidth, scale] = SymbolHalfWidths(atom.scale);
	return {{
	    FacingSprite(atom.position, glowHalfWidth, 0.0f, GlowCell(milliseconds, k_GlowFrameRates[0]), k_GlowCellsPerRow,
	                 glm::vec4(rgb, glow)),
	    FacingSprite(atom.position, glowHalfWidth, spin, GlowCell(milliseconds, k_GlowFrameRates[1]), k_GlowCellsPerRow,
	                 glm::vec4(1.0f, 1.0f, 1.0f, glow)),
	    FacingSprite(atom.position, scale, 0.0f, std::max(player, 0), symbolsInARow,
	                 glm::vec4(rgb, static_cast<float>(symbolAlpha) / k_ByteMax)),
	}};
}

void draw::AppendChain(std::vector<ChainVertex>& out, std::vector<ChainJoint>& outJoints, const Creator& creator,
                       std::span<const Effect::DrawAtom> joints, int textureRepeats, float textureScroll)
{
	if (joints.size() < 2)
	{
		return;
	}
	const auto& chain = static_cast<const ChainCreator&>(creator);
	const auto segments = static_cast<int>(joints.size()) - 1;
	for (const auto& joint : joints)
	{
		outJoints.push_back({.position = joint.position, .halfWidth = joint.scale});
	}
	for (int i = 0; i < segments; ++i)
	{
		const auto& head = joints[static_cast<size_t>(i)];
		const auto& tail = joints[static_cast<size_t>(i) + 1];
		const auto uv = chain.SegmentUv(i, segments, textureRepeats, textureScroll);
		const uint32_t headColour = Abgr(head.rgb, head.alpha);
		const uint32_t tailColour = Abgr(tail.rgb, tail.alpha);
		// Each joint also gives its specular colour to its corners, not faded with the colour
		const uint32_t headSpecular = Abgr(head.specular, 0.0f);
		const uint32_t tailSpecular = Abgr(tail.specular, 0.0f);
		// The first joint's two sides, then the next joint's; each pass places them
		out.push_back({.position = head.position, .uv = uv[0], .abgr = headColour, .specularAbgr = headSpecular});
		out.push_back({.position = head.position, .uv = uv[1], .abgr = headColour, .specularAbgr = headSpecular});
		out.push_back({.position = tail.position, .uv = uv[2], .abgr = tailColour, .specularAbgr = tailSpecular});
		out.push_back({.position = tail.position, .uv = uv[3], .abgr = tailColour, .specularAbgr = tailSpecular});
	}
}

void draw::PlaceChainCorners(std::span<ChainVertex> corners, std::span<const ChainJoint> joints, const glm::vec3& eye)
{
	if (joints.size() < 2)
	{
		return;
	}
	const size_t segments = std::min(joints.size() - 1, corners.size() / 4);
	for (size_t i = 0; i < segments; ++i)
	{
		const auto along = joints[i + 1].position - joints[i].position;
		for (size_t end = 0; end < 2; ++end)
		{
			const auto& joint = joints[i + end];
			// The side is square to the segment and to the line to the eye. The 3D engine's inverse square root makes it
			// about one long.
			const auto toEye = eye - joint.position;
			glm::vec3 side {(toEye.y * along.z) - (toEye.z * along.y), (toEye.z * along.x) - (along.z * toEye.x),
			                (along.y * toEye.x) - (toEye.y * along.x)};
			side *= gutils::ModelInverseSquareRoot(((side.z * side.z) + (side.x * side.x)) + (side.y * side.y));
			// Then the side gets the length of the joint's half width
			if (side != glm::vec3(0.0f))
			{
				side *= joint.halfWidth / std::sqrt(((side.z * side.z) + (side.y * side.y)) + (side.x * side.x));
			}
			corners[(i * 4) + (end * 2)].position = joint.position + side;
			corners[(i * 4) + (end * 2) + 1].position = joint.position - side;
		}
	}
	// Where two segments meet, their corners on each side meet half way
	for (size_t i = 1; i < segments; ++i)
	{
		for (size_t side = 0; side < 2; ++side)
		{
			auto& before = corners[((i - 1) * 4) + 2 + side].position;
			auto& after = corners[(i * 4) + side].position;
			const auto middle = (before + after) * 0.5f;
			before = middle;
			after = middle;
		}
	}
}

void draw::AddEffect(Frame& frame, const Effect::DrawWalk& walk, DrawPath path, const glm::vec3& origin, int player,
                     const Sources& sources, std::optional<glm::vec3> sortPoint)
{
	const auto firstItem = static_cast<uint32_t>(frame.items.size());
	const int shown = player >= 0 ? player : k_NeutralPlayer;
	GroupBuilder builder(frame, sources);
	for (const auto& step : walk.steps)
	{
		if (!step.chain)
		{
			AddAtom(frame, builder, walk.atoms.at(step.index), shown, sources, origin);
			continue;
		}
		const auto& chain = walk.chains.at(step.index);
		const auto ids = sources.textures ? sources.textures(chain.creator->texture) : std::nullopt;
		if (!ids.has_value())
		{
			continue;
		}
		const auto joints = std::span(walk.joints).subspan(chain.firstJoint, chain.jointCount);
		const auto material = frame.MaterialIndex(
		    {.texture = ids->first, .alphaTexture = ids->second, .mode = sprites::RenderMode(*chain.creator)});
		// It takes its place by its middle joint
		frame.items.push_back({.kind = ItemKind::Chain,
		                       .index = static_cast<uint32_t>(frame.chains.size()),
		                       .sortPoint = joints[joints.size() / 2].position});
		frame.chains.push_back({.material = material,
		                        .firstVertex = static_cast<uint32_t>(frame.chainVertices.size()),
		                        .segments = chain.jointCount - 1,
		                        .firstJoint = static_cast<uint32_t>(frame.chainJoints.size())});
		AppendChain(frame.chainVertices, frame.chainJoints, *chain.creator, joints, chain.textureRepeats, chain.textureScroll);
	}
	const auto count = static_cast<uint32_t>(frame.items.size()) - firstItem;
	if (count == 0)
	{
		return;
	}
	if (sortPoint.has_value())
	{
		for (auto& item : std::span(frame.items).subspan(firstItem))
		{
			item.sortPoint = *sortPoint;
		}
	}
	frame.groups.push_back({.path = path, .origin = origin, .firstItem = firstItem, .itemCount = count});
}

void draw::AddPlayerSymbol(Frame& frame, const PlayerSymbol& symbol, const Sources& sources)
{
	const auto firstItem = static_cast<uint32_t>(frame.items.size());
	Effect::DrawAtom atom {};
	atom.position = symbol.position;
	atom.scale = symbol.scale;
	atom.alpha = k_ByteMax;
	atom.rgb = {0xFF, 0xFF, 0xFF};
	atom.age = symbol.milliseconds / k_MillisecondsPerSecond;
	const uint32_t rgb = sources.playerColour ? sources.playerColour(symbol.player) : 0xFFFFFFu;
	const auto sprites = SymbolOf(atom, rgb, symbol.player, sources.symbolsInARow);
	GroupBuilder builder(frame, sources);
	// Added to what is behind, writing no depth, all three at once where the symbol stands
	const auto additive = Mode::AlphaTexturedAlphaAdditiveNz;
	builder.Sprite(sprites.instances[0], k_GlowTexture, additive);
	builder.Sprite(sprites.instances[1], k_GlowTexture, additive);
	builder.Sprite(sprites.instances[2], k_SymbolTexture, additive);
	const auto count = static_cast<uint32_t>(frame.items.size()) - firstItem;
	if (count > 0)
	{
		frame.groups.push_back(
		    {.path = DrawPath::Queued, .origin = symbol.position, .firstItem = firstItem, .itemCount = count});
	}
}

void draw::AddSparklesSymbol(Frame& frame, const SparklesSymbol& symbol, const Sources& sources)
{
	const auto firstItem = static_cast<uint32_t>(frame.items.size());
	const auto channel = [&symbol](uint32_t shift) { return static_cast<float>((symbol.argb >> shift) & 0xFFu) / k_ByteMax; };
	GroupBuilder builder(frame, sources);
	builder.Sprite(FacingSprite(symbol.position, symbol.halfSize, symbol.angle, std::max(symbol.player, 0),
	                            sources.symbolsInARow, glm::vec4(channel(16), channel(8), channel(0), channel(24))),
	               k_SymbolTexture, Mode::AlphaTexturedAlphaNz);
	const auto count = static_cast<uint32_t>(frame.items.size()) - firstItem;
	if (count == 0)
	{
		return;
	}
	// The sparkles and their symbol are one thing among what blends, the symbol drawn last
	if (!frame.groups.empty())
	{
		auto& last = frame.groups.back();
		if (last.path == DrawPath::Sorted && last.origin == symbol.position && last.firstItem + last.itemCount == firstItem)
		{
			last.itemCount += count;
			return;
		}
	}
	frame.groups.push_back({.path = DrawPath::Sorted, .origin = symbol.position, .firstItem = firstItem, .itemCount = count});
}

void draw::AddFightMarks(Frame& frame, std::span<const FightMark> marks)
{
	if (marks.empty())
	{
		return;
	}
	static constexpr auto k_Sheet = entt::hashed_string("raw/blobs");
	static constexpr auto k_SheetAlpha = entt::hashed_string("raw/blobsa");
	// Added to what is behind, writing no depth
	const auto material = frame.MaterialIndex(
	    {.texture = k_Sheet.value(), .alphaTexture = k_SheetAlpha.value(), .mode = Mode::AlphaTexturedAlphaAdditiveNz});
	for (const auto& mark : marks)
	{
		const auto firstItem = static_cast<uint32_t>(frame.items.size());
		// Square, facing the screen, unturned and centred on where it sits
		frame.items.push_back(
		    {.kind = ItemKind::Sprite, .index = static_cast<uint32_t>(frame.sprites.size()), .sortPoint = mark.position});
		frame.AddSprite({.positionHalfWidth = glm::vec4(mark.position, mark.halfSize),
		                 .shape = glm::vec4(mark.halfSize, 0.0f, 0.0f, 0.0f),
		                 .uv = mark.uv,
		                 .colour = mark.colour,
		                 .flags = glm::vec4(0.0f)},
		                material);
		frame.groups.push_back(
		    {.path = DrawPath::AtOnceAfterLand, .origin = mark.position, .firstItem = firstItem, .itemCount = 1});
	}
}

void draw::AddLearningMarks(Frame& frame, std::span<const LearningMark> marks)
{
	if (marks.empty())
	{
		return;
	}
	// The bulb keeps its model's own materials and is lit by the scene, its light coloured by the mark
	static const MeshCreator k_Bulb = [] {
		MeshCreator bulb;
		bulb.kind = Creator::Kind::Mesh;
		bulb.className = "LearningBulb";
		bulb.changeMaterial = false;
		bulb.dynamicLighting = true;
		return bulb;
	}();
	static constexpr auto k_Sheet = entt::hashed_string("raw/smoke");
	static constexpr auto k_SheetAlpha = entt::hashed_string("raw/smokea");
	// The glow is the smoke sheet's first cell, of eight a row, blended over what is behind and writing no depth
	constexpr float k_Cell = 1.0f / 8.0f;
	const auto material = frame.MaterialIndex(
	    {.texture = k_Sheet.value(), .alphaTexture = k_SheetAlpha.value(), .mode = Mode::AlphaTexturedAlphaNz});
	for (const auto& mark : marks)
	{
		// The bulb is drawn at once with the words, and its far cull goes by its scale
		const auto bulbItem = static_cast<uint32_t>(frame.items.size());
		frame.items.push_back(
		    {.kind = ItemKind::Mesh, .index = static_cast<uint32_t>(frame.meshes.size()), .sortPoint = mark.bulb});
		frame.meshes.push_back({.creator = &k_Bulb,
		                        .mesh = mark.bulbMesh,
		                        .axes = glm::mat3(mark.bulbScale),
		                        .position = mark.bulb,
		                        .scale = mark.bulbScale,
		                        .colour = mark.bulbColour,
		                        .uvOffset = glm::vec2(0.0f),
		                        .cutBelow = std::nullopt});
		frame.groups.push_back(
		    {.path = DrawPath::WithLearningWords, .origin = mark.bulb, .firstItem = bulbItem, .itemCount = 1});
		const auto firstItem = static_cast<uint32_t>(frame.items.size());
		frame.items.push_back(
		    {.kind = ItemKind::Sprite, .index = static_cast<uint32_t>(frame.sprites.size()), .sortPoint = mark.glow});
		frame.AddSprite({.positionHalfWidth = glm::vec4(mark.glow, mark.glowHalfSize),
		                 .shape = glm::vec4(mark.glowHalfSize, 0.0f, 0.0f, 0.0f),
		                 .uv = glm::vec4(0.0f, 0.0f, k_Cell, k_Cell),
		                 .colour = mark.glowColour,
		                 .flags = glm::vec4(0.0f)},
		                material);
		// The game sorts the glow when it draws the mark, with the land's objects
		frame.groups.push_back({.path = DrawPath::Sorted,
		                        .origin = mark.glow,
		                        .firstItem = firstItem,
		                        .itemCount = 1,
		                        .stage = DrawStage::LearningMarks});
	}
}

void draw::AddLightSheet(Frame& frame, std::span<const LightSheet::Vertex> vertices, std::span<const uint32_t> triangles,
                         const glm::vec3& sortPoint, LightSheet::Look look)
{
	if (vertices.empty() || triangles.empty())
	{
		return;
	}
	static constexpr auto k_Stars = entt::hashed_string("raw/S_LightSheetStars");
	static constexpr auto k_StarsAlpha = entt::hashed_string("raw/S_LightSheetStarsa");
	static constexpr auto k_ForceField = entt::hashed_string("raw/forcefield");
	static constexpr auto k_ForceFieldAlpha = entt::hashed_string("raw/forcefielda");
	const bool forceField = look == LightSheet::Look::ForceField;
	// Both are drawn the same way
	const auto material = frame.MaterialIndex({.texture = forceField ? k_ForceField.value() : k_Stars.value(),
	                                           .alphaTexture = forceField ? k_ForceFieldAlpha.value() : k_StarsAlpha.value(),
	                                           .mode = Mode::AlphaTexturedAlphaAdditiveNz});
	const auto firstItem = static_cast<uint32_t>(frame.items.size());
	const auto firstVertex = static_cast<uint32_t>(frame.surfaceVertices.size());
	for (const auto& vertex : vertices)
	{
		frame.surfaceVertices.push_back({.position = vertex.position,
		                                 .uv = vertex.uv,
		                                 .abgr = AbgrOf(vertex.argb),
		                                 .specularAbgr = AbgrOf(vertex.specularArgb)});
		frame.surfaceNormals.emplace_back(0.0f);
	}
	const auto firstIndex = static_cast<uint32_t>(frame.surfaceIndices.size());
	frame.surfaceIndices.insert(frame.surfaceIndices.end(), triangles.begin(), triangles.end());
	frame.items.push_back(
	    {.kind = ItemKind::Surface, .index = static_cast<uint32_t>(frame.surfaces.size()), .sortPoint = sortPoint});
	frame.surfaces.push_back({
	    .material = material,
	    .firstVertex = firstVertex,
	    .vertexCount = static_cast<uint32_t>(vertices.size()),
	    .firstIndex = firstIndex,
	    .indexCount = static_cast<uint32_t>(triangles.size()),
	    .doubleSided = true,
	    .lit = false,
	    .worldToAtom = glm::mat4(1.0f),
	});
	// The force field is drawn at once before everything that is sorted. The other sheets take their places among the
	// sorted things.
	frame.groups.push_back({.path = forceField ? DrawPath::AtOnceAfterLand : DrawPath::Sorted,
	                        .origin = sortPoint,
	                        .firstItem = firstItem,
	                        .itemCount = 1});
}

void draw::Order(const Frame& frame, const glm::vec3& camera, std::optional<glm::vec3> hand, std::vector<Command>& commands,
                 std::vector<uint32_t>& spriteOrder)
{
	OrderLists lists;
	Order(frame, camera, hand, commands, spriteOrder, lists);
}

void draw::SetStage(Frame& frame, size_t firstGroup, DrawStage stage)
{
	for (auto& group : std::span(frame.groups).subspan(std::min(firstGroup, frame.groups.size())))
	{
		group.stage = stage;
	}
}

uint32_t draw::PlaceOf(const DrawnBy& by, uint32_t index, std::optional<uint32_t> afterIndex)
{
	switch (by.drawer)
	{
	case Drawer::Hand:
		return by.slot;
	case Drawer::ListedObject:
		return std::min(by.slot, (1u << k_SlotBits) - 1);
	case Drawer::LightSheets:
	case Drawer::WorshipSites:
	{
		// The game draws the sheets of each list in the order of the lists, and the sites of each player in the order of
		// the players and of their places round the temple
		constexpr uint32_t k_IndexBits = 24;
		constexpr uint32_t k_IndexMask = (1u << k_IndexBits) - 1;
		return (std::min(by.slot, 0xFFu) << k_IndexBits) | std::min(index, k_IndexMask);
	}
	case Drawer::Spells:
	{
		// Each miracle draws its effects together, the newest miracle first. The place of a miracle is the place of its own
		// effect in the list of the running effects. An effect that the miracle draws before its own effect comes first.
		constexpr uint32_t k_SlotMask = (1u << k_SlotBits) - 1;
		const auto spell = std::min(afterIndex.value_or(index), std::numeric_limits<uint32_t>::max() >> k_SlotBits);
		const auto slot = by.slot == k_BeforeOwnEffect ? 0 : std::min(by.slot + 1, k_SlotMask);
		return (spell << k_SlotBits) | slot;
	}
	default:
		return index;
	}
}

void draw::SetDrawer(Frame& frame, size_t firstGroup, const DrawnBy& by, uint32_t place)
{
	for (auto& group : std::span(frame.groups).subspan(std::min(firstGroup, frame.groups.size())))
	{
		// The game draws the shells of light from one list of its own, whatever effect made them
		const auto items = std::span(frame.items).subspan(group.firstItem, group.itemCount);
		const bool shells =
		    !items.empty() && std::ranges::all_of(items, [](const Item& item) { return item.kind == ItemKind::Shell; });
		group.drawer = shells ? Drawer::VolumeGlows : by.drawer;
		group.place = place;
		group.object = by.object;
		if (group.drawer == Drawer::ListedObject)
		{
			group.stage = DrawStage::ListedObjects;
		}
	}
}

void draw::PlaceListedObjects(Frame& frame, std::span<const entt::entity> list)
{
	// The groups of the listed objects by their objects, then one walk of the list. Each group keeps its place in its
	// object under the place of the object.
	constexpr uint32_t k_SlotMask = (1u << k_SlotBits) - 1;
	std::vector<std::pair<entt::entity, uint32_t>> drawn;
	for (uint32_t i = 0; i < frame.groups.size(); ++i)
	{
		auto& group = frame.groups[i];
		if (group.drawer == Drawer::ListedObject)
		{
			group.place = (k_NotListed << k_SlotBits) | (group.place & k_SlotMask);
			if (group.object != entt::null)
			{
				drawn.emplace_back(group.object, i);
			}
		}
	}
	if (drawn.empty())
	{
		return;
	}
	std::ranges::sort(drawn);
	for (uint32_t place = 0; place < std::min<size_t>(list.size(), k_NotListed); ++place)
	{
		auto [first, last] = std::ranges::equal_range(drawn, list[place], {}, &std::pair<entt::entity, uint32_t>::first);
		for (; first != last; ++first)
		{
			auto& group = frame.groups[first->second];
			group.place = std::min(group.place, (place << k_SlotBits) | (group.place & k_SlotMask));
		}
	}
}

void draw::OrderByDrawer(Frame& frame)
{
	std::ranges::stable_sort(frame.groups, [](const Group& a, const Group& b) {
		return std::tuple(a.stage, TurnOf(a.drawer), a.place) < std::tuple(b.stage, TurnOf(b.drawer), b.place);
	});
}

void draw::Order(const Frame& frame, const glm::vec3& camera, std::optional<glm::vec3> hand, std::vector<Command>& commands,
                 std::vector<uint32_t>& spriteOrder, OrderLists& lists, DrawStage stage)
{
	commands.clear();
	spriteOrder.clear();
	// Items in turn: runs of sprites that share a material join one command, and each command takes a place a little
	// nearer than the one before, so the things of one place keep their order. A run joins only the commands of one
	// call, so that each command keeps the group of its first thing. The force field starts a new order of its own, at a
	// place before every sorted key.
	const auto emit = [&](std::span<const uint32_t> items, auto depthOf, auto groupOf, bool ownOrder = false) {
		const auto firstCommand = commands.size();
		const auto firstInOrder = ownOrder ? firstCommand : 0;
		for (const auto index : items)
		{
			const auto& item = frame.items[index];
			const uint32_t material = item.kind == ItemKind::Sprite    ? frame.spriteMaterials[item.index]
			                          : item.kind == ItemKind::Chain   ? frame.chains[item.index].material
			                          : item.kind == ItemKind::Surface ? frame.surfaces[item.index].material
			                                                           : 0;
			if (item.kind == ItemKind::Sprite && commands.size() > firstCommand && commands.back().kind == ItemKind::Sprite &&
			    commands.back().material == material)
			{
				++commands.back().count;
				spriteOrder.push_back(item.index);
				continue;
			}
			uint32_t depth = depthOf(item);
			if (commands.size() > firstInOrder)
			{
				depth = std::min(depth, commands.back().depth > 0 ? commands.back().depth - 1 : 0);
			}
			if (item.kind == ItemKind::Sprite)
			{
				commands.push_back({.kind = ItemKind::Sprite,
				                    .first = static_cast<uint32_t>(spriteOrder.size()),
				                    .count = 1,
				                    .material = material,
				                    .depth = depth,
				                    .group = groupOf(index)});
				spriteOrder.push_back(item.index);
			}
			else
			{
				commands.push_back({.kind = item.kind,
				                    .first = item.index,
				                    .count = 1,
				                    .material = material,
				                    .depth = depth,
				                    .group = groupOf(index)});
			}
		}
	};

	// The place of an effect that is not sorted. The hand draws the miracle in it at once, at the place of the hand. The
	// force field takes the place after the land and before every sorted key.
	const auto placeOf = [&camera, &hand](const Group& group) -> uint32_t {
		if (group.path == DrawPath::AtOnceAfterLand)
		{
			return graphics::zsort::k_AtOnceAfterLand;
		}
		const bool inHand = group.path == DrawPath::Immediate && hand.has_value();
		return graphics::zsort::Depth(inHand ? *hand : group.origin, camera);
	};

	// One sort holds all of the places of the step. Each thing of a sorted effect has a place. Each effect that is not
	// sorted has one place for all of its things. The farthest place comes first. Places at the same distance come in the order
	// in which the game adds them to its sort, which is the order of the groups and of the things in a group. A distance is a
	// sum of squares, thus it is never negative and never negative zero, so its bits give the same order as its value. Each key
	// holds the inverted bits of the distance above the place where the entry comes, so that a plain sort of the keys gives
	// that order.
	auto& come = lists.come;
	auto& keys = lists.keys;
	auto& groupOfItem = lists.groupOfItem;
	come.clear();
	keys.clear();
	groupOfItem.resize(frame.items.size());
	for (uint32_t g = 0; g < frame.groups.size(); ++g)
	{
		const auto& group = frame.groups[g];
		if (group.stage != stage || group.path == DrawPath::BeforeLand || group.path == DrawPath::WithLearningWords)
		{
			continue;
		}
		if (group.path != DrawPath::Sorted)
		{
			const uint32_t inverted = ~placeOf(group);
			keys.push_back((static_cast<uint64_t>(inverted) << 32u) | come.size());
			come.push_back(k_WholeGroup | g);
			continue;
		}
		for (uint32_t i = group.firstItem; i < group.firstItem + group.itemCount; ++i)
		{
			const auto inverted = ~graphics::zsort::Depth(frame.items[i].sortPoint, camera);
			keys.push_back((static_cast<uint64_t>(inverted) << 32u) | come.size());
			come.push_back(i);
			groupOfItem[i] = g;
		}
	}
	// The keys differ in their low bits, so a sort by their bytes gives the same order as a sort by comparisons. The low
	// half of the keys already comes in order, so the sort starts at the high half.
	openblack::radix_sort::Sort(keys, lists.scratch, k_KeyPlaceBytes);

	Gathering gathering(frame, lists);
	auto& items = lists.items;
	items.clear();
	// The things of the sorted effects that come one after the other, each at its own place
	const auto emitSorted = [&]() {
		if (items.empty())
		{
			return;
		}
		GatherCommutingRuns(gathering, items);
		emit(
		    items, [&camera](const Item& item) { return graphics::zsort::Depth(item.sortPoint, camera); },
		    [&groupOfItem](uint32_t index) { return groupOfItem[index]; });
		items.clear();
	};
	for (const auto key : keys)
	{
		const auto entry = come[key & 0xFFFFFFFFu];
		if ((entry & k_WholeGroup) == 0)
		{
			items.push_back(entry);
			continue;
		}
		emitSorted();
		// Each of the others at one place, in its own order
		const auto g = entry & ~k_WholeGroup;
		const auto& group = frame.groups[g];
		for (uint32_t i = group.firstItem; i < group.firstItem + group.itemCount; ++i)
		{
			items.push_back(i);
		}
		GatherCommutingRuns(gathering, items);
		const auto depth = placeOf(group);
		emit(
		    items, [depth](const Item&) { return depth; }, [g](uint32_t) { return g; },
		    group.path == DrawPath::AtOnceAfterLand);
		items.clear();
	}
	emitSorted();
}

std::optional<std::pair<glm::vec3, glm::vec3>> draw::SpriteBox(const Frame& frame)
{
	if (frame.items.empty() ||
	    !std::ranges::all_of(frame.items, [](const Item& item) { return item.kind == ItemKind::Sprite; }))
	{
		return std::nullopt;
	}
	glm::vec3 lowest(std::numeric_limits<float>::max());
	glm::vec3 highest(std::numeric_limits<float>::lowest());
	for (const auto& item : frame.items)
	{
		// The shader moves a corner by half the width and the shift across on one axis, and by half the height and the
		// shift up on a second axis at a right angle. The turn of the two axes does not make the distance longer.
		const auto& sprite = frame.sprites[item.index];
		const float reach = std::abs(sprite.positionHalfWidth.w) + std::abs(sprite.shape.z) + std::abs(sprite.shape.x) +
		                    std::abs(sprite.shape.w);
		const glm::vec3 position(sprite.positionHalfWidth);
		lowest = glm::min(lowest, position - reach);
		highest = glm::max(highest, position + reach);
	}
	return std::pair {lowest, highest};
}

void draw::MeshesWithLearningWords(const Frame& frame, std::vector<uint32_t>& meshes)
{
	meshes.clear();
	for (const auto& group : frame.groups)
	{
		if (group.path != DrawPath::WithLearningWords)
		{
			continue;
		}
		for (uint32_t i = group.firstItem; i < group.firstItem + group.itemCount; ++i)
		{
			if (frame.items[i].kind == ItemKind::Mesh)
			{
				meshes.push_back(frame.items[i].index);
			}
		}
	}
}

void draw::OrderBeforeLand(const Frame& frame, std::vector<Command>& commands, std::vector<uint32_t>& spriteOrder)
{
	commands.clear();
	spriteOrder.clear();
	// Made only when a group is drawn before the land
	OrderLists lists;
	std::optional<Gathering> gathering;
	for (const auto& group : frame.groups)
	{
		if (group.path != DrawPath::BeforeLand)
		{
			continue;
		}
		std::vector<uint32_t> items;
		items.reserve(group.itemCount);
		for (uint32_t i = group.firstItem; i < group.firstItem + group.itemCount; ++i)
		{
			items.push_back(i);
		}
		if (!gathering.has_value())
		{
			gathering.emplace(frame, lists);
		}
		GatherCommutingRuns(*gathering, items);
		for (const auto index : items)
		{
			const auto& item = frame.items[index];
			const uint32_t material = item.kind == ItemKind::Sprite    ? frame.spriteMaterials[item.index]
			                          : item.kind == ItemKind::Chain   ? frame.chains[item.index].material
			                          : item.kind == ItemKind::Surface ? frame.surfaces[item.index].material
			                                                           : 0;
			if (item.kind == ItemKind::Sprite)
			{
				if (!commands.empty() && commands.back().kind == ItemKind::Sprite && commands.back().material == material)
				{
					++commands.back().count;
				}
				else
				{
					commands.push_back({.kind = ItemKind::Sprite,
					                    .first = static_cast<uint32_t>(spriteOrder.size()),
					                    .count = 1,
					                    .material = material,
					                    .depth = 0});
				}
				spriteOrder.push_back(item.index);
				continue;
			}
			commands.push_back({.kind = item.kind, .first = item.index, .count = 1, .material = material, .depth = 0});
		}
	}
}
