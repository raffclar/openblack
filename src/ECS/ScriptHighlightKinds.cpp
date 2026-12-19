/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "InfoExtras.h"
#include "Locator.h"
#include "ScriptHighlightRules.h"

namespace openblack::ecs::script_highlights
{

HighlightInfo KindOfLoadedRow(HighlightInfo row)
{
	// The layout of the info of the edition gives the kinds of its rows. With no info, each row is the kind of its number.
	if (!Locator::infoExtras::has_value())
	{
		return row;
	}
	return KindOfRow(Locator::infoExtras::value().Layout().highlightKinds, row);
}

bool MadeOnLand(HighlightInfo row)
{
	// The layout of the info of the edition tells whether a new sign or score board stands on the land
	if (!Locator::infoExtras::has_value() || !Locator::infoExtras::value().Layout().signsAndScoreboardsMadeOnLand)
	{
		return false;
	}
	const auto kind = KindOfLoadedRow(row);
	return IsTipSign(kind) || IsScoreboard(kind);
}

} // namespace openblack::ecs::script_highlights
