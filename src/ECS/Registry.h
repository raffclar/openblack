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

#include <atomic>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string_view>
#include <tuple>
#include <type_traits>

#include <entt/core/type_info.hpp>
#include <entt/entity/entity.hpp>
#include <entt/entity/helper.hpp>
#include <entt/entity/registry.hpp>
#include <entt/signal/sigh.hpp>

#include "ECS/DrawLayoutComponents.h"
#include "ECS/Reflection/RowMarks.h"
#include "ECS/RegistryContext.h"
#include "ECS/ThingWrites.h"

namespace openblack
{
class Camera;
}

namespace openblack::ecs
{
class DrawReadWatch;
} // namespace openblack::ecs

namespace openblack::graphics
{
class DebugLines;
class ShaderManager;
} // namespace openblack::graphics

namespace openblack::ecs::town_census
{
struct Caches;
}

namespace openblack::ecs::reaction_groups
{
struct Counts;
}

namespace openblack::living_turn
{
template <typename Id>
struct Kept;
}

namespace openblack::ecs::components
{
struct FixedOutline;
struct MapCellResident;
struct MapPlace;
struct Mesh;
struct Transform;
} // namespace openblack::ecs::components

namespace openblack::ecs
{
struct KeptStores;

/// The components whose every write marks the row of the entity for the hash of the world (see reflection::RowMarks).
/// The registry gives these components only for a read. A write goes through Assign, AssignOrReplace or Write. These
/// components have large rows that seldom change.
template <typename Component>
inline constexpr bool k_MarksHashRows = false;
template <>
inline constexpr bool k_MarksHashRows<components::FixedOutline> = true;
template <>
inline constexpr bool k_MarksHashRows<components::MapCellResident> = true;
template <>
inline constexpr bool k_MarksHashRows<components::MapPlace> = true;

/// The components whose every write marks the thing in ThingChanges: the place, the model and the map's cells of a thing.
/// A request for one of these components that can change it marks the thing.
template <typename Component>
inline constexpr bool k_MarksThingWrites = false;
template <>
inline constexpr bool k_MarksThingWrites<components::Transform> = true;
template <>
inline constexpr bool k_MarksThingWrites<components::Mesh> = true;
template <>
inline constexpr bool k_MarksThingWrites<components::MapCellResident> = true;

/// A request for a component that can change the place, the model or the map's cells of a thing
template <typename Component>
inline constexpr bool k_WritesThing = !std::is_const_v<Component> && k_MarksThingWrites<std::remove_cv_t<Component>>;

/// A request for a component that can change it with no mark of its row
template <typename Component>
inline constexpr bool k_WritesWithNoMark = !std::is_const_v<Component> && k_MarksHashRows<std::remove_cv_t<Component>>;

class Registry
{
public:
	/// Tells if the renderer draws the entities of a registry
	enum class Drawn : uint8_t
	{
		Yes,
		No,
	};

	Registry();
	/// A registry that the renderer does not draw does not mark the draw when its entities change
	explicit Registry(Drawn drawn);
	decltype(auto) Create() { return _registry.create(); }
	template <typename It>
	void Create(It first, It last)
	{
		_registry.create(first, last);
	}
	virtual void Release(entt::entity entity);
	template <typename It>
	void Release(It first, It last)
	{
		ENTT_ASSERT(std::all_of(first, last, [](const auto entt) { return orphan(entt); }), "Non-orphan entity");
		_registry.storage<entt::entity>().erase(std::move(first), std::move(last));
	}
	virtual void Destroy(entt::entity entity);
	template <typename It>
	void Destroy(It first, It last)
	{
		SetLayoutDirty();
		_registry.destroy(first, last);
	}
	template <typename Component, typename... Args>
	decltype(auto) Assign(entt::entity entity, [[maybe_unused]] Args&&... args)
	{
		ComponentsChanged<Component>();
		return _registry.emplace<Component>(entity, std::forward<Args>(args)...);
	}
	template <typename Component, typename... Args>
	decltype(auto) AssignOrReplace(entt::entity entity, [[maybe_unused]] Args&&... args)
	{
		ComponentsChanged<Component>();
		return _registry.emplace_or_replace<Component>(entity, std::forward<Args>(args)...);
	}
	template <typename Component, typename... Other>
	decltype(auto) Remove(entt::entity entity)
	{
		ComponentsChanged<Component, Other...>();
		return _registry.remove<Component, Other...>(entity);
	}
	/// What is drawn has moved: the instances are uploaded again
	virtual void SetDirty();
	/// Entities came or went, or gained or lost what they are drawn as: the draw lists are made again as well
	virtual void SetLayoutDirty();
	virtual RegistryContext& Context();
	[[nodiscard]] virtual const RegistryContext& Context() const;
	virtual void Reset();
	/// The next Reset gives the entities after it the ids of a new registry, and forgets the ids of the entities before
	/// it. Every computer of a network game loads its land this way, so that the entities have the same ids on each,
	/// whatever ran before the land.
	void SetFreshIdsAtNextReset() noexcept { _freshIdsAtNextReset = true; }
	template <typename Component>
	size_t Size()
	{
		NoteRead<Component>("Size");
		return _registry.storage<Component>().size();
	}
	template <typename... Components>
	[[nodiscard]] bool AllOf(entt::entity entity) const
	{
		NoteRead<Components...>("AllOf");
		return _registry.all_of<Components...>(entity);
	}
	template <typename... Components>
	[[nodiscard]] bool AnyOf(entt::entity entity) const
	{
		NoteRead<Components...>("AnyOf");
		return _registry.any_of<Components...>(entity);
	}
	template <typename... Components>
	decltype(auto) Get(entt::entity entity)
	{
		static_assert(!(k_WritesWithNoMark<Components> || ...), "Ask for a const component, or change it with Write");
		NoteRead<Components...>("Get");
		MarkThingWrite<Components...>(entity);
		return _registry.get<Components...>(entity);
	}
	template <typename... Components>
	[[nodiscard]] decltype(auto) Get(entt::entity entity) const
	{
		NoteRead<Components...>("Get");
		return _registry.get<Components...>(entity);
	}
	template <typename... Components>
	decltype(auto) TryGet(entt::entity entity)
	{
		static_assert(!(k_WritesWithNoMark<Components> || ...), "Ask for a const component, or change it with Write");
		NoteRead<Components...>("TryGet");
		MarkThingWrite<Components...>(entity);
		return _registry.try_get<Components...>(entity);
	}
	template <typename... Components>
	[[nodiscard]] decltype(auto) TryGet(entt::entity entity) const
	{
		NoteRead<Components...>("TryGet");
		return _registry.try_get<Components...>(entity);
	}
	template <typename... Components>
	[[nodiscard]] decltype(auto) Front() const
	{
		NoteRead<Components...>("Front");
		return _registry.view<Components...>().front();
	}
	template <typename... Components, typename... Exclude, typename Func>
	decltype(auto) Each(Func func, Exclude... exclude)
	{
		static_assert(!(k_WritesWithNoMark<Components> || ...), "Ask for a const component, or change it with Write");
		NoteRead<Components...>("Each");
		const auto view = _registry.view<Components...>(exclude...);
		if constexpr ((k_WritesThing<Components> || ...))
		{
			for (const auto entity : view)
			{
				_thingWrites.Mark(entity);
			}
		}
		return view.each(func);
	}
	/// Changes the component of an entity in place, and marks the row for the hash of the world. The function gets the
	/// component and gives the result.
	template <typename Component, typename Func>
	decltype(auto) Write(entt::entity entity, Func func)
	{
		NoteRead<Component>("Write");
		auto& value = _registry.get<Component>(entity);
		_rowMarks.Mark(entt::type_hash<Component>::value(), entity);
		MarkThingWrite<Component>(entity);
		return func(value);
	}
	/// The things whose place, model or map cells can have changed: each request that can write their Transform, Mesh or
	/// MapCellResident marks them, and so do the gain and the loss of these components, of DeadTree and of Flowers. A
	/// direct write to the stores and an empty registry mark all things. Each reader of ThingWrites::Reader takes its own
	/// marks. A take changes no component, thus a reader of a const registry can take them too.
	[[nodiscard]] ThingWrites& ThingChanges() const noexcept { return _thingWrites; }
	/// The things that gained or lost a component of InstanceWalkKinds, InstanceWalkPlaceKinds or InstanceWalkShapeKinds
	/// since the last take. Only the reader ThingWrites::Reader::InstanceWalk takes these marks.
	[[nodiscard]] ThingWrites& InstanceWalkKindChanges() const noexcept { return _instanceWalkKinds; }
	/// Goes up each time the walk over the things with a model can visit other things or visit them in another order: a
	/// thing gains or loses a model, or a thing with a model gains or loses a component of InstanceWalkOrderKinds. It
	/// also goes up when the registry is emptied and after a direct write to the stores.
	[[nodiscard]] uint64_t InstanceWalkOrderChanges() const noexcept
	{
		return _instanceWalkOrder.load(std::memory_order_acquire);
	}
	/// Gives the marks of the rows since the last call to the marks of a hash memo (see reflection::RowMarks::GiveTo)
	void GiveRowMarks(reflection::RowMarks& taker) { _rowMarks.GiveTo(taker, &_registry); }
	template <typename... Components, typename... Exclude, typename Func>
	[[nodiscard]] decltype(auto) Each(Func func, Exclude... exclude) const
	{
		NoteRead<Components...>("Each");
		return _registry.view<Components...>(exclude...).each(func);
	}
	/// The first entity in the order of Each that has the components and that the test accepts, or none. The search stops
	/// at that entity. The test takes the entity and its components, as the function of Each does.
	template <typename... Components, typename Test>
	[[nodiscard]] std::optional<entt::entity> FindFirst(Test test) const
	{
		NoteRead<Components...>("FindFirst");
		for (const auto found : _registry.view<Components...>().each())
		{
			if (std::apply(test, found))
			{
				return std::get<0>(found);
			}
		}
		return std::nullopt;
	}
	template <typename Component>
	[[nodiscard]] decltype(auto) ToEntity(const Component& component) const
	{
		NoteRead<Component>("ToEntity");
		const auto* storage = _registry.template storage<Component>();
		return entt::to_entity(*storage, component);
	}
	template <typename Dst, typename Src>
	decltype(auto) As(Src& component)
	{
		return Get<Dst>(ToEntity(component));
	}
	template <typename Dst, typename Src>
	decltype(auto) As(const Src& component) const
	{
		return Get<Dst>(ToEntity(component));
	}
	template <typename... Components>
	[[nodiscard]] decltype(auto) Size() const
	{
		NoteRead<Components...>("Size");
		return _registry.view<Components...>().size();
	}
	[[nodiscard]] decltype(auto) Valid(entt::entity entity) const
	{
		NoteRead<>("Valid");
		return _registry.valid(entity);
	}
	/// The registry beneath, read without knowing its component types, as the debug inspector lists entities
	[[nodiscard]] const entt::registry& Underlying() const
	{
		NoteRead<>("Underlying");
		return _registry;
	}
	/// The same written to, as the debug inspector adds, removes and sets components by their names; whoever writes
	/// through it marks what is drawn as changed. A direct write to a value also calls StoresWritten.
	[[nodiscard]] entt::registry& Underlying()
	{
		NoteRead<>("Underlying");
		return _registry;
	}
	/// Told whenever an entity gains a component, or loses one (also as it is destroyed)
	template <typename Component>
	[[nodiscard]] decltype(auto) OnConstruct()
	{
		return _registry.on_construct<Component>();
	}
	template <typename Component>
	[[nodiscard]] decltype(auto) OnDestroy()
	{
		return _registry.on_destroy<Component>();
	}
	/// Told just before an entity goes through Destroy, while it and its components are all still there. Not told for
	/// the entities that go together, nor when the registry is emptied.
	[[nodiscard]] entt::sink<entt::sigh<void(entt::entity)>> OnDestroying() { return entt::sink {_destroying}; }
	/// Every entity made since the registry was last emptied, those destroyed since too: the statistics' count of the
	/// objects made on the land
	[[nodiscard]] uint32_t GetEntitiesMade() const noexcept { return _entitiesMade; }
	/// Goes up each time the registry is emptied, as before a land or a saved world loads. A load can give an entity the
	/// same id and version that it had before, so a cache that keeps data by entity also keeps this number.
	[[nodiscard]] uint32_t GetResets() const noexcept { return _resets; }
	/// How many entities went from the registry since it was made, however they went. The count only goes up: emptying
	/// the registry counts too.
	[[nodiscard]] uint64_t GetEntitiesGone() const noexcept { return _entitiesGone; }
	/// Goes up each time a villager, an abode or a miracle dispenser comes, goes or is replaced, and each time the code
	/// tells of a new town for one of them. Lists of the members of the towns are right while this number stays.
	[[nodiscard]] uint64_t GetTownMemberChanges() const noexcept { return _townMemberChanges; }
	/// Tell the registry that a villager, an abode or a miracle dispenser has a different town now. The counts of the
	/// people of the towns come again from a walk of all villagers at the next read.
	void TownMembersChanged() noexcept;
	/// Tell the registry that this villager has a different town now
	void TownMembersChanged(entt::entity villager);
	/// Goes up each time a town comes, goes or is replaced, and each time the code tells of a new town number
	[[nodiscard]] uint64_t GetTownChanges() const noexcept { return _townChanges; }
	/// Tell the registry that a town has a different number now
	void TownsChanged() noexcept { ++_townChanges; }
	/// The lists of the towns and their members (see town_census). The registry keeps them, not its context, because
	/// a load and a world state copy the context. A read of the lists can make them again, also through a const registry.
	[[nodiscard]] town_census::Caches& TownCaches() const noexcept { return *_townCaches; }
	/// The list of the living things in the order of their turn (see living_turn::Kept). The registry keeps it, not its
	/// context, for the same reason as the lists of the towns.
	[[nodiscard]] living_turn::Kept<entt::entity>& KeptLivingList() const noexcept { return *_livingList; }
	/// The counts of the members of the group of each reaction (see reaction_groups)
	[[nodiscard]] reaction_groups::Counts& ReactionGroupCounts() const noexcept { return *_reactionGroups; }
	/// Tell the registry that a direct write to the stores can change the list of the living things and the members of
	/// the reactions. They come again from a walk of the world at their next use.
	void StoresWritten() noexcept;
	/// The stores of the components that the rules of life and the walks test most (see KeptStores)
	[[nodiscard]] const KeptStores& Kept() const noexcept { return *_kept; }
	Registry(const Registry&) = delete;
	Registry& operator=(const Registry&) = delete;
	virtual ~Registry();

	/// The watch counts the reads of the draw of this registry, with the name of the registry, until the next call. Give
	/// no watch to stop. The turns can read the registry on their own thread meanwhile, thus the watch is atomic. The name
	/// changes only while no watch is set.
	void WatchReads(DrawReadWatch* watch, std::string_view name) noexcept
	{
		if (watch == nullptr)
		{
			_readWatch.store(nullptr, std::memory_order_release);
			return;
		}
		_readWatchName = name;
		_readWatch.store(watch, std::memory_order_release);
	}

protected:
	/// The watch of the draw's reads counts a read of these components (see WatchReads)
	template <typename... Components>
	void NoteRead([[maybe_unused]] std::string_view call) const noexcept
	{
#if defined(OPENBLACK_DEVELOPER_TOOLS)
		if (_readWatch.load(std::memory_order_relaxed) != nullptr) [[unlikely]]
		{
			NoteReadOf(call, {entt::type_name<Components>::value()...});
		}
#endif
	}
	void NoteReadOf(std::string_view call, std::initializer_list<std::string_view> components) const noexcept;

	/// What is drawn changes with the components an entity gains or loses (see k_ChangesDrawLayout)
	template <typename... Components>
	void ComponentsChanged()
	{
		if constexpr ((k_ChangesDrawLayout<Components> || ...))
		{
			SetLayoutDirty();
		}
		else
		{
			SetDirty();
		}
	}

	entt::registry _registry;

private:
	std::atomic<DrawReadWatch*> _readWatch {nullptr};
	std::string_view _readWatchName;
	void EntityMade(entt::registry& /*registry*/, entt::entity /*entity*/) { ++_entitiesMade; }
	void EntityGone(entt::registry& /*registry*/, entt::entity /*entity*/) { ++_entitiesGone; }
	/// A living that goes leaves its flock. A flock that it leaves with no members goes too.
	void LivingGone(entt::registry& registry, entt::entity living);
	/// In Creature Isle, the tykes of a creature that goes are no longer tykes
	void CreatureGone(entt::registry& registry, entt::entity creature);
	void TownMemberChanged(entt::registry& /*registry*/, entt::entity /*entity*/) noexcept { ++_townMemberChanges; }
	void TownChanged(entt::registry& /*registry*/, entt::entity /*entity*/) noexcept { ++_townChanges; }
	void CountedVillagerChanged(entt::registry& registry, entt::entity entity);
	void CountedVillagerGoing(entt::registry& registry, entt::entity entity);
	void CountedDiscipleGoing(entt::registry& registry, entt::entity entity);
	void LivingChanged(entt::registry& registry, entt::entity entity);
	void ReactionChanged(entt::registry& registry, entt::entity entity);
	void ReactionGoing(entt::registry& registry, entt::entity entity);
	template <typename Component>
	void ConnectLiving()
	{
		_registry.on_construct<Component>().template connect<&Registry::LivingChanged>(*this);
		_registry.on_destroy<Component>().template connect<&Registry::LivingChanged>(*this);
	}
	/// Marks the thing when a request for these components can change its place, its model or its map cells
	template <typename... Components>
	void MarkThingWrite(entt::entity entity) noexcept
	{
		if constexpr ((k_WritesThing<Components> || ...))
		{
			_thingWrites.Mark(entity);
		}
	}
	void ThingChanged(entt::registry& /*registry*/, entt::entity entity) noexcept { _thingWrites.Mark(entity); }
	void InstanceWalkKindChanged(entt::registry& /*registry*/, entt::entity entity) noexcept
	{
		_instanceWalkKinds.Mark(entity);
	}
	void InstanceWalkOrderChanged(entt::registry& /*registry*/, entt::entity /*entity*/) noexcept
	{
		_instanceWalkOrder.fetch_add(1, std::memory_order_acq_rel);
	}
	/// A change to a thing with a model changes the walk
	void InstanceWalkModelOrderChanged(entt::registry& registry, entt::entity entity);
	template <typename... Components>
	void ConnectInstanceWalkKinds()
	{
		(_registry.on_construct<Components>().template connect<&Registry::InstanceWalkKindChanged>(*this), ...);
		(_registry.on_destroy<Components>().template connect<&Registry::InstanceWalkKindChanged>(*this), ...);
	}
	template <typename... Components>
	void ConnectInstanceWalkOrder()
	{
		(_registry.on_construct<Components>().template connect<&Registry::InstanceWalkModelOrderChanged>(*this), ...);
		(_registry.on_destroy<Components>().template connect<&Registry::InstanceWalkModelOrderChanged>(*this), ...);
	}
	/// An empty type that holds a list of kinds. A call gets the kinds of the list from it.
	template <typename... Components>
	struct KindList
	{
	};
	template <typename... Components>
	void ConnectInstanceWalkKinds(KindList<Components...> /*unused*/)
	{
		ConnectInstanceWalkKinds<Components...>();
	}
	template <typename... Components>
	void ConnectInstanceWalkOrder(KindList<Components...> /*unused*/)
	{
		ConnectInstanceWalkOrder<Components...>();
	}
	template <typename Component>
	void ConnectThingChanges()
	{
		_registry.on_construct<Component>().template connect<&Registry::ThingChanged>(*this);
		_registry.on_update<Component>().template connect<&Registry::ThingChanged>(*this);
		_registry.on_destroy<Component>().template connect<&Registry::ThingChanged>(*this);
	}
	template <typename Component>
	void HashRowChanged(entt::registry& /*registry*/, entt::entity entity)
	{
		_rowMarks.Mark(entt::type_hash<Component>::value(), entity);
	}
	/// Each new row of the component and each replace of a row marks the row for the hash of the world
	template <typename Component>
	void MarkHashRows()
	{
		_rowMarks.Follow(entt::type_hash<Component>::value());
		_registry.on_construct<Component>().template connect<&Registry::HashRowChanged<Component>>(*this);
		_registry.on_update<Component>().template connect<&Registry::HashRowChanged<Component>>(*this);
	}
	template <typename Component>
	void ConnectTownMember()
	{
		_registry.on_construct<Component>().template connect<&Registry::TownMemberChanged>(*this);
		_registry.on_update<Component>().template connect<&Registry::TownMemberChanged>(*this);
		_registry.on_destroy<Component>().template connect<&Registry::TownMemberChanged>(*this);
	}

	Drawn _drawn {Drawn::Yes};
	uint32_t _entitiesMade {0};
	uint32_t _resets {0};
	uint64_t _entitiesGone {0};
	uint64_t _townMemberChanges {0};
	uint64_t _townChanges {0};
	std::unique_ptr<town_census::Caches> _townCaches;
	std::unique_ptr<living_turn::Kept<entt::entity>> _livingList;
	std::unique_ptr<reaction_groups::Counts> _reactionGroups;
	std::unique_ptr<KeptStores> _kept;
	entt::sigh<void(entt::entity)> _destroying;
	/// The rows of the components of k_MarksHashRows that can have a change since the last hash of the world
	reflection::RowMarks _rowMarks;
	/// The things whose place, model or map cells can have changed since the last take
	mutable ThingWrites _thingWrites;
	/// The things that gained or lost a kind that the instance walk reads, since its last take
	mutable ThingWrites _instanceWalkKinds;
	/// See InstanceWalkOrderChanges
	std::atomic<uint64_t> _instanceWalkOrder {0};
	bool _freshIdsAtNextReset {false};
};

/// The store of one kind of component, found one time for a walk of many things. Each look after that costs no search
/// of the registry. It gives the same answers as the registry while the store exists. Make it again when the walk can
/// make the first component of its kind.
template <typename Component>
class ComponentLookup
{
public:
	explicit ComponentLookup(const Registry& registry)
	    : _store(registry.Underlying().storage<Component>())
	{
	}
	[[nodiscard]] bool Has(entt::entity entity) const { return _store != nullptr && _store->contains(entity); }
	[[nodiscard]] const Component* TryGet(entt::entity entity) const
	{
		return Has(entity) ? &static_cast<const entt::storage_for_t<Component>*>(_store)->get(entity) : nullptr;
	}

private:
	// The store as its untyped base, so that a class can hold a lookup of a component that it only declares
	const entt::sparse_set* _store;
};

/// The stores of several kinds of component, found one time for a walk of many things. It asks as the registry asks, and
/// gives the same answers for these kinds while their stores exist. Make it again when the walk can make the first
/// component of one of its kinds.
template <typename... Components>
class ComponentLookups
{
public:
	explicit ComponentLookups(const Registry& registry)
	    : _lookups(ComponentLookup<Components>(registry)...)
	{
	}
	/// Whether the set has the store of a kind of component
	template <typename Asked>
	static constexpr bool k_Holds = (std::is_same_v<std::remove_const_t<Asked>, Components> || ...);
	template <typename... Asked>
	[[nodiscard]] bool AllOf(entt::entity entity) const
	{
		return (Of<Asked>().Has(entity) && ...);
	}
	template <typename... Asked>
	[[nodiscard]] bool AnyOf(entt::entity entity) const
	{
		return (Of<Asked>().Has(entity) || ...);
	}
	/// Whether the entity has a component of any kind of the set
	[[nodiscard]] bool Any(entt::entity entity) const { return AnyOf<Components...>(entity); }
	template <typename Asked>
	[[nodiscard]] const std::remove_const_t<Asked>* TryGet(entt::entity entity) const
	{
		return Of<Asked>().TryGet(entity);
	}

private:
	template <typename Asked>
	[[nodiscard]] const ComponentLookup<std::remove_const_t<Asked>>& Of() const
	{
		return std::get<ComponentLookup<std::remove_const_t<Asked>>>(_lookups);
	}

	std::tuple<ComponentLookup<Components>...> _lookups;
};

} // namespace openblack::ecs
