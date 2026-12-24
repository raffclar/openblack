/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "ScriptFlocks.h"

#include <algorithm>
#include <iterator>
#include <optional>
#include <utility>
#include <vector>

#include <glm/gtx/vec_swizzle.hpp>

#include "Common/GUtilsDistance.h"
#include "ECS/Components/Animal.h"
#include "ECS/Components/Flock.h"
#include "ECS/Components/ScriptControl.h"
#include "ECS/Components/Transform.h"
#include "ECS/Components/WallHug.h"
#include "ECS/Registry.h"
#include "ECS/ScriptFlockRules.h"

using namespace openblack;
using namespace openblack::ecs;
using namespace openblack::ecs::components;
using map_coords::MapCoords;

namespace
{
/// The members' places in line, the first to the last
std::vector<uint8_t> Orders(const Registry& registry, const Flock& flock)
{
	std::vector<uint8_t> orders;
	orders.reserve(flock.members.size());
	std::ranges::transform(flock.members, std::back_inserter(orders), [&registry](entt::entity member) {
		const auto* membership = registry.TryGet<const FlockMember>(member);
		return membership != nullptr ? membership->order : uint8_t {0};
	});
	return orders;
}

/// Puts a living in a flock's line by its place, without anything else
void Insert(Registry& registry, Flock& flock, entt::entity living)
{
	const auto* membership = registry.TryGet<const FlockMember>(living);
	const auto order = membership != nullptr ? membership->order : uint8_t {0};
	const auto at = script_flock_rules::InsertAt(Orders(registry, flock), order);
	flock.members.insert(flock.members.begin() + static_cast<std::ptrdiff_t>(at), living);
}

/// The flock a living is in, as it keeps it: an animal in its own data, any other living in its membership
entt::entity* FlockField(Registry& registry, entt::entity living)
{
	if (!registry.Valid(living))
	{
		return nullptr;
	}
	if (auto* animal = registry.TryGet<Animal>(living))
	{
		return &animal->flock;
	}
	auto* membership = registry.TryGet<FlockMember>(living);
	return membership != nullptr ? &membership->flock : nullptr;
}

FlockMember& Membership(Registry& registry, entt::entity living)
{
	if (auto* membership = registry.TryGet<FlockMember>(living))
	{
		return *membership;
	}
	return registry.Assign<FlockMember>(living);
}
} // namespace

entt::entity script_flocks::Create(Registry& registry, const MapCoords& place)
{
	const auto flock = registry.Create();
	registry.Assign<Flock>(flock, Flock {.place = place, .savedPlace = place});
	return flock;
}

void script_flocks::Destroy(Registry& registry, entt::entity flock)
{
	if (!IsFlock(registry, flock))
	{
		return;
	}
	for (const auto member : registry.Get<const Flock>(flock).members)
	{
		if (auto* field = FlockField(registry, member); field != nullptr && *field == flock)
		{
			*field = entt::null;
		}
	}
	registry.Destroy(flock);
}

bool script_flocks::IsFlock(const Registry& registry, entt::entity thing)
{
	return thing != entt::null && registry.Valid(thing) && registry.AllOf<Flock>(thing);
}

bool script_flocks::IsMember(const Registry& registry, entt::entity flock, entt::entity living)
{
	if (!IsFlock(registry, flock))
	{
		return false;
	}
	const auto& members = registry.Get<const Flock>(flock).members;
	return std::ranges::find(members, living) != members.end();
}

entt::entity script_flocks::FlockOf(const Registry& registry, entt::entity living)
{
	if (!registry.Valid(living))
	{
		return entt::null;
	}
	entt::entity flock = entt::null;
	if (const auto* animal = registry.TryGet<const Animal>(living))
	{
		flock = animal->flock;
	}
	else if (const auto* membership = registry.TryGet<const FlockMember>(living))
	{
		flock = membership->flock;
	}
	return IsFlock(registry, flock) ? flock : entt::null;
}

std::size_t script_flocks::Size(const Registry& registry, entt::entity flock)
{
	return IsFlock(registry, flock) ? registry.Get<const Flock>(flock).members.size() : 0;
}

std::size_t script_flocks::ScriptSize(const Registry& registry, entt::entity flock)
{
	if (!IsFlock(registry, flock))
	{
		return 0;
	}
	const auto& data = registry.Get<const Flock>(flock);
	const auto& members = data.members;
	// Only the circus of The Slavers has a calm flock. All other scripts count every member (deviation 284)
	if (data.calm == 0)
	{
		return members.size();
	}
	const auto merged = std::ranges::count_if(members, [&registry, flock](entt::entity member) {
		const auto* mark = registry.Valid(member) ? registry.TryGet<const MergedIntoScriptFlock>(member) : nullptr;
		return mark != nullptr && mark->flock == flock;
	});
	return members.size() - static_cast<std::size_t>(merged);
}

void script_flocks::MarkMergedIn(Registry& registry, entt::entity living, entt::entity flock)
{
	if (registry.Valid(living))
	{
		registry.AssignOrReplace<MergedIntoScriptFlock>(living, MergedIntoScriptFlock {.flock = flock});
	}
}

entt::entity script_flocks::Leader(const Registry& registry, entt::entity flock)
{
	if (!IsFlock(registry, flock))
	{
		return entt::null;
	}
	const auto& members = registry.Get<const Flock>(flock).members;
	return members.empty() ? entt::null : members.back();
}

bool script_flocks::AddLiving(Registry& registry, entt::entity flock, entt::entity living)
{
	// A shepherd joining another flock stops herding the one it had
	if (const auto previous = FlockOf(registry, living); previous != entt::null && previous != flock)
	{
		if (auto& data = registry.Get<Flock>(previous); data.shepherd == living)
		{
			data.shepherd = entt::null;
		}
	}
	// A living that joins by this way counts in the flock, also when a merge put it there before
	if (registry.Valid(living))
	{
		registry.Remove<MergedIntoScriptFlock>(living);
	}
	// It leaves whatever flock it was in, this one too, and a flock left empty goes
	Remove(registry, living, true);
	if (!IsFlock(registry, flock) || IsMember(registry, flock, living))
	{
		return false;
	}
	if (auto* animal = registry.TryGet<Animal>(living))
	{
		animal->flock = flock;
	}
	else
	{
		Membership(registry, living).flock = flock;
	}
	Insert(registry, registry.Get<Flock>(flock), living);
	return true;
}

void script_flocks::AddLeader(Registry& registry, entt::entity flock, entt::entity living)
{
	if (!IsFlock(registry, flock))
	{
		return;
	}
	// A living that becomes the leader counts in the flock, also when a merge put it there before
	if (registry.Valid(living))
	{
		registry.Remove<MergedIntoScriptFlock>(living);
	}
	const auto leader = Leader(registry, flock);
	if (leader == living)
	{
		return;
	}
	std::optional<uint8_t> lastOrder;
	if (leader != entt::null)
	{
		const auto* leaderMembership = registry.TryGet<const FlockMember>(leader);
		lastOrder = leaderMembership != nullptr ? leaderMembership->order : uint8_t {0};
	}
	Membership(registry, living).order = script_flock_rules::LeaderOrder(lastOrder);
	if (IsMember(registry, flock, living))
	{
		// A member already moves to its new place in line
		auto& data = registry.Get<Flock>(flock);
		std::erase(data.members, living);
		Insert(registry, data, living);
		return;
	}
	AddLiving(registry, flock, living);
}

void script_flocks::Remove(Registry& registry, entt::entity living, bool deleteWhenEmpty)
{
	auto* field = FlockField(registry, living);
	if (field == nullptr)
	{
		return;
	}
	const auto flock = *field;
	*field = entt::null;
	if (!IsFlock(registry, flock))
	{
		return;
	}
	auto& data = registry.Get<Flock>(flock);
	if (std::erase(data.members, living) == 0)
	{
		return;
	}
	if (data.members.empty() && deleteWhenEmpty)
	{
		Destroy(registry, flock);
	}
}

void script_flocks::RemoveAtDeath(Registry& registry, entt::entity living)
{
	const auto flock = FlockOf(registry, living);
	const bool heldByScript = flock != entt::null && registry.Valid(flock) && registry.AllOf<InScript>(flock);
	Remove(registry, living, !heldByScript);
}

bool script_flocks::RemoveIntoHand(Registry& registry, entt::entity animal)
{
	const auto flock = FlockOf(registry, animal);
	const bool controlledByScript = flock != entt::null && registry.AllOf<ScriptControlled>(flock);
	Remove(registry, animal, !controlledByScript);
	return controlledByScript;
}

entt::entity script_flocks::SeparateIntoNewFlock(Registry& registry, entt::entity living)
{
	const auto old = FlockOf(registry, living);
	if (old == entt::null)
	{
		return entt::null;
	}
	const auto& oldData = registry.Get<const Flock>(old);
	const auto domainRadius = oldData.domainRadius;
	const auto flockDistance = oldData.flockDistance;
	Remove(registry, living, false);
	const auto own = Create(registry, PositionOf(registry, living));
	AddLiving(registry, own, living);
	auto& ownData = registry.Get<Flock>(own);
	ownData.domainRadius = domainRadius;
	ownData.flockDistance = flockDistance;
	return own;
}

MapCoords script_flocks::PositionOf(const Registry& registry, entt::entity living)
{
	const auto* transform = registry.TryGet<const Transform>(living);
	return transform != nullptr ? map_coords::FromMetres(glm::xz(transform->position)) : MapCoords {};
}

bool script_flocks::AllMembersWithinFlockDistance(const Registry& registry, entt::entity flock)
{
	if (!IsFlock(registry, flock))
	{
		return true;
	}
	const auto& data = registry.Get<const Flock>(flock);
	const auto centre = Position(registry, flock);
	const auto limit = static_cast<float>(data.flockDistance);
	return std::ranges::none_of(data.members, [&](entt::entity member) {
		return limit < gutils::GetDistanceInMetres(centre, PositionOf(registry, member));
	});
}

MapCoords script_flocks::Position(const Registry& registry, entt::entity flock)
{
	const auto leader = Leader(registry, flock);
	if (leader != entt::null && registry.Valid(leader))
	{
		return PositionOf(registry, leader);
	}
	return IsFlock(registry, flock) ? registry.Get<const Flock>(flock).place : MapCoords {};
}

void script_flocks::MoveTo(Registry& registry, entt::entity flock, const MapCoords& place)
{
	if (!IsFlock(registry, flock))
	{
		return;
	}
	// The leader's goal changes, but it isn't sent there
	const auto leader = Leader(registry, flock);
	if (auto* wallHug = leader != entt::null && registry.Valid(leader) ? registry.TryGet<WallHug>(leader) : nullptr)
	{
		wallHug->goalPlace = {place.x, place.z};
		wallHug->goalHeight = place.altitude;
	}
	registry.Get<Flock>(flock).place = place;
}

void script_flocks::Place(Registry& registry, entt::entity flock, const MapCoords& place)
{
	if (!IsFlock(registry, flock))
	{
		return;
	}
	registry.Get<Flock>(flock).place = place;
}

entt::entity script_flocks::MemberToDetach(const Registry& registry, entt::entity flock,
                                           const std::function<uint32_t(uint32_t)>& random)
{
	const auto exclude = Size(registry, flock) > 1 ? Leader(registry, flock) : entt::null;
	return RandomMember(registry, flock, exclude, random);
}

entt::entity script_flocks::RandomMember(const Registry& registry, entt::entity flock, entt::entity exclude,
                                         const std::function<uint32_t(uint32_t)>& random)
{
	const auto size = Size(registry, flock);
	if (size == 0)
	{
		return entt::null;
	}
	const auto count = static_cast<uint32_t>(exclude != entt::null && size > 1 ? size - 1 : size);
	const auto drawn = random(count);
	const auto& members = registry.Get<const Flock>(flock).members;
	for (uint32_t index = 0; index < members.size(); ++index)
	{
		if (index >= drawn && members[index] != exclude)
		{
			return members[index];
		}
	}
	return entt::null;
}

std::vector<entt::entity> script_flocks::TownFlocks(const Registry& registry, entt::entity town)
{
	std::vector<std::pair<uint32_t, entt::entity>> found;
	registry.Each<const Flock>([&](entt::entity flock, const Flock& data) {
		if (data.town == town)
		{
			found.emplace_back(data.made, flock);
		}
	});
	std::ranges::sort(found, [](const auto& a, const auto& b) { return a.first > b.first; });
	std::vector<entt::entity> flocks;
	flocks.reserve(found.size());
	std::ranges::transform(found, std::back_inserter(flocks), [](const auto& pair) { return pair.second; });
	return flocks;
}

std::vector<entt::entity> script_flocks::TownAnimals(const Registry& registry, entt::entity town)
{
	std::vector<entt::entity> animals;
	for (const auto flock : TownFlocks(registry, town))
	{
		std::ranges::copy_if(registry.Get<const Flock>(flock).members, std::back_inserter(animals),
		                     [&](entt::entity member) { return registry.Valid(member) && registry.AllOf<Animal>(member); });
	}
	return animals;
}
