/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "WorshipSiteSystem.h"

#include <cassert>

#include <algorithm>
#include <array>
#include <functional>
#include <iterator>
#include <limits>
#include <ranges>
#include <string_view>
#include <utility>
#include <vector>

#include <glm/geometric.hpp>
#include <glm/gtx/euler_angles.hpp>
#include <spdlog/spdlog.h>

#include "Common/GUtilsDistance.h"
#include "Common/PortableRotations.h"
#include "ECS/Archetypes/Utils.h"
#include "ECS/Components/Construction.h"
#include "ECS/Components/Dance.h"
#include "ECS/Components/Fire.h"
#include "ECS/Components/Fixed.h"
#include "ECS/Components/Footpath.h"
#include "ECS/Components/Mesh.h"
#include "ECS/Components/Physics.h"
#include "ECS/Components/Player.h"
#include "ECS/Components/Pot.h"
#include "ECS/Components/StoragePit.h"
#include "ECS/Components/Temple.h"
#include "ECS/Components/Town.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/Villager.h"
#include "ECS/Components/WorshipChants.h"
#include "ECS/Components/WorshipSite.h"
#include "ECS/ComputerMindWorshipRules.h"
#include "ECS/DanceRules.h"
#include "ECS/Dances.h"
#include "ECS/FinishedBuildings.h"
#include "ECS/GamePlayers.h"
#include "ECS/PlayerColour.h"
#include "ECS/PlayerTowns.h"
#include "ECS/Registry.h"
#include "ECS/Statistics.h"
#include "ECS/Systems/FootpathSystemInterface.h"
#include "ECS/Systems/HandSystemInterface.h"
#include "ECS/Systems/PlayerSystemInterface.h"
#include "ECS/Systems/SpellIconSystemInterface.h"
#include "ECS/Systems/TimeSystemInterface.h"
#include "ECS/WorshipSiteLooks.h"
#include "ECS/WorshipSites.h"
#include "ECS/WorshipperRules.h"
#include "GameWorshipSiteWorld.h"
#include "InfoConstants.h"
#include "Locator.h"
#include "Magic/SpellIcons.h"
#include "Magic/WorshipBattery.h"

using namespace openblack;
using namespace openblack::ecs::systems;
using namespace openblack::ecs::components;
namespace ws = openblack::ecs::worship_site;

namespace
{

/// A line for a log, when the log is there (it isn't in the tests)
void Log(spdlog::level::level_enum level, const char* name, std::string_view message)
{
	if (const auto logger = spdlog::get(name))
	{
		logger->log(level, message);
	}
}

[[nodiscard]] glm::vec2 Across(const glm::vec3& position)
{
	return {position.x, position.z};
}

} // namespace

WorshipSiteSystem::WorshipSiteSystem()
    : WorshipSiteSystem(std::make_unique<GameWorshipSiteWorld>())
{
}

WorshipSiteSystem::WorshipSiteSystem(std::unique_ptr<worship_site::WorldInterface> world)
    : _world(std::move(world))
{
}

WorshipSiteSystem::~WorshipSiteSystem() = default;

void WorshipSiteSystem::AddTemple(entt::entity temple, float facing, bool standing)
{
	_world->Entities().Assign<CitadelWorship>(temple, CitadelWorship {.facing = facing});
	// A temple made standing whole opens its sites at once; one still to be built opens them when it is built
	if (standing)
	{
		TempleBuilt(temple);
	}
}

void WorshipSiteSystem::TempleBuilt(entt::entity temple)
{
	OpenSites(temple, 0.0f);
}

void WorshipSiteSystem::PersonJoinedTown(entt::entity town)
{
	if (_world->PopulationOf(town) == 1)
	{
		CheckAddSite(town);
	}
}

void WorshipSiteSystem::TownChangedHands(entt::entity town)
{
	TownRemoved(town);
	const auto owner = _world->Entities().Get<const Town>(town).owner;
	if (owner == PlayerNames::NEUTRAL)
	{
		return;
	}
	if (const auto temple = TempleOf(owner); temple != entt::null)
	{
		AddTownToTemple(temple, town);
	}
}

void WorshipSiteSystem::TownRemoved(entt::entity town)
{
	auto& registry = _world->Entities();
	auto& component = registry.Get<Town>(town);
	if (registry.Valid(component.worshipSite))
	{
		if (auto* site = registry.TryGet<WorshipSite>(component.worshipSite))
		{
			// The site's icons of the miracles none of its other towns offer go
			if (Locator::spellIconSystem::has_value())
			{
				Locator::spellIconSystem::value().TownLeftSite(component.worshipSite, town);
			}
			std::erase(site->towns, town);
			// The town's own building site there goes, if it was asked to build it; the other towns' stay
			if (std::erase_if(site->buildRequests,
			                  [town](const WorshipSite::BuildRequest& asked) { return asked.town == town; }) != 0)
			{
				_world->CloseTownsBuildingSite(component.worshipSite, town);
			}
		}
	}
	component.worshipSite = entt::null;
}

void WorshipSiteSystem::CheckAddSite(entt::entity town)
{
	auto& registry = _world->Entities();
	const auto& component = registry.Get<const Town>(town);
	if (!TownMayHaveSite(town) || component.owner == PlayerNames::NEUTRAL)
	{
		return;
	}
	const auto temple = TempleOf(component.owner);
	if (temple == entt::null)
	{
		return;
	}
	if (const auto site = FindOrMakeForTown(temple, town); site != entt::null)
	{
		AddTownIfMissing(site, town);
	}
}

void WorshipSiteSystem::LandLaidOut()
{
	auto& registry = _world->Entities();
	// The players in their order, the neutral player last
	for (const auto temple : TemplesOfPlayers(static_cast<size_t>(PlayerNames::_COUNT)))
	{
		if (temple == entt::null)
		{
			continue;
		}
		const auto owner = registry.Get<const Temple>(temple).owner;
		for (const auto town : TownsOf(owner))
		{
			if (registry.Get<const Town>(town).worshipSite == entt::null)
			{
				AddTownToTemple(temple, town);
			}
		}
	}
}

void WorshipSiteSystem::AddTownToTemple(entt::entity temple, entt::entity town)
{
	const auto site = FindOrMakeForTown(temple, town);
	if (site == entt::null)
	{
		return;
	}
	AddTownIfMissing(site, town);
	// The heart gets all its life again, also when the town had the site before
	_world->Entities().AssignOrReplace<ObjectLife>(temple, ObjectLife {.life = 1.0f});
}

entt::entity WorshipSiteSystem::MakeBuiltSite(PlayerNames player, Tribe tribe)
{
	// The land script makes the site also for a temple that is not yet built
	const auto temple = TempleOf(player);
	if (temple == entt::null)
	{
		return entt::null;
	}
	const auto site = FindOrMake(temple, tribe);
	if (site == entt::null)
	{
		return entt::null;
	}
	auto& registry = _world->Entities();
	const auto towns = TownsOf(player);
	const auto town = std::ranges::find_if(
	    towns, [&registry, tribe](entt::entity candidate) { return registry.Get<const Tribe>(candidate) == tribe; });
	if (town == towns.end())
	{
		// With no town of the tribe it is built at once, but not handed back
		BuildBy(site, 1.0f);
		return entt::null;
	}
	AddTownIfMissing(site, *town);
	// Only a site its town has been asked to build is built, as a town given a site going up always is; one already
	// among the town's sites without being asked waits for its builders
	const auto& requests = registry.Get<const WorshipSite>(site).buildRequests;
	if (std::ranges::any_of(requests, [town](const auto& request) { return request.town == *town; }))
	{
		BuildBy(site, 1.0f);
	}
	return site;
}

void WorshipSiteSystem::SetCanHaveSites(entt::entity townOrTemple, bool can)
{
	auto& registry = _world->Entities();
	if (!registry.Valid(townOrTemple))
	{
		Log(spdlog::level::err, "scripting", "Worship sites can only be allowed or stopped for a town or temple");
		return;
	}
	if (auto* town = registry.TryGet<Town>(townOrTemple); town != nullptr)
	{
		town->cannotHaveWorshipSite = !can;
		if (!can)
		{
			return;
		}
		CheckAddSite(townOrTemple);
		// Allowing a town allows its player's temple too, and its tribe's site is made if it may be
		if (const auto temple = TempleOf(registry.Get<const Town>(townOrTemple).owner); temple != entt::null)
		{
			registry.Get<CitadelWorship>(temple).cannotMakeSites = false;
			FindOrMakeForTown(temple, townOrTemple);
		}
		return;
	}
	if (auto* worship = registry.TryGet<CitadelWorship>(townOrTemple); worship != nullptr)
	{
		worship->cannotMakeSites = !can;
		if (can)
		{
			OpenSites(townOrTemple, 0.0f);
		}
		return;
	}
	Log(spdlog::level::err, "scripting", "Worship sites can only be allowed or stopped for a town or temple");
}

entt::entity WorshipSiteSystem::DebugAllowSite(entt::entity town, bool anyLand)
{
	auto& registry = _world->Entities();
	if (!registry.Valid(town) || !registry.AllOf<Town>(town))
	{
		return entt::null;
	}
	// The same two steps as the script of the second land, which gives the player's town its site
	_debugAnyLand = anyLand;
	SetCanHaveSites(town, true);
	if (const auto temple = TempleOf(registry.Get<const Town>(town).owner); temple != entt::null)
	{
		SetCanHaveSites(temple, true);
	}
	_debugAnyLand = false;
	return registry.Get<const Town>(town).worshipSite;
}

bool WorshipSiteSystem::TownMayHaveSite(entt::entity town) const
{
	const auto& component = _world->Entities().Get<const Town>(town);
	const auto population = _world->PopulationOf(town);
	if (_debugAnyLand)
	{
		return !component.cannotHaveWorshipSite && population != 0;
	}
	return ws::MayHaveSite(_world->LandNumber(), component.cannotHaveWorshipSite, population);
}

void WorshipSiteSystem::RemoveSites(entt::entity temple)
{
	auto& registry = _world->Entities();
	const auto* worship = registry.Valid(temple) ? registry.TryGet<const CitadelWorship>(temple) : nullptr;
	if (worship == nullptr)
	{
		return;
	}
	std::vector<std::pair<uint32_t, entt::entity>> sites;
	for (const auto site : worship->sites)
	{
		if (site != entt::null && registry.Valid(site))
		{
			sites.emplace_back(registry.Get<const WorshipSite>(site).made, site);
		}
	}
	// The newest site goes first
	std::ranges::sort(sites, std::greater {});
	for (const auto& [made, site] : sites)
	{
		Remove(site);
	}
}

void WorshipSiteSystem::Remove(entt::entity site)
{
	auto& registry = _world->Entities();
	// Copied: the site's own record goes with it
	const auto component = registry.Get<const WorshipSite>(site);
	// Its spell icons go first, each with the seed out from it and what it was charging
	_world->RemoveSpellIcons(site);
	// Then its altar, then its dance: the dancers leave it while their towns still have the site, so they are
	// counted out of its worship as they go
	if (component.altar != entt::null && registry.Valid(component.altar))
	{
		_world->Remove(component.altar);
	}
	if (component.dance != entt::null && registry.Valid(component.dance))
	{
		_world->RemoveDance(component.dance);
	}
	// Its towns are left without a site, keeping their share of people at worship; the worshippers still going to it,
	// hiding, resting or eating there find it gone at their next step
	for (const auto town : component.towns)
	{
		if (registry.Valid(town))
		{
			if (auto* owner = registry.TryGet<Town>(town))
			{
				owner->worshipSite = entt::null;
			}
		}
	}
	// Its place round the temple is free
	if (registry.Valid(component.temple))
	{
		if (auto* worship = registry.TryGet<CitadelWorship>(component.temple))
		{
			worship->sites.at(component.place) = entt::null;
		}
	}
	_world->ArtefactsLeaveSite(site);
	// Its food pot goes with the food in it, and its stored prayer power is lost with it
	if (component.foodPot != entt::null && registry.Valid(component.foodPot))
	{
		_world->Remove(component.foodPot);
	}
	// A site still going up stops being a building site
	_world->CloseBuildingSite(site);
	// Its motes, its need flags and its ring of light go with it
	if (component.manaPath != 0)
	{
		_world->RemoveMotes(component.manaPath);
	}
	for (const auto flag : component.needFlags)
	{
		if (flag != entt::null && registry.Valid(flag))
		{
			_world->Remove(flag);
		}
	}
	_looks.erase(site);
	_world->Remove(site);
}

void WorshipSiteSystem::UpdateTurn()
{
	auto& registry = _world->Entities();
	registry.Each<const WorshipSite, Mesh>(
	    [this](const WorshipSite& site, Mesh& mesh) { mesh.id = _world->SiteMesh(site.temple); });
	// The sites' dances go on with every other dance, in the dances' own turn
	std::vector<entt::entity> sites;
	registry.Each<const WorshipSite>([&sites](entt::entity site, const WorshipSite&) { sites.push_back(site); });
	for (const auto site : sites)
	{
		UpdateNeeds(site);
	}
}

void WorshipSiteSystem::UpdateNeeds(entt::entity site)
{
	auto& registry = _world->Entities();
	// Its motes move on a turn first, and their effect goes once it has ended
	if (auto& motes = registry.Get<WorshipSite>(site).manaPath; motes != 0 && !_world->StepMotes(motes))
	{
		registry.Get<WorshipSite>(site).manaPath = 0;
	}
	// Food first, then rest, then hiding
	const auto* dance = DanceOf(site);
	const auto worshippers = static_cast<uint32_t>(registry.Get<const WorshipSite>(site).worshippers.size());
	const std::array<float, worship_site_looks::k_NeedFlags> needs {
	    DesireForFood(site),
	    DesireForRest(site),
	    worship_site_looks::HidingIndicator(dance != nullptr, worshippers, dance != nullptr ? dance->dancers : 0),
	};
	auto& component = registry.Get<WorshipSite>(site);
	component.needs = needs;
}

float WorshipSiteSystem::DesireForRest(entt::entity site) const
{
	auto& registry = _world->Entities();
	const auto dance = registry.Get<const WorshipSite>(site).dance;
	if (!ecs::dances::IsDance(registry, dance))
	{
		return 0.0f;
	}
	// Each dancer wants what it lacks of full life; one that is not a villager wants none, but counts
	std::vector<float> desires;
	desires.reserve(ecs::dances::DancerCount(registry, dance));
	ecs::dances::ForEachDancer(registry, dance, [&registry, &desires](entt::entity dancer) {
		const auto* person = registry.TryGet<const Villager>(dancer);
		desires.push_back(person != nullptr ? computer_mind_rules::LifeDesire(person->life) : 0.0f);
	});
	return computer_mind_rules::DancersRestDesire(desires);
}

void WorshipSiteSystem::RemakeModelsAfterLoad()
{
	// Each site wears the skin of its temple's model again
	auto& registry = _world->Entities();
	registry.Each<const WorshipSite, Mesh>(
	    [this](const WorshipSite& site, Mesh& mesh) { mesh.id = _world->SiteMesh(site.temple); });
}

void WorshipSiteSystem::ProcessChants()
{
	auto& registry = _world->Entities();
	const auto here = Locator::handSystem::has_value() ? Locator::handSystem::value().GetOwnPlayer() : PlayerNames::PLAYER_ONE;
	// Every player in turn, the neutral player last, each site of their temple by its place round it. One walk finds the
	// temple of each player for the turn. A temple that comes, goes or changes its player in the turn makes a new search.
	const auto temples = TemplesOfPlayers(ecs::game_players::Count());
	const auto templeCount = std::pair(registry.Size<Temple>(), registry.Size<CitadelWorship>());
	const auto templeOf = [&](PlayerNames player) {
		const auto index = static_cast<size_t>(player);
		const auto found = index < temples.size() ? temples[index] : static_cast<entt::entity>(entt::null);
		const bool same = index < temples.size() &&
		                  std::pair(registry.Size<Temple>(), registry.Size<CitadelWorship>()) == templeCount &&
		                  (found == entt::null || (registry.Valid(found) && registry.AllOf<Temple, CitadelWorship>(found) &&
		                                           registry.Get<const Temple>(found).owner == player));
		const auto temple = same ? found : TempleOf(player);
		assert(temple == TempleOf(player));
		return temple;
	};
	for (const auto player : ecs::game_players::All())
	{
		const auto temple = templeOf(player);
		if (temple == entt::null)
		{
			continue;
		}
		float mostStrain = 0.0f;
		for (const auto site : registry.Get<const CitadelWorship>(temple).sites)
		{
			if (site == entt::null || !registry.Valid(site))
			{
				continue;
			}
			const auto& component = registry.Get<const WorshipSite>(site);
			auto& chants = registry.Get<WorshipChants>(site);
			// Its charging icons share what the dancers chant. Then each icon does its own turn before the site's turn
			// ends, because a seed powered up at an icon gives what it does not need back to the battery.
			auto icons = Locator::spellIconSystem::has_value() ? Locator::spellIconSystem::value().ChargesAt(site)
			                                                   : std::vector<magic::WorshipIconCharge> {};
			const auto rules = _world->ChantRules(component.tribe, component.player);
			const float drawn = magic::ChargeWorshipIcons(chants, rules, Dancers(site), icons);
			if (Locator::spellIconSystem::has_value())
			{
				Locator::spellIconSystem::value().ChargedAt(site, icons);
			}
			magic::EndWorshipTurn(chants, rules, Dancers(site));
			// The artefacts put down by it are powered up as its turn ends, every thousand turns
			_world->PowerUpArtefacts(site, Dancers(site));
			CountChantsUsed(site, drawn);
			// The dance goes as hard as its dancers chant, stopping when they don't
			if (auto* dance = DanceOf(site); dance != nullptr)
			{
				dance_rules::SetWorshipSpeed(*dance, chants.danceIntensity);
			}
			mostStrain = std::max(mostStrain, chants.strain);
		}
		// The strain sound of the temple of the player at this machine goes towards the most strain of its sites. It
		// moves by a thousandth for each millisecond of a game turn.
		if (static_cast<PlayerNames>(player) == here)
		{
			auto& worship = registry.Get<CitadelWorship>(temple);
			constexpr float k_StrainSoundPerMs = 0.001f;
			const float step = static_cast<float>(TimeSystemInterface::k_TurnDuration.count()) * k_StrainSoundPerMs;
			worship.strainSound = ecs::worshipper_rules::EaseStrainSound(worship.strainSound, mostStrain, step);
		}
	}
}

void WorshipSiteSystem::SetDancers(entt::entity site, uint32_t dancers)
{
	// The worshippers joining and leaving the dance's groups keep the count; this sets it outright, for tests and the
	// debug tools
	if (auto* dance = DanceOf(site); dance != nullptr)
	{
		dance->dancers = dancers;
	}
}

uint32_t WorshipSiteSystem::Dancers(entt::entity site) const
{
	// Those dancing its dance chant; a site without a dance has none
	const auto* dance = DanceOf(site);
	return dance != nullptr ? dance->dancers : 0;
}

Dance* WorshipSiteSystem::DanceOf(entt::entity site) const
{
	auto& registry = _world->Entities();
	const auto dance = registry.Get<const WorshipSite>(site).dance;
	return registry.Valid(dance) ? registry.TryGet<Dance>(dance) : nullptr;
}

float WorshipSiteSystem::UseChants(entt::entity site, float amount)
{
	const float given = magic::UseWorshipChants(_world->Entities().Get<WorshipChants>(site), amount);
	CountChantsUsed(site, given);
	return given;
}

float WorshipSiteSystem::UseCreateChants(entt::entity site, float amount)
{
	return _world->Entities().Get<const WorshipChants>(site).infinite ? amount : UseChants(site, amount);
}

float WorshipSiteSystem::MaintainSpell(entt::entity site, float amount)
{
	return _world->Entities().Get<const WorshipChants>(site).freeMaintenance ? amount : UseChants(site, amount);
}

void WorshipSiteSystem::AddMote(entt::entity site, glm::vec3 from, glm::vec3 to)
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site) || !registry.AllOf<WorshipSite>(site))
	{
		return;
	}
	// The site's effect of motes is started with its first mote
	if (registry.Get<const WorshipSite>(site).manaPath == 0)
	{
		const auto& owner = registry.Get<const WorshipSite>(site);
		const auto effect = _world->StartMotes(owner.player, owner.place);
		registry.Get<WorshipSite>(site).manaPath = effect;
	}
	const auto& component = registry.Get<const WorshipSite>(site);
	const auto rgb = ecs::game_players::Colour(component.player);
	_world->AddMote(component.manaPath, from, to, rgb & 0xFFFFFFu);
}

void WorshipSiteSystem::ReturnChants(entt::entity site, float amount)
{
	// The battery takes it all, however full
	_world->Entities().Get<WorshipChants>(site).battery += amount;
}

float WorshipSiteSystem::StoredChants(entt::entity site) const
{
	auto& registry = _world->Entities();
	const auto* chants = registry.Valid(site) ? registry.TryGet<const WorshipChants>(site) : nullptr;
	return chants != nullptr ? chants->battery : 0.0f;
}

void WorshipSiteSystem::SetStoredChants(entt::entity site, float chants)
{
	auto& registry = _world->Entities();
	if (auto* battery = registry.Valid(site) ? registry.TryGet<WorshipChants>(site) : nullptr; battery != nullptr)
	{
		battery->battery = chants;
	}
}

float WorshipSiteSystem::ChantsAvailable(entt::entity site) const
{
	return magic::WorshipAvailable(_world->Entities().Get<const WorshipChants>(site));
}

float WorshipSiteSystem::TotalChantsAvailable(entt::entity site) const
{
	return magic::WorshipTotalAvailable(_world->Entities().Get<const WorshipChants>(site));
}

float WorshipSiteSystem::TakeChantsForVirtualInfluence(PlayerNames player, uint32_t interfaces)
{
	auto& registry = _world->Entities();
	const auto temple = TempleOf(player);
	if (temple == entt::null)
	{
		return 0.0f;
	}
	float asked = 0.0f;
	for (const auto site : registry.Get<const CitadelWorship>(temple).sites)
	{
		if (site == entt::null || !registry.Valid(site))
		{
			continue;
		}
		const auto& component = registry.Get<const WorshipSite>(site);
		const auto& chants = registry.Get<const WorshipChants>(site);
		const float take = magic::WorshipAvailableForVirtualInfluence(
		    chants, _world->ChantRules(component.tribe, component.player), Dancers(site), interfaces);
		UseChants(site, take);
		// What was asked is counted, not what was given
		asked += take;
	}
	return asked;
}

void WorshipSiteSystem::CountChantsUsed(entt::entity site, float amount)
{
	auto& registry = _world->Entities();
	const auto owner = registry.Get<const WorshipSite>(site).player;
	player_statistics::CountChantsUsed(registry, owner, amount);
}

void WorshipSiteSystem::BuildBy(entt::entity site, float share)
{
	auto& registry = _world->Entities();
	if (!registry.AllOf<WorshipSite>(site))
	{
		return;
	}
	if (!IsBuilt(site))
	{
		auto& progress = registry.Get<BuildProgress>(site);
		progress.built = std::max(progress.built + share, 0.0f);
		if (progress.built >= 1.0f)
		{
			Built(site);
		}
	}
	// Each share of work on the site, also work that mends a built site, builds its altar by the same share. The altar
	// shows only when all of the altar is built.
	BuildAltarBy(registry.Get<const WorshipSite>(site).altar, share);
}

void WorshipSiteSystem::BuildAltarBy(entt::entity altar, float share)
{
	auto& registry = _world->Entities();
	auto* part = registry.Valid(altar) ? registry.TryGet<WorshipAltar>(altar) : nullptr;
	if (part == nullptr)
	{
		return;
	}
	// The work on a built altar mends it while it is short of its full life
	if (part->built >= 1.0f)
	{
		_world->MendBy(altar, share);
		return;
	}
	part->built = std::max(share + part->built, 0.0f);
	if (part->built < 1.0f)
	{
		return;
	}
	part->built = 1.0f;
	// A site that a town opened at the altar for its builders goes
	if (registry.AllOf<BuildingSites>(altar))
	{
		_world->CloseBuildingSite(altar);
	}
	// The altar shows from now on, also when its site is not built
	if (!registry.AllOf<Mesh>(altar))
	{
		registry.Assign<Mesh>(altar, part->model, static_cast<int8_t>(0), static_cast<int8_t>(0));
	}
}

void WorshipSiteSystem::SetBuilt(entt::entity site, float built)
{
	auto& registry = _world->Entities();
	if (!registry.AllOf<WorshipSite>(site))
	{
		return;
	}
	const auto value = std::max(built, 0.0f);
	if (value >= 1.0f)
	{
		Built(site);
		return;
	}
	// Under the whole, the site stands part built, also a site that stood built before
	registry.AssignOrReplace<BuildProgress>(site, value);
}

bool WorshipSiteSystem::IsBuilt(entt::entity site) const
{
	const auto& registry = _world->Entities();
	// A site keeps how far it is built only while it goes up
	const auto* progress = registry.TryGet<const BuildProgress>(site);
	return registry.AllOf<WorshipSite>(site) && (progress == nullptr || progress->built >= 1.0f);
}

entt::entity WorshipSiteSystem::TempleOf(PlayerNames player) const
{
	// The first temple made for the player
	entt::entity found = entt::null;
	_world->Entities().Each<const Temple, const CitadelWorship>(
	    [player, &found](entt::entity entity, const Temple& temple, const CitadelWorship& /*unused*/) {
		    if (temple.owner == player && (found == entt::null || entity < found))
		    {
			    found = entity;
		    }
	    });
	return found;
}

std::vector<entt::entity> WorshipSiteSystem::TemplesOfPlayers(size_t count) const
{
	// The first temple made for each player
	std::vector<entt::entity> found(count, static_cast<entt::entity>(entt::null));
	_world->Entities().Each<const Temple, const CitadelWorship>(
	    [&found](entt::entity entity, const Temple& temple, const CitadelWorship& /*unused*/) {
		    const auto player = static_cast<size_t>(temple.owner);
		    if (player < found.size() && (found[player] == entt::null || entity < found[player]))
		    {
			    found[player] = entity;
		    }
	    });
	return found;
}

void WorshipSiteSystem::OpenSites(entt::entity temple, float desireBoost)
{
	auto& registry = _world->Entities();
	for (const auto town : TownsOf(registry.Get<const Temple>(temple).owner))
	{
		const auto site = FindOrMakeForTown(temple, town);
		if (site == entt::null)
		{
			continue;
		}
		AddTownIfMissing(site, town);
		if (IsBuilt(site))
		{
			continue;
		}
		// The town is asked to build the site, if it isn't already, and wants to by the boost
		auto& requests = registry.Get<WorshipSite>(site).buildRequests;
		auto request =
		    std::ranges::find_if(requests, [town](const WorshipSite::BuildRequest& asked) { return asked.town == town; });
		if (request == requests.end())
		{
			requests.insert(requests.begin(), WorshipSite::BuildRequest {.town = town});
			request = requests.begin();
		}
		request->desireBoost = desireBoost;
		_world->OpenBuildingSite(site, town, desireBoost);
	}
}

entt::entity WorshipSiteSystem::FindOrMakeForTown(entt::entity temple, entt::entity town)
{
	auto& registry = _world->Entities();
	// A temple that is not yet built also makes a site for a town. Only a script can stop the temple.
	if (registry.Get<const CitadelWorship>(temple).cannotMakeSites)
	{
		return entt::null;
	}
	if (!TownMayHaveSite(town))
	{
		return entt::null;
	}
	return FindOrMake(temple, registry.Get<const Tribe>(town));
}

entt::entity WorshipSiteSystem::FindOrMake(entt::entity temple, Tribe tribe)
{
	if (const auto site = FindForTribe(temple, tribe); site != entt::null)
	{
		return site;
	}
	return Make(temple, tribe);
}

entt::entity WorshipSiteSystem::FindForTribe(entt::entity temple, Tribe tribe) const
{
	const auto& registry = _world->Entities();
	for (const auto site : registry.Get<const CitadelWorship>(temple).sites)
	{
		if (site != entt::null && registry.Get<const WorshipSite>(site).tribe == tribe)
		{
			return site;
		}
	}
	return entt::null;
}

entt::entity WorshipSiteSystem::Make(entt::entity temple, Tribe tribe)
{
	auto& registry = _world->Entities();
	const auto templePosition = registry.Get<const Transform>(temple).position;
	const auto templeOwner = registry.Get<const Temple>(temple).owner;

	// The place is judged against the town of the tribe nearest the temple, of any player; without one, the temple. The
	// towns come in the order of each player's list in turn and the neutral list last, so the first met wins a tie.
	auto spot = Across(templePosition);
	auto nearest = std::numeric_limits<float>::max();
	for (const auto town : ecs::player_towns::AllInOrder(registry))
	{
		const auto* townTribe = registry.TryGet<const Tribe>(town);
		if (townTribe == nullptr || *townTribe != tribe || !registry.AllOf<Transform>(town))
		{
			continue;
		}
		const auto at = Across(registry.Get<const Transform>(town).position);
		if (const auto distance = gutils::GetDistanceInMetres(Across(templePosition), at); distance < nearest)
		{
			nearest = distance;
			spot = at;
		}
	}

	// Each place is judged by a point of the temple's model, turned to the place and set down with the temple
	const auto templePoint = _world->TemplePoint(temple, ws::k_TemplePlacePoint);
	if (!templePoint.has_value())
	{
		Log(spdlog::level::err, "game", "The temple's model has no point to place a worship site by");
		return entt::null;
	}
	auto& worship = registry.Get<CitadelWorship>(temple);
	std::array<bool, ws::k_Places> taken {};
	std::ranges::transform(worship.sites, taken.begin(), [](entt::entity site) { return site != entt::null; });
	const auto templeScale = registry.Get<const Transform>(temple).scale.x;
	const auto place = ws::NearestFreePlace(taken, Across(templePosition), worship.facing, templeScale, *templePoint, spot);
	if (!place.has_value())
	{
		return entt::null;
	}

	const auto site = Place(temple, tribe, static_cast<uint8_t>(*place));

	// Every town of the player of the tribe worships there
	for (const auto town : TownsOf(templeOwner))
	{
		if (registry.Get<const Tribe>(town) == tribe)
		{
			AddTown(site, town);
		}
	}
	Furnish(site);
	return site;
}

entt::entity WorshipSiteSystem::MakeLoaded(entt::entity temple, Tribe tribe, uint8_t place)
{
	auto& registry = _world->Entities();
	const auto* worship = registry.Valid(temple) ? registry.TryGet<const CitadelWorship>(temple) : nullptr;
	if (worship == nullptr || place >= ws::k_Places || worship->sites.at(place) != entt::null)
	{
		return entt::null;
	}
	const auto site = Place(temple, tribe, place);
	Furnish(site);
	return site;
}

entt::entity WorshipSiteSystem::Place(entt::entity temple, Tribe tribe, uint8_t place)
{
	auto& registry = _world->Entities();
	const auto templePosition = registry.Get<const Transform>(temple).position;
	const auto templeOwner = registry.Get<const Temple>(temple).owner;
	auto& worship = registry.Get<CitadelWorship>(temple);

	// The site stands at the temple's own place, turned to face out from its place around it
	const auto facing = ws::PlaceFacing(worship.facing, place);
	const auto site = registry.Create();
	// It takes its place in the order of the things made
	openblack::ecs::archetypes::TakeThingMadePlace();
	const auto ground = glm::vec3(templePosition.x, _world->LandHeightAt(Across(templePosition)), templePosition.z);
	registry.Assign<Transform>(site, ground, glm::mat3(portable_math::EulerAngleY(-facing)), glm::vec3(1.0f));
	registry.Assign<Mesh>(site, _world->SiteMesh(temple), static_cast<int8_t>(0), static_cast<int8_t>(0));
	registry.Assign<BuildProgress>(site, 0.0f);
	registry.Assign<WorshipChants>(site);
	registry.Assign<WorshipSite>(site, WorshipSite {
	                                       .temple = temple,
	                                       .player = templeOwner,
	                                       .tribe = tribe,
	                                       .place = place,
	                                       .made = worship.sitesMade++,
	                                       .facing = facing,
	                                   });
	worship.sites.at(place) = site;
	return site;
}

void WorshipSiteSystem::Furnish(entt::entity site)
{
	auto& registry = _world->Entities();
	const auto& component = registry.Get<const WorshipSite>(site);
	const auto tribe = component.tribe;
	const auto facing = component.facing;
	const auto templePosition = registry.Get<const Transform>(site).position;

	// The tribe's altar stands at the head of the site, facing as it does
	const auto altarPoint = _world->SitePoint(ws::k_AltarPoint).value_or(glm::vec3(0.0f));
	const auto altarAt = ws::TurnedPoint(Across(templePosition), facing, altarPoint);
	// The altar has its model's size and shape on the map from now on, but the model shows only when the town builds the site
	const auto altar = registry.Create();
	// It takes its place in the order of the things made
	openblack::ecs::archetypes::TakeThingMadePlace();
	const auto& placed = registry.Assign<Transform>(altar, glm::vec3(altarAt.x, _world->LandHeightAt(altarAt), altarAt.y),
	                                                glm::mat3(portable_math::EulerAngleY(-facing)), glm::vec3(1.0f));
	const auto altarModel = _world->AltarMesh(tribe);
	if (const auto circle = _world->FixedCircleOf(altarModel, placed))
	{
		registry.Assign<Fixed>(altar, circle->first, circle->second);
	}
	registry.Assign<WorshipAltar>(altar, WorshipAltar {.site = site, .model = altarModel});
	// The altar starts with the life of its tribe's row of the worship sites
	registry.Assign<ObjectLife>(altar, ObjectLife {.life = _world->AltarStartLife(tribe)});
	registry.Get<WorshipSite>(site).altar = altar;
	// The altar makes the three need flags of the site: food, then rest, then hiding
	for (uint8_t need = 0; need < worship_site_looks::k_NeedFlags; ++need)
	{
		// The site's world makes the flag, thus the reference to the site's component is not kept over it
		const auto flag = _world->MakeNeedFlag(site, need);
		registry.Get<WorshipSite>(site).needFlags.at(need) = flag;
	}
	Init(site);
	if (const auto logger = spdlog::get("game"))
	{
		const auto& made = registry.Get<const WorshipSite>(site);
		logger->debug("Worship site of tribe {} made for player {} in place {}", static_cast<int>(tribe),
		              static_cast<int>(made.player), made.place);
	}
}

void WorshipSiteSystem::Init(entt::entity site)
{
	auto& registry = _world->Entities();
	auto& component = registry.Get<WorshipSite>(site);
	const auto at = Across(registry.Get<const Transform>(site).position);

	// Its dance, its place's own, is centred on the altar's point; made at a quarter speed and stopped, it is set
	// going at half speed at once
	const auto dancePoint = _world->SitePoint(ws::k_DancePoint).value_or(glm::vec3(0.0f));
	const auto danceAt = ws::TurnedPoint(at, component.facing, dancePoint);
	const auto dance = _world->MakeDance(static_cast<DanceInfo>(static_cast<int>(ws::k_FirstPlaceDance) + component.place),
	                                     glm::vec3(danceAt.x, _world->LandHeightAt(danceAt), danceAt.y), site);
	if (dance != entt::null)
	{
		registry.AssignOrReplace<Transform>(dance, glm::vec3(danceAt.x, _world->LandHeightAt(danceAt), danceAt.y),
		                                    glm::mat3(1.0f), glm::vec3(1.0f));
		auto& danced = registry.Get<Dance>(dance);
		// It faces the way the site does
		danced.angle = component.facing;
		dance_rules::SetWorshipSpeed(danced, ws::k_SiteDanceStartSpeed);
	}
	component.dance = dance;

	// Then its food pot, empty, beside the gate, turned a little further than the site
	const auto potAt = ws::TurnedPoint(at, component.facing, ws::k_FoodPotPoint);
	component.foodPot =
	    _world->MakeFoodPot(glm::vec3(potAt.x, _world->LandHeightAt(potAt), potAt.y), component.facing + ws::k_FoodPotTurn);
}

void WorshipSiteSystem::AddTown(entt::entity site, entt::entity town)
{
	auto& registry = _world->Entities();
	registry.Get<Town>(town).worshipSite = site;
	// A town given a site still going up is asked to build it, if it isn't already, wanting it no more than its other
	// building
	if (!IsBuilt(site))
	{
		auto& requests = registry.Get<WorshipSite>(site).buildRequests;
		if (std::ranges::none_of(requests, [town](const WorshipSite::BuildRequest& asked) { return asked.town == town; }))
		{
			requests.insert(requests.begin(), WorshipSite::BuildRequest {.town = town});
			_world->OpenBuildingSite(site, town, 0.0f);
		}
	}
	// A town with a storage pit, built or planned, is linked to the site by a footpath from its pit to the site's gate.
	// The site keeps the link. Unless one of its paths already comes from the pit, the path is found over the next turns.
	const auto& abodes = registry.Get<const Town>(town).abodes;
	const bool hasPit = std::ranges::any_of(
	    abodes, [&registry](entt::entity abode) { return registry.Valid(abode) && registry.AllOf<StoragePit>(abode); });
	if (hasPit && !registry.AllOf<FootpathLink>(site))
	{
		const auto gate =
		    ws::TurnedPoint(Across(registry.Get<const Transform>(site).position), registry.Get<const WorshipSite>(site).facing,
		                    _world->SitePoint(ws::k_GatePoint).value_or(glm::vec3(0.0f)));
		registry.Assign<FootpathLink>(site, glm::vec3(gate.x, _world->LandHeightAt(gate), gate.y),
		                              std::vector<Footpath::Id> {});
	}
	if (hasPit && Locator::footpathSystem::has_value())
	{
		Locator::footpathSystem::value().TownJoinedSite(site, town);
	}
	auto& towns = registry.Get<WorshipSite>(site).towns;
	towns.insert(towns.begin(), town);
	// The site keeps an icon for each miracle the town's hands show
	if (Locator::spellIconSystem::has_value())
	{
		Locator::spellIconSystem::value().TownJoinedSite(site, town);
	}
}

void WorshipSiteSystem::AddTownIfMissing(entt::entity site, entt::entity town)
{
	const auto& towns = _world->Entities().Get<const WorshipSite>(site).towns;
	if (std::ranges::find(towns, town) == towns.end())
	{
		AddTown(site, town);
	}
}

void WorshipSiteSystem::Built(entt::entity site)
{
	auto& registry = _world->Entities();
	// Its building site goes first, then it leaves the towns that were asked to build it
	_world->CloseBuildingSite(site);
	auto& component = registry.Get<WorshipSite>(site);
	component.buildRequests.clear();
	// It stands whole and is drawn as itself. Its altar shows only when the altar itself is built.
	registry.Remove<BuildProgress>(site);
	// The land under it is painted again
	ecs::finished_buildings::Note(registry, site);
}

std::vector<entt::entity> WorshipSiteSystem::TownsOf(PlayerNames player) const
{
	std::vector<std::pair<uint32_t, entt::entity>> owned;
	_world->Entities().Each<const Town>([&owned, player](entt::entity entity, const Town& town) {
		if (town.owner == player)
		{
			owned.emplace_back(town.gained, entity);
		}
	});
	std::ranges::sort(owned);
	std::vector<entt::entity> towns;
	towns.reserve(owned.size());
	std::ranges::transform(owned, std::back_inserter(towns), [](const auto& pair) { return pair.second; });
	return towns;
}

std::optional<glm::vec2> WorshipSiteSystem::PlaceAt(entt::entity site, SitePlace place) const
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site) || !registry.AllOf<WorshipSite, Transform>(site))
	{
		return std::nullopt;
	}
	const auto& component = registry.Get<const WorshipSite>(site);
	const auto at = Across(registry.Get<const Transform>(site).position);
	std::optional<glm::vec3> point;
	switch (place)
	{
	case SitePlace::Gate:
		point = _world->SitePoint(ws::k_GatePoint);
		break;
	case SitePlace::Rest:
		point = _world->SitePoint(ws::k_RestPoint);
		break;
	case SitePlace::Altar:
		point = _world->SitePoint(ws::k_AltarPoint);
		break;
	case SitePlace::Door:
		point = _world->SiteDoor();
		break;
	case SitePlace::Centre:
		point = ws::k_CentrePoint;
		break;
	case SitePlace::Standing:
		point = _world->SitePoint(magic::spell_icons::k_FirstSitePoint);
		break;
	}
	if (!point.has_value())
	{
		return std::nullopt;
	}
	return ws::TurnedPoint(at, component.facing, *point);
}

std::optional<glm::vec3> WorshipSiteSystem::DancePosition(entt::entity site) const
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site) || !registry.AllOf<WorshipSite, Transform>(site))
	{
		return std::nullopt;
	}
	const auto point = _world->SitePoint(ws::k_DancePoint);
	if (!point.has_value())
	{
		return std::nullopt;
	}
	const auto at = ws::TurnedPoint(Across(registry.Get<const Transform>(site).position),
	                                registry.Get<const WorshipSite>(site).facing, *point);
	return glm::vec3(at.x, _world->LandHeightAt(at) + point->y, at.y);
}

std::optional<float> WorshipSiteSystem::StandingHeight(entt::entity site) const
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site) || !registry.AllOf<WorshipSite, Transform>(site))
	{
		return std::nullopt;
	}
	const auto point = _world->SitePoint(magic::spell_icons::k_FirstSitePoint);
	if (!point.has_value())
	{
		return std::nullopt;
	}
	return registry.Get<const Transform>(site).position.y + point->y;
}

std::optional<float> WorshipSiteSystem::GateHeight(entt::entity site) const
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site) || !registry.AllOf<WorshipSite, Transform>(site))
	{
		return std::nullopt;
	}
	const auto point = _world->SitePoint(ws::k_GatePoint);
	if (!point.has_value())
	{
		return std::nullopt;
	}
	return registry.Get<const Transform>(site).position.y + point->y;
}

void WorshipSiteSystem::AddWorshipper(entt::entity site, entt::entity villager)
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site) || villager == entt::null)
	{
		return;
	}
	auto& worshippers = registry.Get<WorshipSite>(site).worshippers;
	if (std::ranges::find(worshippers, villager) == worshippers.end())
	{
		worshippers.insert(worshippers.begin(), villager);
	}
}

void WorshipSiteSystem::RemoveWorshipper(entt::entity site, entt::entity villager)
{
	auto& registry = _world->Entities();
	if (registry.Valid(site))
	{
		std::erase(registry.Get<WorshipSite>(site).worshippers, villager);
	}
}

bool WorshipSiteSystem::IsWorshipper(entt::entity site, entt::entity villager) const
{
	auto& registry = _world->Entities();
	if (!registry.Valid(site))
	{
		return false;
	}
	const auto& worshippers = registry.Get<const WorshipSite>(site).worshippers;
	return std::ranges::find(worshippers, villager) != worshippers.end();
}

float WorshipSiteSystem::WorshipSpeed(entt::entity site) const
{
	const auto* dance = DanceOf(site);
	return dance != nullptr ? dance->speed : 0.0f;
}

float WorshipSiteSystem::ChantsPerDancer(entt::entity site) const
{
	const auto* chants = _world->Entities().TryGet<const WorshipChants>(site);
	return chants != nullptr ? chants->chantsPerDancer : 0.0f;
}

uint32_t WorshipSiteSystem::FoodInPot(entt::entity site) const
{
	auto& registry = _world->Entities();
	const auto pot = registry.Get<const WorshipSite>(site).foodPot;
	const auto* data = registry.Valid(pot) ? registry.TryGet<const Pot>(pot) : nullptr;
	return data != nullptr ? data->amount : 0u;
}

int32_t WorshipSiteSystem::FoodNeededFromTown(entt::entity site) const
{
	return ecs::worshipper_rules::FoodNeededFromTown(DancersFoodNeed(site), FoodInPot(site),
	                                                 _world->Entities().Get<const WorshipSite>(site).foodOnTheWay);
}

float WorshipSiteSystem::DesireForFood(entt::entity site) const
{
	return ecs::worshipper_rules::SiteDesireForFood(DancersFoodNeed(site), FoodInPot(site));
}

float WorshipSiteSystem::DancersFoodNeed(entt::entity site) const
{
	auto& registry = _world->Entities();
	const auto& component = registry.Get<const WorshipSite>(site);
	// Each villager dancing wants what its belly lacks of its dinner
	std::vector<float> bellies;
	std::vector<int32_t> dinners;
	if (Locator::infoConstants::has_value() && ecs::dances::IsDance(registry, component.dance))
	{
		const auto& info = Locator::infoConstants::value().villager;
		const auto count = ecs::dances::DancerCount(registry, component.dance);
		bellies.reserve(count);
		dinners.reserve(count);
		ecs::dances::ForEachDancer(registry, component.dance, [&](entt::entity dancer) {
			if (const auto* person = registry.TryGet<const Villager>(dancer))
			{
				bellies.push_back(person->food);
				const auto& row = info.at(static_cast<size_t>(RowOf(*person, GVillagerInfo::Find)));
				dinners.push_back(static_cast<int32_t>(row.foodReqiredForDinner));
			}
		});
	}
	return ecs::worshipper_rules::DancersFoodNeed(bellies, dinners);
}

void WorshipSiteSystem::RemoveFoodOnTheWay(entt::entity site, int32_t amount)
{
	auto& registry = _world->Entities();
	if (registry.Valid(site))
	{
		registry.Get<WorshipSite>(site).foodOnTheWay -= amount;
	}
}
