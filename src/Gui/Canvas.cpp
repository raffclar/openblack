/*******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "Canvas.h"

#include <cmath>

#include <algorithm>
#include <array>
#include <span>
#include <vector>

#include <bgfx/bgfx.h>
#include <bx/math.h>
#include <glm/common.hpp>

#include "Graphics/AlphaTest.h"
#include "Graphics/GraphicsHandleBgfx.h"
#include "Graphics/RendererInterface.h"
#include "Graphics/ShaderManager.h"
#include "Graphics/ShaderProgram.h"
#include "Graphics/Texture2D.h"
#include "Locator.h"
#include "Visual/RenderPass.h"

using namespace openblack::gui;
using openblack::graphics::RenderPass;

namespace
{
/// Quads are two triangles of their own six vertices. Batches stay well within a transient buffer.
constexpr uint32_t k_MaxBatchVertices = 0x6000;

uint32_t ToAbgr(glm::vec4 colour)
{
	const auto c = glm::clamp(colour, 0.0f, 1.0f) * 255.0f + 0.5f;
	return (static_cast<uint32_t>(c.a) << 24) | (static_cast<uint32_t>(c.b) << 16) | (static_cast<uint32_t>(c.g) << 8) |
	       static_cast<uint32_t>(c.r);
}

bgfx::VertexLayout& GetLayout()
{
	static bgfx::VertexLayout s_Layout = [] {
		bgfx::VertexLayout result;
		result.begin()
		    .add(bgfx::Attrib::Position, 3, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::TexCoord0, 2, bgfx::AttribType::Float)
		    .add(bgfx::Attrib::Color0, 4, bgfx::AttribType::Uint8, true)
		    .end();
		return result;
	}();
	return s_Layout;
}

/// The state of a canvas's draws that blend in a way and test the depth in a way. They never write the depth.
constexpr uint64_t StateOf(Canvas::Blend blend, Canvas::DepthTest depthTest = Canvas::DepthTest::Off)
{
	uint64_t test = 0;
	if (depthTest == Canvas::DepthTest::NearerIsGreater)
	{
		test = BGFX_STATE_DEPTH_TEST_GEQUAL;
	}
	else if (depthTest == Canvas::DepthTest::NearerIsLess)
	{
		test = BGFX_STATE_DEPTH_TEST_LEQUAL;
	}
	const auto mix = blend == Canvas::Blend::Additive
	                     ? BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_ONE,
	                                                      BGFX_STATE_BLEND_ZERO, BGFX_STATE_BLEND_ONE)
	                     : BGFX_STATE_BLEND_FUNC_SEPARATE(BGFX_STATE_BLEND_SRC_ALPHA, BGFX_STATE_BLEND_INV_SRC_ALPHA,
	                                                      BGFX_STATE_BLEND_ONE, BGFX_STATE_BLEND_INV_SRC_ALPHA);
	return BGFX_STATE_WRITE_RGB | BGFX_STATE_WRITE_A | mix | test;
}
} // namespace

Canvas::Canvas(RenderPass view, DepthTest depthTest)
    : _view(view)
    , _depthTest(depthTest)
    , _white(std::make_unique<graphics::Texture2D>("InterfaceWhite"))
{
	static constexpr std::array<uint8_t, 4> k_White = {0xFF, 0xFF, 0xFF, 0xFF};
	_white->Create(1, 1, 1, graphics::TextureFormat::RGBA8, graphics::Wrapping::ClampEdge, graphics::Filter::Nearest,
	               bgfx::copy(k_White.data(), static_cast<uint32_t>(k_White.size())));
	// After a restore of the graphics device the texture gets its white texel again, thus the device keeps no copy
	_white->SetTexelSource([](const auto&) { return std::vector<uint8_t>(k_White.begin(), k_White.end()); });
}

Canvas::~Canvas() = default;

void Canvas::StartBatch(const graphics::Texture2D* texture)
{
	const auto clip = ClipInPixels();
	// A part starts with a batch of its own
	const size_t partStart = _partEnds.empty() ? 0 : _partEnds.back();
	if (_batches.size() == partStart || _batches.back().texture != texture || _batches.back().blend != _blend ||
	    _batches.back().alphaReference != _alphaReference || _batches.back().sortDepth != _sortDepth ||
	    _batches.back().clip != clip || _batches.back().vertexCount + 6 > k_MaxBatchVertices)
	{
		_batches.push_back({.texture = texture,
		                    .blend = _blend,
		                    .alphaReference = _alphaReference,
		                    .firstVertex = static_cast<uint32_t>(_vertices.size()),
		                    .vertexCount = 0,
		                    .sortDepth = _sortDepth,
		                    .clip = clip});
	}
}

void Canvas::Begin(glm::u16vec2 resolution)
{
	_resolution = resolution;
	_vertices.clear();
	_batches.clear();
	_partEnds.clear();
	_submittedBatches = 0;
	_blend = Blend::Alpha;
	_alphaReference = 0;
	_depth = 0.0f;
	_sortDepth = 0;
	_origin = glm::vec2(0.0f);
	_corners = screen_pixels::Corners::AsGiven;
	_clip.reset();
}

void Canvas::SetClip(std::optional<std::array<glm::vec2, 2>> corners) noexcept
{
	if (!corners.has_value())
	{
		_clip.reset();
		return;
	}
	_clip = std::array {corners->at(0) + _origin, corners->at(1) + _origin};
}

std::optional<Canvas::Clip> Canvas::ClipInPixels() const noexcept
{
	if (!_clip.has_value())
	{
		return std::nullopt;
	}
	using screen_pixels::ClipEdge;
	const auto left = ClipEdge(_clip->at(0).x, _corners, _resolution.x);
	const auto top = ClipEdge(_clip->at(0).y, _corners, _resolution.y);
	const auto right = ClipEdge(_clip->at(1).x, _corners, _resolution.x);
	const auto bottom = ClipEdge(_clip->at(1).y, _corners, _resolution.y);
	return Clip {.x = left,
	             .y = top,
	             // NOLINTNEXTLINE(readability-suspicious-call-argument): the argument order is correct
	             .width = static_cast<uint16_t>(std::max(right, left) - left),
	             .height = static_cast<uint16_t>(std::max(bottom, top) - top)};
}

glm::vec2 Canvas::ToTarget(glm::vec2 corner) const noexcept
{
	return screen_pixels::ToTarget(corner + _origin, _corners);
}

void Canvas::DrawQuad(glm::vec2 min, glm::vec2 max, glm::vec2 uvMin, glm::vec2 uvMax, glm::vec4 colour,
                      const graphics::Texture2D* texture)
{
	if (colour.a <= 0.0f || min.x == max.x || min.y == max.y)
	{
		return;
	}
	const auto* drawn = texture != nullptr ? texture : _white.get();
	StartBatch(drawn);
	const auto abgr = ToAbgr(colour);
	min = ToTarget(min);
	max = ToTarget(max);
	const Vertex topLeft {.x = min.x, .y = min.y, .z = _depth, .u = uvMin.x, .v = uvMin.y, .abgr = abgr};
	const Vertex topRight {.x = max.x, .y = min.y, .z = _depth, .u = uvMax.x, .v = uvMin.y, .abgr = abgr};
	const Vertex bottomLeft {.x = min.x, .y = max.y, .z = _depth, .u = uvMin.x, .v = uvMax.y, .abgr = abgr};
	const Vertex bottomRight {.x = max.x, .y = max.y, .z = _depth, .u = uvMax.x, .v = uvMax.y, .abgr = abgr};
	_vertices.insert(_vertices.end(), {topLeft, topRight, bottomRight, topLeft, bottomRight, bottomLeft});
	_batches.back().vertexCount += 6;
}

void Canvas::DrawShape(const std::array<glm::vec2, 4>& corners, const std::array<glm::vec4, 4>& colours)
{
	const auto middle = glm::vec2(0.5f);
	DrawShape(corners, {middle, middle, middle, middle}, colours, nullptr);
}

void Canvas::DrawShape(const std::array<glm::vec2, 4>& corners, const std::array<glm::vec2, 4>& uvs,
                       const std::array<glm::vec4, 4>& colours, const graphics::Texture2D* texture)
{
	const auto* drawn = texture != nullptr ? texture : _white.get();
	StartBatch(drawn);
	std::array<Vertex, 4> vertices {};
	for (size_t i = 0; i < 4; ++i)
	{
		const auto corner = ToTarget(corners.at(i));
		vertices.at(i) = {
		    .x = corner.x, .y = corner.y, .z = _depth, .u = uvs.at(i).x, .v = uvs.at(i).y, .abgr = ToAbgr(colours.at(i))};
	}
	_vertices.insert(_vertices.end(), {vertices[0], vertices[1], vertices[2], vertices[0], vertices[2], vertices[3]});
	_batches.back().vertexCount += 6;
}

void Canvas::DrawLine(glm::ivec2 from, glm::ivec2 to, glm::vec4 colour)
{
	// The pixels of the line are whole pixels of the game's screen, whatever the corners of the draws round it
	const CornersScope corners(*this, screen_pixels::Corners::AsGiven);
	screen_pixels::ForEachLineSpan(from, to, [this, &colour](const screen_pixels::LineSpan& span) {
		DrawQuad(span.first, span.last + 1, {0.0f, 0.0f}, {1.0f, 1.0f}, colour, nullptr);
	});
}

std::array<float, 16> Canvas::Projection() const
{
	std::array<float, 16> projection {};
	bx::mtxOrtho(projection.data(), 0.0f, static_cast<float>(_resolution.x), static_cast<float>(_resolution.y), 0.0f, 0.0f,
	             1.0f, 0.0f, bgfx::getCaps()->homogeneousDepth);
	return projection;
}

void Canvas::End()
{
	const auto view = static_cast<bgfx::ViewId>(_view);
	bgfx::setViewMode(view, bgfx::ViewMode::Sequential);
	bgfx::setViewClear(view, BGFX_CLEAR_NONE);
	bgfx::setViewRect(view, 0, 0, _resolution.x, _resolution.y);
	const auto projection = Projection();
	bgfx::setViewTransform(view, nullptr, projection.data());
	bgfx::touch(view);
	SubmitBatchesBefore(_batches.size());
}

size_t Canvas::EndPart()
{
	_partEnds.push_back(_batches.size());
	return _partEnds.size() - 1;
}

void Canvas::SubmitThrough(size_t part)
{
	if (part < _partEnds.size())
	{
		SubmitBatchesBefore(_partEnds[part]);
	}
}

void Canvas::SubmitBatchesBefore(size_t last)
{
	if (last <= _submittedBatches)
	{
		return;
	}
	const auto first = _submittedBatches;
	_submittedBatches = last;
	const auto projection = Projection();
	const auto view = static_cast<bgfx::ViewId>(_view);

	// In a sorted view the view's own transform is the world camera's, so the draws take the canvas's projection with
	// them
	const auto* shaders = Locator::rendererInterface::value().GetShaderManager();
	const auto* program =
	    shaders != nullptr ? shaders->GetShader(_sortedView.has_value() ? "InterfaceSorted" : "Interface") : nullptr;
	const auto target = _sortedView.has_value() ? static_cast<bgfx::ViewId>(*_sortedView) : view;
	auto& layout = GetLayout();
	for (const auto& batch : std::span(_batches).subspan(first, last - first))
	{
		// A clip with no pixels hides the batch. The renderer reads a scissor with no area as no scissor.
		if (batch.clip.has_value() && (batch.clip->width == 0 || batch.clip->height == 0))
		{
			continue;
		}
		if (bgfx::getAvailTransientVertexBuffer(batch.vertexCount, layout) < batch.vertexCount)
		{
			break;
		}
		bgfx::TransientVertexBuffer vertices;
		bgfx::allocTransientVertexBuffer(&vertices, batch.vertexCount, layout);
		std::copy_n(_vertices.begin() + batch.firstVertex, batch.vertexCount, reinterpret_cast<Vertex*>(vertices.data));
		bgfx::setVertexBuffer(0, &vertices);
		program->SetTextureSampler("s_texture", 0, *batch.texture);
		bgfx::setState(StateOf(batch.blend, _depthTest));
		const auto alphaReference = graphics::alpha_test::Uniform(batch.alphaReference);
		program->SetUniformValue("u_alphaTestRef", alphaReference.data());
		if (batch.clip.has_value())
		{
			bgfx::setScissor(batch.clip->x, batch.clip->y, batch.clip->width, batch.clip->height);
		}
		if (_sortedView.has_value())
		{
			program->SetUniformValue("u_canvasProjection", projection.data());
		}
		program->Submit(target, batch.sortDepth);
	}
}

void Canvas::WarmUp(RenderPass view, DepthTest depthTest, bool sorted)
{
	// One triangle with its corners in one place, for each way to blend
	constexpr std::array k_Blends {Blend::Alpha, Blend::Additive};
	constexpr uint32_t k_Corners = 3;
	const auto* shaders = Locator::rendererInterface::value().GetShaderManager();
	const auto* program = shaders != nullptr ? shaders->GetShader(sorted ? "InterfaceSorted" : "Interface") : nullptr;
	auto& layout = GetLayout();
	const std::array<float, 16> noProjection {};
	const auto noAlphaTest = graphics::alpha_test::Uniform(0);
	for (const auto blend : k_Blends)
	{
		if (bgfx::getAvailTransientVertexBuffer(k_Corners, layout) < k_Corners)
		{
			return;
		}
		bgfx::TransientVertexBuffer vertices;
		bgfx::allocTransientVertexBuffer(&vertices, k_Corners, layout);
		std::fill_n(reinterpret_cast<Vertex*>(vertices.data), k_Corners, Vertex {});
		bgfx::setVertexBuffer(0, &vertices);
		bgfx::setState(StateOf(blend, depthTest));
		program->SetUniformValue("u_alphaTestRef", noAlphaTest.data());
		if (sorted)
		{
			program->SetUniformValue("u_canvasProjection", noProjection.data());
		}
		program->Submit(static_cast<bgfx::ViewId>(view));
	}
}
