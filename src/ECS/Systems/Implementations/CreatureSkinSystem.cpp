/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "CreatureSkinSystem.h"

#include <algorithm>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include <L3DFile.h>
#include <entt/core/hashed_string.hpp>
#include <spdlog/spdlog.h>

#include "3D/CreatureBody.h"
#include "3D/L3DSkinTexels.h"
#include "3D/TempleInteriorInterface.h"
#include "Commands/PlayerCommands.h"
#include "Creature/CreatureRig.h"
#include "Creature/CreatureSkin.h"
#include "ECS/Archetypes/CreatureArchetype.h"
#include "ECS/Components/Creature.h"
#include "ECS/Components/CreatureBody.h"
#include "ECS/Components/CreatureCopy.h"
#include "ECS/Components/CreatureSkin.h"
#include "ECS/Components/FemaleCreature.h"
#include "ECS/Components/Player.h"
#include "ECS/DrawnRegistry.h"
#include "ECS/Registry.h"
#include "ECS/SkinPaintThreads.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "EngineConfig.h"
#include "FileSystem/FileSystemInterface.h"
#include "Input/LocalPlayer.h"
#include "Locator.h"
#include "Resources/ResourcesInterface.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
using openblack::creature::CreatureRig;

namespace
{
/// The file of a creature mesh, for the texels of its skins. The game loads the files behind the loading screen. If a
/// file is not loaded, this function reads it the first time that a skin of it is painted.
const l3d::L3DFile* MeshFile(const std::string& name)
{
	if (name.empty())
	{
		return nullptr;
	}
	auto& files = Locator::resources::value().GetL3DFiles();
	const auto id = creature_skin::MeshFileId(name);
	if (!files.Contains(id))
	{
		auto& fileSystem = Locator::filesystem::value();
		const auto path = fileSystem.GetPath<filesystem::Path::CreatureMesh>() / (name + ".l3d");
		try
		{
			files.Load(id, resources::L3DFileLoader::FromDiskTag {}, path);
		}
		catch (std::exception& err)
		{
			SPDLOG_LOGGER_ERROR(spdlog::get("game"), "Can't read the skins of {}: {}", path.string(), err.what());
			return nullptr;
		}
	}
	return &*files.Handle(id);
}

/// The texels of a skin of a creature mesh as the game loads them: at half size at the two lowest detail levels
std::vector<uint16_t> TexelsOf(const l3d::L3DFile& file, const l3d::L3DTexture& skin, bool lowResolution)
{
	return l3d_skin::LoadedTexels({reinterpret_cast<const uint16_t*>(skin.texels.data()), skin.texels.size()},
	                              static_cast<uint32_t>(file.GetHeader().flags), lowResolution);
}

/// The skins as the body is drawn: the base mesh's, and the evil or good mesh's it is blended towards, the base's
/// where the species has none
struct SkinSources
{
	const l3d::L3DFile* base;
	const l3d::L3DFile* variant;
	entt::id_type baseId;
	entt::id_type variantId;
};

std::optional<SkinSources> SourcesOf(const CreatureRig& rig, bool female, float evilGood)
{
	// A female creature has one mesh for all its looks, thus its skin does not blend
	if (const auto id = creature_skin::MeshFileId(creature::k_FemaleMeshName);
	    female && Locator::resources::value().GetL3DFiles().Contains(id))
	{
		const auto* own = &*Locator::resources::value().GetL3DFiles().Handle(id);
		return SkinSources {.base = own, .variant = own, .baseId = id, .variantId = id};
	}
	const auto variantMesh = evilGood < 0.0f ? CreatureRig::Mesh::Evil : CreatureRig::Mesh::Good;
	const auto& baseName = rig.meshNames.at(static_cast<size_t>(CreatureRig::Mesh::Base));
	const auto& variantName = rig.meshNames.at(static_cast<size_t>(variantMesh));
	const auto* base = MeshFile(baseName);
	if (base == nullptr)
	{
		return std::nullopt;
	}
	const auto* variant = rig.hasMesh.at(static_cast<size_t>(variantMesh)) ? MeshFile(variantName) : nullptr;
	return SkinSources {
	    .base = base,
	    .variant = variant != nullptr ? variant : base,
	    .baseId = entt::hashed_string(baseName.c_str()).value(),
	    .variantId = entt::hashed_string((variant != nullptr ? variantName : baseName).c_str()).value(),
	};
}

/// The colour of the painted skin under a point of the eyes
std::optional<glm::u8vec3> ColourAtPoint(const CreatureSkin& skin, const CreatureRig::EyePoint* point)
{
	if (point == nullptr)
	{
		return std::nullopt;
	}
	const auto painted = std::ranges::find(skin.skins, point->skinId, &CreatureSkin::Skin::id);
	if (painted == skin.skins.end())
	{
		return std::nullopt;
	}
	return creature_skin::ColourAt(painted->texels, point->skinPoint);
}

/// The colour of the painted skin under the point of the eyelids
std::optional<glm::u8vec3> LidColourOf(const CreatureSkin& skin, const std::optional<CreatureRig::Eyes>& eyes)
{
	return ColourAtPoint(skin, eyes.has_value() ? eyes->LidColourPoint() : nullptr);
}

/// The colour of the painted skin under the first eye
std::optional<glm::u8vec3> EyeColourOf(const CreatureSkin& skin, const std::optional<CreatureRig::Eyes>& eyes)
{
	const auto* point = eyes.has_value() && eyes->points[0].enabled ? eyes->points.data() : nullptr;
	return ColourAtPoint(skin, point);
}

/// The eyelids of a body take the colour of its painted skin. A body without a colour keeps the colour that it has.
void ShowLidColour(const CreatureSkin& skin, CreatureEyes& eyes)
{
	if (skin.lidColour.has_value())
	{
		eyes.lidColour = glm::vec3(*skin.lidColour) / 255.0f;
	}
}

/// Paints one skin. The paint reads only the job and the art, and writes only the skin of the job. Thus the paints of a
/// frame can run on different threads at the same time.
void Paint(const CreatureSkinSystem::PaintJob& job, const creature_skin::Art* art, bool lowResolution)
{
	auto& skin = *job.skin;
	// A paint that reads the same sources as the paint that made the texels gives the same texels. The skins keep them.
	auto sources = creature_skin::SourcesOfPaint(job.rigId, job.wanted.baseMesh, job.wanted.variantMesh, job.wanted.weight,
	                                             lowResolution, art != nullptr, *job.tattoos, job.masks, job.marks->marks);
	if (skin.paintedFrom == sources)
	{
		skin.painted = job.wanted;
		return;
	}
	const auto& base = *job.base;
	const auto& variantFile = *job.variant;
	const auto& rig = *job.rig;
	const auto& baseSkins = base.GetSkins();
	const auto& variantSkins = variantFile.GetSkins();
	std::vector<uint32_t> baseOrder;
	std::vector<uint32_t> variantOrder;
	std::ranges::transform(baseSkins, std::back_inserter(baseOrder), &l3d::L3DTexture::id);
	std::ranges::transform(variantSkins, std::back_inserter(variantOrder), &l3d::L3DTexture::id);

	// A skin whose texels change takes the next revision. A paint that changes no texels keeps the revision, so the
	// renderer does not take up the same texels again.
	const auto nextRevision = skin.revision + 1;
	bool changed = false;
	skin.skins.resize(baseSkins.size());
	for (size_t i = 0; i < baseSkins.size(); ++i)
	{
		const auto& baseSkin = baseSkins[i];
		auto& painted = skin.skins[i];
		const auto baseTexels = TexelsOf(base, baseSkin, lowResolution);
		std::vector<uint16_t> texels(baseTexels.size());
		// A neutral creature, or one whose evil or good mesh lacks the skin, starts from its base skin
		std::vector<uint16_t> variant;
		if (job.variant != job.base)
		{
			if (const auto paired = creature_skin::PairedSkin(baseOrder, variantOrder, baseSkin.id); paired.has_value())
			{
				const auto found = std::ranges::find(variantSkins, *paired, &l3d::L3DTexture::id);
				if (found != variantSkins.end())
				{
					variant = TexelsOf(variantFile, *found, lowResolution);
				}
			}
		}
		creature_skin::Compose(texels, baseTexels, variant, job.wanted.weight,
		                       {.skinIndex = static_cast<uint8_t>(i),
		                        .tattoos = *job.tattoos,
		                        .sites = rig.tattooSites,
		                        .marks = job.marks->marks,
		                        .art = art,
		                        .masks = job.masks});
		const bool newId = painted.id != baseSkin.id;
		painted.id = baseSkin.id;
		if (creature_skin::KeepIfChanged(painted.texels, texels) || newId)
		{
			painted.revision = nextRevision;
			changed = true;
		}
	}
	skin.lidColour = LidColourOf(skin, rig.EyesOf(job.female));
	skin.eyeColour = EyeColourOf(skin, rig.EyesOf(job.female));
	if (changed)
	{
		skin.revision = nextRevision;
	}
	skin.painted = job.wanted;
	skin.paintedFrom = std::move(sources);
}
/// The entity of the player that a creature belongs to. A creature of nobody's uses the masks of the local player.
std::optional<entt::entity> PlayerEntityOf(const ecs::Registry& registry, PlayerNames owner)
{
	const auto local = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	const auto wanted = owner == PlayerNames::NEUTRAL ? local : owner;
	std::optional<entt::entity> found;
	registry.Each<const Player>([&found, wanted](entt::entity entity, const Player& player) {
		if (player.name == wanted)
		{
			found = entity;
		}
	});
	return found;
}

const creature_tattoo::Masks* MasksOf(const ecs::Registry& registry, PlayerNames owner)
{
	const auto player = PlayerEntityOf(registry, owner);
	const auto* masks = player.has_value() ? registry.TryGet<const TattooMasks>(*player) : nullptr;
	return masks != nullptr ? &masks->masks : nullptr;
}

/// The tattoos that a creature's skin shows. The tattoos being edited come first. Then a creature of the local player,
/// or any creature while the player is in the temple, shows the tattoos of the local player's creature.
const creature_tattoo::Slots& ShownTattoos(const ecs::Registry& registry, PlayerNames owner, const CreatureTattoos& own,
                                           const CreatureTattoos& body)
{
	if (own.shown.has_value())
	{
		return *own.shown;
	}
	if (Locator::playerSystem::has_value())
	{
		const auto& players = Locator::playerSystem::value();
		const auto local =
		    (Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE);
		const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
		if (owner == local || inTemple)
		{
			if (const auto primary = players.GetPrimaryCreature(local); primary.has_value())
			{
				if (const auto* tattoos = registry.TryGet<const CreatureTattoos>(*primary))
				{
					return tattoos->shown.has_value() ? *tattoos->shown : tattoos->slots;
				}
			}
		}
	}
	return body.shown.has_value() ? *body.shown : body.slots;
}

/// The tattoos that the skin of a copy with looks of its own shows. The tattoos being edited come first. Else, while the
/// player is in the temple, the copy shows the tattoos of the local player's creature. At other times it shows none: the
/// copy has no creature of its own.
const creature_tattoo::Slots& ShownTattoosOfCopy(const ecs::Registry& registry, const CreatureTattoos& own)
{
	static const creature_tattoo::Slots k_None {};
	if (own.shown.has_value())
	{
		return *own.shown;
	}
	const bool inTemple = Locator::temple::has_value() && Locator::temple::value().Active();
	if (!inTemple || !Locator::playerSystem::has_value())
	{
		return k_None;
	}
	const auto local = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	if (const auto primary = Locator::playerSystem::value().GetPrimaryCreature(local); primary.has_value())
	{
		if (const auto* tattoos = registry.TryGet<const CreatureTattoos>(*primary))
		{
			return tattoos->shown.has_value() ? *tattoos->shown : tattoos->slots;
		}
	}
	return k_None;
}

/// Adds a paint of the skin of a body of a species with an evil to good value when what it shows has changed. This
/// function can load the mesh files of the species, so only the main thread calls it.
void CollectIfChanged(std::vector<CreatureSkinSystem::PaintJob>& jobs, CreatureSkin& skin, CreatureType species, bool female,
                      float evilGood, const creature_tattoo::Slots& tattoos, uint32_t tattooRevision,
                      const creature_tattoo::Masks* masks, const CreatureMarks& marks, const creature_skin::Art* art)
{
	const auto& rigs = Locator::resources::value().GetCreatureRigs();
	const auto rigId = creature::GetRigId(species);
	if (!rigs.Contains(rigId))
	{
		return;
	}
	const auto& rig = *rigs.Handle(rigId);
	const auto sources = SourcesOf(rig, female, evilGood);
	if (!sources)
	{
		return;
	}
	const CreatureSkin::Painted wanted {
	    .baseMesh = sources->baseId,
	    .variantMesh = sources->variantId,
	    .weight = creature_skin::BlendWeight(evilGood),
	    .tattoos = tattooRevision,
	    .marks = marks.revision,
	    .art = art != nullptr,
	};
	const CreatureSkinSystem::PaintJob job {
	    .skin = &skin,
	    .base = sources->base,
	    .variant = sources->variant,
	    .wanted = wanted,
	    .tattoos = &tattoos,
	    .masks = masks,
	    .marks = &marks,
	    .rig = &rig,
	    .female = female,
	    .rigId = rigId,
	};
	// A skin gets one paint in a frame. If a skin comes again, its last paint replaces the paint that waits, so that
	// two threads never write the same skin.
	if (const auto waiting = std::ranges::find(jobs, &skin, &CreatureSkinSystem::PaintJob::skin); waiting != jobs.end())
	{
		*waiting = job;
		return;
	}
	if (skin.painted == wanted)
	{
		return;
	}
	jobs.push_back(job);
}
} // namespace

void CreatureSkinSystem::Update()
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& arts = Locator::resources::value().GetCreatureSkinArt();
	const creature_skin::Art* art = arts.Contains(creature_skin::k_ArtId) ? &*arts.Handle(creature_skin::k_ArtId) : nullptr;
	const bool lowResolution = Locator::config::has_value() && Locator::config::value().detail.lowResTextures;
	auto& jobs = _paintJobs;
	jobs.clear();

	// First the main thread collects the paints of this frame. The skins follow the evil to good target of their last
	// paint.
	registry.Each<const Creature, const CreatureMorph, const CreatureTattoos, const CreatureMarks, CreatureSkin>(
	    [&](entt::entity entity, const Creature& creature, const CreatureMorph& morph, const CreatureTattoos& tattoos,
	        const CreatureMarks& marks, CreatureSkin& skin) {
		    CollectIfChanged(jobs, skin, creature.species, registry.AllOf<FemaleCreature>(entity), morph.paintedAlignment,
		                     ShownTattoos(registry, creature.owner, tattoos, tattoos), tattoos.revision,
		                     MasksOf(registry, creature.owner), marks, art);
	    });
	// The creature of the tattoo menu is a thing of the drawn registry. It shows the tattoos and uses the masks of the
	// players of the land.
	if (Locator::drawnRegistry::has_value())
	{
		Locator::drawnRegistry::value()
		    .Each<const Creature, const CreatureMorph, const CreatureTattoos, const CreatureMarks, CreatureSkin>(
		        [&](const Creature& creature, const CreatureMorph& morph, const CreatureTattoos& tattoos,
		            const CreatureMarks& marks, CreatureSkin& skin) {
			        CollectIfChanged(jobs, skin, creature.species, false, morph.paintedAlignment,
			                         ShownTattoos(registry, creature.owner, tattoos, tattoos), tattoos.revision,
			                         MasksOf(registry, creature.owner), marks, art);
		        });
	}
	// A copy with a skin of its own is painted at its own times. The copy of the land's creature in the temple's
	// creature room is a thing of the temple's rooms, and the copy of the falling spell film a thing of the drawn
	// registry.
	const auto paintCopies = [&](Registry& copies) {
		copies.Each<const CreatureCopy, const CreatureTattoos, CreatureSkin>(
		    [&](entt::entity entity, const CreatureCopy& copy, const CreatureTattoos& tattoos, CreatureSkin& skin) {
			    if (!registry.Valid(copy.creature))
			    {
				    return;
			    }
			    const auto* creature = registry.TryGet<const Creature>(copy.creature);
			    if (creature == nullptr)
			    {
				    return;
			    }
			    const bool female = registry.AllOf<FemaleCreature>(copy.creature);
			    // A copy with looks of its own has the wounds and the blood that its creature had when it was made. It
			    // uses the masks of the local player, as it has no creature of its own. Its skin shows the alignment
			    // that it was painted with last. Until it is painted, it shows the base skin of the species, with no
			    // tattoos, wounds or blood.
			    if (copy.targets.has_value())
			    {
				    static const CreatureMarks k_NoMarks {};
				    static const creature_tattoo::Slots k_NoTattoos {};
				    if (!copy.paintedAlignment.has_value())
				    {
					    CollectIfChanged(jobs, skin, creature->species, female, 0.0f, k_NoTattoos, 0, nullptr, k_NoMarks, art);
					    return;
				    }
				    const auto* marks = copies.TryGet<const CreatureMarks>(entity);
				    CollectIfChanged(jobs, skin, creature->species, female, *copy.paintedAlignment,
				                     ShownTattoosOfCopy(registry, tattoos), tattoos.revision,
				                     MasksOf(registry, PlayerNames::NEUTRAL), marks != nullptr ? *marks : k_NoMarks, art);
				    return;
			    }
			    const auto* morph = registry.TryGet<const CreatureMorph>(copy.creature);
			    const auto* body = registry.TryGet<const CreatureTattoos>(copy.creature);
			    const auto* marks = registry.TryGet<const CreatureMarks>(copy.creature);
			    if (morph == nullptr || body == nullptr || marks == nullptr)
			    {
				    return;
			    }
			    CollectIfChanged(jobs, skin, creature->species, female, morph->paintedAlignment,
			                     ShownTattoos(registry, creature->owner, tattoos, *body), tattoos.revision,
			                     MasksOf(registry, creature->owner), *marks, art);
		    });
	};
	paintCopies(registry);
	if (Locator::temple::has_value())
	{
		paintCopies(Locator::temple::value().GetRooms());
	}
	if (Locator::drawnRegistry::has_value())
	{
		paintCopies(Locator::drawnRegistry::value());
	}

	// Then the threads paint the skins. Each paint writes only its own skin, so the pixels are the same as in one thread.
	ecs::skin_paint_threads::PaintAll(_paintWorkers, std::span(jobs),
	                                  [art, lowResolution](const PaintJob& job) { Paint(job, art, lowResolution); });

	// The eyelids take their colour from the skins as painted for this frame. A copy without a skin of its own takes the
	// colour of its creature's skin. The creature of a copy in the drawn registry is in that registry too.
	const auto showLidColours = [](Registry& bodies, const Registry& creatures) {
		bodies.Each<const CreatureSkin, CreatureEyes>(
		    [](const CreatureSkin& skin, CreatureEyes& eyes) { ShowLidColour(skin, eyes); });
		bodies.Each<const CreatureCopy, CreatureEyes>(
		    [&creatures](const CreatureCopy& copy, CreatureEyes& eyes) {
			    const auto* skin =
			        creatures.Valid(copy.creature) ? creatures.TryGet<const CreatureSkin>(copy.creature) : nullptr;
			    if (skin != nullptr)
			    {
				    ShowLidColour(*skin, eyes);
			    }
		    },
		    entt::exclude<CreatureSkin>);
	};
	showLidColours(registry, registry);
	if (Locator::drawnRegistry::has_value())
	{
		showLidColours(Locator::drawnRegistry::value(), Locator::drawnRegistry::value());
	}
	if (Locator::temple::has_value())
	{
		showLidColours(Locator::temple::value().GetRooms(), registry);
	}
}

void CreatureSkinSystem::ProcessTurn()
{
	auto& registry = Locator::entitiesRegistry::value();
	registry.Each<CreatureMarks>([&registry](entt::entity creature, CreatureMarks& marks) {
		if (creature_marks::Heal(marks.marks, creature_marks::k_CountsPerTurn))
		{
			++marks.revision;
			// Each heal step paints the skin again with the evil to good target
			ecs::archetypes::CreatureArchetype::PaintWithTarget(registry, creature);
		}
	});
}

void CreatureSkinSystem::CreatureTurn(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (auto* marks = registry.TryGet<CreatureMarks>(creature);
	    marks != nullptr && creature_marks::Heal(marks->marks, creature_marks::k_CountsPerTurn))
	{
		++marks->revision;
		// Each heal step paints the skin again with the evil to good target
		ecs::archetypes::CreatureArchetype::PaintWithTarget(registry, creature);
	}
}

void CreatureSkinSystem::SetTattoos(entt::entity creature, const creature_tattoo::Slots& slots)
{
	if (auto* tattoos = Locator::entitiesRegistry::value().TryGet<CreatureTattoos>(creature); tattoos != nullptr)
	{
		tattoos->slots = slots;
	}
}

void CreatureSkinSystem::ShowTattoos(entt::entity creature, std::optional<creature_tattoo::Slots> slots)
{
	if (auto* tattoos = Locator::entitiesRegistry::value().TryGet<CreatureTattoos>(creature); tattoos != nullptr)
	{
		tattoos->shown = slots;
	}
}

void CreatureSkinSystem::SetTattooPictures(entt::entity creature, std::vector<uint8_t> pictures)
{
	if (auto* tattoos = Locator::entitiesRegistry::value().TryGet<CreatureTattoos>(creature); tattoos != nullptr)
	{
		tattoos->pictures = std::move(pictures);
	}
}

void CreatureSkinSystem::RemakeTattooMasks(entt::entity creature, creature_tattoo::Sheet sheet)
{
	auto& registry = Locator::entitiesRegistry::value();
	const auto& arts = Locator::resources::value().GetCreatureSkinArt();
	const auto* owner = registry.TryGet<const Creature>(creature);
	const auto* tattoos = registry.TryGet<const CreatureTattoos>(creature);
	if (owner == nullptr || tattoos == nullptr || !arts.Contains(creature_skin::k_ArtId))
	{
		return;
	}
	const auto player = PlayerEntityOf(registry, owner->owner);
	if (!player.has_value())
	{
		return;
	}
	auto* masks = registry.TryGet<TattooMasks>(*player);
	if (masks == nullptr)
	{
		masks = &registry.Assign<TattooMasks>(*player);
	}
	const auto& art = *arts.Handle(creature_skin::k_ArtId);
	// The masks follow what the skin shows: a change from the tattoo editor that waits for its turn comes first
	creature_tattoo::RemakeMasks(masks->masks, tattoos->shown.value_or(tattoos->slots),
	                             tattoos->picturesShown ? tattoos->shownPictures : tattoos->pictures,
	                             sheet == creature_tattoo::Sheet::Shipped ? art.shippedDesigns : art.designs);
}

void CreatureSkinSystem::PaintTattoos(entt::entity creature)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (auto* tattoos = registry.TryGet<CreatureTattoos>(creature); tattoos != nullptr)
	{
		++tattoos->revision;
	}
	// The paint blends the skin and gives the hair its look with the evil to good target
	ecs::archetypes::CreatureArchetype::PaintWithTarget(registry, creature);
}

void CreatureSkinSystem::DoTattoo(PlayerNames player, const player_commands::CreatureTattoo& tattoo)
{
	auto* tattoos = Locator::entitiesRegistry::value().TryGet<CreatureTattoos>(tattoo.creature);
	if (tattoos == nullptr)
	{
		return;
	}
	tattoos->slots = tattoo.slots;
	if (tattoo.hasPictures)
	{
		tattoos->pictures = tattoo.pictures;
	}
	// The skin stops showing a change that now is on the creature
	if (tattoos->shown == tattoos->slots)
	{
		tattoos->shown.reset();
	}
	if (tattoos->picturesShown && tattoos->shownPictures == tattoos->pictures)
	{
		tattoos->picturesShown = false;
		tattoos->shownPictures.clear();
	}
	// The masks of the player are made again and the skin is painted, as the editor does on the computer of the player.
	// Only the computer of the player has the player's own pictures.
	const bool local = input::IsLocalPlayer(Locator::handSystem::has_value() ? &Locator::handSystem::value() : nullptr, player);
	RemakeTattooMasks(tattoo.creature, local ? creature_tattoo::Sheet::OwnPictures : creature_tattoo::Sheet::Shipped);
	// The skin keeps the evil to good value of its last paint. The editor gave the target to the skin of the player's
	// creature when the drag ended, on the computer of the player only.
	++tattoos->revision;
}

void CreatureSkinSystem::PutOnTattoos(entt::entity creature, const creature_tattoo::Slots& slots,
                                      const creature_tattoo::Pictures& pictures)
{
	SetTattoos(creature, slots);
	SetTattooPictures(creature, creature_tattoo::PicturesBlock(slots, pictures));
	RemakeTattooMasks(creature, creature_tattoo::Sheet::OwnPictures);
	PaintTattoos(creature);
}

void CreatureSkinSystem::AddWound(entt::entity creature, const creature_marks::Mark& wound)
{
	if (auto* marks = Locator::entitiesRegistry::value().TryGet<CreatureMarks>(creature); marks != nullptr)
	{
		creature_marks::Add(marks->marks.wounds, wound);
		++marks->revision;
	}
}

void CreatureSkinSystem::AddBlood(entt::entity creature, const creature_marks::Mark& blood)
{
	if (auto* marks = Locator::entitiesRegistry::value().TryGet<CreatureMarks>(creature); marks != nullptr)
	{
		creature_marks::Add(marks->marks.blood, blood);
		++marks->revision;
	}
}

void CreatureSkinSystem::Heal(entt::entity creature, uint32_t counts)
{
	auto& registry = Locator::entitiesRegistry::value();
	if (auto* marks = registry.TryGet<CreatureMarks>(creature); marks != nullptr && creature_marks::Heal(marks->marks, counts))
	{
		++marks->revision;
		// Each heal step paints the skin again with the evil to good target
		ecs::archetypes::CreatureArchetype::PaintWithTarget(registry, creature);
	}
}
