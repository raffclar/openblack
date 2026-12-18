/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "PackNumbers.h"

#include <array>

#include "3D/AllMeshes.h"

namespace openblack::pack_numbers
{
namespace
{

// The lists of Creature Isle come from the model list of its pack (Data/AllMeshes.h of Creature Isle) and from the
// animation list of its pack. A name that both games have gives the base number. The other names get the numbers after
// the base list, in the order of the pack.

/// The game number of each model of the pack of Creature Isle
constexpr std::array<uint16_t, 704> k_IsleModels = {
    0,   626, 627, 628, 629, 630, 631, 632, 633, 634, 635, 636, 637, 638, 639, 640, 641, 642, 643, 644, 645, 646, 647, 648, 649,
    650, 651, 652, 653, 654, 655, 656, 657, 658, 659, 660, 661, 662, 663, 664, 665, 666, 667, 668, 669, 670, 671, 672, 673, 674,
    675, 676, 677, 678, 679, 680, 681, 682, 683, 684, 685, 686, 687, 688, 689, 690, 691, 692, 693, 694, 695, 696, 697, 698, 699,
    700, 701, 702, 703, 704, 705, 706, 707, 708, 709, 710, 1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,
    15,  16,  17,  18,  19,  20,  21,  22,  23,  24,  25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  36,  37,  38,  39,
    40,  41,  42,  43,  44,  45,  46,  47,  48,  49,  50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,  61,  62,  63,  64,
    65,  66,  67,  68,  69,  70,  71,  72,  73,  74,  75,  76,  77,  78,  79,  80,  81,  82,  83,  84,  85,  86,  87,  88,  89,
    90,  91,  92,  93,  94,  95,  96,  97,  98,  99,  100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114,
    115, 116, 117, 118, 119, 120, 121, 122, 123, 124, 125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139,
    140, 141, 142, 143, 144, 145, 146, 147, 148, 149, 150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164,
    165, 166, 167, 168, 169, 170, 171, 172, 173, 174, 175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189,
    190, 191, 192, 193, 194, 195, 196, 197, 198, 199, 200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214,
    215, 216, 217, 218, 219, 220, 221, 222, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239,
    240, 241, 242, 243, 244, 245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264,
    265, 266, 267, 268, 269, 270, 271, 272, 273, 274, 275, 276, 277, 278, 279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289,
    290, 291, 292, 293, 294, 295, 296, 297, 298, 299, 300, 301, 302, 303, 304, 305, 306, 307, 308, 309, 310, 311, 312, 313, 314,
    315, 316, 317, 318, 319, 320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330, 331, 332, 333, 334, 335, 711, 336, 337, 338,
    339, 340, 341, 342, 343, 344, 345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359, 360, 361, 362, 363,
    364, 365, 366, 367, 368, 369, 370, 371, 372, 373, 374, 375, 376, 377, 378, 712, 379, 380, 381, 382, 383, 384, 385, 386, 387,
    388, 389, 390, 391, 392, 393, 394, 395, 396, 397, 398, 399, 400, 401, 402, 403, 404, 405, 406, 407, 408, 409, 410, 412, 413,
    414, 415, 416, 417, 418, 419, 420, 421, 422, 423, 424, 425, 426, 427, 428, 429, 430, 431, 432, 433, 434, 435, 436, 437, 439,
    440, 441, 442, 443, 444, 445, 446, 447, 448, 449, 450, 451, 452, 453, 454, 455, 456, 457, 460, 461, 462, 463, 464, 465, 466,
    467, 468, 469, 471, 472, 473, 474, 475, 476, 477, 478, 479, 480, 481, 482, 483, 484, 485, 486, 487, 488, 489, 490, 491, 492,
    493, 494, 495, 496, 497, 498, 499, 500, 501, 502, 503, 504, 505, 506, 507, 508, 509, 510, 511, 512, 513, 514, 515, 516, 517,
    518, 519, 520, 521, 522, 525, 526, 527, 528, 529, 530, 531, 532, 533, 534, 535, 536, 537, 538, 539, 540, 541, 542, 543, 544,
    545, 546, 547, 548, 549, 550, 551, 552, 553, 554, 555, 556, 557, 559, 560, 561, 562, 563, 564, 565, 566, 567, 568, 569, 570,
    571, 572, 573, 574, 575, 576, 577, 578, 579, 580, 581, 582, 583, 584, 585, 586, 587, 588, 589, 590, 591, 592, 593, 594, 596,
    597, 598, 599, 600, 601, 602, 603, 604, 605, 606, 607, 608, 609, 610, 611, 612, 613, 614, 615, 616, 617, 618, 619, 620, 621,
    622, 623, 624, 625,
};

/// The game number of each animation of the pack of Creature Isle
constexpr std::array<uint16_t, 471> k_IsleAnimations = {
    441, 442, 443, 444, 445, 446, 447, 448, 449, 450, 451, 452, 453, 454, 455, 456, 457, 458, 459, 460, 461, 462, 463, 464, 465,
    0,   1,   2,   3,   4,   5,   6,   7,   8,   9,   10,  11,  12,  13,  14,  15,  16,  17,  18,  19,  20,  21,  22,  23,  24,
    25,  26,  27,  28,  29,  30,  31,  32,  33,  34,  35,  36,  37,  38,  39,  40,  41,  42,  43,  44,  45,  46,  47,  48,  49,
    50,  51,  52,  53,  54,  55,  56,  57,  58,  59,  60,  61,  62,  63,  64,  65,  66,  67,  68,  69,  70,  71,  72,  73,  74,
    75,  76,  77,  78,  79,  80,  81,  82,  83,  84,  85,  86,  87,  88,  89,  90,  91,  92,  93,  94,  95,  96,  97,  98,  99,
    100, 101, 102, 103, 104, 105, 106, 107, 108, 109, 110, 111, 112, 113, 114, 115, 116, 117, 118, 119, 120, 121, 122, 123, 124,
    125, 126, 127, 128, 129, 130, 131, 132, 133, 134, 135, 136, 137, 138, 139, 140, 141, 142, 143, 144, 145, 146, 147, 148, 149,
    150, 151, 152, 153, 154, 155, 156, 157, 158, 159, 160, 161, 162, 163, 164, 165, 166, 167, 168, 169, 170, 171, 172, 173, 174,
    175, 176, 177, 178, 179, 180, 181, 182, 183, 184, 185, 186, 187, 188, 189, 190, 191, 192, 193, 194, 195, 196, 197, 198, 199,
    200, 201, 202, 203, 204, 205, 206, 207, 208, 209, 210, 211, 212, 213, 214, 215, 216, 217, 218, 219, 220, 221, 222, 466, 467,
    468, 469, 470, 223, 224, 225, 226, 227, 228, 229, 230, 231, 232, 233, 234, 235, 236, 237, 238, 239, 240, 241, 242, 243, 244,
    245, 246, 247, 248, 249, 250, 251, 252, 253, 254, 255, 256, 257, 258, 259, 260, 261, 262, 263, 264, 265, 266, 267, 268, 269,
    270, 271, 272, 273, 274, 275, 276, 277, 278, 279, 280, 281, 282, 283, 284, 285, 286, 287, 288, 289, 290, 291, 292, 293, 294,
    295, 296, 297, 298, 299, 300, 301, 302, 303, 304, 305, 306, 307, 308, 309, 310, 311, 312, 313, 314, 315, 316, 317, 318, 319,
    320, 321, 322, 323, 324, 325, 326, 327, 328, 329, 330, 331, 332, 333, 334, 335, 336, 337, 338, 339, 340, 341, 342, 343, 344,
    345, 346, 347, 348, 349, 350, 351, 352, 353, 354, 355, 356, 357, 358, 359, 360, 361, 362, 363, 364, 365, 366, 367, 368, 369,
    370, 371, 372, 373, 374, 375, 376, 377, 378, 379, 380, 381, 382, 383, 384, 385, 386, 387, 388, 389, 390, 391, 392, 393, 394,
    395, 396, 397, 398, 399, 400, 401, 402, 403, 404, 405, 406, 407, 408, 409, 410, 411, 412, 413, 414, 415, 416, 417, 418, 419,
    420, 421, 422, 423, 424, 425, 426, 427, 428, 429, 430, 431, 432, 433, 434, 435, 436, 437, 438, 439, 440,
};

/// The models that only Creature Isle has, with the names of its model list
constexpr std::array<std::string_view, 87> k_IsleNewModelNames = {
    "MSH_A_CROC_1",
    "MSH_A_CROC_2",
    "MSH_A_CROC_3",
    "MSH_DOLPHIN_BONED",
    "MSH_B_CREATURE_DOJO",
    "MSH_B_CREATURE_DOJO_HEADS_BASE",
    "MSH_B_CREATURE_RACE_PILLER",
    "MSH_B_CREATURE_STADIUM_2_5",
    "MSH_B_DOJO_APE",
    "MSH_B_DOJO_BEAR",
    "MSH_B_DOJO_CHICK",
    "MSH_B_DOJO_CHIMP",
    "MSH_B_DOJO_COW",
    "MSH_B_DOJO_CROC",
    "MSH_B_DOJO_GORILLA",
    "MSH_B_DOJO_HORSE",
    "MSH_B_DOJO_LEOPARD",
    "MSH_B_DOJO_LION",
    "MSH_B_DOJO_MANDRILL",
    "MSH_B_DOJO_POLAR_BEAR",
    "MSH_B_DOJO_RHINO",
    "MSH_B_DOJO_SHEEP",
    "MSH_B_DOJO_TIGER",
    "MSH_B_DOJO_TORTOISE",
    "MSH_B_DOJO_WOLF",
    "MSH_B_DOJO_ZEBRA",
    "MSH_LH_BASE_BATS",
    "MSH_LH_BASE_CREATURE_FIGHT",
    "MSH_LH_BASE_CREATURE_SPEED",
    "MSH_LH_BASE_CREATURE_SWAP",
    "MSH_LH_BASE_FUNGUS",
    "MSH_LH_BASE_ICE",
    "MSH_LH_BASE_NO_ENCOUNTER",
    "MSH_LH_BASE_SWAMP",
    "MSH_LH_BASE_TELEPORT",
    "MSH_I_MINISCROLL_FIGHT",
    "MSH_I_MINISCROLL_GOLD_BROTHERHOOD",
    "MSH_I_MINISCROLL_GOLD_CANCEL",
    "MSH_I_MINISCROLL_SILVER_CANCEL",
    "MSH_I_MINISCROLL_SWAP",
    "MSH_I_POINTER_HAND",
    "MSH_BROTHERHOODRING01",
    "MSH_BROTHERHOODRING02",
    "MSH_BROTHERHOODRING03",
    "MSH_EGGTREE_COMPANION1",
    "MSH_EGGTREE_COMPANION2",
    "MSH_EGGTREE_COMPANION3",
    "MSH_LH_BASE_BROTHERHOOD",
    "MSH_LH_BASE_BROTHERHOOD_HALF_SIZE",
    "MSH_MARBLE_C1",
    "MSH_MARBLE_C2",
    "MSH_MARBLE_C3",
    "MSH_MARBLE_C4",
    "MSH_MARBLE_C5",
    "MSH_MARBLE_C6",
    "MSH_MARBLE_S1",
    "MSH_MARBLE_S2",
    "MSH_MARBLE_S3",
    "MSH_MARBLE_S4",
    "MSH_MARBLE_S5",
    "MSH_MARBLE_S6",
    "MSH_O_BALISTA_BALISTA",
    "MSH_O_BALISTA_PIVOT",
    "MSH_O_BALISTA_TOWER",
    "MSH_O_EGG",
    "MSH_O_EGGTREE",
    "MSH_O_FISH",
    "MSH_O_FISH_IN_HAND",
    "MSH_O_FOOTY_BALL",
    "MSH_O_GRASS_DETAIL",
    "MSH_O_INFO_SIGN_NOMARK",
    "MSH_O_INFO_SIGN_NOMARK_BIG",
    "MSH_O_MARBLES_BASE",
    "MSH_O_PADIFIELD",
    "MSH_O_PUCK",
    "MSH_O_SPECIALCROPS",
    "MSH_O_WATER",
    "MSH_O_WATER_CANNON_BASE",
    "MSH_O_WATER_CANNON_CANNON",
    "MSH_SUNFLOWERSFINAL",
    "MSH_S_PHILE_ANTI_MIRACLE",
    "MSH_S_PHILE_CREATURE_SPEED",
    "MSH_P_EGPT_M_BUST",
    "MSH_P_MULE_MAN",
    "MSH_P_PIG_THING",
    "MSH_BOWLINGTHING",
    "MSH_O_MOSES_BASKET",
};

/// The animations that only Creature Isle has: the dolphin, the ballista, the water cannon and some people
constexpr uint32_t k_IsleNewAnimationCount = 30;

static_assert(static_cast<uint32_t>(MeshId::_COUNT) == k_BaseModelCount);
static_assert(static_cast<uint32_t>(AnimId::_count) == k_BaseAnimationCount);

constexpr PackNumbers k_BaseNumbers {.models = {}, .animations = {}, .newModelNames = {}, .newAnimationCount = 0};
constexpr PackNumbers k_IsleNumbers {.models = k_IsleModels,
                                     .animations = k_IsleAnimations,
                                     .newModelNames = k_IsleNewModelNames,
                                     .newAnimationCount = k_IsleNewAnimationCount};

/// Each place of the pack gives another game number. The new numbers follow the base list with no gap.
template <size_t N>
constexpr bool GivesEachNumberOnce(const std::array<uint16_t, N>& list, uint32_t baseCount, uint32_t newCount)
{
	std::array<bool, 1024> seen {};
	uint32_t newNumbers = 0;
	for (const auto number : list)
	{
		if (number >= baseCount + newCount || seen.at(number))
		{
			return false;
		}
		seen.at(number) = true;
		newNumbers += number >= baseCount ? 1 : 0;
	}
	return newNumbers == newCount;
}

static_assert(GivesEachNumberOnce(k_IsleModels, k_BaseModelCount, k_IsleNewModelNames.size()));
static_assert(GivesEachNumberOnce(k_IsleAnimations, k_BaseAnimationCount, k_IsleNewAnimationCount));

} // namespace

uint32_t GameModel(const PackNumbers& numbers, uint32_t packNumber) noexcept
{
	if (numbers.models.empty())
	{
		return packNumber;
	}
	return packNumber < numbers.models.size() ? numbers.models[packNumber] : k_NoModel;
}

int32_t GameAnimation(const PackNumbers& numbers, int32_t packNumber) noexcept
{
	if (numbers.animations.empty() || packNumber < 0)
	{
		return packNumber;
	}
	const auto place = static_cast<size_t>(packNumber);
	return place < numbers.animations.size() ? numbers.animations[place] : k_NoAnimation;
}

uint32_t PackAnimationCount(const PackNumbers& numbers) noexcept
{
	return numbers.animations.empty() ? k_BaseAnimationCount : static_cast<uint32_t>(numbers.animations.size());
}

int32_t ForcedGameAnimation(const PackNumbers& numbers, int32_t packNumber) noexcept
{
	if (numbers.animations.empty())
	{
		return packNumber;
	}
	const bool inPack = packNumber >= 0 && static_cast<size_t>(packNumber) < numbers.animations.size();
	return numbers.animations[inPack ? static_cast<size_t>(packNumber) : 0];
}

uint32_t GameModelCount(const PackNumbers& numbers) noexcept
{
	return k_BaseModelCount + static_cast<uint32_t>(numbers.newModelNames.size());
}

uint32_t GameAnimationCount(const PackNumbers& numbers) noexcept
{
	return k_BaseAnimationCount + numbers.newAnimationCount;
}

std::string_view ModelName(const PackNumbers& numbers, uint32_t gameModel) noexcept
{
	if (gameModel < k_BaseModelCount)
	{
		return k_MeshNames.at(gameModel);
	}
	const auto newModel = gameModel - k_BaseModelCount;
	return newModel < numbers.newModelNames.size() ? numbers.newModelNames[newModel] : std::string_view {};
}

const PackNumbers& PackNumbersOf(edition::Edition edition) noexcept
{
	switch (edition)
	{
	case edition::Edition::Base:
		return k_BaseNumbers;
	case edition::Edition::CreatureIsle:
		return k_IsleNumbers;
	}
	return k_BaseNumbers;
}

} // namespace openblack::pack_numbers
