/******************************************************************************
 * Copyright (c) 2018-2026 openblack developers
 *
 * For a complete list of all authors, please refer to contributors.md
 * Interested in contributing? Visit https://github.com/openblack/openblack
 *
 * openblack is licensed under the GNU General Public License version 3.
 *******************************************************************************/

#include "landgen/Shrines.h"

#include <cmath>
#include <cstddef>

#include <algorithm>
#include <array>
#include <iterator>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <utility>
#include <vector>

#include "landgen/Random.h"
#include "landgen/Stages.h"
#include "landgen/Terrain.h"
#include "landgen/Turn.h"

using namespace openblack::landgen;
using namespace openblack::landgen::shrines;
using features::Feature;
using features::Kind;
using settlement::Building;
using settlement::Tribe;

namespace
{
constexpr float k_MetresPerCorner = 10.0f;
constexpr float k_SquareMetresPerKm2 = 1000000.0f;
constexpr float k_FullTurn = 2.0f * std::numbers::pi_v<float>;

/// A thing of a shrine of the story, at a distance in metres from the middle of the shrine or from the building that
/// it stands at. For a shrine at a building, the distances and the turn are in the frame of the building, so that the
/// thing turns with the building. The turn, the scales and the pose are the values of the land script.
struct StampThing
{
	float dx;
	float dz;
	Kind kind;
	uint8_t type;
	float angle;
	float size;
	float maxSize;
	float altitude {0.0f};
	float xAngle {0.0f};
	float zAngle {0.0f};
};

constexpr auto k_Statue = k_AztecStatueFeature;
constexpr auto k_SunTemple = k_AztecSunTempleFeature;
constexpr auto k_LargePillar = k_TibetanLargePillarFeature;
constexpr auto k_Pillar2 = formations::k_Pillar2Lime;
constexpr auto k_Rock = features::k_PlainRockStatic;
constexpr auto k_Boulder1Lime = features::RockType(features::RockShape::Boulder1, features::Stone::Limestone);
constexpr auto k_Boulder1Sand = features::RockType(features::RockShape::Boulder1, features::Stone::Sandstone);
constexpr auto k_PalmB = static_cast<uint8_t>(features::Tree::PalmB);
constexpr auto k_PalmC = static_cast<uint8_t>(features::Tree::PalmC);
constexpr auto k_Cedar = static_cast<uint8_t>(features::Tree::Cedar);
constexpr auto k_Bush = static_cast<uint8_t>(features::Tree::Bush);
constexpr auto k_BushA = static_cast<uint8_t>(features::Tree::BushA);
constexpr auto k_BushB = static_cast<uint8_t>(features::Tree::BushB);
constexpr auto k_Oak = static_cast<uint8_t>(features::Tree::Oak);
constexpr auto k_OakA = static_cast<uint8_t>(features::Tree::OakA);
constexpr auto k_Cypress = static_cast<uint8_t>(features::Tree::Cypress);
constexpr auto k_Copse = static_cast<uint8_t>(features::Tree::Copse);

// The shrine on the summit of the third land of the story: every thing 30 m or nearer to the large Tibetan pillar. No
// other thing stands from 30 m to 45 m from the pillar. The pillar stands at the end of an avenue of six copses with a
// small rock next to each copse. Four pillars of limestone stand in a line across the summit, two on each side.
constexpr std::array<StampThing, 101> k_SummitShrine {{
    {-17.55f, -7.91f, Kind::Feature, k_Pillar2, 0.000f, 0.163f, 0.163f},
    {-12.26f, -5.47f, Kind::Feature, k_Pillar2, 0.000f, 0.266f, 0.266f},
    {0.00f, 0.00f, Kind::Feature, k_LargePillar, 0.000f, 1.000f, 1.000f},
    {12.26f, -4.48f, Kind::Feature, k_Pillar2, 0.000f, 0.266f, 0.266f},
    {16.31f, -7.21f, Kind::Feature, k_Pillar2, 0.000f, 0.163f, 0.163f},
    {-22.80f, -16.93f, Kind::Static, k_Boulder1Sand, 1.909995f, 0.272f, 0.272f, -0.065685f, 0.454004f, -0.275733f},
    {-21.35f, -18.05f, Kind::Static, k_Boulder1Sand, 0.026968f, 0.761f, 0.761f, -0.077220f, -0.236709f, 0.292190f},
    {-19.62f, -18.08f, Kind::Static, k_Boulder1Sand, 1.238916f, 0.468f, 0.468f, -0.040471f, 0.062347f, 0.096195f},
    {-19.52f, -20.28f, Kind::Static, k_Boulder1Sand, 0.026162f, 0.260f, 0.260f, -0.065040f, -0.259745f, 0.339207f},
    {-19.32f, -16.03f, Kind::Static, k_Boulder1Sand, -2.079071f, 0.910f, 0.910f, -0.014698f, -0.252550f, 0.147980f},
    {-17.62f, -16.78f, Kind::Static, k_Boulder1Sand, -1.505803f, 0.259f, 0.259f, 0.133030f, -0.092045f, 0.658852f},
    {-17.14f, -16.12f, Kind::Static, k_Boulder1Sand, 2.618343f, 0.477f, 0.477f, -0.080841f, -0.141509f, -0.161305f},
    {-2.78f, -18.69f, Kind::Static, k_Rock, -0.170904f, 0.264f, 0.264f, 0.075874f, -0.340039f, -0.069152f},
    {-2.58f, -10.78f, Kind::Static, k_Rock, 0.949190f, 0.259f, 0.259f, 0.227295f, -0.519022f, -0.492281f},
    {-2.56f, -14.44f, Kind::Static, k_Rock, -0.521644f, 0.261f, 0.261f, 0.149230f, -0.269946f, 0.319559f},
    {3.11f, -10.92f, Kind::Static, k_Rock, 2.616992f, 0.279f, 0.279f, 0.147125f, -0.556844f, -0.316804f},
    {3.20f, -18.64f, Kind::Static, k_Rock, 2.308609f, 0.271f, 0.271f, 0.169159f, -0.467177f, -0.066563f},
    {3.34f, -14.86f, Kind::Static, k_Rock, -1.722960f, 0.263f, 0.263f, 0.212136f, -0.757693f, 0.720012f},
    {7.84f, -4.14f, Kind::Static, k_Rock, -2.281122f, 0.447534f, 0.447534f, 0.994736f, 0.804831f, 1.923339f},
    {11.70f, -1.42f, Kind::Static, k_Rock, 0.005497f, 0.280f, 0.280f, 0.130707f, -0.461947f, -0.218513f},
    {12.32f, -14.68f, Kind::Static, k_Boulder1Lime, 0.000909f, 1.000f, 1.000f, 0.064875f, -0.045541f, -0.040230f},
    {-20.00f, -8.94f, Kind::Tree, k_BushB, 3.897000f, 0.554f, 0.554f},
    {-19.45f, -7.90f, Kind::Tree, k_BushA, 3.108000f, 1.092f, 1.092f},
    {-19.23f, -6.33f, Kind::Tree, k_BushB, 1.093000f, 0.800f, 0.800f},
    {-19.02f, -4.34f, Kind::Tree, k_PalmC, 2.664661f, 0.999f, 0.999f},
    {-18.09f, -5.34f, Kind::Tree, k_BushA, 3.516000f, 0.810f, 0.810f},
    {-16.48f, -9.23f, Kind::Tree, k_BushA, 3.140000f, 0.749f, 0.749f},
    {-16.34f, -6.90f, Kind::Tree, k_BushB, 0.158000f, 0.768f, 0.768f},
    {-15.96f, -0.91f, Kind::Tree, k_PalmB, 1.193455f, 1.588f, 1.588f},
    {-15.58f, -4.66f, Kind::Tree, k_BushA, 3.871000f, 1.812f, 1.812f},
    {-15.35f, -9.12f, Kind::Tree, k_BushB, 3.223000f, 0.799f, 0.799f},
    {-15.07f, -7.97f, Kind::Tree, k_BushA, 6.236000f, 1.113f, 1.113f},
    {-15.03f, -2.07f, Kind::Tree, k_BushB, 3.292000f, 1.273f, 1.273f},
    {-13.21f, -0.87f, Kind::Tree, k_Cedar, 0.578000f, 0.375f, 0.375f},
    {-12.96f, -1.91f, Kind::Tree, k_BushA, 1.738000f, 0.796f, 0.796f},
    {-12.51f, 4.31f, Kind::Tree, k_PalmB, 3.723220f, 1.873f, 1.873f},
    {-12.37f, -8.74f, Kind::Tree, k_BushB, 0.037000f, 0.600f, 0.600f},
    {-11.49f, 2.69f, Kind::Tree, k_BushB, 1.751000f, 1.319f, 1.319f},
    {-11.03f, 0.99f, Kind::Tree, k_BushA, 2.913000f, 1.062f, 1.062f},
    {-10.97f, -8.23f, Kind::Tree, k_BushA, 6.059000f, 0.818f, 0.818f},
    {-10.31f, -3.95f, Kind::Tree, k_Cypress, 2.950000f, 0.773f, 0.773f},
    {-9.41f, -7.14f, Kind::Tree, k_BushB, 5.340000f, 1.243f, 1.243f},
    {-9.10f, 3.24f, Kind::Tree, k_BushA, 5.460000f, 1.906f, 1.906f},
    {-9.10f, -1.27f, Kind::Tree, k_Cypress, 0.178000f, 0.578f, 0.578f},
    {-9.08f, -8.71f, Kind::Tree, k_BushA, 4.138000f, 1.355f, 1.355f},
    {-9.04f, 5.03f, Kind::Tree, k_BushB, 4.953000f, 0.564f, 0.564f},
    {-7.94f, -5.59f, Kind::Tree, k_BushA, 0.140000f, 1.748f, 1.748f},
    {-7.89f, 0.41f, Kind::Tree, k_BushA, 1.858000f, 1.363f, 1.363f},
    {-7.82f, -1.80f, Kind::Tree, k_BushA, 2.910000f, 0.754f, 0.754f},
    {-7.74f, -10.04f, Kind::Tree, k_BushA, 3.213000f, 0.754f, 0.754f},
    {-6.54f, -8.66f, Kind::Tree, k_BushA, 2.500000f, 1.812f, 1.812f},
    {-6.11f, -10.11f, Kind::Tree, k_BushB, 1.804000f, 0.768f, 0.768f},
    {-5.92f, 10.47f, Kind::Tree, k_PalmC, 2.922086f, 0.986f, 0.986f},
    {-4.29f, -18.68f, Kind::Tree, k_Copse, 3.167000f, 0.456f, 0.456f},
    {-4.24f, -9.07f, Kind::Tree, k_BushA, 3.559000f, 1.347f, 1.347f},
    {-4.23f, -11.06f, Kind::Tree, k_Copse, 0.851000f, 0.465f, 0.465f},
    {-4.11f, -14.71f, Kind::Tree, k_Copse, 4.276000f, 0.455f, 0.455f},
    {-4.11f, -7.36f, Kind::Tree, k_BushB, 5.717000f, 1.320f, 1.320f},
    {-2.62f, -8.02f, Kind::Tree, k_BushA, 3.148000f, 0.810f, 0.810f},
    {-1.51f, -7.87f, Kind::Tree, k_BushB, 4.559000f, 0.564f, 0.564f},
    {0.32f, 11.88f, Kind::Tree, k_PalmB, 0.845332f, 1.878f, 1.878f},
    {3.25f, -8.03f, Kind::Tree, k_BushA, 4.223000f, 0.776f, 0.776f},
    {3.89f, -8.60f, Kind::Tree, k_BushB, 3.055000f, 0.564f, 0.564f},
    {4.83f, -11.10f, Kind::Tree, k_Copse, 4.888000f, 0.495f, 0.495f},
    {4.84f, -18.81f, Kind::Tree, k_Copse, 3.473000f, 0.479f, 0.479f},
    {4.94f, -15.03f, Kind::Tree, k_Copse, 1.133000f, 0.490f, 0.490f},
    {5.06f, -8.05f, Kind::Tree, k_BushA, 2.341000f, 1.366f, 1.366f},
    {5.93f, -9.11f, Kind::Tree, k_BushB, 3.865000f, 0.810f, 0.810f},
    {6.10f, 8.52f, Kind::Tree, k_BushB, 5.144000f, 0.564f, 0.564f},
    {6.85f, -8.54f, Kind::Tree, k_BushA, 0.694000f, 0.745f, 0.745f},
    {7.49f, -4.63f, Kind::Tree, k_BushA, 4.953000f, 1.378f, 1.378f},
    {7.50f, -1.20f, Kind::Tree, k_BushA, 1.197000f, 1.064f, 1.064f},
    {7.93f, -7.17f, Kind::Tree, k_BushA, 2.082000f, 1.764f, 1.764f},
    {8.07f, 18.92f, Kind::Tree, k_PalmB, 2.245399f, 1.938f, 1.938f},
    {8.41f, 7.90f, Kind::Tree, k_BushA, 0.259000f, 1.769f, 1.769f},
    {8.76f, -0.99f, Kind::Tree, k_Cedar, 2.263000f, 0.370f, 0.370f},
    {8.96f, 3.59f, Kind::Tree, k_BushA, 5.743000f, 1.057f, 1.057f},
    {9.39f, -2.60f, Kind::Tree, k_BushB, 3.255000f, 1.258f, 1.258f},
    {9.46f, -7.90f, Kind::Tree, k_BushB, 1.776000f, 1.243f, 1.243f},
    {9.86f, -1.08f, Kind::Tree, k_Cypress, 3.506000f, 0.550f, 0.550f},
    {9.86f, 1.05f, Kind::Tree, k_BushA, 4.309000f, 1.741f, 1.741f},
    {9.89f, 5.69f, Kind::Tree, k_BushB, 4.314000f, 1.317f, 1.317f},
    {10.41f, 12.41f, Kind::Tree, k_PalmB, 4.392429f, 1.919f, 1.919f},
    {10.60f, 3.01f, Kind::Tree, k_BushB, 5.625000f, 0.600f, 0.600f},
    {11.08f, -0.63f, Kind::Tree, k_BushB, 1.455000f, 0.550f, 0.550f},
    {12.33f, -8.29f, Kind::Tree, k_BushB, 3.190000f, 0.550f, 0.550f},
    {12.54f, -7.24f, Kind::Tree, k_BushA, 2.611000f, 1.146f, 1.146f},
    {13.48f, -8.38f, Kind::Tree, k_BushA, 5.446000f, 0.776f, 0.776f},
    {13.49f, 1.87f, Kind::Tree, k_Cypress, 1.409000f, 0.809f, 0.809f},
    {14.44f, -7.42f, Kind::Tree, k_BushB, 3.858000f, 0.819f, 0.819f},
    {14.63f, -5.85f, Kind::Tree, k_BushA, 4.296000f, 1.417f, 1.417f},
    {14.95f, -3.41f, Kind::Tree, k_BushA, 0.911000f, 1.881f, 1.881f},
    {15.73f, -5.28f, Kind::Tree, k_BushB, 1.302000f, 0.559f, 0.559f},
    {15.89f, -3.52f, Kind::Tree, k_BushB, 1.651000f, 0.555f, 0.555f},
    {16.48f, 7.55f, Kind::Tree, k_PalmB, 0.377461f, 1.997f, 1.997f},
    {17.19f, -8.49f, Kind::Tree, k_BushA, 2.335000f, 0.805f, 0.805f},
    {17.27f, -2.91f, Kind::Tree, k_Cypress, 2.559000f, 0.481f, 0.481f},
    {17.91f, -7.58f, Kind::Tree, k_BushB, 2.750000f, 0.758f, 0.758f},
    {18.80f, 15.94f, Kind::Tree, k_PalmB, 1.179553f, 1.910f, 1.910f},
    {19.74f, 0.35f, Kind::Tree, k_PalmB, 4.769507f, 1.540f, 1.540f},
    {22.00f, 6.12f, Kind::Tree, k_PalmC, 1.274949f, 1.039f, 1.039f},
}};

// The sun temple on the hill of the fourth land of the story: every thing 30 m or nearer to the temple. No other thing
// stands from 30 m to 50 m from the temple. Two large statues stand on one side of the temple, and a grove of bushes
// and oaks round it.
constexpr std::array<StampThing, 33> k_SunTempleGrove {{
    {-10.06f, -3.54f, Kind::Feature, k_Statue, 0.698f, 1.784f, 1.784f},
    {-5.90f, -9.11f, Kind::Feature, k_Statue, 0.698f, 1.784f, 1.784f},
    {0.00f, 0.00f, Kind::Feature, k_SunTemple, 5.375f, 0.699f, 0.699f},
    {-13.69f, 8.28f, Kind::Tree, k_BushB, 6.118376f, 0.965f, 0.965f},
    {-12.93f, 9.85f, Kind::Tree, k_OakA, 4.072398f, 0.798f, 0.798f},
    {-12.70f, 12.20f, Kind::Tree, k_Bush, 0.606986f, 1.550f, 1.550f},
    {-12.28f, 21.62f, Kind::Tree, k_Bush, 6.212046f, 1.466f, 1.466f},
    {-12.19f, 24.16f, Kind::Tree, k_BushB, 0.177753f, 1.009f, 1.009f},
    {-10.41f, 21.33f, Kind::Tree, k_Oak, 3.914491f, 0.779f, 0.779f},
    {-10.08f, 13.98f, Kind::Tree, k_Oak, 0.919060f, 0.739f, 0.739f},
    {-9.05f, 22.29f, Kind::Tree, k_Bush, 4.651005f, 1.042f, 1.042f},
    {-8.43f, 4.32f, Kind::Tree, k_Bush, 0.762017f, 1.020f, 1.020f},
    {-5.80f, 19.49f, Kind::Tree, k_OakA, 1.329694f, 1.035f, 1.035f},
    {-4.05f, 13.56f, Kind::Tree, k_OakA, 1.786156f, 1.016f, 1.016f},
    {-0.20f, 20.96f, Kind::Tree, k_BushB, 3.379220f, 1.035f, 1.035f},
    {0.08f, -9.31f, Kind::Tree, k_Bush, 1.380124f, 0.905f, 0.905f},
    {2.22f, 18.60f, Kind::Tree, k_Bush, 3.709222f, 1.532f, 1.532f},
    {2.32f, 13.55f, Kind::Tree, k_Oak, 4.219375f, 0.983f, 0.983f},
    {4.88f, 16.20f, Kind::Tree, k_OakA, 4.868929f, 1.036f, 1.036f},
    {7.12f, -5.97f, Kind::Tree, k_Bush, 5.019070f, 1.109f, 1.109f},
    {8.80f, -7.36f, Kind::Tree, k_BushA, 1.129219f, 0.977f, 0.977f},
    {9.18f, -11.63f, Kind::Tree, k_Bush, 2.016065f, 1.425f, 1.425f},
    {9.38f, 17.86f, Kind::Tree, k_Bush, 1.033631f, 1.141f, 1.141f},
    {9.72f, -5.99f, Kind::Tree, k_OakA, 5.987698f, 0.668f, 0.668f},
    {9.88f, 7.29f, Kind::Tree, k_OakA, 2.710010f, 1.007f, 1.007f},
    {10.36f, -12.48f, Kind::Tree, k_Oak, 4.929523f, 0.780f, 0.780f},
    {10.98f, -15.07f, Kind::Tree, k_Bush, 2.082603f, 1.086f, 1.086f},
    {11.25f, 1.36f, Kind::Tree, k_Bush, 2.922853f, 1.669f, 1.669f},
    {12.27f, 18.92f, Kind::Tree, k_Bush, 1.020592f, 1.493f, 1.493f},
    {13.13f, 11.78f, Kind::Tree, k_OakA, 6.265736f, 1.143f, 1.143f},
    {13.90f, 2.92f, Kind::Tree, k_OakA, 2.161316f, 0.957f, 0.957f},
    {14.96f, -6.29f, Kind::Tree, k_Oak, 3.550549f, 1.167f, 1.167f},
    {21.32f, -0.97f, Kind::Tree, k_OakA, 0.598741f, 1.086f, 1.086f},
}};

// The statues of the Aztec town of the first land of the story, in the frame of the building that each group stands at.
// The ring of six statues stands 10 to 16 m in front of the town centre and faces across the front of the building.
constexpr std::array<StampThing, 6> k_AztecCentreRing {{
    {-2.55f, -10.05f, Kind::Feature, k_Statue, 1.570f, 1.000f, 1.000f},
    {3.63f, -15.70f, Kind::Feature, k_Statue, 1.570f, 1.000f, 1.000f},
    {2.77f, -12.90f, Kind::Feature, k_Statue, 1.570f, 1.000f, 1.000f},
    {2.29f, -10.15f, Kind::Feature, k_Statue, 1.570f, 1.000f, 1.000f},
    {-3.01f, -12.98f, Kind::Feature, k_Statue, 1.570f, 1.000f, 1.000f},
    {-3.44f, -15.92f, Kind::Feature, k_Statue, 1.570f, 1.000f, 1.000f},
}};
constexpr std::array<StampThing, 2> k_AztecCrechePair {{
    {-1.86f, -6.04f, Kind::Feature, k_Statue, -0.066f, 1.000f, 1.000f},
    {1.43f, -5.96f, Kind::Feature, k_Statue, -0.066f, 1.000f, 1.000f},
}};
constexpr std::array<StampThing, 1> k_AztecGraveyardStatue {{
    {0.48f, 1.14f, Kind::Feature, k_Statue, 0.000f, 2.648f, 2.648f},
}};
// The two large statues next to the house of kind A of the large Aztec town of the fourth land of the story, in the
// frame of the house
constexpr std::array<StampThing, 2> k_AztecHousePair {{
    {11.06f, -12.10f, Kind::Feature, k_Statue, 0.065f, 2.233f, 2.233f},
    {9.39f, -0.85f, Kind::Feature, k_Statue, 0.065f, 2.233f, 2.233f},
}};
// The two rows of three cypresses in the Tibetan town of the land of three gods, at a distance from the middle of the
// rows
constexpr std::array<StampThing, 6> k_TibetanCypressRows {{
    {2.29f, -6.52f, Kind::Tree, k_Cypress, 2.124883f, 0.681f, 0.681f},
    {5.02f, -3.04f, Kind::Tree, k_Cypress, 0.050143f, 0.699f, 0.699f},
    {7.32f, 0.29f, Kind::Tree, k_Cypress, 4.663469f, 0.670f, 0.670f},
    {-7.22f, -0.11f, Kind::Tree, k_Cypress, 1.722687f, 0.704f, 0.704f},
    {-4.86f, 3.26f, Kind::Tree, k_Cypress, 4.337780f, 0.732f, 0.732f},
    {-2.57f, 6.13f, Kind::Tree, k_Cypress, 3.682952f, 0.693f, 0.693f},
}};

// The idols in the middle of the ring villages. The Aztec idol has the scale of the large statue on the graveyard of
// the Aztec town of the first land of the story.
constexpr std::array<StampThing, 1> k_AztecRingIdol {{
    {0.0f, 0.0f, Kind::Feature, k_Statue, 0.000f, 2.648f, 2.648f},
}};
constexpr std::array<StampThing, 1> k_TibetanRingIdol {{
    {0.0f, 0.0f, Kind::Feature, k_LargePillar, 0.000f, 1.000f, 1.000f},
}};
// The Egyptian idol has the size of its model, as the Tibetan idol: a needle 16.6 m high on a base of 3.6 m
constexpr std::array<StampThing, 1> k_EgyptianRingIdol {{
    {0.0f, 0.0f, Kind::Feature, k_EgyptianNeedleFeature, 0.000f, 1.000f, 1.000f},
}};

std::span<const StampThing> ThingsOf(Stamp stamp)
{
	switch (stamp)
	{
	case Stamp::SummitShrine:
		return k_SummitShrine;
	case Stamp::SunTempleGrove:
		return k_SunTempleGrove;
	case Stamp::AztecCentreRing:
		return k_AztecCentreRing;
	case Stamp::AztecCrechePair:
		return k_AztecCrechePair;
	case Stamp::AztecGraveyardStatue:
		return k_AztecGraveyardStatue;
	case Stamp::AztecHousePair:
		return k_AztecHousePair;
	case Stamp::TibetanCypressRows:
		return k_TibetanCypressRows;
	case Stamp::AztecRingIdol:
		return k_AztecRingIdol;
	case Stamp::TibetanRingIdol:
		return k_TibetanRingIdol;
	case Stamp::EgyptianRingIdol:
		return k_EgyptianRingIdol;
	}
	return {};
}

/// The idol in the middle of a ring village of a tribe
std::optional<Stamp> RingIdolOf(Tribe tribe)
{
	switch (tribe)
	{
	case Tribe::Aztec:
		return Stamp::AztecRingIdol;
	case Tribe::Tibetan:
		return Stamp::TibetanRingIdol;
	case Tribe::Egyptian:
		return Stamp::EgyptianRingIdol;
	default:
		return std::nullopt;
	}
}

/// The building that a shrine of a town stands at
std::optional<Building> AnchorOf(Stamp stamp)
{
	switch (stamp)
	{
	case Stamp::AztecCentreRing:
		return Building::TownCentre;
	case Stamp::AztecCrechePair:
		return Building::Creche;
	case Stamp::AztecGraveyardStatue:
		return Building::Graveyard;
	case Stamp::AztecHousePair:
		return Building::AbodeA;
	default:
		return std::nullopt;
	}
}

// The shrines of the towns of the story of each tribe. The Aztec towns of the story are, in order: the town of the
// first land, the large town and the small town of the fourth land, and the town of the fifth land. The Tibetan towns
// of the story are, in order: the town of the third land, the two towns of the fifth land, and the towns of the lands of
// three and four gods.
constexpr std::array<Stamp, 3> k_FirstLandAztec {Stamp::AztecCentreRing, Stamp::AztecCrechePair, Stamp::AztecGraveyardStatue};
constexpr std::array<Stamp, 1> k_FourthLandAztec {Stamp::AztecHousePair};
constexpr std::array<Stamp, 1> k_ThreeGodsTibetan {Stamp::TibetanCypressRows};
constexpr size_t k_AztecTowns = 4;
constexpr size_t k_TibetanTowns = 5;

/// The nearest building or field of the towns of the story to a statue of a town shrine, apart from the building that
/// the statue stands at: a statue of the ring of the first land is 9.04 m from a house
constexpr float k_StatueClearance = 9.04f;
/// The nearest building of the town of the story to a cypress of the rows
constexpr float k_CypressClearance = 7.47f;
/// The middle of the rows of cypresses is this far from the nearest building of the town of the story, a planned house
constexpr float k_CypressRowsDistance = 14.09f;
/// The directions round a building that the rows of cypresses try
constexpr int k_CypressDirections = 8;
/// A thing of a shrine removes the trees and rocks nearer than this to it. The nearest tree to a pillar of the story
/// is 2 m from it.
constexpr float k_ThingClearing = 2.0f;

/// The rules of a shrine on the land, from the shrine of the story
struct LandRule
{
	/// The share of the land corners of its land of the story that are lower than the middle
	float heightShare;
	/// The steepest ground under a thing, as the rise for each metre
	float steepest;
	/// The distances in metres from the middle to the sea and to the nearest building of a town
	float nearestSea;
	float nearestBuilding;
	/// The area of its land of the story in square kilometres. The land has one shrine of this kind.
	float storyKm2;
	/// The number of the land of the story, as formations::Density gives it
	uint8_t storyLand;
};

// The shrine on the summit stands on flat ground above 98.56% of the third land, 191 m from the sea and 468 m from the
// nearest house. The sun temple stands above 96.18% of the fourth land, 326 m from the sea and 69 m from a lone house.
constexpr LandRule k_SummitRule {.heightShare = 0.9856f,
                                 .steepest = 0.2843f,
                                 .nearestSea = 191.0f,
                                 .nearestBuilding = 468.2f,
                                 .storyKm2 = 1.7108f,
                                 .storyLand = 2};
constexpr LandRule k_SunTempleRule {.heightShare = 0.9618f,
                                    .steepest = 0.9314f,
                                    .nearestSea = 326.0f,
                                    .nearestBuilding = 69.4f,
                                    .storyKm2 = 2.9903f,
                                    .storyLand = 3};

/// The highest ground of the lands of the story in metres: the highest altitude of the curve of the story
constexpr float k_StoryHighest = 170.85f;

float Distance(float ax, float az, float bx, float bz)
{
	const float dx = ax - bx;
	const float dz = az - bz;
	return std::sqrt((dx * dx) + (dz * dz));
}

/// The random numbers of a point of a grid, from the seed of the stage and the place of the point only
Random RandomAt(uint64_t stageSeed, int i, int j)
{
	return Random(static_cast<uint64_t>(Hash(stageSeed, i, j)) | (static_cast<uint64_t>(Hash(stageSeed, j, i)) << 32u));
}

struct Candidate
{
	uint32_t key;
	int i;
	int j;
};

std::vector<Candidate> CandidatesOf(int side, float spacing, uint64_t stageSeed)
{
	const int points = static_cast<int>(static_cast<float>(side - 1) / spacing);
	std::vector<Candidate> candidates;
	candidates.reserve(static_cast<size_t>(points) * static_cast<size_t>(points));
	for (int i = 0; i < points; ++i)
	{
		for (int j = 0; j < points; ++j)
		{
			candidates.push_back({.key = RandomAt(stageSeed, i, j).Next(), .i = i, .j = j});
		}
	}
	std::ranges::sort(candidates, [](const Candidate& a, const Candidate& b) {
		return a.key != b.key ? a.key < b.key : (a.i != b.i ? a.i < b.i : a.j < b.j);
	});
	return candidates;
}

/// The places of the things of a shrine with its middle at a place in metres, turned by an angle in radians. The turn
/// is the turn of the building for a shrine at a building.
std::vector<std::pair<float, float>> PlacesOf(std::span<const StampThing> things, float x, float z, float turn)
{
	const auto [cosine, sine] = CosineAndSine(turn);
	std::vector<std::pair<float, float>> places;
	places.reserve(things.size());
	for (const auto& thing : things)
	{
		places.emplace_back(x + (thing.dx * cosine) - (thing.dz * sine), z + (thing.dx * sine) + (thing.dz * cosine));
	}
	return places;
}

float ReachOf(std::span<const StampThing> things)
{
	float reach = 0.0f;
	for (const auto& thing : things)
	{
		reach = std::max(reach, std::sqrt((thing.dx * thing.dx) + (thing.dz * thing.dz)));
	}
	return reach;
}

/// Removes the trees and rocks near the things of a shrine, then adds the things
void Put(std::span<const StampThing> things, std::span<const std::pair<float, float>> places, float turn,
         std::vector<Feature>& placed)
{
	std::erase_if(placed, [&places](const Feature& feature) {
		return feature.kind != Kind::BigForest && std::ranges::any_of(places, [&feature](const std::pair<float, float>& place) {
			       return Distance(feature.x, feature.z, place.first, place.second) < k_ThingClearing;
		       });
	});
	for (size_t k = 0; k < things.size(); ++k)
	{
		const auto& thing = things[k];
		placed.push_back({.kind = thing.kind,
		                  .type = thing.type,
		                  .x = places[k].first,
		                  .z = places[k].second,
		                  .angle = thing.angle + turn,
		                  .size = thing.size,
		                  .maxSize = thing.maxSize,
		                  .xAngle = thing.xAngle,
		                  .zAngle = thing.zAngle,
		                  .altitude = thing.altitude});
	}
}

/// The buildings and the fields of all the towns, with the building that a shrine stands at left out
class TownGround
{
public:
	TownGround(const features::Ground& ground, TownList towns)
	    : _ground(ground)
	    , _towns(towns)
	{
	}

	/// Whether a thing of a town shrine can stand at a place in metres: on dry land, off the paths and the rivers, and at
	/// least the clearance from each building and field, apart from the building that the shrine stands at. The idol of
	/// a ring village stands where the paths to the town end, thus `onPath` lets a thing stand on a path.
	[[nodiscard]] bool Free(float x, float z, float clearance, const settlement::Placed* anchor, bool onPath = false) const
	{
		const int side = _ground.heights.side;
		// NOLINTBEGIN(bugprone-incorrect-roundings): The corner of a place is the nearest corner.
		const int cx = static_cast<int>(x / k_MetresPerCorner + 0.5f);
		const int cz = static_cast<int>(z / k_MetresPerCorner + 0.5f);
		// NOLINTEND(bugprone-incorrect-roundings)
		if (cx < 0 || cz < 0 || cx >= side || cz >= side || (!onPath && _ground.keepClear.At(cx, cz) != 0) ||
		    _ground.heights.At(cx, cz) <= terrain::k_SeaLevel + 1.0f)
		{
			return false;
		}
		for (const auto* town : _towns)
		{
			for (const auto& building : town->buildings)
			{
				if (&building != anchor && Distance(x, z, building.x, building.z) < clearance)
				{
					return false;
				}
			}
			const auto nearField = [x, z, clearance](const settlement::Field& field) {
				return Distance(x, z, field.x, field.z) < clearance;
			};
			if (std::ranges::any_of(town->fields, nearField) || std::ranges::any_of(town->fishFarms, nearField))
			{
				return false;
			}
		}
		return true;
	}

	/// The distance in metres from a place to the nearest building of all the towns
	[[nodiscard]] float NearestBuilding(float x, float z) const
	{
		float nearest = std::numeric_limits<float>::max();
		for (const auto* town : _towns)
		{
			for (const auto& building : town->buildings)
			{
				nearest = std::min(nearest, Distance(x, z, building.x, building.z));
			}
		}
		return nearest;
	}

private:
	const features::Ground& _ground;
	TownList _towns;
};

/// Tries to put a shrine at its building. Gives true when the shrine fits.
bool PlaceAtBuilding(const TownGround& townGround, Stamp stamp, const settlement::Placed& anchor, std::vector<Feature>& placed)
{
	const auto things = ThingsOf(stamp);
	const float turn = static_cast<float>(anchor.rotation) / 1000.0f;
	const auto places = PlacesOf(things, anchor.x, anchor.z, turn);
	const bool fits = std::ranges::all_of(places, [&townGround, &anchor](const std::pair<float, float>& place) {
		return townGround.Free(place.first, place.second, k_StatueClearance, &anchor);
	});
	if (!fits)
	{
		return false;
	}
	Put(things, places, turn, placed);
	return true;
}

/// Tries to put the idol of a ring village at the middle of the town, turned with the town centre. Gives true when the
/// idol fits.
bool PlaceRingIdol(const TownGround& townGround, Stamp stamp, const settlement::Town& town, std::vector<Feature>& placed)
{
	const auto centre = std::ranges::find(town.buildings, Building::TownCentre, &settlement::Placed::building);
	const float turn = centre != town.buildings.end() ? static_cast<float>(centre->rotation) / 1000.0f : 0.0f;
	const auto things = ThingsOf(stamp);
	const auto places = PlacesOf(things, town.x, town.z, turn);
	const bool fits = std::ranges::all_of(places, [&townGround](const std::pair<float, float>& place) {
		return townGround.Free(place.first, place.second, k_StatueClearance, nullptr, true);
	});
	if (!fits)
	{
		return false;
	}
	Put(things, places, turn, placed);
	return true;
}

/// Tries to put the rows of cypresses near a building of a town. Gives the middle of the rows when they fit.
std::optional<std::pair<float, float>> PlaceCypressRows(const TownGround& townGround, const settlement::Town& town,
                                                        Random& random, std::vector<Feature>& placed)
{
	const auto things = ThingsOf(Stamp::TibetanCypressRows);
	const float turn = random.NextUnit() * k_FullTurn;
	const float first = random.NextUnit() * k_FullTurn;
	for (const auto& building : town.buildings)
	{
		if (building.planned)
		{
			continue;
		}
		for (int k = 0; k < k_CypressDirections; ++k)
		{
			const float direction = first + (static_cast<float>(k) * k_FullTurn / static_cast<float>(k_CypressDirections));
			const auto [cosine, sine] = CosineAndSine(direction);
			const float x = building.x + (k_CypressRowsDistance * cosine);
			const float z = building.z + (k_CypressRowsDistance * sine);
			const auto places = PlacesOf(things, x, z, turn);
			const bool fits = std::ranges::all_of(places, [&townGround](const std::pair<float, float>& place) {
				return townGround.Free(place.first, place.second, k_CypressClearance, nullptr);
			});
			if (fits)
			{
				Put(things, places, turn, placed);
				return std::pair {x, z};
			}
		}
	}
	return std::nullopt;
}

/// Tries to put a shrine on the land with its middle at a place in metres. Gives true when the shrine fits. No thing of
/// a shrine stands under the canopy of a big forest, as no shrine of the story does.
bool PlaceOnLand(const features::Ground& ground, const TownGround& townGround, std::span<const formations::Circle> keepOut,
                 std::span<const Feature> bigForests, const LandRule& rule, float lowest, Stamp stamp, float x, float z,
                 float turn, std::vector<Feature>& placed)
{
	const float cx = x / k_MetresPerCorner;
	const float cz = z / k_MetresPerCorner;
	if (!features::IsFree(ground, cx, cz))
	{
		return false;
	}
	const auto middle = features::SpotAt(ground, cx, cz);
	if (middle.height < lowest || middle.height > k_StoryHighest || middle.sea < rule.nearestSea ||
	    townGround.NearestBuilding(x, z) < rule.nearestBuilding)
	{
		return false;
	}
	const auto things = ThingsOf(stamp);
	const float reach = ReachOf(things);
	if (std::ranges::any_of(keepOut, [x, z, reach](const formations::Circle& circle) {
		    return Distance(x, z, circle.x, circle.z) < circle.radius + reach;
	    }))
	{
		return false;
	}
	const auto places = PlacesOf(things, x, z, turn);
	const bool fits = std::ranges::all_of(places, [&ground, &rule, bigForests](const std::pair<float, float>& place) {
		const float px = place.first / k_MetresPerCorner;
		const float pz = place.second / k_MetresPerCorner;
		const bool underCanopy = std::ranges::any_of(bigForests, [&place](const Feature& forest) {
			return features::UnderBigForest(forest, place.first, place.second);
		});
		if (!features::IsFree(ground, px, pz) || underCanopy)
		{
			return false;
		}
		const auto spot = features::SpotAt(ground, px, pz);
		return spot.slope <= rule.steepest && spot.height <= k_StoryHighest;
	});
	if (!fits)
	{
		return false;
	}
	Put(things, places, turn, placed);
	return true;
}
} // namespace

std::optional<uint8_t> shrines::StoryTownOf(Tribe tribe, float unit)
{
	const auto pick = [unit](size_t count) {
		const auto total = static_cast<float>(count);
		return static_cast<uint8_t>(std::clamp(std::floor(unit * total), 0.0f, total - 1.0f));
	};
	switch (tribe)
	{
	case Tribe::Aztec:
		return pick(k_AztecTowns);
	case Tribe::Tibetan:
		return pick(k_TibetanTowns);
	default:
		return std::nullopt;
	}
}

std::span<const Stamp> shrines::StampsOfStoryTown(Tribe tribe, uint8_t index)
{
	if (tribe == Tribe::Aztec)
	{
		if (index == 0)
		{
			return k_FirstLandAztec;
		}
		if (index == 1)
		{
			return k_FourthLandAztec;
		}
	}
	if (tribe == Tribe::Tibetan && index == 3)
	{
		return k_ThreeGodsTibetan;
	}
	return {};
}

float shrines::HeightBelowShare(const features::Ground& ground, float share)
{
	std::vector<float> metres;
	metres.reserve(ground.heights.values.size());
	for (const float height : ground.heights.values)
	{
		if (height <= terrain::k_SeaLevel + 1.0f)
		{
			continue;
		}
		const float m = ground.curve.MetresOf(height);
		if (m <= k_StoryHighest)
		{
			metres.push_back(m);
		}
	}
	if (metres.empty())
	{
		return k_StoryHighest;
	}
	const auto index =
	    std::min(static_cast<size_t>(std::clamp(share, 0.0f, 1.0f) * static_cast<float>(metres.size())), metres.size() - 1);
	std::ranges::nth_element(metres, metres.begin() + static_cast<std::ptrdiff_t>(index));
	return metres[index];
}

std::vector<formations::Circle> shrines::CirclesOf(const Result& result)
{
	std::vector<formations::Circle> circles;
	circles.reserve(result.stamps.size());
	for (const auto& stamp : result.stamps)
	{
		circles.push_back({.x = stamp.x, .z = stamp.z, .radius = ReachOf(ThingsOf(stamp.stamp)) + k_ThingClearing});
	}
	return circles;
}

Result shrines::Place(const features::Ground& ground, TownList towns, uint8_t storyLand, std::vector<Feature>& placed,
                      std::span<const formations::Circle> avoid, uint64_t seed, const Settings& settings)
{
	Result result;
	const TownGround townGround(ground, towns);

	// The shrines of the towns: each town of a tribe with shrines copies one town of the story of its tribe
	if (settings.towns)
	{
		const auto townSeed = StageSeed(seed, Stage::ShrineTowns);
		for (size_t number = 0; number < towns.size(); ++number)
		{
			const auto& town = *towns[number];
			auto random = Random(PartSeed(townSeed, number));
			const auto storyTown = StoryTownOf(town.tribe, random.NextUnit());
			// A ring village has the idol of its tribe in place of the shrines of a town of the story
			if (town.ring)
			{
				const auto idol = RingIdolOf(town.tribe);
				if (idol && PlaceRingIdol(townGround, *idol, town, placed))
				{
					result.stamps.push_back({.stamp = *idol, .x = town.x, .z = town.z});
				}
				continue;
			}
			if (!storyTown)
			{
				continue;
			}
			for (const auto stamp : StampsOfStoryTown(town.tribe, *storyTown))
			{
				if (stamp == Stamp::TibetanCypressRows)
				{
					if (const auto middle = PlaceCypressRows(townGround, town, random, placed))
					{
						result.stamps.push_back({.stamp = stamp, .x = middle->first, .z = middle->second});
					}
					continue;
				}
				// The shrine stands at the first building of its kind where it fits. A town has one town centre, one
				// creche and one graveyard at most, but it can have many houses of kind A.
				const auto anchorKind = AnchorOf(stamp);
				for (const auto& building : town.buildings)
				{
					if (!building.planned && building.building == anchorKind &&
					    PlaceAtBuilding(townGround, stamp, building, placed))
					{
						result.stamps.push_back({.stamp = stamp, .x = building.x, .z = building.z});
						break;
					}
				}
			}
		}
	}

	// The shrine on a summit of a land like the third land, and the sun temple of a land like the fourth land
	const float km2 = formations::LandKm2(ground);
	auto counts = Random(StageSeed(seed, Stage::ShrineCounts));
	const auto density = [storyLand](const LandRule& rule) {
		return storyLand == rule.storyLand ? 1.0f / rule.storyKm2 : 0.0f;
	};
	const std::array<std::pair<Stamp, uint32_t>, 2> wanted {{
	    {Stamp::SummitShrine,
	     formations::CountFor(settings.summitShrinesPerKm2.value_or(density(k_SummitRule)), km2, counts.NextUnit())},
	    {Stamp::SunTempleGrove,
	     formations::CountFor(settings.sunTemplesPerKm2.value_or(density(k_SunTempleRule)), km2, counts.NextUnit())},
	}};
	std::vector<formations::Circle> keepOut(avoid.begin(), avoid.end());
	std::vector<Feature> bigForests;
	std::ranges::copy_if(placed, std::back_inserter(bigForests),
	                     [](const Feature& feature) { return feature.kind == Kind::BigForest; });
	const int side = ground.biomes.side;
	const auto siteSeed = StageSeed(seed, Stage::ShrineSites);
	for (const auto& [stamp, count] : wanted)
	{
		if (count == 0)
		{
			continue;
		}
		const auto& rule = stamp == Stamp::SummitShrine ? k_SummitRule : k_SunTempleRule;
		const float lowest = HeightBelowShare(ground, rule.heightShare);
		// Each copy keeps the room of its land of the story: the side of a square of the area of that land
		const float gap = std::sqrt(rule.storyKm2 * k_SquareMetresPerKm2);
		uint32_t made = 0;
		const auto stampSeed = PartSeed(siteSeed, static_cast<uint64_t>(stamp));
		for (const auto& candidate : CandidatesOf(side, settings.spacing, stampSeed))
		{
			if (made >= count)
			{
				break;
			}
			auto random = RandomAt(stampSeed, candidate.i, candidate.j);
			random.Next();
			const float x = (static_cast<float>(candidate.i) + random.NextUnit()) * settings.spacing * k_MetresPerCorner;
			const float z = (static_cast<float>(candidate.j) + random.NextUnit()) * settings.spacing * k_MetresPerCorner;
			const float turn = random.NextUnit() * k_FullTurn;
			const bool nearCopy = std::ranges::any_of(result.stamps, [stamp, x, z, gap](const Placed& other) {
				return other.stamp == stamp && Distance(x, z, other.x, other.z) < gap;
			});
			if (nearCopy || !PlaceOnLand(ground, townGround, keepOut, bigForests, rule, lowest, stamp, x, z, turn, placed))
			{
				continue;
			}
			result.stamps.push_back({.stamp = stamp, .x = x, .z = z});
			keepOut.push_back({.x = x, .z = z, .radius = ReachOf(ThingsOf(stamp)) + k_ThingClearing});
			++made;
		}
	}
	return result;
}
