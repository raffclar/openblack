/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#ifndef LOCATOR_IMPLEMENTATIONS
#error "Locator interface implementations should only be included in Locator.cpp"
#endif

#include "ECS/Systems/DojoPlinthSystemInterface.h"

namespace openblack::ecs::systems
{

class DojoPlinthSystem final: public DojoPlinthSystemInterface
{
public:
	void Raise(entt::entity building, int32_t plinth) override;
	void Update(uint32_t frameGameMs) override;
	void Reset() override;
	void FindAfterLoad() override;

private:
	/// After a load, the frames make the heads of the raised plinths at the top
	bool _headsAtTop {false};
};

} // namespace openblack::ecs::systems
