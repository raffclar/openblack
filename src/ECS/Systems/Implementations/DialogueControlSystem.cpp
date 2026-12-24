/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#define LOCATOR_IMPLEMENTATIONS 1

#include "DialogueControlSystem.h"

#include "3D/TempleInteriorInterface.h"
#include "ECS/Reflection/BinaryArchive.h"
#include "Locator.h"
#include "Temple/HeldDialogue.h"

using namespace openblack::ecs::systems;

void DialogueControlSystem::SaveState(reflection::BinaryWriter& out) const
{
	// The owner of the dialogue is a value of this computer's help. In a network game only the help scripts of each
	// computer take the dialogue, so the owner is a presentation part.
	// The temple's kept dialogue goes back to its owner at a load. The save keeps the owner that the load gives.
	auto owner = _owner;
	if (Locator::temple::has_value())
	{
		if (const auto back = Locator::temple::value().GetDialogueBackAtLoad(); back.has_value())
		{
			owner = back->owner;
		}
	}
	reflection::SavePresentation(out, owner);
}

bool DialogueControlSystem::LoadState(reflection::BinaryReader& in)
{
	reflection::Load(in, _owner);
	return !in.Failed();
}

bool DialogueControlSystem::IsControlled(uint32_t wideScreenOwner) const
{
	return _owner != 0 || wideScreenOwner != 0;
}

void DialogueControlSystem::Request(uint32_t task, uint32_t wideScreenOwner)
{
	const bool taken = _rules.barsKeepTheDialogue ? IsControlled(wideScreenOwner) : _owner != 0;
	if (taken)
	{
		return;
	}
	_owner = task;
	if (_hooks.taken)
	{
		_hooks.taken();
	}
}

bool DialogueControlSystem::Release(uint32_t task, bool helpScript)
{
	if (_owner != task)
	{
		return false;
	}
	_owner = 0;
	if (_hooks.released)
	{
		_hooks.released(helpScript);
	}
	return true;
}

void DialogueControlSystem::SendSpiritsHome(bool helpScript)
{
	if (_hooks.sendSpiritsHome)
	{
		_hooks.sendSpiritsHome(helpScript);
	}
}
