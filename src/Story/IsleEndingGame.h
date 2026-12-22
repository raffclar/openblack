/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#pragma once

#include <optional>

#include "Story/IsleEnding.h"

namespace openblack::lhvm
{
class LHVM;
} // namespace openblack::lhvm

/// In Creature Isle, the choice of the ending in the loaded scripts (see IsleEnding.h)
namespace openblack::isle_ending
{

/// The ending that the loaded scripts play. Nothing when the scripts do not have the two endings.
[[nodiscard]] std::optional<Ending> CurrentEnding(const lhvm::LHVM& vm);

/// Makes the loaded scripts play the ending. A save keeps the choice, and the next load of the land plays the live
/// ending again. False when the scripts do not have the two endings.
bool ChooseEnding(lhvm::LHVM& vm, Ending ending);

} // namespace openblack::isle_ending
