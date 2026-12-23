/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

// Written by tools/inspector/generate_component_fields.py: run it again rather than editing this file.

#include <array>
#include <span>
#include <string_view>

#include "ECS/Reflection/ComponentReflection.h"
#include "Physics/WaterCannonRules.h"

namespace openblack::ecs::reflection
{
void RegisterFields_Values_w(entt::meta_ctx& context);
}

void openblack::ecs::reflection::RegisterFields_Values_w(entt::meta_ctx& context)
{
	Reflect<openblack::water_cannon::Aim>(context, ValueOnly {})
	    .Field<&openblack::water_cannon::Aim::across>("across")
	    .Field<&openblack::water_cannon::Aim::up>("up");
	Reflect<openblack::water_cannon::Burst>(context, ValueOnly {})
	    .Field<&openblack::water_cannon::Burst::pauseTurn>("pauseTurn")
	    .Field<&openblack::water_cannon::Burst::shots>("shots");
}
