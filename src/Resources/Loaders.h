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

#include <filesystem>
#include <functional>
#include <queue>
#include <span>
#include <string>

#include <PackFile.h>

#include "3D/CameraPath.h"
#include "3D/FilmCameraPath.h"
#include "3D/L3DAnim.h"
#include "3D/L3DSubMesh.h"
#include "3D/Light.h"
#include "Creature/CreatureMind.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureSkin.h"
#include "Level.h"
#include "Sound/LoadedSound.h"
#include "Sound/ScriptMusic.h"
#include "StreamedArt.h"
#include "Visual/TexelDepth.h"

namespace openblack
{
class Bitmap16B;
class LandLightPalette;
} // namespace openblack

namespace openblack::graphics
{
class L3DMesh;
struct PreparedL3DMesh;
class Texture2D;
enum class Wrapping : uint8_t;
} // namespace openblack::graphics

namespace openblack::l3d
{
class L3DFile;
}

namespace openblack::psys
{
struct ParticleFile;
struct StackedBitmap;
} // namespace openblack::psys

namespace openblack::edt
{
class EDTFile;
} // namespace openblack::edt

namespace openblack::exc
{
class EXCFile;
} // namespace openblack::exc

namespace openblack::dance
{
struct DanceFile;
struct DanceShapeFile;
} // namespace openblack::dance
namespace openblack::hnd
{
struct HNDFile;
} // namespace openblack::hnd
namespace openblack::bink
{
class BinkFile;
} // namespace openblack::bink

namespace openblack::gestures
{
class GestureFile;
}

namespace openblack::pack
{
struct AudioBankSampleHeader;
struct G3DTexture;
} // namespace openblack::pack

namespace openblack::help::spirits
{
struct AdvisorModel;
}

namespace openblack::physics
{
class MaterialTable;
}

namespace openblack::gui::land_thumbnail
{
struct LandThumbnail;
}

namespace openblack::land_mask
{
struct LandMask;
}

namespace openblack::audio::clip_sounds
{
class ClipSoundTable;
}

namespace openblack::resources
{

template <typename Resource>
struct BaseLoader
{
	using result_type = std::shared_ptr<Resource>;
	using ResourceType = Resource;
	struct FromBufferTag
	{
	};
	struct FromDiskTag
	{
	};
};

struct L3DLoader final: BaseLoader<graphics::L3DMesh>
{
	/// From a file already read, as a mesh whose vertices and skins can be changed after
	struct FromDynamicFileTag
	{
	};

	[[nodiscard]] result_type operator()(FromBufferTag, const std::string& debugName, const std::vector<uint8_t>& data) const;
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
	[[nodiscard]] result_type operator()(FromDynamicFileTag, const std::string& debugName, const l3d::L3DFile& file) const;
	/// Made while the game runs from triangles of another model, drawn with its skins (a broken building's)
	struct FromMadeTag
	{
	};
	[[nodiscard]] result_type operator()(FromMadeTag, const std::string& debugName, const graphics::L3DMesh& skinSource,
	                                     std::span<const std::vector<graphics::L3DSubMesh::MadePrimitive>> subMeshes) const;
	/// From a file already read, drawn with the skins of another model (which must outlive it) as they change
	struct FromFileWithSkinsOfTag
	{
	};
	[[nodiscard]] result_type operator()(FromFileWithSkinsOfTag, const std::string& debugName, const l3d::L3DFile& file,
	                                     const graphics::L3DMesh& skinSource) const;
	/// From a load that another thread prepared from a file already read, as a mesh whose vertices and skins can be
	/// changed after. Only the objects on the graphics device are made here.
	struct FromPreparedDynamicTag
	{
	};
	[[nodiscard]] result_type operator()(FromPreparedDynamicTag, const std::string& debugName,
	                                     graphics::PreparedL3DMesh prepared) const;
	/// As FromPreparedDynamicTag, but the prepared load stays as it is, so that more meshes can load from it
	struct FromSharedPreparedDynamicTag
	{
	};
	[[nodiscard]] result_type operator()(FromSharedPreparedDynamicTag, const std::string& debugName,
	                                     const graphics::PreparedL3DMesh& prepared) const;
	/// A mesh that the cache keeps already under another id, which the two ids share. No new object is made.
	struct FromSharedTag
	{
	};
	[[nodiscard]] result_type operator()(FromSharedTag, std::shared_ptr<graphics::L3DMesh> shared) const;
};

/// The data of an L3D file, .l3d or zipped .zzz, for what changes meshes on the CPU
struct L3DFileLoader final: BaseLoader<l3d::L3DFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
	/// A copy of a file made in the game, such as a blended mesh
	struct FromFileTag
	{
	};
	[[nodiscard]] result_type operator()(FromFileTag, const l3d::L3DFile& file) const;
	/// A copy of a file made in the game that another thread made already
	struct FromCopyTag
	{
	};
	[[nodiscard]] result_type operator()(FromCopyTag, std::shared_ptr<l3d::L3DFile> copy) const;
};

/// A 16 bit image, .16B
struct Bitmap16BLoader final: BaseLoader<Bitmap16B>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// The sounds placed on the people's, animals' and birds' clips, from Data/SmallSounds.SAS; none when there is no file
struct ClipSoundsLoader final: BaseLoader<audio::clip_sounds::ClipSoundTable>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
	struct EmptyTag
	{
	};
	[[nodiscard]] result_type operator()(EmptyTag) const;
};

/// The times of a music bank that the world uses: its cues and the frames of sound in its chunks. A bank that does not
/// read has no chunks, so its music never plays in the world.
struct MusicTimingLoader final: BaseLoader<audio::MusicTiming>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
	struct EmptyTag
	{
	};
	[[nodiscard]] result_type operator()(EmptyTag) const;
};

/// The physics materials of Data/PhysicsConstants.txt; every row zero when there is no file
struct PhysicsMaterialsLoader final: BaseLoader<physics::MaterialTable>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
	/// No file to read: every material is zero, as the game's are without one
	struct EmptyTag
	{
	};
	[[nodiscard]] result_type operator()(EmptyTag) const;
};

struct LandLightPaletteLoader final: BaseLoader<LandLightPalette>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

struct Texture2DLoader final: BaseLoader<graphics::Texture2D>
{
	struct FromPackTag
	{
	};

	/// A texture of colours with its alpha from the file beside it, "<name>a.raw", kept four bits a channel as the game
	/// keeps every texture it loads with an alpha
	struct FromDiskWithAlphaTag
	{
	};

	/// A texture of layers, each a square 16-bit bitmap file of 5 bits a colour
	struct FromBitmapLayersTag
	{
	};
	/// A change to the texels of a 16-bit bitmap, with its width and height
	using BitmapStep = std::function<void(std::span<uint16_t>, uint32_t, uint32_t)>;

	/// A texture of layers from the PNG pictures of the optional sky pack in a folder, 8 bits for each channel. The load
	/// fails with an exception when a picture is missing or has a bad size.
	struct FromSkyPackTag
	{
	};

	/// A square raw file at half its size, as the lowest detail levels load it: the texel at the start of each two by two
	/// square. A file of another size loads at its full size. After a restore of the graphics device the texture reads
	/// the file again and halves it again.
	struct FromDiskHalvedTag
	{
	};

	/// The bytes of a square raw file that the game made, as with FromBufferTag. The texture keeps the bytes and gives
	/// its texels again from them after a restore of the graphics device.
	struct FromMadeTag
	{
	};

	/// The bytes of a raw file that the game reads itself, such as a sheet that it paints symbols into. The result is no
	/// picture on the graphics device: it only keeps the bytes of the file as its texels (GetTexels).
	struct FromDiskKeptTag
	{
	};

	/// The small stand-in that a streamed texture shows until it arrives (see streamed_art::StandInTexels)
	struct StandInTag
	{
	};

	[[nodiscard]] result_type operator()(StandInTag, streamed_art::TextureKind kind) const;
	[[nodiscard]] result_type operator()(FromPackTag, const std::string& name, const pack::G3DTexture& g3dTexture) const;
	/// @param eachPicture a step that the loader does on each picture after it reads the picture, with the width and the
	/// height of the picture. An empty step keeps the pictures as the files give them.
	[[nodiscard]] result_type operator()(FromBitmapLayersTag, const std::string& name,
	                                     std::span<const std::filesystem::path> layerPaths, uint16_t side,
	                                     const BitmapStep& eachPicture = {}) const;
	[[nodiscard]] result_type operator()(FromSkyPackTag, const std::string& name, const std::filesystem::path& folder) const;
	/// A square raw file of one or three bytes a texel
	/// @param depth the bits a channel the texture keeps, as the game keeps the file (texel_depth::DepthOf)
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& rawTexturePath,
	                                     graphics::texel_depth::Depth depth = graphics::texel_depth::Depth::Full) const;
	[[nodiscard]] result_type operator()(FromDiskHalvedTag, const std::filesystem::path& rawTexturePath,
	                                     graphics::texel_depth::Depth depth) const;
	[[nodiscard]] result_type operator()(FromDiskWithAlphaTag, const std::filesystem::path& rawTexturePath,
	                                     const std::filesystem::path& alphaPath, uint16_t side, bool halve = false) const;
	[[nodiscard]] result_type operator()(FromDiskKeptTag, const std::filesystem::path& rawTexturePath) const;
	/// As above, with what the texture does at its edges. The other load repeats the texture.
	[[nodiscard]] result_type operator()(FromDiskWithAlphaTag, const std::filesystem::path& rawTexturePath,
	                                     const std::filesystem::path& alphaPath, uint16_t side, bool halve,
	                                     graphics::Wrapping wrapping) const;
	/// The bytes of a square raw file that the game made, as a raw file on the disk with the same name is loaded
	[[nodiscard]] result_type operator()(FromBufferTag, const std::string& name, std::vector<uint8_t> data,
	                                     graphics::texel_depth::Depth depth) const;
	[[nodiscard]] result_type operator()(FromMadeTag, const std::string& name, std::vector<uint8_t> data,
	                                     graphics::texel_depth::Depth depth) const;
};

struct L3DAnimLoader final: BaseLoader<L3DAnim>
{
	[[nodiscard]] result_type operator()(FromBufferTag, const std::vector<uint8_t>& data) const;
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

struct LevelLoader final: BaseLoader<Level>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path, Level::LandType landType) const;
};

struct CreatureMindLoader final: BaseLoader<creature::CreatureMind>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& creatureMindPath) const;
};

/// What moves a species' body, from the Creature block of its .cbn file. The species' meshes are read from
/// meshDirectory for where its eyes sit; the animations are named by the creature spec file in specDirectory.
struct CreatureRigLoader final: BaseLoader<creature::CreatureRig>
{
	/// \param femaleMesh The file of the mesh of a female creature with the bones of this species, or an empty path
	[[nodiscard]] result_type operator()(FromBufferTag, const std::vector<uint8_t>& block,
	                                     const std::filesystem::path& specDirectory, const std::filesystem::path& meshDirectory,
	                                     const std::filesystem::path& femaleMesh = {}) const;
};

/// What creatures' tattoos and marks are painted with, read from raw images: the tattoo designs from the atlas of
/// players' symbols, the fresh and old damage atlases with their alphas, and the tattoo palette
struct CreatureSkinArtLoader final: BaseLoader<creature_skin::Art>
{
	struct Paths
	{
		/// The symbols the game ships with, which the tattoos are cut from whatever symbol the players have chosen
		std::filesystem::path symbols;
		std::filesystem::path freshDamage;
		std::filesystem::path freshDamageAlpha;
		std::filesystem::path oldDamage;
		std::filesystem::path oldDamageAlpha;
		std::filesystem::path palette;
		/// The player's own pictures, which take the places of their designs
		creature_tattoo::Pictures pictures;
		/// At the lowest detail levels the game keeps the designs from an atlas at half its size
		bool lowDetail {false};
	};
	[[nodiscard]] result_type operator()(FromDiskTag, const Paths& paths) const;
};

struct SoundLoader final: BaseLoader<audio::Sound>
{
	[[nodiscard]] result_type operator()(FromBufferTag, const pack::AudioBankSampleHeader& header,
	                                     const std::vector<std::vector<uint8_t>>& buffer) const;

	/// What the load of a sample of a sound bank keeps
	enum class BankSample : uint8_t
	{
		/// The bytes of the sample, which the first play decodes
		Bytes,
		/// The bytes and the decoded sound, so that the first play does not decode
		Decoded,
		/// Only the length of the sample, for a world that plays no sound (see audio::KeepLengthOnly)
		Length,
	};
	/// A sample of a sound bank read from the bank's file, from where the bank's wave data starts plus the sample's
	/// offset
	struct FromBankFileTag
	{
	};
	[[nodiscard]] result_type operator()(FromBankFileTag, const std::filesystem::path& bank, uint64_t waveData,
	                                     const pack::AudioBankSampleHeader& header, BankSample keep) const;
};

struct LightLoader final: BaseLoader<Lights>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// A particle effect file by its name in a folder: <name>.txt when there is one, else the compressed <name>_txt.zzz
struct ParticleFileLoader final: BaseLoader<psys::ParticleFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& directory, const std::string& name) const;
};

/// A particle light map: a file of frames of pitch by pitch texels of `channels` bytes, laid out in a grid
struct ParticleBitmapLoader final: BaseLoader<psys::StackedBitmap>
{
	struct Layout
	{
		int pitch;
		int channels;
		int framesInFile;
		int framesInUse;
	};
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path, const Layout& layout) const;
};

/// A Bink video, .bik: its container, whose frames are decoded as it plays. None when it can't be read
struct VideoLoader final: BaseLoader<bink::BinkFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// The templates the hand's drawn gestures are matched against
struct GestureTemplatesLoader final: BaseLoader<gestures::GestureFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// The camera editor's file of the scripts' numbered cameras and tracks
struct CameraEditLoader final: BaseLoader<edt::EDTFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// A land's camera zones, from the files under Data/Zones
struct CameraZoneLoader final: BaseLoader<exc::EXCFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// A dance's choreography, from the files under the scripts' Dance folder
struct DanceFileLoader final: BaseLoader<dance::DanceFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// A shape that dancers stand in, from the .dan files of the Data folder
struct DanceShapeLoader final: BaseLoader<dance::DanceShapeFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// A hand demonstration, from the files under Data/HandDemo
struct HandDemoLoader final: BaseLoader<hnd::HNDFile>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// The thumbnail of a network land from its ".thm" file, painted as the game paints it. Null when the file is not a
/// thumbnail.
struct LandThumbnailLoader final: BaseLoader<gui::land_thumbnail::LandThumbnail>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// The mask of a land from its ".raw" file. Null when the file does not have the size of a mask.
struct LandMaskLoader final: BaseLoader<land_mask::LandMask>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// An advisor from its .hd file: the file, its skeleton and its mesh
struct AdvisorModelLoader final: BaseLoader<help::spirits::AdvisorModel>
{
	[[nodiscard]] result_type operator()(FromBufferTag, const std::string& debugName, const std::vector<uint8_t>& data) const;
};

struct CameraPathLoader final: BaseLoader<CameraPath>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};

/// A film's camera path from its .cm2 file
struct FilmCameraPathLoader final: BaseLoader<FilmCameraPath>
{
	[[nodiscard]] result_type operator()(FromDiskTag, const std::filesystem::path& path) const;
};
} // namespace openblack::resources
