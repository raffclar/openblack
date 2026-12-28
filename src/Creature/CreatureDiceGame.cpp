/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "CreatureDiceGame.h"

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <utility>

#include "Creature/CreatureKindAgendas.h"
#include "Creature/CreatureLayers.h"

using namespace openblack;
using creature_mind::Gaze;
using creature_mind::ObjectOrder;
using creature_mind::Step;

namespace
{
/// The moves of a creature after a throw, each with the draws below which it plays the move
struct Reaction
{
	uint32_t below;
	size_t animation;
};
using Reactions = std::array<Reaction, 3>;
constexpr Reactions k_HappyMoves {{
    {.below = 6, .animation = creature_layers::animations::k_Happy},
    {.below = 8, .animation = 220},
    {.below = creature_dice_game::k_ReactionLots, .animation = 218},
}};
constexpr Reactions k_SadMoves {{
    {.below = 6, .animation = creature_layers::animations::k_Sad},
    {.below = 8, .animation = 219},
    {.below = creature_dice_game::k_ReactionLots, .animation = creature_layers::animations::k_Angry},
}};

/// The steps of one throw of one creature
std::vector<Step> OneThrow(const creature_dice_game::Player& player, uint32_t die)
{
	std::vector<Step> steps;
	if (!player.handFull)
	{
		steps.push_back({.kind = Step::Kind::Object,
		                 .order = {.kind = ObjectOrder::Kind::PickUp, .object = die},
		                 .gaze = Gaze {.object = die, .whileGoing = true}});
	}
	const auto at = creature_mind::ThrowPlaceAhead(player.point, player.height * creature_dice_game::k_ThrowHeights);
	steps.push_back({.kind = Step::Kind::Object,
	                 .order = {.kind = ObjectOrder::Kind::Throw, .point = at},
	                 .gaze = creature_mind::GoingLook(at)});
	steps.push_back({.kind = Step::Kind::WatchFlying,
	                 .object = die,
	                 .face = creature_face::Cue::Amazed,
	                 .gaze = Gaze {.object = die, .itself = true}});
	steps.push_back({.kind = Step::Kind::WaitInMap, .object = die, .gaze = Gaze {.object = die}});
	steps.push_back({.kind = Step::Kind::RespondToDie, .object = die, .gaze = Gaze {.object = die}});
	return steps;
}

/// The step that orders a friend to do a step. The creature takes the look and the face of the step, not the friend.
Step OrderFriend(uint32_t friendly, Step step)
{
	Step order {.kind = Step::Kind::OrderUnasked, .object = friendly, .face = step.face, .gaze = step.gaze};
	step.face = creature_face::Cue::None;
	step.gaze.reset();
	order.ordered = std::make_shared<const Step>(std::move(step));
	return order;
}

/// Marks the last step of a creature that watches the die fly as the main step of the agenda
void MarkMainStep(std::vector<Step>& agenda)
{
	const auto last = std::ranges::find(agenda.rbegin(), agenda.rend(), Step::Kind::WatchFlying, &Step::kind);
	if (last != agenda.rend())
	{
		last->main = true;
	}
}
} // namespace

uint32_t creature_dice_game::Throws(const creature_mind::Random& random)
{
	return random(k_MostThrows) + 1;
}

size_t creature_dice_game::ReactionTo(int32_t face, const creature_mind::Random& random)
{
	const std::span<const Reaction> moves = face == k_BestFace ? k_HappyMoves : k_SadMoves;
	const auto draw = random(k_ReactionLots);
	const auto move = std::ranges::find_if(moves, [draw](const Reaction& reaction) { return draw < reaction.below; });
	return move != moves.end() ? move->animation : moves.back().animation;
}

std::vector<Step> creature_dice_game::PlayAlone(const Player& self, uint32_t die, const creature_mind::Random& random)
{
	const auto throws = Throws(random);
	const auto own = OneThrow(self, die);
	std::vector<Step> agenda;
	for (uint32_t i = 0; i < throws; ++i)
	{
		agenda.insert(agenda.end(), own.begin(), own.end());
	}
	MarkMainStep(agenda);
	return agenda;
}

std::vector<Step> creature_dice_game::PlayWithFriend(const Player& self, const Player& friendly, uint32_t die,
                                                     const creature_mind::Random& random)
{
	const auto throws = Throws(random);
	const auto own = OneThrow(self, die);
	const auto others = OneThrow(friendly, die);
	std::vector<Step> agenda;
	for (uint32_t i = 0; i < throws; ++i)
	{
		agenda.insert(agenda.end(), own.begin(), own.end());
		for (const auto& step : others)
		{
			agenda.push_back(OrderFriend(friendly.creature, step));
		}
	}
	MarkMainStep(agenda);
	return agenda;
}
