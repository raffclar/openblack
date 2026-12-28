/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "TempleScrolls.h"

#include <cmath>

#include <algorithm>
#include <optional>
#include <string>
#include <utility>

#include <PackFile.h>
#include <entt/core/hashed_string.hpp>
#include <fmt/format.h>
#include <glm/geometric.hpp>

#include "3D/L3DMesh.h"
#include "3D/L3DSubMesh.h"
#include "3D/LowResolutionTextures.h"
#include "3D/TempleScroll.h"
#include "Common/MachineClock.h"
#include "EngineConfig.h"
#include "Graphics/GraphicsDeviceInterface.h"
#include "Gui/GameFont.h"
#include "Gui/TextDatabase.h"
#include "Input/KeyRebinding.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"
#include "Sound/GameSoundEffects.h"
#include "Sound/SoundId.h"
#include "Sound/SoundRequestInterface.h"
#include "Temple/SaveGameRoomRules.h"

using namespace openblack;

namespace
{
/// Each room's scrolls: the room, its mesh, the scroll's submesh (the rooms find them by name, whatever the case) and
/// the text written on it
struct ScrollPlace
{
	TempleRoom room;
	std::string_view mesh;
	std::string_view subMesh;
	TempleScrolls::Content content;
};
constexpr std::array k_ScrollPlaces {
    ScrollPlace {TempleRoom::Main, "main", "LH_Scroll_World", TempleScrolls::Content::World},
    ScrollPlace {TempleRoom::CreatureCave, "creature", "LH_SCROLL_CREATURE", TempleScrolls::Content::CreatureAttributes},
    ScrollPlace {TempleRoom::CreatureCave, "creature", "LH_SCROLL_FIGHT", TempleScrolls::Content::CreatureActions},
    ScrollPlace {TempleRoom::CreatureCave, "creature", "LH_SCROLL_LIKES", TempleScrolls::Content::CreatureMind},
    ScrollPlace {TempleRoom::CreatureCave, "creature", "LH_SCROLL_MAGIC", TempleScrolls::Content::CreatureMiracles},
    ScrollPlace {TempleRoom::Challenge, "challenge", "LH_Scroll_Challenge", TempleScrolls::Content::Challenge},
    ScrollPlace {TempleRoom::SaveGame, "savegame", "LH_Scroll_Savegame", TempleScrolls::Content::SaveGame},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB01", TempleScrolls::Content::LibraryStaff},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB02", TempleScrolls::Content::LibraryControl},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB03", TempleScrolls::Content::LibraryCreature},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB04", TempleScrolls::Content::LibraryVillageLife},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB05", TempleScrolls::Content::LibraryMiracles},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB06", TempleScrolls::Content::LibraryDidYouKnow},
    ScrollPlace {TempleRoom::Credits, "credits", "LH_SCROLL_LIB07", TempleScrolls::Content::LibraryHistory},
};

/// The library's first scroll, the people who made the game
constexpr std::array<std::u16string_view, 36> k_Staff {
    u"Aaron Ludlow",    u"Alex Evans",          u"Andy Bass",         u"Andy Robson",      u"Catherine Tutton",
    u"Cathy Campos",    u"Christian Bravery",   u"Claire Hedley",     u"Daniel Deptford",  u"Eric Bailey",
    u"Georg Backer",    u"Giles Jermy",         u"James Leach",       u"Jamie Durrant",    u"Janice Nussey",
    u"Jason Hutchens",  u"Jean-Claude Cottier", u"Jeremy Chatelaine", u"Joe Borthwick",    u"Jonty Barnes",
    u"Ken Malcolm",     u"Mark Healey",         u"Mark Webley",       u"Nathan Smethurst", u"Oliver Purkiss",
    u"Paul McLaughlin", u"Paul Nettleton",      u"Pete Hawley",       u"Peter Molyneux",   u"Richard Evans",
    u"Russell Shaw",    u"Scawen Roberts",      u"Steve Jackson",     u"Steve Lawrie",     u"Thomas Barnet-Lamb",
    u"Tim Rance",
};

/// The squeaks of a scroll turning, InGame.sad 54 to 59, one picked by the time
constexpr std::array k_Squeaks {
    audio::SoundId::G_ScrollSqueak_01, audio::SoundId::G_ScrollSqueak_02, audio::SoundId::G_ScrollSqueak_03,
    audio::SoundId::G_ScrollSqueak_04, audio::SoundId::G_ScrollSqueak_05, audio::SoundId::G_ScrollSqueak_06,
};

bool SameName(std::string_view a, std::string_view b)
{
	return std::ranges::equal(a, b, [](char x, char y) {
		return std::tolower(static_cast<unsigned char>(x)) == std::tolower(static_cast<unsigned char>(y));
	});
}

/// swprintf with the conversions the save game room's texts have: "%i", "%d" and "%.2d"
std::u16string Format(std::u16string_view format, std::initializer_list<int32_t> values)
{
	std::u16string result;
	const auto* value = values.begin();
	for (size_t i = 0; i < format.size(); ++i)
	{
		if (format[i] != u'%' || i + 1 >= format.size())
		{
			result += format[i];
			continue;
		}
		size_t digits = 0;
		size_t j = i + 1;
		if (format[j] == u'.' && j + 2 < format.size())
		{
			digits = static_cast<size_t>(format[j + 1] - u'0');
			j += 2;
		}
		if ((format[j] == u'i' || format[j] == u'd') && value != values.end())
		{
			auto number = std::to_string(std::abs(*value));
			if (number.size() < digits)
			{
				number.insert(0, digits - number.size(), '0');
			}
			result += gui::ToUtf16((*value < 0 ? "-" : "") + number);
			++value;
			i = j;
		}
		else
		{
			result += format[i];
		}
	}
	return result;
}
} // namespace

TempleScrolls::TempleScrolls(const gui::TextDatabase& texts, const gui::GameFont& font, std::vector<uint8_t> parchment)
    : _texts(texts)
    , _font(font)
    , _parchment(std::move(parchment))
{
}

TempleScrolls::~TempleScrolls()
{
	if (Locator::graphicsDevice::has_value())
	{
		Locator::graphicsDevice::value().GetDataGivers().Remove(this);
	}
	for (auto& scroll : _scrolls)
	{
		if (scroll.texture)
		{
			Locator::graphicsDevice::value().Destroy(*scroll.texture);
		}
	}
}

TempleScrolls::KeptTextures::~KeptTextures()
{
	for (const auto& entry : _entries)
	{
		if (entry.has_value())
		{
			Locator::graphicsDevice::value().Destroy(entry->texture);
		}
	}
}

TempleScrolls::KeptTextures::KeptTextures(KeptTextures&& other) noexcept
    : _entries(std::exchange(other._entries, {}))
{
}

TempleScrolls::KeptTextures& TempleScrolls::KeptTextures::operator=(KeptTextures&& other) noexcept
{
	if (this != &other)
	{
		[[maybe_unused]] const KeptTextures old(std::move(*this));
		_entries = std::exchange(other._entries, {});
	}
	return *this;
}

TempleScrolls::KeptTextures TempleScrolls::TakeTextures()
{
	KeptTextures kept;
	const uint16_t side = _halfSize ? low_resolution_textures::k_HalfSide : TempleScrollTexture::k_Size;
	for (auto& scroll : _scrolls)
	{
		auto& entry = kept._entries.emplace_back();
		if (scroll.texture.has_value())
		{
			entry = KeptTextures::Entry {.texture = *scroll.texture,
			                             .side = side,
			                             .drawn = scroll.drawn,
			                             .textHeight = scroll.textHeight,
			                             .restores = Locator::graphicsDevice::value().GetDataGivers().Restores()};
			scroll.texture.reset();
			scroll.drawn.reset();
		}
	}
	return kept;
}

void TempleScrolls::Create(const Facts& facts, KeptTextures kept, const temple_scrolls::KeptScrolls& keptScrolls)
{
	// The text of the save game room's scroll stays where the last frame that drew the room put it
	_saveGameInFront = keptScrolls.saveGameInFront;
	_saveGameDrawnInFront = false;
	auto& meshes = Locator::resources::value().GetMeshes();
	_halfSize = Locator::config::has_value() && Locator::config::value().detail.lowResTextures;
	const uint16_t side = _halfSize ? low_resolution_textures::k_HalfSide : TempleScrollTexture::k_Size;
	for (const auto& place : k_ScrollPlaces)
	{
		Scroll scroll {.room = place.room, .content = place.content, .subMesh = std::nullopt, .texture = std::nullopt};
		// Each scroll stays turned as far as the player left it, also when its text is now shorter
		scroll.position = keptScrolls.PositionOf(place.content);
		const entt::id_type meshId = entt::hashed_string(fmt::format("temple/interior/{}_l3d", place.mesh).c_str()).value();
		if (meshes.Contains(meshId))
		{
			const auto& subMeshes = meshes.Handle(meshId)->GetSubMeshes();
			for (uint32_t i = 0; i < subMeshes.size(); ++i)
			{
				if (SameName(subMeshes[i]->GetName(), place.subMesh))
				{
					scroll.subMesh = i;
					const auto& frame = subMeshes[i]->GetFrame();
					scroll.frame = frame.toMesh;
					scroll.min = frame.min;
					scroll.max = frame.max;
					break;
				}
			}
		}
		// The texture of an earlier visit, when it has the size the scroll needs now
		const auto index = _scrolls.size();
		if (scroll.subMesh.has_value() && index < kept._entries.size() && kept._entries[index].has_value() &&
		    kept._entries[index]->side == side)
		{
			scroll.texture = kept._entries[index]->texture;
			// After a restore of the graphics device the texture has no texels, thus the scroll writes it again
			if (kept._entries[index]->restores == Locator::graphicsDevice::value().GetDataGivers().Restores())
			{
				scroll.drawn = kept._entries[index]->drawn;
			}
			// The height of the text it shows, as the write of that text gave it
			if (scroll.drawn.has_value() && scroll.drawn->text.has_value())
			{
				scroll.textHeight = kept._entries[index]->textHeight;
			}
			kept._entries[index].reset();
		}
		else if (scroll.subMesh.has_value())
		{
			// A texture in memory, 256 texels square, or 128 at the lowest detail levels, 16 bits a texel
			const auto& device = Locator::graphicsDevice::value();
			scroll.texture =
			    device.CreateTexture2D(side, side, 1, graphics::TextureFormat::BGRA4, graphics::texture_flags::k_None, nullptr);
			device.SetName(*scroll.texture, fmt::format("Scroll {}", place.subMesh));
			// The scrolls write the texels again after a restore of the graphics device, thus the device keeps no copy
			device.SetTexelsGivenAgain(*scroll.texture);
		}
		_scrolls.push_back(scroll);
	}
	for (auto& scroll : _scrolls)
	{
		Redraw(scroll, facts);
	}
	Locator::graphicsDevice::value().GetDataGivers().Add(this, [this](resources::Rereads&) { PaintAgain(); });
}

temple_scrolls::KeptScrolls TempleScrolls::GetKeptScrolls() const
{
	temple_scrolls::KeptScrolls kept {.positions = {}, .saveGameInFront = _saveGameInFront};
	for (const auto& scroll : _scrolls)
	{
		kept.SetPosition(scroll.content, scroll.position);
	}
	return kept;
}

void TempleScrolls::PaintAgain()
{
	for (const auto& scroll : _scrolls)
	{
		if (scroll.texture && scroll.drawn.has_value())
		{
			Paint(scroll, *scroll.drawn);
		}
	}
}

void TempleScrolls::Rewrite(Content content, const Facts& facts)
{
	for (auto& scroll : _scrolls)
	{
		if (scroll.content == content)
		{
			Redraw(scroll, facts);
		}
	}
}

void TempleScrolls::Redraw(Scroll& scroll, const Facts& facts)
{
	if (!scroll.texture)
	{
		return;
	}
	const bool textInFront = IsTextInFront(scroll);
	constexpr uint16_t k_FullSide = TempleScrollTexture::k_Size;
	// The texture already shows what the scroll is written with now, so the same texels are not made again
	Drawn drawn {.text = Write(scroll.content, _texts, _font, facts, _historyStart),
	             .position = scroll.position,
	             .textInFront = textInFront,
	             .side = _halfSize ? low_resolution_textures::k_HalfSide : k_FullSide};
	if (scroll.drawn == drawn)
	{
		return;
	}
	if (const auto height = Paint(scroll, drawn); height.has_value())
	{
		scroll.textHeight = *height;
	}
	scroll.drawn = std::move(drawn);
}

std::optional<uint32_t> TempleScrolls::Paint(const Scroll& scroll, const Drawn& drawn)
{
	constexpr uint16_t k_FullSide = TempleScrollTexture::k_Size;
	std::vector<uint16_t> texels(static_cast<size_t>(k_FullSide) * k_FullSide);
	std::optional<uint32_t> textHeight;
	if (const auto& written = drawn.text; written.has_value())
	{
		textHeight = TempleScrollTexture::Draw(texels, _parchment, *written, static_cast<uint32_t>(drawn.position), _font,
		                                       !drawn.textInFront);
	}
	else
	{
		// TODO(raffclar): A scroll its room leaves unwritten keeps what the game made its texture from: 128 KiB of the
		// game's own memory after the texture's name, read as texels. It is the parchment here.
		TempleScrollTexture::Draw(texels, _parchment, u"", 0, _font);
	}
	// At the lowest detail levels, each texel of the texture is the mean of a two by two square of the full text
	uint16_t side = TempleScrollTexture::k_Size;
	if (_halfSize)
	{
		if (auto half = low_resolution_textures::HalveByMean4444(texels, side))
		{
			texels = std::move(*half);
			side = low_resolution_textures::k_HalfSide;
		}
	}
	const auto& device = Locator::graphicsDevice::value();
	device.UpdateTexture2D(*scroll.texture, 0, glm::u16vec2(0, 0), glm::u16vec2(side, side),
	                       device.Copy(texels.data(), static_cast<uint32_t>(texels.size() * sizeof(texels[0]))));
	return textHeight;
}

TempleScrolls::Focus TempleScrolls::LookAt(size_t index, const Facts& facts)
{
	// The room's camera looks at the middle of the scroll's box from 30 units back along its frame's x axis
	if (_focused != index)
	{
		if (_focused.has_value() && _focusedText)
		{
			// The scroll looked at before is written on its texture again
			_focusedText = false;
			Redraw(_scrolls[*_focused], facts);
		}
		_focused = index;
	}
	const auto& scroll = _scrolls[index];
	const auto middle = (scroll.min + scroll.max) * 0.5f;
	return {
	    .position = glm::vec3(scroll.frame * glm::vec4(middle + glm::vec3(-30.0f, 0.0f, 0.0f), 1.0f)),
	    .lookAt = glm::vec3(scroll.frame * glm::vec4(middle, 1.0f)),
	};
}

std::optional<TempleScrolls::Focus> TempleScrolls::LookAt(TempleRoom room, size_t place, const Facts& facts)
{
	size_t found = 0;
	for (size_t i = 0; i < _scrolls.size(); ++i)
	{
		if (_scrolls[i].room != room || !_scrolls[i].texture)
		{
			continue;
		}
		if (found++ == place)
		{
			return LookAt(i, facts);
		}
	}
	return std::nullopt;
}

bool TempleScrolls::Hold(bool pressed, float mouseY, const std::optional<TempleCursorHit>& hit, const Facts& facts,
                         std::optional<Focus>& focus)
{
	const bool pressing = pressed && !_wasPressed;
	_wasPressed = pressed;
	if (pressing && hit.has_value() && hit->subMesh.has_value())
	{
		for (size_t i = 0; i < _scrolls.size(); ++i)
		{
			const auto& scroll = _scrolls[i];
			if (scroll.room == hit->room && scroll.subMesh == hit->subMesh && scroll.texture)
			{
				_held = i;
				_heldMouseY = mouseY;
				_squeaked = false;
				focus = LookAt(i, facts);
				break;
			}
		}
	}
	if (!pressed)
	{
		_held.reset();
		return false;
	}
	if (!_held.has_value())
	{
		return false;
	}

	// The scroll turns by as many texels as the mouse moves pixels, its text following the mouse
	auto& scroll = _scrolls[*_held];
	const auto delta = static_cast<int32_t>(mouseY) - static_cast<int32_t>(_heldMouseY);
	_heldMouseY = mouseY;
	if (delta == 0)
	{
		_squeaked = false;
		return true;
	}
	const auto previous = scroll.position;
	const auto rule = temple_scrolls::DragRuleOf(scroll.content);
	const auto from = std::ranges::find(_scrolls, rule.from, &Scroll::content);
	const auto& source = from != _scrolls.end() ? *from : scroll;
	scroll.position =
	    TempleScrollTexture::ClampPosition(rule.followsMouse ? source.position - delta : source.position, source.textHeight);
	Redraw(scroll, facts);
	if (Squeaks(_squeaked, scroll.position != previous))
	{
		if (Locator::sounds::has_value())
		{
			const auto ticks = machine_clock::Ticks();
			const auto squeak = k_Squeaks.at(static_cast<size_t>(ticks % static_cast<int64_t>(k_Squeaks.size())));
			// A squeak does not start again while it plays
			audio::StartGameSoundEffect(static_cast<entt::id_type>(squeak), {.voicePlayType = pack::AudioBankLoop::Once});
		}
	}
	return true;
}

void TempleScrolls::SetFocus(float zoom, const Facts& facts)
{
	if (!_focused.has_value())
	{
		return;
	}
	// In the creature's room and the main room, the text goes in front of the scroll once the camera is over half way
	// to it, and back on the texture when it is back under half way, when the camera no longer looks at it
	const bool textInFront = zoom > 0.5f;
	// While the camera is close to the story history, its first line stays between the newest and the oldest line
	if (textInFront && _scrolls[*_focused].content == Content::LibraryHistory)
	{
		_historyStart = help::ClampStoryStart(_historyStart, facts.history != nullptr ? facts.history->Count() : 0);
	}
	if (textInFront != _focusedText)
	{
		_focusedText = textInFront;
		Redraw(_scrolls[*_focused], facts);
		if (!textInFront)
		{
			_focused.reset();
		}
	}
}

void TempleScrolls::TurnHistory(help::StoryTurn turn, const Facts& facts)
{
	switch (turn)
	{
	case help::StoryTurn::Previous:
		++_historyStart;
		break;
	case help::StoryTurn::Next:
		--_historyStart;
		break;
	case help::StoryTurn::Latest:
		_historyStart = 0;
		break;
	}
	_historyStart = help::ClampStoryStart(_historyStart, facts.history != nullptr ? facts.history->Count() : 0);
}

bool TempleScrolls::IsWrittenInFront(Content content) const
{
	return std::ranges::any_of(
	    _scrolls, [this, content](const Scroll& scroll) { return scroll.content == content && IsDrawnInFront(scroll); });
}

bool TempleScrolls::IsFocused(const Scroll& scroll) const
{
	return _focusedText && _focused.has_value() && &_scrolls[*_focused] == &scroll;
}

bool TempleScrolls::IsTextInFront(const Scroll& scroll) const
{
	return scroll.content == Content::SaveGame ? _saveGameInFront : IsFocused(scroll);
}

bool TempleScrolls::IsDrawnInFront(const Scroll& scroll) const
{
	return scroll.content == Content::SaveGame ? _saveGameDrawnInFront : IsFocused(scroll);
}

void TempleScrolls::StepSaveGameRoom(bool roomDrawn, float closeness, const Facts& facts)
{
	// The room changes its scroll only in the frames that it draws
	if (!roomDrawn)
	{
		_saveGameDrawnInFront = false;
		return;
	}
	const auto step = temple::save_game_room::StepScrollSwitch(_saveGameInFront, closeness);
	_saveGameDrawnInFront = step.drawInFront;
	if (step.drawInFront)
	{
		// The texture of the scroll has no text while the text is in front of it
		Rewrite(Content::SaveGame, facts);
	}
	_saveGameInFront = step.inFrontAfter;
	if (step.writeOnTexture)
	{
		Rewrite(Content::SaveGame, facts);
	}
}

std::optional<TempleScrolls::Content> TempleScrolls::GetFocusedContent() const
{
	return _focused.has_value() ? std::optional(_scrolls.at(*_focused).content) : std::nullopt;
}

bool TempleScrolls::IsControl(TempleRoom room, uint32_t subMesh) const
{
	return std::ranges::any_of(
	    _scrolls, [room, subMesh](const Scroll& scroll) { return scroll.room == room && scroll.subMesh == subMesh; });
}

std::vector<TempleScrolls::Control> TempleScrolls::GetControls(TempleRoom room) const
{
	std::vector<Control> controls;
	for (size_t i = 0; i < _scrolls.size(); ++i)
	{
		if (_scrolls[i].room == room && _scrolls[i].subMesh.has_value())
		{
			controls.push_back({.subMesh = *_scrolls[i].subMesh, .focused = _focused == i});
		}
	}
	return controls;
}

std::vector<TempleSubMeshTexture> TempleScrolls::GetTextures(TempleRoom room) const
{
	std::vector<TempleSubMeshTexture> textures;
	for (const auto& scroll : _scrolls)
	{
		if (scroll.room == room && scroll.subMesh.has_value() && scroll.texture.has_value())
		{
			textures.push_back({*scroll.subMesh, *scroll.texture});
		}
	}
	return textures;
}

std::optional<TempleScrolls::Layout> TempleScrolls::FocusedLayout(const Scroll& scroll)
{
	// The scroll's submesh gives the text's frame: its axes made unit long, its y and z axes turned round, at the
	// middle of the scroll's box. The texture's 237 texels across fit the box's depth along z and its 255 down its
	// height along y.
	TextFrame frame;
	std::array<float, 3> lengths {};
	for (size_t i = 0; i < 3; ++i)
	{
		const auto axis = glm::vec3(scroll.frame[static_cast<glm::length_t>(i)]);
		lengths.at(i) = glm::length(axis);
		frame.axes.at(i) = lengths.at(i) > 0.0f ? axis / lengths.at(i) : axis;
	}
	frame.axes[1] = -frame.axes[1];
	frame.axes[2] = -frame.axes[2];
	frame.origin = glm::vec3(scroll.frame * glm::vec4((scroll.min + scroll.max) * 0.5f, 1.0f));
	const float across = std::abs(scroll.max.z - scroll.min.z) * lengths[2] / ((256.0f / 237.0f) * 256.0f);
	const float down = std::abs(scroll.max.y - scroll.min.y) * lengths[1] / ((256.0f / 255.0f) * 256.0f);
	if (down <= 0.0f)
	{
		return std::nullopt;
	}
	return Layout {.frame = frame, .across = across, .down = down};
}

void TempleScrolls::AppendFocusedPictures(std::vector<temple::scroll_pictures::WorldPicture>& pictures,
                                          const Facts& facts) const
{
	for (const auto& scroll : _scrolls)
	{
		if (IsDrawnInFront(scroll))
		{
			AppendPicturesOf(scroll, pictures, facts);
		}
	}
}

void TempleScrolls::AppendPicturesOf(const Scroll& scroll, std::vector<temple::scroll_pictures::WorldPicture>& pictures,
                                     const Facts& facts) const
{
	const auto layout = FocusedLayout(scroll);
	if (!layout.has_value())
	{
		return;
	}
	const auto text = Write(scroll.content, _texts, _font, facts, _historyStart);
	if (!text.has_value())
	{
		return;
	}
	const auto& frame = layout->frame;
	const float across = layout->across;
	const float down = layout->down;
	constexpr float k_Middle = static_cast<float>(TempleScrollTexture::k_Size) * 0.5f;
	constexpr auto k_Line = static_cast<float>(TempleScrollTexture::k_LineHeight);
	// A point of the texture, in texels from its top left, in the world
	const auto at = [&frame, across, down](float x, float y) {
		return frame.origin + (frame.axes[2] * ((x - k_Middle) * across)) + (frame.axes[1] * ((y - k_Middle) * down));
	};
	TempleScrollTexture::LayOut(
	    *text, static_cast<uint32_t>(scroll.position), _font,
	    [](std::u16string_view, float, float, TempleScrollTexture::Ink) {},
	    [&](const TempleScrollTexture::PictureLine& line) {
		    if (line.y < -k_Line || line.y > static_cast<float>(TempleScrollTexture::k_Size))
		    {
			    return;
		    }
		    using Kind = temple::scroll_pictures::WorldPicture::Kind;
		    const auto top = at(line.lastX, line.y);
		    pictures.push_back({
		        .kind = line.marker == TempleScrollText::k_Gesture ? Kind::Gesture : Kind::Control,
		        .number = line.number,
		        .lineTop = top,
		        .lineBelow = top + (frame.axes[1] * (k_Line * down)),
		        .textureTopLeft = at(0.0f, 0.0f),
		        .textureBottomRight = at(2.0f * k_Middle, 2.0f * k_Middle),
		    });
	    });
}

void TempleScrolls::AppendFocusedText(std::vector<OrientedTextVertex>& vertices, const Facts& facts) const
{
	for (const auto& scroll : _scrolls)
	{
		if (IsDrawnInFront(scroll))
		{
			AppendTextOf(scroll, vertices, facts);
		}
	}
}

void TempleScrolls::AppendTextOf(const Scroll& scroll, std::vector<OrientedTextVertex>& vertices, const Facts& facts) const
{
	const auto text = Write(scroll.content, _texts, _font, facts, _historyStart);
	if (!text.has_value())
	{
		return;
	}
	const auto layout = FocusedLayout(scroll);
	if (!layout.has_value())
	{
		return;
	}
	const auto& frame = layout->frame;
	const float across = layout->across;
	const float down = layout->down;
	const float size = static_cast<float>(TempleScrollTexture::k_LineHeight) * down;
	const float stretch = TempleScrollTexture::k_Stretch * across / down;
	constexpr float k_Size = TempleScrollTexture::k_Size;
	constexpr float k_Middle = k_Size * 0.5f;
	const auto write = [&](std::u16string_view line, float x, float y, TempleScrollTexture::Ink ink) {
		if (y < -static_cast<float>(TempleScrollTexture::k_LineHeight) || y > k_Size)
		{
			return;
		}
		// The text is laid along the frame's z axis and down its y, 0.7 units in front: the shadow a texel down and
		// right, then the yellow, or in Creature Isle the white of the tyke's lines
		AppendOrientedText(vertices, _font, frame, 2, 1, line,
		                   {(x - k_Middle + 1.0f) * across, ((y - k_Middle) * down) + down, -0.7f}, size, stretch,
		                   {0, 0, 0, 255});
		const glm::u8vec4 colour =
		    ink == TempleScrollTexture::Ink::Tyke ? glm::u8vec4 {255, 255, 255, 255} : glm::u8vec4 {255, 255, 0, 255};
		AppendOrientedText(vertices, _font, frame, 2, 1, line, {(x - k_Middle) * across, (y - k_Middle) * down, -0.7f}, size,
		                   stretch, colour);
	};
	TempleScrollTexture::LayOut(*text, static_cast<uint32_t>(scroll.position), _font, write);
}

TempleScrolls::Facts TempleScrolls::Facts::Mock()
{
	// The temple fills in the facts from the game: the statistics of the world, the challenges, the saved games, the
	// creature, the tips and the story history
	Facts facts;
	CreatureFacts creature;
	creature.name = u"Ape";
	creature.age = 3;
	creature.health = 87;
	creature.energy = 64;
	creature.strength = 42;
	creature.fatness = 35;
	creature.exhaustion = 18;
	creature.dehydration = 22;
	creature.poo = 40;
	creature.alignment = 0.3f;
	creature.warmth = 0.1f;
	creature.illness = 0.1f;
	creature.tallies = {5, 12, 1, 2, 1, 8, 3};
	creature.actions = {{2, true}, {3, false}, {4, true}, {5, false}, {6, true}};
	creature.desires = {
	    {"HELP_TEXT_ROOM_PERSONALITY_GREEDY", 6},        {"HELP_TEXT_ROOM_PERSONALITY_LETHARGIC", 8},
	    {"HELP_TEXT_ROOM_PERSONALITY_COMPASSIONATE", 2}, {"HELP_TEXT_ROOM_PERSONALITY_TERRIFIED", 1},
	    {"HELP_TEXT_ROOM_PERSONALITY_PLAYFUL", 4},
	};
	creature.opinionOfGod = 0.3f;
	creature.known = {0, 1, 2, 3};
	creature.fightBalance = 0.2f;
	creature.miracles = {
	    {903, 12, 1, 12.0f},
	    {904, 9, 2, 9.0f},
	    {910, 97, 9, 97.0f},
	};
	facts.creature = creature;
	return facts;
}

std::optional<std::u16string> TempleScrolls::Write(Content content, const gui::TextDatabase& texts, const gui::GameFont& font,
                                                   const Facts& facts, int32_t historyStart)
{
	TempleScrollText text(font);
	const auto get = [&texts](std::string_view name) { return texts.Get(name); };
	// The help that names one of the game's controls tells its key and mouse input
	std::vector<std::u16string> controlWords;
	controlWords.reserve(facts.bindings.size());
	for (const auto& binding : facts.bindings)
	{
		const auto mouse = input::rebinding::MouseTextName(binding.mouse);
		controlWords.push_back(TempleScrollText::ControlWords(input::rebinding::ChordName(binding.key),
		                                                      mouse.empty() ? std::u16string_view() : get(mouse)));
	}
	text.SetControlWords(std::move(controlWords));
	// A help text by its number, empty when there is none
	const auto helpText = [&texts, &get](uint32_t number) {
		const auto names = texts.GetHelpNames();
		return number < names.size() ? get(names[number]) : std::u16string_view();
	};
	const auto number = [&](std::string_view name, int32_t value) { text.Add(TempleScrollText::WithNumber(get(name), value)); };
	const auto named = [&](std::string_view name, std::u16string_view value) {
		text.Add(TempleScrollText::WithString(get(name), value));
	};
	// The game's seven texts for an alignment, from totally evil to angelic
	const auto alignment = [&](float value) {
		const auto n = std::clamp(static_cast<int32_t>((value + 1.0f) * 0.5f * 6.9999995f), 0, 6);
		return get(fmt::format("HELP_TEXT_ALIGNMENT_{:02}", n + 1));
	};
	// The game's five texts for how much attention, from 0
	const auto howMuch = [&](int32_t level) {
		return get(fmt::format("HELP_TEXT_HOW_MUCH_{:02}", std::clamp(level, 0, 4) + 1));
	};
	const auto* creature = facts.creature ? &*facts.creature : nullptr;

	switch (content)
	{
	case Content::World: // The main room's scroll
	{
		text.Add(get("HELP_TEXT_ROOM_WORLD_TITLE"));
		text.AddNewLine();
		number("HELP_TEXT_ROOM_TOTAL_POPULATION", facts.population);
		number("HELP_TEXT_ROOM_PERCENT_OF_POPULATION_BELIEVE_IN_YOU", facts.believersPercent);
		number("HELP_TEXT_ROOM_PERCENT_OF_POPULATION_THAT_ARE_MALE", facts.malePercent);
		text.AddNewLine();
		number("HELP_TEXT_ROOM_NUMBER_OF_DEATHS_IN_YOUR_REGION", facts.deaths);
		number("HELP_TEXT_ROOM_NUMBER_OF_BIRTHS_IN_YOUR_REGION", facts.births);
		// "%s: %i" of the pause screen's statistic
		text.Add(std::u16string(get("HELP_TEXT_PAUSE_STATS_108")) + u": " + gui::ToUtf16(std::to_string(facts.sacrifices)));
		text.AddNewLine();
		number("HELP_TEXT_ROOM_NUMBER_OF_BUILDINGS_BUILT", facts.buildings);
		number("HELP_TEXT_ROOM_NUMBER_OF_WONDERS_BUILT", facts.wonders);
		text.AddNewLine();
		number("HELP_TEXT_ROOM_NUMBER_OF_DISCIPLES", facts.disciples);
		// Protectors aren't listed
		constexpr std::array<std::string_view, 8> k_Disciples {
		    "HELP_TEXT_ROOM_NUMBER_OF_BUILDERS",  "HELP_TEXT_ROOM_NUMBER_OF_BREEDERS",  "HELP_TEXT_ROOM_NUMBER_OF_FISHERMEN",
		    "HELP_TEXT_ROOM_NUMBER_OF_FARMERS",   "HELP_TEXT_ROOM_NUMBER_OF_FORESTERS", "HELP_TEXT_ROOM_NUMBER_OF_MISSIONARIES",
		    "HELP_TEXT_ROOM_NUMBER_OF_CRAFTSMEN", "HELP_TEXT_ROOM_NUMBER_OF_TRADERS",
		};
		for (size_t i = 0; i < k_Disciples.size(); ++i)
		{
			number(k_Disciples.at(i), facts.discipleKinds.at(i));
		}
		text.End();
		break;
	}
	case Content::CreatureAttributes: // The creature's room's scroll of the creature's attributes
	{
		text.Add(get("HELP_TEXT_ROOM_CREATURE_SCROLL_TITLE"));
		text.AddNewLine();
		// The lines of the creature, or blank lines without one. The tyke has the same lines.
		const auto attributes = [&](const CreatureFacts* about) {
			const auto line = [&](const auto& write) {
				if (about != nullptr)
				{
					write(*about);
				}
				else
				{
					text.AddNewLine();
				}
			};
			line([&](const CreatureFacts& c) { named("HELP_TEXT_ROOM_CREATURE_SCROLL_NAME", c.name); });
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_AGE", c.age); });
			text.AddNewLine();
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_HEALTH", c.health); });
			line([&](const CreatureFacts& c) { named("HELP_TEXT_ROOM_CREATURE_SCROLL_ALIGNMENT", alignment(c.alignment)); });
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_ENERGY", c.energy); });
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_STRENGTH", c.strength); });
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_FATNESS", c.fatness); });
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_EXHAUSTION", c.exhaustion); });
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_DEHYDRATION", c.dehydration); });
			line([&](const CreatureFacts& c) {
				const auto n = std::clamp(static_cast<int32_t>((c.warmth + 1.0f) * 0.5f * 5.0f), 0, 4);
				named("HELP_TEXT_ROOM_CREATURE_SCROLL_WARMTH", get(fmt::format("HELP_TEXT_HOW_WARM_{:02}", n + 1)));
			});
			line([&](const CreatureFacts& c) {
				named("HELP_TEXT_ROOM_CREATURE_SCROLL_ILLNESS",
				      get(fmt::format("HELP_TEXT_HOW_ILL_{:02}", temple_scrolls::IllnessText(c.illness) + 1)));
			});
			line([&](const CreatureFacts& c) {
				named("HELP_TEXT_ROOM_CREATURE_SCROLL_SPELLS_RECEIVED",
				      c.miracleApplied ? get(fmt::format("HELP_TEXT_CREATURE_RECEIVED_SPELL_{:02}", *c.miracleApplied + 1))
				                       : get("HELP_TEXT_DIALOG_ADDITION_101"));
			});
			line([&](const CreatureFacts& c) { number("HELP_TEXT_ROOM_CREATURE_SCROLL_AMOUNTOFPOO", c.poo); });
			text.AddNewLine();
			constexpr std::array<std::string_view, 7> k_Tallies {
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFPEOPLEKILLED",
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFANIMALSKILLED",
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFCREATURESKILLED",
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFBATTLESFOUGHT",
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFBATTLESWON",
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFPOOS",
			    "HELP_TEXT_ROOM_CREATURE_SCROLL_NUMBEROFMUSHROOMSEATEN",
			};
			for (size_t i = 0; i < k_Tallies.size(); ++i)
			{
				line([&](const CreatureFacts& c) { number(k_Tallies.at(i), c.tallies.at(i)); });
			}
		};
		attributes(creature);
		// In Creature Isle, the lines of the creature's first tyke follow, with no title. A blank line comes before and
		// after the mark of the tyke's colour.
		if (creature != nullptr && facts.tyke.has_value())
		{
			text.AddNewLine();
			text.Add(TempleScrollText::k_TykeInk);
			text.AddNewLine();
			attributes(&*facts.tyke);
		}
		text.End();
		break;
	}
	case Content::CreatureActions: // The actions the creature has learnt, only for the player's creature
		if (creature == nullptr)
		{
			return std::nullopt;
		}
		text.Add(get("HELP_TEXT_ROOM_ACTIONS_LEARNT_SCROLL_TITLE"));
		text.AddNewLine();
		// What it has learnt of taking food from the fields, the totem, the village store, fishing and dancing, or how
		// to teach it. Creature Isle tells of building first.
		for (const auto& action : creature->actions)
		{
			text.Add(get(action.known ? fmt::format("HELP_TEXT_CREATURE_LESSON_LEARN_NORMAL_ACTION_{:02}", action.text)
			                          : fmt::format("HELP_TEXT_CREATURE_LESSON_HASNT_LEARN_NORMAL_ACTION_{:02}", action.text)));
			text.AddNewLine();
		}
		// In Creature Isle, the same actions of the creature's first tyke follow, after the mark of the tyke's colour.
		// The mark has no new line after it.
		if (facts.tyke.has_value())
		{
			text.Add(TempleScrollText::k_TykeInk);
			for (const auto& action : facts.tyke->actions)
			{
				text.Add(get(action.known ? fmt::format("HELP_TEXT_TYKE_LESSON_LEARN_NORMAL_ACTION_{:02}", action.text)
				                          : fmt::format("HELP_TEXT_TYKE_LESSON_HASNT_LEARN_NORMAL_ACTION_{:02}", action.text)));
				text.AddNewLine();
			}
		}
		text.End();
		break;
	case Content::CreatureMind: // The creature's personality, only for the player's creature
		if (creature == nullptr)
		{
			return std::nullopt;
		}
		text.Add(get("HELP_TEXT_ROOM_LIKES_SCROLL_TITLE"));
		text.AddNewLine();
		for (const auto& desire : creature->desires)
		{
			named(desire.text, get(fmt::format("HELP_TEXT_CREATURE_ATTITUDE_{:02}", std::clamp(desire.attitude, 0, 9) + 1)));
		}
		text.AddNewLine();
		if (creature->opinionOfGod)
		{
			named("HELP_TEXT_ROOM_PERSONALITY_ATTITUDE_TO_PLAYER", alignment(*creature->opinionOfGod));
		}
		named("HELP_TEXT_ROOM_PERSONALITY_HOW_MUCH_ATTENTION_PLAYER_HAS_GIVEN_ME", howMuch(creature->attention));
		if (creature->knowsGodsDesire)
		{
			// Always "I want to impress somebody.", whatever the desire
			named("HELP_TEXT_ROOM_PERSONALITY_PERCEIVED_PLAYER_DESIRE",
			      get("HELP_TEXT_CREATURE_CURRENT_DESIRE_FIRST_PERSON_01"));
		}
		text.AddNewLine();
		if (creature->tellsOpinionsOfCreatures)
		{
			for (const auto& known : creature->creatures)
			{
				named("HELP_TEXT_ROOM_PERSONALITY_ATTITUDE_TO_CREATURE_START", known.name);
				named("HELP_TEXT_ROOM_PERSONALITY_ATTITUDE_TO_CREATURE_END", alignment(known.opinion));
				if (known.attention)
				{
					named("HELP_TEXT_ROOM_PERSONALITY_ATTITUDE_TO_CREATURE_HOW_WELL_I_KNOW_HIM", howMuch(*known.attention));
				}
			}
			text.AddNewLine();
		}
		number("HELP_TEXT_ROOM_PERSONALITY_BELIEFS_ABOUT_CREATURES", creature->known[0]);
		number("HELP_TEXT_ROOM_PERSONALITY_BELIEFS_ABOUT_CITADELS", creature->known[1]);
		number("HELP_TEXT_ROOM_PERSONALITY_BELIEFS_ABOUT_FLOCKS", creature->known[2]);
		number("HELP_TEXT_ROOM_PERSONALITY_BELIEFS_ABOUT_FORESTS", creature->known[3]);
		// The game doesn't end this scroll's text, which reads the same
		break;
	case Content::CreatureMiracles: // The miracles the creature has learnt
		text.Add(get("HELP_TEXT_ROOM_MAGIC_SCROLL_TITLE"));
		text.AddNewLine();
		if (creature != nullptr)
		{
			const auto miracles = [&](const CreatureFacts& about) {
				for (const auto& miracle : about.miracles)
				{
					text.Add(helpText(miracle.text));
					text.Add(gui::ToUtf16(fmt::format("{}%", miracle.percent)));
					text.AddNewLine();
				}
			};
			miracles(*creature);
			// In Creature Isle, the miracles of the creature's first tyke follow, after a blank line and the mark of the
			// tyke's colour. Each line has the text for a tyke.
			if (facts.tyke.has_value())
			{
				text.AddNewLine();
				text.Add(TempleScrollText::k_TykeInk);
				miracles(*facts.tyke);
			}
		}
		text.End();
		break;
	case Content::Challenge: // The challenge room's scroll
		text.Add(get("HELP_TEXT_ROOM_CHALLENGE_TITLE"));
		text.AddNewLine();
		number("HELP_TEXT_ROOM_CHALLENGE_LIST_NUMBER_OF_DISCOVERED_CHALLENGES", facts.challengesDiscovered);
		number("HELP_TEXT_ROOM_CHALLENGE_LIST_NUMBER_OF_COMPLETED_CHALLENGES", facts.challengesCompleted);
		text.AddNewLine();
		// A challenge with no title (text 0) adds no line
		for (const auto challenge : facts.challenges)
		{
			if (challenge != 0)
			{
				text.Add(helpText(challenge));
			}
		}
		text.End();
		break;
	case Content::SaveGame: // The save game room's scroll
	{
		text.Add(get("HELP_TEXT_ROOM_SAVEGAME_TITLE"));
		text.AddNewLine();
		const auto seconds = static_cast<int32_t>(facts.timePlayed.count());
		text.Add(Format(get("HELP_TEXT_DIALOG_ADDITION_136"), {seconds / 3600, (seconds / 60) % 60, seconds % 60}));
		text.Add(Format(get("HELP_TEXT_DIALOG_ADDITION_119"), {facts.saveCount}));
		text.Add(Format(get("HELP_TEXT_DIALOG_ADDITION_84"), {facts.loadCount}));
		text.AddNewLine();
		for (const auto& saved : facts.savedGames)
		{
			text.Add(saved.date);
			text.Add(saved.name.empty() ? get("HELP_TEXT_NONAME_SAVED_GAME_01") : std::u16string_view {saved.name});
			text.AddNewLine();
		}
		text.End();
		break;
	}
	case Content::LibraryStaff:
		for (const auto name : k_Staff)
		{
			text.Add(name);
		}
		text.End();
		break;
	case Content::LibraryControl:     // The library's help on getting about
	case Content::LibraryCreature:    // on the creature
	case Content::LibraryVillageLife: // on village life
	case Content::LibraryMiracles:    // on miracles
	case Content::LibraryDidYouKnow:  // and its "did you know"s
	{
		constexpr std::array<std::string_view, 5> k_Titles {
		    "HELP_TEXT_LIBRARY_ROOM_02", "HELP_TEXT_LIBRARY_ROOM_03", "HELP_TEXT_LIBRARY_ROOM_04",
		    "HELP_TEXT_LIBRARY_ROOM_05", "HELP_TEXT_LIBRARY_ROOM_06",
		};
		const auto kind = static_cast<size_t>(content) - static_cast<size_t>(Content::LibraryControl);
		text.Add(get(k_Titles.at(kind)));
		text.AddNewLine();
		for (const auto help : facts.libraryHelp.at(kind))
		{
			text.Add(helpText(help));
			text.AddNewLine();
		}
		text.End();
		break;
	}
	case Content::LibraryHistory: // The story so far
		text.Add(get("HELP_TEXT_LIBRARY_ROOM_07"));
		text.AddNewLine();
		// Five lines from the first line. A line before the newest line tells how many lines ago it was said. Then
		// comes who said it, the words without their number, and two blank lines.
		for (int32_t i = 0; i < k_HistoryLinesShown && facts.history != nullptr; ++i)
		{
			const auto back = historyStart + i;
			const auto line = facts.history->Back(back);
			if (!line.has_value())
			{
				continue;
			}
			if (back > 0)
			{
				text.Add(Format(get("HELP_TEXT_DIALOG_ADDITION_06"), {back}));
			}
			text.Add(get(help::StoryCaption(line->narrator)));
			text.AddNewLine();
			text.Add(helpText(line->text));
			text.AddNewLine();
			text.AddNewLine();
		}
		text.End();
		break;
	}
	return text.GetText();
}
